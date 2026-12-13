#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUIScale::Units;

namespace PersonalUICharacterPageData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FLinearColor Srgb(uint32 Rgb, float Alpha = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(uint8(Rgb >> 16), uint8(Rgb >> 8), uint8(Rgb)));
		C.A = Alpha;
		return C;
	}

	/** The palette's colors on these pages. */
	FLinearColor InkValue() { return Srgb(0x79D279); }
	FLinearColor Gold400() { return Srgb(0xCAB06D); }
	/** A bonus below 0 (retail draws it red): garnet-300. */
	FLinearColor Lower() { return Srgb(0xB8483C); }

	PersonalUIFonts::FSpec Spec(bool bBold, float Size, float Line, float Spacing)
	{
		PersonalUIFonts::FSpec S;
		S.bBold = bBold;
		S.Css = Size;
		S.LineCss = Line;
		S.SpacingEm = Spacing;
		return S;
	}
	/** The page's text: Regular, the text size (15/21), 0.015em (the palette's body). */
	PersonalUIFonts::FSpec Body() { return PersonalUIFonts::Body(); }
	PersonalUIFonts::FSpec BodyBold() { return Spec(true, float(PersonalUISizes::TextCss), float(PersonalUISizes::TextLineCss), 0.015f); }
	/** The name (bold 17/22, 0.04em) and the box's title (bold 17/22). */
	PersonalUIFonts::FSpec NameSpec() { return Spec(true, 17.f, 22.f, 0.04f); }
	PersonalUIFonts::FSpec TitleSpec() { return Spec(true, 17.f, 22.f, 0.015f); }
	/** The level: bold 46/48. */
	PersonalUIFonts::FSpec LevelSpec() { return Spec(true, 46.f, 48.f, 0.f); }
	/** The gold bar's percentage: bold 12, 0.015em. */
	PersonalUIFonts::FSpec PercentSpec() { return Spec(true, 12.f, 12.f, 0.015f); }
	/** The +10 label: bold 13, no letter spacing. */
	PersonalUIFonts::FSpec TenSpec() { return Spec(true, 13.f, 13.f, 0.f); }

	/**
	 * Attributes and Skills (gvbz, 2026-11-27): the two columns are 0.9 to 1.1 of the body's inner width (872 less 16 at each side
	 * since the thin frame, 2026-11-28) less the 24 css px gap: 367.2 and 448.8 css px. The left column's content stays centered in it.
	 */
	constexpr float ColumnGapCss = 24.f;
	constexpr float LeftWCss = (PersonalUIMenu::InsideWidthCss - 32.f - ColumnGapCss) * 0.45f;
	constexpr float RightXCss = 16.f + LeftWCss + ColumnGapCss;
	constexpr float RightWCss = PersonalUIMenu::InsideWidthCss - 32.f - ColumnGapCss - LeftWCss;
	/** A value row (28 css px since 2026-11-27). */
	constexpr float RowCss = float(PersonalUISizes::ValueRowCss);
	/** Skills (gvbz, 2026-11-28): the box under the list is always 140 css px high and ends on the bottom line; the list ends 14 above it. */
	constexpr float SkillsInsetCss = 140.f, InsetGapCss = 14.f;
	/** Titles: the right column, 300 css px wide at the content area's right. */
	constexpr float RightColumnCss = 300.f;

	/**
	 * A meter piece (an image baked at the card's old width) drawn at another width: its two ends 1:1, the middle stretched, so
	 * the graduation lines stay at their tenths of the bar (2026-11-27: the columns changed the bars' widths, no texture changed).
	 */
	void PaintMeterPiece(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 W, int32 H, int32 Step)
	{
		// The cap: its 2 css px border and 3 css px of its inside.
		PersonalUIControlsData::PaintImageStretched(Out, Layer, G, Piece, 0, 0, W, H, Css(5.f, Step));
	}

	FSlateFontInfo Outlined(const PersonalUIFonts::FSpec& S, float Alpha)
	{
		FSlateFontInfo Font = PersonalUIFonts::Font(S);
		Font.OutlineSettings.OutlineSize = 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, Alpha);
		return Font;
	}

	/** One line of text in a box BoxH pixels high, centered on its capitals (the theme's text rule), aligned as asked. */
	TSharedRef<SBox> CenteredLine(const TAttribute<FText>& Text, const FSlateFontInfo& Font, const TAttribute<FSlateColor>& Color, int32 BoxH, int32 Step,
		EHorizontalAlignment Align = HAlign_Left, float ShadowY = 0.f)
	{
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step, ShadowY);
		TSharedRef<STextBlock> T = SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(Color);
		if (ShadowY > 0.f)
		{
			T->SetShadowOffset(FVector2D(0.f, ShadowY));
			T->SetShadowColorAndOpacity(FLinearColor::Black);
		}
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, Units(Top), 0.f, 0.f)[T];
	}

	/** One line in its CSS line box (the box is the line height; the glyphs half-leaded as CSS places them). */
	TSharedRef<SBox> CssLine(const TAttribute<FText>& Text, const PersonalUIFonts::FSpec& S, const TAttribute<FSlateColor>& Color, int32 Step,
		EHorizontalAlignment Align = HAlign_Left)
	{
		const int32 H = PersonalUIFonts::LineHeightPx(S, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).HeightOverride(Units(H))
			.Padding(0.f, Units(PersonalUIFonts::LineTopPx(H, S, Step)), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(PersonalUIFonts::Font(S)).ColorAndOpacity(Color)
			];
	}

	/** A drawing over the widget's area (no hit test). */
	class SPainted : public SLeafWidget
	{
	public:
		using FPaint = TFunction<void(FSlateWindowElementList&, int32, const FGeometry&, FIntPoint)>;
		SLATE_BEGIN_ARGS(SPainted) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_END_ARGS()
		void Construct(const FArguments&, FPaint InPaint) { Paint = MoveTemp(InPaint); }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer,
			const FWidgetStyle&, bool) const override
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

	FText Txt(const FString& S) { return FText::FromString(S); }

	/** A double click on a title: two clicks on it within half a second. */
	constexpr double DoubleClickSeconds = 0.5;

	FString& LevelTextForTests()
	{
		static FString Text;
		return Text;
	}
}

// The helpers above are used inside each function (a file-wide using would reach the files a unity build puts after this one).

// ---------------------------------------------------------------------------------------------------------------------------
// The raise arrow

void SPersonalUIRaise::Construct(const FArguments& InArgs)
{
	using namespace PersonalUICharacterPageData;
	bTen = InArgs._bTen;
	bAvailable = InArgs._bAvailable;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	SetVisibility(EVisibility::Visible);
	if (!bTen)
	{
		return;
	}
	// The +10 label: centered on the arrow by its ink, on its capitals in the label's box; a text block as every piece's text.
	const int32 Step = PersonalUIScale::Step();
	const FSlateFontInfo Font = Outlined(TenSpec(), 1.f);
	const FIntRect Box = LabelRectPx();
	const PersonalUIText::FInk Ink = PersonalUIText::DrawnInk(TEXT("+10"), Font, Step);
	// The text layout draws an outlined text right of its pen by the outline's width at the step (it keeps room for the outline on
	// the left: 1 px up to 140%, 2 px at 160%), so the label starts that much earlier to sit on the arrow's middle (gvbz,
	// 2026-11-27: within half a pixel at every step).
	const int32 OutlineShift = FMath::Max(1, FMath::RoundToInt(float(Font.OutlineSettings.OutlineSize) * float(Step) / 100.f));
	const int32 X = FMath::RoundToInt(float(Box.Min.X) + float(Box.Width()) / 2.f - float(Ink.Left + Ink.Right) / 2.f) - OutlineShift;
	const int32 Top = PersonalUITextCenter::TextTopPx(float(Box.Min.Y), float(Box.Height()), Font, Step);
	const TWeakPtr<SPersonalUIRaise> Weak = SharedThis(this);
	ChildSlot
	[
		SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Units(X), Units(Top), 0.f, 0.f)
		[
			SAssignNew(Label, STextBlock).Text(Txt(TEXT("+10"))).Font(Font)
			// .ac-raise:disabled: saturate(0) brightness(.6) over the label too.
			.ColorAndOpacity_Lambda([Weak] { const TSharedPtr<SPersonalUIRaise> R = Weak.Pin(); return FSlateColor(!R || R->IsAvailable() ? PersonalUIText::Gold100() : Srgb(0x8D8D8D)); })
			// Held: the label 1 css px down with the arrow.
			.RenderTransform_Lambda([Weak]
			{
				const TSharedPtr<SPersonalUIRaise> R = Weak.Pin();
				const bool bHeld = R && R->IsAvailable() && R->GetLook() == EPersonalUIPressLook::Held;
				return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(0.f, bHeld ? Units(Css(1.f, PersonalUIScale::Step())) : 0.f)));
			})
		]
	];
}

