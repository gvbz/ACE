#pragma once

#include "CoreMinimal.h"
#include "ACEInputBindings.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Personal/UI/PersonalUIRange.h"

class APlayerController;
class SConstraintCanvas;
class SWidget;
class UACEClientSubsystem;
class UACEUIGameplayBinder;
struct FPersonalUIConfirmForm;
struct FPersonalUIWindowSpec;

/**
 * New interface, the Shortcut Bars (decided by gvbz, 2026-11-28 and 2026-11-29; the texture README's section "Shortcut Bars",
 * shortcutbars_rects.json; the analysis report 2026-11-29_UI_ShortcutBars_Analysis). They take the place of Thwargle's Action Deck plugin
 * while the new interface is on (the plugin is off then, PersonalUIActionDeckHold.h), and never read its registry entry or its files.
 * - The main bar: a window like a pack window (the name and Pin, no Close), always there with the new interface on; 12 slots in 1 to 4
 *   rows (Shortcut Bar Rows), 8 pages turned by the page column's arrows and two commands. A slot holds an item, a spell, an attack, target
 *   self or a macro (PersonalUIShortcutModel.h), kept per server and character in the bars' own file.
 * - Using a slot (a click or its key) does what the Action Deck does for that kind, through the same public calls and readiness rules,
 *   with the same lines when it cannot. One macro runs at a time; its slot shows it (fixes after build 3: no line under the slots).
 * - Keys: every place is a command of the new interface's key set (Keybinds, group Shortcut Bars), acting on the page shown; with the two
 *   page commands and retail's Shortcut 1 to 18 (the auxiliary bar's). No Override: they are ordinary bindings.
 * - The auxiliary bar: a second window, two rows of nine: the server's 18 retail shortcuts (items only).
 * - The slot menus (Set Key..., Add Macro... or Edit Macro..., Clear Slot) and the macro window (PersonalUIShortcutMacro.cpp).
 * The widgets are in PersonalUIShortcutBarsWidgets.cpp.
 * 2026-11-29 (gvbz, after the in-game check): the player reads `Shortcut Menu` and `Auxiliary Menu` (the window ids, option keys and file
 * names stay); both menus on the pack windows' slot grid (PersonalUISlotGrid.h); `-` and `+` in the Shortcut Menu's head scale it alone
 * (MenuScale); the Auxiliary Menu shows the server's shortcuts 1 to 16, two rows of eight, with no head and no pinned state.
 */
namespace PersonalUIShortcutBars
{
	extern const TCHAR* const MainId;
	extern const TCHAR* const AuxId;
	/** The names the player reads (2026-11-29). */
	inline constexpr const TCHAR* MainName = TEXT("Shortcut Menu");
	inline constexpr const TCHAR* AuxName = TEXT("Auxiliary Menu");
	/** The Keybinds group and the commands' page. */
	inline constexpr const TCHAR* KeyPage = TEXT("Shortcut Menu");

	// --- The Shortcut Menu's own scale (2026-11-29: the - and + buttons in its head) ---------------------------------------------
	inline constexpr int32 MinScale = 80;
	inline constexpr int32 MaxScale = 200;
	inline constexpr int32 ScaleStep = 10;
	inline constexpr int32 DefaultScale = 100;
	/** The character's factor in percent, kept per character with the window's place (UIHud.json, "scale"). */
	int32 MenuScale();
	/**
	 * Sets the factor (80 to 200, whole steps of 10). The window keeps its bottom-left corner and stays on screen. True when it changed.
	 * The Shortcut Menu only: every other window follows Interface Scale alone.
	 */
	bool SetMenuScale(int32 Percent, const TCHAR* Source);
	/** One step smaller or larger (the buttons); false at the limit. */
	bool StepMenuScale(int32 Direction, const TCHAR* Source);
	/** The Shortcut Menu's pixels per 100 css px at an Interface Scale step: the step times the factor, rounded. */
	int32 MenuPercentAt(int32 Step);
	/** At the active step. */
	int32 MenuPercent();

	// --- Shown or closed (after-merge build 3) ---------------------------------------------------------------------------------------
	/**
	 * The Shortcut Menu is shown (the per-frame open respects it). Closed by its Close button, the target window's gem, the key command
	 * Toggle Shortcut Menu or the console; kept per character with its place, pin and scale (UIHud.json, "shown": false). A file from
	 * before: shown. While closed its slot and page keys do nothing; the Spellbook's adds still fill the page.
	 */
	bool IsMenuShown();
	/** Shows or closes it (closing stops a running macro). Opened again it has its place, pin, scale and page. */
	void SetMenuShown(bool bShown, const TCHAR* Source);
	/** personal.ShortcutBars.Toggle: Toggle Shortcut Menu (Keybinds, group Shortcut Menu, no default key). */
	FKey ToggleCommand();

