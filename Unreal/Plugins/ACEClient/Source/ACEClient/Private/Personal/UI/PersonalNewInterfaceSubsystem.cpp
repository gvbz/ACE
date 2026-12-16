#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUIWikiWindow.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUIRemoteArrow.h"
#include "Personal/UI/PersonalUIPressMove.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUICommunity.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUIQuests.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIModalCamera.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUIThumbButtons.h"
#include "Personal/UI/PersonalUIActionDeckHold.h"
#include "Personal/UI/PersonalUIAmountWindow.h"
#include "Personal/UI/PersonalUISplitWindow.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Personal/PersonalGameRunConsole.h"
#include "Personal/UI/PersonalCombatTextWidget.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIPluginBar.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalNewInterfacePlugin.h"
#include "Personal/UI/PersonalSelectionLog.h"
#include "Personal/UI/PersonalUIWorldGate.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "ACEDesktopDisplay.h"
#include "Personal/UI/PersonalUIHide.h"
#include "ACEClientSubsystem.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "ACERuntimeOptions.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Mods/ACEPluginSubsystem.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "Widgets/Layout/SConstraintCanvas.h"

namespace PersonalNewInterfaceConsole
{
	TAutoConsoleVariable<int32> CVarNewInterface(TEXT("personal.NewInterface"), -1,
		TEXT("-1 follows the New Interface check box, 0 off, 1 on. Not saved. The switch waits while a vendor, trade, loot or salvage window or the keyboard layout window is open."));
	TAutoConsoleVariable<FString> CVarCurrent(TEXT("personal.NewInterface.Current"), TEXT("Off."),
		TEXT("Read only: wanted and applied state, what the switch waits for, the active key set, Waypoint and its remembered state, registered takeovers. Updated about once a second."), ECVF_ReadOnly);

	FAutoConsoleCommandWithWorld Log(TEXT("personal.NewInterface.Log"),
		TEXT("Writes the new interface's state to the log (as personal.NewInterface.Current)."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
			const UPersonalNewInterfaceSubsystem* NewInterface = GI ? GI->GetSubsystem<UPersonalNewInterfaceSubsystem>() : nullptr;
			UE_LOG(LogTemp, Display, TEXT("NewInterface: %s"), NewInterface ? *NewInterface->Describe() : TEXT("no game instance"));
		}));
}

