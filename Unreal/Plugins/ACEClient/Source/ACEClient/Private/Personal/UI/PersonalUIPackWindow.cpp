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
		/** The packs row, and the line under it (its thin line's row; the dark edge under it). */
		FIntRect Row;
		FIntRect Line;
		/** The slots' place: 8 columns' run and the rows' height (the scrollbar in the eighth column when it shows). */
		FIntRect View;
		int32 Slot = 0;
		int32 Gap = 0;
	};

	FLayoutPx LayoutFor(int32 Step, int32 Rows)
	{
		FLayoutPx L;
		L.Frame = PersonalUIPackWindows::FramePx(Step);
		// The slot grid (PersonalUISlotGrid.h): the Shortcut Menu and the Auxiliary Menu read the same numbers.
		L.Slot = PersonalUISlotGrid::SlotPx(Step);
		L.Gap = PersonalUISlotGrid::GapPx(Step);
		const int32 Top = PersonalUISlotGrid::PadTopPx(Step), Button = PersonalUISlotGrid::HeadPx(Step);
		const FIntPoint Inside = PersonalUIPackWindows::MainInsidePx(Step, Rows);
		const int32 X = L.Frame + PersonalUISlotGrid::PadLeftPx(Step);
		const int32 Right = L.Frame + Inside.X - PersonalUISlotGrid::PadRightPx(Step);
		L.Head = FIntRect(X, L.Frame + Top, Right, L.Frame + Top + Button);
		L.Close = FIntRect(Right - Button, L.Head.Min.Y, Right, L.Head.Max.Y);
		// 2026-11-30 (gvbz): no Pin; the name takes the room up to Close.
		const int32 NameH = Css(20.f, Step);
		L.Name = FIntRect(X, L.Head.Min.Y + (Button - NameH) / 2, L.Close.Min.X - Css(4.f, Step), L.Head.Min.Y + (Button - NameH) / 2 + NameH);
		int32 GridY = L.Head.Max.Y + PersonalUISlotGrid::HeadGapPx(Step);
		// 2026-11-30: the packs row on the slot grid, 6 css px, the line (the whole inside wide, so it meets the thin line at both sides),
		// 6 css px, then the slots.
		L.Row = FIntRect(X, GridY, X + PersonalUISlotGrid::RunPx(PersonalUIPackWindows::RowPlaceCount, Step), GridY + L.Slot);
		const int32 LineY = L.Row.Max.Y + Css(6.f, Step);
		L.Line = FIntRect(L.Frame, LineY, L.Frame + Inside.X, LineY + PersonalUISizes::Px(ESize::Outline, Step));
		GridY += PersonalUIPackWindows::RowBandPx(Step);
		L.View = FIntRect(X, GridY, X + PersonalUISlotGrid::RunPx(PersonalUIPackWindows::MainAcross, Step), GridY + PersonalUISlotGrid::RunPx(Rows, Step));
		return L;
	}
}

// The helpers above are used inside each function (a file-wide using would reach the files a unity build puts after this one).

// ---------------------------------------------------------------------------------------------------------------------------
// Sizes

namespace PersonalUIPackWindows
{
int32 FramePx(int32 Step)
{
	// The thin-line and the black at 85% outside it: 1 css px each.
	return 2 * PersonalUISizes::Px(ESize::Outline, Step);
}

int32 RowsNeeded(int32 Slots, int32 Cols)
{
	return FMath::Max(1, (FMath::Max(0, Slots) + FMath::Max(1, Cols) - 1) / FMath::Max(1, Cols));
}

bool IsMainPack(int32 Pack)
{
	const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
	const FPersonalUIBackpackPack* P = Snap.FindPack(Pack);
	return Pack != 0 && (Pack == Snap.PlayerGuid || (P && P->bMain));
}

int32 RowBandPx(int32 Step)
{
	using namespace PersonalUIPackWindowData;
	return PersonalUISlotGrid::SlotPx(Step) + Css(6.f, Step) + PersonalUISizes::Px(ESize::Outline, Step) + Css(6.f, Step);
}

FIntPoint MainInsidePx(int32 Step, int32 Rows)
{
	// 8 across with the rows shown (no slots counted: the rows are the window's own, whatever the pack holds), and the row's band.
	const int32 W = PersonalUISlotGrid::PadLeftPx(Step) + PersonalUISlotGrid::RunPx(MainAcross, Step) + PersonalUISlotGrid::PadRightPx(Step);
	const int32 H = PersonalUISlotGrid::SlotsTopPx(Step) + PersonalUISlotGrid::RunPx(Rows, Step) + PersonalUISlotGrid::PadBottomPx(Step) + RowBandPx(Step);
	return FIntPoint(W, H);
}

int32 MainRowsFor(int32 Step, int32 WantedInsideY, int32 MaxInsideY)
{
	// n rows take n * pitch - the gap: the base is the inside with none, less the gap.
	const int32 Pitch = FMath::Max(1, PersonalUISlotGrid::PitchPx(Step));
	const int32 Base = MainInsidePx(Step, 0).Y - PersonalUISlotGrid::GapPx(Step);
	const int32 Most = FMath::Clamp((MaxInsideY - Base) / Pitch, MainMinDown, MainDown);
	return FMath::Clamp(FMath::RoundToInt(float(WantedInsideY - Base) / Pitch), MainMinDown, Most);
}

int32 MainColumnsFor(int32 Slots, int32 Rows)
{
	return Slots > MainAcross * FMath::Max(1, Rows) ? MainAcross - 1 : MainAcross;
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
	Pack = InArgs._Pack;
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
		const TSharedPtr<SPersonalUIPackWindow> W = Weak.Pin();
		return W ? W->ListOrder() : TArray<int32>();
	};
	Build();
	if (PersonalUIBackpack::Current().FindPack(Pack))
	{
		ShownPack.Guid = Pack;
		Show(PersonalUIBackpack::Current());
	}
	ScaleChanged = PersonalUIScale::OnChanged().AddSP(this, &SPersonalUIPackWindow::RebuildForStep);
}

