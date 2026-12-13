// New interface, automation build 3: personal.UI.Buffs, the Buff Sequence's console verbs (the state for the log, and a test run's helpers).
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalUIShortcutAuto.h"

namespace PersonalUIBuffSequenceCommands
{
	using namespace PersonalUIBuffSequence;
	namespace SB = PersonalUIShortcutBars;

	void Say(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Buffs %s"), *Text);
	}

	/**
	 * Automation build 3 changes, for a test run: what the server says of the item spells. Once asked for (the armor verb), the
	 * session's appraisal replies are logged with the enchantments they carry (the spell ids with the high bit), and the chat lines of
	 * an own cast ("You cast ...") as they come.
	 */
	TWeakPtr<FACESession> Heard;
	FDelegateHandle AppraisalHandle;
	FDelegateHandle ChatHandle;

	void Listen(UACEClientSubsystem* C)
	{
		const TSharedPtr<FACESession> S = C ? C->GetSession() : nullptr;
		if (!S || Heard.Pin() == S)
		{
			return;
		}
		if (const TSharedPtr<FACESession> Old = Heard.Pin())
		{
			Old->OnAppraisal.Remove(AppraisalHandle);
			Old->OnChatMessage.Remove(ChatHandle);
		}
		Heard = S;
		AppraisalHandle = S->OnAppraisal.AddLambda([](const FACEAppraisalInfo& Info)
		{
			FString Active;
			int32 Others = 0;
			for (const int32 Entry : Info.SpellBookEntries)
			{
				if (uint32(Entry) & 0x80000000u)
				{
					Active += FString::Printf(TEXT("%s%d"), Active.IsEmpty() ? TEXT("") : TEXT(", "), int32(uint32(Entry) & 0x7FFFFFFFu));
				}
				else
				{
					++Others;
				}
			}
			UACEClientSubsystem* Client = SB::Client();
			const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
			const FACEWorldObject* Object = Session ? Session->GetWorldObjects().Find(Info.ObjectGuid) : nullptr;
			Say(FString::Printf(TEXT("appraisal of 0x%08X '%s': enchantments on it: %s; %d spell(s) of its own"), uint32(Info.ObjectGuid), Object ? *Object->Name : TEXT("?"),
				Active.IsEmpty() ? TEXT("none") : *Active, Others));
		});
		ChatHandle = S->OnChatMessage.AddLambda([](const FString& Text, const FString&, int32)
		{
			if (Text.StartsWith(TEXT("You cast "), ESearchCase::CaseSensitive))
			{
				Say(FString::Printf(TEXT("heard: %s"), *Text));
			}
		});
	}

