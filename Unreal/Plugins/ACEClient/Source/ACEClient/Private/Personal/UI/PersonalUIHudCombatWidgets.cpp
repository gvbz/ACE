// New interface, stage F run 2 (2026-11-29): the widgets of the combat bar and the jump meter (the texture README's "Combat bar" and
// "Jump meter", hud_rects.json). Numbers in comments are css px at 100%.
#include "Personal/UI/PersonalUIHudCombat.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Framework/Application/SlateApplication.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIHudCombatWidgetsData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	float Units(int32 Px)
	{
		return PersonalUIScale::Units(Px);
	}

	/** A css box in pixels at a step (each edge rounded, so pieces that touch in css touch in pixels). */
	FIntRect BoxPx(const PersonalUIHudCombat::FCssBox& B, int32 Step)
	{
		return FIntRect(Css(B.X, Step), Css(B.Y, Step), Css(B.Right(), Step), Css(B.Bottom(), Step));
	}

	/** A part of a picture (pixels across, its whole height) drawn 1:1 at X, Y. */
	void PaintPart(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 SrcX, int32 W)
	{
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		const FSlateBrush* Brush = Style.GetBrush(Piece);
		const FIntPoint Size = Style.SizePx(Piece);
		if (W <= 0 || !Brush || Size.X <= 0 || Style.IsFallback(Piece))
		{
			return;
		}
		FSlateBrush Part = *Brush;
		Part.DrawAs = ESlateBrushDrawType::Image;
		Part.Tiling = ESlateBrushTileType::NoTile;
		Part.Margin = FMargin(0.f);
		Part.SetUVRegion(FBox2f(FVector2f(float(SrcX) / float(Size.X), 0.f), FVector2f(float(SrcX + W) / float(Size.X), 1.f)));
		FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), float(W), float(Size.Y)), &Part);
	}

	/**
	 * A bar picture over a bar BarW pixels wide (its pad outside the bar): its left part and its right edge, each only as far as
	 * ClipPx (pixels from the bar's left; the bar's whole width and pad when unset).
	 */
	void PaintBar(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 BarW, TOptional<int32> ClipPx)
	{
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		const FIntPoint Size = Style.SizePx(Piece);
		const int32 Pad = Style.PadPx(Piece);
		// The README: the picture's left W px, then its right 4 px edge (its pad, the frame's end) after it.
		const int32 End = 0;
		if (Size.X <= 0 || Style.IsFallback(Piece))
		{
			PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, ClipPx.IsSet() ? FMath::Clamp(ClipPx.GetValue(), 0, BarW) : BarW, PersonalUIPaint::SizePx(G).Y,
				FLinearColor(0.3f, 0.05f, 0.05f, 1.f));
			return;
		}
		const PersonalUIHudCombat::FBarSpans S = PersonalUIHudCombat::BarSpans(BarW, Size.X, Pad, End);
		// The left part on screen is the picture's own columns 1:1 at every width (2026-11-29: the power bar pictures are 1150 css px
		// inside, as long as the jump meter's bar at its widest, so the Advanced power bar is no longer drawn wider past 1064).
		// Drawn from the pad's left (the picture's own left), so ClipPx is counted from there plus the pad.
		const int32 Clip = ClipPx.IsSet() ? ClipPx.GetValue() + Pad : S.LeftW + S.EndW;
		const int32 LeftShown = FMath::Clamp(Clip, 0, S.LeftW);
		const int32 EndShown = FMath::Clamp(Clip - S.LeftW, 0, S.EndW);
		PaintPart(Out, Layer, G, Piece, -Pad, -Pad, S.LeftSrc, LeftShown);
		PaintPart(Out, Layer, G, Piece, -Pad + S.LeftW, -Pad, S.EndSrc, EndShown);
	}

	/** The ground at an alpha with the thin line and the dark edge outside the window (the status bar's look). */
	void PaintGround(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float Alpha)
	{
		const int32 Step = PersonalUIScale::Step();
		const FIntPoint Size = PersonalUIPaint::SizePx(G);
		const int32 L = FMath::Max(1, Css(1.f, Step));
		// Plan 48: the shared thin border with rounded corners.
		PersonalUIThinBorder::Paint(Out, Layer, G, FIntRect(-2 * L, -2 * L, Size.X + 2 * L, Size.Y + 2 * L), L, true);
		PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, Size.Y, FLinearColor(0.f, 0.f, 0.f, Alpha));
	}

	/**
	 * Where a plain text's pen goes so its ink starts at InkLeft (pixels): the text layout draws a plain text a pixel right of its
	 * glyphs (measured in run 1, ACE.Personal.UI.Keybinds.Cells).
	 */
	int32 PenForInkLeft(const FString& Text, const FSlateFontInfo& Font, int32 InkLeft, int32 Step)
	{
		return InkLeft - PersonalUIText::DrawnInk(Text, Font, Step).Left - 1;
	}

	/**
	 * The pen that centers a plain text's ink across a box BoxW pixels wide. 2026-11-29, at 15 px: the words' ink was drawn a pixel left
	 * of the middle with PenForInkLeft's pixel taken off too (measured in ACE.Personal.UI.Hud.CombatPictures), so it is not taken off here.
	 */
	int32 PenForInkCenter(const FString& Text, const FSlateFontInfo& Font, int32 BoxW, int32 Step)
	{
		const PersonalUIText::FInk Ink = PersonalUIText::DrawnInk(Text, Font, Step);
		return FMath::RoundToInt(float(BoxW) / 2.f - float(Ink.Left + Ink.Right) / 2.f);
	}

	/** One line in a box BoxH pixels high, its capitals centered on the box, its pen at PenX (a box the text does not clip). */
	TSharedRef<SBox> Line(const FString& Text, const FSlateFontInfo& Font, int32 PenX, int32 BoxH, int32 Step)
	{
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Units(PenX), Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(Text)).Font(Font).ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))
			];
	}

	/** The height buttons' words: the regular text (400 15px/21px). */
	FSlateFontInfo HeightFont()
	{
		PersonalUIFonts::FSpec S;
		S.bBold = false;
		S.Css = float(PersonalUISizes::TextCss);
		S.LineCss = float(PersonalUISizes::TextLineCss);
		return PersonalUIFonts::Font(S);
	}

	template <typename T>
	TSharedPtr<T> FindType(const TSharedPtr<SWidget>& Root, const FName Type)
	{
		if (!Root)
		{
			return nullptr;
		}
		if (Root->GetType() == Type)
		{
			return StaticCastSharedPtr<T>(Root);
		}
		FChildren* Children = Root->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (TSharedPtr<T> Found = FindType<T>(Children->GetChildAt(I), Type))
			{
				return Found;
			}
		}
		return nullptr;
	}

	/** The bar's layout in its own css px (the bar's left at 0), from its width in pixels and the mode's right word. */
	PersonalUIHudCombat::FLayout BarLayout(int32 BarWPx, int32 Step, int32 Mode)
	{
		using namespace PersonalUIHudCombat;
		const float BarWCss = float(BarWPx) * 100.f / float(FMath::Max(1, Step));
		// The window's width that gives this bar (the bar is the window less 122.34).
		FLayout L = Layout(BarWCss + 122.34f, RightWordCss(Mode));
		const float X0 = L.Bar.X, Y0 = L.Bar.Y;
		for (FCssBox* B : {&L.Bar, &L.LeftWord, &L.RightWord, &L.Slider})
		{
			B->X -= X0;
			B->Y -= Y0;
		}
		// The bar's own width (the window's width is clamped; the jump meter's bar is wider than a combat bar's).
		L.Bar.W = BarWCss;
		L.RightWord.X = L.Bar.W - PersonalUIHudCombat::MarkCss - L.RightWord.W;
		// 2026-11-30: the slider is the whole bar.
		L.Slider.X = 0.f;
		L.Slider.W = L.Bar.W;
		return L;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The power bar (and the jump bar)

namespace
{
	/**
	 * After-merge build 3: lays its content out from its left edge plus a pen worked out from its own width in this frame, in the arrange
	 * (a padding attribute is read in the prepass, before this frame's size is known). The power bar's right word is placed so: before,
	 * its pen came from the bar's cached width of the frame before, so the word shook while the left edge was dragged.
	 */
	class SPowerBarWordPlace : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPowerBarWordPlace)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			/** The pen in pixels from the width in pixels. */
			SLATE_ARGUMENT(TFunction<int32(int32)>, PenFor)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			PenFor = InArgs._PenFor;
			ChildSlot[InArgs._Content.Widget];
		}

		virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override
		{
			const TSharedRef<SWidget>& Child = ChildSlot.GetWidget();
			const EVisibility Shown = Child->GetVisibility();
			if (!ArrangedChildren.Accepts(Shown))
			{
				return;
			}
			const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
			const int32 Pen = PenFor ? PenFor(Size.X) : 0;
			ArrangedChildren.AddWidget(Shown, AllottedGeometry.MakeChild(Child, FVector2f(PersonalUIScale::Units(Pen), 0.f),
				FVector2f(PersonalUIScale::Units(FMath::Max(0, Size.X - Pen)), PersonalUIScale::Units(Size.Y))));
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	private:
		TFunction<int32(int32)> PenFor;
	};
}

