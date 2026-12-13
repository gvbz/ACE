#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SPanel.h"

class FWidgetPath;
class SConstraintCanvas;
class SPersonalUIWindow;

/**
 * New interface, stage C: the frame of every new window. It holds the window look (SPersonalUIWindow, with Pin and Close in
 * the title bar) around its content, and gives it the frame's behavior from the desk's rules (FPersonalUIDesk): with Quick-show
 * held, moving by the title bar or the top line and resizing by the allowed edges with the cursor for each direction; Pin,
 * bringing it to the front on a press, and saving. Rebuilt when the Interface Scale step changes; the content is kept.
 */
class SPersonalUIFrameWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIFrameWindow)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(FString, Id)
		/** Pictures: draw the window buttons in this look whatever the mouse does. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceButtonLook)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	/** The tag every frame window carries (PersonalUILayerOrder finds a press on a new window by it). */
	static const FName WindowTag;

	virtual ~SPersonalUIFrameWindow() override;
	void Construct(const FArguments& InArgs);

	const FString& GetId() const { return Id; }
	TSharedPtr<SPersonalUIWindow> GetWindow() const { return Window; }
	TSharedPtr<SWidget> GetContent() const { return Content; }
	static EMouseCursor::Type CursorFor(EPersonalUIZone Zone);
	/** Stage D4: buttons a window with its own look draws (over them the cursor stays the default one). */
	void SetOwnButtons(TArray<TWeakPtr<SWidget>> Buttons) { OwnButtons = MoveTemp(Buttons); }
	/**
	 * 2026-11-30 (gvbz, audit; the trade window's arrows): pieces of the content that are not part of the move band: over them the
	 * cursor stays the default one and a press starts no move, whether or not they take presses themselves.
	 */
	void SetOwnPieces(TArray<TWeakPtr<SWidget>> Pieces) { OwnPieces = MoveTemp(Pieces); }
	bool IsOverOwnPiece(FVector2D Absolute) const;
	/** Fixes A: the catcher over the content of a window moved only with the key (null for every other window). */
	TSharedPtr<SWidget> GetKeyCatcher() const { return KeyCatcher.Pin(); }

	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	void Build();
	void FinishDrag();
	static FIntPoint LocalPx(const FGeometry& Geometry, FVector2D Absolute);

	FString Id;
	TOptional<EPersonalUIPressLook> ForceButtonLook;
	TSharedPtr<SWidget> Content;
	TSharedPtr<SPersonalUIWindow> Window;
	FDelegateHandle ScaleChanged;
	FVector2D DownAt = FVector2D::ZeroVector;
	TArray<TWeakPtr<SWidget>> OwnButtons;
	TArray<TWeakPtr<SWidget>> OwnPieces;
	/** Fixes A: over the content of a window moved only with the key, while the key is held (Build). */
	TWeakPtr<SWidget> KeyCatcher;
};

/**
 * The desk: every open frame window at its place (FPersonalUIDesk::Rect, physical pixels), back to front (the desk's order, the
 * one pressed last in front), each painted on layers above the window under it, so a window is drawn and hit-tested whole over
 * the ones behind it; and the snap guides over them all while a drag lasts (2 css px, the palette's focus color with its glow, .ac-snapline). Sits in an SPersonalUIScaler,
 * so a desk pixel is a screen pixel; its size is the screen the desk lays out on.
 */
class SPersonalUIWindowDesk : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIWindowDesk)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
	SLATE_END_ARGS()

	SPersonalUIWindowDesk() : Children(this) {}
	void Construct(const FArguments& InArgs);

	void AddWindow(const TSharedRef<SPersonalUIFrameWindow>& Window);
	void RemoveWindow(const FString& Id);
	TSharedPtr<SPersonalUIFrameWindow> FindWindow(const FString& Id) const;

	/** .ac-snapline: focus #6dd1ff. */
	static FLinearColor GuideColor();

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSlotlessChildren<SPersonalUIFrameWindow> Children;
};

