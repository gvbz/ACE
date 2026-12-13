#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIChatFeed.h"
#include "Personal/UI/PersonalUIChatWidgets.h"
#include "UObject/StrongObjectPtr.h"

class APlayerController;
class SPersonalUIChatBody;
class SPersonalUIPopupAnchor;
class UACERetailTextBlock;
class UPersonalChatEntry;
class UACEUIGameplayBinder;
class UACEUIResourceResolver;
struct FACEDatFont;
struct FKeyEvent;
struct FPersonalUIChatScroll;
struct FPersonalUIWindowSpec;

/**
 * New interface, own chat windows (gvbz, 2026-12-03; build 1 the main window, build 2 chat windows 1 to 4, the right-click list,
 * Hide Chat Window Inputs, Minimize and the copy menu). The chat system stays Thwargle's (receiving and routing lines, filters, commands,
 * channels, sending, the text's face, sizes and colors with their Config options); an own window reads his stored lines
 * (PersonalUIChatFeed.h) and calls his steps (PersonalNewInterfaceChat.cpp). His five chat windows are replaced windows while the new
 * interface is on.
 * The five windows are one implementation, told apart by a window number (0 the main window, 1 to 4 the chat windows): one state per
 * window here, one body widget class (PersonalUIChatWidgets.h), one input class (PersonalUIChatEntry.h).
 * - A window: the standard's thin line, no stone, no head, no Pin; moved and sized (on all sides) only while Quick-show is held, the UI
 *   locked or not (FPersonalUIWindowSpec::bKeyOnly), snapping, saved per computer in UIWindows.json. With nothing saved it starts at his
 *   window's rectangle, once. An on-screen piece: behind the other windows, never closed by Escape.
 * - The log: one row of his UACERetailTextBlock per line, set up as his rows (selectable, selection and copy over the own rows, the
 *   sender click only on the sender's name itself, wrap, color, his chat font), drawn sharp at every Interface Scale step and sized by
 *   Chat Font Size only. The rows are wrapped again when the width, the chat font or the step changes, never per frame. Coordinate links
 *   are off (plain text). A right click on a row opens the copy menu in the own menu look (PersonalUIChatMenu.cpp).
 * - Scrolling as his (PersonalUIChatScroll.h), the chain scrollbar only while there is something to scroll.
 * - The plain ground fades with his Inactive and Active Opacity (active while the pointer is over that window or its input has the
 *   keyboard); text, frame and buttons stay solid.
 * - The main window: the Chat box (left click: the destinations; right click: the chat windows' list; both in
 *   PersonalUIChatTarget.h), Minimize and the expand button (his rule: half the screen's height more, down in the screen's top half and up
 *   otherwise, kept on screen; a second press restores the height and place and keeps the width; saved).
 * - Chat windows 1 to 4: a title bar (Chat Window: <n>, Close), no Chat box, no expand button, no Minimize. Open and closed by the list,
 *   by Close and by his keys ToggleFloatingChatWindow1 to 4; the open state is kept per character (UIHud.json). The input row is not
 *   there while Hide Chat Window Inputs is on (one setting, per computer).
 * - Minimize hides every chat window; a small frame with one button stays at the bottom left of the main window's place (kept per
 *   character). The button, the chat keys and anything that asks for the main input bring the windows back.
 */
namespace PersonalUIChat
{
	/** The chat windows: 0 the main window, 1 to 4 the chat windows. */
	inline constexpr int32 NumWindows = 5;
	/** The main window's id on the desk. */
	extern const TCHAR* const WindowId;
	/** A window's id on the desk: Chat, Chat1 to Chat4. */
	const TCHAR* WindowIdOf(int32 Window);
	/** The minimized frame's id on the desk. */
	extern const TCHAR* const MinimizedId;
	/** His main chat window (a replaced window, and the first place's source). */
	inline constexpr const TCHAR* HisWindow = TEXT("RootGameplay_FloatyMainChat_Field");
	/** His window for an own one (the replaced window, and the first place's source). */
	const TCHAR* HisWindowOf(int32 Window);

