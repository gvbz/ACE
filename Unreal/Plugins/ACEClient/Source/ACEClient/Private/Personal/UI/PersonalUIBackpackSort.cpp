#include "Personal/UI/PersonalUIBackpackSort.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "ACETypes.h"
#include "Misc/ConfigCacheIni.h"

namespace PersonalUIBackpack
{
namespace
{
	const TCHAR* SettingsSection = TEXT("Personal.UI");
	const TCHAR* SortTypeKey = TEXT("SortType");

	const TCHAR* SavedWord(PersonalUISort::EType Type)
	{
		switch (Type)
		{
		case PersonalUISort::EType::Weight: return TEXT("Weight");
		case PersonalUISort::EType::Value: return TEXT("Value");
		default: return TEXT("ItemType");
		}
	}

	TOptional<PersonalUISort::EType>& ChosenType()
	{
		static TOptional<PersonalUISort::EType> Type;
		return Type;
	}

	/** How many of each pack's items may move, for one state of the inventory and of protection. */
	struct FSortCounts
	{
		uint64 Snapshot = MAX_uint64;
		uint64 Protection = MAX_uint64;
		TMap<int32, int32> Movable;
		int32 Updates = 0;
	};

	FSortCounts& SortCounts()
	{
		static FSortCounts Counts;
		return Counts;
	}

