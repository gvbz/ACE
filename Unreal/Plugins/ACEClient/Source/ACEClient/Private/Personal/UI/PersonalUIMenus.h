#pragma once

#include "CoreMinimal.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SPanel.h"

class STextBlock;
class SWindow;
class SPersonalUIGem;
class SPersonalUITooltip;

DECLARE_DELEGATE_OneParam(FOnPersonalUIPoint, FVector2D);

/**
 * New interface, stage B2: tabs, item slots, right-click menus, tooltips, rules and headings, and the anchor that shows a menu
 * or a tooltip over everything else.
 */

/**
 * Holds its content and at most one pop-up (a right-click menu or a tooltip) placed at a point on screen, kept inside the
 * game window, and painted over everything else in the window. A menu closes on Escape (before the window it is in) and on a
 * press outside it; a tooltip closes on any press.
 */
class SPersonalUIPopupAnchor : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIPopupAnchor)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	SPersonalUIPopupAnchor();
	virtual ~SPersonalUIPopupAnchor() override;
	void Construct(const FArguments& InArgs);

	/** Shows a pop-up with its top left at a point in desktop pixels (moved to stay on screen). bMenu: Escape and a press outside close it. */
	void Open(const TSharedRef<SWidget>& InPopup, FVector2D AbsoluteAt, bool bMenu, bool bFlip = true);
	void Close();
	bool IsOpen() const { return Popup.IsValid(); }
	bool IsMenuOpen() const { return Popup.IsValid() && bMenu; }
	TSharedPtr<SWidget> GetPopup() const { return Popup; }
	/** The point (desktop pixels) is on the open pop-up, a menu's submenus included. */
	bool IsOverPopup(FVector2D Absolute) const;
	/** Stage D3: moves the open pop-up's top left to another point (a piece that follows the pointer). */
	void MoveTo(FVector2D Absolute);

	/**
	 * Where a pop-up goes, in desktop pixels: at the point, or left of it and above it where there is no room; inside Bounds.
	 * Without bFlip it stays at the point and is only moved in as far as it must to stay inside Bounds (a tooltip beside the pointer).
	 */
	static FVector2D Place(FVector2D At, FVector2D Size, const FSlateRect& Bounds, bool bFlip = true);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual bool ComputeVolatility() const override { return SPanel::ComputeVolatility() || IsOpen(); }

private:
	TSlotlessChildren<SWidget> Children;
	TSharedPtr<SWidget> Content;
	TSharedPtr<SWidget> Popup;
	bool bMenu = false;
	bool bFlip = true;
	FVector2D AbsoluteAt = FVector2D::ZeroVector;
	FVector2D LocalPos = FVector2D::ZeroVector;
	TWeakPtr<SWindow> PopupWindow;
	int32 EscapeId = INDEX_NONE;
	bool bListening = false;
	mutable FSlateRect PopupAbsolute;
};

/**
 * A page tab or a section tab (tab_*, tab_section_*): the label in the section style, cut top corners. Only a tab that is not
 * selected has hover (a lighter face, gold text) and held (the black face, text 1 css px lower); it becomes selected on release.
 * The selected tab is 1 css px taller and covers the row's line.
 */
class SPersonalUITab : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUITab) : _bSection(false), _bSelected(false), _GroundAlpha(1.f) {}
		SLATE_ARGUMENT(FText, Text)
		SLATE_ARGUMENT(bool, bSection)
		SLATE_ATTRIBUTE(bool, bSelected)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		/** Settings fixes: Main Window Opacity in the main menu window, for the tint of a tab that is not selected; the frame and the label stay solid. */
		SLATE_ATTRIBUTE(float, GroundAlpha)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	bool IsSelected() const { return bSelectedAttribute.Get(); }
	static FName PieceName(bool bSection, bool bSelected, EPersonalUIPressLook Look);
	/** The label's box, from the tab's top: 4 css px inside the tab's top and foot as its bake draws them. */
	static PersonalUIFrame::FSpan InsidePx(bool bSection, int32 Step);
	FName GetPieceName() const;
	/** Run 2: the black over the ground on the face of a tab that is not selected (times Main Window Opacity). */
	static constexpr float UnselectedTint = .35f;
	bool IsTextLowered() const { return !IsSelected() && GetLook() == EPersonalUIPressLook::Held; }
	/** A tab's width in pixels for its label at the active step. */
	static int32 WidthPx(const FString& Text, bool bSection);
	/** The same, not rounded: the label's width and the span's margin and padding as CSS lays them out. */
	static float Width(const FString& Text, bool bSection);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	/** A selected tab has no hover or held and does nothing. */
	virtual bool CanActNow() const override { return !IsSelected(); }