	/** What the own windows read: the live game's, or a test's. */
	struct FSource
	{
		/** His gameplay binder (the chat store and his steps); null outside the world. */
		TFunction<UACEUIGameplayBinder*()> Binder;
		/** His DAT resources (the chat fonts). */
		TFunction<UACEUIResourceResolver*()> Resources;
		/** The local player (key chords are matched for it); may be null. */
		TFunction<APlayerController*()> Player;
		/** His chat window's box in desk pixels (the own window's first place and size); false while it is not known. */
		TFunction<bool(int32 Window, FIntRect& OutDeskPx)> HisRect;
	};
	/** Tests: the source (null: the live one). */
	void SetSourceForTests(const FSource* Source);
	const FSource& Source();

	/** A window's lines as last read. */
	const PersonalUIChatFeed::FFeed& Feed(int32 Window = 0);
	/** The own chat is in place: the new interface is on and the main window is open on the desk, or minimized. */
	bool IsShown();
	/** That window is open on the desk now (not closed, not minimized). */
	bool IsWindowShown(int32 Window);

	/** One line's row: his text block, kept alive while the line is in the log, and its Slate widget. */
	struct FRow
	{
		uint64 Serial = 0;
		TStrongObjectPtr<UACERetailTextBlock> Block;
		TSharedPtr<SWidget> Slate;
	};
	const TArray<FRow>& Rows(int32 Window = 0);
	/** A log's scroll state (the rows' heights, the offset, at the bottom or not, the unread mark). */
	FPersonalUIChatScroll& Scroll(int32 Window = 0);

	/**
	 * From a body's arrange, with the window's size as it is drawn now: the pieces' places. Works only when the size, the step, the chat
	 * font, the Chat box's caption, Hide Chat Window Inputs or the rows changed: then the scrollbar is decided and the rows are wrapped
	 * again if their width, the font or the step changed.
	 */
	const PersonalUIChatWidgets::FLayoutPx& LayOut(FIntPoint SizePx, int32 Window = 0);
	const PersonalUIChatWidgets::FLayoutPx& LastLayout(int32 Window = 0);
	/** A body registers itself (its log gets the rows there are). */
	void RegisterBody(const TSharedRef<SPersonalUIChatBody>& Body);
	TSharedPtr<SPersonalUIChatBody> Body(int32 Window = 0);
	/** The anchor that shows a window's lists and menus over everything (null while the window has no widget). */
	TSharedPtr<SPersonalUIPopupAnchor> Anchor(int32 Window = 0);

	/** The ground's share now: his Active Opacity while the pointer is over the window or its input has the keyboard, else his Inactive Opacity. */
	float GroundAlpha(bool bPointerOver, int32 Window = 0);
	/** Tests and pictures: active or not whatever the pointer and the keyboard do (unset: as they are). */
	void SetActiveForTests(TOptional<bool> bActive);

	/** The Chat box's caption: the destination's short caption (his ChatSendChannelLabel). */
	FText TargetCaption();
	/** The destination as last read. */
	int32 Channel();

	/** The expand button (the main window): his rule on the own window; saved. */
	void ToggleExpanded(const TCHAR* Why);
	bool IsExpanded();
	/** The height and top a press of the expand button gives a window (pixels), by his rule; MinHeightPx the window's smallest height. */
	FIntPoint ExpandedPlace(int32 TopPx, int32 HeightPx, int32 ScreenHeightPx, int32 MinHeightPx);

	// Chat windows 1 to 4 (build 2).
	/** The window is open by its state (the list, Close, its key); kept per character. The main window always is. */
	bool IsWindowOpen(int32 Window);
	/** Opens or closes a chat window (1 to 4) at once. */
	void SetWindowOpen(int32 Window, bool bOpen, const TCHAR* Why);
	void ToggleWindow(int32 Window, const TCHAR* Why);
	/**
	 * Hide Chat Window Inputs: one setting for windows 1 to 4, acting at once, saved per computer ([Personal.UI] HideChatWindowInputs in
	 * GameUserSettings.ini). On: their input row is not drawn and takes no room; the main window keeps its input.
	 */
	bool HideInputs();
	void SetHideInputs(bool bHide, const TCHAR* Why);
	/** The window has an input row now (the main window always; a chat window unless the inputs are hidden). */
	bool HasInput(int32 Window);

