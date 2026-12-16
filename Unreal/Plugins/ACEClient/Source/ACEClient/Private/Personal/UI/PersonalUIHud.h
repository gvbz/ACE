#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Dom/JsonObject.h"

class SConstraintCanvas;
class SWidget;
class UACEClientSubsystem;
class UACEUIGameplayBinder;
struct FPersonalUIConfirmForm;
struct FPersonalUIWindowSaved;

/**
 * New interface, stage F (2026-11-29): the pieces on screen during play (the texture README's section "Stage F: pieces on screen
 * during play", hud_rects.json). This file holds their rules, with no Slate so
 * they can be tested alone, and the hub that puts them on the new interface's layer. The widgets are in PersonalUIHudWidgets.h.
 * - Vitals bars: one own window (the three vials) in four forms (after-merge build 2: horizontal or vertical, stacked or not, kept per
 *   character), its length sized by its edges (HUD sizes, 2026-11-29: the vials 13 to 25 high in seven steps). A click shows or hides
 *   the numbers, through retail's own click (the same saved setting).
 * - Status bar: one own window with the seven indicators; each shows and acts as retail's does; Log Off asks first.
 * - Effects window: one window; the two indicators and the two keys switch its list, the same again closes it.
 * - Link status window: opened by its indicator and its key.
 * - Notices: the client's notices drawn by own code (one marked line in UACEUIGameplayBinder::ShowTransientInfo).
 * - World tooltip: the hover name in the own one-line tooltip (one marked line in AACEPlayerController::PollObjectHover); none
 *   with the character option Display 3D Tooltips off.
 * Every piece is a window on the windows' desk: it moves by the windows' rule (UI lock, Quick-show), snaps, scales with Interface
 * Scale and keeps its place per character (Saved/Personal/UIHud.json). It starts where the retail piece it replaces is. The retail
 * pieces are registered as replaced: hidden while the new interface is on, back when it is off.
 */
namespace PersonalUIHud
{
	/** Long check fixes: narrow list windows of this kind are the examine window's width (its inside, 360 css px). */
	inline constexpr float EffectsInsideWidthCss = 360.f;

	// --- Window ids ----------------------------------------------------------------------------------------------------------
	extern const TCHAR* const VitalsId;
	extern const TCHAR* const StatusId;
	extern const TCHAR* const EffectsId;
	extern const TCHAR* const LinkId;
	/** The windows, in that order: the four of run 1, then the combat bar and the jump meter (PersonalUIHudCombat.h). */
	TConstArrayView<const TCHAR*> WindowIds();

	// --- Vitals ----------------------------------------------------------------------------------------------------------------
	/**
	 * HUD sizes (2026-11-29, the texture README's "HUD sizes and the Shortcut Menu's head"): the vials' length 160 to 1200 css px (210 by
	 * default), dragged by the left or right edge; their height in seven steps (13, 15, ..., 25; 17 by default), dragged by the top or
	 * bottom edge (2026-12-02: no corners, one axis at a time). Both kept per character and shared by the vertical form, where the edges swap.
	 */
	inline constexpr float MinLengthCss = 160.f;
	/** After-merge build 2: the whole window's length along the bars, up to 1200 (each bar in one row or one column a third of it). */
	inline constexpr float MaxLengthCss = 1200.f;
	inline constexpr float DefaultLengthCss = 210.f;
	inline constexpr int32 MinVialCss = 13;
	inline constexpr int32 MaxVialCss = 25;
	inline constexpr int32 DefaultVialCss = 17;
	inline constexpr int32 NumVialHeights = (MaxVialCss - MinVialCss) / 2 + 1;
	/** The frame band (2 css px; after-merge build 2: the thin line on its outer css px, the ground inside); the vials 1.5 under its inside's top and over its bottom, one under the other. */
	inline constexpr float VitalsFrameCss = 2.f;
	inline constexpr float VialTopCss = 1.5f;
	/** The vial picture's right end, kept whole at every length. */
	inline constexpr float VialEndCss = 12.f;

