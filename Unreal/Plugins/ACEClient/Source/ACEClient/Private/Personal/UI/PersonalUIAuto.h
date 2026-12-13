#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUISpellsModel.h"

/**
 * New interface, automation build 2 (2026-12-05): the automatic features of the Backpack page (Auto Combine, Recharge Equipment),
 * with no Slate and no client, so every rule can be tested on a made-up inventory.
 *
 * The idle rule (both features ask it before they act):
 * - They wait while an item is dragged, a use is pending, a series runs in the queue, a vendor, trade or salvage window or the
 *   split box is open, or the character is not in the world.
 * - Otherwise one action goes; the next look is after the server's answer to it and not sooner than LookSeconds after it.
 * - A protected item (marked, or in a protected pack) and a worn item are never touched.
 * - An item whose action the server refused (or did not answer in AnswerSeconds) is left alone for RefusedSeconds.
 */
namespace PersonalUIAuto
{
	/** What the game is doing now, as far as the idle rule asks. */
	struct FBusy
	{
		bool bInWorld = true;
		bool bDragging = false;
		/** The cursor is using an item on a target (standards 4.9). */
		bool bUsePending = false;
		/** A move, a sort, sell, give, trade or salvage series. */
		bool bSeries = false;
		bool bVendorOpen = false;
		bool bTradeOpen = false;
		bool bSalvageOpen = false;
		bool bSplitOpen = false;
		/** Automation build C: a recovery function acts or waits for its turn (it comes first in the one queue). */
		bool bRecovery = false;
	};

	enum class EWait : uint8
	{
		/** Nothing to wait for: one action may go. */
		None,
		NotInWorld,
		Drag,
		UsePending,
		Series,
		Vendor,
		Trade,
		Salvage,
		Split,
		/** Automation build C: a recovery function acts or waits for its turn. */
		Recovery,
		/** The action sent last has no answer yet. */
		Answer,
		/** Less than LookSeconds since the action sent last. */
		Pause,
	};
	/** The first of the rule's cases that holds, in the order of EWait. */
	EWait WaitFor(const FBusy& Busy);
	const TCHAR* WaitName(EWait Wait);

	/** The packs are looked at this often at most, and an action is this far from the one before. */
	inline constexpr double LookSeconds = 0.5;
	/** A refused item is left alone this long. */
	inline constexpr double RefusedSeconds = 30.0;
	/** No answer in this time counts as a refusal (the queue's own limit per step). */
	inline constexpr double AnswerSeconds = 4.0;

	enum class EAnswer : uint8
	{
		Pending,
		Done,
		Refused,
	};

	/** One action at a time for both features, each after the answer to the one before. */
	class FPacer
	{
	public:
		/** May an action go now? None: yes. */
		EWait Ask(const FBusy& Busy, double Now) const;
		/** An action was sent for these items; Limit: how long its answer is waited for. */
		void Sent(TConstArrayView<int32> Items, double Now, double Limit = AnswerSeconds);
		/** The answer to the action sent: Done or Refused ends the wait; a refusal keeps its items out for RefusedSeconds. */
		void Answered(EAnswer Answer, double Now);
		bool IsAwaiting() const { return bAwaiting; }
		double GetSentAt() const { return SentAt; }
		/** Awaiting with no answer for the action's limit. */
		bool HasTimedOut(double Now) const { return bAwaiting && Now - SentAt >= Limit; }
		const TArray<int32>& GetItems() const { return Items; }
		bool IsRefused(int32 Item, double Now) const;
		/** In a pack, not protected (by itself or its pack), not worn, not refused lately. */
		bool MayTouch(const FPersonalUIBackpackSnapshot& Snapshot, const PersonalUIBackpack::FOpenPacks& State, int32 Item, double Now) const;
		void Reset();

	private:
		bool bAwaiting = false;
		double SentAt = -1000.0;
		double Limit = AnswerSeconds;
		TArray<int32> Items;
		/** Item: until when it is left alone. */
		TMap<int32, double> Refused;
	};

	// --- Auto Combine ----------------------------------------------------------------------------------------------------------

	/** May this item be acted on (FPacer::MayTouch for the inventory looked at)? */
	using FMayTouch = TFunctionRef<bool(int32 Item)>;

	/** One partial stack joined into another. */
	struct FJoin
	{
		int32 Source = 0;
		/** The stack that takes the other: the first of the two in the taking order (see PlanJoin). */
		int32 Target = 0;
		bool IsValid() const { return Source != 0 && Target != 0; }
		bool operator==(const FJoin& Other) const = default;
	};
	/**
	 * The first join there is: two partial stacks of the same item anywhere in the packs. The taking order: the side packs as the
	 * packs column has them, then the main pack, slot after slot. The first partial stack in that order takes the next one, so a
	 * stack in a side pack takes one from the main pack, and it goes on taking until it is full; what does not fit stays where it
	 * is. A full stack is never touched; salvage is not a stack. Left out: items that may not be touched and offered ones (in the
	 * sell list, the trade or the salvage queue).
	 */
	FJoin PlanJoin(const FPersonalUIBackpackSnapshot& Snapshot, FMayTouch MayTouch);

