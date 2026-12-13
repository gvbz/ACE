#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class STextBlock;
class UACEUIGameplayBinder;

/**
 * New interface, stage F run 2 (2026-11-29): the combat bar and the jump meter (the texture README's "Combat bar" and "Jump meter",
 * hud_rects.json; the analysis report 2026-11-29_UI_StageF_Analysis, parts 2 and 3).
 * - The combat bar: one own window in place of retail's (RootGameplay_FloatyCombatPanel_Field, registered as replaced in every mode).
 *   It shows the binder's own combat state and drives it through the binder's friend line, as retail's bar does: a press on a height
 *   button is retail's pointer press on its button (the charge starts, held), the release anywhere is retail's release; a press or a
 *   drag on the power bar moves the mark (RequestedAttackPower) as retail's slider does; the three toggles are retail's own clicks on
 *   its check boxes (the character options, shared with the Settings page). The keys stay retail's (the binder's key handler).
 *   Shown as retail's bar is: melee and missile combat, not with Advanced Combat Interface, not while the Action Deck hides the
 *   native bar; nothing in magic mode or in peace. Its width is dragged from 560 to 880 css px and kept per character.
 * - The jump meter: one own window, shown while jump is held (the binder's jump fraction, from the controller), and with Advanced
 *   Combat Interface the power bar while an attack charges (retail shows both in its power bar window). Retail's power bar window
 *   (RootGameplay_PowerBar_Field) is hidden by one marked line in UACEUIGameplayBinder::RefreshPowerbarOverlay.
 * The rules have no Slate so they can be tested alone; the widgets are in PersonalUIHudCombatWidgets.cpp.
 */
namespace PersonalUIHudCombat
{
	extern const TCHAR* const CombatId;
	extern const TCHAR* const JumpId;
	/** The retail windows: the combat window and the power bar window (the jump meter and the Advanced power bar). */
	extern const TCHAR* const RetailCombatWindow;
	extern const TCHAR* const RetailPowerBarWindow;

	/** The window's width (css px): 560 (the default and the narrowest) to 1170 (HUD sizes, 2026-11-29; was 880). */
	inline constexpr float MinWidthCss = 560.f;
	inline constexpr float MaxWidthCss = 1170.f;
	inline constexpr float HeightCss = 82.f;
	/** The frame the windows' bands use (the ground and its line fill the window; the line lies outside it). */
	inline constexpr float FrameCss = 3.f;
	/** The jump meter (HUD sizes, 2026-11-29): 560 (the default and the narrowest) to 1170 wide, by its left or right edge; the bar is the width less 20. */
	inline constexpr float JumpWidthCss = 560.f;
	inline constexpr float JumpMaxWidthCss = 1170.f;
	inline constexpr float JumpHeightCss = 32.f;
	inline constexpr float JumpBarInCss = 10.f;

	/** ACEAttackHeight: High 1, Medium 2, Low 3. */
	inline constexpr uint32 High = 1;
	inline constexpr uint32 Medium = 2;
	inline constexpr uint32 Low = 3;
	/** "High", "Medium", "Low". */
	const TCHAR* HeightLabel(uint32 Height);

