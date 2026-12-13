#pragma once

#include "CoreMinimal.h"
#include "Framework/Commands/InputChord.h"
#include "Personal/UI/PersonalUIRecoveryOptions.h"

class FJsonObject;

/**
 * New interface, the Shortcut Bars (decided by gvbz, 2026-11-28 and 2026-11-29; the analysis report 2026-11-29_UI_ShortcutBars_Analysis):
 * the slot model and its file, with no Slate and no client, so it can be tested alone.
 * - The main bar: 8 pages of 48 places (4 rows of 12). A place is counted from the bottom row (row 1, places 1 to 12) upwards: the rows
 *   the player shows (Shortcut Bar Rows, 1 to 4) are the lowest ones, a fourth row is drawn on top. A row not shown keeps its slots.
 * - A slot holds what the Action Deck's can: an item, a spell, a melee or missile attack at a height, target self, or a macro.
 * - Keys are not here: they belong to the places (commands of the new interface's key set), so a swap leaves them where they are.
 * - One file per server and character: Saved/Personal/ShortcutBars/<MD5 of the server's name>.<the character's id as 8 hex>.json.
 *   It starts empty: nothing is read from the Action Deck.
 */
namespace PersonalUIShortcuts
{
	inline constexpr int32 Columns = 12;
	inline constexpr int32 MaxRows = 4;
	inline constexpr int32 DefaultRows = 3;
	inline constexpr int32 Places = Columns * MaxRows;
	inline constexpr int32 Pages = 8;
	/** The Auxiliary Menu (2026-11-29): the server's shortcuts 1 to 16, two rows of eight (17 and 18 are not shown; the server keeps them). */
	inline constexpr int32 AuxSlots = 16;
	inline constexpr int32 AuxColumns = 8;
	/** Retail's shortcut slots on the server. */
	inline constexpr int32 RetailShortcuts = 18;
	/** The main pack's icon (target self), as the Action Deck draws it. */
	inline constexpr int32 MainPackIcon = 0x06004CF7;
	/** The macro limits (the Action Deck's, ParseMacro and BindMacro). */
	inline constexpr int32 MaxMacroName = 80;
	inline constexpr int32 MaxMacroDelayMs = 3600000;

	enum class EKind : uint8
	{
		Empty,
		Item,
		Spell,
		Melee,
		Missile,
		Self,
		Macro,
		/** After-merge build 4a: casts the held magic caster's own spell; keeps the last spell it had (Spell, Name, Icon). */
		Wand,
		/** After-merge build 4a: an element changer (Element, PersonalUIShortcutElements.h): switches the page's war spells to its element. */
		Changer,
		/** Automation build 3: Buff Sequence (PersonalUIBuffSequence.h): casts the self buffs in the slots after it; bAutocast is its Autocast row. */
		Buffs,
		/** Automation build C: the recovery functions (PersonalUIRecovery.h): Recovery holds the options, RecoveryItems the items; bAutocast. */
		HealthRecovery,
		StaminaRecovery,
		ManaRecovery,
		/**
		 * Plan 51: Summon (PersonalUISummon.h): uses the default essence of Essences (the top entry); bAutocast and bAutofill are its
		 * Autocast and Autofill Spirit, FillBelow its Autofill Spirit Below.
		 */
		Summon,
	};
	const TCHAR* KindName(EKind Kind);
	/** Automation build C: a recovery function's slot, and its vital. */
	bool IsRecovery(EKind Kind);
	TOptional<PersonalUIRecovery::EVital> VitalOf(EKind Kind);
	EKind RecoveryKind(PersonalUIRecovery::EVital Vital);
	EKind KindFromName(const FString& Name);

	/** ACEAttackHeight: High 1, Medium 2, Low 3. */
	inline constexpr int32 HeightHigh = 1;
	inline constexpr int32 HeightMedium = 2;
	inline constexpr int32 HeightLow = 3;
	/** "Low", "Medium", "High". */
	const TCHAR* HeightWord(int32 Height);