FName SPersonalUIRaise::GetPieceName() const
{
	using namespace PersonalUICharacterPageData;
	if (!IsAvailable())
	{
		return TEXT("raise_disabled");
	}
	switch (GetLook())
	{
	case EPersonalUIPressLook::Hover: return TEXT("raise_hover");
	case EPersonalUIPressLook::Held: return TEXT("raise_held");
	default: return TEXT("raise");
	}
}

FVector2D SPersonalUIRaise::ComputeDesiredSize(float) const
{
	using namespace PersonalUICharacterPageData;
	const int32 Step = PersonalUIScale::Step();
	return FVector2D(Units(Css(30.f, Step)), Units(Css(26.f, Step)));
}

FIntRect SPersonalUIRaise::LabelRectPx() const
{
	using namespace PersonalUICharacterPageData;
	if (!bTen)
	{
		return FIntRect();
	}
	// .ac-raise__label: left and right -6 css px, its bottom 3 css px above the arrow's bottom, line height 1 (13 css px).
	const int32 Step = PersonalUIScale::Step();
	const int32 Bottom = Css(23.f, Step);
	return FIntRect(-Css(6.f, Step), Bottom - Css(13.f, Step), Css(36.f, Step), Bottom);
}

int32 SPersonalUIRaise::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUICharacterPageData;
	const int32 Step = PersonalUIScale::Step();
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const bool bHeld = IsAvailable() && GetLook() == EPersonalUIPressLook::Held;
	const int32 Down = bHeld ? Css(1.f, Step) : 0;
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), 0, Down, Size.X, Size.Y);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// A stat row

void SPersonalUICharacterRow::Construct(const FArguments& InArgs)
{
	using namespace PersonalUICharacterPageData;
	const int32 Step = PersonalUIScale::Step();
	bSelectable = InArgs._bSelectable;
	bBand = InArgs._bBand;
	BandAlpha = InArgs._BandAlpha;
	bSelected = InArgs._bSelected;
	Label = InArgs._Label;
	Value = InArgs._Value;
	Unbuffed = InArgs._Unbuffed;
	OnAct = InArgs._OnClicked;
	OnHover = InArgs._OnHover;
	SetVisibility(EVisibility::Visible);
	const int32 Pad = Css(float(InArgs._PadCss), Step);
	const int32 Icon = InArgs._IconCss > 0 ? Css(float(InArgs._IconCss), Step) : 0;
	const int32 RowH = Css(RowCss, Step);
	const int32 Gap = Css(8.f, Step);
	// Stage E3: another color for the value where one is given (the Contracts page's rows).
	const TAttribute<FSlateColor> ValueColor = InArgs._ValueColor.IsSet() || InArgs._ValueColor.IsBound() ? InArgs._ValueColor : TAttribute<FSlateColor>(FSlateColor(InkValue()));
	TSharedRef<SHorizontalBox> Values = SNew(SHorizontalBox).Visibility(EVisibility::HitTestInvisible);
	const bool bUnbuffed = InArgs._Unbuffed.IsSet() || InArgs._Unbuffed.IsBound();
	if (bUnbuffed)
	{
		// The unbuffed value in brackets (ink, regular), 8 css px before the value, whose box is at least 40 css px wide.
		Values->AddSlot().AutoWidth()[SAssignNew(UnbuffedBox, SBox)[CssLine(Unbuffed, Body(), FSlateColor(PersonalUIText::Ink()), Step)]];
		Values->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(Units(Gap))];
		Values->AddSlot().AutoWidth()[SAssignNew(ValueBox, SBox).MinDesiredWidth(Units(Css(40.f, Step))).HAlign(HAlign_Right)[CssLine(Value, BodyBold(), ValueColor, Step, HAlign_Right)]];
	}
	else
	{
		Values->AddSlot().AutoWidth()[SAssignNew(ValueBox, SBox).HAlign(HAlign_Right)[CssLine(Value, BodyBold(), ValueColor, Step, HAlign_Right)]];
	}
	const int32 TextTop = (RowH - PersonalUIFonts::LineHeightPx(Body(), Step)) / 2;
	const TAttribute<const FSlateBrush*> IconBrush = InArgs._Icon;
	TSharedRef<SOverlay> Overlay = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible);
	int32 LabelLeft = Pad;
	if (Icon > 0)
	{
		// The game's icon (22 css px for attributes and vitals, 20 for skills), centered on the row.
		Overlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Units(Pad), Units((RowH - Icon) / 2), 0.f, 0.f)
		[
			SAssignNew(IconBox, SBox).WidthOverride(Units(Icon)).HeightOverride(Units(Icon))
			[
				SNew(SImage).Image_Lambda([IconBrush] { return IconBrush.Get(nullptr); })
				.Visibility_Lambda([IconBrush] { return IconBrush.Get(nullptr) ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
			]
		];
		LabelLeft = Pad + Icon + Gap;
	}
	Overlay->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Units(LabelLeft), Units(TextTop), 0.f, 0.f)
	[
		SAssignNew(LabelBox, SBox)[CssLine(Label, Body(), FSlateColor(PersonalUIText::Ink()), Step)]
	];
	Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, Units(TextTop), Units(Pad), 0.f)[Values];
	ChildSlot[SNew(SBox).HeightOverride(Units(RowH))[Overlay]];
}

FString SPersonalUICharacterRow::GetLabelText() const
{
	using namespace PersonalUICharacterPageData;
	return Label.Get(FText()).ToString();
}

FString SPersonalUICharacterRow::GetValueText() const
{
	using namespace PersonalUICharacterPageData;
	return Value.Get(FText()).ToString();
}

void SPersonalUICharacterRow::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUICharacterPageData;
	SPersonalUIPressable::OnMouseEnter(MyGeometry, MouseEvent);
	HoverSince = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCurrentTime() : 0.0;
}

void SPersonalUICharacterRow::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	using namespace PersonalUICharacterPageData;
	SPersonalUIPressable::OnMouseLeave(MouseEvent);
	HoverSince = -1.0;
	OnHover.ExecuteIfBound(FVector2D(-1.0, -1.0));
}

void SPersonalUICharacterRow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace PersonalUICharacterPageData;
	SPersonalUIPressable::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The tooltip after half a second of hover, beside the cursor (as the item slots).
	if (HoverSince >= 0.0 && !GetPress().IsHeld() && InCurrentTime - HoverSince > 0.5)
	{
		const int32 Step = PersonalUIScale::Step();
		const FVector2D At = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCursorPos() : FVector2D(AllottedGeometry.GetAbsolutePosition());
		// The one tooltip place: just past the cursor picture's lower right corner (PersonalUITipPlace).
		OnHover.ExecuteIfBound(At + PersonalUITipPlace::OffsetPx(Step));
		HoverSince = -2.0;
	}
}

int32 SPersonalUICharacterRow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUICharacterPageData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	if (bBand)
	{
		// .ac-stat:nth-child(odd): black at BandAlpha (28%; the Character pages' rows 60% since UI fixes, 2026-12-08).
		PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Size.X, Size.Y, FLinearColor(0.f, 0.f, 0.f, BandAlpha));
	}
	if (IsSelected())
	{
		// aria-selected: a 1 css px gold-400 line inside the row's edge.
		const int32 L = FMath::Max(1, Css(1.f, PersonalUIScale::Step()));
		const FLinearColor C = Gold400();
		PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Size.X, L, C);
		PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, Size.Y - L, Size.X, L, C);
		PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, L, L, Size.Y - 2 * L, C);
		PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, Size.X - L, L, L, Size.Y - 2 * L, C);
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The meters

