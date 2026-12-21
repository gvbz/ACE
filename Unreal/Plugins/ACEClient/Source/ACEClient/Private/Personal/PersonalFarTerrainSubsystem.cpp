#include "Personal/PersonalFarTerrainSubsystem.h"
#include "ACEGameEngine.h"
#include "Personal/PersonalFarTerrain.h"
#include "Personal/PersonalFarScenery.h"
#include "Personal/PersonalFarTerrainMesh.h"
#include "Personal/PersonalFog.h" // personal: fog-distance
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACETerrainPresenterComponent.h"
#include "Async/Async.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RHI.h"
#include "TextureResource.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"

namespace
{
	TAutoConsoleVariable<int32> CVarFarTerrainWireframe(TEXT("personal.FarTerrain.Wireframe"), 0,
		TEXT("1 draws the far terrain shell as wireframe (editor builds)."));
	TAutoConsoleVariable<int32> CVarFarTerrainFreeze(TEXT("personal.FarTerrain.Freeze"), 0,
		TEXT("1 stops the far terrain shell from following the player."));
}

bool UPersonalFarTerrainSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UPersonalFarTerrainSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	InWorld.GetTimerManager().SetTimer(UpdateTimer, this, &UPersonalFarTerrainSubsystem::Update, UpdateSeconds, true);
}

void UPersonalFarTerrainSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(UpdateTimer);
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	ReleaseTerrain();
	Super::Deinitialize();
}

int32 UPersonalFarTerrainSubsystem::VisibleRadius() const
{
	return ShellMesh && bShown ? Built.Radius : 0;
}

float UPersonalFarTerrainSubsystem::FogCoverageDistanceCm(const FVector& CameraLocation) const
{
	return VisibleRadius() > 0
		? PersonalFarTerrainMesh::CoverageDistanceCm(BuiltCoverageCells, CameraLocation, Built.WorldScale) : 0.f;
}

int32 UPersonalFarTerrainSubsystem::NativeRing() const
{
	if (Built.Radius > 0) return PersonalFarTerrainMesh::NativeRingOf(Built.Native);
	const UACETerrainPresenterComponent* Terrain = Presenter.Get();
	return PersonalFarTerrainMesh::NativeRing(PersonalFarTerrain::Radius(), Terrain ? Terrain->LoadRadius + 2 : 0, PersonalFarTerrain::DetailRing());
}

float UPersonalFarTerrainSubsystem::NativeReachCm(const FVector& Place) const
{
	return Built.Radius > 0 ? PersonalFarTerrainMesh::NativeReachCm(Built.Native, Place, Built.WorldScale) : 0.f;
}

void UPersonalFarTerrainSubsystem::SetShown(bool bInShown)
{
	if (bShown == bInShown)
	{
		return;
	}
	bShown = bInShown;
	if (ShellMesh) ShellMesh->SetDrawn(bShown);
	for (const auto& Pair : Pieces) Pair.Value->SetDrawn(bShown);
}

void UPersonalFarTerrainSubsystem::ReleaseTerrain()
{
	ClearPieces();
	if (ShellActor) ShellActor->Destroy();
	ShellActor = nullptr;
	ShellMesh = nullptr;
	ShellMaterial = nullptr;
	ColorTexture = nullptr;
	DetailTexture = nullptr;
	DetailMaterial = nullptr;
	Detail.Reset();
	DetailTiles = {};
	DetailCenter.Reset();
	Bake.Reset();
	PendingBake = {};
	bDetailBusy = bBakeRequested = false;
}

void UPersonalFarTerrainSubsystem::ClearPieces()
{
	for (const auto& Pair : Pieces) Pair.Value->DestroyComponent();
	for (UPersonalFarGroundComponent* Piece : Retired) Piece->DestroyComponent();
	Pieces.Reset();
	Retired.Reset();
	Making.Reset();
	MadePieces.Reset();
	PendingShell = {};
	NextShell.Reset();
	Built = Wanted = FKey();
	Coming.Reset();
	BuiltHoles.Reset();
	DetailCenterNow.Reset();
	bShown = false;
	if (ShellMesh) ShellMesh->SetDrawn(false);
}

