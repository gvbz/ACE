#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackActions.h"

class SPersonalUIBackpackPage;
class SWidget;
struct FPersonalUIConfirmForm;
struct FPersonalUISortItem;

/**
 * New interface, stage D3: the Backpack page's actions in the game (decided by gvbz on the D3 decision sheet, 2026-11-26). One
 * state for every Backpack page: the selection, the drag, the target player, the series running, protection (kept in the open
 * packs' file). What it sends and reads goes through FPersonalUIBackpackEnv: the client in the game (PersonalUIBackpack.cpp),
 * a made-up server in the tests.
 */

/** Stage D3 1b: a drag of retail's own inventory, as its state says. */
struct FPersonalUIBackpackRetailDrag
{
	/** 0: no retail drag. */
	int32 Item = 0;
	int32 Amount = 0;
	/** From the vendor's sell list (taken out of the list when dropped elsewhere). */
	bool bFromSellList = false;
	/** From the shortcut bar: its slot (the shortcut is removed when dropped elsewhere). */
	int32 ShortcutSlot = INDEX_NONE;
	/** From the salvage list or the house payment list: the page takes nothing. */
	bool bOtherList = false;
};

namespace PersonalUIBackpack
{
	/** Fix round B: what an own item slot asks of a pending use (as FPersonalNewInterface::EUseTargetAsk). */
	enum class EUseAsk : uint8
	{
		/** Only whether one is pending. */
		Pending,
		/** The item is its target. */
		Complete,
		/** The character is its target. */
		CompleteOnCharacter,
		/** It is canceled. */
		Cancel,
	};
}

