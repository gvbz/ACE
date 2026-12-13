#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackActions.h"

class UACEClientSubsystem;
class UACEUIGameplayBinder;

/**
 * New interface, stage G (2026-11-30): what the windows the server opens share (the analysis report's sections 9.1 to 9.4).
 * - Drop targets: a new window registers a target function under its desk id; the Backpack asks it where it looks for a target
 *   (NewWindowTargetAt), so the window takes drops from the Backpack page, the pack windows and the main pack's window. Today's
 *   own desk windows block drops; a registered one gives its own answer.
 * - Mouse look (gvbz, 2026-11-24 and 2026-11-30): a window that needs the cursor ends mouse look when it opens; when it closes
 *   mouse look comes back only if it was toggled (a held mouse look does not come back). Through the controller's friend line.
 * - Retail's windows replaced: the examine window always (while the new interface is on), the shared window of the vendor, trade,
 *   loot and salvage while loot is open (the others stay retail until the second build).
 * - Retail's silent switches: when the vendor or the trade opens while loot is open, retail drops the loot window without telling
 *   the server (and opening loot drops a trade): the server is told here (NoLongerViewingContents, CloseTradeNegotiations).
 * - The interface switch: the examine window (retail's or the new one) closes at the switch.
 */
namespace PersonalUIServerWindows
{
	/** The target at a point (desktop pixels): true when the point is on the window (Out Kind None: a part that takes nothing). */
	using FTargetFn = TFunction<bool(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out)>;
	int32 RegisterDropTarget(const FString& WindowId, FTargetFn Target);
	void UnregisterDropTarget(int32 Id);
	bool HasDropTarget(const FString& WindowId);
	bool DropTargetAt(const FString& WindowId, FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out);

	// --- Mouse look ---------------------------------------------------------------------------------------------------------
	/** What the window needs from the controller; the game's, or a test's. */
	struct FMouseLookEnv
	{
		/** Mouse look is on now; bToggled: it was turned on by the toggle (not held). */
		TFunction<bool(bool& bToggled)> Get;
		TFunction<void(bool bActive, bool bToggled)> Set;
	};
	void SetMouseLookEnvForTests(const FMouseLookEnv* Env);
	/** A window that needs the cursor opened (Key: its id): mouse look ends; whether it was toggled is kept for the close. */
	void OnCursorWindowOpened(const FString& Key);
	/** It closed: mouse look comes back if it was toggled when the window opened (and nothing else needs the cursor now). */
	void OnCursorWindowClosed(const FString& Key);
	/** Tests: the windows holding the cursor and whether each would bring mouse look back. */
	FString DescribeMouseLook();

	// --- Retail's silent switches -------------------------------------------------------------------------------------------
	/** What the server is told when retail switched windows without telling it. */
	struct FSilentCloses
	{
		/** NoLongerViewingContents for the loot container retail dropped (0: none). */
		int32 LootClosed = 0;
		/** CloseTradeNegotiations for the trade retail dropped. */
		bool bTradeClosed = false;
	};
	/**
	 * From what retail had open last tick and now: loot dropped while the vendor or the trade opened (the session still has it open),
	 * and a trade dropped while loot opened (the session still has a partner).
	 */
	FSilentCloses SilentCloses(int32 LastLoot, int32 Loot, bool bLastTrade, bool bTrade, bool bVendor, int32 SessionOpenContainer, int32 SessionTradePartner);

	// --- Once a frame, from the new interface's subsystem --------------------------------------------------------------------
	void SetClientSource(TFunction<UACEClientSubsystem*()> Source);
	UACEClientSubsystem* Client();
	UACEUIGameplayBinder* Binder();
	/** Registers the replaced windows and the escape entries; called when the subsystem starts. */
	void Register();
	void Unregister();
	/** The silent switches, the interface switch, the windows' own ticks (examine, loot). */
	void Tick(float DeltaTime);
	/** The world was left (logging out): every server window closes, nothing is sent. */
	void Reset();
	/** The new interface was switched (bOn: now on). */
	void OnInterfaceSwitched(bool bOn);

	/** The log line of the server windows (personal.UI.Server log). */
	FString Describe();
}
