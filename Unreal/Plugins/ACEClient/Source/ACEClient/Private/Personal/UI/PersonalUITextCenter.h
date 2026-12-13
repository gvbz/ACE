#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

struct FTextBlockStyle;

/**
 * New interface: one line of text centered in a box on its capitals (the theme README, "Text centering"). The middle between
 * the capitals' top and the baseline sits on the middle of the box's inside: the baseline goes at that middle plus half the
 * cap height (Quattrocento: 660 of 1000 units), rounded to a whole device pixel, so the capitals are centered within half a
 * pixel at every step. Descenders hang below. Every piece that draws a single line of text in a box places it with this.
 * Values are device pixels from the box's top.
 */
namespace PersonalUITextCenter
{
	/** Quattrocento's cap height, Regular and Bold. */
	inline constexpr float CapHeightEm = 0.66f;

	/** The font's size in device pixels at a step as Slate draws it: its css px (Slate size / 0.75) times step / 100, rounded. */
	float FontPx(const FSlateFontInfo& Font, int32 Step);
	/** The capitals' height in device pixels at a step. */
	float CapHeightPx(const FSlateFontInfo& Font, int32 Step);
	/**
	 * How far below a text block's top Slate draws the baseline, in device pixels: the font's rounded ascent at the step
	 * (its height plus its baseline, as the font cache gives them), and the whole pixel the text layout adds for an outline or
	 * a shadow. Without a renderer: the font's 848 units, rounded up.
	 */
	int32 AscentPx(const FSlateFontInfo& Font, int32 Step, float ShadowOffsetY = 0.f);
	/** The baseline for a box whose inside starts at InsideTop and is InsideHeight high. */
	int32 BaselinePx(float InsideTop, float InsideHeight, const FSlateFontInfo& Font, int32 Step);
	/** The text block's top that puts the baseline there: what the piece gives its text as top padding. */
	int32 TextTopPx(float InsideTop, float InsideHeight, const FSlateFontInfo& Font, int32 Step, float ShadowOffsetY = 0.f);
	/** The same for a text style (its font and its shadow). */
	int32 TextTopPx(float InsideTop, float InsideHeight, const FTextBlockStyle& Style, int32 Step);
	/** The capitals' middle for a text block whose top is at TextTop. */
	float CapMiddlePx(int32 TextTop, const FSlateFontInfo& Font, int32 Step, float ShadowOffsetY = 0.f);
}
