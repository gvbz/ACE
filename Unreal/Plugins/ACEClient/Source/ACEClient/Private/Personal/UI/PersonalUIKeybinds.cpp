#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISettingsSave.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIHide.h"
#include "Misc/Paths.h"

namespace PersonalUIKeybinds
{
namespace
{
	using FSlot = PersonalNewInterfaceKeys::FKeySet::FSlot;
	constexpr const TCHAR* StateSection = TEXT("Personal.NewInterface");

	struct FState
	{
		bool bDraft = false;
		FKeySet Draft;
		FKeySet Base;
		int32 Revision = 0;
		int32 Locks = 0;
		bool bOwnEdit = false;
		FKey CaptureCommand;
		int32 CaptureSlot = INDEX_NONE;
		TSharedPtr<class FKbCapture> Capture;
		/** The capture that ended, kept until the next one: it may end from inside its own handler. */
		TSharedPtr<class FKbCapture> Retired;
		TOptional<FString> TestName;
		const FEnv* Env = nullptr;
		/** Stage F side item 4: the selected row's command. */
		FKey Selected;
		/** Set Key...: the command the page focuses when it builds next. */
		FKey Focus;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds %s"), *Text);
	}

	void Changed()
	{
		++State().Revision;
	}

	int32 ContextOf(FKey Key)
	{
		for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
		{
			if (A.Key == Key)
			{
				return A.Context;
			}
		}
		return 0;
	}

	TArray<FSlot>& SlotsOf(FKeySet& Set, FKey Command)
	{
		TArray<FSlot>& Slots = Set.Bindings.FindOrAdd(Command);
		if (Slots.Num() < ACEInputBindings::BindingSlots)
		{
			Slots.SetNum(ACEInputBindings::BindingSlots);
		}
		return Slots;
	}

	bool SameSlot(const FSlot& Slot, const FInputChord& Chord, const TArray<FKey>& Mods)
	{
		TArray<FKey> A = Slot.ControllerModifiers, B = Mods;
		A.Sort([](FKey X, FKey Y) { return X.GetFName().LexicalLess(Y.GetFName()); });
		B.Sort([](FKey X, FKey Y) { return X.GetFName().LexicalLess(Y.GetFName()); });
		return Slot.Chord.Key.IsValid() && Slot.Chord == Chord && A == B;
	}

	/** As ACEInputBindings::Set: the chord leaves every other command of the context and the blocked list, then goes in the slot. */
	void PutChord(FKeySet& Set, FKey Command, int32 Slot, const FInputChord& Chord, const TArray<FKey>& Mods)
	{
		const int32 Context = ContextOf(Command);
		if (Chord.Key.IsValid())
		{
			if (Mods.IsEmpty())
			{
				Set.Blocked.RemoveAll([&](const ACEInputBindings::FBlockedBinding& B) { return B.Context == Context && B.Chord == Chord; });
			}
			for (TPair<FKey, TArray<FSlot>>& Pair : Set.Bindings)
			{
				if (ContextOf(Pair.Key) != Context)
				{
					continue;
				}
				for (FSlot& S : Pair.Value)
				{
					if (SameSlot(S, Chord, Mods))
					{
						S = FSlot();
					}
				}
			}
		}
		TArray<FSlot>& Slots = SlotsOf(Set, Command);
		Slots[Slot].Chord = Chord;
		Slots[Slot].ControllerModifiers = Chord.Key.IsValid() ? Mods : TArray<FKey>();
	}

	bool IsChordFree(const FKeySet& Set, const FInputChord& Chord, int32 Context)
	{
		for (const TPair<FKey, TArray<FSlot>>& Pair : Set.Bindings)
		{
			if (ContextOf(Pair.Key) != Context)
			{
				continue;
			}
			for (const FSlot& S : Pair.Value)
			{
				if (S.ControllerModifiers.IsEmpty() && S.Chord.Key.IsValid() && S.Chord == Chord)
				{
					return false;
				}
			}
		}
		return true;
	}

	FString SlotText(const FSlot& Slot)
	{
		const FInputChord& C = Slot.Chord;
		FString Text = FString::Printf(TEXT("%s|%d|%d|%d|%d"), *C.Key.ToString(), C.bShift, C.bCtrl, C.bAlt, C.bCmd);
		if (!Slot.ControllerModifiers.IsEmpty())
		{
			TArray<FString> Names;
			for (const FKey M : Slot.ControllerModifiers)
			{
				Names.Add(M.ToString());
			}
			Text += TEXT("|") + FString::Join(Names, TEXT(","));
		}
		return Text;
	}

	bool ParseSlotText(const FString& Text, FSlot& Slot)
	{
		TArray<FString> F;
		Text.ParseIntoArray(F, TEXT("|"), false);
		if (F.Num() != 5 && F.Num() != 6)
		{
			return false;
		}
		const FKey Key(*F[0]);
		Slot.Chord = Key.IsValid() ? FInputChord(Key, F[1] == TEXT("1"), F[2] == TEXT("1"), F[3] == TEXT("1"), F[4] == TEXT("1")) : FInputChord();
		Slot.ControllerModifiers.Reset();
		if (F.Num() == 6)
		{
			TArray<FString> Names;
			F[5].ParseIntoArray(Names, TEXT(","), true);
			for (const FString& N : Names)
			{
				const FKey M(*N);
				if (M.IsValid())
				{
					Slot.ControllerModifiers.Add(M);
				}
			}
		}
		return true;
	}

	/** UI fixes (2026-12-08): makes the page's set the new set at once (a key set, a file loaded, Defaults). */
	void Commit(const TCHAR* Source);

	void EnsureDraft()
	{
		FState& S = State();
		if (!S.bDraft)
		{
			S.Base = InEffect();
			S.Draft = S.Base;
			S.bDraft = true;
		}
	}

	void Ask(const FString& Name, const FString& Text, const TArray<FString>& Buttons, const FString& Cancel, TFunction<void(const FString&)> Answer,
		TFunction<void(FPersonalUIConfirmForm&)> Extra = nullptr)
	{
		if (State().Env && State().Env->Ask)
		{
			State().Env->Ask(Text, Buttons, Answer);
			return;
		}
		FPersonalUIConfirmForm Form;
		Form.Name = Name;
		Form.Text = Text;
		Form.Buttons = Buttons;
		Form.Cancel = Cancel;
		if (Extra)
		{
			Extra(Form);
		}
		APlayerController* PC = PersonalUISettings::PlayerController();
		if (!PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, Answer))
		{
			Log(FString::Printf(TEXT("question '%s' not shown (no new interface layer)"), *Name));
		}
	}

	/** Retail's capture (UACERetailKeySelector's filter): the chord is the last non-modifier pressed, with the modifiers held; a
	 *  release of that key ends it. Held gamepad buttons become modifiers. The wheel and a stick end it at once. */
	class FKbCapture : public IInputProcessor
	{
	public:
		TSet<FKey> Pressed;
		TOptional<FKeyEvent> Chord;
		TArray<FKey> PadModifiers;
		bool bGamepad = false;

		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}

		bool Accepts(FKey Key) const
		{
			// Escape and Backspace always (cancel, clear); otherwise the gamepad column takes gamepad buttons, the key columns the rest.
			return Key == EKeys::Escape || Key == EKeys::BackSpace || Key.IsGamepadKey() == bGamepad;
		}

		void Finish(const FKeyEvent& Event)
		{
			const FKey Pressed1 = Event.GetKey();
			const FInputChord Result = Pressed1.IsModifierKey() ? FInputChord(Pressed1)
				: FInputChord(Pressed1, Event.IsShiftDown(), Event.IsControlDown(), Event.IsAltDown(), Event.IsCommandDown());
			const TArray<FKey> Mods = PadModifiers;
			Pressed.Reset();
			Chord.Reset();
			PadModifiers.Reset();
			FinishCapture(Result, Mods, TEXT("key"));
		}

