#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACETypes.h"
#include "Personal/PersonalObjectClass.h"
#include "Personal/UI/PersonalUISort.h"

// Inventory sort (2026-12-05): the class header and the sort engine, on made-up items (no Slate, no client).
namespace PersonalUISortTests
{
	using namespace PersonalUISort;
	using E = EPersonalObjectClass;

	FACEWorldObject Object(uint32 ItemType, uint32 Flags = 0, int32 Spell = 0)
	{
		FACEWorldObject O;
		O.Guid = 1;
		O.ItemType = int32(ItemType);
		O.ObjectDescriptionFlags = int32(Flags);
		O.SpellDID = Spell;
		return O;
	}

	FPersonalUISortItem Item(int32 Guid, const TCHAR* Name, E Class = E::Misc)
	{
		FPersonalUISortItem I;
		I.Guid = Guid;
		I.Name = Name;
		I.Class = Class;
		return I;
	}

	FString Ids(TConstArrayView<int32> Guids)
	{
		TArray<FString> Out;
		for (int32 G : Guids)
		{
			Out.Add(FString::FromInt(G));
		}
		return FString::Join(Out, TEXT(" "));
	}

	TArray<int32> Guids(TConstArrayView<FPersonalUISortItem> Items)
	{
		TArray<int32> Out;
		for (const FPersonalUISortItem& I : Items)
		{
			Out.Add(I.Guid);
		}
		return Out;
	}
}