bool UPersonalFarTerrainSubsystem::EnsureBake(const FString& DatDirectory)
{
	const uint64 CurrentKey = ACELegionsSky::ActiveEnvironment()->TerrainCacheKey(1);
	if (ArtworkKey && ArtworkKey != CurrentKey) ReleaseTerrain();
	ArtworkKey = CurrentKey;
	if (Bake)
	{
		return true;
	}
	if (!bBakeRequested)
	{
		bBakeRequested = true;
		PendingBake = PersonalFarTerrainBake::LoadOrBuildAsync(DatDirectory);
	}
	else if (PendingBake.IsValid() && PendingBake.IsReady())
	{
		// A failed bake leaves this null for good: the shell stays off.
		Bake = PendingBake.Get();
		PendingBake = TFuture<PersonalFarTerrainBake::FBakePtr>();
	}
	return Bake.IsValid();
}

bool UPersonalFarTerrainSubsystem::EnsureMesh(UACEDatSubsystem& Dat)
{
	if (ShellMesh && ShellMaterial)
	{
		return true;
	}
	UWorld* World = GetWorld();
	// The land material gives the shell the terrain's fog and day and night lighting.
	UMaterialInterface* Base = Dat.EnsureAceLandMaterialBase();
	if (!World || !Base || !Bake)
	{
		return false;
	}
	if (!ColorTexture && Bake->ColorPixels.Num() > 0)
	{
		// One texel per 24 m cell. Clamped, so everything outside the world takes the edge color.
		constexpr int32 Size = FPersonalFarTerrainBake::ColorTextureSize;
		ColorTexture = FACEDatTextureResolver::CreateTransientRgbaWithMips(Size, Size, Bake->ColorPixels, false,
			TA_Clamp, TA_Clamp, false, false, 0, TF_Trilinear, false);
		// Workers only read the heights. The pixels are not needed again.
		Bake->ColorPixels.Empty();
	}
	ShellMaterial = UMaterialInstanceDynamic::Create(Base, this);
	if (!ColorTexture || !ShellMaterial)
	{
		ShellMaterial = nullptr;
		return false;
	}
	Dat.RegisterLandSky(ShellMaterial);
	ShellMaterial->SetTextureParameterValue(TEXT("ACETexture"), ColorTexture);
	// Its texture comes later (EnsureDetailTexture); the components have both materials from the start.
	DetailMaterial = UMaterialInstanceDynamic::Create(Base, this);
	Dat.RegisterLandSky(DetailMaterial);

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	ShellActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!ShellActor)
	{
		return false;
	}
	ShellMesh = NewObject<UPersonalFarGroundComponent>(ShellActor);
	ShellMesh->SetMaterial(0, ShellMaterial);
	ShellMesh->SetMaterial(1, DetailMaterial);
	ShellMesh->SetDrawn(false);
	ShellActor->SetRootComponent(ShellMesh);
	ShellMesh->RegisterComponent();
	bWireframe = false;
	Built = FKey();
	return true;
}

UPersonalFarTerrainSubsystem::FShellRef UPersonalFarTerrainSubsystem::MakeShell(const FPersonalFarTerrainMesh& Mesh, const FKey& Key, ERHIFeatureLevel::Type FeatureLevel)
{
	FShellRef Shell = MakeShared<FShell, ESPMode::ThreadSafe>();
	Shell->Key = Key;
	Shell->bPieces = Mesh.bShellOnly;
	if (!Mesh.Levels.IsEmpty()) Shell->Coverage = FIntRect(Mesh.Levels.Last().Min, Mesh.Levels.Last().Max);
	Shell->Parts = PersonalFarGround::MakeParts(Mesh, FeatureLevel);
	return Shell;
}

void UPersonalFarTerrainSubsystem::ApplyMesh(const TSharedRef<FPersonalFarTerrainMesh, ESPMode::ThreadSafe>& Mesh,
	int32 Radius, TSet<FIntPoint>&& Holes, float WorldScale, TOptional<FIntPoint> InDetailCenter)
{
	if (!ShellActor || !ShellMesh || !ShellMaterial)
	{
		return;
	}
	FKey Key;
	Key.Center = Mesh->Center;
	Key.Radius = Radius;
	Key.WorldScale = WorldScale;
	Key.Native = Mesh->NativeCells;
	const FShellRef Shell = MakeShell(*Mesh, Key, GetWorld()->GetFeatureLevel());
	for (const FPersonalFarGroundPartRef& Part : Shell->Parts) PersonalFarGround::Submit(Part);
	BuiltHoles = MoveTemp(Holes);
	Show(*Shell);
}