	/**
	 * After-merge build 2 (gvbz, 2026-12-01): the vitals' four forms. One place and one size are shared by all four: the length is the
	 * window's length along the bars (in one row or one column each bar is a third of it), the height the vials'. The form is kept per
	 * character in UIHud.json with the place and size; a character with none starts stacked, vertical when the old option Vertical
	 * Vitals Bars is on ([Personal.UI] VerticalVitalsBars, read then and never written).
	 */
	enum class EVitalsForm : uint8
	{
		/** Three full-length bars one under the other, Health on top. */
		HorizontalStacked,
		/** The three bars end to end: Health at the left, then Stamina, then Mana. */
		HorizontalRow,
		/** Three full-length bars side by side, Health at the left. */
		VerticalStacked,
		/** One column: Mana at the top, then Stamina, Health at the bottom (one row turned a quarter left). */
		VerticalColumn,
	};
	bool IsVerticalForm(EVitalsForm Form);
	bool IsStackedForm(EVitalsForm Form);
	EVitalsForm FormOf(bool bVertical, bool bStacked);
	/** The form's name in UIHud.json: "horizontal stacked", "horizontal row", "vertical stacked", "vertical column". */
	const TCHAR* FormName(EVitalsForm Form);
	bool FormFromName(const FString& Name, EVitalsForm& Out);

	/** The nearest of the seven heights (13 to 25, odd). */
	int32 ClampVial(int32 VialCss);
	/** The inside across the vials for a height and 1.5 above and below: three vials stacked (42, 48, ..., 78), one vial in a row (16, 18, ..., 28). */
	float ThickCss(int32 VialCss, bool bStacked = true);
	/** The height whose inside across is nearest Thick (css px). */
	int32 VialForThickCss(float ThickCss, bool bStacked = true);
	/** The numbers' size (bold, css px): 10 at 13, 11 at 15, ..., 16 at 25. */
	float TextCssFor(int32 VialCss);
	/** The full vial's picture for a vital (0 health, 1 stamina, 2 mana) at a height: vital_<kind>_full_<h>. */
	FName VialPiece(int32 Index, int32 VialCss);
	struct FVital
	{
		int32 Current = 0;
		int32 Max = 0;
		/** Current over maximum, 0 to 1 (0 with no maximum). */
		float Share() const;
		/** "689/689" (no spaces). */
		FString Numbers() const;
		/** The share as the vertical form reads it: "100%" (rounded; 100% only when full, 0% only when empty). */
		FString Percent() const;
	};
	struct FVitals
	{
		bool bValid = false;
		FVital Health;
		FVital Stamina;
		FVital Mana;
		const FVital& Get(int32 Index) const { return Index == 0 ? Health : Index == 1 ? Stamina : Mana; }
	};
	FVitals VitalsFrom(const FACEPlayerVitals& V);
	/** The player's vitals now (the client's, re-read every frame as retail's bars do), or the test's. */
	FVitals Vitals();
	void SetVitalsForTests(TOptional<FVitals> Vitals);

