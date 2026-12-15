#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUIStoneGround.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUISizes::ESize;
using PersonalUIScale::Units;

namespace PersonalUIPackWindowData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The head row's name: bold, the names' size (PersonalUISizes::NameCss, 16/21), .02em. */
	PersonalUIFonts::FSpec NameSpec()
	{
		return {true, float(PersonalUISizes::NameCss), float(PersonalUISizes::NameLineCss), 0.02f};
	}

	const FSlateBrush* PwWhite()
	{
		return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	}

	void PwFill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, int32 X, int32 Y, int32 W, int32 H, const FLinearColor& Color)
	{
		if (W > 0 && H > 0)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), float(W), float(H)), PwWhite(), ESlateDrawEffect::None, Color);
		}
	}

	void PwRing(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, int32 X, int32 Y, int32 W, int32 H, int32 T, const FLinearColor& Color)
	{
		PwFill(Out, Layer, G, X, Y, W, T, Color);
		PwFill(Out, Layer, G, X, Y + H - T, W, T, Color);
		PwFill(Out, Layer, G, X, Y + T, T, H - 2 * T, Color);
		PwFill(Out, Layer, G, X + W - T, Y + T, T, H - 2 * T, Color);
	}

	/** The pieces' places (pixels from the window's top left, frame included). */
	struct FLayoutPx
	{
		int32 Frame = 0;
		FIntRect Head;
		FIntRect Name;
		FIntRect Close;
		/** The slots showing (the scroll box's view), and the scrollbar after it when it scrolls. */
		FIntRect View;
		/** 2026-11-30, the main pack's window: the packs row, and the line under it (its thin line's row; the dark edge under it). */
		FIntRect Row;
		FIntRect Line;
		int32 BarGap = 0;
		int32 Bar = 0;
		int32 Slot = 0;
		int32 Gap = 0;
	};

	FLayoutPx LayoutFor(int32 Step, FIntPoint Steps, bool bScroll, bool bMain = false)
	{
		FLayoutPx L;
		L.Frame = PersonalUIPackWindows::FramePx(Step);
		// The slot grid (PersonalUISlotGrid.h): the Shortcut Menu and the Auxiliary Menu read the same numbers.
		L.Slot = PersonalUISlotGrid::SlotPx(Step);
		L.Gap = PersonalUISlotGrid::GapPx(Step);
		L.Bar = bScroll ? PersonalUISizes::Px(ESize::ScrollbarWidth, Step) : 0;
		L.BarGap = bScroll ? Css(4.f, Step) : 0;
		const int32 Top = PersonalUISlotGrid::PadTopPx(Step), Button = PersonalUISlotGrid::HeadPx(Step);
		const FIntPoint Inside = bMain ? PersonalUIPackWindows::MainInsidePx(Step) : PersonalUIPackWindows::StepsInsidePx(Step, Steps, bScroll ? MAX_int32 / 4 : 0);
		const int32 X = L.Frame + PersonalUISlotGrid::PadLeftPx(Step);
		const int32 Right = L.Frame + Inside.X - PersonalUISlotGrid::PadRightPx(Step);
		L.Head = FIntRect(X, L.Frame + Top, Right, L.Frame + Top + Button);
		L.Close = FIntRect(Right - Button, L.Head.Min.Y, Right, L.Head.Max.Y);
		// 2026-11-30 (gvbz): no Pin on a pack window or the main pack's window; the name takes the room up to Close.
		const int32 NameH = Css(20.f, Step);
		L.Name = FIntRect(X, L.Head.Min.Y + (Button - NameH) / 2, L.Close.Min.X - Css(4.f, Step), L.Head.Min.Y + (Button - NameH) / 2 + NameH);
		int32 GridY = L.Head.Max.Y + PersonalUISlotGrid::HeadGapPx(Step);
		if (bMain)
		{
			// 2026-11-30: the packs row on the slot grid, 6 css px, the line (the whole inside wide, so it meets the thin line at both
			// sides), 6 css px, then the slots.
			L.Row = FIntRect(X, GridY, X + PersonalUISlotGrid::RunPx(PersonalUIPackWindows::RowPlaceCount, Step), GridY + L.Slot);
			const int32 LineY = L.Row.Max.Y + Css(6.f, Step);
			L.Line = FIntRect(L.Frame, LineY, L.Frame + Inside.X, LineY + PersonalUISizes::Px(ESize::Outline, Step));
			GridY += PersonalUIPackWindows::RowBandPx(Step);
		}
		const int32 ViewW = PersonalUISlotGrid::RunPx(Steps.X, Step);
		const int32 ViewH = PersonalUISlotGrid::RunPx(Steps.Y, Step);
		L.View = FIntRect(X, GridY, X + ViewW, GridY + ViewH);
		return L;
	}
}

// The helpers above are used inside each function (a file-wide using would reach the files a unity build puts after this one).

// ---------------------------------------------------------------------------------------------------------------------------
// Steps

