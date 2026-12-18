#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACERuntimeOptions.h"
#include "Async/ParallelFor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "MaterialDomain.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalShadows.h"
#include "Personal/PersonalTerrainShadow.h"
#include "Personal/PersonalTerrainShadowMaterial.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "Tests/ACETestDatDirectory.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_EDITOR
#include "Materials/MaterialExpressionCustom.h"
#include "ShaderCompiler.h"
#endif

namespace PersonalTerrainShadowTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** The bake's heights in the pack's order. */
	TArray<uint8> GroundOf(const FPersonalFarTerrainBake& Bake)
	{
		TArray<uint8> Ground;
		Ground.SetNumUninitialized(PersonalHorizon::PlaneBytes);
		for (int32 X = 0; X < PersonalHorizon::Dim; ++X)
			for (int32 Y = 0; Y < PersonalHorizon::Dim; ++Y) Ground[Y * PersonalHorizon::Dim + X] = Bake.HeightIndex[X * PersonalHorizon::Dim + Y];
		return Ground;
	}

	/** Sets a console variable at the priority it has, and puts it back at the end. */
	struct FHeldVariable
	{
		IConsoleVariable* Variable;
		int32 Before;
		FHeldVariable(const TCHAR* Name) : Variable(IConsoleManager::Get().FindConsoleVariable(Name)), Before(Variable->GetInt()) {}
		~FHeldVariable() { Set(Before); }
		void Set(int32 Value) { Variable->SetWithCurrentPriority(Value); }
	};
}

