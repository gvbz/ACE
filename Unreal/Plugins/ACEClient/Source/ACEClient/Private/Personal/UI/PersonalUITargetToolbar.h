#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIPopupAnchor;
class STextBlock;
class UACEUIGameplayBinder;
struct FSlateBrush;

/**
 * New interface: the target bar in the retail toolbar's layout (decided by gvbz, 2026-11-28, on TargetBar_sheet.png height B and
 * TargetBar_symbols.png; the texture README's section "Target bar in the retail toolbar's layout"; toolbar_rects.json).
 * - Always on screen while the new interface is on, with or without a selection. It keeps the D5 target bar's window rules
 *   (PersonalUITargetBar: its place, moving by the windows' rule, kept on screen; no Pin, no Close).
 * - Inside 344 by 68 css px in the vitals frame (targetbar_frame). The ground is one picture per stance and pack state
 *   (toolbar_ground_<stance>[_pressed]_<closed|open>), never built from parts or stretched.
 * - Left: retail's stance picture; a click is retail's own stance button (peace to the held weapon's mode and back), the pressed
 *   picture while held, the ammo count on the missile picture as retail writes it.
 * - Top row: six gems (Community, Spells, Character, Shortcut Menu, World, Settings). A click opens the section as the retail toolbar's
 *   button does through the takeovers; a second click closes it; green while a window shows the section. A section with no
 *   takeover yet (World, Settings) is drawn disabled and does nothing. Tooltip: the section's name.
 * - Second row: the hand (Use Selected Object) and the magnifying glass (Examine Selected Object), retail's own steps; between them
 *   the selected thing's name and under it the health meter (a creature or a player) or the mana meter (an owned item with mana).
 * - Right: retail's toolbar bag, closed or open with the Backpack; a click opens and closes the Backpack; an item dropped on it
 *   goes into the main pack (retail's drop on its toolbar bag; several items by the Backpack's own rules); the drag-over picture
 *   while an item is over it.
 * - Draw order: ground, hand and glass, gems, text and meter. Everything on whole pixels at every step.
 */
namespace PersonalUITargetToolbar
{
	/** The parts that take a press. */
	enum class EPart : uint8
	{
		None,
		Stance,
		Pack,
		Use,
		Examine,
		Gem0,
		Gem1,
		Gem2,
		Gem3,
		Gem4,
		Gem5,
	};
	inline constexpr int32 NumGems = 6;
	/**
	 * After-merge build 3 (gvbz, 2026-12-02): the fourth gem (Quests before) shows and hides the Shortcut Menu
	 * (PersonalUIShortcutBars::SetMenuShown); always available, on while the menu is shown; tooltip Shortcut Menu; symbol
	 * sym_shortcut_menu_xs; shortcutmenu on the console. Quests opens from its tab and its key commands.
	 */
	inline constexpr int32 ShortcutMenuGem = 3;
	EPart GemPart(int32 Gem);
	/** INDEX_NONE for a part that is not a gem. */
	int32 GemOf(EPart Part);
	const TCHAR* PartName(EPart Part);

	enum class EMeter : uint8
	{
		None,
		Health,
		Mana,
	};

	/** The gem's section in the main menu (Community, Spells, Character, World, Settings), or Shortcut Menu for the fourth (its tooltip). */
	const TCHAR* GemSection(int32 Gem);
	/** The retail page the retail toolbar's button for the gem opens (its takeover opens the section). */
	const TCHAR* GemRetailPage(int32 Gem);
	/** The gem's symbol (sym_<name>_xs_off / _on). */
	const TCHAR* GemSymbol(int32 Gem);

	/** A tooltip's top left from the pointer: clear of the cursor's picture as drawn (PersonalUITipPlace; it was 14 by 22 css px). */
	FVector2D TipOffsetPx(int32 Step);
	/**
	 * Where a tooltip of Size opens for the pointer at Pointer (desktop pixels): at the offset, moved in only as far as it must to stay
	 * inside Bounds (the screen) at the right and bottom edges. It stays there while the pointer stays on the part.
	 */
	FVector2D TipPlace(FVector2D Pointer, FVector2D Size, const FSlateRect& Bounds, int32 Step);

	/** The places in pixels at a step, from the bar's top left (its frame included). */
	struct FLayoutPx
	{
		FIntPoint Size = FIntPoint::ZeroValue;
		int32 Frame = 0;
		/** The ground picture's place (its texture's size). */
		FIntRect Ground;
		FIntRect Stance;
		FIntRect Pack;
		FIntRect Use;
		FIntRect Examine;
		FIntRect Gems[NumGems];
		/** The name's line box: with a meter under it, and alone. */
		FIntRect NameWithMeter;
		FIntRect NameAlone;
		FIntRect Meter;
		/** The ammo count's line box on the stance picture. */
		FIntRect Ammo;
		/** Retail's drag-over picture on the bag (BigBackpack_Icon_DragAccept). */
		FIntRect DragOver;
	};
	FLayoutPx Layout(int32 Step);
	/** The bar's size with its frame. */
	FIntPoint SizePx(int32 Step);
	/** Stage E5: the ground's parts that stay solid at any Target Bar Opacity (the stance picture, the bag, the two gold lines). */
	TArray<FIntRect> SolidGroundParts(const FLayoutPx& L, int32 Step);
	FIntRect PartRect(const FLayoutPx& L, EPart Part);
	/** The part under a point (pixels from the bar's top left); gems over the hand and the glass over the ground's areas. */
	EPart PartAt(const FLayoutPx& L, FIntPoint Point);

