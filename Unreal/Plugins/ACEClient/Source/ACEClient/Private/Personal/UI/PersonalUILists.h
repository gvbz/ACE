#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SPanel.h"

class SVerticalBox;

/**
 * New interface, stage B2: scrollbars, the scroll box and list rows. The texts of these and the other B2 controls that are not
 * in the theme's text table (tab labels, headings, tooltip text, stack counts) use the fonts below.
 */
namespace PersonalUIFonts
{
	struct FSpec
	{
		bool bBold = false;
		float Css = float(PersonalUISizes::TextCss);
		float LineCss = float(PersonalUISizes::TextLineCss);
		/** Letter spacing in em. */
		float SpacingEm = 0.f;
	};

	/** Tab labels and headings: Bold 18/20, 0.04em. */
	FSpec Section();
	/** A tooltip's title (a tooltip with lines under it): Bold, the tooltip lines' size (13/19), 0.03em. It was 16/21 until 2026-12-01. */
	FSpec TipTitle();
	/** A tooltip's lines: Regular 13/19. */
	FSpec Small();
	/** A slot's stack count: Bold 12/13. */
	FSpec Count();
	/** Body text: Regular, the text size (PersonalUISizes::TextCss, 15/21), 0.015em. */
	FSpec Body();

	/** The theme's font for a spec (Slate units inside a piece's scaler: css * 0.75). */
	FSlateFontInfo Font(const FSpec& Spec);
	int32 LineHeightPx(const FSpec& Spec, int32 Step);
	/** The text's top in a box BoxH pixels high, its line box centered and the glyphs half-leaded in it as CSS places them. */
	int32 LineTopPx(int32 BoxH, const FSpec& Spec, int32 Step);
	/** The text's width as CSS lays it out (see PersonalUIText::CssWidthPx). */
	int32 WidthPx(const FString& Text, const FSpec& Spec, int32 Step);
}

class SPersonalUIScrollbar;

/** A scrollbar's arrow block (scroll_cap_*, scroll_chain_cap_*, hscroll_cap_*, hscroll_chain_cap_*): steps on release over it. */
class SPersonalUIScrollCap : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIScrollCap) : _bChain(false), _bHorizontal(false), _bEnd(false) {}
		SLATE_ARGUMENT(bool, bChain)
		SLATE_ARGUMENT(bool, bHorizontal)
		/** The down or right arrow. */
		SLATE_ARGUMENT(bool, bEnd)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	static FName PieceName(bool bChain, bool bHorizontal, bool bEnd, EPersonalUIPressLook Look);
	FName GetPieceName() const;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool bChain = false;
	bool bHorizontal = false;
	bool bEnd = false;
};

/** A scrollbar's handle (scroll_thumb_*, ...; the standard one with scroll_thumb_ridges centered on it). Held while dragging. */
class SPersonalUIScrollThumb : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIScrollThumb) {}
		SLATE_ARGUMENT(TWeakPtr<SPersonalUIScrollbar>, Owner)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** Held while dragging, also with the cursor off the handle; hover over it. */
	EPersonalUIPressLook GetThumbLook() const;
	static FName PieceName(bool bChain, bool bHorizontal, EPersonalUIPressLook Look);
	FName GetPieceName() const;

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TWeakPtr<SPersonalUIScrollbar> Owner;
	/** The press point along the bar (desktop pixels) and the handle's start then. */
	float DragStartAbs = 0.f;
	int32 DragStartThumb = 0;
};

/**
 * A scrollbar, standard or chain, standing or lying down: the track (standard: scroll_track stretched; chain: the chain tile
 * repeated), the two arrow blocks and the handle, each in its three looks. The arrows step on release, a press on the track
 * pages toward it, the handle drags; the wheel over it steps. It shows Offset of ContentSize with ViewSize in view (any unit:
 * the scroll box uses pixels) and reports the user's changes. Marked for the wheel while there is something to scroll; with nothing
 * to scroll it is not drawn at all (IsDrawn).
 */
