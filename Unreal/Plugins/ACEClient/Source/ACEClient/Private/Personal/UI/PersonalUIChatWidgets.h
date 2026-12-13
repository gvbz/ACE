#pragma once

#include "CoreMinimal.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SPanel.h"

class SPersonalUIButton;
class SPersonalUIPopupAnchor;
class SPersonalUIScrollbar;
class SPersonalUIWindowButton;
class STextBlock;
struct FSlateFontInfo;

/**
 * New interface, own chat windows: the chat windows' widgets (PersonalUIChat.h). One set for the five windows; a window number (0 the
 * main window, 1 to 4 the chat windows) says which pieces a body has.
 * Layout, in css px at 100% (whole pixels at each step by the size table):
 * - The frame outside the box: the thin line and the dark edge, 1 css px each (the standard's thin line; no stone, no head).
 * - The input row at the bottom, 32 high, 2 from the frame and 2 between its pieces: the Chat box (as wide as its caption and arrow), the
 *   input (filling the row), Send (the standard red button).
 * - The log above it, 2 over the row: the rows 4 in from the left and right and 2 from the top; the chain scrollbar at its right with the
 *   thin line beside it, only while there is something to scroll; the expand button (the 24 css px window button) at its top right,
 *   Minimize (build 2; the same button with the minimize sign) at its left with the window buttons' gap, and the jump-to-newest button
 *   at its bottom right, all left of the scrollbar.
 * - A chat window (1 to 4), build 2: a title bar across the top inside the frame, 24 high, with the title Chat Window: <n> in the pack
 *   window name's text (16/21 bold) centered both ways and Close (the 24 css px window button) flush in the top right corner against the
 *   frame; under the bar the frame's 1 px line from frame to frame, no band. No Chat box, no expand button. The input row is the input
 *   and Send; with Hide Chat Window Inputs on there is no input row and the log and the scrollbar run down to the frame.
 * The rows are his UACERetailTextBlock, drawn one font pixel to one screen pixel at every Interface Scale step: their bitmap scale is
 * 1 / the layout scale, they sit on whole pixels, and their size follows Chat Font Size only.
 * Every piece's place is worked out in the arrange of the frame being drawn, from the window's size then.
 */
namespace PersonalUIChatWidgets
{
	/** The frame outside the box at a step: the thin line and the dark edge. */
	int32 FramePx(int32 Step);
	/** The plain dark ground (no stone); it alone fades with his chat opacity. */
	FLinearColor GroundColor();
	/** The gold of the Chat box's arrow and the jump button's arrow (gold-300); the window buttons' baked signs have it too. */
	FLinearColor ArrowColor();
	/** The minimized frame's sign while new text arrived (#3CC850). */
	FLinearColor LitColor();
	/** One wheel notch, pixels (his 28). */
	inline constexpr float WheelPx = 28.f;
	/** The smallest inside (inside the frame), css px: the input row with a short input, and about three lines of log. */
	inline constexpr float MinInsideWCss = 260.f;
	inline constexpr float MinInsideHCss = 96.f;
	/** A chat window's title bar, css px; the frame's line under it is 1 more. */
	inline constexpr float TitleBarCss = 24.f;
	/** The smallest inside's height of a window: the main window's rule, and for a chat window its title bar and line on top of it. */
	inline constexpr float MinInsideHCssOf(int32 Window) { return Window == 0 ? MinInsideHCss : MinInsideHCss + TitleBarCss + 1.f; }
	/** A chat window's title: always Chat Window: <n> (a title set with @title is stored by him and not shown). */
	FText TitleOf(int32 Window);
	/** The title's font: the pack window name's text, bold 16/21. */
	FSlateFontInfo TitleFont();

	struct FLayoutPx
	{
		/** The whole window, the frame included. */
		FIntPoint Size = FIntPoint::ZeroValue;
		/** Inside the frame (the ground). */
		FIntRect Box;
		/** The log's area, the scrollbar included. */
		FIntRect Log;
		/** Where the rows are (their wrap width is its width). */
		FIntRect Text;
		/** The scrollbar and the thin line left of it; empty without a bar. */
		FIntRect Bar;
		FIntRect BarLine;
		FIntRect Expand;
		/** The main window: Minimize, at the left of the expand button. */
		FIntRect Minimize;
		FIntRect Jump;
		FIntRect Target;
		FIntRect Input;
		FIntRect Send;
		/** A chat window (1 to 4): the title bar, the frame's line under it, the title's text box (its top placed) and Close; empty on the main window. */
		FIntRect TitleBar;
		FIntRect TitleLine;
		FIntRect Title;
		FIntRect Close;
	};
	/** The places of a window's pieces. bInput: the window has its input row (a chat window with Hide Chat Window Inputs on has none). */
	FLayoutPx Layout(int32 Step, FIntPoint SizePx, int32 TargetWidthPx, int32 SendWidthPx, bool bBar, int32 Window = 0, bool bInput = true);
}

