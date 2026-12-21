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
#include "UObject/UObjectIterator.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "Tests/ACETestDatDirectory.h"

namespace PersonalLightRange
{
	using namespace PersonalFarLights;
	using PersonalFarLightsTable::FKindValues;

	/** The picture: the game's view at 1920 x 1080 with a 90 degree field of view; a crop around the light in the middle. */
	constexpr int32 Wide = 1920, High = 1080, Crop = 192;
	constexpr float FOV = 90.f;
	/** Meters before the cut for the near view (inside the handoff band's start), past it for the far one. */
	constexpr float NearMargin = 2.f, PastMargin = 5.f;
	/** A room light's near view: this far out from its opening. */
	constexpr float RoomNear = 40.f;
	constexpr int32 Warm = 90, Shots = 4, Between = 5;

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
		int32 BudgetBefore = Budget ? Budget->GetInt() : 0;
		float DistanceBefore = Distance ? Distance->GetFloat() : 0.f, SmallBefore = Small ? Small->GetFloat() : 0.f;
		~FClientVariables()
		{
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
	 * The capture: the picture as the game shows it (SCS_FinalColorLDR, 8 bits in display color), with a fixed exposure; no temporal or
	 * other anti-aliasing, so one frame is whole. Only this source gets the client's own pass for additive particles (ACERetailParticleView:
	 * they are composited after the tone mapping, in display color); a capture of linear light draws the client's flames far too dim.
	 * Read back as linear light (the display's colors made linear), as a screenshot of the client is measured.
	 */
	struct FCamera
	{
		UTextureRenderTarget2D* Target = nullptr;
		USceneCaptureComponent2D* Capture = nullptr;
		FCamera(AActor& Holder, int32 Width, int32 Height)
		{
			Target = NewObject<UTextureRenderTarget2D>(&Holder);
			Target->InitCustomFormat(Width, Height, PF_B8G8R8A8, false);
			Capture = NewObject<USceneCaptureComponent2D>(&Holder);
			Capture->TextureTarget = Target;
			Capture->FOVAngle = FOV;
			Capture->CaptureSource = SCS_FinalColorLDR;
			Capture->bCaptureEveryFrame = false;
			Capture->bCaptureOnMovement = false;
			Capture->bAlwaysPersistRenderingState = true;
			for (auto Off : {&FEngineShowFlags::SetTemporalAA, &FEngineShowFlags::SetAntiAliasing, &FEngineShowFlags::SetMotionBlur, &FEngineShowFlags::SetFog,
				&FEngineShowFlags::SetAtmosphere, &FEngineShowFlags::SetDepthOfField})
				(Capture->ShowFlags.*Off)(false);
			FPostProcessSettings& Post = Capture->PostProcessSettings;
			Post.bOverride_AutoExposureMethod = true;
			Post.AutoExposureMethod = AEM_Manual;
			Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
			Post.AutoExposureApplyPhysicalCameraExposure = false;
			Post.bOverride_AutoExposureBias = true;
			Post.AutoExposureBias = 0.f;
			Capture->RegisterComponent();
		}
		/** The picture, or a part of it. Twice: the first may wait on shaders. */
		TArray<FLinearColor> Shot(UWorld& World, FIntRect Rect = FIntRect(0, 0, 0, 0))
		{
			TArray<FColor> Colors;
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
#if WITH_EDITOR
				if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
#endif
				World.SendAllEndOfFrameUpdates();
				Capture->CaptureScene();
				FlushRenderingCommands();
				Target->GameThread_GetRenderTargetResource()->ReadPixels(Colors, FReadSurfaceDataFlags(RCM_UNorm), Rect);
			}
			TArray<FLinearColor> Pixels;
			Pixels.Reserve(Colors.Num());
			for (const FColor& Color : Colors) Pixels.Add(FLinearColor::FromSRGBColor(Color));
			return Pixels;
		}
	};

	FIntRect Middle() { return FIntRect(Wide / 2 - Crop / 2, High / 2 - Crop / 2, Wide / 2 + Crop / 2, High / 2 + Crop / 2); }
	float MetersAPixel(float Distance) { return 2.f * Distance * FMath::Tan(FMath::DegreesToRadians(FOV / 2.f)) / Wide; }

