#pragma once

#include "CoreMinimal.h"

class FWidgetPath;
class SWidget;

/**
 * New interface: the mouse wheel zooms the camera wherever the cursor is (the world, a ConfirmWindow and its backdrop, retail and
 * plugin windows without a scroll bar), except over a piece that uses the wheel itself: a map view (Waypoint's map and minimap)
 * or a list or window with a scroll bar. There the wheel goes to that piece only. Retail lists that scroll with the wheel are
 * handled by the retail canvas before it asks for a zoom. With the new interface off nothing changes.
 */
namespace PersonalUIWheel
{
	/** For the new interface's own pieces (stages C to I): this piece uses the wheel, so the camera does not zoom over it. */
	void MarkUsesWheel(const TSharedRef<SWidget>& Widget);
	/** Marks or unmarks it (a scroll box is marked only while it has something to scroll). */
	void SetUsesWheel(const TSharedRef<SWidget>& Widget, bool bUses);
	bool UsesWheel(const SWidget& Widget);

	/** A hit-test path (as LocateWindowUnderMouse gives it) runs through a piece that uses the wheel. */
	bool IsOverWheelPiece(const FWidgetPath& Path);
	/** The same at a point in desktop pixels, over the interactive top-level windows; also true while a map pan holds the mouse. */
	bool IsOverWheelPieceAt(FVector2D Absolute);

	/** AACEPlayerController::ApplyCameraWheelZoom (one marked line, through PersonalCamera): the "over UI" that stops the zoom. */
	bool OverUIForZoom(bool bOverUI);
}
