#if WITH_DEV_AUTOMATION_TESTS
// New interface, item database (plan 42, 2026-12-08): the store, the collector, the quiet appraisals, storage, the Virindi import and
// the switches, with no client.
#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUIItemDbStore.h"
#include "Personal/UI/PersonalUIItemDbCollect.h"
#include "Personal/PersonalObjectClass.h"
#include "Personal/UI/PersonalUIItemDbQueue.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "ACETypes.h"
#include "Misc/ConfigCacheIni.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceSwitch.h"
#include "Personal/UI/PersonalUIItemDbImport.h"
#include "Personal/UI/PersonalUIItemDbSqlite.h"
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Protocol/ACEBinaryWriter.h"
#include "Protocol/ACEObjectCreateParser.h"

namespace PersonalUIItemDbTests
{
	using namespace PersonalUIItemDb;

	/** The store in a folder of the test's own, and the database with no client. */
	struct FStoreScope
	{
		FString Folder;
		FStoreScope()
		{
			Folder = FPaths::ProjectSavedDir() / TEXT("Automation/ItemDb") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
			Store::SetRootForTests(Folder);
			SetUnixNowForTests(1765000000);
			ResetForTests();
		}
		~FStoreScope()
		{
			Store::WaitForSaves();
			ResetForTests();
			SetUnixNowForTests({});
			Store::SetRootForTests(FString());
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
		}
	};

	FItem MakeItem(int32 Guid, const TCHAR* Name, int32 Class, EPlace Place = EPlace::Pack, int32 Container = 0x50000001)
	{
		FItem It;
		It.Guid = Guid;
		It.Name = Name;
		It.Class = Class;
		It.Wcid = 100 + Guid % 1000;
		It.Icon = 0x06001000 + Guid % 100;
		It.Place = Place;
		It.Container = Place == EPlace::Pack ? Container : 0;
		It.WornSlot = Place == EPlace::Worn ? 0x200 : 0;
		It.Seen = 1765000000;
		return It;
	}

	TSharedRef<const FDetails> MakeDetails()
	{
		TSharedRef<FDetails> D = MakeShared<FDetails>();
		D->Ints.Add(28, 450);
		D->Ints.Add(105, 6);
		D->Int64s.Add(4, 9000000000123LL);
		D->Bools.Add(22, true);
		D->Floats.Add(5, 0.25);
		D->Strings.Add(7, TEXT("Made by \"gvbz\""));
		D->Spells = {2096, 1483};
		D->SpellNames = {TEXT("Major Strength"), TEXT("Impenetrability VI")};
		D->ArmorLevels = {450, 450, 0, 0, 0, 0, 0, 0, 0};
		D->Ratings[0] = 2;
		D->bWeapon = true;
		D->WeaponSkill = 44;
		D->WeaponDamageMod = 1.15;
		D->WeaponLength = 1.5;
		D->WeaponMaxVelocity = 0.0;
		D->Inscription = TEXT("Line one\nLine two");
		// Plan 56: details as made now (details from before are appraised once more; PersonalUIHoverCardTests has those).
		D->Format = DetailsFormat;
		D->Nether = 0.75;
		D->Raised[0] = 0x00010001u;
		D->EnchantSpells = {1483};
		return D;
	}
}

// Step 3: the store's file written and read back (every field, a storage), a change counter, remove a character, names as file names.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIItemDbStoreTest, "ACE.Personal.UI.ItemDb.Store",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIItemDbStoreTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIItemDbTests;
	FStoreScope Scope;

	FCharacter C;
	C.Server = TEXT("ace-test");
	C.Name = TEXT("Gvbz");
	C.Updated = 1765000100;
	FItem Ring = MakeItem(0x80001234, TEXT("Gold Ring"), 4, EPlace::Worn);
	Ring.Material = 21;
	Ring.Overlay = 0x06005B0C;
	Ring.bWantsDetails = true;
	Ring.Appraised = 1765000050;
	Ring.Details = MakeDetails();
	C.Items.Add(Ring);
	FItem Scarab = MakeItem(0x80001235, TEXT("Lead Scarab"), 12);
	Scarab.Stack = 37;
	C.Items.Add(Scarab);
	FStorage Chest;
	Chest.Guid = 0x7A9B0001;
	Chest.Name = TEXT("Chest");
	Chest.Saved = 1765000090;
	Chest.Items.Add(MakeItem(0x80002000, TEXT("Steel Breastplate"), 2, EPlace::Storage));
	C.Storages.Add(Chest);

	TestTrue(TEXT("written"), Store::Save(C));
	const FString Path = Store::PathOf(TEXT("ace-test"), TEXT("Gvbz"));
	TestTrue(TEXT("file in Root/<server>/<character>.json"), Path.EndsWith(TEXT("/ace-test/Gvbz.json")) && IFileManager::Get().FileExists(*Path));
	FString Text;
	FFileHelper::LoadFileToString(Text, *Path);
	// Plan 56: version 2 (the nether protection, the enchantment words and marks).
	TestTrue(TEXT("the version number at the top"), Text.StartsWith(TEXT("{\"version\":2,")));

	FCharacter Back;
	FString Error;
	TestTrue(TEXT("read back"), Store::Load(TEXT("ace-test"), TEXT("Gvbz"), Back, Error));
	TestEqual(TEXT("server, name, time"), Back.Server + Back.Name + LexToString(Back.Updated), FString(TEXT("ace-testGvbz1765000100")));
	TestEqual(TEXT("items and storage"), Back.ItemCount(), 3);
	const FItem* R = Back.FindItem(0x80001234);
	TestTrue(TEXT("the ring back"), R != nullptr);
	if (R)
	{
		TestTrue(TEXT("id as unsigned and back"), R->Guid == int32(0x80001234));
		TestEqual(TEXT("place worn, slot"), int32(R->Place), int32(EPlace::Worn));
		TestEqual(TEXT("slot"), R->WornSlot, int64(0x200));
		TestEqual(TEXT("material, overlay"), R->Material * 1000 + (R->Overlay == 0x06005B0C), 21001);
		TestTrue(TEXT("wants details, appraised time"), R->bWantsDetails && R->Appraised == 1765000050);
		TestTrue(TEXT("details the same (int64 exact, strings with quotes and lines, spells in order with names, armor, ratings, weapon)"),
			R->Details.IsValid() && *R->Details == *MakeDetails());
	}
	const FItem* Sc = Back.FindItem(0x80001235);
	TestTrue(TEXT("a stack: its size, no details"), Sc && Sc->Stack == 37 && !Sc->HasDetails() && Sc->Container == 0x50000001);
	TestTrue(TEXT("storage under its name and id"), Back.Storages.Num() == 1 && Back.Storages[0].Name == TEXT("Chest")
		&& Back.Storages[0].Guid == 0x7A9B0001 && Back.Storages[0].Items.Num() == 1 && Back.Storages[0].Items[0].Place == EPlace::Storage);

	// Not the file's version, not JSON: refused with a reason.
	FCharacter Bad;
	TestFalse(TEXT("another version refused"), Store::FromJson(TEXT("{\"version\":99,\"server\":\"a\",\"character\":\"b\"}"), Bad, Error));
	TestTrue(TEXT("its reason"), Error.Contains(TEXT("version 99")));
	TestFalse(TEXT("not JSON refused"), Store::FromJson(TEXT("SQLite format 3"), Bad, Error));

	// Names a file cannot hold go in as %XX and read back.
	const FString Odd = TEXT("Odd: Name?/\\*% ");
	TestEqual(TEXT("encoded and back"), Store::Decode(Store::Encode(Odd)), Odd);
	TestFalse(TEXT("no character a file name cannot hold"), Store::Encode(Odd).Contains(TEXT(":")) || Store::Encode(Odd).Contains(TEXT("?")));

	// The interface: the saved characters, the logged-in one, the change counter, remove.
	FCharacter Other;
	Other.Server = TEXT("ace-test");
	Other.Name = TEXT("Mule One");
	Other.Items.Add(MakeItem(0x80003000, TEXT("Pyreal"), 7));
	Store::SaveInBackground(Other);
	Store::WaitForSaves();
	TestTrue(TEXT("saved on a worker"), Store::Exists(TEXT("ace-test"), TEXT("Mule One")));
	const uint64 R0 = Revision();
	SetSessionForTests(TEXT("ace-test"), TEXT("Gvbz"));
	TestTrue(TEXT("logging in counts as a change"), Revision() > R0);
	TestEqual(TEXT("saved characters of the server"), FString::Join(SavedCharacters(), TEXT(",")), FString(TEXT("Gvbz,Mule One")));
	FCharacter Got;
	TestTrue(TEXT("the logged-in one from memory"), GetCharacter(TEXT("Gvbz"), Got) && Got.ItemCount() == 3);
	TestTrue(TEXT("another from its file"), GetCharacter(TEXT("Mule One"), Got) && Got.Items.Num() == 1);
	FString Why;
	TestFalse(TEXT("the logged-in one is not removed"), RemoveCharacter(TEXT("Gvbz"), Why));
	const uint64 R1 = Revision();
	TestTrue(TEXT("another is removed"), RemoveCharacter(TEXT("Mule One"), Why));
	TestTrue(TEXT("its file gone, the counter up"), !Store::Exists(TEXT("ace-test"), TEXT("Mule One")) && Revision() == R1 + 1);
	TestFalse(TEXT("one not saved: not removed"), RemoveCharacter(TEXT("Nobody"), Why));
	TestEqual(TEXT("other servers' characters are not listed"), Store::Characters(TEXT("Conquest")).Num(), 0);
	return true;
}

