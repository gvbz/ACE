#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIButton;
class SPersonalUIListRow;
class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;

/**
 * New interface, automation build B (gvbz, 2026-12-06; Automation_Set_Plan "Item lists as one standard piece", as Virindi Tank's): the
 * standard item list, one piece that the functions' options use, each with its own rule of what may be added.
 * - A list box of rows (the item's icon and name; Default in green at the right of the top row) and three buttons under it: Add Selected
 *   Item, Set as Default, Remove; a hint under them.
 * - Add Selected Item adds the one item selected in the Backpack, at the end, when the list's rule takes it and it is not listed yet (an
 *   item is in the list once); otherwise the button is not available. Set as Default moves the selected row to the top; Remove takes it off.
 * - The top row is the default. A listed item that is not carried stays, drawn not available.
 * - The list belongs to whoever keeps it (a Buff Sequence slot keeps its Casting Items, PersonalUIShortcuts::FSlot::CastingItems); the
 *   widget works on a copy and tells of each change (OnChanged).
 * Its first use: Casting Items in a Buff Sequence's Function Options (PersonalUIShortcutMacro.cpp), only magic casters.
 * Automation build C (gvbz, 2026-12-07): settings of the piece for Recovery Items, so Casting Items stays as built: the buttons one under
 * the other at the list's right (bButtonsRight), no default (bDefault false: no Set as Default, no Default word, no order to set), a word in
 * grey at a row's right (EndTextOf), the entry made by the list (MakeEntry), which entry an item is (Matches: a kit's row stands for its
 * class) and whether an entry is carried (IsEntryCarried). No help text on window pages (gvbz, 2026-12-07): the hint under Casting
 * Items is gone; its place is kept, so the list and its three buttons stay where they are.
 */
namespace PersonalUIItemList
{
	using PersonalUIShortcuts::FListItem;
	/** What a list takes (its own rule). */
	using FRule = TFunction<bool(const FACEWorldObject& Item)>;

	/** An entry for an item: its id, class, name and look. */
	FListItem FromObject(const FACEWorldObject& Item);
	/** The entry of an item (INDEX_NONE: not listed). */
	int32 IndexOf(const TArray<FListItem>& List, int32 Guid);
	/** At the end; false when it is listed already (or has no id). */
	bool Add(TArray<FListItem>& List, const FListItem& Item);
	/** The entry at Index to the top (the default); false when it is there already or Index is not an entry. */
	bool SetDefault(TArray<FListItem>& List, int32 Index);
	bool Remove(TArray<FListItem>& List, int32 Index);
	/** The first entry, the default first, whose item IsCarried; INDEX_NONE for none. */
	int32 FirstCarried(const TArray<FListItem>& List, TFunctionRef<bool(int32 Guid)> IsCarried);

	// --- Casting Items (a Buff Sequence's Function Options) ---------------------------------------------------------------------------
	/** Only a magic caster (the item type's caster bit) can be added. */
	bool IsCaster(const FACEWorldObject& Item);
	inline constexpr const TCHAR* CastingItemsLabel = TEXT("Casting Items");

	inline constexpr const TCHAR* DefaultWord = TEXT("Default");
	inline constexpr const TCHAR* AddButton = TEXT("Add Selected Item");
	inline constexpr const TCHAR* DefaultButton = TEXT("Set as Default");
	inline constexpr const TCHAR* RemoveButton = TEXT("Remove");

	/** The one item selected in the Backpack (false: none, or more than one); the game's, or the test's. */
	bool SelectedItem(FACEWorldObject& Out);
	void SetSelectionForTests(TFunction<bool(FACEWorldObject& Out)> Source);
	/**
	 * Plan 51: the spell selected in the Spellbook (PersonalUISpells::SelectedSpell): the front main menu window's, else another open
	 * window's Spellbook selection; 0 for none. The game's, or the test's.
	 */
	int32 SelectedSpell();
	void SetSpellSelectionForTests(TFunction<int32()> Source);
	/** Plan 51: a spell row for a spell: its id, its name from the game's data. */
	FListItem FromSpell(int32 Spell);
	/** Plan 51: Additional Spells and Items' words at a row's right. */
	inline constexpr const TCHAR* SpellWord = TEXT("Spell");
	inline constexpr const TCHAR* ItemWord = TEXT("Item");
	inline constexpr const TCHAR* NotCarriedWord = TEXT("Not Carried");
	/** Plan 51: the word at a row's right of Additional Spells and Items: Spell; Item, or Not Carried for an item not carried. */
	FString AddedWordOf(const FListItem& Entry);

	// --- Layout (css px at 100%) ----------------------------------------------------------------------------------------------------
	/** List rows of 32, three shown (the standard bar when there are more); the buttons 8 under the box; the hint 8 under them, two lines of 21. */
	inline constexpr float RowCss = 32.f;
	inline constexpr int32 RowsShown = 3;
	inline constexpr float IconCss = 24.f;
	inline constexpr float GapCss = 8.f;
	inline constexpr float HintLinesCss = 42.f;
	inline constexpr float BoxCss = RowCss * RowsShown;
	/** The piece's height: the box, the buttons and the hint. */
	inline constexpr float HeightCss = BoxCss + GapCss + 32.f + GapCss + HintLinesCss;
	/** Automation build C: the buttons at the right: 189 wide, 7 from the box, 8 apart; the piece is as high as the box. */
	inline constexpr float SideButtonCss = 189.f;
	inline constexpr float SideGapCss = 7.f;
	inline constexpr float SideHeightCss = BoxCss;
	/**
	 * Auto Buff fixes (2026-12-13): the box's height in px at a step: its css height, or its rows' when they are taller (each row rounded
	 * on its own: at 80% the box is 77 and three rows 78, which showed the bar), so the box always holds its rows whole.
	 */
	int32 BoxPx(int32 Step);
}

