#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISort.h"
#include "Personal/UI/PersonalUIBusyCursor.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEInventoryRules.h"
#include "ACEVendorPricing.h"
#include "ACEMouseCursorWidget.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "ACERuntimeOptions.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "ACEWorldEntityActor.h"
#include "Mods/ACEActionDeckSubsystem.h"
#include "Protocol/ACECombatChat.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/UserWidget.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "UObject/StrongObjectPtr.h"

/**
 * New interface, stage D3: the Backpack's actions in the game (FPersonalUIBackpackEnv). Every call is a public one of the client,
 * or one of the retail inventory's own steps through FPersonalNewInterface (the binder's friend); no line in the client's files.
 * - A move: UACEClientSubsystem::SendPutItemInContainer with no merge, into a slot (answered by PutObjInContainer: the item's
 *   ContainerId, the session's pending transfer gone).
 * - Joining a stack: SendStackableMerge (answered by the item gone or its stack smaller).
 * - Wearing: SendGetAndWieldItem at retail's location for the place (answered by the item worn and no equipment change pending).
 * - Dropping: retail's drop on the ground (answered by the item out of the packs).
 * - Giving: as retail's give to a creature (an approach, then GiveObjectRequest; answered by the item gone).
 * - The sell list: retail's own (local, done at once).
 * A refusal: the session's inventory failure (InventoryServerSaveFailed) for that item.
 */
namespace PersonalUIBackpackLive
{
	using namespace PersonalUIBackpack;

