#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class AACEPlayerController;
class FWidgetPath;
struct FPointerEvent;

/**
 * New interface: the camera behind a modal layer (a ConfirmWindow). The layer covers the whole screen and takes every click, so
 * nothing behind it can be used. The camera buttons are the exception: pressed on the layer outside its window, they go on to the
 * game, and holding one and moving the mouse turns the camera as with no window open. The layer's blocker still covers the
 * screen, so the world's own checks stop every world action from that press (select, use, identify) and its hover tooltip.
 */
namespace PersonalUIModalCamera
{
	enum class ESpot : uint8
	{
		/** Not on a new-interface piece. */
		None,
		/** On a modal layer, outside its window. */
		Backdrop,
		/** On a new-interface window. */
		Window,
	};

	/** Where a hit-test path (as LocateWindowUnderMouse gives it) ends. The first Visible blocker from the top decides. */
	ESpot SpotOf(const FWidgetPath& Path);
	/** The same at a point in desktop pixels, over the interactive top-level windows. */
	ESpot SpotAt(FVector2D Absolute);

	/** The mouse buttons that turn the camera when held: right (mouse look), left (orbit once dragged) and those bound to Hold mouse look (middle by default). */
	bool IsCameraButton(const FPointerEvent& Event);

	/** SPersonalUIModal: a press or double click goes on to the game only for a camera button outside the window. */
	bool LetsPressThrough(const FPointerEvent& Event, bool bOverWindow);
	/** SPersonalUIModal: a camera button's release always goes on, so a button the game saw pressed is never left held there. */
	bool LetsReleaseThrough(const FPointerEvent& Event);

	/**
	 * The new interface's input preprocessor: while a modal layer is open, a press of a button that is not a camera button with
	 * another mouse button already held is eaten. During a mouse look the viewport holds the mouse, so that press would reach
	 * the game. Camera buttons go on: the world then runs forward with both and selects nothing (PersonalUIMouseLook).
	 */
	bool EatsPress(int32 OpenModals, const TSet<FKey>& PressedButtons, const FPointerEvent& Event);

	/**
	 * AACEPlayerController::UpdateMouseLook (one marked line): the world's "over UI" for the camera buttons. On a modal layer's
	 * backdrop the layer's own blocker does not count; a retail window under the cursor still does, as with no window open.
	 */
	bool OverUI(bool bOverUI, const AACEPlayerController* PC);
}
