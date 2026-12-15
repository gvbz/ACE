#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIPieceNames.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUISizes::ESize;
using PersonalUISizes::EText;
using PersonalUIScale::Units;

namespace PersonalUIFonts
{
FSpec Section() { return {true, 18.f, 20.f, 0.04f}; }
// Fixes before the merge (gvbz, 2026-12-01): every line of a tooltip has the tooltip lines' size (Small); the title keeps its face.
FSpec TipTitle() { return {true, Small().Css, Small().LineCss, 0.03f}; }
FSpec Small() { return {false, 13.f, 19.f, 0.f}; }
FSpec Count() { return {true, 12.f, 13.f, 0.f}; }
FSpec Body() { return {false, float(PersonalUISizes::TextCss), float(PersonalUISizes::TextLineCss), 0.015f}; }

FSlateFontInfo Font(const FSpec& Spec)
{
	FSlateFontInfo Info = FPersonalUIStyle::Get().Font(Spec.bBold ? EText::Title : EText::Body);
	Info.Size = Spec.Css * 0.75f;
	Info.LetterSpacing = FMath::RoundToInt(Spec.SpacingEm * 1000.f);
	return Info;
}

int32 LineHeightPx(const FSpec& Spec, int32 Step)
{
	return PersonalUISizes::CssPx(Spec.LineCss, Step);
}

int32 LineTopPx(int32 BoxH, const FSpec& Spec, int32 Step)
{
	const int32 Line = LineHeightPx(Spec, Step);
	int32 Half = 0;
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		const int32 Natural = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->GetMaxCharacterHeight(Font(Spec), Step / 100.f);
		Half = Natural > 0 ? FMath::FloorToInt((Line - Natural) / 2.f) : 0;
	}
	return (BoxH - Line) / 2 + Half;
}

int32 WidthPx(const FString& Text, const FSpec& Spec, int32 Step)
{
	return PersonalUIText::CssWidthPx(Text, Font(Spec), Step);
}
}

namespace PersonalUIListsData
{
	FLinearColor Hex(uint32 Rgb, float Alpha = 1.f)
	{
		return FLinearColor(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF)).CopyWithNewOpacity(Alpha);
	}

	/** A plain color over a box in physical pixels. */
	void Fill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float X, float Y, float W, float H, FLinearColor Color)
	{
		static const FSlateColorBrush White(FLinearColor::White);
		if (W > 0.f && H > 0.f)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, X, Y, W, H), &White, ESlateDrawEffect::None, Color);
		}
	}

	const TCHAR* LookName(EPersonalUIPressLook Look)
	{
		return Look == EPersonalUIPressLook::Held ? TEXT("held") : Look == EPersonalUIPressLook::Hover ? TEXT("hover") : TEXT("ready");
	}

	/** A child's place from pixels: local units of the geometry. */
	FGeometry ChildPx(const FGeometry& G, const TSharedRef<SWidget>& Child, float X, float Y, float W, float H)
	{
		const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
		return G.MakeChild(FVector2D(W, H) / Scale, FSlateLayoutTransform(FVector2D(X, Y) / Scale));
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Scrollbar

void SPersonalUIScrollCap::Construct(const FArguments& InArgs)
{
	bChain = InArgs._bChain;
	bHorizontal = InArgs._bHorizontal;
	bEnd = InArgs._bEnd;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	const float Size = Units(ESize::ScrollArrow);
	ChildSlot[SNew(SBox).WidthOverride(Size).HeightOverride(Size)];
}

FName SPersonalUIScrollCap::PieceName(bool bInChain, bool bInHorizontal, bool bInEnd, EPersonalUIPressLook Look)
{
	const TCHAR* Dir = bInHorizontal ? (bInEnd ? TEXT("right") : TEXT("left")) : (bInEnd ? TEXT("down") : TEXT("up"));
	return PersonalUIPieceNames::Join(bInHorizontal ? TEXT("h") : TEXT(""), TEXT("scroll_"), bInChain ? TEXT("chain_") : TEXT(""), TEXT("cap_"), Dir, TEXT("_"), PersonalUIListsData::LookName(Look));
}

FName SPersonalUIScrollCap::GetPieceName() const
{
	return PieceName(bChain, bHorizontal, bEnd, GetLook());
}

int32 SPersonalUIScrollCap::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), 0, 0, Size.X, Size.Y);
	return LayerId;
}

