#pragma once

#include "CoreMinimal.h"

/**
 * New interface, the spacing rule of every main menu page (decided by gvbz, 2026-11-28), in one place:
 * - A page's content area is its body less 16 css px on all four sides.
 * - A box that fills its column ends exactly on the content area's bottom line; boxes side by side end on the same line.
 * - Only a box sized to its content ends earlier (the Attributes list, the Components list).
 * The pages take their box heights from here (FillTo) instead of from numbers, so the rule also holds for every page built later
 * and for the Backpack made taller. Everything is in css px, from the body's top left; the body's height is the window's inside
 * less the section's tab rows, which are whole pixels at a step, so it can be fractional in css px.
 */
struct FPersonalUIPageArea
{
	/** The padding of the content area inside the body, on all four sides. */
	static inline constexpr float PadCss = 16.f;

	/** The body, css px. */
	float BodyWidthCss = 0.f;
	float BodyHeightCss = 0.f;

	float Left() const { return PadCss; }
	float Top() const { return PadCss; }
	float Right() const { return BodyWidthCss - PadCss; }
	/** The bottom line: every filling box ends here. */
	float Bottom() const { return BodyHeightCss - PadCss; }
	float Width() const { return Right() - Left(); }
	float Height() const { return Bottom() - Top(); }
	/** The height of a box that starts at TopCss and fills its column down to the bottom line. */
	float FillTo(float TopCss) const { return Bottom() - TopCss; }

	/** From a body's size in css px. */
	static FPersonalUIPageArea ForBody(float BodyWidthCss, float BodyHeightCss);
	/** From a body's size in pixels at a step. */
	static FPersonalUIPageArea ForBodyPx(FIntPoint BodyPx, int32 Step);
	/** A main menu page's body at its default size: the window's inside less the section's tab rows (pixels at the step). */
	static FPersonalUIPageArea ForSection(int32 Section, int32 Step);
	/** The same in pixels at a step: the main menu window's inside width, its inside height less the section's rows. */
	static FIntPoint SectionBodyPx(int32 Section, int32 Step);
};
