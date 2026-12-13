// Research into the weapon swap (2026-12-04): the scripted swaps. personal.SwapTrace.Run queues steps that run one after another inside
// the client, so the presses come at exact times and each swap gets its note in the trace (PersonalSwapTrace). Nothing here runs unless
// the command is used.
//   say <chat command>          a chat command as typed (/ci, /create, ...), through his own dispatch
//   wait <ms>
//   set <console command>       run when the queue reaches it (a test switch, personal.NewInterface 0)
//   setup [bowA bowB crossbow arrow quarrel sword wand [arrowB]]   class ids (306 307 312 300 305 351 4799): the carried items bound on
//                               page 8, row 1 slots 1 to 5 (bow A, bow B, crossbow, sword, wand), row 2 above them the arrows, the arrows
//                               (or arrowB, another class of arrows for bow B), the quarrels; Autocast and Autofill Spirit off
//   target <class id>           the attack target's class: the one near is selected; with none it is made with /create
//   swaps <label> a|b|c|w <count> <ms>|fast [attack] [his]
//                               a: bow A and bow B, b: bow A and the crossbow, c: bow A and the sword, w: bow A and the wand. It starts
//                               from bow A with its arrows in missile mode and presses the two slots in turn. fast: the next press as soon
//                               as one is taken. attack: an attack asked after each swap and every 2.5 s. his: the item used by his own path (the
//                               Action Deck's item use, as a double click in his inventory), not the slot.
//   mode peace|melee|missile|magic   that mode asked of the server
//   use <class id>              the carried item of that class used by his own item use (as a double click in his inventory)
//   note <words>                the state now, written to the trace
//   quit                        the client leaves the world and closes (personal.Quit) when the queue reaches it
//   stop                        the queue emptied, the run ended
// Each swap's note is written right before the next press (after the last one: after the interval, at least 6 s): the modes, the worn
// weapon and ammunition, whether it is in the hand and drawn, and how long the swap took from the press to the confirmed mode. A swap
// that ended in peace mode is counted and the mode asked again before the next press.
// The swap's fix (2026-12-04): setup binds the largest stack of a class; while the own sequence runs a slot is pressed also when its
// weapon is still worn or the sequence's swap is pending (the press is kept or dropped). The fix's runs with peace first for sword
// and wand (cp_*, wp_*) used a test switch that has become the rule and is gone.
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Mods/ACELedger.h"
#include "Personal/UI/PersonalSwapTrace.h"
#include "Personal/UI/PersonalUIShortcutAuto.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "UI/ACEUIGameplayBinder.h"

namespace PersonalSwapRunData
{
	using PersonalSwapTrace::FState;

	enum class EKind : uint8 { Say, Wait, Set, Setup, Target, Swaps, Quit, Mode, Use, Note };

	struct FStep
	{
		EKind Kind = EKind::Wait;
		FString Text;
		double Ms = 0.0;
		TArray<int32> Classes;
		FString Label;
		TCHAR Case = TEXT('a');
		int32 Swaps = 0;
		double IntervalMs = 0.0;
		bool bFast = false;
		bool bAttack = false;
		bool bHis = false;
	};

	enum class EPhase : uint8 { Idle, PrepPeace, PrepWeapon, PrepAmmo, PrepMode, PrepSettle, Press, Recover, RecoverPeace, RecoverAgain, RecoverSettle, EndWait, PeaceAsk, PeaceSettle };

	struct FKit
	{
		int32 BowA = 0;
		int32 BowB = 0;
		int32 Crossbow = 0;
		int32 Arrow = 0;
		int32 Quarrel = 0;
		int32 Sword = 0;
		int32 Wand = 0;
		/** The ammunition above bow B: the arrows, or another class of arrows (setup's eighth id). */
		int32 ArrowB = 0;
	};

	struct FRun
	{
		FStep Step;
		EPhase Phase = EPhase::Idle;
		bool bEntered = false;
		int32 PrepTries = 0;
		/** When the mode request still open went out (the session's pending mode turned on). */
		double ModeAskedAt = 0.0;
		int32 LastPendingMode = 0;
		int32 LastConfirmed = 0;
		double Since = 0.0;
		double Last = 0.0;
		int32 ItemA = 0;
		int32 ItemB = 0;
		int32 PlaceA = 0;
		int32 PlaceB = 0;
		int32 ModeB = 0;
		int32 Taken = 0;
		double NextPress = 0.0;
		double EndAt = 0.0;
		bool bNoted = true;
		bool bRefusedThis = false;
		/** The swap in flight: what it should end with, when it was pressed, when it was first complete. */
		int32 ExpectedItem = 0;
		int32 ExpectedMode = 0;
		double PressAt = 0.0;
		double OkMs = -1.0;
		/** Since the press: the time the mode was the expected missile mode with the launcher worn, and of it the time the worn
		 * ammunition was drawn, another ammunition was drawn, another had the player as parent. */
		double MsMode = 0.0;
		double MsWornDrawn = 0.0;
		double MsOtherDrawn = 0.0;
		double MsOtherInHand = 0.0;
		int32 OutOfCombat = 0;
		int32 OtherMode = 0;
		int32 Unsettled = 0;
		int32 WrongWeapon = 0;
		int32 NoAmmo = 0;
		int32 HandOld = 0;
		int32 HandNone = 0;
		int32 InHandPeace = 0;
		int32 Refused = 0;
		int32 Skipped = 0;
		/** Faults after which the mode asked again got no answer from the server in 3 s (then peace mode, then the mode again). */
		int32 NotAnswered = 0;
		int32 FirstFault = 0;
		TArray<double> Durations;
	};

