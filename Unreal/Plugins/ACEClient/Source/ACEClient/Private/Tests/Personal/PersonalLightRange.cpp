#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalLightRange.h"
#include "ACEDatSubsystem.h"
#include "ACEEffectLightSubsystem.h"
#include "ACEEnvCellActor.h"
#include "ACELandblockActor.h"
#include "ACERegionSceneryActor.h"
#include "ACERuntimeOptions.h"
#include "ACEScriptComponent.h"
#include "ACETypes.h"
#include "Async/TaskGraphInterfaces.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalFarLightsFlames.h"
#include "Personal/PersonalFarLightsHandoff.h"
#include "Personal/PersonalFarLightsNear.h"
#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalFarLightsTable.h"
#include "Personal/PersonalFarScenery.h"
#include "Personal/PersonalFog.h"
#include "Personal/PersonalSkyVisibility.h"
#include "Personal/PersonalWorldIndex.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "Scalability.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "Tests/ACETestDatDirectory.h"

namespace PersonalLightRange
{
	using namespace PersonalFarLights;
	using PersonalFarLightsTable::FKindValues;

	/**
	 * The picture: the game's view at 1920 x 1080 with a 90 degree field of view; a crop around the light in the middle. -LightRangeLarge: at
	 * 3440 x 1440 with 120 degrees, as the real views.
	 */
	int32 Crop = 192;
	int32 Wide = 1920, High = 1080;
	float FOV = 90.f;
	/** Meters before the cut for the near view (inside the handoff band's start), past it for the far one. */
	constexpr float NearMargin = 2.f, PastMargin = 5.f;
	/** A room light's near view: this far out from its opening. */
	constexpr float RoomNear = 40.f;
	constexpr int32 Warm = 450, Shots = 8, Between = 4;
	/**
	 * The scene's gain over the exposure the engine gives the capture: none. Checked with far lights of the same values on the row in the
	 * client (2026-12-22, ten kinds): theirs in the range are 1.03 times as bright, the client's own flames 0.91 times.
	 */
	constexpr float SceneExposure = 1.f;
	/** What the retail sky's night light is taken at: the client's nights, with the AC2 sky, are that much darker (its pictures without any light, 2026-12-22). */
	constexpr float NightShare = .18f;
	/**
	 * A clear night's sky and dark ground behind a light, as scene light before the tone curve: about 0.006 on the screen, as in the client's
	 * night views (0.004 to 0.0075). On pure black the curve swallows the faint part of a halo; on brighter ground the client's flames,
	 * which it adds in the display's own values, look stronger against a far light, which is light in the scene.
	 */
	constexpr float NightBehind = .013f;
	/** Frames until the anti-aliasing has gathered a still view. */
	int32 Settled = 10, FitSettled = 6;
	/** A run takes no more memory than this. */
	constexpr uint64 MostMemory = 9ull << 30;
	/** A halo is counted down to this level on the screen (the night behind it is at 0.004). */
	constexpr float HaloFloor = .0025f;
	/** Pictures of a still view that are averaged: eight bits show a faint halo only over several, each with its own dither. */
	constexpr int32 Still = 8, FitStill = 4;
	/** A room light is measured this far from its opening, which fills the crop, and carried from there to where the far rooms end. */
	constexpr float RoomFlux = 20.f;
	/** Frames of the handoff sequence, and how far past both ends of the band it goes, in meters. */
	constexpr int32 SequenceFrames = 20;
	constexpr float SequenceBeyond = 2.f;
	/** The client's window and view in gvbz's game mode, for the real places. */
	constexpr int32 ClientWide = 3440, ClientHigh = 1440;
	constexpr float ClientFOV = 120.f, ClientEye = 2.01f, ClientBehind = .5f;

	struct FTown { const TCHAR* Name; int32 X, Y; };
	constexpr FTown Towns[] = {{TEXT("Holtburg"), 0xA9, 0xB4}, {TEXT("Shoushi"), 0xDA, 0x55}, {TEXT("Yaraq"), 0x7D, 0x64}};

	/** Own settings for the run: the person's file is not touched, every option is at its default. */
	struct FOwnSettings
	{
		TGuardValue<FString> Path;
		FConfigFile File;
		FOwnSettings() : Path(GGameUserSettingsIni, FPaths::ProjectSavedDir() / TEXT("Automation") / TEXT("PersonalLightRange.ini"))
		{
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
		}
	};

	/** The client's light variables, put back at the end. */
	struct FClientVariables
	{
		IConsoleVariable* Budget = IConsoleManager::Get().FindConsoleVariable(TEXT("ace.FXLightBudget"));
		IConsoleVariable* Distance = IConsoleManager::Get().FindConsoleVariable(TEXT("ace.FXLightMaxDistance"));
		IConsoleVariable* Small = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MinScreenRadiusForLights"));
		/** The client's display gamma (ACERuntimeOptions::Apply): how a faint light on dark ground shows. */
		IConsoleVariable* Gamma = IConsoleManager::Get().FindConsoleVariable(TEXT("r.TonemapperGamma"));
		float GammaBefore = Gamma ? Gamma->GetFloat() : 0.f;
		int32 BudgetBefore = Budget ? Budget->GetInt() : 0;
		float DistanceBefore = Distance ? Distance->GetFloat() : 0.f, SmallBefore = Small ? Small->GetFloat() : 0.f;
		FClientVariables() { if (Gamma) Gamma->SetWithCurrentPriority(2.2f); }
		~FClientVariables()
		{
			if (Gamma) Gamma->SetWithCurrentPriority(GammaBefore);
			if (Budget) Budget->SetWithCurrentPriority(BudgetBefore);
			if (Distance) Distance->SetWithCurrentPriority(DistanceBefore);
			if (Small) Small->SetWithCurrentPriority(SmallBefore);
		}
	};

