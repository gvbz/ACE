// Research into the weapon swap: the trace (PersonalSwapTrace.h).
#include "Personal/UI/PersonalSwapTrace.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "ACEWorldEntityActor.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Mods/ACELedger.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIShortcutAuto.h"
#include "Personal/UI/PersonalUIShortcutBars.h"

namespace PersonalSwapTraceData
{
	struct FTrace
	{
		int32 Wanted = 0;
		bool bOn = false;
		FString Path;
		double Start = 0.0;
		uint64 Frame = 0;
		FTSTicker::FDelegateHandle Ticker;
		TWeakPtr<FACESession> Session;
		FDelegateHandle Created;
		FDelegateHandle Deleted;
		FDelegateHandle Chat;
		FDelegateHandle Motion;
		FDelegateHandle LogLine;
		FDelegateHandle AttackDone;
		PersonalSwapTrace::FState Last;
		bool bHasLast = false;
		/** The position sequence last seen of each carried weapon and ammunition (only ParentEvent and PickupEvent move it). */
		TMap<int32, uint16> PosSeq;
		uint32 LastStance = 0;
	};

	FTrace& Trace()
	{
		static FTrace T;
		return T;
	}

	constexpr int64 KitPlaces = ACEEquipMask::MissileWeapon | ACEEquipMask::MissileAmmo | ACEEquipMask::MeleeWeapon | ACEEquipMask::TwoHanded | ACEEquipMask::Held;

	bool IsKit(const FACEWorldObject& O)
	{
		return (O.ValidLocations & KitPlaces) != 0;
	}

	const TCHAR* ModeName(int32 Mode)
	{
		switch (Mode)
		{
		case 0: return TEXT("none");
		case 1: return TEXT("peace");
		case 2: return TEXT("melee");
		case 4: return TEXT("missile");
		case 8: return TEXT("magic");
		default: return TEXT("?");
		}
	}

	FString StanceName(uint32 Stance)
	{
		switch (Stance)
		{
		case 0x8000003C: return TEXT("HandCombat");
		case 0x8000003D: return TEXT("NonCombat");
		case 0x8000003E: return TEXT("SwordCombat");
		case 0x8000003F: return TEXT("BowCombat");
		case 0x80000040: return TEXT("SwordShieldCombat");
		case 0x80000041: return TEXT("CrossbowCombat");
		case 0x80000044: return TEXT("TwoHandedSwordCombat");
		case 0x80000046: return TEXT("DualWieldCombat");
		case 0x80000047: return TEXT("ThrownWeaponCombat");
		case 0x80000049: return TEXT("Magic");
		case 0x800000E8: return TEXT("BowNoAmmo");
		case 0x800000E9: return TEXT("CrossBowNoAmmo");
		case 0x8000013B: return TEXT("AtlatlCombat");
		default: return FString::Printf(TEXT("0x%08X"), Stance);
		}
	}

	FString ActionName(uint32 Action)
	{
		switch (Action)
		{
		case 0: return TEXT("none");
		case 0x41000003: return TEXT("Ready");
		case 0x40000016: return TEXT("Reload");
		case 0x4000001E: return TEXT("AimLevel");
		case 0x10000061: return TEXT("Shoot");
		case 0x100000D0: return TEXT("MissileAttack1");
		default: return FString::Printf(TEXT("0x%08X"), Action);
		}
	}

	const FACEWorldObject* Find(int32 Guid)
	{
		UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		return Session && Guid ? Session->GetWorldObjects().Find(Guid) : nullptr;
	}

	FString ListWords(const TArray<int32>& Guids)
	{
		FString Out;
		for (const int32 Guid : Guids)
		{
			Out += (Out.IsEmpty() ? TEXT("") : TEXT(", ")) + PersonalSwapTrace::ItemWords(Guid);
		}
		return Out.IsEmpty() ? FString(TEXT("none")) : Out;
	}