void SPersonalUIScrollThumb::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	ForceLook = InArgs._ForceLook;
}

EPersonalUIPressLook SPersonalUIScrollThumb::GetThumbLook() const
{
	if (ForceLook.IsSet())
	{
		return ForceLook.GetValue();
	}
	if (!CanAct())
	{
		return EPersonalUIPressLook::Ready;
	}
	return GetPress().IsHeld() ? EPersonalUIPressLook::Held : GetPress().IsOver() ? EPersonalUIPressLook::Hover : EPersonalUIPressLook::Ready;
}

FName SPersonalUIScrollThumb::PieceName(bool bChain, bool bHorizontal, EPersonalUIPressLook Look)
{
	return PersonalUIPieceNames::Join(bHorizontal ? TEXT("h") : TEXT(""), TEXT("scroll_"), bChain ? TEXT("chain_") : TEXT(""), TEXT("thumb_"), PersonalUIListsData::LookName(Look));
}

FName SPersonalUIScrollThumb::GetPieceName() const
{
	const TSharedPtr<SPersonalUIScrollbar> Bar = Owner.Pin();
	return PieceName(Bar && Bar->IsChain(), Bar && Bar->IsHorizontal(), GetThumbLook());
}

FReply SPersonalUIScrollThumb::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FReply Reply = SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
	const TSharedPtr<SPersonalUIScrollbar> Bar = Owner.Pin();
	if (Bar && GetPress().IsHeld())
	{
		const FVector2D At = MouseEvent.GetScreenSpacePosition();
		DragStartAbs = float(Bar->IsHorizontal() ? At.X : At.Y);
		DragStartThumb = Bar->ThumbPx(Bar->LengthPx() - 2 * SPersonalUIScrollbar::ThicknessPx()).X;
	}
	return Reply;
}

FReply SPersonalUIScrollThumb::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FReply Reply = SPersonalUIPressable::OnMouseMove(MyGeometry, MouseEvent);
	const TSharedPtr<SPersonalUIScrollbar> Bar = Owner.Pin();
	if (Bar && GetPress().IsHeld())
	{
		// Desktop pixels are physical pixels: the handle moves as far as the cursor.
		const FVector2D At = MouseEvent.GetScreenSpacePosition();
		Bar->DragThumbTo(DragStartThumb + float(Bar->IsHorizontal() ? At.X : At.Y) - DragStartAbs);
	}
	return Reply;
}

int32 SPersonalUIScrollThumb::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), 0, 0, Size.X, Size.Y);
	const TSharedPtr<SPersonalUIScrollbar> Bar = Owner.Pin();
	if (Bar && !Bar->IsChain())
	{
		// The ridges, centered on the handle.
		const FName Ridges = Bar->IsHorizontal() ? TEXT("hscroll_thumb_ridges") : TEXT("scroll_thumb_ridges");
		const FIntPoint R = FPersonalUIStyle::Get().SizePx(Ridges);
		if (R.X > 0 && !FPersonalUIStyle::Get().IsFallback(Ridges))
		{
			PersonalUIControlsData::PaintImage(OutDrawElements, LayerId + 1, AllottedGeometry, Ridges, (Size.X - R.X) / 2, (Size.Y - R.Y) / 2, R.X, R.Y);
		}
	}
	return LayerId + 1;
}

SPersonalUIScrollbar::SPersonalUIScrollbar()
	: Children(this)
{
}

