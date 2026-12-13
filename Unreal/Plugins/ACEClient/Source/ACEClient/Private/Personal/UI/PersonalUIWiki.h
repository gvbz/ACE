#pragma once

#include "CoreMinimal.h"

/**
 * New interface, the wiki window (2026-12-05; standards 5.10, UI_Remaining section 4 "Wiki window"): an optional window that shows a
 * self-hosted wiki with the engine's own browser.
 *
 * - The option Self Hosted Wiki Page (Settings, Config, User Interface Options; off by default; named Wiki Window before the fixes) and the wiki's address under it. Both act at
 *   once and are kept per computer (GameUserSettings.ini, [Personal.UI] WikiWindow and WikiAddress).
 * - The address is taken only when its host is a private one (10.x.x.x, 172.16.x.x to 172.31.x.x, 192.168.x.x, localhost, 127.x.x.x)
 *   with http or https. Any other text is not taken: the notice below shows (the client's inputs have no not-valid look) and the
 *   address kept before stays.
 * - With the option off, or the window never opened in this run of the client, nothing of the browser is loaded and nothing runs
 *   (PersonalUIWikiBrowser.h).
 */
namespace PersonalUIWiki
{
	inline const TCHAR* const WindowId = TEXT("Wiki");
	/** The small frame that stays while the window is minimized. */
	inline const TCHAR* const MinimizedId = TEXT("WikiMin");
	/** The check box on Settings, Config. */
	inline const TCHAR* const OptionLabel = TEXT("Self Hosted Wiki Page");
	/** The Keybinds entry that opens and closes the window (group UI, no key at first): its name and its command id. */
	inline const TCHAR* const KeyLabel = TEXT("Wiki Window");
	inline const TCHAR* const KeyCommand = TEXT("personal.WikiWindow");
	inline const TCHAR* const AddressHint = TEXT("http://10.0.0.2:8080/wiki/Home");
	inline const TCHAR* const AddressNotice = TEXT("The wiki's address must be on the local network.");

	// --- The address rule (no Slate, no network) -----------------------------------------------------------------------------------
	/** The host of an http or https address in lower case, without its port; empty for any other text. */
	FString HostOf(const FString& Url);
	/** A host the address may have: localhost, or a dotted IPv4 address in 10/8, 172.16/12, 192.168/16 or 127/8 (plain decimal parts). */
	bool IsPrivateHost(const FString& Host);
	/** The rule above: http or https, a private host, an optional port, no user part, no spaces. */
	bool IsAddressTaken(const FString& Text);
	/** Another address belongs to the same wiki: http or https on the same host (any port, any path). */
	bool IsSameHost(const FString& Url, const FString& Host);

	// --- The option ----------------------------------------------------------------------------------------------------------------
	bool IsOn();
	/** Acts at once: off closes the window and takes the gem off the Map page's Dereth line. */
	void SetOn(bool bOn, const TCHAR* Why);
	/** The address kept (taken by the rule), or empty. */
	const FString& Address();
	/**
	 * The text of the address box, committed. Taken (true): kept, and opened at once in an open window. Empty: the address is cleared.
	 * Not taken (false): the notice, and the address kept before stays.
	 */
	bool SetAddressText(const FString& Text, const TCHAR* Why);
	/** Goes up with every change of the option, the address or the page's size. */
	int32 Serial();

	// --- The page's size (the wiki window's fixes, 2026-12-05) -----------------------------------------------------------------------
	/**
	 * The page is drawn at Interface Scale times a size of its own, in percent: 125 at first, from 75 to 200 in steps of 10 (75, 85
	 * ... 195, and 200 as the last step up). Kept per computer ([Personal.UI] WikiPageSize). Changed over the page by Ctrl+wheel,
	 * Ctrl+plus, Ctrl+minus and Ctrl+0 (back to 125).
	 */
	inline constexpr int32 PageSizeDefault = 125;
	inline constexpr int32 PageSizeMin = 75;
	inline constexpr int32 PageSizeMax = 200;
	inline constexpr int32 PageSizeStep = 10;
	int32 PageSize();
	/** Any value is brought into 75 to 200. */
	void SetPageSize(int32 Percent, const TCHAR* Why);
	/** The size a number of steps up (positive) or down from a size. */
	int32 PageSizeAfter(int32 From, int32 Steps);
	void StepPageSize(int32 Steps, const TCHAR* Why);
	void ResetPageSize(const TCHAR* Why);

	// --- The window ----------------------------------------------------------------------------------------------------------------
	bool IsWindowOpen();
	/** Opens the window in front (only while the option is on and the new interface's windows are up). */
	void OpenWindow(const TCHAR* Why);
	void CloseWindow(const TCHAR* Why);
	/** The wiki gem's click: opens the window, or closes it again; a minimized window is brought back. */
	void ToggleWindow(const TCHAR* Why);
	/**
	 * Minimize, as the chat window's: the window becomes a small frame with one button, placed so that its button lies where the
	 * window's Minimize was (by the window's top right corner), and that button brings the window back at its place and size. The
	 * page is kept (not loaded again) and takes no keys and no mouse meanwhile; Escape does nothing to it (as the chat's). Kept per
	 * computer with the window's place (UIWindows.json, "minimized"). Only an open window is minimized.
	 */
	bool IsMinimized();
	void SetMinimized(bool bMinimized, const TCHAR* Why);
	/** Open or minimized: the wiki gem on the Dereth line is lit. */
	bool IsWindowOpenOrMinimized();

	void Log(const FString& Text);
	/** Tests: the option and the address kept in memory only (nothing read from or written to the settings file), as at a first start. */
	void ResetForTests(bool bMemoryOnly);
}