private:
	bool bSection = false;
	TAttribute<bool> bSelectedAttribute;
	TAttribute<float> GroundAlpha;
};

/**
 * A row of page tabs or section tabs on black, with the band (tab_line) along its foot across the unselected tabs; the selected
 * tab is drawn over the band. A release on a tab selects it.
 */
class SPersonalUITabs : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUITabs)
		: _bSection(false)
		, _Selected(0)
		, _WidthCss(0)
		, _WidthPx(0)
		, _TopCss(-1)
		, _LeftCss(0)
		, _GroundAlpha(1.f)
		{}
		SLATE_ARGUMENT(bool, bSection)
		SLATE_ARGUMENT(TArray<FString>, Tabs)
		/** INDEX_NONE: none selected. */
		SLATE_ARGUMENT(int32, Selected)
		/** 0: as wide as its tabs. */
		SLATE_ARGUMENT(int32, WidthCss)
		/** Above 0: the row's width in pixels at the step, in place of WidthCss (a window whose inside is whole slots wide). */
		SLATE_ARGUMENT(int32, WidthPx)
		/** The gap above the tabs: -1 for the palette's (sections 8 css px, page tabs 2). */
		SLATE_ARGUMENT(int32, TopCss)
		SLATE_ARGUMENT(int32, LeftCss)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FOnPersonalUIIndex, OnSelectionChanged)
		/** Stage D1: when bound, a click on a tab calls this instead of selecting it; the owner selects (SetSelected). */
		SLATE_EVENT(FOnPersonalUIIndex, OnTabClicked)
		/**
		 * Settings fixes: the band's share (Main Window Opacity in the main menu window). Below 1 the black band and the tabs' faces
		 * fade as one layer (the band is not drawn under the tabs, PersonalUIFadePieces); the tabs' frames, the labels and the row's
		 * line stay solid, and the line is not drawn under the selected tab, which stays open to the page.
		 */
		SLATE_ATTRIBUTE(float, GroundAlpha)
	SLATE_END_ARGS()

	SPersonalUITabs();
	void Construct(const FArguments& InArgs);

	int32 GetSelected() const { return Selected; }
	void SetSelected(int32 Index);
	const TArray<TSharedPtr<SPersonalUITab>>& GetTabs() const { return TabWidgets; }

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSlotlessChildren<SWidget> Children;
	TArray<TSharedPtr<SPersonalUITab>> TabWidgets;
	/** Each tab's place and width in pixels: the tabs follow each other at the rounded sums of their CSS widths (stage D1), so
	 * rounding does not add up along the row. */
	TArray<int32> Lefts;
	TArray<int32> Widths;
	int32 Selected = 0;
	int32 WidthPx = 0;
	int32 TopPx = 0;
	int32 LeftPx = 0;
	TAttribute<float> GroundAlpha;
	FOnPersonalUIIndex OnSelectionChanged;
	FOnPersonalUIIndex OnTabClicked;
};

enum class EPersonalUISlotKind : uint8
{
	Empty,
	Filled,
	Equip,
};

/** A tooltip's line: a label and a value on the right; both empty for a hairline. */
struct FPersonalUITipLine
{
	FString Label;
	FString Value;
	static FPersonalUITipLine Hairline() { return FPersonalUITipLine(); }
	bool IsHairline() const { return Label.IsEmpty() && Value.IsEmpty(); }
};

/**
 * An item slot (slot_{empty,filled,equip}_*): the ground in its three looks with an icon on top (1 css px lower while held), a
 * stack count, and the outlines for selected, protected and drop target. A press that moves more than a few pixels becomes a
 * drag (only its start for now: OnDragStarted; the drop is stage D) and does not act on release. A right click reports its
 * point (OnRightClicked: a menu). Hovering it shows its tooltip after a short wait.
 */
