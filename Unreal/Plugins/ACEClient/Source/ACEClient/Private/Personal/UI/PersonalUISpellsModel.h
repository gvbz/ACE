#pragma once

#include "CoreMinimal.h"

struct FACEWorldObject;

/**
 * New interface, stage E2: what the Spells section shows, read from the client and kept as a snapshot, with the rules for the
 * filters, the spell's description lines, the components' Keep field and where a double click puts a spell on the Action Deck.
 * No Slate here, so the rules can be tested on a made-up character. Where each value comes from in the client (v166): see Read.
 */

/** One spell of the spellbook. */
struct FPersonalUISpell
{
	int32 Id = 0;
	FString Name;
	/** The magic school: 1 War, 2 Life, 3 Item, 4 Creature, 5 Void (0: none, always shown). */
	int32 School = 0;
	/** The book level 1 to 8 (0: none, always shown). */
	int32 Level = 0;
	/** The DAT spell table's DisplayOrder (retail's spellbook order, then the id). */
	uint32 Order = 0;
	/** Long check fixes (plan 46): the groups the spell is in (PersonalUISpellsModel::EKind bits, from the DAT spell table). */
	uint8 Kinds = 0;
	bool operator==(const FPersonalUISpell& Other) const = default;
};

/** The selected spell's description box: the client's spell examination, line by line. */
struct FPersonalUISpellDetails
{
	bool bKnown = false;
	FString School;
	FString Difficulty;
	FString BaseMana;
	FString Range;
	FString Duration;
	FString Description;
	/** Ingredients: <names>, or empty. */
	FString Ingredients;
	bool operator==(const FPersonalUISpellDetails& Other) const = default;
};

/** One spell component. */
struct FPersonalUIComponent
{
	/** The weenie class (what the server's Keep table and the packs use). */
	int32 Wcid = 0;
	FString Name;
	/** The DAT component table's type: 1 Scarab, 2 Herb, 3 Powder, 4 Potion, 5 Talisman, 6 Taper, 7 Pea, else other. */
	int32 Type = 0;
	/** The game's icon (a DAT image id). */
	int32 IconDid = 0;
	/** Carried now, over every pack. */
	int32 Held = 0;
	/** The amount retail's component buying fills up to (the server's desired component level). */
	int32 Keep = 0;
	bool operator==(const FPersonalUIComponent& Other) const = default;
};

/** Everything the two pages show. */
struct FPersonalUISpellsSnapshot
{
	bool bValid = false;
	/** Every known spell, in retail's spellbook order. */
	TArray<FPersonalUISpell> Spells;
	/** Retail's spellbook filters as the server keeps them (all on: 0x3FFF). */
	uint32 Filters = 0x3FFFu;
	/** Long check fixes (plan 46): the checked Self, Other, Harmful and Beneficial boxes (EKind bits), kept per character. */
	uint8 KindFilters = 0;
	/** The components the page lists (ListedComponents), in that order. */
	TArray<FPersonalUIComponent> Components;

	const FPersonalUISpell* FindSpell(int32 Id) const;
	const FPersonalUIComponent* FindComponent(int32 Wcid) const;
	bool operator==(const FPersonalUISpellsSnapshot& Other) const = default;
};

namespace PersonalUISpellsModel
{
	/** 1,234,567 (always with commas, whatever the computer's language). */
	FString Number(int64 Value);
	/** The en dash a row shows when the client has no value for it. */
	FString Dash();

	// --- Filters ---------------------------------------------------------------------------------------------------------

	/** The schools in the page's order (Creature, Item, Life, War, Void) as magic schools. */
	const TArray<int32>& SchoolsInPageOrder();
	/** The check box's label of a school (Creature, Item, Life, War, Void). */
	FString SchoolLabel(int32 School);
	bool IsSchoolOn(uint32 Filters, int32 School);
	bool IsLevelOn(uint32 Filters, int32 Level);
	/** The filters with a school or a level turned on or off (retail's ToWire: other bits kept). */
	uint32 WithSchool(uint32 Filters, int32 School, bool bOn);
	uint32 WithLevel(uint32 Filters, int32 Level, bool bOn);
	/** A spell shows when its school and its level are both checked (a spell with no school or level: that part passes). */
	bool Passes(const FPersonalUISpell& Spell, uint32 Filters);

	/**
	 * Long check fixes (plan 46): two more filter groups. Self and Other: the spell table's SelfTargeted flag (0x8); a spell without it
	 * that needs a target is Other; an untargeted one (a ring, a recall) is in neither. A beneficial Item Enchantment spell whose target is
	 * armor, clothing, a weapon or a caster (a bane, Impenetrability) is in both (gvbz, 2026-12-12): its target is an item, so it has no
	 * Self flag, but it is cast on the character's own equipment. Beneficial: the spell table's Beneficial flag
	 * (0x4). Harmful: an enchantment (a spell with a duration in the table) without that flag. A war projectile or a portal spell is in
	 * neither of the second pair. Inside a group the boxes add up; the groups narrow each other and the schools and levels; a group
	 * with no box checked does not filter.
	 */
	enum EKind : uint8
	{
		KindSelf = 1,
		KindOther = 2,
		KindHarmful = 4,
		KindBeneficial = 8,
	};
	inline constexpr uint32 FlagBeneficial = 0x4u;
	inline constexpr uint32 FlagSelfTargeted = 0x8u;
	/** The target types that are equipment only: melee weapon 0x1, armor 0x2, clothing 0x4, missile weapon 0x100, caster 0x8000. */
	inline constexpr uint32 EquipmentTargets = 0x8107u;
	/** The groups of a spell from the spell table: its flags, its target type (0: untargeted), its duration (0: not an enchantment), its school. */
	uint8 KindsOf(uint32 Flags, uint32 TargetType, double Duration, uint32 School = 0);
	/** The four boxes in the page's order (Self, Other, Harmful, Beneficial) and their labels. */
	const TArray<uint8>& KindsInPageOrder();
	FString KindLabel(uint8 Kind);
	bool Passes(const FPersonalUISpell& Spell, uint32 Filters, uint8 KindFilters);
	/** The ids the list shows, in order. */
	TArray<int32> Shown(const FPersonalUISpellsSnapshot& S);
	/** Retail's order: DisplayOrder, then the id. */
	void Sort(TArray<FPersonalUISpell>& Spells);