/** The log: the rows one under the other at the scroll offset, on whole pixels, clipped to the log. The wheel scrolls it. */
class SPersonalUIChatLog : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChatLog) : _Window(0) {}
		SLATE_ARGUMENT(int32, Window)
	SLATE_END_ARGS()

	SPersonalUIChatLog() : Children(this) {}
	void Construct(const FArguments& InArgs);
	void AddRow(const TSharedRef<SWidget>& Row);
	void RemoveFirst(int32 Count);
	void ClearRows();
	int32 NumRows() const { return Children.Num(); }

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FChildren* GetChildren() override { return &Children; }
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	/**
	 * Fixes A: where a left press on the log is (the row and the character), before his row takes it (PersonalUIChat::LogPressed).
	 * Build 2: a right press on a row opens the copy menu and goes no further (PersonalUIChat::OpenRowMenu).
	 */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	/**
	 * Fix round B (2026-12-03): his selection across rows reads each row's stored geometry, which is that of the row's last paint, and a
	 * panel paints only the rows in view: a row that left the view kept an old place inside it, and a drag across rows then selected from
	 * such a row on. So in a frame in which the log's layout or its place on the screen changed, every arranged row gets its paint call,
	 * which stores its geometry; his paint draws nothing for a row outside the view. In a frame with no change only the rows in view are
	 * painted, as before.
	 */
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	/** Tests: how often every row was painted (a frame with a change), and how many rows outside the view the last such frame painted. */
	int32 AllRowsPaintsForTests() const { return AllRowsPaints; }
	int32 LastOutsideRowsForTests() const { return LastOutsideRows; }
	/** Tests: the paint of every row off (the log as it was before fix round B); on again with true. */
	static void SetPaintAllRowsForTests(bool bOn);

private:
	TSlotlessChildren<SWidget> Children;
	/** The chat window the log is of. */
	int32 Window = 0;
	/** Goes up when the rows change (one added, the first ones dropped, all cleared): the row at an index is another widget then. */
	uint32 RowsGeneration = 0;
	/** What the last paint saw (the rows, their places, the log's place on the screen), as one number. */
	mutable uint32 PaintedKey = 0;
	mutable int32 AllRowsPaints = 0;
	mutable int32 LastOutsideRows = 0;
};

/**
 * A 24 css px window button drawn from a baked piece (<piece>, _hover, _held) at 1:1, with an optional sign drawn on it in whole pixels:
 * a gold arrow pointing down (the jump button), or a bar in its upper half in a color of its own (the minimized frame's button: the
 * minimize sign's bar, 8 by 2 css px, 6 from the top).
 */
class SPersonalUIChatPieceButton : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChatPieceButton) : _bDownArrow(false), _bTopBar(false) {}
		SLATE_ARGUMENT(FString, Piece)
		SLATE_ARGUMENT(bool, bDownArrow)
		SLATE_ARGUMENT(bool, bTopBar)
		/** The bar's color (unset: the window buttons' sign color). */
		SLATE_ATTRIBUTE(FLinearColor, SignColor)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	FName GetPieceName() const;
	/** The bar's place on the button at a step (pixels from the button's top left; held: 1 css px lower), and its color now. */
	static FIntRect TopBarPx(int32 Step, FIntPoint ButtonPx);
	FLinearColor GetSignColor() const;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FName Names[3];
	bool bDownArrow = false;
	bool bTopBar = false;
	TAttribute<FLinearColor> SignColor;
};

/**
 * The Chat box: a box in the input's frame with the destination's short caption (the button text, on Send's line) and a small gold
 * arrow that points right. Hover: the caption in gold; held: the caption and the arrow 1 css px lower. A left click acts on release.
 * Build 2: so does a right click (the chat windows' list), released over the box.
 */
