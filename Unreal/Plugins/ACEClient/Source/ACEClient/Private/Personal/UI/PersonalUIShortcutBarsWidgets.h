#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIButton;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUIWindowButton;
class STextBlock;
struct FSlateBrush;

/**
 * New interface, the Shortcut Menu's and the Auxiliary Menu's widgets (PersonalUIShortcutBars.h; the texture README's "Shortcut Bars" and
 * "Shortcut Menu, Auxiliary Menu and the target window lined up", shortcutbars_rects.json).
 * The two menus are one widget (bAux): a window drawn as a pack window (the black ground at Shortcut Menu Opacity in the box, the thin line
 * and the dark edge outside it), its slots on the pack windows' grid (PersonalUISlotGrid.h: 40 css px, 2 apart, the same padding).
 * - The Shortcut Menu: the head with -, + and Pin, and Close since after-merge build 3; the page column 4 css px left of the slots (the arrows above and
 *   below the page number, or side by side with one row). It is drawn at its own percent (PersonalUIShortcutBars::MenuPercent).
 *   After-merge build 3: pinned, slots only: no dark edge, no line and no ground; the slots, the arrows and the number stay where they
 *   are. Only the page column and the slot area (the slots and the gaps between them) take presses; the band around them is the world's.
 *   Quick-show brings the whole unpinned look back.
 * - Fixes after build 3 (gvbz, 2026-12-02): no macro's line under the slots; a running macro shows on its own slot (a pulsing green
 *   shade, red while pressed), and the menu's size does not change when a macro starts or ends.
 * - The Auxiliary Menu: two rows of eight, no head and no pinned state, 8 css px all around.
 * Slots read the model as they paint, so a page change builds nothing.
 */
namespace PersonalUIShortcutBarsWidgets
{
	/** The frame outside the box: the thin line and the black outside it (1 css px each), as a pack window. At a percent. */
	int32 FramePx(int32 Step);
	/** The boxes' sizes (css px, inside the frame): the Shortcut Menu for its rows, the Auxiliary Menu. */
	FVector2D MainSizeCss(int32 Rows);
	FVector2D AuxSizeCss();

	/** The pieces' places, in pixels from the window's top left (the frame's outer edge) at a percent. */
	struct FLayoutPx
	{
		/** The whole window, the frame included. */
		FIntPoint Size = FIntPoint::ZeroValue;
		/** The box inside the frame (the ground). */
		FIntRect Box;
		FIntRect Head;
		/** The head's empty part, left of - (no name since 2026-11-29): it moves the window. */
		FIntRect HeadSpace;
		/** Plan 57: Clear Page, left of - (the head's empty part ends 4 css px left of it). */
		FIntRect ClearPage;
		FIntRect Smaller;
		FIntRect Larger;
		FIntRect Pin;
		/** After-merge build 3: Close at the right end; -, + and Pin 28 css px left of where they were. */
		FIntRect Close;
		/** The page column (main bar): the two arrows (up and down, or left and right with one row) and the number's box. */
		FIntRect Column;
		FIntRect ArrowA;
		FIntRect ArrowB;
		FIntRect Number;
		/** Every slot shown, by place (main: the place of the page; aux: the shortcut slot). */
		TArray<FIntRect> Slots;
		TArray<int32> Places;
		FIntRect SlotArea;
		/**
		 * Pinned, before build 3 the ground: the box's width, 8 css px above the slots (the Auxiliary Menu: the box). Since build 3 nothing is
		 * drawn there pinned; a dragged item or spell released in it still counts as on the menu.
		 */
		FIntRect Pinned;
	};
	/** Step: the percent drawn at (a step, or the Shortcut Menu's step times its own scale). */
	FLayoutPx Layout(int32 Step, bool bAux, int32 Rows);

