#include "Personal/UI/PersonalUITextCenter.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/SlateTypes.h"

namespace PersonalUITextCenter
{
float FontPx(const FSlateFontInfo& Font, int32 Step)
{
	// Slate asks FreeType for a whole pixel size (FreeTypeUtils::ComputeFontPixelSize): the window title's 20.4 px at 120% is
	// drawn at 20 px.
	return float(FMath::RoundToInt(Font.Size / 0.75f * Step / 100.f));
}

float CapHeightPx(const FSlateFontInfo& Font, int32 Step)
{
	return CapHeightEm * FontPx(Font, Step);
}

int32 AscentPx(const FSlateFontInfo& Font, int32 Step, float ShadowOffsetY)
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return FMath::CeilToInt(0.848f * FontPx(Font, Step));
	}
	// The batcher draws a line's glyphs at the text's top + the font's height + its baseline (the negative descent), both
	// rounded, measured without an outline (the glyphs' place does not change with one).
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const float Scale = Step / 100.f;
	FSlateFontInfo Plain = Font;
	Plain.OutlineSettings = FFontOutlineSettings::NoOutline;
	const int32 Height = int32(Measure->GetMaxCharacterHeight(Plain, Scale));
	int32 Ascent = Height + int32(Measure->GetBaseline(Plain, Scale));
	// An outline or a shadow makes the line taller, and the text layout moves the text down by what its whole-pixel line
	// height has over the text's own height (FTextLayout: MaxAboveBaseline - block height - block baseline, cut to whole
	// pixels; FSlateTextRun::GetMaxHeight and Measure). Without an outline this is never a whole pixel; with the green text's
	// 1 px outline it is 1 px at 100%.
	const float Outline = float(Font.OutlineSettings.OutlineSize);
	if (Outline > 0.f || ShadowOffsetY != 0.f)
	{
		const float Shadow = FMath::Abs(ShadowOffsetY);
		const uint16 FontHeight = static_cast<uint16>(float(Height) + Outline * Scale);
		const int16 LineHeight = static_cast<int16>(float(FontHeight) + (Shadow + Outline) * Scale);
		const float BlockHeight = float(Height) + Outline * Scale + Shadow * Scale;
		Ascent += static_cast<int16>(float(LineHeight) - BlockHeight);
		// A shadow above the text moves the text down by it (FSlateTextRun::OnPaint).
		if (ShadowOffsetY < 0.f)
		{
			Ascent += FMath::RoundToInt(-ShadowOffsetY * Scale);
		}
	}
	return Ascent;
}

int32 BaselinePx(float InsideTop, float InsideHeight, const FSlateFontInfo& Font, int32 Step)
{
	return FMath::RoundToInt(InsideTop + InsideHeight / 2.f + CapHeightPx(Font, Step) / 2.f);
}

int32 TextTopPx(float InsideTop, float InsideHeight, const FSlateFontInfo& Font, int32 Step, float ShadowOffsetY)
{
	return BaselinePx(InsideTop, InsideHeight, Font, Step) - AscentPx(Font, Step, ShadowOffsetY);
}

int32 TextTopPx(float InsideTop, float InsideHeight, const FTextBlockStyle& Style, int32 Step)
{
	return TextTopPx(InsideTop, InsideHeight, Style.Font, Step, float(Style.ShadowOffset.Y));
}

float CapMiddlePx(int32 TextTop, const FSlateFontInfo& Font, int32 Step, float ShadowOffsetY)
{
	return float(TextTop + AscentPx(Font, Step, ShadowOffsetY)) - CapHeightPx(Font, Step) / 2.f;
}
}
