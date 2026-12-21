#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "ACETypes.h"
#include "Async/Async.h"
#include "Async/TaskGraphInterfaces.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Dat/ACEDatDatabase.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Materials/MaterialInstanceDynamic.h"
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
#include "Personal/PersonalFarTerrainDetail.h"
#include "Personal/PersonalFarTerrainMesh.h"
#include "Personal/PersonalFarTerrainSubsystem.h"
#include "Personal/PersonalFog.h"
#include "Personal/PersonalWorldIndex.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "RHICommandList.h"
#include "TextureResource.h"
#include "Tests/ACETestDatDirectory.h"
#include "Tests/Personal/PersonalTestDatFingerprint.h"
#include "UObject/UObjectGlobals.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <dxgi1_4.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

/**
 * What the reach of the far terrain's full-detail ground costs (personal.FarTerrain.DetailRings), at Far Terrain Objects Radius 6. Run
 * by name, not with ACE.Personal, with nothing else on the graphics card; the lines go to Saved/Personal/FarGround.csv. The environment
 * variables ACE_FARGROUND_LABEL and ACE_FARGROUND_PLACE (a name below; empty for all) name the run and choose the place.
 */
namespace PersonalFarGroundMeasure
{
	constexpr float WorldScale = 100.f;
	constexpr int32 LoadRadius = 5;

	/** Place and a spot in its landblock, in meters. */
	struct FPlace { const TCHAR* Name; FIntPoint Block; FVector2D Spot; };
	const FPlace Places[] = {{TEXT("Holtburg"), FIntPoint(0xA9, 0xB4), FVector2D(96., 96.)}, {TEXT("Shoushi"), FIntPoint(0xDA, 0x55), FVector2D(96., 96.)},
		{TEXT("Mountains"), FIntPoint(0xD9, 0x24), FVector2D(132., 132.)}};
	bool IsAsked(const FPlace& Place)
	{
		const FString Named = FPlatformMisc::GetEnvironmentVariable(TEXT("ACE_FARGROUND_PLACE"));
		return Named.IsEmpty() || Named == Place.Name;
	}
	void Write(const FString& Place, int32 Rings, const TCHAR* What, double Value)
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Personal/FarGround.csv");
		if (!IFileManager::Get().FileExists(*Path)) FFileHelper::SaveStringToFile(TEXT("label,place,rings,what,value\n"), *Path);
		const FString Line = FString::Printf(TEXT("%s,%s,%d,%s,%.4f\n"), *FPlatformMisc::GetEnvironmentVariable(TEXT("ACE_FARGROUND_LABEL")), *Place, Rings, What, Value);
		FFileHelper::SaveStringToFile(Line, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
		UE_LOG(LogTemp, Display, TEXT("FARGROUND %s"), *Line.TrimEnd());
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

	FPersonalFarBuildings::FPtr MakeIndex(const FString& Directory)
	{
		FACEDatDatabase Cell, Portal;
		PersonalWorldIndex::FIndex Index;
		if (!Cell.Open(Directory / TEXT("client_cell_1.dat")) || !Portal.Open(Directory / TEXT("client_portal.dat")) || !PersonalWorldIndex::Build(Cell, Portal, Index)) return nullptr;
		return FPersonalFarBuildings::Make(MoveTemp(Index.Buildings), MoveTemp(Index.Models));
	}

	/** The console variables of the measurement, put back at the end. */
	struct FSettings
	{
		IConsoleVariable* Radius = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarScenery.Radius"));
		IConsoleVariable* FogRule = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarScenery.FogRule"));
		IConsoleVariable* Rings = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarTerrain.DetailRings"));
		const int32 RingsBefore = Rings->GetInt();
		FSettings()
		{
			Radius->Set(6);
			FogRule->Set(0);
		}
		~FSettings()
		{
			Radius->Set(0);
			FogRule->Set(-1);
			Rings->Set(RingsBefore);
		}
	};

	/** The video memory this process uses, in MB; 0 when it cannot be read. */
	double VideoMemoryMB()
	{
#if PLATFORM_WINDOWS
		using FCreate = HRESULT(WINAPI*)(REFIID, void**);
		static HMODULE Library = LoadLibraryW(L"dxgi.dll");
		const FCreate Create = Library ? reinterpret_cast<FCreate>(reinterpret_cast<void*>(GetProcAddress(Library, "CreateDXGIFactory1"))) : nullptr;
		IDXGIFactory1* Factory = nullptr;
		if (!Create || FAILED(Create(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&Factory)))) return 0.;
		uint64 Most = 0;
		IDXGIAdapter1* Adapter = nullptr;
		for (UINT I = 0; Factory->EnumAdapters1(I, &Adapter) != DXGI_ERROR_NOT_FOUND; ++I)
		{
			IDXGIAdapter3* Newer = nullptr;
			if (SUCCEEDED(Adapter->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&Newer))))
			{
				DXGI_QUERY_VIDEO_MEMORY_INFO Info = {};
				if (SUCCEEDED(Newer->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &Info))) Most = FMath::Max<uint64>(Most, Info.CurrentUsage);
				Newer->Release();
			}
			Adapter->Release();
		}
		Factory->Release();
		return double(Most) / (1024. * 1024.);
