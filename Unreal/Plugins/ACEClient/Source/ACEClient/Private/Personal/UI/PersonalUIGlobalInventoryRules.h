#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIItemDbStore.h"

/**
 * New interface, Global Inventory: the Global Inventory plugin 1.6.2's rules (main.lua, Oracle of Dereth 2.5.0's), with no Slate
 * and no client. An item of the item database build's store is read with Decal's keys, as the plugin reads the client's records (FView); the plugin's
 * functions keep their names in the comments (main.lua line numbers).
 * - The row of an item: its category (W A C J K S E V O), the four text columns (col1 to col4: Type, Effect, Info, Details), the
 *   description (for chat and the export), the sub-filter tags, Doubles, the numbers Info sorts by; an item without details is a stub.
 * - The filter (parse_text, matches), the sort (sort_key, the descending runs, Info's cycle), the export.
 * Spell names come with the store's items; nothing here reads the client.
 */
namespace PersonalUIGlobalInventoryRules
{
	using PersonalUIItemDb::FItem;

	/** Decal's ObjectClass numbers the rules use (main.lua 237). */
	namespace OC
	{
		inline constexpr int32 MeleeWeapon = 1, Armor = 2, Clothing = 3, Jewelry = 4, Food = 6, Money = 7, Misc = 8, MissileWeapon = 9,
			Container = 10, Gem = 11, SpellComponent = 12, Key = 13, TradeNote = 15, ManaStone = 16, Plant = 17, BaseCooking = 18,
			BaseAlchemy = 19, CraftedCooking = 21, CraftedAlchemy = 22, CraftedFletching = 23, HealingKit = 29, Lockpick = 30,
			WandStaffOrb = 31, Bundle = 32, Foci = 38, Salvage = 39, Ust = 40;
	}

	/**
	 * An item as the plugin reads a record (item_of, main.lua 285): ints, floats and strings by Decal's keys (the appraisal's, then what
	 * the client has without one: equip slots, coverage, overlay and underlay as indices, stack, effects, item type, structure,
	 * workmanship), its class, name (with its material), whether it was appraised, worn, and its spells with their names.
	 */
	struct FView
	{
		explicit FView(const FItem& InItem);
		const FItem& Item;
		const PersonalUIItemDb::FDetails* D = nullptr;

		int64 I(uint32 Key, int64 Default = 0) const;
		bool HasI(uint32 Key) const;
		double F(uint32 Key, double Default = 0.0) const;
		bool HasF(uint32 Key) const;
		FString S(uint32 Key) const;
		int32 Class() const { return Item.Class; }
		const FString& Name() const { return Item.Name; }
		bool Identified() const { return D != nullptr; }
		bool Worn() const { return Item.Place == PersonalUIItemDb::EPlace::Worn; }
		TConstArrayView<int32> SpellIds() const;
		TConstArrayView<FString> SpellNames() const;
	};

	// --- Classification and columns (main.lua 296 to 892) ------------------------------------------------------------------------------
	bool IsWeapon(const FView& It);
	bool IsCloak(const FView& It);
	bool IsArmorClothing(const FView& It);
	bool IsJewelry(const FView& It);
	bool IsSummon(const FView& It);
	bool IsAetheria(const FView& It);
	bool IsRare(const FView& It);
	bool IsSalvage(const FView& It);
	bool IsAmmo(const FView& It);
	/** Armor slots: Head 1, Chest 2, Abdomen 4, Upper Arms 8, Lower Arms 16, Hands 32, Upper Legs 64, Lower Legs 128, Feet 256. */
	int32 ArmorSlots(const FView& It);
	/** W weapons, A armor, C clothing, J jewelry, K cloaks, S summons, E aetheria, V salvage, O others. */
	TCHAR Category(const FView& It);
	FString Col1(const FView& It);
	FString Col2(const FView& It);
	FString Col3(const FView& It);
	FString Col4(const FView& It);
	FString Description(const FView& It);
	/** "|group:tag|group:tag|" (tags, main.lua 907). */
	FString Tags(const FView& It, TCHAR Cat, const FString& C1, const FString& C2);
	bool Doubles(TCHAR Cat, const FString& C4, const FString& Combined);
	/** Weapons' Info numbers (weapon_od, weapon_attack, weapon_melee); unset: none. */
	TOptional<int32> WeaponOD(const FView& It);
	int32 WeaponAttack(const FView& It);
	int32 WeaponMelee(const FView& It);
	/** The spells of the Details column (spells_string) and of a weapon (cantrips_string). */
	FString SpellsString(const FView& It);

	/** Listed with its details ("full"), as a stub (no details yet), or not at all (listing, main.lua 1052). */
	enum class EListing : uint8 { None, Stub, Full };
	EListing Listing(const FView& It);

