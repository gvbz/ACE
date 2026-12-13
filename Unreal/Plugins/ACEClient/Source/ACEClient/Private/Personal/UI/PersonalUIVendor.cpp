// New interface, server windows run 2 (2026-11-30): the vendor window (PersonalUIVendor.h).
#include "Personal/UI/PersonalUIVendor.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAmountWindow.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerRow.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACETypes.h"
#include "ACEVendorPricing.h"
#include "UI/ACERetailObjectNames.h"
#include "UI/ACERetailVendorCategories.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIVendorData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The reference's yellow item name and green numbers. */
	FLinearColor NameColor() { return FLinearColor(FColor(255, 255, 0)); }
	FLinearColor NumberColor() { return FLinearColor(FColor(121, 210, 121)); }

	/** The reference's price and sum lines: the body text. */
	PersonalUIFonts::FSpec LineSpec()
	{
		return PersonalUIFonts::Body();
	}

	FString Num(int64 Value)
	{
		return FText::AsNumber(Value).ToString();
	}

	/** A line of parts, every second one green (a number), at the step's line height. */
	TSharedRef<SWidget> PartsLine(const TArray<FString>& Parts, EHorizontalAlignment Align, int32 HeightPx, int32 Step, TArray<TSharedPtr<STextBlock>>* OutBlocks = nullptr)
	{
		const FSlateFontInfo Font = PersonalUIFonts::Font(LineSpec());
		const TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
		if (OutBlocks)
		{
			OutBlocks->Reset();
		}
		for (int32 I = 0; I < Parts.Num(); ++I)
		{
			TSharedPtr<STextBlock> Block;
			// A line whose texts are set in place later (OutBlocks) has a text for every part, an empty one too (it takes no room).
			if (!Parts[I].IsEmpty() || OutBlocks)
			{
				Box->AddSlot().AutoWidth()
				[
					SAssignNew(Block, STextBlock).Text(FText::FromString(Parts[I])).Font(Font).ColorAndOpacity(FSlateColor(I % 2 == 1 ? NumberColor() : PersonalUIText::Ink()))
				];
			}
			if (OutBlocks)
			{
				OutBlocks->Add(Block);
			}
		}
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(HeightPx), Font, Step);
		return SNew(SBox).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(FMath::Max(0, Top)), 0.f, 0.f)
			.Visibility(EVisibility::HitTestInvisible)[Box];
	}
}

namespace PersonalUIVendor
{
using namespace PersonalUIVendorData;
using FRetailVendor = FPersonalNewInterface::FRetailVendor;
using EVendorAct = FPersonalNewInterface::EVendorAct;

namespace
{
	struct FState
	{
		TOptional<FSource> TestSource;
		bool bOpen = false;
		int32 OpenVendor = 0;
		int32 DropId = INDEX_NONE;
		bool bClosingOwn = false;
		/** After-merge build 4b: Buy pressed on the Buying tab for this selected item, not in the list (0: none). */
		int32 NotInList = 0;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: vendor %s"), *Text);
	}

	const FSource& Src()
	{
		static FSource Game;
		if (S().TestSource.IsSet())
		{
			return S().TestSource.GetValue();
		}
		if (!Game.Read)
		{
			Game.Read = [](FRetailVendor& Out) { return FPersonalNewInterface::ReadRetailVendor(PersonalUIServerWindows::Binder(), Out); };
			Game.Act = [](EVendorAct Act, int32 A) { FPersonalNewInterface::RetailVendorAct(PersonalUIServerWindows::Binder(), Act, A); };
			Game.Object = [](int32 Guid, FACEWorldObject& Out)
			{
				UACEClientSubsystem* C = PersonalUIServerWindows::Client();
				return C && C->GetWorldObject(Guid, Out);
			};
			Game.Examine = [](int32 Guid) { PersonalUIServerRow::ExamineInGame(Guid); };
		}
		return Game;
	}

	FRetailVendor ReadNow()
	{
		FRetailVendor V;
		if (Src().Read)
		{
			Src().Read(V);
		}
		return V;
	}

	void Act(EVendorAct Act, int32 A = 0)
	{
		if (Src().Act)
		{
			Src().Act(Act, A);
		}
	}

	TSharedPtr<SPersonalUIVendor> Content()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId);
		return Frame ? SPersonalUIVendor::FindIn(Frame->GetContent()) : nullptr;
	}

	void OpenWindow()
	{
		if (!PersonalUIWindows::HasLayer() && !S().TestSource.IsSet())
		{
			return;
		}
		PersonalUIWindows::Open(MakeSpec(), SNew(SPersonalUIVendor));
	}
}

namespace
{
	/**
	 * Fixes before the merge (gvbz, 2026-12-01): the amount box closes as soon as its amount is used (Items: Buy, Add to List, the double
	 * click that buys), as the Backpack's split window closes on Split. V is the vendor as it was when the amount was used.
	 */
	void AmountUsed(const FRetailVendor& V, const TCHAR* By)
	{
		const TSharedPtr<SPersonalUIVendor> C = Content();
		if (C && V.Page == 0 && V.Selected != 0 && C->CloseAmountBox(V.Selected))
		{
			Log(FString::Printf(TEXT("amount box closed (%s)"), By));
		}
	}
}

void SetSourceForTests(const FSource* Source)
{
	S().TestSource = Source ? TOptional<FSource>(*Source) : TOptional<FSource>();
}