void SPersonalUICombatPowerBar::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIHudCombatWidgetsData;
	Kind = InArgs._Kind;
	SetVisibility(Kind == EKind::Combat ? EVisibility::Visible : EVisibility::HitTestInvisible);
	const int32 Step = PersonalUIScale::Step();
	const FSlateFontInfo Font = PersonalUIHudCombat::WordFont();
	const int32 H = Css(18.f, Step);
	TSharedRef<SOverlay> Overlay = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible);
	if (Kind == EKind::Combat)
	{
		// "Speed" at the left end, 8 in from where the mark ends at 0 (2026-11-30: a mark's width further right, clear of the mark).
		LeftBox = Line(TEXT("Speed"), Font, PenForInkLeft(TEXT("Speed"), Font, Css(8.f + PersonalUIHudCombat::MarkCss, Step), Step), H, Step);
		Overlay->AddSlot()[LeftBox.ToSharedRef()];
	}
	// The right word, 8 in from the right end: its pen from the bar's width as laid out (the bar is as wide as the window lets it).
	TWeakPtr<SPersonalUICombatPowerBar> Weak = SharedThis(this);
	struct FRight
	{
		FString Text;
		FText Shown;
		int32 W = -1;
		int32 Step = 0;
		int32 Pen = 0;
	};
	const TSharedRef<FRight> Cache = MakeShared<FRight>();
	// After-merge build 3: the pen from the bar's width in this frame (SPowerBarWordPlace), not its cached geometry of the frame before.
	auto Update = [Weak, Cache, Font](int32 W)
	{
		const TSharedPtr<SPersonalUICombatPowerBar> Self = Weak.Pin();
		const FString Text = Self ? Self->GetRightText() : FString();
		const int32 S = PersonalUIScale::Step();
		if (Text != Cache->Text || W != Cache->W || S != Cache->Step)
		{
			Cache->Text = Text;
			Cache->Shown = FText::FromString(Text);
			Cache->W = W;
			Cache->Step = S;
			// The text's advance ends 8 css px in from the bar's right end (the reference's box is right aligned with a padding of 8).
			// 2026-11-30: the combat bar's word a mark's width further left, clear of the mark at 100.
			const PersonalUIText::FInk Ink = PersonalUIText::DrawnInk(Text, Font, S);
			const float In = Self && Self->Kind == EKind::Combat ? 8.f + PersonalUIHudCombat::MarkCss : 8.f;
			Cache->Pen = W - PersonalUISizes::CssPx(In, S) - Ink.Advance;
		}
	};
	const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(H), Font, Step);
	RightBox = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
		[
			SNew(STextBlock).Text(TAttribute<FText>::CreateLambda([Update, Cache] { Update(Cache->W < 0 ? 0 : Cache->W); return Cache->Shown; })).Font(Font).ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))
		];
	Overlay->AddSlot()[SNew(SPowerBarWordPlace).PenFor([Update, Cache](int32 W) { Update(W); return Cache->Pen; })[RightBox.ToSharedRef()]];
	ChildSlot[Overlay];
}

