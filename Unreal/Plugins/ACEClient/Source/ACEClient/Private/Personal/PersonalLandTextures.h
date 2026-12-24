#pragma once

#include "CoreMinimal.h"
#include "Dat/ACETerrainBlendCache.h"
#include "RHI.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "UObject/StrongObjectPtr.h"
#include "PersonalLandTextures.generated.h"

class UACEDatSubsystem;
class UACETerrainPresenterComponent;
class UACEWorldTextureMipProvider;
class UMaterialInterface;
class UTexture2D;

/**
 * Crossing hitches: the ground textures of a landblock are unpacked and given to the graphics card by workers, and the materials made
 * from them a few in a frame, nearest the character first. A landblock is placed once all of its textures are there; until then what
 * covers its place stays. Game thread, except where said.
 */
namespace PersonalLandTextures
{
	/**
	 * Whether every ground texture of a landblock is there. The terrain presenter asks before it places one; a no also asks for what is
	 * missing, and has to be asked again. Always yes with personal.LandTextures.Queue 0.
	 */
	bool Ready(UWorld* World, UACEDatSubsystem& Dat, uint32 LandblockId, float WorldScale);
	/** Gives a new texture what a worker has uploaded for it. False: there is nothing for it, and it uploads itself. */
	bool Adopt(UTexture2D& Texture, UACEWorldTextureMipProvider& Provider, const FACETerrainBlendCache::FBlendPtr& Blend);
	/** Ground textures made past the queue, each uploaded in the frame that made it. Measuring. */
	int32 PastQueue();

	/** The ground of every landblock that is placed now: its id, and how many of its sections have no texture on the graphics card. Measuring. */
	TMap<uint32, int32> Placed(UWorld& World);
	/** What the queue has done so far, in one line. Measuring. */
	FString Summary(const UWorld& World);

	/** Milliseconds of the game thread a frame: at play, and behind a loading screen. One material is always made. */
	constexpr double PlayMs = 1., PortalMs = 8.;
	/** Textures unpacked at the same time. */
	constexpr int32 PlayWorkers = 2, PortalWorkers = 5;
	/**
	 * Textures on their way at play: with a worker, or on the card for fewer than FreeFrames frames. The engine sends them through 32 MB of
	 * memory, five of them; past that it takes 32 MB more from Windows, gives it back after the burst, and the graphics card stands still
	 * for both, 13 to 34 ms each time.
	 */
	constexpr int32 OnTheWay = 4, FreeFrames = 3;
	/** A texture nobody asks for any more is let go after this long: its landblock is placed, or no longer wanted. */
	constexpr double KeptSeconds = 2.;

	/** The first mip his provider uploads at the present texture quality. Adopt checks it against the provider's own answer. */
	int32 FirstMip(int32 Mips);
}

/** What waits, is worked on, or is ready to be placed. */
UCLASS()
class UPersonalLandTexturesSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	bool Ready(UACEDatSubsystem& Dat, uint32 LandblockId, float WorldScale);

	struct FCounts
	{
		int32 Asked = 0, Made = 0, Adopted = 0, Dropped = 0, MostOnTheWay = 0;
		double WorstMs = 0.;
	};
	const FCounts& Counts() const { return Total; }
	/** Textures asked for whose material is not made yet. */
	int32 Waiting() const;
	/** Everything held, also what is made and not placed yet. */
	int32 Held() const { return Entries.Num(); }
	/** The order the materials were made in, by distance from the character, for the tests. */
	TArray<float>* MadeAt = nullptr;
	/** No material can be made, for the tests. */
	bool bFailAll = false;

private:
	/** Written by the worker, read by the game thread once Task is done. */
	struct FUpload
	{
		FTextureRHIRef Texture;
		FGraphEventRef Copied;
		int32 FirstMip = 0;
		bool bSRGB = false;
	};
	struct FEntry
	{
		FACETerrainBlendCache::FBlendPtr Blend;
		TSharedPtr<FUpload, ESPMode::ThreadSafe> Upload;
		UE::Tasks::FTask Task;
		/** No material could be made: the landblock is not held up, and its own path does without one, as before. */
		bool bFailed = false;
		/** Counted in Copied. */
		bool bCopied = false;
		/** Holds the material until the landblock's own mesh does. */
		TStrongObjectPtr<UMaterialInterface> Material;
		float Distance = 0.f;
		uint64 AskedFrame = 0;
		double AskedAt = 0.;
	};
	friend bool PersonalLandTextures::Adopt(UTexture2D&, UACEWorldTextureMipProvider&, const FACETerrainBlendCache::FBlendPtr&);

	/** Sends work out and makes materials, up to Budget milliseconds. MostOnTheWay 0: no limit. */
	void Pump(UACEDatSubsystem& Dat, double Budget, int32 Workers, int32 MostOnTheWay);
	static bool IsUploaded(const FEntry& Entry);
	void Send(FEntry& Entry);

	TMap<uint32, FEntry> Entries;
	/** The frames in which the last textures were on the graphics card: the memory they came through is free some frames later. */
	TArray<uint64> Copied;
	/** The entry whose material is being made: the only one Adopt gives anything from. */
	const FEntry* Making = nullptr;
	FCounts Total;
	double PumpedAt = 0.;
	/**
	 * Measuring, with personal.LandTextures.Log 1 and the queue on or off: for each landblock the character comes to, when its ground was
	 * all there; for each teleport, how long the loading screen was and when the world was complete.
	 */
	void Measure(UACEDatSubsystem& Dat);
	TWeakObjectPtr<UACETerrainPresenterComponent> Presenter;
	int32 Block = -1, MadeBefore = 0;
	double BlockAt = 0., LastMissingAt = 0., PortalAt = 0., PortalSeconds = 0.;
	bool bPortal = false;
};