namespace PersonalUIItemDbTests
{
	FLiveItem Live(int32 Guid, const TCHAR* Name, EPersonalObjectClass Class, EPlace Place = EPlace::Pack, int32 Container = 0x50000001)
	{
		FLiveItem L;
		L.Guid = Guid;
		L.Name = Name;
		L.Class = int32(Class);
		L.Wcid = 1000 + Guid % 1000;
		L.Icon = 0x06001000 + Guid % 100;
		L.Place = Place;
		L.Container = Place == EPlace::Pack ? Container : 0;
		L.WornSlot = Place == EPlace::Worn ? 0x2 : 0;
		return L;
	}
}

// Step 4: the collector on made-up inventories: added, removed, stack and place changes, packs and foci left out, a changed look, a split.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIItemDbCollectTest, "ACE.Personal.UI.ItemDb.Collect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIItemDbCollectTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIItemDbTests;
	using E = EPersonalObjectClass;

	// The plugin's rules for details.
	TestFalse(TEXT("a pack is not saved"), Collect::IsSaved(int32(E::Container)));
	TestFalse(TEXT("a focus is not saved"), Collect::IsSaved(int32(E::Foci)));
	TestTrue(TEXT("armor wants details"), Collect::NeedsDetails(Live(1, TEXT("Leather Cap"), E::Armor)));
	TestFalse(TEXT("salvage, components, food, money, notes, plants, Ust, bundles: none"),
		Collect::NeedsDetails(Live(2, TEXT("Salvage"), E::Salvage)) || Collect::NeedsDetails(Live(3, TEXT("Lead Scarab"), E::SpellComponent))
		|| Collect::NeedsDetails(Live(4, TEXT("Apple"), E::Food)) || Collect::NeedsDetails(Live(5, TEXT("Pyreal"), E::Money))
		|| Collect::NeedsDetails(Live(6, TEXT("Trade Note (250,000)"), E::TradeNote)) || Collect::NeedsDetails(Live(7, TEXT("Wheat"), E::Plant))
		|| Collect::NeedsDetails(Live(8, TEXT("Ust"), E::Ust)) || Collect::NeedsDetails(Live(9, TEXT("Bundle"), E::Bundle)));
	FLiveItem Aetheria = Live(10, TEXT("Blue Aetheria"), E::Misc);
	Aetheria.ValidSlots = 0x10000000;
	TestTrue(TEXT("aetheria (sigil slot) wants details"), Collect::NeedsDetails(Aetheria));
	FLiveItem Rare = Live(11, TEXT("Pearl of Spell Purging"), E::Gem);
	Rare.Underlay = 0x06005B0C;
	TestTrue(TEXT("a rare wants details"), Collect::NeedsDetails(Rare));
	FLiveItem RareFood = Live(12, TEXT("Rare Snack"), E::Food);
	RareFood.Underlay = 0x06005B0C;
	TestTrue(TEXT("a rare of a no-appraisal class still wants them"), Collect::NeedsDetails(RareFood));
	FLiveItem Arrows = Live(13, TEXT("Arrow"), E::MissileWeapon);
	Arrows.MaxStack = 250;
	TestFalse(TEXT("stacking ammunition: none"), Collect::NeedsDetails(Arrows));
	TestTrue(TEXT("a bow wants them"), Collect::NeedsDetails(Live(14, TEXT("Yumi"), E::MissileWeapon)));
	TestFalse(TEXT("a Misc item: none"), Collect::NeedsDetails(Live(15, TEXT("Hoary Robe Pattern"), E::Misc)));
	TestTrue(TEXT("a summoning essence, a Foolproof: wanted"), Collect::NeedsDetails(Live(16, TEXT("Swamp Essence"), E::Misc))
		&& Collect::NeedsDetails(Live(17, TEXT("Steel Foolproof"), E::Misc)));
	TestEqual(TEXT("material in front"), Collect::FullName(TEXT("Ring"), TEXT("Gold")), FString(TEXT("Gold Ring")));
	TestEqual(TEXT("not twice"), Collect::FullName(TEXT("Gold Ring"), TEXT("Gold")), FString(TEXT("Gold Ring")));

	// A first look: everything new, packs and foci left out.
	TArray<FItem> Items;
	TArray<FLiveItem> Inv = {
		Live(0x100, TEXT("Leather Cap"), E::Armor, EPlace::Worn),
		Live(0x101, TEXT("Lead Scarab"), E::SpellComponent),
		Live(0x102, TEXT("Yumi"), E::MissileWeapon),
		Live(0x103, TEXT("Pack"), E::Container),
		Live(0x104, TEXT("Foci of Enchantment"), E::Foci),
		Live(0x105, TEXT("Healing Kit"), E::HealingKit, EPlace::Pack, 0x50000099),
	};
	Inv[1].Stack = 50;
	Inv[1].MaxStack = 100;
	Inv[5].MaxStack = 10;
	Inv[5].Stack = 4;
	Collect::FResult R = Collect::Reconcile(Items, Inv, 1765000000);
	TestEqual(TEXT("first look: 4 added (no pack, no focus)"), R.Added * 10 + Items.Num(), 44);
	TestTrue(TEXT("worn first as read, in the worn place"), Items[0].Place == EPlace::Worn && Items[0].WornSlot == 0x2 && Items[0].Container == 0);
	TestTrue(TEXT("a side pack's item keeps its pack"), Items[3].Container == 0x50000099);
	TestTrue(TEXT("the wanted ones"), Items[0].bWantsDetails && !Items[1].bWantsDetails && Items[2].bWantsDetails && Items[3].bWantsDetails);

	// Nothing changed: nothing to save.
	R = Collect::Reconcile(Items, Inv, 1765000010);
	TestFalse(TEXT("the same again: no change"), R.Changed());
	TestEqual(TEXT("seen updated"), Items[0].Seen, int64(1765000010));

	// Details arrive for the bow and the kit; then the bow moves to a side pack, the stack shrinks, the cap is taken off.
	Items[2].Details = MakeShared<FDetails>();
	Items[2].Appraised = 1765000011;
	Items[3].Details = MakeShared<FDetails>();
	Inv[2].Container = 0x50000099;
	Inv[1].Stack = 49;
	Inv[0].Place = EPlace::Pack;
	Inv[0].Container = 0x50000001;
	R = Collect::Reconcile(Items, Inv, 1765000020);
	TestEqual(TEXT("three moved, nothing added or removed"), R.Moved * 100 + R.Added * 10 + R.Removed, 300);
	TestTrue(TEXT("the bow keeps its details, no appraisal"), Items[2].HasDetails() && !Items[2].NeedsAppraisal() && Items[2].Container == 0x50000099);
	TestTrue(TEXT("the stack size"), Items[1].Stack == 49);
	TestTrue(TEXT("the cap in the main pack now, no slot"), Items[0].Place == EPlace::Pack && Items[0].WornSlot == 0);

	// A changed look (renamed by an inscription tool, a new icon): appraised again, its old details kept until then.
	Inv[2].Name = TEXT("Yumi of Striking");
	R = Collect::Reconcile(Items, Inv, 1765000030);
	TestEqual(TEXT("one changed"), R.Stale, 1);
	TestTrue(TEXT("stale: wanted again, old details kept"), Items[2].bStale && Items[2].NeedsAppraisal() && Items[2].HasDetails());

	// A stack split: the new stack takes the kit's details, no appraisal.
	FLiveItem Split = Inv[5];
	Split.Guid = 0x106;
	Split.Stack = 1;
	Inv[5].Stack = 3;
	Inv.Add(Split);
	R = Collect::Reconcile(Items, Inv, 1765000040);
	TestEqual(TEXT("split: one added, its details copied"), R.Added * 10 + R.Copied, 11);
	const FItem* New = Items.FindByPredicate([](const FItem& It) { return It.Guid == 0x106; });
	TestTrue(TEXT("the new stack needs no appraisal"), New && New->HasDetails() && !New->NeedsAppraisal());

	// Items leave (dropped, given, sold).
	Inv.RemoveAt(1);
	Inv.RemoveAt(0);
	R = Collect::Reconcile(Items, Inv, 1765000050);
	TestEqual(TEXT("two removed"), R.Removed, 2);
	TestEqual(TEXT("three left"), Items.Num(), 3);

	// A thousand items, as the plugin's limit per character: read in one look.
	TArray<FLiveItem> Big;
	for (int32 I = 0; I < 1024; ++I)
	{
		Big.Add(Live(0x1000 + I, TEXT("Steel Breastplate"), E::Armor));
	}
	TArray<FItem> BigItems;
	const double Start = FPlatformTime::Seconds();
	R = Collect::Reconcile(BigItems, Big, 1765000060);
	R = Collect::Reconcile(BigItems, Big, 1765000061);
	const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
	AddInfo(FString::Printf(TEXT("1,024 items compared twice in %.2f ms"), Ms));
	TestTrue(TEXT("1,024 items kept"), BigItems.Num() == 1024 && !R.Changed());
	return true;
}