void UPersonalFarTerrainSubsystem::Show(FShell& Shell)
{
	const auto Place = [&Shell](FIntPoint Block) { return PersonalFarTerrainMesh::Origin(Block, Shell.Key.WorldScale) - FVector(0, 0, Shell.Key.WorldScale * .01f); };
	ShellMesh->SetWorldLocation(Place(Shell.Key.Center));
	TArray<FPersonalFarGroundRun> Runs;
	for (int32 I = 0; I < Shell.Parts.Num(); ++I)
	{
		const FPersonalFarGroundPart& Part = *Shell.Parts[I];
		Runs.Add({I, 0, PersonalFarGround::IndexCount(Part), PersonalFarGround::HasDetail(Part) ? 1 : 0});
	}
	ShellMesh->SetParts(MoveTemp(Shell.Parts));
	ShellMesh->SetRuns(MoveTemp(Runs));
	Built = Shell.Key;
	BuiltCoverageCells = Shell.Coverage;
	bBuiltPieces = Shell.bPieces;
	Coming.Reset();
	RefreshPieces();
	for (auto It = Pieces.CreateIterator(); It; ++It)
	{
		if (IsNeeded(It.Key())) continue;
		It.Value()->SetDrawn(false);
		Retired.Add(It.Value());
		It.RemoveCurrent();
	}
}

void UPersonalFarTerrainSubsystem::RefreshPieces()
{
	using namespace PersonalFarTerrainMesh;
	constexpr int32 Cells = FPersonalFarTerrainBake::CellsPerLandblock;
	const FIntRect Ground = Built.Radius > 0 && bBuiltPieces ? Built.Native : FIntRect();
	const FIntRect Textured = DetailCenterNow.IsSet() && DetailTexture ? PersonalFog::TextureCells(*DetailCenterNow, FogRingsNow) : FIntRect(); // personal: fog-distance
	for (const auto& Pair : Pieces)
	{
		TArray<FPersonalFarGroundRun> Runs;
		for (int32 B = 0; B < PieceBlocks * PieceBlocks; ++B)
		{
			const FIntPoint Block = Pair.Key * PieceBlocks + FIntPoint(B / PieceBlocks, B % PieceBlocks);
			const FIntPoint Cell = Block * Cells;
			if (!Ground.Contains(Cell) || BuiltHoles.Contains(Block)) continue;
			const int32 Material = Textured.Contains(Cell) ? 1 : 0;
			const int32 First = B * PieceBlockIndices;
			if (!Runs.IsEmpty() && Runs.Last().Material == Material && Runs.Last().FirstIndex + Runs.Last().Indices == First) Runs.Last().Indices += PieceBlockIndices;
			else Runs.Add({0, First, PieceBlockIndices, Material});
		}
		Pair.Value->SetRuns(MoveTemp(Runs));
	}
}

bool UPersonalFarTerrainSubsystem::HasPieces(const FIntRect& Cells) const
{
	const FIntRect Around = PersonalFarTerrainMesh::PiecesOf(Cells);
	for (int32 X = Around.Min.X; X < Around.Max.X; ++X)
		for (int32 Y = Around.Min.Y; Y < Around.Max.Y; ++Y)
			if (!Pieces.Contains(FIntPoint(X, Y))) return false;
	return true;
}

bool UPersonalFarTerrainSubsystem::IsNeeded(FIntPoint Piece) const
{
	using PersonalFarTerrainMesh::PiecesOf;
	return (Built.Radius > 0 && PiecesOf(Built.Native).Contains(Piece)) || (Coming.IsSet() && PiecesOf(Coming->Native).Contains(Piece))
		|| (Wanted.Radius > 0 && PiecesOf(Wanted.Native).Contains(Piece));
}

void UPersonalFarTerrainSubsystem::AddPiece(FMadePiece&& Made)
{
	const float WorldScale = Wanted.WorldScale;
	UPersonalFarGroundComponent* Piece = NewObject<UPersonalFarGroundComponent>(ShellActor);
	UMaterialInterface* Wire = bWireframe && GEngine ? GEngine->WireframeMaterial.Get() : nullptr;
	Piece->SetMaterial(0, Wire ? Wire : ShellMaterial.Get());
	Piece->SetMaterial(1, Wire ? Wire : DetailMaterial.Get());
	Piece->SetWorldLocation(PersonalFarTerrainMesh::Origin(Made.Piece * PersonalFarTerrainMesh::PieceBlocks, WorldScale) - FVector(0, 0, WorldScale * .01f));
	PersonalFarGround::Submit(Made.Part);
	Piece->SetParts({MoveTemp(Made.Part)});
	Piece->SetDrawn(bShown);
	Piece->RegisterComponent();
	Pieces.Add(Made.Piece, Piece);
}

