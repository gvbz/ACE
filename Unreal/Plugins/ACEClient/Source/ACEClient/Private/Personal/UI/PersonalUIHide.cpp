// New interface, Hide UI (PersonalUIHide.h).
#include "Personal/UI/PersonalUIHide.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIAutopackWindow.h"
#include "Personal/UI/PersonalUIGlobalInventoryWindow.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIPressMove.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "ACEInputBindings.h"
#include "ACEPlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/SWidget.h"

namespace PersonalUIHide
{
namespace
{
	struct FHidden
	{
		TWeakObjectPtr<AACEPlayerController> Controller;
		/** The state at the last look (Tick), so a change made anywhere gets its endings once. */
		bool bLast = false;
		TFunction<bool()> TestGet;
		TFunction<void(bool)> TestSet;
		TArray<FString> Ended;
		/** His Plugin Manager panel, hidden here with the value it had. */
		TArray<TPair<TWeakPtr<SWidget>, EVisibility>> Panels;
	};
	FHidden& State()
	{
		static FHidden S;
		return S;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("NewInterface: Hide UI: %s"), *Text);
	}

	bool IsHiddenRaw()
	{
		const FHidden& S = State();
		if (S.TestGet)
		{
			return S.TestGet();
		}
		const AACEPlayerController* PC = S.Controller.Get();
		return PC && PC->IsDesktopInterfaceHidden();
	}

	void SetHiddenRaw(bool bHidden)
	{
		FHidden& S = State();
		if (S.TestSet)
		{
			S.TestSet(bHidden);
		}
		else if (AACEPlayerController* PC = S.Controller.Get())
		{
			// His public call: the retail canvas, his plugin windows and world plates, his hover tooltip; the own layers follow it.
			PC->SetDesktopInterfaceHidden(bHidden);
		}
	}

	/** A widget under one of the new interface's two layers. */
	bool IsOnLayers(TSharedPtr<SWidget> Widget)
	{
		static const FName Windows(TEXT("PersonalNewInterfaceLayer"));
		static const FName Modal(TEXT("PersonalNewInterfaceModalLayer"));
		for (int32 Depth = 0; Widget && Depth < 256; ++Depth)
		{
			if (Widget->GetTag() == Windows || Widget->GetTag() == Modal)
			{
				return true;
			}
			Widget = Widget->GetParentWidget();
		}
		return false;
	}

	/** His Plugin Manager panel's viewport order (ACEPluginPanel.cpp, AddViewportWidgetContent(DesktopPanel, 1600)). */
	constexpr int32 PluginManagerZOrder = 1600;

	/** The viewport's overlay that holds the layers and his windows (the parent of the new interface's layer). */
	TSharedPtr<SWidget> ViewportOverlay()
	{
		const TSharedPtr<SWidget> Layer = PersonalUIWindows::DeskWidget()->GetParentWidget();
		TSharedPtr<SWidget> W = Layer;
		static const FName Windows(TEXT("PersonalNewInterfaceLayer"));
		for (int32 Depth = 0; W && Depth < 64; ++Depth)
		{
			if (W->GetTag() == Windows)
			{
				return W->GetParentWidget();
			}
			W = W->GetParentWidget();
		}
		return nullptr;
	}