// Step 5: the queue: the classes that need none, worn first, one a second, the wait after another quiet appraisal, three tries, nothing
// while the option is off; the reply fills the details, opens no window (the quiet mark) and a repeat changes nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIItemDbQueueTest, "ACE.Personal.UI.ItemDb.Queue",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIItemDbQueueTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIItemDbTests;
	using E = EPersonalObjectClass;

	// The queue alone.
	{
		FQueue Q;
		const TArray<FQueue::FWanted> W = {{0x10, false}, {0x11, true}, {0x12, false}};
		TestEqual(TEXT("worn first"), Q.Next(W, 100.0, -1000.0, true), 0x11);
		TestEqual(TEXT("one at a time: nothing while it waits"), Q.Next(W, 100.5, -1000.0, true), 0);
		Q.Replied(0x11);
		TestEqual(TEXT("one a second: not before"), Q.Next({{0x10, false}, {0x12, false}}, 100.9, -1000.0, true), 0);
		TestEqual(TEXT("then the next in the store's order"), Q.Next({{0x10, false}, {0x12, false}}, 101.0, -1000.0, true), 0x10);
		Q.Replied(0x10);
		TestEqual(TEXT("another quiet appraisal out: wait"), Q.Next({{0x12, false}}, 102.5, 102.0, true), 0);
		TestEqual(TEXT("a second after it: goes"), Q.Next({{0x12, false}}, 103.0, 102.0, true), 0x12);
		// No reply: after AnswerSeconds the try is spent; three at most.
		TestEqual(TEXT("no reply: waits"), Q.Next({{0x12, false}}, 108.9, -1000.0, true), 0);
		TestEqual(TEXT("second try"), Q.Next({{0x12, false}}, 109.0, -1000.0, true), 0x12);
		TestEqual(TEXT("third try"), Q.Next({{0x12, false}}, 115.0, -1000.0, true), 0x12);
		TestEqual(TEXT("no fourth"), Q.Next({{0x12, false}}, 121.0, -1000.0, true), 0);
		TestTrue(TEXT("given up"), Q.GaveUp(0x12) && Q.Tries(0x12) == 3);
		Q.Forget(0x12);
		TestEqual(TEXT("a changed look: tries again"), Q.Next({{0x12, false}}, 130.0, -1000.0, true), 0x12);
		FQueue Off;
		TestEqual(TEXT("off: nothing"), Off.Next(W, 200.0, -1000.0, false), 0);
	}

	// With the store: the items that need none are never asked; the reply fills the details.
	FStoreScope Scope;
	PersonalUIFeatures::ResetForTests(true);
	ON_SCOPE_EXIT { PersonalUIFeatures::ResetForTests(false); };
	SetSessionForTests(TEXT("ace-test"), TEXT("Gvbz"));
	FCharacter* C = CurrentForTests();
	TArray<FLiveItem> Inv = {
		Live(0x200, TEXT("Pyreal"), E::Money),
		Live(0x201, TEXT("Lead Scarab"), E::SpellComponent),
		Live(0x202, TEXT("Steel Breastplate"), E::Armor),
		Live(0x203, TEXT("Gold Ring"), E::Jewelry, EPlace::Worn),
		Live(0x204, TEXT("Granite Salvage"), E::Salvage),
	};
	Collect::Reconcile(C->Items, Inv, 1765000000);
	TArray<int32> Sent;
	auto Send = [&Sent](int32 Guid) { Sent.Add(Guid); };
	StepForTests(1000.0, {}, Send);
	TestEqual(TEXT("the worn ring first"), Sent.Num() == 1 ? Sent[0] : 0, 0x203);
	TestTrue(TEXT("its reply is marked quiet: the own examine window does not open"), PersonalUIAuto::TakeQuietReply(0x203, 1000.2));
	FACEAppraisalInfo Info;
	Info.ObjectGuid = 0x203;
	Info.bSuccess = true;
	Info.IntProperties.Add(28, 0);
	Info.SpellIds = {2096};
	const uint64 R0 = Revision();
	TakeReplyForTests(Info);
	const FItem* Ring = C->FindItem(0x203);
	TestTrue(TEXT("the ring has its details"), Ring && Ring->HasDetails() && !Ring->NeedsAppraisal() && Ring->Details->Spells.Num() == 1);
	TestTrue(TEXT("a change"), Revision() > R0);
	const uint64 R1 = Revision();
	TakeReplyForTests(Info);
	TestEqual(TEXT("the same reply again: no change"), Revision(), R1);
	StepForTests(1000.5, {}, Send);
	TestEqual(TEXT("not before a second"), Sent.Num(), 1);
	StepForTests(1001.0, {0x999}, Send);
	TestEqual(TEXT("Ratings' appraisal of oneself out: the store waits"), Sent.Num(), 1);
	StepForTests(1001.9, {}, Send);
	TestEqual(TEXT("still within a second after it"), Sent.Num(), 1);
	StepForTests(1002.0, {}, Send);
	TestEqual(TEXT("then the breastplate"), Sent.Num() == 2 ? Sent[1] : 0, 0x202);
	// An answer that fails is not taken; a creature's is not either.
	Info.ObjectGuid = 0x202;
	Info.bSuccess = false;
	TakeReplyForTests(Info);
	TestFalse(TEXT("a failed reply leaves it without details"), C->FindItem(0x202)->HasDetails());
	// Nothing else is asked: money, components and salvage need none.
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::GlobalInventory, false, TEXT("test"));
	StepForTests(1020.0, {}, Send);
	TestEqual(TEXT("option off: nothing asked"), Sent.Num(), 2);
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::GlobalInventory, true, TEXT("test"));
	for (double T = 1030.0; T < 1100.0; T += 1.0)
	{
		StepForTests(T, {}, Send);
	}
	TestEqual(TEXT("the breastplate three times in all, nothing else"), Sent.FilterByPredicate([](int32 G) { return G == 0x202; }).Num(), 3);
	TestEqual(TEXT("no request for items that need none"), Sent.FilterByPredicate([](int32 G) { return G == 0x200 || G == 0x201 || G == 0x204; }).Num(), 0);
	SetSessionForTests(FString(), FString());
	return true;
}

