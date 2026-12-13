#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUISort.h"

struct FPersonalUIMenuItem;

/**
 * New interface, inventory sort (2026-12-05; Inventory_Sort_Plan.md): the Sort gem of a pack heading on the Backpack page.
 * - One sort type for every pack (Item Type, Weight, Value), kept per computer in GameUserSettings.ini ([Personal.UI] SortType),
 *   where the interface's other per-computer options are; Item Type with nothing saved.
 * - A sort is planned once, at the click (PersonalUISort), and sent as one series of moves through the Backpack's queue: one step
 *   per server answer, the queue's own progress text, Escape, skipped steps and chat line. No question, no merge, no appraisal.
 * - Protected items (marked by themselves, or in a protected pack) keep their slots.
 * - The gem is not available on a protected pack, while a series runs, and while fewer than two of the pack's items may move.
 * Console: personal.UI.Pack sorttype, sort and sortplan.
 */
namespace PersonalUIBackpack
{
	/** The chosen sort type. */
	PersonalUISort::EType SortType();
	/** Chooses it and saves it; it sorts nothing. */
	void SetSortType(PersonalUISort::EType Type);
	/** Tests: the type is read from the saved setting again, as after a restart. */
	void ForgetSortTypeForTests();
	/** The gem's tooltip: Sort by: <type>. */
	FString SortTip();
	/** The menu's rows: Item Type, Weight, Value, each with a radio, the chosen one's filled. A row chooses its type. */
	TArray<FPersonalUIMenuItem> SortMenuRows();
	/** The menu's content width at least, css px (the approved mock-up: 132 with its frame). */
	inline constexpr int32 SortMenuMinWidthCss = 128;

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
	 * The gem is available for a pack: it is not protected, no series runs, and two or more of its items may move. What the pack
	 * holds is counted once per change of the inventory or of protection, not on every frame.
	 */
	bool CanSortPack(int32 Pack);
	/** Tests: how often the items that may move were counted. */
	int32 SortCountUpdatesForTests();
	/** The gem's click: sorts the pack by the chosen type. False when the gem is not available or nothing starts (already sorted). */
	bool SortPack(int32 Pack);
	/** The console's sortplan: the lines for a pack (each item's slot, name, class, rank and keys; the planned order; the moves). */
	TArray<FString> DescribeSortPlan(int32 Pack);
}