void UPersonalFarTerrainSubsystem::Follow(FIntPoint Center, int32 Radius, int32 SceneryRadius, int32 HoleRadius, TSet<FIntPoint>&& Holes, float WorldScale, int32 FogRings)
{
	if (Wanted.Radius > 0 && Wanted.WorldScale != WorldScale) ClearPieces();
	FKey Key;
	Key.Center = Center;
	Key.Radius = Radius;
	Key.HoleRadius = HoleRadius;
	Key.WorldScale = WorldScale;
	TArray<FPersonalFarTerrainMesh::FLevel> Levels;
	PersonalFarTerrainMesh::Layout(Center, Radius, HoleRadius, SceneryRadius, Levels, Key.Native);
	// Around the player's landblock, not the texture's: the texture has two rings more than are drawn with it, so one that is a
	// landblock behind or ahead does as well, and the shell is not made again when it follows.
	if (DetailCenter.IsSet() && PersonalFarTerrainDetail::Covers(*DetailCenter, Center))
	{
		const FIntRect Cells = PersonalFog::TextureCells(Center, FogRings); // personal: fog-distance
		if (Cells.Min.X < Key.Native.Min.X || Cells.Min.Y < Key.Native.Min.Y || Cells.Max.X > Key.Native.Max.X || Cells.Max.Y > Key.Native.Max.Y) Key.Detail = Cells;
	}
	Wanted = Key;
	if (FogRings != FogRingsNow || DetailCenter != DetailCenterNow || Holes.Num() != BuiltHoles.Num() || !Holes.Includes(BuiltHoles))
	{
		FogRingsNow = FogRings;
		DetailCenterNow = DetailCenter;
		BuiltHoles = MoveTemp(Holes);
		RefreshPieces();
	}
	StartMissing();
}

void UPersonalFarTerrainSubsystem::StartMissing()
{
	using namespace PersonalFarTerrainMesh;
	if (Wanted.Radius <= 0 || !Bake || !ShellMesh || (Wanted == Built && !Coming.IsSet()))
	{
		return;
	}
	const ERHIFeatureLevel::Type FeatureLevel = GetWorld()->GetFeatureLevel();
	if (!Coming.IsSet() && Wanted != Built)
	{
		Coming = Wanted;
		PendingShell = Async(EAsyncExecution::ThreadPool, [Data = Bake, Key = Wanted, Scenery = NativeRingOf(Wanted.Native), FeatureLevel]()
		{
			const double Start = FPlatformTime::Seconds();
			FPersonalFarTerrainMesh Mesh;
			Build(*Data, Key.Center, Key.Radius, {}, Key.HoleRadius, Key.WorldScale, Mesh, Key.Detail.Area() > 0 ? &Key.Detail : nullptr, Scenery, true);
			FShellRef Shell = MakeShell(Mesh, Key, FeatureLevel);
			Shell->WorkerSeconds = FPlatformTime::Seconds() - Start;
			return Shell;
		});
	}
	TArray<FIntPoint> Missing;
	const FIntRect Around = PiecesOf(Wanted.Native);
	for (int32 X = Around.Min.X; X < Around.Max.X; ++X)
	{
		for (int32 Y = Around.Min.Y; Y < Around.Max.Y; ++Y)
		{
			const FIntPoint Piece(X, Y);
			if (!Pieces.Contains(Piece) && !Making.Contains(Piece)) Missing.Add(Piece);
		}
	}
	if (!Missing.IsEmpty())
	{
		// The nearest first: the workers take them in this order.
		auto Away = [Center = Wanted.Center](FIntPoint Piece) { return (Piece * PieceBlocks * 2 + FIntPoint(PieceBlocks - 1, PieceBlocks - 1) - Center * 2).SizeSquared(); };
		Missing.Sort([&Away](FIntPoint A, FIntPoint B) { return Away(A) < Away(B); });
		Making.Append(Missing);
		if (!MadePieces) MadePieces = MakeShared<FMadePieces, ESPMode::ThreadSafe>();
		constexpr int32 PerTask = 4;
		for (int32 First = 0; First < Missing.Num(); First += PerTask)
		{
			Async(EAsyncExecution::ThreadPool, [Data = Bake, Into = MadePieces, WorldScale = Wanted.WorldScale, FeatureLevel,
				Mine = TArray<FIntPoint, TInlineAllocator<PerTask>>(MakeArrayView(Missing).Mid(First, PerTask))]()
			{
				for (const FIntPoint Piece : Mine)
				{
					const double Start = FPlatformTime::Seconds();
					FPersonalFarTerrainMesh Mesh;
					BuildPiece(*Data, Piece, WorldScale, Mesh);
					FMadePiece Made;
					Made.Piece = Piece;
					Made.Part = PersonalFarGround::MakePiece(Mesh, FeatureLevel);
					Made.WorkerSeconds = FPlatformTime::Seconds() - Start;
					Into->Enqueue(MoveTemp(Made));
				}
			});
		}
	}
	ScheduleStep();
}

