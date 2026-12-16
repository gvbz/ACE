#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class FPersonalUIBackpackSlotHost;
class SBox;
class SEditableText;
class SPersonalUIItemSlot;
class SPersonalUIPopupAnchor;
class SPersonalUIScrollBox;
class SPersonalUIWindowButton;
class SPersonalUIRightClickBox;

/**
 * New interface, stage D4: the main pack's window (decided by gvbz, 2026-11-26 and 2026-11-30; the palette's PackWindow card, the
 * texture README's sections "Stage D4" and "The main pack's pack window", mainpack_rects.json). The final testing fixes (gvbz, 2026-12-15): the side
 * packs' own windows are gone (with the Backpack heading's Pack Window gem and every other way to open one); this window shows a side
 * pack in its place instead.
 * - Drawn from colors: the stone ground (PersonalUIStoneGround.h) at Pack Window Opacity, a 1 css px thin-line around it and 1 css px
 *   black at 85% outside that (the desk's frame: 2 css px); 6 css px in at the top, 8 at the sides and the bottom: the head row (24 css
 *   px: the main pack's name in bold 16/21 gold-100, cut with an ellipsis; Close, 24 css px), 6 css px, the packs row (8 places on the
 *   slot grid: the side packs as the Backpack page's packs column has them, in its order, through the slot host's MakePackPlace; a
 *   place with no pack shows the empty-pack symbol), 6 css px, the line (1 css px of the thin line's color with 1 css px of black at 85%
 *   under it, the window's whole inside wide), 6 css px, then the slots (40 css px, 2 apart). No Pin; Escape never closes it.
 * - The final testing fixes: a click on a side pack in the row shows that pack's slots in place of the main pack's, with the blue marker of the packs
 *   column on its icon; a second click shows the main pack again; a click on another pack shows that one. One at a time; the title
 *   stays the main pack's. A focus opens nothing. The slots act on the pack shown as on the main pack. Where the pack shown has no
 *   places the window's ground shows, with no slot boxes.
 * - The final testing fixes: sized by its top edge only, in whole slot rows from 13 down to 3 (MainMinDown); the bottom edge and the width never move.
 *   The rows are kept with the window's place. When the pack shown has more places than the rows show at 8 columns, the eighth column
 *   gives way to the chain scrollbar, flush with the slots' right edge, and the slots flow into 7 columns; otherwise 8 columns and no
 *   part of a scrollbar. The wheel scrolls by rows.
 * The slots are the Backpack page's (FPersonalUIBackpackSlotHost): selecting, the menu, dragging, tooltips and outlines act as on the
 * page, with one selection for the page and the window; a Shift range runs along this window's slots only.
 */
class SPersonalUIPackWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIPackWindow)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(int32, Pack)
		SLATE_ARGUMENT(FPersonalUIBackpackArt, Art)
		/** Pictures: the buttons in this look whatever the mouse does. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceButtonLook)
	SLATE_END_ARGS()

	virtual ~SPersonalUIPackWindow() override;
	void Construct(const FArguments& InArgs);

	/** Shows the pack as the snapshot has it (only what differs is built again). */
	void Show(const FPersonalUIBackpackSnapshot& Snapshot);
	/** The main pack (the window's own). */
	int32 GetPack() const { return Pack; }
	/** The pack whose slots show: a side pack picked in the row, else the main pack. */
	int32 GetShownPack() const { return ShownPack.Guid != 0 ? ShownPack.Guid : Pack; }
	/** The side pack shown (0: the main pack). */
	int32 GetSidePack() const { return SidePack; }
	/** A click on a pack of the row: that pack shown, or the main pack again on its second click; a focus does nothing. */
	void ClickRowPack(int32 Guid);
	const FString& GetWindowId() const { return WindowId; }
	TSharedPtr<FPersonalUIBackpackSlotHost> GetHost() const { return Host; }
	/** The shown pack's items in slot order (the window's list for a Shift range). */
	TArray<int32> ListOrder() const;

	// The pieces, for tests and pictures.
	TSharedPtr<SWidget> GetHead() const { return HeadBox; }
	TSharedPtr<SWidget> GetNameBox() const { return NameBox; }
	/** The piece that takes the right click on the name (null while the field shows). */
	TSharedPtr<SPersonalUIRightClickBox> GetNameClick() const { return NameClick; }
	bool IsFieldShown() const { return bFieldShown; }
	/** The title: the shown pack's name (the main pack's, or the side pack's while it shows). */
	FString GetName() const { return TitleName; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	/** The whole grid (also the part scrolled out of view). */
	TSharedPtr<SPersonalUIPxCanvas> GetGrid() const { return Grid; }
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	int32 NumSlots() const { return Slots.Num(); }
	TSharedPtr<SPersonalUIItemSlot> GetSlot(int32 Slot) const { return Slots.IsValidIndex(Slot) ? Slots[Slot] : nullptr; }
	/** Stage D5 1b: the slot an item is drawn in, or null. */
	TSharedPtr<SPersonalUIItemSlot> FindItemSlot(int32 Guid) const;
	/** The slot area (the final testing fixes: the 8 columns' run, the scrollbar in the eighth when it shows, and the rows' height; pixels in the window). */
	FIntRect GetSlotAreaPx() const { return SlotAreaPx; }
	/** Stage D5 1c: the unpinned window's outer edge (the thin-line's outer edge; pixels in the window). */
	FIntRect GetLineOuterPx() const;
	/** The ground pinned (2026-11-29): the whole window, as unpinned; only the head is hidden. */
	FIntRect GetPinnedGroundPx() const;
	/** Slots across (8, or 7 beside the scrollbar) and rows showing now. */
	FIntPoint GetLayout() const { return Layout; }
	bool IsScrolling() const;
	/** How many slots were built since the window was made (tests). */
	int32 GetSlotsBuilt() const { return SlotsBuilt; }

	// 2026-11-30: the packs row.
	/** The packs row and its places (8): a pack's place, or an empty slot. */
	TSharedPtr<SWidget> GetRow() const { return RowHolder; }
	int32 NumRowPlaces() const { return RowPlaces.Num(); }
	TSharedPtr<SPersonalUIItemSlot> GetRowPlace(int32 Index) const { return RowPlaces.IsValidIndex(Index) ? RowPlaces[Index] : nullptr; }
	/** The pack at a place of the row (0: none). */
	int32 GetRowPack(int32 Index) const { return RowPacks.IsValidIndex(Index) ? RowPacks[Index] : 0; }
	/** The line under the row, pixels in the window: its row of the thin line's color (the dark edge is the row under it). */
	FIntRect GetLinePx() const { return LinePx; }
	/** How many times the row was built (tests). */
	int32 GetRowsBuilt() const { return RowsBuilt; }

	/** What is at a point (desktop pixels) of the window, as a drop target; false when the point is not on it (bBlockGround: its ground is the pack). */
	bool TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out, bool bBlockGround = false) const;
	/** Tests: a press and release on an item's slot as the mouse gives them. */
	void PressItemForTests(int32 Guid, bool bCtrl, bool bShift);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Build();
	void BuildSlot(int32 Slot);
	/** The name in the head, or Rename Pack's field in its place. */
	void BuildName();
	FIntRect NameRectNow() const;
	void LayoutAll();
	bool IsChromeShown() const;
	/** Interface Scale changed: everything (slots, icons, name, buttons, layout) built again at the new step, at once. */
	void RebuildForStep();
	/** The main pack's window: the packs row from the snapshot (built again only when what it shows changed). */
	void BuildRow(const FPersonalUIBackpackSnapshot& Snapshot);

	int32 Pack = 0;
	/** The side pack shown in place of the main pack's slots (0: none) and the title (the shown pack's name, what Rename Pack here
	 *  renames). */
	int32 SidePack = 0;
	FString TitleName;
	TSharedPtr<SPersonalUIPxCanvas> RowCanvas;
	TSharedPtr<SWidget> RowHolder;
	TArray<TSharedPtr<SPersonalUIItemSlot>> RowPlaces;
	TArray<int32> RowPacks;
	/** What the row shows now (its packs, icons, tooltips and places). */
	FString RowShown;
	FIntRect RowPx;
	FIntRect LinePx;
	int32 RowsBuilt = 0;
	FString WindowId;
	FPersonalUIBackpackArt Art;
	TOptional<EPersonalUIPressLook> ForceButtonLook;
	int32 Step = 100;
	FDelegateHandle ScaleChanged;
	FPersonalUIBackpackPack ShownPack;
	FIntPoint Layout = FIntPoint::ZeroValue;
	bool bScroll = false;
	/** Another pack was shown: its slots from the top at the next layout. */
	bool bTopAgain = false;
	bool bFieldShown = false;
	FIntRect NameRect;
	FIntRect HeadRect;
	FIntRect SlotAreaPx;
	int32 SlotsBuilt = 0;
	mutable double LastPaintTime = 0.0;

	TSharedPtr<FPersonalUIBackpackSlotHost> Host;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SWidget> Blocker;
	TSharedPtr<SBox> HeadBox;
	TSharedPtr<SBox> NameBox;
	TSharedPtr<SPersonalUIRightClickBox> NameClick;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SPersonalUIScrollBox> ScrollBox;
	TSharedPtr<SWidget> GridHolder;
	TSharedPtr<SPersonalUIPxCanvas> Grid;
	TArray<TSharedPtr<SBox>> Holders;
	TArray<TSharedPtr<SPersonalUIItemSlot>> Slots;
};