namespace PersonalUIPackWindows
{
int32 FramePx(int32 Step)
{
	using namespace PersonalUIPackWindowData;
	// The thin-line and the black at 85% outside it: 1 css px each.
	return 2 * PersonalUISizes::Px(ESize::Outline, Step);
}

int32 RowsNeeded(int32 Slots, int32 Cols)
{
	using namespace PersonalUIPackWindowData;
	return FMath::Max(1, (FMath::Max(0, Slots) + FMath::Max(1, Cols) - 1) / FMath::Max(1, Cols));
}

FIntPoint StepsInsidePx(int32 Step, FIntPoint Steps, int32 Slots)
{
	using namespace PersonalUIPackWindowData;
	const bool bScroll = Steps.Y < RowsNeeded(Slots, Steps.X);
	const int32 W = PersonalUISlotGrid::PadLeftPx(Step) + PersonalUISlotGrid::RunPx(Steps.X, Step) + PersonalUISlotGrid::PadRightPx(Step)
		+ (bScroll ? Css(4.f, Step) + PersonalUISizes::Px(ESize::ScrollbarWidth, Step) : 0);
	const int32 H = PersonalUISlotGrid::SlotsTopPx(Step) + PersonalUISlotGrid::RunPx(Steps.Y, Step) + PersonalUISlotGrid::PadBottomPx(Step);
	return FIntPoint(W, H);
}

int32 MinRowsFor(int32 Across)
{
	using namespace PersonalUIPackWindowData;
	return FMath::Max(MinDown, (MinShowing + FMath::Max(1, Across) - 1) / FMath::Max(1, Across));
}

FIntPoint InsideToSteps(int32 Step, FIntPoint Wanted, FIntPoint Max, int32 Slots)
{
	using namespace PersonalUIPackWindowData;
	const int32 Pitch = FMath::Max(1, PersonalUISlotGrid::PitchPx(Step));
	// n slots take n * pitch - the gap: the base is what is left with none, less the gap.
	const int32 BaseW = StepsInsidePx(Step, FIntPoint(0, RowsNeeded(Slots, 1) + 1), Slots).X - PersonalUISlotGrid::GapPx(Step);
	const int32 BaseH = StepsInsidePx(Step, FIntPoint(1, 0), Slots).Y - PersonalUISlotGrid::GapPx(Step);
	const int32 ScrollW = Css(4.f, Step) + PersonalUISizes::Px(ESize::ScrollbarWidth, Step);
	auto MostCols = [&](bool bScroll)
	{
		using namespace PersonalUIPackWindowData;
		return FMath::Clamp((Max.X - BaseW - (bScroll ? ScrollW : 0)) / Pitch, MinAcross, MaxAcross);
	};
	auto Cols = [&](bool bScroll)
	{
		using namespace PersonalUIPackWindowData;
		const int32 Room = Wanted.X - BaseW - (bScroll ? ScrollW : 0);
		return FMath::Clamp(FMath::RoundToInt(float(Room) / Pitch), MinAcross, MostCols(bScroll));
	};
	auto Rows = [&](int32 Across)
	{
		using namespace PersonalUIPackWindowData;
		// Never more than the pack needs at that width, nor than fit on the screen; at least 2 and 16 showing where those allow.
		const int32 Most = FMath::Max(1, FMath::Min3(MaxDown, RowsNeeded(Slots, Across), (Max.Y - BaseH) / Pitch));
		const int32 Least = FMath::Min(MinRowsFor(Across), Most);
		return FMath::Clamp(FMath::RoundToInt(float(Wanted.Y - BaseH) / Pitch), Least, Most);
	};
	auto Fit = [&](bool bScroll)
	{
		using namespace PersonalUIPackWindowData;
		int32 Across = Cols(bScroll);
		int32 Down = Rows(Across);
		// The rows for 16 showing do not fit on the screen: wider, until they do (or it is as wide as it gets).
		while (Down * Across < MinShowing && Down < RowsNeeded(Slots, Across) && Across < MostCols(bScroll))
		{
			using namespace PersonalUIPackWindowData;
			++Across;
			Down = Rows(Across);
		}
		return FIntPoint(Across, Down);
	};
	FIntPoint Out = Fit(false);
	if (Out.Y < RowsNeeded(Slots, Out.X))
	{
		using namespace PersonalUIPackWindowData;
		// The rows do not all fit: the scrollbar takes its room beside the slots.
		Out = Fit(true);
	}
	return Out;
}

FIntPoint DefaultSteps(int32 Slots)
{
	using namespace PersonalUIPackWindowData;
	// 2026-11-30 (gvbz): 8 across and as many rows as the pack needs, so no scrollbar shows (PackWindow_Side24, _Side18); the limits
	// still apply (InsideToSteps: never more rows than the pack needs, 17 at most).
	return FIntPoint(8, FMath::Min(MaxDown, FMath::Max(MinRowsFor(8), RowsNeeded(Slots, 8))));
}

bool IsMainPack(int32 Pack)
{
	using namespace PersonalUIPackWindowData;
	const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
	const FPersonalUIBackpackPack* P = Snap.FindPack(Pack);
	return Pack != 0 && (Pack == Snap.PlayerGuid || (P && P->bMain));
}

int32 RowBandPx(int32 Step)
{
	using namespace PersonalUIPackWindowData;
	return PersonalUISlotGrid::SlotPx(Step) + Css(6.f, Step) + PersonalUISizes::Px(ESize::Outline, Step) + Css(6.f, Step);
}

FIntPoint MainInsidePx(int32 Step)
{
	using namespace PersonalUIPackWindowData;
	// 8 by 13 with no scrollbar (no slots counted: the rows are the window's own, whatever the pack holds), and the row's band.
	return StepsInsidePx(Step, FIntPoint(MainAcross, MainDown), 0) + FIntPoint(0, RowBandPx(Step));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window

SPersonalUIPackWindow::~SPersonalUIPackWindow()
{
	PersonalUIScale::OnChanged().Remove(ScaleChanged);
}

void SPersonalUIPackWindow::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIPackWindowData;
	Pack = InArgs._Pack;
	bMain = PersonalUIPackWindows::IsMainPack(Pack);
	WindowId = PersonalUIPackWindows::IdFor(Pack);
	Art = InArgs._Art;
	ForceButtonLook = InArgs._ForceButtonLook;
	SetVisibility(InArgs._Visibility);
	Step = PersonalUIScale::Step();
	Host = MakeShared<FPersonalUIBackpackSlotHost>();
	Host->Art = Art;
	Host->Step = Step;
	const TWeakPtr<SPersonalUIPackWindow> Weak = SharedThis(this);
	Host->ListOrder = [Weak]
	{
		using namespace PersonalUIPackWindowData;
		const TSharedPtr<SPersonalUIPackWindow> W = Weak.Pin();
		return W ? W->ListOrder() : TArray<int32>();
	};
	Build();
	if (const FPersonalUIBackpackPack* P = PersonalUIBackpack::Current().FindPack(Pack))
	{
		using namespace PersonalUIPackWindowData;
		ShownPack.Guid = Pack;
		Show(PersonalUIBackpack::Current());
	}
	ScaleChanged = PersonalUIScale::OnChanged().AddSP(this, &SPersonalUIPackWindow::RebuildForStep);
}

void SPersonalUIPackWindow::RebuildForStep()
{
	using namespace PersonalUIPackWindowData;
	const int32 Now = PersonalUIScale::Step();
	if (Now == Step)
	{
		return;
	}
	// The scroll position is kept on the same row; everything else is made again as a new window at this step would be.
	const float Offset = ScrollBox ? ScrollBox->GetOffsetPx() * float(Now) / float(FMath::Max(1, Step)) : 0.f;
	const int32 Old = Step;
	Step = Now;
	Host->Step = Step;
	Holders.Reset();
	Slots.Reset();
	ScrollBox.Reset();
	GridHolder.Reset();
	NameClick.Reset();
	RowShown.Reset();
	Layout = FIntPoint::ZeroValue;
	Build();
	ShownPack = FPersonalUIBackpackPack();
	ShownPack.Guid = Pack;
	Show(PersonalUIBackpack::Current());
	if (ScrollBox)
	{
		ScrollBox->SetOffsetPx(Offset);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack window '%s' built again at %d%% (was %d%%): %d slots"), *WindowId, Step, Old, Slots.Num());
}

bool SPersonalUIPackWindow::IsChromeShown() const
{
	using namespace PersonalUIPackWindowData;
	return PersonalUIWindows::Desk().IsChromeShown(WindowId);
}

void SPersonalUIPackWindow::Build()
{
	using namespace PersonalUIPackWindowData;
	const TWeakPtr<SPersonalUIPackWindow> Weak = SharedThis(this);
	const int32 PackGuid = Pack;
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	SAssignNew(NameBox, SBox).Visibility(EVisibility::HitTestInvisible);
	SAssignNew(HeadBox, SBox).Visibility(EVisibility::HitTestInvisible);
	SAssignNew(CloseButton, SPersonalUIWindowButton)
		.Kind(EPersonalUIWindowButton::Close)
		.ForceLook(ForceButtonLook)
		.OnClicked(FSimpleDelegate::CreateLambda([PackGuid] { PersonalUIPackWindows::Close(PackGuid, TEXT("close")); }));
	// Hidden with the chrome (pinned): the name and the buttons.
	auto ChromeVisibility = [Weak](EVisibility Shown) -> TAttribute<EVisibility>
	{
		return TAttribute<EVisibility>::CreateLambda([Weak, Shown]
		{
			using namespace PersonalUIPackWindowData;
			const TSharedPtr<SPersonalUIPackWindow> W = Weak.Pin();
			return W && W->IsChromeShown() ? Shown : EVisibility::Collapsed;
		});
	};
	NameBox->SetVisibility(ChromeVisibility(EVisibility::SelfHitTestInvisible));
	CloseButton->SetVisibility(ChromeVisibility(EVisibility::Visible));
	SAssignNew(Grid, SPersonalUIPxCanvas);
	Canvas->Add(HeadBox.ToSharedRef(), FIntRect());
	Canvas->Add(NameBox.ToSharedRef(), FIntRect());
	Canvas->Add(CloseButton.ToSharedRef(), FIntRect());
	if (bMain)
	{
		// 2026-11-30: the packs row. The world takes no press on it, pinned too (as on the slots).
		SAssignNew(RowCanvas, SPersonalUIPxCanvas);
		RowHolder = PersonalUIHit::Blocker(RowCanvas.ToSharedRef());
		Canvas->Add(RowHolder.ToSharedRef(), FIntRect());
	}
	// The world takes no press on the window: the whole window while its chrome shows, else only its slots (the grid's blocker).
	TSharedRef<SWidget> Root = PersonalUIHit::Blocker(Canvas.ToSharedRef());
	Root->SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak]
	{
		using namespace PersonalUIPackWindowData;
		const TSharedPtr<SPersonalUIPackWindow> W = Weak.Pin();
		return W && W->IsChromeShown() ? EVisibility::Visible : EVisibility::SelfHitTestInvisible;
	}));
	Blocker = Root;
	ChildSlot
	[
		SAssignNew(Anchor, SPersonalUIPopupAnchor)
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[Root]
		]
	];
	Host->TipAnchor = Anchor;
	LayoutAll();
}

TArray<int32> SPersonalUIPackWindow::ListOrder() const
{
	using namespace PersonalUIPackWindowData;
	TArray<int32> Out;
	for (const FPersonalUIBackpackItem& Item : ShownPack.Items)
	{
		using namespace PersonalUIPackWindowData;
		if (Item.Guid != 0)
		{
			using namespace PersonalUIPackWindowData;
			Out.Add(Item.Guid);
		}
	}
	return Out;
}

