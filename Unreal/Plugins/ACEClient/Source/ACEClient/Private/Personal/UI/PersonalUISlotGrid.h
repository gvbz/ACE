#pragma once

#include "CoreMinimal.h"

/**
 * New interface: the slot grid (decided by gvbz, 2026-11-29; the texture README's "Shortcut Menu, Auxiliary Menu and the target window
 * lined up"). The one place for these numbers: the pack windows, the Backpack page, the Shortcut Menu and the Auxiliary Menu read them
 * from here, so their slots sit on the same pixel columns.
 * - Slots 40 css px (the size table's ItemSlot), 2 apart both ways (Space1).
 * - A window of slots: 6 css px above the head, the head 24 (the window buttons' size), 6 between the head and the slots, 8 at the sides
 *   and the bottom. With no head (the Auxiliary Menu, a pinned Shortcut Menu's ground) 8 all around.
 * Values are in physical pixels at a percent: the size table at a step (80, 100, 120, 140, 160), round(css * percent / 100) at any other
 * percent (the Shortcut Menu's own scale).
 * bHalfUp: the Shortcut Menu's own rounding (PersonalUISizes::CssPxHalfUp, a half up, as before the Interface Scale build); else a half to even, as every
 * other size of the interface.
 */
namespace PersonalUISlotGrid
{
	inline constexpr float SlotCss = 40.f;
	inline constexpr float GapCss = 2.f;
	/** The head: the size table's WindowButton. */
	inline constexpr float HeadCss = 24.f;
	inline constexpr float PadTopCss = 6.f;
	inline constexpr float HeadGapCss = 6.f;
	inline constexpr float PadSideCss = 8.f;
	inline constexpr float PadBottomCss = 8.f;

	int32 SlotPx(int32 Percent, bool bHalfUp = false);
	int32 GapPx(int32 Percent, bool bHalfUp = false);
	/** A slot and the gap after it. */
	int32 PitchPx(int32 Percent, bool bHalfUp = false);
	/** N slots in a row and the gaps between them (0 for none). */
	int32 RunPx(int32 N, int32 Percent, bool bHalfUp = false);
	/** The head row: the window buttons' size. */
	int32 HeadPx(int32 Percent, bool bHalfUp = false);
	int32 PadTopPx(int32 Percent, bool bHalfUp = false);
	int32 HeadGapPx(int32 Percent, bool bHalfUp = false);
	/** 8 css px: the padding above and below the slots where there is no head (the Auxiliary Menu, a pinned Shortcut Menu's ground). */
	int32 PadSidePx(int32 Percent, bool bHalfUp = false);
	/**
	 * The padding left and right of the slots: 8 css px, in whole pixels split so that eight slots and the two pads are exactly the target
	 * window's box, round(350 css px at the percent) (280, 350, 420, 490, 560 at the steps). The slots' own rounding (space-1 2 or 3 px)
	 * leaves 1 or 2 px over at 80, 120, 140 and 160%: the left pad takes the smaller half. So an 8-slot pack window, the Auxiliary Menu
	 * and the target window have the same edges at every step.
	 */
	int32 PadLeftPx(int32 Percent, bool bHalfUp = false);
	int32 PadRightPx(int32 Percent, bool bHalfUp = false);
	/** The target window's box width, and an 8-slot pack window's inside: round(350 css px at the percent). */
	int32 EightWidePx(int32 Percent, bool bHalfUp = false);
	int32 PadBottomPx(int32 Percent, bool bHalfUp = false);
	/** From the box's top to the first row of slots under a head: PadTop + Head + HeadGap. */
	int32 SlotsTopPx(int32 Percent, bool bHalfUp = false);
	/** A css value at a percent: the size table's rounding (CssPx). */
	int32 CssPx(float Css, int32 Percent, bool bHalfUp = false);
}