	// Minimize (build 2).
	/** Every chat window hidden, the small frame in place; kept per character. */
	bool IsMinimized();
	void SetMinimized(bool bMinimized, const TCHAR* Why);
	/** A line arrived for a window that was showing while minimized: the small frame's sign is lit until the windows are back. */
	bool IsMinimizedLit();
	/** The small frame's side at a step: the window button with 4 css px around it (32 css px at 100%). */
	int32 MinimizedSidePx(int32 Step);
	/** Where the small frame goes: the bottom left corner of the main window's rectangle (pixels). */
	FIntPoint MinimizedPlace();
	/** The small frame's spec: an on-screen piece its owner places; never moved or sized by the pointer, not saved. */
	FPersonalUIWindowSpec MinimizedSpec();

	// The inputs and sending (PersonalUIChatInput.cpp).
	/** A window's own input (made on first use, kept alive here): a subclass of his chat entry (PersonalUIChatEntry.h) with its own history. */
	UPersonalChatEntry* Input(int32 Window = 0);
	/** The input's widget into a body's input box, and the press outside that takes the keyboard from it. */
	void AttachInput(const TSharedRef<SPersonalUIChatBody>& Body);
	/** The inputs' text as high as the chat text: the chat font's line height in pixels at a step. */
	void SetInputLineHeight(int32 LineHeightPx, int32 Step);
	bool IsInputFocused(int32 Window = 0);
	/** The keyboard to a window's input. The main input brings the windows back first when they are minimized. */
	void FocusInput(const TCHAR* Why, int32 Window = 0);
	/** The keyboard back to the game; the draft stays. */
	void LeaveInput(const TCHAR* Why, int32 Window = 0);
	/**
	 * Map build 2: the chat window whose input was used last (the keyboard went to it, or it sent), as retail's and his Toggle Chat
	 * Entry go back to it. The main window (0) when that window is closed, hidden, or its input is hidden.
	 */
	int32 LastUsedInput();
	FString InputText(int32 Window = 0);
	void SetInputText(const FString& Text, int32 Window = 0);
	/** A text in an input with the caret after it, and the keyboard (a click on a sender, Send Tell). */
	void StartTell(const FString& Text, int32 Window = 0);
	/**
	 * Enter and Send: his TrySendChatFromEntry with the window as the source (@clear and @title act on it), then as his VR chat does: the
	 * line in the own history, the input cleared, his pending refocus canceled. The prefill of a bare /r, /mr or /pr is moved from his
	 * entry into the own input. Then the keyboard stays or leaves by his stay-in-chat option. False when nothing was sent (no binder).
	 */
	bool SendFromInput(const TCHAR* Why, int32 Window = 0);
	void ResetInputForTests();

	/**
	 * The chat keys (PersonalUIChatKeys.cpp), asked by the new interface's key pre-processor before anything else gets a key: while the
	 * own chat is in place, no text has the keyboard and no key is being bound, Begin chat (Enter and /) and Toggle Chat Entry give the
	 * keyboard to the main input (minimized: the windows come back first), and his ToggleFloatingChatWindow1 to 4 open or close the own
	 * chat window (minimized: the windows come back and that window opens). True when it took the key.
	 */
	bool HandleKeyDown(const FKeyEvent& Event);