TSharedPtr<SPersonalUIItemSlot> SPersonalUIPackWindow::FindItemSlot(int32 Guid) const
{
	using namespace PersonalUIPackWindowData;
	for (int32 S = 0; Guid != 0 && S < ShownPack.Items.Num() && S < Slots.Num(); ++S)
	{
		using namespace PersonalUIPackWindowData;
		if (ShownPack.Items[S].Guid == Guid)
		{
			using namespace PersonalUIPackWindowData;
			return Slots[S];
		}
	}
	return nullptr;
}

bool SPersonalUIPackWindow::IsScrolling() const
{
	using namespace PersonalUIPackWindowData;
	return bScroll;
}

void SPersonalUIPackWindow::BuildSlot(int32 Slot)
{
	using namespace PersonalUIPackWindowData;
	if (!Holders.IsValidIndex(Slot))
	{
		using namespace PersonalUIPackWindowData;
		return;
	}
	PersonalUIBackpack::FDropTarget Target;
	Target.Kind = PersonalUIBackpack::EDropKind::PackSlot;
	Target.Pack = Pack;
	Target.Slot = Slot;
	TSharedPtr<SPersonalUIItemSlot> Widget;
	if (ShownPack.Items.IsValidIndex(Slot))
	{
		using namespace PersonalUIPackWindowData;
		const FPersonalUIBackpackItem& Item = ShownPack.Items[Slot];
		Widget = Host->MakeSlot(EPersonalUISlotKind::Filled, Host->IconsFor(Item), Item.Count, Item.Guid, Target, true, false);
		Host->AddTip(Widget, Item.Tip);
		Host->AddTipItem(Widget, Item.Guid);
	}
	else
	{
		Widget = Host->MakeSlot(EPersonalUISlotKind::Empty, FPersonalUIBackpackIcons(), 0, 0, Target, false, true);
	}
	Slots[Slot] = Widget;
	Holders[Slot]->SetContent(Widget.ToSharedRef());
	++SlotsBuilt;
}

void SPersonalUIPackWindow::Show(const FPersonalUIBackpackSnapshot& Snapshot)
{
	using namespace PersonalUIPackWindowData;
	const FPersonalUIBackpackPack* New = Snapshot.FindPack(Pack);
	if (!New)
	{
		using namespace PersonalUIPackWindowData;
		return;
	}
	const bool bAll = New->Slots != Holders.Num();
	const bool bName = New->Name != ShownPack.Name;
	const FPersonalUIBackpackPack Old = ShownPack;
	ShownPack = *New;
	if (bAll)
	{
		using namespace PersonalUIPackWindowData;
		Holders.Reset();
		Slots.Reset();
		Grid->Clear();
		for (int32 I = 0; I < ShownPack.Slots; ++I)
		{
			using namespace PersonalUIPackWindowData;
			Holders.Add(SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible));
			Slots.Add(nullptr);
			Grid->Add(Holders.Last().ToSharedRef(), FIntRect());
			BuildSlot(I);
		}
		Layout = FIntPoint::ZeroValue;
	}
	else
	{
		const FPersonalUIBackpackItem None;
		for (int32 I = 0; I < ShownPack.Slots; ++I)
		{
			using namespace PersonalUIPackWindowData;
			const FPersonalUIBackpackItem& A = Old.Items.IsValidIndex(I) ? Old.Items[I] : None;
			const FPersonalUIBackpackItem& B = ShownPack.Items.IsValidIndex(I) ? ShownPack.Items[I] : None;
			if (!(A == B))
			{
				BuildSlot(I);
			}
		}
	}
	if (bName || bAll)
	{
		using namespace PersonalUIPackWindowData;
		BuildName();
	}
	BuildRow(Snapshot);
	LayoutAll();
}

void SPersonalUIPackWindow::BuildRow(const FPersonalUIBackpackSnapshot& Snapshot)
{
	using namespace PersonalUIPackWindowData;
	if (!bMain || !RowCanvas || !Host)
	{
		using namespace PersonalUIPackWindowData;
		return;
	}
	// The column's places (as the Backpack page's BuildColumn): the main backpack, then one per side pack the character can carry.
	const int32 Places = 1 + FMath::Max(Snapshot.PackPlaces, Snapshot.Packs.Num() - 1);
	FString Shown = FString::Printf(TEXT("%d %d"), Step, Places);
	for (int32 R = 0; R < PersonalUIPackWindows::RowPlaceCount; ++R)
	{
		using namespace PersonalUIPackWindowData;
		const FPersonalUIBackpackPack* P = Snapshot.Packs.IsValidIndex(R + 1) ? &Snapshot.Packs[R + 1] : nullptr;
		const FPersonalUIBackpackItem& I = P ? P->Icon : FPersonalUIBackpackItem();
		Shown += P ? FString::Printf(TEXT("|%d %d %d %d %d %d %d %s"), P->Guid, I.IconId, I.OverlayId, I.UnderlayId, I.Effects, I.ItemType, P->bFocus ? 1 : 0,
			*PersonalUIBackpack::PackTip(*P)) : FString(TEXT("|-"));
	}
	if (Shown == RowShown && RowPlaces.Num() == PersonalUIPackWindows::RowPlaceCount)
	{
		using namespace PersonalUIPackWindowData;
		return;
	}
	RowShown = Shown;
	RowCanvas->Clear();
	RowPlaces.Reset();
	RowPacks.Reset();
	const int32 Slot = PersonalUISlotGrid::SlotPx(Step), Pitch = PersonalUISlotGrid::PitchPx(Step);
	for (int32 R = 0; R < PersonalUIPackWindows::RowPlaceCount; ++R)
	{
		using namespace PersonalUIPackWindowData;
		// The row's place R is the column's place R + 1 (the column's first place is the main backpack, this window's own pack).
		const int32 Index = R + 1;
		TSharedPtr<SPersonalUIItemSlot> Place;
		int32 Guid = 0;
		if (Snapshot.Packs.IsValidIndex(Index))
		{
			using namespace PersonalUIPackWindowData;
			Guid = Snapshot.Packs[Index].Guid;
			// The column's piece (the slot host's): its icon, tooltip, drop target and drag. The blue marker while the pack's own
			// window is open, read at every paint, however the window was opened or closed. A click opens or closes that window.
			Place = Host->MakePackPlace(Snapshot.Packs[Index], Index,
				TAttribute<bool>::CreateLambda([Guid] { return PersonalUIPackWindows::IsOpen(Guid); }),
				FSimpleDelegate::CreateLambda([Guid]
				{
					// As a click on the column: the selection is cleared.
					PersonalUIBackpack::ClearSelection(TEXT("a click on the packs row"));
					if (PersonalUIPackWindows::IsOpen(Guid))
					{
						PersonalUIPackWindows::Close(Guid, TEXT("packs row"));
					}
					else if (!PersonalUIPackWindows::Open(Guid))
					{
						UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack window: 0x%08X from the packs row: no window (a focus, or not there)"), uint32(Guid));
					}
				}));
		}
		else if (Index < Places)
		{
			using namespace PersonalUIPackWindowData;
			// An empty place the character could fill: as the column's (a pack dragged onto it goes last). Stage G side item (gvbz,
			// 2026-11-30): with retail's empty-pack symbol, as the Backpack page's pack column draws it.
			Place = Host->MakeEmptyPackPlace(Index, Art.EmptyPack ? Art.EmptyPack() : nullptr);
		}
		else
		{
			// No place for a pack there: an empty slot that does nothing. Server windows run 2 (gvbz): with the empty-pack symbol too
			// (every one of the 8 places that holds no pack).
			using namespace PersonalUIPackWindowData;
			Place = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Empty).Icon(Art.EmptyPack ? Art.EmptyPack() : nullptr);
		}
		RowPlaces.Add(Place);
		RowPacks.Add(Guid);
		RowCanvas->Add(Place.ToSharedRef(), FIntRect(R * Pitch, 0, R * Pitch + Slot, Slot));
	}
	RowCanvas->SetSizePx(FIntPoint(PersonalUISlotGrid::RunPx(PersonalUIPackWindows::RowPlaceCount, Step), Slot));
	++RowsBuilt;
	Invalidate(EInvalidateWidgetReason::Layout);
}

