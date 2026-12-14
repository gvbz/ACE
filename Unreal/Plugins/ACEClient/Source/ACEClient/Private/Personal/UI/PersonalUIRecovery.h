#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalUIRecoveryOptions.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutModel.h"

class FACESession;

/**
 * New interface, automation build C (gvbz, 2026-12-06 and 2026-12-07; Automation_Set_Plan "Build C"): the rule of the three recovery
 * functions, Health Recovery, Stamina Recovery and Mana Recovery, as Virindi Tank's vital recovery.
 * - When it starts: with Autocast on a recovery slot (one per function and character, PersonalUIShortcuts::AutocastHolder), whenever its
 *   vital, in percent of its largest value, is under Combat Threshold in a fight or under Non-Combat Threshold otherwise, in any mode. A
 *   fight is the buffs' rule (an attack or cast by or at the character in the last 10 s). A press on the slot (a click or its key): one
 *   action for its vital whatever the thresholds, unless the vital is full.
 * - Which method: the list in force (Normal; for Health Recovery Emergency while health is under Emergency Below) is tried in its order;
 *   the first method that is on and can act is used. One action, the server's answer (or a time limit), then it looks again.
 * - A kit: the first listed kit of the vital that is carried is used on the character, in any mode. Food or Potion: the first listed one
 *   of the vital that is carried and has no running cooldown. A spell: the highest level of its Self spell the character knows, with the
 *   caster held, or the first listed caster carried wielded for it (from peace mode: the wield, magic mode, the cast; from melee or missile
 *   mode through peace mode), what was held and the mode put back when the functions have nothing more to do; a change of what is held or
 *   of the mode by the player meanwhile leaves everything as it is. A fizzle is cast again, four times in all.
 * - A spell cannot act: not known; no caster held and none listed carried; components or mana missing (the server's refusal holds the
 *   method back for HoldSeconds); Stamina to Health and Stamina to Mana under 20% stamina; Mana to Health under 20% mana. A protected item
 *   is used as any other: a caster wielded and put back, a kit, food or potion used (protection is for the automation that moves items).
 * - Nothing can act: the notice WarningLine at the top, once when that state starts and again every WarningSeconds while it lasts; a
 *   press in that state shows it at once.
 * - One queue: health, then stamina, then mana, then the buffs (PersonalUIBuffSequence waits while HoldsQueue), then the rest of the
 *   automation (the essence, Auto Combine, Recharge Equipment). Recovery acts between the spells of a running Buff Sequence and does not
 *   wait for a macro. It waits while the character is not in the world or is dead, an item is dragged, a use is pending, a series runs,
 *   a vendor, trade or salvage window is open, or an action is under way (the player's cast or use, a change of mode).
 * - Standards 3.8: it looks at most twice a second (LookSeconds), from the Shortcut Menu's pass, and builds no widget.
 */
namespace PersonalUIRecovery
{
	using PersonalUIShortcuts::FBook;
	using PersonalUIShortcuts::FListItem;
	using PersonalUIShortcuts::FSlot;

	inline constexpr double LookSeconds = 0.5;
	inline constexpr double WarningSeconds = 30.0;
	/** Stamina to Health and Stamina to Mana need this much stamina, Mana to Health this much mana (percent). */
	inline constexpr int32 FloorPercent = 20;
	/** A method the server refused (components, mana, anything else) is not tried again for this long. */
	inline constexpr double HoldSeconds = 30.0;
	/** No answer to an action for this long: it is taken as done. */
	inline constexpr double AnswerWaitSeconds = 10.0;
	/** A busy character: the same action again every BusyRetrySeconds for this long. */
	inline constexpr double BusyWaitSeconds = 5.0;
	inline constexpr double BusyRetrySeconds = 0.3;
	/** A fizzle is cast again this many times (four casts in all). */
	inline constexpr int32 MaxRecasts = 3;
	/** A change of mode or a wield not answered in this long is given up (as the Buff Sequence's). */
	inline constexpr double ModeWaitSeconds = 6.0;
	inline constexpr double WieldWaitSeconds = 20.0;
	/** "Warning: could not find a way to regain vital 'Health'". */
	FString WarningLine(EVital Vital);

