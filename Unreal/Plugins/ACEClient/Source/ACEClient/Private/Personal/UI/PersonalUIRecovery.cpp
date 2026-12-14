// New interface, automation build C: the recovery functions' rule (PersonalUIRecovery.h).
#include "Personal/UI/PersonalUIRecovery.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "Engine/GameInstance.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "Personal/UI/PersonalUIShortcutAuto.h"

namespace PersonalUIRecoveryData
{
	using namespace PersonalUIRecovery;

	/** The caster's way: what was held and the mode the first spell began in, put back when the functions have nothing more to do. */
	struct FWay
	{
		bool bActive = false;
		int32 StartMode = 0;
		/** The caster wielded (0: one was held), and whether its wield was sent. */
		int32 Caster = 0;
		bool bWielded = false;
		TArray<PersonalUIBuffSequence::FHeldItem> Held;
		/** The caster held in magic mode (another one, or none, is the player's change). */
		int32 RunCaster = 0;
		double SentAt = 0.0;
		double BeganAt = 0.0;
		int32 RestoreSent = 0;
		bool bPutSent = false;
		/** The spell to cast when magic mode is reached. */
		FChoice Pending;
	};

	struct FAct
	{
		FChoice Choice;
		bool bWaiting = false;
		double SentAt = 0.0;
		double FirstSentAt = 0.0;
		/** No send before this (a busy character, a fizzle's recast). */
		double NextAt = 0.0;
		int32 Recasts = 0;
		bool bFizzleHeard = false;
	};

	struct FWarn
	{
		bool bOn = false;
		double ShownAt = -1.e9;
	};

	struct FState
	{
		EPhase Phase = EPhase::Idle;
		FAct Act;
		FWay Way;
		double NextLook = 0.0;
		int32 Looks = 0;
		int32 Actions = 0;
		int32 Warnings = 0;
		int32 Restores = 0;
		FChoice Last;
		bool bWantsTurn = false;
		bool bBookChanged = true;
		bool bAnyAuto = false;
		/** A press waiting for the next look, per vital: the slot (page * Places + place), INDEX_NONE for none. */
		int32 Press[NumVitals] = {INDEX_NONE, INDEX_NONE, INDEX_NONE};
		FWarn Warn[NumVitals];
		/** Methods held back after a refusal: vital * 16 + method, until (the hub's clock). */
		TMap<int32, double> Holds;
		int32 LastWait = -1;
		/** The boosts heard in appraisal replies, by item and by class; the quiet appraisals asked. */
		TMap<int32, FBoost> BoostByGuid;
		TMap<int32, FBoost> BoostByClass;
		TMap<int32, double> Asked;
		TFunction<TOptional<FBoost>(const FACEWorldObject&)> BoostSource;
		TFunction<bool(int32)> ProtectedSource;
		TFunction<FFacts()> FactsSource;
		TFunction<FString(int32)> NameSource;
		/** Spell families by spell id (-1: none), from the names. */
		TMap<int32, int32> FamilyByName;
		/** The session listened to. */
		TWeakPtr<FACESession> Heard;
		FDelegateHandle DoneHandle;
		FDelegateHandle ChatHandle;
		FDelegateHandle AppraisalHandle;
		int32 LastHealth = -1;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Log(const FString& Text)
	{
		PersonalUIShortcutBars::Log(TEXT("recovery: ") + Text);
	}

	UACEClientSubsystem* Client()
	{
		return PersonalUIShortcutBars::Client();
	}

	int32 HoldKey(EVital V, EMethod M)
	{
		return int32(V) * 16 + int32(M);
	}

