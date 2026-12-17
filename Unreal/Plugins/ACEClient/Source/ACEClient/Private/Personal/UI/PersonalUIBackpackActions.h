#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackModel.h"

/**
 * New interface, stage D3: what the player does with items on the Backpack page, with no Slate and no client, so every rule can
 * be tested on a made-up inventory with a made-up server (decided by gvbz on the D3 decision sheet, 2026-11-26).
 * - FSelection: Windows file-list selection (a click, Ctrl and click, Shift and click ranges from the anchor in the list's order).
 * - Protection: kept per server and character in the open packs' file (FOpenPacks).
 * - MenuRows: the right-click menu's rows for a selection.
 * - FDropTarget and PlanDrop: what a drag dropped somewhere does, as a list of steps for the queue.
 * - FQueue: runs a series of steps one at a time, each after the server's answer, with a time limit per step.
 */
namespace PersonalUIBackpack
{
	// --- Selection -----------------------------------------------------------------------------------------------------------

	class FSelection
	{
	public:
		/**
		 * A click on an item. Order is the list's order: the items of the open blocks, block after block, slot after slot (no empty
		 * slots). Plain: the item alone, and it becomes the anchor. Ctrl: the item added or taken out, and it becomes the anchor.
		 * Shift: the range from the anchor to it in Order, both included (with Ctrl added to the selection, else in its place); the
		 * anchor stays. Shift with no anchor in Order (none, gone, its block closed) acts as a plain click.
		 */
		void Click(int32 Guid, bool bCtrl, bool bShift, TConstArrayView<int32> Order);
		void Clear();
		/** Selects exactly these (Select All); the first becomes the anchor. */
		void Set(TConstArrayView<int32> Guids);
		bool IsSelected(int32 Guid) const { return Items.Contains(Guid); }
		bool IsEmpty() const { return Items.Num() == 0; }
		int32 Num() const { return Items.Num(); }
		/** In the order they were selected. */
		const TArray<int32>& Get() const { return Items; }
		int32 GetAnchor() const { return Anchor; }
		/** Drops what is no longer in the inventory. True when the selection changed. */
		bool Retain(const TSet<int32>& Existing);
		/** Bumped on every change (pages redraw their outlines). */
		uint32 Version() const { return Serial; }

	private:
		TArray<int32> Items;
		int32 Anchor = 0;
		uint32 Serial = 0;
	};

	// --- Where an item is ----------------------------------------------------------------------------------------------------

	struct FItemPlace
	{
		/** The pack it is in (the player for the main backpack); 0 for a worn item. */
		int32 Pack = 0;
		int32 Slot = INDEX_NONE;
		/** A worn item's equipment place. */
		int32 Place = INDEX_NONE;
		const FPersonalUIBackpackItem* Item = nullptr;
		bool IsWorn() const { return Place != INDEX_NONE; }
		bool IsValid() const { return Item != nullptr; }
	};
	/** Finds an item in a snapshot: in a pack (any, open or closed) or worn. */
	FItemPlace FindItem(const FPersonalUIBackpackSnapshot& Snapshot, int32 Guid);
	/** Every item the character carries in packs, in the column's order then slot order (not worn ones, not side packs themselves). */
	TArray<int32> PackedItems(const FPersonalUIBackpackSnapshot& Snapshot);
	/** The items of the open blocks in the list's order (the Shift range's order). */
	TArray<int32> ListOrder(const FPersonalUIBackpackSnapshot& Snapshot, TConstArrayView<int32> OpenBlocks);
	/** Every id the snapshot holds: items, worn items, side packs. */
	TSet<int32> AllIds(const FPersonalUIBackpackSnapshot& Snapshot);
	/** The selection in the inventory's order (packs in the column's order, slots, then worn items). */
	TArray<int32> InInventoryOrder(const FPersonalUIBackpackSnapshot& Snapshot, TConstArrayView<int32> Guids);
	/**
	 * Other items of exactly that kind the character carries in any pack, the item itself included: the same weenie class. Stage
	 * D4: salvage (a bag of a material) matches by its material and by full or partial, whatever its weenie class.
	 */
	TArray<int32> SameKind(const FPersonalUIBackpackSnapshot& Snapshot, int32 Guid);
	/** Stage D4: a bag of salvage (ItemType TinkeringMaterial with a material). */
	bool IsSalvage(const FPersonalUIBackpackItem& Item);
	/** Stage D4: a full bag (Structure, the units, at MaxStructure: 100 in the game data). */
	bool IsFullSalvage(const FPersonalUIBackpackItem& Item);

