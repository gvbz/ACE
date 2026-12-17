#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Async/TaskGraphInterfaces.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Personal/PersonalObjectClass.h"
#include "Personal/UI/PersonalUIAutopack.h"
#include "Personal/UI/PersonalUIAutopackWindow.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Personal/UI/PersonalUIGlobalInventoryRules.h"
#include "Personal/UI/PersonalUIGlobalInventoryWindow.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUIItemDbStore.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUINearby.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * Layout dump, filled tools: Global Inventory (items of several characters, a stub, a storage, worn items; the characters), Find Target
 * (nearby objects of every kind, detected targets, a watch list with a name off) and Autopack (no rules; many rules, one off, a rule of
 * eight conditions selected). Each with a row selected and another hovered.
 */
namespace PersonalUILayoutDumpFilledTools
{
	using namespace PersonalUIItemDb;
	namespace GI = PersonalUIGlobalInventory;
	namespace GIWin = PersonalUIGlobalInventoryWindow;

	const FColor ItemColor(0x8a, 0x5a, 0x2a);

	FItem Item(int32 Guid, const TCHAR* Name, int32 Class, std::initializer_list<TPair<uint32, int32>> Ints, std::initializer_list<TPair<int32, const TCHAR*>> Spells = {},
		EPlace Place = EPlace::Pack, int64 Slots = 0, int32 Stack = 1)
	{
		FItem It;
		It.Guid = Guid;
		It.Name = Name;
		It.Class = Class;
		It.Icon = 0x06001000 + Guid % 50;
		It.Place = Place;
		It.WornSlot = Place == EPlace::Worn ? Slots : 0;
		It.ValidSlots = Slots;
		It.Stack = Stack;
		It.Seen = 1765000000;
		TSharedRef<FDetails> D = MakeShared<FDetails>();
		for (const TPair<uint32, int32>& P : Ints) D->Ints.Add(P.Key, P.Value);
		for (const TPair<int32, const TCHAR*>& S : Spells) { D->Spells.Add(S.Key); D->SpellNames.Add(S.Value); }
		It.Details = D;
		It.Appraised = 1765000000;
		It.bWantsDetails = true;
		return It;
	}

	/** An item not yet appraised: its row is drawn as not available. */
	FItem Stub(int32 Guid, const TCHAR* Name, int32 Class, int64 Slots)
	{
		FItem It;
		It.Guid = Guid;
		It.Name = Name;
		It.Class = Class;
		It.Icon = 0x06001000 + Guid % 50;
		It.ValidSlots = Slots;
		It.bWantsDetails = true;
		return It;
	}

	FCharacter Mule(const TCHAR* Name, int64 Updated, bool bImported, TArray<FItem> Items)
	{
		FCharacter C;
		C.Server = TEXT("Test Server");
		C.Name = Name;
		C.Updated = Updated;
		C.bImported = bImported;
		C.Items = MoveTemp(Items);
		return C;
	}