FTexts TextsFor(const FRetailVendor& V, const TFunction<bool(int32, FACEWorldObject&)>& Object)
{
	FTexts T;
	const FString Money = V.bAlternateCurrency ? V.Currency : FString(TEXT("Pyreals"));
	if (V.Page == 0)
	{
		FACEWorldObject Obj;
		if (V.Selected != 0 && Object && Object(V.Selected, Obj))
		{
			T.Name = ACERetailObjectNames::Name(Obj);
			// Retail's quantity: the selection's amount when it is the selected item, else one (RefreshVendorInfoTexts).
			const int32 Quantity = V.Amount > 0 ? V.Amount : 1;
			const uint32 Cost = ACEVendorPricing::VendorSellCost(Obj, Quantity, V.SellRate);
			// Retail's own text (the reference keeps it): costs 608p (you have 2,147,483,647p); another currency: retail's own.
			T.CostParts = V.bAlternateCurrency
				? TArray<FString>{TEXT("This item costs "), Num(Cost), FString::Printf(TEXT(" %s. You have "), *V.Currency), Num(V.Funds), FString()}
				: TArray<FString>{TEXT("costs "), Num(Cost), TEXT("p (you have "), Num(V.Funds), TEXT("p)")};
		}
		return T;
	}
	if (V.Page == 1)
	{
		int64 Count = 0, Worth = 0;
		for (const TPair<int32, int32>& P : V.Buy)
		{
			Count += P.Key;
			FACEWorldObject Obj;
			if (Object && Object(P.Value, Obj))
			{
				Worth += ACEVendorPricing::VendorSellCost(Obj, P.Key, V.SellRate);
			}
		}
		// The references' wording (retail counts the amounts).
		T.LineOne = {TEXT("Buying "), Num(Count), TEXT(" items worth "), Num(Worth), FString::Printf(TEXT(" %s."), *Money)};
		// After-merge build 4b: Buy with an item that is not in the list: the line says so in the first line's place.
		if (NotInListShown(V) != 0)
		{
			T.LineOne = {NotInListLine};
		}
		T.LineTwo = {TEXT("You have "), Num(V.Funds), FString::Printf(TEXT(" %s."), *Money)};
		return T;
	}
	int64 Worth = 0;
	for (const TPair<int32, int32>& P : V.Sell)
	{
		FACEWorldObject Obj;
		if (Object && Object(P.Value, Obj))
		{
			Worth += ACEVendorPricing::VendorBuyPayout(Obj, P.Key, V.BuyRate);
		}
	}
	// Retail counts the rows; a sale is always paid in pyreals.
	T.LineOne = {TEXT("Selling "), Num(V.Sell.Num()), TEXT(" items worth "), Num(Worth), TEXT(" Pyreals.")};
	T.LineTwo = {TEXT("You have "), Num(V.Pyreals), TEXT(" Pyreals.")};
	return T;
}

TArray<TPair<FString, bool>> ButtonsFor(const FRetailVendor& V)
{
	auto InList = [](const TArray<TPair<int32, int32>>& List, int32 Guid)
	{
		return Guid != 0 && List.ContainsByPredicate([Guid](const TPair<int32, int32>& P) { return P.Value == Guid; });
	};
	if (V.Page == 0)
	{
		const bool bCan = V.Selected != 0 && V.Stock.Contains(V.Selected);
		return {{TEXT("Buy"), bCan}, {TEXT("Add to List"), bCan}};
	}
	if (V.Page == 1)
	{
		const bool bAny = V.Buy.Num() > 0;
		return {{TEXT("Clear Item"), InList(V.Buy, V.Selected)}, {TEXT("Clear List"), bAny}, {TEXT("Buy"), bAny}, {TEXT("Buy All"), bAny}};
	}
	const bool bAny = V.Sell.Num() > 0;
	return {{TEXT("Clear Item"), InList(V.Sell, V.SellSelected)}, {TEXT("Clear List"), bAny}, {TEXT("Sell"), bAny}, {TEXT("Sell All"), bAny}};
}

TArray<TPair<int32, int32>> RowFor(const FRetailVendor& V)
{
	if (V.Page == 1)
	{
		return V.Buy;
	}
	if (V.Page == 2)
	{
		return V.Sell;
	}
	TArray<TPair<int32, int32>> Out;
	for (const int32 Guid : V.Stock)
	{
		Out.Add({0, Guid});
	}
	return Out;
}

int32 NotInListShown(const FRetailVendor& V)
{
	const int32 Guid = S().NotInList;
	const bool bInList = V.Buy.ContainsByPredicate([Guid](const TPair<int32, int32>& P) { return P.Value == Guid; });
	return Guid != 0 && V.Page == 1 && V.Selected == Guid && !bInList ? Guid : 0;
}

void Press(const FString& Button)
{
	const FRetailVendor V = ReadNow();
	S().NotInList = 0;
	for (const TPair<FString, bool>& B : ButtonsFor(V))
	{
		if (B.Key == Button && !B.Value)
		{
			Log(FString::Printf(TEXT("%s: not available"), *Button));
			return;
		}
	}
	Log(FString::Printf(TEXT("%s (page %d)"), *Button, V.Page));
	if (Button == TEXT("Buy") && V.Page == 1 && V.Selected != 0 && !V.Buy.ContainsByPredicate([&V](const TPair<int32, int32>& P) { return P.Value == V.Selected; }))
	{
		// After-merge build 4b: an Items-page item selected, not in the list: nothing to buy, and the window says so.
		S().NotInList = V.Selected;
		Log(FString::Printf(TEXT("Buy: 0x%08X is not in the buying list"), uint32(V.Selected)));
		if (const TSharedPtr<SPersonalUIVendor> C = Content())
		{
			C->Refresh();
		}
		return;
	}
	if (Button == TEXT("Buy"))
	{
		Act(V.Page == 1 ? EVendorAct::BuyRow : EVendorAct::Buy);
		AmountUsed(V, TEXT("Buy"));
	}
	else if (Button == TEXT("Add to List"))
	{
		Act(EVendorAct::AddToList);
		AmountUsed(V, TEXT("Add to List"));
	}
	else if (Button == TEXT("Buy All"))
	{
		Act(EVendorAct::BuyAll);
	}
	else if (Button == TEXT("Clear Item"))
	{
		Act(EVendorAct::ClearItem);
	}
	else if (Button == TEXT("Clear List"))
	{
		Act(EVendorAct::ClearList);
	}
	else if (Button == TEXT("Sell"))
	{
		Act(EVendorAct::Sell);
	}
	else if (Button == TEXT("Sell All"))
	{
		Act(EVendorAct::SellAll);
	}
}