	// --- Protection ----------------------------------------------------------------------------------------------------------

	/** Protected: worn, marked by itself, or in a pack whose Protect Pack is on. */
	bool IsProtected(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State, int32 Guid);
	/** The orange outline on a pack slot: protected, not worn, while Show Protected Items is on. */
	bool ShowsProtected(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State, int32 Guid);

	// --- The right-click menu ------------------------------------------------------------------------------------------------

	enum class EMenuRow : uint8
	{
		Examine,
		SelectAll,
		SplitStack,
		MoveToPack,
		/** Sort Pack (2026-12-17): the right-clicked item's pack sorted by a type of its list. */
		SortPack,
		Protect,
		Unprotect,
	};
	struct FMenuRowSpec
	{
		EMenuRow Row = EMenuRow::Examine;
		FString Text;
		/** Drawn not available (Split Stack until D5). */
		bool bEnabled = true;
		/** Move to Pack: the packs, main backpack first (ids and names). */
		TArray<TPair<int32, FString>> Packs;
		/** Sort Pack: the pack that holds the right-clicked item. */
		int32 SortPack = 0;
	};
	/**
	 * The rows for a selection, in the decided order; a row that does not apply is not shown. Sort Pack (2026-12-17) needs the
	 * right-clicked item (Clicked): shown for an item in the main pack or a side pack, not for a worn one; drawn not available while its
	 * pack is protected or a series runs (bBusy).
	 */
	TArray<FMenuRowSpec> MenuRows(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State, TConstArrayView<int32> Selected,
		int32 Clicked = 0, bool bBusy = false);
	const TCHAR* MenuRowText(EMenuRow Row);

	// --- Steps the queue runs --------------------------------------------------------------------------------------------------

	enum class EStepKind : uint8
	{
		/** Into a container at a slot (Placement), never joining a stack. */
		Move,
		/** Joins a stack (Target is the stack). */
		Merge,
		/** Worn or wielded at an equipment location (Mask). */
		Wield,
		/** Onto the ground. */
		Drop,
		/** To a player or NPC (Target). */
		Give,
		/** Into the open vendor's sell list. */
		SellAdd,
		/** Stage D3 1b: retail's own drop on the world at Point (one item: the ground, a player, an NPC, a vendor, an object). */
		World,
		/** Stage D3 1b: retail's own drop on a retail window at Point (one item: as retail's own drag would go). */
		Retail,
		/** Stage D3 1b: offered in the open trade window. */
		TradeAdd,
		/** Stage D5: Amount of a stack split off into a new stack in a container (Target) at a slot (Placement); never joined. */
		Split,
		/**
		 * Stage D5 1b: a side pack or a focus to another pack place of the column (Target: the player), Placement its place among
		 * the side packs and foci after the move (0 first). The server takes it out of the list and puts it in at that place; the
		 * others shift (Container.cs TryRemoveFromInventory, TryAddToInventory).
		 */
		PackOrder,
		/** Server windows run 2: into the open salvage window's queue (retail's own add: its rules, a pack's items, its message). */
		SalvageAdd,
		/**
		 * Automation build 2: Amount of an item of the open vendor's stock (Item) bought from the vendor (Target), as the vendor window
		 * buys an amount. Placement: the item's weenie class (the answer is more of it in the packs).
		 */
		Buy,
		/**
		 * Automation build 3 second changes (gvbz, 2026-12-05): a side pack of the packs column (or a focus) dropped on the ground, with
		 * everything in it: the server's own drop of the item (DropItem). The client checks nothing of it, so what the server refuses (an
		 * attuned pack such as a focus, a pack that holds an attuned item) stays where it was with the server's own line.
		 */
		PackGround,
		/**
		 * Housing windows: given to the open House window's row, by retail's own staging (StageHouseItem): a pack's items
		 * expanded as retail's; Amount (fewer than the stack) splits it first. Local: the series does not wait for the server.
		 */
		HouseAdd,
	};
	struct FStep
	{
		EStepKind Kind = EStepKind::Move;
		int32 Item = 0;
		/** Move: the container. Merge: the stack. Give: the receiver. */
		int32 Target = 0;
		/** Move: the slot. */
		int32 Placement = 0;
		/** Wield: the equipment location. */
		int64 Mask = 0;
		/** Merge, Give, World, Retail: how many (the whole stack). */
		int32 Amount = 0;
		/** World, Retail: where it was let go (desktop pixels). */
		FVector2D Point = FVector2D::ZeroVector;
		/** Stage D4: a move into an outside container (a chest): the server walks the character there and plays the pickup first. */
		bool bOutside = false;