	/** The store in a folder of its own: the logged-in character and five others (one imported, one with a long name, one with a storage chest). */
	struct FInventory
	{
		FString Folder;
		explicit FInventory()
		{
			Folder = FPaths::ProjectSavedDir() / TEXT("Automation/LayoutDump/FilledTools.store");
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
			Store::SetRootForTests(Folder);
			SetUnixNowForTests(1765000000);
			ResetForTests();
			GI::ResetForTests(true);
			SetSessionForTests(TEXT("Test Server"), TEXT("Test Character"));
			FCharacter* Me = CurrentForTests();
			Me->Items = {
				Item(0x101, TEXT("Celdon Breastplate"), 2, {{265, 14}, {374, 2}, {375, 1}}, {{6107, TEXT("Legendary Strength")}, {4696, TEXT("Epic Invulnerability")}}, EPlace::Worn, 0x200),
				Item(0x102, TEXT("Jeweled Wand"), 31, {{158, 2}, {159, 34}, {105, 8}, {179, 4096}}, {{6075, TEXT("Legendary War Magic Prowess")}}),
				Item(0x103, TEXT("Flawless Diamond"), 11, {}, {}, EPlace::Pack, 0, 12),
				Item(0x104, TEXT("Amuli Leggings"), 2, {{265, 14}, {374, 1}}, {{6104, TEXT("Legendary Endurance")}}, EPlace::Worn, 0x2000),
				Item(0x105, TEXT("Star Sapphire"), 11, {}, {}, EPlace::Pack, 0, 3),
				Item(0x106, TEXT("Fire Staff"), 31, {{158, 2}, {159, 34}, {105, 9}}, {{4715, TEXT("Epic War Magic Prowess")}}),
			};
			Me->Storages.Add(FStorage{0x7A0000F1, TEXT("Chest"), 1765000000 - 600, {Item(0x110, TEXT("Lorica Breastplate"), 2, {{265, 14}, {374, 1}, {375, 1}}, {{6106, TEXT("Legendary Coordination")}}, EPlace::Storage, 0x200),
				Item(0x111, TEXT("Star Ruby"), 11, {}, {}, EPlace::Storage, 0, 25)}});
			const int64 Now = 1765000000;
			Store::Save(Mule(TEXT("Test Mule One"), Now - 3 * 3600, false, {
				Item(0x201, TEXT("Gold Celdon Girth"), 2, {{265, 14}, {374, 1}}, {{6104, TEXT("Legendary Endurance")}, {2573, TEXT("Major Endurance")}}, EPlace::Pack, 0x400),
				Item(0x202, TEXT("Diforsa Helm"), 2, {{265, 14}, {375, 2}}, {{6055, TEXT("Legendary Invulnerability")}}, EPlace::Pack, 0x01),
				Item(0x203, TEXT("Fire Staff"), 31, {{158, 2}, {159, 34}, {105, 9}}, {{4715, TEXT("Epic War Magic Prowess")}}),
				Item(0x204, TEXT("Cut Emerald"), 11, {}, {}, EPlace::Pack, 0, 40),
				Item(0x205, TEXT("Frost Wand"), 31, {{158, 8}, {159, 34}, {105, 7}}, {{4712, TEXT("Epic Mana Conversion Prowess")}})}));
			Store::Save(Mule(TEXT("Test Mule Two"), 0, true, {
				Item(0x301, TEXT("Lorica Breastplate"), 2, {{265, 14}, {374, 1}, {375, 1}}, {{6106, TEXT("Legendary Coordination")}}, EPlace::Pack, 0x200),
				Stub(0x302, TEXT("Scalemail Hauberk"), 2, 0x600),
				Item(0x303, TEXT("Baton"), 31, {{105, 6}}),
				Item(0x304, TEXT("Black Opal"), 11, {}, {}, EPlace::Pack, 0, 7),
				Stub(0x305, TEXT("Chainmail Tunic"), 2, 0x200)}));
			Store::Save(Mule(TEXT("Test Mule Three"), Now - 2 * 86400, false, {
				Item(0x401, TEXT("Celdon Sleeves"), 2, {{265, 14}, {374, 1}}, {{6107, TEXT("Legendary Strength")}}, EPlace::Pack, 0x1000),
				Item(0x402, TEXT("Lightning Staff of the Long Test Name That Runs Past Its Column"), 31, {{158, 64}, {159, 34}, {105, 10}},
					{{4715, TEXT("Epic War Magic Prowess")}, {6075, TEXT("Legendary War Magic Prowess")}, {4712, TEXT("Epic Mana Conversion Prowess")}, {2573, TEXT("Major Endurance")}}),
				Item(0x403, TEXT("Imperial Topaz"), 11, {}, {}, EPlace::Pack, 0, 2),
				Item(0x404, TEXT("Acid Wand"), 31, {{158, 32}, {159, 34}, {105, 8}}, {{6075, TEXT("Legendary War Magic Prowess")}})}));
			Store::Save(Mule(TEXT("Test Mule With a Name Long Enough to Be Cut at Its Column"), Now - 20 * 60, false, {
				Item(0x501, TEXT("Amuli Coat"), 2, {{265, 14}, {374, 2}}, {{6107, TEXT("Legendary Strength")}}, EPlace::Pack, 0x200),
				Item(0x502, TEXT("Banded Agate"), 11, {}, {}, EPlace::Pack, 0, 18),
				Item(0x503, TEXT("Bone Wand"), 31, {{105, 5}})}));
			Store::Save(Mule(TEXT("Test Mule Five"), Now - 9 * 86400, false, {
				Item(0x601, TEXT("Diforsa Pauldrons"), 2, {{265, 14}, {375, 1}}, {{6055, TEXT("Legendary Invulnerability")}}, EPlace::Pack, 0x800),
				Item(0x602, TEXT("Polished Jet"), 11, {}, {}, EPlace::Pack, 0, 4)}));
			Store::WaitForSaves();
		}
		~FInventory()
		{
			GIWin::ResetForTests();
			GI::ResetForTests(false);
			Store::WaitForSaves();
			ResetForTests();
			SetUnixNowForTests({});
			Store::SetRootForTests(FString());
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
		}
		/** Looks at the store, then waits for the other characters' reads (on a worker, back on the game thread). */
		void Load()
		{
			GI::Update();
			for (int32 I = 0; I < 300 && GI::CharacterLines().Num() < 6; ++I)
			{
				FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
				FPlatformProcess::Sleep(0.01f);
				GI::Update();
			}
			for (int32 I = 0; I < 100; ++I)
			{
				FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
				bool bAll = true;
				for (const GI::FCharacterLine& L : GI::CharacterLines()) bAll &= !L.Updated.IsEmpty();
				if (bAll) break;
				FPlatformProcess::Sleep(0.01f);
			}
			GI::Update();
		}
	};