void SPersonalUIScrollbar::Construct(const FArguments& InArgs)
{
	bChain = InArgs._bChain;
	bHorizontal = InArgs._bHorizontal;
	OffsetAttribute = InArgs._Offset;
	ViewAttribute = InArgs._ViewSize;
	ContentAttribute = InArgs._ContentSize;
	OwnOffset = InArgs._Offset.Get(0.f);
	StepSize = FMath::Max(InArgs._StepSize, KINDA_SMALL_NUMBER);
	ForceThumbCss = InArgs._ForceThumbCss;
	bAlways = InArgs._bAlways;
	OnScrolled = InArgs._OnScrolled;
	TWeakPtr<SPersonalUIScrollbar> Weak = SharedThis(this);
	StartCap = SNew(SPersonalUIScrollCap).bChain(bChain).bHorizontal(bHorizontal).bEnd(false).ForceLook(InArgs._ForceLook)
		.OnClicked(FSimpleDelegate::CreateLambda([Weak] { if (const TSharedPtr<SPersonalUIScrollbar> B = Weak.Pin()) B->StepBy(-1); }));
	EndCap = SNew(SPersonalUIScrollCap).bChain(bChain).bHorizontal(bHorizontal).bEnd(true).ForceLook(InArgs._ForceLook)
		.OnClicked(FSimpleDelegate::CreateLambda([Weak] { if (const TSharedPtr<SPersonalUIScrollbar> B = Weak.Pin()) B->StepBy(1); }));
	Thumb = SNew(SPersonalUIScrollThumb).Owner(Weak).ForceLook(InArgs._ForceLook);
	Children.Add(Thumb.ToSharedRef());
	Children.Add(StartCap.ToSharedRef());
	Children.Add(EndCap.ToSharedRef());
}

int32 SPersonalUIScrollbar::ThicknessPx()
{
	return PersonalUIScale::Px(ESize::ScrollbarWidth);
}

float SPersonalUIScrollbar::GetOffset() const
{
	const float Value = OffsetAttribute.IsBound() ? OffsetAttribute.Get() : OwnOffset;
	return FMath::Clamp(Value, 0.f, MaxOffset());
}

void SPersonalUIScrollbar::ScrollTo(float NewOffset)
{
	const float Clamped = FMath::Clamp(NewOffset, 0.f, MaxOffset());
	if (FMath::IsNearlyEqual(Clamped, GetOffset()))
	{
		return;
	}
	if (!OffsetAttribute.IsBound())
	{
		OwnOffset = Clamped;
	}
	OnScrolled.ExecuteIfBound(Clamped);
}

void SPersonalUIScrollbar::StepBy(int32 Steps)
{
	ScrollTo(GetOffset() + Steps * StepSize);
}

void SPersonalUIScrollbar::Page(int32 Direction)
{
	ScrollTo(GetOffset() + Direction * FMath::Max(GetViewSize(), StepSize));
}

FIntPoint SPersonalUIScrollbar::ThumbPx(int32 TrackPx) const
{
	TrackPx = FMath::Max(0, TrackPx);
	const int32 Step = PersonalUIScale::Step();
	if (ForceThumbCss.IsSet())
	{
		return FIntPoint(PersonalUISizes::CssPx(float(ForceThumbCss->X), Step), PersonalUISizes::CssPx(float(ForceThumbCss->Y), Step));
	}
	const float Content = GetContentSize();
	if (!IsNeeded() || Content <= 0.f)
	{
		return FIntPoint(0, TrackPx);
	}
	const int32 Min = FMath::Min(TrackPx, PersonalUISizes::CssPx(20.f, Step));
	const int32 Length = FMath::Clamp(FMath::RoundToInt(TrackPx * GetViewSize() / Content), Min, TrackPx);
	const int32 Start = FMath::RoundToInt((TrackPx - Length) * GetOffset() / MaxOffset());
	return FIntPoint(Start, Length);
}

