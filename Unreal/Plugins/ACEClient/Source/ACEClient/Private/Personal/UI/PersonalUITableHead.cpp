#include "Personal/UI/PersonalUITableHead.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Brushes/SlateColorBrush.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUITableHeadData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FLinearColor Srgb(uint32 Rgb)
	{
		return FLinearColor::FromSRGBColor(FColor(uint8(Rgb >> 16), uint8(Rgb >> 8), uint8(Rgb)));
	}

	/** The head row's look, painted under its texts. */
	class SHeadLook : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHeadLook) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_END_ARGS()
		void Construct(const FArguments&, bool bInGround) { bGround = bInGround; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer,
			const FWidgetStyle&, bool) const override
		{
			PersonalUITableHead::Paint(Out, Layer, G, PersonalUIPaint::SizePx(G), bGround);
			return Layer + 1;
		}
	private:
		bool bGround = false;
	};
}

float PersonalUITableHead::HeightCss()
{
	return float(PersonalUISizes::TextLineCss) + 8.f;
}

FLinearColor PersonalUITableHead::Ground()
{
	using namespace PersonalUITableHeadData;
	return Srgb(0x070708);
}

FLinearColor PersonalUITableHead::TextColor()
{
	using namespace PersonalUITableHeadData;
	return Srgb(0xCAB06D);
}

int32 PersonalUITableHead::LinePx(int32 Step)
{
	return PersonalUISizes::Px(PersonalUISizes::ESize::Outline, Step);
}

void PersonalUITableHead::Paint(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, FIntPoint Size, bool bGround)
{
	static const FSlateColorBrush White(FLinearColor::White);
	const int32 Line = FMath::Min(Size.Y, LinePx(PersonalUIScale::Step()));
	if (bGround && Size.Y > Line)
	{
		FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(Geometry, 0.f, 0.f, float(Size.X), float(Size.Y - Line)), &White, ESlateDrawEffect::None, Ground());
	}
	FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(Geometry, 0.f, float(Size.Y - Line), float(Size.X), float(Line)), &White, ESlateDrawEffect::None,
		PersonalUIPaint::ThinLine());
}

TSharedRef<SWidget> PersonalUITableHead::Make(TConstArrayView<FPersonalUITableColumn> Columns, int32 WidthPx, bool bRows, int32 Step,
	TArray<TSharedPtr<SWidget>>& OutTexts, TFunction<TSharedRef<SWidget>(int32 Column, const TSharedRef<SWidget>& Cell)> WrapCell)
{
	using namespace PersonalUITableHeadData;
	using PersonalUIScale::Units;
	PersonalUIFonts::FSpec Spec = PersonalUIFonts::Body();
	Spec.bBold = true;
	Spec.SpacingEm = 0.04f;
	const FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
	const int32 HeadH = Css(HeightCss(), Step);
	const int32 LineTop = Css(4.f, Step), LineH = Css(HeightCss() - 4.f, Step) - Css(4.f, Step);
	TSharedRef<SOverlay> Head = SNew(SOverlay).Visibility(WrapCell ? EVisibility::SelfHitTestInvisible : EVisibility::HitTestInvisible);
	Head->AddSlot()[SNew(SHeadLook, bRows)];
	for (int32 Col = 0; Col < Columns.Num(); ++Col)
	{
		const FPersonalUITableColumn& C = Columns[Col];
		const int32 Left = Css(C.LeftCss, Step), Right = FMath::Min(WidthPx, Css(C.RightCss, Step));
		const int32 TextL = Css(C.LeftCss + 8.f, Step), TextW = FMath::Max(0, Css(C.RightCss - 8.f, Step) - TextL);
		// One line on its capitals in the line's box (the theme's text rule).
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(LineH), Font, Step);
		TSharedRef<SBox> Text = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(C.Align).VAlign(VAlign_Top).Padding(0.f, Units(Top), 0.f, 0.f)
			.WidthOverride(Units(TextW))
			[
				SNew(STextBlock).Text(FText::FromString(C.Text)).Font(Font).ColorAndOpacity(FSlateColor(TextColor())).Clipping(EWidgetClipping::ClipToBounds)
			];
		OutTexts.Add(Text);
		TSharedRef<SWidget> Cell = SNew(SBox).WidthOverride(Units(FMath::Max(0, Right - Left))).HeightOverride(Units(HeadH))
			.Padding(Units(TextL - Left), Units(LineTop), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)
			[
				SNew(SBox).HeightOverride(Units(LineH))[Text]
			];
		if (WrapCell)
		{
			Cell = WrapCell(Col, Cell);
		}
		Head->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(Units(Left), 0.f, 0.f, 0.f)[Cell];
	}
	return Head;
}