	struct FRunner
	{
		TArray<FStep> Queue;
		FTSTicker::FDelegateHandle Ticker;
		double WaitUntil = 0.0;
		FKit Kit;
		int32 TargetClass = 0;
		int32 Target = 0;
		double NextCreate = 0.0;
		double NextAttack = 0.0;
		FRun Run;
	};

	FRunner& Runner()
	{
		static FRunner R;
		return R;
	}

	void Say(const FString& Text)
	{
		PersonalSwapTrace::Line(TEXT("run: ") + Text);
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: SwapRun: %s"), *Text);
	}

	const TCHAR* ModeName(int32 Mode)
	{
		return Mode == 1 ? TEXT("peace") : Mode == 2 ? TEXT("melee") : Mode == 4 ? TEXT("missile") : Mode == 8 ? TEXT("magic") : TEXT("none");
	}

	UACEClientSubsystem* Client()
	{
		return PersonalUIShortcutBars::Client();
	}

	bool Dispatch(const FString& Command)
	{
		UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder();
		const bool bSent = B && B->DispatchActionDeckCommand(Command);
		Say(FString::Printf(TEXT("chat command '%s': %s"), *Command, bSent ? TEXT("sent") : TEXT("not sent")));
		return bSent;
	}

	/**
	 * The carried item of a class: the largest stack (the swap's fix runs: the attack runs use up a stack, and a fresh one is made
	 * before each group), among equal ones the lowest id (as a slot picks it), or 0.
	 */
	int32 Carried(int32 ClassId)
	{
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		int32 Best = 0;
		int32 BestStack = 0;
		if (Session && ClassId)
		{
			const TMap<int32, FACEWorldObject>& Objects = Session->GetWorldObjects();
			for (const TPair<int32, FACEWorldObject>& Pair : Objects)
			{
				if (Pair.Value.WeenieClassId != ClassId || !ACELedger::IsOwned(Pair.Value, C->GetPlayerGuid(), Objects))
				{
					continue;
				}
				const int32 Stack = FMath::Max(1, Pair.Value.StackSize);
				if (!Best || Stack > BestStack || (Stack == BestStack && uint32(Pair.Key) < uint32(Best)))
				{
					Best = Pair.Key;
					BestStack = Stack;
				}
			}
		}
		return Best;
	}

	void Setup(const TArray<int32>& Classes)
	{
		namespace SB = PersonalUIShortcutBars;
		static const int32 Defaults[] = {306, 307, 312, 300, 305, 351, 4799};
		auto ClassAt = [&Classes](int32 I) { return Classes.IsValidIndex(I) && Classes[I] > 0 ? Classes[I] : Defaults[I]; };
		FKit& K = Runner().Kit;
		K.BowA = Carried(ClassAt(0));
		K.BowB = Carried(ClassAt(1));
		K.Crossbow = Carried(ClassAt(2));
		K.Arrow = Carried(ClassAt(3));
		K.Quarrel = Carried(ClassAt(4));
		K.Sword = Carried(ClassAt(5));
		K.Wand = Carried(ClassAt(6));
		K.ArrowB = Classes.IsValidIndex(7) && Classes[7] > 0 ? Carried(Classes[7]) : K.Arrow;
		SB::SetMenuShown(true, TEXT("swap run"));
		SB::SetPage(PersonalUIShortcuts::Pages - 1, TEXT("swap run"));
		if (SB::Rows() < 2)
		{
			SB::SetRows(2);
		}
		const TPair<FIntPoint, int32> Binds[] = {
			{FIntPoint(0, 0), K.BowA}, {FIntPoint(1, 0), K.Arrow}, {FIntPoint(0, 1), K.BowB}, {FIntPoint(1, 1), K.ArrowB},
			{FIntPoint(0, 2), K.Crossbow}, {FIntPoint(1, 2), K.Quarrel}, {FIntPoint(0, 3), K.Sword}, {FIntPoint(0, 4), K.Wand}};
		for (const TPair<FIntPoint, int32>& Bind : Binds)
		{
			const bool bBound = Bind.Value && SB::BindItem(PersonalUIShortcuts::PlaceOf(Bind.Key.X, Bind.Key.Y), Bind.Value, TEXT("swap run"));
			Say(FString::Printf(TEXT("setup: row %d slot %d: %s%s"), Bind.Key.X + 1, Bind.Key.Y + 1, *PersonalSwapTrace::ItemWords(Bind.Value), bBound ? TEXT("") : TEXT(" (not bound)")));
		}
		// Autocast and Autofill Spirit off on every page (the run folder's copy of the slots): an essence used by itself would disturb the runs.
		for (int32 Page = 0; Page < PersonalUIShortcuts::Pages; ++Page)
		{
			for (int32 Place = 0; Place < PersonalUIShortcuts::Places; ++Place)
			{
				const PersonalUIShortcuts::FSlot Slot = SB::Book().At(Page, Place);
				if (Slot.bAutocast)
				{
					SB::SetEssenceRow(Page, Place, true, false, TEXT("swap run"));
				}
				if (Slot.bAutofill)
				{
					SB::SetEssenceRow(Page, Place, false, false, TEXT("swap run"));
				}
				if (Slot.bAutocast || Slot.bAutofill)
				{
					Say(FString::Printf(TEXT("setup: essence rows off on page %d, place %d"), Page + 1, Place + 1));
				}
			}
		}
		const UACEClientSubsystem* C = Client();
		Say(FString::Printf(TEXT("setup: Auto Repeat Attack is %s (left as found); state: %s"), C && C->IsCharacterOptionSet(0x00) ? TEXT("on") : TEXT("off"),
			*PersonalSwapTrace::Describe(PersonalSwapTrace::Read())));
	}