void SPersonalUIScrollbar::DragThumbTo(float TrackPos)
{
	const int32 Track = LengthPx() - 2 * ThicknessPx();
	const FIntPoint T = ThumbPx(Track);
	const float Room = float(Track - T.Y);
	if (Room <= 0.f)
	{
		return;
	}
	ScrollTo(FMath::Clamp(TrackPos / Room, 0.f, 1.f) * MaxOffset());
}

void SPersonalUIScrollbar::PressTrackAt(float AlongPx)
{
	const int32 Cap = ThicknessPx();
	const FIntPoint T = ThumbPx(LengthPx() - 2 * Cap);
	if (AlongPx < Cap || AlongPx >= LengthPx() - Cap)
	{
		return;
	}
	if (AlongPx < Cap + T.X)
	{
		Page(-1);
	}
	else if (AlongPx >= Cap + T.X + T.Y)
	{
		Page(1);
	}
}

void SPersonalUIScrollbar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	LastLengthPx = bHorizontal ? Size.X : Size.Y;
	PersonalUIWheel::SetUsesWheel(AsShared(), IsNeeded());
}

void SPersonalUIScrollbar::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	using PersonalUIListsData::ChildPx;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const int32 Length = bHorizontal ? Size.X : Size.Y;
	const int32 Thick = bHorizontal ? Size.Y : Size.X;
	LastLengthPx = Length;
	if (!IsDrawn())
	{
		// 2026-11-30 (gvbz, audit): nothing to scroll: no part of the bar (no track, arrow blocks or handle), and no press on it.
		return;
	}
	const int32 Cap = ThicknessPx();
	const FIntPoint T = ThumbPx(Length - 2 * Cap);
	auto Place = [&](const TSharedPtr<SWidget>& Child, int32 Along, int32 Len)
	{
		if (!Child || !ArrangedChildren.Accepts(Child->GetVisibility()))
		{
			return;
		}
		const FGeometry G = bHorizontal ? ChildPx(AllottedGeometry, Child.ToSharedRef(), float(Along), 0.f, float(Len), float(Thick))
			: ChildPx(AllottedGeometry, Child.ToSharedRef(), 0.f, float(Along), float(Thick), float(Len));
		ArrangedChildren.AddWidget(FArrangedWidget(Child.ToSharedRef(), G));
	};
	Place(Thumb, Cap + T.X, T.Y);
	Place(StartCap, 0, Cap);
	Place(EndCap, Length - Cap, Cap);
}

FVector2D SPersonalUIScrollbar::ComputeDesiredSize(float) const
{
	const float Thick = Units(ThicknessPx());
	return bHorizontal ? FVector2D(Thick * 4.f, Thick) : FVector2D(Thick, Thick * 4.f);
}

FReply SPersonalUIScrollbar::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!IsDrawn())
	{
		return FReply::Unhandled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	// On the track (the arrows and the handle take their own presses): a page toward the press.
	const float Scale = MyGeometry.Scale > KINDA_SMALL_NUMBER ? MyGeometry.Scale : 1.f;
	const FVector2D Local = FVector2D(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition())) * Scale;
	LastLengthPx = bHorizontal ? PersonalUIPaint::SizePx(MyGeometry).X : PersonalUIPaint::SizePx(MyGeometry).Y;
	PressTrackAt(float(bHorizontal ? Local.X : Local.Y));
	return FReply::Handled();
}

FReply SPersonalUIScrollbar::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!IsNeeded())
	{
		return FReply::Unhandled();
	}
	StepBy(MouseEvent.GetWheelDelta() > 0.f ? -1 : 1);
	return FReply::Handled();
}