	/**
	 * Automation build B (gvbz, 2026-12-06): an entry of a slot's item list (PersonalUIItemList.h): the item's id, which tells whether it
	 * is carried, and its look and name, so a row can be drawn while it is not.
	 */
	struct FListItem
	{
		int32 Guid = 0;
		int32 ClassId = 0;
		FString Name;
		int32 Icon = 0;
		int32 Overlay = 0;
		int32 Underlay = 0;
		int32 Effects = 0;
		int32 ItemType = 0;
		/**
		 * Automation build C: a Recovery Items row: what it is (PersonalUIRecovery::ERole; a kit or food row stands for its whole class) and the
		 * vital a kit or food restores (PersonalUIRecovery::EVital + 1; 0: none). Written only when set ("role", "vital").
		 */
		int32 Role = 0;
		int32 Vital = 0;
		/**
		 * Plan 51: a spell row of Auto Buff's Additional Spells and Items: the spell's id (Guid 0; "spell"). The spell stands for its family,
		 * cast at the level rule of the planner (PersonalUIAutoBuffPlan).
		 */
		int32 Spell = 0;
		bool IsSpell() const { return Spell > 0 && Guid == 0; }
		bool operator==(const FListItem& Other) const;
		bool operator!=(const FListItem& Other) const { return !(*this == Other); }
	};

	struct FSlot
	{
		EKind Kind = EKind::Empty;
		/** An item's id when it was put there (the match prefers it). */
		int32 Guid = 0;
		int32 Spell = 0;
		int32 Height = HeightMedium;
		/** The item's match (class id, or the icon without one; its type and name) and its look; a spell's or macro's name and icon. */
		int32 ClassId = 0;
		FString Name;
		int32 Icon = 0;
		int32 Overlay = 0;
		int32 Underlay = 0;
		int32 Effects = 0;
		int32 ItemType = 0;
		/**
		 * Package check (2026-12-12): an item's largest stack ("max_stack"; 1: it does not stack), 0: not known (an older file, until the
		 * item is carried). Kept with the slot, as it is needed while the item is not carried.
		 */
		int32 MaxStack = 0;
		FString MacroText;
		int32 MacroDelayMs = 0;
		/** After-merge build 4a: a changer's element (PersonalUIShortcutElements::EElement). */
		int32 Element = 0;
		/**
		 * After-merge build 4b: a summoning essence's slot: Autocast and Autofill Spirit (PersonalUIShortcutAuto.h). Saved with the slot
		 * ("autocast", "autofill"; missing reads as off, the file's version stays 1).
		 */
		bool bAutocast = false;
		bool bAutofill = false;
		/** Automation build 3 changes: a Buff Sequence slot's Buff While Idle row ("idle"; only with Autocast on; missing reads as off). */
		bool bIdle = false;
		/**
		 * Automation build B: a Buff Sequence slot's Casting Items, the default first ("casting_items"; missing reads as none). The slot's
		 * own: kept per character with it, moved with it.
		 */
		TArray<FListItem> CastingItems;
		/**
		 * Automation build C: a recovery function's options ("recovery") and its Recovery Items ("recovery_items"; missing reads as none). The
		 * slot's own: kept per character with it, moved with it.
		 */
		PersonalUIRecovery::FOptions Recovery;
		TArray<FListItem> RecoveryItems;
		/** Plan 51: an Auto Buff slot's Additional Spells and Items, in their order ("added"; spell and item rows). */
		TArray<FListItem> Added;
		/** Plan 51: a Summon slot's Essences, the default first ("essences"), and its Autofill Spirit Below ("fill_below", 1 to 49). */
		TArray<FListItem> Essences;
		int32 FillBelow = 10;

		bool IsEmpty() const { return Kind == EKind::Empty; }
		/** An item slot whose item can be a stack. With MaxStack not known, by its type: equipment other than missile weapons does not stack. */
		bool Stacks() const;
		bool operator==(const FSlot& Other) const;
		bool operator!=(const FSlot& Other) const { return !(*this == Other); }
		/** The name a tooltip shows: the item's or spell's name, "Melee Low", "Target Self", the macro's name; a wand slot's last spell, or
	 *  "Wand Spell" before it had one; a changer's "Element Changer: Fire". */
		FString Title() const;

