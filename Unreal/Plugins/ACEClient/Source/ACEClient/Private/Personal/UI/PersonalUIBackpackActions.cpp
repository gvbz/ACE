#include "Personal/UI/PersonalUIBackpackActions.h"

namespace PersonalUIBackpack
{
// ---------------------------------------------------------------------------------------------------------------------------
// Selection

void FSelection::Click(int32 Guid, bool bCtrl, bool bShift, TConstArrayView<int32> Order)
{
	if (Guid == 0)
	{
		return;
	}
	const int32 From = Anchor != 0 ? Order.IndexOfByKey(Anchor) : INDEX_NONE;
	const int32 To = Order.IndexOfByKey(Guid);
	if (bShift && From != INDEX_NONE && To != INDEX_NONE)
	{
		// The range from the anchor to this item, both included, in the list's order; the anchor stays.
		if (!bCtrl)
		{
			Items.Reset();
		}
		for (int32 I = FMath::Min(From, To); I <= FMath::Max(From, To); ++I)
		{
			Items.AddUnique(Order[I]);
		}
		++Serial;
		return;
	}
	if (bCtrl && !bShift)
	{
		if (Items.Remove(Guid) == 0)
		{
			Items.Add(Guid);
		}
		Anchor = Guid;
		++Serial;
		return;
	}
	// A plain click (and Shift with no anchor in the list): the item alone.
	Items.Reset();
	Items.Add(Guid);
	Anchor = Guid;
	++Serial;
}

void FSelection::Clear()
{
	if (Items.Num() || Anchor)
	{
		Items.Reset();
		Anchor = 0;
		++Serial;
	}
}

void FSelection::Set(TConstArrayView<int32> Guids)
{
	Items.Reset();
	for (int32 Guid : Guids)
	{
		Items.AddUnique(Guid);
	}
	Anchor = Items.Num() ? Items[0] : 0;
	++Serial;
}

bool FSelection::Retain(const TSet<int32>& Existing)
{
	const int32 Removed = Items.RemoveAll([&Existing](int32 Guid) { return !Existing.Contains(Guid); });
	if (Anchor && !Existing.Contains(Anchor))
	{
		Anchor = 0;
	}
	if (Removed)
	{
		++Serial;
	}
	return Removed > 0;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Where an item is

FItemPlace FindItem(const FPersonalUIBackpackSnapshot& Snapshot, int32 Guid)
{
	FItemPlace Out;
	if (Guid == 0)
	{
		return Out;
	}
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		for (int32 S = 0; S < Pack.Items.Num(); ++S)
		{
			if (Pack.Items[S].Guid == Guid)
			{
				Out.Pack = Pack.Guid;
				Out.Slot = S;
				Out.Item = &Pack.Items[S];
				return Out;
			}
		}
	}
	for (int32 P = 0; P < Snapshot.Worn.Num(); ++P)
	{
		if (Snapshot.Worn[P].Guid == Guid)
		{
			Out.Place = P;
			Out.Item = &Snapshot.Worn[P];
			return Out;
		}
	}
	return Out;
}

TArray<int32> PackedItems(const FPersonalUIBackpackSnapshot& Snapshot)
{
	TArray<int32> Out;
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		for (const FPersonalUIBackpackItem& Item : Pack.Items)
		{
			// Side packs sit in the main backpack's list in the session; the snapshot keeps them out of it (the column), so every
			// entry here is an item.
			if (Item.Guid != 0 && !Snapshot.FindPack(Item.Guid))
			{
				Out.Add(Item.Guid);
			}
		}
	}
	return Out;
}

TArray<int32> ListOrder(const FPersonalUIBackpackSnapshot& Snapshot, TConstArrayView<int32> OpenBlocks)
{
	TArray<int32> Out;
	for (int32 PackGuid : OpenBlocks)
	{
		if (const FPersonalUIBackpackPack* Pack = Snapshot.FindPack(PackGuid))
		{
			for (const FPersonalUIBackpackItem& Item : Pack->Items)
			{
				if (Item.Guid != 0)
				{
					Out.Add(Item.Guid);
				}
			}
		}
	}
	return Out;
}

TSet<int32> AllIds(const FPersonalUIBackpackSnapshot& Snapshot)
{
	TSet<int32> Out;
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		Out.Add(Pack.Guid);
		for (const FPersonalUIBackpackItem& Item : Pack.Items)
		{
			Out.Add(Item.Guid);
		}
	}
	for (const FPersonalUIBackpackItem& Item : Snapshot.Worn)
	{
		if (Item.Guid != 0)
		{
			Out.Add(Item.Guid);
		}
	}
	return Out;
}

TArray<int32> InInventoryOrder(const FPersonalUIBackpackSnapshot& Snapshot, TConstArrayView<int32> Guids)
{
	TArray<int32> Out;
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		for (const FPersonalUIBackpackItem& Item : Pack.Items)
		{
			if (Guids.Contains(Item.Guid))
			{
				Out.AddUnique(Item.Guid);
			}
		}
	}
	for (const FPersonalUIBackpackItem& Item : Snapshot.Worn)
	{
		if (Item.Guid != 0 && Guids.Contains(Item.Guid))
		{
			Out.AddUnique(Item.Guid);
		}
	}
	return Out;
}