FString SPersonalUICombatPowerBar::GetRightText() const
{
	const PersonalUIHudCombat::FCombatState S = PersonalUIHudCombat::State();
	if (Kind == EKind::Jump || (Kind == EKind::Advanced && S.Jump > .01f))
	{
		return TEXT("Height");
	}
	return PersonalUIHudCombat::EndWord(S.Mode);
}

FName SPersonalUICombatPowerBar::FullPiece() const
{
	return Kind == EKind::Jump ? FName(TEXT("jump_bar_full")) : FName(TEXT("power_bar_full"));
}

FName SPersonalUICombatPowerBar::EmptyPiece() const
{
	return Kind == EKind::Jump ? FName(TEXT("jump_bar_empty")) : FName(TEXT("power_bar_empty"));
}

float SPersonalUICombatPowerBar::ValueNow() const
{
	const PersonalUIHudCombat::FCombatState S = PersonalUIHudCombat::State();
	return Kind == EKind::Combat ? PersonalUIHudCombat::BarValue(S) : PersonalUIHudCombat::JumpMeterFill(S);
}

void SPersonalUICombatPowerBar::SliderPx(int32& OutLeft, int32& OutWidth, int32& OutMark) const
{
	using namespace PersonalUIHudCombatWidgetsData;
	const int32 Step = PersonalUIScale::Step();
	const PersonalUIHudCombat::FLayout L = BarLayout(PersonalUIPaint::SizePx(GetCachedGeometry()).X, Step, PersonalUIHudCombat::State().Mode);
	OutLeft = Css(L.Slider.X, Step);
	OutWidth = Css(L.Slider.Right(), Step) - OutLeft;
	OutMark = Css(PersonalUIHudCombat::MarkCss, Step);
}

