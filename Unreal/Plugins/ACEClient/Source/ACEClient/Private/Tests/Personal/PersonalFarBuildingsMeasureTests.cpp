#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "ACETypes.h"
#include "Async/TaskGraphInterfaces.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACESetupMeshBuilder.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalFarBuildings.h"
#include "Personal/PersonalFarScenery.h"
#include "Personal/PersonalFarSceneryPlacement.h"
#include "Personal/PersonalFarScenerySubsystem.h"
#include "Personal/PersonalFarTerrain.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalFarTerrainMesh.h"
#include "Personal/PersonalWorldIndex.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "RHICommandList.h"
#include "TextureResource.h"
#include "Tests/ACETestDatDirectory.h"
#include "Tests/Personal/PersonalTestDatFingerprint.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

/** Measurements of the far buildings. Run by name, not with ACE.Personal; every one adds its lines to Saved/Personal/FarBuildings.csv. */
namespace PersonalFarBuildingsMeasure
{
	constexpr float WorldScale = 100.f;

	/** The environment variable ACE_FARBUILDINGS_LABEL names the run. */
	FString Label()
	{
		const FString Named = FPlatformMisc::GetEnvironmentVariable(TEXT("ACE_FARBUILDINGS_LABEL"));
		return Named.IsEmpty() ? FString(TEXT("run")) : Named;
	}
	void Write(const FString& Place, const FString& What, double Value)
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Personal/FarBuildings.csv");
		if (!IFileManager::Get().FileExists(*Path)) FFileHelper::SaveStringToFile(TEXT("label,place,what,value\n"), *Path);
		const FString Line = FString::Printf(TEXT("%s,%s,%s,%.4f\n"), *Label(), *Place, *What, Value);
		FFileHelper::SaveStringToFile(Line, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		UE_LOG(LogTemp, Display, TEXT("FARBUILDINGS %s"), *Line.TrimEnd());
	}