class SPersonalUIItemSlot : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIItemSlot)
		: _Kind(EPersonalUISlotKind::Empty)
		, _Icon(nullptr)
		, _IconUnder(nullptr)
		, _Count(0)
		, _HoverItem(0)
		, _bSelected(false)
		, _bProtected(false)
		, _bDropTarget(false)
		{}
		SLATE_ARGUMENT(EPersonalUISlotKind, Kind)
		SLATE_ARGUMENT(const FSlateBrush*, Icon)
		/** Stage D2: drawn under the icon in the same place (an item's underlay for its type, as retail draws it). */
		SLATE_ARGUMENT(const FSlateBrush*, IconUnder)
		/** 0: no count. */
		SLATE_ARGUMENT(int32, Count)
		SLATE_ATTRIBUTE(bool, bSelected)
		/** After-merge build 1: the protection mark (mark_protected) at the icon's bottom left; it was the orange square (slot_protected). */
		SLATE_ATTRIBUTE(bool, bProtected)
		SLATE_ATTRIBUTE(bool, bDropTarget)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** The tooltip on hover; empty: none. */
		SLATE_ARGUMENT(FText, TooltipTitle)
		SLATE_ARGUMENT(TArray<FPersonalUITipLine>, TooltipLines)
		/** Plan 56: the item the slot shows (0: none). With Hover Descriptions on, its card opens in place of the tooltip. */
		SLATE_ARGUMENT(int32, HoverItem)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_EVENT(FSimpleDelegate, OnDragStarted)
		/** A right click released over it, at this point in desktop pixels. */
		SLATE_EVENT(FOnPersonalUIPoint, OnRightClicked)
		/** Stage D3: the left button pressed on it (before the release), at this point in desktop pixels. */
		SLATE_EVENT(FOnPersonalUIPoint, OnPressed)
		/** Stage D3: a double click on it (the second press); it starts no press. */
		SLATE_EVENT(FSimpleDelegate, OnDoubleClicked)
		/** Stage D3: the press became a drag, at the pointer's place in desktop pixels. */
		SLATE_EVENT(FOnPersonalUIPoint, OnDragBegun)
		/** Fix round B: while true a press does not become a drag: it stays a press, and its release on the slot is the click. */
		SLATE_ATTRIBUTE(bool, bNoDrag)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	static FName PieceName(EPersonalUISlotKind Kind, EPersonalUIPressLook Look);
	FName GetPieceName() const;
	/** The icon and count move down while held. */
	int32 GetContentOffsetPx() const;
	bool IsDragging() const { return bDragging; }
	/** The pixels a press must move to become a drag. */
	static int32 DragThresholdPx();
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	/** Opens its tooltip now at a point (tests and the hover wait). */
	void ShowTooltip(FVector2D AbsoluteAt);
	void SetOnRightClicked(const FOnPersonalUIPoint& In) { OnRightClicked = In; }
	/** Fix round B: the pointer came onto the slot. */
	void SetOnEntered(const FSimpleDelegate& In) { OnEntered = In; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	/** Stage D3: the outline it shows now (slot_selected, slot_drop), or none. After-merge build 1: slot_protected is drawn nowhere. */
	FName GetOutlineName() const;
	/** After-merge build 1: whether it shows the protection mark now. */
	bool IsMarkShown() const { return bProtected.Get(); }
	/**
	 * After-merge build 1: the protection mark's place in a slot of SlotPx at a step (pixels): mark_protected's size (12 css px), at the
	 * bottom left of the icon (inside the slot's 2 css px border), moved down by Down with the icon while held.
	 */
	static FIntRect MarkRectPx(FIntPoint SlotPx, int32 Step, int32 Down = 0);
	/** The tooltip's title (empty: the slot shows no tooltip). */
	const FText& GetTooltipTitle() const { return TooltipTitle; }
	/** The icon it draws (null: none). */
	const FSlateBrush* GetIcon() const { return Icon; }

private:
	void CloseTooltip();

	FOnPersonalUIPoint OnPressed;
	FSimpleDelegate OnDoubleClicked;
	FOnPersonalUIPoint OnDragBegun;
	TAttribute<bool> bNoDrag;
	FSimpleDelegate OnEntered;
	EPersonalUISlotKind Kind = EPersonalUISlotKind::Empty;
	const FSlateBrush* Icon = nullptr;
	const FSlateBrush* IconUnder = nullptr;
	TAttribute<bool> bSelected;
	TAttribute<bool> bProtected;
	TAttribute<bool> bDropTarget;
	FText TooltipTitle;
	TArray<FPersonalUITipLine> TooltipLines;
	int32 HoverItem = 0;
	FSimpleDelegate OnDragStarted;
	FOnPersonalUIPoint OnRightClicked;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<STextBlock> CountText;
	FVector2D PressAbs = FVector2D::ZeroVector;
	bool bDragging = false;
	bool bRightDown = false;
	double HoverSince = -1.0;
	FVector2D LastCursor = FVector2D::ZeroVector;
};