FIntRect SPersonalUICombatPowerBar::MarkRectPx() const
{
	int32 Left = 0, Width = 0, Mark = 0;
	SliderPx(Left, Width, Mark);
	const int32 X = Left + FMath::RoundToInt(FMath::Clamp(PersonalUIHudCombat::State().Mark, 0.f, 1.f) * float(FMath::Max(0, Width - Mark)));
	return FIntRect(X, 0, X + Mark, PersonalUIPaint::SizePx(GetCachedGeometry()).Y);
}

int32 SPersonalUICombatPowerBar::BrightPx() const
{
	const int32 W = PersonalUIPaint::SizePx(GetCachedGeometry()).X;
	if (Kind != EKind::Combat)
	{
		// The jump bar (and the Advanced power bar) filled from its left end at the charge.
		return FMath::RoundToInt(ValueNow() * float(W));
	}
	// The bright part ends at the value's share of the bar (the mark's own value at rest, the charge while it is drawn): at the bar's
	// left end at 0 and at its right end at 1 (2026-11-30; before: at the mark's middle, between the two words), always under the mark.
	int32 Left = 0, Width = 0, Mark = 0;
	SliderPx(Left, Width, Mark);
	return Left + FMath::RoundToInt(ValueNow() * float(FMath::Max(0, Width)));
}

float SPersonalUICombatPowerBar::ValueAtPx(float LocalX) const
{
	int32 Left = 0, Width = 0, Mark = 0;
	SliderPx(Left, Width, Mark);
	return FMath::Clamp((LocalX - float(Left) - GrabPx) / float(FMath::Max(1, Width - Mark)), 0.f, 1.f);
}

FReply SPersonalUICombatPowerBar::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Kind != EKind::Combat || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	// Quick-show held: the bar moves from anywhere (the windows' rule).
	if (PersonalUIWindows::Desk().Options.bQuickShow)
	{
		return FReply::Unhandled();
	}
	// Retail's slider: a press on the mark keeps where it was taken; elsewhere the mark's middle goes to the pointer.
	const float X = float(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()).X * MyGeometry.Scale);
	const FIntRect M = MarkRectPx();
	GrabPx = X >= float(M.Min.X) && X < float(M.Max.X) ? X - float(M.Min.X) : float(M.Width()) / 2.f;
	bDragging = true;
	PersonalUIHudCombat::SetMark(ValueAtPx(X), TEXT("press"));
	PersonalUIHud::Log(FString::Printf(TEXT("combat mark pressed: %.3f"), PersonalUIHudCombat::State().Mark));
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPersonalUICombatPowerBar::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDragging)
	{
		return FReply::Unhandled();
	}
	PersonalUIHudCombat::SetMark(ValueAtPx(float(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()).X * MyGeometry.Scale)), TEXT("drag"));
	return FReply::Handled();
}