	FString ChoiceText(const FChoice& C)
	{
		if (!C.IsValid())
		{
			return TEXT("nothing");
		}
		FString Out = FString::Printf(TEXT("%s: %s"), FunctionName(C.Vital), MethodName(C.Method, C.Vital));
		if (C.Action == EAction::Spell)
		{
			Out += FString::Printf(TEXT(" (spell %d%s)"), C.Spell, C.Caster ? *FString::Printf(TEXT(", caster 0x%08X to wield"), uint32(C.Caster)) : TEXT(", the caster held"));
		}
		else
		{
			Out += FString::Printf(TEXT(" (item 0x%08X)"), uint32(C.Item));
		}
		return Out;
	}
}

namespace PersonalUIRecovery
{
using namespace PersonalUIRecoveryData;

FString WarningLine(EVital Vital)
{
	return FString::Printf(TEXT("Warning: could not find a way to regain vital '%s'"), VitalName(Vital));
}

// --- Items ------------------------------------------------------------------------------------------------------------------------------

bool IsKit(const FACEWorldObject& Item)
{
	return (Item.ObjectDescriptionFlags & HealerFlag) != 0;
}

bool IsFood(const FACEWorldObject& Item)
{
	// Food is the Food type; the potions (the elixirs) are the Misc type on the server (ace-test, 2026-12-07). Which of them restore a
	// vital tells only the appraisal's BoosterEnum (RoleFor).
	return (Item.ItemType & (ACEItemType::Food | ACEItemType::Misc)) != 0 && !IsKit(Item);
}

TOptional<FBoost> BoostOf(const FACEWorldObject& Item, bool bAsk)
{
	FState& S = State();
	if (S.BoostSource)
	{
		return S.BoostSource(Item);
	}
	if (const FBoost* B = S.BoostByGuid.Find(Item.Guid))
	{
		return *B;
	}
	if (const FBoost* B = Item.WeenieClassId ? S.BoostByClass.Find(Item.WeenieClassId) : nullptr)
	{
		return *B;
	}
	if (bAsk && Item.Guid)
	{
		// A quiet appraisal: no examine window opens (PersonalUIAuto's mark), the reply fills the maps (NoteAppraisal).
		const double Now = FPlatformTime::Seconds();
		const double* At = S.Asked.Find(Item.Guid);
		if (!At || Now - *At >= AskSeconds)
		{
			if (UACEClientSubsystem* C = Client(); C && C->GetSession())
			{
				Listen(C->GetSession());
				S.Asked.Add(Item.Guid, Now);
				PersonalUIAuto::MarkQuiet(Item.Guid, Now);
				C->RequestBackgroundAppraisal(Item.Guid);
				Log(FString::Printf(TEXT("quiet appraisal of '%s' 0x%08X for its boost"), *Item.Name, uint32(Item.Guid)));
			}
		}
	}
	return {};
}

void NoteAppraisal(const FACEAppraisalInfo& Info)
{
	FState& S = State();
	const int32* Booster = Info.IntProperties.Find(89);
	if (!Booster || !Info.ObjectGuid)
	{
		return;
	}
	FBoost B;
	B.Booster = *Booster;
	B.Value = Info.IntProperties.FindRef(90);
	S.BoostByGuid.Add(Info.ObjectGuid, B);
	FACEWorldObject Item;
	if (UACEClientSubsystem* C = Client(); C && C->GetWorldObject(Info.ObjectGuid, Item) && Item.WeenieClassId)
	{
		S.BoostByClass.Add(Item.WeenieClassId, B);
	}
}

void SetBoostSourceForTests(TFunction<TOptional<FBoost>(const FACEWorldObject& Item)> Source)
{
	State().BoostSource = MoveTemp(Source);
}

ERole RoleFor(const FACEWorldObject& Item, EVital Vital)
{
	if ((Item.ItemType & ACEItemType::Caster) != 0)
	{
		return ERole::Caster;
	}
	const bool bKit = IsKit(Item);
	if (!bKit && !IsFood(Item))
	{
		return ERole::None;
	}
	const TOptional<FBoost> B = BoostOf(Item, true);
	// A kit's BoostValue is its bonus to the healing skill; a food's is what it restores (a negative one takes).
	if (!B.IsSet() || VitalOfBooster(B->Booster) != Vital || (!bKit && B->Value <= 0))
	{
		return ERole::None;
	}
	return bKit ? ERole::Kit : ERole::Food;
}

FListItem EntryFor(const FACEWorldObject& Item, EVital Vital)
{
	FListItem E;
	E.Guid = Item.Guid;
	E.ClassId = Item.WeenieClassId;
	E.Name = Item.Name;
	E.Icon = Item.IconId;
	E.Overlay = Item.IconOverlayId;
	E.Underlay = Item.IconUnderlayId;
	E.Effects = Item.UiEffects;
	E.ItemType = Item.ItemType;
	const ERole Role = RoleFor(Item, Vital);
	E.Role = int32(Role);
	E.Vital = Role == ERole::Kit || Role == ERole::Food ? int32(Vital) + 1 : 0;
	return E;
}

bool EntryMatches(const FListItem& Entry, const FACEWorldObject& Item)
{
	const ERole Role = ERole(Entry.Role);
	if (Role == ERole::Kit || Role == ERole::Food)
	{
		return Entry.ClassId ? Item.WeenieClassId == Entry.ClassId : Item.Guid == Entry.Guid;
	}
	return Item.Guid == Entry.Guid;
}

bool IsProtected(const FACEWorldObject& Item)
{
	const FState& S = State();
	if (S.ProtectedSource)
	{
		return S.ProtectedSource(Item.Guid);
	}
	const PersonalUIBackpack::FOpenPacks& Packs = PersonalUIBackpack::OpenPacks();
	return Packs.IsItemProtected(Item.Guid) || (Item.ContainerId && Packs.IsPackProtected(Item.ContainerId));
}

void SetProtectedForTests(TFunction<bool(int32 Guid)> Source)
{
	State().ProtectedSource = MoveTemp(Source);
}

const FACEWorldObject* CarriedFor(const FListItem& Entry, const PersonalUIShortcutBars::FWorld& W, double CooldownNow)
{
	const FACEWorldObject* Best = nullptr;
	for (const FACEWorldObject& O : W.Inventory)
	{
		// A protected item is used as any other (gvbz, 2026-12-07: protection is for the automation that moves items).
		if (!EntryMatches(Entry, O))
		{
			continue;
		}
		if (CooldownNow >= 0.0 && O.CooldownId > 0)
		{
			if (const double* End = W.Cooldowns.Find(O.CooldownId); End && *End > CooldownNow)
			{
				continue;
			}
		}
		// The entry's own item first, else the lowest id of its class (as the slots' match).
		if (O.Guid == Entry.Guid)
		{
			return &O;
		}
		if (!Best || O.Guid < Best->Guid)
		{
			Best = &O;
		}
	}
	return Best;
}

bool IsEntryCarried(const FListItem& Entry, const PersonalUIShortcutBars::FWorld& W)
{
	return W.Inventory.ContainsByPredicate([&Entry](const FACEWorldObject& O) { return EntryMatches(Entry, O); });
}

// --- Spells -----------------------------------------------------------------------------------------------------------------------------

const TCHAR* SpellFamily(EMethod M)
{
	switch (M)
	{
	case EMethod::StaminaToHealth: return TEXT("Stamina to Health Self");
	case EMethod::ManaToHealth: return TEXT("Mana to Health Self");
	case EMethod::HealSelf: return TEXT("Heal Self");
	case EMethod::RevitalizeSelf: return TEXT("Revitalize Self");
	case EMethod::StaminaToMana: return TEXT("Stamina to Mana Self");
	default: return nullptr;
	}
}

void SetSpellNamesForTests(TFunction<FString(int32 SpellId)> Source)
{
	FState& S = State();
	S.NameSource = MoveTemp(Source);
	S.FamilyByName.Reset();
}

namespace
{
	FString SpellName(int32 Id)
	{
		FState& S = State();
		if (S.NameSource)
		{
			return S.NameSource(Id);
		}
		UACEClientSubsystem* C = Client();
		UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
		FString Name;
		uint32 Icon = 0;
		return Dat && Dat->TryGetSpellInfo(uint32(Id), Name, Icon) ? Name : FString();
	}

	/** The level VII spell of each family: its own name (the wiki's spell tables; checked against the game's data by RecoverySpellData). */
	const TCHAR* LevelSeven(EMethod M)
	{
		switch (M)
		{
		case EMethod::StaminaToHealth: return TEXT("Rushed Recovery");
		case EMethod::ManaToHealth: return TEXT("Energize Vitality");
		case EMethod::HealSelf: return TEXT("Adja's Intervention");
		case EMethod::RevitalizeSelf: return TEXT("Robustification");
		case EMethod::StaminaToMana: return TEXT("Meditative Trance");
		default: return nullptr;
		}
	}

