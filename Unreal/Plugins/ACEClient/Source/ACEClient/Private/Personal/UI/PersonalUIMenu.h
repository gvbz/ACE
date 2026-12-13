#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIWindowFrame.h"

class SPersonalUIMenuWindow;

/**
 * New interface, stage D1: the main menu window (decided by gvbz, 2026-11-24 to 2026-11-26).
 * - 880 by 700 css px at every section, the thin frame (4 css px since 2026-11-28, as every other window; was the full 6 css px
 *   frame), no title bar. Top to bottom: the section row (Backpack, Community, Spells,
 *   Character, Quests, World, Settings) with Pin and Close at its right end, the page tab row for a section with pages, the page.
 * - Moved by the top line of the frame and the empty parts of the section row, when the UI lock allows it (locked, with
 *   Quick-show held; unlocked, a plain drag; pinned, always with Quick-show held: FPersonalUIDesk::CanManipulate); not resized;
 *   snaps like the thin-frame windows (2026-11-28).
 * - Several can be open (ids Menu1, Menu2, ...), but no two show the same section and page: whatever would make a window show
 *   what another open window already shows (a click, Shift and click, a key) brings that other window to the front instead and
 *   leaves the first as it was.
 * - A plain click on a section tab changes that window's section, to the page it last showed there (the section's key page the
 *   first time); a page tab changes the page. Shift and click on a tab that is not selected opens another window, 24 css px
 *   right and down from the one it came from (kept on screen): a page tab on that page, a section tab on the section's key page.
 *   Each window remembers its section and, per section, its page while it is open; its place and pin are saved by window id with
 *   the other new windows (Saved/Personal/UIWindows.json). None is open after a login.
 * - Each section's key opens its key page: Community, Fellowship; Spells, Spellbook; Character, Skills; Quests, Contracts; World,
 *   Map; Settings, Game Play; Backpack has no pages. The front window shows the section on its key page: the key closes it.
 *   Another open window shows that: it comes to the front. Otherwise the front window changes to the section on its key page;
 *   with none open, one opens at its saved place. There is no Books key.
 * - Pinned: no frame, tabs or window buttons; one thin line on the window's outer edge at the left, right and bottom and on the
 *   row above the page, the ground out to the line, the page in place. Quick-show (held) shows the whole window again, with Pin
 *   (on) and Close in their place.
 * - Escape closes the front main menu window that is not pinned, after the small popups and pop-up windows.
 * - Each page is empty in D1 and gets the page's whole size (D2 and later fill them).
 * - Console: personal.UI.Menu <Section> [Page] [new], close, closeall, pin [id] [0|1], move <id> <x> <y>.
 */
namespace PersonalUIMenu
{
	struct FSection
	{
		const TCHAR* Name;
		TArray<const TCHAR*> Pages;
		/** The page the section's key opens; null for a section with no pages. */
		const TCHAR* KeyPage;
	};
	/** The seven sections with their pages, in the row's order. */
	TConstArrayView<FSection> Sections();
	/** By name, ignoring case and spaces (Game Play, gameplay). INDEX_NONE when there is none. */
	int32 FindSection(const FString& Name);
	int32 FindPage(int32 Section, const FString& Name);
	FString SectionName(int32 Section);
	/** Empty for a section with no pages or no page. */
	FString PageName(int32 Section, int32 Page);
	int32 NumPages(int32 Section);
	/** The page a section's key opens; INDEX_NONE for a section with no pages. */
	int32 KeyPage(int32 Section);

	/** The window keeps its outer 880 by 700 css px; with the thin frame (2026-11-28) its inside is 872 by 692. */
	inline constexpr float InsideWidthCss = 872.f;
	inline constexpr float InsideHeightCss = 692.f;
	/** Shift and click: the new window's place from the one it came from. */
	inline constexpr float NewWindowOffsetCss = 24.f;
	inline constexpr const TCHAR* IdPrefix = TEXT("Menu");

	/** The section row (8 css px over the tabs, then the tabs) and the page tab row (2 css px, then the tabs), in pixels at a step. */
	int32 SectionRowPx(int32 Step);
	/**
	 * Long check fixes (plan 46, standards 3.10): every window with tabs in its title line places them as this window does: the
	 * section tabs 8 css px under the inside's top, from its left (the row SectionRowPx high); and Close where this window has it,
	 * centered between the row's top and its line, its right edge 9 css px from the inside's right.
	 */
	inline constexpr int32 TitleTabsTopCss = 8;
	inline constexpr float CloseRightCss = 9.f;
	/** Close's rectangle in a window's inside (its width in pixels) at a step. */
	FIntRect ClosePx(int32 InsideWidthPx, int32 Step);
	int32 PageRowPx(int32 Step);
	/** Both rows for a section (the section row alone for Backpack); the page starts this far below the inside's top. */
	int32 RowsPx(int32 Section, int32 Step);

	/** 2026-11-30: the window shows Settings, Config (a page that sizes from the bottom frame). */
	bool IsConfigShown(const FString& Id);