int32 SPersonalUIScrollbar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!IsDrawn())
	{
		return LayerId;
	}
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	if (!bChain)
	{
		// The track under the whole bar; the arrows go over its ends.
		PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, bHorizontal ? TEXT("hscroll_track") : TEXT("scroll_track"), 0, 0, Size.X, Size.Y);
	}
	else
	{
		// The chain: its tile repeated from the bar's start (a whole number of links and pixels), the last one cut.
		const FName Tile = bHorizontal ? TEXT("hscroll_chain_track_tile") : TEXT("scroll_chain_track_tile");
		const FIntPoint T = Style.SizePx(Tile);
		const int32 Along = bHorizontal ? T.X : T.Y;
		if (Along > 0 && !Style.IsFallback(Tile))
		{
			OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry));
			const int32 Length = bHorizontal ? Size.X : Size.Y;
			for (int32 P = 0; P < Length; P += Along)
			{
				FSlateDrawElement::MakeBox(OutDrawElements, LayerId, bHorizontal ? PersonalUIPaint::Px(AllottedGeometry, float(P), 0.f, float(T.X), float(T.Y))
					: PersonalUIPaint::Px(AllottedGeometry, 0.f, float(P), float(T.X), float(T.Y)), Style.GetBrush(Tile));
			}
			OutDrawElements.PopClip();
		}
		else
		{
			PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, Tile, 0, 0, Size.X, Size.Y);
		}
	}
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	int32 Max = LayerId + 1;
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FArrangedWidget& Child = Arranged[I];
		Max = FMath::Max(Max, Child.Widget->Paint(Args.WithNewParent(this), Child.Geometry, MyCullingRect, OutDrawElements, LayerId + 1 + I * 2, InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
	}
	return Max;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Scroll box

SPersonalUIScrollArea::SPersonalUIScrollArea()
	: Children(this)
{
}

void SPersonalUIScrollArea::Construct(const FArguments& InArgs)
{
	OffsetPx = InArgs._OffsetPx;
	Children.Add(InArgs._Content.Widget);
	SetClipping(EWidgetClipping::ClipToBounds);
}

int32 SPersonalUIScrollArea::ContentPx() const
{
	return Children.Num() ? FMath::RoundToInt(Children[0]->GetDesiredSize().Y * PersonalUIScale::Factor()) : 0;
}

void SPersonalUIScrollArea::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	if (!Children.Num() || !ArrangedChildren.Accepts(Children[0]->GetVisibility()))
	{
		return;
	}
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const float Offset = FMath::RoundToFloat(OffsetPx.Get(0.f));
	const TSharedRef<SWidget> Child = Children[0];
	ArrangedChildren.AddWidget(FArrangedWidget(Child, PersonalUIListsData::ChildPx(AllottedGeometry, Child, 0.f, -Offset, float(Size.X), float(FMath::Max(ContentPx(), Size.Y)))));
}

FVector2D SPersonalUIScrollArea::ComputeDesiredSize(float) const
{
	return Children.Num() ? Children[0]->GetDesiredSize() : FVector2D::ZeroVector;
}

SPersonalUIScrollBox::SPersonalUIScrollBox()
	: Children(this)
{
}

void SPersonalUIScrollBox::Construct(const FArguments& InArgs)
{
	const int32 Step = PersonalUIScale::Step();
	bBare = InArgs._bBare;
	SizePx = FIntPoint(PersonalUISizes::CssPx(float(InArgs._WidthCss), Step), PersonalUISizes::CssPx(float(InArgs._HeightCss), Step));
	StepPx = FMath::Max(1, PersonalUISizes::CssPx(float(InArgs._StepCss), Step));
	TWeakPtr<SPersonalUIScrollBox> Weak = SharedThis(this);
	Area = SNew(SPersonalUIScrollArea).OffsetPx_Lambda([Weak] { const TSharedPtr<SPersonalUIScrollBox> B = Weak.Pin(); return B ? B->GetOffsetPx() : 0.f; })
		[
			InArgs._Content.Widget
		];
	Bar = SNew(SPersonalUIScrollbar)
		.bChain(InArgs._bChain)
		.Offset_Lambda([Weak] { const TSharedPtr<SPersonalUIScrollBox> B = Weak.Pin(); return B ? B->GetOffsetPx() : 0.f; })
		.ViewSize_Lambda([Weak] { const TSharedPtr<SPersonalUIScrollBox> B = Weak.Pin(); return B ? float(B->ViewPx()) : 1.f; })
		.ContentSize_Lambda([Weak] { const TSharedPtr<SPersonalUIScrollBox> B = Weak.Pin(); return B && B->Area ? float(B->Area->ContentPx()) : 1.f; })
		.StepSize(float(StepPx))
		.ForceLook(InArgs._ForceLook)
		.ForceThumbCss(InArgs._ForceThumbCss)
		.bAlways(InArgs._bAlwaysBar)
		.OnScrolled(FOnPersonalUIValue::CreateLambda([Weak](float Value) { if (const TSharedPtr<SPersonalUIScrollBox> B = Weak.Pin()) B->SetOffsetPx(Value); }));
	Children.Add(Area.ToSharedRef());
	Children.Add(Bar.ToSharedRef());
}