	/** A pack item as the sort sees it: from the client's object, or (tests with no client) from the snapshot's own values. */
	FPersonalUISortItem SortItemOf(const FPersonalUIBackpackItem& Item, bool& bKnown)
	{
		FPersonalUISortItem Out;
		const FPersonalUIBackpackEnv& E = Env();
		if (E.SortItem)
		{
			bKnown = E.SortItem(Item.Guid, Out);
			Out.Guid = Item.Guid;
			return Out;
		}
		FACEWorldObject Object;
		Object.Guid = Item.Guid;
		Object.Name = Item.Tip;
		Object.ItemType = Item.ItemType;
		Object.StackSize = Item.Count;
		Object.MaterialType = Item.MaterialType;
		Object.Structure = Item.Structure;
		Object.IconId = Item.IconId;
		bKnown = true;
		return PersonalUISort::MakeItem(Object);
	}
}

PersonalUISort::EType SortType()
{
	TOptional<PersonalUISort::EType>& Type = ChosenType();
	if (!Type.IsSet())
	{
		// With nothing saved: Item Type.
		Type = PersonalUISort::EType::ItemType;
		FString Saved;
		if (GConfig && GConfig->GetString(SettingsSection, SortTypeKey, Saved, GGameUserSettingsIni))
		{
			PersonalUISort::EType Read = PersonalUISort::EType::ItemType;
			if (PersonalUISort::ParseType(Saved, Read))
			{
				Type = Read;
			}
		}
	}
	return Type.GetValue();
}

void SetSortType(PersonalUISort::EType Type)
{
	if (SortType() == Type)
	{
		return;
	}
	ChosenType() = Type;
	if (GConfig)
	{
		GConfig->SetString(SettingsSection, SortTypeKey, SavedWord(Type), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack sort type %s"), PersonalUISort::TypeName(Type));
	// The Sort gems' tooltip names the type: the headings are built again.
	RebuildHeadings();
}

void ForgetSortTypeForTests()
{
	ChosenType().Reset();
}

FString SortTip()
{
	return PersonalUISort::TipText(SortType());
}

TArray<FPersonalUIMenuItem> SortMenuRows()
{
	TArray<FPersonalUIMenuItem> Rows;
	const PersonalUISort::EType Chosen = SortType();
	for (int32 T = 0; T < PersonalUISort::NumTypes; ++T)
	{
		const PersonalUISort::EType Type = PersonalUISort::EType(T);
		FPersonalUIMenuItem& Row = Rows.AddDefaulted_GetRef();
		Row.Text = PersonalUISort::TypeName(Type);
		Row.bRadio = true;
		Row.bChecked = Type == Chosen;
		// A row chooses the type; the menu closes; nothing is sorted.
		Row.OnPicked = FSimpleDelegate::CreateLambda([Type] { SetSortType(Type); });
	}
	return Rows;
}

FSortPlan PlanSort(int32 PackGuid, PersonalUISort::EType Type)
{
	FSortPlan Out;
	Out.Pack = PackGuid;
	Out.Type = Type;
	const FPersonalUIBackpackSnapshot& Snapshot = Current();
	const FPersonalUIBackpackPack* Pack = Snapshot.FindPack(PackGuid);
	if (!Snapshot.bValid || !Pack || Pack->bFocus)
	{
		return Out;
	}
	Out.bValid = true;
	const FOpenPacks& State = OpenPacks();
	TArray<int32> Now;
	TSet<int32> Fixed;
	for (const FPersonalUIBackpackItem& Item : Pack->Items)
	{
		bool bKnown = false;
		FPersonalUISortItem Sort = SortItemOf(Item, bKnown);
		// A protected item keeps its slot, and so does one the client has no description of yet.
		Sort.bFixed = !bKnown || IsProtected(Snapshot, State, Item.Guid);
		if (Sort.bFixed)
		{
			Fixed.Add(Item.Guid);
		}
		Now.Add(Item.Guid);
		Out.Items.Add(MoveTemp(Sort));
	}
	Out.Target = PersonalUISort::SortedOrder(Out.Items, PersonalUISort::TypeKeys(Type));
	Out.Moves = PersonalUISort::PlanMoves(Now, Out.Target, Fixed);
	Out.Plan.Series = ESeries::Move;
	for (const PersonalUISort::FMove& Move : Out.Moves)
	{
		// A move into the item's own pack at a slot: never a merge (the queue's Move sends none).
		FStep Step;
		Step.Kind = EStepKind::Move;
		Step.Item = Move.Item;
		Step.Target = PackGuid;
		Step.Placement = Move.Placement;
		Out.Plan.Steps.Add(Step);
	}
	return Out;
}

bool CanSortPack(int32 PackGuid)
{
	if (IsBusy() || IsPackProtected(PackGuid))
	{
		return false;
	}
	FSortCounts& Counts = SortCounts();
	const uint64 Snapshot = SnapshotRevision(), Protection = OpenPacks().GetProtectionRevision();
	if (Counts.Snapshot != Snapshot || Counts.Protection != Protection)
	{
		Counts.Snapshot = Snapshot;
		Counts.Protection = Protection;
		Counts.Movable.Reset();
	}
	const int32* Known = Counts.Movable.Find(PackGuid);
	if (!Known)
	{
		int32 Movable = 0;
		const FPersonalUIBackpackSnapshot& Shown = Current();
		const FPersonalUIBackpackPack* Pack = Shown.FindPack(PackGuid);
		if (Shown.bValid && Pack && !Pack->bFocus)
		{
			const FOpenPacks& State = OpenPacks();
			for (const FPersonalUIBackpackItem& Item : Pack->Items)
			{
				Movable += IsProtected(Shown, State, Item.Guid) ? 0 : 1;
			}
		}
		++Counts.Updates;
		Known = &Counts.Movable.Add(PackGuid, Movable);
	}
	return *Known >= 2;
}

int32 SortCountUpdatesForTests()
{
	return SortCounts().Updates;
}

bool SortPack(int32 PackGuid)
{
	if (!CanSortPack(PackGuid))
	{
		return false;
	}
	const FSortPlan Plan = PlanSort(PackGuid, SortType());
	const FPersonalUIBackpackPack* Pack = Current().FindPack(PackGuid);
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack sort: pack '%s' by %s, %d items, %d moves"), Pack ? *Pack->Name : TEXT("?"), PersonalUISort::TypeName(Plan.Type),
		Plan.Items.Num(), Plan.Moves.Num());
	return Plan.bValid && RunPlan(Plan.Plan);
}

TArray<FString> DescribeSortPlan(int32 PackGuid)
{
	TArray<FString> Lines;
	const FSortPlan Plan = PlanSort(PackGuid, SortType());
	const FPersonalUIBackpackPack* Pack = Current().FindPack(PackGuid);
	if (!Plan.bValid || !Pack)
	{
		Lines.Add(TEXT("sortplan: no such pack"));
		return Lines;
	}
	const TArray<PersonalUISort::FSortKey> Keys = PersonalUISort::TypeKeys(Plan.Type);
	Lines.Add(FString::Printf(TEXT("sortplan: pack '%s' by %s (%s), %d items, %d may move"), *Pack->Name, PersonalUISort::TypeName(Plan.Type), *PersonalUISort::ToString(Keys),
		Plan.Items.Num(), PersonalUISort::NumMovable(Plan.Items)));
	TMap<int32, const FPersonalUISortItem*> ById;
	for (int32 I = 0; I < Plan.Items.Num(); ++I)
	{
		const FPersonalUISortItem& Item = Plan.Items[I];
		ById.Add(Item.Guid, &Item);
		TArray<FString> Values;
		for (const PersonalUISort::FSortKey& Key : Keys)
		{
			Values.Add(FString::Printf(TEXT("%s=%s"), PersonalUISort::Code(Key.Key), *PersonalUISort::KeyText(Item, Key.Key)));
		}
		Lines.Add(FString::Printf(TEXT("sortplan: slot %d: 0x%08X '%s' class %s rank %d%s; %s"), I, uint32(Item.Guid), *Item.Name, PersonalObjectClass::Name(Item.Class),
			PersonalObjectClass::Rank(Item.Class), Item.bFixed ? TEXT(" (keeps its slot)") : TEXT(""), *FString::Join(Values, TEXT(" "))));
	}
	TArray<FString> Now, Planned;
	for (const FPersonalUISortItem& Item : Plan.Items)
	{
		Now.Add(FString::Printf(TEXT("%08X"), uint32(Item.Guid)));
	}
	for (int32 I = 0; I < Plan.Target.Num(); ++I)
	{
		const FPersonalUISortItem* Item = ById.FindRef(Plan.Target[I]);
		Planned.Add(FString::Printf(TEXT("%08X"), uint32(Plan.Target[I])));
		Lines.Add(FString::Printf(TEXT("sortplan: planned slot %d: 0x%08X '%s'"), I, uint32(Plan.Target[I]), Item ? *Item->Name : TEXT("?")));
	}
	Lines.Add(FString::Printf(TEXT("sortplan: order now: %s"), *FString::Join(Now, TEXT(" "))));
	Lines.Add(FString::Printf(TEXT("sortplan: order planned: %s"), *FString::Join(Planned, TEXT(" "))));
	for (const PersonalUISort::FMove& Move : Plan.Moves)
	{
		Lines.Add(FString::Printf(TEXT("sortplan: move 0x%08X to slot %d"), uint32(Move.Item), Move.Placement));
	}
	Lines.Add(FString::Printf(TEXT("sortplan: moves %d"), Plan.Moves.Num()));
	return Lines;
}
}