		bool OnInput(const FKeyEvent& Event, bool bDown)
		{
			if (!IsCapturing())
			{
				return false;
			}
			const FKey K = Event.GetKey();
			if (bDown)
			{
				if (!Event.IsRepeat() && !Pressed.Contains(K))
				{
					Pressed.Add(K);
					if (K == EKeys::Escape)
					{
						Chord = Event;
						PadModifiers.Reset();
					}
					else if (Accepts(K) && !K.IsModifierKey() && (!Chord.IsSet() || Chord->GetKey().IsGamepadKey()))
					{
						Chord = Event;
						PadModifiers.Reset();
						for (const FKey Held : Pressed)
						{
							if (Held.IsGamepadKey() && Held != K)
							{
								PadModifiers.Add(Held);
							}
						}
					}
					else if (!bGamepad && Accepts(K) && !K.IsModifierKey() && !K.IsMouseButton() && Chord.IsSet() && !Chord->GetKey().IsGamepadKey()
						&& !Chord->GetKey().IsMouseButton() && Chord->GetKey() != EKeys::Escape && Pressed.Contains(Chord->GetKey()))
					{
						// The Shortcut Bars (2026-11-29): a keyboard key still held when another is pressed is a held key (V+1); three keys at most,
						// the modifiers counted. A key that would make a fourth is not taken.
						TArray<FKey> Held = PadModifiers;
						Held.AddUnique(Chord->GetKey());
						if (ComboKeys(FInputChord(K, Event.IsShiftDown(), Event.IsControlDown(), Event.IsAltDown(), Event.IsCommandDown()), Held) <= MaxComboKeys)
						{
							PadModifiers = Held;
							Chord = Event;
						}
					}
				}
				return true;
			}
			if (Pressed.Remove(K) != 0)
			{
				if (Chord.IsSet() && Chord->GetKey() != K)
				{
					// A held key let go before the last key: it is no longer held.
					if (!bGamepad && !K.IsGamepadKey())
					{
						PadModifiers.Remove(K);
					}
					return true;
				}
				const FKeyEvent Use = Chord.IsSet() ? Chord.GetValue() : Event;
				if (Accepts(Use.GetKey()))
				{
					Finish(Use);
				}
				else
				{
					Chord.Reset();
				}
			}
			return true;
		}

		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override { return OnInput(Event, true); }
		virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& Event) override { return OnInput(Event, false); }
		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			return OnInput(FKeyEvent(Event.GetEffectingButton(), Event.GetModifierKeys(), Event.GetUserIndex(), false, 0, 0), true);
		}
		virtual bool HandleMouseButtonUpEvent(FSlateApplication&, const FPointerEvent& Event) override
		{
			return OnInput(FKeyEvent(Event.GetEffectingButton(), Event.GetModifierKeys(), Event.GetUserIndex(), false, 0, 0), false);
		}
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent& Event) override
		{
			return HandleMouseButtonDownEvent(App, Event);
		}
		virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent& Event, const FPointerEvent*) override
		{
			if (!IsCapturing() || FMath::IsNearlyZero(Event.GetWheelDelta()))
			{
				return IsCapturing();
			}
			if (!bGamepad)
			{
				Finish(FKeyEvent(Event.GetWheelDelta() > 0 ? EKeys::MouseScrollUp : EKeys::MouseScrollDown, Event.GetModifierKeys(), Event.GetUserIndex(), false, 0, 0));
			}
			return true;
		}
		virtual bool HandleAnalogInputEvent(FSlateApplication&, const FAnalogInputEvent& Event) override
		{
			if (!IsCapturing() || !bGamepad || FMath::Abs(Event.GetAnalogValue()) < .6f)
			{
				return false;
			}
			const FKey K = ACEInputBindings::StickDirectionKey(Event.GetKey(), Event.GetAnalogValue());
			if (!K.IsValid())
			{
				return false;
			}
			PadModifiers.Reset();
			for (const FKey Held : Pressed)
			{
				if (Held.IsGamepadKey())
				{
					PadModifiers.Add(Held);
				}
			}
			Finish(FKeyEvent(K, Event.GetModifierKeys(), Event.GetUserIndex(), false, 0, 0));
			return true;
		}
		virtual const TCHAR* GetDebugName() const override { return TEXT("PersonalUIKeyCapture"); }
	};

	void StopCaptureProcessor()
	{
		FState& S = State();
		if (S.Capture && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(S.Capture);
		}
		S.Retired = S.Capture;
		S.Capture.Reset();
	}

	FString CommandLabel(FKey Key)
	{
		const FCommand* C = FindCommand(Key);
		return C ? C->Label : Key.ToString();
	}
}

// --- Commands ------------------------------------------------------------------------------------------------------------------

TConstArrayView<const TCHAR*> Groups()
{
	static const TCHAR* List[] = {TEXT("Main Menu"), TEXT("Movement"), TEXT("Camera"), TEXT("Combat"), TEXT("UI"), TEXT("Emotes"), TEXT("Shortcut Menu")};
	return List;
}

FString Title(const FString& Label)
{
	FString Out = PersonalUISettings::TitleCase(Label);
	for (int32 I = 0; I + 1 < Out.Len(); ++I)
	{
		if (Out[I] == TEXT('('))
		{
			Out[I + 1] = FChar::ToUpper(Out[I + 1]);
		}
	}
	return Out;
}

FKey PageActionKey(const FString& Section, const FString& Page)
{
	return ACEInputBindings::Action(*FString::Printf(TEXT("personal.%s.%s"), *Section, *Page.Replace(TEXT(" "), TEXT(""))));
}

const TArray<FTabCommand>& TabCommands()
{
	static const TArray<FTabCommand> List = []
	{
		TArray<FTabCommand> Out;
		const TConstArrayView<PersonalUIMenu::FSection> Sections = PersonalUIMenu::Sections();
		for (int32 S = 0; S < Sections.Num(); ++S)
		{
			const FString Section = Sections[S].Name;
			// 2026-11-30 (gvbz, audit): a section has a command only when it has no pages (Backpack); the others have one per page tab.
			if (Sections[S].Pages.Num() == 0)
			{
				Out.Add({S, INDEX_NONE, PersonalNewInterfaceKeys::ActionKey(*Section), Section});
			}
			for (int32 P = 0; P < Sections[S].Pages.Num(); ++P)
			{
				const FString Page = Sections[S].Pages[P];
				// The Keybinds page has no command: it is where the commands are set.
				if (Section == TEXT("Settings") && Page == TEXT("Keybinds"))
				{
					continue;
				}
				Out.Add({S, P, PageActionKey(Section, Page), Section + TEXT(": ") + Page});
			}
		}
		return Out;
	}();
	return List;
}

TArray<ACEInputBindings::FAction> PageActions()
{
	// FAction keeps its label and page as pointers: the strings live as long as the program.
	static TArray<FString> Labels;
	static TArray<ACEInputBindings::FAction> Actions = []
	{
		TArray<ACEInputBindings::FAction> Out;
		const TArray<FTabCommand>& Tabs = TabCommands();
		Labels.Reserve(Tabs.Num());
		for (const FTabCommand& T : Tabs)
		{
			if (T.Page == INDEX_NONE)
			{
				continue;
			}
			Labels.Add(T.Label);
			// Page "Main Menu": retail's keyboard window shows only its six pages, so these stay out of it. No default keys.
			Out.Emplace(T.Key, *Labels.Last(), TEXT("Main Menu"), TArray<FInputChord>());
		}
		return Out;
	}();
	return Actions;
}

void RunTabCommand(const FTabCommand& Command, const TCHAR* Source)
{
	PersonalUIMenu::SectionKey(Command.Section, Command.Page, Source);
}

const TSet<FKey>& RemovedKeys()
{
	static const TSet<FKey> Keys = []
	{
		using ACEInputBindings::Action;
		TSet<FKey> Out;
		// The Shortcut Bars (2026-11-29): retail's Shortcut 1 to 16 are back (the Auxiliary Menu's keys); 17 and 18 have no command
		// (the Auxiliary Menu shows 16, decided 2026-11-29).
		for (int32 I = 0; I < 12; ++I)
		{
			Out.Add(ACEInputBindings::SpellSlot(I));
		}
		for (int32 I = PersonalUIShortcuts::AuxSlots; I < PersonalUIShortcuts::RetailShortcuts; ++I)
		{
			Out.Add(ACEInputBindings::Shortcut(I));
		}
		for (const TCHAR* Name : {TEXT("SpellPrevTab"), TEXT("SpellNextTab"), TEXT("SpellPrevious"), TEXT("SpellCast"), TEXT("SpellNext"),
			TEXT("SpellFirstTab"), TEXT("SpellLastTab"), TEXT("SpellFirst"), TEXT("SpellLast"), TEXT("Components"), TEXT("Skills"),
			TEXT("Allegiance"), TEXT("Fellowship"), TEXT("ToggleJournalPanel"), TEXT("ToggleQuestManagementPanel"), TEXT("TogglePageListPanel"),
			TEXT("ToggleConfigOptionsPanel"), TEXT("ToggleKeyboardPanel"), TEXT("ToggleFriendsPanel")})
		{
			Out.Add(Action(Name));
		}
		// Package check (gvbz, 2026-12-12): retail's World panel opens the World section on Map, as the command World: Map.
		Out.Add(Action(TEXT("World")));
		// Hide UI fixes (gvbz, 2026-12-08): one hide command in the new interface, Hide UI; his Show / Hide Interface stays in his set.
		Out.Add(Action(TEXT("ToggleInterface")));
		// Create shortcut (0), Inventory (I), Spellbook (M), Contract journal (U), Options (O), Attributes (P): their ids are keys.
		for (const FKey K : {EKeys::Zero, EKeys::I, EKeys::M, EKeys::U, EKeys::O, EKeys::P})
		{
			Out.Add(K);
		}
		return Out;
	}();
	return Keys;
}

bool IsRemoved(FKey Key)
{
	return RemovedKeys().Contains(Key);
}