	/** The family a spell has by its name (-1: none); kept, the names do not change. */
	int32 NamedFamily(int32 Id)
	{
		FState& S = State();
		if (const int32* F = S.FamilyByName.Find(Id))
		{
			return *F;
		}
		static const TCHAR* Levels[] = {TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"), TEXT("V"), TEXT("VI")};
		const FString Name = SpellName(Id);
		int32 Found = -1;
		for (int32 M = 0; M < int32(EMethod::Count) && Found < 0 && !Name.IsEmpty(); ++M)
		{
			const TCHAR* Family = SpellFamily(EMethod(M));
			if (!Family)
			{
				continue;
			}
			bool bMatch = Name.Equals(FString::Printf(TEXT("Incantation of %s"), Family), ESearchCase::IgnoreCase) || Name.Equals(LevelSeven(EMethod(M)), ESearchCase::IgnoreCase);
			for (const TCHAR* L : Levels)
			{
				bMatch |= Name.Equals(FString::Printf(TEXT("%s %s"), Family, L), ESearchCase::IgnoreCase);
			}
			Found = bMatch ? M : -1;
		}
		// A name not read yet (the game's data not there) is not kept.
		if (!Name.IsEmpty())
		{
			S.FamilyByName.Add(Id, Found);
		}
		return Found;
	}
}

int32 SpellFor(EMethod Method, const TArray<int32>& Known)
{
	if (!SpellFamily(Method))
	{
		return 0;
	}
	// By the name only: the game's spell table gives one category to families that differ (Mana to Health and Mana to Stamina, Heal
	// Self and Healing Mastery Self, Stamina to Health and Stamina to Mana), so a category does not tell a family.
	int32 Best = 0, BestPower = -1;
	for (const int32 Id : Known)
	{
		if (NamedFamily(Id) != int32(Method))
		{
			continue;
		}
		const PersonalUIBuffSequence::FSpell Facts = PersonalUIBuffSequence::SpellOf(Id);
		if (Facts.Power > BestPower || (Facts.Power == BestPower && Id > Best))
		{
			Best = Id;
			BestPower = Facts.Power;
		}
	}
	return Best;
}

// --- Facts ------------------------------------------------------------------------------------------------------------------------------

void SetFactsSourceForTests(TFunction<FFacts()> Source)
{
	State().FactsSource = MoveTemp(Source);
}

FFacts ReadFacts()
{
	FState& S = State();
	if (S.FactsSource)
	{
		return S.FactsSource();
	}
	FFacts F;
	UACEClientSubsystem* C = Client();
	const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
	if (!Session)
	{
		return F;
	}
	const FACEPlayerVitals& V = C->GetPlayerVitalsView();
	F.Current[0] = V.Health;
	F.Max[0] = V.MaxHealth;
	F.Current[1] = V.Stamina;
	F.Max[1] = V.MaxStamina;
	F.Current[2] = V.Mana;
	F.Max[2] = V.MaxMana;
	const double Now = PersonalUIShortcutBars::ClockNow();
	// The buffs' fight rule; health lost since the look before is a fight event, as the buffs' facts take it.
	if (S.LastHealth > 0 && V.Health < S.LastHealth)
	{
		PersonalUIBuffSequence::NoteFight(Now);
	}
	S.LastHealth = V.Health;
	F.bFight = Now - PersonalUIBuffSequence::LastFightNow() < PersonalUIBuffSequence::FightSeconds;
	const UACEUIGameplayBinder* Binder = PersonalUIShortcutBars::Binder();
	int32 Item = 0, Amount = 0, Slot = 0, FromList = 0;
	F.bDragging = PersonalUIBackpack::IsDragging() || FPersonalNewInterface::GetRetailDrag(Binder, Item, Amount, Slot, FromList);
	F.bUsePending = PersonalUIBackpack::IsUsePending();
	F.bSeries = PersonalUIBackpack::IsBusy();
	FPersonalNewInterface::FRetailSalvage Salvage;
	F.bShopOpen = FPersonalNewInterface::IsVendorOpen(Binder) || FPersonalNewInterface::IsRetailTradeOpen(Binder) || FPersonalNewInterface::ReadRetailSalvage(Binder, Salvage);
	F.bUseUnderWay = Session->IsCursorBusy() || Session->IsUseBusy();
	return F;
}

bool IsUnder(const FFacts& F, EVital V, int32 Percent)
{
	const int32 I = int32(V);
	return F.Max[I] > 0 && int64(F.Current[I]) * 100 < int64(Percent) * F.Max[I];
}

bool IsFull(const FFacts& F, EVital V)
{
	const int32 I = int32(V);
	return F.Max[I] <= 0 || F.Current[I] >= F.Max[I];
}

// --- The decision -----------------------------------------------------------------------------------------------------------------------

EList ListInForce(const FSlot& Slot, const FFacts& F)
{
	const TOptional<EVital> V = PersonalUIShortcuts::VitalOf(Slot.Kind);
	return V.IsSet() && HasEmergency(V.GetValue()) && Slot.Recovery.Emergency > 0 && IsUnder(F, V.GetValue(), Slot.Recovery.Emergency) ? EList::Emergency : EList::Normal;
}

bool NeedsAuto(const FSlot& Slot, EVital V, const FFacts& F)
{
	// Kill fix: during an Auto Buff run (or its way there or back) the Non-Combat Threshold, fight or not.
	return IsUnder(F, V, F.bFight && !InBuffRun() ? Slot.Recovery.Combat : Slot.Recovery.NonCombat);
}

bool InBuffRun()
{
	return PersonalUIBuffSequence::IsRunning() || PersonalUIBuffSequence::HasModeWork();
}

FString CannotAct(const FSlot& Slot, EVital Vital, EMethod Method, const PersonalUIShortcutBars::FWorld& W, const FFacts& F, double Now, FChoice* Out)
{
	if (const double* Hold = State().Holds.Find(HoldKey(Vital, Method)); Hold && Now < *Hold)
	{
		return FString::Printf(TEXT("held back %.0f s after a refusal"), *Hold - Now);
	}
	FChoice C;
	C.Vital = Vital;
	C.Method = Method;
	if (Method == EMethod::Kit || Method == EMethod::Food)
	{
		const ERole Role = Method == EMethod::Kit ? ERole::Kit : ERole::Food;
		for (const FListItem& E : Slot.RecoveryItems)
		{
			if (ERole(E.Role) != Role || E.Vital != int32(Vital) + 1)
			{
				continue;
			}
			if (const FACEWorldObject* Item = CarriedFor(E, W, Role == ERole::Food ? Now : -1.0))
			{
				C.Action = Role == ERole::Kit ? EAction::Kit : EAction::Food;
				C.Item = Item->Guid;
				if (Out)
				{
					*Out = C;
				}
				return FString();
			}
		}
		return Role == ERole::Kit ? TEXT("no listed kit carried") : TEXT("no listed food or potion carried without a running cooldown");
	}
	C.Spell = SpellFor(Method, W.KnownSpells);
	if (!C.Spell)
	{
		return TEXT("the spell is not known");
	}
	if ((Method == EMethod::StaminaToHealth || Method == EMethod::StaminaToMana) && IsUnder(F, EVital::Stamina, FloorPercent))
	{
		return TEXT("stamina under 20%");
	}
	if (Method == EMethod::ManaToHealth && IsUnder(F, EVital::Mana, FloorPercent))
	{
		return TEXT("mana under 20%");
	}
	if (!PersonalUIBuffSequence::IsCastMode(PersonalUIBuffSequence::StartModeOf(W)))
	{
		return TEXT("not a mode a cast can start from");
	}
	if (!W.HeldCaster)
	{
		for (const FListItem& E : Slot.RecoveryItems)
		{
			if (ERole(E.Role) == ERole::Caster)
			{
				if (const FACEWorldObject* Item = CarriedFor(E, W))
				{
					C.Caster = Item->Guid;
					break;
				}
			}
		}
		if (!C.Caster)
		{
			return TEXT("no caster held and none listed carried");
		}
	}
	C.Action = EAction::Spell;
	if (Out)
	{
		*Out = C;
	}
	return FString();
}

FChoice Choose(const FSlot& Slot, EVital Vital, const PersonalUIShortcutBars::FWorld& W, const FFacts& F, double Now, FString* Why)
{
	const EList List = ListInForce(Slot, F);
	if (Why)
	{
		*Why = FString::Printf(TEXT("the %s list"), ListName(List));
	}
	for (const FMethodState& M : Slot.Recovery.ListOf(List))
	{
		if (!M.bOn)
		{
			if (Why)
			{
				*Why += FString::Printf(TEXT("; %s off"), MethodName(M.Method, Vital));
			}
			continue;
		}
		FChoice C;
		const FString Not = CannotAct(Slot, Vital, M.Method, W, F, Now, &C);
		if (Not.IsEmpty())
		{
			if (Why)
			{
				*Why += FString::Printf(TEXT("; %s can act"), MethodName(M.Method, Vital));
			}
			return C;
		}
		if (Why)
		{
			*Why += FString::Printf(TEXT("; %s: %s"), MethodName(M.Method, Vital), *Not);
		}
	}
	return FChoice();
}

// --- The driver -------------------------------------------------------------------------------------------------------------------------

const TCHAR* WaitName(EWait W)
{
	switch (W)
	{
	case EWait::NotInWorld: return TEXT("not in the world or dead");
	case EWait::Dragging: return TEXT("an item is dragged");
	case EWait::UsePending: return TEXT("a use is pending");
	case EWait::Series: return TEXT("a series runs");
	case EWait::Shop: return TEXT("a vendor, trade or salvage window");
	case EWait::UseUnderWay: return TEXT("an action under way");
	case EWait::Buffs: return TEXT("an Auto Buff run's spell or its way");
	default: return TEXT("nothing");
	}
}

EWait WaitFor(const PersonalUIShortcutBars::FWorld& W, const FFacts& F)
{
	if (!W.bInWorld || W.bDead)
	{
		return EWait::NotInWorld;
	}
	if (F.bDragging)
	{
		return EWait::Dragging;
	}
	if (F.bUsePending)
	{
		return EWait::UsePending;
	}
	if (F.bSeries)
	{
		return EWait::Series;
	}
	if (F.bShopOpen)
	{
		return EWait::Shop;
	}
	// A Buff Sequence: its spell out, or its way to or from the run (between its spells, in magic mode, recovery may act).
	if ((PersonalUIBuffSequence::IsRunning() && PersonalUIBuffSequence::IsWaitingAnswer())
		|| (PersonalUIBuffSequence::HasModeWork() && PersonalUIBuffSequence::PeacePhase() != PersonalUIBuffSequence::EPeace::Running))
	{
		return EWait::Buffs;
	}
	if (W.bBusy || W.bSwapPending || F.bUseUnderWay || PersonalUIBuffSequence::StartModeOf(W) == 0)
	{
		return EWait::UseUnderWay;
	}
	return EWait::None;
}

EPhase Phase()
{
	return State().Phase;
}

const TCHAR* PhaseName(EPhase P)
{
	switch (P)
	{
	case EPhase::Acting: return TEXT("an action out");
	case EPhase::PeaceFirst: return TEXT("peace mode asked first");
	case EPhase::Wield: return TEXT("the caster's wield");
	case EPhase::ToMagic: return TEXT("magic mode asked");
	case EPhase::Holding: return TEXT("holding the caster in magic mode");
	case EPhase::ToPeace: return TEXT("peace mode asked on the way back");
	case EPhase::Restore: return TEXT("putting back what was held");
	case EPhase::ToMode: return TEXT("the mode asked again");
	default: return TEXT("idle");
	}
}

bool IsBusy()
{
	return State().Phase != EPhase::Idle;
}

bool HoldsQueue()
{
	return IsBusy() || State().bWantsTurn;
}

void BookChanged()
{
	State().bBookChanged = true;
}

int32 NumLooks()
{
	return State().Looks;
}

int32 NumActions()
{
	return State().Actions;
}

const FChoice& LastChoice()
{
	return State().Last;
}

int32 NumWarnings()
{
	return State().Warnings;
}

int32 WieldedCaster()
{
	const FWay& W = State().Way;
	return W.bActive && W.bWielded ? W.Caster : 0;
}

int32 NumRestores()
{
	return State().Restores;
}

void Listen(const TSharedPtr<FACESession>& Session)
{
	FState& S = State();
	if (S.Heard.Pin() == Session)
	{
		return;
	}
	if (const TSharedPtr<FACESession> Old = S.Heard.Pin())
	{
		Old->OnUseDone.Remove(S.DoneHandle);
		Old->OnChatMessage.Remove(S.ChatHandle);
		Old->OnAppraisal.Remove(S.AppraisalHandle);
	}
	S.Heard = Session;
	S.DoneHandle.Reset();
	S.ChatHandle.Reset();
	S.AppraisalHandle.Reset();
	// Another session: the boosts heard before are another character's view (kept by class, the items' ids are new).
	S.BoostByGuid.Reset();
	S.Asked.Reset();
	S.LastHealth = -1;
	if (Session)
	{
		S.DoneHandle = Session->OnUseDone.AddLambda([](uint32 Error) { Answer(Error, PersonalUIShortcutBars::ClockNow()); });
		S.ChatHandle = Session->OnChatMessage.AddLambda([](const FString& Text, const FString&, int32) { Heard(Text); });
		S.AppraisalHandle = Session->OnAppraisal.AddLambda([](const FACEAppraisalInfo& Info) { NoteAppraisal(Info); });
	}
}

namespace
{
	/** The way is dropped as it is (the player changed something, or a limit): nothing more is put back. */
	void DropWay(const TCHAR* Why, double Now)
	{
		FState& S = State();
		if (S.Way.bActive)
		{
			Log(FString::Printf(TEXT("the caster's way ended (%s), %.1f s after it began"), Why, Now - S.Way.BeganAt));
		}
		S.Way = FWay();
		S.Phase = EPhase::Idle;
		PersonalUIShortcutBars::Redraw();
	}