FReply SPersonalUICombatPowerBar::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bDragging || MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	bDragging = false;
	PersonalUIHudCombat::SetMark(ValueAtPx(float(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()).X * MyGeometry.Scale)), TEXT("release"));
	PersonalUIHud::Log(FString::Printf(TEXT("combat mark set (drag): %.3f"), PersonalUIHudCombat::State().Mark));
	return FReply::Handled().ReleaseMouseCapture();
}

void SPersonalUICombatPowerBar::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bDragging = false;
}

int32 SPersonalUICombatPowerBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIHudCombatWidgetsData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// The empty picture, then the full one up to the bright part's end, then the mark.
	PaintBar(OutDrawElements, LayerId, AllottedGeometry, EmptyPiece(), Size.X, TOptional<int32>());
	PaintBar(OutDrawElements, LayerId + 1, AllottedGeometry, FullPiece(), Size.X, BrightPx());
	if (Kind == EKind::Combat)
	{
		const FIntRect M = MarkRectPx();
		PersonalUIControlsData::PaintImage(OutDrawElements, LayerId + 2, AllottedGeometry, TEXT("power_marker"), M.Min.X, M.Min.Y, M.Width(), M.Height());
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 3, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The height buttons

void SPersonalUIHeightButton::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIHudCombatWidgetsData;
	Height = InArgs._Height;
	ForceLook = InArgs._ForceLook;
	SetVisibility(EVisibility::Visible);
	const int32 Step = PersonalUIScale::Step();
	const FSlateFontInfo Font = HeightFont();
	const FString Word = PersonalUIHudCombat::HeightLabel(Height);
	// The word centered by its ink on the button's box (96 by 26: the column's width less 1 at each side).
	TextBox = Line(Word, Font, PenForInkCenter(Word, Font, Css(96.f, Step), Step), Css(26.f, Step), Step);
	ChildSlot[TextBox.ToSharedRef()];
}

FName SPersonalUIHeightButton::GetPiece() const
{
	const bool bCurrent = PersonalUIHudCombat::State().Height == Height;
	switch (GetLook())
	{
	case EPersonalUIPressLook::Held: return TEXT("height_btn_held");
	case EPersonalUIPressLook::Hover: return bCurrent ? TEXT("height_btn_current_hover") : TEXT("height_btn_hover");
	default: return bCurrent ? TEXT("height_btn_current") : TEXT("height_btn_ready");
	}
}

FReply SPersonalUIHeightButton::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (PersonalUIWindows::Desk().Options.bQuickShow)
	{
		return FReply::Unhandled();
	}
	const FReply Reply = SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && GetPress().IsHeld() && !bAttacking)
	{
		// Retail's press on its button: the attack at this height charges while the button is held.
		bAttacking = true;
		PersonalUIHudCombat::PressHeight(Height, TEXT("click"));
	}
	return Reply;
}

FReply SPersonalUIHeightButton::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUIHeightButton::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FReply Reply = SPersonalUIPressable::OnMouseButtonUp(MyGeometry, MouseEvent);
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && bAttacking)
	{
		// Retail releases wherever the pointer is (TryReleaseCombatButton on any left release).
		bAttacking = false;
		PersonalUIHudCombat::ReleaseHeight(TEXT("click"));
	}
	return Reply;
}

void SPersonalUIHeightButton::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	SPersonalUIPressable::OnMouseCaptureLost(CaptureLostEvent);
	if (bAttacking)
	{
		bAttacking = false;
		PersonalUIHudCombat::ReleaseHeight(TEXT("capture lost"));
	}
}

