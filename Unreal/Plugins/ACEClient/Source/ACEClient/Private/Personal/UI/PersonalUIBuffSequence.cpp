// New interface, automation build 3: Buff Sequence (PersonalUIBuffSequence.h).
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "Misc/ScopeExit.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "Engine/GameInstance.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIItemList.h"
#include "Personal/UI/PersonalUIRecovery.h"
#include "Personal/UI/PersonalUIShortcutAuto.h"

namespace PersonalUIBuffSequenceData
{
	using PersonalUIBuffSequence::FSpell;

	/** The sequence that runs. */
	struct FRun
	{
		bool bRunning = false;
		int32 Page = INDEX_NONE;
		int32 Place = INDEX_NONE;
		TArray<int32> Spells;
		int32 Index = 0;
		/** The cast was sent and its answer is waited for. */
		bool bWaiting = false;
		double SentAt = 0.0;
		/** When the spell in progress was first sent (the busy limit). */
		double FirstSentAt = 0.0;
		/** No cast before this (a busy character). */
		double NextAt = 0.0;
		int32 Recasts = 0;
		bool bFizzleHeard = false;
		int32 Cast = 0;
		int32 Passed = 0;
		FString Progress;
		/** Started by Autocast. */
		bool bAuto = false;
		/** Plan 51: the spell sent for the entry in progress (its level then, or an item's SpellDID). */
		int32 SentSpell = 0;
	};

	/** Second changes: a run started from peace mode (step A: any Autocast slot's). */
	struct FPeace
	{
		PersonalUIBuffSequence::EPeace Phase = PersonalUIBuffSequence::EPeace::None;
		int32 Page = INDEX_NONE;
		int32 Place = INDEX_NONE;
		TArray<int32> Spells;
		/** When the pending change of mode was asked, and when the whole thing began (the hub's clock). */
		double SentAt = 0.0;
		double BeganAt = 0.0;
		/** The player changed the mode after this run's change to magic mode: it is left as it is. */
		bool bPlayerChanged = false;
		/** The run ended and the mode is not confirmed yet: since when. */
		double EndedAt = 0.0;
		// Automation build B: a caster for the run.
		/** The mode the run began in (it is taken again at the end). */
		int32 StartMode = 0;
		/** The caster to wield (0: one was held), and whether its wield was sent. */
		int32 Caster = 0;
		bool bWielded = false;
		/** What was held before the wield (the weapon first, then the shield). */
		TArray<PersonalUIBuffSequence::FHeldItem> Held;
		/** Started by Autocast. */
		bool bAuto = false;
		/** The caster held when the run started (another one during the run is the player's change). */
		int32 RunCaster = 0;
		/** The way to the run was stopped (by the player or a limit): it goes back from where it is. */
		bool bAborted = false;
		/** The way back: the item whose wield was sent (0: none), and whether the caster was put in the pack. */
		int32 RestoreSent = 0;
		bool bPutSent = false;
	};

	struct FState
	{
		int32 TestIcon = 0;
		/** The game's icon once it was read (0: not yet, or no data). */
		int32 Icon = 0;
		double NextIconLook = 0.0;
		TFunction<FSpell(int32)> SpellSource;
		/** The spells looked up in the game's data (the table does not change). */
		TMap<int32, FSpell> Spells;
		FRun Run;
		/** The session listened to (its UseDone and chat lines), and the handles. */
		TWeakPtr<FACESession> Heard;
		FDelegateHandle DoneHandle;
		FDelegateHandle ChatHandle;
		/** The running sequence's entry in the Escape order. */
		int32 EscapeId = INDEX_NONE;
		// Autocast.
		TFunction<PersonalUIBuffSequence::FFacts()> FactsSource;
		/** The Autocast slots are counted again at the next look. */
		bool bBookChanged = true;
		bool bAnyAuto = false;
		double NextLook = 0.0;
		int32 Looks = 0;
		bool bGreen = false;
		bool bPeaceCaster = false;
		FPeace Peace;
		int32 PeaceReturns = 0;
		/** Automation build B: the mark of the slot with Autocast (CanRun), and how many times what was held was put back. */
		bool bGreenNow = false;
		int32 Restores = 0;
		/** Held back until (the hub's clock): a slot by page * Places + place, and a spell Autocast just cast. */
		TMap<int32, double> SlotHold;
		TMap<int32, double> SpellHold;
		/** Plan 51: the tests' runs (PersonalUIBuffSequence::SetRunsForTests). */
		TFunction<TArray<int32>(const PersonalUIShortcuts::FSlot&, const PersonalUIShortcutBars::FWorld&)> TestRuns;
		/** The live facts' memory: the fight's last event, the place and health at the look before, the session whose chat is heard. */
		double LastFightAt = -1.e9;
		/** personal.UI.Buffs shift. */
		double TestShift = 0.0;
		/** The wait the log last told of (a line only when it changes). */
		int32 LastWait = -1;
		FVector LastPlace = FVector(MAX_flt);
		int32 LastCell = 0;
		int32 LastHealth = -1;
		TWeakPtr<FACESession> FightHeard;
		FDelegateHandle FightHandle;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	UACEDatSubsystem* Dat()
	{
		UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
		return C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
	}

	void Unlisten()
	{
		FState& S = State();
		if (const TSharedPtr<FACESession> Old = S.Heard.Pin())
		{
			Old->OnUseDone.Remove(S.DoneHandle);
			Old->OnChatMessage.Remove(S.ChatHandle);
		}
		S.Heard.Reset();
		S.DoneHandle.Reset();
		S.ChatHandle.Reset();
	}

	/** The client's session's answers and chat lines, while a sequence runs (tests call Answer and Heard themselves). */
	void Listen()
	{
		FState& S = State();
		UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (S.Heard.Pin() == Session)
		{
			return;
		}
		Unlisten();
		if (Session)
		{
			S.Heard = Session;
			S.DoneHandle = Session->OnUseDone.AddLambda([](uint32 Error) { PersonalUIBuffSequence::Answer(Error, PersonalUIShortcutBars::ClockNow()); });
			S.ChatHandle = Session->OnChatMessage.AddLambda([](const FString& Text, const FString&, int32) { PersonalUIBuffSequence::Heard(Text); });
		}
	}

	int32 SlotKey(int32 Page, int32 Place)
	{
		return Page * PersonalUIShortcuts::Places + Place;
	}