const TArray<FCommand>& Commands()
{
	static const TArray<FCommand> List = []
	{
		TArray<FCommand> Out;
		TMap<FKey, int32> Contexts;
		for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
		{
			Contexts.Add(A.Key, A.Context);
		}
		// Main Menu: the tab commands in the window's order.
		TSet<FKey> Tabs;
		for (const FTabCommand& T : TabCommands())
		{
			if (Contexts.Contains(T.Key))
			{
				Out.Add({T.Key, T.Label, GroupMainMenu, Contexts[T.Key]});
				Tabs.Add(T.Key);
			}
		}
		const TConstArrayView<const TCHAR*> Names = Groups();
		TSet<FKey> Shortcuts;
		for (int32 I = 0; I < PersonalUIShortcuts::RetailShortcuts; ++I)
		{
			Shortcuts.Add(ACEInputBindings::Shortcut(I));
		}
		for (int32 G = 1; G < Names.Num(); ++G)
		{
			if (G == GroupShortcutBars)
			{
				// The Shortcut Menu's commands in their own order, then retail's Shortcut 1 to 16 (the Auxiliary Menu's).
				for (const ACEInputBindings::FAction& A : PersonalUIShortcutBars::Actions())
				{
					if (Contexts.Contains(A.Key))
					{
						Out.Add({A.Key, A.Label, G, Contexts[A.Key]});
					}
				}
				for (int32 I = 0; I < PersonalUIShortcuts::AuxSlots; ++I)
				{
					const FKey K = ACEInputBindings::Shortcut(I);
					if (Contexts.Contains(K))
					{
						Out.Add({K, FString::Printf(TEXT("Shortcut %d"), I + 1), G, Contexts[K]});
					}
				}
				continue;
			}
			for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
			{
				if (Tabs.Contains(A.Key) || IsRemoved(A.Key) || Shortcuts.Contains(A.Key) || FString(A.Page) == PersonalUIShortcutBars::KeyPage)
				{
					continue;
				}
				// Retail's Character Settings group is gone (its commands are removed); anything else on an unknown page goes to UI.
				FString Page = A.Page;
				if (Page == TEXT("Main Menu"))
				{
					continue;
				}
				if (Page != TEXT("Movement") && Page != TEXT("Camera") && Page != TEXT("Combat") && Page != TEXT("Emotes"))
				{
					Page = TEXT("UI");
				}
				if (Page == Names[G])
				{
					Out.Add({A.Key, Title(A.Label), G, A.Context});
				}
			}
		}
		return Out;
	}();
	return List;
}

TArray<FCommand> CommandsOf(int32 Group)
{
	return Commands().FilterByPredicate([Group](const FCommand& C) { return C.Group == Group; });
}

const FCommand* FindCommand(FKey Key)
{
	return Commands().FindByPredicate([Key](const FCommand& C) { return C.Key == Key; });
}

FString KeyText(const FInputChord& Chord, const TArray<FKey>& ControllerModifiers)
{
	if (!Chord.Key.IsValid())
	{
		return FString();
	}
	// As UACERetailKeySelector::RefreshBinding names a key.
	FString Caption = Chord.Key.IsModifierKey() ? Chord.Key.GetDisplayName().ToString() : Chord.GetInputText().ToString();
	Caption.ReplaceInline(TEXT("Left Shift"), TEXT("L Shift"));
	Caption.ReplaceInline(TEXT("Right Shift"), TEXT("R Shift"));
	Caption.ReplaceInline(TEXT("Left Control"), TEXT("L Ctrl"));
	Caption.ReplaceInline(TEXT("Right Control"), TEXT("R Ctrl"));
	Caption.ReplaceInline(TEXT("Left Alt"), TEXT("L Alt"));
	Caption.ReplaceInline(TEXT("Right Alt"), TEXT("R Alt"));
	Caption.ReplaceInline(TEXT("Space Bar"), TEXT("Space"));
	Caption.ReplaceInline(TEXT("Gamepad "), TEXT(""));
	Caption.ReplaceInline(TEXT("Left Thumbstick"), TEXT("L Stick"));
	Caption.ReplaceInline(TEXT("Right Thumbstick"), TEXT("R Stick"));
	Caption.ReplaceInline(TEXT("Left Trigger"), TEXT("LT"));
	Caption.ReplaceInline(TEXT("Right Trigger"), TEXT("RT"));
	Caption.ReplaceInline(TEXT("Left Shoulder"), TEXT("LB"));
	Caption.ReplaceInline(TEXT("Right Shoulder"), TEXT("RB"));
	FString Button;
	if (Chord.Key == EKeys::Gamepad_FaceButton_Bottom) { Button = TEXT("A / Cross"); }
	else if (Chord.Key == EKeys::Gamepad_FaceButton_Right) { Button = TEXT("B / Circle"); }
	else if (Chord.Key == EKeys::Gamepad_FaceButton_Left) { Button = TEXT("X / Square"); }
	else if (Chord.Key == EKeys::Gamepad_FaceButton_Top) { Button = TEXT("Y / Triangle"); }
	else if (Chord.Key == EKeys::Gamepad_Special_Left) { Button = TEXT("Back / View"); }
	else if (Chord.Key == EKeys::Gamepad_Special_Right) { Button = TEXT("Start / Menu"); }
	if (!Button.IsEmpty())
	{
		Caption = (Chord.bCtrl ? TEXT("Ctrl+") : TEXT("")) + FString(Chord.bAlt ? TEXT("Alt+") : TEXT("")) + (Chord.bShift ? TEXT("Shift+") : TEXT(""))
			+ (Chord.bCmd ? TEXT("Cmd+") : TEXT("")) + Button;
	}
	FString Prefix;
	for (const FKey M : ControllerModifiers)
	{
		FString Name = M.GetDisplayName().ToString();
		Name.ReplaceInline(TEXT("Gamepad "), TEXT(""));
		if (M == EKeys::Gamepad_RightTrigger) { Name = TEXT("RT"); }
		else if (M == EKeys::Gamepad_LeftTrigger) { Name = TEXT("LT"); }
		else if (M == EKeys::Gamepad_LeftShoulder) { Name = TEXT("LB"); }
		else if (M == EKeys::Gamepad_RightShoulder) { Name = TEXT("RB"); }
		else if (M == EKeys::Gamepad_FaceButton_Bottom) { Name = TEXT("A"); }
		else if (M == EKeys::Gamepad_FaceButton_Right) { Name = TEXT("B"); }
		else if (M == EKeys::Gamepad_FaceButton_Left) { Name = TEXT("X"); }
		else if (M == EKeys::Gamepad_FaceButton_Top) { Name = TEXT("Y"); }
		Prefix += Name + TEXT("+");
	}
	Caption = Prefix + Caption;
	Caption.ReplaceInline(TEXT("L Stick "), TEXT("L "));
	Caption.ReplaceInline(TEXT("R Stick "), TEXT("R "));
	return Caption;
}

// --- Sets ------------------------------------------------------------------------------------------------------------------------

void DropRemoved(FKeySet& Set)
{
	for (TPair<FKey, TArray<FSlot>>& Pair : Set.Bindings)
	{
		if (IsRemoved(Pair.Key))
		{
			for (FSlot& S : Pair.Value)
			{
				S = FSlot();
			}
		}
	}
}

int32 ClearShortcutClashes(FKeySet& Set, TArray<FString>* Report)
{
	// The chords (with their held keys) on the Shortcut Menu's slots.
	TArray<FSlot> SlotChords;
	for (const TPair<FKey, TArray<FSlot>>& Pair : Set.Bindings)
	{
		if (PersonalUIShortcutBars::PlaceOfCommand(Pair.Key) == INDEX_NONE)
		{
			continue;
		}
		for (const FSlot& S : Pair.Value)
		{
			if (S.Chord.Key.IsValid())
			{
				SlotChords.Add(S);
			}
		}
	}
	int32 Cleared = 0;
	if (SlotChords.IsEmpty())
	{
		return Cleared;
	}
	for (TPair<FKey, TArray<FSlot>>& Pair : Set.Bindings)
	{
		if (ContextOf(Pair.Key) != ACEInputBindings::QuickslotContext)
		{
			continue;
		}
		for (int32 I = 0; I < Pair.Value.Num(); ++I)
		{
			FSlot& S = Pair.Value[I];
			if (!SlotChords.ContainsByPredicate([&S](const FSlot& Held) { return SameSlot(S, Held.Chord, Held.ControllerModifiers); }))
			{
				continue;
			}
			if (Report)
			{
				Report->Add(FString::Printf(TEXT("cleared %s on %s (slot %d; a Shortcut Menu slot has it)"), *KeyText(S.Chord, S.ControllerModifiers), *CommandLabel(Pair.Key), I + 1));
			}
			S = FSlot();
			++Cleared;
		}
	}
	return Cleared;
}

FInputChord HideUIChord()
{
	return FInputChord(EKeys::X, false, false, true, false);
}

TArray<FKey> V179Commands()
{
	using ACEInputBindings::Action;
	TArray<FKey> Out;
	for (const TCHAR* Id : {TEXT("SelectionPreviousSelection"), TEXT("SelectionClosestPlayer"), TEXT("ToggleHelp"), TEXT("TogglePluginManager"),
		TEXT("ToggleFloatingChatWindow1"), TEXT("ToggleFloatingChatWindow2"), TEXT("ToggleFloatingChatWindow3"), TEXT("ToggleFloatingChatWindow4"),
		TEXT("CameraActivateAlternateMode"), TEXT("Alternate.CameraRotateLeft"), TEXT("Alternate.CameraRotateRight"), TEXT("Alternate.CameraRotateUp"),
		TEXT("Alternate.CameraRotateDown"), TEXT("ToggleClassicRendering")})
	{
		Out.Add(Action(Id));
	}
	return Out;
}