void SPersonalUICharacterMeter::Construct(const FArguments& InArgs)
{
	using namespace PersonalUICharacterPageData;
	bRaise = InArgs._bRaise;
	Share = InArgs._Share;
	LeftText = InArgs._LeftText;
	RightText = InArgs._RightText;
	const int32 Step = PersonalUIScale::Step();
	SetVisibility(EVisibility::HitTestInvisible);
	// The labels sit on the inside (2 css px border), 8 css px in, centered on their capitals.
	const int32 Border = Css(2.f, Step);
	const FIntPoint Size = bRaise ? FIntPoint(Css(430.f, Step), Css(30.f, Step)) : FIntPoint(Css(276.f, Step), Css(24.f, Step));
	const int32 Inside = Size.Y - 2 * Border;
	const int32 In = Css(8.f, Step);
	if (bRaise)
	{
		// .ac-meter__label--lg: the page's text (Regular 15); the cost bold.
		const FSlateFontInfo Left = Outlined(Body(), 0.6f), Right = Outlined(BodyBold(), 0.6f);
		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Units(In), Units(Border), 0.f, 0.f)
			[
				SAssignNew(LeftBox, SBox)[CenteredLine(LeftText, Left, FSlateColor(PersonalUIText::Ink()), Inside, Step, HAlign_Left, 1.f)]
			]
			+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, Units(Border), Units(In), 0.f)
			[
				SAssignNew(RightBox, SBox)[CenteredLine(RightText, Right, FSlateColor(PersonalUIText::Ink()), Inside, Step, HAlign_Right, 1.f)]
			]
		];
	}
	else
	{
		const FSlateFontInfo Font = Outlined(PercentSpec(), 0.6f);
		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Units(In), Units(Border), 0.f, 0.f)
			[
				SAssignNew(LeftBox, SBox)[CenteredLine(LeftText, Font, FSlateColor(PersonalUIText::Ink()), Inside, Step, HAlign_Left, 1.f)]
			]
		];
	}
}

int32 SPersonalUICharacterMeter::FillEndPx(int32 WidthPx) const
{
	using namespace PersonalUICharacterPageData;
	const int32 Border = Css(2.f, PersonalUIScale::Step());
	return Border + FMath::RoundToInt(float(WidthPx - 2 * Border) * GetShare());
}

int32 SPersonalUICharacterMeter::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUICharacterPageData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const FName Empty = bRaise ? FName(TEXT("meter_raise_empty")) : FName(TEXT("meter_xp_empty"));
	const FName Full = bRaise ? FName(TEXT("meter_raise_full")) : FName(TEXT("meter_xp_full"));
	PaintMeterPiece(OutDrawElements, LayerId, AllottedGeometry, Empty, Size.X, Size.Y, PersonalUIScale::Step());
	const float S = GetShare();
	if (S > 0.f)
	{
		// The full piece over it, cut off at the share from the left (a full bar keeps its right border).
		const int32 End = S >= 1.f ? Size.X : FillEndPx(Size.X);
		const FSlateRect Clip(FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(0.0, -8.0) / AllottedGeometry.Scale)),
			FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(double(End), double(Size.Y + 8)) / AllottedGeometry.Scale)));
		OutDrawElements.PushClip(FSlateClippingZone(Clip));
		PaintMeterPiece(OutDrawElements, LayerId + 1, AllottedGeometry, Full, Size.X, Size.Y, PersonalUIScale::Step());
		OutDrawElements.PopClip();
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The page

void SPersonalUICharacterPage::Construct(const FArguments& InArgs)
{
	using namespace PersonalUICharacterPageData;
	WindowId = InArgs._WindowId;
	Page = InArgs._Page;
	SetVisibility(EVisibility::SelfHitTestInvisible);
	Shown = PersonalUICharacter::Current();
	Build();
}

FIntRect SPersonalUICharacterPage::RectCss(float X, float Y, float W, float H) const
{
	using namespace PersonalUICharacterPageData;
	// Each edge rounded from its own css place, as the browser places them.
	return FIntRect(Css(X, Step), Css(Y, Step), Css(X + W, Step), Css(Y + H, Step));
}

void SPersonalUICharacterPage::Build()
{
	using namespace PersonalUICharacterPageData;
	Step = PersonalUIScale::Step();
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Character"));
	const FIntPoint SizePx(Css(PersonalUIMenu::InsideWidthCss, Step), Css(PersonalUIMenu::InsideHeightCss, Step) - PersonalUIMenu::RowsPx(Section, Step));
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(SizePx);
	Area = FPersonalUIPageArea::ForSection(Section, Step);
	BuiltShape.Reset();
	BuiltInsetForm = TEXT("?");
	BuiltTitles.Reset();
	BuiltInfoShape[0].Reset();
	BuiltInfoShape[1].Reset();
	ScrollBoxes.Reset();
	ListCanvases.Reset();
	LeftRows.Reset();
	switch (Page)
	{
	case EPersonalUICharacterPage::Attributes:
	case EPersonalUICharacterPage::Skills:
		// Attributes: the box ends after its last row (BuildStatList sets it from the rows; 320 css px for six attributes and three
		// vitals); Skills: down to 14 above the 140 css px box that ends on the bottom line (428 at the card's size), whatever is
		// selected.
		ListBoxHeightCss = Page == EPersonalUICharacterPage::Attributes ? 320.f : Area.FillTo(16.f) - InsetGapCss - SkillsInsetCss;
		BuildLeftColumn();
		BuildStatList();
		BuildInset();
		break;
	case EPersonalUICharacterPage::Titles:
		BuildTitles();
		break;
	default:
		BuildInformation();
		break;
	}
	ChildSlot
	[
		SAssignNew(TipAnchor, SPersonalUIPopupAnchor)
		[
			Canvas.ToSharedRef()
		]
	];
}

void SPersonalUICharacterPage::Show(const FPersonalUICharacterSnapshot& Snapshot)
{
	using namespace PersonalUICharacterPageData;
	Shown = Snapshot;
	if (Page == EPersonalUICharacterPage::Attributes || Page == EPersonalUICharacterPage::Skills)
	{
		// After-merge build 2: the left column's and the level bar's texts, once per snapshot shown.
		UpdateLeftShown();
		if (ListShape(Shown) != BuiltShape)
		{
			BuildStatList();
		}
		else
		{
			// After-merge build 1 (P8): new numbers on the same list: the rows' texts and the selection again, once.
			UpdateRowsShown();
		}
		if (InsetFormFor(GetSelectedStat()) != BuiltInsetForm)
		{
			BuildInset();
		}
	}
	else if (Page == EPersonalUICharacterPage::Titles)
	{
		TArray<int32> Ids;
		for (const FPersonalUICharacterTitle& T : Shown.Titles)
		{
			Ids.Add(T.Id);
		}
		if (Ids != BuiltTitles)
		{
			BuildTitleList();
		}
	}
	else
	{
		for (int32 I = 0; I < 2; ++I)
		{
			const TArray<FPersonalUICharacterInfoGroup>& Groups = I == 0 ? Shown.InfoLeft : Shown.InfoRight;
			bool bSame = Groups.Num() == BuiltInfoShape[I].Num();
			for (int32 G = 0; bSame && G < Groups.Num(); ++G)
			{
				bSame = Groups[G].Heading == BuiltInfoShape[I][G].Heading && Groups[G].Rows.Num() == BuiltInfoShape[I][G].Rows.Num();
				for (int32 R = 0; bSame && R < Groups[G].Rows.Num(); ++R)
				{
					bSame = Groups[G].Rows[R].Label == BuiltInfoShape[I][G].Rows[R].Label;
				}
			}
			if (!bSame)
			{
				BuildInfoBox(I);
			}
		}
		InfoValues.Reset();
		for (const TArray<FPersonalUICharacterInfoGroup>* Groups : {&Shown.InfoLeft, &Shown.InfoRight})
		{
			for (const FPersonalUICharacterInfoGroup& G : *Groups)
			{
				for (const FPersonalUICharacterInfoRow& R : G.Rows)
				{
					InfoValues.Add(G.Heading + TEXT("|") + R.Label, R.Value);
				}
			}
		}
	}
}

void SPersonalUICharacterPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace PersonalUICharacterPageData;
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (Step != PersonalUIScale::Step())
	{
		Build();
	}
}

// --- Attributes and Skills -------------------------------------------------------------------------------------------------

