#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIQuestsModel.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIButton;
class SPersonalUICharacterRow;
class SPersonalUIGem;
class SPersonalUIHeading;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;
class SPersonalUISelect;
class SPersonalUITextInput;
class SBox;

/** The three pages of the Quests section, in the main menu window's order. */
enum class EPersonalUIQuestsPage : uint8
{
	Contracts,
	Journal,
	Books,
};

/**
 * New interface, stage E3: a row of a table (.ac-table: the Contracts list, the Journal's Pages): its cells over the table's
 * ground; the selected row on the list's selected ground. A release over it selects it.
 */
class SPersonalUIQuestsRow : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIQuestsRow) : _bGreyGrounds(false) {}
		SLATE_ATTRIBUTE(bool, bSelected)
		/** The Map's and the Atlas's lists: grey grounds for the hovered and the selected row. */
		SLATE_ARGUMENT(bool, bGreyGrounds)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	bool IsSelected() const { return bSelectedAttribute.Get(false); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<bool> bSelectedAttribute;
	bool bGreyGrounds = false;
};

/**
 * New interface, stage E3: a page of the Quests section in a main menu window (decided by gvbz on the decision sheet,
 * 2026-11-27; laid out as the palette's cards and quests_rects.json):
 * - Contracts: a scroll box holding the table (its head row Contract, Status stays in place; a click on a head sorts by it, a
 *   second click reverses); right of it the selected contract: its name (the row Contract, wrapped), Status, Contact, Contact Location, Quest Area,
 *   Timing, its text and Abandon. With no contracts the list says No active contracts. and the right side shows nothing.
 * - Journal: Search with Reset; Pages (#, Title, Label); New, Delete and the gems Move Page Up and Move Page Down; right: Title,
 *   Label, Notes (a text area), Location with Record.
 * - Books: the book's icon slot; Book and Page (green dropdowns); Author; the page's text in a scroll box, or, for a book that can
 *   be written in, a text area with New Page and Delete Page under it.
 * It shows the snapshot it is given and builds only what differs.
 */
class SPersonalUIQuestsPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIQuestsPage) : _Page(EPersonalUIQuestsPage::Contracts) {}
		SLATE_ARGUMENT(FString, WindowId)
		SLATE_ARGUMENT(EPersonalUIQuestsPage, Page)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Show(const FPersonalUIQuestsSnapshot& Snapshot);
	const FPersonalUIQuestsSnapshot& GetShown() const { return Shown; }
	EPersonalUIQuestsPage GetPage() const { return Page; }
	const FString& GetWindowId() const { return WindowId; }

	// Contracts.
	/** The ids the list shows, in order. */
	const TArray<int32>& GetContractIds() const { return ContractIds; }
	/** The selected contract (the first shown when none is selected yet; 0 with no contracts). */
	int32 GetSelectedContract() const;
	void SelectContract(int32 ContractId);
	TSharedPtr<SPersonalUIQuestsRow> GetContractRow(int32 ContractId) const;
	/** A row's two cells' text boxes (Contract, Status). */
	TArray<TSharedPtr<SWidget>> GetContractCells(int32 ContractId) const;
	/** The empty list's line (No active contracts.), or null. */
	TSharedPtr<SWidget> GetEmptyLine() const { return EmptyLine; }
	/** The two column heads (clickable) and their texts' boxes. */
	const TArray<TSharedPtr<SPersonalUIQuestsRow>>& GetHeads() const { return Heads; }
	const TArray<TSharedPtr<SWidget>>& GetHeadBoxes() const { return HeadBoxes; }
	TSharedPtr<SWidget> GetTableHead() const { return TableHead; }
	/** The selected contract's name: its row (the label Contract), the name's lines and their box, right-aligned on the values' right edge. */
	TSharedPtr<SPersonalUICharacterRow> GetContractNameRow() const { return ContractNameRow; }
	TSharedPtr<SWidget> GetContractNameBox() const { return ContractNameBox; }
	const TArray<FString>& GetContractNameLines() const { return ContractNameLines; }
	const TArray<TSharedPtr<SPersonalUICharacterRow>>& GetStatRows() const { return StatRows; }
	/** Map build 2: the links of Contact Location and Quest Area, in that order (collapsed for a place that is -). */
	const TArray<TSharedPtr<class SPersonalUICoordinateLink>>& GetContractLinks() const { return ContractLinks; }
	TSharedPtr<SWidget> GetContractText() const { return ContractText; }
	const TArray<FString>& GetContractTextLines() const { return ContractTextLines; }
	TSharedPtr<SPersonalUIButton> GetAbandon() const { return Abandon; }
	/** The sort changed (a click on a head): the list is built again. */
	void OnSortChanged();

	// Journal.
	TSharedPtr<SPersonalUITextInput> GetSearchField() const { return SearchField; }
	TSharedPtr<SPersonalUITextInput> GetTitleField() const { return TitleField; }
	TSharedPtr<SPersonalUITextInput> GetLabelField() const { return LabelField; }
	TSharedPtr<SPersonalUITextInput> GetNotesField() const { return NotesField; }
	TSharedPtr<SPersonalUITextInput> GetLocationField() const { return LocationField; }
	TSharedPtr<SPersonalUIButton> GetResetButton() const { return ResetButton; }
	TSharedPtr<SPersonalUIButton> GetNewButton() const { return NewButton; }
	TSharedPtr<SPersonalUIButton> GetDeleteButton() const { return DeleteButton; }
	TSharedPtr<SPersonalUIButton> GetRecordButton() const { return RecordButton; }
	TSharedPtr<SPersonalUIGem> GetUpGem() const { return UpGem; }
	TSharedPtr<SPersonalUIGem> GetDownGem() const { return DownGem; }
	/** The file places of the pages the list shows, in order. */
	const TArray<int32>& GetJournalRowIndexes() const { return JournalRowIndexes; }
	TSharedPtr<SPersonalUIQuestsRow> GetJournalRow(int32 Index) const;
	/** A row's three cells' text boxes (#, Title, Label). */
	TArray<TSharedPtr<SWidget>> GetJournalCells(int32 Index) const;
	/** The labels over the fields (Search, Title, Label, Pages, Notes, Location) and their texts. */
	const TArray<TSharedPtr<SWidget>>& GetLabels() const { return Labels; }
	const TArray<FString>& GetLabelTexts() const { return LabelTexts; }

	// Books.
	TSharedPtr<SWidget> GetBookSlot() const { return BookSlot; }
	TSharedPtr<SPersonalUISelect> GetBookSelect() const { return BookSelect; }
	TSharedPtr<SPersonalUISelect> GetPageSelect() const { return PageSelect; }
	/** The books the Book dropdown lists (their ids, in order). */
	const TArray<int32>& GetBookIds() const { return BookIds; }
	/** The Author row (200 by 26 css px) and its two texts' boxes (the label at the left, the name bold at the right). */
	TSharedPtr<SWidget> GetAuthorRow() const { return AuthorRow; }
	TSharedPtr<SWidget> GetAuthorLabel() const { return AuthorLabel; }
	TSharedPtr<SWidget> GetAuthorValue() const { return AuthorValue; }
	/** The name as drawn: the whole name, or, when it is wider than the room right of the label, cut with an ellipsis. */
	FString GetAuthorShown() const;
	/** The whole name when it is cut (its tooltip's text); empty when it fits. */
	FString GetAuthorTip() const;
	/** Opens the name's tooltip (desktop pixels) when the name is cut; false when it fits. */
	bool ShowAuthorTip(FVector2D AbsoluteAt);
	TSharedPtr<SPersonalUIPopupAnchor> GetAuthorTipAnchor() const { return AuthorTipAnchor; }
	/** The reading form's scroll box and its text (null in the writing form). */
	TSharedPtr<SPersonalUIScrollBox> GetReadBox() const { return ReadBox; }
	TSharedPtr<SWidget> GetReadText() const { return ReadText; }
	const TArray<FString>& GetReadLines() const { return ReadLines; }
	/** The writing form's text area and buttons (null in the reading form). */
	TSharedPtr<SPersonalUITextInput> GetBookArea() const { return BookArea; }
	TSharedPtr<SPersonalUIButton> GetNewPageButton() const { return NewPageButton; }
	TSharedPtr<SPersonalUIButton> GetDeletePageButton() const { return DeletePageButton; }
	bool IsWritingForm() const { return BookArea.IsValid(); }

	// All.
	TSharedPtr<SPersonalUIPxCanvas> GetCanvas() const { return Canvas; }
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	/** Tests: rows built so far (each list rebuild adds its rows). */
	int32 GetRowsBuilt() const { return RowsBuilt; }
	/** Tests: the labels, the table heads and the button texts show this text (HHHH, to measure the capitals); empty: their own. */
	static void SetLabelsForTests(const FString& Text);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	FIntRect RectCss(float X, float Y, float W, float H) const;
	TSharedRef<SWidget> MakeLabel(const FString& Text, float X, float Y, float W);

	void BuildContracts();
	void BuildContractList();
	void BuildContractDetails();
	TArray<FString> ContractShape() const;

	void BuildJournal();
	void BuildJournalList();
	void SyncJournalFields(bool bAll);

	void BuildBooks();
	void BuildBookRow();
	void BuildBookBody();
	TArray<FString> BookRowShape() const;
	FString BookBodyShape() const;
	void SyncBookArea(bool bForce);
	/** What can be pressed now (Abandon, the move gems, New Page, Delete Page), set on the pieces at once. */
	void UpdateAvailability();

	FString WindowId;
	EPersonalUIQuestsPage Page = EPersonalUIQuestsPage::Contracts;
	int32 Step = 100;
	FPersonalUIQuestsSnapshot Shown;
	int32 RowsBuilt = 0;
	float PageHeightCss = 614.f;
	/** The page's content area and bottom line (the spacing rule, 2026-11-28). */
	FPersonalUIPageArea Area;
	/** Books: the Book dropdown takes the row's room left of Page (200), Author (200) and their gaps (14); Page follows it. */
	float BookSelectW() const { return Area.Right() - 200.f - 14.f - 200.f - 14.f - 70.f; }
	float PageSelectX() const { return 70.f + BookSelectW() + 14.f; }

	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIScrollBox> ScrollBox;
	TArray<TSharedPtr<SWidget>> Labels;
	TArray<FString> LabelTexts;

	// Contracts.
	TArray<FString> BuiltContractShape;
	TArray<int32> ContractIds;
	TMap<int32, TSharedPtr<SPersonalUIQuestsRow>> ContractRows;
	TMap<int32, TArray<TSharedPtr<SWidget>>> ContractCells;
	TSharedPtr<SWidget> EmptyLine;
	TSharedPtr<SWidget> TableHead;
	TArray<TSharedPtr<SPersonalUIQuestsRow>> Heads;
	TArray<TSharedPtr<SWidget>> HeadBoxes;
	int32 BuiltDetailsId = -1;
	FString BuiltDetailsText;
	FString BuiltDetailsName;
	TArray<TSharedPtr<SWidget>> DetailPieces;
	TSharedPtr<SPersonalUICharacterRow> ContractNameRow;
	TSharedPtr<SWidget> ContractNameBox;
	TArray<FString> ContractNameLines;
	TArray<TSharedPtr<SPersonalUICharacterRow>> StatRows;
	TArray<TSharedPtr<class SPersonalUICoordinateLink>> ContractLinks;
	TSharedPtr<SWidget> ContractText;
	TArray<FString> ContractTextLines;
	TSharedPtr<SPersonalUIButton> Abandon;

	// Journal.
	TSharedPtr<SPersonalUITextInput> SearchField;
	TSharedPtr<SPersonalUITextInput> TitleField;
	TSharedPtr<SPersonalUITextInput> LabelField;
	TSharedPtr<SPersonalUITextInput> NotesField;
	TSharedPtr<SPersonalUITextInput> LocationField;
	TSharedPtr<SPersonalUIButton> ResetButton;
	TSharedPtr<SPersonalUIButton> NewButton;
	TSharedPtr<SPersonalUIButton> DeleteButton;
	TSharedPtr<SPersonalUIButton> RecordButton;
	TSharedPtr<SPersonalUIGem> UpGem;
	TSharedPtr<SPersonalUIGem> DownGem;
	TArray<int32> JournalRowIndexes;
	TArray<FString> BuiltJournalShape;
	TMap<int32, TSharedPtr<SPersonalUIQuestsRow>> JournalRows;
	TMap<int32, TArray<TSharedPtr<SWidget>>> JournalCells;
	int32 BuiltJournalVersion = -1;
	int32 BuiltJournalSelected = -1;
	/** Set while the page puts text in a field (not typing). */
	bool bSettingFields = false;

	// Books.
	TArray<FString> BuiltBookRow;
	FString BuiltBookBody;
	TArray<int32> BookIds;
	TSharedPtr<SWidget> BookSlot;
	TSharedPtr<SPersonalUISelect> BookSelect;
	TSharedPtr<SPersonalUISelect> PageSelect;
	TSharedPtr<SWidget> AuthorRow;
	TSharedPtr<SWidget> AuthorLabel;
	TSharedPtr<SWidget> AuthorValue;
	TSharedPtr<SPersonalUIPopupAnchor> AuthorTipAnchor;
	/** The room for the name, right of the label and its gap (pixels at the built step). */
	int32 AuthorRoomPx = 0;
	mutable FString AuthorCacheWhole;
	mutable FString AuthorCacheShown;
	mutable int32 AuthorCacheRoom = -1;
	TArray<TSharedPtr<SWidget>> BookRowPieces;
	TArray<TSharedPtr<SWidget>> BookBodyPieces;
	TSharedPtr<SPersonalUIScrollBox> ReadBox;
	TSharedPtr<SWidget> ReadText;
	TArray<FString> ReadLines;
	TSharedPtr<SPersonalUITextInput> BookArea;
	TSharedPtr<SPersonalUIButton> NewPageButton;
	TSharedPtr<SPersonalUIButton> DeletePageButton;
	/** The book and page the text area shows. */
	int32 AreaGuid = 0;
	int32 AreaPage = INDEX_NONE;
	bool bSettingArea = false;
};
