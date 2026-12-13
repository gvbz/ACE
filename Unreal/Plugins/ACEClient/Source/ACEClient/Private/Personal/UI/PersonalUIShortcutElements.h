#pragma once

#include "CoreMinimal.h"

class UACEDatSubsystem;

/**
 * New interface, after-merge build 4a (gvbz, 2026-12-02; UI_Remaining.md 5, "Build 4a"): the Shortcut Menu's element changer. A changer
 * switches every war magic spell on the page shown to the spell of the same form and level in its element. It does what the Decal plugin
 * Defective does; nothing is taken from Defective: the table is worked out here from the game's own spell data.
 * - Element and form from the spell's category (the DAT's SpellTable): each war form has seven categories, always in the order acid,
 *   bludgeon, cold, electric, fire, pierce, slash (Missile 117, Blast 131, Volley 207, Ring 222, Wall 229, Strike 236, Streak 243;
 *   138 to 144 too, which the server names Blast, but the DAT has no war spell there: the Blast spells are in 131 to 137, which the server
 *   names Burst).
 * - Checked against the DAT (ACE.Personal.UI.ShortcutElements.Dat, 2026-12-02; the icons tell arcs from bolts there): the arc rule
 *   holds for 210 of the 211 bolts and arcs of the seven elements at levels 1 to 8. The one it misses, Egg Bomb (3901, an event spell
 *   with the Flame Arc icon), is in the own short list ArcsWithoutTheWord.
 * - An arc and a bolt of one element share the Missile category: a spell whose name has the word "Arc" is an arc.
 * - The level from the client's own level call (UACEDatSubsystem::TryGetSpellSchoolAndLevel), levels 1 to 8.
 * - Where several spells have one form, level and element (creature versions), the lowest spell id is the one switched to; the one place
 *   where that is not the player's spell is in the own short list NeverSwitchedTo (Magic Bolt, 57, below Force Bolt VI).
 * - Each element's symbol: the icon of its level 1 bolt (the lowest id), from the DAT.
 * No Slate and no client here, so it can be tested alone; the table is read once from the DAT the first time it is needed.
 */
namespace PersonalUIShortcutElements
{
	/** The seven elements in the changers' order (slots 1 to 7): fire, frost, acid, lightning, pierce, bludgeon, slash. */
	inline constexpr int32 Count = 7;
	enum EElement : int32
	{
		Fire,
		Frost,
		Acid,
		Lightning,
		Pierce,
		Bludgeon,
		Slash,
	};
	/** "Fire", "Frost", "Acid", "Lightning", "Pierce", "Bludgeon", "Slash"; empty for another number. */
	const TCHAR* Name(int32 Element);
	/** An element from its name (case ignored; also cold, electric, piercing, bludgeoning, slashing), or INDEX_NONE. */
	int32 FromName(const FString& Name);

	/** The war forms. Bolt and Arc share the Missile categories. Burst: 138 to 144 (no war spell in the DAT). */
	enum EForm : int32
	{
		Bolt,
		Arc,
		Streak,
		Volley,
		Blast,
		Burst,
		Ring,
		Wall,
		Strike,
		NumForms,
	};
	/** The own short list: spells that are never switched to (they are still switched from). */
	inline constexpr int32 NeverSwitchedTo[] = {57};
	/** The own short list: arcs whose name has no "Arc" (the arc rule's one miss). */
	inline constexpr int32 ArcsWithoutTheWord[] = {3901};
	const TCHAR* FormName(int32 Form);
	/** The War Magic school (UACEDatSubsystem's school numbers: 1 War to 5 Void). */
	inline constexpr uint32 WarSchool = 1;
	/** A category's form (Missile gives Bolt; the name tells an Arc) and element, or false when it is not a war form of the seven. */
	bool FormOfCategory(uint32 Category, int32& OutForm, int32& OutElement);
	/** The word "Arc" in a spell's name (as a word, so "Arcane" is not one). */
	bool IsArcName(const FString& SpellName);

	/** What the table needs of a spell (from the DAT). */
	struct FSpellFacts
	{
		int32 Id = 0;
		uint32 School = 0;
		uint32 Category = 0;
		int32 Level = 0;
		FString Name;
		uint32 Icon = 0;
	};
	/** Where a war spell is in the table. */
	struct FPlace
	{
		int32 Form = INDEX_NONE;
		int32 Element = INDEX_NONE;
		int32 Level = 0;
	};
	struct FTable
	{
		/** Every war spell of the seven elements at levels 1 to 8, by id. */
		TMap<int32, FPlace> Places;
		/** The spell switched to for a form, level and element (FIntVector(Form, Level, Element)): the lowest id. */
		TMap<FIntVector, int32> Spells;
		/** Every spell with that form, level and element, lowest id first (the check). */
		TMap<FIntVector, TArray<int32>> All;
		/** Names and icons of the spells in Places. */
		TMap<int32, FSpellFacts> Facts;
		/** Each element's symbol (0: none found). */
		uint32 Icons[Count] = {};
		bool IsEmpty() const { return Places.IsEmpty(); }
	};
	/** The table from a list of spells. */
	FTable Build(const TArray<FSpellFacts>& Spells);
	/** The DAT's spells that can be in the table (war school, a war form's category), by probing ids 1 to MaxProbeId. */
	inline constexpr int32 MaxProbeId = 12000;
	TArray<FSpellFacts> ReadSpells(UACEDatSubsystem* Dat);

	/** The table now: from the test's spells, or the game's DAT (read once it is loaded; empty before). */
	const FTable& Table();
	/** Tests: the table from these spells (unset: the DAT's). */
	void SetSpellsForTests(TOptional<TArray<FSpellFacts>> Spells);

	/** A spell's place, or false when it is not a war spell of the seven elements at levels 1 to 8. */
	bool PlaceOf(const FTable& Table, int32 SpellId, FPlace& Out);
	/** The spell of the same form and level in Element; 0 when there is none (or the spell is not in the table). */
	int32 Counterpart(const FTable& Table, int32 SpellId, int32 Element);
	/** The spell of a form, level and element; 0 when there is none. */
	int32 SpellAt(const FTable& Table, int32 Form, int32 Level, int32 Element);
	/** The mark's rule: the element every listed spell in the table has; INDEX_NONE with mixed elements or none in the table. */
	int32 CommonElement(const FTable& Table, const TArray<int32>& SpellIds);
}