// Each class of the plan's table from made-up ItemType and flag values; the names; the book correction; class 43.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISortClassesTest, "ACE.Personal.UI.Sort.Classes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISortClassesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISortTests;
	struct FCase
	{
		E Class;
		const TCHAR* Name;
		uint32 ItemType;
		uint32 Flags;
		int32 Spell;
	};
	// The ItemType bit or the description flag that gives each class a pack can hold (ACEVTObjectClass.h, v166).
	const FCase Cases[] = {
		{E::MeleeWeapon, TEXT("MeleeWeapon"), 0x1, 0, 0},
		{E::Armor, TEXT("Armor"), 0x2, 0, 0},
		{E::Clothing, TEXT("Clothing"), 0x4, 0, 0},
		{E::Jewelry, TEXT("Jewelry"), 0x8, 0, 0},
		{E::Food, TEXT("Food"), 0x20, 0, 0},
		{E::Food, TEXT("Food"), 0x80, 0x8000, 0},
		{E::Money, TEXT("Money"), 0x40, 0, 0},
		{E::Misc, TEXT("Misc"), 0x80, 0, 0},
		{E::MissileWeapon, TEXT("MissileWeapon"), 0x100, 0, 0},
		{E::Container, TEXT("Container"), 0x200, 0, 0},
		{E::Container, TEXT("Container"), 0x80, 0x1, 0},
		{E::Bundle, TEXT("Bundle"), 0x400, 0, 0},
		{E::Gem, TEXT("Gem"), 0x800, 0, 0},
		{E::SpellComponent, TEXT("SpellComponent"), 0x1000, 0, 0},
		{E::Key, TEXT("Key"), 0x4000, 0, 0},
		{E::WandStaffOrb, TEXT("WandStaffOrb"), 0x8000, 0, 0},
		{E::TradeNote, TEXT("TradeNote"), 0x40000, 0, 0},
		{E::ManaStone, TEXT("ManaStone"), 0x80000, 0, 0},
		{E::Services, TEXT("Services"), 0x100000, 0, 0},
		{E::Plant, TEXT("Plant"), 0x200000, 0, 0},
		{E::BaseCooking, TEXT("BaseCooking"), 0x400000, 0, 0},
		{E::BaseAlchemy, TEXT("BaseAlchemy"), 0x800000, 0, 0},
		{E::BaseFletching, TEXT("BaseFletching"), 0x1000000, 0, 0},
		{E::CraftedCooking, TEXT("CraftedCooking"), 0x2000000, 0, 0},
		{E::CraftedAlchemy, TEXT("CraftedAlchemy"), 0x4000000, 0, 0},
		{E::CraftedFletching, TEXT("CraftedFletching"), 0x8000000, 0, 0},
		{E::Ust, TEXT("Ust"), 0x20000000, 0, 0},
		{E::Salvage, TEXT("Salvage"), 0x40000000, 0, 0},
		{E::HealingKit, TEXT("HealingKit"), 0x80, 0x10000, 0},
		{E::Lockpick, TEXT("Lockpick"), 0x80, 0x20000, 0},
		{E::Foci, TEXT("Foci"), 0x80, 0x800000, 0},
		{E::Scroll, TEXT("Scroll"), 0x2000, 0, 1234},
		{E::Journal, TEXT("Journal"), 0x2000, 0x100 | 0x2, 0},
		{E::Sign, TEXT("Sign"), 0x2000, 0x100 | 0x4, 0},
		// The correction: the client's Classify gives 0 for a plain book.
		{E::Book, TEXT("Book"), 0x2000, 0x100, 0},
		{E::Book, TEXT("Book"), 0x2000, 0x100 | 0x10, 0},
		{E::Unknown, TEXT("Unknown"), 0, 0, 0},
		{E::Unknown, TEXT("Unknown"), 0x2000, 0, 0},
	};
	for (const FCase& C : Cases)
	{
		const FACEWorldObject O = Object(C.ItemType, C.Flags, C.Spell);
		const E Got = PersonalObjectClass::Classify(O);
		TestEqual(FString::Printf(TEXT("ItemType 0x%X flags 0x%X spell %d: %s"), C.ItemType, C.Flags, C.Spell, C.Name), int32(Got), int32(C.Class));
		TestEqual(FString::Printf(TEXT("the name of %d"), int32(C.Class)), FString(PersonalObjectClass::Name(Got)), FString(C.Name));
	}
	TestEqual(TEXT("the client's Classify gives 0 for a plain book (the reason for the correction)"), ACEVTObjectClass::Classify(Object(0x2000, 0x100)), 0);
	TestEqual(TEXT("a scroll with the Book flag is a scroll"), int32(PersonalObjectClass::Classify(Object(0x2000, 0x100, 5))), int32(E::Scroll));
	// The numbers are Decal's.
	TestEqual(TEXT("Scroll is 42"), int32(E::Scroll), 42);
	TestEqual(TEXT("Salvage is 39"), int32(E::Salvage), 39);
	TestEqual(TEXT("WandStaffOrb is 31"), int32(E::WandStaffOrb), 31);
	TestEqual(TEXT("HealingKit is 29"), int32(E::HealingKit), 29);
	TestEqual(TEXT("a number out of range is Unknown"), int32(PersonalObjectClass::FromNumber(99)), 0);
	// Class 43: an attackable creature with the second header; a creature is no pack item.
	TestEqual(TEXT("43: an attackable creature with the second header"), int32(PersonalObjectClass::Classify(Object(0x10, 0x10 | 0x4000000))), 43);
	TestEqual(TEXT("an attackable creature without it is a Monster"), int32(PersonalObjectClass::Classify(Object(0x10, 0x10))), int32(E::Monster));
	TestEqual(TEXT("an item with the second header is not 43"), int32(PersonalObjectClass::Classify(Object(0x800, 0x10 | 0x4000000))), int32(E::Gem));
	return true;
}

