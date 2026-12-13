#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIControls.h"

class SPersonalUIPxCanvas;
class SPersonalUIServerRow;
class SPersonalUIAmountBox;
class SPersonalUIPopupAnchor;
class SPersonalUITab;
class SPersonalUISelect;
class SPersonalUIButton;
class SPersonalUIWindowButton;
struct FPersonalUIWindowSpec;
struct FACEWorldObject;
namespace PersonalUIBackpack { struct FDropTarget; }

/**
 * New interface, server windows run 2 (2026-11-30): the vendor window (references Vendor_Items, Vendor_Buying, Vendor_Selling; the
 * amount box of the sheet Vendor_amount.png, A). Retail's vendor state is the window's model; every click and button is retail's own
 * step through the friend line (FPersonalNewInterface::RetailVendorAct), so buying, selling, splits, refusals and messages are retail's.
 * - Opens with retail's vendor (every way retail opens it) and closes with it; its own close is retail's (the server told).
 * - Three tabs; the category drop-down lists the categories in stock in retail's order.
 * - A click selects; a double click buys (Items), buys the row (Buying), takes the row out (Selling); a right click opens Examine.
 * - The amount box under the selected item of the Items page for one that can be bought in more than one: retail's starting amount and
 *   limit (its selection's amount); Buy and Add to List use it, and the box closes when they do. Its own piece over the windows
 *   (PersonalUIAmountWindow). None on the Buying and Selling pages.
 * - Drops from the Backpack, the pack windows and the main pack's window go into the sell list by own steps; a sell row dragged out
 *   of the window is taken out of the list.
 */
namespace PersonalUIVendor
{
	inline const TCHAR* WindowId = TEXT("Vendor");
	/**
	 * Fixes before the merge (gvbz, 2026-12-01): the item row shows this many whole slots and nothing of another one, at every step (as
	 * the trade window's slot areas). The window is that much wider: 916 css px inside at 100% (it was 900, with the 21st slot cut off).
	 */
	inline constexpr int32 SlotsShown = 21;
	/** The window's inside in pixels at a step: 14, the row of SlotsShown whole slots, 14 across; 204 css px down. */
	FIntPoint InsidePx(int32 Step);

	/** Where the window's model comes from: retail in the game, made up in tests. */
	struct FSource
	{
		TFunction<bool(FPersonalNewInterface::FRetailVendor&)> Read;
		TFunction<void(FPersonalNewInterface::EVendorAct, int32)> Act;
		TFunction<bool(int32, FACEWorldObject&)> Object;
		TFunction<void(int32)> Examine;
	};
	void SetSourceForTests(const FSource* Source);

	/** The texts of the pages (the references' wording; another currency in its own name). */
	struct FTexts
	{
		FString Name;
		/** The Items page's price: before the price, the price, between, the funds, after (the numbers green). */
		TArray<FString> CostParts;
		/** Buying or Selling: the first line's parts (count and worth green) and the second's (the money green). */
		TArray<FString> LineOne;
		TArray<FString> LineTwo;
	};
	FTexts TextsFor(const FPersonalNewInterface::FRetailVendor& V, const TFunction<bool(int32, FACEWorldObject&)>& Object);
	/** The buttons of the page shown and whether each can do anything now (drawn not available when not). */
	TArray<TPair<FString, bool>> ButtonsFor(const FPersonalNewInterface::FRetailVendor& V);
	/** The row of the page shown: item and amount (the Items page: the stock, amount 0). */
	TArray<TPair<int32, int32>> RowFor(const FPersonalNewInterface::FRetailVendor& V);
	/**
	 * After-merge build 4b: Buy on the Buying tab with an Items-page item selected that is not in the list buys nothing; the window says so
	 * in its first line's place (the vendor window has no notice of its own for a purchase that cannot be made) until the selection, the
	 * tab or another button changes it.
	 */
	inline constexpr const TCHAR* NotInListLine = TEXT("That item is not in the buying list.");
	/** The item the line is shown for now, or 0. */
	int32 NotInListShown(const FPersonalNewInterface::FRetailVendor& V);
	/** A button pressed (its label on the page shown). */
	void Press(const FString& Button);
	void PickTab(int32 Page);
	void PickCategory(int32 OptionIndex);
	void ItemClicked(int32 Guid);
	void ItemDoubleClicked(int32 Guid);
	void SetAmount(int32 Amount);
	/** A sell row let go somewhere (dragged out): taken out of the list unless let go on the window itself. */
	void SellRowDropped(int32 Guid, const PersonalUIBackpack::FDropTarget& Where);
	/** The player closes it (its Close or Escape): retail's close. */
	void CloseByPlayer(const TCHAR* Source);

	bool IsOpen();
	void Register();
	void Unregister();
	void Tick(float DeltaTime);
	void Reset();
	FString Describe();
	FPersonalUIWindowSpec MakeSpec();
}