int32 SPersonalUIHeightButton::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIHudCombatWidgetsData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// The picture (96 by 26 inside its pad) over the button's box, its ends kept and its middle stretched (the reference's box is 96).
	PersonalUIControlsData::PaintImageStretched(OutDrawElements, LayerId, AllottedGeometry, GetPiece(), 0, 0, Size.X, Size.Y, Css(8.f, PersonalUIScale::Step()));
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The toggles

void SPersonalUICombatToggle::Construct(const FArguments& InArgs)
{
	Index = FMath::Clamp(InArgs._Index, 0, 2);
	ForceLook = InArgs._ForceLook;
	const int32 Which = Index;
	OnAct = FSimpleDelegate::CreateLambda([Which] { PersonalUIHudCombat::ClickToggle(Which, TEXT("click")); });
	SetVisibility(EVisibility::Visible);
}

FName SPersonalUICombatToggle::GetGemPiece() const
{
	const bool bOn = PersonalUIHudCombat::IsToggleOn(PersonalUIHudCombat::State(), Index);
	switch (GetLook())
	{
	case EPersonalUIPressLook::Held: return bOn ? TEXT("gem_sm_on_held") : TEXT("gem_sm_held");
	case EPersonalUIPressLook::Hover: return bOn ? TEXT("gem_sm_on_hover") : TEXT("gem_sm_off_hover");
	default: return bOn ? TEXT("gem_sm_on") : TEXT("gem_sm_off");
	}
}

FName SPersonalUICombatToggle::GetSymbolPiece() const
{
	static const TCHAR* Names[3] = {TEXT("autorepeat"), TEXT("autotarget"), TEXT("viewcombat")};
	const bool bOn = PersonalUIHudCombat::IsToggleOn(PersonalUIHudCombat::State(), Index);
	return FName(FString::Printf(TEXT("sym_%s_sm_%s"), Names[Index], bOn ? TEXT("on") : TEXT("off")));
}

FReply SPersonalUICombatToggle::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (PersonalUIWindows::Desk().Options.bQuickShow)
	{
		return FReply::Unhandled();
	}
	return SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
}

int32 SPersonalUICombatToggle::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId, AllottedGeometry, GetGemPiece(), 0, 0, Size.X, Size.Y);
	// The symbol centered on the gem (its baked pad around it).
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const FName Symbol = GetSymbolPiece();
	const FIntPoint SymbolSize = Style.SizePx(Symbol) - FIntPoint(2 * Style.PadPx(Symbol), 2 * Style.PadPx(Symbol));
	const FIntPoint At((Size.X - SymbolSize.X) / 2, (Size.Y - SymbolSize.Y) / 2);
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId + 1, AllottedGeometry, Symbol, At.X, At.Y, SymbolSize.X, SymbolSize.Y);
	return LayerId + 2;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The combat bar

void SPersonalUICombatBar::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIHudCombat;
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	SAssignNew(PowerBar, SPersonalUICombatPowerBar).Kind(SPersonalUICombatPowerBar::EKind::Combat);
	Canvas->Add(PowerBar.ToSharedRef(), FIntRect());
	for (int32 I = 0; I < 3; ++I)
	{
		TSharedRef<SPersonalUICombatToggle> T = SNew(SPersonalUICombatToggle).Index(I).ForceLook(InArgs._ForceLook);
		Toggles.Add(T);
		Canvas->Add(T, FIntRect());
	}
	for (const uint32 H : {High, Medium, Low})
	{
		TSharedRef<SPersonalUIHeightButton> B = SNew(SPersonalUIHeightButton).Height(H).ForceLook(InArgs._ForceLook);
		Heights.Add(B);
		Canvas->Add(B, FIntRect());
	}
	const int32 Step = PersonalUIScale::Step();
	Arrange(FIntPoint(PersonalUISizes::CssPx(WidthCss(), Step), PersonalUISizes::CssPx(HeightCss, Step)));
	ChildSlot
	[
		PersonalUIHit::Blocker(SAssignNew(Anchor, SPersonalUIPopupAnchor)[Canvas.ToSharedRef()])
	];
}

