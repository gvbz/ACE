#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIItemSlot;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUIScrollbar;
class SPersonalUIWindowButton;
struct FACEWorldObject;
struct FPersonalUIMenuItem;
struct FPersonalUIWindowSpec;

/**
 * New interface, stage G (2026-11-30): the loot window for a corpse and a chest (the texture README's "Server windows, run 1",
 * Loot_Chest and Loot_Menu in serverwindows1_rects.json), in place of retail's. Retail's state stays the source of truth (the open
 * container and the pack it shows are retail's, so the plugins that read them keep working); the window shows it and acts through
 * own steps and retail's own close.
 * - The top row: the container's slot and its side packs (a click shows that pack, as retail), Close at the right. The item row in
 *   its box, scrolled across.
 * - Items: the Backpack's selection rules and marker (a click, Ctrl, Shift); a double click picks one up (retail's rule: onto a
 *   stack it joins, else into a pack with room); a right click opens the menu: Examine, Loot Selected, Loot All, Move to Pack with
 *   the character's packs (the Main pack first, then the side packs by name). Several items go one after another through the step
 *   queue, each after the server's answer; a refusal stops the series and the server's message shows.
 * - Drags: out to the Backpack page, the pack windows and the main pack's window, and in from them (one item, several, a pack),
 *   through own steps (never retail's drop).
 * - Closes by every way retail's does; the server is told on every close (also where retail switched silently: the groundwork).
 * - Mouse look ends when it opens and comes back when it closes, only if it was toggled.
 */
namespace PersonalUILoot
{
	inline const TCHAR* WindowId = TEXT("Loot");
	/** The inside's width it opens at (18 pack places); 2026-11-30: it can be dragged wider by whole slots of 42. */
	inline constexpr float DefaultWidthCss = 900.f;

	/** The menu's rows, in the decided order. */
	enum class ERow : uint8
	{
		Examine,
		LootSelected,
		LootAll,
		MoveToPack,
	};
	const TCHAR* RowText(ERow Row);

	/** Where the window reads and acts: the game's (retail's state and the client), or a test's. */
	struct FSource
	{
		/** Retail's open container (0: none) and the pack it shows (the container or one of its side packs). */
		TFunction<int32()> Container;
		TFunction<int32()> Shown;
		/** Shows a pack of the container, as retail's click on its slot. */
		TFunction<void(int32 Pack)> ShowPack;
		/** Retail's own close (the server is told). */
		TFunction<void()> CloseRetail;
		TFunction<bool(int32 Guid, FACEWorldObject& Out)> Object;
		/** The container's side packs, in order. */
		TFunction<TArray<int32>(int32 Container)> Packs;
		/** A pack's items (not its side packs), in order. */
		TFunction<TArray<int32>(int32 Pack)> Items;
		/** Retail's pickup rule for an item (a stack it joins, else a pack with room): the container and the stack (0: none). */
		TFunction<void(int32 Item, int32& OutContainer, int32& OutMergeTarget)> Pickup;
		/** The client's selected object follows a plain click. */
		TFunction<void(int32 Guid)> Select;
		/** Examine: the appraisal request (the examine window shows the answer). */
		TFunction<void(int32 Guid)> Examine;
	};
	void SetSourceForTests(const FSource* Source);

	// --- What the rows and drags do (no Slate: tests check the steps) ---------------------------------------------------------
	/** Each item as retail's pickup takes it: joining its stack, else into the pack the rule gives, at its end. In the row's order. */
	PersonalUIBackpack::FDropPlan PlanLoot(TConstArrayView<int32> Items);
	/** Each item to the end of a pack of the character's, never joining a stack. */
	PersonalUIBackpack::FDropPlan PlanMoveToPack(TConstArrayView<int32> Items, int32 Pack);
	/** The menu's rows for an item right-clicked (it is selected alone first unless it is selected). */
	TArray<FPersonalUIMenuItem> MenuFor(int32 Guid);
	/** Runs a row as the menu does (Move to Pack with its pack). */
	void PickRow(ERow Row, int32 Pack = 0, int32 RightClicked = 0);
	/** The character's packs for Move to Pack: the Main pack first, then the side packs by name (no foci). */
	TArray<TPair<int32, FString>> MoveTargets();

