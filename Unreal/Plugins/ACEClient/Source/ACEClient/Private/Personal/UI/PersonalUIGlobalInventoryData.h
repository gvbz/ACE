#pragma once

#include "CoreMinimal.h"

/**
 * New interface, Global Inventory (plan 43): the Global Inventory plugin 1.6.2's tables, made by Personal/Tools/Make-GlobalInventoryData.py
 * from its main.lua (SKILL, MASTERY, SLAYERSPECIES, SET_FULL, SET_SHORT, MATERIAL, SALVAGEDESCRIPTION, SALVAGETINKERSKILL, OC_NAME,
 * SD.RATING_SPELL, SD.LEVEL_SETS, SD.ITEM_BONUS_OF, SD.ITEM_BONUS, CANTRIPS). Spell names and icons come from the client's spell table.
 */
namespace PersonalUIGlobalInventoryData
{
	/** A rating spell: its column (D, DR, CD, CDR, HB, V), value and stacking category (spells of one category do not stack). */
	struct FRatingSpell
	{
		const TCHAR* Column;
		int32 Value;
		int32 Category;
	};

	/** The spells of an item-level set from a level up. */
	struct FLevelSpells
	{
		int32 Level;
		TArray<int32> Spells;
	};

	/** Another spell that raises a skill or attribute: its amount and what (1-based in ItemBonusOf). */
	struct FItemBonus
	{
		int32 Amount;
		int32 What;
	};

	/**
	 * A cantrip row (Oracle of Dereth's cantrips.csv): its name, its skill (0: an attribute, ward or gain; -1 a loot set, -2 Dedication,
	 * -3 Essence, -4 Warrior's Vitality) and its spells for Minor, Moderate, Major, Epic, Legendary (0: none).
	 */
	struct FCantripRow
	{
		const TCHAR* Name;
		int32 Skill;
		int32 Spells[5];
	};

	const TMap<int32, FString>& Skills();
	const TMap<int32, FString>& Masteries();
	const TMap<int32, FString>& SlayerSpecies();
	const TMap<int32, FString>& SetFull();
	const TMap<int32, FString>& SetShort();
	const TMap<int32, FString>& Materials();
	const TMap<int32, FString>& SalvageDescriptions();
	const TMap<int32, FString>& SalvageTinkerSkills();
	/** Decal's ObjectClass names (0 Unknown to 43). */
	const TMap<int32, FString>& ObjectClassNames();
	const TMap<int32, FRatingSpell>& RatingSpells();
	const TMap<int32, TArray<FLevelSpells>>& LevelSets();
	const TArray<FString>& ItemBonusOf();
	const TMap<int32, FItemBonus>& ItemBonuses();
	const TArray<FCantripRow>& Cantrips();
}
