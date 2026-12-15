#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SPanel.h"
#include "Layout/Children.h"

class SPersonalUIButton;
class SPersonalUICheck;
class SPersonalUIPopupAnchor;
class SPersonalUIScrollbar;
class SPersonalUITabs;
class SPersonalUITextInput;
class SPersonalUIWindowButton;
struct FPersonalUIWindowSpec;
class SPersonalUIGlobalInventoryWindow;

/**
 * New interface, Global Inventory (plan 43, gvbz 2026-12-08 and 2026-12-09; mock-ups Mockups\GlobalInventory_Window_*.png): the Global
 * Inventory window (GlobalInventoryWindow). Built as Find Target's (standards 5.21) and sized as the wiki window's (5.20):
 * - The thin frame, folder tabs Global Inventory, Characters, Settings on the title line, Close at the right; no Pin, no title text. Moved
 *   by its tab row, it snaps, Escape closes it. 1280 by 768 at first (100%), sized on every edge and corner from 1120 by 500 up to the
 *   screen, at most 1720 wide (plan 57; a saved wider size is cut to it); place and size per computer (UIWindows.json), the last tab per computer.
 * - Opened and closed by the Backpack's pyreal gem (lit while open) and the key command Global Inventory (Keybinds group UI, after
 *   Autopack, no key). Enable Global Inventory off: the gem is drawn not available, the window closes, the key does nothing.
 * - Every piece is made once; a tab, a category, a box, the sort or a new size changes only what shows and where (standards 3.8). The
 *   pieces' places come from the size being drawn (in the arrange), so nothing shakes while the window is sized.
 * - The tables are one painted piece each: only the rows in view are drawn, from the result (PersonalUIGlobalInventory.h), which is
 *   worked out only when the store, the filter or the sort change.
 */
namespace PersonalUIGlobalInventoryWindow
{
	inline const TCHAR* const WindowId = TEXT("GlobalInventoryWindow");
	/** The Keybinds entry (group UI, after Autopack; no key at first). */
	inline const TCHAR* const KeyLabel = TEXT("Global Inventory");
	inline const TCHAR* const KeyCommand = TEXT("personal.GlobalInventory");
	/** The whole window at first and at its smallest, css px at 100%. */
	inline constexpr float DefaultWidthCss = 1280.f;
	inline constexpr float DefaultHeightCss = 768.f;
	inline constexpr float MinWidthCss = 1120.f;
	inline constexpr float MinHeightCss = 500.f;
	/** Plan 57 (gvbz, 2026-12-15): the widest the whole window gets, css px at 100% (times Interface Scale); never wider than the screen. */
	inline constexpr float MaxWidthCss = 1720.f;
	inline constexpr float TabRowCss = 36.f;

	bool IsOpen();
	/** The gem and the key can act: Enable Global Inventory is on. */
	bool IsAvailable();
	void Open(const TCHAR* Why);
	void Close(const TCHAR* Why);
	void Toggle(const TCHAR* Why);
	/** Enable Global Inventory switched: off closes the window. */
	void NoteSwitched(bool bOn);
	void ShowTab(PersonalUIGlobalInventory::ETab Tab, const TCHAR* Why);
	FPersonalUIWindowSpec Spec();
	TSharedPtr<SPersonalUIGlobalInventoryWindow> Content();
	void ResetForTests();
}

/**
 * A table drawn in one piece: the thin-line box, the head row (a click sorts when the table sorts), rows of 32 css px of list-row look
 * (an icon, texts cut with ... and shown whole by the pointer resting on them), the standard scrollbar only when the rows do not fit.
 */
