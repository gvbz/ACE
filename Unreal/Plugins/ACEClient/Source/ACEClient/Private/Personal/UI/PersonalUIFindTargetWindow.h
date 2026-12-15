#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUINearby.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIButton;
class SPersonalUICheck;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUISelect;
class SPersonalUISlider;
class SPersonalUITabs;
class SPersonalUITextInput;
class SPersonalUIWindow;
class SPersonalUIWindowButton;
struct FPersonalUIWindowSpec;
class SPersonalUIFindTargetWindow;

/**
 * New interface, automation build 4 (gvbz, 2026-12-07; mock-up Mockups\FindTarget_Window_3.png): the Find Target window (PersonalUIFindTarget.h
 * has its rules). An ordinary own window (FindTargetWindow) that blocks nothing, 612 by 444 css px outside at 100% (the thin frame), not
 * sizable: folder tabs in the title line (the macro window's tab piece) Detected, Watch List, Options, and Close at the right; no Pin, no
 * title text, no buttons at the bottom. Moved by its tab row (standards 4.1), it snaps (4.3), Escape closes it (4.4), a press brings it to
 * the front; its place is kept per computer. It opens on Detected the first time and on the tab it last showed after that, while the
 * client runs. A tab change builds nothing: each tab's pieces are on a page of their own.
 * - Detected: Filter by Name, then the list box to the page's bottom: rows of 32 (the name, the distance in whole meters in the options'
 *   green), nearest first, the standard scrollbar only when the rows do not fit. The rows are built again only when the targets' ids or
 *   order change or the filter changes; the distances follow by their binding. A left click selects the row and the object in the world;
 *   a right click selects it and opens a menu with Set as Destination. Long check fixes (plan 46): a left click selects it and sets it
 *   as the destination (where it is then); no right-click menu.
 * - Watch List: Name over the list's width with Exact Name at its right; the list box (each row its own check box, the name, Exact or
 *   Contains in grey; a name that is off dimmed); Add Name, Add Selected Target, Remove at the list's right.
 * - Options: Detection (Watch for Targets, Mark Targets in the World, Detection Range) and Alerts (Chat Alert with where it goes, Sound
 *   Alert with the sound's name, Choose Sound..., Use Default, Test, Alert Volume).
 * - No help text, hint or empty-list text anywhere.
 */
namespace PersonalUIFindTargetWindow
{
	/** The inside (css px, inside the thin frame): 452 by 468, 460 by 476 outside (long check fixes, plan 46 item 23; was 604 by 436). */
	inline constexpr float InsideWidthCss = 452.f;
	inline constexpr float InsideHeightCss = 468.f;
	inline constexpr float TabRowCss = 36.f;
	/** Plan 55: Nearby first, and the tab shown whenever the window opens. */
	enum class ETab : uint8
	{
		Nearby,
		Detected,
		WatchList,
		Options,
	};
	inline constexpr int32 NumTabs = 4;
	/** "Nearby", "Detected", "Watch List", "Options". */
	const TCHAR* TabName(ETab Tab);

	bool IsOpen();
	void Open(const TCHAR* Why);
	void Close(const TCHAR* Why);
	/** The key command and the Compass's gem. */
	void Toggle(const TCHAR* Why);
	/** The tab shown (the one it opens on). */
	ETab Tab();
	void ShowTab(ETab Tab, const TCHAR* Why);
	FPersonalUIWindowSpec Spec();
	/** The window's content while it is open. */
	TSharedPtr<SPersonalUIFindTargetWindow> Content();
	/** Tests: the tab it opens on as at a start. */
	void ResetForTests();
}

/** A list row that also takes a right click (the Detected rows). */
class SPersonalUIFindTargetRow : public SPersonalUIListRow
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIFindTargetRow) : _IconCss(0), _bSelected(false), _bAvailable(true) {}
		SLATE_ARGUMENT(FText, Text)
		SLATE_ARGUMENT(FText, EndText)
		SLATE_ATTRIBUTE(FText, EndTextLive)
		SLATE_ARGUMENT(TOptional<FLinearColor>, EndInk)
		SLATE_ARGUMENT(int32, IconCss)
		SLATE_ATTRIBUTE(bool, bSelected)
		SLATE_ATTRIBUTE(bool, bAvailable)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		/** A right click's release over the row, at a desktop point. */
		SLATE_EVENT(TDelegate<void(FVector2D)>, OnRightClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	TDelegate<void(FVector2D)> OnRightClicked;
	bool bRightDown = false;
};

/**
 * Plan 55: a Nearby row. A group row has a gold triangle before its icon (down: open, right: closed), drawn in code; a press and release
 * on the triangle's place, or a double click on a group row, opens or closes the group (OnToggle) and selects nothing. Any other release
 * over the row acts as a list row's (OnClicked).
 */