	struct FGameWorld
	{
		UWorld* World;
		UGameInstance* Game;
		FGameWorld()
		{
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Game = NewObject<UGameInstance>(GEngine);
			World->SetGameInstance(Game);
			Context.OwningGameInstance = Game;
			Context.SetCurrentWorld(World);
			Game->OnWorldChanged(nullptr, World);
			Game->Init();
			World->Tick(LEVELTICK_TimeOnly, .01f);
		}
		~FGameWorld()
		{
			Game->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	/** The building index as the world pack has it, from the DAT files. */
	FPersonalFarBuildings::FPtr MakeIndex(const FString& Directory)
	{
		FACEDatDatabase Cell, Portal;
		PersonalWorldIndex::FIndex Index;
		if (!Cell.Open(Directory / TEXT("client_cell_1.dat")) || !Portal.Open(Directory / TEXT("client_portal.dat")) || !PersonalWorldIndex::Build(Cell, Portal, Index)) return nullptr;
		return FPersonalFarBuildings::Make(MoveTemp(Index.Buildings), MoveTemp(Index.Models));
	}

	double Middle(TArray<double> Values) { Values.Sort(); return Values.IsEmpty() ? 0. : Values[Values.Num() / 2]; }

	FIntPoint BlockOf(const FVector& Place)
	{
		const FVector Unit = FACEPosition::AceVectorToUnreal(FVector(192., 192., 0.), WorldScale);
		return FIntPoint(FMath::FloorToInt32(Place.X / Unit.X), FMath::FloorToInt32(Place.Y / Unit.Y));
	}
	bool WaitForSetups(UACEDatSubsystem& Dat, TConstArrayView<uint32> Ids, double Seconds = 60.)
	{
		const double Start = FPlatformTime::Seconds();
		for (;;)
		{
			bool bWaiting = false;
			for (const uint32 Id : Ids)
			{
				const auto Status = Dat.RequestSetupMesh(Id, WorldScale, 0);
				bWaiting |= Status == UACEDatSubsystem::EACESetupMeshStatus::Pending || Status == UACEDatSubsystem::EACESetupMeshStatus::NotReady;
			}
			if (!bWaiting) return true;
			if (FPlatformTime::Seconds() - Start > Seconds) return false;
			FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
			FPlatformProcess::Sleep(.002f);
		}
	}
	/** Height of what is drawn of a model, in meters: no collision, no transparent sections. */
	float DrawnHeight(const FACEBuiltSetupMesh& Built)
	{
		double Low = MAX_dbl, High = -MAX_dbl;
		for (const FACEBuiltSetupPart& Part : Built.Parts)
			for (const FACEBuiltMeshSection& Section : Part.Sections)
			{
				if (Section.bCollisionOnly || Section.bFullyTransparent) continue;
				for (const FVector& Vertex : Section.Vertices)
				{
					const double Z = Part.BindTransform.TransformPosition(Vertex).Z;
					Low = FMath::Min(Low, Z);
					High = FMath::Max(High, Z);
				}
			}
		return High > Low ? float((High - Low) / WorldScale) : 0.f;
	}
}

/**
 * The first fill of the far scenery around Holtburg and Shoushi, at 60 frames a second and with the client's budget, from the moment
 * the far terrain shows until the buildings of a ring are drawn; then its triangles and GPU time, with and without it, three times
 * each in mixed order. The models of the client's own rings are asked for first, as at login. There is no server, so the time from
 * login until the far terrain shows is not in it.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarBuildingsCostTest, "ACE.Performance.PersonalFarBuildings.Cost", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FPersonalFarBuildingsCostTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarBuildingsMeasure;
	if (!TestTrue(TEXT("A renderer with GPU timestamps"), FApp::CanEverRender() && GSupportsTimestampRenderQueries)) return false;
	const FString Directory = ACETestDatDirectory();
	const PersonalFarTerrainBake::FBakePtr Bake = PersonalFarTerrainBake::LoadOrBuildAsync(Directory).Get();
	const PersonalFarSceneryPlacement::FSourcePtr Source = PersonalFarSceneryPlacement::Open(Directory);
	const FPersonalFarBuildings::FPtr Index = MakeIndex(Directory);
	if (!TestTrue(TEXT("The world data loads"), Bake.IsValid() && Source.IsValid() && Index.IsValid())) return false;
	IConsoleVariable* Radius = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarScenery.Radius"));
	IConsoleVariable* FogRule = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarScenery.FogRule"));
	ON_SCOPE_EXIT { Radius->Set(0); FogRule->Set(-1); };
	Radius->Set(6);
	FogRule->Set(0);

	const TPair<const TCHAR*, FIntPoint> Places[] = {{TEXT("Holtburg"), FIntPoint(0xA9, 0xB4)}, {TEXT("Shoushi"), FIntPoint(0xDA, 0x55)}};
	for (const auto& Place : Places)
	{
		const FIntPoint Center = Place.Value;
		FGameWorld F;
		auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
		auto* Far = F.World->GetSubsystem<UPersonalFarScenerySubsystem>();
		if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Far && Dat->LoadDatDirectory(Directory))) return false;
		FPersonalTestDatFingerprint OwnTiles(*Dat);
		ON_SCOPE_EXIT { int32 Left = 0; Far->ClearAll(); OwnTiles.Clean(Left); };
		Dat->GetRuntimeMaterialParents();
#if WITH_EDITOR
		if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
		// The client's own rings fill the same queue of models.
		{
			TArray<PersonalFarSceneryPlacement::FItem> Items;
			for (int32 DX = -2; DX <= 2; ++DX)
				for (int32 DY = -2; DY <= 2; ++DY)
				{
					PersonalFarSceneryPlacement::Place(*Bake, *Source, (uint32(Center.X + DX) << 24) | (uint32(Center.Y + DY) << 16), Items);
					for (const auto& Item : Items) Dat->RequestSetupMesh(Item.SetupId, WorldScale, Item.PlacementId);
				}
		}
		// When each building was first there, by its place.
		TMap<FIntVector, double> FirstSeen;
		TMap<FIntVector, int32> Drawn;
		int64 BuildingTriangles = 0;
		auto Look = [&](double Now)
		{
			Drawn.Reset();
			BuildingTriangles = 0;
			for (const auto& Pair : Far->BuildingBlocks)
			{
				for (const auto& Building : Pair.Value.Buildings)
				{
					const UStaticMeshComponent* Component = Building.Component.Get();
					if (!Component) continue;
					const FVector At = Component->GetComponentLocation();
					const FIntVector Key(FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y), FMath::RoundToInt32(At.Z));
					FirstSeen.FindOrAdd(Key, Now);
					Drawn.Add(Key, PersonalFarScenery::Ring(BlockOf(At), Center));
					BuildingTriangles += Component->GetStaticMesh()->GetNumTriangles(0);
				}
			}
		};
		Far->UseBuildingIndex(Index);
		const double Start = FPlatformTime::Seconds();
		double NextUpdate = Start, Longest = 0., Work = 0.;
		int32 LongFrames = 0;
		Far->bComplete = false;
		while (!Far->bComplete && FPlatformTime::Seconds() - Start < 60.)
		{
			const double Frame = FPlatformTime::Seconds();
			++GFrameCounter;
			const bool bUpdate = Frame >= NextUpdate;
			if (bUpdate)
			{
				NextUpdate += UPersonalFarScenerySubsystem::UpdateSeconds;
				Far->Stream(*Dat, Bake, Center, WorldScale, 1.e9f, [](FIntPoint) { return false; });
			}
			else Far->BuildUnits(*Dat, WorldScale, Frame, .001);
			const double Used = FPlatformTime::Seconds() - Frame;
			Work += Used;
			Longest = FMath::Max(Longest, Used);
			LongFrames += Used > .005 ? 1 : 0;
			if (bUpdate) Look(FPlatformTime::Seconds() - Start);
			FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
			F.World->SendAllEndOfFrameUpdates();
			const double Left = 1. / 60. - (FPlatformTime::Seconds() - Frame);
			if (Left > 0.) FPlatformProcess::Sleep(float(Left));
		}
		const double Filled = FPlatformTime::Seconds() - Start;
		Look(Filled);
		TestTrue(TEXT("The fill finishes"), Far->bComplete);
		for (const int32 Ring : {2, 3, 6, 12, 24, 43, 96})
		{
			double Last = 0.;
			int32 Count = 0;
			for (const auto& Pair : Drawn)
			{
				if (Pair.Value > Ring) continue;
				++Count;
				Last = FMath::Max(Last, FirstSeen.FindChecked(Pair.Key));
			}
			Write(Place.Key, FString::Printf(TEXT("buildings to ring %d"), Ring), Count);
			Write(Place.Key, FString::Printf(TEXT("seconds to ring %d"), Ring), Last);
		}
		const auto Stats = Far->GetStats();
		Write(Place.Key, TEXT("seconds to fill"), Filled);
		Write(Place.Key, TEXT("longest frame ms"), Longest * 1000.);
		Write(Place.Key, TEXT("frames over 5 ms"), LongFrames);
		Write(Place.Key, TEXT("game thread ms"), Work * 1000.);
		Write(Place.Key, TEXT("components"), Stats.Components);
		Write(Place.Key, TEXT("instances"), Stats.Instances);
		Write(Place.Key, TEXT("triangles"), double(Stats.Triangles));
		Write(Place.Key, TEXT("building triangles"), double(BuildingTriangles));

		// The land, so that hills hide what they hide in game, and a sun.
		auto* Holder = F.World->SpawnActor<AActor>();
		auto* Land = NewObject<UProceduralMeshComponent>(Holder);
		Holder->SetRootComponent(Land);
		Land->bNeverDistanceCull = true;
		Land->RegisterComponent();
		FPersonalFarTerrainMesh Made;
		PersonalFarTerrainMesh::Build(*Bake, Center, PersonalFarTerrain::Radius(), {}, 0, WorldScale, Made, nullptr, PersonalFarTerrain::DetailRing());
		Holder->SetActorLocation(PersonalFarTerrainMesh::Origin(Center, WorldScale));
		Land->CreateMeshSection_LinearColor(0, Made.Vertices, Made.Triangles, Made.Normals, Made.UVs, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
		Land->SetMaterial(0, Dat->EnsureAceLandMaterialBase());
		auto* Sun = NewObject<UDirectionalLightComponent>(Holder);
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetCastShadows(false);
		Sun->RegisterComponent();
		Sun->SetWorldRotation(FRotator(-50., 40., 0.));
		const FVector Eye = FACEPosition::AceVectorToUnreal(FVector(Center.X * 192. + 96., Center.Y * 192. + 96., Bake->HeightAt(Center.X * 8 + 4, Center.Y * 8 + 4) + 15.), WorldScale);
		// The land here is not the far terrain's own shell: its reach is said by hand.
		PersonalFarScenery::SetFades(*F.World, *Dat, PersonalFarScenery::FadeRadius(6, 19200.f), PersonalFarTerrainMesh::NativeReachCm(Made.NativeCells, Eye, WorldScale), true, Eye);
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
		Capture->RegisterComponent();
		constexpr int32 Frames = 24, Warm = 6, Views = 4;
		struct FTiming { FRenderQueryRHIRef Start, End; };
		TArray<FTiming> Queries;
		for (int32 I = 0; I < Frames; ++I) Queries.Add({RHICreateRenderQuery(RQT_AbsoluteTime), RHICreateRenderQuery(RQT_AbsoluteTime)});
		TArray<double> Gpu[2];
		// The first run is not counted: shaders are compiled and read in it.
		for (const int32 Run : {2, 0, 1, 1, 0, 0, 1})
		{
			const bool bShow = Run != 0;
			for (const auto& Pair : Far->Units) if (AActor* Actor = Pair.Value.Actor.Get()) Actor->SetActorHiddenInGame(!bShow);
			for (const auto& Pair : Far->BuildingBlocks) if (AActor* Actor = Pair.Value.Actor.Get()) Actor->SetActorHiddenInGame(!bShow);
			double Sum = 0.;
			for (int32 View = 0; View < Views; ++View)
			{
				Capture->SetWorldLocationAndRotation(Eye, FRotator(-3., 45. + 90. * View, 0.));
				for (int32 I = -Warm; I < Frames; ++I)
				{
					++GFrameCounter;
					F.World->SendAllEndOfFrameUpdates();
#if WITH_EDITOR
					if (Run == 2 && I == -Warm && GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
					if (I == 0) FlushRenderingCommands();
					if (I >= 0) { ENQUEUE_RENDER_COMMAND(PersonalFarBuildingsStart)([Q = Queries[I].Start](FRHICommandListImmediate& List) { List.EndRenderQuery(Q); }); }
					Capture->CaptureScene();
					if (I >= 0) { ENQUEUE_RENDER_COMMAND(PersonalFarBuildingsEnd)([Q = Queries[I].End](FRHICommandListImmediate& List) { List.EndRenderQuery(Q); }); }
				}
				TArray<double> Times;
				ENQUEUE_RENDER_COMMAND(PersonalFarBuildingsRead)([&Queries, &Times](FRHICommandListImmediate& List)
				{
					List.ImmediateFlush(EImmediateFlushType::FlushRHIThread);
					for (const FTiming& Q : Queries)
					{
						uint64 A = 0, B = 0;
						if (RHIGetRenderQueryResult(Q.Start, A, true) && RHIGetRenderQueryResult(Q.End, B, true) && B > A) Times.Add(double(B - A) / 1000.);
					}
				});
				FlushRenderingCommands();
				TestTrue(TEXT("The view was timed"), Times.Num() >= Frames * 3 / 4);
				Sum += Middle(Times) / Views;
			}
			if (Run == 2) continue;
			Gpu[Run].Add(Sum);
			Write(Place.Key, bShow ? TEXT("gpu ms with far objects") : TEXT("gpu ms without far objects"), Sum);
		}
		Write(Place.Key, TEXT("gpu ms of far objects"), Middle(Gpu[1]) - Middle(Gpu[0]));
	}
	return !HasAnyErrors();
}

/** The building models of a place made while the loading screen is up, at 60 frames a second and with the client's slices; then its first fill. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarBuildingsArrivalTest, "ACE.Performance.PersonalFarBuildings.Arrival", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FPersonalFarBuildingsArrivalTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarBuildingsMeasure;
	const FString Directory = ACETestDatDirectory();
	const PersonalFarTerrainBake::FBakePtr Bake = PersonalFarTerrainBake::LoadOrBuildAsync(Directory).Get();
	const FPersonalFarBuildings::FPtr Index = MakeIndex(Directory);
	if (!TestTrue(TEXT("The world data loads"), Bake.IsValid() && Index.IsValid())) return false;
	IConsoleVariable* Radius = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarScenery.Radius"));
	ON_SCOPE_EXIT { Radius->Set(0); };
	Radius->Set(6);
	const TPair<const TCHAR*, FIntPoint> Places[] = {{TEXT("Holtburg"), FIntPoint(0xA9, 0xB4)}, {TEXT("Shoushi"), FIntPoint(0xDA, 0x55)}};
	for (const auto& Place : Places)
	{
		FGameWorld F;
		auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
		auto* Far = F.World->GetSubsystem<UPersonalFarScenerySubsystem>();
		if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Far && Dat->LoadDatDirectory(Directory))) return false;
		FPersonalTestDatFingerprint OwnTiles(*Dat);
		ON_SCOPE_EXIT { int32 Left = 0; Far->ClearAll(); OwnTiles.Clean(Left); };
		Dat->GetRuntimeMaterialParents();
		Far->UseBuildingIndex(Index);
		const double Start = FPlatformTime::Seconds();
		double Work = 0., Longest = 0.;
		int32 Slices = 0;
		auto Frame = [&](TFunctionRef<bool(double)> Slice)
		{
			const double At = FPlatformTime::Seconds();
			++GFrameCounter;
			const bool bMore = Slice(At);
			const double Used = FPlatformTime::Seconds() - At;
			Work += Used;
			Longest = FMath::Max(Longest, Used);
			++Slices;
			FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
			const double Left = 1. / 60. - (FPlatformTime::Seconds() - At);
			if (Left > 0.) FPlatformProcess::Sleep(float(Left));
			return bMore;
		};
		Far->PrepareArrival(*Dat, Place.Value, WorldScale);
		Write(Place.Key, TEXT("arrival models"), Far->Arrival.Num());
		while (Frame([&](double At) { return Far->MakeArrival(*Dat, At, .004); }) && FPlatformTime::Seconds() - Start < 30.) {}
		TestEqual(TEXT("Every model of the place is made"), Far->Arrival.Num(), 0);
		Write(Place.Key, TEXT("arrival seconds"), FPlatformTime::Seconds() - Start);
		Write(Place.Key, TEXT("arrival game thread ms"), Work * 1000.);
		Write(Place.Key, TEXT("arrival longest slice ms"), Longest * 1000.);
		const double Shown = FPlatformTime::Seconds();
		Work = Longest = 0.;
		Slices = 0;
		// Then the whole fill, as when the world is shown.
		double Next = Shown, Buildings = 0.;
		Far->bComplete = false;
		while (!Far->bComplete && FPlatformTime::Seconds() - Shown < 30.)
		{
			Frame([&](double At)
			{
				if (At >= Next)
				{
					Next += UPersonalFarScenerySubsystem::UpdateSeconds;
					Far->Stream(*Dat, Bake, Place.Value, WorldScale, 1.e9f, [](FIntPoint) { return false; });
				}
				else Far->BuildUnits(*Dat, WorldScale, At, .001);
				return true;
			});
			if (Buildings == 0. && Far->BuildingOrder.Num() == 0) Buildings = FPlatformTime::Seconds() - Shown;
		}
		TestTrue(TEXT("The fill finishes"), Far->bComplete);
		Write(Place.Key, TEXT("prepared: seconds until every building is there"), Buildings);
		Write(Place.Key, TEXT("prepared: seconds to fill"), FPlatformTime::Seconds() - Shown);
		Write(Place.Key, TEXT("prepared: buildings"), Far->GetStats().Buildings);
		Write(Place.Key, TEXT("prepared: longest slice ms"), Longest * 1000.);
	}
	return !HasAnyErrors();
}

/** How the first use of a building model splits: its materials and textures, its collision, its mesh. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarBuildingsFirstUseTest, "ACE.Performance.PersonalFarBuildings.FirstUse", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FPersonalFarBuildingsFirstUseTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarBuildingsMeasure;
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	PersonalWorldIndex::FIndex Index;
	if (!TestTrue(TEXT("The index is made"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")) && PersonalWorldIndex::Build(Cell, Portal, Index))) return false;
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(Directory))) return false;
	FPersonalTestDatFingerprint OwnTiles(*Dat);
	ON_SCOPE_EXIT { int32 Left = 0; OwnTiles.Clean(Left); };
	Dat->GetRuntimeMaterialParents();
	// The buildings within 6 landblocks of Holtburg, nearest first: what a login there makes.
	TArray<uint32> Models;
	for (int32 Ring = 0; Ring <= 6; ++Ring)
		for (const auto& Building : Index.Buildings)
			if (PersonalFarScenery::Ring(FIntPoint(Building.Landblock >> 8, Building.Landblock & 255), FIntPoint(0xA9, 0xB4)) == Ring) Models.AddUnique(Index.Models[Building.Model].Id);
	if (!TestTrue(TEXT("The models are built"), WaitForSetups(*Dat, Models))) return false;
	double Sum[4] = {};
	int32 Count = 0;
	for (const uint32 Id : Models)
	{
		const FACEBuiltSetupMesh* Built = Dat->FindSetupMesh(Id, WorldScale, 0);
		if (!Built) continue;
		double At = FPlatformTime::Seconds();
		TSet<uint32> Surfaces;
		TArray<UMaterialInterface*> Materials;
		for (const auto& Part : Built->Parts)
			for (const auto& Section : Part.Sections)
				if (!Section.bCollisionOnly && !Section.bFullyTransparent && !Section.IsEmpty())
				{
					Surfaces.Add(Section.SurfaceId);
					Materials.AddUnique(Dat->GetOrCreateBuildingShellMaterial(Section.SurfaceId, Section.bWrapTexture));
				}
		const double Material = FPlatformTime::Seconds() - At;
		At = FPlatformTime::Seconds();
		for (UMaterialInterface* One : Materials) Dat->GetFarSceneryMaterial(One);
		const double FarMaterial = FPlatformTime::Seconds() - At;
		At = FPlatformTime::Seconds();
		Dat->GetOrCreateSetupStaticMesh(Id, WorldScale, true, 0, false, false, false, true);
		const double Collision = FPlatformTime::Seconds() - At;
		At = FPlatformTime::Seconds();
		const UStaticMesh* Mesh = Dat->GetOrCreateSetupStaticMesh(Id, WorldScale, true, 0, false, true, false);
		const double Draw = FPlatformTime::Seconds() - At;
		const FString Name = FString::Printf(TEXT("0x%08X %d surfaces %d triangles"), Id, Surfaces.Num(), Mesh ? Mesh->GetNumTriangles(0) : 0);
		Write(Name, TEXT("materials ms"), Material * 1000.);
		Write(Name, TEXT("far materials ms"), FarMaterial * 1000.);
		Write(Name, TEXT("collision ms"), Collision * 1000.);
		Write(Name, TEXT("mesh ms"), Draw * 1000.);
		Sum[0] += Material; Sum[1] += FarMaterial; Sum[2] += Collision; Sum[3] += Draw;
		++Count;
	}
	if (!TestTrue(TEXT("Models were measured"), Count > 5)) return false;
	const TCHAR* Names[] = {TEXT("materials ms"), TEXT("far materials ms"), TEXT("collision ms"), TEXT("mesh ms")};
	for (int32 I = 0; I < 4; ++I) Write(FString::Printf(TEXT("mean of %d models"), Count), Names[I], Sum[I] * 1000. / Count);
	return !HasAnyErrors();
}

/** Buildings and models around three places, the tallest models, and the height drawn against the height of the index's bounds. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarBuildingsCountsTest, "ACE.Performance.PersonalFarBuildings.Counts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FPersonalFarBuildingsCountsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarBuildingsMeasure;
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	PersonalWorldIndex::FIndex Index;
	if (!TestTrue(TEXT("The index is made"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")) && PersonalWorldIndex::Build(Cell, Portal, Index))) return false;
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(Directory))) return false;
	FPersonalTestDatFingerprint OwnTiles(*Dat);
	ON_SCOPE_EXIT { int32 Left = 0; OwnTiles.Clean(Left); };
	TArray<uint32> Ids;
	for (const auto& Model : Index.Models) Ids.Add(Model.Id);
	if (!TestTrue(TEXT("Every model is built"), WaitForSetups(*Dat, Ids))) return false;
	TArray<float> Heights;
	int32 Differ = 0, NotBuilt = 0;
	for (const auto& Model : Index.Models)
	{
		const FACEBuiltSetupMesh* Built = Dat->FindSetupMesh(Model.Id, WorldScale, 0);
		const float Bounds = Model.High.Z - Model.Low.Z, Height = Built ? DrawnHeight(*Built) : 0.f;
		NotBuilt += Built ? 0 : 1;
		Heights.Add(Height);
		if (FMath::Abs(Bounds - Height) > .03f * FMath::Max(Bounds, .01f))
		{
			++Differ;
			Write(FString::Printf(TEXT("0x%08X"), Model.Id), TEXT("bounds height m"), Bounds);
			Write(FString::Printf(TEXT("0x%08X"), Model.Id), TEXT("drawn height m"), Height);
		}
	}
	Write(TEXT("world"), TEXT("models"), Index.Models.Num());
	Write(TEXT("world"), TEXT("models not built"), NotBuilt);
	Write(TEXT("world"), TEXT("models whose bounds are over 3 percent off the drawn height"), Differ);
	for (const float Limit : {11.f, 20.f, 46.f})
	{
		int32 Over = 0, Buildings = 0;
		for (const float Height : Heights) Over += Height > Limit ? 1 : 0;
		for (const auto& Building : Index.Buildings) Buildings += Heights[Building.Model] > Limit ? 1 : 0;
		Write(TEXT("world"), FString::Printf(TEXT("models over %.0f m"), Limit), Over);
		Write(TEXT("world"), FString::Printf(TEXT("buildings over %.0f m"), Limit), Buildings);
	}
	TArray<int32> Order;
	for (int32 I = 0; I < Heights.Num(); ++I) Order.Add(I);
	Order.Sort([&](int32 A, int32 B) { return Heights[A] > Heights[B]; });
	for (int32 I = 0; I < 10; ++I)
	{
		FString Where;
		int32 Uses = 0;
		for (const auto& Building : Index.Buildings) if (Building.Model == Order[I] && Uses++ < 3) Where += FString::Printf(TEXT(" %04X"), Building.Landblock);
		Write(FString::Printf(TEXT("tallest 0x%08X x%d at%s"), Index.Models[Order[I]].Id, Uses, *Where), TEXT("height m"), Heights[Order[I]]);
	}
	// Where many buildings of few models stand: the housing areas.
	struct FCount { uint16 Block; int32 Buildings; int32 Models; };
	TMap<uint16, TArray<uint16>> ByBlock;
	for (const auto& Building : Index.Buildings) ByBlock.FindOrAdd(Building.Landblock).Add(Building.Model);
	TArray<FCount> Dense;
	for (const auto& Pair : ByBlock) Dense.Add({Pair.Key, Pair.Value.Num(), TSet<uint16>(Pair.Value).Num()});
	Dense.Sort([](const FCount& A, const FCount& B) { return A.Buildings - A.Models > B.Buildings - B.Models; });
	for (int32 I = 0; I < 12; ++I) Write(FString::Printf(TEXT("dense %04X with %d models"), Dense[I].Block, Dense[I].Models), TEXT("buildings"), Dense[I].Buildings);
	// The housing settlement of the far lights' places to look.
	const FIntPoint Housing(0xA0, 0x6E);
	const TPair<const TCHAR*, FIntPoint> Places[] = {{TEXT("Holtburg"), FIntPoint(0xA9, 0xB4)}, {TEXT("Shoushi"), FIntPoint(0xDA, 0x55)}, {TEXT("Housing"), Housing}};
	for (const auto& Place : Places)
		for (const int32 Reach : {24, 43, 96})
		{
			int32 Buildings = 0, Drawn = 0;
			TSet<uint16> Models, DrawnModels;
			for (const auto& Building : Index.Buildings)
			{
				const int32 Ring = PersonalFarScenery::Ring(FIntPoint(Building.Landblock >> 8, Building.Landblock & 255), Place.Value);
				if (Ring > Reach) continue;
				++Buildings;
				Models.Add(Building.Model);
				if (!PersonalFarScenery::InReach(Heights[Building.Model] * 400.f, Ring, 192.f)) continue;
				++Drawn;
				DrawnModels.Add(Building.Model);
			}
			const FString Name = FString::Printf(TEXT("%s %02X%02X within %d"), Place.Key, Place.Value.X, Place.Value.Y, Reach);
			Write(Name, TEXT("buildings"), Buildings);
			Write(Name, TEXT("models"), Models.Num());
			Write(Name, TEXT("buildings tall enough"), Drawn);
			Write(Name, TEXT("models tall enough"), DrawnModels.Num());
		}
	// Past the far terrain's fine rings its ground is smoothed: how far it is from the ground a drawn building stands on.
	const PersonalFarTerrainBake::FBakePtr Bake = PersonalFarTerrainBake::LoadOrBuildAsync(Directory).Get();
	if (!TestTrue(TEXT("The far terrain's data loads"), Bake.IsValid())) return false;
	auto Ground = [&](int32 Level, float X, float Y)
	{
		const float Step = float(1 << Level), U = X / 24.f / Step, V = Y / 24.f / Step;
		const int32 X0 = FMath::FloorToInt32(U), Y0 = FMath::FloorToInt32(V);
		auto At = [&](int32 I, int32 J) { return Level == 0 ? Bake->HeightAt(I, J) : Bake->HeightAt(Level, I * (1 << Level), J * (1 << Level)); };
		return FMath::BiLerp(At(X0, Y0), At(X0 + 1, Y0), At(X0, Y0 + 1), At(X0 + 1, Y0 + 1), U - X0, V - Y0);
	};
	for (const auto& Place : Places)
		for (const TPair<int32, int32>& Rings : {TPair<int32, int32>(9, 16), TPair<int32, int32>(17, 32), TPair<int32, int32>(33, 43)})
		{
			TArray<double> Up, Down, OfHeight;
			int32 Buried = 0, Count = 0;
			for (const auto& Building : Index.Buildings)
			{
				const FIntPoint Block(Building.Landblock >> 8, Building.Landblock & 255);
				const int32 Ring = PersonalFarScenery::Ring(Block, Place.Value);
				if (Ring < Rings.Key || Ring > Rings.Value || !PersonalFarScenery::InReach(Heights[Building.Model] * 400.f, Ring, 192.f)) continue;
				const float X = Block.X * 192.f + Building.Place.X, Y = Block.Y * 192.f + Building.Place.Y;
				const int32 Level = Rings.Key == 9 ? 1 : Rings.Key == 17 ? 2 : 3;
				const float Off = Ground(Level, X, Y) - Ground(0, X, Y);
				Up.Add(FMath::Max(Off, 0.f));
				Down.Add(FMath::Max(-Off, 0.f));
				Buried += Off > .5f * Heights[Building.Model] ? 1 : 0;
				++Count;
			}
			auto Share = [](TArray<double>& Values, double Part) { Values.Sort(); return Values.IsEmpty() ? 0. : Values[FMath::Min(int32(Values.Num() * Part), Values.Num() - 1)]; };
			const FString Name = FString::Printf(TEXT("%s ground rings %d to %d"), Place.Key, Rings.Key, Rings.Value);
			Write(Name, TEXT("buildings"), Count);
			Write(Name, TEXT("ground too high m (9 of 10 under)"), Share(Up, .9));
			Write(Name, TEXT("ground too low m (9 of 10 under)"), Share(Down, .9));
			Write(Name, TEXT("ground too low m (most)"), Share(Down, 1.));
			Write(Name, TEXT("more than half buried"), Buried);
		}
	// Places to look from: the highest corner of the land in a band of rings that sees Top meters over the target's ground.
	struct FView { const TCHAR* Name; FIntPoint Target; int32 From, To; float Top; };
	for (const FView& View : {FView{TEXT("look at Holtburg"), FIntPoint(0xA9, 0xB4), 8, 12, 8.f}, FView{TEXT("look at Shoushi"), FIntPoint(0xDA, 0x55), 8, 12, 8.f},
		FView{TEXT("look at A06E"), Housing, 8, 12, 8.f}, FView{TEXT("look at F732"), FIntPoint(0xF7, 0x32), 14, 30, 80.f}, FView{TEXT("look at B54A"), FIntPoint(0xB5, 0x4A), 14, 30, 80.f}})
	{
		const float TX = View.Target.X * 192.f + 96.f, TY = View.Target.Y * 192.f + 96.f, TZ = Ground(0, TX, TY) + View.Top;
		float Best = -MAX_flt;
		FString Where;
		for (int32 BX = FMath::Max(View.Target.X - View.To, 1); BX <= FMath::Min(View.Target.X + View.To, 253); ++BX)
			for (int32 BY = FMath::Max(View.Target.Y - View.To, 1); BY <= FMath::Min(View.Target.Y + View.To, 253); ++BY)
			{
				const int32 Ring = PersonalFarScenery::Ring(FIntPoint(BX, BY), View.Target);
				if (Ring < View.From) continue;
				for (int32 C = 0; C < 64; C += 9)
				{
					const float LX = (C / 8) * 24.f + 12.f, LY = (C % 8) * 24.f + 12.f, X = BX * 192.f + LX, Y = BY * 192.f + LY, Z = Ground(0, X, Y);
					if (Z <= Best || Z < 2.f) continue;
					// Flat enough to stand on.
					if (FMath::Abs(Ground(0, X + 6.f, Y) - Ground(0, X - 6.f, Y)) > 6.f || FMath::Abs(Ground(0, X, Y + 6.f) - Ground(0, X, Y - 6.f)) > 6.f) continue;
					const float Length = FVector2D(TX - X, TY - Y).Size();
					bool bClear = true;
					for (float At = 24.f; At < Length - 100.f && bClear; At += 12.f)
					{
						const float T = At / Length;
						bClear = Ground(0, FMath::Lerp(X, TX, T), FMath::Lerp(Y, TY, T)) < FMath::Lerp(Z + 2.f, TZ, T);
					}
					if (!bClear) continue;
					Best = Z;
					Where = FString::Printf(TEXT("%s ring %d teleloc 0x%02X%02X%04X %.0f %.0f %.1f"), View.Name, Ring, BX, BY, C + 1, LX, LY, Z + .5f);
				}
			}
		Write(Where, TEXT("height"), Best);
	}
	return !HasAnyErrors();
}
#endif
