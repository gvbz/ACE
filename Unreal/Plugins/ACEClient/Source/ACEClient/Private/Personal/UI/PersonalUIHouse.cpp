// Housing windows (plan 45, 2026-12-09): the House window (PersonalUIHouse.h).
#include "Personal/UI/PersonalUIHouse.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIConfirm.h"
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
#include "HAL/IConsoleManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIHouseData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The vendor window's green numbers (the reference's). */
	FLinearColor Green() { return FLinearColor(FColor(121, 210, 121)); }

	FString Num(int64 Value)
	{
		return FText::AsNumber(Value).ToString();
	}

	/** A box that reports the pointer coming and going (the owner line's tooltip). */
	class SHover : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHover) {}
			SLATE_EVENT(FSimpleDelegate, OnEnter)
			SLATE_EVENT(FSimpleDelegate, OnLeave)
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			OnEnter = InArgs._OnEnter;
			OnLeave = InArgs._OnLeave;
			ChildSlot[InArgs._Content.Widget];
		}
		virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
			OnEnter.ExecuteIfBound();
		}
		virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override
		{
			SCompoundWidget::OnMouseLeave(MouseEvent);
			OnLeave.ExecuteIfBound();
		}

	private:
		FSimpleDelegate OnEnter;
		FSimpleDelegate OnLeave;
	};
}

namespace PersonalUIHouse
{
using namespace PersonalUIHouseData;
using FRetailHouse = FPersonalNewInterface::FRetailHouse;
using FRetailHouseLine = FPersonalNewInterface::FRetailHouseLine;
using EHouseAct = FPersonalNewInterface::EHouseAct;

namespace
{
	struct FState
	{
		TOptional<FSource> TestSource;
		bool bOpen = false;
		int32 OpenLord = 0;
		int32 DropId = INDEX_NONE;
		bool bClosingOwn = false;
		/** The text lines of the tab shown (the window's height follows them). */
		int32 Lines = 1;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: house %s"), *Text);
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
			Game.Read = [](FRetailHouse& Out) { return FPersonalNewInterface::ReadRetailHouse(PersonalUIServerWindows::Binder(), Out); };
			Game.Act = [](EHouseAct Act, int32 A, int32 Amount) { FPersonalNewInterface::RetailHouseAct(PersonalUIServerWindows::Binder(), Act, A, Amount); };
			Game.Object = [](int32 Guid, FACEWorldObject& Out)
			{
				UACEClientSubsystem* C = PersonalUIServerWindows::Client();
				return C && C->GetWorldObject(Guid, Out);
			};
			Game.Examine = [](int32 Guid) { PersonalUIServerRow::ExamineInGame(Guid); };
		}
		return Game;
	}

	FRetailHouse ReadNow()
	{
		FRetailHouse H;
		if (Src().Read)
		{
			Src().Read(H);
		}
		return H;
	}

	void Act(EHouseAct Act, int32 A = 0, int32 Amount = 0)
	{
		if (Src().Act)
		{
			Src().Act(Act, A, Amount);
		}
	}

	TSharedPtr<SPersonalUIHouse> Content()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId);
		return Frame ? SPersonalUIHouse::FindIn(Frame->GetContent()) : nullptr;
	}

	void OpenWindow()
	{
		if (!PersonalUIWindows::HasLayer() && !S().TestSource.IsSet())
		{
			return;
		}
		PersonalUIWindows::Open(MakeSpec(), SNew(SPersonalUIHouse));
	}
}

FLinearColor EnoughColor()
{
	return Green();
}

FLinearColor ShortColor()
{
	// The mock-up's yellow (Mockups_2026-12-10_housing.py, YELLOW).
	return FLinearColor(FColor(230, 200, 90));
}

int32 TextLines(const FRetailHouse& H)
{
	return 1 + H.Lines.Num();
}

float InsideHeightCss(int32 Lines)
{
	return 204.f + LinePitchCss * float(FMath::Max(0, Lines - 3));
}

FIntPoint InsidePx(int32 Step, int32 Lines)
{
	// The vendor's width: 14, the row of SlotsShown whole slots, 14.
	return FIntPoint(2 * Css(14.f, Step) + SPersonalUIServerRow::WidthPxForSlots(SlotsShown, Step), Css(InsideHeightCss(Lines), Step));
}