#else
		return 0.;
#endif
	}

	void Pump() { FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread); }
	void FinishShaders()
	{
#if WITH_EDITOR
		if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
	}
	double Middle(TArray<double> Values) { Values.Sort(); return Values.IsEmpty() ? 0. : Values[Values.Num() / 2]; }
	double Ms(double From) { return (FPlatformTime::Seconds() - From) * 1000.; }

	/** The landblocks the client draws itself. */
	TSet<FIntPoint> HolesOf(FIntPoint Center)
	{
		TSet<FIntPoint> Holes;
		for (int32 X = -LoadRadius; X <= LoadRadius; ++X)
			for (int32 Y = -LoadRadius; Y <= LoadRadius; ++Y) Holes.Add(Center + FIntPoint(X, Y));
		return Holes;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarGroundMeasureTest, "ACE.Performance.PersonalFarGround.Reach", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FPersonalFarGroundMeasureTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarGroundMeasure;
	if (!TestTrue(TEXT("A renderer with GPU timestamps"), FApp::CanEverRender() && GSupportsTimestampRenderQueries)) return false;
	const FString Directory = ACETestDatDirectory();
	const PersonalFarTerrainBake::FBakePtr Bake = PersonalFarTerrainBake::LoadOrBuildAsync(Directory).Get();
	const FPersonalFarBuildings::FPtr Index = MakeIndex(Directory);
	if (!TestTrue(TEXT("The world data loads"), Bake.IsValid() && Index.IsValid())) return false;
	FSettings With;
	for (const FPlace& Place : Places)
	{
		if (!IsAsked(Place)) continue;
		FGameWorld F;
		auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
		auto* Far = F.World->GetSubsystem<UPersonalFarScenerySubsystem>();
		auto* Ground = F.World->GetSubsystem<UPersonalFarTerrainSubsystem>();
		if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Far && Ground && Dat->LoadDatDirectory(Directory))) return false;
		FPersonalTestDatFingerprint OwnTiles(*Dat);
		ON_SCOPE_EXIT { int32 Left = 0; Far->ClearAll(); OwnTiles.Clean(Left); };
		Dat->GetRuntimeMaterialParents();
		FinishShaders();
		const int32 Radius = PersonalFarTerrain::Radius();
		Write(Place.Name, 0, TEXT("far terrain radius"), Radius);

		// 1. The loading screen, from nothing, for the largest reach: how many models are made in how long, the nearest first.
		With.Rings->Set(24);
		Far->UseBuildingIndex(Index);
		{
			const double Start = FPlatformTime::Seconds();
			Far->PrepareArrival(*Dat, Place.Block, WorldScale);
			const int32 All = Far->Arrival.Num();
			int32 At24 = -1, At34 = -1;
			bool bMore = true;
			while (bMore && FPlatformTime::Seconds() - Start < 60.)
			{
				const double Frame = FPlatformTime::Seconds();
				if (At24 < 0 && Frame - Start >= 2.4) At24 = All - Far->Arrival.Num();
				if (At34 < 0 && Frame - Start >= 3.4) At34 = All - Far->Arrival.Num();
				++GFrameCounter;
				bMore = Far->MakeArrival(*Dat, Frame, .004);
				Pump();
				if (const double Left = 1. / 60. - (FPlatformTime::Seconds() - Frame); Left > 0.) FPlatformProcess::Sleep(float(Left));
			}
			Write(Place.Name, 24, TEXT("models to make"), All);
			Write(Place.Name, 24, TEXT("models made in 2.4 s"), At24 < 0 ? All : At24);
			Write(Place.Name, 24, TEXT("models made in 3.4 s"), At34 < 0 ? All : At34);
			Write(Place.Name, 24, TEXT("seconds for all models"), FPlatformTime::Seconds() - Start);
			for (const int32 Rings : {0, 8, 12, 16})
			{
				With.Rings->Set(Rings);
				Far->ArrivalCenter = FIntPoint(MIN_int32, MIN_int32);
				Far->PrepareArrival(*Dat, Place.Block, WorldScale);
				Write(Place.Name, Rings, TEXT("models to make"), Far->Arrival.Num());
			}
			Far->Arrival.Reset();
			F.World->GetTimerManager().ClearTimer(Far->ArrivalTimer);
		}

		// The far terrain's own component, materials and detail texture. No client is in this world: its timer does not run.
		Ground->Bake = Bake;
		if (!TestTrue(TEXT("The far terrain's mesh and materials"), Ground->EnsureMesh(*Dat))) return false;
		Ground->UpdateDetail(Place.Block, Directory);
		for (const double Start = FPlatformTime::Seconds(); !Ground->DetailCenter.IsSet() && FPlatformTime::Seconds() - Start < 60.; FPlatformProcess::Sleep(.002f)) Pump();
		TestTrue(TEXT("The detail texture is there"), Ground->DetailCenter.IsSet());

		// The land the client draws itself, a sun and a camera.
		auto* Holder = F.World->SpawnActor<AActor>();
		auto* Land = NewObject<UProceduralMeshComponent>(Holder);
		Holder->SetRootComponent(Land);
		Land->bNeverDistanceCull = true;
		Land->SetCastShadow(false);
		Land->RegisterComponent();
		auto LoadLand = [&](FIntPoint Center, int32 Rings)
		{
			FPersonalFarTerrainMesh Near;
			PersonalFarTerrainMesh::Build(*Bake, Center, Rings, {}, 0, WorldScale, Near);
			Holder->SetActorLocation(PersonalFarTerrainMesh::Origin(Center, WorldScale));
			Land->CreateMeshSection_LinearColor(0, Near.Vertices, Near.Triangles, Near.Normals, Near.UVs, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
			Land->SetMaterial(0, Ground->ShellMaterial);
		};
		LoadLand(Place.Block, LoadRadius);
		auto* Sun = NewObject<UDirectionalLightComponent>(Holder);
		Sun->SetMobility(EComponentMobility::Movable);
		Sun->SetCastShadows(false);
		Sun->RegisterComponent();
		Sun->SetWorldRotation(FRotator(-50., 40., 0.));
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
		auto EyeAt = [&](const FVector2D& Meters)
		{
			const int32 X = FMath::FloorToInt32(Meters.X / 24.), Y = FMath::FloorToInt32(Meters.Y / 24.);
			const float High = FMath::Max(FMath::Max(Bake->HeightAt(X, Y), Bake->HeightAt(X + 1, Y)), FMath::Max(Bake->HeightAt(X, Y + 1), Bake->HeightAt(X + 1, Y + 1)));
			return FACEPosition::AceVectorToUnreal(FVector(Meters, High + 10.), WorldScale);
		};
		const FVector2D Spot = FVector2D(Place.Block.X * 192., Place.Block.Y * 192.) + Place.Spot;

		// As UPersonalFarTerrainSubsystem::Update and its timer: every tenth of a second, and once a frame while ground is made.
		auto Follow = [&](FIntPoint Center)
		{
			Ground->Follow(Center, Radius, PersonalFarTerrain::DetailRing(), LoadRadius + 2, HolesOf(Center), WorldScale, PersonalFog::TextureRings(PersonalFog::NoLimit));
		};
		auto Settle = [&](FIntPoint Center)
		{
			const double Start = FPlatformTime::Seconds();
			Far->bComplete = false;
			while (!Far->bComplete && FPlatformTime::Seconds() - Start < 60.)
			{
				++GFrameCounter;
				Far->Stream(*Dat, Bake, Center, WorldScale, 1.e9f, [](FIntPoint) { return false; });
				for (int32 I = 0; I < 40 && !Far->bComplete; ++I)
				{
					++GFrameCounter;
					Far->BuildUnits(*Dat, WorldScale, FPlatformTime::Seconds(), .02);
				}
				Pump();
				FPlatformProcess::Sleep(.001f);
			}
			TestTrue(TEXT("The fill finishes"), Far->bComplete);
		};
		auto Use = [&](int32 Rings, FIntPoint Center)
		{
			With.Rings->Set(Rings);
			Follow(Center);
			for (const double Start = FPlatformTime::Seconds(); Ground->IsMaking() && FPlatformTime::Seconds() - Start < 60.; FPlatformProcess::Sleep(.0005f)) Ground->Step();
			TestTrue(TEXT("The ground is complete"), !Ground->IsMaking() && Ground->Built.Center == Center);
			Ground->SetShown(true);
			Settle(Center);
			F.World->SendAllEndOfFrameUpdates();
			FlushRenderingCommands();
		};
		auto Shoot = [&]()
		{
			++GFrameCounter;
			F.World->SendAllEndOfFrameUpdates();
			Capture->CaptureScene();
		};
		// Every view once at the largest reach: shaders, pipelines and textures.
		Use(24, Place.Block);
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (int32 View = 0; View < 4; ++View)
			{
				Capture->SetWorldLocationAndRotation(EyeAt(Spot), FRotator(-3., 45. + 90. * View, 0.));
				Shoot();
				FinishShaders();
				FlushRenderingCommands();
			}
		}

		// 2. Its memory: the models of buildings stay in the client's cache, so from the smallest reach up, from none. Reach 0 twice,
		// so that what the renderer keeps for the next mesh is there before the first value counts.
		{
			With.Rings->Set(0);
			Far->ClearAll();
			Far->BuildingModels.Reset();
			double System = 0., Video = 0.;
			bool bFirst = true;
			for (const int32 Rings : {0, 0, 8, 12, 16, 24})
			{
				Use(Rings, Place.Block);
				CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
				// The renderer keeps what it frees for some frames.
				for (int32 I = 0; I < 30; ++I)
				{
					Shoot();
					FlushRenderingCommands();
				}
				FMemory::Trim(true);
				const double SystemNow = double(FPlatformMemory::GetStats().UsedVirtual) / (1024. * 1024.), VideoNow = VideoMemoryMB();
				if (Rings == 0)
				{
					System = SystemNow;
					Video = VideoNow;
					const bool bSkip = bFirst;
					bFirst = false;
					if (bSkip) continue;
				}
				Write(Place.Name, Rings, TEXT("system MB over rings 0"), SystemNow - System);
				Write(Place.Name, Rings, TEXT("video MB over rings 0"), VideoNow - Video);
			}
		}

		constexpr int32 Frames = 16, Warm = 6, Views = 4;
		struct FTiming { FRenderQueryRHIRef Start, End; };
		TArray<FTiming> Queries;
		for (int32 I = 0; I < Frames; ++I) Queries.Add({RHICreateRenderQuery(RQT_AbsoluteTime), RHICreateRenderQuery(RQT_AbsoluteTime)});
		auto ShowParts = [&](bool bLand, bool bObjects)
		{
			Ground->SetShown(bLand);
			for (const auto& Pair : Far->Units) if (AActor* Actor = Pair.Value.Actor.Get()) Actor->SetActorHiddenInGame(!bObjects);
			for (const auto& Pair : Far->BuildingBlocks) if (AActor* Actor = Pair.Value.Actor.Get()) Actor->SetActorHiddenInGame(!bObjects);
		};
		// The mean over the views of the middle time: all of it, without the far terrain, without the far objects. The three by turns
		// in each view, there and back, because the graphics card changes its clock while this runs.
		struct FGpu { double All = 0., NoLand = 0., NoObjects = 0.; };
		auto Gpu = [&]()
		{
			FGpu Out;
			for (int32 View = 0; View < Views; ++View)
			{
				Capture->SetWorldLocationAndRotation(EyeAt(Spot), FRotator(-3., 45. + 90. * View, 0.));
				TArray<double> Times[3];
				for (const int32 Part : {0, 1, 2, 2, 1, 0})
				{
					ShowParts(Part != 1, Part != 2);
					for (int32 I = -Warm; I < Frames; ++I)
					{
						if (I == 0) FlushRenderingCommands();
						if (I >= 0) { ENQUEUE_RENDER_COMMAND(PersonalFarGroundStart)([Q = Queries[I].Start](FRHICommandListImmediate& List) { List.EndRenderQuery(Q); }); }
						Shoot();
						if (I >= 0) { ENQUEUE_RENDER_COMMAND(PersonalFarGroundEnd)([Q = Queries[I].End](FRHICommandListImmediate& List) { List.EndRenderQuery(Q); }); }
					}
					ENQUEUE_RENDER_COMMAND(PersonalFarGroundRead)([&Queries, &Into = Times[Part]](FRHICommandListImmediate& List)
					{
						List.ImmediateFlush(EImmediateFlushType::FlushRHIThread);
						for (const FTiming& Q : Queries)
						{
							uint64 A = 0, B = 0;
							if (RHIGetRenderQueryResult(Q.Start, A, true) && RHIGetRenderQueryResult(Q.End, B, true) && B > A) Into.Add(double(B - A) / 1000.);
						}
					});
					FlushRenderingCommands();
				}
				TestTrue(TEXT("The view was timed"), FMath::Min3(Times[0].Num(), Times[1].Num(), Times[2].Num()) >= Frames);
				Out.All += Middle(Times[0]) / Views;
				Out.NoLand += Middle(Times[1]) / Views;
				Out.NoObjects += Middle(Times[2]) / Views;
			}
			ShowParts(true, true);
			return Out;
		};

		// 3. Three times each, in mixed order.
		for (const int32 Rings : {12, 24, 0, 16, 8, 8, 16, 24, 12, 0, 24, 0, 8, 16, 12})
		{
			// Nothing collects garbage here as the client does: without this the removed components of many runs pile up, and the
			// render thread stalls for up to a second.
			CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
			Use(Rings, Place.Block);
			const auto Stats = Far->GetStats();
			TSet<uint32> Models;
			int32 Buildings = 0;
			for (const auto& Pair : Far->BuildingBlocks)
				for (const auto& Building : Pair.Value.Buildings)
					if (Building.Component.IsValid())
					{
						Models.Add(Building.Key);
						++Buildings;
					}
			int64 Bytes = 0, Indices = 0;
			auto Count = [&](const UPersonalFarGroundComponent& Component)
			{
				for (const auto& Part : Component.GetParts()) Bytes += PersonalFarGround::Bytes(*Part);
				for (const auto& Run : Component.GetRuns()) Indices += Run.Indices;
			};
			Count(*Ground->ShellMesh);
			for (const auto& Pair : Ground->Pieces) Count(*Pair.Value);
			Write(Place.Name, Rings, TEXT("terrain pieces"), Ground->Pieces.Num());
			Write(Place.Name, Rings, TEXT("terrain buffers MB"), double(Bytes) / (1024. * 1024.));
			Write(Place.Name, Rings, TEXT("terrain triangles"), double(Indices / 3));
			Write(Place.Name, Rings, TEXT("buildings drawn"), Buildings);
			Write(Place.Name, Rings, TEXT("building models"), Models.Num());
			Write(Place.Name, Rings, TEXT("building triangles"), double(Stats.BuildingTriangles));
			Write(Place.Name, Rings, TEXT("far object triangles"), double(Stats.Triangles));
			const FGpu Times = Gpu();
			Write(Place.Name, Rings, TEXT("gpu ms in all"), Times.All);
			Write(Place.Name, Rings, TEXT("gpu ms far terrain"), Times.All - Times.NoLand);
			Write(Place.Name, Rings, TEXT("gpu ms far objects"), Times.All - Times.NoObjects);
			// Standing: whole frames one after the other, the far scenery's update every tenth.
			TArray<double> Standing;
			for (int32 I = 0; I < 130; ++I)
			{
				Capture->SetWorldLocationAndRotation(EyeAt(Spot), FRotator(-3., 45. + 90. * (I / 33), 0.));
				const double Start = FPlatformTime::Seconds();
				if (I % 10 == 0) Far->Stream(*Dat, Bake, Place.Block, WorldScale, 1.e9f, [](FIntPoint) { return false; });
				Shoot();
				FlushRenderingCommands();
				if (I >= 10) Standing.Add(Ms(Start));
			}
			Write(Place.Name, Rings, TEXT("frame ms standing"), Middle(Standing));

			// Runs to the east: across 10 landblocks, one every 0.4 s, and at the pace of the fastest character (18 m/s) across one border.
			LoadLand(Place.Block + FIntPoint(5, 0), LoadRadius + 5);
			struct FRun { const TCHAR* Name; double Speed, From, Length; int32 Borders; };
			for (const FRun& Run : {FRun{TEXT("run"), 480., 0., 1920., 10}, FRun{TEXT("pace"), 18., 192. - Place.Spot.X - 18., 60., 1}})
			{
				Use(Rings, Place.Block);
				// The detail texture is where the player starts.
				TArray<double> Whole, Game, OnGround;
				double GroundMs = 0.;
				// Of the worst frame: when it was, its game thread time, and the far terrain's part of that.
				double Worst = 0., WorstAt = 0., WorstGame = 0., WorstMine = 0.;
				FIntPoint Center = Place.Block;
				double NextUpdate = 0.;
				const int32 Shells = Ground->ShellsMade, Pieces = Ground->PiecesMade;
				const double Worker = Ground->WorkerSeconds;
				int32 LandFrames = 0;
				const double RunStart = FPlatformTime::Seconds();
				for (double Now = 0.; Now < Run.Length / Run.Speed + .3; Now = FPlatformTime::Seconds() - RunStart)
				{
					const double Start = FPlatformTime::Seconds();
					const FVector2D Here = Spot + FVector2D(Run.From + FMath::Min(Now * Run.Speed, Run.Length), 0.);
					Center = FIntPoint(FMath::FloorToInt32(Here.X / 192.), FMath::FloorToInt32(Here.Y / 192.));
					const bool bUpdate = Now >= NextUpdate;
					// The far terrain alone: its update, its step, and what its components leave for the end of the frame.
					if (bUpdate) Follow(Center);
					if (Ground->IsMaking()) Ground->Step();
					F.World->SendAllEndOfFrameUpdates();
					const double Mine = Ms(Start);
					GroundMs += Mine;
					OnGround.Add(Mine);
					LandFrames += Mine > .05 ? 1 : 0;
					if (bUpdate)
					{
						NextUpdate = Now + UPersonalFarScenerySubsystem::UpdateSeconds;
						Far->Stream(*Dat, Bake, Center, WorldScale, 1.e9f, [](FIntPoint) { return false; });
					}
					else Far->BuildUnits(*Dat, WorldScale, FPlatformTime::Seconds(), .001);
					Pump();
					Capture->SetWorldLocationAndRotation(EyeAt(Here), FRotator(-3., 0., 0.));
					++GFrameCounter;
					F.World->SendAllEndOfFrameUpdates();
					Capture->CaptureScene();
					Game.Add(Ms(Start));
					FlushRenderingCommands();
					Whole.Add(Ms(Start));
					if (Whole.Last() > Worst)
					{
						Worst = Whole.Last();
						WorstAt = Now;
						WorstGame = Game.Last();
						WorstMine = Mine;
					}
					if (const double Left = 1. / 120. - (FPlatformTime::Seconds() - Start); Left > 0.) FPlatformProcess::Sleep(float(Left));
				}
				TestEqual(TEXT("The ground followed to the end"), Ground->Built.Center, Place.Block + FIntPoint(Run.Borders, 0));
				for (auto* Sorted : {&Whole, &Game, &OnGround}) Sorted->Sort([](double A, double B) { return A > B; });
				auto Line = [&](const TCHAR* What, double Value) { Write(Place.Name, Rings, *FString::Printf(TEXT("%s: %s"), Run.Name, What), Value); };
				Line(TEXT("worst frame ms"), Whole[0]);
				Line(TEXT("worst frame: seconds into the run"), WorstAt);
				Line(TEXT("worst frame: its game thread ms"), WorstGame);
				Line(TEXT("worst frame: the ground's game thread ms"), WorstMine);
				Line(TEXT("tenth worst frame ms"), Whole[9]);
				Line(TEXT("middle frame ms"), Middle(Whole));
				Line(TEXT("worst game thread ms"), Game[0]);
				Line(TEXT("ground, game thread ms a crossing"), GroundMs / Run.Borders);
				Line(TEXT("ground, worst game thread ms in a frame"), OnGround[0]);
				Line(TEXT("ground, tenth worst game thread ms in a frame"), OnGround[9]);
				Line(TEXT("ground, frames with work a crossing"), double(LandFrames) / Run.Borders);
				Line(TEXT("ground, worker ms a crossing"), (Ground->WorkerSeconds - Worker) * 1000. / Run.Borders);
				Line(TEXT("ground, shells a crossing"), double(Ground->ShellsMade - Shells) / Run.Borders);
				Line(TEXT("ground, pieces a crossing"), double(Ground->PiecesMade - Pieces) / Run.Borders);
			}
			// Somewhere else at once, as after a portal: until the whole ground is there, at 120 frames a second.
			{
				const FIntPoint There(Place.Block.X - 60, Place.Block.Y);
				const double JumpStart = FPlatformTime::Seconds();
				double Worst = 0.;
				Follow(There);
				while (Ground->Built.Center != There && FPlatformTime::Seconds() - JumpStart < 60.)
				{
					const double Start = FPlatformTime::Seconds();
					Ground->Step();
					F.World->SendAllEndOfFrameUpdates();
					Worst = FMath::Max(Worst, Ms(Start));
					++GFrameCounter;
					Capture->CaptureScene();
					FlushRenderingCommands();
					if (const double Left = 1. / 120. - (FPlatformTime::Seconds() - Start); Left > 0.) FPlatformProcess::Sleep(float(Left));
				}
				Write(Place.Name, Rings, TEXT("jump: ms until the ground is there"), Ms(JumpStart));
				Write(Place.Name, Rings, TEXT("jump: worst game thread ms in a frame"), Worst);
			}
			LoadLand(Place.Block, LoadRadius);
		}
	}
	return !HasAnyErrors();
}