void PickTab(int32 Page)
{
	S().NotInList = 0;
	Act(EVendorAct::Page, Page);
}

void PickCategory(int32 OptionIndex)
{
	const FRetailVendor V = ReadNow();
	if (V.Filters.IsValidIndex(OptionIndex))
	{
		Act(EVendorAct::Filter, V.Filters[OptionIndex]);
	}
}

void ItemClicked(int32 Guid)
{
	S().NotInList = 0;
	// After-merge build 1: only a click on an item of the Items page opens its amount box (a closed one too).
	const FRetailVendor V = ReadNow();
	if (const TSharedPtr<SPersonalUIVendor> C = Content(); C && V.Page == 0)
	{
		C->AskAmountBox(Guid);
	}
	Act(EVendorAct::Select, Guid);
}

void ItemDoubleClicked(int32 Guid)
{
	Log(FString::Printf(TEXT("double click 0x%08X"), uint32(Guid)));
	const FRetailVendor V = ReadNow();
	Act(EVendorAct::DoubleClick, Guid);
	// Items: retail's double click buys the item with the amount.
	if (V.Page == 0)
	{
		FRetailVendor Bought = V;
		Bought.Selected = Guid;
		AmountUsed(Bought, TEXT("double click"));
	}
}

void SetAmount(int32 Amount)
{
	Act(EVendorAct::Amount, Amount);
}

void SellRowDropped(int32 Guid, const PersonalUIBackpack::FDropTarget& Where)
{
	using namespace PersonalUIBackpack;
	// Retail's drag of a sell row: let go outside the vendor window, the row goes (the item stays where it is).
	if (Where.bOwnWindow && Where.RetailKind == ERetailKind::VendorSell)
	{
		return;
	}
	Log(FString::Printf(TEXT("sell row 0x%08X dragged out: taken out of the list"), uint32(Guid)));
	Act(EVendorAct::RemoveSell, Guid);
}

void CloseByPlayer(const TCHAR* Source)
{
	FState& St = S();
	if (!St.bOpen)
	{
		return;
	}
	St.bOpen = false;
	St.bClosingOwn = true;
	Act(EVendorAct::Close);
	if (PersonalUIWindows::IsOpen(WindowId))
	{
		PersonalUIWindows::Close(WindowId, Source);
	}
	St.bClosingOwn = false;
	St.OpenVendor = 0;
	PersonalUIAmountWindow::Hide(nullptr);
	PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
	Log(FString::Printf(TEXT("closed (%s): the server told"), Source));
}

bool IsOpen()
{
	return S().bOpen;
}

FIntPoint InsidePx(int32 Step)
{
	return FIntPoint(2 * Css(14.f, Step) + SPersonalUIServerRow::WidthPxForSlots(SlotsShown, Step), Css(204.f, Step));
}

FPersonalUIWindowSpec MakeSpec()
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = WindowId;
	// The tab row is the window's head (as the main window's): it moves the window; its own Close at the right.
	Spec.Title.Reset();
	Spec.bClose = false;
	Spec.bPin = false;
	Spec.bSnaps = true;
	Spec.Resize = EPersonalUIResize::None;
	Spec.DefaultInsideCss = FVector2D(916.0, 204.0);
	// The inside is the item row's own pixels at a step (whole slots), so no part of a slot is left at any step.
	Spec.InsidePxAt = [](int32 Step) { return InsidePx(Step); };
	Spec.DefaultPlace = FVector2D(0.5, 0.72);
	Spec.MoveBandPx = [](int32 Step) { return Css(36.f, Step); };
	Spec.BodyTopPx = [](int32 Step) { return Css(36.f, Step); };
	Spec.BandLinesPx = [](int32 Step) { return TArray<int32>{Css(36.f, Step) - PersonalUISizes::Px(PersonalUISizes::ESize::TabLine, Step)}; };
	Spec.OnClosed = [](const FString& Source)
	{
		if (!S().bClosingOwn)
		{
			CloseByPlayer(*Source);
		}
	};
	return Spec;
}

void Register()
{
	Unregister();
	S().DropId = PersonalUIServerWindows::RegisterDropTarget(WindowId, [](FVector2D At, PersonalUIBackpack::FDropTarget& Out)
	{
		const TSharedPtr<SPersonalUIVendor> C = Content();
		return C && C->TargetAt(At, Out);
	});
}

void Unregister()
{
	if (S().DropId != INDEX_NONE)
	{
		PersonalUIServerWindows::UnregisterDropTarget(S().DropId);
		S().DropId = INDEX_NONE;
	}
}

