#pragma once

#include "CoreMinimal.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"

/**
 * New interface, stage E5 run 2 (decided by gvbz, 2026-11-28 and 2026-11-29): the Keybinds page's model.
 * - The page edits only the new interface's key set (PersonalNewInterfaceKeys::ESet::NewInterface: [ACE.InputBindings] while it is the
 *   active set, and [Personal.InputBindings.NewInterface]). The retail set ([Personal.InputBindings.Retail] while the new interface is
 *   on) is never written here, by Defaults or by a key file.
 * - Groups: Main Menu, Movement, Camera, Combat, UI, Emotes. Main Menu has one command per tab of the main menu window (each section,
 *   then its pages, from PersonalUIMenu::Sections(); Keybinds excepted), so a tab added later gets its command. The other groups are
 *   ACEInputBindings::Actions() by their page, less the removed commands; retail's Character Settings group is gone.
 * - The removed commands (RemovedKeys) are never shown, never bound in the new set and so never heard while the new interface is on.
 * - A command has four slots: Key 1 (0), Key 2 (1), a third key (2, retail's third column, not shown) and Gamepad (3). A third key is
 *   kept until Key 1 or Key 2 of that command is changed; then it is cleared.
 * - UI fixes (gvbz, 2026-12-08): no Apply and no Reset. A key set at the capture, a key file loaded and Defaults (DefaultSet()) take
 *   effect at once: the page's copy of the set (Draft) is saved as the new set and made the active keys; the file is written by
 *   PersonalUISettingsSave, a second after the last change.
 * - The lock: while a Keybinds page exists (shown, pinned or not), ACEInputBindings is in its edit mode as under retail's keyboard
 *   window, so game keys do nothing; PersonalUIMouseLook stops world clicks. The last page gone ends it.
 * - Capture: a click on a key cell waits for the next key or combination as retail's key selector does (modifiers, mouse buttons and
 *   the wheel; the gamepad column takes gamepad buttons and sticks, held gamepad buttons as modifiers). Escape ends the wait with no
 *   change; Backspace alone clears the cell. A chord another command of the same context already has is asked about in a question
 *   window; Yes moves it (retail's rule: one chord, one command per context), No leaves both as they are.
 * - Key files: the new interface's own, in their own folder (KeyFileFolder) with their own form (a first line of their own,
 *   KeyFileHeader, and the .nikeys ending). A file without that first line (a retail .keymap) is refused with a line saying why.
 */
namespace PersonalUIKeybinds
{
	using FKeySet = PersonalNewInterfaceKeys::FKeySet;

	inline constexpr int32 SlotKey1 = 0;
	inline constexpr int32 SlotKey2 = 1;
	inline constexpr int32 SlotThird = 2;
	inline constexpr int32 SlotGamepad = 3;
	/** The table's three columns: Key 1, Key 2, Gamepad. */
	inline constexpr int32 ShownSlots[3] = {SlotKey1, SlotKey2, SlotGamepad};

	// --- Commands --------------------------------------------------------------------------------------------------------------
	/** Main Menu, Movement, Camera, Combat, UI, Emotes, Shortcut Bars. */
	TConstArrayView<const TCHAR*> Groups();
	inline constexpr int32 GroupMainMenu = 0;
	/**
	 * The Shortcut Bars (2026-11-29): the main bar's 48 places (Slot 1 to 48, by row and place as the bar shows them), Next Page and
	 * Previous Page, then retail's Shortcut 1 to 18 (the auxiliary bar's), back in the new set with no default key.
	 */
	inline constexpr int32 GroupShortcutBars = 6;

	struct FCommand
	{
		FKey Key;
		/** In title case, as the page shows it. */
		FString Label;
		int32 Group = 0;
		/** ACEInputBindings' context (0, or melee 2, missile 4, magic 8). */
		int32 Context = 0;
	};
	/** Every command the page shows, by group in the groups' order, each group in its own order. */
	const TArray<FCommand>& Commands();
	TArray<FCommand> CommandsOf(int32 Group);
	const FCommand* FindCommand(FKey Key);

