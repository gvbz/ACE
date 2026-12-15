#pragma once

#include "CoreMinimal.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SPanel.h"

class SPersonalUIListRow;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;
class STextBlock;

/**
 * New interface, stage F (2026-11-29): the widgets of the pieces during play (PersonalUIHud.h has their rules). Each draws in
 * physical pixels at the active Interface Scale step inside the windows' desk; numbers in comments are css px at 100%.
 */

/** Its one child laid out turned a quarter left: the child's width is this widget's height (the vertical vitals bars). */
class SPersonalUIRotated : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIRotated)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	SPersonalUIRotated() : Children(this) {}
	void Construct(const FArguments& InArgs);
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FChildren* GetChildren() override { return &Children; }

private:
	TSharedPtr<SWidget> Child;
	TSlotlessChildren<SWidget> Children;
};

/**
 * The vitals bars' drawing, always in the horizontal form (the vertical one is this turned): the thin line (after-merge build 2) around a black
 * ground, three vials (health, stamina, mana) 1.5 below the frame's inside, each the picture's left part and its right end, clipped at
 * the vital's share; the numbers (or the share, bShare) centered on each by their ink in bold white with a dark edge. HUD sizes
 * (2026-11-29): the vials' height follows the window's (13 to 25), each height with its own pictures (vital_<kind>_full_<h>) and text
 * size (10 to 16 px); the texts are built again when the height or the step changes.
 */
class SPersonalUIVitalsBody : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIVitalsBody) : _bShare(false), _bNoFrame(false), _bRow(false)
		{
			_Visibility = EVisibility::HitTestInvisible;
		}
		/** The texts read the share (the vertical form). */
		SLATE_ARGUMENT(bool, bShare)
		/** After-merge build 2: the three vials end to end in one row, each a third of the length (the one-row and one-column forms). */
		SLATE_ARGUMENT(bool, bRow)
		/** The vertical form draws the frame itself, not turned (its light comes from the top as in the horizontal form). */
		SLATE_ARGUMENT(bool, bNoFrame)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The vials' height (css px) for this widget's size in pixels (horizontal form: the frame and three vials across, or one in a row). */
	static int32 VialForSizePx(FIntPoint SizePx, int32 Step, bool bRow = false);
	/** A vial's rect in this widget's pixels (horizontal form; in a row, the third of the length at Index). */
	static FIntRect VialRectPx(int32 Index, FIntPoint SizePx, int32 Step, bool bRow = false);
	bool IsRow() const { return bRow; }
	static FName VialPiece(int32 Index, int32 VialCss);
	/** The numbers' font at a height (bold, 10 to 16 css px, a dark edge of 1). */
	static FSlateFontInfo TextFont(int32 VialCss);
	TSharedPtr<STextBlock> GetText(int32 Index) const { return Texts.IsValidIndex(Index) ? Texts[Index] : nullptr; }
	TSharedPtr<SWidget> GetTextBox(int32 Index) const { return Boxes.IsValidIndex(Index) ? Boxes[Index] : nullptr; }
	/** The height the texts were built for. */
	int32 GetBuiltVial() const { return BuiltVial; }
	/** Builds the texts for a size (the tick does it when the height or the step changes; tests call it). */
	void BuildFor(FIntPoint SizePx, int32 Step);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	bool bShare = false;
	bool bNoFrame = false;
	bool bRow = false;
	int32 BuiltVial = 0;
	int32 BuiltStep = 0;
	TArray<TSharedPtr<STextBlock>> Texts;
	TArray<TSharedPtr<SWidget>> Boxes;
};

/**
 * After-merge build 2: one of the vitals' two buttons (18 css px, vitals_<kind> with _hover and _held). Change Orientation switches
 * between horizontal and vertical and keeps stacked or not; the second button shows Split in the stacked forms (to one row or one
 * column) and Stack in the other two (back to stacked). Each acts on release with the pointer on it. It takes its own press, so a press on
 * it never reaches the frame: it never moves or sizes the vitals, also over the resize corner.
 */
class SPersonalUIVitalsButton : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIVitalsButton) : _bOrientation(true), _Form(PersonalUIHud::EVitalsForm::HorizontalStacked) {}
		/** Change Orientation (else the second button). */
		SLATE_ARGUMENT(bool, bOrientation)
		SLATE_ARGUMENT(PersonalUIHud::EVitalsForm, Form)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** vitals_orient, vitals_split or vitals_stack, with _hover or _held for the look. */
	FName GetPiece() const;
	/** Its tooltip: Change Orientation, Split or Stack. */
	FString GetTip() const;
	/** The form a click switches to. */
	PersonalUIHud::EVitalsForm Target() const;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;

