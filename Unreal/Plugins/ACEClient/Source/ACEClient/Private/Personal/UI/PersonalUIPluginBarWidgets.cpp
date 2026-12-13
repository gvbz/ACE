// New interface, the plugin bar's widgets (PersonalUIPluginBarWidgets.h).
#include "Personal/UI/PersonalUIPluginBarWidgets.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUIPluginBar.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUIStoneGround.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Mods/ACEPluginIcon.h"
#include "Mods/ACEPluginOrder.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

namespace PersonalUIPluginBarWidgetsData
{
	int32 Css(float V, int32 Step)
	{
		return PersonalUISlotGrid::CssPx(V, Step);
	}

	const FSlateBrush* White()
	{
		return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	}

	void Fill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& R, const FLinearColor& Color)
	{
		if (R.Width() > 0 && R.Height() > 0)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(R.Min.X), float(R.Min.Y), float(R.Width()), float(R.Height())), White(), ESlateDrawEffect::None, Color);
		}
	}

	void Ring(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& R, int32 T, const FLinearColor& Color)
	{
		Fill(Out, Layer, G, FIntRect(R.Min.X, R.Min.Y, R.Max.X, R.Min.Y + T), Color);
		Fill(Out, Layer, G, FIntRect(R.Min.X, R.Max.Y - T, R.Max.X, R.Max.Y), Color);
		Fill(Out, Layer, G, FIntRect(R.Min.X, R.Min.Y + T, R.Min.X + T, R.Max.Y - T), Color);
		Fill(Out, Layer, G, FIntRect(R.Max.X - T, R.Min.Y + T, R.Max.X, R.Max.Y - T), Color);
	}

	FIntRect Inset(const FIntRect& R, int32 By)
	{
		return FIntRect(R.Min.X + By, R.Min.Y + By, R.Max.X - By, R.Max.Y - By);
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Layout

namespace PersonalUIPluginBarWidgets
{
int32 FramePx(int32 Step)
{
	// The Shortcut Menu's frame: the thin line and the dark edge outside it.
	return PersonalUIShortcutBarsWidgets::FramePx(Step);
}

int32 IconPx(int32 Step)
{
	return PersonalUIPluginBarWidgetsData::Css(32.f, Step);
}

FLinearColor OpenColor()
{
	// gold-300, as the drawing's open outline (.ac-plugbar .ac-slot[aria-pressed]).
	return FLinearColor::FromSRGBColor(FColor(224, 199, 126));
}

int32 OpenWidthPx(int32 Step)
{
	return FMath::Max(1, PersonalUIPluginBarWidgetsData::Css(2.f, Step));
}

FLayoutPx Layout(int32 Step, int32 Entries, bool bHorizontal, bool bMinimized)
{
	using namespace PersonalUIPluginBarWidgetsData;
	FLayoutPx L;
	const int32 F = FramePx(Step);
	const int32 Slot = PersonalUISlotGrid::SlotPx(Step);
	const int32 Pitch = PersonalUISlotGrid::PitchPx(Step);
	const int32 Pad = PersonalUISlotGrid::PadSidePx(Step);
	const int32 Button = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
	const int32 ButtonGap = Css(2.f, Step);
	const int32 Edge = Css(3.f, Step);
	const int32 Space = Css(4.f, Step);
	const int32 N = bMinimized ? 0 : FMath::Max(0, Entries);
	const int32 Stack = 2 * Button + ButtonGap;
	// Across the bar: the slots with 8 on both sides, or the two buttons with 3 on both sides, whichever is larger.
	const int32 Cross = FMath::Max(2 * Pad + Slot, 2 * Edge + Stack);
	const int32 Run = PersonalUISlotGrid::RunPx(N, Step);
	const int32 ButtonsAt = N > 0 ? Pad + Run + Space : Edge;
	const int32 Along = ButtonsAt + Button + Edge;
	const FIntPoint Inside = bHorizontal ? FIntPoint(Along, Cross) : FIntPoint(Cross, Along);
	L.Size = Inside + FIntPoint(2 * F, 2 * F);
	L.Box = FIntRect(F, F, L.Size.X - F, L.Size.Y - F);
	const int32 SlotCross = (Cross - Slot) / 2;
	const int32 StackCross = (Cross - Stack) / 2;
	// A point along and across the bar, from the box's top left.
	auto At = [&](int32 AlongPx, int32 CrossPx) { return bHorizontal ? FIntPoint(F + AlongPx, F + CrossPx) : FIntPoint(F + CrossPx, F + AlongPx); };
	for (int32 I = 0; I < N; ++I)
	{
		const FIntPoint Min = At(Pad + I * Pitch, SlotCross);
		L.Slots.Add(FIntRect(Min, Min + FIntPoint(Slot, Slot)));
	}
	if (N > 0)
	{
		const FIntPoint Min = At(Pad, SlotCross);
		L.SlotRun = FIntRect(Min, Min + (bHorizontal ? FIntPoint(Run, Slot) : FIntPoint(Slot, Run)));
	}
	// Horizontal: Minimize above Pin at the right end; vertical: side by side at the bottom, Minimize first.
	const FIntPoint MinimizeAt = At(ButtonsAt, StackCross);
	const FIntPoint PinAt = At(ButtonsAt, StackCross + Button + ButtonGap);
	L.Minimize = FIntRect(MinimizeAt, MinimizeAt + FIntPoint(Button, Button));
	L.Pin = FIntRect(PinAt, PinAt + FIntPoint(Button, Button));
	return L;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// A slot

void SPersonalUIPluginSlot::Construct(const FArguments& InArgs)
{
	Id = InArgs._Id;
	Bar = InArgs._Bar;
	ForceLook = InArgs._ForceLook;
	// A click (a release over it): his toggle for the entry.
	const FString EntryId = Id;
	OnAct = FSimpleDelegate::CreateLambda([EntryId] { PersonalUIPluginBar::Click(EntryId, TEXT("click")); });
	// His built-in emblem as a child (it draws itself on a 32-unit canvas fitted to its box); collapsed when the entry has its own PNG.
	const TWeakPtr<SPersonalUIPluginSlot> Weak = SharedThis(this);
	ChildSlot
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Top)
	.Padding(TAttribute<FMargin>::CreateLambda([Weak]
	{
		const TSharedPtr<SPersonalUIPluginSlot> S = Weak.Pin();
		const int32 Step = PersonalUIScale::Step();
		const int32 SlotPx = PersonalUISlotGrid::SlotPx(Step);
		const int32 In = (SlotPx - PersonalUIPluginBarWidgets::IconPx(Step)) / 2;
		const int32 Down = S && S->GetLook() == EPersonalUIPressLook::Held ? PersonalUIPluginBarWidgetsData::Css(1.f, Step) : 0;
		return FMargin(PersonalUIScale::Units(In), PersonalUIScale::Units(In + Down), 0.f, 0.f);
	}))
	[
		SAssignNew(Emblem, SBox)
		.Visibility(EVisibility::HitTestInvisible)
		.WidthOverride_Lambda([] { return PersonalUIScale::Units(PersonalUIPluginBarWidgets::IconPx(PersonalUIScale::Step())); })
		.HeightOverride_Lambda([] { return PersonalUIScale::Units(PersonalUIPluginBarWidgets::IconPx(PersonalUIScale::Step())); })
		[
			SNew(SACEPluginIcon).Id(PersonalUIPluginBar::EmblemFor(Id))
		]
	];
	ReadIcon();
}

void SPersonalUIPluginSlot::ReadIcon()
{
	const PersonalUIPluginBar::FSource& S = PersonalUIPluginBar::Source();
	UTexture2D* Next = S.Texture ? S.Texture(Id) : nullptr;
	if (Next != Texture.Get() || (!Next && Texture.IsValid()))
	{
		Texture = Next;
		if (Next)
		{
			Brush.SetResourceObject(Next);
			Brush.ImageSize = FVector2D(Next->GetSizeX(), Next->GetSizeY());
			Brush.DrawAs = ESlateBrushDrawType::Image;
		}
		Invalidate(EInvalidateWidgetReason::Paint);
	}
	if (Emblem)
	{
		Emblem->SetVisibility(Next ? EVisibility::Collapsed : EVisibility::HitTestInvisible);
	}
}

void SPersonalUIPluginSlot::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPersonalUIPressable::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// A plugin may change its icon while it runs (as his badge follows it): read again twice a second, nothing built.
	if (InCurrentTime >= NextIconRead)
	{
		NextIconRead = InCurrentTime + .5;
		ReadIcon();
	}
	// The tooltip after half a second over the slot (none while held).
	if (HoverSince >= 0.0 && !GetPress().IsHeld() && InCurrentTime - HoverSince > .5)
	{
		HoverSince = -1.0;
		if (const TSharedPtr<SPersonalUIPluginBarWidget> B = Bar.Pin())
		{
			B->ShowTip(Id, LastCursor);
		}
	}
}

void SPersonalUIPluginSlot::ShowTipForTests()
{
	if (const TSharedPtr<SPersonalUIPluginBarWidget> B = Bar.Pin())
	{
		B->ShowTip(Id, LastCursor);
	}
}

void SPersonalUIPluginSlot::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SPersonalUIPressable::OnMouseEnter(MyGeometry, MouseEvent);
	HoverSince = FPlatformTime::Seconds();
	LastCursor = MouseEvent.GetScreenSpacePosition();
}