/** A right-click menu entry: its text, a submenu (its list opens to the right), and what it does. */
struct FPersonalUIMenuItem
{
	FString Text;
	TArray<FPersonalUIMenuItem> Sub;
	FSimpleDelegate OnPicked;
	/** Stage D3: false draws the row not available (ink-disabled, no hover or held look) and it does nothing. */
	bool bEnabled = true;
	/**
	 * After-merge build 4b: a row switched on and off (the essence slot's Autocast and Autofill Spirit). A menu with such a row moves every
	 * row's text right by CheckCss; a row that is on shows a check mark there, in its text's color.
	 */
	bool bCheckable = false;
	bool bChecked = false;
	/**
	 * Inventory sort (2026-12-05): a row of a choice (the Sort gem's menu). The palette's radio is drawn in front of the row's text,
	 * RadioCss wide in the row, filled when bChecked; every row's text starts after it.
	 */
	bool bRadio = false;
};

namespace PersonalUIMenuCheck
{
	/** The room for the check mark before the text, css px (the mark 10 wide, 6 after it). */
	inline constexpr float CheckCss = 16.f;
	inline constexpr float MarkCss = 10.f;
	bool AnyCheckable(const TArray<FPersonalUIMenuItem>& Items);
	/** Inventory sort: the radio's size in a row, the room before it and after it, css px (the approved mock-up: 18, 6, 7). */
	inline constexpr float RadioCss = 18.f;
	inline constexpr float RadioLeftCss = 6.f;
	inline constexpr float RadioGapCss = 7.f;
	bool AnyRadio(const TArray<FPersonalUIMenuItem>& Items);
	/** Where a row's text starts, css px from the row's left: 8, after the check mark's room, or after the radio. */
	float TextLeftCss(const TArray<FPersonalUIMenuItem>& Items);
}

class SPersonalUIMenu;

/** A row of a right-click menu (menu_row_*, menu_green_row_*; menu_arrow for a row with a submenu). Acts on release. */
class SPersonalUIMenuRow : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIMenuRow) : _Index(0) {}
		SLATE_ARGUMENT(TWeakPtr<SPersonalUIMenu>, Owner)
		SLATE_ARGUMENT(int32, Index)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	static FName PieceName(bool bGreen, EPersonalUIPressLook Look);
	/**
	 * The inside its text is centered in, from the row's top: stone rows below their black line (rows after the first) and
	 * inside the menu frame's lines as drawn (the first and last rows); green rows where their piece covers.
	 */
	static PersonalUIFrame::FSpan InsidePx(bool bGreen, int32 Row, int32 Rows, int32 Step);
	FName GetPieceName() const;
	/** Its look, with the hover look while its submenu is open. */
	EPersonalUIPressLook GetRowLook() const;
	bool HasSub() const;
	/** Stage D5 1d: its list opens to the left of the menu: the arrow is drawn mirrored in its own place (pointing left). */
	bool OpensLeft() const;
	/** The columns menu_arrow covers in a row W px wide, W - X to W - Y, at a step (read from its texture). */
	static FIntPoint ArrowColumnsFromRightPx(int32 Step);
	/** The submenu arrow's picture for a row RowH pixels high: the arrow whole at every step (FPersonalUIStyle::DrawnWhole). */
	static FPersonalUIStyle::FDrawn ArrowDrawn(int32 RowH);
	/** A stone row after the first: a 1 css px black line at its top. */
	bool HasLine() const;
	int32 GetIndex() const { return Index; }

	/** Stage D3: a row drawn not available. */
	bool IsRowEnabled() const;

	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	virtual bool CanActNow() const override { return IsRowEnabled(); }

