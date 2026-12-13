#include "Personal/UI/PersonalUIMapDungeon.h"
#include "Personal/UI/PersonalUIMapView.h"
#include "ACEDatSubsystem.h"
#include "ACETypes.h"
#include "Dat/ACEDatDatabase.h"

void FPersonalUIMapDungeon::SetLandblock(uint32 InLandblock)
{
	InLandblock &= 0xFFFF0000u;
	if (InLandblock == LandblockValue)
	{
		return;
	}
	// One dungeon is kept: the new landblock replaces it.
	const uint32 NextVersion = VersionValue + 1;
	*this = FPersonalUIMapDungeon();
	LandblockValue = InLandblock;
	VersionValue = NextVersion;
}

FVector2D FPersonalUIMapDungeon::MapOf(const FVector& Local) const
{
	// As Waypoint: the landblock's first inside cell, with the point in the landblock's own meters.
	FACEPosition Position;
	Position.CellId = int32(LandblockValue | 0x100u);
	Position.Location = Local;
	return PersonalUIMap::MapOf(Position);
}

void FPersonalUIMapDungeon::Tick(UACEDatSubsystem* Dat, double Now)
{
	if (!IsLoading() || !Dat)
	{
		return;
	}
	const double Start = FPlatformTime::Seconds();
	const double Until = Start + TickBudgetSeconds;
	if (CellCountValue == 0)
	{
		// The cell DAT may not be open yet: tried again later, never waited for.
		if (Now < NextTry)
		{
			return;
		}
		NextTry = Now + RetrySeconds;
		if (!Dat->IsCellReady())
		{
			return;
		}
		FACEDatLandblockInfo Info;
		if (Dat->LoadLandblockInfo(LandblockValue, Info))
		{
			CellCountValue = FMath::Min(Info.NumCells, MaxCells);
			bNoCells = CellCountValue == 0;
		}
	}
	if (CellIndex < CellCountValue)
	{
		ReadCells(*Dat, Until);
	}
	if (CellCountValue > 0 && CellIndex == CellCountValue && !Contours.IsComplete())
	{
		const double Left = Until - FPlatformTime::Seconds();
		if (Left > 0.0)
		{
			const int32 First = Contours.Lines.Num();
			Contours.BuildStep(Left);
			for (int32 I = First; I < Contours.Lines.Num(); ++I)
			{
				const FACEDungeonMapContours::FEdge& Edge = Contours.Lines[I];
				FLine& Line = LineList.AddDefaulted_GetRef();
				Line.A = MapOf(Edge.A);
				Line.B = MapOf(Edge.B);
				Line.Z = (Edge.A.Z + Edge.B.Z) * 0.5;
				BoundsValue += Line.A;
				BoundsValue += Line.B;
			}
			if (Contours.Lines.Num() != First)
			{
				++VersionValue;
			}
		}
	}
	LongestTickValue = FMath::Max(LongestTickValue, FPlatformTime::Seconds() - Start);
}

void FPersonalUIMapDungeon::ReadCells(UACEDatSubsystem& Dat, double Until)
{
	FACEDatDatabase* Portal = Dat.GetPortalDat();
	if (!Portal)
	{
		return;
	}
	const int32 FirstFill = FillList.Num();
	for (int32 N = 0; N < CellsPerTick && CellIndex < CellCountValue && FPlatformTime::Seconds() < Until; ++N)
	{
		FACEDatEnvCell Cell;
		if (!Dat.LoadEnvCell(LandblockValue | (0x100u + CellIndex++), Cell))
		{
			continue;
		}
		if (!Environments.Contains(Cell.EnvironmentId))
		{
			TArray<uint8> Blob;
			FACEDatEnvironment Environment;
			if (!Portal->ReadFile(Cell.EnvironmentId, Blob))
			{
				continue;
			}
			FACEDatCursor Cursor(Blob);
			if (!ACEDatUnpack::UnpackEnvironment(Cursor, Environment))
			{
				continue;
			}
			Environments.Add(Cell.EnvironmentId, MoveTemp(Environment));
		}
		const auto* Structure = Environments[Cell.EnvironmentId].Cells.Find(Cell.CellStructure);
		if (!Structure)
		{
			continue;
		}
		// The collision mesh as it is used: unused physics faces and draw-only portal planes are no walls.
		for (const uint16 Id : Structure->PhysicsCollisionPolyIds)
		{
			const auto* Polygon = Structure->PhysicsPolygons.Find(Id);
			if (!Polygon)
			{
				continue;
			}
			TArray<FVector> Points;
			for (const auto VertexId : Polygon->VertexIds)
			{
				if (const auto* Vertex = Structure->Vertices.Find(uint16(VertexId)))
				{
					Points.Add(FVector(Cell.Orientation.RotateVector(Vertex->Origin) + Cell.Origin));
				}
			}
			if (Points.Num() != Polygon->VertexIds.Num())
			{
				continue;
			}
			const int32 First = Contours.Triangles.Num();
			Contours.AddPolygon(Points);
			for (int32 I = First; I < Contours.Triangles.Num(); ++I)
			{
				const FACEDungeonMapContours::FTriangle& T = Contours.Triangles[I];
				FFill& Fill = FillList.AddDefaulted_GetRef();
				Fill.A = MapOf(T.A);
				Fill.B = MapOf(T.B);
				Fill.C = MapOf(T.C);
				Fill.Z = (T.A.Z + T.B.Z + T.C.Z) / 3.0;
			}
		}
	}
	if (FillList.Num() != FirstFill)
	{
		++VersionValue;
	}
	if (CellIndex == CellCountValue)
	{
		// The cells' shapes are not needed again.
		Environments.Empty();
	}
}
