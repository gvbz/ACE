#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUICharacterModel.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIButton;
class SPersonalUIHeading;
class SPersonalUIListRow;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;
class STextBlock;
struct FSlateBrush;

/** The four pages of the Character section, in the main menu window's order. */
enum class EPersonalUICharacterPage : uint8
{
	Attributes,
	Skills,
	Titles,
	Information,
};

/**
 * New interface, stage E1: the raise arrow (raise, raise_hover, raise_held, raise_disabled; 30 by 26 css px drawn 1:1 with their
 * pads), optionally with the +10 label over it (bold 13 px, gold-100, a black outline, centered on the arrow, its bottom 3 css px
 * above the arrow's bottom). Held: arrow and label 1 css px down. Not available: drawn raise_disabled in its place; it does nothing.
 */
class SPersonalUIRaise : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIRaise) : _bTen(false) {}
		SLATE_ARGUMENT(bool, bTen)
		SLATE_ATTRIBUTE(bool, bAvailable)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	FName GetPieceName() const;
	bool IsAvailable() const { return bAvailable.Get(true); }
	bool IsTen() const { return bTen; }
	/** The +10 label's box, in pixels from the arrow's top left (empty for the plain arrow). */
	FIntRect LabelRectPx() const;

	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	virtual bool CanActNow() const override { return IsAvailable(); }

private:
	bool bTen = false;
	TAttribute<bool> bAvailable;
	TSharedPtr<STextBlock> Label;
};

/**
 * One row of a stat list (.ac-stat, 26 css px): an optional game icon, the name, an optional unbuffed value in brackets (ink) and
 * the value (bold, ink-value) at the right. Black at BandAlpha (28%) behind it when bBand; the selected row has a 1 css px gold-400 line
 * inside its edge. A click selects it (bSelectable); hovering it shows its tooltip after half a second (OnHover).
 */
class SPersonalUICharacterRow : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICharacterRow)
		: _bSelectable(false)
		, _bBand(false)
		, _BandAlpha(.28f)
		, _PadCss(8)
		, _IconCss(0)
		{}
		SLATE_ARGUMENT(bool, bSelectable)
		SLATE_ARGUMENT(bool, bBand)
		/** UI fixes (gvbz, 2026-12-08): the shaded row's black; the Character pages' rows use CharacterBandAlpha (60%). */
		SLATE_ARGUMENT(float, BandAlpha)
		/** The row's side padding (8; 0 in the box under the list). */
		SLATE_ARGUMENT(int32, PadCss)
		/** The icon's size (22 for attributes and vitals, 20 for skills; 0: none). */
		SLATE_ARGUMENT(int32, IconCss)
		SLATE_ATTRIBUTE(const FSlateBrush*, Icon)
		SLATE_ATTRIBUTE(FText, Label)
		/** Empty: none. */
		SLATE_ATTRIBUTE(FText, Unbuffed)
		SLATE_ATTRIBUTE(FText, Value)
		/** Stage E3: the value's color (unset: the green of the Character pages). */
		SLATE_ATTRIBUTE(FSlateColor, ValueColor)
		SLATE_ATTRIBUTE(bool, bSelected)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		SLATE_EVENT(FOnPersonalUIPoint, OnHover)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	bool IsSelected() const { return bSelected.Get(false); }
	bool IsBand() const { return bBand; }
	float GetBandAlpha() const { return BandAlpha; }
	/** UI fixes (gvbz, 2026-12-08, choice B): the Character pages' shaded rows, black at 60% (it was 28%). */
	static constexpr float CharacterBandAlpha = .6f;
	TSharedPtr<SWidget> GetLabelBox() const { return LabelBox; }
	TSharedPtr<SWidget> GetValueBox() const { return ValueBox; }
	TSharedPtr<SWidget> GetUnbuffedBox() const { return UnbuffedBox; }
	TSharedPtr<SWidget> GetIconBox() const { return IconBox; }
	FString GetLabelText() const;
	FString GetValueText() const;

	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	virtual bool CanActNow() const override { return bSelectable; }

private:
	bool bSelectable = false;
	bool bBand = false;
	float BandAlpha = .28f;
	TAttribute<bool> bSelected;
	TAttribute<FText> Label;
	TAttribute<FText> Value;
	TAttribute<FText> Unbuffed;
	FOnPersonalUIPoint OnHover;
	double HoverSince = -1.0;
	TSharedPtr<SWidget> LabelBox;
	TSharedPtr<SWidget> ValueBox;
	TSharedPtr<SWidget> UnbuffedBox;
	TSharedPtr<SWidget> IconBox;
};