FIntRect SPersonalUIPackWindow::NameRectNow() const
{
	using namespace PersonalUIPackWindowData;
	if (!bFieldShown)
	{
		using namespace PersonalUIPackWindowData;
		return NameRect;
	}
	// Rename Pack's field: as high as the head, as wide as the room up to Close, at most the heading field's width.
	const int32 W = FMath::Min(NameRect.Width(), Css(float(PersonalUIPackNames::FieldWidthCss), Step));
	return FIntRect(NameRect.Min.X, HeadRect.Min.Y, NameRect.Min.X + W, HeadRect.Max.Y);
}

void SPersonalUIPackWindow::BuildName()
{
	using namespace PersonalUIPackWindowData;
	bFieldShown = PersonalUIPackNames::IsRenamingIn(Pack, true);
	if (bFieldShown)
	{
		using namespace PersonalUIPackWindowData;
		NameClick.Reset();
		const int32 W = FMath::Min(NameRect.Width(), Css(float(PersonalUIPackNames::FieldWidthCss), Step));
		NameBox->SetContent(PersonalUIPackNames::MakeField(Pack, ShownPack.Name, true, W));
	}
	else
	{
		// The capitals on the head row's middle (stage B's centering; the name's box is 20 css px, 2 below the row's top).
		const int32 Button = PersonalUISizes::Px(ESize::WindowButton, Step), NameH = Css(20.f, Step);
		const int32 Top = PersonalUITextCenter::TextTopPx(float(-(Button - NameH) / 2), float(Button), PersonalUIFonts::Font(NameSpec()), Step);
		const TWeakPtr<SPersonalUIPackWindow> Weak = SharedThis(this);
		const int32 PackGuid = Pack;
		const TSharedRef<SWidget> Text = SNew(SBox).VAlign(VAlign_Top).Padding(0.f, Units(FMath::Max(0, Top)), 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(ShownPack.Name))
				.Font(PersonalUIFonts::Font(NameSpec()))
				.ColorAndOpacity(FSlateColor(PersonalUIText::Gold100()))
				.ShadowOffset(FVector2D(0.f, 1.f))
				.ShadowColorAndOpacity(FLinearColor::Black)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			];
		// Stage D5 1b: under 4 across the name has no right-click menu (Rename Pack is done from the page's heading).
		if (Layout.X > 0 && Layout.X < PersonalUIPackWindows::NameMenuAcross)
		{
			using namespace PersonalUIPackWindowData;
			NameClick.Reset();
			NameBox->SetContent(Text);
			if (Canvas && NameRect.Width() > 0)
			{
				Canvas->SetRect(NameBox.ToSharedRef(), NameRectNow());
			}
			Invalidate(EInvalidateWidgetReason::Layout);
			return;
		}
		// A right click on the name: Rename Pack, with the field here.
		SAssignNew(NameClick, SPersonalUIRightClickBox)
			.OnRightClicked(FOnPersonalUIPoint::CreateLambda([Weak, PackGuid](FVector2D At)
			{
				const TSharedPtr<SPersonalUIPackWindow> W = Weak.Pin();
				if (!W)
				{
					return;
				}
				TArray<FPersonalUIMenuItem> Items;
				FPersonalUIMenuItem& Rename = Items.AddDefaulted_GetRef();
				Rename.Text = TEXT("Rename Pack");
				Rename.OnPicked = FSimpleDelegate::CreateLambda([PackGuid] { PersonalUIPackNames::BeginRename(PackGuid, true); });
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack window menu: Rename Pack"));
				W->GetHost()->OpenMenu(MoveTemp(Items), At);
			}))
			[
				Text
			];
		NameBox->SetContent(NameClick.ToSharedRef());
	}
	if (Canvas && NameRect.Width() > 0)
	{
		using namespace PersonalUIPackWindowData;
		Canvas->SetRect(NameBox.ToSharedRef(), NameRectNow());
	}
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIPackWindow::LayoutAll()
{
	using namespace PersonalUIPackWindowData;
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	FIntPoint Steps(PersonalUIPackWindows::MainAcross, PersonalUIPackWindows::MainDown);
	if (!bMain)
	{
		using namespace PersonalUIPackWindowData;
		const FIntPoint Inside = Desk.IsOpen(WindowId) ? Desk.InsidePx(WindowId) : PersonalUIPackWindows::StepsInsidePx(Step, PersonalUIPackWindows::DefaultSteps(ShownPack.Slots), ShownPack.Slots);
		Steps = PersonalUIPackWindows::InsideToSteps(Step, Inside, FIntPoint(MAX_int32 / 4, MAX_int32 / 4), ShownPack.Slots);
	}
	// 2026-11-30: the main pack's window never scrolls (one fixed size: 8 by 13).
	const bool bNewScroll = !bMain && Steps.Y < PersonalUIPackWindows::RowsNeeded(ShownPack.Slots, Steps.X);
	if (Steps == Layout && bNewScroll == bScroll && ScrollBox)
	{
		using namespace PersonalUIPackWindowData;
		return;
	}
	// Stage D5 1b: the name's right-click menu comes or goes at 4 across.
	const bool bMenuBefore = Layout.X == 0 || Layout.X >= PersonalUIPackWindows::NameMenuAcross;
	const bool bMenuNow = Steps.X >= PersonalUIPackWindows::NameMenuAcross;
	Layout = Steps;
	bScroll = bNewScroll;
	const FLayoutPx L = LayoutFor(Step, Steps, bScroll, bMain);
	const FIntPoint Whole = (bMain ? PersonalUIPackWindows::MainInsidePx(Step) : PersonalUIPackWindows::StepsInsidePx(Step, Steps, ShownPack.Slots)) + FIntPoint(2 * L.Frame, 2 * L.Frame);
	Canvas->SetSizePx(Whole);
	RowPx = L.Row;
	LinePx = L.Line;
	if (RowHolder)
	{
		using namespace PersonalUIPackWindowData;
		Canvas->SetRect(RowHolder.ToSharedRef(), RowPx);
	}
	Canvas->SetRect(HeadBox.ToSharedRef(), L.Head);
	NameRect = L.Name;
	HeadRect = L.Head;
	Canvas->SetRect(NameBox.ToSharedRef(), NameRectNow());
	Canvas->SetRect(CloseButton.ToSharedRef(), L.Close);
	// The slots reflow to the columns.
	const int32 Pitch = L.Slot + L.Gap;
	const int32 Rows = PersonalUIPackWindows::RowsNeeded(ShownPack.Slots, Steps.X);
	for (int32 I = 0; I < Holders.Num(); ++I)
	{
		using namespace PersonalUIPackWindowData;
		const FIntPoint At((I % Steps.X) * Pitch, (I / Steps.X) * Pitch);
		Grid->SetRect(Holders[I].ToSharedRef(), FIntRect(At, At + FIntPoint(L.Slot, L.Slot)));
	}
	Grid->SetSizePx(FIntPoint(L.View.Width(), Rows * L.Slot + FMath::Max(0, Rows - 1) * L.Gap));
	// The scroll box: the view, then (scrolling) 4 css px and the scrollbar. One wheel notch is a row. Made again for a new size.
	const float Offset = ScrollBox ? ScrollBox->GetOffsetPx() : 0.f;
	if (GridHolder)
	{
		using namespace PersonalUIPackWindowData;
		Canvas->Clear();
		Canvas->Add(HeadBox.ToSharedRef(), L.Head);
		Canvas->Add(NameBox.ToSharedRef(), NameRectNow());
		Canvas->Add(CloseButton.ToSharedRef(), L.Close);
		if (RowHolder)
		{
			using namespace PersonalUIPackWindowData;
			Canvas->Add(RowHolder.ToSharedRef(), RowPx);
		}
	}
	const int32 Width = L.View.Width() + L.BarGap + L.Bar;
	SAssignNew(ScrollBox, SPersonalUIScrollBox)
		.WidthCss(FMath::RoundToInt(Width * 100.f / Step))
		.HeightCss(FMath::RoundToInt(L.View.Height() * 100.f / Step))
		.StepCss(42)
		.bBare(true)
		// Audit fixes 2 (gvbz, 2026-11-30): the chain bar.
		.bChain(true)
		[
			// The grid at its own width (the scrollbar's gap is not the grid's).
			SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top).Visibility(EVisibility::SelfHitTestInvisible)[Grid.ToSharedRef()]
		];
	ScrollBox->SetViewHeightPx(L.View.Height());
	ScrollBox->SetOffsetPx(Offset);
	// Stage D5 1d: pinned, the scrollbar is hidden (its room kept, so the slots do not move; the wheel still scrolls); Quick-show
	// shows it again with the rest.
	const TWeakPtr<SPersonalUIPackWindow> Weak = SharedThis(this);
	ScrollBox->GetBar()->SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak]
	{
		using namespace PersonalUIPackWindowData;
		const TSharedPtr<SPersonalUIPackWindow> W = Weak.Pin();
		return W && W->IsChromeShown() ? EVisibility::Visible : EVisibility::Hidden;
	}));
	GridHolder = PersonalUIHit::Blocker(ScrollBox.ToSharedRef());
	PersonalUIWheel::MarkUsesWheel(GridHolder.ToSharedRef());
	SlotAreaPx = FIntRect(L.View.Min, FIntPoint(L.View.Min.X + Width, L.View.Max.Y));
	Canvas->Add(GridHolder.ToSharedRef(), SlotAreaPx);
	if (bMenuBefore != bMenuNow && !bFieldShown)
	{
		using namespace PersonalUIPackWindowData;
		BuildName();
	}
	Invalidate(EInvalidateWidgetReason::Layout);
}