class SPersonalUIGlobalInventoryTable : public SPanel
{
public:
	struct FColumn
	{
		FString Label;
		/** Css px at 100%; 0: takes what the others leave. */
		float WidthCss = 0.f;
	};
	struct FSource
	{
		TFunction<int32()> NumRows;
		TFunction<FString(int32 Row, int32 Column)> Text;
		TFunction<FLinearColor(int32 Row, int32 Column)> Ink;
		/** Icons (the first column): the row's item art. */
		TFunction<bool(int32 Row, struct FPersonalUIBackpackItem& Out)> Icon;
		TFunction<bool(int32 Row)> Selected;
		TFunction<void(int32 Row)> Clicked;
		/** A head's click (a table that sorts). */
		TFunction<void(int32 Column)> HeadClicked;
		/** The sorted column and its way; INDEX_NONE: none. */
		TFunction<int32(bool& bAscending)> Sorted;
		/** Goes up when the rows change (the cut texts are made again then). */
		TFunction<int32()> Serial;
		/**
		 * Plan 57: a row's hover card (Hover Descriptions on): opened on the anchor after the rest, in place of the cut cells' tooltips.
		 * False: no card (the cells' tooltips stay).
		 */
		TFunction<bool(int32 Row, const TSharedPtr<class SPersonalUIPopupAnchor>& Anchor, FVector2D Pointer)> OpenCard;
	};

	SLATE_BEGIN_ARGS(SPersonalUIGlobalInventoryTable) : _IconCss(0.f) {}
		SLATE_ARGUMENT(TArray<FColumn>, Columns)
		/** The icon column's width (0: none). */
		SLATE_ARGUMENT(float, IconCss)
	SLATE_END_ARGS()

	SPersonalUIGlobalInventoryTable();
	void Construct(const FArguments& InArgs, FSource InSource);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FChildren* GetChildren() override { return &Children; }
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

	/** The columns' left edges and widths in pixels for a table WidthPx wide (inside its line): Details takes the rest, the others
	 *  shrink in proportion when it would be under 100 css px. */
	TArray<FIntPoint> ColumnsPx(int32 WidthPx) const;
	/** The rows' first in view and how many fit. */
	int32 FirstRow() const;
	int32 RowsInView() const;
	void ScrollToRow(int32 Row);
	float GetOffsetPx() const { return Offset; }
	/** A text as the table draws it in a column of WidthPx (cut with ...). */
	FString Fit(const FString& Text, int32 WidthPx) const;
	/** The middle of a row (or of a head when Row is -1) on the desktop, if in view. */
	TOptional<FVector2D> CellMiddle(int32 Row, int32 Column) const;
	/** The tooltip's text over a cut cell, while it shows. */
	const FString& OpenTip() const { return TipText; }
	/** Tests and the run: the tooltip of a cell now (empty when its text is not cut). */
	bool ShowTipFor(int32 Row, int32 Column);
	/** Plan 57: the rows show hover cards now (a card source, and Hover Descriptions in effect). */
	bool ShowsCards() const;
	/** Tests and the run: a row's hover card now, as after the rest on it. */
	bool ShowCardFor(int32 Row);
	/** Tests: the rest's pass (Tick's) with the pointer over a row (INDEX_NONE: off the rows), a button down or not, at a time. */
	void RestForTests(int32 Row, bool bPressed, double Now);
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	TSharedPtr<SPersonalUIScrollbar> GetScrollbar() const { return Bar; }
	/** The table's last size in pixels. */
	FIntPoint LastSizePx() const { return LastSize; }
	/** Tests: the step its sizes are worked out at (set from the Interface Scale when it is made). */
	void SetStepForTests(int32 InStep) { Step = InStep; }

private:
	struct FHit
	{
		int32 Row = INDEX_NONE;
		int32 Column = INDEX_NONE;
		bool bHead = false;
	};
	FHit HitAt(const FGeometry& G, FVector2D Screen) const;
	int32 HeadPx() const;
	int32 RowPx() const;
	int32 LinePx() const;
	int32 ViewPx() const;
	void SetOffset(float NewOffset);

	TSlotlessChildren<SWidget> Children;
	TSharedPtr<SPersonalUIScrollbar> Bar;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TArray<FColumn> Columns;
	float IconCss = 0.f;
	FSource Source;
	int32 Step = 100;
	float Offset = 0.f;
	mutable FIntPoint LastSize = FIntPoint::ZeroValue;
	FHit Hover;
	FHit Press;
	FVector2D LastMouse = FVector2D::ZeroVector;
	// The cut texts: per row and column at the widths they were cut for.
	mutable TMap<uint64, FString> FitCache;
	mutable int32 FitSerial = -1;
	mutable TArray<int32> FitWidths;
	// The tooltip.
	FHit TipOver;
	double TipSince = 0.0;
	FString TipText;
	/** Plan 57: the row a card rests on (or is open for). */
	int32 CardRow = INDEX_NONE;
	double CardSince = 0.0;
	void Rest(int32 Row, bool bPressed, double Now, FVector2D Pointer);
};

