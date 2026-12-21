#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACETypes.h"
#include "Async/ParallelFor.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Personal/PersonalFarBuildings.h"
#include "Personal/PersonalFarScenery.h"
#include "Personal/PersonalFarTerrain.h"
#include "Personal/PersonalWorldIndex.h"
#include "Tests/ACETestDatDirectory.h"
#include "Tests/Personal/PersonalFarGroundTestAccess.h"

namespace PersonalFarGroundBuildingsTests
{
	constexpr int32 Cells = FPersonalFarTerrainBake::CellsPerLandblock;
	using FAccess = FPersonalFarGroundTestAccess;

	/** The height at (U, V) of a cell's two triangles, from its corners' heights. */
	double OnCell(double U, double V, bool bSplit, double LL, double LR, double TL, double TR)
	{
		if (bSplit) return U + V <= 1. ? LL + U * (LR - LL) + V * (TL - LL) : TR + (1. - U) * (TL - TR) + (1. - V) * (LR - TR);
		return U >= V ? LL + U * (LR - LL) + V * (TR - LR) : LL + V * (TL - LL) + U * (TR - TL);
	}
	bool SplitOf(FIntPoint Cell)
	{
		return FACELandblockMeshBuilder::GetSplitDir((uint32(Cell.X / Cells) << 24) | (uint32(Cell.Y / Cells) << 16), Cell.X % Cells, Cell.Y % Cells);
	}
	/** A point of a building that must stand right, in the world's meters, and the height of the client's ground there. */
	struct FPoint
	{
		FVector2D At;
		int32 Building;
		double True;
		FIntPoint Cell() const { return FIntPoint(FMath::FloorToInt32(At.X / 24.), FMath::FloorToInt32(At.Y / 24.)); }
		double On(bool bSplit, double LL, double LR, double TL, double TR) const { return OnCell(At.X / 24. - Cell().X, At.Y / 24. - Cell().Y, bSplit, LL, LR, TL, TR); }
	};
	struct FFound
	{
		double Worst = 0., Past = 0.;
		int64 Checked = 0;
		int32 InTheAir = 0, States = 0, Unseen = 0, WrongReach = 0;
		FString First;
	};
}