	/** Ended as by Escape when the interface is hidden: drags, a pending use, menus and list boxes, an own input's keyboard. */
	void OnHidden()
	{
		FHidden& S = State();
		S.Ended.Reset();
		AACEPlayerController* PC = S.Controller.Get();
		UACEUIGameplayBinder* Binder = PC ? PC->GetActionDeckBinder() : nullptr;
		// Drags: an item, a spell, a piece being moved; and every own mouse capture (a slot's drag, a window's move or size, a held press).
		bool bDrag = false;
		if (PersonalUIBackpack::IsDragging())
		{
			PersonalUIBackpack::CancelDrag();
			bDrag = true;
		}
		if (PersonalUISpells::IsDragging())
		{
			PersonalUISpells::CancelDrag();
			bDrag = true;
		}
		if (PersonalUIPressMove::IsArmed())
		{
			PersonalUIPressMove::Cancel();
			bDrag = true;
		}
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication& App = FSlateApplication::Get();
			const TSharedPtr<FSlateUser> User = App.GetCursorUser();
			if (App.HasAnyMouseCaptor() && User && IsOnLayers(User->GetCursorCaptor()))
			{
				App.ReleaseAllPointerCapture();
				bDrag = true;
			}
		}
		if (bDrag)
		{
			S.Ended.Add(TEXT("drags"));
		}
		// A pending use (standards 4.9): cancelled as Escape cancels it.
		if (Binder && FPersonalNewInterface::IsUseWithActive(Binder, PC))
		{
			FPersonalNewInterface::TakeUseTarget(Binder, PC, 0, FPersonalNewInterface::EUseTargetAsk::Cancel);
			S.Ended.Add(TEXT("use"));
		}
		// The open menus and list boxes close as Escape closes them (their Escape order, 2000). The split and amount boxes, a pack's
		// rename and the inscription stay: they are kept and shown again; only the keyboard leaves them (below).
		if (FPersonalNewInterface::ClosePopupsOfOrder(2000) > 0)
		{
			S.Ended.Add(TEXT("popups"));
		}
		// The keyboard goes back to the game's viewport when an own widget has it.
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication& App = FSlateApplication::Get();
			if (IsOnLayers(App.GetKeyboardFocusedWidget()))
			{
				App.ClearKeyboardFocus(EFocusCause::Cleared);
				App.SetAllUserFocusToGameViewport();
				S.Ended.Add(TEXT("focus"));
			}
		}
		// His Plugin Manager panel is not hidden by his flag: hidden here, shown again with the value it had. It is his desktop widget at
		// the viewport order 1600 (UACEPluginSubsystem::TogglePanel); his plugin dock (1500) reads the flag itself and is never touched
		// (its visibility is still the cached one in this frame, so the order tells them apart, not the visibility).
		S.Panels.Reset();
		if (const TSharedPtr<SWidget> Overlay = ViewportOverlay())
		{
			static const FName PanelType(TEXT("SACEPluginDesktop"));
			FChildren* Children = Overlay->GetChildren();
			for (int32 I = 0; Children && I < Children->Num(); ++I)
			{
				const TSharedRef<SWidget> Child = Children->GetChildAt(I);
				const EVisibility Was = Child->GetVisibility();
				if (Child->GetType() == PanelType && PersonalUILayerOrder::GetZOrder(Child) == PluginManagerZOrder && Was.IsVisible())
				{
					S.Panels.Emplace(Child, Was);
					Child->SetVisibility(EVisibility::Collapsed);
				}
			}
		}
		if (S.Panels.Num())
		{
			S.Ended.Add(TEXT("plugin manager"));
		}
		Log(FString::Printf(TEXT("hidden (ended: %s)"), *FString::Join(S.Ended, TEXT(", "))));
	}

	void OnShown()
	{
		FHidden& S = State();
		for (const TPair<TWeakPtr<SWidget>, EVisibility>& P : S.Panels)
		{
			if (const TSharedPtr<SWidget> W = P.Key.Pin())
			{
				W->SetVisibility(P.Value);
			}
		}
		S.Panels.Reset();
		Log(TEXT("shown"));
	}

	TArray<FKey> AllowedCommands()
	{
		TArray<FKey> Out = {ACEInputBindings::Action(KeyCommand), PersonalUIShortcutBars::PageCommand(true), PersonalUIShortcutBars::PageCommand(false)};
		for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
		{
			Out.Add(PersonalUIShortcutBars::SlotCommand(P));
		}
		for (int32 I = 0; I < PersonalUIShortcuts::RetailShortcuts; ++I)
		{
			Out.Add(ACEInputBindings::Shortcut(I));
		}
		return Out;
	}

	bool EatsChord(const FInputChord& Chord, const APlayerController* PC)
	{
		if (!Chord.Key.IsValid())
		{
			return false;
		}
		for (const FKey& Command : AllowedCommands())
		{
			if (ACEInputBindings::Matches(Command, Chord, PC))
			{
				return false;
			}
		}
		for (const FKey& Command : BlockedCommands())
		{
			if (ACEInputBindings::Matches(Command, Chord, PC))
			{
				return true;
			}
		}
		return false;
	}
}

