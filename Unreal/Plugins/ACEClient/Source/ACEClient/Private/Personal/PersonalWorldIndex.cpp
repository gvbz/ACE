#include "Personal/PersonalWorldIndex.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"

namespace PersonalWorldIndex
{
namespace
{
	constexpr int32 Blocks = FPersonalFarTerrainBake::LandblockDim;

	template <typename T, typename F> bool ReadDat(const FACEDatDatabase& Database, uint32 Id, T& Out, F&& Unpack)
	{
		TArray<uint8> Bytes;
		if (!Database.ReadFile(Id, Bytes)) return false;
		FACEDatCursor Cursor(Bytes);
		return Unpack(Cursor, Out);
	}

	/** The lights of a setup, each setup read once. */
	class FSetupLights
	{
	public:
		using FLights = TArray<FACEDatLightInfo>;
		explicit FSetupLights(const FACEDatDatabase& InPortal) : Portal(InPortal) {}
		TSharedPtr<const FLights> Find(uint32 Id)
		{
			if ((Id >> 24) != 2) return nullptr;
			if (const auto* Found = Known.Find(Id)) return *Found;
			TSharedPtr<FLights> Lights = MakeShared<FLights>();
			FACEDatSetupModel Setup;
			if (ReadDat(Portal, Id, Setup, &ACEDatUnpack::UnpackSetupModel))
				for (const auto& Pair : Setup.Lights)
					if (Pair.Value.Intensity > 0.f && Pair.Value.Falloff > 0.f && (Pair.Value.Color & 0xFFFFFFu) != 0) Lights->Add(Pair.Value);
			return Known.Add(Id, Lights);
		}

	private:
		const FACEDatDatabase& Portal;
		TMap<uint32, TSharedPtr<const FLights>> Known;
	};

	struct FBlock
	{
		TArray<FACEDatLandblockBuilding> Buildings;
		TArray<FLight> Lights;
	};

	uint16 LandblockOf(int32 Index) { return uint16(((Index / Blocks) << 8) | (Index % Blocks)); }

	void ReadBlock(const FACEDatDatabase& Cell, FSetupLights& Setups, uint16 Landblock, FBlock& Block)
	{
		const uint32 High = uint32(Landblock) << 16;
		FACEDatLandblockInfo Info;
		if (!ReadDat(Cell, High | 0xFFFEu, Info, &ACEDatUnpack::UnpackLandblockInfo)) return;
		auto AddLights = [&](uint32 Id, const FVector3f& Origin, const FQuat4f& Rotation, ESource Source)
		{
			const auto Lights = Setups.Find(Id);
			if (!Lights) return;
			for (const FACEDatLightInfo& From : *Lights)
			{
				FLight& Light = Block.Lights.AddDefaulted_GetRef();
				Light.Landblock = Landblock;
				Light.Source = Source;
				Light.Place = Origin + Rotation.RotateVector(From.Origin);
				Light.Color = From.Color;
				Light.Intensity = From.Intensity;
				Light.Falloff = From.Falloff;
				Light.ConeAngle = From.ConeAngle;
			}
		};
		for (const FACEDatLandblockStab& Stab : Info.Objects) AddLights(Stab.Id, Stab.Origin, Stab.Orientation, ESource::StaticObject);

		// A building's rooms: from its doors and windows, then from room to room.
		TArray<uint16> Open;
		TSet<uint16> Seen;
		auto Visit = [&](uint16 Id)
		{
			if (Id < 0x100 || Id >= 0xFFFE || Seen.Contains(Id)) return;
			Seen.Add(Id);
			Open.Add(Id);
		};
		for (const FACEDatLandblockBuilding& Building : Info.Buildings)
		{
			AddLights(Building.ModelId, Building.Origin, Building.Orientation, ESource::BuildingModel);
			for (const FACEDatBuildingPortal& Door : Building.Portals) Visit(Door.OtherCellId);
		}
		while (!Open.IsEmpty())
		{
			FACEDatEnvCell Room;
			if (!ReadDat(Cell, High | Open.Pop(EAllowShrinking::No), Room, &ACEDatUnpack::UnpackEnvCell)) continue;
			const ESource Source = Room.HasOutsidePortal() ? ESource::OpenRoom : Room.SeesOutside() ? ESource::FlaggedRoom : ESource::InnerRoom;
			for (const FACEDatStab& Stab : Room.StaticObjects) AddLights(Stab.Id, Stab.Origin, Stab.Orientation, Source);
			for (const FACEDatCellPortal& Door : Room.CellPortals) Visit(Door.OtherCellId);
		}
		Block.Buildings = MoveTemp(Info.Buildings);
	}

	void ReadBounds(const FACEDatDatabase& Portal, FModel& Model)
	{
		FBox3f Box(ForceInit);
		auto AddPart = [&](uint32 Id, const FTransform3f& Frame, const FVector3f& Scale)
		{
			FACEDatGfxObj Part;
			if (!ReadDat(Portal, Id, Part, &ACEDatUnpack::UnpackGfxObj)) return;
			for (const auto& Vertex : Part.Vertices) Box += Frame.TransformPosition(Vertex.Value.Origin * Scale);
		};
		if ((Model.Id >> 24) == 1) AddPart(Model.Id, FTransform3f::Identity, FVector3f::OneVector);
		else
		{
			FACEDatSetupModel Setup;
			if (ReadDat(Portal, Model.Id, Setup, &ACEDatUnpack::UnpackSetupModel))
				for (int32 I = 0; I < Setup.Parts.Num(); ++I)
					AddPart(Setup.Parts[I], Setup.DefaultPlacementFrames.IsValidIndex(I) ? Setup.DefaultPlacementFrames[I] : FTransform3f::Identity,
						Setup.DefaultScale.IsValidIndex(I) ? Setup.DefaultScale[I] : FVector3f::OneVector);
		}
		if (!Box.IsValid) return;
		Model.Low = Box.Min;
		Model.High = Box.Max;
	}
}

bool Build(const FACEDatDatabase& Cell, const FACEDatDatabase& Portal, FIndex& Out, const std::atomic<bool>* Cancel)
{
	TArray<FBlock> All;
	All.SetNum(Blocks * Blocks);
	FSetupLights Setups(Portal);
	// More workers would not help: reads of one DAT share a lock.
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		if (Cancel && *Cancel) return false;
		ReadBlock(Cell, Setups, LandblockOf(Index), All[Index]);
	}

	Out = FIndex();
	TMap<uint32, uint16> ModelIndex;
	for (int32 Index = 0; Index < All.Num(); ++Index)
	{
		Out.Lights.Append(All[Index].Lights);
		for (const FACEDatLandblockBuilding& From : All[Index].Buildings)
		{
			uint16* Model = ModelIndex.Find(From.ModelId);
			if (!Model)
			{
				Model = &ModelIndex.Add(From.ModelId, uint16(Out.Models.Num()));
				Out.Models.AddDefaulted_GetRef().Id = From.ModelId;
			}
			FBuilding& Building = Out.Buildings.AddDefaulted_GetRef();
			Building.Landblock = LandblockOf(Index);
			Building.Model = *Model;
			Building.Place = From.Origin;
			const FQuat4f Q = From.Orientation.GetNormalized();
			const float Values[4] = {Q.X, Q.Y, Q.Z, Q.W};
			for (int32 I = 0; I < 4; ++I) Building.Rotation[I] = int16(FMath::RoundToInt32(FMath::Clamp(Values[I], -1.f, 1.f) * 32767.f));
		}
	}
	for (FModel& Model : Out.Models) ReadBounds(Portal, Model);
	return true;
}
}