/**
 * A meter of the Character pages: meter_xp (the gold XP to Next Level bar, its percentage on its left end: bold 12 px, ink, 8 css
 * px in, a black outline) or meter_raise (the green XP to Raise bar, XP to Raise on its left end and the cost, bold, on its right,
 * 8 css px in, in the page's text size). The empty piece, then the full one cut off at the share from the left (inside the 2 css px
 * border), both 1:1 with their pads.
 */
class SPersonalUICharacterMeter : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICharacterMeter) : _bRaise(false) {}
		SLATE_ARGUMENT(bool, bRaise)
		SLATE_ATTRIBUTE(float, Share)
		SLATE_ATTRIBUTE(FText, LeftText)
		SLATE_ATTRIBUTE(FText, RightText)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	float GetShare() const { return FMath::Clamp(Share.Get(0.f), 0.f, 1.f); }
	/** The full piece's last lit column (pixels from the meter's left): the border plus the share of the inside. */
	int32 FillEndPx(int32 WidthPx) const;
	TSharedPtr<SWidget> GetLeftBox() const { return LeftBox; }
	TSharedPtr<SWidget> GetRightBox() const { return RightBox; }
	FString GetLeftString() const { return LeftText.Get(FText()).ToString(); }
	FString GetRightString() const { return RightText.Get(FText()).ToString(); }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool bRaise = false;
	TAttribute<float> Share;
	TAttribute<FText> LeftText;
	TAttribute<FText> RightText;
	TSharedPtr<SWidget> LeftBox;
	TSharedPtr<SWidget> RightBox;
};

/**
 * New interface, stage E1: a page of the Character section in a main menu window (decided by gvbz on the decision sheet,
 * 2026-11-27; laid out as the palette's cards and character_rects.json):
 * - Attributes and Skills: the left column (the name; gender, heritage and display title; the player killer status; the gem rule;
 *   the level; Luminance, Total XP, XP to Next Level; the gold bar), the list in a scroll box with its groups as headings, and the
 *   box under it (the inset) for the selected row: its name and value with the bonus from buffs, XP to Raise with the +10 arrow,
 *   Unassigned Experience with the plain arrow, Skill Credits Available; an untrained skill: Skill Credits to Train with one arrow
 *   (training asks first); an unusable skill: its name alone.
 * - Titles: every title, alphabetical, in list rows; a click selects one; Set as Display Title or a double click sets it; the
 *   current display title at the top right.
 * - Information: two scroll boxes of headings and rows, read only.
 * It shows the snapshot it is given (PersonalUICharacter feeds every page while it is open) and builds only what differs: the
 * values follow the snapshot as they are drawn; the list is made again only when its rows change.
 */
class SPersonalUICharacterPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICharacterPage) : _Page(EPersonalUICharacterPage::Skills) {}
		SLATE_ARGUMENT(FString, WindowId)
		SLATE_ARGUMENT(EPersonalUICharacterPage, Page)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Show(const FPersonalUICharacterSnapshot& Snapshot);
	const FPersonalUICharacterSnapshot& GetShown() const { return Shown; }
	EPersonalUICharacterPage GetPage() const { return Page; }
	const FString& GetWindowId() const { return WindowId; }

	/** Attributes and Skills: the selected row's key (the first row when nothing is selected yet). */
	FString GetSelectedKey() const;
	const FPersonalUICharacterStat* GetSelectedStat() const;
	/** Titles: the selected title (the display title until one is clicked). */
	int32 GetSelectedTitle() const;

	// Pieces, for the tests and the console.
	TSharedPtr<SPersonalUIPxCanvas> GetCanvas() const { return Canvas; }
	TSharedPtr<SWidget> GetNameBox() const { return NameBox; }
	TSharedPtr<SWidget> GetLine2Box() const { return Line2Box; }
	TSharedPtr<SWidget> GetLine3Box() const { return Line3Box; }
	TSharedPtr<SWidget> GetRule() const { return Rule; }
	TSharedPtr<SWidget> GetLevelBox() const { return LevelBox; }
	const TArray<TSharedPtr<SPersonalUICharacterRow>>& GetLeftRows() const { return LeftRows; }
	TSharedPtr<SPersonalUICharacterMeter> GetLevelMeter() const { return LevelMeter; }
	/** Attributes, Skills, Titles: the one scroll box; Information: the left (0) and the right (1). */
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox(int32 Index = 0) const { return ScrollBoxes.IsValidIndex(Index) ? ScrollBoxes[Index] : nullptr; }
	/** The list's headings (all boxes, in order). */
	const TArray<TSharedPtr<SPersonalUIHeading>>& GetHeadings() const { return Headings; }
	TArray<FString> GetHeadingTexts() const { return HeadingTexts; }
	/** The list's rows (Attributes, Skills, Information), in order. */
	const TArray<TSharedPtr<SPersonalUICharacterRow>>& GetListRows() const { return ListRows; }
	/** Attributes and Skills: the row of a stat. */
	TSharedPtr<SPersonalUICharacterRow> GetRow(const FString& Key) const;
	const TArray<FString>& GetRowKeys() const { return RowKeys; }
	TSharedPtr<SWidget> GetInset() const { return Inset; }
	TSharedPtr<SWidget> GetInsetTitle() const { return InsetTitle; }
	TSharedPtr<SWidget> GetInsetBonus() const { return InsetBonus; }
	const TArray<TSharedPtr<SPersonalUICharacterRow>>& GetInsetRows() const { return InsetRows; }
	TSharedPtr<SPersonalUICharacterMeter> GetRaiseMeter() const { return RaiseMeter; }
	/** The +10 arrow, the plain arrow, or (an untrained skill) the train arrow. */
	TSharedPtr<SPersonalUIRaise> GetRaiseTen() const { return RaiseTen; }
	TSharedPtr<SPersonalUIRaise> GetRaiseOne() const { return RaiseOne; }
	TSharedPtr<SPersonalUIRaise> GetTrain() const { return Train; }
	/** What the inset shows: trained, untrained, unusable (empty: none). */
	FString GetInsetForm() const { return InsetForm; }
	// Titles.
	const TArray<TSharedPtr<SPersonalUIListRow>>& GetTitleRows() const { return TitleRows; }
	const TArray<int32>& GetTitleIds() const { return TitleIds; }
	TSharedPtr<SPersonalUIButton> GetSetButton() const { return SetButton; }
	TSharedPtr<SWidget> GetCurrentTitleBox() const { return CurrentTitleBox; }
	FString GetCurrentTitleText() const;
	bool IsSetAvailable() const;
	// Information.
	/** The value text of an Information row by label (empty when there is none). */
	FString GetInfoValue(const FString& Label) const;

	/** Hovers a row: opens its tooltip below it now (tests and the console). False when the row has none. */
	bool ShowTipFor(const TSharedPtr<SPersonalUICharacterRow>& Row);
	TSharedPtr<SPersonalUIPopupAnchor> GetTipAnchor() const { return TipAnchor; }
	/** The tooltip text of a row (empty: none). */
	FString TipFor(const TSharedPtr<SPersonalUICharacterRow>& Row) const;
	/** Tests: the level box shows this text instead of the level (HHH, to measure the capitals); empty: the level. */
	static void SetLevelTextForTests(const FString& Text);
	/** Tests: rows built so far (each list rebuild adds its rows). */
	int32 GetRowsBuilt() const { return RowsBuilt; }
	/** Fixes after build 1 (tests): how often the Skills box's texts were worked out (once per change of the selection or the numbers). */
	int32 GetInsetUpdates() const { return InsetUpdates; }
	/** After-merge build 2 (tests): how often the left column's and the level bar's texts were worked out (once per snapshot shown). */
	int32 GetLeftUpdates() const { return LeftUpdates; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	void BuildLeftColumn();
	void BuildStatList();
	void BuildInset();
	void BuildTitles();
	void BuildTitleList();
	void BuildInformation();
	void BuildInfoBox(int32 Index);
	/** The rows' keys the list shows now (headings included as "#<name>"). */
	TArray<FString> ListShape(const FPersonalUICharacterSnapshot& S) const;
	FString InsetFormFor(const FPersonalUICharacterStat* Stat) const;
	FIntRect RectCss(float X, float Y, float W, float H) const;
	void OpenTip(const FString& Text, FVector2D AbsoluteAt);
	void SelectRow(const FString& Key);
	void SelectTitleRow(int32 TitleId, bool bDouble);

	FString WindowId;
	EPersonalUICharacterPage Page = EPersonalUICharacterPage::Skills;
	int32 Step = 100;
	FPersonalUICharacterSnapshot Shown;
	TArray<FString> BuiltShape;
	FString BuiltInsetForm;
	TArray<int32> BuiltTitles;
	TArray<FPersonalUICharacterInfoGroup> BuiltInfoShape[2];
	int32 RowsBuilt = 0;

	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIPopupAnchor> TipAnchor;
	TSharedPtr<SWidget> NameBox;
	TSharedPtr<SWidget> Line2Box;
	TSharedPtr<SWidget> Line3Box;
	TSharedPtr<SWidget> Rule;
	TSharedPtr<SWidget> LevelBox;
	TArray<TSharedPtr<SPersonalUICharacterRow>> LeftRows;
	TSharedPtr<SPersonalUICharacterMeter> LevelMeter;
	TArray<TSharedPtr<SPersonalUIScrollBox>> ScrollBoxes;
	TArray<TSharedPtr<SPersonalUIPxCanvas>> ListCanvases;
	TArray<TSharedPtr<SPersonalUIHeading>> Headings;
	TArray<FString> HeadingTexts;
	TArray<TSharedPtr<SPersonalUICharacterRow>> ListRows;
	TArray<FString> RowKeys;
	/**
	 * After-merge build 1 (P8): what each Attributes or Skills row shows, worked out when the snapshot or the list changes; the rows'
	 * bindings read these and look nothing up. The selection (its key, row and stat) is looked up again only when it or the list
	 * changed (PersonalUICharacter::SelectionRevision, ListSerial).
	 */
	struct FRowShown
	{
		const FSlateBrush* Icon = nullptr;
		FText Label;
		FText Value;
		FText Unbuffed;
	};
	TArray<FRowShown> RowsShown;
	uint32 ListSerial = 0;
	mutable uint32 SelSerial = MAX_uint32;
	mutable uint32 SelRevision = MAX_uint32;
	mutable FString SelKey;
	mutable int32 SelIndex = INDEX_NONE;
	mutable const FPersonalUICharacterStat* SelStat = nullptr;
	void UpdateRowsShown();
	void UpdateSelection() const;
	/**
	 * Fixes after build 1: what the box under the list (the Skills box) shows, worked out with the selection in UpdateSelection (when
	 * the selection, the snapshot or the list changed). Its bindings read these and format nothing on a frame with no change.
	 */
	struct FInsetShown
	{
		FText Title;
		FText Bonus;
		FSlateColor BonusColor;
		float RaiseShare = 0.f;
		FText RaiseCost;
		FText Unassigned;
		FText Credits;
		FText TrainCost;
		bool bCanOne = false;
		bool bCanTen = false;
		bool bCanTrain = false;
	};
	mutable FInsetShown InsetShown;
	mutable int32 InsetUpdates = 0;
	/**
	 * After-merge build 2 (gvbz, 2026-12-02): what the left column (name, the two lines, the level, Luminance, Total XP, XP to Next Level)
	 * and the level bar show, worked out when a snapshot is shown (Show) or the column is built. Its bindings read these and format
	 * nothing on a frame with no change.
	 */
	struct FLeftShown
	{
		FText Name;
		FText Line2;
		FText Line3;
		FText Level;
		FText Rows[3];
		float LevelShare = 0.f;
		FText LevelPercent;
	};
	FLeftShown LeftShown;
	int32 LeftUpdates = 0;
	void UpdateLeftShown();
	void UpdateInsetShown() const;
	const FInsetShown& GetInsetShown() const;
	/** The tooltip text of each list row (Information: none). */
	TArray<FString> ListTips;
	TSharedPtr<SWidget> Inset;
	TSharedPtr<SWidget> InsetTitle;
	TSharedPtr<SWidget> InsetBonus;
	TArray<TSharedPtr<SPersonalUICharacterRow>> InsetRows;
	TSharedPtr<SPersonalUICharacterMeter> RaiseMeter;
	TSharedPtr<SPersonalUIRaise> RaiseTen;
	TSharedPtr<SPersonalUIRaise> RaiseOne;
	TSharedPtr<SPersonalUIRaise> Train;
	FString InsetForm;
	TArray<TSharedPtr<SPersonalUIListRow>> TitleRows;
	TArray<int32> TitleIds;
	TSharedPtr<SPersonalUIButton> SetButton;
	TSharedPtr<SWidget> CurrentTitleBox;
	TMap<FString, FString> InfoValues;
	FIntRect InsetRect;
	float ListBoxHeightCss = 428.f;
	/** The page's content area and bottom line (the spacing rule, 2026-11-28). */
	FPersonalUIPageArea Area;
};
