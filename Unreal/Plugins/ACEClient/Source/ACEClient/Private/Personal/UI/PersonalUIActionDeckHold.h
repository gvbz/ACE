#pragma once

#include "CoreMinimal.h"

/**
 * New interface (the Shortcut Bars, 2026-11-29): the Shortcut Bars replace Thwargle's Action Deck plugin while the new interface is on.
 * The plugin is turned off then, as Waypoint (FPersonalNewInterfaceSwitch, its earlier state given back when the interface goes off), and
 * its Enabled switch in the Plugin Manager is drawn disabled with the tooltip "The New Interface replaces the Action Deck.". When the new
 * interface goes off, the switch is as it was. (Before, 2026-11-28, the deck was held on and its window always shown; that is gone.)
 */
namespace PersonalUIActionDeckHold
{
	inline constexpr const TCHAR* Tooltip = TEXT("The New Interface replaces the Action Deck.");

	/** Once a frame: the switch locked while the new interface is on, given back when it is off. */
	void Tick();
	/** Leaving the game, tests: the switch as it was. */
	void Release();
	/** The Plugin Manager's switch is drawn disabled by the new interface now. */
	bool IsSwitchLocked();
	FString Describe();
}
