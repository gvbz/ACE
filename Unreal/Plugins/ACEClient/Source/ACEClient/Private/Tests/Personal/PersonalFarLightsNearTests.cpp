#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "ACEEffectLightSubsystem.h"
#include "ACEEnvCellActor.h"
#include "ACELandblockActor.h"
#include "ACERegionSceneryActor.h"
#include "ACERuntimeOptions.h"
#include "ACEScriptComponent.h"
#include "ACETerrainPresenterComponent.h"
#include "ACETypes.h"
#include "Async/TaskGraphInterfaces.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SpotLightComponent.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarLightsHandoff.h"
#include "Personal/PersonalFarLightsNear.h"
#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalFarLightsSubsystem.h"
#include "Personal/PersonalFarLightsTable.h"
#include "Personal/PersonalSkyVisibility.h"
#include "Personal/PersonalWorldIndex.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "UObject/UObjectIterator.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "Tests/ACETestDatDirectory.h"

namespace PersonalFarLightsNearTests
{
	using namespace PersonalFarLights;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** Own settings for the test; the person's file is not touched. */
	struct FOwnSettings
	{
		TGuardValue<FString> Path;
		FConfigFile File;
		explicit FOwnSettings(const TCHAR* Name) : Path(GGameUserSettingsIni, FPaths::ProjectSavedDir() / TEXT("Automation") / Name)
		{
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
		}
	};

	/** The client's light variables, put back at the end. */
	struct FVariables
	{
		IConsoleVariable* Budget = IConsoleManager::Get().FindConsoleVariable(TEXT("ace.FXLightBudget"));
		IConsoleVariable* Distance = IConsoleManager::Get().FindConsoleVariable(TEXT("ace.FXLightMaxDistance"));
		IConsoleVariable* Small = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MinScreenRadiusForLights"));
		int32 BudgetBefore = Budget->GetInt();
		float DistanceBefore = Distance->GetFloat(), SmallBefore = Small->GetFloat();
		FVariables() { Set(8, 3500.f, .03f); }
		~FVariables() { Set(BudgetBefore, DistanceBefore, SmallBefore); }
		void Set(int32 Count, float Far, float Radius)
		{
			Budget->SetWithCurrentPriority(Count);
			Distance->SetWithCurrentPriority(Far);
			Small->SetWithCurrentPriority(Radius);
		}
		bool Are(int32 Count, float Far) const { return Budget->GetInt() == Count && FMath::IsNearlyEqual(Distance->GetFloat(), Far, .01f); }
	};

	/** A game world with a camera that stands where it is put. */
	struct FGameWorld
	{
		UWorld* World;
		UGameInstance* Game;
		APlayerController* Player = nullptr;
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
		FVector Eye() const
		{
			FVector At;
			FRotator Turn;
			Player->GetPlayerViewPoint(At, Turn);
			return At;
		}
		/** The client's point lights that are on. */
		TArray<UPointLightComponent*> Points() const
		{
			TArray<UPointLightComponent*> Found;
			for (TObjectIterator<UPointLightComponent> It; It; ++It)
				if (It->GetWorld() == World && It->IsRegistered() && It->IsVisible() && It->Intensity > 0.f && It->GetOuter()->IsA<UACEEffectLightSubsystem>()) Found.Add(*It);
			return Found;
		}
	};

	/** A door's light as AACEEnvCellActor makes it. */
	USpotLightComponent* Door(UWorld& World, const FVector& Place)
	{
		AActor* Owner = World.SpawnActor<AActor>();
		Owner->Tags.Add(TEXT("ACEDoorwaySpill"));
		auto* Light = NewObject<USpotLightComponent>(Owner);
		Light->SetMobility(EComponentMobility::Movable);
		Light->MaxDrawDistance = PersonalFarLightsNear::DoorDistance;
		Light->MaxDistanceFadeRange = PersonalFarLightsNear::DoorFade;
		Owner->SetRootComponent(Light);
		Light->RegisterComponent();
		Light->SetWorldLocation(Place);
		return Light;
	}

	AACERegionSceneryActor* SpawnObject(UWorld& World, UACEDatSubsystem& Dat, uint32 Setup, const FVector& PlaceMeters)
	{
		Dat.GetOrBuildSetupMesh(Setup, 100.f, UACEDatSubsystem::ACEPlacementResting);
		const FTransform Frame(FQuat::Identity, FACEPosition::AceVectorToUnreal(PlaceMeters, 100.f));
		auto* Actor = World.SpawnActor<AACERegionSceneryActor>(AACERegionSceneryActor::StaticClass(), Frame);
		if (!Actor || !Actor->InitializeFromSetup(int32(Setup), 1.f, 100.f, false, false)) return nullptr;
		Actor->SetActorTransform(Frame);
		return Actor;
	}

	/** A landblock and one ring around it, and of all of them the rooms with a way out, which carry the door lights. */
	void BuildTown(FGameWorld& F, UACEDatSubsystem& Town, int32 MiddleX, int32 MiddleY, int32& Rooms, int32& Blocks)
	{
		UACEDatSubsystem* Dat = &Town;
		for (int32 X = MiddleX - 1; X <= MiddleX + 1; ++X)
			for (int32 Y = MiddleY - 1; Y <= MiddleY + 1; ++Y)
			{
				const uint32 Block = uint32(X) << 24 | uint32(Y) << 16;
				const FVector Origin = FACEPosition::AceVectorToUnreal(FVector(X * 192., Y * 192., 0.), 100.f);
				Dat->GetOrBuildLandblockMesh(Block, 100.f);
				auto* Land = F.World->SpawnActor<AACELandblockActor>();
				Land->SetSkipNonBuildingScenery(false);
				if (!Land->LoadLandblock(int32(Block), 100.f)) continue;
				for (int32 I = 0; I < 3000 && !Land->IsSceneryComplete(); ++I)
				{
					++GFrameCounter;
					Land->Tick(.016f);
					FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
					FPlatformProcess::Sleep(.001f);
				}
				++Blocks;
				FACEDatLandblockInfo Info;
				if (!Dat->LoadLandblockInfo(Block, Info)) continue;
				for (uint32 I = 0; I < Info.NumCells; ++I)
				{
					const uint32 Id = Block | (0x100u + I);
					const FACEBuiltEnvCellMesh* Built = Dat->GetOrBuildEnvCellMesh(Id, 100.f);
					if (!Built || !Built->HasOutsidePortal()) continue;
					auto* Room = F.World->SpawnActor<AACEEnvCellActor>();
					if (!Room->LoadEnvCell(int32(Id), Origin, 100.f)) continue;
					Room->SetEnvCellHiddenInGame(false);
					++Rooms;
				}
			}
	}
	TArray<USpotLightComponent*> DoorLightsOf(const UWorld* World)
	{
		TArray<USpotLightComponent*> Found;
		for (TObjectIterator<USpotLightComponent> It; It; ++It)
			if (It->GetWorld() == World && It->GetOwner() && It->GetOwner()->ActorHasTag(TEXT("ACEDoorwaySpill"))) Found.Add(*It);
		return Found;
	}
}

