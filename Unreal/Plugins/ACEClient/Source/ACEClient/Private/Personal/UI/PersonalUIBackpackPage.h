#pragma once

#include "CoreMinimal.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SPanel.h"

class FPersonalUIBackpackSlotHost;
class SBox;
class SPersonalUIGem;
class SPersonalUIHeading;
class SPersonalUIItemSlot;
class SPersonalUIBackpackModelBox;
class SPersonalUIMenu;
class SPersonalUIPopupAnchor;
enum class EPersonalUISlotKind : uint8;
class SPersonalUIScrollBox;

DECLARE_DELEGATE_OneParam(FOnPersonalUIPack, int32);

/** An item's two pictures as retail draws them: the underlay for its type, and the icon with its overlay and effects. */
struct FPersonalUIBackpackIcons
{
	const FSlateBrush* Under = nullptr;
	const FSlateBrush* Icon = nullptr;
};

/** Where the page's pictures come from: the client's own icon builder in the game, nothing or flat colors in tests. */
struct FPersonalUIBackpackArt
{
	TFunction<FPersonalUIBackpackIcons(const FPersonalUIBackpackItem&)> Item;
	/** The game's empty-slot symbol of an equipment place. */
	TFunction<const FSlateBrush*(int32 Place)> EmptyPlace;
	/** The main backpack in the packs column, open or closed. */
	TFunction<FPersonalUIBackpackIcons(bool bOpen)> MainPack;
	/** Retail's empty pack place symbol in the packs column. */
	TFunction<const FSlateBrush*()> EmptyPack;
	/** The character model's picture; null while there is none. */
	TFunction<const FSlateBrush*()> Model;
};

/** Children at fixed places in physical pixels (inside a scaler a pixel is a screen pixel), so every line stays on whole pixels. */
class SPersonalUIPxCanvas : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIPxCanvas)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
	SLATE_END_ARGS()

	SPersonalUIPxCanvas() : Children(this) {}
	void Construct(const FArguments& InArgs);
	void SetSizePx(FIntPoint InSize);
	void Add(const TSharedRef<SWidget>& Widget, FIntRect RectPx);
	/**
	 * 2026-11-28: a child painted over every other child (the canvas paints its children from one layer, as Slate's panels do, so
	 * an overlapping child added later is not drawn over the others for sure). A table's head row over its scroll box.
	 */
	void AddOnTop(const TSharedRef<SWidget>& Widget, FIntRect RectPx);
	/**
	 * UI fixes (2026-12-08): a child painted under every other child, its counterpart: the children under are painted first, the
	 * others from above the highest layer any of them used. A table's selected-row ground under the row's text and buttons.
	 */
	void AddUnder(const TSharedRef<SWidget>& Widget, FIntRect RectPx);
	/** Tests: the child is painted under the others (AddUnder) or over them (AddOnTop). */
	bool IsUnder(const SWidget* Widget) const { return Under.Contains(Widget); }
	/** Moves or sizes a child already added. */
	void SetRect(const TSharedRef<SWidget>& Widget, FIntRect RectPx);
	void Clear();
	/** Stage E1: removes these children (the others keep their places). */
	void RemoveAll(const TArray<TSharedPtr<SWidget>>& Widgets);
	FIntPoint GetSizePx() const { return SizePx; }
	/**
	 * 2026-11-27: a list's content in a scroll box follows the width it is given (the box's whole inside without the bar, or up
	 * to the bar with it). Laid out at its own width (SetSizePx), each child that reaches into the right half ends that much
	 * further, and one wholly in the right half moves with it: rows, headings and their selected look run to the edge.
	 */
	void SetFollowWidth(bool bFollow) { bFollowWidth = bFollow; Invalidate(EInvalidateWidgetReason::Layout); }
	/** A child's rect as arranged at this width in pixels (its own rect when the canvas does not follow the width). */
	FIntRect RectAtWidth(int32 Index, int32 WidthPx) const;

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSlotlessChildren<SWidget> Children;
	TArray<FIntRect> Rects;
	TSet<const SWidget*> OnTop;
	TSet<const SWidget*> Under;
	FIntPoint SizePx = FIntPoint::ZeroValue;
	bool bFollowWidth = false;
};