/**
 * No building in the air: every building of the world, its place and the four corners of its bounds, at each objects radius and detail
 * reach, on the ground as the subsystem draws it at every frame while pieces arrive, after a jump and after a crossing, with the
 * player anywhere in the landblock and up to 150 m past it. And no far room is drawn further than its building.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarGroundBuildingsTest, "ACE.Personal.FarScenery.BuildingsStand",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalFarGroundBuildingsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarGroundBuildingsTests;
	using namespace PersonalFarTerrainMesh;
	const FString Directory = ACETestDatDirectory();
	PersonalWorldIndex::FIndex Records;
	{
		FACEDatDatabase Cell, Portal;
		if (!Cell.Open(Directory / TEXT("client_cell_1.dat")) || !Portal.Open(Directory / TEXT("client_portal.dat")) || !PersonalWorldIndex::Build(Cell, Portal, Records))
		{
			AddInfo(TEXT("DAT files not found; skipped"));
			return true;
		}
	}
	const PersonalFarTerrainBake::FBakePtr Bake = PersonalFarTerrainBake::LoadOrBuildAsync(Directory).Get();
	const FPersonalFarBuildings::FPtr Index = FPersonalFarBuildings::Make(MoveTemp(Records.Buildings), MoveTemp(Records.Models));
	if (!TestTrue(TEXT("The world data loads"), Bake.IsValid() && Index.IsValid())) return false;

	TMap<FIntPoint, TArray<FPoint>> Points;
	TSet<FIntPoint> InPieces;
	for (int32 I = 0; I < Index->Buildings.Num(); ++I)
	{
		const auto& Building = Index->Buildings[I];
		const auto& Model = Index->Models[Building.Model];
		const FTransform Place = PersonalFarBuildings::Place(Building, 1.f);
		const FVector Corner((Building.Landblock >> 8) * 192., (Building.Landblock & 255) * 192., 0.);
		for (int32 C = 0; C < 5; ++C)
		{
			const FVector Local = C == 4 ? FVector::ZeroVector : FACEPosition::AceVectorToUnreal(FVector(C & 1 ? Model.High.X : Model.Low.X, C & 2 ? Model.High.Y : Model.Low.Y, 0.), 1.f);
			const FVector At = Place.TransformPosition(Local);
			FPoint Point{FVector2D(Corner.X - At.X, Corner.Y + At.Y), I, 0.};
			if (Point.At.X < 0. || Point.At.Y < 0. || Point.At.X >= 255. * 192. || Point.At.Y >= 255. * 192.) continue;
			const FIntPoint Cell = Point.Cell(), Block(Cell.X / Cells, Cell.Y / Cells);
			Point.True = Point.On(SplitOf(Cell), Bake->HeightAt(Cell.X, Cell.Y), Bake->HeightAt(Cell.X + 1, Cell.Y), Bake->HeightAt(Cell.X, Cell.Y + 1), Bake->HeightAt(Cell.X + 1, Cell.Y + 1));
			Points.FindOrAdd(Block).Add(Point);
			InPieces.Add(PieceOf(Block));
		}
	}
	// How far off the points of a piece are, on its own triangles. A piece is the same wherever the player is, so once is enough.
	const TArray<FIntPoint> WithPoints = InPieces.Array();
	TArray<double> Off;
	Off.SetNumZeroed(WithPoints.Num());
	ParallelFor(WithPoints.Num(), [&](int32 P)
	{
		FPersonalFarTerrainMesh Mesh;
		BuildPiece(*Bake, WithPoints[P], FAccess::WorldScale, Mesh);
		for (int32 B = 0; B < PieceBlocks * PieceBlocks; ++B)
		{
			const FIntPoint Block = WithPoints[P] * PieceBlocks + FIntPoint(B / PieceBlocks, B % PieceBlocks);
			const TArray<FPoint>* Mine = Points.Find(Block);
			if (!Mine) continue;
			for (const FPoint& Point : *Mine)
			{
				const FIntPoint Cell = Point.Cell(), In = Cell - Block * Cells;
				const int32 First = B * PieceBlockIndices + (In.X * Cells + In.Y) * 6;
				double Heights[2][2] = {};
				int32 Known = 0;
				for (int32 K = 0; K < 6; ++K)
				{
					const int32 V = Mesh.Triangles[First + K];
					const FIntPoint At = Mesh.Corners[V] - Cell;
					if (At.X < 0 || At.X > 1 || At.Y < 0 || At.Y > 1) continue;
					Known |= 1 << (At.X * 2 + At.Y);
					Heights[At.X][At.Y] = FVector3f(Mesh.Vertices[V]).Z / FAccess::WorldScale;
				}
				// The first corner of a cell's triangles tells its diagonal.
				const bool bSplit = Mesh.Corners[Mesh.Triangles[First]] - Cell == FIntPoint(0, 1);
				const double Height = Point.On(bSplit, Heights[0][0], Heights[1][0], Heights[0][1], Heights[1][1]);
				Off[P] = FMath::Max(Off[P], Known == 15 ? FMath::Abs(Height - Point.True) : 1.e6);
			}
		}
	});
	TMap<FIntPoint, double> OffInPiece;
	for (int32 P = 0; P < WithPoints.Num(); ++P) OffInPiece.Add(WithPoints[P], Off[P]);

	// The settings come down to a few different grounds; each is run once.
	constexpr int32 TerrainRadius = 43;
	auto RingOf = [](int32 Objects, int32 Detail)
	{
		return NativeRing(TerrainRadius, FAccess::HoleRadius, PersonalFarTerrain::DetailRing(TerrainRadius, PersonalFarScenery::NativeTerrainRing(Objects, TerrainRadius), Detail));
	};
	const int32 ObjectRadii[] = {3, 6, 12, 24}, Details[] = {0, 8, 12, 16, 24};
	TMap<int32, FFound> ByRing;
	for (const int32 Objects : ObjectRadii)
		for (const int32 Detail : Details) ByRing.FindOrAdd(RingOf(Objects, Detail));

	FAccess F(Bake);
	if (!TestNotNull(TEXT("The far terrain's components and materials"), F.Ground)) return false;
	auto ReachFrom = [&F](const FVector2D& Player) { return F.Ground->NativeReachCm(FACEPosition::AceVectorToUnreal(FVector(Player, 0.), FAccess::WorldScale)) / FAccess::WorldScale; };
	for (auto& Pair : ByRing)
	{
		const int32 Ring = Pair.Key;
		FFound& Found = Pair.Value;
		TArray<bool> Seen;
		Seen.Init(false, Index->Buildings.Num());
		/** Every building that is not faded out for the player at these places, on what is drawn now. */
		auto Check = [&](FIntPoint Block, TConstArrayView<FVector2D> Spots)
		{
			++Found.States;
			for (const FVector2D& Spot : Spots)
			{
				const FVector2D Player = FVector2D(Block.X * 192., Block.Y * 192.) + Spot;
				const double Reach = ReachFrom(Player);
				if (Reach <= 0.) continue;
				for (int32 X = FMath::FloorToInt32((Player.X - Reach) / 192.); X <= FMath::FloorToInt32((Player.X + Reach) / 192.); ++X)
				{
					for (int32 Y = FMath::FloorToInt32((Player.Y - Reach) / 192.); Y <= FMath::FloorToInt32((Player.Y + Reach) / 192.); ++Y)
					{
						const TArray<FPoint>* Mine = Points.Find(FIntPoint(X, Y));
						if (!Mine) continue;
						const bool bDrawn = F.Drawn(FIntPoint(X, Y)).IsSet();
						const double Here = OffInPiece.FindRef(PieceOf(FIntPoint(X, Y)));
						for (const FPoint& Point : *Mine)
						{
							// A corner exactly on the border the reach ends at is on both landblocks, and faded out: 1 cm for the rounding.
							if (FVector2D::Distance(Player, Point.At) >= Reach - .01) continue;
							++Found.Checked;
							if (!bDrawn && Found.InTheAir++ == 0)
							{
								const FIntPoint Center = F.Center();
								Found.First = FString::Printf(TEXT("player %.0f,%.0f in %d,%d, reach %.0f m, building in %d,%d; ground around %d,%d (cells %s), its piece %s, making %d"), Player.X, Player.Y, Block.X, Block.Y, Reach, X, Y,
									Center.X, Center.Y, *F.Native().ToString(), F.Pieces().Contains(PieceOf(FIntPoint(X, Y))) ? TEXT("there") : TEXT("missing"), F.IsMaking() ? 1 : 0);
							}
							if (bDrawn) Found.Worst = FMath::Max(Found.Worst, Here);
							Seen[Point.Building] = true;
						}
					}
				}
			}
		};
		const FVector2D Inside[] = {{96., 96.}, {.1, .1}, {191.9, .1}, {.1, 191.9}, {191.9, 191.9}};
		const FVector2D Past[] = {{.1, 96.}, {150., .1}, {150., 191.9}};
		int32 Place = 0;
		// Near enough to each other that the circles buildings are seen in cover the map.
		const int32 Apart = FMath::Min(16, FMath::FloorToInt32((Ring - 1) * UE_SQRT_2));
		for (int32 X = Apart / 2; X < 255; X += Apart)
		{
			for (int32 Y = Apart / 2; Y < 255; Y += Apart, ++Place)
			{
				// A jump: the player is there, the ground is not yet.
				const FIntPoint Block(X, Y), Next = Block + FIntPoint(1, 0);
				F.Follow(Block, Ring, {}, TerrainRadius);
				Check(Block, Inside);
				while (F.IsMaking())
				{
					F.Step();
					Check(Block, Inside);
					FPlatformProcess::Sleep(.001f);
				}
				for (const FVector2D& Spot : Inside)
				{
					Found.WrongReach += FMath::IsNearlyEqual(ReachFrom(FVector2D(X * 192., Y * 192.) + Spot), (Ring - .125) * 192., .1) ? 0 : 1;
				}
				// Across the border: first the old ground, then the new one.
				Check(Next, Past);
				F.Follow(Next, Ring, {}, TerrainRadius);
				while (F.IsMaking())
				{
					Check(Next, Past);
					F.Step();
					FPlatformProcess::Sleep(.001f);
				}
				Check(Next, Inside);
				if (Place % 8 != 0) continue;
				// Just past the exact ground, on the shell.
				FPersonalFarTerrainMesh Shell;
				Build(*Bake, Next, TerrainRadius, {}, FAccess::HoleRadius, FAccess::WorldScale, Shell, nullptr, Ring, true);
				TMap<FIntPoint, float> Heights;
				for (int32 I = 0; I < Shell.Corners.Num(); ++I) Heights.Add(Shell.Corners[I], float(Shell.Vertices[I].Z / FAccess::WorldScale));
				for (int32 BX = Next.X - Ring - 4; BX <= Next.X + Ring + 4; ++BX)
				{
					for (int32 BY = Next.Y - Ring - 4; BY <= Next.Y + Ring + 4; ++BY)
					{
						const TArray<FPoint>* Mine = Shell.NativeCells.Contains(FIntPoint(BX, BY) * Cells) ? nullptr : Points.Find(FIntPoint(BX, BY));
						if (!Mine) continue;
						for (const FPoint& Point : *Mine)
						{
							const FIntPoint Cell = Point.Cell();
							const float* LL = Heights.Find(Cell);
							const float* LR = Heights.Find(Cell + FIntPoint(1, 0));
							const float* TL = Heights.Find(Cell + FIntPoint(0, 1));
							const float* TR = Heights.Find(Cell + FIntPoint(1, 1));
							if (LL && LR && TL && TR) Found.Past = FMath::Max(Found.Past, FMath::Abs(Point.On(SplitOf(Cell), *LL, *LR, *TL, *TR) - Point.True));
						}
					}
				}
			}
		}
		for (const bool bSeen : Seen) Found.Unseen += bSeen ? 0 : 1;
	}
	for (const int32 Objects : ObjectRadii)
	{
		for (const int32 Detail : Details)
		{
			const int32 Ring = RingOf(Objects, Detail);
			const FFound& Found = ByRing[Ring];
			const FString Name = FString::Printf(TEXT("Objects radius %d, detail reach %d: "), Objects, Detail);
			TestEqual(Name + TEXT("every building of the index was checked"), Found.Unseen, 0);
			TestEqual(Name + TEXT("none stands where no exact ground is drawn"), Found.InTheAir, 0);
			TestTrue(Name + TEXT("every one within 0.5 m of the ground as drawn"), Found.Worst < .5);
			TestTrue(Name + TEXT("just past the exact ground it would not be: the check can fail"), Found.Past > .5);
			TestEqual(Name + TEXT("from anywhere in the landblock buildings reach a cell short of the exact ground's end"), Found.WrongReach, 0);
			// Rooms and door panels end with their building, whatever the objects radius is (PERSONAL_FAR_SCENERY_FADES).
			const float Reach = (Ring - .125f) * 19200.f;
			int32 Alone = 0;
			for (float Away = 0.f; Away < 26.f * 19200.f; Away += 240.f)
			{
				const float Building = PersonalFarScenery::FadeAmount(Away, Reach);
				const float Room = FMath::Min(Building, 1.f - FMath::SmoothStep(PersonalFarScenery::RoomsStart, PersonalFarScenery::RoomsEnd, Away));
				Alone += Room > 0.f && (Building <= 0.f || Away >= Reach) ? 1 : 0;
			}
			TestEqual(Name + TEXT("no room is seen without its building"), Alone, 0);
			TestTrue(Name + TEXT("rooms reach 8 landblocks, to where their building's ground is exact"), Reach >= PersonalFarScenery::RoomsEnd);
			if (!Found.First.IsEmpty()) AddError(Name + Found.First);
			AddInfo(FString::Printf(TEXT("STAND objects %d detail %d: exact to ring %d, buildings to %.3f landblocks, worst %.4f m, past it %.1f m; %lld checks in %d states"),
				Objects, Detail, Ring, Ring - .125f, Found.Worst, Found.Past, Found.Checked, Found.States));
		}
	}
	return !HasAnyErrors();
}
#endif