void SetSourceForTests(const FSource* Source)
{
	S().TestSource = Source ? TOptional<FSource>(*Source) : TOptional<FSource>();
}

TArray<FPart> OwnerLine(const FRetailHouse& H)
{
	if (H.OwnerName.IsEmpty())
	{
		return {{TEXT("Owner: "), PersonalUIText::Ink()}, {TEXT("None"), PersonalUIText::InkMuted()}};
	}
	return {{TEXT("Owner: "), PersonalUIText::Ink()}, {H.OwnerName, Green()}};
}

TArray<FPart> RequirementLine(const FRetailHouseLine& Line)
{
	const bool bEnough = Line.Given >= int64(Line.Required);
	return {{Num(Line.Given), bEnough ? EnoughColor() : ShortColor()}, {FString::Printf(TEXT(" / %s %s"), *Num(Line.Required), *Line.Name), PersonalUIText::Ink()}};
}

FString PayLabel(const FRetailHouse& H)
{
	return H.bRentTab ? TEXT("Pay Maintenance") : TEXT("Buy House");
}

TArray<TPair<FString, bool>> ButtonsFor(const FRetailHouse& H)
{
	const bool bSelected = H.Selected != 0 && H.Items.Contains(H.Selected);
	// The payment button: retail's CanPayHouse, and no split waiting (as retail's button).
	return {{TEXT("Clear Item"), bSelected}, {TEXT("Clear List"), H.Items.Num() > 0}, {PayLabel(H), H.bCanPay && !H.bSplitting}};
}

void Press(const FString& Button)
{
	const FRetailHouse H = ReadNow();
	for (const TPair<FString, bool>& B : ButtonsFor(H))
	{
		if (B.Key == Button && !B.Value)
		{
			Log(FString::Printf(TEXT("%s: not available"), *Button));
			return;
		}
	}
	Log(FString::Printf(TEXT("%s (%s)"), *Button, H.bRentTab ? TEXT("Maintenance") : TEXT("Buy")));
	if (Button == TEXT("Clear Item"))
	{
		Act(EHouseAct::ClearItem);
	}
	else if (Button == TEXT("Clear List"))
	{
		Act(EHouseAct::ClearList);
	}
	else if (Button == PayLabel(H))
	{
		Act(EHouseAct::Pay);
	}
	if (const TSharedPtr<SPersonalUIHouse> C = Content())
	{
		C->Refresh();
	}
}

void PickTab(int32 Tab)
{
	const FRetailHouse Before = ReadNow();
	Act(EHouseAct::Tab, Tab);
	const FRetailHouse After = ReadNow();
	if (After.bRentTab != (Tab == 1))
	{
		Log(FString::Printf(TEXT("tab %d: not taken (%s)"), Tab, Before.bSplitting ? TEXT("a split waits") : Before.bQuestion ? TEXT("the question is open") : TEXT("retail's")));
	}
	// The tab row shows what retail shows (a tab not taken is drawn as before).
	if (const TSharedPtr<SPersonalUIHouse> C = Content())
	{
		C->Refresh(true);
	}
}

void ItemClicked(int32 Guid)
{
	Act(EHouseAct::Select, Guid);
}

void ItemDoubleClicked(int32 Guid)
{
	Log(FString::Printf(TEXT("double click 0x%08X: taken out of the row"), uint32(Guid)));
	Act(EHouseAct::Remove, Guid);
}

void RowItemDropped(int32 Guid, const PersonalUIBackpack::FDropTarget& Where)
{
	using namespace PersonalUIBackpack;
	// Retail's drag of a slot out of the row: let go outside the window, the item comes out of the row (it never left its pack).
	if (Where.bOwnWindow && Where.RetailKind == ERetailKind::House)
	{
		return;
	}
	Log(FString::Printf(TEXT("row item 0x%08X dragged out: taken out of the row"), uint32(Guid)));
	Act(EHouseAct::Remove, Guid);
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
	Act(EHouseAct::Close);
	if (PersonalUIWindows::IsOpen(WindowId))
	{
		PersonalUIWindows::Close(WindowId, Source);
	}
	St.bClosingOwn = false;
	St.OpenLord = 0;
	PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
	Log(FString::Printf(TEXT("closed (%s): retail's close"), Source));
}