class FPersonalNewInterfaceInput final : public IInputProcessor
{
public:
	explicit FPersonalNewInterfaceInput(UPersonalNewInterfaceSubsystem* InHost) : Host(InHost) {}
	virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override
	{
		// Own chat windows: Begin chat and Toggle Chat Entry give the keyboard to the own input (his entries are hidden); his chat
		// window keys open and close the own chat windows.
		// Hide UI: while hidden, a key that would open, close or change a window, the chat keys and Escape do nothing.
		if (PersonalUIHide::EatsKey(Event))
		{
			return true;
		}
		if (PersonalUIChat::HandleKeyDown(Event))
		{
			return true;
		}
		return Host.IsValid() && Host->HandleEscapeKey(Event);
	}
	// While a ConfirmWindow is open, a second mouse button that is not a camera button is eaten (PersonalUIModalCamera::EatsPress).
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event) override
	{
		// Automation build B thumb keys: a thumb button over an own window or piece goes to the game as over the world (it brings no layer in front).
		// Hide UI: a hidden question window takes no press (CountModals).
		if (!PersonalUIModalCamera::EatsPress(PersonalUIHide::CountModals(SPersonalUIModal::NumOpen()), App.GetPressedMouseButtons(), Event) && Thumb(App, Event, IE_Pressed))
		{
			return true;
		}
		// The layer order: a press on a new window or a plugin window brings its layer in front of the other.
		if (FPersonalNewInterface::IsActive())
		{
			PersonalUILayerOrder::OnPress(Event.GetScreenSpacePosition());
		}
		return PersonalUIModalCamera::EatsPress(PersonalUIHide::CountModals(SPersonalUIModal::NumOpen()), App.GetPressedMouseButtons(), Event);
	}
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent& Event) override
	{
		if (PersonalUIModalCamera::EatsPress(PersonalUIHide::CountModals(SPersonalUIModal::NumOpen()), App.GetPressedMouseButtons(), Event))
		{
			return true;
		}
		return Thumb(App, Event, IE_DoubleClick);
	}
	// Stage D3: an item dragged from the Backpack page is dropped where the left button is let go, wherever that is (another
	// window, the world); the release goes no further, so the world takes no click from it.
	virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& Event) override
	{
		// 2026-11-29: unlocked, a drag that started on a part of a HUD piece moves the piece past the threshold (PersonalUIPressMove.h).
		if (PersonalUIPressMove::IsArmed() && Event.IsMouseButtonDown(EKeys::LeftMouseButton)
			&& PersonalUIPressMove::Move(Event.GetScreenSpacePosition(), Event.IsShiftDown()))
		{
			return true;
		}
		if (PersonalUIBackpack::IsDragging())
		{
			PersonalUIBackpack::DragTo(Event.GetScreenSpacePosition());
		}
		// Stage E2: a spell dragged from the Spellbook page.
		if (PersonalUISpells::IsDragging())
		{
			PersonalUISpells::DragTo(Event.GetScreenSpacePosition());
		}
		return false;
	}
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& App, const FPointerEvent& Event) override
	{
		// A thumb button let go over an own window or piece: the game sees the release as it saw the press.
		if (Thumb(App, Event, IE_Released))
		{
			return true;
		}
		// The end of a piece's move started on a part (no click); released within the threshold, the part's click goes on.
		if (Event.GetEffectingButton() == EKeys::LeftMouseButton && PersonalUIPressMove::IsArmed() && PersonalUIPressMove::Release())
		{
			return true;
		}
		if (Event.GetEffectingButton() == EKeys::LeftMouseButton && PersonalUIBackpack::IsDragging())
		{
			PersonalUIBackpack::DropAt(Event.GetScreenSpacePosition());
			return true;
		}
		if (Event.GetEffectingButton() == EKeys::LeftMouseButton && PersonalUISpells::IsDragging())
		{
			PersonalUISpells::DropAt(Event.GetScreenSpacePosition());
			return true;
		}
		// Stage D3 1b: retail's own drag let go over the new interface is the new interface's (never a drop on the ground).
		if (Event.GetEffectingButton() == EKeys::LeftMouseButton && FPersonalNewInterface::IsActive()
			&& PersonalUIBackpack::HandleRetailRelease(Event.GetScreenSpacePosition()))
		{
			return true;
		}
		return false;
	}
	virtual const TCHAR* GetDebugName() const override { return TEXT("PersonalNewInterface"); }
private:
	bool Thumb(FSlateApplication& App, const FPointerEvent& Event, EInputEvent Kind) const
	{
		if (!PersonalUIThumbButtons::IsThumb(Event.GetEffectingButton()) || !FPersonalNewInterface::IsActive() || !Host.IsValid())
		{
			return false;
		}
		UGameInstance* Instance = Host->GetGameInstance();
		return PersonalUIThumbButtons::Handle(App, Instance ? Instance->GetGameViewportClient() : nullptr, Event, Kind);
	}
	TWeakObjectPtr<UPersonalNewInterfaceSubsystem> Host;
};

bool UPersonalNewInterfaceSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UPersonalNewInterfaceSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UACEClientSubsystem>();
	Collection.InitializeDependency<UACEPluginSubsystem>();
	// The plugin entry New Interface: the old option's choice moved once into the plugins' settings file.
	if (UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())
	{
		PersonalNewInterfacePlugin::MigrateSaved(*Plugins);
	}
	// Stage D1: the keys of the renamed actions (Journal to Quests, Map to World) move to the new ids before the key sets are used,
	// and the saved keys of the removed action (Books) go.
	PersonalNewInterfaceKeys::RenameActions();
	PersonalNewInterfaceKeys::RemoveActions();
	PersonalNewInterfaceKeys::CheckAtStart();
	// Run 2: the one-time change of a new key set saved before the Keybinds page (the removed commands, the tab commands).
	PersonalUIKeybinds::UpgradeAtStart();
	PersonalUIMenu::RegisterKeys();

	FPersonalNewInterfaceSwitch::FActions Actions;
	Actions.SwapKeys = [](bool bNewInterface)
	{
		return PersonalNewInterfaceKeys::Swap(bNewInterface ? PersonalNewInterfaceKeys::ESet::NewInterface : PersonalNewInterfaceKeys::ESet::Retail);
	};
	Actions.IsWaypointEnabled = [this]
	{
		const UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>();
		return Plugins && Plugins->IsWaypointEnabled();
	};
	Actions.SetWaypointEnabled = [this](bool bEnabled)
	{
		// SetEnabled stops the plugin; the plugin bar's next refresh closes its windows (panel, map, arrow, dungeon map, route).
		if (UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())
		{
			Plugins->SetEnabled(TEXT("waypoint"), bEnabled);
		}
	};
	// The Shortcut Bars (2026-11-29): Thwargle's Action Deck plugin off while the new interface is on, as Waypoint (its registry entry
	// through the public calls; its files are never opened).
	Actions.IsDeckEnabled = [this]
	{
		const UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>();
		return Plugins && Plugins->Plugins.ContainsByPredicate([](const TSharedPtr<FACEClientPlugin>& P) { return P && P->Id == TEXT("actiondeck") && P->Enabled; });
	};
	Actions.SetDeckEnabled = [this](bool bEnabled)
	{
		if (UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())
		{
			Plugins->SetEnabled(TEXT("actiondeck"), bEnabled);
		}
	};
	// Automation build 4: Thwargle's Third Eye off while the new interface is on (Find Target replaces it), as the deck: its registry
	// entry through the public calls; its files and its saved state are never opened.
	Actions.IsThirdEyeEnabled = [this]
	{
		const UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>();
		return Plugins && Plugins->Plugins.ContainsByPredicate([](const TSharedPtr<FACEClientPlugin>& P) { return P && P->Id == TEXT("thirdeye") && P->Enabled; });
	};
	Actions.SetThirdEyeEnabled = [this](bool bEnabled)
	{
		if (UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())
		{
			Plugins->SetEnabled(TEXT("thirdeye"), bEnabled);
		}
	};
	// Item database (2026-12-08): the Global Inventory plugin off while the new interface is on (the own item database replaces its saving),
	// as Third Eye: its registry entry through the public calls; its files and its saved data are never opened.
	Actions.IsGlobalInventoryEnabled = [this]
	{
		const UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>();
		return Plugins && Plugins->Plugins.ContainsByPredicate([](const TSharedPtr<FACEClientPlugin>& P) { return P && P->Id == TEXT("global_inventory") && P->Enabled; });
	};
	Actions.SetGlobalInventoryEnabled = [this](bool bEnabled)
	{
		if (UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())
		{
			Plugins->SetEnabled(TEXT("global_inventory"), bEnabled);
		}
	};

	Actions.IsElementVisible = [this](const FString& Name)
	{
		const UACEClientSubsystem* Client = GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
		const UACEUIElementManager* Manager = Client ? Client->GetUIElementManager() : nullptr;
		const TSharedPtr<FACEUIElement> Element = Manager ? Manager->FindElementByName(Name) : nullptr;
		return Element.IsValid() && Element->bVisible;
	};
	Actions.SetElementVisible = [this](const FString& Name, bool bVisible)
	{
		const UACEClientSubsystem* Client = GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
		if (UACEUIElementManager* Manager = Client ? Client->GetUIElementManager() : nullptr)
		{
			Manager->SetElementVisibleByName(Name, bVisible);
		}
	};
	Actions.SetLayer = [this](bool bShown) { SetLayer(bShown); };
	Actions.Notice = [this](const FString& Text)
	{
		// A local line in the chat log; nothing is sent to the server.
		if (UACEClientSubsystem* Client = GetGameInstance()->GetSubsystem<UACEClientSubsystem>())
		{
			Client->ReceiveChatMessage(Text, FString(), ACEChatMessageType::System);
		}
	};
	Switch = MakeUnique<FPersonalNewInterfaceSwitch>(MoveTemp(Actions));
	Switch->LoadStored();
	// The target bar in the retail toolbar's layout: the retail toolbar and the retail spell bar are replaced while the new interface is on.
	PersonalUITargetToolbar::RegisterReplacedWindows();
	// Stage F: the retail vitals and indicators are replaced; retail's effects and link status pages open the own windows.
	PersonalUIHud::RegisterReplaced();
	PersonalUIHud::RegisterTakeovers();
	// Own chat windows: his five chat windows are replaced by the own ones.
	PersonalUIChat::RegisterReplaced();
	// Map build 3: retail's radar is replaced by the Compass; the key action personal.Compass.
	PersonalUICompass::Register();

	// The frame windows follow the client's options for floating windows, the UI lock too, as the plugin windows do (gvbz,
	// 2026-11-26). The lock as it is set: the client's IsUiLocked reads as off while Quick-show is held.
	PersonalUIWindows::SetOptionsSource([this]
	{
		FPersonalUIDeskOptions Options;
		const UACEClientSubsystem* Client = GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
		const UACEUIElementManager* Manager = Client ? Client->GetUIElementManager() : nullptr;
		Options.bKeepOnScreen = ACERuntimeOptions::Get(TEXT("ConstrainUIWindows")) > .5f;
		Options.bSnap = PersonalUIWindowSettings::IsSnapOn();
		Options.bQuickShow = Manager && Manager->IsQuickShowUi();
		Options.bUiLocked = Manager && Manager->IsUiLocked();
		return Options;
	});

	// Stage D2: the Backpack page reads the inventory from the client.
	PersonalUIBackpack::SetClientSource([this]
	{
		return GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	});
	// Stage D5: the target bar reads the selected object from the client.
	PersonalUITargetBar::SetClientSource([this]
	{
		return GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	});
	// Stage E1: the Character pages read the character from the client.
	PersonalUICharacter::SetClientSource([this]
	{
		return GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	});
	// Stage E2: the Spells pages read the spellbook and the components from the client.
	PersonalUISpells::SetClientSource([this]
	{
		return GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	});
	// Stage E3: the Quests pages read the contracts, the carried books and the open book from the client.
	PersonalUIQuests::SetClientSource([this]
	{
		return GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	});
	// Stage E4: the Community pages read the allegiance, the fellowship, the friends, the squelches and the options from the client.
	PersonalUICommunity::SetClientSource([this]
	{
		return GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	});
	// Stage E5: the Settings pages read and write the character options and the chat windows through the client.
	PersonalUISettings::SetClientSource([this]
	{
		return GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	});
	// Health bars above monsters: the monsters the player attacked and their health, from the client.
	PersonalCreatureWatch::SetClientSource([this]
	{
		return GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	});
	// Stage G: the windows the server opens (examine, loot) and their shared rules.
	PersonalUIServerWindows::SetClientSource([this]
	{
		return GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	});
	PersonalUIServerWindows::Register();

	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPersonalNewInterfaceSubsystem::Tick));
	if (FSlateApplication::IsInitialized())
	{
		Input = MakeShared<FPersonalNewInterfaceInput>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(Input);
	}
}

void UPersonalNewInterfaceSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	if (Input && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Input);
	}
	Input.Reset();
	SetLayer(false);
	PersonalUIMenu::UnregisterKeys();
	PersonalUIWindows::SetOptionsSource(nullptr);
	PersonalUIBackpack::SetClientSource(nullptr);
	PersonalUITargetBar::SetClientSource(nullptr);
	PersonalUICharacter::SetClientSource(nullptr);
	PersonalUISpells::SetClientSource(nullptr);
	PersonalUIQuests::SetClientSource(nullptr);
	PersonalUICommunity::SetClientSource(nullptr);
	PersonalUISettings::SetClientSource(nullptr);
	PersonalCreatureWatch::SetClientSource(nullptr);
	PersonalUIServerWindows::Unregister();
	PersonalUIServerWindows::SetClientSource(nullptr);
	PersonalHealthBars::Reset();
	PersonalCombatText::Reset();
	PersonalCombatTextView::Reset();
	PersonalSelectionLog::Unbind();
	PersonalUIActionDeckHold::Release();
	PersonalUITargetToolbar::UnregisterReplacedWindows();
	PersonalUIHud::UnregisterReplaced();
	PersonalUIHud::UnregisterTakeovers();
	PersonalUIChat::UnregisterReplaced();
	PersonalUICompass::Unregister();
	PersonalUIChat::Shutdown();
	// Item database: the logged-in character written at once when the client quits.
	PersonalUIItemDb::Shutdown();
	FPersonalNewInterface::SetActive(false);
	Switch.Reset();
	Super::Deinitialize();
}

