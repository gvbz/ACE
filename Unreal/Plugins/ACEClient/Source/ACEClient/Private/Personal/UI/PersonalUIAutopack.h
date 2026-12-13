#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Personal/UI/PersonalUIBackpackActions.h"

struct FACEWorldObject;
struct FACEAppraisalInfo;

/**
 * New interface, Autopack (plan 41, gvbz 2026-12-08): rules that put items into chosen packs. This file holds the rules and their
 * matching, the character's list, Add Selected Item's rule and the run's plan, with no Slate. The window is PersonalUIAutopackWindow.h,
 * the .utl reader PersonalUIAutopackImport.h.
 *
 * - A rule: on or off, a name, a pack (Main Pack, Pack 1 to Pack 8), up to 8 conditions. All conditions must match; a rule with none
 *   matches nothing. At most 256 rules. Rules are checked from the top; the first rule that is on and matches decides the pack.
 * - Conditions: Name and Inscription "matches" a pattern (anywhere in the text, upper and lower case kept apart, | between choices; a
 *   choice may start with ^ and end with $ to hold it to the text's start and end, as VTank's patterns); Object Class "is"
 *   (PersonalObjectClass::Classify); Coverage "is" or "includes" (ClothingPriority; a body part's under and outer layers count as that
 *   part); Equip Slot "is" or "includes" (ValidLocations; a pair's left and right count as one); Material "is" (MaterialType); Value
 *   "at least" or "at most". An empty pattern or no box checked matches nothing.
 * - Inscription matches only an item the client has an appraisal of this session (the plugin host's appraisals, which the client keeps
 *   for every appraisal of the session); no appraisal is asked for.
 * - One list per character, kept with the character's other data in UIHud.json ("Autopack").
 * - The run: every item in the main pack and the side packs (not worn items, not the side packs, not foci) goes to the pack of the first
 *   rule that is on and matches, when that pack is another one. Protected items and items in a protected pack stay. A pack that does not
 *   exist or is full leaves the item. "Pack N" is the Nth side pack of the packs column (foci not counted).
 */
namespace PersonalUIAutopack
{
	inline constexpr int32 MaxRules = 256;
	inline constexpr int32 MaxConditions = 8;
	/** Main Pack, Pack 1 to Pack 8. */
	inline constexpr int32 NumPacks = 9;
	/** "Main Pack", "Pack 1", ... "Pack 8". */
	FString PackName(int32 Pack);

	enum class EField : uint8
	{
		Name,
		Inscription,
		ObjectClass,
		Coverage,
		EquipSlot,
		Material,
		Value,
	};
	inline constexpr int32 NumFields = 7;
	/** "Name", "Inscription", "Object Class", "Coverage", "Equip Slot", "Material", "Value". */
	const TCHAR* FieldName(EField Field);

	enum class ETest : uint8
	{
		Matches,
		Is,
		Includes,
		AtLeast,
		AtMost,
	};
	/** "matches", "is", "includes", "at least", "at most". */
	const TCHAR* TestName(ETest Test);
	/** The tests a field has, the first one the default. */
	TArray<ETest> TestsOf(EField Field);

	// --- Body parts and equip slots -------------------------------------------------------------------------------------------------
	inline constexpr int32 NumBodyParts = 9;
	/** "Head", "Chest", "Abdomen", "Upper Arms", "Lower Arms", "Hands", "Upper Legs", "Lower Legs", "Feet" (bit I is part I). */
	const TCHAR* BodyPartName(int32 Part);
	/** The body parts a coverage mask (ClothingPriority) covers: the under and outer layers of a part both count as that part. */
	uint32 BodyPartsOf(uint32 Coverage);
	/** A coverage mask has only bits of the client's CoverageMask (an import takes no other value). */
	bool IsKnownCoverage(uint32 Coverage);

	/** 14 slots, set from the client's equip mask (ACEEquipMask); a pair's left and right are one slot. */
	inline constexpr int32 NumEquipSlots = 14;
	/** "Necklace", "Bracelet", "Ring", "Trinket", "Cloak", "Melee Weapon", "Missile Weapon", "Ammunition", "Held", "Shield", "Two-Handed",
	 *  "Blue Aetheria", "Yellow Aetheria", "Red Aetheria" (bit I is slot I). */
	const TCHAR* EquipSlotName(int32 Slot);
	int64 EquipSlotMask(int32 Slot);
	/** The slots an equip mask (ValidLocations) names; the body's wear and armor places are no slot here. */
	uint32 EquipSlotsOf(int64 Locations);
	/** An equip mask has only bits of the slots above (an import takes no other value). */
	bool IsKnownEquipMask(int64 Locations);

	/** The materials of the client's table (ACEMaterialTypeNames.inl), 1 to 77, in its order. */
	inline constexpr int32 NumMaterials = 77;
	FString MaterialName(int32 Material);
	/** The classes for Object Class, in the sort's order (PersonalObjectClass::Order); a class's name as Decal's. */
	TArray<int32> ClassNumbers();
	FString ClassName(int32 Class);

	// --- Rules -----------------------------------------------------------------------------------------------------------------------
	struct FCondition
	{
		EField Field = EField::Name;
		ETest Test = ETest::Matches;
		/** Name, Inscription: the pattern. */
		FString Text;
		/** Object Class: the class's number; Material: 1 to 77; Value: the number. */
		int32 Number = 0;
		/** Coverage: body part bits; Equip Slot: slot bits. */
		uint32 Bits = 0;

		bool operator==(const FCondition& Other) const = default;
	};
	/** A new condition of a field: its first test and an empty value (Object Class: the first class; Material: the first material). */
	FCondition MakeCondition(EField Field);