bool IsSalvage(const FPersonalUIBackpackItem& Item)
{
	// ItemType TinkeringMaterial (0x40000000) with a material: the server's salvage bags (Player_Crafting.cs, MaterialSalvage).
	return (uint32(Item.ItemType) & 0x40000000u) != 0 && Item.MaterialType != 0;
}

bool IsFullSalvage(const FPersonalUIBackpackItem& Item)
{
	// The server fills a bag while Structure < MaxStructure (GetSalvageBag); the world data gives MaxStructure 100.
	return Item.MaxStructure > 0 && Item.Structure >= Item.MaxStructure;
}

TArray<int32> SameKind(const FPersonalUIBackpackSnapshot& Snapshot, int32 Guid)
{
	TArray<int32> Out;
	const FItemPlace Place = FindItem(Snapshot, Guid);
	if (!Place.IsValid())
	{
		return Out;
	}
	const FPersonalUIBackpackItem& Of = *Place.Item;
	const bool bSalvage = IsSalvage(Of);
	if (!bSalvage && Of.WeenieClass == 0)
	{
		return Out;
	}
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		for (const FPersonalUIBackpackItem& Item : Pack.Items)
		{
			if (Item.Guid == 0)
			{
				continue;
			}
			// Salvage (stage D4): the same material, full with full and partial with partial, whatever the weenie class.
			const bool bSame = bSalvage ? IsSalvage(Item) && Item.MaterialType == Of.MaterialType && IsFullSalvage(Item) == IsFullSalvage(Of)
				: Item.WeenieClass == Of.WeenieClass;
			if (bSame)
			{
				Out.Add(Item.Guid);
			}
		}
	}
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Protection

bool IsProtected(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State, int32 Guid)
{
	const FItemPlace Place = FindItem(Snapshot, Guid);
	if (!Place.IsValid())
	{
		return false;
	}
	// Worn items are always protected.
	return Place.IsWorn() || State.IsItemProtected(Guid) || State.IsPackProtected(Place.Pack);
}