void SPersonalUIPackWindow::RebuildForStep()
{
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
	const int32 Shown = ShownPack.Guid;
	ShownPack = FPersonalUIBackpackPack();
	ShownPack.Guid = Shown;
	Show(PersonalUIBackpack::Current());
	if (ScrollBox)
	{
		ScrollBox->SetOffsetPx(Offset);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack window '%s' built again at %d%% (was %d%%): %d slots"), *WindowId, Step, Old, Slots.Num());
}

bool SPersonalUIPackWindow::IsChromeShown() const
{
	return PersonalUIWindows::Desk().IsChromeShown(WindowId);
}

void SPersonalUIPackWindow::Build()
{
	const TWeakPtr<SPersonalUIPackWindow> Weak = SharedThis(this);
	const int32 PackGuid = Pack;
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	SAssignNew(NameBox, SBox).Visibility(EVisibility::HitTestInvisible);
	SAssignNew(HeadBox, SBox).Visibility(EVisibility::HitTestInvisible);
	SAssignNew(CloseButton, SPersonalUIWindowButton)
		.Kind(EPersonalUIWindowButton::Close)
		.ForceLook(ForceButtonLook)
		.OnClicked(FSimpleDelegate::CreateLambda([PackGuid] { PersonalUIPackWindows::Close(PackGuid, TEXT("close")); }));
	// Hidden with the chrome: the name and the buttons.
	auto ChromeVisibility = [Weak](EVisibility Shown) -> TAttribute<EVisibility>
	{
		return TAttribute<EVisibility>::CreateLambda([Weak, Shown]
		{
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
	// 2026-11-30: the packs row. The world takes no press on it (as on the slots).
	SAssignNew(RowCanvas, SPersonalUIPxCanvas);
	RowHolder = PersonalUIHit::Blocker(RowCanvas.ToSharedRef());
	Canvas->Add(RowHolder.ToSharedRef(), FIntRect());
	// The world takes no press on the window: the whole window while its chrome shows, else only its slots (the grid's blocker).
	TSharedRef<SWidget> Root = PersonalUIHit::Blocker(Canvas.ToSharedRef());
	Root->SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak]
	{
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
	TArray<int32> Out;
	for (const FPersonalUIBackpackItem& Item : ShownPack.Items)
	{
		if (Item.Guid != 0)
		{
			Out.Add(Item.Guid);
		}
	}
	return Out;
}

TSharedPtr<SPersonalUIItemSlot> SPersonalUIPackWindow::FindItemSlot(int32 Guid) const
{
	for (int32 S = 0; Guid != 0 && S < ShownPack.Items.Num() && S < Slots.Num(); ++S)
	{
		if (ShownPack.Items[S].Guid == Guid)
		{
			return Slots[S];
		}
	}
	return nullptr;
}

bool SPersonalUIPackWindow::IsScrolling() const
{
	return bScroll;
}

void SPersonalUIPackWindow::BuildSlot(int32 Slot)
{
	if (!Holders.IsValidIndex(Slot))
	{
		return;
	}
	// The slots are the shown pack's (a side pack's, or the main pack's).
	PersonalUIBackpack::FDropTarget Target;
	Target.Kind = PersonalUIBackpack::EDropKind::PackSlot;
	Target.Pack = GetShownPack();
	Target.Slot = Slot;
	TSharedPtr<SPersonalUIItemSlot> Widget;
	if (ShownPack.Items.IsValidIndex(Slot))
	{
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
	const FPersonalUIBackpackPack* Main = Snapshot.FindPack(Pack);
	if (!Main)
	{
		return;
	}
	// The side pack picked in the row, while it is there and not a focus; else the main pack.
	const FPersonalUIBackpackPack* Side = SidePack ? Snapshot.FindPack(SidePack) : nullptr;
	if (SidePack && (!Side || Side->bFocus || Side->Guid == Pack))
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack window: the side pack 0x%08X shown is not there: the main pack again"), uint32(SidePack));
		SidePack = 0;
		Side = nullptr;
	}
	const FPersonalUIBackpackPack* New = Side ? Side : Main;
	const bool bOther = New->Guid != ShownPack.Guid;
	const bool bAll = bOther || New->Slots != Holders.Num();
	// The title is the shown pack's name: it changes with the pack shown and follows a rename at once.
	const bool bName = New->Name != TitleName;
	TitleName = New->Name;
	const FPersonalUIBackpackPack Old = ShownPack;
	ShownPack = *New;
	// Rename Pack here acts on the shown pack: another pack shown ends a rename of the one before.
	if (bOther && PersonalUIPackNames::IsRenamingIn(Old.Guid, true))
	{
		PersonalUIPackNames::Cancel(TEXT("another pack shown"));
	}
	if (bAll)
	{
		Holders.Reset();
		Slots.Reset();
		Grid->Clear();
		for (int32 I = 0; I < ShownPack.Slots; ++I)
		{
			Holders.Add(SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible));
			Slots.Add(nullptr);
			Grid->Add(Holders.Last().ToSharedRef(), FIntRect());
			BuildSlot(I);
		}
		Layout = FIntPoint::ZeroValue;
		// Another pack: its slots from the top.
		bTopAgain |= bOther;
	}
	else
	{
		const FPersonalUIBackpackItem None;
		for (int32 I = 0; I < ShownPack.Slots; ++I)
		{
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
		BuildName();
	}
	BuildRow(Snapshot);
	LayoutAll();
}

void SPersonalUIPackWindow::ClickRowPack(int32 Guid)
{
	// As a click on the column: the selection is cleared.
	PersonalUIBackpack::ClearSelection(TEXT("a click on the packs row"));
	const FPersonalUIBackpackPack* P = PersonalUIBackpack::Current().FindPack(Guid);
	if (!P || P->bFocus || Guid == Pack)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack window: 0x%08X in the packs row: nothing to show (a focus, or not there)"), uint32(Guid));
		return;
	}
	// That pack in place of the main pack's slots; its second click shows the main pack again.
	SidePack = SidePack == Guid ? 0 : Guid;
	Show(PersonalUIBackpack::Current());
	Invalidate(EInvalidateWidgetReason::Paint);
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack window: '%s' shown (%d places, %d by %d%s)"), *ShownPack.Name, ShownPack.Slots, Layout.X, Layout.Y,
		bScroll ? TEXT(", the scrollbar") : TEXT(""));
}

void SPersonalUIPackWindow::BuildRow(const FPersonalUIBackpackSnapshot& Snapshot)
{
	if (!RowCanvas || !Host)
	{
		return;
	}
	// The column's places (as the Backpack page's BuildColumn): the main backpack, then one per side pack the character can carry.
	const int32 Places = 1 + FMath::Max(Snapshot.PackPlaces, Snapshot.Packs.Num() - 1);
	FString Shown = FString::Printf(TEXT("%d %d"), Step, Places);
	for (int32 R = 0; R < PersonalUIPackWindows::RowPlaceCount; ++R)
	{
		const FPersonalUIBackpackPack* P = Snapshot.Packs.IsValidIndex(R + 1) ? &Snapshot.Packs[R + 1] : nullptr;
		const FPersonalUIBackpackItem& I = P ? P->Icon : FPersonalUIBackpackItem();
		Shown += P ? FString::Printf(TEXT("|%d %d %d %d %d %d %d %s"), P->Guid, I.IconId, I.OverlayId, I.UnderlayId, I.Effects, I.ItemType, P->bFocus ? 1 : 0,
			*PersonalUIBackpack::PackTip(*P)) : FString(TEXT("|-"));
	}
	if (Shown == RowShown && RowPlaces.Num() == PersonalUIPackWindows::RowPlaceCount)
	{
		return;
	}
	RowShown = Shown;
	RowCanvas->Clear();
	RowPlaces.Reset();
	RowPacks.Reset();
	const int32 Slot = PersonalUISlotGrid::SlotPx(Step), Pitch = PersonalUISlotGrid::PitchPx(Step);
	const TWeakPtr<SPersonalUIPackWindow> Weak = SharedThis(this);
	for (int32 R = 0; R < PersonalUIPackWindows::RowPlaceCount; ++R)
	{
		// The row's place R is the column's place R + 1 (the column's first place is the main backpack, this window's own pack).
		const int32 Index = R + 1;
		TSharedPtr<SPersonalUIItemSlot> Place;
		int32 Guid = 0;
		if (Snapshot.Packs.IsValidIndex(Index))
		{
			Guid = Snapshot.Packs[Index].Guid;
			// The column's piece (the slot host's): its icon, tooltip, drop target and drag. The final testing fixes: the blue marker while the pack is
			// the one shown, read at every paint; a click shows it, or the main pack again.
			Place = Host->MakePackPlace(Snapshot.Packs[Index], Index,
				TAttribute<bool>::CreateLambda([Weak, Guid] { const TSharedPtr<SPersonalUIPackWindow> W = Weak.Pin(); return W && W->GetSidePack() == Guid; }),
				FSimpleDelegate::CreateLambda([Weak, Guid] { if (const TSharedPtr<SPersonalUIPackWindow> W = Weak.Pin()) W->ClickRowPack(Guid); }));
		}
		else if (Index < Places)
		{
			// An empty place the character could fill: as the column's (a pack dragged onto it goes last). Stage G side item (gvbz,
			// 2026-11-30): with retail's empty-pack symbol, as the Backpack page's pack column draws it.
			Place = Host->MakeEmptyPackPlace(Index, Art.EmptyPack ? Art.EmptyPack() : nullptr);
		}
		else
		{
			// No place for a pack there: an empty slot that does nothing. Server windows run 2 (gvbz): with the empty-pack symbol too
			// (every one of the 8 places that holds no pack).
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
		return NameRect;
	}
	// Rename Pack's field: as high as the head, as wide as the room up to Close, at most the heading field's width.
	const int32 W = FMath::Min(NameRect.Width(), Css(float(PersonalUIPackNames::FieldWidthCss), Step));
	return FIntRect(NameRect.Min.X, HeadRect.Min.Y, NameRect.Min.X + W, HeadRect.Max.Y);
}

void SPersonalUIPackWindow::BuildName()
{
	using namespace PersonalUIPackWindowData;
	// The title is the shown pack's name (the side pack's while it shows); Rename Pack here renames the shown pack.
	bFieldShown = PersonalUIPackNames::IsRenamingIn(ShownPack.Guid, true);
	if (bFieldShown)
	{
		NameClick.Reset();
		const int32 W = FMath::Min(NameRect.Width(), Css(float(PersonalUIPackNames::FieldWidthCss), Step));
		NameBox->SetContent(PersonalUIPackNames::MakeField(ShownPack.Guid, TitleName, true, W));
	}
	else
	{
		// The capitals on the head row's middle (stage B's centering; the name's box is 20 css px, 2 below the row's top).
		const int32 Button = PersonalUISizes::Px(ESize::WindowButton, Step), NameH = Css(20.f, Step);
		const int32 Top = PersonalUITextCenter::TextTopPx(float(-(Button - NameH) / 2), float(Button), PersonalUIFonts::Font(NameSpec()), Step);
		const TWeakPtr<SPersonalUIPackWindow> Weak = SharedThis(this);
		const int32 PackGuid = ShownPack.Guid;
		const TSharedRef<SWidget> Text = SNew(SBox).VAlign(VAlign_Top).Padding(0.f, Units(FMath::Max(0, Top)), 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TitleName))
				.Font(PersonalUIFonts::Font(NameSpec()))
				.ColorAndOpacity(FSlateColor(PersonalUIText::Gold100()))
				.ShadowOffset(FVector2D(0.f, 1.f))
				.ShadowColorAndOpacity(FLinearColor::Black)
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			];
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
		Canvas->SetRect(NameBox.ToSharedRef(), NameRectNow());
	}
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIPackWindow::LayoutAll()
{
	using namespace PersonalUIPackWindowData;
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	// The rows the window is sized to (its top edge; the desk's size while it is dragged), the columns the shown pack needs.
	const int32 Rows = Desk.IsOpen(WindowId) ? PersonalUIPackWindows::MainRowsFor(Step, Desk.InsidePx(WindowId).Y, MAX_int32 / 4) : PersonalUIPackWindows::MainDown;
	const int32 Cols = PersonalUIPackWindows::MainColumnsFor(ShownPack.Slots, Rows);
	const FIntPoint Steps(Cols, Rows);
	const bool bNewScroll = Cols < PersonalUIPackWindows::MainAcross;
	if (Steps == Layout && bNewScroll == bScroll && ScrollBox && !bTopAgain)
	{
		return;
	}
	Layout = Steps;
	bScroll = bNewScroll;
	const FLayoutPx L = LayoutFor(Step, Rows);
	const FIntPoint Whole = PersonalUIPackWindows::MainInsidePx(Step, Rows) + FIntPoint(2 * L.Frame, 2 * L.Frame);
	Canvas->SetSizePx(Whole);
	RowPx = L.Row;
	LinePx = L.Line;
	NameRect = L.Name;
	HeadRect = L.Head;
	// The slots flow into the columns; places past the pack's show the window's ground.
	const int32 Pitch = L.Slot + L.Gap;
	const int32 Needed = PersonalUIPackWindows::RowsNeeded(ShownPack.Slots, Cols);
	for (int32 I = 0; I < Holders.Num(); ++I)
	{
		const FIntPoint At((I % Cols) * Pitch, (I / Cols) * Pitch);
		Grid->SetRect(Holders[I].ToSharedRef(), FIntRect(At, At + FIntPoint(L.Slot, L.Slot)));
	}
	Grid->SetSizePx(FIntPoint(PersonalUISlotGrid::RunPx(Cols, Step), Needed * L.Slot + FMath::Max(0, Needed - 1) * L.Gap));
	// The scroll box over the 8 columns: with more places than show, the chain scrollbar in the eighth column, flush with the slots'
	// right edge (3.8); none drawn otherwise. One wheel notch is a row. Made again for a new size.
	const float Offset = ScrollBox && !bTopAgain ? ScrollBox->GetOffsetPx() : 0.f;
	bTopAgain = false;
	Canvas->Clear();
	Canvas->Add(HeadBox.ToSharedRef(), L.Head);
	Canvas->Add(NameBox.ToSharedRef(), NameRectNow());
	Canvas->Add(CloseButton.ToSharedRef(), L.Close);
	Canvas->Add(RowHolder.ToSharedRef(), RowPx);
	SAssignNew(ScrollBox, SPersonalUIScrollBox)
		.WidthCss(FMath::RoundToInt(L.View.Width() * 100.f / Step))
		.HeightCss(FMath::RoundToInt(L.View.Height() * 100.f / Step))
		.StepCss(42)
		.bBare(true)
		// Audit fixes 2 (gvbz, 2026-11-30): the chain bar.
		.bChain(true)
		[
			// The grid at its own width (the scrollbar's column is not the grid's).
			SNew(SBox).HAlign(HAlign_Left).VAlign(VAlign_Top).Visibility(EVisibility::SelfHitTestInvisible)[Grid.ToSharedRef()]
		];
	ScrollBox->SetViewHeightPx(L.View.Height());
	ScrollBox->SetOffsetPx(Offset);
	GridHolder = PersonalUIHit::Blocker(ScrollBox.ToSharedRef());
	PersonalUIWheel::MarkUsesWheel(GridHolder.ToSharedRef());
	SlotAreaPx = L.View;
	Canvas->Add(GridHolder.ToSharedRef(), SlotAreaPx);
	Invalidate(EInvalidateWidgetReason::Layout);
}

FIntRect SPersonalUIPackWindow::GetLineOuterPx() const
{
	const FIntPoint Whole = Canvas ? Canvas->GetSizePx() : FIntPoint::ZeroValue;
	const int32 One = PersonalUISizes::Px(ESize::Outline, Step);
	return FIntRect(One, One, FMath::Max(One, Whole.X - One), FMath::Max(One, Whole.Y - One));
}

FIntRect SPersonalUIPackWindow::GetPinnedGroundPx() const
{
	// 2026-11-29: pinned, the window keeps its ground and its thin line over its whole rectangle; only the head is hidden.
	const FIntPoint Whole = Canvas ? Canvas->GetSizePx() : FIntPoint::ZeroValue;
	return FIntRect(0, 0, Whole.X, Whole.Y);
}

bool SPersonalUIPackWindow::TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out, bool bBlockGround) const
{
	using namespace PersonalUIBackpack;
	Out = FDropTarget();
	if (!Canvas || FApp::GetCurrentTime() - LastPaintTime > 1.0)
	{
		return false;
	}
	auto Under = [&Absolute](const TSharedPtr<SWidget>& Widget)
	{
		return Widget && Widget->GetVisibility().IsVisible() && Widget->GetPaintSpaceGeometry().IsUnderLocation(Absolute);
	};
	// Pinned, only the slots and the packs row are the window's.
	const bool bChrome = IsChromeShown();
	if (!(bChrome ? Under(Canvas) : Under(GridHolder) || Under(RowHolder)))
	{
		return false;
	}
	// 2026-11-30: a place of the packs row is the column's place (its pack, with the place's index): an item goes into the pack, a
	// pack dragged there goes to that place, as on the column. A place with no room for a pack takes nothing.
	if (Under(RowHolder))
	{
		const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
		const int32 Places = 1 + FMath::Max(Snap.PackPlaces, Snap.Packs.Num() - 1);
		for (int32 R = 0; R < RowPlaces.Num(); ++R)
		{
			if (Under(RowPlaces[R]) && (RowPacks[R] != 0 || R + 1 < Places))
			{
				Out.Kind = EDropKind::Pack;
				Out.Pack = RowPacks[R];
				Out.Slot = R + 1;
				return true;
			}
		}
		return true;
	}
	// The slots and the ground are the shown pack's.
	if (Under(GridHolder))
	{
		for (int32 S = 0; S < Holders.Num(); ++S)
		{
			if (Under(Holders[S]))
			{
				Out.Kind = EDropKind::PackSlot;
				Out.Pack = GetShownPack();
				Out.Slot = S;
				return true;
			}
		}
	}
	if (bBlockGround)
	{
		Out.Kind = EDropKind::Pack;
		Out.Pack = GetShownPack();
	}
	return true;
}

void SPersonalUIPackWindow::PressItemForTests(int32 Guid, bool bCtrl, bool bShift)
{
	const PersonalUIBackpack::FScopedClickList List(ListOrder());
	PersonalUIBackpack::ItemPressed(Guid, bCtrl, bShift);
	PersonalUIBackpack::ItemClicked(Guid, bCtrl, bShift);
}

void SPersonalUIPackWindow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The step changed without the scale's event reaching this window: built again first.
	RebuildForStep();
	// The window was sized (the final testing fixes: by its top edge): the slots reflow. Rename Pack's field came or went.
	LayoutAll();
	if (bFieldShown != PersonalUIPackNames::IsRenamingIn(ShownPack.Guid, true))
	{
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
	// Opacity setting (60% by default), tiled from the ground's top left.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const int32 One = PersonalUISizes::Px(ESize::Outline, Step);
	// The shared thin border with rounded corners.
	PersonalUIThinBorder::Paint(OutDrawElements, LayerId, AllottedGeometry, FIntRect(0, 0, Size.X, Size.Y), One, true);
	int32 Next = PersonalUIStoneGround::Paint(OutDrawElements, LayerId, AllottedGeometry, FIntRect(2 * One, 2 * One, Size.X - 2 * One, Size.Y - 2 * One),
		FIntPoint(2 * One, 2 * One), PersonalUIInterfaceLook::Alpha(PersonalUIInterfaceLook::EOpacity::PackWindow));
	if (LinePx.Width() > 0)
	{
		// 2026-11-30: the line under the packs row, solid (not faded with the ground): the thin line's color, from the thin line at the
		// left border to the one at the right, and 1 css px of black at 85% under it.
		PwFill(OutDrawElements, Next, AllottedGeometry, LinePx.Min.X, LinePx.Min.Y, LinePx.Width(), LinePx.Height(), PersonalUIPaint::ThinLine());
		PwFill(OutDrawElements, Next, AllottedGeometry, LinePx.Min.X, LinePx.Max.Y, LinePx.Width(), One, FLinearColor(0.f, 0.f, 0.f, 0.85f));
		++Next;
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Next, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window on the desk

namespace PersonalUIPackWindows
{
namespace
{
	struct FState
	{
		TMap<int32, TWeakPtr<SPersonalUIPackWindow>> Windows;
		bool bHooked = false;
		/** The character the open window is for. */
		FString Character;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack window %s"), *Text);
	}

	/** The window's place and rows go to the Backpack's file (per character) after every change on the desk. */
	void StoreStates()
	{
		PersonalUIBackpack::FOpenPacks& Open = PersonalUIBackpack::OpenPacks();
		bool bChanged = false;
		for (const TPair<int32, TWeakPtr<SPersonalUIPackWindow>>& Pair : State().Windows)
		{
			if (const FPersonalUIWindowSaved* Saved = PersonalUIWindows::Desk().FindSaved(IdFor(Pair.Key)))
			{
				Open.SetPackWindowState(Pair.Key, *Saved);
				bChanged = true;
			}
		}
		if (bChanged)
		{
			Open.Save(PersonalUIBackpack::SavePath());
		}
	}

	void EnsureHooked()
	{
		FState& S = State();
		if (!S.bHooked)
		{
			S.bHooked = true;
			PersonalUIWindows::AddOnSaved([] { StoreStates(); });
		}
	}

	bool IsPlayerClose(const FString& Source)
	{
		// 2026-11-29: the target window's pack picture too.
		return Source == TEXT("close") || Source == TEXT("escape") || Source == TEXT("command") || Source == TEXT("target bar");
	}
}

FString IdFor(int32 Pack)
{
	return FString::Printf(TEXT("PackWindow_%08X"), uint32(Pack));
}

int32 PackOf(const FString& Id)
{
	if (!Id.StartsWith(TEXT("PackWindow_")))
	{
		return 0;
	}
	return int32(uint32(FCString::Strtoui64(*Id.RightChop(11), nullptr, 16)));
}

FPersonalUIWindowSpec MakeSpec(int32 Pack)
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = IdFor(Pack);
	// 2026-11-30 (gvbz): no Pin (the head always shows; a saved pinned state is ignored: IsPinned needs bPin), and Escape never closes it.
	Spec.bPin = false;
	Spec.bNoEscape = true;
	Spec.bClose = false;
	Spec.bSnaps = true;
	Spec.bOwnLook = true;
	Spec.bOwnSave = true;
	Spec.FramePxAt = [](int32 Step) { return FramePx(Step); };
	// (gvbz, 2026-12-15) sized by its top edge only, in whole slot rows from 13 down to 3; the bottom edge and the width never
	// move (it stays lined up with the target window). The rows are kept with its place (Steps.Y).
	Spec.Resize = EPersonalUIResize::Top;
	Spec.StepCss = 42.f;
	Spec.MinSteps = FIntPoint(MainAcross, MainMinDown);
	Spec.MaxSteps = FIntPoint(MainAcross, MainDown);
	Spec.DefaultSteps = FIntPoint(MainAcross, MainDown);
	Spec.StepsInsidePx = [](int32 Step, FIntPoint Steps) { return MainInsidePx(Step, FMath::Clamp(Steps.Y, MainMinDown, MainDown)); };
	Spec.InsideToSteps = [](int32 Step, FIntPoint Wanted, FIntPoint Max) { return FIntPoint(MainAcross, MainRowsFor(Step, Wanted.Y, Max.Y)); };
	// No title bar: the head row (its top padding and the 24 css px row) moves it.
	Spec.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(6.f, Step) + PersonalUISizes::Px(ESize::WindowButton, Step); };
	Spec.DefaultPlace = FVector2D(0.35, 0.30);
	Spec.OnClosed = [Pack](const FString& Source)
	{
		State().Windows.Remove(Pack);
		PersonalUIBackpack::FOpenPacks& OpenPacks = PersonalUIBackpack::OpenPacks();
		if (IsPlayerClose(Source) && OpenPacks.SetPackWindowOpen(Pack, false))
		{
			OpenPacks.Save(PersonalUIBackpack::SavePath());
		}
		PersonalUIBackpack::RedrawPagesAndWindows();
	};
	return Spec;
}

bool IsOpen(int32 Pack)
{
	return PersonalUIWindows::IsOpen(IdFor(Pack)) && State().Windows.Contains(Pack);
}

bool Open(int32 Pack, TOptional<EPersonalUIPressLook> ForceButtonLook)
{
	EnsureHooked();
	// 2026-11-29: with no page and no window open the inventory is not being read (the target window's pack picture): read now.
	if (!IsOpen(Pack))
	{
		PersonalUIBackpack::ReadIfPossible();
	}
	const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
	// Only the main pack has a window.
	if (!Snap.bValid || !Snap.FindPack(Pack) || !IsMainPack(Pack))
	{
		return false;
	}
	PersonalUIBackpack::FOpenPacks& OpenPacks = PersonalUIBackpack::OpenPacks();
	FState& S = State();
	S.Character = OpenPacks.GetCharacter();
	const FString Id = IdFor(Pack);
	if (IsOpen(Pack))
	{
		PersonalUIWindows::Raise(Id);
		return true;
	}
	// Its place and rows as kept for the character.
	PersonalUIWindows::Desk().SetSaved(Id, OpenPacks.PackWindowState(Pack));
	const TSharedRef<SPersonalUIPackWindow> Window = SNew(SPersonalUIPackWindow).Pack(Pack).Art(PersonalUIBackpack::ArtNow()).ForceButtonLook(ForceButtonLook);
	S.Windows.Add(Pack, Window);
	PersonalUIWindows::Open(MakeSpec(Pack), Window, ForceButtonLook);
	if (const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Id))
	{
		Frame->SetOwnButtons({Window->GetCloseButton()});
	}
	Window->Show(Snap);
	if (OpenPacks.SetPackWindowOpen(Pack, true))
	{
		OpenPacks.Save(PersonalUIBackpack::SavePath());
	}
	const FPersonalUIBackpackPack* P = Snap.FindPack(Pack);
	Log(FString::Printf(TEXT("'%s' open: %s"), P ? *P->Name : TEXT("?"), *PersonalUIWindows::Describe(Id)));
	PersonalUIBackpack::RedrawPagesAndWindows();
	return true;
}

void Close(int32 Pack, const TCHAR* Source)
{
	const FString Id = IdFor(Pack);
	if (PersonalUIWindows::IsOpen(Id))
	{
		PersonalUIWindows::Close(Id, Source);
	}
	State().Windows.Remove(Pack);
}

TArray<TSharedRef<SPersonalUIPackWindow>> Windows()
{
	TArray<TSharedRef<SPersonalUIPackWindow>> Out;
	for (const TPair<int32, TWeakPtr<SPersonalUIPackWindow>>& Pair : State().Windows)
	{
		if (const TSharedPtr<SPersonalUIPackWindow> W = Pair.Value.Pin())
		{
			Out.Add(W.ToSharedRef());
		}
	}
	return Out;
}

TSharedPtr<SPersonalUIPackWindow> Find(int32 Pack)
{
	const TWeakPtr<SPersonalUIPackWindow>* W = State().Windows.Find(Pack);
	return W ? W->Pin() : nullptr;
}

TSharedPtr<SPersonalUIPackWindow> FindMain()
{
	const TArray<TSharedRef<SPersonalUIPackWindow>> Open = Windows();
	return Open.Num() ? TSharedPtr<SPersonalUIPackWindow>(Open[0]) : nullptr;
}

void HideAll()
{
	TArray<int32> Packs;
	State().Windows.GetKeys(Packs);
	for (int32 Pack : Packs)
	{
		Close(Pack, TEXT("hidden"));
	}
}

void Tick()
{
	FState& S = State();
	const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
	PersonalUIBackpack::FOpenPacks& OpenPacks = PersonalUIBackpack::OpenPacks();
	// Windows closed by the desk itself (all closed when the layer went) are forgotten here.
	for (auto It = S.Windows.CreateIterator(); It; ++It)
	{
		if (!It.Value().IsValid() || !PersonalUIWindows::IsOpen(IdFor(It.Key())))
		{
			It.RemoveCurrent();
		}
	}
	if (!Snap.bValid || !PersonalUIWindows::HasLayer())
	{
		HideAll();
		return;
	}
	if (S.Character != OpenPacks.GetCharacter())
	{
		HideAll();
		S.Character = OpenPacks.GetCharacter();
	}
	// The window no longer kept open, or its pack not there now.
	TArray<int32> Kept = OpenPacks.PackWindows();
	TArray<int32> OpenNow;
	S.Windows.GetKeys(OpenNow);
	for (int32 Pack : OpenNow)
	{
		if (!Kept.Contains(Pack) || !Snap.FindPack(Pack))
		{
			Log(FString::Printf(TEXT("0x%08X closed: the pack is not there"), uint32(Pack)));
			Close(Pack, TEXT("hidden"));
		}
	}
	// The window kept for the character comes back (after a login, once its pack is there). The final testing fixes: a side pack's window kept from
	// before is ignored.
	for (int32 Pack : Kept)
	{
		if (!IsOpen(Pack) && Snap.FindPack(Pack) && IsMainPack(Pack))
		{
			Open(Pack);
		}
	}
}

void ShowAll()
{
	for (const TSharedRef<SPersonalUIPackWindow>& W : Windows())
	{
		W->Show(PersonalUIBackpack::Current());
	}
}

void RedrawAll()
{
	for (const TSharedRef<SPersonalUIPackWindow>& W : Windows())
	{
		W->Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void CloseTips()
{
	for (const TSharedRef<SPersonalUIPackWindow>& W : Windows())
	{
		W->GetHost()->CloseTip();
	}
}

FString Describe()
{
	TArray<FString> Lines;
	for (const TSharedRef<SPersonalUIPackWindow>& W : Windows())
	{
		const FIntPoint L = W->GetLayout();
		const FPersonalUIBackpackPack* Shown = PersonalUIBackpack::Current().FindPack(W->GetShownPack());
		Lines.Add(FString::Printf(TEXT("'%s' showing '%s' %dx%d%s: %s"), *W->GetName(), Shown ? *Shown->Name : TEXT("?"), L.X, L.Y, W->IsScrolling() ? TEXT(" (scrolls)") : TEXT(""),
			*PersonalUIWindows::Describe(W->GetWindowId())));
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
