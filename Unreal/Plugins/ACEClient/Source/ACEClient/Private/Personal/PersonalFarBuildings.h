#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalFarScenery.h"
#include "Personal/PersonalWorldIndex.h"

class FPersonalWorldPack;

/** Every building of the world by landblock, from the world pack's building index. Nothing changes after Make. */
struct FPersonalFarBuildings
{
	using FPtr = TSharedPtr<const FPersonalFarBuildings, ESPMode::ThreadSafe>;

	/** One landblock with buildings. */
	struct FBlock
	{
		FIntPoint Block = FIntPoint::ZeroValue;
		int32 First = 0;
		int32 Count = 0;
		/** Height of the bounds of its tallest building, in meters. */
		float Tallest = 0.f;
	};

	/** By landblock, and within one in the order of its info file. */
	TArray<PersonalWorldIndex::FBuilding> Buildings;
	TArray<PersonalWorldIndex::FModel> Models;
	TArray<FBlock> Blocks;

	static FPtr Make(TArray<PersonalWorldIndex::FBuilding>&& Buildings, TArray<PersonalWorldIndex::FModel>&& Models);
	/** Null when the pack has no buildings. */
	static FPtr FromPack(const FPersonalWorldPack& Pack);

	/** The buildings of a landblock; empty for one without any. */
	TConstArrayView<PersonalWorldIndex::FBuilding> Of(FIntPoint Block) const;
	/** Height of a model's bounds, in meters. At least the height drawn: the bounds have the collision and transparent parts too. */
	float BoundsHeight(const PersonalWorldIndex::FBuilding& Building) const { return Models[Building.Model].High.Z - Models[Building.Model].Low.Z; }

private:
	/** Index into Blocks by landblock id, INDEX_NONE for one without buildings. */
	TArray<int32> ByLandblock;
};

/**
 * The rules for far buildings. A building is drawn as far as its size allows, within the ground the far terrain draws at its true
 * height (UPersonalFarTerrainSubsystem::NativeRing): the objects radius is not for it.
 */
namespace PersonalFarBuildings
{
	/** The furthest ring of the far terrain (PersonalFarTerrainMesh::MaxRadius). */
	inline constexpr int32 LastRing = 96;

	/** From ring NearRing (prepared and hidden for the handoff) to OuterRing, in the world. */
	inline bool IsWanted(FIntPoint Block, FIntPoint Center, int32 OuterRing)
	{
		const int32 Ring = PersonalFarScenery::Ring(Block, Center);
		return Ring >= PersonalFarScenery::NearRing && Ring <= FMath::Min(OuterRing, LastRing)
			&& Block.X >= 0 && Block.Y >= 0 && Block.X < PersonalFarScenery::WorldLandblocks && Block.Y < PersonalFarScenery::WorldLandblocks;
	}

	/** Some of the landblock can be nearer to a player in Center than Rings landblocks: past that its buildings are faded out. */
	inline bool InGround(FIntPoint Block, FIntPoint Center, int32 Rings)
	{
		const int32 X = FMath::Max(FMath::Abs(Block.X - Center.X) - 1, 0), Y = FMath::Max(FMath::Abs(Block.Y - Center.Y) - 1, 0);
		return X * X + Y * Y < Rings * Rings;
	}

	/** Where the building stands in its landblock, by the steps of the client's own shell. */
	FTransform Place(const PersonalWorldIndex::FBuilding& Building, float WorldScale);
}