/** The main pack's window: opened from the target window's pack picture, kept per server and character with the open packs. */
namespace PersonalUIPackWindows
{
	/** PackWindow_<id in hex> (the main pack's). */
	FString IdFor(int32 Pack);
	/** The pack of a pack window's id, or 0. */
	int32 PackOf(const FString& Id);

	/** Rows a pack of Slots needs at Cols across. */
	int32 RowsNeeded(int32 Slots, int32 Cols);

	/** The main backpack's id (the player's), or a pack the snapshot has as the main backpack. */
	bool IsMainPack(int32 Pack);
	/** Its places in the packs row, and its size by slots: 8 across, 13 rows at most and at first, 3 at least. */
	inline constexpr int32 RowPlaceCount = 8;
	inline constexpr int32 MainAcross = 8;
	inline constexpr int32 MainDown = 13;
	inline constexpr int32 MainMinDown = 3;
	/** The band the row and its line add above the slots: the row (a slot), 6 css px, the line (1 css px), 6 css px. */
	int32 RowBandPx(int32 Step);
	/** The main pack's window's inside at a step with this many rows (350 by 641 css px at 100% with 13). */
	FIntPoint MainInsidePx(int32 Step, int32 Rows = MainDown);
	/** The rows for a wanted inside height (pixels): whole rows from 3 to 13, never more than MaxInsideY holds. */
	int32 MainRowsFor(int32 Step, int32 WantedInsideY, int32 MaxInsideY);
	/** The slots across for a pack of Slots places at Rows: 8, or 7 beside the scrollbar when they do not all show at 8. */
	int32 MainColumnsFor(int32 Slots, int32 Rows);
	/** The desk's spec for the main pack's window. */
	FPersonalUIWindowSpec MakeSpec(int32 Pack);
	/** The frame (the thin-line and the black outside it), pixels at a step. */
	int32 FramePx(int32 Step);

	bool IsOpen(int32 Pack);
	/**
	 * Opens the main pack's window in front (with its saved place and rows) and keeps it open per character. False when the pack is not
	 * the main pack or is not there (the final testing fixes: a side pack has no window).
	 */
	bool Open(int32 Pack, TOptional<EPersonalUIPressLook> ForceButtonLook = TOptional<EPersonalUIPressLook>());
	/** Closes it. Source: close, escape, command, target bar (the player closed it: it is not opened again at the next login), or hidden. */
	void Close(int32 Pack, const TCHAR* Source);
	TArray<TSharedRef<SPersonalUIPackWindow>> Windows();
	TSharedPtr<SPersonalUIPackWindow> Find(int32 Pack);
	/** The main pack's window, if open. */
	TSharedPtr<SPersonalUIPackWindow> FindMain();

	/** Once a frame: opens the window kept for the character, closes it when its pack is gone, shows the snapshot. */
	void Tick();
	/** The snapshot changed (or a name): the window shows it. */
	void ShowAll();
	void RedrawAll();
	void CloseTips();
	/** Closes the window, keeping it for the next login (logging out, the new interface off, tests). */
	void HideAll();
	/** One log line per open window. */
	FString Describe();
}

/**
 * New interface, stage D4: Rename Pack. A right click on a pack heading's name on the Backpack page (or on the main pack's window's name) opens its menu (Rename Pack);
 * the pack's heading on the page becomes a text field with the name selected (its block opens first). Enter keeps the new name,
 * Escape or a click elsewhere keeps the old one, an empty name goes back to the default; at most 24 characters. Kept with the
 * open packs per server and character; the server knows nothing of it.
 */
namespace PersonalUIPackNames
{
	/** The field in the pack's heading on the Backpack page (bWindow false) or in its window's head (true). */
	void BeginRename(int32 Pack, bool bWindow);
	bool IsRenaming();
	int32 RenamingPack();
	/** The field shows for the pack there (the page's heading or the window's head). */
	bool IsRenamingIn(int32 Pack, bool bWindow);
	/** Enter: keeps the text (empty: the default name). */
	void Commit(const FString& Text);
	/** Escape or a click elsewhere: the old name stays. */
	void Cancel(const TCHAR* Why);
	/**
	 * The field the page puts in the heading (bWindow false: the heading's font, FieldWidthCss wide) or the window in its head
	 * (the head's font, WidthPx wide) while renaming. Pack 0: a field for pictures that renames nothing.
	 */
	TSharedRef<SWidget> MakeField(int32 Pack, const FString& Name, bool bWindow = false, int32 WidthPx = 0);
	TSharedPtr<SEditableText> GetEditable();
	/** The field's width in css px (150 and 6 of padding each side). */
	inline constexpr int32 FieldWidthCss = 162;
}
