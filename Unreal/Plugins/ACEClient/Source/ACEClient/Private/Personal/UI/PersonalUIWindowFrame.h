#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/**
 * New interface, stage C: the window frame's rules, with no Slate, so they can be tested alone. Every size and place here is in
 * physical pixels on the screen at the active Interface Scale step, except what is saved (css px and shares of the screen).
 * SPersonalUIFrameWindow and SPersonalUIWindowDesk (PersonalUIWindowLayer.h) feed it from the mouse and draw what it lays out.
 *
 * Decided by gvbz (2026-11-24 and 2026-11-25):
 * - Moving: drag the title bar or the top line of the frame. A window with no title bar moves by a band as tall as the thin
 *   title bar along the top of its body, under the top resize band (2026-11-25); content there keeps its presses.
 * - Resizing only where a window allows it (none, the bottom edge, the right and bottom edges with their corner, or every edge
 *   and corner), with a minimum and maximum size and, for a window made of slots, a size step so no slot is cut off.
 * - Moving and resizing follow the client's UI lock, as the plugin windows do (2026-11-26). UI locked (the default): only
 *   while Quick-show pinned windows (Left Control) is held. UI unlocked: a plain drag. A pinned window always needs Quick-show
 *   held, locked or not (its chrome is hidden; there is nothing to grab until Quick-show shows it). Where a window cannot be
 *   moved or resized no zone moves or resizes, so no move or resize cursor shows and a drag does nothing.
 * - Pin: the window drops its chrome; Quick-show (held) shows the chrome around the body without moving it.
 * - Kept fully on screen with Keep UI windows on screen; else at least the title bar stays reachable.
 * - Snapping (thin-frame windows only): within 8 css px of another thin-frame window's edge or a screen edge, the frames meet
 *   (no gap, no overlap) and on the other axis the edges line up; a guide line on each edge snapped to; Shift skips it.
 *   2026-11-28: the main menu window snaps too, and the target bar (not a desk window) snaps by the same rule (SnapMove) and is
 *   a place the windows snap to (ExtraSnapTargets).
 */

/** Which edges of a window can be dragged to resize it. */
enum class EPersonalUIResize : uint8
{
	None,
	Bottom,
	RightBottom,
	All,
	/** Stage F: the left and right edges only (the vitals bars, the combat bar: their length). */
	LeftRight,
	/** Stage F: the top and bottom edges only (the vertical vitals bars). */
	TopBottom,
	/** The top edge only; the bottom edge stays (the main pack's window, lined up with the target window). */
	Top,
};

/** What a press at a point of a window does. */
enum class EPersonalUIZone : uint8
{
	/** On the frame where nothing can be done (or the window cannot be moved now): brings it to the front only. */
	None,
	/** On the content. */
	Body,
	Move,
	Left,
	Top,
	Right,
	Bottom,
	TopLeft,
	TopRight,
	BottomLeft,
	BottomRight,
};

/** How a window's place on one axis follows another window it was snapped to (remembered with its place). */
enum class EPersonalUIAttach : uint8
{
	None,
	/** Its far edge (right or bottom) on the target's near edge (left or top): it is before the target. */
	Before,
	/** Its near edge on the target's far edge: it is after the target. */
	After,
	/** Its near edge lined up with the target's near edge. */
	AlignStart,
	/** Its far edge lined up with the target's far edge. */
	AlignEnd,
};

/** What is saved per window (step and screen independent). */
struct FPersonalUIWindowSaved
{
	bool bHasSize = false;
	/** A free window's inside, css px. */
	FVector2D InsideCss = FVector2D::ZeroVector;
	/** A slot window's slots across and down. */
	FIntPoint Steps = FIntPoint::ZeroValue;
	bool bHasPlace = false;
	/** The window's top left as a share of the room left on the screen: 0 at the left or top edge, 1 at the right or bottom. */
	FVector2D Place = FVector2D::ZeroVector;
	bool bPinned = false;
	/** 2026-11-29: the window's own scale in percent (the Shortcut Menu's - and + buttons); 0 for none. */
	int32 Scale = 0;
	/** After-merge build 3: closed by the player (the Shortcut Menu's Close), kept as "shown": false; a file from before: shown. */
	bool bHidden = false;
	/** The wiki window's fixes (2026-12-05): minimized by the player, kept as "minimized": true with the window's place; its owner acts on it. */
	bool bMinimized = false;
	/** The snapped place, per axis (0 across, 1 down): the window it was snapped to and how. */
	FString AttachTo[2];
	EPersonalUIAttach Attach[2] = {EPersonalUIAttach::None, EPersonalUIAttach::None};
};

