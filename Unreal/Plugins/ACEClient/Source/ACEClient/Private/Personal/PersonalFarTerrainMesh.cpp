#include "Personal/PersonalFarTerrainMesh.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalFarTerrainDetail.h"
#include "ACETypes.h"
#include "Dat/ACELandblockMeshBuilder.h"

namespace
{
	int32 GridMod(int32 Value, int32 Step) { return ((Value % Step) + Step) % Step; }
	int32 GridFloor(int32 Value, int32 Step) { return Value - GridMod(Value, Step); }
	int32 GridCeil(int32 Value, int32 Step) { return -GridFloor(-Value, Step); }

	constexpr int32 FarCells = FPersonalFarTerrainBake::CellsPerLandblock;

	/** Height(X, Y) gives the heights of the corner and of its neighbors, Step cells away. */
	template<typename HeightType>
	int32 AddVertex(FPersonalFarTerrainMesh& Out, FIntPoint OriginCell, float WorldScale, int32 X, int32 Y, int32 Step, const HeightType& Height)
	{
		const float VertexHeight = Height(X, Y);
		const float Run = 2.f * Step * PersonalFarTerrainMesh::CellSizeAc;
		const float SlopeX = (Height(X + Step, Y) - Height(X - Step, Y)) / Run;
		const float SlopeY = (Height(X, Y + Step) - Height(X, Y - Step)) / Run;
		const int32 Index = Out.Vertices.Add(FACEPosition::AceVectorToUnreal(FVector(
			(X - OriginCell.X) * PersonalFarTerrainMesh::CellSizeAc,
			(Y - OriginCell.Y) * PersonalFarTerrainMesh::CellSizeAc, VertexHeight), WorldScale));
		// AC normal (-SlopeX, -SlopeY, 1); AceVectorToUnreal flips X.
		Out.Normals.Add(FVector(SlopeX, -SlopeY, 1.f).GetSafeNormal());
		Out.UVs.Add(FVector2D((X + 0.5f) / FPersonalFarTerrainBake::ColorTextureSize, (Y + 0.5f) / FPersonalFarTerrainBake::ColorTextureSize));
		Out.DetailUVs.Add(PersonalFarTerrainDetail::CornerUV(X, Y));
		Out.Corners.Add(FIntPoint(X, Y));
		return Index;
	}

	void AddQuad(TArray<int32>& Triangles, bool bSplit, int32 LL, int32 LR, int32 TL, int32 TR)
	{
		if (bSplit)
		{
			Triangles.Append({TL, LL, LR, TL, LR, TR});
		}
		else
		{
			Triangles.Append({TR, LL, LR, TR, TL, LL});
		}
	}

	/** The diagonal the loaded terrain uses in this cell. */
	bool NativeSplit(FIntPoint Block, int32 X, int32 Y)
	{
		return Block.X < 0 || Block.Y < 0 || Block.X >= FPersonalFarTerrainBake::LandblockDim || Block.Y >= FPersonalFarTerrainBake::LandblockDim
			|| FACELandblockMeshBuilder::GetSplitDir((uint32(Block.X) << 24) | (uint32(Block.Y) << 16), X - Block.X * FarCells, Y - Block.Y * FarCells);
	}

	/** Builds the levels from the inside out. Vertices on a border between two levels are shared. */
	struct FFarTerrainShellBuilder
	{
		struct FGrid
		{
			FPersonalFarTerrainMesh::FLevel Level;
			int32 CountY = 0;
			TArray<int32> VertexIndex;
		};

		const FPersonalFarTerrainBake& Bake;
		FPersonalFarTerrainMesh& Out;
		FIntPoint CenterCell;
		float WorldScale;
		TArray<FGrid> Grids;