	// --- The description box ---------------------------------------------------------------------------------------------

	/**
	 * The box's lines from the client's spell examination text (UACEDatSubsystem::TryGetSpellExamination: the school; Difficulty;
	 * Base mana; Target: Self or Range; Base duration; the description; Ingredients) and the description alone. A line the text
	 * does not have shows the dash (Range: Self for a spell on oneself).
	 */
	FPersonalUISpellDetails ParseExamination(const FString& Examination, const FString& Description);

	// --- Components ------------------------------------------------------------------------------------------------------

	/** Retail's group heading for a component type (Scarabs, Herbs, Powders, Potions, Talismans, Tapers, Peas, Other Components). */
	FString GroupName(int32 Type);
	/**
	 * The components the page lists, in order (gvbz, 2026-11-27, stage E2 1b and E3 1b): the scarabs by spell level (Lead, Iron,
	 * Copper, Silver, Gold, Pyreal, Platinum, Diamond, Mana), Prismatic Taper, then Chorizite; what a caster with the school's focus
	 * uses (Chorizite: the dispels).
	 */
	const TArray<FString>& ListedComponents();
	/** The groups in the table's order: the heading and the rows (indices into Components). */
	TArray<TPair<FString, TArray<int32>>> ComponentGroups(const FPersonalUISpellsSnapshot& S);

	/** What a Keep field sends when it is committed: retail's field (digits, at most KeepLimit), and only when the amount changes. */
	struct FKeep
	{
		bool bSend = false;
		int32 Amount = 0;
	};
	/** The largest Keep of a component type: 5,000 as retail's field; a taper (type 6) 40,000 (gvbz, 2026-12-12). */
	inline constexpr int32 TypeTaper = 6;
	inline constexpr int32 KeepLimit(int32 Type) { return Type == TypeTaper ? 40000 : 5000; }
	FKeep PlanKeep(const FString& Text, int32 Current, int32 Limit);
	/** The field's text for an amount (no commas, as retail's field). */
	FString KeepText(int32 Amount);

	// --- The Action Deck -------------------------------------------------------------------------------------------------

	/** The Action Deck's size (UACEActionDeckSubsystem: 4 rows of 12 in its data). */
	constexpr int32 DeckColumns = 12;
	constexpr int32 DeckRows = 4;
	/**
	 * Where a double click looks for room: the Action Deck's first row (the bottom row on screen, its data row 2), then the rows
	 * above it (data rows 1 and 0, then 3 when the fourth row is shown), each from the left.
	 */
	TArray<int32> DeckOrder(bool bFourthRow);
	/** The first empty slot in that order, or INDEX_NONE. */
	int32 FirstEmptySlot(bool bFourthRow, TFunctionRef<bool(int32 Index)> IsEmpty);
	/** Row n of the Action Deck as gvbz counts them (1: the bottom row) and its place in the row, for the log. */
	FString DeckSlotWords(int32 Index, bool bFourthRow);

	// --- Reading ---------------------------------------------------------------------------------------------------------

	struct FComponentInfo
	{
		int32 Wcid = 0;
		FString Name;
		int32 Type = 0;
		int32 IconDid = 0;
	};

	/** What Read needs from the client; tests fill it with made-up answers. */
	struct FSource
	{
		TArray<int32> Known;
		uint32 Filters = 0x3FFFu;
		/** The DAT spell table: name, school, level, order. */
		TFunction<bool(int32 Id, FString& OutName, int32& OutSchool, int32& OutLevel, uint32& OutOrder)> SpellInfo;
		/** Plan 46: the DAT spell table's groups of a spell (EKind bits), and the checked boxes kept for the character. */
		TFunction<uint8(int32 Id)> SpellKinds;
		uint8 KindFilters = 0;
		/** The DAT component table (every component); Read takes the listed ones from it. */
		TArray<FComponentInfo> Components;
		/** Weenie class to the number carried (every pack). */
		TMap<int32, int32> Carried;
		/** Weenie class to Keep (the server's desired components). */
		TMap<int32, int32> Desired;
	};
	void Read(const FSource& Source, FPersonalUISpellsSnapshot& Out);
	/** Held: adds a pack's items to the counts per weenie class (each item its stack size, at least 1), as retail's component panel. */
	void AddCarried(TMap<int32, int32>& Carried, const TArray<FACEWorldObject>& PackItems);
}