FIntRect SPersonalUIPackWindow::GetLineOuterPx() const
{
	using namespace PersonalUIPackWindowData;
	const FIntPoint Whole = Canvas ? Canvas->GetSizePx() : FIntPoint::ZeroValue;
	const int32 One = PersonalUISizes::Px(ESize::Outline, Step);
	return FIntRect(One, One, FMath::Max(One, Whole.X - One), FMath::Max(One, Whole.Y - One));
}

FIntRect SPersonalUIPackWindow::GetPinnedGroundPx() const
{
	using namespace PersonalUIPackWindowData;
	// 2026-11-29: pinned, the window keeps its ground and its thin line over its whole rectangle; only the head is hidden.
	const FIntPoint Whole = Canvas ? Canvas->GetSizePx() : FIntPoint::ZeroValue;
	return FIntRect(0, 0, Whole.X, Whole.Y);
}

bool SPersonalUIPackWindow::TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out, bool bBlockGround) const
{
	using namespace PersonalUIPackWindowData;
	using namespace PersonalUIBackpack;
	Out = FDropTarget();
	if (!Canvas || FApp::GetCurrentTime() - LastPaintTime > 1.0)
	{
		using namespace PersonalUIPackWindowData;
		return false;
	}
	auto Under = [&Absolute](const TSharedPtr<SWidget>& Widget)
	{
		using namespace PersonalUIPackWindowData;
		return Widget && Widget->GetVisibility().IsVisible() && Widget->GetPaintSpaceGeometry().IsUnderLocation(Absolute);
	};
	// Pinned, only the slots (and the main pack's packs row) are the window's.
	const bool bChrome = IsChromeShown();
	if (!(bChrome ? Under(Canvas) : Under(GridHolder) || Under(RowHolder)))
	{
		using namespace PersonalUIPackWindowData;
		return false;
	}
	// 2026-11-30: a place of the packs row is the column's place (its pack, with the place's index): an item goes into the pack, a
	// pack dragged there goes to that place, as on the column. A place with no room for a pack takes nothing.
	if (Under(RowHolder))
	{
		using namespace PersonalUIPackWindowData;
		const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
		const int32 Places = 1 + FMath::Max(Snap.PackPlaces, Snap.Packs.Num() - 1);
		for (int32 R = 0; R < RowPlaces.Num(); ++R)
		{
			using namespace PersonalUIPackWindowData;
			if (Under(RowPlaces[R]) && (RowPacks[R] != 0 || R + 1 < Places))
			{
				using namespace PersonalUIPackWindowData;
				Out.Kind = EDropKind::Pack;
				Out.Pack = RowPacks[R];
				Out.Slot = R + 1;
				return true;
			}
		}
		return true;
	}
	if (Under(GridHolder))
	{
		using namespace PersonalUIPackWindowData;
		for (int32 S = 0; S < Holders.Num(); ++S)
		{
			using namespace PersonalUIPackWindowData;
			if (Under(Holders[S]))
			{
				Out.Kind = EDropKind::PackSlot;
				Out.Pack = Pack;
				Out.Slot = S;
				return true;
			}
		}
	}
	if (bBlockGround)
	{
		using namespace PersonalUIPackWindowData;
		Out.Kind = EDropKind::Pack;
		Out.Pack = Pack;
	}
	return true;
}

void SPersonalUIPackWindow::PressItemForTests(int32 Guid, bool bCtrl, bool bShift)
{
	using namespace PersonalUIPackWindowData;
	const PersonalUIBackpack::FScopedClickList List(ListOrder());
	PersonalUIBackpack::ItemPressed(Guid, bCtrl, bShift);
	PersonalUIBackpack::ItemClicked(Guid, bCtrl, bShift);
}

void SPersonalUIPackWindow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace PersonalUIPackWindowData;
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The step changed without the scale's event reaching this window: built again first.
	RebuildForStep();
	// The window was resized: the slots reflow. Rename Pack's field came or went.
	LayoutAll();
	if (bFieldShown != PersonalUIPackNames::IsRenamingIn(Pack, true))
	{
		using namespace PersonalUIPackWindowData;
		BuildName();
	}
	Host->TickTips(InCurrentTime);
}