void SPersonalUICharacterPage::UpdateLeftShown()
{
	using namespace PersonalUICharacterPageData;
	++LeftUpdates;
	const FPersonalUICharacterSnapshot& S = Shown;
	LeftShown.Name = Txt(S.Name);
	LeftShown.Line2 = Txt(S.HeaderLine());
	LeftShown.Line3 = Txt(S.PkStatus);
	LeftShown.Level = Txt(!LevelTextForTests().IsEmpty() ? LevelTextForTests() : S.bValid ? FString::FromInt(S.Level) : FString());
	LeftShown.Rows[0] = Txt(S.bHasLuminance ? PersonalUICharacterModel::Number(S.Luminance) + TEXT(" / ") + PersonalUICharacterModel::Number(S.MaxLuminance)
		: PersonalUICharacterModel::Dash());
	LeftShown.Rows[1] = Txt(S.bValid ? PersonalUICharacterModel::Number(S.TotalXp) : PersonalUICharacterModel::Dash());
	LeftShown.Rows[2] = Txt(!S.bLevelKnown ? PersonalUICharacterModel::Dash() : S.bMaxLevel ? FString(TEXT("Max")) : PersonalUICharacterModel::Number(S.XpToNextLevel));
	LeftShown.LevelShare = S.bLevelKnown ? S.LevelShare : 0.f;
	LeftShown.LevelPercent = Txt(S.bLevelKnown ? FString::Printf(TEXT("%d%%"), S.bMaxLevel ? 100 : FMath::Clamp(FMath::FloorToInt(S.LevelShare * 100.f), 0, 100)) : FString());
}

void SPersonalUICharacterPage::BuildLeftColumn()
{
	using namespace PersonalUICharacterPageData;
	// .ac-panel__body: 16 css px in; the column LeftWCss wide; a 12 css px gap between its parts (MenuCharacter, character_rects.json).
	// After-merge build 2: the texts are worked out once here and on each snapshot shown (UpdateLeftShown); the bindings only read them.
	UpdateLeftShown();
	const TWeakPtr<SPersonalUICharacterPage> Weak = SharedThis(this);
	static const FLeftShown NoLeft;
	auto Left = [Weak]() -> const FLeftShown& { const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin(); return P ? P->LeftShown : NoLeft; };
	const FIntRect NameRect = RectCss(16.f, 16.f, LeftWCss, 22.f);
	NameBox = CenteredLine(TAttribute<FText>::CreateLambda([Left] { return Left().Name; }),
		PersonalUIFonts::Font(NameSpec()), FSlateColor(PersonalUIText::Gold100()), NameRect.Height(), Step, HAlign_Center);
	Canvas->Add(NameBox.ToSharedRef(), NameRect);
	const float LineCss = float(PersonalUISizes::TextLineCss);
	const FIntRect Line2Rect = RectCss(16.f, 38.f, LeftWCss, LineCss), Line3Rect = RectCss(16.f, 38.f + LineCss, LeftWCss, LineCss);
	Line2Box = CenteredLine(TAttribute<FText>::CreateLambda([Left] { return Left().Line2; }),
		PersonalUIFonts::Font(Body()), FSlateColor(PersonalUIText::InkMuted()), Line2Rect.Height(), Step, HAlign_Center);
	Canvas->Add(Line2Box.ToSharedRef(), Line2Rect);
	Line3Box = CenteredLine(TAttribute<FText>::CreateLambda([Left] { return Left().Line3; }),
		PersonalUIFonts::Font(Body()), FSlateColor(PersonalUIText::InkMuted()), Line3Rect.Height(), Step, HAlign_Center);
	Canvas->Add(Line3Box.ToSharedRef(), Line3Rect);
	// The rule 12 css px under the two lines, the level 12 under it.
	const float RuleTop = 38.f + 2.f * LineCss + 12.f;
	Rule = SNew(SPersonalUIRule).bGem(true).WidthCss(FMath::RoundToInt(LeftWCss));
	Canvas->Add(Rule.ToSharedRef(), RectCss(16.f, RuleTop, LeftWCss, 6.f));
	// The level: bold 46/48 in gold-100 with a 2 css px black shadow below (the caption "Character Level" is not shown).
	const FIntRect LevelRect = RectCss(16.f, RuleTop + 18.f, LeftWCss, 48.f);
	LevelBox = CenteredLine(TAttribute<FText>::CreateLambda([Left] { return Left().Level; }),
		PersonalUIFonts::Font(LevelSpec()), FSlateColor(PersonalUIText::Gold100()), LevelRect.Height(), Step, HAlign_Center, float(Css(2.f, Step)));
	Canvas->Add(LevelBox.ToSharedRef(), LevelRect);
	const TCHAR* Labels[3] = {TEXT("Luminance"), TEXT("Total XP"), TEXT("XP to Next Level")};
	for (int32 I = 0; I < 3; ++I)
	{
		TSharedPtr<SPersonalUICharacterRow> Row = SNew(SPersonalUICharacterRow)
			.Label(Txt(Labels[I]))
			.Value_Lambda([Left, I] { return Left().Rows[I]; })
			.Visibility(EVisibility::HitTestInvisible);
		LeftRows.Add(Row);
		Canvas->Add(Row.ToSharedRef(), RectCss(16.f, RuleTop + 78.f + (RowCss + 12.f) * I, LeftWCss, RowCss));
	}
	// The gold bar: margin 0 12 css px; the percentage done of this level.
	LevelMeter = SNew(SPersonalUICharacterMeter)
		.Share_Lambda([Left] { return Left().LevelShare; })
		.LeftText_Lambda([Left] { return Left().LevelPercent; });
	Canvas->Add(LevelMeter.ToSharedRef(), RectCss(28.f, RuleTop + 78.f + 3.f * (RowCss + 12.f), LeftWCss - 24.f, 24.f));
}

TArray<FString> SPersonalUICharacterPage::ListShape(const FPersonalUICharacterSnapshot& S) const
{
	using namespace PersonalUICharacterPageData;
	TArray<FString> Shape;
	if (Page == EPersonalUICharacterPage::Attributes)
	{
		Shape.Add(TEXT("#Attributes"));
		for (const FPersonalUICharacterStat& A : S.Attributes)
		{
			Shape.Add(A.Key());
		}
		Shape.Add(TEXT("#Vitals"));
		for (const FPersonalUICharacterStat& V : S.Vitals)
		{
			Shape.Add(V.Key());
		}
	}
	else
	{
		for (const TPair<EPersonalUISkillGroup, TArray<int32>>& Group : PersonalUICharacterModel::SkillGroups(S))
		{
			Shape.Add(TEXT("#") + PersonalUICharacterModel::GroupName(Group.Key));
			for (const int32 I : Group.Value)
			{
				Shape.Add(S.Skills[I].Key());
			}
		}
	}
	return Shape;
}

