#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "ACELandblockActor.h"
#include "ACETerrainPresenterComponent.h"
#include "Async/TaskGraphInterfaces.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Dat/ACELandTextureMipProvider.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/ScopeExit.h"
#include "UObject/GarbageCollection.h"
#include "Personal/PersonalFarScenerySubsystem.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalLandScenery.h"
#include "Personal/PersonalLandTextures.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "Tests/ACETestDatDirectory.h"
#include "Tests/Personal/PersonalTestDatFingerprint.h"
#include "TextureResource.h"

namespace PersonalCrossingHitchesTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A game world with the DAT files, the client's terrain presenter and a character that stands where it is put. */
	struct FLandWorld
	{
		UWorld* World;
		UGameInstance* Game;
		UACEDatSubsystem* Dat = nullptr;
		UPersonalLandTexturesSubsystem* Queue = nullptr;
		UACETerrainPresenterComponent* Terrain = nullptr;
		APawn* Pawn = nullptr;
		bool bLoaded = false;
		/** Neither reads nor adds to the player's disk tiles. */
		TUniquePtr<FPersonalTestDatFingerprint> Own;
		FLandWorld()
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
			auto* Player = World->SpawnActor<APlayerController>();
			if (World->GetFirstPlayerController() != Player) World->AddController(Player);
			Pawn = World->SpawnActor<APawn>();
			auto* Root = NewObject<USceneComponent>(Pawn);
			Pawn->SetRootComponent(Root);
			Root->RegisterComponent();
			Player->SetPawn(Pawn);
			Dat = Game->GetSubsystem<UACEDatSubsystem>();
			Queue = World->GetSubsystem<UPersonalLandTexturesSubsystem>();
			bLoaded = Dat && Queue && Dat->LoadDatDirectory(ACETestDatDirectory()) && Dat->EnsureLoaded();
			if (bLoaded) Own = MakeUnique<FPersonalTestDatFingerprint>(*Dat);
			Terrain = NewObject<UACETerrainPresenterComponent>(Player);
			Terrain->LandblockClass = AACELandblockActor::StaticClass();
		}
		~FLandWorld()
		{
			int32 Left = 0;
			if (Own) Own->Clean(Left);
			Game->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			FlushRenderingCommands();
		}
		static uint32 Id(int32 X, int32 Y) { return uint32(X) << 24 | uint32(Y) << 16; }
		void Stand(uint32 Block) { Pawn->SetActorLocation(FACEPosition::AceVectorToUnreal(FVector(((Block >> 24) + .5) * 192., ((Block >> 16 & 0xFF) + .5) * 192., 0.), 100.f)); }
		/** One frame of the client: what workers finished, the presenter, the queue. */
		void Frame()
		{
			++GFrameCounter;
			FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
		}
		bool Meshes(TConstArrayView<uint32> Blocks)
		{
			const double End = FPlatformTime::Seconds() + 60.;
			for (;;)
			{
				Frame();
				bool bAll = true;
				for (uint32 Block : Blocks) bAll &= Dat->RequestLandblockMesh(Block, 100.f) == UACEDatSubsystem::EACELandMeshStatus::Ready;
				if (bAll || FPlatformTime::Seconds() > End) return bAll;
				FPlatformProcess::Sleep(.002f);
			}
		}
	};

	/** The presenter's own members, as its other tests reach them. */
	struct FTerrain : UACETerrainPresenterComponent
	{
		static TMap<int32, TObjectPtr<AACELandblockActor>>& Placed(UACETerrainPresenterComponent& T) { return T.*(&FTerrain::Spawned); }
		static void Sync(UACETerrainPresenterComponent& T, uint32 Cell) { (T.*(&FTerrain::SyncAroundCell))(Cell); }
		static bool& Complete(UACETerrainPresenterComponent& T) { return T.*(&FTerrain::bLastSyncComplete); }
		static int32& Center(UACETerrainPresenterComponent& T) { return T.*(&FTerrain::LastCenterLB); }
		static int32& Staged(UACETerrainPresenterComponent& T) { return T.*(&FTerrain::StagedLoadRadius); }
	};

	struct FVariable
	{
		IConsoleVariable* Variable;
		FString Before;
		FVariable(const TCHAR* Name, const TCHAR* Value) : Variable(IConsoleManager::Get().FindConsoleVariable(Name)), Before(Variable->GetString()) { Variable->SetWithCurrentPriority(Value); }
		~FVariable() { Variable->SetWithCurrentPriority(*Before); }
	};

	TSet<uint32> Codes(UACEDatSubsystem& Dat, uint32 Block)
	{
		TSet<uint32> Out;
		if (const auto* Mesh = Dat.FindLandblockMesh(Block))
			for (const auto& Section : Mesh->Sections) if (!Section.IsEmpty() && Section.SharedBake && Section.HasBakedTexture()) Out.Add(Section.PCode);
		return Out;
	}

	UTexture2D* TextureOf(UMaterialInterface* Material)
	{
		UTexture* Texture = nullptr;
		if (Material) Material->GetTextureParameterValue(TEXT("ACETexture"), Texture);
		return Cast<UTexture2D>(Texture);
	}

	/** A mip as the graphics card has it. */
	TArray<FColor> OnCard(FRHITexture* Texture, int32 Mip)
	{
		TArray<FColor> Out;
		const FIntPoint Size(FMath::Max(1, int32(Texture->GetSizeX()) >> Mip), FMath::Max(1, int32(Texture->GetSizeY()) >> Mip));
		ENQUEUE_RENDER_COMMAND(PersonalReadMip)([&](FRHICommandListImmediate& RHICmdList)
		{
			FTextureRHIRef Copy = RHICmdList.CreateTexture(FRHITextureCreateDesc::Create2D(TEXT("PersonalReadMip"), Size, PF_B8G8R8A8).SetFlags(ETextureCreateFlags::CPUReadback).SetInitialState(ERHIAccess::CopyDest));
			RHICmdList.Transition(FRHITransitionInfo(Texture, ERHIAccess::SRVMask, ERHIAccess::CopySrc));
			FRHICopyTextureInfo Info;
			Info.Size = FIntVector(Size.X, Size.Y, 1);
			Info.SourceMipIndex = Mip;
			RHICmdList.CopyTexture(Texture, Copy, Info);
			RHICmdList.Transition(FRHITransitionInfo(Texture, ERHIAccess::CopySrc, ERHIAccess::SRVMask));
			RHICmdList.SubmitAndBlockUntilGPUIdle();
			void* Data = nullptr;
			int32 Pitch = 0, Rows = 0;
			RHICmdList.MapStagingSurface(Copy, Data, Pitch, Rows);
			if (Data)
			{
				for (int32 Y = 0; Y < Size.Y; ++Y) Out.Append(static_cast<const FColor*>(Data) + int64(Y) * Pitch, Size.X);
				RHICmdList.UnmapStagingSurface(Copy);
			}
		});
		FlushRenderingCommands();
		return Out;
	}
}