	/**
	 * The live facts, read once per look. The fight: the last attack or harmful spell the character sent at a monster (the creature
	 * watch), the last hit or evaded attack at the character (the session's defender notifications), a spell the character resisted
	 * (its chat line), a harmful enchantment received in the last look, and health lost since the look before.
	 */
	PersonalUIBuffSequence::FFacts LiveFacts()
	{
		using namespace PersonalUIBuffSequence;
		FState& S = State();
		FFacts F;
		UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (!Session)
		{
			return F;
		}
		const double Now = FPlatformTime::Seconds();
		if (S.FightHeard.Pin() != Session)
		{
			if (const TSharedPtr<FACESession> Old = S.FightHeard.Pin())
			{
				Old->OnChatMessage.Remove(S.FightHandle);
			}
			S.FightHeard = Session;
			S.FightHandle = Session->OnChatMessage.AddLambda([](const FString& Text, const FString&, int32) { FightHeard(Text, PersonalUIShortcutBars::ClockNow()); });
			S.LastHealth = -1;
		}
		for (const FACEActiveEnchantment& E : C->GetActiveEnchantments(false))
		{
			if (E.bVitae || E.bCooldown || E.SpellId >= 0x8000 || E.SpellId == 666)
			{
				continue;
			}
			if (!E.bBeneficial)
			{
				// A harmful spell that landed on the character since the look before.
				if (E.ReceivedAt > 0.0 && Now - E.ReceivedAt <= LookSeconds + .5)
				{
					NoteFight(E.ReceivedAt);
				}
				continue;
			}
			FEnchantment B;
			B.Category = E.SpellCategory;
			B.Power = E.PowerLevel;
			// As the effects window: the server's start is an offset at receipt.
			B.Left = E.Duration < 0.f ? -1.0 : FMath::Max(0.0, double(E.Duration) + double(E.StartTime) - (E.ReceivedAt > 0.0 ? FMath::Max(0.0, Now - E.ReceivedAt) : 0.0) - S.TestShift);
			F.Enchantments.Add(B);
		}
		const int32 Health = C->GetPlayerVitalsView().Health;
		if (S.LastHealth > 0 && Health < S.LastHealth)
		{
			NoteFight(Now);
		}
		S.LastHealth = Health;
		F.OwnAttackAt = PersonalCreatureWatch::LastAttackAt() > 0.0 ? PersonalCreatureWatch::LastAttackAt() : -1.e9;
		F.HitAt = Session->GetLastAttackerTimeSeconds() > 0.0 ? Session->GetLastAttackerTimeSeconds() : -1.e9;
		const FACEPosition Position = Session->GetPlayerPosition();
		F.bStill = Position.CellId == S.LastCell && Position.Location.Equals(S.LastPlace, .01);
		S.LastCell = Position.CellId;
		S.LastPlace = Position.Location;
		const UACEUIGameplayBinder* Binder = PersonalUIShortcutBars::Binder();
		FPersonalNewInterface::FRetailSalvage Salvage;
		F.bShopOpen = FPersonalNewInterface::IsVendorOpen(Binder) || FPersonalNewInterface::IsRetailTradeOpen(Binder) || FPersonalNewInterface::ReadRetailSalvage(Binder, Salvage);
		F.bUseUnderWay = Session->IsCursorBusy();
		return F;
	}

	/** Escape stops a run or its way to it, before any window is closed: a small popup of the Escape order, registered once and kept. */
	void RegisterEscape()
	{
		FState& S = State();
		if (S.EscapeId != INDEX_NONE)
		{
			return;
		}
		FPersonalNewInterface::FEscapeWindow Escape;
		Escape.Group = FPersonalNewInterface::EEscapeGroup::SmallPopup;
		Escape.IsOpen = [] { return PersonalUIBuffSequence::IsBusy(); };
		Escape.Close = [] { PersonalUIBuffSequence::Stop(TEXT("Escape"), true); };
		// Under the right-click menu (2000), over the Backpack's drag, series and selection (1000).
		Escape.ZOrder = [] { return 1500; };
		S.EscapeId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape));
	}

	void SetProgress(FRun& R)
	{
		R.Progress = FString::Printf(TEXT("Buffing: %d of %d"), FMath::Min(R.Index + 1, R.Spells.Num()), R.Spells.Num());
	}

	/** The sequence has ended (its end, or a stop). */
	void End(const TCHAR* Why)
	{
		FRun& R = State().Run;
		if (!R.bRunning)
		{
			return;
		}
		R.bRunning = false;
		R.bWaiting = false;
		R.Progress.Empty();
		Unlisten();

		PersonalUIBackpack::SetOtherProgress(nullptr);
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff ended (%s): %d cast, %d passed over, of %d"), Why, R.Cast, R.Passed, R.Spells.Num()));
		PersonalUIShortcutBars::Redraw();
	}

	/** The spell in progress is done (cast, or passed over): the next one, or the end. */
	void Next(bool bCast, const TCHAR* Why)
	{
		FRun& R = State().Run;
		const int32 Entry = R.Spells.IsValidIndex(R.Index) ? R.Spells[R.Index] : 0;
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: %s %s (%s), %d of %d"), PersonalUIBuffSequence::IsItemEntry(Entry)
			? *FString::Printf(TEXT("item 0x%08X (spell %d)"), uint32(Entry), R.SentSpell) : *FString::Printf(TEXT("spell %d"), R.SentSpell ? R.SentSpell : Entry),
			bCast ? TEXT("cast") : TEXT("passed over"), Why, R.Index + 1, R.Spells.Num()));
		(bCast ? R.Cast : R.Passed) += 1;
		// Autocast: a spell it cast is not looked at again for a while (the buff's update may trail the answer).
		// Automation build 3 changes: an item spell the sequence cast is tracked from here (by hand or by Autocast). Plan 51: the spell
		// sent (the level then, or the item's spell).
		if (bCast && R.SentSpell)
		{
			if (const FSpell Facts = PersonalUIBuffSequence::SpellOf(R.SentSpell); Facts.IsArmorBuff())
			{
				PersonalUIShortcutBars::NoteItemCast(R.SentSpell, Facts.Duration);
			}
		}
		if (bCast && R.bAuto && Entry)
		{
			State().SpellHold.Add(PersonalUIBuffSequence::HoldKey(Entry), PersonalUIShortcutBars::ClockNow() + PersonalUIBuffSequence::HoldSeconds);
		}
		R.SentSpell = 0;
		++R.Index;
		R.Recasts = 0;
		R.FirstSentAt = 0.0;
		R.NextAt = 0.0;
		R.bFizzleHeard = false;
		if (R.Index >= R.Spells.Num())
		{
			// Autocast: a run of its own that came to its end and could cast none of its spells is not tried again for a while.
			if (R.bAuto && R.Cast == 0)
			{
				State().SlotHold.Add(SlotKey(R.Page, R.Place), PersonalUIShortcutBars::ClockNow() + PersonalUIBuffSequence::HoldSeconds);
			}
			End(TEXT("its end"));
			return;
		}
		SetProgress(R);
	}
}

