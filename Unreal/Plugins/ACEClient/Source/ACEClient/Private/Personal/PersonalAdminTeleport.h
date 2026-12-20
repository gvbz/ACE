#pragma once

#include "CoreMinimal.h"

struct FPersonalUIMapDestination;
class UGameInstance;

/**
 * Teleport to the Map's destination, for admin use with the Development Dashboard (its Admin tab). The line sent is the server's
 * coordinate teleport, @tele <N|S> <E|W> (ACE.Server, AdvocateCommands.cs HandleTele; the coordinates as CommandParameterHelpers.cs
 * reads a Location), as a Talk line. personal.Admin.TeleportOnDestinationClick 1: a click on the destination's Coordinates on the
 * World, Map page sends it. personal.Admin.TeleportToDestination sends it at once. Without the dashboard, with the switch off and
 * without a destination nothing is sent, and the Map page is as for players. A destination in a dungeon has no outdoor coordinates
 * the server could use: nothing is sent for it either. Game thread.
 */
namespace PersonalAdminTeleport
{
	/** "@tele 42.1000N 33.6000E" for an outdoor destination; empty without one and for one in a dungeon. */
	FString Line(const FPersonalUIMapDestination& Destination, bool bHas);
	/** The switch is on and the dashboard enabled. */
	bool IsClickOn(const UGameInstance* Game);
	/** Sends the line for the current destination while in the world; false when nothing is sent. Why goes to the log. */
	bool Send(UGameInstance* Game, const TCHAR* Why);
	/** The Map page's one question, on a click on the destination's Coordinates: taken (and sent) or not. */
	bool TakeDestinationClick();
	/** Tests: the lines go here instead of to the server (null: the server again). */
	void SetSinkForTests(TFunction<void(const FString&)> Sink);
}
