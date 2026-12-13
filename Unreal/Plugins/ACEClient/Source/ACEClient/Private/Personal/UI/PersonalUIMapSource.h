#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Containers/Ticker.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Mods/ACEWaypointTiles.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/UI/PersonalUIMapDungeon.h"
#include "Personal/UI/PersonalUIMapView.h"

class UACEDatSubsystem;
class UTexture2D;

/** The two shapes a view is drawn in: the whole rectangle (the Map page), or the disc inside it (the Compass's round map). */
enum class EPersonalUIMapShape : uint8
{
	Rectangle,
	Disc,
};

/**
 * New interface, the map source (map build 1, 2026-12-04): what the Map page and the Compass draw their map from. One source for both.
 *
 * The far view is the color picture of the far-terrain bake (FPersonalFarTerrainBake::ColorPixels, 2048 by 2048, one texel a 24 m
 * cell corner). When the far terrain holds its texture the map draws that one; otherwise the map loads the bake on a worker (the disk
 * cache, or a build from the DAT files) and holds its own texture, which it lets go as soon as the far terrain's is there.
 *
 * The closer view is Waypoint's live tile builder (FACEWaypointTiles) as it is: one builder for every view. A view asks the source on
 * each frame it is shown (Ask); the source asks the builder, in turn for each view, and only on a frame in which a view's need changed
 * or a tile is still on its way. A view's need is its box grown to the builder's tile grid (SnapToTiles), so a view that follows
 * the character has a new need only when it crosses into another tile. When no view has asked for TileHoldSeconds the builder and its tiles are let go.
 *
 * Indoors the map is the dungeon's outlines (FPersonalUIMapDungeon): one dungeon for every view.
 */
class FPersonalUIMapSource
{
public:
	/** Seconds after the last view's last Ask until the tiles, and the far view's texture with them, are let go. */
	static constexpr double TileHoldSeconds = 300.0;
	/**
	 * Live tiles are asked for only when the view is at most this many meters across on its longer side. A wider view draws the far
	 * view alone and asks the builder for nothing. Interim value (map build 2).
	 */
	static constexpr double LiveTilesMaxMeters = 4000.0;
	/** Waypoint's limits for the tiles it keeps (ACEWaypointTiles.cpp:120): the views' needs together are kept inside them. */
	static constexpr int32 MaxTiles = 64;
	static constexpr int64 MaxTilePixels = 8 * 1024 * 1024;
	/** Below this many pixels per map unit the builder makes no tiles (ACEWaypointTiles.cpp:103): the far view alone is drawn. */
	static constexpr double MinTileScale = 2.0;

	/** Where the source gets its surroundings from. Tests replace the pieces they need. */
	struct FEnvironment
	{
		/** The DAT folder; empty while the DAT files are not open. */
		TFunction<FString()> DatDirectory;
		/** The far terrain's color texture when the far terrain holds one, else null. */
		TFunction<UTexture2D*()> FarTerrainTexture;
		/** The client's DAT files, for the dungeon outlines; null while there is no game. */
		TFunction<UACEDatSubsystem*()> Dat;
		/** The far-terrain bake with its color pixels, made on a worker. */
		TFunction<TFuture<PersonalFarTerrainBake::FBakePtr>(const FString&)> LoadBake;
		/** Seconds. */
		TFunction<double()> Now;
	};
	static FEnvironment DefaultEnvironment();

	/** The client's one source. */
	static FPersonalUIMapSource& Get();

	explicit FPersonalUIMapSource(FEnvironment InEnvironment = DefaultEnvironment());
	~FPersonalUIMapSource();

	/** Starts the far view's load when it is not there yet. Nothing waits on the game thread. */
	void EnsureFar();
	/** The far view's texture; null until it is there (the map then draws its plain dark ground). */
	UTexture2D* FarTexture() const { return Far.Get(); }
	const FSlateBrush& FarBrush() const { return FarBrushValue; }
	/** The far view's texture is the far terrain's own (one copy in graphics memory). */
	bool IsFarShared() const { return Far.IsValid() && !bFarOwn; }
	bool IsFarLoading() const { return PendingFar.IsValid(); }
	/** Changes when the far view's texture changes. */
	uint32 FarVersion() const { return FarVersionValue; }