namespace PersonalUIBuffSequence
{
using namespace PersonalUIBuffSequenceData;

int32 IconId()
{
	FState& S = State();
	if (S.TestIcon)
	{
		return S.TestIcon;
	}
	// Asked again at most once a second while the game's data is not there (a slot asks with every paint).
	if (const double Now = FPlatformTime::Seconds(); !S.Icon && Now >= S.NextIconLook)
	{
		S.NextIconLook = Now + 1.0;
		FString SkillName;
		uint32 Icon = 0;
		if (UACEDatSubsystem* D = Dat(); D && D->TryGetSkillInfo(uint32(IconSkill), SkillName, Icon))
		{
			S.Icon = int32(Icon);
		}
	}
	return S.Icon;
}

void SetIconForTests(int32 Icon)
{
	State().TestIcon = Icon;
}

FSpell SpellOf(int32 SpellId)
{
	FState& S = State();
	if (S.SpellSource)
	{
		return S.SpellSource(SpellId);
	}
	if (const FSpell* Known = S.Spells.Find(SpellId))
	{
		return *Known;
	}
	UACEDatSubsystem* D = Dat();
	if (!D || SpellId <= 0)
	{
		return FSpell();
	}
	return S.Spells.Add(SpellId, SpellFrom(D, SpellId));
}

FSpell SpellFrom(UACEDatSubsystem* D, int32 SpellId)
{
	FSpell Out;
	uint32 School = 0, Power = 0, Category = 0, Flags = 0;
	double Duration = 0.0;
	if (D && SpellId > 0 && D->TryGetPluginSpellInfo(uint32(SpellId), School, Power, Category, Flags, Duration))
	{
		Out.bFound = true;
		Out.School = int32(School);
		Out.Category = int32(Category);
		Out.Power = int32(Power);
		Out.Flags = Flags;
		Out.Duration = Duration;
	}
	return Out;
}

void SetSpellSourceForTests(TFunction<FSpell(int32 SpellId)> Source)
{
	State().SpellSource = MoveTemp(Source);
}

bool IsSelfBuff(int32 SpellId)
{
	return SpellOf(SpellId).IsSelfBuff();
}

// --- Plan 51: the run's list ------------------------------------------------------------------------------------------------------

PersonalUIAutoBuffPlan::FCharacter CharacterOf(const PersonalUIShortcutBars::FWorld& W)
{
	using PersonalUIAutoBuffPlan::EHeld;
	// The auras follow the item held now: a caster, else a melee or missile weapon (a thrown weapon too), else none.
	const FACEWorldObject* Weapon = W.HeldCaster ? nullptr : PersonalUIShortcutAuto::WornWeapon(W);
	const EHeld Held = W.HeldCaster ? EHeld::Caster : Weapon ? EHeld::Weapon : EHeld::None;
	return PersonalUIAutoBuffPlan::ReadCharacter(W.KnownSpells, Held);
}

TArray<int32> RunList(const FSlot& Slot, const PersonalUIShortcutBars::FWorld& W)
{
	if (State().TestRuns)
	{
		return State().TestRuns(Slot, W);
	}
	namespace P = PersonalUIAutoBuffPlan;
	const P::FCharacter C = CharacterOf(W);
	TArray<int32> Out;
	TArray<P::FFamily> Planned;
	for (const P::FFamily& F : P::Families(C))
	{
		if (const int32 Spell = P::LevelFor(F, C))
		{
			Out.Add(Spell);
			Planned.Add(P::FamilyOf(Spell));
		}
	}
	// Additional Spells and Items, in the list's order: a spell the planner casts already is cast once; an item once.
	for (const PersonalUIShortcuts::FListItem& A : Slot.Added)
	{
		if (A.IsSpell())
		{
			const P::FFamily F = P::FamilyOf(A.Spell);
			const int32 Spell = F.Category && !Planned.Contains(F) ? P::LevelFor(F, C, true) : 0;
			if (Spell)
			{
				Out.Add(Spell);
				Planned.Add(F);
			}
		}
		else if (A.Guid && !Out.Contains(A.Guid))
		{
			Out.Add(A.Guid);
		}
	}
	return Out;
}

int32 SpellNow(int32 Entry, const PersonalUIShortcutBars::FWorld& W)
{
	if (Entry <= 0)
	{
		return 0;
	}
	if (State().TestRuns)
	{
		return Entry;
	}
	namespace P = PersonalUIAutoBuffPlan;
	// Any known level of the family will do: the one whose power fits the skill now (the spells cast before may have raised it). A
	// lasting entry takes only lasting levels (Healing Mastery's family shares its category with Heal Self); a short one is an added
	// spell, taken as it is.
	const FSpell Facts = SpellOf(Entry);
	const bool bLasting = Facts.Duration < 0.0 || Facts.Duration >= 300.0;
	return P::LevelFor(P::FamilyOf(Entry), CharacterOf(W), !bLasting);
}

bool CanAddSpell(int32 Spell, const TArray<int32>& Known)
{
	return Spell > 0 && Known.Contains(Spell) && SpellOf(Spell).IsCast();
}

bool CanAddItem(const FACEWorldObject& Item)
{
	// A usable item that carries a spell (a gem, for example): its use casts it.
	return Item.SpellDID > 0 && ACEItemUseable::IsSourceUsable(Item.ItemUseable) && (Item.ItemType & ACEItemType::Caster) == 0;
}

void SetRunsForTests(TFunction<TArray<int32>(const FSlot& Slot, const PersonalUIShortcutBars::FWorld& World)> Runs)
{
	State().TestRuns = MoveTemp(Runs);
}

int32 HoldKey(int32 Entry)
{
	return IsItemEntry(Entry) ? Entry : SpellOf(Entry).Category;
}

bool IsRunning()
{
	return State().Run.bRunning;
}

int32 RunPage()
{
	// Automation build B: the way to the run shows on its slot and stops as the run does.
	const FRun& R = State().Run;
	return R.bRunning ? R.Page : IsPreparing() ? State().Peace.Page : INDEX_NONE;
}

int32 RunPlace()
{
	const FRun& R = State().Run;
	return R.bRunning ? R.Place : IsPreparing() ? State().Peace.Place : INDEX_NONE;
}

FString ProgressText()
{
	const FRun& R = State().Run;
	return R.bRunning ? R.Progress : FString();
}

int32 NumCast()
{
	return State().Run.Cast;
}

int32 NumPassed()
{
	return State().Run.Passed;
}

bool Start(int32 Page, int32 Place, const TArray<int32>& Spells, double Now)
{
	FState& S = State();
	if (S.Run.bRunning || Spells.IsEmpty() || !FBook::IsValid(Page, Place))
	{
		return false;
	}
	S.Run = FRun();
	S.Run.bRunning = true;
	S.Run.Page = Page;
	S.Run.Place = Place;
	S.Run.Spells = Spells;
	S.Run.NextAt = Now;
	SetProgress(S.Run);
	Listen();
	// Escape stops it, before any window is closed: a small popup of the Escape order, open while a sequence runs. Registered with the
	// first sequence and kept (it is only asked when Escape is pressed).
	RegisterEscape();
	// The text at the pointer, at the progress text's place, while the sequence runs.
	PersonalUIBackpack::SetOtherProgress([] { return ProgressText(); });
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff started on page %d, row %d, place %d: %d to cast or use"), Page + 1, PersonalUIShortcuts::RowOf(Place) + 1,
		PersonalUIShortcuts::ColumnOf(Place) + 1, Spells.Num()));
	PersonalUIShortcutBars::Redraw();
	return true;
}

void Stop(const TCHAR* Why, bool bByPlayer)
{
	const FRun& R = State().Run;
	// Automation build B: a stop on the way to the run: it goes back from where it is (what was held and the mode, AdvanceMode).
	if (!R.bRunning && IsPreparing())
	{
		FPeace& P = State().Peace;
		if (bByPlayer)
		{
			State().SlotHold.Add(SlotKey(P.Page, P.Place), PersonalUIShortcutBars::ClockNow() + HoldSeconds);
		}
		P.bAborted = true;
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: the way to the run stopped (%s): going back"), Why));
		PersonalUIShortcutBars::Redraw();
		return;
	}
	if (R.bRunning && bByPlayer)
	{
		// A stop by the player holds the slot's Autocast back, so it does not start again at once.
		State().SlotHold.Add(SlotKey(R.Page, R.Place), PersonalUIShortcutBars::ClockNow() + HoldSeconds);
	}
	End(Why);
}

void SetFactsSourceForTests(TFunction<FFacts()> Source)
{
	State().FactsSource = MoveTemp(Source);
}

void NoteFight(double At)
{
	FState& S = State();
	S.LastFightAt = FMath::Max(S.LastFightAt, At);
}

void FightHeard(const FString& Text, double Now)
{
	if (Text.StartsWith(TEXT("You resist the spell cast by "), ESearchCase::CaseSensitive))
	{
		NoteFight(Now);
	}
}

double LastFightAt(const FFacts& Facts)
{
	return FMath::Max3(Facts.OwnAttackAt, Facts.HitAt, State().LastFightAt);
}

double LastFightNow()
{
	if (State().FactsSource)
	{
		return LastFightAt(State().FactsSource());
	}
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
	const double Own = PersonalCreatureWatch::LastAttackAt() > 0.0 ? PersonalCreatureWatch::LastAttackAt() : -1.e9;
	const double Hit = Session && Session->GetLastAttackerTimeSeconds() > 0.0 ? Session->GetLastAttackerTimeSeconds() : -1.e9;
	return FMath::Max3(Own, Hit, State().LastFightAt);
}

bool IsWaitingAnswer()
{
	return State().Run.bRunning && State().Run.bWaiting;
}

bool IsGreen(const PersonalUIShortcutBars::FWorld& W)
{
	return W.bInWorld && W.ConfirmedMode == int32(ACECombatMode::Magic) && W.HeldCaster != 0;
}

bool IsPeaceCaster(const PersonalUIShortcutBars::FWorld& W)
{
	return W.bInWorld && W.ConfirmedMode == int32(ACECombatMode::NonCombat) && W.HeldCaster != 0;
}

