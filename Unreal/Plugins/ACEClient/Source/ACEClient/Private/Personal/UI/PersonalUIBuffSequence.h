#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIAutoBuffPlan.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutModel.h"

class UACEDatSubsystem;

/**
 * New interface, automation build 3 (gvbz, 2026-12-05; Automation_Set_Plan, item 7): Buff Sequence, a function of the Shortcut Menu.
 * - The slot (EKind::Buffs), put there by the macro window's button Buff Sequence: the game's Creature Enchantment skill icon, the
 *   tooltip Buff Sequence; not available outside magic mode, as a spell slot.
 * - A use (a click or the slot's key): the run is the slots after it on its own page, left to right, then the next row up from its
 *   first slot, left to right, and so on through all four rows of the page, shown or not (gvbz, 2026-12-05: people who do not show
 *   four rows still have them for the run); it ends at the first blank slot or at the page's last slot. Of the run only the known spells that are beneficial and cast on oneself (the spell table's flags 0x4 and
 *   0x8) are cast; every other slot is passed over and does not end the run.
 * - Automation build 3 changes (gvbz, 2026-12-05): the banes and Impenetrability are cast too, with the character as the target, in
 *   their place in the run (FSpell::IsArmorBuff: an Item Enchantment spell, beneficial, not cast on oneself, whose category is one the
 *   server puts on every worn piece of clothing, armor and shield when its target is the caster: ACE's Spell.IsImpenBaneType,
 *   WorldObject_Magic.cs, TryCastItemEnchantment_WithRedirects). Item spells that need one chosen item are still passed over.
 *   For Autocast their time cannot be read: the server reports such an enchantment only in chat, and an appraisal gives the spell with no
 *   time. It is tracked from the sequence's own last cast of the spell: the end is kept with the slot in the character's file
 *   (FBook::ItemEnds) on the character's played clock (FBook::Played), since the server counts an enchantment's time only while the
 *   character is online. A spell the sequence never cast is due. Not known to it: a cast by hand outside the sequence or by another
 *   player, armor put on or changed after the cast, a dispel, a cast with no armor worn (the server answers it as a success), and the
 *   longer time of the server's duration augmentation (the spell table's duration is used: it is cast earlier, never later).
 * - Each spell is cast after the server's answer for the one before (UseDone). A fizzle is cast again, up to three times, then passed
 *   over; missing components, not enough mana, any other refusal and no answer in AnswerWaitSeconds pass the spell over; a busy
 *   character is tried again for BusyWaitSeconds. The run goes on to its end.
 * - While it runs the text Buffing: 3 of 12 shows at the pointer (the progress text's place), and no other slot press is taken.
 * - The running look and the stops are a running macro's (PersonalUIShortcutBars::RunningSlotPlace): the green pulse on its slot while
 *   its page is shown; a press on the slot (red while held), its key (the red flash) and Escape stop it; so does the slot dragged
 *   away, cleared, bound over or hidden by Close. One sequence at a time. No notice on start, end or stop.
 * - Autocast (a row of the slot's menu, FSlot::bAutocast, kept with the slot; step A, gvbz 2026-12-06: one Buff Sequence slot per
 *   character has it, PersonalUIShortcuts::AutocastHolder): the essence's turning arrow
 *   at the slot's top left, green in magic mode with a caster held and red otherwise. While it is on and green it looks once a second
 *   (AutoLook, from the Shortcut Menu's pass, so not while the menu is closed) and casts, in the run's order, only the spells whose
 *   buff is not on the character or has less than the limit left: 5 minutes; 20 minutes while idle (standing still, no fight for 30 s)
 *   for a slot with Buff While Idle on (IdleRow).
 *   A buff of the spell's category on the character with the same or a higher power counts as up, whoever cast it; one with no end
 *   (an item's) is never due. The time left is read from the character's active enchantments, as the server sends them.
 *   It waits while red, during a fight (an attack or cast by or at the character in the last 10 s), while another sequence or a macro
 *   runs, while a cast or a use is under way, and while a vendor, trade or salvage window is open. A run that cast none of its spells
 *   and a stop by the player hold the slot back for 60 s. It never changes the held item, and the combat mode only as below.
 * - Second changes (gvbz, 2026-12-05): Buff While Idle from peace mode. For a slot with Buff While Idle on, peace mode with a caster
 *   held is a place where Autocast may cast too (its arrow is green there), when the character is idle and a buff is due under the idle
 *   limit. Then the character is put into magic mode, the due spells are cast as any Autocast run, and when the run ends (its end, a
 *   stop by the player, anything else) the character is put back into peace mode; each change of mode waits for the server's answer
 *   (AdvanceMode, ModeWaitSeconds). It goes back only if this run made the change and the player has not changed the mode since.
 *   With no caster held in peace mode nothing is done there. No item is wielded, unwielded or swapped.
 * - Step A (gvbz, 2026-12-06): this replaces "only with Buff While Idle": any slot with Autocast on casts from peace mode with a caster
 *   held, the same way, under its own limit (5 minutes; 20 only for a slot with Buff While Idle on while idle). Its arrow is green there.
 *   Melee and missile mode wait, as before.
 * - Second changes: the item spells' record ("item_casts") is the character's (FBook::ItemEnds), shared by every Buff Sequence slot;
 *   a record in a slot's entry of an older file is taken over.
 * - Automation build B (gvbz, 2026-12-06): a caster for a run. When a run starts (a press by hand, or Autocast) and no caster is held, it
 *   wields the slot's first listed Casting Item that is carried, the default first (CasterFor); a caster already held is used as it is,
 *   listed or not. With none to wield a press shows NoCasterLine and does nothing, and Autocast waits (its arrow red). What was held
 *   (the weapon, the shield or other off-hand item) and the mode are remembered; when the run ends or is stopped (a click on the slot, a
 *   drag, a fizzle limit, any other stop) they are put back and that mode is taken again. If the player changes what is held or the mode
 *   during the run, nothing is put back. From peace mode: the wield, magic mode, the casts, the items back, peace mode. From melee or
 *   missile mode (and from magic mode with no caster held): peace mode first, as the Shortcut Menu's weapon swaps go, then the same, then
 *   the mode again; each step after the server's confirmation; worn ammunition is never changed. A press by hand does this in melee or
 *   missile mode too; Autocast there only when not in a fight (FightSeconds), as it waits in a fight anywhere. A protected item in the
 *   list is used. The Autocast arrow is green whenever a run could start by this rule (CanRun).
 */