	/** The icons of a slot as the Backpack and the Spellbook draw them (an item's underlay and icon; a spell's composite icon). */
	struct FIcons
	{
		const FSlateBrush* Under = nullptr;
		const FSlateBrush* Icon = nullptr;
		/** A spell: drawn 3 css px in (34 at 100%); an item 2 in (36). */
		bool bSpell = false;
	};
	FIcons IconsFor(const PersonalUIShortcuts::FSlot& Slot);
	/**
	 * Plan 56 (Hover Descriptions): what a slot shows a card of: an item slot its carried item (Carried: the item a use of the slot
	 * takes, 0 when none is carried), a spell slot its spell. A macro's, a function's and an empty slot: nothing (they keep their tooltips).
	 */
	struct FCardOf
	{
		int32 Item = 0;
		int32 Spell = 0;
	};
	FCardOf CardOf(const PersonalUIShortcuts::FSlot& Slot, int32 Carried);

	// Automation build 2 (2026-12-05): an attack slot is a picture (attack_melee, attack_missile) centered in the slot with the
	// height's letter over it at the slot's left, in place of the gold arrow and the M or R letter.
	/** attack_melee or attack_missile. */
	FName AttackPiece(const PersonalUIShortcuts::FSlot& Slot);
	/** H, M or L. */
	const TCHAR* AttackLetter(int32 Height);
	/** The letter's place in the slot in css px at 100%: 4 in from the left; its top at 3 (H), 14 (M) or 25 (L). */
	inline constexpr float AttackLetterLeftCss = 4.f;
	float AttackLetterTopCss(int32 Height);
	/** Where the picture is drawn on a slot's rect at a percent: its own size, centered. */
	FIntRect AttackPictureRect(const FIntRect& Slot, FName Piece, int32 Percent);
	/** The picture and letter as a piece to lay over a slot of another window (the macro window's selector cells). */
	TSharedRef<SWidget> MakeAttackPicture(const PersonalUIShortcuts::FSlot& Slot, int32 Percent);
	// Automation build B (gvbz, 2026-12-06): the function selector's icons in the macro window, and the Target Self slot's.
	/**
	 * Automation build B changes (gvbz, 2026-12-06): the macro window's Wand Spell cell draws the icon of the game's plain Wand item
	 * (weenie class 2472: the brown wand with the pink tip). The weenie is not in the DAT files: its Icon was read from the world
	 * database (v0.9.296, ace-test); the picture is the portal data's, drawn as the item art draws an icon (IconsForGameIcon).
	 */
	inline constexpr int32 WandItemClass = 2472;
	inline constexpr int32 WandItemIconId = 0x06001578;
	/** The game's element icons of fire, frost, acid and lightning, four small icons two by two in that order, to lay over a slot. */
	TSharedRef<SWidget> MakeElementsPicture();
	/** The skill whose icon a Target Self slot shows: Assess Person (the skill table's id). */
	inline constexpr int32 SelfIconSkill = 19;
	/** That icon (0x06...), read once from the game's skill table; 0 without the game's data. */
	int32 SelfIconId();
	/** Tests: the icon in place of the game's (0: the game's). */
	void SetSelfIconForTests(int32 Icon);
	/** A game icon (0x06...) on the plain ground, as the item art draws it (null without the art or the icon). */
	FIcons IconsForGameIcon(int32 IconId);
	/** Automation build C: a recovery function's icon: its vital's icon as the Character section draws it (PersonalUICharacterModel::VitalIcon). */
	int32 RecoveryIconId(PersonalUIRecovery::EVital Vital);
	/**
	 * Fixes after build 4b: an item slot's look without the item's icon overlay (a summoning essence's level, such as 50, at the bottom
	 * left), its underlay and the rest as IconsFor. The Shortcut Menu's slots of an essence only.
	 */
	FIcons IconsWithoutOverlay(const PersonalUIShortcuts::FSlot& Slot);
	FIcons IconsForItem(int32 Guid);
	/** Tests: the icons from here (null: the game's). */
	void SetIconsForTests(TFunction<FIcons(const PersonalUIShortcuts::FSlot& Slot, int32 AuxItem)> Icons);