	bool SavePicture(const FString& Path, TConstArrayView<FLinearColor> Pixels, int32 Width, int32 Height)
	{
		TArray<FColor> Colors;
		Colors.Reserve(Pixels.Num());
		for (const FLinearColor& Pixel : Pixels) Colors.Add(FLinearColor(FMath::Max(Pixel.R, 0.f), FMath::Max(Pixel.G, 0.f), FMath::Max(Pixel.B, 0.f), 1.f).ToFColor(true));
		return Colors.Num() == Width * Height && FImageUtils::SaveImageByExtension(*Path, FImageView(Colors.GetData(), Width, Height));
	}

	AACERegionSceneryActor* SpawnObject(UWorld& World, UACEDatSubsystem& Dat, uint32 Setup, const FVector& PlaceMeters)
	{
		Dat.GetOrBuildSetupMesh(Setup, 100.f, UACEDatSubsystem::ACEPlacementResting);
		const FTransform Frame(FQuat::Identity, FACEPosition::AceVectorToUnreal(PlaceMeters, 100.f));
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

	/** The fog of a clear night as the sky dome gives it with the far terrain drawn: the retail Clear forecast's key at midnight, its end four times as far (a clear forecast), within Max Fog Distance. In cm. */
	struct FFog { float Start = 0.f, End = 0.f, Amount = 1.f, KeyStart = 0.f, KeyEnd = 0.f; bool bFound = false; };
	FFog ClearNight(UACEDatSubsystem& Dat)
	{
		FFog Fog;
		const FACEDatRegionSky* Sky = Dat.GetRegionSkyInfo();
		const FACEDatSkyDayGroup* Clear = Sky ? Sky->DayGroups.FindByPredicate([](const FACEDatSkyDayGroup& Group) { return Group.DayName == TEXT("Clear"); }) : nullptr;
		if (Clear && !Clear->TimesOfDay.IsEmpty())
		{
			// Midnight is 0: the last key at or before it (the day wraps) and the next one.
			const TArray<FACEDatSkyTimeOfDay>& Keys = Clear->TimesOfDay;
			int32 A = Keys.Num() - 1;
			for (int32 I = 0; I < Keys.Num(); ++I) if (Keys[I].Begin <= 0.f) A = I;
			const int32 B = (A + 1) % Keys.Num();
			const float From = Keys[A].Begin <= 0.f ? Keys[A].Begin : Keys[A].Begin - 1.f, To = Keys[B].Begin > From ? Keys[B].Begin : Keys[B].Begin + 1.f;
			const float Alpha = To > From ? FMath::Clamp(-From / (To - From), 0.f, 1.f) : 0.f;
			Fog.KeyStart = FMath::Lerp(Keys[A].MinWorldFog, Keys[B].MinWorldFog, Alpha);
			Fog.KeyEnd = FMath::Lerp(Keys[A].MaxWorldFog, Keys[B].MaxWorldFog, Alpha);
			Fog.bFound = true;
		}
		float End = (Fog.bFound ? Fog.KeyEnd : 900.f) * 4.f;
		if (PersonalFog::IsLimited()) End = FMath::Min(End, PersonalFog::MaxLandblocks() * PersonalFog::BlockMeters);
		Fog.End = End * 100.f;
		Fog.Start = FMath::Clamp((Fog.bFound ? Fog.KeyStart : 200.f) * 100.f, 0.f, Fog.End - 1.f);
		Fog.Amount = PersonalFog::IsLimited() ? PersonalFog::LimitedFogAmount : 1.f;
		return Fog;
	}

	FString Hex(const FLinearColor& Color) { const FColor C = PersonalFarLightsFlames::FullLevel(Color).ToFColor(true); return FString::Printf(TEXT("%02X%02X%02X"), C.R, C.G, C.B); }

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
			for (int32 I = 0; I < Index.Openings.Num() && Planned.Item == INDEX_NONE; ++I)
				if (Index.OpeningKind[Set].IsValidIndex(I) && Index.OpeningKind[Set][I] == K && Index.Openings[I].Lit[Set].Brightness > 0.f
					&& FVector2f(Index.Openings[I].Normal.X, Index.Openings[I].Normal.Y).Size() > .5f)
					Planned.Item = I;
			Planned.Host = Planned.Item != INDEX_NONE ? EHost::Room : EHost::None;
			if (Planned.Host == EHost::None) Planned.Reason = TEXT("no upright opening is lit by it with these Room Lights");
			continue;
		}
		for (int32 I = 0; I < Index.Lights.Num() && Planned.Item == INDEX_NONE; ++I)
			if (Index.Kind.IsValidIndex(I) && Index.Kind[I] == K && Index.Lights[I].Source < ESource::OpenRoom && !(Index.Inside.IsValidIndex(I) && Index.Inside[I]))
				Planned.Item = I;
		Planned.Host = Planned.Item != INDEX_NONE ? EHost::Object : EHost::None;
		if (Planned.Host == EHost::None) Planned.Reason = TEXT("all its lights stand in rooms");
	}
	return Out;
}

