#include "Personal/UI/PersonalUISort.h"
#include "ACETypes.h"

namespace PersonalUISort
{
namespace
{
	struct FKeyCode
	{
		EKey Key;
		const TCHAR* Code;
	};

	TConstArrayView<FKeyCode> Codes()
	{
		static const FKeyCode All[] = {
			{EKey::Class, TEXT("OC")}, {EKey::EquipSlot, TEXT("ES")}, {EKey::Coverage, TEXT("CV")}, {EKey::Material, TEXT("MA")}, {EKey::Name, TEXT("NM")},
			{EKey::StackSize, TEXT("SC")}, {EKey::Burden, TEXT("BU")}, {EKey::Value, TEXT("VA")}, {EKey::Workmanship, TEXT("WO")}, {EKey::Uses, TEXT("US")},
			{EKey::Icon, TEXT("IC")}};
		return All;
	}

	template <typename T>
	int32 Order(T A, T B)
	{
		return A < B ? -1 : (B < A ? 1 : 0);
	}

	bool IsDigit(TCHAR C)
	{
		return C >= TEXT('0') && C <= TEXT('9');
	}
}

const TCHAR* Code(EKey Key)
{
	for (const FKeyCode& Each : Codes())
	{
		if (Each.Key == Key)
		{
			return Each.Code;
		}
	}
	return TEXT("");
}

TArray<FSortKey> Parse(const FString& Text, TArray<FString>* OutUnknown)
{
	TArray<FSortKey> Out;
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, TEXT(","), true);
	for (FString Part : Parts)
	{
		Part.TrimStartAndEndInline();
		FSortKey Key;
		if (Part.EndsWith(TEXT("-")))
		{
			Key.bDescending = true;
			Part.LeftChopInline(1);
			Part.TrimEndInline();
		}
		if (Part.IsEmpty())
		{
			continue;
		}
		const FKeyCode* Found = Codes().FindByPredicate([&Part](const FKeyCode& Each) { return Part.Equals(Each.Code, ESearchCase::IgnoreCase); });
		if (!Found)
		{
			if (OutUnknown)
			{
				OutUnknown->Add(Part);
			}
			// Logged once per code, however often the string is read.
			static TSet<FString> Logged;
			if (!Logged.Contains(Part.ToUpper()))
			{
				Logged.Add(Part.ToUpper());
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: sort: the key '%s' is not known and is skipped"), *Part);
			}
			continue;
		}
		Key.Key = Found->Key;
		Out.Add(Key);
	}
	return Out;
}

FString ToString(TConstArrayView<FSortKey> Keys)
{
	TArray<FString> Parts;
	for (const FSortKey& Key : Keys)
	{
		Parts.Add(FString(Code(Key.Key)) + (Key.bDescending ? TEXT("-") : TEXT("")));
	}
	return FString::Join(Parts, TEXT(","));
}

const TCHAR* TypeName(EType Type)
{
	switch (Type)
	{
	case EType::Weight: return TEXT("Weight");
	case EType::Value: return TEXT("Value");
	default: return TEXT("Item Type");
	}
}

const TCHAR* TypeString(EType Type)
{
	switch (Type)
	{
	case EType::Weight: return TEXT("BU-,NM");
	case EType::Value: return TEXT("VA-,NM");
	default: return TEXT("OC,ES,CV,MA,NM,SC-");
	}
}

TArray<FSortKey> TypeKeys(EType Type)
{
	return Parse(TypeString(Type));
}

FString TipText(EType Type)
{
	return FString(TEXT("Sort by: ")) + TypeName(Type);
}

bool ParseType(const FString& Word, EType& Out)
{
	const FString W = Word.ToLower().Replace(TEXT(" "), TEXT(""));
	if (W == TEXT("item") || W == TEXT("itemtype"))
	{
		Out = EType::ItemType;
		return true;
	}
	if (W == TEXT("weight"))
	{
		Out = EType::Weight;
		return true;
	}
	if (W == TEXT("value"))
	{
		Out = EType::Value;
		return true;
	}
	return false;
}