private:
	bool bOrientation = true;
	PersonalUIHud::EVitalsForm Form = PersonalUIHud::EVitalsForm::HorizontalStacked;
};

/** The vitals window's content in one of the four forms (horizontal or turned). A click (press and release on it) shows or hides the numbers. */
class SPersonalUIVitals : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIVitals) : _Form(PersonalUIHud::EVitalsForm::HorizontalStacked) {}
		SLATE_ARGUMENT(PersonalUIHud::EVitalsForm, Form)
		/** Pictures: the two buttons shown (as while Quick-show is held) in this look. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceButtons)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	bool IsVertical() const { return bVertical; }
	PersonalUIHud::EVitalsForm GetForm() const { return Form; }
	TSharedPtr<SPersonalUIVitalsBody> GetBody() const { return Body; }
	/** The content of a vitals window (null when it is not one). */
	static TSharedPtr<SPersonalUIVitals> FindIn(const TSharedPtr<SWidget>& Content);
	/** After-merge build 2: Change Orientation (0) and the second button (1). */
	TSharedPtr<SPersonalUIVitalsButton> GetButton(int32 Index) const { return Index == 0 ? Orient : Second; }
	/** Whether the buttons show now: only while the Quick-show key is held (the desk's flag), or always in pictures. */
	bool ButtonsShown() const;
	/**
	 * The buttons' rects in the window's pixels for its size at a step: inside the frame, 2 css px apart, 2 css px in from the frame's
	 * edges (less, down to inside the thin line, where the window is thinner than that). Horizontal: side by side at the bottom left;
	 * vertical, stacked: side by side at the bottom right; vertical, one column: one above the other at the bottom right, Change
	 * Orientation on top.
	 */
	static FIntRect ButtonRectPx(int32 Index, PersonalUIHud::EVitalsForm Form, FIntPoint SizePx, int32 Step);
	/** The tooltip shown now (empty: none). */
	FString GetOpenTip() const { return OpenTip; }
	/** Shows a button's tooltip as the pointer's rest over it does (tests). */
	void ShowTipFor(int32 Index, FVector2D Pointer);
	void CloseTip();
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	/** 2026-11-29: a drag past the threshold (UI unlocked) takes the press away: the window moves, no click. */
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	bool IsPressedForTests() const { return bPressed; }

private:
	PersonalUIHud::EVitalsForm Form = PersonalUIHud::EVitalsForm::HorizontalStacked;
	bool bVertical = false;
	bool bPressed = false;
	TOptional<EPersonalUIPressLook> ForceButtons;
	TSharedPtr<SPersonalUIVitalsBody> Body;
	TSharedPtr<SPersonalUIVitalsButton> Orient;
	TSharedPtr<SPersonalUIVitalsButton> Second;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	FString OpenTip;
	int32 HoverIndex = INDEX_NONE;
	double HoverSince = -1.0;
};

/** A status bar's button: status_btn_ready|hover|held with its symbol centered (status_sym_<name>_<state>). */
class SPersonalUIStatusButton : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIStatusButton) : _Indicator(PersonalUIHud::EIndicator::Link) {}
		SLATE_ARGUMENT(PersonalUIHud::EIndicator, Indicator)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	PersonalUIHud::EIndicator GetIndicator() const { return Indicator; }
	FName GetButtonPiece() const;
	FName GetSymbolPiece() const;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	PersonalUIHud::EIndicator Indicator = PersonalUIHud::EIndicator::Link;
};

/** The status bar: a black ground at 45% with the thin line around it (outside the window), seven buttons of 32, 2 apart, 3 inside. */
class SPersonalUIStatusBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIStatusBar) {}
		/** Pictures: the buttons in this look. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	TSharedPtr<SPersonalUIStatusButton> GetButton(PersonalUIHud::EIndicator Indicator) const;
	/** The tooltip shown now (empty: none). */
	FString GetOpenTip() const { return OpenTip; }
	/** Shows a button's tooltip as the pointer's rest over it does (tests). */
	void ShowTipFor(PersonalUIHud::EIndicator Indicator, FVector2D Pointer);
	void CloseTip();
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	static TSharedPtr<SPersonalUIStatusBar> FindIn(const TSharedPtr<SWidget>& Content);
	static FIntRect ButtonRectPx(int32 Index, int32 Step);
	/** Audit fixes 2: the whole window in pixels at a step: the row of buttons and 3 css px around it. */
	static FIntPoint SizePx(int32 Step);
	/** The step the buttons are laid out for (the tick builds them again when the step changes). */
	int32 GetBuiltStep() const { return BuiltStep; }
	/** Tests: as the tick does at a new step. */
	void RebuildIfStepChanged() { if (BuiltStep != CurrentStep()) { Build(); } }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Build();
	static int32 CurrentStep();
	TOptional<EPersonalUIPressLook> ForceLook;
	int32 BuiltStep = 0;
	TArray<TSharedPtr<SPersonalUIStatusButton>> Buttons;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	FString OpenTip;
	int32 HoverIndex = INDEX_NONE;
	double HoverSince = -1.0;
};