void SPersonalUICombatBar::Arrange(FIntPoint SizePx)
{
	using namespace PersonalUIHudCombatWidgetsData;
	const int32 Step = PersonalUIScale::Step();
	const int32 Mode = PersonalUIHudCombat::State().Mode;
	const FString Word = PersonalUIHudCombat::EndWord(Mode);
	if (SizePx == ArrangedSize && Step == ArrangedStep && Word == ArrangedWord)
	{
		return;
	}
	ArrangedSize = SizePx;
	ArrangedStep = Step;
	ArrangedWord = Word;
	const PersonalUIHudCombat::FLayout L = PersonalUIHudCombat::Layout(float(SizePx.X) * 100.f / float(Step), PersonalUIHudCombat::RightWordCss(Mode));
	Canvas->SetSizePx(SizePx);
	// The bar never wider than 1044 css px at the step (rounding could add a pixel at the widest). 2026-11-29: the pictures are 1150
	// inside now (for the jump meter's Advanced power bar); the combat bar's power bar still stops at 1044.
	FIntRect BarRect = BoxPx(L.Bar, Step);
	BarRect.Max.X = FMath::Min(BarRect.Max.X, BarRect.Min.X + Css(PersonalUIHudCombat::MaxBarCss, Step));
	Canvas->SetRect(PowerBar.ToSharedRef(), BarRect);
	for (int32 I = 0; I < 3; ++I)
	{
		Canvas->SetRect(Toggles[I].ToSharedRef(), BoxPx(L.Gems[I], Step));
		// The buttons' right end 1 css px in from the window's right end (the window's width in pixels, not rounded again).
		FIntRect R = BoxPx(L.Heights[I], Step);
		R.Max.X = SizePx.X - Css(1.f, Step);
		Canvas->SetRect(Heights[I].ToSharedRef(), R);
	}
}

TSharedPtr<SPersonalUIHeightButton> SPersonalUICombatBar::GetHeightButton(uint32 Height) const
{
	for (const TSharedPtr<SPersonalUIHeightButton>& B : Heights)
	{
		if (B && B->GetHeight() == Height)
		{
			return B;
		}
	}
	return nullptr;
}

TSharedPtr<SPersonalUICombatBar> SPersonalUICombatBar::FindIn(const TSharedPtr<SWidget>& Content)
{
	return PersonalUIHudCombatWidgetsData::FindType<SPersonalUICombatBar>(Content, TEXT("SPersonalUICombatBar"));
}

void SPersonalUICombatBar::ShowTipFor(int32 Toggle, FVector2D Pointer)
{
	if (!Anchor)
	{
		return;
	}
	const FString Text = PersonalUIHudCombat::ToggleLabel(Toggle);
	Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Text)), Pointer + PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()), false, false);
	OpenTip = Text;
}

void SPersonalUICombatBar::CloseTip()
{
	if (Anchor && Anchor->IsOpen())
	{
		Anchor->Close();
	}
	OpenTip.Reset();
}

void SPersonalUICombatBar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The width dragged (or the step, or the right word, changed): the pieces laid out again.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	if (Size.X > 0)
	{
		Arrange(Size);
	}
	// A toggle's tooltip after half a second over it (not while it is held), as the status bar's buttons.
	int32 Hover = INDEX_NONE;
	for (int32 I = 0; I < Toggles.Num(); ++I)
	{
		if (Toggles[I] && Toggles[I]->IsHovered())
		{
			Hover = I;
		}
	}
	if (Hover != HoverIndex)
	{
		HoverIndex = Hover;
		HoverSince = Hover == INDEX_NONE ? -1.0 : InCurrentTime;
		CloseTip();
	}
	const bool bHeld = HoverIndex != INDEX_NONE && Toggles[HoverIndex]->GetLook() == EPersonalUIPressLook::Held;
	if (bHeld && !OpenTip.IsEmpty())
	{
		CloseTip();
		HoverSince = -2.0;
	}
	if (HoverIndex != INDEX_NONE && HoverSince >= 0.0 && !bHeld && InCurrentTime - HoverSince > 0.5 && OpenTip.IsEmpty())
	{
		ShowTipFor(HoverIndex, FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCursorPos() : FVector2D::ZeroVector);
		HoverSince = -2.0;
	}
}