	// --- Rows -------------------------------------------------------------------------------------------------------------------------------
	struct FRow
	{
		int32 Guid = 0;
		/** The character as saved; the storage's name for an item in a storage ("+Gvbz (Chest)" shown). */
		FString Character;
		FString Storage;
		bool bWorn = false;
		/** No details: drawn in the not-available ink. */
		bool bStub = false;
		TCHAR Cat = TEXT('O');
		/** Item Name, Type, Effect, Info, Details (n, a, b, c, d). */
		FString Name, Type, Effect, Info, Details;
		FString DescriptionText;
		FString Tags;
		bool bDouble = false;
		/** Info's numbers: workmanship (salvage: work times 100), OD, attack, melee defense. */
		TOptional<int32> Work, OD, Attack, Melee;
		// The icon (the store's).
		int32 Icon = 0, Overlay = 0, Underlay = 0, Effects = 0, ItemType = 0, Stack = 1;
		/** The searched text: lower case Item Name, Type, Details, Effect, Info and the character (low, main.lua 1210). */
		FString Search;
		/** The Character column: "+Gvbz", "+Gvbz (worn)", "+Gvbz (Chest)". */
		FString CharacterText() const;
	};

	/** The row of an item (build_row, main.lua 1027); false: not listed. */
	bool BuildRow(const FItem& Item, const FString& Character, const FString& Storage, FRow& Out);

	// --- The filter (parse_text, matches, main.lua 1148 to 1251) -------------------------------------------------------------------------
	struct FQuery
	{
		TArray<FString> Phrases;
		/** A word and how often it must appear (word*2). */
		TArray<TPair<FString, int32>> Terms;
		/** "Close the quoted search phrase." for an open quote. */
		FString Error;
		bool IsEmpty() const { return Phrases.Num() == 0 && Terms.Num() == 0; }
	};
	FQuery ParseText(const FString& Text);

	inline constexpr int32 NumCategories = 9;
	/** The categories in the window's order: their letter and box label. */
	TCHAR CategoryLetter(int32 Index);
	const TCHAR* CategoryLabel(int32 Index);
	int32 CategoryIndex(TCHAR Cat);
	/** A sub-filter: its group, tag and box label. */
	struct FSub
	{
		const TCHAR* Group;
		const TCHAR* Tag;
		const TCHAR* Label;
	};
	/** The ticked category's sub-filter groups (SUBS, main.lua 1071), one row each. */
	const TArray<TArray<FSub>>& SubGroups(TCHAR Cat);
	/** "group:tag". */
	FString SubKey(const FSub& Sub);

	struct FFilter
	{
		FString Text;
		/** INDEX_NONE: no category (all). */
		int32 Category = INDEX_NONE;
		/** The ticked sub-filters, "group:tag". */
		TSet<FString> Subs;
		bool bDoubles = false;
		bool bWorn = false;
		bool operator==(const FFilter& O) const
		{
			return Text == O.Text && Category == O.Category && bDoubles == O.bDoubles && bWorn == O.bWorn && Subs.Num() == O.Subs.Num() && Subs.Includes(O.Subs);
		}
	};
	bool Matches(const FRow& Row, const FFilter& Filter, const FQuery& Query);

	// --- The sort (sort_key and the order, main.lua 1252 to 1370; the heads, 3208) -----------------------------------------------------------
	enum class EColumn : uint8 { Character, Name, Type, Effect, Info, Details };
	inline constexpr int32 NumColumns = 6;
	const TCHAR* ColumnLabel(EColumn Column);
	/** "cur" (the plugin's first sort: this character first, then by character and name), "ch+", "n-", "c+", "co-", "ca-", "cm-", "cw-". */
	using FSort = FString;
	/** A click on a head (h|col): again reverses; Info cycles OD, attack, melee defense, workmanship while weapons are listed. */
	FSort NextSort(const FSort& Current, EColumn Column, bool bWeaponsListed);
	/** The head the sort marks, and whether it goes up. */
	EColumn SortedColumn(const FSort& Sort, bool& bAscending);
	/** Rows in the sort's order (indices into Rows): ascending as sorted; descending each group (empty last, by category) reversed. */
	TArray<int32> Order(const TArray<FRow>& Rows, const FSort& Sort, const FString& Me);

	inline constexpr int32 ResultLimit = 5000;
	/** The count at the right: "1,284 items on 4 characters", filtered "7 of 1,284 items". */
	FString CountText(int32 Matches, int32 Total, int32 Characters);
	/** 1284 -> "1,284". */
	FString Commas(int64 N);

	/** The export file's text (the plugin's export items: character, worn, name, type, effect, info, details, description). */
	FString ExportJson(const FString& Server, int64 Saved, const TArray<const FRow*>& Rows);
	/** A description in chat: split at ", " into lines of at most 480 characters, three at most (main.lua 3226). */
	TArray<FString> ChatLines(const FRow& Row, const FString& Me);
}