bool BlockInterfaceKey(FKeySet& Set)
{
	const FInputChord AltZ(EKeys::Z, false, false, true, false);
	const bool bBlocked = Set.Blocked.ContainsByPredicate([&AltZ](const ACEInputBindings::FBlockedBinding& B) { return B.Context == 0 && B.Chord == AltZ; });
	if (bBlocked || !IsChordFree(Set, AltZ, 0))
	{
		return false;
	}
	Set.Blocked.Add({TEXT("MovementCommands"), AltZ, 0});
	return true;
}

void Upgrade(FKeySet& Set, TArray<FString>* Report, int32 FromVersion)
{
	// 1. The removed commands (version 4: Shortcut 17 and 18 among them, their keys cleared).
	for (TPair<FKey, TArray<FSlot>>& Pair : Set.Bindings)
	{
		if (!IsRemoved(Pair.Key))
		{
			continue;
		}
		for (int32 I = 0; I < Pair.Value.Num(); ++I)
		{
			if (Pair.Value[I].Chord.Key.IsValid() && Report)
			{
				Report->Add(FString::Printf(TEXT("dropped %s slot %d: %s"), *Pair.Key.ToString(), I + 1, *KeyText(Pair.Value[I].Chord, Pair.Value[I].ControllerModifiers)));
			}
			Pair.Value[I] = FSlot();
		}
	}
	// 1a. Find Target (version 5, automation build 4): a set from before gets Ctrl+F on it when Ctrl+F is free in its context (done once;
	// a key the player clears later stays cleared).
	if (FromVersion < 5)
	{
		const FKey Command = ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand);
		const FInputChord CtrlF(EKeys::F, false, true, false, false);
		TArray<FSlot>& Slots = SlotsOf(Set, Command);
		if (!Slots[SlotKey1].Chord.Key.IsValid() && !Slots[SlotKey2].Chord.Key.IsValid())
		{
			const bool bFree = IsChordFree(Set, CtrlF, ContextOf(Command));
			if (bFree)
			{
				Slots[SlotKey1] = {CtrlF, {}};
			}
			if (Report)
			{
				Report->Add(bFree ? FString(TEXT("added Ctrl+F on Find Target (Key 1)")) : FString(TEXT("not added Ctrl+F on Find Target (the key is taken)")));
			}
		}
	}
	// 1a2. Hide UI fixes (version 6, 2026-12-08): a set from before gets Alt+X on Hide UI when Alt+X is free in its context, as Ctrl+F
	// above; his Show / Hide Interface was dropped in step 1, and its Alt+Z is blocked where no command has it (done once each).
	if (FromVersion < 6)
	{
		const FKey Command = ACEInputBindings::Action(PersonalUIHide::KeyCommand);
		TArray<FSlot>& Slots = SlotsOf(Set, Command);
		if (!Slots[SlotKey1].Chord.Key.IsValid() && !Slots[SlotKey2].Chord.Key.IsValid())
		{
			const bool bFree = IsChordFree(Set, HideUIChord(), ContextOf(Command));
			if (bFree)
			{
				Slots[SlotKey1] = {HideUIChord(), {}};
			}
			if (Report)
			{
				Report->Add(bFree ? FString(TEXT("added Alt+X on Hide UI (Key 1)")) : FString(TEXT("not added Alt+X on Hide UI (the key is taken)")));
			}
		}
		if (BlockInterfaceKey(Set) && Report)
		{
			Report->Add(TEXT("blocked Alt+Z (Show / Hide Interface removed)"));
		}
	}
	// 1a3. Thwargle's v168 and v174 (version 7, interface on v179): the commands that got retail's default keys get them from the default
	// set (where the interface's keys won, nothing), each chord only where it is free in its context and only on a command with no key
	// yet, as versions 5 and 6. A key the player changed stays; Begin chat keeps what the set has.
	if (FromVersion < 7)
	{
		const FKeySet Defaults = UpgradeDefaultSet();
		for (const FKey Command : V179Commands())
		{
			TArray<FSlot>& Slots = SlotsOf(Set, Command);
			const TArray<FSlot>* Wanted = Defaults.Bindings.Find(Command);
			if (!Wanted)
			{
				continue;
			}
			bool bHasKey = false;
			for (const int32 S : {SlotKey1, SlotKey2, SlotThird})
			{
				bHasKey |= Slots[S].Chord.Key.IsValid();
			}
			for (const int32 S : {SlotKey1, SlotKey2, SlotThird})
			{
				if (!Wanted->IsValidIndex(S) || !(*Wanted)[S].Chord.Key.IsValid())
				{
					continue;
				}
				const FInputChord& Chord = (*Wanted)[S].Chord;
				if (bHasKey)
				{
					if (Report)
					{
						Report->Add(FString::Printf(TEXT("not added %s on %s (the command has keys)"), *KeyText(Chord), *CommandLabel(Command)));
					}
					continue;
				}
				const bool bFree = IsChordFree(Set, Chord, ContextOf(Command));
				if (bFree)
				{
					Slots[S] = {Chord, {}};
				}
				if (Report)
				{
					Report->Add(bFree ? FString::Printf(TEXT("added %s on %s (Key %d)"), *KeyText(Chord), *CommandLabel(Command), S + 1)
						: FString::Printf(TEXT("not added %s on %s (the key is taken)"), *KeyText(Chord), *CommandLabel(Command)));
				}
			}
		}
	}
	// A set already at version 3 has the steps below: they are not done again (a key the player cleared stays cleared).
	if (FromVersion >= 3)
	{
		return;
	}
	// 1b. The Shortcut Bars (version 3): retail's Shortcut 1 to 18 come back with no key (a retail key is not carried into the new set).
	for (int32 I = 0; I < PersonalUIShortcuts::RetailShortcuts; ++I)
	{
		if (TArray<FSlot>* Slots = Set.Bindings.Find(ACEInputBindings::Shortcut(I)))
		{
			for (int32 N = 0; N < Slots->Num(); ++N)
			{
				if ((*Slots)[N].Chord.Key.IsValid() && Report)
				{
					Report->Add(FString::Printf(TEXT("not carried: Shortcut %d slot %d: %s"), I + 1, N + 1, *KeyText((*Slots)[N].Chord, (*Slots)[N].ControllerModifiers)));
				}
				(*Slots)[N] = FSlot();
			}
		}
	}
	// 2. Every tab command, empty where it had nothing.
	for (const FTabCommand& T : TabCommands())
	{
		if (!Set.Bindings.Contains(T.Key))
		{
			SlotsOf(Set, T.Key);
			if (Report)
			{
				Report->Add(FString::Printf(TEXT("added %s (empty)"), *T.Label));
			}
		}
	}
	// 3. The tab commands' keys where the key is free in its context and the command has a free key slot.
	for (const FTabDefault& D : TabDefaults())
	{
		const FKey Command = PersonalNewInterfaceKeys::ActionKey(D.Label);
		TArray<FSlot>& Slots = SlotsOf(Set, Command);
		for (const FInputChord& Chord : D.Chords)
		{
			bool bHas = false;
			for (const FSlot& S : Slots)
			{
				bHas |= S.Chord.Key.IsValid() && S.Chord == Chord && S.ControllerModifiers.IsEmpty();
			}
			if (bHas)
			{
				continue;
			}
			const int32 Free = !Slots[SlotKey1].Chord.Key.IsValid() ? SlotKey1 : !Slots[SlotKey2].Chord.Key.IsValid() ? SlotKey2 : INDEX_NONE;
			if (Free == INDEX_NONE || !IsChordFree(Set, Chord, ContextOf(Command)))
			{
				if (Report)
				{
					Report->Add(FString::Printf(TEXT("not added %s on %s (%s)"), *KeyText(Chord), D.Label, Free == INDEX_NONE ? TEXT("no free slot") : TEXT("the key is taken")));
				}
				continue;
			}
			Slots[Free] = {Chord, {}};
			if (Report)
			{
				Report->Add(FString::Printf(TEXT("added %s on %s (Key %d)"), *KeyText(Chord), D.Label, Free + 1));
			}
		}
	}
	// 4. The Shortcut Bars (version 3): every slot and page command (empty), and the slot defaults where the key is free in its context.
	for (const ACEInputBindings::FAction& A : PersonalUIShortcutBars::Actions())
	{
		if (!Set.Bindings.Contains(A.Key))
		{
			SlotsOf(Set, A.Key);
		}
	}
	int32 Added = 0, Taken = 0;
	for (const FSlotDefault& D : SlotDefaults())
	{
		TArray<FSlot>& Slots = SlotsOf(Set, D.Command);
		if (Slots[SlotKey1].Chord.Key.IsValid())
		{
			continue;
		}
		if (!IsChordFree(Set, D.Chord, ContextOf(D.Command)))
		{
			++Taken;
			if (Report)
			{
				Report->Add(FString::Printf(TEXT("not added %s on %s (the key is taken)"), *KeyText(D.Chord), *CommandLabel(D.Command)));
			}
			continue;
		}
		Slots[SlotKey1] = {D.Chord, {}};
		++Added;
	}
	if (Report && (Added || Taken))
	{
		Report->Add(FString::Printf(TEXT("Shortcut Menu: %d slot keys added, %d taken by other commands"), Added, Taken));
	}
}