	/** The Ust (the client's ACEWeenieClass::TinkeringTool). */
	inline constexpr int32 UstWeenieClass = 20646;
	/** A bag holding this many units is full. */
	inline constexpr int32 FullUnits = 100;
	/** The workmanship number of a bag: its workmanship rounded to a whole number, as the examine text names it; -1: unknown. */
	int32 WorkNumber(float Workmanship);

	/** Two salvage bags combined with the Ust. */
	struct FCombine
	{
		int32 Tool = 0;
		int32 First = 0;
		int32 Second = 0;
		bool IsValid() const { return Tool != 0 && First != 0 && Second != 0; }
		bool operator==(const FCombine& Other) const = default;
	};
	/**
	 * The first pair there is: two bags of the same material and the same workmanship number, each with fewer than FullUnits units,
	 * in PlanJoin's taking order (First is the taking bag).
	 * It needs a Ust in the packs; with none, nothing. Left out as PlanJoin's. Workmanship: a bag's workmanship as the client has it.
	 */
	FCombine PlanSalvage(const FPersonalUIBackpackSnapshot& Snapshot, FMayTouch MayTouch, TFunctionRef<float(int32 Bag)> Workmanship);

	// --- Recharge Equipment ----------------------------------------------------------------------------------------------------

	/** An item's mana as the client has it: -1 unknown (no appraisal yet), -2 the item holds none. */
	struct FMana
	{
		int32 Guid = 0;
		int32 Mana = -1;
		int32 Max = -1;
		bool IsUnknown() const { return Mana == -1 || Max == -1; }
		bool HoldsMana() const { return Max > 0; }
	};
	/** The item type of a mana stone (the client's ACEItemType::ManaStone). */
	inline constexpr uint32 ManaStoneType = 0x00080000u;
	/** Under 20% of its mana. */
	bool IsLow(const FMana& Item);

	enum class ERecharge : uint8
	{
		/** No worn item is under 20%. */
		Nothing,
		/** An item's mana is unknown (a worn item, or a charged stone when one is needed): a quiet appraisal of Item, and wait. */
		Appraise,
		/** A worn item is low and the character is attacking: wait. */
		Attacking,
		/** The charged stone with the least mana (Item) is used on the character. */
		Use,
		/** A worn item is low and there is no charged stone. */
		NoStone,
	};
	struct FRechargePlan
	{
		ERecharge What = ERecharge::Nothing;
		int32 Item = 0;
		bool operator==(const FRechargePlan& Other) const = default;
	};
	/**
	 * Worn: the worn items. Stones: the charged mana stones in the packs that may be touched (a stone known to hold no mana is not
	 * charged). Empty stones are never filled by this.
	 */
	FRechargePlan PlanRecharge(TConstArrayView<FMana> Worn, TConstArrayView<FMana> Stones, bool bAttacking);
	/** The notice with no charged stone, shown once until a charged stone was there in between. */
	inline const TCHAR* NoStoneLine = TEXT("No Charged Mana Stone Available in Inventory");

	/** A worn item with mana is appraised again this often at most. */
	inline constexpr double ManaAskSeconds = 60.0;
	/** A quiet appraisal with no reply in this time is given up. */
	inline constexpr double ReplySeconds = 10.0;
	/** The answer to a use is waited for this long. */
	inline constexpr double UseAnswerSeconds = 10.0;
	/** A use still without its answer after this long shows the hourglass. */
	inline constexpr double HourglassSeconds = 1.0;

	/**
	 * When the quiet appraisals go: every worn item once when the toggle is turned on and when what is worn changes (Refresh), each
	 * worn item with mana again after ManaAskSeconds, and each again after a use (MarkStale: the values are old then).
	 */
	class FManaWatch
	{
	public:
		void Refresh();
		void MarkStale(double Now);
		void Asked(int32 Item, double Now);
		void Replied(int32 Item, double Now);
		/** Asked, no reply yet, and less than ReplySeconds ago. */
		bool IsWaiting(int32 Item, double Now) const;
		/** A new appraisal is to go for it now. */
		bool IsDue(const FMana& Item, double Now) const;
		/** Its value cannot be acted on yet: unknown or older than the last use, and an appraisal is still to go or to come. */
		bool Blocks(const FMana& Item, double Now) const;
		/** Asked and no reply in ReplySeconds: an unknown item is taken as holding no mana. */
		bool GaveUp(int32 Item, double Now) const;

	private:
		TMap<int32, double> AskedAt;
		TMap<int32, double> RepliedAt;
		double StaleSince = -1.0e9;
	};

	// --- Automatically Buy Spell Components --------------------------------------------------------------------------------------