		float Height(int32 K, int32 X, int32 Y) const
		{
			const auto& Level = Grids[K].Level;
			const float Native = Bake.HeightAt(K, X, Y);
			if (Level.TransitionCells == 0) return Native;
			const int32 Edge = FMath::Min(FMath::Min(X - Level.Min.X, Level.Max.X - X),
				FMath::Min(Y - Level.Min.Y, Level.Max.Y - Y));
			if (Edge >= Level.TransitionCells) return Native;
			const float Alpha = FMath::SmoothStep(0.f, float(Level.TransitionCells), float(Level.TransitionCells - Edge));
			// Sample the actual coarse triangle, including its intermediate fine
			// corners. At the border this is the same straight edge used outside.
			const int32 Step = Level.Step * 2;
			const int32 BX = GridFloor(X, Step), BY = GridFloor(Y, Step);
			const float U = float(X - BX) / Step, V = float(Y - BY) / Step;
			const float LL = Bake.HeightAt(K + 1, BX, BY);
			const float LR = Bake.HeightAt(K + 1, BX + Step, BY);
			const float TL = Bake.HeightAt(K + 1, BX, BY + Step);
			const float TR = Bake.HeightAt(K + 1, BX + Step, BY + Step);
			const float Coarse = U + V <= 1.f ? LL * (1.f - U - V) + LR * U + TL * V
				: TR * (U + V - 1.f) + TL * (1.f - U) + LR * (1.f - V);
			return FMath::Lerp(Native, Coarse, Alpha);
		}

		int32 Vertex(int32 K, int32 X, int32 Y)
		{
			if (K > 0)
			{
				const FPersonalFarTerrainMesh::FLevel& Inner = Grids[K - 1].Level;
				if (X >= Inner.Min.X && X <= Inner.Max.X && Y >= Inner.Min.Y && Y <= Inner.Max.Y)
				{
					return Vertex(K - 1, X, Y);
				}
			}
			FGrid& Grid = Grids[K];
			const FPersonalFarTerrainMesh::FLevel& Level = Grid.Level;
			const int32 Step = Level.Step;
			int32& Slot = Grid.VertexIndex[((X - Level.Min.X) / Step) * Grid.CountY + (Y - Level.Min.Y) / Step];
			if (Slot >= 0)
			{
				return Slot;
			}
			// The edge of the exact ground has the normals of the pieces next to it, which know nothing of the blend band.
			const FIntRect& Exact = Out.NativeCells;
			const bool bExact = K == 0 && X >= Exact.Min.X && X <= Exact.Max.X && Y >= Exact.Min.Y && Y <= Exact.Max.Y;
			Slot = AddVertex(Out, CenterCell, WorldScale, X, Y, Step, [&](int32 AtX, int32 AtY) { return bExact ? Bake.HeightAt(AtX, AtY) : Height(K, AtX, AtY); });
			return Slot;
		}
	};
}

