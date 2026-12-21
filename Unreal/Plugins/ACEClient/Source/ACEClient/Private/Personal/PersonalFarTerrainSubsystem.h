#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Async/Future.h"
#include "Containers/Queue.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalFarGroundComponent.h"
#include "Personal/PersonalFarTerrainDetail.h"
#include "PersonalFarTerrainSubsystem.generated.h"

class UACETerrainPresenterComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
struct FPersonalFarTerrainMesh;

/**
 * Personal far terrain: continues the terrain past the loaded landblocks, out to the Far Terrain Radius setting. It has no
 * collision and no shadows. The ground at its true height is drawn from pieces that stay while the player walks (Pieces); past
 * it one shell, made again at each landblock crossing. Both change together, once everything the new place needs is there.
 */
UCLASS()
class UPersonalFarTerrainSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	/** Seconds between checks of the player's landblock, the loaded terrain and the setting. */
	static constexpr float UpdateSeconds = 0.1f;
	/** What one frame may spend on ground that workers have made: seconds of the game thread, and bytes for the graphics card. */
	static constexpr double StepSeconds = 0.001;
	static constexpr int64 StepBytes = 1 << 20;
	/** The same while there is no ground where the player is: at login and after a portal. */
	static constexpr double FirstStepSeconds = 0.002;
	static constexpr int64 FirstStepBytes = 8 << 20;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** The world data, shared with the far scenery. Null until it is loaded; it loads when the far terrain is first shown. */
	PersonalFarTerrainBake::FBakePtr GetBake() const { return Bake; }

	/** The world's color picture (one texel a 24 m cell) once the far terrain has made its texture, else null. The new interface's map draws the same texture. */
	UTexture2D* GetColorTexture() const { return ColorTexture; }

	/** Landblocks of distant ground currently drawn around the player. */
	int32 VisibleRadius() const;

	/** Safe camera-to-edge fog limit of the currently visible mesh, including delayed recentering. */
	float FogCoverageDistanceCm(const FVector& CameraLocation) const;

	/**
	 * The rings of landblocks around the player's whose ground is drawn at its true height: those of the shell that is there, or of
	 * the one that will be built first, so that its buildings can be made ahead.
	 */
	int32 NativeRing() const;
	/** How far from Place (the player's) that ground reaches in every direction now, in Unreal units; 0 without a shell. Far buildings and the far lights' wall check end there. */
	float NativeReachCm(const FVector& Place) const;

