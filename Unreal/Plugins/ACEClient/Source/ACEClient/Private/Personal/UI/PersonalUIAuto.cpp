#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"

namespace PersonalUIAuto
{
EWait WaitFor(const FBusy& Busy)
{
	if (!Busy.bInWorld)
	{
		return EWait::NotInWorld;
	}
	if (Busy.bDragging)
	{
		return EWait::Drag;
	}
	if (Busy.bUsePending)
	{
		return EWait::UsePending;
	}
	if (Busy.bSeries)
	{
		return EWait::Series;
	}
	if (Busy.bVendorOpen)
	{
		return EWait::Vendor;
	}
	if (Busy.bTradeOpen)
	{
		return EWait::Trade;
	}
	if (Busy.bSalvageOpen)
	{
		return EWait::Salvage;
	}
	if (Busy.bSplitOpen)
	{
		return EWait::Split;
	}
	if (Busy.bRecovery)
	{
		return EWait::Recovery;
	}
	return EWait::None;
}

const TCHAR* WaitName(EWait Wait)
{
	switch (Wait)
	{
	case EWait::None: return TEXT("none");
	case EWait::NotInWorld: return TEXT("not in the world");
	case EWait::Drag: return TEXT("an item is dragged");
	case EWait::UsePending: return TEXT("a use is pending");
	case EWait::Series: return TEXT("a series runs");
	case EWait::Vendor: return TEXT("the vendor window is open");
	case EWait::Trade: return TEXT("the trade window is open");
	case EWait::Salvage: return TEXT("the salvage window is open");
	case EWait::Split: return TEXT("the split box is open");
	case EWait::Recovery: return TEXT("a recovery function acts");
	case EWait::Answer: return TEXT("the last action has no answer yet");
	case EWait::Pause: return TEXT("less than half a second since the last action");
	}
	return TEXT("");
}

EWait FPacer::Ask(const FBusy& Busy, double Now) const
{
	const EWait Wait = WaitFor(Busy);
	if (Wait != EWait::None)
	{
		return Wait;
	}
	if (bAwaiting)
	{
		return EWait::Answer;
	}
	return Now - SentAt < LookSeconds ? EWait::Pause : EWait::None;
}

void FPacer::Sent(TConstArrayView<int32> InItems, double Now, double InLimit)
{
	bAwaiting = true;
	SentAt = Now;
	Limit = InLimit;
	Items = TArray<int32>(InItems);
}

void FPacer::Answered(EAnswer Answer, double Now)
{
	if (!bAwaiting || Answer == EAnswer::Pending)
	{
		return;
	}
	bAwaiting = false;
	if (Answer == EAnswer::Refused)
	{
		for (const int32 Item : Items)
		{
			Refused.Add(Item, Now + RefusedSeconds);
		}
	}
}

bool FPacer::IsRefused(int32 Item, double Now) const
{
	const double* Until = Refused.Find(Item);
	return Until && Now < *Until;
}

bool FPacer::MayTouch(const FPersonalUIBackpackSnapshot& Snapshot, const PersonalUIBackpack::FOpenPacks& State, int32 Item, double Now) const
{
	const PersonalUIBackpack::FItemPlace Place = PersonalUIBackpack::FindItem(Snapshot, Item);
	// IsProtected covers a worn item, a marked one and one in a protected pack.
	return Place.IsValid() && !Place.IsWorn() && !PersonalUIBackpack::IsProtected(Snapshot, State, Item) && !IsRefused(Item, Now);
}

void FPacer::Reset()
{
	*this = FPacer();
}

// ---------------------------------------------------------------------------------------------------------------------------
// Auto Combine

/** The packs in the order a taking stack is chosen: the side packs as the packs column has them, then the main pack. */
static TArray<const FPersonalUIBackpackPack*> PacksInTakingOrder(const FPersonalUIBackpackSnapshot& Snapshot)
{
	TArray<const FPersonalUIBackpackPack*> Out;
	for (const bool bMain : {false, true})
	{
		for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
		{
			if (!Pack.bFocus && Pack.bMain == bMain)
			{
				Out.Add(&Pack);
			}
		}
	}
	return Out;
}

FJoin PlanJoin(const FPersonalUIBackpackSnapshot& Snapshot, FMayTouch MayTouch)
{
	// The first partial stack of each item, in the taking order: it takes the next one found.
	TMap<int32, int32> First;
	for (const FPersonalUIBackpackPack* Pack : PacksInTakingOrder(Snapshot))
	{
		for (const FPersonalUIBackpackItem& Item : Pack->Items)
		{
			if (Item.Guid == 0 || Item.WeenieClass == 0 || Item.MaxStack <= 1 || FMath::Max(1, Item.Count) >= Item.MaxStack || Item.bOffered
				|| PersonalUIBackpack::IsSalvage(Item) || !MayTouch(Item.Guid))
			{
				continue;
			}
			if (const int32* Target = First.Find(Item.WeenieClass))
			{
				return {Item.Guid, *Target};
			}
			First.Add(Item.WeenieClass, Item.Guid);
		}
	}
	return FJoin();
}

int32 WorkNumber(float Workmanship)
{
	return Workmanship < 0.f ? -1 : FMath::RoundToInt(Workmanship);
}

FCombine PlanSalvage(const FPersonalUIBackpackSnapshot& Snapshot, FMayTouch MayTouch, TFunctionRef<float(int32 Bag)> Workmanship)
{
	FCombine Out;
	// The Ust is the tool, not an item acted on: one in a protected pack serves too.
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		for (const FPersonalUIBackpackItem& Item : Pack.Items)
		{
			if (Out.Tool == 0 && Item.Guid != 0 && Item.WeenieClass == UstWeenieClass)
			{
				Out.Tool = Item.Guid;
			}
		}
	}
	if (Out.Tool == 0)
	{
		return FCombine();
	}
	// The first partial bag of each material and workmanship number, in the taking order, takes the next one found.
	TMap<TPair<int32, int32>, int32> First;
	for (const FPersonalUIBackpackPack* Pack : PacksInTakingOrder(Snapshot))
	{
		for (const FPersonalUIBackpackItem& Item : Pack->Items)
		{
			if (Item.Guid == 0 || !PersonalUIBackpack::IsSalvage(Item) || Item.Structure <= 0 || Item.Structure >= FullUnits || Item.bOffered || !MayTouch(Item.Guid))
			{
				continue;
			}
			const int32 Work = WorkNumber(Workmanship(Item.Guid));
			if (Work < 0)
			{
				continue;
			}
			const TPair<int32, int32> Key(Item.MaterialType, Work);
			if (const int32* Other = First.Find(Key))
			{
				Out.First = *Other;
				Out.Second = Item.Guid;
				return Out;
			}
			First.Add(Key, Item.Guid);
		}
	}
	return FCombine();
}