namespace PersonalFarTerrainMesh
{
FVector Origin(FIntPoint Center, float WorldScale)
{
	return FACEPosition::AceVectorToUnreal(FVector(Center.X * double(LandblockSizeAc), Center.Y * double(LandblockSizeAc), 0.), WorldScale);
}

namespace
{
	/** From a place to the nearest edge of a rectangle of cells, in Unreal units; below 0 outside it. */
	double EdgeDistance(const FIntRect& Cells, const FVector& Place, double CellSize)
	{
		// AceVectorToUnreal reverses X.
		return FMath::Min(FMath::Min(Place.X + Cells.Max.X * CellSize, -Cells.Min.X * CellSize - Place.X),
			FMath::Min(Place.Y - Cells.Min.Y * CellSize, Cells.Max.Y * CellSize - Place.Y));
	}
}

float NativeReachCm(const FIntRect& NativeCells, const FVector& Place, float WorldScale)
{
	if (NativeCells.Width() <= 0 || NativeCells.Height() <= 0 || Place.ContainsNaN() || !(WorldScale > 0.f)) return 0.f;
	const double CellSize = double(CellSizeAc) * WorldScale;
	const int32 Rings = NativeRingOf(NativeCells);
	return float(FMath::Max(0., FMath::Min(EdgeDistance(NativeCells, Place, CellSize), (Rings * FarCells - 1) * CellSize)));
}

float CoverageDistanceCm(const FIntRect& Cells, const FVector& CameraLocation, float WorldScale)
{
	if (Cells.Min.X >= Cells.Max.X || Cells.Min.Y >= Cells.Max.Y || CameraLocation.ContainsNaN()
		|| !FMath::IsFinite(WorldScale) || WorldScale <= 0.f)
	{
		return 0.f;
	}
	const double CellSize = double(CellSizeAc) * WorldScale;
	// AceVectorToUnreal reverses X. Measure the actual camera, not the player's landblock center.
	const double MinX = -double(Cells.Max.X) * CellSize;
	const double MaxX = -double(Cells.Min.X) * CellSize;
	const double MinY = double(Cells.Min.Y) * CellSize;
	const double MaxY = double(Cells.Max.Y) * CellSize;
	const double Edge = FMath::Min(FMath::Min(CameraLocation.X - MinX, MaxX - CameraLocation.X),
		FMath::Min(CameraLocation.Y - MinY, MaxY - CameraLocation.Y));
	return float(FMath::Max(0., Edge - CellSize));
}

void Layout(FIntPoint Center, int32 Radius, int32 HoleRadius, int32 SceneryRadius, TArray<FPersonalFarTerrainMesh::FLevel>& Levels, FIntRect& NativeCells)
{
	Levels.Reset();
	NativeCells = FIntRect();
	Radius = FMath::Min(Radius, MaxRadius);
	if (Radius <= 0)
	{
		return;
	}
	// The full-detail level always reaches past the holes, so only it borders loaded terrain.
	const int32 FineLimit = NativeRing(Radius, HoleRadius, SceneryRadius);
	// Each coarser level reaches as far as it does with the exact ground at its smallest: more exact ground takes their place.
	const int32 LeastLimit = NativeRing(Radius, HoleRadius, 0);
	int32 Inner = 0;
	for (int32 K = 0; K < FPersonalFarTerrainBake::LevelCount; ++K)
	{
		const int32 Step = 1 << K;
		// Keep loaded terrain and scenery on native heights. Put the morph band
		// outside that protected ring, so recentering spreads height changes
		// across several landblocks instead of swapping a filtered ridge at once.
		const int32 TransitionCells = K < 2 ? 32 : 64;
		const int32 Limit = (K == 0 ? FineLimit : FMath::Max(LeastLimit << K, Inner)) + TransitionCells / FarCells;
		Inner = Limit;
		const bool bLast = Radius <= Limit || K == FPersonalFarTerrainBake::LevelCount - 1;
		const int32 Half = bLast ? Radius : Limit;
		// A level that has a coarser one outside it ends on that coarser grid.
		const int32 Snap = bLast ? Step : Step * 2;
		FPersonalFarTerrainMesh::FLevel& Level = Levels.AddDefaulted_GetRef();
		Level.Step = Step;
		Level.TransitionCells = bLast ? 0 : TransitionCells;
		Level.Min = FIntPoint(GridFloor((Center.X - Half) * FarCells, Snap), GridFloor((Center.Y - Half) * FarCells, Snap));
		Level.Max = FIntPoint(GridCeil((Center.X + 1 + Half) * FarCells, Snap), GridCeil((Center.Y + 1 + Half) * FarCells, Snap));
		if (bLast)
		{
			break;
		}
	}
	const FIntPoint Band(Levels[0].TransitionCells, Levels[0].TransitionCells);
	NativeCells = FIntRect(Levels[0].Min + Band, Levels[0].Max - Band);
}

FIntRect PiecesOf(const FIntRect& Cells)
{
	if (Cells.Width() <= 0 || Cells.Height() <= 0) return FIntRect();
	const int32 Side = PieceBlocks * FarCells;
	return FIntRect(GridFloor(Cells.Min.X, Side) / Side, GridFloor(Cells.Min.Y, Side) / Side, GridCeil(Cells.Max.X, Side) / Side, GridCeil(Cells.Max.Y, Side) / Side);
}

void BuildPiece(const FPersonalFarTerrainBake& Bake, FIntPoint Piece, float WorldScale, FPersonalFarTerrainMesh& Out)
{
	Out = FPersonalFarTerrainMesh();
	Out.Center = Piece * PieceBlocks;
	if (!Bake.IsValid())
	{
		return;
	}
	constexpr int32 Side = PieceBlocks * FarCells, Across = Side + 1;
	const FIntPoint Low = Out.Center * FarCells;
	Out.NativeCells = FIntRect(Low, Low + FIntPoint(Side, Side));
	Out.Vertices.Reserve(Across * Across);
	Out.Normals.Reserve(Across * Across);
	Out.UVs.Reserve(Across * Across);
	Out.DetailUVs.Reserve(Across * Across);
	Out.Corners.Reserve(Across * Across);
	Out.Triangles.Reserve(PieceBlocks * PieceBlocks * PieceBlockIndices);
	for (int32 X = 0; X < Across; ++X)
	{
		for (int32 Y = 0; Y < Across; ++Y)
		{
			AddVertex(Out, Low, WorldScale, Low.X + X, Low.Y + Y, 1, [&Bake](int32 AtX, int32 AtY) { return Bake.HeightAt(AtX, AtY); });
		}
	}
	for (int32 B = 0; B < PieceBlocks * PieceBlocks; ++B)
	{
		const FIntPoint In(B / PieceBlocks, B % PieceBlocks);
		const FIntPoint Block = Out.Center + In;
		for (int32 X = In.X * FarCells; X < (In.X + 1) * FarCells; ++X)
		{
			for (int32 Y = In.Y * FarCells; Y < (In.Y + 1) * FarCells; ++Y)
			{
				const int32 LL = X * Across + Y;
				AddQuad(Out.Triangles, NativeSplit(Block, Low.X + X, Low.Y + Y), LL, LL + Across, LL + 1, LL + Across + 1);
			}
		}
	}
}

void Build(const FPersonalFarTerrainBake& Bake, FIntPoint Center, int32 Radius,
	const TSet<FIntPoint>& Holes, int32 HoleRadius, float WorldScale, FPersonalFarTerrainMesh& Out,
	const FIntRect* DetailCells, int32 SceneryRadius, bool bShellOnly)
{
	Out = FPersonalFarTerrainMesh();
	Out.Center = Center;
	Out.bShellOnly = bShellOnly;
	if (Radius <= 0 || !Bake.IsValid())
	{
		return;
	}
	Layout(Center, Radius, HoleRadius, SceneryRadius, Out.Levels, Out.NativeCells);

	FFarTerrainShellBuilder Builder{Bake, Out, Center * FarCells, WorldScale};
	int32 VertexCount = 0;
	for (const FPersonalFarTerrainMesh::FLevel& Level : Out.Levels)
	{
		FFarTerrainShellBuilder::FGrid& Grid = Builder.Grids.AddDefaulted_GetRef();
		Grid.Level = Level;
		Grid.CountY = (Level.Max.Y - Level.Min.Y) / Level.Step + 1;
		const int32 Count = ((Level.Max.X - Level.Min.X) / Level.Step + 1) * Grid.CountY;
		Grid.VertexIndex.Init(INDEX_NONE, Count);
		VertexCount += Count;
	}
	if (bShellOnly) VertexCount -= Out.NativeCells.Area();
	Out.Vertices.Reserve(VertexCount);
	Out.Normals.Reserve(VertexCount);
	Out.UVs.Reserve(VertexCount);
	Out.DetailUVs.Reserve(VertexCount);
	Out.Corners.Reserve(VertexCount);
	Out.Triangles.Reserve(VertexCount * 6);

	for (int32 K = 0; K < Builder.Grids.Num(); ++K)
	{
		const FPersonalFarTerrainMesh::FLevel Level = Builder.Grids[K].Level;
		// What is drawn inside this level: the level before it, or the pieces.
		const bool bInner = K > 0 || bShellOnly;
		const FIntRect Inner = K > 0 ? FIntRect(Builder.Grids[K - 1].Level.Min, Builder.Grids[K - 1].Level.Max) : Out.NativeCells;
		const int32 Step = Level.Step;
		for (int32 X = Level.Min.X; X < Level.Max.X; X += Step)
		{
			for (int32 Y = Level.Min.Y; Y < Level.Max.Y; Y += Step)
			{
				if (bInner && Inner.Contains(FIntPoint(X, Y)))
				{
					Y = Inner.Max.Y - Step;
					continue;
				}
				bool bSplit = true;
				if (K == 0)
				{
					const FIntPoint Block(GridFloor(X, FarCells) / FarCells, GridFloor(Y, FarCells) / FarCells);
					if (Holes.Contains(Block))
					{
						continue;
					}
					// Full-detail quads use the diagonal the loaded terrain uses.
					bSplit = NativeSplit(Block, X, Y);
				}
				const int32 LL = Builder.Vertex(K, X, Y);
				const int32 LR = Builder.Vertex(K, X + Step, Y);
				const int32 TL = Builder.Vertex(K, X, Y + Step);
				const int32 TR = Builder.Vertex(K, X + Step, Y + Step);
				const bool bDetail = DetailCells && X >= DetailCells->Min.X && X + Step <= DetailCells->Max.X
					&& Y >= DetailCells->Min.Y && Y + Step <= DetailCells->Max.Y;
				AddQuad(bDetail ? Out.DetailTriangles : Out.Triangles, bSplit, LL, LR, TL, TR);
			}
		}
	}
}
}