	struct FRule
	{
		bool bOn = true;
		FString Name;
		/** 0 Main Pack, 1 to 8 Pack 1 to Pack 8. */
		int32 Pack = 0;
		TArray<FCondition> Conditions;

		bool operator==(const FRule& Other) const = default;
	};

	/** An item as the rules see it. */
	struct FItem
	{
		int32 Guid = 0;
		FString Name;
		/** Unset: no appraisal of the item this session. */
		TOptional<FString> Inscription;
		int32 Class = 0;
		uint32 Coverage = 0;
		int64 ValidLocations = 0;
		int32 Material = 0;
		int32 Value = 0;
	};
	/** From the client's object and, when there is one, its appraisal of this session. */
	FItem MakeItem(const FACEWorldObject& Object, const FACEAppraisalInfo* Appraisal);

	/** A pattern matches the text: any of its choices (split at |, empty ones ignored) is in the text, case kept; ^ and $ hold a choice. */
	bool PatternMatches(const FString& Pattern, const FString& Text);
	bool ConditionMatches(const FCondition& Condition, const FItem& Item);
	/** All conditions match (a rule with none matches nothing); on or off is not looked at. */
	bool RuleMatches(const FRule& Rule, const FItem& Item);
	/** The first rule that is on and matches, from the top; INDEX_NONE: none. */
	int32 FirstMatch(TConstArrayView<FRule> Rules, const FItem& Item);
	/** One condition as the Matches column shows it: "Class: Clothing", "Coverage: Chest, Upper Arms", "Value: at least 100". */
	FString ConditionText(const FCondition& Condition);
	/** The conditions in one line, joined with " · ". */
	FString MatchesText(const FRule& Rule);
	/** A pattern that matches only this whole text: ^text$. */
	FString WholeNamePattern(const FString& Name);
	/** Add Selected Item: its name (the whole name), its class, and its coverage, equip slot and material when it has them; the pack it is in. */
	FRule RuleFromItem(const FItem& Item, int32 Pack);

	TSharedRef<FJsonObject> ToJson(const TArray<FRule>& Rules);
	TArray<FRule> FromJson(const TSharedPtr<FJsonObject>& Json);

	// --- The run's plan --------------------------------------------------------------------------------------------------------------
	struct FRunPlan
	{
		PersonalUIBackpack::FDropPlan Plan;
		/** Looked at: items in the main pack and the side packs. */
		int32 Items = 0;
		int32 Protected = 0;
		/** The rule's pack does not exist, or it is full. */
		int32 NoPack = 0;
		int32 Full = 0;
		/** The plan's lines (one per item that moves or stays for a reason), for the log and the tests. */
		TArray<FString> Lines;
	};
	/** The pack's id for a rule's pack: the main pack, or the Nth side pack of the column (foci not counted); 0: none. */
	int32 PackGuid(const FPersonalUIBackpackSnapshot& Snapshot, int32 Pack);
	/** The pack number (0 main, 1 to 8) of a pack id; INDEX_NONE: none (a focus, a ninth side pack). */
	int32 PackNumber(const FPersonalUIBackpackSnapshot& Snapshot, int32 PackGuid);
	FRunPlan PlanRun(const FPersonalUIBackpackSnapshot& Snapshot, const PersonalUIBackpack::FOpenPacks& State, TConstArrayView<FRule> Rules,
		TFunctionRef<bool(int32 Guid, FItem& Out)> ItemOf);

	// --- The character's list (the hub) ------------------------------------------------------------------------------------------------
	const TArray<FRule>& Rules();
	/** Goes up with every change of the list. */
	int32 Serial();
	/** A rule's index after which a new one goes (INDEX_NONE: at the end). Returns the new rule's index, INDEX_NONE at the limit. */
	int32 NewRule(int32 After, const TCHAR* Why);
	int32 AddRule(const FRule& Rule, int32 After, const TCHAR* Why);
	bool DeleteRule(int32 Index, const TCHAR* Why);
	/** Moves a rule one place up (-1) or down (+1); returns its new index (INDEX_NONE: it did not move). */
	int32 MoveRule(int32 Index, int32 By, const TCHAR* Why);
	bool SetRuleOn(int32 Index, bool bOn, const TCHAR* Why);
	bool SetRuleName(int32 Index, const FString& Name, const TCHAR* Why);
	bool SetRulePack(int32 Index, int32 Pack, const TCHAR* Why);
	bool AddCondition(int32 Index, const TCHAR* Why);
	bool RemoveCondition(int32 Index, int32 Condition, const TCHAR* Why);
	bool SetCondition(int32 Index, int32 Condition, const FCondition& Value, const TCHAR* Why);
	/** Import: the rules after the existing ones, up to the limit; returns how many were added. */
	int32 AppendRules(TConstArrayView<FRule> Rules, const TCHAR* Why);
	void ClearRules(const TCHAR* Why);
	/** Any rule is on. */
	bool AnyRuleOn();
	/** The rule last selected in the window (the window opens on it), per character in this session. */
	int32 SelectedRule();
	void SetSelectedRule(int32 Index);

	/** An item of the character's as the rules see it: the client's object and its appraisal of this session (tests: their own items). */
	bool ItemOf(int32 Guid, FItem& Out);
	void SetItemSourceForTests(TFunction<bool(int32 Guid, FItem& Out)> Source);

	/** Tests: the list in memory only (nothing read from or written to UIHud.json), empty. */
	void ResetForTests();
	/** Reads the current character's list again (a login). */
	void ReloadState();
	FString Describe();
	void Log(const FString& Text);
}