class SPersonalUIVendor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIVendor) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_ARGUMENT(TOptional<FVector2D>, ForceThumbCss)
	SLATE_END_ARGS()

	virtual ~SPersonalUIVendor() override;
	void Construct(const FArguments& InArgs);
	void Refresh(bool bForce = false);
	static TSharedPtr<SPersonalUIVendor> FindIn(const TSharedPtr<SWidget>& Content);

	// The pieces, for tests and pictures.
	TSharedPtr<SPersonalUITab> GetTab(int32 Index) const { return TabWidgets.IsValidIndex(Index) ? TabWidgets[Index] : nullptr; }
	TSharedPtr<class SPersonalUITabs> GetTabRow() const { return TabRow; }
	TSharedPtr<SPersonalUISelect> GetCategory() const { return Category; }
	TSharedPtr<SPersonalUIServerRow> GetRow() const { return Row; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SPersonalUIButton> GetButton(const FString& Label) const;
	TSharedPtr<SWidget> GetText(const FString& Name) const;
	TSharedPtr<SPersonalUIAmountBox> GetAmountBox() const { return AmountBox; }
	/** Before the merge (2026-12-01): how often the content was built, and how often a new amount set the price text in place (tests). */
	int32 GetBuildCount() const { return BuildCount; }
	int32 GetCostUpdates() const { return CostUpdates; }
	/** Fixes before the merge: how often a new selection set the name, the price and the buttons in place (nothing built). */
	int32 GetSelectionUpdates() const { return SelectionUpdates; }
	/** The Items page's name as shown. */
	FString GetNameShown() const;
	/** Whether a button of the page shown can be used now (as it is drawn). */
	bool CanPress(const FString& Label) const { return ButtonCan.FindRef(Label); }
	/** The Items page's price line as shown (its parts joined). */
	FString GetCostShown() const;
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	void OpenMenu(int32 Guid, FVector2D AbsoluteAt);
	/** Shows the amount box under the selected item now (it shows by itself after the next layout). */
	void PlaceAmountBox();
	/** The amount box open for this item closes and stays closed for it (its amount was used). True when a box was open for it. */
	bool CloseAmountBox(int32 Item);
	/** After-merge build 1: the item was clicked on the Items page. Only this opens its amount box (a closed one too). */
	void AskAmountBox(int32 Item);
	/** The item whose amount box a click on the Items page asked for, or 0 (cleared when the box closes or another page shows). */
	int32 GetAmountAskedFor() const { return AmountAskedFor; }
	/** The item whose amount box is closed (by its close box or by its amount being used), or 0. */
	int32 GetAmountClosedFor() const { return AmountClosedFor; }
	/** Tests: the selected item's slot on screen (desktop pixels), in place of the slot's own painted place. */
	void SetSlotRectForTests(TOptional<FSlateRect> Rect) { SlotRectForTests = Rect; }
	bool TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	void HideAmountBox();
	FString ShapeNow() const;
	/** The Items page's price line for the amount now, set on the texts already there. False: the line's parts changed (build again). */
	bool UpdateCost(const FPersonalNewInterface::FRetailVendor& V);
	/** A new selection (or its limit): the buttons, and on the Items page the name and the price, set in place. False: build again. */
	bool UpdateSelection(const FPersonalNewInterface::FRetailVendor& V);

	TOptional<EPersonalUIPressLook> ForceLook;
	TOptional<FVector2D> ForceThumbCss;
	int32 BuiltStep = 0;
	FString BuiltShape;
	/** The amount the Items page's price line shows, and the line's texts (one per part; null for an empty part). */
	int32 BuiltAmount = 0;
	TArray<TSharedPtr<class STextBlock>> CostBlocks;
	int32 BuildCount = 0;
	int32 CostUpdates = 0;
	int32 SelectionUpdates = 0;
	/** The selection the content shows, and the list it was built for (the row keeps its scroll position while the list is the same). */
	int32 BuiltSelected = 0;
	int32 BuiltSellSelected = 0;
	int32 BuiltAmountMax = 0;
	int32 BuiltVendor = 0;
	int32 BuiltPage = INDEX_NONE;
	int32 BuiltFilter = INDEX_NONE;
	TSharedPtr<class STextBlock> NameBlock;
	TMap<FString, bool> ButtonCan;
	/** The item the amount box is for, and whether it was closed by its close box (it stays closed for that item). */
	int32 AmountFor = 0;
	int32 AmountClosedFor = 0;
	int32 AmountAskedFor = 0;
	/** The step the amount box was made at (its sizes are the step's). */
	int32 AmountStep = 0;
	TOptional<FSlateRect> SlotRectForTests;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TArray<TSharedPtr<SPersonalUITab>> TabWidgets;
	/** Audit fixes 2: the tab row (the main menu window's), with its line. */
	TSharedPtr<class SPersonalUITabs> TabRow;
	TSharedPtr<SPersonalUISelect> Category;
	TSharedPtr<SPersonalUIServerRow> Row;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SPersonalUIAmountBox> AmountBox;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	TMap<FString, TSharedPtr<SWidget>> Texts;
};