void UPersonalFarTerrainSubsystem::ScheduleStep()
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (IsMaking() && !Timers.TimerExists(StepTimer))
	{
		StepTimer = Timers.SetTimerForNextTick(this, &UPersonalFarTerrainSubsystem::Step);
	}
}

void UPersonalFarTerrainSubsystem::Step()
{
	// The timer that is running this counts as one that exists.
	GetWorld()->GetTimerManager().ClearTimer(StepTimer);
	if (!ShellActor || !ShellMesh || Wanted.Radius <= 0)
	{
		return;
	}
	const bool bGroundHere = Built.Radius > 0 && Built.Native.Contains(Wanted.Center * FPersonalFarTerrainBake::CellsPerLandblock);
	const double End = FPlatformTime::Seconds() + (bGroundHere ? StepSeconds : FirstStepSeconds);
	int64 Left = bGroundHere ? StepBytes : FirstStepBytes;
	auto HasBudget = [&]() { return Left > 0 && FPlatformTime::Seconds() < End; };
	FMadePiece Made;
	while (HasBudget() && MadePieces && MadePieces->Dequeue(Made))
	{
		Making.Remove(Made.Piece);
		++PiecesMade;
		WorkerSeconds += Made.WorkerSeconds;
		// The player may have gone elsewhere meanwhile.
		if (!IsNeeded(Made.Piece)) continue;
		Left -= PersonalFarGround::Bytes(*Made.Part);
		AddPiece(MoveTemp(Made));
	}
	if (PendingShell.IsValid() && PendingShell.IsReady())
	{
		NextShell = PendingShell.Get();
		PendingShell = {};
		++ShellsMade;
		WorkerSeconds += NextShell->WorkerSeconds;
	}
	while (NextShell && NextShell->Submitted < NextShell->Parts.Num() && HasBudget())
	{
		const FPersonalFarGroundPartRef& Part = NextShell->Parts[NextShell->Submitted++];
		Left -= PersonalFarGround::Bytes(*Part);
		PersonalFarGround::Submit(Part);
	}
	if (NextShell && NextShell->Submitted == NextShell->Parts.Num() && HasPieces(NextShell->Key.Native))
	{
		Show(*NextShell);
		NextShell.Reset();
		// The player may be in the next landblock already.
		StartMissing();
	}
	while (!Retired.IsEmpty() && HasBudget()) Retired.Pop()->DestroyComponent();
	ScheduleStep();
}

bool UPersonalFarTerrainSubsystem::EnsureDetailTexture()
{
	if (DetailTexture && DetailMaterial)
	{
		return true;
	}
	UWorld* World = GetWorld();
	UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	UACEDatSubsystem* Dat = Game ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
	UMaterialInterface* Base = Dat ? Dat->EnsureAceLandMaterialBase() : nullptr;
	if (!Base)
	{
		return false;
	}
	if (!DetailMaterial)
	{
		DetailMaterial = UMaterialInstanceDynamic::Create(Base, this);
		Dat->RegisterLandSky(DetailMaterial);
	}
	if (!DetailTexture)
	{
		// Every mip is there from the start, empty. The worker's uploads fill them.
		constexpr int32 Size = PersonalFarTerrainDetail::TextureSize;
		UTexture2D* Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
		FTexturePlatformData* PlatformData = Texture ? Texture->GetPlatformData() : nullptr;
		if (!PlatformData || PlatformData->Mips.Num() != 1)
		{
			return false;
		}
		Texture->SRGB = true;
		Texture->CompressionSettings = TC_Default;
		Texture->LODGroup = TEXTUREGROUP_World;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		Texture->NeverStream = true;
		for (int32 Mip = 0, MipSize = Size; MipSize >= 1; ++Mip, MipSize /= 2)
		{
			if (Mip > 0)
			{
				FTexture2DMipMap* Added = new FTexture2DMipMap();
				Added->SizeX = MipSize;
				Added->SizeY = MipSize;
				PlatformData->Mips.Add(Added);
			}
			FByteBulkData& Bulk = PlatformData->Mips[Mip].BulkData;
			Bulk.Lock(LOCK_READ_WRITE);
			FMemory::Memzero(Bulk.Realloc(int64(MipSize) * MipSize * sizeof(FColor)), int64(MipSize) * MipSize * sizeof(FColor));
			Bulk.Unlock();
		}
		Texture->UpdateResource();
		DetailTexture = Texture;
	}
	DetailMaterial->SetTextureParameterValue(TEXT("ACETexture"), DetailTexture);
	return true;
}