	/** The binder's combat state as its bar shows it (FPersonalNewInterface::ReadCombat). */
	struct FCombatState
	{
		bool bValid = false;
		/** ACECombatMode: NonCombat 1, Melee 2, Missile 4, Magic 8. */
		int32 Mode = 1;
		/** Advanced Combat Interface (character option 0x0C). */
		bool bAdvanced = false;
		/** The Action Deck's "Hide native melee / missile bar" for this mode. */
		bool bDeckHides = false;
		/** The mark: RequestedAttackPower. */
		float Mark = 0.5f;
		/** The charge: CombatPowerOrAccuracy. */
		float Charge = 0.f;
		bool bCharging = false;
		bool bRequestSent = false;
		bool bRepeating = false;
		uint32 Height = Medium;
		/** Character options 0x00, 0x0D, 0x07. */
		bool bAutoRepeat = false;
		bool bAutoTarget = false;
		bool bViewCombat = false;
		/** The jump's charge shown (JumpChargeDisplayFraction, 0: none). */
		float Jump = 0.f;
	};
	bool IsMeleeOrMissile(int32 Mode);
	bool IsMissile(int32 Mode);
	/** The combat bar is shown: melee or missile, not Advanced, not hidden by the Action Deck (retail's rules for its window). */
	bool ShowsCombatBar(const FCombatState& S);
	/** The charge is drawn (retail's meter shows it while charging, while the request is out and while repeating). */
	bool ShowsCharge(const FCombatState& S);
	/** Advanced: the power bar in the jump meter's window while an attack charges (retail's power bar window, gmPowerbarUI). */
	bool ShowsAdvancedPower(const FCombatState& S);
	/** The jump meter's window is shown: jump held (the fraction over 0.01, as retail), or the Advanced power bar. */
	bool ShowsJumpMeter(const FCombatState& S);
	/** The jump meter's fill: the jump's charge, or the attack's charge for the Advanced power bar. */
	float JumpMeterFill(const FCombatState& S);
	/** The value the power bar's bright part reaches: the charge while it is drawn, else the mark. */
	float BarValue(const FCombatState& S);
	/** "Power" (melee) or "Accuracy" (missile) at the bar's right end. */
	const TCHAR* EndWord(int32 Mode);
	/** The words' font: 700 12px/18px. */
	FSlateFontInfo WordFont();
	/** The right word's width as CSS lays it out (css px): its box is that and 16, 56 at least. */
	float RightWordCss(int32 Mode);

	// --- Retail's charge (the binder's maths, ACEUIGameplayBinder.cpp 3066-3150 and the keys at _Keyboard.cpp 408-426) ---------
	/** The charge after Elapsed seconds: Elapsed over 1 s, or 0.8 s in the dual wield stance; 0 to 1. */
	float ChargeAt(double Elapsed, bool bDualWield);
	/** The power sent at a release: the charge with Advanced, else at least the mark. */
	float ReleasePower(float Mark, float Charged, bool bAdvanced);
	/** The mark after a key's step: rounded to the nearest sixth, then one step (seven places, 0 and 1 included). */
	float StepMark(float Mark, int32 Delta);

	// --- The layout (css px from the window's top left) -------------------------------------------------------------------------
	struct FCssBox
	{
		float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
		float Right() const { return X + W; }
		float Bottom() const { return Y + H; }
	};
	struct FLayout
	{
		/** The power bar (its pictures' inside) and the two words' boxes at its ends. */
		FCssBox Bar;
		FCssBox LeftWord;
		FCssBox RightWord;
		/** The slider between the words: the mark moves along it. */
		FCssBox Slider;
		/** Auto Repeat, Auto Target, View Combat. */
		FCssBox Gems[3];
		/** High, Medium, Low. */
		FCssBox Heights[3];
	};
	/** The combat bar's power bar at its widest (css px; HUD sizes, 2026-11-29: 1044; was 754). The pictures are 1150 inside (stone ground, 2026-11-29). */
	inline constexpr float MaxBarCss = 1044.f;
	/** The mark's width (css px). */
	inline constexpr float MarkCss = 14.f;
	/**
	 * The bar at a width (the reference's rects at 560 css px): the bar 10 in and 13 down, 18 high, up to 22 before the height
	 * buttons' column (98 wide at the right); "Speed" 56 wide at its left, the right word as wide as its text and 16 (56 at least);
	 * the gems 28 by 28, 10 apart, 44 down; the height buttons 96 by 26 (the column 98, 2026-11-29), 1 apart, 1 in. RightWordCss: the right
	 * word's text width.
	 */
	FLayout Layout(float WidthCss, float RightWordCss);
	/** The mark's left (css px) at a value. */
	float MarkLeft(const FLayout& L, float Value);
	/** Where the bright part ends (css px): the mark's middle at the value. */
	float BrightEnd(const FLayout& L, float Value);
	/** The value for the pointer at X (css px) holding the mark GrabCss from its left (retail's slider drag). */
	float ValueAt(const FLayout& L, float X, float GrabCss);
	float ClampWidth(float WidthCss);
	float ClampJumpWidth(float WidthCss);

