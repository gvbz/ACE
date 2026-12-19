#include "Personal/PersonalWorldPack.h"
#include "Personal/PersonalDatKey.h"
#include "Personal/PersonalWorldIndex.h"
#include "Async/ParallelFor.h"
#include "Dat/ACEDatDatabase.h"
#include "HAL/FileManager.h"
#include "Hash/xxhash.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
	constexpr uint32 WorldPackMagic = 0x50574150; // "PAWP"
	constexpr uint32 WorldPackFormat = 1;
	constexpr int32 WorldPackMaxParts = 64;

	struct FWorldPackLayer
	{
		const TCHAR* Name;
		uint32 Version;
	};
	// Sky is made from Horizon, Ground and the 256 heights: raise it too when one of them changes.
	constexpr FWorldPackLayer WorldPackLayers[] = {
		{TEXT("height summary"), 1},
		{TEXT("horizon angles"), 1},
		{TEXT("horizon distances"), 2}, // 2: fitted for 30 m above the ground
		{TEXT("sky visibility"), 2}, // 2: the corner's own slope does not count
		{TEXT("building index"), 1},
		{TEXT("light index"), 1},
		{TEXT("ground height"), 1},
	};
	static_assert(UE_ARRAY_COUNT(WorldPackLayers) == FPersonalWorldPack::LayerCount);

	template <typename T> TConstArrayView<uint8> BytesOf(const TArray<T>& Records)
	{
		return MakeArrayView(reinterpret_cast<const uint8*>(Records.GetData()), int32(Records.Num() * sizeof(T)));
	}
}

uint32 FPersonalWorldPack::Version(EPersonalWorldLayer Layer) { return WorldPackLayers[int32(Layer)].Version; }
const TCHAR* FPersonalWorldPack::Name(EPersonalWorldLayer Layer) { return WorldPackLayers[int32(Layer)].Name; }

bool FPersonalWorldPack::Has(EPersonalWorldLayer Layer) const
{
	const FLayer& Own = Layers[int32(Layer)];
	return Own.Version == Version(Layer) && Own.Parts.Num() > 0;
}

bool FPersonalWorldPack::IsComplete() const
{
	for (int32 L = 0; L < LayerCount; ++L) if (!Has(EPersonalWorldLayer(L))) return false;
	return true;
}

bool FPersonalWorldPack::Read(EPersonalWorldLayer Layer, int32 Part, TArray<uint8>& Out) const
{
	Out.Reset();
	const FLayer& Own = Layers[int32(Layer)];
	if (!Own.Parts.IsValidIndex(Part)) return false;
	const FPart& From = Own.Parts[Part];
	if (From.Packed.Num() == From.Raw)
	{
		Out = From.Packed;
		return true;
	}
	Out.SetNumUninitialized(From.Raw);
	return FCompression::UncompressMemory(NAME_Oodle, Out.GetData(), From.Raw, From.Packed.GetData(), From.Packed.Num());
}

int64 FPersonalWorldPack::RawBytes(EPersonalWorldLayer Layer) const
{
	int64 Sum = 0;
	for (const FPart& Part : Layers[int32(Layer)].Parts) Sum += Part.Raw;
	return Sum;
}

int64 FPersonalWorldPack::PackedBytes(EPersonalWorldLayer Layer) const
{
	int64 Sum = 0;
	for (const FPart& Part : Layers[int32(Layer)].Parts) Sum += Part.Packed.Num();
	return Sum;
}

void FPersonalWorldPack::Set(EPersonalWorldLayer Layer, TConstArrayView<TConstArrayView<uint8>> Raw)
{
	FLayer& Own = Layers[int32(Layer)];
	Own.Version = Version(Layer);
	Own.Parts.Reset();
	Own.Parts.SetNum(Raw.Num());
	ParallelFor(Raw.Num(), [&](int32 I)
	{
		FPart& Part = Own.Parts[I];
		Part.Raw = Raw[I].Num();
		int32 Size = FCompression::CompressMemoryBound(NAME_Oodle, Part.Raw);
		Part.Packed.SetNumUninitialized(Size);
		if (Part.Raw > 0 && FCompression::CompressMemory(NAME_Oodle, Part.Packed.GetData(), Size, Raw[I].GetData(), Part.Raw) && Size < Part.Raw)
		{
			Part.Packed.SetNum(Size, EAllowShrinking::Yes);
		}
		else
		{
			Part.Packed = TArray<uint8>(Raw[I].GetData(), Raw[I].Num());
		}
	}, EParallelForFlags::Unbalanced | EParallelForFlags::BackgroundPriority);
}