/** Everything the actions need from the game. */
struct FPersonalUIBackpackEnv
{
	PersonalUIBackpack::FItemFacts Facts;
	/** Sends the queue's steps and reads the server's answers. */
	PersonalUIBackpack::FQueueSink Sink;
	/** A click on an item: the client's selected object, as a click in the retail inventory (0: nothing selected). */
	TFunction<void(int32 Guid)> SelectObject;
	/** Stage D5 1b: the client's selected object now (0: none). */
	TFunction<int32()> SelectedObject;
	/**
	 * Stage D5 1b: one item let go at a point: a plugin window's slot took it (the Action Deck binds it, as retail's drag lets it:
	 * UACEActionDeckSubsystem::DropAt). False: no such slot there.
	 */
	TFunction<bool(FVector2D Absolute, int32 Item)> DropOnPluginSlot;
	/** A double click: the item used as retail uses it (worn, wielded, drunk...). */
	TFunction<void(int32 Guid)> Use;
	/** Examine: the retail examine window. */
	TFunction<void(int32 Guid)> Examine;
	/** What a drop outside every window (desktop pixels) lands on: the ground, a player or NPC, or nothing (another object). */
	TFunction<PersonalUIBackpack::FDropTarget(FVector2D Absolute)> PickWorld;
	/** A window that is not a Backpack page is at the point: another new window or a plugin window (retail windows: below). */
	TFunction<bool(FVector2D Absolute)> IsOverOtherWindow;
	// Stage D3 1b: the retail windows. The new windows are drawn over retail's canvas, so a page or another window is asked first.
	/** The retail window under the point that takes items (Kind Retail with its RetailKind), else Kind None. */
	TFunction<PersonalUIBackpack::FDropTarget(FVector2D Absolute)> RetailAt;
	/** Any retail window is under the point (one that takes items or not). */
	TFunction<bool(FVector2D Absolute)> IsOverRetailWindow;
	/** A piece of the new interface is under the point (a window, a page, a ConfirmWindow). */
	TFunction<bool(FVector2D Absolute)> IsOverNewWindow;
	/** Retail's own inventory drag now; false when none is active. */
	TFunction<bool(FPersonalUIBackpackRetailDrag& Out)> GetRetailDrag;
	/** Ends retail's drag without doing anything (its icon goes, its capture ends). */
	TFunction<void()> CancelRetailDrag;
	/** Takes an item out of the vendor's sell list. */
	TFunction<void(int32 Item)> RemoveFromSellList;
	/** Removes a shortcut from the shortcut bar. */
	TFunction<void(int32 Slot)> RemoveShortcut;
	/** Stage D4: an item the snapshot does not hold (retail's drag from the loot window): its pieces for the dragged icon. */
	TFunction<bool(int32 Guid, FPersonalUIBackpackItem& Out)> ItemOf;
	/** The player selected in the world (not the character itself), or 0; and a player's name. */
	TFunction<int32()> SelectedPlayer;
	TFunction<FString(int32 Guid)> NameOf;
	/** The retail vendor window is open. */
	TFunction<bool()> IsVendorOpen;
	/** A question in a ConfirmWindow; false when it cannot be shown. */
	TFunction<bool(const FPersonalUIConfirmForm& Form, TFunction<void(const FString& Button)> OnAnswer)> Ask;
	/** The busy cursor (the hourglass) everywhere on screen, on or off. */
	TFunction<void(bool bBusy)> SetBusyCursor;
	/** Stage D5 1c: Slate asks the widgets under the pointer for the cursor again, with no pointer move. */
	TFunction<void()> RequestCursorQuery;
	/** The clock (seconds). */
	TFunction<double()> Now;
	// Dragging on the model (2026-12-03), PersonalUIBackpackPick.h.
	/** The Setup part of the shown figure under a point of the model's picture (UV: 0 to 1 across and down); INDEX_NONE: none. */
	TFunction<int32(FVector2D UV)> ModelPartAt;
	/** The outermost worn item covering a region mask (Thwargle's FindUpperEquippedItem); 0: none. */
	TFunction<int32(int64 Mask)> UpperWorn;
	/** A notice at the top of the screen (a drop the model cannot take). */
	TFunction<void(const FString& Text)> Notice;
	/** An item used on the character, as Thwargle's doll does with a mana stone dropped on it (FPersonalNewInterface::UseOnCharacter). */
	TFunction<void(int32 Item)> UseOnCharacter;
	// Fix round B (2026-12-03), a use on a target.
	/**
	 * The one check of the own item slots while a use is pending (FPersonalNewInterface::TakeUseTarget): what Ask says is done with the
	 * item through Thwargle's public calls. True when a use was pending; false, and nothing done, when none was.
	 */
	TFunction<bool(int32 Guid, PersonalUIBackpack::EUseAsk Ask)> PendingUse;
	/** The pending use's cursor over an own item (bCharacter: over the character): his fitting or not fitting shape, by his own test. */
	TFunction<void(int32 Guid, bool bCharacter)> UseCursor;
	/**
	 * Inventory sort (2026-12-05): an item as the sort sees it, from what the client has of it (no appraisal). False: the client has
	 * no description of it. Unset (tests): the snapshot's own values are used.
	 */
	TFunction<bool(int32 Guid, FPersonalUISortItem& Out)> SortItem;
};

namespace PersonalUIBackpack
{
	/** The game's (set by PersonalUIBackpack.cpp) or a test's; tests set theirs and null puts the game's back. */
	void SetEnv(const FPersonalUIBackpackEnv& Env);
	/** The game's: the client's public calls and the retail inventory's own steps (PersonalUIBackpackLive.cpp). */
	FPersonalUIBackpackEnv MakeGameEnv(TFunction<class UACEClientSubsystem*()> ClientSource);
	void SetEnvForTests(const FPersonalUIBackpackEnv* Env);
	const FPersonalUIBackpackEnv& Env();

	/** Once a frame: the queue, the busy cursor, the drag's place. */
	void TickActions();
	/** The pages changed (one opened or closed); with none open the selection and a drag end. */
	void OnPagesChanged();
	/** The snapshot changed: items gone leave the selection and protection's file. */
	void OnSnapshotChanged();
	/** Logs out, a new character: nothing selected, no target, no series. */
	void ResetActions();

