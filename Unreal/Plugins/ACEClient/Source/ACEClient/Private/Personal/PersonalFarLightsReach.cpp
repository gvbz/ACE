#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarRooms.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Dat/ACESetupMeshBuilder.h"
#include "ACEDatSubsystem.h"

namespace PersonalFarLightsReach
{
namespace
{
	constexpr int32 Blocks = 255;

	template <typename T, typename F> bool ReadDat(const FACEDatDatabase& Database, uint32 Id, T& Out, F&& Unpack)
	{
		TArray<uint8> Bytes;
		if (!Database.ReadFile(Id, Bytes)) return false;
		FACEDatCursor Cursor(Bytes);
		return Unpack(Cursor, Out);
	}

	/** What a model carries, each model read once. */
	struct FModelFacts
	{
		TArray<FACEDatLightInfo> Lights;
		/** Its default script makes particles; how far the client draws them (the particle model's degrade distance). */
		bool bEmitter = false;
		float EmitterReach = 0.f;
		/** The emitters the client creates, for the flame. */
		TArray<PersonalFarLightsFlames::FEmitter> Emitters;
		/** One of them looks like fire or light. */
		bool bFire = false;
		/** The corners of what the client draws for it, in the object's space. Only for a model with a light or a fire emitter. */
		TArray<FVector3f> Shape;
	};

	class FModels
	{
	public:
		explicit FModels(FACEDatDatabase& InPortal) : Portal(InPortal), Textures(&InPortal, nullptr) {}
		const FModelFacts* Find(uint32 Id)
		{
			if ((Id >> 24) != 2) return nullptr;
			if (const auto* Found = Known.Find(Id)) return Found->Get();
			TSharedPtr<FModelFacts> Facts = MakeShared<FModelFacts>();
			FACEDatSetupModel Setup;
			if (ReadDat(Portal, Id, Setup, &ACEDatUnpack::UnpackSetupModel))
			{
				// The same lights as the world pack's index keeps.
				for (const auto& Pair : Setup.Lights)
					if (Pair.Value.Intensity > 0.f && Pair.Value.Falloff > 0.f && (Pair.Value.Color & 0xFFFFFFu) != 0) Facts->Lights.Add(Pair.Value);
				PersonalFarLightsFlames::ReadEmitters(Portal, Textures, Setup, Facts->Emitters);
				Facts->bEmitter = !Facts->Emitters.IsEmpty();
				for (const auto& Emitter : Facts->Emitters) Facts->EmitterReach = FMath::Max(Facts->EmitterReach, Emitter.Reach);
				Facts->bFire = Facts->Emitters.ContainsByPredicate(&PersonalFarLightsFlames::IsFire);
				if (!Facts->Lights.IsEmpty() || Facts->bFire) ReadShape(Setup, Facts->Shape);
			}
			return Known.Add(Id, Facts).Get();
		}

	private:
		/** As the client places the parts of a landblock's object (FACESetupMeshBuilder::BuildSetup, the resting placement). */
		void ReadShape(const FACEDatSetupModel& Setup, TArray<FVector3f>& Out)
		{
			FACESetupMeshBuilder Meshes(&Portal, nullptr, &Textures);
			const TArray<FTransform3f>* Frames = Setup.PlacementFrames.Find(UACEDatSubsystem::ACEPlacementResting);
			if (!Frames || Frames->IsEmpty()) Frames = &Setup.DefaultPlacementFrames;
			for (int32 I = 0; I < Setup.Parts.Num(); ++I)
			{
				const uint32 Part = Setup.Parts[I];
				FACEDatGfxObj Model;
				if (Part == 0 || Part == 0x010001ECu || Part == 0x0100168Bu || !Meshes.LoadGfxObj(Part, Model)) continue;
				const FTransform3f Frame = Frames->IsValidIndex(I) ? (*Frames)[I] : FTransform3f::Identity;
				const FVector3f Scale = Setup.DefaultScale.IsValidIndex(I) ? Setup.DefaultScale[I] : FVector3f::OneVector;
				TSet<int16> Used;
				for (const auto& Pair : Model.Polygons)
					if (Model.DrawingPolygonIds.IsEmpty() || Model.DrawingPolygonIds.Contains(Pair.Key)) Used.Append(Pair.Value.VertexIds);
				for (const int16 Id : Used)
					if (const FACEDatSWVertex* Vertex = Model.Vertices.Find(uint16(Id))) Out.Add(Frame.TransformPosition(Vertex->Origin * Scale));
			}
		}

