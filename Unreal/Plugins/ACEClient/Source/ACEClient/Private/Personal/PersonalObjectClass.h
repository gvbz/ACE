#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Mods/ACEVTObjectClass.h"

/**
 * Inventory sort (2026-12-05): Decal's ObjectClass by name. The number comes from the client's own ACEVTObjectClass::Classify
 * (Private/Mods/ACEVTObjectClass.h, client v166), which needs no appraisal; that file is only read and called.
 *
 * Checked in Classify, v166:
 * - 36 (Housing) is never returned, and 33 (Book) cannot be reached: a plain book (ItemType Writable with the Book description
 *   flag, not inscribable, not stuck, no spell) comes out as 0. PersonalObjectClass::Classify returns Book for it.
 * - 43 is the client's own number (an attackable creature whose description has the second header); no pack item gets it.
 */
enum class EPersonalObjectClass : uint8
{
	Unknown = 0,
	MeleeWeapon = 1,
	Armor = 2,
	Clothing = 3,
	Jewelry = 4,
	Monster = 5,
	Food = 6,
	Money = 7,
	Misc = 8,
	MissileWeapon = 9,
	Container = 10,
	Gem = 11,
	SpellComponent = 12,
	Key = 13,
	Portal = 14,
	TradeNote = 15,
	ManaStone = 16,
	Plant = 17,
	BaseCooking = 18,
	BaseAlchemy = 19,
	BaseFletching = 20,
	CraftedCooking = 21,
	CraftedAlchemy = 22,
	CraftedFletching = 23,
	Player = 24,
	Vendor = 25,
	Door = 26,
	Corpse = 27,
	Lifestone = 28,
	HealingKit = 29,
	Lockpick = 30,
	WandStaffOrb = 31,
	Bundle = 32,
	Book = 33,
	Journal = 34,
	Sign = 35,
	Housing = 36,
	Npc = 37,
	Foci = 38,
	Salvage = 39,
	Ust = 40,
	Services = 41,
	Scroll = 42,
	/** The client's own number, not Decal's. */
	Client43 = 43,
};

namespace PersonalObjectClass
{
	inline constexpr int32 Num = 44;

	/** The class for a number Classify returns; Unknown for any other number. */
	inline EPersonalObjectClass FromNumber(int32 Number)
	{
		return Number >= 0 && Number < Num ? EPersonalObjectClass(Number) : EPersonalObjectClass::Unknown;
	}

	inline int32 Number(EPersonalObjectClass Class)
	{
		return int32(Class);
	}

	/** Decal's name of a class. */
	inline const TCHAR* Name(EPersonalObjectClass Class)
	{
		static const TCHAR* Names[Num] = {
			TEXT("Unknown"), TEXT("MeleeWeapon"), TEXT("Armor"), TEXT("Clothing"), TEXT("Jewelry"), TEXT("Monster"), TEXT("Food"), TEXT("Money"),
			TEXT("Misc"), TEXT("MissileWeapon"), TEXT("Container"), TEXT("Gem"), TEXT("SpellComponent"), TEXT("Key"), TEXT("Portal"), TEXT("TradeNote"),
			TEXT("ManaStone"), TEXT("Plant"), TEXT("BaseCooking"), TEXT("BaseAlchemy"), TEXT("BaseFletching"), TEXT("CraftedCooking"), TEXT("CraftedAlchemy"),
			TEXT("CraftedFletching"), TEXT("Player"), TEXT("Vendor"), TEXT("Door"), TEXT("Corpse"), TEXT("Lifestone"), TEXT("HealingKit"), TEXT("Lockpick"),
			TEXT("WandStaffOrb"), TEXT("Bundle"), TEXT("Book"), TEXT("Journal"), TEXT("Sign"), TEXT("Housing"), TEXT("Npc"), TEXT("Foci"), TEXT("Salvage"),
			TEXT("Ust"), TEXT("Services"), TEXT("Scroll"), TEXT("Client43")};
		const int32 N = int32(Class);
		return N >= 0 && N < Num ? Names[N] : Names[0];
	}

	/** The Book description flag (ACE ObjectDescriptionFlag.Book). */
	inline constexpr int32 BookFlag = 0x00000100;

	/** An object's class: the client's Classify, with a plain book as Book. */
	inline EPersonalObjectClass Classify(const FACEWorldObject& Object)
	{
		int32 Number = ACEVTObjectClass::Classify(Object);
		if (Number == 0 && (Object.ItemType & ACEItemType::Writable) != 0 && (Object.ObjectDescriptionFlags & BookFlag) != 0 && Object.SpellDID == 0)
		{
			Number = int32(EPersonalObjectClass::Book);
		}
		return FromNumber(Number);
	}

	/**
	 * The classes in the sort's own order (Inventory_Sort_Plan.md, "Class order"; gvbz, 2026-12-05): what a player uses most is
	 * first. The same list is in UI_Standards.md.
	 */
	inline TConstArrayView<EPersonalObjectClass> Order()
	{
		using E = EPersonalObjectClass;
		static const E Classes[] = {
			E::MeleeWeapon, E::MissileWeapon, E::WandStaffOrb, E::Armor, E::Clothing, E::Jewelry, E::Gem, E::ManaStone, E::HealingKit, E::Food,
			E::SpellComponent, E::Scroll, E::Key, E::Lockpick, E::Money, E::TradeNote, E::Salvage, E::Ust, E::BaseCooking, E::BaseAlchemy,
			E::BaseFletching, E::CraftedCooking, E::CraftedAlchemy, E::CraftedFletching, E::Plant, E::Bundle, E::Book, E::Journal, E::Sign, E::Foci,
			E::Container, E::Services, E::Housing, E::Misc, E::Unknown};
		return Classes;
	}

	/** A class's rank in that order, 1 first. A class that is not in it comes after every class that is, by its number. */
	inline int32 Rank(EPersonalObjectClass Class)
	{
		const int32 At = Order().IndexOfByKey(Class);
		return At != INDEX_NONE ? At + 1 : 1000 + int32(Class);
	}
}
