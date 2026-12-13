#include "Personal/UI/PersonalUIActionDeckHold.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "ACEClientSubsystem.h"
#include "Mods/ACEPluginStyle.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeExit.h"
#include "Widgets/SWindow.h"

namespace PersonalUIActionDeckHoldData
{
	const FName SwitchTag(TEXT("PluginEnabled.actiondeck"));

	struct FDhState
	{
		/** The Plugin Manager's switch drawn disabled, and its own tooltip to give back. */
		TWeakPtr<SWidget> LockedSwitch;
		TSharedPtr<IToolTip> SwitchTip;
		double NextSearch = 0.0;
		/** The last search's cost (the console shows it). */
		double LastSearchMs = 0.0;
		int32 LastVisited = 0;
	};

	FDhState& DhState()
	{
		static FDhState S;
		return S;
	}

	UACEPluginSubsystem* DhPlugins()
	{
		UACEClientSubsystem* C = PersonalUITargetBar::Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UACEPluginSubsystem>() : nullptr;
	}

	TSharedPtr<SWidget> DhFindTagged(const TSharedRef<SWidget>& Widget, FName Tag)
	{
		if (Widget->GetTag() == Tag)
		{
			return Widget;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (const TSharedPtr<SWidget> Found = DhFindTagged(Children->GetChildAt(I), Tag))
			{
				return Found;
			}
		}
		return nullptr;
	}

	void DhLog(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Action Deck %s"), *Text);
	}

	void DhUnlockSwitch()
	{
		FDhState& S = DhState();
		if (const TSharedPtr<SWidget> Switch = S.LockedSwitch.Pin())
		{
			Switch->SetEnabled(true);
			Switch->SetToolTip(S.SwitchTip);
			DhLog(TEXT("switch in the Plugin Manager available again"));
		}
		S.LockedSwitch.Reset();
		S.SwitchTip.Reset();
	}

	/** The plugin desktops (the Plugin Manager's and the plugin bar's) near the top of a window's tree. */
	void DhFindDesktops(const TSharedRef<SWidget>& Widget, int32 Depth, TArray<TSharedRef<SWidget>>& Out, int32& Visited)
	{
		++Visited;
		static const FName DesktopType(TEXT("SACEPluginDesktop"));
		if (Widget->GetType() == DesktopType)
		{
			Out.Add(Widget);
			return;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 I = 0; Depth < 12 && Children && I < Children->Num(); ++I)
		{
			DhFindDesktops(Children->GetChildAt(I), Depth + 1, Out, Visited);
		}
	}

	/** The Plugin Manager's Enabled switch for the deck while it is shown (searched once a second until found). */
	void DhLockSwitch()
	{
		FDhState& S = DhState();
		if (S.LockedSwitch.IsValid() || !FSlateApplication::IsInitialized())
		{
			return;
		}
		const double Now = FPlatformTime::Seconds();
		if (Now < S.NextSearch)
		{
			return;
		}
		S.NextSearch = Now + 1.0;
		TArray<TSharedRef<SWidget>> Desktops;
		int32 Visited = 0;
		const double T0 = FPlatformTime::Seconds();
		for (const TSharedRef<SWindow>& Window : FSlateApplication::Get().GetInteractiveTopLevelWindows())
		{
			DhFindDesktops(Window, 0, Desktops, Visited);
		}
		ON_SCOPE_EXIT { S.LastSearchMs = (FPlatformTime::Seconds() - T0) * 1000.0; S.LastVisited = Visited; };
		for (const TSharedRef<SWidget>& Desktop : Desktops)
		{
			if (const TSharedPtr<SWidget> Switch = DhFindTagged(Desktop, SwitchTag))
			{
				S.SwitchTip = Switch->GetToolTip();
				Switch->SetEnabled(false);
				Switch->SetToolTip(FACEPluginStyle::Tooltip(FText::FromString(PersonalUIActionDeckHold::Tooltip)));
				S.LockedSwitch = Switch;
				DhLog(FString::Printf(TEXT("switch in the Plugin Manager drawn disabled (the new interface is on; %d widgets looked at, %d plugin desktops)"), Visited, Desktops.Num()));
				return;
			}
		}
	}
}

namespace PersonalUIActionDeckHold
{
void Tick()
{
	using namespace PersonalUIActionDeckHoldData;
	if (!FPersonalNewInterface::IsActive())
	{
		Release();
		return;
	}
	DhLockSwitch();
}

void Release()
{
	PersonalUIActionDeckHoldData::DhUnlockSwitch();
}

bool IsSwitchLocked()
{
	return PersonalUIActionDeckHoldData::DhState().LockedSwitch.IsValid();
}

FString Describe()
{
	using namespace PersonalUIActionDeckHoldData;
	const UACEPluginSubsystem* Plugins = DhPlugins();
	const TSharedPtr<FACEClientPlugin>* Deck = Plugins ? Plugins->Plugins.FindByPredicate([](const TSharedPtr<FACEClientPlugin>& P) { return P && P->Id == TEXT("actiondeck"); }) : nullptr;
	return FString::Printf(TEXT("plugin %s; Plugin Manager switch %s; last search %.3f ms, %d widgets"),
		!Deck ? TEXT("not found") : (*Deck)->Enabled ? TEXT("on") : TEXT("off"), IsSwitchLocked() ? TEXT("drawn disabled") : TEXT("as the Plugin Manager draws it"),
		DhState().LastSearchMs, DhState().LastVisited);
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.DeckHold"),
		TEXT("New interface: the Action Deck's state (off while the new interface is on; the Shortcut Bars replace it). Logs its state."),
		FConsoleCommandDelegate::CreateLambda([]
		{
			using namespace PersonalUIActionDeckHoldData;
			DhLog(FString::Printf(TEXT("(console): %s"), *Describe()));
		}));
}
}