	// --- Selection (FSelection) --------------------------------------------------------------------------------------------
	FSelection& Selection();
	/** The left button pressed on an item (an item not selected is selected at once, so a drag carries it). */
	void ItemPressed(int32 Guid, bool bCtrl, bool bShift);
	/** The left button released on an item with no drag: the click's selection rules. */
	void ItemClicked(int32 Guid, bool bCtrl, bool bShift);
	void ItemDoubleClicked(int32 Guid);
	/** A click on an empty slot or the list's ground. */
	void EmptyClicked();
	/**
	 * Stage D5 1b: clears the selection (a click on an empty slot or on a pack of the column, Escape). The client's selected
	 * object follows (SyncClientSelection), so the target bar shows only what is selected.
	 */
	void ClearSelection(const TCHAR* Why);
	/**
	 * Stage D5 1b: when the client's selected object is one of the character's own things that the Backpack's selection no longer
	 * holds, the client selects the selection's last item, or nothing.
	 */
	void SyncClientSelection();
	/**
	 * Plan 57: a Global Inventory row of an item the character carries (in a pack or worn): that item alone selected, as a plain click
	 * on its slot, so its slot shows selected on the Backpack page and in the main pack's window. False: not carried (nothing changes).
	 */
	bool SelectCarried(int32 Guid, const TCHAR* Why);
	/** The list's order now: the open blocks' items. */
	TArray<int32> CurrentListOrder();

	// --- Fix round B (2026-12-03): a use on a target ---------------------------------------------------------------------------
	// While a use is pending (the cursor is applying or using an item), a click on an item is the target of that use and never a
	// selection. ItemPressed, ItemClicked, ItemDoubleClicked, BeginDrag and RightClicked ask the same check first (the env's
	// PendingUse): a press selects nothing, the release is the target, no drag starts, the fast second press after the click that
	// was the target uses nothing, and a right click cancels the use and then opens the item's menu.
	/** A use is pending now (a slot's press does not become a drag then, so its release stays the click). */
	bool IsUsePending();
	/** The model clicked where no worn item is picked: with a use pending the character is its target (true); else false, nothing done. */
	bool TakeUseOnCharacter();
	/**
	 * The own piece the pointer is on, for the pending use's cursor: Probe says whether the pointer is still on it and which item is
	 * under it (0: the character, on the model). Noted when the pointer comes onto a slot or the model; asked once a frame only while a
	 * use is pending.
	 */
	void NoteHover(TFunction<bool(int32& OutItem)> Probe);

	// --- The right-click menu --------------------------------------------------------------------------------------------
	/** A right click on an item: selects it alone unless it is selected; the menu's rows for the selection. */
	TArray<FMenuRowSpec> RightClicked(int32 Guid);
	/** Runs a row (Move to Pack with its pack). */
	void PickRow(EMenuRow Row, int32 Pack = 0);

	// --- Dragging --------------------------------------------------------------------------------------------------------
	/** The press on an item became a drag (a few pixels moved). False while a series runs. */
	bool BeginDrag(int32 Guid, FVector2D Absolute);
	void DragTo(FVector2D Absolute);
	/** Released: dropped where the pointer is. */
	void DropAt(FVector2D Absolute);
	void CancelDrag();
	bool IsDragging();
	/**
	 * Stage D4: a side pack dragged from the packs column (a few pixels after the press). Dropped on an item slot of another
	 * pack (the page or a pack window) or on the loot and chest window: its contents move there (PlanPackDrop). The main
	 * backpack is not dragged. False while a series runs.
	 */
	bool BeginPackDrag(int32 Pack, FVector2D Absolute);
	/** The side pack dragged now, or 0. */
	int32 DraggedPack();
	/**
	 * Stage G (2026-11-30): a drag of items that are not the character's (the loot window's), past its threshold. Let go on a page
	 * piece, a pack window or the main pack's window they go as retail's drag from the loot window would (PlanFromRetail), one after
	 * another; elsewhere nothing. False while a series runs or a drag is on.
	 */
	bool BeginForeignDrag(TConstArrayView<int32> Items, FVector2D Absolute);
	bool IsForeignDrag();
	/**
	 * Server windows run 2: a drag of the character's items out of a new window's list (the vendor's sell list, the salvage queue):
	 * let go anywhere, OnDrop gets where (a target on the window itself has bOwnWindow); nothing moves by itself.
	 */
	bool BeginOutDrag(TConstArrayView<int32> Items, FVector2D Absolute, TFunction<void(const FDropTarget& Where)> OnDrop);
	/** What letting such a drag go on a target does (tests). */
	FDropPlan PlanForeignDrop(TConstArrayView<int32> Items, const FDropTarget& Target);
	/** The first item dragged (its icon follows the pointer; a pack drag: the pack) and how many. */
	int32 DragLead();
	int32 DragCount();
	/** Stage D5: the part of the stack the drag carries (the split box's quantity), or 0 for the whole stack. */
	int32 DragAmount();
	FVector2D DragPoint();
	/** What is under the pointer now and would take the drag (Kind None: nothing would). */
	FDropTarget DragTarget();
	/** The target at a point (a retail window, a page's piece, another window, the world). */
	FDropTarget TargetAt(FVector2D Absolute);
	/** Whether dropping the dragged items there does anything. */
	bool WouldTake(const FDropTarget& Target);

