// New interface, stage F (2026-11-29): the widgets of the pieces during play (the texture README's section "Stage F",
// hud_rects.json). Numbers in comments are css px at 100%.
#include "Personal/UI/PersonalUIHudWidgets.h"
#include "Personal/UI/PersonalUIDesktopSpace.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIHudWidgetsData
{
	/**
	 * Long check fixes (item 22): the Effects window at its normal height (576 css px inside). Its line above the description
	 * is as far from the bottom frame as the examine window's line above the inscription area (124 css px; was 108, at 468); the list
	 * ends 10 above the line, the description starts 10 under it; the window's size is unchanged.
	 */
	constexpr float EffectsInsideHeightCss = 576.f;
	constexpr float EffectsLineTopCss = EffectsInsideHeightCss - PersonalUIExamine::InscriptionLineFromBottomCss;
	constexpr float EffectsListBottomCss = EffectsLineTopCss - 10.f;
	constexpr float EffectsDescriptionTopCss = EffectsLineTopCss + 2.f + 10.f;
	static_assert(EffectsLineTopCss == 452.f, "the line 16 css px higher than before (468)");
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The line's top in pixels at the normal height, rounded as the examine window places its line (the area, then the line, from the bottom). */
	int32 EffectsLineTopPx(int32 Step)
	{
		return Css(EffectsInsideHeightCss, Step) - Css(PersonalUIExamine::InscriptionBoxCss + 18.f, Step) - Css(PersonalUIExamine::InscriptionLineCss, Step);
	}
	int32 EffectsListBottomPx(int32 Step)
	{
		return EffectsLineTopPx(Step) - Css(10.f, Step);
	}
	int32 EffectsDescriptionTopPx(int32 Step)
	{
		return EffectsLineTopPx(Step) + Css(PersonalUIExamine::InscriptionLineCss, Step) + Css(10.f, Step);
	}

	float Units(int32 Px)
	{
		return PersonalUIScale::Units(Px);
	}

	FText Txt(const FString& S)
	{
		return FText::FromString(S);
	}

	FLinearColor Srgb(uint32 Hex, float Alpha = 1.f)
	{
		return FLinearColor::FromSRGBColor(FColor(uint8(Hex >> 16), uint8(Hex >> 8), uint8(Hex), 255)).CopyWithNewOpacity(Alpha);
	}

	PersonalUIFonts::FSpec Spec(bool bBold, float CssSize, float LineCss, float SpacingEm = 0.f)
	{
		PersonalUIFonts::FSpec S;
		S.bBold = bBold;
		S.Css = CssSize;
		S.LineCss = LineCss;
		S.SpacingEm = SpacingEm;
		return S;
	}

	/** The palette's value color (#79d279), as the Character pages draw values. */
	FLinearColor ValueColor()
	{
		return Srgb(0x79D279);
	}

	/** One line of text in a box BoxH pixels high, its capitals centered on the box (the theme's text rule), aligned as asked. */
	TSharedRef<SBox> CenteredLine(const TAttribute<FText>& Text, const FSlateFontInfo& Font, const TAttribute<FSlateColor>& Color, int32 BoxH, int32 Step,
		EHorizontalAlignment Align, TSharedPtr<STextBlock>* OutText = nullptr)
	{
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		TSharedRef<STextBlock> T = SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(Color);
		if (OutText)
		{
			*OutText = T;
		}
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, Units(Top), 0.f, 0.f)[T];
	}

	/** Words broken into lines no wider than WidthPx as CSS breaks them (the text's CSS width, letter spacing counted). */
	TArray<FString> Wrap(const FString& Text, const PersonalUIFonts::FSpec& S, int32 WidthPx, int32 Step)
	{
		TArray<FString> Words;
		Text.ParseIntoArrayWS(Words);
		TArray<FString> Lines;
		FString Line;
		for (const FString& W : Words)
		{
			const FString Try = Line.IsEmpty() ? W : Line + TEXT(" ") + W;
			if (!Line.IsEmpty() && PersonalUIFonts::WidthPx(Try, S, Step) > WidthPx)
			{
				Lines.Add(Line);
				Line = W;
			}
			else
			{
				Line = Try;
			}
		}
		if (!Line.IsEmpty())
		{
			Lines.Add(Line);
		}
		return Lines;
	}

	/** A paragraph's lines as text boxes of the line's height, each at its CSS place, in a canvas. */
	void AddParagraph(SPersonalUIPxCanvas& Canvas, const TArray<FString>& Lines, const PersonalUIFonts::FSpec& S, const FLinearColor& Color, FIntPoint At,
		int32 WidthPx, int32 Step, EHorizontalAlignment Align, TArray<TSharedPtr<SWidget>>* Out = nullptr)
	{
		const int32 LineH = PersonalUIFonts::LineHeightPx(S, Step);
		const int32 Top = PersonalUIFonts::LineTopPx(LineH, S, Step);
		const FSlateFontInfo Font = PersonalUIFonts::Font(S);
		for (int32 I = 0; I < Lines.Num(); ++I)
		{
			TSharedRef<SBox> Box = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, Units(Top), 0.f, 0.f)
				[
					SNew(STextBlock).Text(Txt(Lines[I])).Font(Font).ColorAndOpacity(FSlateColor(Color))
				];
			Canvas.Add(Box, FIntRect(At.X, At.Y + LineH * I, At.X + WidthPx, At.Y + LineH * (I + 1)));
			if (Out)
			{
				Out->Add(Box);
			}
		}
	}

	/** A part of a texture (UV in pixels of the picture across, its whole height) drawn 1:1 over a box. */
	void PaintPart(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 SrcX, int32 W, int32 H)
	{
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		const FSlateBrush* Brush = Style.GetBrush(Piece);
		const FIntPoint Size = Style.SizePx(Piece);
		if (W <= 0 || H <= 0)
		{
			return;
		}
		if (!Brush || Size.X <= 0 || Style.IsFallback(Piece))
		{
			PersonalUIControlsData::PaintImage(Out, Layer, G, Piece, X, Y, W, H);
			return;
		}
		FSlateBrush Part = *Brush;
		Part.DrawAs = ESlateBrushDrawType::Image;
		Part.Tiling = ESlateBrushTileType::NoTile;
		Part.Margin = FMargin(0.f);
		Part.SetUVRegion(FBox2f(FVector2f(float(SrcX) / float(Size.X), 0.f), FVector2f(float(SrcX + W) / float(Size.X), 1.f)));
		FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), float(W), float(H)), &Part);
	}

	/**
	 * Where a line's text starts across a box BoxW pixels wide so its ink (not its advance) is centered: the text layout draws an
	 * outlined text right of its pen by the outline's width at the step (as the Character page's +10 label), and a plain one a pixel
	 * right of the glyphs' bitmaps (measured: ACE.Personal.UI.Keybinds.Cells).
	 */
	int32 InkLeftPx(const FString& Text, const FSlateFontInfo& Font, int32 BoxW, int32 Step)
	{
		if (Text.IsEmpty() || BoxW <= 0)
		{
			return 0;
		}
		const PersonalUIText::FInk Ink = PersonalUIText::DrawnInk(Text, Font, Step);
		const int32 Shift = Font.OutlineSettings.OutlineSize > 0 ? FMath::Max(1, FMath::RoundToInt(float(Font.OutlineSettings.OutlineSize) * float(Step) / 100.f)) : 1;
		return FMath::RoundToInt(float(BoxW) / 2.f - float(Ink.Left + Ink.Right) / 2.f) - Shift;
	}

	/** A piece painted by a function in pixels (a dot). */
	class SPersonalUIHudPainted : public SLeafWidget
	{
	public:
		using FPaint = TFunction<void(FSlateWindowElementList&, int32, const FGeometry&, FIntPoint)>;
		SLATE_BEGIN_ARGS(SPersonalUIHudPainted) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_END_ARGS()
		void Construct(const FArguments&, FPaint InPaint) { Paint = MoveTemp(InPaint); }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			if (Paint)
			{
				Paint(Out, Layer, G, PersonalUIPaint::SizePx(G));
			}
			return Layer + 1;
		}
	private:
		FPaint Paint;
	};

	/**
	 * After-merge build 2: the vitals' frame drawn in code, as the status bar's ring is: a dark edge, the thin line (thin-line) inside it,
	 * the black ground inside the line. It replaces the gold frame (vitals_frame). Interface Scale fixes (gvbz, 2026-12-11): the dark edge is the
	 * window's outermost pixel, as every other window's (it was drawn one pixel outside the window).
	 */
	void PaintVitalsFrame(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size, int32 Step)
	{
		const int32 L = FMath::Max(1, Css(1.f, Step));
		// The shared thin border with rounded corners.
		PersonalUIThinBorder::Paint(Out, Layer, G, FIntRect(0, 0, Size.X, Size.Y), L, true);
		PersonalUIControlsData::PaintLine(Out, Layer, G, 2 * L, 2 * L, Size.X - 4 * L, Size.Y - 4 * L, FLinearColor::Black);
	}

	/** Finds a widget of a type under a content widget (the content of a frame window is the piece in a blocker). */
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
}

// ---------------------------------------------------------------------------------------------------------------------------
// Turned a quarter left