	/** The attack target: the selected one while it lives, else one of the class near, else one made (at most every 4 s). */
	void KeepTarget(double Now)
	{
		FRunner& R = Runner();
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (!Session || !R.TargetClass)
		{
			return;
		}
		const TMap<int32, FACEWorldObject>& Objects = Session->GetWorldObjects();
		auto IsTarget = [&R](const FACEWorldObject& O)
		{
			return O.WeenieClassId == R.TargetClass && (O.ItemType & ACEItemType::Creature) != 0 && !O.IsCorpse() && O.bHasPosition;
		};
		const FACEWorldObject* Have = Objects.Find(R.Target);
		if (!Have || !IsTarget(*Have))
		{
			R.Target = 0;
			for (const TPair<int32, FACEWorldObject>& Pair : Objects)
			{
				if (IsTarget(Pair.Value) && uint32(Pair.Key) > uint32(R.Target))
				{
					R.Target = Pair.Key;
				}
			}
			if (R.Target)
			{
				Say(FString::Printf(TEXT("target: %s"), *PersonalSwapTrace::ItemWords(R.Target)));
			}
		}
		if (!R.Target)
		{
			if (Now >= R.NextCreate)
			{
				R.NextCreate = Now + 4.0;
				Dispatch(FString::Printf(TEXT("/create %d"), R.TargetClass));
			}
			return;
		}
		if (C->GetSelectedObject().Guid != R.Target)
		{
			C->SelectObject(R.Target);
		}
	}

	void EnterPhase(EPhase Phase, double Now)
	{
		FRun& R = Runner().Run;
		R.Phase = Phase;
		R.bEntered = false;
		R.Since = Now;
	}

	void Abort(const TCHAR* Why)
	{
		FRun& R = Runner().Run;
		Say(FString::Printf(TEXT("%s: ended early (%s) after %d presses; state: %s"), *R.Step.Label, Why, R.Taken, *PersonalSwapTrace::Describe(PersonalSwapTrace::Read())));
		R.Phase = EPhase::Idle;
	}

	bool AmmoFits(const FState& W)
	{
		return W.Ammo != 0 && (W.AmmoKind & W.LauncherKind) != 0;
	}

	bool WeaponIs(const FState& W, int32 Item, int32 Mode)
	{
		return (Mode == 4 ? W.Launcher : W.Weapon) == Item;
	}