void SPersonalUICharacterPage::BuildStatList()
{
	using namespace PersonalUICharacterPageData;
	const TArray<FString> Shape = ListShape(Shown);
	BuiltShape = Shape;
	const TWeakPtr<SPersonalUICharacterPage> Weak = SharedThis(this);
	TSharedPtr<SPersonalUIScrollBox> Old = ScrollBoxes.Num() ? ScrollBoxes[0] : nullptr;
	const float OldOffset = Old ? Old->GetOffsetPx() : 0.f;
	if (Old)
	{
		Canvas->RemoveAll({Old});
	}
	Headings.Reset();
	HeadingTexts.Reset();
	ListRows.Reset();
	RowKeys.Reset();
	ListTips.Reset();
	ScrollBoxes.Reset();
	ListCanvases.Reset();

	// The scroll box: the right column; its bar only while there is something to scroll (gvbz, 2026-11-27). The content is laid out
	// up to the bar and follows the box's whole inside when the bar is hidden (rows, headings and the selected look to the edge).
	const int32 BoxW = Css(RightXCss + RightWCss, Step) - Css(RightXCss, Step);
	const int32 ContentW = BoxW - SPersonalUIScrollbar::ThicknessPx();
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	Content->SetFollowWidth(true);
	ListCanvases.Add(Content);
	const bool bSkills = Page == EPersonalUICharacterPage::Skills;
	float Y = 0.f;
	int32 Child = 0;
	for (const FString& Key : Shape)
	{
		++Child;
		if (Key.StartsWith(TEXT("#")))
		{
			// .ac-heading, margin 10 10 4.
			Y += 10.f;
			const FString Name = Key.RightChop(1);
			TSharedRef<SPersonalUIHeading> Heading = SNew(SPersonalUIHeading).Text(Txt(Name)).WidthCss(FMath::RoundToInt(RightWCss - 34.f));
			Headings.Add(Heading);
			HeadingTexts.Add(Name);
			Content->Add(Heading, FIntRect(Css(10.f, Step), Css(Y, Step), ContentW - Css(10.f, Step), Css(Y + 20.f, Step)));
			Y += 24.f;
			continue;
		}
		const FPersonalUICharacterStat* Stat = Shown.FindStat(Key);
		if (!Stat)
		{
			continue;
		}
		const bool bVital = Stat->Kind == EPersonalUIStatKind::Vital;
		const FString RowKey = Key;
		// After-merge build 1 (P8): the row reads what UpdateRowsShown worked out for it (by its index); no lookup per frame.
		const int32 Index = RowKeys.Num();
		auto Shows = [Weak, Index]() -> const FRowShown* { const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin(); return P && P->RowsShown.IsValidIndex(Index) ? &P->RowsShown[Index] : nullptr; };
		SPersonalUICharacterRow::FArguments Args;
		Args.bSelectable(true)
			.bBand((Child % 2) == 1)
			.BandAlpha(SPersonalUICharacterRow::CharacterBandAlpha)
			.IconCss(bSkills ? 20 : 22)
			.Icon_Lambda([Shows] { const FRowShown* R = Shows(); return R ? R->Icon : nullptr; })
			.Label_Lambda([Shows] { const FRowShown* R = Shows(); return R ? R->Label : FText(); })
			.Value_Lambda([Shows] { const FRowShown* R = Shows(); return R ? R->Value : FText(); })
			.bSelected_Lambda([Weak, Index]
			{
				const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin();
				if (!P)
				{
					return false;
				}
				P->UpdateSelection();
				return P->SelIndex == Index;
			})
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, RowKey] { if (const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin()) P->SelectRow(RowKey); }))
			.OnHover(FOnPersonalUIPoint::CreateLambda([Weak, RowKey](FVector2D At)
			{
				const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin();
				if (!P)
				{
					return;
				}
				const FPersonalUICharacterStat* S = P->Shown.FindStat(RowKey);
				if (At.X < 0.0 || !S)
				{
					P->OpenTip(FString(), At);
					return;
				}
				P->OpenTip(S->Tip, At);
			}));
		if (!bVital)
		{
			Args.Unbuffed_Lambda([Shows] { const FRowShown* R = Shows(); return R ? R->Unbuffed : FText(); });
		}
		TSharedRef<SPersonalUICharacterRow> Row = SArgumentNew(Args, SPersonalUICharacterRow);
		ListRows.Add(Row);
		RowKeys.Add(Key);
		ListTips.Add(Stat->Tip);
		Content->Add(Row, FIntRect(0, Css(Y, Step), ContentW, Css(Y + RowCss, Step)));
		Y += RowCss;
		++RowsBuilt;
	}
	Content->SetSizePx(FIntPoint(ContentW, Css(Y, Step)));
	// Attributes: the box ends after its last row, with no bar (gvbz, 2026-11-27).
	if (Page == EPersonalUICharacterPage::Attributes)
	{
		ListBoxHeightCss = float(FMath::CeilToInt(Y));
	}
	const FIntRect BoxRect = RectCss(RightXCss, 16.f, RightWCss, ListBoxHeightCss);
	TSharedRef<SPersonalUIScrollBox> Box = SNew(SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(RightWCss)).HeightCss(FMath::RoundToInt(ListBoxHeightCss)).StepCss(int32(RowCss))[Content];
	Box->SetViewHeightPx(BoxRect.Height());
	Box->SetOffsetPx(OldOffset);
	ScrollBoxes.Add(Box);
	Canvas->Add(Box, BoxRect);
	// The first row is selected when the page opens, so the box under the list is never empty; kept while the window is open.
	if (PersonalUICharacter::SelectedKey(WindowId, Page).IsEmpty() && RowKeys.Num() > 0)
	{
		PersonalUICharacter::SetSelectedKey(WindowId, Page, RowKeys[0]);
	}
	UpdateRowsShown();
}

void SPersonalUICharacterPage::UpdateRowsShown()
{
	using namespace PersonalUICharacterPageData;
	// Once per change of the snapshot or the list: each row's icon and texts.
	++ListSerial;
	RowsShown.SetNum(RowKeys.Num());
	for (int32 I = 0; I < RowKeys.Num(); ++I)
	{
		using namespace PersonalUICharacterPageData;
		const FPersonalUICharacterStat* S = Shown.FindStat(RowKeys[I]);
		FRowShown& R = RowsShown[I];
		R = FRowShown();
		if (!S)
		{
			continue;
		}
		R.Icon = PersonalUICharacter::IconBrush(S->IconDid);
		R.Label = Txt(S->Name);
		R.Value = Txt(S->Kind == EPersonalUIStatKind::Vital ? PersonalUICharacterModel::Number(S->Current) + TEXT("/") + PersonalUICharacterModel::Number(S->Buffed)
			: PersonalUICharacterModel::Number(S->Buffed));
		R.Unbuffed = Txt(FString::Printf(TEXT("(%s)"), *PersonalUICharacterModel::Number(S->Unbuffed)));
	}
}

void SPersonalUICharacterPage::UpdateSelection() const
{
	using namespace PersonalUICharacterPageData;
	// Looked up again only when the selection, the snapshot or the list changed.
	const uint32 Revision = PersonalUICharacter::SelectionRevision();
	if (SelSerial == ListSerial && SelRevision == Revision)
	{
		return;
	}
	SelSerial = ListSerial;
	SelRevision = Revision;
	const FString Key = PersonalUICharacter::SelectedKey(WindowId, Page);
	SelIndex = Key.IsEmpty() ? INDEX_NONE : RowKeys.IndexOfByKey(Key);
	if (SelIndex == INDEX_NONE && RowKeys.Num() > 0)
	{
		SelIndex = 0;
	}
	SelKey = RowKeys.IsValidIndex(SelIndex) ? RowKeys[SelIndex] : FString();
	SelStat = SelKey.IsEmpty() ? nullptr : Shown.FindStat(SelKey);
	UpdateInsetShown();
}

void SPersonalUICharacterPage::UpdateInsetShown() const
{
	using namespace PersonalUICharacterPageData;
	// Fixes after build 1: the Skills box's texts and arrows, once per change of the selection or the numbers (the bindings formatted
	// them on every frame).
	++InsetUpdates;
	InsetShown = FInsetShown();
	InsetShown.BonusColor = FSlateColor(InkValue());
	InsetShown.Credits = Txt(PersonalUICharacterModel::Number(Shown.SkillCredits));
	InsetShown.Unassigned = Txt(PersonalUICharacterModel::Number(Shown.Unassigned));
	const FPersonalUICharacterStat* S = SelStat;
	if (!S)
	{
		return;
	}
	if (!S->IsRaisedWithXp())
	{
		InsetShown.Title = Txt(S->Name);
	}
	else
	{
		InsetShown.Title = Txt(S->Kind == EPersonalUIStatKind::Vital ? FString::Printf(TEXT("%s: %s/%s"), *S->Name, *PersonalUICharacterModel::Number(S->Current), *PersonalUICharacterModel::Number(S->Buffed))
			: FString::Printf(TEXT("%s: %s"), *S->Name, *PersonalUICharacterModel::Number(S->Buffed)));
	}
	InsetShown.Bonus = Txt(S->IsRaisedWithXp() && S->Bonus() != 0 ? FString::Printf(TEXT("(%+d)"), S->Bonus()) : FString());
	InsetShown.BonusColor = FSlateColor(S->Bonus() < 0 ? Lower() : InkValue());
	InsetShown.RaiseShare = PersonalUICharacterModel::RaiseShare(*S, Shown.Unassigned);
	// At the maximum the bar is full and shows no cost.
	InsetShown.RaiseCost = Txt(S->bAtMax || !S->bCostKnown ? FString() : PersonalUICharacterModel::Number(S->NextCost));
	InsetShown.TrainCost = Txt(S->TrainCost > 0 ? PersonalUICharacterModel::Number(S->TrainCost) : PersonalUICharacterModel::Dash());
	InsetShown.bCanOne = PersonalUICharacterModel::PlanRaise(*S, Shown.Unassigned, 1).bCan;
	InsetShown.bCanTen = PersonalUICharacterModel::PlanRaise(*S, Shown.Unassigned, 10).bCan;
	InsetShown.bCanTrain = PersonalUICharacterModel::CanTrain(*S, Shown.SkillCredits);
}