struct FPersonalUIWindowSpec
{
	/** The window id its state is saved under. */
	FString Id;
	/** Empty: no title bar (as chat windows). */
	FString Title;
	bool bFullFrame = false;
	bool bPin = false;
	bool bClose = true;
	EPersonalUIResize Resize = EPersonalUIResize::None;
	/** The inside (inside the frame, below the title bar) in css px. A maximum of 0 is no maximum (the screen). */
	FVector2D DefaultInsideCss = FVector2D(320.0, 160.0);
	FVector2D MinInsideCss = FVector2D::ZeroVector;
	/** Long check fixes: a least inside width worked out at each step (pixels); the larger of it and MinInsideCss holds. */
	TFunction<int32(int32 Step)> MinInsideWidthPx;
	FVector2D MaxInsideCss = FVector2D::ZeroVector;
	/** A window made of slots: the inside is StepBaseCss + n slots of StepCss on each axis; the sizes above are then unused. */
	float StepCss = 0.f;
	FVector2D StepBaseCss = FVector2D::ZeroVector;
	FIntPoint DefaultSteps = FIntPoint(4, 1);
	FIntPoint MinSteps = FIntPoint(1, 1);
	FIntPoint MaxSteps = FIntPoint(0, 0);
	/** Where it opens the first time, as a share of the room left on the screen (0 left or top, 1 right or bottom). */
	FVector2D DefaultPlace = FVector2D(0.5, 0.5);
	/**
	 * The default layout (gvbz, 2026-12-16; PersonalUIDefaultLayout.h): while nothing is saved for the window, its place on each axis is
	 * DefaultOffsetCss (css px at the step) from the edge DefaultPlace names (0 left or top, 1 right or bottom) or from the centered
	 * place (0.5), so the layout keeps its shape on every screen and at every step. Off: DefaultPlace is a share of the room left.
	 */
	bool bDefaultFromEdges = false;
	FVector2D DefaultOffsetCss = FVector2D::ZeroVector;
	/** The default layout: the size, pin, snapped place and own scale it has while nothing is saved for it (its place is not used). */
	bool bHasDefaultState = false;
	FPersonalUIWindowSaved DefaultState;
	/**
	 * The default layout on a narrower screen: while it has no saved place it stays across in the room between these open windows
	 * (left of it, right of it) and is pushed into it; bDefaultShrinkToRoom: while it has no saved size it is no wider than the room.
	 */
	TArray<FString> DefaultRoomLeft;
	TArray<FString> DefaultRoomRight;
	bool bDefaultShrinkToRoom = false;
	/** Snaps to other snapping windows and the screen edges. Only thin-frame windows snap. */
	bool bSnaps = false;

	// Stage D1: the main menu window (PersonalUIMenu.h).
	/**
	 * A main menu window: Escape closes it after the small popups and pop-up windows. Pinned, it has its own look: one thin line
	 * on the window's outer edge at the left, right and bottom and on the row above its body at the top (PinnedRect), the ground
	 * out to the line, the body in place. Quick-show (held) shows the whole window again, as for every pinned window.
	 */
	bool bMainMenu = false;
	/** No title bar: where the move band ends, in pixels below the inside's top at a step. Unset: stage C's band. */
	TFunction<int32(int32 Step)> MoveBandPx;
	/**
	 * 2026-11-29: unlocked, a drag anywhere on it moves it, also from a vial; a click without moving stays the part's
	 * (PersonalUIPressMove.h). 2026-11-30 (gvbz): the vitals only; every other window moves by its head or its free parts.
	 */
	bool bMoveFromAnywhere = false;
	/** Where the body starts (its clouding and fade), in pixels below the inside's top at a step. Unset: 0. */
	TFunction<int32(int32 Step)> BodyTopPx;
	/** Tab rows: the top of each row's line, in pixels below the inside's top at a step; the line's ends are drawn over the frame. */
	TFunction<TArray<int32>(int32 Step)> BandLinesPx;
	/** After the window was closed (close, escape, console). */
	TFunction<void(const FString& Source)> OnClosed;