void Reset()
{
	FState& St = S();
	St.NotInList = 0;
	if (St.bOpen && PersonalUIWindows::IsOpen(WindowId))
	{
		St.bClosingOwn = true;
		PersonalUIWindows::Close(WindowId, TEXT("reset"));
		St.bClosingOwn = false;
	}
	if (St.bOpen)
	{
		PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
	}
	St.bOpen = false;
	St.OpenVendor = 0;
	PersonalUIAmountWindow::Hide(nullptr);
}

void Tick(float DeltaTime)
{
	FState& St = S();
	if (!FPersonalNewInterface::IsActive() && !St.TestSource.IsSet())
	{
		if (St.bOpen)
		{
			Reset();
		}
		return;
	}
	const FRetailVendor V = ReadNow();
	if (V.Vendor != 0 && (!St.bOpen || St.OpenVendor != V.Vendor))
	{
		St.bOpen = true;
		St.OpenVendor = V.Vendor;
		OpenWindow();
		PersonalUIServerWindows::OnCursorWindowOpened(WindowId);
		Log(FString::Printf(TEXT("opened 0x%08X"), uint32(V.Vendor)));
	}
	else if (V.Vendor == 0 && St.bOpen)
	{
		// Retail closed it (walking away, loot or trade opened over it, a house offer): the window follows.
		Log(TEXT("closed (retail's state)"));
		Reset();
		return;
	}
	if (St.bOpen && !PersonalUIWindows::IsOpen(WindowId) && PersonalUIWindows::HasLayer())
	{
		OpenWindow();
	}
	if (const TSharedPtr<SPersonalUIVendor> C = Content())
	{
		C->Refresh();
	}
}

FString Describe()
{
	if (!S().bOpen)
	{
		return TEXT("vendor closed");
	}
	const FRetailVendor V = ReadNow();
	return FString::Printf(TEXT("vendor open: 0x%08X page %d, category %d of %d, stock %d, buy list %d, sell list %d, selected 0x%08X / 0x%08X, amount %d of %d"),
		uint32(V.Vendor), V.Page, V.Filter, V.Filters.Num(), V.Stock.Num(), V.Buy.Num(), V.Sell.Num(), uint32(V.Selected), uint32(V.SellSelected), V.Amount, V.AmountMax);
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.Vendor"),
		TEXT("New interface, server windows run 2: the vendor window. log; page <0-2>; category <n> (the drop-down's nth row); select <n> "
			"(the row's nth item); double <n>; button <label> (Buy, Add to List, Buy All, Clear Item, Clear List, Sell, Sell All); amount <n>; "
			"close; where <tab n|item n|button label|close|amount|category> (a piece's middle, desktop pixels, for a real click)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			const FString Rest = Args.Num() > 1 ? FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")) : FString();
			const int32 N = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
			const FRetailVendor V = ReadNow();
			const TArray<TPair<int32, int32>> RowItems = RowFor(V);
			const int32 Item = RowItems.IsValidIndex(N - 1) ? RowItems[N - 1].Value : 0;
			if (Verb == TEXT("page")) PickTab(N);
			else if (Verb == TEXT("category")) PickCategory(N - 1);
			else if (Verb == TEXT("select")) ItemClicked(Item);
			else if (Verb == TEXT("double")) ItemDoubleClicked(Item);
			else if (Verb == TEXT("button")) Press(Rest);
			else if (Verb == TEXT("amount")) SetAmount(N);
			else if (Verb == TEXT("close")) CloseByPlayer(TEXT("console"));
			else if (Verb == TEXT("where"))
			{
				const TSharedPtr<SPersonalUIVendor> C = Content();
				TSharedPtr<SWidget> Piece;
				const FString What = Args.IsValidIndex(1) ? Args[1].ToLower() : FString();
				const int32 M = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0;
				if (C)
				{
					if (What == TEXT("tab") && C->GetTab(M)) Piece = C->GetTab(M);
					else if (What == TEXT("item") && C->GetRow()) Piece = C->GetRow()->GetSlot(M - 1);
					else if (What == TEXT("button")) Piece = C->GetButton(FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")));
					else if (What == TEXT("close")) Piece = C->GetCloseButton();
					else if (What == TEXT("category")) Piece = C->GetCategory();
					else if (What == TEXT("amount") && C->GetAmountBox()) Piece = StaticCastSharedPtr<SWidget>(C->GetAmountBox()->GetNumber());
				}
				if (Piece)
				{
					const FVector2D At = FVector2D(Piece->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
					Log(FString::Printf(TEXT("(console): where %s: %.0f %.0f"), *Rest, At.X, At.Y));
				}
				else
				{
					Log(FString::Printf(TEXT("(console): where %s: not shown"), *Rest));
				}
			}
			Log(TEXT("(console): ") + Describe());
		}));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

void SPersonalUIVendor::Construct(const FArguments& InArgs)
{
	ForceLook = InArgs._ForceLook;
	ForceThumbCss = InArgs._ForceThumbCss;
	Build();
}

SPersonalUIVendor::~SPersonalUIVendor()
{
	// The amount box is its own piece over the windows: it goes with the window.
	PersonalUIAmountWindow::Hide(this);
}

TSharedPtr<SPersonalUIVendor> SPersonalUIVendor::FindIn(const TSharedPtr<SWidget>& Content)
{
	if (!Content)
	{
		return nullptr;
	}
	if (Content->GetType() == FName(TEXT("SPersonalUIVendor")))
	{
		return StaticCastSharedPtr<SPersonalUIVendor>(Content);
	}
	FChildren* Children = Content->GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (const TSharedPtr<SPersonalUIVendor> Found = FindIn(Children->GetChildAt(I)))
		{
			return Found;
		}
	}
	return nullptr;
}