namespace
{
	TArray<FString> UpgradeVersionAtStart();

	/** Interface v179 fixes: at every start, the new set (active or stored) loses the retail Shortcut keys a Shortcut Menu slot has. */
	void ClearShortcutClashesAtStart(TArray<FString>& Report)
	{
		using namespace PersonalNewInterfaceKeys;
		FKeySet Set;
		TArray<FString> Lines;
		if (ActiveSet() == ESet::NewInterface)
		{
			Set = ReadActive();
			if (ACEInputBindings::IsEditing() || ClearShortcutClashes(Set, &Lines) == 0)
			{
				return;
			}
			ApplyActive(Set);
			Save(ESet::NewInterface, Set);
		}
		else if (!Load(ESet::NewInterface, Set) || ClearShortcutClashes(Set, &Lines) == 0)
		{
			return;
		}
		else
		{
			Save(ESet::NewInterface, Set);
		}
		for (const FString& Line : Lines)
		{
			UE_LOG(LogTemp, Display, TEXT("NewInterface: key set at start: %s"), *Line);
		}
		Report.Append(Lines);
	}
}

TArray<FString> UpgradeAtStart()
{
	TArray<FString> Report = UpgradeVersionAtStart();
	ClearShortcutClashesAtStart(Report);
	return Report;
}