bool ShowsProtected(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State, int32 Guid)
{
	const FItemPlace Place = FindItem(Snapshot, Guid);
	return State.IsShowProtected() && Place.IsValid() && !Place.IsWorn() && IsProtected(Snapshot, State, Guid);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The right-click menu

const TCHAR* MenuRowText(EMenuRow Row)
{
	switch (Row)
	{
	case EMenuRow::Examine: return TEXT("Examine");
	case EMenuRow::SelectAll: return TEXT("Select All");
	case EMenuRow::SplitStack: return TEXT("Split Stack");
	case EMenuRow::MoveToPack: return TEXT("Move to Pack");
	case EMenuRow::SortPack: return TEXT("Sort Pack");
	case EMenuRow::Protect: return TEXT("Protect Items");
	case EMenuRow::Unprotect: return TEXT("Unprotect Items");
	}
	return TEXT("");
}

TArray<FMenuRowSpec> MenuRows(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State, TConstArrayView<int32> Selected, int32 Clicked,
	bool bBusy)
{
	TArray<FMenuRowSpec> Out;
	auto Add = [&Out](EMenuRow Row, bool bEnabled = true) -> FMenuRowSpec&
	{
		FMenuRowSpec& Spec = Out.AddDefaulted_GetRef();
		Spec.Row = Row;
		Spec.Text = MenuRowText(Row);
		Spec.bEnabled = bEnabled;
		return Spec;
	};
	TArray<const FPersonalUIBackpackItem*> Items;
	TArray<FItemPlace> Places;
	for (int32 Guid : Selected)
	{
		const FItemPlace Place = FindItem(Snapshot, Guid);
		if (Place.IsValid())
		{
			Items.Add(Place.Item);
			Places.Add(Place);
		}
	}
	if (Items.Num() == 0)
	{
		return Out;
	}
	if (Items.Num() == 1)
	{
		Add(EMenuRow::Examine);
		// Only with more of exactly that kind anywhere in the packs, open or closed. Hide UI fixes (gvbz, 2026-12-08): not on a protected
		// item or an item in a protected pack (Show Protected Items does not change it). With several selected there is no Select All.
		if (!Places[0].IsWorn() && !IsProtected(Snapshot, State, Items[0]->Guid) && SameKind(Snapshot, Items[0]->Guid).Num() > 1)
		{
			Add(EMenuRow::SelectAll);
		}
		// A stack of 2 or more in a pack: the target bar's split box (stage D5).
		if (Items[0]->Count > 1 && !Places[0].IsWorn())
		{
			Add(EMenuRow::SplitStack);
		}
	}
	if (Snapshot.Packs.Num() > 0)
	{
		FMenuRowSpec& Move = Add(EMenuRow::MoveToPack);
		for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
		{
			// Stage D5 1b: a focus takes nothing.
			if (!Pack.bFocus)
			{
				Move.Packs.Add(TPair<int32, FString>(Pack.Guid, Pack.Name));
			}
		}
	}
	// Sort Pack (gvbz, 2026-12-17): the right-clicked item's pack, the main pack or a side pack (not a worn item, not a focus), also with
	// several items selected. Not available while that pack is protected or a series runs.
	{
		const FItemPlace Place = Clicked != 0 ? FindItem(Snapshot, Clicked) : FItemPlace();
		const FPersonalUIBackpackPack* Pack = Place.IsValid() && !Place.IsWorn() ? Snapshot.FindPack(Place.Pack) : nullptr;
		if (Pack && !Pack->bFocus)
		{
			Add(EMenuRow::SortPack, !bBusy && !State.IsPackProtected(Pack->Guid)).SortPack = Pack->Guid;
		}
	}
	// Protect Items: some selected item is not protected; Unprotect Items: some is marked by itself. Worn items are always
	// protected, so neither applies to them.
	bool bAnyUnprotected = false, bAnyMarked = false;
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		if (Places[I].IsWorn())
		{
			continue;
		}
		bAnyUnprotected |= !IsProtected(Snapshot, State, Items[I]->Guid);
		bAnyMarked |= State.IsItemProtected(Items[I]->Guid);
	}
	if (bAnyUnprotected)
	{
		Add(EMenuRow::Protect);
	}
	if (bAnyMarked)
	{
		Add(EMenuRow::Unprotect);
	}
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Steps and series

FString FStep::Describe() const
{
	switch (Kind)
	{
	case EStepKind::Move: return FString::Printf(TEXT("move 0x%08X to 0x%08X slot %d"), uint32(Item), uint32(Target), Placement);
	case EStepKind::Merge: return FString::Printf(TEXT("merge 0x%08X into 0x%08X (%d)"), uint32(Item), uint32(Target), Amount);
	case EStepKind::Wield: return FString::Printf(TEXT("wield 0x%08X at 0x%llX"), uint32(Item), Mask);
	case EStepKind::Drop: return FString::Printf(TEXT("drop 0x%08X"), uint32(Item));
	case EStepKind::Give: return FString::Printf(TEXT("give 0x%08X to 0x%08X"), uint32(Item), uint32(Target));
	case EStepKind::SellAdd: return FString::Printf(TEXT("add 0x%08X to the sell list"), uint32(Item));
	case EStepKind::World: return FString::Printf(TEXT("retail's world drop of 0x%08X (%d) at %.0f,%.0f"), uint32(Item), Amount, Point.X, Point.Y);
	case EStepKind::Retail: return FString::Printf(TEXT("retail's drop of 0x%08X (%d) on its window at %.0f,%.0f"), uint32(Item), Amount, Point.X, Point.Y);
	case EStepKind::TradeAdd: return FString::Printf(TEXT("add 0x%08X to the trade"), uint32(Item));
	case EStepKind::SalvageAdd: return FString::Printf(TEXT("add 0x%08X to the salvage"), uint32(Item));
	case EStepKind::Split: return FString::Printf(TEXT("split %d of 0x%08X into 0x%08X slot %d"), Amount, uint32(Item), uint32(Target), Placement);
	case EStepKind::PackOrder: return FString::Printf(TEXT("pack 0x%08X to place %d of the column"), uint32(Item), Placement + 1);
	case EStepKind::Buy: return FString::Printf(TEXT("buy %d of 0x%08X from 0x%08X"), Amount, uint32(Item), uint32(Target));
	case EStepKind::PackGround: return FString::Printf(TEXT("pack 0x%08X onto the ground"), uint32(Item));
	case EStepKind::HouseAdd: return Amount > 0 ? FString::Printf(TEXT("give %d of 0x%08X to the house"), Amount, uint32(Item)) : FString::Printf(TEXT("give 0x%08X to the house"), uint32(Item));
	}
	return FString();
}

const TCHAR* SeriesVerb(ESeries Series)
{
	switch (Series)
	{
	case ESeries::Move: return TEXT("Moving Items");
	case ESeries::Give: return TEXT("Giving Items");
	case ESeries::Sell: return TEXT("Adding Items");
	case ESeries::Drop: return TEXT("Dropping Items");
	case ESeries::Trade: return TEXT("Adding Items");
	case ESeries::Salvage: return TEXT("Adding Items");
	case ESeries::Buy: return TEXT("Buying Items");
	case ESeries::House: return TEXT("Adding Items");
	}
	return TEXT("");
}

FString ProgressText(ESeries Series, int32 Done, int32 Total)
{
	return FString::Printf(TEXT("%s: %d of %d"), SeriesVerb(Series), Done, Total);
}

FString SkippedLine(ESeries Series, int32 Went, int32 Total)
{
	const TCHAR* Past = Series == ESeries::Give ? TEXT("given") : Series == ESeries::Sell ? TEXT("added to the sell list") : Series == ESeries::Drop ? TEXT("dropped")
		: Series == ESeries::Trade ? TEXT("added to the trade") : Series == ESeries::Buy ? TEXT("bought") : Series == ESeries::House ? TEXT("given") : TEXT("moved");
	return FString::Printf(TEXT("%d of %d items %s."), Went, Total, Past);
}

// ---------------------------------------------------------------------------------------------------------------------------
// Dropping

namespace
{
	bool IsStackOfSameKind(const FPersonalUIBackpackItem& A, const FPersonalUIBackpackItem& B)
	{
		return A.Guid != B.Guid && A.WeenieClass != 0 && A.WeenieClass == B.WeenieClass && A.MaxStack > 1 && B.MaxStack > 1;
	}

	/** Steps that put items into a pack from a slot on (INDEX_NONE: its end), each after the one before; none for an item already there. */
	void AddMoves(const FPersonalUIBackpackSnapshot& Snapshot, TConstArrayView<int32> Items, int32 PackGuid, int32 FromSlot, const FItemFacts& Facts, TArray<FStep>& Out)
	{
		const FPersonalUIBackpackPack* Pack = Snapshot.FindPack(PackGuid);
		// Stage D5 1b: nothing goes into a focus.
		if (!Pack || Pack->bFocus)
		{
			return;
		}
		int32 Slot = FromSlot == INDEX_NONE ? Pack->Items.Num() : FMath::Min(FromSlot, Pack->Items.Num());
		for (int32 Guid : Items)
		{
			const FItemPlace Place = FindItem(Snapshot, Guid);
			if (!Place.IsValid() || Snapshot.FindPack(Guid))
			{
				continue;
			}
			// Already in that pack, and not to another slot of it: nothing to do.
			if (Place.Pack == PackGuid && FromSlot == INDEX_NONE)
			{
				continue;
			}
			FStep Step;
			Step.Kind = EStepKind::Move;
			Step.Item = Guid;
			Step.Target = PackGuid;
			// Within the same pack the server takes the item out before putting it in at the slot.
			Step.Placement = Place.Pack == PackGuid && Place.Slot < Slot ? Slot - 1 : Slot;
			Out.Add(Step);
			++Slot;
		}
	}
}

const TCHAR* CannotEquipText()
{
	return TEXT("That item cannot be equipped there.");
}

FDropPlan PlanDrop(const FPersonalUIBackpackSnapshot& Snapshot, TConstArrayView<int32> InItems, const FDropTarget& Target, const FItemFacts& Facts, int32 Amount)
{
	FDropPlan Plan;
	const TArray<int32> Items = InInventoryOrder(Snapshot, InItems);
	if (Items.Num() == 0)
	{
		return Plan;
	}
	// Stage D5: part of one stack (the split box open).
	const FItemPlace Part = FindItem(Snapshot, Items[0]);
	if (Amount > 0 && Items.Num() == 1 && Part.IsValid() && Amount < FMath::Max(1, Part.Item->Count))
	{
		FStep Step;
		Step.Item = Items[0];
		Step.Amount = Amount;
		switch (Target.Kind)
		{
		case EDropKind::PackSlot:
		case EDropKind::Pack:
		{
			const FPersonalUIBackpackPack* Pack = Snapshot.FindPack(Target.Pack);
			if (!Pack)
			{
				return Plan;
			}
			if (Target.Kind == EDropKind::PackSlot && Pack->Items.IsValidIndex(Target.Slot))
			{
				const FPersonalUIBackpackItem& Under = Pack->Items[Target.Slot];
				if (Under.Guid == Items[0])
				{
					return Plan;
				}
				if (IsStackOfSameKind(*Part.Item, Under))
				{
					Step.Kind = EStepKind::Merge;
					Step.Target = Under.Guid;
					Plan.Steps.Add(Step);
					return Plan;
				}
			}
			// A new stack: there needs to be an empty slot in that pack.
			if (Pack->Items.Num() >= Pack->Slots)
			{
				return Plan;
			}
			Step.Kind = EStepKind::Split;
			Step.Target = Pack->Guid;
			Step.Placement = Target.Kind == EDropKind::PackSlot ? FMath::Clamp(Target.Slot, 0, Pack->Items.Num()) : Pack->Items.Num();
			Plan.Steps.Add(Step);
			return Plan;
		}
		case EDropKind::Ground:
		case EDropKind::Creature:
		case EDropKind::WorldObject:
			Plan.Series = ESeries::Drop;
			Step.Kind = EStepKind::World;
			Step.Point = Target.Point;
			Plan.Steps.Add(Step);
			return Plan;
		case EDropKind::Retail:
			// Housing windows: part of a stack on the House window: retail's staging splits it first.
			if (Target.RetailKind == ERetailKind::House)
			{
				if (!Facts.HouseTakes || Facts.HouseTakes(Items[0]))
				{
					Plan.Series = ESeries::House;
					Step.Kind = EStepKind::HouseAdd;
					Plan.Steps.Add(Step);
				}
				return Plan;
			}
			Step.Kind = EStepKind::Retail;
			Step.Point = Target.Point;
			Plan.Steps.Add(Step);
			return Plan;
		default:
			return Plan;
		}
	}
	switch (Target.Kind)
	{
	case EDropKind::PackSlot:
	{
		const FPersonalUIBackpackPack* Pack = Snapshot.FindPack(Target.Pack);
		if (!Pack)
		{
			return Plan;
		}
		// Onto a stack of the same kind (a single item dragged): it joins the stack.
		if (Items.Num() == 1 && Pack->Items.IsValidIndex(Target.Slot))
		{
			const FItemPlace From = FindItem(Snapshot, Items[0]);
			const FPersonalUIBackpackItem& Under = Pack->Items[Target.Slot];
			if (Under.Guid == Items[0])
			{
				return Plan;
			}
			if (From.IsValid() && IsStackOfSameKind(*From.Item, Under))
			{
				FStep Step;
				Step.Kind = EStepKind::Merge;
				Step.Item = Items[0];
				Step.Target = Under.Guid;
				Step.Amount = FMath::Max(1, From.Item->Count);
				Plan.Steps.Add(Step);
				return Plan;
			}
		}
		AddMoves(Snapshot, Items, Target.Pack, FMath::Max(0, Target.Slot), Facts, Plan.Steps);
		return Plan;
	}
	case EDropKind::Pack:
		AddMoves(Snapshot, Items, Target.Pack, INDEX_NONE, Facts, Plan.Steps);
		return Plan;
	case EDropKind::Equip:
	{
		// Dragging on the model (2026-12-03): one mana stone or item used on a target, on the model: used on the character.
		if (Target.Place == INDEX_NONE && Items.Num() == 1 && Facts.UsedOnTarget)
		{
			const FItemPlace Place = FindItem(Snapshot, Items[0]);
			if (Place.IsValid() && !Place.IsWorn() && Facts.UsedOnTarget(Items[0]))
			{
				Plan.UseOnCharacter = Items[0];
				return Plan;
			}
		}
		for (int32 Guid : Items)
		{
			const FItemPlace Place = FindItem(Snapshot, Guid);
			const int64 Valid = Facts.ValidLocations ? Facts.ValidLocations(Guid) : 0;
			if (!Place.IsValid() || Place.IsWorn() || Valid == 0)
			{
				// Dragging on the model (2026-12-03): an item of the packs the model cannot take shows the notice (a worn item let
				// go on it is already worn: nothing).
				Plan.bCannotEquip |= Target.Place == INDEX_NONE && Place.IsValid() && !Place.IsWorn();
				continue;
			}
			// A place takes the item only where it can be worn; the model takes it wherever it goes.
			int64 Mask = Valid;
			if (Target.Place != INDEX_NONE && Places().IsValidIndex(Target.Place))
			{
				Mask = Valid & Places()[Target.Place].Mask;
				if (Mask == 0)
				{
					continue;
				}
			}
			FStep Step;
			Step.Kind = EStepKind::Wield;
			Step.Item = Guid;
			Step.Mask = Mask;
			Plan.Steps.Add(Step);
		}
		return Plan;
	}
	case EDropKind::Ground:
	case EDropKind::Creature:
	case EDropKind::WorldObject:
	{
		Plan.Series = ESeries::Drop;
		// One item: retail's own world drop decides, as a retail drag would (the ground with no question, a player, an NPC, a
		// vendor, an object it is used with, a stack it joins, a container's rule).
		if (Items.Num() == 1)
		{
			const FItemPlace Place = FindItem(Snapshot, Items[0]);
			FStep Step;
			Step.Kind = EStepKind::World;
			Step.Item = Items[0];
			Step.Amount = Place.IsValid() ? FMath::Max(1, Place.Item->Count) : 1;
			Step.Point = Target.Point;
			Plan.Steps.Add(Step);
			return Plan;
		}
		// Several: on the ground dropped one at a time after Drop Multiple Items?; on anything else nothing.
		if (Target.Kind == EDropKind::Ground)
		{
			for (int32 Guid : Items)
			{
				FStep Step;
				Step.Kind = EStepKind::Drop;
				Step.Item = Guid;
				Plan.Steps.Add(Step);
			}
			Plan.bAskFirst = true;
		}
		return Plan;
	}
	case EDropKind::Retail:
	{
		// Stage G: a new window in retail's place takes even one item by the steps below.
		if (Items.Num() == 1 && !Target.bOwnWindow)
		{
			// One item: as retail's own drag would go there.
			const FItemPlace Place = FindItem(Snapshot, Items[0]);
			FStep Step;
			Step.Kind = EStepKind::Retail;
			Step.Item = Items[0];
			Step.Amount = Place.IsValid() ? FMath::Max(1, Place.Item->Count) : 1;
			Step.Point = Target.Point;
			Plan.Steps.Add(Step);
			return Plan;
		}
		// Several: the sell list and the trade one at a time, the loot and chest window moved into its container; the shortcut
		// bar, the doll and the retail inventory panel take no selection.
		for (int32 Guid : Items)
		{
			FStep Step;
			Step.Item = Guid;
			switch (Target.RetailKind)
			{
			case ERetailKind::VendorSell:
				Plan.Series = ESeries::Sell;
				Step.Kind = EStepKind::SellAdd;
				break;
			case ERetailKind::Trade:
				Plan.Series = ESeries::Trade;
				Step.Kind = EStepKind::TradeAdd;
				break;
			case ERetailKind::Salvage:
				Plan.Series = ESeries::Salvage;
				Step.Kind = EStepKind::SalvageAdd;
				break;
			case ERetailKind::House:
				// Housing windows: only what the house still needs (the cursor shows it does not fit otherwise).
				if (Facts.HouseTakes && !Facts.HouseTakes(Guid))
				{
					continue;
				}
				Plan.Series = ESeries::House;
				Step.Kind = EStepKind::HouseAdd;
				break;
			case ERetailKind::Container:
				Plan.Series = ESeries::Move;
				Step.Kind = EStepKind::Move;
				Step.Target = Target.Container;
				// At the container's end: the server puts a placement past the end last.
				Step.Placement = 4096;
				Step.bOutside = true;
				break;
			default:
				return FDropPlan();
			}
			if (Target.RetailKind == ERetailKind::Container && Target.Container == 0)
			{
				return FDropPlan();
			}
			Plan.Steps.Add(Step);
		}
		return Plan;
	}
	case EDropKind::None:
	default:
		return Plan;
	}
}

FDropPlan PlanFromRetail(const FPersonalUIBackpackSnapshot& Snapshot, int32 Item, int32 Amount, const FDropTarget& Target, const FItemFacts& Facts)
{
	// The character's own item (from the retail inventory panel): as a drag on the page.
	if (FindItem(Snapshot, Item).IsValid())
	{
		return PlanDrop(Snapshot, {Item}, Target, Facts);
	}
	FDropPlan Plan;
	FStep Step;
	Step.Item = Item;
	Step.Amount = FMath::Max(1, Amount);
	switch (Target.Kind)
	{
	case EDropKind::PackSlot:
	case EDropKind::Pack:
	{
		const FPersonalUIBackpackPack* Pack = Snapshot.FindPack(Target.Pack);
		if (!Pack || Pack->bFocus)
		{
			return Plan;
		}
		Step.Kind = EStepKind::Move;
		Step.Target = Target.Pack;
		Step.Placement = Target.Kind == EDropKind::PackSlot ? FMath::Clamp(Target.Slot, 0, Pack->Items.Num()) : Pack->Items.Num();
		Plan.Steps.Add(Step);
		return Plan;
	}
	case EDropKind::Equip:
	{
		const int64 Valid = Facts.ValidLocations ? Facts.ValidLocations(Item) : 0;
		const int64 Mask = Target.Place != INDEX_NONE && Places().IsValidIndex(Target.Place) ? Valid & Places()[Target.Place].Mask : Valid;
		if (Mask != 0)
		{
			Step.Kind = EStepKind::Wield;
			Step.Mask = Mask;
			Plan.Steps.Add(Step);
		}
		return Plan;
	}
	default:
		return Plan;
	}
}

FDropPlan PlanMoveToPack(const FPersonalUIBackpackSnapshot& Snapshot, TConstArrayView<int32> InItems, int32 Pack, const FItemFacts& Facts)
{
	FDropPlan Plan;
	AddMoves(Snapshot, InInventoryOrder(Snapshot, InItems), Pack, INDEX_NONE, Facts, Plan.Steps);
	return Plan;
}

FPackDropPlan PlanPackDrop(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State, int32 PackGuid, const FDropTarget& Target, const FItemFacts& Facts)
{
	FPackDropPlan Out;
	const FPersonalUIBackpackPack* Pack = Snapshot.FindPack(PackGuid);
	// Stage D5 1b: onto a place of the packs column (not a block's ground): it moves to that place, the others shift.
	if (Pack && !Pack->bMain && Target.Kind == EDropKind::Pack && Target.Slot != INDEX_NONE)
	{
		const int32 Sides = Snapshot.Packs.Num() - 1;
		const int32 From = Snapshot.PackIndex(PackGuid) - 1;
		// The main backpack's place is no target; an empty place is the last one.
		if (Target.Slot <= 0 || Sides <= 0 || From < 0)
		{
			return Out;
		}
		const int32 To = FMath::Min(Target.Slot - 1, Sides - 1);
		if (To == From)
		{
			return Out;
		}
		FStep Step;
		Step.Kind = EStepKind::PackOrder;
		Step.Item = PackGuid;
		Step.Target = Snapshot.PlayerGuid != 0 ? Snapshot.PlayerGuid : Snapshot.Packs[0].Guid;
		Step.Placement = To;
		Out.Kind = EPackDrop::Order;
		Out.Plan.Steps.Add(Step);
		return Out;
	}
	// Second changes: let go over the world: the pack itself onto the ground, as an item, empty or full; one that holds anything (or
	// whose contents are not known) asks first. Protection does not matter here: a drop by hand is not automation.
	if (Pack && !Pack->bMain && Target.Kind == EDropKind::Ground)
	{
		FStep Step;
		Step.Kind = EStepKind::PackGround;
		Step.Item = PackGuid;
		Out.Kind = EPackDrop::Ground;
		Out.Plan.Series = ESeries::Drop;
		Out.Plan.Steps.Add(Step);
		Out.bAsk = !Pack->bFocus && (Pack->Items.Num() > 0 || (Facts.ContentsKnown && !Facts.ContentsKnown(PackGuid)));
		return Out;
	}
	// A focus goes nowhere else.
	if (Pack && Pack->bFocus)
	{
		return Out;
	}
	// Server windows run 2: a side pack onto the new vendor or salvage window: retail's own add of the pack (its items, by retail's
	// rules and messages), one step; onto the new trade window: its items one at a time, as several items dropped there.
	// Housing windows: onto the House window: its items one at a time but the protected ones, as onto the trade window.
	if (Pack && !Pack->bMain && Target.Kind == EDropKind::Retail && Target.bOwnWindow
		&& (Target.RetailKind == ERetailKind::VendorSell || Target.RetailKind == ERetailKind::Salvage || Target.RetailKind == ERetailKind::Trade
			|| Target.RetailKind == ERetailKind::House))
	{
		TArray<int32> Offered;
		bool bAnyProtected = false;
		for (const FPersonalUIBackpackItem& Item : Pack->Items)
		{
			if (Item.Guid != 0 && !IsProtected(Snapshot, State, Item.Guid))
			{
				Offered.Add(Item.Guid);
			}
			bAnyProtected |= Item.Guid != 0 && IsProtected(Snapshot, State, Item.Guid);
		}
		// After-merge build 4b (gvbz, 2026-12-02, standards 5.2): protected items stay out of a dropped pack in every window. The trade
		// window, and the vendor and salvage windows when the pack holds a protected item: its other items one at a time, as several items
		// dropped there.
		if (Target.RetailKind == ERetailKind::Trade || Target.RetailKind == ERetailKind::House || bAnyProtected)
		{
			Out.Plan = PlanDrop(Snapshot, Offered, Target, Facts);
		}
		else
		{
			FStep Step;
			Step.Kind = Target.RetailKind == ERetailKind::Salvage ? EStepKind::SalvageAdd : EStepKind::SellAdd;
			Step.Item = PackGuid;
			Out.Plan.Series = Target.RetailKind == ERetailKind::Salvage ? ESeries::Salvage : ESeries::Sell;
			Out.Plan.Steps.Add(Step);
		}
		Out.Kind = Out.Plan.Steps.Num() ? EPackDrop::Contents : EPackDrop::None;
		return Out;
	}
	// The main backpack cannot be dragged; a side pack goes only onto another pack's slot or the loot and chest window's list.
	const bool bOnPack = Target.Kind == EDropKind::PackSlot && Target.Pack != PackGuid && Snapshot.FindPack(Target.Pack);
	const bool bOnChest = Target.Kind == EDropKind::Retail && Target.RetailKind == ERetailKind::Container && Target.Container != 0 && Target.Container != PackGuid;
	if (!Pack || Pack->bMain || (!bOnPack && !bOnChest))
	{
		return Out;
	}
	if (Pack->Items.Num() == 0)
	{
		// Empty: the pack itself, as retail moves a pack (the server takes a pack only into the character or house storage).
		const int32 Into = bOnPack ? Target.Pack : Target.Container;
		if (bOnPack && Snapshot.FindPack(Into)->bMain)
		{
			// Already in the main backpack.
			return Out;
		}
		if (!Facts.HasRoom || !Facts.HasRoom(PackGuid, Into))
		{
			Out.Kind = EPackDrop::NoRoomForPack;
			return Out;
		}
		FStep Step;
		Step.Kind = EStepKind::Move;
		Step.Item = PackGuid;
		Step.Target = Into;
		Step.Placement = bOnPack ? 0 : 4096;
		Step.bOutside = bOnChest;
		Out.Kind = EPackDrop::Pack;
		Out.Plan.Steps.Add(Step);
		return Out;
	}
	// Its items, but the protected ones (all of them with Protect Pack on), in their order.
	TArray<int32> Items;
	for (const FPersonalUIBackpackItem& Item : Pack->Items)
	{
		if (Item.Guid != 0 && !IsProtected(Snapshot, State, Item.Guid))
		{
			Items.Add(Item.Guid);
		}
	}
	if (bOnPack)
	{
		const FPersonalUIBackpackPack* Into = Snapshot.FindPack(Target.Pack);
		// As many as the pack has free slots; the rest stay.
		const int32 Free = FMath::Max(0, Into->Slots - Into->Items.Num());
		Items.SetNum(FMath::Min(Items.Num(), Free));
		AddMoves(Snapshot, Items, Target.Pack, FMath::Max(0, Target.Slot), Facts, Out.Plan.Steps);
	}
	else
	{
		for (int32 Guid : Items)
		{
			FStep Step;
			Step.Kind = EStepKind::Move;
			Step.Item = Guid;
			Step.Target = Target.Container;
			Step.Placement = 4096;
			Step.bOutside = true;
			Out.Plan.Steps.Add(Step);
		}
	}
	Out.Kind = Out.Plan.Steps.Num() ? EPackDrop::Contents : EPackDrop::None;
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The large gems

FGemState GemState(bool bPlayerSelectedInWorld, bool bHasTarget, bool bHasSelection)
{
	FGemState Out;
	Out.bSelectTarget = bPlayerSelectedInWorld;
	Out.bGiveSelected = bHasTarget && bHasSelection;
	Out.bGiveAll = bHasTarget;
	return Out;
}

TArray<int32> UnprotectedItems(const FPersonalUIBackpackSnapshot& Snapshot, const FOpenPacks& State)
{
	TArray<int32> Out;
	for (int32 Guid : PackedItems(Snapshot))
	{
		if (!IsProtected(Snapshot, State, Guid))
		{
			Out.Add(Guid);
		}
	}
	return Out;
}

FString GiveAllQuestion(int32 Items, const FString& Name)
{
	return FString::Printf(TEXT("Give %d items to %s?"), Items, *Name);
}

FString PackDropQuestion(const FString& PackName)
{
	return FString::Printf(TEXT("Drop %s and Its Contents?"), *PackName);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The queue

bool FQueue::Start(ESeries InSeries, TArray<FStep> InSteps, const FQueueSink& InSink, double Now, bool bInStopOnRefusal)
{
	if (bRunning || InSteps.Num() == 0)
	{
		return false;
	}
	Series = InSeries;
	Steps = MoveTemp(InSteps);
	Sink = InSink;
	bRunning = true;
	bStopped = false;
	bStopOnRefusal = bInStopOnRefusal;
	bRefusalStop = false;
	Current = INDEX_NONE;
	Went = 0;
	Skipped = 0;
	Log.Reset();
	Log.Add(FString::Printf(TEXT("series started: %s, %d steps"), SeriesVerb(Series), Steps.Num()));
	SendNext(Now);
	return true;
}

void FQueue::SendNext(double Now)
{
	while (bRunning)
	{
		if (bStopped || Current + 1 >= Steps.Num())
		{
			Finish();
			return;
		}
		++Current;
		const FStep& Step = Steps[Current];
		if (Sink.CanSend && !Sink.CanSend(Step))
		{
			// Gone, no room: skipped, the series goes on.
			++Skipped;
			Log.Add(FString::Printf(TEXT("%d of %d: %s skipped (cannot go)"), Current + 1, Steps.Num(), *Step.Describe()));
			continue;
		}
		if (Sink.Send)
		{
			Sink.Send(Step);
		}
		SentAt = Now;
		Log.Add(FString::Printf(TEXT("%d of %d: %s sent"), Current + 1, Steps.Num(), *Step.Describe()));
		return;
	}
}

void FQueue::Tick(double Now)
{
	if (!bRunning || !Steps.IsValidIndex(Current))
	{
		return;
	}
	const FStep& Step = Steps[Current];
	const EStepState State = Sink.Poll ? Sink.Poll(Step) : EStepState::Done;
	// A give may need the character to walk to the receiver first; so may a move into a chest (stage D4: the server walks there,
	// then plays the pickup, before it answers).
	const double Limit = Step.Kind == EStepKind::Give || Step.bOutside ? TimeLimitSeconds * 3.0 : TimeLimitSeconds;
	if (State == EStepState::Pending && Now - SentAt < Limit)
	{
		return;
	}
	if (State == EStepState::Done)
	{
		++Went;
		Log.Add(FString::Printf(TEXT("%d of %d: answered after %.2f s"), Current + 1, Steps.Num(), Now - SentAt));
	}
	else
	{
		++Skipped;
		Log.Add(FString::Printf(TEXT("%d of %d: %s, skipped"), Current + 1, Steps.Num(), State == EStepState::Refused ? TEXT("refused") : TEXT("no answer in time")));
		// Stage G (the loot window): a refusal stops the series; the server's message is in the chat.
		if (State == EStepState::Refused && bStopOnRefusal && !bStopped)
		{
			bStopped = true;
			bRefusalStop = true;
			Log.Add(FString::Printf(TEXT("stopped (refused) at %d of %d"), Current + 1, Steps.Num()));
		}
	}
	SendNext(Now);
}

void FQueue::Stop()
{
	if (bRunning && !bStopped)
	{
		bStopped = true;
		Log.Add(FString::Printf(TEXT("stopped (Escape) at %d of %d"), Current + 1, Steps.Num()));
	}
}

FString FQueue::GetProgressText() const
{
	return ProgressText(Series, FMath::Clamp(Current + 1, 1, FMath::Max(1, Steps.Num())), Steps.Num());
}

void FQueue::Finish()
{
	bRunning = false;
	const int32 Total = Steps.Num();
	// Steps not sent after Escape count as not gone.
	Log.Add(FString::Printf(TEXT("series done: %d of %d went, %d skipped%s"), Went, Total, Skipped, bStopped ? TEXT(", stopped") : TEXT("")));
	// Second changes: a pack dropped on the ground that the server refused has the server's own line, no count.
	const bool bPackGround = Total == 1 && Steps[0].Kind == EStepKind::PackGround;
	if (Went < Total && Sink.Chat && !bPackGround)
	{
		Sink.Chat(SkippedLine(Series, Went, Total));
	}
	Current = INDEX_NONE;
	if (OnFinished)
	{
		OnFinished();
	}
}
}
