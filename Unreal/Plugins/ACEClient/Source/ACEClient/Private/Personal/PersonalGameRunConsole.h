#pragma once

#include "CoreMinimal.h"

/**
 * The Unreal console in a game mode run (plan 52, gvbz 2026-12-13: the combat text is tuned by console values). The client clears the
 * console keys (DefaultInput.ini, and AACEPlayerController::SetupInputComponent at every possession), so no key opens the console. With
 * -PersonalConsoleKey=<key name> (Start-GameRun.ps1 passes ScrollLock) the key is put back on the list whenever it is missing. Only in
 * editor builds (WITH_EDITOR): the package never has it, with or without the switch.
 */
namespace PersonalGameRunConsole
{
	/** The key from the command line (none: no switch, a name that is not a key, or a package). */
	FName KeyName();
	/** Once a tick: the key on the console keys' list again when the controller cleared it. */
	void Tick();
}
