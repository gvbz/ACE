#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class SPersonalUIButton;
class SPersonalUICheck;
class SPersonalUIHeading;
class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;
class SPersonalUIHeadTable;
class SPersonalUISelect;
class SPersonalUISlider;
class SPersonalUITextInput;
class SPersonalUIListRow;
class STextBlock;

/**
 * Run 2 (2026-11-29): a key cell of the Keybinds page: a red low-profile button (button_red_low*, 109.06 by 24 css px) with the key's
 * name centered in 14 px text, empty when nothing is bound. A click waits for the next key (PersonalUIKeybinds' capture); while it
 * waits the cell shows Press a Key in its held look.
 */
class SPersonalUIKeyCell : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIKeyCell) : _Slot(0) {}
		SLATE_ARGUMENT(FKey, Command)
		SLATE_ARGUMENT(int32, Slot)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	FKey GetCommand() const { return Command; }
	int32 GetSlot() const { return Slot; }
	FString GetCellText() const;
	/** Stage F side item 2: the text as the cell shows it (a shorter form of the key's name when the name does not fit). */
	FString GetShownText() const;
	/** Stage F side item 1: the label, for the tests that measure its ink against the button. */
	TSharedPtr<STextBlock> GetLabel() const { return Label; }
	/** The room the text has in a cell this wide, in pixels at the step (less its frame and 4 css px each side). */
	static int32 TextRoomPx(int32 CellWidthPx, int32 Step);
	/** Stage F side item 1: the label's left and top in the cell, so its ink is centered both ways on the button's inside. */
	FIntPoint LabelOffsetPx() const;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FKey Command;
	int32 Slot = 0;
	TSharedPtr<STextBlock> Label;
	/** Stage F: the shown text and its place, measured again only when the key's name or the cell's size changes. */
	mutable FString CachedName;
	mutable FIntPoint CachedSize = FIntPoint(-1, -1);
	mutable int32 CachedStep = 0;
	mutable FString CachedShown;
	mutable FText CachedText;
	mutable FIntPoint CachedOffset = FIntPoint::ZeroValue;
	/** Measures again when needed (the cached values above). */
	void Measure() const;
};

/** Stage F side item 4: a Keybinds row's ground, drawn selected for the row whose cell was clicked; a click on it selects the row. */
class SKbRowGround : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SKbRowGround) {}
		SLATE_ARGUMENT(FKey, Command)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	FKey GetCommand() const { return Command; }
	bool IsSelected() const;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FKey Command;
};

/**
 * Settings scroll (gvbz, 2026-12-11): the part of a Game Play, Config, Character or Keybinds page in view, kept by its content: a row (the control
 * used last, on Keybinds the selected row, when it is in view, else the first row in view) and how far it is below the view's top, in
 * css px. Good at any scale and after rows came or went.
 */
struct FPersonalUISettingsPlace
{
	/** The step it was taken at (0: not set). */
	int32 Step = 0;
	EPersonalUISettingsPage Page = EPersonalUISettingsPage::Config;
	/** Keybinds: the group shown. */
	int32 KeyGroup = 0;
	FString Row;
	/** The control used last, whether or not it is the row. */
	FString Used;
	float RowTopCss = 0.f;
	float OffsetCss = 0.f;
	/** The row was wholly in view: it stays so. */
	bool bWhole = false;
	bool IsSet() const { return Step > 0; }
};

/** While it lives (a main menu window builds itself again), a page made for the window opens at the place of the one it replaces. */
class FPersonalUISettingsPlaceScope
{
public:
	explicit FPersonalUISettingsPlaceScope(const FString& WindowId);
	~FPersonalUISettingsPlaceScope();
	/** The place kept for a window's page (null: none). */
	static const FPersonalUISettingsPlace* Find(const FString& WindowId, EPersonalUISettingsPage Page);

private:
	FString Window;
	FPersonalUISettingsPlace Place;
	FPersonalUISettingsPlaceScope* Outer = nullptr;
	static FPersonalUISettingsPlaceScope* Current;
};