// Step 6: storage: saved under its name and id, replaced on the next opening (details of items still there kept), appraised while open;
// corpses and vendors left out.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIItemDbStorageTest, "ACE.Personal.UI.ItemDb.Storage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIItemDbStorageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIItemDbTests;
	using E = EPersonalObjectClass;
	TestTrue(TEXT("a chest is saved"), Collect::IsStorage(int32(E::Container), false));
	TestFalse(TEXT("a corpse is not"), Collect::IsStorage(int32(E::Corpse), false));
	TestFalse(TEXT("a vendor is not"), Collect::IsStorage(int32(E::Vendor), true) || Collect::IsStorage(int32(E::Container), true));

	FStoreScope Scope;
	PersonalUIFeatures::ResetForTests(true);
	ON_SCOPE_EXIT { PersonalUIFeatures::ResetForTests(false); };
	SetSessionForTests(TEXT("ace-test"), TEXT("Gvbz"));
	FCharacter* C = CurrentForTests();
	TArray<FLiveItem> In = {Live(0x300, TEXT("Steel Breastplate"), E::Armor), Live(0x301, TEXT("Pyreal"), E::Money), Live(0x302, TEXT("Small Pack"), E::Container)};
	Collect::FResult R = Collect::SaveStorage(*C, 0x7A000001, TEXT("Chest"), In, 1765000000, true);
	TestTrue(TEXT("saved: two items, no pack"), R.Changed() && C->Storages.Num() == 1 && C->Storages[0].Items.Num() == 2);
	TestTrue(TEXT("under its name and id, the place storage"), C->Storages[0].Name == TEXT("Chest") && C->Storages[0].Guid == 0x7A000001
		&& C->Storages[0].Items[0].Place == EPlace::Storage && C->Storages[0].Saved == 1765000000);
	TestTrue(TEXT("not in the character's own items"), C->Items.IsEmpty());

	// Appraised while open, after the character's own items.
	TArray<int32> Sent;
	SetOpenStorageForTests(0x7A000001);
	StepForTests(1000.0, {}, [&Sent](int32 G) { Sent.Add(G); });
	TestEqual(TEXT("the breastplate in the chest is appraised"), Sent.Num() == 1 ? Sent[0] : 0, 0x300);
	FACEAppraisalInfo Info;
	Info.ObjectGuid = 0x300;
	Info.bSuccess = true;
	Info.IntProperties.Add(28, 300);
	TakeReplyForTests(Info);
	TestTrue(TEXT("its details saved in the storage"), C->Storages[0].Items[0].HasDetails());
	SetOpenStorageForTests(0);
	StepForTests(1010.0, {}, [&Sent](int32 G) { Sent.Add(G); });
	TestEqual(TEXT("closed: nothing more asked for it"), Sent.Num(), 1);

	// Opened again: replaced; the pyreal taken out, a ring put in; the breastplate keeps its details.
	TArray<FLiveItem> Again = {Live(0x300, TEXT("Steel Breastplate"), E::Armor), Live(0x303, TEXT("Gold Ring"), E::Jewelry)};
	R = Collect::SaveStorage(*C, 0x7A000001, TEXT("Chest"), Again, 1765000100, true);
	TestEqual(TEXT("replaced: one added, one removed"), R.Added * 10 + R.Removed, 11);
	TestTrue(TEXT("still one storage, its new time"), C->Storages.Num() == 1 && C->Storages[0].Saved == 1765000100);
	TestTrue(TEXT("the breastplate kept its details"), C->FindStorage(0x7A000001)->Items[0].HasDetails());
	R = Collect::SaveStorage(*C, 0x7A000001, TEXT("Chest"), Again, 1765000200, true);
	TestTrue(TEXT("an opening with nothing changed is still saved (its time)"), R.Changed() && C->Storages[0].Saved == 1765000200);
	R = Collect::SaveStorage(*C, 0x7A000001, TEXT("Chest"), Again, 1765000210, false);
	TestFalse(TEXT("the same contents while open: no change"), R.Changed());

	// A second storage is its own entry; both written and read back.
	Collect::SaveStorage(*C, 0x7A000002, TEXT("Storage"), {Live(0x304, TEXT("Lead Scarab"), E::SpellComponent)}, 1765000300, true);
	TestTrue(TEXT("written"), Store::Save(*C));
	FCharacter Back;
	FString Error;
	TestTrue(TEXT("read back with both storages"), Store::Load(TEXT("ace-test"), TEXT("Gvbz"), Back, Error) && Back.Storages.Num() == 2
		&& Back.ItemCount() == 3);
	SetSessionForTests(FString(), FString());
	return true;
}

// Plan 43, 2026-12-09: Search Containers While Open saves and appraises only the house storage of the character's own house. The
// session's part comes from stand-ins: each container's and item's description as the server sends it (PublicWeenieDesc, read by
// the client's own parser; the house owner as ACE.Server WorldObject_Networking.cs 163 writes it) and the containers' contents.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIItemDbHouseStorageTest, "ACE.Personal.UI.ItemDb.HouseStorage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIItemDbHouseStorageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIItemDbTests;
	using E = EPersonalObjectClass;
	constexpr int32 Me = 0x50000001;
	constexpr int32 Other = 0x50000002;
	constexpr int32 Storage = Collect::HouseStorageClassId;

	// The rule by itself.
	TestTrue(TEXT("own house storage"), Collect::IsOwnHouseStorage(int32(E::Container), false, Storage, Me, Me));
	TestFalse(TEXT("a chest in the world"), Collect::IsOwnHouseStorage(int32(E::Container), false, 143, 0, Me));
	TestFalse(TEXT("another player's storage"), Collect::IsOwnHouseStorage(int32(E::Container), false, Storage, Other, Me));
	TestFalse(TEXT("an unowned house's storage"), Collect::IsOwnHouseStorage(int32(E::Container), false, Storage, 0, Me));
	TestFalse(TEXT("no character known"), Collect::IsOwnHouseStorage(int32(E::Container), false, Storage, 0, 0));
	TestFalse(TEXT("a corpse"), Collect::IsOwnHouseStorage(int32(E::Corpse), false, Storage, Me, Me));
	TestFalse(TEXT("a vendor"), Collect::IsOwnHouseStorage(int32(E::Container), true, Storage, Me, Me));

	TMap<int32, FACEWorldObject> Objects;
	TMap<int32, TArray<FACEContainerItemRef>> Contents;
	// One object's description as the server sends it, read by the client's parser; In: the container it is in (0: the world).
	auto Describe = [&](int32 Guid, const FString& Name, int32 Wcid, int32 ItemType, int32 DescFlags, int32 Owner, int32 In)
	{
		FACEBinaryWriter W;
		W.WriteUInt32(uint32(Guid));
		W.WriteUInt32(Owner ? 0x02000000u : 0u);
		W.WriteString16L(Name);
		W.WriteUInt16(uint16(Wcid));
		W.WriteUInt16(0x1234);
		W.WriteUInt32(uint32(ItemType));
		W.WriteUInt32(uint32(DescFlags));
		W.Align();
		if (Owner)
		{
			W.WriteUInt32(uint32(Owner));
		}
		FACEBinaryReader Reader(W.GetData());
		FACEDecodedObject D;
		TestTrue(FString::Printf(TEXT("%s 0x%08X described"), *Name, uint32(Guid)), FACEObjectCreateParser::ParseGameDataOnly(Reader, D)
			&& D.HouseOwnerId == Owner && D.WeenieClassId == Wcid);
		FACEWorldObject& O = Objects.Add(D.Guid);
		O.Guid = D.Guid;
		O.Name = D.Name;
		O.WeenieClassId = D.WeenieClassId;
		O.IconId = D.IconId;
		O.ItemType = D.ItemType;
		O.ObjectDescriptionFlags = D.ObjectDescriptionFlags;
		O.HouseOwnerId = D.HouseOwnerId;
		O.ContainerId = In;
		if (In)
		{
			FACEContainerItemRef Ref;
			Ref.ItemGuid = Guid;
			Contents.FindOrAdd(In).Add(Ref);
		}
	};
	constexpr int32 Own = 0x7B000001, Chest = 0x7B000002, Others = 0x7B000003, Corpse = 0x7B000004, Unowned = 0x7B000005;
	Describe(Own, TEXT("Storage"), Storage, ACEItemType::Container, 0, Me, 0);
	Describe(Chest, TEXT("Chest"), 143, ACEItemType::Container, 0, 0, 0);
	Describe(Others, TEXT("Storage"), Storage, ACEItemType::Container, 0, Other, 0);
	Describe(Corpse, TEXT("Corpse of Drudge Skulker"), 21, ACEItemType::Container, ACEObjectDescFlag::Corpse, 0, 0);
	Describe(Unowned, TEXT("Storage"), Storage, ACEItemType::Container, 0, 0, 0);
	for (const int32 Box : {Own, Chest, Others, Corpse, Unowned})
	{
		Describe(Box + 0x100, TEXT("Ring"), 297, ACEItemType::Jewelry, 0, 0, Box);
	}

	FStoreScope Scope;
	PersonalUIFeatures::ResetForTests(true);
	PersonalUIGlobalInventory::ResetForTests(true);
	ON_SCOPE_EXIT
	{
		PersonalUIGlobalInventory::ResetForTests(false);
		PersonalUIFeatures::ResetForTests(false);
	};
	SetSessionForTests(TEXT("ace-test"), TEXT("+Gvbz"));
	FCharacter* C = CurrentForTests();
	TArray<int32> Sent;
	auto Send = [&Sent](int32 G) { Sent.Add(G); };
	double Now = 1000.0;
	// Open, looked at as the tick does past the 3 s wait for descriptions, its items' appraisals asked for, then closed.
	auto Open = [&](int32 Box)
	{
		for (int32 I = 0; I < 5; ++I, Now += 1.0)
		{
			WatchStorageForTests(Box, Me, Objects, Contents, Now);
			StepForTests(Now, {}, Send);
		}
		WatchStorageForTests(0, Me, Objects, Contents, Now);
	};

	// A chest in the world, another player's storage, a corpse, an unowned house's storage: nothing saved or appraised.
	for (const int32 Box : {Chest, Others, Corpse, Unowned})
	{
		Open(Box);
		TestTrue(FString::Printf(TEXT("0x%08X: not saved"), uint32(Box)), C->Storages.IsEmpty());
		TestEqual(FString::Printf(TEXT("0x%08X: its ring not appraised"), uint32(Box)), Sent.Num(), 0);
	}

	// The character's own house storage: saved under its name and id, its ring appraised while it stays open.
	WatchStorageForTests(Own, Me, Objects, Contents, Now);
	TestTrue(TEXT("own house storage saved"), C->Storages.Num() == 1 && C->Storages[0].Guid == Own && C->Storages[0].Name == TEXT("Storage")
		&& C->Storages[0].Items.Num() == 1 && C->Storages[0].Items[0].Guid == Own + 0x100);
	StepForTests(Now, {}, Send);
	TestEqual(TEXT("its ring appraised"), Sent.Num() == 1 ? Sent[0] : 0, Own + 0x100);
	FACEAppraisalInfo Info;
	Info.ObjectGuid = Own + 0x100;
	Info.bSuccess = true;
	Info.IntProperties.Add(28, 1);
	TakeReplyForTests(Info);
	TestTrue(TEXT("its details saved"), C->Storages[0].Items[0].HasDetails());
	const int64 SavedAt = C->Storages[0].Saved;
	WatchStorageForTests(0, Me, Objects, Contents, Now);

	// The option off: another ring put in, the storage opened again: nothing of it saved or appraised; what was saved stays.
	PersonalUIGlobalInventory::SetSearchContainers(false, TEXT("test"));
	SetUnixNowForTests(1765000500);
	Describe(Own + 0x101, TEXT("Ring"), 297, ACEItemType::Jewelry, 0, 0, Own);
	Sent.Reset();
	Open(Own);
	TestTrue(TEXT("option off: the storage as it was"), C->Storages.Num() == 1 && C->Storages[0].Items.Num() == 1 && C->Storages[0].Saved == SavedAt);
	TestEqual(TEXT("option off: nothing appraised"), Sent.Num(), 0);

	// On again: the new ring saved and appraised.
	PersonalUIGlobalInventory::SetSearchContainers(true, TEXT("test"));
	Open(Own);
	TestTrue(TEXT("on again: both rings"), C->Storages.Num() == 1 && C->Storages[0].Items.Num() == 2);
	TestTrue(TEXT("on again: the new ring appraised"), Sent.Contains(Own + 0x101) && !Sent.Contains(Own + 0x100));
	SetSessionForTests(FString(), FString());
	return true;
}