// The rank table against the plan's order; classes not in it last, by number.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISortRanksTest, "ACE.Personal.UI.Sort.Ranks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISortRanksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISortTests;
	// Inventory_Sort_Plan.md, "Class order": rank 1 to 35, by Decal number.
	const int32 Plan[] = {1, 9, 31, 2, 3, 4, 11, 16, 29, 6, 12, 42, 13, 30, 7, 15, 39, 40, 18, 19, 20, 21, 22, 23, 17, 32, 33, 34, 35, 38, 10, 41, 36, 8, 0};
	TestEqual(TEXT("35 classes have a rank"), PersonalObjectClass::Order().Num(), 35);
	for (int32 I = 0; I < UE_ARRAY_COUNT(Plan); ++I)
	{
		TestEqual(FString::Printf(TEXT("rank %d is class %d"), I + 1, Plan[I]), PersonalObjectClass::Rank(PersonalObjectClass::FromNumber(Plan[I])), I + 1);
	}
	// The classes no pack item has come last, by number.
	const int32 Rest[] = {5, 14, 24, 25, 26, 27, 28, 37, 43};
	int32 Before = 35;
	for (int32 Number : Rest)
	{
		const int32 Rank = PersonalObjectClass::Rank(PersonalObjectClass::FromNumber(Number));
		TestTrue(FString::Printf(TEXT("class %d comes after the ranked ones and the unranked ones before it"), Number), Rank > Before);
		Before = Rank;
	}
	TSet<int32> Seen;
	for (int32 N = 0; N < PersonalObjectClass::Num; ++N)
	{
		Seen.Add(PersonalObjectClass::Rank(PersonalObjectClass::FromNumber(N)));
	}
	TestEqual(TEXT("no two classes share a rank"), Seen.Num(), PersonalObjectClass::Num);
	return true;
}