namespace
{
TArray<FString> UpgradeVersionAtStart()
{
	TArray<FString> Report;
	int32 Version = 0;
	GConfig->GetInt(StateSection, TEXT("KeySetVersion"), Version, GGameUserSettingsIni);
	if (Version >= KeySetVersion)
	{
		return Report;
	}
	using namespace PersonalNewInterfaceKeys;
	FKeySet Set;
	if (ActiveSet() == ESet::NewInterface && !ACEInputBindings::IsEditing())
	{
		Set = ReadActive();
		Upgrade(Set, &Report, Version);
		ApplyActive(Set);
		Save(ESet::NewInterface, Set);
		Report.Insert(TEXT("the active new set:"), 0);
	}
	else if (ActiveSet() != ESet::NewInterface && Load(ESet::NewInterface, Set))
	{
		Upgrade(Set, &Report, Version);
		Save(ESet::NewInterface, Set);
		Report.Insert(TEXT("the stored new set:"), 0);
	}
	else if (ActiveSet() == ESet::NewInterface)
	{
		// Editing at start (not expected): next start.
		return Report;
	}
	GConfig->SetInt(StateSection, TEXT("KeySetVersion"), KeySetVersion, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	for (const FString& Line : Report)
	{
		UE_LOG(LogTemp, Display, TEXT("NewInterface: key set version %d: %s"), KeySetVersion, *Line);
	}
	return Report;
}
}

FKeySet InEffect()
{
	using namespace PersonalNewInterfaceKeys;
	FKeySet Set;
	if (ActiveSet() == ESet::NewInterface)
	{
		Set = ReadActive();
	}
	else if (!Load(ESet::NewInterface, Set))
	{
		Set = MakeFirstNewSet(ReadActive());
	}
	DropRemoved(Set);
	return Set;
}

// --- The draft ---------------------------------------------------------------------------------------------------------------------

const FKeySet& Draft()
{
	EnsureDraft();
	return State().Draft;
}

FInputChord DraftChord(FKey Command, int32 Slot)
{
	EnsureDraft();
	const TArray<FSlot>* Slots = State().Draft.Bindings.Find(Command);
	return Slots && Slots->IsValidIndex(Slot) ? (*Slots)[Slot].Chord : FInputChord();
}

TArray<FKey> DraftModifiers(FKey Command, int32 Slot)
{
	EnsureDraft();
	const TArray<FSlot>* Slots = State().Draft.Bindings.Find(Command);
	return Slots && Slots->IsValidIndex(Slot) ? (*Slots)[Slot].ControllerModifiers : TArray<FKey>();
}

TOptional<FConflict> FindConflict(FKey Command, int32 Slot, const FInputChord& Chord, const TArray<FKey>& Mods)
{
	EnsureDraft();
	if (!Chord.Key.IsValid())
	{
		return {};
	}
	const int32 Context = ContextOf(Command);
	for (const TPair<FKey, TArray<FSlot>>& Pair : State().Draft.Bindings)
	{
		if (ContextOf(Pair.Key) != Context)
		{
			continue;
		}
		for (int32 I = 0; I < Pair.Value.Num(); ++I)
		{
			if ((Pair.Key != Command || I != Slot) && SameSlot(Pair.Value[I], Chord, Mods))
			{
				return FConflict{Pair.Key, I};
			}
		}
	}
	return {};
}

void SetDraft(FKey Command, int32 Slot, const FInputChord& Chord, const TArray<FKey>& Mods)
{
	EnsureDraft();
	FState& S = State();
	if (Slot < 0 || Slot >= ACEInputBindings::BindingSlots || IsRemoved(Command))
	{
		return;
	}
	PutChord(S.Draft, Command, Slot, Chord, Mods);
	// Run 2: a command's third key (retail's third column, not shown) is kept until Key 1 or Key 2 of it changes.
	if (Slot == SlotKey1 || Slot == SlotKey2)
	{
		SlotsOf(S.Draft, Command)[SlotThird] = FSlot();
	}
	Log(FString::Printf(TEXT("%s %s: %s"), *CommandLabel(Command), Slot == SlotGamepad ? TEXT("Gamepad") : *FString::Printf(TEXT("Key %d"), Slot + 1),
		Chord.Key.IsValid() ? *KeyText(Chord, Mods) : TEXT("cleared")));
	// UI fixes: in effect at once.
	Commit(TEXT("key"));
}

void ClearDraft(FKey Command, int32 Slot)
{
	SetDraft(Command, Slot, FInputChord());
}

namespace
{
	void Commit(const TCHAR* Source)
	{
		using namespace PersonalNewInterfaceKeys;
		EnsureDraft();
		FState& S = State();
		FKeySet Set = S.Draft;
		DropRemoved(Set);
		// The writes of the settings file wait for PersonalUISettingsSave (a second after the last change).
		PersonalUISettingsSave::FHold Hold(TEXT("Keybinds"));
		if (ActiveSet() == ESet::NewInterface)
		{
			// The lock keeps ACEInputBindings editing; ApplyActive needs it closed, and it opens again after.
			const bool bWasOwn = S.bOwnEdit && ACEInputBindings::IsEditing();
			if (bWasOwn)
			{
				ACEInputBindings::Cancel();
			}
			ApplyActive(Set);
			if (bWasOwn)
			{
				ACEInputBindings::BeginEdit();
			}
		}
		// The new set's own section: never the retail one.
		Save(ESet::NewInterface, Set);
		S.Base = Set;
		S.Draft = Set;
		Log(FString::Printf(TEXT("in effect (%s)"), Source));
		Changed();
		// The Shortcut Bars show the keys on their slots: drawn again with the new ones.
		PersonalUIShortcutBars::Redraw();
	}
}

void Defaults(const TCHAR* Source)
{
	EnsureDraft();
	FState& S = State();
	CancelCapture();
	const FString Name = S.Draft.KeymapFileName;
	S.Draft = DefaultSet();
	ClearShortcutClashes(S.Draft);
	S.Draft.KeymapFileName = Name;
	Log(FString::Printf(TEXT("defaults (%s)"), Source));
	Commit(Source);
}

int32 Revision()
{
	return State().Revision;
}

FString FileName()
{
	EnsureDraft();
	if (State().TestName.IsSet())
	{
		return State().TestName.GetValue();
	}
	const FString Name = State().Draft.KeymapFileName;
	// A retail file name copied from the retail set at the first swap is not a key file of this page.
	return Name.EndsWith(TEXT(".keymap"), ESearchCase::IgnoreCase) ? FString() : Name;
}

// --- The lock --------------------------------------------------------------------------------------------------------------------

void AcquireLock()
{
	FState& S = State();
	if (S.Locks++ == 0)
	{
		// A fresh draft each time the page comes.
		S.bDraft = false;
		EnsureDraft();
		if (!ACEInputBindings::IsEditing())
		{
			ACEInputBindings::BeginEdit();
			S.bOwnEdit = true;
		}
		Log(TEXT("lock on: game keys and world clicks do nothing while the page is shown"));
		Changed();
	}
}

void ReleaseLock()
{
	FState& S = State();
	if (S.Locks <= 0)
	{
		return;
	}
	if (--S.Locks == 0)
	{
		CancelCapture();
		if (S.bOwnEdit && ACEInputBindings::IsEditing())
		{
			ACEInputBindings::Cancel();
		}
		S.bOwnEdit = false;
		// The page's copy is read again when the page comes back.
		S.bDraft = false;
		Log(TEXT("lock off"));
		Changed();
	}
}

bool IsLocked()
{
	return State().Locks > 0;
}

// --- Capture ---------------------------------------------------------------------------------------------------------------------

FKey SelectedCommand()
{
	return State().Selected;
}

void SelectCommand(FKey Command)
{
	FState& S = State();
	if (S.Selected == Command)
	{
		return;
	}
	S.Selected = Command;
	// A command's key is the action's name (not a key the engine knows): an empty name is none.
	Log(FString::Printf(TEXT("row selected: %s"), !Command.GetFName().IsNone() ? *CommandLabel(Command) : TEXT("none")));
	// UI fixes (2026-12-08): a selection is no change of the set: no revision, so the page builds nothing; its band repaints.
}

int32 ComboKeys(const FInputChord& Chord, const TArray<FKey>& HeldKeys)
{
	int32 N = Chord.Key.IsValid() ? 1 : 0;
	N += int32(Chord.bShift) + int32(Chord.bCtrl) + int32(Chord.bAlt) + int32(Chord.bCmd);
	for (const FKey& K : HeldKeys)
	{
		N += K.IsGamepadKey() ? 0 : 1;
	}
	return N;
}

void FocusCommand(FKey Command, const TCHAR* Source)
{
	FState& S = State();
	S.Focus = Command;
	SelectCommand(Command);
	Log(FString::Printf(TEXT("focus %s (%s): Settings on Keybinds"), *CommandLabel(Command), Source));
	// Settings on Keybinds: the window showing it comes to the front, else the front window shows it, else one opens.
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Settings"));
	const int32 Page = Section != INDEX_NONE ? PersonalUIMenu::FindPage(Section, TEXT("Keybinds")) : INDEX_NONE;
	if (Section != INDEX_NONE && Page != INDEX_NONE)
	{
		const FString Showing = PersonalUIMenu::FindShowing(Section, Page);
		const FString Front = PersonalUIMenu::FrontWindow();
		if (!Showing.IsEmpty())
		{
			PersonalUIWindows::Raise(Showing);
		}
		else if (!Front.IsEmpty())
		{
			PersonalUIMenu::Show(Front, Section, Page, Source);
		}
		else
		{
			PersonalUIMenu::OpenNew(Section, Page, FString(), Source);
		}
	}
	Changed();
}

bool TakeFocus(FKey& OutCommand)
{
	FState& S = State();
	if (S.Focus.GetFName().IsNone())
	{
		return false;
	}
	OutCommand = S.Focus;
	S.Focus = FKey();
	return true;
}

bool HasFocusPending()
{
	return !State().Focus.GetFName().IsNone();
}

TArray<FString> ShortForms(const FString& Name)
{
	// Each step shortens the form before it; a step that changes nothing adds nothing.
	static const TPair<const TCHAR*, const TCHAR*> Steps[] = {
		{TEXT(" Mouse Button"), TEXT(" Mouse")},
		{TEXT("Mouse Wheel "), TEXT("Wheel ")},
		{TEXT("Mouse Button"), TEXT("Mouse")},
		{TEXT("Thumb Mouse"), TEXT("Thumb")},
		{TEXT("Left "), TEXT("L ")},
		{TEXT("Right "), TEXT("R ")},
		{TEXT("Middle Mouse"), TEXT("M Mouse")},
		{TEXT("Page Up"), TEXT("PgUp")},
		{TEXT("Page Down"), TEXT("PgDn")},
		{TEXT("Num Lock"), TEXT("NumLk")},
		{TEXT("Scroll Lock"), TEXT("ScrLk")},
		{TEXT("Caps Lock"), TEXT("Caps")},
		{TEXT("Backspace"), TEXT("Bksp")},
		{TEXT("Insert"), TEXT("Ins")},
		{TEXT("Delete"), TEXT("Del")},
		{TEXT("Escape"), TEXT("Esc")},
		{TEXT("Ctrl+"), TEXT("C+")},
		{TEXT("Shift+"), TEXT("S+")},
		{TEXT("Alt+"), TEXT("A+")},
	};
	TArray<FString> Out = {Name};
	FString Form = Name;
	for (const TPair<const TCHAR*, const TCHAR*>& Step : Steps)
	{
		const FString Next = Form.Replace(Step.Key, Step.Value, ESearchCase::CaseSensitive);
		if (Next != Form)
		{
			Form = Next;
			Out.Add(Form);
		}
	}
	return Out;
}

void BeginCapture(FKey Command, int32 Slot)
{
	FState& S = State();
	CancelCapture();
	EnsureDraft();
	SelectCommand(Command);
	S.CaptureCommand = Command;
	S.CaptureSlot = Slot;
	TSharedRef<FKbCapture> Capture = MakeShared<FKbCapture>();
	Capture->bGamepad = Slot == SlotGamepad;
	S.Capture = Capture;
	if (FSlateApplication::IsInitialized())
	{
		// First, before the new interface's own Escape and the router: the wait takes every key.
		FSlateApplication::Get().RegisterInputPreProcessor(Capture, 0);
	}
	Log(FString::Printf(TEXT("%s %s: waiting for a key"), *CommandLabel(Command), Slot == SlotGamepad ? TEXT("Gamepad") : *FString::Printf(TEXT("Key %d"), Slot + 1)));
	// UI fixes: the cell shows the wait by itself (its text and look are read when it paints); no revision.
}

void CancelCapture()
{
	FState& S = State();
	if (S.CaptureSlot == INDEX_NONE && !S.Capture)
	{
		return;
	}
	StopCaptureProcessor();
	S.CaptureCommand = FKey();
	S.CaptureSlot = INDEX_NONE;
}

bool IsCapturing()
{
	return State().CaptureSlot != INDEX_NONE;
}

bool IsCapturing(FKey Command, int32 Slot)
{
	return State().CaptureSlot == Slot && State().CaptureCommand == Command;
}

void FinishCapture(const FInputChord& Chord, const TArray<FKey>& Mods, const TCHAR* Source)
{
	FState& S = State();
	if (!IsCapturing())
	{
		return;
	}
	const FKey Command = S.CaptureCommand;
	const int32 Slot = S.CaptureSlot;
	CancelCapture();
	if (Chord.Key == EKeys::Escape)
	{
		Log(FString::Printf(TEXT("%s: wait ended with no change (Escape, %s)"), *CommandLabel(Command), Source));
		return;
	}
	if (Chord.Key == EKeys::BackSpace && !Chord.bShift && !Chord.bCtrl && !Chord.bAlt && !Chord.bCmd && Mods.IsEmpty())
	{
		ClearDraft(Command, Slot);
		return;
	}
	const TOptional<FConflict> Conflict = FindConflict(Command, Slot, Chord, Mods);
	// The Shortcut Bars: a held keyboard key that has a command of its own (V of V+1) acts as itself too: asked about like a conflict.
	FKey HeldOwner;
	FString HeldName;
	for (const FKey& Held : Mods)
	{
		if (Held.IsGamepadKey())
		{
			continue;
		}
		const TOptional<FConflict> Own = FindConflict(Command, Slot, FInputChord(Held), {});
		if (Own.IsSet() && Own->Command != Command)
		{
			HeldOwner = Own->Command;
			HeldName = KeyText(FInputChord(Held));
			break;
		}
	}
	const bool bHeldConflict = !HeldOwner.GetFName().IsNone();
	if ((!Conflict.IsSet() || Conflict->Command == Command) && !bHeldConflict)
	{
		SetDraft(Command, Slot, Chord, Mods);
		return;
	}
	const FString Key = KeyText(Chord, Mods);
	const FString Text = Conflict.IsSet() && Conflict->Command != Command
		? FString::Printf(TEXT("%s is used by %s. Use it for %s instead?"), *Key, *CommandLabel(Conflict->Command), *CommandLabel(Command))
		: FString::Printf(TEXT("%s is the key of %s, which also acts when it is held for %s. Use %s for %s?"), *HeldName, *CommandLabel(HeldOwner), *Key, *Key, *CommandLabel(Command));
	Log(FString::Printf(TEXT("conflict: %s"), *Text));
	Ask(TEXT("KeybindsConflict"), Text, {TEXT("Yes"), TEXT("No")}, TEXT("No"), [Command, Slot, Chord, Mods](const FString& Button)
	{
		if (Button == TEXT("Yes"))
		{
			SetDraft(Command, Slot, Chord, Mods);
		}
		else
		{
			Log(TEXT("conflict: no change"));
		}
	});
}

// --- Key files ---------------------------------------------------------------------------------------------------------------------

FString KeyFileFolder()
{
	if (State().Env && !State().Env->Folder.IsEmpty())
	{
		return State().Env->Folder;
	}
	// Beside retail's Saved/Keymaps.
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("NewInterfaceKeymaps"));
}

TArray<FString> KeyFiles()
{
	TArray<FString> Names;
	IFileManager::Get().FindFiles(Names, *(KeyFileFolder() / TEXT("*")), true, false);
	Names.Sort();
	TArray<FString> Out;
	for (const FString& N : Names)
	{
		if (Out.Num() < 100)
		{
			Out.Add(KeyFileFolder() / N);
		}
	}
	return Out;
}

FString SavePath(const FString& Name)
{
	FString File = FPaths::GetCleanFilename(Name.TrimStartAndEnd().TrimQuotes());
	if (File.IsEmpty())
	{
		return FString();
	}
	if (!File.EndsWith(KeyFileExtension, ESearchCase::IgnoreCase))
	{
		File += KeyFileExtension;
	}
	return KeyFileFolder() / File;
}

