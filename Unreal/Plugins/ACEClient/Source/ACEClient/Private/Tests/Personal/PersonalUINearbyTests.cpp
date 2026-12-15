#if WITH_DEV_AUTOMATION_TESTS
// New interface, plan 55 (2026-12-14): the Nearby tab of the Find Target window: kinds, groups, the four orders, the kind boxes, the name
// filter, Expand All, the range, the clicks, the builds (only with Nearby in front), the cost of a build, the options kept, the pictures.
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUINearby.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SDPIScaler.h"

namespace PersonalUINearbyTests
{
	using namespace PersonalUINearby;

	FObject Obj(int32 Guid, const TCHAR* Name, EKind Kind, double Meters)
	{
		FObject O;
		O.Guid = Guid;
		O.Name = Name;
		O.Kind = Kind;
		O.Meters = Meters;
		O.Position.CellId = 0xA9B40001;
		O.Position.Location = FVector(84.0 + Meters, 12.0, 0.0);
		return O;
	}

	/** The grounds as the mock-up shows them, and a few more kinds. */
	TArray<FObject> Grounds()
	{
		return {
			Obj(1, TEXT("Asheron Realaidain"), EKind::Player, 14.2),
			Obj(2, TEXT("Elysa Strathelar"), EKind::Player, 31.0),
			Obj(3, TEXT("Borelean"), EKind::Fellow, 22.0),
			Obj(4, TEXT("Drudge Skulker"), EKind::Monster, 41.0),
			Obj(5, TEXT("Drudge Skulker"), EKind::Monster, 38.4),
			Obj(6, TEXT("Drudge Skulker"), EKind::Monster, 66.0),
			Obj(7, TEXT("Mosswart Shaman"), EKind::Monster, 112.0),
			Obj(8, TEXT("Testing Dummy"), EKind::Monster, 20.0),
			Obj(9, TEXT("Testing Dummy"), EKind::Monster, 90.0),
			Obj(10, TEXT("Town Crier"), EKind::Npc, 50.0),
			Obj(11, TEXT("Shopkeeper Arlo"), EKind::Vendor, 60.0),
			Obj(12, TEXT("Portal to Holtburg"), EKind::Portal, 70.0),
			Obj(13, TEXT("Portal to Yaraq"), EKind::Portal, 75.0),
			Obj(14, TEXT("Life Stone"), EKind::Lifestone, 80.0),
			Obj(15, TEXT("Corpse of Drudge Skulker"), EKind::Corpse, 45.0),
			Obj(16, TEXT("Welcome Sign"), EKind::Sign, 33.0),
			Obj(17, TEXT("Testing Grounds Banner"), EKind::Other, 25.0),
		};
	}

	/** The Find Target hub in memory, the Nearby hub with a test world and clock; everything put back at the end. */
	struct FScope
	{
		TArray<FString> Out;
		double Now = 5000.0;

		FScope()
		{
			PersonalUIFindTarget::ResetForTests();
			PersonalUIFindTarget::SetOutputForTests([this](const FString& What) { Out.Add(What); });
			PersonalUIFindTarget::SetWorldForTests(PersonalUIFindTarget::FTestWorld());
			PersonalUINearby::ResetForTests();
			PersonalUINearby::SetNowForTests(Now);
			PersonalUINearby::SetObjectsForTests(Grounds());
			PersonalUIMapDestination::ResetForTests();
		}
		~FScope()
		{
			PersonalUINearby::SetObjectsForTests({});
			PersonalUINearby::SetNowForTests({});
			PersonalUINearby::ResetForTests();
			PersonalUIFindTarget::SetWorldForTests({});
			PersonalUIFindTarget::SetOutputForTests(nullptr);
			PersonalUIFindTarget::ResetForTests();
			PersonalUIMapDestination::ResetForTests();
		}
		void At(double Seconds)
		{
			Now = Seconds;
			PersonalUINearby::SetNowForTests(Now);
		}
	};

	/** The desk with the window, the new interface on. */
	struct FWindowScope : FScope
	{
		FString WindowsPath;
		bool bWasActive = false;

		FWindowScope()
		{
			PersonalUIWindows::CloseAll();
			WindowsPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUINearby.windows.json");
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIWindows::SetSavePathForTests(WindowsPath);
			bWasActive = FPersonalNewInterface::IsActive();
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
			PersonalUIWindows::Desk().SetScreen(FIntPoint(1600, 1200), 100);
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIFindTargetWindow::ResetForTests();
		}
		~FWindowScope()
		{
			PersonalUIFindTargetWindow::ResetForTests();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
			FPersonalNewInterface::SetActive(bWasActive);
		}
		/** The window's content after a frame's tick. */
		TSharedPtr<SPersonalUIFindTargetWindow> Window()
		{
			const TSharedPtr<SPersonalUIFindTargetWindow> W = PersonalUIFindTargetWindow::Content();
			if (W)
			{
				W->Tick(FGeometry(), 0.0, 0.f);
			}
			return W;
		}
	};

	TArray<FString> Texts(const TArray<FRow>& Rows)
	{
		TArray<FString> Out;
		for (const FRow& R : Rows)
		{
			Out.Add(FString::Printf(TEXT("%s%s %s"), R.bGroup ? (R.bOpen ? TEXT("v ") : TEXT("> ")) : R.bMember ? TEXT("  ") : TEXT(""), *R.Text, *PersonalUIFindTarget::MetersText(R.Meters)));
		}
		return Out;
	}