	/** The note of the swap in flight, from the state right before the next press. True when it ended in peace mode. */
	bool Note(const FState& W, double Now)
	{
		FRun& R = Runner().Run;
		const bool bBusy = W.SwapItem != 0 || W.OwnStep != 0;
		const bool bSettled = !bBusy && W.PendingMode == 0;
		const bool bWeapon = WeaponIs(W, R.ExpectedItem, R.ExpectedMode);
		const bool bLauncher = R.ExpectedMode == 4;
		const bool bFits = !bLauncher || AmmoFits(W);
		// Out of combat mode: the server's mode or the client's own is peace with nothing of the swap still running. A mode request
		// sent less than 1.2 s ago may still be answered (the answers seen take 0.05 to 0.3 s): not settled then.
		const bool bAsking = W.PendingMode != 0 && Now - R.ModeAskedAt < 1.2;
		const bool bDropped = !bBusy && !bAsking && (W.ServerMode == 1 || W.ClientMode == 1);
		const bool bOtherMode = !bDropped && bSettled && W.Confirmed != R.ExpectedMode;
		const bool bHandOld = bLauncher && R.MsOtherDrawn > 100.0;
		const bool bHandNone = bLauncher && !bHandOld && R.MsMode >= 1500.0 && R.MsWornDrawn <= 0.0;
		const bool bInHandPeace = bDropped && (W.InHand.Num() > 0 || W.Drawn.Num() > 0);
		R.OutOfCombat += bDropped;
		R.OtherMode += bOtherMode;
		R.Unsettled += !bDropped && !bSettled;
		R.WrongWeapon += bSettled && !bWeapon;
		R.NoAmmo += bSettled && bWeapon && !bFits;
		R.HandOld += bHandOld;
		R.HandNone += bHandNone;
		R.InHandPeace += bInHandPeace;
		if (R.OkMs >= 0.0)
		{
			R.Durations.Add(R.OkMs);
		}
		const bool bFault = bDropped || bOtherMode || bHandOld || bHandNone || (bSettled && (!bWeapon || !bFits));
		if (bFault && !R.FirstFault)
		{
			R.FirstFault = R.Taken;
		}
		Say(FString::Printf(TEXT("%s swap %d/%d note, %.0f ms after the press: %s%s%s%s%s%s%s%s| to the confirmed mode %s ms | in missile mode %.0f ms, worn ammunition drawn %.0f ms, another drawn %.0f ms, another with the player as parent %.0f ms | %s"),
			*R.Step.Label, R.Taken, R.Step.Swaps, (Now - R.PressAt) * 1000.0,
			bFault ? TEXT("") : bSettled ? TEXT("as expected ") : TEXT(""),
			bDropped ? TEXT("OUT OF COMBAT MODE ") : TEXT(""),
			bOtherMode ? TEXT("OTHER MODE ") : TEXT(""),
			!bDropped && !bSettled ? TEXT("not settled ") : TEXT(""),
			bSettled && !bWeapon ? TEXT("WEAPON NOT WORN ") : TEXT(""),
			bSettled && bWeapon && !bFits ? TEXT("NO FITTING AMMUNITION WORN ") : TEXT(""),
			bHandOld ? TEXT("ANOTHER AMMUNITION DRAWN ") : bHandNone ? TEXT("NO AMMUNITION DRAWN ") : TEXT(""),
			bInHandPeace ? TEXT("AMMUNITION IN THE HAND IN PEACE MODE ") : TEXT(""),
			R.OkMs >= 0.0 ? *FString::Printf(TEXT("%.0f"), R.OkMs) : TEXT("never"),
			R.MsMode, R.MsWornDrawn, R.MsOtherDrawn, R.MsOtherInHand, *PersonalSwapTrace::Describe(W)));
		return bDropped;
	}

	void Summary(const FState& W)
	{
		FRun& R = Runner().Run;
		R.Durations.Sort();
		const int32 N = R.Durations.Num();
		const bool bPeaceHand = W.InHand.Num() > 0 || W.Drawn.Num() > 0;
		Say(FString::Printf(TEXT("%s SUMMARY: swaps %d; out of combat mode %d; another mode %d; not settled at the next press %d; weapon not worn %d; no fitting ammunition %d; ")
			TEXT("another ammunition drawn %d; no ammunition drawn %d; in the hand in peace mode after a swap %d; first fault at swap %d; mode requests not answered %d; presses refused %d; presses skipped %d; ")
			TEXT("to the confirmed mode: %d of %d, median %.0f ms, least %.0f ms, most %.0f ms; in peace mode at the end: ammunition with the player as parent %s, drawn %s (%s)"),
			*R.Step.Label, R.Taken, R.OutOfCombat, R.OtherMode, R.Unsettled, R.WrongWeapon, R.NoAmmo, R.HandOld, R.HandNone, R.InHandPeace, R.FirstFault, R.NotAnswered, R.Refused, R.Skipped,
			N, R.Taken, N ? R.Durations[N / 2] : 0.0, N ? R.Durations[0] : 0.0, N ? R.Durations.Last() : 0.0,
			W.InHand.Num() ? TEXT("YES") : TEXT("no"), W.Drawn.Num() ? TEXT("YES") : TEXT("no"), bPeaceHand ? TEXT("LEFT IN THE HAND") : TEXT("clean")));
	}

	bool StartRun(const FStep& Step, double Now)
	{
		FRunner& Rn = Runner();
		const FKit& K = Rn.Kit;
		FRun R;
		R.Step = Step;
		R.ItemA = K.BowA;
		R.PlaceA = PersonalUIShortcuts::PlaceOf(0, 0);
		switch (Step.Case)
		{
		case TEXT('a'): R.ItemB = K.BowB; R.PlaceB = PersonalUIShortcuts::PlaceOf(0, 1); R.ModeB = 4; break;
		case TEXT('b'): R.ItemB = K.Crossbow; R.PlaceB = PersonalUIShortcuts::PlaceOf(0, 2); R.ModeB = 4; break;
		case TEXT('c'): R.ItemB = K.Sword; R.PlaceB = PersonalUIShortcuts::PlaceOf(0, 3); R.ModeB = 2; break;
		default: R.ItemB = K.Wand; R.PlaceB = PersonalUIShortcuts::PlaceOf(0, 4); R.ModeB = 8; break;
		}
		R.Last = Now;
		Rn.Run = R;
		if (!R.ItemA || !R.ItemB || !K.Arrow)
		{
			Say(FString::Printf(TEXT("%s: not started, an item is missing (bow A %s, the other %s, arrows %s); run setup first"), *Step.Label, *PersonalSwapTrace::ItemWords(R.ItemA),
				*PersonalSwapTrace::ItemWords(R.ItemB), *PersonalSwapTrace::ItemWords(K.Arrow)));
			return false;
		}
		Say(FString::Printf(TEXT("%s: case %c, %d swaps, %s, attacks %s, %s; switch: MissileWaitMs %d, new interface %s"), *Step.Label, Step.Case, Step.Swaps,
			Step.bFast ? TEXT("as fast as a press is taken") : *FString::Printf(TEXT("%.0f ms between presses"), Step.IntervalMs), Step.bAttack ? TEXT("on") : TEXT("off"),
			Step.bHis ? TEXT("his own item use") : TEXT("the Shortcut Menu's slots"),
			IConsoleManager::Get().FindConsoleVariable(TEXT("personal.SwapTrace.MissileWaitMs")) ? IConsoleManager::Get().FindConsoleVariable(TEXT("personal.SwapTrace.MissileWaitMs"))->GetInt() : -1,
			PersonalUIShortcutBars::IsMenuShown() ? TEXT("menu shown") : TEXT("menu closed")));
		EnterPhase(EPhase::PrepPeace, Now);
		return true;
	}