	struct FLiveState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		/** What the step sent last found before it was sent. */
		uint32 FailureSerial = 0;
		int32 StackBefore = 0;
		int32 TargetStackBefore = 0;
		double SentAt = 0.0;
		/** Automation build 2, a Buy step: how many of the item's weenie class the packs held before, and now (counted ten times a second at most). */
		int32 HeldBefore = 0;
		int32 HeldNow = 0;
		double NextCount = 0.0;
		/** The hourglass's own cursor widget (PersonalUIBusyCursor keeps the ones it replaces). */
		TStrongObjectPtr<UACEMouseCursorWidget> BusyCursor;
		bool bBusy = false;
	};

	FLiveState& L()
	{
		static FLiveState S;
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

	AACEPlayerController* Controller()
	{
		UACEClientSubsystem* C = Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		return GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
	}

	UACEUIGameplayBinder* Binder()
	{
		AACEPlayerController* PC = Controller();
		return PC ? PC->GetActionDeckBinder() : nullptr;
	}

	bool Object(int32 Guid, FACEWorldObject& Out)
	{
		const TSharedPtr<FACESession> S = Session();
		return S && Guid != 0 && S->GetWorldObject(Guid, Out);
	}

	/**
	 * The item is the character's, in a pack or worn, and not offered in a trade. (The client's IsOwnedInventoryItem is for items
	 * in packs only: a worn item has no container.)
	 */
	bool IsMine(const FACEWorldObject& Item)
	{
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> S = Session();
		if (!C || !S || S->GetTradeSelfItems().Contains(Item.Guid))
		{
			return false;
		}
		const int32 Self = S->GetPlayerGuid();
		const bool bWorn = Item.CurrentWieldedLocation != 0 && (Item.WielderId == Self || Item.ParentGuid == Self);
		return bWorn || C->IsOwnedInventoryItem(Item);
	}

	/**
	 * Stage D4: a copy of the client's AccessibleForPackMove (ACEPluginAutomation.cpp, the plugin call store_item): the object is
	 * in the character's inventory or in the open outside container (a chest, storage) or one of its side packs, as the client
	 * knows it, and not in a trade. Walks the containers up to the character or the open container (stopping at Exclude).
	 */
	bool AccessibleForPackMove(const FACESession& Session, int32 Guid, int32 Exclude = 0)
	{
		TSet<int32> Seen;
		while (Guid && Guid != Exclude && !Seen.Contains(Guid))
		{
			if (Session.GetTradeSelfItems().Contains(Guid) || Session.GetTradePartnerItems().Contains(Guid))
			{
				return false;
			}
			if (Guid == Session.GetPlayerGuid() || Guid == Session.GetOpenExternalContainerGuid())
			{
				return true;
			}
			const FACEWorldObject* Item = Session.GetWorldObjects().Find(Guid);
			if (!Item || !Item->ContainerId || Item->WielderId || Item->ParentGuid || Item->CurrentWieldedLocation)
			{
				return false;
			}
			// The main pack also takes objects created after the player's description; side packs and outside containers keep a
			// live list.
			if (const TArray<FACEContainerItemRef>* List = Session.GetContainerContents(Item->ContainerId); List && Item->ContainerId != Session.GetPlayerGuid())
			{
				if (!List->ContainsByPredicate([Guid](const FACEContainerItemRef& Ref) { return Ref.ItemGuid == Guid; }))
				{
					return false;
				}
			}
			Seen.Add(Guid);
			Guid = Item->ContainerId;
		}
		return false;
	}

	/** Automation build 2: how many of a weenie class the packs hold (the main pack and every side pack, as the Components page counts). */
	int32 HeldOf(int32 Wcid)
	{
		UACEClientSubsystem* C = Client();
		int32 Held = 0;
		if (C && Wcid != 0)
		{
			const auto Count = [&Held, Wcid](const TArray<FACEWorldObject>& Items)
			{
				for (const FACEWorldObject& Item : Items)
				{
					if (Item.WeenieClassId == Wcid)
					{
						Held += FMath::Max(1, Item.StackSize);
					}
				}
			};
			Count(C->GetPackItems(C->GetPlayerGuid()));
			for (const FACEWorldObject& Pack : C->GetPlayerPacks())
			{
				Count(C->GetPackItems(Pack.Guid));
			}
		}
		return Held;
	}

	/**
	 * Automation build 2: a purchase can go, as the vendor window's own Buy checks it (UACEUIGameplayBinder::SubmitVendorPurchase): the
	 * vendor is the open one, the item is in its stock, the amount within its limit, and the money reaches.
	 */
	bool CanBuy(const FStep& Step)
	{
		const TSharedPtr<FACESession> S = Session();
		if (!S || Step.Target == 0 || S->GetOpenVendorGuid() != Step.Target || S->HasPendingVendorCurrencyPurchase())
		{
			return false;
		}
		const FACEWorldObject* Stock = S->GetVendorMerchandise().FindByPredicate([&Step](const FACEWorldObject& Item) { return Item.Guid == Step.Item; });
		return Stock && Step.Amount > 0 && Step.Amount <= ACEInventoryRules::VendorPurchaseLimit(*Stock)
			&& int64(ACEVendorPricing::VendorSellCost(*Stock, Step.Amount, S->GetVendorSellRate())) <= int64(S->GetVendorPurchaseFunds());
	}

	bool CanSend(const FStep& Step)
	{
		const TSharedPtr<FACESession> S = Session();
		FACEWorldObject Item;
		// Automation build 2: a purchase is of the vendor's stock, not of the character's items.
		if (Step.Kind == EStepKind::Buy)
		{
			return CanBuy(Step);
		}
		// The character's items; a move or wield may also take an item from the open loot or chest window (stage D3 1b), never
		// one offered in a trade.
		// Stage G: a pickup from the loot window that joins a stack in a pack (retail's pickup merges) is a merge from outside too.
		const bool bFromOutside = S && (Step.Kind == EStepKind::Move || Step.Kind == EStepKind::Wield || Step.Kind == EStepKind::Merge) && !S->GetTradeSelfItems().Contains(Step.Item);
		if (!S || !Object(Step.Item, Item) || (Step.Kind != EStepKind::SellAdd && !IsMine(Item) && !bFromOutside))
		{
			return false;
		}
		// Server windows run 2, as retail (ACEUIGameplayBinder.cpp, the inventory drag): an item offered in the trade does not move.
		if (S->GetTradeSelfItems().Contains(Step.Item) && Step.Kind != EStepKind::TradeAdd)
		{
			FPersonalNewInterface::PostRetailMessage(Binder(), TEXT("Remove that item from the trade before moving it."));
			return false;
		}
		switch (Step.Kind)
		{
		case EStepKind::Move:
		{
			FACEWorldObject Dest;
			if (!Object(Step.Target, Dest))
			{
				return false;
			}
			// Stage D4: into an outside container (a chest, storage, a side pack in it), as the client's store_item checks it: the
			// item and the container are reachable, the container opens, its hooks take the item.
			if (Step.bOutside && (!AccessibleForPackMove(*S, Step.Item) || !AccessibleForPackMove(*S, Step.Target, Step.Item) || !Dest.IsOpenable()
				|| !ACEInventoryRules::CheckHookStatus(Item, Dest)))
			{
				return false;
			}
			// Moving inside its own pack needs no room.
			return Item.ContainerId == Step.Target || S->HasRoomForInventoryMove(Item, Dest, FMath::Max(1, Item.StackSize));
		}
		case EStepKind::Merge:
		{
			FACEWorldObject Stack;
			return Object(Step.Target, Stack) && S->AvailableMergeAmount(Item, Stack) > 0;
		}
		case EStepKind::Wield:
			return Item.CurrentWieldedLocation == 0 && !S->IsEquipmentSwapPending();
		case EStepKind::Drop:
			return Item.CanDropToWorld() && Item.CurrentWieldedLocation == 0;
		case EStepKind::Give:
		{
			FACEWorldObject Receiver;
			return Object(Step.Target, Receiver);
		}
		case EStepKind::SellAdd:
			// Server windows run 2: a pack is retail's own add of its items (retail checks each and posts its messages).
			if ((Item.ItemType & ACEItemType::Container) != 0 || Item.ItemsCapacity > 0)
			{
				return FPersonalNewInterface::IsVendorOpen(Binder());
			}
			return FPersonalNewInterface::CanAddToSellList(Binder(), Step.Item) && !FPersonalNewInterface::IsInSellList(Binder(), Step.Item);
		case EStepKind::SalvageAdd:
			// Retail's add checks its rules and posts its one message for every refusal.
			return true;
		case EStepKind::World:
		case EStepKind::Retail:
			// Retail's own drop checks the rest and posts its own messages.
			return true;
		case EStepKind::TradeAdd:
			return !FPersonalNewInterface::IsInTrade(Binder(), Step.Item);
		case EStepKind::Split:
		{
			// Stage D5: fewer than the stack, and room for a new stack in the container.
			FACEWorldObject Dest;
			return Object(Step.Target, Dest) && Step.Amount > 0 && Step.Amount < FMath::Max(1, Item.StackSize)
				&& S->HasRoomForInventoryMove(Item, Dest, Step.Amount) && Item.CurrentWieldedLocation == 0;
		}
		case EStepKind::PackOrder:
			// Stage D5 1b: a side pack or a focus of the character, to another of its pack places.
			return Item.ContainerId == Step.Target && Step.Target == S->GetPlayerGuid();
		case EStepKind::Buy:
			return CanBuy(Step);
		case EStepKind::PackGround:
			// Second changes: a pack place of the character; the server decides the rest (its refusal is its own line).
			return Item.ContainerId == S->GetPlayerGuid() && Item.CurrentWieldedLocation == 0;
		case EStepKind::HouseAdd:
			// Housing windows (plan 45): retail's staging takes what the house still needs and leaves the rest without a word.
			return FPersonalNewInterface::IsRetailHouseOpen(Binder());
		}
		return false;
	}

	void Send(const FStep& Step)
	{
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> S = Session();
		if (!C || !S)
		{
			return;
		}
		FLiveState& St = L();
		St.FailureSerial = S->GetInventoryFailureSerial();
		St.SentAt = FPlatformTime::Seconds();
		FACEWorldObject Item;
		Object(Step.Item, Item);
		St.StackBefore = FMath::Max(1, Item.StackSize);
		switch (Step.Kind)
		{
		case EStepKind::Move:
			C->SendPutItemInContainer(Step.Item, Step.Target, Step.Placement, false);
			break;
		case EStepKind::Merge:
		{
			FACEWorldObject Stack;
			Object(Step.Target, Stack);
			St.TargetStackBefore = Stack.StackSize;
			// Stage D5: part of the stack (the split box), or all of it.
			const int32 Want = Step.Amount > 0 ? FMath::Min(Step.Amount, St.StackBefore) : St.StackBefore;
			C->SendStackableMerge(Step.Item, Step.Target, FMath::Min(Want, S->AvailableMergeAmount(Item, Stack)));
			break;
		}
		case EStepKind::Wield:
		{
			// Retail's location for the place (rings and bracelets: a free side; armor: every place it covers).
			int64 Location = FPersonalNewInterface::WieldLocation(Binder(), Step.Item, Step.Mask == Item.ValidLocations ? 0 : Step.Mask);
			if (Location == 0)
			{
				Location = Step.Mask;
			}
			C->SendGetAndWieldItem(Step.Item, Location);
			break;
		}
		case EStepKind::Drop:
			FPersonalNewInterface::DropOnGround(Binder(), Step.Item);
			break;
		case EStepKind::Give:
		{
			// As retail's drop on a creature: walk up to it (no use), then hand the whole stack over.
			FACEWorldObject Receiver;
			Object(Step.Target, Receiver);
			if (AACEPlayerController* PC = Controller())
			{
				PC->BeginUseApproach(Step.Target, Receiver.UseRadius != 0.f ? Receiver.UseRadius : 0.6f, false, false);
			}
			C->SendGiveObjectRequest(Step.Target, Step.Item, 0);
			break;
		}
		case EStepKind::SellAdd:
			FPersonalNewInterface::AddToSellList(Binder(), Step.Item);
			break;
		case EStepKind::SalvageAdd:
			FPersonalNewInterface::RetailSalvageAct(Binder(), FPersonalNewInterface::ESalvageAct::Add, Step.Item);
			break;
		case EStepKind::World:
			FPersonalNewInterface::DropInWorld(Binder(), Step.Item, Step.Amount, Step.Point);
			break;
		case EStepKind::Retail:
			FPersonalNewInterface::DropOnRetail(Binder(), Step.Item, Step.Amount, 0, Step.Point);
			break;
		case EStepKind::TradeAdd:
			FPersonalNewInterface::AddToTrade(Binder(), Step.Item, St.StackBefore);
			break;
		case EStepKind::Split:
			// As retail's quantity box into a pack (ACEUIGameplayBinder_Stacks.cpp MoveInventoryAmount): a new stack, never joined.
			C->SendStackableSplitToContainer(Step.Item, Step.Target, Step.Placement, Step.Amount);
			break;
		case EStepKind::PackOrder:
			// As retail's drop of a pack on a place of its packs column (ACEUIGameplayBinder.cpp, the pack slot drop): the player as
			// the container and the place among the pack places after the move. The server sends back only this pack's new place
			// (InventoryPutObjInContainer); the session shifts the others as the server does.
			C->SendPutItemInContainer(Step.Item, Step.Target, Step.Placement, false);
			break;
		case EStepKind::Buy:
			// As the vendor window's Buy after its checks (SubmitVendorPurchase): one row of an amount and the stock item.
			St.HeldBefore = HeldOf(Step.Placement);
			St.HeldNow = St.HeldBefore;
			St.NextCount = 0.0;
			C->SendBuyItems(Step.Target, {TPair<int32, int32>(Step.Amount, Step.Item)});
			break;
		case EStepKind::PackGround:
			// Second changes: the server's own drop of the pack with everything in it, at the character's feet.
			C->SendDropItem(Step.Item);
			break;
		case EStepKind::HouseAdd:
			FPersonalNewInterface::RetailHouseAct(Binder(), FPersonalNewInterface::EHouseAct::Stage, Step.Item, Step.Amount);
			break;
		}
	}

	EStepState Poll(const FStep& Step)
	{
		const TSharedPtr<FACESession> S = Session();
		if (!S)
		{
			return EStepState::Refused;
		}
		if (Step.Kind == EStepKind::Buy)
		{
			// The server's answer is the new items in the packs: more of the weenie class than before.
			FLiveState& Buy = L();
			if (const double Now = FPlatformTime::Seconds(); Now >= Buy.NextCount)
			{
				Buy.NextCount = Now + 0.1;
				Buy.HeldNow = HeldOf(Step.Placement);
			}
			return Buy.HeldNow > Buy.HeldBefore ? EStepState::Done : EStepState::Pending;
		}
		const FLiveState& St = L();
		if (S->GetInventoryFailureSerial() != St.FailureSerial && S->GetInventoryFailureItem() == Step.Item)
		{
			// Second changes: a pack the server does not let go (attuned, or with an attuned item in it): its own line, once (the queue
			// asks no more after a refusal). A refusal that came with its own message (busy) carries no error here.
			if (Step.Kind == EStepKind::PackGround && S->GetInventoryFailureError() != 0)
			{
				if (UACEClientSubsystem* C = Client())
				{
					const FString Line = ACECombatChat::LookupWeenieError(S->GetInventoryFailureError());
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack the server refused the drop of pack 0x%08X (error 0x%04X): %s"), uint32(Step.Item), S->GetInventoryFailureError(), *Line);
					C->ReceiveChatMessage(Line, FString(), ACECombatChat::WeenieErrorChatType(S->GetInventoryFailureError()));
				}
			}
			return EStepState::Refused;
		}
		FACEWorldObject Item;
		const bool bThere = Object(Step.Item, Item);
		switch (Step.Kind)
		{
		case EStepKind::Move:
			return bThere && Item.ContainerId == Step.Target && Item.CurrentWieldedLocation == 0 && !S->IsInventoryTransferPending() ? EStepState::Done : EStepState::Pending;
		case EStepKind::Merge:
			return !bThere || FMath::Max(1, Item.StackSize) < St.StackBefore ? EStepState::Done : EStepState::Pending;
		case EStepKind::Wield:
			if (bThere && Item.CurrentWieldedLocation != 0 && !S->IsEquipmentSwapPending())
			{
				return EStepState::Done;
			}
			// The session gave the change up (its own time limit, or a refusal that cancelled it).
			return !S->IsEquipmentSwapPending() && FPlatformTime::Seconds() - St.SentAt > 1.0 ? EStepState::Refused : EStepState::Pending;
		case EStepKind::Drop:
		case EStepKind::Give:
			return !bThere || !IsMine(Item) ? EStepState::Done : EStepState::Pending;
		case EStepKind::SellAdd:
			if ((Item.ItemType & ACEItemType::Container) != 0 || Item.ItemsCapacity > 0)
			{
				// A pack: retail added what it could.
				return EStepState::Done;
			}
			return FPersonalNewInterface::IsInSellList(Binder(), Step.Item) ? EStepState::Done : EStepState::Refused;
		case EStepKind::SalvageAdd:
			// Retail's add is done at once (a refusal is its own message).
			return EStepState::Done;
		case EStepKind::World:
		case EStepKind::Retail:
			// Handed to retail, which follows it itself (an approach, a give, a sale, a trade).
			return EStepState::Done;
		case EStepKind::TradeAdd:
			// The server's answer puts it on our side of the trade.
			return FPersonalNewInterface::IsInTrade(Binder(), Step.Item) ? EStepState::Done : EStepState::Pending;
		case EStepKind::Split:
			// The server makes the new stack, then sets the original's size (Player_Inventory.cs DoHandleActionStackableSplitToContainer).
			return bThere && FMath::Max(1, Item.StackSize) < St.StackBefore ? EStepState::Done : EStepState::Pending;
		case EStepKind::PackOrder:
		{
			TArray<int32> Packs;
			S->GetPlayerPackGuids(Packs);
			return bThere && Packs.IndexOfByKey(Step.Item) == Step.Placement && !S->IsInventoryTransferPending() ? EStepState::Done : EStepState::Pending;
		}
		case EStepKind::Buy:
			break;
		case EStepKind::PackGround:
			return !bThere || !IsMine(Item) ? EStepState::Done : EStepState::Pending;
		case EStepKind::HouseAdd:
			// Retail's staging is done at once (a split's new stack is given when the server makes it, by retail's own refresh).
			return EStepState::Done;
		}
		return EStepState::Pending;
	}

	FDropTarget PickWorld(FVector2D Absolute)
	{
		FDropTarget Out;
		AACEPlayerController* PC = Controller();
		if (!PC)
		{
			return Out;
		}
		// Viewport pixels, as retail's drop on the world (deprojection needs them, not DPI-scaled units).
		FVector2D Pixel = FVector2D::ZeroVector, Viewport;
		USlateBlueprintLibrary::AbsoluteToViewport(PC, Absolute, Pixel, Viewport);
		const AACEWorldEntityActor* Actor = PC->PickWorldEntityAtScreenPosition(Pixel.X, Pixel.Y);
		FACEWorldObject Obj;
		if (!Actor)
		{
			Out.Kind = EDropKind::Ground;
			return Out;
		}
		if (Object(Actor->GetACEGuid(), Obj) && (Obj.IsGiveOrCreatureTarget() || Obj.bIsPlayer || (Obj.ItemType & ACEItemType::Creature) != 0))
		{
			Out.Kind = EDropKind::Creature;
			Out.Creature = Obj.Guid;
			return Out;
		}
		// Another object (stage D3 1b): one item goes to retail's own world drop (use-with, merge, a container's rule).
		Out.Kind = EDropKind::WorldObject;
		return Out;
	}

	bool IsOverOtherWindow(FVector2D Absolute)
	{
		if (!FSlateApplication::IsInitialized())
		{
			return false;
		}
		TArray<TSharedRef<SWindow>> Windows = FSlateApplication::Get().GetInteractiveTopLevelWindows();
		const FWidgetPath Path = FSlateApplication::Get().LocateWindowUnderMouse(Absolute, Windows, true);
		static const FName PageType(TEXT("SPersonalUIBackpackPage"));
		bool bFrame = false;
		for (int32 I = 0; I < Path.Widgets.Num(); ++I)
		{
			const SWidget& Widget = Path.Widgets[I].Widget.Get();
			if (Widget.GetType() == PageType)
			{
				return false;
			}
			bFrame |= Widget.GetTag() == SPersonalUIFrameWindow::WindowTag;
		}
		return bFrame || PersonalUILayerOrder::Classify(Path) == PersonalUILayerOrder::EFront::PluginWindows;
	}

	int32 SelectedPlayer()
	{
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> S = Session();
		if (!C || !S)
		{
			return 0;
		}
		const FACESelectedObject Selected = C->GetSelectedObject();
		FACEWorldObject Obj;
		return Selected.bValid && Object(Selected.Guid, Obj) && Obj.bIsPlayer && !Obj.bIsSelf && Obj.Guid != S->GetPlayerGuid() ? Obj.Guid : 0;
	}

	FString NameOf(int32 Guid)
	{
		FACEWorldObject Obj;
		FString Name = Object(Guid, Obj) ? Obj.Name : FString();
		Name.RemoveFromStart(TEXT("+"));
		return Name;
	}

	void SetBusyCursor(bool bBusy)
	{
		FLiveState& St = L();
		AACEPlayerController* PC = Controller();
		UGameViewportClient* Viewport = PC && PC->GetGameInstance() ? PC->GetGameInstance()->GetGameViewportClient() : nullptr;
		if (!Viewport || St.bBusy == bBusy)
		{
			return;
		}
		if (bBusy)
		{
			// Retail's hourglass (the DAT cursor table's busy cursor) in place of the default cursor, everywhere on screen.
			UACEUIResourceResolver* R = Client() ? Client()->GetUIResourceResolver() : nullptr;
			UTexture2D* Busy = R ? R->ResolveTexture(R->ResolveCursorId(14)) : nullptr;
			if (!Busy)
			{
				return;
			}
			if (!St.BusyCursor)
			{
				St.BusyCursor.Reset(CreateWidget<UACEMouseCursorWidget>(PC, UACEMouseCursorWidget::StaticClass()));
			}
			if (!St.BusyCursor)
			{
				return;
			}
			St.BusyCursor->SetCursorScale(ACERuntimeOptions::Get(TEXT("CursorScale")));
			St.BusyCursor->SetCursorTexture(Busy, 0, 0);
			// Stage D5 1c: every cursor kind (the move and resize cursors too), not only the default one.
			if (!PersonalUIBusyCursor::Apply(Viewport, St.BusyCursor->TakeWidget(), true))
			{
				return;
			}
			St.bBusy = true;
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack busy cursor on"));
		}
		else
		{
			PersonalUIBusyCursor::Apply(Viewport, nullptr, false);
			St.bBusy = false;
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack busy cursor off"));
		}
	}
}