bool UPersonalNewInterfaceSubsystem::IsWanted()
{
	const int32 Override = PersonalNewInterfaceConsole::CVarNewInterface.GetValueOnGameThread();
	if (Override >= 0)
	{
		return Override > 0;
	}
	// The plugin entry New Interface (2026-11-29): its switch in the Plugin Manager; the old option before it exists (tests).
	bool bEnabled = false;
	if (PersonalNewInterfacePlugin::IsEntryEnabled(bEnabled))
	{
		return bEnabled;
	}
	return PersonalNewInterfacePlugin::SavedOptionOrDefault();
}

AACEPlayerController* UPersonalNewInterfaceSubsystem::PlayerController() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
}

bool UPersonalNewInterfaceSubsystem::Tick(float DeltaTime)
{
	const UACEClientSubsystem* Client = GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
	AACEPlayerController* PC = PlayerController();
	UACEUIGameplayBinder* Binder = PC ? PC->GetActionDeckBinder() : nullptr;
	const bool bInWorld = Client && Client->GetSessionState() == EACESessionState::InWorld && Client->GetUIElementManager()
		&& PC && !PC->IsVRActive() && !PC->IsMobileActive() && Binder;
	// One tick after the binder exists, the retail interface has set its default visibility.
	ReadyTicks = bInWorld ? FMath::Min(ReadyTicks + 1, 2) : 0;
	// The default layout for the screen's size (2026-12-16): chosen once, at the first start, from the client's picture, before the
	// Interface Scale it brings.
	if (PC && PersonalUIDefaultLayout::IsEnabled() && !PersonalUIDefaultLayout::IsChosen())
	{
		UGameViewportClient* Viewport = PC->GetWorld() ? PC->GetWorld()->GetGameViewport() : nullptr;
		FVector2D Size = FVector2D::ZeroVector;
		if (Viewport)
		{
			Viewport->GetViewportSize(Size);
		}
		PersonalUIDefaultLayout::ChooseAtFirstStart(FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)));
	}
	// Interface Scale: the first start needs the monitor's height; a change is logged and applied to the open pieces.
	PersonalUIScale::Update(!PersonalUIScale::HasSavedValue() && PC ? FACEDesktopDisplay::GetMonitorResolution(PC).Y : 0);
	Switch->Update(IsWanted(), ReadyTicks >= 2, bInWorld ? FPersonalNewInterface::BlockingWindow(Binder) : FString());
	if (Layer && !Switch->IsWorldApplied())
	{
		SetLayer(false);
	}
	// Hide UI: the controller whose interface is hidden, and the endings of a change made this frame.
	PersonalUIHide::SetController(PC);
	PersonalUIHide::Tick();
	PersonalUIBackpack::Tick(DeltaTime);
	PersonalUITargetBar::Tick();
	// The Shortcut Bars replace the Action Deck: its Plugin Manager switch is locked while the new interface is on.
	PersonalUIActionDeckHold::Tick();
	// Health bars above monsters: the marks, and the server's subscription while the option is in effect.
	PersonalHealthBars::Tick();
	// Scrolling Combat Text: the session's events read while the option is in effect.
	PersonalCombatText::Tick();
	// The console key of a game mode run (-PersonalConsoleKey, editor builds only).
	PersonalGameRunConsole::Tick();
	// Fixes 2: a log row for every change of the selection (while the new interface is on).
	PersonalSelectionLog::Tick();
	PersonalUICharacter::Tick(DeltaTime);
	PersonalUISpells::Tick(DeltaTime);
	PersonalUIQuests::Tick(DeltaTime);
	PersonalUICommunity::Tick(DeltaTime);
	PersonalUISettings::Tick(DeltaTime);
	// Stage D5 1b: the split window follows the stack, the selection and the window under it.
	PersonalUISplitWindow::Tick();
	// Stage F: the pieces during play (their places per character, the ping while the link status window is open).
	PersonalUIHud::Tick(DeltaTime);
	// The Shortcut Bars: the character's book, the two bars, the macro runner.
	PersonalUIShortcutBars::Tick(DeltaTime);
	// The plugin bar: his plugin state read, the own bar in place of his.
	PersonalUIPluginBar::Tick(DeltaTime);
	// Map build 2: the own destination (the character's saved one, a plugin's taken over) and the atlas's load.
	PersonalUIWorld::Tick(DeltaTime);
	// Map build 3: the Compass shown or hidden by its state.
	PersonalUICompass::Tick();
	// Automation build 4: Find Target's looks (at most twice a second) and its alerts.
	PersonalUIFindTarget::Tick();
	// Item database: the packs and worn items kept in the store, its quiet appraisals and its saves.
	PersonalUIItemDb::Tick();
	// Automation build 4: Remote Arrow shown or hidden by its state.
	PersonalUIRemoteArrow::Tick();
	// The wiki window: the option and the address brought in line with the page (two numbers compared on a frame with no change).
	PersonalUIWiki::Tick();
	// Own chat windows: his chat store's revision compared, the own windows' lines taken on a change.
	PersonalUIChat::Tick(DeltaTime);
	// Stage G: the windows the server opens.
	PersonalUIServerWindows::Tick(DeltaTime);
	const double Now = FPlatformTime::Seconds();
	if (Now >= NextCurrent)
	{
		NextCurrent = Now + 1.0;
		PersonalNewInterfaceConsole::CVarCurrent->Set(*Describe(), ECVF_SetByCode);
	}
	return true;
}