	// --- Options (Settings, Game Play, the group Shortcut Bars; GameUserSettings.ini [Personal.UI]) ----------------------------------
	inline constexpr int32 MinOpacity = 20;
	inline constexpr int32 MaxOpacity = 100;
	inline constexpr int32 DefaultOpacity = 60;
	int32 Rows();
	void SetRows(int32 Rows);
	int32 Opacity();
	/** A slider's step: in effect at once, nothing written. */
	void SetOpacityLive(int32 Percent);
	/** The slider's release: the value written. True when it changed the saved one. */
	bool SaveOpacity();
	/** The ground's share of both bars, 0.2 to 1. */
	float GroundAlpha();
	bool ShowAuxBar();
	void SetShowAuxBar(bool bShow);
	bool ShowTargetTimers();
	void SetShowTargetTimers(bool bShow);
	bool ShowKeyLabels();
	void SetShowKeyLabels(bool bShow);
	/**
	 * After-merge build 3 (gvbz, 2026-12-02): Hide Blank Slots ([Personal.UI] HideBlankSlots, off by default, per computer; the Shortcut
	 * Menu only). On and pinned, a blank slot draws nothing (no ground, line, key label or hover look), has no tooltip or menu and a
	 * press on it goes to the world; blanks show again while something is dragged and while Quick-show is held. Not pinned: all show.
	 */
	bool HideBlankSlots();
	void SetHideBlankSlots(bool bOn);
	/**
	 * After-merge build 3: Disable Dragging ([Personal.UI] DisableDragging, off by default, per computer; the Shortcut Menu only). On, no
	 * drag starts from a Shortcut Menu slot (no slot to slot move, no drag out to clear); drops from the Backpack, the pack windows and
	 * the Spellbook still bind, and Clear Slot stays in the slot menu.
	 */
	bool DisableDragging();
	void SetDisableDragging(bool bOn);
	/**
	 * After-merge build 4a: Cooldown Timers ([Personal.UI] CooldownTimers, on by default, per computer; the Shortcut Menu only). While an
	 * item in a slot has a running cooldown, a grey cover lies over the slot's symbol with the whole seconds left. The use is not blocked.
	 */
	bool CooldownTimers();
	void SetCooldownTimers(bool bOn);
	/**
	 * Plan 50 (gvbz, 2026-12-12): Shortcut Range Indicator ([Personal.UI] ShortcutRangeIndicator, on by default, per computer; the Shortcut
	 * Menu only). On, while an enemy is selected in a combat mode, an attack slot of the page shown whose action cannot reach it has the
	 * pressed macro's red shade (PersonalUIRange.h). Off, no slot is shaded, no distance is worked out and no quiet appraisal is asked.
	 */
	bool RangeIndicator();
	void SetRangeIndicator(bool bOn);
	/** Config's Defaults: the option on. True when it changed. */
	bool SetRangeDefault();
	/** Plan 50: the slot at a place of the page shown is out of range now (the flag set by the 0.15 s pass). */
	bool IsRangeOutAt(int32 Place);
	/** Plan 50: the pass's range work (tests): how many passes judged slots, and how many slots were repainted for a changed flag. */
	int32 RangeWorkForTests();
	int32 RangeRepaintsForTests();
	/** Plan 50: personal.UI.Shortcuts range: the mode, the target, the three distances and each showing attack slot's limit and flag. */
	FString DescribeRange();

	/**
	 * After-merge build 4b: Autofill Spirit Below ([Personal.UI] AutofillSpiritBelow, 1 to 49, 10 by default, per computer): Autofill Spirit
	 * refills an essence with fewer uses left than this. A slider's step takes effect at once; its release writes it.
	 */
	inline constexpr int32 MinAutofillBelow = 1;
	inline constexpr int32 MaxAutofillBelow = 49;
	inline constexpr int32 DefaultAutofillBelow = 10;
	int32 AutofillBelow();
	void SetAutofillBelowLive(int32 Uses);
	/** True when it changed the saved value. */
	bool SaveAutofillBelow();