void SetController(AACEPlayerController* PC)
{
	State().Controller = PC;
}

bool IsHidden()
{
	return FPersonalNewInterface::IsActive() && IsHiddenRaw();
}

void Tick()
{
	FHidden& S = State();
	const bool bHidden = IsHidden();
	if (bHidden == S.bLast)
	{
		return;
	}
	S.bLast = bHidden;
	if (bHidden)
	{
		OnHidden();
	}
	else
	{
		OnShown();
	}
}

void Toggle(const TCHAR* Source)
{
	if (!FPersonalNewInterface::IsActive())
	{
		Log(FString::Printf(TEXT("pressed (%s): the new interface is off, nothing"), Source));
		return;
	}
	const bool bHide = !IsHiddenRaw();
	SetHiddenRaw(bHide);
	Log(FString::Printf(TEXT("%s (%s)"), bHide ? TEXT("hide") : TEXT("show"), Source));
	// The endings in the same frame as the press (Tick finds no change after).
	Tick();
}

void Show(const TCHAR* Source)
{
	if (!IsHiddenRaw())
	{
		return;
	}
	SetHiddenRaw(false);
	Log(FString::Printf(TEXT("show (%s)"), Source));
	Tick();
	if (!IsHiddenRaw() && State().bLast)
	{
		// The new interface is off here: Tick does not see the change.
		State().bLast = false;
		OnShown();
	}
}

bool PollKey(APlayerController* PC)
{
	if (PC && ACEInputBindings::Pressed(PC, ACEInputBindings::Action(KeyCommand)))
	{
		Toggle(TEXT("key"));
		return true;
	}
	return false;
}

TArray<FKey> BlockedCommands()
{
	using ACEInputBindings::Action;
	TArray<FKey> Out = {EKeys::Escape, Action(TEXT("Examine")), Action(TEXT("Chat")), Action(TEXT("ToggleChat")), Action(TEXT("ToggleKeyboardPanel"))};
	// His panel keys (PollInterfaceKeyboardActions): retail's sections, which open own sections while the new interface is on.
	for (const FKey K : {EKeys::I, EKeys::P, EKeys::M, EKeys::U, EKeys::O})
	{
		Out.Add(K);
	}
	for (const TCHAR* Name : {TEXT("Skills"), TEXT("Components"), TEXT("World"), TEXT("Allegiance"), TEXT("Fellowship"), TEXT("TogglePositiveEffectsPanel"),
		TEXT("ToggleNegativeEffectsPanel"), TEXT("ToggleVitaePanel"), TEXT("ToggleLinkStatusPanel"), TEXT("ToggleConfigOptionsPanel"), TEXT("ToggleFriendsPanel"),
		TEXT("ToggleHousePanel"), TEXT("ToggleJournalPanel"), TEXT("TogglePageListPanel"), TEXT("ToggleQuestManagementPanel"), TEXT("ToggleFloatingChatWindow1"),
		TEXT("ToggleFloatingChatWindow2"), TEXT("ToggleFloatingChatWindow3"), TEXT("ToggleFloatingChatWindow4")})
	{
		Out.Add(Action(Name));
	}
	// The own window keys: Backpack and Compass, Wiki Window, Find Target, the page tabs, Toggle Shortcut Menu.
	for (const TCHAR* Label : PersonalNewInterfaceKeys::Labels)
	{
		Out.Add(PersonalNewInterfaceKeys::ActionKey(Label));
	}
	Out.Add(Action(PersonalUIWiki::KeyCommand));
	Out.Add(Action(PersonalUIFindTarget::KeyCommand));
	// Autopack (plan 41): its window's key.
	Out.Add(Action(PersonalUIAutopackWindow::KeyCommand));
	// Global Inventory (plan 43): its window's key.
	Out.Add(Action(PersonalUIGlobalInventoryWindow::KeyCommand));
	for (const PersonalUIKeybinds::FTabCommand& T : PersonalUIKeybinds::TabCommands())
	{
		Out.AddUnique(T.Key);
	}
	Out.Add(PersonalUIShortcutBars::ToggleCommand());
	return Out;
}

