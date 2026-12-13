#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Children.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SPanel.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUIPress.h"

class SBox;
class STextBlock;
class FWidgetPath;

/** New interface: drawing helpers shared by the pieces. */
namespace PersonalUIPaint
{
	/** A rectangle in physical pixels from the widget's top left, painted at scale 1 so a texture pixel is one screen pixel. */
	FPaintGeometry Px(const FGeometry& Geometry, float X, float Y, float W, float H);
	/** The widget's size in whole physical pixels. */
	FIntPoint SizePx(const FGeometry& Geometry);
	/**
	 * The palette's thin-line, #907854 (the main frame's color; gvbz, 2026-11-26): every thin 1 css px line drawn in code, as the
	 * pinned main menu window's line and a scroll box's lines at its scrollbar. gold-700 stays in the bevels of the bakes.
	 */
	FLinearColor ThinLine();
}

/**
 * Over a piece of the new interface the world shows no hover tooltip or hover highlight and takes no click. The world's check
 * (AACEPlayerController::IsMouseOverBlockingUI) stops at a Visible SBorder under the cursor, as it does for the retail HUD chrome
 * and the plugin windows' frames; the pieces' own widget types are not on its list. So each piece holds its content in a blocker.
 */
namespace PersonalUIHit
{
	inline constexpr const TCHAR* BlockerTag = TEXT("PersonalUIBlocker");
	/** The content in a Visible SBorder that draws nothing and adds no padding, over the piece's whole area. */
	TSharedRef<SWidget> Blocker(const TSharedRef<SWidget>& Content);
	/** A hit-test path (as LocateWindowUnderMouse gives it) runs through a piece's blocker: the point is over a new-interface piece. */
	bool IsOverPiece(const FWidgetPath& Path);
	/** Slate's hit-test path at a point in desktop pixels, over the interactive top-level windows, runs through a blocker. */
	bool IsCursorOverPiece(FVector2D Absolute);
}

enum class EPersonalUIButtonColor : uint8
{
	Red,
	Grey,
	Menu,
};

enum class EPersonalUIButtonState : uint8
{
	Ready,
	Hover,
	Pressed,
	Disabled,
	/** Waiting for an entry field beside it: looks as Disabled and cannot be clicked. */
	Waiting,
};

/**
 * The palette's button: red, grey or blue (menu), standard or low-profile. The face is the baked texture for the state
 * (drawn out to its pad); the label is text on top, moved down 2 css px while pressed. Width: the minimum width, or the label
 * with the side padding and frame when longer; height: control-h. Hover, held and release as every piece (SPersonalUIPressable).
 */
class SPersonalUIButton : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIButton)
		: _Color(EPersonalUIButtonColor::Red)
		, _bLow(false)
		, _bCssWidth(false)
		, _FixedWidthPx(0)
		, _bWaiting(false)
		{}
		SLATE_ARGUMENT(FText, Text)
		SLATE_ARGUMENT(EPersonalUIButtonColor, Color)
		SLATE_ARGUMENT(bool, bLow)
		/** Stage E3: the width as CSS lays it out (the label's fractional advances and letter spacing, the padding and the frame), not Slate's measure. */
		SLATE_ARGUMENT(bool, bCssWidth)
		/** Stage E4: a button as wide as its place (a column's width, a third of it), in pixels; 0: its label's width. */
		SLATE_ARGUMENT(int32, FixedWidthPx)
		SLATE_ATTRIBUTE(bool, bWaiting)
		/** Pictures: draw this state whatever the mouse does. */
		SLATE_ARGUMENT(TOptional<EPersonalUIButtonState>, ForceState)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	EPersonalUIButtonState GetState() const;
	/** The baked texture for a color, size and state. */
	static FName BrushName(EPersonalUIButtonColor Color, bool bLow, EPersonalUIButtonState State);
	/** The inside its label is centered in: inside the frame as the bake draws it, from the button's top. */
	static PersonalUIFrame::FSpan InsidePx(EPersonalUIButtonColor Color, bool bLow, int32 Step);
	/** The button's width in pixels for a label at the active step. */
	static int32 WidthPx(const FText& Text, bool bLow);
	/** Stage E3: the width for a label as CSS lays it out, rounded once. */
	static int32 CssWidthPx(const FText& Text, bool bLow);
	int32 GetWidthPx() const { return Width; }
	const FText& GetText() const { return Text; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	virtual bool CanActNow() const override { return !bWaiting.Get(false); }

private:
	FText Text;
	EPersonalUIButtonColor Color = EPersonalUIButtonColor::Red;
	bool bLow = false;
	TAttribute<bool> bWaiting;
	TOptional<EPersonalUIButtonState> ForceState;
	int32 Width = 0;
};