void NoteWorld(const FBook& Book, const PersonalUIShortcutBars::FWorld& W)
{
	FState& S = State();
	if (!W.bInWorld)
	{
		S.bGreen = false;
		S.bPeaceCaster = false;
		S.bGreenNow = false;
	}
	else if (StartModeOf(W) != 0)
	{
		S.bGreen = IsGreen(W);
		S.bPeaceCaster = IsPeaceCaster(W);
		// Automation build B: green whenever the run of the slot with Autocast could start by the caster rule.
		const int32 Holder = PersonalUIShortcuts::AutocastHolder(Book, PersonalUIShortcuts::EAutoKind::Buffs);
		S.bGreenNow = Holder != INDEX_NONE && CanRun(Book.Slots[Holder], W);
	}
}

bool IsGreenNow()
{
	return State().bGreenNow;
}

double BuffLeft(const FSpell& Spell, const TArray<FEnchantment>& Enchantments)
{
	double Best = -1.0;
	for (const FEnchantment& E : Enchantments)
	{
		if (E.Category != Spell.Category || E.Power < Spell.Power)
		{
			continue;
		}
		if (E.Left < 0.0)
		{
			return MAX_dbl;
		}
		Best = FMath::Max(Best, E.Left);
	}
	return Best;
}

bool IsDue(const FSpell& Spell, const TArray<FEnchantment>& Enchantments, double Limit)
{
	const double Left = BuffLeft(Spell, Enchantments);
	if (Left < 0.0)
	{
		return true;
	}
	return Left < (Spell.Duration > 0.0 ? FMath::Min(Limit, Spell.Duration * .5) : Limit);
}

double ItemLeft(const FBook& Book, int32 Spell)
{
	const double* Ends = Book.ItemEnds.Find(Spell);
	const double Left = Ends ? *Ends - Book.Played - State().TestShift : -1.0;
	return Left > 0.0 ? Left : -1.0;
}

bool IsItemDue(const FSpell& Spell, double Left, double Limit)
{
	return Left < 0.0 || Left < (Spell.Duration > 0.0 ? FMath::Min(Limit, Spell.Duration * .5) : Limit);
}

int32 EntrySpell(int32 Entry, const PersonalUIShortcutBars::FWorld& W, double Now)
{
	int32 Spell = 0;
	if (IsItemEntry(Entry))
	{
		// Plan 51: an item of Additional Spells and Items: carried, its cooldown not running.
		const FACEWorldObject* Item = PersonalUIShortcutAuto::Find(W, Entry);
		if (!Item || Item->SpellDID <= 0)
		{
			return 0;
		}
		if (const double* End = Item->CooldownId > 0 ? W.Cooldowns.Find(Item->CooldownId) : nullptr; End && *End > Now)
		{
			return 0;
		}
		Spell = Item->SpellDID;
	}
	else
	{
		Spell = SpellNow(Entry, W);
	}
	return Spell && SpellOf(Spell).bFound ? Spell : 0;
}

bool IsEntryDue(const FBook& Book, int32 Entry, const PersonalUIShortcutBars::FWorld& W, const TArray<FEnchantment>& Enchantments, double Limit, double Now)
{
	const int32 Spell = EntrySpell(Entry, W, Now);
	if (!Spell)
	{
		return false;
	}
	const FSpell Read = SpellOf(Spell);
	// Automation build 3 changes: a bane or Impenetrability by the record of its own cast, anything else by the character's enchantments.
	return Read.IsArmorBuff() ? IsItemDue(Read, ItemLeft(Book, Spell), Limit) : IsDue(Read, Enchantments, Limit);
}

TArray<int32> DueList(const FBook& Book, const FSlot& Slot, const PersonalUIShortcutBars::FWorld& W, const FFacts& Facts, double Limit, double Now, bool bHolds)
{
	TArray<int32> Due;
	for (const int32 Entry : RunList(Slot, W))
	{
		const double* Hold = bHolds ? State().SpellHold.Find(HoldKey(Entry)) : nullptr;
		if ((!Hold || Now >= *Hold) && !Due.Contains(Entry) && IsEntryDue(Book, Entry, W, Facts.Enchantments, Limit, Now))
		{
			Due.Add(Entry);
		}
	}
	return Due;
}

TArray<int32> PressList(const FBook& Book, int32 Page, int32 Place, const PersonalUIShortcutBars::FWorld& W, double Now)
{
	const FSlot& Slot = Book.At(Page, Place);
	if (Slot.Kind != PersonalUIShortcuts::EKind::Buffs)
	{
		return {};
	}
	// Auto Buff fixes (gvbz, 2026-12-13): a press casts the whole run, whether or not a buff is on; only Autocast casts what is due.
	TArray<int32> All;
	for (const int32 Entry : RunList(Slot, W))
	{
		if (!All.Contains(Entry) && EntrySpell(Entry, W, Now))
		{
			All.Add(Entry);
		}
	}
	return All;
}

bool IsIdle(const PersonalUIShortcutBars::FWorld& W, const FFacts& Facts, double Now)
{
	return W.bInWorld && IsCastMode(StartModeOf(W)) && Facts.bStill && Now - LastFightAt(Facts) >= IdleFightSeconds;
}

EWait AutoWait(const PersonalUIShortcutBars::FWorld& W, const FFacts& Facts, double Now)
{
	if (!W.bInWorld || W.bDead)
	{
		return EWait::NotInWorld;
	}
	// Automation build B: peace, magic, melee and missile mode are places to cast from (the caster is each slot's, CasterFor; with none
	// the slot is passed over in the look). A change pending waits.
	if (!IsCastMode(StartModeOf(W)))
	{
		return EWait::Red;
	}
	if (Now - LastFightAt(Facts) < FightSeconds)
	{
		return EWait::Fight;
	}
	// Automation build C: the recovery functions come first in the one queue.
	if (IsRunning() || HasModeWork() || PersonalUIShortcutBars::IsMacroRunning() || PersonalUIRecovery::HoldsQueue())
	{
		return EWait::Running;
	}
	if (W.bBusy || Facts.bUseUnderWay)
	{
		return EWait::UseUnderWay;
	}
	if (Facts.bShopOpen)
	{
		return EWait::Shop;
	}
	return EWait::None;
}

void BookChanged()
{
	State().bBookChanged = true;
}

bool AnyAutocast(const FBook& Book)
{
	FState& S = State();
	if (S.bBookChanged)
	{
		S.bBookChanged = false;
		S.bAnyAuto = Book.Slots.ContainsByPredicate([](const FSlot& Slot) { return Slot.Kind == PersonalUIShortcuts::EKind::Buffs && Slot.bAutocast; });
	}
	return S.bAnyAuto;
}

