#pragma once

#include "CoreMinimal.h"
#include "Dat/ACEDatFileTypes.h"
#include "Mods/ACEDungeonMapContours.h"

class UACEDatSubsystem;

/**
 * New interface, the map source (map build 1, 2026-12-04): one dungeon's outlines for the map, shared by the Map page and the Compass.
 * The data is Waypoint's (FACEDungeonMapContours), loaded as his map loads it (ACEWaypointPanel.cpp, LoadDungeonCells and the contour
 * step in its Tick): the cells' collision polygons read from the DAT files a few at a time, then the outlines worked out, all inside
 * a time budget per tick. Only geometry is read: no meshes, textures or actors.
 */
class FPersonalUIMapDungeon
{
public:
	/** The loader's time on the game thread in one tick. */
	static constexpr double TickBudgetSeconds = 0.002;
	/** Cells read in one tick at most, as Waypoint. */
	static constexpr int32 CellsPerTick = 2;
	/** Cells of one dungeon at most. */
	static constexpr uint32 MaxCells = 4096;
	/** A floor this near the given height, in meters, is drawn bright. */
	static constexpr double FloorBand = 4.0;
	/** Seconds between tries while the DAT files are not ready. */
	static constexpr double RetrySeconds = 0.5;

	/** An outline piece in map units, with its height in meters. */
	struct FLine
	{
		FVector2D A, B;
		double Z = 0.0;
	};
	/** A floor triangle in map units, with its height in meters. */
	struct FFill
	{
		FVector2D A, B, C;
		double Z = 0.0;
	};

	/** The dungeon to load: a cell id's landblock (0x01430000). Another landblock drops the one loaded; 0 drops it and loads none. */
	void SetLandblock(uint32 InLandblock);
	uint32 Landblock() const { return LandblockValue; }
	/** One tick's work inside the budget. */
	void Tick(UACEDatSubsystem* Dat, double Now);

	/** Every cell is read and every outline worked out. */
	bool IsComplete() const { return CellCountValue > 0 && CellIndex == CellCountValue && Contours.IsComplete(); }
	/** There is work left for Tick. */
	bool IsLoading() const { return LandblockValue != 0 && !bNoCells && !IsComplete(); }
	uint32 CellCount() const { return CellCountValue; }
	uint32 CellsRead() const { return CellIndex; }
	const TArray<FLine>& Lines() const { return LineList; }
	const TArray<FFill>& Fills() const { return FillList; }
	/** The outlines' box in map units. */
	const FBox2D& Bounds() const { return BoundsValue; }
	/** Changes with the landblock and with every line or triangle added. */
	uint32 Version() const { return VersionValue; }
	/** The longest tick so far, in seconds. */
	double LongestTick() const { return LongestTickValue; }
	int32 InputEdgeCount() const { return Contours.InputEdgeCount(); }

private:
	void ReadCells(UACEDatSubsystem& Dat, double Until);
	FVector2D MapOf(const FVector& Local) const;

	uint32 LandblockValue = 0;
	uint32 CellIndex = 0;
	uint32 CellCountValue = 0;
	bool bNoCells = false;
	double NextTry = 0.0;
	FACEDungeonMapContours Contours;
	TMap<uint32, FACEDatEnvironment> Environments;
	TArray<FLine> LineList;
	TArray<FFill> FillList;
	FBox2D BoundsValue = FBox2D(ForceInit);
	uint32 VersionValue = 0;
	double LongestTickValue = 0.0;
};