	void Run(const TArray<FString>& Args)
	{
		const FString Verb = Args.Num() ? Args[0].ToLower() : FString(TEXT("log"));
		const int32 Place = Args.Num() > 1 ? FCString::Atoi(*Args[1]) - 1 : INDEX_NONE;
		UACEClientSubsystem* C = SB::Client();
		const SB::FWorld W = SB::WorldFrom(C);
		const double Now = SB::ClockNow();
		if (Verb == TEXT("log"))
		{
			Say(Describe(SB::Book(), W, Now));
			// The essence's Autocast: the selection and whether one own action at it counts.
			Say(FString::Printf(TEXT("selected 0x%08X, %s, last own attack at it %s; the essence's enemy rule: %s"), uint32(W.Selected),
				W.bSelectedEnemy ? TEXT("a creature that can be attacked") : TEXT("no enemy"),
				W.SelectedAttackAt > 0.0 ? *FString::Printf(TEXT("%.1f s ago"), PersonalCreatureWatch::Now() - W.SelectedAttackAt) : TEXT("never"),
				PersonalUIShortcutAuto::IsEngaged(W, Now) ? TEXT("met") : TEXT("not met")));
		}
		else if (Verb == TEXT("bind") && Place != INDEX_NONE)
		{
			// <place 1-48>: Auto Buff on a place of the page shown, as the macro window's button.
			Say(FString::Printf(TEXT("bind place %d: %s"), Place + 1, SB::BindBuffs(Place, TEXT("console")) ? TEXT("bound") : TEXT("not bound")));
		}
		else if (Verb == TEXT("autocast") && Args.Num() > 2)
		{
			// <place> <0|1>: the slot's Autocast row, as its menu.
			Say(FString::Printf(TEXT("autocast place %d: %s"), Place + 1, SB::SetBuffsAutocast(SB::Book().Page, Place, FCString::Atoi(*Args[2]) != 0, TEXT("console")) ? TEXT("switched") : TEXT("not changed")));
		}
		else if (Verb == TEXT("idle") && Args.Num() > 2)
		{
			// <place> <0|1>: the slot's Buff While Idle row, as its menu (only with Autocast on).
			Say(FString::Printf(TEXT("idle place %d: %s"), Place + 1, SB::SetBuffsIdle(SB::Book().Page, Place, FCString::Atoi(*Args[2]) != 0, TEXT("console")) ? TEXT("switched") : TEXT("not changed")));
		}
		else if (Verb == TEXT("press") && Place != INDEX_NONE)
		{
			// <place>: what a press on the slot does while it runs (the slot widget's press): the running slot stops.
			const bool bRuns = SB::IsSlotRunning() && SB::RunningSlotPlace() == Place;
			if (bRuns)
			{
				SB::StopRunningSlot(TEXT("its slot, press"));
			}
			Say(FString::Printf(TEXT("press place %d: %s"), Place + 1, bRuns ? TEXT("stopped") : TEXT("nothing runs on it")));
		}
		else if (Verb == TEXT("shift") && Args.Num() > 1)
		{
			// <seconds> | newest <seconds> | off: every buff's time left read as so many seconds less; newest: so that, of the buffs of
			// the Auto Buff slots' runs on the page shown, the one with the most time left reads <seconds>.
			double Shift = 0.0;
			if (Args[1].ToLower() == TEXT("newest") && Args.Num() > 2)
			{
				SetTestShift(0.0);
				double Newest = -1.0;
				const FFacts Facts = ReadFacts();
				for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
				{
					if (SB::Book().Shown(P).Kind != PersonalUIShortcuts::EKind::Buffs)
					{
						continue;
					}
					for (const int32 Entry : RunList(SB::Book().Shown(P), W))
					{
						const int32 Spell = IsItemEntry(Entry) ? 0 : Entry;
						const FSpell Read = SpellOf(Spell);
						const double Left = Read.IsArmorBuff() ? ItemLeft(SB::Book(), Spell) : BuffLeft(Read, Facts.Enchantments);
						Newest = Left == MAX_dbl ? Newest : FMath::Max(Newest, Left);
					}
				}
				Shift = Newest - FCString::Atod(*Args[2]);
			}
			else if (Args[1].ToLower() != TEXT("off"))
			{
				Shift = FCString::Atod(*Args[1]);
			}
			SetTestShift(Shift);
			Say(FString::Printf(TEXT("shift: %.0f s"), TestShift()));
		}
		else if (Verb == TEXT("select") && Args.Num() > 1 && C)
		{
			// <wcid> | none: the nearest-listed creature of that class in the world selected (the last one found), or nothing.
			const TSharedPtr<FACESession> S = C->GetSession();
			const int32 Wcid = FCString::Atoi(*Args[1]);
			int32 Guid = 0;
			if (S && Wcid > 0)
			{
				for (const TPair<int32, FACEWorldObject>& Pair : S->GetWorldObjects())
				{
					if (Pair.Value.WeenieClassId == Wcid && Pair.Value.ContainerId == 0 && Pair.Value.WielderId == 0 && !Pair.Value.IsCorpse())
					{
						Guid = Pair.Key;
					}
				}
			}
			C->SelectObject(Guid);
			Say(FString::Printf(TEXT("select %s: 0x%08X"), *Args[1], uint32(Guid)));
		}
		else if (Verb == TEXT("mode") && Args.Num() > 1 && C)
		{
			// peace|melee|missile|magic: the combat mode asked of the server.
			const FString M = Args[1].ToLower();
			const int32 Mode = M == TEXT("melee") ? int32(ACECombatMode::Melee) : M == TEXT("missile") ? int32(ACECombatMode::Missile) : M == TEXT("magic") ? int32(ACECombatMode::Magic)
				: int32(ACECombatMode::NonCombat);
			C->SendChangeCombatMode(Mode);
			Say(FString::Printf(TEXT("mode %s asked"), *M));
		}
		else if (Verb == TEXT("item") && Args.Num() > 2)
		{
			// <place> <wcid>: the first carried item of that class on a place of the page shown.
			const int32 Wcid = FCString::Atoi(*Args[2]);
			const FACEWorldObject* Item = W.Inventory.FindByPredicate([Wcid](const FACEWorldObject& O) { return O.WeenieClassId == Wcid; });
			Say(FString::Printf(TEXT("item place %d: %d 0x%08X %s"), Place + 1, Wcid, uint32(Item ? Item->Guid : 0), Item && SB::BindItem(Place, Item->Guid, TEXT("console")) ? TEXT("bound") : TEXT("not bound")));
		}
		else if (Verb == TEXT("caster"))
		{
			// caster: with no caster held, the first carried one is used (wielded); caster off: the held one is used (put away).
			const bool bOff = Args.Num() > 1 && Args[1].ToLower() == TEXT("off");
			const FACEWorldObject* Carried = W.Inventory.FindByPredicate([](const FACEWorldObject& O) { return (O.ItemType & ACEItemType::Caster) != 0; });
			const int32 Use = bOff ? W.HeldCaster : (W.HeldCaster == 0 && Carried ? Carried->Guid : 0);
			if (Use != 0 && SB::UseCalls().UseItem)
			{
				SB::UseCalls().UseItem(Use);
			}
			Say(FString::Printf(TEXT("caster%s: held 0x%08X, a carried one 0x%08X (class %d); used 0x%08X"), bOff ? TEXT(" off") : TEXT(""), uint32(W.HeldCaster), uint32(Carried ? Carried->Guid : 0),
				Carried ? Carried->WeenieClassId : 0, uint32(Use)));
		}
		else if (Verb == TEXT("armor") && C)
		{
			// The worn clothing and armor, each appraised quietly: the replies (and from now on the own casts' chat lines) go to the log.
			Listen(C);
			const TSharedPtr<FACESession> S = C->GetSession();
			int32 N = 0;
			if (S)
			{
				for (const TPair<int32, FACEWorldObject>& Pair : S->GetWorldObjects())
				{
					if (Pair.Value.WielderId == W.Player && W.Player != 0 && (Pair.Value.ItemType & (ACEItemType::Armor | ACEItemType::Clothing)) != 0)
					{
						Say(FString::Printf(TEXT("worn: 0x%08X '%s' (class %d, item type 0x%X)"), uint32(Pair.Key), *Pair.Value.Name, Pair.Value.WeenieClassId, Pair.Value.ItemType));
						C->RequestBackgroundAppraisal(Pair.Key);
						++N;
					}
				}
			}
			Say(FString::Printf(TEXT("armor: %d worn piece(s) appraised"), N));
		}
		else if (Verb == TEXT("itemleft") && Args.Num() > 2)
		{
			// <spell> <seconds> (or, as before the second changes, <place> <spell> <seconds>; the place is not used): the sequences' own
			// cast of an item spell read as ending in so many seconds (kept for the character, as a cast is).
			const int32 First = Args.Num() > 3 ? 2 : 1;
			const int32 Spell = FCString::Atoi(*Args[First]);
			SB::NoteItemCast(Spell, FCString::Atod(*Args[First + 1]));
			Say(FString::Printf(TEXT("itemleft spell %d: %.0f s left"), Spell, ItemLeft(SB::Book(), Spell)));
		}
		else if (Verb == TEXT("wear") && Args.Num() > 1)
		{
			// <wcid>: the first carried item of that class that is not worn is used (put on).
			const int32 Wcid = FCString::Atoi(*Args[1]);
			const FACEWorldObject* Item = W.Inventory.FindByPredicate([Wcid](const FACEWorldObject& O) { return O.WeenieClassId == Wcid && O.WielderId == 0; });
			if (Item && SB::UseCalls().UseItem)
			{
				SB::UseCalls().UseItem(Item->Guid);
			}
			Say(FString::Printf(TEXT("wear %d: 0x%08X %s"), Wcid, uint32(Item ? Item->Guid : 0), Item ? TEXT("used") : TEXT("not carried")));
		}
		else if (Verb == TEXT("relog") && C)
		{
			// Out to character selection and in again with the same character (the client stays open).
			const int32 Player = C->GetPlayerGuid();
			if (C->GetSessionState() != EACESessionState::InWorld || !Player)
			{
				Say(TEXT("relog: not in the world"));
				return;
			}
			C->Logout();
			Say(FString::Printf(TEXT("relog: logged out, character 0x%08X"), uint32(Player)));
			const double Start = FPlatformTime::Seconds();
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Player, Start, Since = 0.0](float) mutable
			{
				UACEClientSubsystem* Client = SB::Client();
				const double At = FPlatformTime::Seconds();
				if (!Client || At - Start > 90.0)
				{
					Say(TEXT("relog: gave up (no character selection in 90 s)"));
					return false;
				}
				const bool bAtSelection = Client->GetSessionState() == EACESessionState::CharacterSelect && Client->GetCharacters().Num() > 0;
				Since = bAtSelection ? (Since > 0.0 ? Since : At) : 0.0;
				if (!bAtSelection || At - Since < 3.0)
				{
					return true;
				}
				Say(FString::Printf(TEXT("relog: entering the world again: %s"), Client->EnterWorld(Player) ? TEXT("asked") : TEXT("refused")));
				return false;
			}), 0.5f);
		}
		else if (Verb == TEXT("chat") && Args.Num() > 1)
		{
			// Second changes: <text>: one chat command (/ or @ first) sent as a macro's command is, with no keys typed (for a run where
			// the game window cannot be brought to the front).
			FString Text;
			for (int32 I = 1; I < Args.Num(); ++I)
			{
				Text += (I > 1 ? TEXT(" ") : TEXT("")) + Args[I];
			}
			const bool bSent = SB::UseCalls().Dispatch && SB::UseCalls().Dispatch(Text);
			Say(FString::Printf(TEXT("chat '%s': %s"), *Text, bSent ? TEXT("sent") : TEXT("not sent")));
		}
		else if (Verb == TEXT("spell") && Args.Num() > 1)
		{
			// <spell id>: what the rule reads of a spell.
			const int32 Id = FCString::Atoi(*Args[1]);
			const FSpell S = SpellOf(Id);
			Say(FString::Printf(TEXT("spell %d: %s, school %d, category %d, power %d, flags 0x%X, duration %.0f s: %s; %s"), Id, S.bFound ? TEXT("in the table") : TEXT("not in the table"), S.School,
				S.Category, S.Power, S.Flags, S.Duration, S.IsSelfBuff() ? TEXT("a self buff") : S.IsArmorBuff() ? TEXT("a bane or Impenetrability, cast on the worn armor") : TEXT("not cast in a sequence"), W.KnownSpells.Contains(Id) ? TEXT("known") : TEXT("not known")));
		}
		else if (Verb == TEXT("plan"))
		{
			// Plan 51, for a test run: what the planner reads (the school skills, the known spells, the item held) and each family with its
			// level now (0: none castable).
			namespace P = PersonalUIAutoBuffPlan;
			const P::FCharacter Ch = CharacterOf(W);
			FString Skills;
			for (const int32 Skill : {31, 32, 33, 34, 43, 16})
			{
				const P::FSkill* Each = Ch.Skills.Find(Skill);
				Skills += FString::Printf(TEXT(" %d:%s"), Skill, Each ? *FString::Printf(TEXT("class %d current %d"), Each->Advancement, Each->Current) : TEXT("none"));
			}
			Say(FString::Printf(TEXT("plan: %d skills read,%s; %d spells known; held %d"), Ch.Skills.Num(), *Skills, Ch.Known.Num(), int32(Ch.Held)));
			for (const P::FFamily& F : P::Families(Ch))
			{
				const int32 Level = P::LevelFor(F, Ch);
				Say(FString::Printf(TEXT("plan: %s: %d '%s'"), *P::Describe(F), Level, Level ? *P::NameOf(Level) : TEXT("")));
			}
		}
		else if (Verb == TEXT("enchantments") && C)
		{
			// Plan 51, for a test run: the character's active enchantments, the cooldowns too: spell, category, power, duration, caster.
			for (const FACEActiveEnchantment& E : C->GetActiveEnchantments(true))
			{
				Say(FString::Printf(TEXT("enchantment: spell %d, category %d, power %d, duration %.0f s, start %.0f, caster 0x%08X%s%s%s"), E.SpellId, E.SpellCategory, E.PowerLevel,
					E.Duration, E.StartTime, uint32(E.CasterGuid), E.bBeneficial ? TEXT(", beneficial") : TEXT(""), E.bCooldown ? TEXT(", a cooldown") : TEXT(""), E.bVitae ? TEXT(", vitae") : TEXT("")));
			}
		}
		else
		{
			Say(TEXT("verbs: log; plan; enchantments; bind <place>; autocast <place> <0|1>; idle <place> <0|1>; press <place>; shift <seconds>|newest <seconds>|off; select <wcid>|none; mode peace|melee|missile|magic; item <place> <wcid>; caster [off]; spell <id>; armor; itemleft <spell> <seconds>; wear <wcid>; relog; chat <text>"));
		}
	}

	FAutoConsoleCommand Command(TEXT("personal.UI.Buffs"),
		TEXT("New interface, automation build 3: Auto Buff (plan 51). log (what runs, the Autocast mark, what it waits for, the fight, each Auto Buff slot with its run's list and their time left; "
			"the essence's enemy rule). For a test run: bind <place 1-48> (Auto Buff on a place of the page shown); autocast <place> <0|1>; idle <place> <0|1> (Buff While Idle); press <place> (a press on the running slot: it stops); "
			"shift <seconds>|newest <seconds>|off (every buff's time left read as that much less, or so that the newest reads <seconds>); select <wcid>|none (a creature of that class selected); "
			"mode peace|melee|missile|magic; item <place> <wcid> (a carried item of that class on a place); caster (a carried caster wielded when none is held), caster off (the held one put away); "
			"spell <id> (what the self buff rule reads of a spell). Automation build 3 changes: armor (the worn pieces appraised quietly, the replies' enchantments and the own casts' chat lines logged); "
			"itemleft <spell> <seconds> (the sequences' own cast of an item spell read as ending in so many seconds; kept per character); wear <wcid> (a carried item of that class put on); relog (out to character selection and in again with the same character)."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&Run));
}