// Each key ascending and descending; the sort string parser with a bad code; names with numbers.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISortKeysTest, "ACE.Personal.UI.Sort.Keys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISortKeysTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISortTests;
	// Two items that differ in every key, Low before High ascending.
	FPersonalUISortItem Low = Item(1, TEXT("Arrow 2"), E::MeleeWeapon), High = Item(2, TEXT("arrow 10"), E::Misc);
	Low.EquipSlot = 0x1; High.EquipSlot = 0x100000;
	Low.Coverage = 0x2; High.Coverage = 0x400;
	Low.Material = 3; High.Material = 60;
	Low.StackSize = 1; High.StackSize = 100;
	Low.Burden = 5; High.Burden = 500;
	Low.Value = 10; High.Value = 9000;
	Low.Workmanship = 1.5f; High.Workmanship = 9.25f;
	Low.Uses = 2; High.Uses = 50;
	Low.Icon = 0x06001000; High.Icon = 0x06002000;
	const TCHAR* AllCodes[] = {TEXT("OC"), TEXT("ES"), TEXT("CV"), TEXT("MA"), TEXT("NM"), TEXT("SC"), TEXT("BU"), TEXT("VA"), TEXT("WO"), TEXT("US"), TEXT("IC")};
	TestEqual(TEXT("eleven keys"), int32(UE_ARRAY_COUNT(AllCodes)), NumKeys);
	for (int32 K = 0; K < NumKeys; ++K)
	{
		const FString CodeText = AllCodes[K];
		TestEqual(CodeText + TEXT(": the key's code"), FString(Code(EKey(K))), CodeText);
		const TArray<FSortKey> Up = Parse(CodeText), Down = Parse(CodeText + TEXT("-"));
		if (!TestTrue(CodeText + TEXT(": parsed"), Up.Num() == 1 && Down.Num() == 1 && Up[0].Key == EKey(K) && !Up[0].bDescending && Down[0].Key == EKey(K) && Down[0].bDescending))
		{
			continue;
		}
		TestTrue(CodeText + TEXT(" ascending"), Compare(Low, High, Up) < 0 && Compare(High, Low, Up) > 0 && Compare(Low, Low, Up) == 0);
		TestTrue(CodeText + TEXT(" descending"), Compare(Low, High, Down) > 0 && Compare(High, Low, Down) < 0 && Compare(High, High, Down) == 0);
		const TArray<FPersonalUISortItem> Two = {High, Low};
		TestEqual(CodeText + TEXT(": sorted ascending"), Ids(SortedOrder(Two, Up)), FString(TEXT("1 2")));
		TestEqual(CodeText + TEXT("-: sorted descending"), Ids(SortedOrder({Low, High}, Down)), FString(TEXT("2 1")));
	}
	// The sort string.
	TArray<FString> Unknown;
	const TArray<FSortKey> Default = Parse(TEXT("OC,ES,CV,MA,NM,SC-"), &Unknown);
	TestTrue(TEXT("mudsort's string with stack size: six keys, the last descending"), Default.Num() == 6 && Unknown.Num() == 0 && Default[0].Key == EKey::Class && Default[4].Key == EKey::Name
		&& Default[5].Key == EKey::StackSize && Default[5].bDescending && !Default[0].bDescending);
	TestEqual(TEXT("back to a string"), ToString(Default), FString(TEXT("OC,ES,CV,MA,NM,SC-")));
	const TArray<FSortKey> Bad = Parse(TEXT(" oc , ZZ, nm- ,, AL-"), &Unknown);
	TestTrue(TEXT("a bad code is skipped, the others kept; case and spaces do not count"), Bad.Num() == 2 && Bad[0].Key == EKey::Class && Bad[1].Key == EKey::Name && Bad[1].bDescending);
	TestTrue(TEXT("the unknown codes are named"), Unknown.Num() == 2 && Unknown[0] == TEXT("ZZ") && Unknown[1] == TEXT("AL"));
	TestEqual(TEXT("an empty string has no key"), Parse(TEXT("")).Num(), 0);
	// Names: without case, numbers by their value.
	TestTrue(TEXT("Arrow 2 before Arrow 10"), CompareNames(TEXT("Arrow 2"), TEXT("Arrow 10")) < 0);
	TestTrue(TEXT("Arrow 10 after Arrow 9"), CompareNames(TEXT("Arrow 10"), TEXT("Arrow 9")) > 0);
	TestEqual(TEXT("case does not count"), CompareNames(TEXT("mana stone"), TEXT("Mana Stone")), 0);
	TestTrue(TEXT("letters in order"), CompareNames(TEXT("Apple"), TEXT("banana")) < 0 && CompareNames(TEXT("Zebra"), TEXT("apple")) > 0);
	TestTrue(TEXT("a shorter name first"), CompareNames(TEXT("Arrow"), TEXT("Arrowhead")) < 0);
	TestTrue(TEXT("numbers inside a name"), CompareNames(TEXT("Level 7 Scroll"), TEXT("Level 12 Scroll")) < 0);
	TestEqual(TEXT("leading zeros do not count"), CompareNames(TEXT("Key 007"), TEXT("Key 7")), 0);
	TestTrue(TEXT("a number before a letter"), CompareNames(TEXT("Item 2"), TEXT("Item B")) < 0);
	// The types.
	TestEqual(TEXT("Item Type"), FString(TypeString(EType::ItemType)), FString(TEXT("OC,ES,CV,MA,NM,SC-")));
	TestEqual(TEXT("Weight"), FString(TypeString(EType::Weight)), FString(TEXT("BU-,NM")));
	TestEqual(TEXT("Value"), FString(TypeString(EType::Value)), FString(TEXT("VA-,NM")));
	TestEqual(TEXT("the tooltip, Item Type"), TipText(EType::ItemType), FString(TEXT("Sort by: Item Type")));
	TestEqual(TEXT("the tooltip, Weight"), TipText(EType::Weight), FString(TEXT("Sort by: Weight")));
	TestEqual(TEXT("the tooltip, Value"), TipText(EType::Value), FString(TEXT("Sort by: Value")));
	EType T = EType::ItemType;
	TestTrue(TEXT("the console's words"), ParseType(TEXT("weight"), T) && T == EType::Weight && ParseType(TEXT("VALUE"), T) && T == EType::Value && ParseType(TEXT("item"), T) && T == EType::ItemType
		&& ParseType(TEXT("Item Type"), T) && !ParseType(TEXT("size"), T));
	return true;
}

