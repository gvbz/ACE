// New interface, server windows run 2 (2026-11-30): the salvage window (PersonalUISalvage.h).
#include "Personal/UI/PersonalUISalvage.h"
#include "Personal/UI/PersonalNewInterface.h"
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
#include "HAL/IConsoleManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUISalvageData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The reference's red for "Warning:". */
	FLinearColor WarningRed() { return FLinearColor(FColor(247, 102, 87)); }
}

namespace PersonalUISalvage
{
using namespace PersonalUISalvageData;
using FRetailSalvage = FPersonalNewInterface::FRetailSalvage;
using ESalvageAct = FPersonalNewInterface::ESalvageAct;

namespace
{
	struct FState
	{
		TOptional<FSource> TestSource;
		bool bOpen = false;
		int32 OpenTool = 0;
		int32 DropId = INDEX_NONE;
		bool bClosingOwn = false;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: salvage %s"), *Text);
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
			Game.Read = [](FRetailSalvage& Out) { return FPersonalNewInterface::ReadRetailSalvage(PersonalUIServerWindows::Binder(), Out); };
			Game.Act = [](ESalvageAct Act, int32 A) { return FPersonalNewInterface::RetailSalvageAct(PersonalUIServerWindows::Binder(), Act, A); };
			Game.Object = [](int32 Guid, FACEWorldObject& Out)
			{
				UACEClientSubsystem* C = PersonalUIServerWindows::Client();
				return C && C->GetWorldObject(Guid, Out);
			};
			Game.Examine = [](int32 Guid) { PersonalUIServerRow::ExamineInGame(Guid); };
		}
		return Game;
	}

	FRetailSalvage ReadNow()
	{
		FRetailSalvage V;
		if (Src().Read)
		{
			Src().Read(V);
		}
		return V;
	}

	bool Act(ESalvageAct Act, int32 A = 0)
	{
		return Src().Act && Src().Act(Act, A);
	}

	TSharedPtr<SPersonalUISalvage> Content()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId);
		return Frame ? SPersonalUISalvage::FindIn(Frame->GetContent()) : nullptr;
	}

	void OpenWindow()
	{
		if (!PersonalUIWindows::HasLayer() && !S().TestSource.IsSet())
		{
			return;
		}
		PersonalUIWindows::Open(MakeSpec(), SNew(SPersonalUISalvage));
	}
}

void SetSourceForTests(const FSource* Source)
{
	S().TestSource = Source ? TOptional<FSource>(*Source) : TOptional<FSource>();
}

void ItemClicked(int32 Guid)
{
	Act(ESalvageAct::Select, Guid);
}

void ItemDoubleClicked(int32 Guid)
{
	// Retail: a double click takes it out of the queue.
	Log(FString::Printf(TEXT("0x%08X taken out (double click)"), uint32(Guid)));
	Act(ESalvageAct::Remove, Guid);
}

void RowDropped(int32 Guid, const PersonalUIBackpack::FDropTarget& Where)
{
	using namespace PersonalUIBackpack;
	// Retail: dragged off the list, it is taken out of the queue (the item stays where it is).
	if (Where.bOwnWindow && Where.RetailKind == ERetailKind::Salvage)
	{
		return;
	}
	Log(FString::Printf(TEXT("0x%08X taken out (dragged out)"), uint32(Guid)));
	Act(ESalvageAct::Remove, Guid);
}

void PressSalvage()
{
	const FRetailSalvage V = ReadNow();
	if (V.Queue.IsEmpty())
	{
		Log(TEXT("Salvage: not available (empty)"));
		return;
	}
	Log(FString::Printf(TEXT("Salvage: %d items"), V.Queue.Num()));
	Act(ESalvageAct::Salvage);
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
	Act(ESalvageAct::Close);
	if (PersonalUIWindows::IsOpen(WindowId))
	{
		PersonalUIWindows::Close(WindowId, Source);
	}
	St.bClosingOwn = false;
	St.OpenTool = 0;
	PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
	Log(FString::Printf(TEXT("closed (%s)"), Source));
}

bool IsOpen()
{
	return S().bOpen;
}

