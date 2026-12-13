#include "Personal/UI/PersonalNewInterface.h"

/**
 * Map build 2, step 4: Thwargle's floating arrow never shows while the new interface is on, whatever set a destination in his plugin
 * host. Asked from the one marked line in ACEPluginDesktop.cpp (the arrow's show check); the own destination takes the plugin's
 * destination over (PersonalUIMapDestination).
 */
bool PersonalWaypointArrowOff()
{
	return FPersonalNewInterface::IsActive();
}