bool EatsKey(const FKeyEvent& Event)
{
	if (!IsHidden())
	{
		return false;
	}
	const FInputChord Chord(Event.GetKey(), Event.IsShiftDown(), Event.IsControlDown(), Event.IsAltDown(), Event.IsCommandDown());
	const bool bEat = EatsChord(Chord, State().Controller.Get());
	if (bEat && !Event.IsRepeat())
	{
		Log(FString::Printf(TEXT("key %s does nothing while hidden"), *Chord.GetInputText().ToString()));
	}
	return bEat;
}

int32 CountModals(int32 Open)
{
	return IsHidden() ? 0 : Open;
}

void SetStateForTests(TFunction<bool()> Get, TFunction<void(bool)> Set)
{
	FHidden& S = State();
	S.TestGet = MoveTemp(Get);
	S.TestSet = MoveTemp(Set);
	S.bLast = IsHidden();
}

TArray<FString> EndedForTests()
{
	return State().Ended;
}

bool EatsChordForTests(const FInputChord& Chord)
{
	return IsHidden() && EatsChord(Chord, nullptr);
}

FString Describe()
{
	const FKey Command = ACEInputBindings::Action(KeyCommand);
	const FInputChord K1 = ACEInputBindings::Get(Command, 0);
	const FInputChord K2 = ACEInputBindings::Get(Command, 1);
	// The windows open on the desk, back to front (a run compares them before and after a key while hidden).
	TArray<FString> Open;
	for (const FString& Id : PersonalUIWindows::Desk().Order())
	{
		if (PersonalUIWindows::IsOpen(Id))
		{
			Open.Add(Id);
		}
	}
	return FString::Printf(TEXT("%s, new interface %s, Key 1 %s, Key 2 %s; open windows: %s"), IsHiddenRaw() ? TEXT("hidden") : TEXT("shown"),
		FPersonalNewInterface::IsActive() ? TEXT("on") : TEXT("off"), K1.Key.IsValid() ? *K1.GetInputText().ToString() : TEXT("none"),
		K2.Key.IsValid() ? *K2.GetInputText().ToString() : TEXT("none"), *FString::Join(Open, TEXT(", ")));
}

namespace
{
	// Runs: the state in the log; toggle (as a press); bind <key> (Key 1 of Hide UI in the keys in use, for a run's own settings).
	FAutoConsoleCommand HideCommand(TEXT("personal.UI.Hide"),
		TEXT("New interface, Hide UI. No argument: the state in the log. toggle: as a press of Hide UI. bind <key>: Key 1 of Hide UI in the keys in use (a run's own settings)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Cmd = Args.Num() ? Args[0].ToLower() : FString();
			if (Cmd == TEXT("toggle"))
			{
				Toggle(TEXT("console"));
			}
			else if (Cmd == TEXT("bind") && Args.Num() > 1)
			{
				// <key>, or Ctrl+, Shift+ or Alt+ before it (ctrl+h).
				FString Name = Args[1];
				FInputChord Chord;
				for (bool bMore = true; bMore;)
				{
					bMore = false;
					for (const TCHAR* Prefix : {TEXT("ctrl+"), TEXT("shift+"), TEXT("alt+")})
					{
						if (Name.StartsWith(Prefix, ESearchCase::IgnoreCase))
						{
							Chord.bCtrl |= FCString::Stricmp(Prefix, TEXT("ctrl+")) == 0;
							Chord.bShift |= FCString::Stricmp(Prefix, TEXT("shift+")) == 0;
							Chord.bAlt |= FCString::Stricmp(Prefix, TEXT("alt+")) == 0;
							Name.RightChopInline(FCString::Strlen(Prefix));
							bMore = true;
						}
					}
				}
				const FKey Key(*Name.ToUpper());
				if (!Key.IsValid())
				{
					Log(FString::Printf(TEXT("bind: no key '%s'"), *Args[1]));
					return;
				}
				Chord.Key = Key;
				ACEInputBindings::BeginEdit();
				ACEInputBindings::Set(ACEInputBindings::Action(KeyCommand), 0, Chord);
				ACEInputBindings::Commit();
				Log(FString::Printf(TEXT("bound %s (console)"), *Chord.GetInputText().ToString()));
			}
			Log(Describe());
		}));
}
}