	// --- Items --------------------------------------------------------------------------------------------------------------------------
	/** A kit: the Healer flag of the item's public description (the client's ACEAppraisalUsage reads it so). */
	inline constexpr int32 HealerFlag = 0x10000;
	bool IsKit(const FACEWorldObject& Item);
	/** Food or a potion: the Food item type, or the Misc type (the server's elixirs); whether it restores a vital tells the appraisal. */
	bool IsFood(const FACEWorldObject& Item);
	/** A kit's or a food's boost: the game's BoosterEnum (89) and BoostValue (90), sent only in an appraisal. */
	struct FBoost
	{
		int32 Booster = 0;
		int32 Value = 0;
	};
	/**
	 * What is known of an item's boost (by its id, else by another item of its class): from an appraisal reply heard since login. Unset:
	 * not known; with bAsk a quiet appraisal is asked (once in AskSeconds per item), and its reply fills it in.
	 */
	TOptional<FBoost> BoostOf(const FACEWorldObject& Item, bool bAsk);
	inline constexpr double AskSeconds = 5.0;
	/** An appraisal reply heard (the session's; tests call it). */
	void NoteAppraisal(const FACEAppraisalInfo& Info);
	void SetBoostSourceForTests(TFunction<TOptional<FBoost>(const FACEWorldObject& Item)> Source);
	/** What an item may be in a function's Recovery Items: a caster, a kit or food of its vital, or None (also while the vital is not known). */
	ERole RoleFor(const FACEWorldObject& Item, EVital Vital);
	/** The entry of an item added (its role and vital set). */
	FListItem EntryFor(const FACEWorldObject& Item, EVital Vital);
	/** The entry an item is: a caster's own id; a kit's or food's class. */
	bool EntryMatches(const FListItem& Entry, const FACEWorldObject& Item);
	/** A carried item an entry stands for (null: none), protected or not; for a food with no running cooldown when Now is given. */
	const FACEWorldObject* CarriedFor(const FListItem& Entry, const PersonalUIShortcutBars::FWorld& World, double CooldownNow = -1.0);
	/** Whether an entry is carried (any item it stands for, protected or not: the row's look). */
	bool IsEntryCarried(const FListItem& Entry, const PersonalUIShortcutBars::FWorld& World);
	/** The world's item is protected (marked, or in a protected pack); tests set their own. The rule does not pass over it. */
	bool IsProtected(const FACEWorldObject& Item);
	void SetProtectedForTests(TFunction<bool(int32 Guid)> Source);

	// --- Spells ---------------------------------------------------------------------------------------------------------------------------
	/** The family's name: "Stamina to Health Self", ..., "Stamina to Mana Self" (Kit and Food: none). */
	const TCHAR* SpellFamily(EMethod Method);
	/**
	 * The highest level of a spell method's Self spell the character knows (0: none). A spell is of the family by its name: the family's
	 * name and I to VI, its level VII spell's own name, or "Incantation of" it (level VIII). Not by the category: the game's table shares
	 * one between families.
	 */
	int32 SpellFor(EMethod Method, const TArray<int32>& KnownSpells);
	void SetSpellNamesForTests(TFunction<FString(int32 SpellId)> Source);

	// --- Facts ----------------------------------------------------------------------------------------------------------------------------
	struct FFacts
	{
		int32 Current[NumVitals] = {0, 0, 0};
		int32 Max[NumVitals] = {0, 0, 0};
		bool bFight = false;
		bool bDragging = false;
		bool bUsePending = false;
		bool bSeries = false;
		bool bShopOpen = false;
		/** The player's cast or use, not answered yet. */
		bool bUseUnderWay = false;
	};
	void SetFactsSourceForTests(TFunction<FFacts()> Source);
	FFacts ReadFacts();
	/** Under a percent of the largest value (strictly). */
	bool IsUnder(const FFacts& Facts, EVital Vital, int32 Percent);
	bool IsFull(const FFacts& Facts, EVital Vital);

