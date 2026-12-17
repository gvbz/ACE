#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUISort.h"

/**
 * New interface, inventory sort (2026-12-05): a pack sorted by Item Type, Weight or Value.
 * - Sort Pack (gvbz, 2026-12-17) in an item's right-click menu (the Backpack page and the main pack's window) sorts the pack that holds
 *   the right-clicked item by the type picked in its list; nothing is remembered. (Until then a Sort gem on each pack heading of the
 *   Backpack page sorted by a type kept per computer.)
 * - A sort is planned once, at the click (PersonalUISort), and sent as one series of moves through the Backpack's queue: one step
 *   per server answer, the queue's own progress text, Escape, skipped steps and chat line. No question, no merge, no appraisal.
 * - Protected items (marked by themselves, or in a protected pack) keep their slots.
 * - Nothing starts on a protected pack, while a series runs, and while fewer than two of the pack's items may move.
 * Console: personal.UI.Pack sort and sortplan.
 */
namespace PersonalUIBackpack
{

	/** What a sort of a pack would do now. */
	struct FSortPlan
	{
		bool bValid = false;
		int32 Pack = 0;
		PersonalUISort::EType Type = PersonalUISort::EType::ItemType;
		/** The pack's items in its present order. */
		TArray<FPersonalUISortItem> Items;
		TArray<int32> Target;
		TArray<PersonalUISort::FMove> Moves;
		/** The moves as steps for the queue. */
		FDropPlan Plan;
	};
	FSortPlan PlanSort(int32 Pack, PersonalUISort::EType Type);
	/**
	 * A sort of the pack can start: it is not protected, no series runs, and two or more of its items may move. What the pack holds is
	 * counted once per change of the inventory or of protection.
	 */
	bool CanSortPack(int32 Pack);
	/** Tests: how often the items that may move were counted. */
	int32 SortCountUpdatesForTests();
	/** Sorts the pack by the type. False when it cannot start (CanSortPack) or nothing starts (already sorted). */
	bool SortPack(int32 Pack, PersonalUISort::EType Type);
	/** The console's sortplan: the lines for a pack (each item's slot, name, class, rank and keys; the planned order; the moves). */
	TArray<FString> DescribeSortPlan(int32 Pack, PersonalUISort::EType Type);
}