void SPersonalUIRotated::Construct(const FArguments& InArgs)
{
	SetVisibility(InArgs._Visibility);
	Child = InArgs._Content.Widget;
	Children.Add(Child.ToSharedRef());
}

void SPersonalUIRotated::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	if (!Child)
	{
		return;
	}
	// The child is laid out at the turned size; (x, y) of the child goes to (y, H - x): its left end at the bottom, its top at the left.
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FSlateRenderTransform Turn(FQuat2f(-UE_HALF_PI), FVector2f(0.f, Size.Y));
	ArrangedChildren.AddWidget(FArrangedWidget(Child.ToSharedRef(), AllottedGeometry.MakeChild(FVector2f(Size.Y, Size.X), FSlateLayoutTransform(), Turn, FVector2f::ZeroVector)));
}

// ---------------------------------------------------------------------------------------------------------------------------
// Vitals

FName SPersonalUIVitalsBody::VialPiece(int32 Index, int32 VialCss)
{
	return PersonalUIHud::VialPiece(Index, VialCss);
}

FSlateFontInfo SPersonalUIVitalsBody::TextFont(int32 VialCss)
{
	using namespace PersonalUIHudWidgetsData;
	// Bold, the line as high as the size (12/12 at 17), a dark edge (an outline of 1, scaled with the step as the text is).
	const float Size = PersonalUIHud::TextCssFor(VialCss);
	FSlateFontInfo Font = PersonalUIFonts::Font(Spec(true, Size, Size, 0.f));
	Font.OutlineSettings.OutlineSize = 1;
	Font.OutlineSettings.OutlineColor = FLinearColor::Black;
	return Font;
}

int32 SPersonalUIVitalsBody::VialForSizePx(FIntPoint SizePx, int32 Step, bool bRow)
{
	using namespace PersonalUIHudWidgetsData;
	return PersonalUIHud::VialForThickPx(SizePx.Y - 2 * Css(PersonalUIHud::VitalsFrameCss, Step), Step, !bRow);
}

FIntRect SPersonalUIVitalsBody::VialRectPx(int32 Index, FIntPoint SizePx, int32 Step, bool bRow)
{
	using namespace PersonalUIHudWidgetsData;
	const int32 Vial = VialForSizePx(SizePx, Step, bRow);
	const int32 Frame = Css(PersonalUIHud::VitalsFrameCss, Step);
	const FIntPoint Tex = FPersonalUIStyle::Get().SizePx(VialPiece(Index, Vial));
	const int32 H = FMath::Max(1, Tex.Y > 0 ? Tex.Y : Css(float(Vial), Step));
	const int32 Top0 = Css(PersonalUIHud::VitalsFrameCss + PersonalUIHud::VialTopCss, Step);
	if (bRow)
	{
		// After-merge build 2: one row, end to end, each a third of the length inside the frame (Health at the left).
		const int32 Length = FMath::Max(0, SizePx.X - 2 * Frame);
		const int32 I = FMath::Clamp(Index, 0, 2);
		return FIntRect(Frame + Length * I / 3, Top0, Frame + Length * (I + 1) / 3, Top0 + H);
	}
	// 1.5 css px under the frame's inside, the three one under the other.
	const int32 Top = Top0 + H * Index;
	return FIntRect(Frame, Top, SizePx.X - Frame, Top + H);
}

void SPersonalUIVitalsBody::Construct(const FArguments& InArgs)
{
	bShare = InArgs._bShare;
	bNoFrame = InArgs._bNoFrame;
	bRow = InArgs._bRow;
	SetVisibility(EVisibility::HitTestInvisible);
	// Built for the character's height; the tick builds them again when the window's height or the step differs.
	const int32 Step = PersonalUIScale::Step();
	const FVector2D Inside = PersonalUIHud::VitalsInsideCss(PersonalUIHud::DefaultLengthCss, PersonalUIHud::VitalsVialCss(),
		bRow ? PersonalUIHud::EVitalsForm::HorizontalRow : PersonalUIHud::EVitalsForm::HorizontalStacked);
	const float Frame = 2.f * PersonalUIHud::VitalsFrameCss;
	BuildFor(FIntPoint(PersonalUISizes::CssPx(float(Inside.X) + Frame, Step), PersonalUISizes::CssPx(float(Inside.Y), Step) + 2 * PersonalUISizes::CssPx(PersonalUIHud::VitalsFrameCss, Step)), Step);
}

namespace
{
	/**
	 * After-merge build 3: lays its one child out at a rect worked out from its own size in this frame, in the arrange (a slot padding
	 * attribute is read in the prepass, before this frame's size is known, so it had the size of the frame before). The vitals' number
	 * boxes and their texts' ink-centered left are placed so: before, the numbers sat one frame behind while the length changed.
	 */
	class SVitalsPlaceAt : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SVitalsPlaceAt)
			{
				_Visibility = EVisibility::SelfHitTestInvisible;
			}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			/** The child's rect in pixels from this widget's size in pixels. */
			SLATE_ARGUMENT(TFunction<FIntRect(FIntPoint)>, RectFor)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			RectFor = InArgs._RectFor;
			ChildSlot[InArgs._Content.Widget];
		}

		virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override
		{
			const TSharedRef<SWidget>& Child = ChildSlot.GetWidget();
			const EVisibility Shown = Child->GetVisibility();
			if (!ArrangedChildren.Accepts(Shown) || !RectFor)
			{
				return;
			}
			const FIntRect V = RectFor(PersonalUIPaint::SizePx(AllottedGeometry));
			ArrangedChildren.AddWidget(Shown, AllottedGeometry.MakeChild(Child, FVector2f(PersonalUIHudWidgetsData::Units(V.Min.X), PersonalUIHudWidgetsData::Units(V.Min.Y)),
				FVector2f(PersonalUIHudWidgetsData::Units(V.Width()), PersonalUIHudWidgetsData::Units(V.Height()))));
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	private:
		TFunction<FIntRect(FIntPoint)> RectFor;
	};
}

void SPersonalUIVitalsBody::BuildFor(FIntPoint SizePx, int32 Step)
{
	using namespace PersonalUIHudWidgetsData;
	BuiltVial = VialForSizePx(SizePx, Step, bRow);
	BuiltStep = Step;
	Texts.Reset();
	Boxes.Reset();
	const FSlateFontInfo Font = TextFont(BuiltVial);
	TSharedRef<SOverlay> Overlay = SNew(SOverlay);
	for (int32 I = 0; I < 3; ++I)
	{
		const FIntRect R = VialRectPx(I, SizePx, Step, bRow);
		TSharedPtr<STextBlock> Text;
		// The text and its ink-centered left, made again only when the text or the box changes (a new text each frame lays it out
		// again, and the ink is measured by shaping it).
		struct FCache
		{
			FString String;
			FText Text;
			int32 BoxW = -1;
			int32 Step = 0;
			/** The values the text was made from: the text is formatted again only when they change. */
			int32 Current = MIN_int32;
			int32 Max = MIN_int32;
			bool bShareShown = false;
			int32 Left = 0;
		};
		const TSharedRef<FCache> Cache = MakeShared<FCache>();
		auto TextOf = [this, I, Cache]
		{
			const PersonalUIHud::FVital Vital = PersonalUIHud::Vitals().Get(I);
			if (Vital.Current == Cache->Current && Vital.Max == Cache->Max && bShare == Cache->bShareShown)
			{
				return Cache->Text;
			}
			Cache->Current = Vital.Current;
			Cache->Max = Vital.Max;
			Cache->bShareShown = bShare;
			const FString Now = bShare ? Vital.Percent() : Vital.Numbers();
			if (Now != Cache->String || Cache->Text.IsEmpty() != Now.IsEmpty())
			{
				Cache->String = Now;
				Cache->Text = FText::FromString(Now);
				Cache->BoxW = -1;
			}
			return Cache->Text;
		};
		TSharedRef<SBox> Line = CenteredLine(TAttribute<FText>::CreateLambda(TextOf), Font, FSlateColor(PersonalUIText::Ink()), R.Height(), Step, HAlign_Left, &Text);
		Line->SetVisibility(TAttribute<EVisibility>::CreateLambda([] { return PersonalUIHud::ShowNumbers() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }));
		// Centered across by its ink (the numbers are not symmetric: 349/776), in the vial's width in this frame (after-merge build 3: placed
		// in the arrange, SVitalsPlaceAt; before, a padding from the line's cached width of the frame before). The line keeps its top.
		const TSharedRef<SWidget> Inked = SNew(SVitalsPlaceAt).RectFor([TextOf, Cache, Font](FIntPoint Size)
		{
			const int32 S = PersonalUIScale::Step();
			TextOf();
			if (Cache->BoxW != Size.X || Cache->Step != S)
			{
				Cache->BoxW = Size.X;
				Cache->Step = S;
				Cache->Left = InkLeftPx(Cache->String, Font, Size.X, S);
			}
			return FIntRect(Cache->Left, 0, FMath::Max(Cache->Left, Size.X), Size.Y);
		})[Line];
		// The vial's own box (stacked: as wide as the window, less the frame; in a row: its third). After-merge build 2: placed from the
		// body's size as laid out, so a new length moves the boxes without building anything again. After-merge build 3: from the size of
		// this frame (SVitalsPlaceAt), not the cached one of the frame before.
		TSharedRef<SBox> Box = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HeightOverride(PersonalUIHudWidgetsData::Units(R.Height()))[Inked];
		const bool bRowNow = bRow;
		Overlay->AddSlot()[SNew(SVitalsPlaceAt).RectFor([I, SizePx, Step, bRowNow](FIntPoint Now)
		{
			return SPersonalUIVitalsBody::VialRectPx(I, Now.X > 0 && Now.Y > 0 ? Now : SizePx, Step, bRowNow);
		})[Box]];
		Texts.Add(Text);
		Boxes.Add(Box);
	}
	ChildSlot[Overlay];
}