namespace PersonalUIItemDbTests
{
	using PersonalUIItemDbSqlite::FValue;

	FValue VInt(int64 X) { FValue V; V.Type = FValue::EType::Int; V.Int = X; return V; }
	FValue VFloat(double X) { FValue V; V.Type = FValue::EType::Float; V.Float = X; return V; }
	FValue VText(const FString& X) { FValue V; V.Type = FValue::EType::Text; V.Text = X; return V; }
	FValue VBlob(const TArray<uint8>& X) { FValue V; V.Type = FValue::EType::Blob; V.Blob = X; return V; }
	FValue VNull() { return FValue(); }

	/** A SQLite file made by the test: tables as b-trees of leaf pages under interior pages, overflow pages for big records. */
	struct FDbWriter
	{
		int32 PageSize = 512;
		TArray<TArray<uint8>> Pages;

		static void Varint(TArray<uint8>& Out, uint64 V)
		{
			if (V & 0xFF00000000000000ull)
			{
				uint8 B[9];
				B[8] = uint8(V);
				V >>= 8;
				for (int32 I = 7; I >= 0; --I) { B[I] = uint8((V & 0x7F) | 0x80); V >>= 7; }
				Out.Append(B, 9);
				return;
			}
			uint8 B[9];
			int32 N = 0;
			do { B[N++] = uint8(V & 0x7F); V >>= 7; } while (V);
			for (int32 I = N - 1; I >= 0; --I) Out.Add(B[I] | (I > 0 ? 0x80 : 0));
		}

		static TArray<uint8> Record(const TArray<FValue>& Values)
		{
			TArray<uint8> Types, Body;
			for (const FValue& V : Values)
			{
				switch (V.Type)
				{
				case FValue::EType::Null: Varint(Types, 0); break;
				case FValue::EType::Int:
				{
					if (V.Int == 0) { Varint(Types, 8); break; }
					if (V.Int == 1) { Varint(Types, 9); break; }
					const int64 X = V.Int;
					const int32 Size = (X >= -128 && X < 128) ? 1 : (X >= -32768 && X < 32768) ? 2 : (X >= -8388608 && X < 8388608) ? 3
						: (X >= MIN_int32 && X <= MAX_int32) ? 4 : (X >= -(1LL << 47) && X < (1LL << 47)) ? 6 : 8;
					Varint(Types, Size == 1 ? 1 : Size == 2 ? 2 : Size == 3 ? 3 : Size == 4 ? 4 : Size == 6 ? 5 : 6);
					for (int32 I = Size - 1; I >= 0; --I) Body.Add(uint8(uint64(X) >> (8 * I)));
					break;
				}
				case FValue::EType::Float:
				{
					Varint(Types, 7);
					uint64 X;
					FMemory::Memcpy(&X, &V.Float, 8);
					for (int32 I = 7; I >= 0; --I) Body.Add(uint8(X >> (8 * I)));
					break;
				}
				case FValue::EType::Text:
				{
					const FTCHARToUTF8 U(*V.Text);
					Varint(Types, 13 + 2 * uint64(U.Length()));
					Body.Append(reinterpret_cast<const uint8*>(U.Get()), U.Length());
					break;
				}
				case FValue::EType::Blob: Varint(Types, 12 + 2 * uint64(V.Blob.Num())); Body.Append(V.Blob); break;
				}
			}
			TArray<uint8> Out;
			Varint(Out, Types.Num() + 1);
			check(Out.Num() == 1);
			Out.Append(Types);
			Out.Append(Body);
			return Out;
		}

		int32 NewPage()
		{
			Pages.AddZeroed_GetRef().SetNumZeroed(PageSize);
			return Pages.Num();
		}

		/** One leaf cell (payload size, rowid, the local part, the first overflow page). */
		TArray<uint8> LeafCell(int64 RowId, const TArray<uint8>& Payload)
		{
			TArray<uint8> Cell;
			Varint(Cell, Payload.Num());
			Varint(Cell, RowId);
			const int64 U = PageSize, X = U - 35, P = Payload.Num();
			int64 Local = P;
			if (P > X)
			{
				const int64 M = ((U - 12) * 32 / 255) - 23;
				const int64 K = M + ((P - M) % (U - 4));
				Local = K <= X ? K : M;
			}
			Cell.Append(Payload.GetData(), int32(Local));
			if (Local < P)
			{
				// The overflow chain: each page the next page's number, then U - 4 bytes.
				int64 Got = Local;
				int32 First = 0, Prev = 0;
				while (Got < P)
				{
					const int32 Page = NewPage();
					if (Prev) { TArray<uint8>& Pp = Pages[Prev - 1]; Pp[0] = uint8(Page >> 24); Pp[1] = uint8(Page >> 16); Pp[2] = uint8(Page >> 8); Pp[3] = uint8(Page); }
					else First = Page;
					const int64 N = FMath::Min(P - Got, U - 4);
					FMemory::Memcpy(Pages[Page - 1].GetData() + 4, Payload.GetData() + Got, N);
					Got += N;
					Prev = Page;
				}
				Cell.Add(uint8(First >> 24)); Cell.Add(uint8(First >> 16)); Cell.Add(uint8(First >> 8)); Cell.Add(uint8(First));
			}
			return Cell;
		}

