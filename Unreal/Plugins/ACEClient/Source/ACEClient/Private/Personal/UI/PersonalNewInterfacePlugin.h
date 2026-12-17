#pragma once

#include "CoreMinimal.h"

class UACEPluginSubsystem;

/**
 * New interface, the plugin entry (2026-11-29): an entry (shown as AC++ since 2026-12-17; its id and saved values keep the old name)
 * of the plugin registry, made in own code. UACEPluginSubsystem::Discover adds it before its enabled-limit pass (two marked lines: the
 * include and the call), so it exists after every Refresh, Install and Remove and counts toward the limit.
 * - id newinterface, api 1, no permissions, presentation {"controls":"none","settings":false,"status":false}: the row shows Enabled and
 *   Open, no Uninstall (its folder is not an installed or catalog one), and the plugin bar shows its icon while it is on.
 * - Its switch turns the interface on and off (UPersonalNewInterfaceSubsystem::IsWanted reads it); personal.NewInterface still overrides.
 * - The saved New Interface choice ([ACE.Presentation] PersonalNewInterface) is moved once into the plugins' settings file as the entry's
 *   saved choice, so nobody's interface changes at the update.
 * - Not added while automation tests run (Thwargle's tests count the entries), unless an own test asks.
 */
namespace PersonalNewInterfacePlugin
{
	inline constexpr const TCHAR* Id = TEXT("newinterface");
	inline constexpr const TCHAR* Name = TEXT("AC++");
	inline constexpr const TCHAR* Description = TEXT("A completely revamped user interface for the AC:Unreal client with modern quality of life features. AC++ uses an independent set of keyboard binds and will disable the Waypoint, Action Deck, Third Eye and Global Inventory plugins to prevent conflicts with matching features.");

	/** From Discover, before the enabled-limit pass. */
	void Register(UACEPluginSubsystem& Plugins);
	/** After the plugin subsystem's start: the one-time move of the old choice into the settings file (SetEnabled writes it). */
	void MigrateSaved(UACEPluginSubsystem& Plugins);
	/** The entry's switch; false when there is no entry (tests, or before the plugin subsystem). */
	bool IsEntryEnabled(bool& bOutEnabled);
	/**
	 * The old New Interface option where it is saved; with nothing saved, on (gvbz, 2026-12-16: the new interface on for a new player;
	 * off in automation tests unless a test turns gvbz's defaults on, PersonalUIDefaultLayout::IsEnabled). A player who saved it off keeps it off.
	 */
	bool SavedOptionOrDefault();
	/** The entry's saved switch in the plugins' settings file of that folder, under the id; false when none is saved. */
	bool SavedSwitchIn(const FString& Directory, bool& bOutOn);
	/** Tests: the entry is added while automation tests run too. */
	void SetRegisterInTestsForTests(bool bRegister);
	FString Describe();
}
