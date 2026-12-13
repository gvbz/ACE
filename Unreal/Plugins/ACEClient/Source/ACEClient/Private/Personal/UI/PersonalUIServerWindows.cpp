// New interface, stage G (2026-11-30): what the windows the server opens share (PersonalUIServerWindows.h).
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUILoot.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUISalvage.h"
#include "Personal/UI/PersonalUIBarber.h"
#include "Personal/UI/PersonalUIChess.h"
#include "Personal/UI/PersonalUITrade.h"
#include "Personal/UI/PersonalUIVendor.h"
#include "Personal/UI/PersonalUIHouse.h"
#include "Personal/UI/PersonalUIServerQuestions.h"
#include "ACEClientSubsystem.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "UI/ACEUIGameplayBinder.h"

namespace PersonalUIServerWindows
{
namespace
{
	struct FTargetEntry
	{
		FString WindowId;
		FTargetFn Target;
	};

	struct FState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		int32 NextId = 1;
		TMap<int32, FTargetEntry> Targets;
		TOptional<FMouseLookEnv> TestMouseLook;
		/** The windows holding the cursor now, and whether mouse look was toggled on when the first of them opened. */
		TSet<FString> CursorHolders;
		bool bRestoreToggled = false;
		TArray<int32> Replaced;
		// The silent switches: what retail had open last tick.
		int32 LastLoot = 0;
		bool bLastTrade = false;
		bool bLastVendor = false;
		bool bWasActive = false;
		bool bWasInWorld = false;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: server windows %s"), *Text);
	}

	AACEPlayerController* Controller()
	{
		UACEClientSubsystem* C = Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		return GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
	}

	FMouseLookEnv MouseLookEnv()
	{
		if (S().TestMouseLook.IsSet())
		{
			return S().TestMouseLook.GetValue();
		}
		FMouseLookEnv E;
		E.Get = [](bool& bToggled) { return FPersonalNewInterface::MouseLookState(Controller(), bToggled); };
		E.Set = [](bool bActive, bool bToggled) { FPersonalNewInterface::SetMouseLook(Controller(), bActive, bToggled); };
		return E;
	}
}

int32 RegisterDropTarget(const FString& WindowId, FTargetFn Target)
{
	const int32 Id = S().NextId++;
	S().Targets.Add(Id, {WindowId, MoveTemp(Target)});
	return Id;
}

void UnregisterDropTarget(int32 Id)
{
	S().Targets.Remove(Id);
}

bool HasDropTarget(const FString& WindowId)
{
	for (const auto& Pair : S().Targets)
	{
		if (Pair.Value.WindowId == WindowId && Pair.Value.Target)
		{
			return true;
		}
	}
	return false;
}

bool DropTargetAt(const FString& WindowId, FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out)
{
	Out = PersonalUIBackpack::FDropTarget();
	for (const auto& Pair : S().Targets)
	{
		if (Pair.Value.WindowId == WindowId && Pair.Value.Target && Pair.Value.Target(Absolute, Out))
		{
			return true;
		}
	}
	return false;
}

FSilentCloses SilentCloses(int32 LastLoot, int32 Loot, bool bLastTrade, bool bTrade, bool bVendor, int32 SessionOpenContainer, int32 SessionTradePartner)
{
	FSilentCloses Out;
	// Retail's ShowVendorPanel and ShowTradePanel clear its loot window without NoLongerViewingContents (its own close sends it and
	// clears the session's open container, so a container the session still has open was dropped silently).
	if (LastLoot != 0 && Loot == 0 && (bTrade || bVendor) && SessionOpenContainer == LastLoot)
	{
		Out.LootClosed = LastLoot;
	}
	// Retail's ShowExternalContainer clears its trade without CloseTradeNegotiations.
	if (bLastTrade && !bTrade && Loot != 0 && LastLoot == 0 && SessionTradePartner != 0)
	{
		Out.bTradeClosed = true;
	}
	return Out;
}

// --- Mouse look ------------------------------------------------------------------------------------------------------------

void SetMouseLookEnvForTests(const FMouseLookEnv* Env)
{
	S().TestMouseLook = Env ? TOptional<FMouseLookEnv>(*Env) : TOptional<FMouseLookEnv>();
	S().CursorHolders.Reset();
	S().bRestoreToggled = false;
}