	TArray<FString> Names(const TArray<FObject>& Objects)
	{
		TArray<FString> Out;
		for (const FObject& O : Objects)
		{
			Out.Add(FString::Printf(TEXT("%d"), O.Guid));
		}
		return Out;
	}
}

// Step 3: the kinds a world object can be told as, from FACEWorldObject's flags.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUINearbyKindsTest, "ACE.Personal.UI.FindTarget.Nearby.Kinds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUINearbyKindsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUINearby;
	const TSet<int32> Fellows = {2};
	const auto Kind = [&Fellows](TFunction<void(FACEWorldObject&)> Set)
	{
		FACEWorldObject O;
		O.Guid = 1;
		O.Name = TEXT("X");
		Set(O);
		return KindOf(O, Fellows);
	};
	TestEqual(TEXT("a player"), Kind([](FACEWorldObject& O) { O.bIsPlayer = true; }), EKind::Player);
	TestEqual(TEXT("a fellowship member"), Kind([](FACEWorldObject& O) { O.Guid = 2; O.bIsPlayer = true; }), EKind::Fellow);
	TestEqual(TEXT("an attackable creature: a monster"), Kind([](FACEWorldObject& O) { O.ItemType = ACEItemType::Creature; O.ObjectDescriptionFlags = ACEObjectDescFlag::Attackable; }), EKind::Monster);
	TestEqual(TEXT("a creature not attackable: an NPC"), Kind([](FACEWorldObject& O) { O.ItemType = ACEItemType::Creature; }), EKind::Npc);
	TestEqual(TEXT("a vendor"), Kind([](FACEWorldObject& O) { O.ItemType = ACEItemType::Creature; O.ObjectDescriptionFlags = ACEObjectDescFlag::Vendor; }), EKind::Vendor);
	TestEqual(TEXT("a portal (item type)"), Kind([](FACEWorldObject& O) { O.ItemType = ACEItemType::Portal; }), EKind::Portal);
	TestEqual(TEXT("a portal (flag)"), Kind([](FACEWorldObject& O) { O.ObjectDescriptionFlags = ACEObjectDescFlag::Portal; }), EKind::Portal);
	TestEqual(TEXT("a corpse"), Kind([](FACEWorldObject& O) { O.ObjectDescriptionFlags = ACEObjectDescFlag::Corpse; O.ItemType = ACEItemType::Container; }), EKind::Corpse);
	TestEqual(TEXT("a lifestone"), Kind([](FACEWorldObject& O) { O.ItemType = ACEItemType::LifeStone; }), EKind::Lifestone);
	TestEqual(TEXT("a door"), Kind([](FACEWorldObject& O) { O.ObjectDescriptionFlags = ACEObjectDescFlag::Door; }), EKind::Door);
	TestEqual(TEXT("a sign (Oracle of Dereth's sign icon 0x060012D3)"), Kind([](FACEWorldObject& O) { O.ItemType = ACEItemType::Misc; O.IconId = 0x060012D3; O.ObjectDescriptionFlags = ACEObjectDescFlag::Stuck; }), EKind::Sign);
	TestEqual(TEXT("a sign (0x06002356)"), Kind([](FACEWorldObject& O) { O.IconId = 0x06002356; }), EKind::Sign);
	TestEqual(TEXT("anything else"), Kind([](FACEWorldObject& O) { O.ItemType = ACEItemType::Money; }), EKind::Other);
	TestEqual(TEXT("kind boxes: players and fellows, monsters, the rest"), FString::Printf(TEXT("%d%d%d%d%d"), BoxOf(EKind::Player), BoxOf(EKind::Fellow), BoxOf(EKind::Monster), BoxOf(EKind::Npc), BoxOf(EKind::Corpse)), FString(TEXT("00122")));
	return true;
}

