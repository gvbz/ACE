#pragma once

#include "CoreMinimal.h"

struct FACEPosition;

/**
 * New interface, map build 2 (2026-12-04): the own destination. One for the character: a map point (Waypoint's coordinates, X east,
 * Y north), an optional name, and the dungeon's landblock when the point lies indoors (as Waypoint's target carries it).
 */
struct FPersonalUIMapDestination
{
	FVector2D Coordinates = FVector2D::ZeroVector;
	FString Name;
	/** 0xXXYY0000 for a point indoors, else 0. */
	uint32 DungeonLandblock = 0;

	bool operator==(const FPersonalUIMapDestination& Other) const
	{
		return Coordinates == Other.Coordinates && Name == Other.Name && DungeonLandblock == Other.DungeonLandblock;
	}
};

/**
 * The own destination's keeper. It is set by a click on the Map page, an Atlas row, a Contracts link and a chat coordinate link, and
 * stays after arrival until it is cleared. It is saved per character in UIHud.json ("Map").
 *
 * A destination set by a plugin (the Lua service waypoint's set and clear, object actions) lands in Thwargle's plugin host. Own code
 * never sets one there: it looks at the host's GetWaypoint ten times a second and takes a change over. A new point becomes the own
 * destination; a plugin's clear clears the own one. The value the host has when the watch starts (an old target in Waypoint's own
 * profile) is not taken.
 */
namespace PersonalUIMapDestination
{
	bool Has();
	/** The destination; a default one when there is none. */
	const FPersonalUIMapDestination& Get();
	/** Sets it and saves it. Points outside the world (as Waypoint: more than 102 from the middle) are refused. */
	bool Set(FVector2D Coordinates, const FString& Name, uint32 DungeonLandblock, const TCHAR* Why);
	/** Coordinates as text, read by ACEWaypoint::Parse. False when the text is no coordinate pair. */
	bool SetFromText(const FString& Coordinates, const TCHAR* Why);
	void Clear(const TCHAR* Why);
	/** Goes up with every change (set, clear, another character's). */
	int32 Serial();

	/** The dungeon landblock a position's target carries: its landblock when the cell is indoors, else 0. */
	uint32 DungeonOf(const FACEPosition& Position);
	/**
	 * The destination can be pointed to from a position: there is one, and it is not tied to another dungeon (as Waypoint), and it is
	 * not outdoors while the position is indoors (map fixes, 2026-12-04). Where it is false there is no arrow's direction, no distance
	 * and no mark for it.
	 */
	bool CanPointFrom(const FACEPosition& From);
	/** The destination's mark belongs on a map: the outdoor map for one outdoors, the outline of its own dungeon (0xXXYY0000) for one indoors. */
	bool IsOnMap(bool bDungeonMap, uint32 DungeonLandblock);
	/**
	 * The straight distance in meters from a position, as Waypoint works it out (the map distance times 240). Unset without a
	 * destination, for an invalid position, and where the destination cannot be pointed to (CanPointFrom).
	 */
	TOptional<double> DistanceMeters(const FACEPosition& From);
	/** "412 m"; empty when there is no distance. */
	FString DistanceText(const FACEPosition& From);
	/** "42.10N, 33.60E" (ACEWaypoint::Format); empty without a destination. */
	FString CoordinatesText();

	/** Once a frame while the new interface is on: the character's saved destination, and the watch on the plugin host. */
	void Tick();
	/** Seconds between two looks at the plugin host. */
	inline constexpr double WatchSeconds = 0.1;

	/** Tests: the plugin host's GetWaypoint (null: the client's host), and a clock. */
	void SetWatchSourceForTests(TFunction<bool(FVector2D& Coordinates, uint32& DungeonLandblock)> Source);
	void SetClockForTests(TFunction<double()> Now);
	/** Tests: everything forgotten (nothing is written). */
	void ResetForTests();
}