FPersonalUIWindowSpec MakeSpec()
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = WindowId;
	Spec.Title.Reset();
	Spec.bClose = false;
	Spec.bPin = false;
	Spec.bSnaps = true;
	Spec.Resize = EPersonalUIResize::None;
	Spec.DefaultInsideCss = FVector2D(900.0, 106.0);
	Spec.DefaultPlace = FVector2D(0.5, 0.72);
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
		const TSharedPtr<SPersonalUISalvage> C = Content();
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
	St.OpenTool = 0;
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
	const FRetailSalvage V = ReadNow();
	if (V.Tool != 0 && (!St.bOpen || St.OpenTool != V.Tool))
	{
		St.bOpen = true;
		St.OpenTool = V.Tool;
		OpenWindow();
		PersonalUIServerWindows::OnCursorWindowOpened(WindowId);
		Log(FString::Printf(TEXT("opened for the Ust 0x%08X"), uint32(V.Tool)));
	}
	else if (V.Tool == 0 && St.bOpen)
	{
		Log(TEXT("closed (retail's state)"));
		Reset();
		return;
	}
	if (St.bOpen && !PersonalUIWindows::IsOpen(WindowId) && PersonalUIWindows::HasLayer())
	{
		OpenWindow();
	}
	if (const TSharedPtr<SPersonalUISalvage> C = Content())
	{
		C->Refresh();
	}
}