int32 CompareNames(const FString& A, const FString& B)
{
	int32 I = 0, J = 0;
	const int32 NA = A.Len(), NB = B.Len();
	while (I < NA && J < NB)
	{
		if (IsDigit(A[I]) && IsDigit(B[J]))
		{
			// Two numbers: by value. Leading zeros do not count; the longer run of digits is the larger number.
			while (I < NA && A[I] == TEXT('0'))
			{
				++I;
			}
			while (J < NB && B[J] == TEXT('0'))
			{
				++J;
			}
			int32 EndA = I, EndB = J;
			while (EndA < NA && IsDigit(A[EndA]))
			{
				++EndA;
			}
			while (EndB < NB && IsDigit(B[EndB]))
			{
				++EndB;
			}
			if (EndA - I != EndB - J)
			{
				return EndA - I < EndB - J ? -1 : 1;
			}
			for (; I < EndA; ++I, ++J)
			{
				if (A[I] != B[J])
				{
					return A[I] < B[J] ? -1 : 1;
				}
			}
			continue;
		}
		const TCHAR CA = FChar::ToLower(A[I]), CB = FChar::ToLower(B[J]);
		if (CA != CB)
		{
			return CA < CB ? -1 : 1;
		}
		++I;
		++J;
	}
	return Order(NA - I, NB - J);
}

int32 CompareKey(const FPersonalUISortItem& A, const FPersonalUISortItem& B, EKey Key)
{
	switch (Key)
	{
	case EKey::Class: return Order(PersonalObjectClass::Rank(A.Class), PersonalObjectClass::Rank(B.Class));
	case EKey::EquipSlot: return Order(A.EquipSlot, B.EquipSlot);
	case EKey::Coverage: return Order(uint32(A.Coverage), uint32(B.Coverage));
	case EKey::Material: return Order(A.Material, B.Material);
	case EKey::Name: return CompareNames(A.Name, B.Name);
	case EKey::StackSize: return Order(A.StackSize, B.StackSize);
	case EKey::Burden: return Order(A.Burden, B.Burden);
	case EKey::Value: return Order(A.Value, B.Value);
	case EKey::Workmanship: return Order(A.Workmanship, B.Workmanship);
	case EKey::Uses: return Order(A.Uses, B.Uses);
	case EKey::Icon: return Order(uint32(A.Icon), uint32(B.Icon));
	}
	return 0;
}

int32 Compare(const FPersonalUISortItem& A, const FPersonalUISortItem& B, TConstArrayView<FSortKey> Keys)
{
	for (const FSortKey& Key : Keys)
	{
		const int32 C = CompareKey(A, B, Key.Key);
		if (C != 0)
		{
			return Key.bDescending ? -C : C;
		}
	}
	return 0;
}

FString KeyText(const FPersonalUISortItem& Item, EKey Key)
{
	switch (Key)
	{
	case EKey::Class: return FString::FromInt(PersonalObjectClass::Rank(Item.Class));
	case EKey::EquipSlot: return FString::Printf(TEXT("0x%X"), uint32(Item.EquipSlot));
	case EKey::Coverage: return FString::Printf(TEXT("0x%X"), uint32(Item.Coverage));
	case EKey::Material: return FString::FromInt(Item.Material);
	case EKey::Name: return Item.Name;
	case EKey::StackSize: return FString::FromInt(Item.StackSize);
	case EKey::Burden: return FString::FromInt(Item.Burden);
	case EKey::Value: return FString::FromInt(Item.Value);
	case EKey::Workmanship: return FString::Printf(TEXT("%.2f"), Item.Workmanship);
	case EKey::Uses: return FString::FromInt(Item.Uses);
	case EKey::Icon: return FString::Printf(TEXT("0x%08X"), uint32(Item.Icon));
	}
	return FString();
}

FPersonalUISortItem MakeItem(const FACEWorldObject& Object)
{
	FPersonalUISortItem Item;
	Item.Guid = Object.Guid;
	Item.Class = PersonalObjectClass::Classify(Object);
	Item.EquipSlot = Object.ValidLocations;
	Item.Coverage = Object.ClothingPriority;
	Item.Material = Object.MaterialType;
	Item.Name = Object.Name;
	Item.StackSize = FMath::Max(1, Object.StackSize);
	Item.Burden = Object.Burden;
	Item.Value = Object.Value;
	Item.Workmanship = FMath::Max(0.f, Object.SalvageWorkmanship);
	Item.Uses = Object.Structure;
	Item.Icon = Object.IconId;
	return Item;
}