	/**
	 * Fixes A (gvbz, 2026-12-03): a click starts a tell only when it is on the sender's name itself; elsewhere on the line it is a click
	 * on text. The name's extent on a line: the first place the sender's name stands in the line's text, [X, Y) in characters (his line
	 * formats put the speaker before the message: "Name says, ...", "Name tells you, ...", "[Channel] Name says, ...", a timestamp before
	 * it or not); an empty range when it is not in the text.
	 */
	FIntPoint SenderExtent(const FString& Text, const FString& Sender);
	/**
	 * The character drawn under a pixel of a row (from the row's top left), with the text wrapped at WrapPx as his row draws it
	 * (ACEDatText::Layout and his advances, one font pixel a screen pixel); INDEX_NONE off the text (past a line's end, under the last line).
	 */
	int32 GlyphAt(const FACEDatFont& Font, const FString& Text, int32 WrapPx, FIntPoint Px);
	/** The row under a pixel of a window's log (from the log's top left), and the pixel's place in that row; INDEX_NONE under the last row. */
	int32 RowAt(int32 Window, FIntPoint LogPx, FIntPoint* OutInRow = nullptr);
	/** The log's preview of a left press at a pixel of the log (from its top left): the row and the character under it, kept for the click. */
	void LogPressed(FIntPoint LogPx, int32 Window = 0);
	/** His row's click (a press and a release on a row with no drag between): a tell when the press was on that row's sender name. */
	void RowClicked(uint64 Serial, int32 Window = 0);
	/** Tests: the character under the last left press on the log (INDEX_NONE: none, or the click took it). */
	int32 PressCharForTests(int32 Window = 0);
	/**
	 * A click on a sender's name in a window's log: @tell Name, in that window's input, with the keyboard. In a chat window whose input
	 * is hidden it goes to the main window's input.
	 */
	void SenderClicked(const FString& Sender, int32 Window = 0);
	/** A click on Send, a press on the input's box. */
	void SendClicked(int32 Window = 0);
	void InputBoxPressed(int32 Window = 0);
	/** A left and a right click on the Chat box (the main window). */
	void TargetClicked();
	void TargetRightClicked();

	/**
	 * The copy menu (PersonalUIChatMenu.cpp; build 2): a right press on a row of a window's log opens, in the own menu look, the rows
	 * his row's own menu has, in his order: Copy Selection (only with a selection in that window), Copy Message, Copy Chat Window.
	 * True when the press was on a row (his engine menu does not open then).
	 */
	bool OpenRowMenu(int32 Window, FIntPoint LogPx, FVector2D Absolute);
	/** The copy menu's captions as they would be for a row now (tests; the menu's rows). */
	TArray<FString> RowMenuCaptions(int32 Window, int32 Row);
	/** Tests: runs a row of the copy menu last opened; false when there is none. */
	bool PickRowMenuForTests(const FString& Caption);
	bool IsRowMenuOpen();
	/** A left press was on a row of the window: its rows may hold a selection (asked for at the next copy menu). */
	void NoteSelectionPress(int32 Window);

	/**
	 * His five chat windows are replaced windows while the new interface is on (the switch hides them and shows again the ones it hid).
	 * Registered by the new interface's subsystem.
	 */
	void RegisterReplaced();
	void UnregisterReplaced();
	bool IsReplacedRegistered();

	/** A window's spec. */
	FPersonalUIWindowSpec Spec(int32 Window = 0);
	/** With no saved place: his window's rectangle, once, as soon as it is known. True when it placed the window now. */
	bool PlaceFromHisOnce(int32 Window = 0);
	/** Once a frame from the new interface's subsystem: the windows opened and closed by their state, his revision compared, the lines taken on a change. */
	void Tick(float DeltaTime);
	/** The new interface's subsystem goes away: the rows and the inputs (objects kept alive here) are let go. */
	void Shutdown();
	/** Tests: what a tick does while the new interface is on, with no window layer asked for. */
	void SyncForTests();
	/** Tests: how many rows were made, how many times the rows were wrapped again, how many times the places were worked out (all windows). */
	int32 RowsMadeForTests();
	int32 ReflowsForTests();
	int32 LayoutsForTests();
	/** Tests: everything back as at the start. */
	void ResetForTests();
	FString Describe();
	void Log(const FString& Text);
}
