// New interface, item database: the collector (PersonalUIItemDbCollect.h).
#include "Personal/UI/PersonalUIItemDbCollect.h"
#include "Personal/PersonalObjectClass.h"

namespace PersonalUIItemDbCollectData
{
	using E = EPersonalObjectClass;

	bool IsClass(int32 Class, E Which)
	{
		return Class == int32(Which);
	}

	/** The plugin's NO_APPRAISAL (main.lua 310). */
	bool IsNoAppraisalClass(int32 Class)
	{
		for (const E C : {E::Salvage, E::SpellComponent, E::Food, E::Money, E::TradeNote, E::Plant, E::Ust, E::Foci, E::Bundle, E::Container})
		{
			if (Class == int32(C))
			{
				return true;
			}
		}
		return false;
	}

	/** The plugin's is_aetheria: plain "Aetheria", or an item for the sigil slots (0x70000000). */
	bool IsAetheria(const PersonalUIItemDb::FLiveItem& It)
	{
		return It.Name == TEXT("Aetheria") || (It.ValidSlots & 0x70000000LL) != 0;
	}

	/** The plugin's is_rare: the rare underlay (23308, 0x5B0C; the client's DID has 0x06 in front). */
	bool IsRare(const PersonalUIItemDb::FLiveItem& It)
	{
		return (It.Underlay & 0x00FFFFFF) == 23308;
	}
}

