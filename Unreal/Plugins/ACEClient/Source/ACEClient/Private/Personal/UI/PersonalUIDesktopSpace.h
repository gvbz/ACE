#pragma once

#include "CoreMinimal.h"
#include "Layout/Geometry.h"
#include "Layout/SlateRect.h"

class FPaintArgs;
class SWidget;

/**
 * New interface: the two spaces of a widget's place. Slate paints a window in the window's own space (its top left is 0,0) and
 * builds the paths of presses and the cursor in desktop space. They are the same only while the game window's client area is at
 * the desktop's origin (full screen on the main monitor). A borderless window in the middle of a larger monitor, or a monitor left
 * of the main one (negative desktop coordinates), moves the two apart by the window's place. So a place kept while painting is
 * moved into desktop space before a press or the cursor is compared with it, and a widget arranged with a desktop point (a menu
 * kept on screen, a picture at the pointer) brings the point into the space of the geometry it is arranged in: arranging runs in
 * the window's space while painting and in desktop space when a press's path is built.
 */
namespace PersonalUIDesktopSpace
{
	/** A rectangle painted with these arguments, in desktop space. */
	FSlateRect Rect(const FPaintArgs& Args, const FGeometry& PaintGeometry);

	/** A desktop point in the space of the geometry being painted with these arguments. */
	FVector2D ToPaint(const FPaintArgs& Args, FVector2D Desktop);

	/**
	 * What a desktop point needs added to be in the space of Geometry, given to Widget to arrange or paint it: the paint place less
	 * the desktop place when Geometry is where the widget was last painted, else nothing (desktop space, or never painted: tests).
	 */
	FVector2D OffsetTo(const SWidget& Widget, const FGeometry& Geometry);

	/** The top left of Geometry, given to Widget in either space, in desktop space. */
	FVector2D Origin(const SWidget& Widget, const FGeometry& Geometry);

	/** A desktop point (a press, the cursor) in Geometry's local units, Geometry given to Widget in either space. */
	FVector2D ToLocal(const SWidget& Widget, const FGeometry& Geometry, FVector2D Desktop);
}