class SPersonalUIItemList : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIItemList) : _WidthCss(572), _bButtonsRight(false), _bDefault(true) {}
		SLATE_ARGUMENT(TArray<PersonalUIShortcuts::FListItem>, Items)
		/** What may be added. */
		SLATE_ARGUMENT(PersonalUIItemList::FRule, Rule)
		/** Whether a listed item is carried (unset: all are). */
		SLATE_ARGUMENT(TFunction<bool(int32 Guid)>, IsCarried)
		SLATE_ARGUMENT(FString, Hint)
		SLATE_ARGUMENT(int32, WidthCss)
		/** Automation build C: Add Selected Item and Remove one under the other at the list's right (Recovery Items). */
		SLATE_ARGUMENT(bool, bButtonsRight)
		/** Automation build C: false: no default (no Set as Default, no Default word). */
		SLATE_ARGUMENT(bool, bDefault)
		/** Automation build C: a row's word at its right, in grey (unset: none). */
		SLATE_ARGUMENT(TFunction<FString(const PersonalUIShortcuts::FListItem&)>, EndTextOf)
		/** Automation build C: the entry made for an item added (unset: FromObject). */
		SLATE_ARGUMENT(TFunction<PersonalUIShortcuts::FListItem(const FACEWorldObject&)>, MakeEntry)
		/** Automation build C: the entry an item is (unset: the same id); an item already listed so is not added. */
		SLATE_ARGUMENT(TFunction<bool(const PersonalUIShortcuts::FListItem&, const FACEWorldObject&)>, Matches)
		/** Automation build C: whether an entry is carried (unset: IsCarried by its id). */
		SLATE_ARGUMENT(TFunction<bool(const PersonalUIShortcuts::FListItem&)>, IsEntryCarried)
		/**
		 * Plan 51: spells may be added too: the middle button is Add Selected Spell (with no default), which adds the Spellbook's selected
		 * spell when SpellRule takes it and it is not listed yet. A spell row shows the spell's icon and name.
		 */
		SLATE_ARGUMENT(TFunction<bool(int32 Spell)>, SpellRule)
		/** After each change (GetItems has the list). */
		SLATE_EVENT(FSimpleDelegate, OnChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	const TArray<PersonalUIShortcuts::FListItem>& GetItems() const { return Items; }
	/** The selected row (INDEX_NONE: none). */
	int32 GetSelected() const { return Selected; }
	void Select(int32 Index);
	/** The Backpack's selected item can be added now. */
	bool CanAdd() const;
	bool CanSetDefault() const { return bDefault && Selected > 0 && Selected < Items.Num(); }
	/** Plan 51: the Spellbook's selected spell can be added now. */
	bool CanAddSpell() const;
	bool AddSelectedSpell();
	bool CanRemove() const { return Items.IsValidIndex(Selected); }
	/** The three buttons' actions; false when they cannot act. */
	bool AddSelected();
	bool SetDefaultSelected();
	bool RemoveSelected();
	/** Whether a listed item is carried (the rows' look). */
	bool IsCarried(int32 Guid) const;
	/** Automation build C: whether an entry is carried (IsEntryCarried, else IsCarried by its id). */
	bool IsEntryCarried(const PersonalUIShortcuts::FListItem& Entry) const;
	/** Automation build C: the index of the entry an item is (INDEX_NONE: not listed). */
	int32 IndexOfItem(const FACEWorldObject& Item) const;

	TSharedPtr<SPersonalUIButton> GetButton(const FString& Label) const;
	const TArray<TSharedPtr<SPersonalUIListRow>>& GetRows() const { return Rows; }
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	/** The pieces' rectangles in pixels from the piece's top left, by name (tests). */
	const TMap<FString, FIntRect>& GetPlaced() const { return Placed; }

private:
	void BuildRows();
	void Changed(const TCHAR* What);

	TArray<PersonalUIShortcuts::FListItem> Items;
	PersonalUIItemList::FRule Rule;
	TFunction<bool(int32)> Carried;
	TFunction<bool(const PersonalUIShortcuts::FListItem&)> EntryCarried;
	TFunction<FString(const PersonalUIShortcuts::FListItem&)> EndTextOf;
	TFunction<PersonalUIShortcuts::FListItem(const FACEWorldObject&)> MakeEntry;
	TFunction<bool(const PersonalUIShortcuts::FListItem&, const FACEWorldObject&)> Matches;
	TFunction<bool(int32)> SpellRule;
	bool bButtonsRight = false;
	bool bDefault = true;
	FSimpleDelegate OnChanged;
	int32 Selected = INDEX_NONE;
	int32 Step = 100;
	int32 WidthCss = 572;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIPxCanvas> Content;
	TSharedPtr<SPersonalUIScrollBox> ScrollBox;
	TArray<TSharedPtr<SPersonalUIListRow>> Rows;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	TMap<FString, FIntRect> Placed;
};