	/** The action is over (answered, or its limit): the next look after LookSeconds, with the caster still held when the way brought it. */
	void Done(const TCHAR* Why, double Now)
	{
		FState& S = State();
		Log(FString::Printf(TEXT("%s done (%s), %.1f s after it was sent"), *ChoiceText(S.Act.Choice), Why, Now - S.Act.FirstSentAt));
		S.Act = FAct();
		S.Phase = S.Way.bActive ? EPhase::Holding : EPhase::Idle;
		S.NextLook = Now + LookSeconds;
	}

	bool Send(const FChoice& C, double Now)
	{
		FState& S = State();
		const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
		bool bSent = false;
		switch (C.Action)
		{
		case EAction::Kit:
			bSent = E.UseOnSelf && E.UseOnSelf(C.Item);
			break;
		case EAction::Food:
			if (E.UseItem)
			{
				E.UseItem(C.Item);
				bSent = true;
			}
			break;
		case EAction::Spell:
			bSent = E.CastSpell && E.CastSpell(C.Spell);
			break;
		default:
			break;
		}
		if (!bSent)
		{
			return false;
		}
		S.Act.bWaiting = true;
		S.Act.SentAt = Now;
		S.Act.bFizzleHeard = false;
		if (S.Act.FirstSentAt <= 0.0)
		{
			S.Act.FirstSentAt = Now;
		}
		return true;
	}