		FACEDatDatabase& Portal;
		FACEDatTextureResolver Textures;
		TMap<uint32, TSharedPtr<FModelFacts>> Known;
	};

	/** A room shape's polygons, each shape read once. */
	class FShapes
	{
	public:
		explicit FShapes(const FACEDatDatabase& InPortal) : Portal(InPortal) {}
		const FACEDatCellStruct* Find(uint32 EnvironmentId, uint16 Structure)
		{
			TSharedPtr<FACEDatEnvironment>* Found = Known.Find(EnvironmentId);
			if (!Found)
			{
				TSharedPtr<FACEDatEnvironment> Read = MakeShared<FACEDatEnvironment>();
				ReadDat(Portal, EnvironmentId, *Read, &ACEDatUnpack::UnpackEnvironment);
				Found = &Known.Add(EnvironmentId, Read);
			}
			return (*Found)->Cells.Find(Structure);
		}

	private:
		const FACEDatDatabase& Portal;
		TMap<uint32, TSharedPtr<FACEDatEnvironment>> Known;
	};

	struct FRoom
	{
		FACEDatEnvCell Cell;
		const FACEDatCellStruct* Shape = nullptr;
		bool bRead = false;
		/** The openings to the outside, in the landblock's space; and the portal to each other room, by that room's id. */
		TArray<TArray<FVector3f>> Outside;
		/** For each of Outside, its entry in the landblock's openings. */
		TArray<int32> OutsideIndex;
		TMap<uint16, TArray<FVector3f>> Doors;
		int32 Triangles = 0;
		int32 Lights = 0;
	};

	bool Corners(const FACEDatCellStruct& Shape, const FACEDatEnvCell& Cell, uint16 PolygonId, TArray<FVector3f>& Out)
	{
		const FACEDatPolygon* Polygon = Shape.Polygons.Find(PolygonId);
		if (!Polygon) return false;
		for (const int16 Id : Polygon->VertexIds)
			if (const FACEDatSWVertex* Vertex = Shape.Vertices.Find(uint16(Id))) Out.Add(Cell.Origin + Cell.Orientation.RotateVector(Vertex->Origin));
		return Out.Num() >= 3;
	}