void UPersonalNewInterfaceSubsystem::SetLayer(bool bShown)
{
	if (!bShown)
	{
		// Hide UI is not kept: the interface is shown at every switch of the new interface (and his flag is reset at a logout).
		PersonalUIHide::Show(TEXT("new interface off"));
		PersonalUITest::Close();
		PersonalUIWindows::SetLayer(nullptr);
		PersonalUITargetBar::SetLayer(nullptr);
		PersonalHealthBars::SetLayer(nullptr);
		PersonalCombatTextView::SetLayer(nullptr);
		PersonalUISplitWindow::SetLayer(nullptr);
		PersonalUIAmountWindow::SetLayer(nullptr);
		PersonalUIHud::SetLayer(nullptr, nullptr);
		PersonalUIShortcutBars::SetLayer(nullptr);
		PersonalUILayerOrder::SetWindowLayer(nullptr);
		for (TSharedPtr<SWidget>* Each : {&Layer, &ModalLayer})
		{
			if (*Each && LayerViewport.IsValid())
			{
				LayerViewport->RemoveViewportWidgetContent(Each->ToSharedRef());
			}
			Each->Reset();
		}
		LayerViewport.Reset();
		return;
	}
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (Layer || !Viewport)
	{
		return;
	}
	// Hide UI is not kept: shown after a login and when the new interface is turned on.
	PersonalUIHide::SetController(PlayerController());
	PersonalUIHide::Show(TEXT("new interface on"));
	// Empty, a canvas takes no clicks: SelfHitTestInvisible lets them through to the retail interface and the world. 2026-11-30: shown
	// only while the session is in the world, read at every paint (PersonalUIWorldGate.h): a logout, a quit or a lost connection hides
	// every piece in the frame that leaves the world, before the layers are removed at the next tick.
	auto MakeLayer = [this](const TCHAR* Tag)
	{
		const TWeakObjectPtr<UPersonalNewInterfaceSubsystem> Weak(this);
		return PersonalUIWorldGate::MakeLayer(Tag,
			[Weak]
			{
				const UGameInstance* GI = Weak.IsValid() ? Weak->GetGameInstance() : nullptr;
				const UACEClientSubsystem* Client = GI ? GI->GetSubsystem<UACEClientSubsystem>() : nullptr;
				return Client ? Client->GetSessionState() : EACESessionState::Disconnected;
			},
			[Weak]
			{
				const AACEPlayerController* PC = Weak.IsValid() ? Weak->PlayerController() : nullptr;
				return !PC || PC->IsDesktopInterfaceHidden();
			});
	};
	const TSharedRef<SConstraintCanvas> Windows = MakeLayer(TEXT("PersonalNewInterfaceLayer"));
	Layer = Windows;
	const TSharedRef<SConstraintCanvas> Modal = MakeLayer(TEXT("PersonalNewInterfaceModalLayer"));
	ModalLayer = Modal;
	// Stage D3: the dragged item and the progress tooltip at the pointer, over every window (they take no press).
	Modal->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(2000)[PersonalUIBackpack::MakeCursorFloat()];
	// Stage E2: the dragged spell at the pointer.
	Modal->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(2001)[PersonalUISpells::MakeDragFloat()];
	// The windows start behind the plugin windows; a press on one brings them in front (PersonalUILayerOrder).
	Viewport->AddViewportWidgetContent(Layer.ToSharedRef(), PersonalUILayerOrder::BackZOrder);
	Viewport->AddViewportWidgetContent(ModalLayer.ToSharedRef(), PersonalUILayerOrder::ModalZOrder);
	LayerViewport = Viewport;
	PersonalUILayerOrder::SetWindowLayer(Layer);
	PersonalUIWindows::SetLayer(Windows);
	// Stage D5: the target bar, under the windows.
	PersonalUITargetBar::SetLayer(Windows);
	// Health bars above monsters: under the target bar and the windows.
	PersonalHealthBars::SetLayer(Windows);
	// Scrolling Combat Text: beside the health bars.
	PersonalCombatTextView::SetLayer(Windows);
	// Stage D5 1b: the split window, over every window.
	PersonalUISplitWindow::SetLayer(Modal);
	// Fixes before the merge: the vendor's amount box, over every window as the split window.
	PersonalUIAmountWindow::SetLayer(Modal);
	// Stage F: the vitals bars and the status bar on the desk, the notices under the windows, the hover name over them.
	PersonalUIHud::SetLayer(Windows, Modal);
	// The Shortcut Bars: the dragged slot and the macro window on the modal layer.
	PersonalUIShortcutBars::SetLayer(Modal);
}