	// --- Retail's drags (stage D3 1b) ----------------------------------------------------------------------------------------
	/** Once a frame while retail drags an item: the page piece under the pointer that would take it gets the drop outline. */
	void RetailDragTo(FVector2D Absolute);
	/**
	 * Retail's drag let go at a point. Over a page or any other new window (and no retail window over it) the release is the
	 * new interface's: retail's drag ends with nothing done by retail (never a drop on the ground), and the page does what the
	 * drop means. True when it took the release.
	 */
	bool HandleRetailRelease(FVector2D Absolute);
	/** The page's target for retail's drag now (Kind None: none). */
	FDropTarget RetailDragTarget();
	/** Stage D4: the item of retail's drag while it is over a page or another new window (its icon is drawn at the pointer), or 0. */
	int32 RetailDragShown();
	/**
	 * Stage D4: what a page or a pack window shows at a point, front to back as the desk draws them (a window that is neither
	 * covers the ones behind it: Kind None). False when no page or pack window is there.
	 */
	bool NewWindowTargetAt(FVector2D Absolute, FDropTarget& Out, bool bBlockGround);
	/** 2026-11-28: the target bar's bag at a point (desktop pixels): the main backpack's place with bToolbar. False when not there. */
	bool ToolbarPackTarget(FVector2D Absolute, FDropTarget& Out);

	// --- Protection ------------------------------------------------------------------------------------------------------
	bool IsItemShownProtected(int32 Guid);
	/** After-merge build 1 (tests): how often the set of items showing the mark was worked out (once per change, not per frame). */
	int32 ShownProtectedUpdatesForTests();
	bool IsPackProtected(int32 Pack);
	void SetPackProtected(int32 Pack, bool bProtected);
	/** After-merge build 1: a pack's icon shows the protection mark (Show Protected Items on and the pack protected). */
	bool IsPackShownProtected(int32 Pack);
	/**
	 * After-merge build 1: whether an item shows the mark where the Backpack's snapshot may not know it (Shortcut Menu and Auxiliary
	 * Menu): the snapshot's rule when it knows the item, else the same rule from the client's container (Container) and worn state.
	 */
	bool IsItemShownProtectedAt(int32 Guid, int32 Container, bool bWorn);
	/**
	 * After-merge build 1 (gvbz, 2026-12-01): the one row of a pack's right-click menu in the packs column and the packs row: Protect
	 * Pack, or Unprotect Pack when it is protected; empty (no menu) for a focus, while a series of moves runs, or a pack not there.
	 */
	FString PackProtectRow(int32 Pack);
	/**
	 * Automation build 3 second changes (gvbz, 2026-12-05): the rows of a pack's menu, in the packs column and in the main pack's
	 * window's row: Examine first (the pack's examine window), then Protect Pack or Unprotect Pack. A focus: Examine alone. The main
	 * pack's own icon: no Examine (its protect row as before). While a series of moves runs Examine stays; the protect row is not offered.
	 */
	inline constexpr const TCHAR* PackExamineRow = TEXT("Examine");
	TArray<FString> PackMenuRows(int32 Pack);
	/** A row of that menu picked. */
	void PickPackMenuRow(int32 Pack, const FString& Row);
	bool IsShowProtected();
	void SetShowProtected(bool bShow);