bool FPersonalWorldPack::Save(const FString& Path, uint64 Key) const
{
	TArray<uint8> Body;
	FMemoryWriter Writer(Body);
	int64 Total = 0;
	for (int32 L = 0; L < LayerCount; ++L) Total += PackedBytes(EPersonalWorldLayer(L));
	Body.Reserve(int32(Total) + 4096);
	for (int32 L = 0; L < LayerCount; ++L)
	{
		uint32 Id = L, LayerVersion = Layers[L].Version, Count = Layers[L].Parts.Num();
		Writer << Id << LayerVersion << Count;
		for (const FPart& Part : Layers[L].Parts)
		{
			int32 Raw = Part.Raw, Packed = Part.Packed.Num();
			Writer << Raw << Packed;
			Writer.Serialize(const_cast<uint8*>(Part.Packed.GetData()), Packed);
		}
	}
	// The head is written on its own, so the body is hashed and saved without a copy. A file cut short has no whole body.
	TArray<uint8> Head;
	FMemoryWriter HeadWriter(Head);
	uint32 Magic = WorldPackMagic, Format = WorldPackFormat;
	uint64 Hash = FXxHash64::HashBuffer(Body.GetData(), Body.Num()).Hash;
	HeadWriter << Magic << Format << Key << Hash;
	const FString Temporary = Path + TEXT(".tmp");
	{
		const TUniquePtr<FArchive> File(IFileManager::Get().CreateFileWriter(*Temporary, FILEWRITE_Silent));
		if (!File) return false;
		File->Serialize(Head.GetData(), Head.Num());
		File->Serialize(Body.GetData(), Body.Num());
		if (!File->Close())
		{
			IFileManager::Get().Delete(*Temporary, false, true, true);
			return false;
		}
	}
	if (IFileManager::Get().Move(*Path, *Temporary, true, true, false, true)) return true;
	IFileManager::Get().Delete(*Temporary, false, true, true);
	return false;
}

bool FPersonalWorldPack::Load(const FString& Path, uint64 Key)
{
	for (FLayer& Layer : Layers) Layer = FLayer();
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) return false;
	FMemoryReader Reader(Bytes);
	uint32 Magic = 0, Format = 0;
	uint64 StoredKey = 0, Hash = 0;
	constexpr int32 HeadBytes = 2 * sizeof(uint32) + 2 * sizeof(uint64);
	if (Bytes.Num() <= HeadBytes) return false;
	Reader << Magic << Format << StoredKey << Hash;
	if (Magic != WorldPackMagic || Format != WorldPackFormat || StoredKey != Key
		|| Hash != FXxHash64::HashBuffer(Bytes.GetData() + HeadBytes, Bytes.Num() - HeadBytes).Hash)
	{
		return false;
	}
	while (Reader.Tell() < Bytes.Num())
	{
		uint32 Id = 0, Count = 0;
		FLayer Layer;
		Reader << Id << Layer.Version << Count;
		bool bOk = !Reader.IsError() && Count <= uint32(WorldPackMaxParts);
		for (uint32 I = 0; bOk && I < Count; ++I)
		{
			FPart& Part = Layer.Parts.AddDefaulted_GetRef();
			int32 Packed = 0;
			Reader << Part.Raw << Packed;
			bOk = !Reader.IsError() && Packed >= 0 && Part.Raw >= Packed && Packed <= Bytes.Num() - Reader.Tell();
			if (!bOk) break;
			Part.Packed.SetNumUninitialized(Packed);
			Reader.Serialize(Part.Packed.GetData(), Packed);
		}
		if (!bOk)
		{
			for (FLayer& Own : Layers) Own = FLayer();
			return false;
		}
		if (Id < uint32(LayerCount) && Layer.Version == Version(EPersonalWorldLayer(Id))) Layers[Id] = MoveTemp(Layer);
	}
	return true;
}

