#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUICommunityModel.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SBox;
class SPersonalUIButton;
class SPersonalUICharacterRow;
class SPersonalUICheck;
class SPersonalUIHeading;
class SPersonalUIListRow;
class SPersonalUIPxCanvas;
class SPersonalUIQuestsRow;
class SPersonalUIScrollBox;
class SPersonalUITextInput;

/** The four pages of the Community section, in the main menu window's order. */
enum class EPersonalUICommunityPage : uint8
{
	Allegiance,
	Fellowship,
	Friends,
	Squelch,
};

/**
 * New interface, stage E4: a fellow's small vitals bar (meter_vital_sm_<kind>_empty, then _full over it cut off at the share from
 * the left), with its numbers (cur/max) centered over it: bold 10 px, ink, a black outline.
 */
class SPersonalUIVitalBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIVitalBar) : _Kind(0) {}
		/** 0 health, 1 stamina, 2 mana. */
		SLATE_ARGUMENT(int32, Kind)
		SLATE_ATTRIBUTE(int32, Current)
		SLATE_ATTRIBUTE(int32, Maximum)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	float GetShare() const;
	FString GetText() const;
	FText GetTextAttr() const;
	TSharedPtr<SWidget> GetTextBox() const { return TextBox; }
	static FName PieceName(int32 Kind, bool bFull);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	int32 Kind = 0;
	TAttribute<int32> Current;
	TAttribute<int32> Maximum;
	TSharedPtr<SWidget> TextBox;
};

/**
 * New interface, stage E4: a page of the Community section in a main menu window (decided by gvbz on the decision sheet,
 * 2026-11-27; laid out as the palette's cards and community_rects.json):
 * - Allegiance: the allegiance's name and the rank line, the gem rule, Monarch and Patron with their rows, Ignore Allegiance
 *   Requests, Swear, Break, Kick; right: Vassals (list rows with the name and XP Produced).
 * - Fellowship, not in one: retail's two texts, the gem rule, Fellowship Name with its field, the four options, Create Fellowship.
 * - Fellowship, in one: the name and the member count, the gem rule, the four options, the six buttons; right: Fellows (a block
 *   per fellow: the name, level/share, three vitals bars).
 * - Friends: the table (Friend, Status); right: the selected friend with Send Tell and Remove, Add a Friend, Appear Offline.
 * - Squelch: the table (Squelch, Type); right: the selected entry with Remove, the Character field, Squelch Character and Account.
 * It shows the snapshot it is given and builds only what differs.
 */
class SPersonalUICommunityPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICommunityPage) : _Page(EPersonalUICommunityPage::Fellowship) {}
		SLATE_ARGUMENT(FString, WindowId)
		SLATE_ARGUMENT(EPersonalUICommunityPage, Page)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Show(const FPersonalUICommunitySnapshot& Snapshot);
	const FPersonalUICommunitySnapshot& GetShown() const { return Shown; }
	EPersonalUICommunityPage GetPage() const { return Page; }
	const FString& GetWindowId() const { return WindowId; }

	// The pieces (tests and the console).
	/** Every button of the page by its word (Swear, Break, Kick, Create Fellowship, Leader, Quit, Open, ...). */
	TSharedPtr<SPersonalUIButton> GetButton(const FString& Word) const;
	TArray<FString> GetButtonWords() const;
	/** The check boxes by option number. */
	TSharedPtr<SPersonalUICheck> GetCheck(int32 Option) const;
	const TArray<int32>& GetCheckOptions() const { return CheckOptions; }
	TSharedPtr<SPersonalUITextInput> GetField() const { return Field; }
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	TSharedPtr<SPersonalUIPxCanvas> GetCanvas() const { return Canvas; }
	const TArray<TSharedPtr<SPersonalUIHeading>>& GetHeadings() const { return Headings; }
	const TArray<FString>& GetHeadingTexts() const { return HeadingTexts; }
	/** The text blocks: the name, the rank or member line, the not-in-a-fellowship texts (their boxes and texts). */
	const TArray<TSharedPtr<SWidget>>& GetTexts() const { return Texts; }
	const TArray<FString>& GetTextStrings() const { return TextStrings; }
	const TArray<TSharedPtr<SWidget>>& GetLabels() const { return Labels; }
	const TArray<FString>& GetLabelTexts() const { return LabelTexts; }
	TSharedPtr<SWidget> GetRule() const { return Rule; }
	/** Allegiance: the Monarch and Patron rows (null when not shown). */
	TSharedPtr<SPersonalUICharacterRow> GetMonarchRow() const { return MonarchRow; }
	TSharedPtr<SPersonalUICharacterRow> GetPatronRow() const { return PatronRow; }
	/** The list's rows by id, in order (vassals, fellows, friends; squelch entries by place). */
	const TArray<int32>& GetRowIds() const { return RowIds; }
	const TArray<FString>& GetRowNames() const { return RowNames; }
	TSharedPtr<SWidget> GetRow(int32 Index) const { return Rows.IsValidIndex(Index) ? Rows[Index] : nullptr; }
	/** A row's text boxes (vassal: name, XP; fellow: name, stats; table: the two cells). */
	TArray<TSharedPtr<SWidget>> GetRowCells(int32 Index) const { return RowCells.IsValidIndex(Index) ? RowCells[Index] : TArray<TSharedPtr<SWidget>>(); }
	/** A fellow's three bars. */
	TArray<TSharedPtr<SPersonalUIVitalBar>> GetBars(int32 Index) const { return RowBars.IsValidIndex(Index) ? RowBars[Index] : TArray<TSharedPtr<SPersonalUIVitalBar>>(); }
	/** A click on a row of the list (selects it). */
	void ClickRow(int32 Index);
	TSharedPtr<SWidget> GetTableHead() const { return TableHead; }
	const TArray<TSharedPtr<SWidget>>& GetHeadBoxes() const { return HeadBoxes; }
	/** Fellowship: the Fellows heading's end text (Level / XP Share). */
	TSharedPtr<SWidget> GetHeadingEnd() const { return HeadingEnd; }
	/** Friends and Squelch: the selected entry's heading (null with nothing selected). */
	TSharedPtr<SPersonalUIHeading> GetSelectedHeading() const { return SelectedHeading; }
	/** Fellowship: which form shows. */
	bool IsInFellowshipForm() const { return bBuiltIn; }
	/** Tests: the labels, heads, buttons and check texts show this text (HHHH); empty: their own. */
	static void SetLabelsForTests(const FString& Text);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	FIntRect RectCss(float X, float Y, float W, float H) const;
	void Clear();
	TArray<FString> Shape() const;
	void BuildAllegiance();
	void BuildFellowship();
	void BuildFellowshipNew();
	void BuildFellowshipIn();
	void BuildFriends();
	void BuildSquelch();
	void BuildTable(const TCHAR* Left, const TCHAR* Right);
	void AddText(const FString& Text, float X, float Y, float W, float H, const FSlateFontInfo& Font, const FLinearColor& Color, bool bCenter);
	void AddLabel(const FString& Text, float X, float Y, float W);
	TSharedRef<SPersonalUIButton> AddButton(const FString& Word, float X, float Y, float W, bool bLow, FSimpleDelegate Do,
		TAttribute<bool> bWaiting = false, const FString& Caption = FString());
	void AddCheck(int32 Option, const TCHAR* Text, float X, float Y, float W);
	void AddOptions(float Y);
	void UpdateAvailability();
	int32 SelectedRow() const;
	FString FieldText() const;

	FString WindowId;
	EPersonalUICommunityPage Page = EPersonalUICommunityPage::Fellowship;
	int32 Step = 100;
	FPersonalUICommunitySnapshot Shown;
	TArray<FString> BuiltShape;
	bool bBuiltIn = false;

	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIScrollBox> ScrollBox;
	TArray<TSharedPtr<SPersonalUIHeading>> Headings;
	TArray<FString> HeadingTexts;
	TArray<TSharedPtr<SWidget>> Texts;
	TArray<FString> TextStrings;
	TArray<TSharedPtr<SWidget>> Labels;
	TArray<FString> LabelTexts;
	TSharedPtr<SWidget> Rule;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	TArray<FString> ButtonOrder;
	TMap<int32, TSharedPtr<SPersonalUICheck>> Checks;
	TArray<int32> CheckOptions;
	TSharedPtr<SPersonalUITextInput> Field;
	TSharedPtr<SPersonalUICharacterRow> MonarchRow;
	TSharedPtr<SPersonalUICharacterRow> PatronRow;
	TArray<int32> RowIds;
	TArray<FString> RowNames;
	TArray<TSharedPtr<SWidget>> Rows;
	TArray<TArray<TSharedPtr<SWidget>>> RowCells;
	TArray<TArray<TSharedPtr<SPersonalUIVitalBar>>> RowBars;
	TSharedPtr<SWidget> TableHead;
	TArray<TSharedPtr<SWidget>> HeadBoxes;
	/** The page's content area and bottom line (the spacing rule, 2026-11-28). */
	FPersonalUIPageArea Area;
	/** Vassals and Fellows: the list's box (the same rectangle on both pages), to the content area's right and bottom line. */
	float ListW() const;
	float ListH() const;
	/** Friends and Squelch: the right column's left edge (300 css px from the content area's right) and the table's width. */
	float RightColumnX() const;
	TSharedPtr<SWidget> HeadingEnd;
	TSharedPtr<SPersonalUIHeading> SelectedHeading;
};
