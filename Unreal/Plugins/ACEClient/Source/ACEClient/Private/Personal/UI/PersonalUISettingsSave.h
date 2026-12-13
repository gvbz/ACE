#pragma once

#include "CoreMinimal.h"

/**
 * UI fixes (gvbz, 2026-12-08): the Settings pages Character, Chat, Config and Keybinds take effect at once, with no Apply. Every option
 * those pages change is kept in the settings file (GGameUserSettingsIni) by the client's own setters, and each of them writes the file
 * at once. While a change is made through a page, those writes wait (FHold): the value is in memory and in effect, and the file is
 * written once, 1 second after the last change (Tick), so a slider's drag writes it once. It is written at once when a Settings
 * window closes (its page goes), at a logout and when the client quits.
 */
namespace PersonalUISettingsSave
{
	inline constexpr double DelaySeconds = 1.0;

	/** While one exists, the settings file is not written (the writes of the code it wraps wait); the last one going starts the wait. */
	struct FHold
	{
		explicit FHold(const TCHAR* What);
		~FHold();
		FHold(const FHold&) = delete;
		FHold& operator=(const FHold&) = delete;
	};

	/** Writes the file when the wait is over (the new interface's tick). */
	void Tick();
	/** Writes the file now when a change waits (a window closed, a logout, the quit). */
	void SaveNow(const TCHAR* Why);
	bool IsPending();
	/** In the world or not (the new interface's tick): leaving it (a logout) writes a waiting change at once. */
	void NoteWorld(bool bInWorld);
	/** The client quitting (FCoreDelegates::OnPreExit): a waiting change written at once. */
	void SaveAtQuit();
	bool IsQuitHooked();

	// --- Tests ---------------------------------------------------------------------------------------------------------------------
	/** How often the file was written by this code. */
	int32 Writes();
	void SetClockForTests(TFunction<double()> Clock);
	void ResetForTests();
}