	/**
	 * A shown view tells what it draws, once a frame, under a name of its own (the Map page, the Compass). It starts the far view and
	 * the tiles the view needs; nothing waits on the game thread.
	 */
	void Ask(FName ViewName, const FPersonalUIMapView& View, EPersonalUIMapShape Shape);
	/** The builder's tiles, coarse first (Waypoint's order); null when there are none. Every view draws the ones that reach into it. */
	const TArray<TSharedPtr<FACEWaypointTiles::FTile>>* Tiles() const { return Builder.IsValid() ? &Builder->GetTiles() : nullptr; }
	/** Changes when a tile arrives or goes. */
	uint32 TilesVersion() const { return TilesVersionValue; }
	/** A tile for this view is still on its way. */
	bool IsLoading(FName ViewName) const;
	/** The view is close enough for live tiles (LiveTilesMaxMeters). The painter draws tiles only in such a view. */
	static bool WantsTiles(const FPersonalUIMapView& View);
	/**
	 * The view draws the far view alone: it is wider than LiveTilesMaxMeters, or it alone is larger than the builder's limits at
	 * every scale the builder makes tiles for.
	 */
	bool IsFarAlone(FName ViewName) const;
	/** The pixels per map unit the builder was last asked for this view; lower than the view's when the views together pass the limits. */
	double AskedScale(FName ViewName) const;
	/** Times the builder was asked (FACEWaypointTiles::Update), for the tests and the measurements. */
	int64 BuilderCalls() const { return BuilderCallsValue; }
	/** Bytes of the tiles' textures with their mips. */
	int64 TileBytes() const;

	/**
	 * Indoors a view asks for the dungeon's outlines by a cell id of its landblock. One dungeon is kept for every view; another
	 * landblock replaces it. The loading goes on by itself, 2 ms a tick at most.
	 */
	void AskDungeon(uint32 CellId);
	const FPersonalUIMapDungeon& Dungeon() const { return DungeonValue; }

	/**
	 * The scales to ask the builder for, so that the views together stay inside Waypoint's limits: the view with the largest need is
	 * halved until they fit. Boxes are the views' visible map boxes.
	 */
	static void FitScales(TConstArrayView<FBox2D> Boxes, TArrayView<double> Scales);
	/**
	 * The box the builder is asked for: the view's box with a margin of TileMargin tiles, grown to the builder's tile grid at the
	 * scale's detail step. The builder makes the tiles a box touches, so the grown box asks for the very same tiles as the margin box
	 * does, and it stays the same while the view slides inside its tiles: a new ask goes out only when the view (with its margin)
	 * crosses into another tile, not on every frame of a moving view. Under the builder's lowest scale the box is given back as it is.
	 */
	static FBox2D SnapToTiles(const FBox2D& Box, double Scale);
	/** The margin around a view, in tile sides: a tile is asked for before it comes into view. */
	static constexpr double TileMargin = 0.25;
	/** Tiles and pixels the builder keeps for a visible map box at a scale. */
	static void TileNeed(const FBox2D& Box, double Scale, int32& OutTiles, int64& OutPixels);

	/** The source's work for one frame; false when there is none left. The core ticker calls it while there is work; tests call it themselves. */
	bool Tick();
	/** Lets go of everything the source holds. */
	void Shutdown();

private:
	struct FRequest
	{
		FName Name;
		FBox2D Box = FBox2D(ForceInit);
		double Scale = 0.0;
		/** Asked since the last tick. */
		bool bAsked = false;
		/** What the builder was last asked for this view: the box, the view's scale then, and the scale after the fit. */
		FBox2D SentBox = FBox2D(ForceInit);
		double RawScale = 0.0;
		double SentScale = 0.0;
		bool bSent = false;
		bool bLoading = false;
		/** Wider than LiveTilesMaxMeters: nothing is asked of the builder. */
		bool bWide = false;
		/** Larger than the builder's limits even at its lowest scale: nothing is asked of the builder. */
		bool bOverLimits = false;
	};

	void TickFar();
	void TickTiles(double Now);
	void LetTilesGo();
	void LetFarGo();
	void SetFar(UTexture2D* Texture, bool bOwn);
	void StartTicker();
	const FRequest* FindRequest(FName ViewName) const;

	FEnvironment Environment;

	FPersonalUIMapDungeon DungeonValue;

	TUniquePtr<FACEWaypointTiles> Builder;
	TArray<FRequest> Requests;
	FString BuilderDirectory;
	TArray<const void*> TileSignature;
	double LastAsk = 0.0;
	uint32 TilesVersionValue = 0;
	int64 BuilderCallsValue = 0;
	uint32 Turn = 0;

	TStrongObjectPtr<UTexture2D> Far;
	FSlateBrush FarBrushValue;
	TFuture<PersonalFarTerrainBake::FBakePtr> PendingFar;
	bool bFarOwn = false;
	bool bFarWanted = false;
	bool bFarFailed = false;
	uint32 FarVersionValue = 0;

	FTSTicker::FDelegateHandle Ticker;
};