/**
 * Near Light Distance and Near Light Count: read, kept in a file, put into the client's variables outdoors and not into the doors, held
 * against the video option and the console (the count is Near Light Count alone), and taken back; a dungeon has the client's own.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsNearTest, "ACE.Personal.FarLights.Near", PersonalFarLightsNearTests::Flags)
bool FPersonalFarLightsNearTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsNearTests;
	using namespace PersonalFarLightsNear;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	const FOwnSettings Own(TEXT("PersonalFarLightsNearFixture.ini"));
	FVariables Client;

	// Read and kept within their ranges; written to a file and read from it.
	{
		IConsoleVariable* Far = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.NearLightDistance"));
		IConsoleVariable* Count = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.NearLightCount"));
		if (!TestTrue(TEXT("The two variables"), Far && Count)) return false;
		TestTrue(TEXT("They start at 100 m and 32"), FCString::Atof(*Far->GetDefaultValue()) == 100.f && FCString::Atoi(*Count->GetDefaultValue()) == 32 && FSettings().NearDistance == 100.f && FSettings().NearCount == 32);
		const FString FarBefore = Far->GetString(), CountBefore = Count->GetString();
		ON_SCOPE_EXIT { Far->SetWithCurrentPriority(*FarBefore); Count->SetWithCurrentPriority(*CountBefore); };
		Far->SetWithCurrentPriority(5.f);
		Count->SetWithCurrentPriority(1);
		TestTrue(TEXT("No less than 25 m and 8"), Settings().NearDistance == 25.f && Settings().NearCount == 8);
		Far->SetWithCurrentPriority(900.f);
		Count->SetWithCurrentPriority(900);
		TestTrue(TEXT("No more than 320 m and 64"), Settings().NearDistance == 320.f && Settings().NearCount == 64);
		auto Keeps = [](const TCHAR* Wanted) { return PersonalFarLightsTable::GlobalNames().ContainsByPredicate([&](const TCHAR* Name) { return FCString::Strcmp(Name, Wanted) == 0; }); };
		TestTrue(TEXT("The file keeps both"), Keeps(TEXT("NearLightDistance")) && Keeps(TEXT("NearLightCount")));
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalFarLightsNear.json");
		PersonalFarLightsTable::FFile Out, Back;
		Out.Global.Add(TEXT("NearLightDistance"), 80.);
		Out.Global.Add(TEXT("NearLightCount"), 24.);
		TestTrue(TEXT("written and read again"), PersonalFarLightsTable::Write(Path, Out) && PersonalFarLightsTable::Read(Path, Back)
			&& Back.Global.FindRef(TEXT("NearLightDistance")) == 80. && Back.Global.FindRef(TEXT("NearLightCount")) == 24.);
	}
	TestTrue(TEXT("The fade is the client's: whole to four fifths, half way at nine tenths, gone at the end"),
		Fade(80.f, 100.f) == 1.f && FMath::IsNearlyEqual(Fade(90.f, 100.f), .5f, 1e-4f) && Fade(100.f, 100.f) == 0.f && Fade(5.f, 0.f) == 0.f);

	FGameWorld F;
	F.Look(FVector::ZeroVector);
	TArray<USpotLightComponent*> Doors;
	for (int32 I = 0; I < 12; ++I) Doors.Add(Door(*F.World, FVector(1000. * (I + 1), 0., 0.)));
	const float DoorStrength = Doors[0]->Intensity;
	// The client's 40 m: the first door whole, the last dark.
	auto DoorsAreClients = [&]() { return FMath::IsNearlyEqual(Doors[0]->Intensity, DoorStrength) && Doors[11]->Intensity == 0.f && Doors[11]->MaxDrawDistance == 0.f; };
	auto DoorsAreReleased = [&]() { return Doors[0]->Intensity == DoorStrength && Doors[11]->Intensity == DoorStrength && Doors[11]->MaxDrawDistance == DoorDistance && Doors[11]->MaxDistanceFadeRange == DoorFade; };
	const TCHAR* Limit = TEXT("EffectLightLimit");
	ACERuntimeOptions::Set(Limit, 64.f);
	FReach Reach;
	Reach.Apply(*F.World, 100.f, 32, 40.f, 100.f);
	TestTrue(TEXT("Outdoors the client's variables have them"), Client.Are(32, 10000.f));
	TestTrue(TEXT("and the engine keeps lights that small on the screen"), Client.Small->GetFloat() <= .03f && Client.Small->GetFloat() > .02f);
	TestTrue(TEXT("The doors' lights are the client's: Near Light Distance and Count are the lamps' alone"), Reach.Doors() == 12 && DoorsAreClients());
	// What the client and the console do meanwhile.
	ACERuntimeOptions::Set(Limit, 20.f);
	Client.Budget->Set(20, ECVF_SetByGameSetting);
	Reach.Apply(*F.World, 100.f, 32, 40.f, 100.f);
	TestTrue(TEXT("The video option at 20 does not cap it: 32"), Client.Are(32, 10000.f));
	ACERuntimeOptions::Set(Limit, 64.f);
	Client.Budget->SetWithCurrentPriority(64);
	Reach.Apply(*F.World, 100.f, 32, 40.f, 100.f);
	TestTrue(TEXT("The option raised: the count is Near Light Count again, in the next frame"), Client.Are(32, 10000.f));
	ACERuntimeOptions::Set(Limit, 32.f);
	Client.Budget->SetWithCurrentPriority(32);
	Reach.Apply(*F.World, 200.f, 32, 40.f, 100.f);
	{
		// A lamp's scene light has its setup's radius: a smaller one than a flame's 4.8 m counts, a larger one does not.
		FReach Lamps;
		Lamps.SetLeastFixture(2.4f);
		TestTrue(TEXT("The screen limit is for the smallest lamp there is"), ScreenRadius(300.f, 2.4f) == .5f * ScreenRadius(300.f) && ScreenRadius(300.f, 9.f) == ScreenRadius(300.f));
	}
	TestTrue(TEXT("At 200 m a smaller light is kept"), Client.Are(32, 20000.f) && Client.Small->GetFloat() < .015f);
	Reach.Release();
	TestTrue(TEXT("Given back: the option's count, though it was the very count held, and the client's 35 m"), Client.Are(32, 3500.f) && FMath::IsNearlyEqual(Client.Small->GetFloat(), .03f, 1e-5f));
	TestTrue(TEXT("The doors are as the client made them"), DoorsAreReleased());
	// The count is the lamps' alone.
	ACERuntimeOptions::Set(Limit, 8.f);
	Client.Budget->SetWithCurrentPriority(8);
	Reach.Apply(*F.World, 100.f, 32, 40.f, 100.f);
	TestTrue(TEXT("With the option at its 8: still 32 lamps"), Client.Are(32, 10000.f));
	Reach.Apply(*F.World, 100.f, 8, 40.f, 100.f);
	TestTrue(TEXT("Near Light Count 8: eight lamps, and the doors as they were"), Client.Are(8, 10000.f) && DoorsAreClients());
	Reach.Apply(*F.World, 25.f, 32, 40.f, 100.f);
	TestTrue(TEXT("Near Light Distance 25: the doors still the client's"), Client.Are(32, 2500.f) && DoorsAreClients());
	ACERuntimeOptions::Set(Limit, 0.f);
	Reach.Apply(*F.World, 100.f, 32, 40.f, 100.f);
	TestTrue(TEXT("The option at 0: outdoors Near Light Count still decides"), Client.Budget->GetInt() == 32);
	Reach.Release();
	TestTrue(TEXT("All given back: the option's 0 where the client's values apply"), DoorsAreReleased() && FMath::IsNearlyEqual(Client.Distance->GetFloat(), 3500.f) && Client.Budget->GetInt() == 0);

	// The client's own choice under them: forty lights in a row, 3 m apart from 4 m on.
	{
		Client.Set(8, 3500.f, .03f);
		ACERuntimeOptions::Set(Limit, 64.f);
		auto* Lights = F.World->GetSubsystem<UACEEffectLightSubsystem>();
		TArray<AActor*> Owners;
		for (int32 I = 0; I < 40; ++I)
		{
			AActor* Owner = F.World->SpawnActor<AActor>();
			auto* Root = NewObject<USceneComponent>(Owner);
			Owner->SetRootComponent(Root);
			Root->RegisterComponent();
			Owner->SetActorLocation(FVector(0., 400. + 300. * I, 0.));
			Owners.Add(Owner);
		}
		auto Choose = [&]()
		{
			for (AActor* Owner : Owners)
			{
				FACEEffectLightRequest Request;
				Request.EmitterId = 1;
				Request.Position = Owner->GetActorLocation();
				Request.Radius = 480.f;
				Lights->SubmitParticles(Owner->GetRootComponent(), MakeArrayView(&Request, 1));
			}
			Lights->RefreshLights(.1f);
			TArray<double> Away;
			for (const UPointLightComponent* Light : F.Points()) Away.Add(FVector::Dist(Light->GetComponentLocation(), F.Eye()) / 100.);
			Away.Sort();
			return Away;
		};
		const TArray<double> Plain = Choose();
		Reach.Apply(*F.World, 100.f, 32, 40.f, 100.f);
		const TArray<double> Wide = Choose();
		Note(FString::Printf(TEXT("Forty lamps in a row: the client lights %d, the furthest at %.0f m; with 32 at 100 m %d, the furthest at %.0f m"), Plain.Num(), Plain.IsEmpty() ? 0. : Plain.Last(), Wide.Num(), Wide.IsEmpty() ? 0. : Wide.Last()));
		TestTrue(TEXT("The client's own: the eight nearest"), Plain.Num() == 8 && FMath::IsNearlyEqual(Plain.Last(), 25., .1));
		TestTrue(TEXT("With 32 at 100 m: the nearest to the camera first, to 97 m"), Wide.Num() == 32 && FMath::IsNearlyEqual(Wide.Last(), 97., .1));
		Reach.Release();
		const TArray<double> Back = Choose();
		TestTrue(TEXT("Given back: the eight nearest again"), Back.Num() == 8 && FMath::IsNearlyEqual(Back.Last(), 25., .1));
		for (AActor* Owner : Owners) Owner->Destroy();
	}

	// Where it applies: outdoors and in a building's room with a view outside, not in a dungeon.
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(ACETestDatDirectory()))) return false;
	auto* Sub = F.World->GetSubsystem<UPersonalFarLightsSubsystem>();
	auto* Terrain = NewObject<UACETerrainPresenterComponent>(F.Player);
	Sub->Presenter = Terrain;
	auto Applies = [&](uint32 Cell) { return PersonalSkyVisibility::IsShownAt(*Terrain, Cell) && Sub->SeesOutside(*Dat, Cell); };
	TestTrue(TEXT("Outdoors"), Applies(0xA9B40019));
	TestFalse(TEXT("Not with no cell"), Applies(0));
	int32 Open = 0, Sealed = 0, Wrong = 0;
	FACEDatLandblockInfo Info;
	if (TestTrue(TEXT("Holtburg's landblock loads"), Dat->LoadLandblockInfo(0xA9B40000u, Info)))
		for (uint32 I = 0; I < Info.NumCells; ++I)
		{
			const uint32 Id = 0xA9B40100u + I;
			const FACEBuiltEnvCellMesh* Room = Dat->GetOrBuildEnvCellMesh(Id, 100.f);
			if (!Room) continue;
			const bool bOpen = Room->CanSeeOutside();
			++(bOpen ? Open : Sealed);
			Wrong += Applies(Id) != bOpen;
		}
	Note(FString::Printf(TEXT("Holtburg's rooms: %d see outside, %d do not"), Open, Sealed));
	TestTrue(TEXT("In every building room with a view outside, in no other"), Open > 0 && Wrong == 0);
	for (const uint32 Dungeon : {0x0179010Du, 0x01D90111u, 0x01430100u})
	{
		Dat->GetOrBuildEnvCellMesh(Dungeon, 100.f);
		TestFalse(FString::Printf(TEXT("Not in the dungeon room %08X"), Dungeon), Applies(Dungeon));
	}
	return !HasAnyErrors();
}

/**
 * The core's share: a lamp's far core stays until the client's point light is on it and goes as that light comes; a lamp over the
 * count keeps it; a flame with no point light takes its core with it. With a real lamp and the client's own light pool.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsCoreTest, "ACE.Personal.FarLights.Core", PersonalFarLightsNearTests::Flags)
bool FPersonalFarLightsCoreTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsNearTests;
	using namespace PersonalFarLightsHandoff;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	constexpr float Cut = 128.f, Band = 15.f, Time = .5f, Dt = 1.f / 60.f;
	TestEqual(TEXT("No point light of its own: the core goes with the flame"), NearCore(.2f, .7f, false, false, 0.f, Dt, Time), .7f);
	TestEqual(TEXT("The light not on: the core stays"), NearCore(0.f, 1.f, true, false, 1.f, Dt, Time), 0.f);
	TestEqual(TEXT("On, half of it left by its distance: half the core"), NearCore(.49f, 1.f, true, true, .5f, Dt, Time), .5f, 1e-5f);
	TestEqual(TEXT("On at once: over Handoff Time"), NearCore(0.f, 1.f, true, true, 1.f, .1f, Time), .2f, 1e-5f);
	TestEqual(TEXT("The light takes the flame's share, and so does the core"), NearCore(.3f, .3f, true, true, 1.f, Dt, Time), .3f, 1e-5f);

	const FOwnSettings Own(TEXT("PersonalFarLightsCoreFixture.ini"));
	FVariables Client;
	ACERuntimeOptions::Set(TEXT("EffectLightLimit"), 64.f);
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(ACETestDatDirectory()))) return false;
	constexpr uint32 Lamp = 0x020005D8;
	const FVector LampUnits = FVector::ZeroVector;
	AACERegionSceneryActor* Actor = SpawnObject(*F.World, *Dat, Lamp, FVector::ZeroVector);
	if (!TestTrue(TEXT("The lamp is made with its script"), Actor && Actor->ScriptComponent)) return false;
	auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
	auto* Sub = F.World->GetSubsystem<UPersonalFarLightsSubsystem>();
	FSettings With;
	With.HandoffBand = Band;
	With.HandoffTime = Time;
	{
		UPersonalFarLightsSubsystem::FNearObject& Made = Sub->NearObjects.AddDefaulted_GetRef();
		Made.PlaceUnits = Made.FlameUnits = LampUnits;
		Made.Setup = Lamp;
		Made.Cut = Cut;
		Made.bPoint = true;
	}
	const auto& Object = Sub->NearObjects[0];
	Sub->SinceSearch = 14;
	PersonalFarLightsNear::FReach Reach;
	// One frame, in the client's order: the far lights, the object, the light pool. Away: meters to the camera.
	bool bReach = true;
	auto Frame = [&](float Away, float Seconds)
	{
		F.Look(LampUnits + FVector(Away * 100., 0., 0.));
		if (bReach) Reach.Apply(*F.World, 100.f, 32, 40.f, 100.f);
		Sub->UpdateShares(Seconds, With, F.Eye(), 100.f);
		Actor->ScriptComponent->TickComponent(Seconds, LEVELTICK_All, nullptr);
		Pool->RefreshLights(Seconds);
	};
	auto Strength = [&]()
	{
		float Sum = 0.f;
		for (const UPointLightComponent* Light : F.Points()) Sum += Light->Intensity;
		return Sum;
	};
	for (int32 I = 0; I < 120; ++I) Frame(160.f, Dt);
	TestTrue(TEXT("Past the cut: the whole far light"), Object.Drawn == 255 && Object.DrawnCore == 255);
	for (int32 I = 0; I < 120; ++I) Frame(105.f, Dt);
	TestTrue(TEXT("Nearer than the cut and past the light's 100 m: the client has the lamp and no light for it yet, so all of the far light stays"),
		Object.Share == 1.f && Object.Drawn == 255 && Object.DrawnCore == 255 && Strength() == 0.f);
	for (int32 I = 0; I < 120; ++I) Frame(60.f, Dt);
	const float Full = Strength();
	Note(FString::Printf(TEXT("Yellow Lamp at 60 m: its point light's strength %.2f, far core %d of 255"), Full, Object.DrawnCore));
	if (!TestTrue(TEXT("The client lights the lamp at 60 m"), Full > 0.f)) return false;
	TestTrue(TEXT("and the far core is gone"), Object.DrawnCore == 0 && Object.Drawn == 0);
	// Walking away at 6 m/s: what the far core has and what the light has are one together.
	float Off = 0.f;
	for (float Away = 60.f; Away < 106.f; Away += 6.f * Dt)
	{
		Frame(Away, Dt);
		// A lamp's scene light: light and light.
		Off = FMath::Max(Off, FMath::Abs(Object.DrawnCore / 255.f + Strength() / Full - 1.f));
	}
	Note(FString::Printf(TEXT("From 60 to 106 m at 6 m/s: the far core and the point light together are off by %.3f at most"), Off));
	TestTrue(TEXT("The core comes back as the light goes, within 3%"), Off <= .03f);
	TestTrue(TEXT("and is whole past the light's end, the halo with it"), Object.DrawnCore == 255 && Object.Drawn == 255);
	// No light for it any more: the client's own 35 m and a count of none.
	for (int32 I = 0; I < 120; ++I) Frame(40.f, Dt);
	TestTrue(TEXT("Lit again at 40 m"), Object.DrawnCore == 0 && Strength() > 0.f);
	bReach = false;
	Reach.Release();
	Client.Set(0, 3500.f, .03f);
	int32 Back = 0;
	for (; Back < 120 && Object.DrawnCore < 255; ++Back) Frame(40.f, Dt);
	TestTrue(TEXT("No light left for it: its far light comes back over Handoff Time"),
		Object.DrawnCore == 255 && Object.Drawn == 255 && FMath::IsNearlyEqual(Back * Dt, Time, 4.f * Dt));
	Client.Set(8, 3500.f, .03f);
	bReach = true;
	// A flame with no point light of its own.
	Sub->NearObjects[0].bPoint = false;
	for (int32 I = 0; I < 5; ++I) Frame(105.f, Dt);
	TestTrue(TEXT("A flame the client makes no light of: core and halo go together"), Object.Share == 1.f && Object.DrawnCore == 0 && Object.Drawn == 0);
	Sub->NearObjects[0].bPoint = true;

	// Into the mesh: the larger share in the color's alpha, the other part's rest in its brightness.
	{
		FSprite Flame;
		Flame.Kind = EKind::Flame;
		Flame.Width = Flame.Height = 1.f;
		Flame.Radius = 2.5f;
		Flame.Brightness = 2.f;
		Flame.CoreStrength = 4.f;
		Flame.bHandoff = true;
		FMesh Mesh;
		MakeMesh({Flame}, FIntPoint(0, 0), 100.f, Mesh);
		Sub->NearSpriteObject = {0};
		Sub->NearCoreWhole = Mesh.Core;
		Sub->NearHaloWhole = Mesh.Halo;
		Sub->NearObjects[0].Drawn = 51;
		Sub->NearObjects[0].DrawnCore = 204;
		Sub->NearColors = Mesh.Colors;
		TArray<FVector2D> Core, Halo;
		TArray<FColor> Colors;
		Sub->LeftOver(Core, Halo, Colors);
		TestTrue(TEXT("Four fifths of the core, a fifth of the halo, their sizes as they were"), Core.Num() == 4 && Colors.Num() == 4 && Colors[3].A == 204 && FMath::IsNearlyEqual(Core[3].Y, Mesh.Core[3].Y, 1e-6)
			&& FMath::IsNearlyEqual(Halo[3].Y, .25 * Mesh.Halo[3].Y, 1e-6) && Core[0].X == Mesh.Core[0].X && Halo[0].X == Mesh.Halo[0].X && Mesh.Colors[0].A == 255 && Mesh.Core[0].Y == 8.);
		Sub->NearSpriteObject.Reset();
	}
	Sub->ReleaseShares();
	TestTrue(TEXT("Far lights off: both parts whole again"), Object.Drawn == 255 && Object.DrawnCore == 255);
	Sub->NearObjects.Reset();
	Reach.Release();
	return !HasAnyErrors();
}

/**
 * The colors: a far light has the color of its flame's pictures, by the light each gives; a flame whose pictures are black has
 * its DAT light's. Writes every outdoor kind with a flame and its two colors to Saved/Automation/FarLights_Colors.csv.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsColorsTest, "ACE.Personal.FarLights.Colors", PersonalFarLightsNearTests::Flags)
bool FPersonalFarLightsColorsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsNearTests;
	using namespace PersonalFarLightsFlames;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	{
		FEmitter Red;
		Red.StartWidth = Red.StartHeight = Red.EndWidth = Red.EndHeight = 1.f;
		Red.bBright = Red.bLasting = true;
		Red.Color = FLinearColor(1.f, 0.f, 0.f);
		FEmitter Blue = Red;
		Blue.Color = FLinearColor(0.f, 0.f, 1.f);
		Blue.Level = .25f;
		FEmitter Smoke = Red;
		Smoke.Color = FLinearColor::White;
		Smoke.Level = 0.f;
		const FEmitter Two[] = {Red, Blue}, Smoky[] = {Red, Smoke};
		FFlame Flame;
		Place(Two, FVector3f::ZeroVector, FVector3f::ZeroVector, FQuat4f::Identity, Flame);
		TestTrue(TEXT("Two emitters as large: by the light each gives, four to one"), Flame.bLit && Flame.Color.Equals(FLinearColor(.8f, 0.f, .2f), 1e-4f));
		Place(Smoky, FVector3f::ZeroVector, FVector3f::ZeroVector, FQuat4f::Identity, Flame);
		TestTrue(TEXT("Black smoke around a red flame leaves it red"), Flame.bLit && Flame.Color.Equals(FLinearColor(1.f, 0.f, 0.f), 1e-4f));
		Place(MakeArrayView(&Smoke, 1), FVector3f::ZeroVector, FVector3f::ZeroVector, FQuat4f::Identity, Flame);
		TestFalse(TEXT("Smoke alone gives no light"), Flame.bLit);
	}
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	TArray<PersonalFarLightsReach::FLightWay> Ways;
	if (!TestTrue(TEXT("The DAT pass runs"), PersonalFarLightsReach::Run(Cell, Portal, Ways))) return false;
	PersonalWorldIndex::FIndex Pack;
	if (!TestTrue(TEXT("The pack's index is made"), PersonalWorldIndex::Build(Cell, Portal, Pack))) return false;
	const TMap<uint64, FFact> Facts = FactsOf(Ways);
	FIndex Index;
	MakeIndex(TArray<PersonalWorldIndex::FLight>(Pack.Lights), &Facts, Index);

	auto Hex = [](const FLinearColor& Color) { const FColor C = Color.ToFColor(true); return FString::Printf(TEXT("%02X%02X%02X"), C.R, C.G, C.B); };
	FString Csv = TEXT("setup,name,lights,light_color,flame_color,drawn_color,apart,differ,pictures_have_light,point_light\n");
	int32 Flames = 0, Differ = 0, Unlit = 0, NoPoint = 0;
	for (int32 I = 0; I < Index.Kinds.Num(); ++I)
	{
		const FKindInfo& Kind = Index.Kinds[I];
		if (Kind.bRoom || !Kind.bFlame) continue;
		++Flames;
		const int32 Light = Index.Kind.IndexOfByPredicate([&](int32 Own) { return Own == I; });
		const FFlame* Flame = nullptr;
		for (int32 L = Light; L != INDEX_NONE && L < Index.Lights.Num() && !Flame; ++L)
			if (Index.Kind[L] == I && Index.FlameOf[L] != INDEX_NONE) Flame = &Index.Flames[Index.FlameOf[L]];
		if (!TestNotNull(TEXT("A kind with a flame has a light with one"), Flame)) continue;
		// Both at full level, as displayed: how far the part that differs most is apart.
		const FLinearColor A = FullLevel(Kind.LightColor), B = FullLevel(Kind.Color);
		const FColor ShownA = A.ToFColor(true), ShownB = B.ToFColor(true);
		const int32 Apart = FMath::Max3(FMath::Abs(int32(ShownA.R) - ShownB.R), FMath::Abs(int32(ShownA.G) - ShownB.G), FMath::Abs(int32(ShownA.B) - ShownB.B));
		const bool bDiffer = Apart > 51;
		Differ += bDiffer;
		Unlit += !Kind.bLit;
		NoPoint += !Flame->bPoint;
		Csv += FString::Printf(TEXT("%08X,%s,%d,%s,%s,%s,%d,%s,%s,%s\n"), Kind.Setup, *Kind.Name, Kind.Count, *Hex(A), Kind.bLit ? *Hex(B) : TEXT("none"), *Hex(B), Apart, bDiffer ? TEXT("yes") : TEXT("no"),
			Kind.bLit ? TEXT("yes") : TEXT("no"), Flame->bPoint ? TEXT("yes") : TEXT("no"));
		if (bDiffer || !Kind.bLit) Note(FString::Printf(TEXT("Color %08X %s (%d): light %s, flame %s, drawn %s"), Kind.Setup, *Kind.Name, Kind.Count, *Hex(A), Kind.bLit ? *Hex(B) : TEXT("black"), *Hex(B)));
	}
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/FarLights_Colors.csv");
	TestTrue(TEXT("The table is written"), FFileHelper::SaveStringToFile(Csv, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	Note(FString::Printf(TEXT("Colors: %d kinds with a flame; %d whose light and flame differ by more than a fifth; %d with black pictures; %d with no point light; table %s"), Flames, Differ, Unlit, NoPoint, *Path));
	// The most lamps in one place, for a look at Near Light Count.
	TArray<FVector> Lit;
	for (int32 L = 0; L < Index.Lights.Num(); ++L)
		if (Index.FlameOf[L] != INDEX_NONE && !Index.Inside[L] && Index.Flames[Index.FlameOf[L]].bPoint)
			Lit.Add(FVector((Index.Lights[L].Landblock >> 8) * 192., (Index.Lights[L].Landblock & 0xFF) * 192., 0.) + FVector(Index.Flames[Index.FlameOf[L]].Core));
	int32 Most = 0, MostAt = INDEX_NONE;
	for (int32 A = 0; A < Lit.Num(); ++A)
	{
		int32 Around = 0;
		for (const FVector& Other : Lit) Around += FVector::DistSquared(Lit[A], Other) < 10000.;
		if (Around <= Most) continue;
		Most = Around;
		MostAt = A;
	}
	if (MostAt != INDEX_NONE)
		Note(FString::Printf(TEXT("The most lamps with a point light within 100 m of one of them: %d of %d; %s"), Most, Lit.Num(), *GoLine(Index, NearestKind(Index, Lit[MostAt]), Lit[MostAt] + FVector(1., 0., 0.))));
	const FKindInfo* White = Index.Kinds.FindByPredicate([](const FKindInfo& Kind) { return Kind.Setup == 0x02001582 && !Kind.bRoom; });
	if (TestNotNull(TEXT("02001582, the White Fire"), White))
	{
		// Mayoi: landblock E532.
		Note(FString::Printf(TEXT("The White Fire nearest Mayoi: %s"), *GoLine(Index, int32(White - Index.Kinds.GetData()), FVector(0xE5 * 192. + 96., 0x32 * 192. + 96., 0.))));
		TestTrue(TEXT("Its pictures are black, so it is red, as its light"), !White->bLit && White->Color.R > .99f && White->Color.G < .02f && White->Color.B < .02f);
	}
	const FKindInfo* Lamp = Index.Kinds.FindByPredicate([](const FKindInfo& Kind) { return Kind.Setup == 0x020005D8 && !Kind.bRoom; });
	if (TestNotNull(TEXT("The yellow lamp"), Lamp)) TestTrue(TEXT("The yellow lamp is its pictures' yellow"), Lamp->bLit && Lamp->Color.R > Lamp->Color.G && Lamp->Color.G > 1.5f * Lamp->Color.B);
	return !HasAnyErrors();
}

/**
 * Door Light Distance: read, kept within its range and in the file; each door's light has its strength by it with the client's fade,
 * the last 20 m; given back. All else of a door's light is the client's at every distance: its shadow, cone and radius. There is no
 * character here, so the distance is the camera's (ACE.Personal.LoadCenter.Limits has one). Door Shadow Distance and Door Light by Day are gone; a file that has them still reads, and is written without them.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsDoorsTest, "ACE.Personal.FarLights.Doors", PersonalFarLightsNearTests::Flags)
bool FPersonalFarLightsDoorsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsNearTests;
	using namespace PersonalFarLightsNear;
	{
		IConsoleVariable* Far = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.DoorLightDistance"));
		if (!TestNotNull(TEXT("The variable"), Far)) return false;
		TestTrue(TEXT("It starts at 80 m; the client's own is 40 m"), FCString::Atof(*Far->GetDefaultValue()) == 80.f && FSettings().DoorDistance == 80.f && DoorLightDefault == 80.f && DoorDistance == 40.f * 100.f);
		// As the dashboard sets it; put back with the priority it had.
		const FString Before = Far->GetString();
		const uint32 SetBy = uint32(Far->GetFlags()) & ECVF_SetByMask;
		ON_SCOPE_EXIT
		{
			Far->Set(*Before, ECVF_SetByConsole);
			Far->SetFlags(EConsoleVariableFlags((uint32(Far->GetFlags()) & ~uint32(ECVF_SetByMask)) | SetBy));
		};
		Far->Set(TEXT("10"), ECVF_SetByConsole);
		TestEqual(TEXT("No less than 40 m"), Settings().DoorDistance, 40.f);
		Far->Set(TEXT("900"), ECVF_SetByConsole);
		TestEqual(TEXT("No more than 100 m"), Settings().DoorDistance, 100.f);
	}
	{
		using namespace PersonalFarLightsTable;
		auto Keeps = [](const TCHAR* Wanted) { return GlobalNames().ContainsByPredicate([&](const TCHAR* Name) { return FCString::Strcmp(Name, Wanted) == 0; }); };
		TestTrue(TEXT("The file keeps it"), Keeps(TEXT("DoorLightDistance")));
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalFarLightsDoors.json");
		FFile Old;
		FString Written;
		TestTrue(TEXT("A file with the old values reads"), FFileHelper::SaveStringToFile(FString(TEXT("{\"version\": 2, \"global\": {\"Strength\": 0.7, \"DoorShadowDistance\": 60, \"DoorLightByDay\": 0.5}, \"kinds\": []}")), *Path) && Read(Path, Old));
		TestTrue(TEXT("without them"), Old.Global.Num() == 1 && Old.Global.FindRef(TEXT("Strength")) == .7);
		TestTrue(TEXT("and is written without them"), Write(Path, Old) && FFileHelper::LoadFileToString(Written, *Path) && Written.Contains(TEXT("Strength")) && !Written.Contains(TEXT("DoorShadowDistance")) && !Written.Contains(TEXT("DoorLightByDay")));
		for (const TCHAR* Gone : {TEXT("DoorShadowDistance"), TEXT("DoorLightByDay")})
			TestTrue(FString::Printf(TEXT("%s is gone"), Gone), !Keeps(Gone) && !IConsoleManager::Get().FindConsoleObject(*(FString(TEXT("personal.FarLights.")) + Gone), false));
	}

	const FOwnSettings Own(TEXT("PersonalFarLightsDoorsFixture.ini"));
	FVariables Client;
	FGameWorld F;
	F.Look(FVector::ZeroVector);
	// Twelve doors, 10 m apart from 10 m on, as the client makes them (AACEEnvCellActor::LoadEnvCell, client v185).
	constexpr float Inner = 50.f, Outer = 70.f, Radius = 550.f, Strength = 18.f;
	TArray<USpotLightComponent*> Doors;
	for (int32 I = 0; I < 12; ++I)
	{
		USpotLightComponent* Light = Door(*F.World, FVector(1000. * (I + 1), 0., 0.));
		Light->SetCastShadows(true);
		Light->SetInnerConeAngle(Inner);
		Light->SetOuterConeAngle(Outer);
		Light->SetAttenuationRadius(Radius);
		Light->SetIntensity(Strength);
		Doors.Add(Light);
	}
	auto Have = [&](float Draw, TFunctionRef<float(const USpotLightComponent&)> Share)
	{
		for (const USpotLightComponent* Light : Doors)
			if (!(Light->CastShadows && Light->CastsDynamicShadow() && Light->IsVisible() && Light->InnerConeAngle == Inner && Light->OuterConeAngle == Outer && Light->AttenuationRadius == Radius
				&& FMath::IsNearlyEqual(Light->Intensity, Strength * Share(*Light), 1e-3f) && Light->MaxDrawDistance == Draw && Light->MaxDistanceFadeRange == 2000.f)) return false;
		return true;
	};
	// Full to 20 m before its end, seen from the camera's place; the engine's own limit open.
	auto Are = [&](float End) { return Have(0.f, [&](const USpotLightComponent& Light) { return FMath::Clamp((End - float(FVector::Dist(F.Eye(), Light.GetBoundingSphere().Center))) / 2000.f, 0.f, 1.f); }); };
	auto AreClients = [&]() { return Have(4000.f, [](const USpotLightComponent&) { return 1.f; }); };
	TestTrue(TEXT("As the client makes them: 40 m, full to 20, cut by the engine"), AreClients());
	FReach Reach;
	Reach.Apply(*F.World, 200.f, 8, 40.f, 100.f);
	TestTrue(TEXT("Door Light Distance 40: the client's own light, whatever the lamps have"), Are(4000.f) && Reach.Doors() == 12);
	Reach.Apply(*F.World, 200.f, 8, 70.f, 100.f);
	TestTrue(TEXT("At 70 m: full to 50, with the shadow of every door"), Are(7000.f));
	Reach.Apply(*F.World, 200.f, 8, 100.f, 100.f);
	TestTrue(TEXT("At 100 m: full to 80, with the shadow of every door, near and far, and no count"), Are(10000.f));
	F.Look(FVector(6000., 0., 0.));
	Reach.Apply(*F.World, 200.f, 8, 100.f, 100.f);
	TestTrue(TEXT("From another place: their strength by the distance from there, nothing else changed"), Are(10000.f));
	Reach.Apply(*F.World, 25.f, 8, 100.f, 100.f);
	TestTrue(TEXT("The engine keeps a light 100 m away, also with the lamps at 25 m"), Client.Small->GetFloat() <= ScreenRadius(100.f) && Are(10000.f));
	// What the subsystem does in a dungeon, in a room with no view outside and with the far lights off.
	Reach.ApplyClient(*F.World, DoorLightDefault, 100.f);
	TestTrue(TEXT("As in a dungeon: Door Light Distance, 80 m by default"), Are(8000.f) && Reach.Doors() == 12 && !Reach.IsApplied());
	TestTrue(TEXT("and the client's variables"), Client.Are(FMath::RoundToInt32(ACERuntimeOptions::Get(TEXT("EffectLightLimit"))), 3500.f) && FMath::IsNearlyEqual(Client.Small->GetFloat(), .03f, 1.e-5f));
	Reach.ApplyClient(*F.World, 40.f, 100.f);
	TestTrue(TEXT("Door Light Distance 40 there too: the client's own"), Are(4000.f));
	Reach.Apply(*F.World, 200.f, 8, 100.f, 100.f);
	TestTrue(TEXT("Outdoors again: 100 m again"), Are(10000.f));
	Reach.Release();
	TestTrue(TEXT("At its end: as the client made them"), AreClients() && Reach.Doors() == 0 && !Reach.IsApplied());
	return !HasAnyErrors();
}

/**
 * Flames of objects with no light: the rule for an emitter that looks like fire, the flames it gives an object, what the DAT
 * pass finds outdoors with it (written to Saved/Automation/FarLights_Effects.csv), the kinds they get, Select Nearest outdoors and
 * in a room, and the places of a kind in order.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsEffectsTest, "ACE.Personal.FarLights.Effects", PersonalFarLightsNearTests::Flags)
bool FPersonalFarLightsEffectsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsNearTests;
	using namespace PersonalFarLightsFlames;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	{
		FEmitter Fire;
		Fire.StartWidth = Fire.StartHeight = Fire.EndWidth = Fire.EndHeight = 1.f;
		Fire.bBright = Fire.bLasting = true;
		Fire.Color = FLinearColor(1.f, .5f, 0.f);
		Fire.Level = .6f;
		FEmitter Smoke = Fire, Dust = Fire, Sparks = Fire, Faint = Fire, Other = Fire, Mist = Fire, Mote = Fire, Fog = Fire;
		Mist.Color = FLinearColor(1.f, .99f, 1.f);
		Mote.StartWidth = Mote.EndWidth = .3f;
		FEmitter Field = Fire;
		Field.Spread = 5.f;
		Fog.StartWidth = Fog.EndWidth = 40.f;
		Smoke.Level = 0.f;
		Smoke.Color = FLinearColor::White;
		Dust.bBright = false;
		Sparks.bLasting = false;
		Faint.StartOpacity = Faint.EndOpacity = .05f;
		Other.Birth = FVector3f(3.f, 0.f, 0.f);
		Other.Color = FLinearColor(0.f, 0.f, 1.f);
		TestTrue(TEXT("A fire is one"), IsFire(Fire));
		TestFalse(TEXT("Black smoke is none"), IsFire(Smoke));
		TestFalse(TEXT("Dust that is not bright is none"), IsFire(Dust));
		TestFalse(TEXT("Sparks that go out are none"), IsFire(Sparks));
		TestFalse(TEXT("One too faint to show is none"), IsFire(Faint));
		TestFalse(TEXT("White mist is none"), IsFire(Mist));
		TestFalse(TEXT("A mote is none"), IsFire(Mote));
		TestFalse(TEXT("A sheet of fog is none"), IsFire(Fog));
		TArray<FFlame> Flames;
		PlaceAll({Smoke, Dust, Sparks}, FVector3f::ZeroVector, FQuat4f::Identity, Flames);
		TestTrue(TEXT("An object of smoke, dust and sparks has no flame"), Flames.IsEmpty());
		PlaceAll({Field}, FVector3f::ZeroVector, FQuat4f::Identity, Flames);
		TestTrue(TEXT("Particles spread 5 m about their place are a field, no flame"), IsFire(Field) && Flames.IsEmpty());
		PlaceAll({Smoke, Fire, Sparks}, FVector3f(10.f, 20.f, 5.f), FQuat4f::Identity, Flames);
		TestTrue(TEXT("A fire in smoke: one flame, of the fire's color and at its place"), Flames.Num() == 1 && Flames[0].Emitters == 1 && Flames[0].Color.Equals(FLinearColor(1.f, .5f, 0.f), 1e-4f)
			&& FMath::IsNearlyEqual(Flames[0].Core.X, 10.f, .01f) && FMath::IsNearlyEqual(Flames[0].Core.Y, 20.f, .01f));
		PlaceAll({Fire, Other, Fire}, FVector3f::ZeroVector, FQuat4f::Identity, Flames);
		TestTrue(TEXT("Two fires in one place and one 3 m off: two flames"), Flames.Num() == 2 && Flames[0].Emitters == 2 && Flames[1].Emitters == 1 && FMath::IsNearlyEqual(Flames[1].Core.X, 3.f, .01f) && Flames[1].Color.B > .99f);
	}
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	TArray<PersonalFarLightsReach::FLightWay> Ways;
	TArray<PersonalFarLightsReach::FOpening> Openings;
	PersonalFarLightsReach::FCounts Counts;
	if (!TestTrue(TEXT("The DAT pass runs"), PersonalFarLightsReach::Run(Cell, Portal, Ways, &Counts, nullptr, &Openings))) return false;
	PersonalWorldIndex::FIndex Pack;
	if (!TestTrue(TEXT("The pack's index is made"), PersonalWorldIndex::Build(Cell, Portal, Pack))) return false;
	const TMap<uint64, FFact> Facts = FactsOf(Ways);
	FIndex Plain, Index;
	MakeIndex(TArray<PersonalWorldIndex::FLight>(Pack.Lights), &Facts, Plain, TArray<PersonalFarLightsReach::FOpening>(Openings));
	MakeIndex(TArray<PersonalWorldIndex::FLight>(Pack.Lights), &Facts, Index, TArray<PersonalFarLightsReach::FOpening>(Openings), Ways);

	// A light with no flame that stands with a flame (the lantern on a Yellow or Blue Fire): the flame's far light is the only one there.
	{
		int32 Doubled = 0, Wrong = 0, Twice = 0, Blocks_ = 0;
		FRules Here = Rules(FSettings());
		Here.Reach = 0;
		for (int32 X = 0; X < 255; ++X)
			for (int32 Y = 0; Y < 255; ++Y)
			{
				TArray<FVector> Places;
				for (int32 I = Index.First[X * 255 + Y]; I < Index.First[X * 255 + Y + 1]; ++I)
				{
					if (!Index.Beside[I]) continue;
					++Doubled;
					Wrong += Index.FlameOf[I] != INDEX_NONE;
					Places.Add(FVector(X * 192., Y * 192., 0.) + FVector(Index.Lights[I].Place));
				}
				if (Places.IsEmpty() || Blocks_ >= 60) continue;
				++Blocks_;
				TArray<FSprite> Around;
				Build(Index, FIntPoint(X, Y), Here, Around);
				for (const FSprite& Sprite : Around)
					Twice += Sprite.Kind == EKind::Light && Places.ContainsByPredicate([&](const FVector& Place) { return FVector::Dist(Place, Sprite.Place) < .01; });
			}
		Note(FString::Printf(TEXT("Effects: %d lights with no flame stand with one; looked at in %d landblocks"), Doubled, Blocks_));
		TestTrue(TEXT("There are such lights, none of them a flame"), Doubled > 100 && Wrong == 0);
		TestEqual(TEXT("None has a far light of its own"), Twice, 0);
	}

	// Every setup with a flame script and no light, as the landblocks place it outdoors.
	auto Hex = [](const FLinearColor& Color) { const FColor C = Color.ToFColor(true); return FString::Printf(TEXT("%02X%02X%02X"), C.R, C.G, C.B); };
	TArray<uint32> Setups;
	Counts.Scripted.GetKeys(Setups);
	Setups.Sort([&](uint32 A, uint32 B) { return Counts.Scripted[A].Objects != Counts.Scripted[B].Objects ? Counts.Scripted[A].Objects > Counts.Scripted[B].Objects : A < B; });
	FString Csv = TEXT("setup,objects,flames,fire,first_landblock,landblocks,emitter,is_fire,bright,additive,luminosity,lasting,level,color,point,type,life,start_w,start_h,end_w,end_h,start_opacity,end_opacity,travel_up,reach\n");
	int32 FireSetups = 0;
	for (const uint32 Setup : Setups)
	{
		const PersonalFarLightsReach::FScripted& Found = Counts.Scripted[Setup];
		FireSetups += Found.Flames > 0;
		FString Blocks;
		for (int32 I = 0; I < FMath::Min(Found.Landblocks.Num(), 12); ++I) Blocks += FString::Printf(TEXT("%s%04X"), I ? TEXT(" ") : TEXT(""), Found.Landblocks[I]);
		for (const FEmitter& E : Found.Emitters)
			Csv += FString::Printf(TEXT("%08X,%d,%d,%s,%04X,%s,%08X,%s,%s,%s,%.2f,%s,%.3f,%s,%s,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.0f\n"), Setup, Found.Objects, Found.Flames, Found.bFire ? TEXT("yes") : TEXT("no"),
				Found.FirstLandblock, *Blocks, E.Id, IsFire(E) ? TEXT("yes") : TEXT("no"), E.bBright ? TEXT("yes") : TEXT("no"), E.bAdditive ? TEXT("yes") : TEXT("no"), E.Luminosity, E.bLasting ? TEXT("yes") : TEXT("no"), E.Level, *Hex(E.Color),
				E.bPoint ? TEXT("yes") : TEXT("no"), E.Type, E.Life, E.StartWidth, E.StartHeight, E.EndWidth, E.EndHeight, E.StartOpacity, E.EndOpacity, E.LocalTravel.Z + E.GlobalTravel.Z, E.Reach);
	}
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/FarLights_Effects.csv");
	TestTrue(TEXT("The table is written"), FFileHelper::SaveStringToFile(Csv, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	int32 EffectKinds = 0, EffectLights = 0;
	for (const FKindInfo& Kind : Index.Kinds)
	{
		if (!Kind.bEffect) continue;
		++EffectKinds;
		EffectLights += Kind.Count;
		TestTrue(TEXT("A kind of such flames is an outdoor flame kind with start values of its own"), !Kind.bRoom && Kind.bFlame && !Kind.Start.bTuned && Kind.Start.Strength > 0.f && Kind.Start.CoreStrength == StartCore && Kind.Width > 0.f);
	}
	Note(FString::Printf(TEXT("Effects: %d outdoor objects of %d setups have a flame script and no light; %d objects of %d setups have a fire emitter and stand outdoors: %d flames, %d kinds; table %s"),
		Counts.ScriptedObjects, Setups.Num(), Counts.EffectObjects, FireSetups, Counts.EffectFlames, EffectKinds, *Path));
	TestTrue(TEXT("Some objects have such flames, and not all with a script do"), Counts.EffectObjects > 0 && Counts.EffectObjects < Counts.ScriptedObjects);
	TestTrue(TEXT("Each flame is a light of the index and none is in the pack"), Index.Effects == Counts.EffectFlames && EffectLights == Counts.EffectFlames && Index.Lights.Num() == Plain.Lights.Num() + Counts.EffectFlames && Plain.Effects == 0);
	TestTrue(TEXT("Each setup is a kind, and the kinds of the lights are as they were"), EffectKinds == FireSetups && Index.Kinds.Num() == Plain.Kinds.Num() + EffectKinds);
	TestTrue(TEXT("The openings are lit as before"), Index.Openings.Num() == Plain.Openings.Num());
	// Redspire's fire bursts (setup 02000B22, landblock 17B2) are among them; the chimney smoke that stands there too (0200043B) is not.
	{
		const PersonalFarLightsReach::FScripted* Bursts = Counts.Scripted.Find(0x02000B22);
		const PersonalFarLightsReach::FScripted* SmokeThere = Counts.Scripted.Find(0x0200043B);
		TestTrue(TEXT("Redspire's fire bursts have a flame each"), Bursts && Bursts->Landblocks.Contains(uint16(0x17B2)) && Bursts->Objects > 0 && Bursts->Flames == Bursts->Objects);
		TestTrue(TEXT("The smoke there has none"), SmokeThere && SmokeThere->Landblocks.Contains(uint16(0x17B2)) && SmokeThere->Flames == 0);
		const PersonalFarLightsReach::FScripted* Fountain = Counts.Scripted.Find(0x0200027B);
		TestTrue(TEXT("A fountain's water has none"), Fountain && Fountain->Objects > 100 && Fountain->Flames == 0);
		const FKindInfo* Kind = Index.Kinds.FindByPredicate([](const FKindInfo& Kind) { return Kind.Setup == 0x02000B22 && !Kind.bRoom; });
		if (TestNotNull(TEXT("The bursts' kind"), Kind))
			Note(FString::Printf(TEXT("Redspire's fire bursts: setup 02000B22, kind %s, %d flames, %.2f m wide and %.2f m high, start strength %.2f, size %.2f; %s"), *Kind->Name, Kind->Count, Kind->Width, Kind->Height, Kind->Start.Strength, Kind->Start.Size,
				*GoLine(Index, int32(Kind - Index.Kinds.GetData()), FVector(0x17 * 192. + 96., 0xB2 * 192. + 96., 0.))));
	}
	for (const FKindInfo& Kind : Index.Kinds)
		if (Kind.bEffect) Note(FString::Printf(TEXT("Effect kind %08X %s: %d flames, %.2f x %.2f m, glow %.2f, start strength %.2f, size %.2f, core size %.2f"), Kind.Setup, *Kind.Name, Kind.Count, Kind.Width, Kind.Height, Kind.Glow, Kind.Start.Strength, Kind.Start.Size, Kind.Start.CoreSize));
	// The setups around Redspire (40.8, 83.1W): which of them have a flame.
	for (const uint32 Setup : Setups)
	{
		const PersonalFarLightsReach::FScripted& Found = Counts.Scripted[Setup];
		for (const uint16 Landblock : Found.Landblocks)
		{
			const int32 X = Landblock >> 8, Y = Landblock & 0xFF;
			if (FMath::Abs(X - 0x17) > 2 || (FMath::Abs(Y - 0xB2) > 2 && FMath::Abs(Y - 0x4C) > 2)) continue;
			Note(FString::Printf(TEXT("Near Redspire, landblock %04X: setup %08X, %d objects in the world, %d flames, %d emitters"), Landblock, Setup, Found.Objects, Found.Flames, Found.Emitters.Num()));
		}
	}

	// Select Nearest: outdoors the nearest outdoor light, in a room the nearest room light. From a room light's own place in Holtburg.
	{
		int32 Room = INDEX_NONE;
		for (int32 I = 0; I < Index.Lights.Num() && Room == INDEX_NONE; ++I)
			if (Index.Lights[I].Landblock == 0xA9B4 && Index.Kinds.IsValidIndex(Index.Kind[I]) && Index.Kinds[Index.Kind[I]].bRoom) Room = I;
		if (TestTrue(TEXT("A room light in Holtburg"), Room != INDEX_NONE))
		{
			const FVector From = FVector(0xA9 * 192., 0xB4 * 192., 0.) + FVector(Index.Lights[Room].Place);
			double FarOut = 0., FarIn = 0.;
			const int32 Out = NearestKind(Index, From, &FarOut, ENearest::Outdoor), In = NearestKind(Index, From, &FarIn, ENearest::Room);
			TestTrue(TEXT("In the room: a room light, at no distance"), Index.Kinds.IsValidIndex(In) && Index.Kinds[In].bRoom && FarIn < .01);
			TestTrue(TEXT("Outdoors from the same place: an outdoor light, further off"), Index.Kinds.IsValidIndex(Out) && !Index.Kinds[Out].bRoom && FarOut > FarIn);
			TestEqual(TEXT("Any: the nearest of the two"), NearestKind(Index, From), In);
		}
	}
	// A flame with no light is found outdoors beside it.
	const int32 Effect = Index.Kinds.IndexOfByPredicate([](const FKindInfo& Kind) { return Kind.bEffect; });
	if (TestTrue(TEXT("A kind of flames with no light"), Effect != INDEX_NONE))
	{
		const int32 Light = Index.Kind.IndexOfByKey(Effect);
		const FVector At = FVector((Index.Lights[Light].Landblock >> 8) * 192., (Index.Lights[Light].Landblock & 0xFF) * 192., 0.) + FVector(Index.Flames[Index.FlameOf[Light]].Core);
		TestEqual(TEXT("Select Nearest outdoors beside one finds its kind"), NearestKind(Index, At, nullptr, ENearest::Outdoor), Effect);
		TestTrue(TEXT("and Go has a line to it"), GoLine(Index, Effect, At + FVector(5., 0., 0.)).StartsWith(TEXT("@teleloc 0x")));
	}
	// Next Place: every light of the kind, nearest first, then the first again.
	{
		const int32 Lamp = Index.Kinds.IndexOfByPredicate([](const FKindInfo& Kind) { return Kind.Setup == 0x020005D8 && !Kind.bRoom; });
		if (!TestTrue(TEXT("The yellow lamp's kind"), Lamp != INDEX_NONE)) return false;
		const FVector From(0xA9 * 192. + 96., 0xB4 * 192. + 96., 60.);
		const TArray<FPlace> Found = Places(Index, Lamp, From);
		bool bOrdered = true;
		for (int32 I = 1; I < Found.Num(); ++I) bOrdered &= FVector::DistSquared(Found[I - 1].Target, From) <= FVector::DistSquared(Found[I].Target, From);
		TestTrue(TEXT("Every lamp of the kind, nearest first"), Found.Num() == Index.Kinds[Lamp].Count && Found.Num() > 3 && bOrdered);
		TestEqual(TEXT("Go's line is the first place's"), GoLine(Index, Lamp, From), PlaceLine(Found[0], false, From));
		const int32 RoomKind = Index.Kinds.IndexOfByPredicate([](const FKindInfo& Kind) { return Kind.bRoom && Kind.Count > 3; });
		if (TestTrue(TEXT("A room kind"), RoomKind != INDEX_NONE))
		{
			const TArray<FPlace> Rooms = Places(Index, RoomKind, From);
			TestTrue(TEXT("A room kind's places are its openings, each with its way out"), Rooms.Num() >= Index.Kinds[RoomKind].Count && Rooms[0].Out.Size() > .9);
		}
		FGameWorld F;
		auto* Sub = F.World->GetSubsystem<UPersonalFarLightsSubsystem>();
		const PersonalFarLightsTable::FTablePtr TableBefore = PersonalFarLightsTable::Current();
		ON_SCOPE_EXIT { PersonalFarLightsTable::Untune(); PersonalFarLightsTable::Replace(PersonalFarLightsTable::FTable(*TableBefore)); };
		Sub->Index = MakeShared<FIndex, ESPMode::ThreadSafe>(Index);
		TestTrue(TEXT("The lamp's kind is tuned"), Sub->Select(Lamp + 1).StartsWith(TEXT("Tuned (")));
		// As Go leaves it, from From: the character has no place in this world.
		Sub->Sequence = Found;
		Sub->SequenceFrom = From;
		Sub->SequenceKind = Lamp;
		Sub->SequenceAt = 0;
		const FString Second = Sub->NextPlace(), Third = Sub->NextPlace();
		TestEqual(TEXT("Next Place: the second"), Second, PlaceLine(Found[1], false, From) + FString::Printf(TEXT("\nPlace 2 of %d"), Found.Num()));
		TestEqual(TEXT("and the third"), Third, PlaceLine(Found[2], false, From) + FString::Printf(TEXT("\nPlace 3 of %d"), Found.Num()));
		Sub->SequenceAt = Found.Num() - 1;
		TestTrue(TEXT("After the last, the first again"), Sub->NextPlace().EndsWith(FString::Printf(TEXT("\nPlace 1 of %d"), Found.Num())));
		Sub->Select(Lamp == 0 ? 2 : 1);
		TestTrue(TEXT("Another kind tuned: its places start anew"), Sub->Sequence.IsEmpty() && Sub->SequenceKind == INDEX_NONE);
		Sub->Index.Reset();
	}
	return !HasAnyErrors();
}

/**
 * What the near lights cost: a town and the landblocks around it at night as the client builds them, drawn offscreen at
 * 1920 x 1080 from beside the lamp with the most others around it, in four directions, timed on the GPU: at Holtburg and at the
 * place with the most lamps (F518). Each case with how many door lights are in reach. Run by
 * name, not with ACE.Personal.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsNearCostTest, "ACE.Performance.PersonalNearLights", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FPersonalFarLightsNearCostTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsNearTests;
	using namespace PersonalFarLightsNear;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	if (!TestTrue(TEXT("A renderer with GPU timestamps"), FApp::CanEverRender() && GSupportsTimestampRenderQueries)) return false;
	const FOwnSettings Own(TEXT("PersonalFarLightsCostFixture.ini"));
	FVariables Client;
	ACERuntimeOptions::Set(TEXT("EffectLightLimit"), 64.f);
	auto Measure = [&](const TCHAR* Place, int32 MiddleX, int32 MiddleY)
	{
		FGameWorld F;
		auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
		if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(ACETestDatDirectory()))) return;
		int32 Rooms = 0, Blocks = 0;
		BuildTown(F, *Dat, MiddleX, MiddleY, Rooms, Blocks);
		if (!TestTrue(FString::Printf(TEXT("%s: nine landblocks and their rooms"), Place), Blocks == 9 && Rooms > 0)) return;

		TArray<UACEScriptComponent*> Scripts;
		for (TObjectIterator<UACEScriptComponent> It; It; ++It)
			if (It->GetWorld() == F.World && It->GetOwner() && It->IsRegistered()) Scripts.Add(*It);
		// Beside the lamp with the most others within 100 m, as the character's camera stands: 4 m off and a little over its flame.
		auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
		TArray<FVector> Lamps;
		for (const UACEScriptComponent* Script : Scripts) Lamps.Add(Script->GetOwner()->GetActorLocation());
		FVector Eye = FVector::ZeroVector;
		int32 Most = -1;
		for (const FVector& Lamp : Lamps)
		{
			int32 Around = 0;
			for (const FVector& Other : Lamps) Around += FVector::Dist(Lamp, Other) < 10000.;
			if (Around <= Most) continue;
			Most = Around;
			Eye = Lamp + FVector(400., 0., 350.);
		}
		Note(FString::Printf(TEXT("Cost at %s: from %s, %d lit objects within 100 m"), Place, *Eye.ToString(), Most));
		auto* Holder = F.World->SpawnActor<AActor>();
		auto* Target = NewObject<UTextureRenderTarget2D>(Holder);
		const FIntPoint Size(1920, 1080);
		Target->InitCustomFormat(Size.X, Size.Y, PF_FloatRGBA, false);
		auto* Capture = NewObject<USceneCaptureComponent2D>(Holder);
		Capture->TextureTarget = Target;
		Capture->FOVAngle = 90.f;
		Capture->CaptureSource = SCS_SceneColorHDRNoAlpha;
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->bAlwaysPersistRenderingState = true;
		Capture->ShowFlags.SetEyeAdaptation(false);
		Capture->ShowFlags.SetFog(false);
		Capture->RegisterComponent();
		constexpr int32 Frames = 32, Warm = 8;
		struct FTiming { FRenderQueryRHIRef Start, End; };
		TArray<FTiming> Queries;
		for (int32 I = 0; I < Frames; ++I) Queries.Add({RHICreateRenderQuery(RQT_AbsoluteTime), RHICreateRenderQuery(RQT_AbsoluteTime)});
		struct FCase
		{
			const TCHAR* Name;
			int32 Count;
			float Distance, Doorways;
			bool bLights;
			TArray<double> Gpu, Cpu;
			int32 Lamps = 0, Doors = 0;
			/** The pictures' light in the four directions together. */
			double Light = 0.;
		};
		TArray<FCase> Cases;
		auto Add = [&](const TCHAR* Name, int32 Count, float Distance, float Doorways, bool bLights = true)
		{
			FCase& Case = Cases.AddDefaulted_GetRef();
			Case.Name = Name;
			Case.Count = Count;
			Case.Distance = Distance;
			Case.Doorways = Doorways;
			Case.bLights = bLights;
		};
		Add(TEXT("no near lights"), 0, 35.f, 40.f, false);
		Add(TEXT("the client's: 8 at 35 m, doors to 40 m"), 8, 35.f, 40.f);
		// The saved values' lamps, and the doors at both ends of Door Light Distance.
		Add(TEXT("32 lamps at 320 m, Door Light Distance 40"), 32, 320.f, 40.f);
		Add(TEXT("32 lamps at 320 m, Door Light Distance 100"), 32, 320.f, 100.f);
		const TArray<USpotLightComponent*> DoorLights = DoorLightsOf(F.World);
		FReach Reach;
		// The four directions' pictures.
		auto Pictures = [&]()
		{
			TArray<FFloat16Color> All;
			for (int32 View = 0; View < 4; ++View)
			{
				Capture->SetWorldLocationAndRotation(Eye, FRotator(-8., 90. * View, 0.));
				F.World->SendAllEndOfFrameUpdates();
				Capture->CaptureScene();
				TArray<FFloat16Color> Pixels;
				Target->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Pixels);
				All.Append(Pixels);
			}
			return All;
		};
		auto Level = [](const FFloat16Color& Pixel) { return double(Pixel.R.GetFloat()) + Pixel.G.GetFloat() + Pixel.B.GetFloat(); };
		for (int32 Round = 0; Round < 3; ++Round)
			for (int32 N = 0; N < Cases.Num(); ++N)
			{
				FCase& Case = Cases[(N + Round * 2) % Cases.Num()];
				// The first two are the client's own values.
				Reach.Release();
				Client.Set(Case.bLights ? 8 : 0, 3500.f, .03f);
				for (USpotLightComponent* Light : DoorLights) Light->SetVisibility(Case.bLights);
				for (int32 I = -Warm; I < Frames; ++I)
				{
					const FRotator Turn(-8., 90. * (FMath::Max(I, 0) % 4), 0.);
					F.Look(Eye, Turn);
					if (Case.Distance > 35.f) Reach.Apply(*F.World, Case.Distance, Case.Count, Case.Doorways, 100.f);
					for (UACEScriptComponent* Script : Scripts)
						if (IsValid(Script)) Script->TickComponent(1.f / 30.f, LEVELTICK_All, nullptr);
					const double Start = FPlatformTime::Seconds();
					Pool->RefreshLights(1.f / 30.f);
					if (I >= 0) Case.Cpu.Add((FPlatformTime::Seconds() - Start) * 1000.);
					Capture->SetWorldLocationAndRotation(Eye, Turn);
					F.World->SendAllEndOfFrameUpdates();
					if (I == -Warm)
					{
#if WITH_EDITOR
						if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
					}
					if (I == 0) FlushRenderingCommands();
					if (I >= 0)
					{
						ENQUEUE_RENDER_COMMAND(PersonalNearLightsStart)([Q = Queries[I].Start](FRHICommandListImmediate& List) { List.EndRenderQuery(Q); });
					}
					Capture->CaptureScene();
					if (I >= 0)
					{
						ENQUEUE_RENDER_COMMAND(PersonalNearLightsEnd)([Q = Queries[I].End](FRHICommandListImmediate& List) { List.EndRenderQuery(Q); });
					}
				}
				ENQUEUE_RENDER_COMMAND(PersonalNearLightsRead)([&Queries, &Case](FRHICommandListImmediate& List)
				{
					List.ImmediateFlush(EImmediateFlushType::FlushRHIThread);
					for (const FTiming& Q : Queries)
					{
						uint64 A = 0, B = 0;
						if (RHIGetRenderQueryResult(Q.Start, A, true) && RHIGetRenderQueryResult(Q.End, B, true) && B > A) Case.Gpu.Add(double(B - A) / 1000.);
					}
				});
				FlushRenderingCommands();
				Case.Lamps = F.Points().Num();
				Case.Doors = 0;
				// To the light's bounding sphere, as the engine cuts it and as Door Light Distance measures since what is loaded is measured from the character.
				for (const USpotLightComponent* Light : DoorLights)
					Case.Doors += Light->IsVisible() && Light->CastsDynamicShadow() && Light->Intensity > 0.f && (Light->MaxDrawDistance == 0.f || FVector::Dist(Light->GetBoundingSphere().Center, Eye) < Light->MaxDrawDistance);
				Case.Light = 0.;
				const TArray<FFloat16Color> Pixels = Pictures();
				for (const FFloat16Color& Pixel : Pixels) Case.Light += Level(Pixel) / FMath::Max(Pixels.Num(), 1);
			}
		Reach.Release();
		auto Middle = [](TArray<double> Values) { Values.Sort(); return Values.IsEmpty() ? 0. : Values[Values.Num() / 2]; };
		Note(FString::Printf(TEXT("Near light cost on %s, 1920 x 1080, %s at night: %d landblocks, %d rooms with a way out, %d door lights, %d scripts"), *GRHIAdapterName, Place, Blocks, Rooms, DoorLights.Num(), Scripts.Num()));
		for (const FCase& Case : Cases)
			Note(FString::Printf(TEXT("Cost at %s, %s: GPU %.2f ms (middle of %d), light pool %.3f ms on the game thread; %d lamps lit, %d doors in reach, each with its shadow; mean picture level %.5f"),
				Place, Case.Name, Middle(Case.Gpu), Case.Gpu.Num(), Middle(Case.Cpu), Case.Lamps, Case.Doors, Case.Light));
		TestTrue(FString::Printf(TEXT("%s: no fewer lamps are lit at 320 m than at 35"), Place), Cases[2].Lamps >= Cases[1].Lamps && Cases[1].Lamps > 0);
		TestTrue(FString::Printf(TEXT("%s: the doors at 40 m are the client's, and at 100 m there are no fewer"), Place), Cases[2].Doors == Cases[1].Doors && Cases[3].Doors >= Cases[2].Doors);
		TestFalse(FString::Printf(TEXT("%s: every case was timed"), Place), Cases.ContainsByPredicate([](const FCase& Case) { return Case.Gpu.Num() < 48; }));
	};
	Measure(TEXT("Holtburg"), 0xA9, 0xB4);
	Measure(TEXT("F518, the most lamps"), 0xF5, 0x18);
	return !HasAnyErrors();
}