/**
 * The first fill with no building model made during loading, at 60 frames a second and with the client's budget: when the buildings
 * of a reach are all there, and when the trees and rocks are.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarGroundFillTest, "ACE.Performance.PersonalFarGround.Fill", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FPersonalFarGroundFillTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarGroundMeasure;
	const FString Directory = ACETestDatDirectory();
	const PersonalFarTerrainBake::FBakePtr Bake = PersonalFarTerrainBake::LoadOrBuildAsync(Directory).Get();
	const PersonalFarSceneryPlacement::FSourcePtr Source = PersonalFarSceneryPlacement::Open(Directory);
	const FPersonalFarBuildings::FPtr Index = MakeIndex(Directory);
	if (!TestTrue(TEXT("The world data loads"), Bake.IsValid() && Source.IsValid() && Index.IsValid())) return false;
	FSettings With;
	for (const FPlace& Place : Places)
	{
		if (!IsAsked(Place)) continue;
		for (const int32 Rings : {24, 0, 16, 12, 8, 0, 24, 8, 12, 16})
		{
			With.Rings->Set(Rings);
			FGameWorld F;
			auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
			auto* Far = F.World->GetSubsystem<UPersonalFarScenerySubsystem>();
			if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Far && Dat->LoadDatDirectory(Directory))) return false;
			FPersonalTestDatFingerprint OwnTiles(*Dat);
			ON_SCOPE_EXIT { int32 Left = 0; Far->ClearAll(); OwnTiles.Clean(Left); };
			Dat->GetRuntimeMaterialParents();
			FinishShaders();
			// The client's own rings fill the same queue of models.
			TArray<PersonalFarSceneryPlacement::FItem> Items;
			for (int32 DX = -2; DX <= 2; ++DX)
				for (int32 DY = -2; DY <= 2; ++DY)
				{
					PersonalFarSceneryPlacement::Place(*Bake, *Source, (uint32(Place.Block.X + DX) << 24) | (uint32(Place.Block.Y + DY) << 16), Items);
					for (const auto& Item : Items) Dat->RequestSetupMesh(Item.SetupId, WorldScale, Item.PlacementId);
				}
			Far->UseBuildingIndex(Index);
			const double Start = FPlatformTime::Seconds();
			double NextUpdate = Start, Trees = 0., Buildings = 0., Near = 0.;
			int32 LastTrees = 0, LastBuildings = 0, LastNear = 0;
			Far->bComplete = false;
			while (!Far->bComplete && FPlatformTime::Seconds() - Start < 60.)
			{
				const double Frame = FPlatformTime::Seconds();
				++GFrameCounter;
				if (Frame >= NextUpdate)
				{
					NextUpdate += UPersonalFarScenerySubsystem::UpdateSeconds;
					Far->Stream(*Dat, Bake, Place.Block, WorldScale, 1.e9f, [](FIntPoint) { return false; });
				}
				else Far->BuildUnits(*Dat, WorldScale, Frame, .001);
				const auto Stats = Far->GetStats();
				int32 NearNow = 0;
				for (const auto& Pair : Far->BuildingBlocks) NearNow += PersonalFarScenery::Ring(Pair.Key, Place.Block) <= 3 ? Pair.Value.Components : 0;
				const double Now = FPlatformTime::Seconds() - Start;
				if (Stats.Instances - Stats.Buildings != LastTrees) Trees = Now;
				if (Stats.Buildings != LastBuildings) Buildings = Now;
				if (NearNow != LastNear) Near = Now;
				LastTrees = Stats.Instances - Stats.Buildings;
				LastBuildings = Stats.Buildings;
				LastNear = NearNow;
				Pump();
				F.World->SendAllEndOfFrameUpdates();
				if (const double Left = 1. / 60. - (FPlatformTime::Seconds() - Frame); Left > 0.) FPlatformProcess::Sleep(float(Left));
			}
			TestTrue(TEXT("The fill finishes"), Far->bComplete);
			Write(Place.Name, Rings, TEXT("fill: seconds until trees and rocks are there"), Trees);
			Write(Place.Name, Rings, TEXT("fill: seconds until every building is there"), Buildings);
			Write(Place.Name, Rings, TEXT("fill: seconds until buildings to ring 3 are there"), Near);
			Write(Place.Name, Rings, TEXT("fill: buildings"), LastBuildings);
		}
	}
	return !HasAnyErrors();
}
#endif