void AutoLook(const FBook& Book, const PersonalUIShortcutBars::FWorld& W, double Now)
{
	FState& S = State();
	// No Autocast slot: nothing is looked at.
	if (!AnyAutocast(Book) || Now < S.NextLook)
	{
		return;
	}
	S.NextLook = Now + LookSeconds;
	++S.Looks;
	// The facts are read with every look, so a fight is seen while Autocast waits for another reason.
	const FFacts Facts = ReadFacts();
	const EWait Wait = AutoWait(W, Facts, Now);
	if (int32(Wait) != S.LastWait)
	{
		// One line when the reason changes, none per look.
		S.LastWait = int32(Wait);
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff Autocast: %s"), Wait == EWait::None ? TEXT("may cast") : *FString::Printf(TEXT("waits (%s)"), WaitName(Wait))));
	}
	if (Wait != EWait::None)
	{
		return;
	}
	const bool bIdleNow = IsIdle(W, Facts, Now);
	// Step A: from peace mode as from magic mode, with the same limits: 5 minutes; 20 minutes only for a slot with Buff While Idle on
	// while the character is idle. Automation build B: from melee and missile mode too, with a caster held or one of the slot's Casting
	// Items carried; the changes of mode and the wield are AdvanceMode's.
	for (int32 I = 0; I < Book.Slots.Num(); ++I)
	{
		const FSlot& Slot = Book.Slots[I];
		if (Slot.Kind != PersonalUIShortcuts::EKind::Buffs || !Slot.bAutocast || !CasterFor(Slot, W))
		{
			continue;
		}
		// Automation build 3 changes: the 20 minute limit while idle only for a slot with Buff While Idle on.
		const double Limit = bIdleNow && Slot.bIdle ? IdleLimitSeconds : LimitSeconds;
		if (const double* Hold = S.SlotHold.Find(I); Hold && Now < *Hold)
		{
			continue;
		}
		const int32 Page = I / PersonalUIShortcuts::Places, Place = I % PersonalUIShortcuts::Places;
		// Plan 51: the run's list (the planner's, then Additional Spells and Items), its due entries not held back.
		const TArray<int32> Due = DueList(Book, Slot, W, Facts, Limit, Now, true);
		if (Due.Num())
		{
			// Kill fix: the run takes every spell due within AheadSeconds more too (the same rule at the longer limit, in the run's order).
			const double Ahead = Limit + AheadSeconds;
			const TArray<int32> Run = DueList(Book, Slot, W, Facts, Ahead, Now, true);
			// In magic mode with a caster held the run starts at once; else the way to it (AdvanceMode) starts it on the server's answers.
			const EBegin Began = Begin(Book, Page, Place, Run, W, true, Now);
			if (Began == EBegin::Started || Began == EBegin::Preparing)
			{
				PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: %s by Autocast (%d due under %.0f min%s, %d taken under %.0f min)"),
					Began == EBegin::Started ? TEXT("started") : TEXT("the way to the run begun"), Due.Num(), Limit / 60.0, Limit > LimitSeconds ? TEXT(", idle") : TEXT(""),
					Run.Num(), Ahead / 60.0));
				return;
			}
		}
	}
}

EPeace PeacePhase()
{
	return State().Peace.Phase;
}

bool HasModeWork()
{
	return State().Peace.Phase != EPeace::None;
}

int32 NumPeaceReturns()
{
	return State().PeaceReturns;
}

void AdvanceMode(const PersonalUIShortcutBars::FWorld& W, double Now)
{
	FState& S = State();
	FPeace& P = S.Peace;
	if (P.Phase == EPeace::None)
	{
		return;
	}
	const int32 Magic = int32(ACECombatMode::Magic), Peace = int32(ACECombatMode::NonCombat);
	const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
	// The first item goes back in the same pass that found peace mode (the way back has no wait of its own before it).
	const EPeace Before = P.Phase;
	ON_SCOPE_EXIT
	{
		if (Before != EPeace::Restore && State().Peace.Phase == EPeace::Restore)
		{
			AdvanceMode(W, Now);
		}
	};
	auto Drop = [&S, &P, Now](const TCHAR* Why, bool bHold)
	{
		if (bHold)
		{
			S.SlotHold.Add(SlotKey(P.Page, P.Place), Now + HoldSeconds);
		}
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: the way to and from the run ended (%s), %.1f s after it began"), Why, Now - P.BeganAt));
		P = FPeace();
		PersonalUIShortcutBars::Redraw();
	};
	if (!W.bInWorld || W.bDead)
	{
		Drop(TEXT("the character is not in the world or dead"), false);
		return;
	}
	if (!E.SetCombatMode)
	{
		Drop(TEXT("the mode cannot be asked"), false);
		return;
	}
	auto AskMode = [&P, &E, Now](int32 Mode, EPeace Next)
	{
		E.SetCombatMode(Mode);
		P.Phase = Next;
		P.SentAt = Now;
		P.EndedAt = 0.0;
	};
	auto SendWield = [&P, &E, Now]
	{
		// The caster through the item use, as the Shortcut Menu's swaps bring in a weapon that is no launcher (it picks the place and stows
		// what is held); the wield at the held place without one.
		if (E.UseItem)
		{
			E.UseItem(P.Caster);
		}
		else if (E.Wield)
		{
			E.Wield(P.Caster, ACEEquipMask::Held);
		}
		P.bWielded = true;
		P.Phase = EPeace::Wield;
		P.SentAt = Now;
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: casting item 0x%08X wielded for the run"), uint32(P.Caster)));
	};
	// In peace mode with the run over (or its way given up): what was held back, then the mode the run began in.
	auto AfterPeace = [&]
	{
		if (P.bWielded)
		{
			P.Phase = EPeace::Restore;
			P.SentAt = Now;
			P.RestoreSent = 0;
			P.bPutSent = false;
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: putting back what was held (%d item(s))"), P.Held.Num()));
			return;
		}
		if (P.StartMode != Peace)
		{
			AskMode(P.StartMode, EPeace::ToMode);
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: mode %d asked again"), P.StartMode));
			return;
		}
		Drop(TEXT("back in peace mode"), false);
	};
	switch (P.Phase)
	{
	case EPeace::PeaceFirst:
		// Automation build B: from melee or missile mode (or magic mode with no caster), peace mode first, as the weapon swaps go.
		if (W.ConfirmedMode == Peace)
		{
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: peace mode confirmed %.1f s after it was asked"), Now - P.SentAt));
			if (P.bAborted)
			{
				AfterPeace();
			}
			else if (P.Caster)
			{
				SendWield();
			}
			else
			{
				AskMode(Magic, EPeace::ToMagic);
			}
		}
		else if (W.ConfirmedMode != 0 && W.ConfirmedMode != P.StartMode)
		{
			Drop(TEXT("the player took another mode"), true);
		}
		else if (Now - P.SentAt > ModeWaitSeconds)
		{
			Drop(TEXT("peace mode was not confirmed"), true);
		}
		break;
	case EPeace::Wield:
		if (W.ConfirmedMode != 0 && W.ConfirmedMode != Peace)
		{
			Drop(TEXT("the player took another mode"), true);
		}
		else if (!W.bSwapPending && W.HeldCaster == P.Caster)
		{
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: casting item held %.1f s after its wield"), Now - P.SentAt));
			if (P.bAborted)
			{
				AfterPeace();
			}
			else
			{
				AskMode(Magic, EPeace::ToMagic);
			}
		}
		else if (Now - P.SentAt > WieldWaitSeconds)
		{
			// Not held in time: given up, what was held goes back.
			S.SlotHold.Add(SlotKey(P.Page, P.Place), Now + HoldSeconds);
			P.bAborted = true;
			PersonalUIShortcutBars::Log(TEXT("Auto Buff: the casting item's wield did not end in time: going back"));
			AfterPeace();
		}
		break;
	case EPeace::ToMagic:
		if (W.ConfirmedMode == Magic)
		{
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: magic mode confirmed %.1f s after it was asked"), Now - P.SentAt));
			// The run, as any run. If it cannot start (the caster is gone, another one runs) or the way was stopped, the way back at once.
			if (!P.bAborted && W.HeldCaster != 0 && Start(P.Page, P.Place, P.Spells, Now))
			{
				S.Run.bAuto = P.bAuto;
				P.RunCaster = W.HeldCaster;
			}
			P.Phase = EPeace::Running;
		}
		else if (W.ConfirmedMode != 0 && W.ConfirmedMode != Peace)
		{
			Drop(TEXT("the player took another mode"), true);
		}
		else if (Now - P.SentAt > ModeWaitSeconds)
		{
			if (P.bWielded)
			{
				// A caster was wielded: it goes back.
				S.SlotHold.Add(SlotKey(P.Page, P.Place), Now + HoldSeconds);
				P.bAborted = true;
				PersonalUIShortcutBars::Log(TEXT("Auto Buff: magic mode was not confirmed: going back"));
				AfterPeace();
			}
			else
			{
				Drop(TEXT("magic mode was not confirmed"), true);
			}
		}
		break;
	case EPeace::Running:
		// A mode other than magic since this run's change: the player's (the client's own mode changes at once with a request). Automation
		// build B: another caster held, or none, is the player's change too.
		if ((W.ConfirmedMode != 0 && W.ConfirmedMode != Magic) || (W.Mode != 0 && W.Mode != Magic) || (P.RunCaster && !W.bSwapPending && W.HeldCaster != P.RunCaster))
		{
			P.bPlayerChanged = true;
		}
		if (S.Run.bRunning)
		{
			break;
		}
		if (P.bPlayerChanged)
		{
			Drop(TEXT("the player changed the mode or what is held: left as it is"), false);
		}
		else if (W.ConfirmedMode == Magic)
		{
			AskMode(Peace, EPeace::ToPeace);
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: the run ended (%d cast, %d passed over): peace mode asked"), S.Run.Cast, S.Run.Passed));
		}
		else
		{
			// A change still pending: its answer is waited for.
			P.EndedAt = P.EndedAt > 0.0 ? P.EndedAt : Now;
			if (Now - P.EndedAt > ModeWaitSeconds)
			{
				Drop(TEXT("the mode was not confirmed after the run"), false);
			}
		}
		break;
	case EPeace::ToPeace:
		if (W.ConfirmedMode == Peace)
		{
			++S.PeaceReturns;
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: peace mode confirmed %.1f s after it was asked"), Now - P.SentAt));
			AfterPeace();
		}
		else if (W.ConfirmedMode != 0 && W.ConfirmedMode != Magic)
		{
			Drop(TEXT("the player took another mode"), false);
		}
		else if (Now - P.SentAt > ModeWaitSeconds)
		{
			Drop(TEXT("peace mode was not confirmed"), false);
		}
		break;
	case EPeace::Restore:
	{
		// Automation build B: in peace mode, one item at a time, each after the server's answer: the weapon, then the shield; then a
		// caster that took an empty hand back into the pack. Worn ammunition is never touched.
		if (W.ConfirmedMode != 0 && W.ConfirmedMode != Peace)
		{
			Drop(TEXT("the player took another mode while what was held was put back"), false);
			break;
		}
		if (W.bSwapPending || W.ConfirmedMode == 0)
		{
			if (Now - P.SentAt > WieldWaitSeconds)
			{
				Drop(TEXT("a wield did not end in time while what was held was put back"), false);
			}
			break;
		}
		const auto Worn = [&W](int32 Guid)
		{
			const FACEWorldObject* O = PersonalUIShortcutAuto::Find(W, Guid);
			return O && PersonalUIShortcutAuto::IsWielded(*O, W.Player);
		};
		bool bWaiting = false;
		for (const FHeldItem& H : P.Held)
		{
			if (!PersonalUIShortcutAuto::Find(W, H.Guid) || Worn(H.Guid))
			{
				// Gone (not carried any more), or back already.
				continue;
			}
			if (P.RestoreSent == H.Guid)
			{
				// Sent and not worn yet: waited for, up to the limit; then the next.
				if (Now - P.SentAt <= WieldWaitSeconds)
				{
					bWaiting = true;
					break;
				}
				PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: 0x%08X was not worn again in time: passed over"), uint32(H.Guid)));
				continue;
			}
			const FACEWorldObject* O = PersonalUIShortcutAuto::Find(W, H.Guid);
			// A launcher at its place (as the swaps wield one); any other item through its use, which stows the caster.
			if (O && PersonalUIShortcutAuto::IsMissileWeapon(*O) && E.Wield)
			{
				E.Wield(H.Guid, H.Location);
			}
			else if (E.UseItem)
			{
				E.UseItem(H.Guid);
			}
			else if (E.Wield)
			{
				E.Wield(H.Guid, H.Location);
			}
			P.RestoreSent = H.Guid;
			P.SentAt = Now;
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: 0x%08X wielded again (at 0x%08llX)"), uint32(H.Guid), (unsigned long long)H.Location));
			bWaiting = true;
			break;
		}
		if (bWaiting)
		{
			break;
		}
		// The caster still in the hand that held nothing before: into the main pack.
		const bool bCasterWasHeld = P.Held.ContainsByPredicate([&P](const FHeldItem& H) { return H.Guid == P.Caster; });
		if (P.Caster && !bCasterWasHeld && Worn(P.Caster))
		{
			if (!P.bPutSent && E.PutInPack)
			{
				E.PutInPack(P.Caster);
				P.bPutSent = true;
				P.SentAt = Now;
				PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: casting item 0x%08X put back in the pack"), uint32(P.Caster)));
				break;
			}
			if (P.bPutSent && Now - P.SentAt <= WieldWaitSeconds)
			{
				break;
			}
		}
		++S.Restores;
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: what was held is back, %.1f s after the way began"), Now - P.BeganAt));
		P.bWielded = false;
		AfterPeace();
		break;
	}
	case EPeace::ToMode:
		if (W.ConfirmedMode == P.StartMode)
		{
			Drop(*FString::Printf(TEXT("back in mode %d"), P.StartMode), false);
		}
		else if (W.ConfirmedMode != 0 && W.ConfirmedMode != Peace)
		{
			Drop(TEXT("the player took another mode"), false);
		}
		else if (Now - P.SentAt > ModeWaitSeconds)
		{
			Drop(TEXT("the mode was not confirmed"), false);
		}
		break;
	default:
		break;
	}
}