	void TickRun(double Now)
	{
		FRunner& Rn = Runner();
		FRun& R = Rn.Run;
		UACEClientSubsystem* C = Client();
		const FState W = PersonalSwapTrace::Read();
		const double Dt = (Now - R.Last) * 1000.0;
		R.Last = Now;
		if (!C || !W.bInWorld)
		{
			Abort(TEXT("not in the world"));
			return;
		}
		const bool bFirst = !R.bEntered;
		R.bEntered = true;
		if (W.PendingMode != 0 && R.LastPendingMode == 0)
		{
			R.ModeAskedAt = Now;
		}
		R.LastPendingMode = W.PendingMode;
		const double InPhase = Now - R.Since;
		// The swap in flight: when it was first complete, and what the hand showed while the mode was the expected missile mode.
		if (R.Taken > 0 && R.Phase != EPhase::PeaceAsk && R.Phase != EPhase::PeaceSettle)
		{
			const bool bWeapon = WeaponIs(W, R.ExpectedItem, R.ExpectedMode);
			if (R.OkMs < 0.0 && W.Confirmed == R.ExpectedMode && bWeapon && (R.ExpectedMode != 4 || AmmoFits(W)) && !W.SwapItem && W.OwnStep == 0)
			{
				R.OkMs = (Now - R.PressAt) * 1000.0;
			}
			if (R.ExpectedMode == 4 && W.ServerMode == 4 && bWeapon && !W.SwapItem && W.OwnStep == 0)
			{
				R.MsMode += Dt;
				R.MsWornDrawn += W.Ammo && W.Drawn.Contains(W.Ammo) ? Dt : 0.0;
				R.MsOtherDrawn += W.Drawn.ContainsByPredicate([&W](int32 Guid) { return Guid != W.Ammo; }) ? Dt : 0.0;
				R.MsOtherInHand += W.InHand.ContainsByPredicate([&W](int32 Guid) { return Guid != W.Ammo; }) ? Dt : 0.0;
			}
		}
		// Attacks: the target kept and selected; an attack asked as soon as a melee or missile mode is confirmed (right after each swap)
		// and again every 2.5 s (a request starts the power bar anew, so not more often); Auto Repeat Attack does the rest.
		const bool bModeEdge = (W.Confirmed == 4 || W.Confirmed == 2) && W.Confirmed != R.LastConfirmed;
		R.LastConfirmed = W.Confirmed;
		if (R.Step.bAttack && R.Phase >= EPhase::PrepSettle && R.Phase <= EPhase::EndWait && (Now >= Rn.NextAttack || bModeEdge))
		{
			Rn.NextAttack = Now + 2.5;
			KeepTarget(Now);
			UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder();
			if (B && Rn.Target && (W.ClientMode == 4 || W.ClientMode == 2))
			{
				B->RequestActionDeckAttack(uint32(PersonalUIShortcuts::HeightMedium));
			}
		}
		switch (R.Phase)
		{
		case EPhase::PrepPeace:
			// Always asked, also when the client is in peace mode already: a peace request is what brings the server's stance back in
			// step with its mode after the run before (found in the pilot runs).
			if (bFirst)
			{
				C->SendChangeCombatMode(int32(ACECombatMode::NonCombat));
			}
			// In peace mode since login the server has sent no mode yet: the client's own mode then.
			if ((W.Confirmed == 1 || (W.ClientMode == 1 && W.ServerMode == 0)) && !W.SwapItem && InPhase > 2.5)
			{
				EnterPhase(EPhase::PrepWeapon, Now);
			}
			else if (InPhase > 15.0)
			{
				Abort(TEXT("peace mode was not confirmed before the start"));
			}
			return;
		case EPhase::PrepWeapon:
			if (bFirst && W.Launcher != R.ItemA)
			{
				C->SendGetAndWieldItem(R.ItemA, ACEEquipMask::MissileWeapon);
			}
			if (W.Launcher == R.ItemA && !W.SwapItem && InPhase > 0.5)
			{
				EnterPhase(EPhase::PrepAmmo, Now);
			}
			else if (InPhase > 25.0)
			{
				Abort(TEXT("bow A was not wielded before the start"));
			}
			return;
		case EPhase::PrepAmmo:
			// The stack of the slot above bow A, so that the start has no other stack of the same arrows worn.
			if (bFirst && W.Ammo != Rn.Kit.Arrow)
			{
				C->SendGetAndWieldItem(Rn.Kit.Arrow, ACEEquipMask::MissileAmmo);
			}
			if (W.Ammo == Rn.Kit.Arrow && !W.SwapItem && InPhase > 0.5)
			{
				EnterPhase(EPhase::PrepMode, Now);
			}
			else if (InPhase > 25.0)
			{
				Abort(TEXT("the arrows were not wielded before the start"));
			}
			return;
		case EPhase::PrepMode:
			if (bFirst)
			{
				C->SendChangeCombatMode(int32(ACECombatMode::Missile));
			}
			if (W.Confirmed == 4)
			{
				EnterPhase(EPhase::PrepSettle, Now);
			}
			else if (InPhase > 4.0)
			{
				if (++R.PrepTries > 4)
				{
					Abort(TEXT("missile mode was not confirmed before the start"));
				}
				else
				{
					Say(FString::Printf(TEXT("%s: missile mode not answered before the start, peace mode asked and tried again (%d)"), *R.Step.Label, R.PrepTries));
					EnterPhase(EPhase::PrepPeace, Now);
				}
			}
			return;
		case EPhase::PrepSettle:
			if (InPhase > 3.0)
			{
				Say(FString::Printf(TEXT("%s start: %s"), *R.Step.Label, *PersonalSwapTrace::Describe(W)));
				R.NextPress = Now;
				R.bNoted = true;
				EnterPhase(EPhase::Press, Now);
			}
			return;
		case EPhase::Press:
		{
			if (Now < R.NextPress)
			{
				return;
			}
			const bool bToB = R.Taken % 2 == 0;
			const int32 Item = bToB ? R.ItemB : R.ItemA;
			const int32 Place = bToB ? R.PlaceB : R.PlaceA;
			const int32 Mode = bToB ? R.ModeB : 4;
			// Can the press be taken now? The slot by its readiness rule; his own path when no swap is pending and the client is not busy.
			// (On a read of the world made now: the menu's own read is a few frames old.)
			// The swap's fix: while the own sequence runs a weapon slot's press is always taken (kept or dropped), also while its swap
			// is pending and also for a weapon still worn, so it is pressed then as a player's key would be.
			const bool bOwn = !R.Step.bHis && W.OwnStep != 0;
			const bool bCan = R.Step.bHis ? (!W.SwapItem && !C->IsUseBusy())
				: bOwn || PersonalUIShortcutBars::ReadyIn(PersonalUIShortcutBars::Book().Shown(Place), PersonalUIShortcutBars::WorldFrom(C)).bReady;
			if (!bCan)
			{
				if (!R.bRefusedThis)
				{
					R.bRefusedThis = true;
					++R.Refused;
					Say(FString::Printf(TEXT("%s swap %d: the press is not taken yet (%s), tried again each frame"), *R.Step.Label, R.Taken + 1,
						W.SwapItem ? TEXT("a swap is pending") : TEXT("busy")));
				}
				if (Now - R.NextPress > 30.0)
				{
					Abort(TEXT("a press was not taken for 30 s"));
				}
				return;
			}
			if (!R.bNoted)
			{
				R.bNoted = true;
				if (Note(W, Now))
				{
					// Out of combat mode: counted; the mode asked again before the next press, as a player would.
					C->SendChangeCombatMode(R.ExpectedMode);
					EnterPhase(EPhase::Recover, Now);
					return;
				}
			}
			const bool bWorn = (W.Launcher == Item || W.Weapon == Item) && !bOwn;
			if (bWorn)
			{
				// A press on a worn weapon's slot would put it back in the pack: not pressed.
				++R.Skipped;
				Say(FString::Printf(TEXT("%s swap %d: %s is already worn (the swap before did not take it off), no press"), *R.Step.Label, R.Taken + 1, *PersonalSwapTrace::ItemWords(Item)));
			}
			else if (R.Step.bHis)
			{
				Say(FString::Printf(TEXT("%s swap %d press: his item use of %s"), *R.Step.Label, R.Taken + 1, *PersonalSwapTrace::ItemWords(Item)));
				if (UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder())
				{
					B->UseActionDeckItem(Item);
				}
			}
			else
			{
				Say(FString::Printf(TEXT("%s swap %d press: slot %d, %s"), *R.Step.Label, R.Taken + 1, PersonalUIShortcuts::ColumnOf(Place) + 1, *PersonalSwapTrace::ItemWords(Item)));
				if (!PersonalUIShortcutBars::Use(Place, TEXT("swap run")))
				{
					// Not taken after all: pressed again on the next frame, not counted.
					Say(FString::Printf(TEXT("%s swap %d: the slot's use did nothing ('%s'), pressed again"), *R.Step.Label, R.Taken + 1, *PersonalUIShortcutBars::LastNotice()));
					++R.Refused;
					if (Now - R.NextPress > 30.0)
					{
						Abort(TEXT("a press was not taken for 30 s"));
					}
					return;
				}
			}
			++R.Taken;
			R.ExpectedItem = Item;
			R.ExpectedMode = Mode;
			R.PressAt = Now;
			R.OkMs = -1.0;
			R.MsMode = R.MsWornDrawn = R.MsOtherDrawn = R.MsOtherInHand = 0.0;
			R.bNoted = false;
			R.bRefusedThis = false;
			R.NextPress = R.Step.bFast ? Now : Now + R.Step.IntervalMs / 1000.0;
			if (R.Taken >= R.Step.Swaps)
			{
				R.EndAt = Now + FMath::Max(6.0, R.Step.IntervalMs / 1000.0);
				EnterPhase(EPhase::EndWait, Now);
			}
			return;
		}
		case EPhase::Recover:
			if (W.Confirmed == R.ExpectedMode)
			{
				EnterPhase(EPhase::RecoverSettle, Now);
			}
			else if (InPhase > 3.0)
			{
				// No answer: the way out a player has is peace mode and the mode again.
				++R.NotAnswered;
				Say(FString::Printf(TEXT("%s: MODE REQUEST NOT ANSWERED in 3 s after the fault; peace mode asked, then the mode again; state: %s"), *R.Step.Label, *PersonalSwapTrace::Describe(W)));
				C->SendChangeCombatMode(int32(ACECombatMode::NonCombat));
				EnterPhase(EPhase::RecoverPeace, Now);
			}
			return;
		case EPhase::RecoverPeace:
			if ((W.Confirmed == 1 && InPhase > 1.5) || InPhase > 5.0)
			{
				C->SendChangeCombatMode(R.ExpectedMode);
				EnterPhase(EPhase::RecoverAgain, Now);
			}
			return;
		case EPhase::RecoverAgain:
			if (W.Confirmed == R.ExpectedMode)
			{
				EnterPhase(EPhase::RecoverSettle, Now);
			}
			else if (InPhase > 6.0)
			{
				Say(FString::Printf(TEXT("%s: the mode was not confirmed after peace mode either; state: %s"), *R.Step.Label, *PersonalSwapTrace::Describe(W)));
				R.NextPress = Now;
				EnterPhase(EPhase::Press, Now);
			}
			return;
		case EPhase::RecoverSettle:
			if (InPhase > 2.0)
			{
				Say(FString::Printf(TEXT("%s: back in %s mode after the fault; state: %s"), *R.Step.Label, ModeName(R.ExpectedMode), *PersonalSwapTrace::Describe(W)));
				R.NextPress = Now;
				EnterPhase(EPhase::Press, Now);
			}
			return;
		case EPhase::EndWait:
			if (Now >= R.EndAt)
			{
				R.bNoted = true;
				Note(W, Now);
				EnterPhase(EPhase::PeaceAsk, Now);
			}
			return;
		case EPhase::PeaceAsk:
			if (bFirst)
			{
				C->SendChangeCombatMode(int32(ACECombatMode::NonCombat));
			}
			if (W.Confirmed == 1 || InPhase > 10.0)
			{
				EnterPhase(EPhase::PeaceSettle, Now);
			}
			return;
		case EPhase::PeaceSettle:
			if (InPhase > 3.0)
			{
				Summary(W);
				Say(FString::Printf(TEXT("%s end: %s"), *R.Step.Label, *PersonalSwapTrace::Describe(W)));
				R.Phase = EPhase::Idle;
			}
			return;
		default:
			return;
		}
	}