	/** The mouse over a table's row, as Slate sends it (a move inside the table). */
	void HoverTableRow(const TSharedPtr<SPersonalUIGlobalInventoryTable>& Table, int32 Row)
	{
		if (!Table)
		{
			return;
		}
		const TOptional<FVector2D> At = Table->CellMiddle(Row, 1);
		if (!At)
		{
			return;
		}
		const FPointerEvent Event(0, *At, *At, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState());
		Table->OnMouseMove(Table->GetPaintSpaceGeometry(), Event);
	}

	PersonalUINearby::FObject Near(int32 Guid, const TCHAR* Name, PersonalUINearby::EKind Kind, double Meters)
	{
		PersonalUINearby::FObject O;
		O.Guid = Guid;
		O.Name = Name;
		O.Kind = Kind;
		O.Meters = Meters;
		O.IconId = 0x06001000 + Guid;
		O.Position.CellId = 0xA9B40001;
		O.Position.Location = FVector(84.0 + Meters, 12.0, 0.0);
		return O;
	}

	/** Objects of every kind around the character: players, a fellow, groups of monsters, people, portals, a corpse; enough to scroll. */
	TArray<PersonalUINearby::FObject> NearbyObjects()
	{
		using E = PersonalUINearby::EKind;
		return {
			Near(1, TEXT("Player One"), E::Player, 14.2), Near(2, TEXT("Player Two"), E::Player, 31.0), Near(3, TEXT("Fellow Name"), E::Fellow, 22.0),
			Near(4, TEXT("Drudge Lurker"), E::Monster, 41.0), Near(5, TEXT("Drudge Lurker"), E::Monster, 38.4), Near(6, TEXT("Drudge Lurker"), E::Monster, 66.0),
			Near(7, TEXT("Mosswart Shaman"), E::Monster, 112.0), Near(8, TEXT("Testing Dummy"), E::Monster, 20.0), Near(9, TEXT("Testing Dummy"), E::Monster, 90.0),
			Near(10, TEXT("Town Crier"), E::Npc, 50.0), Near(11, TEXT("Shopkeeper Name"), E::Vendor, 60.0), Near(12, TEXT("Portal to Test Town"), E::Portal, 70.0),
			Near(13, TEXT("Portal to Test Keep"), E::Portal, 75.0), Near(14, TEXT("Life Stone"), E::Lifestone, 80.0), Near(15, TEXT("Corpse of Drudge Lurker"), E::Corpse, 45.0),
			Near(16, TEXT("Welcome Sign"), E::Sign, 33.0), Near(17, TEXT("Testing Grounds Banner"), E::Other, 25.0), Near(18, TEXT("Banderling Guard"), E::Monster, 130.0),
			Near(19, TEXT("Banderling Guard"), E::Monster, 133.0), Near(20, TEXT("Iron Door"), E::Door, 18.0), Near(21, TEXT("Player With a Name Long Enough to Be Cut at the Row's End"), E::Player, 55.0),
			Near(22, TEXT("Tusker Guard"), E::Monster, 140.0), Near(23, TEXT("Healer"), E::Npc, 52.0), Near(24, TEXT("Archmage"), E::Npc, 58.0),
		};
	}

