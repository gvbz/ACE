#pragma once

#include "CoreMinimal.h"
#include "Layout/Clipping.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderTransform.h"
#include "Personal/UI/PersonalUIMapSource.h"

class FSlateWindowElementList;
class FPersonalUITerrainLayer;
struct FGeometry;

/** What a view draws on a frame. */
struct FPersonalUIMapPaintArgs
{
	FPersonalUIMapView View;
	EPersonalUIMapShape Shape = EPersonalUIMapShape::Rectangle;
	/** The view's top left in physical pixels from the widget's top left. The view is View.Size pixels large. */
	FVector2D Origin = FVector2D::ZeroVector;
	/** Indoors: the source's dungeon outlines on a black ground, and no far view or tiles. */
	bool bDungeon = false;
	/** Indoors: floors within FPersonalUIMapDungeon::FloorBand meters of this height (the character's) are bright, the others dim. */
	double FloorHeight = 0.0;
	/** Indoors: the floor polygons are shaded (Fill Walkable Areas). */
	bool bFillFloors = false;
	/** Plan 47: the view's terrain layer (impassable terrain, contour lines), drawn over the map outdoors; null for none. */
	const FPersonalUITerrainLayer* Terrain = nullptr;
};

/**
 * New interface, the map source (map build 1, 2026-12-04): the paint function for a view, and what it keeps between frames. The Map
 * page and the Compass each hold one painter and call Paint from their OnPaint.
 *
 * Drawn bottom up: the plain ground, the far view, the sea-colored covers over the far picture's faulty edges, and (in a view close
 * enough for them, FPersonalUIMapSource::WantsTiles) the live tiles from coarse to fine, each detail step on its own layer. Everything
 * is custom vertices cut to the view's shape, so the disc needs no material: the rectangle is the view's four corners, the disc a
 * polygon of DiscSides corners. At a turn of 0, 90, 180 or 270 degrees the pictures' edges sit on whole pixels; neighbors share their
 * corner points at every angle, so there are no seams.
 *
 * Indoors the ground is black and the dungeon's outlines are drawn as Waypoint draws them: the floor triangles shaded when asked for,
 * then the outline pieces, the floors near the given height bright and above the dim ones. The lines are thin quads with soft edges
 * (Slate's own lines cannot be cut to a disc), one draw for all of them.
 *
 * The geometry is made again only when something it was made from changed: the view, the shape, the place on screen, the far view's
 * texture, the set of tiles; indoors the dungeon's data and which floors are bright. On every other frame Paint hands the kept
 * vertices to Slate and asks the source nothing.
 *
 * A rectangle that only slides (the Map page following the character) keeps its geometry too, when SetKeepWhileSliding is on: it
 * is made for the view grown by SlideMargin on every side, moved by the slide when it is handed to Slate, and cut to the view by
 * a clip rectangle. It is made again when the view has slid past the margin, and once more when it comes to rest, so the resting
 * map is the very picture a still view gets.
 *
 * A disc with SetKeepWhileSliding on (the Compass, map build 3) is kept the same way, and while it turns too: its geometry is made
 * as a square around the disc, grown by the margin, and is not cut to the round shape at all. The round shape is a mask: DiscMaskQuads
 * squares around the disc, each turned by a further 90 / DiscMaskQuads degrees, pushed as clip zones; Slate cuts to all of them with
 * its stencil, which leaves a regular polygon of 4 * DiscMaskQuads sides around the circle (at most MaskReach of the radius outside
 * it; the Compass's ring covers that edge). The mask does not move with the map, so a view that slides or turns makes no new
 * geometry: the kept vertices are moved and turned about the view's middle when they are handed to Slate. It is made again past
 * the margin, when a tile arrives, and once at rest. Without SetKeepWhileSliding a disc is cut to a polygon of DiscSides corners,
 * again on every frame it moves, as before.
 */
class FPersonalUIMapPainter
{
public:
	/** Corners of the disc's outline. At 400 px radius the polygon is 0.12 px inside the circle at most. */
	static constexpr int32 DiscSides = 128;
	/** The plain dark ground under the map, drawn where the far view is not (yet). */
	static FLinearColor GroundColor();
	/** The sea's color in the far view; the far picture's faulty edges are covered with it. */
	static FColor SeaColor();