	float ClampLength(float LengthCss);
	/** The window's inside (css px): the length along the vials, ThickCss across; turned for the vertical forms. */
	FVector2D VitalsInsideCss(float LengthCss, int32 VialCss, EVitalsForm Form);
	/** The stacked forms. */
	FVector2D VitalsInsideCss(float LengthCss, int32 VialCss, bool bVertical);
	/** The inside across at a step snapped to the nearest height's (pixels): the desk's own sizes for the vitals. */
	int32 SnapThickPx(int32 WantedPx, int32 Step, bool bStacked = true);
	/** The height whose inside across is ThickPx pixels at a step (the nearest when none is exactly). */
	int32 VialForThickPx(int32 ThickPx, int32 Step, bool bStacked = true);
	/**
	 * A vial of LengthPx drawn from the picture (TextureW wide, the longest length): the picture's left LengthPx - EndPx pixels,
	 * then its last EndPx pixels (its right end), so the end is whole at every length and nothing is stretched.
	 */
	struct FVialSpans
	{
		int32 LeftSrc = 0;
		int32 LeftW = 0;
		int32 EndSrc = 0;
		int32 EndW = 0;
	};
	FVialSpans VialSpans(int32 LengthPx, int32 TextureW, int32 EndPx);
	/**
	 * After-merge build 2: the vial pictures are 600 css px long (VialPictureCss); a longer vial repeats the picture's middle, so nothing
	 * is stretched and no picture is baked. The middle repeats every 30 css px at every step (measured on the 105 pictures: 24, 30, 36,
	 * 42 and 48 px at 80 to 160%; at 100% every 6 px, which 30 holds five times), from about 33 css px in to 20 css px before the end.
	 * A vial longer than the picture: the picture up to RepeatTo, then the whole periods of [RepeatFrom, RepeatTo) again as often as
	 * needed (the last one cut where the length ends), then the picture's last EndPx pixels. RepeatFrom and RepeatTo are a whole number
	 * of periods apart, so the middle runs on without a seam; the end is whole. At or under the picture's length: VialSpans's two parts.
	 */
	struct FVialPart
	{
		/** Where the part starts in the vial, where it is taken from in the picture, and its width (pixels). */
		int32 Dst = 0;
		int32 Src = 0;
		int32 W = 0;
	};
	inline constexpr float VialPictureCss = 600.f;
	inline constexpr float VialPeriodCss = 30.f;
	/** The repeated middle's start in the picture, and how far before the picture's end its last whole period may end (css px). */
	inline constexpr float VialRepeatFromCss = 70.f;
	inline constexpr float VialRepeatEndGapCss = 40.f;
	/** The repeated part of the picture at a step (pixels): [Min.X, Max.X); Min.Y is the period. */
	FIntRect VialRepeatPx(int32 TextureW, int32 Step);
	TArray<FVialPart> VialParts(int32 LengthPx, int32 TextureW, int32 EndPx, int32 Step);
	/** How much of a vial is filled: the share of its length, rounded; 0 only at 0, the whole length only at 1. */
	int32 FillPx(int32 LengthPx, float Share);
	/** The old option Vertical Vitals Bars (GameUserSettings.ini [Personal.UI]): read only for a character with no saved form. */
	inline constexpr const TCHAR* VerticalKey = TEXT("VerticalVitalsBars");
	/** The current character's form (kept in UIHud.json). */
	EVitalsForm VitalsForm();
	/** Sets the current character's form and saves it; the window switches at once (the same place, length and height). */
	void SetVitalsForm(EVitalsForm Form, const TCHAR* Source);
	bool IsVertical();
	bool IsStacked();
	/** The orientation, keeping stacked or not (the console: personal.UI.Hud vertical 0|1). */
	void SetVertical(bool bVertical);
	/** The vials' length now (css px): the character's, kept with its places. */
	float VitalsLengthCss();
	/** The vials' height now (css px, 13 to 25): the character's, kept with its places. */
	int32 VitalsVialCss();
	/** Sets both (kept per character); the console: personal.UI.Hud vitals <length> <vial height>. */
	void SetVitalsSize(float LengthCss, int32 VialCss);
	void SetVitalsLengthCss(float LengthCss);
	/** UIHud.json before version 2 (one height, 13): a vitals' saved length is kept and its height becomes the default (17). */
	FPersonalUIWindowSaved UpgradeVitalsSaved(const FPersonalUIWindowSaved& Saved, int32 FileVersion);
	/** The numbers shown: retail's own setting ([ACEClient] ShowVitalNumbers, which retail's click toggles), or the test's. */
	bool ShowNumbers();
	/** A click on the vitals: retail's own click on its health meter (it toggles and saves the setting); tests: the test's. */
	void ClickVitals(const TCHAR* Source);
	void SetShowNumbersForTests(TOptional<bool> bShow);

	// --- Status bar ------------------------------------------------------------------------------------------------------------
	enum class EIndicator : uint8
	{
		Link,
		Beneficial,
		Harmful,
		Vitae,
		Burden,
		Chess,
		LogOff,
		Count
	};
	inline constexpr int32 NumIndicators = int32(EIndicator::Count);
	/** The tooltip: Link Status, Beneficial Spells in Effect, ..., Log Off. */
	const TCHAR* IndicatorLabel(EIndicator Indicator);
	/** The symbol's name in status_sym_<name>_<state>: link, beneficial, harmful, vitae, burden, chess, logoff. */
	const TCHAR* IndicatorSymbol(EIndicator Indicator);
	/** Retail's indicator a click goes through (LinkStatusIndicator, ..., LogoffButton). */
	const TCHAR* IndicatorRetailName(EIndicator Indicator);