	// --- The character's book --------------------------------------------------------------------------------------------------
	const PersonalUIShortcuts::FBook& Book();
	/** The character the book is for: server name and player id (none outside the world). */
	FString CharacterLabel();
	/** Where the book is kept (empty outside the world). */
	FString FilePath();
	/** Tests: the folder the files go to (empty: the real one), and the character (as a login would set it; an empty server: none). */
	void SetFolderForTests(const FString& Folder);
	void SetCharacterForTests(const FString& Server, int32 PlayerGuid);
	/**
	 * Changes to the page shown, written to the file at once. Source for the log line. Page lock: Page (0 to 7) writes to that page whatever
	 * page shows (the macro window's Save, on the page it was opened for); INDEX_NONE, the page shown.
	 */
	bool Bind(int32 Place, const PersonalUIShortcuts::FSlot& Slot, const TCHAR* Source, int32 Page = INDEX_NONE);
	/**
	 * Automation build B: the macro window's Save Macro on a slot: a slot that holds the same kind keeps its Autocast and Buff While Idle
	 * (a Buff Sequence saved over a Buff Sequence); anything else is Bind (a slot put in a place brings no Autocast).
	 */
	bool BindInPlace(int32 Place, const PersonalUIShortcuts::FSlot& Slot, const TCHAR* Source, int32 Page = INDEX_NONE);
	bool Clear(int32 Place, const TCHAR* Source);
	/** Plan 57: every slot of the page shown (all four rows) is empty: Clear Page is not available. */
	bool IsPageEmpty();
	/**
	 * Plan 57, Clear Page: every slot of the page shown, all rows and every kind, cleared by Clear Slot's code (a running macro of the page
	 * is stopped first); the other pages are not touched. One save. How many slots were cleared.
	 */
	int32 ClearPage(const TCHAR* Source);
	/** Clear Page's question (standards 3.9): Clear All Shortcut Slots?, buttons Clear Page and Cancel. */
	FPersonalUIConfirmForm ClearPageQuestion();
	/** The head's Clear Page: asks, and clears the page shown on Clear Page. False: not asked (the page is empty, or no window). */
	bool AskClearPage(const TCHAR* Source);
	bool SwapPlaces(int32 From, int32 To, const TCHAR* Source);
	/**
	 * Page lock (gvbz, 2026-12-06): while the macro window is open the page cannot change by any way (the page keys, the arrows, the
	 * console): false with a log line, the page kept.
	 */
	bool TurnPage(int32 Delta, const TCHAR* Source);
	bool SetPage(int32 Page, const TCHAR* Source);
	/** The page cannot be changed now (the macro window is open). */
	bool IsPageLocked();
	/** An owned item (or the main pack: the player's id, target self) on a place: false with the Action Deck's line when it is not one. */
	bool BindItem(int32 Place, int32 Guid, const TCHAR* Source);
	/**
	 * Fixes after build 4b: an item a shortcut can be made for: carried in the packs (bInPacks: the client's IsOwnedInventoryItem, which
	 * leaves worn items out) or worn by the player (an equipment slot of the Backpack page). The item stays where it is.
	 */
	bool IsBindable(const FACEWorldObject& Item, int32 Player, bool bInPacks);
	/** A known spell on a place (its name and icon from the DAT). */
	bool BindSpell(int32 Place, int32 SpellId, const TCHAR* Source);
	/**
	 * After-merge build 4a: a wand slot on a place (Wand Spell in the macro window): it casts the held magic caster's own spell. It has the
	 * held caster's spell at once when one is held.
	 */
	bool BindWand(int32 Place, const TCHAR* Source, int32 Page = INDEX_NONE);
	/** Automation build 3: a Buff Sequence slot on a place (Buff Sequence in the macro window; PersonalUIBuffSequence.h). */
	bool BindBuffs(int32 Place, const TCHAR* Source);
	// --- After-merge build 4a: the element changers (PersonalUIShortcutElements.h) ------------------------------------------------------
	/**
	 * The seven changers (fire, frost, acid, lightning, pierce, bludgeon, slash) on slots 1 to 7 of the highest row showing on the page
	 * shown (Page: that page), whatever slot the macro window was opened for; what was there is replaced. One save. True when a slot changed.
	 */
	bool BindChangers(const TCHAR* Source, int32 Page = INDEX_NONE);
	/** The question before BindChangers: "Replace slots 1 to 7 of the top row on this page?", Yes at the left and No at the right. */
	FPersonalUIConfirmForm ChangerQuestion();
	/** Asks it on the modal layer; OnAnswer(true) for Yes. False when it could not be shown (OnAnswer is not called). */
	bool AskChangers(TFunction<void(bool bYes)> OnAnswer);
	/** Tests: the question answered here in place of the modal layer (null: the real one). */
	void SetAskForTests(TFunction<bool(const FPersonalUIConfirmForm& Form, TFunction<void(const FString& Button)> OnAnswer)> Ask);
	/**
	 * A changer's use (a click, its key or the console): every war spell on the page shown, in all four rows, shown or hidden, becomes the
	 * spell of the same form and level in Element, known or not; a spell with none is left as it is. One save and one redraw. The number of
	 * slots switched.
	 */
	int32 UseChanger(int32 Element, const TCHAR* Source);
	/**
	 * The mark: the element every switchable war spell on the page shown has (its changer gets the orange square, slot_protected), or
	 * INDEX_NONE with mixed elements or no war spell on the page. Kept until the next redraw.
	 */
	int32 PageElement();
	/** A double click in the Spellbook: the first empty place of the page shown among the rows shown, the bottom row first; INDEX_NONE and
	 *  "The Shortcut Menu is full." when there is none. */
	int32 AddSpell(int32 SpellId, const TCHAR* Source);
	inline constexpr const TCHAR* FullLine = TEXT("The Shortcut Menu is full.");