TSharedPtr<SPersonalUIButton> SPersonalUIVendor::GetButton(const FString& Label) const
{
	const TSharedPtr<SPersonalUIButton>* B = Buttons.Find(Label);
	return B ? *B : nullptr;
}

TSharedPtr<SWidget> SPersonalUIVendor::GetText(const FString& Name) const
{
	const TSharedPtr<SWidget>* T = Texts.Find(Name);
	return T ? *T : nullptr;
}

FString SPersonalUIVendor::ShapeNow() const
{
	using namespace PersonalUIVendor;
	const FRetailVendor V = ReadNow();
	// Fixes before the merge (gvbz, 2026-12-01): the selection is not part of the shape. A click on an item built the whole window again
	// (and with it a new item row, scrolled back to its start); now a selection sets the name, the price and the buttons in place
	// (UpdateSelection), and the row and its scroll position stay.
	FString Shape = FString::Printf(TEXT("%d|%d|%d|%d|%d|%d"), V.Vendor, V.Page, V.Filter, V.bAlternateCurrency ? 1 : 0, int32(V.Funds), int32(V.Pyreals));
	for (const int32 F : V.Filters) Shape += FString::Printf(TEXT(",%d"), F);
	Shape += TEXT("|");
	for (const TPair<int32, int32>& P : RowFor(V)) Shape += FString::Printf(TEXT("%d:%d,"), P.Value, P.Key);
	// After-merge build 4b: the line for an item not in the buying list.
	Shape += FString::Printf(TEXT("|%d"), NotInListShown(V));
	// Before the merge (gvbz, 2026-12-01): the amount is not part of the shape. It changes only the price shown, which is set on the
	// line's own texts (UpdateCost); before, every step of the amount's slider built the whole window again.
	return Shape;
}

FString SPersonalUIVendor::GetCostShown() const
{
	FString Out;
	for (const TSharedPtr<STextBlock>& Block : CostBlocks)
	{
		if (Block)
		{
			Out += Block->GetText().ToString();
		}
	}
	return Out;
}

FString SPersonalUIVendor::GetNameShown() const
{
	return NameBlock ? NameBlock->GetText().ToString() : FString();
}

bool SPersonalUIVendor::UpdateCost(const FPersonalNewInterface::FRetailVendor& V)
{
	using namespace PersonalUIVendor;
	FTexts T = TextsFor(V, Src().Object);
	// Nothing selected: the line is empty.
	if (T.CostParts.Num() == 0)
	{
		T.CostParts.SetNum(CostBlocks.Num());
	}
	if (T.CostParts.Num() != CostBlocks.Num())
	{
		return false;
	}
	for (int32 I = 0; I < CostBlocks.Num(); ++I)
	{
		if (!CostBlocks[I].IsValid())
		{
			return false;
		}
	}
	for (int32 I = 0; I < CostBlocks.Num(); ++I)
	{
		if (CostBlocks[I]->GetText().ToString() != T.CostParts[I])
		{
			CostBlocks[I]->SetText(FText::FromString(T.CostParts[I]));
		}
	}
	BuiltAmount = V.Amount;
	++CostUpdates;
	return true;
}

bool SPersonalUIVendor::UpdateSelection(const FPersonalNewInterface::FRetailVendor& V)
{
	using namespace PersonalUIVendor;
	// What a selection changes: which buttons can be used, and on the Items page the name and the price. The slots' blue marker reads
	// the selection itself.
	ButtonCan.Reset();
	for (const TPair<FString, bool>& B : ButtonsFor(V))
	{
		ButtonCan.Add(B.Key, B.Value);
	}
	BuiltSelected = V.Selected;
	BuiltSellSelected = V.SellSelected;
	BuiltAmountMax = V.AmountMax;
	++SelectionUpdates;
	if (V.Page != 0)
	{
		return true;
	}
	if (!NameBlock)
	{
		return false;
	}
	const FString Name = TextsFor(V, Src().Object).Name;
	if (NameBlock->GetText().ToString() != Name)
	{
		NameBlock->SetText(FText::FromString(Name));
	}
	// The price set with a selection is part of the selection's update, not one of the amount's.
	const int32 Updates = CostUpdates;
	const bool bCost = UpdateCost(V);
	CostUpdates = Updates;
	return bCost;
}

void SPersonalUIVendor::Refresh(bool bForce)
{
	const FString Shape = ShapeNow();
	if (bForce || Shape != BuiltShape || PersonalUIScale::Step() != BuiltStep)
	{
		Build();
		return;
	}
	using namespace PersonalUIVendor;
	const FRetailVendor V = ReadNow();
	if (V.Selected != BuiltSelected || V.SellSelected != BuiltSellSelected || V.AmountMax != BuiltAmountMax)
	{
		if (!UpdateSelection(V))
		{
			Build();
			return;
		}
	}
	else if (V.Page == 0 && V.Amount != BuiltAmount && !UpdateCost(V))
	{
		Build();
		return;
	}
	if (AmountBox)
	{
		AmountBox->SetValue(V.Amount, V.AmountMax);
	}
}

void SPersonalUIVendor::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	PlaceAmountBox();
}

void SPersonalUIVendor::OpenMenu(int32 Guid, FVector2D AbsoluteAt)
{
	using namespace PersonalUIVendor;
	if (!Anchor || Guid == 0)
	{
		return;
	}
	const TWeakPtr<SPersonalUIPopupAnchor> WeakAnchor = Anchor;
	Anchor->Open(SNew(SPersonalUIMenu).Items(PersonalUIServerRow::ExamineMenu(Guid, [](int32 G) { if (Src().Examine) Src().Examine(G); }))
		.OnClose(FSimpleDelegate::CreateLambda([WeakAnchor]
		{
			if (const TSharedPtr<SPersonalUIPopupAnchor> A = WeakAnchor.Pin())
			{
				A->Close();
			}
		})), AbsoluteAt, true);
}