void SPersonalUIPluginSlot::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SPersonalUIPressable::OnMouseLeave(MouseEvent);
	HoverSince = -1.0;
	if (const TSharedPtr<SPersonalUIPluginBarWidget> B = Bar.Pin())
	{
		B->CloseTip();
	}
}

FReply SPersonalUIPluginSlot::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	LastCursor = MouseEvent.GetScreenSpacePosition();
	return SPersonalUIPressable::OnMouseMove(MyGeometry, MouseEvent);
}

FReply SPersonalUIPluginSlot::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	HoverSince = -1.0;
	if (const TSharedPtr<SPersonalUIPluginBarWidget> B = Bar.Pin())
	{
		B->CloseTip();
	}
	// A right press is taken and does nothing (his bar has no right click).
	FReply Reply = SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		// A drag may become his reorder drag (OnDragDetected decides by his rule).
		Reply = Reply.DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}
	return Reply;
}

FReply SPersonalUIPluginSlot::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const PersonalUIPluginBar::FSource& S = PersonalUIPluginBar::Source();
	FReply Reply = S.BeginReorder ? S.BeginReorder(Id) : FReply::Unhandled();
	if (Reply.IsEventHandled())
	{
		// His reorder drag took over: the press ends without its click.
		CancelPress();
		PersonalUIPluginBar::Log(FString::Printf(TEXT("'%s' reorder drag started"), *Id));
	}
	return Reply;
}