int32 SPersonalUIPackWindow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIPackWindowData;
	LastPaintTime = Args.GetCurrentTime();
	// 1 css px of black at 85% outside the thin-line, the thin-line, and inside it the stone ground (2026-11-29) at the Pack Window
	// Opacity setting (60% by default), tiled from the ground's top left. Pinned the same (2026-11-29): only the head is hidden.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const int32 One = PersonalUISizes::Px(ESize::Outline, Step);
	// Plan 48: the shared thin border with rounded corners.
	PersonalUIThinBorder::Paint(OutDrawElements, LayerId, AllottedGeometry, FIntRect(0, 0, Size.X, Size.Y), One, true);
	int32 Next = PersonalUIStoneGround::Paint(OutDrawElements, LayerId, AllottedGeometry, FIntRect(2 * One, 2 * One, Size.X - 2 * One, Size.Y - 2 * One),
		FIntPoint(2 * One, 2 * One), PersonalUIInterfaceLook::Alpha(PersonalUIInterfaceLook::EOpacity::PackWindow));
	if (bMain && LinePx.Width() > 0)
	{
		using namespace PersonalUIPackWindowData;
		// 2026-11-30: the line under the packs row, solid (not faded with the ground): the thin line's color, from the thin line at the
		// left border to the one at the right, and 1 css px of black at 85% under it. Pinned the same (the row is part of the body).
		PwFill(OutDrawElements, Next, AllottedGeometry, LinePx.Min.X, LinePx.Min.Y, LinePx.Width(), LinePx.Height(), PersonalUIPaint::ThinLine());
		PwFill(OutDrawElements, Next, AllottedGeometry, LinePx.Min.X, LinePx.Max.Y, LinePx.Width(), One, FLinearColor(0.f, 0.f, 0.f, 0.85f));
		++Next;
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Next, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The windows

namespace PersonalUIPackWindows
{
namespace
{
	struct FState
	{
		TMap<int32, TWeakPtr<SPersonalUIPackWindow>> Windows;
		bool bHooked = false;
		/** The character the open windows are for. */
		FString Character;
	};

	FState& State()
	{
		using namespace PersonalUIPackWindowData;
		static FState S;
		return S;
	}

	void Log(const FString& Text)
	{
		using namespace PersonalUIPackWindowData;
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack window %s"), *Text);
	}

	/** The windows' places, sizes and pins go to the Backpack's file (per character) after every change on the desk. */
	void StoreStates()
	{
		using namespace PersonalUIPackWindowData;
		PersonalUIBackpack::FOpenPacks& Open = PersonalUIBackpack::OpenPacks();
		bool bChanged = false;
		for (const TPair<int32, TWeakPtr<SPersonalUIPackWindow>>& Pair : State().Windows)
		{
			using namespace PersonalUIPackWindowData;
			if (const FPersonalUIWindowSaved* Saved = PersonalUIWindows::Desk().FindSaved(IdFor(Pair.Key)))
			{
				Open.SetPackWindowState(Pair.Key, *Saved);
				bChanged = true;
			}
		}
		if (bChanged)
		{
			using namespace PersonalUIPackWindowData;
			Open.Save(PersonalUIBackpack::SavePath());
		}
	}

	void EnsureHooked()
	{
		using namespace PersonalUIPackWindowData;
		FState& S = State();
		if (!S.bHooked)
		{
			using namespace PersonalUIPackWindowData;
			S.bHooked = true;
			PersonalUIWindows::AddOnSaved([] { StoreStates(); });
		}
	}

	int32 SlotsOf(int32 Pack)
	{
		using namespace PersonalUIPackWindowData;
		const FPersonalUIBackpackPack* P = PersonalUIBackpack::Current().FindPack(Pack);
		return P ? P->Slots : 24;
	}

	bool IsPlayerClose(const FString& Source)
	{
		using namespace PersonalUIPackWindowData;
		// 2026-11-29: the target window's pack picture too (the main pack's window). 2026-11-30: the main pack window's packs row.
		return Source == TEXT("close") || Source == TEXT("escape") || Source == TEXT("gem") || Source == TEXT("command") || Source == TEXT("target bar")
			|| Source == TEXT("packs row");
	}
}

FString IdFor(int32 Pack)
{
	using namespace PersonalUIPackWindowData;
	return FString::Printf(TEXT("PackWindow_%08X"), uint32(Pack));
}

int32 PackOf(const FString& Id)
{
	using namespace PersonalUIPackWindowData;
	if (!Id.StartsWith(TEXT("PackWindow_")))
	{
		using namespace PersonalUIPackWindowData;
		return 0;
	}
	return int32(uint32(FCString::Strtoui64(*Id.RightChop(11), nullptr, 16)));
}

FPersonalUIWindowSpec MakeSpec(int32 Pack)
{
	using namespace PersonalUIPackWindowData;
	FPersonalUIWindowSpec Spec;
	Spec.Id = IdFor(Pack);
	// 2026-11-30 (gvbz): no Pin (the head always shows; a saved pinned state is ignored: IsPinned needs bPin), and Escape never closes it.
	Spec.bPin = false;
	Spec.bNoEscape = true;
	Spec.bClose = false;
	Spec.Resize = EPersonalUIResize::All;
	Spec.bSnaps = true;
	Spec.bOwnLook = true;
	Spec.bOwnSave = true;
	Spec.FramePxAt = [](int32 Step) { return FramePx(Step); };
	// A window of slots: 40 css px slots, 2 apart; its own steps (the scrollbar's room, the rows the pack needs).
	Spec.StepCss = 42.f;
	// Stage D5 1b: 2 to 17 each way (at least 16 showing: InsideToSteps).
	Spec.MinSteps = FIntPoint(MinAcross, MinDown);
	Spec.MaxSteps = FIntPoint(MaxAcross, MaxDown);
	Spec.DefaultSteps = DefaultSteps(SlotsOf(Pack));
	Spec.StepsInsidePx = [Pack](int32 Step, FIntPoint Steps) { return StepsInsidePx(Step, Steps, SlotsOf(Pack)); };
	Spec.InsideToSteps = [Pack](int32 Step, FIntPoint Wanted, FIntPoint Max) { return InsideToSteps(Step, Wanted, Max, SlotsOf(Pack)); };
	// No title bar: the head row (its top padding and the 24 css px row) moves it.
	Spec.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(6.f, Step) + PersonalUISizes::Px(ESize::WindowButton, Step); };
	if (IsMainPack(Pack))
	{
		using namespace PersonalUIPackWindowData;
		// 2026-11-30 (gvbz): the main pack's window has one size (8 by 13 and the packs row) and is never sized: no resize edge or
		// corner (so no size cursor), and a saved size is ignored (its inside comes from here, not from the saved slots).
		Spec.Resize = EPersonalUIResize::None;
		Spec.StepCss = 0.f;
		Spec.StepsInsidePx = nullptr;
		Spec.InsideToSteps = nullptr;
		Spec.InsidePxAt = [](int32 Step) { return MainInsidePx(Step); };
	}
	// The first time: a little apart from the windows already open.
	const int32 Open = State().Windows.Num();
	Spec.DefaultPlace = FVector2D(0.35 + 0.04 * (Open % 6), 0.30 + 0.05 * (Open % 6));
	Spec.OnClosed = [Pack](const FString& Source)
	{
		using namespace PersonalUIPackWindowData;
		State().Windows.Remove(Pack);
		PersonalUIBackpack::FOpenPacks& OpenPacks = PersonalUIBackpack::OpenPacks();
		if (IsPlayerClose(Source) && OpenPacks.SetPackWindowOpen(Pack, false))
		{
			using namespace PersonalUIPackWindowData;
			OpenPacks.Save(PersonalUIBackpack::SavePath());
		}
		PersonalUIBackpack::RedrawPagesAndWindows();
	};
	return Spec;
}

bool IsOpen(int32 Pack)
{
	using namespace PersonalUIPackWindowData;
	return PersonalUIWindows::IsOpen(IdFor(Pack)) && State().Windows.Contains(Pack);
}

bool Open(int32 Pack, TOptional<EPersonalUIPressLook> ForceButtonLook)
{
	using namespace PersonalUIPackWindowData;
	EnsureHooked();
	// 2026-11-29: with no page and no pack window open the inventory is not being read (the target window's pack picture): read now.
	if (!IsOpen(Pack))
	{
		PersonalUIBackpack::ReadIfPossible();
	}
	const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
	// Stage D5 1b: a focus has no pack window.
	if (!Snap.bValid || !Snap.FindPack(Pack) || Snap.FindPack(Pack)->bFocus)
	{
		using namespace PersonalUIPackWindowData;
		return false;
	}
	PersonalUIBackpack::FOpenPacks& OpenPacks = PersonalUIBackpack::OpenPacks();
	FState& S = State();
	S.Character = OpenPacks.GetCharacter();
	const FString Id = IdFor(Pack);
	if (IsOpen(Pack))
	{
		using namespace PersonalUIPackWindowData;
		PersonalUIWindows::Raise(Id);
		return true;
	}
	// Its place, size and pin as kept for the character.
	PersonalUIWindows::Desk().SetSaved(Id, OpenPacks.PackWindowState(Pack));
	const TSharedRef<SPersonalUIPackWindow> Window = SNew(SPersonalUIPackWindow).Pack(Pack).Art(PersonalUIBackpack::ArtNow()).ForceButtonLook(ForceButtonLook);
	S.Windows.Add(Pack, Window);
	PersonalUIWindows::Open(MakeSpec(Pack), Window, ForceButtonLook);
	if (const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Id))
	{
		using namespace PersonalUIPackWindowData;
		Frame->SetOwnButtons({Window->GetCloseButton()});
	}
	Window->Show(Snap);
	if (OpenPacks.SetPackWindowOpen(Pack, true))
	{
		using namespace PersonalUIPackWindowData;
		OpenPacks.Save(PersonalUIBackpack::SavePath());
	}
	const FPersonalUIBackpackPack* P = Snap.FindPack(Pack);
	Log(FString::Printf(TEXT("'%s' open: %s"), P ? *P->Name : TEXT("?"), *PersonalUIWindows::Describe(Id)));
	PersonalUIBackpack::RedrawPagesAndWindows();
	return true;
}

void Close(int32 Pack, const TCHAR* Source)
{
	using namespace PersonalUIPackWindowData;
	const FString Id = IdFor(Pack);
	if (PersonalUIWindows::IsOpen(Id))
	{
		using namespace PersonalUIPackWindowData;
		PersonalUIWindows::Close(Id, Source);
	}
	State().Windows.Remove(Pack);
}

void Toggle(int32 Pack)
{
	using namespace PersonalUIPackWindowData;
	if (IsOpen(Pack))
	{
		using namespace PersonalUIPackWindowData;
		Close(Pack, TEXT("gem"));
	}
	else
	{
		Open(Pack);
	}
}

TArray<TSharedRef<SPersonalUIPackWindow>> Windows()
{
	using namespace PersonalUIPackWindowData;
	TArray<TSharedRef<SPersonalUIPackWindow>> Out;
	for (const TPair<int32, TWeakPtr<SPersonalUIPackWindow>>& Pair : State().Windows)
	{
		using namespace PersonalUIPackWindowData;
		if (const TSharedPtr<SPersonalUIPackWindow> W = Pair.Value.Pin())
		{
			using namespace PersonalUIPackWindowData;
			Out.Add(W.ToSharedRef());
		}
	}
	return Out;
}