		bool operator==(const FStep& Other) const = default;
		FString Describe() const;
	};

	/** What a series is, for its progress text and its chat line. */
	enum class ESeries : uint8
	{
		Move,
		Give,
		Sell,
		Drop,
		/** Stage D3 1b: into the open trade window. */
		Trade,
		/** Server windows run 2: into the salvage window's queue. */
		Salvage,
		/** Automation build 2: purchases from the open vendor. */
		Buy,
		/** Housing windows: items given to the House window's row. */
		House,
	};
	/** Moving Items, Giving Items, Adding Items, Dropping Items, Buying Items. */
	const TCHAR* SeriesVerb(ESeries Series);
	/** Moving Items: 4 of 23. */
	FString ProgressText(ESeries Series, int32 Done, int32 Total);
	/** The chat line after a series where something was skipped: 21 of 23 items moved. */
	FString SkippedLine(ESeries Series, int32 Went, int32 Total);

	// --- Dropping ----------------------------------------------------------------------------------------------------------

	enum class EDropKind : uint8
	{
		/** Nothing takes it there. */
		None,
		/** A slot of an open pack's block (empty, or another item's). */
		PackSlot,
		/**
		 * A pack in the packs column (Slot: its place in the column, the main backpack 0; INDEX_NONE: a block's ground). Stage D5
		 * 1b: an empty place of the column is Pack 0 with its place.
		 */
		Pack,
		/** An equipment place, or the character model (Place INDEX_NONE). */
		Equip,
		/** The world, outside every window: the ground. */
		Ground,
		/** A player or NPC in the world. */
		Creature,
		/** Stage D3 1b: another object in the world (a key's door, a stack or a container on the ground...). */
		WorldObject,
		/** Stage D3 1b: a retail window that takes items (RetailKind says which). */
		Retail,
	};

	/** Stage D3 1b: the retail windows an item can be dropped on. */
	enum class ERetailKind : uint8
	{
		None,
		/** The vendor window: its sell list. */
		VendorSell,
		Trade,
		/** The loot and chest window (Container: the container shown). */
		Container,
		/** The retail inventory panel: its grid, its packs, the toolbar's backpack button. */
		Inventory,
		/** The retail inventory panel's paper doll. */
		Doll,
		Shortcut,
		/** Server windows run 2: the new salvage window (its queue). */
		Salvage,
		/** Housing windows: the House window (its row of items given). */
		House,
	};

