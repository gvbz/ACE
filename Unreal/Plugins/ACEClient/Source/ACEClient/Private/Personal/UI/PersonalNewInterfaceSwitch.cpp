#include "Personal/UI/PersonalNewInterfaceSwitch.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Misc/ConfigCacheIni.h"

namespace PersonalNewInterfaceSwitch
{
	constexpr const TCHAR* StateSection = TEXT("Personal.NewInterface");
}

const TArray<FString>& FPersonalNewInterfaceSwitch::AlwaysShownWindows()
{
	// ApplyClassicGameplayDefaultVisibility (ACEUILayoutResolver.cpp), then the four numbered chat windows.
	static const TArray<FString> Windows = {
		TEXT("RootGameplay_Radar_Field"),
		TEXT("RootGameplay_FloatySideVitals_Field"),
		TEXT("RootGameplay_FloatyIndicators_Field"),
		TEXT("RootGameplay_FloatyToolbar_Field"),
		TEXT("RootGameplay_FloatyMainChat_Field"),
		TEXT("RootGameplay_FloatyChat1_Field"),
		TEXT("RootGameplay_FloatyChat2_Field"),
		TEXT("RootGameplay_FloatyChat3_Field"),
		TEXT("RootGameplay_FloatyChat4_Field"),
	};
	return Windows;
}

FString FPersonalNewInterfaceSwitch::NoticeText(const FString& Window)
{
	return FString::Printf(TEXT("Close the %s to switch the interface."), *Window);
}

FPersonalNewInterfaceSwitch::FPersonalNewInterfaceSwitch(FActions InActions)
	: Actions(MoveTemp(InActions))
{
}

void FPersonalNewInterfaceSwitch::LoadStored()
{
	bApplied = PersonalNewInterfaceKeys::ActiveSet() == PersonalNewInterfaceKeys::ESet::NewInterface;
	WaypointBefore.Reset();
	bool bBefore = false;
	if (GConfig->GetBool(PersonalNewInterfaceSwitch::StateSection, TEXT("WaypointBefore"), bBefore, GGameUserSettingsIni))
	{
		WaypointBefore = bBefore;
	}
	DeckBefore.Reset();
	if (GConfig->GetBool(PersonalNewInterfaceSwitch::StateSection, TEXT("ActionDeckBefore"), bBefore, GGameUserSettingsIni))
	{
		DeckBefore = bBefore;
	}
	ThirdEyeBefore.Reset();
	if (GConfig->GetBool(PersonalNewInterfaceSwitch::StateSection, TEXT("ThirdEyeBefore"), bBefore, GGameUserSettingsIni))
	{
		ThirdEyeBefore = bBefore;
	}
	GlobalInventoryBefore.Reset();
	if (GConfig->GetBool(PersonalNewInterfaceSwitch::StateSection, TEXT("GlobalInventoryBefore"), bBefore, GGameUserSettingsIni))
	{
		GlobalInventoryBefore = bBefore;
	}
}

void FPersonalNewInterfaceSwitch::Update(bool bWanted, bool bReady, const FString& Blocking)
{
	if (bApplied)
	{
		KeepWaypointOff();
		KeepDeckOff();
		KeepThirdEyeOff();
		KeepGlobalInventoryOff();
	}
	if (!bReady)
	{
		// Leaving the world: the retail interface is built again at the next world entry.
		if (bWorldApplied)
		{
			FPersonalNewInterface::SetActive(false);
			bWorldApplied = false;
			Hidden.Reset();
			Actions.SetLayer(false);
		}
		WaitingFor.Reset();
		return;
	}
	if (bApplied && bWanted && !bWorldApplied)
	{
		// World entry with the new interface on: the retail interface has set its default visibility.
		ApplyWorld(true);
	}
	if (bWanted == bApplied)
	{
		WaitingFor.Reset();
		return;
	}
	if (!Blocking.IsEmpty())
	{
		if (WaitingFor.IsEmpty())
		{
			Actions.Notice(NoticeText(Blocking));
		}
		WaitingFor = Blocking;
		return;
	}
	WaitingFor.Reset();
	if (bWanted)
	{
		TurnOn();
	}
	else
	{
		TurnOff();
	}
}