// --- Automation build B: a caster for a run ---------------------------------------------------------------------------------------

int32 StartModeOf(const PersonalUIShortcutBars::FWorld& W)
{
	if (W.ConfirmedMode != 0)
	{
		return W.ConfirmedMode;
	}
	return PersonalUIShortcutAuto::InPeace(W) ? int32(ACECombatMode::NonCombat) : 0;
}

bool IsCastMode(int32 Mode)
{
	return Mode == int32(ACECombatMode::NonCombat) || Mode == int32(ACECombatMode::Magic) || Mode == int32(ACECombatMode::Melee) || Mode == int32(ACECombatMode::Missile);
}

int32 CasterFor(const FSlot& Slot, const PersonalUIShortcutBars::FWorld& W)
{
	if (W.HeldCaster)
	{
		return W.HeldCaster;
	}
	const int32 Index = PersonalUIItemList::FirstCarried(Slot.CastingItems, [&W](int32 Guid) { return PersonalUIShortcutAuto::Find(W, Guid) != nullptr; });
	return Index == INDEX_NONE ? 0 : Slot.CastingItems[Index].Guid;
}

bool CanRun(const FSlot& Slot, const PersonalUIShortcutBars::FWorld& W)
{
	return W.bInWorld && !W.bDead && IsCastMode(StartModeOf(W)) && CasterFor(Slot, W) != 0;
}

TArray<FHeldItem> HeldItemsOf(const PersonalUIShortcutBars::FWorld& W)
{
	TArray<FHeldItem> Weapons, Shields;
	for (const FACEWorldObject& O : W.Inventory)
	{
		if (W.Player != 0 && O.WielderId != 0 && O.WielderId != W.Player)
		{
			continue;
		}
		if ((O.CurrentWieldedLocation & (ACEEquipMask::MeleeWeapon | ACEEquipMask::MissileWeapon | ACEEquipMask::TwoHanded | ACEEquipMask::Held)) != 0)
		{
			Weapons.Add({O.Guid, O.CurrentWieldedLocation});
		}
		else if ((O.CurrentWieldedLocation & ACEEquipMask::Shield) != 0)
		{
			Shields.Add({O.Guid, O.CurrentWieldedLocation});
		}
	}
	Weapons.Append(Shields);
	return Weapons;
}