/** The new windows with a frame: one desk, its saved state, and the widgets on the new interface's window layer. */
namespace PersonalUIWindows
{
	FPersonalUIDesk& Desk();
	/** The desk widget (made on first use); on the window layer while the new interface is on in the world. */
	TSharedRef<SPersonalUIWindowDesk> DeskWidget();
	/** Puts the desk on the new interface's window layer, or (null) takes it off and closes every window. */
	void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer);

	/** Opens a window in front (or shows it again with its saved state). Registers it in the Escape order. */
	bool Open(const FPersonalUIWindowSpec& Spec, const TSharedRef<SWidget>& Content, TOptional<EPersonalUIPressLook> ForceButtonLook = TOptional<EPersonalUIPressLook>());
	/** Hides it and keeps its saved state. Source for the log line: close, escape or console. */
	void Close(const FString& Id, const TCHAR* Source = TEXT("console"));
	void CloseAll();
	bool IsOpen(const FString& Id);
	/** Stage D4: the desk is on the window layer (the new interface is on in the world), or tests draw it. */
	bool HasLayer();
	TSharedPtr<SPersonalUIFrameWindow> Find(const FString& Id);
	/** In front: of the other new windows, and (the layer) of the plugin windows. */
	void Raise(const FString& Id);
	/** The desk drawn again (the snap guides of a piece that is not a window, the target bar). */
	void Repaint();
	void SetPinned(const FString& Id, bool bPinned);
	/** Forgets its saved state (it opens again where it opens the first time). */
	void Forget(const FString& Id);

	/** Saved/Personal/UIWindows.json: one file for this computer, as the plugin windows' state (ClientPlugins/settings.json). */
	FString SavePath();
	/** Tests: another file (empty: the real one); the desk reloads from it. */
	void SetSavePathForTests(const FString& Path);
	void Save();
	/** Stage D4: called after every Save (a window moved, sized, pinned, closed): owners that keep their windows' state save theirs. */
	void AddOnSaved(TFunction<void()> Hook);
	/** Tests: how often the windows' file was written (Save writes it only when its text changed, 2026-11-29). */
	int32 NumFileWritesForTests();

	/** Where the options come from (the new interface's subsystem sets it: the client's options and Quick-show). */
	void SetOptionsSource(TFunction<FPersonalUIDeskOptions()> Source);
	void UpdateOptions();
	/** Stage D4: test commands: Quick-show held (screenshots of pinned windows), whatever the key. */
	void SetQuickShowForTests(bool bHeld);
	/** The log line of a window's place: '<id>' at x,y, w x h px (inside w x h css px), pinned, snapped. */
	FString Describe(const FString& Id);

	// The cursor under a resting pointer (stage D2). Slate asks a window for its cursor (OnCursorQuery) only when the system
	// reports a pointer move, or when the mouse capture changes. So what changes the cursor with no move (Quick-show pressed or
	// let go, the UI lock switched, a pin, a window opened, closed, raised or moved under the pointer) left the old cursor until
	// the pointer moved a little. The desk now watches, once a frame, the cursor its own rules give the pointer's place, and asks
	// Slate to query again when it changes.
	/** The cursor the desk's rules give a point of the desk (pixels) now: the move or resize cursor of the window shown there, else the default. */
	EMouseCursor::Type CursorAt(FIntPoint DeskPx);
	/**
	 * Once a frame, with the pointer's place on the desk. When CursorAt is another cursor than at the last call, Slate is asked to
	 * query the cursor again after this frame and after the next (Slate hit-tests against the frame painted last, and a pinned
	 * window's chrome is in it one frame after Quick-show). True when it asked.
	 */
	bool WatchCursor(FIntPoint DeskPx);
	/** How often WatchCursor has asked (tests). */
	int32 NumCursorQueriesAsked();
	/** Tests: the pointer's place the desk watches, in place of Slate's cursor (unset: Slate's). */
	void SetPointerForTests(TOptional<FIntPoint> DeskPx);
}

/**
 * The layer order (gvbz, 2026-11-24). A ConfirmWindow and its backdrop are above everything: the modal layer is at viewport
 * order 5000, above the plugin windows (1500), the Plugin Manager (1600) and the macro editor (2000). The other new windows and the
 * plugin windows share one order, the one pressed last in front: a press on a new window moves the new windows' layer in front of
 * the plugin windows and the Plugin Manager (1600, after them), a press on a plugin window or the Plugin Manager moves it back
 * behind them (1499). Inside each layer the window pressed is raised. No line in Thwargle's files: the layer's slot in the
 * viewport's overlay is moved.
 */
namespace PersonalUILayerOrder
{
	inline constexpr int32 BackZOrder = 1499;
	inline constexpr int32 FrontZOrder = 1600;
	inline constexpr int32 ModalZOrder = 5000;

	enum class EFront : uint8
	{
		None,
		NewWindows,
		PluginWindows,
	};

	/** What a press on a hit-test path (root to leaf) brings in front: a frame window's tag, or a plugin desktop (SACEPluginDesktop). */
	EFront Classify(const FWidgetPath& Path);
	EFront ClassifyWidgets(TConstArrayView<const SWidget*> Widgets);
	/** The same from each widget's tag and type. */
	EFront ClassifyNames(TConstArrayView<TPair<FName, FName>> TagsAndTypes);

	/** Moves a child of an SOverlay (a viewport layer) to an order, in front of every other child with that order. */
	bool MoveToZOrder(const TSharedRef<SWidget>& Child, int32 ZOrder);
	/** Its order in its SOverlay, or INDEX_NONE. */
	int32 GetZOrder(const TSharedRef<SWidget>& Child);
	/** Its place among its SOverlay's children (painted in that order), or INDEX_NONE. */
	int32 GetPaintIndex(const TSharedRef<SWidget>& Child);

	/** The new windows' layer (set by the new interface's subsystem). */
	void SetWindowLayer(const TSharedPtr<SWidget>& Layer);
	void BringNewWindowsToFront();
	void SendNewWindowsBack();
	bool AreNewWindowsInFront();
	/** A press at a point (desktop pixels), from the new interface's input processor. */
	void OnPress(FVector2D Absolute);
}