namespace PersonalWorldPack
{
FString Path(const FString& Folder, uint64 Key) { return Folder / PersonalDatKey::FileName(TEXT("WorldPack"), Key); }

namespace
{
	void SetHeights(FPersonalWorldPack& Pack, const FPersonalFarTerrainBake& Bake)
	{
		constexpr int32 Blocks = FPersonalFarTerrainBake::LandblockDim, Cells = FPersonalFarTerrainBake::CellsPerLandblock;
		TArray<uint8> Low, High;
		Low.Init(0, Blocks * Blocks);
		High.Init(0, Blocks * Blocks);
		for (int32 BX = 0; BX < Blocks; ++BX)
		{
			for (int32 BY = 0; BY < Blocks; ++BY)
			{
				int32 Lowest = Bake.HeightIndex[BX * Cells * FPersonalFarTerrainBake::Dim + BY * Cells], Highest = Lowest;
				for (int32 VX = 0; VX <= Cells; ++VX)
				{
					for (int32 VY = 0; VY <= Cells; ++VY)
					{
						const int32 Index = Bake.HeightIndex[(BX * Cells + VX) * FPersonalFarTerrainBake::Dim + BY * Cells + VY];
						if (Bake.HeightTable[Index] < Bake.HeightTable[Lowest]) Lowest = Index;
						if (Bake.HeightTable[Index] > Bake.HeightTable[Highest]) Highest = Index;
					}
				}
				Low[BX * Blocks + BY] = uint8(Lowest);
				High[BX * Blocks + BY] = uint8(Highest);
			}
		}
		Pack.Set(EPersonalWorldLayer::Heights, {Low, High, MakeArrayView(reinterpret_cast<const uint8*>(Bake.HeightTable), int32(sizeof(Bake.HeightTable)))});
	}

	void SetGround(FPersonalWorldPack& Pack, const FPersonalFarTerrainBake& Bake)
	{
		constexpr int32 Dim = PersonalHorizon::Dim;
		TArray<uint8> Ground;
		Ground.SetNumUninitialized(PersonalHorizon::PlaneBytes);
		for (int32 X = 0; X < Dim; ++X)
			for (int32 Y = 0; Y < Dim; ++Y) Ground[Y * Dim + X] = Bake.HeightIndex[X * Dim + Y];
		Pack.Set(EPersonalWorldLayer::Ground, {Ground});
	}

