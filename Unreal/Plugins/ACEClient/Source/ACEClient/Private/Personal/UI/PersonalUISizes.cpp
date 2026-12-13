#include "Personal/UI/PersonalUISizes.h"

namespace PersonalUISizes
{
namespace
{
	using enum ESize;
	// From the theme's README ("Sizes per step", and the B2 table). At a step each value is round(css * step / 100), half to even (4.5 gives 4 at 100%).
	const FSizeRow SizeRows[] = {
		{FrameFull, TEXT("Frame, full (main menu window)"), 6},
		{FrameThin, TEXT("Frame, thin (every other window)"), 4},
		{Outline, TEXT("Outline outside the frame"), 1},
		{TitleBarHeight, TEXT("Title bar height"), 40},
		{TitleBarPadding, TEXT("Title bar side padding"), 8},
		{WindowButton, TEXT("Window button (close, minimize)"), 24},
		{WindowButtonSpace, TEXT("Space from window button to frame"), 8},
		{TitleLine, TEXT("Line under the title bar"), 2},
		{ButtonHeight, TEXT("Button height (control-h)"), 32},
		{ButtonMinWidth, TEXT("Button minimum width"), 96},
		{ButtonPadding, TEXT("Button side padding"), 16},
		{ButtonFrame, TEXT("Button frame, standard"), 3},
		{ButtonFrameLow, TEXT("Button frame, low-profile"), 2},
		{ConfirmWidthThin, TEXT("Confirm window inside width, thin (the frame is outside it)"), 400},
		{ConfirmWidthFull, TEXT("Confirm window inside width, full (Delete Page; the frame is outside it)"), 340},
		{ConfirmPaddingY, TEXT("Confirm body padding, top and bottom"), 16},
		{ConfirmPaddingX, TEXT("Confirm body padding, sides"), 18},
		{GapTextButtons, TEXT("Gap, text to buttons"), 16},
		{GapButtons, TEXT("Gap between buttons"), 12},
		{Space1, TEXT("space-1"), 2},
		{Space2, TEXT("space-2"), 4},
		{Space3, TEXT("space-3"), 8},
		{Space4, TEXT("space-4"), 12},
		{Space5, TEXT("space-5"), 16},
		{Space6, TEXT("space-6"), 24},
		{ItemSlot, TEXT("Item slot"), 40},
		{RowHeight, TEXT("Row height"), 32},
		{TabHeight, TEXT("Tab height"), 34},
		{ScrollbarWidth, TEXT("Scrollbar width"), 14},
		// "Stage B2: shared controls", its own size table. Item slot and Scrollbar width are in both tables.
		{Gem, TEXT("Gem, regular"), 38},
		{GemSmall, TEXT("Gem, small"), 28},
		{GemBand, TEXT("Gem band, regular (4.5 CSS px)"), 4.5f},
		{GemSymbol, TEXT("Gem symbol, regular / large"), 20},
		{CheckBox, TEXT("Check box, radio"), 20},
		{ToggleWidth, TEXT("Toggle width"), 40},
		{ToggleHeight, TEXT("Toggle height"), 22},
		{ControlHeight, TEXT("Dropdown, text input height"), 32},
		{InputLowHeight, TEXT("Low-profile input height"), 24},
		{MenuRowHeight, TEXT("Dropdown row, right-click menu row"), 28},
		{ListRowHeight, TEXT("List row"), 32},
		{TabHeightB2, TEXT("Tab height, page and section"), 34},
		{TabChamfer, TEXT("Tab corner cut (chamfer)"), 10},
		{TabLine, TEXT("Tab row line"), 4},
		{ScrollArrow, TEXT("Scroll arrow block (square)"), 14},
		{SliderTrack, TEXT("Slider track height (with its border)"), 14},
		{SliderHandle, TEXT("Slider handle"), 14},
		{SliderHandleHeight, TEXT("Slider handle height"), 24},
		{TooltipWidth, TEXT("Tooltip width"), 250},
	};
	static_assert(UE_ARRAY_COUNT(SizeRows) == int32(ESize::Count), "one row per size");

	// From the theme's README ("Text").
	const FTextRow TextRows[] = {
		{EText::Title, TEXT("Window title"), true, 17, 22, 40, FColor(0xF6, 0xEA, 0xB3), true},
		{EText::Body, TEXT("Body text"), false, TextCss, TextLineCss, 15, FColor(0xF9, 0xF9, 0xF3), false},
		{EText::Button, TEXT("Button text"), false, TextCss, TextLineCss, 15, FColor(0xF9, 0xF9, 0xF3), true},
		{EText::Caption, TEXT("Caption"), false, 13, 17, 0, FColor(0xA8, 0xA4, 0x9A), false},
		{EText::Name, TEXT("Name in text"), false, TextCss, TextLineCss, 15, FColor(0xFF, 0xFF, 0x00), false},
	};
	static_assert(UE_ARRAY_COUNT(TextRows) == int32(EText::Count), "one row per text");
}

bool IsStep(int32 Step)
{
	return Step >= MinStep && Step <= MaxStep;
}

bool IsMadeStep(int32 Step)
{
	return Step == 80 || Step == 100 || Step == 120;
}

bool IsTextureSet(int32 Step)
{
	return IsMadeStep(Step) || Step == 140 || Step == 160;
}

int32 MatchingMadeStep(int32 Step)
{
	// Where the thin frame's band (4 css px) and the 7 css corner rows change size: 3 px up to 87%, 5 px from 113%.
	return Step <= 87 ? 80 : Step <= 112 ? 100 : 120;
}

int32 ResampleSourceStep(int32 Step)
{
	if (IsMadeStep(Step))
	{
		return Step;
	}
	return Step < 100 ? 100 : 120;
}

int32 RoundPx(double Value)
{
	return int32(FMath::RoundHalfToEven(Value));
}

TConstArrayView<FSizeRow> Table()
{
	return MakeArrayView(SizeRows);
}

int32 Px(ESize Size, int32 Step)
{
	return CssPx(SizeRows[int32(Size)].Css, Step > 0 ? Step : 100);
}

int32 CssPx(float Css, int32 Step)
{
	return RoundPx(double(Css) * Step / 100.0);
}

int32 CssPxHalfUp(float Css, int32 Percent)
{
	return FMath::RoundToInt(Css * Percent / 100.f);
}

TConstArrayView<FTextRow> Texts()
{
	return MakeArrayView(TextRows);
}

const FTextRow& Text(EText Text)
{
	return TextRows[int32(Text)];
}

float FontSize(EText InText)
{
	return Text(InText).Css * 0.75f;
}

int32 LineHeightPx(EText InText, int32 Step)
{
	return CssPx(float(Text(InText).LineHeightCss), Step);
}
}