	struct FDropTarget
	{
		EDropKind Kind = EDropKind::None;
		int32 Pack = 0;
		int32 Slot = INDEX_NONE;
		/** Equip: the place, or INDEX_NONE for the model. */
		int32 Place = INDEX_NONE;
		/** Creature: its id. */
		int32 Creature = 0;
		/** Retail: which window; Container: the container it shows. */
		ERetailKind RetailKind = ERetailKind::None;
		int32 Container = 0;
		/** World and Retail targets: where (desktop pixels). */
		FVector2D Point = FVector2D::ZeroVector;
		/**
		 * 2026-11-28: the target bar's bag (Kind Pack, the main backpack): one item goes as retail's drop on its toolbar bag, several
		 * by the Backpack's own rules for the main backpack's place. No page piece shows the drop outline for it.
		 */
		bool bToolbar = false;
		/**
		 * Stage G (2026-11-30): a Retail kind shown by a new window in place of retail's (the loot window's Container): even one item
		 * goes by own steps (a move into the container), never through retail's drop (its window is hidden there).
		 */
		bool bOwnWindow = false;
		bool operator==(const FDropTarget& Other) const = default;
		/** A piece of a Backpack page (a slot, a pack, a place, the model): these show the drop outline. */
		bool IsOnPage() const { return Kind == EDropKind::PackSlot || Kind == EDropKind::Pack || Kind == EDropKind::Equip; }
	};

	/** What the client knows of items that the snapshot does not carry (tests give their own). */
	struct FItemFacts
	{
		/** The equipment locations an item can be worn at (ValidLocations); 0: it cannot be worn. */
		TFunction<int64(int32 Item)> ValidLocations;
		/** Room for the item in a container (FACESession::HasRoomForInventoryMove). */
		TFunction<bool(int32 Item, int32 Container)> HasRoom;
		/** The stack in a container this item would join (FACESession::FindContainerMergeTarget); 0: none. */
		TFunction<int32(int32 Item, int32 Container)> MergeTarget;
		/** Dragging on the model (2026-12-03): a mana stone, or an item used on a target (its use has target bits, ACEItemUseable::IsTargeted). */
		TFunction<bool(int32 Item)> UsedOnTarget;
		/**
		 * Second changes: the client knows what a side pack holds (the server sent its list of contents, as it does for every pack at
		 * login). Unset: known. A pack whose contents are not known is asked about before it is dropped on the ground.
		 */
		TFunction<bool(int32 Pack)> ContentsKnown;
		/**
		 * Housing windows: the open House window takes something of this item (retail's CanStageHousePayment on the tab shown:
		 * it is needed and not given yet). Unset: it takes it.
		 */
		TFunction<bool(int32 Item)> HouseTakes;
	};

	struct FDropPlan
	{
		ESeries Series = ESeries::Move;
		TArray<FStep> Steps;
		/** Drop Multiple Items? first. */
		bool bAskFirst = false;
		/** Stage G (the loot window): a step the server refuses stops the series (its message shows); else it is skipped. */
		bool bStopOnRefusal = false;
		/**
		 * Dragging on the model (2026-12-03): an item let go on the model that it cannot take (it cannot be worn, and is not used
		 * on the character): the notice CannotEquipText shows. The model only; the equipment places show none.
		 */
		bool bCannotEquip = false;
		/**
		 * Dragging on the model (2026-12-03): one mana stone or item used on a target let go on the model is used on the character, as
		 * Thwargle's doll does (before the notice; no step for the queue). 0: none.
		 */
		int32 UseOnCharacter = 0;
	};
	/** The notice of a drop the model cannot take (Thwargle's doll's words). */
	const TCHAR* CannotEquipText();
	/**
	 * What dropping these items (in the inventory's order) on a target does. A slot of an open pack: there (the first at that slot,
	 * the rest after it), onto a stack of the same kind it joins it. A pack: into it. An equipment place or the model: worn or
	 * wielded. Stage D3 1b: one item on the world (the ground, a creature, another object): retail's own world drop; several: on
	 * the ground dropped after Drop Multiple Items?, on anything else nothing. One item on a retail window: retail's own drop
	 * there; several on the sell list or the trade window: added one at a time; on the loot and chest window: moved into it; on
	 * the shortcut bar, the doll or the retail inventory panel: nothing. Nowhere: nothing.
	 */
	FDropPlan PlanDrop(const FPersonalUIBackpackSnapshot& Snapshot, TConstArrayView<int32> Items, const FDropTarget& Target, const FItemFacts& Facts, int32 Amount = 0);
	/**
	 * Stage D3 1b: an item a retail drag brought onto a page (from the loot and chest window or the retail inventory panel): into a
	 * pack slot, to a pack's end, or worn at a place or on the model. An item of the character's own goes as a page drag would.
	 */
	/**
	 * Stage D5: one stack dragged while the split box is open carries Amount (fewer than the stack), as retail's quantity box:
	 * an empty slot or another item's slot of a pack: split off into a new stack there; a stack of the same kind: that many join
	 * it; a pack of the column: split off at its end; the world and the retail windows: retail's own drop of that many; an
	 * equipment place or the model: nothing. (PlanDrop with an Amount.)
	 */
	FDropPlan PlanFromRetail(const FPersonalUIBackpackSnapshot& Snapshot, int32 Item, int32 Amount, const FDropTarget& Target, const FItemFacts& Facts);
	/** Move to Pack: each item (not already there) to the end of the pack, never joining a stack. */
	FDropPlan PlanMoveToPack(const FPersonalUIBackpackSnapshot& Snapshot, TConstArrayView<int32> Items, int32 Pack, const FItemFacts& Facts);