bool SPersonalUIVendor::CloseAmountBox(int32 Item)
{
	// Closed for the item, as by the box's own close box: it stays closed until the item is clicked again or another one is selected.
	const bool bWasOpen = AmountBox.IsValid() && AmountFor == Item;
	if (bWasOpen)
	{
		AmountClosedFor = Item;
		AmountAskedFor = 0;
		HideAmountBox();
	}
	return bWasOpen;
}

void SPersonalUIVendor::AskAmountBox(int32 Item)
{
	AmountAskedFor = Item;
	if (Item != 0 && AmountClosedFor == Item)
	{
		AmountClosedFor = 0;
	}
}

void SPersonalUIVendor::HideAmountBox()
{
	PersonalUIAmountWindow::Hide(this);
	AmountBox.Reset();
	AmountFor = 0;
}

void SPersonalUIVendor::PlaceAmountBox()
{
	using namespace PersonalUIVendor;
	const FRetailVendor V = ReadNow();
	// For the selected item of the Items page that can be bought in more than one. Fixes before the merge (gvbz, 2026-12-01): none on
	// the Buying page; the amount was chosen on Items (to change it: Clear Item, then add it again from Items).
	// After-merge build 1 (gvbz, 2026-12-01): the box opens only from a click on an item of the Items page (AskAmountBox). Not when the
	// window opens, not on coming back to Items, not after a click on a Buying row: another page shown forgets the click.
	if (V.Page != 0)
	{
		AmountAskedFor = 0;
	}
	const int32 Item = V.Page == 0 ? V.Selected : 0;
	const bool bWanted = Item != 0 && Item == AmountAskedFor && V.AmountMax > 1 && Item != AmountClosedFor && Row && Row->FindSlot(Item).IsValid();
	if (!bWanted)
	{
		HideAmountBox();
		if (Item != AmountClosedFor)
		{
			AmountClosedFor = 0;
		}
		return;
	}
	const int32 Step = PersonalUIScale::Step();
	if (!AmountBox || AmountFor != Item || AmountStep != Step)
	{
		HideAmountBox();
		FACEWorldObject Obj;
		const FString Name = Src().Object && Src().Object(Item, Obj) ? ACERetailObjectNames::Name(Obj) : FString();
		const TWeakPtr<SPersonalUIVendor> Weak = SharedThis(this);
		SAssignNew(AmountBox, SPersonalUIAmountBox).Name(Name).Value(V.Amount).MaxValue(V.AmountMax).ForceLook(ForceLook)
			.OnChanged(FOnPersonalUIIndex::CreateLambda([](int32 Amount) { PersonalUIVendor::SetAmount(Amount); }))
			.OnClose(FSimpleDelegate::CreateLambda([Weak, Item]
			{
				if (const TSharedPtr<SPersonalUIVendor> Self = Weak.Pin())
				{
					Self->AmountClosedFor = Item;
					Self->AmountAskedFor = 0;
				}
			}));
		AmountFor = Item;
		AmountStep = Step;
	}
	// Fixes before the merge (gvbz, 2026-12-01): the box is its own piece over every window (PersonalUIAmountWindow), under the item's
	// slot as the Backpack's split window is. It follows the slot; while the slot is scrolled out of the row it is not shown.
	FSlateRect SlotRect;
	if (SlotRectForTests.IsSet())
	{
		SlotRect = SlotRectForTests.GetValue();
	}
	else
	{
		const FGeometry& G = Row->FindSlot(Item)->GetPaintSpaceGeometry();
		if (G.GetLocalSize().X <= 0.f || !Row->IsSlotInView(Item))
		{
			PersonalUIAmountWindow::Hide(this);
			return;
		}
		SlotRect = FSlateRect(FVector2D(G.GetAbsolutePosition()), FVector2D(G.GetAbsolutePosition() + G.GetAbsoluteSize()));
	}
	if (PersonalUIAmountWindow::Piece() != AmountBox)
	{
		PersonalUIAmountWindow::Show(AmountBox.ToSharedRef(), SPersonalUIAmountBox::SizePx(Step), SlotRect, this);
	}
	else
	{
		PersonalUIAmountWindow::SetSlot(SlotRect, this);
	}
}

bool SPersonalUIVendor::TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const
{
	using namespace PersonalUIBackpack;
	Out = FDropTarget();
	if (!GetPaintSpaceGeometry().IsUnderLocation(Absolute))
	{
		return false;
	}
	// Anywhere on the window: into the sell list (as retail's vendor window takes a drop anywhere on it).
	Out.Kind = EDropKind::Retail;
	Out.RetailKind = ERetailKind::VendorSell;
	Out.Point = Absolute;
	Out.bOwnWindow = true;
	return true;
}