/** One material a frame with no budget, nearest the character first, every texture arrives, and nothing is held once nobody asks. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCrossingQueueTest, "ACE.Personal.CrossingHitches.Queue", PersonalCrossingHitchesTests::Flags)
bool FPersonalCrossingQueueTest::RunTest(const FString&)
{
	using namespace PersonalCrossingHitchesTests;
	FLandWorld W;
	if (!TestTrue(TEXT("The DAT files load"), W.bLoaded)) return false;
	const FVariable Budget(TEXT("personal.LandTextures.Budget"), TEXT("0")), Workers(TEXT("personal.LandTextures.Workers"), TEXT("1")), On(TEXT("personal.LandTextures.Queue"), TEXT("1"));
	// The farthest first, so that the order is the queue's.
	const TArray<uint32> Blocks{W.Id(0xB8, 0x78), W.Id(0xB8, 0x76), W.Id(0xB8, 0x75), W.Id(0xB8, 0x74)};
	W.Stand(Blocks.Last());
	if (!TestTrue(TEXT("The landblocks are read"), W.Meshes(Blocks))) return false;
	TSet<uint32> All;
	for (uint32 Block : Blocks) All.Append(Codes(*W.Dat, Block));
	TArray<float> MadeAt;
	W.Queue->MadeAt = &MadeAt;

	{
		const FVariable Off(TEXT("personal.LandTextures.Queue"), TEXT("0"));
		TestTrue(TEXT("Switched off, a landblock is never held up"), PersonalLandTextures::Ready(W.World, *W.Dat, Blocks[0], 100.f));
		TestEqual(TEXT("and nothing is asked for"), W.Queue->Held(), 0);
	}
	const double End = FPlatformTime::Seconds() + 60.;
	int32 Frames = 0, Most = 0;
	W.Queue->Tick(0.f);
	for (bool bAll = false; !bAll && FPlatformTime::Seconds() < End; ++Frames)
	{
		W.Frame();
		const int32 Before = W.Queue->Counts().Made;
		bAll = true;
		for (uint32 Block : Blocks)
		{
			const bool bReady = PersonalLandTextures::Ready(W.World, *W.Dat, Block, 100.f);
			bAll &= bReady;
			if (bReady) for (uint32 Code : Codes(*W.Dat, Block)) if (!W.Dat->HasLandMaterial(Code)) AddError(FString::Printf(TEXT("%08X is ready without %08X"), Block, Code));
		}
		W.Queue->Tick(0.f);
		Most = FMath::Max(Most, W.Queue->Counts().Made - Before);
		FPlatformProcess::Sleep(.0005f);
	}
	TestEqual(TEXT("Every texture asked for is there"), W.Queue->Counts().Made, All.Num());
	TestEqual(TEXT("each asked for once"), W.Queue->Counts().Asked, All.Num());
	TestEqual(TEXT("None waits"), W.Queue->Waiting(), 0);
	TestEqual(TEXT("One a frame with no budget"), Most, 1);
	TestTrue(TEXT("Never more on their way than the engine's memory for it holds"), W.Queue->Counts().MostOnTheWay <= PersonalLandTextures::OnTheWay);
	TestEqual(TEXT("Workers uploaded them all where the graphics interface can"), W.Queue->Counts().Adopted, GRHISupportsAsyncTextureCreation ? All.Num() : 0);
	int32 Wrong = 0;
	for (int32 I = 1; I < MadeAt.Num(); ++I) Wrong += MadeAt[I] < MadeAt[I - 1];
	TestEqual(TEXT("Nearest the character first"), Wrong, 0);
	TestTrue(TEXT("from more than one distance"), MadeAt.Num() > 1 && MadeAt[0] < MadeAt.Last());
	W.Queue->MadeAt = nullptr;
	FPlatformProcess::Sleep(float(PersonalLandTextures::KeptSeconds) + .1f);
	W.Frame();
	W.Queue->Tick(0.f);
	TestEqual(TEXT("What nobody asks for any more is let go"), W.Queue->Held(), 0);
	AddInfo(FString::Printf(TEXT("%d textures in %d frames, the longest %.2f ms"), All.Num(), Frames, W.Queue->Counts().WorstMs));
	return !HasAnyErrors();
}

/** The presenter itself: no landblock is placed before its textures, at a start, a crossing, a teleport and a wider radius; at rest nothing is queued. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCrossingPlaceTest, "ACE.Personal.CrossingHitches.Place", PersonalCrossingHitchesTests::Flags)
bool FPersonalCrossingPlaceTest::RunTest(const FString&)
{
	using namespace PersonalCrossingHitchesTests;
	FLandWorld W;
	if (!TestTrue(TEXT("The DAT files load"), W.bLoaded)) return false;
	const FVariable On(TEXT("personal.LandTextures.Queue"), TEXT("1"));
	W.Dat->SetWorldStreamingAllowed(true);
	auto& Placed = FTerrain::Placed(*W.Terrain);
	auto Fill = [&](const TCHAR* What, uint32 Block, int32 Radius)
	{
		W.Stand(Block);
		W.Terrain->LoadRadius = W.Terrain->UnloadRadius = FTerrain::Staged(*W.Terrain) = Radius;
		FTerrain::Complete(*W.Terrain) = false;
		const int32 Side = 2 * Radius + 1;
		const int32 Center = int32(Block >> 16);
		const double Start = FPlatformTime::Seconds();
		const int32 Past = PersonalLandTextures::PastQueue();
		while (FPlatformTime::Seconds() < Start + 60. && !(FTerrain::Complete(*W.Terrain) && FTerrain::Center(*W.Terrain) == Center && Placed.Num() >= Side * Side))
		{
			W.Frame();
			// In the middle of the landblock, as somebody who has crossed over.
			FTerrain::Sync(*W.Terrain, Block | 0x1C);
			W.Queue->Tick(0.f);
			FPlatformProcess::Sleep(.001f);
		}
		TestTrue(FString::Printf(TEXT("%s: every landblock is placed"), What), FTerrain::Complete(*W.Terrain) && Placed.Num() >= Side * Side);
		TestEqual(FString::Printf(TEXT("%s: none before its textures: placing them made none"), What), PersonalLandTextures::PastQueue(), Past);
		TestEqual(FString::Printf(TEXT("%s: nothing is left waiting"), What), W.Queue->Waiting(), 0);
		if (GRHISupportsAsyncTextureCreation) TestEqual(FString::Printf(TEXT("%s: no texture was uploaded in a frame"), What), W.Queue->Counts().Adopted, W.Queue->Counts().Made);
		FlushRenderingCommands();
		if (FApp::CanEverRender()) for (const auto& Pair : Placed)
			for (int32 I = 0; I < Pair.Value->TerrainMesh->GetNumSections(); ++I)
			{
				const UTexture2D* Texture = TextureOf(Pair.Value->TerrainMesh->GetMaterial(I));
				if (!Texture || !Texture->GetResource() || !Texture->GetResource()->TextureRHI) AddError(FString::Printf(TEXT("%s: %08X, section %d has no texture on the graphics card"), What, Pair.Key, I));
			}
		AddInfo(FString::Printf(TEXT("%s: %d landblocks after %.2f s, %d textures so far, the queue's longest frame %.2f ms"), What, Placed.Num(), FPlatformTime::Seconds() - Start, W.Queue->Counts().Made, W.Queue->Counts().WorstMs));
	};
	Fill(TEXT("Start"), W.Id(0xB8, 0x75), 1);
	Fill(TEXT("Crossing"), W.Id(0xB8, 0x74), 1);
	Fill(TEXT("Wider radius"), W.Id(0xB8, 0x74), 2);
	TestTrue(TEXT("At play never more textures on their way than the engine's memory for it holds"), W.Queue->Counts().MostOnTheWay <= PersonalLandTextures::OnTheWay);
	W.Dat->SetInPortalSpace(true);
	Fill(TEXT("Teleport"), W.Id(0xCE, 0x91), 1);
	W.Dat->SetInPortalSpace(false);
	return !HasAnyErrors();
}

/** A texture from a worker is the one the client makes itself: pixels of every mip, format, sampling, and a later change of the texture quality. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCrossingTextureTest, "ACE.Personal.CrossingHitches.Texture", PersonalCrossingHitchesTests::Flags)
bool FPersonalCrossingTextureTest::RunTest(const FString&)
{
	using namespace PersonalCrossingHitchesTests;
	FLandWorld W;
	if (!TestTrue(TEXT("The DAT files load"), W.bLoaded)) return false;
	const FVariable On(TEXT("personal.LandTextures.Queue"), TEXT("1"));
	const uint32 Block = W.Id(0xB8, 0x74);
	W.Stand(Block);
	if (!TestTrue(TEXT("The landblock is read"), W.Meshes(MakeArrayView(&Block, 1)))) return false;
	for (int32 Quality : {0, 1, 2, 3})
	{
		const FVariable Detail(TEXT("sg.TextureQuality"), *FString::FromInt(Quality));
		TStrongObjectPtr<UTexture2D> Texture(UACELandTextureMipProvider::CreateTexture(GetTransientPackage(), W.Dat->FindLandblockMesh(Block)->Sections[0].SharedBake));
		const auto* Provider = Texture->GetAssetUserData<UACELandTextureMipProvider>();
		const auto State = const_cast<UACELandTextureMipProvider*>(Provider)->GetResourcePostInitState(Texture.Get(), false);
		TestEqual(FString::Printf(TEXT("The first mip at texture quality %d"), Quality), PersonalLandTextures::FirstMip(Texture->GetNumMips()), int32(State.AssetLODBias));
	}
	if (!FApp::CanEverRender()) return !HasAnyErrors();
	const double End = FPlatformTime::Seconds() + 60.;
	while (!PersonalLandTextures::Ready(W.World, *W.Dat, Block, 100.f) && FPlatformTime::Seconds() < End) W.Frame();
	int32 Compared = 0;
	for (const auto& Section : W.Dat->FindLandblockMesh(Block)->Sections)
	{
		if (Section.IsEmpty() || !Section.SharedBake || Compared >= 6) continue;
		UTexture2D* Ours = TextureOf(W.Dat->GetOrCreateLandMaterial(Section.PCode, {}, Section.BakeWidth, Section.BakeHeight, Section.SharedBake));
		TStrongObjectPtr<UTexture2D> His(UACELandTextureMipProvider::CreateTexture(GetTransientPackage(), Section.SharedBake));
		FlushRenderingCommands();
		if (!TestTrue(TEXT("Both textures are there"), Ours && Ours->GetResource() && Ours->GetResource()->TextureRHI && His->GetResource()->TextureRHI)) return false;
		const FTextureResource &A = *Ours->GetResource(), &B = *His->GetResource();
		TestTrue(TEXT("The material's reference points to it"), Ours->TextureReference.TextureReferenceRHI && Ours->TextureReference.TextureReferenceRHI->GetReferencedTexture() == A.TextureRHI);
		TestTrue(TEXT("The same sampling"), A.SamplerStateRHI == B.SamplerStateRHI && A.DeferredPassSamplerStateRHI == B.DeferredPassSamplerStateRHI);
		TestTrue(TEXT("The same colors"), A.bSRGB == B.bSRGB && A.TextureRHI->GetFormat() == B.TextureRHI->GetFormat()
			&& EnumHasAnyFlags(A.TextureRHI->GetFlags(), TexCreate_SRGB) == EnumHasAnyFlags(B.TextureRHI->GetFlags(), TexCreate_SRGB));
		TestTrue(TEXT("The same size"), A.GetSizeX() == B.GetSizeX() && A.GetSizeY() == B.GetSizeY() && A.TextureRHI->GetNumMips() == B.TextureRHI->GetNumMips());
		if (GRHISupportsAsyncTextureCreation)
			for (int32 Mip = 0; Mip < int32(B.TextureRHI->GetNumMips()); ++Mip)
			{
				const TArray<FColor> Mine = OnCard(A.TextureRHI, Mip);
				if (Mine.IsEmpty() || Mine != OnCard(B.TextureRHI, Mip)) AddError(FString::Printf(TEXT("%08X: mip %d is not the same"), Section.PCode, Mip));
			}
		++Compared;
	}
	TestTrue(TEXT("Some were compared"), Compared > 2);

	// The options page: the client uploads its textures again at another quality, from the pixels it keeps.
	UTexture2D* Texture = TextureOf(W.Dat->GetOrCreateLandMaterial(W.Dat->FindLandblockMesh(Block)->Sections[0].PCode, {}, 1, 1, W.Dat->FindLandblockMesh(Block)->Sections[0].SharedBake));
	const uint32 Full = Texture->GetResource()->GetSizeX();
	{
		const FVariable Detail(TEXT("sg.TextureQuality"), TEXT("0"));
		UACEWorldTextureMipProvider::RefreshQuality();
		FlushRenderingCommands();
		TestEqual(TEXT("A lower texture quality reaches it"), Texture->GetResource()->GetSizeX(), Full / 4);
	}
	UACEWorldTextureMipProvider::RefreshQuality();
	FlushRenderingCommands();
	TestEqual(TEXT("and back"), Texture->GetResource()->GetSizeX(), Full);
	return !HasAnyErrors();
}

/** Trees and rocks: one landblock a frame reads its list, all of them come, and they are the same ones as without the slice. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCrossingSceneryTest, "ACE.Personal.CrossingHitches.Scenery", PersonalCrossingHitchesTests::Flags)
bool FPersonalCrossingSceneryTest::RunTest(const FString&)
{
	using namespace PersonalCrossingHitchesTests;
	TMap<int32, int32> Counts[2];
	for (int32 Slice : {0, 1})
	{
		FLandWorld W;
		if (!TestTrue(TEXT("The DAT files load"), W.bLoaded)) return false;
		const FVariable On(TEXT("personal.LandScenery.Slice"), *FString::FromInt(Slice));
		W.Dat->SetWorldStreamingAllowed(true);
		auto& Placed = FTerrain::Placed(*W.Terrain);
		int32 Most = 0, Frames = 0;
		for (const uint32 Block : {W.Id(0xB8, 0x75), W.Id(0xB8, 0x74)})
		{
			W.Stand(Block);
			// Wider than the trees reach, so that a crossing brings landblocks that stand there already near enough.
			W.Terrain->LoadRadius = W.Terrain->UnloadRadius = FTerrain::Staged(*W.Terrain) = 3;
			FTerrain::Complete(*W.Terrain) = false;
			const double End = FPlatformTime::Seconds() + 90.;
			bool bDone = false;
			for (; !bDone && FPlatformTime::Seconds() < End; ++Frames)
			{
				W.Frame();
				const int32 Before = PersonalLandScenery::Counts().Read;
				if (!FTerrain::Complete(*W.Terrain) || FTerrain::Center(*W.Terrain) != int32(Block >> 16)) FTerrain::Sync(*W.Terrain, Block | 0x1C);
				W.Queue->Tick(0.f);
				bDone = FTerrain::Complete(*W.Terrain) && FTerrain::Center(*W.Terrain) == int32(Block >> 16);
				for (const auto& Pair : Placed)
				{
					if (Pair.Value->IsActorTickEnabled()) Pair.Value->Tick(.01f);
					bDone &= Pair.Value->IsSceneryComplete();
				}
				Most = FMath::Max(Most, PersonalLandScenery::Counts().Read - Before);
				FPlatformProcess::Sleep(.0005f);
			}
			TestTrue(FString::Printf(TEXT("Slice %d, %08X: every landblock and its things are there"), Slice, Block), bDone);
		}
		if (Slice) TestEqual(TEXT("One landblock a frame reads its list"), Most, 1);
		else TestTrue(TEXT("Without the slice several do"), Most > 3);
		for (const auto& Pair : Placed)
		{
			TInlineComponentArray<UInstancedStaticMeshComponent*> Found(Pair.Value);
			int32& Count = Counts[Slice].Add(Pair.Key, 0);
			for (const auto* Component : Found) Count += Component->GetInstanceCount();
		}
		AddInfo(FString::Printf(TEXT("Slice %d: %d landblocks, at most %d lists in one of %d frames"), Slice, Placed.Num(), Most, Frames));
	}
	int32 Trees = 0;
	for (const auto& Pair : Counts[0]) Trees += Pair.Value;
	TestTrue(TEXT("The same trees and rocks on every landblock"), Trees > 100 && Counts[0].OrderIndependentCompareEqual(Counts[1]));
	return !HasAnyErrors();
}

/**
 * Far scenery after a teleport: with next to no time a frame measures one new type and makes one mesh, also when the client has let go
 * of its meshes since; what is drawn at the end is the same.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCrossingFarTest, "ACE.Personal.CrossingHitches.Far", PersonalCrossingHitchesTests::Flags)
bool FPersonalCrossingFarTest::RunTest(const FString&)
{
	using namespace PersonalCrossingHitchesTests;
	FLandWorld W;
	if (!TestTrue(TEXT("The DAT files load"), W.bLoaded)) return false;
	W.World->Tick(LEVELTICK_TimeOnly, .01f);
	auto* Far = W.World->GetSubsystem<UPersonalFarScenerySubsystem>();
	const PersonalFarTerrainBake::FBakePtr Bake = MakeShared<FPersonalFarTerrainBake, ESPMode::ThreadSafe>();
	if (!TestTrue(TEXT("The world bake loads"), Far && PersonalFarTerrainBake::LoadOrBuild(ACETestDatDirectory(), *Bake))) return false;
	const FVariable Radius(TEXT("personal.FarScenery.Radius"), TEXT("5")), Fog(TEXT("personal.FarScenery.FogRule"), TEXT("0"));
	ON_SCOPE_EXIT { Far->ClearAll(); };
	constexpr float Scale = 100.f;
	const FIntPoint Center(0xB8, 0x74);
	int32 MostTypes = 0, MostMeshes = 0, Frames = 0;
	auto Alive = [&] { int32 Count = 0; for (const auto& Pair : Far->ClientMeshes) Count += Pair.Value.IsValid(); return Count; };
	auto Fill = [&](const TCHAR* Milliseconds)
	{
		const FVariable Budget(TEXT("personal.FarScenery.BudgetMs"), Milliseconds);
		MostTypes = MostMeshes = Frames = 0;
		Far->MostTypeSeconds = Far->LongestType = 0.;
		Far->bComplete = false;
		const double End = FPlatformTime::Seconds() + 120.;
		for (; !Far->bComplete && FPlatformTime::Seconds() < End; ++Frames)
		{
			W.Frame();
			const int32 Types = Far->Types.Num(), Meshes = Alive();
			// Every tenth frame the plan, as in play; the others go on with the work.
			if (Frames % 10 == 0) Far->Stream(*W.Dat, Bake, Center, Scale, 1.e9f, [](FIntPoint) { return false; });
			else
			{
				const double Now = FPlatformTime::Seconds(), Time = FCString::Atod(Milliseconds) / 1000.;
				Far->MeasureTypes(*W.Dat, Scale, Now, Time);
				Far->BuildUnits(*W.Dat, Scale, Now, Time);
			}
			MostTypes = FMath::Max(MostTypes, Far->Types.Num() - Types);
			MostMeshes = FMath::Max(MostMeshes, Alive() - Meshes);
			FPlatformProcess::Sleep(.0005f);
		}
		return Far->bComplete;
	};
	if (!TestTrue(TEXT("The far scenery fills"), Fill(TEXT("100")))) return false;
	const auto Whole = Far->GetStats();
	const int32 Types = Far->Types.Num();
	TestTrue(TEXT("It has many types and meshes of the client's"), Types > 10 && Alive() > 5 && Whole.Instances > 100);

	// Away and back: the types are new again, and the client has let go of its meshes.
	auto Leave = [&](bool bTypes)
	{
		Far->ClearAll();
		if (bTypes) Far->Types.Reset();
		W.Dat->TrimSetupStaticMeshCache(32);
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);
	};
	Leave(true);
	if (!TestTrue(TEXT("It fills again with next to no time a frame"), Fill(TEXT("0.1")))) return false;
	// By time, not by number: one more type than the time allows, and some room for the clock.
	TestTrue(TEXT("New types stop at the time a frame has"), Far->MostTypeSeconds <= .0001 + Far->LongestType + .00005);
	TestTrue(TEXT("and so take more than one frame"), MostTypes < Far->Types.Num());
	TestTrue(TEXT("One mesh at a time"), MostMeshes <= 1);
	const auto Again = Far->GetStats();
	TestTrue(TEXT("The same is drawn"), Again.Components == Whole.Components && Again.Instances == Whole.Instances && Again.Triangles == Whole.Triangles && Again.TooSmall == Whole.TooSmall);
	AddInfo(FString::Printf(TEXT("%d types, %d components; at most %d types (%.3f ms, the longest one %.3f) and %d meshes in one of %d frames"), Types, Whole.Components, MostTypes, Far->MostTypeSeconds * 1000., Far->LongestType * 1000., MostMeshes, Frames));
	Leave(false);
	TestTrue(TEXT("Known types whose meshes are gone"), Far->Types.Num() > 0 && Alive() < Whole.Components);
	TestTrue(TEXT("It fills a third time"), Fill(TEXT("0.1")));
	TestTrue(TEXT("One mesh at a time also then"), MostMeshes <= 1);
	const auto Third = Far->GetStats();
	TestTrue(TEXT("and the same is drawn"), Third.Components == Whole.Components && Third.Instances == Whole.Instances && Third.Triangles == Whole.Triangles);
	for (const auto& Pair : Far->Units)
		if (const AActor* Actor = Pair.Value.Actor.Get())
		{
			TInlineComponentArray<UStaticMeshComponent*> Found(Actor);
			for (const auto* Component : Found) if (!Component->GetStaticMesh() || !Component->GetMaterial(0)) AddError(TEXT("A component without its mesh or material"));
		}
	TestEqual(TEXT("No mesh is held once all is built"), Far->HeldMeshes.Num(), 0);
	return !HasAnyErrors();
}

/** A ground material that cannot be made holds no landblock up: it is placed without one, as the client does by itself. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCrossingFailTest, "ACE.Personal.CrossingHitches.NoMaterial", PersonalCrossingHitchesTests::Flags)
bool FPersonalCrossingFailTest::RunTest(const FString&)
{
	using namespace PersonalCrossingHitchesTests;
	FLandWorld W;
	if (!TestTrue(TEXT("The DAT files load"), W.bLoaded)) return false;
	const FVariable On(TEXT("personal.LandTextures.Queue"), TEXT("1"));
	const uint32 Block = W.Id(0xB8, 0x74);
	W.Stand(Block);
	if (!TestTrue(TEXT("The landblock is read"), W.Meshes(MakeArrayView(&Block, 1)))) return false;
	AddExpectedError(TEXT("no material for"), EAutomationExpectedErrorFlags::Contains, 0);
	W.Queue->bFailAll = true;
	bool bReady = false;
	for (const double End = FPlatformTime::Seconds() + 30.; !bReady && FPlatformTime::Seconds() < End;)
	{
		W.Frame();
		bReady = PersonalLandTextures::Ready(W.World, *W.Dat, Block, 100.f);
		W.Queue->Tick(0.f);
		FPlatformProcess::Sleep(.0005f);
	}
	TestTrue(TEXT("The landblock is let through"), bReady);
	TestEqual(TEXT("Nothing waits"), W.Queue->Waiting(), 0);
	TestEqual(TEXT("Nothing was made"), W.Queue->Counts().Made, 0);
	return !HasAnyErrors();
}
#endif
