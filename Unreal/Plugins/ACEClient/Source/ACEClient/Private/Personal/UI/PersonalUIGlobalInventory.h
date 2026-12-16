#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIGlobalInventoryRules.h"

/**
 * New interface, Global Inventory (2026-12-09): what the Global Inventory window shows, with no Slate. Reads the item database build's store
 * (PersonalUIItemDb.h); the rules are the plugin's (PersonalUIGlobalInventoryRules.h).
 * - Options, per computer ([Personal.UI] in GameUserSettings): Appraise Items Automatically and Search Containers While Open (both on at
 *   first); the filter, the boxes, the sort and the window's last tab (shared by all characters).
 * - Rows: the logged-in character's from the store in memory, built again when the store's Revision moves (at most twice a second);
 *   another character's read on a worker when its file changed (its time stamp), built once. Nothing is read while nothing asks.
 * - The result: the rows that pass the filter, in the sort's order, up to 5,000; worked out only when the rows, the filter or the sort
 *   change.
 */
namespace PersonalUIGlobalInventory
{
	using PersonalUIGlobalInventoryRules::FRow;
	using PersonalUIGlobalInventoryRules::FFilter;
	using PersonalUIGlobalInventoryRules::FSort;

	// --- Options ---
	bool AppraiseAutomatically();
	void SetAppraiseAutomatically(bool bOn, const TCHAR* Why);
	bool SearchContainers();
	void SetSearchContainers(bool bOn, const TCHAR* Why);

	enum class ETab : uint8
	{
		Inventory,
		Characters,
		Settings,
	};
	inline constexpr int32 NumTabs = 3;
	/** "Global Inventory", "Characters", "Settings". */
	const TCHAR* TabName(ETab Tab);
	ETab LastTab();
	void SetLastTab(ETab Tab);

	const FFilter& Filter();
	void SetFilter(const FFilter& Filter, const TCHAR* Why);
	const FSort& Sort();
	void SetSort(const FSort& Sort, const TCHAR* Why);
	/** Reset: the filter, the boxes and the sort cleared. */
	void Reset(const TCHAR* Why);
	/** A click on a head (the Info cycle with weapons listed). */
	void ClickHead(PersonalUIGlobalInventoryRules::EColumn Column);

	// --- The rows and the result ---
	/** Looks for changes (the window's tick while it is open): the store's Revision, other characters' files. */
	void Update();
	struct FResult
	{
		/** All rows (every character's). */
		TArray<FRow> Rows;
		/** The shown rows: indices into Rows, filtered and sorted, up to 5,000. */
		TArray<int32> Shown;
		int32 Matches = 0;
		int32 Characters = 0;
		/** The filter's error ("Close the quoted search phrase."). */
		FString Error;
		/** Goes up with every new result (the window builds its rows again only then). */
		int32 Serial = 0;
		bool bWeaponsListed = false;
	};
	const FResult& Result();
	/** The count at the right of the first row. */
	FString CountText();
	/** The rows worked out (tests: how often). */
	int32 NumRowBuilds();
	int32 NumSearches();

	/** A click on a shown row: selected, its description in chat, and the item selected in the world when it is this character's. */
	void ClickRow(int32 ShownIndex);
	/** The selected row (its character, storage and id), or none. */
	bool IsSelected(const FRow& Row);
	/**
	 * The item database's record of a shown row, for its hover card: the logged-in character's from the store in memory, another
	 * character's from its file as last read. bLive: the logged-in character's item outside a storage (the client may know it).
	 */
	bool RecordOf(int32 ShownIndex, PersonalUIItemDb::FItem& Out, bool& bLive);
	/** A row of this character, storage and id is shown now. */
	bool IsShown(const FString& Character, const FString& Storage, int32 Guid);
	/** Export JSON: the shown rows to Saved/Personal/Inventory/Export/<server> <time>.json; the file's path, or empty. */
	FString ExportShown(const TCHAR* Why);

	// --- Characters ---
	struct FCharacterLine
	{
		FString Name;
		int32 Items = 0;
		/** "Now", "Imported", "12 min ago", "3 h ago", "2 days ago". */
		FString Updated;
		bool bLoggedIn = false;
	};
	TArray<FCharacterLine> CharacterLines();
	/** "Now" under 2 min, minutes under 2 h, hours under 2 days, then days (the plugin's age, main.lua 1896). */
	FString AgeText(int64 Seconds);
	bool CanRemove(const FString& Name);
	/** Asks Remove <Name>'s Saved Items? (the question window); the answer removes it. */
	void AskRemove(const FString& Name);
	bool Remove(const FString& Name, const TCHAR* Why);

	// --- Settings ---
	bool CanImport();
	/** The file picker for a .db (Find Target's own dialog, as Autopack's import), then the item database build's import. */
	void ImportWithPicker(const TCHAR* Why);
	bool ImportFile(const FString& Path, const TCHAR* Why);

	// --- Tests ---
	/** The options in memory only (the tests), back to their defaults. */
	void ResetForTests(bool bMemoryOnly);
	void SetPickerAnswerForTests(TOptional<FString> Path);
	/** What the row click and the export did (tests): chat lines, the object selected in the world. */
	const TArray<FString>& ChatForTests();
	int32 SelectedInWorldForTests();
	/** Answers the next question window at once (tests): true accepts. */
	void SetQuestionAnswerForTests(TOptional<bool> bAccept);
	/** The Remove question asked last. */
	const FString& LastQuestionForTests();
	void Log(const FString& Line);
	FString Describe();
}
