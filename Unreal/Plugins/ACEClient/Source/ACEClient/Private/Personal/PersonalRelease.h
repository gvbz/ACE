#pragma once

#include "CoreMinimal.h"

/**
 * The fork's own releases: its build number, its channel and where its update check and downloads go (github.com/gvbz/ACE).
 * Thwargle's update code (ACEUpdateSubsystem.cpp, ACELoginLobby.cpp) asks here in place of his own host, file name and number;
 * his manifest format, parser and checks stay.
 * Unreal/Build/VR/Personal-Release.ps1 reads Build from this file.
 */
namespace PersonalRelease
{
	/** The fork's build number: raised by one for every published build, never used twice. */
	inline constexpr int32 Build = 3;

	/** The channel an install starts on, "test" or "stable". */
	inline constexpr const TCHAR* DefaultChannel = TEXT("test");

	/** Saved in GameUserSettings.ini, as [Personal.UI]. */
	inline constexpr const TCHAR* SettingsSection = TEXT("Personal.Release");
	inline constexpr const TCHAR* ChannelKey = TEXT("Channel");

	/**
	 * The saved channel. Where nothing is saved, DefaultChannel is saved and returned, so an install keeps the channel it started
	 * on when a later build has another default. Any value but "test" counts as "stable".
	 */
	FString Channel();

	/** The channel's manifest, read without a redirect. */
	FString ManifestURL();

	/** The one installer file name a manifest may give for a build. */
	FString InstallerFile(int32 Number);

	/** The file among a build's downloads. */
	FString DownloadURL(int32 Number, const FString& File);

	/** The final address a download may come from: the requested one, or GitHub's store for release files (the rule of ACEPluginDownload.cpp). */
	bool IsAllowedDownload(const FString& Requested, const FString& Final);

	/** The release notes of a build; the list of releases for 0. */
	FString NotesURL(int32 Number);

	/** "AC++" in place of the desktop client's name; the VR and mobile names as they are. */
	FString WindowTitle(const FString& ProductName);
}