void SPersonalUIVitalsBody::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// A new height (a drag on the top or bottom edge, the console) or step: the texts at the new size and place.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const int32 Step = PersonalUIScale::Step();
	if (Size.Y > 0 && (VialForSizePx(Size, Step, bRow) != BuiltVial || Step != BuiltStep))
	{
		BuildFor(Size, Step);
	}
}

int32 SPersonalUIVitalsBody::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIHudWidgetsData;
	const int32 Step = PersonalUIScale::Step();
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// The thin line around the black ground (the vertical forms draw it themselves, not turned).
	if (!bNoFrame)
	{
		PaintVitalsFrame(OutDrawElements, LayerId, AllottedGeometry, Size, Step);
	}
	const PersonalUIHud::FVitals V = PersonalUIHud::Vitals();
	const int32 End = Css(PersonalUIHud::VialEndCss, Step);
	const int32 Vial = VialForSizePx(Size, Step, bRow);
	for (int32 I = 0; I < 3; ++I)
	{
		const FName Piece = VialPiece(I, Vial);
		const FIntRect R = VialRectPx(I, Size, Step, bRow);
		const int32 TextureW = FPersonalUIStyle::Get().SizePx(Piece).X;
		const int32 Fill = PersonalUIHud::FillPx(R.Width(), V.Get(I).Share());
		// The picture's left part, its repeated middle past 600 (after-merge build 2), then its right end, each only as far as the fill
		// reaches (the empty part is the black ground).
		for (const PersonalUIHud::FVialPart& Part : PersonalUIHud::VialParts(R.Width(), TextureW > 0 ? TextureW : R.Width(), End, Step))
		{
			const int32 Shown = FMath::Clamp(Fill - Part.Dst, 0, Part.W);
			PaintPart(OutDrawElements, LayerId + 1, AllottedGeometry, Piece, R.Min.X + Part.Dst, R.Min.Y, Part.Src, Shown, R.Height());
		}
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

void SPersonalUIVitalsButton::Construct(const FArguments& InArgs)
{
	bOrientation = InArgs._bOrientation;
	Form = InArgs._Form;
	ForceLook = InArgs._ForceLook;
	const PersonalUIHud::EVitalsForm To = Target();
	const bool bOrient = bOrientation;
	OnAct = FSimpleDelegate::CreateLambda([To, bOrient] { PersonalUIHud::SetVitalsForm(To, bOrient ? TEXT("Change Orientation") : PersonalUIHud::IsStackedForm(To) ? TEXT("Stack") : TEXT("Split")); });
	SetVisibility(EVisibility::Visible);
}

PersonalUIHud::EVitalsForm SPersonalUIVitalsButton::Target() const
{
	const bool bV = PersonalUIHud::IsVerticalForm(Form), bS = PersonalUIHud::IsStackedForm(Form);
	return bOrientation ? PersonalUIHud::FormOf(!bV, bS) : PersonalUIHud::FormOf(bV, !bS);
}

FName SPersonalUIVitalsButton::GetPiece() const
{
	const TCHAR* Base = bOrientation ? TEXT("vitals_orient") : PersonalUIHud::IsStackedForm(Form) ? TEXT("vitals_split") : TEXT("vitals_stack");
	switch (GetLook())
	{
	case EPersonalUIPressLook::Held: return FName(*FString::Printf(TEXT("%s_held"), Base));
	case EPersonalUIPressLook::Hover: return FName(*FString::Printf(TEXT("%s_hover"), Base));
	default: return FName(Base);
	}
}

FString SPersonalUIVitalsButton::GetTip() const
{
	return bOrientation ? TEXT("Change Orientation") : PersonalUIHud::IsStackedForm(Form) ? TEXT("Split") : TEXT("Stack");
}

FVector2D SPersonalUIVitalsButton::ComputeDesiredSize(float) const
{
	return FVector2D::ZeroVector;
}

int32 SPersonalUIVitalsButton::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId, AllottedGeometry, GetPiece(), 0, 0, Size.X, Size.Y);
	return LayerId + 1;
}

FIntRect SPersonalUIVitals::ButtonRectPx(int32 Index, PersonalUIHud::EVitalsForm InForm, FIntPoint SizePx, int32 Step)
{
	using namespace PersonalUIHudWidgetsData;
	const int32 B = FPersonalUIStyle::Get().SizePx(TEXT("vitals_orient")).X > 0 ? FPersonalUIStyle::Get().SizePx(TEXT("vitals_orient")).X : Css(18.f, Step);
	const int32 Gap = Css(2.f, Step), In = Css(2.f, Step), L = FMath::Max(1, Css(1.f, Step));
	const bool bColumn = InForm == PersonalUIHud::EVitalsForm::VerticalColumn;
	const FIntPoint Extent = bColumn ? FIntPoint(B, 2 * B + Gap) : FIntPoint(2 * B + Gap, B);
	// 2 css px in from the frame's edges; where the window is thinner, less, but never over the thin line on the other side.
	const int32 InX = FMath::Max(0, FMath::Min(In, SizePx.X - Extent.X - L));
	const int32 InY = FMath::Max(0, FMath::Min(In, SizePx.Y - Extent.Y - L));
	const bool bRight = PersonalUIHud::IsVerticalForm(InForm);
	const FIntPoint Origin(bRight ? SizePx.X - InX - Extent.X : In, SizePx.Y - InY - Extent.Y);
	const int32 I = FMath::Clamp(Index, 0, 1);
	const FIntPoint At = Origin + (bColumn ? FIntPoint(0, I * (B + Gap)) : FIntPoint(I * (B + Gap), 0));
	return FIntRect(At, At + FIntPoint(B, B));
}

namespace
{
	/**
	 * 2026-12-02 (the buttons' jiggle): holds one of the vitals' buttons and places it when the frame is laid out, from the size the
	 * window has in this frame, the same size its line and the vials are drawn from. A slot padding read from the cached geometry is
	 * worked out in the prepass, before this frame's paint, so it had the frame before's size: sizing from the top edge shook the buttons
	 * against the window's bottom line, and a new form's first frame had them out of place.
	 */
	class SVitalsButtonPlace : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SVitalsButtonPlace) : _Index(0), _Form(PersonalUIHud::EVitalsForm::HorizontalStacked)
			{
				_Visibility = EVisibility::SelfHitTestInvisible;
			}
			SLATE_DEFAULT_SLOT(FArguments, Content)
			SLATE_ARGUMENT(int32, Index)
			SLATE_ARGUMENT(PersonalUIHud::EVitalsForm, Form)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Index = InArgs._Index;
			Form = InArgs._Form;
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
			const FIntRect R = SPersonalUIVitals::ButtonRectPx(Index, Form, PersonalUIPaint::SizePx(AllottedGeometry), PersonalUIScale::Step());
			ArrangedChildren.AddWidget(Shown, AllottedGeometry.MakeChild(Child, FVector2f(PersonalUIHudWidgetsData::Units(R.Min.X), PersonalUIHudWidgetsData::Units(R.Min.Y)),
				FVector2f(PersonalUIHudWidgetsData::Units(R.Width()), PersonalUIHudWidgetsData::Units(R.Height()))));
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

	private:
		int32 Index = 0;
		PersonalUIHud::EVitalsForm Form = PersonalUIHud::EVitalsForm::HorizontalStacked;
	};
}

bool SPersonalUIVitals::ButtonsShown() const
{
	return ForceButtons.IsSet() || PersonalUIWindows::Desk().Options.bQuickShow;
}

