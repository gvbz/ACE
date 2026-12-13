#pragma once

#include "CoreMinimal.h"
#include "Input/Reply.h"

class UACEPluginSubsystem;
class UTexture2D;
struct FPersonalUIWindowSpec;

/**
 * New interface, the plugin bar (gvbz, 2026-12-03; the analysis report 2026-12-03_UI_PluginBar_Chat_Map_Analysis_P1_partA).
 * Thwargle's bar cannot be restyled where it is, so while the new interface is on an own bar takes its place: a window of the Shortcut
 * Menu's kind (own look, an on-screen piece, Pin, snapping, no resize) that reads his public plugin state and calls his public actions.
 * His bar is collapsed while the new interface is on (one marked line in SACEPluginDesktop::Refresh, which binds his bar's visibility to
 * PersonalPluginBarReplaced below); his settings file is not written for it.
 * - Entries, order and icons are his: the Plugin Manager, each enabled plugin, and the others his order gives (the UCM log, the
 *   Waypoint map), with his icon sources (a plugin's own PNG, else his built-in emblem). Built again only when his bar's signature (the
 *   orientation, the order's revision, the enabled ids) or the minimized state changes; the open state is read as the slots paint.
 * - Slots on the shared slot grid (40 css px, pitch 42) with the Shortcut Menu's slot pieces and slot line, icons 32 css px centered.
 *   The slot of an open plugin window (or of the Plugin Manager while it is open) has the 2 css px gold outline.
 * - The frame and ground are the Shortcut Menu's (the thin line, the dark edge outside it, the stone ground), at full strength.
 * - Minimize and Pin, the baked window buttons, at the end of the bar. No Close. Minimized and pinned together, Minimize stays visible,
 *   alone (no frame, no Pin), so the bar can be brought back without Quick-show.
 * The widgets are in PersonalUIPluginBarWidgets.cpp.
 */
namespace PersonalUIPluginBar
{
	/** The window id on the desk. */
	extern const TCHAR* const WindowId;
	/** His Plugin Manager's entry. */
	inline constexpr const TCHAR* ManagerId = TEXT("__manager");

	/** What the bar reads and calls: his plugin subsystem (UACEPluginSubsystem), or a test's. */
	struct FSource
	{
		/** The entries shown, in his order (his bar's filter on PluginDisplayOrder). */
		TFunction<TArray<FString>()> Entries;
		/** His bar's signature: the orientation, the order's revision and the enabled plugins' ids. */
		TFunction<FString()> Signature;
		/** The entry's window is open (IsPluginWindowOpen; the Plugin Manager: WasPluginWindowOpen("__manager")). */
		TFunction<bool(const FString& Id)> IsOpen;
		/** His options: Show plugin bar, Horizontal plugin bar, and the minimized state. */
		TFunction<bool()> Visible;
		TFunction<bool()> Horizontal;
		TFunction<bool()> Minimized;
		/** The entry's own PNG (its presentation icon), or null for his built-in emblem. */
		TFunction<UTexture2D*(const FString& Id)> Texture;
		/** A click on an entry: his TogglePluginWindow(Id), or for the Plugin Manager his TogglePanel(). */
		TFunction<void(const FString& Id)> Toggle;
		/** His minimized state set (SetPluginBarMinimized). */
		TFunction<void(bool bMinimized)> SetMinimized;
		/** An entry's name for its tooltip, as his bar's tooltip heads it. Fixes A (gvbz, 2026-12-03): the tooltip shows the name only. */
		TFunction<FString(const FString& Id)> Title;
		/** A slot's drag: his reorder drag (ACEPluginOrder::BeginDrag with his bar's id), which starts only under his rule. */
		TFunction<FReply(const FString& Id)> BeginReorder;
		/** After a click that opened a window: the new windows' layer sent behind the plugin windows. */
		TFunction<void()> SendNewWindowsBack;
		/** His bar's saved top left (_window_positions.__bar, Slate units of his desktop; his default 8, 80). */
		TFunction<FVector2D()> HisPlace;
		/** Slate's scale over the viewport's layers (his desktop's and the new windows' layer's): physical pixels per Slate unit; 0 while unknown. */
		TFunction<float()> SlateScale;
		/**
		 * Fixes A: the new interface is about to come on in the world (wanted, and nothing holds the switch back): world entry before the
		 * switch has applied it, and the frames between the option and the switch. Unset: never.
		 */
		TFunction<bool()> ComingOn;
	};
	/** Tests: the source (null: his subsystem). */
	void SetSourceForTests(const FSource* Source);
	const FSource& Source();

	/** The own bar is shown now: the new interface is on and the bar's window is open on the desk. */
	bool IsShown();
	/** The entries as last read (the bar is built from them). */
	const TArray<FString>& Entries();
	bool IsHorizontal();
	bool IsMinimized();
	/** Goes up each time the entries, the orientation or the minimized state change: the bar builds itself again. */
	int32 Generation();
	/** The built-in emblem's id for an entry (the Plugin Manager's gear for its entry). */
	FString EmblemFor(const FString& Id);

	/** His bar's window id (his reorder rule and his order targets use it). */
	inline constexpr const TCHAR* HisBarId = TEXT("__bar");
	/** His plugin subsystem in the world; null outside a game and while a test's source is set (his order targets then take no drop). */
	UACEPluginSubsystem* PluginHost();
	/**
	 * A click on an entry (a slot's release): his toggle for it; when it opened the window, the new windows' layer is sent back so the
	 * plugin window is not covered. True when the window is open after it.
	 */
	bool Click(const FString& Id, const TCHAR* Why);
	/** Minimize: his minimized state switched; the bar is built again at once. */
	void ToggleMinimized(const TCHAR* Why);
	/**
	 * Moving, Pin and snapping are the desk's rules for every window (standards 4.1 to 4.3); the place and pin are saved per computer
	 * in UIWindows.json. The first time (no saved place) the bar starts where his bar is: his saved top left times Slate's scale, once,
	 * as soon as that scale is known. True when it placed the bar now.
	 */
	bool PlaceFromHisOnce();

	/** The window for the entries and states as last read. */
	FPersonalUIWindowSpec Spec();
	/** Once a frame from the new interface's subsystem: his options and signature read (a few times a second), the window opened, sized or closed. */
	void Tick(float DeltaTime);
	/** Tests: reads the source now and opens or closes the window as the tick would. */
	void SyncForTests();
	/** Tests: how often the bar's widget was built. */
	int32 BuildsForTests();
	void CountBuild();
	/** Tests: everything back as at the start. */
	void ResetForTests();
	FString Describe();
	void Log(const FString& Text);
}

/**
 * Asked by the marked line in SACEPluginDesktop::Refresh, which sets his bar's visibility from it at once and binds it, so it is read again at every paint: true while
 * the own bar takes the place of his. Fixes A: that is while the new interface is on in the world or about to come on, whether or not
 * the own bar's window is open yet. Asking for the open window left his bar drawn until his next refresh, up to half a second: after
 * Show plugin bar was turned on, at world entry and at the switch.
 */
bool PersonalPluginBarReplaced();