	enum class EBand : uint8
	{
		Green,
		Yellow,
		Red,
	};
	/** Retail's link quality (ACELinkQuality: no packets for 5 seconds yellow, 20 red; loss and ping too). */
	EBand LinkBand(const FACELinkStatus& Status);
	/** Burden: green under 100%, yellow from 100%, red from 200% of the capacity. */
	EBand BurdenBand(float Ratio);
	/** Retail's capacity: 150 x buffed Strength + Strength x clamp(30 x carrying capacity augmentations, 0, 150). */
	float BurdenRatio(int32 Burden, int32 BuffedStrength, int32 CapacityAugs);
	/** Spells that count (retail's filter): not vitae, not spell 666, not cooldowns, no spell id from 0x8000 up. */
	bool IsListed(const FACEActiveEnchantment& E);

	struct FIndicators
	{
		EBand Link = EBand::Green;
		bool bBeneficial = false;
		bool bHarmful = false;
		bool bVitae = false;
		EBand Burden = EBand::Green;
		bool bChess = false;
	};
	/** The indicators from what the client knows (retail's rules, Status 496-559). */
	FIndicators IndicatorsFrom(const TArray<FACEActiveEnchantment>& Enchantments, const FACELinkStatus& Link, bool bHasVitae, float VitaeMul,
		float BurdenRatioValue, bool bChess);
	/** Live (the client's and the binder's), or the test's. */
	FIndicators Indicators();
	void SetIndicatorsForTests(TOptional<FIndicators> Indicators);
	/** status_sym_<symbol>_<state> for the indicator in a state. */
	FName SymbolPiece(EIndicator Indicator, const FIndicators& State);
	/**
	 * A click on an indicator: retail's own click on its indicator (the takeovers open the effects and link status windows; vitae and
	 * chess open retail's pages; burden opens nothing while the new interface is on, as decided 2026-11-27). Log Off asks first
	 * ("Log Off", "This will exit your character from the game world.", Ok, Cancel); Ok is retail's own log off click.
	 */
	void ClickIndicator(EIndicator Indicator, const TCHAR* Source);
	/** Tests: what a click did ("retail LinkStatusIndicator", "question Log Off", ...), the last first. */
	TArray<FString> ClicksForTests();
	void ClearClicksForTests();

	// --- Effects ---------------------------------------------------------------------------------------------------------------
	enum class EEffects : uint8
	{
		None,
		Beneficial,
		Harmful,
	};
	const TCHAR* EffectsTitle(EEffects List);
	/** Retail's one spell per category: the strongest; on equal power the one applied later. */
	TArray<FACEActiveEnchantment> Winners(const TArray<FACEActiveEnchantment>& All);
	/** The time left as the client counts it (Duration + StartTime - seconds since it arrived): in whole minutes since automation build B tabs (MinutesText); empty when permanent. */
	FString TimeLeft(const FACEActiveEnchantment& E, double Now);
	/**
	 * Automation build B tabs (gvbz, 2026-12-07): the lists show no seconds. The time left in whole minutes (INDEX_NONE: permanent or run
	 * out), and its text: "59 min", "<1 min" in the last minute, "1h 12m" from an hour. TimeLeft is MinutesText(MinutesLeft).
	 */
	int32 MinutesLeft(const FACEActiveEnchantment& E, double Now);
	FString MinutesText(int32 Minutes);
	struct FEffectRow
	{
		int32 SpellId = 0;
		FString Name;
		FString Time;
	};
	/** The list: listed, one per category, of that kind, sorted by name (case-sensitive, as retail); times only with bTimes. */
	TArray<FEffectRow> EffectRows(const TArray<FACEActiveEnchantment>& All, EEffects List, TFunctionRef<FString(int32)> NameOf, double Now, bool bTimes);
	/** The client's enchantments, or the test's. */
	TArray<FACEActiveEnchantment> Enchantments();
	void SetEnchantmentsForTests(TOptional<TArray<FACEActiveEnchantment>> Enchantments);
	/** The spell's name and description from the DAT (the test's when set). */
	FString SpellName(int32 SpellId);
	FString SpellDescription(int32 SpellId);
	void SetSpellTextForTests(TFunction<bool(int32 SpellId, FString& OutName, FString& OutDescription)> Text);
	/** Display Spell Durations (character option 0x15): times shown. */
	bool ShowTimes();
	void SetShowTimesForTests(TOptional<bool> bShow);
	/** The list the window shows (None: closed). */
	EEffects ShownEffects();
	/** Opens the window on a list, or switches it; the same list again closes it (indicators and keys). */
	void ToggleEffects(EEffects List, const TCHAR* Source);
	void CloseEffects(const TCHAR* Source);
	/** The selected spell (0: none); a row's click selects it. */
	int32 SelectedSpell();
	void SelectSpell(int32 SpellId, const TCHAR* Source);