void SPersonalUIVitals::Construct(const FArguments& InArgs)
{
	Form = InArgs._Form;
	ForceButtons = InArgs._ForceButtons;
	bVertical = PersonalUIHud::IsVerticalForm(Form);
	// The vertical forms are the horizontal ones turned a quarter left: stacked, Health at the left; one column, Health at the bottom.
	SAssignNew(Body, SPersonalUIVitalsBody).bShare(bVertical).bNoFrame(bVertical).bRow(!PersonalUIHud::IsStackedForm(Form));
	const TSharedRef<SWidget> Inner = bVertical ? StaticCastSharedRef<SWidget>(SNew(SPersonalUIRotated)[Body.ToSharedRef()]) : StaticCastSharedRef<SWidget>(Body.ToSharedRef());
	// After-merge build 2: the two buttons over the vials, shown only while the Quick-show key is held (hidden, they take no clicks).
	// Each is placed from the window's size in the frame it is drawn in (SVitalsButtonPlace), so a new size moves them without building
	// anything again.
	TSharedRef<SOverlay> Overlay = SNew(SOverlay) + SOverlay::Slot()[Inner];
	for (int32 I = 0; I < 2; ++I)
	{
		TSharedRef<SPersonalUIVitalsButton> Button = SNew(SPersonalUIVitalsButton).bOrientation(I == 0).Form(Form).ForceLook(ForceButtons);
		(I == 0 ? Orient : Second) = Button;
		Overlay->AddSlot()
		[
			SNew(SVitalsButtonPlace).Index(I).Form(Form)
			[
				SNew(SBox)
				.Visibility(TAttribute<EVisibility>::CreateLambda([this] { return ButtonsShown() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; }))
				.WidthOverride(TAttribute<FOptionalSize>::CreateLambda([] { return FOptionalSize(PersonalUIHudWidgetsData::Units(FPersonalUIStyle::Get().SizePx(TEXT("vitals_orient")).X)); }))
				.HeightOverride(TAttribute<FOptionalSize>::CreateLambda([] { return FOptionalSize(PersonalUIHudWidgetsData::Units(FPersonalUIStyle::Get().SizePx(TEXT("vitals_orient")).Y)); }))
				[Button]
			]
		];
	}
	ChildSlot[PersonalUIHit::Blocker(SAssignNew(Anchor, SPersonalUIPopupAnchor)[Overlay])];
}

void SPersonalUIVitals::ShowTipFor(int32 Index, FVector2D Pointer)
{
	const TSharedPtr<SPersonalUIVitalsButton> B = GetButton(Index);
	if (!Anchor || !B)
	{
		return;
	}
	// The one tooltip form (standards 3.8), just past the cursor picture's lower right corner.
	const FString Text = B->GetTip();
	Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Text)), Pointer + PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()), false, false);
	OpenTip = Text;
}

void SPersonalUIVitals::CloseTip()
{
	if (Anchor && Anchor->IsOpen())
	{
		Anchor->Close();
	}
	OpenTip.Reset();
}

void SPersonalUIVitals::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The buttons' tooltips, as the status bar's: after half a second over a button, not while it is held; gone with the buttons.
	int32 Hover = INDEX_NONE;
	if (ButtonsShown())
	{
		for (int32 I = 0; I < 2; ++I)
		{
			if (GetButton(I) && GetButton(I)->IsHovered())
			{
				Hover = I;
			}
		}
	}
	if (Hover != HoverIndex)
	{
		HoverIndex = Hover;
		HoverSince = Hover == INDEX_NONE ? -1.0 : InCurrentTime;
		CloseTip();
	}
	const bool bHeld = HoverIndex != INDEX_NONE && GetButton(HoverIndex)->GetLook() == EPersonalUIPressLook::Held;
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

int32 SPersonalUIVitals::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (bVertical)
	{
		// The thin line over the standing window, as the horizontal form's (the vials and their texts are turned).
		const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
		PersonalUIHudWidgetsData::PaintVitalsFrame(OutDrawElements, LayerId, AllottedGeometry, Size, PersonalUIScale::Step());
		return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
}

TSharedPtr<SPersonalUIVitals> SPersonalUIVitals::FindIn(const TSharedPtr<SWidget>& Content)
{
	return PersonalUIHudWidgetsData::FindType<SPersonalUIVitals>(Content, TEXT("SPersonalUIVitals"));
}

FReply SPersonalUIVitals::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUIHudWidgetsData;
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	const FPersonalUIDesk& D = PersonalUIWindows::Desk();
	// The windows' rule: Quick-show held, it moves and sizes from anywhere; unlocked, by its edges (sizing) and its frame (moving),
	// and (2026-11-29) by a drag that starts on the vials: the press is kept here as the click until it moves past the threshold
	// (PersonalUIPressMove.h).
	if (D.Options.bQuickShow)
	{
		return FReply::Unhandled();
	}
	if (D.CanManipulate(PersonalUIHud::VitalsId))
	{
		const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()) * MyGeometry.Scale;
		const FIntPoint P(FMath::FloorToInt(Local.X), FMath::FloorToInt(Local.Y));
		const int32 Frame = Css(PersonalUIHud::VitalsFrameCss, PersonalUIScale::Step());
		const FIntPoint Size = PersonalUIPaint::SizePx(MyGeometry);
		const bool bOnVials = FIntRect(Frame, Frame, Size.X - Frame, Size.Y - Frame).Contains(P);
		if (D.ZoneAt(PersonalUIHud::VitalsId, P) != EPersonalUIZone::Move || !bOnVials)
		{
			return FReply::Unhandled();
		}
	}
	bPressed = true;
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPersonalUIVitals::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Retail: a double click is two clicks.
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUIVitals::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed)
	{
		return FReply::Unhandled();
	}
	bPressed = false;
	if (MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
	{
		PersonalUIHud::ClickVitals(TEXT("click"));
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void SPersonalUIVitals::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bPressed = false;
	SCompoundWidget::OnMouseCaptureLost(CaptureLostEvent);
}

// ---------------------------------------------------------------------------------------------------------------------------
// Status bar

void SPersonalUIStatusButton::Construct(const FArguments& InArgs)
{
	Indicator = InArgs._Indicator;
	ForceLook = InArgs._ForceLook;
	const PersonalUIHud::EIndicator Which = Indicator;
	OnAct = FSimpleDelegate::CreateLambda([Which] { PersonalUIHud::ClickIndicator(Which, TEXT("click")); });
	SetVisibility(EVisibility::Visible);
}

FName SPersonalUIStatusButton::GetButtonPiece() const
{
	switch (GetLook())
	{
	case EPersonalUIPressLook::Held: return TEXT("status_btn_held");
	case EPersonalUIPressLook::Hover: return TEXT("status_btn_hover");
	default: return TEXT("status_btn_ready");
	}
}

FName SPersonalUIStatusButton::GetSymbolPiece() const
{
	return PersonalUIHud::SymbolPiece(Indicator, PersonalUIHud::Indicators());
}

FReply SPersonalUIStatusButton::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Quick-show held: the bar moves from anywhere, its buttons included.
	if (PersonalUIWindows::Desk().Options.bQuickShow)
	{
		return FReply::Unhandled();
	}
	return SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
}

int32 SPersonalUIStatusButton::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId, AllottedGeometry, GetButtonPiece(), 0, 0, Size.X, Size.Y);
	// The symbol centered on the button (its baked pad around it).
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const FName Symbol = GetSymbolPiece();
	const FIntPoint SymbolSize = Style.SizePx(Symbol) - FIntPoint(2 * Style.PadPx(Symbol), 2 * Style.PadPx(Symbol));
	const FIntPoint At((Size.X - SymbolSize.X) / 2, (Size.Y - SymbolSize.Y) / 2);
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId + 1, AllottedGeometry, Symbol, At.X, At.Y, SymbolSize.X, SymbolSize.Y);
	return LayerId + 2;
}

FIntRect SPersonalUIStatusBar::ButtonRectPx(int32 Index, int32 Step)
{
	using namespace PersonalUIHudWidgetsData;
	// 3 css px inside the window, 32 by 32, 2 apart.
	const int32 X = Css(3.f + 34.f * float(Index), Step), Y = Css(3.f, Step);
	return FIntRect(X, Y, X + Css(32.f, Step), Y + Css(32.f, Step));
}

int32 SPersonalUIStatusBar::CurrentStep()
{
	return PersonalUIScale::Step();
}

FIntPoint SPersonalUIStatusBar::SizePx(int32 Step)
{
	using namespace PersonalUIHudWidgetsData;
	// Audit fixes 2 (gvbz, 2026-11-30): the window is the row of buttons and 3 css px around it, from the buttons' own pixels at the step
	// (242 by 38 at 100%), so the thin line always sits against the row.
	const FIntRect Last = ButtonRectPx(PersonalUIHud::NumIndicators - 1, Step);
	return FIntPoint(Last.Max.X + Css(3.f, Step), Last.Max.Y + Css(3.f, Step));
}

void SPersonalUIStatusBar::Construct(const FArguments& InArgs)
{
	ForceLook = InArgs._ForceLook;
	Build();
}

void SPersonalUIStatusBar::Build()
{
	// Audit fixes 2: built again when the Interface Scale step changes (Tick). It was built once, at the step it was opened at, while its
	// window followed the step: at every other step the window and the row of buttons had different sizes.
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	CloseTip();
	Buttons.Reset();
	HoverIndex = INDEX_NONE;
	HoverSince = -1.0;
	TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	Canvas->SetSizePx(SizePx(Step));
	for (int32 I = 0; I < PersonalUIHud::NumIndicators; ++I)
	{
		TSharedRef<SPersonalUIStatusButton> B = SNew(SPersonalUIStatusButton).Indicator(PersonalUIHud::EIndicator(I)).ForceLook(ForceLook);
		Buttons.Add(B);
		Canvas->Add(B, ButtonRectPx(I, Step));
	}
	ChildSlot
	[
		PersonalUIHit::Blocker(SAssignNew(Anchor, SPersonalUIPopupAnchor)[Canvas])
	];
}

TSharedPtr<SPersonalUIStatusButton> SPersonalUIStatusBar::GetButton(PersonalUIHud::EIndicator Indicator) const
{
	return Buttons.IsValidIndex(int32(Indicator)) ? Buttons[int32(Indicator)] : nullptr;
}

