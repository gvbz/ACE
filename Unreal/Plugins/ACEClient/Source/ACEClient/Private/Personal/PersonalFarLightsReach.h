#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalFarLightsFlames.h"
#include <atomic>

class FACEDatDatabase;

/**
 * Far lights: what the world pack's light index does not hold. Follows every DAT light of a building room to the outside
 * through the room's portals, sums what the room lights give to each opening, and works out the flame of every lit object
 * outdoors and the setup each light belongs to. An outdoor object that stands in a building's room is a room light like the others.
 * One pass over the landblock info files, once a session, in memory; the world pack is not changed.
 */
namespace PersonalFarLightsReach
{
	/** A room light's way to the outside. */
	enum class EWay : uint8
	{
		Outdoor,		// not a room light
		OwnInReach,		// the room has an opening to the outside and the light's falloff reaches it
		OwnOutOfReach,	// the room has one, further away than the falloff
		NextInReach,	// a room next door has one, and the falloff reaches it through the portal between the two
		NoWay,			// further, or no way out
		Count
	};
	const TCHAR* Name(EWay Way);

	struct FLightWay
	{
		uint16 Landblock = 0;
		FVector3f Place = FVector3f::ZeroVector;
		uint32 Color = 0;
		float Intensity = 0.f, Falloff = 0.f;
		EWay Way = EWay::Outdoor;
		/** The object's setup, and its own place in the landblock's space. */
		uint32 Setup = 0;
		FVector3f Object = FVector3f::ZeroVector;
		/** Outdoors, when the object has a flame: where the client draws it, in the landblock's space. */
		bool bFlame = false;
		PersonalFarLightsFlames::FFlame Flame;
		/** The landblock has the object outdoors, but it stands in a building's room: Way is its way to the outside, as a room light's. */
		bool bInside = false;
		/**
		 * Not a DAT light: a flame of an outdoor object with a flame script and no light (PersonalFarLightsFlames::PlaceAll). Place is
		 * the flame's brightest point, Color its color, Intensity and Falloff the reference light's. The world pack has no light for it.
		 */
		bool bEffect = false;
		/** An outdoor object's: how far its own model reaches from Drawn to the east, west, north and south, in meters; 0 on a side where it does not. Not for a building's own model: its walls hide its lights. */
		FVector4f Sides = FVector4f(0.f, 0.f, 0.f, 0.f);
		/** Where the light is drawn: its flame's brightest point, else its own place. */
		FVector3f Drawn() const { return bFlame ? Flame.Core : Place; }
	};
	/** How far outside its opening a room light's sprite stands. */
	constexpr float OpeningOut = .05f;
	/** What the lights of one set give to an opening. */
	struct FLit
	{
		/** The sum over its lights: each one's brightness, less with the way from the light to the opening against its falloff. 0: no light reaches it. */
		float Brightness = 0.f;
		/** Their colors, weighted by that. */
		FLinearColor Color = FLinearColor(0.f, 0.f, 0.f, 0.f);
		/** The brightest light: its object's setup, its falloff and what it gives. */
		uint32 Setup = 0;
		float Falloff = 0.f, Best = 0.f;
		int32 Lights = 0;
	};
	/** A door or window of a building room to the outside that a room light reaches. In the landblock's space. */
	struct FOpening
	{
		uint16 Landblock = 0;
		/** Its middle, OpeningOut outside it; and the way out. */
		FVector3f Place = FVector3f::ZeroVector, Normal = FVector3f::UpVector;
		/** [0] from the lights of its own room (Room Lights 1); [1] with those of the rooms next door (Room Lights 2). */
		FLit Lit[2];
	};

	/** Finds the same light in the world pack's index. */
	uint64 Key(uint16 Landblock, const FVector3f& Place, uint32 Color);

	/** A setup with a flame script and no DAT light, as the landblocks place it outdoors. */
	struct FScripted
	{
		int32 Objects = 0, Flames = 0;
		/** One of its emitters looks like fire or light (PersonalFarLightsFlames::IsFire). */
		bool bFire = false;
		uint16 FirstLandblock = 0;
		TArray<uint16> Landblocks;
		TArray<PersonalFarLightsFlames::FEmitter> Emitters;
	};
	struct FCounts
	{
		int32 Ways[int32(EWay::Count)] = {};
		/** Outdoor objects with a flame script and no DAT light: all of them, those with a fire emitter that stand outdoors, and their flames. By setup in Scripted. */
		int32 ScriptedObjects = 0, EffectObjects = 0, EffectFlames = 0;
		TMap<uint32, FScripted> Scripted;
		/** Objects outdoors and in rooms, by what they carry: a DAT light, and a script that makes particles. */
		int32 ObjectsLightOnly = 0, ObjectsLightAndEmitter = 0, ObjectsEmitterOnly = 0;
		int32 LightsWithoutEmitter = 0, LightsWithEmitter = 0;
		/** How far the client draws the particles of lit objects outdoors, in meters, one entry an object. */
		TArray<float> EmitterReach;
		TArray<float> Intensities;
		/** Buildings, and per building: its lights (rooms and model), the rooms the far rooms take and those with an opening. */
		int32 Buildings = 0, BuildingsWithLight = 0;
		TArray<int32> LightsPerBuilding;
		int64 FarRooms = 0, FarRoomTriangles = 0, OpenRooms = 0, OpenRoomTriangles = 0, AllRooms = 0, AllRoomTriangles = 0;
		/** Lights per landblock, every source, for the landblocks that have any. */
		TArray<int32> LightsPerLandblock;
		/** Openings to the outside of the rooms read; room lights that give to one opening, and to more than one. */
		int32 Openings = 0, LightsToOne = 0, LightsToMore = 0;
		double Seconds = 0.;
	};

	/** The shortest way from a point to a flat polygon with corners in order. */
	float Distance(const FVector3f& Point, TConstArrayView<FVector3f> Polygon, FVector3f* Closest = nullptr);

	/** Off the game thread. False when cancelled or a DAT file is not open. */
	bool Run(FACEDatDatabase& Cell, FACEDatDatabase& Portal, TArray<FLightWay>& Out, FCounts* Counts = nullptr, const std::atomic<bool>* Cancel = nullptr, TArray<FOpening>* Openings = nullptr);
}