	/**
	 * After-merge build 1 (gvbz, 2026-12-01): the Backpack page and Settings, Config each keep one dragged height, per computer, in
	 * UIWindows.json under their own id (not the window's): it holds across page tabs, closing the window and logging out, whichever
	 * window shows the page. Every other page is at the normal size.
	 */
	inline constexpr const TCHAR* BackpackPageId = TEXT("Page.Backpack");
	inline constexpr const TCHAR* ConfigPageId = TEXT("Page.Config");
	/** Map build 2: the Map page sizes by the right and the bottom edge, up to the screen; its size is kept under this id. */
	inline constexpr const TCHAR* MapPageId = TEXT("Page.Map");
	/** The window shows the World section's Map page. */
	bool IsMapShown(const FString& Id);
	/** The size kept for a sized page, css px inside the frame; zero when none is kept. */
	FVector2D KeptSizeCss(const TCHAR* PageId);
	/** The id a window's height is kept under now (BackpackPageId or ConfigPageId), or null when the page shown has the normal size. */
	const TCHAR* SizedPageId(const FString& Id);
	/** A sized page's kept height (css px of the window's inside), or 0 when none was kept. */
	float KeptHeightCss(const TCHAR* PageId);
	/**
	 * Once: a Backpack height saved before under a window id (Menu1, Menu2, ...; Menu1 first) becomes the page's height, and the window
	 * ids keep no height. Nothing when the page has a height already. True when one was taken over.
	 */
	bool TakeOverBackpackHeight();
	/** The window spec for a main menu window id (thin frame, Pin and Close, no title bar, fixed size, the main menu window's rules). */
	FPersonalUIWindowSpec MakeSpec(const FString& Id);

	/** The open main menu windows, back to front. */
	TArray<FString> OpenWindows();
	/** The front open main menu window, or empty. */
	FString FrontWindow();
	bool IsOpen(const FString& Id);
	/** INDEX_NONE when it is not open. */
	int32 SectionOf(const FString& Id);
	/** INDEX_NONE for Backpack (no pages) or a window that is not open. */
	int32 PageOf(const FString& Id);
	/** The open window that shows a section and page (not Except), the front one first; empty when none does. */
	FString FindShowing(int32 Section, int32 Page, const FString& Except = FString());
	/** The inside widget of an open main menu window. */
	TSharedPtr<SPersonalUIMenuWindow> FindWidget(const FString& Id);
	/** '<id>' <Section>[, <Page>]. */
	FString Describe(const FString& Id);

	/**
	 * Opens another main menu window (the first free id) on a section and page (INDEX_NONE: the section's key page), in front.
	 * From empty: at its saved place; else 24 css px right and down from From. If an open window shows that section and page
	 * already, that one comes to the front instead and its id is returned. Source names the cause in the log line (key, shift and
	 * click, console).
	 */
	FString OpenNew(int32 Section, int32 Page, const FString& From, const TCHAR* Source);
	/**
	 * Changes a window's section and page (INDEX_NONE: the page it last showed in that section, the key page the first time). If
	 * another open window shows that already, that one comes to the front instead and this window stays as it was (false).
	 */
	bool Show(const FString& Id, int32 Section, int32 Page, const TCHAR* Source);
	void Close(const FString& Id, const TCHAR* Source);
	void CloseAll(const TCHAR* Source);
	void SetPinned(const FString& Id, bool bPinned);
	bool IsPinned(const FString& Id);

	/**
	 * A section key (or the console without new): Page INDEX_NONE is the section's key page. Long check fixes (plan 46): it acts on the
	 * keys' window only (KeysWindow); a page another window shows comes to the front and nothing else changes.
	 */
	void SectionKey(int32 Section, int32 Page, const TCHAR* Source);
	/** The window the keys act on: the one the keys opened; with none open, the front window no gem opened; empty when none. */
	FString KeysWindow();
	/** The window is a gem's (opened by a gem of the target window, and open). */
	bool IsGemWindow(const FString& Id);
	/** The window a gem's press closes: its own while it shows the section, else the front one that shows it; empty when none. */
	FString GemWindow(int32 Section);
	/** A press on a target window gem: lit, the window that shows the section closes; not lit, a new window opens on the page the
	 * section last showed and is the gem's. Returns the new window's id (empty when one closed). */
	FString GemPress(int32 Section, const TCHAR* Source);
	/** 2026-11-29: the page a window last showed in a section (any window, this run), or INDEX_NONE before any did. */
	int32 LastShownPage(int32 Section);
	void SetLastShownPageForTests(int32 Section, int32 Page);
	/** A click on a tab of a window; bShift opens it as another window. A click on the selected tab does nothing. */
	void OnSectionTab(const FString& Id, int32 Section, bool bShift);
	void OnPageTab(const FString& Id, int32 Page, bool bShift = false);

	/** Shift held now (the click's modifier); tests can set it. */
	bool IsShiftDown();
	void SetShiftForTests(TOptional<bool> bShift);
	/** Tests: every tab of windows opened from now on shows this label (HHHH, to measure the capitals); empty for the real ones. */
	void SetTestLabelForTests(const FString& Label);

	/** The seven section keys in the new interface's registry. Once; tests may call it again. */
	void RegisterKeys();
	void UnregisterKeys();
}