	// --- Using a slot --------------------------------------------------------------------------------------------------------------
	struct FReady
	{
		bool bReady = false;
		/** The Action Deck's line when it is not ready (empty when ready). */
		FString Reason;
		/** The swap's fix: not ready only because the client is busy or an equipment swap is pending. */
		bool bBusy = false;
		/** The item used (the match), or the player for target self. */
		int32 Guid = 0;
		/** Items: how many matching items are carried. */
		int64 Count = 0;
		/** After-merge build 4a, a wand slot: the held caster's spell (Guid is the caster). */
		int32 Spell = 0;
		/** After-merge build 4a, an item: when its running cooldown ends (the hub's clock, ClockNow), 0: none. */
		double CooldownEnd = 0.0;
	};
	/** What the readiness rules read (the client's world, or a test's). */
	struct FWorld
	{
		bool bInWorld = false;
		int32 Player = 0;
		/** Owned items, not offered in trade. */
		TArray<FACEWorldObject> Inventory;
		TArray<int32> KnownSpells;
		/** The combat mode the server confirmed (ACECombatMode), 0 while a change is pending. */
		int32 ConfirmedMode = 0;
		bool bDead = false;
		/** Busy (IsUseBusy) or an equipment swap pending. */
		bool bBusy = false;
		/** The item can be used at all (ACEInventoryRules::DetermineOwnedUse); unset: yes. */
		TFunction<bool(const FACEWorldObject& Item)> Usable;
		/**
		 * After-merge build 4a: the magic caster the player holds (a caster in the held slot, as retail's endowment icon finds it), 0: none;
		 * and its own spell (SpellDID, known without an examine), 0: none.
		 */
		int32 HeldCaster = 0;
		int32 HeldCasterSpell = 0;
		/**
		 * After-merge build 4a: the running cooldowns, by the items' shared cooldown id: when each ends (the hub's clock). The server sends
		 * each as an enchantment (spell id 0x8000 + the cooldown id); the client keeps them (GetActiveEnchantments with cooldowns).
		 */
		TMap<int32, double> Cooldowns;
		/** After-merge build 4b: an equipment swap is pending (IsEquipmentSwapPending; also in bBusy). */
		bool bSwapPending = false;
		/** After-merge build 4b: the player's own pet is out (a live creature whose PetOwnerId is the player). */
		bool bPetOut = false;
		/**
		 * The swap's fix (2026-12-04): the client's own combat mode (set at once by a request) and the CombatMode property the server
		 * sent last (0: none since login). With no confirmed mode they tell peace mode since login from a change that is pending.
		 */
		int32 Mode = 0;
		int32 ServerMode = 0;
		/**
		 * Automation build 3 (the essence's narrower Autocast): the selected object (0: none), whether it is a creature that can be
		 * attacked (PersonalCreatureWatch::IsMonster), and when the character last sent a melee or missile attack or a harmful spell at
		 * it (the creature watch's mark; 0: never, or the creature died).
		 */
		int32 Selected = 0;
		bool bSelectedEnemy = false;
		double SelectedAttackAt = 0.0;
		/** Plan 50: the range facts (filled only with Shortcut Range Indicator on, in a combat mode, with an enemy selected). */
		PersonalUIRange::FFacts Range;
	};
	/** Automation build B: an item is carried (in the world the rules read: owned, worn or in the packs, not offered in a trade). */
	bool IsCarried(int32 Guid);
	/** Automation build C: the world the rules read now (the test's, or the client's as last read). */
	const FWorld& CurrentWorld();
	/** The Action Deck's match: the class id (or the icon without one), the item type and the name. */
	bool MatchesItem(const PersonalUIShortcuts::FSlot& Slot, const FACEWorldObject& Item);
	/** The Action Deck's rules (Refresh): the reasons in its words. */
	FReady ReadyIn(const PersonalUIShortcuts::FSlot& Slot, const FWorld& World);
	FWorld WorldFrom(UACEClientSubsystem* Client);
	/** Now, from the client (cached a few times a second as the Action Deck does). */
	FReady Ready(const PersonalUIShortcuts::FSlot& Slot);
	/** Tests: the world the rules read (unset: the client's). Set, the wand slots follow its held caster at once. */
	void SetWorldForTests(TOptional<FWorld> World);
	/**
	 * After-merge build 4a: the wand slots of every page follow the held caster: when a caster with a spell is held, each wand slot gets
	 * that spell (its id, name and icon; one save when any changed). With none held they keep the last one. Run in the 0.15 s pass that
	 * reads the world (and when a test sets its world). True when a slot changed.
	 */
	bool SyncWandSlots(const FWorld& World);
	/** Package check (2026-12-12): the largest stack of each item slot that does not know it yet, from a carried item it matches; saved. */
	bool SyncItemStacks(const FWorld& World);
	/** Plan 51: each Summon slot's default essence follows the next-in-the-list rule (PersonalUISummon::NextDefault); saved. True when one changed. */
	bool SyncSummonDefaults(const FWorld& World);
	/** After-merge build 4a: the hub's clock (the macro runner's and the cooldowns'; tests set it with SetMacroClockForTests). */
	double ClockNow();
	/** The whole seconds left of a cooldown that ends at EndAt (rounded up), 0 when it has ended. */
	int32 CooldownSecondsLeft(double EndAt, double Now);
	/**
	 * When the cooldown of the slot at a place of the page shown ends (ClockNow), 0 for none: an item's running cooldown (from the 0.15 s
	 * pass), or the console's testcooldown on its place. Always 0 with Cooldown Timers off.
	 */
	double CooldownEndAt(int32 Place);
	/** personal.UI.Shortcuts testcooldown: a cover on a place of the page shown counting down from Seconds (0: none). */
	void SetTestCooldown(int32 Place, double Seconds);
	/** The words a wand slot shows when it cannot be used. */
	inline constexpr const TCHAR* NoCasterLine = TEXT("No magic caster is held.");
	inline constexpr const TCHAR* NoCasterSpellLine = TEXT("The held caster has no spell.");