// Step 4: the groups: Players, Fellow: <name> rows, the named kinds, the rest by name; counts, the nearest member's distance and object
// (its icon is its object's), a group of one as a plain row, members after their group while it is open, Expand All.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUINearbyGroupsTest, "ACE.Personal.UI.FindTarget.Nearby.Groups",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUINearbyGroupsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUINearby;
	using namespace PersonalUINearbyTests;
	TArray<FObject> Objects = Grounds();
	Objects.Add(Obj(18, TEXT("Corpse of Mite"), EKind::Corpse, 47.0));
	Objects.Add(Obj(19, TEXT("Shopkeeper Ana"), EKind::Vendor, 61.0));
	Objects.Add(Obj(20, TEXT("Old Sign"), EKind::Sign, 34.0));
	Objects.Add(Obj(21, TEXT("Second Crier"), EKind::Npc, 51.0));
	Objects.Add(Obj(22, TEXT("Life Stone"), EKind::Lifestone, 81.0));
	Objects.Add(Obj(23, TEXT("Wooden Door"), EKind::Door, 40.0));
	Objects.Add(Obj(24, TEXT("Wooden Door"), EKind::Door, 42.0));
	SortObjects(Objects, ESort::Distance, {});
	FFilter F;
	const TArray<FRow> Closed = Rows(Objects, F, {});
	const TArray<FString> T = Texts(Closed);
	TestEqual(TEXT("all closed, a group where its nearest member comes (by distance)"), T, TArray<FString>{
		TEXT("> Players (2) 14 m"), TEXT("> Testing Dummy (2) 20 m"), TEXT("Fellow: Borelean 22 m"), TEXT("Testing Grounds Banner 25 m"), TEXT("> Signs (2) 33 m"),
		TEXT("> Drudge Skulker (3) 38 m"), TEXT("> Wooden Door (2) 40 m"), TEXT("> Corpses (2) 45 m"), TEXT("> NPCs (2) 50 m"), TEXT("> Vendors (2) 60 m"),
		TEXT("> Portals (2) 70 m"), TEXT("> Lifestones (2) 80 m"), TEXT("Mosswart Shaman 112 m")});
	const FRow* Skulkers = Closed.FindByPredicate([](const FRow& R) { return R.Key == TEXT("drudge skulker"); });
	TestTrue(TEXT("a group row: its count, its nearest member's distance and object (whose icon it shows)"), Skulkers && Skulkers->bGroup && Skulkers->Count == 3 && Skulkers->Guid == 5);
	const FRow* Fellow = Closed.FindByPredicate([](const FRow& R) { return R.Guid == 3; });
	TestTrue(TEXT("a fellow: its own plain row, Fellow: <name>"), Fellow && !Fellow->bGroup && Fellow->Text == TEXT("Fellow: Borelean"));
	const FRow* One = Closed.FindByPredicate([](const FRow& R) { return R.Guid == 7; });
	TestTrue(TEXT("a group of one: a plain row with no count"), One && !One->bGroup && One->Text == TEXT("Mosswart Shaman"));
	const TArray<FString> Open = Texts(Rows(Objects, F, {TEXT("drudge skulker"), TEXT("players")}));
	TestEqual(TEXT("open groups: their members after them in the list's order"), TArray<FString>(Open.GetData(), 4), TArray<FString>{
		TEXT("v Players (2) 14 m"), TEXT("  Asheron Realaidain 14 m"), TEXT("  Elysa Strathelar 31 m"), TEXT("> Testing Dummy (2) 20 m")});
	const int32 At = Open.IndexOfByKey(TEXT("v Drudge Skulker (3) 38 m"));
	TestTrue(TEXT("the Skulkers' members nearest first"), At != INDEX_NONE && Open.IsValidIndex(At + 3) && Open[At + 1] == TEXT("  Drudge Skulker 38 m") && Open[At + 2] == TEXT("  Drudge Skulker 41 m")
		&& Open[At + 3] == TEXT("  Drudge Skulker 66 m"));
	F.bExpandAll = true;
	const TArray<FRow> Expanded = Rows(Objects, F, {TEXT("drudge skulker")});
	TestTrue(TEXT("Expand All: one row per object, no group rows"), Expanded.Num() == Objects.Num() && !Expanded.ContainsByPredicate([](const FRow& R) { return R.bGroup || R.bMember; }));
	TestEqual(TEXT("Expand All: a fellow still Fellow: <name>"), Expanded.FindByPredicate([](const FRow& R) { return R.Guid == 3; })->Text, FString(TEXT("Fellow: Borelean")));
	// Grouped by name without case.
	TArray<FObject> Case = {Obj(1, TEXT("drudge skulker"), EKind::Monster, 5.0), Obj(2, TEXT("Drudge Skulker"), EKind::Monster, 6.0)};
	TestEqual(TEXT("names grouped without case"), Texts(Rows(Case, FFilter(), {})), TArray<FString>{TEXT("> drudge skulker (2) 5 m")});
	return true;
}

