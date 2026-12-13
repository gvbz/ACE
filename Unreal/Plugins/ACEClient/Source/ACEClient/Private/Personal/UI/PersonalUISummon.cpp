// New interface, plan 51: the Summon function (PersonalUISummon.h).
#include "Personal/UI/PersonalUISummon.h"
#include "Personal/UI/PersonalUIShortcutAuto.h"

namespace PersonalUISummon
{
bool IsEssence(const FACEWorldObject& Item)
{
	return PersonalUIShortcutAuto::IsEssence(Item);
}

FSlot ItemSlotOf(const FSlot& Summon)
{
	FSlot S;
	if (Summon.Kind != PersonalUIShortcuts::EKind::Summon || Summon.Essences.IsEmpty())
	{
		return S;
	}
	const FListItem& E = Summon.Essences[0];
	S.Kind = PersonalUIShortcuts::EKind::Item;
	S.Guid = E.Guid;
	S.ClassId = E.ClassId;
	S.Name = E.Name;
	S.Icon = E.Icon;
	S.Overlay = E.Overlay;
	S.Underlay = E.Underlay;
	S.Effects = E.Effects;
	S.ItemType = E.ItemType;
	S.MaxStack = 1;
	return S;
}

const FACEWorldObject* Carried(const FListItem& Entry, const PersonalUIShortcutBars::FWorld& World)
{
	return Entry.Guid ? PersonalUIShortcutAuto::Find(World, Entry.Guid) : nullptr;
}

bool HasUses(const FListItem& Entry, const PersonalUIShortcutBars::FWorld& World)
{
	const FACEWorldObject* Item = Carried(Entry, World);
	return Item && (Item->MaxStructure <= 0 || Item->Structure > 0);
}

int32 NextDefault(const TArray<FListItem>& Essences, const PersonalUIShortcutBars::FWorld& World)
{
	// Out of the world nothing is carried: the list is left as it is.
	if (Essences.Num() < 2 || !World.bInWorld || HasUses(Essences[0], World))
	{
		return INDEX_NONE;
	}
	for (int32 I = 1; I < Essences.Num(); ++I)
	{
		if (HasUses(Essences[I], World))
		{
			return I;
		}
	}
	return INDEX_NONE;
}

TArray<FListItem> Rotated(const TArray<FListItem>& Essences, int32 Index)
{
	if (!Essences.IsValidIndex(Index) || Index == 0)
	{
		return Essences;
	}
	TArray<FListItem> Out;
	for (int32 I = 0; I < Essences.Num(); ++I)
	{
		Out.Add(Essences[(Index + I) % Essences.Num()]);
	}
	return Out;
}
}
