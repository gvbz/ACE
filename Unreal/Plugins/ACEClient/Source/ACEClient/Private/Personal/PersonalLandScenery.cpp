#include "Personal/PersonalLandScenery.h"
#include "ACEDatSubsystem.h"
#include "HAL/IConsoleManager.h"

namespace PersonalLandScenery
{
namespace
{
	TAutoConsoleVariable<int32> CVarSlice(TEXT("personal.LandScenery.Slice"), 1,
		TEXT("Measuring: 1, one landblock a frame reads its list of trees and rocks; 0, all that come near in one frame. Not saved."));
	uint64 Frame = MAX_uint64;
	double At = 0.;
	FCounts Total;
}

bool Later(const UACEDatSubsystem& Dat)
{
	const double Now = FPlatformTime::Seconds();
	// The same frame long after counts as another one: a test may place landblocks without frames.
	if (CVarSlice.GetValueOnGameThread() != 0 && !Dat.IsInPortalSpace() && Frame == GFrameCounter && Now - At < .1)
	{
		++Total.Waited;
		return true;
	}
	Frame = GFrameCounter;
	At = Now;
	++Total.Read;
	return false;
}

const FCounts& Counts() { return Total; }
}