	// --- Link status -----------------------------------------------------------------------------------------------------------
	struct FLinkValues
	{
		/** "0.00%" */
		FString Loss;
		/** "93 ms", or "????" with no ping. */
		FString Ping;
	};
	FLinkValues LinkValues(const FACELinkStatus& Status);
	FACELinkStatus LinkStatus();
	void SetLinkStatusForTests(TOptional<FACELinkStatus> Status);
	bool IsLinkOpen();
	void ToggleLink(const TCHAR* Source);
	/** Ping requests sent while the window was open (retail asks every 5 s while its page is open). */
	int32 PingsSentForTests();

	// --- Notices ---------------------------------------------------------------------------------------------------------------
	inline constexpr double NoticeHoldSeconds = 4.0;
	inline constexpr double NoticeFadeSeconds = 1.0;
	inline constexpr int32 MaxNotices = 4;
	/** The notice text color: the client's (one yellow for every notice). */
	FLinearColor NoticeColor();
	struct FNoticeShown
	{
		FString Text;
		float Opacity = 1.f;
	};
	/** The client's notices: newest on top, up to four; an identical repeat of the top line only refreshes its time. */
	class FNotices
	{
	public:
		void Add(const FString& Message, double Now);
		/** The lines shown at a time, top first, with their opacity (1 for 4 s, then fading to 0 over 1 s). */
		TArray<FNoticeShown> Shown(double Now) const;
		void Reset() { Lines.Reset(); }
		int32 Num() const { return Lines.Num(); }

	private:
		struct FLine
		{
			FString Text;
			double Time = 0.0;
		};
		TArray<FLine> Lines;
	};
	FNotices& Notices();
	/** Hook (ShowTransientInfo, one marked line): true when the new interface is on and the own notices took the message. */
	bool TakeNotice(const FString& Message);
	/** The top line shown now (empty: none). */
	FString TopNotice();
	/** The notices' first line's top (css px from the screen's top): 18, or 6 under the vitals when they are at the top center. */
	float NoticeTopCss(const FIntRect& VitalsPx, int32 ScreenWidthPx, int32 Step);

	// --- World tooltip --------------------------------------------------------------------------------------------------------
	/** Display 3D Tooltips (character option 0x08); tests: the test's. */
	bool IsHoverNameOn();
	void SetHoverNameOnForTests(TOptional<bool> bOn);
	/**
	 * Hook (PollObjectHover, one marked line, through PersonalCamera::HoverName): with the new interface on, the hover name goes to
	 * the own tooltip (or nowhere with Display 3D Tooltips off, or while the world is hidden by Thwargle's ToggleWorldView) and
	 * retail's tooltip stays hidden: true then.
	 */
	bool TakeHoverName(const FString& Name, FVector2D CursorAbsolute, bool bWorldHidden = false);
	/** The hover name shown now (empty: none) and where the pointer was. */
	FString HoverName();
	FVector2D HoverCursor();
	/** The tooltip's top left for a pointer: the one tooltip place (PersonalUITipPlace), kept on screen (Bounds) without going back under the pointer. */
	FVector2D TipPlace(FVector2D Pointer, FVector2D Size, const FSlateRect& Bounds, int32 Step);

	// --- The retail pieces ----------------------------------------------------------------------------------------------------
	/** The retail windows the pieces replace: both vitals windows and the indicators. */
	TConstArrayView<const TCHAR*> ReplacedRetailWindows();
	void RegisterReplaced();
	void UnregisterReplaced();
	bool IsRegistered();

