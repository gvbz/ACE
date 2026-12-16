#pragma once

#include "CoreMinimal.h"

class FSlateWindowElementList;
struct FGeometry;

/**
 * New interface (2026-12-11): the thin brown border of a window or bar, drawn in code: the 1 px thin line (thin-line,
 * PersonalUIPaint::ThinLine) and, where the piece has one, its 1 px dark edge (black at 85%) outside it. Every corner is rounded at a
 * 2 px radius by a fixed 2 x 2 pattern, the same at every step from 80 to 120% (the line and the edge are 1 px there). From the outer
 * corner, as the approved mock-up (Mockups_2026-12-11_frame_round_all.py):
 * - the corner pixel: 32% of the outermost piece (the edge, or the line when there is no edge) over what is behind;
 * - the two pixels beside it: 92% of it over what is behind;
 * - the inner pixel: with an edge, 79% line over 21% edge; without, 21% line over 79% of the window's ground.
 * Nothing of the window is drawn outside the curve: the caller draws its ground and stone inside the line only. With a border wider
 * than 1 px (the Shortcut Menu's own scale above 150%) the corners stay square, as before.
 * Used by chat (body and minimized), pack windows (the main pack's too), the plugin bar, the Shortcut and Auxiliary Menus, the vitals,
 * the status bar, the combat bar and jump meter, the target window and the pinned main window. Boxes inside windows, the shortcut
 * slots and the health bars above creatures keep their own.
 */
namespace PersonalUIThinBorder
{
	/** The dark edge: black at 85%. */
	FLinearColor Edge();

	/** The corner's mix from the outer corner (the Interface Scale build's table). */
	inline constexpr float CornerOuter = .32f;
	inline constexpr float CornerSide = .92f;
	/** The inner pixel's line share: over the edge, and over the ground when there is no edge. */
	inline constexpr float CornerInnerOverEdge = .79f;
	inline constexpr float CornerInnerOverGround = .21f;

	/**
	 * Paints the border whose outermost pixels are Outer (pixels from the widget's top left, Max exclusive): with bEdge, the edge Px wide
	 * outermost and the line Px wide inside it; else the line alone outermost.
	 */
	void Paint(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& Outer, int32 Px, bool bEdge);
}