	/** A tab of the main menu window and its command: the section, the page (INDEX_NONE for the section's own command). */
	struct FTabCommand
	{
		int32 Section = INDEX_NONE;
		int32 Page = INDEX_NONE;
		FKey Key;
		FString Label;
	};
	/** From the menu's own tab list, in its order, Keybinds excepted. */
	const TArray<FTabCommand>& TabCommands();
	/** The page commands' actions (the sections' own are PersonalNewInterfaceKeys' labels), appended to ACEInputBindings::Actions(). */
	TArray<ACEInputBindings::FAction> PageActions();
	/** A page command's id: personal.<Section>.<Page without spaces>. */
	FKey PageActionKey(const FString& Section, const FString& Page);
	/** Opens the main menu window on a tab command's tab (a second press on the tab shown closes the window). */
	void RunTabCommand(const FTabCommand& Command, const TCHAR* Source);

	/** The commands removed from the new set (gvbz, 2026-11-29; his Show / Hide Interface, 2026-12-08). */
	const TSet<FKey>& RemovedKeys();
	bool IsRemoved(FKey Key);

	/** The key's name as retail's keyboard window shows it (L Shift, Num Enter, Alt+A, RT+A, ...); empty for none. */
	FString KeyText(const FInputChord& Chord, const TArray<FKey>& ControllerModifiers = {});
	/** Labels in title case by the README's rule, also after an opening bracket. */
	FString Title(const FString& Label);
	/**
	 * Stage F side item 2 (gvbz, 2026-11-29): a key's name as the page shows it when the name does not fit its cell. The forms
	 * from the longest to the shortest: the name itself first, then each shortening in turn (Middle Mouse Button to Middle Mouse,
	 * Mouse Wheel Up to Wheel Up, Left and Right to L and R). The saved key is never changed.
	 */
	TArray<FString> ShortForms(const FString& Name);

	// --- Sets ------------------------------------------------------------------------------------------------------------------
	/**
	 * The new interface's default set: the one own table in code (PersonalUIKeybindsDefaults.cpp). gvbz's set (2026-12-16): every key
	 * of his key file; every other command has none; Alt+Z blocked.
	 */
	FKeySet DefaultSet();
	/**
	 * The default set as it was before 2026-12-16 (retail's defaults, less the removed commands, plus the tab commands' and the slot
	 * rows' keys): the keys the upgrades of older stored sets take, so a player's own set never takes keys from the new defaults.
	 */
	FKeySet UpgradeDefaultSet();
	/** The tab commands' default keys: the section's label and the chords, in slot order. */
	struct FTabDefault
	{
		const TCHAR* Label;
		TArray<FInputChord> Chords;
	};
	TConstArrayView<FTabDefault> TabDefaults();
	/** The Shortcut Bars' slot defaults (the Action Deck's rows: 1 to =, then Ctrl, Shift, Alt), in the default table. */
	struct FSlotDefault
	{
		FKey Command;
		FInputChord Chord;
	};
	TArray<FSlotDefault> SlotDefaults();
	/** Clears every slot of the removed commands. */
	void DropRemoved(FKeySet& Set);
	/**
	 * Interface v179 fixes: clears each key of a command in retail's QuickslotContext (Shortcut 1 to 18, Create shortcut) whose chord a
	 * Shortcut Menu slot has (retail's command would win the key). Done when a set is applied: a swap, a start, Load File, Defaults; not
	 * on a single key change. Returns how many keys were cleared; a line per key is added to Report.
	 */
	int32 ClearShortcutClashes(FKeySet& Set, TArray<FString>* Report = nullptr);
	/** Hide UI's default key in the new set (Hide UI fixes, 2026-12-08): Alt+X. It is more specific than Move backward's X. */
	FInputChord HideUIChord();
	/**
	 * Hide UI fixes (2026-12-08): his Show / Hide Interface is a removed command, so its Alt+Z would reach Strafe left's Z. Where no command
	 * of context 0 has Alt+Z, the set gets a blocked binding (retail's DoNothing, group MovementCommands) on it, so Alt+Z does nothing. A key
	 * put on Alt+Z later takes the block away (ACEInputBindings::Set's rule). True when the block was added.
	 */
	bool BlockInterfaceKey(FKeySet& Set);
	/**
	 * The commands that got retail's default keys in Thwargle's v168 and v174 (version 7): Previous selection, Closest player, Help,
	 * Plugin Manager, Chat window 1 to 4, Hold alternate camera, the four Alternate camera: rotate commands, Toggle classic rendering.
	 */
	TArray<FKey> V179Commands();
	/**
	 * Run 2's one-time change of a set saved before it (item 12): the removed commands dropped, every tab command added (empty), and
	 * the tab commands' default keys put where the key is free in its context and the slot is empty. The rest stays. Lines describing
	 * what changed are added to Report. FromVersion: the set's KeySetVersion; a set at 3 or later gets only the removed commands dropped
	 * (version 4, 2026-11-29: Shortcut 17 and 18 have no command, their keys are cleared), so a key the player changed stays.
	 * Version 5 adds Find Target's Ctrl+F; version 6 adds Hide UI's Alt+X and the Alt+Z block, each where the key is free. Version 7
	 * adds the default set's keys of V179Commands, on a command with no key, each where the key is free in its context. Version 8
	 * (2026-12-12) drops World panel's keys (a removed command now).
	 */
	void Upgrade(FKeySet& Set, TArray<FString>* Report = nullptr, int32 FromVersion = 0);
	/** At start, once ([Personal.NewInterface] KeySetVersion): Upgrade on the stored or active new set. Returns the report's lines. */
	TArray<FString> UpgradeAtStart();
	inline constexpr int32 KeySetVersion = 8;