const SPersonalUICharacterPage::FInsetShown& SPersonalUICharacterPage::GetInsetShown() const
{
	UpdateSelection();
	return InsetShown;
}

FString SPersonalUICharacterPage::GetSelectedKey() const
{
	using namespace PersonalUICharacterPageData;
	UpdateSelection();
	return SelKey;
}

const FPersonalUICharacterStat* SPersonalUICharacterPage::GetSelectedStat() const
{
	using namespace PersonalUICharacterPageData;
	UpdateSelection();
	return SelStat;
}

TSharedPtr<SPersonalUICharacterRow> SPersonalUICharacterPage::GetRow(const FString& Key) const
{
	using namespace PersonalUICharacterPageData;
	const int32 I = RowKeys.IndexOfByKey(Key);
	return ListRows.IsValidIndex(I) ? ListRows[I] : nullptr;
}

void SPersonalUICharacterPage::SelectRow(const FString& Key)
{
	using namespace PersonalUICharacterPageData;
	PersonalUICharacter::SetSelectedKey(WindowId, Page, Key);
	if (InsetFormFor(GetSelectedStat()) != BuiltInsetForm)
	{
		BuildInset();
	}
}

FString SPersonalUICharacterPage::InsetFormFor(const FPersonalUICharacterStat* Stat) const
{
	using namespace PersonalUICharacterPageData;
	if (!Stat)
	{
		return FString();
	}
	if (Stat->IsRaisedWithXp())
	{
		return TEXT("trained");
	}
	// A skill not usable untrained is trained like any untrained skill: the same form, with the credits and the arrow.
	return Stat->Group == EPersonalUISkillGroup::Untrained || Stat->Group == EPersonalUISkillGroup::Unusable ? TEXT("untrained") : TEXT("unusable");
}

void SPersonalUICharacterPage::BuildInset()
{
	using namespace PersonalUICharacterPageData;
	const FString Form = InsetFormFor(GetSelectedStat());
	BuiltInsetForm = Form;
	InsetForm = Form;
	// Remove the old inset's pieces.
	TArray<TSharedPtr<SWidget>> OldPieces = {Inset, InsetTitle, InsetBonus, RaiseMeter, RaiseTen, RaiseOne, Train};
	for (const TSharedPtr<SPersonalUICharacterRow>& Row : InsetRows)
	{
		OldPieces.Add(Row);
	}
	if (Canvas)
	{
		Canvas->RemoveAll(OldPieces);
	}
	Inset.Reset();
	InsetTitle.Reset();
	InsetBonus.Reset();
	InsetRows.Reset();
	RaiseMeter.Reset();
	RaiseTen.Reset();
	RaiseOne.Reset();
	Train.Reset();
	if (Form.IsEmpty())
	{
		return;
	}
	const TWeakPtr<SPersonalUICharacterPage> Weak = SharedThis(this);
	// Fixes after build 1: the bindings read what UpdateInsetShown worked out (on a change of the selection or the numbers).
	static const FInsetShown NoInset;
	auto Shows = [Weak]() -> const FInsetShown& { const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin(); return P ? P->GetInsetShown() : NoInset; };
	// .ac-inset: under the list with a 14 css px gap; padding 10 12; two columns (the rest, 44 css px for the arrows), gaps 4 and 14.
	// 2026-11-27: the column's width; rows of 28 css px with 4 between (trained 140 high, untrained 106).
	// 2026-11-28 (gvbz): on Skills the box is always 140 high and ends on the bottom line, whatever is selected.
	const float X = RightXCss, Top = 16.f + ListBoxHeightCss + InsetGapCss;
	const float RowW = RightWCss - 82.f;
	const float H = Page == EPersonalUICharacterPage::Skills ? Area.FillTo(Top)
		: Form == TEXT("trained") ? 70.f + 2.f * RowCss + 4.f + 10.f : Form == TEXT("untrained") ? 36.f + 2.f * RowCss + 4.f + 10.f : 42.f;
	InsetRect = RectCss(X, Top, RightWCss, H);
	Inset = SNew(SPainted, [](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		PersonalUIControlsData::PaintBox(Out, Layer, G, TEXT("inset"), 0, 0, Size.X, Size.Y);
	});
	Canvas->Add(Inset.ToSharedRef(), InsetRect);

	// The title: the name and value (bold 17/22, gold-100), then the bonus from buffs in green (garnet when below 0).
	const PersonalUIFonts::FSpec Title = TitleSpec();
	const FSlateFontInfo TitleFont = PersonalUIFonts::Font(Title);
	const FIntRect TitleRect = RectCss(X + 12.f, Top + 10.f, RowW, 22.f);
	TSharedPtr<SBox> BonusBox;
	TSharedRef<SHorizontalBox> TitleRow = SNew(SHorizontalBox).Visibility(EVisibility::HitTestInvisible)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			CenteredLine(TAttribute<FText>::CreateLambda([Shows] { return Shows().Title; }), TitleFont, FSlateColor(PersonalUIText::Gold100()), TitleRect.Height(), Step)
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(Units(PersonalUIFonts::WidthPx(TEXT(" "), Title, Step)), 0.f, 0.f, 0.f)
		[
			SAssignNew(BonusBox, SBox)
			[
				CenteredLine(TAttribute<FText>::CreateLambda([Shows] { return Shows().Bonus; }), TitleFont,
					TAttribute<FSlateColor>::CreateLambda([Shows] { return Shows().BonusColor; }), TitleRect.Height(), Step)
			]
		];
	InsetTitle = TitleRow;
	InsetBonus = BonusBox;
	Canvas->Add(TitleRow, TitleRect);

	auto AddRow = [&](float RowTop, const TCHAR* Label, TFunction<FText()> Value)
	{
		TSharedRef<SPersonalUICharacterRow> Row = SNew(SPersonalUICharacterRow).PadCss(0).Label(Txt(Label))
			.Value_Lambda([Value] { return Value(); })
			.Visibility(EVisibility::HitTestInvisible);
		InsetRows.Add(Row);
		Canvas->Add(Row, RectCss(X + 12.f, RowTop, RowW, RowCss));
	};
	// The arrows' column: 44 css px after a 14 gap; the arrow (30 by 26) centered in it and on its row.
	const float ArrowX = X + 12.f + RowW + 14.f + 7.f;
	const float OnRow = (RowCss - 26.f) / 2.f;
	// After-merge build 1 (P8): the selection's key as looked up on its change (not made again from the stat every frame).
	auto Key = [Weak] { const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin(); return P ? P->GetSelectedKey() : FString(); };
	auto Credits = [Shows] { return Shows().Credits; };
	if (Form == TEXT("trained"))
	{
		RaiseMeter = SNew(SPersonalUICharacterMeter).bRaise(true)
			.Share_Lambda([Shows] { return Shows().RaiseShare; })
			.LeftText(Txt(TEXT("XP to Raise")))
			.RightText_Lambda([Shows] { return Shows().RaiseCost; });
		Canvas->Add(RaiseMeter.ToSharedRef(), RectCss(X + 12.f, Top + 36.f, RowW, 30.f));
		RaiseTen = SNew(SPersonalUIRaise).bTen(true).bAvailable_Lambda([Shows] { return Shows().bCanTen; })
			.OnClicked(FSimpleDelegate::CreateLambda([Key] { PersonalUICharacter::Raise(Key(), 10, TEXT("click")); }));
		Canvas->Add(RaiseTen.ToSharedRef(), RectCss(ArrowX, Top + 38.f, 30.f, 26.f));
		AddRow(Top + 70.f, TEXT("Unassigned Experience"), [Shows] { return Shows().Unassigned; });
		RaiseOne = SNew(SPersonalUIRaise).bAvailable_Lambda([Shows] { return Shows().bCanOne; })
			.OnClicked(FSimpleDelegate::CreateLambda([Key] { PersonalUICharacter::Raise(Key(), 1, TEXT("click")); }));
		Canvas->Add(RaiseOne.ToSharedRef(), RectCss(ArrowX, Top + 70.f + OnRow, 30.f, 26.f));
		AddRow(Top + 70.f + RowCss + 4.f, TEXT("Skill Credits Available"), Credits);
	}
	else if (Form == TEXT("untrained"))
	{
		AddRow(Top + 36.f, TEXT("Skill Credits to Train"), [Shows] { return Shows().TrainCost; });
		Train = SNew(SPersonalUIRaise)
			.bAvailable_Lambda([Shows, Key]
			{
				// What can change without the numbers (an answer awaited, the question open) is asked here; both are cheap.
				return Shows().bCanTrain && !PersonalUICharacter::IsPending(Key()) && !PersonalUICharacter::IsQuestionOpen();
			})
			.OnClicked(FSimpleDelegate::CreateLambda([Key] { PersonalUICharacter::AskTrain(Key(), TEXT("click")); }));
		Canvas->Add(Train.ToSharedRef(), RectCss(ArrowX, Top + 36.f + OnRow, 30.f, 26.f));
		AddRow(Top + 36.f + RowCss + 4.f, TEXT("Skill Credits Available"), Credits);
	}
}

