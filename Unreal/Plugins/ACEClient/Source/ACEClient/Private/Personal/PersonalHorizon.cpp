#include "Personal/PersonalHorizon.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Async/ParallelFor.h"

namespace PersonalHorizon
{
namespace
{
	constexpr EParallelForFlags WorkFlags = EParallelForFlags::Unbalanced | EParallelForFlags::BackgroundPriority;

	/** The way loaded terrain splits a cell into two triangles. */
	bool SplitOf(int32 X, int32 Y)
	{
		return FACELandblockMeshBuilder::GetSplitDir((uint32(X / 8) << 24) | (uint32(Y / 8) << 16), X % 8, Y % 8);
	}
}

FHeights::FHeights(const FPersonalFarTerrainBake& Bake)
{
	check(Bake.IsValid() && Bake.HasLevels());
	Size[0] = Dim;
	Level[0].SetNumUninitialized(Dim * Dim);
	for (int32 I = 0; I < Dim * Dim; ++I)
	{
		Level[0][I] = Bake.HeightTable[Bake.HeightIndex[I]];
		MaxHeight = FMath::Max(MaxHeight, Level[0][I]);
	}
	for (int32 L = 1; L < 4; ++L)
	{
		Size[L] = ((Dim - 1) >> L) + 1;
		Level[L] = Bake.Levels[L - 1];
	}
}

float FHeights::Smooth(int32 L, float X, float Y) const
{
	const float Scale = 1.f / float(1 << L);
	X *= Scale;
	Y *= Scale;
	const int32 IX = FMath::Min(int32(X), Size[L] - 2), IY = FMath::Min(int32(Y), Size[L] - 2);
	const float FX = X - IX, FY = Y - IY;
	const float* Row = Level[L].GetData() + IX * Size[L] + IY;
	const float* Next = Row + Size[L];
	return FMath::Lerp(FMath::Lerp(Row[0], Row[1], FY), FMath::Lerp(Next[0], Next[1], FY), FX);
}

FPoint FHeights::Horizon(int32 X, int32 Y, int32 Direction) const
{
	const double Radians = UE_DOUBLE_TWO_PI * Direction / Directions;
	const double DX = FMath::Cos(Radians), DY = FMath::Sin(Radians);
	const bool bAlongX = FMath::Abs(DX) >= FMath::Abs(DY) - 1e-9;
	const double Major = bAlongX ? DX : DY, Minor = bAlongX ? DY : DX;
	const int32 Sign = Major > 0. ? 1 : -1;
	// One step is one cell along the major axis: the sample lies on a line of corners.
	float PerStep = float(Minor / FMath::Abs(Major));
	if (FMath::IsNearlyZero(PerStep, 1e-5f)) PerStep = 0.f;
	if (FMath::IsNearlyEqual(FMath::Abs(PerStep), 1.f, 1e-5f)) PerStep = PerStep > 0.f ? 1.f : -1.f;
	const float CellsPerStep = float(1. / FMath::Abs(Major));
	const float MetersPerStep = CellsPerStep * CellMeters;
	const float Base = At(X, Y), Room = MaxHeight - Base;

	// Full detail near, the bake's smoothed levels farther out: cells from the corner.
	static constexpr int32 Ends[4] = {32, 96, 224, RangeCells};
	FPoint Best;
	float Raised = 0.f; // the horizon from FitHeight above the corner
	auto Result = [&]()
	{
		// Raised is always below the tangent: the same land stands lower from higher up.
		Best.Distance = Best.Tangent > Raised ? FitHeight / (Best.Tangent - Raised) : 0.f;
		return Best;
	};
	int32 Step = 0;
	for (int32 L = 0; L < 4; ++L)
	{
		const int32 Stride = 1 << L;
		for (Step += Stride; Step * CellsPerStep <= Ends[L] + 1e-3f; Step += Stride)
		{
			const float Distance = Step * MetersPerStep;
			// Nothing in the world is high enough from here on, for either of the two.
			if (Room <= Best.Tangent * Distance && Room - FitHeight <= Raised * Distance) return Result();
			const int32 A = (bAlongX ? X : Y) + Sign * Step;
			const float B = (bAlongX ? Y : X) + PerStep * Step;
			if (A < 0 || A > Dim - 1 || B < 0.f || B > float(Dim - 1)) return Result();
			float Height;
			if (L == 0)
			{
				const int32 IB = FMath::Min(int32(B), Dim - 2);
				const float F = B - IB;
				Height = bAlongX ? FMath::Lerp(At(A, IB), At(A, IB + 1), F) : FMath::Lerp(At(IB, A), At(IB + 1, A), F);
			}
			else
			{
				Height = bAlongX ? Smooth(L, float(A), B) : Smooth(L, B, float(A));
			}
			Best.Tangent = FMath::Max(Best.Tangent, (Height - Base) / Distance);
			Raised = FMath::Max(Raised, (Height - Base - FitHeight) / Distance);
		}
		Step -= Stride;
	}
	return Result();
}

double FHeights::Exact(int32 X, int32 Y, double Radians, double Above, double Floor) const
{
	const double DX = FMath::Cos(Radians), DY = FMath::Sin(Radians);
	const double Base = At(X, Y) + Above, Room = MaxHeight - Base;
	const int32 SX = DX > 0. ? 1 : -1, SY = DY > 0. ? 1 : -1;
	int32 CX = DX > 0. ? X : X - 1, CY = DY > 0. ? Y : Y - 1;
	const double StepX = DX != 0. ? 1. / FMath::Abs(DX) : 1e30, StepY = DY != 0. ? 1. / FMath::Abs(DY) : 1e30;
	double NextX = StepX, NextY = StepY, T = 0.;
	double Best = 0.;
	while (CX >= 0 && CY >= 0 && CX < Dim - 1 && CY < Dim - 1)
	{
		if (T > 0. && Room <= FMath::Max(Best, Floor) * T * CellMeters) break;
		const double Out = FMath::Min(NextX, NextY);
		// The cell's diagonal: southeast to northwest, or southwest to northeast.
		const double PX = X - CX, PY = Y - CY;
		const bool bSplit = SplitOf(CX, CY);
		const double Rate = bSplit ? DX + DY : DX - DY;
		if (FMath::Abs(Rate) > 1e-12)
		{
			const double D = (bSplit ? 1. - PX - PY : PY - PX) / Rate;
			if (D > T && D < Out)
			{
				const double U = FMath::Clamp(PX + DX * D, 0., 1.);
				const double Height = bSplit ? FMath::Lerp(double(At(CX, CY + 1)), double(At(CX + 1, CY)), U)
					: FMath::Lerp(double(At(CX, CY)), double(At(CX + 1, CY + 1)), U);
				Best = FMath::Max(Best, (Height - Base) / (D * CellMeters));
			}
		}
		double Height;
		if (NextX <= NextY)
		{
			const int32 EX = DX > 0. ? CX + 1 : CX;
			const double F = FMath::Clamp(Y + DY * Out - CY, 0., 1.);
			Height = FMath::Lerp(double(At(EX, CY)), double(At(EX, CY + 1)), F);
			CX += SX;
			NextX += StepX;
		}
		else
		{
			const int32 EY = DY > 0. ? CY + 1 : CY;
			const double F = FMath::Clamp(X + DX * Out - CX, 0., 1.);
			Height = FMath::Lerp(double(At(CX, EY)), double(At(CX + 1, EY)), F);
			CY += SY;
			NextY += StepY;
		}
		T = Out;
		Best = FMath::Max(Best, (Height - Base) / (T * CellMeters));
	}
	return Best;
}

uint8 EncodeTangent(float Tangent)
{
	return uint8(FMath::RoundToInt32(FMath::Clamp(Tangent / MaxTangent, 0.f, 1.f) * 255.f));
}

float DecodeTangent(uint8 Value) { return Value / 255.f * MaxTangent; }

uint8 EncodeDistance(const FPoint& Point)
{
	if (Point.Distance <= 0.f) return 0;
	return uint8(FMath::RoundToInt32(FMath::Sqrt(FMath::Min(CellMeters / Point.Distance, 1.f)) * 255.f));
}

float DecodeInverseDistance(uint8 Value) { return FMath::Square(Value / 255.f) / CellMeters; }

bool Build(const FHeights& Heights, TArray<uint8>& OutTangents, TArray<uint8>& OutDistances, const FCancel* Cancel)
{
	OutTangents.SetNumUninitialized(PlaneBytes * Directions);
	OutDistances.SetNumUninitialized(PlaneBytes * Directions);
	ParallelFor(Dim, [&](int32 Y)
	{
		if (Cancel && *Cancel) return;
		for (int32 D = 0; D < Directions; ++D)
		{
			const int32 Row = D * PlaneBytes + Y * Dim;
			for (int32 X = 0; X < Dim; ++X)
			{
				const FPoint Point = Heights.Horizon(X, Y, D);
				OutTangents[Row + X] = EncodeTangent(Point.Tangent);
				OutDistances[Row + X] = EncodeDistance(Point);
			}
		}
	}, WorkFlags);
	return !Cancel || !*Cancel;
}

float HiddenSky(float HorizonTangent, float SlopeTangent)
{
	const float Slope = FMath::Max(SlopeTangent, 0.f);
	if (HorizonTangent <= Slope) return 0.f;
	return (HorizonTangent - Slope) / FMath::Sqrt((1.f + HorizonTangent * HorizonTangent) * (1.f + Slope * Slope));
}

void BuildSky(const TArray<uint8>& Tangents, const TArray<uint8>& Ground, const TArray<float>& Heights, TArray<uint8>& Out)
{
	check(Tangents.Num() == PlaneBytes * Directions && Ground.Num() == PlaneBytes && Heights.Num() == 256);
	float East[Directions], North[Directions];
	for (int32 D = 0; D < Directions; ++D)
	{
		const double Radians = UE_DOUBLE_TWO_PI * D / Directions;
		East[D] = float(FMath::Cos(Radians));
		North[D] = float(FMath::Sin(Radians));
	}
	Out.SetNumUninitialized(PlaneBytes);
	ParallelFor(Dim, [&](int32 Y)
	{
		const int32 South = FMath::Max(Y - 1, 0), Above = FMath::Min(Y + 1, Dim - 1);
		for (int32 X = 0; X < Dim; ++X)
		{
			// The corner's own plane, through its neighbors.
			const int32 Left = FMath::Max(X - 1, 0), Right = FMath::Min(X + 1, Dim - 1), Corner = Y * Dim + X;
			const float SlopeEast = (Heights[Ground[Y * Dim + Right]] - Heights[Ground[Y * Dim + Left]]) / ((Right - Left) * CellMeters);
			const float SlopeNorth = (Heights[Ground[Above * Dim + X]] - Heights[Ground[South * Dim + X]]) / ((Above - South) * CellMeters);
			// A ring sector from elevation E up to the zenith holds 1 - sin(E) of its part of the dome.
			float Hidden = 0.f;
			for (int32 D = 0; D < Directions; ++D)
				Hidden += HiddenSky(DecodeTangent(Tangents[D * PlaneBytes + Corner]), SlopeEast * East[D] + SlopeNorth * North[D]);
			Out[Corner] = uint8(FMath::RoundToInt32(FMath::Clamp(1.f - Hidden / Directions, 0.f, 1.f) * 255.f));
		}
	}, WorkFlags);
}
}