TArray<int32> SortedOrder(TConstArrayView<FPersonalUISortItem> Items, TConstArrayView<FSortKey> Keys)
{
	TArray<const FPersonalUISortItem*> Movable;
	for (const FPersonalUISortItem& Item : Items)
	{
		if (!Item.bFixed)
		{
			Movable.Add(&Item);
		}
	}
	Movable.StableSort([&Keys](const FPersonalUISortItem& A, const FPersonalUISortItem& B) { return Compare(A, B, Keys) < 0; });
	TArray<int32> Out;
	Out.Reserve(Items.Num());
	int32 Next = 0;
	for (const FPersonalUISortItem& Item : Items)
	{
		Out.Add(Item.bFixed ? Item.Guid : Movable[Next++]->Guid);
	}
	return Out;
}

int32 NumMovable(TConstArrayView<FPersonalUISortItem> Items)
{
	int32 N = 0;
	for (const FPersonalUISortItem& Item : Items)
	{
		N += Item.bFixed ? 0 : 1;
	}
	return N;
}

TArray<FMove> PlanMoves(TConstArrayView<int32> Current, TConstArrayView<int32> Target, const TSet<int32>& Fixed)
{
	TArray<FMove> Moves;
	const int32 N = Current.Num();
	if (N != Target.Num() || N < 2)
	{
		return Moves;
	}
	TMap<int32, int32> TargetAt;
	for (int32 I = 0; I < N; ++I)
	{
		TargetAt.Add(Target[I], I);
	}
	if (TargetAt.Num() != N)
	{
		return Moves;
	}
	// Each item's slot in the target, in the present order.
	TArray<int32> Want;
	Want.Reserve(N);
	for (int32 Guid : Current)
	{
		const int32* At = TargetAt.Find(Guid);
		if (!At)
		{
			return Moves;
		}
		Want.Add(*At);
	}
	// The heaviest rising run of Want stays where it is. A fixed item weighs more than every other item together, so every
	// fixed item is in the run (they keep their slots, so they rise among themselves).
	TArray<int64> Best;
	TArray<int32> Before;
	Best.SetNumZeroed(N);
	Before.Init(INDEX_NONE, N);
	int32 Last = INDEX_NONE;
	for (int32 I = 0; I < N; ++I)
	{
		const int64 Weight = Fixed.Contains(Current[I]) ? int64(N) + 1 : 1;
		Best[I] = Weight;
		for (int32 J = 0; J < I; ++J)
		{
			if (Want[J] < Want[I] && Best[J] + Weight > Best[I])
			{
				Best[I] = Best[J] + Weight;
				Before[I] = J;
			}
		}
		if (Last == INDEX_NONE || Best[I] > Best[Last])
		{
			Last = I;
		}
	}
	TSet<int32> Stays;
	for (int32 I = Last; I != INDEX_NONE; I = Before[I])
	{
		Stays.Add(Current[I]);
	}
	// Every other item, in the target's order: out, and in again just after the item before it in the target. That item is in
	// place by then (it stays, or it was moved in the step before), so the items done so far are in the target's order.
	TArray<int32> List(Current.GetData(), N);
	for (int32 I = 0; I < N; ++I)
	{
		const int32 Guid = Target[I];
		if (Stays.Contains(Guid) || Fixed.Contains(Guid))
		{
			continue;
		}
		const int32 From = List.IndexOfByKey(Guid);
		List.RemoveAt(From);
		const int32 Placement = I == 0 ? 0 : List.IndexOfByKey(Target[I - 1]) + 1;
		List.Insert(Guid, Placement);
		Stays.Add(Guid);
		if (Placement != From)
		{
			Moves.Add({Guid, Placement});
		}
	}
	return Moves;
}

TArray<int32> ApplyMoves(TConstArrayView<int32> Current, TConstArrayView<FMove> Moves)
{
	TArray<int32> List(Current.GetData(), Current.Num());
	for (const FMove& Move : Moves)
	{
		if (List.Remove(Move.Item) > 0)
		{
			List.Insert(Move.Item, FMath::Clamp(Move.Placement, 0, List.Num()));
		}
	}
	return List;
}
}
