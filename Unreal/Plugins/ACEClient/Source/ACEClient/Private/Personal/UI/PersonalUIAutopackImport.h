#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIAutopack.h"

/**
 * New interface, Autopack (plan 41): the reader of VTank's .utl loot profiles (Mag-Tools and Utility Belt autopack profiles), with no
 * Slate. Read from gvbz's example and the G_Mule files (2026-12-08):
 * - "UTL", the version (1), the number of rules; then each rule: its name, an info line, "priority;action;requirement types", the
 *   Keep # count when the action is 10, then each requirement as a length line (the characters of its value lines, each with its line
 *   break) and its value lines. A SalvageCombine block follows the rules and is not read.
 * - Taken: rules with action 10 (Keep #); Keep # is the pack (0 the main pack, 1 to 8 the side packs). Header and spacer rows
 *   (action 1, off) are passed over and not counted as skipped.
 * - Requirement types: 1 text match (key 1 the name, key 7 the inscription: Name or Inscription matches), 7 object class (Object
 *   Class is), 12 equals, 3 at least and 2 at most with the keys of Decal's LongValueKey list that the client's own table
 *   (Mods/ACEUCMLootProperties.inl) names: 218103821 Coverage (the client's CoverageMask bits), 218103822 EquipableSlots (its
 *   EquipMask bits), 131 MaterialType, 19 Value. Equals on Coverage and Equip Slot is "is", on Material "is", on Value "at least" and
 *   "at most" the same number; at least and at most on Value only. 9999 is the rule's on/off flag (true: off).
 * - A rule with any other requirement type or key, a value the conditions cannot hold, more than 8 conditions or a pack past Pack 8 is
 *   skipped; so is a rule with another action.
 */
namespace PersonalUIAutopackImport
{
	struct FResult
	{
		/** The file was read to its last rule. */
		bool bRead = false;
		FString Error;
		TArray<PersonalUIAutopack::FRule> Rules;
		/** Header and spacer rows passed over. */
		int32 Headers = 0;
		/** Rules not taken, each with its reason: "'Cloaks': requirement 3 on key 218103849". */
		TArray<FString> Skipped;
	};
	FResult Read(const FString& Text);
	/** The chat line after an import: "Autopack: 170 rules added, 0 skipped." and, at the limit, ", 14 did not fit (256 at most)". */
	FString ChatLine(int32 Added, int32 Skipped, int32 NotFitted);
}