	/** A game world with a camera that stands where it is put. Never ticked: the far lights subsystem draws nothing of its own. */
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
		void Look(const FVector& Eye, const FRotator& Turn)
		{
			static_cast<AActor*>(Player)->SetActorLocation(Eye);
			Player->SetControlRotation(Turn);
			FMinimalViewInfo View;
			View.Location = Eye;
			View.Rotation = Turn;
			Player->PlayerCameraManager->SetCameraCachePOV(View);
		}
	};

	/**
	 * The capture: the picture as the game shows it (SCS_FinalColorLDR, 8 bits in display color), with the client's
	 * fixed exposure (SceneExposure) and its temporal anti-aliasing. Only this source gets the client's own pass for additive particles
	 * (ACERetailParticleView: they are composited after the tone mapping, in display color, and so after the anti-aliasing); a capture of
	 * linear light draws the client's flames far too dim. Read back as linear light (the display's colors made linear), as a screenshot
	 * of the client is measured.
	 */
	struct FCamera
	{
		UTextureRenderTarget2D* Target = nullptr;
		USceneCaptureComponent2D* Capture = nullptr;
		FCamera(AActor& Holder, int32 Width, int32 Height, float View, float Behind = NightBehind, float Exposure = SceneExposure)
		{
			Target = NewObject<UTextureRenderTarget2D>(&Holder);
			// The display's own values as they are, as in the client's window: into an sRGB target the client's pass would add its flames in linear light.
			Target->InitCustomFormat(Width, Height, PF_B8G8R8A8, true);
			// A plain target counts as linear light: with the window's gamma the scene is written for the display, as in the client.
			Target->TargetGamma = 2.2f;
			Capture = NewObject<USceneCaptureComponent2D>(&Holder);
			Capture->TextureTarget = Target;
			Capture->FOVAngle = View;
			Capture->CaptureSource = SCS_FinalColorLDR;
			Capture->bCaptureEveryFrame = false;
			Capture->bCaptureOnMovement = false;
			Capture->bAlwaysPersistRenderingState = true;
			FPostProcessSettings& Post = Capture->PostProcessSettings;
			Post.bOverride_AutoExposureMethod = true;
			Post.AutoExposureMethod = AEM_Manual;
			Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
			Post.AutoExposureApplyPhysicalCameraExposure = false;
			Post.bOverride_ColorOffset = true;
			Post.ColorOffset = FVector4(0., 0., 0., Behind);
			Post.bOverride_AutoExposureBias = true;
			Post.AutoExposureBias = 0.f;
			Post.bOverride_ColorGain = true;
			Post.ColorGain = FVector4(1., 1., 1., Exposure);
			Capture->RegisterComponent();
			// After it is registered: that sets every show flag back to the class's own.
			for (auto Off : {&FEngineShowFlags::SetMotionBlur, &FEngineShowFlags::SetFog, &FEngineShowFlags::SetAtmosphere, &FEngineShowFlags::SetDepthOfField})
				(Capture->ShowFlags.*Off)(false);
			for (auto On : {&FEngineShowFlags::SetTemporalAA, &FEngineShowFlags::SetAntiAliasing, &FEngineShowFlags::SetEyeAdaptation})
				(Capture->ShowFlags.*On)(true);
			// Off in every scene capture by default, and without it the client's own pass (ACERetailParticleView) does not run: its flames went
			// through the tone curve with the scene, and one of many pictures over each other lost its bright core (2026-12-22).
			Capture->ShowFlags.SetSeparateTranslucency(true);
		}
		/** The picture, or a part of it, after Settle frames of a view that starts anew (the anti-aliasing gathers over them); 0 goes on with the view as it is. */
		TArray<FLinearColor> Shot(UWorld& World, FIntRect Rect = FIntRect(0, 0, 0, 0), int32 Settle = Settled, int32 Mean = 1)
		{
			if (Mean > 1)
			{
				TArray<FLinearColor> Sum = Shot(World, Rect, Settle);
				for (int32 More = 1; More < Mean; ++More)
				{
					const TArray<FLinearColor> One = Shot(World, Rect, 0);
					for (int32 I = 0; I < Sum.Num() && I < One.Num(); ++I) Sum[I] += One[I];
				}
				for (FLinearColor& Pixel : Sum) Pixel *= 1.f / Mean;
				return Sum;
			}
			TArray<FColor> Colors;
			if (Settle > 0) Capture->bCameraCutThisFrame = true;
			for (int32 Pass = 0; Pass < FMath::Max(Settle, 1); ++Pass)
			{
				++GFrameCounter;
				World.SendAllEndOfFrameUpdates();
#if WITH_EDITOR
				if (Pass == 0 && GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
				{
					Capture->CaptureScene();
					GShaderCompilingManager->FinishAllCompilation();
					Capture->bCameraCutThisFrame = true;
				}
#endif
				Capture->CaptureScene();
			}
			FlushRenderingCommands();
			Target->GameThread_GetRenderTargetResource()->ReadPixels(Colors, FReadSurfaceDataFlags(RCM_UNorm), Rect);
			// The whole range is one frame of the engine: without this nothing the pictures used is given back until its end (13 GB, 2026-12-22).
			ENQUEUE_RENDER_COMMAND(PersonalLightRangeFrame)([](FRHICommandListImmediate& List)
			{
				GFrameNumberRenderThread++;
				List.EndFrame();
				List.ImmediateFlush(EImmediateFlushType::FlushRHIThreadFlushResources);
			});
			FlushRenderingCommands();
			TArray<FLinearColor> Pixels;
			Pixels.Reserve(Colors.Num());
			for (const FColor& Color : Colors) Pixels.Add(FLinearColor::FromSRGBColor(Color));
			return Pixels;
		}
	};

	/** Part of a pixel the light stands beside the picture's middle, which is the corner of four pixels. */
	float Beside = 0.f;
	FIntRect Middle() { return FIntRect(Wide / 2 - Crop / 2, High / 2 - Crop / 2, Wide / 2 + Crop / 2, High / 2 + Crop / 2); }
	float MetersAPixel(float Distance) { return 2.f * Distance * FMath::Tan(FMath::DegreesToRadians(FOV / 2.f)) / Wide; }

	bool SavePicture(const FString& Path, TConstArrayView<FLinearColor> Pixels, int32 Width, int32 Height)
	{
		TArray<FColor> Colors;
		Colors.Reserve(Pixels.Num());
		for (const FLinearColor& Pixel : Pixels) Colors.Add(FLinearColor(FMath::Max(Pixel.R, 0.f), FMath::Max(Pixel.G, 0.f), FMath::Max(Pixel.B, 0.f), 1.f).ToFColor(true));
		return Colors.Num() == Width * Height && FImageUtils::SaveImageByExtension(*Path, FImageView(Colors.GetData(), Width, Height));
	}

	AACERegionSceneryActor* SpawnObject(UWorld& World, UACEDatSubsystem& Dat, uint32 Setup, const FVector& PlaceMeters, const FQuat4f& Turn = FQuat4f::Identity)
	{
		Dat.GetOrBuildSetupMesh(Setup, 100.f, UACEDatSubsystem::ACEPlacementResting);
		const FTransform Frame(FACEPosition::AceQuatToUnreal(Turn.W, FVector(Turn.X, Turn.Y, Turn.Z)), FACEPosition::AceVectorToUnreal(PlaceMeters, 100.f));
		auto* Actor = World.SpawnActor<AACERegionSceneryActor>(AACERegionSceneryActor::StaticClass(), Frame);
		if (!Actor || !Actor->InitializeFromSetup(int32(Setup), 1.f, 100.f, false, false))
		{
			if (Actor) Actor->Destroy();
			return nullptr;
		}
		Actor->SetActorTransform(Frame);
		return Actor;
	}

	/** A landblock as the client loads it, with its rooms that have a way out (they carry the door lights). Returns the actors made. */
	TArray<AActor*> LoadBlock(UWorld& World, UACEDatSubsystem& Dat, int32 X, int32 Y, int32* OutRooms = nullptr, bool bRooms = true)
	{
		TArray<AActor*> Made;
		const uint32 Block = uint32(X) << 24 | uint32(Y) << 16;
		const FVector Origin = FACEPosition::AceVectorToUnreal(FVector(X * 192., Y * 192., 0.), 100.f);
		Dat.GetOrBuildLandblockMesh(Block, 100.f);
		auto* Land = World.SpawnActor<AACELandblockActor>();
		Made.Add(Land);
		Land->SetSkipNonBuildingScenery(false);
		if (!Land->LoadLandblock(int32(Block), 100.f)) return Made;
		for (int32 I = 0; I < 3000 && !Land->IsSceneryComplete(); ++I)
		{
			++GFrameCounter;
			Land->Tick(.016f);
			FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
			FPlatformProcess::Sleep(.001f);
		}
		FACEDatLandblockInfo Info;
		if (!bRooms || !Dat.LoadLandblockInfo(Block, Info)) return Made;
		for (uint32 I = 0; I < Info.NumCells; ++I)
		{
			const uint32 Id = Block | (0x100u + I);
			const FACEBuiltEnvCellMesh* Built = Dat.GetOrBuildEnvCellMesh(Id, 100.f);
			if (!Built || !Built->HasOutsidePortal()) continue;
			auto* Room = World.SpawnActor<AACEEnvCellActor>();
			Made.Add(Room);
			if (!Room->LoadEnvCell(int32(Id), Origin, 100.f)) continue;
			Room->SetEnvCellHiddenInGame(false);
			if (OutRooms) ++*OutRooms;
		}
		return Made;
	}

	TArray<UACEScriptComponent*> ScriptsOf(const UWorld* World)
	{
		TArray<UACEScriptComponent*> Found;
		for (TObjectIterator<UACEScriptComponent> It; It; ++It)
			if (It->GetWorld() == World && It->GetOwner() && It->IsRegistered()) Found.Add(*It);
		return Found;
	}

	/**
	 * The client's frames: the camera where it is, the near lights and doors reached from it, the scripts and the light pool ticked,
	 * and the game thread's queued work done, as a frame of the game does it (meshes and pictures built on worker threads come in there).
	 */
	void Frames(FGameWorld& F, const FVector& Eye, const FRotator& Turn, PersonalFarLightsNear::FReach& Reach, const FSettings& With, TConstArrayView<UACEScriptComponent*> Scripts, int32 Count)
	{
		auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
		for (int32 I = 0; I < Count; ++I)
		{
			++GFrameCounter;
			FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
			F.Look(Eye, Turn);
			Reach.Apply(*F.World, With.NearDistance, With.NearCount, With.DoorDistance, 100.f);
			for (UACEScriptComponent* Script : Scripts)
				if (IsValid(Script)) Script->TickComponent(1.f / 30.f, LEVELTICK_All, nullptr);
			if (Pool) Pool->RefreshLights(1.f / 30.f);
		}
	}

	/**
	 * A clear day's light at a time as the sky dome gives it (AACESkyDomeActor): the retail Clear forecast's keys around it. The fog with
	 * the far terrain drawn, its end four times as far (a clear forecast), within Max Fog Distance, in cm; the ambient light and the sun or moon.
	 */
	struct FSkyLight
	{
		float Start = 0.f, End = 0.f, Amount = 1.f, KeyStart = 200.f, KeyEnd = 900.f, Ambient = .2f, Direct = 0.f;
		FLinearColor FogColor = FLinearColor::Black, AmbientColor = FLinearColor::White, DirectColor = FLinearColor::White;
		FVector Toward = FVector::UpVector;
		bool bFound = false;
	};
	FSkyLight SkyAt(UACEDatSubsystem& Dat, float Day)
	{
		FSkyLight Light;
		const FACEDatRegionSky* Sky = Dat.GetRegionSkyInfo();
		const FACEDatSkyDayGroup* Clear = Sky ? Sky->DayGroups.FindByPredicate([](const FACEDatSkyDayGroup& Group) { return Group.DayName == TEXT("Clear"); }) : nullptr;
		if (Clear && !Clear->TimesOfDay.IsEmpty())
		{
			// The last key at or before the time (the day wraps) and the next one.
			const TArray<FACEDatSkyTimeOfDay>& Keys = Clear->TimesOfDay;
			int32 A = Keys.Num() - 1;
			for (int32 I = 0; I < Keys.Num(); ++I) if (Keys[I].Begin <= Day) A = I;
			const int32 B = (A + 1) % Keys.Num();
			const float From = Keys[A].Begin <= Day ? Keys[A].Begin : Keys[A].Begin - 1.f, To = Keys[B].Begin > From ? Keys[B].Begin : Keys[B].Begin + 1.f;
			const float Alpha = To > From ? FMath::Clamp((Day - From) / (To - From), 0.f, 1.f) : 0.f;
			auto Color = [Alpha](uint32 One, uint32 Two)
			{
				auto Channel = [=](uint32 Shift) { return FMath::Lerp(float((One >> Shift) & 255), float((Two >> Shift) & 255), Alpha) / 255.f; };
				return FLinearColor(Channel(16), Channel(8), Channel(0));
			};
			Light.KeyStart = FMath::Lerp(Keys[A].MinWorldFog, Keys[B].MinWorldFog, Alpha);
			Light.KeyEnd = FMath::Lerp(Keys[A].MaxWorldFog, Keys[B].MaxWorldFog, Alpha);
			Light.FogColor = Color(Keys[A].WorldFogColor, Keys[B].WorldFogColor);
			Light.AmbientColor = Color(Keys[A].AmbColor, Keys[B].AmbColor);
			Light.DirectColor = Color(Keys[A].DirColor, Keys[B].DirColor);
			Light.Ambient = FMath::Max(.2f, FMath::Lerp(Keys[A].AmbBright, Keys[B].AmbBright, Alpha));
			Light.Direct = FMath::Lerp(Keys[A].DirBright, Keys[B].DirBright, Alpha);
			const float Heading = FMath::DegreesToRadians(FMath::Lerp(Keys[A].DirHeading, Keys[B].DirHeading, Alpha)), Pitch = FMath::DegreesToRadians(FMath::Lerp(Keys[A].DirPitch, Keys[B].DirPitch, Alpha));
			Light.Toward = FACEPosition::AceVectorToUnreal(FVector(FMath::Cos(Pitch) * FMath::Sin(Heading), FMath::Cos(Pitch) * FMath::Cos(Heading), FMath::Sin(Pitch)), 1.f).GetSafeNormal();
			Light.bFound = true;
		}
		float End = Light.KeyEnd * 4.f;
		if (PersonalFog::IsLimited()) End = FMath::Min(End, PersonalFog::MaxLandblocks() * PersonalFog::BlockMeters);
		Light.End = End * 100.f;
		Light.Start = FMath::Clamp(Light.KeyStart * 100.f, 0.f, Light.End - 1.f);
		Light.Amount = PersonalFog::IsLimited() ? PersonalFog::LimitedFogAmount : 1.f;
		return Light;
	}
	/**
	 * That light on what is drawn. bBare: no light on objects and ground but the lamps', and black fog, so that a picture has nothing in it
	 * but the light and what shines of its own (a lantern's glass); rooms keep their own ambient light.
	 */
	void Shine(UACEDatSubsystem& Dat, UDirectionalLightComponent& Sun, const FSkyLight& Light, bool bBare)
	{
		const bool bNight = Light.Direct < .4f;
		const float Share = bNight ? NightShare : 1.f, Object = (Light.Ambient + FMath::Abs(Light.Direct) * .2f) * Share;
		Dat.SetInteriorAmbient(Light.AmbientColor * Object);
		Dat.SetWorldEmissiveScale(Light.Ambient, Light.Ambient, bBare ? FLinearColor::Black : Light.AmbientColor * Share);
		Dat.SetWorldDistanceFogEnabled(true);
		Dat.SetWorldDistanceFog(Light.Start, Light.End, bBare ? FLinearColor::Black : Light.FogColor, Light.Amount);
		Sun.SetVisibility(!bBare && Light.Direct > 0.f);
		// As with the AC2 sky (FACELegionsSkyRenderer::FLighting::SunIntensity), which gvbz has on.
		Sun.SetIntensity(FMath::Max(Light.Direct, 0.f) * 4.f * Share);
		Sun.SetLightColor(Light.DirectColor);
		FVector Way = -Light.Toward;
		if (Way.Z > -.35f) { Way.Z = -.42f; Way.Normalize(); }
		Sun.SetWorldRotation(Way.Rotation());
	}

	FString Hex(const FLinearColor& Color) { const FColor C = PersonalFarLightsFlames::FullLevel(Color).ToFColor(true); return FString::Printf(TEXT("%02X%02X%02X"), C.R, C.G, C.B); }

	/** A sprite made with every value at 1 (Build with no table), with a kind's values: as Build has them. */
	FSprite Valued(FSprite Sprite, const FKindValues& Own)
	{
		Sprite.Width *= Own.Size;
		Sprite.Height *= Own.Size * Own.Height;
		Sprite.Radius *= Own.Size;
		Sprite.Brightness *= Own.Strength;
		Sprite.CoreStrength = Own.CoreStrength;
		Sprite.CoreSize = Own.CoreSize;
		Sprite.HaloStrength = Own.HaloStrength;
		Sprite.HaloSize = Own.HaloSize;
		Sprite.bTwinkle = Own.bTwinkle;
		Sprite.Color = PersonalFarLightsTable::Tinted(Sprite.Color, Own.Tint);
		if (Sprite.Kind == EKind::Flame) Sprite.Place.Z += Own.Lift;
		return Sprite;
	}

	/** The group a kind is counted in. */
	FString GroupOf(const FKindInfo& Kind)
	{
		return Kind.bRoom ? TEXT("room lights") : !Kind.bFlame ? TEXT("lights with no flame") : Kind.bFixture ? TEXT("lamps and torches with his fixture light") : Kind.bEffect ? TEXT("effect flames")
			: Kind.Height >= 3.f ? TEXT("fires") : TEXT("other lamps");
	}

	/**
	 * A far light in its own terms: the strength in the middle and the radius of its core and of its halo, and how much higher than wide its
	 * core is against the flame's own. What a fit moves, as logarithms; the kind's values come from it.
	 */
	struct FLook
	{
		static constexpr int32 Num = 5;
		double V[Num] = {};
		double Core() const { return FMath::Exp(V[0]); }
		double CoreRadius() const { return FMath::Exp(V[1]); }
		double Halo() const { return FMath::Exp(V[2]); }
		double HaloRadius() const { return FMath::Exp(V[3]); }
		double Height() const { return FMath::Exp(V[4]); }
	};
	/** Under this strength a part is left out: it would not show. */
	constexpr double NoPart = 2.e-3;
	/** The kind's values for a look: Base is its sprite with every value at 1. Within the table's ranges. */
	FKindValues ValuesOf(const FLook& Look, const FSprite& Base, const FLinearColor& Tint)
	{
		using namespace PersonalFarLightsTable;
		FKindValues Own;
		const double Bright = FMath::Max(Base.Brightness, 1.e-4f), Core = Look.Core() < NoPart ? 0. : Look.Core(), Halo = Look.Halo() < NoPart ? 0. : Look.Halo();
		// The core four times the kind's strength (StartCore), where that leaves both parts within their ranges.
		double Strength = FMath::Max3(Core / Bright / StartCore, Halo / Bright / PartStrengthHigh, Core / Bright / CoreStrengthHigh);
		Strength = FMath::Clamp(Strength, 1.e-4, double(StrengthHigh));
		Own.Strength = float(Strength);
		Own.CoreStrength = float(FMath::Min(Core / Bright / Strength, double(CoreStrengthHigh)));
		Own.HaloStrength = float(FMath::Min(Halo / Bright / Strength, double(PartStrengthHigh)));
		// The size is the halo's; the core's own is what is left.
		const double Size = FMath::Clamp(Look.HaloRadius() / Base.Radius, double(SizeLow), double(SizeHigh));
		Own.Size = float(Size);
		Own.HaloSize = float(FMath::Clamp(Look.HaloRadius() / (Base.Radius * Size), double(KindHaloSizeLow), double(HaloSizeHigh)));
		Own.CoreSize = float(FMath::Clamp(Look.CoreRadius() / (Base.Radius * CoreShare * Size), double(CoreSizeLow), double(CoreSizeHigh)));
		Own.Height = Base.Kind == EKind::Flame ? float(FMath::Clamp(Look.Height(), double(HeightLow), double(HeightHigh))) : 1.f;
		Own.Tint = Tint;
		return Own;
	}

	/** The run's changed values; the lines for the header. */
	TArray<FString> ApplySet(const FString& Set)
	{
		TArray<FString> Done, Parts;
		Set.ParseIntoArray(Parts, TEXT(";"));
		for (FString Part : Parts)
		{
			Part.TrimStartAndEndInline();
			FString Name, Value;
			if (!Part.Split(TEXT("="), &Name, &Value)) continue;
			if (Name.StartsWith(TEXT("kind:")))
			{
				TArray<FString> Bits;
				Name.ParseIntoArray(Bits, TEXT(":"));
				if (Bits.Num() != 3) continue;
				const bool bRoom = Bits[1].EndsWith(TEXT("r"));
				const uint32 Setup = FParse::HexNumber(*Bits[1].LeftChop(bRoom ? 1 : 0));
				const PersonalFarLightsTable::FTablePtr Table = PersonalFarLightsTable::Current();
				FKindValues Values = Table ? Table->Of(Setup, bRoom) : FKindValues();
				const float V = FCString::Atof(*Value);
				const FString& Field = Bits[2];
				if (Field == TEXT("Strength")) Values.Strength = V;
				else if (Field == TEXT("Size")) Values.Size = V;
				else if (Field == TEXT("Height")) Values.Height = V;
				else if (Field == TEXT("CoreStrength")) Values.CoreStrength = V;
				else if (Field == TEXT("CoreSize")) Values.CoreSize = V;
				else if (Field == TEXT("HaloStrength")) Values.HaloStrength = V;
				else if (Field == TEXT("HaloSize")) Values.HaloSize = V;
				else continue;
				PersonalFarLightsTable::SetKind(Setup, bRoom, Values);
				Done.Add(Part);
			}
			else if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Name))
			{
				Variable->Set(*Value, ECVF_SetByConsole);
				Done.Add(Part);
			}
		}
		return Done;
	}
}

TArray<PersonalLightRange::FPlanned> PersonalLightRange::Plan(const FIndex& Index, int32 RoomLights)
{
	using ESource = PersonalWorldIndex::ESource;
	TArray<FPlanned> Out;
	const int32 Set = RoomLights >= 2 ? 1 : 0;
	for (int32 K = 0; K < Index.Kinds.Num(); ++K)
	{
		FPlanned& Planned = Out.AddDefaulted_GetRef();
		Planned.Kind = K;
		if (Index.Kinds[K].bRoom)
		{
			// Of the upright openings it lights the one in the middle by how much light it gets.
			TArray<int32> Lit;
			for (int32 I = 0; I < Index.Openings.Num(); ++I)
				if (Index.OpeningKind[Set].IsValidIndex(I) && Index.OpeningKind[Set][I] == K && Index.Openings[I].Lit[Set].Brightness > 0.f
					&& FVector2f(Index.Openings[I].Normal.X, Index.Openings[I].Normal.Y).Size() > .5f)
					Lit.Add(I);
			Lit.StableSort([&](int32 A, int32 B) { return Index.Openings[A].Lit[Set].Brightness < Index.Openings[B].Lit[Set].Brightness; });
			if (!Lit.IsEmpty()) Planned.Item = Lit[Lit.Num() / 2];
			Planned.Host = Planned.Item != INDEX_NONE ? EHost::Room : EHost::None;
			if (Planned.Host == EHost::None) Planned.Reason = TEXT("no upright opening is lit by it with these Room Lights");
			continue;
		}
		for (int32 I = 0; I < Index.Lights.Num() && Planned.Item == INDEX_NONE; ++I)
			if (Index.Kind.IsValidIndex(I) && Index.Kind[I] == K && Index.Lights[I].Source < ESource::OpenRoom && !(Index.Inside.IsValidIndex(I) && Index.Inside[I])
				&& !(Index.Beside.IsValidIndex(I) && Index.Beside[I]))
				Planned.Item = I;
		Planned.Host = Planned.Item != INDEX_NONE ? EHost::Object : EHost::None;
		if (Planned.Host == EHost::None) Planned.Reason = TEXT("all its lights stand in rooms, or with a flame whose far light is theirs too");
	}
	return Out;
}

PersonalLightRange::FSeen PersonalLightRange::Measure(TConstArrayView<FLinearColor> Pixels, int32 Width, float InMetersAPixel, TConstArrayView<FLinearColor> Background)
{
	FSeen Seen;
	const int32 Height = Width > 0 ? Pixels.Num() / Width : 0;
	if (Height == 0) return Seen;
	const bool bBehind = Background.Num() == Pixels.Num();
	TArray<float> Levels;
	Levels.Reserve(Pixels.Num());
	FLinearColor Light = FLinearColor::Black;
	for (int32 I = 0; I < Pixels.Num(); ++I)
	{
		const FLinearColor C = bBehind ? Pixels[I] - Background[I] : Pixels[I];
		Levels.Add(FMath::Max3(C.R, C.G, C.B));
		Seen.Sum += (double(C.R) + C.G + C.B) / 3.;
		Light += FLinearColor(C.R, C.G, C.B, 0.f);
	}
	TArray<float> Sorted = Levels;
	Sorted.Sort([](float A, float B) { return A > B; });
	for (int32 I = 0; I < 5 && I < Sorted.Num(); ++I) Seen.Peak += FMath::Max(Sorted[I], 0.f) / 5.f;
	{
		// The light within CloseBy pixels of the middle: a light of a pixel or two in a wide dark picture.
		constexpr int32 CloseBy = 8;
		for (int32 Y = FMath::Max(Height / 2 - CloseBy, 0); Y < FMath::Min(Height / 2 + CloseBy, Height); ++Y)
			for (int32 X = FMath::Max(Width / 2 - CloseBy, 0); X < FMath::Min(Width / 2 + CloseBy, Width); ++X)
			{
				const int32 I = Y * Width + X;
				const FLinearColor C = bBehind ? Pixels[I] - Background[I] : Pixels[I];
				Seen.Close += (double(C.R) + C.G + C.B) / 3.;
				Seen.CloseColor += FLinearColor(C.R, C.G, C.B, 0.f);
			}
		Seen.CloseColor = FLinearColor(FMath::Max(Seen.CloseColor.R, 0.f), FMath::Max(Seen.CloseColor.G, 0.f), FMath::Max(Seen.CloseColor.B, 0.f), 0.f);
	}
	Seen.Color = FLinearColor(FMath::Max(Light.R, 0.f), FMath::Max(Light.G, 0.f), FMath::Max(Light.B, 0.f), 0.f);
	if (Seen.Peak <= 1.e-5f) return Seen;
	// Between the pixels' middles, in quarters.
	constexpr int32 Fine = 4;
	// A thirtieth of the peak, and no less than what shows at all on a dim night: for both lights the same.
	const float Faint = FMath::Max(Seen.Peak / 30.f, HaloFloor);
	int64 Half = 0, Tenth = 0, Thirtieth = 0, Halo = 0;
	double HaloSum = 0., Weight = 0., SumX = 0., SumY = 0., SumXX = 0., SumYY = 0.;
	for (int32 Y = 0; Y < (Height - 1) * Fine; ++Y)
		for (int32 X = 0; X < (Width - 1) * Fine; ++X)
		{
			const int32 PX = X / Fine, PY = Y / Fine;
			const float FX = float(X % Fine) / Fine, FY = float(Y % Fine) / Fine;
			const float* Row = &Levels[PY * Width + PX];
			const float L = FMath::Lerp(FMath::Lerp(Row[0], Row[1], FX), FMath::Lerp(Row[Width], Row[Width + 1], FX), FY);
			if (L < Faint) continue;
			++Thirtieth;
			Tenth += L >= .1f * Seen.Peak;
			if (L < .5f * Seen.Peak)
			{
				++Halo;
				HaloSum += L;
				continue;
			}
			++Half;
			const double AX = PX + FX + .5 - .5 * Width, AY = .5 * Height - (PY + FY + .5);
			Weight += 1.;
			SumX += AX;
			SumY += AY;
			SumXX += AX * AX;
			SumYY += AY * AY;
		}
	auto Radius = [&](int64 N) { return float(FMath::Sqrt(double(N) / (Fine * Fine) / UE_PI)) * InMetersAPixel; };
	Seen.Half = Radius(Half);
	Seen.Tenth = Radius(Tenth);
	Seen.Thirtieth = Radius(Thirtieth);
	Seen.HaloLevel = Halo > 0 ? float(HaloSum / Halo) : 0.f;
	if (Weight > 0.)
	{
		Seen.Side = float(SumX / Weight) * InMetersAPixel;
		Seen.Up = float(SumY / Weight) * InMetersAPixel;
		const double SpreadX = SumXX / Weight - FMath::Square(SumX / Weight), SpreadY = SumYY / Weight - FMath::Square(SumY / Weight);
		// A pixel's own spread keeps the share of a single dot at 1.
		Seen.Tall = float(FMath::Sqrt((FMath::Max(SpreadY, 0.) + .08) / (FMath::Max(SpreadX, 0.) + .08)));
	}
	return Seen;
}