	// --- Target player and the large gems ------------------------------------------------------------------------------------
	FGemState Gems();
	/** Fixes after build 1 (tests): how often Gems() walked the selection (once per change of the selection or the snapshot). */
	int32 GemSelectionUpdatesForTests();
	/** Target Player until a target is set. */
	FString TargetText();
	int32 TargetGuid();
	void SelectTarget();
	void GiveSelected();
	void GiveAll();

	// --- The series --------------------------------------------------------------------------------------------------------
	FQueue& Queue();
	/** A series runs: item actions wait. */
	bool IsBusy();
	/**
	 * The progress tooltip's text, or empty. A series of several shows it (and the hourglass) for at least MinProgressSeconds
	 * from its start; one that ends sooner keeps its last text (n of n) until then. A series of one shows neither.
	 */
	FString ProgressText();
	/** Automation build 3: a text another feature shows at the progress text's place while no series shows one (Buffing: 3 of 12); null: none. */
	void SetOtherProgress(TFunction<FString()> Text);
	/** After-merge build 3, the check screening (personal.UI.Backpack progress <n> <m>): Moving Items: n of m shown as a series shows it, for Seconds. */
	void ShowProgressFor(int32 Done, int32 Total, double Seconds);
	/** The hourglass shows now: a series of several, or (stage D5 1c) one item still waiting for its answer after SlowStepSeconds. */
	bool IsBusyCursorShown();
	/**
	 * Automation build 2: asks Buy Spell Components? (Yes at the left, No at the right; Escape answers No) and on Yes runs the
	 * purchases MakeSteps gives then as one series (Buying Items: 2 of 5; Escape stops it). False when it cannot ask now (a series
	 * runs, another question is up, no character). OnAnswer: what was answered.
	 */
	bool AskBuyComponents(TFunction<TArray<FStep>()> MakeSteps, TFunction<void(bool bYes)> OnAnswer = nullptr);
	/** The question's text, and its window's form (no title; Yes and No, No for Escape). */
	const TCHAR* BuyComponentsQuestion();
	FPersonalUIConfirmForm BuyComponentsForm();
	inline constexpr double MinProgressSeconds = 0.3;
	inline constexpr double SlowStepSeconds = 0.3;
	/** Stage D5 1c: how often the cursor was asked for again after the hourglass came or went (tests). */
	int32 NumBusyCursorQueries();
	/** Starts a plan (asks first when it says so); false when nothing starts. */
	bool RunPlan(const FDropPlan& Plan);

	/** The Drop Multiple Items? and Give All questions (forms). */
	FPersonalUIConfirmForm DropQuestion();
	/** Second changes: the question window of a pack with items dropped on the ground: Drop <Pack Name> and Its Contents?, Yes at the left, No at the right (Escape answers No). */
	FPersonalUIConfirmForm PackDropForm(const FString& PackName);
	FPersonalUIConfirmForm GiveAllForm(int32 Items, const FString& Name);

	/**
	 * After-merge build 1: the progress text's top left (Moving Items: 4 of 23), from the pointer, its size, the room and the tooltips'
	 * offset (PersonalUITipPlace), all in the same units: at the tooltips' place, moved in on an axis near the edge, never flipped.
	 */
	FVector2D ProgressPlace(FVector2D Pointer, FVector2D Size, FVector2D Room, FVector2D Offset);
	/** The floating pieces at the pointer (the dragged item, the progress tooltip), for the modal layer. */
	TSharedRef<SWidget> MakeCursorFloat();
	/** Tests and pictures: the pointer the floating pieces follow, in place of Slate's cursor (unset: Slate's). */
	void SetPointerForTests(TOptional<FVector2D> Absolute);
	TOptional<FVector2D> PointerForTestsNow();

	/** '<state>': the log line of the actions. */
	FString DescribeActions();
}