bool SPersonalUIPluginSlot::IsOpenNow() const
{
	const PersonalUIPluginBar::FSource& S = PersonalUIPluginBar::Source();
	return S.IsOpen && S.IsOpen(Id);
}

FName SPersonalUIPluginSlot::GetPieceName() const
{
	return SPersonalUIItemSlot::PieceName(EPersonalUISlotKind::Filled, GetLook());
}

int32 SPersonalUIPluginSlot::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIPluginBarWidgetsData;
	const int32 Step = PersonalUIScale::Step();
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const FIntRect Whole(0, 0, Size.X, Size.Y);
	// As a Shortcut Menu slot: the slot's ground and looks inside its line, the line over them.
	const int32 LineW = PersonalUIShortcutBarsWidgets::SlotLineWidthPx(Step);
	const FIntRect In = Inset(Whole, LineW);
	OutDrawElements.PushClip(FSlateClippingZone(PersonalUIPaint::Px(AllottedGeometry, float(In.Min.X), float(In.Min.Y), float(In.Width()), float(In.Height()))));
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), 0, 0, Size.X, Size.Y);
	// The icon, 32 css px centered (1 css px lower while held): the entry's PNG fitted to the box, or his emblem (the child).
	int32 Layer = LayerId + 1;
	if (const UTexture2D* T = Texture.Get())
	{
		const int32 Icon = PersonalUIPluginBarWidgets::IconPx(Step);
		const int32 Down = GetLook() == EPersonalUIPressLook::Held ? Css(1.f, Step) : 0;
		const float K = FMath::Min(float(Icon) / FMath::Max(1, T->GetSizeX()), float(Icon) / FMath::Max(1, T->GetSizeY()));
		const int32 W = FMath::RoundToInt(T->GetSizeX() * K), H = FMath::RoundToInt(T->GetSizeY() * K);
		const int32 X = (Size.X - W) / 2, Y = (Size.Y - H) / 2 + Down;
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, PersonalUIPaint::Px(AllottedGeometry, float(X), float(Y), float(W), float(H)), &Brush);
	}
	else
	{
		Layer = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Layer, InWidgetStyle, bParentEnabled);
	}
	// Its window open: the gold outline just inside the slot line.
	if (IsOpenNow())
	{
		Ring(OutDrawElements, Layer + 1, AllottedGeometry, In, PersonalUIPluginBarWidgets::OpenWidthPx(Step), PersonalUIPluginBarWidgets::OpenColor());
	}
	OutDrawElements.PopClip();
	if (const FSlateBrush* Line = PersonalUIShortcutBarsWidgets::SlotLineBrush(Size.X, Step); Line && Size.X == Size.Y)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer + 2, PersonalUIPaint::Px(AllottedGeometry, 0.f, 0.f, float(Size.X), float(Size.Y)), Line, ESlateDrawEffect::None,
			PersonalUIPaint::ThinLine());
	}
	return Layer + 3;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The bar