	// --- The state ----------------------------------------------------------------------------------------------------------
	PersonalUIBackpack::FSelection& Selection();
	/** The items of the pack shown, in the row's order. */
	TArray<int32> RowItems();
	void ItemPressed(int32 Guid, bool bCtrl, bool bShift);
	void ItemClicked(int32 Guid, bool bCtrl, bool bShift);
	void ItemDoubleClicked(int32 Guid);
	/** A click on a pack slot of the top row (the container's: the container). */
	void PackClicked(int32 Pack);
	/** The drag of the selection began on an item (past its threshold). */
	bool BeginDrag(int32 Guid, FVector2D Absolute);

	bool IsOpen();
	/** The window's close (its button, Escape): retail's close, the server told. */
	void CloseByPlayer(const TCHAR* Source);

	void Register();
	void Unregister();
	void Tick(float DeltaTime);
	/** Logging out, the interface switched off: the window closes, nothing is sent. */
	void Reset();
	FString Describe();
	/** The desk's spec (the window's inside: 900 by 138 css px). */
	FPersonalUIWindowSpec MakeSpec();
}

/** The loot window's content. */
class SPersonalUILoot : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUILoot) {}
		/** Pictures: the buttons and slots in this look; the handle as drawn (css px along the bar). */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_ARGUMENT(TOptional<FVector2D>, ForceThumbCss)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** Shows the container and the pack as retail has them (only what changed is built again). */
	void Refresh(bool bForce = false);
	static TSharedPtr<SPersonalUILoot> FindIn(const TSharedPtr<SWidget>& Content);

	// The pieces, for tests and pictures.
	TSharedPtr<SPersonalUIItemSlot> GetContainerSlot() const { return ContainerSlot; }
	int32 NumPackSlots() const { return PackSlots.Num(); }
	TSharedPtr<SPersonalUIItemSlot> GetPackSlot(int32 Index) const { return PackSlots.IsValidIndex(Index) ? PackSlots[Index] : nullptr; }
	int32 NumItemSlots() const { return ItemSlots.Num(); }
	TSharedPtr<SPersonalUIItemSlot> GetItemSlot(int32 Index) const { return ItemSlots.IsValidIndex(Index) ? ItemSlots[Index] : nullptr; }
	TSharedPtr<SPersonalUIItemSlot> FindItemSlot(int32 Guid) const;
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SPersonalUIScrollbar> GetScrollbar() const { return Bar; }
	TSharedPtr<SWidget> GetItemBox() const { return ItemBox; }
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	/** Opens the menu for an item at a point (desktop pixels), as a right click does. */
	void OpenMenu(int32 Guid, FVector2D AbsoluteAt);
	/** The row's scroll offset in pixels. */
	float GetOffsetPx() const { return OffsetPx; }
	void SetOffsetPx(float Px);
	/** Server windows run 2: the first pack place shown, and how many the container has (retail's count). */
	int32 GetPackOffset() const { return PackOffset; }
	int32 GetPackPlaces() const { return PackPlaces; }
	/** The pack places showing: 18 at the default width, one more for each slot the window is wider. */
	int32 VisiblePackPlaces() const;
	int32 GetExtraSlots() const { return ExtraSlots; }
	void SetPackOffset(int32 Offset);
	/** What a drop at a point (desktop pixels) means; false when the point is not on the window. */
	bool TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	void Build();
	FString ShapeNow() const;

	TOptional<EPersonalUIPressLook> ForceLook;
	TOptional<FVector2D> ForceThumbCss;
	int32 BuiltStep = 0;
	FString BuiltShape;
	float OffsetPx = 0.f;
	/** Server windows run 2: the first pack place shown (retail scrolls its pack list by one place). */
	int32 PackOffset = 0;
	int32 PackPlaces = 0;
	/** 2026-11-30: the whole slots the window is wider than its default by. */
	int32 ExtraSlots = 0;
	int32 ContentPx = 0;
	int32 ViewPx = 0;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIItemSlot> ContainerSlot;
	TArray<TSharedPtr<SPersonalUIItemSlot>> PackSlots;
	TArray<int32> PackGuids;
	TArray<TSharedPtr<SPersonalUIItemSlot>> ItemSlots;
	TArray<int32> ItemGuids;
	TSharedPtr<SWidget> ItemBox;
	TSharedPtr<SPersonalUIPxCanvas> RowCanvas;
	TSharedPtr<SWidget> RowClip;
	TSharedPtr<SPersonalUIScrollbar> Bar;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
};