		void WritePage(int32 Page, uint8 Type, const TArray<TArray<uint8>>& Cells, int32 RightMost)
		{
			TArray<uint8>& P = Pages[Page - 1];
			const int32 H = Page == 1 ? 100 : 0;
			const int32 HeaderSize = Type == 0x05 ? 12 : 8;
			int32 End = PageSize;
			P[H] = Type;
			P[H + 3] = uint8(Cells.Num() >> 8); P[H + 4] = uint8(Cells.Num());
			for (int32 I = 0; I < Cells.Num(); ++I)
			{
				End -= Cells[I].Num();
				check(End >= H + HeaderSize + 2 * Cells.Num());
				FMemory::Memcpy(P.GetData() + End, Cells[I].GetData(), Cells[I].Num());
				P[H + HeaderSize + 2 * I] = uint8(End >> 8); P[H + HeaderSize + 2 * I + 1] = uint8(End);
			}
			P[H + 5] = uint8(End >> 8); P[H + 6] = uint8(End);
			if (Type == 0x05) { P[H + 8] = uint8(RightMost >> 24); P[H + 9] = uint8(RightMost >> 16); P[H + 10] = uint8(RightMost >> 8); P[H + 11] = uint8(RightMost); }
		}

		/** A table's rows as leaves under interior pages (as many levels as needed); its root page. Root: the page to use as root (1: the schema). */
		int32 Table(const TArray<TPair<int64, TArray<FValue>>>& Rows, int32 Root = 0)
		{
			struct FChild { int32 Page; int64 Key; };
			// The rows into leaves, each as full as it goes (room for page 1's file header on every one).
			const int32 Room = PageSize - 8 - 100;
			TArray<TArray<TArray<uint8>>> Leaves;
			TArray<int64> LeafKeys;
			int32 Used = 0;
			for (const TPair<int64, TArray<FValue>>& R : Rows)
			{
				TArray<uint8> Cell = LeafCell(R.Key, Record(R.Value));
				if (Leaves.IsEmpty() || Used + Cell.Num() + 2 > Room)
				{
					Leaves.AddDefaulted();
					LeafKeys.Add(0);
					Used = 0;
				}
				Used += Cell.Num() + 2;
				Leaves.Last().Add(MoveTemp(Cell));
				LeafKeys.Last() = R.Key;
			}
			if (Leaves.IsEmpty())
			{
				Leaves.AddDefaulted();
				LeafKeys.Add(0);
			}
			if (Leaves.Num() == 1)
			{
				const int32 Page = Root != 0 ? Root : NewPage();
				WritePage(Page, 0x0D, Leaves[0], 0);
				return Page;
			}
			TArray<FChild> Level;
			for (int32 I = 0; I < Leaves.Num(); ++I)
			{
				const int32 Page = NewPage();
				WritePage(Page, 0x0D, Leaves[I], 0);
				Level.Add({Page, LeafKeys[I]});
			}
			while (Level.Num() > 1)
			{
				// Interior pages: a cell per child but the last, which is the right-most pointer.
				TArray<FChild> Up;
				int32 At = 0;
				while (At < Level.Num())
				{
					TArray<TArray<uint8>> In;
					int32 Size = 0;
					while (At < Level.Num() - 1 && Size + 15 < PageSize - 12 - (Root == 1 ? 100 : 0) && In.Num() < 30)
					{
						TArray<uint8> C;
						C.Add(uint8(Level[At].Page >> 24)); C.Add(uint8(Level[At].Page >> 16)); C.Add(uint8(Level[At].Page >> 8)); C.Add(uint8(Level[At].Page));
						Varint(C, Level[At].Key);
						Size += C.Num() + 2;
						In.Add(MoveTemp(C));
						++At;
					}
					const FChild Right = Level[At++];
					const int32 Page = (Root != 0 && Up.IsEmpty() && At >= Level.Num()) ? Root : NewPage();
					WritePage(Page, 0x05, In, Right.Page);
					Up.Add({Page, Right.Key});
				}
				Level = MoveTemp(Up);
			}
			return Level[0].Page;
		}

		TArray<uint8> Bytes()
		{
			TArray<uint8> Out;
			for (const TArray<uint8>& P : Pages) Out.Append(P);
			static const char Magic[] = "SQLite format 3";
			FMemory::Memcpy(Out.GetData(), Magic, 16);
			Out[16] = uint8(PageSize >> 8); Out[17] = uint8(PageSize);
			Out[18] = 1; Out[19] = 1; Out[21] = 64; Out[22] = 32; Out[23] = 32;
			const int32 N = Pages.Num();
			Out[28] = uint8(N >> 24); Out[29] = uint8(N >> 16); Out[30] = uint8(N >> 8); Out[31] = uint8(N);
			Out[59] = 1;
			return Out;
		}

		/** A database: page 1 the schema, then each table. */
		TArray<uint8> Make(const TArray<TTuple<FString, FString, TArray<TPair<int64, TArray<FValue>>>>>& Tables)
		{
			Pages.Reset();
			NewPage();
			TArray<TPair<int64, TArray<FValue>>> Schema;
			int64 Row = 1;
			for (const auto& T : Tables)
			{
				const int32 Root = Table(T.Get<2>());
				Schema.Add(MakeTuple(Row++, TArray<FValue>{VText(TEXT("table")), VText(T.Get<0>()), VText(T.Get<0>()), VInt(Root), VText(T.Get<1>())}));
			}
			Table(Schema, 1);
			return Bytes();
		}
	};

	/** Decal's SerializedData, as Virindi writes it (little-endian). */
	struct FSerial
	{
		TArray<TPair<uint32, int32>> Ints;
		TArray<TPair<uint32, FString>> Strings;
		TArray<TPair<uint32, bool>> Bools;
		TArray<TPair<uint32, double>> Doubles;
		TArray<TPair<uint32, int64>> Int64s;
		TArray<int32> Spells;
		int32 Tail = -1;

		static void I32(TArray<uint8>& O, int32 X) { for (int32 I = 0; I < 4; ++I) O.Add(uint8(uint32(X) >> (8 * I))); }
		static void I64(TArray<uint8>& O, int64 X) { for (int32 I = 0; I < 8; ++I) O.Add(uint8(uint64(X) >> (8 * I))); }
		TArray<uint8> Bytes() const
		{
			TArray<uint8> O;
			I32(O, Ints.Num()); for (const auto& P : Ints) { I32(O, int32(P.Key)); I32(O, P.Value); }
			I32(O, Strings.Num());
			for (const auto& P : Strings)
			{
				I32(O, int32(P.Key));
				const FTCHARToUTF8 U(*P.Value);
				uint32 Len = U.Length();
				do { O.Add(uint8((Len & 0x7F) | (Len > 0x7F ? 0x80 : 0))); Len >>= 7; } while (Len);
				O.Append(reinterpret_cast<const uint8*>(U.Get()), U.Length());
			}
			I32(O, Bools.Num()); for (const auto& P : Bools) { I32(O, int32(P.Key)); O.Add(P.Value ? 1 : 0); }
			I32(O, Doubles.Num()); for (const auto& P : Doubles) { I32(O, int32(P.Key)); int64 X; FMemory::Memcpy(&X, &P.Value, 8); I64(O, X); }
			I32(O, Int64s.Num()); for (const auto& P : Int64s) { I32(O, int32(P.Key)); I64(O, P.Value); }
			I32(O, Spells.Num()); for (const int32 S : Spells) I32(O, S);
			I32(O, Tail);
			return O;
		}
	};

	const TCHAR* ObjectDataSql = TEXT("CREATE TABLE ObjectData (ObjectID INTEGER NOT NULL, ObjectName TEXT, ObjectClass INTEGER, OwnerServer TEXT, ")
		TEXT("OwnerCharName TEXT, SerializedData BLOB, PRIMARY KEY (ObjectID, OwnerServer))");

	TArray<FValue> ObjectRow(uint32 Id, const TCHAR* Name, int32 Class, const TCHAR* Server, const TCHAR* Char, const FSerial& Data)
	{
		return {VInt(Id), VText(Name), VInt(Class), VText(Server), VText(Char), VBlob(Data.Bytes())};
	}
}