void FPersonalNewInterfaceSwitch::TurnOn()
{
	if (!Actions.SwapKeys(true))
	{
		return;
	}
	StoreWaypointBefore();
	Actions.SetWaypointEnabled(false);
	StoreDeckBefore();
	if (Actions.SetDeckEnabled)
	{
		Actions.SetDeckEnabled(false);
	}
	StoreThirdEyeBefore();
	if (Actions.SetThirdEyeEnabled)
	{
		Actions.SetThirdEyeEnabled(false);
	}
	StoreGlobalInventoryBefore();
	if (Actions.SetGlobalInventoryEnabled)
	{
		Actions.SetGlobalInventoryEnabled(false);
	}
	bApplied = true;
	ApplyWorld(true);
	UE_LOG(LogTemp, Log, TEXT("NewInterface: on (Waypoint was %s, the Action Deck was %s, Third Eye was %s, Global Inventory was %s)"), WaypointBefore.Get(false) ? TEXT("on") : TEXT("off"),
		DeckBefore.Get(false) ? TEXT("on") : TEXT("off"), ThirdEyeBefore.Get(false) ? TEXT("on") : TEXT("off"), GlobalInventoryBefore.Get(false) ? TEXT("on") : TEXT("off"));
}

void FPersonalNewInterfaceSwitch::TurnOff()
{
	ApplyWorld(false);
	if (WaypointBefore.IsSet() && *WaypointBefore != Actions.IsWaypointEnabled())
	{
		Actions.SetWaypointEnabled(*WaypointBefore);
	}
	WaypointBefore.Reset();
	GConfig->RemoveKey(PersonalNewInterfaceSwitch::StateSection, TEXT("WaypointBefore"), GGameUserSettingsIni);
	// The Action Deck back as the player left it.
	if (DeckBefore.IsSet() && Actions.IsDeckEnabled && Actions.SetDeckEnabled && *DeckBefore != Actions.IsDeckEnabled())
	{
		Actions.SetDeckEnabled(*DeckBefore);
	}
	DeckBefore.Reset();
	GConfig->RemoveKey(PersonalNewInterfaceSwitch::StateSection, TEXT("ActionDeckBefore"), GGameUserSettingsIni);
	// Third Eye back as the player left it (its own saved state is not read or changed).
	if (ThirdEyeBefore.IsSet() && Actions.IsThirdEyeEnabled && Actions.SetThirdEyeEnabled && *ThirdEyeBefore != Actions.IsThirdEyeEnabled())
	{
		Actions.SetThirdEyeEnabled(*ThirdEyeBefore);
	}
	ThirdEyeBefore.Reset();
	GConfig->RemoveKey(PersonalNewInterfaceSwitch::StateSection, TEXT("ThirdEyeBefore"), GGameUserSettingsIni);
	// The Global Inventory plugin back as the player left it (its own data is not read or changed).
	if (GlobalInventoryBefore.IsSet() && Actions.IsGlobalInventoryEnabled && Actions.SetGlobalInventoryEnabled
		&& *GlobalInventoryBefore != Actions.IsGlobalInventoryEnabled())
	{
		Actions.SetGlobalInventoryEnabled(*GlobalInventoryBefore);
	}
	GlobalInventoryBefore.Reset();
	GConfig->RemoveKey(PersonalNewInterfaceSwitch::StateSection, TEXT("GlobalInventoryBefore"), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	Actions.SwapKeys(false);
	bApplied = false;
	UE_LOG(LogTemp, Log, TEXT("NewInterface: off"));
}

void FPersonalNewInterfaceSwitch::ApplyWorld(bool bOn)
{
	if (bOn)
	{
		Hidden.Reset();
		const TArray<FString> Replaced = FPersonalNewInterface::ReplacedWindows();
		for (const FString& Name : AlwaysShownWindows())
		{
			if (Replaced.Contains(Name) && Actions.IsElementVisible(Name))
			{
				Actions.SetElementVisible(Name, false);
				Hidden.Add(Name);
			}
		}
		bWorldApplied = true;
		FPersonalNewInterface::SetActive(true);
		Actions.SetLayer(true);
	}
	else if (bWorldApplied)
	{
		Actions.SetLayer(false);
		FPersonalNewInterface::SetActive(false);
		bWorldApplied = false;
		// Shows again the retail windows that were visible when the new interface hid them.
		for (const FString& Name : Hidden)
		{
			Actions.SetElementVisible(Name, true);
		}
		Hidden.Reset();
	}
}

void FPersonalNewInterfaceSwitch::KeepWaypointOff()
{
	if (Actions.IsWaypointEnabled())
	{
		Actions.SetWaypointEnabled(false);
		UE_LOG(LogTemp, Log, TEXT("NewInterface: Waypoint was enabled again; turned it off while the new interface is on"));
	}
}

void FPersonalNewInterfaceSwitch::KeepDeckOff()
{
	if (Actions.IsDeckEnabled && Actions.SetDeckEnabled && Actions.IsDeckEnabled())
	{
		// The new interface was on before this build (no earlier state stored): the deck's state now is the player's.
		if (!DeckBefore.IsSet())
		{
			StoreDeckBefore();
		}
		Actions.SetDeckEnabled(false);
		UE_LOG(LogTemp, Log, TEXT("NewInterface: the Action Deck was enabled again; turned it off while the new interface is on"));
	}
}

void FPersonalNewInterfaceSwitch::KeepThirdEyeOff()
{
	if (Actions.IsThirdEyeEnabled && Actions.SetThirdEyeEnabled && Actions.IsThirdEyeEnabled())
	{
		// The new interface was on before this build (no earlier state stored): Third Eye's state now is the player's.
		if (!ThirdEyeBefore.IsSet())
		{
			StoreThirdEyeBefore();
		}
		Actions.SetThirdEyeEnabled(false);
		UE_LOG(LogTemp, Log, TEXT("NewInterface: Third Eye was enabled again; turned it off while the new interface is on"));
	}
}

void FPersonalNewInterfaceSwitch::KeepGlobalInventoryOff()
{
	if (Actions.IsGlobalInventoryEnabled && Actions.SetGlobalInventoryEnabled && Actions.IsGlobalInventoryEnabled())
	{
		// The new interface was on before this build (no earlier state stored): the plugin's state now is the player's.
		if (!GlobalInventoryBefore.IsSet())
		{
			StoreGlobalInventoryBefore();
		}
		Actions.SetGlobalInventoryEnabled(false);
		UE_LOG(LogTemp, Log, TEXT("NewInterface: Global Inventory was enabled again; turned it off while the new interface is on"));
	}
}

void FPersonalNewInterfaceSwitch::StoreGlobalInventoryBefore()
{
	if (!Actions.IsGlobalInventoryEnabled)
	{
		return;
	}
	GlobalInventoryBefore = Actions.IsGlobalInventoryEnabled();
	GConfig->SetBool(PersonalNewInterfaceSwitch::StateSection, TEXT("GlobalInventoryBefore"), *GlobalInventoryBefore, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FPersonalNewInterfaceSwitch::StoreThirdEyeBefore()
{
	if (!Actions.IsThirdEyeEnabled)
	{
		return;
	}
	ThirdEyeBefore = Actions.IsThirdEyeEnabled();
	GConfig->SetBool(PersonalNewInterfaceSwitch::StateSection, TEXT("ThirdEyeBefore"), *ThirdEyeBefore, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FPersonalNewInterfaceSwitch::StoreDeckBefore()
{
	if (!Actions.IsDeckEnabled)
	{
		return;
	}
	// Stored, so a restart with the new interface on still knows what to give back.
	DeckBefore = Actions.IsDeckEnabled();
	GConfig->SetBool(PersonalNewInterfaceSwitch::StateSection, TEXT("ActionDeckBefore"), *DeckBefore, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FPersonalNewInterfaceSwitch::StoreWaypointBefore()
{
	// Stored, so a restart with the new interface on still knows what to restore.
	WaypointBefore = Actions.IsWaypointEnabled();
	GConfig->SetBool(PersonalNewInterfaceSwitch::StateSection, TEXT("WaypointBefore"), *WaypointBefore, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}
