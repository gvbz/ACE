#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "ACEEffectLightSubsystem.h"
#include "ACELandblockActor.h"
#include "ACERegionSceneryActor.h"
#include "ACERuntimeOptions.h"
#include "ACEScriptComponent.h"
#include "ACETerrainPresenterComponent.h"
#include "ACETypes.h"
#include "ACEWorldEntityActor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalAdminTeleport.h"
#include "Personal/PersonalDevServiceHide.h"
#include "Personal/PersonalFarLightsNear.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/PersonalFarLightsSubsystem.h"
#include "Personal/PersonalFarScenery.h"
#include "Personal/PersonalFarTerrainSubsystem.h"
#include "Personal/PersonalFog.h"
#include "Personal/PersonalFreeCamera.h"
#include "Personal/PersonalLoadCenter.h"
#include "Personal/PersonalShadows.h"
#include "Personal/PersonalShadowsSubsystem.h"
#include "ProceduralMeshComponent.h"
#include "Tests/ACETestDatDirectory.h"
#include "UObject/UObjectIterator.h"

namespace PersonalLoadCenterTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** Own settings for the test, and the variables it changes put back at the end. */
	struct FSetup
	{
		TGuardValue<FString> Path{GGameUserSettingsIni, FPaths::ProjectSavedDir() / TEXT("Automation/PersonalLoadCenterFixture.ini")};
		TArray<TPair<IConsoleVariable*, FString>> Before;
		FSetup()
		{
			FConfigFile Settings;
			Settings.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &Settings);
			for (const TCHAR* Name : {TEXT("sg.ShadowQuality"), TEXT("ace.FXLightBudget"), TEXT("ace.FXLightMaxDistance"), TEXT("r.MinScreenRadiusForLights")})
			{
				IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
				Before.Emplace(Variable, Variable->GetString());
			}
			Before[1].Key->SetWithCurrentPriority(8);
			Before[2].Key->SetWithCurrentPriority(3500.f);
			Before[3].Key->SetWithCurrentPriority(.03f);
		}
		~FSetup() { for (const auto& Pair : Before) Pair.Key->SetWithCurrentPriority(*Pair.Value); }
		IConsoleVariable* Shadows() const { return Before[0].Key; }
		float Small() const { return Before[3].Key->GetFloat(); }
	};

	/** A game world with a character and a camera that stand where they are put. */
	struct FGameWorld
	{
		UWorld* World;
		UGameInstance* Game;
		APlayerController* Player = nullptr;
		APawn* Pawn = nullptr;
		FGameWorld()
		{
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			Game = NewObject<UGameInstance>(GEngine);
			World->SetGameInstance(Game);
			Context.OwningGameInstance = Game;
			Game->OnWorldChanged(nullptr, World);
			Game->Init();
			Player = World->SpawnActor<APlayerController>();
			if (World->GetFirstPlayerController() != Player) World->AddController(Player);
			if (!Player->PlayerCameraManager) Player->SpawnPlayerCameraManager();
			Pawn = World->SpawnActor<APawn>();
			auto* Root = NewObject<USceneComponent>(Pawn);
			Pawn->SetRootComponent(Root);
			Root->RegisterComponent();
		}
		~FGameWorld()
		{
			Game->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Look(const FVector& Eye, const FRotator& Turn = FRotator::ZeroRotator)
		{
			static_cast<AActor*>(Player)->SetActorLocation(Eye);
			Player->SetControlRotation(Turn);
			FMinimalViewInfo View;
			View.Location = Eye;
			View.Rotation = Turn;
			Player->PlayerCameraManager->SetCameraCachePOV(View);
		}
		float Lit() const
		{
			float Sum = 0.f;
			for (TObjectIterator<UPointLightComponent> It; It; ++It)
				if (It->GetWorld() == World && It->IsRegistered() && It->IsVisible() && It->GetOuter()->IsA<UACEEffectLightSubsystem>()) Sum += It->Intensity;
			return Sum;
		}
	};

	/** The client's own members its tests reach as friends. */
	struct FTerrain : UACETerrainPresenterComponent
	{
		static void Add(UACETerrainPresenterComponent& Terrain, int32 Block, AACELandblockActor* Land) { (Terrain.*(&FTerrain::Spawned)).Add(Block, Land); }
		static void Clear(UACETerrainPresenterComponent& Terrain) { (Terrain.*(&FTerrain::Spawned)).Reset(); }
		static void Degrade(UACETerrainPresenterComponent& Terrain, float Seconds) { (Terrain.*(&FTerrain::TickDegradeController))(Seconds); }
	};
	struct FLand : AACELandblockActor
	{
		static float Cull(AACELandblockActor& Land) { return Land.*(&FLand::AppliedDegradeEndCullCm); }
	};
}