void SPersonalUIScrollBox::SetViewHeightPx(int32 HeightPx)
{
	if (SizePx.Y != HeightPx)
	{
		SizePx.Y = FMath::Max(0, HeightPx);
		OffsetPx = FMath::Clamp(OffsetPx, 0.f, MaxOffsetPx());
		Invalidate(EInvalidateWidgetReason::Layout);
	}
}

float SPersonalUIScrollBox::MaxOffsetPx() const
{
	return Area ? float(FMath::Max(0, Area->ContentPx() - SizePx.Y)) : 0.f;
}

void SPersonalUIScrollBox::SetOffsetPx(float InOffset)
{
	// HUD sizes side item (2026-11-29): a box built this frame has no content height yet (its content is measured at the next layout
	// pass), so clamping now would put it at the top (a Settings page built again after a change lost its place). The offset is kept as
	// asked until the content has its height; then the tick clamps it.
	OffsetPx = IsMeasured() ? FMath::Clamp(FMath::RoundToFloat(InOffset), 0.f, MaxOffsetPx()) : FMath::Max(0.f, FMath::RoundToFloat(InOffset));
}

bool SPersonalUIScrollBox::IsMeasured() const
{
	return Area && Area->ContentPx() > 0;
}

void SPersonalUIScrollBox::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The wheel is the box's only while it has something to scroll; then it does not zoom the camera.
	PersonalUIWheel::SetUsesWheel(AsShared(), IsNeeded());
	if (IsMeasured())
	{
		OffsetPx = FMath::Clamp(OffsetPx, 0.f, MaxOffsetPx());
	}
}

void SPersonalUIScrollBox::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	using PersonalUIListsData::ChildPx;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const int32 BarW = IsNeeded() || Bar->IsAlways() ? SPersonalUIScrollbar::ThicknessPx() : 0;
	if (ArrangedChildren.Accepts(Area->GetVisibility()))
	{
		ArrangedChildren.AddWidget(FArrangedWidget(Area.ToSharedRef(), ChildPx(AllottedGeometry, Area.ToSharedRef(), 0.f, 0.f, float(Size.X - BarW), float(Size.Y))));
	}
	if (BarW > 0 && ArrangedChildren.Accepts(Bar->GetVisibility()))
	{
		ArrangedChildren.AddWidget(FArrangedWidget(Bar.ToSharedRef(), ChildPx(AllottedGeometry, Bar.ToSharedRef(), float(Size.X - BarW), 0.f, float(BarW), float(Size.Y))));
	}
}

FVector2D SPersonalUIScrollBox::ComputeDesiredSize(float) const
{
	return FVector2D(Units(SizePx.X), Units(SizePx.Y));
}

FReply SPersonalUIScrollBox::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!IsNeeded())
	{
		return FReply::Unhandled();
	}
	SetOffsetPx(OffsetPx + (MouseEvent.GetWheelDelta() > 0.f ? -StepPx : StepPx));
	return FReply::Handled();
}