	/** The calls a slot's use makes (the client's and the binder's public calls; tests record them). */
	struct FUseEnv
	{
		TFunction<bool(int32 SpellId)> CastSpell;
		/**
		 * Automation build 3 changes: a spell cast with the character as its target, whatever is selected (FACESession::SendCastSpell with
		 * the player's id): a bane or Impenetrability in a Buff Sequence, which the server then puts on the worn armor.
		 */
		TFunction<bool(int32 SpellId)> CastOnSelf;
		/** After-merge build 4a: a wand slot: the caster's spell cast through the caster (UACEClientSubsystem::SendCastSpell with the caster). */
		TFunction<bool(int32 SpellId, int32 Caster)> CastWith;
		TFunction<void(int32 Guid)> UseItem;
		TFunction<bool(int32 Kit)> UseKit;
		/** Automation build C: a kit used on the character, whatever is selected (UACEClientSubsystem::SendUseWithTarget with the player). */
		TFunction<bool(int32 Guid)> UseOnSelf;
		TFunction<void()> TargetSelf;
		TFunction<void(int32 Height)> Attack;
		TFunction<bool(const FString& Command)> Dispatch;
		/** A line where the player sees it (the client's notices). */
		TFunction<void(const FString& Line)> Notice;
		/** After-merge build 4b: an item wielded at a place (UACEClientSubsystem::SendGetAndWieldItem): the ammunition after its weapon. */
		TFunction<void(int32 Guid, int64 Location)> Wield;
		/** After-merge build 4b: one item used on another (UACEClientSubsystem::SendUseWithTarget): a spirit on an essence. */
		TFunction<void(int32 Source, int32 Target)> UseWithTarget;
		/**
		 * Fix round B: while a use is pending (the cursor is applying or using an item), an item slot's item is that use's target
		 * (FPersonalNewInterface::TakeUseTarget, as the Auxiliary Menu and retail's shortcut row). False: none is pending.
		 */
		TFunction<bool(int32 Guid)> UseTarget;
		/** Fix round B: a combat mode asked of the server (UACEClientSubsystem::SendChangeCombatMode): the swap between missile weapons. */
		TFunction<void(int32 Mode)> SetCombatMode;
		/**
		 * Automation build B: a worn item put back in the main pack (UACEClientSubsystem::SendPutItemInContainer to the player): a caster a
		 * Buff Sequence wielded, when nothing was held before.
		 */
		TFunction<void(int32 Guid)> PutInPack;
		/**
		 * Automation build 3 second changes: a slot menu's Examine: the examine window of an item (selected and appraised, as the item
		 * menu's Examine) or of a spell (PersonalUIExamine::OpenSpell).
		 */
		TFunction<void(int32 Guid)> ExamineItem;
		TFunction<bool(int32 SpellId)> ExamineSpell;
	};
	void SetUseEnvForTests(const FUseEnv* Env);
	/**
	 * After-merge build 4b: the pass as the tick runs it (every 0.15 s, while the menu is shown, on a new read of the world), once now on the
	 * test's world as a new read. Closed: nothing.
	 */
	void RunPassForTests();
	/** After-merge build 4b: the calls in use now (the test's or the client's), for PersonalUIShortcutAuto. */
	const FUseEnv& UseCalls();
	/** After-merge build 4b: a line in the notices at the top of the screen (the test's recorder in tests). */
	void Notice(const FString& Line);
	/** A slot of the page shown used (a click or its key): what the Action Deck's Activate does for its kind. False when it did nothing. */
	bool Use(int32 Place, const TCHAR* Source);
	/** The swap's fix: the same for a slot of any page (a weapon slot's press kept during the peace-first sequence, run after it). */
	bool UseAt(int32 Page, int32 Place, const TCHAR* Source);
	/** The line the last use left (the reason it could not, or empty). */
	FString LastNotice();

	// --- After-merge build 4b: a summoning essence's slot (PersonalUIShortcutAuto.h) -------------------------------------------------
	/**
	 * The marks a slot draws over its icon, under the key label (pieces mark_autocast, mark_autocast_paused, mark_spirit):
	 * Autocast on: the turning arrow at the icon's top left, the paused one in peace mode; Autofill Spirit on: the spirit at the bottom left.
	 * They can show together. Fixes after build 4b: no blocked symbol at 0 uses (mark_blocked is no longer drawn); the red 0 says it.
	 */
	struct FEssenceMarks
	{
		bool bCast = false;
		bool bPaused = false;
		bool bFill = false;
		/** Automation build 3 changes: a Buff Sequence slot's Buff While Idle: the standing figure at the bottom left (mark_buff_idle), always green. */
		bool bIdle = false;
		bool Any() const { return bCast || bPaused || bFill || bIdle; }
	};
	/** The marks of a place of the page shown (from the slot's rows and the facts of the last read of the world; nothing worked out per frame). */
	FEssenceMarks EssenceMarksAt(int32 Place);
	/**
	 * personal.UI.Shortcuts testessence <marks> (pictures only): slot 1 of row 1 of the page shown is drawn with these marks, whatever it
	 * holds (unset: none). No saved slot changes and nothing is used.
	 */
	void SetTestEssenceMarks(TOptional<FEssenceMarks> Marks);
	/** A slot of the page shown holds a summoning essence (its carried item has cooldown group 213; the cached world). */
	bool IsEssenceAt(int32 Place);