class SPersonalUIGlobalInventoryWindow : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIGlobalInventoryWindow) {}
	SLATE_END_ARGS()

	SPersonalUIGlobalInventoryWindow();
	void Construct(const FArguments& InArgs);
	virtual ~SPersonalUIGlobalInventoryWindow() override;

	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	PersonalUIGlobalInventory::ETab GetTab() const { return Tab; }
	void ShowTab(PersonalUIGlobalInventory::ETab InTab, const TCHAR* Source);
	/** The inside's size in pixels (the desk's; the tests set their own). */
	FIntPoint InsidePx() const;
	void SetSizeForTests(TOptional<FIntPoint> InsidePx);

	// Pieces (tests, the console, the run).
	TSharedPtr<SWidget> GetPiece(const FString& Name) const;
	TSharedPtr<SPersonalUICheck> GetCheck(const FString& Label) const;
	/** Long check fixes (plan 46): the least inside width at a step, worked out from the longest row of check boxes (16 css px at each side). */
	static int32 MinInsideWidthPx(int32 Step);
	TSharedPtr<SPersonalUIButton> GetButton(const FString& Label) const;
	TSharedPtr<SPersonalUITextInput> GetFilterInput() const { return FilterInput; }
	TSharedPtr<SPersonalUITabs> GetTabRow() const { return TabRow; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SPersonalUIGlobalInventoryTable> GetItems() const { return Items; }
	TSharedPtr<SPersonalUIGlobalInventoryTable> GetCharacters() const { return CharactersTable; }
	/** Every shown piece's rectangle in pixels from the inside's top left at the last arrange, by name. */
	const TMap<FString, FIntRect>& GetPlaced() const { return Placed; }
	bool HasKeyboardInside() const;
	/** The Characters tab's selected line. */
	const FString& GetSelectedCharacter() const { return SelectedCharacter; }
	void SelectCharacter(int32 Line);
	/** Times the window's pieces were made (once, and at a scale step). */
	int32 Builds() const { return BuildCount; }

private:
	struct FPiece
	{
		FString Name;
		TSharedPtr<SWidget> Widget;
		TFunction<FIntRect(FIntPoint Size)> Rect;
	};
	void Build();
	void Add(const FString& Name, const TSharedRef<SWidget>& Widget, TFunction<FIntRect(FIntPoint Size)> Rect);
	FIntRect Css(float X, float Y, float W, float H) const;
	int32 Px(float CssValue) const;
	/** The top of the table under the boxes: under the last row of sub-filters of the ticked category. */
	int32 ItemsTopPx() const;
	void SetCategory(int32 Index, bool bOn);
	void SetSub(const FString& Key, bool bOn);

	TSlotlessChildren<SWidget> Children;
	TArray<FPiece> Pieces;
	mutable TMap<FString, FIntRect> Placed;
	int32 Step = 100;
	int32 BuildCount = 0;
	PersonalUIGlobalInventory::ETab Tab = PersonalUIGlobalInventory::ETab::Inventory;
	TOptional<FIntPoint> TestSize;
	TSharedPtr<SPersonalUITabs> TabRow;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SPersonalUITextInput> FilterInput;
	TSharedPtr<SPersonalUIGlobalInventoryTable> Items;
	TSharedPtr<SPersonalUIGlobalInventoryTable> CharactersTable;
	TMap<FString, TSharedPtr<SPersonalUICheck>> Checks;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	TArray<PersonalUIGlobalInventory::FCharacterLine> Lines;
	int32 LinesSerial = 0;
	double NextLinesRead = 0.0;
	FString SelectedCharacter;
	FDelegateHandle ScaleChanged;
};