	/** An action starts: sent at once, or (a spell with no caster held or not in magic mode) the caster's way begins. */
	void Act(const FChoice& C, const PersonalUIShortcutBars::FWorld& W, double Now)
	{
		FState& S = State();
		S.Last = C;
		++S.Actions;
		const int32 Magic = int32(ACECombatMode::Magic), Peace = int32(ACECombatMode::NonCombat);
		const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
		if (C.Action != EAction::Spell || (W.ConfirmedMode == Magic && W.HeldCaster))
		{
			S.Act = FAct();
			S.Act.Choice = C;
			S.Phase = EPhase::Acting;
			if (S.Way.bActive && C.Action == EAction::Spell)
			{
				S.Way.RunCaster = W.HeldCaster;
			}
			if (!Send(C, Now))
			{
				S.Holds.Add(HoldKey(C.Vital, C.Method), Now + HoldSeconds);
				Done(TEXT("it could not be sent"), Now);
				return;
			}
			Log(FString::Printf(TEXT("%s sent"), *ChoiceText(C)));
			return;
		}
		// A spell from another mode, or with no caster held: the Buff Sequence's way (PersonalUIBuffSequence::Begin).
		const int32 Start = PersonalUIBuffSequence::StartModeOf(W);
		if (!E.SetCombatMode || (C.Caster && !E.UseItem && !E.Wield))
		{
			S.Holds.Add(HoldKey(C.Vital, C.Method), Now + HoldSeconds);
			return;
		}
		if (!S.Way.bActive)
		{
			S.Way = FWay();
			S.Way.bActive = true;
			S.Way.StartMode = Start;
			S.Way.BeganAt = Now;
			if (C.Caster)
			{
				S.Way.Caster = C.Caster;
				S.Way.Held = PersonalUIBuffSequence::HeldItemsOf(W);
			}
		}
		S.Way.Pending = C;
		S.Way.SentAt = Now;
		FString Held;
		for (const PersonalUIBuffSequence::FHeldItem& H : S.Way.Held)
		{
			Held += FString::Printf(TEXT("%s0x%08X"), Held.IsEmpty() ? TEXT("") : TEXT(", "), uint32(H.Guid));
		}
		Log(FString::Printf(TEXT("%s: the caster's way from mode %d; held before: %s"), *ChoiceText(C), Start, Held.IsEmpty() ? TEXT("nothing") : *Held));
		if (Start != Peace)
		{
			E.SetCombatMode(Peace);
			S.Phase = EPhase::PeaceFirst;
		}
		else if (C.Caster)
		{
			if (E.UseItem)
			{
				E.UseItem(C.Caster);
			}
			else
			{
				E.Wield(C.Caster, ACEEquipMask::Held);
			}
			S.Way.bWielded = true;
			S.Phase = EPhase::Wield;
			Log(FString::Printf(TEXT("caster 0x%08X wielded"), uint32(C.Caster)));
		}
		else
		{
			E.SetCombatMode(Magic);
			S.Phase = EPhase::ToMagic;
		}
		PersonalUIShortcutBars::Redraw();
	}

	/** The functions have nothing more to do: back from magic mode to peace mode, what was held, the mode the way began in. */
	void BeginWayBack(const PersonalUIShortcutBars::FWorld& W, double Now)
	{
		FState& S = State();
		const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
		const int32 Magic = int32(ACECombatMode::Magic), Peace = int32(ACECombatMode::NonCombat);
		if (!S.Way.bWielded && S.Way.StartMode == Magic)
		{
			DropWay(TEXT("nothing to put back"), Now);
			return;
		}
		if (!E.SetCombatMode)
		{
			DropWay(TEXT("the mode cannot be asked"), Now);
			return;
		}
		if (W.ConfirmedMode == Peace)
		{
			S.Phase = EPhase::Restore;
		}
		else
		{
			E.SetCombatMode(Peace);
			S.Phase = EPhase::ToPeace;
		}
		S.Way.SentAt = Now;
		S.Way.RestoreSent = 0;
		S.Way.bPutSent = false;
		Log(TEXT("nothing more to do: the way back"));
	}

	void Warn(EVital V, bool bPress, double Now)
	{
		FState& S = State();
		FWarn& Wn = S.Warn[int32(V)];
		if (!Wn.bOn || bPress || Now - Wn.ShownAt >= WarningSeconds)
		{
			Log(FString::Printf(TEXT("%s: nothing can act: %s"), FunctionName(V), *WarningLine(V)));
			Wn.ShownAt = Now;
			++S.Warnings;
			PersonalUIShortcutBars::Notice(WarningLine(V));
		}
		Wn.bOn = true;
	}

	bool AnyAuto(const FBook& Book)
	{
		FState& S = State();
		if (S.bBookChanged)
		{
			S.bBookChanged = false;
			S.bAnyAuto = Book.Slots.ContainsByPredicate([](const FSlot& Slot) { return PersonalUIShortcuts::IsRecovery(Slot.Kind) && Slot.bAutocast; });
		}
		return S.bAnyAuto;
	}