bool UPersonalNewInterfaceSubsystem::HandleEscapeKey(const FKeyEvent& Event)
{
	if (!FPersonalNewInterface::IsActive() || Event.IsRepeat())
	{
		return false;
	}
	AACEPlayerController* PC = PlayerController();
	// Run 2: the Keybinds page's lock keeps ACEInputBindings editing (game keys off); the window's own Escape still works then, as
	// Escape itself (the Keybinds page binds no key while it is shown). A wait for a key takes Escape before this.
	const bool bKeybindsLock = PersonalUIKeybinds::IsLocked() && !PersonalUIKeybinds::IsCapturing();
	if (!PC || PC->IsDesktopInterfaceHidden() || (ACEInputBindings::IsEditing() && !bKeybindsLock) || ACEInputBindings::IsTextEntryFocused())
	{
		return false;
	}
	const FInputChord Chord(Event.GetKey(), Event.IsShiftDown(), Event.IsControlDown(), Event.IsAltDown(), Event.IsCommandDown());
	const bool bEscape = bKeybindsLock && ACEInputBindings::IsEditing() ? Chord == FInputChord(EKeys::Escape) : ACEInputBindings::Matches(EKeys::Escape, Chord, PC);
	if (!bEscape)
	{
		return false;
	}
	return FPersonalNewInterface::HandleEscapeFor(PC, FPersonalNewInterface::IsUseWithActive(PC->GetActionDeckBinder(), PC));
}

FString UPersonalNewInterfaceSubsystem::Describe() const
{
	const UACEPluginSubsystem* Plugins = GetGameInstance() ? GetGameInstance()->GetSubsystem<UACEPluginSubsystem>() : nullptr;
	const TOptional<bool> Before = Switch ? Switch->GetWaypointBefore() : TOptional<bool>();
	const bool bApplied = Switch && Switch->IsApplied();
	const FString Waiting = Switch && !Switch->GetWaitingFor().IsEmpty() ? FString::Printf(TEXT("waiting for the %s"), *Switch->GetWaitingFor()) : TEXT("not waiting");
	const int32 Override = PersonalNewInterfaceConsole::CVarNewInterface.GetValueOnGameThread();
	return FString::Printf(TEXT("wanted %s (%s), applied %s%s, %s; keys %s; Waypoint %s (before %s); takeovers %d"),
		IsWanted() ? TEXT("on") : TEXT("off"), Override >= 0 ? TEXT("console") : TEXT("option"),
		bApplied ? TEXT("on") : TEXT("off"), Switch && Switch->IsWorldApplied() ? TEXT(" in the world") : TEXT(""), *Waiting,
		PersonalNewInterfaceKeys::SetName(PersonalNewInterfaceKeys::ActiveSet()),
		Plugins && Plugins->IsWaypointEnabled() ? TEXT("on") : TEXT("off"),
		Before.IsSet() ? (*Before ? TEXT("on") : TEXT("off")) : TEXT("not stored"),
		FPersonalNewInterface::NumTakeovers());
}
