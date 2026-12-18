#pragma once

#include "CoreMinimal.h"
#include <atomic>

class FACEDatDatabase;

/** Every building and every DAT light of the world, from one pass over the landblock info files and the buildings' rooms. Dungeons are not in it. */
namespace PersonalWorldIndex
{
	/** Where a light comes from. Most room lights do not show from outside, so a reader picks by this. */
	enum class ESource : uint16
	{
		StaticObject,	// an object outdoors
		BuildingModel,	// the building's own model
		OpenRoom,		// a room with a door or window of its own to the outside
		FlaggedRoom,	// any other room the DAT marks as seen from outside
		InnerRoom,		// a room with neither
		Count
	};

#pragma pack(push, 1)
	struct FBuilding
	{
		/** Landblock, X in the high byte. Places are meters in the landblock: east, north, up. */
		uint16 Landblock = 0;
		/** Index into the models. */
		uint16 Model = 0;
		FVector3f Place = FVector3f::ZeroVector;
		/** X, Y, Z, W as shares of 32767. */
		int16 Rotation[4] = {};
	};
	struct FModel
	{
		/** DAT id, and the bounds in the model's own space. */
		uint32 Id = 0;
		FVector3f Low = FVector3f::ZeroVector, High = FVector3f::ZeroVector;
	};
	struct FLight
	{
		uint16 Landblock = 0;
		ESource Source = ESource::StaticObject;
		FVector3f Place = FVector3f::ZeroVector;
		uint32 Color = 0;
		float Intensity = 0.f, Falloff = 0.f, ConeAngle = 0.f;
	};
#pragma pack(pop)
	static_assert(sizeof(FBuilding) == 24 && sizeof(FModel) == 28 && sizeof(FLight) == 32, "These records are in the pack file: raise the layer's version with them");

	struct FIndex
	{
		TArray<FBuilding> Buildings;
		TArray<FModel> Models;
		TArray<FLight> Lights;
	};

	/** Off the game thread. False when cancelled. */
	bool Build(const FACEDatDatabase& Cell, const FACEDatDatabase& Portal, FIndex& Out, const std::atomic<bool>* Cancel = nullptr);
}