int32 SPersonalUICombatBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// The black ground at 60% with the thin line and the dark edge outside it.
	PersonalUIHudCombatWidgetsData::PaintGround(OutDrawElements, LayerId, AllottedGeometry, 0.6f);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The jump meter

void SPersonalUIJumpMeter::Construct(const FArguments& InArgs)
{
	Build();
}

void SPersonalUIJumpMeter::Build()
{
	using namespace PersonalUIHudCombatWidgetsData;
	const PersonalUIHudCombat::FCombatState S = PersonalUIHudCombat::State();
	BuiltKind = S.Jump > .01f || !PersonalUIHudCombat::ShowsAdvancedPower(S) ? SPersonalUICombatPowerBar::EKind::Jump : SPersonalUICombatPowerBar::EKind::Advanced;
	BuiltStep = PersonalUIScale::Step();
	// The bar 10 in from both ends and 7 down, 18 high (540 at the narrowest, 1150 at the widest).
	SAssignNew(Bar, SPersonalUICombatPowerBar).Kind(BuiltKind);
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->Add(Bar.ToSharedRef(), FIntRect());
	ArrangedSize = FIntPoint::ZeroValue;
	Arrange(FIntPoint(Css(PersonalUIHudCombat::JumpWidthNowCss(), BuiltStep), Css(PersonalUIHudCombat::JumpHeightCss, BuiltStep)));
	ChildSlot[PersonalUIHit::Blocker(Canvas.ToSharedRef())];
}

void SPersonalUIJumpMeter::Arrange(FIntPoint SizePx)
{
	using namespace PersonalUIHudCombatWidgetsData;
	if (SizePx == ArrangedSize || !Canvas || !Bar)
	{
		return;
	}
	ArrangedSize = SizePx;
	const int32 In = Css(PersonalUIHudCombat::JumpBarInCss, BuiltStep);
	Canvas->SetSizePx(SizePx);
	FIntRect BarRect(In, Css(7.f, BuiltStep), SizePx.X - In, Css(25.f, BuiltStep));
	{
		// The bar never wider than its pictures' inside at the step (rounding can add a pixel at the widest, as on the combat bar): the
		// jump bar's, or (2026-11-29) the Advanced power bar's, now as long (1150 css px).
		const TCHAR* Piece = BuiltKind == SPersonalUICombatPowerBar::EKind::Jump ? TEXT("jump_bar_empty") : TEXT("power_bar_empty");
		const FIntPoint Tex = FPersonalUIStyle::Get().SizePx(Piece);
		if (Tex.X > 0)
		{
			BarRect.Max.X = FMath::Min(BarRect.Max.X, BarRect.Min.X + Tex.X - 2 * FPersonalUIStyle::Get().PadPx(Piece));
		}
	}
	Canvas->SetRect(Bar.ToSharedRef(), BarRect);
}

TSharedPtr<SPersonalUIJumpMeter> SPersonalUIJumpMeter::FindIn(const TSharedPtr<SWidget>& Content)
{
	return PersonalUIHudCombatWidgetsData::FindType<SPersonalUIJumpMeter>(Content, TEXT("SPersonalUIJumpMeter"));
}

void SPersonalUIJumpMeter::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The jump bar while jump is held, the power bar's pictures for the Advanced power bar.
	const PersonalUIHudCombat::FCombatState S = PersonalUIHudCombat::State();
	const SPersonalUICombatPowerBar::EKind Want = S.Jump > .01f || !PersonalUIHudCombat::ShowsAdvancedPower(S) ? SPersonalUICombatPowerBar::EKind::Jump
		: SPersonalUICombatPowerBar::EKind::Advanced;
	if (Want != BuiltKind || PersonalUIScale::Step() != BuiltStep)
	{
		Build();
	}
	// The width dragged: the bar laid out again.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	if (Size.X > 0)
	{
		Arrange(Size);
	}
}

int32 SPersonalUIJumpMeter::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	PersonalUIHudCombatWidgetsData::PaintGround(OutDrawElements, LayerId, AllottedGeometry, 0.6f);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}