void OnCursorWindowOpened(const FString& Key)
{
	FState& St = S();
	if (St.CursorHolders.Contains(Key))
	{
		return;
	}
	const FMouseLookEnv E = MouseLookEnv();
	if (St.CursorHolders.Num() == 0)
	{
		bool bToggled = false;
		const bool bActive = E.Get && E.Get(bToggled);
		St.bRestoreToggled = bActive && bToggled;
		if (bActive && E.Set)
		{
			// The cursor shows (put back where the look started, as the controller's own end of mouse look).
			E.Set(false, false);
			Log(FString::Printf(TEXT("mouse look ended (%s opened; it was %s)"), *Key, bToggled ? TEXT("toggled") : TEXT("held")));
		}
	}
	St.CursorHolders.Add(Key);
}

void OnCursorWindowClosed(const FString& Key)
{
	FState& St = S();
	if (St.CursorHolders.Remove(Key) == 0 || St.CursorHolders.Num() > 0)
	{
		return;
	}
	if (St.bRestoreToggled)
	{
		St.bRestoreToggled = false;
		const FMouseLookEnv E = MouseLookEnv();
		bool bToggled = false;
		const bool bActive = E.Get && E.Get(bToggled);
		if (!bActive && E.Set)
		{
			E.Set(true, true);
			Log(FString::Printf(TEXT("mouse look back (%s closed; it was toggled)"), *Key));
		}
	}
}

FString DescribeMouseLook()
{
	TArray<FString> Holders = S().CursorHolders.Array();
	Holders.Sort();
	return FString::Printf(TEXT("cursor held by [%s], back on close: %s"), *FString::Join(Holders, TEXT(", ")), S().bRestoreToggled ? TEXT("yes") : TEXT("no"));
}

// --- The game --------------------------------------------------------------------------------------------------------------

void SetClientSource(TFunction<UACEClientSubsystem*()> Source)
{
	S().ClientSource = MoveTemp(Source);
}

UACEClientSubsystem* Client()
{
	return S().ClientSource ? S().ClientSource() : nullptr;
}

UACEUIGameplayBinder* Binder()
{
	AACEPlayerController* PC = Controller();
	return PC ? PC->GetActionDeckBinder() : nullptr;
}

void Register()
{
	Unregister();
	FState& St = S();
	// The examine window: the new one shows every appraisal while the new interface is on.
	St.Replaced.Add(FPersonalNewInterface::RegisterReplacedWindow(TEXT("RootGameplay_FloatyExamination_Field")));
	// The window the vendor, trade, loot and salvage share: hidden while one of them is open (server windows run 2: all four are new;
	// the house sign stays retail's).
	St.Replaced.Add(FPersonalNewInterface::RegisterReplacedWindowWhen(TEXT("RootGameplay_FloatyEnvPanel_Field"), []
	{
		const UACEUIGameplayBinder* B = Binder();
		FPersonalNewInterface::FRetailSalvage Salvage;
		// Housing windows (plan 45): the crystal's panel is the new House window too.
		return FPersonalNewInterface::RetailLootContainer(B) != 0 || FPersonalNewInterface::IsRetailVendorOpen(B) || FPersonalNewInterface::IsRetailTradeOpen(B)
			|| FPersonalNewInterface::ReadRetailSalvage(B, Salvage) || FPersonalNewInterface::IsRetailHouseOpen(B);
	}));
	PersonalUIExamine::Register();
	PersonalUILoot::Register();
	PersonalUIVendor::Register();
	PersonalUISalvage::Register();
	PersonalUITrade::Register();
	PersonalUIHouse::Register();
	PersonalUIBarber::Register();
	PersonalUIChess::Register();
	// Retail's offered mark in the Backpack and the pack windows (the sell list, the trade, the salvage queue).
	PersonalUIBackpack::SetOfferedSource([](int32 Guid) { return FPersonalNewInterface::IsActive() && FPersonalNewInterface::IsRetailOffered(Binder(), Guid); });
}

void Unregister()
{
	for (const int32 Id : S().Replaced)
	{
		FPersonalNewInterface::Unregister(Id);
	}
	S().Replaced.Reset();
	PersonalUIExamine::Unregister();
	PersonalUILoot::Unregister();
	PersonalUIVendor::Unregister();
	PersonalUISalvage::Unregister();
	PersonalUITrade::Unregister();
	PersonalUIHouse::Unregister();
	PersonalUIBarber::Unregister();
	PersonalUIChess::Unregister();
	PersonalUIBackpack::SetOfferedSource(nullptr);
}