// Step 5: the four orders, each with ties; the kind boxes; the name filter; the range.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUINearbyOrdersTest, "ACE.Personal.UI.FindTarget.Nearby.Orders",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUINearbyOrdersTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUINearby;
	using namespace PersonalUINearbyTests;
	// Default: by kind (players and fellows, monsters, NPCs, vendors, portals, lifestones, corpses, signs, the rest), then distance, then name.
	TArray<FObject> A = {Obj(1, TEXT("Banner"), EKind::Other, 1.0), Obj(2, TEXT("Sign"), EKind::Sign, 2.0), Obj(3, TEXT("Corpse"), EKind::Corpse, 3.0),
		Obj(4, TEXT("Stone"), EKind::Lifestone, 4.0), Obj(5, TEXT("Portal"), EKind::Portal, 5.0), Obj(6, TEXT("Seller"), EKind::Vendor, 6.0), Obj(7, TEXT("Crier"), EKind::Npc, 7.0),
		Obj(8, TEXT("Zed"), EKind::Monster, 8.0), Obj(9, TEXT("Abe"), EKind::Monster, 8.0), Obj(10, TEXT("Fellow"), EKind::Fellow, 9.0), Obj(11, TEXT("Player"), EKind::Player, 10.0),
		Obj(12, TEXT("Door"), EKind::Door, 0.5)};
	SortObjects(A, ESort::Default, {});
	TestEqual(TEXT("Default: kind, then distance, then name (a tie at 8 m: Abe before Zed)"), Names(A), TArray<FString>{TEXT("10"), TEXT("11"), TEXT("9"), TEXT("8"), TEXT("7"), TEXT("6"),
		TEXT("5"), TEXT("4"), TEXT("3"), TEXT("2"), TEXT("12"), TEXT("1")});
	TArray<FObject> B = {Obj(1, TEXT("Beta"), EKind::Other, 10.0), Obj(2, TEXT("alpha"), EKind::Other, 10.0), Obj(3, TEXT("Gamma"), EKind::Other, 5.0), Obj(4, TEXT("Alpha"), EKind::Other, 10.0)};
	SortObjects(B, ESort::Distance, {});
	TestEqual(TEXT("Distance: nearest first, a tie by name without case, then by id"), Names(B), TArray<FString>{TEXT("3"), TEXT("2"), TEXT("4"), TEXT("1")});
	TArray<FObject> C = {Obj(1, TEXT("Beta"), EKind::Other, 1.0), Obj(2, TEXT("alpha"), EKind::Other, 9.0), Obj(3, TEXT("Alpha"), EKind::Other, 3.0)};
	SortObjects(C, ESort::Name, {});
	TestEqual(TEXT("Name: without case, a tie by distance"), Names(C), TArray<FString>{TEXT("3"), TEXT("2"), TEXT("1")});
	// Relevance: Oracle of Dereth's score.
	const double Never = TNumericLimits<double>::Max();
	TestEqual(TEXT("Relevance: a monster seen 3 s ago, unique, at 20 m: 1000 + 350 + 300 + 200"), Relevance(Obj(1, TEXT("Mite"), EKind::Monster, 20.0), true, 3.0), 1850.0);
	TestEqual(TEXT("Relevance: newness 600 at 10 s, 250 at 20 s, 0 at 40 s"), FString::Printf(TEXT("%.0f %.0f %.0f"), Relevance(Obj(1, TEXT("M"), EKind::Monster, 0.0), false, 10.0),
		Relevance(Obj(1, TEXT("M"), EKind::Monster, 0.0), false, 20.0), Relevance(Obj(1, TEXT("M"), EKind::Monster, 0.0), false, 40.0)), FString(TEXT("1300 950 700")));
	TestEqual(TEXT("Relevance: a player -200, not unique-raised"), Relevance(Obj(1, TEXT("P"), EKind::Player, 0.0), true, 40.0), 200.0);
	TestEqual(TEXT("Relevance: an NPC unique, known 40 s: 500 + 180 + 400"), Relevance(Obj(1, TEXT("Crier"), EKind::Npc, 0.0), true, 40.0), 1080.0);
	TestEqual(TEXT("Relevance: a portal 120"), Relevance(Obj(1, TEXT("Gate Portal"), EKind::Portal, 0.0), false, 40.0), 120.0 + 650.0 + 400.0);
	TestEqual(TEXT("Relevance: a corpse -600, unique -300 (and +500 unique)"), FString::Printf(TEXT("%.0f %.0f"), Relevance(Obj(1, TEXT("Corpse"), EKind::Corpse, 0.0), false, 40.0),
		Relevance(Obj(1, TEXT("Corpse"), EKind::Corpse, 0.0), true, 40.0)), FString(TEXT("-200 600")));
	TestEqual(TEXT("Relevance: a lever +900, an altar key +900 +650"), FString::Printf(TEXT("%.0f %.0f"), Relevance(Obj(1, TEXT("Rusty LEVER"), EKind::Other, 0.0), false, 40.0),
		Relevance(Obj(1, TEXT("Altar Key"), EKind::Other, 0.0), false, 40.0)), FString(TEXT("1600 2250")));
	TestEqual(TEXT("Relevance: long known (not a player, monster or corpse): less 2 a second past 60 s, at most 500"), FString::Printf(TEXT("%.0f %.0f"),
		Relevance(Obj(1, TEXT("Banner"), EKind::Other, 0.0), false, 100.0), Relevance(Obj(1, TEXT("Banner"), EKind::Other, 0.0), false, Never)), FString(TEXT("620 200")));
	TestEqual(TEXT("Relevance: an Exploration Marker +450"), Relevance(Obj(1, TEXT("Exploration Marker"), EKind::Other, 0.0), false, 40.0), 850.0);
	TestEqual(TEXT("Relevance: 's Legendary and pets -2500"), FString::Printf(TEXT("%.0f"), Relevance(Obj(1, TEXT("Gvbz's Legendary Wolf"), EKind::Monster, 0.0), false, 40.0)), FString(TEXT("-1800")));
	FObject Pet = Obj(1, TEXT("Wolf"), EKind::Monster, 0.0);
	Pet.bPet = true;
	TestEqual(TEXT("Relevance: a pet -2500"), Relevance(Pet, false, 40.0), -1800.0);
	TestEqual(TEXT("Relevance: nearer is higher (400 / (1 + m / 20))"), Relevance(Obj(1, TEXT("M"), EKind::Monster, 60.0), false, 40.0), 400.0);
	// Relevance as an order: score, then distance, then name; unique counted over the list.
	TArray<FObject> D = {Obj(1, TEXT("Skulker"), EKind::Monster, 10.0), Obj(2, TEXT("Skulker"), EKind::Monster, 10.0), Obj(3, TEXT("Mite"), EKind::Monster, 30.0),
		Obj(4, TEXT("Banner"), EKind::Other, 5.0), Obj(5, TEXT("Abe"), EKind::Player, 1.0)};
	TMap<int32, double> Ages = {{1, 100.0}, {2, 100.0}, {3, 100.0}, {4, 2.0}};
	SortObjects(D, ESort::Relevance, Ages);
	TestEqual(TEXT("Relevance order: the new banner, the unique Mite, the two Skulkers (a tie: by id), the player"), Names(D), TArray<FString>{TEXT("4"), TEXT("3"), TEXT("1"), TEXT("2"), TEXT("5")});
	// The kind boxes and the name filter.
	TArray<FObject> G = Grounds();
	SortObjects(G, ESort::Distance, {});
	FFilter F;
	F.bExpandAll = true;
	F.bShow[0] = false;
	TestFalse(TEXT("Players off: no players or fellows"), Rows(G, F, {}).ContainsByPredicate([](const FRow& R) { return R.Guid <= 3; }));
	F.bShow[0] = true;
	F.bShow[1] = false;
	TestFalse(TEXT("Monsters off: no monsters"), Rows(G, F, {}).ContainsByPredicate([](const FRow& R) { return R.Guid >= 4 && R.Guid <= 9; }));
	F.bShow[1] = true;
	F.bShow[2] = false;
	TestEqual(TEXT("Other off: players, fellows and monsters only"), Rows(G, F, {}).Num(), 9);
	F.bShow[2] = true;
	F.Name = TEXT("  dummy ");
	TestEqual(TEXT("the name filter, without case, trimmed"), Texts(Rows(G, F, {})), TArray<FString>{TEXT("Testing Dummy 20 m"), TEXT("Testing Dummy 90 m")});
	F.bExpandAll = false;
	TestEqual(TEXT("the name filter with groups"), Texts(Rows(G, F, {})), TArray<FString>{TEXT("> Testing Dummy (2) 20 m")});
	// The range: Detection Range of Options.
	{
		FScope Scope;
		PersonalUIFindTarget::SetRange(40, TEXT("test"));
		Build(TEXT("test"));
		TestTrue(TEXT("the range: nothing past Detection Range (40 m)"), Objects().Num() > 0 && !Objects().ContainsByPredicate([](const FObject& O) { return O.Meters > 40.0; }));
		PersonalUIFindTarget::SetRange(240, TEXT("test"));
		Build(TEXT("test"));
		TestEqual(TEXT("the range at 240 m: all"), Objects().Num(), Grounds().Num());
	}
	return true;
}