private:
	friend class FACELegionsSkyTest;
	friend class FPersonalFarGroundMeasureTest;
	friend class FPersonalFarBuildingsDrawTest;
	friend class FPersonalLoadCenterRingsTest;
	friend struct FPersonalFarGroundTestAccess;

	/** What a shell is made from, and the exact ground inside it. */
	struct FKey
	{
		FIntPoint Center = FIntPoint(MIN_int32, MIN_int32);
		int32 Radius = 0;
		int32 HoleRadius = 0;
		float WorldScale = 0.f;
		/** The cells the pieces draw (FPersonalFarTerrainMesh::NativeCells). */
		FIntRect Native;
		/** The cells of the shell with the detail texture; empty when the pieces have all of them. */
		FIntRect Detail;
		bool operator==(const FKey&) const = default;
	};
	struct FShell
	{
		FKey Key;
		FIntRect Coverage;
		TArray<FPersonalFarGroundPartRef> Parts;
		int32 Submitted = 0;
		/** False for a mesh with the exact ground in it (tests): then no piece is drawn. */
		bool bPieces = true;
		double WorkerSeconds = 0.;
	};
	using FShellRef = TSharedRef<FShell, ESPMode::ThreadSafe>;
	struct FMadePiece
	{
		FIntPoint Piece = FIntPoint::ZeroValue;
		FPersonalFarGroundPartRef Part;
		double WorkerSeconds = 0.;
	};
	using FMadePieces = TQueue<FMadePiece, EQueueMode::Mpsc>;

	void Update();
	/** Draw the ground around Center, without Holes (the landblocks the client draws itself). Starts what is missing on workers. */
	void Follow(FIntPoint Center, int32 Radius, int32 SceneryRadius, int32 HoleRadius, TSet<FIntPoint>&& Holes, float WorldScale, int32 FogRings);
	/** Once a frame while workers make ground: take some of it, within the budget, and draw it when it is complete. */
	void Step();
	bool IsMaking() const { return Coming.IsSet() || !Making.IsEmpty() || !Retired.IsEmpty(); }
	void ScheduleStep();
	void StartMissing();
	void AddPiece(FMadePiece&& Made);
	/** Every piece of these cells is there. */
	bool HasPieces(const FIntRect& Cells) const;
	/** Some landblock of the piece is in the ground that is drawn, coming or wanted. */
	bool IsNeeded(FIntPoint Piece) const;
	/** Draw this shell and the pieces inside it from now on, in one frame. */
	void Show(FShell& Shell);
	/** Which landblocks of each piece are drawn, and with which texture: from the drawn ground, BuiltHoles and the detail texture's place. */
	void RefreshPieces();
	static FShellRef MakeShell(const FPersonalFarTerrainMesh& Mesh, const FKey& Key, ERHIFeatureLevel::Type FeatureLevel);
	void ClearPieces();
	void ReleaseTerrain();
	/** True when the bake is loaded. Starts the load on first use. */
	bool EnsureBake(const FString& DatDirectory);
	bool EnsureMesh(class UACEDatSubsystem& Dat);
	void SetShown(bool bShown);
	/** Draw a whole mesh at once, with no pieces: for pictures of a fixed place (tests). */
	void ApplyMesh(const TSharedRef<FPersonalFarTerrainMesh, ESPMode::ThreadSafe>& Mesh, int32 Radius, TSet<FIntPoint>&& Holes, float WorldScale,
		TOptional<FIntPoint> InDetailCenter);
	/** Start bringing the detail texture to Center when it is somewhere else. */
	void UpdateDetail(FIntPoint Center, const FString& DatDirectory);
	/** Game thread: copy what a worker made into the detail texture. */
	void ApplyDetail(FIntPoint Center, const TSharedRef<TArray<FPersonalFarTerrainDetail::FUpload>, ESPMode::ThreadSafe>& Uploads);
	bool EnsureDetailTexture();

	UPROPERTY()
	TObjectPtr<AActor> ShellActor;
	UPROPERTY()
	TObjectPtr<UPersonalFarGroundComponent> ShellMesh;
	/** The exact ground, by piece (PersonalFarTerrainMesh::PieceOf). */
	UPROPERTY()
	TMap<FIntPoint, TObjectPtr<UPersonalFarGroundComponent>> Pieces;
	/** Pieces no longer drawn, taken away a few a frame. */
	UPROPERTY()
	TArray<TObjectPtr<UPersonalFarGroundComponent>> Retired;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> ShellMaterial;
	UPROPERTY()
	TObjectPtr<UTexture2D> ColorTexture;

	TWeakObjectPtr<UACETerrainPresenterComponent> Presenter;
	FTimerHandle UpdateTimer;
	/** Runs Step in the next frame. */
	FTimerHandle StepTimer;

	PersonalFarTerrainBake::FBakePtr Bake;
	TFuture<PersonalFarTerrainBake::FBakePtr> PendingBake;
	bool bBakeRequested = false;
	uint64 ArtworkKey = 0;

	/** What is drawn, what a worker makes or waits for its pieces, and what is asked for. Radius 0: nothing. */
	FKey Built;
	TOptional<FKey> Coming;
	FKey Wanted;
	FIntRect BuiltCoverageCells;
	bool bBuiltPieces = true;
	/** What the pieces leave out and draw with the detail texture. */
	TSet<FIntPoint> BuiltHoles;
	int32 FogRingsNow = 0; // personal: fog-distance
	TOptional<FIntPoint> DetailCenterNow;
	bool bShown = false;
	bool bWireframe = false;

	TFuture<FShellRef> PendingShell;
	/** The shell of Coming once it is made. */
	TSharedPtr<FShell, ESPMode::ThreadSafe> NextShell;
	/** Pieces on a worker, and what the workers have made. A new queue drops what comes late for the old one. */
	TSet<FIntPoint> Making;
	TSharedPtr<FMadePieces, ESPMode::ThreadSafe> MadePieces;

	/** Since the start, for tests and measurements. */
	int32 ShellsMade = 0;
	int32 PiecesMade = 0;
	double WorkerSeconds = 0.;

	/** Detail texture: the terrain textures of the landblocks around DetailCenter. */
	UPROPERTY()
	TObjectPtr<UTexture2D> DetailTexture;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DetailMaterial;
	TSharedPtr<FPersonalFarTerrainDetail, ESPMode::ThreadSafe> Detail;
	FPersonalFarTerrainDetail::FBakeTile DetailTiles;
	/** A worker is updating the detail texture. */
	bool bDetailBusy = false;
	/** Landblock the detail texture was last made for. Unset until the first one is there. */
	TOptional<FIntPoint> DetailCenter;
};