	/** Whether a place of the landblock is in the room: the client's own walk (UACEDatSubsystem::IsPointInsideEnvCell, retail's point_in_cell). */
	bool IsIn(const FRoom& Room, const FVector3f& Place)
	{
		if (!Room.Shape) return false;
		const FVector3f Own = Room.Cell.Orientation.GetNormalized().UnrotateVector(Place - Room.Cell.Origin);
		const TArray<FACEDatCellBspNode>& Nodes = Room.Shape->CellBspNodes;
		for (int32 At = 0, Step = 0; Step < 4096 && Nodes.IsValidIndex(At); ++Step)
		{
			const FACEDatCellBspNode& Node = Nodes[At];
			if (Node.bLeaf) return true;
			if (Node.Plane.X * Own.X + Node.Plane.Y * Own.Y + Node.Plane.Z * Own.Z + Node.Plane.W < -.0002f) return false;
			if (Node.PosChild == INDEX_NONE) return true;
			At = Node.PosChild;
		}
		return false;
	}
}

const TCHAR* Name(EWay Way)
{
	static const TCHAR* const Names[] = {TEXT("outdoors"), TEXT("own opening, in reach"), TEXT("own opening, out of reach"), TEXT("one room away, in reach"), TEXT("further or no way out")};
	return Names[int32(Way)];
}

uint64 Key(uint16 Landblock, const FVector3f& Place, uint32 Color)
{
	uint32 Bits[5] = {Landblock, 0, 0, 0, Color};
	FMemory::Memcpy(Bits + 1, &Place, sizeof(Place));
	return CityHash64(reinterpret_cast<const char*>(Bits), sizeof(Bits));
}

float Distance(const FVector3f& Point, TConstArrayView<FVector3f> Polygon, FVector3f* Closest)
{
	float Best = MAX_flt;
	for (int32 I = 2; I < Polygon.Num(); ++I)
	{
		const FVector Near = FMath::ClosestPointOnTriangleToPoint(FVector(Point), FVector(Polygon[0]), FVector(Polygon[I - 1]), FVector(Polygon[I]));
		const float Far = float(FVector::Dist(Near, FVector(Point)));
		if (Far >= Best) continue;
		Best = Far;
		if (Closest) *Closest = FVector3f(Near);
	}
	return Best;
}

bool Run(FACEDatDatabase& Cell, FACEDatDatabase& Portal, TArray<FLightWay>& Out, FCounts* Counts, const std::atomic<bool>* Cancel, TArray<FOpening>* Openings)
{
	if (!Cell.IsOpen() || !Portal.IsOpen()) return false;
	const double Start = FPlatformTime::Seconds();
	FModels Models(Portal);
	FShapes Shapes(Portal);
	Out.Reset();
	if (Openings) Openings->Reset();
	TArray<FOpening> Here;
	for (int32 Index = 0; Index < Blocks * Blocks; ++Index)
	{
		if (Cancel && *Cancel) return false;
		const uint16 Landblock = uint16(((Index / Blocks) << 8) | (Index % Blocks));
		const uint32 High = uint32(Landblock) << 16;
		FACEDatLandblockInfo Info;
		if (!ReadDat(Cell, High | 0xFFFEu, Info, &ACEDatUnpack::UnpackLandblockInfo)) continue;
		const int32 FirstLight = Out.Num();

		// Returns the lights added. Way is called with each light.
		auto AddObject = [&](uint32 Id, const FVector3f& Origin, const FQuat4f& Rotation, bool bOutdoors, TFunctionRef<EWay(FLightWay&)> Way)
		{
			const FModelFacts* Facts = Models.Find(Id);
			if (!Facts) return 0;
			FBox3f Turned(ForceInit);
			if (bOutdoors)
				for (const FVector3f& Corner : Facts->Shape) Turned += Origin + Rotation.RotateVector(Corner);
			for (const FACEDatLightInfo& From : Facts->Lights)
			{
				FLightWay& Light = Out.AddDefaulted_GetRef();
				Light.Landblock = Landblock;
				Light.Place = Origin + Rotation.RotateVector(From.Origin);
				Light.Color = From.Color;
				Light.Intensity = From.Intensity;
				Light.Falloff = From.Falloff;
				Light.Setup = Id;
				Light.Object = Origin;
				Light.bFlame = bOutdoors && PersonalFarLightsFlames::Place(Facts->Emitters, From.Origin, Origin, Rotation, Light.Flame);
				// A flame whose pictures are all black (the smoke of 02001582) has no color of its own: the light's.
				if (Light.bFlame && !Light.Flame.bLit) Light.Flame.Color = PersonalFarLightsFlames::FullLevel(FLinearColor(FColor(From.Color)));
				if (Turned.IsValid)
				{
					const FVector3f Drawn = Light.Drawn();
					auto Side = [bFlame = Light.bFlame](float Meters) { return FMath::Clamp(Meters, 0.f, bFlame ? PersonalFarLights::AheadMost : PersonalFarLights::AheadMostLight); };
					Light.Sides = FVector4f(Side(Turned.Max.X - Drawn.X), Side(Drawn.X - Turned.Min.X), Side(Turned.Max.Y - Drawn.Y), Side(Drawn.Y - Turned.Min.Y));
				}
				Light.Way = Way(Light);
				if (Counts)
				{
					++Counts->Ways[int32(Light.Way)];
					Counts->Intensities.Add(From.Intensity);
				}
			}
			// An object with a flame script and no light: its fire emitters are its lights, one a flame.
			if (bOutdoors && Facts->Lights.IsEmpty() && Facts->bEmitter)
			{
				TArray<PersonalFarLightsFlames::FFlame> Flames;
				if (Facts->bFire) PersonalFarLightsFlames::PlaceAll(Facts->Emitters, Origin, Rotation, Flames);
				int32 Added = 0;
				for (const PersonalFarLightsFlames::FFlame& Flame : Flames)
				{
					FLightWay& Light = Out.AddDefaulted_GetRef();
					Light.Landblock = Landblock;
					Light.Place = Flame.Core;
					Light.Color = (Flame.Color.ToFColor(true).DWColor() & 0xFFFFFFu) | 0xFF000000u;
					Light.Intensity = PersonalFarLights::ReferenceIntensity;
					Light.Falloff = PersonalFarLights::ReferenceFalloff;
					Light.Setup = Id;
					Light.Object = Origin;
					Light.bFlame = Light.bEffect = true;
					Light.Flame = Flame;
					if (Turned.IsValid)
					{
						auto Side = [](float Meters) { return FMath::Clamp(Meters, 0.f, PersonalFarLights::AheadMost); };
						Light.Sides = FVector4f(Side(Turned.Max.X - Flame.Core.X), Side(Flame.Core.X - Turned.Min.X), Side(Turned.Max.Y - Flame.Core.Y), Side(Flame.Core.Y - Turned.Min.Y));
					}
					// One in a building's room is behind its walls, and no room light: left out.
					Way(Light);
					if (Light.bInside) Out.Pop(EAllowShrinking::No);
					else ++Added;
				}
				if (Counts)
				{
					++Counts->ScriptedObjects;
					Counts->EffectObjects += Added > 0;
					Counts->EffectFlames += Added;
					FScripted& Scripted = Counts->Scripted.FindOrAdd(Id);
					if (Scripted.Objects++ == 0)
					{
						Scripted.FirstLandblock = Landblock;
						Scripted.bFire = Facts->bFire;
						Scripted.Emitters = Facts->Emitters;
					}
					Scripted.Flames += Added;
					if (Scripted.Landblocks.Num() < 64) Scripted.Landblocks.AddUnique(Landblock);
				}
			}
			if (Counts && (Facts->bEmitter || !Facts->Lights.IsEmpty()))
			{
				++(Facts->Lights.IsEmpty() ? Counts->ObjectsEmitterOnly : Facts->bEmitter ? Counts->ObjectsLightAndEmitter : Counts->ObjectsLightOnly);
				(Facts->bEmitter ? Counts->LightsWithEmitter : Counts->LightsWithoutEmitter) += Facts->Lights.Num();
				if (bOutdoors && Facts->bEmitter && !Facts->Lights.IsEmpty()) Counts->EmitterReach.Add(Facts->EmitterReach);
			}
			return Facts->Lights.Num();
		};

		// Every room of the landblock's buildings, from their doors and windows, then from room to room.
		TMap<uint16, FRoom> Rooms;
		TArray<uint16> Open;
		auto Visit = [&](uint16 Id)
		{
			if (!PersonalFarRooms::IsRoom(Id) || Id >= 0xFFFE || Rooms.Contains(Id)) return;
			Rooms.Add(Id);
			Open.Add(Id);
		};
		for (const FACEDatLandblockBuilding& Building : Info.Buildings)
			for (const FACEDatBuildingPortal& Door : Building.Portals) Visit(Door.OtherCellId);
		TArray<uint16> Order;
		Here.Reset();
		while (!Open.IsEmpty())
		{
			const uint16 Id = Open.Pop(EAllowShrinking::No);
			FACEDatEnvCell Read;
			if (!ReadDat(Cell, High | Id, Read, &ACEDatUnpack::UnpackEnvCell)) continue;
			for (const FACEDatCellPortal& Door : Read.CellPortals) Visit(Door.OtherCellId);
			// Visit may have moved the map's entries.
			FRoom& Room = Rooms.FindChecked(Id);
			Room.Cell = MoveTemp(Read);
			Room.bRead = true;
			Order.Add(Id);
			const FACEDatCellStruct* Shape = Shapes.Find(Room.Cell.EnvironmentId, Room.Cell.CellStructure);
			if (!Shape) continue;
			Room.Shape = Shape;
			// The room's middle: an opening's way out points away from it.
			FVector3f Middle = Room.Cell.Origin;
			if (!Shape->Vertices.IsEmpty())
			{
				FVector3f Sum = FVector3f::ZeroVector;
				for (const auto& Pair : Shape->Vertices) Sum += Pair.Value.Origin;
				Middle += Room.Cell.Orientation.RotateVector(Sum / float(Shape->Vertices.Num()));
			}
			for (const FACEDatCellPortal& Door : Room.Cell.CellPortals)
			{
				TArray<FVector3f> Polygon;
				if (!Corners(*Shape, Room.Cell, Door.PolygonId, Polygon)) continue;
				if (Door.IsOutsidePortal())
				{
					FOpening& Opening = Here.AddDefaulted_GetRef();
					Opening.Landblock = Landblock;
					FVector3f Center = FVector3f::ZeroVector, Normal = FVector3f::ZeroVector;
					for (int32 I = 0; I < Polygon.Num(); ++I)
					{
						Center += Polygon[I];
						Normal += FVector3f::CrossProduct(Polygon[I] - Polygon[0], Polygon[(I + 1) % Polygon.Num()] - Polygon[0]);
					}
					Center /= float(Polygon.Num());
					Normal = Normal.GetSafeNormal(1.e-8f, FVector3f::UpVector);
					if (FVector3f::DotProduct(Normal, Center - Middle) < 0.f) Normal = -Normal;
					Opening.Normal = Normal;
					Opening.Place = Center + Normal * OpeningOut;
					Room.OutsideIndex.Add(Here.Num() - 1);
					Room.Outside.Add(MoveTemp(Polygon));
				}
				else if (!Room.Doors.Contains(Door.OtherCellId)) Room.Doors.Add(Door.OtherCellId, MoveTemp(Polygon));
			}
			// What is drawn: the polygons of the drawing tree, as triangles.
			for (const auto& Pair : Shape->Polygons)
				if (Shape->DrawingPolygonIds.IsEmpty() || Shape->DrawingPolygonIds.Contains(Pair.Key)) Room.Triangles += FMath::Max(int32(Pair.Value.VertexIds.Num()) - 2, 0);
		}
		// The way out of a light in a room; it gives its share to every opening it reaches.
		auto WayOut = [&](const FRoom& Room, const FLightWay& Light)
		{
			const FVector3f Place = Light.Drawn();
			const float Falloff = Light.Falloff;
			// Every opening the light reaches takes its share; one opening takes a light once, by its shortest way.
			TArray<TPair<int32, float>, TInlineAllocator<8>> Given;
			auto Give = [&](int32 To, float Far)
			{
				for (auto& Pair : Given)
					if (Pair.Key == To)
					{
						Pair.Value = FMath::Min(Pair.Value, Far);
						return;
					}
				Given.Emplace(To, Far);
			};
			const bool bOwn = !Room.Outside.IsEmpty();
			if (bOwn)
			{
				for (int32 I = 0; I < Room.Outside.Num(); ++I)
					if (const float Far = Distance(Place, Room.Outside[I]); Far <= Falloff) Give(Room.OutsideIndex[I], Far);
			}
			else
				for (const auto& Door : Room.Doors)
				{
					const FRoom* Next = Rooms.Find(Door.Key);
					if (!Next || Next->Outside.IsEmpty()) continue;
					FVector3f Through = Place;
					const float First = Distance(Place, Door.Value, &Through);
					if (First > Falloff) continue;
					for (int32 I = 0; I < Next->Outside.Num(); ++I)
						if (const float Far = First + Distance(Through, Next->Outside[I]); Far <= Falloff) Give(Next->OutsideIndex[I], Far);
				}
			const float Whole = PersonalFarLights::Brightness(Light.Intensity, Falloff);
			const FLinearColor Color = FLinearColor(FColor(Light.Color));
			for (const auto& Pair : Given)
			{
				const float Share = Whole * (1.f - Pair.Value / Falloff);
				if (Share <= 0.f) continue;
				for (int32 Set = bOwn ? 0 : 1; Set < 2; ++Set)
				{
					FLit& Lit = Here[Pair.Key].Lit[Set];
					Lit.Brightness += Share;
					Lit.Color += Color * Share;
					++Lit.Lights;
					if (Share <= Lit.Best) continue;
					Lit.Best = Share;
					Lit.Setup = Light.Setup;
					Lit.Falloff = Falloff;
				}
			}
			if (Counts && !Given.IsEmpty()) ++(Given.Num() == 1 ? Counts->LightsToOne : Counts->LightsToMore);
			return bOwn ? (Given.IsEmpty() ? EWay::OwnOutOfReach : EWay::OwnInReach) : (Given.IsEmpty() ? EWay::NoWay : EWay::NextInReach);
		};
		// Outdoors: the landblock's objects and the buildings' own models (no script runs on those). One whose light is drawn in a
		// room of a building is a room light: its place is behind the building's walls.
		auto Outdoors = [&](FLightWay& Light)
		{
			const FVector3f Drawn = Light.Drawn();
			for (const uint16 Id : Order)
				if (const FRoom& Room = Rooms.FindChecked(Id); IsIn(Room, Drawn))
				{
					Light.bInside = true;
					// A flame with no light gives nothing to the room's openings.
					return Light.bEffect ? EWay::NoWay : WayOut(Room, Light);
				}
			return EWay::Outdoor;
		};
		for (const FACEDatLandblockStab& Stab : Info.Objects) AddObject(Stab.Id, Stab.Origin, Stab.Orientation, true, Outdoors);
		for (const FACEDatLandblockBuilding& Building : Info.Buildings) AddObject(Building.ModelId, Building.Origin, Building.Orientation, false, Outdoors);
		for (const uint16 Id : Order)
		{
			FRoom& Room = Rooms.FindChecked(Id);
			for (const FACEDatStab& Stab : Room.Cell.StaticObjects)
				Room.Lights += AddObject(Stab.Id, Stab.Origin, Stab.Orientation, false, [&](FLightWay& Light) { return WayOut(Room, Light); });
		}
		if (Counts) Counts->Openings += Here.Num();
		if (Openings)
			for (FOpening& Opening : Here)
			{
				if (Opening.Lit[1].Brightness <= 0.f) continue;
				for (FLit& Lit : Opening.Lit)
					if (Lit.Brightness > 0.f) Lit.Color = Lit.Color / Lit.Brightness;
				Openings->Add(Opening);
			}
		if (!Counts) continue;

		if (Out.Num() > FirstLight) Counts->LightsPerLandblock.Add(Out.Num() - FirstLight);
		for (const auto& Pair : Rooms)
		{
			if (!Pair.Value.bRead) continue;
			++Counts->AllRooms;
			Counts->AllRoomTriangles += Pair.Value.Triangles;
		}
		for (const FACEDatLandblockBuilding& Building : Info.Buildings)
		{
			++Counts->Buildings;
			// The far rooms' set, taken for every opening: door openings get a panel in the client, so this is the most.
			TArray<uint32> Far;
			for (const FACEDatBuildingPortal& Door : Building.Portals) PersonalFarRooms::AddRooms(High, Door.OtherCellId, Door.StabCells, Far);
			for (const uint32 Id : Far)
			{
				const FRoom* Room = Rooms.Find(uint16(Id & 0xFFFFu));
				if (!Room || !Room->bRead) continue;
				++Counts->FarRooms;
				Counts->FarRoomTriangles += Room->Triangles;
				if (Room->Outside.IsEmpty()) continue;
				++Counts->OpenRooms;
				Counts->OpenRoomTriangles += Room->Triangles;
			}
			// Every room of the building, for its lights.
			int32 Lights = 0;
			if (const FModelFacts* Model = Models.Find(Building.ModelId)) Lights += Model->Lights.Num();
			TSet<uint16> Seen;
			TArray<uint16> Next;
			auto Add = [&](uint16 Id)
			{
				if (!Rooms.Contains(Id) || Seen.Contains(Id)) return;
				Seen.Add(Id);
				Next.Add(Id);
			};
			for (const FACEDatBuildingPortal& Door : Building.Portals) Add(Door.OtherCellId);
			while (!Next.IsEmpty())
			{
				const FRoom& Room = Rooms.FindChecked(Next.Pop(EAllowShrinking::No));
				Lights += Room.Lights;
				for (const FACEDatCellPortal& Door : Room.Cell.CellPortals) Add(Door.OtherCellId);
			}
			Counts->BuildingsWithLight += Lights > 0;
			Counts->LightsPerBuilding.Add(Lights);
		}
	}
	if (Counts) Counts->Seconds = FPlatformTime::Seconds() - Start;
	return true;
}
}
