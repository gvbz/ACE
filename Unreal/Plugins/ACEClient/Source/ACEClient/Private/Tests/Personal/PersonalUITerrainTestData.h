// Plan 47 (2026-12-10): what the terrain tests share: the world's terrain data from the far terrain bake, and a place by coordinates.
#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/UI/PersonalUITerrainOverlay.h"
#include "Tests/ACETestDatDirectory.h"

namespace PersonalUITerrainTestData
{
	/** The world's data from the bake (its disk cache, or a build from the test DAT files), made once for the test run; null without DAT files. */
	inline PersonalUITerrain::FDataPtr World()
	{
		static PersonalUITerrain::FDataPtr Data;
		if (!Data.IsValid())
		{
			FPersonalFarTerrainBake Bake;
			if (PersonalFarTerrainBake::LoadOrBuild(ACETestDatDirectory(), Bake) && Bake.IsValid())
			{
				TSharedPtr<PersonalUITerrain::FData, ESPMode::ThreadSafe> Made = MakeShared<PersonalUITerrain::FData, ESPMode::ThreadSafe>();
				PersonalUITerrain::FData::FromBake(Bake, *Made);
				Data = Made;
			}
		}
		return Data;
	}

	/** The cell corner coordinates (from the world's low corner) of a place given in degrees north and east (west and south negative). */
	inline FVector2D Cells(double North, double East)
	{
		return FVector2D((East + 101.95) * 10.0, (North + 101.95) * 10.0);
	}

	/** An outdoor position at a place, facing HeadingDeg (clockwise from north). */
	inline FACEPosition At(double North, double East, double HeadingDeg = 0.0)
	{
		const FVector2D C = Cells(North, East);
		const int32 BX = FMath::FloorToInt32(C.X / 8.0), BY = FMath::FloorToInt32(C.Y / 8.0);
		FACEPosition P;
		P.CellId = int32((uint32(BX) << 24) | (uint32(BY) << 16));
		P.Location = FVector((C.X - BX * 8.0) * 24.0, (C.Y - BY * 8.0) * 24.0, 0.0);
		const double Half = FMath::DegreesToRadians(HeadingDeg) * 0.5;
		P.RotationW = float(FMath::Cos(Half));
		P.RotationXYZ = FVector(0.0, 0.0, -FMath::Sin(Half));
		return P;
	}

	/** Holtburg, and the steep coast of the plan's checks. */
	inline constexpr double HoltburgNorth = 42.1, HoltburgEast = 33.6;
	inline constexpr double CoastNorth = 14.0, CoastEast = -82.8;
}
