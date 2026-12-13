#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIRecoveryOptions.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIButton;
class SPersonalUICheck;
class SPersonalUIItemList;
class SPersonalUIListRow;
class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;
class SPersonalUISlider;

/**
 * New interface, automation build C (gvbz, 2026-12-07; mock-up Mockups\RecoveryOptions_Window_3.png): a recovery function's Function
 * Options in the macro window, under the heading, 572 css px wide, RecoveryOptionsLayout::HeightCss high:
 * - One row of sliders, each with its label above, its track and its value in green at the track's right: Combat Threshold, Non-Combat
 *   Threshold, and on Health Recovery Emergency Below.
 * - Recovery Priority: a list box of five rows (the method; On in green or Off in grey at the right; rows of the standard 32) with Move Up,
 *   Move Down and Turn On or Off one under the other at its right, each not available when it cannot act; on Health Recovery two radio
 *   buttons, Normal and Emergency, beside the label choose which of its two lists the box shows and the buttons act on.
 * - Recovery Items: the standard item list with the buttons at its right (Add Selected Item, Remove), no default, the kind in grey.
 * - No hint or help text. It works on a copy and tells of each change (OnChanged); nothing is built per frame, the rows only when a
 *   button or a radio button changes them.
 */
namespace PersonalUIRecoveryLayout
{
	/** Css px from the piece's top left. */
	inline constexpr float SliderPitch = 196.f;
	inline constexpr float SliderWidth = 180.f;
	inline constexpr float TrackWidth = 140.f;
	inline constexpr float TrackY = 23.f;
	inline constexpr float PriorityY = 60.f;
	inline constexpr float RadiosX = 150.f;
	inline constexpr float RadioGap = 22.f;
	inline constexpr float BoxY = PriorityY + 24.f;
	inline constexpr float RowCss = 32.f;
	inline constexpr int32 Rows = 5;
	inline constexpr float BoxH = RowCss * Rows;
	inline constexpr float ButtonW = 189.f;
	inline constexpr float ButtonGap = 7.f;
	inline constexpr float ItemsLabelY = BoxY + BoxH + 16.f;
	inline constexpr float ItemsY = ItemsLabelY + 24.f;
	inline constexpr float WidthCss = 572.f;
	inline constexpr float HeightCss = ItemsY + 96.f;
	inline constexpr const TCHAR* PriorityLabel = TEXT("Recovery Priority");
	inline constexpr const TCHAR* ItemsLabel = TEXT("Recovery Items");
	inline constexpr const TCHAR* MoveUpButton = TEXT("Move Up");
	inline constexpr const TCHAR* MoveDownButton = TEXT("Move Down");
	inline constexpr const TCHAR* ToggleButton = TEXT("Turn On or Off");
	inline constexpr const TCHAR* CombatLabel = TEXT("Combat Threshold");
	inline constexpr const TCHAR* NonCombatLabel = TEXT("Non-Combat Threshold");
	inline constexpr const TCHAR* EmergencyLabel = TEXT("Emergency Below");
}

class SPersonalUIRecoveryOptions : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIRecoveryOptions) : _Vital(PersonalUIRecovery::EVital::Health) {}
		SLATE_ARGUMENT(PersonalUIRecovery::EVital, Vital)
		SLATE_ARGUMENT(PersonalUIRecovery::FOptions, Options)
		SLATE_ARGUMENT(TArray<PersonalUIShortcuts::FListItem>, Items)
		/** After each change (GetOptions and GetItems have them). */
		SLATE_EVENT(FSimpleDelegate, OnChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	PersonalUIRecovery::EVital GetVital() const { return Vital; }
	const PersonalUIRecovery::FOptions& GetOptions() const { return Options; }
	const TArray<PersonalUIShortcuts::FListItem>& GetItems() const;
	/** The list Recovery Priority shows (Normal on Stamina and Mana Recovery). */
	PersonalUIRecovery::EList GetShownList() const { return Shown; }
	void ShowList(PersonalUIRecovery::EList List);
	/** The selected row of the list shown (INDEX_NONE: none). */
	int32 GetSelectedRow() const;
	void SelectRow(int32 Index);
	bool CanMoveUp() const;
	bool CanMoveDown() const;
	bool CanToggle() const;
	/** The three buttons' actions on the selected row; false when they cannot act. */
	bool MoveUp();
	bool MoveDown();
	bool Toggle();
	/** A slider's value set (a drag; tests): snapped to its range in steps of 5. */
	void SetThreshold(const FString& Label, float Value);

	TSharedPtr<SPersonalUIButton> GetButton(const FString& Label) const;
	TSharedPtr<SPersonalUISlider> GetSlider(const FString& Label) const;
	TSharedPtr<SPersonalUICheck> GetRadio(PersonalUIRecovery::EList List) const;
	TSharedPtr<SPersonalUIItemList> GetItemList() const { return ItemList; }
	const TArray<TSharedPtr<SPersonalUIListRow>>& GetRows() const { return Rows; }
	/** The rows' texts as shown: "Healing Kit On", ... (tests and the console). */
	TArray<FString> RowTexts() const;
	/** The pieces' rectangles in pixels from the piece's top left, by name (tests). */
	const TMap<FString, FIntRect>& GetPlaced() const { return Placed; }

private:
	void BuildRows();
	void Changed(const FString& What);
	void Place(const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R);
	FIntRect RectCss(float X, float Y, float W, float H) const;
	int32* ThresholdOf(const FString& Label);

	PersonalUIRecovery::EVital Vital = PersonalUIRecovery::EVital::Health;
	PersonalUIRecovery::FOptions Options;
	PersonalUIRecovery::EList Shown = PersonalUIRecovery::EList::Normal;
	/** The selected row of each list. */
	int32 Selected[2] = {0, 0};
	FSimpleDelegate OnChanged;
	int32 Step = 100;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIPxCanvas> RowsCanvas;
	TSharedPtr<SPersonalUIScrollBox> Box;
	TArray<TSharedPtr<SPersonalUIListRow>> Rows;
	TSharedPtr<SPersonalUIItemList> ItemList;
	TArray<PersonalUIShortcuts::FListItem> ItemsAtStart;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	TMap<FString, TSharedPtr<SPersonalUISlider>> Sliders;
	TSharedPtr<SPersonalUICheck> Radios[2];
	TMap<FString, FIntRect> Placed;
};