// Step 7: the SQLite reader on a small .db made here (an interior page, an overflow page, a record of each type), the conversion on
// excerpts, the import's choice of characters and its chat line; a file that is not SQLite and one with no ObjectData refused with a line.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIItemDbImportTest, "ACE.Personal.UI.ItemDb.Import",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIItemDbImportTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIItemDbTests;
	using namespace PersonalUIItemDbImport;
	using PersonalUIItemDbSqlite::FReader;

	// The ring, worn, gold, a use spell and two spells (one twice), the swapped pair, icons without their 0x06.
	FSerial Ring;
	Ring.Ints = {{10, 0x00040000}, {KeyContainer, int32(0x50000001)}, {131, 21}, {KeyIcon, 0x1234}, {KeyOverlay, 0x0222}, {KeySwapA, 7}, {KeySwapB, 9},
		{KeyStack, 1}, {5, 50}};
	Ring.Strings = {{1, TEXT("Ring")}, {7, TEXT("For Gvbz ü")}};
	Ring.Bools = {{100, true}};
	Ring.Doubles = {{5, 0.75}};
	Ring.Int64s = {{1, 9000000000LL}};
	Ring.Spells = {2096, 1483, 2096, 300};
	Ring.Tail = 1483;
	// A big item: its record runs into overflow pages.
	FSerial Big;
	Big.Ints = {{KeyContainer, int32(0x50000002)}, {KeyStack, 25}};
	Big.Strings = {{16, FString::ChrN(1500, TEXT('x'))}};
	FSerial Plain;
	Plain.Ints = {{KeyContainer, int32(0x50000001)}};

	const TArray<FValue> TypesRow = {VNull(), VNull(), VInt(0), VInt(1), VInt(100), VInt(-300), VInt(70000), VInt(-2000000000), VInt(1LL << 40),
		VInt(-(1LL << 60)), VFloat(3.5), VText(TEXT("text ü")), VBlob({1, 2, 3})};
	TArray<TPair<int64, TArray<FValue>>> Objects = {
		{1, ObjectRow(0x80001001, TEXT("Ring"), 4, TEXT("ace-test"), TEXT("Mule One"), Ring)},
		{2, ObjectRow(0x80001002, TEXT("Steel Breastplate"), 2, TEXT("ace-test"), TEXT("Mule One"), Big)},
		{3, ObjectRow(0x80001003, TEXT("Pack"), 10, TEXT("ace-test"), TEXT("Mule One"), Plain)},
		{4, ObjectRow(0x80001004, TEXT("Yumi"), 9, TEXT("ACE-TEST"), TEXT("Gvbz"), Plain)},
		{5, ObjectRow(0x80001005, TEXT("Pyreal"), 7, TEXT("ace-test"), TEXT("Saved Mule"), Plain)},
		{6, ObjectRow(0x80001006, TEXT("Yumi"), 9, TEXT("Conquest"), TEXT("Other"), Plain)},
		{7, ObjectRow(0x80001007, TEXT("Yumi"), 9, TEXT("Conquest"), TEXT("Another"), Plain)},
		{8, ObjectRow(0x80001008, TEXT("Lead Scarab"), 12, TEXT("ace-test"), TEXT("Mule Two"), Plain)},
	};
	FDbWriter W;
	const TArray<uint8> Db = W.Make({
		MakeTuple(FString(TEXT("ObjectData")), FString(ObjectDataSql), Objects),
		MakeTuple(FString(TEXT("Types")), FString(TEXT("CREATE TABLE [Types] (\"Id\" INTEGER PRIMARY KEY, a, b, c, d, e, f, g, h, i, j, k, l)")),
			TArray<TPair<int64, TArray<FValue>>>{{42, TypesRow}}),
	});

	// The reader.
	FReader Reader;
	FString Error;
	TestTrue(TEXT("opened"), Reader.Open(Db, Error));
	TestTrue(TEXT("its tables"), Reader.HasTable(TEXT("ObjectData")) && Reader.HasTable(TEXT("Types")));
	TestEqual(TEXT("columns from CREATE TABLE (the key constraint left out)"), FString::Join(Reader.Columns(TEXT("ObjectData")), TEXT(",")),
		FString(TEXT("ObjectID,ObjectName,ObjectClass,OwnerServer,OwnerCharName,SerializedData")));
	TestTrue(TEXT("the file has an interior page"), W.Pages.ContainsByPredicate([](const TArray<uint8>& P) { return P[0] == 0x05; }));
	TArray<int64> RowIds;
	int32 BigLen = 0;
	TestTrue(TEXT("ObjectData read"), Reader.ReadTable(TEXT("ObjectData"), [&](int64 RowId, const TArray<FValue>& V)
	{
		RowIds.Add(RowId);
		if (RowId == 2) BigLen = V[5].Blob.Num();
	}, Error));
	TestEqual(TEXT("every row, in order"), RowIds, TArray<int64>{1, 2, 3, 4, 5, 6, 7, 8});
	TestTrue(TEXT("the record across overflow pages whole"), BigLen == Big.Bytes().Num() && BigLen > W.PageSize);
	TArray<FValue> Types;
	Reader.ReadTable(TEXT("Types"), [&Types](int64, const TArray<FValue>& V) { Types = V; }, Error);
	TestTrue(TEXT("a record of each type: 13 values"), Types.Num() == 13);
	if (Types.Num() == 13)
	{
		TestTrue(TEXT("INTEGER PRIMARY KEY is the rowid"), Types[0].Type == FValue::EType::Int && Types[0].Int == 42);
		TestTrue(TEXT("null"), Types[1].IsNull());
		TestTrue(TEXT("0 and 1 (types 8, 9)"), Types[2].Int == 0 && Types[3].Int == 1);
		TestTrue(TEXT("1, 2, 3, 4, 6 and 8 byte integers, signed"), Types[4].Int == 100 && Types[5].Int == -300 && Types[6].Int == 70000
			&& Types[7].Int == -2000000000 && Types[8].Int == (1LL << 40) && Types[9].Int == -(1LL << 60));
		TestTrue(TEXT("float"), Types[10].Type == FValue::EType::Float && Types[10].Float == 3.5);
		TestTrue(TEXT("text in UTF-8"), Types[11].Text == TEXT("text ü"));
		TestTrue(TEXT("blob"), Types[12].Blob == TArray<uint8>({1, 2, 3}));
	}

	// The conversion on an excerpt.
	FDecoded D;
	TestTrue(TEXT("decoded"), Decode(Ring.Bytes(), D));
	TestTrue(TEXT("every part"), D.Ints.Num() == 9 && D.Strings.FindRef(7) == TEXT("For Gvbz ü") && D.Bools.FindRef(100) && D.Floats.FindRef(5) == 0.75
		&& D.Int64s.FindRef(1) == 9000000000LL && D.Spells.Num() == 4 && D.UseSpell == 1483);
	const FItem It = Convert(0x80001001, TEXT("Ring"), 4, D, [](int32 M) { return M == 21 ? FString(TEXT("Gold")) : FString(); }, 1765000000);
	TestEqual(TEXT("the material in front"), It.Name, FString(TEXT("Gold Ring")));
	TestTrue(TEXT("worn in its slot (int 10), no pack"), It.Place == EPlace::Worn && It.WornSlot == 0x00040000 && It.Container == 0);
	TestTrue(TEXT("the wielder and slot keys as the plugin writes them"), It.Details->Ints.FindRef(KeyWielder) == int32(0x50000001)
		&& It.Details->Ints.FindRef(KeyWieldSlot) == 0x00040000 && It.Details->Ints.FindRef(KeyContainer) == 0);
	TestTrue(TEXT("the two keys swapped"), It.Details->Ints.FindRef(KeySwapA) == 9 && It.Details->Ints.FindRef(KeySwapB) == 7);
	TestEqual(TEXT("use spell first, then the others in order, once each"), It.Details->Spells, TArray<int32>{1483, 300, 2096});
	TestTrue(TEXT("icons with 0x06000000"), It.Icon == 0x06001234 && It.Overlay == 0x06000222 && It.Underlay == 0);
	TestTrue(TEXT("details as appraised, the inscription"), It.HasDetails() && It.bWantsDetails && It.Details->Inscription == TEXT("For Gvbz ü"));
	FDecoded Short;
	TArray<uint8> Cut = Ring.Bytes();
	Cut.SetNum(30);
	TestFalse(TEXT("data that ends early is refused"), Decode(Cut, Short));

	// The import: this server only (without case), the logged-in and saved characters skipped, packs left out.
	FOptions O;
	O.Server = TEXT("ace-test");
	O.LoggedIn = TEXT("Gvbz");
	O.Saved = {TEXT("Saved Mule")};
	O.MaterialName = [](int32 M) { return M == 21 ? FString(TEXT("Gold")) : FString(); };
	O.Now = 1765000000;
	FResult R = Read(Db, O);
	TestTrue(TEXT("read"), R.bOk);
	TestEqual(TEXT("two characters imported"), R.Characters.Num(), 2);
	TestEqual(TEXT("three items (no pack)"), R.Items, 3);
	TestEqual(TEXT("the logged-in and the saved one skipped"), FString::Join(R.Skipped, TEXT(",")), FString(TEXT("Gvbz,Saved Mule")));
	TestTrue(TEXT("every server counted (names without case)"), R.ServerCharacters.FindRef(TEXT("Conquest")) == 2 && R.ServerCharacters.FindRef(TEXT("ace-test")) == 4 && R.ServerCharacters.Num() == 2);
	TestTrue(TEXT("marked imported"), R.Characters.Num() == 2 && R.Characters[0].bImported && R.Characters[0].Name == TEXT("Mule One"));
	if (R.Characters.Num() == 2)
	{
		NameSpells(R.Characters[0], [](int32 Id) { return FString::Printf(TEXT("Spell name %d"), Id); });
		const FItem* Named = R.Characters[0].FindItem(int32(0x80001001));
		TestTrue(TEXT("spell names from the client's table"), Named && Named->Details->SpellNames.Num() == 3 && Named->Details->SpellNames[0] == TEXT("Spell name 1483"));
		const FItem* Plate = R.Characters[0].FindItem(int32(0x80001002));
		TestTrue(TEXT("the big one: its stack, its long string"), Plate && Plate->Stack == 25 && Plate->Details->Strings.FindRef(16).Len() == 1500);
	}
	TestEqual(TEXT("the chat line"), ChatLine(2, 3, 2), FString(TEXT("Global Inventory: 2 characters and 3 items imported, 2 characters skipped.")));

	// Refused with a line: not SQLite, no ObjectData.
	const FTCHARToUTF8 NotDb(TEXT("Not a database at all, just some text that is long enough to have a header of one hundred bytes in it......"));
	R = Read(TArray<uint8>(reinterpret_cast<const uint8*>(NotDb.Get()), NotDb.Length()), O);
	TestTrue(TEXT("not SQLite: refused"), !R.bOk && FailedLine(R.Error) == TEXT("Global Inventory: the import failed: This isn't a SQLite database."));
	FDbWriter W2;
	const TArray<uint8> NoObjects = W2.Make({MakeTuple(FString(TEXT("Other")), FString(TEXT("CREATE TABLE Other (a)")), TArray<TPair<int64, TArray<FValue>>>{MakeTuple(int64(1), TArray<FValue>{VInt(5)})})});
	R = Read(NoObjects, O);
	TestTrue(TEXT("no ObjectData: refused"), !R.bOk && R.Error.Contains(TEXT("no ObjectData table")));
	TArray<uint8> Broken = Db;
	Broken.SetNum(Broken.Num() / 2);
	R = Read(Broken, O);
	TestFalse(TEXT("a file cut in half: refused, no crash"), R.bOk);

	// Many rows: interior pages on two levels, read in one pass.
	TArray<TPair<int64, TArray<FValue>>> Many;
	for (int32 I = 1; I <= 3000; ++I)
	{
		Many.Add({I, ObjectRow(0x81000000 + I, TEXT("Steel Breastplate"), 2, TEXT("ace-test"), TEXT("Mule Big"), Ring)});
	}
	FDbWriter W3;
	W3.PageSize = 4096;
	const TArray<uint8> ManyDb = W3.Make({MakeTuple(FString(TEXT("ObjectData")), FString(ObjectDataSql), Many)});
	const double Start = FPlatformTime::Seconds();
	R = Read(ManyDb, O);
	const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
	AddInfo(FString::Printf(TEXT("3,000 rows (%d bytes) read and converted in %.1f ms"), ManyDb.Num(), Ms));
	TestTrue(TEXT("3,000 items of one character"), R.bOk && R.Characters.Num() == 1 && R.Characters[0].Items.Num() == 3000);
	return true;
}