TSharedPtr<SPersonalUIStatusBar> SPersonalUIStatusBar::FindIn(const TSharedPtr<SWidget>& Content)
{
	return PersonalUIHudWidgetsData::FindType<SPersonalUIStatusBar>(Content, TEXT("SPersonalUIStatusBar"));
}

void SPersonalUIStatusBar::ShowTipFor(PersonalUIHud::EIndicator Indicator, FVector2D Pointer)
{
	if (!Anchor)
	{
		return;
	}
	const FString Text = PersonalUIHud::IndicatorLabel(Indicator);
	// Just past the cursor picture's lower right corner (PersonalUITipPlace), kept on screen; it stays while the pointer stays on the button.
	Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Text)), Pointer + PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()), false, false);
	OpenTip = Text;
}

void SPersonalUIStatusBar::CloseTip()
{
	if (Anchor && Anchor->IsOpen())
	{
		Anchor->Close();
	}
	OpenTip.Reset();
}

void SPersonalUIStatusBar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (PersonalUIScale::Step() != BuiltStep)
	{
		Build();
		return;
	}
	int32 Hover = INDEX_NONE;
	for (int32 I = 0; I < Buttons.Num(); ++I)
	{
		if (Buttons[I] && Buttons[I]->IsHovered())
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
	const bool bHeld = HoverIndex != INDEX_NONE && Buttons[HoverIndex]->GetLook() == EPersonalUIPressLook::Held;
	if (bHeld && !OpenTip.IsEmpty())
	{
		CloseTip();
		HoverSince = -2.0;
	}
	// The tooltip after half a second over a button (not while it is held).
	if (HoverIndex != INDEX_NONE && HoverSince >= 0.0 && !bHeld && InCurrentTime - HoverSince > 0.5 && OpenTip.IsEmpty())
	{
		ShowTipFor(PersonalUIHud::EIndicator(HoverIndex), FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCursorPos() : FVector2D::ZeroVector);
		HoverSince = -2.0;
	}
}

int32 SPersonalUIStatusBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIHudWidgetsData;
	const int32 Step = PersonalUIScale::Step();
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const int32 L = FMath::Max(1, Css(1.f, Step));
	// The dark edge, the thin line (outside the window; the Interface Scale build: the shared thin border with rounded corners), then the black ground
	// at 45% inside it.
	PersonalUIThinBorder::Paint(OutDrawElements, LayerId, AllottedGeometry, FIntRect(-2 * L, -2 * L, Size.X + 2 * L, Size.Y + 2 * L), L, true);
	PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Size.X, Size.Y, FLinearColor(0.f, 0.f, 0.f, 0.45f));
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// Effects

void SPersonalUIEffects::Construct(const FArguments& InArgs)
{
	List = InArgs._List;
	ForceLook = InArgs._ForceLook;
	FixedNow = InArgs._Now;
	ForceThumbCss = InArgs._ForceThumbCss;
	// Second changes: the rows' menu is anchored here (the anchor lays its content out as it was).
	ChildSlot[SAssignNew(MenuAnchor, SPersonalUIPopupAnchor)[SAssignNew(Canvas, SPersonalUIPxCanvas)]];
	Build();
}

bool SPersonalUIEffects::OpenRowMenu(int32 SpellId, FVector2D Absolute)
{
	if (!MenuAnchor || !Rows.ContainsByPredicate([SpellId](const PersonalUIHud::FEffectRow& R) { return R.SpellId == SpellId; }))
	{
		return false;
	}
	PersonalUIHud::SelectSpell(SpellId, TEXT("right click"));
	FPersonalUIMenuItem Examine;
	Examine.Text = PersonalUISpells::ExamineRow;
	Examine.OnPicked = FSimpleDelegate::CreateLambda([SpellId] { PersonalUISpells::ExamineSpell(SpellId, TEXT("the effects window's menu")); });
	const TWeakPtr<SPersonalUIPopupAnchor> Anchor = MenuAnchor;
	TSharedPtr<SPersonalUIMenu> NewMenu;
	SAssignNew(NewMenu, SPersonalUIMenu)
		.Items({Examine})
		.OnClose(FSimpleDelegate::CreateLambda([Anchor] { if (const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor.Pin()) A->Close(); }));
	MenuAnchor->Open(NewMenu.ToSharedRef(), Absolute, true);
	RowMenu = NewMenu;
	return true;
}

TSharedPtr<SPersonalUIMenu> SPersonalUIEffects::GetMenu() const
{
	const TSharedPtr<SPersonalUIMenu> Now = RowMenu.Pin();
	return Now && MenuAnchor && MenuAnchor->IsMenuOpen() && MenuAnchor->GetPopup() == Now ? Now : nullptr;
}

FReply SPersonalUIEffects::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Automation build 3 step A (gvbz, 2026-12-06): taken before the row under the pointer sees it. The rows are pressable list rows,
	// which take every press of another button than the left one, so a right press never came up to this window (the menu never opened).
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		// The row under the pointer, inside the list's box (a row scrolled out of it is not under the pointer).
		RightDownSpell = 0;
		const FVector2D At = MouseEvent.GetScreenSpacePosition();
		if (ScrollBox && ScrollBox->GetCachedGeometry().IsUnderLocation(At))
		{
			for (int32 I = 0; I < RowWidgets.Num() && I < Rows.Num(); ++I)
			{
				if (RowWidgets[I] && RowWidgets[I]->GetCachedGeometry().IsUnderLocation(At))
				{
					RightDownSpell = Rows[I].SpellId;
					// The release comes here too (the row would take it otherwise).
					return FReply::Handled().CaptureMouse(SharedThis(this));
				}
			}
		}
	}
	return FReply::Unhandled();
}

FReply SPersonalUIEffects::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && RightDownSpell != 0)
	{
		const int32 SpellId = RightDownSpell;
		RightDownSpell = 0;
		const FVector2D At = MouseEvent.GetScreenSpacePosition();
		const int32 Index = Rows.IndexOfByPredicate([SpellId](const PersonalUIHud::FEffectRow& R) { return R.SpellId == SpellId; });
		// Acts on the release only if the pointer is still on the row (standards 3.8).
		if (RowWidgets.IsValidIndex(Index) && RowWidgets[Index] && RowWidgets[Index]->GetCachedGeometry().IsUnderLocation(At))
		{
			OpenRowMenu(SpellId, At);
		}
		return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Handled();
	}
	return SCompoundWidget::OnMouseButtonUp(MyGeometry, MouseEvent);
}

void SPersonalUIEffects::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	RightDownSpell = 0;
	SCompoundWidget::OnMouseCaptureLost(CaptureLostEvent);
}

double SPersonalUIEffects::Now() const
{
	return FixedNow.IsSet() ? FixedNow.GetValue() : FPlatformTime::Seconds();
}

TSharedPtr<SPersonalUIEffects> SPersonalUIEffects::FindIn(const TSharedPtr<SWidget>& Content)
{
	return PersonalUIHudWidgetsData::FindType<SPersonalUIEffects>(Content, TEXT("SPersonalUIEffects"));
}

void SPersonalUIEffects::Refresh()
{
	Build();
}