/**
 * New interface, stage D2: the Backpack page of the main menu window, showing only (decided by gvbz, 2026-11-25). Laid out as
 * the palette's MenuWindow card and backpack_rects.json (872 by 650 css px since the thin frame, 2026-11-28):
 * - the character model's box, the 24 equipment places (worn items in retail's positions, an empty place with the game's
 *   empty-slot symbol), Ratings (four names since 2026-11-27, each with an en dash as its value), the target row (Select Target and the name box
 *   reading Target Player), five large gems (Autopack since 2026-12-08), the burden meter with its percentage (the meter's full height is 300%);
 * - the packs column at the right edge: the main backpack, then one place per side pack the character can carry (retail's
 *   ContainersCapacity), a pack's place with a thin meter of how full it is and retail's tooltip (Main Pack; <name>
 *   (<items>/<slots> items)), an empty place with retail's empty pack symbol, no tooltip and no action; a click on a pack opens
 *   or closes its block; an open pack is outlined;
 * - the sigil places show only once their Aetheria is unlocked, as retail;
 * - the pack list (stage B's scroll box): one block per open pack in the column's order, with the pack's name as its heading,
 *   two small gems (Sort, Pack Window; Protect Pack until automation build 1, 2026-12-05) and every slot of the pack, 17 in a row. The wheel scrolls it.
 * Hovering a gem, a pack item or a worn item shows a one-line tooltip (the gem's name; for an item what the client's retail
 * tooltip shows there).
 * Stage D3 (PersonalUIBackpackControl.h): items are selected (a click, Ctrl and click, Shift and click; the light blue outline),
 * used (a double click), dragged (the dashed outline where the drop would go) and have a right-click menu; protected items show
 * the protection mark while Show Protected Items is on; Select Target, Give Selected, Give All, Show Protected Items
 * act when available; the window's bottom edge makes the pack list taller by slot rows. Auto
 * Combine and Recharge Equipment are still drawn not available. Inventory sort (2026-12-05): each block's Sort gem sorts its pack.
 * Stage D4 (PersonalUIPackWindow.h): Pack Window is a toggle (the pack's own window); a right click on a pack of the column
 * opens Rename Pack (the heading becomes a text field); a side pack dragged from the column moves its contents. The slots, the
 * menu and the tooltips are FPersonalUIBackpackSlotHost's (PersonalUIBackpackSlots.h), shared with the pack windows.
 * Built once; Show draws again only what differs from what it shows: one slot for one item, one equipment place, the burden.
 */
class SPersonalUIBackpackPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIBackpackPage)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(FPersonalUIBackpackArt, Art)
		/** A click on a pack of the column: its id. */
		SLATE_EVENT(FOnPersonalUIPack, OnPackClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Shows a snapshot with these packs open (ids, any order); only what differs from what is shown is built again. */
	void Show(const FPersonalUIBackpackSnapshot& Snapshot, const TArray<int32>& OpenPacks);
	const FPersonalUIBackpackSnapshot& GetShown() const { return Shown; }
	const TArray<int32>& GetOpen() const { return Open; }
	/** The model's picture changed (the page asks Art.Model again at the next paint); counted as a model update. */
	void NoteModelChanged();

	/** How many pieces were built since the page was made (tests: a change builds only what changed). */
	struct FStats
	{
		int32 Slots = 0;
		int32 Blocks = 0;
		int32 Worn = 0;
		int32 Column = 0;
		int32 Burden = 0;
		int32 Model = 0;
		int32 Layouts = 0;
	};
	const FStats& GetStats() const { return Stats; }
	/** The last time it was painted (seconds, Slate's clock): the model is only kept up to date while the page shows. */
	double GetLastPaintTime() const { return LastPaintTime; }

	// The pieces, for tests and pictures.
	static inline constexpr float WidthCss = 872.f;
	static inline constexpr float HeightCss = 650.f;
	/** The gems' names in the page's order: Auto Combine, Recharge Equipment, Select Target, the five large gems, then per block its two. */
	static TConstArrayView<const TCHAR*> RatingGemNames();
	static TConstArrayView<const TCHAR*> LargeGemNames();
	static TConstArrayView<const TCHAR*> BlockGemNames();
	static TConstArrayView<const TCHAR*> RatingNames();
	static const TCHAR* TargetGemName() { return TEXT("Select Target"); }
	static const TCHAR* TargetBoxText() { return TEXT("Target Player"); }
	/** Tests: pages made from now on write this in the name box (HHHH, to measure the capitals); empty: Target Player. */
	static void SetTargetTextForTests(const FString& Text);

	TSharedPtr<SWidget> GetModelBox() const { return ModelBox; }
	/** Dragging on the model (2026-12-03): the model box's mouse handling (the same widget as GetModelBox). */
	TSharedPtr<SPersonalUIBackpackModelBox> GetModelHit() const { return ModelHit; }
	TSharedPtr<SWidget> GetPlace(int32 Place) const { return PlaceHolders.IsValidIndex(Place) ? PlaceHolders[Place] : nullptr; }
	TSharedPtr<SPersonalUIItemSlot> GetPlaceSlot(int32 Place) const { return PlaceSlots.IsValidIndex(Place) ? PlaceSlots[Place] : nullptr; }
	TSharedPtr<SPersonalUIHeading> GetRatingsHeading() const { return RatingsHeading; }
	TSharedPtr<SWidget> GetRatingRow(int32 Row) const { return RatingRows.IsValidIndex(Row) ? RatingRows[Row] : nullptr; }
	TSharedPtr<SWidget> GetRatingName(int32 Row) const { return RatingNameTexts.IsValidIndex(Row) ? RatingNameTexts[Row] : nullptr; }
	TSharedPtr<SWidget> GetRatingValue(int32 Row) const { return RatingValueTexts.IsValidIndex(Row) ? RatingValueTexts[Row] : nullptr; }
	FString GetRatingValueText(int32 Row) const;
	TSharedPtr<SWidget> GetBurdenMeter() const { return BurdenMeter; }
	TSharedPtr<SWidget> GetBurdenValue() const { return BurdenValue; }
	float GetBurdenFill() const { return BurdenFill; }
	FString GetBurdenText() const { return BurdenText; }
	TSharedPtr<SPersonalUIGem> GetTargetGem() const { return TargetGem; }
	TSharedPtr<SWidget> GetTargetBox() const { return TargetBox; }
	TSharedPtr<SWidget> GetTargetText() const { return TargetText; }
	TSharedPtr<SPersonalUIGem> GetLargeGem(int32 Index) const { return LargeGems.IsValidIndex(Index) ? LargeGems[Index] : nullptr; }
	/** Every gem on the page: the two on Ratings, Select Target, the five large ones, and two per block. */
	TArray<TSharedPtr<SPersonalUIGem>> GetAllGems() const;
	/** The packs column's places that hold a pack (the main backpack first). */
	int32 NumPackSlots() const { return PackSlots.Num(); }
	TSharedPtr<SPersonalUIItemSlot> GetPackSlot(int32 Index) const { return PackSlots.IsValidIndex(Index) ? PackSlots[Index] : nullptr; }
	/** Every place of the packs column: the packs, then the empty side pack places (retail's empty pack symbol, no action, no tooltip). */
	int32 NumColumnPlaces() const { return PackSlots.Num() + EmptyPackPlaces.Num(); }
	TSharedPtr<SPersonalUIItemSlot> GetColumnPlace(int32 Index) const
	{
		return Index < PackSlots.Num() ? GetPackSlot(Index) : EmptyPackPlaces.IsValidIndex(Index - PackSlots.Num()) ? EmptyPackPlaces[Index - PackSlots.Num()] : nullptr;
	}
	/** The most places the column has room for down the page (more side pack places than that are not drawn). */
	static int32 MaxColumnPlaces();
	/** Whether an equipment place shows (a sigil place only once unlocked). */
	bool IsPlaceShown(int32 Place) const;
	/** How full the thin meter beside a pack of the column is drawn (0 to 1). */
	float GetPackFill(int32 Index) const { return PackFills.IsValidIndex(Index) ? PackFills[Index] : 0.f; }
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	/** The open packs' ids in the list's order. */
	TArray<int32> GetBlocks() const;
	TSharedPtr<SPersonalUIHeading> GetBlockHeading(int32 PackGuid) const;
	FString GetBlockName(int32 PackGuid) const;
	TSharedPtr<SWidget> GetBlockGrid(int32 PackGuid) const;
	int32 NumBlockSlots(int32 PackGuid) const;
	TSharedPtr<SPersonalUIItemSlot> GetBlockSlot(int32 PackGuid, int32 Slot) const;
	/** The count drawn on a slot (0: none). */
	int32 GetBlockSlotCount(int32 PackGuid, int32 Slot) const;

	/**
	 * Dragging on the model (2026-12-03): the tooltip of the worn item under the pointer on the model (its equipment place's), empty
	 * when none. The model box picks only after the pointer moved, at most once a frame.
	 */
	FString ModelTipText() const;
	/** The one-line tooltip's text for a piece of the page (a gem, a pack item, a worn item); empty when it has none. */
	FString TipFor(const TSharedPtr<SWidget>& Widget) const;
	/** Opens a piece's tooltip now, below its bottom left (tests and pictures). False when it has none. */
	bool ShowTipFor(const TSharedPtr<SWidget>& Widget);
	void CloseTip();
	TSharedPtr<SPersonalUIPopupAnchor> GetTipAnchor() const { return TipAnchor; }
	FString GetOpenTipText() const;
	/** Stage D4: the slot pieces, menu and tooltips (shared with the pack windows). */
	TSharedPtr<FPersonalUIBackpackSlotHost> GetHost() const { return Host; }

	// Stage D3.
	/**
	 * What is at a point (desktop pixels) of the page, as a drop target. False when the point is not on the page. Stage D3 1b:
	 * with bBlockGround a block's ground (its heading, between its slots) is that block's pack (retail's drags).
	 */
	bool TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out, bool bBlockGround = false) const;
	/** An item's icons as the page draws them (the dragged item). */
	FPersonalUIBackpackIcons IconsFor(const FPersonalUIBackpackItem& Item) const;
	/** Opens the right-click menu for an item at a point (desktop pixels): it selects the item first unless it is selected. */
	bool OpenMenuFor(int32 Guid, FVector2D Absolute);
	/** The open right-click menu, or null. */
	TSharedPtr<SPersonalUIMenu> GetMenu() const;
	/** Inventory sort (2026-12-05): the Sort gem's menu of the three sort types at a point (desktop pixels), as a right click on the gem. */
	bool OpenSortMenu(FVector2D Absolute);
	/**
	 * After-merge build 1: the pixels past the page's own height that the window's bottom edge added (the pack list takes them, by the
	 * pixel). SetExtraRows: that many slot rows of pixels (the console verb).
	 */
	int32 GetExtraPx() const { return ExtraPx; }
	void SetExtraPx(int32 Px);
	void SetExtraRows(int32 Rows);
	/** The name box's text now (Target Player, or the target's name). */
	FString GetTargetBoxText() const;
	/** The slot widget an item is drawn in (a pack slot or an equipment place), or null. */
	TSharedPtr<SPersonalUIItemSlot> FindItemSlot(int32 Guid) const;
	/** Tests: a press, release, double click or right click on an item's slot as the mouse gives them. */
	void PressItemForTests(int32 Guid, bool bCtrl, bool bShift);

	// Stage D4.
	/** Builds the blocks' headings again (Rename Pack's field on or off, a name changed). */
	void RebuildHeadings();
	/** A pack's menu (Rename Pack), from a right click on its heading's name, at a point (desktop pixels). */
	bool OpenPackMenu(int32 PackGuid, FVector2D Absolute);

	// Stage D5 1b.
	/** Scrolls the pack list so the pack's block shows (its heading at the top unless the whole block shows already), once laid out. */
	void ScrollToBlock(int32 PackGuid);
	/** The block's top in the list (pixels from the list's top), or INDEX_NONE. */
	int32 GetBlockTopPx(int32 PackGuid) const;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	/** After-merge build 2: the last page to go tells the Ratings rows (PersonalUISelfRatings::OnLastPageClosed). */
	virtual ~SPersonalUIBackpackPage() override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/**
	 * A slot of the page with its stage D3 events, outlines and mark: an item's (Guid) selection, the protection mark (bProtectOutline:
	 * pack items only) and the drop outline for the target it is; an empty one clears the selection on a click when bEmptyClears.
	 */
	TSharedRef<SPersonalUIItemSlot> MakeSlot(EPersonalUISlotKind Kind, const FPersonalUIBackpackIcons& Icons, int32 Count, int32 Guid,
		const PersonalUIBackpack::FDropTarget& Target, bool bProtectOutline, bool bEmptyClears);
	struct FBlock
	{
		int32 Guid = 0;
		FString Name;
		TSharedPtr<SPersonalUIHeading> Heading;
		TSharedPtr<SPersonalUIPxCanvas> Grid;
		TArray<TSharedPtr<SBox>> Holders;
		TArray<TSharedPtr<SPersonalUIItemSlot>> Slots;
		TArray<int32> Counts;
		/** Stage D4: the heading holds Rename Pack's field. */
		bool bRenaming = false;
		/** Stage D5 1b: its heading's top and its grid's bottom in the list (pixels). */
		int32 TopPx = 0;
		int32 BottomPx = 0;
	};
	/** Stage D5 1b: applies ScrollToBlock once the list's size is known. */
	void ApplyPendingScroll();

	void BuildFixed();
	void BuildPlace(int32 Place);
	void BuildColumn();
	void BuildBurden();
	TSharedPtr<FBlock> BuildBlock(const FPersonalUIBackpackPack& Pack);
	void BuildBlockSlot(FBlock& Block, const FPersonalUIBackpackPack& Pack, int32 Slot);
	void BuildBlockHeading(FBlock& Block, const FPersonalUIBackpackPack& Pack);
	void LayoutList();
	const FBlock* FindBlock(int32 PackGuid) const;
	void AddTip(const TSharedPtr<SWidget>& Widget, const FString& Text);
	void OpenTip(const FString& Text, FVector2D AbsoluteAt);

	FPersonalUIBackpackArt Art;
	FOnPersonalUIPack OnPackClicked;
	FPersonalUIBackpackSnapshot Shown;
	TArray<int32> Open;
	FStats Stats;
	int32 Step = 100;
	mutable double LastPaintTime = 0.0;

	TSharedPtr<SPersonalUIPopupAnchor> TipAnchor;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SWidget> ModelBox;
	TSharedPtr<SPersonalUIBackpackModelBox> ModelHit;
	TArray<TSharedPtr<SBox>> PlaceHolders;
	TArray<TSharedPtr<SPersonalUIItemSlot>> PlaceSlots;
	TSharedPtr<SPersonalUIHeading> RatingsHeading;
	TArray<TSharedPtr<SWidget>> RatingRows;
	TArray<TSharedPtr<SWidget>> RatingNameTexts;
	TArray<TSharedPtr<SWidget>> RatingValueTexts;
	/** After-merge build 1: the values' texts and rows, set in place on a new answer (PersonalUISelfRatings), and the answer shown. */
	TArray<TSharedPtr<class STextBlock>> RatingValueBlocks;
	TArray<FIntRect> RatingRowRects;
	uint32 RatingsShown = MAX_uint32;
	void UpdateRatings();
	TSharedPtr<SWidget> BurdenMeter;
	TSharedPtr<SBox> BurdenValueBox;
	TSharedPtr<SWidget> BurdenValue;
	float BurdenFill = 0.f;
	FString BurdenText;
	TSharedPtr<SPersonalUIGem> TargetGem;
	TSharedPtr<SWidget> TargetBox;
	TSharedPtr<SWidget> TargetText;
	TArray<TSharedPtr<SPersonalUIGem>> LargeGems;
	TSharedPtr<SPersonalUIPxCanvas> ColumnCanvas;
	TArray<TSharedPtr<SPersonalUIItemSlot>> PackSlots;
	TArray<TSharedPtr<SPersonalUIItemSlot>> EmptyPackPlaces;
	TArray<float> PackFills;
	TSharedPtr<SPersonalUIScrollBox> ScrollBox;
	TSharedPtr<SPersonalUIPxCanvas> ListCanvas;
	TArray<TSharedPtr<FBlock>> Blocks;

	TSharedPtr<FPersonalUIBackpackSlotHost> Host;

	// Stage D3.
	TSharedPtr<SWidget> ListWheel;
	int32 ExtraPx = 0;

	// Stage D5 1b.
	int32 PendingScrollBlock = 0;
	int32 PendingScrollTries = 0;
};