// The three built-in lists on a mixed pack; stability; protected items keeping their slots.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISortListsTest, "ACE.Personal.UI.Sort.Lists",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISortListsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISortTests;
	auto Make = [](int32 Guid, const TCHAR* Name, E Class, int32 Stack, int32 Burden, int32 Value, int64 Slot = 0, int32 Coverage = 0, int32 Material = 0)
	{
		FPersonalUISortItem I = Item(Guid, Name, Class);
		I.StackSize = Stack;
		I.Burden = Burden;
		I.Value = Value;
		I.EquipSlot = Slot;
		I.Coverage = Coverage;
		I.Material = Material;
		return I;
	};
	// A mixed pack, in no order.
	const TArray<FPersonalUISortItem> Pack = {
		Make(1, TEXT("Pyreal"), E::Money, 250, 1, 250),
		Make(2, TEXT("Mana Stone"), E::ManaStone, 1, 50, 500),
		Make(3, TEXT("Arrow"), E::MissileWeapon, 40, 80, 40, ACEEquipMask::MissileAmmo),
		Make(4, TEXT("Longbow"), E::MissileWeapon, 1, 300, 900, ACEEquipMask::MissileWeapon),
		Make(5, TEXT("Arrow"), E::MissileWeapon, 100, 200, 100, ACEEquipMask::MissileAmmo),
		Make(6, TEXT("Leather Gauntlets"), E::Armor, 1, 250, 400, ACEEquipMask::HandWear, 0x8000, 51),
		Make(7, TEXT("Practice Wand"), E::WandStaffOrb, 1, 100, 5, ACEEquipMask::Held),
		Make(8, TEXT("Lead Scarab"), E::SpellComponent, 12, 60, 120),
		Make(9, TEXT("Iron Scarab"), E::SpellComponent, 3, 15, 60),
		Make(10, TEXT("Peerless Healing Kit"), E::HealingKit, 1, 40, 1500),
		Make(11, TEXT("Leather Helm"), E::Armor, 1, 220, 350, ACEEquipMask::HeadWear, 0x4000, 51),
		Make(12, TEXT("Unknown Thing"), E::Unknown, 1, 5, 1),
	};
	// Item Type: class rank (missile weapons, casters, armor, mana stones, healing kits, components, money, unknown), then equip
	// slot (the bow's 0x400000 before the arrows' 0x800000; the helm's 0x1 before the gauntlets' 0x20), then name, then the larger stack.
	TestEqual(TEXT("Item Type"), Ids(SortedOrder(Pack, TypeKeys(EType::ItemType))), FString(TEXT("4 5 3 7 11 6 2 10 9 8 1 12")));
	// Weight: the heaviest stack first, then name.
	TestEqual(TEXT("Weight"), Ids(SortedOrder(Pack, TypeKeys(EType::Weight))), FString(TEXT("4 6 11 5 7 3 8 2 10 9 12 1")));
	// Value: the highest first, then name.
	TestEqual(TEXT("Value"), Ids(SortedOrder(Pack, TypeKeys(EType::Value))), FString(TEXT("10 4 2 6 11 1 8 5 9 3 7 12")));
	// A second sort changes nothing.
	for (int32 T = 0; T < NumTypes; ++T)
	{
		const TArray<FSortKey> Keys = TypeKeys(EType(T));
		TArray<FPersonalUISortItem> Sorted;
		for (int32 Guid : SortedOrder(Pack, Keys))
		{
			Sorted.Add(*Pack.FindByPredicate([Guid](const FPersonalUISortItem& I) { return I.Guid == Guid; }));
		}
		TestEqual(FString::Printf(TEXT("%s: sorting a sorted pack keeps it"), TypeName(EType(T))), Ids(SortedOrder(Sorted, Keys)), Ids(Guids(Sorted)));
		TestEqual(FString::Printf(TEXT("%s: a sorted pack plans no move"), TypeName(EType(T))), PlanMoves(Guids(Sorted), SortedOrder(Sorted, Keys), {}).Num(), 0);
	}
	// Stable: equal on every key, the order they had.
	const TArray<FPersonalUISortItem> Same = {Make(21, TEXT("Gem"), E::Gem, 1, 5, 5), Make(22, TEXT("Apple"), E::Food, 1, 5, 5), Make(23, TEXT("gem"), E::Gem, 1, 5, 5), Make(24, TEXT("Gem"), E::Gem, 1, 5, 5)};
	TestEqual(TEXT("stable: the three equal gems keep their order"), Ids(SortedOrder(Same, TypeKeys(EType::ItemType))), FString(TEXT("21 23 24 22")));
	TestEqual(TEXT("stable by Weight: all equal but the name"), Ids(SortedOrder(Same, TypeKeys(EType::Weight))), FString(TEXT("22 21 23 24")));
	TestEqual(TEXT("no keys: the order they had"), Ids(SortedOrder(Same, {})), FString(TEXT("21 22 23 24")));
	// Protected: slots 1 and 4 keep their items; the others are sorted into the remaining slots.
	TArray<FPersonalUISortItem> Mixed = {Make(31, TEXT("E"), E::Misc, 1, 0, 0), Make(32, TEXT("Z"), E::Misc, 1, 0, 0), Make(33, TEXT("C"), E::Misc, 1, 0, 0), Make(34, TEXT("A"), E::Misc, 1, 0, 0),
		Make(35, TEXT("Y"), E::Misc, 1, 0, 0), Make(36, TEXT("B"), E::Misc, 1, 0, 0)};
	Mixed[1].bFixed = true;
	Mixed[4].bFixed = true;
	const TArray<int32> Target = SortedOrder(Mixed, Parse(TEXT("NM")));
	TestEqual(TEXT("protected items keep their slots"), Ids(Target), FString(TEXT("34 32 36 33 35 31")));
	TestEqual(TEXT("four may move"), NumMovable(Mixed), 4);
	const TArray<FMove> Moves = PlanMoves(Guids(Mixed), Target, {32, 35});
	TestEqual(TEXT("the moves reach the target"), Ids(ApplyMoves(Guids(Mixed), Moves)), Ids(Target));
	TestFalse(TEXT("no protected item is moved"), Moves.ContainsByPredicate([](const FMove& M) { return M.Item == 32 || M.Item == 35; }));
	return true;
}