int32 SPersonalUIScrollBox::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIListsData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	if (!bBare)
	{
		PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("list_box"), 0, 0, Size.X, Size.Y);
	}
	const int32 Max = SPanel::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
	// Stage D4: no lines when the bar is hidden (a pinned pack window).
	if ((!IsNeeded() && !Bar->IsAlways()) || !Bar->GetVisibility().IsVisible())
	{
		return Max;
	}
	// The scroll box's own lines at its bar: the box's thin line again on the bar's left, and two lines (1 and 2.4 css px)
	// against each arrow block, toward the track. The 1 css px lines are thin-line (2026-11-26; they were gold-700).
	const float K = PersonalUIScale::Factor();
	const int32 BarPx = SPersonalUIScrollbar::ThicknessPx();
	const float X = float(Size.X - BarPx);
	const FLinearColor ThinLine = PersonalUIPaint::ThinLine(), Gold500 = Hex(0xB48943);
	const float One = FMath::Max(1.f, FMath::RoundToFloat(K));
	Fill(OutDrawElements, Max + 1, AllottedGeometry, X - One, 0.f, One, float(Size.Y), ThinLine);
	const float Wide = 2.4f * K;
	for (const bool bEnd : {false, true})
	{
		auto Band = [&](float From, float To, FLinearColor Color)
		{
			// From and To in pixels away from the arrow block; a part pixel at the far end as coverage.
			for (float P = From; P < To; P += 1.f)
			{
				const float Cover = FMath::Min(1.f, To - P);
				const float Y = bEnd ? float(Size.Y - BarPx) - P - 1.f : float(BarPx) + P;
				Fill(OutDrawElements, Max + 1, AllottedGeometry, X, Y, float(BarPx), 1.f, Color.CopyWithNewOpacity(Cover));
			}
		};
		Band(One, Wide, Gold500);
		Band(0.f, One, ThinLine);
	}
	return Max + 1;
}

// ---------------------------------------------------------------------------------------------------------------------------
// List rows

void SPersonalUIListRow::Construct(const FArguments& InArgs)
{
	bSelectedAttribute = InArgs._bSelected;
	bAvailableAttribute = InArgs._bAvailable;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	const int32 Step = PersonalUIScale::Step();
	const int32 H = PersonalUIScale::Px(ESize::ListRowHeight);
	const int32 Pad = PersonalUIScale::Px(ESize::Space3);
	const int32 Lead = InArgs._LeadCss > 0 ? PersonalUISizes::CssPx(float(InArgs._LeadCss), Step) : 0;
	// The capitals centered on the row (its gold line is part of its ground, as in the palette); held moves them down 1 css px.
	const PersonalUIFonts::FSpec Spec = PersonalUIFonts::Body();
	const PersonalUIFrame::FSpan Row = InsidePx(Step);
	const int32 Top = PersonalUITextCenter::TextTopPx(Row.Top, Row.Height(), PersonalUIFonts::Font(Spec), Step);
	const float Shift = Units(PersonalUISizes::CssPx(1.f, Step));
	auto Lowered = [this, Shift] { return FSlateRenderTransform(FVector2f(0.f, IsTextLowered() ? Shift : 0.f)); };
	TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f)
		[
			SAssignNew(TextBox, STextBlock)
			.Text(InArgs._Text)
			.Font(PersonalUIFonts::Font(Spec))
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor::Black)
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.ColorAndOpacity_Lambda([this] { return FSlateColor(!IsAvailable() ? PersonalUIText::InkDisabled() : IsSelected() || GetLook() != EPersonalUIPressLook::Ready ? PersonalUIText::Gold100() : PersonalUIText::Ink()); })
			.RenderTransform_Lambda(Lowered)
		];
	if (!InArgs._EndText.IsEmpty())
	{
		Line->AddSlot().AutoWidth().Padding(Units(Pad), 0.f, 0.f, 0.f)
		[
			SAssignNew(EndBox, STextBlock)
			.Text(InArgs._EndTextLive.IsSet() ? InArgs._EndTextLive : TAttribute<FText>(InArgs._EndText))
			.Font(PersonalUIFonts::Font(Spec))
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor::Black)
			.ColorAndOpacity(FSlateColor(InArgs._EndInk.Get(PersonalUIText::InkMuted())))
			.RenderTransform_Lambda(Lowered)
		];
	}
	// Stage E2: an icon before the text (.ac-row's flex: the icon, space-3, the text), centered on the row's content box (below its
	// 1.75 css px top padding), lowered with the text when held.
	const int32 IconPx = InArgs._IconCss > 0 ? PersonalUISizes::CssPx(float(InArgs._IconCss), Step) : 0;
	const int32 TextLeft = Lead + (IconPx > 0 ? Pad + IconPx + Pad : Pad);
	TSharedRef<SBox> Box = SNew(SBox)
		.HeightOverride(Units(H))
		.VAlign(VAlign_Top)
		.Padding(Units(TextLeft), Units(Top), Units(Pad), 0.f)
		[
			Line
		];
	if (InArgs._WidthCss > 0)
	{
		Box->SetWidthOverride(Units(PersonalUISizes::CssPx(float(InArgs._WidthCss), Step)));
	}
	if (IconPx > 0)
	{
		const float RowCss = float(H) * 100.f / float(Step);
		const int32 IconTop = PersonalUISizes::CssPx(1.75f + (RowCss - 1.75f) / 2.f - float(InArgs._IconCss) / 2.f, Step);
		const TAttribute<const FSlateBrush*> IconBrush = InArgs._Icon;
		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot()[Box]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Units(Lead + Pad), Units(IconTop), 0.f, 0.f)
			[
				SAssignNew(IconBox, SBox).WidthOverride(Units(IconPx)).HeightOverride(Units(IconPx)).Visibility(EVisibility::HitTestInvisible)
				.RenderTransform_Lambda(Lowered)
				[
					SNew(SImage).Image_Lambda([IconBrush] { return IconBrush.Get(nullptr); })
					.ColorAndOpacity_Lambda([this] { return FSlateColor(FLinearColor(1.f, 1.f, 1.f, IsAvailable() ? 1.f : .4f)); })
					.Visibility_Lambda([IconBrush] { return IconBrush.Get(nullptr) ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
				]
			]
		];
		return;
	}
	ChildSlot[Box];
}

