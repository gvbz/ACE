#pragma once

#include "CoreMinimal.h"

class FSlateWindowElementList;
struct FGeometry;

/**
 * New interface, stone ground (gvbz, 2026-11-29, option C): the ground of the small windows, the pack windows, the Shortcut Menu
 * and the Auxiliary Menu. The palette's stone as the main menu window has it: the chosen Background Color, then tile_stone and
 * tile_grain, then an even black at 75%. The tiles start at the window's own top left corner. The window's opacity setting
 * multiplies every layer (the stone and the shade together); lines, slots, icons, text and buttons are drawn solid over it.
 * Read every frame, so a change of Background Color or of an opacity shows at once.
 */
namespace PersonalUIStoneGround
{
	/** The even black over the stone. */
	inline constexpr float Shade = .75f;

	/**
	 * Paints the ground over Rect (pixels from the widget's top left), with the tiles lined up to Origin (the window's top left,
	 * in the same pixels), every layer times Alpha (0 to 1). Uses four layers from LayerId; returns the next free layer.
	 */
	int32 Paint(FSlateWindowElementList& Out, int32 LayerId, const FGeometry& Geometry, const FIntRect& Rect, FIntPoint Origin, float Alpha);
}