private:
	TWeakPtr<SPersonalUIMenu> Owner;
	int32 Index = 0;
};

/**
 * A right-click menu, stone or green (menu_frame, menu_green_frame): one row per entry. A row acts on release and closes the
 * menu (OnClose); hovering a row with a submenu opens it to the right, level with that row.
 */
class SPersonalUIMenu : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIMenu)
		: _bGreen(false)
		, _MinWidthCss(150)
		{}
		SLATE_ARGUMENT(bool, bGreen)
		SLATE_ARGUMENT(TArray<FPersonalUIMenuItem>, Items)
		/** The content width at least (the palette: 150). */
		SLATE_ARGUMENT(int32, MinWidthCss)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** An entry was picked: the menu asks to be closed. */
		SLATE_EVENT(FSimpleDelegate, OnClose)
		/** A submenu's menu. */
		SLATE_ARGUMENT(TWeakPtr<SPersonalUIMenu>, Parent)
	SLATE_END_ARGS()

	SPersonalUIMenu();
	void Construct(const FArguments& InArgs);

	bool IsGreen() const { return bGreen; }
	/** After-merge build 4b: a row of this menu is switched on and off (every row's text then starts after the check mark's room). */
	bool HasCheckRows() const { return PersonalUIMenuCheck::AnyCheckable(Items); }
	/** Inventory sort: a row of this menu has a radio. */
	bool HasRadioRows() const { return PersonalUIMenuCheck::AnyRadio(Items); }
	const TArray<FPersonalUIMenuItem>& GetItems() const { return Items; }
	const TArray<TSharedPtr<SPersonalUIMenuRow>>& GetRows() const { return Rows; }
	TSharedPtr<SPersonalUIMenu> GetSub() const { return Sub; }
	int32 GetSubIndex() const { return SubIndex; }

	void OpenSub(int32 Index);
	void CloseSub();
	/** A row released over: a submenu row opens its submenu; any other runs its entry and closes the whole menu. */
	void Pick(int32 Index);
	bool IsOverSelf(FVector2D Absolute) const;
	/** The menu's size in pixels at the active step. */
	FIntPoint SizePx() const { return Size; }
	/** A menu's size in pixels for its entries (a submenu's before it is open). */
	static FIntPoint MeasurePx(const TArray<FPersonalUIMenuItem>& Items, bool bGreen, int32 MinWidthCss, int32 Step);
	/** Stage D5 1d: the row's list opens (or would open) to the left of this menu, as last arranged. */
	bool SubOpensLeft(int32 Index) const;
	/** A row's top in pixels from the menu's top. */
	int32 RowTopPx(int32 Index) const;
	/**
	 * Stage D5 1c: a submenu's place from the menu's top left (pixels): to the right, its first row level with the row that opened
	 * it; with no room to the right, to the left; then kept inside the screen's top and bottom (and sides). A menu that opened to the
	 * left of its own menu opens its submenus to the left too while they fit there (bPreferLeft). MenuAt and Screen are desktop pixels.
	 */
	static FIntPoint SubPlacePx(FIntPoint MenuAt, FIntPoint MenuSize, FIntPoint SubSize, int32 SubTop, const FSlateRect& Screen, bool bPreferLeft = false);
	/** This submenu was placed to the left of its menu. */
	bool IsPlacedLeft() const { return bPlacedLeft; }
	/** The screen a menu keeps its submenus inside (desktop pixels): the window's client area; tests set their own. */
	FSlateRect ScreenBounds() const;
	static void SetScreenForTests(TOptional<FSlateRect> Screen);
	/** Where the open submenu was placed last (pixels from this menu's top left; tests). */
	FIntPoint GetSubPlacePx() const { return SubPlace; }

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	friend class SPersonalUIMenuRow;
	TSharedPtr<SPersonalUIMenu> Root();

	TSlotlessChildren<SWidget> Children;
	bool bGreen = false;
	TArray<FPersonalUIMenuItem> Items;
	TArray<TSharedPtr<SPersonalUIMenuRow>> Rows;
	TOptional<EPersonalUIPressLook> RowForceLook;
	FSimpleDelegate OnClose;
	TWeakPtr<SPersonalUIMenu> Parent;
	TSharedPtr<SPersonalUIMenu> Sub;
	int32 SubIndex = INDEX_NONE;
	FIntPoint Size = FIntPoint::ZeroValue;
	int32 BorderPx = 0;
	int32 PadPx = 0;
	int32 GapPx = 0;
	int32 RowPx = 0;
	mutable FSlateRect MenuAbsolute;
	mutable FIntPoint SubPlace = FIntPoint::ZeroValue;
	mutable bool bPlacedLeft = false;
	mutable TArray<bool> RowOpensLeft;
	int32 MinWidthCss = 150;
	mutable TWeakPtr<SWindow> ScreenWindow;
};

