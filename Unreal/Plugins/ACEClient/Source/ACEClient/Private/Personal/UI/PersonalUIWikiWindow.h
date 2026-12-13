#pragma once

#include "CoreMinimal.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SPanel.h"

class IWebBrowserWindow;
class ISlateViewport;
class SPersonalUIGem;
class SPersonalUIGemHeading;
class SPersonalUIMenu;
class SPersonalUIPopupAnchor;
class SPersonalUIWindowButton;
class SPersonalUIChatPieceButton;
struct FPersonalUIMenuItem;

/**
 * New interface, the wiki window (2026-12-05): the window, its page and the rules of the page.
 *
 * The window (WikiWindow_1024x768.png): a framed window with the thin frame, 1024 by 768 at first, sizable on every edge and corner
 * by the pixel, never under 480 by 360 and never past the screen (interim limits), its place and size kept per computer in
 * UIWindows.json, snapping, closed by Escape. Its head is a title line (standards 3.10) reading ACCPP Wiki with the gems Back,
 * Forward, Reload and Home toward its right end, then the chat window's Minimize and Close; the head moves the window. Under it the page in the thin line.
 *
 * The page is the engine's browser (PersonalUIWikiBrowser.h), kept for the run of the client once it was made: the window opened
 * again shows the page it was on. Its picture is drawn one texture pixel to one screen pixel; the page follows Interface Scale and
 * its own size (PersonalUIWiki::PageSize, 125% at first) by the browser's device scale factor, which is the two multiplied: the
 * page is laid out again in fewer or more css px and its text is drawn sharp at that size, never stretched. A change of the page's
 * size is given to the living browser (the page, its history and its place on the page stay); a change of Interface Scale makes the
 * browser again on its page.
 */

/** What the page says of itself when asked (PersonalUIWiki::AskProbe): for the real-browser test and client runs. */
struct FPersonalUIWikiProbe
{
	/** Goes up with every answer. */
	int32 Serial = 0;
	double DevicePixelRatio = 0.0;
	int32 InnerWidth = 0;
	int32 ScrollY = 0;
};

/** What a right click in the page reports: the selected text, and the text around the pointer with the pointer's place in it. */
struct FPersonalUIWikiContext
{
	FString Selection;
	/** The text the pointer is on (a stretch of it around the pointer); empty when the pointer is on no text. */
	FString Text;
	/** The pointer's place in Text (a character index), or INDEX_NONE. */
	int32 Offset = INDEX_NONE;
};

namespace PersonalUIWiki
{
	// --- Only the wiki (no Slate, no network) -----------------------------------------------------------------------------------------
	/**
	 * A navigation (a link, a redirect, a frame) may go on: http or https on the wiki's host, or one of the browser's own pages
	 * without a network address (about:blank, about:srcdoc, the error page). Everything else is refused, with no notice.
	 */
	bool AllowsNavigation(const FString& Url, const FString& WikiHost);
	/** What a page asks for (a picture, a script, a frame, a request) from another host gets an empty answer: any address with a host that is not the wiki's. */
	bool AnswersEmpty(const FString& Url, const FString& WikiHost);

	// --- The right-click menu (no Slate) ---------------------------------------------------------------------------------------------
	/**
	 * The coordinates a right click is on: in the selection when text is selected (its first pair), else in the text under the
	 * pointer (the pair the pointer is on). The text is one ACEWaypoint::Parse takes. False when there is none.
	 */
	bool ContextCoordinates(const FPersonalUIWikiContext& Context, FString& OutText, FVector2D& OutCoordinates);
	/** The menu's rows: Copy when text is selected, Add to Waypoint when ContextCoordinates finds a pair. Empty: no menu is opened. */
	TArray<FString> ContextRows(const FPersonalUIWikiContext& Context);
	/** Copy: the selection to the clipboard. */
	void CopySelection(const FPersonalUIWikiContext& Context);
	/**
	 * Add to Waypoint: the pair becomes the destination, the Map page's view is centered on it and zoomed to WaypointZoomMeters
	 * across. The Map page is not opened. False when the context holds no pair.
	 */
	bool AddToWaypoint(const FPersonalUIWikiContext& Context);
	inline constexpr double WaypointZoomMeters = 300.0;
	/** Tests: the clipboard's text in place of the system's (null: the system's). */
	void SetClipboardForTests(TFunction<void(const FString&)> Copy);

