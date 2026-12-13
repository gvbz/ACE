#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIButton;
class SPersonalUICheck;
class SPersonalUIItemList;
class SPersonalUIItemSlot;
class SPersonalUIPxCanvas;
class SPersonalUIRecoveryOptions;
class SPersonalUISlider;
class SPersonalUITabs;
class SPersonalUITextInput;
class SPersonalUIWindow;
class SPersonalUIWindowButton;
class STextBlock;

/**
 * New interface, the Shortcut Bars' macro window (the texture README's "The macro window", Macro_New; decided by gvbz, 2026-11-29): the
 * Action Deck's macro editor with all its functions in the new look. A thin-frame window 612 css px wide with its title (New Macro or Edit
 * Macro) and Close, 16 css px inside: Macro Name and the slot's key (Hotkey, as text: keys are set on the Keybinds page); the icon with
 * All Icons (chosen at first) and Your Items and Spells, the search, the grid of 3 by 14, the pages; the commands (ParseMacro's limits and
 * syntax), the extra delay; Assign Function to Slot (since automation build B the function selector below); Save Macro and Cancel. It
 * is modal (on the new interface's modal layer), and the only window the bars open. Since automation build B tabs it is an ordinary own
 * window that blocks nothing (PersonalUIShortcutBars::OpenMacroWindow).
 */
/**
 * Automation build B (gvbz, 2026-12-06; Automation_Set_Plan "The functions" and "Build B"; mock-up Mockups\MacroFunctions_Window.png):
 * the window rebuilt around a function selector.
 * - A heading Assign Custom Macro to Slot above the macro part (as before: name, hotkey, icon, search, grid, pages, commands, delay).
 * - Under Assign Function to Slot one row of the icon list's cells in place of the red buttons: the ten functions of EFunction, each
 *   with its icon and its name as the tooltip; the chosen one's name under the row.
 * - One choice: a macro icon or a function, never both. Choosing a function clears the macro icon and empties the macro part (name,
 *   commands, the delay back to 0); choosing a macro icon, or typing in the name, the commands or the delay, clears the function (the
 *   icon goes back to the main pack's, the default of a new macro). Save Macro saves the one chosen; with neither, as before (a macro).
 * - Function Options under the row, only for a function that has options (Buff Sequence: its Casting Items). The window is as
 *   high as its content.
 * - Titled New Macro for a slot that holds no macro or function, Edit Macro for one that does (Edit Macro... in the slot's menu), which
 *   opens with that function chosen and its options filled in.
 */
/**
 * Automation build B tabs (gvbz, 2026-12-07; Automation_Set_Plan "The macro window's tabs"; mock-up Mockups\MacroTabs_Window.png): folder
 * tabs in the title line, the main menu window's section tab piece in a row of its own (as the vendor window's), Macro then Function, and
 * Close at the right. No title text, no headings over the two parts.
 * - Macro: the macro part as before. Function: the heading Function Type, the selector's cells, the chosen function's name, then Function
 *   Options with the options, only for a function that has options.
 * - Save and Cancel at the bottom right on both tabs. One height on both tabs whatever function is chosen (BodyHeightCss).
 * - It opens on Function for a function's slot, else on Macro; the tab is not kept between openings. A tab change builds nothing: each
 *   tab's pieces are on a page of their own, and the other page is collapsed.
 * - The one choice is unchanged across the tabs; Save saves the one chosen whatever tab shows.
 */
namespace PersonalUIShortcutMacro
{
	/** The window's inside (css px, inside the thin frame): 604 wide, one height (the tab row, the page, Save and Cancel). */
	inline constexpr float BodyWidthCss = 604.f;
	/** Automation build B tabs: the tab row at the top of the inside (the vendor window's: section tabs 2 css px from the top). */
	inline constexpr float TabRowCss = 36.f;
	/**
	 * Automation build B tabs: one height for both tabs: the macro part (its last piece, the delay's input, ends at 575) and Save and Cancel
	 * 16 under it, 16 above the inside's end. The window is 647 css px high outside the thin frame.
	 */
	inline constexpr float BodyHeightCss = 639.f;
	inline constexpr int32 GridColumns = 14;
	inline constexpr int32 GridRows = 3;
	inline constexpr int32 PerPage = GridColumns * GridRows;