	/** The squares of a kept disc's mask: the mask is a regular polygon of four times as many sides around the circle. */
	static constexpr int32 DiscMaskQuads = 4;
	/** How far the mask's corners lie outside the circle, as a share of its radius: 1 / cos(180 / (4 * DiscMaskQuads)) - 1. */
	static double MaskReach();
	/** A sliding rectangle, and a sliding or turning disc, keeps its geometry (see above). Off by default. */
	void SetKeepWhileSliding(bool bKeep) { bKeepWhileSliding = bKeep; }
	/** The margin around a kept rectangle: this share of the view's smaller side, and at least MinSlideMarginPx. */
	static constexpr double SlideMarginShare = 0.25;
	static constexpr int32 MinSlideMarginPx = 32;
	static int32 SlideMarginPx(const FPersonalUIMapView& View);
	/** How far the kept geometry is moved now, in view pixels. */
	FVector2D Slide() const { return SlideValue; }
	/** A kept disc: how far the kept geometry is turned now about the view's middle, in degrees (the view's angle less the kept one's). */
	double TurnDeg() const { return TurnValue; }
	/** The geometry is kept grown and cut by clip zones (a kept rectangle or disc). */
	bool IsKeptWide() const { return bWide; }
	/** A kept vertex's place on the screen now: moved by the slide and, for a disc, turned about the view's middle. */
	FVector2f OnScreenNow(FVector2f Kept) const;
	/** The clip zones a kept view is cut by: one for a rectangle, DiscMaskQuads for a disc. */
	TConstArrayView<FSlateClippingZone> Clips() const { return ViewClips; }

	/** Draws the view. Returns the first layer above it. */
	int32 Paint(FPersonalUIMapSource& Source, const FPersonalUIMapPaintArgs& Args, const FGeometry& Geometry, FSlateWindowElementList& Out, int32 LayerId);

	/**
	 * The two halves of Paint. Build makes the geometry when it is not current (true when it did); ToScreen takes a local point of the
	 * widget to the screen and Scale is the widget's layout scale. Emit hands the kept geometry to Slate.
	 */
	bool Build(FPersonalUIMapSource& Source, const FPersonalUIMapPaintArgs& Args, const FSlateRenderTransform& ToScreen, float Scale);
	int32 Emit(FSlateWindowElementList& Out, int32 LayerId) const;

	enum class EBatch : uint8
	{
		Ground,
		Far,
		Sea,
		Tile,
		Fill,
		Lines,
		/** Plan 47: the terrain layer's picture, over the tiles. */
		Terrain,
	};
	/** Waypoint's dungeon colors and line widths (ACEWaypointPanel.cpp:562, 847): [0] the other floors, [1] the floors near the height. */
	static FColor FillColor(bool bNear);
	static FColor LineColor(bool bNear);
	static float LineWidth(bool bNear) { return bNear ? 1.5f : 1.f; }
	/** One draw: a texture (or none) and its triangles, in screen pixels. */
	struct FBatch
	{
		EBatch Kind = EBatch::Ground;
		/** Layers above the first. */
		int32 Layer = 0;
		FSlateBrush Brush;
		TWeakObjectPtr<UTexture2D> Texture;
		TWeakPtr<FACEWaypointTiles::FTile> Tile;
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
	};
	const TArray<FBatch>& Batches() const { return BatchList; }
	/** Times the geometry was made. */
	int32 Builds() const { return BuildCount; }

private:
	struct FKey
	{
		FPersonalUIMapPaintArgs Args;
		FSlateRenderTransform ToScreen;
		float Scale = 0.f;
		uint32 FarVersion = 0;
		uint32 TilesVersion = 0;
		uint32 DungeonVersion = 0;
		/** Plan 47: the terrain layer's version (0 with none). */
		uint32 TerrainVersion = 0;
		/** Which floors are bright. */
		uint32 NearHash = 0;
		bool bValid = false;
	};

	void BuildOutdoors(FPersonalUIMapSource& Source, const FPersonalUIMapPaintArgs& Args, const FSlateRenderTransform& ToScreen, float Scale);
	void BuildDungeon(const FPersonalUIMapDungeon& Dungeon, const FPersonalUIMapPaintArgs& Args, const FSlateRenderTransform& ToScreen, float Scale);

	FKey Key;
	bool bKeepWhileSliding = false;
	/** The geometry was made for the grown view and is cut by ViewClip. */
	bool bWide = false;
	FVector2D SlideValue = FVector2D::ZeroVector;
	FVector2D LastSlide = FVector2D::ZeroVector;
	FVector2f SlideOnScreen = FVector2f::ZeroVector;
	/** A kept disc: the turn since the build, the same as a matrix on the screen, and the view's middle on the screen. */
	double TurnValue = 0.0;
	double LastTurn = 0.0;
	FVector2f TurnX = FVector2f(1.f, 0.f);
	FVector2f TurnY = FVector2f(0.f, 1.f);
	FVector2f MiddleOnScreen = FVector2f::ZeroVector;
	bool bTurned = false;
	TArray<FSlateClippingZone, TInlineAllocator<DiscMaskQuads>> ViewClips;
	mutable TArray<FSlateVertex> Moved;
	TArray<FBatch> BatchList;
	int32 LayerCount = 1;
	int32 BuildCount = 0;
};
