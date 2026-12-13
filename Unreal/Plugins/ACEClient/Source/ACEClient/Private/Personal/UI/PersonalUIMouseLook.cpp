#include "Personal/UI/PersonalUIMouseLook.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"

namespace PersonalUIMouseLook
{
FResult Step(FState& State, const FInput& Input)
{
	FResult Result;
	if (!Input.bNewInterface)
	{
		State = FState();
		Result.bLeft = Input.bLeftPressed;
		return Result;
	}

	// Running forward: one of the two held buttons must have been pressed while mouse look was already on.
	if (Input.bLeftPressed || (Input.bLeftDown && !State.bLeftWasDown))
	{
		State.bLeftInLook = State.bWasLook;
	}
	if (Input.bRightDown && !State.bRightWasDown)
	{
		State.bRightInLook = State.bWasLook;
	}
	if (!Input.bLeftDown)
	{
		State.bLeftInLook = false;
	}
	if (!Input.bRightDown)
	{
		State.bRightInLook = false;
	}
	Result.bRunForward = State.bLeftInLook || State.bRightInLook;

	// The left button.
	if (Input.bModal)
	{
		// Behind a ConfirmWindow: nothing during mouse look. With the cursor shown the world's gate stops the press.
		State.bPending = false;
		Result.bLeft = Input.bLeftPressed && !Input.bLook;
	}
	else if (!Input.bLook)
	{
		State.bPending = false;
		Result.bLeft = Input.bLeftPressed;
	}
	else
	{
		if (Input.bLeftPressed)
		{
			if (Input.bRightDown)
			{
				// Could be the start of running forward: decide on the release.
				State.bPending = true;
				State.PressTime = Input.Now;
			}
			else
			{
				// No run possible (toggled mouse look): act on the press, as before.
				Result.bLeft = true;
			}
		}
		if (State.bPending && !Input.bLeftDown)
		{
			State.bPending = false;
			Result.bLeft = Input.Now - State.PressTime <= ClickSeconds;
		}
	}

	State.bWasLook = Input.bLook;
	State.bLeftWasDown = Input.bLeftDown;
	State.bRightWasDown = Input.bRightDown;
	return Result;
}

bool LeftPress(const APlayerController* PC, bool bLeftPressed, bool bMouseLookActive, bool bInstantMouseLookHeld, bool& bMouseForwardActive)
{
	static FState State;
	// Run 2: while the Keybinds page is shown a click in the world does nothing (retail's keyboard window locks the screen).
	if (PersonalUIKeybinds::IsLocked())
	{
		bMouseForwardActive = false;
		return false;
	}
	FInput Input;
	Input.bNewInterface = FPersonalNewInterface::IsActive();
	Input.bModal = SPersonalUIModal::NumOpen() > 0;
	Input.bLook = bMouseLookActive;
	Input.bLeftPressed = bLeftPressed;
	Input.bLeftDown = PC && PC->IsInputKeyDown(EKeys::LeftMouseButton);
	Input.bRightDown = (PC && PC->IsInputKeyDown(EKeys::RightMouseButton)) || bInstantMouseLookHeld;
	Input.Now = FPlatformTime::Seconds();
	const FResult Result = Step(State, Input);
	if (!Result.bRunForward)
	{
		bMouseForwardActive = false;
	}
	return Result.bLeft;
}
}