	/** Automation build B: the functions of the selector, in its order. */
	enum class EFunction : uint8
	{
		MeleeHigh,
		MeleeMedium,
		MeleeLow,
		MissileHigh,
		MissileMedium,
		MissileLow,
		TargetSelf,
		WandSpell,
		ElementChanger,
		BuffSequence,
		/** Automation build C: the recovery functions (PersonalUIRecovery.h), each with its options. */
		HealthRecovery,
		StaminaRecovery,
		ManaRecovery,
		/** Plan 51: Summon (PersonalUISummon.h), the row's 14th and last cell. */
		Summon,
		Count,
	};
	inline constexpr int32 NumFunctions = int32(EFunction::Count);
	/** "Melee High", ..., "Target Self", "Wand Spell", "Element Changer", "Buff Sequence": the cell's tooltip and the name under the row. */
	const TCHAR* FunctionName(EFunction Function);
	/** The function a slot holds (an attack, Target Self, a wand spell, a Buff Sequence); unset for a macro, an item, a spell, a changer, a blank. */
	TOptional<EFunction> FunctionOf(const PersonalUIShortcuts::FSlot& Slot);
	/** The function has a Function Options part (Buff Sequence; automation build C: the recovery functions). */
	bool HasOptions(EFunction Function);
	/** Automation build C: a recovery function's vital (unset for the others). */
	TOptional<PersonalUIRecovery::EVital> RecoveryVital(EFunction Function);
	/** Automation build B tabs: the window's tabs, in their order. */
	enum class ETab : uint8
	{
		Macro,
		Function,
	};
	/** "Macro", "Function". */
	const TCHAR* TabName(ETab Tab);
	/** The tab the window opens on for a slot: Function for a function's slot (FunctionOf), else Macro (an empty slot, a macro's). */
	ETab TabFor(const PersonalUIShortcuts::FSlot& Slot);
	/** What is chosen in the window. */
	enum class EChoice : uint8
	{
		None,
		Macro,
		Function,
	};

	/** An icon of the picker: its id (0x06...), the names that find it (items and spells with that icon), and an item's type (its ground). */
	struct FIcon
	{
		uint32 Id = 0;
		FString Names;
		int32 ItemType = 0;
	};
	/** Tests: the picker's icons (bAll: All Icons; else Your Items and Spells) from here, in place of the DAT and the client. */
	void SetIconSourceForTests(TFunction<TArray<FIcon>(bool bAll)> Source);
	/** "1 / 7 · 293 Icons". */
	FString PagerText(int32 Page, int32 Pages, int32 Count);
	/** The icons matching a search: the id in hex contains it, or a name does (case ignored). */
	TArray<FIcon> Filter(const TArray<FIcon>& All, const FString& Search);
}

class SPersonalUIShortcutMacroWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIShortcutMacroWindow) : _Place(0), _SlotPage(INDEX_NONE) {}
		SLATE_ARGUMENT(int32, Place)
		/** Page lock: the page of the slot (INDEX_NONE: the page shown when made). Save writes there whatever page shows. */
		SLATE_ARGUMENT(int32, SlotPage)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	int32 GetPlace() const { return Place; }
	/** Page lock: the page the window was opened for. */
	int32 GetSlotPage() const { return SlotPage; }
	bool IsEditing() const { return bEditing; }

	// The fields (tests and the console).
	TSharedPtr<SPersonalUITextInput> GetNameInput() const { return NameInput; }
	TSharedPtr<SPersonalUITextInput> GetSearchInput() const { return SearchInput; }
	TSharedPtr<SPersonalUITextInput> GetCommandsInput() const { return CommandsInput; }
	TSharedPtr<SPersonalUITextInput> GetDelayInput() const { return DelayInput; }
	TSharedPtr<SPersonalUICheck> GetAllRadio() const { return AllRadio; }
	TSharedPtr<SPersonalUICheck> GetYoursRadio() const { return YoursRadio; }
	TSharedPtr<SPersonalUIButton> GetButton(const FString& Label) const;
	const TArray<TSharedPtr<SPersonalUIItemSlot>>& GetGridSlots() const { return GridSlots; }
	TSharedPtr<SPersonalUIItemSlot> GetIconSlot() const { return IconSlot; }
	FString GetHotkeyText() const;
	FString GetPagerText() const;
	FString GetError() const { return Error; }
	TSharedPtr<SPersonalUIWindow> GetWindow() const { return Window; }
	TSharedPtr<SPersonalUIPxCanvas> GetBody() const { return Body; }
	// --- Automation build B tabs -------------------------------------------------------------------------------------------------------
	/** The tab showing. */
	PersonalUIShortcutMacro::ETab GetTab() const { return Tab; }
	/** Shows a tab (a click on it): its page shows, the other is collapsed; nothing is built. */
	void ShowTab(PersonalUIShortcutMacro::ETab InTab, const TCHAR* Source = TEXT("click"));
	/** The tab row (the main menu window's section tabs) and the window's Close at its right. */
	TSharedPtr<SPersonalUITabs> GetTabRow() const { return TabRow; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	/** Each tab's page (the pieces of that tab, over the whole inside). */
	TSharedPtr<SPersonalUIPxCanvas> GetPage(PersonalUIShortcutMacro::ETab InTab) const { return InTab == PersonalUIShortcutMacro::ETab::Macro ? MacroPage : FunctionPage; }
	/** Every placed piece's rectangle in pixels from the body's top left, by a name (tests). */
	const TMap<FString, FIntRect>& GetPlaced() const { return Placed; }
	uint32 GetIcon() const { return Icon; }
	bool IsAll() const { return bAll; }
	int32 GetPage() const { return Page; }
	int32 NumPages() const;
	int32 NumIcons() const { return Filtered.Num(); }
	/** The icons on the page shown. */
	TArray<uint32> PageIcons() const;

	void SetAll(bool bInAll);
	void SetSearch(const FString& Text);
	void TurnPage(int32 Delta);
	/** A macro icon chosen: the function is cleared. */
	void PickIcon(uint32 Id);
	/**
	 * Save (Save Macro before automation build B tabs): the one chosen. A function: put in the slot (Element Changer asks its question first); a macro: as before. False with
	 * the line why when it cannot be saved.
	 */
	bool Save();
	void Cancel(const TCHAR* Source);
	// --- Automation build B: the function selector ------------------------------------------------------------------------------------
	/** A function chosen (a click on its cell): the macro icon's selection is cleared and the macro part emptied. */
	void ChooseFunction(PersonalUIShortcutMacro::EFunction Function);
	PersonalUIShortcutMacro::EChoice GetChoice() const { return Choice; }
	/** The function chosen (unset: none). */
	TOptional<PersonalUIShortcutMacro::EFunction> GetFunction() const;
	/** The selector's cells, in the functions' order. */
	const TArray<TSharedPtr<SPersonalUIItemSlot>>& GetFunctionCells() const { return FunctionCells; }
	/** The chosen function's name under the row (empty: none). */
	FString GetFunctionText() const;
	/** The body's height in pixels now. */
	int32 BodyHeightPx() const;
	/** Buff Sequence's Function Options: its Casting Items (null while another function, or none, is chosen). */
	TSharedPtr<SPersonalUIItemList> GetCastingList() const { return CastingList; }
	/** The Casting Items as they will be saved (the slot's when the window opened, then the list's changes). */
	const TArray<PersonalUIShortcuts::FListItem>& GetCastingItems() const { return CastingDraft; }
	// --- Plan 51 -------------------------------------------------------------------------------------------------------------------------
	/** Auto Buff's Additional Spells and Items (null while another function, or none, is chosen), and the list as it will be saved. */
	TSharedPtr<SPersonalUIItemList> GetAddedList() const { return AddedList; }
	const TArray<PersonalUIShortcuts::FListItem>& GetAddedItems() const { return AddedDraft; }
	/** Summon's Essences, Autofill Spirit and Autofill Spirit Below (null while another function is chosen), and their values to save. */
	TSharedPtr<SPersonalUIItemList> GetEssenceList() const { return EssenceList; }
	TSharedPtr<SPersonalUICheck> GetAutofillCheck() const { return AutofillCheck; }
	TSharedPtr<SPersonalUISlider> GetFillBelowSlider() const { return FillBelowSlider; }
	const TArray<PersonalUIShortcuts::FListItem>& GetEssences() const { return EssenceDraft; }
	bool GetAutofillDraft() const { return bAutofillDraft; }
	int32 GetFillBelowDraft() const { return FillBelowDraft; }
	/** Automation build C: a recovery function's options (null while another function, or none, is chosen). */
	TSharedPtr<SPersonalUIRecoveryOptions> GetRecoveryOptions() const { return RecoveryOptions; }
	/** Automation build C: a recovery function's options and items as they will be saved (the slot's when the window opened, then the changes). */
	const PersonalUIRecovery::FOptions& GetRecoveryDraft(PersonalUIRecovery::EVital Vital) const { return RecoveryDrafts[int32(Vital)]; }
	const TArray<PersonalUIShortcuts::FListItem>& GetRecoveryItemsDraft(PersonalUIRecovery::EVital Vital) const { return RecoveryItemDrafts[int32(Vital)]; }
	/**
	 * After-merge build 4a: Element Changer: the question "Replace slots 1 to 7 of the top row on this page?" (Yes at the left, No at the
	 * right). Yes binds the seven changers (PersonalUIShortcutBars::BindChangers) and closes the window; No changes nothing. Since
	 * automation build B asked by Save with Element Changer chosen.
	 */
	void AskElementChanger();

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	/** A piece placed on a canvas (the body or a tab's page; the same pixels from the body's top left) and kept by its name. */
	void Place_(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R);
	FIntRect RectCss(float X, float Y, float W, float H) const;
	void Refilter();
	void BuildGrid();
	void LoadIcons();
	/** Automation build B: the part under the selector (the name, Function Options), built again when the choice changes. */
	void BuildFunctionPart();
	/** A red button placed on a canvas at R (its height the buttons'), kept by Name (its label when empty). */
	TSharedRef<SPersonalUIButton> AddButton(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Text, const FIntRect& R, bool bLow, TFunction<void()> Do, const FString& Name = FString());
	/** Typing in the name, the commands or the delay: the macro is chosen (the function cleared). */
	void MacroTyped();
	/** The function cleared, a macro chosen; the icon back to the default when none is picked. */
	void ChooseMacro();
	bool SaveFunction();

	int32 Place = 0;
	int32 SlotPage = 0;
	bool bEditing = false;
	int32 Step = 100;
	uint32 Icon = 0;
	int32 IconItemType = 0;
	PersonalUIShortcutMacro::EChoice Choice = PersonalUIShortcutMacro::EChoice::None;
	PersonalUIShortcutMacro::EFunction Function = PersonalUIShortcutMacro::EFunction::Count;
	/** The fields are being set by the window itself (their change is not the player's typing). */
	bool bSettingFields = false;
	TArray<TSharedPtr<SPersonalUIItemSlot>> FunctionCells;
	/** The function part's widgets (removed when it is built again). */
	TArray<TSharedPtr<SWidget>> FunctionPart;
	TArray<FString> FunctionPartNames;
	TSharedPtr<SPersonalUIItemList> CastingList;
	TArray<PersonalUIShortcuts::FListItem> CastingDraft;
	TSharedPtr<SPersonalUIRecoveryOptions> RecoveryOptions;
	/** Plan 51: Auto Buff's Additional Spells and Items; Summon's essences and fill settings (kept while the window is open). */
	TSharedPtr<SPersonalUIItemList> AddedList;
	TArray<PersonalUIShortcuts::FListItem> AddedDraft;
	TSharedPtr<SPersonalUIItemList> EssenceList;
	TSharedPtr<SPersonalUICheck> AutofillCheck;
	TSharedPtr<SPersonalUISlider> FillBelowSlider;
	TSharedPtr<STextBlock> FillBelowValue;
	TArray<PersonalUIShortcuts::FListItem> EssenceDraft;
	bool bAutofillDraft = false;
	int32 FillBelowDraft = 10;
	/** Automation build C: each recovery function's options and items, kept while the window is open (another function chosen meanwhile). */
	PersonalUIRecovery::FOptions RecoveryDrafts[PersonalUIRecovery::NumVitals];
	TArray<PersonalUIShortcuts::FListItem> RecoveryItemDrafts[PersonalUIRecovery::NumVitals];
	bool bAll = true;
	int32 Page = 0;
	FString Search;
	FString Error;
	TArray<PersonalUIShortcutMacro::FIcon> AllIcons;
	TArray<PersonalUIShortcutMacro::FIcon> YourIcons;
	TArray<PersonalUIShortcutMacro::FIcon> Filtered;
	/** The DAT's icon files still to look at (All Icons fills in over a few frames, as the Action Deck's). */
	TArray<uint32> Candidates;
	int32 CandidateAt = 0;
	bool bTestIcons = false;
	FString InitialName;
	FString InitialCommands;
	int32 InitialDelay = 0;
	TMap<FString, FIntRect> Placed;
	TSharedPtr<SPersonalUIWindow> Window;
	TSharedPtr<SPersonalUIPxCanvas> Body;
	PersonalUIShortcutMacro::ETab Tab = PersonalUIShortcutMacro::ETab::Macro;
	TSharedPtr<SPersonalUIPxCanvas> MacroPage;
	TSharedPtr<SPersonalUIPxCanvas> FunctionPage;
	TSharedPtr<SPersonalUITabs> TabRow;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SPersonalUITextInput> NameInput;
	TSharedPtr<SPersonalUITextInput> SearchInput;
	TSharedPtr<SPersonalUITextInput> CommandsInput;
	TSharedPtr<SPersonalUITextInput> DelayInput;
	TSharedPtr<SPersonalUICheck> AllRadio;
	TSharedPtr<SPersonalUICheck> YoursRadio;
	TSharedPtr<SPersonalUIItemSlot> IconSlot;
	TArray<TSharedPtr<SPersonalUIItemSlot>> GridSlots;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	FDelegateHandle ScaleChanged;
};
