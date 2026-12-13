#pragma once

#include "CoreMinimal.h"

struct FSlateBrush;

/**
 * Settings fixes (2026-11-28): a baked piece split into its face and its frame, so Main Window Opacity can fade a tab's face with
 * the band behind it while the tab's frame stays solid. Made once per piece and step from the piece's own picture (the theme's
 * Textures/<step>/<piece>.png), with the style brush's size and nine-slice margins:
 * - Face: the face's pixels; every other pixel (the frame, and the cut corners outside the tab) black and opaque. Drawn at the
 *   opacity, it fades the tab and the band under its corners as one layer, so nothing behind a tab shows twice.
 * - Frame: the frame's pixels as they are (their own alpha), everything else clear. Drawn solid over the face.
 * A pixel is the frame's when it is warm (red above blue by more than 4: the gold frame and its blends with the face); the faces
 * are neutral greys and black. At the opacity 100% the two together draw exactly the piece over black, as before.
 */
namespace PersonalUIFadePieces
{
	/** Null when the piece's picture cannot be read (the caller then draws the whole piece solid, as before). */
	const FSlateBrush* Face(FName Piece);
	const FSlateBrush* Frame(FName Piece);
	/**
	 * Run 2 (2026-11-29): the face's place only, black, with the face pixels' own alpha; clear on the frame and in the cut
	 * corners. A tab that is not selected draws it at 35% (times Main Window Opacity) over the window's ground.
	 */
	const FSlateBrush* FaceMask(FName Piece);
	/** Tests: forget every made brush (a new theme folder). */
	void ResetForTests();
}
