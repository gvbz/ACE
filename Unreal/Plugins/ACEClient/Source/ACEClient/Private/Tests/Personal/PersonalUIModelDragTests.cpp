#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/App.h"
#include "Misc/ScopeExit.h"
#include "ACECharacterCreation.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Engine/Engine.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPick.h"
#include "Personal/UI/PersonalUIBackpackRig.h"

/**
 * New interface, dragging on the model (2026-12-03): picking the worn item under a point of the Backpack page's model, the
 * presses on the model, its tooltip, and what a drop on the model does.
 */
namespace PersonalUIModelDragTests
{
	constexpr int32 Player = 0x50000001;

	FACEWorldObject Worn(int32 Guid, const TCHAR* Name, int64 Location, int32 Priority)
	{
		FACEWorldObject O;
		O.Guid = Guid;
		O.Name = Name;
		O.ValidLocations = Location;
		O.CurrentWieldedLocation = Location;
		O.WielderId = Player;
		O.ClothingPriority = Priority;
		O.bHasClothingPriority = Priority != 0;
		return O;
	}

	/** A game world with its game instance: the client and its session. */
	struct FWorld
	{
		UWorld* World = nullptr;
		UGameInstance* GI = nullptr;
		FWorld()
		{
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			GI = NewObject<UGameInstance>(GEngine);
			World->SetGameInstance(GI);
			Context.OwningGameInstance = GI;
			Context.SetCurrentWorld(World);
			GI->Init();
		}
		~FWorld()
		{
			GI->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

// The part to region table, a ray against triangles (hit and miss), the outermost worn item of a region by Thwargle's
// FindUpperEquippedItem, and the pick through the actions' environment (a ray that misses picks nothing).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIModelDragPickTest, "ACE.Personal.UI.ModelDrag.Pick",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIModelDragPickTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIModelDragTests;
	using namespace PersonalUIBackpackPick;

	// The table as copied: every Setup part of a human figure (0 to 16) in one region, none past it.
	struct FPartCase
	{
		int32 Part;
		int64 Mask;
	};
	const FPartCase Parts[] = {{16, 0x1}, {9, 0x202}, {0, 0x404}, {10, 0x808}, {13, 0x808}, {11, 0x1010}, {14, 0x1010}, {12, 0x20}, {15, 0x20},
		{1, 0x2040}, {5, 0x2040}, {2, 0x4080}, {6, 0x4080}, {3, 0x100}, {4, 0x100}, {7, 0x100}, {8, 0x100}, {17, 0}, {-1, 0}, {INDEX_NONE, 0}};
	for (const FPartCase& C : Parts)
	{
		TestEqual(FString::Printf(TEXT("part %d: region mask"), C.Part), RegionMaskOfPart(C.Part), C.Mask);
	}
	TestEqual(TEXT("nine regions"), Regions().Num(), 9);
	int64 All = 0;
	for (const FRegion& R : Regions())
	{
		All |= R.Mask;
	}
	TestEqual(TEXT("the regions hold the clothing and armor bits only (no weapon, shield, jewelry, cloak, trinket, ammunition, sigil)"), All, int64(0x7FFF));

	// A ray against a triangle at Y = 100: through it, beside it, away from it, along its plane.
	{
		const FVector A(-10, 100, -10), B(10, 100, -10), C(0, 100, 10);
		double T = 0.0;
		TestTrue(TEXT("a ray through the triangle hits it"), RayHitsTriangle(FVector::ZeroVector, FVector(0, 1, 0), A, B, C, T));
		TestTrue(TEXT("at its distance"), FMath::IsNearlyEqual(T, 100.0, 1.0e-6));
		TestFalse(TEXT("a ray beside the triangle misses"), RayHitsTriangle(FVector(50, 0, 0), FVector(0, 1, 0), A, B, C, T));
		TestFalse(TEXT("a ray away from the triangle misses"), RayHitsTriangle(FVector::ZeroVector, FVector(0, -1, 0), A, B, C, T));
		TestFalse(TEXT("a ray along its plane misses"), RayHitsTriangle(FVector(-50, 100, 0), FVector(1, 0, 0), A, B, C, T));
		TestTrue(TEXT("both sides: from behind it hits too"), RayHitsTriangle(FVector(0, 200, 0), FVector(0, -1, 0), A, B, C, T));
	}
	TestEqual(TEXT("no actor: the trace finds no part"), TraceFigure(nullptr, FVector::ZeroVector, FVector(0, 1, 0)).Part, int32(INDEX_NONE));

	// The outermost worn item of a region: Thwargle's FindUpperEquippedItem through the bridge, on a session with worn items.
	FWorld W;
	UACEClientSubsystem* Client = W.GI->GetSubsystem<UACEClientSubsystem>();
	if (!TestTrue(TEXT("the client and its session"), Client && Client->GetSession().IsValid()))
	{
		return false;
	}
	FACESession& Session = *Client->GetSession();
	FPersonalNewInterface::SetInWorldForTests(Session, Player);
	constexpr int32 Shirt = 0x70000001, Breastplate = 0x70000002, Sword = 0x70000003, Pants = 0x70000004, Greaves = 0x70000005, Ring = 0x70000006, Helm = 0x70000007;
	FPersonalNewInterface::AddWorldObjectForTests(Session, Worn(Shirt, TEXT("Shirt"), ACEEquipMask::ChestWear | ACEEquipMask::UpperArmWear, ACECoverageMask::UnderwearChest | ACECoverageMask::UnderwearUpperArms));
	FPersonalNewInterface::AddWorldObjectForTests(Session, Worn(Breastplate, TEXT("Breastplate"), ACEEquipMask::ChestArmor, ACECoverageMask::OuterwearChest));
	FPersonalNewInterface::AddWorldObjectForTests(Session, Worn(Sword, TEXT("Sword"), ACEEquipMask::MeleeWeapon, 0));
	FPersonalNewInterface::AddWorldObjectForTests(Session, Worn(Pants, TEXT("Pants"), ACEEquipMask::UpperLegWear | ACEEquipMask::LowerLegWear, ACECoverageMask::UnderwearUpperLegs | ACECoverageMask::UnderwearLowerLegs));
	// Armor with no priority counts as 127 (FindUpperEquippedItem): over the pants.
	FPersonalNewInterface::AddWorldObjectForTests(Session, Worn(Greaves, TEXT("Greaves"), ACEEquipMask::LowerLegArmor, 0));
	FPersonalNewInterface::AddWorldObjectForTests(Session, Worn(Ring, TEXT("Ring"), ACEEquipMask::FingerWearLeft, 0));
	UACEUIGameplayBinder* Binder = NewObject<UACEUIGameplayBinder>();
	Binder->Initialize(Client, nullptr, nullptr, nullptr);
	ON_SCOPE_EXIT { Binder->Shutdown(); };
	const TFunction<int32(int64)> Upper = [Binder](int64 Mask) { return FPersonalNewInterface::UpperWornItem(Binder, Mask); };
	TestEqual(TEXT("chest: the breastplate over the shirt"), ItemForPart(9, Upper), Breastplate);
	TestEqual(TEXT("upper arms: the shirt (nothing over it)"), ItemForPart(10, Upper), Shirt);
	TestEqual(TEXT("upper arms, the other side: the shirt"), ItemForPart(13, Upper), Shirt);
	TestEqual(TEXT("upper legs: the pants"), ItemForPart(5, Upper), Pants);
	TestEqual(TEXT("lower legs: the greaves (armor with no priority) over the pants"), ItemForPart(2, Upper), Greaves);
	TestEqual(TEXT("hands: bare skin, nothing"), ItemForPart(12, Upper), 0);
	TestEqual(TEXT("head: bare, nothing"), ItemForPart(16, Upper), 0);
	TestEqual(TEXT("a part outside the table: nothing"), ItemForPart(17, Upper), 0);
	FPersonalNewInterface::AddWorldObjectForTests(Session, Worn(Helm, TEXT("Helm"), ACEEquipMask::HeadWear, ACECoverageMask::Head));
	TestEqual(TEXT("head: the helm once worn"), ItemForPart(16, Upper), Helm);
	for (int32 Part = 0; Part <= 16; ++Part)
	{
		const int32 Item = ItemForPart(Part, Upper);
		TestTrue(FString::Printf(TEXT("part %d: never the sword or the ring"), Part), Item != Sword && Item != Ring);
	}

	// The pick through the actions' environment: the figure's part under the point, then its region's outermost item.
	int32 PartUnder = INDEX_NONE;
	FPersonalUIBackpackEnv Env;
	Env.ModelPartAt = [&PartUnder](FVector2D) { return PartUnder; };
	Env.UpperWorn = Upper;
	PersonalUIBackpack::SetEnvForTests(&Env);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetEnvForTests(nullptr); };
	PartUnder = 9;
	TestEqual(TEXT("a point on the chest picks the breastplate"), ItemAt(FVector2D(0.5, 0.4)), Breastplate);
	PartUnder = INDEX_NONE;
	TestEqual(TEXT("a ray that misses the figure picks nothing"), ItemAt(FVector2D(0.02, 0.02)), 0);
	PartUnder = 9;
	TestEqual(TEXT("a point outside the picture picks nothing"), ItemAt(FVector2D(1.2, 0.5)), 0);
	return true;
}

// A real character from the retail DAT files on the page's rig: the ray from the capture camera through the picture's middle hits
// the figure, one through a corner misses; the cost of one pick and the triangle count (for the report).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIModelDragFigureTest, "ACE.Personal.UI.ModelDrag.Figure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIModelDragFigureTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIModelDragTests;
	using namespace PersonalUIBackpackRig;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No rendering here: the figure is picked in the -RenderOffscreen group."));
		return true;
	}
	FWorld W;
	FRig Rig;
	ON_SCOPE_EXIT { Rig.Release(); };
	UACEDatSubsystem* Dat = W.GI->GetSubsystem<UACEDatSubsystem>();
	if (!Dat || !Dat->LoadDatDirectory(ACETestDatDirectory()))
	{
		AddInfo(TEXT("No retail DAT files on this computer: skipped."));
		return true;
	}
	UACEUIResourceResolver* R = NewObject<UACEUIResourceResolver>();
	R->Initialize(Dat);
	FACECharacterCreation Creation;
	FString Error;
	if (!TestTrue(TEXT("character creation read from the DAT files"), Creation.Load(*Dat->GetPortalDat(), Error)))
	{
		return false;
	}
	TArray<uint32> Heritages;
	Creation.Heritages.GetKeys(Heritages);
	Heritages.Sort();
	if (!TestTrue(TEXT("a heritage"), Heritages.Num() > 0) || !TestTrue(TEXT("the rig"), Rig.Ensure(W.World)))
	{
		return false;
	}
	for (const uint32 Heritage : Heritages)
	{
		Creation.SelectHeritage(Heritage);
		TArray<uint32> Sexes;
		Creation.Heritage()->Sexes.GetKeys(Sexes);
		Sexes.Sort();
		Creation.SelectSex(Sexes.Num() ? Sexes[0] : 1);
		FACEWorldObject Object;
		const FString Name = FString::Printf(TEXT("heritage %u"), Heritage);
		if (!TestTrue(Name + TEXT(": its appearance"), Creation.BuildAppearance(Object))
			|| !TestTrue(Name + TEXT(": put on the rig"), Rig.Apply(Object, R->ResolvePaperDollAnimation(int32(Heritage)))))
		{
			continue;
		}
		FVector Origin, Dir;
		TestTrue(Name + TEXT(": a ray from the capture camera"), Rig.RayAt(FVector2D(0.5, 0.5), Origin, Dir));
		TestTrue(Name + TEXT(": it starts at the camera"), Origin.Equals(Rig.GetFit().Camera, 0.01));
		TestTrue(Name + TEXT(": the middle of the picture looks straight ahead (+Y)"), Dir.Equals(FVector(0, 1, 0), 1.0e-4));
		TestEqual(Name + TEXT(": a corner of the picture misses the figure"), Rig.PartAt(FVector2D(0.02, 0.02)), int32(INDEX_NONE));
		TestEqual(Name + TEXT(": the other corner too"), Rig.PartAt(FVector2D(0.98, 0.98)), int32(INDEX_NONE));
		if (Heritage == 1)
		{
			TestEqual(Name + TEXT(" (a human): the chest is part 9, region 0x202"), Rig.PartAt(FVector2D(0.5, 0.3)), 9);
			TestEqual(Name + TEXT(" (a human): the head is part 16"), Rig.PartAt(FVector2D(0.5, 0.08)), 16);
		}
		// Down the middle: the parts and their regions (for the report).
		TArray<FString> Down;
		for (int32 Row = 1; Row < 20; ++Row)
		{
			const int32 Part = Rig.PartAt(FVector2D(0.5, Row / 20.0));
			Down.Add(Part == INDEX_NONE ? TEXT("-") : FString::Printf(TEXT("%d:%llX"), Part, PersonalUIBackpackPick::RegionMaskOfPart(Part)));
		}
		AddInfo(Name + TEXT(": parts down the middle (part:region): ") + FString::Join(Down, TEXT(" ")));
		// The cost: picks over a grid of the picture, one at a time.
		double Total = 0.0, Most = 0.0;
		int32 Picks = 0, Hits = 0;
		for (int32 Y = 0; Y < 20; ++Y)
		{
			for (int32 X = 0; X < 10; ++X)
			{
				Hits += Rig.PartAt(FVector2D((X + 0.5) / 10.0, (Y + 0.5) / 20.0)) != INDEX_NONE ? 1 : 0;
				const PersonalUIBackpackPick::FPickCost& Cost = PersonalUIBackpackPick::LastCost();
				Total += Cost.Seconds;
				Most = FMath::Max(Most, Cost.Seconds);
				++Picks;
			}
		}
		const PersonalUIBackpackPick::FPickCost& Cost = PersonalUIBackpackPick::LastCost();
		AddInfo(FString::Printf(TEXT("%s: one pick %.3f ms on average, %.3f ms at most (%d picks, %d on the figure); %d triangles in the figure, %d tested by the last pick"),
			*Name, Total * 1000.0 / FMath::Max(1, Picks), Most * 1000.0, Picks, Hits, Cost.TrianglesTotal, Cost.TrianglesTested));
		TestTrue(Name + TEXT(": the figure has triangles"), Cost.TrianglesTotal > 0);
		TestTrue(Name + TEXT(": the figure is picked across the picture"), Hits >= 10);
	}
	return true;
}
// What a drop on the model plans: a wearable item is worn (anything wearable, each of several), one mana stone or item used on a
// target is used on the character (before the notice), an item the model cannot take shows the notice; a worn item let go on it
// does nothing. The equipment places show no notice and use nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIModelDragDropPlanTest, "ACE.Personal.UI.ModelDrag.DropPlan",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIModelDragDropPlanTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIModelDragTests;
	using namespace PersonalUIBackpack;
	constexpr int32 Stone = 0x80000081, Helm = 0x80000082, Ring = 0x80000083, Gem = 0x80000084, Sword = 0x80000085, Kit = 0x80000086, Tunic = 0x80000090;
	FPersonalUIBackpackSnapshot S;
	S.bValid = true;
	S.PlayerGuid = Player;
	FPersonalUIBackpackPack& Main = S.Packs.AddDefaulted_GetRef();
	Main.Guid = Player;
	Main.bMain = true;
	Main.Slots = 102;
	for (const int32 Guid : {Stone, Helm, Ring, Gem, Sword, Kit})
	{
		FPersonalUIBackpackItem& It = Main.Items.AddDefaulted_GetRef();
		It.Guid = Guid;
		It.Count = Guid == Gem ? 5 : 1;
	}
	S.Worn.SetNum(Places().Num());
	S.Worn[FindPlace(TEXT("Chest"))].Guid = Tunic;
	FItemFacts Facts;
	Facts.ValidLocations = [](int32 Guid) -> int64
	{
		switch (Guid)
		{
		case Helm: return ACEEquipMask::HeadWear;
		case Ring: return ACEEquipMask::FingerWearLeft | ACEEquipMask::FingerWearRight;
		case Sword: return ACEEquipMask::MeleeWeapon;
		case Tunic: return ACEEquipMask::ChestWear;
		default: return 0;
		}
	};
	Facts.UsedOnTarget = [](int32 Guid) { return Guid == Stone || Guid == Kit; };
	FDropTarget Model;
	Model.Kind = EDropKind::Equip;
	Model.Place = INDEX_NONE;
	FDropTarget HeadPlace = Model;
	HeadPlace.Place = FindPlace(TEXT("Head"));
	auto Describe = [](const FDropPlan& Plan)
	{
		TArray<FString> Out;
		for (const FStep& Step : Plan.Steps)
		{
			Out.Add(FString::Printf(TEXT("%s %08X %llX"), Step.Kind == EStepKind::Wield ? TEXT("wield") : TEXT("other"), uint32(Step.Item), Step.Mask));
		}
		if (Plan.UseOnCharacter)
		{
			Out.Add(FString::Printf(TEXT("use %08X on the character"), uint32(Plan.UseOnCharacter)));
		}
		if (Plan.bCannotEquip)
		{
			Out.Add(CannotEquipText());
		}
		return FString::Join(Out, TEXT("; "));
	};
	auto Plan = [&](TArray<int32> Items, const FDropTarget& Target, int32 Amount = 0) { return Describe(PlanDrop(S, Items, Target, Facts, Amount)); };
	const FString Notice = CannotEquipText();
	TestEqual(TEXT("the notice's words"), Notice, FString(TEXT("That item cannot be equipped there.")));
	TestEqual(TEXT("a helm on the model: worn"), Plan({Helm}, Model), TEXT("wield 80000082 1"));
	TestEqual(TEXT("a sword on the model: wielded (anything wearable)"), Plan({Sword}, Model), TEXT("wield 80000085 100000"));
	TestEqual(TEXT("a ring on the model: worn"), Plan({Ring}, Model), TEXT("wield 80000083 C0000"));
	TestEqual(TEXT("a mana stone on the model: used on the character"), Plan({Stone}, Model), TEXT("use 80000081 on the character"));
	TestEqual(TEXT("an item used on a target on the model: used on the character"), Plan({Kit}, Model), TEXT("use 80000086 on the character"));
	TestEqual(TEXT("an item that cannot be worn on the model: the notice"), Plan({Gem}, Model), Notice);
	TestEqual(TEXT("several: each wearable worn, and the notice for the one that cannot be"), Plan({Helm, Gem, Ring}, Model),
		FString(TEXT("wield 80000082 1; wield 80000083 C0000; ")) + Notice);
	TestEqual(TEXT("a mana stone among several: not used; the notice"), Plan({Stone, Helm}, Model), FString(TEXT("wield 80000082 1; ")) + Notice);
	TestEqual(TEXT("a worn item let go on the model: nothing, no notice"), Plan({Tunic}, Model), TEXT(""));
	TestEqual(TEXT("an item that cannot be worn on an equipment place: nothing, no notice"), Plan({Gem}, HeadPlace), TEXT(""));
	TestEqual(TEXT("a mana stone on an equipment place: nothing"), Plan({Stone}, HeadPlace), TEXT(""));
	TestEqual(TEXT("a sword on the head's place: nothing, no notice"), Plan({Sword}, HeadPlace), TEXT(""));
	TestEqual(TEXT("part of a stack (the split box) on the model: nothing, as before"), Plan({Gem}, Model, 2), TEXT(""));
	FItemFacts NoUse = Facts;
	NoUse.UsedOnTarget = nullptr;
	TestEqual(TEXT("with no use fact: the mana stone gets the notice"), Describe(PlanDrop(S, TArray<int32>({Stone}), Model, NoUse)), Notice);
	return true;
}