		static FSlot MakeSpell(int32 SpellId, const FString& Name, int32 Icon);
		static FSlot MakeAttack(bool bMissile, int32 Height);
		static FSlot MakeSelf();
		/** After-merge build 4a: a wand slot, with the held caster's spell when one is known (0: none yet). */
		static FSlot MakeWand(int32 SpellId = 0, const FString& SpellName = FString(), int32 SpellIcon = 0);
		/** After-merge build 4a: the changer of an element (0 to 6). */
		static FSlot MakeChanger(int32 Element);
		/** Automation build 3: a Buff Sequence slot (the Creature Enchantment skill's icon is looked up when it is drawn). */
		static FSlot MakeBuffs();
		/** Automation build C: a recovery function's slot with its first options and no items. */
		static FSlot MakeRecovery(PersonalUIRecovery::EVital Vital);
		/** Plan 51: a Summon slot with no essence, Autofill Spirit Below at StartFillBelow. */
		static FSlot MakeSummon();
		static FSlot MakeMacro(const FString& Name, int32 Icon, const FString& Commands, int32 DelayMs, int32 ItemType = 0);
	};

	// --- Places ----------------------------------------------------------------------------------------------------------------
	/** Row 0 is the bottom row. */
	inline int32 PlaceOf(int32 Row, int32 Column) { return Row * Columns + Column; }
	inline int32 RowOf(int32 Place) { return Place / Columns; }
	inline int32 ColumnOf(int32 Place) { return Place % Columns; }
	inline int32 ClampRows(int32 Rows) { return FMath::Clamp(Rows, 1, MaxRows); }
	/** With Rows shown, the row drawn DisplayRow from the top (0: the top one). */
	inline int32 RowAtDisplay(int32 DisplayRow, int32 Rows) { return ClampRows(Rows) - 1 - DisplayRow; }
	/** The page after Delta steps, 0 to 7: after the last comes the first, and the other way round. */
	int32 WrapPage(int32 Page, int32 Delta);
	/** "Row 2, Slot 1": the command's name on the Keybinds page, in the conflict question and the log (row 1 the bottom row, the slot within its row). */
	FString PlaceLabel(int32 Place);
	/** The Action Deck's row defaults: the bottom row 1 to 9, 0, -, =; row 2 with Ctrl, row 3 with Shift, row 4 with Alt. */
	FInputChord DefaultChord(int32 Place);
	/** The Action Deck's short forms: C+, S+, A+, M+, a held key as V+, then the key (- and = for Hyphen and Equals); empty for none. */
	FString KeyLabel(const FInputChord& Chord, const TArray<FKey>& HeldKeys = {});

	// --- The book: the character's pages ---------------------------------------------------------------------------------------
	struct FBook
	{
		/** Pages * Places slots, page by page. */
		TArray<FSlot> Slots;
		/** The page shown, 0 to 7. */
		int32 Page = 0;
		/**
		 * Automation build 3 changes: the seconds this character was in the world, as this client counted them ("played", written with
		 * the file; not part of ==). The server counts an enchantment's time only while the character is online, so a tracked item
		 * spell's end (ItemEnds) is a value of this clock and holds across logins.
		 */
		double Played = 0.0;
		/**
		 * Automation build 3 changes: the item spells of the Buff Sequences (banes, Impenetrability), which the server puts on the worn
		 * armor and never reports with a time: the spell, and the played second at which the sequences' own last cast of it ends
		 * ("item_casts" of the file: spell and ends). A spell with no entry was never cast by a sequence.
		 * Second changes (gvbz, 2026-12-05): kept per character, shared by every Buff Sequence slot, in place of per slot; a record in a
		 * slot's entry of an older file is taken over when the file is read (the later end of a spell kept in two slots).
		 */
		TMap<int32, double> ItemEnds;