	// --- A pack's contents (stage D4) --------------------------------------------------------------------------------------------
	/** What dropping a side pack of the column somewhere does. */
	enum class EPackDrop : uint8
	{
		/** Nothing (the main backpack, its own slots or window, a target that takes no pack's contents, nothing to move). */
		None,
		/** Its contents move (Steps). */
		Contents,
		/** It is empty: the pack itself moves (Steps: one). */
		Pack,
		/** It is empty and the container takes no pack (retail's line: That container cannot accept this pack.). */
		NoRoomForPack,
		/** Stage D5 1b: dropped on another place of the packs column: it moves to that place (Steps: one PackOrder). */
		Order,
		/** Second changes: let go over the world: the pack itself is dropped on the ground, empty or full (Steps: one PackGround). */
		Ground,
	};
	struct FPackDropPlan
	{
		EPackDrop Kind = EPackDrop::None;
		FDropPlan Plan;
		/** Second changes, Ground: the pack holds something (or its contents are not known): the question PackDropQuestion first. */
		bool bAsk = false;
	};
	/** Second changes: Drop <Pack Name> and Its Contents? (the name the packs column shows for the pack). */
	FString PackDropQuestion(const FString& PackName);
	/**
	 * A side pack dropped on an item slot of another pack (Target PackSlot, on the page or a pack window) or on the loot and chest
	 * window (Target Retail, Container). Its unprotected items move there in their order, as many as fit (a pack of the character:
	 * its free slots; a chest: the server's room at each step), from that slot on, never joining a stack; with Protect Pack on
	 * nothing moves. An empty pack moves itself, where the container takes packs (Facts.HasRoom: retail's rule, its container slots).
	 */
	/**
	 * Stage D5 1b: a side pack or a focus dropped on a place of the packs column (Target Pack with its place) moves to that place
	 * and the others shift; onto its own place nothing; onto an empty place it goes last. The main backpack does not move and is
	 * no target. A focus goes nowhere else but the ground.
	 */
	/**
	 * Second changes (gvbz, 2026-12-05): a side pack let go over the world (Target Ground) is dropped on the ground as an item is,
	 * empty or full, as retail. One that holds anything, or whose contents are not known, asks first (bAsk); an empty one drops at once.
	 * A drop by hand is not automation: a protected pack and a pack with protected items drop the same way. A focus is sent too and the
	 * server refuses it. Over a creature or another object of the world: nothing. A pack is never put into another pack.
	 */
	FPackDropPlan PlanPackDrop(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State, int32 Pack, const FDropTarget& Target, const FItemFacts& Facts);

	// --- The large gems --------------------------------------------------------------------------------------------------------