	// Stage D3: the Backpack section's bottom edge.
	/** When set, the window resizes only while this says so (else it keeps its default size; its saved size stays for later). */
	TFunction<bool()> ResizeAllowed;
	/**
	 * Map build 2: when set, the window sizes across only while this says so (the main menu window: on the Map page alone, by its
	 * right edge; its other sized pages by the bottom edge only).
	 */
	TFunction<bool()> ResizeXAllowed;
	/**
	 * When set (a window that is not made of slots): the inside grows down from its default height by whole rows of this many
	 * pixels at a step, never below the default; the saved size is kept in css px as for any window.
	 */
	TFunction<int32(int32 Step)> RowStepPx;

	// Stage D4: the pack windows (PersonalUIPackWindow.h).
	/**
	 * The window draws itself (its ground, lines and head row): the frame window shows the content alone over the whole window,
	 * with no stage C look. FramePxAt then gives the frame's width (for the resize bands and the inside).
	 */
	bool bOwnLook = false;
	TFunction<int32(int32 Step)> FramePxAt;
	/**
	 * A slot window with its own steps (set both): the inside in pixels for slots across and down at a step, and the slots for a
	 * wanted inside (within the window's limits and at most MaxInsidePx). StepCss must be set too (the window is a slot window).
	 */
	TFunction<FIntPoint(int32 Step, FIntPoint Steps)> StepsInsidePx;
	TFunction<FIntPoint(int32 Step, FIntPoint WantedInsidePx, FIntPoint MaxInsidePx)> InsideToSteps;
	/** Its saved state is kept by its owner (FPersonalUIDesk::SetSaved), not in the windows' file. */
	bool bOwnSave = false;
	/**
	 * 2026-11-29: a window whose content gives its inside in pixels at a step (the Shortcut Menu at its own scale, which is not a step):
	 * the sizes above are then unused and it does not resize.
	 */
	TFunction<FIntPoint(int32 Step)> InsidePxAt;
	/**
	 * HUD sizes (2026-11-29): a free window's own sizes on an axis (0 across, 1 down): the inside wanted there (pixels, after the minimum
	 * and maximum) snapped to one of them (the vitals' seven heights). Unset: any size.
	 */
	TFunction<int32(int32 Step, int32 Axis, int32 WantedPx)> SnapInsidePx;

	// Stage F (2026-11-29): a piece shown during play (the vitals bars, the status bar).
	/**
	 * Never in the Escape order, kept behind the other windows (a press or a drag does not bring it in front of them; it is opened
	 * at the back), and its opening does not bring the new windows' layer in front of the plugin windows.
	 */
	bool bHud = false;
	/**
	 * 2026-11-30 (gvbz, audit): a size the window's owner holds, not saved with the window (after-merge build 1: the main menu window's
	 * Backpack and Config heights, each kept under its own id). HeldSize: true when it gives the inside (css px) in place of the saved
	 * one. HoldSize: true when it took a dragged inside, which is then not saved with the window; it may add to the saved state.
	 */
	TFunction<bool(FVector2D& InsideCss)> HeldSize;
	TFunction<bool(FVector2D InsideCss)> HoldSize;
	/** 2026-11-30 (gvbz): Escape never closes it (a pack window, the main pack's window). */
	bool bNoEscape = false;
	/**
	 * 2026-12-02 (gvbz): no corner zones; it sizes on one axis at a time (the vitals). Where two edges' bands meet, the short side's
	 * edge (left or right on a window wider than high, else top or bottom) has the point and sizes alone. Off for every other window.
	 */
	bool bNoCorners = false;
	/**
	 * Fixes A (gvbz, 2026-12-03), the chat windows: moved and sized only while Quick-show is held, whether the UI is locked or not
	 * (narrower than the move rule above). Without the key nothing moves or sizes it and every press is its content's. With the key a
	 * drag that starts within 16 css px of an edge sizes it from that edge (in a corner from both), and a drag that starts anywhere
	 * else in the window moves it; the frame window takes those presses itself (SPersonalUIFrameWindow puts a catcher over the
	 * content), so the content gets no mouse then and the pointer shows the move or size shape.
	 */
	bool bKeyOnly = false;
	/**
	 * Own chat windows, build 2 (the minimized chat frame): never moved or sized by the pointer, with Quick-show or without; its owner
	 * places it (FPersonalUIDesk::MoveTo). Its content takes every press.
	 */
	bool bFixed = false;