	/** The dragged slot at the pointer (on the modal layer). */
	TSharedRef<SWidget> MakeDragFloat();
	bool IsDragging();
	/** Console helper (personal.UI.Shortcuts where ...): a point of the bars in desktop pixels. */
	bool WherePoint(const TArray<FString>& Args, FVector2D& Out);
	/** Console helper: a field of the open macro window set as typed (name, commands, delay, search). */
	void SetMacroField(const FString& Field, const FString& Text);

	/** The key label's box and text (css px; bold 10/12, gold-300 on black at 80%, 3 css px in from the slot's top right). */
	inline constexpr float KeyBoxHeightCss = 12.f;
	inline constexpr float KeyInsetCss = 3.f;
	inline constexpr float KeyPadCss = 3.f;

	/**
	 * After-merge build 3 (gvbz, 2026-12-02, ShortcutMenu_SlotLine.png B): the Shortcut Menu's slots only. A thin line (thin-line) on each
	 * slot's outer pixel ring, inside its box, its corners rounded; the slot's ground is drawn inside the line (nothing of it shows outside
	 * the line's corners), and the slot picture's baked dark ring outside its box is not drawn. The pitch, the menu's size and the shared
	 * grid do not change, so the lines of neighboring slots are 2 css px apart.
	 * The line is drawn from a small mask (one box a slot) made in the client the first time a size is painted (when the scale changes)
	 * and kept: exact at every own scale of the menu and every step, nothing baked, nothing made per frame.
	 */
	/** The line's width: 1 css px, a whole pixel (2 px at 160%). */
	int32 SlotLineWidthPx(int32 Percent);
	/** The corners' radius: 2 css px by the size table's rounding (2, 2, 2, 3, 3 at the five steps). */
	int32 SlotLineRadiusPx(int32 Percent);
	/** The line at a pixel of a slot Size px square: the pixel's middle inside the rounded square and not inside the one inset by Width. */
	bool IsSlotLinePixel(int32 Size, int32 Width, int32 Radius, int32 X, int32 Y);
	/** The mask for a slot Size px square at a percent (white where the line is, clear elsewhere); null if it could not be made. */
	const FSlateBrush* SlotLineBrush(int32 Size, int32 Percent);
	/** Tests: how many masks were made so far. */
	int32 SlotLineMasksMadeForTests();
	/**
	 * Automation build 3 second changes (gvbz, 2026-12-05): a Buff Sequence slot's two marks stand in one column. The Autocast arrow's
	 * picture (mark_autocast, mark_autocast_paused) has clear columns at its left: 1 px at 80, 100 and 120%, 2 px at 140 and 160%
	 * (scaled with the picture at an own scale of the menu). The arrow is drawn 2 css px in from the slot's left and top; the Buff While
	 * Idle figure (mark_buff_idle, no clear column) has its left edge on the arrow's left edge as drawn, 3 css px above the slot's bottom line.
	 */
	int32 AutocastInkLeftPx(int32 Percent);
	/** Where the arrow's picture is drawn in a slot (px from the slot's left top, the pressed shift left out). */
	FIntPoint AutocastMarkAtPx(int32 Percent);
	/** Where the figure's picture (FigureSize px) is drawn in a slot Size px with a line LineW px wide. */
	FIntPoint IdleMarkAtPx(FIntPoint Size, FIntPoint FigureSize, int32 LineW, int32 Percent);
}

/** A page arrow: page_arrow_<up|down|left|right>, _hover under the pointer; a click turns the page. */
class SPersonalUIShortcutArrow : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIShortcutArrow) : _Direction(0), _Percent(100) {}
		/** 0 up (next page), 1 down (previous), 2 left (previous), 3 right (next). */
		SLATE_ARGUMENT(int32, Direction)
		/** The percent the menu is drawn at. */
		SLATE_ARGUMENT(int32, Percent)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	FName GetPiece() const;
	int32 GetDirection() const { return Direction; }
	/** +1 or -1. */
	int32 GetDelta() const { return Direction == 0 || Direction == 3 ? 1 : -1; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	/** Page lock: not while the macro window is open (drawn not available: the rest look at half brightness). */
	virtual bool CanActNow() const override;

private:
	int32 Direction = 0;
	int32 Percent = 100;
};