	bool Tick(float)
	{
		FRunner& Rn = Runner();
		const double Now = FPlatformTime::Seconds();
		if (Rn.Run.Phase != EPhase::Idle)
		{
			TickRun(Now);
			return true;
		}
		if (Now < Rn.WaitUntil)
		{
			return true;
		}
		if (Rn.Queue.IsEmpty())
		{
			Say(TEXT("QUEUE DONE"));
			Rn.Ticker.Reset();
			return false;
		}
		const FStep Step = Rn.Queue[0];
		Rn.Queue.RemoveAt(0);
		switch (Step.Kind)
		{
		case EKind::Say:
			Dispatch(Step.Text);
			Rn.WaitUntil = Now + 1.5;
			break;
		case EKind::Wait:
			Rn.WaitUntil = Now + Step.Ms / 1000.0;
			break;
		case EKind::Set:
			Say(FString::Printf(TEXT("console: %s"), *Step.Text));
			if (GEngine)
			{
				const UACEClientSubsystem* C = Client();
				GEngine->Exec(C && C->GetGameInstance() ? C->GetGameInstance()->GetWorld() : nullptr, *Step.Text);
			}
			Rn.WaitUntil = Now + 1.0;
			break;
		case EKind::Setup:
			Setup(Step.Classes);
			Rn.WaitUntil = Now + 1.0;
			break;
		case EKind::Target:
			Rn.TargetClass = Step.Classes.Num() ? Step.Classes[0] : 0;
			Rn.Target = 0;
			KeepTarget(Now);
			Rn.WaitUntil = Now + 3.0;
			break;
		case EKind::Swaps:
			StartRun(Step, Now);
			break;
		case EKind::Mode:
			Say(FString::Printf(TEXT("mode asked: %s"), ModeName(int32(Step.Ms))));
			if (UACEClientSubsystem* C = Client())
			{
				C->SendChangeCombatMode(int32(Step.Ms));
			}
			break;
		case EKind::Use:
		{
			const int32 Item = Carried(Step.Classes.Num() ? Step.Classes[0] : 0);
			Say(FString::Printf(TEXT("his item use of %s"), *PersonalSwapTrace::ItemWords(Item)));
			if (UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder(); B && Item)
			{
				B->UseActionDeckItem(Item);
			}
			break;
		}
		case EKind::Note:
			Say(FString::Printf(TEXT("NOTE %s: %s"), *Step.Text, *PersonalSwapTrace::Describe(PersonalSwapTrace::Read())));
			break;
		case EKind::Quit:
			// The client leaves the world and closes (the test run's own command), so a finished queue does not leave it idle.
			Say(TEXT("QUEUE DONE, quit"));
			if (GEngine)
			{
				const UACEClientSubsystem* C = Client();
				GEngine->Exec(C && C->GetGameInstance() ? C->GetGameInstance()->GetWorld() : nullptr, TEXT("personal.Quit"));
			}
			Rn.Queue.Reset();
			Rn.Ticker.Reset();
			return false;
		}
		return true;
	}