bool IsOpen()
{
	return S().bOpen;
}

FPersonalUIWindowSpec MakeSpec()
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = WindowId;
	// The vendor window's spec: the tab row is the head, its own Close at the right, snaps, not sizable, the vendor's first place.
	Spec.Title.Reset();
	Spec.bClose = false;
	Spec.bPin = false;
	Spec.bSnaps = true;
	Spec.Resize = EPersonalUIResize::None;
	Spec.DefaultInsideCss = FVector2D(916.0, 204.0);
	// The height follows the text lines of the tab shown (22 css px for each line over three).
	Spec.InsidePxAt = [](int32 Step) { return InsidePx(Step, S().Lines); };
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
		const TSharedPtr<SPersonalUIHouse> C = Content();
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
	St.OpenLord = 0;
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
	const FRetailHouse H = ReadNow();
	St.Lines = TextLines(H);
	if (H.Lord != 0 && (!St.bOpen || St.OpenLord != H.Lord))
	{
		St.bOpen = true;
		St.OpenLord = H.Lord;
		OpenWindow();
		PersonalUIServerWindows::OnCursorWindowOpened(WindowId);
		Log(FString::Printf(TEXT("opened 0x%08X (%s)"), uint32(H.Lord), H.bRentTab ? TEXT("Maintenance") : TEXT("Buy")));
	}
	else if (H.Lord == 0 && St.bOpen)
	{
		// Retail closed it (walking away, a vendor, loot, trade or salvage window, the server): the window follows.
		Log(TEXT("closed (retail's state)"));
		Reset();
		return;
	}
	if (St.bOpen && !PersonalUIWindows::IsOpen(WindowId) && PersonalUIWindows::HasLayer())
	{
		OpenWindow();
	}
	if (const TSharedPtr<SPersonalUIHouse> C = Content())
	{
		C->Refresh();
	}
}