/**
 * The Shortcut Menu's head buttons (2026-11-29): - (Smaller) and + (Larger), the empty window button with its mark (bold 15, gold-300,
 * centered by its ink), and Pin; drawn at the menu's percent. At its limit (80% or 200%) a button has the disabled look and does nothing.
 */
class SPersonalUIShortcutHeadButton : public SPersonalUIPressable
{
public:
	enum class EKind : uint8
	{
		Smaller,
		Larger,
		Pin,
		/** After-merge build 3: winbtn_close; hides the menu (PersonalUIShortcutBars::SetMenuShown). No tooltip. */
		Close,
		/** Plan 57: winbtn_clear (the bin); asks, then clears every slot of the page shown. Tooltip Clear Page; not available on an empty page. */
		ClearPage,
	};

	SLATE_BEGIN_ARGS(SPersonalUIShortcutHeadButton) : _Kind(EKind::Pin), _Percent(100) {}
		SLATE_ARGUMENT(EKind, Kind)
		SLATE_ARGUMENT(int32, Percent)
		/** The menu whose tooltip anchor shows the button's label (- and +). */
		SLATE_ARGUMENT(TWeakPtr<class SPersonalUIShortcutBar>, Bar)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	EKind GetKind() const { return Kind; }
	/** The tooltip's label: Smaller, Larger or Pin. */
	FString GetLabel() const;
	FString GetGlyph() const;
	FName GetPiece() const;
	FLinearColor GlyphColor() const;
	/** The scale is at this button's limit: disabled. */
	bool IsAtLimit() const;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	/** Tests: the tooltip as the hover wait shows it. */
	void ShowTipForTests();

protected:
	virtual bool CanActNow() const override;

private:
	EKind Kind = EKind::Pin;
	int32 Percent = 100;
	TWeakPtr<class SPersonalUIShortcutBar> Bar;
	double HoverSince = -1.0;
	FVector2D LastCursor = FVector2D::ZeroVector;
};

class SPersonalUIShortcutBar;

/** A slot of a bar: drawn from the model as it paints; a click uses it, a drag moves it (to another slot: a swap; out: cleared), a right
 *  click opens its menu; its tooltip after half a second. */