PersonalUIFrame::FSpan SPersonalUIListRow::InsidePx(int32 Step)
{
	return PersonalUIFrame::DrawnExtent(PieceName(false, EPersonalUIPressLook::Ready), Step, PersonalUISizes::Px(PersonalUISizes::ESize::ListRowHeight, Step));
}

FName SPersonalUIListRow::PieceName(bool bSelected, EPersonalUIPressLook Look)
{
	return Look == EPersonalUIPressLook::Held ? TEXT("row_held") : bSelected ? TEXT("row_selected") : Look == EPersonalUIPressLook::Hover ? TEXT("row_hover") : TEXT("row_ready");
}

FName SPersonalUIListRow::GetPieceName() const
{
	return PieceName(IsSelected(), GetLook());
}

int32 SPersonalUIListRow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), 0, 0, Size.X, Size.Y);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

void SPersonalUIList::Construct(const FArguments& InArgs)
{
	Selected = InArgs._Selected;
	OnSelectionChanged = InArgs._OnSelectionChanged;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	for (int32 I = 0; I < InArgs._Items.Num(); ++I)
	{
		TSharedPtr<SPersonalUIListRow> Row;
		Box->AddSlot().AutoHeight()
		[
			SAssignNew(Row, SPersonalUIListRow)
			.Text(FText::FromString(InArgs._Items[I].Text))
			.EndText(FText::FromString(InArgs._Items[I].End))
			.bSelected_Lambda([this, I] { return Selected == I; })
			.ForceLook(InArgs._ForceLook)
			.OnClicked(FSimpleDelegate::CreateLambda([this, I]
			{
				if (Selected != I)
				{
					Selected = I;
					OnSelectionChanged.ExecuteIfBound(I);
				}
			}))
		];
		Rows.Add(Row);
	}
	ChildSlot[Box];
}
