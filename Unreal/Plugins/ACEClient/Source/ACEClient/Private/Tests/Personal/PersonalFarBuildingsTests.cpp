#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "ACETerrainPresenterComponent.h"
#include "ACETypes.h"
#include "Async/TaskGraphInterfaces.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"
#include "Dat/ACESetupMeshBuilder.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalFarBuildings.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalFarScenerySubsystem.h"
#include "Personal/PersonalFarTerrain.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalFarTerrainMesh.h"
#include "Personal/PersonalFarTerrainSubsystem.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Async/ParallelFor.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Personal/PersonalFarWindowsSubsystem.h"
#include "Personal/PersonalWorldPack.h"
#include "RenderingThread.h"
#include "Tests/ACETestDatDirectory.h"
#include "Tests/Personal/PersonalTestDatFingerprint.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

/** Gives the client a session with a place and a time, without a friend line in the client's headers. */
template <auto Session, auto Position, auto Time> struct TPersonalSessionAccess
{
	friend TSharedPtr<FACESession>& PersonalTestSessionOf(UACEClientSubsystem& Client) { return Client.*Session; }
	friend FACEPosition& PersonalTestPositionOf(FACESession& Of) { return Of.*Position; }
	friend void PersonalTestSetTime(FACESession& Of, double Ticks) { (Of.*Time)(Ticks, FPlatformTime::Seconds(), TEXT("test")); }
};
TSharedPtr<FACESession>& PersonalTestSessionOf(UACEClientSubsystem& Client);
FACEPosition& PersonalTestPositionOf(FACESession& Of);
void PersonalTestSetTime(FACESession& Of, double Ticks);
template struct TPersonalSessionAccess<&UACEClientSubsystem::Session, &FACESession::PlayerPosition, &FACESession::ApplyServerTime>;

namespace PersonalFarBuildingsTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	constexpr float WorldScale = 100.f;
	constexpr float BlockSize = 19200.f;
	const FIntPoint Holtburg(0xA9, 0xB4);

	uint32 KeyOf(FIntPoint Block) { return (uint32(Block.X) << 24) | (uint32(Block.Y) << 16); }

	/** The index of the real DAT files, made once for the tests here. */
	const PersonalWorldIndex::FIndex& Records()
	{
		static const PersonalWorldIndex::FIndex Index = []()
		{
			PersonalWorldIndex::FIndex Made;
			FACEDatDatabase Cell, Portal;
			const FString Directory = ACETestDatDirectory();
			if (Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat"))) PersonalWorldIndex::Build(Cell, Portal, Made);
			return Made;
		}();
		return Index;
	}
	FPersonalFarBuildings::FPtr MakeIndex()
	{
		TArray<PersonalWorldIndex::FBuilding> Buildings = Records().Buildings;
		TArray<PersonalWorldIndex::FModel> Models = Records().Models;
		return FPersonalFarBuildings::Make(MoveTemp(Buildings), MoveTemp(Models));
	}
}