EBegin Begin(const FBook& Book, int32 Page, int32 Place, const TArray<int32>& Spells, const PersonalUIShortcutBars::FWorld& W, bool bAuto, double Now)
{
	FState& S = State();
	// Automation build C: not while a recovery function's action or caster's way is under way.
	if (Spells.IsEmpty() || IsRunning() || HasModeWork() || !FBook::IsValid(Page, Place) || !W.bInWorld || W.bDead || PersonalUIRecovery::IsBusy())
	{
		return EBegin::Nothing;
	}
	const int32 Mode = StartModeOf(W);
	if (!IsCastMode(Mode))
	{
		return EBegin::Nothing;
	}
	const int32 Caster = CasterFor(Book.At(Page, Place), W);
	if (!Caster)
	{
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff on page %d place %d: no caster held and none of its Casting Items carried"), Page + 1, Place + 1));
		return EBegin::NoCaster;
	}
	const int32 Magic = int32(ACECombatMode::Magic), Peace = int32(ACECombatMode::NonCombat);
	if (Mode == Magic && W.HeldCaster)
	{
		if (!Start(Page, Place, Spells, Now))
		{
			return EBegin::Nothing;
		}
		S.Run.bAuto = bAuto;
		return EBegin::Started;
	}
	const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
	const bool bWield = W.HeldCaster == 0;
	if (!E.SetCombatMode || (bWield && !E.UseItem && !E.Wield))
	{
		return EBegin::Nothing;
	}
	FPeace& P = S.Peace;
	P = FPeace();
	P.Page = Page;
	P.Place = Place;
	P.Spells = Spells;
	P.StartMode = Mode;
	P.bAuto = bAuto;
	P.BeganAt = Now;
	P.SentAt = Now;
	if (bWield)
	{
		P.Caster = Caster;
		P.Held = HeldItemsOf(W);
	}
	FString Held;
	for (const FHeldItem& H : P.Held)
	{
		Held += FString::Printf(TEXT("%s0x%08X"), Held.IsEmpty() ? TEXT("") : TEXT(", "), uint32(H.Guid));
	}
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff on page %d place %d: %s from mode %d, %s; held before: %s"), Page + 1, Place + 1, bAuto ? TEXT("Autocast") : TEXT("a press"),
		Mode, bWield ? *FString::Printf(TEXT("casting item 0x%08X to wield"), uint32(Caster)) : *FString::Printf(TEXT("caster 0x%08X held"), uint32(Caster)),
		Held.IsEmpty() ? TEXT("nothing") : *Held));
	if (Mode != Peace)
	{
		// Melee or missile mode, or magic mode with no caster held: peace mode first.
		E.SetCombatMode(Peace);
		P.Phase = EPeace::PeaceFirst;
	}
	else if (bWield)
	{
		if (E.UseItem)
		{
			E.UseItem(Caster);
		}
		else
		{
			E.Wield(Caster, ACEEquipMask::Held);
		}
		P.bWielded = true;
		P.Phase = EPeace::Wield;
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: casting item 0x%08X wielded for the run"), uint32(Caster)));
	}
	else
	{
		E.SetCombatMode(Magic);
		P.Phase = EPeace::ToMagic;
	}
	RegisterEscape();
	PersonalUIShortcutBars::Redraw();
	return EBegin::Preparing;
}

bool IsPreparing()
{
	const FPeace& P = State().Peace;
	return !P.bAborted && (P.Phase == EPeace::PeaceFirst || P.Phase == EPeace::Wield || P.Phase == EPeace::ToMagic);
}

bool IsBusy()
{
	return IsRunning() || IsPreparing();
}

int32 WieldedCaster()
{
	return State().Peace.bWielded ? State().Peace.Caster : 0;
}

TArray<FHeldItem> HeldBefore()
{
	return State().Peace.Held;
}

int32 NumRestores()
{
	return State().Restores;
}

double HoldLeft(int32 Page, int32 Place, double Now)
{
	const double* Hold = State().SlotHold.Find(SlotKey(Page, Place));
	return Hold ? FMath::Max(0.0, *Hold - Now) : 0.0;
}

int32 NumLooks()
{
	return State().Looks;
}

FFacts ReadFacts()
{
	return State().FactsSource ? State().FactsSource() : LiveFacts();
}

const TCHAR* WaitName(EWait Wait)
{
	switch (Wait)
	{
	case EWait::NotInWorld: return TEXT("not in the world or dead");
	case EWait::Red: return TEXT("not in magic or peace mode with a caster");
	case EWait::Fight: return TEXT("a fight");
	case EWait::Running: return TEXT("a sequence or a macro runs");
	case EWait::UseUnderWay: return TEXT("a cast or a use under way");
	case EWait::Shop: return TEXT("a vendor, trade or salvage window");
	default: return TEXT("nothing");
	}
}

void SetTestShift(double Seconds)
{
	State().TestShift = FMath::Max(0.0, Seconds);
}

double TestShift()
{
	return State().TestShift;
}

FString Describe(const FBook& Book, const PersonalUIShortcutBars::FWorld& W, double Now)
{
	const FState& S = State();
	const FFacts Facts = ReadFacts();
	const double Fight = LastFightAt(Facts);
	FString Out = FString::Printf(TEXT("%s; mark %s; mode %d, caster 0x%08X; wait: %s; %s; last fight %s; %d buffs on the character; shift %.0f s; looks %d"),
		S.Run.bRunning ? *FString::Printf(TEXT("running %s on page %d place %d%s, %d cast, %d passed over"), *S.Run.Progress, S.Run.Page + 1, S.Run.Place + 1, S.Run.bAuto ? TEXT(" (Autocast)") : TEXT(""),
			S.Run.Cast, S.Run.Passed) : *FString::Printf(TEXT("not running (last: %d cast, %d passed over)"), S.Run.Cast, S.Run.Passed),
		IsGreenNow() ? TEXT("green") : TEXT("red"), W.ConfirmedMode, uint32(W.HeldCaster),
		WaitName(AutoWait(W, Facts, Now)),
		IsIdle(W, Facts, Now) ? TEXT("idle") : Facts.bStill ? TEXT("standing still, not idle") : TEXT("moving"),
		Fight < -1.e8 ? TEXT("none") : *FString::Printf(TEXT("%.1f s ago"), Now - Fight), Facts.Enchantments.Num(), S.TestShift, S.Looks);
	static const TCHAR* Phases[] = {TEXT("none"), TEXT("magic mode asked"), TEXT("running"), TEXT("peace mode asked"), TEXT("peace mode asked first"), TEXT("the casting item's wield"),
		TEXT("putting back what was held"), TEXT("the mode asked again")};
	Out += FString::Printf(TEXT("; from peace mode: %s; played %.0f s"), Phases[uint8(S.Peace.Phase)], Book.Played);
	for (int32 I = 0; I < Book.Slots.Num(); ++I)
	{
		const FSlot& Slot = Book.Slots[I];
		if (Slot.Kind != PersonalUIShortcuts::EKind::Buffs)
		{
			continue;
		}
		const int32 Page = I / PersonalUIShortcuts::Places, Place = I % PersonalUIShortcuts::Places;
		// Automation build B: its Casting Items (a carried one marked *) and the caster a run would use.
		FString Items;
		for (const PersonalUIShortcuts::FListItem& Entry : Slot.CastingItems)
		{
			Items += FString::Printf(TEXT("%s0x%08X '%s'%s"), Items.IsEmpty() ? TEXT("") : TEXT(", "), uint32(Entry.Guid), *Entry.Name, PersonalUIShortcutAuto::Find(W, Entry.Guid) ? TEXT("*") : TEXT(""));
		}
		const TArray<int32> List = RunList(Slot, W);
		Out += FString::Printf(TEXT("; slot page %d place %d: Autocast %s, Buff While Idle %s, held back %.0f s, Casting Items [%s], caster for a run 0x%08X, %d added, run of %d:"), Page + 1, Place + 1,
			Slot.bAutocast ? TEXT("on") : TEXT("off"), Slot.bIdle ? TEXT("on") : TEXT("off"), HoldLeft(Page, Place, Now), *Items, uint32(CasterFor(Slot, W)), Slot.Added.Num(), List.Num());
		// Plan 51: the planner's list, then the added entries, each with its time left and whether it is due.
		for (const int32 Entry : List)
		{
			const FACEWorldObject* Item = IsItemEntry(Entry) ? PersonalUIShortcutAuto::Find(W, Entry) : nullptr;
			const int32 Spell = IsItemEntry(Entry) ? (Item ? Item->SpellDID : 0) : Entry;
			const FSpell Facts2 = SpellOf(Spell);
			const bool bItem = Facts2.IsArmorBuff();
			const double Left = bItem ? ItemLeft(Book, Spell) : BuffLeft(Facts2, Facts.Enchantments);
			const bool bDue = IsEntryDue(Book, Entry, W, Facts.Enchantments, LimitSeconds, Now);
			const bool bDueIdle = IsEntryDue(Book, Entry, W, Facts.Enchantments, IdleLimitSeconds, Now);
			Out += FString::Printf(TEXT(" %s%d (category %d, power %d%s: %s%s)"), IsItemEntry(Entry) ? *FString::Printf(TEXT("item 0x%08X spell "), uint32(Entry)) : TEXT(""), Spell,
				Facts2.Category, Facts2.Power, bItem ? TEXT(", on the armor, by its own cast") : TEXT(""),
				Left < 0.0 ? (bItem ? TEXT("not cast by it or ended") : TEXT("not up")) : Left == MAX_dbl ? TEXT("no end") : *FString::Printf(TEXT("%.0f s left"), Left),
				bDue ? TEXT(", due") : Slot.bIdle && bDueIdle ? TEXT(", due when idle") : TEXT(""));
		}
	}
	return Out;
}