// Fix round B (2026-12-03): the one check of a pending use against Thwargle's binder (FPersonalNewInterface::TakeUseTarget): nothing and
// false with no use pending; with one pending, true for every question, the source itself as its own target changes nothing (his rule),
// and Cancel ends it through his call.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIUseTargetBridgeTest, "ACE.Personal.UI.UseTarget.Bridge",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIUseTargetBridgeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIModelDragTests;
	using EAsk = FPersonalNewInterface::EUseTargetAsk;
	FWorld W;
	UACEClientSubsystem* Client = W.GI->GetSubsystem<UACEClientSubsystem>();
	if (!TestTrue(TEXT("the client and its session"), Client && Client->GetSession().IsValid()))
	{
		return false;
	}
	FACESession& Session = *Client->GetSession();
	FPersonalNewInterface::SetInWorldForTests(Session, Player);
	constexpr int32 Stone = 0x70000011, Vest = 0x70000012;
	FACEWorldObject StoneObject;
	StoneObject.Guid = Stone;
	StoneObject.Name = TEXT("Mana Stone");
	StoneObject.ContainerId = Player;
	FPersonalNewInterface::AddWorldObjectForTests(Session, StoneObject);
	FPersonalNewInterface::AddWorldObjectForTests(Session, Worn(Vest, TEXT("Vest"), ACEEquipMask::ChestArmor, ACECoverageMask::OuterwearChest));
	UACEUIGameplayBinder* Binder = NewObject<UACEUIGameplayBinder>();
	Binder->Initialize(Client, nullptr, nullptr, nullptr);
	ON_SCOPE_EXIT { Binder->Shutdown(); };
	TestFalse(TEXT("no binder: nothing pending"), FPersonalNewInterface::TakeUseTarget(nullptr, nullptr, Vest, EAsk::Complete));
	for (const EAsk Ask : {EAsk::Pending, EAsk::Complete, EAsk::CompleteOnCharacter, EAsk::Cancel})
	{
		TestFalse(TEXT("no use pending: the check says so and does nothing"), FPersonalNewInterface::TakeUseTarget(Binder, nullptr, Vest, Ask));
	}
	TestEqual(TEXT("still none pending"), Binder->GetPendingUseWithSourceGuid(), 0);
	FPersonalNewInterface::SetPendingUseForTests(Binder, Stone);
	TestTrue(TEXT("a use waits for its target"), FPersonalNewInterface::IsUseWithActive(Binder, nullptr));
	TestTrue(TEXT("pending: the question alone answers true"), FPersonalNewInterface::TakeUseTarget(Binder, nullptr, Vest, EAsk::Pending));
	TestEqual(TEXT("and changes nothing"), Binder->GetPendingUseWithSourceGuid(), Stone);
	TestTrue(TEXT("pending: the source itself as the target is taken (the click is the use's)"), FPersonalNewInterface::TakeUseTarget(Binder, nullptr, Stone, EAsk::Complete));
	TestEqual(TEXT("and his call does nothing with it: the use stays pending"), Binder->GetPendingUseWithSourceGuid(), Stone);
	TestTrue(TEXT("pending: Cancel answers true"), FPersonalNewInterface::TakeUseTarget(Binder, nullptr, Vest, EAsk::Cancel));
	TestEqual(TEXT("and his call ended the use"), Binder->GetPendingUseWithSourceGuid(), 0);
	TestFalse(TEXT("after it nothing is pending"), FPersonalNewInterface::TakeUseTarget(Binder, nullptr, Vest, EAsk::Pending));
	return true;
}

#endif