FString Describe()
{
	if (!S().bOpen)
	{
		return TEXT("house closed");
	}
	const FRetailHouse H = ReadNow();
	FString Lines;
	for (const FRetailHouseLine& L : H.Lines)
	{
		Lines += FString::Printf(TEXT("%s%lld/%d %s"), Lines.IsEmpty() ? TEXT("") : TEXT(", "), L.Given, L.Required, *L.Name);
	}
	FString Items;
	for (const int32 Guid : H.Items)
	{
		Items += FString::Printf(TEXT("%s0x%08X"), Items.IsEmpty() ? TEXT("") : TEXT(" "), uint32(Guid));
	}
	return FString::Printf(TEXT("house open: 0x%08X %s, owner '%s', type %d; %s; items [%s], selected 0x%08X; can pay %d, split %d, question %d"),
		uint32(H.Lord), H.bRentTab ? TEXT("Maintenance") : TEXT("Buy"), *H.OwnerName, H.Type, *Lines, *Items, uint32(H.Selected), H.bCanPay ? 1 : 0,
		H.bSplitting ? 1 : 0, H.bQuestion ? 1 : 0);
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.House"),
		TEXT("Housing windows: the House window. log; tab <0|1>; select <n> (the row's nth item); double <n>; button <label> (Clear Item, Clear List, "
			"Buy House, Pay Maintenance); close; where <tab n|item n|button label|close|owner|answer label> (a piece's middle, desktop pixels, for a real click; answer: the open question's button)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			const FString Rest = Args.Num() > 1 ? FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")) : FString();
			const int32 N = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
			const FRetailHouse H = ReadNow();
			const int32 Item = H.Items.IsValidIndex(N - 1) ? H.Items[N - 1] : 0;
			if (Verb == TEXT("tab")) PickTab(N);
			else if (Verb == TEXT("select")) ItemClicked(Item);
			else if (Verb == TEXT("double")) ItemDoubleClicked(Item);
			else if (Verb == TEXT("button")) Press(Rest);
			else if (Verb == TEXT("close")) CloseByPlayer(TEXT("console"));
			else if (Verb == TEXT("where"))
			{
				const TSharedPtr<SPersonalUIHouse> C = Content();
				TSharedPtr<SWidget> Piece;
				const FString What = Args.IsValidIndex(1) ? Args[1].ToLower() : FString();
				const int32 M = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0;
				if (C)
				{
					if (What == TEXT("tab") && C->GetTab(M)) Piece = C->GetTab(M);
					else if (What == TEXT("item") && C->GetRow()) Piece = C->GetRow()->GetSlot(M - 1);
					else if (What == TEXT("button")) Piece = C->GetButton(FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")));
					else if (What == TEXT("close")) Piece = C->GetCloseButton();
					else if (What == TEXT("owner")) Piece = C->GetOwnerPiece();
				}
				if (What == TEXT("answer"))
				{
					// The open question's button by its label (Buy House, Pay Maintenance, Cancel), for a real click in a test run.
					const FString Label = FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" "));
					if (const TSharedPtr<SPersonalUIConfirm> Q = PersonalUIQuestion::Current())
					{
						for (const TSharedPtr<SPersonalUIButton>& Button : Q->GetButtons())
						{
							if (Button && Button->GetText().ToString() == Label)
							{
								Piece = Button;
							}
						}
					}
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

void SPersonalUIHouse::Construct(const FArguments& InArgs)
{
	ForceLook = InArgs._ForceLook;
	ForceThumbCss = InArgs._ForceThumbCss;
	Build();
}

TSharedPtr<SPersonalUIHouse> SPersonalUIHouse::FindIn(const TSharedPtr<SWidget>& Content)
{
	if (!Content)
	{
		return nullptr;
	}
	if (Content->GetType() == FName(TEXT("SPersonalUIHouse")))
	{
		return StaticCastSharedPtr<SPersonalUIHouse>(Content);
	}
	FChildren* Children = Content->GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (const TSharedPtr<SPersonalUIHouse> Found = FindIn(Children->GetChildAt(I)))
		{
			return Found;
		}
	}
	return nullptr;
}

TSharedPtr<SPersonalUIButton> SPersonalUIHouse::GetButton(const FString& Label) const
{
	const TSharedPtr<SPersonalUIButton>* B = Buttons.Find(Label);
	return B ? *B : nullptr;
}

FString SPersonalUIHouse::GetLineShown(int32 Index) const
{
	FString Out;
	if (LineBlocks.IsValidIndex(Index))
	{
		for (const TSharedPtr<STextBlock>& Block : LineBlocks[Index])
		{
			Out += Block ? Block->GetText().ToString() : FString();
		}
	}
	return Out;
}

TArray<FLinearColor> SPersonalUIHouse::GetLineColors(int32 Index) const
{
	TArray<FLinearColor> Out;
	if (LineBlocks.IsValidIndex(Index))
	{
		for (const TSharedPtr<STextBlock>& Block : LineBlocks[Index])
		{
			Out.Add(Block ? Block->GetColorAndOpacity().GetSpecifiedColor() : FLinearColor::Transparent);
		}
	}
	return Out;
}

FString SPersonalUIHouse::ShapeNow() const
{
	using namespace PersonalUIHouse;
	const FRetailHouse H = ReadNow();
	// Everything drawn but the selection (the slots' marker reads it) and the buttons' state (read in place).
	FString Shape = FString::Printf(TEXT("%d|%d|%s|%d|"), H.Lord, H.bRentTab ? 1 : 0, *H.OwnerName, H.Type);
	for (const FRetailHouseLine& L : H.Lines) Shape += FString::Printf(TEXT("%lld/%d %s,"), L.Given, L.Required, *L.Name);
	Shape += TEXT("|");
	for (const int32 Guid : H.Items)
	{
		FACEWorldObject Obj;
		const int32 Stack = Src().Object && Src().Object(Guid, Obj) ? Obj.StackSize : 0;
		Shape += FString::Printf(TEXT("%d:%d,"), Guid, Stack);
	}
	return Shape;
}

