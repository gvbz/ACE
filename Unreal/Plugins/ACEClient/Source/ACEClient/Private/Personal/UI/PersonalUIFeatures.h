#pragma once

#include "CoreMinimal.h"

/**
 * New interface, Autopack (2026-12-08): the switches of whole features, three check boxes in Settings, Config, User Interface
 * Options, after Self Hosted Wiki Page and its address field: Enable Autopack, Enable Global Inventory, Enable Find Target.
 * - On by default; each acts at once and is kept per computer in GameUserSettings.ini ([Personal.UI] EnableAutopack,
 *   EnableGlobalInventory, EnableFindTarget), where the interface's other per-computer options are. Config's Defaults does not set them
 *   (as Self Hosted Wiki Page).
 * - Enable Autopack off: the Autopack gem is drawn not available, the window closes, the key command Autopack does nothing, no run
 *   starts, and a run in progress ends as by Escape.
 * - Enable Global Inventory off: the pyreal gem stays not available; the item database and the Global Inventory window read IsOn(GlobalInventory) for the rest.
 * - Enable Find Target off: the Find Target gem on the Compass is drawn not available, its window closes, the key command does nothing,
 *   and the detection, the alerts, the Compass's red x and the world marks stop. Remote Arrow is not touched.
 * - Turned on again, a feature starts as after a login (Find Target reads its state again and looks at once; Autopack's window stays
 *   closed until it is opened).
 */
namespace PersonalUIFeatures
{
	enum class EFeature : uint8
	{
		Autopack,
		GlobalInventory,
		FindTarget,
	};
	inline constexpr int32 NumFeatures = 3;
	/** "Enable Autopack", "Enable Global Inventory", "Enable Find Target". */
	const TCHAR* OptionLabel(EFeature Feature);

	bool IsOn(EFeature Feature);
	void SetOn(EFeature Feature, bool bOn, const TCHAR* Why);
	/** Goes up with every change. */
	int32 Serial();

	/** The Global Inventory window can be opened: its option on and its window built; false in this build. */
	bool IsGlobalInventoryAvailable();

	/** Tests: every switch on, kept in memory only (nothing read from or written to the settings file); false: the file again. */
	void ResetForTests(bool bMemoryOnly);
	FString Describe();
}