	/** The ground's picture for a combat mode (ACECombatMode), held or not, and the Backpack open or closed. */
	FName GroundName(int32 Mode, bool bPressed, bool bOpen);
	/** The gem's body for its state and look (gem_xs_*). */
	FName GemBodyName(bool bOn, EPersonalUIPressLook Look, bool bEnabled);
	FName GemSymbolName(int32 Gem, bool bOnSymbol);

	// --- What the bar shows and does: the live client, or a test's ------------------------------------------------------------
	struct FEnv
	{
		TFunction<int32()> CombatMode;
		TFunction<int32()> Ammo;
		TFunction<bool()> IsPackOpen;
		TFunction<bool(int32 Gem)> IsSectionOpen;
		TFunction<bool(int32 Gem)> IsGemEnabled;
		TFunction<void()> ClickStance;
		TFunction<void()> ClickPack;
		TFunction<void(int32 Gem)> ClickGem;
		TFunction<void()> Use;
		TFunction<void()> Examine;
		/** An item dropped on the bag (one item: retail's drop on its bag). */
		TFunction<void(int32 Item, int32 Amount)> PutInMainPack;
		/** An item is dragged over the bag now (the drag-over picture). */
		TFunction<bool()> IsDragOverPack;
	};
	/** The live client's: the binder's combat mode and steps, the main menu's windows, the Backpack's drags. */
	FEnv LiveEnv();
	/** Tests: another env (null: the live one again). */
	void SetEnvForTests(const FEnv* Env);
	const FEnv& Env();

	/** The bar's state as drawn now. */
	int32 CombatMode();
	bool IsPackOpen();
	bool IsSectionOpen(int32 Gem);
	bool IsGemEnabled(int32 Gem);
	/** The meter under the name for the selection now, and its share. */
	EMeter MeterFor(float& OutShare);
	/** Acts as a click on the part (tests and the console; a disabled gem does nothing). */
	void Click(EPart Part);

	/** The binder of the gameplay screen (null outside the world). */
	UACEUIGameplayBinder* Binder();

	/** The pack's place on the screen (desktop pixels) of the bar on the screen; empty when the bar is not shown. */
	FSlateRect PackAbsolute();
	/** A point (desktop pixels) is on the bar's bag (a drop target). */
	bool IsOverPack(FVector2D Absolute);

	/** Registers the retail toolbar and spell bar as replaced windows (once; the new interface's switch hides and shows them). */
	void RegisterReplacedWindows();
	void UnregisterReplacedWindows();
	/** Once a frame: the retail spell bar hidden while the new interface is on, shown again as it was when it goes off. */
	void Tick();
	FString Describe();
}

/** The bar's look and its mouse; it paints itself from the state every frame. */
class SPersonalUITargetToolbar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUITargetToolbar) {}
		/** Pictures: this part drawn in this look whatever the mouse does. */
		SLATE_ARGUMENT(PersonalUITargetToolbar::EPart, ForcePart)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Builds the name again when the selection's name or the step changed; the host calls it every frame. */
	void Sync();
	/** Tests: build again now. */
	void Refresh();
	/** Tests: how often it was built (a drag or a meter change builds nothing). */
	int32 GetBuilds() const { return Builds; }
	TSharedPtr<SWidget> GetNameBox() const { return NameBox; }
	const FString& GetShownName() const { return ShownName; }
	PersonalUITargetToolbar::EMeter GetMeter() const { return Meter; }
	float GetMeterShare() const { return MeterShare; }
	/** The look a part is drawn in now. */
	EPersonalUIPressLook LookOf(PersonalUITargetToolbar::EPart Part) const;
	PersonalUITargetToolbar::EPart GetHeld() const { return Held; }
	/** Tests (2026-11-30): the press started a move of the bar (it follows the pointer with the mouse captured until the release). */
	bool IsMoving() const { return bMoving; }
	PersonalUITargetToolbar::EPart GetHover() const { return Hover; }
	FName GetGroundName() const;
	/** The tooltip open now (empty: none). */
	FString GetOpenTip() const { return OpenTip; }
	/** The pointer's hot spot (desktop pixels) when the open tooltip opened. */
	FVector2D GetTipPointer() const { return TipPointer; }
	/** Tests: the tooltip of a part shown now, as the hover wait does. */
	void ShowTipFor(PersonalUITargetToolbar::EPart Part);
	void CloseTip();
	/** Tests: the pointer (desktop pixels) a tooltip opens for in place of the mouse's (unset: the mouse's). */
	void SetPointerForTests(TOptional<FVector2D> Absolute) { TestPointer = Absolute; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	void Build();
	PersonalUITargetToolbar::EPart PartUnder(const FGeometry& G, FVector2D Absolute) const;

	PersonalUITargetToolbar::EPart ForcePart = PersonalUITargetToolbar::EPart::None;
	TOptional<EPersonalUIPressLook> ForceLook;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<SWidget> NameBox;
	TSharedPtr<STextBlock> NameText;
	FString ShownName;
	int32 ShownStep = 0;
	PersonalUITargetToolbar::EMeter Meter = PersonalUITargetToolbar::EMeter::None;
	PersonalUITargetToolbar::EMeter BuiltMeter = PersonalUITargetToolbar::EMeter::None;
	float MeterShare = 0.f;
	int32 ShownAmmo = 0;
	int32 Builds = 0;
	PersonalUITargetToolbar::EPart Held = PersonalUITargetToolbar::EPart::None;
	PersonalUITargetToolbar::EPart Hover = PersonalUITargetToolbar::EPart::None;
	bool bHeldOver = false;
	bool bMoving = false;
	FVector2D DownAt = FVector2D::ZeroVector;
	FIntPoint StartPlace = FIntPoint::ZeroValue;
	double HoverSince = -1.0;
	FString OpenTip;
	FVector2D TipPointer = FVector2D::ZeroVector;
	TOptional<FVector2D> TestPointer;
};
