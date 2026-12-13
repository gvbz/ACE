#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIControls.h"

class SPersonalUIPxCanvas;
class SPersonalUIServerRow;
class SPersonalUIPopupAnchor;
class SPersonalUITab;
class SPersonalUITabs;
class SPersonalUIButton;
class SPersonalUIWindowButton;
class STextBlock;
struct FPersonalUIWindowSpec;
struct FACEWorldObject;
namespace PersonalUIBackpack { struct FDropTarget; }

/**
 * Housing windows (plan 45, 2026-12-09): the House window, the covenant crystal's panel in the vendor window's look (mock-ups
 * House_Window_*.png). Retail's house offer is the window's model; every press is retail's own step through the friend line
 * (FPersonalNewInterface::RetailHouseAct), so the staging, the splits, the questions and the payment are retail's.
 * - Opens with retail's panel (a use of the crystal) while New Interface is on, and closes with it (Close, Escape, walking out of range,
 *   a vendor, loot, trade or salvage window opening, the server's own close). Mouse look ends when it opens.
 * - Tabs Buy and Maintenance in the title line; Clear Item and Clear List at the left; one red button (Buy House, Pay Maintenance), 150
 *   css px, at the right; the owner line and one line per requirement right-aligned 15 css px left of it, 22 css px apart.
 * - As tall as the vendor's with up to three text lines; 22 css px more for each line over three.
 * - The slot row: the items given; a click selects, a double click or a drag out of the row takes the item out; items come in by a drag
 *   from the Backpack page, a pack window or the main pack's window, several selected items, a whole pack (its protected items left out),
 *   or part of a stack (the split box).
 */
namespace PersonalUIHouse
{
	inline const TCHAR* WindowId = TEXT("House");
	/** The vendor window's row: this many whole slots at every step. */
	inline constexpr int32 SlotsShown = 21;
	/** The payment button's width, css px at 100%. */
	inline constexpr float PayWidthCss = 150.f;
	/** The text lines' pitch and the room between them and the button, css px. */
	inline constexpr float LinePitchCss = 22.f;
	inline constexpr float TextGapCss = 15.f;
	/** The amount given: green when it reaches the requirement, yellow when short (gvbz, 2026-12-09). */
	FLinearColor EnoughColor();
	FLinearColor ShortColor();
	/** The text lines: the owner line, then one per requirement. */
	int32 TextLines(const FPersonalNewInterface::FRetailHouse& H);
	/** The inside's height in css px: the vendor's 204 with up to three text lines; 22 more for each line over three. */
	float InsideHeightCss(int32 TextLines);
	/** The window's inside in pixels at a step (the vendor's width; the height above). */
	FIntPoint InsidePx(int32 Step, int32 TextLines);

	/** Where the window's model comes from: retail in the game, made up in tests. */
	struct FSource
	{
		TFunction<bool(FPersonalNewInterface::FRetailHouse&)> Read;
		TFunction<void(FPersonalNewInterface::EHouseAct, int32, int32)> Act;
		TFunction<bool(int32, FACEWorldObject&)> Object;
		TFunction<void(int32)> Examine;
	};
	void SetSourceForTests(const FSource* Source);

	/** A line's parts and their colors, left to right (the window right-aligns them). */
	struct FPart
	{
		FString Text;
		FLinearColor Color;
	};
	/** The owner line: Owner: and the name in green, or None in grey. */
	TArray<FPart> OwnerLine(const FPersonalNewInterface::FRetailHouse& H);
	/** A requirement line: <given> (green when enough, yellow when short) / <required> <name>, numbers with thousands separators. */
	TArray<FPart> RequirementLine(const FPersonalNewInterface::FRetailHouseLine& Line);
	/** The buttons and whether each can do anything now: Clear Item, Clear List, then Buy House or Pay Maintenance. */
	TArray<TPair<FString, bool>> ButtonsFor(const FPersonalNewInterface::FRetailHouse& H);
	/** The payment button's label on the tab shown. */
	FString PayLabel(const FPersonalNewInterface::FRetailHouse& H);

	void Press(const FString& Button);
	void PickTab(int32 Tab);
	void ItemClicked(int32 Guid);
	/** As retail's double click on a slot: the item comes out of the row. */
	void ItemDoubleClicked(int32 Guid);
	/** An item of the row let go somewhere (dragged out): taken out of the row unless let go on the window itself. */
	void RowItemDropped(int32 Guid, const PersonalUIBackpack::FDropTarget& Where);
	/** The player closes it (Close or Escape): retail's close. */
	void CloseByPlayer(const TCHAR* Source);

	bool IsOpen();
	void Register();
	void Unregister();
	void Tick(float DeltaTime);
	void Reset();
	FString Describe();
	FPersonalUIWindowSpec MakeSpec();
}

class SPersonalUIHouse : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIHouse) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_ARGUMENT(TOptional<FVector2D>, ForceThumbCss)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Refresh(bool bForce = false);
	static TSharedPtr<SPersonalUIHouse> FindIn(const TSharedPtr<SWidget>& Content);

	// The pieces, for tests, pictures and the console's where.
	TSharedPtr<SPersonalUITab> GetTab(int32 Index) const { return TabWidgets.IsValidIndex(Index) ? TabWidgets[Index] : nullptr; }
	TSharedPtr<SPersonalUIServerRow> GetRow() const { return Row; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SPersonalUIButton> GetButton(const FString& Label) const;
	/** Whether a button can be used now (as it is drawn). */
	bool CanPress(const FString& Label) const { return ButtonCan.FindRef(Label); }
	/** A text line as shown (its parts joined): 0 the owner line, then the requirements. */
	FString GetLineShown(int32 Index) const;
	/** The colors of a line's parts as shown. */
	TArray<FLinearColor> GetLineColors(int32 Index) const;
	int32 NumLinesShown() const { return LineBlocks.Num(); }
	/** The owner's name was cut with an ellipsis (the tooltip shows it whole). */
	bool IsOwnerCut() const { return bOwnerCut; }
	FString GetOwnerTip() const { return OwnerTip; }
	/** The owner line's piece (its tooltip opens over it). */
	TSharedPtr<SWidget> GetOwnerPiece() const { return OwnerPiece; }
	void ShowOwnerTip(bool bShow);
	int32 GetBuildCount() const { return BuildCount; }
	void OpenMenu(int32 Guid, FVector2D AbsoluteAt);
	bool TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const;

private:
	void Build();
	FString ShapeNow() const;

	TOptional<EPersonalUIPressLook> ForceLook;
	TOptional<FVector2D> ForceThumbCss;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<SPersonalUITabs> TabRow;
	TArray<TSharedPtr<SPersonalUITab>> TabWidgets;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SPersonalUIServerRow> Row;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	TMap<FString, bool> ButtonCan;
	/** Each line's text blocks, in order (0 the owner line). */
	TArray<TArray<TSharedPtr<STextBlock>>> LineBlocks;
	TSharedPtr<SWidget> OwnerPiece;
	FString OwnerTip;
	bool bOwnerCut = false;
	FString BuiltShape;
	int32 BuiltStep = 0;
	int32 BuiltLord = 0;
	bool bBuiltRent = false;
	int32 BuildCount = 0;
};
