#pragma once

#include "CoreMinimal.h"

class APlayerController;

/**
 * New interface: the left button during mouse look (no cursor on the screen), and running forward with both buttons.
 * - No window open: a single left click selects what the middle of the view points at, and a double click uses it. While the
 *   right button (or Hold mouse look) is held, a left press can also be the start of running forward, so the select waits for
 *   the release and happens only for a short click; holding both buttons to run selects nothing.
 * - A ConfirmWindow open: the left button selects and uses nothing; holding both buttons still runs forward.
 * - Running forward with both buttons starts only from a press made during mouse look, never from a press with the cursor shown.
 * With the new interface off nothing changes.
 */
namespace PersonalUIMouseLook
{
	/** The longest left press, in seconds, that is still a click while the right button is held. */
	constexpr double ClickSeconds = 0.3;

	struct FState
	{
		/** A left press during mouse look with the right button held waits for its release. */
		bool bPending = false;
		double PressTime = 0.0;
		/** Mouse look on the previous tick. */
		bool bWasLook = false;
		bool bLeftWasDown = false;
		bool bRightWasDown = false;
		/** The held left or right button was pressed during mouse look. */
		bool bLeftInLook = false;
		bool bRightInLook = false;
	};

	struct FInput
	{
		bool bNewInterface = false;
		/** A ConfirmWindow (modal layer) is open. */
		bool bModal = false;
		/** Mouse look is on now (the world's state after this tick's UpdateMouseLook). */
		bool bLook = false;
		/** The left button was pressed since the last tick. */
		bool bLeftPressed = false;
		bool bLeftDown = false;
		/** The right button or Hold mouse look is held. */
		bool bRightDown = false;
		double Now = 0.0;
	};

	struct FResult
	{
		/** Act on a left press now (PollObjectClick: select, double click uses). */
		bool bLeft = false;
		/** Running forward with both buttons may go on. */
		bool bRunForward = true;
	};

	/** One tick. Called after UpdateMouseLook and before the movement keys are read. */
	FResult Step(FState& State, const FInput& Input);

	/**
	 * AACEPlayerController::PollObjectClick (one marked line, through PersonalCamera): the left press it acts on. Clears the
	 * run forward when it did not start during mouse look.
	 */
	bool LeftPress(const APlayerController* PC, bool bLeftPressed, bool bMouseLookActive, bool bInstantMouseLookHeld, bool& bMouseForwardActive);
}
