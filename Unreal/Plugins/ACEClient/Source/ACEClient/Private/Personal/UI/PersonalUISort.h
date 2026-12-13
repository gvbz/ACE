#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalObjectClass.h"

struct FACEWorldObject;

/**
 * New interface, inventory sort (2026-12-05; Inventory_Sort_Plan.md): the sort engine, with no Slate and no client, so it can be
 * tested on made-up items. It sorts by a list of keys as the Decal plugin mudsort does, each ascending or descending, with only
 * what the client has from an item's create message (no appraisal).
 * - Keys and the sort string (mudsort's: codes with commas, a trailing - for descending).
 * - The three built-in lists: Item Type, Weight, Value.
 * - A stable sort; items that may not move (protected ones) keep their slots.
 * - The planner: the fewest moves from a pack's present order to the sorted one, for a server that takes an item out of the
 *   pack's list and puts it in at the slot given (Container.cs TryRemoveFromInventory, TryAddToInventory).
 */
struct FPersonalUISortItem
{
	int32 Guid = 0;
	EPersonalObjectClass Class = EPersonalObjectClass::Unknown;
	/** ValidLocations: where it can be worn or wielded; 0 for an item that is no gear. */
	int64 EquipSlot = 0;
	/** ClothingPriority: what it covers; 0 for an item that is no clothing or armor. */
	int32 Coverage = 0;
	int32 Material = 0;
	FString Name;
	/** At least 1. */
	int32 StackSize = 1;
	/** Of the whole stack, as the server sends them. */
	int32 Burden = 0;
	int32 Value = 0;
	/** Salvage's workmanship; 0 with none. */
	float Workmanship = 0.f;
	/** Uses or salvage units left (Structure). */
	int32 Uses = 0;
	int32 Icon = 0;
	/** It keeps its slot (a protected item, or one the client has no description of yet). */
	bool bFixed = false;
};

namespace PersonalUISort
{
	enum class EKey : uint8
	{
		/** OC: the class's rank (PersonalObjectClass::Rank). */
		Class,
		/** ES. */
		EquipSlot,
		/** CV. */
		Coverage,
		/** MA. */
		Material,
		/** NM: without case, numbers by their value. */
		Name,
		/** SC. */
		StackSize,
		/** BU. */
		Burden,
		/** VA. */
		Value,
		/** WO. */
		Workmanship,
		/** US. */
		Uses,
		/** IC. */
		Icon,
	};
	inline constexpr int32 NumKeys = 11;

	struct FSortKey
	{
		EKey Key = EKey::Name;
		bool bDescending = false;
		bool operator==(const FSortKey& Other) const = default;
	};

	/** A key's two-letter code. OC, ES, CV, MA and NM are mudsort's; SC, BU, VA, WO, US and IC are own codes. */
	const TCHAR* Code(EKey Key);
	/**
	 * A sort string to keys: codes with commas, a trailing - for descending (OC,ES,CV,MA,NM,SC-). Spaces and case do not count.
	 * An unknown code is skipped (and named in OutUnknown), and logged once per code.
	 */
	TArray<FSortKey> Parse(const FString& Text, TArray<FString>* OutUnknown = nullptr);
	FString ToString(TConstArrayView<FSortKey> Keys);

	/** The three sort types of the Sort gem's menu. */
	enum class EType : uint8
	{
		ItemType,
		Weight,
		Value,
	};
	inline constexpr int32 NumTypes = 3;
	/** Item Type, Weight, Value. */
	const TCHAR* TypeName(EType Type);
	/** OC,ES,CV,MA,NM,SC- ; BU-,NM ; VA-,NM. */
	const TCHAR* TypeString(EType Type);
	TArray<FSortKey> TypeKeys(EType Type);
	/** Sort by: Item Type. */
	FString TipText(EType Type);
	/** item, weight, value (the console), or a type's name with or without the space; false for anything else. */
	bool ParseType(const FString& Word, EType& Out);

	/** Names without case and with numbers by their value (Arrow 2 before Arrow 10): below 0, 0 or above 0. */
	int32 CompareNames(const FString& A, const FString& B);
	/** By one key, ascending. */
	int32 CompareKey(const FPersonalUISortItem& A, const FPersonalUISortItem& B, EKey Key);
	/** By the keys in order, each in its direction; 0: equal on every key. */
	int32 Compare(const FPersonalUISortItem& A, const FPersonalUISortItem& B, TConstArrayView<FSortKey> Keys);
	/** A key's value as text (the console's sortplan). */
	FString KeyText(const FPersonalUISortItem& Item, EKey Key);

	/** An object as the sort sees it. */
	FPersonalUISortItem MakeItem(const FACEWorldObject& Object);

	/**
	 * The sorted order of a pack, as ids: an item that is fixed keeps its slot; the others are sorted into the remaining slots.
	 * Stable: items equal on every key keep the order they had.
	 */
	TArray<int32> SortedOrder(TConstArrayView<FPersonalUISortItem> Items, TConstArrayView<FSortKey> Keys);
	/** How many items may move. */
	int32 NumMovable(TConstArrayView<FPersonalUISortItem> Items);

	/** One move: the item taken out of the list and put in at Placement (its slot in the list without it). */
	struct FMove
	{
		int32 Item = 0;
		int32 Placement = 0;
		bool operator==(const FMove& Other) const = default;
	};
	/**
	 * The fewest moves from Current to Target (the same ids in another order). The longest run of items already in the right order
	 * among themselves stays, with every fixed item in it; each other item moves once, in the target's order, to just after the item
	 * that comes before it in the target (the first: to slot 0). A fixed item is never moved; while the series runs it can sit a
	 * slot off (the server closes and opens gaps), and it is in its slot again at the end. Empty when Target is not Current reordered.
	 */
	TArray<FMove> PlanMoves(TConstArrayView<int32> Current, TConstArrayView<int32> Target, const TSet<int32>& Fixed);
	/** A list after moves, as the server does each: out, then in at the slot. */
	TArray<int32> ApplyMoves(TConstArrayView<int32> Current, TConstArrayView<FMove> Moves);
}
