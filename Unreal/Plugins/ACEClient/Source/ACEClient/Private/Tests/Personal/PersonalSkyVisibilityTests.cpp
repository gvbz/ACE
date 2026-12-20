#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACERuntimeOptions.h"
#include "ACESession.h"
#include "ACETerrainPresenterComponent.h"
#include "Async/TaskGraphInterfaces.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Components/CheckBox.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalDatKey.h"
#include "Personal/PersonalFreeCamera.h"
#include "Personal/PersonalSkyVisibility.h"
#include "Personal/PersonalSkyVisibilityMaterial.h"
#include "Personal/PersonalTerrainGround.h"
#include "Personal/PersonalWorldPackSubsystem.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "Tests/ACETestDatDirectory.h"
#include "TextureResource.h"
#include "UI/ACEVideoSettingsWidget.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_EDITOR
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "ShaderCompiler.h"
#endif

namespace PersonalSkyVisibilityTests
{
	using namespace PersonalSkyVisibility;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/**
	 * A made-up world, run through the pack's own horizon code: low land in the south, a plane that rises to the north at 20
	 * degrees over 255 cells, and high land in the north with pits (7 x 7 corners) of 1 to 5 height steps.
	 */
	struct FMadeWorld
	{
		static constexpr int32 RampStart = 600, Top = RampStart + 255, PitY = 1500, PitHalf = 3;
		static int32 PitX(int32 Depth) { return 300 * Depth; }
		FPersonalFarTerrainBake Bake;
		TArray<uint8> Tangents, Inverses, Ground, Layer;
		TArray<float> Heights;

		FMadeWorld()
		{
			Bake.Init();
			for (int32 I = 0; I < 256; ++I) Bake.HeightTable[I] = I * PersonalHorizon::CellMeters * FMath::Tan(FMath::DegreesToRadians(20.f));
			for (int32 X = 0; X < Dim; ++X)
				for (int32 Y = 0; Y < Dim; ++Y)
				{
					int32 Height = FMath::Clamp(Y - RampStart, 0, 255);
					for (int32 Depth = 1; Depth <= 5; ++Depth)
						if (FMath::Abs(X - PitX(Depth)) <= PitHalf && FMath::Abs(Y - PitY) <= PitHalf) Height -= Depth;
					Bake.HeightIndex[X * Dim + Y] = uint8(Height);
				}
			Bake.BuildLevels();
			PersonalHorizon::Build(PersonalHorizon::FHeights(Bake), Tangents, Inverses);
			Ground.SetNumUninitialized(PersonalHorizon::PlaneBytes);
			for (int32 X = 0; X < Dim; ++X)
				for (int32 Y = 0; Y < Dim; ++Y) Ground[Y * Dim + X] = Bake.HeightIndex[X * Dim + Y];
			Heights = TArray<float>(Bake.HeightTable, 256);
			PersonalHorizon::BuildSky(Tangents, Ground, Heights, Layer);
		}
	};

	/** The sky layer of version 1, where a corner's own slope counted. */
	TArray<uint8> SlopeCounted(TFunctionRef<TConstArrayView<uint8>(int32)> Plane)
	{
		TArray<float> Hidden;
		Hidden.SetNumZeroed(PersonalHorizon::PlaneBytes);
		for (int32 D = 0; D < PersonalHorizon::Directions; ++D)
		{
			const TConstArrayView<uint8> Tangents = Plane(D);
			for (int32 I = 0; I < Hidden.Num(); ++I) Hidden[I] += PersonalHorizon::HiddenSky(PersonalHorizon::DecodeTangent(Tangents[I]), 0.f);
		}
		TArray<uint8> Out;
		Out.SetNumUninitialized(Hidden.Num());
		for (int32 I = 0; I < Out.Num(); ++I) Out[I] = uint8(FMath::RoundToInt32((1.f - Hidden[I] / PersonalHorizon::Directions) * 255.f));
		return Out;
	}

	struct FStats
	{
		int64 Corners = 0, Under9 = 0, Under7 = 0;
		double Percent(int64 Of) const { return 100. * Of / FMath::Max<int64>(Corners, 1); }
		FString ToString() const { return FString::Printf(TEXT("%lld corners, under 0.9: %.1f%%, under 0.7: %.1f%%"), Corners, Percent(Under9), Percent(Under7)); }
	};
	FStats Count(const TArray<uint8>& Layer, TFunctionRef<bool(int32, int32)> IsLand)
	{
		FStats Stats;
		for (int32 Y = 0; Y < Dim; ++Y)
			for (int32 X = 0; X < Dim; ++X)
			{
				if (!IsLand(X, Y)) continue;
				const float Value = Layer[Y * Dim + X] / 255.f;
				++Stats.Corners;
				Stats.Under9 += Value < .9f;
				Stats.Under7 += Value < .7f;
			}
		return Stats;
	}

	/** A settings file of the test's own: nothing saved, and the player's stays as it is. */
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

	/** Sets a console variable at the priority it has, and puts it back at the end. */
	struct FHeldVariable
	{
		IConsoleVariable* Variable;
		int32 Before;
		FHeldVariable(const TCHAR* Name, int32 Value) : Variable(IConsoleManager::Get().FindConsoleVariable(Name)), Before(Variable->GetInt()) { Variable->SetWithCurrentPriority(Value); }
		~FHeldVariable() { Variable->SetWithCurrentPriority(Before); }
	};