/** The index by landblock: from a pack as from the records, every building once and in its info file's order, where the client puts it. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarBuildingsIndexTest, "ACE.Personal.FarScenery.BuildingIndex", PersonalFarBuildingsTests::Flags)
bool FPersonalFarBuildingsIndexTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarBuildingsTests;
	TestFalse(TEXT("A pack without the layer gives no index"), FPersonalFarBuildings::FromPack(FPersonalWorldPack()).IsValid());
	if (Records().Buildings.Num() == 0)
	{
		AddInfo(TEXT("DAT files not found; skipped"));
		return true;
	}
	FPersonalWorldPack Pack;
	const TArray<TConstArrayView<uint8>> Parts = {
		MakeArrayView(reinterpret_cast<const uint8*>(Records().Buildings.GetData()), Records().Buildings.Num() * sizeof(PersonalWorldIndex::FBuilding)),
		MakeArrayView(reinterpret_cast<const uint8*>(Records().Models.GetData()), Records().Models.Num() * sizeof(PersonalWorldIndex::FModel))};
	Pack.Set(EPersonalWorldLayer::Buildings, Parts);
	const FPersonalFarBuildings::FPtr Index = FPersonalFarBuildings::FromPack(Pack);
	if (!TestTrue(TEXT("The pack's layer gives the index"), Index.IsValid())) return false;
	int32 Count = 0, Wrong = 0;
	for (const auto& Block : Index->Blocks)
	{
		const auto Of = Index->Of(Block.Block);
		Count += Of.Num();
		for (const auto& Building : Of) Wrong += FIntPoint(Building.Landblock >> 8, Building.Landblock & 255) != Block.Block || Index->BoundsHeight(Building) > Block.Tallest ? 1 : 0;
	}
	TestEqual(TEXT("Every building is under its landblock once"), Count, Records().Buildings.Num());
	TestEqual(TEXT("and none is taller than its landblock's tallest"), Wrong, 0);
	TestEqual(TEXT("A landblock of the sea has none"), Index->Of(FIntPoint(0, 0)).Num(), 0);
	TestEqual(TEXT("Nor one off the map"), Index->Of(FIntPoint(-1, 300)).Num(), 0);

	const auto Source = PersonalFarSceneryPlacement::Open(ACETestDatDirectory());
	if (!TestTrue(TEXT("Placement data opens"), Source.IsValid())) return false;
	double Furthest = 0., Turned = 0.;
	int32 WrongModel = 0, Checked = 0;
	TArray<PersonalFarSceneryPlacement::FItem> Items;
	for (int32 I = 0; I < Index->Blocks.Num(); I += 7)
	{
		const FIntPoint Block = Index->Blocks[I].Block;
		const auto Of = Index->Of(Block);
		PersonalFarSceneryPlacement::PlaceBuildings(*Source, KeyOf(Block), Items);
		if (!TestEqual(TEXT("As many buildings as the info file"), Of.Num(), Items.Num())) break;
		for (int32 B = 0; B < Of.Num(); ++B, ++Checked)
		{
			WrongModel += Index->Models[Of[B].Model].Id != Items[B].SetupId ? 1 : 0;
			const FTransform Mine = PersonalFarBuildings::Place(Of[B], WorldScale);
			const FQuat4f Q(Items[B].Orientation);
			const FQuat Theirs = FACEPosition::AceQuatToUnreal(Q.W, FVector(Q.X, Q.Y, Q.Z)).GetNormalized();
			Furthest = FMath::Max(Furthest, FVector::Dist(Mine.GetLocation(), FACEPosition::AceVectorToUnreal(Items[B].OriginAc, WorldScale)));
			// By an axis each: the angle between two near-equal rotations is lost in the rounding of its cosine.
			for (const FVector& Axis : {FVector::ForwardVector, FVector::RightVector, FVector::UpVector})
				Turned = FMath::Max(Turned, FVector::Dist(Mine.GetRotation().RotateVector(Axis), Theirs.RotateVector(Axis)));
		}
	}
	TestEqual(TEXT("Every building has the info file's model, in its order"), WrongModel, 0);
	TestTrue(TEXT("It stands where the client puts it"), Furthest < .01);
	TestTrue(TEXT("and is turned as the client turns it: under 3 mm off, 30 m from its middle"), Turned * 3000. < .3);
	AddInfo(FString::Printf(TEXT("%d buildings in %d landblocks; %d checked: furthest %.4f cm, turned by at most %.3f cm at 30 m"), Index->Buildings.Num(), Index->Blocks.Num(), Checked, Furthest, Turned * 3000.));
	return !HasAnyErrors();
}

/**
 * Far buildings from the index in a bare game world: without a placed landblock, each as soon as its model is ready, by its height as
 * far as the far terrain's ground is exact (personal.FarTerrain.DetailRings); the switch from the placement to the index and the handoff to the client's own; and what waits for a
 * building's shell.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarBuildingsDrawTest, "ACE.Personal.FarScenery.Buildings", PersonalFarBuildingsTests::Flags)
bool FPersonalFarBuildingsDrawTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarBuildingsTests;
	if (Records().Buildings.Num() == 0)
	{
		AddInfo(TEXT("DAT files not found; skipped"));
		return true;
	}
	const FString Directory = ACETestDatDirectory();
	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	UGameInstance* Game = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(Game);
	Context.OwningGameInstance = Game;
	Context.SetCurrentWorld(World);
	Game->OnWorldChanged(nullptr, World);
	Game->Init();
	ON_SCOPE_EXIT { Game->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
	World->Tick(LEVELTICK_TimeOnly, .01f);
	auto* Dat = Game->GetSubsystem<UACEDatSubsystem>();
	auto* Far = World->GetSubsystem<UPersonalFarScenerySubsystem>();
	auto* Ground = World->GetSubsystem<UPersonalFarTerrainSubsystem>();
	auto* Windows = World->GetSubsystem<UPersonalFarWindowsSubsystem>();
	auto* Client = Game->GetSubsystem<UACEClientSubsystem>();
	if (!TestTrue(TEXT("The subsystems are there and the DAT files load"), Dat && Far && Ground && Windows && Client && Dat->LoadDatDirectory(Directory))) return false;
	FPersonalTestDatFingerprint OwnTiles(*Dat);
	IConsoleVariable* Radius = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarScenery.Radius"));
	IConsoleVariable* FogRule = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarScenery.FogRule"));
	IConsoleVariable* Detail = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarTerrain.DetailRings"));
	const int32 DetailBefore = Detail->GetInt();
	ON_SCOPE_EXIT
	{
		Windows->ClearRooms();
		Windows->ClearAll();
		Far->ClearAll();
		Radius->Set(0);
		FogRule->Set(-1);
		Detail->Set(DetailBefore);
		int32 Left = 0;
		OwnTiles.Clean(Left);
		TestEqual(TEXT("No disk tile is left behind"), Left, 0);
	};
	Radius->Set(4);
	FogRule->Set(0);
	const PersonalFarTerrainBake::FBakePtr Bake = MakeShared<FPersonalFarTerrainBake, ESPMode::ThreadSafe>();
	if (!TestTrue(TEXT("World bake loads"), PersonalFarTerrainBake::LoadOrBuild(Directory, *Bake))) return false;
	const FPersonalFarBuildings::FPtr Index = MakeIndex();
	TSet<FIntPoint> NearShown;
	auto Pump = []() { FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread); FPlatformProcess::Sleep(.001f); };
	auto Run = [&](FIntPoint Center, float FogEnd = 1.e9f)
	{
		const double Start = FPlatformTime::Seconds();
		Far->bComplete = false;
		while (!Far->bComplete && FPlatformTime::Seconds() - Start < 60.)
		{
			++GFrameCounter;
			Far->Stream(*Dat, Bake, Center, WorldScale, FogEnd, [&NearShown](FIntPoint Block) { return NearShown.Contains(Block); });
			Pump();
		}
		World->SendAllEndOfFrameUpdates();
		FlushRenderingCommands();
		TestTrue(TEXT("The fill finishes"), Far->bComplete);
	};
	using FBuildingAt = TPair<FIntPoint, int32>;
	auto Drawn = [&]()
	{
		TMap<FBuildingAt, const UStaticMeshComponent*> Out;
		for (const auto& Pair : Far->BuildingBlocks)
			for (int32 I = 0; I < Pair.Value.Buildings.Num(); ++I)
				if (const auto* Component = Pair.Value.Buildings[I].Component.Get()) Out.Add(FBuildingAt(Pair.Key, I), Component);
		return Out;
	};
	// Shells of the world with the same model in the same place as another. The info files themselves name a few twice.
	auto Doubles = [&](const TMap<FBuildingAt, const UStaticMeshComponent*>& Mine)
	{
		TSet<const UStaticMeshComponent*> Known;
		for (const auto& Pair : Mine) Known.Add(Pair.Value);
		int32 Strangers = 0;
		for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
		{
			if (It->GetWorld() == World && It->IsRegistered() && !It->IsA<UInstancedStaticMeshComponent>() && !Known.Contains(*It)) ++Strangers;
		}
		return Strangers + Mine.Num() - Known.Num();
	};

	// 1. No pack yet: the buildings come with the placement, as far as the objects.
	Run(Holtburg);
	const auto Placed = Drawn();
	int32 PlacedFurthest = 0;
	for (const auto& Pair : Placed) PlacedFurthest = FMath::Max(PlacedFurthest, PersonalFarScenery::Ring(Pair.Key.Key, Holtburg));
	TestTrue(TEXT("Without a pack Holtburg's far buildings come from the placement"), Placed.Num() > 10 && !Far->BuildingIndex);
	TestTrue(TEXT("out to the objects radius and the ring prepared past it"), PlacedFurthest <= PersonalFarScenery::PlacementRing(4));

	// 2. The pack is ready: what is there stays, the rest is added, nothing twice.
	Far->UseBuildingIndex(Index);
	Run(Holtburg);
	const auto Indexed = Drawn();
	int32 Changed = 0;
	for (const auto& Pair : Placed) Changed += Indexed.FindRef(Pair.Key) != Pair.Value ? 1 : 0;
	TestEqual(TEXT("The switch to the index leaves the buildings that are there alone"), Changed, 0);
	TestTrue(TEXT("and adds the ones further away"), Indexed.Num() > Placed.Num() * 5);
	TestEqual(TEXT("No building is drawn twice after the switch: one shell each, and no other in the world"), Doubles(Indexed), 0);

	// 3. Every building of the index past ring 1 is drawn or not by its height, past the objects radius too, and none past the exact ground.
	auto CheckReach = [&](FIntPoint Center, int32 OuterRing)
	{
		const auto There = Drawn();
		int32 Missing = 0, TooMany = 0, Tall = 0, Low = 0, Unfaded = 0;
		for (const auto& Block : Index->Blocks)
		{
			const int32 Ring = PersonalFarScenery::Ring(Block.Block, Center);
			const auto Of = Index->Of(Block.Block);
			for (int32 I = 0; I < Of.Num(); ++I)
			{
				const auto* Component = There.FindRef(FBuildingAt(Block.Block, I));
				if (!PersonalFarBuildings::IsWanted(Block.Block, Center, OuterRing) || !PersonalFarBuildings::InGround(Block.Block, Center, Ground->NativeRing()))
				{
					// What was there is kept one ring further.
					TooMany += Component && (Ring < 2 || Ring > OuterRing + 1 || !PersonalFarBuildings::InGround(Block.Block, Center, Ground->NativeRing() + 1)) ? 1 : 0;
					continue;
				}
				const auto* Type = Far->Types.Find(PersonalFarSceneryPlacement::TypeKey(Index->Models[Of[I].Model].Id, PersonalFarSceneryPlacement::EKind::Building));
				// A model that was never asked for: its bounds are too small already.
				const float Height = Type ? Type->Height : Index->BoundsHeight(Of[I]) * WorldScale;
				const bool bReaches = Height > 0.f && Height * 400.f >= (Ring - 1) * BlockSize;
				Missing += bReaches && !Component ? 1 : 0;
				TooMany += Component && Height * 400.f < (Ring - 2) * BlockSize ? 1 : 0;
				if (Ring > 12) ++(Component ? Tall : Low);
				if (!Component) continue;
				const auto& Data = Component->GetCustomPrimitiveData().Data;
				const int32 At = PersonalFarScenery::SizeFadePrimitiveDataIndex;
				const bool bFades = Data.IsValidIndex(At) && FMath::IsNearlyEqual(Data[At], -Height * 400.f, 1.f);
				Unfaded += bFades && (Component->bNeverDistanceCull || Component->LDMaxDrawDistance >= Height * 400.f) ? 0 : 1;
			}
		}
		TestEqual(TEXT("Every building tall enough for its distance is drawn"), Missing, 0);
		TestEqual(TEXT("None that is too small or too far is"), TooMany, 0);
		TestEqual(TEXT("Every one fades by its size alone, and is culled only past that"), Unfaded, 0);
		AddInfo(FString::Printf(TEXT("%02X%02X out to ring %d: %d buildings; past ring 12 %d drawn, %d too small"), Center.X, Center.Y, OuterRing, There.Num(), Tall, Low));
		return Tall > 0 && Low > 0;
	};
	const int32 Edge = 24;
	TestEqual(TEXT("As built, the ground is exact to ring 24"), Ground->NativeRing(), Edge);
	TestTrue(TEXT("Past ring 12 tall buildings are drawn and low ones are not"), CheckReach(Holtburg, Edge));

	// 3b. They follow the far terrain's own value: the console variable, then the shell that is there, whatever was asked for since.
	auto* Limits = World->GetParameterCollectionInstance(Dat->GetRuntimeFarSceneryCollection());
	auto BuildingsEnd = [&]()
	{
		FLinearColor Value(ForceInit);
		Limits->GetVectorParameterValue(TEXT("FarSceneryLimits"), Value);
		return Value.G - 1.f;
	};
	const int32 TerrainRadius = PersonalFarTerrain::Radius();
	TestEqual(TEXT("Its start value"), DetailBefore, 24);
	TestEqual(TEXT("0: what the objects radius needs"), PersonalFarTerrain::DetailRing(43, 7, 0), 7);
	TestEqual(TEXT("More than that: its own"), PersonalFarTerrain::DetailRing(43, 7, 24), 24);
	TestEqual(TEXT("Less than that: the objects'"), PersonalFarTerrain::DetailRing(43, 21, 12), 21);
	TestEqual(TEXT("Never past the far terrain's radius"), PersonalFarTerrain::DetailRing(43, 7, 200), 43);
	TestEqual(TEXT("Below 0 as 0"), PersonalFarTerrain::DetailRing(43, 7, -3), 7);
	for (const int32 Rings : {16, 24, 200})
	{
		Detail->Set(Rings);
		TestEqual(TEXT("The value is read at once"), PersonalFarTerrain::DetailRing(), FMath::Min(Rings, TerrainRadius));
	}
	for (const int32 Rings : {16, 12})
	{
		Detail->Set(Rings);
		Run(Holtburg);
		CheckReach(Holtburg, Rings);
		TestTrue(TEXT("Without a shell the buildings are made, but none is seen: there is no ground"), BuildingsEnd() > 0.f && BuildingsEnd() <= 1.f);
	}
	{
		Detail->Set(24);
		FPersonalFarTerrainMesh Shell;
		PersonalFarTerrainMesh::Build(*Bake, Holtburg, TerrainRadius, {}, 7, WorldScale, Shell, nullptr, 10);
		Ground->Built.Native = Shell.NativeCells;
		Ground->Built.WorldScale = WorldScale;
		Ground->Built.Radius = TerrainRadius;
		Run(Holtburg);
		CheckReach(Holtburg, 10);
		TestEqual(TEXT("With a shell exact to ring 10 they end a cell inside that, until the next shell is built"), BuildingsEnd(), 9.875f * BlockSize, 1.f);
		Ground->Built.Radius = 0;
		Run(Holtburg);
	}

	// 4. Trees, rocks and the other objects end where they did.
	int32 ObjectsFurthest = 0, BuildingTypes = 0;
	for (const auto& Pair : Far->Blocks)
	{
		ObjectsFurthest = FMath::Max(ObjectsFurthest, PersonalFarScenery::Ring(Pair.Key, Holtburg));
		for (const auto& Type : Pair.Value.Types) BuildingTypes += PersonalFarSceneryPlacement::TypeKind(Type.Key) == PersonalFarSceneryPlacement::EKind::Building ? 1 : 0;
	}
	TestEqual(TEXT("The other objects end one ring past the objects radius, as before"), ObjectsFurthest, PersonalFarScenery::PlacementRing(4));
	TestEqual(TEXT("and have no building among them"), BuildingTypes, 0);

	// 5. The handoff: in ring 2 while the client's own scenery is not there, never with it.
	auto Handoff = [&](bool bHidden)
	{
		int32 Near = 0, Wrong = 0;
		for (const auto& Pair : Far->BuildingBlocks)
		{
			const int32 Ring = PersonalFarScenery::Ring(Pair.Key, Holtburg);
			const AActor* Actor = Pair.Value.Actor.Get();
			if (!Actor) continue;
			Near += Ring == 2 ? 1 : 0;
			Wrong += Ring < 2 || Actor->IsHidden() != (Ring == 2 && bHidden) ? 1 : 0;
		}
		TestTrue(TEXT("There are buildings in ring 2"), Near > 0);
		TestEqual(bHidden ? TEXT("With the client's scenery there, ring 2 is hidden and nothing else") : TEXT("Without it every far building is shown, none within ring 1"), Wrong, 0);
	};
	Handoff(false);
	for (int32 DX = -2; DX <= 2; ++DX)
		for (int32 DY = -2; DY <= 2; ++DY) NearShown.Add(Holtburg + FIntPoint(DX, DY));
	Run(Holtburg);
	Handoff(true);
	// One landblock on: what comes within ring 1 is the client's.
	const FIntPoint East = Holtburg + FIntPoint(1, 0);
	NearShown.Reset();
	Run(East);
	CheckReach(East, Edge);
	TestEqual(TEXT("After a border no building is drawn twice"), Doubles(Drawn()), 0);

	// 6. The fog rule.
	FogRule->Set(1);
	Far->ClearAll();
	Run(Holtburg, 1050.f * WorldScale);
	CheckReach(Holtburg, 6);
	FogRule->Set(0);

	// 7. From nothing: no landblock is placed, and one frame makes no mesh of a model whose materials it made.
	Far->ClearAll();
	Far->BuildingModels.Reset();
	++GFrameCounter;
	Far->StreamBuildings(*Dat, Holtburg, WorldScale, 1.e9f, 5);
	const double Asked = FPlatformTime::Seconds();
	int32 SameFrame = 0, EarlyShell = 0;
	bool bPartial = false;
	while (Far->BuildingOrder.Num() > 0 && FPlatformTime::Seconds() - Asked < 60.)
	{
		++GFrameCounter;
		TSet<uint32> MadeBefore;
		for (const auto& Pair : Far->BuildingModels) if (Pair.Value.bMade) MadeBefore.Add(Pair.Key);
		// A short slice, so that it ends in the middle of a landblock.
		Far->BuildBuildings(*Dat, WorldScale, FPlatformTime::Seconds(), .0002);
		for (const auto& Pair : Far->BuildingModels) SameFrame += Pair.Value.bMade && !MadeBefore.Contains(Pair.Key) && Pair.Value.MaterialsFrame >= GFrameCounter ? 1 : 0;
		for (const auto& Pair : Far->BuildingBlocks)
		{
			int32 Have = 0, Want = 0;
			for (int32 I = 0; I < Pair.Value.Buildings.Num(); ++I)
			{
				const bool bThere = Pair.Value.Buildings[I].Component.IsValid();
				Have += bThere ? 1 : 0;
				Want += Pair.Value.Buildings[I].bWanted ? 1 : 0;
				EarlyShell += !bThere && Far->IsShellDrawn(Pair.Key, I) ? 1 : 0;
			}
			bPartial |= Have > 0 && Have < Want;
		}
		Pump();
	}
	TestEqual(TEXT("No landblock was placed for it"), Far->Blocks.Num(), 0);
	TestEqual(TEXT("A model's mesh is made in a later frame than its materials"), SameFrame, 0);
	TestEqual(TEXT("No shell counts as drawn before it is there"), EarlyShell, 0);
	TestTrue(TEXT("A building does not wait for the others of its landblock"), bPartial);
	CheckReach(Holtburg, Edge);

	// 8. Rooms wait for their shell, with the client's own code for the player, the time and the camera.
	{
		auto* Holder = World->SpawnActor<AActor>();
		auto* Terrain = NewObject<UACETerrainPresenterComponent>(Holder);
		Terrain->WorldScale = WorldScale;
		auto* Player = World->SpawnActor<APlayerController>();
		if (World->GetFirstPlayerController() != Player) World->AddController(Player);
		if (!Player->PlayerCameraManager) Player->SpawnPlayerCameraManager();
		PersonalTestSessionOf(*Client) = MakeShared<FACESession>();
		FACESession& Session = *PersonalTestSessionOf(*Client);
		PersonalTestPositionOf(Session).CellId = int32(KeyOf(Holtburg) | 1u);
		ON_SCOPE_EXIT { PersonalTestSessionOf(*Client).Reset(); };
		Windows->Presenter = Terrain;
		Windows->bAllHidden = false;
		const double Start = FPlatformTime::Seconds();
		while (!Windows->bRoomsLogged && FPlatformTime::Seconds() - Start < 60.)
		{
			Windows->StreamRooms(*Dat, Holtburg, WorldScale, 6);
			Pump();
		}
		int32 Rooms = 0;
		// Its rooms fade as the building does, by the same distance.
		int32 OwnWay = 0;
		for (const auto& Pair : Windows->RoomBlocks)
			for (const auto& Building : Pair.Value.Buildings)
			{
				const auto* Block = Far->BuildingBlocks.Find(Pair.Key);
				const auto* Shell = Block && Block->Buildings.IsValidIndex(Building.Building) ? Block->Buildings[Building.Building].Component.Get() : nullptr;
				const int32 At = PersonalFarScenery::SizeFadePrimitiveDataIndex;
				if (!Shell || !Building.Component.IsValid()) continue;
				const float Mine = Building.Component->GetCustomPrimitiveData().Data[At], Theirs = Shell->GetCustomPrimitiveData().Data[At];
				OwnWay += !FMath::IsNearlyEqual(Mine, Theirs - PersonalFarScenery::RoomMark, 16.f) ? 1 : 0;
				OwnWay += !Building.Component->bNeverDistanceCull && Building.Component->LDMaxDrawDistance < -Theirs ? 1 : 0;
			}
		TestEqual(TEXT("Every far room fades by its building's size and is not culled before"), OwnWay, 0);
		// Buildings whose rooms are not as their shell says.
		auto Wrong = [&](bool bMayShow)
		{
			Rooms = 0;
			int32 Count = 0;
			for (const auto& Pair : Windows->RoomBlocks)
				for (const auto& Building : Pair.Value.Buildings)
				{
					++Rooms;
					Count += Building.bShown != (bMayShow && Far->IsShellDrawn(Pair.Key, Building.Building)) ? 1 : 0;
				}
			return Count;
		};
		World->SendAllEndOfFrameUpdates();
		FlushRenderingCommands();
		Windows->ApplyRoomsShown();
		TestEqual(TEXT("Until the game time is known no room is shown"), Wrong(false), 0);
		PersonalTestSetTime(Session, 1.e6);
		Windows->ApplyRoomsShown();
		TestEqual(TEXT("Then every room whose shell is drawn, and no other"), Wrong(true), 0);
		const int32 Shown = Windows->GetRoomStats().Shown;
		TestTrue(TEXT("Rooms were shown, but none in rings 0 and 1, where the shell is the client's and not there"), Shown > 5 && Shown < Rooms);
		for (const auto& Pair : Windows->RoomBlocks) if (PersonalFarScenery::Ring(Pair.Key, Holtburg) <= 2) Far->NearShownNow.Add(Pair.Key);
		Windows->ApplyRoomsShown();
		TestEqual(TEXT("With the client's scenery shown there, all of them"), Windows->GetRoomStats().Shown, Rooms);
		Far->NearShownNow.Reset();
		// The shells go: the rooms go in the same frame, not later.
		Far->ClearBuildings();
		Windows->ApplyRoomsShown();
		TestEqual(TEXT("Without shells no room is shown"), Windows->GetRoomStats().Shown, 0);
		Windows->Presenter.Reset();
		AddInfo(FString::Printf(TEXT("%d buildings with far rooms checked, %d of them past ring 1"), Rooms, Shown));
	}

	// 9. The loading screen: the models of the place ahead, then the buildings with none left to make.
	{
		Far->ClearAll();
		Far->BuildingModels.Reset();
		Far->PrepareArrival(*Dat, Holtburg, WorldScale);
		const int32 Models = Far->Arrival.Num();
		const double Start = FPlatformTime::Seconds();
		do
		{
			++GFrameCounter;
			Pump();
		} while (Far->MakeArrival(*Dat, FPlatformTime::Seconds(), .004) && FPlatformTime::Seconds() - Start < 60.);
		int32 Made = 0;
		for (const auto& Pair : Far->BuildingModels) Made += Pair.Value.bMade ? 1 : 0;
		TestTrue(TEXT("The models of the place ahead are made while nothing is shown"), Models > 20 && Far->Arrival.Num() == 0 && Made > 20 && Drawn().Num() == 0);
		++GFrameCounter;
		Far->StreamBuildings(*Dat, Holtburg, WorldScale, 1.e9f, 5);
		Far->BuildBuildings(*Dat, WorldScale, FPlatformTime::Seconds(), 60.);
		TestEqual(TEXT("Then one pass puts every building there"), Far->BuildingOrder.Num(), 0);
		CheckReach(Holtburg, Edge);
		AddInfo(FString::Printf(TEXT("%d models ahead, %d made"), Models, Made));
	}
	return !HasAnyErrors();
}

/**
 * Every building of the world on the ground that is drawn: shells around places all over the map, the player anywhere in the middle
 * landblock and up to 150 m past it, while the next shell is being built. Where a building, or a corner of it, is not faded out,
 * the shell's own triangle there is at the height of the client's ground.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarBuildingsGroundTest, "ACE.Personal.FarScenery.BuildingGround", PersonalFarBuildingsTests::Flags)
bool FPersonalFarBuildingsGroundTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarBuildingsTests;
	if (Records().Buildings.Num() == 0)
	{
		AddInfo(TEXT("DAT files not found; skipped"));
		return true;
	}
	const FPersonalFarBuildings::FPtr Index = MakeIndex();
	const auto Bake = MakeUnique<FPersonalFarTerrainBake>();
	if (!TestTrue(TEXT("World bake loads"), Index && PersonalFarTerrainBake::LoadOrBuild(ACETestDatDirectory(), *Bake))) return false;
	constexpr int32 Cells = FPersonalFarTerrainBake::CellsPerLandblock;
	constexpr double Cell = 24.;
	// The points of a building that must stand right: its place and the corners of its bounds, in the world's meters.
	struct FPoint { double X, Y; int32 Building; };
	TArray<FPoint> Points;
	for (int32 I = 0; I < Index->Buildings.Num(); ++I)
	{
		const auto& Building = Index->Buildings[I];
		const auto& Model = Index->Models[Building.Model];
		const FTransform Place = PersonalFarBuildings::Place(Building, 1.f);
		const FVector Corner((Building.Landblock >> 8) * 192., (Building.Landblock & 255) * 192., 0.);
		for (int32 C = 0; C < 5; ++C)
		{
			const FVector Local = C == 4 ? FVector::ZeroVector : FACEPosition::AceVectorToUnreal(FVector(C & 1 ? Model.High.X : Model.Low.X, C & 2 ? Model.High.Y : Model.Low.Y, 0.), 1.f);
			const FVector At = Place.TransformPosition(Local);
			Points.Add({Corner.X - At.X, Corner.Y + At.Y, I});
		}
	}
	// The height at a point on the triangle of three corners; the corners as (cell X, cell Y, height).
	auto On = [](const FVector& A, const FVector& B, const FVector& C, double X, double Y, double& Out)
	{
		const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
		const double V = ((X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (Y - A.Y)) / Area, W = ((B.X - A.X) * (Y - A.Y) - (X - A.X) * (B.Y - A.Y)) / Area;
		if (V < -1.e-6 || W < -1.e-6 || V + W > 1. + 1.e-6) return false;
		Out = A.Z + V * (B.Z - A.Z) + W * (C.Z - A.Z);
		return true;
	};
	auto True = [&](double X, double Y)
	{
		const int32 CX = FMath::FloorToInt32(X / Cell), CY = FMath::FloorToInt32(Y / Cell);
		const FVector LL(CX, CY, Bake->HeightAt(CX, CY)), LR(CX + 1, CY, Bake->HeightAt(CX + 1, CY)), TL(CX, CY + 1, Bake->HeightAt(CX, CY + 1)), TR(CX + 1, CY + 1, Bake->HeightAt(CX + 1, CY + 1));
		const bool bSplit = FACELandblockMeshBuilder::GetSplitDir((uint32(CX / Cells) << 24) | (uint32(CY / Cells) << 16), CX % Cells, CY % Cells);
		double Height = 0.;
		if (bSplit) On(TL, LL, LR, X / Cell, Y / Cell, Height) || On(TL, LR, TR, X / Cell, Y / Cell, Height);
		else On(TR, LL, LR, X / Cell, Y / Cell, Height) || On(TR, TL, LL, X / Cell, Y / Cell, Height);
		return Height;
	};
	TArray<FIntPoint> Centers;
	for (int32 X = 8; X < 255; X += 16)
		for (int32 Y = 8; Y < 255; Y += 16) Centers.Add(FIntPoint(X, Y));
	struct FFound { double Worst = 0., WorstPast = 0.; int32 WorstBuilding = INDEX_NONE; int64 Checked = 0; int32 Lost = 0; float Reach = 0.f; };
	TArray<FFound> Found;
	Found.SetNum(Centers.Num());
	TArray<TArray<bool>> Seen;
	Seen.SetNum(Centers.Num());
	ParallelFor(Centers.Num(), [&](int32 At)
	{
		const FIntPoint Center = Centers[At];
		FFound& Mine = Found[At];
		Seen[At].Init(false, Index->Buildings.Num());
		FPersonalFarTerrainMesh Shell;
		PersonalFarTerrainMesh::Build(*Bake, Center, 43, {}, 7, WorldScale, Shell, nullptr, 24);
		// The triangles of the finest level by cell.
		const FIntPoint Low = Shell.Levels[0].Min, Size = Shell.Levels[0].Max - Shell.Levels[0].Min;
		TArray<FIntPoint> ByCell;
		ByCell.Init(FIntPoint(INDEX_NONE, INDEX_NONE), Size.X * Size.Y);
		for (int32 T = 0; T < Shell.Triangles.Num(); T += 3)
		{
			const FIntPoint A = Shell.Corners[Shell.Triangles[T]], B = Shell.Corners[Shell.Triangles[T + 1]], C = Shell.Corners[Shell.Triangles[T + 2]];
			const FIntPoint From = A.ComponentMin(B).ComponentMin(C), To = A.ComponentMax(B).ComponentMax(C);
			const FIntPoint In = From - Low;
			if (To - From != FIntPoint(1, 1) || In.X < 0 || In.Y < 0 || In.X >= Size.X || In.Y >= Size.Y) continue;
			FIntPoint& Slot = ByCell[In.X * Size.Y + In.Y];
			(Slot.X == INDEX_NONE ? Slot.X : Slot.Y) = T;
		}
		auto Drawn = [&](double X, double Y, double& Height)
		{
			const FIntPoint In = FIntPoint(FMath::FloorToInt32(X / Cell), FMath::FloorToInt32(Y / Cell)) - Low;
			if (In.X < 0 || In.Y < 0 || In.X >= Size.X || In.Y >= Size.Y) return false;
			const FIntPoint Slot = ByCell[In.X * Size.Y + In.Y];
			for (const int32 T : {Slot.X, Slot.Y})
			{
				if (T == INDEX_NONE) continue;
				FVector V[3];
				for (int32 K = 0; K < 3; ++K)
				{
					const int32 I = Shell.Triangles[T + K];
					V[K] = FVector(Shell.Corners[I].X, Shell.Corners[I].Y, Shell.Vertices[I].Z / WorldScale);
				}
				if (On(V[0], V[1], V[2], X / Cell, Y / Cell, Height)) return true;
			}
			return false;
		};
		TArray<TPair<FVector2D, double>> Players;
		const FVector2D Corner(Center.X * 192., Center.Y * 192.);
		for (const FVector2D& Local : {FVector2D(96., 96.), FVector2D(.1, .1), FVector2D(191.9, .1), FVector2D(.1, 191.9), FVector2D(191.9, 191.9), FVector2D(342., 96.), FVector2D(-150., 192.), FVector2D(96., -150.), FVector2D(342., 342.)})
		{
			const FVector Place = FACEPosition::AceVectorToUnreal(FVector(Corner + Local, 0.), WorldScale);
			Players.Emplace(Corner + Local, PersonalFarTerrainMesh::NativeReachCm(Shell.NativeCells, Place, WorldScale) / WorldScale);
		}
		Mine.Reach = float(Players[0].Value);
		for (const FPoint& Point : Points)
		{
			if (Point.X < 0. || Point.Y < 0. || Point.X >= 255. * 192. || Point.Y >= 255. * 192.) continue;
			const bool bDrawn = Players.ContainsByPredicate([&](const auto& Player) { return FVector2D::Distance(Player.Key, FVector2D(Point.X, Point.Y)) < Player.Value; });
			double Height = 0.;
			const bool bThere = Drawn(Point.X, Point.Y, Height);
			const double Off = bThere ? FMath::Abs(Height - True(Point.X, Point.Y)) : 0.;
			if (!bDrawn)
			{
				Mine.WorstPast = FMath::Max(Mine.WorstPast, Off);
				continue;
			}
			++Mine.Checked;
			Mine.Lost += bThere ? 0 : 1;
			Seen[At][Point.Building] = true;
			if (Off > Mine.Worst)
			{
				Mine.Worst = Off;
				Mine.WorstBuilding = Point.Building;
			}
		}
	});
	FFound All;
	TArray<bool> Any;
	Any.Init(false, Index->Buildings.Num());
	for (int32 At = 0; At < Found.Num(); ++At)
	{
		const FFound& One = Found[At];
		if (One.Worst > All.Worst)
		{
			All.Worst = One.Worst;
			All.WorstBuilding = One.WorstBuilding;
		}
		All.WorstPast = FMath::Max(All.WorstPast, One.WorstPast);
		All.Checked += One.Checked;
		All.Lost += One.Lost;
		TestEqual(TEXT("Buildings reach 23.875 landblocks on 24 rings"), One.Reach, 23.875f * 192.f, .1f);
		for (int32 I = 0; I < Any.Num(); ++I) Any[I] |= Seen[At][I];
	}
	int32 Unseen = 0;
	for (const bool bSeen : Any) Unseen += bSeen ? 0 : 1;
	TestEqual(TEXT("Every building of the index was checked"), Unseen, 0);
	TestEqual(TEXT("Under every one the finest level is drawn"), All.Lost, 0);
	TestTrue(TEXT("The ground drawn under a building is within 0.5 m of the true ground"), All.Worst < .5);
	TestTrue(TEXT("Past the buildings' reach it is not: the check can fail"), All.WorstPast > .5);
	AddInfo(FString::Printf(TEXT("%d buildings, %lld points from %d places: worst %.4f m (landblock %04X); past the reach, still on the finest level: %.1f m"),
		Index->Buildings.Num(), All.Checked, Centers.Num(), All.Worst, All.WorstBuilding != INDEX_NONE ? Index->Buildings[All.WorstBuilding].Landblock : 0, All.WorstPast));

	// The far lights' wall check reaches every building that is drawn, wherever the camera is, and no far coarser ground.
	for (const float Camera : {0.f, 6.f, 450.f})
	{
		const float Reach = 23.875f * 192.f, Walls = PersonalFarLights::WallsEnd(7, Reach, Camera);
		TestTrue(TEXT("The wall check covers the furthest building drawn, seen from the far side of the player"), Walls >= FMath::Sqrt(FMath::Square(Reach + Camera) + FMath::Square(450.f)));
		TestTrue(TEXT("and ends with the exact ground"), Walls <= 24.f * 192.f + Camera + .1f);
	}
	TestEqual(TEXT("Without far objects it ends with the client's own"), PersonalFarLights::WallsEnd(7, 0.f, 450.f), PersonalFarLights::WallsEnd(7));
	return !HasAnyErrors();
}

/** Far lights on buildings drawn from the index: every opening's light stands outside its shell's opening, near and past ring 8. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarBuildingsLightsTest, "ACE.Personal.FarScenery.BuildingLights", PersonalFarBuildingsTests::Flags)
bool FPersonalFarBuildingsLightsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarBuildingsTests;
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!Cell.Open(Directory / TEXT("client_cell_1.dat")) || !Portal.Open(Directory / TEXT("client_portal.dat")))
	{
		AddInfo(TEXT("DAT files not found; skipped"));
		return true;
	}
	TArray<PersonalFarLightsReach::FLightWay> Ways;
	TArray<PersonalFarLightsReach::FOpening> Openings;
	if (!TestTrue(TEXT("The openings are read"), PersonalFarLightsReach::Run(Cell, Portal, Ways, nullptr, nullptr, &Openings))) return false;
	const FPersonalFarBuildings::FPtr Index = MakeIndex();
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UACEDatSubsystem> Owner(NewObject<UACEDatSubsystem>(Instance.Get()));
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Index && Owner->LoadDatDirectory(Directory))) return false;
	int32 Near = 0, Past = 0, Behind = 0, Unmatched = 0;
	double Least = MAX_dbl, Most = -MAX_dbl;
	for (const auto& Opening : Openings)
	{
		const FIntPoint Block(Opening.Landblock >> 8, Opening.Landblock & 255);
		const int32 Ring = PersonalFarScenery::Ring(Block, Holtburg);
		if (Ring < 2 || Ring > 16) continue;
		const FVector Light = FACEPosition::AceVectorToUnreal(FVector(Opening.Place), WorldScale);
		const FVector Way = (FACEPosition::AceVectorToUnreal(FVector(Opening.Place + Opening.Normal), WorldScale) - Light).GetSafeNormal();
		// The opening of the shell it belongs to: the nearest one.
		double Best = MAX_dbl, InFront = 0.;
		for (const auto& Building : Index->Of(Block))
		{
			const FACEBuiltSetupMesh* Setup = Owner->GetOrBuildSetupMesh(Index->Models[Building.Model].Id, WorldScale);
			if (!Setup) continue;
			const FTransform Shell = PersonalFarBuildings::Place(Building, WorldScale);
			for (const auto& Part : Setup->Parts)
				for (const auto& Hole : Part.Portals)
				{
					if (Hole.Vertices.Num() < 3) continue;
					FVector Middle = FVector::ZeroVector;
					for (const FVector& V : Hole.Vertices) Middle += Shell.TransformPosition(Part.BindTransform.TransformPosition(V));
					Middle /= Hole.Vertices.Num();
					if (const double Away = FVector::Dist(Middle, Light); Away < Best)
					{
						Best = Away;
						InFront = FVector::DotProduct(Light - Middle, Way);
					}
				}
		}
		if (Best > 100.)
		{
			++Unmatched;
			continue;
		}
		++(Ring <= 8 ? Near : Past);
		Behind += InFront < 4. ? 1 : 0;
		Least = FMath::Min(Least, InFront);
		Most = FMath::Max(Most, InFront);
	}
	TestTrue(TEXT("Openings with light were checked near and past ring 8"), Near > 5 && Past > 5);
	TestEqual(TEXT("Every light stands in front of its shell's opening"), Behind, 0);
	// Drawn in full there at every distance: the scene behind it is the shell or further.
	for (const float Meters : {400.f, 1500.f, 2500.f, 8000.f, 18000.f})
	{
		TestEqual(TEXT("A light in front of its shell is not dimmed by it"), PersonalFarLights::DepthFade(Meters + .05f, Meters, PersonalFarLights::DepthSoft(Meters)), 1.f);
	}
	AddInfo(FString::Printf(TEXT("%d openings to ring 8, %d to ring 16, %d with no opening of a shell within 1 m; %.2f to %.2f cm in front"), Near, Past, Unmatched, Least, Most));
	return !HasAnyErrors();
}
#endif