namespace PersonalUIBackpack
{
FPersonalUIBackpackEnv MakeGameEnv(TFunction<UACEClientSubsystem*()> ClientSource)
{
	using namespace PersonalUIBackpackLive;
	L().ClientSource = MoveTemp(ClientSource);
	FPersonalUIBackpackEnv E;
	E.Facts.ValidLocations = [](int32 Guid) { FACEWorldObject Obj; return Object(Guid, Obj) ? Obj.ValidLocations : int64(0); };
	E.Facts.HasRoom = [](int32 Guid, int32 Container)
	{
		FACEWorldObject Item, Dest;
		const TSharedPtr<FACESession> S = Session();
		return S && Object(Guid, Item) && Object(Container, Dest) && S->HasRoomForInventoryMove(Item, Dest, FMath::Max(1, Item.StackSize));
	};
	E.Facts.MergeTarget = [](int32 Guid, int32 Container)
	{
		FACEWorldObject Item;
		const TSharedPtr<FACESession> S = Session();
		return S && Object(Guid, Item) ? S->FindContainerMergeTarget(Guid, Container, FMath::Max(1, Item.StackSize)) : 0;
	};
	// Inventory sort: an item's keys from the client's object (its create message; no appraisal is sent).
	E.SortItem = [](int32 Guid, FPersonalUISortItem& Out)
	{
		FACEWorldObject Obj;
		if (!Object(Guid, Obj))
		{
			return false;
		}
		Out = PersonalUISort::MakeItem(Obj);
		return true;
	};
	E.Sink.CanSend = [](const FStep& Step) { return CanSend(Step); };
	E.Sink.Send = [](const FStep& Step) { Send(Step); };
	E.Sink.Poll = [](const FStep& Step) { return Poll(Step); };
	E.Sink.Chat = [](const FString& Text)
	{
		if (UACEClientSubsystem* C = Client())
		{
			C->ReceiveChatMessage(Text, FString(), ACEChatMessageType::System);
		}
	};
	E.SelectObject = [](int32 Guid) { if (UACEClientSubsystem* C = Client()) C->SelectInventoryObject(Guid); };
	E.SelectedObject = []
	{
		const UACEClientSubsystem* C = Client();
		const FACESelectedObject Sel = C ? C->GetSelectedObject() : FACESelectedObject();
		return Sel.bValid ? Sel.Guid : 0;
	};
	// The Shortcut Bars (2026-11-29) in place of the Action Deck: one item onto a bar (a main bar's place binds it, an auxiliary bar's slot
	// adds the server's shortcut; the main pack is target self).
	E.DropOnPluginSlot = [](FVector2D At, int32 Item) { return PersonalUIShortcutBars::DropItem(At, Item); };
	// Retail's double click (UseActionDeckItem: the binder's own use of an inventory item).
	E.Use = [](int32 Guid) { if (UACEUIGameplayBinder* B = Binder()) B->UseActionDeckItem(Guid); };
	// Dragging on the model (2026-12-03): the figure's part under a point of its picture, and Thwargle's outermost worn item of a region.
	E.ModelPartAt = [](FVector2D UV) { return PersonalUIBackpack::ModelPartAt(UV); };
	E.UpperWorn = [](int64 Mask) { return FPersonalNewInterface::UpperWornItem(Binder(), Mask); };
	// The own notices at the top of the screen (as retail's transient info line with the new interface on).
	E.Notice = [](const FString& Text) { PersonalUIHud::TakeNotice(Text); };
	// A mana stone or an item used on a target, dropped on the model: used on the character through Thwargle's use-with (his doll's call).
	E.Facts.ContentsKnown = [](int32 Pack)
	{
		// Second changes: the server's list of the pack's contents was received (ViewContents: every side pack at login, an opened one).
		const TSharedPtr<FACESession> S = Session();
		return S && S->GetContainerContents(Pack) != nullptr;
	};
	E.Facts.HouseTakes = [](int32 Guid) { return FPersonalNewInterface::CanStageHouseItem(Binder(), Guid); };
	E.Facts.UsedOnTarget = [](int32 Guid)
	{
		FACEWorldObject Obj;
		return Object(Guid, Obj) && ((Obj.ItemType & ACEItemType::ManaStone) != 0 || ACEItemUseable::IsTargeted(Obj.ItemUseable));
	};
	E.UseOnCharacter = [](int32 Guid) { FPersonalNewInterface::UseOnCharacter(Binder(), Guid); };
	// Fix round B: the pending use's one check for the own item slots, and its cursor over them (his calls, through the bridge).
	E.PendingUse = [](int32 Guid, PersonalUIBackpack::EUseAsk Ask)
	{
		using EAsk = FPersonalNewInterface::EUseTargetAsk;
		const EAsk To = Ask == PersonalUIBackpack::EUseAsk::Complete ? EAsk::Complete : Ask == PersonalUIBackpack::EUseAsk::CompleteOnCharacter ? EAsk::CompleteOnCharacter
			: Ask == PersonalUIBackpack::EUseAsk::Cancel ? EAsk::Cancel : EAsk::Pending;
		AACEPlayerController* PC = Controller();
		return FPersonalNewInterface::TakeUseTarget(PC ? PC->GetActionDeckBinder() : nullptr, PC, Guid, To);
	};
	E.UseCursor = [](int32 Guid, bool bCharacter)
	{
		AACEPlayerController* PC = Controller();
		FPersonalNewInterface::ShowUseTargetCursor(PC ? PC->GetActionDeckBinder() : nullptr, PC, Guid, bCharacter);
	};
	// Retail's examine: select, then the appraisal request; the binder opens its examine window on the answer.
	E.Examine = [](int32 Guid)
	{
		if (UACEClientSubsystem* C = Client())
		{
			C->SelectInventoryObject(Guid);
			C->SendIdentifyObject(Guid);
		}
	};
	E.PickWorld = [](FVector2D At) { return PickWorld(At); };
	E.IsOverOtherWindow = [](FVector2D At) { return IsOverOtherWindow(At); };
	E.SelectedPlayer = [] { return SelectedPlayer(); };
	E.NameOf = [](int32 Guid) { return NameOf(Guid); };
	E.IsVendorOpen = [] { return FPersonalNewInterface::IsVendorOpen(Binder()); };
	E.Ask = [](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
	{
		AACEPlayerController* PC = Controller();
		return PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, MoveTemp(OnAnswer));
	};
	E.SetBusyCursor = [](bool bBusy) { SetBusyCursor(bBusy); };
	// Stage D5 1c: as the system's own cursor message, so Slate asks the widgets under a still pointer at its next tick.
	E.RequestCursorQuery = [] { if (FSlateApplication::IsInitialized()) { FSlateApplication::Get().OnCursorSet(); } };
	// Stage D3 1b: retail's windows and drags.
	E.RetailAt = [](FVector2D At)
	{
		FDropTarget T;
		int32 Container = 0;
		const ERetailKind Kind = ERetailKind(FPersonalNewInterface::RetailTargetAt(Binder(), At, Container));
		if (Kind != ERetailKind::None)
		{
			T.Kind = EDropKind::Retail;
			T.RetailKind = Kind;
			T.Container = Container;
			T.Point = At;
		}
		return T;
	};
	E.IsOverRetailWindow = [](FVector2D At) { return FPersonalNewInterface::IsRetailWindowAt(Binder(), At); };
	E.IsOverNewWindow = [](FVector2D At) { return FPersonalNewInterface::IsCursorOverPiece(At); };
	E.GetRetailDrag = [](FPersonalUIBackpackRetailDrag& Out)
	{
		int32 FromList = 0;
		Out = FPersonalUIBackpackRetailDrag();
		if (!FPersonalNewInterface::GetRetailDrag(Binder(), Out.Item, Out.Amount, Out.ShortcutSlot, FromList))
		{
			return false;
		}
		Out.bFromSellList = FromList == 1;
		Out.bOtherList = FromList == 2;
		return true;
	};
	E.CancelRetailDrag = [] { FPersonalNewInterface::CancelRetailDrag(Binder()); };
	// Stage D4: an item retail drags that is not the character's (the loot and chest window): its icon at the pointer.
	E.ItemOf = [](int32 Guid, FPersonalUIBackpackItem& Out)
	{
		FACEWorldObject Obj;
		if (!Object(Guid, Obj))
		{
			return false;
		}
		Out = ItemFromObject(Obj);
		return true;
	};
	E.RemoveFromSellList = [](int32 Guid) { FPersonalNewInterface::RemoveFromSellList(Binder(), Guid); };
	E.RemoveShortcut = [](int32 Slot) { FPersonalNewInterface::RemoveShortcut(Binder(), Slot); };
	E.Now = [] { return FPlatformTime::Seconds(); };
	return E;
}
}