	bool Snaps() const { return bSnaps && !bFullFrame; }
	bool IsStepped() const { return StepCss > 0.f; }
	bool HasOwnSteps() const { return StepsInsidePx && InsideToSteps; }
	bool CanResizeNow() const { return !ResizeAllowed || ResizeAllowed(); }
	bool ResizesX() const { return (Resize == EPersonalUIResize::RightBottom || Resize == EPersonalUIResize::All || Resize == EPersonalUIResize::LeftRight) && CanResizeNow() && (!ResizeXAllowed || ResizeXAllowed()); }
	bool ResizesY() const { return Resize != EPersonalUIResize::None && Resize != EPersonalUIResize::LeftRight && CanResizeNow(); }
	/** The left (top) edge resizes too: every edge, or stage F's two-edge kinds. */
	bool ResizesLeft() const { return (Resize == EPersonalUIResize::All || Resize == EPersonalUIResize::LeftRight) && CanResizeNow(); }
	bool ResizesTop() const { return (Resize == EPersonalUIResize::All || Resize == EPersonalUIResize::TopBottom || Resize == EPersonalUIResize::Top) && CanResizeNow(); }
	/** The bottom edge sizes: the height changes (ResizesY), and not by the top edge alone. */
	bool ResizesBottom() const { return ResizesY() && Resize != EPersonalUIResize::Top; }
};

struct FPersonalUIDeskOptions
{
	/** Keep UI windows on screen (Options, Config). */
	bool bKeepOnScreen = true;
	/** Snap Windows (personal.UI.SnapWindows, the saved setting). */
	bool bSnap = true;
	/** Quick-show pinned windows is held. */
	bool bQuickShow = false;
	/** The client's UI lock (UACEUIElementManager; on by default): locked, a window moves and resizes only with Quick-show held. */
	bool bUiLocked = true;
};

class FPersonalUIDesk
{
public:
	FPersonalUIDeskOptions Options;

	// --- Windows ------------------------------------------------------------------------------------------------------------
	/** Opens a window (or shows it again) in front. Its saved state is kept from before. */
	void Open(const FPersonalUIWindowSpec& Spec);
	/** Hides it; its saved state stays. Windows snapped to it keep their place. */
	void Close(const FString& Id);
	/** The default layout chosen again (layouts per screen size, 2026-12-16): every window known takes its defaults; saved states stay. */
	void ApplyDefaultsAgain();
	bool IsOpen(const FString& Id) const;
	const FPersonalUIWindowSpec* FindSpec(const FString& Id) const;
	/** The open windows, back to front. */
	const TArray<FString>& Order() const { return ZOrder; }
	/** Its place in Order, or INDEX_NONE. */
	int32 ZOf(const FString& Id) const { return ZOrder.IndexOfByKey(Id); }
	/** Brings it to the front; true when the order changed. */
	bool Raise(const FString& Id);

	/** The screen in pixels and the Interface Scale step. True when either changed (every place is checked again). */
	bool SetScreen(FIntPoint SizePx, int32 Step);
	FIntPoint GetScreen() const { return Screen; }
	int32 GetStep() const { return Step; }

	// --- Layout (pixels, from the screen's top left) ---------------------------------------------------------------------------
	int32 FramePx(const FString& Id) const;
	int32 TitlePx(const FString& Id) const;
	/** The inside after the minimum, maximum, slot step and (Keep UI windows on screen) the screen. */
	FIntPoint InsidePx(const FString& Id) const;
	/** The whole window, frame included, where it is drawn: its saved place (or the snapped place) kept on screen. */
	FIntRect Rect(const FString& Id) const;
	/** The content's place: inside the frame, below the title bar. */
	FIntRect BodyRect(const FString& Id) const;