void SPersonalUIPluginBarWidget::Construct(const FArguments& InArgs)
{
	ForceButtonLook = InArgs._ForceButtonLook;
	SetVisibility(InArgs._Visibility);
	Build();
}

TSharedPtr<SPersonalUIPluginBarWidget> SPersonalUIPluginBarWidget::FindIn(const TSharedPtr<SWidget>& Content)
{
	static const FName Type(TEXT("SPersonalUIPluginBarWidget"));
	return Content && Content->GetType() == Type ? StaticCastSharedPtr<SPersonalUIPluginBarWidget>(Content) : nullptr;
}

bool SPersonalUIPluginBarWidget::IsChromeShown() const
{
	const FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	return !Desk.IsOpen(PersonalUIPluginBar::WindowId) || Desk.IsChromeShown(PersonalUIPluginBar::WindowId);
}

bool SPersonalUIPluginBarWidget::IsMinimizeShown() const
{
	return IsChromeShown() || PersonalUIPluginBar::IsMinimized();
}

TSharedPtr<SPersonalUIPluginSlot> SPersonalUIPluginBarWidget::FindSlot(const FString& Id) const
{
	for (const TSharedPtr<SPersonalUIPluginSlot>& S : Slots)
	{
		if (S && S->GetId() == Id)
		{
			return S;
		}
	}
	return nullptr;
}