	struct FGemState
	{
		bool bSelectTarget = false;
		bool bGiveSelected = false;
		bool bGiveAll = false;
	};
	/** Select Target: a player selected in the world. Give Selected: a target and a selection. Give All: a target. (Autopack: Sell Selected removed.) */
	FGemState GemState(bool bPlayerSelectedInWorld, bool bHasTarget, bool bHasSelection);
	/** Every unprotected item in the packs (Give All), in the inventory's order: not worn, not side packs. */
	TArray<int32> UnprotectedItems(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State);
	/** Give <n> items to <name>? */
	FString GiveAllQuestion(int32 Items, const FString& Name);

	// --- The queue -----------------------------------------------------------------------------------------------------------

	/** What the server has said about a step sent. */
	enum class EStepState : uint8
	{
		Pending,
		Done,
		Refused,
	};

	/** The client side of the queue: the game sends to the server and reads its answers; tests answer themselves. */
	struct FQueueSink
	{
		/** Can the step be sent now (the item is still there, there is room)? False: skipped, not sent. */
		TFunction<bool(const FStep&)> CanSend;
		TFunction<void(const FStep&)> Send;
		/** Has the server answered the step sent last (moved, worn, gone, or refused)? */
		TFunction<EStepState(const FStep&)> Poll;
		/** A line in the chat window. */
		TFunction<void(const FString&)> Chat;
	};

	/**
	 * Runs one series of steps one at a time: each is sent after the server answered the one before (or its time limit passed).
	 * A step that cannot go (no room, refused, gone, no answer in time) is skipped and the series goes on. Escape stops it after
	 * the step in progress. At the end, if anything was skipped, one chat line says how many of how many went.
	 */
	class FQueue
	{
	public:
		/** The time limit per step. */
		static inline constexpr double TimeLimitSeconds = 4.0;

		/**
		 * Starts a series; false (and nothing done) while one runs or there is nothing to do. Stage G: bStopOnRefusal, a step the
		 * server refuses stops the series (the steps after it are not sent).
		 */
		bool Start(ESeries Series, TArray<FStep> Steps, const FQueueSink& Sink, double Now, bool bStopOnRefusal = false);
		/** Stage G: the series was stopped by a refusal. */
		bool WasStoppedByRefusal() const { return bRefusalStop; }
		/** Sends, polls and times out; call often. */
		void Tick(double Now);
		/** Escape: no more steps are sent; the series ends once the step in progress is answered. */
		void Stop();
		bool IsRunning() const { return bRunning; }
		/** Escape was pressed: it ends once the step in progress is answered. */
		bool IsStopping() const { return bRunning && bStopped; }
		/** The hourglass and the progress tooltip show only for a series of more than one step. */
		bool ShowsProgress() const { return bRunning && Steps.Num() > 1; }
		/** Stage D5 1c: a step was sent and its answer is awaited; since when (the Now given to Start or Tick). */
		bool IsAwaitingAnswer() const { return bRunning && Steps.IsValidIndex(Current); }
		double GetSentAt() const { return SentAt; }
		/** Moving Items: 4 of 23 (the step in progress, counted from 1). */
		FString GetProgressText() const;
		ESeries GetSeries() const { return Series; }
		int32 NumSteps() const { return Steps.Num(); }
		int32 NumDone() const { return Went; }
		int32 NumSkipped() const { return Skipped; }
		/** The step being answered now (INDEX_NONE before the first or after the last). */
		int32 GetCurrent() const { return Current; }
		/** Log lines of the last series (one per step, then the end). */
		const TArray<FString>& GetLog() const { return Log; }
		/** Called once when a series ends. */
		TFunction<void()> OnFinished;

	private:
		void SendNext(double Now);
		void Finish();

		ESeries Series = ESeries::Move;
		TArray<FStep> Steps;
		FQueueSink Sink;
		bool bRunning = false;
		bool bStopped = false;
		bool bStopOnRefusal = false;
		bool bRefusalStop = false;
		int32 Current = INDEX_NONE;
		double SentAt = 0.0;
		int32 Went = 0;
		int32 Skipped = 0;
		TArray<FString> Log;
	};
}