namespace PersonalUIBuffSequence
{
	using PersonalUIShortcuts::FBook;
	using PersonalUIShortcuts::FSlot;

	/**
	 * Plan 51 (gvbz, 2026-12-13; Auto_Buff_Summon_Plan): Auto Buff in place of Buff Sequence. The slots are no longer read: a run's list is
	 * what the planner casts by itself (PersonalUIAutoBuffPlan.h), then the slot's Additional Spells and Items (FSlot::Added). A spell entry
	 * stands for its family and takes its level at its turn (SpellNow); an item entry is used, not cast (no casting item, no fizzle), when
	 * it is carried and its cooldown is not running. Auto Buff fixes (gvbz, 2026-12-13): a press (a click or the key) casts the whole run,
	 * whether or not a buff is on, and uses every item; Autocast (with or without Buff While Idle) casts only what is due. Everything else as
	 * built: the queue and the fizzle rule, Casting Items, Autocast, Buff While Idle, the fight wait, the progress text, the marks.
	 * The words the user sees read Auto Buff; the save key (buffs), the names here and the console verb personal.UI.Buffs stay.
	 */
	/** The button's and the tooltip's words. */
	inline constexpr const TCHAR* Name = TEXT("Auto Buff");
	inline constexpr const TCHAR* AddedLabel = TEXT("Additional Spells and Items");
	inline constexpr const TCHAR* AddSpellButton = TEXT("Add Selected Spell");
	/** The skill whose icon the slot shows: Creature Enchantment (the skill table's id). */
	inline constexpr int32 IconSkill = 31;
	/** The slot's icon (0x06...), read once from the game's skill table; 0 without the game's data. */
	int32 IconId();
	/** Tests: the icon in place of the game's (0: the game's). */
	void SetIconForTests(int32 Icon);