namespace PersonalUIItemDb
{
namespace Collect
{
using namespace PersonalUIItemDbCollectData;

bool IsSaved(int32 Class)
{
	return !IsClass(Class, E::Container) && !IsClass(Class, E::Foci);
}

bool NeedsDetails(const FLiveItem& It)
{
	if (!IsSaved(It.Class))
	{
		return false;
	}
	if (IsAetheria(It) || IsRare(It))
	{
		return true;
	}
	if (IsNoAppraisalClass(It.Class))
	{
		return false;
	}
	// is_ammo: a missile weapon that stacks.
	if (IsClass(It.Class, E::MissileWeapon) && It.MaxStack > 1)
	{
		return false;
	}
	if (IsClass(It.Class, E::Misc))
	{
		// is_summon on the name (its int 91 is known only after an appraisal), is_foolproof.
		return It.Name.EndsWith(TEXT("Essence")) || It.Name.Contains(TEXT("Essence (")) || It.Name.EndsWith(TEXT(" Foolproof"));
	}
	return true;
}

FString FullName(const FString& Name, const FString& MaterialName)
{
	if (!MaterialName.IsEmpty() && !Name.StartsWith(MaterialName + TEXT(" ")))
	{
		return MaterialName + TEXT(" ") + Name;
	}
	return Name;
}

FResult Reconcile(TArray<FItem>& Items, TConstArrayView<FLiveItem> Live, int64 Now)
{
	FResult R;
	TMap<int32, int32> Old;
	Old.Reserve(Items.Num());
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		Old.Add(Items[I].Guid, I);
	}
	TArray<FItem> Out;
	Out.Reserve(Live.Num());
	TSet<int32> Kept;
	for (const FLiveItem& L : Live)
	{
		if (L.Guid == 0 || !IsSaved(L.Class) || Kept.Contains(L.Guid))
		{
			continue;
		}
		Kept.Add(L.Guid);
		FItem It;
		const int32* At = Old.Find(L.Guid);
		if (At)
		{
			It = MoveTemp(Items[*At]);
		}
		const bool bLookChanged = At && (It.Name != L.Name || It.Icon != L.Icon || It.Overlay != L.Overlay || It.Underlay != L.Underlay
			|| It.Material != L.Material);
		// The Global Inventory build's fields count as a move: saved without an appraisal (items saved before they were kept get them so).
		const bool bMoved = At && (It.Stack != L.Stack || It.Place != L.Place || It.Container != L.Container || It.WornSlot != L.WornSlot
			|| It.MaxStack != L.MaxStack || It.ValidSlots != L.ValidSlots || It.Coverage != L.Coverage || It.Effects != L.Effects || It.ItemType != L.ItemType
			|| It.Structure != L.Structure || It.MaxStructure != L.MaxStructure || It.Workmanship != L.Workmanship);
		It.Guid = L.Guid;
		It.Name = L.Name;
		It.Class = L.Class;
		It.Wcid = L.Wcid;
		It.Icon = L.Icon;
		It.Overlay = L.Overlay;
		It.Underlay = L.Underlay;
		It.Material = L.Material;
		It.Stack = L.Stack;
		It.MaxStack = L.MaxStack;
		It.ValidSlots = L.ValidSlots;
		It.Coverage = L.Coverage;
		It.Effects = L.Effects;
		It.ItemType = L.ItemType;
		It.Structure = L.Structure;
		It.MaxStructure = L.MaxStructure;
		It.Workmanship = L.Workmanship;
		It.Place = L.Place;
		It.Container = L.Place == EPlace::Pack ? L.Container : 0;
		It.WornSlot = L.Place == EPlace::Worn ? L.WornSlot : 0;
		It.Seen = Now;
		const bool bWanted = NeedsDetails(L);
		if (!At)
		{
			It.bWantsDetails = bWanted;
			++R.Added;
		}
		else
		{
			if (bLookChanged)
			{
				It.bWantsDetails = bWanted;
				It.bStale = bWanted && It.HasDetails();
				++R.Stale;
			}
			else if (bMoved)
			{
				++R.Moved;
			}
			// Saved before as not wanting details (an import, an older rule): wanted now.
			if (bWanted && !It.bWantsDetails)
			{
				It.bWantsDetails = true;
			}
		}
		Out.Add(MoveTemp(It));
	}
	R.Removed = Items.Num() - (Out.Num() - R.Added);
	// A new stack of an item already appraised (a stack split, or a stack picked up beside one): the same weenie and name, its
	// details taken over. Only items that stack.
	TMap<int32, int32> Stacks;
	for (const FLiveItem& L : Live)
	{
		Stacks.Add(L.Guid, L.MaxStack);
	}
	TMap<FString, int32> Appraised;
	for (int32 I = 0; I < Out.Num(); ++I)
	{
		if (Out[I].HasDetails() && !Out[I].bStale && Out[I].Wcid != 0)
		{
			Appraised.Add(FString::Printf(TEXT("%d|%s"), Out[I].Wcid, *Out[I].Name), I);
		}
	}
	for (FItem& It : Out)
	{
		if (Old.Contains(It.Guid) || !It.NeedsAppraisal() || Stacks.FindRef(It.Guid) <= 1 || It.Wcid == 0)
		{
			continue;
		}
		if (const int32* From = Appraised.Find(FString::Printf(TEXT("%d|%s"), It.Wcid, *It.Name)))
		{
			It.Details = Out[*From].Details;
			It.Appraised = Out[*From].Appraised;
			++R.Copied;
		}
	}
	Items = MoveTemp(Out);
	return R;
}

bool IsStorage(int32 ContainerClass, bool bVendor)
{
	return !bVendor && IsClass(ContainerClass, E::Container);
}

bool IsOwnHouseStorage(int32 ContainerClass, bool bVendor, int32 WeenieClassId, int32 HouseOwnerId, int32 PlayerGuid)
{
	return IsStorage(ContainerClass, bVendor) && WeenieClassId == HouseStorageClassId && PlayerGuid != 0 && HouseOwnerId == PlayerGuid;
}

FResult SaveStorage(FCharacter& Char, int32 Guid, const FString& Name, TConstArrayView<FLiveItem> Live, int64 Now, bool bOpening)
{
	FStorage* St = Char.FindStorage(Guid);
	if (!St)
	{
		St = &Char.Storages.AddDefaulted_GetRef();
		St->Guid = Guid;
	}
	St->Name = Name;
	TArray<FLiveItem> In(Live.GetData(), Live.Num());
	for (FLiveItem& L : In)
	{
		L.Place = EPlace::Storage;
		L.Container = 0;
		L.WornSlot = 0;
	}
	FResult R = Reconcile(St->Items, In, Now);
	if (bOpening)
	{
		St->Saved = Now;
		// The opening itself is saved (its time), whatever changed.
		R.Moved += R.Changed() ? 0 : 1;
	}
	return R;
}
}
}
