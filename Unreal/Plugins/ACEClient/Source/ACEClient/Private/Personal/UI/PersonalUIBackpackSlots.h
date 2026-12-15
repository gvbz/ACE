#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackPage.h"

class SPersonalUIItemSlot;
class SPersonalUIMenu;
class SPersonalUIPopupAnchor;
class SWidget;
struct FPersonalUIMenuItem;
enum class EPersonalUISlotKind : uint8;

/**
 * New interface, stage D4: the item slots' pieces shared by the Backpack page and the pack windows (PersonalUIPackWindow.h), so
 * an item acts the same wherever it is drawn: its slot with the stage D3 events, outlines (selected, the drop outline) and the
 * protection mark, its right-click menu, and the one-line tooltips. Each page and each pack window has one host; the actions behind
 * them are PersonalUIBackpackControl.h's.
 */
class FPersonalUIBackpackSlotHost : public TSharedFromThis<FPersonalUIBackpackSlotHost>
{
public:
	FPersonalUIBackpackArt Art;
	/** The Interface Scale step the host's pieces are built for. */
	int32 Step = 100;
	/** Where the menu and the tooltips open (the page's or the window's popup anchor). */
	TSharedPtr<SPersonalUIPopupAnchor> TipAnchor;
	/** The list a click in this host runs along (the Shift range): the page's open blocks, or a pack window's slots. */
	TFunction<TArray<int32>()> ListOrder;

	/**
	 * A slot with its events, outlines and mark: an item's (Guid) selection, the protection mark (bProtectOutline: pack items only)
	 * and the drop outline for the target it is; an empty one clears the selection on a click when bEmptyClears.
	 */
	TSharedRef<SPersonalUIItemSlot> MakeSlot(EPersonalUISlotKind Kind, const FPersonalUIBackpackIcons& Icons, int32 Count, int32 Guid,
		const PersonalUIBackpack::FDropTarget& Target, bool bProtectOutline, bool bEmptyClears);
	FPersonalUIBackpackIcons IconsFor(const FPersonalUIBackpackItem& Item) const;

	/**
	 * 2026-11-30: a pack's place of the packs column, shared by the Backpack page's column and the main pack window's packs row
	 * (PersonalUIPackWindow.h): the pack's icon (the main backpack: always its closed picture), retail's tooltip (Main Pack, or the
	 * name with its items and slots), the blue marker while bMarked says so, a drop target into the pack with its place (Index: 0 the
	 * main backpack, then the side packs), its drop outline, and a side pack's drag (its contents, or the pack to another place).
	 * OnClicked: the column opens or closes the pack's block, the row its window. After-merge build 1: the protection mark while the pack
	 * is protected, and a right click opens OpenPackProtectMenu.
	 */
	TSharedRef<SPersonalUIItemSlot> MakePackPlace(const FPersonalUIBackpackPack& Pack, int32 Index, TAttribute<bool> bMarked, FSimpleDelegate OnClicked);
	/** An empty place of the column (Index: its place; a pack dragged onto it goes last), with Icon (retail's empty pack symbol) or none. */
	TSharedRef<SPersonalUIItemSlot> MakeEmptyPackPlace(int32 Index, const FSlateBrush* Icon);

	/** The item's right-click menu at a point (desktop pixels); it selects the item first unless it is selected. */
	bool OpenMenuFor(int32 Guid, FVector2D Absolute);
	/**
	 * After-merge build 1: a pack's menu at a point: Protect Pack or Unprotect Pack (PersonalUIBackpack::PackProtectRow). Automation build 3
	 * second changes: Examine before it, and alone for a focus (PersonalUIBackpack::PackMenuRows).
	 */
	bool OpenPackProtectMenu(int32 Pack, FVector2D Absolute);
	/** Any menu at a point (the packs column's Rename Pack). */
	bool OpenMenu(TArray<FPersonalUIMenuItem> Items, FVector2D Absolute, int32 MinWidthCss = 150);
	TSharedPtr<SPersonalUIMenu> GetMenu() const;

	void AddTip(const TSharedPtr<SWidget>& Widget, const FString& Text);
	/**
	 * Dragging on the model (2026-12-03): a widget whose tooltip text depends on where the pointer is on it (the model box). Asked
	 * once a frame while the pointer is on it; empty: no tooltip there. A new text starts the delay again, as a new piece does.
	 */
	void AddTipSource(const TSharedPtr<SWidget>& Widget, TFunction<FString()> Text);
	/**
	 * Plan 56 (Hover Descriptions): the item a piece with a tooltip shows, and for a tip source the item where the pointer is. With the
	 * option on, the item's card opens in place of the one-line tooltip, after the same rest and at the same place.
	 */
	void AddTipItem(const TSharedPtr<SWidget>& Widget, int32 Guid);
	void AddTipItemSource(const TSharedPtr<SWidget>& Widget, TFunction<int32()> Guid);
	int32 TipItemFor(const TSharedPtr<SWidget>& Widget) const;
	/** The tooltip, or the item's card (Guid not 0, the option on), for a pointer. */
	void OpenTipOrCard(const FString& Text, int32 Guid, FVector2D Pointer);
	FString TipFor(const TSharedPtr<SWidget>& Widget) const;
	/** Opens a piece's tooltip now, below its bottom left. False when it has none. */
	bool ShowTipFor(const TSharedPtr<SWidget>& Widget);
	void OpenTip(const FString& Text, FVector2D AbsoluteAt);
	void CloseTip();
	const FString& GetOpenTipText() const { return OpenTipText; }
	/** Once a frame: the tooltip of the piece the pointer rests on shows after half a second; none while dragging or with a menu. */
	void TickTips(double Now);

private:
	TArray<TPair<TWeakPtr<SWidget>, FString>> Tips;
	TArray<TPair<TWeakPtr<SWidget>, TFunction<FString()>>> TipSources;
	TArray<TPair<TWeakPtr<SWidget>, int32>> TipItems;
	TArray<TPair<TWeakPtr<SWidget>, TFunction<int32()>>> TipItemSources;
	TWeakPtr<SWidget> TipWidget;
	/** The text of the piece the pointer rests on (a tip source's text changes on the same widget). */
	FString TipText;
	double TipSince = 0.0;
	bool bTipDone = false;
	FString OpenTipText;
	TWeakPtr<SPersonalUIMenu> Menu;
};

namespace PersonalUIBackpack
{
	/** While it lives, a click, a press, a right click or a drag runs along this list (the host's list): stage D4's Shift range. */
	struct FScopedClickList
	{
		explicit FScopedClickList(TArray<int32> Order);
		~FScopedClickList();
	};
	/** The list set by FScopedClickList, else null. */
	const TArray<int32>* ClickList();
}