void Reset()
{
	PersonalUIExamine::Close(TEXT("reset"));
	PersonalUILoot::Reset();
	PersonalUIVendor::Reset();
	PersonalUISalvage::Reset();
	PersonalUITrade::Reset();
	PersonalUIHouse::Reset();
	PersonalUIBarber::Reset();
	PersonalUIChess::Reset();
	PersonalUIServerQuestions::Reset();
	S().CursorHolders.Reset();
	S().bRestoreToggled = false;
	S().LastLoot = 0;
	S().bLastTrade = S().bLastVendor = false;
}

void OnInterfaceSwitched(bool bOn)
{
	// Gvbz (2026-11-30): switching with the examine window open closes it at the switch (retail's when turning on, the new one when
	// turning off). The vendor, trade, loot and salvage windows block the switch until they are closed. Server windows run 2: chess and
	// the barber close at the switch (the game goes on; the barber is cancelled, the server told).
	PersonalUIBarber::OnInterfaceSwitched();
	PersonalUIChess::OnInterfaceSwitched();
	if (bOn)
	{
		if (FPersonalNewInterface::IsRetailExamineShown(Binder()))
		{
			FPersonalNewInterface::CloseRetailExamination(Binder());
			Log(TEXT("retail's examine window closed at the switch"));
		}
	}
	else
	{
		PersonalUIExamine::Close(TEXT("the interface switch"));
		PersonalUILoot::Reset();
		PersonalUIVendor::Reset();
		PersonalUISalvage::Reset();
		PersonalUITrade::Reset();
		PersonalUIHouse::Reset();
		PersonalUIServerQuestions::Reset();
	}
}

void Tick(float DeltaTime)
{
	FState& St = S();
	UACEClientSubsystem* C = Client();
	const bool bInWorld = C && C->GetSessionState() == EACESessionState::InWorld;
	if (St.bWasInWorld && !bInWorld)
	{
		Reset();
	}
	St.bWasInWorld = bInWorld;
	const bool bActive = FPersonalNewInterface::IsActive();
	if (bActive != St.bWasActive)
	{
		St.bWasActive = bActive;
		OnInterfaceSwitched(bActive);
	}
	UACEUIGameplayBinder* B = Binder();
	if (bInWorld && B)
	{
		// Retail's silent switches (gvbz, 2026-11-30: the new windows send the close).
		const int32 Loot = FPersonalNewInterface::RetailLootContainer(B);
		const bool bTrade = FPersonalNewInterface::IsRetailTradeOpen(B);
		const bool bVendor = FPersonalNewInterface::IsRetailVendorOpen(B);
		const TSharedPtr<FACESession> Session = C->GetSession();
		if (bActive && Session)
		{
			const FSilentCloses Tell = SilentCloses(St.LastLoot, Loot, St.bLastTrade, bTrade, bVendor, Session->GetOpenExternalContainerGuid(), Session->GetTradePartnerGuid());
			if (Tell.LootClosed != 0)
			{
				C->SendNoLongerViewingContents(Tell.LootClosed);
				Log(FString::Printf(TEXT("loot 0x%08X closed by the %s opening: the server told (NoLongerViewingContents)"), uint32(Tell.LootClosed), bVendor ? TEXT("vendor") : TEXT("trade")));
			}
			if (Tell.bTradeClosed)
			{
				C->SendCloseTrade();
				Log(TEXT("trade closed by the loot window opening: the server told (CloseTradeNegotiations)"));
			}
		}
		St.LastLoot = Loot;
		St.bLastTrade = bTrade;
		St.bLastVendor = bVendor;
	}
	PersonalUIExamine::Tick(DeltaTime);
	PersonalUILoot::Tick(DeltaTime);
	PersonalUIVendor::Tick(DeltaTime);
	PersonalUISalvage::Tick(DeltaTime);
	PersonalUITrade::Tick(DeltaTime);
	PersonalUIHouse::Tick(DeltaTime);
	PersonalUIBarber::Tick(DeltaTime);
	PersonalUIChess::Tick(DeltaTime);
}

FString Describe()
{
	return FString::Printf(TEXT("%s; %s; %s; %s; %s; %s; %s; drop targets %d"), *PersonalUIExamine::Describe(), *PersonalUILoot::Describe(), *PersonalUIVendor::Describe(),
		*PersonalUISalvage::Describe(), *PersonalUITrade::Describe(), *PersonalUIHouse::Describe(), *DescribeMouseLook(), S().Targets.Num());
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.Server"),
		TEXT("New interface, stage G: the windows the server opens. log (their state, the mouse look kept, the drop targets)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>&)
		{
			Log(TEXT("(console): ") + Describe());
		}));
}
}
