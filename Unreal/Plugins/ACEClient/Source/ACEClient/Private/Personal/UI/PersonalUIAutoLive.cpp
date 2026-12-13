#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIRecovery.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUISplitWindow.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIHudCombat.h"
#include "Personal/UI/PersonalUISpells.h"
#include "ACEInventoryRules.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "ACEClientSubsystem.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Engine/GameInstance.h"

/**
 * New interface, automation build 2: the automatic features in the game (PersonalUIAuto::FEnv). Every call is a public one of the
 * client, or a read of retail's state through FPersonalNewInterface; no line in the client's files.
 * - Joining a stack: UACEClientSubsystem::SendStackableMerge, as the queue's Merge step (answered by the source gone or smaller).
 * - Combining salvage: SendCreateTinkeringTool with the Ust and the two bags, as retail's Salvage button sends it; no window
 *   opens (answered by a bag gone or its units changed).
 * A refusal: the session's inventory failure for one of the items; no answer in time counts as one.
 * - Recharge Equipment: an item's mana from the client's object (set by an appraisal's reply); a quiet appraisal is the client's
 *   RequestBackgroundAppraisal (its reply is kept from the examine window and prints nothing); the stone is used on the character
 *   with SendUseWithTarget, as Autofill Spirit uses a spirit (answered by the session's UseDone; an error in it is a refusal).
 * - Automatically Buy Spell Components: the open vendor and its stock from the session, the rows from the Components page's own
 *   read; the question and the series are the Backpack's (PersonalUIBackpack::AskBuyComponents, the queue's Buy step).
 */
namespace PersonalUIAutoLive
{
	using namespace PersonalUIAuto;

	struct FLive
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		uint32 FailureSerial = 0;
		int32 ItemBefore = 0;
		int32 TargetBefore = 0;
		/** The session listened to, its handles, and the UseDone heard last. */
		TWeakPtr<FACESession> Bound;
		FDelegateHandle AppraisalHandle;
		FDelegateHandle UseDoneHandle;
		uint32 UseDoneSerial = 0;
		uint32 UseDoneError = 0;
		uint32 UseSerialAtSend = 0;
	};

	FLive& L()
	{
		static FLive S;
		return S;
	}

	UACEClientSubsystem* Client()
	{
		return L().ClientSource ? L().ClientSource() : nullptr;
	}

	TSharedPtr<FACESession> Session()
	{
		UACEClientSubsystem* C = Client();
		return C ? C->GetSession() : nullptr;
	}

	UACEUIGameplayBinder* Binder()
	{
		UACEClientSubsystem* C = Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
		return PC ? PC->GetActionDeckBinder() : nullptr;
	}

	bool Object(int32 Guid, FACEWorldObject& Out)
	{
		const TSharedPtr<FACESession> S = Session();
		return S && Guid != 0 && S->GetWorldObject(Guid, Out);
	}

	/** Listens to the session's appraisal replies and UseDone (a new session: the old one is let go). */
	void Listen(const TSharedPtr<FACESession>& S)
	{
		FLive& St = L();
		if (S == St.Bound.Pin())
		{
			return;
		}
		if (const TSharedPtr<FACESession> Old = St.Bound.Pin())
		{
			Old->OnAppraisal.Remove(St.AppraisalHandle);
			Old->OnUseDone.Remove(St.UseDoneHandle);
		}
		St.Bound = S;
		if (S)
		{
			St.AppraisalHandle = S->OnAppraisal.AddLambda([](const FACEAppraisalInfo& Info) { OnAppraisalReply(Info.ObjectGuid, FPlatformTime::Seconds()); });
			St.UseDoneHandle = S->OnUseDone.AddLambda([](uint32 Error)
			{
				++L().UseDoneSerial;
				L().UseDoneError = Error;
			});
		}
	}

	FBusy Busy()
	{
		FBusy B;
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> S = Session();
		Listen(S);
		const UACEUIGameplayBinder* Bind = Binder();
		B.bInWorld = C && S && C->GetSessionState() == EACESessionState::InWorld;
		int32 Item = 0, Amount = 0, Slot = 0, FromList = 0;
		B.bDragging = PersonalUIBackpack::IsDragging() || FPersonalNewInterface::GetRetailDrag(Bind, Item, Amount, Slot, FromList);
		// The cursor using an item on a target, or the server still working on a use.
		B.bUsePending = PersonalUIBackpack::IsUsePending() || (S && S->IsUseBusy());
		B.bSeries = PersonalUIBackpack::IsBusy();
		B.bVendorOpen = FPersonalNewInterface::IsVendorOpen(Bind);
		B.bTradeOpen = FPersonalNewInterface::IsRetailTradeOpen(Bind);
		FPersonalNewInterface::FRetailSalvage Salvage;
		B.bSalvageOpen = FPersonalNewInterface::ReadRetailSalvage(Bind, Salvage);
		B.bSplitOpen = PersonalUISplitWindow::IsOpen();
		// Automation build C: the recovery functions come first in the one queue.
		B.bRecovery = PersonalUIRecovery::HoldsQueue();
		return B;
	}

	void Send(const FAction& Action)
	{
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> S = Session();
		if (!C || !S)
		{
			return;
		}
		FLive& St = L();
		St.FailureSerial = S->GetInventoryFailureSerial();
		FACEWorldObject Item, Target;
		Object(Action.Item, Item);
		Object(Action.Target, Target);
		switch (Action.Kind)
		{
		case EActionKind::Join:
			St.ItemBefore = FMath::Max(1, Item.StackSize);
			St.TargetBefore = FMath::Max(1, Target.StackSize);
			C->SendStackableMerge(Action.Item, Action.Target, FMath::Min(St.ItemBefore, S->AvailableMergeAmount(Item, Target)));
			break;
		case EActionKind::Salvage:
			St.ItemBefore = Item.Structure;
			St.TargetBefore = Target.Structure;
			C->SendCreateTinkeringTool(Action.Tool, {Action.Item, Action.Target});
			break;
		case EActionKind::Use:
			St.UseSerialAtSend = St.UseDoneSerial;
			C->SendUseWithTarget(Action.Item, Action.Target);
			break;
		case EActionKind::None:
			break;
		}
	}

	EAnswer Poll(const FAction& Action)
	{
		const TSharedPtr<FACESession> S = Session();
		if (!S)
		{
			return EAnswer::Refused;
		}
		const FLive& St = L();
		if (Action.Kind == EActionKind::Use)
		{
			// The server's UseDone for the use sent; its error is a refusal.
			return St.UseDoneSerial == St.UseSerialAtSend ? EAnswer::Pending : St.UseDoneError == 0 ? EAnswer::Done : EAnswer::Refused;
		}
		if (S->GetInventoryFailureSerial() != St.FailureSerial && (S->GetInventoryFailureItem() == Action.Item || S->GetInventoryFailureItem() == Action.Target))
		{
			return EAnswer::Refused;
		}
		FACEWorldObject Item, Target;
		const bool bItem = Object(Action.Item, Item);
		const bool bTarget = Object(Action.Target, Target);
		switch (Action.Kind)
		{
		case EActionKind::Join:
			return !bItem || FMath::Max(1, Item.StackSize) < St.ItemBefore ? EAnswer::Done : EAnswer::Pending;
		case EActionKind::Salvage:
			return !bItem || !bTarget || Item.Structure != St.ItemBefore || Target.Structure != St.TargetBefore ? EAnswer::Done : EAnswer::Pending;
		case EActionKind::Use:
		case EActionKind::None:
			break;
		}
		return EAnswer::Done;
	}
}