class SPersonalUIChatTarget : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChatTarget) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_EVENT(FSimpleDelegate, OnRightClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	/** The box's width for a caption at a step: 10 css px, the caption, 8, the arrow (6), 10. */
	static int32 WidthPx(const FString& Caption, int32 Step);
	/** The arrow's size at a step (6 across, 11 down at 100%; an odd height so its point is one pixel). */
	static FIntPoint ArrowPx(int32 Step);
	TSharedPtr<STextBlock> GetCaption() const { return Caption; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSharedPtr<STextBlock> Caption;
	FSimpleDelegate OnRightClicked;
	bool bRightDown = false;
};

/** The input's box: the standard text input's frame (input) around the chat entry, which fills it. A press on the box gives the entry the keyboard. */
class SPersonalUIChatInputBox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChatInputBox) {}
		SLATE_EVENT(FSimpleDelegate, OnPressed)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The entry's widget (null: none). */
	void SetEntry(const TSharedPtr<SWidget>& Entry);
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override
	{
		return FCursorReply::Cursor(EMouseCursor::TextEditBeam);
	}
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FSimpleDelegate OnPressed;
};

/** The window's pieces at their places for the size being drawn, the frame and the ground under them. */
class SPersonalUIChatBody : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChatBody)
		: _Window(0)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		/** 0 the main window (the Chat box, the expand button), 1 to 4 a chat window (the title bar, Close). */
		SLATE_ARGUMENT(int32, Window)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	SPersonalUIChatBody() : Children(this) {}
	void Construct(const FArguments& InArgs);

	int32 GetWindow() const { return Window; }
	TSharedPtr<STextBlock> GetTitle() const { return Title; }
	TSharedPtr<SPersonalUIWindowButton> GetClose() const { return Close; }
	TSharedPtr<SPersonalUIChatLog> GetLog() const { return Log; }
	TSharedPtr<SPersonalUIScrollbar> GetBar() const { return Bar; }
	TSharedPtr<SPersonalUIChatPieceButton> GetExpand() const { return Expand; }
	TSharedPtr<SPersonalUIChatPieceButton> GetMinimize() const { return Minimize; }
	TSharedPtr<SPersonalUIChatPieceButton> GetJump() const { return Jump; }
	TSharedPtr<SPersonalUIChatTarget> GetTarget() const { return Target; }
	TSharedPtr<SPersonalUIChatInputBox> GetInputBox() const { return InputBox; }
	TSharedPtr<SPersonalUIButton> GetSend() const { return Send; }

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSlotlessChildren<SWidget> Children;
	int32 Window = 0;
	TSharedPtr<SWidget> TitleBox;
	TSharedPtr<STextBlock> Title;
	TSharedPtr<SPersonalUIWindowButton> Close;
	TSharedPtr<SPersonalUIChatLog> Log;
	TSharedPtr<SPersonalUIScrollbar> Bar;
	TSharedPtr<SPersonalUIChatPieceButton> Expand;
	TSharedPtr<SPersonalUIChatPieceButton> Minimize;
	TSharedPtr<SPersonalUIChatPieceButton> Jump;
	TSharedPtr<SPersonalUIChatTarget> Target;
	TSharedPtr<SPersonalUIChatInputBox> InputBox;
	TSharedPtr<SPersonalUIButton> Send;
};

/**
 * Build 2: the small frame that stays while the chat windows are minimized (mock-up D): the thin line and the dark edge, the plain
 * ground at full opacity, and one 24 css px window button inside with 4 css px around it. The button brings the windows back; its sign
 * (the bar) is #3CC850 while new text arrived, else the window buttons' sign color. The frame takes every press on it.
 */
class SPersonalUIChatMinimized : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChatMinimized) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** The wiki window's small frame (2026-12-05): the button's click, in place of bringing the chat windows back; its sign is never lit. */
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	SPersonalUIChatMinimized() : Children(this) {}
	void Construct(const FArguments& InArgs);
	TSharedPtr<SPersonalUIChatPieceButton> GetButton() const { return Button; }
	/** The button's place in the frame at a step (pixels). */
	static FIntRect ButtonPx(int32 Step);

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FChildren* GetChildren() override { return &Children; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override
	{
		return FCursorReply::Cursor(EMouseCursor::Default);
	}
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSlotlessChildren<SWidget> Children;
	TSharedPtr<SPersonalUIChatPieceButton> Button;
};

/** A window's content: the body in a blocker, inside the anchor that shows its lists and menus over everything. */
class SPersonalUIChatWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChatWindow)
		: _Window(0)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(int32, Window)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	static TSharedPtr<SPersonalUIChatWindow> FindIn(const TSharedPtr<SWidget>& Content);
	TSharedPtr<SPersonalUIChatBody> GetBody() const { return Body; }
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }

private:
	TSharedPtr<SPersonalUIChatBody> Body;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
};