	// --- Fixes after build 4b: uses left on a slot ----------------------------------------------------------------------------------
	/**
	 * The uses left a place of the page shown draws at the bottom right in place of the count (PersonalUIShortcutAuto::UsesShown, read in
	 * the 0.15 s pass), or the test uses on that place; -1: the count as before.
	 */
	int32 UsesShownAt(int32 Place);
	/** The number's ink: white from 5 uses, the burden bar's yellow (#D9A520) at 4, 3 and 2, its red (#BC1C03) at 1 and 0. */
	FLinearColor UsesInk(int32 Uses);
	/** personal.UI.Shortcuts testuses (pictures only): places of the page shown drawn with these uses left, whatever they hold (empty: none). */
	void SetTestUses(const TMap<int32, int32>& Uses);
	/** An item slot of the page shown whose item is a summoning essence (the same reads): its symbol is drawn without the item's overlay. */
	bool IsEssenceShownAt(int32 Place);
	/**
	 * Switches a row of an item slot (Autocast, or Autofill Spirit), saved at once. Only one slot has Autocast: turned on, it goes off on any
	 * other slot of any page. True when something changed.
	 */
	bool SetEssenceRow(int32 Page, int32 Place, bool bAutocastRow, bool bOn, const TCHAR* Source);
	/** Automation build 3: a Buff Sequence slot's Autocast row, saved at once; step A: refused while another Buff Sequence slot has it on. True when it changed. */
	bool SetBuffsAutocast(int32 Page, int32 Place, bool bOn, const TCHAR* Source);
	/**
	 * Automation build 3 changes: a Buff Sequence slot's Buff While Idle row, saved at once. It can only be turned on while Autocast is on;
	 * turning Autocast off turns it off. True when it changed.
	 */
	bool SetBuffsIdle(int32 Page, int32 Place, bool bOn, const TCHAR* Source);
	/**
	 * Automation build 3 changes: the character's played clock (FBook::Played): the seconds in the world as this client counted them.
	 * AdvancePlayed: the tick's, while the character is in the world (tests call it); every 60 s of it the file is written again while a
	 * Buff Sequence slot tracks an item spell that has not ended, so a client that ends without notice loses at most that much.
	 */
	double PlayedSeconds();
	void AdvancePlayed(double Seconds);
	/**
	 * A Buff Sequence's own cast of an item spell succeeded: it ends Duration played seconds from now (whole seconds); saved at once.
	 * Second changes: kept for the character (FBook::ItemEnds), whichever slot cast it.
	 */
	void NoteItemCast(int32 Spell, double Duration);
	/**
	 * Automation build 3 step A (gvbz, 2026-12-06): the slot's Autocast cannot be switched on: another slot of its kind (a Buff Sequence
	 * slot, an essence's slot), on any page, has it on. False for the slot that has it.
	 */
	bool IsAutocastTaken(int32 Page, int32 Place);
	/**
	 * A row of a slot's menu can be picked: Buff While Idle only while the slot's Autocast is on; Autocast not while another slot of its kind
	 * has it (step A); every other row, yes (Clear Slot has its own rule).
	 */
	bool MenuRowEnabled(int32 Place, const FString& Item);
	/** A row of a slot menu that is switched on and off (Autocast, Autofill Spirit, for an essence's slot; Autocast for a Buff Sequence slot): true, with its state in bOn. */
	bool MenuRowSwitch(int32 Place, const FString& Item, bool& bOn);

