#pragma once

#include "CoreMinimal.h"

/** Personal far terrain: the two settings every user of the far terrain reads. */
namespace PersonalFarTerrain
{
	/** Option row PersonalFarTerrain: the Far Terrain check box. */
	inline constexpr const TCHAR* OptionKey = TEXT("PersonalFarTerrain");

	/** Option row PersonalFarTerrainRadius: the Far Terrain Radius slider. Its row holds the range. */
	inline constexpr const TCHAR* RadiusKey = TEXT("PersonalFarTerrainRadius");

	/**
	 * The check box is on, and the saved radius is not 0. Before the check box existed,
	 * radius 0 was how the far terrain was turned off; a saved 0 still means off.
	 */
	bool IsOn();
	bool IsConfigured();

	/** The radius in landblocks, a whole number within the slider's range. */
	int32 Radius();

	/**
	 * The rings of landblocks the shell is asked to draw at full detail, with the true heights: what the far objects need at their
	 * radius, or the console variable personal.FarTerrain.DetailRings when that is more; never past the far terrain's radius.
	 */
	int32 DetailRing();
	/** The rule: Objects and Own rings, within Outer. */
	inline int32 DetailRing(int32 Outer, int32 Objects, int32 Own) { return FMath::Max(FMath::Min(Objects, Outer), FMath::Clamp(Own, 0, Outer)); }
}
