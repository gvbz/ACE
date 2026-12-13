#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

/** New interface, automation build 2: the automatic features' rules on a made-up inventory. */
namespace PersonalUIAutoTests
{
	using namespace PersonalUIAuto;

	inline constexpr int32 Player = 0x50000001;
	inline constexpr int32 SidePack = 0x80000100;
	inline constexpr int32 SidePack2 = 0x80000200;

	FPersonalUIBackpackItem Item(int32 Guid, int32 Wcid, int32 Count = 1, int32 MaxStack = 1)
	{
		FPersonalUIBackpackItem I;
		I.Guid = Guid;
		I.WeenieClass = Wcid;
		I.Count = Count;
		I.MaxStack = MaxStack;
		return I;
	}

	/** The main pack and two side packs, nothing worn. */
	FPersonalUIBackpackSnapshot Inventory(TArray<FPersonalUIBackpackItem> Main, TArray<FPersonalUIBackpackItem> Side = {}, TArray<FPersonalUIBackpackItem> Side2 = {})
	{
		FPersonalUIBackpackSnapshot S;
		S.bValid = true;
		S.Server = TEXT("test");
		S.Character = TEXT("auto");
		S.PlayerGuid = Player;
		S.Worn.SetNum(PersonalUIBackpack::Places().Num());
		FPersonalUIBackpackPack& M = S.Packs.AddDefaulted_GetRef();
		M.Guid = Player;
		M.bMain = true;
		M.Slots = 102;
		M.Items = MoveTemp(Main);
		FPersonalUIBackpackPack& A = S.Packs.AddDefaulted_GetRef();
		A.Guid = SidePack;
		A.Slots = 24;
		A.Items = MoveTemp(Side);
		FPersonalUIBackpackPack& B = S.Packs.AddDefaulted_GetRef();
		B.Guid = SidePack2;
		B.Slots = 24;
		B.Items = MoveTemp(Side2);
		return S;
	}