	PersonalUIFindTarget::FSeenObject Seen(int32 Guid, const TCHAR* Name, double Meters)
	{
		PersonalUIFindTarget::FSeenObject O;
		O.Guid = Guid;
		O.Name = Name;
		O.Meters = Meters;
		O.ClassId = 1;
		O.Position.CellId = 0xA9B40001;
		O.Position.Location = FVector(84.0 + Meters, 12.0, 0.0);
		return O;
	}

	PersonalUIAutopack::FCondition Cond(PersonalUIAutopack::EField Field, PersonalUIAutopack::ETest Test, const FString& Text = FString(), int32 Number = 0, uint32 Bits = 0)
	{
		PersonalUIAutopack::FCondition C = PersonalUIAutopack::MakeCondition(Field);
		C.Test = Test;
		C.Text = Text;
		C.Number = Number;
		C.Bits = Bits;
		return C;
	}

	/** Twelve rules (the table scrolls), one off; the fifth with eight conditions (the conditions box scrolls), its Matches cut. */
	void Rules()
	{
		using namespace PersonalUIAutopack;
		using E = EPersonalObjectClass;
		const auto Rule = [](const TCHAR* Name, int32 Pack, TArray<FCondition> Conditions, bool bOn = true)
		{
			FRule R;
			R.bOn = bOn;
			R.Name = Name;
			R.Pack = Pack;
			R.Conditions = MoveTemp(Conditions);
			AddRule(R, INDEX_NONE, TEXT("test"));
		};
		Rule(TEXT("Spell Comp"), 1, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::SpellComponent))});
		Rule(TEXT("Scroll"), 1, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Scroll))});
		Rule(TEXT("Trade Note"), 1, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::TradeNote))});
		Rule(TEXT("Rations"), 1, {Cond(EField::Name, ETest::Matches, TEXT("Field Health Rations|Field Stamina Rations|Field Mana Rations|Field Ration"))}, false);
		Rule(TEXT("Inscribed Armor"), 2, {Cond(EField::Inscription, ETest::Matches, TEXT("Advis|Greig|Kae|Raine|Ares|Artemis|Apollo|Athena|Suit")),
			Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Armor)), Cond(EField::Name, ETest::Matches, TEXT("Aegis|Shield|Breastplate|Girth")),
			Cond(EField::Material, ETest::Is, FString(), 52), Cond(EField::Value, ETest::AtLeast, FString(), 500), Cond(EField::Value, ETest::AtMost, FString(), 50000),
			Cond(EField::Coverage, ETest::Includes, FString(), 0, 1u << 9), Cond(EField::EquipSlot, ETest::Is, FString(), 0, 1u << 9)});
		Rule(TEXT("Shirt"), 1, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Clothing))});
		Rule(TEXT("Leggings"), 1, {Cond(EField::Name, ETest::Matches, TEXT("Leggings")), Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Armor))});
		Rule(TEXT("Rings"), 3, {Cond(EField::EquipSlot, ETest::Is, FString(), 0, 1u << 2)});
		Rule(TEXT("Gems"), 4, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Gem))});
		Rule(TEXT("Salvage"), 5, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Salvage))});
		Rule(TEXT("Keys"), 6, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Key))});
		Rule(TEXT("A Rule Name Long Enough to Be Cut at Its Column"), 7, {Cond(EField::Name, ETest::Matches, TEXT("Test"))});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpFilledToolsTest, "PersonalDump.UILayouts.FilledTools",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpFilledToolsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	using namespace PersonalUILayoutDumpFilledTools;
	if (!CanDraw(*this))
	{
		return true;
	}
	FFixture Fixture(TEXT("FilledTools"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	PersonalUIFeatures::ResetForTests(true);
	// Item icons: a plain color (the art reads them only with a pack's state set).
	ArtTints().Add(ItemColor, TEXT("item icon"));
	const FSlateBrush* IconBrush = ArtBrush(ItemColor, TEXT("item icon"));
	FPersonalUIBackpackArt Art;
	Art.Item = [IconBrush](const FPersonalUIBackpackItem&) { FPersonalUIBackpackIcons I; I.Icon = IconBrush; return I; };
	FPersonalUIBackpackSnapshot Pack;
	Pack.bValid = true;
	Pack.PlayerGuid = 0x50000001;
	PersonalUIBackpack::SetSnapshotForTests(&Pack);
	PersonalUIBackpack::SetArtForTests(&Art);
	FInventory Inventory;
	ON_SCOPE_EXIT
	{
		PersonalUIWindows::CloseAll();
		PersonalUIAutopackWindow::ResetForTests();
		PersonalUIAutopack::ResetForTests();
		PersonalUIFindTargetWindow::ResetForTests();
		PersonalUINearby::SetObjectsForTests({});
		PersonalUINearby::SetNowForTests({});
		PersonalUINearby::ResetForTests();
		PersonalUIFindTarget::SetWorldForTests({});
		PersonalUIFindTarget::SetOutputForTests(nullptr);
		PersonalUIFindTarget::SetNowForTests({});
		PersonalUIFindTarget::ResetForTests();
		PersonalUIMapDestination::ResetForTests();
		PersonalUIBackpack::SetArtForTests(nullptr);
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUIFeatures::ResetForTests(false);
	};
	for (const int32 Scale : Scales())
	{
		auto Css = [Scale](float V) { return PersonalUISizes::CssPx(V, Scale); };
		const FIntPoint Screen = SetStep(Scale, FVector2D(1400.0, 1000.0));
		const FIntPoint At(Css(40.f), Css(40.f));

		// Global Inventory: the items of every character (worn items shown), a row selected and another hovered; the characters.
		{
			PersonalUIWindows::CloseAll();
			GIWin::ResetForTests();
			Inventory.Load();
			GI::FFilter Filter;
			Filter.bWorn = true;
			GI::SetFilter(Filter, TEXT("test"));
			GIWin::Open(TEXT("test"));
			D.MoveTo(GIWin::WindowId, At);
			GIWin::ShowTab(GI::ETab::Inventory, TEXT("test"));
			const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = GIWin::Content();
			if (W)
			{
				W->Tick(FGeometry(), 0.0, 0.f);
				W->Tick(FGeometry(), 0.0, 0.f);
				GI::ClickRow(4);
				W->Tick(FGeometry(), 0.0, 0.f);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("global_inventory"), TEXT("inventory_filled"), Scale, GIWin::WindowId, Screen, [W]() { HoverTableRow(W->GetItems(), 2); });
				GIWin::ShowTab(GI::ETab::Characters, TEXT("test"));
				W->Tick(FGeometry(), 0.0, 0.f);
				W->Tick(FGeometry(), 0.0, 0.f);
				W->SelectCharacter(2);
				W->Tick(FGeometry(), 0.0, 0.f);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("global_inventory"), TEXT("characters_filled"), Scale, GIWin::WindowId, Screen, [W]() { HoverTableRow(W->GetCharacters(), 4); });
			}
			else
			{
				AddError(TEXT("the Global Inventory window did not open"));
			}
			GI::SetFilter(GI::FFilter(), TEXT("test"));
			GIWin::Close(TEXT("test"));
		}

		// Find Target: nearby objects (players and monsters shown, a group open), detected targets, the watch list (a name off).
		{
			PersonalUIWindows::CloseAll();
			PersonalUIFindTarget::ResetForTests();
			PersonalUIFindTarget::SetNowForTests(1000.0);
			PersonalUIFindTarget::SetOutputForTests([](const FString&) {});
			PersonalUINearby::ResetForTests();
			PersonalUINearby::SetNowForTests(5000.0);
			PersonalUINearby::SetObjectsForTests(NearbyObjects());
			PersonalUIMapDestination::ResetForTests();
			for (const TCHAR* Name : {TEXT("Drudge Prowler"), TEXT("Drudge Lurker"), TEXT("Drudge Slinker"), TEXT("Drudge Ravener"), TEXT("Mosswart Shaman"), TEXT("Mosswart Worshipper"),
				TEXT("Banderling Guard"), TEXT("Banderling Scout"), TEXT("Tusker Guard"), TEXT("Tusker Slave"), TEXT("Skeleton Lord"), TEXT("Lugian Sentry"), TEXT("Gromnie Hatchling"),
				TEXT("Reedshark Hatchling"), TEXT("A Watch Name Long Enough to Be Cut at the Row's End")})
			{
				PersonalUIFindTarget::AddName(Name, false, TEXT("test"));
			}
			PersonalUIFindTarget::AddName(TEXT("Testing Dummy"), true, TEXT("test"));
			PersonalUIFindTarget::SetNameOn(5, false, TEXT("test"));
			PersonalUIFindTarget::FTestWorld World;
			World.Set = {Seen(101, TEXT("Drudge Prowler"), 57.0), Seen(102, TEXT("Drudge Lurker"), 38.4), Seen(103, TEXT("Mosswart Shaman"), 61.0),
				Seen(104, TEXT("Banderling Guard"), 75.5), Seen(105, TEXT("Tusker Guard"), 92.0), Seen(106, TEXT("Drudge Slinker"), 104.0),
				Seen(107, TEXT("Mosswart Worshipper"), 12.0), Seen(108, TEXT("Banderling Scout"), 140.0), Seen(109, TEXT("Tusker Slave"), 166.0),
				Seen(110, TEXT("Drudge Ravener"), 181.0), Seen(111, TEXT("Lugian Sentry"), 199.0), Seen(112, TEXT("Gromnie Hatchling"), 210.0),
				Seen(113, TEXT("Skeleton Lord"), 26.0), Seen(114, TEXT("Reedshark Hatchling of the Long Test Name That Runs Past the Row's End"), 48.0)};
			PersonalUIFindTarget::SetWorldForTests(World);
			PersonalUIFindTarget::SetNearbyShow(0, true, TEXT("test"));
			PersonalUIFindTarget::SetNearbyShow(1, true, TEXT("test"));
			PersonalUIFindTarget::LookNow(TEXT("test"));
			PersonalUIFindTargetWindow::ResetForTests();
			PersonalUIFindTargetWindow::Open(TEXT("test"));
			D.MoveTo(PersonalUIFindTarget::WindowId, At);
			const TSharedPtr<SPersonalUIFindTargetWindow> W = PersonalUIFindTargetWindow::Content();
			if (W)
			{
				using ETab = PersonalUIFindTargetWindow::ETab;
				// Nearby: grouped, the first group open, a row selected and another hovered.
				PersonalUIFindTargetWindow::ShowTab(ETab::Nearby, TEXT("test"));
				W->BuildNearbyNow(TEXT("test"));
				for (int32 I = 0; I < W->GetNearbyRows().Num(); ++I)
				{
					if (W->GetNearbyRows()[I].bGroup && W->GetNearbyRows()[I].Count > 1)
					{
						W->ToggleNearbyGroup(I);
						break;
					}
				}
				W->BuildNearbyNow(TEXT("test"));
				W->ClickNearbyRow(1);
				W->Tick(FGeometry(), 0.0, 0.f);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("find_target"), TEXT("nearby_filled"), Scale, PersonalUIFindTarget::WindowId, Screen,
					[W]() { if (W->GetNearbyWidgets().Num() > 4) Hover(W->GetNearbyWidgets()[4]); });
				// Detected: every target found, one selected, another hovered.
				PersonalUIFindTargetWindow::ShowTab(ETab::Detected, TEXT("test"));
				W->Tick(FGeometry(), 0.0, 0.f);
				W->ClickRow(2);
				W->Tick(FGeometry(), 0.0, 0.f);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("find_target"), TEXT("detected_filled"), Scale, PersonalUIFindTarget::WindowId, Screen,
					[W]() { if (W->GetDetectedRows().Num() > 4) Hover(W->GetDetectedRows()[4]); });
				// The watch list: a name selected, another hovered, one off.
				PersonalUIFindTargetWindow::ShowTab(ETab::WatchList, TEXT("test"));
				W->Tick(FGeometry(), 0.0, 0.f);
				W->SelectName(1);
				W->Tick(FGeometry(), 0.0, 0.f);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("find_target"), TEXT("watch_list_filled"), Scale, PersonalUIFindTarget::WindowId, Screen,
					[W]() { if (W->GetWatchRows().Num() > 3) Hover(W->GetWatchRows()[3]); });
			}
			else
			{
				AddError(TEXT("the Find Target window did not open"));
			}
			PersonalUIFindTargetWindow::Close(TEXT("test"));
			PersonalUIFindTargetWindow::ResetForTests();
			PersonalUINearby::SetObjectsForTests({});
			PersonalUIFindTarget::SetWorldForTests({});
			PersonalUIFindTarget::ResetForTests();
			PersonalUIMapDestination::ResetForTests();
		}

		// Autopack: no rules; then twelve rules, one off, the rule with eight conditions selected and another row hovered.
		{
			PersonalUIWindows::CloseAll();
			PersonalUIAutopack::ResetForTests();
			PersonalUIAutopackWindow::ResetForTests();
			PersonalUIAutopackWindow::Open(TEXT("test"));
			D.MoveTo(PersonalUIAutopackWindow::WindowId, At);
			if (const TSharedPtr<SPersonalUIAutopackWindow> W = PersonalUIAutopackWindow::Content())
			{
				W->Tick(FGeometry(), 0.0, 0.f);
			}
			DumpDesk(*this, TEXT("autopack"), TEXT("no_rules"), Scale, PersonalUIAutopackWindow::WindowId, Screen);
			PersonalUIAutopackWindow::Close(TEXT("test"));
			PersonalUIAutopackWindow::ResetForTests();
			Rules();
			PersonalUIAutopackWindow::Open(TEXT("test"));
			D.MoveTo(PersonalUIAutopackWindow::WindowId, At);
			if (const TSharedPtr<SPersonalUIAutopackWindow> W = PersonalUIAutopackWindow::Content())
			{
				W->Tick(FGeometry(), 0.0, 0.f);
				W->SelectRule(4, TEXT("test"));
				W->Tick(FGeometry(), 0.0, 0.f);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("autopack"), TEXT("rules_filled"), Scale, PersonalUIAutopackWindow::WindowId, Screen, [W]() { Hover(W->GetRow(2)); });
			}
			PersonalUIAutopackWindow::Close(TEXT("test"));
			PersonalUIAutopack::ResetForTests();
		}
	}
	return true;
}
#endif