	void SetPlanes(FPersonalWorldPack& Pack, EPersonalWorldLayer Layer, const TArray<uint8>& Planes)
	{
		TArray<TConstArrayView<uint8>> Parts;
		for (int32 D = 0; D < PersonalHorizon::Directions; ++D) Parts.Add(MakeArrayView(Planes).Slice(D * PersonalHorizon::PlaneBytes, PersonalHorizon::PlaneBytes));
		Pack.Set(Layer, Parts);
	}
}

bool BuildMissing(FPersonalWorldPack& Pack, const FSource& Source, const PersonalHorizon::FCancel* Cancel)
{
	using ELayer = EPersonalWorldLayer;
	const double Start = FPlatformTime::Seconds();
	double Last = Start;
	FString Times;
	auto Note = [&](const TCHAR* What)
	{
		const double Now = FPlatformTime::Seconds();
		Times += FString::Printf(TEXT("%s%s %.2f s"), Times.IsEmpty() ? TEXT("") : TEXT(", "), What, Now - Last);
		Last = Now;
	};
	auto Stop = [Cancel] { return Cancel && *Cancel; };

	const bool bHorizon = !Pack.Has(ELayer::Horizon), bDistance = !Pack.Has(ELayer::HorizonDistance), bSky = !Pack.Has(ELayer::Sky);
	TArray<uint8> Tangents;
	if (!Pack.Has(ELayer::Heights) || !Pack.Has(ELayer::Ground) || bHorizon || bDistance)
	{
		PersonalFarTerrainBake::FBakePtr Bake = Source.Bake;
		if (!Bake || !Bake->HasLevels())
		{
			Bake = MakeShared<FPersonalFarTerrainBake, ESPMode::ThreadSafe>();
			if (!PersonalFarTerrainBake::LoadOrBuild(Source.DatDirectory, *Bake, Source.Artwork, Source.Folder)) return false;
			Bake->BuildLevels();
		}
		Note(TEXT("heights"));
		if (Stop()) return false;
		if (!Pack.Has(ELayer::Heights)) SetHeights(Pack, *Bake);
		if (!Pack.Has(ELayer::Ground)) SetGround(Pack, *Bake);
		if (bHorizon || bDistance)
		{
			// Both come from one march; only the missing one is put in.
			TArray<uint8> Distances;
			if (!PersonalHorizon::Build(PersonalHorizon::FHeights(*Bake), Tangents, Distances, Cancel)) return false;
			Note(TEXT("horizon"));
			if (bHorizon) SetPlanes(Pack, ELayer::Horizon, Tangents);
			if (bDistance) SetPlanes(Pack, ELayer::HorizonDistance, Distances);
			Note(TEXT("compressing it"));
		}
	}
	if (Stop()) return false;
	if (bSky)
	{
		if (Tangents.IsEmpty())
		{
			TArray<uint8> Plane;
			for (int32 D = 0; D < PersonalHorizon::Directions; ++D)
			{
				if (!Pack.Read(ELayer::Horizon, D, Plane) || Plane.Num() != PersonalHorizon::PlaneBytes) return false;
				Tangents.Append(Plane);
			}
		}
		TArray<uint8> Ground, Sky;
		TArray<float> Heights;
		if (!Pack.Read(ELayer::Ground, 0, Ground) || Ground.Num() != PersonalHorizon::PlaneBytes || !Pack.ReadAs(ELayer::Heights, 2, Heights) || Heights.Num() != 256) return false;
		PersonalHorizon::BuildSky(Tangents, Ground, Heights, Sky);
		Pack.Set(ELayer::Sky, {Sky});
		Note(TEXT("sky"));
	}
	if (!Pack.Has(ELayer::Buildings) || !Pack.Has(ELayer::Lights))
	{
		// Own handles: the client's cell DAT is not public, and its reads share one lock with terrain streaming.
		FACEDatDatabase Cell, Portal;
		if (!Cell.Open(Source.DatDirectory / TEXT("client_cell_1.dat")) || !Portal.Open(Source.DatDirectory / TEXT("client_portal.dat"))) return false;
		Note(TEXT("opening the DAT files"));
		PersonalWorldIndex::FIndex Index;
		if (!PersonalWorldIndex::Build(Cell, Portal, Index, Cancel)) return false;
		if (!Pack.Has(ELayer::Buildings)) Pack.Set(ELayer::Buildings, {BytesOf(Index.Buildings), BytesOf(Index.Models)});
		if (!Pack.Has(ELayer::Lights)) Pack.Set(ELayer::Lights, {BytesOf(Index.Lights)});
		Note(TEXT("buildings and lights"));
	}
	UE_LOG(LogTemp, Log, TEXT("PersonalWorldPack: built in %.2f s (%s)"), FPlatformTime::Seconds() - Start, *Times);
	return Pack.IsComplete();
}

FPackPtr LoadOrBuild(const FSource& Source, const PersonalHorizon::FCancel* Cancel)
{
	const double Start = FPlatformTime::Seconds();
	const uint64 Key = PersonalDatKey::OfWorld(Source.DatDirectory);
	const double Keyed = FPlatformTime::Seconds();
	if (!Key)
	{
		UE_LOG(LogTemp, Warning, TEXT("PersonalWorldPack: no DAT files in '%s'; no world pack"), *Source.DatDirectory);
		return nullptr;
	}
	const auto Pack = MakeShared<FPersonalWorldPack, ESPMode::ThreadSafe>();
	const FString File = Path(Source.Folder, Key);
	Pack->Load(File, Key);
	const bool bLoaded = Pack->IsComplete();
	if (!bLoaded)
	{
		if (!BuildMissing(*Pack, Source, Cancel))
		{
			if (!Cancel || !*Cancel) UE_LOG(LogTemp, Warning, TEXT("PersonalWorldPack: the world pack cannot be built from '%s'"), *Source.DatDirectory);
			return nullptr;
		}
		// A failed save only means the next start builds again.
		if (Pack->Save(File, Key)) PersonalDatKey::RemoveOlder(File);
		else UE_LOG(LogTemp, Warning, TEXT("PersonalWorldPack: cannot save '%s'"), *File);
	}
	UE_LOG(LogTemp, Log, TEXT("PersonalWorldPack: %s in %.2f s (key %016llX in %.2f s), file %.1f MB"), bLoaded ? TEXT("loaded") : TEXT("built and saved"),
		FPlatformTime::Seconds() - Start, Key, Keyed - Start, FMath::Max<int64>(IFileManager::Get().FileSize(*File), 0) / 1048576.);
	return Pack;
}
}