class SPersonalUIScrollbar : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIScrollbar)
		: _bChain(false)
		, _bHorizontal(false)
		, _Offset(0.f)
		, _ViewSize(1.f)
		, _ContentSize(1.f)
		, _StepSize(1.f)
		, _bAlways(false)
		{}
		SLATE_ARGUMENT(bool, bChain)
		SLATE_ARGUMENT(bool, bHorizontal)
		/** Unbound: the bar keeps it. */
		SLATE_ATTRIBUTE(float, Offset)
		SLATE_ATTRIBUTE(float, ViewSize)
		SLATE_ATTRIBUTE(float, ContentSize)
		/** One arrow click or wheel notch. */
		SLATE_ARGUMENT(float, StepSize)
		/** Pictures: the arrows and handle in this look. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** Pictures: the handle at this start and length (css px along the track), as the palette's board draws it. */
		SLATE_ARGUMENT(TOptional<FVector2D>, ForceThumbCss)
		/** Long check fixes (plan 46; the examine window's inscription): always drawn; with nothing to scroll the handle fills the track. */
		SLATE_ARGUMENT(bool, bAlways)
		/** The new offset after an arrow, a page, a drag or the wheel. */
		SLATE_EVENT(FOnPersonalUIValue, OnScrolled)
	SLATE_END_ARGS()

	SPersonalUIScrollbar();
	void Construct(const FArguments& InArgs);

	bool IsChain() const { return bChain; }
	bool IsHorizontal() const { return bHorizontal; }
	float GetOffset() const;
	float GetViewSize() const { return FMath::Max(0.f, ViewAttribute.Get()); }
	float GetContentSize() const { return FMath::Max(0.f, ContentAttribute.Get()); }
	float MaxOffset() const { return FMath::Max(0.f, GetContentSize() - GetViewSize()); }
	bool IsNeeded() const { return MaxOffset() > 0.f; }
	/**
	 * 2026-11-30 (gvbz, audit; every window): with nothing to scroll no part of the bar is drawn (no track, arrow blocks or handle) and it
	 * takes no press. A picture's forced handle (the palette's board) is always drawn.
	 */
	bool IsDrawn() const { return IsNeeded() || ForceThumbCss.IsSet() || bAlways; }
	bool IsAlways() const { return bAlways; }

	/** Moves to an offset within range and reports it when it changed. */
	void ScrollTo(float NewOffset);
	void StepBy(int32 Steps);
	/** One view toward Direction (-1 or 1). */
	void Page(int32 Direction);
	/** The handle's start and length in pixels along a track TrackPx long. */
	FIntPoint ThumbPx(int32 TrackPx) const;
	/** The bar's thickness and arrow block in pixels at the active step. */
	static int32 ThicknessPx();
	/** The handle dragged to start at TrackPos pixels along the track. */
	void DragThumbTo(float TrackPos);
	/** Tests: a press on the track at a point along the bar, in pixels from its start. */
	void PressTrackAt(float AlongPx);

	TSharedPtr<SPersonalUIScrollCap> GetStartCap() const { return StartCap; }
	TSharedPtr<SPersonalUIScrollCap> GetEndCap() const { return EndCap; }
	TSharedPtr<SPersonalUIScrollThumb> GetThumb() const { return Thumb; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	friend class SPersonalUIScrollThumb;
	/** The bar's length in pixels (last arranged). */
	int32 LengthPx() const { return LastLengthPx; }

	TSlotlessChildren<SWidget> Children;
	bool bChain = false;
	bool bHorizontal = false;
	TAttribute<float> OffsetAttribute;
	TAttribute<float> ViewAttribute;
	TAttribute<float> ContentAttribute;
	float OwnOffset = 0.f;
	float StepSize = 1.f;
	TOptional<FVector2D> ForceThumbCss;
	bool bAlways = false;
	FOnPersonalUIValue OnScrolled;
	TSharedPtr<SPersonalUIScrollCap> StartCap;
	TSharedPtr<SPersonalUIScrollCap> EndCap;
	TSharedPtr<SPersonalUIScrollThumb> Thumb;
	mutable int32 LastLengthPx = 0;
};

/** The scroll box's content area: its one child at the scroll offset, clipped to the area. */
class SPersonalUIScrollArea : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIScrollArea) {}
		SLATE_ATTRIBUTE(float, OffsetPx)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	SPersonalUIScrollArea();
	void Construct(const FArguments& InArgs);
	/** The child's height in pixels. */
	int32 ContentPx() const;

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }

private:
	TSlotlessChildren<SWidget> Children;
	TAttribute<float> OffsetPx;
};

/**
 * The scroll box: the list box (list_box) around its content, and a standard (or chain) scrollbar inside on the right while the
 * content does not fit. The wheel over it scrolls it (by StepCss per notch) and does not zoom the camera.
 */
