#include "Personal/UI/PersonalUIBackpackPick.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "ACECharacterAppearanceComponent.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"

namespace PersonalUIBackpackPick
{
TConstArrayView<FRegion> Regions()
{
	// Thwargle's table (UACEUIGameplayBinder, the retail paper doll's part lighting): region mask, then its Setup parts.
	static const FRegion Table[] = {
		{0x1, {16, -1, -1, -1}},
		{0x202, {9, -1, -1, -1}},
		{0x404, {0, -1, -1, -1}},
		{0x808, {10, 13, -1, -1}},
		{0x1010, {11, 14, -1, -1}},
		{0x20, {12, 15, -1, -1}},
		{0x2040, {1, 5, -1, -1}},
		{0x4080, {2, 6, -1, -1}},
		{0x100, {3, 4, 7, 8}},
	};
	return Table;
}

int64 RegionMaskOfPart(int32 Part)
{
	if (Part < 0)
	{
		return 0;
	}
	for (const FRegion& Region : Regions())
	{
		for (const int32 P : Region.Parts)
		{
			if (P == Part)
			{
				return Region.Mask;
			}
		}
	}
	return 0;
}

bool RayHitsTriangle(const FVector& Origin, const FVector& Dir, const FVector& A, const FVector& B, const FVector& C, double& OutT)
{
	// Moller-Trumbore, both sides.
	const FVector E1 = B - A;
	const FVector E2 = C - A;
	const FVector P = FVector::CrossProduct(Dir, E2);
	const double Det = FVector::DotProduct(E1, P);
	if (FMath::Abs(Det) < 1.0e-12)
	{
		return false;
	}
	const double Inv = 1.0 / Det;
	const FVector S = Origin - A;
	const double U = FVector::DotProduct(S, P) * Inv;
	if (U < 0.0 || U > 1.0)
	{
		return false;
	}
	const FVector Q = FVector::CrossProduct(S, E1);
	const double V = FVector::DotProduct(Dir, Q) * Inv;
	if (V < 0.0 || U + V > 1.0)
	{
		return false;
	}
	const double T = FVector::DotProduct(E2, Q) * Inv;
	if (T <= 0.0)
	{
		return false;
	}
	OutT = T;
	return true;
}

FTrace TraceFigure(AActor* Actor, const FVector& Origin, const FVector& Dir)
{
	FTrace Out;
	const UACECharacterAppearanceComponent* Appearance = Actor ? Actor->FindComponentByClass<UACECharacterAppearanceComponent>() : nullptr;
	if (!Appearance || Dir.IsNearlyZero())
	{
		return Out;
	}
	for (int32 Part = 0; Part < Appearance->GetPartCount(); ++Part)
	{
		UProceduralMeshComponent* Proc = Cast<UProceduralMeshComponent>(Appearance->GetPartMesh(Part));
		if (!Proc || !Proc->IsVisible() || Proc->bHiddenInGame)
		{
			continue;
		}
		int32 PartTriangles = 0;
		for (int32 S = 0; S < Proc->GetNumSections(); ++S)
		{
			const FProcMeshSection* Section = Proc->GetProcMeshSection(S);
			if (Section && Section->bSectionVisible)
			{
				PartTriangles += Section->ProcIndexBuffer.Num() / 3;
			}
		}
		if (PartTriangles == 0)
		{
			continue;
		}
		Out.TrianglesTotal += PartTriangles;
		// Parts the ray does not reach are not opened.
		const FBox Bounds = Proc->Bounds.GetBox().ExpandBy(1.0);
		const FVector End = Origin + Dir.GetSafeNormal() * 1.0e6;
		if (!Bounds.IsInside(Origin) && !FMath::LineBoxIntersection(Bounds, Origin, End, End - Origin))
		{
			continue;
		}
		// The ray in the part's own space: a point at distance T along it is the same point in both spaces.
		const FTransform& T = Proc->GetComponentTransform();
		const FVector LocalOrigin = T.InverseTransformPosition(Origin);
		const FVector LocalDir = T.InverseTransformPosition(Origin + Dir) - LocalOrigin;
		for (int32 S = 0; S < Proc->GetNumSections(); ++S)
		{
			const FProcMeshSection* Section = Proc->GetProcMeshSection(S);
			if (!Section || !Section->bSectionVisible)
			{
				continue;
			}
			const TArray<FProcMeshVertex>& V = Section->ProcVertexBuffer;
			const TArray<uint32>& I = Section->ProcIndexBuffer;
			for (int32 K = 0; K + 2 < I.Num(); K += 3)
			{
				if (!V.IsValidIndex(int32(I[K])) || !V.IsValidIndex(int32(I[K + 1])) || !V.IsValidIndex(int32(I[K + 2])))
				{
					continue;
				}
				++Out.TrianglesTested;
				double Hit = 0.0;
				if (RayHitsTriangle(LocalOrigin, LocalDir, FVector(V[I[K]].Position), FVector(V[I[K + 1]].Position), FVector(V[I[K + 2]].Position), Hit)
					&& (Out.Part == INDEX_NONE || Hit < Out.T))
				{
					Out.Part = Part;
					Out.T = Hit;
				}
			}
		}
	}
	return Out;
}

int32 ItemForPart(int32 Part, const TFunction<int32(int64 Mask)>& UpperWorn)
{
	const int64 Mask = RegionMaskOfPart(Part);
	return Mask != 0 && UpperWorn ? UpperWorn(Mask) : 0;
}

int32 ItemAt(FVector2D UV)
{
	const FPersonalUIBackpackEnv& E = PersonalUIBackpack::Env();
	if (UV.X < 0.0 || UV.Y < 0.0 || UV.X > 1.0 || UV.Y > 1.0 || !E.ModelPartAt)
	{
		return 0;
	}
	return ItemForPart(E.ModelPartAt(UV), E.UpperWorn);
}

namespace
{
	FPickCost& Cost()
	{
		static FPickCost C;
		return C;
	}
}

const FPickCost& LastCost()
{
	return Cost();
}

void NoteCost(double Seconds, const FTrace& Trace)
{
	FPickCost& C = Cost();
	C.Seconds = Seconds;
	C.TrianglesTested = Trace.TrianglesTested;
	C.TrianglesTotal = Trace.TrianglesTotal;
	++C.Picks;
}
}