// ---------------------------------------------------------------------------------------------------------------------------
// Recharge Equipment

bool IsLow(const FMana& Item)
{
	// Under 20%: five times the mana is less than the most it holds.
	return Item.Max > 0 && Item.Mana >= 0 && int64(Item.Mana) * 5 < int64(Item.Max);
}

FRechargePlan PlanRecharge(TConstArrayView<FMana> Worn, TConstArrayView<FMana> Stones, bool bAttacking)
{
	bool bLow = false;
	for (const FMana& Item : Worn)
	{
		if (Item.IsUnknown())
		{
			return {ERecharge::Appraise, Item.Guid};
		}
		bLow |= IsLow(Item);
	}
	if (!bLow)
	{
		return FRechargePlan();
	}
	if (bAttacking)
	{
		return {ERecharge::Attacking, 0};
	}
	const FMana* Least = nullptr;
	for (const FMana& Stone : Stones)
	{
		if (Stone.IsUnknown())
		{
			return {ERecharge::Appraise, Stone.Guid};
		}
		if (Stone.Mana > 0 && (!Least || Stone.Mana < Least->Mana))
		{
			Least = &Stone;
		}
	}
	return Least ? FRechargePlan{ERecharge::Use, Least->Guid} : FRechargePlan{ERecharge::NoStone, 0};
}

void FManaWatch::Refresh()
{
	AskedAt.Reset();
	RepliedAt.Reset();
}

void FManaWatch::MarkStale(double Now)
{
	StaleSince = Now;
}

void FManaWatch::Asked(int32 Item, double Now)
{
	AskedAt.Add(Item, Now);
}

void FManaWatch::Replied(int32 Item, double Now)
{
	if (AskedAt.Contains(Item))
	{
		RepliedAt.Add(Item, Now);
	}
}

bool FManaWatch::IsWaiting(int32 Item, double Now) const
{
	const double* Asked = AskedAt.Find(Item);
	const double* Reply = RepliedAt.Find(Item);
	return Asked && !(Reply && *Reply >= *Asked) && Now - *Asked < ReplySeconds;
}