	FAutoConsoleCommand Command(TEXT("personal.SwapTrace.Run"),
		TEXT("Research into the weapon swap: queued steps. say <chat command> | wait <ms> | set <console command> | setup [7 class ids] | target <class id> | ")
		TEXT("swaps <label> a|b|c|w <count> <ms>|fast [attack] [his] | mode <name> | use <class id> | note <words> | quit | stop. See PersonalSwapTraceRun.cpp."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			FRunner& Rn = Runner();
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			auto Rest = [&Args](int32 From)
			{
				FString Out;
				for (int32 I = From; I < Args.Num(); ++I)
				{
					Out += (I > From ? TEXT(" ") : TEXT("")) + Args[I];
				}
				return Out;
			};
			FStep Step;
			if (Verb == TEXT("stop"))
			{
				Rn.Queue.Reset();
				if (Rn.Run.Phase != EPhase::Idle)
				{
					Abort(TEXT("stop"));
				}
				return;
			}
			if (Verb == TEXT("say") && Args.Num() > 1)
			{
				Step.Kind = EKind::Say;
				Step.Text = Rest(1);
			}
			else if (Verb == TEXT("wait") && Args.Num() > 1)
			{
				Step.Kind = EKind::Wait;
				Step.Ms = FCString::Atod(*Args[1]);
			}
			else if (Verb == TEXT("set") && Args.Num() > 1)
			{
				Step.Kind = EKind::Set;
				Step.Text = Rest(1);
			}
			else if (Verb == TEXT("quit"))
			{
				Step.Kind = EKind::Quit;
			}
			else if (Verb == TEXT("mode") && Args.Num() > 1)
			{
				Step.Kind = EKind::Mode;
				const FString M = Args[1].ToLower();
				Step.Ms = M == TEXT("missile") ? 4.0 : M == TEXT("melee") ? 2.0 : M == TEXT("magic") ? 8.0 : 1.0;
			}
			else if (Verb == TEXT("use") && Args.Num() > 1)
			{
				Step.Kind = EKind::Use;
				Step.Classes.Add(FCString::Atoi(*Args[1]));
			}
			else if (Verb == TEXT("note") && Args.Num() > 1)
			{
				Step.Kind = EKind::Note;
				Step.Text = Rest(1);
			}
			else if (Verb == TEXT("setup"))
			{
				Step.Kind = EKind::Setup;
				for (int32 I = 1; I < Args.Num(); ++I)
				{
					Step.Classes.Add(FCString::Atoi(*Args[I]));
				}
			}
			else if (Verb == TEXT("target") && Args.Num() > 1)
			{
				Step.Kind = EKind::Target;
				Step.Classes.Add(FCString::Atoi(*Args[1]));
			}
			else if (Verb == TEXT("swaps") && Args.Num() > 4)
			{
				Step.Kind = EKind::Swaps;
				Step.Label = Args[1];
				Step.Case = Args[2].ToLower()[0];
				Step.Swaps = FMath::Clamp(FCString::Atoi(*Args[3]), 1, 500);
				Step.bFast = Args[4].Equals(TEXT("fast"), ESearchCase::IgnoreCase);
				Step.IntervalMs = Step.bFast ? 0.0 : FMath::Max(50.0, FCString::Atod(*Args[4]));
				for (int32 I = 5; I < Args.Num(); ++I)
				{
					Step.bAttack |= Args[I].Equals(TEXT("attack"), ESearchCase::IgnoreCase);
					Step.bHis |= Args[I].Equals(TEXT("his"), ESearchCase::IgnoreCase);
				}
			}
			else
			{
				UE_LOG(LogTemp, Warning, TEXT("PersonalUI: SwapRun: say <chat command> | wait <ms> | set <console command> | setup [7 class ids] | target <class id> | swaps <label> a|b|c|w <count> <ms>|fast [attack] [his] | stop"));
				return;
			}
			Rn.Queue.Add(Step);
			if (!Rn.Ticker.IsValid())
			{
				Rn.Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
			}
		}));
}