namespace PersonalUIAuto
{
FEnv MakeGameEnv(TFunction<UACEClientSubsystem*()> ClientSource)
{
	using namespace PersonalUIAutoLive;
	L().ClientSource = MoveTemp(ClientSource);
	FEnv Env;
	Env.Busy = [] { return Busy(); };
	Env.Workmanship = [](int32 Bag)
	{
		FACEWorldObject Obj;
		return Object(Bag, Obj) ? Obj.SalvageWorkmanship : -1.f;
	};
	Env.Send = [](const FAction& Action) { Send(Action); };
	Env.Poll = [](const FAction& Action) { return Poll(Action); };
	Env.Mana = [](int32 Item)
	{
		FMana M;
		M.Guid = Item;
		FACEWorldObject Obj;
		if (Object(Item, Obj))
		{
			M.Mana = Obj.ItemCurrentMana;
			M.Max = Obj.ItemMaximumMana;
			// A stone has no most it holds as a worn item has: its mana alone tells (none: 0).
			if ((Obj.ItemType & ACEItemType::ManaStone) != 0 && M.Mana != -1)
			{
				M.Mana = FMath::Max(0, M.Mana);
				M.Max = FMath::Max(M.Max, M.Mana);
			}
		}
		return M;
	};
	Env.Appraise = [](int32 Item)
	{
		if (UACEClientSubsystem* C = Client())
		{
			C->RequestBackgroundAppraisal(Item);
		}
	};
	Env.Attacking = []
	{
		const TSharedPtr<FACESession> S = Session();
		PersonalUIHudCombat::FCombatState Combat;
		FPersonalNewInterface::ReadCombat(Binder(), Combat);
		return (S && S->IsServerAttackInProgress()) || Combat.bCharging || Combat.bRequestSent || Combat.bRepeating;
	};
	Env.Notice = [](const FString& Text) { PersonalUIHud::TakeNotice(Text); };
	Env.Vendor.Open = []
	{
		// The window as the idle rule sees it, and the vendor the session has open.
		const TSharedPtr<FACESession> S = Session();
		return S && FPersonalNewInterface::IsVendorOpen(Binder()) ? S->GetOpenVendorGuid() : 0;
	};
	Env.Vendor.Rows = []
	{
		PersonalUISpells::ReadNow();
		return PersonalUISpells::Current().Components;
	};
	Env.Vendor.StockOf = [](int32 Wcid)
	{
		const TSharedPtr<FACESession> S = Session();
		const FACEWorldObject* Stock = S ? S->GetVendorMerchandise().FindByPredicate([Wcid](const FACEWorldObject& Item) { return Item.WeenieClassId == Wcid; }) : nullptr;
		return Stock ? Stock->Guid : 0;
	};
	Env.Vendor.LimitOf = [](int32 Guid)
	{
		const TSharedPtr<FACESession> S = Session();
		const FACEWorldObject* Stock = S ? S->GetVendorMerchandise().FindByPredicate([Guid](const FACEWorldObject& Item) { return Item.Guid == Guid; }) : nullptr;
		return Stock ? ACEInventoryRules::VendorPurchaseLimit(*Stock) : 0;
	};
	Env.Vendor.Ask = [](TFunction<TArray<PersonalUIBackpack::FStep>()> MakeSteps) { return PersonalUIBackpack::AskBuyComponents(MakeSteps); };
	return Env;
}
}
