#include "Personal/PersonalFarTerrain.h"
#include "ACERuntimeOptions.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Personal/PersonalFarScenery.h"

namespace
{
	TAutoConsoleVariable<int32> CVarFarTerrainDetailRings(TEXT("personal.FarTerrain.DetailRings"), 24,
		TEXT("Rings of landblocks the far terrain draws at full detail; far buildings reach as far. 0: only as far as Far Terrain Objects Radius needs, 8 at least."));
}

bool PersonalFarTerrain::IsOn()
{
	return !ACERuntimeOptions::ClassicRendering() && IsConfigured();
}

bool PersonalFarTerrain::IsConfigured()
{
	if (ACERuntimeOptions::Get(OptionKey) <= 0.5f)
	{
		return false;
	}
	// ACERuntimeOptions::Get raises a saved value to the row's minimum, so a saved 0
	// can only be seen in the settings file itself.
	float Saved = 1.f;
	const bool bSaved = GConfig && GConfig->GetFloat(TEXT("ACE.Presentation"), RadiusKey, Saved, GGameUserSettingsIni);
	return !(bSaved && FMath::IsFinite(Saved) && FMath::RoundToInt(Saved) <= 0);
}

int32 PersonalFarTerrain::Radius()
{
	// The option row limits the value to the slider's range.
	return FMath::RoundToInt(ACERuntimeOptions::Get(RadiusKey));
}

int32 PersonalFarTerrain::DetailRing()
{
	const int32 Outer = Radius();
	const int32 Objects = PersonalFarScenery::IsOn() ? PersonalFarScenery::NativeTerrainRing(PersonalFarScenery::Radius(), Outer) : 0;
	return DetailRing(Outer, Objects, CVarFarTerrainDetailRings.GetValueOnGameThread());
}