	/** The new set as it is in effect now (the active keys, or the stored set, or the first new set when there is none yet). */
	FKeySet InEffect();

	// --- The page's set (in effect at once since UI fixes) ----------------------------------------------------------------------
	const FKeySet& Draft();
	FInputChord DraftChord(FKey Command, int32 Slot);
	TArray<FKey> DraftModifiers(FKey Command, int32 Slot);
	/** The command and slot of the draft that already has this chord in the command's context (not the slot itself). */
	struct FConflict
	{
		FKey Command;
		int32 Slot = INDEX_NONE;
	};
	TOptional<FConflict> FindConflict(FKey Command, int32 Slot, const FInputChord& Chord, const TArray<FKey>& ControllerModifiers);
	/**
	 * Sets a slot: the chord leaves any other command of the context (retail's rule); Key 1 or Key 2 clears the third key. In effect at
	 * once: saved as the new set and made the active keys when the new set is active.
	 */
	void SetDraft(FKey Command, int32 Slot, const FInputChord& Chord, const TArray<FKey>& ControllerModifiers = {});
	void ClearDraft(FKey Command, int32 Slot);
	/**
	 * Puts a chord in a slot of a set, as ACEInputBindings::Set does: it leaves every other command of the context and the context's
	 * do-nothing list first. The one rule for a key set on the page and for Quick-show's key (PersonalNewInterfaceKeys::KeepQuickShowKey).
	 */
	void PutChord(FKeySet& Set, FKey Command, int32 Slot, const FInputChord& Chord, const TArray<FKey>& Mods);
	/** The default set, in effect at once. */
	void Defaults(const TCHAR* Source);
	/**
	 * Changes with every change of the set (a key set, a file loaded, Defaults) and with the lock. UI fixes (2026-12-08): not with a
	 * row selected or a key cell's wait; the page updates its file name line in place and builds nothing for it.
	 */
	int32 Revision();
	/** The file name the page shows (the draft's key file, or empty). */
	FString FileName();