// Steps 2, 6 and 7: the tab first and in front when it opens, the four tabs fit; a row's click, a group row's click, the triangle, a double
// click; the scroll place and the open groups across a build; a held row keeps its place; builds only with Nearby in front.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUINearbyWindowTest, "ACE.Personal.UI.FindTarget.Nearby.Window",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUINearbyWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUINearby;
	using namespace PersonalUINearbyTests;
	using namespace PersonalUIFindTargetWindow;
	FWindowScope Scope;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIWindows::CloseAll();
		PersonalUIScale::SetTestStep(Step);
		PersonalUIWindows::Desk().SetScreen(FIntPoint(PersonalUISizes::CssPx(1600.f, Step), PersonalUISizes::CssPx(1200.f, Step)), Step);
		Open(TEXT("test"));
		const TSharedPtr<SPersonalUIFindTargetWindow> W = Scope.Window();
		if (!TestTrue(FString::Printf(TEXT("%d%%: the window"), Step), W.IsValid() && W->GetTabRow().IsValid()))
		{
			return false;
		}
		W->SlatePrepass(1.f);
		const auto Tabs = W->GetTabRow()->GetTabs();
		const FIntRect CloseRect = W->GetPlaced()[TEXT("close")];
		// The last tab's right end as the row lays it out (pixels): before Close.
		const FIntRect RowRect = W->GetPlaced()[TEXT("tabs")];
		const float F = PersonalUIScale::Factor();
		FArrangedChildren Arranged(EVisibility::All);
		W->GetTabRow()->ArrangeChildren(FGeometry::MakeRoot(FVector2D(RowRect.Width() / F, RowRect.Height() / F), FSlateLayoutTransform()), Arranged);
		int32 Need = 0;
		for (int32 I = 0; I < Arranged.Num(); ++I)
		{
			if (Arranged[I].Widget == StaticCastSharedPtr<SWidget>(Tabs.Last()))
			{
				const FGeometry& G = Arranged[I].Geometry;
				// The row lays its tabs out in pixels.
				Need = RowRect.Min.X + FMath::CeilToInt(G.GetAbsolutePosition().X + G.GetAbsoluteSize().X);
			}
		}
		TestTrue(FString::Printf(TEXT("%d%%: four tabs, Nearby first, the window 460 css px wide"), Step), Tabs.Num() == 4 && FString(TabName(ETab(0))) == TEXT("Nearby")
			&& PersonalUIWindows::Desk().Rect(PersonalUIFindTarget::WindowId).Width() == PersonalUISizes::CssPx(452.f, Step) + 2 * PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step));
		TestTrue(FString::Printf(TEXT("%d%%: the four tabs fit before Close (the last ends at %d, Close at %d)"), Step, Need, CloseRect.Min.X), Need > 0 && Need <= CloseRect.Min.X);
		TestEqual(FString::Printf(TEXT("%d%%: Nearby in front"), Step), Tab(), ETab::Nearby);
		Close(TEXT("test"));
	}
	PersonalUIScale::SetTestStep(100);
	PersonalUIWindows::Desk().SetScreen(FIntPoint(1600, 1200), 100);
	Open(TEXT("test"));
	TSharedPtr<SPersonalUIFindTargetWindow> W = Scope.Window();
	TestEqual(TEXT("the list at first: Relevance, all closed"), PersonalUIFindTarget::Options().NearbySort, 3);
	W->SetNearbySort(int32(ESort::Distance));
	TestTrue(TEXT("rows built"), W->GetNearbyRows().Num() > 0 && W->GetNearbyWidgets().Num() == W->GetNearbyRows().Num());
	// A click on an object's row: selected in the world and set as the destination.
	const int32 Fellow = W->GetNearbyRows().IndexOfByPredicate([](const FRow& R) { return R.Guid == 3; });
	Scope.Out.Reset();
	W->ClickNearbyRow(Fellow);
	TestTrue(TEXT("a row's click selects its object and sets the destination"), W->GetNearbySelected() == 3 && Scope.Out.Contains(TEXT("select 3")) && PersonalUIMapDestination::Has()
		&& PersonalUIMapDestination::Get().Coordinates.Equals(ACEWaypoint::Coordinates(Obj(3, TEXT(""), EKind::Fellow, 22.0).Position), 1e-9));
	// A group row's click: its nearest member.
	const int32 Group = W->GetNearbyRows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("drudge skulker"); });
	Scope.Out.Reset();
	W->ClickNearbyRow(Group);
	TestTrue(TEXT("a group row's click selects its nearest member"), W->GetNearbySelected() == 5 && Scope.Out.Contains(TEXT("select 5")));
	TestTrue(TEXT("the group row shows selected"), W->GetNearbyWidgets()[Group]->IsSelected());
	// The triangle opens and closes the group and selects nothing more.
	Scope.Out.Reset();
	W->ToggleNearbyGroup(Group);
	TestTrue(TEXT("the triangle opens the group: its three members follow it"), W->GetNearbyRows()[Group].bOpen && W->GetNearbyRows().Num() > Group + 3 && W->GetNearbyRows()[Group + 1].bMember
		&& W->GetNearbyRows()[Group + 3].bMember && Scope.Out.IsEmpty());
	TestTrue(TEXT("the open group's row draws its triangle down"), W->GetNearbyWidgets()[Group]->IsGroup() && W->GetNearbyWidgets()[Group]->IsOpen() && W->GetNearbyWidgets()[Group]->TrianglePx().Width() == 10);
	W->ClickNearbyRow(Group + 2);
	TestTrue(TEXT("a member's click selects it (gold), not its group"), W->GetNearbySelected() == 4 && W->GetNearbyWidgets()[Group + 2]->IsSelected() && !W->GetNearbyWidgets()[Group]->IsSelected());
	// Open groups and the scroll place across builds.
	const int32 Shown = W->GetNearbyRows().Num();
	const int32 MadeBefore = W->NearbyWidgetBuilds();
	TArray<FObject> Moved = Grounds();
	for (FObject& O : Moved)
	{
		O.Meters += 0.3;
	}
	SetObjectsForTests(Moved);
	Scope.At(Scope.Now + 1.0);
	W = Scope.Window();
	TestTrue(TEXT("a build a second later: the group still open, the rows not made again for new distances"), W->GetNearbyRows().Num() == Shown && W->GetNearbyRows()[Group].bOpen
		&& W->NearbyWidgetBuilds() == MadeBefore);
	W->ToggleNearbyGroup(Group);
	TestFalse(TEXT("the triangle closes the group"), W->GetNearbyRows()[Group].bOpen);
	// A long list scrolled: its place kept across a build with one more object.
	TArray<FObject> Many = Grounds();
	for (int32 I = 0; I < 40; ++I)
	{
		Many.Add(Obj(100 + I, *FString::Printf(TEXT("Mite %02d"), I), EKind::Monster, 100.0 + I));
	}
	SetObjectsForTests(Many);
	W->BuildNearbyNow(TEXT("test"));
	W->SlatePrepass(1.f);
	W->GetNearbyBox()->SetOffsetPx(320.f);
	Many.Add(Obj(200, TEXT("Late Mite"), EKind::Monster, 200.0));
	SetObjectsForTests(Many);
	Scope.At(Scope.Now + 1.0);
	W = Scope.Window();
	TestEqual(TEXT("the scroll place kept across a build"), W->GetNearbyBox()->GetOffsetPx(), 320.f);
	// A press held on a row: no new rows until its release (the row under the pointer stays).
	const int32 MadeHeld = W->NearbyWidgetBuilds();
	TSharedPtr<SPersonalUINearbyRow> Held = W->GetNearbyWidgets()[0];
	const FGeometry G = FGeometry::MakeRoot(FVector2D(400.0, 32.0), FSlateLayoutTransform());
	Held->OnMouseButtonDown(G, FPointerEvent(0, FVector2D(200.0, 10.0), FVector2D(200.0, 10.0), TSet<FKey>{EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
	Many.Add(Obj(201, TEXT("Later Mite"), EKind::Monster, 1.0));
	SetObjectsForTests(Many);
	Scope.At(Scope.Now + 1.0);
	W = Scope.Window();
	TestTrue(TEXT("held: the rows stay"), W->NearbyWidgetBuilds() == MadeHeld && W->GetNearbyWidgets()[0] == Held);
	Held->OnMouseButtonUp(G, FPointerEvent(0, FVector2D(200.0, 10.0), FVector2D(200.0, 10.0), TSet<FKey>(), EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
	W = Scope.Window();
	TestTrue(TEXT("released: the rows made at the next frame"), W->NearbyWidgetBuilds() == MadeHeld + 1);
	return true;
}

// Steps 3 and 7: no build with the window closed or another tab in front; about one a second with Nearby in front.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUINearbyBuildsTest, "ACE.Personal.UI.FindTarget.Nearby.Builds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUINearbyBuildsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUINearby;
	using namespace PersonalUINearbyTests;
	using namespace PersonalUIFindTargetWindow;
	FWindowScope Scope;
	const int32 Start = BuildCount();
	for (int32 I = 0; I < 5; ++I)
	{
		Scope.At(Scope.Now + 1.0);
		PersonalUIFindTarget::Tick();
	}
	TestEqual(TEXT("window closed: no build in 5 s"), BuildCount(), Start);
	Open(TEXT("test"));
	TSharedPtr<SPersonalUIFindTargetWindow> W = Scope.Window();
	TestEqual(TEXT("opened on Nearby: one build at once"), BuildCount(), Start + 1);
	for (int32 I = 0; I < 8; ++I)
	{
		Scope.At(Scope.Now + 0.125);
		Scope.Window();
	}
	TestEqual(TEXT("eight frames in one second: one more build"), BuildCount(), Start + 2);
	W->ShowTab(ETab::Detected, TEXT("test"));
	const int32 Before = BuildCount();
	for (int32 I = 0; I < 40; ++I)
	{
		Scope.At(Scope.Now + 0.125);
		Scope.Window();
	}
	TestEqual(TEXT("Detected in front for 5 s: no build"), BuildCount(), Before);
	W->ShowTab(ETab::Nearby, TEXT("test"));
	TestEqual(TEXT("Nearby in front again: a build at once"), BuildCount(), Before + 1);
	Close(TEXT("test"));
	TestEqual(TEXT("closed: the objects dropped"), Objects().Num(), 0);
	for (int32 I = 0; I < 5; ++I)
	{
		Scope.At(Scope.Now + 1.0);
		PersonalUIFindTarget::Tick();
	}
	TestEqual(TEXT("closed again: no build"), BuildCount(), Before + 1);
	// First-seen times: what was there at the first build is not new; what came after is.
	Open(TEXT("test"));
	Scope.Window();
	TestTrue(TEXT("there at the first build: not known when it came"), AgeOf(1) > 1.0e9);
	TArray<FObject> More = Grounds();
	More.Add(Obj(50, TEXT("New Mite"), EKind::Monster, 10.0));
	SetObjectsForTests(More);
	Scope.At(Scope.Now + 1.0);
	Scope.Window();
	Scope.At(Scope.Now + 3.0);
	TestEqual(TEXT("came after: first seen at its build"), AgeOf(50), 3.0);
	return true;
}

// Step 7: the cost of one build with 512 objects (the build and the rows from it).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUINearbyCostTest, "ACE.Personal.UI.FindTarget.Nearby.Cost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUINearbyCostTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUINearby;
	using namespace PersonalUINearbyTests;
	FScope Scope;
	TArray<FObject> Lots;
	const EKind Kinds[] = {EKind::Monster, EKind::Npc, EKind::Player, EKind::Other, EKind::Corpse, EKind::Portal};
	for (int32 I = 0; I < 600; ++I)
	{
		Lots.Add(Obj(1000 + I, *FString::Printf(TEXT("Thing %d"), I % 97), Kinds[I % 6], double((I * 37) % 240)));
	}
	SetObjectsForTests(Lots);
	for (const int32 Sort : {0, 1, 2, 3})
	{
		PersonalUIFindTarget::SetNearbySort(Sort, TEXT("test"));
		double Best = 1.0e9, RowsBest = 1.0e9;
		for (int32 Pass = 0; Pass < 5; ++Pass)
		{
			Scope.At(Scope.Now + 1.0);
			Build(TEXT("test"));
			Best = FMath::Min(Best, LastBuildSeconds());
			const double T0 = FPlatformTime::Seconds();
			const TArray<FRow> R = Rows(Objects(), FFilter(), {});
			RowsBest = FMath::Min(RowsBest, FPlatformTime::Seconds() - T0);
		}
		TestEqual(TEXT("512 objects at most"), Objects().Num(), Cap);
		AddInfo(FString::Printf(TEXT("%s: one build of 512 objects %.3f ms, its rows %.3f ms (best of 5)"), SortName(ESort(Sort)), Best * 1000.0, RowsBest * 1000.0));
		TestTrue(TEXT("well under a frame (5 ms)"), Best + RowsBest < 0.005);
	}
	return true;
}

// Step 5: the order, the three boxes and Expand All are kept with the window's other options (per character, UIHud.json "FindTarget").
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUINearbyKeptTest, "ACE.Personal.UI.FindTarget.Nearby.Kept",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUINearbyKeptTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFindTarget;
	const FString HudPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUINearbyKept.hud.json");
	IFileManager::Get().Delete(*HudPath, false, true, true);
	PersonalUIHud::SetSavePathForTests(HudPath);
	ON_SCOPE_EXIT
	{
		PersonalUIHud::SetCharacterForTests(FString());
		PersonalUIHud::SetSavePathForTests(FString());
		IFileManager::Get().Delete(*HudPath, false, true, true);
		ResetForTests();
	};
	PersonalUIHud::ReloadForTests();
	PersonalUIHud::SetCharacterForTests(TEXT("test/nearby"));
	ReloadState();
	const FOptions First = Options();
	TestTrue(TEXT("first values: Relevance, Expand All off, the three boxes ticked"), First.NearbySort == 3 && !First.bNearbyExpand && First.bNearbyPlayers && First.bNearbyMonsters && First.bNearbyOther);
	SetNearbySort(1, TEXT("test"));
	SetNearbyExpand(true, TEXT("test"));
	SetNearbyShow(1, false, TEXT("test"));
	SetNearbyShow(2, false, TEXT("test"));
	PersonalUIHud::ReloadForTests();
	PersonalUIHud::SetCharacterForTests(TEXT("test/nearby"));
	ReloadState();
	const FOptions& O = Options();
	TestTrue(TEXT("read back"), O.NearbySort == 1 && O.bNearbyExpand && O.bNearbyPlayers && !O.bNearbyMonsters && !O.bNearbyOther);
	const FState Odd = FromJson(ToJson(FState()));
	TestEqual(TEXT("a file without them: the first values"), Odd.Options.NearbySort, 3);
	return true;
}

namespace PersonalUINearbyTests
{
	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[Y * W + X]; }
	};

	FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size)
	{
		FPicture Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false);
		const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(1.f)[Content];
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			Renderer.DrawWidget(Target, Root, FVector2D(Size), 0.f);
		}
		FlushRenderingCommands();
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Out.Pixels);
		Out.W = Size.X;
		Out.H = Size.Y;
		Target->ReleaseResource();
		return Out;
	}

	bool SavePng(const FString& Path, const FPicture& Picture)
	{
		TArray<FColor> Opaque = Picture.Pixels;
		for (FColor& P : Opaque)
		{
			P.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Picture.W, Picture.H, Opaque, Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Png, *Path);
	}

	FString PictureDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI");
	}

	FString ThemeDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUITheme="), Dir) ? Dir : FString();
	}
}