enum class EPersonalUIWindowButton : uint8
{
	Close,
	Minimize,
	/** Stage C: off (winbtn_pin) or on (winbtn_pin_on, its green mark), from the button's bOn. */
	Pin,
};

/**
 * Close, minimize or pin, as the palette draws them: the baked image at 1:1 (winbtn_<kind>, _hover, _held). Hover, held and
 * release as every piece (SPersonalUIPressable).
 */
class SPersonalUIWindowButton : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIWindowButton)
		: _Kind(EPersonalUIWindowButton::Close)
		, _bOn(false)
		{}
		SLATE_ARGUMENT(EPersonalUIWindowButton, Kind)
		/** Pin: the window is pinned (the green mark). */
		SLATE_ATTRIBUTE(bool, bOn)
		/** Pictures: draw this look whatever the mouse does. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The baked texture for a kind and look (bOn: Pin's on look). */
	static FName BrushName(EPersonalUIWindowButton Kind, EPersonalUIPressLook Look, bool bOn = false);
	FName GetBrushName() const { return BrushName(Kind, GetLook(), bOn.Get(false)); }
	EPersonalUIWindowButton GetKind() const { return Kind; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	EPersonalUIWindowButton Kind = EPersonalUIWindowButton::Close;
	TAttribute<bool> bOn;
};

/** Where a window's title text goes, in pixels from the title bar's left edge. */
struct FPersonalUITitlePlace
{
	int32 X = 0;
	int32 W = 0;
	/** Too long for the room: cut with an ellipsis. */
	bool bCut = false;
};

/**
 * The window look, in the theme's six layers (bottom to top): shadow; ground (GroundColor); stone and grain tiles; on the body only,
 * clouding and the body fade; the title bar; the frame (full or thin) over everything. An optional title bar has the title
 * centered on the window and the window buttons at the right: Pin (where the window has one), then Close (and the minimize
 * look of stage B). Stage C: with bChromeHidden (a pinned window), only the content is drawn and takes clicks, in the same place;
 * moving, resizing and saving are in SPersonalUIFrameWindow (PersonalUIWindowFrame.h). Stage D1: with bPinnedLine (the main
 * menu window) a pinned window is drawn as PaintPinned draws it, and that whole area takes the clicks.
 */
class SPersonalUIWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIWindow)
		: _bFullFrame(false)
		, _bClose(false)
		, _bMinimize(false)
		, _bPin(false)
		, _InsideWidthPx(0)
		, _BodyTopPx(0)
		, _bPinnedLine(false)
		, _bMainWindowOpacity(false)
		{}
		SLATE_ARGUMENT(bool, bFullFrame)
		/** Empty: no title bar. */
		SLATE_ARGUMENT(FText, Title)
		SLATE_ARGUMENT(bool, bClose)
		SLATE_ARGUMENT(bool, bMinimize)
		/** A Pin button left of Close; bPinned gives its on look. */
		SLATE_ARGUMENT(bool, bPin)
		SLATE_ATTRIBUTE(bool, bPinned)
		/** Pinned without Quick-show held: no shadow, frame, ground or title bar; the content alone, in the same place. */
		SLATE_ATTRIBUTE(bool, bChromeHidden)
		/** The width inside the frame in pixels; 0 sizes to the content. */
		SLATE_ARGUMENT(int32, InsideWidthPx)
		/** Stage D1: where the body (its clouding and fade) starts, in pixels below the title bar (under tab rows); 0 by default. */
		SLATE_ATTRIBUTE(int32, BodyTopPx)
		/** Stage D1: the top of each tab row's line, in pixels below the title bar; the line's ends are drawn over the frame's inner line. */
		SLATE_ATTRIBUTE(TArray<int32>, BandLinesPx)
		/**
		 * Stage D1, the main menu window: with the chrome hidden the window keeps a look of its own (PaintPinned: one thin line
		 * on its outer edge, from the row above the body down, the ground out to the line). The content keeps its own blockers.
		 */
		SLATE_ARGUMENT(bool, bPinnedLine)
		/** Stage E5: the background (ground, tiles, clouding, fade) at the Main Window Opacity setting; question windows stay solid. */
		SLATE_ARGUMENT(bool, bMainWindowOpacity)
		/** Pictures: draw the window buttons in this look whatever the mouse does. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceButtonLook)
		SLATE_EVENT(FSimpleDelegate, OnClose)
		SLATE_EVENT(FSimpleDelegate, OnMinimize)
		SLATE_EVENT(FSimpleDelegate, OnPin)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	TSharedPtr<SWidget> GetTitleBar() const { return TitleBar; }
	TSharedPtr<SWidget> GetTitleBox() const { return TitleBox; }
	TSharedPtr<STextBlock> GetTitleText() const { return TitleText; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SPersonalUIWindowButton> GetMinimizeButton() const { return MinimizeButton; }
	TSharedPtr<SPersonalUIWindowButton> GetPinButton() const { return PinButton; }
	/** The content's place: inside the frame, below the title bar. */
	TSharedPtr<SWidget> GetBody() const { return Body; }
	bool IsChromeHidden() const { return bChromeHidden.Get(false); }
	/** Stage E5: the background's share now (Main Window Opacity for the main menu window; 1 for the others). */
	float BackgroundAlpha() const;

	/**
	 * Layers 1 to 5 of a window SizePx large (shadow, ground, stone and grain, the body's clouding and fade, the title bar
	 * TitlePx high; 0 for none), from LayerId on. Returns the first free layer.
	 * Run 2 (2026-11-29): the ground, stone and grain run over the whole inside, the tab rows included; the body has an even black
	 * at 45% over its clouding; the fade starts at the inside's top: over the section row (SectionRowPx high, from the title bar's
	 * foot; 0 when there are no rows) black from 100% to 94.4%, over the page row (the rest above BodyTopPx) from 94.4% to 90%,
	 * then the body's fade from 90% (94.4% with no page row, 100% with no rows). BackgroundAlpha multiplies every layer but the
	 * shadow and the title bar.
	 */
	static int32 PaintUnder(FSlateWindowElementList& Out, int32 LayerId, const FGeometry& Geometry, FIntPoint SizePx, bool bFullFrame, int32 TitlePx, int32 Step,
		int32 BodyTopPx = 0, float BackgroundAlpha = 1.f, int32 SectionRowPx = 0);
	/** Run 2: the even black over the body's clouding (45%). */
	static constexpr float BodyBlack = .45f;
	/** Run 2: the fade over the tab rows: the section row's top, its foot (the page row's top) and the page row's foot. */
	static constexpr float RowFadeTop = 1.f;
	static constexpr float RowFadeMid = .944f;
	static constexpr float RowFadeFoot = .9f;
	/** Run 2: the fade's share at the body's top, for a window with both rows, only the section row, or no rows. */
	static float BodyFadeTop(int32 BodyTopPx, int32 SectionRowPx);
	/** Layer 6: the frame over everything. */
	static void PaintFrame(FSlateWindowElementList& Out, int32 LayerId, const FGeometry& Geometry, FIntPoint SizePx, bool bFullFrame);
	/**
	 * The ends of tab row lines carried over the frame's dark inner line (.ac-panel .ac-tabs::before): 2 css px of the line at each
	 * end of each row, darkened as the window's edge shading darkens the line beside them. LinesY: each line's top in pixels from
	 * the window's top.
	 */
	static void PaintBandCaps(FSlateWindowElementList& Out, int32 LayerId, const FGeometry& Geometry, FIntPoint SizePx, bool bFullFrame, TConstArrayView<int32> LinesY, int32 Step);
	/**
	 * The pinned main menu window (.ac-panel--pinned, 2026-11-26), in a window SizePx large: one line of 1 css px in thin-line
	 * on the window's outermost pixels at the left, right and bottom and on the row above the body at the top, with 1 css px
	 * black (.85) outside it, outside the window; the corners cut as the palette's small radius cuts them. Inside the line the
	 * ground, stone and grain, tiled from the line's inside top left. The body's clouding and fade stay where they are when not
	 * pinned and run out to the line: at the left and right the clouding tile continues and each row has the fade of the body's
	 * row beside it; the room under the body is black, the fade's end. Returns the first free layer.
	 * 2026-11-30 (gvbz: the ground does not move while pinned): the body's fade starts at the share it has when not pinned (BodyFadeTop:
	 * 90% under two tab rows, SectionRowPx the section row's height as PaintUnder takes it), not at 100%.
	 */
	static int32 PaintPinned(FSlateWindowElementList& Out, int32 LayerId, const FGeometry& Geometry, FIntPoint SizePx, bool bFullFrame, int32 TitlePx, int32 Step,
		int32 BodyTopPx, float BackgroundAlpha = 1.f, int32 SectionRowPx = 0);
	/** The pinned line's width: 1 css px. */
	static int32 PinnedLinePx(int32 Step);

	/**
	 * The window ground under the stone: the Background Color setting (stage E5, PersonalUIInterfaceLook), Umber #19140e by default.
	 */
	static FLinearColor GroundColor();

	/** The body fade's stops (position in pixels from the body's top, alpha), clipped to the body's height as CSS draws them. */
	static TArray<TPair<float, float>> BodyFade(int32 BodyHeightPx, int32 Step, float TopAlpha = 1.f);

	/** The inside the title is centered in, from the title bar's top: from the frame's inner edge to the title line, as drawn. */
	static PersonalUIFrame::FSpan TitleInsidePx(bool bFullFrame, int32 Step);

	/**
	 * The title's place across a title bar BarW pixels wide: its middle (MiddlePx from the text's left edge, the middle of its
	 * glyphs; TextW / 2 when negative) on the bar's middle, so on the window's, rounded to a whole pixel; moved left just
	 * enough to keep RightPx clear at the right (the window buttons and the side padding); from LeftPx and cut to the room
	 * between LeftPx and RightPx when it is still too long.
	 */
	static FPersonalUITitlePlace PlaceTitle(int32 BarW, int32 TextW, int32 LeftPx, int32 RightPx, float MiddlePx = -1.f);