PersonalLightRange::FSeen PersonalLightRange::Measure(TConstArrayView<FLinearColor> Pixels, int32 Width, float InMetersAPixel)
{
	FSeen Seen;
	if (Pixels.IsEmpty()) return Seen;
	TArray<float> Levels;
	Levels.Reserve(Pixels.Num());
	FLinearColor Light = FLinearColor::Black;
	for (const FLinearColor& C : Pixels)
	{
		Levels.Add(FMath::Max3(C.R, C.G, C.B));
		Seen.Sum += (double(C.R) + C.G + C.B) / 3.;
		Light += FLinearColor(FMath::Max(C.R, 0.f), FMath::Max(C.G, 0.f), FMath::Max(C.B, 0.f), 0.f);
	}
	TArray<float> Sorted = Levels;
	Sorted.Sort([](float A, float B) { return A > B; });
	for (int32 I = 0; I < 5 && I < Sorted.Num(); ++I) Seen.Peak += Sorted[I] / 5.f;
	Seen.Color = Light;
	if (Seen.Peak <= 1.e-5f) return Seen;
	int32 Half = 0, Tenth = 0, Thirtieth = 0, Halo = 0;
	double HaloSum = 0.;
	for (const float L : Levels)
	{
		Half += L >= .5f * Seen.Peak;
		Tenth += L >= .1f * Seen.Peak;
		Thirtieth += L >= Seen.Peak / 30.f;
		if (L >= Seen.Peak / 30.f && L < .5f * Seen.Peak)
		{
			++Halo;
			HaloSum += L;
		}
	}
	auto Radius = [&](int32 N) { return FMath::Sqrt(N / UE_PI) * InMetersAPixel; };
	Seen.Half = Radius(Half);
	Seen.Tenth = Radius(Tenth);
	Seen.Thirtieth = Radius(Thirtieth);
	Seen.HaloLevel = Halo > 0 ? float(HaloSum / Halo) : 0.f;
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
	const TArray<FPlanned> Planned = Plan(Index, Each.RoomLights);
	TArray<int32> Only = Options.Only;
	for (const FPlanned& P : Planned)
		if (Options.Probe.Contains(Index.Kinds[P.Kind].Setup) && !Index.Kinds[P.Kind].bRoom) Only.Add(P.Kind);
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
	const FFog Fog = ClearNight(*Dat);
	auto* FogValues = [&]() -> UMaterialParameterCollectionInstance*
	{
		auto* Collection = LoadObject<UMaterialParameterCollection>(nullptr, PersonalSkyVisibility::FogValuesPath);
		return Collection ? F.World->GetParameterCollectionInstance(Collection) : nullptr;
	}();
	if (!Test.TestNotNull(TEXT("The client's fog values"), FogValues)) return false;
	FogValues->SetScalarParameterValue(TEXT("FogStart"), Fog.Start);
	FogValues->SetScalarParameterValue(TEXT("FogEnd"), Fog.End);
	FogValues->SetScalarParameterValue(TEXT("FogAmount"), Fog.Amount);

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
	FCamera Camera(*Holder, Wide, High);
	PersonalFarLightsNear::FReach Reach;
	ON_SCOPE_EXIT { Reach.Release(); };
	FACEDatTextureResolver Textures(&Portal, nullptr);

	FString Tsv = TEXT("kind\tsetup\troom\tname\tlights\ttuned\thost\tview\tdistance_m\tpeak\tr_half_m\tr_tenth_m\tr_30_m\thalo_level\tsum\tcolor\tstrength\tsize\theight\tcore_strength\tcore_size\thalo_strength\thalo_size\ttwinkle\tcrop\tnote\thandoff\n");
	FString ProbeTsv = TEXT("setup\tname\tdistance_m\tframes\tpeak\tsum\temitters\tcut_emitters\tparticles\tpoint_lights\tpool_lights\n");
	int32 Hosted[3] = {};
	TArray<FString> NotHosted;
	for (const FPlanned& Plan : Planned)
	{
		if (!Only.IsEmpty() && !Only.Contains(Plan.Kind)) continue;
		const FKindInfo& Kind = Index.Kinds[Plan.Kind];
		const FKindValues* Entry = Table ? Table->Kinds.Find(Key(Kind.Setup, Kind.bRoom)) : nullptr;
		const FKindValues Values = Drawn(Table ? Table->Of(Kind.Setup, Kind.bRoom) : FKindValues(), Untuned);
		const bool bTuned = Entry && Entry->bTuned;
		const FString Name = Entry && !Entry->Name.IsEmpty() ? Entry->Name : Kind.Name;
		const FString Id = FString::Printf(TEXT("%08X%s"), Kind.Setup, Kind.bRoom ? TEXT("r") : TEXT(""));
		// How the game hands the kind's far light to the client's flame at its real place (filled below for flames).
		FString Handoff = Kind.bRoom ? TEXT("by distance (room)") : TEXT("by distance (no flame)");
		auto Row = [&](EView View, float Distance, const FSeen* Seen, const FString& CropName, const FString& What)
		{
			Tsv += FString::Printf(TEXT("%d\t%s\t%s\t%s\t%d\t%s\t%s\t%s\t%.1f\t"), Plan.Kind, *Id, Kind.bRoom ? TEXT("yes") : TEXT("no"), *Name.Replace(TEXT("\t"), TEXT(" ")), Kind.Count,
				bTuned ? TEXT("yes") : TEXT("no"), Plan.Host == EHost::Object ? (Kind.bFlame ? TEXT("object") : TEXT("object, no flame")) : Plan.Host == EHost::Room ? TEXT("room") : TEXT("none"), ViewName(View), Distance);
			if (Seen) Tsv += FString::Printf(TEXT("%.5f\t%.3f\t%.3f\t%.3f\t%.5f\t%.4f\t%s\t"), Seen->Peak, Seen->Half, Seen->Tenth, Seen->Thirtieth, Seen->HaloLevel, Seen->Sum, *Hex(Seen->Color));
			else Tsv += TEXT("\t\t\t\t\t\t\t");
			Tsv += FString::Printf(TEXT("%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%s\t%s\t%s\t%s\n"), Values.Strength, Values.Size, Values.Height, Values.CoreStrength, Values.CoreSize, Values.HaloStrength, Values.HaloSize,
				Values.bTwinkle ? TEXT("yes") : TEXT("no"), *CropName, *What, *Handoff);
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
		Build(Index, Block, Each, Sprites);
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
			const FString Why = Values.Strength <= 0.f ? TEXT("strength 0 in FarLights.json: switched off, the game draws no far light for it") : TEXT("the game makes no sprite for its light");
			NotHosted.Add(FString::Printf(TEXT("%s %s: %s"), *Id, *Name, *Why));
			for (int32 V = 0; V < Views; ++V) Row(EView(V), 0.f, nullptr, FString(), TEXT("not drawn: ") + Why);
			++Hosted[2];
			continue;
		}
		FSprite Sprite = *Found;
		Sprite.Far = 1.f;
		FIntPoint Center = Block;
		FVector LightUnits, Toward;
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
			// The client's object, unturned, at the world's corner; its flame's brightest point as the far light's place.
			Center = FIntPoint(0, 0);
			Object = SpawnObject(*F.World, *Dat, Kind.Setup, FVector::ZeroVector);
			FVector Core = Sprite.Place - (Sprite.Kind == EKind::Flame ? Sprite.Object : Corner + FVector(Index.Object.IsValidIndex(Plan.Item) ? Index.Object[Plan.Item] : Index.Lights[Plan.Item].Place));
			if (Sprite.Kind == EKind::Flame)
			{
				// The same flame for the unturned object: the brightest point the client's emitters have there.
				FACEDatSetupModel Setup;
				TArray<uint8> Bytes;
				if (Portal.ReadFile(Kind.Setup, Bytes))
				{
					FACEDatCursor Cursor(Bytes);
					if (ACEDatUnpack::UnpackSetupModel(Cursor, Setup))
					{
						TArray<PersonalFarLightsFlames::FEmitter> Emitters;
						PersonalFarLightsFlames::ReadEmitters(Portal, Textures, Setup, Emitters);
						PersonalFarLightsFlames::FFlame Flame;
						bool bPlaced = false;
						if (Kind.bEffect)
						{
							TArray<PersonalFarLightsFlames::FFlame> All;
							PersonalFarLightsFlames::PlaceAll(Emitters, FVector3f::ZeroVector, FQuat4f::Identity, All);
							if (!All.IsEmpty()) { Flame = All[0]; bPlaced = true; }
						}
						else
						{
							FVector3f LightOrigin = FVector3f::ZeroVector;
							for (const auto& Pair : Setup.Lights)
								if (Pair.Value.Intensity > 0.f && Pair.Value.Falloff > 0.f) { LightOrigin = Pair.Value.Origin; break; }
							bPlaced = PersonalFarLightsFlames::Place(Emitters, LightOrigin, FVector3f::ZeroVector, FQuat4f::Identity, Flame);
						}
						if (bPlaced) Core = FVector(Flame.Core);
					}
				}
				Cut = Sprite.Cut;
				Sprite.Object = FVector::ZeroVector;
			}
			else Cut = Sprite.FadeEnd;
			Sprite.Place = Core;
			LightUnits = FACEPosition::AceVectorToUnreal(Core, 100.f);
			// From the east, level with the light (+X is west).
			Toward = FVector(1., 0., 0.);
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

		const float NearAt = bRoom ? RoomNear : FMath::Max(Cut - With.HandoffBand - NearMargin, 5.f);
		const float Distances[Views] = {NearAt, Cut + PastMargin, 300.f, 1000.f};
		FSeen Seen[Views];
		for (int32 V = 0; V < Views; ++V)
		{
			const EView View = EView(V);
			const float Away = Distances[V];
			const FVector Eye = LightUnits - Toward * (Away * 100.);
			const FRotator Turn = Toward.Rotation();
			Camera.Capture->SetWorldLocationAndRotation(Eye, Turn);
			TArray<FLinearColor> Pixels;
			if (View == EView::Near)
			{
				Lights->ClearAllMeshSections();
				Frames(F, Eye, Turn, Reach, With, Scripts, Warm);
				// A flame moves: the mean of a few pictures, a few frames apart.
				for (int32 S = 0; S < Shots; ++S)
				{
					Frames(F, Eye, Turn, Reach, With, Scripts, Between);
					const TArray<FLinearColor> One = Camera.Shot(*F.World, Middle());
					if (Pixels.IsEmpty()) Pixels.SetNumZeroed(One.Num());
					for (int32 P = 0; P < One.Num() && P < Pixels.Num(); ++P) Pixels[P] += One[P] * (1.f / Shots);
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
			}
			else
			{
				Frames(F, Eye, Turn, Reach, With, Scripts, 2);
				FSprite Dark = Sprite;
				Dark.Place += FVector(0., 300., 300.);
				Dark.Brightness = 0.f;
				FMesh Mesh;
				MakeMesh({Sprite, Dark}, Center, 100.f, Mesh);
				Lights->ClearAllMeshSections();
				Lights->SetWorldLocation(Origin(Center, 100.f));
				Lights->CreateMeshSection(0, Mesh.Vertices, Mesh.Triangles, Mesh.Normals, Mesh.Corner, Mesh.Core, Mesh.Halo, Mesh.Fade, Mesh.Colors, Mesh.Tangents, false);
				Lights->SetMaterial(0, Instance);
				Pixels = Camera.Shot(*F.World, Middle());
			}
			Seen[V] = Measure(Pixels, Crop, MetersAPixel(Away));
			const FString CropName = FString::Printf(TEXT("crops/%03d_%s_%s.png"), Plan.Kind, *Id, ViewName(View));
			SavePicture(Options.Out / CropName, Pixels, Crop, Crop);
			FString What;
			if (View == EView::Near) What = bRoom ? TEXT("its building at a real opening, 40 m out") : Kind.bFlame ? TEXT("the client's object, flame and light") : TEXT("the client's object: the client draws no light for it");
			else if (bRoom && Away < Sprite.FadeStart) What = TEXT("a room light: not drawn here by design (fades in from 0.8 of the far rooms' end)");
			Row(View, Away, &Seen[V], CropName, What);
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
	Test.TestTrue(TEXT("The table is written"), FFileHelper::SaveStringToFile(Tsv, *(Options.Out / TEXT("kinds.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	if (!Options.Probe.IsEmpty())
	{
		FFileHelper::SaveStringToFile(ProbeTsv, *(Options.Out / TEXT("probe.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		// Every outdoor light of the probed kinds, for a visit in the real client: where it is drawn (a flame's brightest point) and its object, in the landblock's meters.
		FString Places = TEXT("setup\tlandblock\tx\ty\tz\tobject_x\tobject_y\tobject_z\tcut_m\n");
		for (int32 I = 0; I < Index.Lights.Num(); ++I)
		{
			const int32 K = Index.Kind.IsValidIndex(I) ? Index.Kind[I] : INDEX_NONE;
			if (!Index.Kinds.IsValidIndex(K) || Index.Kinds[K].bRoom || !Options.Probe.Contains(Index.Kinds[K].Setup)) continue;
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
			if (auto* Collection = LoadObject<UMaterialParameterCollection>(nullptr, PersonalSkyVisibility::FogValuesPath))
				if (auto* TownFog = T.World->GetParameterCollectionInstance(Collection))
				{
					TownFog->SetScalarParameterValue(TEXT("FogStart"), Fog.Start);
					TownFog->SetScalarParameterValue(TEXT("FogEnd"), Fog.End);
					TownFog->SetScalarParameterValue(TEXT("FogAmount"), Fog.Amount);
				}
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
			auto* Sun = NewObject<UDirectionalLightComponent>(TownHolder);
			Sun->SetMobility(EComponentMobility::Movable);
			Sun->SetIntensity(3.f);
			Sun->SetCastShadows(true);
			Sun->RegisterComponent();
			Sun->SetWorldRotation(FRotator(-65., 40., 0.));
			FCamera TownCamera(*TownHolder, Wide, High);
			PersonalFarLightsNear::FReach TownReach;
			for (const bool bDay : {false, true})
			{
				Sun->SetVisibility(bDay);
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
	Line(TEXT("post"), TEXT("SCS_FinalColorLDR (the picture as shown, with the client's pass for additive particles), measured as linear light; manual exposure, bias 0, no physical camera exposure; no temporal or other anti-aliasing, no motion blur, no depth of field"));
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
	Line(TEXT("views"), FString::Printf(TEXT("near: %.0f m before the flame's cut (the client's own object, flame and point light; a room's building at a real opening, %.0f m out); past_cut: %.0f m past it (the far light alone); 300m; 1km"), With.HandoffBand + NearMargin, RoomNear, PastMargin));
	Line(TEXT("ground"), TEXT("flat, 4 km across, the engine's basic material, under the objects (not at a room's real place)"));
	Line(TEXT("kinds"), FString::Printf(TEXT("%d in the index (%d with start values); %d hosted as objects, %d at real openings, %d not hosted"), Index.Kinds.Num(), Started_, Hosted[0], Hosted[1], Hosted[2]));
	for (const FString& Why : NotHosted) Line(TEXT("not hosted"), Why);
	Line(TEXT("seconds"), FString::Printf(TEXT("%.0f"), FPlatformTime::Seconds() - Started));
	Test.TestTrue(TEXT("The header is written"), FFileHelper::SaveStringToFile(Header, *(Options.Out / TEXT("header.tsv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	Note(FString::Printf(TEXT("Run written to %s: %d kinds as objects, %d at openings, %d not hosted; %.0f s"), *Options.Out, Hosted[0], Hosted[1], Hosted[2], FPlatformTime::Seconds() - Started));
	return true;
}
#endif