void UPersonalFarTerrainSubsystem::UpdateDetail(FIntPoint Center, const FString& DatDirectory)
{
	if (!PersonalFarTerrainDetail::Enabled())
	{
		// The ground goes back to flat colors. The texture keeps what it has.
		DetailCenter.Reset();
		return;
	}
	if (bDetailBusy || !Bake || (DetailCenter.IsSet() && *DetailCenter == Center))
	{
		return;
	}
	const bool bFirst = !Detail.IsValid();
	if (bFirst)
	{
		Detail = MakeShared<FPersonalFarTerrainDetail, ESPMode::ThreadSafe>();
		DetailTiles = PersonalFarTerrainDetail::MakeDatTileSource(DatDirectory);
	}
	bDetailBusy = true;
	Async(EAsyncExecution::ThreadPool,
		[Weak = TWeakObjectPtr<UPersonalFarTerrainSubsystem>(this), State = Detail, Tiles = DetailTiles, Data = Bake, Center, DatDirectory, Art = ACELegionsSky::ActiveEnvironment(), bFirst]()
	{
		const PersonalFarTerrainBake::FKey Key = PersonalFarTerrainBake::SourceKey(DatDirectory, Art);
		const FString TilePath = FPersonalFarTerrainDetail::TileCachePath(Key);
		const double Start = FPlatformTime::Seconds();
		if (bFirst && Key.IsSet())
		{
			State->LoadTiles(TilePath, Key.Both());
		}
		const int32 TilesBefore = State->TileCount();
		auto Uploads = MakeShared<TArray<FPersonalFarTerrainDetail::FUpload>, ESPMode::ThreadSafe>();
		State->Update(*Data, Center, Tiles, *Uploads);
		if (State->UnsavedTiles() > 0 && Key.IsSet())
		{
			// A failed save only means these tiles are made again next time.
			if (State->SaveTiles(TilePath, Key.Both())) PersonalDatKey::RemoveOlder(TilePath);
		}
		const double Seconds = FPlatformTime::Seconds() - Start;
		if (bFirst || Seconds > 0.25)
		{
			UE_LOG(LogTemp, Log, TEXT("PersonalFarTerrain: detail texture %.2fs (%d parts, %d new tiles, %d tiles in all)"),
				Seconds, Uploads->Num(), State->TileCount() - TilesBefore, State->TileCount());
		}
		AsyncTask(ENamedThreads::GameThread, [Weak, Data, Center, Uploads]()
		{
			if (UPersonalFarTerrainSubsystem* Self = Weak.Get())
			{
				if (Self->Bake == Data) Self->ApplyDetail(Center, Uploads);
			}
		});
	});
}

void UPersonalFarTerrainSubsystem::ApplyDetail(FIntPoint Center, const TSharedRef<TArray<FPersonalFarTerrainDetail::FUpload>, ESPMode::ThreadSafe>& Uploads)
{
	if (!EnsureDetailTexture())
	{
		// Stays busy, so it is not tried again: the far terrain keeps its flat colors.
		UE_LOG(LogTemp, Warning, TEXT("PersonalFarTerrain: no detail texture; far terrain keeps flat colors"));
		return;
	}
	bDetailBusy = false;
	for (FPersonalFarTerrainDetail::FUpload& Upload : *Uploads)
	{
		// The render thread copies the pixels later. The uploads live until the last copy is done.
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(Upload.X, Upload.Y, 0, 0, Upload.Width, Upload.Height);
		DetailTexture->UpdateTextureRegions(Upload.Mip, 1, Region, Upload.Width * sizeof(FColor), sizeof(FColor),
			reinterpret_cast<uint8*>(Upload.Pixels.GetData()),
			[Uploads](uint8*, const FUpdateTextureRegion2D* Done) { delete Done; });
	}
	DetailCenter = Center;
	Update();
}