private:
	bool bFull = false;
	bool bTitle = false;
	bool bPinnedLine = false;
	bool bMainWindowOpacity = false;
	int32 FramePx = 0;
	int32 TitlePx = 0;
	int32 Step = 100;
	TSharedPtr<SWidget> TitleBar;
	TSharedPtr<SWidget> TitleBox;
	TSharedPtr<STextBlock> TitleText;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SPersonalUIWindowButton> MinimizeButton;
	TSharedPtr<SPersonalUIWindowButton> PinButton;
	TSharedPtr<SWidget> Body;
	TAttribute<bool> bChromeHidden;
	TAttribute<int32> BodyTopPx;
	TAttribute<TArray<int32>> BandLinesPx;
};

/**
 * The title line inside a window's title box: places its one child (the title text) with SPersonalUIWindow::PlaceTitle on
 * whole physical pixels, centering the glyphs themselves: the first glyph's left bearing and the last glyph's right bearing
 * differ, so the glyphs are not centered in the text's box. The Bar*Px arguments are the box's distances from the title bar's
 * edges; the Clear*Px arguments are the room kept clear at the title bar's edges.
 */
class SPersonalUITitleLine : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUITitleLine)
		: _BarLeftPx(0)
		, _BarRightPx(0)
		, _ClearLeftPx(0)
		, _ClearRightPx(0)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(int32, BarLeftPx)
		SLATE_ARGUMENT(int32, BarRightPx)
		SLATE_ARGUMENT(int32, ClearLeftPx)
		SLATE_ARGUMENT(int32, ClearRightPx)
		/** The child's text and font, for the glyphs' middle. */
		SLATE_ARGUMENT(FString, Text)
		SLATE_ARGUMENT(FSlateFontInfo, Font)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;

	/** The middle of a text's glyphs from its left edge, in pixels at a scale; negative when it cannot be measured. */
	static float GlyphMiddlePx(const FString& Text, const FSlateFontInfo& Font, float Scale);

private:
	FString Text;
	FSlateFontInfo Font;
	int32 BarLeftPx = 0;
	int32 BarRightPx = 0;
	int32 ClearLeftPx = 0;
	int32 ClearRightPx = 0;
};

/** One child, centered on whole physical pixels (floor of the half difference). */
class SPersonalUISnapCenter : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISnapCenter)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
};