	// --- Macros ------------------------------------------------------------------------------------------------------------------
	struct FMacroStep
	{
		FString Command;
		int32 WaitMs = 0;
	};
	/** The Action Deck's ParseMacro (the same limits and lines). */
	bool ParseMacro(const FString& Text, TArray<FMacroStep>& Steps, FString& Error);
	/** The Action Deck's BindMacro checks: a name of 1 to 80, an icon 0x06..., the commands, the delay. Empty when it can be saved. */
	FString CheckMacro(const FString& Name, int32 Icon, const FString& Commands, int32 DelayMs);
	bool IsMacroRunning();
	/** "<name> · waiting 3s" or "<name> · running" while a macro runs. */
	FString MacroStatus();
	void StopMacro(const TCHAR* Source);
	/** Once a frame (the runner: one command per tick, the waits, held during portal space). */
	void TickMacro(double Now);
	/** Tests: the runner's clock (unset: the real one). */
	void SetMacroClockForTests(TOptional<double> Now);
	/**
	 * Fixes after build 3 (gvbz, 2026-12-02, ShortcutMenu_MacroRunning.png A): the running macro shows on its own slot. The place of the
	 * page shown that holds it, or INDEX_NONE (none runs, its page is not the one shown, or its slot no longer holds it). The runner keeps the
	 * page and place it started from; a swap on that page takes it along.
	 */
	int32 RunningMacroPlace();
	/** The shade's color, #3CC850, and its strength: 10% to 30% and back, one pulse every 2 seconds. */
	inline constexpr float MacroShadeMin = .10f;
	inline constexpr float MacroShadeMax = .30f;
	inline constexpr double MacroPulseSeconds = 2.0;
	/** The strength at a time (seconds), or at the held point. */
	float MacroShadeAlpha(double Now);
	/** personal.UI.Shortcuts pulse <0-100>: the shade held at that point of its pulse (0 the weak end, 100 the strong end); unset: it runs. */
	void SetMacroPulseHold(TOptional<int32> Percent);
	TOptional<int32> MacroPulseHold();
	/**
	 * Fixes after build 3: the running macro's slot stops it. Its key (Use with any source but "click") stops the macro and does not start
	 * it again; after the key the slot shows the red shade for StopFlashSeconds. The place of the page shown that shows that red now, or
	 * INDEX_NONE. After-merge build 4a: a press on the slot stops it at the press (the slot widget); a running macro whose slot is cleared,
	 * bound over (another slot dropped onto it, a bind) or replaced by the changers is stopped.
	 */
	inline constexpr double StopFlashSeconds = .2;
	int32 StopFlashPlace();
	/**
	 * Automation build 3: the slot that runs, with one look and the same stops for both kinds: the running macro's slot or the running
	 * Buff Sequence's slot (PersonalUIBuffSequence.h). The place on the page shown, or INDEX_NONE (none runs, another page, or the slot
	 * no longer holds it).
	 */
	int32 RunningSlotPlace();
	/** A macro or a Buff Sequence runs. */
	bool IsSlotRunning();
	/** The player stops what runs on a slot (a press on it, its key, Escape): the macro, or the Buff Sequence. */
	void StopRunningSlot(const TCHAR* Source);
	/** personal.UI.Shortcuts testmacro 1 (the check screening): the running macro's commands not yet sent are dropped; its waits stay. */
	void KeepMacroWaitsOnly();

	// --- Keys ----------------------------------------------------------------------------------------------------------------------
	/** personal.ShortcutBars.Slot<n> (n 1 to 48), personal.ShortcutBars.NextPage, personal.ShortcutBars.PreviousPage. */
	FKey SlotCommand(int32 Place);
	FKey PageCommand(bool bNext);
	/** The place of a slot command, or INDEX_NONE. */
	int32 PlaceOfCommand(FKey Command);
	/** The Auxiliary Menu's commands: retail's Shortcut 1 to 16. */
	FKey AuxCommand(int32 Slot);
	/** The aux slot of a command (retail's Shortcut n), or INDEX_NONE. */
	int32 AuxCommandIndex(FKey Command);
	/** Appended to ACEInputBindings::Actions() (through PersonalNewInterfaceKeys): 48 slots and the two page commands, page "Shortcut Bars", no
	 *  default keys there (the defaults are in the new set's table, PersonalUIKeybindsDefaults.cpp). */
	TArray<ACEInputBindings::FAction> Actions();
	/** The key set's first key on a command (and its held keys), as the label shows it. */
	FString KeyLabelFor(FKey Command);
	/** Once a frame from the binder's key poll (the new interface's keys): the slot and page commands. */
	void Poll(APlayerController* PC);
	/** Tests: a press of a command as the poll would see it. */
	void PressCommandForTests(FKey Command);

	// --- The auxiliary bar: the server's 18 shortcuts ---------------------------------------------------------------------------
	/** The item in a shortcut slot (0: none). */
	int32 AuxItem(int32 Slot);
	/** A drag of an owned item onto a slot (retail's AssignInventoryShortcut: a displaced one moves on); FromSlot: from another slot. */
	bool AuxAdd(int32 Slot, int32 Guid, int32 FromSlot, const TCHAR* Source);
	bool AuxRemove(int32 Slot, const TCHAR* Source);
	/** A click: retail's shortcut use (UseShortcutSlot). */
	bool AuxUse(int32 Slot, const TCHAR* Source);
	/** Tests: the shortcuts read from and written to here (null: the client's). */
	struct FAuxEnv
	{
		TFunction<int32(int32 Slot)> Get;
		TFunction<void(int32 Slot, int32 Guid, int32 FromSlot)> Add;
		TFunction<void(int32 Slot)> Remove;
		TFunction<void(int32 Slot)> Use;
		/** The item's stack size (the count drawn). */
		TFunction<int32(int32 Guid)> Stack;
	};
	void SetAuxEnvForTests(const FAuxEnv* Env);
	/** The test's stack size for an item (-1: none set). */
	int32 AuxStackForTests(int32 Guid);