// Step 7: pictures (-RenderOffscreen) at the five test steps: Nearby with its groups closed, with the Skulkers open and a member selected,
// and with Expand All; against Reference/<step>/FindTarget_Nearby_*.png.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUINearbyPicturesTest, "ACE.Personal.UI.FindTarget.Nearby.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUINearbyPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUINearby;
	using namespace PersonalUINearbyTests;
	using namespace PersonalUIFindTargetWindow;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FPersonalUIStyle::SetDataDirForTests(FString());
	FWindowScope Scope;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		for (const TCHAR* State : {TEXT("Closed"), TEXT("Open"), TEXT("Expand")})
		{
			PersonalUIWindows::CloseAll();
			PersonalUIScale::SetTestStep(Step);
			PersonalUIWindows::Desk().SetScreen(FIntPoint(PersonalUISizes::CssPx(1600.f, Step), PersonalUISizes::CssPx(1200.f, Step)), Step);
			PersonalUIFindTarget::SetNearbySort(int32(ESort::Distance), TEXT("test"));
			PersonalUIFindTarget::SetNearbyExpand(FString(State) == TEXT("Expand"), TEXT("test"));
			Open(TEXT("test"));
			TSharedPtr<SPersonalUIFindTargetWindow> W = Scope.Window();
			if (!TestTrue(TEXT("the window"), W.IsValid()))
			{
				return false;
			}
			if (FString(State) == TEXT("Open"))
			{
				const int32 Group = W->GetNearbyRows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("drudge skulker"); });
				W->ToggleNearbyGroup(Group);
				W->ClickNearbyRow(Group + 2);
			}
			const FIntPoint Size = PersonalUIWindows::Desk().Rect(PersonalUIFindTarget::WindowId).Size();
			const TSharedRef<SWidget> Content = W.ToSharedRef();
			Render(Content, Size);
			const FPicture Pic = Render(Content, Size);
			const FString Name = FString::Printf(TEXT("FindTarget_Nearby_%s"), State);
			const FString Base = PictureDir() / TEXT("FindTarget") / FString::Printf(TEXT("%d/%s"), Step, *Name);
			TestTrue(FString::Printf(TEXT("%d%%: %s saved"), Step, *Name), SavePng(Base + TEXT(".png"), Pic));
			// The triangles drew in gold: gold pixels in the lead space of the rows.
			int32 Gold = 0;
			for (int32 Y = 0; Y < Pic.H; ++Y)
			{
				for (int32 X = 0; X < FMath::Min(Pic.W, PersonalUISizes::CssPx(60.f, Step)); ++X)
				{
					const FColor C = Pic.At(X, Y);
					Gold += C.R > 170 && C.G > 140 && C.B < 140 && C.R > C.B + 50 ? 1 : 0;
				}
			}
			if (FString(State) != TEXT("Expand"))
			{
				TestTrue(FString::Printf(TEXT("%d%%: %s: the gold triangles drew (%d pixels)"), Step, *Name, Gold), Gold > 20);
			}
			PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Name, Pic, Base);
			Close(TEXT("test"));
		}
	}
	return true;
}
#endif