void SPersonalUIPluginBarWidget::Build()
{
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	BuiltGeneration = PersonalUIPluginBar::Generation();
	PersonalUIPluginBar::CountBuild();
	const TArray<FString>& Entries = PersonalUIPluginBar::Entries();
	L = PersonalUIPluginBarWidgets::Layout(Step, Entries.Num(), PersonalUIPluginBar::IsHorizontal(), PersonalUIPluginBar::IsMinimized());
	const TWeakPtr<SPersonalUIPluginBarWidget> Weak = SharedThis(this);
	auto Chrome = [Weak](EVisibility Shown) -> TAttribute<EVisibility>
	{
		return TAttribute<EVisibility>::CreateLambda([Weak, Shown]
		{
			const TSharedPtr<SPersonalUIPluginBarWidget> B = Weak.Pin();
			return B && B->IsChromeShown() ? Shown : EVisibility::Collapsed;
		});
	};
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(L.Size);
	// The slots and the gaps between them always take presses (pinned too); the band around them only with the chrome (Blocker below).
	// Check 78 fixes 2 (gvbz, 2026-12-12): the slots are in their blocker, not over it, as the Shortcut Menu's: the world asks for a blocker
	// on the path of widgets under the pointer, so pinned, what is behind a slot showed its tooltip.
	RunBlocker.Reset();
	const TSharedRef<SPersonalUIPxCanvas> RunCanvas = SNew(SPersonalUIPxCanvas);
	RunCanvas->SetSizePx(L.SlotRun.Size());
	if (L.SlotRun.Area() > 0)
	{
		RunBlocker = PersonalUIHit::Blocker(RunCanvas);
		Canvas->Add(RunBlocker.ToSharedRef(), L.SlotRun);
	}
	Slots.Reset();
	for (int32 I = 0; I < L.Slots.Num() && I < Entries.Num(); ++I)
	{
		TSharedRef<SPersonalUIPluginSlot> S = SNew(SPersonalUIPluginSlot).Id(Entries[I]).Bar(Weak);
		Slots.Add(S);
		// In his order target, so a reorder drag (from this bar or his Plugin Manager's rows) drops here with his insertion line.
		RunCanvas->Add(SNew(SACEPluginOrderTarget).Host(PersonalUIPluginBar::PluginHost()).Id(Entries[I]).LockId(PersonalUIPluginBar::HisBarId)
			.Horizontal(PersonalUIPluginBar::IsHorizontal())[S], FIntRect(L.Slots[I].Min - L.SlotRun.Min, L.Slots[I].Max - L.SlotRun.Min));
	}
	const FString Id = PersonalUIPluginBar::WindowId;
	SAssignNew(MinimizeButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Minimize).ForceLook(ForceButtonLook)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIPluginBar::ToggleMinimized(TEXT("Minimize")); }));
	SAssignNew(PinButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Pin).ForceLook(ForceButtonLook)
		.bOn_Lambda([Id] { return PersonalUIWindows::Desk().IsPinned(Id); })
		.OnClicked(FSimpleDelegate::CreateLambda([Id] { PersonalUIWindows::SetPinned(Id, !PersonalUIWindows::Desk().IsPinned(Id)); }));
	// Fixes A (gvbz, 2026-12-03): minimized and pinned together, Minimize stays, alone (no frame, no Pin), so the bar comes back without
	// Quick-show; the button takes its press itself, as a slot does when pinned. It is in a blocker of its own
	// (Check 78 fixes 2), which takes the pointer only while it shows.
	MinimizeButton->SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak]
	{
		const TSharedPtr<SPersonalUIPluginBarWidget> B = Weak.Pin();
		return B && B->IsMinimizeShown() ? EVisibility::Visible : EVisibility::Collapsed;
	}));
	const TSharedRef<SWidget> MinimizeBlocker = PersonalUIHit::Blocker(MinimizeButton.ToSharedRef());
	MinimizeBlocker->SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak]
	{
		const TSharedPtr<SPersonalUIPluginBarWidget> B = Weak.Pin();
		return B && B->IsMinimizeShown() ? EVisibility::Visible : EVisibility::SelfHitTestInvisible;
	}));
	PinButton->SetVisibility(Chrome(EVisibility::Visible));
	Canvas->Add(MinimizeBlocker, L.Minimize);
	Canvas->Add(PinButton.ToSharedRef(), L.Pin);
	Blocker = PersonalUIHit::Blocker(Canvas.ToSharedRef());
	Blocker->SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak]
	{
		const TSharedPtr<SPersonalUIPluginBarWidget> B = Weak.Pin();
		return B && B->IsChromeShown() ? EVisibility::Visible : EVisibility::SelfHitTestInvisible;
	}));
	ChildSlot
	[
		SAssignNew(Anchor, SPersonalUIPopupAnchor)
		[
			SNew(SOverlay) + SOverlay::Slot()[Blocker.ToSharedRef()]
		]
	];
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIPluginBarWidget::ShowTip(const FString& Id, FVector2D Absolute)
{
	if (!Anchor || Anchor->IsMenuOpen())
	{
		return;
	}
	// Fixes A (gvbz, 2026-12-03): the plugin's name only; no status and no hints.
	const PersonalUIPluginBar::FSource& S = PersonalUIPluginBar::Source();
	const FString Title = S.Title ? S.Title(Id) : FString();
	if (Title.IsEmpty())
	{
		return;
	}
	OpenTip = Title;
	Anchor->Open(SNew(SPersonalUITooltip).Title(FText::FromString(Title)), Absolute + PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()), false, false);
}

void SPersonalUIPluginBarWidget::CloseTip()
{
	if (Anchor && Anchor->IsOpen() && !Anchor->IsMenuOpen())
	{
		Anchor->Close();
	}
	OpenTip.Empty();
}

void SPersonalUIPluginBarWidget::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (BuiltStep != PersonalUIScale::Step() || BuiltGeneration != PersonalUIPluginBar::Generation())
	{
		Build();
	}
}

int32 SPersonalUIPluginBarWidget::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIPluginBarWidgetsData;
	// The Shortcut Menu's look: 1 css px of black at 85% outside, the thin line, the stone ground inside it at full strength (no opacity
	// option applies). Pinned: none of it; the slots alone.
	int32 Next = LayerId;
	if (IsChromeShown())
	{
		const int32 One = PersonalUIPluginBarWidgets::FramePx(BuiltStep) / 2;
		const FIntRect Box(2 * One, 2 * One, L.Size.X - 2 * One, L.Size.Y - 2 * One);
		// Plan 48: the shared thin border with rounded corners.
		PersonalUIThinBorder::Paint(OutDrawElements, LayerId, AllottedGeometry, FIntRect(Box.Min - FIntPoint(2 * One), Box.Max + FIntPoint(2 * One)), One, true);
		Next = PersonalUIStoneGround::Paint(OutDrawElements, LayerId, AllottedGeometry, Box, FIntPoint(2 * One, 2 * One), 1.f);
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Next, InWidgetStyle, bParentEnabled);
}