	// --- The self buff rule (the game's spell table) ---------------------------------------------------------------------------------
	/** The spell table's flags: beneficial, and cast on oneself. */
	inline constexpr uint32 FlagBeneficial = 0x4;
	inline constexpr uint32 FlagSelf = 0x8;
	/** Automation build 3 changes: the Item Enchantment school. */
	inline constexpr int32 SchoolItem = 3;
	/**
	 * The spell categories the server takes as Impenetrability and the banes (ACE's Spell.IsImpenBaneType): 160 (armor value raising)
	 * to 189, and the rare gems' 449, 458, 464, 467, 477, 480, 498 and 503. The harmful ones among them have no beneficial flag.
	 */
	inline constexpr bool IsArmorCategory(int32 Category)
	{
		return (Category >= 160 && Category <= 189) || Category == 449 || Category == 458 || Category == 464 || Category == 467 || Category == 477 || Category == 480
			|| Category == 498 || Category == 503;
	}
	/** What the rules read of a spell (the spell table's school, category, power and flags). */
	struct FSpell
	{
		bool bFound = false;
		int32 School = 0;
		int32 Category = 0;
		int32 Power = 0;
		uint32 Flags = 0;
		/** The spell's own duration in seconds (0: none or not known). */
		double Duration = 0.0;
		bool IsSelfBuff() const { return bFound && (Flags & FlagBeneficial) != 0 && (Flags & FlagSelf) != 0; }
		/** Automation build 3 changes: a bane or Impenetrability: cast with the character as the target, the server puts it on the worn armor. */
		bool IsArmorBuff() const { return bFound && School == SchoolItem && (Flags & FlagBeneficial) != 0 && (Flags & FlagSelf) == 0 && IsArmorCategory(Category); }
		/** Cast in a sequence. */
		bool IsCast() const { return IsSelfBuff() || IsArmorBuff(); }
	};
	/** A spell's facts from the game's data (or the test's). */
	FSpell SpellOf(int32 SpellId);
	/** The same from a given spell table (tests read the game's data with it). */
	FSpell SpellFrom(UACEDatSubsystem* Dat, int32 SpellId);
	void SetSpellSourceForTests(TFunction<FSpell(int32 SpellId)> Source);
	/** Beneficial and cast on oneself. */
	bool IsSelfBuff(int32 SpellId);

	// --- Plan 51: the run's list ---------------------------------------------------------------------------------------------------------
	/** A run's entry: an item of Additional Spells and Items (its id: item ids are 0x80000000 and up, below 0 as int32), else a spell. */
	inline bool IsItemEntry(int32 Entry) { return Entry < 0; }
	/** The planner's character from the world: the known spells, the skills (the client's), the item held now. */
	PersonalUIAutoBuffPlan::FCharacter CharacterOf(const PersonalUIShortcutBars::FWorld& World);
	/**
	 * A slot's run, in its order: the planner's families (each as its level's spell now), then Additional Spells and Items (a spell's family
	 * at its level now, left out when the planner casts it already or no level is castable; an item once).
	 */
	TArray<int32> RunList(const FSlot& Slot, const PersonalUIShortcutBars::FWorld& World);
	/** The spell a spell entry casts now: its family's level now (0: none castable). */
	int32 SpellNow(int32 Entry, const PersonalUIShortcutBars::FWorld& World);
	/** An Additional Spells and Items spell can be added: known and cast on the character (a self buff, a bane, Impenetrability). */
	bool CanAddSpell(int32 Spell, const TArray<int32>& Known);
	/** An item can be added: usable and carrying a spell (SpellDID). */
	bool CanAddItem(const FACEWorldObject& Item);
	/** The key Autocast holds a cast by: an item's id, a spell's category. */
	int32 HoldKey(int32 Entry);
	/**
	 * Tests of the queue, the stops and Autocast: a slot's run from the test's source (unset: RunList's own), and each spell entry cast as
	 * it is (no level taken at its turn).
	 */
	void SetRunsForTests(TFunction<TArray<int32>(const FSlot& Slot, const PersonalUIShortcutBars::FWorld& World)> Runs);

