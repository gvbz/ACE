#pragma once

#include "CoreMinimal.h"

class UACEDatSubsystem;

/**
 * Crossing hitches: at a crossing five to nine landblocks come near enough for their trees and rocks, and reading the list of one takes
 * about 3 ms. One landblock reads its list in a frame; the others ask again in the next one, by the client's own way of waiting for it.
 * Game thread.
 */
namespace PersonalLandScenery
{
	/** Whether a landblock has to wait with its list. False also counts as its turn. Never behind a loading screen, nor with personal.LandScenery.Slice 0. */
	bool Later(const UACEDatSubsystem& Dat);
	/** Lists read, and frames in which another landblock had to wait. For the tests. */
	struct FCounts { int32 Read = 0, Waited = 0; };
	const FCounts& Counts();
}
