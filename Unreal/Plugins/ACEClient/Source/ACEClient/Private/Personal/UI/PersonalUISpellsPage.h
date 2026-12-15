#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUISpellsModel.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUICharacterRow;
class SPersonalUICheck;
class SPersonalUIHeading;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;
class SPersonalUITextInput;
struct FSlateBrush;

/** The two pages of the Spells section, in the main menu window's order. */
enum class EPersonalUISpellsPage : uint8
{
	Spellbook,
	Components,
};

/**
 * New interface, stage E2: a spell's row in the Spellbook list (a list row, 32 css px, with the spell's icon, 28 css px). A click
 * selects it; a double click (the second press) puts the spell on the Action Deck; a right click opens its menu; a press that moves
 * past the drag threshold becomes a drag of the spell (it then does not select).
 */
class SPersonalUISpellRow : public SPersonalUIListRow
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISpellRow) {}
		SLATE_ARGUMENT(FText, Text)
		SLATE_ATTRIBUTE(const FSlateBrush*, Icon)
		SLATE_ATTRIBUTE(bool, bSelected)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_EVENT(FSimpleDelegate, OnDoubleClicked)
		SLATE_EVENT(FOnPersonalUIPoint, OnRightClicked)
		SLATE_EVENT(FOnPersonalUIPoint, OnDragBegun)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** Tests and the console: a double click, a right click at a point. */
	void DoubleClick() { OnDoubleClicked.ExecuteIfBound(); }
	void RightClick(FVector2D At) { OnRightClicked.ExecuteIfBound(At); }

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	FSimpleDelegate OnDoubleClicked;
	FOnPersonalUIPoint OnRightClicked;
	FOnPersonalUIPoint OnDragBegun;
	bool bRightDown = false;
	bool bDragging = false;
	FVector2D PressAbs = FVector2D::ZeroVector;
};

/**
 * New interface, stage E2: a page of the Spells section in a main menu window (decided by gvbz on the decision sheet,
 * 2026-11-27; laid out as the palette's cards MenuSpells and MenuComponents and spells_rects.json):
 * - Spellbook: the heading Spells over the list (a scroll box of spell rows, retail's order, the filters applied); right of it
 *   the headings Schools (five check boxes in two columns) and Levels (eight in four columns), and Spell Description over the box
 *   (the inset) with the selected spell: its icon and name, School, Difficulty, Base Mana, Range, Base Duration, the description and
 *   the ingredients. With no spell shown the box is empty.
 * - Components: a scroll box holding the table (its head row Component, Held, Keep stays in place); the groups as headings; each
 *   row the component's icon in a slot, its name, the held count and the Keep field. Right: the heading Components and the toggle
 *   Automatically Buy Spell Components, not available (stage G).
 * It shows the snapshot it is given and builds only what differs.
 */
class SPersonalUISpellsPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISpellsPage) : _Page(EPersonalUISpellsPage::Spellbook) {}
		SLATE_ARGUMENT(FString, WindowId)
		SLATE_ARGUMENT(EPersonalUISpellsPage, Page)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Show(const FPersonalUISpellsSnapshot& Snapshot);
	const FPersonalUISpellsSnapshot& GetShown() const { return Shown; }
	EPersonalUISpellsPage GetPage() const { return Page; }
	const FString& GetWindowId() const { return WindowId; }

	// Spellbook.
	/** The ids the list shows, in order. */
	const TArray<int32>& GetShownIds() const { return RowIds; }
	/** The selected spell (the first shown when none is selected yet; 0 with an empty list). */
	int32 GetSelectedSpell() const;
	const TArray<TSharedPtr<SPersonalUISpellRow>>& GetSpellRows() const { return SpellRows; }
	/** Plan 56: how often the row under the pointer was looked for (tests). */
	int32 GetRowFinds() const { return RowUnder.Finds; }
	TSharedPtr<SPersonalUISpellRow> GetSpellRow(int32 SpellId) const;
	/** The five school check boxes (page order: Creature, Item, Life, War, Void) and the eight level check boxes. */
	const TArray<TSharedPtr<SPersonalUICheck>>& GetSchoolChecks() const { return SchoolChecks; }
	const TArray<TSharedPtr<SPersonalUICheck>>& GetLevelChecks() const { return LevelChecks; }
	/** Plan 46: Self, Other, Harmful, Beneficial. */
	const TArray<TSharedPtr<SPersonalUICheck>>& GetKindChecks() const { return KindChecks; }
	TSharedPtr<SWidget> GetInset() const { return Inset; }
	TSharedPtr<SWidget> GetInsetIcon() const { return InsetIcon; }
	TSharedPtr<SWidget> GetInsetName() const { return InsetName; }
	const TArray<TSharedPtr<SPersonalUICharacterRow>>& GetInsetRows() const { return InsetRows; }
	/** The description and the ingredients (their boxes, and their texts as shown). */
	TSharedPtr<SWidget> GetDescriptionBox() const { return DescriptionBox; }
	TSharedPtr<SWidget> GetIngredientsBox() const { return IngredientsBox; }
	FString GetDescriptionText() const { return ShownDetails.Description; }
	FString GetIngredientsText() const { return ShownDetails.Ingredients; }
	/**
	 * 2026-11-28: the Spell Description box runs from under its heading to the bottom line at every text length; what it shows (the
	 * icon and name, the five rows, the description and the ingredients) scrolls inside it, with the wheel and a scrollbar like a
	 * scroll box's, shown only when the text is longer than the box.
	 */
	TSharedPtr<SPersonalUIScrollBox> GetDescriptionScroll() const { return DescriptionScroll; }
	const FPersonalUISpellDetails& GetShownDetails() const { return ShownDetails; }
	/** The open right-click menu, or null. */
	TSharedPtr<SPersonalUIMenu> GetMenu() const;
	/** Opens a spell's right-click menu at a point (selects it first). */
	void OpenSpellMenu(int32 SpellId, FVector2D At);
	/** Stage E2 1b: scrolls the list so a spell's row is in view (a learned spell, as retail reveals it). */
	void RevealSpell(int32 SpellId);
	/** Stage E2 1b: the box follows a selection made from outside the page (a learned spell): rebuilt when it shows another spell. */
	void SyncSelection();

	// Components.
	TSharedPtr<SWidget> GetTableHead() const { return TableHead; }
	/** The head's three texts' boxes (Component, Held, Keep). */
	const TArray<TSharedPtr<SWidget>>& GetHeadBoxes() const { return HeadBoxes; }
	/** The components in the table, in order (weenie classes). */
	const TArray<int32>& GetComponentIds() const { return ComponentIds; }
	TSharedPtr<SWidget> GetComponentRow(int32 Wcid) const;
	TSharedPtr<SWidget> GetComponentSlot(int32 Wcid) const;
	TSharedPtr<SWidget> GetComponentName(int32 Wcid) const;
	TSharedPtr<SWidget> GetComponentHeld(int32 Wcid) const;
	TSharedPtr<SPersonalUITextInput> GetKeepField(int32 Wcid) const;
	/** What a Keep field does when it is committed (Enter, the keyboard lost) or left with Escape (OnCleared: nothing is sent). */
	void OnKeepCommitted(int32 Wcid, const FString& Text, ETextCommit::Type Type);
	TSharedPtr<SWidget> GetToggle() const { return Toggle; }
	TSharedPtr<SWidget> GetToggleLabel() const { return ToggleLabel; }
	/** Automation build 2 (2026-12-05): the toggle is available; on or off per character (PersonalUIAuto). */
	bool IsToggleAvailable() const { return true; }
	bool IsToggleOn() const;
	/** Tests: a click on the toggle. */
	void ClickToggleForTests();
	/** The toggle's tooltip text. */
	static const TCHAR* ToggleTipText();
	bool IsToggleTipOpen() const { return bToggleTipOpen; }

	// Both.
	TSharedPtr<SPersonalUIPxCanvas> GetCanvas() const { return Canvas; }
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	const TArray<TSharedPtr<SPersonalUIHeading>>& GetHeadings() const { return Headings; }
	const TArray<FString>& GetHeadingTexts() const { return HeadingTexts; }
	/** Tests: rows built so far (each list rebuild adds its rows). */
	int32 GetRowsBuilt() const { return RowsBuilt; }
	/** Tests: the check boxes' labels and the table head's texts show this text (HHHH, to measure the capitals); empty: their own. */
	static void SetLabelsForTests(const FString& Text);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	void BuildSpellbook();
	void BuildSpellList();
	void BuildInset();
	void BuildComponents();
	void BuildComponentTable();
	void SelectSpell(int32 SpellId);
	FIntRect RectCss(float X, float Y, float W, float H) const;
	/** The table's shape: headings as "#<name>", components as their weenie class. */
	TArray<FString> TableShape(const FPersonalUISpellsSnapshot& S) const;

	FString WindowId;
	EPersonalUISpellsPage Page = EPersonalUISpellsPage::Spellbook;
	int32 Step = 100;
	FPersonalUISpellsSnapshot Shown;
	int32 RowsBuilt = 0;

	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIPopupAnchor> MenuAnchor;
	TWeakPtr<SPersonalUIMenu> Menu;
	TSharedPtr<SPersonalUIScrollBox> ScrollBox;
	TArray<TSharedPtr<SPersonalUIHeading>> Headings;
	TArray<FString> HeadingTexts;

	// Spellbook.
	TArray<int32> RowIds;
	TArray<FPersonalUISpell> BuiltSpells;
	TArray<TSharedPtr<SPersonalUISpellRow>> SpellRows;
	TArray<TSharedPtr<SPersonalUICheck>> SchoolChecks;
	TArray<TSharedPtr<SPersonalUICheck>> LevelChecks;
	TArray<TSharedPtr<SPersonalUICheck>> KindChecks;
	TSharedPtr<SWidget> Inset;
	TSharedPtr<SWidget> InsetIcon;
	TSharedPtr<SWidget> InsetName;
	TArray<TSharedPtr<SPersonalUICharacterRow>> InsetRows;
	TSharedPtr<SWidget> DescriptionBox;
	TSharedPtr<SWidget> IngredientsBox;
	TArray<TSharedPtr<SWidget>> InsetPieces;
	TSharedPtr<SPersonalUIScrollBox> DescriptionScroll;
	int32 BuiltInsetSpell = -1;
	FPersonalUISpellDetails ShownDetails;

	// Components.
	TArray<FString> BuiltTable;
	TArray<int32> ComponentIds;
	TSharedPtr<SWidget> TableHead;
	TArray<TSharedPtr<SWidget>> HeadBoxes;
	TMap<int32, TSharedPtr<SWidget>> ComponentRows;
	TMap<int32, TSharedPtr<SWidget>> ComponentSlots;
	TMap<int32, TSharedPtr<SWidget>> ComponentNames;
	TMap<int32, TSharedPtr<SWidget>> ComponentHeld;
	TMap<int32, TSharedPtr<SPersonalUITextInput>> KeepFields;
	TSharedPtr<SWidget> Toggle;
	TSharedPtr<SWidget> ToggleLabel;
	/** Automation build 2: the toggle's tooltip after half a second over it. */
	void TickToggleTip(double Now);
	double ToggleTipSince = 0.0;
	bool bToggleHovered = false;
	bool bToggleTipOpen = false;
	/** Plan 56: the rest on a spell's row, for its card. The row under the pointer is looked for when the pointer or the list moved. */
	PersonalUIHoverCard::FRowRest RowRest;
	PersonalUIHoverCard::FRowUnder RowUnder;
	uint32 RowsRevision = 0;
	TSharedPtr<SPersonalUIHeading> RightHeading;
	/** The page's height in css px (the window's inside less its tab rows). */
	float PageHeightCss = 614.f;
	/** The page's content area and bottom line (the spacing rule, 2026-11-28). */
	FPersonalUIPageArea Area;
	/** Spellbook and Components: equal halves of the content area with a 24 css px gap (408 at the card's size). */
	float HalfW() const { return (Area.Width() - 24.f) / 2.f; }
	float RightX() const { return Area.Left() + HalfW() + 24.f; }
};