bool FManaWatch::GaveUp(int32 Item, double Now) const
{
	const double* Asked = AskedAt.Find(Item);
	const double* Reply = RepliedAt.Find(Item);
	return Asked && !(Reply && *Reply >= *Asked) && Now - *Asked >= ReplySeconds;
}

bool FManaWatch::IsDue(const FMana& Item, double Now) const
{
	if (IsWaiting(Item.Guid, Now))
	{
		return false;
	}
	const double* Asked = AskedAt.Find(Item.Guid);
	if (!Asked)
	{
		return true;
	}
	return Item.HoldsMana() && (Now - *Asked >= ManaAskSeconds || *Asked < StaleSince);
}

bool FManaWatch::Blocks(const FMana& Item, double Now) const
{
	const double* Asked = AskedAt.Find(Item.Guid);
	const double* Reply = RepliedAt.Find(Item.Guid);
	if (Item.IsUnknown())
	{
		// Not asked yet, or asked and neither answered nor given up.
		return !Asked || (!(Reply && *Reply >= *Asked) && Now - *Asked < ReplySeconds);
	}
	if (!Item.HoldsMana() || (Reply && *Reply >= StaleSince))
	{
		return false;
	}
	// Older than the last use: until it was asked again and that was answered or given up.
	return !Asked || *Asked < StaleSince || Now - *Asked < ReplySeconds;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Automatically Buy Spell Components

TArray<FBuy> PlanBuys(TConstArrayView<FPersonalUIComponent> Rows, TFunctionRef<int32(int32 Wcid)> StockOf)
{
	TArray<FBuy> Out;
	for (const FPersonalUIComponent& Row : Rows)
	{
		if (Row.Wcid == 0 || Row.Keep <= 0 || Row.Keep <= Row.Held)
		{
			continue;
		}
		if (const int32 Stock = StockOf(Row.Wcid))
		{
			Out.Add({Row.Wcid, Stock, Row.Keep - FMath::Max(0, Row.Held)});
		}
	}
	return Out;
}

TArray<PersonalUIBackpack::FStep> BuySteps(TConstArrayView<FBuy> Buys, int32 Vendor, TFunctionRef<int32(int32 Stock)> LimitOf)
{
	TArray<PersonalUIBackpack::FStep> Out;
	for (const FBuy& Buy : Buys)
	{
		const int32 Limit = LimitOf(Buy.Stock);
		for (int32 Left = Buy.Amount; Left > 0;)
		{
			PersonalUIBackpack::FStep Step;
			Step.Kind = PersonalUIBackpack::EStepKind::Buy;
			Step.Item = Buy.Stock;
			Step.Target = Vendor;
			Step.Placement = Buy.Wcid;
			Step.Amount = Limit >= 1 ? FMath::Min(Left, Limit) : Left;
			Left -= Step.Amount;
			Out.Add(Step);
		}
	}
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The driver

namespace
{
	struct FDriver
	{
		FEnv GameEnv;
		TOptional<FEnv> TestEnv;
		FPacer Pacer;
		FAction Action;
		double NextLook = 0.0;
		double NextPoll = 0.0;
		int32 Looks = 0;
		int32 Actions = 0;
		EWait Wait = EWait::None;
		// Recharge Equipment.
		FManaWatch Watch;
		TArray<int32> Worn;
		bool bNoStoneShown = false;
		// Automatically Buy Spell Components.
		/** The vendor whose window was open at the last look, and whether its opening still waits for the question. */
		int32 Vendor = 0;
		bool bVendorNew = false;
		int32 BuyQuestions = 0;
		/** Quiet appraisals whose reply is still to come: the item and when it was asked. */
		TMap<int32, double> Quiet;
		/** The character the state is for (the open packs' key): another one starts with nothing kept from the one before. */
		FString Character;
	};

	FDriver& D()
	{
		static FDriver S;
		return S;
	}

	const FEnv& E()
	{
		const FDriver& S = D();
		return S.TestEnv.IsSet() ? S.TestEnv.GetValue() : S.GameEnv;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Auto %s"), *Text);
	}

	void SendAction(const FAction& Action, TConstArrayView<int32> Items, double Now, double Limit = AnswerSeconds)
	{
		FDriver& S = D();
		S.Action = Action;
		S.Pacer.Sent(Items, Now, Limit);
		++S.Actions;
		if (E().Send)
		{
			E().Send(Action);
		}
	}

	/** Auto Combine's one action of a look: a join, else a pair of salvage bags. True when one was sent. */
	bool ActCombine(const FPersonalUIBackpackSnapshot& Snapshot, double Now)
	{
		FDriver& S = D();
		const PersonalUIBackpack::FOpenPacks& Open = PersonalUIBackpack::OpenPacks();
		const auto MayTouch = [&](int32 Item) { return S.Pacer.MayTouch(Snapshot, Open, Item, Now); };
		if (const FJoin Join = PlanJoin(Snapshot, MayTouch); Join.IsValid())
		{
			Log(FString::Printf(TEXT("Combine: stack 0x%08X joins 0x%08X"), uint32(Join.Source), uint32(Join.Target)));
			SendAction({EActionKind::Join, Join.Source, Join.Target, 0}, {Join.Source, Join.Target}, Now);
			return true;
		}
		const auto Work = [](int32 Bag) { return E().Workmanship ? E().Workmanship(Bag) : -1.f; };
		if (const FCombine Pair = PlanSalvage(Snapshot, MayTouch, Work); Pair.IsValid())
		{
			Log(FString::Printf(TEXT("Combine: salvage 0x%08X and 0x%08X with the Ust 0x%08X"), uint32(Pair.First), uint32(Pair.Second), uint32(Pair.Tool)));
			SendAction({EActionKind::Salvage, Pair.First, Pair.Second, Pair.Tool}, {Pair.First, Pair.Second}, Now);
			return true;
		}
		return false;
	}
}

namespace
{
	/**
	 * Recharge Equipment's part of a look: the quiet appraisals (one a look), then the plan. bMayAct: the idle rule lets an action go.
	 * True when the stone's use was sent.
	 */
	bool ActRecharge(const FPersonalUIBackpackSnapshot& Snapshot, double Now, bool bMayAct)
	{
		FDriver& S = D();
		const FEnv& Env = E();
		if (!Env.Mana)
		{
			return false;
		}
		// What is worn changed: every worn item is asked again.
		TArray<int32> WornNow;
		for (const FPersonalUIBackpackItem& Item : Snapshot.Worn)
		{
			if (Item.Guid != 0)
			{
				WornNow.Add(Item.Guid);
			}
		}
		WornNow.Sort();
		if (WornNow != S.Worn)
		{
			S.Worn = WornNow;
			S.Watch.Refresh();
		}
		const auto Ask = [&](int32 Item)
		{
			S.Watch.Asked(Item, Now);
			MarkQuiet(Item, Now);
			if (Env.Appraise)
			{
				Env.Appraise(Item);
			}
		};
		TArray<FMana> Worn;
		bool bAsked = false;
		bool bBlocked = false;
		for (const int32 Guid : WornNow)
		{
			FMana Item = Env.Mana(Guid);
			Item.Guid = Guid;
			if (!bAsked && S.Watch.IsDue(Item, Now))
			{
				Ask(Guid);
				bAsked = true;
			}
			bBlocked |= S.Watch.Blocks(Item, Now);
			// An item that never answered is taken as holding no mana.
			if (!Item.IsUnknown())
			{
				Worn.Add(Item);
			}
		}
		if (bBlocked)
		{
			return false;
		}
		// The charged stones in the packs (retail's glow marks a charged one), not protected, not offered, not refused lately.
		const PersonalUIBackpack::FOpenPacks& Open = PersonalUIBackpack::OpenPacks();
		TArray<FMana> Stones;
		for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
		{
			for (const FPersonalUIBackpackItem& Item : Pack.Items)
			{
				if (Item.Guid == 0 || (uint32(Item.ItemType) & ManaStoneType) == 0 || (Item.Effects & 1) == 0 || Item.bOffered || !S.Pacer.MayTouch(Snapshot, Open, Item.Guid, Now))
				{
					continue;
				}
				FMana Stone = Env.Mana(Item.Guid);
				Stone.Guid = Item.Guid;
				// A stone that never answered, or holds none after all, is left.
				if ((Stone.IsUnknown() && S.Watch.GaveUp(Item.Guid, Now)) || (!Stone.IsUnknown() && Stone.Mana <= 0))
				{
					continue;
				}
				Stones.Add(Stone);
			}
		}
		if (Stones.Num() > 0)
		{
			// A charged stone is there: the notice may show again later.
			S.bNoStoneShown = false;
		}
		const FRechargePlan Plan = PlanRecharge(Worn, Stones, Env.Attacking && Env.Attacking());
		switch (Plan.What)
		{
		case ERecharge::Appraise:
			if (!bAsked && !S.Watch.IsWaiting(Plan.Item, Now))
			{
				Ask(Plan.Item);
			}
			break;
		case ERecharge::NoStone:
			if (bMayAct && !S.bNoStoneShown)
			{
				S.bNoStoneShown = true;
				Log(TEXT("Recharge: a worn item is under 20% and there is no charged stone"));
				if (Env.Notice)
				{
					Env.Notice(NoStoneLine);
				}
			}
			break;
		case ERecharge::Use:
			if (bMayAct)
			{
				Log(FString::Printf(TEXT("Recharge: stone 0x%08X used on the character"), uint32(Plan.Item)));
				SendAction({EActionKind::Use, Plan.Item, Snapshot.PlayerGuid, 0}, {Plan.Item}, Now, UseAnswerSeconds);
				return true;
			}
			break;
		case ERecharge::Nothing:
		case ERecharge::Attacking:
			break;
		}
		return false;
	}
}

namespace
{
	/**
	 * Automatically Buy Spell Components' part of a look: a vendor window that opened since the last look asks once, when there is a
	 * shortfall it sells; not again until a vendor is opened again.
	 */
	void WatchVendor()
	{
		FDriver& S = D();
		const FVendorEnv& V = E().Vendor;
		if (!V.Open)
		{
			return;
		}
		const int32 Vendor = V.Open();
		if (Vendor != S.Vendor)
		{
			S.Vendor = Vendor;
			S.bVendorNew = Vendor != 0;
		}
		if (!S.bVendorNew || !V.Rows || !V.StockOf || !V.Ask)
		{
			return;
		}
		const auto Shortfalls = [Vendor]
		{
			const FVendorEnv& Now = E().Vendor;
			return Now.Rows && Now.StockOf ? PlanBuys(Now.Rows(), [&Now](int32 Wcid) { return Now.StockOf(Wcid); }) : TArray<FBuy>();
		};
		const TArray<FBuy> Buys = Shortfalls();
		if (Buys.Num() == 0)
		{
			S.bVendorNew = false;
			Log(FString::Printf(TEXT("Buy: vendor 0x%08X opened, no shortfall it sells"), uint32(Vendor)));
			return;
		}
		// On Yes the shortfalls are worked out again, as they are then.
		const bool bAsked = V.Ask([Vendor, Shortfalls]
		{
			const FVendorEnv& Now = E().Vendor;
			if (!Now.Open || Now.Open() != Vendor)
			{
				return TArray<PersonalUIBackpack::FStep>();
			}
			return BuySteps(Shortfalls(), Vendor, [&Now](int32 Stock) { return Now.LimitOf ? Now.LimitOf(Stock) : 0; });
		});
		if (bAsked)
		{
			S.bVendorNew = false;
			++S.BuyQuestions;
			Log(FString::Printf(TEXT("Buy: vendor 0x%08X opened, %d shortfalls, asked"), uint32(Vendor), Buys.Num()));
		}
	}
}

int32 NumBuyQuestions()
{
	return D().BuyQuestions;
}

void SetEnv(const FEnv& Env)
{
	D().GameEnv = Env;
	Reset();
}

void SetEnvForTests(const FEnv* Env)
{
	D().TestEnv = Env ? TOptional<FEnv>(*Env) : TOptional<FEnv>();
	Reset();
}

bool IsOn(PersonalUIBackpack::EAuto Which)
{
	return PersonalUIBackpack::OpenPacks().IsAuto(Which);
}

void SetOn(PersonalUIBackpack::EAuto Which, bool bOn)
{
	if (PersonalUIBackpack::OpenPacks().SetAuto(Which, bOn))
	{
		static const TCHAR* Names[] = {TEXT("Auto Combine"), TEXT("Recharge Equipment"), TEXT("Automatically Buy Spell Components")};
		Log(FString::Printf(TEXT("%s %s"), Names[int32(Which)], bOn ? TEXT("on") : TEXT("off")));
		PersonalUIBackpack::OpenPacks().Save(PersonalUIBackpack::SavePath());
		if (Which == PersonalUIBackpack::EAuto::Recharge && bOn)
		{
			// Turned on: every worn item is appraised.
			D().Watch.Refresh();
		}
		if (Which == PersonalUIBackpack::EAuto::BuyComponents && bOn)
		{
			// Turned on with a vendor window open: that window does not ask; the next one opened does.
			D().Vendor = E().Vendor.Open ? E().Vendor.Open() : 0;
			D().bVendorNew = false;
		}
		// The next look is at once.
		D().NextLook = 0.0;
	}
}

void Tick(double Now)
{
	using PersonalUIBackpack::EAuto;
	FDriver& S = D();
	// The answer to the action sent, whatever the toggles are now.
	if (S.Pacer.IsAwaiting() && Now >= S.NextPoll)
	{
		S.NextPoll = Now + PollSeconds;
		EAnswer Answer = E().Poll ? E().Poll(S.Action) : EAnswer::Done;
		if (Answer == EAnswer::Pending && S.Pacer.HasTimedOut(Now))
		{
			Answer = EAnswer::Refused;
		}
		if (Answer != EAnswer::Pending)
		{
			Log(FString::Printf(TEXT("answer after %.2f s: %s"), Now - S.Pacer.GetSentAt(), Answer == EAnswer::Done ? TEXT("done") : TEXT("refused or none; its items are left for 30 s")));
			S.Pacer.Answered(Answer, Now);
			if (S.Action.Kind == EActionKind::Use && Answer == EAnswer::Done)
			{
				// The worn items' mana as the client has it is old now.
				S.Watch.MarkStale(Now);
			}
		}
	}
	// Twice a second at most; the toggles are read then too, nothing between.
	if (Now < S.NextLook)
	{
		return;
	}
	S.NextLook = Now + LookSeconds;
	// Another character (or none, after a logout): nothing of the one before is kept.
	if (const FString& Who = PersonalUIBackpack::OpenPacks().GetCharacter(); Who != S.Character)
	{
		const FString Next = Who;
		Reset();
		S.Character = Next;
		S.NextLook = Now + LookSeconds;
	}
	const bool bCombine = IsOn(EAuto::Combine);
	const bool bRecharge = IsOn(EAuto::Recharge);
	if (IsOn(EAuto::BuyComponents))
	{
		WatchVendor();
	}
	if (!bCombine && !bRecharge)
	{
		return;
	}
	++S.Looks;
	const EWait Wait = S.Pacer.Ask(E().Busy ? E().Busy() : FBusy(), Now);
	if (Wait != S.Wait)
	{
		S.Wait = Wait;
		if (Wait != EWait::None && Wait != EWait::Answer && Wait != EWait::Pause)
		{
			Log(FString::Printf(TEXT("waiting: %s"), WaitName(Wait)));
		}
	}
	// Recharge Equipment's appraisals go on while the rule waits (they act on nothing); not out of the world.
	if (Wait == EWait::NotInWorld || (Wait != EWait::None && !bRecharge))
	{
		return;
	}
	// The inventory as it is now (the pages show the same read).
	PersonalUIBackpack::ReadIfPossible();
	const FPersonalUIBackpackSnapshot& Snapshot = PersonalUIBackpack::Current();
	if (!Snapshot.bValid)
	{
		return;
	}
	if (Wait == EWait::None && bCombine && ActCombine(Snapshot, Now))
	{
		return;
	}
	if (bRecharge)
	{
		ActRecharge(Snapshot, Now, Wait == EWait::None);
	}
}

void MarkQuiet(int32 Item, double Now)
{
	D().Quiet.Add(Item, Now);
}

bool TakeQuietReply(int32 Item, double Now)
{
	double Asked = 0.0;
	return D().Quiet.RemoveAndCopyValue(Item, Asked) && Now - Asked < ReplySeconds;
}

void OnAppraisalReply(int32 Item, double Now)
{
	D().Watch.Replied(Item, Now);
}

bool ShowsHourglass(double Now)
{
	const FDriver& S = D();
	return S.Action.Kind == EActionKind::Use && S.Pacer.IsAwaiting() && Now - S.Pacer.GetSentAt() >= HourglassSeconds;
}

void Reset()
{
	FDriver& S = D();
	S.Pacer.Reset();
	S.Action = FAction();
	S.NextLook = 0.0;
	S.NextPoll = 0.0;
	S.Looks = 0;
	S.Actions = 0;
	S.Wait = EWait::None;
	S.Watch = FManaWatch();
	S.Worn.Reset();
	S.bNoStoneShown = false;
	S.Vendor = 0;
	S.bVendorNew = false;
	S.BuyQuestions = 0;
	S.Quiet.Reset();
	S.Character.Reset();
}

int32 NumLooks()
{
	return D().Looks;
}

int32 NumActions()
{
	return D().Actions;
}

EWait LastWait()
{
	return D().Wait;
}

const FAction& LastAction()
{
	return D().Action;
}
}