class SPersonalUINearbyRow : public SPersonalUIListRow
{
public:
	SLATE_BEGIN_ARGS(SPersonalUINearbyRow) : _IconCss(0), _LeadCss(0), _bSelected(false), _bGroup(false), _bOpen(false) {}
		SLATE_ARGUMENT(FText, Text)
		SLATE_ATTRIBUTE(FText, EndTextLive)
		SLATE_ARGUMENT(TOptional<FLinearColor>, EndInk)
		SLATE_ARGUMENT(int32, IconCss)
		SLATE_ARGUMENT(const FSlateBrush*, Icon)
		SLATE_ARGUMENT(int32, LeadCss)
		SLATE_ATTRIBUTE(bool, bSelected)
		SLATE_ARGUMENT(bool, bGroup)
		SLATE_ARGUMENT(bool, bOpen)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_EVENT(FSimpleDelegate, OnToggle)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	bool IsGroup() const { return bGroup; }
	bool IsOpen() const { return bOpen; }
	/** A press is held on it (the list waits with a new build). */
	bool IsBusy() const { return bTriangleDown || GetPress().IsHeld(); }
	/** The triangle's place in the row, pixels from its top left (empty for an object row). */
	FIntRect TrianglePx() const;
	/** The place a press opens or closes the group in (the triangle and the space around it). */
	FIntRect TriangleHitPx() const;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool OnTriangle(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const;
	FSimpleDelegate OnToggle;
	bool bGroup = false;
	bool bOpen = false;
	bool bTriangleDown = false;
	int32 LeadPx = 0;
	int32 Step = 100;
};

class SPersonalUIFindTargetWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIFindTargetWindow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPersonalUIFindTargetWindow() override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	PersonalUIFindTargetWindow::ETab GetTab() const { return Tab; }
	/** Shows a tab: its page shows, the others are collapsed; nothing is built. */
	void ShowTab(PersonalUIFindTargetWindow::ETab InTab, const TCHAR* Source);

	// --- Detected ---
	/** The rows shown, their objects in order (the filter's). */
	const TArray<int32>& GetRowGuids() const { return RowGuids; }
	const TArray<TSharedPtr<SPersonalUIFindTargetRow>>& GetDetectedRows() const { return DetectedRows; }
	int32 GetSelectedGuid() const { return SelectedGuid; }
	/** A left click on a row: selects it and the object in the world. */
	void ClickRow(int32 Index);
	/** A right click on a row: selects it and opens the menu at a desktop point. */
	void RightClickRow(int32 Index, FVector2D AbsoluteAt);
	/** The menu's row: the destination becomes the place the object is at now. */
	bool PickSetAsDestination();
	bool IsMenuOpen() const;
	void SetFilter(const FString& Text);
	const FString& GetFilter() const { return Filter; }
	/** Times the Detected rows were built (tests). */
	int32 DetectedBuilds() const { return DetectedBuildCount; }
	/** The rows' texts as shown: "Drudge Skulker 38 m". */
	TArray<FString> DetectedTexts() const;

	// --- Nearby (plan 55) ---
	/** A build of the objects now (as each second), and the rows from it. */
	void BuildNearbyNow(const TCHAR* Why);
	/** The rows as shown and their widgets. */
	const TArray<PersonalUINearby::FRow>& GetNearbyRows() const { return NearbyShown; }
	const TArray<TSharedPtr<SPersonalUINearbyRow>>& GetNearbyWidgets() const { return NearbyWidgets; }
	/** A click on a row: its object (a group: its nearest member) selected and set as the destination. */
	void ClickNearbyRow(int32 Index);
	/** The triangle's click, or a double click on a group row: the group opens or closes. */
	void ToggleNearbyGroup(int32 Index);
	void SetNearbyFilter(const FString& Text);
	const FString& GetNearbyFilter() const { return NearbyFilter; }
	void SetNearbySort(int32 Sort);
	void SetNearbyExpand(bool bOn);
	void SetNearbyShow(int32 Which, bool bOn);
	const TSet<FString>& GetNearbyOpen() const { return NearbyOpen; }
	int32 GetNearbySelected() const { return NearbySelectedGuid; }
	/** "v Drudge Skulker (3) 38 m", "  Drudge Skulker 38 m", "> Players (2) 14 m". */
	TArray<FString> NearbyTexts() const;
	/** Times the rows' widgets were made (tests: not when nothing shown changed). */
	int32 NearbyWidgetBuilds() const { return NearbyWidgetBuildCount; }
	TSharedPtr<SPersonalUIScrollBox> GetNearbyBox() const { return NearbyBox; }
	TSharedPtr<SPersonalUISelect> GetNearbySelect() const { return NearbySelect; }
	TSharedPtr<SPersonalUITextInput> GetNearbyFilterInput() const { return NearbyFilterInput; }

	// --- Watch List ---
	const TArray<TSharedPtr<SPersonalUIFindTargetRow>>& GetWatchRows() const { return WatchRows; }
	const TArray<TSharedPtr<SPersonalUICheck>>& GetWatchChecks() const { return WatchChecks; }
	int32 GetSelectedName() const { return SelectedName; }
	void SelectName(int32 Index);
	bool IsExact() const { return bExact; }
	void SetExact(bool bOn);
	FString GetNameText() const;
	void SetNameText(const FString& Text);
	bool CanAddName() const;
	bool CanAddSelected() const;
	bool CanRemove() const;
	bool AddName(const TCHAR* Source);
	bool AddSelected(const TCHAR* Source);
	bool RemoveSelected(const TCHAR* Source);
	TArray<FString> WatchTexts() const;