/**
 * A tooltip (tooltip). Fixes before the merge (gvbz, 2026-12-01): one standard for every hover tooltip, the pack window's item tooltip:
 * the tooltip lines' text (13/19), 3 css px above and below and 9 at the sides inside the frame, the frame wrapped to the text.
 * - One line (bOneLine, or a title with no lines): a short plate as wide as its text, wrapped by words at 320 css px.
 * - A title with lines: the title (bold, gold) and the lines in the same size, a hairline between groups; as wide as its widest line.
 */
class SPersonalUITooltip : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUITooltip)
		: _WidthCss(250)
		, _bOneLine(false)
		, _bAtPointer(false)
		{
			_Visibility = EVisibility::HitTestInvisible;
		}
		SLATE_ARGUMENT(FText, Title)
		SLATE_ARGUMENT(TArray<FPersonalUITipLine>, Lines)
		/** Not used any more (the frame wraps the text); kept so callers stay as they are. */
		SLATE_ARGUMENT(int32, WidthCss)
		/** The one-line form: Title is its text. */
		SLATE_ARGUMENT(bool, bOneLine)
		/** After-merge build 1: the progress text at the pointer (Moving Items: 4 of 23). Every other tooltip is a hover tooltip. */
		SLATE_ARGUMENT(bool, bAtPointer)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	/** Whether it is drawn now: a hover tooltip is not while the progress text shows at the pointer. */
	bool IsDrawn() const;

private:
	bool bAtPointer = false;
};

/** After-merge build 1 (gvbz, 2026-12-01): the progress text and the hover tooltips use one place, so while it shows none of them does. */
namespace PersonalUITooltips
{
	void SetHoverHidden(bool bHidden);
	bool IsHoverHidden();
}

/** The gold rule (rule, 6 css px), with the red gem at its middle (rule_gem) once per page at most. */
class SPersonalUIRule : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIRule) : _bGem(false), _WidthCss(300) {}
		SLATE_ARGUMENT(bool, bGem)
		SLATE_ARGUMENT(int32, WidthCss)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool bGem = false;
	int32 WidthPx = 0;
};

/** The thin line pair (hairline, 2 css px) between rows and small groups. */
class SPersonalUIHairline : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIHairline) : _WidthCss(0) {}
		/** 0: as wide as its slot. */
		SLATE_ARGUMENT(int32, WidthCss)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	int32 WidthPx = 0;
};

/** A small gem on a heading's line: its symbol and whether it is a toggle that is on. */
struct FPersonalUIHeadingGem
{
	FString Symbol;
	bool bOn = false;
	/** Stage D3: when set, the gem's state comes from here (a toggle kept by its owner). */
	TAttribute<bool> On;
	/** Stage D3: when set, whether the gem is available (else the heading's bGemsEnabled). */
	TAttribute<bool> Enabled;
	/** Stage D3: a toggle gem's new state after a release over it. */
	FOnPersonalUIBool OnToggled;
	/** Inventory sort (2026-12-05): when set, the gem is a one-action gem (no toggle): this runs on a release over it. */
	FSimpleDelegate OnClicked;
	/**
	 * Inventory sort: when set, a right click on the gem runs this with the pointer's place (desktop pixels), also while the gem is
	 * drawn not available. A gem without it does with a right click what it did.
	 */
	FOnPersonalUIPoint OnRightClicked;
};