TSharedPtr<SPersonalUIPackWindow> Find(int32 Pack)
{
	using namespace PersonalUIPackWindowData;
	const TWeakPtr<SPersonalUIPackWindow>* W = State().Windows.Find(Pack);
	return W ? W->Pin() : nullptr;
}

int32 ResetSizes()
{
	using namespace PersonalUIPackWindowData;
	// personal.UI.Pack resetsizes (2026-11-30): every pack window of this character opens at its default size again (8 across, the
	// rows its pack needs); places and pins stay. The open windows take it at once. The inventory is read first: with no page and no
	// pack window open the character is not known yet (found in the run).
	PersonalUIBackpack::ReadIfPossible();
	PersonalUIBackpack::FOpenPacks& OpenPacks = PersonalUIBackpack::OpenPacks();
	if (OpenPacks.GetCharacter().IsEmpty())
	{
		using namespace PersonalUIPackWindowData;
		Log(TEXT("sizes not forgotten: no character (not in the world)"));
		return 0;
	}
	const int32 Forgotten = OpenPacks.ForgetPackWindowSizes();
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	for (const TSharedRef<SPersonalUIPackWindow>& W : Windows())
	{
		using namespace PersonalUIPackWindowData;
		if (const FPersonalUIWindowSaved* Saved = Desk.FindSaved(W->GetWindowId()))
		{
			using namespace PersonalUIPackWindowData;
			FPersonalUIWindowSaved Kept = *Saved;
			Kept.bHasSize = false;
			Kept.Steps = FIntPoint::ZeroValue;
			Kept.InsideCss = FVector2D::ZeroVector;
			Desk.SetSaved(W->GetWindowId(), &Kept);
		}
	}
	OpenPacks.Save(PersonalUIBackpack::SavePath());
	Log(FString::Printf(TEXT("sizes forgotten for '%s': %d; open: %s"), *OpenPacks.GetCharacter(), Forgotten, *Describe()));
	return Forgotten;
}

void HideAll()
{
	using namespace PersonalUIPackWindowData;
	TArray<int32> Packs;
	State().Windows.GetKeys(Packs);
	for (int32 Pack : Packs)
	{
		using namespace PersonalUIPackWindowData;
		Close(Pack, TEXT("hidden"));
	}
}

void Tick()
{
	using namespace PersonalUIPackWindowData;
	FState& S = State();
	const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
	PersonalUIBackpack::FOpenPacks& OpenPacks = PersonalUIBackpack::OpenPacks();
	// Windows closed by the desk itself (all closed when the layer went) are forgotten here.
	for (auto It = S.Windows.CreateIterator(); It; ++It)
	{
		using namespace PersonalUIPackWindowData;
		if (!It.Value().IsValid() || !PersonalUIWindows::IsOpen(IdFor(It.Key())))
		{
			using namespace PersonalUIPackWindowData;
			It.RemoveCurrent();
		}
	}
	if (!Snap.bValid || !PersonalUIWindows::HasLayer())
	{
		using namespace PersonalUIPackWindowData;
		HideAll();
		return;
	}
	if (S.Character != OpenPacks.GetCharacter())
	{
		using namespace PersonalUIPackWindowData;
		HideAll();
		S.Character = OpenPacks.GetCharacter();
	}
	// Packs no longer kept open (a pack that left the character is dropped once the inventory has settled), or not there now.
	TArray<int32> Kept = OpenPacks.PackWindows();
	TArray<int32> OpenNow;
	S.Windows.GetKeys(OpenNow);
	for (int32 Pack : OpenNow)
	{
		using namespace PersonalUIPackWindowData;
		if (!Kept.Contains(Pack) || !Snap.FindPack(Pack))
		{
			using namespace PersonalUIPackWindowData;
			Log(FString::Printf(TEXT("0x%08X closed: the pack is not there"), uint32(Pack)));
			Close(Pack, TEXT("hidden"));
		}
	}
	// The windows kept for the character come back (after a login, once their pack is there).
	for (int32 Pack : Kept)
	{
		using namespace PersonalUIPackWindowData;
		if (!IsOpen(Pack) && Snap.FindPack(Pack))
		{
			using namespace PersonalUIPackWindowData;
			Open(Pack);
		}
	}
}

void ShowAll()
{
	using namespace PersonalUIPackWindowData;
	for (const TSharedRef<SPersonalUIPackWindow>& W : Windows())
	{
		using namespace PersonalUIPackWindowData;
		W->Show(PersonalUIBackpack::Current());
	}
}