	/**
	 * A bar picture (power_bar_*, jump_bar_*: the longest bar with a pad) drawn W pixels wide: its left W - EndPx pixels, then its
	 * last EndPx pixels (its right edge). The pad is outside the bar on both sides. Pixels of the picture across.
	 */
	struct FBarSpans
	{
		int32 LeftSrc = 0;
		int32 LeftW = 0;
		int32 EndSrc = 0;
		int32 EndW = 0;
	};
	FBarSpans BarSpans(int32 BarPx, int32 TexturePx, int32 PadPx, int32 EndPx);

	// --- Live state, actions, tests ---------------------------------------------------------------------------------------------
	/** The binder's state now (or the test's). */
	FCombatState State();
	void SetStateForTests(TOptional<FCombatState> State);
	/** The window's width now (css px): the character's, kept with its places. */
	float WidthCss();
	void SetWidthCss(float WidthCss);
	/** The jump meter's width now (css px): the character's, kept with its places; console: personal.UI.Combat jumpwidth <n>. */
	float JumpWidthNowCss();
	void SetJumpWidthCss(float WidthCss);
	/** Run helper: the jump meter shown with a charge (0 to 1) as if jump were held, for a real drag and a screenshot; unset: as the game says. */
	void SetJumpShownForRun(TOptional<float> Charge);
	/** A press on a height button (retail's pointer press: the charge starts, held) and its release (wherever it is). */
	void PressHeight(uint32 Height, const TCHAR* Source);
	void ReleaseHeight(const TCHAR* Source);
	/** The mark set on the power bar (retail's slider). */
	void SetMark(float Value, const TCHAR* Source);
	/** A toggle's click: retail's own click on its check box (AutoRepeatAttack, AutoTarget, ViewCombatTarget). */
	void ClickToggle(int32 Index, const TCHAR* Source);
	/** "Auto Repeat", "Auto Target", "View Combat" (the tooltips). */
	const TCHAR* ToggleLabel(int32 Index);
	bool IsToggleOn(const FCombatState& S, int32 Index);
	/** Tests: what the bar did ("press High", "release", "mark 0.25", "toggle AutoRepeatAttack"), the last last. */
	TArray<FString> ActionsForTests();
	void ClearActionsForTests();

	/** The hub (PersonalUIHud::Tick): the two windows opened and closed by the state; retail's window back when the interface goes off. */
	void Tick();
	/** Tests: the windows as the state wants them now (the hub's step without the binder). */
	void SyncWindowsForTests();
	FString Describe();
	/** The retail window each starts at (its place on screen). */
	const TCHAR* RetailWindowFor(const FString& Id);
}

/** A bar of the pictures (the power bar or the jump bar): the empty picture, the full one clipped, the mark, the words at the ends. */
class SPersonalUICombatPowerBar : public SCompoundWidget
{
public:
	enum class EKind : uint8
	{
		/** The combat bar's: Speed and Power (or Accuracy), the mark; a press or a drag moves the mark. */
		Combat,
		/** The jump meter's: Height at the right end, filled with the jump. */
		Jump,
		/** The jump meter's window with Advanced Combat Interface: the power bar's pictures, Power or Accuracy, filled with the charge. */
		Advanced,
	};
	SLATE_BEGIN_ARGS(SPersonalUICombatPowerBar) : _Kind(EKind::Combat) {}
		SLATE_ARGUMENT(EKind, Kind)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	EKind GetKind() const { return Kind; }
	/** The two words' boxes (null when none) and their texts. */
	TSharedPtr<SWidget> GetLeftWord() const { return LeftBox; }
	TSharedPtr<SWidget> GetRightWord() const { return RightBox; }
	FString GetRightText() const;
	/** The mark's rect in this widget's pixels (the combat bar's). */
	FIntRect MarkRectPx() const;
	/** Where the bright part ends now (pixels from the bar's left). */
	int32 BrightPx() const;

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	float ValueNow() const;
	FName FullPiece() const;
	FName EmptyPiece() const;
	/** The mark's slider in this widget's pixels (left, width), the mark's width in pixels. */
	void SliderPx(int32& OutLeft, int32& OutWidth, int32& OutMark) const;
	float ValueAtPx(float LocalX) const;

