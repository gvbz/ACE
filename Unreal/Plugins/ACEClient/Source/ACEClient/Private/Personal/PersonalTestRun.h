#pragma once

#include "CoreMinimal.h"

struct FACECharacterInfo;
struct FACELoginSettings;

/**
 * Test runs: start arguments and commands that let a script run the client without a person.
 *   -PersonalLogin="<server entry>/<account>"  log in with a saved launcher server and account (saved password).
 *   -PersonalCharacter=<name>                    enter the world with that character.
 *   personal.Screenshot <name>                   the client's screenshot to Saved/Screenshots/<name>.png.
 *   personal.Quit                                leave the world and close the client.
 * The pure parts are here (tested by ACE.Personal.TestRun.*); the subsystem runs them with the live client.
 * The saved password is never read by this code: it only looks up the ids of the server and account entries
 * and lets the launcher log in with its own copy. The copy loaded here has every password cleared at once.
 */
namespace PersonalTestRun
{
	/** What the login argument names, found in the saved launcher entries. Ids and names only, no password. */
	struct FLoginTarget
	{
		FString ServerName, AccountName;
		FString ServerId, AccountId;
	};

	/** "<server entry>/<account>": split at the first '/', both parts trimmed and required. */
	bool ParseLogin(const FString& Value, FString& OutServer, FString& OutAccount, FString& OutError);

	/** The server by name and the account by user name, alias or display name (case ignored). The account must have a saved password. */
	bool FindLoginTarget(const FACELoginSettings& Settings, const FString& Server, const FString& Account, FLoginTarget& OutTarget, FString& OutError);

	/** Overwrites and empties every password in the settings (accounts and the legacy field). */
	void ClearPasswords(FACELoginSettings& Settings);

	/**
	 * Parse the argument, load the launcher file at ProfilePath, find the entries and clear the passwords at once.
	 * Logs one line: what was found, or the error. Nothing is written.
	 */
	bool PrepareLogin(const FString& Argument, const FString& ProfilePath, FLoginTarget& OutTarget, FString& OutError);

	/** The character by name, with or without the admin '+' (case ignored); not one waiting to be deleted. */
	bool FindCharacter(const TArray<FACECharacterInfo>& Characters, const FString& Name, int32& OutCharacterId, FString& OutError);

	/** A screenshot name: 1 to 64 letters, digits, '_', '-' or '.', no "..", an optional ".png" removed. */
	bool CheckScreenshotName(const FString& Name, FString& OutName, FString& OutError);

	/** Saved/Screenshots/<name>.png, full path. */
	FString ScreenshotPath(const FString& Name);

	/** "12.3N, 45.6E (cell 0xA9B40019)" outdoors, "dungeon (cell 0x01D90123)" inside. */
	FString FormatPosition(uint32 CellId);

	/** The values of the two arguments on a command line; false when absent. */
	bool GetLoginArgument(const TCHAR* CommandLine, FString& OutValue);
	bool GetCharacterArgument(const TCHAR* CommandLine, FString& OutValue);
}