	// --- The sequence ---------------------------------------------------------------------------------------------------------------------
	/** The server's answers that matter (WeenieError in UseDone). */
	inline constexpr uint32 ErrorBusy = 0x001D;
	inline constexpr uint32 ErrorComponents = 0x0400;
	inline constexpr uint32 ErrorMana = 0x0401;
	inline constexpr uint32 ErrorFizzle = 0x0402;
	/** The fizzle's chat line (a server that answers a fizzle with no error). */
	inline constexpr const TCHAR* FizzleLine = TEXT("Your spell fizzled.");
	/** A fizzled spell is cast again this many times, then passed over. */
	inline constexpr int32 MaxRecasts = 3;
	/** No answer for this long: the spell is passed over. */
	inline constexpr double AnswerWaitSeconds = 10.0;
	/** A busy character: the same spell is tried again every BusyRetrySeconds for this long, then passed over. */
	inline constexpr double BusyWaitSeconds = 5.0;
	inline constexpr double BusyRetrySeconds = 0.3;

	bool IsRunning();
	/** The page and place of the running sequence's slot (INDEX_NONE: none runs). */
	int32 RunPage();
	int32 RunPlace();
	/** Buffing: 3 of 12 (the spell in progress, counted from 1, of the spells to cast); empty when none runs. */
	FString ProgressText();
	/** The spells cast with success, and the ones passed over, in the sequence running or the last one. */
	int32 NumCast();
	int32 NumPassed();
	/** Starts a sequence of entries (RunList's) for a slot; false when one runs or there is nothing to cast. The first cast goes out with the next Advance. */
	bool Start(int32 Page, int32 Place, const TArray<int32>& Spells, double Now);
	/**
	 * Ends the sequence at once; the cast already sent is not taken back. bByPlayer: a press on its slot, its key or Escape. No notice.
	 * Escape stops it through the new interface's Escape order (a small popup, registered while it runs).
	 */
	void Stop(const TCHAR* Why, bool bByPlayer = false);
	/** Every frame while one runs: the next cast when the one before was answered; the waits' limits. */
	void Advance(const PersonalUIShortcutBars::FWorld& World, double Now);
	/** The server's answer to a use (UseDone, its WeenieError; the session's, tests call it). */
	void Answer(uint32 Error, double Now);
	/** A chat line heard (the session's; tests call it): the fizzle's line before the answer. */
	void Heard(const FString& Text);
	// --- Autocast ---------------------------------------------------------------------------------------------------------------------------
	/** The row of the slot's menu (the essence's word). */
	inline constexpr const TCHAR* AutocastRow = TEXT("Autocast");
	/**
	 * Automation build 3 changes (gvbz, 2026-12-05): the second row, under Autocast (FSlot::bIdle, kept with the slot; off at first; only
	 * with Autocast on). The 20 minute limit while idle applies only to a slot that has it on; a slot with Autocast alone always uses the
	 * 5 minute limit. Its mark is the standing figure at the slot's bottom left, always green.
	 */
	inline constexpr const TCHAR* IdleRow = TEXT("Buff While Idle");
	/** The look's pace: at most once in this many seconds. */
	inline constexpr double LookSeconds = 1.0;
	/** A buff with less time left than this is cast again; while idle, than IdleLimitSeconds. */
	inline constexpr double LimitSeconds = 5.0 * 60.0;
	inline constexpr double IdleLimitSeconds = 20.0 * 60.0;
	/**
	 * Kill fix (gvbz, 2026-12-13): a run Autocast starts (a spell under the limit) also takes every spell of the series due within this many
	 * more seconds: under 10 minutes left (25 with Buff While Idle while idle), in the run's order. A series cast in one pass comes due seconds
	 * apart and is cast again in one run, with one way there and one way back. A press casts the whole series, as built.
	 */
	inline constexpr double AheadSeconds = 5.0 * 60.0;
	/** A fight: an attack or cast by or at the character within this many seconds. Idle: none for IdleFightSeconds. */
	inline constexpr double FightSeconds = 10.0;
	inline constexpr double IdleFightSeconds = 30.0;
	/** After a run that cast none of its spells, and after a stop by the player, the slot's Autocast waits this long. */
	inline constexpr double HoldSeconds = 60.0;