void Advance(const PersonalUIShortcutBars::FWorld& W, double Now)
{
	FRun& R = State().Run;
	if (!R.bRunning)
	{
		return;
	}
	// The character is gone or dead, or left magic mode (a change still pending is waited for): the sequence ends.
	if (!W.bInWorld || W.bDead)
	{
		End(TEXT("the character is not in the world or dead"));
		return;
	}
	if (W.ConfirmedMode != 0 && W.ConfirmedMode != int32(ACECombatMode::Magic))
	{
		End(TEXT("magic mode was left"));
		return;
	}
	if (R.bWaiting)
	{
		if (Now - R.SentAt > AnswerWaitSeconds)
		{
			R.bWaiting = false;
			Next(false, TEXT("no answer"));
		}
		return;
	}
	// Automation build C: between its spells the recovery functions take their turn (one queue: health, stamina, mana, then the buffs).
	if (Now < R.NextAt || W.ConfirmedMode == 0 || W.bBusy || PersonalUIRecovery::HoldsQueue())
	{
		return;
	}
	// Kill fix (gvbz, 2026-12-13): before each spell the recovery functions look at once; one under its threshold acts first.
	if (PersonalUIRecovery::TurnBeforeBuff(W, Now))
	{
		return;
	}
	const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
	const int32 Entry = R.Spells[R.Index];
	if (IsItemEntry(Entry))
	{
		// Plan 51: an item of Additional Spells and Items is used (no casting item, no fizzle); its answer is the use's (UseDone).
		const FACEWorldObject* Item = PersonalUIShortcutAuto::Find(W, Entry);
		if (!Item)
		{
			Next(false, TEXT("not carried"));
			return;
		}
		if (const double* End = Item->CooldownId > 0 ? W.Cooldowns.Find(Item->CooldownId) : nullptr; End && *End > Now)
		{
			Next(false, TEXT("its cooldown runs"));
			return;
		}
		if (!E.UseItem)
		{
			Next(false, TEXT("it could not be sent"));
			return;
		}
		E.UseItem(Entry);
		R.SentSpell = Item->SpellDID;
	}
	else
	{
		// Plan 51: the family's level now (the spells cast before may have raised the skill).
		const int32 Spell = SpellNow(Entry, W);
		if (!Spell)
		{
			Next(false, TEXT("no level castable"));
			return;
		}
		// Automation build 3 changes: a bane or Impenetrability goes out with the character as its target.
		const TFunction<bool(int32)>& Send = SpellOf(Spell).IsArmorBuff() ? E.CastOnSelf : E.CastSpell;
		if (!Send || !Send(Spell))
		{
			Next(false, TEXT("it could not be sent"));
			return;
		}
		R.SentSpell = Spell;
	}
	R.bWaiting = true;
	R.SentAt = Now;
	R.bFizzleHeard = false;
	if (R.FirstSentAt <= 0.0)
	{
		R.FirstSentAt = Now;
	}
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: %s %d sent (%d of %d%s)"), IsItemEntry(Entry) ? TEXT("item's spell") : TEXT("spell"), R.SentSpell, R.Index + 1, R.Spells.Num(),
		R.Recasts ? *FString::Printf(TEXT(", cast again %d"), R.Recasts) : TEXT("")));
}

void Answer(uint32 Error, double Now)
{
	FRun& R = State().Run;
	if (!R.bRunning || !R.bWaiting)
	{
		return;
	}
	R.bWaiting = false;
	if (Error == ErrorFizzle || (Error == 0 && R.bFizzleHeard))
	{
		// A fizzle: cast again, up to three times.
		if (R.Recasts < MaxRecasts)
		{
			++R.Recasts;
			R.NextAt = Now;
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("Auto Buff: spell %d fizzled, cast again (%d of %d)"), R.SentSpell, R.Recasts, MaxRecasts));
			return;
		}
		Next(false, TEXT("it fizzled four times"));
		return;
	}
	if (Error == 0)
	{
		Next(true, TEXT("the server's answer"));
		return;
	}
	if (Error == ErrorBusy && Now - R.FirstSentAt < BusyWaitSeconds)
	{
		// A busy character: the same spell again shortly; not a fizzle.
		R.NextAt = Now + BusyRetrySeconds;
		return;
	}
	Next(false, Error == ErrorComponents ? TEXT("missing components") : Error == ErrorMana ? TEXT("not enough mana") : Error == ErrorBusy ? TEXT("busy")
		: *FString::Printf(TEXT("refused, error 0x%04X"), Error));
}

void Heard(const FString& Text)
{
	FRun& R = State().Run;
	if (R.bRunning && R.bWaiting && Text == FizzleLine)
	{
		R.bFizzleHeard = true;
	}
}

void Reset()
{
	End(TEXT("reset"));
	FState& S = State();
	if (S.EscapeId != INDEX_NONE)
	{
		FPersonalNewInterface::Unregister(S.EscapeId);
		S.EscapeId = INDEX_NONE;
	}
	S.Run = FRun();
	S.SpellSource = nullptr;
	S.TestRuns = nullptr;
	PersonalUIAutoBuffPlan::Reset();
	S.TestIcon = 0;
	if (const TSharedPtr<FACESession> Old = S.FightHeard.Pin())
	{
		Old->OnChatMessage.Remove(S.FightHandle);
	}
	S.FightHeard.Reset();
	S.FightHandle.Reset();
	S.FactsSource = nullptr;
	S.bBookChanged = true;
	S.bAnyAuto = false;
	S.NextLook = 0.0;
	S.Looks = 0;
	S.bGreen = false;
	S.bPeaceCaster = false;
	S.Peace = FPeace();
	S.PeaceReturns = 0;
	S.bGreenNow = false;
	S.Restores = 0;
	S.SlotHold.Reset();
	S.SpellHold.Reset();
	S.LastFightAt = -1.e9;
	S.TestShift = 0.0;
	S.LastWait = -1;
	S.LastPlace = FVector(MAX_flt);
	S.LastCell = 0;
	S.LastHealth = -1;
}
}