class SPersonalUIShortcutSlot : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIShortcutSlot) : _Place(0), _bAux(false) {}
		SLATE_ARGUMENT(int32, Place)
		SLATE_ARGUMENT(bool, bAux)
		SLATE_ARGUMENT(TWeakPtr<SPersonalUIShortcutBar>, Bar)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	int32 GetPlace() const { return Place; }
	bool IsAux() const { return bAux; }
	/** The slot's model now (aux: the shortcut's item as a slot). */
	PersonalUIShortcuts::FSlot GetSlot() const;
	bool IsFilled() const;
	/**
	 * After-merge build 3: Hide Blank Slots hides this slot now: a Shortcut Menu slot, blank, the option on, the menu pinned with no
	 * Quick-show, and nothing dragged (a slot, an item from the Backpack or a pack window, a spell). It then draws nothing and takes no press.
	 */
	bool IsHiddenBlank() const;
	/** After-merge build 1: an item in this slot shows the protection mark (the Backpack's rule, PersonalUIBackpack::IsItemShownProtectedAt). */
	static bool IsItemMarked(int32 Guid);
	/**
	 * Fixes after build 1: IsItemMarked kept for one slot and worked out again only when the item, the client's inventory (its
	 * revision), the Backpack's snapshot or the protection changed. The slot's paint asks this, not IsItemMarked.
	 */
	struct FMarkCache
	{
		int32 Guid = 0;
		uint64 Inventory = MAX_uint64;
		uint64 Snapshot = MAX_uint64;
		uint64 Protection = MAX_uint64;
		bool bMarked = false;
	};
	static bool IsItemMarkedCached(FMarkCache& Cache, int32 Guid);
	/** Tests: how often a slot's mark was worked out (IsItemMarkedCached). */
	static int32 MarkUpdatesForTests();
	FName GetPieceName() const;
	/** The key label shown (empty: none or hidden). */
	FString GetKeyLabel() const;
	/** The key label's box in this widget's pixels (empty when none is drawn). */
	FIntRect KeyBoxPx() const;
	/** The count shown (empty: none); the uses left in its place when the slot shows them. */
	FString GetCountText() const;
	/** Fixes after build 4b: the uses left shown at the bottom right (Shortcut Menu only), -1: none (the count shows). */
	int32 GetUsesLeft() const;
	bool IsReadyLook() const;
	/**
	 * After-merge build 4a: an element changer whose element every switchable war spell on the page shown has
	 * (PersonalUIShortcutBars::PageElement): drawn with the orange square (slot_protected's orange, 2 css px) just inside its slot line.
	 */
	bool IsChangerMarked() const;
	/**
	 * After-merge build 4a, Cooldown Timers: the whole seconds left of this slot's running cooldown (PersonalUIShortcutBars::CooldownEndAt),
	 * 0 for none (the Auxiliary Menu never has one). The cover is grey over the symbol inside the line, the seconds centered in the meter
	 * text's face (bold 12), under the key label.
	 */
	int32 CooldownSeconds() const;
	/** The cover's seconds text as drawn now, made again only when the whole seconds (or the percent) change; and how often it was made. */
	FString GetCoverText() const { return Cover.Text; }
	static int32 CoverTextsMadeForTests();
	/**
	 * Fixes after build 3: the shade over this slot inside its line (above the icon, under the key label), or false for none. While its
	 * macro runs (on the page shown): green #3CC850 pulsing between 10% and 30% (PersonalUIShortcutBars::MacroShadeAlpha); red #D73228 at
	 * 45% in its place for 0.2 seconds after its key stopped the macro.
	 * After-merge build 4a (gvbz, 2026-12-02): a press on the running macro's slot stops the macro at the press, drag or not; the slot is red
	 * while that button is held (not while it is dragged), and the release never starts the macro again.
	 * Plan 50 (gvbz, 2026-12-12): the same red, steady, on an attack slot out of range of the selected enemy
	 * (PersonalUIShortcutBars::IsRangeOutAt), under the key label and the height's letter.
	 */
	bool MacroShade(FLinearColor& Out) const;
	/** The tooltip's title and lines. */
	FString TipTitle() const;
	TArray<FString> TipLines() const;
	bool IsDragging() const { return bDragging; }
	/** The percent its bar is drawn at. */
	int32 GetPercent() const;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void EndDrag(FVector2D Absolute);
	int32 Place = 0;
	bool bAux = false;
	TWeakPtr<SPersonalUIShortcutBar> Bar;
	FVector2D PressAbs = FVector2D::ZeroVector;
	bool bDragging = false;
	bool bRightDown = false;
	/** After-merge build 4a: this press stopped the running macro (red while held; its release does not act). */
	bool bStoppedOnPress = false;
	double HoverSince = -1.0;
	FVector2D LastCursor = FVector2D::ZeroVector;
	/** Fixes after build 1: the item's protection mark as last worked out (paint is const). */
	mutable FMarkCache Mark;
	/** After-merge build 4a: the cooldown cover's seconds text and its ink, kept between paints. */
	struct FCoverText
	{
		int32 Seconds = 0;
		int32 Percent = 0;
		FString Text;
		FIntRect Ink;
	};
	mutable FCoverText Cover;
};