FString Describe()
{
	if (!S().bOpen)
	{
		return TEXT("salvage closed");
	}
	const FRetailSalvage V = ReadNow();
	TArray<FString> Items;
	for (const int32 G : V.Queue)
	{
		Items.Add(FString::Printf(TEXT("0x%08X"), uint32(G)));
	}
	return FString::Printf(TEXT("salvage open: the Ust 0x%08X, queue [%s]"), uint32(V.Tool), *FString::Join(Items, TEXT(", ")));
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.Salvage"),
		TEXT("New interface, server windows run 2: the salvage window. log; select <n>; double <n>; salvage; close; "
			"where <item n|salvage|close|box> (a piece's middle, desktop pixels, for a real click)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			const int32 N = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
			const FRetailSalvage V = ReadNow();
			const int32 Item = V.Queue.IsValidIndex(N - 1) ? V.Queue[N - 1] : 0;
			if (Verb == TEXT("select")) ItemClicked(Item);
			else if (Verb == TEXT("double")) ItemDoubleClicked(Item);
			else if (Verb == TEXT("salvage")) PressSalvage();
			else if (Verb == TEXT("close")) CloseByPlayer(TEXT("console"));
			else if (Verb == TEXT("where"))
			{
				const TSharedPtr<SPersonalUISalvage> C = Content();
				const FString What = Args.IsValidIndex(1) ? Args[1].ToLower() : FString();
				const int32 M = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0;
				TSharedPtr<SWidget> Piece;
				if (C)
				{
					if (What == TEXT("item") && C->GetRow()) Piece = C->GetRow()->GetSlot(M - 1);
					else if (What == TEXT("salvage")) Piece = C->GetSalvageButton();
					else if (What == TEXT("close")) Piece = C->GetCloseButton();
					else if (What == TEXT("box")) Piece = C->GetRow();
				}
				const FString Rest = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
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

void SPersonalUISalvage::Construct(const FArguments& InArgs)
{
	ForceLook = InArgs._ForceLook;
	Build();
}

TSharedPtr<SPersonalUISalvage> SPersonalUISalvage::FindIn(const TSharedPtr<SWidget>& Content)
{
	if (!Content)
	{
		return nullptr;
	}
	if (Content->GetType() == FName(TEXT("SPersonalUISalvage")))
	{
		return StaticCastSharedPtr<SPersonalUISalvage>(Content);
	}
	FChildren* Children = Content->GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (const TSharedPtr<SPersonalUISalvage> Found = FindIn(Children->GetChildAt(I)))
		{
			return Found;
		}
	}
	return nullptr;
}

FString SPersonalUISalvage::ShapeNow() const
{
	using namespace PersonalUISalvage;
	const FRetailSalvage V = ReadNow();
	FString Shape = FString::Printf(TEXT("%d|"), V.Tool);
	for (const int32 G : V.Queue)
	{
		Shape += FString::Printf(TEXT("%d,"), G);
	}
	return Shape;
}

void SPersonalUISalvage::Refresh(bool bForce)
{
	const FString Shape = ShapeNow();
	if (bForce || Shape != BuiltShape || PersonalUIScale::Step() != BuiltStep)
	{
		Build();
	}
}

void SPersonalUISalvage::OpenMenu(int32 Guid, FVector2D AbsoluteAt)
{
	using namespace PersonalUISalvage;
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

bool SPersonalUISalvage::TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const
{
	using namespace PersonalUIBackpack;
	Out = FDropTarget();
	if (!GetPaintSpaceGeometry().IsUnderLocation(Absolute))
	{
		return false;
	}
	Out.Kind = EDropKind::Retail;
	Out.RetailKind = ERetailKind::Salvage;
	Out.Point = Absolute;
	Out.bOwnWindow = true;
	return true;
}

void SPersonalUISalvage::Build()
{
	using namespace PersonalUISalvage;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	BuiltShape = ShapeNow();
	const FRetailSalvage V = ReadNow();
	const FSource& Source = Src();
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(FIntPoint(Css(900.f, Step), Css(106.f, Step)));
	const TWeakPtr<SPersonalUISalvage> Weak = SharedThis(this);

	// The warning at 14,14: "Warning:" in red, the rest in ink.
	{
		const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Body());
		const int32 LineH = Css(21.f, Step);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(LineH), Font, Step);
		Warning = SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(FMath::Max(0, Top)), 0.f, 0.f).Visibility(EVisibility::HitTestInvisible)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(WarningLead)).Font(PersonalUIFonts::Font({true, 14.f, 21.f, 0.f})).ColorAndOpacity(FSlateColor(WarningRed()))]
				+ SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock).Text(FText::FromString(WarningRest)).Font(Font).ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))]
			];
		Canvas->Add(Warning.ToSharedRef(), FIntRect(Css(14.f, Step), Css(12.f, Step), Css(760.f, Step), Css(12.f, Step) + LineH));
	}
	// Close (24) at 862,10.
	SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close).ForceLook(ForceLook)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUISalvage::CloseByPlayer(TEXT("close")); }));
	const int32 B = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
	Canvas->Add(CloseButton.ToSharedRef(), FIntRect(Css(862.f, Step), Css(10.f, Step), Css(862.f, Step) + B, Css(10.f, Step) + B));
	// The row at 14,44. After-merge build 1: SlotsShown whole slots wide, from the slot numbers as the vendor's row (762 by 48 at 100%);
	// the window and the Salvage button stay where they were. After-merge build 4b (standards 3.8): the chain bar under it when it holds more
	// than it shows (the window's inside ends where the bar does); with everything in view no part of it is there.
	TArray<FPersonalUIRowSlot> Slots;
	for (const int32 Guid : V.Queue)
	{
		FACEWorldObject Obj;
		if (Source.Object && Source.Object(Guid, Obj))
		{
			Slots.Add(PersonalUIServerRow::SlotFor(Obj));
		}
	}
	const bool bBar = Slots.Num() > SlotsShown;
	SPersonalUIServerRow::FArguments RowArgs;
	RowArgs.FitSlots(SlotsShown).Slots(Slots).MinSlots(SlotsShown).bBar(bBar).ForceLook(ForceLook)
		.IsSelected([](int32 Guid)
		{
			UACEClientSubsystem* C = PersonalUIServerWindows::Client();
			return C && C->GetSelectedObject().Guid == Guid;
		})
		.OnClicked(FOnPersonalUIGuid::CreateLambda([](int32 Guid) { PersonalUISalvage::ItemClicked(Guid); }))
		.OnDoubleClicked(FOnPersonalUIGuid::CreateLambda([](int32 Guid) { PersonalUISalvage::ItemDoubleClicked(Guid); }))
		.OnRightClicked(FOnPersonalUIGuidPoint::CreateLambda([Weak](int32 Guid, FVector2D At)
		{
			if (const TSharedPtr<SPersonalUISalvage> Self = Weak.Pin())
			{
				Self->OpenMenu(Guid, At);
			}
		}))
		.OnDragBegun(FOnPersonalUIGuidPoint::CreateLambda([](int32 Guid, FVector2D At)
		{
			PersonalUIBackpack::BeginOutDrag({Guid}, At, [Guid](const PersonalUIBackpack::FDropTarget& Where) { PersonalUISalvage::RowDropped(Guid, Where); });
		}));
	Row = SArgumentNew(RowArgs, SPersonalUIServerRow);
	Canvas->Add(Row.ToSharedRef(), FIntRect(Css(14.f, Step), Css(44.f, Step), Css(14.f, Step) + SPersonalUIServerRow::WidthPxForSlots(SlotsShown, Step),
		Css(44.f, Step) + SPersonalUIServerRow::HeightPx(bBar, Step)));
	// Salvage (96 by 32) at 790,52: not available while the row is empty.
	const bool bCan = !V.Queue.IsEmpty();
	SAssignNew(SalvageButton, SPersonalUIButton).Text(FText::FromString(TEXT("Salvage"))).Color(EPersonalUIButtonColor::Red).FixedWidthPx(Css(96.f, Step)).bWaiting(!bCan)
		.ForceState(ForceLook.IsSet() ? TOptional<EPersonalUIButtonState>(bCan ? EPersonalUIButtonState::Ready : EPersonalUIButtonState::Waiting) : TOptional<EPersonalUIButtonState>())
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUISalvage::PressSalvage(); }));
	Canvas->Add(SalvageButton.ToSharedRef(), FIntRect(Css(790.f, Step), Css(52.f, Step), Css(886.f, Step), Css(84.f, Step)));
	SAssignNew(Anchor, SPersonalUIPopupAnchor)[Canvas.ToSharedRef()];
	ChildSlot[Anchor.ToSharedRef()];
}