	PersonalUIBackpack::FOpenPacks Open()
	{
		PersonalUIBackpack::FOpenPacks O;
		O.SetCharacter(PersonalUIBackpack::FOpenPacks::Key(TEXT("test"), TEXT("auto")));
		return O;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoIdleTest, "ACE.Personal.UI.Auto.Idle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoIdleTest::RunTest(const FString&)
{
	using namespace PersonalUIAutoTests;
	// Each case of the rule by itself, and none.
	struct FCase
	{
		const TCHAR* Name;
		void (*Set)(FBusy&);
		EWait Want;
	};
	const FCase Cases[] = {
		{TEXT("nothing"), [](FBusy&) {}, EWait::None},
		{TEXT("not in the world"), [](FBusy& B) { B.bInWorld = false; }, EWait::NotInWorld},
		{TEXT("a drag"), [](FBusy& B) { B.bDragging = true; }, EWait::Drag},
		{TEXT("a pending use"), [](FBusy& B) { B.bUsePending = true; }, EWait::UsePending},
		{TEXT("a series"), [](FBusy& B) { B.bSeries = true; }, EWait::Series},
		{TEXT("the vendor window"), [](FBusy& B) { B.bVendorOpen = true; }, EWait::Vendor},
		{TEXT("the trade window"), [](FBusy& B) { B.bTradeOpen = true; }, EWait::Trade},
		{TEXT("the salvage window"), [](FBusy& B) { B.bSalvageOpen = true; }, EWait::Salvage},
		{TEXT("the split box"), [](FBusy& B) { B.bSplitOpen = true; }, EWait::Split},
	};
	for (const FCase& C : Cases)
	{
		FBusy B;
		C.Set(B);
		TestEqual(FString::Printf(TEXT("Waits for: %s"), C.Name), int32(WaitFor(B)), int32(C.Want));
		FPacer P;
		TestEqual(FString::Printf(TEXT("The pacer waits for: %s"), C.Name), int32(P.Ask(B, 100.0)), int32(C.Want));
		TestTrue(FString::Printf(TEXT("A name for: %s"), C.Name), FCString::Strlen(WaitName(C.Want)) > 0);
	}

	// One action, then the answer and half a second.
	{
		FPacer P;
		const FBusy Free;
		TestEqual(TEXT("Free at first"), int32(P.Ask(Free, 10.0)), int32(EWait::None));
		P.Sent({1, 2}, 10.0);
		TestEqual(TEXT("No second action before the answer"), int32(P.Ask(Free, 10.6)), int32(EWait::Answer));
		P.Answered(EAnswer::Pending, 10.1);
		TestTrue(TEXT("A pending answer keeps the wait"), P.IsAwaiting());
		P.Answered(EAnswer::Done, 10.2);
		TestEqual(TEXT("Answered at 0.2 s: still the pause"), int32(P.Ask(Free, 10.2)), int32(EWait::Pause));
		TestEqual(TEXT("Still the pause at 0.49 s"), int32(P.Ask(Free, 10.49)), int32(EWait::Pause));
		TestEqual(TEXT("Free at 0.5 s"), int32(P.Ask(Free, 10.5)), int32(EWait::None));
		TestFalse(TEXT("A done action refuses nothing"), P.IsRefused(1, 10.5));
		// A late answer: the next look is at the answer.
		P.Sent({3}, 20.0);
		P.Answered(EAnswer::Done, 21.5);
		TestEqual(TEXT("Free at once after an answer later than half a second"), int32(P.Ask(Free, 21.5)), int32(EWait::None));
	}

	// A refusal: 30 seconds for its items, not for others.
	{
		FPacer P;
		P.Sent({7, 8}, 50.0);
		P.Answered(EAnswer::Refused, 50.3);
		TestTrue(TEXT("Refused item 7 is left alone"), P.IsRefused(7, 60.0));
		TestTrue(TEXT("Refused item 8 is left alone"), P.IsRefused(8, 80.2));
		TestFalse(TEXT("After 30 seconds it may be tried again"), P.IsRefused(7, 80.3));
		TestFalse(TEXT("Another item is not refused"), P.IsRefused(9, 60.0));
		// No answer in time.
		P.Sent({9}, 100.0);
		TestFalse(TEXT("Not timed out at 3.9 s"), P.HasTimedOut(103.9));
		TestTrue(TEXT("Timed out at 4 s"), P.HasTimedOut(104.0));
	}

	// Protected and worn items are never touched.
	{
		FPersonalUIBackpackSnapshot S = Inventory({Item(1, 100, 5, 100), Item(2, 100, 5, 100)}, {Item(3, 100, 5, 100)}, {Item(4, 100, 5, 100)});
		S.Worn[0] = Item(5, 200);
		PersonalUIBackpack::FOpenPacks O = Open();
		O.SetItemProtected(2, true);
		O.SetPackProtected(SidePack2, true);
		FPacer P;
		TestTrue(TEXT("A plain pack item may be touched"), P.MayTouch(S, O, 1, 0.0));
		TestFalse(TEXT("A protected item is not touched"), P.MayTouch(S, O, 2, 0.0));
		TestTrue(TEXT("An item in a plain side pack may be touched"), P.MayTouch(S, O, 3, 0.0));
		TestFalse(TEXT("An item in a protected pack is not touched"), P.MayTouch(S, O, 4, 0.0));
		TestFalse(TEXT("A worn item is not touched"), P.MayTouch(S, O, 5, 0.0));
		TestFalse(TEXT("An item that is not there is not touched"), P.MayTouch(S, O, 99, 0.0));
		P.Sent({1}, 0.0);
		P.Answered(EAnswer::Refused, 0.1);
		TestFalse(TEXT("A refused item is not touched"), P.MayTouch(S, O, 1, 10.0));
		TestTrue(TEXT("It may be touched again after 30 seconds"), P.MayTouch(S, O, 1, 30.2));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoStacksTest, "ACE.Personal.UI.Auto.Stacks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoStacksTest::RunTest(const FString&)
{
	using namespace PersonalUIAutoTests;
	const auto All = [](int32) { return true; };
	// The taking stack: a side pack before the main pack, an earlier side pack before a later one, an earlier slot before a later one.
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Item(1, 300, 1), Item(2, 100, 50, 200)}, {Item(3, 100, 150, 200)});
		TestTrue(TEXT("The side pack's stack takes the main pack's"), PlanJoin(S, All) == FJoin{2, 3});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Item(2, 100, 50, 200)}, {}, {Item(4, 100, 150, 200)});
		TestTrue(TEXT("The second side pack's stack takes the main pack's"), PlanJoin(S, All) == FJoin{2, 4});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Item(1, 300, 1), Item(2, 100, 40, 100)}, {Item(3, 100, 30, 100)}, {Item(4, 100, 20, 100)});
		TestTrue(TEXT("Of three, the first side pack's stack takes, and the second side pack's goes first"), PlanJoin(S, All) == FJoin{4, 3});
	}
	// More than two: the taking stack takes one at a time until it is full; the next is then chosen among what is left.
	{
		FPersonalUIBackpackSnapshot S = Inventory({Item(1, 100, 40, 100), Item(2, 100, 30, 100)}, {Item(3, 100, 90, 100)});
		TestTrue(TEXT("The side pack's stack takes the main pack's first"), PlanJoin(S, All) == FJoin{1, 3});
		// As the server leaves it: the taking stack full, what did not fit where it was.
		S = Inventory({Item(1, 100, 30, 100), Item(2, 100, 30, 100)}, {Item(3, 100, 100, 100)});
		TestTrue(TEXT("It is full: the rest stays, and the earlier slot of the main pack takes the later"), PlanJoin(S, All) == FJoin{2, 1});
		S = Inventory({Item(1, 100, 30, 100)}, {Item(3, 100, 100, 100)}, {Item(4, 100, 20, 100), Item(5, 100, 10, 100)});
		TestTrue(TEXT("A full stack in the first side pack: the second side pack's first slot takes its later slot"), PlanJoin(S, All) == FJoin{5, 4});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({}, {Item(3, 100, 30, 100)}, {Item(4, 100, 20, 100), Item(5, 100, 10, 100)});
		TestTrue(TEXT("The first side pack's stack takes the second side pack's first"), PlanJoin(S, All) == FJoin{4, 3});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Item(1, 100, 40, 100), Item(2, 100, 30, 100)});
		TestTrue(TEXT("In one pack the earlier slot takes the later"), PlanJoin(S, All) == FJoin{2, 1});
	}
	// Full stacks are left, and so is a lone partial stack.
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Item(1, 100, 100, 100), Item(2, 100, 30, 100)}, {Item(3, 100, 100, 100)});
		TestFalse(TEXT("A full stack and one partial stack: nothing"), PlanJoin(S, All).IsValid());
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Item(1, 100, 100, 100), Item(2, 100, 30, 100)}, {Item(3, 100, 100, 100), Item(4, 100, 5, 100)});
		TestTrue(TEXT("Full stacks between two partial ones are passed over"), PlanJoin(S, All) == FJoin{2, 4});
	}
	// Other items, single items and items with no class do not join.
	{
		FPersonalUIBackpackSnapshot S = Inventory({Item(1, 100, 30, 100), Item(2, 101, 30, 100), Item(3, 200), Item(4, 200), Item(5, 0, 3, 100), Item(6, 0, 4, 100)});
		TestFalse(TEXT("Different items, items that do not stack and items of no class: nothing"), PlanJoin(S, All).IsValid());
		// Salvage is not a stack.
		S = Inventory({Item(1, 500, 30, 100), Item(2, 500, 30, 100)});
		for (FPersonalUIBackpackItem& I : S.Packs[0].Items)
		{
			I.ItemType = 0x40000000;
			I.MaterialType = 7;
		}
		TestFalse(TEXT("Salvage bags are not joined as stacks"), PlanJoin(S, All).IsValid());
	}
	// Protected and offered ones are left: the next ones join.
	{
		FPersonalUIBackpackSnapshot S = Inventory({Item(1, 100, 40, 100), Item(2, 100, 30, 100)}, {Item(3, 100, 20, 100)}, {Item(4, 100, 10, 100)});
		PersonalUIBackpack::FOpenPacks O = Open();
		FPacer P;
		const auto May = [&](int32 G) { return P.MayTouch(S, O, G, 0.0); };
		O.SetItemProtected(1, true);
		TestTrue(TEXT("A protected stack is neither target nor source"), PlanJoin(S, May) == FJoin{4, 3});
		O.SetPackProtected(SidePack, true);
		TestTrue(TEXT("A stack in a protected pack neither takes nor is taken from"), PlanJoin(S, May) == FJoin{2, 4});
		S.Packs[2].Items[0].bOffered = true;
		TestFalse(TEXT("An offered stack is left"), PlanJoin(S, May).IsValid());
		O.SetItemProtected(1, false);
		TestTrue(TEXT("Unprotected again: it takes the next"), PlanJoin(S, May) == FJoin{2, 1});
		P.Sent({2, 1}, 0.0);
		P.Answered(EAnswer::Refused, 0.1);
		TestFalse(TEXT("A refused pair is left for 30 seconds"), PlanJoin(S, May).IsValid());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoSalvageTest, "ACE.Personal.UI.Auto.Salvage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoSalvageTest::RunTest(const FString&)
{
	using namespace PersonalUIAutoTests;
	constexpr int32 Ust = 900;
	const auto Bag = [](int32 Guid, int32 Material, int32 Units)
	{
		FPersonalUIBackpackItem I = Item(Guid, 21000 + Material);
		I.ItemType = 0x40000000;
		I.MaterialType = Material;
		I.Structure = Units;
		I.MaxStructure = 100;
		return I;
	};
	const auto All = [](int32) { return true; };
	TMap<int32, float> Work;
	const auto WorkOf = [&Work](int32 G) { return Work.Contains(G) ? Work[G] : -1.f; };
	TestEqual(TEXT("Workmanship 6.4 is the number 6"), WorkNumber(6.4f), 6);
	TestEqual(TEXT("Workmanship 6.5 is the number 7"), WorkNumber(6.5f), 7);
	TestEqual(TEXT("Unknown workmanship has no number"), WorkNumber(-1.f), -1);

	Work = {{1, 6.f}, {2, 6.2f}, {3, 7.f}, {4, 6.f}, {5, 6.f}};
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 40), Bag(3, 7, 40), Item(Ust, UstWeenieClass)}, {Bag(2, 7, 30)});
		TestTrue(TEXT("Same material and number, both under 100: the side pack's bag takes the main pack's, the other number left"), PlanSalvage(S, All, WorkOf) == FCombine{Ust, 2, 1});
	}
	// The taking bag, as the taking stack.
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 40), Item(Ust, UstWeenieClass)}, {}, {Bag(2, 7, 30)});
		TestTrue(TEXT("The second side pack's bag takes the main pack's"), PlanSalvage(S, All, WorkOf) == FCombine{Ust, 2, 1});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Item(Ust, UstWeenieClass)}, {Bag(1, 7, 40)}, {Bag(2, 7, 30)});
		TestTrue(TEXT("In two side packs the earlier pack's bag takes the other"), PlanSalvage(S, All, WorkOf) == FCombine{Ust, 1, 2});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 40), Item(Ust, UstWeenieClass)}, {Bag(2, 7, 30)}, {Bag(5, 7, 20)});
		TestTrue(TEXT("Of three, the first side pack's bag takes, and the second side pack's goes first"), PlanSalvage(S, All, WorkOf) == FCombine{Ust, 2, 5});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 40), Bag(5, 7, 20), Item(Ust, UstWeenieClass)}, {Bag(2, 7, 100)});
		TestTrue(TEXT("A full bag in the side pack: in the main pack the earlier slot takes the later"), PlanSalvage(S, All, WorkOf) == FCombine{Ust, 1, 5});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 40), Bag(5, 7, 20), Item(Ust, UstWeenieClass)}, {Bag(2, 7, 30)});
		PersonalUIBackpack::FOpenPacks O = Open();
		FPacer P;
		const auto May = [&](int32 G) { return P.MayTouch(S, O, G, 0.0); };
		O.SetPackProtected(SidePack, true);
		TestTrue(TEXT("A bag in a protected pack neither takes nor is taken from"), PlanSalvage(S, May, WorkOf) == FCombine{Ust, 1, 5});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 40), Bag(3, 7, 40), Bag(4, 8, 40), Item(Ust, UstWeenieClass)});
		TestFalse(TEXT("Another number and another material: nothing"), PlanSalvage(S, All, WorkOf).IsValid());
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 100), Bag(2, 7, 30), Item(Ust, UstWeenieClass)});
		TestFalse(TEXT("A full bag is not combined"), PlanSalvage(S, All, WorkOf).IsValid());
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 100), Bag(2, 7, 30), Bag(5, 7, 99), Item(Ust, UstWeenieClass)});
		TestTrue(TEXT("Two bags under 100 beside a full one"), PlanSalvage(S, All, WorkOf) == FCombine{Ust, 2, 5});
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 40), Bag(2, 7, 30)});
		TestFalse(TEXT("No Ust: salvage is left alone"), PlanSalvage(S, All, WorkOf).IsValid());
	}
	{
		const FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 40), Bag(2, 7, 30)}, {}, {Item(Ust, UstWeenieClass)});
		TestTrue(TEXT("The Ust in a side pack serves"), PlanSalvage(S, All, WorkOf) == FCombine{Ust, 1, 2});
	}
	{
		FPersonalUIBackpackSnapshot S = Inventory({Bag(1, 7, 40), Bag(2, 7, 30), Bag(5, 7, 20), Item(Ust, UstWeenieClass)});
		PersonalUIBackpack::FOpenPacks O = Open();
		FPacer P;
		const auto May = [&](int32 G) { return P.MayTouch(S, O, G, 0.0); };
		O.SetItemProtected(1, true);
		TestTrue(TEXT("A protected bag is left"), PlanSalvage(S, May, WorkOf) == FCombine{Ust, 2, 5});
		S.Packs[0].Items[1].bOffered = true;
		TestFalse(TEXT("An offered bag is left"), PlanSalvage(S, May, WorkOf).IsValid());
		Work.Remove(5);
		O.SetItemProtected(1, false);
		S.Packs[0].Items[1].bOffered = false;
		Work.Remove(2);
		TestFalse(TEXT("A bag of unknown workmanship is left"), PlanSalvage(S, May, WorkOf).IsValid());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoCombineDriverTest, "ACE.Personal.UI.Auto.CombineDriver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoCombineDriverTest::RunTest(const FString&)
{
	using namespace PersonalUIAutoTests;
	using PersonalUIBackpack::EAuto;
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIAuto/CombineDriver.json");
	IFileManager::Get().Delete(*Path, false, true, true);
	PersonalUIBackpack::SetSavePathForTests(Path);
	FPersonalUIBackpackSnapshot S = Inventory({Item(1, 100, 40, 100), Item(2, 100, 30, 100)}, {Item(3, 100, 20, 100)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	FBusy Busy;
	TArray<FAction> Sent;
	EAnswer Answer = EAnswer::Pending;
	FEnv Env;
	Env.Busy = [&Busy] { return Busy; };
	Env.Workmanship = [](int32) { return 6.f; };
	Env.Send = [&Sent](const FAction& A) { Sent.Add(A); };
	Env.Poll = [&Answer](const FAction&) { return Answer; };
	SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		SetEnvForTests(nullptr);
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUIBackpack::SetSavePathForTests(FString());
	};

	// Off at first: no look, nothing sent.
	TestFalse(TEXT("Auto Combine is off at first"), IsOn(EAuto::Combine));
	for (double T = 0.0; T < 3.0; T += 0.016)
	{
		Tick(T);
	}
	TestEqual(TEXT("Off: no look at the packs"), NumLooks(), 0);
	TestEqual(TEXT("Off: nothing sent"), Sent.Num(), 0);

	// On: one join, then nothing until the answer.
	SetOn(EAuto::Combine, true);
	TestTrue(TEXT("Auto Combine is on"), IsOn(EAuto::Combine));
	Tick(10.0);
	TestEqual(TEXT("On: one action sent"), Sent.Num(), 1);
	TestTrue(TEXT("It is the join of the main pack's first stack into the side pack's"), Sent.Num() == 1 && Sent[0].Kind == EActionKind::Join && Sent[0].Item == 1 && Sent[0].Target == 3);
	for (double T = 10.0; T < 12.0; T += 0.016)
	{
		Tick(T);
	}
	TestEqual(TEXT("No second action before the answer"), Sent.Num(), 1);
	TestTrue(TEXT("At most two looks a second"), NumLooks() <= 5);
	// The answer: the side pack's stack took it; the next look joins the main pack's other stack into it.
	S = Inventory({Item(2, 100, 30, 100)}, {Item(3, 100, 60, 100)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	Answer = EAnswer::Done;
	Tick(12.2);
	Answer = EAnswer::Pending;
	Tick(12.6);
	TestTrue(TEXT("After the answer the next join goes, into the side pack's stack"), Sent.Num() == 2 && Sent[1].Item == 2 && Sent[1].Target == 3);

	// A refusal (no answer in time): the pair is left for 30 seconds, then tried again.
	for (double T = 12.6; T < 20.0; T += 0.05)
	{
		Tick(T);
	}
	TestEqual(TEXT("No answer in 4 seconds: the pair is left"), Sent.Num(), 2);
	for (double T = 20.0; T < 48.0; T += 0.05)
	{
		Tick(T);
	}
	TestEqual(TEXT("Tried again after 30 seconds"), Sent.Num(), 3);
	// The waiting rule: nothing while a vendor window is open or an item is dragged; it goes on after.
	S = Inventory({Item(1, 100, 40, 100), Item(2, 100, 30, 100)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	Busy.bVendorOpen = true;
	Answer = EAnswer::Done;
	Tick(48.2);
	Answer = EAnswer::Pending;
	for (double T = 100.0; T < 103.0; T += 0.05)
	{
		Tick(T);
	}
	TestEqual(TEXT("Nothing joined while the vendor window is open"), Sent.Num(), 3);
	TestEqual(TEXT("It waits for the vendor window"), int32(LastWait()), int32(EWait::Vendor));
	Busy.bVendorOpen = false;
	Busy.bDragging = true;
	for (double T = 103.0; T < 106.0; T += 0.05)
	{
		Tick(T);
	}
	TestEqual(TEXT("Nothing joined while an item is dragged"), Sent.Num(), 3);
	TestEqual(TEXT("It waits for the drag"), int32(LastWait()), int32(EWait::Drag));
	Busy.bDragging = false;
	Tick(106.6);
	TestEqual(TEXT("It goes on after"), Sent.Num(), 4);
	Answer = EAnswer::Done;
	Tick(107.0);

	// Salvage after the stacks: two bags with the Ust.
	FPersonalUIBackpackItem A = Item(11, 21007), B = Item(12, 21007);
	for (FPersonalUIBackpackItem* I : {&A, &B})
	{
		I->ItemType = 0x40000000;
		I->MaterialType = 7;
		I->Structure = 30;
		I->MaxStructure = 100;
	}
	S = Inventory({A, B, Item(900, UstWeenieClass)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	Answer = EAnswer::Pending;
	Tick(110.0);
	TestTrue(TEXT("Two bags are combined with the Ust"), Sent.Num() == 5 && Sent[4].Kind == EActionKind::Salvage && Sent[4].Item == 11 && Sent[4].Target == 12 && Sent[4].Tool == 900);
	Answer = EAnswer::Done;
	Tick(110.2);

	// Kept per character, in the file.
	{
		PersonalUIBackpack::FOpenPacks Read;
		TestTrue(TEXT("The file is there"), Read.Load(Path));
		Read.SetCharacter(PersonalUIBackpack::FOpenPacks::Key(TEXT("test"), TEXT("auto")));
		TestTrue(TEXT("Auto Combine is kept on for the character"), Read.IsAuto(EAuto::Combine));
		TestFalse(TEXT("Recharge Equipment is off for the character"), Read.IsAuto(EAuto::Recharge));
		TestFalse(TEXT("Automatically Buy Spell Components is off for the character"), Read.IsAuto(EAuto::BuyComponents));
		Read.SetCharacter(PersonalUIBackpack::FOpenPacks::Key(TEXT("test"), TEXT("other")));
		TestFalse(TEXT("Another character starts with it off"), Read.IsAuto(EAuto::Combine));
	}
	// Another character: nothing of the one before is kept (a refused pair, the looks counted).
	{
		S = Inventory({Item(1, 100, 40, 100), Item(2, 100, 30, 100)});
		PersonalUIBackpack::SetSnapshotForTests(&S);
		Answer = EAnswer::Pending;
		Tick(200.0);
		const int32 Before = Sent.Num();
		for (double T = 200.0; T < 206.0; T += 0.05)
		{
			Tick(T);
		}
		TestTrue(TEXT("A join sent and refused (no answer)"), Sent.Num() == Before || Sent.Num() == Before + 1);
		FPersonalUIBackpackSnapshot Other = S;
		Other.Character = TEXT("other");
		PersonalUIBackpack::SetSnapshotForTests(&Other);
		SetOn(EAuto::Combine, true);
		const int32 SentBefore = Sent.Num();
		Tick(207.0);
		Tick(207.6);
		TestEqual(TEXT("The other character's stacks are joined at once: the refusal was the first one's"), Sent.Num(), SentBefore + 1);
		Answer = EAnswer::Done;
		Tick(208.0);
		SetOn(EAuto::Combine, false);
		PersonalUIBackpack::SetSnapshotForTests(&S);
	}	SetOn(EAuto::Combine, false);
	TestFalse(TEXT("Off again"), IsOn(EAuto::Combine));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoRechargeTest, "ACE.Personal.UI.Auto.Recharge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoRechargeTest::RunTest(const FString&)
{
	using namespace PersonalUIAutoTests;
	// Under 20%.
	TestTrue(TEXT("199 of 1000 is under 20%"), IsLow({1, 199, 1000}));
	TestFalse(TEXT("200 of 1000 is not under 20%"), IsLow({1, 200, 1000}));
	TestTrue(TEXT("0 of 50 is under 20%"), IsLow({1, 0, 50}));
	TestFalse(TEXT("An item that holds no mana is not low"), IsLow({1, -2, -2}));
	TestFalse(TEXT("Unknown mana is not low"), IsLow({1, -1, -1}));

	const TArray<FMana> Fine = {{1, 900, 1000}, {2, -2, -2}};
	const TArray<FMana> Low = {{1, 900, 1000}, {2, -2, -2}, {3, 50, 1000}};
	const TArray<FMana> Stones = {{10, 4000, 4000}, {11, 1500, 1500}, {12, 2500, 2500}};
	TestTrue(TEXT("Nothing low: nothing, whatever stones there are"), PlanRecharge(Fine, Stones, false) == FRechargePlan{ERecharge::Nothing, 0});
	TestTrue(TEXT("Low: the charged stone with the least mana is used"), PlanRecharge(Low, Stones, false) == FRechargePlan{ERecharge::Use, 11});
	TestTrue(TEXT("Low while attacking: it waits"), PlanRecharge(Low, Stones, true) == FRechargePlan{ERecharge::Attacking, 0});
	TestTrue(TEXT("Low and no stone"), PlanRecharge(Low, {}, false) == FRechargePlan{ERecharge::NoStone, 0});
	TestTrue(TEXT("A stone that holds no mana is not charged"), PlanRecharge(Low, TArray<FMana>{{10, 0, 0}}, false) == FRechargePlan{ERecharge::NoStone, 0});
	TestTrue(TEXT("A worn item of unknown mana: an appraisal of it, and no use"),
		PlanRecharge(TArray<FMana>{{3, 50, 1000}, {4, -1, -1}}, Stones, false) == FRechargePlan{ERecharge::Appraise, 4});
	TestTrue(TEXT("A stone of unknown mana, when one is needed: an appraisal of it"),
		PlanRecharge(Low, TArray<FMana>{{10, 4000, 4000}, {13, -1, -1}}, false) == FRechargePlan{ERecharge::Appraise, 13});
	TestTrue(TEXT("A stone of unknown mana with nothing low is not asked"),
		PlanRecharge(Fine, TArray<FMana>{{13, -1, -1}}, false) == FRechargePlan{ERecharge::Nothing, 0});

	// When the appraisals go.
	{
		FManaWatch W;
		const FMana Unknown{1, -1, -1}, Known{1, 500, 1000}, None{2, -2, -2};
		TestTrue(TEXT("Never asked: due"), W.IsDue(Unknown, 0.0));
		TestTrue(TEXT("Unknown and not asked: its value blocks"), W.Blocks(Unknown, 0.0));
		W.Asked(1, 0.0);
		TestTrue(TEXT("Asked: waiting"), W.IsWaiting(1, 1.0));
		TestFalse(TEXT("Asked: not due again"), W.IsDue(Unknown, 1.0));
		TestTrue(TEXT("Unknown and waiting: blocks"), W.Blocks(Unknown, 1.0));
		W.Replied(1, 1.5);
		TestFalse(TEXT("Replied: not waiting"), W.IsWaiting(1, 1.6));
		TestFalse(TEXT("Replied: its value is good"), W.Blocks(Known, 1.6));
		TestFalse(TEXT("With mana: not asked again before a minute"), W.IsDue(Known, 59.9));
		TestTrue(TEXT("With mana: asked again after a minute"), W.IsDue(Known, 60.0));
		TestFalse(TEXT("A minute-old value does not block"), W.Blocks(Known, 60.0));
		W.Asked(2, 0.0);
		W.Replied(2, 0.2);
		TestFalse(TEXT("No mana: never asked again"), W.IsDue(None, 500.0));
		// After a use the values are old.
		W.MarkStale(100.0);
		TestTrue(TEXT("After a use: an item with mana is due"), W.IsDue(Known, 100.0));
		TestTrue(TEXT("After a use: its old value blocks"), W.Blocks(Known, 100.0));
		TestFalse(TEXT("After a use: an item with no mana does not block"), W.Blocks(None, 100.0));
		W.Asked(1, 100.5);
		TestTrue(TEXT("Asked again: still blocks until the reply"), W.Blocks(Known, 101.0));
		W.Replied(1, 101.2);
		TestFalse(TEXT("The reply after the use frees it"), W.Blocks(Known, 101.2));
		// No reply: given up after 10 seconds.
		W.Refresh();
		W.Asked(3, 200.0);
		TestTrue(TEXT("No reply yet: blocks"), W.Blocks({3, -1, -1}, 209.9));
		TestFalse(TEXT("No reply in 10 seconds: given up, no block"), W.Blocks({3, -1, -1}, 210.0));
		TestTrue(TEXT("Given up"), W.GaveUp(3, 210.0));
		TestFalse(TEXT("An unknown item given up is not asked again"), W.IsDue({3, -1, -1}, 300.0));
		W.Refresh();
		TestTrue(TEXT("What is worn changed: asked again"), W.IsDue({3, -1, -1}, 300.0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoRechargeDriverTest, "ACE.Personal.UI.Auto.RechargeDriver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoRechargeDriverTest::RunTest(const FString&)
{
	using namespace PersonalUIAutoTests;
	using PersonalUIBackpack::EAuto;
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIAuto/RechargeDriver.json");
	IFileManager::Get().Delete(*Path, false, true, true);
	PersonalUIBackpack::SetSavePathForTests(Path);
	const auto Stone = [](int32 Guid, bool bCharged)
	{
		FPersonalUIBackpackItem I = Item(Guid, 2434);
		I.ItemType = int32(ManaStoneType);
		I.Effects = bCharged ? 1 : 0;
		return I;
	};
	constexpr int32 Robe = 21, Ring = 22, Big = 31, Small = 32, Empty = 33;
	const auto Make = [&](TArray<FPersonalUIBackpackItem> Main)
	{
		FPersonalUIBackpackSnapshot S = Inventory(MoveTemp(Main));
		S.Worn[0] = Item(Robe, 400);
		S.Worn[1] = Item(Ring, 401);
		return S;
	};
	FPersonalUIBackpackSnapshot S = Make({Stone(Big, true), Stone(Small, true), Stone(Empty, false)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	// What the made-up server knows, and what the client has heard of it.
	TMap<int32, FMana> Truth = {{Robe, {Robe, 100, 1000}}, {Ring, {Ring, -2, -2}}, {Big, {Big, 4000, 4000}}, {Small, {Small, 1500, 1500}}, {Empty, {Empty, 0, 0}}};
	TMap<int32, FMana> Heard;
	TArray<int32> Asked;
	TArray<FAction> Sent;
	TArray<FString> Notices;
	FBusy Busy;
	bool bAttacking = false;
	EAnswer Answer = EAnswer::Pending;
	FEnv Env;
	Env.Busy = [&Busy] { return Busy; };
	Env.Send = [&Sent](const FAction& A) { Sent.Add(A); };
	Env.Poll = [&Answer](const FAction&) { return Answer; };
	Env.Mana = [&Heard](int32 G) { return Heard.Contains(G) ? Heard[G] : FMana{G, -1, -1}; };
	Env.Appraise = [&Asked](int32 G) { Asked.Add(G); };
	Env.Attacking = [&bAttacking] { return bAttacking; };
	Env.Notice = [&Notices](const FString& T) { Notices.Add(T); };
	SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		SetEnvForTests(nullptr);
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUIBackpack::SetSavePathForTests(FString());
	};
	// The server's reply to every appraisal asked so far.
	int32 Answered = 0;
	const auto ReplyAll = [&](double Now)
	{
		for (; Answered < Asked.Num(); ++Answered)
		{
			Heard.Add(Asked[Answered], Truth[Asked[Answered]]);
			OnAppraisalReply(Asked[Answered], Now);
		}
	};
	double T = 0.0;
	const auto Run = [&](double Seconds, bool bReply)
	{
		for (const double End = T + Seconds; T < End; T += 0.05)
		{
			Tick(T);
			if (bReply)
			{
				ReplyAll(T);
			}
		}
	};

	// Off: nothing asked.
	Run(2.0, true);
	TestEqual(TEXT("Off: no appraisal"), Asked.Num(), 0);

	// On while attacking: the worn items are appraised quietly, one a look; nothing is used.
	bAttacking = true;
	SetOn(EAuto::Recharge, true);
	Tick(T);
	TestEqual(TEXT("On: the first worn item is appraised"), Asked.Num(), 1);
	// Its reply opens no examine window: taken as a quiet reply once, within 10 seconds.
	TestTrue(TEXT("The appraisal's reply is a quiet one"), Asked.Num() == 1 && TakeQuietReply(Asked[0], T + 0.2));
	TestFalse(TEXT("A second reply for the item is not"), Asked.Num() == 1 && TakeQuietReply(Asked[0], T + 0.3));
	TestFalse(TEXT("An item that was not asked is not"), TakeQuietReply(Empty, T));
	MarkQuiet(Empty, T);
	TestFalse(TEXT("A reply after 10 seconds is not taken as quiet"), TakeQuietReply(Empty, T + 10.0));
	Run(1.0, false);
	TestTrue(TEXT("Unknown mana: the appraisals are asked and it waits"), Asked.Num() == 2 && Asked.Contains(Robe) && Asked.Contains(Ring) && Sent.Num() == 0);
	Run(3.0, true);
	TestEqual(TEXT("Not while attacking: no stone used"), Sent.Num(), 0);
	TestEqual(TEXT("Not while attacking: the stones are not asked either"), Asked.Num(), 2);

	// Not attacking: the stones' mana is asked, then the smaller charged one is used on the character.
	bAttacking = false;
	for (int32 I = 0; I < 60 && Sent.Num() == 0; ++I)
	{
		Run(0.05, true);
	}
	TestTrue(TEXT("The charged stones were appraised, the empty one not"), Asked.Contains(Big) && Asked.Contains(Small) && !Asked.Contains(Empty));
	TestTrue(TEXT("The smaller charged stone is used on the character"),
		Sent.Num() == 1 && Sent[0].Kind == EActionKind::Use && Sent[0].Item == Small && Sent[0].Target == Player);
	// No answer for more than a second: the hourglass, until the answer.
	TestFalse(TEXT("No hourglass at once"), ShowsHourglass(T));
	Run(1.2, true);
	TestTrue(TEXT("The hourglass after a second without the answer"), ShowsHourglass(T));
	TestEqual(TEXT("No second stone before the answer"), Sent.Num(), 1);
	// The answer: the stone is gone and the robe has its mana; the worn items are asked again before anything else.
	Truth[Robe] = {Robe, 1000, 1000};
	S = Make({Stone(Big, true), Stone(Empty, false)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	Answer = EAnswer::Done;
	const int32 AskedBefore = Asked.Num();
	Run(0.3, false);
	Answer = EAnswer::Pending;
	TestFalse(TEXT("No hourglass after the answer"), ShowsHourglass(T));
	Run(2.0, false);
	TestEqual(TEXT("After a use the old values are not acted on: no second stone"), Sent.Num(), 1);
	TestTrue(TEXT("After a use the worn item with mana is appraised again"), Asked.Num() == AskedBefore + 1 && Asked.Last() == Robe);
	Run(3.0, true);
	TestEqual(TEXT("The item is charged: nothing more used"), Sent.Num(), 1);

	// A minute later it is asked again; low again with the idle rule waiting: nothing; then the big stone.
	Truth[Robe] = {Robe, 10, 1000};
	Busy.bVendorOpen = true;
	Run(62.0, true);
	TestTrue(TEXT("Asked again after a minute"), Heard[Robe].Mana == 10);
	TestEqual(TEXT("Nothing used while the vendor window is open"), Sent.Num(), 1);
	Busy.bVendorOpen = false;
	Run(1.0, true);
	TestTrue(TEXT("It goes on after: the stone that is left is used"), Sent.Num() == 2 && Sent[1].Item == Big);
	Truth[Robe] = {Robe, 1000, 1000};
	S = Make({Stone(Empty, false)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	Answer = EAnswer::Done;
	Run(0.3, false);
	Answer = EAnswer::Pending;
	Run(3.0, true);

	// No charged stone: the notice, once.
	Truth[Robe] = {Robe, 10, 1000};
	Run(65.0, true);
	TestEqual(TEXT("No charged stone: nothing used"), Sent.Num(), 2);
	TestTrue(TEXT("No charged stone: the notice"), Notices.Num() == 1 && Notices[0] == TEXT("No Charged Mana Stone Available in Inventory"));
	Run(70.0, true);
	TestEqual(TEXT("The notice shows once"), Notices.Num(), 1);
	// A protected charged stone does not count as one.
	S = Make({Stone(Empty, false), Stone(Big, true)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	PersonalUIBackpack::OpenPacks().SetItemProtected(Big, true);
	Run(3.0, true);
	TestTrue(TEXT("A protected stone is not used and brings no new notice"), Sent.Num() == 2 && Notices.Num() == 1);
	// A charged stone was there in between: used; with none again the notice shows again.
	PersonalUIBackpack::OpenPacks().SetItemProtected(Big, false);
	Truth[Big] = {Big, 4000, 4000};
	Heard.Remove(Big);
	Run(3.0, true);
	TestTrue(TEXT("A charged stone again: used"), Sent.Num() == 3 && Sent[2].Item == Big);
	S = Make({Stone(Empty, false)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	Answer = EAnswer::Done;
	Run(0.3, false);
	Answer = EAnswer::Pending;
	Run(5.0, true);
	TestEqual(TEXT("With none again the notice shows again"), Notices.Num(), 2);

	// What is worn changes: every worn item is asked again.
	const int32 Before = Asked.Num();
	S.Worn[2] = Item(23, 402);
	Truth.Add(23, {23, -2, -2});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	Run(3.0, true);
	TestTrue(TEXT("A new worn item: all three are appraised"), Asked.Num() == Before + 3);
	SetOn(EAuto::Recharge, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoBuyTest, "ACE.Personal.UI.Auto.Buy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoBuyTest::RunTest(const FString&)
{
	using namespace PersonalUIAutoTests;
	using PersonalUIBackpack::EAuto;
	using PersonalUIBackpack::FStep;
	using PersonalUIBackpack::EStepKind;
	using PersonalUIBackpack::ESeries;
	const auto Row = [](int32 Wcid, int32 Held, int32 Keep)
	{
		FPersonalUIComponent C;
		C.Wcid = Wcid;
		C.Held = Held;
		C.Keep = Keep;
		return C;
	};
	// The vendor sells 691, 689 and 1650 (stock items 0x7001...), not 9999.
	const TMap<int32, int32> StockItems = {{691, 0x7001}, {689, 0x7002}, {1650, 0x7003}};
	const auto StockOf = [&StockItems](int32 Wcid) { return StockItems.FindRef(Wcid); };

	// The shortfalls from Keep, Held and the vendor's stock, in the page's order.
	{
		const TArray<FPersonalUIComponent> Rows = {Row(691, 10, 50), Row(9999, 0, 20), Row(689, 30, 30), Row(1650, 400, 1000), Row(692, 5, 0)};
		const TArray<FBuy> Buys = PlanBuys(Rows, StockOf);
		TestTrue(TEXT("Two shortfalls, in the page's order"), Buys.Num() == 2 && Buys[0] == FBuy{691, 0x7001, 40} && Buys[1] == FBuy{1650, 0x7003, 600});
		TestEqual(TEXT("Nothing the vendor sells is short: nothing"), PlanBuys(TArray<FPersonalUIComponent>{Row(9999, 0, 20), Row(689, 30, 30)}, StockOf).Num(), 0);
		TestEqual(TEXT("A Keep of 0 buys nothing"), PlanBuys(TArray<FPersonalUIComponent>{Row(691, 0, 0)}, StockOf).Num(), 0);
		TestEqual(TEXT("Held above Keep buys nothing"), PlanBuys(TArray<FPersonalUIComponent>{Row(691, 80, 50)}, StockOf).Num(), 0);
		// Each as the vendor window buys an amount: at most the stock item's limit at a time.
		const TArray<FStep> Steps = BuySteps(Buys, 0x9000, [](int32 Stock) { return Stock == 0x7003 ? 250 : 100; });
		TestEqual(TEXT("40, then 600 in amounts of at most 250"), Steps.Num(), 4);
		if (Steps.Num() == 4)
		{
			TestTrue(TEXT("The first purchase"), Steps[0].Kind == EStepKind::Buy && Steps[0].Item == 0x7001 && Steps[0].Target == 0x9000 && Steps[0].Amount == 40 && Steps[0].Placement == 691);
			TestTrue(TEXT("The second row's amounts"), Steps[1].Amount == 250 && Steps[2].Amount == 250 && Steps[3].Amount == 100 && Steps[3].Item == 0x7003);
		}
	}
	TestEqual(TEXT("The progress text"), PersonalUIBackpack::ProgressText(ESeries::Buy, 2, 5), FString(TEXT("Buying Items: 2 of 5")));
	TestEqual(TEXT("The line for skipped purchases"), PersonalUIBackpack::SkippedLine(ESeries::Buy, 3, 5), FString(TEXT("3 of 5 items bought.")));

	// The driver: asks when a vendor window opens, once.
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIAuto/Buy.json");
	IFileManager::Get().Delete(*Path, false, true, true);
	PersonalUIBackpack::SetSavePathForTests(Path);
	FPersonalUIBackpackSnapshot S = Inventory({Item(1, 691, 10, 100)});
	PersonalUIBackpack::SetSnapshotForTests(&S);
	int32 Vendor = 0;
	TArray<FPersonalUIComponent> Rows = {Row(691, 10, 50), Row(689, 0, 20), Row(1650, 0, 0)};
	TArray<TFunction<TArray<FStep>()>> Asked;
	bool bCanAsk = true;
	FEnv Env;
	Env.Vendor.Open = [&Vendor] { return Vendor; };
	Env.Vendor.Rows = [&Rows] { return Rows; };
	Env.Vendor.StockOf = StockOf;
	Env.Vendor.LimitOf = [](int32) { return 100; };
	Env.Vendor.Ask = [&](TFunction<TArray<FStep>()> MakeSteps)
	{
		if (bCanAsk)
		{
			Asked.Add(MakeSteps);
		}
		return bCanAsk;
	};
	SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		SetEnvForTests(nullptr);
		PersonalUIBackpack::SetEnvForTests(nullptr);
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUIBackpack::SetSavePathForTests(FString());
	};
	double T = 0.0;
	const auto Run = [&T](double Seconds)
	{
		for (const double End = T + Seconds; T < End; T += 0.05)
		{
			Tick(T);
		}
	};
	TestFalse(TEXT("Off at first"), IsOn(EAuto::BuyComponents));
	Vendor = 0x9000;
	Run(2.0);
	TestEqual(TEXT("Off: a vendor opens and nothing is asked"), Asked.Num(), 0);
	SetOn(EAuto::BuyComponents, true);
	Run(2.0);
	TestEqual(TEXT("Turned on with the vendor window open: that window does not ask"), Asked.Num(), 0);
	Vendor = 0;
	Run(1.0);
	Vendor = 0x9000;
	Run(2.0);
	TestEqual(TEXT("A vendor window opens with a shortfall: asked once"), Asked.Num(), 1);
	// No: nothing bought, and no second question while the window stays open.
	Run(5.0);
	TestEqual(TEXT("No second question until the vendor is opened again"), Asked.Num(), 1);
	// Opened again while it cannot ask (a series runs): asked as soon as it can.
	Vendor = 0;
	Run(1.0);
	bCanAsk = false;
	Vendor = 0x9000;
	Run(2.0);
	TestEqual(TEXT("It cannot ask now: no question counted"), NumBuyQuestions(), 1);
	bCanAsk = true;
	Run(1.0);
	TestEqual(TEXT("Asked once it can"), Asked.Num(), 2);
	// Yes: the shortfalls as they are then.
	Rows[0].Held = 30;
	if (Asked.Num() == 2)
	{
		const TArray<FStep> Steps = Asked[1]();
		TestTrue(TEXT("Yes: the shortfalls as they are then, in the page's order"),
			Steps.Num() == 2 && Steps[0].Item == 0x7001 && Steps[0].Amount == 20 && Steps[1].Item == 0x7002 && Steps[1].Amount == 20);
		Vendor = 0;
		TestEqual(TEXT("Yes after the vendor closed: nothing"), Asked[1]().Num(), 0);
	}
	// A vendor with nothing short: no question.
	Rows = {Row(691, 50, 50)};
	Run(1.0);
	Vendor = 0x9001;
	Run(2.0);
	TestEqual(TEXT("Nothing short: no question"), Asked.Num(), 2);

	// The question itself and the series, through the Backpack's own question and queue.
	{
		TArray<FPersonalUIConfirmForm> Forms;
		TFunction<void(const FString&)> Answer;
		TArray<FStep> SentSteps;
		TArray<FString> Chat;
		double Clock = 1000.0;
		FPersonalUIBackpackEnv B;
		B.Ask = [&](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
		{
			Forms.Add(Form);
			Answer = MoveTemp(OnAnswer);
			return true;
		};
		B.Now = [&Clock] { return Clock; };
		// The money does not reach the third purchase.
		B.Sink.CanSend = [](const FStep& Step) { return Step.Amount != 77; };
		B.Sink.Send = [&SentSteps](const FStep& Step) { SentSteps.Add(Step); };
		B.Sink.Poll = [](const FStep&) { return PersonalUIBackpack::EStepState::Done; };
		B.Sink.Chat = [&Chat](const FString& Line) { Chat.Add(Line); };
		PersonalUIBackpack::SetEnvForTests(&B);
		PersonalUIBackpack::SetSnapshotForTests(&S);
		const auto Five = []
		{
			TArray<FStep> Steps;
			for (const int32 Amount : {10, 20, 77, 40, 50})
			{
				FStep Step;
				Step.Kind = EStepKind::Buy;
				Step.Item = 0x7001;
				Step.Target = 0x9000;
				Step.Amount = Amount;
				Steps.Add(Step);
			}
			return Steps;
		};
		TArray<bool> Answers;
		TestTrue(TEXT("The question is asked"), PersonalUIBackpack::AskBuyComponents(Five, [&Answers](bool bYes) { Answers.Add(bYes); }));
		TestTrue(TEXT("Its text"), Forms.Num() == 1 && Forms[0].Text == TEXT("Buy Spell Components?"));
		TestTrue(TEXT("Yes and No, Escape answers No"), Forms.Num() == 1 && Forms[0].Buttons == TArray<FString>{TEXT("Yes"), TEXT("No")} && Forms[0].Cancel == TEXT("No"));
		TestFalse(TEXT("No second question while one is up"), PersonalUIBackpack::AskBuyComponents(Five));
		Answer(TEXT("No"));
		TestTrue(TEXT("No: nothing is bought"), SentSteps.Num() == 0 && !PersonalUIBackpack::IsBusy() && Answers == TArray<bool>{false});
		TestTrue(TEXT("Asked again"), PersonalUIBackpack::AskBuyComponents(Five, [&Answers](bool bYes) { Answers.Add(bYes); }));
		Answer(TEXT("Yes"));
		TestTrue(TEXT("Yes: the series runs"), PersonalUIBackpack::IsBusy() && SentSteps.Num() == 1 && SentSteps[0].Amount == 10);
		TestEqual(TEXT("The progress text of the first purchase"), PersonalUIBackpack::Queue().GetProgressText(), FString(TEXT("Buying Items: 1 of 5")));
		Clock += 0.1;
		PersonalUIBackpack::TickActions();
		TestEqual(TEXT("The progress text of the second"), PersonalUIBackpack::Queue().GetProgressText(), FString(TEXT("Buying Items: 2 of 5")));
		for (int32 I = 0; I < 6 && PersonalUIBackpack::IsBusy(); ++I)
		{
			Clock += 0.1;
			PersonalUIBackpack::TickActions();
		}
		TestFalse(TEXT("The series ends"), PersonalUIBackpack::IsBusy());
		TestTrue(TEXT("Four purchases sent in order, the one the money does not reach left out"),
			SentSteps.Num() == 4 && SentSteps[1].Amount == 20 && SentSteps[2].Amount == 40 && SentSteps[3].Amount == 50);
		TestTrue(TEXT("The queue's line tells the one left out"), Chat.Num() == 1 && Chat[0] == TEXT("4 of 5 items bought."));
		// Escape stops it.
		SentSteps.Reset();
		B.Sink.Poll = [](const FStep&) { return PersonalUIBackpack::EStepState::Pending; };
		PersonalUIBackpack::SetEnvForTests(&B);
		PersonalUIBackpack::SetSnapshotForTests(&S);
		PersonalUIBackpack::AskBuyComponents(Five);
		Answer(TEXT("Yes"));
		PersonalUIBackpack::Queue().Stop();
		TestTrue(TEXT("Escape: it is stopping"), PersonalUIBackpack::Queue().IsStopping());
		Clock += 10.0;
		PersonalUIBackpack::TickActions();
		TestTrue(TEXT("Escape: no more purchases are sent"), !PersonalUIBackpack::IsBusy() && SentSteps.Num() == 1);
	}
	SetOn(EAuto::BuyComponents, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoAttackSlotsTest, "ACE.Personal.UI.Auto.AttackSlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoAttackSlotsTest::RunTest(const FString&)
{
	using namespace PersonalUIShortcuts;
	namespace W = PersonalUIShortcutBarsWidgets;
	// The six attacks: the picture by the kind, the letter and its place by the height.
	struct FCase
	{
		bool bMissile;
		int32 Height;
		const TCHAR* Piece;
		const TCHAR* Letter;
		float Top;
	};
	const FCase Cases[] = {
		{false, HeightHigh, TEXT("attack_melee"), TEXT("H"), 3.f}, {false, HeightMedium, TEXT("attack_melee"), TEXT("M"), 14.f}, {false, HeightLow, TEXT("attack_melee"), TEXT("L"), 25.f},
		{true, HeightHigh, TEXT("attack_missile"), TEXT("H"), 3.f}, {true, HeightMedium, TEXT("attack_missile"), TEXT("M"), 14.f}, {true, HeightLow, TEXT("attack_missile"), TEXT("L"), 25.f},
	};
	for (const FCase& C : Cases)
	{
		const FSlot S = FSlot::MakeAttack(C.bMissile, C.Height);
		const FString Name = S.Title();
		TestEqual(Name + TEXT(": its picture"), W::AttackPiece(S).ToString(), FString(C.Piece));
		TestEqual(Name + TEXT(": its letter"), FString(W::AttackLetter(S.Height)), FString(C.Letter));
		TestEqual(Name + TEXT(": the letter's top"), W::AttackLetterTopCss(S.Height), C.Top);
	}
	TestEqual(TEXT("The letter is 4 px in from the left"), W::AttackLetterLeftCss, 4.f);
	// The pictures are in the client's theme at every step, with the sizes made for them, and sit centered inside the slot line.
	const FIntPoint Sizes[] = {{30, 28}, {37, 34}, {44, 41}, {52, 48}, {59, 55}};
	const int32 Steps[] = {80, 100, 120, 140, 160};
	for (int32 I = 0; I < 5; ++I)
	{
		const int32 Step = Steps[I];
		const int32 SlotPx = PersonalUISlotGrid::SlotPx(Step);
		const int32 Line = W::SlotLineWidthPx(Step);
		for (const TCHAR* Piece : {TEXT("attack_melee"), TEXT("attack_missile")})
		{
			const FString What = FString::Printf(TEXT("%s at %d%%"), Piece, Step);
			TestTrue(What + TEXT(": in the theme"), FPersonalUIStyle::Get().HasPiece(Piece) && !FPersonalUIStyle::Get().IsFallbackAt(Piece, Step));
			TestEqual(What + TEXT(": its size"), FPersonalUIStyle::Get().SizePxAt(Piece, Step), Sizes[I]);
			const FIntRect R = W::AttackPictureRect(FIntRect(0, 0, SlotPx, SlotPx), Piece, Step);
			TestEqual(What + TEXT(": drawn at its own size"), R.Size(), Sizes[I]);
			TestTrue(What + TEXT(": inside the slot line"), R.Min.X >= Line && R.Min.Y >= Line && R.Max.X <= SlotPx - Line && R.Max.Y <= SlotPx - Line);
			TestTrue(What + TEXT(": centered within a pixel"), FMath::Abs(R.Min.X - (SlotPx - R.Max.X)) <= 1 && FMath::Abs(R.Min.Y - (SlotPx - R.Max.Y)) <= 1);
		}
	}
	// Between steps (the Shortcut Menu's own scale): the nearest step's picture, scaled.
	{
		const int32 SlotPx = PersonalUISlotGrid::SlotPx(130);
		const FIntRect R = W::AttackPictureRect(FIntRect(0, 0, SlotPx, SlotPx), TEXT("attack_melee"), 130);
		TestTrue(TEXT("At 130%: between the 120% and 140% sizes, inside the slot"), R.Width() > 44 && R.Width() < 52 && R.Min.X >= 1 && R.Max.X <= SlotPx - 1);
	}
	return true;
}
#endif