	// --- The decision ---------------------------------------------------------------------------------------------------------------------
	enum class EAction : uint8
	{
		None,
		Kit,
		Food,
		Spell,
	};
	struct FChoice
	{
		EAction Action = EAction::None;
		EVital Vital = EVital::Health;
		EMethod Method = EMethod::Kit;
		/** The kit or food used. */
		int32 Item = 0;
		int32 Spell = 0;
		/** The caster to wield for the spell (0: the one held is used). */
		int32 Caster = 0;
		bool IsValid() const { return Action != EAction::None; }
	};
	/** The list in force: Emergency for Health Recovery while health is under Emergency Below (not 0); Normal otherwise. */
	EList ListInForce(const FSlot& Slot, const FFacts& Facts);
	/** Why a method cannot act now (empty: it can), and the choice when it can. */
	FString CannotAct(const FSlot& Slot, EVital Vital, EMethod Method, const PersonalUIShortcutBars::FWorld& World, const FFacts& Facts, double Now, FChoice* Out = nullptr);
	/** The first method of the list in force that is on and can act (invalid: none). Why: each method passed over and why. */
	FChoice Choose(const FSlot& Slot, EVital Vital, const PersonalUIShortcutBars::FWorld& World, const FFacts& Facts, double Now, FString* Why = nullptr);
	/**
	 * Autocast's need: under Combat Threshold in a fight, under Non-Combat Threshold otherwise. Kill fix (gvbz, 2026-12-13): while an Auto
	 * Buff run is due or under way (InBuffRun), under Non-Combat Threshold, also when the run began from a fight.
	 */
	bool NeedsAuto(const FSlot& Slot, EVital Vital, const FFacts& Facts);
	/** Kill fix: an Auto Buff run is under way, or its way there or back (PersonalUIBuffSequence::IsRunning or HasModeWork). */
	bool InBuffRun();

	// --- The driver -----------------------------------------------------------------------------------------------------------------------
	enum class EWait : uint8
	{
		None,
		NotInWorld,
		Dragging,
		UsePending,
		Series,
		Shop,
		/** The player's cast or use, a change of mode, a swap: not answered yet. */
		UseUnderWay,
		/** A Buff Sequence's spell is out, or its way to or from the run is under way. */
		Buffs,
	};
	const TCHAR* WaitName(EWait Wait);
	EWait WaitFor(const PersonalUIShortcutBars::FWorld& World, const FFacts& Facts);
	enum class EPhase : uint8
	{
		Idle,
		/** An action was sent; its answer is waited for. */
		Acting,
		PeaceFirst,
		Wield,
		ToMagic,
		/** In magic mode with the caster it brought: the next look decides (another action, or the way back). */
		Holding,
		ToPeace,
		Restore,
		ToMode,
	};
	EPhase Phase();
	const TCHAR* PhaseName(EPhase Phase);
	/** An action or the caster's way is under way. */
	bool IsBusy();
	/** Busy, or the last look found an action that waits for a Buff Sequence's spell: the buffs and the rest wait. */
	bool HoldsQueue();
	/** The slots changed: the look counts the Autocast slots again. */
	void BookChanged();
	/** From the Shortcut Menu's pass: at most once in LookSeconds (bForce: a press), one action for the first vital that needs one. */
	void Look(const FBook& Book, const PersonalUIShortcutBars::FWorld& World, double Now, bool bForce = false);
	/** Every frame while IsBusy: the answers, the waits' limits, the caster's way. */
	void Advance(const PersonalUIShortcutBars::FWorld& World, double Now);
	/**
	 * Kill fix (gvbz, 2026-12-13): before each spell of an Auto Buff run, a look at once (not paced): every function under its threshold acts
	 * first, in the queue's order, one action at a time, until each is over it or has nothing left to act with. True while one acts or waits
	 * to act: the spell waits.
	 */
	bool TurnBeforeBuff(const PersonalUIShortcutBars::FWorld& World, double Now);
	/** A press on a recovery slot (a click or its key): one action for its vital at the next look (a look at once). */
	bool Press(const FBook& Book, int32 Page, int32 Place, const PersonalUIShortcutBars::FWorld& World, double Now);
	/** The server's answer to a use or a cast (UseDone; the session's, tests call it), and a chat line heard (the fizzle's). */
	void Answer(uint32 Error, double Now);
	void Heard(const FString& Text);
	/** The session listened to (its UseDone, chat lines and appraisal replies). */
	void Listen(const TSharedPtr<FACESession>& Session);
	/** How many looks and actions there were, and the last action (tests and the log). */
	int32 NumLooks();
	int32 NumActions();
	const FChoice& LastChoice();
	/** The notices shown (tests). */
	int32 NumWarnings();
	/** The caster the way wielded (0: none), what was held before it, and how often it was all put back. */
	int32 WieldedCaster();
	int32 NumRestores();
	/** The state for the console: phase, wait, each recovery slot, each vital's percent and what the rule would do now and why. */
	FString Describe(const FBook& Book, const PersonalUIShortcutBars::FWorld& World, double Now);
	/** A vital's percent now (the console). */
	FString VitalText(EVital Vital);
	void Reset();
}