class SPersonalUIScrollBox : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIScrollBox)
		: _WidthCss(300)
		, _HeightCss(150)
		, _bChain(false)
		, _StepCss(32)
		, _bBare(false)
		, _bAlwaysBar(false)
		{}
		SLATE_ARGUMENT(int32, WidthCss)
		SLATE_ARGUMENT(int32, HeightCss)
		SLATE_ARGUMENT(bool, bChain)
		/** One wheel notch or arrow click: a list row. */
		SLATE_ARGUMENT(int32, StepCss)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_ARGUMENT(TOptional<FVector2D>, ForceThumbCss)
		/** Stage D4 (a pack window's slots): no list box drawn under the content; the bar and its lines as usual. */
		SLATE_ARGUMENT(bool, bBare)
		/** Long check fixes (plan 46): the bar always drawn (the handle fills the track with nothing to scroll); the content beside it. */
		SLATE_ARGUMENT(bool, bAlwaysBar)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	SPersonalUIScrollBox();
	void Construct(const FArguments& InArgs);

	float GetOffsetPx() const { return OffsetPx; }
	void SetOffsetPx(float InOffset);
	float MaxOffsetPx() const;
	bool IsNeeded() const { return MaxOffsetPx() > 0.f; }
	/** The content has its height (it is measured at the first layout pass after it was built). */
	bool IsMeasured() const;
	TSharedPtr<SPersonalUIScrollbar> GetBar() const { return Bar; }
	int32 ViewPx() const { return SizePx.Y; }
	/** Stage D3: a taller or shorter box (the Backpack window's bottom edge). */
	void SetViewHeightPx(int32 HeightPx);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool bBare = false;
	TSlotlessChildren<SWidget> Children;
	TSharedPtr<SPersonalUIScrollArea> Area;
	TSharedPtr<SPersonalUIScrollbar> Bar;
	FIntPoint SizePx = FIntPoint::ZeroValue;
	float OffsetPx = 0.f;
	int32 StepPx = 32;
};

/**
 * A list row (row_*): a banded stone bar with its gold line, the name and an optional end text (ink-muted) on the right. The
 * selected row is lit (row_selected) with gold-100 text; hover lightens it, held is the selected look darker with the text
 * 1 css px lower. A release over it selects it.
 */
class SPersonalUIListRow : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIListRow) : _WidthCss(0), _bSelected(false), _IconCss(0), _bAvailable(true), _LeadCss(0) {}
		SLATE_ARGUMENT(FText, Text)
		SLATE_ARGUMENT(FText, EndText)
		/** Automation build B: the end text's ink (unset: ink-muted); the Casting Items' Default in green. */
		SLATE_ARGUMENT(TOptional<FLinearColor>, EndInk)
		/** Automation build B: false draws the row not available (its text in ink-disabled, its icon faded); it can still be selected. */
		SLATE_ATTRIBUTE(bool, bAvailable)
		/** Stage F: when set (with an EndText), the end text follows this (the effects' time left counting down). */
		SLATE_ATTRIBUTE(FText, EndTextLive)
		/** 0: as wide as its slot. */
		SLATE_ARGUMENT(int32, WidthCss)
		SLATE_ATTRIBUTE(bool, bSelected)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		/** Stage E2: an icon before the text (IconCss square, space-3 before the text), centered on the row as the text; 0: none. */
		SLATE_ARGUMENT(int32, IconCss)
		SLATE_ATTRIBUTE(const FSlateBrush*, Icon)
		/** Plan 55 (the Nearby tab): css px left free before the icon and the text (a group's triangle); 0: none. */
		SLATE_ARGUMENT(int32, LeadCss)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	bool IsSelected() const { return bSelectedAttribute.Get(); }
	bool IsAvailable() const { return bAvailableAttribute.Get(true); }
	/** Stage E2: the icon's box and the text (null without an icon). */
	TSharedPtr<SWidget> GetIconBox() const { return IconBox; }
	TSharedPtr<SWidget> GetTextBox() const { return TextBox; }
	/** Stage E4: the end text (null without one). */
	TSharedPtr<SWidget> GetEndBox() const { return EndBox; }
	static FName PieceName(bool bSelected, EPersonalUIPressLook Look);
	/** The inside its text is centered in, from the row's top: the row its piece covers (its gold line included). */
	static PersonalUIFrame::FSpan InsidePx(int32 Step);
	FName GetPieceName() const;
	bool IsTextLowered() const { return GetLook() == EPersonalUIPressLook::Held; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<bool> bSelectedAttribute;
	TAttribute<bool> bAvailableAttribute;
	TSharedPtr<SWidget> IconBox;
	TSharedPtr<SWidget> TextBox;
	TSharedPtr<SWidget> EndBox;
};

/** One entry of a list: the name and an optional end text. */
struct FPersonalUIListItem
{
	FString Text;
	FString End;
};

/** A list of rows with one selected: a release over a row selects it. */
class SPersonalUIList : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIList) : _Selected(INDEX_NONE) {}
		SLATE_ARGUMENT(TArray<FPersonalUIListItem>, Items)
		SLATE_ARGUMENT(int32, Selected)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FOnPersonalUIIndex, OnSelectionChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	int32 GetSelected() const { return Selected; }
	const TArray<TSharedPtr<SPersonalUIListRow>>& GetRows() const { return Rows; }

private:
	int32 Selected = INDEX_NONE;
	FOnPersonalUIIndex OnSelectionChanged;
	TArray<TSharedPtr<SPersonalUIListRow>> Rows;
};