	// --- Pieces (tests, the console, the run) ---
	TSharedPtr<SWidget> GetPiece(const FString& Name) const;
	TSharedPtr<SPersonalUIButton> GetButton(const FString& Label) const;
	TSharedPtr<SPersonalUICheck> GetCheck(const FString& Label) const;
	TSharedPtr<SPersonalUISlider> GetSlider(const FString& Label) const;
	TSharedPtr<SPersonalUISelect> GetChatSelect() const { return ChatSelect; }
	TSharedPtr<SPersonalUITextInput> GetFilterInput() const { return FilterInput; }
	TSharedPtr<SPersonalUITextInput> GetNameInput() const { return NameInput; }
	TSharedPtr<SPersonalUITabs> GetTabRow() const { return TabRow; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	TSharedPtr<SPersonalUIScrollBox> GetDetectedBox() const { return DetectedBox; }
	TSharedPtr<SPersonalUIScrollBox> GetWatchBox() const { return WatchBox; }
	/** Every placed piece's rectangle in pixels from the body's top left, by name. */
	const TMap<FString, FIntRect>& GetPlaced() const { return Placed; }
	/** An input of the window has the keyboard. */
	bool HasKeyboardInside() const;

private:
	void Build();
	void BuildDetectedRows();
	void BuildWatchRows();
	/** The rows from the last build's objects; their widgets made again only when what they show changed. */
	void RefreshNearby();
	void BuildNearbyWidgets();
	void Place(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R);
	FIntRect RectCss(float X, float Y, float W, float H) const;
	TSharedRef<SPersonalUIButton> AddButton(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Text, const FIntRect& R, TFunction<bool()> Enabled, TFunction<void()> Do);

	int32 Step = 100;
	PersonalUIFindTargetWindow::ETab Tab = PersonalUIFindTargetWindow::ETab::Nearby;
	TSharedPtr<SPersonalUIWindow> Window;
	TSharedPtr<SPersonalUIPxCanvas> Body;
	TSharedPtr<SPersonalUIPxCanvas> Pages[PersonalUIFindTargetWindow::NumTabs];
	TSharedPtr<SPersonalUITabs> TabRow;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TMap<FString, FIntRect> Placed;
	TMap<FString, TSharedPtr<SWidget>> Pieces;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	TMap<FString, TSharedPtr<SPersonalUICheck>> Checks;
	TMap<FString, TSharedPtr<SPersonalUISlider>> Sliders;
	TSharedPtr<SPersonalUISelect> ChatSelect;
	// Detected.
	TSharedPtr<SPersonalUITextInput> FilterInput;
	TSharedPtr<SPersonalUIScrollBox> DetectedBox;
	TSharedPtr<SPersonalUIPxCanvas> DetectedCanvas;
	TArray<TSharedPtr<SPersonalUIFindTargetRow>> DetectedRows;
	TArray<int32> RowGuids;
	TMap<int32, double> Distances;
	FString Filter;
	int32 SelectedGuid = 0;
	int32 DetectedSerialShown = -1;
	FString FilterShown;
	int32 DetectedBuildCount = 0;
	// Nearby.
	TSharedPtr<SPersonalUITextInput> NearbyFilterInput;
	TSharedPtr<SPersonalUISelect> NearbySelect;
	TSharedPtr<SPersonalUIScrollBox> NearbyBox;
	TSharedPtr<SPersonalUIPxCanvas> NearbyCanvas;
	TArray<PersonalUINearby::FRow> NearbyRows;
	/** The rows the widgets show (NearbyRows waits while a press is held). */
	TArray<PersonalUINearby::FRow> NearbyShown;
	TArray<TSharedPtr<SPersonalUINearbyRow>> NearbyWidgets;
	TArray<double> NearbyMeters;
	FString NearbyShownKey;
	FString NearbyFilter;
	TSet<FString> NearbyOpen;
	int32 NearbySelectedGuid = 0;
	/** The selected row is a group row (its key), or empty. */
	FString NearbySelectedGroup;
	bool bNearbyPending = false;
	int32 NearbyWidgetBuildCount = 0;
	// Watch List.
	TSharedPtr<SPersonalUITextInput> NameInput;
	TSharedPtr<SPersonalUIScrollBox> WatchBox;
	TSharedPtr<SPersonalUIPxCanvas> WatchCanvas;
	TArray<TSharedPtr<SPersonalUIFindTargetRow>> WatchRows;
	TArray<TSharedPtr<SPersonalUICheck>> WatchChecks;
	int32 SelectedName = INDEX_NONE;
	bool bExact = false;
	int32 WatchSerialShown = -1;
	FString NameText;
	FDelegateHandle ScaleChanged;
};
