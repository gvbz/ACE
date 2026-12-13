#pragma once

#include "CoreMinimal.h"

/**
 * The New Interface switch, without the world: UPersonalNewInterfaceSubsystem calls Update once per tick with what it read,
 * and gives it the functions that act on the client. Tests give it their own.
 * - Applied: the new key set is active and Waypoint is off. Stored (the key set marker), so it holds across a restart.
 * - World applied: in this world the replaced retail windows are hidden, the layer exists and the hooks may take over.
 * Turning on: new key set, Waypoint off, replaced retail windows hidden, layer. Turning off is the reverse.
 * While a window that blocks switching is open, it waits and shows one notice.
 */
class FPersonalNewInterfaceSwitch
{
public:
	struct FActions
	{
		TFunction<bool(bool bNewInterface)> SwapKeys;
		TFunction<bool()> IsWaypointEnabled;
		TFunction<void(bool bEnabled)> SetWaypointEnabled;
		/** The Shortcut Bars (2026-11-29): Thwargle's Action Deck plugin is off while the new interface is on, as Waypoint (unset: no deck). */
		TFunction<bool()> IsDeckEnabled;
		TFunction<void(bool bEnabled)> SetDeckEnabled;
		/** Automation build 4 (2026-12-07): Thwargle's Third Eye plugin is off while the new interface is on (Find Target replaces it), as the deck (unset: none). */
		TFunction<bool()> IsThirdEyeEnabled;
		TFunction<void(bool bEnabled)> SetThirdEyeEnabled;
		/** Item database (2026-12-08): the Global Inventory plugin (global_inventory) is off while the new interface is on, as Third Eye (unset: none). */
		TFunction<bool()> IsGlobalInventoryEnabled;
		TFunction<void(bool bEnabled)> SetGlobalInventoryEnabled;
		TFunction<bool(const FString& ElementName)> IsElementVisible;
		TFunction<void(const FString& ElementName, bool bVisible)> SetElementVisible;
		TFunction<void(bool bShown)> SetLayer;
		TFunction<void(const FString& Text)> Notice;
	};

	/** The retail windows shown at world entry, and chat windows 1 to 4: the ones turning off shows again when turning on hid them. */
	static const TArray<FString>& AlwaysShownWindows();
	/** The notice shown when switching waits for a window, for example "Close the trade window to switch the interface." */
	static FString NoticeText(const FString& Window);

	explicit FPersonalNewInterfaceSwitch(FActions InActions);

	/** Reads the stored state: whether the new interface was applied, and Waypoint's remembered earlier state. */
	void LoadStored();

	/**
	 * Once per tick. bReady: in the world on desktop, after the retail interface has set its default visibility.
	 * Blocking: the window that blocks switching (BlockingWindow names), or empty.
	 */
	void Update(bool bWanted, bool bReady, const FString& Blocking);

	bool IsApplied() const { return bApplied; }
	bool IsWorldApplied() const { return bWorldApplied; }
	const FString& GetWaitingFor() const { return WaitingFor; }
	/** Waypoint's state before the new interface turned it off (only while applied). */
	TOptional<bool> GetWaypointBefore() const { return WaypointBefore; }
	/** The Action Deck's state before the new interface turned it off (only while applied). */
	TOptional<bool> GetDeckBefore() const { return DeckBefore; }
	/** Third Eye's state before the new interface turned it off (only while applied). */
	TOptional<bool> GetThirdEyeBefore() const { return ThirdEyeBefore; }
	/** The Global Inventory plugin's state before the new interface turned it off (only while applied). */
	TOptional<bool> GetGlobalInventoryBefore() const { return GlobalInventoryBefore; }
	const TArray<FString>& GetHiddenWindows() const { return Hidden; }

private:
	void TurnOn();
	void TurnOff();
	void ApplyWorld(bool bOn);
	void KeepWaypointOff();
	void StoreWaypointBefore();
	void KeepDeckOff();
	void StoreDeckBefore();
	void KeepThirdEyeOff();
	void StoreThirdEyeBefore();
	void KeepGlobalInventoryOff();
	void StoreGlobalInventoryBefore();

	FActions Actions;
	bool bApplied = false;
	bool bWorldApplied = false;
	TOptional<bool> WaypointBefore;
	TOptional<bool> DeckBefore;
	TOptional<bool> ThirdEyeBefore;
	TOptional<bool> GlobalInventoryBefore;
	FString WaitingFor;
	TArray<FString> Hidden;
};