// --- Titles ----------------------------------------------------------------------------------------------------------------

void SPersonalUICharacterPage::BuildTitles()
{
	using namespace PersonalUICharacterPageData;
	// MenuTitles: two columns (the rest, 300 css px) with a 24 gap. Left: the heading, 8 css px, the list's scroll box (to the bottom
	// line). Right: the heading, 12 css px, the title (padding 0 12), 12 + 8 css px, the button (padding 0 12, the column's width).
	// 2026-11-28: the list takes the content area's width less the right column and the gap (516 css px at the card's size).
	const float RightX = Area.Right() - RightColumnCss, ListW = RightX - 24.f - Area.Left();
	TSharedRef<SPersonalUIHeading> Left = SNew(SPersonalUIHeading).Text(Txt(TEXT("All Available Titles"))).WidthCss(FMath::RoundToInt(ListW));
	Headings.Reset();
	HeadingTexts.Reset();
	Headings.Add(Left);
	HeadingTexts.Add(TEXT("All Available Titles"));
	Canvas->Add(Left, RectCss(16.f, 16.f, ListW, 20.f));
	TSharedRef<SPersonalUIHeading> Right = SNew(SPersonalUIHeading).Text(Txt(TEXT("Current Display Title"))).WidthCss(300);
	Headings.Add(Right);
	HeadingTexts.Add(TEXT("Current Display Title"));
	Canvas->Add(Right, RectCss(RightX, 16.f, RightColumnCss, 20.f));
	const TWeakPtr<SPersonalUICharacterPage> Weak = SharedThis(this);
	const FIntRect TitleRect = RectCss(RightX + 12.f, 48.f, 276.f, 22.f);
	CurrentTitleBox = CenteredLine(TAttribute<FText>::CreateLambda([Weak] { const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin(); return Txt(P ? P->GetCurrentTitleText() : FString()); }),
		PersonalUIFonts::Font(TitleSpec()), FSlateColor(PersonalUIText::Gold100()), TitleRect.Height(), Step);
	Canvas->Add(CurrentTitleBox.ToSharedRef(), TitleRect);
	SetButton = SNew(SPersonalUIButton).Text(Txt(TEXT("Set as Display Title")))
		.IsEnabled_Lambda([Weak] { const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin(); return P && P->IsSetAvailable(); })
		.OnClicked(FSimpleDelegate::CreateLambda([Weak]
		{
			if (const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin())
			{
				PersonalUICharacter::SetDisplayTitle(P->GetSelectedTitle(), TEXT("button"));
			}
		}));
	Canvas->Add(SetButton.ToSharedRef(), RectCss(RightX + 12.f, 90.f, 276.f, 32.f));
	BuildTitleList();
}

void SPersonalUICharacterPage::BuildTitleList()
{
	using namespace PersonalUICharacterPageData;
	TSharedPtr<SPersonalUIScrollBox> Old = ScrollBoxes.Num() ? ScrollBoxes[0] : nullptr;
	const float OldOffset = Old ? Old->GetOffsetPx() : 0.f;
	if (Old)
	{
		Canvas->RemoveAll({Old});
	}
	ScrollBoxes.Reset();
	TitleRows.Reset();
	TitleIds.Reset();
	BuiltTitles.Reset();
	const TWeakPtr<SPersonalUICharacterPage> Weak = SharedThis(this);
	// The list fills its column down to the bottom line (516 by 554 css px at the card's size).
	const float ListW = Area.Right() - RightColumnCss - 24.f - Area.Left();
	const FIntRect BoxRect = RectCss(16.f, 44.f, ListW, Area.FillTo(44.f));
	const int32 ContentW = BoxRect.Width() - SPersonalUIScrollbar::ThicknessPx();
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	Content->SetFollowWidth(true);
	int32 Y = 0;
	const int32 RowH = Css(32.f, Step);
	for (int32 I = 0; I < Shown.Titles.Num(); ++I)
	{
		const int32 Id = Shown.Titles[I].Id;
		BuiltTitles.Add(Id);
		TitleIds.Add(Id);
		TSharedRef<SPersonalUIListRow> Row = SNew(SPersonalUIListRow).Text(Txt(Shown.Titles[I].Name))
			.bSelected_Lambda([Weak, Id] { const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin(); return P && P->GetSelectedTitle() == Id; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, Id]
			{
				if (const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin())
				{
					P->SelectTitleRow(Id, false);
				}
			}));
		TitleRows.Add(Row);
		Content->Add(Row, FIntRect(0, Css(32.f * I, Step), ContentW, Css(32.f * (I + 1), Step)));
		Y = Css(32.f * (I + 1), Step);
		++RowsBuilt;
	}
	(void)RowH;
	Content->SetSizePx(FIntPoint(ContentW, Y));
	TSharedRef<SPersonalUIScrollBox> Box = SNew(SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(ListW)).HeightCss(FMath::RoundToInt(Area.FillTo(44.f))).StepCss(32)[Content];
	Box->SetViewHeightPx(BoxRect.Height());
	Box->SetOffsetPx(OldOffset);
	ScrollBoxes.Add(Box);
	Canvas->Add(Box, BoxRect);
}

int32 SPersonalUICharacterPage::GetSelectedTitle() const
{
	using namespace PersonalUICharacterPageData;
	const int32 Selected = PersonalUICharacter::SelectedTitle(WindowId);
	for (const FPersonalUICharacterTitle& T : Shown.Titles)
	{
		if (T.Id == Selected)
		{
			return Selected;
		}
	}
	// Nothing clicked yet: the display title, as retail's Titles page.
	return Shown.DisplayTitle;
}

FString SPersonalUICharacterPage::GetCurrentTitleText() const
{
	using namespace PersonalUICharacterPageData;
	return Shown.DisplayTitleName();
}

bool SPersonalUICharacterPage::IsSetAvailable() const
{
	using namespace PersonalUICharacterPageData;
	const int32 Selected = GetSelectedTitle();
	return Selected != 0 && Selected != Shown.DisplayTitle && !PersonalUICharacter::IsPending(FString::Printf(TEXT("title:%d"), Selected));
}

void SPersonalUICharacterPage::SelectTitleRow(int32 TitleId, bool bDouble)
{
	using namespace PersonalUICharacterPageData;
	// A double click (two clicks on the same title within half a second) makes it the display title, as the button does.
	static double LastClick = -10.0;
	static int32 LastTitle = 0;
	const double Now = FPlatformTime::Seconds();
	const bool bSecond = bDouble || (TitleId == LastTitle && Now - LastClick <= DoubleClickSeconds);
	PersonalUICharacter::SetSelectedTitle(WindowId, TitleId);
	LastClick = bSecond ? -10.0 : Now;
	LastTitle = TitleId;
	if (bSecond && TitleId != Shown.DisplayTitle)
	{
		PersonalUICharacter::SetDisplayTitle(TitleId, TEXT("double click"));
	}
}

// --- Information -----------------------------------------------------------------------------------------------------------

void SPersonalUICharacterPage::BuildInformation()
{
	using namespace PersonalUICharacterPageData;
	Headings.Reset();
	HeadingTexts.Reset();
	ListRows.Reset();
	ScrollBoxes.SetNum(2);
	ListCanvases.SetNum(2);
	BuildInfoBox(0);
	BuildInfoBox(1);
}