void SPersonalUIEffects::Build()
{
	using namespace PersonalUIHudWidgetsData;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	++BuildCount;
	const bool bTimes = PersonalUIHud::ShowTimes();
	const TArray<FACEActiveEnchantment> All = PersonalUIHud::Enchantments();
	Rows = PersonalUIHud::EffectRows(All, List, [](int32 Id) { return PersonalUIHud::SpellName(Id); }, Now(), bTimes);
	Shown.Reset();
	for (const FACEActiveEnchantment& E : PersonalUIHud::Winners(All))
	{
		Shown.Add(E.SpellId, E);
	}
	BuiltShape.Reset();
	for (const PersonalUIHud::FEffectRow& R : Rows)
	{
		BuiltShape.Add(FString::Printf(TEXT("%d|%s|%d"), R.SpellId, *R.Name, R.Time.IsEmpty() ? 0 : 1));
	}
	// A selected spell that is no longer in the list: none (as retail).
	if (PersonalUIHud::SelectedSpell() && !Rows.ContainsByPredicate([](const PersonalUIHud::FEffectRow& R) { return R.SpellId == PersonalUIHud::SelectedSpell(); }))
	{
		PersonalUIHud::SelectSpell(0, TEXT("gone"));
	}
	const float OldOffset = ScrollBox ? ScrollBox->GetOffsetPx() : 0.f;
	Canvas->Clear();
	RowWidgets.Reset();
	// 2026-11-30 (gvbz, audit): sizable from the bottom edge: the list takes (or gives) the height, the line and the description under
	// it move with the bottom.
	const int32 InsideW = Css(PersonalUIHud::EffectsInsideWidthCss, Step), InsideH = AllottedPx > 0 ? AllottedPx : Css(576.f, Step);
	BuiltHeightPx = InsideH;
	ExtraPx = InsideH - Css(576.f, Step);
	Canvas->SetSizePx(FIntPoint(InsideW, InsideH));
	// The list: a scroll box of 316 (the long check fixes: 336, the window as wide as the examine window) by 448 at 12,10 with the chained bar; rows of 32 (the list look, the icon 26, the time at the right).
	const FIntRect BoxRect(Css(12.f, Step), Css(10.f, Step), Css(PersonalUIHud::EffectsInsideWidthCss - 12.f, Step), EffectsListBottomPx(Step) + ExtraPx);
	const int32 ContentW = BoxRect.Width() - SPersonalUIScrollbar::ThicknessPx();
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	Content->SetFollowWidth(true);
	const TWeakPtr<SPersonalUIEffects> Weak = SharedThis(this);
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const int32 Id = Rows[I].SpellId;
		const PersonalUIHud::EEffects Which = List;
		const TOptional<double> Fixed = FixedNow;
		SPersonalUIListRow::FArguments RowArgs;
		RowArgs.Text(Txt(Rows[I].Name)).IconCss(26).Icon_Lambda([Id] { return PersonalUISpells::SpellIcon(Id); }).ForceLook(ForceLook)
			.bSelected_Lambda([Id] { return PersonalUIHud::SelectedSpell() == Id; })
			.OnClicked(FSimpleDelegate::CreateLambda([Id] { PersonalUIHud::SelectSpell(Id, TEXT("click")); }));
		if (!Rows[I].Time.IsEmpty())
		{
			// The time left counts down every second (the row is not built again for it), from the spells as last looked at.
			RowArgs.EndText(Txt(Rows[I].Time)).EndTextLive_Lambda([Weak, Id]
			{
				const TSharedPtr<SPersonalUIEffects> E = Weak.Pin();
				return E ? E->TimeTextOf(Id) : FText::GetEmpty();
			});
		}
		TSharedRef<SPersonalUIListRow> Row = SArgumentNew(RowArgs, SPersonalUIListRow);
		RowWidgets.Add(Row);
		Content->Add(Row, FIntRect(0, Css(32.f * I, Step), ContentW, Css(32.f * (I + 1), Step)));
	}
	Content->SetSizePx(FIntPoint(ContentW, Css(32.f * Rows.Num(), Step)));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(int32(PersonalUIHud::EffectsInsideWidthCss) - 24).HeightCss(int32(EffectsListBottomCss - 10.f)).StepCss(32).bChain(true).ForceLook(ForceLook).ForceThumbCss(ForceThumbCss)[Content];
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	ScrollBox->SetOffsetPx(OldOffset);
	Canvas->Add(ScrollBox.ToSharedRef(), BoxRect);
	// The line under the list (the hairline pair, the window's inside across), at 468.
	RuleLine = SNew(SPersonalUIHairline);
	Canvas->Add(RuleLine.ToSharedRef(), FIntRect(0, EffectsLineTopPx(Step) + ExtraPx, InsideW, EffectsLineTopPx(Step) + Css(PersonalUIExamine::InscriptionLineCss, Step) + ExtraPx));
	BuildDescription();
}

void SPersonalUIEffects::SetHeightPx(int32 HeightPx)
{
	if (HeightPx <= 0 || HeightPx == BuiltHeightPx)
	{
		return;
	}
	// Before the merge (gvbz, 2026-12-01): the content is not built again for a new height (it was, on every frame of a drag of the
	// bottom edge: every row made again). The pieces that depend on the height are moved in place.
	AllottedPx = HeightPx;
	BuiltHeightPx = HeightPx;
	ExtraPx = HeightPx - PersonalUIHudWidgetsData::Css(576.f, BuiltStep);
	LayOutHeight();
}

void SPersonalUIEffects::LayOutHeight()
{
	using namespace PersonalUIHudWidgetsData;
	if (!Canvas || !ScrollBox || !RuleLine)
	{
		return;
	}
	// The same places Build gives at this height: the list takes (or gives) the height, the line and the description move with the bottom.
	const int32 Step = BuiltStep;
	const int32 InsideW = Css(PersonalUIHud::EffectsInsideWidthCss, Step);
	Canvas->SetSizePx(FIntPoint(InsideW, Css(576.f, Step) + ExtraPx));
	const FIntRect BoxRect(Css(12.f, Step), Css(10.f, Step), Css(PersonalUIHud::EffectsInsideWidthCss - 12.f, Step), EffectsListBottomPx(Step) + ExtraPx);
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	Canvas->SetRect(ScrollBox.ToSharedRef(), BoxRect);
	Canvas->SetRect(RuleLine.ToSharedRef(), FIntRect(0, EffectsLineTopPx(Step) + ExtraPx, InsideW, EffectsLineTopPx(Step) + Css(PersonalUIExamine::InscriptionLineCss, Step) + ExtraPx));
	for (int32 I = 0; I < DescriptionPieces.Num() && I < DescriptionRects.Num(); ++I)
	{
		if (DescriptionPieces[I])
		{
			Canvas->SetRect(DescriptionPieces[I].ToSharedRef(), DescriptionRects[I] + FIntPoint(0, ExtraPx));
		}
	}
	++HeightLayouts;
}

void SPersonalUIEffects::PlaceDescription(const TSharedRef<SWidget>& Piece, FIntRect RectPx)
{
	DescriptionPieces.Add(Piece);
	DescriptionRects.Add(RectPx - FIntPoint(0, ExtraPx));
	Canvas->Add(Piece, RectPx);
}

void SPersonalUIEffects::BuildDescription()
{
	using namespace PersonalUIHudWidgetsData;
	const int32 Step = PersonalUIScale::Step();
	Canvas->RemoveAll(DescriptionPieces);
	DescriptionPieces.Reset();
	DescriptionRects.Reset();
	NameBox.Reset();
	TextBox.Reset();
	HintBox.Reset();
	Hint.Reset();
	BuiltSelected = PersonalUIHud::SelectedSpell();
	// The description box: 316 wide (the long check fixes: 336) at 12, 464 to 564 (the long check fixes; was 480), the name's line, then the text's lines 6 under it.
	const FIntRect Box(Css(12.f, Step), EffectsDescriptionTopPx(Step) + ExtraPx, Css(PersonalUIHud::EffectsInsideWidthCss - 12.f, Step), Css(564.f, Step) + ExtraPx);
	const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
	const int32 LineH = PersonalUIFonts::LineHeightPx(Body, Step);
	if (BuiltSelected == 0)
	{
		Hint = Rows.Num() ? TEXT("Select a Spell") : TEXT("There are no spells in effect.");
		const int32 Top = Box.Min.Y + (Box.Height() - LineH) / 2;
		TSharedRef<SBox> H = CenteredLine(Txt(Hint), PersonalUIFonts::Font(Body), FSlateColor(PersonalUIText::InkMuted()), LineH, Step, HAlign_Center);
		HintBox = H;
		PlaceDescription(H, FIntRect(Box.Min.X, Top, Box.Max.X, Top + LineH));
		MeasureDescription();
		return;
	}
	const PersonalUIFonts::FSpec NameSpec = Spec(true, float(PersonalUISizes::TextCss), float(PersonalUISizes::TextLineCss), 0.f);
	// Automation build 3 step A (gvbz, 2026-12-06): the name is wrapped to the box's width too (a long name ran past the box and the
	// window's right side): one line as before when it fits, else two (the second cut), and the text gives up a line for it.
	const FString Name = PersonalUIHud::SpellName(BuiltSelected);
	TArray<FString> NameLines = Wrap(Name, NameSpec, Box.Width(), Step);
	if (NameLines.Num() > 2)
	{
		NameLines.SetNum(2);
		NameLines[1] += TEXT("\x2026");
	}
	const int32 NameRows = FMath::Max(1, NameLines.Num());
	if (NameRows == 1)
	{
		TSharedRef<SBox> N = CenteredLine(Txt(Name), PersonalUIFonts::Font(NameSpec), FSlateColor(PersonalUIText::Gold100()), LineH, Step, HAlign_Center);
		NameBox = N;
		PlaceDescription(N, FIntRect(Box.Min.X, Box.Min.Y, Box.Max.X, Box.Min.Y + LineH));
	}
	else
	{
		TSharedRef<SPersonalUIPxCanvas> N = SNew(SPersonalUIPxCanvas);
		N->SetSizePx(FIntPoint(Box.Width(), LineH * NameRows));
		for (int32 I = 0; I < NameRows; ++I)
		{
			N->Add(CenteredLine(Txt(NameLines[I]), PersonalUIFonts::Font(NameSpec), FSlateColor(PersonalUIText::Gold100()), LineH, Step, HAlign_Center),
				FIntRect(0, LineH * I, Box.Width(), LineH * (I + 1)));
		}
		NameBox = N;
		PlaceDescription(N, FIntRect(Box.Min.X, Box.Min.Y, Box.Max.X, Box.Min.Y + LineH * NameRows));
	}
	TArray<FString> Lines = Wrap(PersonalUIHud::SpellDescription(BuiltSelected), Body, Box.Width(), Step);
	const int32 MaxLines = 4 - NameRows;
	if (Lines.Num() > MaxLines)
	{
		// The window keeps its size: three lines (two under a name of two lines), the last cut.
		Lines.SetNum(MaxLines);
		Lines.Last() += TEXT("\x2026");
	}
	TSharedRef<SPersonalUIPxCanvas> Text = SNew(SPersonalUIPxCanvas);
	Text->SetSizePx(FIntPoint(Box.Width(), LineH * FMath::Max(1, Lines.Num())));
	AddParagraph(*Text, Lines, Body, PersonalUIText::Ink(), FIntPoint(0, 0), Box.Width(), Step, HAlign_Center);
	TextBox = Text;
	const int32 TextTop = Box.Min.Y + LineH * NameRows + Css(6.f, Step);
	PlaceDescription(Text, FIntRect(Box.Min.X, TextTop, Box.Max.X, TextTop + LineH * FMath::Max(1, Lines.Num())));
	MeasureDescription();
	if (WatchArmed > 0)
	{
		WatchLeft = WatchArmed;
		WatchFrame = 0;
		WatchArmed = 0;
		PersonalUIHud::Log(FString::Printf(TEXT("effects description built: '%s', %d name line(s), %d text line(s)"), *Name, NameRows, Lines.Num()));
	}
}