void UPersonalFarTerrainSubsystem::Update()
{
	if (ACEBackgroundActivity::IsWorldViewHidden(GetWorld()))
	{
		if (bBakeRequested) ReleaseTerrain();
		return;
	}
	if (CVarFarTerrainFreeze.GetValueOnGameThread() != 0)
	{
		return;
	}
	UWorld* World = GetWorld();
	UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	UACEDatSubsystem* Dat = Game ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
	const UACEClientSubsystem* Client = Game ? Game->GetSubsystem<UACEClientSubsystem>() : nullptr;
	const int32 Radius = PersonalFarTerrain::IsOn() ? PersonalFarTerrain::Radius() : 0;
	if (Radius <= 0 || !Dat || !Client)
	{
		SetShown(false);
		return;
	}

	if (!Presenter.IsValid())
	{
		for (TObjectIterator<UACETerrainPresenterComponent> It; It; ++It)
		{
			if (IsValid(*It) && It->GetWorld() == World)
			{
				Presenter = *It;
				break;
			}
		}
	}
	// Not at the login screen, in portal space or in a dungeon. Inside a building it stays, for the view
	// out of doors and windows (the client's own rule for keeping the land: NeedsExteriorTerrain).
	const uint32 Cell = uint32(Client->GetPlayerPosition().CellId);
	const uint32 CellIndex = Cell & 0xFFFFu;
	const UACETerrainPresenterComponent* Terrain = Presenter.Get();
	if (!Terrain || Terrain->LoadRadius <= 0 || CellIndex == 0 || !Terrain->NeedsExteriorTerrain(Cell)
		|| Dat->IsInPortalSpace() || !Terrain->IsLandblockSpawned(Cell))
	{
		SetShown(false);
		return;
	}
	if (!EnsureBake(Dat->GetDatDirectory()) || !EnsureMesh(*Dat))
	{
		return;
	}

	// Leave out every landblock the client draws itself.
	const FIntPoint Center(int32(Cell >> 24), int32((Cell >> 16) & 0xFFu));
	const int32 HoleRadius = Terrain->LoadRadius + 2;
	TSet<FIntPoint> Holes;
	for (int32 X = FMath::Max(0, Center.X - HoleRadius); X <= FMath::Min(254, Center.X + HoleRadius); ++X)
	{
		for (int32 Y = FMath::Max(0, Center.Y - HoleRadius); Y <= FMath::Min(254, Center.Y + HoleRadius); ++Y)
		{
			if (Terrain->IsLandblockSpawned((uint32(X) << 24) | (uint32(Y) << 16)))
			{
				Holes.Add(FIntPoint(X, Y));
			}
		}
	}
	UpdateDetail(Center, Dat->GetDatDirectory());
	Follow(Center, Radius, PersonalFarTerrain::DetailRing(), HoleRadius, MoveTemp(Holes), Terrain->WorldScale,
		PersonalFog::TextureRings(Dat->IsWorldDistanceFogEnabled() ? PersonalFog::MaxLandblocks() : PersonalFog::NoLimit)); // personal: fog-distance
	if (Built.Radius <= 0)
	{
		// Nothing to show until the first ground is complete.
		return;
	}

	const bool bWantWireframe = CVarFarTerrainWireframe.GetValueOnGameThread() != 0 && GEngine && GEngine->WireframeMaterial;
	if (bWantWireframe != bWireframe)
	{
		bWireframe = bWantWireframe;
		auto Use = [&](UPersonalFarGroundComponent& Component)
		{
			UMaterialInterface* Wire = bWireframe ? GEngine->WireframeMaterial.Get() : nullptr;
			Component.SetMaterial(0, Wire ? Wire : ShellMaterial.Get());
			Component.SetMaterial(1, Wire ? Wire : DetailMaterial.Get());
		};
		Use(*ShellMesh);
		for (const auto& Pair : Pieces) Use(*Pair.Value);
	}
	SetShown(true);
}