/** The main bar (bAux false) or the auxiliary bar: the window's look, its pieces and its menu and tooltip anchor. */
class SPersonalUIShortcutBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIShortcutBar) : _bAux(false)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(bool, bAux)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceButtonLook)
	SLATE_END_ARGS()

	virtual ~SPersonalUIShortcutBar() override;
	void Construct(const FArguments& InArgs);
	static TSharedPtr<SPersonalUIShortcutBar> FindIn(const TSharedPtr<SWidget>& Content);

	bool IsAux() const { return bAux; }
	const FString& GetWindowId() const { return WindowId; }
	bool IsChromeShown() const;
	/** The percent it is drawn at now (built): the Shortcut Menu's own, the Auxiliary Menu's Interface Scale. */
	int32 GetPercent() const { return BuiltPercent; }
	/** The percent it should be drawn at. */
	int32 PercentNow() const;
	/** The point (desktop pixels) is on the bar as it is drawn now (pinned: its ground only). */
	bool IsOver(FVector2D Absolute) const;
	/** The place (main) or slot (aux) under the point, or INDEX_NONE. */
	int32 SlotAt(FVector2D Absolute) const;
	/** Draws again (the model, a key, an option changed); the page number follows. */
	void Refresh();
	const PersonalUIShortcutBarsWidgets::FLayoutPx& GetLayout() const { return L; }

	// The pieces, for tests and pictures.
	TSharedPtr<SPersonalUIShortcutSlot> GetSlot(int32 Place) const;
	const TArray<TSharedPtr<SPersonalUIShortcutSlot>>& GetSlots() const { return Slots; }
	TSharedPtr<SPersonalUIShortcutArrow> GetArrow(int32 Index) const { return Arrows.IsValidIndex(Index) ? Arrows[Index] : nullptr; }
	TSharedPtr<SPersonalUIShortcutHeadButton> GetPinButton() const { return PinButton; }
	TSharedPtr<SPersonalUIShortcutHeadButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SPersonalUIShortcutHeadButton> GetSmallerButton() const { return SmallerButton; }
	TSharedPtr<SPersonalUIShortcutHeadButton> GetClearPageButton() const { return ClearPageButton; }
	TSharedPtr<SPersonalUIShortcutHeadButton> GetLargerButton() const { return LargerButton; }
	/** The head's empty part (an empty box; null on the Auxiliary Menu). */
	TSharedPtr<SWidget> GetHeadSpace() const { return HeadSpaceBox; }
	TSharedPtr<SWidget> GetNumberBox() const { return NumberBox; }
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	TSharedPtr<SPersonalUIPxCanvas> GetCanvas() const { return Canvas; }
	/** The pinned ground and the window's rectangle in this widget's pixels. */
	FIntRect GetPinnedPx() const { return L.Pinned; }

	/** A slot's menu at a point (desktop pixels). */
	bool OpenMenu(int32 Place, FVector2D Absolute);
	/** The open menu's rows (tests), or none. */
	TSharedPtr<SWidget> GetMenu() const;
	void ShowTip(const SPersonalUIShortcutSlot& Slot, FVector2D Absolute);
	/** A tooltip with only a title (the head buttons: Smaller, Larger). */
	void ShowTitleTip(const FString& Title, FVector2D Absolute);
	void CloseTip();
	FString GetOpenTipTitle() const { return OpenTip; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Build();

	bool bAux = false;
	FString WindowId;
	TOptional<EPersonalUIPressLook> ForceButtonLook;
	int32 BuiltStep = 0;
	int32 BuiltPercent = 100;
	int32 BuiltRows = 0;
	PersonalUIShortcutBarsWidgets::FLayoutPx L;
	FString OpenTip;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SWidget> HeadSpaceBox;
	TSharedPtr<SPersonalUIShortcutHeadButton> PinButton;
	TSharedPtr<SPersonalUIShortcutHeadButton> CloseButton;
	TSharedPtr<SPersonalUIShortcutHeadButton> ClearPageButton;
	TSharedPtr<SPersonalUIShortcutHeadButton> SmallerButton;
	TSharedPtr<SPersonalUIShortcutHeadButton> LargerButton;
	TSharedPtr<SWidget> NumberBox;
	TSharedPtr<SWidget> Blocker;
	/** After-merge build 3: the parts that take presses while pinned: the page column, each slot's cell (the slot and the gap to its right
	 *  and below). */
	TSharedPtr<SWidget> ColumnBlocker;
	TArray<TSharedPtr<SWidget>> CellBlockers;
	TArray<TSharedPtr<SPersonalUIShortcutArrow>> Arrows;
	TArray<TSharedPtr<SPersonalUIShortcutSlot>> Slots;
	TWeakPtr<SWidget> Menu;
};