	EKind Kind = EKind::Combat;
	bool bDragging = false;
	float GrabPx = 0.f;
	TSharedPtr<SWidget> LeftBox;
	TSharedPtr<SWidget> RightBox;
	mutable FIntPoint LastSize = FIntPoint::ZeroValue;
};

/** A height button: height_btn_ready|hover|held, or current|current_hover with the gold arrows; the word centered. Press and hold attacks. */
class SPersonalUIHeightButton : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIHeightButton) : _Height(PersonalUIHudCombat::Medium) {}
		SLATE_ARGUMENT(uint32, Height)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	uint32 GetHeight() const { return Height; }
	FName GetPiece() const;
	TSharedPtr<SWidget> GetTextBox() const { return TextBox; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	uint32 Height = PersonalUIHudCombat::Medium;
	bool bAttacking = false;
	TSharedPtr<SWidget> TextBox;
};

/** A toggle: a small gem (gem_sm_on|off with hover and held) with its symbol (sym_<name>_sm_on|off); a click is retail's check box click. */
class SPersonalUICombatToggle : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICombatToggle) : _Index(0) {}
		SLATE_ARGUMENT(int32, Index)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	int32 GetIndex() const { return Index; }
	FName GetGemPiece() const;
	FName GetSymbolPiece() const;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	int32 Index = 0;
};

/** The combat bar: a black ground at 60% with the thin line around it (outside the window), the power bar, the toggles, the heights. */
class SPersonalUICombatBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICombatBar) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	TSharedPtr<SPersonalUICombatPowerBar> GetPowerBar() const { return PowerBar; }
	TSharedPtr<SPersonalUIHeightButton> GetHeightButton(uint32 Height) const;
	TSharedPtr<SPersonalUICombatToggle> GetToggle(int32 Index) const { return Toggles.IsValidIndex(Index) ? Toggles[Index] : nullptr; }
	FString GetOpenTip() const { return OpenTip; }
	void ShowTipFor(int32 Toggle, FVector2D Pointer);
	void CloseTip();
	static TSharedPtr<SPersonalUICombatBar> FindIn(const TSharedPtr<SWidget>& Content);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Arrange(FIntPoint SizePx);

	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUICombatPowerBar> PowerBar;
	TArray<TSharedPtr<SPersonalUIHeightButton>> Heights;
	TArray<TSharedPtr<SPersonalUICombatToggle>> Toggles;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	FIntPoint ArrangedSize = FIntPoint::ZeroValue;
	int32 ArrangedStep = 0;
	FString ArrangedWord;
	FString OpenTip;
	int32 HoverIndex = INDEX_NONE;
	double HoverSince = -1.0;
};

/** The jump meter: the same ground and line, the jump bar (or the Advanced power bar) 10 in from both ends and 7 down, as wide as the window less 20. */
class SPersonalUIJumpMeter : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIJumpMeter) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	TSharedPtr<SPersonalUICombatPowerBar> GetBar() const { return Bar; }
	static TSharedPtr<SPersonalUIJumpMeter> FindIn(const TSharedPtr<SWidget>& Content);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Build();
	/** The bar 10 in from both ends and 7 down, 18 high, in the window's width (pixels). */
	void Arrange(FIntPoint SizePx);
	TSharedPtr<SPersonalUICombatPowerBar> Bar;
	TSharedPtr<class SPersonalUIPxCanvas> Canvas;
	SPersonalUICombatPowerBar::EKind BuiltKind = SPersonalUICombatPowerBar::EKind::Jump;
	int32 BuiltStep = 0;
	FIntPoint ArrangedSize = FIntPoint::ZeroValue;
};
