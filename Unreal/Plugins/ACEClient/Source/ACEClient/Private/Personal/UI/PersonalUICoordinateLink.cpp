#include "Personal/UI/PersonalUICoordinateLink.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

void SPersonalUICoordinateLink::Construct(const FArguments& InArgs)
{
	Text = InArgs._Text;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	Step = PersonalUIScale::Step();
	// The visibility is the caller's (a place without a map point has no link); a widget is visible by default.
	// The value text of a value row (SPersonalUICharacterRow): bold, the text size, in its CSS line box.
	PersonalUIFonts::FSpec Spec = PersonalUIFonts::Body();
	Spec.bBold = true;
	const int32 LineH = PersonalUIFonts::LineHeightPx(Spec, Step);
	ChildSlot
	[
		SNew(SBox).Visibility(EVisibility::HitTestInvisible).HeightOverride(PersonalUIScale::Units(LineH)).VAlign(VAlign_Top)
		.Padding_Lambda([this, Spec, LineH] { return FMargin(0.f, PersonalUIScale::Units(PersonalUIFonts::LineTopPx(LineH, Spec, Step) + (IsLowered() ? PersonalUISizes::CssPx(1.f, Step) : 0)), 0.f, 0.f); })
		[
			SNew(STextBlock).Text(Text).Font(PersonalUIFonts::Font(Spec)).ColorAndOpacity_Lambda([this] { return FSlateColor(GetColor()); })
		]
	];
}

FLinearColor SPersonalUICoordinateLink::Color(EPersonalUIPressLook Look)
{
	switch (Look)
	{
	case EPersonalUIPressLook::Hover:
		return FLinearColor(.45f, .85f, 1.f);
	case EPersonalUIPressLook::Held:
		return FLinearColor(.12f, .55f, .8f);
	default:
		// His chat rows' link color (UACERetailTextBlock::GetGlyphColor).
		return FLinearColor(.18f, .72f, 1.f);
	}
}

int32 SPersonalUICoordinateLink::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Layer = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	// The line under the text: 1 px high (a whole pixel at each step), 3 css px above the line box's foot, as wide as the text.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const int32 Line = FMath::Max(1, PersonalUISizes::CssPx(1.f, Step));
	const int32 Y = Size.Y - PersonalUISizes::CssPx(3.f, Step) + (IsLowered() ? PersonalUISizes::CssPx(1.f, Step) : 0);
	PersonalUIControlsData::PaintLine(OutDrawElements, Layer + 1, AllottedGeometry, 0, Y, Size.X, Line, GetColor());
	return Layer + 1;
}
