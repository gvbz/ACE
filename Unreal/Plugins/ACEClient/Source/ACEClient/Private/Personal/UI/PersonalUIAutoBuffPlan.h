#pragma once

#include "CoreMinimal.h"

class UACEDatSubsystem;

/**
 * New interface, plan 51 (gvbz, 2026-12-13; Auto_Buff_Summon_Plan "What it casts by itself"): Auto Buff's planner. No widget, no client
 * call of its own beyond the readers below (tests give their own), so the rules can be tested alone.
 * - Which: the mastery of every trained and specialized skill; the six attributes; Regeneration, Rejuvenation and Mana Renewal; Armor and
 *   the seven protections; Impenetrability and the seven banes; the auras of the item held when the run starts (a caster: Hermetic Link,
 *   Spirit Drinker, Defender; a melee or missile weapon: Blood Drinker, Heart Seeker, Swift Killer, Defender). Self spells only (the
 *   player's auras are self spells; the banes and Impenetrability are cast with the character as the target, the server puts them on
 *   the worn armor), only known ones, lasting 300 s or more, no fellowship spell. A family whose school is not trained (the school
 *   skill's AdvancementClass under 2) is left out.
 * - The facts are those of Thwargle's UCM plugin, written again here (ClientMods/ucm/main.lua: skill_categories 99-102, the automatic
 *   families 335-337) with the server's category numbers (ACE.Entity/Enum/SpellCategory.cs).
 * - Level: the highest known level of the family whose power is at most the buffed skill of its school less SkillMargin. None: the family
 *   is not cast. It is asked again at the family's turn (LevelFor), so the spells cast first raise the level of the later ones.
 * - Order: the magic group (Creature Enchantment Mastery, Focus, Willpower, Mana Conversion Mastery, Life Magic Mastery, Item Enchantment
 *   Mastery, War Magic Mastery, Void Magic Mastery); the other attributes and skills, the regenerations, Armor, the protections;
 *   Impenetrability and the banes; the auras. The added list comes after (the caller's).
 * - A family is its category. Where the spell table gives one category to families that differ, the family is also told by its name
 *   (as PersonalUIRecovery::SpellFor): NameStemOf.
 */
namespace PersonalUIAutoBuffPlan
{
	/** UCM's margin: a level is cast only with the buffed school skill at its power plus this. Under power plus 50 the server fails it. */
	inline constexpr int32 SkillMargin = 30;

	/** The magic schools as the spell table counts them, and their skills (the skill table's ids). */
	int32 SchoolSkill(int32 School);

	/** What a run's character is: known spells, the skills (AdvancementClass, Current), the item held. */
	enum class EHeld : uint8
	{
		None,
		Caster,
		Weapon,
	};
	struct FSkill
	{
		int32 Advancement = 0;
		int32 Current = 0;
	};
	struct FCharacter
	{
		TArray<int32> Known;
		TMap<int32, FSkill> Skills;
		EHeld Held = EHeld::None;
		bool IsTrained(int32 Skill) const;
		int32 Current(int32 Skill) const;
	};

	/** The planner's groups, in the run's order. */
	enum class EGroup : uint8
	{
		Magic,
		Other,
		Armor,
		Aura,
	};

	/** A family: its category, and a name stem when the category is shared (empty: any name). */
	struct FFamily
	{
		int32 Category = 0;
		FString Stem;
		EGroup Group = EGroup::Other;
		bool operator==(const FFamily& O) const { return Category == O.Category && Stem == O.Stem; }
	};

	/** A skill's mastery categories (UCM's skill_categories, read backwards); empty for a skill with none. */
	TArray<int32> MasteryCategories(int32 Skill);
	/** The categories whose families are told apart by name too (the spell table shares them; found in the game's data, client v179). */
	bool IsSharedCategory(int32 Category);
	/**
	 * The family stem of a spell name: "Strength Self VI" and "Incantation of Strength Self" give "Strength Self"; any other name is its
	 * own stem.
	 */
	FString NameStemOf(const FString& Name);
	/** A spell's family (its category; its stem for a shared category). */
	FFamily FamilyOf(int32 Spell);
	/** The spell is in the family: same category, and the same stem for a shared one. */
	bool InFamily(int32 Spell, const FFamily& Family);

	/** Cast on the character by a run: a self buff (the auras included), a bane or Impenetrability. */
	bool IsCastOnCharacter(int32 Spell);
	/** The aura categories (UCM's automatic families, the weapon and caster ones): Heart Seeker, Blood Drinker, Defender, Swift Killer, Hermetic Link, Spirit Drinker. */
	bool IsAuraCategory(int32 Category);

	/** The families the run casts by itself, in the run's order (before the level and the due rule). */
	TArray<FFamily> Families(const FCharacter& Character);
	/**
	 * The highest known level of the family whose power is at most its school's buffed skill less SkillMargin; 0 for none. bAdded: a
	 * family of Additional Spells and Items, whatever its duration.
	 */
	int32 LevelFor(const FFamily& Family, const FCharacter& Character, bool bAdded = false);
	/** Families with a level now, each as that level's spell id (the queue keeps a family by any of its spells). */
	TArray<int32> Plan(const FCharacter& Character);

	/** The spell's name (the game's data, or the test's). */
	FString NameOf(int32 Spell);
	void SetNameSourceForTests(TFunction<FString(int32 Spell)> Source);
	/** The same from a given spell table (tests read the game's data with it). */
	FString NameFrom(UACEDatSubsystem* Dat, int32 Spell);

	/** The character now (the client's, or the test's). Held: the item held by the player now. */
	FCharacter ReadCharacter(const TArray<int32>& Known, EHeld Held);
	void SetSkillSourceForTests(TFunction<TMap<int32, FSkill>()> Source);

	/** "Strength Self (category 1)" and so on, for the log. */
	FString Describe(const FFamily& Family);
	void Reset();
}