	// --- The hub ----------------------------------------------------------------------------------------------------------------
	/** <server>/<character>, lower case (the Backpack's key); empty outside the world. */
	FString CharacterKey();
	/**
	 * Own chat windows, build 2: the current character's chat state, kept with its places in UIHud.json ("ChatWindows": the numbers of
	 * the open chat windows 1 to 4, "ChatMinimized"). OpenMask: bit n - 1 for chat window n.
	 */
	struct FChatState
	{
		int32 OpenMask = 0;
		bool bMinimized = false;
	};
	/** The current character's (nothing open, not minimized, for a character with none or with no character). */
	FChatState ChatState();
	/** Kept for the current character and written to the file; nothing without a character. */
	void SetChatState(const FChatState& State);
	/** Goes up when the current character changes or the file is read again: the chat windows read their state again then. */
	int32 ChatStateSerial();
	/**
	 * Map build 2: the current character's map state, kept in UIHud.json ("Map": the own destination with "east", "north", "name" and
	 * "dungeon", and "compass", the Compass's show state, on for a character with none).
	 */
	struct FMapState
	{
		bool bHasDestination = false;
		double East = 0.0;
		double North = 0.0;
		FString Name;
		uint32 DungeonLandblock = 0;
		bool bCompassShown = true;
		/** Map build 3: the Compass's ring across in css px ("compassSize") and its zoom in meters across ("compassZoom"); 0: the default. */
		double CompassRingCss = 0.0;
		double CompassZoomMeters = 0.0;

		bool operator==(const FMapState& Other) const
		{
			return bHasDestination == Other.bHasDestination && East == Other.East && North == Other.North && Name == Other.Name
				&& DungeonLandblock == Other.DungeonLandblock && bCompassShown == Other.bCompassShown && CompassRingCss == Other.CompassRingCss
				&& CompassZoomMeters == Other.CompassZoomMeters;
		}
	};
	/** The current character's (no destination, the Compass shown, for a character with none or with no character). */
	FMapState MapState();
	/** Kept for the current character and written to the file; nothing without a character. */
	void SetMapState(const FMapState& State);
	/**
	 * Automation build 4 (2026-12-07): a named section of the current character's state in UIHud.json, kept whole as a JSON object
	 * ("FindTarget": the watch list and the options of Find Target; "RemoteArrow": whether Remote Arrow is on). The names are the
	 * ones in CharacterSections. Null for a character with none or with no character.
	 */
	TConstArrayView<const TCHAR*> CharacterSections();
	TSharedPtr<FJsonObject> CharacterSection(const FString& Name);
	/** Kept for the current character and written to the file (only when it changed); nothing without a character. */
	void SetCharacterSection(const FString& Name, const TSharedPtr<FJsonObject>& Section);
	/** Saved/Personal/UIHud.json, or the test's. */
	FString SavePath();
	void SetSavePathForTests(const FString& Path);
	/** Tests: how often the places file was written (only when its text changed, 2026-11-29). */
	int32 NumFileWritesForTests();
	/** Tests: the character the places are for (as a login would set it). */
	void SetCharacterForTests(const FString& Key);
	/** Tests: the places file read again at the next character (as at a start). */
	void ReloadForTests();
	/** The piece's place on the desk (pixels). */
	FIntRect RectPx(const FString& Id);
	/** Puts the pieces on the new interface's layers (null: takes them off). */
	void SetLayer(const TSharedPtr<SConstraintCanvas>& Windows, const TSharedPtr<SConstraintCanvas>& Modal);
	/** Tests: opens the always shown pieces on the desk as the layer would (the desk drawn by the test). */
	void OpenPiecesForTests();
	/** Once a frame. */
	void Tick(float DeltaTime);
	/** The takeovers of retail's effects and link status pages. */
	void RegisterTakeovers();
	void UnregisterTakeovers();
	FString Describe();
	/** The log line prefix. */
	void Log(const FString& Text);
	UACEUIGameplayBinder* Binder();
	UACEClientSubsystem* Client();
	/** Tests: a binder of the test's (a real one, built from the DAT layout) in place of the player controller's. */
	void SetBinderForTests(UACEUIGameplayBinder* Binder);
	/** Tests: the Log Off question goes to this (it answers through OnAnswer) in place of the modal layer's window. */
	void SetAskForTests(TFunction<void(const FPersonalUIConfirmForm& Form, TFunction<void(const FString& Button)> OnAnswer)> Ask);
}