void SPersonalUICharacterPage::BuildInfoBox(int32 Index)
{
	using namespace PersonalUICharacterPageData;
	// MenuCharacterInfo: two scroll boxes (1fr and 1.25fr of the content area's width, a 24 gap), both down to the bottom line
	// (582 css px at the card's size). Inside: padding 10 10 0; each group a grid with a 2 css px gap: the heading (margin-bottom
	// 4), its rows (26), 14 css px after the group.
	const float LeftW = (Area.Width() - 24.f) / 2.25f;
	const float X = Index == 0 ? 16.f : 16.f + LeftW + 24.f;
	const float BoxH = Area.FillTo(16.f);
	const FIntRect BoxRect = Index == 0 ? RectCss(16.f, 16.f, LeftW, BoxH)
		: FIntRect(Css(16.f + LeftW, Step) + Css(24.f, Step), Css(16.f, Step), Css(Area.Right(), Step), Css(Area.Bottom(), Step));
	const TArray<FPersonalUICharacterInfoGroup>& Groups = Index == 0 ? Shown.InfoLeft : Shown.InfoRight;
	BuiltInfoShape[Index] = Groups;
	if (ScrollBoxes.IsValidIndex(Index) && ScrollBoxes[Index])
	{
		Canvas->RemoveAll({ScrollBoxes[Index]});
	}
	// Forget this box's pieces (the other box's stay).
	TArray<TSharedPtr<SPersonalUIHeading>> KeptHeadings;
	TArray<FString> KeptTexts;
	TArray<TSharedPtr<SPersonalUICharacterRow>> KeptRows;
	TArray<FString> KeptKeys, KeptTips;
	for (int32 I = 0; I < RowKeys.Num(); ++I)
	{
		if (!RowKeys[I].StartsWith(FString::Printf(TEXT("%d|"), Index)))
		{
			KeptRows.Add(ListRows[I]);
			KeptKeys.Add(RowKeys[I]);
			KeptTips.Add(ListTips.IsValidIndex(I) ? ListTips[I] : FString());
		}
	}
	for (int32 I = 0; I < Headings.Num(); ++I)
	{
		if (!HeadingTexts[I].StartsWith(FString::Printf(TEXT("%d|"), Index)))
		{
			KeptHeadings.Add(Headings[I]);
			KeptTexts.Add(HeadingTexts[I]);
		}
	}
	const int32 ContentW = BoxRect.Width() - SPersonalUIScrollbar::ThicknessPx();
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	Content->SetFollowWidth(true);
	const TWeakPtr<SPersonalUICharacterPage> Weak = SharedThis(this);
	TArray<TSharedPtr<SPersonalUIHeading>> NewHeadings;
	TArray<FString> NewTexts;
	TArray<TSharedPtr<SPersonalUICharacterRow>> NewRows;
	TArray<FString> NewKeys;
	float Y = 10.f;
	for (const FPersonalUICharacterInfoGroup& Group : Groups)
	{
		TSharedRef<SPersonalUIHeading> Heading = SNew(SPersonalUIHeading).Text(Txt(Group.Heading)).WidthCss(300);
		NewHeadings.Add(Heading);
		NewTexts.Add(FString::Printf(TEXT("%d|%s"), Index, *Group.Heading));
		Content->Add(Heading, FIntRect(Css(10.f, Step), Css(Y, Step), ContentW - Css(10.f, Step), Css(Y + 20.f, Step)));
		Y += 20.f + 4.f + 2.f;
		for (int32 R = 0; R < Group.Rows.Num(); ++R)
		{
			const FString ValueKey = Group.Heading + TEXT("|") + Group.Rows[R].Label;
			TSharedRef<SPersonalUICharacterRow> Row = SNew(SPersonalUICharacterRow)
				.bBand((R % 2) == 1)
				.BandAlpha(SPersonalUICharacterRow::CharacterBandAlpha)
				.Label(Txt(Group.Rows[R].Label))
				.Value_Lambda([Weak, ValueKey] { const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin(); return Txt(P ? P->InfoValues.FindRef(ValueKey) : FString()); })
				.Visibility(EVisibility::HitTestInvisible);
			NewRows.Add(Row);
			NewKeys.Add(FString::Printf(TEXT("%d|%s"), Index, *ValueKey));
			InfoValues.Add(ValueKey, Group.Rows[R].Value);
			Content->Add(Row, FIntRect(Css(10.f, Step), Css(Y, Step), ContentW - Css(10.f, Step), Css(Y + RowCss, Step)));
			Y += RowCss + (R + 1 < Group.Rows.Num() ? 2.f : 0.f);
			++RowsBuilt;
		}
		Y += 14.f;
	}
	Content->SetSizePx(FIntPoint(ContentW, Css(Y, Step)));
	TSharedRef<SPersonalUIScrollBox> Box = SNew(SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(Index == 0 ? LeftW : Area.Width() - LeftW - 24.f)).HeightCss(FMath::RoundToInt(BoxH)).StepCss(28)[Content];
	Box->SetViewHeightPx(BoxRect.Height());
	if (ScrollBoxes.IsValidIndex(Index) && ScrollBoxes[Index])
	{
		Box->SetOffsetPx(ScrollBoxes[Index]->GetOffsetPx());
	}
	ScrollBoxes.SetNum(2);
	ListCanvases.SetNum(2);
	ScrollBoxes[Index] = Box;
	ListCanvases[Index] = Content;
	Canvas->Add(Box, BoxRect);
	// The pieces in order: the left box's, then the right box's.
	Headings.Reset();
	HeadingTexts.Reset();
	ListRows.Reset();
	RowKeys.Reset();
	ListTips.Reset();
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const bool bNew = Pass == Index;
		const TArray<TSharedPtr<SPersonalUIHeading>>& H = bNew ? NewHeadings : KeptHeadings;
		const TArray<FString>& T = bNew ? NewTexts : KeptTexts;
		const TArray<TSharedPtr<SPersonalUICharacterRow>>& Rw = bNew ? NewRows : KeptRows;
		const TArray<FString>& K = bNew ? NewKeys : KeptKeys;
		Headings.Append(H);
		HeadingTexts.Append(T);
		ListRows.Append(Rw);
		RowKeys.Append(K);
		for (int32 I = 0; I < Rw.Num(); ++I)
		{
			ListTips.Add(FString());
		}
	}
	(void)X;
}

FString SPersonalUICharacterPage::GetInfoValue(const FString& Label) const
{
	using namespace PersonalUICharacterPageData;
	for (const TPair<FString, FString>& Pair : InfoValues)
	{
		FString Heading, RowLabel;
		if (Pair.Key.Split(TEXT("|"), &Heading, &RowLabel) && (RowLabel == Label || Pair.Key == Label))
		{
			return Pair.Value;
		}
	}
	return FString();
}

void SPersonalUICharacterPage::SetLevelTextForTests(const FString& Text)
{
	using namespace PersonalUICharacterPageData;
	LevelTextForTests() = Text;
}

// --- Tooltips --------------------------------------------------------------------------------------------------------------

FString SPersonalUICharacterPage::TipFor(const TSharedPtr<SPersonalUICharacterRow>& Row) const
{
	using namespace PersonalUICharacterPageData;
	const int32 I = ListRows.IndexOfByKey(Row);
	if (I == INDEX_NONE || !RowKeys.IsValidIndex(I))
	{
		return FString();
	}
	if (const FPersonalUICharacterStat* S = Shown.FindStat(RowKeys[I]))
	{
		return S->Tip;
	}
	return ListTips.IsValidIndex(I) ? ListTips[I] : FString();
}

void SPersonalUICharacterPage::OpenTip(const FString& Text, FVector2D AbsoluteAt)
{
	using namespace PersonalUICharacterPageData;
	if (!TipAnchor)
	{
		return;
	}
	if (Text.IsEmpty() || AbsoluteAt.X < 0.0)
	{
		if (TipAnchor->IsOpen() && !TipAnchor->IsMenuOpen())
		{
			TipAnchor->Close();
		}
		return;
	}
	// The palette's one-line plate for a stat's description (Tooltip card), wrapped when longer.
	TipAnchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(Txt(Text)), AbsoluteAt, false);
}

bool SPersonalUICharacterPage::ShowTipFor(const TSharedPtr<SPersonalUICharacterRow>& Row)
{
	using namespace PersonalUICharacterPageData;
	const FString Text = TipFor(Row);
	if (!Row || Text.IsEmpty())
	{
		return false;
	}
	const FGeometry& G = Row->GetPaintSpaceGeometry();
	OpenTip(Text, FVector2D(G.GetAbsolutePosition()) + FVector2D(Css(12.f, Step), G.GetAbsoluteSize().Y + Css(4.f, Step)));
	return true;
}
