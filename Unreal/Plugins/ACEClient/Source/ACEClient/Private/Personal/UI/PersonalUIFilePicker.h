// Long check fixes (plan 46, after section 74): a Windows file or folder picker on its own thread, owned by the game's window. The game
// keeps running (and the connection alive) however long it is open; the answer comes back on the game thread. Used by Find Target's
// Choose Sound..., the item database's Import VGI Database... and the settings' Browse... buttons (Autopack's Import has its own, the first).
#pragma once

#include "CoreMinimal.h"

namespace PersonalUIFilePicker
{
	struct FOptions
	{
		FString Title;
		/** The file type shown, as "WAV sounds" and "*.wav"; empty for any file. */
		FString FilterName;
		FString FilterSpec;
		bool bFolder = false;
	};

	/** Called on the game thread when the picker closes: bOk false when it could not open; Path empty when closed without a file. */
	using FDone = TFunction<void(bool bOk, const FString& Path)>;

	/** Opens the picker on its own thread and returns at once; false when there is no picker on this platform (Done not called). */
	bool Open(const FOptions& Options, FDone Done);

	/** Pickers open now (all callers). */
	int32 OpenCount();

	/** Tests: the dialog replaced by Dialog, run on the picker's own thread (it may wait); reset with an empty function. */
	void SetDialogForTests(TFunction<bool(const FOptions& Options, FString& OutPath)> Dialog);
}