	// --- The cursor --------------------------------------------------------------------------------------------------------------------
	/**
	 * The cursor over the page for what the browser reports: always the game's regular cursor (no hand, no text beam, no arrows,
	 * never none). gvbz, 2026-12-05: no hand on a link either; the link's own underline under the pointer is the feedback.
	 */
	EMouseCursor::Type PageCursor(EMouseCursor::Type Reported);
	/**
	 * Takes the browser's shape back from the system cursor's Custom type. The game's cursor is a drawn widget, and while one is
	 * drawn Slate sets the system cursor to Custom, which has no shape of its own; the engine's browser stores its hand (or arrows)
	 * there and never takes it back, so it lay over the game's cursor for the rest of the run (seen by gvbz, 2026-12-05).
	 */
	void ClearBrowserCursor();
	/** Tests: how often the shape was taken back; and a stand-in for taking it back (null: the system's). */
	int32 NumCursorClears();
	void SetCursorForTests(TFunction<void()> Clear);

	// --- The window --------------------------------------------------------------------------------------------------------------------
	/** The whole window at first and at its smallest, css px. */
	inline constexpr int32 DefaultWidthCss = 1024;
	inline constexpr int32 DefaultHeightCss = 768;
	inline constexpr int32 MinWidthCss = 480;
	inline constexpr int32 MinHeightCss = 360;
	/** The head (the title line and Close) above the page, and the room around the page, css px inside the frame. */
	inline constexpr float HeadCss = 42.f;
	inline constexpr float PagePadCss = 12.f;
	FPersonalUIWindowSpec MakeSpec();
	/** The small frame of a minimized window: as the chat's (32 css px, one window button), placed by its owner, never in the Escape order. */
	FPersonalUIWindowSpec MinimizedSpec();
	/** Where the small frame goes (pixels): its button on the place of the window's Minimize. */
	FIntPoint MinimizedPlace();
	/** The page's ground: shown until a page has drawn, and behind it. */
	FColor PageGround();

	// --- The page (the browser kept for the run) ---------------------------------------------------------------------------------------
	/** The browser, or null before the window first opened with an address (and where there is no browser). */
	TSharedPtr<IWebBrowserWindow> Browser();
	/** The host the page is held to: the kept address's. */
	FString WikiHost();
	/** The page's address now, or empty. */
	FString PageUrl();
	bool CanGoBack();
	bool CanGoForward();
	void GoBack();
	void GoForward();
	void Reload();
	/** Home: the entered address is opened. */
	void GoHome();
	/** A right click reported by the page: opens the menu at the pointer (in an open window). */
	void HandleContext(const FPersonalUIWikiContext& Context);
	/** The browser's device scale factor for a step and a page size: the two multiplied (1.25 at 100% and 125%). */
	float PageFactor(int32 Step, int32 PageSizePercent);
	/** The factor the living browser is at (1 without one). */
	float PageFactorNow();
	/** Asks the page for its device pixel ratio, inner width and scroll place; the answer comes some frames later, and is logged. */
	void AskProbe();
	const FPersonalUIWikiProbe& Probe();
	/** How many navigations and new windows were refused, and how many outside requests were answered empty, in this run. */
	int32 NumRefused();
	int32 NumAnsweredEmpty();
	FString Describe();
	/** Once a frame while the new interface is on. With the option off or the window never opened it compares two numbers. */
	void Tick();
	/** Tests: the page forgotten (the browser let go), the counts cleared. */
	void ResetPageForTests();
}

