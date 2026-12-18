#pragma once

#include "CoreMinimal.h"

/**
 * A target picked on the Compass or in Find Target stays selected past the radar range.
 * Since v185 his TickSelectionRange (ACEUIGameplayBinder.cpp) drops a selected object past 75 m outdoors or 25 m indoors once it is
 * out of view. Both windows show objects farther than that, so his rule asks here first, on every tick.
 * The pick ends when another object or nothing is selected; an object that is gone, a teleport and a logout clear the selection.
 */
namespace PersonalFarPick
{
	/** The object just selected from the Compass or Find Target. */
	void Pick(int32 Guid);

	/** True while the picked object is the selected one. Any other selection (0: none) ends the pick. */
	bool Keeps(int32 SelectedGuid);
}