/**
 * New interface, stage E5 run 1: a page of the Settings section in a main menu window (README "Stage E5, run 1", settings_rects.json;
 * every number css px from the page's body, which is the reference's canvas less the body's 52,130).
 * - Game Play: the body split at its center (16 between the halves): the five menu buttons centered across the left half, and in the
 *   right half a scroll box with User Interface Options (the client's rows of that group, then the interface options) and Shortcut
 *   Menu Options, each taking effect at once. No Defaults.
 * - Character: the client's 52 options under their 6 headings in two columns in one scroll box, and Defaults.
 * - Chat: the table (a row per channel group; Main and chat windows 1 to 4), the two opacity sliders, and Defaults.
 *   (Hide Chat Window Inputs is no row here since build 2 of the own chat windows: it is in the Chat box's right-click list.)
 * - Config: the client's Config rows but User Interface Options, and Defaults; it can be dragged taller from the bottom frame.
 * - Keybinds (run 2): the group list, the table of commands with Key 1, Key 2 and Gamepad cells, Load File... and Save As... with the
 *   file's name, and Defaults (PersonalUIKeybinds, PersonalUISettingsKeybinds.cpp).
 * - UI fixes (gvbz, 2026-12-08): on Character, Chat, Config and Keybinds every option takes effect when it is changed; no Apply and no
 *   Reset. Defaults (at the right of the footer) asks first. The controls are set in place when what is in effect changes: no page is
 *   built again for a change. A page going (its window closed) writes a waiting change at once (PersonalUISettingsSave).
 * Every page follows the spacing rule: 16 css px from the body's edges, the scroll box or the footer ending on the bottom line.
 */
class SPersonalUISettingsPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISettingsPage) : _Page(EPersonalUISettingsPage::GamePlay) {}
		SLATE_ARGUMENT(FString, WindowId)
		SLATE_ARGUMENT(EPersonalUISettingsPage, Page)
	SLATE_END_ARGS()

	virtual ~SPersonalUISettingsPage() override;
	void Construct(const FArguments& InArgs);
	EPersonalUISettingsPage GetPage() const { return Page; }
	const FString& GetWindowId() const { return WindowId; }

	// The pieces (tests and the console).
	TSharedPtr<SPersonalUIPxCanvas> GetCanvas() const { return Canvas; }
	TSharedPtr<SPersonalUIScrollBox> GetScrollBox() const { return ScrollBox; }
	/** Chat's table (its head stays in place), and a row's name as shown (cut with an ellipsis when too long). */
	TSharedPtr<SPersonalUIHeadTable> GetHeadTable() const { return HeadTable; }
	FString GetRowText(const FString& Key) const { const FString* T = RowTexts.Find(Key); return T ? *T : FString(); }
	/** A row's name in the body text, cut with an ellipsis to a width in pixels at a step (whole when it fits). */
	static FString FitRowName(const FString& Text, int32 WidthPx, int32 Step);
	TSharedPtr<SPersonalUIButton> GetButton(const FString& Label) const;
	const TArray<FString>& GetButtonLabels() const { return ButtonLabels; }
	const TArray<FString>& GetHeadingTexts() const { return HeadingTexts; }
	const TArray<TSharedPtr<SPersonalUIHeading>>& GetHeadings() const { return Headings; }
	/** Check boxes and toggles by their label (Character: the option's; Chat: "<window>:<group>"). */
	TSharedPtr<SPersonalUICheck> GetCheck(const FString& Key) const;
	const TArray<FString>& GetCheckKeys() const { return CheckKeys; }
	TSharedPtr<SPersonalUISlider> GetSlider(const FString& Label) const;
	TSharedPtr<SPersonalUISelect> GetSelect(const FString& Label) const;
	/** The wiki window: the key of the wiki's address box among the fields. */
	static inline const TCHAR* const WikiAddressField = TEXT("WikiAddress");
	/** Config: the two folder fields by their option key (LegionsDatPath, ScreenshotDirectory); Game Play: the wiki's address (WikiAddressField). */
	TSharedPtr<SPersonalUITextInput> GetField(const FString& Key) const { const TSharedPtr<SPersonalUITextInput>* F = Fields.Find(Key); return F ? *F : nullptr; }
	/** Tests: built again now, keeping the scroll box's place (the page sets its controls in place; nothing else calls this). */
	void RebuildNow();
	/** Tests: how many times the page was built (a slider's step builds nothing). */
	int32 GetBuildCount() const { return BuildCount; }
	/** Interface v179 fixes (tests): the Config page's import status line as drawn (its lines joined by a space; empty: not drawn). */
	FString GetConfigStatusText() const;
	/** Fixes after build 1: how often Config set its controls from what is in effect (once per change). */
	int32 GetDraftControlUpdates() const { return DraftControlUpdates; }
	/** Tests: how often Game Play's interface option controls were set (once per change of an option). */
	int32 GetInterfaceControlUpdates() const { return InterfaceControlUpdates; }
	/** Fixes after build 1 (tests): the value text a slider shows. */
	FString GetSliderValueText(const FString& Label) const;
	/**
	 * Audit fixes 2, Config: the pixels the window is taller by (the tick reads them from the page's own height; tests set them). The
	 * scroll box and the footer move in place; nothing is built again. GetHeightLayouts: how many times they were moved.
	 */
	void SetExtraHeightPx(int32 Extra);
	int32 GetExtraHeightPx() const { return ExtraPx; }
	int32 GetHeightLayouts() const { return HeightLayouts; }
	/** Every placed piece's rectangle in pixels from the page's top left, by a name (tests). */
	const TMap<FString, FIntRect>& GetPlaced() const { return Placed; }
	const FPersonalUIPageArea& GetArea() const { return Area; }
	/**
	 * Settings scroll: the part in view now (not set on Game Play and Chat). The place last put back is given again while nothing scrolled
	 * since (no rounding adds up).
	 */
	FPersonalUISettingsPlace TakePlace() const;
	/** Character: the content's height in css px (the two columns). */
	float GetContentHeightCss() const { return ContentCss; }
	/** Run 2, Keybinds: the group shown (Main Menu first), its rows, the key cells by command and slot. */
	int32 GetKeyGroup() const { return KeyGroup; }
	void ShowKeyGroup(int32 Group);
	const TArray<TSharedPtr<SPersonalUIListRow>>& GetGroupRows() const { return GroupRows; }
	/** HUD sizes side item (2026-11-29): the group list's box (list_box under the rows). */
	TSharedPtr<SWidget> GetGroupListBox() const { return GroupListBox; }
	TSharedPtr<SPersonalUIKeyCell> GetKeyCell(FKey Command, int32 Slot) const;
	/** Stage F side item 4: a command's row ground on the shown group (null when not shown). */
	TSharedPtr<SKbRowGround> GetKeyRow(FKey Command) const { const TSharedPtr<SKbRowGround>* R = KeyRows.Find(Command.ToString()); return R ? *R : nullptr; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	void Build();
	FIntRect RectCss(float X, float Y, float W, float H) const;
	void Place(const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R, SPersonalUIPxCanvas* On = nullptr);
	TSharedRef<STextBlock> AddText(const FString& Name, const FString& Text, const FIntRect& R, bool bBold, const FLinearColor& Color, EHorizontalAlignment Align, SPersonalUIPxCanvas* On = nullptr);
	void AddHeading(const FString& Text, float X, float Y, float W, SPersonalUIPxCanvas* On = nullptr);
	TSharedRef<SPersonalUIButton> AddButton(const FString& Label, const FIntRect& R, bool bMenu, FSimpleDelegate Do, TAttribute<bool> bEnabled = true);
	/** UI fixes: the footer: Defaults at the right (its label's width, at least 96), on the bottom line; it asks first. */
	void AddFooter(float RightCss);
	/**
	 * Set: every step of a drag (in effect at once, nothing written); Commit (optional): the press's end, the value to keep.
	 * bApplyOnRelease (Interface Scale): the value text follows the drag, and the arrow keys move the slider (each move
	 * committed at once). A commit can change the scale, which builds the page (and its window) again: the new page's slider takes the
	 * keyboard focus the old one had, so the arrow keys go on until the pointer presses somewhere else.
	 */
	void AddSlider(const FString& Label, float X, float Y, float W, float Min, float Max, float Step, TFunction<float()> Get, TFunction<void(float)> Set,
		TFunction<FString(float)> Text, SPersonalUIPxCanvas* On = nullptr, TFunction<void(float)> Commit = nullptr, bool bApplyOnRelease = false);
	void AddToggle(const FString& Label, float X, float Y, TFunction<bool()> Get, TFunction<void(bool)> Set, bool bEnabled, SPersonalUIPxCanvas* On = nullptr,
		EPersonalUICheckKind Kind = EPersonalUICheckKind::Toggle);
	/** The box of a select row (BoxW, or the chosen text's width and the face's room). */
	static float SelectBoxCss(const TArray<FString>& Options, int32 Selected, float BoxW);
	/** A select row: the label at the left, the box at the right (BoxW css px; 0: the chosen text's width and the face's room). */
	void AddSelect(const FString& Label, float X, float Y, float W, float BoxW, const TArray<FString>& Options, int32 Selected, TFunction<void(int32)> Set,
		SPersonalUIPxCanvas* On = nullptr);
	void BuildGamePlay();
	void BuildCharacter();
	void BuildChat();
	void BuildConfig();
	/** Config's rows (PersonalUISettingsConfig::Rows) of one page: Game Play's (User Interface Options, in column 1) or Config's. */
	void BuildConfigRows(SPersonalUIPxCanvas* On, const float ColX[2], const float ColW[2], float ColY[2], bool bFirst[2], bool bGamePlay);
	/** Game Play: the interface options (rows of User Interface Options) and the category Shortcut Menu Options, in column 1. */
	void BuildInterfaceGroups(SPersonalUIPxCanvas* On, const float ColX[2], const float ColW[2], float ColY[2], bool bFirst[2]);
	void BuildKeybinds();
	void LayOutConfigHeight();
	float ConfigBoxHeightCss() const;
	/** Settings scroll: scrolls to a place; held over the next ticks, until the window has its size at the new scale (unless scrolled). */
	void PutPlace(const FPersonalUISettingsPlace& Place);
	/** A row's rectangle in the scroll box's content (a slider: its label and its track). */
	TOptional<FIntRect> RowRect(const FString& Row) const;
	/** Notes a control as the one used last. */
	TFunction<void()> NoteUsed(const FString& Row);
	/** The control used last; on Keybinds the selected command's row (empty: not in the group shown). */
	FString LastUsedRow() const;
	FString UsedRow;
	FPersonalUISettingsPlace KeptPlace;
	float KeptOffsetPx = 0.f;
	static constexpr int32 PlaceHoldTicks = 5;
	int32 HoldTicks = 0;

	FString WindowId;
	EPersonalUISettingsPage Page = EPersonalUISettingsPage::GamePlay;
	int32 Step = 100;
	FPersonalUIPageArea Area;
	float ContentCss = 0.f;
	/** 2026-11-30, Config: the pixels the window was dragged taller by. */
	int32 ExtraPx = 0;
	int32 HeightLayouts = 0;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIScrollBox> ScrollBox;
	TSharedPtr<SPersonalUIHeadTable> HeadTable;
	TMap<FString, FString> RowTexts;
	TMap<FString, TSharedPtr<SPersonalUIButton>> Buttons;
	TArray<FString> ButtonLabels;
	TArray<TSharedPtr<SPersonalUIHeading>> Headings;
	TArray<FString> HeadingTexts;
	TMap<FString, TSharedPtr<SPersonalUICheck>> Checks;
	TArray<FString> CheckKeys;
	TMap<FString, TSharedPtr<SPersonalUISlider>> Sliders;
	/** The slider that takes the keyboard focus at the next tick (the one it replaces had it). */
	TWeakPtr<SPersonalUISlider> SliderToFocus;
	TMap<FString, TSharedPtr<SPersonalUISelect>> Selects;
	TMap<FString, TSharedPtr<SPersonalUITextInput>> Fields;
	/** Built again at the next tick (a new step, a Keybinds group, the Shortcut Bars' Set Key...). */
	bool bRebuild = false;
	int32 BuildCount = 0;
	/** Interface v179 fixes: Config's status line, and the layout it was built for (PersonalUISettingsConfig::LayoutRevision). */
	TArray<TSharedPtr<class STextBlock>> StatusLines;
	uint32 ConfigLayoutRevision = MAX_uint32;
	/**
	 * Fixes after build 1: Config's sliders and check boxes are set from what is in effect when it changes (UI fixes: Revision, a change
	 * through the page; LiveRevision, one outside it), not read by bindings on every frame. While bFollowDraft is set, AddSlider and
	 * AddToggle make their control this way. UI fixes: the slider's handle too (unless it is held), the selects and the fields.
	 */
	struct FDraftSlider
	{
		FString Label;
		TSharedPtr<class STextBlock> Text;
		TFunction<float()> Get;
		TFunction<FString(float)> Format;
		TSharedPtr<SPersonalUISlider> Slider;
	};
	struct FDraftCheck
	{
		TSharedPtr<SPersonalUICheck> Check;
		TFunction<bool()> Get;
		bool bEnabled = true;
		/** Optional: the row's availability now (set in place when it changes). */
		TFunction<bool()> Enabled;
	};
	TArray<FDraftSlider> DraftSliders;
	TArray<FDraftCheck> DraftChecks;
	bool bFollowDraft = false;
	uint32 DraftControlsRevision = MAX_uint32;
	uint32 DraftControlsLive = MAX_uint32;
	int32 DraftControlUpdates = 0;
	void UpdateDraftControls();
	/** UI fixes: a Config select row, set in place (its choices, the one chosen, its box's width). */
	struct FConfigSelect
	{
		FString Key;
		FString Label;
		float X = 0.f, Y = 0.f, W = 0.f;
		TSharedPtr<STextBlock> LabelText;
		TSharedPtr<SPersonalUIPxCanvas> On;
	};
	TArray<FConfigSelect> ConfigSelects;
	/** Every select row's label, by the label. */
	TMap<FString, TSharedPtr<STextBlock>> SelectLabels;
	void UpdateConfigSelects();
	/**
	 * After-merge build 2 (gvbz, 2026-12-02): Config's interface options (the opacity sliders, Snap Windows, Health Bars Above Mobs and the
	 * Shortcut Menu's options) are set the same way, when one of them changes (PersonalUIInterfaceLook::OptionsRevision), not read by
	 * bindings on every frame. While bFollowInterface is set, AddSlider and AddToggle make their control this way.
	 */
	TArray<FDraftSlider> InterfaceSliders;
	TArray<FDraftCheck> InterfaceChecks;
	bool bFollowInterface = false;
	uint32 InterfaceControlsRevision = MAX_uint32;
	int32 InterfaceControlUpdates = 0;
	void UpdateInterfaceControls();
	/** The wiki window (2026-12-05): the address box follows the check box Wiki Window (not available while it is off). */
	void UpdateWikiField();
	TMap<FString, FIntRect> Placed;
	// Keybinds.
	int32 KeyGroup = 0;
	int32 KeybindsRevision = -1;
	bool bKeyScrollTop = false;
	TArray<TSharedPtr<SPersonalUIListRow>> GroupRows;
	TSharedPtr<SWidget> GroupListBox;
	TMap<FString, TSharedPtr<SPersonalUIKeyCell>> KeyCells;
	TMap<FString, TSharedPtr<SKbRowGround>> KeyRows;
	/** UI fixes (2026-12-08): the key file's name, set in place when the set changes (the page is not built again for it). */
	TSharedPtr<STextBlock> KeyFileText;
	/** Tests: how often the Keybinds page updated in place for a change of the set. */
	int32 KeybindsUpdates = 0;
public:
	int32 GetKeybindsUpdates() const { return KeybindsUpdates; }
	FString GetKeyFileText() const;
};
