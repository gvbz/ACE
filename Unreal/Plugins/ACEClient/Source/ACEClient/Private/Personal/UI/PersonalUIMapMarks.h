#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Mods/ACEWaypoint.h"

/** What a mark on the map is: a town (gold), a portal (purple), a point of interest (gold), the character's house (a gold house). */
enum class EPersonalUIMapMark : uint8
{
	Town,
	Portal,
	PointOfInterest,
	/** Housing windows (plan 45): the landscape house the character owns, at its outdoor cell. */
	House,
};

struct FPersonalUIMapMark
{
	FVector2D Map = FVector2D::ZeroVector;
	FString Name;
	EPersonalUIMapMark Kind = EPersonalUIMapMark::Town;
	/** 0xXXYY0000 for a mark indoors (a live portal in a dungeon), else 0. */
	uint32 DungeonLandblock = 0;
};

/** A portal object the session knows. */
struct FPersonalUIMapLivePortal
{
	FACEPosition Position;
	FString Name;
};

struct FPersonalUIMapMarkOptions
{
	bool bTowns = true;
	bool bPortals = true;
	bool bPointsOfInterest = false;
	/** The view is close enough for points of interest, or the filter has text (PoisAtZoom). */
	bool bPointsAtZoom = false;
	/** The map shows a dungeon's layout: only the live portals of this landblock are marked. */
	bool bDungeon = false;
	uint32 Landblock = 0;
	FString Filter;
	/** Housing windows (plan 45): the house's coordinates (unset: no house). Shown outdoors with no Show box of its own. */
	TOptional<FVector2D> House;
};

/**
 * New interface, map build 2 (2026-12-04): the marks of the Map page, by Waypoint's rules (ACEWaypointPanel.cpp, RefreshMarkers and
 * UpdateClusters), with Waypoint's own functions for the groups (ACEWaypoint::ClusterMarkers). No Slate.
 */
namespace PersonalUIMapMarks
{
	/** Places closer than this many css px are drawn as one numbered dot (Waypoint's 28). */
	inline constexpr double ClusterRadius = 28.0;
	/**
	 * Waypoint shows the atlas's other places from zoom 3 on (a third of the world across the map's smaller side), or while the filter
	 * has text.
	 */
	bool PoisAtZoom(double SmallerSideMeters, const FString& Filter);
	/**
	 * The marks: his 57 towns and the three island names; the atlas (type Town replaces a town of the same name; types containing
	 * Portal, and Dungeon, are portals; the rest are points of interest); the live portal objects; then the filter.
	 */
	void Collect(const FPersonalUIMapMarkOptions& Options, TConstArrayView<FACEWaypointLandmark> Atlas, TConstArrayView<FPersonalUIMapLivePortal> Live,
		TArray<FPersonalUIMapMark>& Out);
	/**
	 * The marks in groups. The points are the map points times UnitsToPx (Y down), so the groups do not change while the map is
	 * panned: a group's Point less the view's own offset is its place in the view.
	 */
	TArray<ACEWaypoint::FMapCluster> Cluster(TConstArrayView<FPersonalUIMapMark> Marks, double UnitsToPx);
	/** A map point in the space Cluster works in. */
	inline FVector2D ToClusterSpace(FVector2D Map, double UnitsToPx) { return FVector2D(Map.X * UnitsToPx, -Map.Y * UnitsToPx); }
}
