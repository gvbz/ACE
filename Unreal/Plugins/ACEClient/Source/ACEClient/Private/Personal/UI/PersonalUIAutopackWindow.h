#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIAutopack.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIButton;
class SPersonalUICheck;
class SPersonalUIHeading;
class SPersonalUIListRow;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;
class SPersonalUISelect;
class SPersonalUITabs;
class SPersonalUITextInput;
class SPersonalUIWindow;
class SPersonalUIWindowButton;
struct FPersonalUIWindowSpec;
class SPersonalUIAutopackWindow;

/**
 * New interface, Autopack (plan 41, gvbz 2026-12-08; mock-ups Mockups\Autopack_Window_A.png, _B, _C): the Autopack window, built as
 * Find Target's (PersonalUIFindTargetWindow.h). An ordinary own window (AutopackWindow) that blocks nothing, 882 by 700 css px outside at
 * 100% (658 before plan 57) (the thin frame), not sizable: one folder tab Autopack in the title line as Find Target's (the tab row 6 px under the frame's
 * top, the tab 6 px in, bold 18), Close at the right; no Pin, no title text. Moved by its tab row (standards 4.1), it snaps (4.3),
 * Escape closes it (4.4); its place is kept per computer. Opened and closed by the Backpack's Autopack gem and the key command
 * Autopack (Keybinds group UI, after Hide UI, no key at first); neither acts while Enable Autopack is off.
 * - Every visible edge on the content lines, 16 css px inside the body: the table's top on the top line, the bottom row's foot on the
 *   bottom line, every left and right edge on the same two columns.
 * - The table (an on/off box, #, Rule, Matches cut with ... and its tooltip whole, Backpack): seven rows of 32 (plan 57), the standard scrollbar
 *   only when needed; the head is not clickable. Under it New Rule, Delete Rule, Add Selected Item, Move Up, Move Down, and Import at
 *   the right end, each not available when it cannot act.
 * - Rule (a heading), the name, Backpack (Main Pack, Pack 1 to Pack 8); the conditions box of fixed height, one condition per line
 *   (field, test, value, Remove), Coverage and Equip Slot values as check boxes, the standard scrollbar past four plain lines. Add
 *   Condition at the left (not available at 8), Autopack at the right (the run, PersonalUIAutopackRun).
 * - Standards 3.8: nothing is built again on a change. The rows are made once each (more as the list grows, hidden when it shrinks)
 *   and read their texts from what the window keeps; the editor's pieces and the eight condition lines are made once and set in place.
 */
namespace PersonalUIAutopackWindow
{
	inline constexpr float InsideWidthCss = 874.f;
	inline constexpr float InsideHeightCss = 692.f;
	inline constexpr float TabRowCss = 36.f;
	inline const TCHAR* const WindowId = TEXT("AutopackWindow");
	inline const TCHAR* const TabName = TEXT("Autopack");
	/** The Keybinds entry (group UI, after Hide UI; no key at first): its name and its command id. */
	inline const TCHAR* const KeyLabel = TEXT("Autopack");
	inline const TCHAR* const KeyCommand = TEXT("personal.Autopack");

	bool IsOpen();
	/** The gem and the key command can act: Enable Autopack is on. */
	bool IsAvailable();
	void Open(const TCHAR* Why);
	void Close(const TCHAR* Why);
	void Toggle(const TCHAR* Why);
	/** Enable Autopack switched: off closes the window and ends a run as by Escape. */
	void NoteSwitched(bool bOn);
	FPersonalUIWindowSpec Spec();
	TSharedPtr<SPersonalUIAutopackWindow> Content();

