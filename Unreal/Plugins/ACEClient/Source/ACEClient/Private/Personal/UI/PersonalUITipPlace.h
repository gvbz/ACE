#pragma once

#include "CoreMinimal.h"

class SWidget;

/**
 * New interface, fixes before the merge (gvbz, 2026-12-01): where a hover tooltip opens. Before, every tooltip opened 14 css px right
 * of and 22 below the pointer, a fixed number; the cursor's picture is larger than that (retail's pointer is 15 by 28 at Cursor size
 * 100%, and the option goes to 300%), so the cursor covered the tooltip's top left corner.
 * - The cursor is the client's software cursor: a widget twice the size of its picture, drawn with its middle on the pointer, the
 *   picture in its lower right quarter less the hot spot (UACEMouseCursorWidget), in desktop pixels, times Slate.SoftwareCursorScale.
 *   It does not change with the Interface Scale step or the Desktop UI Scale.
 * - The reach is how far that picture, as it is drawn now, goes right of and below the pointer.
 * - A tooltip's top left is the pointer plus the reach plus a gap of 2 css px at the step, on both axes: just past the picture's lower
 *   right corner, so the tooltip is right of and below the cursor and clear of it for every cursor size.
 * - Near the screen's right or bottom edge the tooltip is moved in on that axis only (SPersonalUIPopupAnchor::Place), as before.
 */
namespace PersonalUITipPlace
{
	/** The gap between the cursor's picture and the tooltip, css px. */
	inline constexpr float GapCss = 2.f;

	// --- Rules (no Slate) ------------------------------------------------------------------------------------------------------
	/** A tooltip's top left from the pointer for a cursor reach (pixels), at a step: the reach and the gap, whole pixels. */
	FVector2D OffsetFor(FVector2D ReachPx, int32 Step);

	// --- The cursor as drawn -----------------------------------------------------------------------------------------------------
	/**
	 * How far a cursor widget's picture reaches right of and below the pointer (Slate draws the widget with its middle on the pointer):
	 * the lower right corner of the first picture in it, from the widget's middle, times the scale. With no picture in it: half the widget.
	 */
	FVector2D ReachOf(const TSharedRef<SWidget>& CursorWidget, float SoftwareScale);
	/**
	 * The reach of the cursor shown now, in desktop pixels: the game viewport's software cursor for the cursor kind in use; with no
	 * software cursor, the system cursor's size. Zero when there is no cursor at all (no Slate).
	 */
	FVector2D CursorReachPx();
	/** A tooltip's top left from the pointer now, at a step (desktop pixels). */
	FVector2D OffsetPx(int32 Step);

	/** Tests: the reach in place of the cursor's (unset: the cursor's). */
	void SetCursorReachForTests(TOptional<FVector2D> ReachPx);
	/** How often a cursor widget was measured (a new widget, size or scale); the reach is kept between (tests). */
	int32 MeasureCount();
	FString Describe();
}