/**
 * The point itself, with a character far from the camera outdoors: casters, the sun's range, the trees' distance, the size limit of
 * lamps, the doors' lights and the listener follow the character; without one everything is measured from the camera.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLoadCenterTest, "ACE.Personal.LoadCenter.Limits", PersonalLoadCenterTests::Flags)
bool FPersonalLoadCenterTest::RunTest(const FString& Parameters)
{
	using namespace PersonalLoadCenter;
	using namespace PersonalLoadCenterTests;
	FSetup Setup;
	FGameWorld F;
	const FVector Feet(100000., 200000., 900.);
	const FVector Far = Feet + FVector(0., -30000., 0.);
	F.Pawn->SetActorLocation(Feet);

	// The fallback.
	F.Look(Far);
	TestEqual(TEXT("No world: the point passed in"), Location(nullptr, Far), Far);
	TestEqual(TEXT("No character: the camera"), Location(F.World, Far), Far);
	TestEqual(TEXT("and the view where none is passed"), Location(F.World), Far);
	TestTrue(TEXT("and nothing is added"), CameraDistance(F.World) == 0.f && Added(F.World) == 0.f);
	F.Player->SetPawn(F.Pawn);
	TestTrue(TEXT("With one: the character"), Location(F.World, Far) == Feet && Location(F.World) == Feet);
	TestEqual(TEXT("The camera 300 m away"), CameraDistance(F.World), 30000.f, .1f);
	TestEqual(TEXT("is added"), Added(F.World), 30000.f);

	// The steps.
	TestEqual(TEXT("First person and close in: nothing"), NextStep(0.f, 990.f), 0.f);
	TestEqual(TEXT("10 m away: a step"), NextStep(0.f, 1000.f), 1000.f);
	TestEqual(TEXT("Under a step nothing changes, outward"), NextStep(30000.f, 30990.f), 30000.f);
	TestEqual(TEXT("and inward"), NextStep(30000.f, 29010.f), 30000.f);
	TestEqual(TEXT("Back in first person: nothing again"), NextStep(1000.f, 0.f), 0.f);
	int32 Changes = 0;
	float Kept = 0.f, Off = 0.f;
	for (float Away = 0.f; Away <= 45000.f; Away += 50.f)
	{
		const float Next = NextStep(Kept, Away);
		Changes += Next != Kept;
		Kept = Next;
		Off = FMath::Max(Off, FMath::Abs(Away - Kept));
	}
	TestTrue(TEXT("A zoom out to 450 m over 900 frames: 45 changes, never 10 m off"), Changes == 45 && Off < StepUnits);

	// Casters, at every Shadows level.
	for (int32 Level = 0; Level <= 4; ++Level)
	{
		Setup.Shadows()->SetWithCurrentPriority(Level);
		TestEqual(FString::Printf(TEXT("Casters from the character at Shadows level %d"), Level), PersonalShadows::ReferencePoint(F.World, Far), Feet);
	}

	// The sun's range, with the client's values at each level (ACESkyDomeActor.cpp).
	{
		auto* Sun = F.World->SpawnActor<ADirectionalLight>();
		Sun->Tags.Add(TEXT("ACERuntimeLight"));
		auto* Light = Sun->FindComponentByClass<UDirectionalLightComponent>();
		Light->SetMobility(EComponentMobility::Movable);
		auto* Shadows = F.World->GetSubsystem<UPersonalShadowsSubsystem>();
		auto Client = [&](int32 Level, float Range, int32 Cascades)
		{
			Setup.Shadows()->SetWithCurrentPriority(Level);
			Light->DynamicShadowDistanceMovableLight = Range;
			Light->DynamicShadowCascades = Cascades;
			Light->CascadeDistributionExponent = 4.f;
			Shadows->Update();
			return Light->DynamicShadowDistanceMovableLight;
		};
		TestEqual(TEXT("Low: 100 m and the camera's 300"), Client(1, 10000.f, 1), 40000.f);
		TestEqual(TEXT("Medium: 300 and 300"), Client(2, 30000.f, 2), 60000.f);
		TestEqual(TEXT("The client's exponent at Medium"), Light->CascadeDistributionExponent, 4.f);
		TestTrue(TEXT("High: always the 1,050 m at exponent 3, and the 300"), Client(3, 60000.f, 4) == 135000.f && Light->CascadeDistributionExponent == 3.f);
		F.Look(Far + FVector(0., -900., 0.));
		Shadows->Update();
		TestEqual(TEXT("9 m further: not written again"), Light->DynamicShadowDistanceMovableLight, 135000.f);
		F.Look(Far + FVector(0., -10000., 0.));
		Shadows->Update();
		TestEqual(TEXT("100 m further: 100 m more"), Light->DynamicShadowDistanceMovableLight, 145000.f);
		TestTrue(TEXT("Cinematic: the same"), Client(4, 60000.f, 5) == 145000.f && Light->CascadeDistributionExponent == 3.f);
		F.Look(Feet);
		Shadows->Update();
		TestEqual(TEXT("The camera at the character: its 1,050 m"), Light->DynamicShadowDistanceMovableLight, 105000.f);
		TestTrue(TEXT("Medium again: the client's 300 m and exponent"), Client(2, 30000.f, 2) == 30000.f && Light->CascadeDistributionExponent == 4.f);
	}
	// Trees and rocks: the client's own distance, by frame rate, with the camera's on it.
	{
		auto* Terrain = NewObject<UACETerrainPresenterComponent>(F.Pawn);
		auto* Land = F.World->SpawnActor<AACELandblockActor>();
		FTerrain::Add(*Terrain, 0x7D650000, Land);
		auto Cull = [&]()
		{
			// At the best detail, so the distance is the client's furthest.
			for (int32 I = 0; I < 60; ++I) FTerrain::Degrade(*Terrain, .016f);
			return FLand::Cull(*Land);
		};
		const float Near = Cull();
		TestEqual(TEXT("The camera at the character: the client's 960 m"), Near, 96000.f, 1.f);
		F.Look(Far);
		TestEqual(TEXT("300 m away: 300 m more"), Cull(), Near + 30000.f, 1.f);
		FTerrain::Clear(*Terrain);
		Land->Destroy();
	}

	// Lamps small on the screen, and the doors' lights.
	{
		using namespace PersonalFarLightsNear;
		FReach Reach;
		F.Look(Far);
		Reach.Apply(*F.World, 100.f, 32, 40.f, 100.f);
		TestEqual(TEXT("Far lights on: whole to 100 m from the character, seen from 300"), Setup.Small(), ScreenRadius(400.f), 1e-5f);
		Reach.ApplyClient(*F.World, DoorLightDefault, 100.f);
		TestEqual(TEXT("Off, in a dungeon and in a room with no view outside: to the doors' 80 m, past the lamps' 35"), Setup.Small(), ScreenRadius(380.f), 1e-5f);
		F.Look(Feet);
		Reach.ApplyClient(*F.World, DoorLightDefault, 100.f);
		TestEqual(TEXT("The camera at the character, far lights off: the client's"), Setup.Small(), .03f, 1e-6f);

		constexpr float Strength = 18.f;
		TArray<USpotLightComponent*> Doors;
		for (int32 I = 0; I < 12; ++I)
		{
			AActor* Owner = F.World->SpawnActor<AActor>();
			Owner->Tags.Add(TEXT("ACEDoorwaySpill"));
			auto* Light = NewObject<USpotLightComponent>(Owner);
			Light->SetMobility(EComponentMobility::Movable);
			Light->MaxDrawDistance = DoorDistance;
			Light->MaxDistanceFadeRange = DoorFade;
			Light->SetIntensity(Strength);
			Light->SetAttenuationRadius(550.f);
			Owner->SetRootComponent(Light);
			Light->RegisterComponent();
			Light->SetWorldLocation(Feet + FVector(1000. * (I + 1), 0., 0.));
			Doors.Add(Light);
		}
		// As the engine would fade them from the character with the client's own distances.
		auto Are = [&](float End)
		{
			int32 Whole = 0, Part = 0;
			for (const USpotLightComponent* Light : Doors)
			{
				const float Away = float(FVector::Dist(Feet, Light->GetBoundingSphere().Center));
				const float Share = FMath::Clamp((End - Away) / 2000.f, 0.f, 1.f);
				if (!FMath::IsNearlyEqual(Light->Intensity, Strength * Share, 1e-3f) || Light->MaxDrawDistance != 0.f) return false;
				Whole += Share == 1.f;
				Part += Share > 0.f && Share < 1.f;
			}
			return Whole > 0 && Part > 0;
		};
		Reach.Release();
		F.Look(Far);
		Reach.ApplyClient(*F.World, DoorLightDefault, 100.f);
		TestTrue(TEXT("Doors, far lights off, the camera 300 m away: Door Light Distance, 80 m from the character, and the engine's limit open"), Reach.Doors() == 12 && Are(8000.f));
		F.Look(Feet);
		Reach.ApplyClient(*F.World, DoorLightDefault, 100.f);
		TestTrue(TEXT("The same with the camera at the character"), Are(8000.f));
		Reach.Apply(*F.World, 100.f, 32, 100.f, 100.f);
		TestTrue(TEXT("Far lights on: Door Light Distance, 100 m"), Are(10000.f));
		Doors[0]->SetIntensity(9.f);
		Reach.Apply(*F.World, 100.f, 32, 100.f, 100.f);
		F.Pawn->SetActorLocation(Feet + FVector(0., 50000., 0.));
		Reach.Apply(*F.World, 100.f, 32, 100.f, 100.f);
		TestTrue(TEXT("The character gone: all dark"), !Doors.ContainsByPredicate([](const USpotLightComponent* Light) { return Light->Intensity != 0.f; }));
		F.Pawn->SetActorLocation(Feet);
		Reach.Apply(*F.World, 100.f, 32, 100.f, 100.f);
		TestTrue(TEXT("Back: a strength the client set meanwhile, and the others' own"), Doors[0]->Intensity == 9.f && Doors[1]->Intensity == Strength);
		Reach.Release();
		TestTrue(TEXT("Released: as the client made them"), Doors[11]->Intensity == Strength && Doors[11]->MaxDrawDistance == DoorDistance && Doors[11]->MaxDistanceFadeRange == DoorFade);
	}

	// The ears.
	{
		auto* Center = F.World->GetSubsystem<UPersonalLoadCenterSubsystem>();
		auto Hears = [&](const FVector& At, double Yaw)
		{
			Center->Tick(.016f);
			FVector Place, Front, Right;
			F.Player->GetAudioListenerPosition(Place, Front, Right);
			return Place.Equals(At, .1) && Front.Equals(FRotator(0., Yaw, 0.).Vector(), 1e-3);
		};
		F.Look(Far, FRotator(0., 90., 0.));
		TestTrue(TEXT("Heard from the character, facing as the camera"), Hears(Feet, 90.));
		const FVector Eyes = Feet + FVector(0., 0., 80.);
		F.Look(Eyes, FRotator(0., 30., 0.));
		TestTrue(TEXT("In first person from the camera"), Hears(Eyes, 30.));
		// The gap: out past 3 m, back in below 2 m, and between the two it stays as it was.
		const FVector Behind = Feet + FVector(-250., 0., 0.);
		F.Look(Behind, FRotator(0., 30., 0.));
		TestTrue(TEXT("From first person out to 2.5 m: still from the camera"), Hears(Behind, 30.));
		F.Look(Feet + FVector(-310., 0., 0.), FRotator(0., 30., 0.));
		TestTrue(TEXT("Past 3 m: from the character"), Hears(Feet, 30.));
		F.Look(Behind, FRotator(0., 30., 0.));
		TestTrue(TEXT("Back in to 2.5 m: still from the character"), Hears(Feet, 30.));
		F.Look(Feet + FVector(-190., 0., 0.), FRotator(0., 30., 0.));
		TestTrue(TEXT("Below 2 m: from the camera"), Hears(Feet + FVector(-190., 0., 0.), 30.));
		F.Look(Far, FRotator(0., 90., 0.));
		TestTrue(TEXT("Out again: from the character"), Hears(Feet, 90.));
		auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
		Dat->SetInPortalSpace(true);
		TestTrue(TEXT("In portal space: the engine's own, the camera"), Hears(Far, 90.));
		TestTrue(TEXT("where nothing is added and the character stays the center"), CameraDistance(F.World) == 0.f && Location(F.World) == Feet);
		Dat->SetInPortalSpace(false);
		TestTrue(TEXT("Through it: from the character"), Hears(Feet, 90.));
		F.Player->SetPawn(nullptr);
		TestTrue(TEXT("Without a character: the camera"), Hears(Far, 90.));
		F.Player->SetPawn(F.Pawn);
	}
	return !HasAnyErrors();
}

/** A real lamp near the character and one near the camera, 300 m away: the lamp's light, the flame's cut and the far light's share. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLoadCenterLampsTest, "ACE.Personal.LoadCenter.Lamps", PersonalLoadCenterTests::Flags)
bool FPersonalLoadCenterLampsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalLoadCenterTests;
	const FSetup Setup;
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(ACETestDatDirectory()))) return false;
	constexpr uint32 Lamp = 0x020005D8;
	constexpr float Dt = 1.f / 60.f, Cut = 128.f;
	const FVector Places[] = {FVector(1500., 0., 0.), FVector(0., -30000., 0.)};
	AACERegionSceneryActor* Lamps[2] = {};
	Dat->GetOrBuildSetupMesh(Lamp, 100.f, UACEDatSubsystem::ACEPlacementResting);
	for (int32 I = 0; I < 2; ++I)
	{
		const FTransform Frame(FQuat::Identity, Places[I]);
		Lamps[I] = F.World->SpawnActor<AACERegionSceneryActor>(AACERegionSceneryActor::StaticClass(), Frame);
		if (!TestTrue(TEXT("The lamp is made with its script"), Lamps[I] && Lamps[I]->InitializeFromSetup(int32(Lamp), 1.f, 100.f, false, false) && Lamps[I]->ScriptComponent)) return false;
		Lamps[I]->SetActorTransform(Frame);
	}
	auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
	auto Frames = [&](int32 Count, const TFunction<void()>& Before = nullptr)
	{
		for (int32 I = 0; I < Count; ++I)
		{
			if (Before) Before();
			for (AACERegionSceneryActor* Actor : Lamps) Actor->ScriptComponent->TickComponent(Dt, LEVELTICK_All, nullptr);
			Pool->RefreshLights(Dt);
		}
	};
	auto Cuts = [&](int32 I)
	{
		int32 Emitters = 0, Degraded = 0, Particles = 0, Lights = 0;
		Lamps[I]->ScriptComponent->AccumulateParticleAudit(Emitters, Degraded, Particles, Lights);
		return Emitters > 0 && Degraded == Emitters;
	};
	auto HasLight = [&](int32 I) { return Pool->GetVisibleLightCount(Lamps[I]->ScriptComponent) > 0; };

	// The client's own values, with no far light: the camera first at the character, then 300 m away beside the other lamp.
	F.Player->SetPawn(F.Pawn);
	F.Pawn->SetActorLocation(FVector::ZeroVector);
	F.Look(FVector::ZeroVector);
	Frames(60);
	const float Full = F.Lit();
	TestTrue(TEXT("The lamp near the character has its flame and its light, the other neither"), !Cuts(0) && HasLight(0) && Cuts(1) && !HasLight(1) && Full > 0.f);
	F.Look(FVector(0., -30000., 0.));
	Frames(60);
	TestTrue(TEXT("The camera away at the other lamp: the same"), !Cuts(0) && HasLight(0) && Cuts(1) && !HasLight(1) && FMath::IsNearlyEqual(F.Lit(), Full, .01f * Full));
	F.Player->SetPawn(nullptr);
	Frames(60);
	TestTrue(TEXT("Without a character: the camera's lamp"), Cuts(0) && !HasLight(0) && !Cuts(1) && HasLight(1));
	F.Player->SetPawn(F.Pawn);

	// Their far lights, with the share the subsystem works out from the same point.
	auto* Sub = F.World->GetSubsystem<UPersonalFarLightsSubsystem>();
	PersonalFarLights::FSettings With;
	With.HandoffBand = 15.f;
	With.HandoffTime = .5f;
	for (const FVector& Place : Places)
	{
		UPersonalFarLightsSubsystem::FNearObject& Made = Sub->NearObjects.AddDefaulted_GetRef();
		Made.PlaceUnits = Made.FlameUnits = Place;
		Made.Setup = Lamp;
		Made.Cut = Cut;
		Made.bPoint = true;
	}
	Sub->SinceSearch = 14;
	PersonalFarLightsNear::FReach Reach;
	auto Share = [&]()
	{
		Reach.Apply(*F.World, 100.f, 32, 40.f, 100.f);
		Sub->UpdateShares(Dt, With, PersonalLoadCenter::Location(F.World), 100.f);
	};
	Frames(120, Share);
	const auto& Objects = Sub->NearObjects;
	TestTrue(TEXT("Near the character: the client's flame and light, no far light"), Objects[0].Drawn == 0 && Objects[0].DrawnCore == 0 && !Cuts(0) && HasLight(0));
	TestTrue(TEXT("Near the camera only: the whole far light, no flame and no light"), Objects[1].Drawn == 255 && Objects[1].DrawnCore == 255 && Cuts(1) && !HasLight(1));
	// The character goes to the other lamp, the camera stays: they change places.
	F.Pawn->SetActorLocation(FVector(0., -29000., 0.));
	Frames(120, Share);
	TestTrue(TEXT("The character at the other lamp: they change places"), Objects[0].Drawn == 255 && Objects[0].DrawnCore == 255 && Cuts(0) && !HasLight(0)
		&& Objects[1].Drawn == 0 && Objects[1].DrawnCore == 0 && !Cuts(1) && HasLight(1));
	Sub->ReleaseShares();
	Sub->NearObjects.Reset();
	Reach.Release();
	return !HasAnyErrors();
}

/**
 * An effect's light while the effect is drawn (gvbz's portals, 2026-12-20): a lit emitter cut by its own short distance keeps its
 * light, at its place, as long as another emitter of the effect is drawn; only bursts lit the ground before, on and off.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalEffectLightWhileDrawnTest, "ACE.Personal.LoadCenter.EffectLight", PersonalLoadCenterTests::Flags)
bool FPersonalEffectLightWhileDrawnTest::RunTest(const FString& Parameters)
{
	using namespace PersonalLoadCenterTests;
	const FSetup Setup;
	FGameWorld F;
	F.Player->SetPawn(F.Pawn);
	F.Pawn->SetActorLocation(FVector::ZeroVector);
	F.Look(FVector::ZeroVector);
	auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
	const FVector Place(1500., 0., 0.);
	auto* Owner = F.World->SpawnActor<AACEWorldEntityActor>(AACEWorldEntityActor::StaticClass(), FTransform(Place));
	if (!TestNotNull(TEXT("The effect's object"), Owner)) return false;
	Owner->SetActorLocation(Place);
	auto* FX = NewObject<UACEScriptComponent>(Owner);
	Owner->AddInstanceComponent(FX);
	FX->RegisterComponent();
	// A swirl with no light of its own, and a steady glow whose particles stand 4 m above the object.
	FX->ActiveEmitters.AddDefaulted(2);
	auto& Swirl = FX->ActiveEmitters[0];
	Swirl.InstanceId = 1;
	Swirl.LightLum = 0.f;
	Swirl.Particles.AddDefaulted(5);
	auto& Glow = FX->ActiveEmitters[1];
	Glow.InstanceId = 2;
	Glow.LightLum = 1.f;
	Glow.LightColor = FLinearColor::Green;
	Glow.Particles.AddDefaulted(5);
	for (auto& Particle : Glow.Particles) Particle.Position = Place + FVector(0., 0., 400.);
	auto Run = [&](bool bSwirlCut, bool bGlowCut)
	{
		FX->ActiveEmitters[0].bDegraded = bSwirlCut;
		FX->ActiveEmitters[1].bDegraded = bGlowCut;
		for (int32 I = 0; I < 3; ++I)
		{
			FX->TickParticleLights();
			Pool->RefreshLights(.05f);
		}
		return Pool->FindParticleLight(FX, 2);
	};
	TestNotNull(TEXT("Both drawn: the glow lights the ground"), Run(false, false));
	const UPointLightComponent* Cut = Run(false, true);
	if (TestNotNull(TEXT("The glow cut by its distance, the swirl drawn: the light stays"), Cut))
		TestTrue(TEXT("at the glow's place, not where its particles stood when it was cut"), Cut->GetComponentLocation().Equals(Place, 1.));
	TestNull(TEXT("The whole effect cut: no light, as before"), Run(true, true));
	TestNotNull(TEXT("Drawn again: the light is back"), Run(false, false));
	FX->StopAllEffects();
	Owner->Destroy();
	return !HasAnyErrors();
}

/** The far rings' fog end: as if the camera stood at the character, while the drawn one is the camera's. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLoadCenterRingsTest, "ACE.Personal.LoadCenter.Rings", PersonalLoadCenterTests::Flags)
bool FPersonalLoadCenterRingsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalLoadCenterTests;
	const FSetup Setup;
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	auto* Shell = F.World->GetSubsystem<UPersonalFarTerrainSubsystem>();
	// A shell of 21 rings around landblock 80,80, drawn.
	AActor* Owner = F.World->SpawnActor<AActor>();
	Shell->ShellMesh = NewObject<UPersonalFarGroundComponent>(Owner);
	Shell->ShellMesh->RegisterComponent();
	Shell->bShown = true;
	Shell->Built.Radius = 21;
	Shell->Built.WorldScale = 100.f;
	Shell->BuiltCoverageCells = FIntRect((0x80 - 21) * 8, (0x80 - 21) * 8, (0x80 + 22) * 8, (0x80 + 22) * 8);
	const FVector Feet = FACEPosition::AceVectorToUnreal(FVector(0x80 * 192. + 96., 0x80 * 192. + 96., 0.), 100.f);
	F.Pawn->SetActorLocation(Feet);
	// As AACESkyDomeActor::UpdateFog, with the weather's end given.
	auto Fog = [&](float Weather, const FVector& Eye)
	{
		F.Look(Eye);
		const float Extent = Shell->FogCoverageDistanceCm(Eye) / 100.f;
		PersonalFog::KeepWeatherEnd(Weather);
		const float End = PersonalFog::LimitFogEnd(FMath::Min(Extent, Weather), Shell->VisibleRadius(), Shell, Eye, 100.f);
		Dat->SetWorldDistanceFog(1000.f, End * 100.f, FLinearColor::Gray, 1.f);
	};
	auto Ring = [&]() { return PersonalFarScenery::FogRing(PersonalFog::RingEndCm(*F.World, *Dat, 100.f), 19200.f); };
	const FVector Away = Feet + FVector(0., 45000., 0.);
	ACERuntimeOptions::Set(PersonalFog::OptionKey, 43.f);
	Fog(9600.f, Feet);
	const float AtFeet = Dat->GetWorldFogEndCm();
	TestEqual(TEXT("No character: the drawn end"), PersonalFog::RingEndCm(*F.World, *Dat, 100.f), AtFeet, 10.f);
	F.Player->SetPawn(F.Pawn);
	TestEqual(TEXT("The camera at the character: the drawn end"), PersonalFog::RingEndCm(*F.World, *Dat, 100.f), AtFeet, 10.f);
	const int32 Rings = Ring();
	Fog(9600.f, Away);
	TestTrue(TEXT("Zoomed out 450 m in clear weather: the drawn end comes nearer"), Dat->GetWorldFogEndCm() < AtFeet - 40000.f);
	TestEqual(TEXT("the rings' does not"), PersonalFog::RingEndCm(*F.World, *Dat, 100.f), AtFeet, 10.f);
	TestEqual(TEXT("and no ring goes"), Ring(), Rings);
	TestTrue(TEXT("where the drawn end would have dropped some"), PersonalFarScenery::FogRing(Dat->GetWorldFogEndCm(), 19200.f) < Rings);
	// Weather between the two coverages: the rings have the weather's end, not the character's coverage.
	const float Between = (Dat->GetWorldFogEndCm() + AtFeet) / 200.f;
	Fog(Between, Away);
	TestEqual(TEXT("The weather's end between the two"), PersonalFog::RingEndCm(*F.World, *Dat, 100.f), Between * 100.f, 10.f);
	Fog(1500.f, Away);
	TestEqual(TEXT("Rain: its own end, drawn and for the rings"), PersonalFog::RingEndCm(*F.World, *Dat, 100.f), 150000.f, 10.f);
	ACERuntimeOptions::Set(PersonalFog::OptionKey, 8.f);
	Fog(9600.f, Away);
	TestEqual(TEXT("Max Fog Distance 8: eight landblocks"), PersonalFog::RingEndCm(*F.World, *Dat, 100.f), 153600.f, 10.f);
	// An end that did not come from the far terrain, as indoors.
	Dat->SetWorldDistanceFog(0.f, 5000.f, FLinearColor::Gray, 1.f);
	TestEqual(TEXT("Another end than the one limited: that one"), PersonalFog::RingEndCm(*F.World, *Dat, 100.f), 5000.f, 1.f);
	return !HasAnyErrors();
}

/** Teleport to the Map's destination, for admin use: the line, the dashboard's switch and its button. Nothing reaches a server. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalAdminTeleportTest, "ACE.Personal.LoadCenter.AdminTeleport", PersonalLoadCenterTests::Flags)
bool FPersonalAdminTeleportTest::RunTest(const FString& Parameters)
{
	using namespace PersonalLoadCenterTests;
	const FSetup Setup;
	FGameWorld F;
	FPersonalUIMapDestination D;
	D.Coordinates = FVector2D(33.6, 42.1);
	TestEqual(TEXT("The server's @tele, north first"), PersonalAdminTeleport::Line(D, true), FString(TEXT("@tele 42.1000N 33.6000E")));
	D.Coordinates = FVector2D(-93.25, -83.);
	TestEqual(TEXT("South and west"), PersonalAdminTeleport::Line(D, true), FString(TEXT("@tele 83.0000S 93.2500W")));
	TestTrue(TEXT("None without a destination"), PersonalAdminTeleport::Line(D, false).IsEmpty());
	D.DungeonLandblock = 0x01D90000u;
	TestTrue(TEXT("None for one in a dungeon"), PersonalAdminTeleport::Line(D, true).IsEmpty());

	IConsoleVariable* Click = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.Admin.TeleportOnDestinationClick"));
	if (!TestTrue(TEXT("The switch, off at the start"), Click && Click->GetInt() == 0)) return false;
	TArray<FString> Sent;
	auto* Plugins = F.Game->GetSubsystem<UACEPluginSubsystem>();
	if (!TestNotNull(TEXT("The plugin host"), Plugins)) return false;
	// The dashboard is set here, whatever the editor has installed.
	const TArray<TSharedPtr<FACEClientPlugin>> Before = Plugins->Plugins;
	Plugins->Plugins.RemoveAll([](const TSharedPtr<FACEClientPlugin>& P) { return P && P->Id == PersonalDevServiceHide::PluginId; });
	PersonalAdminTeleport::SetSinkForTests([&Sent](const FString& Line) { Sent.Add(Line); });
	PersonalUIMapDestination::ResetForTests();
	ON_SCOPE_EXIT
	{
		PersonalAdminTeleport::SetSinkForTests(nullptr);
		PersonalUIMapDestination::ResetForTests();
		Click->SetWithCurrentPriority(0);
		Plugins->Plugins = Before;
	};
	auto Run = [&]() { IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.Admin.TeleportToDestination"), *GLog, F.World); };
	PersonalUIMapDestination::Set(FVector2D(33.6, 42.1), FString(), 0, TEXT("test"));
	TestFalse(TEXT("Switch off: the click is the page's"), PersonalAdminTeleport::TakeDestinationClick());
	Click->SetWithCurrentPriority(1);
	TestFalse(TEXT("Switch on without the dashboard: the page's too"), PersonalAdminTeleport::TakeDestinationClick());
	Run();
	TestTrue(TEXT("and the button sends nothing"), Sent.IsEmpty());
	TSharedPtr<FACEClientPlugin> Dashboard = MakeShared<FACEClientPlugin>();
	Dashboard->Id = PersonalDevServiceHide::PluginId;
	Dashboard->Enabled = true;
	Plugins->Plugins.Add(Dashboard);
	TestTrue(TEXT("Switch on with the dashboard: the click is taken and sends the teleport"), PersonalAdminTeleport::TakeDestinationClick() && Sent.Num() == 1 && Sent.Last() == TEXT("@tele 42.1000N 33.6000E"));
	Click->SetWithCurrentPriority(0);
	TestFalse(TEXT("Switch off again: the page's"), PersonalAdminTeleport::TakeDestinationClick());
	Run();
	TestTrue(TEXT("The button sends it with the switch off"), Sent.Num() == 2);
	PersonalUIMapDestination::Clear(TEXT("test"));
	Click->SetWithCurrentPriority(1);
	Run();
	TestTrue(TEXT("No destination: neither sends"), !PersonalAdminTeleport::TakeDestinationClick() && Sent.Num() == 2);
	return !HasAnyErrors();
}
/** The free camera: the view and the keys are its own, the character stays the load center, and it goes off by itself. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFreeCameraTest, "ACE.Personal.LoadCenter.FreeCamera", PersonalLoadCenterTests::Flags)
bool FPersonalFreeCameraTest::RunTest(const FString& Parameters)
{
	using namespace PersonalLoadCenterTests;
	const FSetup Setup;
	FGameWorld F;
	auto* Free = F.World->GetSubsystem<UPersonalFreeCameraSubsystem>();
	IConsoleVariable* Fly = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FreeCamera"));
	if (!TestTrue(TEXT("The subsystem and its variable"), Free && Fly && Fly->GetInt() == 0)) return false;
	TestFalse(TEXT("Not without a character"), Free->Start());
	const FVector Feet(5000., 6000., 700.), Eye = Feet + FVector(-900., 0., 300.);
	F.Pawn->SetActorLocation(Feet);
	F.Player->SetPawn(F.Pawn);
	F.Player->SetViewTarget(F.Pawn);
	// Nobody is logged in here: the variable does not turn it on, and goes back.
	Fly->SetWithCurrentPriority(1);
	Free->Tick(.1f);
	TestTrue(TEXT("Not at the login screen, and the variable is back at 0"), !Free->IsFlying() && Fly->GetInt() == 0);

	// In a world whose clock stands the view is the view target's place: here a stand-in for the character's camera.
	AActor* Boom = F.World->SpawnActor<AActor>();
	auto* Root = NewObject<USceneComponent>(Boom);
	Boom->SetRootComponent(Root);
	Root->RegisterComponent();
	Boom->SetActorLocation(Eye);
	F.Player->SetViewTarget(Boom);
	if (!TestTrue(TEXT("It starts"), Free->Start() && Free->IsFlying())) return false;
	TestTrue(TEXT("where the view is, as the view target"), Free->GetActor()->GetActorLocation().Equals(Eye, .1) && F.Player->GetViewTarget() == Free->GetActor());
	TestTrue(TEXT("and Sky Visibility finds its camera"), PersonalFreeCamera::Camera(F.World) == Free->GetActor()->GetCameraComponent());
	TestTrue(TEXT("The flying keys and the character's go no further"), Free->OnKey(EKeys::W, true) && Free->OnKey(EKeys::SpaceBar, true) && Free->OnKey(EKeys::W, false) && Free->OnKey(EKeys::SpaceBar, false));
	TestTrue(TEXT("Escape, the function keys and the modifiers are the client's"), !Free->OnKey(EKeys::Escape, true) && !Free->OnKey(EKeys::F1, true) && !Free->OnKey(EKeys::LeftShift, true));
	TestFalse(TEXT("The release of a key it did not take passes"), Free->OnKey(EKeys::R, false));
	// The pre-merge additions (2026-12-20): Invert Mouse on at the start, Hide Interface off; the thumbs rise and lower; the Hide UI key passes.
	const IConsoleVariable* Invert = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FreeCamera.InvertMouse"));
	const IConsoleVariable* Hide = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FreeCamera.HideInterface"));
	TestTrue(TEXT("Invert Mouse on and Hide Interface off at the start"), Invert && Hide && Invert->GetInt() == 1 && Hide->GetInt() == 0);
	TestTrue(TEXT("Inverted the mouse moved down looks up, not inverted down"), PersonalFreeCamera::Pitch(0., 100., true) > 10. && PersonalFreeCamera::Pitch(0., 100., false) < -10.);
	TestTrue(TEXT("The forward thumb button is taken"), Free->OnMouseButton(EKeys::ThumbMouseButton2, true, FVector2D::ZeroVector));
	TestEqual(TEXT("and rises"), PersonalFreeCamera::UpAxis(Free->Held), 1.);
	TestTrue(TEXT("Its release too"), Free->OnMouseButton(EKeys::ThumbMouseButton2, false, FVector2D::ZeroVector) && Free->Held.IsEmpty());
	TestTrue(TEXT("The back one lowers"), Free->OnMouseButton(EKeys::ThumbMouseButton, true, FVector2D::ZeroVector) && PersonalFreeCamera::UpAxis(Free->Held) == -1.);
	Free->OnKey(EKeys::E, true);
	TestEqual(TEXT("With E as well: they cancel"), PersonalFreeCamera::UpAxis(Free->Held), 0.);
	Free->OnKey(EKeys::E, false);
	Free->OnMouseButton(EKeys::ThumbMouseButton, false, FVector2D::ZeroVector);
	const FModifierKeysState Alt(false, false, false, false, true, false, false, false, false);
	TestFalse(TEXT("The Hide UI key, Alt+Z, goes on to the client"), Free->OnKey(EKeys::Z, true, Alt));
	TestTrue(TEXT("Z alone is the free camera's"), Free->OnKey(EKeys::Z, true) && Free->OnKey(EKeys::Z, false));
	TestFalse(TEXT("The mouse is free without the right button"), Free->OnMouseMove(FVector2D(10., 10.)));
	// Far from the character: it stays the center, and its distance counts.
	Free->GetActor()->SetActorLocation(Feet + FVector(200000., 0., 0.));
	TestTrue(TEXT("Two kilometers off: the character is the center"), PersonalLoadCenter::Location(F.World) == Feet && FMath::IsNearlyEqual(PersonalLoadCenter::CameraDistance(F.World), 200000.f, 1.f));
	ACameraActor* Actor = Free->GetActor();
	// With the variable at 0 the next tick ends it.
	Free->Tick(.1f);
	TestTrue(TEXT("Off: the character's camera again"), !Free->IsFlying() && F.Player->GetViewTarget() == F.Pawn && !IsValid(Actor) && !PersonalFreeCamera::Camera(F.World));
	// The portal tunnel took the view first: it is left there.
	Free->Start();
	AActor* Tunnel = F.World->SpawnActor<AActor>();
	F.Player->SetViewTarget(Tunnel);
	TestTrue(TEXT("Another view target: not its view"), !PersonalFreeCamera::Camera(F.World));
	Free->Stop();
	TestTrue(TEXT("Ended in a portal: the tunnel keeps the view"), !Free->IsFlying() && F.Player->GetViewTarget() == Tunnel);
	return !HasAnyErrors();
}
#endif