PersonalLightRange::FOptions PersonalLightRange::OptionsFromCommandLine()
{
	FOptions Options;
	const TCHAR* Line = FCommandLine::Get();
	FParse::Value(Line, TEXT("-LightRangeOut="), Options.Out);
	FParse::Value(Line, TEXT("-LightRangeCommit="), Options.Commit);
	FParse::Value(Line, TEXT("-LightRangeSet="), Options.Set, false);
	int32 First = 0;
	if (FParse::Value(Line, TEXT("-LightRangeKinds="), First))
		for (int32 I = 0; I < First; ++I) Options.Only.Add(I);
	Options.bTowns = !FParse::Param(Line, TEXT("LightRangeNoTowns"));
	Options.bFit = FParse::Param(Line, TEXT("LightRangeFit"));
	FParse::Value(Line, TEXT("-LightRangeBehind="), Options.Behind);
	FParse::Value(Line, TEXT("-LightRangeExposure="), Options.Exposure);
	Options.bSequence = FParse::Param(Line, TEXT("LightRangeSequence"));
	const bool bLarge = FParse::Param(Line, TEXT("LightRangeLarge"));
	Wide = bLarge ? ClientWide : 1920;
	High = bLarge ? ClientHigh : 1080;
	// The kinds at the window's scale, for which their values are fitted: a lamp of a pixel or two looks different in a coarser picture.
	if (bLarge) FOV = ClientFOV;
	else Options.View = FOptions::WindowView;
	FParse::Value(Line, TEXT("-LightRangeView="), Options.View);
	FParse::Value(Line, TEXT("-LightRangeSettled="), Settled);
	FParse::Value(Line, TEXT("-LightRangeBeside="), Beside);
	FString Part, Left, Right, Places;
	if (FParse::Value(Line, TEXT("-LightRangePart="), Part) && Part.Split(TEXT("/"), &Left, &Right))
	{
		Options.Parts = FMath::Max(FCString::Atoi(*Right), 1);
		Options.Part = FMath::Clamp(FCString::Atoi(*Left), 0, Options.Parts - 1);
	}
	FParse::Value(Line, TEXT("-LightRangePlacesFrom="), Options.PlacesFrom, false);
	if (FParse::Value(Line, TEXT("-LightRangePlaces="), Places, false))
	{
		TArray<FString> Setups;
		Places.ParseIntoArray(Setups, TEXT(","));
		for (const FString& Setup : Setups) Options.Places.Add(FParse::HexNumber(*Setup));
		Options.bTowns = false;
	}
	FString Few;
	if (FParse::Value(Line, TEXT("-LightRangeSetups="), Few, false))
	{
		TArray<FString> Setups;
		Few.ParseIntoArray(Setups, TEXT(","));
		// A room kind's with an r after it.
		for (const FString& Setup : Setups) Options.Setups.Add(FParse::HexNumber(*Setup.Left(8)) | (Setup.EndsWith(TEXT("r")) ? 0x80000000u : 0u));
		Options.bTowns = false;
	}
	FString Probe;
	if (FParse::Value(Line, TEXT("-LightRangeProbe="), Probe, false))
	{
		TArray<FString> Setups;
		Probe.ParseIntoArray(Setups, TEXT(","));
		for (const FString& Setup : Setups) Options.Probe.Add(FParse::HexNumber(*Setup));
		Options.bTowns = false;
	}
	return Options;
}