/** The material's math in C++, from the stored bytes, against an exact march from points on and above the ground. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTerrainShadowMathTest, "ACE.Personal.TerrainShadows.Math", PersonalTerrainShadowTests::Flags)
bool FPersonalTerrainShadowMathTest::RunTest(const FString& Parameters)
{
	using namespace PersonalTerrainShadow;
	const FString Directory = ACETestDatDirectory();
	FPersonalFarTerrainBake Bake;
	FACEDatDatabase Cell;
	if (!TestTrue(TEXT("The world bake and the cell DAT are there"), PersonalFarTerrainBake::LoadOrBuild(Directory, Bake) && Cell.Open(Directory / TEXT("client_cell_1.dat")))) return false;
	Bake.BuildLevels();
	const PersonalHorizon::FHeights World(Bake);

	// 20,000 land corners with 16 bearings each, as ACE.Personal.WorldPack.Horizon has them.
	constexpr int32 Corners = 20000, Bearings = 16, SunCount = 4, AboveCount = 4;
	constexpr float Edge = .03f;
	const double Suns[SunCount] = {2., 10., 25., 45.}, Aboves[AboveCount] = {0., 10., 30., 60.};
	struct FCorner { int32 X, Y; float Phase; };
	TArray<FCorner> Sample;
	FRandomStream Random(20261218);
	while (Sample.Num() < Corners)
	{
		const int32 X = Random.RandRange(0, Dim - 1), Y = Random.RandRange(0, Dim - 1);
		const uint8 Type = (Bake.TerrainRaw[X * Dim + Y] >> 2) & 0x1F; // 16 to 20 are water
		if ((Type >= 16 && Type <= 20) || !Cell.Contains((uint32(FMath::Min(X / 8, 254)) << 24) | (uint32(FMath::Min(Y / 8, 254)) << 16) | 0xFFFFu)) continue;
		Sample.Add({X, Y, Random.FRand()});
	}
	struct FCounts { int32 Missed[AboveCount][SunCount] = {}, False[AboveCount][SunCount] = {}, Ground[AboveCount][SunCount] = {}; };
	TArray<FCounts> Counts;
	Counts.SetNum(Corners);
	ParallelFor(Corners, [&](int32 I)
	{
		const FCorner& C = Sample[I];
		float Tangent[Directions], Inverse[Directions];
		for (int32 D = 0; D < Directions; ++D)
		{
			const PersonalHorizon::FPoint Point = World.Horizon(C.X, C.Y, D);
			Tangent[D] = PersonalHorizon::DecodeTangent(PersonalHorizon::EncodeTangent(Point.Tangent));
			Inverse[D] = PersonalHorizon::DecodeInverseDistance(PersonalHorizon::EncodeDistance(Point));
		}
		for (int32 B = 0; B < Bearings; ++B)
		{
			const float Step = (B + C.Phase) / Bearings * Directions;
			const FPair Pair = PairOf(Step);
			const float Blend = BlendOf(Pair, Step);
			for (int32 H = 0; H < AboveCount; ++H)
			{
				const double Exact = World.Exact(C.X, C.Y, UE_DOUBLE_TWO_PI * Step / Directions, Aboves[H], FMath::Tan(FMath::DegreesToRadians(1.4)));
				for (int32 S = 0; S < SunCount; ++S)
				{
					const float Sun = float(FMath::Tan(FMath::DegreesToRadians(Suns[S])));
					auto Dark = [&](float Above) { return Light(HorizonAbove(Tangent[Pair.Even], Inverse[Pair.Even], Above),
						HorizonAbove(Tangent[Pair.Odd], Inverse[Pair.Odd], Above), Blend, Sun, Edge, 1.f) < .5f; };
					const bool bTrue = Exact > Sun, bStored = Dark(float(Aboves[H]));
					Counts[I].Missed[H][S] += bTrue && !bStored ? 1 : 0;
					Counts[I].False[H][S] += !bTrue && bStored ? 1 : 0;
					Counts[I].Ground[H][S] += bTrue != Dark(0.f) ? 1 : 0;
				}
			}
		}
	});
	// Wrong in percent: the measurement of 2026-12-18 with some room.
	const double Limits[AboveCount][SunCount] = {{5.6, 3.9, 1.4, .5}, {14.5, 7., 1.6, .5}, {9.9, 3.4, .8, .4}, {18., 3.9, .9, .3}};
	const double Percent = 100. / (double(Corners) * Bearings);
	for (int32 H = 0; H < AboveCount; ++H)
		for (int32 S = 0; S < SunCount; ++S)
		{
			int64 Missed = 0, False = 0, Ground = 0;
			for (const FCounts& Own : Counts)
			{
				Missed += Own.Missed[H][S];
				False += Own.False[H][S];
				Ground += Own.Ground[H][S];
			}
			const double Wrong = (Missed + False) * Percent;
			AddInfo(FString::Printf(TEXT("TALL %2.0f m above the ground, sun %2.0f: wrong %.2f (missed %.2f, false %.2f); with Tall Objects off %.2f"),
				Aboves[H], Suns[S], Wrong, Missed * Percent, False * Percent, Ground * Percent));
			TestTrue(FString::Printf(TEXT("%.0f m above the ground, sun at %.0f degrees: at most %.1f%% wrong"), Aboves[H], Suns[S], Limits[H][S]), Wrong <= Limits[H][S]);
		}

	// Bearings: the light's travel direction gives the stored direction it comes from (east is -X, north +Y).
	TestEqual(TEXT("Light from the east is direction 0"), SunOf(FVector(1, 0, -1)).Step, 0.f, 1e-4f);
	TestEqual(TEXT("Light from the north is direction 4"), SunOf(FVector(0, -1, -1)).Step, 4.f, 1e-4f);
	TestEqual(TEXT("Light from the west is direction 8"), SunOf(FVector(-1, 0, -1)).Step, 8.f, 1e-4f);
	TestEqual(TEXT("Light from the south is direction 12"), SunOf(FVector(0, 1, -1)).Step, 12.f, 1e-4f);
	TestEqual(TEXT("A light 45 degrees up has tangent 1"), SunOf(FVector(1, 0, -1)).Tangent, 1.f, 1e-4f);

	// Every stored direction, just before and just after the sun passes it: it keeps its channel and has all the weight.
	for (int32 D = 0; D < Directions; ++D)
	{
		const float Low = D == 0 ? Directions - .01f : D - .01f, High = D + .01f;
		const FPair Old = PairOf(Low), New = PairOf(High);
		const bool bOdd = (D & 1) != 0;
		const float Full = bOdd ? 1.f : 0.f;
		TestTrue(FString::Printf(TEXT("Direction %d stays in its channel"), D), (bOdd ? Old.Odd : Old.Even) == D && (bOdd ? New.Odd : New.Even) == D);
		TestTrue(FString::Printf(TEXT("Direction %d: no jump at the swap"), D), FMath::IsNearlyEqual(BlendOf(Old, Low), Full, .02f) && FMath::IsNearlyEqual(BlendOf(New, High), Full, .02f));
		TestEqual(FString::Printf(TEXT("Direction %d: a late swap shows the passed direction"), D), BlendOf(Old, High), Full);
	}

	// The ground between the corners: the two triangles loaded terrain draws.
	const TArray<uint8> Ground = PersonalTerrainShadowTests::GroundOf(Bake);
	const TArray<float> Heights(Bake.HeightTable, 256);
	int32 WrongCorner = 0, WrongMiddle = 0;
	for (int32 I = 0; I < 2000; ++I)
	{
		const int32 X = FMath::Min(Sample[I].X, Dim - 2), Y = FMath::Min(Sample[I].Y, Dim - 2);
		const bool bSplit = FACELandblockMeshBuilder::GetSplitDir((uint32(X / 8) << 24) | (uint32(Y / 8) << 16), X % 8, Y % 8);
		const float Middle = bSplit ? (Bake.HeightAt(X + 1, Y) + Bake.HeightAt(X, Y + 1)) / 2.f : (Bake.HeightAt(X, Y) + Bake.HeightAt(X + 1, Y + 1)) / 2.f;
		WrongCorner += !FMath::IsNearlyEqual(GroundAt(Ground, Heights, X, Y), Bake.HeightAt(X, Y), .01f) || !FMath::IsNearlyEqual(GroundAt(Ground, Heights, X + 1, Y), Bake.HeightAt(X + 1, Y), .01f);
		WrongMiddle += !FMath::IsNearlyEqual(GroundAt(Ground, Heights, X + .5, Y + .5), Middle, .01f);
	}
	TestEqual(TEXT("Corners with another ground height"), WrongCorner, 0);
	TestEqual(TEXT("Cells with another ground height on the diagonal"), WrongMiddle, 0);
	TestEqual(TEXT("A point below the ground has the ground's horizon"), HorizonAbove(.5f, .01f, -10.f), .5f);
	return !HasAnyErrors();
}

/** The option rows, the dashboard's switch, and Shadows Off. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTerrainShadowOptionsTest, "ACE.Personal.TerrainShadows.Options", PersonalTerrainShadowTests::Flags)
bool FPersonalTerrainShadowOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalTerrainShadowTests;
	TGuardValue<FString> SettingsPath(GGameUserSettingsIni, FPaths::ProjectSavedDir() / TEXT("Automation/PersonalTerrainShadowFixture.ini"));
	FConfigFile Settings;
	Settings.NoSave = true;
	GConfig->SetFile(GGameUserSettingsIni, &Settings);

	const ACERuntimeOptions::FOption* Row = nullptr;
	for (const ACERuntimeOptions::FOption& O : ACERuntimeOptions::Values) if (FCString::Strcmp(O.Key, PersonalTerrainShadow::OptionKey) == 0) Row = &O;
	if (!TestNotNull(TEXT("The option row exists"), Row)) return false;
	TestEqual(TEXT("Its label"), FString(Row->Label), FString(TEXT("Terrain Shadows")));
	TestEqual(TEXT("It is on by default"), Row->Default, 1.f);
	TestTrue(TEXT("On with nothing saved"), PersonalTerrainShadow::IsOn());

	// The page: after Far Terrain Horizon, then Fixed Shadows, and Defaults turns both on again.
	{
		using namespace PersonalUISettingsConfig;
		const int32 At = Rows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("PersonalSkyHorizon"); });
		if (TestTrue(TEXT("Config has rows after Far Terrain Horizon"), At != INDEX_NONE && Rows().IsValidIndex(At + 2)))
		{
			TestEqual(TEXT("Terrain Shadows is after it"), Rows()[At + 1].Label, FString(TEXT("Terrain Shadows")));
			TestEqual(TEXT("Then Fixed Shadows"), Rows()[At + 2].Label, FString(TEXT("Fixed Shadows")));
		}
		FEnv Env;
		Env.SetEngine = [](const FString&, float, const FString&) {};
		Env.SendOption = [](int32, bool) {};
		Env.ResetRetail = [] {};
		SetEnvForTests(&Env);
		ON_SCOPE_EXIT { SetEnvForTests(nullptr); };
		for (const TCHAR* Key : {PersonalTerrainShadow::OptionKey, PersonalShadows::OptionKey})
		{
			SetValue(Key, 0.f, true);
			TestEqual(FString::Printf(TEXT("%s off from the page"), Key), ACERuntimeOptions::Get(Key), 0.f);
		}
		TestFalse(TEXT("Then it is off"), PersonalTerrainShadow::IsOn());
		Defaults(TEXT("test"));
		for (const TCHAR* Key : {PersonalTerrainShadow::OptionKey, PersonalShadows::OptionKey})
			TestEqual(FString::Printf(TEXT("Defaults turns %s on"), Key), ACERuntimeOptions::Get(Key), 1.f);
	}

	// The dashboard's switch is the same setting, both ways.
	IConsoleVariable* Draw = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.TerrainShadow.Draw"));
	if (!TestNotNull(TEXT("The dashboard's variable"), Draw)) return false;
	TestTrue(TEXT("On"), PersonalTerrainShadow::IsOn() && Draw->GetInt() == 1);
	Draw->SetWithCurrentPriority(0);
	TestEqual(TEXT("The variable off turns the option off"), ACERuntimeOptions::Get(PersonalTerrainShadow::OptionKey), 0.f);
	ACERuntimeOptions::Set(PersonalTerrainShadow::OptionKey, 1.f);
	TestTrue(TEXT("The option on turns the variable on"), PersonalTerrainShadow::IsOn() && Draw->GetInt() == 1);

	// Shadows Off: the engine draws no light function. Every other level has them.
	FHeldVariable Quality(TEXT("sg.ShadowQuality"));
	const IConsoleVariable* Functions = IConsoleManager::Get().FindConsoleVariable(TEXT("r.LightFunctionQuality"));
	for (int32 Level = 4; Level >= 0; --Level)
	{
		Quality.Set(Level);
		TestEqual(FString::Printf(TEXT("Light functions at Shadows level %d"), Level), Functions->GetInt() > 0, Level > 0);
	}
	TestTrue(TEXT("Far Terrain is off in this test, and Terrain Shadows on"), ACERuntimeOptions::Get(TEXT("PersonalFarTerrain")) < .5f && PersonalTerrainShadow::IsOn());
	return !HasAnyErrors();
}

/** The material file loads by its path and has this code. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTerrainShadowMaterialTest, "ACE.Personal.TerrainShadows.Material", PersonalTerrainShadowTests::Flags)
bool FPersonalTerrainShadowMaterialTest::RunTest(const FString& Parameters)
{
	UMaterial* Material = LoadObject<UMaterial>(nullptr, PersonalTerrainShadow::MaterialPath);
	if (!TestNotNull(TEXT("The material file loads"), Material)) return false;
	TestEqual(TEXT("It is a light function"), int32(Material->MaterialDomain), int32(MD_LightFunction));
	for (const TCHAR* Name : {TEXT("CellsPerUnit"), TEXT("Blend"), TEXT("SunTangent"), TEXT("EdgeSoftness"), TEXT("Strength"), TEXT("TallObjects")})
	{
		float Value = 0.f;
		TestTrue(FString::Printf(TEXT("It has %s"), Name), Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Name), Value));
	}
	for (const TCHAR* Name : {TEXT("Angles"), TEXT("Distances"), TEXT("Ground"), TEXT("Heights")})
	{
		UTexture* Value = nullptr;
		TestTrue(FString::Printf(TEXT("It has the texture %s"), Name), Material->GetTextureParameterValue(FHashedMaterialParameterInfo(Name), Value) && Value);
	}
#if WITH_EDITOR
	const UMaterialExpressionCustom* Custom = nullptr;
	for (const UMaterialExpression* Expression : Material->GetExpressions()) if (const auto* Found = Cast<UMaterialExpressionCustom>(Expression)) Custom = Found;
	if (TestNotNull(TEXT("It has the shader code"), Custom))
		TestTrue(TEXT("The file is made from this code (else run the PersonalTerrainShadowMaterial commandlet)"), Custom->Code == PersonalTerrainShadowMaterial::Code());
#endif
	return !HasAnyErrors();
}

/** The light function on a flat plane in the air, seen from above, against the C++ math for every pixel. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTerrainShadowDrawnTest, "ACE.Personal.TerrainShadows.Drawn", PersonalTerrainShadowTests::Flags)
bool FPersonalTerrainShadowDrawnTest::RunTest(const FString& Parameters)
{
	using namespace PersonalTerrainShadow;
	using PersonalHorizon::PlaneBytes;
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: the light function itself is not checked"));
		return true;
	}
	FPersonalFarTerrainBake Bake;
	if (!TestTrue(TEXT("The world bake is there"), PersonalFarTerrainBake::LoadOrBuild(ACETestDatDirectory(), Bake))) return false;
	Bake.BuildLevels();
	TArray<uint8> Tangents, Inverses;
	PersonalHorizon::Build(PersonalHorizon::FHeights(Bake), Tangents, Inverses);
	const TArray<uint8> Ground = PersonalTerrainShadowTests::GroundOf(Bake);
	const TArray<float> Heights(Bake.HeightTable, 256);

	// A window of 96 x 96 cells, the sun at 10 degrees between two stored directions, the plane 20 m over the ground at its middle.
	constexpr int32 Half = 48, Size = 128;
	constexpr float WorldScale = 100.f, Unit = 2400.f, Step = 5.3f, Wide = .2f, Up = 20.f;
	const float Tangent = FMath::Tan(FMath::DegreesToRadians(10.f));
	const FPair Pair = PairOf(Step);
	const float Blend = BlendOf(Pair, Step);
	float PlaneHeight = 0.f;
	auto Expected = [&](double CornerX, double CornerY, bool bTall)
	{
		const int32 X = FMath::Clamp(FMath::FloorToInt32(CornerX), 0, Dim - 2), Y = FMath::Clamp(FMath::FloorToInt32(CornerY), 0, Dim - 2);
		const float Above = bTall ? PlaneHeight - GroundAt(Ground, Heights, CornerX, CornerY) : 0.f;
		auto Between = [&](const TArray<uint8>& Planes, int32 Direction)
		{
			const uint8* P = Planes.GetData() + Direction * PlaneBytes + Y * Dim + X;
			return float(FMath::BiLerp(float(P[0]), float(P[1]), float(P[Dim]), float(P[Dim + 1]), float(CornerX - X), float(CornerY - Y))) / 255.f;
		};
		auto Horizon = [&](int32 Direction)
		{
			return HorizonAbove(Between(Tangents, Direction) * PersonalHorizon::MaxTangent, FMath::Square(Between(Inverses, Direction)) / PersonalHorizon::CellMeters, Above);
		};
		return Light(Horizon(Pair.Even), Horizon(Pair.Odd), Blend, Tangent, Wide, 1.f);
	};
	FIntPoint Center(INDEX_NONE, INDEX_NONE);
	FRandomStream Random(60);
	for (int32 Try = 0; Try < 20000 && Center.X == INDEX_NONE; ++Try)
	{
		const FIntPoint At(Random.RandRange(Half, Dim - 1 - Half), Random.RandRange(Half, Dim - 1 - Half));
		PlaneHeight = Bake.HeightAt(At.X, At.Y) + Up;
		int32 Dark = 0, Differ = 0, Below = 0, Count = 0;
		for (int32 X = At.X - Half; X <= At.X + Half; X += 4)
			for (int32 Y = At.Y - Half; Y <= At.Y + Half; Y += 4, ++Count)
			{
				const float Tall = Expected(X, Y, true);
				Dark += Tall < .5f;
				Differ += FMath::Abs(Tall - Expected(X, Y, false)) > .2f;
				Below += Bake.HeightAt(X, Y) > PlaneHeight;
			}
		if (Dark > Count * .25f && Dark < Count * .75f && Differ > Count * .2f && Below > Count * .1f) Center = At;
	}
	if (!TestTrue(TEXT("A window with light, shadow and a difference above the ground is found"), Center.X != INDEX_NONE)) return false;
	const FVector Middle(-Center.X * double(Unit), Center.Y * double(Unit), PlaneHeight * double(WorldScale));

	const TStrongObjectPtr<UMaterial> Material(LoadObject<UMaterial>(nullptr, MaterialPath));
	if (!TestNotNull(TEXT("The material file loads"), Material.Get())) return false;
#if WITH_EDITOR
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
	TestFalse(TEXT("The light function compiles"), Material->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform));
	const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform);
	if (!TestNotNull(TEXT("It has a resource"), Resource)) return false;
	TestFalse(TEXT("It stays out of the light function atlas"), Resource->MaterialIsLightFunctionAtlasCompatible_GameThread());

	auto Send = [](UTexture2D* Texture, TArray<uint8>&& Bytes) { Upload(*Texture, MakeShared<TArray<uint8>, ESPMode::ThreadSafe>(MoveTemp(Bytes))); };
	auto Two = [&](const TArray<uint8>& Planes)
	{
		TArray<uint8> Out;
		Interleave(TArray<uint8>(Planes.GetData() + Pair.Even * PlaneBytes, PlaneBytes), TArray<uint8>(Planes.GetData() + Pair.Odd * PlaneBytes, PlaneBytes), Out);
		return Out;
	};
	const TStrongObjectPtr<UTexture2D> Angles(MakeTexture(Dim, Dim, PF_R8G8)), Distances(MakeTexture(Dim, Dim, PF_R8G8)), Land(MakeTexture(Dim, Dim, PF_G8)),
		Table(MakeTexture(256, 1, PF_R32_FLOAT));
	Send(Angles.Get(), Two(Tangents));
	Send(Distances.Get(), Two(Inverses));
	Send(Land.Get(), TArray<uint8>(Ground));
	Send(Table.Get(), TArray<uint8>(reinterpret_cast<const uint8*>(Heights.GetData()), 256 * sizeof(float)));
	FlushRenderingCommands();

	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
	PersonalTerrainShadowTests::FHeldVariable Quality(TEXT("r.LightFunctionQuality"));
	Quality.Set(1);

	auto* Actor = World->SpawnActor<AActor>();
	auto* Plane = NewObject<UProceduralMeshComponent>(Actor);
	Actor->SetRootComponent(Plane);
	Plane->RegisterComponent();
	Actor->SetActorLocation(Middle);
	const double Extent = Half * double(Unit) * 1.1;
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, 4);
	Plane->CreateMeshSection_LinearColor(0, {FVector(-Extent, -Extent, 0), FVector(-Extent, Extent, 0), FVector(Extent, Extent, 0), FVector(Extent, -Extent, 0)},
		{0, 1, 2, 0, 2, 3, 2, 1, 0, 3, 2, 0}, Normals, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
	Plane->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));

	// Straight down, so the plane has one brightness and only the function changes it.
	auto* Sun = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-90, 0, 0));
	auto* SunLight = Sun->FindComponentByClass<UDirectionalLightComponent>();
	SunLight->SetMobility(EComponentMobility::Movable);
	SunLight->SetIntensity(3.f);
	SunLight->SetCastShadows(false);
	auto* Instance = UMaterialInstanceDynamic::Create(Material.Get(), Actor);
	SetTextures(*Instance, {Angles.Get(), Distances.Get(), Land.Get(), Table.Get()});
	SetParameters(*Instance, Blend, Tangent, WorldScale);
	Instance->SetScalarParameterValue(TEXT("EdgeSoftness"), Wide);
	Instance->SetScalarParameterValue(TEXT("Strength"), 1.f);
	Instance->SetScalarParameterValue(TEXT("TallObjects"), 1.f);

	auto* Target = NewObject<UTextureRenderTarget2D>(Actor);
	Target->InitCustomFormat(Size, Size, PF_FloatRGBA, false);
	auto* Capture = NewObject<USceneCaptureComponent2D>(Actor);
	Capture->TextureTarget = Target;
	Capture->FOVAngle = 90.f;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->CaptureSource = SCS_SceneColorHDRNoAlpha;
	Capture->ShowFlags.SetEyeAdaptation(false);
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetAmbientOcclusion(false);
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->ShowOnlyComponents.Add(Plane);
	Capture->RegisterComponent();
	// 90 degrees wide from this height: the picture is the window. Up is +X, right is +Y.
	Capture->SetWorldLocationAndRotation(Middle + FVector(0, 0, Half * double(Unit)), FRotator(-90, 0, 0));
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
	const TArray<FLinearColor> Plain = Shot();
	SetFunction(*SunLight, Instance);
	const TArray<FLinearColor> Tall = Shot();
	Instance->SetScalarParameterValue(TEXT("TallObjects"), 0.f);
	const TArray<FLinearColor> Flat = Shot();
	if (!TestTrue(TEXT("The pictures have every pixel"), Plain.Num() == Size * Size && Tall.Num() == Plain.Num() && Flat.Num() == Plain.Num())) return false;
	TestTrue(TEXT("The plane is lit without the function"), Plain[Size * Size / 2 + Size / 2].G > .01f);
	int32 Wrong = 0, WrongFlat = 0, Mirrored = 0, Swapped = 0;
	for (int32 PY = 0; PY < Size; ++PY)
	{
		for (int32 PX = 0; PX < Size; ++PX)
		{
			const int32 I = PY * Size + PX;
			const double Right = ((PX + .5) / Size * 2. - 1.) * Half, Ahead = (1. - (PY + .5) / Size * 2.) * Half;
			const float Full = FMath::Max(Plain[I].G, 1e-4f), Seen = Tall[I].G / Full;
			// Ahead is +X, which is west.
			const double X = Center.X - Ahead, Y = Center.Y + Right;
			Wrong += FMath::Abs(Seen - Expected(X, Y, true)) > .1f;
			WrongFlat += FMath::Abs(Flat[I].G / Full - Expected(X, Y, false)) > .1f;
			Mirrored += FMath::Abs(Seen - Expected(Center.X + Ahead, Y, true)) > .1f;
			Swapped += FMath::Abs(Seen - Expected(X, Y, false)) > .1f;
		}
	}
	const double Percent = 100. / (Size * Size);
	AddInfo(FString::Printf(TEXT("DRAWN at corner %d, %d, plane at %.0f m: differs by more than 0.1 from the math: %.2f%% (Tall Objects off %.2f%%); the other switch %.1f%%, mirrored %.1f%%"),
		Center.X, Center.Y, PlaneHeight, Wrong * Percent, WrongFlat * Percent, Swapped * Percent, Mirrored * Percent));
	TestTrue(TEXT("The drawn function is the math, with Tall Objects"), Wrong * Percent < 1.);
	TestTrue(TEXT("And without"), WrongFlat * Percent < 1.);
	TestTrue(TEXT("The check would see a mirrored world and a switch that does nothing"), Mirrored * Percent > 10. && Swapped * Percent > 10.);
	SetFunction(*SunLight, nullptr);
	const TArray<FLinearColor> Off = Shot();
	int32 Left = 0;
	for (int32 I = 0; I < Off.Num(); ++I) Left += FMath::Abs(Off[I].G - Plain[I].G) > .02f * FMath::Max(Plain[I].G, .01f);
	TestEqual(TEXT("Pixels still changed with the function off"), Left, 0);
	return !HasAnyErrors();
}
#endif
