#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalHorizon.h"

/** A layer of the world pack: one or more parts, each read on its own. World planes are in texture order, Y (north) * Dim + X (east). */
enum class EPersonalWorldLayer : uint8
{
	/** Parts 0 and 1: the lowest and the highest corner a landblock, X * 255 + Y, as indexes into part 2, the 256 heights in meters (float). */
	Heights,
	/** A part a direction: the horizon's tangent, PersonalHorizon::DecodeTangent. */
	Horizon,
	/** A part a direction: the distance that corrects it above the ground, PersonalHorizon::DecodeInverseDistance. */
	HorizonDistance,
	/** One part: the share of the sky the surrounding land leaves open, 255 = all. A corner's own slope does not count. */
	Sky,
	/** Part 0: PersonalWorldIndex::FBuilding. Part 1: FModel. */
	Buildings,
	/** One part: PersonalWorldIndex::FLight. */
	Lights,
	/** One part: the height of every corner, as an index into part 2 of Heights. */
	Ground,
	Count
};

/**
 * What the client knows about the whole world before a landblock loads: made once from the DAT files, then read from
 * one file. The parts stay compressed in memory; Read unpacks one, from any thread.
 */
class FPersonalWorldPack
{
public:
	static constexpr int32 LayerCount = int32(EPersonalWorldLayer::Count);

	/** The version of a layer this client makes. Raise it when the layer's content changes: only that layer is made again. */
	static uint32 Version(EPersonalWorldLayer Layer);
	static const TCHAR* Name(EPersonalWorldLayer Layer);

	bool Has(EPersonalWorldLayer Layer) const;
	bool IsComplete() const;
	int32 Parts(EPersonalWorldLayer Layer) const { return Layers[int32(Layer)].Parts.Num(); }
	bool Read(EPersonalWorldLayer Layer, int32 Part, TArray<uint8>& Out) const;
	template <typename T> bool ReadAs(EPersonalWorldLayer Layer, int32 Part, TArray<T>& Out) const
	{
		TArray<uint8> Bytes;
		if (!Read(Layer, Part, Bytes) || Bytes.Num() % sizeof(T) != 0) return false;
		Out.SetNumUninitialized(Bytes.Num() / sizeof(T));
		FMemory::Memcpy(Out.GetData(), Bytes.GetData(), Bytes.Num());
		return true;
	}
	int64 RawBytes(EPersonalWorldLayer Layer) const;
	int64 PackedBytes(EPersonalWorldLayer Layer) const;

	/** Compresses the parts into the layer, in place of what it had. */
	void Set(EPersonalWorldLayer Layer, TConstArrayView<TConstArrayView<uint8>> Raw);

	bool Save(const FString& Path, uint64 Key) const;
	/** False when the file is missing, damaged or of other DAT files. A layer of another version is left out. */
	bool Load(const FString& Path, uint64 Key);

private:
	friend class FPersonalWorldPackFileTest;
	friend class FPersonalSkyVisibilityWorldTest;
	struct FPart
	{
		int32 Raw = 0;
		/** Oodle, or the bytes as they are when that is not smaller. */
		TArray<uint8> Packed;
	};
	struct FLayer
	{
		uint32 Version = 0;
		TArray<FPart> Parts;
	};
	FLayer Layers[LayerCount];
};

namespace PersonalWorldPack
{
	using FPackPtr = TSharedPtr<const FPersonalWorldPack, ESPMode::ThreadSafe>;

	struct FSource
	{
		FString DatDirectory;
		/** Where the pack and, when it is needed, the far terrain's bake are kept. */
		FString Folder;
		/** The far terrain's bake with its height levels, when it is there already. */
		PersonalFarTerrainBake::FBakePtr Bake;
		ACELegionsSky::FEnvironmentPtr Artwork;
	};

	FString Path(const FString& Folder, uint64 Key);
	/** Makes the layers the pack does not have. False when the DAT files cannot be read or the work is cancelled. */
	bool BuildMissing(FPersonalWorldPack& Pack, const FSource& Source, const PersonalHorizon::FCancel* Cancel = nullptr);
	/** The pack from its file; what is missing there is made and saved. Off the game thread. Null on failure. */
	FPackPtr LoadOrBuild(const FSource& Source, const PersonalHorizon::FCancel* Cancel = nullptr);
}