	// --- Drops from the Backpack, the pack windows and the Spellbook --------------------------------------------------------------
	/** One item let go at a point (desktop pixels): a place of the main bar binds it, a slot of the auxiliary bar adds the shortcut. True
	 *  when a bar was under the point (it took the drop, bound or not). */
	bool DropItem(FVector2D Absolute, int32 Guid);
	/** A spell let go at a point: a place of the main bar binds it (OutPlace), the auxiliary bar takes none. True when the main bar was there. */
	bool DropSpell(FVector2D Absolute, int32 SpellId, int32& OutPlace);
	/** The bars' window at a point (desktop pixels): MainId, AuxId or empty; the place or slot under it (INDEX_NONE: none). */
	FString BarAt(FVector2D Absolute, int32& OutPlace);

	// --- The windows ---------------------------------------------------------------------------------------------------------------
	/** The window's size (css px, the frame included) for rows (main) and pinned or not is the window's: these give the layout. */
	FVector2D MainSizeCss(int32 Rows);
	FVector2D AuxSizeCss();
	FPersonalUIWindowSpec MainSpec(int32 Rows);
	FPersonalUIWindowSpec AuxSpec();
	/** The modal layer the dragged slot is drawn on (the new interface's subsystem sets it; null: none). */
	void SetLayer(const TSharedPtr<SConstraintCanvas>& Modal);
	/** Once a frame: the character's book, the windows (both always shown with the new interface on, the aux bar by its option), the macro. */
	void Tick(float DeltaTime);
	/** Tests: opens the windows on the desk as the tick would. */
	void SyncWindowsForTests();
	/** Every bar redraws (a key changed, an option). */
	void Redraw();
	FString Describe();
	void Log(const FString& Text);

	// --- Menus and the macro window -------------------------------------------------------------------------------------------------
	/**
	 * A right click on a main bar's place: Set Key..., Add Macro... (Edit Macro... for a macro, an attack or target self), Clear Slot; an
	 * essence's slot then Autocast and Autofill Spirit (after-merge build 4b). Automation build B: a function's slot (an attack, Target
	 * Self, a wand spell, a Buff Sequence; not an element changer) has Edit Macro... as its first row, after Examine where it has that
	 * (a wand spell slot with a spell; build B changes).
	 */
	TArray<FString> MenuItems(bool bAux, int32 Place);
	/**
	 * Automation build 3 second changes (gvbz, 2026-12-05): Examine, the first row of the menu of a slot that holds a spell (the wand
	 * spell slot with a spell included) or an item that is carried (an essence included; an item slot of the Auxiliary Menu too). Not on
	 * attack, target self, macro, element changer and Buff Sequence slots, not on a blank slot, not for an item that is not carried.
	 */
	inline constexpr const TCHAR* ExamineRow = TEXT("Examine");
	/** What a slot's Examine opens: the spell (0: none) and the carried item (0: none). */
	int32 ExamineSpellOf(bool bAux, int32 Place);
	int32 ExamineItemOf(bool bAux, int32 Place);
	void PickMenu(bool bAux, int32 Place, const FString& Item, const TCHAR* Source);
	/** Set Key...: Settings on Keybinds, the group Shortcut Bars, the command's row selected and its first cell waiting for a key. */
	void SetKey(FKey Command, const TCHAR* Source);
	/**
	 * The macro window for a place of the page shown (PersonalUIShortcutMacro.cpp). Automation build B tabs (gvbz, 2026-12-07): an ordinary
	 * own window on the desk (MacroWindowId), moved by its tab row and not sized, its place kept in UIWindows.json, stacked with the other
	 * windows and closed by Escape in their order; it blocks nothing. Opened again while it is open, the one window shows the new place.
	 */
	inline constexpr const TCHAR* MacroWindowId = TEXT("MacroWindow");
	bool OpenMacroWindow(int32 Place, const TCHAR* Source);
	void CloseMacroWindow(const TCHAR* Source);
	bool IsMacroWindowOpen();
	/** The place the macro window is for, or INDEX_NONE. */
	int32 MacroWindowPlace();
	/** Page lock: the page the macro window was opened on (its Save writes there), or INDEX_NONE. */
	int32 MacroWindowPage();
	TSharedPtr<SWidget> MacroWindow();
	/**
	 * Automation build B tabs: an own text field has the keyboard (the macro window's fields among them): the bars' keys wait, so a slot key
	 * types into the field and does not use the slot (as ACEInputBindings::IsTextEntryFocused keeps every game key from a field).
	 */
	bool TextFieldHasKeyboard();
	/** Tests: the widget that has the keyboard, in place of Slate's (null: Slate's). */
	void SetKeyboardFocusForTests(TFunction<TSharedPtr<SWidget>()> Focus);

	/** The live client and binder (or the tests'). */
	UACEClientSubsystem* Client();
	UACEUIGameplayBinder* Binder();
	void SetClientForTests(UACEClientSubsystem* Client, UACEUIGameplayBinder* Binder);
	/** Tests: everything back as at the start (no character, no book, no test environments). */
	void ResetForTests();
}
