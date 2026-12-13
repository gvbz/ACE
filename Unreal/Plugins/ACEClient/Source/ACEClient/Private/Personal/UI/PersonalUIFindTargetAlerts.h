#pragma once

#include "CoreMinimal.h"

/**
 * New interface, automation build 4: what Find Target does in the client for its alerts, in own code (the plugin host's sound service,
 * file dialog and world markers are private members of UACEPluginSubsystem; own code cannot call them without a marked line, so it does
 * the same things itself with the engine's public calls):
 * - The sound: a PCM16 WAV under the host's own limits (ACEPluginSound.cpp:39-89: mono or stereo, 8 to 48 kHz, up to 10 seconds and
 *   1 MiB, a whole RIFF file), played once at a volume, as the host plays it (a procedural sound, the client's sound gain).
 * - Choose Sound...: the Windows file dialog the host opens (one at a time, *.wav, "Choose an alert sound"); a chosen file that passes the
 *   limits is copied to Saved/Personal/Sounds/find_target-<sha1>.wav, and a refused one changes nothing.
 * - The world marks: the host's world marker for Third Eye's option (ACEPluginCompanion.cpp:517-546): a green diamond (rgb .15, 1, .3),
 *   28 by 32 cm, turned to the camera, over the object's head, drawn as one mesh ten times a second.
 */
namespace PersonalUIFindTargetAlerts
{
	/** The own copy of Third Eye's chime: Data/Personal/UI/Sounds/find_target.wav. */
	FString DefaultSoundPath();
	/** The host's limits on a sound file; false with the host's line why. */
	bool CheckWave(const FString& Path, FString& OutError);
	/** Plays a file once at a volume (0 to 1, times the client's sound gain); false when it cannot be played. */
	bool Play(const FString& Path, float Volume);
	/** Times a sound was asked to play (tests and the run). */
	int32 PlaysAsked();
	/**
	 * Opens the file dialog on its own thread (only one at a time) and returns at once. When it closes, the chosen file's own copy and
	 * its name go to Done on the game thread; a refused file or a cancel gives Done nothing (the error is logged). False when the dialog
	 * could not open.
	 */
	bool ChooseSound(TFunction<void(const FString& File, const FString& Name)> Done);
	/** The dialog is open now. */
	bool IsChoosingSound();
	/** Copies a file that passes the limits to its own place; false with the reason. */
	bool ImportSound(const FString& Source, FString& OutFile, FString& OutName, FString& OutError);
	/** Tests: the dialog's answer in place of the dialog (a path, or empty for a cancel). */
	void SetDialogForTests(TOptional<FString> Answer);
	/** The objects marked in the world now (at most 16). */
	void SetWorldMarks(const TArray<int32>& Guids);
	const TArray<int32>& WorldMarks();
	/** Ten times a second while marks are set: the mesh made again where the objects are. */
	void Tick();
}