	bool IsPinned(const FString& Id) const;
	/** Only windows with Pin. True when it changed. */
	bool SetPinned(const FString& Id, bool bPinned);
	/** Not pinned, or pinned with Quick-show held. */
	bool IsChromeShown(const FString& Id) const;
	/**
	 * A window moves or resizes now: it is open, and Quick-show is held, or the UI is unlocked and the window is not pinned.
	 * So: locked, only with Quick-show; unlocked, a plain drag; pinned, always only with Quick-show. Fixes A: a window moved only with
	 * the key (FPersonalUIWindowSpec::bKeyOnly, the chat windows) always needs Quick-show too.
	 */
	bool CanManipulate(const FString& Id) const;
	/** Fixes A: the edge band of a window moved only with the key: 16 css px from each edge of the window. */
	int32 KeyBandPx() const;

	/** What a press at a point (pixels from the window's top left) does now. */
	EPersonalUIZone ZoneAt(const FString& Id, FIntPoint LocalPx) const;
	/**
	 * Where the move area ends, from the window's top: the title bar's foot, or with no title bar the foot of the move band (as
	 * tall as the thin frame's title bar, under the top resize band: the frame and 3 css px inside it).
	 */
	int32 MoveBottomPx(const FString& Id) const;
	/** Where the body starts below the inside's top (FPersonalUIWindowSpec::BodyTopPx), in pixels at the active step. */
	int32 BodyTopPx(const FString& Id) const;
	/** The pinned main menu window's line: 1 css px (thin-line). 1 css px black lies outside it, outside the window. */
	int32 PinnedLinePx() const;
	/**
	 * What a pinned main menu window shows: the whole window's width, from the line on the row above its body down to the
	 * window's bottom. The line's left, right and bottom are the window's outermost pixels.
	 */
	FIntRect PinnedRect(const FString& Id) const;
	/** Puts a window's top left at a point (kept on screen as usual), whatever the lock, Quick-show or pin; its snapped place is dropped. */
	bool MoveTo(const FString& Id, FIntPoint At);

	// --- Moving and resizing ------------------------------------------------------------------------------------------------
	/** Starts a move or resize; false when the zone does neither or the window cannot be moved now (CanManipulate). */
	bool BeginDrag(const FString& Id, EPersonalUIZone Zone);
	/** The pointer moved DeltaPx from where the drag started. bShift: no snapping and no guide. */
	void DragTo(FIntPoint DeltaPx, bool bShift);
	/** Keeps where the drag ended (size, place, snapped place). */
	void EndDrag();
	bool IsDragging() const { return !Dragging.IsEmpty(); }
	const FString& GetDragging() const { return Dragging; }
	EPersonalUIZone GetDragZone() const { return DragZone; }
	/** The snap guides to draw while the drag lasts: 2 css px wide, on each edge snapped to. */
	const TArray<FIntRect>& Guides() const { return GuideRects; }
	/**
	 * 2026-11-28: a piece that is not a desk window (the target bar, id Id) moved to Moving: snapped by the windows' rule (the
	 * screen's edges and every snapping window, the same distance; Shift or the option off: not at all), with its guides. Not kept
	 * on screen here (the piece does that itself).
	 */
	FIntRect SnapMove(const FString& Id, const FIntRect& Moving, bool bShift);
	/** Ends SnapMove's guides. */
	void ClearGuides() { GuideRects.Reset(); }
	/**
	 * 2026-11-28: places that are not desk windows but that the windows snap to (the target bar), with their ids. Except is the
	 * piece being moved. Nothing is attached to them (a window snapped to one keeps its place on screen, as after a screen edge).
	 */
	TFunction<void(const FString& Except, TArray<FIntRect>& Rects, TArray<FString>& Ids)> ExtraSnapTargets;