	/** The file picker's answer for the tests: a path, or empty for a picker closed without a file (unset: the real picker). */
	void SetPickerAnswerForTests(TOptional<FString> Path);
	/** Import: the file picker (.utl files), then the file's rules after the existing ones and one chat line. False: no picker opened. */
	bool Import(const TCHAR* Why);
	/**
	 * Long check fixes (plan 46): Clear All asks first, in the question window: Clear all rules?, buttons Clear All and Cancel; Clear
	 * All removes every rule of the character's list. Not available when the list is empty. False when nothing was asked.
	 */
	inline const TCHAR* const ClearAllQuestion = TEXT("Clear all rules?");
	bool CanClearAll();
	bool AskClearAll(const TCHAR* Why);
	/**
	 * The Clear All question is shown now. Cleared however it closes: Clear All, Cancel, Escape, closed without an answer (another
	 * question in its place), the Autopack window closed, a logout (its layer gone).
	 */
	bool IsClearAllAsked();
	/** Closes the Clear All question without an answer, if it is shown (the Autopack window closes). */
	void CloseClearAllQuestion(const TCHAR* Why);
	/** Tests: the question's answer (true: Clear All, false: Cancel) in place of the window; unset: the window. */
	void SetQuestionAnswerForTests(TOptional<bool> bClear);
	/** Tests: the last question asked (empty: none). */
	const FString& LastQuestionForTests();
	/** Long check fixes (plan 46): the # cell's room for the text in pixels at a step (it fits three digits). */
	int32 NumberRoomPx(int32 Step);
	/** Reads a .utl file and adds its rules (the import without the picker). Returns the chat line, or the error. */
	FString ImportFile(const FString& Path, const TCHAR* Why);
	/** The last chat line an import gave (tests and the run). */
	const FString& LastImportLine();
	/** Tests: closed; the rule it opens on forgotten. */
	void ResetForTests();
}