// The planner's move count on known cases, and that every plan reaches its target as the server applies it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISortPlannerTest, "ACE.Personal.UI.Sort.Planner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISortPlannerTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISortTests;
	struct FCase
	{
		const TCHAR* Name;
		TArray<int32> Current;
		TArray<int32> Target;
		TSet<int32> Fixed;
		int32 Moves;
	};
	const FCase Cases[] = {
		{TEXT("sorted"), {1, 2, 3, 4, 5}, {1, 2, 3, 4, 5}, {}, 0},
		{TEXT("reversed"), {5, 4, 3, 2, 1}, {1, 2, 3, 4, 5}, {}, 4},
		{TEXT("one item out of place, from the end to the front"), {5, 1, 2, 3, 4}, {1, 2, 3, 4, 5}, {}, 1},
		{TEXT("one item out of place, from the front to the end"), {2, 3, 4, 5, 1}, {1, 2, 3, 4, 5}, {}, 1},
		{TEXT("one item out of place, in the middle"), {1, 4, 2, 3, 5}, {1, 2, 3, 4, 5}, {}, 1},
		{TEXT("two swapped"), {1, 3, 2, 4}, {1, 2, 3, 4}, {}, 1},
		{TEXT("two halves swapped"), {4, 5, 6, 1, 2, 3}, {1, 2, 3, 4, 5, 6}, {}, 3},
		{TEXT("one item"), {1}, {1}, {}, 0},
		{TEXT("none"), {}, {}, {}, 0},
		{TEXT("a protected item in the middle"), {3, 9, 1}, {1, 9, 3}, {9}, 2},
		{TEXT("a protected item that the shortest plan would move"), {2, 3, 1}, {2, 1, 3}, {2}, 1},
		{TEXT("protected at both ends"), {8, 3, 2, 1, 9}, {8, 1, 2, 3, 9}, {8, 9}, 2},
		{TEXT("the target is not the same items"), {1, 2, 3}, {1, 2, 4}, {}, 0},
	};
	for (const FCase& C : Cases)
	{
		const TArray<FMove> Moves = PlanMoves(C.Current, C.Target, C.Fixed);
		TestEqual(FString::Printf(TEXT("%s: moves"), C.Name), Moves.Num(), C.Moves);
		if (C.Moves > 0)
		{
			TestEqual(FString::Printf(TEXT("%s: the server's order after them"), C.Name), Ids(ApplyMoves(C.Current, Moves)), Ids(C.Target));
		}
		for (const FMove& M : Moves)
		{
			TestFalse(FString::Printf(TEXT("%s: a protected item is not moved"), C.Name), C.Fixed.Contains(M.Item));
		}
	}
	// A move is out, then in at the slot (the slot in the list without the item).
	const TArray<FMove> ToEnd = PlanMoves({5, 1, 2}, {1, 2, 5}, {});
	TestTrue(TEXT("item 5 from the front to the end: slot 2 of the list without it"), ToEnd.Num() == 1 && ToEnd[0] == FMove{5, 2});
	const TArray<FMove> One = PlanMoves({1, 2, 3, 4}, {2, 3, 1, 4}, {});
	TestTrue(TEXT("item 1 to after item 3: slot 2 of the list without it"), One.Num() == 1 && One[0] == FMove{1, 2});
	// Many shuffles: every plan reaches its target with the fewest moves (the items less the longest rising run).
	FRandomStream Random(20261205);
	for (int32 Round = 0; Round < 200; ++Round)
	{
		const int32 N = Random.RandRange(2, 40);
		TArray<int32> Target, Current;
		for (int32 I = 0; I < N; ++I)
		{
			Target.Add(100 + I);
		}
		Current = Target;
		for (int32 I = N - 1; I > 0; --I)
		{
			Current.Swap(I, Random.RandRange(0, I));
		}
		// The longest rising run, the plain way.
		TArray<int32> Run;
		Run.Init(1, N);
		int32 Longest = 1;
		for (int32 I = 0; I < N; ++I)
		{
			for (int32 J = 0; J < I; ++J)
			{
				if (Current[J] < Current[I])
				{
					Run[I] = FMath::Max(Run[I], Run[J] + 1);
				}
			}
			Longest = FMath::Max(Longest, Run[I]);
		}
		const TArray<FMove> Moves = PlanMoves(Current, Target, {});
		if (!TestEqual(FString::Printf(TEXT("shuffle %d: the fewest moves"), Round), Moves.Num(), N - Longest)
			|| !TestEqual(FString::Printf(TEXT("shuffle %d: the target is reached"), Round), Ids(ApplyMoves(Current, Moves)), Ids(Target)))
		{
			break;
		}
		// With items that keep their slots: reached, and none of them moved.
		TSet<int32> Fixed;
		TArray<int32> Kept = Current;
		for (int32 I = 0; I < N; I += 3)
		{
			Fixed.Add(Current[I]);
		}
		TArray<int32> Free;
		for (int32 Guid : Current)
		{
			if (!Fixed.Contains(Guid))
			{
				Free.Add(Guid);
			}
		}
		Free.Sort();
		int32 Next = 0;
		for (int32 I = 0; I < N; ++I)
		{
			if (!Fixed.Contains(Current[I]))
			{
				Kept[I] = Free[Next++];
			}
		}
		const TArray<FMove> Held = PlanMoves(Current, Kept, Fixed);
		if (!TestEqual(FString::Printf(TEXT("shuffle %d with protected items: the target is reached"), Round), Ids(ApplyMoves(Current, Held)), Ids(Kept))
			|| !TestFalse(FString::Printf(TEXT("shuffle %d: no protected item is moved"), Round), Held.ContainsByPredicate([&Fixed](const FMove& M) { return Fixed.Contains(M.Item); })))
		{
			break;
		}
	}
	return true;
}
#endif
