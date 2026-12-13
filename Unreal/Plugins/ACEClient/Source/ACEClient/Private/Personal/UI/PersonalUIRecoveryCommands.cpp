// New interface, automation build C: personal.UI.Recovery, the recovery functions' console verbs (the state for the log, the rule's view now).
#include "Personal/UI/PersonalUIRecovery.h"
#include "ACEClientSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Personal/UI/PersonalUIItemList.h"
#include "Personal/UI/PersonalUIRecoveryWidgets.h"
#include "Personal/UI/PersonalUIShortcutMacro.h"

namespace PersonalUIRecoveryCommands
{
	using namespace PersonalUIRecovery;
	namespace SB = PersonalUIShortcutBars;

	void Say(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Recovery %s"), *Text);
	}

	TOptional<EVital> VitalFrom(const FString& Word)
	{
		for (int32 I = 0; I < NumVitals; ++I)
		{
			if (Word.Equals(VitalName(EVital(I)), ESearchCase::IgnoreCase))
			{
				return EVital(I);
			}
		}
		return {};
	}

	void Run(const TArray<FString>& Args)
	{
		const FString Verb = Args.Num() ? Args[0].ToLower() : FString(TEXT("log"));
		const SB::FWorld W = SB::WorldFrom(SB::Client());
		const double Now = SB::ClockNow();
		const FBook& Book = SB::Book();
		if (Verb == TEXT("log"))
		{
			// The phase, what it waits for, each recovery slot with its options and items, and what it would do now.
			Say(Describe(Book, W, Now));
		}
		else if (Verb == TEXT("why") && Args.Num() > 1 && VitalFrom(Args[1]).IsSet())
		{
			// <health|stamina|mana>: what the rule would do now for the vital and why: its slot, the need, the list in force, each method.
			const EVital V = VitalFrom(Args[1]).GetValue();
			const int32 Holder = PersonalUIShortcuts::AutocastHolder(Book, PersonalUIShortcuts::EAutoKind(int32(PersonalUIShortcuts::EAutoKind::HealthRecovery) + int32(V)));
			int32 At = Holder;
			for (int32 I = 0; At == INDEX_NONE && I < Book.Slots.Num(); ++I)
			{
				At = PersonalUIShortcuts::VitalOf(Book.Slots[I].Kind) == V ? I : INDEX_NONE;
			}
			if (At == INDEX_NONE)
			{
				Say(FString::Printf(TEXT("why %s: no %s slot"), VitalName(V), FunctionName(V)));
				return;
			}
			const FSlot& Slot = Book.Slots[At];
			const FFacts F = ReadFacts();
			FString Why;
			const FChoice C = Choose(Slot, V, W, F, Now, &Why);
			Say(FString::Printf(TEXT("why %s: slot page %d place %d (Autocast %s); %s; %s; threshold %d%% (%s); Autocast's need: %s; a press: %s; the choice: %s; %s; wait: %s"), VitalName(V),
				At / PersonalUIShortcuts::Places + 1, At % PersonalUIShortcuts::Places + 1, Slot.bAutocast ? TEXT("on") : TEXT("off"), *VitalText(V),
				F.bFight ? TEXT("in a fight") : TEXT("not in a fight"), F.bFight ? Slot.Recovery.Combat : Slot.Recovery.NonCombat, F.bFight ? TEXT("Combat Threshold") : TEXT("Non-Combat Threshold"),
				NeedsAuto(Slot, V, F) ? TEXT("yes") : TEXT("no"), IsFull(F, V) ? TEXT("nothing (full)") : TEXT("one action"),
				C.IsValid() ? *FString::Printf(TEXT("%s (item 0x%08X, spell %d, caster to wield 0x%08X)"), MethodName(C.Method, V), uint32(C.Item), C.Spell, uint32(C.Caster)) : TEXT("none can act"),
				*Why, WaitName(WaitFor(W, F))));
		}
		else if (Verb == TEXT("vital") && Args.Num() > 1 && VitalFrom(Args[1]).IsSet())
		{
			// <health|stamina|mana>: the vital now, in percent of its largest value.
			Say(VitalText(VitalFrom(Args[1]).GetValue()));
		}
		else if (Verb == TEXT("vitals"))
		{
			Say(FString::Printf(TEXT("%s; %s; %s"), *VitalText(EVital::Health), *VitalText(EVital::Stamina), *VitalText(EVital::Mana)));
		}
		else if (Verb == TEXT("slot") && Args.Num() > 2 && VitalFrom(Args[2]).IsSet())
		{
			// <place 1-48> <health|stamina|mana>: a recovery slot with its first options on a place of the page shown (as the window's Save).
			const int32 Place = FCString::Atoi(*Args[1]) - 1;
			Say(FString::Printf(TEXT("slot %d: %s"), Place + 1, SB::Bind(Place, FSlot::MakeRecovery(VitalFrom(Args[2]).GetValue()), TEXT("console")) ? TEXT("bound") : TEXT("not bound")));
		}
		else if ((Verb == TEXT("option") || Verb == TEXT("method") || Verb == TEXT("item") || Verb == TEXT("move")) && Args.Num() > 2)
		{
			// option <place> combat|noncombat|emergency <percent>; method <place> normal|emergency <method key> <0|1>; move <place>
			// normal|emergency <method key> <index from 1>; item <place> <wcid> (the first carried item of that class added, as Add Selected
			// Item: its kind and vital by the rule; a kit or food whose vital is not known yet asks a quiet appraisal and is not added).
			const int32 Place = FCString::Atoi(*Args[1]) - 1;
			FSlot S = Book.At(Book.Page, Place);
			const TOptional<EVital> V = PersonalUIShortcuts::VitalOf(S.Kind);
			if (!V.IsSet())
			{
				Say(FString::Printf(TEXT("%s %d: not a recovery slot"), *Verb, Place + 1));
				return;
			}
			const FString A2 = Args[2].ToLower();
			FString What;
			if (Verb == TEXT("option") && Args.Num() > 3)
			{
				int32* T = A2 == TEXT("combat") ? &S.Recovery.Combat : A2 == TEXT("noncombat") ? &S.Recovery.NonCombat : A2 == TEXT("emergency") ? &S.Recovery.Emergency : nullptr;
				if (T)
				{
					*T = FCString::Atoi(*Args[3]);
				}
			}
			else if ((Verb == TEXT("method") || Verb == TEXT("move")) && Args.Num() > 4)
			{
				TArray<FMethodState>& L = S.Recovery.ListOf(A2 == TEXT("emergency") ? EList::Emergency : EList::Normal);
				const TOptional<EMethod> M = MethodFromKey(Args[3]);
				const int32 I = M.IsSet() ? L.IndexOfByPredicate([&M](const FMethodState& E) { return E.Method == M.GetValue(); }) : INDEX_NONE;
				if (I != INDEX_NONE && Verb == TEXT("method"))
				{
					L[I].bOn = FCString::Atoi(*Args[4]) != 0;
				}
				else if (I != INDEX_NONE)
				{
					const FMethodState E = L[I];
					L.RemoveAt(I);
					L.Insert(E, FMath::Clamp(FCString::Atoi(*Args[4]) - 1, 0, L.Num()));
				}
			}
			else if (Verb == TEXT("item"))
			{
				const int32 Wcid = FCString::Atoi(*Args[2]);
				const FACEWorldObject* O = W.Inventory.FindByPredicate([Wcid](const FACEWorldObject& I) { return I.WeenieClassId == Wcid; });
				const ERole Role = O ? RoleFor(*O, V.GetValue()) : ERole::None;
				if (!O || Role == ERole::None || S.RecoveryItems.ContainsByPredicate([O](const FListItem& E) { return EntryMatches(E, *O); }))
				{
					What = FString::Printf(TEXT("item %d not added (%s)"), Wcid, !O ? TEXT("not carried") : Role == ERole::None ? TEXT("may not be added, or its vital not known yet") : TEXT("listed already"));
				}
				else
				{
					S.RecoveryItems.Add(EntryFor(*O, V.GetValue()));
					What = FString::Printf(TEXT("'%s' 0x%08X added as %s"), *O->Name, uint32(O->Guid), RoleName(Role));
				}
			}
			Normalize(S.Recovery, V.GetValue());
			SB::BindInPlace(Place, S, TEXT("console"));
			Say(FString::Printf(TEXT("%s %d: %s%s"), *Verb, Place + 1, What.IsEmpty() ? TEXT("") : *(What + TEXT("; ")), *PersonalUIRecovery::Describe(Book.At(Book.Page, Place).Recovery, V.GetValue())));
		}
		else if (Verb == TEXT("autocast") && Args.Num() > 2)
		{
			// <place> <0|1>: the slot's Autocast row, as its menu.
			const int32 Place = FCString::Atoi(*Args[1]) - 1;
			Say(FString::Printf(TEXT("autocast %d: %s"), Place + 1, SB::SetBuffsAutocast(Book.Page, Place, FCString::Atoi(*Args[2]) != 0, TEXT("console")) ? TEXT("switched") : TEXT("not changed")));
		}
		else if (Verb == TEXT("window"))
		{
			// The open macro window's recovery function: its options as they will be saved, the list shown with its rows, its items.
			const TSharedPtr<SPersonalUIShortcutMacroWindow> Win = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
			const TSharedPtr<SPersonalUIRecoveryOptions> O = Win ? Win->GetRecoveryOptions() : nullptr;
			if (!O)
			{
				Say(TEXT("window: no recovery function chosen in an open macro window"));
				return;
			}
			FString Items;
			for (const FListItem& E : O->GetItems())
			{
				Items += FString::Printf(TEXT("%s'%s' %s"), Items.IsEmpty() ? TEXT("") : TEXT(", "), *E.Name, RoleName(ERole(E.Role)));
			}
			Say(FString::Printf(TEXT("window: %s; %s; shown: %s list, row %d selected [%s]; items [%s]"), FunctionName(O->GetVital()), *PersonalUIRecovery::Describe(O->GetOptions(), O->GetVital()),
				ListName(O->GetShownList()), O->GetSelectedRow() + 1, *FString::Join(O->RowTexts(), TEXT(", ")), *Items));
		}
		else if (Verb == TEXT("spells"))
		{
			// The highest known level of each spell method's Self spell.
			FString Out;
			for (const EMethod M : {EMethod::StaminaToHealth, EMethod::ManaToHealth, EMethod::HealSelf, EMethod::RevitalizeSelf, EMethod::StaminaToMana})
			{
				Out += FString::Printf(TEXT("%s%s: %d"), Out.IsEmpty() ? TEXT("") : TEXT("; "), SpellFamily(M), SpellFor(M, W.KnownSpells));
			}
			Say(TEXT("spells: ") + Out);
		}
		else
		{
			Say(TEXT("verbs: log; why <health|stamina|mana>; vital <health|stamina|mana>; vitals; spells; window; slot <place> <vital>; option <place> combat|noncombat|emergency <percent>; method <place> normal|emergency <method> <0|1>; move <place> normal|emergency <method> <index>; item <place> <wcid>; autocast <place> <0|1>"));
		}
	}

	FAutoConsoleCommand Command(TEXT("personal.UI.Recovery"),
		TEXT("New interface, automation build C: the recovery functions. log (the phase, what it waits for, the fight, each recovery slot with its options, its items and what it would do now); "
			"why <health|stamina|mana> (the vital's slot, its percent, the threshold in force, the list in force and why each method can or cannot act); vital <health|stamina|mana>; vitals; "
			"spells (the highest known level of each Self spell it casts); window (the open macro window's recovery options and items). For a test run on the page shown: slot <place> <vital>; option <place> combat|noncombat|emergency <percent>; "
			"method <place> normal|emergency <method key> <0|1>; move <place> normal|emergency <method key> <index>; item <place> <wcid>; autocast <place> <0|1>."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Run));
}