		FBook() { Slots.SetNum(Pages * Places); }
		static bool IsValid(int32 InPage, int32 Place) { return InPage >= 0 && InPage < Pages && Place >= 0 && Place < Places; }
		const FSlot& At(int32 InPage, int32 Place) const;
		FSlot& At(int32 InPage, int32 Place);
		/** The slot at a place of the page shown. */
		const FSlot& Shown(int32 Place) const { return At(Page, Place); }
		int32 NumFilled() const;
		bool operator==(const FBook& Other) const;
	};

	/** The operations; false when nothing changed. */
	bool Set(FBook& Book, int32 Page, int32 Place, const FSlot& Slot);
	bool Clear(FBook& Book, int32 Page, int32 Place);
	/** Slot to slot on one page: the two swap (a filled slot onto an empty one moves). */
	bool Swap(FBook& Book, int32 Page, int32 From, int32 To);
	/** Changes the page shown by Delta, wrapping. */
	bool TurnPage(FBook& Book, int32 Delta);
	/**
	 * Automation build 3 step A (gvbz, 2026-12-06): one Autocast of a kind per character, across all pages: one Buff Sequence slot and one
	 * summoning essence's slot (an item slot) at most. The right is the slot's own flag: a slot cleared, dragged out or bound over gives it up.
	 */
	enum class EAutoKind : uint8
	{
		None,
		Buffs,
		/** Plan 51: the Summon slots (an item slot has no Autocast since). */
		Essence,
		/** Automation build C: one Health Recovery, one Stamina Recovery and one Mana Recovery slot. */
		HealthRecovery,
		StaminaRecovery,
		ManaRecovery,
	};
	EAutoKind AutoKindOf(const FSlot& Slot);
	/** The slot (its index in Slots) of that kind with Autocast on, other than Except; INDEX_NONE for none. */
	int32 AutocastHolder(const FBook& Book, EAutoKind Kind, int32 Except = INDEX_NONE);
	/** Of each kind the first slot in page order with Autocast on keeps it; the others are turned off (Buff While Idle with it). How many. */
	int32 KeepOneAutocast(FBook& Book, TArray<FString>* Problems = nullptr);
	bool SetPage(FBook& Book, int32 Page);
	/** The first empty place of a page among the rows shown, the bottom row first, from the left; INDEX_NONE when full. */
	int32 FirstEmpty(const FBook& Book, int32 Page, int32 Rows);

	/**
	 * Plan 51: the starting Autofill Spirit Below of a new Summon slot and of one made from an old essence slot (the value of
	 * [Personal.UI] AutofillSpiritBelow; PersonalUIShortcutBars sets it when it reads its options). 10 until then.
	 */
	int32 StartFillBelow();
	void SetStartFillBelow(int32 Uses);
	inline constexpr int32 MinFillBelow = 1;
	inline constexpr int32 MaxFillBelow = 49;

	// --- The file --------------------------------------------------------------------------------------------------------------
	inline constexpr int32 FileVersion = 1;
	/** {"version":1,"page":<1 to 8>,"pages":[{"page":n,"slots":[{"place":n,"kind":"spell",...}]}]}: pages and places from 1, filled slots only. */
	TSharedRef<FJsonObject> ToJson(const FBook& Book);
	/** False (with the reason) for another version or a file that is not one; a bad slot is skipped with a line in Problems. */
	bool FromJson(const TSharedPtr<FJsonObject>& Json, FBook& Out, FString& Error, TArray<FString>* Problems = nullptr);
	/** Saved/Personal/ShortcutBars. */
	FString Folder();
	/** <MD5 of the server's name>.<the player's id as 8 hex>.json. */
	FString FileName(const FString& Server, int32 PlayerGuid);
	/** Written through a .tmp file and a move. */
	bool SaveFile(const FBook& Book, const FString& Path);
	/** False when there is no file, or it is not one of the bars' (Error says why; a missing file has an empty Error). */
	bool LoadFile(const FString& Path, FBook& Out, FString& Error);
}
