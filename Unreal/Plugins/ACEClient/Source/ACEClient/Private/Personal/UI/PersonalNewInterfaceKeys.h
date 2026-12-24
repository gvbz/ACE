#pragma once

#include "CoreMinimal.h"
#include "ACEInputBindings.h"

class APlayerController;

/**
 * New interface keys:
 * - Eight own actions on the UI page of the keyboard layout window (the seven sections and the compass), with no default
 *   keys. Stage D1 renamed Journal to Quests and Map to World (RenameActions moves the player's keys once) and removed Books
 *   (RemoveActions removes its saved keys; gvbz, 2026-11-26).
 *   Appended to ACEInputBindings::Actions(); Save As... skips them (ACERetailKeymap.cpp).
 * - Two key sets, Retail and NewInterface. The active one is ACEInputBindings' own ([ACE.InputBindings]); the other is kept in
 *   [Personal.InputBindings.Retail] or [Personal.InputBindings.NewInterface] of GameUserSettings.ini. A swap uses only the public
 *   functions of ACEInputBindings. Which set is active is in [Personal.NewInterface] ActiveKeySet, with PendingKeySet while a swap runs.
 */
namespace PersonalNewInterfaceKeys
{
	/**
	 * The two labels: Backpack, then Compass. Ids are ACEInputBindings::Action("personal.<Label>"). 2026-11-30 (gvbz, audit): the
	 * commands of the other six sections (Community, Spells, Character, Quests, World, Settings) are removed; every page tab keeps its
	 * own command (PersonalUIKeybinds::PageActions).
	 */
	extern const TCHAR* const Labels[2];
	FKey ActionKey(const TCHAR* Label);
	/** Appended once to ACEInputBindings::Actions(). */
	TArray<ACEInputBindings::FAction> Actions();
	/**
	 * The wiki window's entry (2026-12-05; PersonalUIWiki::KeyCommand, named Wiki Window, in the UI group, no key at first): what a
	 * press does. The window opens, closes, or comes back from minimized; nothing while the option is off.
	 */
	void RunWikiKey(const TCHAR* Source);

	/**
	 * Run 2: the Settings section's Keybinds page holds ACEInputBindings' edit mode (its lock) while it is shown. Retail's keyboard
	 * window ends that mode on every refresh while its own window is closed; it leaves it while this is true (RefreshKeyboardOverlays).
	 */
	bool IsEditHeld();
	/**
	 * A key that a binding may have held with its key (V of V+1 on a Shortcut Menu slot; a gamepad button): a gamepad button, or a
	 * keyboard key that is not Shift, Ctrl, Alt or Cmd. No mouse button and no touch. One rule for a binding made and a binding read
	 * from the settings file (ACEInputBindings' FBinding and Load).
	 */
	bool IsHeldKey(FKey Key);
	/** Called at the end of UACEUIGameplayBinder::PollInterfaceKeyboardActions, so the keys get the same gating as the retail panel keys. */
	void Poll(APlayerController* PC);

	enum class ESet : uint8
	{
		Retail,
		NewInterface,
	};
	const TCHAR* SetName(ESet Set);

	/** One whole key set: every action and slot with its gamepad modifiers, the blocked bindings and the keymap file name. */
	struct FKeySet
	{
		struct FSlot
		{
			FInputChord Chord;
			TArray<FKey> ControllerModifiers;
		};
		TMap<FKey, TArray<FSlot>> Bindings;
		TArray<ACEInputBindings::FBlockedBinding> Blocked;
		FString KeymapFileName;

		bool operator==(const FKeySet& Other) const;
		/** The first difference, for test messages; empty when equal. */
		FString Difference(const FKeySet& Other) const;
	};

	/** The keys ACEInputBindings uses now. Not while the keyboard layout window edits a draft. */
	FKeySet ReadActive();
	/** Makes Set the active keys (BeginEdit, Set every action and slot, ReplaceBlockedBindings, SetKeymapFileName, Commit). False while editing. */
	bool ApplyActive(const FKeySet& Set);
	void Save(ESet Which, const FKeySet& Set);
	bool Load(ESet Which, FKeySet& Set);
	/** The first new set: the player's keys with the new interface's defaults on top (B on Backpack, which frees B from Lie down). */
	FKeySet MakeFirstNewSet(const FKeySet& Player);

	ESet ActiveSet();
	/** Quick-show pinned windows (hold): ACE.QuickShowUI. */
	FKey QuickShowKey();
	/**
	 * Quick-show always has a key in AC++ (gvbz, 2026-12-22): a set with none in Key 1 to Key 3 (the gamepad slot does not count) gets
	 * Left Control in Key 1, taken from the do-nothing list and from any other command of the context that holds it alone
	 * (PersonalUIKeybinds::PutChord). A command with a key keeps it. Its plain keys are then taken off the do-nothing list of every group;
	 * entries with a modifier stay. Writes a log line for each; true when it acted.
	 */
	bool KeepQuickShowKey(FKeySet& Set);
	/**
	 * The same for the active keys, from every poll while AC++ is on: at the start, after the switch and after a retail keymap import
	 * (it changes the keys while they are edited; its OK makes them active). Nothing while keys are edited or the retail set is active.
	 */
	bool KeepActiveQuickShowKey();

	/** Stores the active keys as their set and makes To active. False, and nothing changes, while the keyboard layout window is open. */
	bool Swap(ESet To);
	/** At start: finishes a swap that was stopped between committing the keys and storing the marker. */
	void CheckAtStart();

	/** The renamed actions (stage D1): old label, new label. */
	struct FRename
	{
		const TCHAR* From;
		const TCHAR* To;
	};
	TConstArrayView<FRename> Renames();
	/** The sections that hold key lines: [ACE.InputBindings] (the active set) and the two stored sets. */
	TArray<FString> KeySections();
	/**
	 * At start, before the key sets are used: moves the keys of the renamed actions (Journal to Quests, Map to World) to their new
	 * ids in every key section. First every old line is copied to its new id where the new id has no line yet, and the file is
	 * written; then the old lines are removed, and the file is written again. A stop between the two loses nothing: the next start
	 * copies nothing (the new lines are there) and removes the old ones. With nothing left to move it changes nothing. Reloads the
	 * active keys when [ACE.InputBindings] changed. bStopAfterCopy (tests) stops after the first write. Returns the lines changed.
	 */
	int32 RenameActions(bool bStopAfterCopy = false);

	/** The removed actions: Books (stage D1), and the six section commands (2026-11-30). */
	TConstArrayView<const TCHAR*> RemovedLabels();
	/**
	 * At start, before the key sets are used: removes the saved key lines of the removed actions from every key section, and
	 * writes the file. Each line is removed on its own, so a stop in the middle loses nothing a player has: the next start
	 * removes the rest, and with nothing left it changes nothing. Reloads the active keys when [ACE.InputBindings] changed.
	 * StopAfter (tests) stops after that many lines. Returns the lines removed.
	 */
	int32 RemoveActions(int32 StopAfter = INDEX_NONE);
}