void RedrawAll()
{
	using namespace PersonalUIPackWindowData;
	for (const TSharedRef<SPersonalUIPackWindow>& W : Windows())
	{
		using namespace PersonalUIPackWindowData;
		W->Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void CloseTips()
{
	using namespace PersonalUIPackWindowData;
	for (const TSharedRef<SPersonalUIPackWindow>& W : Windows())
	{
		using namespace PersonalUIPackWindowData;
		W->GetHost()->CloseTip();
	}
}

FString Describe()
{
	using namespace PersonalUIPackWindowData;
	TArray<FString> Lines;
	for (const TSharedRef<SPersonalUIPackWindow>& W : Windows())
	{
		using namespace PersonalUIPackWindowData;
		const FIntPoint L = W->GetLayout();
		Lines.Add(FString::Printf(TEXT("'%s' %dx%d%s: %s"), *W->GetName(), L.X, L.Y, W->IsScrolling() ? TEXT(" (scrolls)") : TEXT(""), *PersonalUIWindows::Describe(W->GetWindowId())));
	}
	return Lines.Num() ? FString::Join(Lines, TEXT("; ")) : FString(TEXT("none"));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pack names

namespace PersonalUIPackNames
{
namespace
{
	struct FRename
	{
		int32 Pack = 0;
		FString Old;
		TSharedPtr<SEditableText> Editable;
		int32 EscapeId = INDEX_NONE;
		bool bFocused = false;
		/** The field is in the pack's window (else in its heading on the page). */
		bool bWindow = false;
	};

	FRename& R()
	{
		using namespace PersonalUIPackWindowData;
		static FRename S;
		return S;
	}

	void End()
	{
		using namespace PersonalUIPackWindowData;
		FRename& S = R();
		const int32 Pack = S.Pack;
		if (S.EscapeId != INDEX_NONE)
		{
			using namespace PersonalUIPackWindowData;
			FPersonalNewInterface::Unregister(S.EscapeId);
		}
		const TSharedPtr<SEditableText> Editable = S.Editable;
		S = FRename();
		if (FSlateApplication::IsInitialized() && Editable && Editable->HasKeyboardFocus())
		{
			using namespace PersonalUIPackWindowData;
			// The keyboard goes back to the game, as the client's own text entries do.
			FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::Cleared);
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
		}
		if (Pack != 0)
		{
			using namespace PersonalUIPackWindowData;
			PersonalUIBackpack::RebuildHeadings();
		}
	}

	/** The field: 24 css px, black at 70%, a 1 css px thin-line and a dark shadow inside its top; the heading's font in gold-100. */
	class SRenameField : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRenameField) : _bWindow(false), _WidthPx(0) {}
			SLATE_ARGUMENT(FString, Text)
			/** In a pack window's head: the head's font and WidthPx wide (else the heading's font, FieldWidthCss wide). */
			SLATE_ARGUMENT(bool, bWindow)
			SLATE_ARGUMENT(int32, WidthPx)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			using namespace PersonalUIPackWindowData;
			const int32 Step = PersonalUIScale::Step();
			Style = FCoreStyle::Get().GetWidgetStyle<FEditableTextStyle>("NormalEditableText");
			// A copy per field: the heading's and the head's fonts differ.
			Style.SetFont(PersonalUIFonts::Font(InArgs._bWindow ? NameSpec() : PersonalUIFonts::Section()));
			Style.SetColorAndOpacity(FSlateColor(PersonalUIText::Gold100()));
			SAssignNew(Editable, SEditableText)
				.Text(FText::FromString(InArgs._Text))
				.Style(&Style)
				.SelectAllTextWhenFocused(true)
				.ClearKeyboardFocusOnCommit(false)
				.RevertTextOnEscape(false)
				.OnTextChanged_Lambda([this](const FText& Value)
				{
					// At most 24 characters.
					const FString Text = Value.ToString();
					if (Text.Len() > PersonalUIBackpack::FOpenPacks::MaxNameLength && Editable)
					{
						Editable->SetText(FText::FromString(Text.Left(PersonalUIBackpack::FOpenPacks::MaxNameLength)));
					}
				})
				.OnTextCommitted_Lambda([](const FText& Value, ETextCommit::Type Type)
				{
					if (!IsRenaming())
					{
						return;
					}
					if (Type == ETextCommit::OnEnter)
					{
						Commit(Value.ToString());
					}
					else
					{
						// Escape, or the keyboard went elsewhere (a click outside): the old name stays.
						Cancel(Type == ETextCommit::OnCleared ? TEXT("escape") : TEXT("a click elsewhere"));
					}
				})
				.OnKeyDownHandler_Lambda([](const FGeometry&, const FKeyEvent& Key)
				{
					if (Key.GetKey() == EKeys::Escape)
					{
						Cancel(TEXT("escape"));
						return FReply::Handled();
					}
					return FReply::Unhandled();
				});
			// A press outside the field ends the rename with the old name.
			const TWeakPtr<SRenameField> Weak = SharedThis(this);
			PersonalUIControls::AddPressListener(Weak, [Weak](FVector2D At)
			{
				const TSharedPtr<SRenameField> Field = Weak.Pin();
				if (Field && IsRenaming() && R().Editable == Field->Editable && !Field->GetPaintSpaceGeometry().IsUnderLocation(At))
				{
					Cancel(TEXT("a click elsewhere"));
				}
			});
			const FSlateFontInfo Font = PersonalUIFonts::Font(InArgs._bWindow ? NameSpec() : PersonalUIFonts::Section());
			const int32 H = PersonalUISizes::CssPx(24.f, Step);
			const int32 One = PersonalUISizes::Px(ESize::Outline, Step);
			// The capitals centered inside the line, as stage B centers a text input's (the font's natural line height, its top placed).
			int32 Top = PersonalUITextCenter::TextTopPx(float(One), float(H - 2 * One), Font, Step);
			if (InArgs._bWindow)
			{
				// The head's smaller font in an odd number of pixels: of the two whole pixels around the baseline, the one that puts
				// the capitals nearer the middle. The editable text draws its glyphs about a quarter pixel higher than a text block
				// (measured at every step), so that is counted.
				const float Middle = One + (H - 2 * One) / 2.f + 0.25f;
				const float Here = FMath::Abs(PersonalUITextCenter::CapMiddlePx(Top, Font, Step) - Middle);
				const float Lower = FMath::Abs(PersonalUITextCenter::CapMiddlePx(Top + 1, Font, Step) - Middle);
				Top += Lower < Here ? 1 : 0;
			}
			int32 Natural = PersonalUIFonts::LineHeightPx(InArgs._bWindow ? NameSpec() : PersonalUIFonts::Section(), Step);
			if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
			{
				Natural = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->GetMaxCharacterHeight(Font, Step / 100.f);
			}
			ChildSlot
			[
				SNew(SBox)
				.WidthOverride(Units(InArgs._WidthPx > 0 ? InArgs._WidthPx : PersonalUISizes::CssPx(float(FieldWidthCss), Step)))
				.HeightOverride(Units(H))
				.Padding(Units(PersonalUISizes::CssPx(6.f, Step)), Units(Top), Units(PersonalUISizes::CssPx(6.f, Step)), 0.f)
				.VAlign(VAlign_Top)
				[
					SNew(SBox).HeightOverride(Units(Natural))[Editable.ToSharedRef()]
				]
			];
		}

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer,
			const FWidgetStyle& WidgetStyle, bool bParentEnabled) const override
		{
			using namespace PersonalUIPackWindowData;
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			const int32 Step = PersonalUIScale::Step();
			const int32 One = PersonalUISizes::Px(ESize::Outline, Step);
			PwFill(Out, Layer, G, 0, 0, Size.X, Size.Y, FLinearColor(0.f, 0.f, 0.f, 0.7f));
			// The dark shadow inside its top.
			const int32 Shade = PersonalUISizes::CssPx(3.f, Step);
			for (int32 I = 0; I < Shade; ++I)
			{
				PwFill(Out, Layer + 1, G, One, One + I, Size.X - 2 * One, 1, FLinearColor(0.f, 0.f, 0.f, 0.45f * (1.f - float(I) / Shade)));
			}
			// The line lies just outside the field's box (as the palette draws it).
			PwRing(Out, Layer + 1, G, -One, -One, Size.X + 2 * One, Size.Y + 2 * One, One, PersonalUIPaint::ThinLine());
			return SCompoundWidget::OnPaint(Args, G, Culling, Out, Layer + 2, WidgetStyle, bParentEnabled);
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			using namespace PersonalUIPackWindowData;
			SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
			FRename& S = R();
			if (!FSlateApplication::IsInitialized() || !Editable || S.Editable != Editable)
			{
				return;
			}
			// The keyboard on the field once it is drawn (its name selected); a press outside it ends the rename (the old name).
			if (!S.bFocused)
			{
				S.bFocused = true;
				FSlateApplication::Get().SetKeyboardFocus(Editable, EFocusCause::SetDirectly);
				Editable->SelectAllText();
			}
		}

		TSharedPtr<SEditableText> Editable;
		FEditableTextStyle Style;
	};
}

void BeginRename(int32 Pack, bool bWindow)
{
	using namespace PersonalUIPackWindowData;
	const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
	const FPersonalUIBackpackPack* P = Snap.FindPack(Pack);
	if (!P)
	{
		using namespace PersonalUIPackWindowData;
		return;
	}
	if (IsRenaming())
	{
		using namespace PersonalUIPackWindowData;
		Cancel(TEXT("another rename"));
	}
	FRename& S = R();
	S.Pack = Pack;
	S.Old = P->Name;
	S.bWindow = bWindow;
	// Escape ends it first, before the selection and the windows.
	FPersonalNewInterface::FEscapeWindow Escape;
	Escape.Group = FPersonalNewInterface::EEscapeGroup::SmallPopup;
	Escape.IsOpen = [] { return IsRenaming(); };
	Escape.Close = [] { Cancel(TEXT("escape")); };
	Escape.ZOrder = [] { return 3000; };
	S.EscapeId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape));
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack rename pack '%s' (%s)"), *P->Name, bWindow ? TEXT("its window's head") : TEXT("its heading"));
	// The heading (or the window's head) becomes the field; nothing opens a closed block.
	PersonalUIBackpack::RebuildHeadings();
}

bool IsRenaming()
{
	using namespace PersonalUIPackWindowData;
	return R().Pack != 0;
}

int32 RenamingPack()
{
	using namespace PersonalUIPackWindowData;
	return R().Pack;
}

bool IsRenamingIn(int32 Pack, bool bWindow)
{
	using namespace PersonalUIPackWindowData;
	return Pack != 0 && R().Pack == Pack && R().bWindow == bWindow;
}

void Commit(const FString& Text)
{
	using namespace PersonalUIPackWindowData;
	const int32 Pack = R().Pack;
	if (Pack == 0)
	{
		using namespace PersonalUIPackWindowData;
		return;
	}
	const FString Old = R().Old;
	End();
	PersonalUIBackpack::RenamePack(Pack, Text);
	const FPersonalUIBackpackPack* P = PersonalUIBackpack::Current().FindPack(Pack);
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack pack renamed '%s' -> '%s'"), *Old, P ? *P->Name : TEXT("?"));
}

void Cancel(const TCHAR* Why)
{
	using namespace PersonalUIPackWindowData;
	if (!IsRenaming())
	{
		using namespace PersonalUIPackWindowData;
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack rename of '%s' ended (%s): the name stays"), *R().Old, Why);
	End();
}

TSharedRef<SWidget> MakeField(int32 Pack, const FString& Name, bool bWindow, int32 WidthPx)
{
	using namespace PersonalUIPackWindowData;
	const TSharedRef<SRenameField> Field = SNew(SRenameField).Text(Name).bWindow(bWindow).WidthPx(WidthPx);
	if (IsRenamingIn(Pack, bWindow))
	{
		using namespace PersonalUIPackWindowData;
		R().Editable = Field->Editable;
		R().bFocused = false;
	}
	return Field;
}

TSharedPtr<SEditableText> GetEditable()
{
	using namespace PersonalUIPackWindowData;
	return R().Editable;
}
}