bool SaveFile(const FString& Path, FString& Error)
{
	EnsureDraft();
	FState& S = State();
	TArray<FString> Lines;
	Lines.Add(KeyFileHeader);
	Lines.Add(TEXT("Version=1"));
	Lines.Add(FString::Printf(TEXT("Saved=%s"), *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M"))));
	for (const FCommand& C : Commands())
	{
		const TArray<FSlot>* Slots = S.Draft.Bindings.Find(C.Key);
		for (int32 I = 0; I < ACEInputBindings::BindingSlots; ++I)
		{
			const FSlot Slot = Slots && Slots->IsValidIndex(I) ? (*Slots)[I] : FSlot();
			Lines.Add(FString::Printf(TEXT("%s.%d=%s"), *C.Key.ToString(), I, *SlotText(Slot)));
		}
	}
	for (const ACEInputBindings::FBlockedBinding& B : S.Draft.Blocked)
	{
		const FInputChord& C = B.Chord;
		Lines.Add(FString::Printf(TEXT("Blocked=%s|%s|%d|%d|%d|%d|%d"), *B.Group, *C.Key.ToString(), C.bShift, C.bCtrl, C.bAlt, C.bCmd, B.Context));
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	if (!FFileHelper::SaveStringArrayToFile(Lines, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Error = FString::Printf(TEXT("Not saved: %s could not be written."), *FPaths::GetCleanFilename(Path));
		return false;
	}
	S.Draft.KeymapFileName = FPaths::GetCleanFilename(Path);
	Log(FString::Printf(TEXT("saved %s (%d commands)"), *Path, Commands().Num()));
	Changed();
	return true;
}

bool LoadFile(const FString& Path, FString& Error)
{
	EnsureDraft();
	const FString Name = FPaths::GetCleanFilename(Path);
	TArray<FString> Lines;
	if (IFileManager::Get().FileSize(*Path) > 1024 * 1024 || !FFileHelper::LoadFileToStringArray(Lines, *Path))
	{
		Error = FString::Printf(TEXT("Not loaded: %s could not be read."), *Name);
		return false;
	}
	int32 First = 0;
	while (First < Lines.Num() && Lines[First].TrimStartAndEnd().IsEmpty())
	{
		++First;
	}
	if (First >= Lines.Num() || Lines[First].TrimStartAndEnd() != KeyFileHeader)
	{
		const bool bRetail = Name.EndsWith(TEXT(".keymap"), ESearchCase::IgnoreCase) || (First < Lines.Num() && Lines[First].Contains(TEXT("{")));
		Error = bRetail
			? FString::Printf(TEXT("Not loaded: %s is a retail key file. Load it in retail's keyboard window (New Interface off); this page loads only the new interface's own key files."), *Name)
			: FString::Printf(TEXT("Not loaded: %s is not a new interface key file (its first line is not %s)."), *Name, KeyFileHeader);
		Log(Error);
		return false;
	}
	// The file is a whole set: every command the page shows starts empty and takes the file's keys.
	FKeySet Set = State().Draft;
	for (const FCommand& C : Commands())
	{
		TArray<FSlot>& Slots = SlotsOf(Set, C.Key);
		for (FSlot& S : Slots)
		{
			S = FSlot();
		}
	}
	Set.Blocked.Reset();
	int32 Read = 0, Skipped = 0;
	for (int32 I = First + 1; I < Lines.Num(); ++I)
	{
		FString Left, Right;
		if (!Lines[I].Split(TEXT("="), &Left, &Right))
		{
			continue;
		}
		if (Left == TEXT("Blocked"))
		{
			TArray<FString> F;
			Right.ParseIntoArray(F, TEXT("|"), false);
			if (F.Num() == 7)
			{
				Set.Blocked.Add({F[0], FInputChord(FKey(*F[1]), F[2] == TEXT("1"), F[3] == TEXT("1"), F[4] == TEXT("1"), F[5] == TEXT("1")), FCString::Atoi(*F[6])});
			}
			continue;
		}
		FString Id, SlotText;
		if (!Left.Split(TEXT("."), &Id, &SlotText, ESearchCase::IgnoreCase, ESearchDir::FromEnd) || !SlotText.IsNumeric())
		{
			continue;
		}
		const FKey Command(*Id);
		const int32 Slot = FCString::Atoi(*SlotText);
		FSlot Value;
		if (!FindCommand(Command) || Slot < 0 || Slot >= ACEInputBindings::BindingSlots || !ParseSlotText(Right, Value))
		{
			++Skipped;
			continue;
		}
		SlotsOf(Set, Command)[Slot] = Value;
		++Read;
	}
	DropRemoved(Set);
	ClearShortcutClashes(Set);
	Set.KeymapFileName = Name;
	State().Draft = Set;
	Log(FString::Printf(TEXT("loaded %s (%d slots, %d skipped)"), *Path, Read, Skipped));
	// UI fixes: in effect at once.
	Commit(TEXT("file loaded"));
	return true;
}

void Notice(const FString& Line)
{
	Log(TEXT("notice: ") + Line);
	if (State().Env)
	{
		if (State().Env->Notices)
		{
			State().Env->Notices->Add(Line);
		}
		return;
	}
	if (UACEClientSubsystem* Client = PersonalUISettings::Client())
	{
		Client->ReceiveChatMessage(Line, FString(), ACEChatMessageType::System);
	}
}

// --- Dialogs -----------------------------------------------------------------------------------------------------------------------

void AskLoad()
{
	const TArray<FString> Files = KeyFiles();
	if (Files.IsEmpty())
	{
		Ask(TEXT("KeybindsLoad"), FString::Printf(TEXT("No key files yet. Save As... writes them to %s."), *KeyFileFolder()), {TEXT("OK")}, TEXT("OK"), [](const FString&) {});
		return;
	}
	TArray<FString> Names;
	for (const FString& F : Files)
	{
		Names.Add(FPaths::GetCleanFilename(F));
	}
	Ask(TEXT("KeybindsLoad"), TEXT("Load a key file of the new interface:"), {TEXT("Load"), TEXT("Cancel")}, TEXT("Cancel"), [Files](const FString& Button)
	{
		if (Button != TEXT("Load"))
		{
			return;
		}
		const int32 Index = State().Env ? 0 : PersonalUIQuestion::AnsweredChoice();
		FString Error;
		if (Files.IsValidIndex(Index) && !LoadFile(Files[Index], Error))
		{
			Notice(Error);
		}
	}, [Names](FPersonalUIConfirmForm& Form)
	{
		Form.Choices = Names;
		Form.Choice = 0;
	});
}

void AskSave()
{
	EnsureDraft();
	FString Name = FileName();
	if (Name.IsEmpty())
	{
		Name = TEXT("keys") + FString(KeyFileExtension);
	}
	TFunction<void(const FString&)> Write;
	Write = [](const FString& Path)
	{
		FString Error;
		if (!SaveFile(Path, Error))
		{
			Notice(Error);
		}
	};
	Ask(TEXT("KeybindsSave"), TEXT("Save the keys as:"), {TEXT("Save"), TEXT("Cancel")}, TEXT("Cancel"), [Write](const FString& Button)
	{
		if (Button != TEXT("Save"))
		{
			return;
		}
		const FString Path = SavePath(PersonalUIQuestion::AnsweredInput());
		if (Path.IsEmpty())
		{
			Notice(TEXT("Not saved: enter a file name."));
			return;
		}
		if (IFileManager::Get().FileExists(*Path))
		{
			Ask(TEXT("KeybindsOverwrite"), FString::Printf(TEXT("%s exists. Overwrite it?"), *FPaths::GetCleanFilename(Path)), {TEXT("Overwrite"), TEXT("Cancel")}, TEXT("Cancel"),
				[Write, Path](const FString& Answer)
				{
					if (Answer == TEXT("Overwrite"))
					{
						Write(Path);
					}
				});
			return;
		}
		Write(Path);
	}, [Name](FPersonalUIConfirmForm& Form)
	{
		Form.bInput = true;
		Form.Input = Name;
	});
}

// --- Tests -------------------------------------------------------------------------------------------------------------------------

void SetEnvForTests(const FEnv* Env)
{
	State().Env = Env;
}

void ResetForTests()
{
	FState& S = State();
	CancelCapture();
	while (S.Locks > 0)
	{
		ReleaseLock();
	}
	S.bDraft = false;
	S.TestName.Reset();
	S.Retired.Reset();
	Changed();
}

void SetFileNameForTests(const FString& Name)
{
	State().TestName = Name.IsEmpty() ? TOptional<FString>() : TOptional<FString>(Name);
	Changed();
}

void SetDraftForTests(const FKeySet& Set)
{
	EnsureDraft();
	State().Draft = Set;
	Changed();
}

FString Describe()
{
	FState& S = State();
	return FString::Printf(TEXT("lock %s (%d), editing %d, page set %s, capturing %s, file '%s', %d commands"), IsLocked() ? TEXT("on") : TEXT("off"), S.Locks,
		ACEInputBindings::IsEditing() ? 1 : 0, S.bDraft ? TEXT("open") : TEXT("none"),
		IsCapturing() ? *FString::Printf(TEXT("%s slot %d"), *CommandLabel(S.CaptureCommand), S.CaptureSlot) : TEXT("no"), S.bDraft ? *S.Draft.KeymapFileName : TEXT(""),
		Commands().Num());
}
}

namespace PersonalUIKeybindsConsole
{
	FKey KbFindCommand(const FString& Label)
	{
		for (const PersonalUIKeybinds::FCommand& C : PersonalUIKeybinds::Commands())
		{
			if (C.Label.Equals(Label, ESearchCase::IgnoreCase) || C.Key.ToString().Equals(Label, ESearchCase::IgnoreCase))
			{
				return C.Key;
			}
		}
		return FKey();
	}

	int32 KbSlot(const FString& Text)
	{
		return Text.Equals(TEXT("pad"), ESearchCase::IgnoreCase) || Text.Equals(TEXT("gamepad"), ESearchCase::IgnoreCase) ? PersonalUIKeybinds::SlotGamepad
			: FMath::Clamp(FCString::Atoi(*Text) - 1, 0, 2);
	}

	FAutoConsoleCommand KbCommand(TEXT("personal.UI.Keybinds"),
		TEXT("New interface, the Keybinds page's model (the page itself is the main menu window's Settings, Keybinds). No argument: the state in the log. ")
		TEXT("keys <command>: the set's four slots. list <group>: the group's commands. defaults: the page's Defaults (no question). ")
		TEXT("save <name>, load <name>: a key file of the new interface (in its own folder). files: the folder and its files. ")
		TEXT("set: the active and stored sets' sections in the log (key counts). where cell <command>|<1|2|pad>, group <name>, button <label>, ")
		TEXT("tab <label>, question <button>, field, choice: a piece's middle in desktop pixels (a run's real clicks)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Cmd = Args.Num() ? Args[0].ToLower() : FString();
			auto Rest = [&Args](int32 From)
			{
				TArray<FString> Parts;
				for (int32 I = From; I < Args.Num(); ++I)
				{
					Parts.Add(Args[I]);
				}
				return FString::Join(Parts, TEXT(" "));
			};
			if (Cmd == TEXT("defaults")) { PersonalUIKeybinds::Defaults(TEXT("console")); }
			else if (Cmd == TEXT("save") || Cmd == TEXT("load"))
			{
				FString Error;
				const FString Name = Rest(1);
				const FString Path = Cmd == TEXT("save") ? PersonalUIKeybinds::SavePath(Name)
					: FPaths::IsRelative(Name) ? PersonalUIKeybinds::KeyFileFolder() / Name : Name;
				const bool bOk = Cmd == TEXT("save") ? PersonalUIKeybinds::SaveFile(Path, Error) : PersonalUIKeybinds::LoadFile(Path, Error);
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds %s %s: %s"), *Cmd, *Path, bOk ? TEXT("done") : *Error);
				if (!bOk)
				{
					PersonalUIKeybinds::Notice(Error);
				}
			}
			else if (Cmd == TEXT("files"))
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds files in %s: %s"), *PersonalUIKeybinds::KeyFileFolder(), *FString::Join(PersonalUIKeybinds::KeyFiles(), TEXT(", ")));
			}
			else if (Cmd == TEXT("keys"))
			{
				const FKey Key = KbFindCommand(Rest(1));
				TArray<FString> Slots;
				for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
				{
					Slots.Add(FString::Printf(TEXT("%d '%s'"), S + 1, *PersonalUIKeybinds::KeyText(PersonalUIKeybinds::DraftChord(Key, S), PersonalUIKeybinds::DraftModifiers(Key, S))));
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds keys %s (%s): %s; in effect: %s"), *Rest(1), *Key.ToString(), *FString::Join(Slots, TEXT(", ")),
					*PersonalUIKeybinds::KeyText(ACEInputBindings::Get(Key, 0)));
			}
			else if (Cmd == TEXT("list"))
			{
				const int32 Group = PersonalUIKeybinds::Groups().IndexOfByPredicate([&](const TCHAR* G) { return Rest(1).Equals(G, ESearchCase::IgnoreCase); });
				TArray<FString> Labels;
				for (const PersonalUIKeybinds::FCommand& C : PersonalUIKeybinds::CommandsOf(FMath::Max(0, Group)))
				{
					Labels.Add(C.Label);
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds list %s (%d): %s"), *Rest(1), Labels.Num(), *FString::Join(Labels, TEXT(" | ")));
			}
			else if (Cmd == TEXT("where"))
			{
				// For a run that clicks with the real mouse: the middle of a piece in desktop pixels. where cell <command>|<1|2|pad>,
				// where group <name>, where button <label> (the page's), where tab <label> (the front window's page tab),
				// where question <button> (the question window's), where field (its text field).
				const FString What = Args.Num() > 1 ? Args[1].ToLower() : FString();
				const FString Name = Rest(2);
				TSharedPtr<SWidget> Found;
				TSharedPtr<SPersonalUISettingsPage> Page;
				for (const TSharedRef<SPersonalUISettingsPage>& P : PersonalUISettings::Pages())
				{
					if (P->GetPage() == EPersonalUISettingsPage::Keybinds)
					{
						Page = P;
					}
				}
				if (What == TEXT("cell") && Page)
				{
					FString Label, SlotText;
					Name.Split(TEXT("|"), &Label, &SlotText);
					Found = Page->GetKeyCell(KbFindCommand(Label), KbSlot(SlotText));
					// A row out of the table's view: scrolled to its top first (the next where finds it in view).
					const TSharedPtr<SPersonalUIScrollBox> Box = Page->GetScrollBox();
					const FIntRect* Placed = Page->GetPlaced().Find(FString::Printf(TEXT("content:cell %s %d"), *Label, KbSlot(SlotText)));
					if (Found && Box && Placed)
					{
						const FGeometry& BG = Box->GetPaintSpaceGeometry();
						const FGeometry& CG = Found->GetPaintSpaceGeometry();
						const float Top = CG.GetAbsolutePosition().Y, Bottom = Top + CG.GetAbsoluteSize().Y;
						const float BoxTop = BG.GetAbsolutePosition().Y, BoxBottom = BoxTop + BG.GetAbsoluteSize().Y;
						if (CG.GetAbsoluteSize().Y <= 0.f || Top < BoxTop || Bottom > BoxBottom)
						{
							Box->SetOffsetPx(FMath::Max(0.f, float(Placed->Min.Y) - float(Placed->Height())));
							UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds where %s %s = scrolled"), *What, *Name);
							return;
						}
					}
				}
				else if (What == TEXT("group") && Page)
				{
					const int32 G = PersonalUIKeybinds::Groups().IndexOfByPredicate([&Name](const TCHAR* X) { return Name.Equals(X, ESearchCase::IgnoreCase); });
					if (Page->GetGroupRows().IsValidIndex(G))
					{
						Found = Page->GetGroupRows()[G];
					}
				}
				else if (What == TEXT("button") && Page)
				{
					Found = Page->GetButton(Name);
				}
				else if (What == TEXT("tab"))
				{
					if (const TSharedPtr<SPersonalUIMenuWindow> W = PersonalUIMenu::FindWidget(PersonalUIMenu::FrontWindow()))
					{
						for (const TSharedPtr<SPersonalUITabs>& Row : {W->GetPageTabs(), W->GetSectionTabs()})
						{
							for (int32 I = 0; Row && I < Row->GetTabs().Num(); ++I)
							{
								const int32 Section = PersonalUIMenu::SectionOf(PersonalUIMenu::FrontWindow());
								const FString Tab = Row == W->GetPageTabs() ? PersonalUIMenu::PageName(Section, I) : PersonalUIMenu::SectionName(I);
								if (!Found && Tab.Equals(Name, ESearchCase::IgnoreCase))
								{
									Found = Row->GetTabs()[I];
								}
							}
						}
					}
				}
				else if (What == TEXT("question") || What == TEXT("field") || What == TEXT("choice"))
				{
					if (const TSharedPtr<SPersonalUIConfirm> Q = PersonalUIQuestion::Current())
					{
						if (What == TEXT("field"))
						{
							Found = Q->GetInputBox();
						}
						else if (What == TEXT("choice"))
						{
							Found = Q->GetChoiceBox();
						}
						for (const TSharedPtr<SPersonalUIButton>& B : Q->GetButtons())
						{
							if (!Found && B && B->GetText().ToString().Equals(Name, ESearchCase::IgnoreCase))
							{
								Found = B;
							}
						}
					}
				}
				if (Found)
				{
					const FGeometry& G = Found->GetPaintSpaceGeometry();
					const FVector2f Mid = G.GetAbsolutePosition() + G.GetAbsoluteSize() / 2.f;
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds where %s %s = %d %d"), *What, *Name, FMath::RoundToInt(Mid.X), FMath::RoundToInt(Mid.Y));
				}
				else
				{
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds where %s %s = none"), *What, *Name);
				}
			}
			else if (Cmd == TEXT("set"))
			{
				for (const FString& Section : PersonalNewInterfaceKeys::KeySections())
				{
					TArray<FString> Lines;
					GConfig->GetSection(*Section, Lines, GGameUserSettingsIni);
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds section [%s]: %d lines, CRC %08X"), *Section, Lines.Num(), FCrc::StrCrc32(*FString::Join(Lines, TEXT("\n"))));
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds active set %s"), PersonalNewInterfaceKeys::SetName(PersonalNewInterfaceKeys::ActiveSet()));
			}
			else
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds %s"), *PersonalUIKeybinds::Describe());
			}
		}));
}