	/** A game world with a game instance and its subsystems. */
	struct FGameWorld
	{
		UWorld* World;
		UGameInstance* Game;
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
		}
		~FGameWorld()
		{
			Game->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

/** Own slope does not count, a pit does, and the deeper the more. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalSkyVisibilityLayerTest, "ACE.Personal.SkyVisibility.Layer", PersonalSkyVisibilityTests::Flags)
bool FPersonalSkyVisibilityLayerTest::RunTest(const FString& Parameters)
{
	using namespace PersonalSkyVisibilityTests;
	const FMadeWorld Made;
	if (!TestEqual(TEXT("One byte a corner"), Made.Layer.Num(), Dim * Dim)) return false;
	// The plane itself: its lowest and highest corners have the flat land in their slope.
	int32 NotOpen = 0, Lowest = 255;
	for (int32 Y = FMadeWorld::RampStart + 1; Y < FMadeWorld::Top; ++Y)
		for (int32 X = 0; X < Dim; ++X)
		{
			const int32 Value = Made.Layer[Y * Dim + X];
			NotOpen += Value != 255;
			Lowest = FMath::Min(Lowest, Value);
		}
	TestEqual(TEXT("Corners of the tilted plane that are not 1"), NotOpen, 0);
	// With the slope counted, as before version 2, the test would see it.
	const TArray<uint8> Old = SlopeCounted([&](int32 D) { return MakeArrayView(Made.Tangents).Slice(D * PersonalHorizon::PlaneBytes, PersonalHorizon::PlaneBytes); });
	const int32 Middle = (FMadeWorld::RampStart + 128) * Dim + Dim / 2;
	TestTrue(TEXT("With the slope counted the plane is not open"), Old[Middle] < 230);
	FString Text;
	float Before = 1.f;
	for (int32 Depth = 1; Depth <= 5; ++Depth)
	{
		const float Value = Made.Layer[FMadeWorld::PitY * Dim + FMadeWorld::PitX(Depth)] / 255.f;
		Text += FString::Printf(TEXT(" %.1f m: %.3f"), Made.Heights[Depth], Value);
		TestTrue(FString::Printf(TEXT("A pit of %d steps sees less than one of %d"), Depth, Depth - 1), Value < Before - .02f);
		Before = Value;
	}
	TestEqual(TEXT("The high land away from the pits is open"), int32(Made.Layer[(FMadeWorld::PitY + 200) * Dim + 450]), 255);
	AddInfo(FString::Printf(TEXT("LAYER plane: lowest %d of 255 (with the slope counted: %d); pit middles:%s"), Lowest, Old[Middle], *Text));
	return !HasAnyErrors();
}

/** The real world's layer, and a pack file from before version 2: only the sky layer is made again. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalSkyVisibilityWorldTest, "ACE.Personal.SkyVisibility.World", PersonalSkyVisibilityTests::Flags)
bool FPersonalSkyVisibilityWorldTest::RunTest(const FString& Parameters)
{
	using namespace PersonalSkyVisibilityTests;
	using ELayer = EPersonalWorldLayer;
	const FString Directory = ACETestDatDirectory();
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/SkyVisibility_") + FGuid::NewGuid().ToString());
	IFileManager::Get().MakeDirectory(*Folder, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Folder, false, true); };
	auto Bake = MakeShared<FPersonalFarTerrainBake, ESPMode::ThreadSafe>();
	FACEDatDatabase Cell;
	if (!TestTrue(TEXT("The world bake and the cell DAT are there"), PersonalFarTerrainBake::LoadOrBuild(Directory, *Bake) && Cell.Open(Directory / TEXT("client_cell_1.dat")))) return false;
	Bake->BuildLevels();
	PersonalWorldPack::FSource Source;
	Source.DatDirectory = Directory;
	Source.Folder = Folder;
	Source.Bake = Bake;
	const PersonalWorldPack::FPackPtr Pack = PersonalWorldPack::LoadOrBuild(Source);
	if (!TestTrue(TEXT("The pack is built"), Pack && Pack->IsComplete())) return false;
	const uint64 Key = PersonalDatKey::OfWorld(Directory);
	const FString File = PersonalWorldPack::Path(Folder, Key);
	const int64 NewBytes = IFileManager::Get().FileSize(*File);

	// As the measurement of 2026-12-17 counts land: the landblock is in the DAT, and no water (types 16 to 20).
	TArray<bool> InDat;
	for (uint32 X = 0; X < 255; ++X)
		for (uint32 Y = 0; Y < 255; ++Y) InDat.Add(Cell.Contains((X << 24) | (Y << 16) | 0xFFFFu));
	auto IsLand = [&](int32 X, int32 Y)
	{
		const uint8 Type = (Bake->TerrainRaw[X * Dim + Y] >> 2) & 0x1F;
		return (Type < 16 || Type > 20) && InDat[FMath::Min(X / 8, 254) * 255 + FMath::Min(Y / 8, 254)];
	};
	TArray<uint8> Layer, Plane;
	if (!TestTrue(TEXT("The sky layer has one byte a corner"), Pack->Read(ELayer::Sky, 0, Layer) && Layer.Num() == Dim * Dim)) return false;
	const TArray<uint8> Old = SlopeCounted([&](int32 D) { Pack->Read(ELayer::Horizon, D, Plane); return MakeArrayView(Plane); });
	const FStats New = Count(Layer, IsLand), Before = Count(Old, IsLand);
	AddInfo(FString::Printf(TEXT("WORLD %s; with the slope counted %s"), *New.ToString(), *Before.ToString()));
	// The trial of 2026-12-18.
	TestEqual(TEXT("Percent of the land under 0.9"), New.Percent(New.Under9), 37.4, .1);
	TestEqual(TEXT("Percent of the land under 0.7"), New.Percent(New.Under7), 4.6, .1);
	int32 Lower = 0;
	// One step of 255 is rounding: on level ground both sums are the same numbers, added in another order.
	for (int32 I = 0; I < Layer.Num(); ++I) Lower += Layer[I] + 1 < Old[I];
	TestEqual(TEXT("Corners that see less than with the slope counted"), Lower, 0);

	// The file a client with AC++ 2 has. Layers the sky is not made from are changed, so a rebuild would show.
	FPersonalWorldPack Older = *Pack;
	Older.Set(ELayer::Sky, MakeArrayView(TArray<TConstArrayView<uint8>>{Old}));
	Older.Layers[int32(ELayer::Sky)].Version = 1;
	Older.Layers[int32(ELayer::Heights)].Parts.Swap(0, 1);
	for (const ELayer Changed : {ELayer::HorizonDistance, ELayer::Buildings}) Older.Layers[int32(Changed)].Parts.Swap(0, 1);
	const TArray<uint8> Mark = {1, 2, 3};
	Older.Set(ELayer::Lights, MakeArrayView(TArray<TConstArrayView<uint8>>{Mark}));
	if (!TestTrue(TEXT("The older file saves"), Older.Save(File, Key))) return false;
	const int64 OldBytes = IFileManager::Get().FileSize(*File);
	FPersonalWorldPack Read;
	TestTrue(TEXT("It loads"), Read.Load(File, Key));
	for (int32 L = 0; L < FPersonalWorldPack::LayerCount; ++L) TestEqual(FString::Printf(TEXT("Used from the older file: %s"), FPersonalWorldPack::Name(ELayer(L))), Read.Has(ELayer(L)), ELayer(L) != ELayer::Sky);
	double Start = FPlatformTime::Seconds();
	TestTrue(TEXT("The missing layer is made"), PersonalWorldPack::BuildMissing(Read, Source));
	const double Build = FPlatformTime::Seconds() - Start;
	Start = FPlatformTime::Seconds();
	const PersonalWorldPack::FPackPtr Again = PersonalWorldPack::LoadOrBuild(Source);
	const double Whole = FPlatformTime::Seconds() - Start;
	if (!TestTrue(TEXT("The older pack is completed"), Again && Again->IsComplete())) return false;
	for (int32 L = 0; L < FPersonalWorldPack::LayerCount; ++L)
	{
		const FPersonalWorldPack& Like = ELayer(L) == ELayer::Sky ? *Pack : Older;
		bool bSame = Again->Parts(ELayer(L)) == Like.Parts(ELayer(L));
		TArray<uint8> One, Two;
		for (int32 P = 0; bSame && P < Like.Parts(ELayer(L)); ++P) bSame = Again->Read(ELayer(L), P, One) && Like.Read(ELayer(L), P, Two) && One == Two;
		TestTrue(FString::Printf(TEXT("%s: %s"), FPersonalWorldPack::Name(ELayer(L)), ELayer(L) == ELayer::Sky ? TEXT("made again") : TEXT("not made again")), bSame);
	}
	TestTrue(TEXT("The file has the new layer"), Read.Load(File, Key) && Read.IsComplete());
	AddInfo(FString::Printf(TEXT("PACK file %lld bytes (sky layer %lld compressed; version 1 %lld). An older file: the layer in %.2f s, with loading and saving %.2f s (older file %lld bytes)"),
		NewBytes, Pack->PackedBytes(ELayer::Sky), Older.PackedBytes(ELayer::Sky), Build, Whole, OldBytes));
	return !HasAnyErrors();
}

/** Hand-worked cases. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalSkyVisibilityMathTest, "ACE.Personal.SkyVisibility.Math", PersonalSkyVisibilityTests::Flags)
bool FPersonalSkyVisibilityMathTest::RunTest(const FString& Parameters)
{
	using namespace PersonalSkyVisibilityTests;
	auto Tan = [](float Degrees) { return FMath::Tan(FMath::DegreesToRadians(Degrees)); };
	TestEqual(TEXT("A horizon of 45 degrees on flat ground hides sin 45"), PersonalHorizon::HiddenSky(1.f, 0.f), .70711f, 1e-4f);
	TestEqual(TEXT("50 degrees behind a slope of 20 hides sin 30"), PersonalHorizon::HiddenSky(Tan(50.f), Tan(20.f)), .5f, 1e-4f);
	TestEqual(TEXT("A slope that falls away lowers nothing"), PersonalHorizon::HiddenSky(Tan(30.f), Tan(-20.f)), .5f, 1e-4f);
	TestEqual(TEXT("A horizon behind the own slope hides nothing"), PersonalHorizon::HiddenSky(Tan(10.f), Tan(20.f)), 0.f);

	FSettings With;
	With.Strength = .5f;
	With.StrengthInSun = .1f;
	With.Contrast = 1.f;
	// V 0.6: (1 - V) is 0.4.
	TestEqual(TEXT("In shadow K is Strength: 1 - 0.5 x 0.4"), Darkening(.6f, 1.f, 0.f, 0.f, With), .8f, 1e-5f);
	TestEqual(TEXT("In the sun K is Strength in Sun: 1 - 0.1 x 0.4"), Darkening(.6f, 0.f, 0.f, 0.f, With), .96f, 1e-5f);
	TestEqual(TEXT("Halfway K is 0.3: 1 - 0.3 x 0.4"), Darkening(.6f, .5f, 0.f, 0.f, With), .88f, 1e-5f);
	TestEqual(TEXT("15 m up half is left: 1 - 0.2 x 0.5"), Darkening(.6f, 1.f, 15.f, 0.f, With), .9f, 1e-5f);
	TestEqual(TEXT("30 m up nothing is left"), Darkening(.6f, 1.f, 30.f, 0.f, With), 1.f);
	TestEqual(TEXT("60 m up too"), Darkening(.6f, 1.f, 60.f, 0.f, With), 1.f);
	TestEqual(TEXT("A quarter of the fog: 1 - 0.2 x 0.75"), Darkening(.6f, 1.f, 0.f, .25f, With), .85f, 1e-5f);
	TestEqual(TEXT("At the fog's end nothing is left"), Darkening(.6f, 1.f, 0.f, 1.f, With), 1.f);
	TestEqual(TEXT("Both fades: 1 - 0.2 x 0.5 x 0.75"), Darkening(.6f, 1.f, 15.f, .25f, With), .925f, 1e-5f);
	TestEqual(TEXT("Open sky is left alone"), Darkening(1.f, 1.f, 0.f, 0.f, With), 1.f);
	With.Contrast = 2.f;
	TestEqual(TEXT("Contrast 2: 1 - 0.5 x 0.16"), Darkening(.6f, 1.f, 0.f, 0.f, With), .92f, 1e-5f);
	TestEqual(TEXT("Before the fog"), Fog(100.f, 200.f, 600.f, 1.f), 0.f);
	TestEqual(TEXT("A quarter into it"), Fog(300.f, 200.f, 600.f, 1.f), .25f, 1e-6f);
	TestEqual(TEXT("Behind it"), Fog(900.f, 200.f, 600.f, 1.f), 1.f);
	TestEqual(TEXT("Distance fog switched off"), Fog(900.f, 200.f, 600.f, 0.f), 0.f);
	return !HasAnyErrors();
}

/** Land with a pit and a slab over part of it, seen from above: the picture with the pass over the picture without it is the math. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalSkyVisibilityDrawnTest, "ACE.Personal.SkyVisibility.Drawn", PersonalSkyVisibilityTests::Flags)
bool FPersonalSkyVisibilityDrawnTest::RunTest(const FString& Parameters)
{
	using namespace PersonalSkyVisibilityTests;
	using PersonalHorizon::PlaneBytes;
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: the pass itself is not checked"));
		return true;
	}
	const FMadeWorld Made;
	constexpr int32 Half = 8, Size = 128, Depth = 4;
	constexpr float WorldScale = 100.f, Unit = 2400.f, SlabUp = 15.f;
	const int32 CX = FMadeWorld::PitX(Depth), CY = FMadeWorld::PitY;
	const float TopHeight = Made.Heights[255];
	auto Place = [&](double X, double Y, double Z) { return FVector(-(X - CX) * Unit, (Y - CY) * Unit, (Z - TopHeight) * WorldScale); };
	const FVector Base(-CX * double(Unit), CY * double(Unit), TopHeight * double(WorldScale));

	const TStrongObjectPtr<UMaterial> Material(LoadObject<UMaterial>(nullptr, MaterialPath));
	if (!TestNotNull(TEXT("The material file loads"), Material.Get())) return false;
#if WITH_EDITOR
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
	TestFalse(TEXT("It compiles"), Material->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform));

	auto Send = [](UTexture2D* Texture, TArray<uint8>&& Bytes) { PersonalTerrainShadow::Upload(*Texture, MakeShared<TArray<uint8>, ESPMode::ThreadSafe>(MoveTemp(Bytes))); };
	const PersonalTerrainShadow::FPair Pair = PersonalTerrainShadow::PairOf(5.3f);
	auto Two = [&](const TArray<uint8>& Planes)
	{
		TArray<uint8> Out;
		PersonalTerrainShadow::Interleave(TArray<uint8>(Planes.GetData() + Pair.Even * PlaneBytes, PlaneBytes), TArray<uint8>(Planes.GetData() + Pair.Odd * PlaneBytes, PlaneBytes), Out);
		return Out;
	};
	using PersonalTerrainShadow::MakeTexture;
	const TStrongObjectPtr<UTexture2D> Sky(MakeTexture(Dim, Dim, PF_G8)), Land(MakeTexture(Dim, Dim, PF_G8)), Table(MakeTexture(256, 1, PF_R32_FLOAT)),
		Angles(MakeTexture(Dim, Dim, PF_R8G8)), Distances(MakeTexture(Dim, Dim, PF_R8G8));
	Send(Sky.Get(), TArray<uint8>(Made.Layer));
	Send(Land.Get(), TArray<uint8>(Made.Ground));
	Send(Table.Get(), TArray<uint8>(reinterpret_cast<const uint8*>(Made.Heights.GetData()), 256 * sizeof(float)));
	Send(Angles.Get(), Two(Made.Tangents));
	Send(Distances.Get(), Two(Made.Inverses));
	FlushRenderingCommands();

	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };

	// The land as loaded terrain draws it, and a flat slab 15 m over the high land that covers the north of the window.
	auto* Actor = World->SpawnActor<AActor>();
	auto* Mesh = NewObject<UProceduralMeshComponent>(Actor);
	Actor->SetRootComponent(Mesh);
	Mesh->RegisterComponent();
	Actor->SetActorLocation(Base);
	TArray<FVector> Points;
	TArray<int32> Indices;
	auto Triangle = [&](const FVector& A, const FVector& B, const FVector& C)
	{
		const int32 First = Points.Num();
		Points.Append({A, B, C});
		Indices.Append({First, First + 1, First + 2, First + 2, First + 1, First});
	};
	const int32 SlabFrom = CY + 2;
	for (int32 X = CX - Half - 2; X < CX + Half + 2; ++X)
		for (int32 Y = CY - Half - 2; Y < CY + Half + 2; ++Y)
		{
			auto At = [&](int32 East, int32 North) { return Place(X + East, Y + North, Made.Heights[Made.Ground[(Y + North) * Dim + X + East]]); };
			const FVector SW = At(0, 0), SE = At(1, 0), NW = At(0, 1), NE = At(1, 1);
			if (FACELandblockMeshBuilder::GetSplitDir((uint32(X / 8) << 24) | (uint32(Y / 8) << 16), X % 8, Y % 8))
			{
				Triangle(SW, SE, NW);
				Triangle(NE, NW, SE);
			}
			else
			{
				Triangle(SW, SE, NE);
				Triangle(SW, NE, NW);
			}
		}
	const double Slab = TopHeight + SlabUp, West = CX - Half - 2, East = CX + Half + 2, North = CY + Half + 2;
	Triangle(Place(West, SlabFrom, Slab), Place(East, SlabFrom, Slab), Place(East, North, Slab));
	Triangle(Place(West, SlabFrom, Slab), Place(East, North, Slab), Place(West, North, Slab));
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, Points.Num());
	Mesh->CreateMeshSection_LinearColor(0, Points, Indices, Normals, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
	// Opaque, so it writes the depth the pass reads, as the client's land does.
	auto* Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!TestTrue(TEXT("The land's material is opaque"), Surface && Surface->GetBlendMode() == BLEND_Opaque)) return false;
	Mesh->SetMaterial(0, Surface);
	auto* Sun = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-90, 0, 0));
	auto* SunLight = Sun->FindComponentByClass<UDirectionalLightComponent>();
	SunLight->SetMobility(EComponentMobility::Movable);
	SunLight->SetIntensity(3.f);
	SunLight->SetCastShadows(false);

	auto* Target = NewObject<UTextureRenderTarget2D>(Actor);
	Target->InitCustomFormat(Size, Size, PF_FloatRGBA, true);
	auto* Capture = NewObject<USceneCaptureComponent2D>(Actor);
	Capture->TextureTarget = Target;
	// As the game's camera, so the world position is rebuilt the same way. At the high land's height the picture is the window.
	constexpr double EyeUp = 50000.;
	Capture->FOVAngle = float(FMath::RadiansToDegrees(2. * FMath::Atan(Half * double(Unit) / EyeUp)));
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	// Post-process materials need a view that is kept, and a picture after post processing.
	Capture->bAlwaysPersistRenderingState = true;
	Capture->CaptureSource = SCS_FinalColorHDR;
	for (auto Off : {&FEngineShowFlags::SetEyeAdaptation, &FEngineShowFlags::SetAtmosphere, &FEngineShowFlags::SetFog, &FEngineShowFlags::SetAmbientOcclusion,
		&FEngineShowFlags::SetBloom, &FEngineShowFlags::SetAntiAliasing, &FEngineShowFlags::SetTemporalAA, &FEngineShowFlags::SetTonemapper, &FEngineShowFlags::SetVignette,
		&FEngineShowFlags::SetMotionBlur, &FEngineShowFlags::SetDepthOfField}) (Capture->ShowFlags.*Off)(false);
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->ShowOnlyComponents.Add(Mesh);
	Capture->RegisterComponent();
	// Straight down: up in the picture is +X (west), right is +Y (north).
	const FVector Eye = Base + FVector(0, 0, EyeUp);
	Capture->SetWorldLocationAndRotation(Eye, FRotator(-90, 0, 0));
	auto* Collection = LoadObject<UMaterialParameterCollection>(nullptr, FogValuesPath);
	auto* FogValues = Collection ? World->GetParameterCollectionInstance(Collection) : nullptr;
	if (!TestNotNull(TEXT("The client's fog values"), FogValues)) return false;
	auto SetFog = [&](float Start, float End)
	{
		FogValues->SetScalarParameterValue(TEXT("FogStart"), Start);
		FogValues->SetScalarParameterValue(TEXT("FogEnd"), End);
		FogValues->SetScalarParameterValue(TEXT("FogAmount"), 1.f);
	};
	auto Shot = [&]()
	{
		TArray<FLinearColor> Colors;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
#if WITH_EDITOR
			if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
			World->SendAllEndOfFrameUpdates();
			Capture->CaptureScene();
			FlushRenderingCommands();
			Target->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Colors, FReadSurfaceDataFlags(RCM_MinMax));
		}
		return Colors;
	};

	FSettings With;
	With.Strength = .9f;
	With.StrengthInSun = .4f;
	With.Contrast = 1.f;
	PersonalTerrainShadow::FCurrent Shadow;
	Shadow.Angles = Angles.Get();
	Shadow.Distances = Distances.Get();
	Shadow.Blend = PersonalTerrainShadow::BlendOf(Pair, 5.3f);
	Shadow.SunTangent = FMath::Tan(FMath::DegreesToRadians(14.f));
	Shadow.EdgeSoftness = .2f;
	Shadow.Strength = 1.f;
	Shadow.bTallObjects = true;
	auto* Instance = UMaterialInstanceDynamic::Create(Material.Get(), Actor);
	SetTextures(*Instance, {Sky.Get(), Land.Get(), Table.Get()});

	const TArray<FLinearColor> Plain = Shot();
	Capture->AddOrUpdateBlendable(Instance);
	struct FCase { const TCHAR* Name; bool bShadow; float FogStart, FogEnd; };
	const FCase Cases[] = {{TEXT("no shadow, no fog"), false, 9.e6f, 1.e7f}, {TEXT("shadow, no fog"), true, 9.e6f, 1.e7f}, {TEXT("shadow, in the fog"), true, 30000.f, 80000.f}};
	for (const FCase& Case : Cases)
	{
		SetFog(Case.FogStart, Case.FogEnd);
		SetParameters(*Instance, With, Case.bShadow ? &Shadow : nullptr, WorldScale);
		const TArray<FLinearColor> Seen = Shot();
		if (!TestTrue(TEXT("The pictures have every pixel"), Plain.Num() == Size * Size && Seen.Num() == Plain.Num())) return false;
		int32 Wrong = 0, Changed = 0, WrongSlab = 0, Mirrored = 0;
		double Worst = 0., Darkest = 1.;
		auto Expected = [&](double X, double Y, bool bSlab)
		{
			const int32 IX = FMath::FloorToInt32(X), IY = FMath::FloorToInt32(Y);
			auto Between = [&](const uint8* Plane)
			{
				const uint8* P = Plane + IY * Dim + IX;
				return float(FMath::BiLerp(float(P[0]), float(P[1]), float(P[Dim]), float(P[Dim + 1]), float(X - IX), float(Y - IY))) / 255.f;
			};
			const float Floor = PersonalTerrainShadow::GroundAt(Made.Ground, Made.Heights, X, Y);
			const float Height = bSlab ? float(Slab) : Floor, Above = Height - Floor;
			float Shade = 0.f;
			if (Case.bShadow)
			{
				auto Horizon = [&](int32 Direction)
				{
					return PersonalTerrainShadow::HorizonAbove(Between(Made.Tangents.GetData() + Direction * PlaneBytes) * PersonalHorizon::MaxTangent,
						FMath::Square(Between(Made.Inverses.GetData() + Direction * PlaneBytes)) / PersonalHorizon::CellMeters, Above);
				};
				Shade = 1.f - PersonalTerrainShadow::Light(Horizon(Pair.Even), Horizon(Pair.Odd), Shadow.Blend, Shadow.SunTangent, Shadow.EdgeSoftness, Shadow.Strength);
			}
			const FVector At = Base + Place(X, Y, Height);
			return Darkening(Between(Made.Layer.GetData()), Shade, Above, Fog(float(FVector::Dist(At, Eye)), Case.FogStart, Case.FogEnd, 1.f), With);
		};
		for (int32 PY = 0; PY < Size; ++PY)
			for (int32 PX = 0; PX < Size; ++PX)
			{
				const int32 I = PY * Size + PX;
				const double Y = CY + ((PX + .5) / Size * 2. - 1.) * Half, Ahead = (1. - (PY + .5) / Size * 2.) * Half;
				// Where the pixel's ray meets the slab, or else the land: its height and its place are found in turns.
				auto Along = [&](double Z) { return (EyeUp - (Z - TopHeight) * WorldScale) / EyeUp; };
				const double SlabY = CY + (Y - CY) * Along(Slab);
				const bool bSlab = SlabY > SlabFrom;
				double HitX = CX - Ahead * Along(Slab), HitY = SlabY;
				if (!bSlab)
				{
					double Z = TopHeight;
					for (int32 Turn = 0; Turn < 40; ++Turn)
					{
						HitX = CX - Ahead * Along(Z);
						HitY = CY + (Y - CY) * Along(Z);
						Z = PersonalTerrainShadow::GroundAt(Made.Ground, Made.Heights, HitX, HitY);
					}
				}
				const double Factor = Seen[I].G / FMath::Max(Plain[I].G, 1e-4f), Right = Expected(HitX, HitY, bSlab);
				const double Off = FMath::Abs(Factor - Right);
				Wrong += Off > .02;
				WrongSlab += bSlab && Off > .02;
				Mirrored += FMath::Abs(Factor - Expected(HitX, 2. * CY - HitY, bSlab)) > .02;
				Changed += Right < .95;
				Worst = FMath::Max(Worst, Off);
				Darkest = FMath::Min(Darkest, Factor);
			}
		const double Percent = 100. / (Size * Size);
		AddInfo(FString::Printf(TEXT("DRAWN %s: %.2f%% of the pixels differ by more than 0.02 from the math (on the slab %.2f%%), the most %.3f; darkest factor %.3f; %.1f%% darker than 0.95; north and south swapped %.1f%%"),
			Case.Name, Wrong * Percent, WrongSlab * Percent, Worst, Darkest, Changed * Percent, Mirrored * Percent));
		TestTrue(FString::Printf(TEXT("%s: the picture is the math"), Case.Name), Wrong * Percent < 1.);
		TestTrue(FString::Printf(TEXT("%s: the pass darkens the pit"), Case.Name), Changed * Percent > 2.);
	}
	TestTrue(TEXT("The land is lit without the pass"), Plain[Size * Size / 2 + Size / 2].G > .01f);
	Capture->RemoveBlendable(Instance);
	const TArray<FLinearColor> Again = Shot();
	int32 Left = 0;
	for (int32 I = 0; I < Again.Num(); ++I) Left += FMath::Abs(Again[I].G - Plain[I].G) > .001f * FMath::Max(Plain[I].G, .01f);
	TestEqual(TEXT("Pixels still changed with the pass off"), Left, 0);
	return !HasAnyErrors();
}

/** The option row, the pages, Classic rendering and the dashboard's switch. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalSkyVisibilityOptionsTest, "ACE.Personal.SkyVisibility.Options", PersonalSkyVisibilityTests::Flags)
bool FPersonalSkyVisibilityOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalSkyVisibilityTests;
	const FOwnSettings Own(TEXT("PersonalSkyVisibilityFixture.ini"));
	const ACERuntimeOptions::FOption* Row = nullptr;
	for (const ACERuntimeOptions::FOption& O : ACERuntimeOptions::Values) if (FCString::Strcmp(O.Key, OptionKey) == 0) Row = &O;
	if (!TestNotNull(TEXT("The option row exists"), Row)) return false;
	TestEqual(TEXT("Its label"), FString(Row->Label), FString(TEXT("Sky Visibility")));
	TestEqual(TEXT("It is on by default"), Row->Default, 1.f);
	TestTrue(TEXT("On with nothing saved"), IsOn());
	const FSettings With = Settings();
	TestTrue(TEXT("Strength 0.85, Strength in Sun 1, Contrast 1"), With.Strength == .85f && With.StrengthInSun == 1.f && With.Contrast == 1.f);

	// AC++ Settings, Config: right after Terrain Shadows (Fixed Shadows is no option since 2026-12-20), at once, and Defaults turns it on again.
	{
		using namespace PersonalUISettingsConfig;
		const int32 At = Rows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("PersonalTerrainShadows"); });
		if (TestTrue(TEXT("Config has a row after Terrain Shadows"), At != INDEX_NONE && Rows().IsValidIndex(At + 1)))
			TestEqual(TEXT("It is Sky Visibility"), Rows()[At + 1].Label, FString(TEXT("Sky Visibility")));
		FEnv Env;
		Env.SetEngine = [](const FString&, float, const FString&) {};
		Env.SendOption = [](int32, bool) {};
		Env.ResetRetail = [] {};
		SetEnvForTests(&Env);
		ON_SCOPE_EXIT { SetEnvForTests(nullptr); };
		SetValue(OptionKey, 0.f, true);
		TestFalse(TEXT("Off from the page, at once"), IsOn());
		Defaults(TEXT("test"));
		TestTrue(TEXT("Defaults turns it on"), IsOn());
	}
	// The old options window: its check box, after Terrain Shadows.
	{
		FGameWorld F;
		auto* Window = CreateWidget<UACEVideoSettingsWidget>(F.Game);
		Window->TakeWidget();
		const auto* Check = Cast<UCheckBox>(Window->WidgetTree->FindWidget(OptionKey));
		const auto* Before = Cast<UCheckBox>(Window->WidgetTree->FindWidget(TEXT("PersonalTerrainShadows")));
		if (TestTrue(TEXT("The options window has both check boxes"), Check && Before))
		{
			TestTrue(TEXT("Ticked"), Check->IsChecked());
			TArray<UWidget*> All;
			Window->WidgetTree->GetAllWidgets(All);
			TArray<FName> Checks;
			for (const UWidget* Widget : All) if (Widget->IsA<UCheckBox>()) Checks.Add(Widget->GetFName());
			TestEqual(TEXT("Right after Terrain Shadows"), Checks.IndexOfByKey(Check->GetFName()), Checks.IndexOfByKey(Before->GetFName()) + 1);
		}
	}
	// The dashboard's switch is the same setting, both ways.
	IConsoleVariable* Draw = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.SkyVisibility.Draw"));
	if (!TestNotNull(TEXT("The dashboard's variable"), Draw)) return false;
	TestTrue(TEXT("On"), IsOn() && Draw->GetInt() == 1);
	Draw->SetWithCurrentPriority(0);
	TestEqual(TEXT("The variable off turns the option off"), ACERuntimeOptions::Get(OptionKey), 0.f);
	ACERuntimeOptions::Set(OptionKey, 1.f);
	TestTrue(TEXT("The option on turns the variable on"), IsOn() && Draw->GetInt() == 1);
	const bool bClassic = ACERuntimeOptions::ClassicRendering();
	if (!bClassic) ACERuntimeOptions::ToggleClassicRendering();
	TestFalse(TEXT("Off with Classic rendering"), IsOn());
	if (!bClassic) ACERuntimeOptions::ToggleClassicRendering();
	TestTrue(TEXT("On again without it"), bClassic || IsOn());
	return !HasAnyErrors();
}

/** The material file loads by its path and has this code and the client's fog values. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalSkyVisibilityMaterialTest, "ACE.Personal.SkyVisibility.Material", PersonalSkyVisibilityTests::Flags)
bool FPersonalSkyVisibilityMaterialTest::RunTest(const FString& Parameters)
{
	using namespace PersonalSkyVisibilityTests;
	UMaterial* Material = LoadObject<UMaterial>(nullptr, MaterialPath);
	if (!TestNotNull(TEXT("The material file loads"), Material)) return false;
	TestEqual(TEXT("It is a post-process material"), int32(Material->MaterialDomain), int32(MD_PostProcess));
	TestEqual(TEXT("It runs before the tonemapper"), int32(Material->BlendableLocation), int32(BL_SceneColorBeforeDOF));
	for (const TCHAR* Name : {TEXT("CellsPerUnit"), TEXT("Strength"), TEXT("StrengthInSun"), TEXT("Contrast"), TEXT("HasShadow"), TEXT("Blend"), TEXT("SunTangent"),
		TEXT("EdgeSoftness"), TEXT("ShadowStrength"), TEXT("TallObjects")})
	{
		float Value = 0.f;
		TestTrue(FString::Printf(TEXT("It has %s"), Name), Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Value));
	}
	for (const TCHAR* Name : {TEXT("Sky"), TEXT("Ground"), TEXT("Heights"), TEXT("Angles"), TEXT("Distances")})
	{
		UTexture* Value = nullptr;
		TestTrue(FString::Printf(TEXT("It has the texture %s"), Name), Material->GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Value) && Value);
	}
#if WITH_EDITOR
	const UMaterialExpressionCustom* Custom = nullptr;
	int32 FogValues = 0;
	for (const UMaterialExpression* Expression : Material->GetExpressions())
	{
		if (const auto* Found = Cast<UMaterialExpressionCustom>(Expression)) Custom = Found;
		if (const auto* Value = Cast<UMaterialExpressionCollectionParameter>(Expression))
		{
			const bool bRight = Value->Collection && Value->Collection->GetPathName() == FogValuesPath && Value->ParameterId.IsValid() && Value->Collection->GetParameterId(Value->ParameterName) == Value->ParameterId;
			TestTrue(FString::Printf(TEXT("%s is the client's fog value"), *Value->ParameterName.ToString()), bRight);
			++FogValues;
		}
	}
	TestEqual(TEXT("Fog values"), FogValues, 3);
	if (TestNotNull(TEXT("It has the shader code"), Custom))
		TestTrue(TEXT("The file is made from this code (else run the PersonalSkyVisibilityMaterial commandlet)"), Custom->Code == PersonalSkyVisibilityMaterial::Code());
#endif
	return !HasAnyErrors();
}

/** The subsystem with a made-up pack: which cells have the pass, Terrain Shadows off, and the textures both features share. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalSkyVisibilityPassTest, "ACE.Personal.SkyVisibility.Pass", PersonalSkyVisibilityTests::Flags)
bool FPersonalSkyVisibilityPassTest::RunTest(const FString& Parameters)
{
	using namespace PersonalSkyVisibilityTests;
	using ELayer = EPersonalWorldLayer;
	const FOwnSettings Own(TEXT("PersonalSkyVisibilityPassFixture.ini"));
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	auto* Client = F.Game->GetSubsystem<UACEClientSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Client && Dat->LoadDatDirectory(ACETestDatDirectory()))) return false;

	// The character with its camera, and the client's terrain presenter.
	auto* Player = F.World->SpawnActor<APlayerController>();
	auto* Pawn = F.World->SpawnActor<APawn>();
	auto* Camera = NewObject<UCameraComponent>(Pawn);
	Pawn->SetRootComponent(Camera);
	Camera->RegisterComponent();
	Camera->Activate(true);
	Player->SetPawn(Pawn);
	if (!Player->PlayerCameraManager) Player->SpawnPlayerCameraManager();
	Player->SetViewTarget(Pawn);
	if (F.World->GetFirstPlayerController() != Player) F.World->AddController(Player);
	auto* Terrain = NewObject<UACETerrainPresenterComponent>(Player);

	struct FPlace { const TCHAR* Name; uint32 Cell; bool bShown; };
	const FPlace Places[] = {{TEXT("no cell (login screen)"), 0, false}, {TEXT("a landblock without a cell"), 0xA9B40000, false}, {TEXT("outdoors"), 0xA9B40019, true},
		{TEXT("a building's inside"), 0x7D630112, true}, {TEXT("a dungeon"), 0x0179010D, false}, {TEXT("Singularity Bore"), 0x02910388, false}};
	for (const FPlace& Place : Places) TestEqual(FString::Printf(TEXT("The rule: %s"), Place.Name), IsShownAt(*Terrain, Place.Cell), Place.bShown);

	// A level world with half of the sky open.
	auto Pack = MakeShared<FPersonalWorldPack, ESPMode::ThreadSafe>();
	TArray<uint8> Flat, Half;
	Flat.SetNumZeroed(PersonalHorizon::PlaneBytes);
	Half.Init(128, PersonalHorizon::PlaneBytes);
	TArray<float> Table;
	Table.SetNumZeroed(256);
	const TArray<uint8> Mark = {1, 2, 3};
	TArray<TConstArrayView<uint8>> Planes;
	Planes.Init(MakeArrayView(Flat), PersonalHorizon::Directions);
	Pack->Set(ELayer::Horizon, Planes);
	Pack->Set(ELayer::HorizonDistance, Planes);
	Pack->Set(ELayer::Ground, MakeArrayView(TArray<TConstArrayView<uint8>>{Flat}));
	Pack->Set(ELayer::Sky, MakeArrayView(TArray<TConstArrayView<uint8>>{Half}));
	Pack->Set(ELayer::Heights, MakeArrayView(TArray<TConstArrayView<uint8>>{Mark, Mark, MakeArrayView(reinterpret_cast<const uint8*>(Table.GetData()), 256 * sizeof(float))}));

	auto* Pass = F.World->GetSubsystem<UPersonalSkyVisibilitySubsystem>();
	auto* Shadows = F.World->GetSubsystem<UPersonalTerrainShadowSubsystem>();
	auto* Land = F.World->GetSubsystem<UPersonalTerrainGroundSubsystem>();
	auto* Packs = F.Game->GetSubsystem<UPersonalWorldPackSubsystem>();
	if (!TestTrue(TEXT("The subsystems are there"), Pass && Shadows && Land && Packs)) return false;
	const TStrongObjectPtr<UMaterial> Files[] = {TStrongObjectPtr<UMaterial>(LoadObject<UMaterial>(nullptr, MaterialPath)), TStrongObjectPtr<UMaterial>(LoadObject<UMaterial>(nullptr, PersonalTerrainShadow::MaterialPath))};
#if WITH_EDITOR
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
	auto Wait = [](TFunctionRef<bool()> Done)
	{
		const double Until = FPlatformTime::Seconds() + 20.;
		while (!Done() && FPlatformTime::Seconds() < Until)
		{
			FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
			FPlatformProcess::Sleep(.002f);
		}
		return Done();
	};
	auto Stand = [&](uint32 Cell)
	{
		FACEPosition At;
		At.CellId = int32(Cell);
		At.Location = FVector(50, 50, 10);
		Client->GetSession()->SetLocalPosition(At);
		Pass->Tick(0.f);
	};
	auto IsDrawn = [&] { return Camera->PostProcessSettings.WeightedBlendables.Array.ContainsByPredicate([&](const FWeightedBlendable& B) { return B.Object && B.Object == Pass->Instance; }); };

	// With Terrain Shadows off: the ground is made for the pass alone, and there is no shadow in it.
	ACERuntimeOptions::Set(PersonalTerrainShadow::OptionKey, 0.f);
	Stand(0xA9B40019);
	TestTrue(TEXT("Without a pack there is no pass and no texture"), !IsDrawn() && !Land->GetGround() && !Pass->Sky);
	Packs->Pack = Pack;
	if (!FApp::CanEverRender())
	{
		// No shaders to wait for: only the reading of the layers is checked.
		TestTrue(TEXT("The ground and the sky layer are read"), Wait([&] { Pass->Tick(0.f); return Pass->bReady && Land->Ask(Pack); }));
		AddInfo(TEXT("No renderer: the pass itself is not checked"));
		return !HasAnyErrors();
	}
	if (!TestTrue(TEXT("Outdoors the pass is on the camera"), Wait([&] { Stand(0xA9B40019); return IsDrawn(); }))) return false;
	auto Texture = [](UMaterialInstanceDynamic& Of, const TCHAR* Name)
	{
		UTexture* Value = nullptr;
		Of.GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Value);
		return Value;
	};
	auto HasShadow = [&]
	{
		float Value = -1.f;
		Pass->Instance->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("HasShadow")), Value);
		return Value;
	};
	TestFalse(TEXT("There is no terrain shadow"), Shadows->GetCurrent().IsSet());
	TestEqual(TEXT("The pass has no shadow term"), HasShadow(), 0.f);
	TestTrue(TEXT("It reads the ground"), Land->GetGround() && Texture(*Pass->Instance, TEXT("Ground")) == Land->GetGround() && Texture(*Pass->Instance, TEXT("Heights")) == Land->GetHeights());

	for (const FPlace& Place : Places)
	{
		Stand(Place.Cell);
		TestEqual(FString::Printf(TEXT("On the camera: %s"), Place.Name), IsDrawn(), Place.bShown);
	}
	Stand(0x7D630112);
	TestTrue(TEXT("On again in a building after a dungeon"), IsDrawn());
	ACERuntimeOptions::Set(OptionKey, 0.f);
	Pass->Tick(0.f);
	TestFalse(TEXT("The option off takes it off at once"), IsDrawn());
	ACERuntimeOptions::Set(OptionKey, 1.f);
	Pass->Tick(0.f);
	TestTrue(TEXT("The option on puts it back at once"), IsDrawn());

	// The free camera takes the pass with it, and gives it back.
	{
		auto* Free = F.World->GetSubsystem<UPersonalFreeCameraSubsystem>();
		if (!TestTrue(TEXT("The free camera starts"), Free && Free->Start())) return false;
		Pass->Tick(0.f);
		TestTrue(TEXT("The pass is on the free camera"), !IsDrawn() && Pass->AttachedTo == PersonalFreeCamera::Camera(F.World));
		Free->Stop();
		Pass->Tick(0.f);
		TestTrue(TEXT("and on the character's again"), IsDrawn() && Pass->AttachedTo == Camera);
	}

	// With Terrain Shadows on: the same ground, and the shadow's own direction textures.
	ACERuntimeOptions::Set(PersonalTerrainShadow::OptionKey, 1.f);
	const FHeldVariable Quality(TEXT("r.LightFunctionQuality"), 1);
	auto* Sun = F.World->SpawnActor<ADirectionalLight>();
	auto* Light = Sun->FindComponentByClass<UDirectionalLightComponent>();
	Light->SetMobility(EComponentMobility::Movable);
	const UTexture2D* Before = Land->GetGround();
	if (!TestTrue(TEXT("The terrain shadow is on the sun"), Wait([&] { Shadows->UpdateSun(*Light, FVector(1, 0, -1), 100.f); return Shadows->GetCurrent().IsSet(); }))) return false;
	Pass->Tick(0.f);
	TestEqual(TEXT("The pass has the shadow term"), HasShadow(), 1.f);
	auto* Function = Cast<UMaterialInstanceDynamic>(Light->LightFunctionMaterial);
	if (TestNotNull(TEXT("The sun has the function"), Function))
	{
		for (const TCHAR* Name : {TEXT("Ground"), TEXT("Heights"), TEXT("Angles"), TEXT("Distances")})
			TestTrue(FString::Printf(TEXT("One texture for both: %s"), Name), Texture(*Function, Name) && Texture(*Function, Name) == Texture(*Pass->Instance, Name));
		TestTrue(TEXT("The ground was not made again"), Land->GetGround() == Before);
	}
	ACERuntimeOptions::Set(PersonalTerrainShadow::OptionKey, 0.f);
	Pass->Tick(0.f);
	TestEqual(TEXT("Terrain Shadows off: no shadow term, at once"), HasShadow(), 0.f);
	int64 Bytes = 0;
	for (const TCHAR* Name : {TEXT("Sky"), TEXT("Ground"), TEXT("Heights")}) if (const auto* Made = Cast<UTexture2D>(Texture(*Pass->Instance, Name))) Bytes += Made->CalcTextureMemorySizeEnum(TMC_AllMips);
	AddInfo(FString::Printf(TEXT("MEMORY the pass's own layer %lld bytes; with Terrain Shadows off, the ground and the heights too: %lld bytes"), int64(Pass->Sky->CalcTextureMemorySizeEnum(TMC_AllMips)), Bytes));
	return !HasAnyErrors();
}
#endif
