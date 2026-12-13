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
 * New interface, stage D4: a pack window (decided by gvbz, 2026-11-26; the palette's PackWindow card, the texture README's section
 * "Stage D4", pack_rects.json). One pack on screen, in a stage C window of slots (the desk's rules: moving, resizing by whole
 * slots on every edge and corner, Pin, Quick-show, snapping, Escape), drawn from colors:
 * - the ground (2026-11-29: the stone ground, PersonalUIStoneGround.h, at Pack Window Opacity, 60% by default; was black at 60%), a
 *   1 css px thin-line around it and 1 css px black at 85% outside that (the desk's frame: 2 css px);
 * - 6 css px in at the top, 8 at the sides and the bottom: the head row (24 css px: the pack's name in bold 15/20 gold-100 with
 *   .02em spacing and a black shadow, cut with an ellipsis; Pin and Close, 24 css px, 4 apart), 6 css px, then the slots (40
 *   css px, 2 apart); when the rows do not all fit, the scrollbar (14 css px) 4 css px right of the slots; the wheel scrolls;
 * - pinned: the head (the name, Pin and Close) and the scrollbar are hidden; Quick-show shows them again. 2026-11-29: the ground and
 *   the thin-line stay, over the whole window (before: the ground only, under the head row).
 * - Stage D5 1b, sizes: 2 to 17 slots across and 2 to 17 rows, at least 16 slots showing (the smallest shapes 2 by 8, 8 by 2
 *   and 4 by 4); never more rows than the pack needs at that width, never off the screen. In a narrow window Pin and Close keep
 *   their place and size and the name takes the room left (cut with an ellipsis); under 4 across it has no right-click menu.
 * 2026-11-30 (gvbz): a pack window and the main pack's window have no Pin; the head always shows, a saved pinned state is ignored
 *   (the pinned looks above are no longer used), and Escape never closes them.
 * The slots are the Backpack page's (FPersonalUIBackpackSlotHost): selecting, the menu, dragging, tooltips and outlines act as on
 * the page, with one selection for the page and every pack window; a Shift range runs along this window's slots only.
 *
 * 2026-11-30 (gvbz, MainPack_window.png version A; the texture README's "The main pack's pack window", mainpack_rects.json): the main
 * pack's window has one fixed size, 8 across and 13 rows (102 slots), never sized and never a scrollbar; a saved size is ignored.
 * 6 css px under the head the packs row (8 places on the slot grid: the side packs as the Backpack page's packs column has them, in
 * its order, through the slot host's MakePackPlace; a place with no pack an empty slot), 6 css px under it the line (1 css px of the
 * thin line's color with 1 css px of black at 85% under it, the window's whole inside wide, so it meets the thin line at both sides),
 * 6 css px under the line the slots. A click on a pack opens or closes its own pack window; the blue marker is on while that window is
 * open. Pinned, the row is part of the body and stays.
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
	int32 GetPack() const { return Pack; }
	const FString& GetWindowId() const { return WindowId; }
	TSharedPtr<FPersonalUIBackpackSlotHost> GetHost() const { return Host; }
	/** The pack's items in slot order (the window's list for a Shift range). */
	TArray<int32> ListOrder() const;

	// The pieces, for tests and pictures.
	TSharedPtr<SWidget> GetHead() const { return HeadBox; }
	TSharedPtr<SWidget> GetNameBox() const { return NameBox; }
	/** The piece that takes the right click on the name (null while the field shows). */
	TSharedPtr<SPersonalUIRightClickBox> GetNameClick() const { return NameClick; }
	bool IsFieldShown() const { return bFieldShown; }
	FString GetName() const { return ShownPack.Name; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	/** The whole grid (also the part scrolled out of view). */
	TSharedPtr<SPersonalUIPxCanvas> GetGrid() const { return Grid; }
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	int32 NumSlots() const { return Slots.Num(); }
	TSharedPtr<SPersonalUIItemSlot> GetSlot(int32 Slot) const { return Slots.IsValidIndex(Slot) ? Slots[Slot] : nullptr; }
	/** Stage D5 1b: the slot an item is drawn in, or null. */
	TSharedPtr<SPersonalUIItemSlot> FindItemSlot(int32 Guid) const;
	/** Stage D5 1b: the slot area (the slots showing and the scrollbar's place; pixels in the window), the ground pinned. */
	FIntRect GetSlotAreaPx() const { return SlotAreaPx; }
	/** Stage D5 1c: the unpinned window's outer edge (the thin-line's outer edge; pixels in the window). */
	FIntRect GetLineOuterPx() const;
	/** The ground pinned (2026-11-29): the whole window, as unpinned; only the head is hidden. */
	FIntRect GetPinnedGroundPx() const;
	/** The name takes a right click (Rename Pack): 4 or more across. */
	bool HasNameMenu() const { return NameClick.IsValid(); }
	/** Slots across and rows showing now. */
	FIntPoint GetLayout() const { return Layout; }
	bool IsScrolling() const;
	/** How many slots were built since the window was made (tests). */
	int32 GetSlotsBuilt() const { return SlotsBuilt; }

	// 2026-11-30: the main pack's window.
	bool IsMain() const { return bMain; }
	/** The packs row (null for another pack's window) and its places (8): a pack's place, or an empty slot. */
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
	bool bMain = false;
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

/** The pack windows: one per pack at most, opened from the Pack Window gem, kept per server and character with the open packs. */
namespace PersonalUIPackWindows
{
	/** PackWindow_<id in hex>. */
	FString IdFor(int32 Pack);
	/** The pack of a pack window's id, or 0. */
	int32 PackOf(const FString& Id);

	// The window's size by whole slots (pixels at a step; the inside is the ground, inside the 2 css px frame).
	/** Rows a pack of Slots needs at Cols across. */
	int32 RowsNeeded(int32 Slots, int32 Cols);
	/** The inside for slots across and rows showing: the scrollbar's room when the rows showing are fewer than the pack needs. */
	FIntPoint StepsInsidePx(int32 Step, FIntPoint Steps, int32 Slots);
	/** Stage D5 1b: the limits (slots across, rows, and the slots showing at least). */
	inline constexpr int32 MinAcross = 2;
	inline constexpr int32 MaxAcross = 17;
	inline constexpr int32 MinDown = 2;
	inline constexpr int32 MaxDown = 17;
	inline constexpr int32 MinShowing = 16;
	/** Below this many across the name has no right-click menu (Rename Pack is done from the page's heading). */
	inline constexpr int32 NameMenuAcross = 4;
	/** The fewest rows at a width: 2, and enough for 16 slots showing. */
	int32 MinRowsFor(int32 Across);
	/**
	 * Slots across and rows for a wanted inside (stage D5 1b): 2 to 17 across, 2 to 17 rows, at least 16 showing; never more
	 * rows than the pack needs at that width (which wins over 2 rows and 16 showing for a pack that small), never more than fit
	 * on the screen (when the rows needed for 16 do not fit, the window gets wider). Any wanted size (a saved one too) comes to
	 * the nearest allowed one.
	 */
	FIntPoint InsideToSteps(int32 Step, FIntPoint WantedInsidePx, FIntPoint MaxInsidePx, int32 Slots);
	/** The first time: 8 across, as many rows as the pack needs (2026-11-30: no scrollbar; 17 at most, as the limits). */
	FIntPoint DefaultSteps(int32 Slots);

	// 2026-11-30: the main pack's window.
	/** The main backpack's id (the player's), or a pack the snapshot has as the main backpack. */
	bool IsMainPack(int32 Pack);
	/** Its places in the packs row, and its one size by slots. */
	inline constexpr int32 RowPlaceCount = 8;
	inline constexpr int32 MainAcross = 8;
	inline constexpr int32 MainDown = 13;
	/** The band the row and its line add above the slots: the row (a slot), 6 css px, the line (1 css px), 6 css px. */
	int32 RowBandPx(int32 Step);
	/** The main pack's window's inside at a step (350 by 641 css px at 100%). */
	FIntPoint MainInsidePx(int32 Step);
	/** Forgets the saved sizes of every pack window of this character (they open at DefaultSteps again); how many were forgotten. */
	int32 ResetSizes();
	/** The desk's spec for a pack's window. */
	FPersonalUIWindowSpec MakeSpec(int32 Pack);
	/** The frame (the thin-line and the black outside it), pixels at a step. */
	int32 FramePx(int32 Step);

	bool IsOpen(int32 Pack);
	/** Opens it in front (with its saved place and size) and keeps it open per character. False when the pack is not there. */
	bool Open(int32 Pack, TOptional<EPersonalUIPressLook> ForceButtonLook = TOptional<EPersonalUIPressLook>());
	/**
	 * Closes it. Source: close, escape, gem, console, target bar, packs row (the player closed it: it is not opened again at the next
	 * login), or hidden.
	 */
	void Close(int32 Pack, const TCHAR* Source);
	/** The Pack Window gem. */
	void Toggle(int32 Pack);
	TArray<TSharedRef<SPersonalUIPackWindow>> Windows();
	TSharedPtr<SPersonalUIPackWindow> Find(int32 Pack);

	/** Once a frame: opens the windows kept for the character, closes those of packs no longer there, shows the snapshot. */
	void Tick();
	/** The snapshot changed (or a name): every window shows it. */
	void ShowAll();
	void RedrawAll();
	void CloseTips();
	/** Closes every pack window, keeping them for the next login (logging out, the new interface off, tests). */
	void HideAll();
	/** One log line per open window. */
	FString Describe();
}

/**
 * New interface, stage D4: Rename Pack. A right click on a pack in the Backpack page's packs column opens its menu (Rename Pack);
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