bool PersonalLightRange::Run(FAutomationTestBase& Test, const FOptions& Options)
{
	using namespace PersonalFarLightsTable;
	const double Started = FPlatformTime::Seconds();
	auto Note = [&](const FString& Text) { Test.AddInfo(TEXT("LIGHTRANGE ") + Text); UE_LOG(LogTemp, Display, TEXT("LIGHTRANGE %s"), *Text); };
	if (!FApp::CanEverRender())
	{
		Test.AddError(TEXT("The light range needs a renderer (-RenderOffscreen)"));
		return false;
	}
	IFileManager::Get().MakeDirectory(*(Options.Out / TEXT("crops")), true);
	IFileManager::Get().MakeDirectory(*(Options.Out / TEXT("towns")), true);

	// The run's own options file, the far lights' values and table put back at the end, Cinematic for the run.
	const FOwnSettings Own;
	const FClientVariables Client;
	const TGuardValue<float> OwnView(FOV, Options.View > 0.f ? Options.View : FOV);
	TArray<TPair<IConsoleVariable*, FString>> Before;
	for (const TCHAR* Name : GlobalNames())
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*(FString(TEXT("personal.FarLights.")) + Name))) Before.Emplace(Variable, Variable->GetString());
	const FTablePtr TableBefore = Current();
	const Scalability::FQualityLevels QualityBefore = Scalability::GetQualityLevels();
	ON_SCOPE_EXIT
	{
		for (const auto& Pair : Before) Pair.Key->Set(*Pair.Value, ECVF_SetByConsole);
		if (TableBefore) Replace(FTable(*TableBefore));
		Scalability::SetQualityLevels(QualityBefore, true);
	};
	Scalability::FQualityLevels Cinematic;
	Cinematic.SetFromSingleQualityLevel(4);
	Scalability::SetQualityLevels(Cinematic, true);
	if (!Test.TestTrue(TEXT("The client's FarLights.json reads"), Load(FilePath()))) return false;
	if (IConsoleVariable* Twinkle = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.Twinkle"))) Twinkle->Set(TEXT("0"), ECVF_SetByConsole);
	const TArray<FString> Changed = ApplySet(Options.Set);

	// The lights as the game reads them.
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!Test.TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	TArray<PersonalFarLightsReach::FLightWay> Ways;
	TArray<PersonalFarLightsReach::FOpening> Openings;
	PersonalWorldIndex::FIndex Pack;
	if (!Test.TestTrue(TEXT("The lights are read"), PersonalFarLightsReach::Run(Cell, Portal, Ways, nullptr, nullptr, &Openings) && PersonalWorldIndex::Build(Cell, Portal, Pack))) return false;
	const TMap<uint64, FFact> Facts = FactsOf(Ways);
	FIndex Index;
	MakeIndex(MoveTemp(Pack.Lights), &Facts, Index, MoveTemp(Openings), Ways);
	const int32 Started_ = Fill(Index);
	const FSettings With = Settings();
	// Where room lights come in: the far rooms' end at their outermost ring, as the subsystem sets it with the far rooms on.
	const float RoomsEnd = PersonalFarScenery::FadeRadius(PersonalFarScenery::InteriorRings, BlockMeters);
	// One landblock at a time, its openings always made; their fade is the game's (RoomsEnd) and is set on the sprite below.
	FRules Each = Rules(With);
	Each.Reach = 0;
	Each.RoomsEnd = 1.f;
	// Every value at 1: the kind's own go on top (Valued), so a kind that is switched off has its near light in the table too.
	FRules Plainly = Each;
	Plainly.Table = nullptr;
	const TArray<FPlanned> Planned = Plan(Index, Each.RoomLights);
	TArray<int32> Only = Options.Only;
	for (const FPlanned& P : Planned)
		if ((Options.Probe.Contains(Index.Kinds[P.Kind].Setup) && !Index.Kinds[P.Kind].bRoom) || Options.Setups.Contains(Index.Kinds[P.Kind].Setup | (Index.Kinds[P.Kind].bRoom ? 0x80000000u : 0u))) Only.Add(P.Kind);
	if (Options.bSample)
	{
		// Kinds the game draws: not switched off (strength 0) in the table.
		auto Drawn_ = [&](const FPlanned& P) { const FKindInfo& K = Index.Kinds[P.Kind]; return !Current() || Current()->Of(K.Setup, K.bRoom).Strength > 0.f; };
		auto First = [&](TFunctionRef<bool(const FPlanned&)> Is) { const FPlanned* P = Planned.FindByPredicate([&](const FPlanned& Q) { return Drawn_(Q) && Is(Q); }); return P ? P->Kind : INDEX_NONE; };
		Only = {First([&](const FPlanned& P) { return P.Host == EHost::Object && Index.Kinds[P.Kind].bFlame; }),
			First([&](const FPlanned& P) { return P.Host == EHost::Object && !Index.Kinds[P.Kind].bFlame; }),
			First([&](const FPlanned& P) { return P.Host == EHost::Room; })};
	}
	const FTablePtr Table = Current();
	const FUntuned Untuned = PersonalFarLightsTable::Untuned();

	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!Test.TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(Directory))) return false;
	const FSkyLight Fog = SkyAt(*Dat, 0.f);

	UMaterial* Material = LoadObject<UMaterial>(nullptr, MaterialPath);
	if (!Test.TestNotNull(TEXT("The far lights' material file loads"), Material)) return false;
	auto* Holder = F.World->SpawnActor<AActor>();
	auto* Instance = UMaterialInstanceDynamic::Create(Material, Holder);
	const float ObjectsEnd = WallsEnd(Each.Reach > 0 ? Each.Reach : 8);
	SetParameters(*Instance, With, 1.f, 100.f, ObjectsEnd);
	auto* Lights = NewObject<UProceduralMeshComponent>(Holder);
	Holder->SetRootComponent(Lights);
	Lights->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lights->SetCastShadow(false);
	Lights->bNeverDistanceCull = true;
	Lights->SetBoundsScale(64.f);
	Lights->RegisterComponent();
	// Flat ground under the objects, 4 km across, as on the sand: it takes the client's lamps' light and hides what is below it.
	auto* Ground = NewObject<UProceduralMeshComponent>(Holder);
	Ground->RegisterComponent();
	{
		const double R = 200000.;
		Ground->CreateMeshSection(0, {{-R, -R, 0.}, {R, -R, 0.}, {R, R, 0.}, {-R, R, 0.}}, {0, 2, 1, 0, 3, 2}, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		Ground->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));
	}
	auto* Sun = NewObject<UDirectionalLightComponent>(Holder);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetCastShadows(false);
	Sun->RegisterComponent();
	Shine(*Dat, *Sun, Fog, Options.Places.IsEmpty());
	FCamera Camera(*Holder, Wide, High, FOV, Options.Behind >= 0.f ? Options.Behind : NightBehind, Options.Exposure > 0.f ? Options.Exposure : SceneExposure);
	PersonalFarLightsNear::FReach Reach;
	ON_SCOPE_EXIT { Reach.Release(); };
	FACEDatTextureResolver Textures(&Portal, nullptr);

	// The objects of the kinds before are given back now and then; a run that takes too much all the same stops, before the computer runs out.
	const TStrongObjectPtr<UMaterialInstanceDynamic> KeepInstance(Instance);
	const TStrongObjectPtr<UMaterial> KeepMaterial(Material);
	int32 SinceTidy = 0;
	auto Tidy = [&]()
	{
		if (++SinceTidy < 6) return;
		SinceTidy = 0;
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		FlushRenderingCommands();
		const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
		UE_LOG(LogTemp, Display, TEXT("LIGHTRANGE memory: %.1f GB used by this run, %.1f GB free"), Memory.UsedPhysical / 1073741824., Memory.AvailablePhysical / 1073741824.);
		if (Memory.UsedPhysical > MostMemory) UE_LOG(LogTemp, Fatal, TEXT("LIGHTRANGE stopped: over its memory limit"));
	};

	if (!Options.Places.IsEmpty())
	{
		// Each kind at a real place, as the client shows it there: its landblock and the eight around it, from a point of the ground where a
		// character can stand, NearAt from the light, the camera at its eyes and level. Of the ways to look at the first places the one that
		// shows most of the client's light. The same views in the client (the @teleloc line) are compared by Compare-LightRangeClient.py.
		Ground->SetVisibility(false);
		FCamera Client_(*Holder, ClientWide, ClientHigh, ClientFOV, 0.f);
		FString Out = TEXT("setup\tname\tteleloc_near\tteleloc_past\tnear_m\tpast_m\tlight_x\tlight_y\tpast_x\tpast_y\tcut_m\tway\tseen\n");
		constexpr int32 Tried = 14, Ways_ = 16;
		// Of the light what is seen from both points: this much is a clear view, and the search ends.
		constexpr double Clear_ = .85;
		Client_.Capture->SetWorldLocationAndRotation(FVector(0., 0., 500000.), FRotator::ZeroRotator);
		const TArray<FLinearColor> Empty_ = Client_.Shot(*F.World, FIntRect(0, 0, Crop, Crop));
		// Other places than the last time, for kinds whose place turned out badly in the client.
		int32 Skip = 0;
		FParse::Value(FCommandLine::Get(), TEXT("-LightRangePlacesSkip="), Skip);
		TArray<FString> FixedRows;
		if (!Options.PlacesFrom.IsEmpty()) Test.TestTrue(TEXT("The places of the earlier run read"), FFileHelper::LoadFileToStringArray(FixedRows, *Options.PlacesFrom));
		for (const uint32 Setup : Options.Places)
		{
			Tidy();
			const int32 K = Index.Kinds.IndexOfByPredicate([&](const FKindInfo& Kind) { return Kind.Setup == Setup && !Kind.bRoom; });
			if (K == INDEX_NONE) continue;
			const FKindInfo& Kind = Index.Kinds[K];
			TArray<int32> At;
			for (int32 I = 0; I < Index.Lights.Num(); ++I)
				if (Index.Kind[I] == K && Index.Lights[I].Source < PersonalWorldIndex::ESource::OpenRoom && !Index.Inside[I]) At.Add(I);
			// The places of an earlier run (its real_places.tsv): the same light and way again, so that runs can be compared.
			int32 FixedTurn = INDEX_NONE;
			for (const FString& Row : FixedRows)
			{
				TArray<FString> Cells;
				Row.ParseIntoArray(Cells, TEXT("\t"), false);
				TArray<FString> Bits;
				if (Cells.Num() < 13 || FParse::HexNumber(*Cells[0]) != Setup) continue;
				Cells[2].ParseIntoArray(Bits, TEXT(" "));
				if (Bits.Num() < 4) continue;
				// Where the character stood: the light and the way that lead there. (The near point's distance: its column less the camera's step back.)
				const uint32 Cell_ = FParse::HexNumber(*Bits[1].RightChop(2));
				const FVector2D Stood((Cell_ >> 24) * double(BlockMeters) + FCString::Atod(*Bits[2]), ((Cell_ >> 16) & 0xFF) * double(BlockMeters) + FCString::Atod(*Bits[3]));
				const double Away = FCString::Atod(*Cells[4]) - ClientBehind;
				for (const int32 I : At)
				{
					const uint16 Landblock = Index.Lights[I].Landblock;
					const FVector2D Light((Landblock >> 8) * double(BlockMeters) + (Index.FlameOf[I] != INDEX_NONE ? Index.Flames[Index.FlameOf[I]].Core.X : Index.Lights[I].Place.X),
						(Landblock & 0xFF) * double(BlockMeters) + (Index.FlameOf[I] != INDEX_NONE ? Index.Flames[Index.FlameOf[I]].Core.Y : Index.Lights[I].Place.Y));
					for (int32 W = 0; W < Ways_ && FixedTurn == INDEX_NONE; ++W)
						if (FVector2D::Distance(Light - FVector2D(FMath::Cos(W * UE_TWO_PI / Ways_), FMath::Sin(W * UE_TWO_PI / Ways_)) * Away, Stood) < .1)
						{
							FixedTurn = W;
							At = {I};
						}
					if (FixedTurn != INDEX_NONE) break;
				}
			}
			struct FBest { double Seen = 0.; FVector2D Way; int32 Light = INDEX_NONE; FString Near, Past; float NearAway = 0.f, PastAway = 0.f; FIntPoint NearPixel, PastPixel; } Best;
			// Two passes over the places: the ways tried on a small picture, then the best one drawn.
			for (int32 T = 0; T < Tried && T < At.Num() && Best.Seen < Clear_; ++T)
			{
				const int32 I = At[(T * At.Num() / FMath::Min(Tried, At.Num()) + Skip) % At.Num()];
				const uint16 Landblock = Index.Lights[I].Landblock;
				const FIntPoint Block(Landblock >> 8, Landblock & 0xFF);
				const FVector Corner(Block.X * double(BlockMeters), Block.Y * double(BlockMeters), 0.);
				const PersonalFarLightsFlames::FFlame* Flame = Index.FlameOf[I] != INDEX_NONE ? &Index.Flames[Index.FlameOf[I]] : nullptr;
				const FVector Light = Corner + FVector(Flame ? Flame->Core : Index.Lights[I].Place);
				TArray<FSprite> Around;
				Build(Index, Block, Each, Around);
				// Over or under the flame's own middle by the kind's lift.
				const FSprite* Theirs = Around.FindByPredicate([&](const FSprite& S) { return FVector::Dist2D(S.Place, Light) < .01 && FMath::Abs(S.Place.Z - Light.Z) < (S.Kind == EKind::Flame ? PersonalFarLightsTable::LiftHigh + .01 : .01); });
				const float Cut = Theirs && Theirs->bHandoff ? Theirs->Cut : PersonalFarLightsFlames::DefaultReach;
				const float NearAway = FMath::Max(Cut - With.HandoffBand - NearMargin, 5.f), PastAway = Cut + PastMargin;
				TArray<AActor*> Made;
				for (int32 X = FMath::Max(Block.X - 1, 0); X <= FMath::Min(Block.X + 1, 254); ++X)
					for (int32 Y = FMath::Max(Block.Y - 1, 0); Y <= FMath::Min(Block.Y + 1, 254); ++Y) Made.Append(LoadBlock(*F.World, *Dat, X, Y));
				const TArray<UACEScriptComponent*> Scripts = ScriptsOf(F.World);
				// The far lights of the nine landblocks: the client's comparison (personal.FarLights.Only) switches all of them, and all near flames.
				TArray<FSprite> Nine;
				FRules Wider = Each;
				Wider.Reach = 1;
				Build(Index, Block, Wider, Nine);
				Nine.RemoveAll([](const FSprite& S) { return !S.bHandoff; });
				if (Theirs && !Theirs->bHandoff) Nine.Add(*Theirs);
				auto GroundAt = [&](const FVector2D& Place, float& OutZ)
				{
					const FIntPoint B(FMath::FloorToInt32(Place.X / BlockMeters), FMath::FloorToInt32(Place.Y / BlockMeters));
					if (B.X < 0 || B.Y < 0 || B.X > 254 || B.Y > 254) return false;
					const auto* Land = Dat->GetOrBuildLandblockMesh(uint32(B.X) << 24 | uint32(B.Y) << 16, 100.f);
					// Level enough to stand still: a character slides down a steep slope.
					FVector Up = FVector::UpVector;
					return Land && FACELandblockMeshBuilder::SampleHeightAc(*Land, float(Place.X - B.X * double(BlockMeters)), float(Place.Y - B.Y * double(BlockMeters)), OutZ, &Up) && FMath::Abs(Up.Z) > .93;
				};
				// Where the camera is, and the light's pixel in its picture; false off the picture.
				auto View = [&](const FVector2D& Way, float Away, FVector& Eye, FString& Line, FIntPoint& Pixel)
				{
					const FVector2D Stand = FVector2D(Light) - Way * Away;
					float Z = 0.f;
					if (!GroundAt(Stand, Z)) return false;
					Eye = FACEPosition::AceVectorToUnreal(FVector(Stand - Way * ClientBehind, Z + ClientEye), 100.f);
					const int32 BX = FMath::FloorToInt32(Stand.X / BlockMeters), BY = FMath::FloorToInt32(Stand.Y / BlockMeters);
					const double X = Stand.X - BX * double(BlockMeters), Y = Stand.Y - BY * double(BlockMeters), Turn = FMath::Atan2(-Way.X, Way.Y);
					Line = FString::Printf(TEXT("@teleloc 0x%02X%02X%04X %.3f %.3f %.3f %.6f 0.000000 0.000000 %.6f"), BX, BY, uint32(FMath::Clamp(int32(X / 24.), 0, 7) * 8 + FMath::Clamp(int32(Y / 24.), 0, 7) + 1),
						X, Y, Z + .005, FMath::Cos(.5 * Turn), FMath::Sin(.5 * Turn));
					const double Over = (Light.Z - Z - ClientEye) / (Away + ClientBehind);
					Pixel = FIntPoint(ClientWide / 2, FMath::RoundToInt32(ClientHigh / 2 - Over * .5 * ClientWide / FMath::Tan(FMath::DegreesToRadians(ClientFOV / 2.f))));
					return Pixel.Y >= Crop / 2 && Pixel.Y < ClientHigh - Crop / 2;
				};
				auto Round = [](FIntPoint Pixel) { return FIntRect(Pixel.X - Crop / 2, Pixel.Y - Crop / 2, Pixel.X + Crop / 2, Pixel.Y + Crop / 2); };
				for (int32 W = 0; W < Ways_ && Best.Seen < Clear_; ++W)
				{
					if (FixedTurn != INDEX_NONE && W != FixedTurn) continue;
					const FVector2D Way(FMath::Cos(W * UE_TWO_PI / Ways_), FMath::Sin(W * UE_TWO_PI / Ways_));
					FVector Eye, EyePast;
					FString Line, LinePast;
					FIntPoint Pixel, PixelPast;
					if (!View(Way, NearAway, Eye, Line, Pixel) || !View(Way, PastAway, EyePast, LinePast, PixelPast)) continue;
					const FRotator Turn = FVector(-Way.X, Way.Y, 0.).Rotation();
					double Least = MAX_dbl;
					// Seen from both: a bright sprite at the light alone, behind what stands there.
					for (const auto& From : {TPair<FVector, FIntPoint>(Eye, Pixel), TPair<FVector, FIntPoint>(EyePast, PixelPast)})
					{
						FSprite Test_;
						Test_.Place = Light;
						Test_.Radius = 3.f;
						Test_.Brightness = 4.f;
						FSprite Dark = Test_;
						Dark.Place.Z += 300.;
						Dark.Brightness = 0.f;
						FMesh Mesh;
						MakeMesh({Test_, Dark}, Block, 100.f, Mesh);
						Client_.Capture->SetWorldLocationAndRotation(From.Key, Turn);
						Lights->ClearAllMeshSections();
						for (UACEScriptComponent* Script : Scripts) PersonalFarLightsHandoff::SetShare(*Script, 0.f);
						Frames(F, From.Key, Turn, Reach, With, Scripts, 2);
						const TArray<FLinearColor> Behind = Client_.Shot(*F.World, Round(From.Value), 2);
						Lights->SetWorldLocation(Origin(Block, 100.f));
						Lights->CreateMeshSection(0, Mesh.Vertices, Mesh.Triangles, Mesh.Normals, Mesh.Corner, Mesh.Core, Mesh.Halo, Mesh.Fade, Mesh.Colors, Mesh.Tangents, false);
						Lights->SetMaterial(0, Instance);
						const double Shown = Measure(Client_.Shot(*F.World, Round(From.Value), 2), Crop, 1.f, Behind).Sum;
						// The same sprite with nothing around it: how much of it is seen here.
						const FVector Lift(0., 0., 200000.);
						Lights->SetWorldLocation(Origin(Block, 100.f) + Lift);
						Client_.Capture->SetWorldLocationAndRotation(From.Key + Lift, Turn);
						const double Whole = Measure(Client_.Shot(*F.World, Round(From.Value), 2), Crop, 1.f, Empty_).Sum;
						Lights->SetWorldLocation(Origin(Block, 100.f));
						Least = FMath::Min(Least, Shown / FMath::Max(Whole, 1.));
					}
					Lights->ClearAllMeshSections();
					if (FixedTurn == INDEX_NONE && (Least <= Best.Seen + .05 || Least < .3)) continue;
					Best.Seen = Least;
					Best.Way = Way;
					Best.Light = I;
					Best.Near = Line;
					Best.Past = LinePast;
					Best.NearAway = NearAway;
					Best.PastAway = PastAway;
					Best.NearPixel = Pixel;
					Best.PastPixel = PixelPast;
					// The views themselves, as the client is asked for them: every near flame and no far light, every far light and no flame, neither.
					for (const bool bPast : {false, true})
					{
						const FVector From = bPast ? EyePast : Eye;
						const FIntRect Rect = Round(bPast ? PixelPast : Pixel);
						Client_.Capture->SetWorldLocationAndRotation(From, Turn);
						auto Shot_ = [&](const TCHAR* What, float Share, bool bFar, int32 Count)
						{
							for (UACEScriptComponent* Script : Scripts) PersonalFarLightsHandoff::SetShare(*Script, Share);
							Lights->ClearAllMeshSections();
							if (bFar && !Nine.IsEmpty())
							{
								FMesh Far;
								MakeMesh(Nine, Block, 100.f, Far);
								Lights->CreateMeshSection(0, Far.Vertices, Far.Triangles, Far.Normals, Far.Corner, Far.Core, Far.Halo, Far.Fade, Far.Colors, Far.Tangents, false);
								Lights->SetMaterial(0, Instance);
							}
							Frames(F, From, Turn, Reach, With, Scripts, 60);
							TArray<FLinearColor> Sum;
							for (int32 S = 0; S < Count; ++S)
							{
								if (S > 0) Frames(F, From, Turn, Reach, With, Scripts, Between);
								const TArray<FLinearColor> One = Client_.Shot(*F.World, Rect, S == 0 ? Settled : 0);
								if (Sum.IsEmpty()) Sum.SetNumZeroed(One.Num());
								for (int32 P = 0; P < One.Num(); ++P) Sum[P] += One[P] * (1.f / Count);
							}
							SavePicture(Options.Out / FString::Printf(TEXT("crops/place_%08X_%s_%s.png"), Setup, bPast ? TEXT("past") : TEXT("near"), What), Sum, Crop, Crop);
						};
						Shot_(TEXT("bare"), 0.f, false, 1);
						Shot_(TEXT("client"), 1.f, false, 6);
						Shot_(TEXT("far"), 0.f, true, 1);
					}
					Lights->ClearAllMeshSections();
				}
				for (AActor* Actor : Made) if (IsValid(Actor)) Actor->Destroy();
			}
			Out += FString::Printf(TEXT("%08X\t%s\t%s\t%s\t%.1f\t%.1f\t%d\t%d\t%d\t%d\t%.1f\t%.0f\t%.2f\n"), Setup, *Kind.Name, *Best.Near, *Best.Past, Best.NearAway + ClientBehind, Best.PastAway + ClientBehind,
				Best.NearPixel.X, Best.NearPixel.Y, Best.PastPixel.X, Best.PastPixel.Y, Best.PastAway - PastMargin, FMath::RadiansToDegrees(FMath::Atan2(Best.Way.X, Best.Way.Y)), Best.Seen);
			Note(FString::Printf(TEXT("Place of %08X: %s"), Setup, *Best.Near));
		}
		Test.TestTrue(TEXT("The places are written"), FFileHelper::SaveStringToFile(Out, *(Options.Out / TEXT("real_places.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
		return true;
	}

	FString Tsv = TEXT("kind\tsetup\troom\tname\tlights\ttuned\thost\tview\tdistance_m\tpeak\tr_half_m\tr_tenth_m\tr_30_m\thalo_level\tsum\tcolor\tstrength\tsize\theight\tcore_strength\tcore_size\thalo_strength\thalo_size\ttwinkle\tcrop\tnote\thandoff\tside_m\tup_m\ttall\tground_sum\tgroup\n");
	FString ProbeTsv = TEXT("setup\tname\tdistance_m\tframes\tpeak\tsum\temitters\tcut_emitters\tparticles\tpoint_lights\tpool_lights\n");
	FString SequenceTsv = TEXT("kind\tsetup\tname\tframe\tdistance_m\tshare\tsum\tpeak\tnear_alone\tfar_alone\tground\n");
	FString FitTsv = TEXT("kind\tsetup\tname\tgroup\tsteps\tcost\tcore\tcore_m\thalo\thalo_m\theight\tcolor\tbase_brightness\tbase_radius\tbase_color\tcore_size\tcore_brightness\thalo_size\thalo_brightness\tcolor_steps\tsum\n");
	FTable Fitted;
	FString RoomsTsv = TEXT("kind\tsetup\tname\topening_m\tclient_night\tfar_night\tclient_color\tfar_color\tclient_day\tfar_day\n");
	int32 Hosted[3] = {};
	// Nothing in view: what the picture has without any light.
	Ground->SetVisibility(false);
	Camera.Capture->SetWorldLocationAndRotation(FVector(0., 0., 50000.), FRotator::ZeroRotator);
	// In the larger crop too: a flame measured in that one needs its own night taken away.
	Crop = 576;
	const TArray<FLinearColor> EmptyLarge = Camera.Shot(*F.World, Middle(), Settled, 4 * Still);
	Crop = 192;
	const TArray<FLinearColor> EmptySmall = Camera.Shot(*F.World, Middle(), Settled, 4 * Still);
	TArray<FLinearColor> Empty = EmptySmall;
	{
		double Level = 0.;
		for (const FLinearColor& C : Empty) Level += (double(C.R) + C.G + C.B) / 3. / FMath::Max(Empty.Num(), 1);
		Note(FString::Printf(TEXT("The night behind the lights is at %.4f on the screen; retail night: ambient %.2f, moon %.2f"), Level, Fog.Ambient, Fog.Direct));
	}
	TArray<FString> NotHosted;
	for (const FPlanned& Plan : Planned)
	{
		if (!Only.IsEmpty() && !Only.Contains(Plan.Kind)) continue;
		if (Plan.Kind % Options.Parts != Options.Part) continue;
		Tidy();
		const FKindInfo& Kind = Index.Kinds[Plan.Kind];
		const FKindValues* Entry = Table ? Table->Kinds.Find(Key(Kind.Setup, Kind.bRoom)) : nullptr;
		FKindValues Values = Drawn(Table ? Table->Of(Kind.Setup, Kind.bRoom) : FKindValues(), Untuned);
		const bool bTuned = Entry && Entry->bTuned;
		const FString Name = Entry && !Entry->Name.IsEmpty() ? Entry->Name : Kind.Name;
		const FString Id = FString::Printf(TEXT("%08X%s"), Kind.Setup, Kind.bRoom ? TEXT("r") : TEXT(""));
		// How the game hands the kind's far light to the client's flame at its real place (filled below for flames).
		FString Handoff = Kind.bRoom ? TEXT("by distance (room)") : TEXT("by distance (no flame)");
		auto Row = [&](EView View, float Distance, const FSeen* Seen, const FString& CropName, const FString& What, double OnGround = 0.)
		{
			Tsv += FString::Printf(TEXT("%d\t%s\t%s\t%s\t%d\t%s\t%s\t%s\t%.1f\t"), Plan.Kind, *Id, Kind.bRoom ? TEXT("yes") : TEXT("no"), *Name.Replace(TEXT("\t"), TEXT(" ")), Kind.Count,
				bTuned ? TEXT("yes") : TEXT("no"), Plan.Host == EHost::Object ? (Kind.bFlame ? TEXT("object") : TEXT("object, no flame")) : Plan.Host == EHost::Room ? TEXT("room") : TEXT("none"), ViewName(View), Distance);
			if (Seen) Tsv += FString::Printf(TEXT("%.5f\t%.3f\t%.3f\t%.3f\t%.5f\t%.4f\t%s\t"), Seen->Peak, Seen->Half, Seen->Tenth, Seen->Thirtieth, Seen->HaloLevel, Seen->Sum, *Hex(Seen->Color));
			else Tsv += TEXT("\t\t\t\t\t\t\t");
			Tsv += FString::Printf(TEXT("%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%s\t%s\t%s\t%s"), Values.Strength, Values.Size, Values.Height, Values.CoreStrength, Values.CoreSize, Values.HaloStrength, Values.HaloSize,
				Values.bTwinkle ? TEXT("yes") : TEXT("no"), *CropName, *What, *Handoff);
			if (Seen) Tsv += FString::Printf(TEXT("\t%.3f\t%.3f\t%.3f\t%.4f\t"), Seen->Side, Seen->Up, Seen->Tall, OnGround);
			else Tsv += TEXT("\t\t\t\t\t");
			Tsv += GroupOf(Kind) + TEXT("\n");
		};
		if (Plan.Host == EHost::None)
		{
			NotHosted.Add(FString::Printf(TEXT("%s %s: %s"), *Id, *Name, *Plan.Reason));
			for (int32 V = 0; V < Views; ++V) Row(EView(V), 0.f, nullptr, FString(), TEXT("not hosted: ") + Plan.Reason);
			++Hosted[2];
			continue;
		}

		// The kind's sprite exactly as the game makes it: Build over its landblock, the one at this light or opening.
		const bool bRoom = Plan.Host == EHost::Room;
		const uint16 Landblock = bRoom ? Index.Openings[Plan.Item].Landblock : Index.Lights[Plan.Item].Landblock;
		const FIntPoint Block(Landblock >> 8, Landblock & 0xFF);
		const FVector Corner(Block.X * double(BlockMeters), Block.Y * double(BlockMeters), 0.);
		TArray<FSprite> Sprites;
		Build(Index, Block, Plainly, Sprites);
		const FVector Want = bRoom ? Corner + FVector(Index.Openings[Plan.Item].Place) : Corner + FVector(Index.Object.IsValidIndex(Plan.Item) ? Index.Object[Plan.Item] : Index.Lights[Plan.Item].Place);
		const FVector WantLight = Corner + FVector(Index.Lights.IsValidIndex(Plan.Item) && !bRoom ? Index.Lights[Plan.Item].Place : FVector3f::ZeroVector);
		const FSprite* Found = Sprites.FindByPredicate([&](const FSprite& S)
		{
			if (bRoom) return S.Kind == EKind::Opening && FVector::Dist(S.Place, Want) < .01;
			if (S.Kind == EKind::Flame) return S.Setup == Kind.Setup && FVector::Dist(S.Object, Want) < .01;
			return S.Kind == EKind::Light && FVector::Dist(S.Place, WantLight) < .01;
		});
		if (!Found)
		{
			const FString Why = TEXT("the game makes no sprite for its light");
			NotHosted.Add(FString::Printf(TEXT("%s %s: %s"), *Id, *Name, *Why));
			for (int32 V = 0; V < Views; ++V) Row(EView(V), 0.f, nullptr, FString(), TEXT("not drawn: ") + Why);
			++Hosted[2];
			continue;
		}
		FSprite Sprite = Valued(*Found, Values);
		Sprite.Far = 1.f;
		/** The object's other flames, with every value at 1. */
		TArray<FSprite> Others;
		FIntPoint Center = Block;
		FVector LightUnits, Toward, Placed = Found->Place;
		float Cut = 0.f;
		TArray<AActor*> Made;
		TArray<UACEScriptComponent*> Scripts;
		AACERegionSceneryActor* Object = nullptr;
		if (bRoom)
		{
			// Its building at its real place: the landblock and its rooms with a way out, the camera outside the opening looking in.
			const PersonalFarLightsReach::FOpening& Opening = Index.Openings[Plan.Item];
			Sprite.FadeEnd = RoomsEnd;
			Sprite.FadeStart = RoomsEnd * .8f;
			Cut = RoomsEnd;
			LightUnits = FACEPosition::AceVectorToUnreal(Sprite.Place, 100.f);
			Toward = -FACEPosition::AceVectorToUnreal(FVector(Opening.Normal.X, Opening.Normal.Y, 0.), 1.f).GetSafeNormal();
			Made = LoadBlock(*F.World, *Dat, Block.X, Block.Y);
			Scripts = ScriptsOf(F.World);
		}
		else
		{
			if (Sprite.Kind == EKind::Flame)
			{
				// The game's own lookup at the light's real place: its landblock as the client loads it, then the component of the kind's
				// setup at the far light's object, within PersonalFarLightsHandoff::SamePlace. Without it the far light never hands off.
				const TArray<AActor*> Real = LoadBlock(*F.World, *Dat, Block.X, Block.Y, nullptr, false);
				const FVector ObjectUnits = FACEPosition::AceVectorToUnreal(Found->Object, 100.f);
				if (PersonalFarLightsHandoff::Find(ObjectUnits, Kind.Setup)) Handoff = TEXT("binds");
				else
				{
					double Same = -1., Any = -1.;
					uint32 AnySetup = 0;
					for (const UACEScriptComponent* Script : ScriptsOf(F.World))
					{
						const double Away = FVector::Dist(Script->GetOwner()->GetActorLocation(), ObjectUnits) / 100.;
						if (Script->GetSetupId() == Kind.Setup && (Same < 0. || Away < Same)) Same = Away;
						if (Any < 0. || Away < Any) { Any = Away; AnySetup = Script->GetSetupId(); }
					}
					Handoff = Same >= 0. ? FString::Printf(TEXT("no: its setup's flame is %.2f m from the far light's object"), Same)
						: Any >= 0. ? FString::Printf(TEXT("no: no flame of its setup; the nearest flame, %.2f m away, is setup %08X"), Any, AnySetup)
						: FString(TEXT("no: no client flame in its landblock"));
				}
				for (AActor* Actor : Real) if (IsValid(Actor)) Actor->Destroy();
			}
			// The client's object at the world's corner, turned as it stands in the world: its far light's place and what is known of its
			// model's reach are for that turn. Every flame it has is one of its far lights.
			Center = FIntPoint(0, 0);
			FQuat4f Turned = FQuat4f::Identity;
			const FVector ObjectAt = Corner + FVector(Index.Object.IsValidIndex(Plan.Item) ? Index.Object[Plan.Item] : Index.Lights[Plan.Item].Place);
			if (const auto Info = Dat->GetLandblockInfo(uint32(Landblock) << 16))
				for (const FACEDatLandblockStab& Stab : Info->Objects)
					if (Stab.Id == Kind.Setup && FVector::Dist(Corner + FVector(Stab.Origin), ObjectAt) < .05) Turned = Stab.Orientation;
			Object = SpawnObject(*F.World, *Dat, Kind.Setup, FVector::ZeroVector, Turned);
			// The flame's own middle, without the kind's lift: what the camera looks at and a fit starts from.
			const FVector Core = Found->Place - ObjectAt;
			if (Sprite.Kind == EKind::Flame)
			{
				for (const FSprite& Other : Sprites)
				{
					if (Other.Kind != EKind::Flame || Other.Setup != Kind.Setup || FVector::Dist(Other.Object, Found->Object) > .05 || FVector::Dist(Other.Place, Found->Place) < .01) continue;
					Others.Add(Other);
					Others.Last().Place -= ObjectAt;
					Others.Last().Object = FVector::ZeroVector;
				}
				Cut = Sprite.Cut;
				Sprite.Object = FVector::ZeroVector;
			}
			else Cut = Sprite.FadeEnd;
			Placed = Core;
			Sprite.Place = Core + (Sprite.Place - Found->Place);
			LightUnits = FACEPosition::AceVectorToUnreal(Core, 100.f);
			// From the south, level with the light, as the light range's row in the world is seen: a flat flame looks different from each side.
			Toward = FACEPosition::AceVectorToUnreal(FVector(0., 1., 0.), 1.f);
			if (Object && Object->ScriptComponent)
			{
				PersonalFarLightsHandoff::SetShare(*Object->ScriptComponent, 1.f);
				Scripts.Add(Object->ScriptComponent);
			}
		}
		Ground->SetVisibility(!bRoom);
		if (Options.Probe.Contains(Kind.Setup) && Object)
		{
			// The client's flame from nearer, and after more frames: where its near view goes dark, and what its emitters do there.
			auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
			int32 Ticks = 0;
			for (const float Away : {5.f, 10.f, 20.f, 40.f, 80.f, FMath::Max(Cut - With.HandoffBand - NearMargin, 5.f), -1.f})
			{
				const bool bLong = Away < 0.f;
				const float At = bLong ? FMath::Max(Cut - With.HandoffBand - NearMargin, 5.f) : Away;
				const FVector Eye = LightUnits - Toward * (At * 100.);
				const FRotator Turn = Toward.Rotation();
				Camera.Capture->SetWorldLocationAndRotation(Eye, Turn);
				const int32 Count = bLong ? 600 : 60;
				Frames(F, Eye, Turn, Reach, With, Scripts, Count);
				Ticks += Count;
				const TArray<FLinearColor> ProbePixels = Camera.Shot(*F.World, Middle());
				SavePicture(Options.Out / FString::Printf(TEXT("crops/probe_%08X_%03.0f_%d.png"), Kind.Setup, At, Ticks), ProbePixels, Crop, Crop);
				const FSeen Seen_ = Measure(ProbePixels, Crop, MetersAPixel(At));
				int32 Emitters = 0, Degraded = 0, Particles = 0, PointLights = 0;
				if (Object->ScriptComponent) Object->ScriptComponent->AccumulateParticleAudit(Emitters, Degraded, Particles, PointLights);
				ProbeTsv += FString::Printf(TEXT("%08X\t%s\t%.0f\t%d\t%.5f\t%.4f\t%d\t%d\t%d\t%d\t%d\n"), Kind.Setup, *Name, At, Ticks, Seen_.Peak, Seen_.Sum, Emitters, Degraded, Particles, PointLights,
					Pool ? Pool->GetVisibleLightCount() : -1);
			}
			// The same near view before the post-processing: the scene's own light, not lost in the bloom or the tone curve.
			Camera.Capture->CaptureSource = SCS_SceneColorHDR;
			const FSeen Raw = Measure(Camera.Shot(*F.World, Middle()), Crop, 1.f);
			Camera.Capture->CaptureSource = SCS_FinalColorLDR;
			ProbeTsv += FString::Printf(TEXT("%08X\t%s\tscene color, no post\t%d\t%.5f\t%.4f\t\t\t\t\t\n"), Kind.Setup, *Name, Ticks, Raw.Peak, Raw.Sum);
		}

		// A flame that goes past the crop at its cut is measured and drawn in a larger one.
		Crop = 192;
		if (!bRoom && Kind.bFlame && Object && Object->ScriptComponent)
		{
			const FVector Eye = LightUnits - Toward * (Cut * 100.);
			const FRotator Turn = Toward.Rotation();
			Camera.Capture->SetWorldLocationAndRotation(Eye, Turn);
			Ground->SetVisibility(false);
			Lights->ClearAllMeshSections();
			PersonalFarLightsHandoff::SetShare(*Object->ScriptComponent, 1.f);
			Frames(F, Eye, Turn, Reach, With, Scripts, Warm);
			Crop = 576;
			const TArray<FLinearColor> Whole = Camera.Shot(*F.World, Middle(), Settled, 1);
			float Most = 0.f, Outside = 0.f;
			for (int32 P = 0; P < Whole.Num(); ++P)
			{
				const FLinearColor Here = Whole[P] - EmptyLarge[P];
				const float L = FMath::Max3(Here.R, Here.G, Here.B);
				Most = FMath::Max(Most, L);
				if (FMath::Max(FMath::Abs(P % Crop - Crop / 2), FMath::Abs(P / Crop - Crop / 2)) > 86) Outside = FMath::Max(Outside, L);
			}
			if (Outside < FMath::Max(Most / 20.f, 4.f * HaloFloor)) Crop = 192;
			Ground->SetVisibility(true);
		}
		Empty = Crop == 192 ? EmptySmall : EmptyLarge;
		const float NearAt = bRoom ? RoomNear : FMath::Max(Cut - With.HandoffBand - NearMargin, 5.f);
		const FRotator Turn = Toward.Rotation();
		FVector Eye = FVector::ZeroVector;
		auto Stand = [&](float Away)
		{
			Eye = LightUnits - Toward * (Away * 100.);
			if (Beside != 0.f) Eye += (FVector::CrossProduct(FVector::UpVector, Toward) + FVector::UpVector) * (Beside * MetersAPixel(Away) * 100.);
			Camera.Capture->SetWorldLocationAndRotation(Eye, Turn);
		};
		auto Go = [&](int32 Count) { Frames(F, Eye, Turn, Reach, With, Scripts, Count); };
		// The far light as the game's mesh has it, or none.
		auto DrawFar = [&](const FSprite* Far)
		{
			Lights->ClearAllMeshSections();
			if (!Far) return;
			FSprite Dark = *Far;
			Dark.Place += FVector(0., 300., 300.);
			Dark.Brightness = 0.f;
			TArray<FSprite> All = {*Far, Dark};
			for (FSprite Other : Others)
			{
				// The same values as the first one's.
				Other.Width *= Far->Width / FMath::Max(Found->Width, 1.e-4f);
				Other.Height *= Far->Height / FMath::Max(Found->Height, 1.e-4f);
				Other.Radius *= Far->Radius / FMath::Max(Found->Radius, 1.e-4f);
				Other.Brightness *= Far->Brightness / FMath::Max(Found->Brightness, 1.e-6f);
				Other.CoreStrength = Far->CoreStrength;
				Other.CoreSize = Far->CoreSize;
				Other.HaloStrength = Far->HaloStrength;
				Other.HaloSize = Far->HaloSize;
				Other.Color = Far->Color;
				Other.Far = Far->Far;
				Other.Place += Far->Place - Placed;
				All.Add(Other);
			}
			FMesh Mesh;
			MakeMesh(All, Center, 100.f, Mesh);
			Lights->SetWorldLocation(Origin(Center, 100.f));
			Lights->CreateMeshSection(0, Mesh.Vertices, Mesh.Triangles, Mesh.Normals, Mesh.Corner, Mesh.Core, Mesh.Halo, Mesh.Fade, Mesh.Colors, Mesh.Tangents, false);
			Lights->SetMaterial(0, Instance);
		};
		// The client's own light: its flame and point light at a share, or a building's rooms shown or not.
		auto Near_ = [&](float Share)
		{
			if (Object && Object->ScriptComponent) PersonalFarLightsHandoff::SetShare(*Object->ScriptComponent, Share);
			for (AActor* Actor : Made)
				if (auto* Room = Cast<AACEEnvCellActor>(Actor)) Room->SetEnvCellHiddenInGame(Share <= 0.f);
			Go(6);
		};
		// A flame moves: the mean of some pictures, a few frames apart.
		auto Average = [&](int32 Count)
		{
			TArray<FLinearColor> Sum;
			for (int32 S = 0; S < Count; ++S)
			{
				if (S > 0) Go(Between);
				const TArray<FLinearColor> One = Camera.Shot(*F.World, Middle(), S == 0 ? Settled : 0, Count == 1 ? Still : 1);
				if (Sum.IsEmpty()) Sum.SetNumZeroed(One.Num());
				for (int32 P = 0; P < One.Num() && P < Sum.Num(); ++P) Sum[P] += One[P] * (1.f / Count);
			}
			return Sum;
		};
		const bool bMoves = bRoom || Kind.bFlame;
		auto Keep = [&](EView View, float Away, const TArray<FLinearColor>& Pixels, const TArray<FLinearColor>& Behind, const FString& What, double OnGround = 0.)
		{
			const FSeen Seen = Measure(Pixels, Crop, MetersAPixel(Away), Behind);
			const FString CropName = FString::Printf(TEXT("crops/%03d_%s_%s.png"), Plan.Kind, *Id, ViewName(View));
			SavePicture(Options.Out / CropName, Pixels, Crop, Crop);
			Row(View, Away, &Seen, CropName, What, OnGround);
			return Seen;
		};
		auto SumOf = [](const TArray<FLinearColor>& Pixels) { double Sum = 0.; for (const FLinearColor& P : Pixels) Sum += (double(P.R) + P.G + P.B) / 3.; return Sum; };
		Ground->SetVisibility(false);

		// Near: the client's own light alone, inside the band.
		Stand(NearAt);
		DrawFar(nullptr);
		if (!bRoom)
		{
			Near_(1.f);
			Go(Warm);
			const TArray<FLinearColor> Light = Average(bMoves ? Shots : 1);
			Near_(0.f);
			Keep(EView::Near, NearAt, Light, Kind.bFlame ? Average(1) : Empty, Kind.bFlame ? TEXT("the client's object, flame and light") : TEXT("the client's object: the client draws no light for it"));
		}
		else
		{
			Go(Warm);
			Keep(EView::Near, NearAt, Average(4), Empty, TEXT("its building at a real opening, 40 m out"));
		}

		// The match view: from one camera at the cut (a room: where the far rooms end), the client's light alone, then the far light alone.
		Stand(Cut);
		Near_(1.f);
		Go(20);
		const TArray<FLinearColor> MatchNear = Average(bMoves && !bRoom ? 2 * Shots : 1);
		TArray<FLinearColor> NearGround, FarGround, BareGround, Bare;
		if (!bRoom)
		{
			Ground->SetVisibility(true);
			NearGround = Average(1);
			Ground->SetVisibility(false);
		}
		Near_(0.f);
		Bare = Average(1);
		DrawFar(&Sprite);
		TArray<FLinearColor> MatchFar = Average(1);
		// A kind whose values already bring it within the match's limits keeps them: a fit is for what does not match.
		bool bKept = false;
		if (Options.bFit && Kind.bFlame && !bRoom && bTuned)
		{
			const FSeen A = Measure(MatchNear, Crop, MetersAPixel(Cut), Empty), B = Measure(MatchFar, Crop, MetersAPixel(Cut), Empty);
			auto Off = [](float Far, float Near) { return FMath::Abs(Far / FMath::Max(Near, 1.e-5f) - 1.f); };
			const FColor C = PersonalFarLightsFlames::FullLevel(A.Color).ToFColor(true), D = PersonalFarLightsFlames::FullLevel(B.Color).ToFColor(true);
			const int32 Steps = FMath::Max3(FMath::Abs(int32(C.R) - D.R), FMath::Abs(int32(C.G) - D.G), FMath::Abs(int32(C.B) - D.B));
			bKept = A.Peak > .004f && FMath::Max(FMath::Max3(Off(B.Half, A.Half), Off(B.Peak, A.Peak), Off(B.Thirtieth, A.Thirtieth)), Off(B.HaloLevel, A.HaloLevel)) <= .2f && Steps <= 6;
			if (bKept) Fitted.Kinds.Add(Key(Kind.Setup, false), *Entry);
		}
		if (Options.bFit && Kind.bFlame && !bRoom && !bKept)
		{
			// The far values that bring the far light's picture to the near light's from here: the four measures, the summed light and the
			// core's height against its width, by steps of a damped least squares in logarithms (each step tries every part of the look a
			// little larger); the color by what is missing of it after each step. One rule for every kind: a part that the near light does
			// not have goes down until it is left out.
			const float Pixel = MetersAPixel(Cut);
			const FSeen NearSeen = Measure(MatchNear, Crop, Pixel, bRoom ? Bare : Empty);
			if (NearSeen.Peak <= .004f)
			{
				// The client does not draw it here at all, or no more than a trace (a street lamp at 256 m but for its light on the ground):
				// the far light is its pinpoint alone, which every light has.
				FLook Look;
				Look.V[0] = FMath::Loge(NoPart * 1.01);
				Look.V[1] = FMath::Loge(double(PinSmall));
				Look.V[2] = FMath::Loge(NoPart * .5);
				Look.V[3] = FMath::Loge(PinSmall / CoreShare);
				FSprite Base = *Found;
				Base.Place = Placed;
				Base.Object = Sprite.Object;
				Values = ValuesOf(Look, Base, FLinearColor::White);
				Values.bTuned = true;
				Values.Name = Name;
				Values.bTwinkle = Entry ? Entry->bTwinkle : true;
				Fitted.Kinds.Add(Key(Kind.Setup, Kind.bRoom), Values);
				Sprite = Valued(Base, Values);
				DrawFar(&Sprite);
				MatchFar = Average(1);
				FitTsv += FString::Printf(TEXT("%d\t%s\t%s\t%s\t0\t0\t%.4f\t%.4f\t0\t%.4f\t1\t%s\t%.4f\t%.4f\t%s\t\t\t\t\t\t\n"), Plan.Kind, *Id, *Name, *GroupOf(Kind), Look.Core(), Look.CoreRadius(), Look.HaloRadius(), *Hex(Sprite.Color), Base.Brightness, Base.Radius, *Hex(Base.Color));
			}
			else
			{
				FSprite Base = *Found;
				if (bRoom)
				{
					Base.FadeEnd = Sprite.FadeEnd;
					Base.FadeStart = Sprite.FadeStart;
				}
				Base.Place = Placed;
				Base.Object = Sprite.Object;
				// The four measures, the summed light, the height against the width, and the color's three channels.
				constexpr int32 Aims = 9, Parts = FLook::Num + 3;
				struct FTry { FLook Look; FLinearColor Tint = FLinearColor::White; float Lift = 0.f; double Off[Aims] = {}, Cost = MAX_dbl; int32 Steps_ = 255; FSeen Seen; TArray<FLinearColor> Picture; };
				// The last steps are measured as the match view is; a faint light from the start, where what the last try left behind counts.
				bool bFine = NearSeen.Peak < .08f;
				auto Draw_ = [&](FTry& Try)
				{
					FKindValues Own_ = ValuesOf(Try.Look, Base, Try.Tint);
					Own_.Lift = Try.Lift;
					const FSprite Now = Valued(Base, Own_);
					DrawFar(&Now);
					Try.Picture = Camera.Shot(*F.World, Middle(), bFine ? Settled : FitSettled, bFine ? Still : FitStill);
					Try.Seen = Measure(Try.Picture, Crop, Pixel, bRoom ? Bare : Empty);
					auto Log = [](double A, double B) { return FMath::Loge(FMath::Max(A, 1.e-5) / FMath::Max(B, 1.e-5)); };
					Try.Off[0] = Log(Try.Seen.Half, NearSeen.Half) / .1;
					Try.Off[1] = Log(Try.Seen.Peak, NearSeen.Peak) / .1;
					Try.Off[2] = Log(Try.Seen.Thirtieth, NearSeen.Thirtieth) / .1;
					Try.Off[3] = Log(Try.Seen.HaloLevel, NearSeen.HaloLevel) / .1;
					Try.Off[4] = Log(Try.Seen.Sum, NearSeen.Sum) / .3;
					// A flame of several tongues one over the other is no single tall one: past half as tall again it counts no more.
					Try.Off[5] = Base.Kind == EKind::Flame ? FMath::Clamp(Log(Try.Seen.Tall, NearSeen.Tall) / .3, -1.5, 1.5) : 0.;
					const FColor A = PersonalFarLightsFlames::FullLevel(Try.Seen.Color).ToFColor(true), B = PersonalFarLightsFlames::FullLevel(NearSeen.Color).ToFColor(true);
					Try.Steps_ = FMath::Max3(FMath::Abs(int32(A.R) - B.R), FMath::Abs(int32(A.G) - B.G), FMath::Abs(int32(A.B) - B.B));
					Try.Off[6] = (int32(A.R) - B.R) / 4.;
					Try.Off[7] = (int32(A.G) - B.G) / 4.;
					Try.Off[8] = (int32(A.B) - B.B) / 4.;
					Try.Cost = 0.;
					for (const double Off : Try.Off) Try.Cost += Off * Off;
				};
				// A part of the look, or of the color: a channel's share, as a logarithm.
				auto Move = [&](FTry& Try, int32 P, double By)
				{
					if (P < FLook::Num)
					{
						Try.Look.V[P] += By;
						return;
					}
					float& Channel = P == FLook::Num ? Try.Tint.R : P == FLook::Num + 1 ? Try.Tint.G : Try.Tint.B;
					Channel = FMath::Clamp(FMath::Max(Channel, .002f) * float(FMath::Exp(By)), .002f, PersonalFarLightsTable::TintHigh);
				};
				auto Good = [](const FTry& Try) { return FMath::Max(FMath::Max3(FMath::Abs(Try.Off[0]), FMath::Abs(Try.Off[1]), FMath::Abs(Try.Off[2])), FMath::Abs(Try.Off[3])) < 1. && Try.Steps_ <= 4; };
				auto Better = [](const FTry& A, const FTry& B) { return A.Cost < B.Cost; };
				// The color: each channel by what the far light has too much or too little of.
				// Where the object's own glass gives nearly all of it, the far light adds too little to show a color of its own: it keeps the light's.
				const double Glass = bRoom ? 0. : Measure(Bare, Crop, Pixel, Empty).Sum;
				auto Recolor = [&](FTry& Try)
				{
					if (Try.Seen.Sum - Glass < .03 * Try.Seen.Sum)
					{
						Try.Tint = FLinearColor::White;
						return;
					}
					const FLinearColor Now = PersonalFarLightsFlames::FullLevel(Try.Seen.Color), Aim = PersonalFarLightsFlames::FullLevel(NearSeen.Color);
					auto Part = [](float A, float B) { return FMath::Clamp((A + 1.e-4f) / (B + 1.e-4f), .4f, 2.5f); };
					FLinearColor Tint(Try.Tint.R * Part(Aim.R, Now.R), Try.Tint.G * Part(Aim.G, Now.G), Try.Tint.B * Part(Aim.B, Now.B));
					const float Most = FMath::Max3(Tint.R * Base.Color.R, Tint.G * Base.Color.G, Tint.B * Base.Color.B);
					// The brightest channel of the tinted color stays where it was: only the hue moves.
					if (Most > 1.e-6f) Tint *= FMath::Max3(Base.Color.R, Base.Color.G, Base.Color.B) / Most;
					Try.Tint = FLinearColor(FMath::Min(Tint.R, PersonalFarLightsTable::TintHigh), FMath::Min(Tint.G, PersonalFarLightsTable::TintHigh), FMath::Min(Tint.B, PersonalFarLightsTable::TintHigh));
				};
				FTry Best;
				int32 Drawn_ = 0;
				// Up or down to where the client's flame is seen: it follows from where the first try is.
				auto Relift = [&](FTry& Try)
				{
					if (Base.Kind == EKind::Flame && Try.Seen.Peak > 1.e-5f && FMath::Abs(NearSeen.Up - Try.Seen.Up) > .25f * Pixel)
						Try.Lift = FMath::Clamp(Try.Lift + NearSeen.Up - Try.Seen.Up, -PersonalFarLightsTable::LiftHigh, PersonalFarLightsTable::LiftHigh);
				};
				// From a core with a wide faint halo, from a core with a close one, from a halo alone, and from a bright core alone: past
				// what the picture can show it has a flat middle and a close edge, as a thick column of flame has.
				for (int32 Start = 0; Start < 4 && !(Best.Cost < MAX_dbl && Good(Best)); ++Start)
				{
					FTry At;
					At.Look.V[0] = FMath::Loge(FMath::Max(Start == 2 ? .02 : (Start == 3 ? 4. : 1.2) * NearSeen.Peak, .01));
					At.Look.V[1] = FMath::Loge(FMath::Max((Start == 3 ? .7 : 1.) * NearSeen.Half, .3 * Pixel));
					At.Look.V[2] = FMath::Loge(FMath::Max((Start == 1 ? 1.5 : Start == 2 ? 1.5 : Start == 3 ? .05 : .5) * NearSeen.Peak, .01));
					At.Look.V[3] = FMath::Loge(FMath::Max(1.4 * NearSeen.Thirtieth, 1.5 * Pixel));
					At.Look.V[4] = 0.;
					if (Start > 0)
					{
						At.Tint = Best.Tint;
						At.Lift = Best.Lift;
					}
					Draw_(At);
					Recolor(At);
					Relift(At);
					Draw_(At);
					Drawn_ += 2;
					double Damp = .3;
					for (int32 Step = 0; Step < 10 && !Good(At); ++Step)
					{
						constexpr double Nudge = .12;
						// The glass gives nearly all of it: no color to find.
						const bool bColor = At.Seen.Sum - Glass >= .03 * At.Seen.Sum;
						const int32 Free = bColor ? Parts : FLook::Num;
						double J[Aims][Parts] = {};
						for (int32 P = 0; P < Free; ++P)
						{
							if (P == FLook::Num - 1 && Base.Kind != EKind::Flame) continue;
							FTry Side = At;
							Move(Side, P, Nudge);
							Draw_(Side);
							++Drawn_;
							for (int32 A = 0; A < Aims; ++A) J[A][P] = (Side.Off[A] - At.Off[A]) / Nudge;
						}
						bool bMoved = false;
						for (int32 Again = 0; Again < 3 && !bMoved; ++Again)
						{
							// (JtJ + damp) d = -Jt off.
							double M[Parts][Parts + 1] = {};
							for (int32 R = 0; R < Free; ++R)
							{
								for (int32 C = 0; C < Free; ++C)
									for (int32 A = 0; A < Aims; ++A) M[R][C] += J[A][R] * J[A][C];
								M[R][R] = M[R][R] * (1. + Damp) + Damp;
								for (int32 A = 0; A < Aims; ++A) M[R][Free] -= J[A][R] * At.Off[A];
							}
							for (int32 R = 0; R < Free; ++R)
								for (int32 Q = R + 1; Q < Free; ++Q)
								{
									const double Share = M[Q][R] / M[R][R];
									for (int32 C = R; C <= Free; ++C) M[Q][C] -= Share * M[R][C];
								}
							FTry Next = At;
							double D[Parts] = {};
							for (int32 R = Free - 1; R >= 0; --R)
							{
								D[R] = M[R][Free];
								for (int32 C = R + 1; C < Free; ++C) D[R] -= M[R][C] * D[C];
								D[R] /= M[R][R];
							}
							for (int32 P = 0; P < Free; ++P) Move(Next, P, P < FLook::Num ? FMath::Clamp(D[P], -.7, .7) : FMath::Clamp(D[P], -1.2, 1.2));
							Next.Look.V[0] = FMath::Clamp(Next.Look.V[0], FMath::Loge(5.e-4), FMath::Loge(60.));
							Next.Look.V[1] = FMath::Clamp(Next.Look.V[1], FMath::Loge(.15 * Pixel), FMath::Loge(40.));
							Next.Look.V[2] = FMath::Clamp(Next.Look.V[2], FMath::Loge(5.e-4), FMath::Loge(60.));
							Next.Look.V[3] = FMath::Clamp(Next.Look.V[3], FMath::Loge(.5 * Pixel), FMath::Loge(80.));
							Next.Look.V[4] = FMath::Clamp(Next.Look.V[4], FMath::Loge(.25), FMath::Loge(2.));
							Draw_(Next);
							++Drawn_;
							if (Better(Next, At))
							{
								At = Next;
								Damp = FMath::Max(Damp * .4, .01);
								bMoved = true;
							}
							else Damp *= 4.;
						}
						if (!bMoved) break;
					}
					UE_LOG(LogTemp, Display, TEXT("LIGHTRANGE fit %s start %d: cost %.1f color %d; off %.1f %.1f %.1f %.1f sum %.1f tall %.1f; core %.3f %.3f halo %.3f %.3f height %.2f lift %.2f tint %.2f %.2f %.2f"), *Id, Start, At.Cost, At.Steps_,
						At.Off[0], At.Off[1], At.Off[2], At.Off[3], At.Off[4], At.Off[5], At.Look.Core(), At.Look.CoreRadius(), At.Look.Halo(), At.Look.HaloRadius(), At.Look.Height(), At.Lift, At.Tint.R, At.Tint.G, At.Tint.B);
					if (Better(At, Best)) Best = At;
				}
				bFine = true;
				Relift(Best);
				Draw_(Best);
				// What the steps leave: each part of the look tried a little up and down, then the color alone, while it gets better.
				auto Worst = [](const FTry& Try) { return FMath::Max(FMath::Max(FMath::Max3(FMath::Abs(Try.Off[0]), FMath::Abs(Try.Off[1]), FMath::Abs(Try.Off[2])), FMath::Abs(Try.Off[3])) / 1.7, Try.Steps_ / 5.) + .02 * Try.Cost; };
				for (double Nudge = .16; Nudge > .03 && Worst(Best) > .8; Nudge *= .5)
				{
					for (int32 Turn_ = 0; Turn_ < 3; ++Turn_)
					{
						FTry Hue = Best;
						Recolor(Hue);
						Draw_(Hue);
						++Drawn_;
						if (Worst(Hue) >= Worst(Best)) break;
						Best = Hue;
					}
					for (int32 P = 0; P < Parts; ++P)
						for (const double Way : {Nudge, -Nudge})
						{
							if (P == FLook::Num - 1 && Base.Kind != EKind::Flame) break;
							FTry Next = Best;
							Move(Next, P, Way);
							Next.Look.V[4] = FMath::Clamp(Next.Look.V[4], FMath::Loge(.25), FMath::Loge(2.));
							Draw_(Next);
							++Drawn_;
							if (Worst(Next) >= Worst(Best)) continue;
							Best = Next;
							break;
						}
				}
				// The color last, alone, in smaller steps; each part's brightness follows where the new hue changes it.
				for (int32 Hue_ = 0; Hue_ < 8 && Best.Steps_ > 3; ++Hue_)
				{
					FTry Next = Best;
					Recolor(Next);
					const float Way = Hue_ < 3 ? 1.f : .5f;
					Next.Tint = FLinearColor(FMath::Lerp(Best.Tint.R, Next.Tint.R, Way), FMath::Lerp(Best.Tint.G, Next.Tint.G, Way), FMath::Lerp(Best.Tint.B, Next.Tint.B, Way));
					Draw_(Next);
					for (int32 P : {0, 2}) Next.Look.V[P] -= .6 * Next.Off[1] * .1;
					Draw_(Next);
					Drawn_ += 2;
					const bool bSizes = FMath::Max(FMath::Max3(FMath::Abs(Next.Off[0]), FMath::Abs(Next.Off[1]), FMath::Abs(Next.Off[2])), FMath::Abs(Next.Off[3])) < FMath::Max(1.7, FMath::Max(FMath::Max3(FMath::Abs(Best.Off[0]), FMath::Abs(Best.Off[1]), FMath::Abs(Best.Off[2])), FMath::Abs(Best.Off[3])));
					if (Next.Steps_ < Best.Steps_ && bSizes) Best = Next;
				}
				Values = ValuesOf(Best.Look, Base, Best.Tint);
				Values.Lift = Base.Kind == EKind::Flame ? Best.Lift : 0.f;
				Values.bTuned = true;
				Values.Name = Name;
				Values.bTwinkle = Entry ? Entry->bTwinkle : true;
				Fitted.Kinds.Add(Key(Kind.Setup, Kind.bRoom), Values);
				Sprite = Valued(Base, Values);
				DrawFar(&Sprite);
				MatchFar = Average(1);
				const FSeen Got = Measure(MatchFar, Crop, Pixel, bRoom ? Bare : Empty);
				FitTsv += FString::Printf(TEXT("%d\t%s\t%s\t%s\t%d\t%.2f\t%.4f\t%.4f\t%.4f\t%.4f\t%.3f\t%s\t%.4f\t%.4f\t%s\t%.3f\t%.3f\t%.3f\t%.3f\t%d\t%.3f\n"), Plan.Kind, *Id, *Name, *GroupOf(Kind), Drawn_, Best.Cost,
					Best.Look.Core(), Best.Look.CoreRadius(), Best.Look.Halo(), Best.Look.HaloRadius(), Best.Look.Height(), *Hex(Sprite.Color), Base.Brightness, Base.Radius, *Hex(Base.Color),
					Got.Half / FMath::Max(NearSeen.Half, 1.e-4f), Got.Peak / NearSeen.Peak, Got.Thirtieth / FMath::Max(NearSeen.Thirtieth, 1.e-4f), Got.HaloLevel / FMath::Max(NearSeen.HaloLevel, 1.e-5f), Best.Steps_, Got.Sum / FMath::Max(NearSeen.Sum, 1.e-3));
			}
		}
		// A light with no flame has no near light to fit: what its values are on top of, for the look of the kind most like it (Make-FarLightsMatch.py).
		if (Options.bFit && !Kind.bFlame && !bRoom)
			FitTsv += FString::Printf(TEXT("%d\t%s\t%s\t%s\t-1\t\t\t\t\t\t\t%s\t%.4f\t%.4f\t%s\t\t\t\t\t\t\n"), Plan.Kind, *Id, *Name, *GroupOf(Kind), *Hex(Found->Color), Found->Brightness, Found->Radius, *Hex(Found->Color));
		if (bRoom)
		{
			// A room light where the far rooms end is one or two pixels: what counts is all its light and its color. The client's rooms are
			// taken from RoomFlux, their light seen through the opening against the same view with the rooms hidden, at night and at midday,
			// and carried to the far rooms' end by the square of the distance (the client's rooms have no fog at night).
			DrawFar(nullptr);
			Stand(RoomFlux);
			struct FFlux { double Sum = 0.; FLinearColor Color = FLinearColor::Black; float Radius = 0.f; } Flux_[2];
			for (const bool bDay : {false, true})
			{
				if (bDay) Shine(*Dat, *Sun, SkyAt(*Dat, .5f), false);
				Near_(1.f);
				const TArray<FLinearColor> On = Average(1);
				Near_(0.f);
				const TArray<FLinearColor> Off = Average(1);
				if (bDay) Shine(*Dat, *Sun, Fog, true);
				FFlux& One = Flux_[bDay];
				TArray<float> Levels;
				for (int32 P = 0; P < On.Num(); ++P)
				{
					const FLinearColor C = On[P] - Off[P];
					One.Sum += (double(C.R) + C.G + C.B) / 3.;
					One.Color += FLinearColor(C.R, C.G, C.B, 0.f);
					Levels.Add(FMath::Max3(C.R, C.G, C.B));
				}
				TArray<float> Sorted = Levels;
				Sorted.Sort([](float A, float B) { return A > B; });
				const float Top = Sorted.Num() > 20 ? Sorted[20] : 0.f;
				int32 Lit = 0;
				for (const float L : Levels) Lit += L > .3f * Top && Top > .002f;
				One.Radius = FMath::Sqrt(Lit / UE_PI) * MetersAPixel(RoomFlux);
				One.Color = FLinearColor(FMath::Max(One.Color.R, 0.f), FMath::Max(One.Color.G, 0.f), FMath::Max(One.Color.B, 0.f), 0.f);
				SavePicture(Options.Out / FString::Printf(TEXT("crops/%03d_%s_room_%s.png"), Plan.Kind, *Id, bDay ? TEXT("day") : TEXT("night")), On, Crop, Crop);
			}
			const double Carried = FMath::Square(double(RoomFlux) / Cut), Wanted_ = Flux_[0].Sum * Carried;
			// The far light alone: what stands around this one opening is not the kind's.
			for (AActor* Actor : Made) if (IsValid(Actor)) Actor->Destroy();
			Made.Reset();
			Scripts.Reset();
			Bare = Empty;
			Stand(Cut);
			double GotSum = 0.;
			FLinearColor GotColor = FLinearColor::Black;
			auto SeeFar = [&](const FSprite& Now)
			{
				DrawFar(&Now);
				const FSeen Seen = Measure(Camera.Shot(*F.World, Middle(), FitSettled, Still), Crop, MetersAPixel(Cut), Empty);
				// The dim surroundings add their noise over the whole crop: the light's own sum is taken close to it.
				GotSum = Seen.Close;
				GotColor = Seen.CloseColor;
			};
			int32 Drawn_ = 0;
			if (Options.bFit && Wanted_ > 2.e-3)
			{
				FSprite Base = *Found;
				Base.FadeEnd = Sprite.FadeEnd;
				Base.FadeStart = Sprite.FadeStart;
				FLook Look;
				const double Radius = FMath::Clamp(double(Flux_[0].Radius), .3, 4.);
				Look.V[1] = FMath::Loge(Radius);
				Look.V[3] = FMath::Loge(Radius / CoreShare);
				Look.V[2] = FMath::Loge(NoPart * .5);
				Look.V[0] = FMath::Loge(.2);
				FLinearColor Tint = FLinearColor::White;
				const FLinearColor Aim = PersonalFarLightsFlames::FullLevel(Flux_[0].Color);
				for (; Drawn_ < 9; ++Drawn_)
				{
					SeeFar(Valued(Base, ValuesOf(Look, Base, Tint)));
					const double Ratio = Wanted_ / FMath::Max(GotSum, 1.e-5);
					const FLinearColor Now = PersonalFarLightsFlames::FullLevel(GotColor);
					if (FMath::Abs(Ratio - 1.) < .04 && Drawn_ >= 4) break;
					Look.V[0] = FMath::Clamp(Look.V[0] + FMath::Clamp(FMath::Loge(Ratio) * .8, -1.5, 1.5), FMath::Loge(NoPart * 1.01), FMath::Loge(60.));
					auto Part = [](float A, float B) { return FMath::Clamp((A + 1.e-3f) / (B + 1.e-3f), .6f, 1.6f); };
					Tint = FLinearColor(Tint.R * Part(Aim.R, Now.R), Tint.G * Part(Aim.G, Now.G), Tint.B * Part(Aim.B, Now.B));
					const float Strongest = FMath::Max3(Base.Color.R, Base.Color.G, Base.Color.B), Least = .01f * Strongest;
					const float Most = FMath::Max3(Tint.R * FMath::Max(Base.Color.R, Least), Tint.G * FMath::Max(Base.Color.G, Least), Tint.B * FMath::Max(Base.Color.B, Least));
					if (Most > 1.e-6f) Tint *= Strongest / Most;
				}
				Values = ValuesOf(Look, Base, Tint);
				Values.bTuned = true;
				Values.Name = Name;
				Values.bTwinkle = Entry ? Entry->bTwinkle : true;
				Fitted.Kinds.Add(Key(Kind.Setup, true), Values);
				Sprite = Valued(Base, Values);
				FitTsv += FString::Printf(TEXT("%d\t%s\t%s\t%s\t%d\t0\t%.4f\t%.4f\t0\t%.4f\t1\t%s\t%.4f\t%.4f\t%s\t\t\t\t\t\t%.3f\n"), Plan.Kind, *Id, *Name, *GroupOf(Kind), Drawn_, Look.Core(), Look.CoreRadius(), Look.HaloRadius(),
					*Hex(Sprite.Color), Base.Brightness, Base.Radius, *Hex(Base.Color), GotSum / Wanted_);
			}
			// No light of the client's through this opening: what its values are on top of, for the look of the room kind most like it.
			else if (Options.bFit)
				FitTsv += FString::Printf(TEXT("%d\t%s\t%s\t%s\t-1\t\t\t\t\t\t\t%s\t%.4f\t%.4f\t%s\t\t\t\t\t\t\n"), Plan.Kind, *Id, *Name, *GroupOf(Kind), *Hex(Found->Color), Found->Brightness, Found->Radius, *Hex(Found->Color));
			SeeFar(Sprite);
			const double NightSum = GotSum;
			const FString NightColor = Hex(GotColor);
			// By day: the same far light at its day level.
			Instance->SetScalarParameterValue(TEXT("RoomGain"), With.Strength * DayGain(0.f, With.RoomDay));
			SeeFar(Sprite);
			Instance->SetScalarParameterValue(TEXT("RoomGain"), With.Strength);
			RoomsTsv += FString::Printf(TEXT("%d\t%s\t%s\t%.2f\t%.5f\t%.5f\t%s\t%s\t%.5f\t%.5f\n"), Plan.Kind, *Id, *Name, Flux_[0].Radius, Wanted_, NightSum, *Hex(Flux_[0].Color), *NightColor, Flux_[1].Sum * Carried, GotSum);
			DrawFar(&Sprite);
			MatchFar = Average(1);
		}
		double OnGround = 0.;
		if (!bRoom)
		{
			Ground->SetVisibility(true);
			FarGround = Average(1);
			DrawFar(nullptr);
			BareGround = Average(1);
			Ground->SetVisibility(false);
			// What the ground adds, and where: the mask of the pictures with the ground.
			OnGround = (SumOf(NearGround) - SumOf(BareGround)) - (SumOf(MatchNear) - SumOf(Bare));
			TArray<FLinearColor> Mask;
			for (int32 P = 0; P < NearGround.Num() && P < MatchNear.Num(); ++P)
			{
				const FLinearColor Apart = NearGround[P] - MatchNear[P];
				Mask.Add(FMath::Max3(FMath::Abs(Apart.R), FMath::Abs(Apart.G), FMath::Abs(Apart.B)) > .003f ? FLinearColor::Black : FLinearColor::White);
			}
			SavePicture(Options.Out / FString::Printf(TEXT("crops/%03d_%s_match_near_ground.png"), Plan.Kind, *Id), NearGround, Crop, Crop);
			SavePicture(Options.Out / FString::Printf(TEXT("crops/%03d_%s_match_far_ground.png"), Plan.Kind, *Id), FarGround, Crop, Crop);
			SavePicture(Options.Out / FString::Printf(TEXT("crops/%03d_%s_match_mask.png"), Plan.Kind, *Id), Mask, Crop, Crop);
		}
		Keep(EView::MatchNear, Cut, MatchNear, bRoom ? Bare : Empty, bRoom ? TEXT("its building's lit rooms alone, where the far rooms end") : TEXT("the client's light alone, share 1"), OnGround);
		Keep(EView::MatchFar, Cut, MatchFar, bRoom ? Bare : Empty, bRoom ? TEXT("the far light alone") : TEXT("the far light and the object without its flame, share 0: a lantern's glass shines in both"));

		// The handoff: through the band toward the light, both as the game mixes them at each distance.
		if (Options.bSequence && Object && Object->ScriptComponent && Kind.bFlame)
		{
			auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
			for (int32 N = 0; N < SequenceFrames; ++N)
			{
				const float Away = FMath::Lerp(Cut + SequenceBeyond, Cut - With.HandoffBand - SequenceBeyond, float(N) / (SequenceFrames - 1));
				Stand(Away);
				double OnGround_ = 0.;
				auto Take = [&](float Share, bool bFar)
				{
					Near_(Share);
					const float PointEnd = PersonalFarLightsNear::PointEnd(), Left = PersonalFarLightsNear::Fade(Away * 100.f, PointEnd);
					const bool bLit = Pool && Share > 0.f && Pool->GetVisibleLightCount(Object->ScriptComponent) > 0;
					const float Core = PersonalFarLightsHandoff::NearCore(0.f, Share, Sprite.bPoint, bLit, Left, 1.f, .1f);
					FSprite Mixed = Sprite;
					// As UPersonalFarLightsSubsystem::LeftOver.
					const float LeftCore = PersonalFarLightsHandoff::FarLight(Core), Left_ = PersonalFarLightsHandoff::FarLight(Sprite.bPoint ? FMath::Min(Share, Core) : Share);
					Mixed.Far = FMath::Max(LeftCore, Left_);
					Mixed.CoreStrength *= LeftCore / FMath::Max(Mixed.Far, 1.e-4f);
					Mixed.HaloStrength *= Left_ / FMath::Max(Mixed.Far, 1.e-4f);
					DrawFar(bFar ? &Mixed : nullptr);
					const TArray<FLinearColor> With_ = Average(2 * Shots);
					// A lamp's light on the ground around it, which fades with it: what the ground adds to the picture.
					OnGround_ = 0.;
					if (Sprite.bPoint)
					{
						Ground->SetVisibility(true);
						OnGround_ = SumOf(Average(1)) - SumOf(With_);
						Ground->SetVisibility(false);
					}
					DrawFar(nullptr);
					return Measure(With_, Crop, MetersAPixel(Away), Empty);
				};
				const float Share = PersonalFarLightsHandoff::Near(Away, Cut, With.HandoffBand);
				const FSeen Both = Take(Share, true);
				const double GroundNow = OnGround_;
				// The two alone at the ends and in the middle: what the mix may not leave.
				const bool bAlone = N == 0 || N == SequenceFrames / 2 || N == SequenceFrames - 1;
				// The client's flame alone at every step: how much it flickers by itself.
				const FSeen NearAlone = Take(1.f, false), FarAlone = bAlone ? Take(0.f, true) : FSeen();
				const double Scale = FMath::Square(double(Away) / Cut);
				SequenceTsv += FString::Printf(TEXT("%d\t%s\t%s\t%d\t%.2f\t%.4f\t%.4f\t%.5f\t%s\t%s\t%.4f\n"), Plan.Kind, *Id, *Name, N, Away, Share, Both.Sum * Scale, Both.Peak,
					*FString::Printf(TEXT("%.4f"), NearAlone.Sum * Scale), bAlone ? *FString::Printf(TEXT("%.4f"), FarAlone.Sum * Scale) : TEXT(""), GroundNow * Scale);
			}
		}

		// The far light alone from here: the client's object, its building and their lights are taken away.
		if (Object)
		{
			if (Object->ScriptComponent) Object->ScriptComponent->StopAllEffects();
			Object->Destroy();
			Object = nullptr;
		}
		for (AActor* Actor : Made) if (IsValid(Actor)) Actor->Destroy();
		Made.Reset();
		Scripts.Reset();
		DrawFar(&Sprite);
		const TPair<EView, float> FarViews[] = {{EView::PastCut, Cut + PastMargin}, {EView::At300, 300.f}, {EView::At1000, 1000.f}, {EView::At3000, 3000.f}, {EView::AtReach, ReachMeters}};
		for (const TPair<EView, float>& Far : FarViews)
		{
			Stand(Far.Value);
			Go(1);
			Keep(Far.Key, Far.Value, Average(1), Empty, bRoom && Far.Value < Sprite.FadeStart ? TEXT("a room light: not drawn here by design (fades in from 0.8 of the far rooms' end)") : TEXT(""));
		}
		Lights->ClearAllMeshSections();
		if (Object)
		{
			if (Object->ScriptComponent) Object->ScriptComponent->StopAllEffects();
			Object->Destroy();
		}
		for (AActor* Actor : Made) if (IsValid(Actor)) Actor->Destroy();
		++Hosted[bRoom ? 1 : 0];
	}
	Lights->ClearAllMeshSections();
	Ground->SetVisibility(false);
	if (Options.bFit)
	{
		FFileHelper::SaveStringToFile(FitTsv, *(Options.Out / TEXT("fit.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		FFile File;
		File.Table = Fitted;
		Test.TestTrue(TEXT("The fitted values are written"), Write(Options.Out / TEXT("FarLights_fit.json"), File));
	}
	FFileHelper::SaveStringToFile(RoomsTsv, *(Options.Out / TEXT("rooms.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	if (Options.bSequence) FFileHelper::SaveStringToFile(SequenceTsv, *(Options.Out / TEXT("sequence.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Test.TestTrue(TEXT("The table is written"), FFileHelper::SaveStringToFile(Tsv, *(Options.Out / TEXT("kinds.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	if (!Options.Probe.IsEmpty() || Options.Part == 0)
	{
		if (!Options.Probe.IsEmpty()) FFileHelper::SaveStringToFile(ProbeTsv, *(Options.Out / TEXT("probe.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		// Every outdoor light (of the probed kinds, with a probe), for a visit in the real client: where it is drawn (a flame's brightest point) and its object, in the landblock's meters.
		FString Places = TEXT("setup\tlandblock\tx\ty\tz\tobject_x\tobject_y\tobject_z\tcut_m\n");
		for (int32 I = 0; I < Index.Lights.Num(); ++I)
		{
			const int32 K = Index.Kind.IsValidIndex(I) ? Index.Kind[I] : INDEX_NONE;
			if (!Index.Kinds.IsValidIndex(K) || Index.Kinds[K].bRoom || (!Options.Probe.IsEmpty() && !Options.Probe.Contains(Index.Kinds[K].Setup))) continue;
			if (Index.Lights[I].Source >= PersonalWorldIndex::ESource::OpenRoom || (Index.Inside.IsValidIndex(I) && Index.Inside[I])) continue;
			const PersonalFarLightsFlames::FFlame* Flame = Index.FlameOf.IsValidIndex(I) && Index.Flames.IsValidIndex(Index.FlameOf[I]) ? &Index.Flames[Index.FlameOf[I]] : nullptr;
			const FVector3f At = Flame ? Flame->Core : Index.Lights[I].Place;
			const FVector3f Object = Index.Object.IsValidIndex(I) ? Index.Object[I] : Index.Lights[I].Place;
			Places += FString::Printf(TEXT("%08X\t%04X\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.1f\n"), Index.Kinds[K].Setup, Index.Lights[I].Landblock, At.X, At.Y, At.Z, Object.X, Object.Y, Object.Z,
				Flame ? Flame->Reach : PersonalFarLightsFlames::DefaultReach);
		}
		FFileHelper::SaveStringToFile(Places, *(Options.Out / TEXT("places.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	// The towns, each from 100 m behind and 30 m over its lamp with the most others within 100 m, facing the way with the most far lights; at night and at midday.
	FString TownsTsv = TEXT("town\ttime\tmean\tbright_points\tbright_light\tsprites\teye\tyaw\tpicture\n");
	if (Options.bTowns)
		for (const FTown& Town : Towns)
		{
			FGameWorld T;
			auto* TownDat = T.Game->GetSubsystem<UACEDatSubsystem>();
			if (!TownDat || !TownDat->LoadDatDirectory(Directory)) continue;
			int32 Rooms = 0;
			for (int32 X = Town.X - 1; X <= Town.X + 1; ++X)
				for (int32 Y = Town.Y - 1; Y <= Town.Y + 1; ++Y) LoadBlock(*T.World, *TownDat, X, Y, &Rooms);
			const TArray<UACEScriptComponent*> TownScripts = ScriptsOf(T.World);
			FVector Eye = FACEPosition::AceVectorToUnreal(FVector((Town.X + .5) * 192., (Town.Y + .5) * 192., 0.), 100.f);
			int32 Most = -1;
			for (const UACEScriptComponent* Script : TownScripts)
			{
				const FVector Lamp = Script->GetOwner()->GetActorLocation();
				int32 Around = 0;
				for (const UACEScriptComponent* Other : TownScripts) Around += FVector::Dist(Lamp, Other->GetOwner()->GetActorLocation()) < 10000.;
				if (Around <= Most) continue;
				Most = Around;
				Eye = Lamp;
			}
			const FVector Lamp = Eye;
			FRules Town_ = Rules(With);
			Town_.Reach = FMath::RoundToInt32(ACERuntimeOptions::Get(TEXT("PersonalFarTerrainRadius")));
			Town_.RoomsEnd = RoomsEnd;
			TArray<FSprite> TownSprites;
			Build(Index, FIntPoint(Town.X, Town.Y), Town_, TownSprites);
			// The way of the four with the most far lights in view.
			int32 Best = 0, BestCount = -1;
			for (int32 Way = 0; Way < 4; ++Way)
			{
				const FVector Look = FRotator(0., 90. * Way, 0.).Vector();
				int32 Count = 0;
				for (const FSprite& S : TownSprites)
				{
					const FVector To = (FACEPosition::AceVectorToUnreal(S.Place, 100.f) - Lamp).GetSafeNormal2D();
					Count += FVector::DotProduct(To, Look) > UE_HALF_SQRT_2;
				}
				if (Count > BestCount) { BestCount = Count; Best = Way; }
			}
			// Back 100 m from that lamp and 30 m over it, looking at it: the town in view, over the hills around it.
			Eye = Lamp - FRotator(0., 90. * Best, 0.).Vector() * 10000. + FVector(0., 0., 3000.);
			const FRotator Turn = (Lamp - Eye).Rotation();
			auto* TownHolder = T.World->SpawnActor<AActor>();
			FMesh Mesh;
			MakeMesh(TownSprites, FIntPoint(Town.X, Town.Y), 100.f, Mesh);
			auto* FarMesh = NewObject<UProceduralMeshComponent>(TownHolder);
			TownHolder->SetRootComponent(FarMesh);
			FarMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			FarMesh->SetCastShadow(false);
			FarMesh->bNeverDistanceCull = true;
			FarMesh->SetBoundsScale(1.5f);
			FarMesh->RegisterComponent();
			FarMesh->SetWorldLocation(Origin(FIntPoint(Town.X, Town.Y), 100.f));
			FarMesh->CreateMeshSection(0, Mesh.Vertices, Mesh.Triangles, Mesh.Normals, Mesh.Corner, Mesh.Core, Mesh.Halo, Mesh.Fade, Mesh.Colors, Mesh.Tangents, false);
			auto* TownInstance = UMaterialInstanceDynamic::Create(Material, TownHolder);
			FarMesh->SetMaterial(0, TownInstance);
			auto* TownSun = NewObject<UDirectionalLightComponent>(TownHolder);
			TownSun->SetMobility(EComponentMobility::Movable);
			TownSun->SetIntensity(3.f);
			TownSun->SetCastShadows(true);
			TownSun->RegisterComponent();
			TownSun->SetWorldRotation(FRotator(-65., 40., 0.));
			FCamera TownCamera(*TownHolder, Wide, High, Wide == ClientWide ? ClientFOV : 90.f, 0.f);
			PersonalFarLightsNear::FReach TownReach;
			for (const bool bDay : {false, true})
			{
				Shine(*TownDat, *TownSun, SkyAt(*TownDat, bDay ? .5f : 0.f), false);
				SetParameters(*TownInstance, With, bDay ? Darkness(.5f) : 1.f, 100.f, WallsEnd(Town_.Reach));
				Frames(T, Eye, Turn, TownReach, With, TownScripts, 30);
				TownCamera.Capture->SetWorldLocationAndRotation(Eye, Turn);
				const TArray<FLinearColor> Pixels = TownCamera.Shot(*T.World);
				const FString File = FString::Printf(TEXT("towns/%s_%s.png"), Town.Name, bDay ? TEXT("midday") : TEXT("night"));
				SavePicture(Options.Out / File, Pixels, Wide, High);
				// Bright points: pixels at 0.6 or more that are the brightest within 2 pixels; their light, every pixel at 0.6 or more.
				double Mean = 0., BrightLight = 0.;
				int32 Points = 0;
				auto At = [&](int32 X, int32 Y) { const FLinearColor& C = Pixels[Y * Wide + X]; return FMath::Max3(C.R, C.G, C.B); };
				if (Pixels.Num() == Wide * High)
					for (int32 Y = 0; Y < High; ++Y)
						for (int32 X = 0; X < Wide; ++X)
						{
							const FLinearColor& C = Pixels[Y * Wide + X];
							const float L = FMath::Max3(C.R, C.G, C.B);
							Mean += (double(C.R) + C.G + C.B) / 3. / (double(Wide) * High);
							if (L < .6f) continue;
							BrightLight += L;
							bool bTop = true;
							for (int32 DY = -2; DY <= 2 && bTop; ++DY)
								for (int32 DX = -2; DX <= 2 && bTop; ++DX)
								{
									const int32 NX = X + DX, NY = Y + DY;
									if ((DX || DY) && NX >= 0 && NY >= 0 && NX < Wide && NY < High && (At(NX, NY) > L || (At(NX, NY) == L && (DY < 0 || (DY == 0 && DX < 0))))) bTop = false;
								}
							Points += bTop;
						}
				TownsTsv += FString::Printf(TEXT("%s\t%s\t%.5f\t%d\t%.1f\t%d\t%s\t%d\t%s\n"), Town.Name, bDay ? TEXT("midday") : TEXT("night"), Mean, Points, BrightLight, TownSprites.Num(), *Eye.ToString(), 90 * Best, *File);
				Note(FString::Printf(TEXT("Town %s at %s: mean %.4f, %d bright points, their light %.0f; %d far lights; %d rooms"), Town.Name, bDay ? TEXT("midday") : TEXT("night"), Mean, Points, BrightLight, TownSprites.Num(), Rooms));
			}
			TownReach.Release();
		}
	FFileHelper::SaveStringToFile(TownsTsv, *(Options.Out / TEXT("towns.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	// The header: every setting, so a later run is the same.
	FString Header;
	auto Line = [&](const FString& Key, const FString& Value) { Header += Key + TEXT("\t") + Value + TEXT("\n"); };
	Line(TEXT("commit"), Options.Commit);
	Line(TEXT("date"), FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M")));
	Line(TEXT("gpu"), GRHIAdapterName);
	Line(TEXT("picture"), FString::Printf(TEXT("%d x %d, field of view %.0f degrees, crop %d x %d around the light"), Wide, High, FOV, Crop, Crop));
	Line(TEXT("post"), FString::Printf(TEXT("SCS_FinalColorLDR (the picture as shown, with the client's pass for additive particles), measured as linear light; the client's exposure (0.36 on the scene, not on the flame pictures) and temporal anti-aliasing (%d frames a picture); no motion blur, no depth of field"), Settled));
	Line(TEXT("scalability"), TEXT("Cinematic (all groups 4) for the run"));
	Line(TEXT("time"), TEXT("night (Night 1) for the kinds; the towns at night and at midday (a sun of 3 at 65 degrees, as the far lights' cost test)"));
	Line(TEXT("sky"), TEXT("none drawn: the background is black; the AC2 sky is not built offscreen"));
	Line(TEXT("fog"), FString::Printf(TEXT("start %.0f m, end %.0f m, amount %.2f: the retail Clear forecast at midnight (%s: %.0f to %.0f m), its end x4 (clear), within Max Fog Distance %d landblocks"),
		Fog.Start / 100.f, Fog.End / 100.f, Fog.Amount, Fog.bFound ? TEXT("from the region") : TEXT("not found, defaults"), Fog.KeyStart, Fog.KeyEnd, PersonalFog::MaxLandblocks()));
	Line(TEXT("options"), TEXT("every option at its default (the run's own settings file); Far Lights on; FarLights.json as shipped"));
	Line(TEXT("file"), FilePath());
	Line(TEXT("changed"), Changed.IsEmpty() ? TEXT("nothing") : FString::Join(Changed, TEXT("; ")));
	for (const TCHAR* Name : GlobalNames())
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*(FString(TEXT("personal.FarLights.")) + Name))) Line(FString(TEXT("personal.FarLights.")) + Name, Variable->GetString());
	Line(TEXT("views"), FString::Printf(TEXT("near: %.0f m before the flame's cut (the client's own object, flame and point light; a room's building at a real opening, %.0f m out); past_cut: %.0f m past it (the far light alone); 300m; 1km; 3km; reach: %.0f m; match_near, match_far: one camera at the cut (a room: the far rooms' end), the client's light alone and the far light alone. The view without the light is taken away before every measure"), With.HandoffBand + NearMargin, RoomNear, PastMargin, ReachMeters));
	Line(TEXT("ground"), TEXT("flat, 4 km across, the engine's basic material, under the objects (not at a room's real place); hidden for every measure, shown in the pictures *_ground.png; match_mask.png: black where the ground is lit"));
	Line(TEXT("kinds"), FString::Printf(TEXT("%d in the index (%d with start values); %d hosted as objects, %d at real openings, %d not hosted"), Index.Kinds.Num(), Started_, Hosted[0], Hosted[1], Hosted[2]));
	for (const FString& Why : NotHosted) Line(TEXT("not hosted"), Why);
	Line(TEXT("seconds"), FString::Printf(TEXT("%.0f"), FPlatformTime::Seconds() - Started));
	Test.TestTrue(TEXT("The header is written"), FFileHelper::SaveStringToFile(Header, *(Options.Out / TEXT("header.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	Note(FString::Printf(TEXT("Run written to %s: %d kinds as objects, %d at openings, %d not hosted; %.0f s"), *Options.Out, Hosted[0], Hosted[1], Hosted[2], FPlatformTime::Seconds() - Started));
	return true;
}
#endif