void SPersonalUIEffects::WatchDescription(int32 Frames)
{
	WatchArmed = FMath::Clamp(Frames, 1, 120);
	PersonalUIHud::Log(FString::Printf(TEXT("effects description watch: the next %d frames after a change"), WatchArmed));
}

int32 SPersonalUIEffects::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Layer = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (WatchLeft <= 0 || !Canvas)
	{
		return Layer;
	}
	// The pieces were painted just now: their paint places are this frame's. Each text's drawn width from its place.
	--WatchLeft;
	++WatchFrame;
	const int32 Step = BuiltStep;
	const float CanvasX = Canvas->GetPaintSpaceGeometry().GetAbsolutePosition().X;
	const float BoxL = CanvasX + PersonalUIHudWidgetsData::Css(12.f, Step), BoxR = CanvasX + PersonalUIHudWidgetsData::Css(PersonalUIHud::EffectsInsideWidthCss - 12.f, Step);
	int32 Widest = 0;
	float MinL = MAX_flt, MaxR = -MAX_flt;
	TFunction<void(const TSharedRef<SWidget>&)> Walk = [&](const TSharedRef<SWidget>& W)
	{
		if (W->GetType() == FName(TEXT("STextBlock")))
		{
			const STextBlock& T = static_cast<const STextBlock&>(W.Get());
			const int32 Drawn = PersonalUIText::DrawnWidthPx(T.GetText().ToString(), T.GetFont(), Step);
			const float L = W->GetPaintSpaceGeometry().GetAbsolutePosition().X;
			Widest = FMath::Max(Widest, Drawn);
			MinL = FMath::Min(MinL, L);
			MaxR = FMath::Max(MaxR, L + Drawn);
		}
		FChildren* C = W->GetChildren();
		for (int32 I = 0; C && I < C->Num(); ++I)
		{
			Walk(C->GetChildAt(I));
		}
	};
	for (const TSharedPtr<SWidget>& Piece : {NameBox, TextBox})
	{
		if (Piece)
		{
			Walk(Piece.ToSharedRef());
		}
	}
	const bool bInside = MinL >= BoxL - .5f && MaxR <= BoxR + .5f;
	PersonalUIHud::Log(FString::Printf(TEXT("effects description frame %d (engine frame %llu): widest line %d px, box %d px; lines from %.0f to %.0f, box %.0f to %.0f: %s"),
		WatchFrame, uint64(GFrameCounter), Widest, FMath::RoundToInt(BoxR - BoxL), MinL, MaxR, BoxL, BoxR, bInside ? TEXT("inside") : TEXT("OUTSIDE")));
	return Layer;
}

void SPersonalUIEffects::MeasureDescription()
{
	// Automation build 3 step A (gvbz, 2026-12-06): the pieces are made in the tick, which runs inside the frame's paint, after the
	// frame's measure. A text that was never measured has no size, so its centered box put it at the box's middle with no width and
	// its text ran on past the window's right side for that one frame. Measured here, they are centered in the frame that shows them.
	for (const TSharedPtr<SWidget>& Piece : DescriptionPieces)
	{
		if (Piece)
		{
			Piece->SlatePrepass(GetPrepassLayoutScaleMultiplier());
		}
	}
}

FString SPersonalUIEffects::TimeOf(int32 SpellId) const
{
	const FACEActiveEnchantment* E = Shown.Find(SpellId);
	return E ? PersonalUIHud::TimeLeft(*E, Now()) : FString();
}

FText SPersonalUIEffects::TimeTextOf(int32 SpellId) const
{
	// Automation build B tabs: whole minutes only; the row's text is built again only when its minute changes (a whole number compared
	// each paint, no text made in between).
	const FACEActiveEnchantment* E = Shown.Find(SpellId);
	const int32 Minutes = E ? PersonalUIHud::MinutesLeft(*E, Now()) : INDEX_NONE;
	TPair<int32, FText>* Cached = TimeTexts.Find(SpellId);
	if (!Cached || Cached->Key != Minutes)
	{
		Cached = &TimeTexts.Add(SpellId, TPair<int32, FText>(Minutes, FText::FromString(PersonalUIHud::MinutesText(Minutes))));
		++TimeTextBuilds;
	}
	return Cached->Value;
}