// Step 8: the Global Inventory plugin off while the new interface is on and put back as it was when it goes off, as Third Eye; remembered
// across a restart; its earlier off state kept; no plugin: nothing to do. Enable Global Inventory off: no appraisals, no import.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIItemDbSwitchTest, "ACE.Personal.UI.ItemDb.Switches",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIItemDbSwitchTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIItemDbTests;
	const FString PreviousIni = GGameUserSettingsIni;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIItemDbSwitch.ini");
	FConfigFile File;
	File.NoSave = true;
	GConfig->SetFile(GGameUserSettingsIni, &File);
	ON_SCOPE_EXIT { GConfig->Remove(GGameUserSettingsIni); GGameUserSettingsIni = PreviousIni; };
	struct FWorld
	{
		bool bGi = true;
		bool bEye = true;
		int32 GiWrites = 0;
	};
	TSharedRef<FWorld> W = MakeShared<FWorld>();
	auto MakeActions = [W]
	{
		FPersonalNewInterfaceSwitch::FActions A;
		A.SwapKeys = [](bool) { return true; };
		A.IsWaypointEnabled = [] { return false; };
		A.SetWaypointEnabled = [](bool) {};
		A.IsThirdEyeEnabled = [W] { return W->bEye; };
		A.SetThirdEyeEnabled = [W](bool b) { W->bEye = b; };
		A.IsGlobalInventoryEnabled = [W] { return W->bGi; };
		A.SetGlobalInventoryEnabled = [W](bool b) { W->bGi = b; ++W->GiWrites; };
		A.IsElementVisible = [](const FString&) { return false; };
		A.SetElementVisible = [](const FString&, bool) {};
		A.SetLayer = [](bool) {};
		A.Notice = [](const FString&) {};
		return A;
	};
	const bool bWasActive = FPersonalNewInterface::IsActive();
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
	{
		FPersonalNewInterfaceSwitch Switch(MakeActions());
		Switch.Update(true, true, FString());
		TestTrue(TEXT("on: the plugin turned off"), Switch.IsApplied() && !W->bGi);
		TestTrue(TEXT("on: its earlier state kept (on)"), Switch.GetGlobalInventoryBefore().Get(false));
		TestTrue(TEXT("on: Third Eye off too, as before"), !W->bEye);
		W->bGi = true;
		Switch.Update(true, true, FString());
		TestFalse(TEXT("on: turned on again in the Plugin Manager, off again at the next tick"), W->bGi);
		FPersonalNewInterfaceSwitch Restarted(MakeActions());
		Restarted.LoadStored();
		TestTrue(TEXT("restart: the earlier state remembered"), Restarted.GetGlobalInventoryBefore().Get(false));
		Switch.Update(false, true, FString());
		TestTrue(TEXT("off: the plugin back on, as the player left it"), !Switch.IsApplied() && W->bGi);
		TestFalse(TEXT("off: nothing remembered"), Switch.GetGlobalInventoryBefore().IsSet());
	}
	{
		W->bGi = false;
		FPersonalNewInterfaceSwitch Switch(MakeActions());
		Switch.Update(true, true, FString());
		const int32 Writes = W->GiWrites;
		Switch.Update(false, true, FString());
		TestTrue(TEXT("a plugin that was off: still off after, nothing written"), !W->bGi && W->GiWrites == Writes);
	}
	{
		FPersonalNewInterfaceSwitch::FActions A = MakeActions();
		A.IsGlobalInventoryEnabled = nullptr;
		A.SetGlobalInventoryEnabled = nullptr;
		FPersonalNewInterfaceSwitch Switch(MoveTemp(A));
		Switch.Update(true, true, FString());
		Switch.Update(false, true, FString());
		TestTrue(TEXT("no plugin installed: the switch works"), !Switch.IsApplied());
	}

	// Enable Global Inventory off: no appraisal for the store, no import; on again: they go.
	FStoreScope Scope;
	PersonalUIFeatures::ResetForTests(true);
	ON_SCOPE_EXIT { PersonalUIFeatures::ResetForTests(false); };
	SetSessionForTests(TEXT("ace-test"), TEXT("Gvbz"));
	Collect::Reconcile(CurrentForTests()->Items, {Live(0x400, TEXT("Gold Ring"), EPersonalObjectClass::Jewelry)}, 1765000000);
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::GlobalInventory, false, TEXT("test"));
	TArray<int32> Sent;
	StepForTests(1000.0, {}, [&Sent](int32 G) { Sent.Add(G); });
	FString Why;
	TestTrue(TEXT("off: nothing appraised"), Sent.IsEmpty());
	TestFalse(TEXT("off: no import"), StartImport(TEXT("C:/nothing.db"), Why));
	TestTrue(TEXT("its reason"), Why.Contains(TEXT("Enable Global Inventory")));
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::GlobalInventory, true, TEXT("test"));
	StepForTests(1001.0, {}, [&Sent](int32 G) { Sent.Add(G); });
	TestEqual(TEXT("on again: appraised"), Sent.Num(), 1);
	SetSessionForTests(FString(), FString());
	return true;
}

#endif