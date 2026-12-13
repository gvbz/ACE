#include "Personal/UI/PersonalUIMapMarks.h"
#include "Mods/ACEWaypointTowns.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "UI/ACERetailMap.h"

namespace PersonalUIMapMarks
{
bool PoisAtZoom(double SmallerSideMeters, const FString& Filter)
{
	return !Filter.IsEmpty() || SmallerSideMeters <= PersonalUIWorld::WorldMeters / 3.0;
}

void Collect(const FPersonalUIMapMarkOptions& Options, TConstArrayView<FACEWaypointLandmark> Atlas, TConstArrayView<FPersonalUIMapLivePortal> Live,
	TArray<FPersonalUIMapMark>& Out)
{
	Out.Reset();
	const bool bTowns = !Options.bDungeon && Options.bTowns;
	const bool bPois = !Options.bDungeon && Options.bPointsOfInterest && Options.bPointsAtZoom;
	if (bTowns)
	{
		for (const ACEWaypointTowns::FTown& Town : ACEWaypointTowns::Locations)
		{
			Out.Add({FVector2D(Town.EastWest, Town.NorthSouth), Town.Name, EPersonalUIMapMark::Town, 0});
		}
		// His three island names: the retail map's picture places, as he turns them into coordinates.
		for (const ACERetailMap::FLocation& Region : ACERetailMap::Locations)
		{
			if (FString(Region.Name).EndsWith(TEXT("Island")))
			{
				Out.Add({FVector2D((Region.X + Region.Width * .5) / 257. * 204. - 101.95, 102.05 - (Region.Y + Region.Height * .5) / 267. * 204.), Region.Name,
					EPersonalUIMapMark::Town, 0});
			}
		}
	}
	if (!Options.bDungeon)
	{
		for (const FACEWaypointLandmark& Place : Atlas)
		{
			const bool bPortal = PersonalUIAtlas::IsPortalType(Place.Type);
			const bool bTown = PersonalUIAtlas::IsTownType(Place.Type);
			if (!(bPortal ? Options.bPortals : bTown ? bTowns : bPois))
			{
				continue;
			}
			if (bTown)
			{
				// An atlas town stands for his town of the same name.
				Out.RemoveAll([&Place](const FPersonalUIMapMark& Existing) { return Existing.Kind == EPersonalUIMapMark::Town && Existing.Name.Equals(Place.Name, ESearchCase::IgnoreCase); });
			}
			Out.Add({Place.Coordinates, Place.Name, bPortal ? EPersonalUIMapMark::Portal : bTown ? EPersonalUIMapMark::Town : EPersonalUIMapMark::PointOfInterest, 0});
		}
	}
	if (Options.bPortals)
	{
		for (const FPersonalUIMapLivePortal& Portal : Live)
		{
			if (!Portal.Position.IsValid())
			{
				continue;
			}
			const uint32 Cell = uint32(Portal.Position.CellId);
			const bool bIndoor = (Cell & 0xFFFFu) >= 0x100u;
			if (Options.bDungeon ? (!bIndoor || (Cell & 0xFFFF0000u) != Options.Landblock) : bIndoor)
			{
				continue;
			}
			Out.Add({ACEWaypoint::Coordinates(Portal.Position), Portal.Name, EPersonalUIMapMark::Portal, bIndoor ? (Cell & 0xFFFF0000u) : 0u});
		}
	}
	// Housing windows (plan 45): the house mark, named House (its label), outdoors only.
	if (Options.House.IsSet() && !Options.bDungeon)
	{
		Out.Add({Options.House.GetValue(), TEXT("House"), EPersonalUIMapMark::House, 0});
	}
	if (!Options.Filter.IsEmpty())
	{
		Out.RemoveAll([&Options](const FPersonalUIMapMark& Mark) { return !Mark.Name.Contains(Options.Filter, ESearchCase::IgnoreCase); });
	}
}

TArray<ACEWaypoint::FMapCluster> Cluster(TConstArrayView<FPersonalUIMapMark> Marks, double UnitsToPx)
{
	TArray<ACEWaypoint::FMapClusterPoint> Points;
	Points.Reserve(Marks.Num());
	for (int32 I = 0; I < Marks.Num(); ++I)
	{
		Points.Add({I, ToClusterSpace(Marks[I].Map, UnitsToPx), Marks[I].Name});
	}
	return ACEWaypoint::ClusterMarkers(MoveTemp(Points), ClusterRadius);
}
}