/** The effects window's content: the list (rows of the list look, the time left in the muted color), the line, the description. */
class SPersonalUIEffects : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIEffects) : _List(PersonalUIHud::EEffects::Beneficial) {}
		SLATE_ARGUMENT(PersonalUIHud::EEffects, List)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** Pictures: the time to count from (unset: now). */
		SLATE_ARGUMENT(TOptional<double>, Now)
		/** Pictures: the list's handle as drawn (its top in the track and its height, css px). */
		SLATE_ARGUMENT(TOptional<FVector2D>, ForceThumbCss)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	PersonalUIHud::EEffects GetList() const { return List; }
	const TArray<PersonalUIHud::FEffectRow>& GetRows() const { return Rows; }
	TSharedPtr<SPersonalUIListRow> GetRow(int32 Index) const { return RowWidgets.IsValidIndex(Index) ? RowWidgets[Index] : nullptr; }
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	/** The description's name, its text (null when none is selected) and the hint (Select a Spell, or the empty list's line). */
	TSharedPtr<SWidget> GetNameBox() const { return NameBox; }
	TSharedPtr<SWidget> GetTextBox() const { return TextBox; }
	TSharedPtr<SWidget> GetHintBox() const { return HintBox; }
	FString GetHint() const { return Hint; }
	/** A row's time left now, from the spells as last looked at (empty: none). */
	FString TimeOf(int32 SpellId) const;
	/**
	 * The same as a text that stays the same object while the time does not change (a new text each frame lays the row out again).
	 * Automation build B tabs: in whole minutes, built again only when the row's minute changes.
	 */
	FText TimeTextOf(int32 SpellId) const;
	/** Automation build B tabs: how often a row's time text was built (tests: not inside a minute). */
	int32 GetTimeTextBuilds() const { return TimeTextBuilds; }
	/** Tests: the time to count from (unset: now), as the Now argument. */
	void SetNowForTests(TOptional<double> InNow) { FixedNow = InNow; }
	/** Builds again now (tests). */
	void Refresh();
	static TSharedPtr<SPersonalUIEffects> FindIn(const TSharedPtr<SWidget>& Content);
	/**
	 * Before the merge (gvbz, 2026-12-01): a new height builds nothing. The inside's height as the window gives it (the tick reads it
	 * from its geometry): the list, the line and the description are moved in place.
	 */
	void SetHeightPx(int32 HeightPx);
	/** How often the content was built, and how often a new height moved its pieces (tests). */
	int32 GetBuildCount() const { return BuildCount; }
	/** Plan 56: how often the row under the pointer was looked for (tests). */
	int32 GetRowFinds() const { return RowUnder.Finds; }
	int32 GetHeightLayouts() const { return HeightLayouts; }
	int32 GetExtraHeightPx() const { return ExtraPx; }
	TSharedPtr<SPersonalUIPxCanvas> GetCanvas() const { return Canvas; }
	/** The line under the list. */
	TSharedPtr<SWidget> GetRuleLine() const { return RuleLine; }
	/**
	 * Automation build 3 second changes (gvbz, 2026-12-05): a right click on a row of the list opens a menu with Examine alone (the
	 * spell's examine window). The rows are the shared list rows; the right click is taken here, by the row under the pointer.
	 */
	bool OpenRowMenu(int32 SpellId, FVector2D Absolute);
	/** The open menu (tests), or none. */
	TSharedPtr<class SPersonalUIMenu> GetMenu() const;
	TSharedPtr<SPersonalUIPopupAnchor> GetMenuAnchor() const { return MenuAnchor; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	/** Step A: the right press is taken before the row under the pointer sees it, with the mouse, so the release comes here too. */
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	/**
	 * Step A, the client run (personal.UI.Hud watch <frames>): from the next build of the description on, its widest line's drawn width and
	 * place against the box are logged on each of that many painted frames. Nothing is measured otherwise.
	 */
	void WatchDescription(int32 Frames);
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Build();
	void BuildDescription();
	/** Step A: the description's new pieces measured in the frame they are made in (made in the tick, after the frame's measure). */
	void MeasureDescription();
	/** Puts the pieces that depend on the height where Build puts them at this height. */
	void LayOutHeight();
	/** Adds a piece of the description (its rect at the built height). */
	void PlaceDescription(const TSharedRef<SWidget>& Piece, FIntRect RectPx);
	double Now() const;

	PersonalUIHud::EEffects List = PersonalUIHud::EEffects::Beneficial;
	PersonalUIHoverCard::FRowRest RowRest;
	/** Plan 56: the row under the pointer is looked for when the pointer or the list moved, not at each tick. */
	PersonalUIHoverCard::FRowUnder RowUnder;
	TOptional<EPersonalUIPressLook> ForceLook;
	TOptional<double> FixedNow;
	TOptional<FVector2D> ForceThumbCss;
	/** The list is looked at four times a second (not every frame); the rows' times count from this copy of the spells. */
	double NextCheck = 0.0;
	TMap<int32, FACEActiveEnchantment> Shown;
	/** Each row's time text and the whole minutes it was built for (automation build B tabs). */
	mutable TMap<int32, TPair<int32, FText>> TimeTexts;
	mutable int32 TimeTextBuilds = 0;
	TArray<PersonalUIHud::FEffectRow> Rows;
	TArray<FString> BuiltShape;
	int32 BuiltSelected = -1;
	int32 BuiltStep = 0;
	/** 2026-11-30: the inside's height the window gives (0 before the first layout), the one built for, and its difference from 576 css px. */
	int32 AllottedPx = 0;
	int32 BuiltHeightPx = 0;
	int32 ExtraPx = 0;
	int32 BuildCount = 0;
	int32 HeightLayouts = 0;
	TArray<TSharedPtr<SPersonalUIListRow>> RowWidgets;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	/** Second changes: the rows' menu. */
	TSharedPtr<SPersonalUIPopupAnchor> MenuAnchor;
	TWeakPtr<class SPersonalUIMenu> RowMenu;
	int32 RightDownSpell = 0;
	TSharedPtr<SPersonalUIScrollBox> ScrollBox;
	TArray<TSharedPtr<SWidget>> DescriptionPieces;
	/** Each description piece's rect at the normal height (576 css px inside). */
	TArray<FIntRect> DescriptionRects;
	TSharedPtr<SWidget> RuleLine;
	TSharedPtr<SWidget> NameBox;
	TSharedPtr<SWidget> TextBox;
	TSharedPtr<SWidget> HintBox;
	FString Hint;
	/** Step A, the run: frames asked for, and frames still to log (counted from the description's next build). */
	int32 WatchArmed = 0;
	mutable int32 WatchLeft = 0;
	mutable int32 WatchFrame = 0;
};

