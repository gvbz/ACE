#pragma once

#include "CoreMinimal.h"

struct FPersonalFarTerrainBake;

/** Mesh arrays for the far terrain shell, relative to the low corner of the center landblock. */
struct FPersonalFarTerrainMesh
{
	/** One spacing level: quads of Step cells between the previous level's box and this box. */
	struct FLevel
	{
		/** Quad size in 24 m cells: 1, 2, 4, 8 or 16. */
		int32 Step = 1;
		/** Outer band blending toward the next level, beyond the protected native-detail radius. */
		int32 TransitionCells = 0;
		/** Corner range of the box, in cells from the world's low corner. */
		FIntPoint Min = FIntPoint::ZeroValue;
		FIntPoint Max = FIntPoint::ZeroValue;
	};

	/** Center landblock. */
	FIntPoint Center = FIntPoint::ZeroValue;
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	/** Quads drawn with the detail texture, and every vertex's coordinate in it. */
	TArray<int32> DetailTriangles;
	TArray<FVector2D> DetailUVs;
	/** World cell corner of each vertex. */
	TArray<FIntPoint> Corners;
	TArray<FLevel> Levels;
	/** The cells drawn with their true heights and diagonals: the finest level without its blend band. Corners, in cells from the world's low corner. */
	FIntRect NativeCells;
	/** The mesh itself leaves NativeCells out: the pieces draw them. */
	bool bShellOnly = false;

	bool IsEmpty() const { return Triangles.Num() == 0 && DetailTriangles.Num() == 0; }
};

namespace PersonalFarTerrainMesh
{
	constexpr int32 MaxRadius = 96;
	/**
	 * Landblock rings drawn at full detail (24 m quads, like loaded terrain). Each
	 * following level has quads twice as large and reaches twice as far.
	 */
	constexpr int32 FineRings = 8;
	/**
	 * Landblocks along a piece of the exact ground. Pieces stand on a fixed grid, so one is the same wherever the player is. Four:
	 * at 24 rings about 170 pieces of 1,089 vertices, each made in a fraction of a millisecond, and few corners stored twice.
	 */
	constexpr int32 PieceBlocks = 4;
	constexpr float LandblockSizeAc = 192.f;
	constexpr float CellSizeAc = 24.f;

	/**
	 * Build the shell around the Center landblock out to Radius landblocks.
	 * Holes are landblocks the client already draws. They must lie within HoleRadius of Center.
	 * Next to a hole the shell has the same heights and diagonals as loaded terrain.
	 * Quads inside DetailCells (cells, max exclusive) go to DetailTriangles; without it all go to Triangles.
	 * With bShellOnly everything inside NativeCells is left out, for the pieces.
	 */
	void Build(const FPersonalFarTerrainBake& Bake, FIntPoint Center, int32 Radius,
		const TSet<FIntPoint>& Holes, int32 HoleRadius, float WorldScale, FPersonalFarTerrainMesh& Out,
		const FIntRect* DetailCells = nullptr, int32 SceneryRadius = 0, bool bShellOnly = false);

	/** The levels Build draws, and what it gives as NativeCells. */
	void Layout(FIntPoint Center, int32 Radius, int32 HoleRadius, int32 SceneryRadius, TArray<FPersonalFarTerrainMesh::FLevel>& Levels, FIntRect& NativeCells);

	/** The piece a landblock is in. */
	inline FIntPoint PieceOf(FIntPoint Block)
	{
		return FIntPoint(FMath::FloorToInt32(Block.X / double(PieceBlocks)), FMath::FloorToInt32(Block.Y / double(PieceBlocks)));
	}
	/** The pieces with some of these cells (whole landblocks); max exclusive. */
	FIntRect PiecesOf(const FIntRect& Cells);
	/**
	 * A piece of the exact ground: its landblocks one after the other in Triangles (X first, then Y), PieceBlockIndices each, relative
	 * to its low corner (Center). Its heights and normals come from the world data alone, so neighbors and the shell have the same.
	 */
	constexpr int32 PieceBlockIndices = 8 * 8 * 6;
	void BuildPiece(const FPersonalFarTerrainBake& Bake, FIntPoint Piece, float WorldScale, FPersonalFarTerrainMesh& Out);

	/** The rings of landblocks around the center that Build draws at full detail, out to the far terrain's radius at most. */
	inline int32 NativeRing(int32 Radius, int32 HoleRadius, int32 SceneryRadius)
	{
		return FMath::Min(Radius, FMath::Max3(FineRings, HoleRadius + 1, FMath::Min(Radius, SceneryRadius)));
	}

	/** The rings of an exact ground with these NativeCells. */
	inline int32 NativeRingOf(const FIntRect& NativeCells) { return (FMath::Min(NativeCells.Width(), NativeCells.Height()) / 8 - 1) / 2; }

	/**
	 * How far from Place the ground is drawn at its true height, in every direction, in Unreal units: a cell short of the last whole
	 * ring of NativeCells, and never past its nearest edge, so it also holds while a shell for the next landblock is being built.
	 */
	float NativeReachCm(const FIntRect& NativeCells, const FVector& Place, float WorldScale);

	/** World position of the mesh origin for a center landblock. */
	FVector Origin(FIntPoint Center, float WorldScale);

	/**
	 * Conservative camera-to-edge distance of an already built shell rectangle, in Unreal units.
	 * Cells are absolute world cell corners. The one-cell guard covers movement between fog updates;
	 * camera height does not increase the safe coverage of the horizontal terrain rectangle.
	 */
	float CoverageDistanceCm(const FIntRect& Cells, const FVector& CameraLocation, float WorldScale);
}
