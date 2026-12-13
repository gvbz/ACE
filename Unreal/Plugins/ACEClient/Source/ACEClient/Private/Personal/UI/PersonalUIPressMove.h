#pragma once

#include "CoreMinimal.h"

/**
 * New interface (gvbz, 2026-11-29; 2026-11-30 only the vitals): with the UI unlocked, a drag anywhere on a window that moves from
 * anywhere (FPersonalUIWindowSpec::bMoveFromAnywhere: the vitals only) moves it, also when the press is on a vial. A press and
 * release without moving past the drag threshold stays the part's own click (the vitals show or hide their numbers). Every other
 * window moves by its head or its free parts (the windows' convention); its slots, buttons and bars keep their own presses and drags.
 *
 * The frame's preview of a left press arms a pending move (the part under it still takes the press and its capture). The input
 * pre-processor (PersonalNewInterfaceSubsystem) sees every move first: past the threshold it takes the press from the part
 * (the part's capture is released, so it lets go of its held look, without its click) and moves the window from there on.
 */
namespace PersonalUIPressMove
{
	/** The drag threshold: 4 css px at the step (as an item slot's drag, SPersonalUIItemSlot::DragThresholdPx). */
	int32 ThresholdPx();
	/** The frame's preview of a left press at a desktop point. Arms only for such a window, unlocked, not pinned, not with Quick-show. */
	void OnPreviewPress(const FString& WindowId, FVector2D At, bool bInResizeZone);
	/** A mouse move (left held): true when it is the window's move (it goes no further). */
	bool Move(FVector2D At, bool bShift);
	/** The left release: true when it ended a move (it goes no further); false when it was a click (the part's own). */
	bool Release();
	/** Forgets a pending move (tests). */
	void Cancel();
	bool IsArmed();
	/** Tests: what releases the part's capture when the move starts (default: Slate's, every pointer captor). */
	void SetReleaseCaptureForTests(TFunction<void()> Release);
}