/**
 * Inventory sort (2026-12-05): around a gem that takes a right click (the Sort gem). The right button's press is taken before the
 * gem sees it (a gem takes every press, and a gem drawn not available takes none), and its release over the gem runs OnRightClicked.
 * The left button goes to the gem as before.
 */
class SPersonalUIGemRightClick : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIGemRightClick) {}
		SLATE_EVENT(FOnPersonalUIPoint, OnRightClicked)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	/** Tests and the console: a right click at the middle. */
	void RightClickForTests();

private:
	FOnPersonalUIPoint OnRightClicked;
	bool bRightDown = false;
};

/**
 * Stage D4: a piece that opens something on a right click (a pack's name: Rename Pack). The left button goes on to the pieces under
 * it (a heading's ground, a window's head row that moves the window).
 */
class SPersonalUIRightClickBox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIRightClickBox) {}
		SLATE_EVENT(FOnPersonalUIPoint, OnRightClicked)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	/** Tests: a right click at the middle. */
	void RightClickForTests();

private:
	FOnPersonalUIPoint OnRightClicked;
	bool bRightDown = false;
};

/**
 * A heading: the small gold diamond (heading_marker), the name in gold-100, and the line after it, which fades out to the right
 * (heading_line). With gems on the line, the line runs on under them as a hairline and 14 css px past the last one.
 */
class SPersonalUIHeading : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIHeading) : _WidthCss(300), _TailCss(-1), _bGemsEnabled(true) {}
		SLATE_ARGUMENT(FText, Text)
		SLATE_ARGUMENT(int32, WidthCss)
		SLATE_ARGUMENT(TArray<FPersonalUIHeadingGem>, Gems)
		/**
		 * Stage D2 (.ac-heading__tools--inset): the gems end this far before the heading's right end, and the line runs on after
		 * them as a tail that fades out. -1: the gems sit at the end with 14 css px of line after the last (stage B2).
		 */
		SLATE_ARGUMENT(int32, TailCss)
		/** Stage D2: false draws every gem not available (the disabled look); they show no hover or held look and do nothing. */
		SLATE_ARGUMENT(bool, bGemsEnabled)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** Stage D4 (Rename Pack): a piece in place of the name, NameWidthCss wide and as high as the heading; the line starts after it. */
		SLATE_ARGUMENT(TSharedPtr<SWidget>, NameWidget)
		SLATE_ARGUMENT(int32, NameWidthCss)
		/** Stage D4: a right click on the name (not on the rest of the heading). */
		SLATE_EVENT(FOnPersonalUIPoint, OnNameRightClicked)
	SLATE_END_ARGS()

	SPersonalUIHeading();
	/** The name's piece (the text, or the NameWidget). */
	TSharedPtr<SWidget> GetName() const { return Name; }
	void Construct(const FArguments& InArgs);
	const TArray<TSharedPtr<SPersonalUIGem>>& GetGems() const { return GemWidgets; }
	/** Inventory sort: the piece around a gem that takes a right click (null for a gem that takes none), one entry per gem. */
	const TArray<TSharedPtr<SPersonalUIGemRightClick>>& GetGemRightClicks() const { return GemRightClicks; }

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSlotlessChildren<SWidget> Children;
	TSharedPtr<SWidget> Name;
	TArray<TSharedPtr<SPersonalUIGem>> GemWidgets;
	TArray<TSharedPtr<SPersonalUIGemRightClick>> GemRightClicks;
	/** What is arranged at each gem's place: the gem, or the piece around it. */
	TArray<TSharedPtr<SWidget>> GemPieces;
	FIntPoint Size = FIntPoint::ZeroValue;
	int32 NameLeftPx = 0;
	int32 NameWidthPx = 0;
	int32 LineLeftPx = 0;
	bool bNameWidget = false;
	/** The heading's line height (the marker's band; a taller heading keeps it on its middle). */
	int32 LinePx = 0;
	/** Inset gems: where the line under them ends and its fading tail starts; 0 with no tail. */
	int32 TailLeftPx = 0;
	TArray<int32> GemLeftPx;
};