void SPersonalUIVendor::Build()
{
	using namespace PersonalUIVendor;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	BuiltShape = ShapeNow();
	const FRetailVendor V = ReadNow();
	BuiltAmount = V.Amount;
	BuiltSelected = V.Selected;
	BuiltSellSelected = V.SellSelected;
	BuiltAmountMax = V.AmountMax;
	// The same list built again (the funds changed after a purchase, a list changed): the row keeps its scroll position.
	const float KeptOffset = Row && V.Vendor == BuiltVendor && V.Page == BuiltPage && V.Filter == BuiltFilter ? Row->GetOffsetPx() : 0.f;
	BuiltVendor = V.Vendor;
	BuiltPage = V.Page;
	BuiltFilter = V.Filter;
	CostBlocks.Reset();
	NameBlock.Reset();
	++BuildCount;
	const FSource& Source = Src();
	Buttons.Reset();
	Texts.Reset();
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	// The inside's width (whole slots) and how far the pieces at the right moved from their places in the 900 css px wide window.
	const int32 InsideW = InsidePx(Step).X;
	const int32 Shift = InsideW - Css(900.f, Step);
	Canvas->SetSizePx(FIntPoint(InsideW, Css(204.f, Step)));
	const TWeakPtr<SPersonalUIVendor> Weak = SharedThis(this);

	// The tabs (section tabs, 2 css px from the top) and Close (24) at 874,5.
	// 2026-11-30 (gvbz, audit): the tabs are the main menu window's section tabs: the same piece, size and padding (SPersonalUITab's own
	// width for its label, the tab height, each tab from the rounded sum of the widths before it, as SPersonalUITabs lays a row out), side
	// by side from 0 at 2 css px, ending on the band's line. Before: 8 css px wider each, the selected one 1 css px taller.
	// Audit fixes 2 (gvbz, 2026-11-30): the row is the main menu window's own tab row (SPersonalUITabs) across the inside, so its line is
	// drawn as there: along the row's foot from the selected tab's foot corners to both sides of the window, under the close button.
	TabWidgets.Reset();
	{
		SAssignNew(TabRow, SPersonalUITabs).bSection(true).Tabs({TEXT("Items"), TEXT("Buying"), TEXT("Selling")}).Selected(V.Page).TopCss(PersonalUIMenu::TitleTabsTopCss).WidthPx(InsideW)
			.ForceLook(ForceLook).OnTabClicked(FOnPersonalUIIndex::CreateLambda([](int32 Index) { PersonalUIVendor::PickTab(Index); }));
		Canvas->Add(TabRow.ToSharedRef(), FIntRect(0, 0, InsideW, PersonalUIMenu::SectionRowPx(Step)));
		TabWidgets = TabRow->GetTabs();
	}
	SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close).ForceLook(ForceLook)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIVendor::CloseByPlayer(TEXT("close")); }));
	const int32 B = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
	// Long check fixes (plan 46): the tabs and Close where the main menu window has them.
	Canvas->Add(CloseButton.ToSharedRef(), PersonalUIMenu::ClosePx(InsideW, Step));

	FTexts T = TextsFor(V, Source.Object);
	if (V.Page == 0 && T.CostParts.Num() == 0)
	{
		// Nothing selected: the price line's texts are there, empty, for the next selection.
		T.CostParts.SetNum(5);
	}
	const TArray<TPair<FString, bool>> ButtonSpecs = ButtonsFor(V);
	ButtonCan.Reset();
	for (const TPair<FString, bool>& Spec : ButtonSpecs)
	{
		ButtonCan.Add(Spec.Key, Spec.Value);
	}
	const int32 ButtonH = Css(32.f, Step);
	auto AddButton = [&](const FString& Label, FIntPoint At, float WidthCss)
	{
		bool bCan = false;
		for (const TPair<FString, bool>& Spec : ButtonSpecs)
		{
			if (Spec.Key == Label)
			{
				bCan = Spec.Value;
			}
		}
		TSharedRef<SPersonalUIButton> Button = SNew(SPersonalUIButton).Text(FText::FromString(Label)).Color(EPersonalUIButtonColor::Red)
			.FixedWidthPx(Css(WidthCss, Step))
			.bWaiting_Lambda([Weak, Label]
			{
				// Whether it can be used follows the selection without a build (UpdateSelection).
				const TSharedPtr<SPersonalUIVendor> Self = Weak.Pin();
				return !Self || !Self->ButtonCan.FindRef(Label);
			})
			.ForceState(ForceLook.IsSet() ? TOptional<EPersonalUIButtonState>(bCan ? EPersonalUIButtonState::Ready : EPersonalUIButtonState::Waiting) : TOptional<EPersonalUIButtonState>())
			.OnClicked(FSimpleDelegate::CreateLambda([Label] { PersonalUIVendor::Press(Label); }));
		Canvas->Add(Button, FIntRect(At.X, At.Y, At.X + Css(WidthCss, Step), At.Y + ButtonH));
		Buttons.Add(Label, Button);
	};
	if (V.Page == 0)
	{
		// The category drop-down (green, 190) at 14,48: the categories in stock in retail's order.
		TArray<FString> Options;
		int32 Chosen = 0;
		for (int32 I = 0; I < V.Filters.Num(); ++I)
		{
			const int32 F = V.Filters[I];
			Options.Add(F >= 0 && F < UE_ARRAY_COUNT(ACERetailVendorCategories::Categories) ? FString(ACERetailVendorCategories::Categories[F].Name) : FString());
			Chosen = F == V.Filter ? I : Chosen;
		}
		SAssignNew(Category, SPersonalUISelect).bGreen(true).WidthCss(190).Options(Options).Selected(Chosen).MaxRows(18).ForceLook(ForceLook)
			.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([](int32 Index) { PersonalUIVendor::PickCategory(Index); }));
		Canvas->Add(Category.ToSharedRef(), FIntRect(Css(14.f, Step), Css(48.f, Step), Css(204.f, Step), Css(80.f, Step)));
		// The name (yellow) centered across 218 to 759 at 48; the price under it at 73.
		const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
		const int32 LineH = Css(21.f, Step);
		PersonalUIFonts::FSpec NameSpec = Body;
		NameSpec.bBold = true;
		const FSlateFontInfo NameFont = PersonalUIFonts::Font(NameSpec);
		const int32 NameTop = PersonalUITextCenter::TextTopPx(0.f, float(LineH), NameFont, Step);
		TSharedRef<SWidget> NameText = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(FMath::Max(0, NameTop)), 0.f, 0.f)
			.Visibility(EVisibility::HitTestInvisible)[SAssignNew(NameBlock, STextBlock).Text(FText::FromString(T.Name)).Font(NameFont).ColorAndOpacity(FSlateColor(NameColor()))];
		Canvas->Add(NameText, FIntRect(Css(218.f, Step), Css(48.f, Step), Shift + Css(759.4f, Step), Css(48.f, Step) + LineH));
		Texts.Add(TEXT("name"), NameText);
		TSharedRef<SWidget> Cost = PartsLine(T.CostParts, HAlign_Center, Css(17.f, Step), Step, &CostBlocks);
		Canvas->Add(Cost, FIntRect(Css(218.f, Step), Css(73.f, Step), Shift + Css(759.4f, Step), Css(90.f, Step)));
		Texts.Add(TEXT("cost"), Cost);
		AddButton(TEXT("Buy"), FIntPoint(Shift + Css(773.4f, Step), Css(48.f, Step)), 112.6f);
		AddButton(TEXT("Add to List"), FIntPoint(Shift + Css(773.4f, Step), Css(86.f, Step)), 112.6f);
	}
	else
	{
		Category.Reset();
		AddButton(TEXT("Clear Item"), FIntPoint(Css(14.f, Step), Css(48.f, Step)), 120.f);
		AddButton(TEXT("Clear List"), FIntPoint(Css(14.f, Step), Css(86.f, Step)), 120.f);
		// The two lines right-aligned to 752, at 63 and 86.
		TSharedRef<SWidget> One = PartsLine(T.LineOne, HAlign_Right, Css(17.f, Step), Step);
		Canvas->Add(One, FIntRect(Css(220.f, Step), Css(63.f, Step), Shift + Css(752.f, Step), Css(80.f, Step)));
		Texts.Add(TEXT("line one"), One);
		TSharedRef<SWidget> Two = PartsLine(T.LineTwo, HAlign_Right, Css(17.f, Step), Step);
		Canvas->Add(Two, FIntRect(Css(220.f, Step), Css(86.f, Step), Shift + Css(752.f, Step), Css(103.f, Step)));
		Texts.Add(TEXT("line two"), Two);
		AddButton(V.Page == 1 ? TEXT("Buy") : TEXT("Sell"), FIntPoint(Shift + Css(766.f, Step), Css(48.f, Step)), 120.f);
		AddButton(V.Page == 1 ? TEXT("Buy All") : TEXT("Sell All"), FIntPoint(Shift + Css(766.f, Step), Css(86.f, Step)), 120.f);
	}

	// The row at 14,128: SlotsShown whole slots wide (888 by 62 css px at 100%), that many slots at least.
	TArray<FPersonalUIRowSlot> Slots;
	for (const TPair<int32, int32>& P : RowFor(V))
	{
		FACEWorldObject Obj;
		if (Source.Object && Source.Object(P.Value, Obj))
		{
			Slots.Add(PersonalUIServerRow::SlotFor(Obj, P.Key > 0 ? P.Key : -1));
		}
	}
	const bool bSellPage = V.Page == 2;
	const int32 SelectedNow = bSellPage ? V.SellSelected : V.Selected;
	SPersonalUIServerRow::FArguments RowArgs;
	RowArgs.FitSlots(SlotsShown).Slots(Slots).MinSlots(SlotsShown).bBar(true).ForceLook(ForceLook).ForceThumbCss(ForceThumbCss)
		.IsSelected([bSellPage](int32 Guid)
		{
			const FRetailVendor Now = ReadNow();
			return Guid == (bSellPage ? Now.SellSelected : Now.Selected);
		})
		.OnClicked(FOnPersonalUIGuid::CreateLambda([](int32 Guid) { PersonalUIVendor::ItemClicked(Guid); }))
		.OnDoubleClicked(FOnPersonalUIGuid::CreateLambda([](int32 Guid) { PersonalUIVendor::ItemDoubleClicked(Guid); }))
		.OnRightClicked(FOnPersonalUIGuidPoint::CreateLambda([Weak](int32 Guid, FVector2D At)
		{
			if (const TSharedPtr<SPersonalUIVendor> Self = Weak.Pin())
			{
				Self->OpenMenu(Guid, At);
			}
		}));
	if (bSellPage)
	{
		// Retail: only the sell list's rows can be dragged (out of it).
		RowArgs.OnDragBegun(FOnPersonalUIGuidPoint::CreateLambda([](int32 Guid, FVector2D At)
		{
			PersonalUIBackpack::BeginOutDrag({Guid}, At, [Guid](const PersonalUIBackpack::FDropTarget& Where) { PersonalUIVendor::SellRowDropped(Guid, Where); });
		}));
	}
	(void)SelectedNow;
	Row = SArgumentNew(RowArgs, SPersonalUIServerRow);
	Row->SetOffsetPx(KeptOffset);
	Canvas->Add(Row.ToSharedRef(), FIntRect(Css(14.f, Step), Css(128.f, Step), Css(14.f, Step) + SPersonalUIServerRow::WidthPxForSlots(SlotsShown, Step),
		Css(128.f, Step) + SPersonalUIServerRow::HeightPx(true, Step)));

	SAssignNew(Anchor, SPersonalUIPopupAnchor)[Canvas.ToSharedRef()];
	// The amount box is not part of the content (PersonalUIAmountWindow): a build leaves it as it is.
	ChildSlot[Anchor.ToSharedRef()];
}
