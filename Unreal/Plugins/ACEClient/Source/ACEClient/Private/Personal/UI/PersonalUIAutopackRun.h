#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIAutopack.h"

/**
 * New interface, Autopack (plan 41): the run of the window's Autopack button. The items of the main pack and the side packs (not worn
 * items, not the side packs, not foci) go, as one series of the Backpack's queue (PersonalUIBackpackActions.h, as Sort: one step per
 * server answer, Moving Items: 4 of 23, Escape stops it), each to the pack of the first rule that is on and matches, when that is
 * another pack. Protected items and items in a protected pack stay; a pack that does not exist or is full leaves the item. No question.
 * The button is not available while a series runs, when no rule is on, or with Enable Autopack off.
 */
namespace PersonalUIAutopackRun
{
	bool CanStart();
	/** Plans the run now and starts its series; false when nothing starts (not available, or nothing to move). */
	bool Start(const TCHAR* Why);
	/** Ends a run in progress as Escape does (after the step in progress). */
	void Stop(const TCHAR* Why);
	/** A run's series is in the queue now. */
	bool IsRunning();
	/** What a run would do now. */
	PersonalUIAutopack::FRunPlan PlanNow();
	FString Describe();
}
