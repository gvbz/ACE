#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIItemDbStore.h"

struct FACEWorldObject;
struct FACEContainerItemRef;

/**
 * New interface, item database (2026-12-08): every character's items saved with their appraised details and kept current,
 * for the Global Inventory build's Global Inventory window. No window here.
 *
 * The parts: the store (PersonalUIItemDbStore.h), the collector and the quiet appraisals (PersonalUIItemDbCollect.h), the Virindi
 * import (PersonalUIItemDbImport.h, PersonalUIItemDbSqlite.h), and the client's side (PersonalUIItemDbLive.cpp: the session read
 * once a tick, the replies, the switches, the console verbs personal.UI.ItemDb list|char|import|where).
 *
 * The interface for the Global Inventory build (game thread):
 * - the characters saved for this server, a character's items, a change counter, the import, removing a character.
 */
namespace PersonalUIItemDb
{
	/** The server and character logged in; empty: none. */
	FString CurrentServer();
	FString CurrentCharacter();

	/** The characters saved for this server, by name, the one logged in among them. */
	TArray<FString> SavedCharacters();
	/** A character's items: the one logged in as it is now, another as saved (read from its file now). */
	bool GetCharacter(const FString& Name, FCharacter& Out);
	/** Goes up with every change of any character of this server in this client (items, details, storage, an import, a removal). */
	uint64 Revision();
	/** Removes a saved character of this server (not the one logged in). False with a reason. */
	bool RemoveCharacter(const FString& Name, FString& OutWhy);

	/**
	 * The Virindi Global Inventory import (PersonalUIItemDbImport.h): the file read and converted on a worker, then a character a
	 * tick named and saved; the characters of this server only, the one logged in and those saved already skipped, an imported one
	 * marked until it logs in. Ends with one chat line (ChatLine, or FailedLine for a file that is not SQLite or has no ObjectData).
	 * False with a reason when it cannot start (one running, no character logged in).
	 */
	bool StartImport(const FString& Path, FString& OutWhy);
	bool IsImporting();
	/** The last import's chat line. */
	FString LastImportLine();

	/**
	 * The client's side, once per tick (UPersonalNewInterfaceSubsystem). Runs while in the world with the new interface on and
	 * Enable Global Inventory on: at the start (a login, the option on again) the character's file is read on a worker, then the
	 * packs and worn items are compared with it, and again whenever the session's inventory counter moves (at most twice a second).
	 * A change is saved 10 s after it, on a worker; at a logout or when it stops, at once.
	 */
	void Tick();
	/** The client quits: the logged-in character written at once. */
	void Shutdown();
	bool IsRunning();
	/** One line for the log and the console. */
	FString Describe();

	/** Tests: the server and character as if logged in, and the store in memory (nothing from the client); empty server: none. */
	void SetSessionForTests(const FString& Server, const FString& Character);
	/** The logged-in character in memory (tests and the console); null: none. */
	const FCharacter* Current();
	FCharacter* CurrentForTests();
	/** Tests: one look of the quiet appraisals at Now, with the other quiet appraisals out (OtherQuiet) and the request sent by Send. */
	void StepForTests(double Now, const TSet<int32>& OtherQuiet, TFunctionRef<void(int32 Guid)> Send);
	/** Tests: the storage open now (its items are appraised after the character's own); 0: none. */
	void SetOpenStorageForTests(int32 Guid);
	/**
	 * Tests: one look at the open outside container as the client's tick does, with stand-ins for the session: the container open
	 * (0: none), the character's id, the objects known and the containers' contents.
	 */
	void WatchStorageForTests(int32 OpenGuid, int32 PlayerGuid, const TMap<int32, FACEWorldObject>& Objects,
		const TMap<int32, TArray<FACEContainerItemRef>>& Contents, double Now);
	/** Tests: an appraisal reply of the session. */
	void TakeReplyForTests(const struct FACEAppraisalInfo& Info);
	void ResetForTests();
}