	// --- Saving -------------------------------------------------------------------------------------------------------------
	const FPersonalUIWindowSaved* FindSaved(const FString& Id) const { return Saved.Find(Id); }
	/** The default layout: what is saved for a window, or else its default state (FPersonalUIWindowSpec::DefaultState), or null. */
	const FPersonalUIWindowSaved* FindState(const FString& Id) const;
	/** The default layout: where a window with no saved place starts (its top left, not kept on screen), for its size in pixels. */
	FIntPoint DefaultAt(const FPersonalUIWindowSpec& Spec, FIntPoint Size) const;
	/** The default layout: the room across between the window's room neighbors (FPersonalUIWindowSpec::DefaultRoomLeft and Right). */
	bool DefaultRoom(const FPersonalUIWindowSpec& Spec, int32& OutLeft, int32& OutRight) const;
	/** Every window's saved state: {"<id>": {"w","h" (css px) or "cols","rows"; "x","y" (share of the room left); "pinned"; "attach_x", "attach_y"}}. */
	TSharedRef<FJsonObject> ToJson() const;
	void FromJson(const TSharedPtr<FJsonObject>& Json);
	/** Forgets a window's saved state (it opens as the first time). */
	void Forget(const FString& Id);
	/** Stage D4: sets a window's saved state (a window whose owner keeps it); null forgets it. */
	void SetSaved(const FString& Id, const FPersonalUIWindowSaved* State);
	/** One window's saved state as ToJson writes it (bStepped: cols and rows), and back. */
	static TSharedRef<FJsonObject> SavedToJson(const FPersonalUIWindowSaved& State, bool bStepped);
	static FPersonalUIWindowSaved SavedFromJson(const TSharedPtr<FJsonObject>& Json);
	/** Called after a change the owner should save (a drag ended, a pin, a reset). */
	TFunction<void()> OnSavedChanged;

	/** The snap distance at the active step: 8 css px. */
	int32 SnapPx() const;
	static const TCHAR* AttachName(EPersonalUIAttach Attach);
	static EPersonalUIAttach AttachFromName(const FString& Name);

private:
	struct FWindow
	{
		FPersonalUIWindowSpec Spec;
		bool bOpen = false;
	};

	FIntPoint ChromePx(const FPersonalUIWindowSpec& Spec) const;
	int32 FrameOf(const FPersonalUIWindowSpec& Spec) const;
	FIntPoint SizeFor(const FPersonalUIWindowSpec& Spec, FIntPoint Inside) const;
	/** The inside for a wanted outer size on the resizable axes: min, max, slot step. */
	FIntPoint FitInside(const FPersonalUIWindowSpec& Spec, FIntPoint WantedInside, bool bScreenLimit) const;
	FIntRect Clamp(const FPersonalUIWindowSpec& Spec, FIntRect R) const;
	FIntRect Resolve(const FString& Id, TSet<FString>& Visiting) const;
	TArray<FIntRect> SnapTargets(const FString& Except, TArray<FString>* OutIds = nullptr, bool bExtra = true) const;
	/** The move rule: P moved by the closest snap on each axis (screen edges, meeting edges, then lined-up edges). */
	FIntRect SnapMoved(FIntRect P, const TArray<FIntRect>& Targets) const;
	/** The guides on P's edges (bEdge: left, top, right, bottom) that meet a screen edge or a target's edge. */
	void AddGuides(const FIntRect& P, const TArray<FIntRect>& Targets, const bool bEdge[4]);
	void Store(const FString& Id, const FIntRect& R, bool bSize);
	void DetectAttach(const FString& Id, const FIntRect& R);
	void FreezeDependents(const FString& Id);
	int32 Css(float Value) const;
	/** The default layout: the saved state to change, made from the window's default state the first time. */
	FPersonalUIWindowSaved& SavedOf(const FString& Id);

	TMap<FString, FWindow> Windows;
	TMap<FString, FPersonalUIWindowSaved> Saved;
	TArray<FString> ZOrder;
	FIntPoint Screen = FIntPoint(1920, 1080);
	int32 Step = 100;

	FString Dragging;
	EPersonalUIZone DragZone = EPersonalUIZone::None;
	FIntRect DragStart;
	FIntRect DragRect;
	TArray<FIntRect> GuideRects;
};

/** Snap Windows: saved in GameUserSettings.ini [Personal.UI] SnapWindows (on by default); console personal.UI.SnapWindows. */
namespace PersonalUIWindowSettings
{
	/** personal.UI.SnapWindows -1 follows the setting, 0 off, 1 on. */
	bool IsSnapOn();
	bool IsSnapSaved();
	/** For the Settings page (stage E). */
	void SetSnapSaved(bool bOn);
}