	/** A buff on the character: its spell's category and power, and the seconds left (below 0: no end, an item's). */
	struct FEnchantment
	{
		int32 Category = 0;
		int32 Power = 0;
		double Left = 0.0;
	};
	/** What the look reads beside the readiness world; read once per look, and only while a slot has Autocast on. */
	struct FFacts
	{
		/** The character's active enchantments that help (no vitae, no cooldowns). */
		TArray<FEnchantment> Enchantments;
		/** Standing still: the character's place did not change since the look before. */
		bool bStill = false;
		/** When the character last sent an attack or a harmful spell at a creature, and when a creature last hit the character or was evaded (the hub's clock; far in the past for none). */
		double OwnAttackAt = -1.e9;
		double HitAt = -1.e9;
		/** A vendor, trade or salvage window is open. */
		bool bShopOpen = false;
		/** A cast or a use is under way (the server has not answered it). */
		bool bUseUnderWay = false;
	};
	void SetFactsSourceForTests(TFunction<FFacts()> Source);
	/**
	 * A creature cast at the character, at a time on the hub's clock: a spell the character resisted (FightHeard: its chat line), a harmful
	 * enchantment received, health lost. Kept apart from the facts, which are read only once per look.
	 */
	void NoteFight(double At);
	/** A chat line heard (the session's; tests call it): "You resist the spell cast by ..." is a fight event. */
	void FightHeard(const FString& Text, double Now);
	/** The fight's last event: the facts' two times and the ones noted. */
	double LastFightAt(const FFacts& Facts);
	/**
	 * Automation build C: the same now, without reading the facts (the recovery functions' fight: the creature watch's last attack, the
	 * last attacker's time, the events noted).
	 */
	double LastFightNow();
	/** Automation build C: a running sequence's spell is out and its answer is waited for. */
	bool IsWaitingAnswer();
	/** Magic mode confirmed with a caster held: a run casts at once, with no change of mode or item. */
	bool IsGreen(const PersonalUIShortcutBars::FWorld& World);
	/** Second changes: peace mode confirmed with a caster held. Step A: any Autocast slot may cast from there (magic mode first, AdvanceMode). */
	bool IsPeaceCaster(const PersonalUIShortcutBars::FWorld& World);
	/**
	 * The mark's color from the last read of the world (a mode change still pending keeps the last; out of the world: red). Automation
	 * build B: green when the run of the slot that has Autocast could start (CanRun).
	 */
	void NoteWorld(const FBook& Book, const PersonalUIShortcutBars::FWorld& World);
	bool IsGreenNow();
	/**
	 * The seconds left of the best buff of a spell's kind on the character: an enchantment of its category with the same or a higher
	 * power. Below 0 for none; MAX_dbl for one with no end.
	 */
	double BuffLeft(const FSpell& Spell, const TArray<FEnchantment>& Enchantments);
	/**
	 * Due: no such buff, or less than the limit left. A spell whose own duration is not twice the limit is due only under half its
	 * duration (it would be due again right after its cast).
	 */
	bool IsDue(const FSpell& Spell, const TArray<FEnchantment>& Enchantments, double Limit);
	/**
	 * Automation build 3 changes: the seconds left of the sequences' own last cast of an item spell, on the book's played clock (less the
	 * test shift); below 0 when no sequence of the character cast it or it has ended. Second changes: kept per character (FBook::ItemEnds).
	 */
	double ItemLeft(const FBook& Book, int32 Spell);
	/** Due as IsDue, from that time: never cast or ended, or less than the limit left (half its duration when that is less). */
	bool IsItemDue(const FSpell& Spell, double Left, double Limit);
	/**
	 * Plan 51: a run's entry is due. A spell: its level now (IsDue; a bane or Impenetrability by its own record, IsItemDue). An item: carried,
	 * its cooldown not running, and its spell (SpellDID) due as a spell's.
	 */
	bool IsEntryDue(const FBook& Book, int32 Entry, const PersonalUIShortcutBars::FWorld& World, const TArray<FEnchantment>& Enchantments, double Limit, double Now);
	/** The due entries of a slot's run (bHolds: not the ones Autocast holds back). */
	TArray<int32> DueList(const FBook& Book, const FSlot& Slot, const PersonalUIShortcutBars::FWorld& World, const FFacts& Facts, double Limit, double Now, bool bHolds);
	/** An entry's spell now (a spell's level now, an item's SpellDID when carried and its cooldown not running); 0: none to cast or use. */
	int32 EntrySpell(int32 Entry, const PersonalUIShortcutBars::FWorld& World, double Now);
	/** Auto Buff fixes: a press: every entry of the slot's run that can be cast or used now (EntrySpell), due or not. */
	TArray<int32> PressList(const FBook& Book, int32 Page, int32 Place, const PersonalUIShortcutBars::FWorld& World, double Now);
	/** Idle: a mode a run can start from (IsCastMode), standing still, no fight for IdleFightSeconds. */
	bool IsIdle(const PersonalUIShortcutBars::FWorld& World, const FFacts& Facts, double Now);
	/** Why Autocast does not start now (for the log and the tests). */
	enum class EWait : uint8
	{
		None,
		NotInWorld,
		Red,
		Fight,
		Running,
		UseUnderWay,
		Shop,
	};
	/** Red: not a mode a run can start from (automation build B: peace, magic, melee and missile mode are; the caster is the slot's, CasterFor). */
	EWait AutoWait(const PersonalUIShortcutBars::FWorld& World, const FFacts& Facts, double Now);
	// --- Second changes, step A: Autocast from peace mode ---------------------------------------------------------------------------
	/** A change of mode not answered in this many seconds is given up (the session's own wait is 5 s). */
	inline constexpr double ModeWaitSeconds = 6.0;
	/** Where a run started from peace mode stands. */
	enum class EPeace : uint8
	{
		None,
		/** Magic mode was asked of the server; its answer is waited for. */
		ToMagic,
		/** The run casts (or has just ended and the way back is decided). */
		Running,
		/** Peace mode was asked of the server; its answer is waited for. */
		ToPeace,
		/** Automation build B: peace mode asked first (from melee, missile, or magic mode with no caster held). */
		PeaceFirst,
		/** Automation build B: the caster's wield was sent; its end is waited for. */
		Wield,
		/** Automation build B: what was held is being put back, one item at a time, each after the server's answer. */
		Restore,
		/** Automation build B: the mode the run began in was asked again. */
		ToMode,
	};
	EPeace PeacePhase();
	/** A run from peace mode is under way (any phase): AdvanceMode is to be called every frame. */
	bool HasModeWork();
	// --- Automation build B: a caster for a run ---------------------------------------------------------------------------------------
	/** The notice of a press with no caster held and none of the list carried. */
	inline constexpr const TCHAR* NoCasterLine = TEXT("No Casting Item Available");
	/** The longest wait for a wield (as the weapon swaps' SwapWieldWaitSeconds). */
	inline constexpr double WieldWaitSeconds = 20.0;
	/**
	 * The mode a run starts from: the server's confirmed mode, or peace mode since login (no mode sent and the client's own peace,
	 * PersonalUIShortcutAuto::InPeace); 0 while a change is pending.
	 */
	int32 StartModeOf(const PersonalUIShortcutBars::FWorld& World);
	/** Peace, magic, melee or missile mode. */
	bool IsCastMode(int32 Mode);
	/** The caster a slot's run uses: the one held, listed or not; else its first Casting Item that is carried, the default first; 0: none. */
	int32 CasterFor(const FSlot& Slot, const PersonalUIShortcutBars::FWorld& World);
	/** The slot's run could start now: in the world, alive, a mode it can start from, a caster. */
	bool CanRun(const FSlot& Slot, const PersonalUIShortcutBars::FWorld& World);
	enum class EBegin : uint8
	{
		/** In magic mode with a caster held: the run started at once. */
		Started,
		/** The way to it began (a mode asked, or the caster's wield sent). */
		Preparing,
		/** No caster held and none of the list carried. */
		NoCaster,
		/** Nothing to cast, a run or its way under way, a mode change pending, or out of the world. */
		Nothing,
	};
	/** A run of a slot's spells (a press: bAuto false; Autocast: true): at once, or by the way above. */
	EBegin Begin(const FBook& Book, int32 Page, int32 Place, const TArray<int32>& Spells, const PersonalUIShortcutBars::FWorld& World, bool bAuto, double Now);
	/** An item held before a run that wielded a caster, and where it was worn. */
	struct FHeldItem
	{
		int32 Guid = 0;
		int64 Location = 0;
	};
	/** What is held now: the weapon (melee, missile, two handed or a held item) first, then the shield. Ammunition is not held. */
	TArray<FHeldItem> HeldItemsOf(const PersonalUIShortcutBars::FWorld& World);
	/** The way to the run (peace mode first, the wield, magic mode) is under way and not stopped: the slot shows it as running. */
	bool IsPreparing();
	/** A run, or the way to it, is under way: no other slot press is taken, a press on its slot stops it. */
	bool IsBusy();
	/** The caster the run under way wielded (0: none), and what was held before it. */
	int32 WieldedCaster();
	TArray<FHeldItem> HeldBefore();
	/** How many times what was held was put back (tests). */
	int32 NumRestores();
	/** Every frame while HasModeWork: the server's answers to the two changes of mode, the run's start between them, the way back. */
	void AdvanceMode(const PersonalUIShortcutBars::FWorld& World, double Now);
	/** How many times the character was put back into peace mode (tests). */
	int32 NumPeaceReturns();
	/** The slots changed (a bind, a clear, a move, a switch, another character): the look counts the Autocast slots again. */
	void BookChanged();
	/** A slot has Autocast on (counted after a change of the slots; nothing is looked at while false). */
	bool AnyAutocast(const FBook& Book);
	/**
	 * From the Shortcut Menu's pass (the menu shown, the character in the world): with no Autocast slot, nothing. Else, at most once in
	 * LookSeconds: the first Autocast slot in the book's order, not held back, whose run has a due spell starts a sequence of its due spells.
	 */
	void AutoLook(const FBook& Book, const PersonalUIShortcutBars::FWorld& World, double Now);
	/** The seconds a slot's Autocast is still held back (0: not). */
	double HoldLeft(int32 Page, int32 Place, double Now);
	/** How many looks were made (tests: the pace, and nothing while no slot has Autocast). */
	int32 NumLooks();
	/** The facts as the look reads them now (the test's, or the client's). */
	FFacts ReadFacts();
	/** The word of a wait, for the log. */
	const TCHAR* WaitName(EWait Wait);
	/**
	 * personal.UI.Buffs shift (a test run on a server where no command can age a buff): the client's facts read every buff's time left
	 * as this many seconds less, as if that time had passed. 0: as they are. Not kept.
	 */
	void SetTestShift(double Seconds);
	double TestShift();
	/** The state for the log: what runs, the mark, the facts, and each Auto Buff slot of the book with its run's entries and their time left. */
	FString Describe(const FBook& Book, const PersonalUIShortcutBars::FWorld& World, double Now);
	/** Everything back as at the start (tests). */
	void Reset();
}