	void Write(const FString& Text)
	{
		FTrace& T = Trace();
		if (!T.bOn)
		{
			return;
		}
		const FString Line = FString::Printf(TEXT("t=%8.1f f=%llu | %s%s"), (FPlatformTime::Seconds() - T.Start) * 1000.0, T.Frame, *Text, LINE_TERMINATOR);
		FFileHelper::SaveStringToFile(Line, *T.Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}

	void Unbind()
	{
		FTrace& T = Trace();
		if (const TSharedPtr<FACESession> Old = T.Session.Pin())
		{
			Old->OnObjectCreated.Remove(T.Created);
			Old->OnObjectDeleted.Remove(T.Deleted);
			Old->OnChatMessage.Remove(T.Chat);
			Old->OnMotionUpdate.Remove(T.Motion);
			Old->OnLog.Remove(T.LogLine);
			Old->OnAttackDone.Remove(T.AttackDone);
		}
		T.Session.Reset();
	}

	uint16 SeqOf(const FACEWorldObject& O)
	{
		return O.PhysicsTimestamps[ACEPhysicsTimeStamp::Position];
	}

	/** An attachment broadcast of a carried weapon or ammunition: ParentEvent, or the WieldItem of a held item. */
	void OnCreated(const FACEWorldObject& O)
	{
		FTrace& T = Trace();
		if (!O.bAttachmentOnlyUpdate || !IsKit(O) || !T.Last.Player || (O.WielderId != T.Last.Player && O.ParentGuid != T.Last.Player))
		{
			return;
		}
		const uint16* Before = T.PosSeq.Find(O.Guid);
		const TCHAR* Kind = !Before ? TEXT("first seen") : *Before != SeqOf(O) ? TEXT("ParentEvent") : TEXT("WieldItem of a held item (the sequence did not move)");
		Write(FString::Printf(TEXT("recv attach: %s parent=0x%08X place=%d placement=%d worn=0x%llX posseq=%u: %s"), *PersonalSwapTrace::ItemWords(O.Guid), uint32(O.ParentGuid),
			O.ParentLocation, O.PlacementId, uint64(O.CurrentWieldedLocation), SeqOf(O), Kind));
		T.PosSeq.Add(O.Guid, SeqOf(O));
	}

	/** The picture of a carried weapon or ammunition removed: PickupEvent, a ParentEvent with no parent, or the stow. */
	void OnDeleted(int32 Guid)
	{
		FTrace& T = Trace();
		const FACEWorldObject* O = Find(Guid);
		if (!O || !IsKit(*O) || !T.PosSeq.Contains(Guid))
		{
			return;
		}
		const uint16 Before = T.PosSeq.FindRef(Guid);
		const TCHAR* Kind = O->CurrentWieldedLocation == 0 && O->WielderId == 0 ? TEXT("InventoryPutObjInContainer (stowed)")
			: Before != SeqOf(*O) ? TEXT("PickupEvent, or a ParentEvent with no parent") : TEXT("the sequence did not move");
		Write(FString::Printf(TEXT("recv picture removed: %s worn=0x%llX container=0x%08X posseq=%u: %s"), *PersonalSwapTrace::ItemWords(Guid), uint64(O->CurrentWieldedLocation),
			uint32(O->ContainerId), SeqOf(*O), Kind));
		T.PosSeq.Add(Guid, SeqOf(*O));
	}

	void Bind()
	{
		FTrace& T = Trace();
		UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (T.Session.Pin() == Session)
		{
			return;
		}
		Unbind();
		T.Session = Session;
		T.PosSeq.Reset();
		T.bHasLast = false;
		if (!Session)
		{
			return;
		}
		T.Created = Session->OnObjectCreated.AddStatic(&OnCreated);
		T.Deleted = Session->OnObjectDeleted.AddStatic(&OnDeleted);
		T.Chat = Session->OnChatMessage.AddLambda([](const FString& Text, const FString& Sender, int32 Type)
		{
			Write(FString::Printf(TEXT("recv chat (type %d%s%s): '%s'"), Type, Sender.IsEmpty() ? TEXT("") : TEXT(", from "), *Sender, *Text));
		});
		T.Motion = Session->OnMotionUpdate.AddLambda([](int32 Guid, const FACEObjectMotionState& Motion)
		{
			FTrace& T2 = Trace();
			if (!T2.Last.Player || Guid != T2.Last.Player)
			{
				return;
			}
			const bool bAction = Motion.bNewAction && Motion.ActionCommand != 0;
			if (uint32(Motion.CurrentStyle) == T2.LastStance && !bAction)
			{
				return;
			}
			T2.LastStance = uint32(Motion.CurrentStyle);
			FString Followups;
			for (const int32 Next : Motion.ActionFollowups)
			{
				Followups += TEXT(", ") + ActionName(uint32(Next));
			}
			Write(FString::Printf(TEXT("recv motion: stance=%s forward=%s action=%s%s"), *StanceName(uint32(Motion.CurrentStyle)), *ActionName(uint32(Motion.ForwardCommand)),
				bAction ? *ActionName(uint32(Motion.ActionCommand)) : TEXT("none"), *Followups));
		});
		T.LogLine = Session->OnLog.AddLambda([](const FString& Msg)
		{
			if (!Msg.StartsWith(TEXT("InventoryServerSaveFailed")))
			{
				return;
			}
			const TSharedPtr<FACESession> S = Trace().Session.Pin();
			Write(FString::Printf(TEXT("recv InventoryServerSaveFailed: %s error=0x%04X"), *PersonalSwapTrace::ItemWords(S ? S->GetInventoryFailureItem() : 0),
				S ? S->GetInventoryFailureError() : 0));
		});
		T.AttackDone = Session->OnAttackDone.AddLambda([](uint32 Error)
		{
			Write(FString::Printf(TEXT("recv AttackDone: error=0x%04X"), Error));
		});
	}

	/** One frame: the state's changes, and the sequences that moved with no broadcast. */
	bool Tick(float)
	{
		FTrace& T = Trace();
		if (!T.bOn)
		{
			return false;
		}
		++T.Frame;
		Bind();
		const PersonalSwapTrace::FState S = PersonalSwapTrace::Read();
		if (const TSharedPtr<FACESession> Session = T.Session.Pin(); Session && S.bInWorld)
		{
			const TMap<int32, FACEWorldObject>& Objects = Session->GetWorldObjects();
			for (const TPair<int32, FACEWorldObject>& Pair : Objects)
			{
				const FACEWorldObject& O = Pair.Value;
				if (!IsKit(O) || !ACELedger::IsOwned(O, S.Player, Objects))
				{
					continue;
				}
				if (const uint16* Before = T.PosSeq.Find(O.Guid); !Before)
				{
					T.PosSeq.Add(O.Guid, SeqOf(O));
				}
				else if (*Before != SeqOf(O))
				{
					Write(FString::Printf(TEXT("state: %s posseq %u -> %u with no broadcast"), *PersonalSwapTrace::ItemWords(O.Guid), *Before, SeqOf(O)));
					T.PosSeq.Add(O.Guid, SeqOf(O));
				}
			}
		}
		if (!T.bHasLast || S.bInWorld != T.Last.bInWorld)
		{
			Write(TEXT("state: ") + PersonalSwapTrace::Describe(S));
		}
		else
		{
			const PersonalSwapTrace::FState& L = T.Last;
			if (S.ModeArrivals != L.ModeArrivals)
			{
				Write(FString::Printf(TEXT("recv CombatMode property = %s (arrival %u, read at the frame)"), ModeName(S.ServerMode), S.ModeArrivals));
			}
			FString Changes;
			auto Add = [&Changes](const FString& Text)
			{
				Changes += (Changes.IsEmpty() ? TEXT("") : TEXT("; ")) + Text;
			};
			if (S.Confirmed != L.Confirmed) Add(FString::Printf(TEXT("confirmed %s -> %s"), ModeName(L.Confirmed), ModeName(S.Confirmed)));
			if (S.ClientMode != L.ClientMode) Add(FString::Printf(TEXT("client mode %s -> %s"), ModeName(L.ClientMode), ModeName(S.ClientMode)));
			if (S.PendingMode != L.PendingMode) Add(FString::Printf(TEXT("mode asked %s -> %s"), ModeName(L.PendingMode), ModeName(S.PendingMode)));
			if (S.DeferredMode != L.DeferredMode) Add(FString::Printf(TEXT("mode held back %d -> %d"), L.DeferredMode, S.DeferredMode));
			if (S.Launcher != L.Launcher) Add(FString::Printf(TEXT("launcher %s -> %s"), *PersonalSwapTrace::ItemWords(L.Launcher), *PersonalSwapTrace::ItemWords(S.Launcher)));
			if (S.Weapon != L.Weapon) Add(FString::Printf(TEXT("weapon %s -> %s"), *PersonalSwapTrace::ItemWords(L.Weapon), *PersonalSwapTrace::ItemWords(S.Weapon)));
			if (S.Ammo != L.Ammo) Add(FString::Printf(TEXT("ammunition %s -> %s"), *PersonalSwapTrace::ItemWords(L.Ammo), *PersonalSwapTrace::ItemWords(S.Ammo)));
			if (S.AmmoStack != L.AmmoStack && S.Ammo == L.Ammo) Add(FString::Printf(TEXT("ammunition stack %d -> %d"), L.AmmoStack, S.AmmoStack));
			if (S.bAmmoInHand != L.bAmmoInHand || S.AmmoParentPlace != L.AmmoParentPlace)
			{
				Add(FString::Printf(TEXT("worn ammunition in the hand %s -> %s (place %d)"), L.bAmmoInHand ? TEXT("yes") : TEXT("no"), S.bAmmoInHand ? TEXT("yes") : TEXT("no"), S.AmmoParentPlace));
			}
			if (S.InHand != L.InHand) Add(FString::Printf(TEXT("ammunition with the player as parent: %s"), *ListWords(S.InHand)));
			if (S.Drawn != L.Drawn) Add(FString::Printf(TEXT("ammunition drawn: %s"), *ListWords(S.Drawn)));
			if (S.SwapItem != L.SwapItem || S.SwapStows != L.SwapStows || S.bSwapWieldSent != L.bSwapWieldSent || S.SwapRestoreMode != L.SwapRestoreMode)
			{
				Add(S.SwapItem ? FString::Printf(TEXT("swap pending for %s, %d to stow, wield %s, restores %s"), *PersonalSwapTrace::ItemWords(S.SwapItem), S.SwapStows,
					S.bSwapWieldSent ? TEXT("sent") : TEXT("not sent"), ModeName(S.SwapRestoreMode)) : FString(TEXT("no swap pending")));
			}
			if (S.OwnStep != L.OwnStep) Add(FString::Printf(TEXT("own step %d -> %d (0 none, 1 peace asked, 2 weapon sent, 3 ammunition sent, 4 mode asked)"), L.OwnStep, S.OwnStep));
			if (S.OwnAmmoWait != L.OwnAmmoWait) Add(FString::Printf(TEXT("own ammunition wait %s"), *PersonalSwapTrace::ItemWords(S.OwnAmmoWait)));
			if (S.bAttack != L.bAttack) Add(FString::Printf(TEXT("server attack %s"), S.bAttack ? TEXT("running") : TEXT("ended")));
			if (S.Stance != L.Stance) Add(FString::Printf(TEXT("client stance %s -> %s"), *StanceName(L.Stance), *StanceName(S.Stance)));
			if (!Changes.IsEmpty())
			{
				Write(TEXT("state: ") + Changes);
			}
		}
		T.Last = S;
		T.bHasLast = true;
		return true;
	}

	void Switch()
	{
		FTrace& T = Trace();
		const bool bWant = T.Wanted != 0;
		if (bWant == T.bOn)
		{
			return;
		}
		if (!bWant)
		{
			Write(TEXT("trace off"));
			T.bOn = false;
			Unbind();
			if (T.Ticker.IsValid())
			{
				FTSTicker::RemoveTicker(T.Ticker);
				T.Ticker.Reset();
			}
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: SwapTrace: off, %s"), *T.Path);
			return;
		}
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../Personal/Logs/SwapTrace"));
		IFileManager::Get().MakeDirectory(*Folder, true);
		T.Path = Folder / FString::Printf(TEXT("SwapTrace_%s.log"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S")));
		T.Start = FPlatformTime::Seconds();
		T.Frame = 0;
		T.bHasLast = false;
		T.LastStance = 0;
		T.PosSeq.Reset();
		T.bOn = true;
		Write(FString::Printf(TEXT("trace on, %s. Times in ms since this line; f is the frame."), *FDateTime::Now().ToString()));
		T.Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: SwapTrace: on, %s"), *T.Path);
	}

	FAutoConsoleVariableRef CVarSwapTrace(TEXT("personal.SwapTrace"), Trace().Wanted,
		TEXT("Research: 1 writes a trace of weapon swaps (requests sent, the server's answers, the state each frame it changes) to a new file under Personal\\Logs\\SwapTrace; 0 ends it."),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { Switch(); }));
}

// The session's own waits, read through the friend line (nothing is changed).
FPersonalNewInterface::FSwapWaits FPersonalNewInterface::SwapWaitsOf(const FACESession& Session)
{
	FSwapWaits W;
	W.Item = Session.PendingEquipmentGuid;
	W.Stows = Session.PendingEquipmentRemovals.Num();
	W.bWieldSent = Session.bPendingEquipmentWieldSent;
	W.RestoreMode = int32(Session.PendingEquipmentCombatMode);
	W.PendingMode = int32(Session.PendingCombatMode);
	W.DeferredMode = Session.DeferredServerCombatMode;
	return W;
}

namespace PersonalSwapTrace
{
using namespace PersonalSwapTraceData;

bool IsOn()
{
	return Trace().bOn;
}

FString ItemWords(int32 Guid)
{
	if (!Guid)
	{
		return TEXT("none");
	}
	const FACEWorldObject* O = PersonalSwapTraceData::Find(Guid);
	return FString::Printf(TEXT("0x%08X '%s'"), uint32(Guid), O ? *O->Name : TEXT("?"));
}

FState Read()
{
	FState S;
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
	if (!Session || C->GetSessionState() != EACESessionState::InWorld)
	{
		return S;
	}
	S.bInWorld = true;
	S.Player = C->GetPlayerGuid();
	for (const int32 Mode : {int32(ACECombatMode::NonCombat), int32(ACECombatMode::Melee), int32(ACECombatMode::Missile), int32(ACECombatMode::Magic)})
	{
		if (Session->IsCombatModeConfirmed(Mode))
		{
			S.Confirmed = Mode;
		}
	}
	const FACEPlayerVitals& Vitals = Session->GetPlayerVitals();
	S.ClientMode = Vitals.CombatMode;
	S.ServerMode = Vitals.StatQualityInts.FindRef(40);
	S.ModeArrivals = Session->GetCombatModeRevision();
	const FPersonalNewInterface::FSwapWaits Waits = FPersonalNewInterface::SwapWaitsOf(*Session);
	S.PendingMode = Waits.PendingMode;
	S.DeferredMode = Waits.DeferredMode;
	S.SwapItem = Waits.Item;
	S.SwapStows = Waits.Stows;
	S.bSwapWieldSent = Waits.bWieldSent;
	S.SwapRestoreMode = Waits.RestoreMode;
	S.OwnStep = int32(PersonalUIShortcutAuto::SwapStep());
	S.OwnAmmoWait = PersonalUIShortcutAuto::PendingAmmo();
	S.bAttack = Session->IsServerAttackInProgress();
	S.Stance = Session->GetCurrentStance();
	UWorld* World = C->GetGameInstance() ? C->GetGameInstance()->GetWorld() : nullptr;
	const TMap<int32, FACEWorldObject>& Objects = Session->GetWorldObjects();
	for (const TPair<int32, FACEWorldObject>& Pair : Objects)
	{
		const FACEWorldObject& O = Pair.Value;
		if (!IsKit(O) || !ACELedger::IsOwned(O, S.Player, Objects))
		{
			continue;
		}
		const int64 At = O.WielderId == 0 || O.WielderId == S.Player ? O.CurrentWieldedLocation : 0;
		if (At & ACEEquipMask::MissileWeapon)
		{
			S.Launcher = O.Guid;
			S.LauncherKind = O.AmmoType;
		}
		else if (At & (ACEEquipMask::MeleeWeapon | ACEEquipMask::TwoHanded | ACEEquipMask::Held))
		{
			S.Weapon = O.Guid;
		}
		const bool bInHand = O.ParentGuid == S.Player && O.ParentLocation != 0;
		if (At & ACEEquipMask::MissileAmmo)
		{
			S.Ammo = O.Guid;
			S.AmmoKind = O.AmmoType;
			S.AmmoStack = O.StackSize;
			S.bAmmoInHand = bInHand;
			S.AmmoParentPlace = O.ParentLocation;
		}
		if (PersonalUIShortcutAuto::IsAmmo(O))
		{
			if (bInHand)
			{
				S.InHand.Add(O.Guid);
			}
			if (const AACEWorldEntityActor* Actor = PersonalCreatureWatch::FindActor(World, O.Guid); Actor && !Actor->IsHidden())
			{
				S.Drawn.Add(O.Guid);
			}
		}
	}
	S.InHand.Sort();
	S.Drawn.Sort();
	return S;
}

FString Describe(const FState& S)
{
	if (!S.bInWorld)
	{
		return TEXT("not in the world");
	}
	return FString::Printf(TEXT("confirmed=%s client=%s server=%s asked=%s; launcher=%s (kind %d); weapon=%s; ammunition=%s (kind %d, stack %d, in the hand %s, place %d); ")
		TEXT("with the player as parent: %s; drawn: %s; swap=%s (%d to stow, wield %s, restores %s); own step=%d, own ammunition wait=%s; attack=%s; stance=%s"),
		ModeName(S.Confirmed), ModeName(S.ClientMode), ModeName(S.ServerMode), ModeName(S.PendingMode), *ItemWords(S.Launcher), S.LauncherKind, *ItemWords(S.Weapon),
		*ItemWords(S.Ammo), S.AmmoKind, S.AmmoStack, S.bAmmoInHand ? TEXT("yes") : TEXT("no"), S.AmmoParentPlace, *ListWords(S.InHand), *ListWords(S.Drawn),
		*ItemWords(S.SwapItem), S.SwapStows, S.bSwapWieldSent ? TEXT("sent") : TEXT("not sent"), ModeName(S.SwapRestoreMode), S.OwnStep, *ItemWords(S.OwnAmmoWait),
		S.bAttack ? TEXT("running") : TEXT("no"), *StanceName(S.Stance));
}

void Line(const FString& Text)
{
	Write(Text);
}

void Sent(uint32 ActionType, const TArray<uint8>& Payload)
{
	if (!Trace().bOn || ActionType == ACEGameAction::MoveToState || ActionType == ACEGameAction::AutonomousPosition || ActionType == ACEGameAction::Jump)
	{
		return;
	}
	auto U32 = [&Payload](int32 At)
	{
		return Payload.Num() >= At + 4 ? uint32(Payload[At]) | (uint32(Payload[At + 1]) << 8) | (uint32(Payload[At + 2]) << 16) | (uint32(Payload[At + 3]) << 24) : 0u;
	};
	switch (ActionType)
	{
	case ACEGameAction::GetAndWieldItem:
		Write(FString::Printf(TEXT("sent GetAndWieldItem: %s at 0x%X"), *ItemWords(int32(U32(0))), U32(4)));
		break;
	case ACEGameAction::PutItemInContainer:
		Write(FString::Printf(TEXT("sent PutItemInContainer: %s into 0x%08X at %d"), *ItemWords(int32(U32(0))), U32(4), int32(U32(8))));
		break;
	case ACEGameAction::ChangeCombatMode:
		Write(FString::Printf(TEXT("sent ChangeCombatMode: %s"), ModeName(int32(U32(0)))));
		break;
	case ACEGameAction::TargetedMissileAttack:
		Write(FString::Printf(TEXT("sent TargetedMissileAttack: target 0x%08X height %u"), U32(0), U32(4)));
		break;
	case ACEGameAction::TargetedMeleeAttack:
		Write(FString::Printf(TEXT("sent TargetedMeleeAttack: target 0x%08X height %u"), U32(0), U32(4)));
		break;
	case ACEGameAction::CancelAttack:
		Write(TEXT("sent CancelAttack"));
		break;
	case ACEGameAction::Use:
		Write(FString::Printf(TEXT("sent Use: %s"), *ItemWords(int32(U32(0)))));
		break;
	default:
		Write(FString::Printf(TEXT("sent action 0x%04X (%d bytes)"), ActionType, Payload.Num()));
		break;
	}
}
}
