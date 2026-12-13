#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutModel.h"

/**
 * New interface, plan 51 (gvbz, 2026-12-13; Auto_Buff_Summon_Plan "Summon"): the Summon function. Its slot (EKind::Summon) keeps a list
 * of essences (FSlot::Essences, the default first), Autocast, Autofill Spirit and Autofill Spirit Below.
 * - A press uses the default essence, as an item slot of it would (ItemSlotOf). The slot shows the default's symbol without its level
 *   number, its uses left, the cooldown cover and the Autocast and Autofill Spirit marks, as an essence's slot showed them.
 * - Next in the list: when the default is not carried or has 0 uses, the next carried essence with uses (in the list's order after it)
 *   becomes the default; the entries before it go to the end, in their order, so the list never goes back by itself (NextDefault).
 * - The function's cell, and a Summon slot with no essence, show the essences' own ground from the game's art (GroundIcon).
 */
namespace PersonalUISummon
{
	using PersonalUIShortcuts::FListItem;
	using PersonalUIShortcuts::FSlot;

	inline constexpr const TCHAR* Name = TEXT("Summon");
	inline constexpr const TCHAR* EssencesLabel = TEXT("Essences");
	inline constexpr const TCHAR* AutofillLabel = TEXT("Autofill Spirit");
	inline constexpr const TCHAR* FillBelowLabel = TEXT("Autofill Spirit Below");
	/**
	 * The purple ground the game draws under every summoning essence's picture: the essences' IconUnderlay (property 52, 0x06007420 on
	 * every essence of the world database v0.9.296; the creature is the icon, the level number the overlay).
	 */
	inline constexpr int32 GroundIcon = 0x06007420;

	/** An essence (the cooldown group of the summoning essences, as PersonalUIShortcutAuto::IsEssence). */
	bool IsEssence(const FACEWorldObject& Item);
	/** The item slot the default essence would be (Empty with no essence). */
	FSlot ItemSlotOf(const FSlot& Summon);
	/** The carried item of an entry (by its id), or null. */
	const FACEWorldObject* Carried(const FListItem& Entry, const PersonalUIShortcutBars::FWorld& World);
	/** An entry is carried and has uses (none at 0 uses; an essence with no count of uses has them). */
	bool HasUses(const FListItem& Entry, const PersonalUIShortcutBars::FWorld& World);
	/** The entry that becomes the default now (INDEX_NONE: the default stays, or none is carried with uses). */
	int32 NextDefault(const TArray<FListItem>& Essences, const PersonalUIShortcutBars::FWorld& World);
	/** The list with the entry at Index first, the ones after it next and the ones before it at the end, in their order. */
	TArray<FListItem> Rotated(const TArray<FListItem>& Essences, int32 Index);
}