	/** One row's shortfall at the open vendor. */
	struct FBuy
	{
		int32 Wcid = 0;
		/** The vendor's stock item of that weenie class. */
		int32 Stock = 0;
		/** Keep less Held. */
		int32 Amount = 0;
		bool operator==(const FBuy& Other) const = default;
	};
	/**
	 * The shortfalls, in the Components page's order: each row with a Keep above its Held count (every pack counts, a protected one
	 * too) that the vendor sells. A Keep of 0 buys nothing. StockOf: the vendor's stock item of a weenie class; 0: not sold.
	 */
	TArray<FBuy> PlanBuys(TConstArrayView<FPersonalUIComponent> Rows, TFunctionRef<int32(int32 Wcid)> StockOf);
	/**
	 * The purchases of the series, in the same order: each shortfall as the vendor window buys an amount, so in amounts of at most
	 * the stock item's limit for one purchase (LimitOf; below 1: one purchase of the whole amount).
	 */
	TArray<PersonalUIBackpack::FStep> BuySteps(TConstArrayView<FBuy> Buys, int32 Vendor, TFunctionRef<int32(int32 Stock)> LimitOf);

	// --- The driver ------------------------------------------------------------------------------------------------------------

	enum class EActionKind : uint8
	{
		None,
		Join,
		Salvage,
		/** Recharge Equipment: a charged mana stone (Item) used on the character (Target). */
		Use,
	};
	/** The one action sent and waiting for its answer. */
	struct FAction
	{
		EActionKind Kind = EActionKind::None;
		/** Join: the source. Salvage: the first bag. */
		int32 Item = 0;
		/** Join: the stack that takes it. Salvage: the second bag. */
		int32 Target = 0;
		/** Salvage: the Ust. */
		int32 Tool = 0;
	};

	/** What the buying asks of the game (FEnv::Vendor). */
	struct FVendorEnv
	{
		/** The vendor whose window is open; 0: none. */
		TFunction<int32()> Open;
		/** The Components page's rows as they are now. */
		TFunction<TArray<FPersonalUIComponent>()> Rows;
		TFunction<int32(int32 Wcid)> StockOf;
		TFunction<int32(int32 Stock)> LimitOf;
		/**
		 * Asks Buy Spell Components? and on Yes runs the purchases MakeSteps gives as one series (PersonalUIBackpack::AskBuyComponents).
		 * False when it cannot ask now: asked again at the next look.
		 */
		TFunction<bool(TFunction<TArray<PersonalUIBackpack::FStep>()> MakeSteps)> Ask;
	};
	/** The client side: the game's calls (PersonalUIAutoLive.cpp), or a test's. */
	struct FEnv
	{
		TFunction<FBusy()> Busy;
		/** A salvage bag's workmanship; below 0: unknown. */
		TFunction<float(int32 Bag)> Workmanship;
		TFunction<void(const FAction&)> Send;
		/** Has the server answered the action sent last? */
		TFunction<EAnswer(const FAction&)> Poll;
		// Recharge Equipment.
		/** An item's mana as the client has it. */
		TFunction<FMana(int32 Item)> Mana;
		/** A quiet appraisal: no window opens and nothing prints. */
		TFunction<void(int32 Item)> Appraise;
		/** An attack is charging, sent, repeating or running. */
		TFunction<bool()> Attacking;
		/** A notice at the top of the screen. */
		TFunction<void(const FString&)> Notice;
		// Automatically Buy Spell Components.
		FVendorEnv Vendor;
	};
	/** How often the question was put (tests and the log). */
	int32 NumBuyQuestions();
	/**
	 * A quiet appraisal of an item was asked (Recharge Equipment's, or the console's): its reply opens no examine window. The own
	 * examine window hears every reply of the session, so it asks TakeQuietReply first: true once for a reply to a quiet appraisal
	 * asked less than ReplySeconds ago (the reply is then not shown).
	 */
	void MarkQuiet(int32 Item, double Now);
	bool TakeQuietReply(int32 Item, double Now);
	/** The server's reply to an appraisal came (the game's listener, or a test). */
	void OnAppraisalReply(int32 Item, double Now);
	/** Recharge Equipment's use has had no answer for HourglassSeconds: the cursor shows the hourglass until it comes. */
	bool ShowsHourglass(double Now);
	void SetEnv(const FEnv& Env);
	/** A test's calls; null puts the game's back. Both reset the driver. */
	void SetEnvForTests(const FEnv* Env);
	FEnv MakeGameEnv(TFunction<class UACEClientSubsystem*()> ClientSource);

	/** The toggles, kept per character with the open packs (off at first). */
	bool IsOn(PersonalUIBackpack::EAuto Which);
	void SetOn(PersonalUIBackpack::EAuto Which, bool bOn);

	/**
	 * Called every frame by the Backpack's tick. With no toggle on it does nothing. With one on it looks at the packs at most every
	 * LookSeconds, asks the idle rule, and sends one action; while an action waits it asks for its answer (at most every PollSeconds).
	 */
	void Tick(double Now);
	inline constexpr double PollSeconds = 0.1;
	void Reset();
	/** For tests and the log: looks made, actions sent, and what the last look waited for. */
	int32 NumLooks();
	int32 NumActions();
	EWait LastWait();
	const FAction& LastAction();
}