/**
 * The page's place in the window: it draws the browser's picture and gives it the mouse and, after a click in it, the keyboard.
 *
 * Its type name holds "EditableText" on purpose: the client's own check for typing (ACEInputBindings::IsTextEntryFocused, which
 * every game key and interface key asks) knows a widget that has the keyboard by that in its type name. So while the page has the
 * keyboard no game key and no interface key fires, without a line in Thwargle's files.
 *
 * Keys: Escape takes the keyboard from the page (the next Escape closes the window by the usual rule); Ctrl+plus, Ctrl+minus and
 * Ctrl+0 change the page's size; every other key goes to the page and no further. The wheel scrolls the page; with Ctrl it changes
 * the page's size. A right click is the page's (it reports back what it was on; the browser's own
 * menu never shows).
 */
class SPersonalUIWikiEditableTextPage : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIWikiEditableTextPage) {}
	SLATE_END_ARGS()

	virtual ~SPersonalUIWikiEditableTextPage() override;
	void Construct(const FArguments& InArgs);

	/** The page has the keyboard. */
	bool HasKeyboard() const;
	/** Gives the keyboard back to the game. */
	void ReleaseKeyboard();
	/** A key the page never gets (print, save, open, view source, the developer tools). */
	static bool IsBlockedKey(const FKeyEvent& Event);
	/** The browser's size for a page area in pixels at a step and a page size: css px (the area divided by the two factors, rounded up). */
	static FIntPoint ViewSizeCss(FIntPoint AreaPx, int32 Step, int32 PageSizePercent = 100);
	/** A key that changes the page's size: +1 (Ctrl+plus), -1 (Ctrl+minus), 0 with bReset (Ctrl+0). False for any other key. */
	static bool IsPageSizeKey(const FKeyEvent& Event, int32& OutSteps, bool& bOutReset);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply OnKeyChar(const FGeometry& MyGeometry, const FCharacterEvent& InCharacterEvent) override;
	virtual FReply OnFocusReceived(const FGeometry& MyGeometry, const FFocusEvent& InFocusEvent) override;
	virtual void OnFocusLost(const FFocusEvent& InFocusEvent) override;

private:
	/** The geometry the browser reads the pointer's place from: its origin at the page's, one unit a page css px. */
	FGeometry BrowserGeometry(const FGeometry& MyGeometry) const;

	int32 Step = 100;
	TSharedPtr<ISlateViewport> View;
	TSharedPtr<ISlateViewport> PopupView;
};

/** The window's content: the head (the title line with its gems, Close) and the page in its thin line. */
class SPersonalUIWikiWindow : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIWikiWindow)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		/** Pictures: the gems and Close in this look whatever the mouse does. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	SPersonalUIWikiWindow();
	void Construct(const FArguments& InArgs);

	TSharedPtr<SPersonalUIGemHeading> GetHeading() const { return Heading; }
	/** Back, Forward, Reload, Home. */
	TSharedPtr<SPersonalUIGem> GetGem(int32 Index) const;
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SPersonalUIChatPieceButton> GetMinimizeButton() const { return MinimizeButton; }
	TSharedPtr<SPersonalUIWikiEditableTextPage> GetPage() const { return Page; }
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	/** The open right-click menu, or null. */
	TSharedPtr<SPersonalUIMenu> GetMenu() const;
	/** Opens the right-click menu with these rows at a point (desktop pixels). */
	void OpenMenu(const TArray<FPersonalUIMenuItem>& Items, FVector2D Absolute);
	static const TArray<FString>& GemNames();

	/** The pieces' places in pixels from the content's top left, for an inside this large at a step. */
	struct FLayout
	{
		FIntRect Heading;
		FIntRect Close;
		/** Minimize, left of Close with the window buttons' gap (4 css px). */
		FIntRect Minimize;
		/** The page's box (its thin line is its outermost pixels) and the page inside the line. */
		FIntRect Box;
		FIntRect Page;
		int32 Line = 1;
	};
	static FLayout LayoutFor(FIntPoint InsidePx, int32 Step);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSlotlessChildren<SWidget> Children;
	int32 Step = 100;
	TSharedPtr<SPersonalUIGemHeading> Heading;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SPersonalUIChatPieceButton> MinimizeButton;
	TSharedPtr<SPersonalUIWikiEditableTextPage> Page;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TWeakPtr<SPersonalUIMenu> Menu;
	TWeakPtr<SWidget> TipOver;
	double TipSince = 0.0;
	bool bTipOpen = false;
};