	// --- The lock --------------------------------------------------------------------------------------------------------------
	void AcquireLock();
	void ReleaseLock();
	bool IsLocked();

	// --- Capture ---------------------------------------------------------------------------------------------------------------
	/** Waits for the next input for a cell. */
	void BeginCapture(FKey Command, int32 Slot);
	void CancelCapture();
	bool IsCapturing();
	bool IsCapturing(FKey Command, int32 Slot);
	/**
	 * Stage F side item 4: the command whose row was clicked last (a click on one of its cells or on its row), shown as the selected
	 * row while its cell waits for a key and after it, until another row is clicked. Invalid: none.
	 */
	FKey SelectedCommand();
	void SelectCommand(FKey Command);
	/** Ends a wait with this chord as a player's input would (the conflict question included). Escape cancels, Backspace alone clears. */
	void FinishCapture(const FInputChord& Chord, const TArray<FKey>& ControllerModifiers, const TCHAR* Source);
	/**
	 * The Shortcut Bars (2026-11-29): up to three keys in a combination. In the key columns a keyboard key held before the last key is a
	 * held key (kept in the binding's held-key list, as the gamepad column's held buttons), so V+1 and Ctrl+V+1 can be set; the modifiers
	 * and the held keys count together, at most two before the last key. A held key that has a command of its own is asked about.
	 */
	inline constexpr int32 MaxComboKeys = 3;
	/** The keys a chord with held keys takes (the modifiers, the held keys, the key). */
	int32 ComboKeys(const FInputChord& Chord, const TArray<FKey>& HeldKeys);
	/**
	 * Set Key... (the Shortcut Bars' slot menu): Settings on Keybinds, the command's group shown, its row selected and scrolled into view,
	 * its Key 1 cell waiting for a key. The page reads it when it builds (TakeFocus).
	 */
	void FocusCommand(FKey Command, const TCHAR* Source);
	/** The page's side: the command to focus (once), or none. */
	bool TakeFocus(FKey& OutCommand);
	bool HasFocusPending();

	// --- Key files -------------------------------------------------------------------------------------------------------------
	FString KeyFileFolder();
	inline constexpr const TCHAR* KeyFileExtension = TEXT(".nikeys");
	inline constexpr const TCHAR* KeyFileHeader = TEXT("[ACUnreal.NewInterfaceKeys]");
	/** The key files in the folder (every file there, so one of another kind is refused when chosen), full paths, sorted. */
	TArray<FString> KeyFiles();
	/** The path Save As writes for a name (relative to the folder, the ending added). */
	FString SavePath(const FString& Name);
	/** Writes the draft. False with Error when it cannot. */
	bool SaveFile(const FString& Path, FString& Error);
	/** Reads a key file, in effect at once. False with Error (the line saying why) when it is not one of the new interface's. */
	bool LoadFile(const FString& Path, FString& Error);
	/** Shows a line in the game's notice area (the chat's system line); in tests, collected. */
	void Notice(const FString& Line);

	// --- Dialogs (question windows in the new look) -----------------------------------------------------------------------------
	/** Load File...: the files in a drop-down, Load or Cancel. */
	void AskLoad();
	/** Save As...: the name in a field, Save or Cancel; an existing file asks before it is overwritten. */
	void AskSave();

	// --- Tests -----------------------------------------------------------------------------------------------------------------
	struct FEnv
	{
		/** Questions: called instead of the question window (Answer is called with a button, or never). */
		TFunction<void(const FString& Text, const TArray<FString>& Buttons, TFunction<void(const FString&)> Answer)> Ask;
		TArray<FString>* Notices = nullptr;
		FString Folder;
	};
	void SetEnvForTests(const FEnv* Env);
	void ResetForTests();
	/** Tests: the draft's key file name as shown (the picture's example). */
	void SetFileNameForTests(const FString& Name);
	/** Tests: the draft itself. */
	void SetDraftForTests(const FKeySet& Set);
	FString Describe();
}