void SPersonalUIEffects::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The window's bottom edge gives the content another height.
	const int32 Height = PersonalUIPaint::SizePx(AllottedGeometry).Y;
	if (PersonalUIScale::Step() != BuiltStep)
	{
		if (Height > 0)
		{
			AllottedPx = Height;
		}
		Build();
		return;
	}
	// A new height builds nothing: the pieces move in place.
	SetHeightPx(Height);
	if (PersonalUIHud::SelectedSpell() != BuiltSelected)
	{
		BuildDescription();
	}
	// The pointer resting on a row shows that spell's card (the rows have no tooltip of their own).
	{
		// The row is looked for when the pointer has moved or the list has changed or scrolled, not at each tick.
		const uint32 Revision = HashCombine(GetTypeHash(BuildCount), GetTypeHash(ScrollBox ? FMath::RoundToInt(ScrollBox->GetOffsetPx()) : 0));
		const FVector2D Pointer = FSlateApplication::IsInitialized() ? FVector2D(FSlateApplication::Get().GetCursorPos()) : FVector2D::ZeroVector;
		const int32 Over = RowUnder.Get(Pointer, Revision, [this]
		{
			if (ScrollBox && ScrollBox->IsHovered())
			{
				for (int32 I = 0; I < RowWidgets.Num() && I < Rows.Num(); ++I)
				{
					if (RowWidgets[I] && RowWidgets[I]->IsHovered())
					{
						return Rows[I].SpellId;
					}
				}
			}
			return 0;
		});
		RowRest.Tick(MenuAnchor, Over, InCurrentTime);
	}
	// The list looked at four times a second (stage F run 1: every frame cost the game thread 0.6 ms with 40 spells): built again
	// when it changed (a spell came or went, a name, a time shown or not); the times count down by themselves.
	const double Clock = FPlatformTime::Seconds();
	if (Clock < NextCheck)
	{
		return;
	}
	NextCheck = Clock + 0.25;
	const bool bTimes = PersonalUIHud::ShowTimes();
	const TArray<FACEActiveEnchantment> All = PersonalUIHud::Enchantments();
	Shown.Reset();
	for (const FACEActiveEnchantment& E : PersonalUIHud::Winners(All))
	{
		Shown.Add(E.SpellId, E);
	}
	const TArray<PersonalUIHud::FEffectRow> Now = PersonalUIHud::EffectRows(All, List, [](int32 Id) { return PersonalUIHud::SpellName(Id); }, this->Now(), bTimes);
	TArray<FString> Shape;
	for (const PersonalUIHud::FEffectRow& R : Now)
	{
		Shape.Add(FString::Printf(TEXT("%d|%s|%d"), R.SpellId, *R.Name, R.Time.IsEmpty() ? 0 : 1));
	}
	if (Shape != BuiltShape)
	{
		Build();
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Link status

void SPersonalUILinkStatus::Construct(const FArguments& InArgs)
{
	Build();
}

TSharedPtr<SPersonalUILinkStatus> SPersonalUILinkStatus::FindIn(const TSharedPtr<SWidget>& Content)
{
	return PersonalUIHudWidgetsData::FindType<SPersonalUILinkStatus>(Content, TEXT("SPersonalUILinkStatus"));
}

TSharedPtr<SWidget> SPersonalUILinkStatus::GetPiece(const FString& Name) const
{
	const TSharedPtr<SWidget>* P = Pieces.Find(Name);
	return P ? *P : nullptr;
}

void SPersonalUILinkStatus::Build()
{
	using namespace PersonalUIHudWidgetsData;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	Pieces.Reset();
	TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	const int32 InsideW = Css(330.f, Step);
	Canvas->SetSizePx(FIntPoint(InsideW, Css(291.f, Step)));
	const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
	const int32 TextW = Css(302.f, Step);
	TArray<TSharedPtr<SWidget>> Lines;
	// The texts of the reference: 14 in, 302 wide.
	AddParagraph(*Canvas, Wrap(TEXT("The link indicator shows the connection to the game server."), Body, TextW, Step), Body, PersonalUIText::Ink(),
		FIntPoint(Css(14.f, Step), Css(12.f, Step)), TextW, Step, HAlign_Left, &Lines);
	for (int32 I = 0; I < Lines.Num(); ++I)
	{
		Pieces.Add(FString::Printf(TEXT("info %d"), I), Lines[I]);
	}
	// The three dots (10, padded by 6) at 18, each with its line, its capitals centered on the dot.
	static const TCHAR* Dots[3] = {TEXT("dot_green"), TEXT("dot_yellow"), TEXT("dot_red")};
	static const TCHAR* Labels[3] = {TEXT("Good"), TEXT("No Packets for 5 Seconds"), TEXT("No Packets for 20 Seconds")};
	const int32 LineH = PersonalUIFonts::LineHeightPx(Body, Step);
	for (int32 I = 0; I < 3; ++I)
	{
		const FName Dot = Dots[I];
		const int32 DotY = Css(72.f + 27.f * float(I), Step);
		TSharedRef<SWidget> DotW = SNew(PersonalUIHudWidgetsData::SPersonalUIHudPainted, [Dot](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
		{
			PersonalUIControlsData::PaintImage(Out, Layer, G, Dot, 0, 0, Size.X, Size.Y);
		});
		Canvas->Add(DotW, FIntRect(Css(18.f, Step), DotY, Css(28.f, Step), DotY + Css(10.f, Step)));
		Pieces.Add(FString::Printf(TEXT("dot %d"), I), DotW);
		const int32 Middle = DotY + Css(5.f, Step);
		TSharedRef<SBox> Label = CenteredLine(Txt(Labels[I]), PersonalUIFonts::Font(Body), FSlateColor(PersonalUIText::Ink()), LineH, Step, HAlign_Left);
		Canvas->Add(Label, FIntRect(Css(36.f, Step), Middle - LineH / 2, Css(316.f, Step), Middle - LineH / 2 + LineH));
		Pieces.Add(FString::Printf(TEXT("label %d"), I), Label);
	}
	Lines.Reset();
	AddParagraph(*Canvas, Wrap(TEXT("After about 40 seconds without a packet, the connection is closed."), Body, TextW, Step), Body, PersonalUIText::InkMuted(),
		FIntPoint(Css(14.f, Step), Css(153.f, Step)), TextW, Step, HAlign_Left, &Lines);
	for (int32 I = 0; I < Lines.Num(); ++I)
	{
		Pieces.Add(FString::Printf(TEXT("muted %d"), I), Lines[I]);
	}
	// The line across the inside at 207, then the two value rows (28 high, 8 in), values bold in the value color, right-justified.
	TSharedRef<SWidget> Rule = SNew(SPersonalUIHairline);
	Canvas->Add(Rule, FIntRect(0, Css(207.f, Step), InsideW, Css(207.f, Step) + Css(2.f, Step)));
	Pieces.Add(TEXT("rule"), Rule);
	const FSlateFontInfo ValueFont = PersonalUIFonts::Font(Spec(true, float(PersonalUISizes::TextCss), float(PersonalUISizes::TextLineCss), 0.f));
	struct FRow
	{
		const TCHAR* Label;
		bool bLoss;
	};
	const FRow RowsDef[2] = {{TEXT("Packet Loss, Last 10 Seconds"), true}, {TEXT("Round Trip Ping"), false}};
	for (int32 I = 0; I < 2; ++I)
	{
		const FIntRect R(Css(14.f, Step), Css(221.f + 28.f * float(I), Step), Css(316.f, Step), Css(249.f + 28.f * float(I), Step));
		TSharedRef<SBox> Label = CenteredLine(Txt(RowsDef[I].Label), PersonalUIFonts::Font(Body), FSlateColor(PersonalUIText::Ink()), R.Height(), Step, HAlign_Left);
		Canvas->Add(Label, FIntRect(R.Min.X + Css(8.f, Step), R.Min.Y, R.Max.X - Css(8.f, Step), R.Max.Y));
		const bool bLoss = RowsDef[I].bLoss;
		TSharedRef<SBox> Value = CenteredLine(TAttribute<FText>::CreateLambda([bLoss]
		{
			const PersonalUIHud::FLinkValues V = PersonalUIHud::LinkValues(PersonalUIHud::LinkStatus());
			return FText::FromString(bLoss ? V.Loss : V.Ping);
		}), ValueFont, FSlateColor(ValueColor()), R.Height(), Step, HAlign_Right);
		Canvas->Add(Value, FIntRect(R.Min.X + Css(8.f, Step), R.Min.Y, R.Max.X - Css(8.f, Step), R.Max.Y));
		Pieces.Add(FString::Printf(TEXT("row %d"), I), Label);
		Pieces.Add(FString::Printf(TEXT("value %d"), I), Value);
	}
	ChildSlot[Canvas];
}

void SPersonalUILinkStatus::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (PersonalUIScale::Step() != BuiltStep)
	{
		Build();
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Notices

void SPersonalUINotices::Construct(const FArguments& InArgs)
{
	FixedLines = InArgs._Lines;
	FixedVitals = InArgs._VitalsPx;
	SetVisibility(EVisibility::HitTestInvisible);
}

FSlateFontInfo SPersonalUINotices::Font(int32 Step)
{
	// Bold 17 css px (the reference's notice, 700 17px/24px), a dark edge; the size here is for drawing at one pixel per unit.
	FSlateFontInfo F = PersonalUIFonts::Font(PersonalUIHudWidgetsData::Spec(true, 17.f, 24.f, 0.f));
	F.Size = F.Size * float(Step) / 100.f;
	F.OutlineSettings.OutlineSize = FMath::Max(1, PersonalUISizes::CssPx(1.f, Step));
	F.OutlineSettings.OutlineColor = FLinearColor::Black;
	return F;
}

int32 SPersonalUINotices::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIHudWidgetsData;
	LineRects.Reset();
	const TArray<PersonalUIHud::FNoticeShown> Lines = FixedLines.IsSet() ? FixedLines.GetValue() : PersonalUIHud::Notices().Shown(FPlatformTime::Seconds());
	if (Lines.Num() == 0 || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return LayerId;
	}
	const int32 Step = PersonalUIScale::Step();
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const FIntRect Vitals = FixedVitals.IsSet() ? FixedVitals.GetValue() : PersonalUIHud::RectPx(PersonalUIHud::VitalsId);
	int32 Y = Css(PersonalUIHud::NoticeTopCss(Vitals, Size.X, Step), Step);
	const FSlateFontInfo F = Font(Step);
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const int32 LineH = Css(24.f, Step), Gap = Css(2.f, Step);
	const int32 Wrap = FMath::Min(Size.X, Css(1100.f, Step));
	for (const PersonalUIHud::FNoticeShown& L : Lines)
	{
		// The text as one line (a long notice is cut at the column's width, as the client's box wraps it).
		const FVector2D TextSize = Measure->Measure(L.Text, F, 1.f);
		const int32 W = FMath::Min(FMath::CeilToInt(TextSize.X), Wrap);
		const int32 X = (Size.X - W) / 2;
		const int32 Top = Y + (LineH - FMath::RoundToInt(TextSize.Y)) / 2;
		FSlateDrawElement::MakeText(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, float(X), float(Top), float(W), float(TextSize.Y)), L.Text, F,
			ESlateDrawEffect::None, PersonalUIHud::NoticeColor().CopyWithNewOpacity(L.Opacity));
		LineRects.Add(FIntRect(X, Y, X + W, Y + LineH));
		Y += LineH + Gap;
	}
	return LayerId + 1;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The world hover name

void SPersonalUIWorldTip::Construct(const FArguments& InArgs)
{
	FixedName = InArgs._Name;
	FixedPointer = InArgs._Pointer;
	SetVisibility(EVisibility::HitTestInvisible);
}

void SPersonalUIWorldTip::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FString Name = FixedPointer.IsSet() ? FixedName : PersonalUIHud::HoverName();
	if (Name == ShownName && PersonalUIScale::Step() == ShownStep)
	{
		return;
	}
	ShownName = Name;
	ShownStep = PersonalUIScale::Step();
	Children.Empty();
	Tip.Reset();
	if (!Name.IsEmpty())
	{
		Tip = SNew(SPersonalUIScaler)[SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Name))];
		Children.Add(Tip.ToSharedRef());
	}
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIWorldTip::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	if (!Tip || Children.Num() == 0)
	{
		return;
	}
	const FVector2D Pointer = FixedPointer.IsSet() ? FixedPointer.GetValue()
		: FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCursorPos() : PersonalUIHud::HoverCursor();
	const FVector2D Size = Tip->GetDesiredSize();
	// The pointer is on the desktop; arranging runs in the window's space while painting.
	const FVector2D Local = PersonalUIDesktopSpace::ToLocal(*this, AllottedGeometry, Pointer);
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	// Just past the cursor picture's lower right corner (PersonalUITipPlace), kept on screen without going back under the pointer.
	const FVector2D Offset = PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()) / Scale;
	const FVector2D At = SPersonalUIPopupAnchor::Place(Local + Offset, Size, FSlateRect(FVector2D::ZeroVector, FVector2D(AllottedGeometry.GetLocalSize())), false);
	ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Tip.ToSharedRef(), FVector2f(At), FVector2f(Size)));
}
