#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "ACEParticleBatchComponent.h"
#include "ACERegionSceneryActor.h"
#include "ACEScriptComponent.h"
#include "ACETypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/App.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarLightsFlames.h"
#include "Personal/PersonalFarLightsHandoff.h"
#include "Personal/PersonalFarLightsMaterial.h"
#include "Personal/PersonalFarLightsTable.h"
#include "Personal/PersonalSkyVisibility.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "Tests/ACETestDatDirectory.h"

namespace PersonalFarLightsDayTests
{
	/** A game world with a game instance, its subsystems and a player's camera. */
	struct FGameWorld
	{
		UWorld* World;
		UGameInstance* Game;
		APlayerController* Player;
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
	};
}

/**
 * A far flame beside the client's near flame at the handoff distance, as displayed: at night before a dark background, and at
 * midday (Day Strength and Day Halo at their defaults) before a gray as bright as the ground and one as bright as the sky. The
 * client adds its particles to the finished picture (ACERetailParticleView), a far light is drawn with the world before the
 * tonemapper: both add less before a bright background. Long lens, no bloom, no fog; the kinds have the client's file's values.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsDayTest, "ACE.Personal.FarLights.Day",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalFarLightsDayTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLights;
	using namespace PersonalFarLightsDayTests;
#if WITH_EDITOR
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: nothing is drawn"));
		return true;
	}
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Portal;
	if (!TestTrue(TEXT("The portal DAT opens"), Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	PersonalFarLightsTable::FFile Ours;
	if (!TestTrue(TEXT("The client's file reads"), PersonalFarLightsTable::Read(PersonalFarLightsTable::FilePath(), Ours))) return false;
	const TStrongObjectPtr<UMaterial> Material(PersonalFarLightsMaterial::Make(GetTransientPackage(), NAME_None));
	if (!TestNotNull(TEXT("The material is made"), Material.Get())) return false;
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(Directory))) return false;
	if (auto* Collection = LoadObject<UMaterialParameterCollection>(nullptr, PersonalSkyVisibility::FogValuesPath))
		if (auto* FogValues = F.World->GetParameterCollectionInstance(Collection))
		{
			FogValues->SetScalarParameterValue(TEXT("FogStart"), 9.e6f);
			FogValues->SetScalarParameterValue(TEXT("FogEnd"), 1.e7f);
			FogValues->SetScalarParameterValue(TEXT("FogAmount"), 1.f);
		}

	constexpr int32 Size = 192;
	auto* Holder = F.World->SpawnActor<AActor>();
	auto* Target = NewObject<UTextureRenderTarget2D>(Holder);
	Target->ClearColor = FLinearColor::Black;
	// The picture in display levels, as on the screen: the client adds its particles to those (ACERetailParticleView).
	Target->TargetGamma = 2.2f;
	Target->InitCustomFormat(Size, Size, PF_FloatRGBA, true);
	auto* Capture = NewObject<USceneCaptureComponent2D>(Holder);
	Capture->TextureTarget = Target;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	// The client's particles are composited after the tonemapper only in a finished picture.
	Capture->CaptureSource = SCS_FinalColorLDR;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->RegisterComponent();
	// After it is registered: that sets every show flag back to the class's own.
	for (auto Off : {&FEngineShowFlags::SetEyeAdaptation, &FEngineShowFlags::SetAtmosphere, &FEngineShowFlags::SetFog, &FEngineShowFlags::SetAmbientOcclusion,
		&FEngineShowFlags::SetBloom, &FEngineShowFlags::SetAntiAliasing, &FEngineShowFlags::SetTemporalAA, &FEngineShowFlags::SetVignette, &FEngineShowFlags::SetMotionBlur, &FEngineShowFlags::SetDepthOfField})
		(Capture->ShowFlags.*Off)(false);
	Capture->ShowFlags.SetSeparateTranslucency(true);
	// The background: an unlit card 30 m past the light, across the whole view.
	auto* Back = NewObject<UProceduralMeshComponent>(Holder);
	Back->RegisterComponent();
	Back->CreateMeshSection(0, {{3000, -20000, -20000}, {3000, 20000, -20000}, {3000, 20000, 20000}, {3000, -20000, 20000}}, {0, 1, 2, 0, 2, 3, 2, 1, 0, 3, 2, 0},
		TArray<FVector>(), {{0, 0}, {1, 0}, {1, 1}, {0, 1}}, TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	auto* Gray = UMaterialInstanceDynamic::Create(Dat->EnsureAceUnlitTexturedMaterialBase(), Holder);
	Gray->SetScalarParameterValue(TEXT("EmissiveStrength"), 1.f);
	Gray->SetScalarParameterValue(TEXT("FogAmount"), 0.f);
	Back->SetMaterial(0, Gray);
	auto* Lights = NewObject<UProceduralMeshComponent>(Holder);
	Lights->SetBoundsScale(64.f);
	Lights->RegisterComponent();
	auto* Instance = UMaterialInstanceDynamic::Create(Material.Get(), Holder);
	FSettings With;
	With.Strength = float(Ours.Global.FindRef(TEXT("Strength")));
	With.Twinkle = 0.f;
	With.FarDimming = 0.f;
	With.LowestPixels = .01f;
	auto Shot = [&](TConstArrayView<UPrimitiveComponent*> Shown)
	{
		Capture->ShowOnlyComponents.Reset();
		Capture->ShowOnlyComponents.Add(Back);
		for (UPrimitiveComponent* Component : Shown) Capture->ShowOnlyComponents.Add(Component);
		TArray<FFloat16Color> Pixels;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
			F.World->SendAllEndOfFrameUpdates();
			Capture->CaptureScene();
			FlushRenderingCommands();
			Target->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Pixels);
		}
		return Pixels;
	};
	// What a light adds to the picture, in display levels of 255: the middle of it (its five brightest pixels) and all of it.
	struct FAdded { double Peak = 0., All = 0.; };
	auto Level = [](const FFloat16Color& Pixel)
	{
		return 255. * (FMath::Clamp(Pixel.R.GetFloat(), 0.f, 1.f) + FMath::Clamp(Pixel.G.GetFloat(), 0.f, 1.f) + FMath::Clamp(Pixel.B.GetFloat(), 0.f, 1.f)) / 3.;
	};
	auto Added = [&](const TArray<FFloat16Color>& Picture, const TArray<FFloat16Color>& Without)
	{
		FAdded Sum;
		TArray<double> Levels;
		for (int32 I = 0; I < Picture.Num() && I < Without.Num(); ++I)
		{
			Levels.Add(Level(Picture[I]) - Level(Without[I]));
			Sum.All += Levels.Last() / Picture.Num();
		}
		Levels.Sort([](double A, double B) { return A > B; });
		for (int32 I = 0; I < 5 && I < Levels.Num(); ++I) Sum.Peak += Levels[I] / 5.;
		return Sum;
	};

	struct FGround { const TCHAR* Name; uint8 Level; float Night; };
	constexpr FGround Grounds[] = {{TEXT("night"), 12, 1.f}, {TEXT("midday, a background like the ground"), 110, 0.f}, {TEXT("midday, a background like the sky"), 170, 0.f}};
	FACEDatTextureResolver Textures(&Portal, nullptr);
	struct FKind { uint32 Setup; const TCHAR* Name; };
	for (const FKind& Kind : {FKind{0x020005AE, TEXT("Fire")}, FKind{0x020005D8, TEXT("Yellow Lamp")}})
	{
		const PersonalFarLightsTable::FKindValues* Values = Ours.Table.Kinds.Find(PersonalFarLightsTable::Key(Kind.Setup, false));
		if (!TestTrue(FString::Printf(TEXT("%s is a kind tuned by hand"), Kind.Name), Values && Values->bTuned)) continue;
		// The flame of the object standing at the landblock's corner, unturned; its far light as Build makes it.
		FACEDatSetupModel Setup;
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Its setup reads"), Portal.ReadFile(Kind.Setup, Bytes))) continue;
		FACEDatCursor Cursor(Bytes);
		if (!TestTrue(TEXT("and unpacks"), ACEDatUnpack::UnpackSetupModel(Cursor, Setup))) continue;
		TArray<PersonalFarLightsFlames::FEmitter> Emitters;
		PersonalFarLightsFlames::ReadEmitters(Portal, Textures, Setup, Emitters);
		FVector3f LightOrigin = FVector3f::ZeroVector;
		for (const auto& Pair : Setup.Lights)
			if (Pair.Value.Intensity > 0.f && Pair.Value.Falloff > 0.f)
			{
				LightOrigin = Pair.Value.Origin;
				break;
			}
		PersonalFarLightsFlames::FFlame Flame;
		if (!TestTrue(TEXT("It has a flame"), PersonalFarLightsFlames::Place(Emitters, LightOrigin, FVector3f::ZeroVector, FQuat4f::Identity, Flame))) continue;
		FSprite Sprite;
		const float Width = FMath::Max(Flame.Width, FlameLowest), Height = FMath::Clamp(FMath::Max(Flame.Height, FlameLowest), Width * FlameTallLow, Width * FlameTallHigh);
		Sprite.Kind = EKind::Flame;
		Sprite.Place = FVector(Flame.Core);
		Sprite.Color = Flame.Color;
		Sprite.Width = Width * Values->Size;
		Sprite.Height = Height * Values->Size * Values->Height * float(Ours.Global.FindRef(TEXT("FlameHeight")));
		Sprite.Radius = .5f * Sprite.Width / CoreShare;
		Sprite.Brightness = FlameBrightness(100.f, Height, Width) * Values->Strength;
		Sprite.CoreStrength = Values->CoreStrength;
		Sprite.CoreSize = Values->CoreSize;
		Sprite.HaloStrength = Values->HaloStrength;
		Sprite.HaloSize = Values->HaloSize;
		Sprite.bHandoff = true;

		const float Half = 1.25f * FMath::Max3(Sprite.Radius * Sprite.HaloSize, Flame.Width, Flame.Height);
		const FVector Eye = FACEPosition::AceVectorToUnreal(FVector(Flame.Core), 100.f) - FVector(Flame.Reach * 100., 0., 0.);
		Capture->FOVAngle = FMath::RadiansToDegrees(2.f * FMath::Atan(Half / Flame.Reach));
		Capture->SetWorldLocationAndRotation(Eye, FRotator::ZeroRotator);
		static_cast<AActor*>(F.Player)->SetActorLocation(Eye);
		FMinimalViewInfo View;
		View.Location = Eye;
		View.Rotation = FRotator::ZeroRotator;
		F.Player->PlayerCameraManager->SetCameraCachePOV(View);

		Dat->GetOrBuildSetupMesh(Kind.Setup, 100.f, UACEDatSubsystem::ACEPlacementResting);
		auto* Actor = F.World->SpawnActor<AACERegionSceneryActor>();
		if (!TestTrue(TEXT("The client's object is made"), Actor && Actor->InitializeFromSetup(int32(Kind.Setup), 1.f, 100.f, false, false) && Actor->ScriptComponent)) continue;
		Actor->SetActorTransform(FTransform::Identity);
		PersonalFarLightsHandoff::SetShare(*Actor->ScriptComponent, 1.f);
		auto Run = [&](int32 Ticks) { for (int32 I = 0; I < Ticks; ++I) Actor->ScriptComponent->TickComponent(1.f / 30.f, LEVELTICK_All, nullptr); };
		Run(90);
		// The flame alone: the object itself, unlit here, would darken the background.
		auto FlameParts = [&]()
		{
			TArray<UPrimitiveComponent*> Parts;
			for (UActorComponent* Component : Actor->GetComponents())
				if (auto* Mesh = Cast<UProceduralMeshComponent>(Component); Mesh && Mesh->IsVisible()
					&& (Mesh->IsA<UACEParticleBatchComponent>() || Mesh->ComponentTags.ContainsByPredicate([](const FName& Tag) { return Tag.ToString().StartsWith(TEXT("ACEParticleGfx")); }))) Parts.Add(Mesh);
			return Parts;
		};
		FMesh Made;
		FSprite Dark = Sprite;
		Dark.Place += FVector(0., 300., 300.);
		Dark.Brightness = 0.f;
		MakeMesh({Sprite, Dark}, FIntPoint(0, 0), 100.f, Made);
		Lights->ClearAllMeshSections();
		Lights->CreateMeshSection(0, Made.Vertices, Made.Triangles, Made.Normals, Made.Corner, Made.Core, Made.Halo, Made.Fade, Made.Colors, Made.Tangents, false);
		Lights->SetMaterial(0, Instance);

		FAdded NearAt[3], FarAt[3];
		for (int32 G = 0; G < 3; ++G)
		{
			const FGround& Ground = Grounds[G];
			Gray->SetTextureParameterValue(TEXT("ACETexture"), FACEDatTextureResolver::CreateTransientRgbaUi(1, 1, {FColor(Ground.Level, Ground.Level, Ground.Level)}));
			SetParameters(*Instance, With, Ground.Night, 100.f, 0.f);
			const TArray<FFloat16Color> Plain = Shot({});
			// A flame moves: the mean of a few pictures, a few ticks apart.
			constexpr int32 Shots = 8;
			for (int32 I = 0; I < Shots; ++I)
			{
				Run(5);
				const FAdded One = Added(Shot(FlameParts()), Plain);
				NearAt[G].Peak += One.Peak / Shots;
				NearAt[G].All += One.All / Shots;
			}
			FarAt[G] = Added(Shot({Lights}), Plain);
			const double Behind = Plain.Num() == Size * Size ? Level(Plain[Size * Size / 2 + Size / 2]) : 0.;
			Note(FString::Printf(TEXT("Day: %s at its handoff, %.0f m, %s (shown at %.0f of 255): the near flame adds %.1f in its middle and %.2f over the picture, the far light %.1f and %.2f; far to near %.2f and %.2f"),
				Kind.Name, Flame.Reach, Ground.Name, Behind, NearAt[G].Peak, NearAt[G].All, FarAt[G].Peak, FarAt[G].All, FarAt[G].Peak / FMath::Max(NearAt[G].Peak, .01), FarAt[G].All / FMath::Max(NearAt[G].All, .01)));
		}
		TestTrue(FString::Printf(TEXT("%s: both are seen at night"), Kind.Name), NearAt[0].Peak > 5. && FarAt[0].Peak > 5.);
		// A lamp with the client's fixture light has no more than its lit glass by day, and a pinpoint far off.
		const double Least = Flame.bFixture ? .5 : 2.;
		TestTrue(FString::Printf(TEXT("%s: and its far light at midday"), Kind.Name), FarAt[1].Peak > Least && FarAt[2].Peak > Least);
		TestTrue(FString::Printf(TEXT("%s: the brighter the background, the less it adds"), Kind.Name), FarAt[0].All > FarAt[1].All && FarAt[1].All > FarAt[2].All);
		Actor->ScriptComponent->StopAllEffects();
		Actor->Destroy();
	}
	TestFalse(TEXT("The material has no compile error"), Material->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform));
	return !HasAnyErrors();
#else
	return true;
#endif
}
#endif