void SPersonalUIHouse::Refresh(bool bForce)
{
	using namespace PersonalUIHouse;
	const FString Shape = ShapeNow();
	if (bForce || Shape != BuiltShape || PersonalUIScale::Step() != BuiltStep)
	{
		Build();
		return;
	}
	const FRetailHouse H = ReadNow();
	ButtonCan.Reset();
	for (const TPair<FString, bool>& B : ButtonsFor(H))
	{
		ButtonCan.Add(B.Key, B.Value);
	}
}

void SPersonalUIHouse::OpenMenu(int32 Guid, FVector2D AbsoluteAt)
{
	using namespace PersonalUIHouse;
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

void SPersonalUIHouse::ShowOwnerTip(bool bShow)
{
	if (!Anchor)
	{
		return;
	}
	if (!bShow || !bOwnerCut || !OwnerPiece)
	{
		if (Anchor->IsOpen() && !Anchor->IsMenuOpen())
		{
			Anchor->Close();
		}
		return;
	}
	// The whole name, in the palette's one-line plate under the line (as the Character pages' tooltips).
	const FGeometry& G = OwnerPiece->GetPaintSpaceGeometry();
	const int32 Step = PersonalUIScale::Step();
	Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(OwnerTip)),
		FVector2D(G.GetAbsolutePosition()) + FVector2D(0.0, G.GetAbsoluteSize().Y + PersonalUIHouseData::Css(4.f, Step)), false);
}

bool SPersonalUIHouse::TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const
{
	using namespace PersonalUIBackpack;
	Out = FDropTarget();
	if (!GetPaintSpaceGeometry().IsUnderLocation(Absolute))
	{
		return false;
	}
	// Anywhere on the window: into the row (as retail's panel takes a drop on its list).
	Out.Kind = EDropKind::Retail;
	Out.RetailKind = ERetailKind::House;
	Out.Point = Absolute;
	Out.bOwnWindow = true;
	return true;
}