	/**
	 * Plan 51: during an Auto Buff run, the stamina or mana function with no slot to act for: the first slot of that function on any page
	 * (its Autocast on or off), else one with the first values. With no Recovery Items, the casters are the run's Casting Items.
	 */
	FSlot RunSlotFor(const FBook& Book, EVital V)
	{
		const int32 Index = Book.Slots.IndexOfByPredicate([V](const FSlot& Slot) { return PersonalUIShortcuts::VitalOf(Slot.Kind) == V; });
		FSlot Out = Index != INDEX_NONE ? Book.Slots[Index] : FSlot::MakeRecovery(V);
		if (Out.RecoveryItems.IsEmpty())
		{
			for (PersonalUIShortcuts::FListItem Caster : Book.At(PersonalUIBuffSequence::RunPage(), PersonalUIBuffSequence::RunPlace()).CastingItems)
			{
				Caster.Role = int32(ERole::Caster);
				Out.RecoveryItems.Add(Caster);
			}
		}
		return Out;
	}
}

void Look(const FBook& Book, const PersonalUIShortcutBars::FWorld& W, double Now, bool bForce)
{
	FState& S = State();
	const bool bPress = S.Press[0] != INDEX_NONE || S.Press[1] != INDEX_NONE || S.Press[2] != INDEX_NONE;
	// Plan 51: an Auto Buff run under way: stamina and mana are looked at between its spells, with or without a recovery slot.
	const bool bRun = PersonalUIBuffSequence::IsRunning();
	// Nothing to look at: no Autocast slot, no press, no way under way, no run.
	if (!AnyAuto(Book) && !bPress && S.Phase == EPhase::Idle && !bRun)
	{
		S.bWantsTurn = false;
		return;
	}
	if ((!bForce && Now < S.NextLook) || (S.Phase != EPhase::Idle && S.Phase != EPhase::Holding))
	{
		return;
	}
	S.NextLook = Now + LookSeconds;
	++S.Looks;
	if (!S.FactsSource)
	{
		if (UACEClientSubsystem* C = Client())
		{
			Listen(C->GetSession());
		}
	}
	const FFacts F = ReadFacts();
	const EWait Wait = WaitFor(W, F);
	if (int32(Wait) != S.LastWait)
	{
		S.LastWait = int32(Wait);
		Log(Wait == EWait::None ? FString(TEXT("may act")) : FString::Printf(TEXT("waits (%s)"), WaitName(Wait)));
	}
	if (Wait == EWait::NotInWorld)
	{
		S.bWantsTurn = false;
		if (S.Phase == EPhase::Holding)
		{
			DropWay(TEXT("the character is not in the world or dead"), Now);
		}
		return;
	}
	if (S.Phase == EPhase::Holding)
	{
		// The player changed the mode or what is held since the way's cast: left as it is.
		if ((W.ConfirmedMode != 0 && W.ConfirmedMode != int32(ACECombatMode::Magic)) || (S.Way.RunCaster && !W.bSwapPending && W.HeldCaster != S.Way.RunCaster))
		{
			DropWay(TEXT("the player changed the mode or what is held: left as it is"), Now);
			// The player's change is not answered at once; the next look decides.
			S.bWantsTurn = false;
			return;
		}
	}
	if (Wait != EWait::None && Wait != EWait::Buffs && Wait != EWait::UseUnderWay)
	{
		S.bWantsTurn = false;
		return;
	}
	// One action, for the first vital that needs one: health, then stamina, then mana.
	FChoice Found;
	int32 FoundPress = INDEX_NONE;
	for (int32 I = 0; I < NumVitals && !Found.IsValid(); ++I)
	{
		const EVital V = EVital(I);
		const int32 Holder = PersonalUIShortcuts::AutocastHolder(Book, PersonalUIShortcuts::EAutoKind(int32(PersonalUIShortcuts::EAutoKind::HealthRecovery) + I));
		const int32 Pressed = S.Press[I];
		const int32 At = Pressed != INDEX_NONE && Book.Slots.IsValidIndex(Pressed) && PersonalUIShortcuts::VitalOf(Book.Slots[Pressed].Kind) == V ? Pressed : Holder;
		// Plan 51: during an Auto Buff run, stamina and mana with no Autocast slot act by RunSlotFor's settings.
		const bool bRunSlot = (At == INDEX_NONE || !Book.Slots.IsValidIndex(At)) && bRun && V != EVital::Health;
		if (!bRunSlot && (At == INDEX_NONE || !Book.Slots.IsValidIndex(At)))
		{
			S.Warn[I] = FWarn{false, S.Warn[I].ShownAt};
			S.Press[I] = INDEX_NONE;
			continue;
		}
		const FSlot RunSlot = bRunSlot ? RunSlotFor(Book, V) : FSlot();
		const FSlot& Slot = bRunSlot ? RunSlot : Book.Slots[At];
		const bool bByPress = !bRunSlot && At == Pressed;
		const bool bNeed = bByPress ? !IsFull(F, V) : NeedsAuto(Slot, V, F);
		if (!bNeed)
		{
			S.Warn[I].bOn = false;
			if (bByPress)
			{
				Log(FString::Printf(TEXT("%s pressed: %s is full, nothing to do"), FunctionName(V), VitalName(V)));
				S.Press[I] = INDEX_NONE;
			}
			continue;
		}
		FString Why;
		const FChoice C = Choose(Slot, V, W, F, Now, &Why);
		if (!C.IsValid())
		{
			// Told when the state starts or the warning shows again (not at every look).
			if (!S.Warn[I].bOn || bByPress)
			{
				Log(FString::Printf(TEXT("%s: nothing can act (%s)"), FunctionName(V), *Why));
			}
			Warn(V, bByPress, Now);
			S.Press[I] = INDEX_NONE;
			continue;
		}
		S.Warn[I].bOn = false;
		Found = C;
		FoundPress = bByPress ? I : INDEX_NONE;
	}
	if (!Found.IsValid())
	{
		S.bWantsTurn = false;
		if (S.Phase == EPhase::Holding)
		{
			BeginWayBack(W, Now);
		}
		return;
	}
	if (Wait != EWait::None)
	{
		// The buffs and the rest wait for it; it acts at the next look after the spell's answer or the action under way.
		S.bWantsTurn = true;
		return;
	}
	S.bWantsTurn = false;
	if (FoundPress != INDEX_NONE)
	{
		S.Press[FoundPress] = INDEX_NONE;
	}
	Act(Found, W, Now);
}

bool TurnBeforeBuff(const PersonalUIShortcutBars::FWorld& W, double Now)
{
	if (HoldsQueue())
	{
		return true;
	}
	// The vitals as they are now (the last buff's cost included), not as the last paced look saw them.
	Look(PersonalUIShortcutBars::Book(), W, Now, true);
	return HoldsQueue();
}

bool Press(const FBook& Book, int32 Page, int32 Place, const PersonalUIShortcutBars::FWorld& W, double Now)
{
	if (!FBook::IsValid(Page, Place))
	{
		return false;
	}
	const FSlot& Slot = Book.At(Page, Place);
	const TOptional<EVital> V = PersonalUIShortcuts::VitalOf(Slot.Kind);
	if (!V.IsSet() || !W.bInWorld || W.bDead)
	{
		return false;
	}
	FState& S = State();
	S.Press[int32(V.GetValue())] = Page * PersonalUIShortcuts::Places + Place;
	Log(FString::Printf(TEXT("%s pressed on page %d place %d"), FunctionName(V.GetValue()), Page + 1, Place + 1));
	Look(Book, W, Now, true);
	return true;
}

void Advance(const PersonalUIShortcutBars::FWorld& W, double Now)
{
	FState& S = State();
	if (S.Phase == EPhase::Idle || S.Phase == EPhase::Holding)
	{
		return;
	}
	if (!W.bInWorld || W.bDead)
	{
		S.Act = FAct();
		DropWay(TEXT("the character is not in the world or dead"), Now);
		return;
	}
	const PersonalUIShortcutBars::FUseEnv& E = PersonalUIShortcutBars::UseCalls();
	const int32 Magic = int32(ACECombatMode::Magic), Peace = int32(ACECombatMode::NonCombat);
	FWay& P = S.Way;
	auto AskMode = [&](int32 M, EPhase Next)
	{
		if (E.SetCombatMode)
		{
			E.SetCombatMode(M);
		}
		S.Phase = Next;
		P.SentAt = Now;
	};
	auto GiveUp = [&](const TCHAR* Why)
	{
		// The way to the cast failed: what was wielded goes back (as a way back), else it ends.
		S.Holds.Add(HoldKey(P.Pending.Vital, P.Pending.Method), Now + HoldSeconds);
		Log(FString::Printf(TEXT("the way to the cast given up (%s)"), Why));
		if (P.bWielded)
		{
			BeginWayBack(W, Now);
		}
		else
		{
			DropWay(Why, Now);
		}
	};
	switch (S.Phase)
	{
	case EPhase::Acting:
	{
		FAct& A = S.Act;
		if (A.bWaiting)
		{
			if (Now - A.SentAt > AnswerWaitSeconds)
			{
				Done(TEXT("no answer in time"), Now);
			}
			return;
		}
		// A recast after a fizzle, or a retry of a busy character.
		if (Now < A.NextAt || W.bBusy || W.ConfirmedMode == 0)
		{
			return;
		}
		if (!Send(A.Choice, Now))
		{
			Done(TEXT("it could not be sent again"), Now);
		}
		return;
	}
	case EPhase::PeaceFirst:
		if (W.ConfirmedMode == Peace)
		{
			if (P.Caster)
			{
				if (E.UseItem)
				{
					E.UseItem(P.Caster);
				}
				else if (E.Wield)
				{
					E.Wield(P.Caster, ACEEquipMask::Held);
				}
				P.bWielded = true;
				S.Phase = EPhase::Wield;
				P.SentAt = Now;
				Log(FString::Printf(TEXT("peace mode confirmed; caster 0x%08X wielded"), uint32(P.Caster)));
			}
			else
			{
				AskMode(Magic, EPhase::ToMagic);
			}
		}
		else if (W.ConfirmedMode != 0 && W.ConfirmedMode != P.StartMode)
		{
			DropWay(TEXT("the player took another mode"), Now);
		}
		else if (Now - P.SentAt > ModeWaitSeconds)
		{
			GiveUp(TEXT("peace mode was not confirmed"));
		}
		return;
	case EPhase::Wield:
		if (W.ConfirmedMode != 0 && W.ConfirmedMode != Peace)
		{
			DropWay(TEXT("the player took another mode"), Now);
		}
		else if (!W.bSwapPending && W.HeldCaster == P.Caster)
		{
			Log(FString::Printf(TEXT("caster held %.1f s after its wield"), Now - P.SentAt));
			AskMode(Magic, EPhase::ToMagic);
		}
		else if (Now - P.SentAt > WieldWaitSeconds)
		{
			GiveUp(TEXT("the caster's wield did not end in time"));
		}
		return;
	case EPhase::ToMagic:
		if (W.ConfirmedMode == Magic && W.HeldCaster)
		{
			Log(FString::Printf(TEXT("magic mode confirmed %.1f s after it was asked"), Now - P.SentAt));
			// The pending spell at once (no look in between), with the caster now held.
			FChoice C = P.Pending;
			C.Caster = 0;
			P.RunCaster = W.HeldCaster;
			S.Act = FAct();
			S.Act.Choice = C;
			S.Phase = EPhase::Acting;
			if (!Send(C, Now))
			{
				S.Holds.Add(HoldKey(C.Vital, C.Method), Now + HoldSeconds);
				Done(TEXT("it could not be sent"), Now);
			}
			else
			{
				Log(FString::Printf(TEXT("%s sent"), *ChoiceText(C)));
			}
		}
		else if (W.ConfirmedMode != 0 && W.ConfirmedMode != Peace && W.ConfirmedMode != Magic)
		{
			DropWay(TEXT("the player took another mode"), Now);
		}
		else if (Now - P.SentAt > ModeWaitSeconds)
		{
			GiveUp(TEXT("magic mode was not confirmed"));
		}
		return;
	case EPhase::ToPeace:
		if (W.ConfirmedMode == Peace)
		{
			S.Phase = EPhase::Restore;
			P.SentAt = Now;
			Log(TEXT("peace mode confirmed on the way back"));
			Advance(W, Now);
		}
		else if (W.ConfirmedMode != 0 && W.ConfirmedMode != Magic)
		{
			DropWay(TEXT("the player took another mode"), Now);
		}
		else if (Now - P.SentAt > ModeWaitSeconds)
		{
			DropWay(TEXT("peace mode was not confirmed"), Now);
		}
		return;
	case EPhase::Restore:
	{
		if (W.ConfirmedMode != 0 && W.ConfirmedMode != Peace)
		{
			DropWay(TEXT("the player took another mode while what was held was put back"), Now);
			return;
		}
		if (W.bSwapPending || W.ConfirmedMode == 0)
		{
			if (Now - P.SentAt > WieldWaitSeconds)
			{
				DropWay(TEXT("a wield did not end in time while what was held was put back"), Now);
			}
			return;
		}
		const auto Worn = [&W](int32 Guid)
		{
			const FACEWorldObject* O = PersonalUIShortcutAuto::Find(W, Guid);
			return O && PersonalUIShortcutAuto::IsWielded(*O, W.Player);
		};
		for (const PersonalUIBuffSequence::FHeldItem& H : P.Held)
		{
			if (!PersonalUIShortcutAuto::Find(W, H.Guid) || Worn(H.Guid))
			{
				continue;
			}
			if (P.RestoreSent == H.Guid)
			{
				if (Now - P.SentAt <= WieldWaitSeconds)
				{
					return;
				}
				Log(FString::Printf(TEXT("0x%08X was not worn again in time: passed over"), uint32(H.Guid)));
				continue;
			}
			const FACEWorldObject* O = PersonalUIShortcutAuto::Find(W, H.Guid);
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
			Log(FString::Printf(TEXT("0x%08X wielded again (at 0x%08llX)"), uint32(H.Guid), (unsigned long long)H.Location));
			return;
		}
		// The caster still in the hand that held nothing before: into the main pack.
		const bool bCasterWasHeld = P.Held.ContainsByPredicate([&P](const PersonalUIBuffSequence::FHeldItem& H) { return H.Guid == P.Caster; });
		if (P.bWielded && P.Caster && !bCasterWasHeld && Worn(P.Caster))
		{
			if (!P.bPutSent && E.PutInPack)
			{
				E.PutInPack(P.Caster);
				P.bPutSent = true;
				P.SentAt = Now;
				Log(FString::Printf(TEXT("caster 0x%08X put back in the pack"), uint32(P.Caster)));
				return;
			}
			if (P.bPutSent && Now - P.SentAt <= WieldWaitSeconds)
			{
				return;
			}
		}
		if (P.bWielded)
		{
			++S.Restores;
			Log(FString::Printf(TEXT("what was held is back, %.1f s after the way began"), Now - P.BeganAt));
		}
		P.bWielded = false;
		if (P.StartMode != Peace && P.StartMode != 0)
		{
			AskMode(P.StartMode, EPhase::ToMode);
			return;
		}
		DropWay(TEXT("back in peace mode"), Now);
		return;
	}
	case EPhase::ToMode:
		if (W.ConfirmedMode == P.StartMode)
		{
			DropWay(*FString::Printf(TEXT("back in mode %d"), P.StartMode), Now);
		}
		else if (W.ConfirmedMode != 0 && W.ConfirmedMode != Peace)
		{
			DropWay(TEXT("the player took another mode"), Now);
		}
		else if (Now - P.SentAt > ModeWaitSeconds)
		{
			DropWay(TEXT("the mode was not confirmed"), Now);
		}
		return;
	default:
		return;
	}
}

void Answer(uint32 Error, double Now)
{
	FState& S = State();
	FAct& A = S.Act;
	if (S.Phase != EPhase::Acting || !A.bWaiting)
	{
		return;
	}
	A.bWaiting = false;
	const bool bSpell = A.Choice.Action == EAction::Spell;
	if (bSpell && (Error == PersonalUIBuffSequence::ErrorFizzle || (Error == 0 && A.bFizzleHeard)))
	{
		if (A.Recasts < MaxRecasts)
		{
			++A.Recasts;
			A.NextAt = Now;
			Log(FString::Printf(TEXT("spell %d fizzled, cast again (%d of %d)"), A.Choice.Spell, A.Recasts, MaxRecasts));
			return;
		}
		Done(TEXT("it fizzled four times"), Now);
		return;
	}
	if (Error == 0)
	{
		Done(TEXT("the server's answer"), Now);
		return;
	}
	if (Error == PersonalUIBuffSequence::ErrorBusy && Now - A.FirstSentAt < BusyWaitSeconds)
	{
		A.NextAt = Now + BusyRetrySeconds;
		return;
	}
	// Missing components or mana, or any other refusal: the method is held back and the next look goes on to the next one.
	S.Holds.Add(HoldKey(A.Choice.Vital, A.Choice.Method), Now + HoldSeconds);
	Done(Error == PersonalUIBuffSequence::ErrorComponents ? TEXT("missing components: held back") : Error == PersonalUIBuffSequence::ErrorMana ? TEXT("not enough mana: held back")
		: *FString::Printf(TEXT("refused, error 0x%04X: held back"), Error), Now);
}

void Heard(const FString& Text)
{
	FState& S = State();
	if (S.Phase == EPhase::Acting && S.Act.bWaiting && Text == PersonalUIBuffSequence::FizzleLine)
	{
		S.Act.bFizzleHeard = true;
	}
}

FString VitalText(EVital V)
{
	const FFacts F = ReadFacts();
	const int32 I = int32(V);
	return FString::Printf(TEXT("%s %d of %d (%.1f%%)"), VitalName(V), F.Current[I], F.Max[I], F.Max[I] > 0 ? 100.0 * F.Current[I] / F.Max[I] : 0.0);
}

FString Describe(const FBook& Book, const PersonalUIShortcutBars::FWorld& W, double Now)
{
	const FState& S = State();
	const FFacts F = ReadFacts();
	FString Out = FString::Printf(TEXT("phase: %s; wait: %s; fight: %s; looks %d, actions %d, warnings %d, restores %d; last: %s; queue held: %s"), PhaseName(S.Phase),
		WaitName(WaitFor(W, F)), F.bFight ? TEXT("yes") : TEXT("no"), S.Looks, S.Actions, S.Warnings, S.Restores, *ChoiceText(S.Last), HoldsQueue() ? TEXT("yes") : TEXT("no"));
	for (int32 I = 0; I < NumVitals; ++I)
	{
		Out += FString::Printf(TEXT("; %s"), *FString::Printf(TEXT("%s %d of %d (%.1f%%)"), VitalName(EVital(I)), F.Current[I], F.Max[I], F.Max[I] > 0 ? 100.0 * F.Current[I] / F.Max[I] : 0.0));
	}
	for (int32 I = 0; I < Book.Slots.Num(); ++I)
	{
		const FSlot& Slot = Book.Slots[I];
		const TOptional<EVital> V = PersonalUIShortcuts::VitalOf(Slot.Kind);
		if (!V.IsSet())
		{
			continue;
		}
		FString Items;
		for (const FListItem& E : Slot.RecoveryItems)
		{
			Items += FString::Printf(TEXT("%s'%s' %s%s"), Items.IsEmpty() ? TEXT("") : TEXT(", "), *E.Name, RoleName(ERole(E.Role)), IsEntryCarried(E, W) ? TEXT("*") : TEXT(""));
		}
		FString Why;
		const FChoice C = Choose(Slot, V.GetValue(), W, F, Now, &Why);
		Out += FString::Printf(TEXT("; slot page %d place %d '%s': Autocast %s; %s; items [%s]; need now: %s; would do: %s (%s)"), I / PersonalUIShortcuts::Places + 1,
			I % PersonalUIShortcuts::Places + 1, *Slot.Title(), Slot.bAutocast ? TEXT("on") : TEXT("off"), *PersonalUIRecovery::Describe(Slot.Recovery, V.GetValue()), *Items,
			NeedsAuto(Slot, V.GetValue(), F) ? TEXT("yes") : TEXT("no"), *ChoiceText(C), *Why);
	}
	return Out;
}

void Reset()
{
	FState& S = State();
	if (const TSharedPtr<FACESession> Old = S.Heard.Pin())
	{
		Old->OnUseDone.Remove(S.DoneHandle);
		Old->OnChatMessage.Remove(S.ChatHandle);
		Old->OnAppraisal.Remove(S.AppraisalHandle);
	}
	S = FState();
}
}