/**
 * What Far Lights costs at midday: Holtburg and the landblocks around it under a sun with shadows, drawn offscreen at 1920 x 1080
 * from beside the lamp with the most others around it, in four directions, timed on the GPU. Off: the client's own 8 lamps at 35 m
 * and doors at 40 m. On: the far flames out to the far terrain's reach, with the near lights and the doors as the client's
 * FarLights.json has them. Three runs each in mixed order. Every near flame's far light is whole here, more than in game. Run by
 * name, not with ACE.Personal.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsDayCostTest, "ACE.Performance.PersonalFarLightsByDay", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FPersonalFarLightsDayCostTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsNearTests;
	using namespace PersonalFarLightsNear;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	if (!TestTrue(TEXT("A renderer with GPU timestamps"), FApp::CanEverRender() && GSupportsTimestampRenderQueries)) return false;
	const FOwnSettings Own(TEXT("PersonalFarLightsDayCostFixture.ini"));
	FVariables Client;
	// The client's file's values for the run; the variables and the kinds are put back at the end.
	TArray<TPair<IConsoleVariable*, FString>> Before;
	for (const TCHAR* Name : PersonalFarLightsTable::GlobalNames())
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*(FString(TEXT("personal.FarLights.")) + Name))) Before.Emplace(Variable, Variable->GetString());
	const PersonalFarLightsTable::FTablePtr TableBefore = PersonalFarLightsTable::Current();
	ON_SCOPE_EXIT
	{
		for (const auto& Pair : Before) Pair.Key->Set(*Pair.Value, ECVF_SetByConsole);
		PersonalFarLightsTable::Replace(PersonalFarLightsTable::FTable(*TableBefore));
	};
	if (!TestTrue(TEXT("The client's file reads"), PersonalFarLightsTable::Load(PersonalFarLightsTable::FilePath()))) return false;

	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	TArray<PersonalFarLightsReach::FLightWay> Ways;
	TArray<PersonalFarLightsReach::FOpening> Openings;
	PersonalWorldIndex::FIndex Pack;
	if (!TestTrue(TEXT("The lights are read"), PersonalFarLightsReach::Run(Cell, Portal, Ways, nullptr, nullptr, &Openings) && PersonalWorldIndex::Build(Cell, Portal, Pack))) return false;
	const TMap<uint64, FFact> Facts = FactsOf(Ways);
	FIndex Index;
	MakeIndex(MoveTemp(Pack.Lights), &Facts, Index, MoveTemp(Openings), Ways);
	Fill(Index);

	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(Directory))) return false;
	const FIntPoint Center(0xA9, 0xB4);
	int32 Rooms = 0, Blocks = 0;
	BuildTown(F, *Dat, Center.X, Center.Y, Rooms, Blocks);
	if (!TestTrue(TEXT("Nine landblocks and their rooms"), Blocks == 9 && Rooms > 0)) return false;
	TArray<UACEScriptComponent*> Scripts;
	for (TObjectIterator<UACEScriptComponent> It; It; ++It)
		if (It->GetWorld() == F.World && It->GetOwner() && It->IsRegistered()) Scripts.Add(*It);
	FVector Eye = FVector::ZeroVector;
	int32 Most = -1;
	for (const UACEScriptComponent* Script : Scripts)
	{
		const FVector Lamp = Script->GetOwner()->GetActorLocation();
		int32 Around = 0;
		for (const UACEScriptComponent* Other : Scripts) Around += FVector::Dist(Lamp, Other->GetOwner()->GetActorLocation()) < 10000.;
		if (Around <= Most) continue;
		Most = Around;
		Eye = Lamp + FVector(400., 0., 350.);
	}

	const FSettings With = Settings();
	FRules Wanted = Rules(With);
	Wanted.Reach = FMath::RoundToInt32(ACERuntimeOptions::Get(TEXT("PersonalFarTerrainRadius")));
	TArray<FSprite> Sprites;
	FCounts Counts;
	Build(Index, Center, Wanted, Sprites, &Counts);
	FMesh Made;
	MakeMesh(Sprites, Center, 100.f, Made);
	auto* Holder = F.World->SpawnActor<AActor>();
	auto* FarMesh = NewObject<UProceduralMeshComponent>(Holder);
	Holder->SetRootComponent(FarMesh);
	// As the subsystem has it.
	FarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FarMesh->SetCastShadow(false);
	FarMesh->bNeverDistanceCull = true;
	FarMesh->SetBoundsScale(1.5f);
	FarMesh->RegisterComponent();
	FarMesh->SetWorldLocation(Origin(Center, 100.f));
	FarMesh->CreateMeshSection(0, Made.Vertices, Made.Triangles, Made.Normals, Made.Corner, Made.Core, Made.Halo, Made.Fade, Made.Colors, Made.Tangents, false);
	UMaterial* Material = LoadObject<UMaterial>(nullptr, MaterialPath);
	if (!TestNotNull(TEXT("The material file loads"), Material)) return false;
	auto* Instance = UMaterialInstanceDynamic::Create(Material, Holder);
	const float Night = Darkness(.5f);
	TestTrue(TEXT("Midday: the flames' far lights are drawn"), Night == 0.f && IsDrawn(true, Night, With));
	SetParameters(*Instance, With, Night, 100.f, WallsEnd(8));
	FarMesh->SetMaterial(0, Instance);
	auto* Sun = NewObject<UDirectionalLightComponent>(Holder);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetIntensity(3.f);
	Sun->SetCastShadows(true);
	Sun->RegisterComponent();
	Sun->SetWorldRotation(FRotator(-65., 40., 0.));

	auto* Target = NewObject<UTextureRenderTarget2D>(Holder);
	Target->InitCustomFormat(1920, 1080, PF_FloatRGBA, false);
	auto* Capture = NewObject<USceneCaptureComponent2D>(Holder);
	Capture->TextureTarget = Target;
	Capture->FOVAngle = 90.f;
	Capture->CaptureSource = SCS_SceneColorHDRNoAlpha;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true;
	Capture->ShowFlags.SetEyeAdaptation(false);
	Capture->ShowFlags.SetFog(false);
	Capture->RegisterComponent();
	constexpr int32 Frames = 64, Warm = 8;
	struct FTiming { FRenderQueryRHIRef Start, End; };
	TArray<FTiming> Queries;
	for (int32 I = 0; I < Frames; ++I) Queries.Add({RHICreateRenderQuery(RQT_AbsoluteTime), RHICreateRenderQuery(RQT_AbsoluteTime)});
	auto Middle = [](TArray<double> Values) { Values.Sort(); return Values.IsEmpty() ? 0. : Values[Values.Num() / 2]; };
	auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
	FReach Reach;
	TArray<double> Gpu[2], Light[2];
	Note(FString::Printf(TEXT("Far lights by day on %s, 1920 x 1080, Holtburg at midday: %d sprites (%d outdoor lights, %d of them flames, %d openings) out to ring %d; %d lit objects within 100 m; near lights %d at %.0f m, doors %.0f m"),
		*GRHIAdapterName, Counts.Sprites(), Counts.Outdoor, Counts.Flames, Counts.Room, Wanted.Reach, Most, With.NearCount, With.NearDistance, With.DoorDistance));
	// The first run, with everything on, is not counted: the shaders are compiled and read in it.
	for (const int32 Run : {2, 0, 1, 1, 0, 0, 1})
	{
		const int32 On = Run != 0;
		Reach.Release();
		Client.Set(8, 3500.f, .03f);
		FarMesh->SetVisibility(On != 0);
		TArray<double> Times, Cpu;
		for (int32 I = -Warm; I < Frames; ++I)
		{
			const FRotator Turn(-8., 90. * (FMath::Max(I, 0) % 4), 0.);
			F.Look(Eye, Turn);
			if (On) Reach.Apply(*F.World, With.NearDistance, With.NearCount, With.DoorDistance, 100.f);
			for (UACEScriptComponent* Script : Scripts)
				if (IsValid(Script)) Script->TickComponent(1.f / 30.f, LEVELTICK_All, nullptr);
			const double Start = FPlatformTime::Seconds();
			Pool->RefreshLights(1.f / 30.f);
			if (I >= 0) Cpu.Add((FPlatformTime::Seconds() - Start) * 1000.);
			Capture->SetWorldLocationAndRotation(Eye, Turn);
			F.World->SendAllEndOfFrameUpdates();
#if WITH_EDITOR
			if (I == -Warm && GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
			if (I == 0) FlushRenderingCommands();
			if (I >= 0)
			{
				ENQUEUE_RENDER_COMMAND(PersonalFarLightsDayStart)([Q = Queries[I].Start](FRHICommandListImmediate& List) { List.EndRenderQuery(Q); });
			}
			Capture->CaptureScene();
			if (I >= 0)
			{
				ENQUEUE_RENDER_COMMAND(PersonalFarLightsDayEnd)([Q = Queries[I].End](FRHICommandListImmediate& List) { List.EndRenderQuery(Q); });
			}
		}
		ENQUEUE_RENDER_COMMAND(PersonalFarLightsDayRead)([&Queries, &Times](FRHICommandListImmediate& List)
		{
			List.ImmediateFlush(EImmediateFlushType::FlushRHIThread);
			for (const FTiming& Q : Queries)
			{
				uint64 A = 0, B = 0;
				if (RHIGetRenderQueryResult(Q.Start, A, true) && RHIGetRenderQueryResult(Q.End, B, true) && B > A) Times.Add(double(B - A) / 1000.);
			}
		});
		FlushRenderingCommands();
		// The picture's light, so it is seen that the far lights were drawn.
		TArray<FFloat16Color> Pixels;
		Target->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Pixels);
		double Sum = 0.;
		for (const FFloat16Color& Pixel : Pixels) Sum += (double(Pixel.R.GetFloat()) + Pixel.G.GetFloat() + Pixel.B.GetFloat()) / FMath::Max(Pixels.Num(), 1);
		TestTrue(TEXT("The run was timed"), Times.Num() >= Frames * 3 / 4);
		if (Run == 2) continue;
		Gpu[On].Add(Middle(Times));
		Light[On].Add(Sum);
		Note(FString::Printf(TEXT("By day, Far Lights %s, run %d: GPU %.2f ms (middle of %d), light pool %.3f ms on the game thread; %d lamps lit; mean picture level %.5f"),
			On ? TEXT("on") : TEXT("off"), Gpu[On].Num(), Gpu[On].Last(), Times.Num(), Middle(Cpu), F.Points().Num(), Sum));
	}
	Reach.Release();
	Note(FString::Printf(TEXT("By day: off %.2f ms, on %.2f ms, the middle of three runs each; Far Lights costs %.2f ms"), Middle(Gpu[0]), Middle(Gpu[1]), Middle(Gpu[1]) - Middle(Gpu[0])));
	TestTrue(TEXT("The far lights add light at midday"), Middle(Light[1]) > Middle(Light[0]));
	TestFalse(TEXT("The material has no compile error"), Material->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform));
	return !HasAnyErrors();
}
#endif