/** The link status window's content: the texts, the three dots, the line and the two value rows. */
class SPersonalUILinkStatus : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUILinkStatus) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	TSharedPtr<SWidget> GetPiece(const FString& Name) const;
	static TSharedPtr<SPersonalUILinkStatus> FindIn(const TSharedPtr<SWidget>& Content);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	TMap<FString, TSharedPtr<SWidget>> Pieces;
	int32 BuiltStep = 0;
};

/** The notices: lines centered at the top of the screen, newest on top, 17 px bold in the client's color with a dark edge. */
class SPersonalUINotices : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUINotices)
		{
			_Visibility = EVisibility::HitTestInvisible;
		}
		/** Pictures: these lines (top first, with their opacity) in place of the client's. */
		SLATE_ARGUMENT(TOptional<TArray<PersonalUIHud::FNoticeShown>>, Lines)
		/** Pictures: the vitals' rect on this widget (unset: the vitals window's). */
		SLATE_ARGUMENT(TOptional<FIntRect>, VitalsPx)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** Each shown line's text box in this widget's pixels, top first (after the last paint). */
	const TArray<FIntRect>& GetLineRects() const { return LineRects; }
	static FSlateFontInfo Font(int32 Step);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TOptional<TArray<PersonalUIHud::FNoticeShown>> FixedLines;
	TOptional<FIntRect> FixedVitals;
	mutable TArray<FIntRect> LineRects;
};

/** The world hover name: the one-line tooltip at the one tooltip place (PersonalUITipPlace), kept on screen. */
class SPersonalUIWorldTip : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIWorldTip)
		{
			_Visibility = EVisibility::HitTestInvisible;
		}
		/** Pictures and tests: this name at this pointer (desktop pixels) in place of the controller's. */
		SLATE_ARGUMENT(FString, Name)
		SLATE_ARGUMENT(TOptional<FVector2D>, Pointer)
	SLATE_END_ARGS()

	SPersonalUIWorldTip() : Children(this) {}
	void Construct(const FArguments& InArgs);
	FString GetShownName() const { return ShownName; }
	TSharedPtr<SWidget> GetTip() const { return Tip; }
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FChildren* GetChildren() override { return &Children; }

private:
	FString FixedName;
	TOptional<FVector2D> FixedPointer;
	FString ShownName;
	int32 ShownStep = 0;
	TSharedPtr<SWidget> Tip;
	TSlotlessChildren<SWidget> Children;
};