void SPersonalUIHouse::Build()
{
	using namespace PersonalUIHouse;
	using namespace PersonalUIHouseData;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	BuiltShape = ShapeNow();
	const FRetailHouse H = ReadNow();
	// The same row built again (an item given or taken out): it keeps its scroll position.
	const float KeptOffset = Row && H.Lord == BuiltLord && H.bRentTab == bBuiltRent ? Row->GetOffsetPx() : 0.f;
	BuiltLord = H.Lord;
	bBuiltRent = H.bRentTab;
	++BuildCount;
	const FSource& Source = Src();
	Buttons.Reset();
	LineBlocks.Reset();
	OwnerPiece.Reset();
	OwnerTip.Reset();
	bOwnerCut = false;
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	const int32 Lines = TextLines(H);
	const FIntPoint Inside = InsidePx(Step, Lines);
	const int32 InsideW = Inside.X;
	// How far the pieces at the right moved from their places in a 900 css px window (as the vendor's).
	const int32 Shift = InsideW - Css(900.f, Step);
	// Below the text: 22 css px for each line over three (the slot row moves down).
	const int32 Extra = Inside.Y - Css(204.f, Step);
	Canvas->SetSizePx(Inside);
	const TWeakPtr<SPersonalUIHouse> Weak = SharedThis(this);

	// The tabs: the vendor's tab row (the main menu window's section tabs) across the inside; Close (24) at 874,5.
	TabWidgets.Reset();
	SAssignNew(TabRow, SPersonalUITabs).bSection(true).Tabs({TEXT("Buy"), TEXT("Maintenance")}).Selected(H.bRentTab ? 1 : 0).TopCss(PersonalUIMenu::TitleTabsTopCss).WidthPx(InsideW)
		.ForceLook(ForceLook).OnTabClicked(FOnPersonalUIIndex::CreateLambda([](int32 Index) { PersonalUIHouse::PickTab(Index); }));
	Canvas->Add(TabRow.ToSharedRef(), FIntRect(0, 0, InsideW, PersonalUIMenu::SectionRowPx(Step)));
	TabWidgets = TabRow->GetTabs();
	SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close).ForceLook(ForceLook)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIHouse::CloseByPlayer(TEXT("close")); }));
	const int32 B = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
	// Long check fixes (plan 46): the tabs and Close where the main menu window has them.
	Canvas->Add(CloseButton.ToSharedRef(), PersonalUIMenu::ClosePx(InsideW, Step));

	// The buttons: Clear Item and Clear List (120) at 14,48 and 14,86, as the vendor's; the payment button (150) ending where the mock-up
	// ends it (900 css px in the 916 window at 100%).
	const TArray<TPair<FString, bool>> ButtonSpecs = ButtonsFor(H);
	ButtonCan.Reset();
	for (const TPair<FString, bool>& Spec : ButtonSpecs)
	{
		ButtonCan.Add(Spec.Key, Spec.Value);
	}
	const int32 ButtonH = Css(32.f, Step);
	auto AddButton = [&](const FString& Label, FIntPoint At, float WidthCss)
	{
		const bool bCan = ButtonCan.FindRef(Label);
		TSharedRef<SPersonalUIButton> Button = SNew(SPersonalUIButton).Text(FText::FromString(Label)).Color(EPersonalUIButtonColor::Red)
			.FixedWidthPx(Css(WidthCss, Step))
			.bWaiting_Lambda([Weak, Label]
			{
				const TSharedPtr<SPersonalUIHouse> Self = Weak.Pin();
				return !Self || !Self->ButtonCan.FindRef(Label);
			})
			.ForceState(ForceLook.IsSet() ? TOptional<EPersonalUIButtonState>(bCan ? EPersonalUIButtonState::Ready : EPersonalUIButtonState::Waiting) : TOptional<EPersonalUIButtonState>())
			.OnClicked(FSimpleDelegate::CreateLambda([Label] { PersonalUIHouse::Press(Label); }));
		Canvas->Add(Button, FIntRect(At.X, At.Y, At.X + Css(WidthCss, Step), At.Y + ButtonH));
		Buttons.Add(Label, Button);
	};
	AddButton(TEXT("Clear Item"), FIntPoint(Css(14.f, Step), Css(48.f, Step)), 120.f);
	AddButton(TEXT("Clear List"), FIntPoint(Css(14.f, Step), Css(86.f, Step)), 120.f);
	const int32 PayX = Shift + Css(900.f - 16.f - PayWidthCss, Step);
	AddButton(PayLabel(H), FIntPoint(PayX, Css(48.f, Step)), PayWidthCss);

	// The text: right-aligned, ending 15 css px left of the button, lines 22 css px apart, the first 3 css px above the button's middle
	// (the mock-up's place).
	const PersonalUIFonts::FSpec Spec = PersonalUIFonts::Body();
	const FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
	const int32 LineH = PersonalUIFonts::LineHeightPx(Spec, Step);
	const int32 TextRight = PayX - Css(TextGapCss, Step);
	const int32 TextLeft = Css(150.f, Step);
	TArray<TArray<FPart>> AllLines;
	AllLines.Add(OwnerLine(H));
	for (const FRetailHouseLine& L : H.Lines)
	{
		AllLines.Add(RequirementLine(L));
	}
	// The owner's name too long for the room: cut with an ellipsis, shown whole in the tooltip (as retail's).
	if (!H.OwnerName.IsEmpty())
	{
		const FString Prefix = AllLines[0][0].Text;
		const int32 Room = TextRight - TextLeft - PersonalUIText::DrawnWidthPx(Prefix, Font, Step);
		FString Name = H.OwnerName;
		if (PersonalUIText::DrawnWidthPx(Name, Font, Step) > Room)
		{
			const FString Ellipsis(TEXT("\x2026"));
			while (Name.Len() > 1 && PersonalUIText::DrawnWidthPx(Name + Ellipsis, Font, Step) > Room)
			{
				Name.LeftChopInline(1);
			}
			Name += Ellipsis;
			bOwnerCut = true;
		}
		AllLines[0][1].Text = Name;
		OwnerTip = Prefix + H.OwnerName;
	}
	for (int32 I = 0; I < AllLines.Num(); ++I)
	{
		const int32 Middle = Css(61.f + LinePitchCss * float(I), Step);
		const int32 Top = Middle - LineH / 2;
		TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox);
		TArray<TSharedPtr<STextBlock>> Blocks;
		for (const FPart& Part : AllLines[I])
		{
			TSharedPtr<STextBlock> Block;
			Box->AddSlot().AutoWidth()[SAssignNew(Block, STextBlock).Text(FText::FromString(Part.Text)).Font(Font).ColorAndOpacity(FSlateColor(Part.Color))];
			Blocks.Add(Block);
		}
		LineBlocks.Add(Blocks);
		const int32 TextTop = PersonalUITextCenter::TextTopPx(0.f, float(LineH), Font, Step);
		TSharedRef<SWidget> Line = SNew(SBox).HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(FMath::Max(0, TextTop)), 0.f, 0.f)
			.Visibility(EVisibility::HitTestInvisible)[Box];
		if (I == 0)
		{
			// The owner line takes the pointer for its tooltip.
			TSharedRef<SWidget> Hover = SNew(PersonalUIHouseData::SHover)
				.OnEnter(FSimpleDelegate::CreateLambda([Weak] { if (const TSharedPtr<SPersonalUIHouse> Self = Weak.Pin()) Self->ShowOwnerTip(true); }))
				.OnLeave(FSimpleDelegate::CreateLambda([Weak] { if (const TSharedPtr<SPersonalUIHouse> Self = Weak.Pin()) Self->ShowOwnerTip(false); }))
				[SNew(SBox).HAlign(HAlign_Right)[SNew(SBox).Visibility(EVisibility::Visible)[Line]]];
			OwnerPiece = Hover;
			Canvas->Add(Hover, FIntRect(TextLeft, Top, TextRight, Top + LineH));
		}
		else
		{
			Canvas->Add(Line, FIntRect(TextLeft, Top, TextRight, Top + LineH));
		}
	}

	// The row at 14,128 (lower by 22 css px for each text line over three): SlotsShown whole slots, that many slots at least.
	TArray<FPersonalUIRowSlot> Slots;
	for (const int32 Guid : H.Items)
	{
		FACEWorldObject Obj;
		if (Source.Object && Source.Object(Guid, Obj))
		{
			Slots.Add(PersonalUIServerRow::SlotFor(Obj));
		}
	}
	SPersonalUIServerRow::FArguments RowArgs;
	RowArgs.FitSlots(SlotsShown).Slots(Slots).MinSlots(SlotsShown).bBar(true).ForceLook(ForceLook).ForceThumbCss(ForceThumbCss)
		.IsSelected([](int32 Guid) { return Guid != 0 && Guid == ReadNow().Selected; })
		.OnClicked(FOnPersonalUIGuid::CreateLambda([](int32 Guid) { PersonalUIHouse::ItemClicked(Guid); }))
		.OnDoubleClicked(FOnPersonalUIGuid::CreateLambda([](int32 Guid) { PersonalUIHouse::ItemDoubleClicked(Guid); }))
		.OnRightClicked(FOnPersonalUIGuidPoint::CreateLambda([Weak](int32 Guid, FVector2D At)
		{
			if (const TSharedPtr<SPersonalUIHouse> Self = Weak.Pin())
			{
				Self->OpenMenu(Guid, At);
			}
		}))
		.OnDragBegun(FOnPersonalUIGuidPoint::CreateLambda([](int32 Guid, FVector2D At)
		{
			// Retail: an item dragged out of the row comes out of it (the item never left its pack).
			PersonalUIBackpack::BeginOutDrag({Guid}, At, [Guid](const PersonalUIBackpack::FDropTarget& Where) { PersonalUIHouse::RowItemDropped(Guid, Where); });
		}));
	Row = SArgumentNew(RowArgs, SPersonalUIServerRow);
	Row->SetOffsetPx(KeptOffset);
	const int32 RowTop = Css(128.f, Step) + Extra;
	Canvas->Add(Row.ToSharedRef(), FIntRect(Css(14.f, Step), RowTop, Css(14.f, Step) + SPersonalUIServerRow::WidthPxForSlots(SlotsShown, Step),
		RowTop + SPersonalUIServerRow::HeightPx(true, Step)));

	SAssignNew(Anchor, SPersonalUIPopupAnchor)[Canvas.ToSharedRef()];
	ChildSlot[Anchor.ToSharedRef()];
}