class SPersonalUIAutopackWindow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIAutopackWindow) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPersonalUIAutopackWindow() override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	// --- The table and the editor ---
	int32 GetSelected() const { return Selected; }
	void SelectRule(int32 Index, const TCHAR* Source);
	bool CanNewRule() const;
	bool CanDeleteRule() const;
	bool CanAddSelectedItem() const;
	bool CanMoveUp() const;
	bool CanMoveDown() const;
	bool CanImport() const;
	bool CanAddCondition() const;
	bool CanRun() const;
	void NewRule(const TCHAR* Source);
	void DeleteRule(const TCHAR* Source);
	void AddSelectedItem(const TCHAR* Source);
	void MoveRule(int32 By, const TCHAR* Source);
	void AddCondition(const TCHAR* Source);
	void RemoveCondition(int32 Line, const TCHAR* Source);
	/** A condition line's field (the field drop-down's choice). */
	void SetLineField(int32 Line, PersonalUIAutopack::EField Field, const TCHAR* Source);
	void SetLineTest(int32 Line, int32 TestIndex, const TCHAR* Source);
	void SetLineText(int32 Line, const FString& Text, const TCHAR* Source);
	void SetLineNumber(int32 Line, int32 Number, const TCHAR* Source);
	void SetLineChoice(int32 Line, int32 Index, const TCHAR* Source);
	void SetLineBit(int32 Line, int32 Bit, bool bOn, const TCHAR* Source);
	void SetRuleName(const FString& Name, const TCHAR* Source);
	void SetRulePack(int32 Pack, const TCHAR* Source);

	/** The rows' texts as shown: "[x] 1 Spell Comp | Class: SpellComponent | Pack 1". */
	TArray<FString> RowTexts() const;
	/** The condition lines as shown: "Name matches 'Aegis'", "Coverage is Chest, Upper Arms". */
	TArray<FString> LineTexts() const;
	int32 NumRowWidgets() const { return Rows.Num(); }
	/** How often the window's pieces were made (once; again only on a scale change) and how often rows were added. */
	int32 Builds() const { return BuildCount; }
	int32 RowsMade() const { return RowsMadeCount; }

	// --- Pieces (tests, the console, the run) ---
	TSharedPtr<SWidget> GetPiece(const FString& Name) const;
	TSharedPtr<SPersonalUIButton> GetButton(const FString& Label) const;
	TSharedPtr<SPersonalUITabs> GetTabRow() const { return TabRow; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SPersonalUIScrollBox> GetTableBox() const { return TableBox; }
	TSharedPtr<SPersonalUIScrollBox> GetConditionsBox() const { return CondBox; }
	TSharedPtr<SPersonalUITextInput> GetNameInput() const { return NameInput; }
	TSharedPtr<SPersonalUISelect> GetPackSelect() const { return PackSelect; }
	TSharedPtr<SWidget> GetRow(int32 Index) const;
	TSharedPtr<SPersonalUICheck> GetRowCheck(int32 Index) const;
	TSharedPtr<SWidget> GetMatchesCell(int32 Index) const;
	/** A condition line's pieces: "field", "test", "text", "class", "material", "number", "remove", "part <n>", "slot <n>". */
	TSharedPtr<SWidget> GetLinePiece(int32 Line, const FString& Name) const;
	/** Every placed piece's rectangle in pixels from the inside's top left, by name. */
	const TMap<FString, FIntRect>& GetPlaced() const { return Placed; }
	bool HasKeyboardInside() const;
	/** The drop-down whose list is open now (Backpack or a condition line's), or null. */
	TSharedPtr<SPersonalUISelect> OpenSelect() const;
	/** The Matches tooltip open now (empty: none). */
	const FString& GetOpenTip() const { return OpenTipText; }
	/** Opens a row's Matches tooltip now (tests). */
	bool ShowMatchesTip(int32 Row);

private:
	struct FRowPieces
	{
		TSharedPtr<SPersonalUIListRow> Row;
		TSharedPtr<SPersonalUICheck> Check;
		TSharedPtr<SWidget> Cells[4];
	};
	struct FLinePieces
	{
		TSharedPtr<SPersonalUISelect> Field;
		TSharedPtr<SPersonalUISelect> Test;
		TSharedPtr<SPersonalUITextInput> Text;
		TSharedPtr<SPersonalUISelect> Class;
		TSharedPtr<SPersonalUISelect> Material;
		TSharedPtr<SPersonalUITextInput> Number;
		/** The body parts' boxes (Coverage) and the slots' boxes (Equip Slot). */
		TArray<TSharedPtr<SPersonalUICheck>> PartChecks;
		TArray<TSharedPtr<SPersonalUICheck>> SlotChecks;
		TSharedPtr<SPersonalUIButton> Remove;
		/** What it shows now (a change of field sets its pieces again). */
		int32 ShownField = -1;
		bool bShown = false;
	};

	void Build();
	void Place(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R);
	FIntRect RectCss(float X, float Y, float W, float H) const;
	/** A box across the content (the table, the conditions box) at a top and height, in pixels. */
	FIntRect BoxRectPx(float Y, float H) const;
	TSharedRef<SPersonalUIButton> AddButton(const FString& Text, float X, float Y, float W, TFunction<bool()> Enabled, TFunction<void()> Do);
	void EnsureRows(int32 Count);
	void BuildLine(int32 Line);
	/** Brings the rows, the editor and the condition lines in line with the list (in place). */
	void Refresh();
	void RefreshRows();
	void RefreshEditor();
	void LayoutLines();
	void TickTip(double Now);
	const PersonalUIAutopack::FRule* SelectedRule() const;

	int32 Step = 100;
	int32 BuildCount = 0;
	int32 RowsMadeCount = 0;
	int32 Selected = INDEX_NONE;
	int32 SerialShown = -1;
	int32 SelectedShown = -2;
	bool bTableBarShown = false;
	TSharedPtr<SPersonalUIWindow> Window;
	TSharedPtr<SPersonalUIPxCanvas> Body;
	TSharedPtr<SPersonalUITabs> TabRow;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TMap<FString, FIntRect> Placed;
	TMap<FString, TSharedPtr<SWidget>> Pieces;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	// The table.
	TSharedPtr<SPersonalUIScrollBox> TableBox;
	TSharedPtr<SWidget> TableHead;
	TSharedPtr<SPersonalUIPxCanvas> TableCanvas;
	TArray<FRowPieces> Rows;
	TArray<FText> RowNumber, RowName, RowMatches, RowPack;
	// The editor.
	TSharedPtr<SPersonalUIHeading> RuleHeading;
	TSharedPtr<SPersonalUITextInput> NameInput;
	TSharedPtr<SPersonalUISelect> PackSelect;
	TSharedPtr<SPersonalUIScrollBox> CondBox;
	TSharedPtr<SPersonalUIPxCanvas> CondCanvas;
	FLinePieces Lines[PersonalUIAutopack::MaxConditions];
	// The Matches tooltip.
	TWeakPtr<SWidget> TipOver;
	double TipSince = 0.0;
	bool bTipOpen = false;
	FString OpenTipText;
	FDelegateHandle ScaleChanged;
};
