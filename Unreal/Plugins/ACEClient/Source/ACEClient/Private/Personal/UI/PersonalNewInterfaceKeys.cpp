#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUISettingsSave.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIHide.h"
#include "Personal/UI/PersonalUIAutopackWindow.h"
#include "Personal/UI/PersonalUIGlobalInventoryWindow.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ConfigCacheIni.h"

namespace PersonalNewInterfaceKeys
{
// 2026-11-30 (gvbz, audit): of the sections only Backpack has a command; the other six sections' commands are removed (RemovedLabels).
const TCHAR* const Labels[2] = {
	TEXT("Backpack"), TEXT("Compass"),
};

namespace
{
	constexpr const TCHAR* StateSection = TEXT("Personal.NewInterface");

	FString SetSection(ESet Which)
	{
		return FString::Printf(TEXT("Personal.InputBindings.%s"), SetName(Which));
	}

	/** The same text as ACEInputBindings writes to [ACE.InputBindings]: Key|Shift|Ctrl|Alt|Cmd[|gamepad modifiers]. */
	FString SlotText(const FKeySet::FSlot& Slot)
	{
		const FInputChord& C = Slot.Chord;
		FString Text = FString::Printf(TEXT("%s|%d|%d|%d|%d"), *C.Key.ToString(), C.bShift, C.bCtrl, C.bAlt, C.bCmd);
		if (!Slot.ControllerModifiers.IsEmpty())
		{
			TArray<FString> Names;
			for (const FKey Modifier : Slot.ControllerModifiers)
			{
				Names.Add(Modifier.ToString());
			}
			Text += TEXT("|") + FString::Join(Names, TEXT(","));
		}
		return Text;
	}

	bool ParseSlot(const FString& Text, FKeySet::FSlot& Slot)
	{
		TArray<FString> Fields;
		Text.ParseIntoArray(Fields, TEXT("|"), false);
		if (Fields.Num() != 5 && Fields.Num() != 6)
		{
			return false;
		}
		Slot.Chord = FInputChord(FKey(*Fields[0]), Fields[1] == TEXT("1"), Fields[2] == TEXT("1"), Fields[3] == TEXT("1"), Fields[4] == TEXT("1"));
		Slot.ControllerModifiers.Reset();
		if (Fields.Num() == 6)
		{
			TArray<FString> Names;
			Fields[5].ParseIntoArray(Names, TEXT(","), true);
			for (const FString& Name : Names)
			{
				Slot.ControllerModifiers.Add(FKey(*Name));
			}
		}
		return true;
	}

	FString BlockedText(const ACEInputBindings::FBlockedBinding& B)
	{
		const FInputChord& C = B.Chord;
		return FString::Printf(TEXT("%s|%s|%d|%d|%d|%d|%d"), *B.Group, *C.Key.ToString(), C.bShift, C.bCtrl, C.bAlt, C.bCmd, B.Context);
	}

	bool SameBlocked(const ACEInputBindings::FBlockedBinding& A, const ACEInputBindings::FBlockedBinding& B)
	{
		return A.Group == B.Group && A.Chord == B.Chord && A.Context == B.Context;
	}

	void SetMarker(const TCHAR* Key, const FString& Value)
	{
		if (Value.IsEmpty())
		{
			GConfig->RemoveKey(StateSection, Key, GGameUserSettingsIni);
		}
		else
		{
			GConfig->SetString(StateSection, Key, *Value, GGameUserSettingsIni);
		}
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	bool ParseSet(const FString& Name, ESet& Set)
	{
		for (const ESet Candidate : {ESet::Retail, ESet::NewInterface})
		{
			if (Name == SetName(Candidate))
			{
				Set = Candidate;
				return true;
			}
		}
		return false;
	}

	/** The new interface's default keys, put on top of the player's keys in the first new set. The full defaults are still to be chosen. */
	struct FDefault
	{
		const TCHAR* Label;
		FInputChord Chord;
	};
	TArray<FDefault> NewDefaults()
	{
		return {{TEXT("Backpack"), FInputChord(EKeys::B)}};
	}
}

FKey ActionKey(const TCHAR* Label)
{
	return ACEInputBindings::Action(*(FString(TEXT("personal.")) + Label));
}

TArray<ACEInputBindings::FAction> Actions()
{
	TArray<ACEInputBindings::FAction> Result;
	for (const TCHAR* Label : Labels)
	{
		// No default keys: they take no key in the retail set, and a retail keymap export stays as it is.
		Result.Emplace(ActionKey(Label), Label, TEXT("UI"), TArray<FInputChord>());
	}
	// The wiki window (2026-12-05): opens and closes it, as the other window entries of the UI group; no default key.
	Result.Emplace(ACEInputBindings::Action(PersonalUIWiki::KeyCommand), PersonalUIWiki::KeyLabel, TEXT("UI"), TArray<FInputChord>());
	// Automation build 4: Find Target opens and closes its window, after Wiki Window; no key in the retail set (the new set's table has Ctrl+F).
	Result.Emplace(ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand), PersonalUIFindTarget::KeyLabel, TEXT("UI"), TArray<FInputChord>());
	// Hide UI (2026-12-08): hides the interface and shows it again, after Find Target; no key in the retail set (the new set's table has Alt+X).
	Result.Emplace(ACEInputBindings::Action(PersonalUIHide::KeyCommand), PersonalUIHide::KeyLabel, TEXT("UI"), TArray<FInputChord>());
	// Autopack: opens and closes the Autopack window, after Hide UI; no key in either set.
	Result.Emplace(ACEInputBindings::Action(PersonalUIAutopackWindow::KeyCommand), PersonalUIAutopackWindow::KeyLabel, TEXT("UI"), TArray<FInputChord>());
	// Global Inventory: opens and closes its window, after Autopack; no key in either set.
	Result.Emplace(ACEInputBindings::Action(PersonalUIGlobalInventoryWindow::KeyCommand), PersonalUIGlobalInventoryWindow::KeyLabel, TEXT("UI"), TArray<FInputChord>());
	// Run 2 (2026-11-29): one command per page tab of the main menu window, no default keys (PersonalUIKeybinds).
	Result.Append(PersonalUIKeybinds::PageActions());
	// The Shortcut Bars (2026-11-29): the 48 places and the two page commands, no default keys here (the new set's table has them).
	Result.Append(PersonalUIShortcutBars::Actions());
	return Result;
}

void RunWikiKey(const TCHAR* Source)
{
	if (PersonalUIWiki::IsOn())
	{
		PersonalUIWiki::ToggleWindow(Source);
	}
}

bool IsEditHeld()
{
	return PersonalUIKeybinds::IsLocked();
}

bool IsHeldKey(FKey Key)
{
	return Key.IsValid() && Key.IsDigital() && (Key.IsGamepadKey() || (!Key.IsMouseButton() && !Key.IsModifierKey() && !Key.IsTouch()));
}

void Poll(APlayerController* PC)
{
	if (!PC || !FPersonalNewInterface::IsActive())
	{
		return;
	}
	KeepActiveQuickShowKey();
	// Hide UI: hides or shows. While hidden only the Shortcut Menu's slot and page keys act here (a key that opens, closes or changes
	// a window does nothing; the input processor eats such keys before the game sees them, PersonalUIHide::EatsKey).
	const bool bWasHidden = PersonalUIHide::IsHidden();
	PersonalUIHide::PollKey(PC);
	if (bWasHidden)
	{
		PersonalUIShortcutBars::Poll(PC);
		return;
	}
	// Stage G: the Examine key toggles the new examine window, after retail's own handling of it in this poll.
	PersonalUIExamine::PollKeys(PC);
	for (const TCHAR* Label : Labels)
	{
		if (ACEInputBindings::Pressed(PC, ActionKey(Label)))
		{
			FPersonalNewInterface::OpenSection(Label);
		}
	}
	// The wiki window: opens it, closes it, brings it back from minimized. Nothing while the option is off.
	if (ACEInputBindings::Pressed(PC, ACEInputBindings::Action(PersonalUIWiki::KeyCommand)))
	{
		RunWikiKey(TEXT("key"));
	}
	// Automation build 4: Find Target opens and closes its window. Its Ctrl+F is more specific than Pick up selected object's F, so a
	// press of Ctrl+F does not pick up (ACEInputBindings::Matches).
	if (ACEInputBindings::Pressed(PC, ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand)))
	{
		PersonalUIFindTargetWindow::Toggle(TEXT("key"));
	}
	// Autopack: opens and closes its window; nothing while Enable Autopack is off (PersonalUIAutopackWindow::Open).
	if (ACEInputBindings::Pressed(PC, ACEInputBindings::Action(PersonalUIAutopackWindow::KeyCommand)))
	{
		PersonalUIAutopackWindow::Toggle(TEXT("key"));
	}
	// Global Inventory: opens and closes its window; nothing while Enable Global Inventory is off (PersonalUIGlobalInventoryWindow::Open).
	if (ACEInputBindings::Pressed(PC, ACEInputBindings::Action(PersonalUIGlobalInventoryWindow::KeyCommand)))
	{
		PersonalUIGlobalInventoryWindow::Toggle(TEXT("key"));
	}
	// Run 2: the page commands open the window on their page; a second press on the page shown closes it.
	for (const PersonalUIKeybinds::FTabCommand& T : PersonalUIKeybinds::TabCommands())
	{
		if (T.Page != INDEX_NONE && ACEInputBindings::Pressed(PC, T.Key))
		{
			PersonalUIKeybinds::RunTabCommand(T, TEXT("key"));
		}
	}
	// The Shortcut Bars: the slot and page commands (the aux bar's Shortcut 1 to 18 are retail's own, polled by the binder).
	PersonalUIShortcutBars::Poll(PC);
}

const TCHAR* SetName(ESet Set)
{
	return Set == ESet::NewInterface ? TEXT("NewInterface") : TEXT("Retail");
}

bool FKeySet::operator==(const FKeySet& Other) const
{
	return Difference(Other).IsEmpty();
}

FString FKeySet::Difference(const FKeySet& Other) const
{
	if (KeymapFileName != Other.KeymapFileName)
	{
		return FString::Printf(TEXT("keymap file name %s, %s"), *KeymapFileName, *Other.KeymapFileName);
	}
	if (Blocked.Num() != Other.Blocked.Num())
	{
		return FString::Printf(TEXT("%d, %d blocked bindings"), Blocked.Num(), Other.Blocked.Num());
	}
	for (const auto& B : Blocked)
	{
		if (!Other.Blocked.ContainsByPredicate([&B](const auto& O) { return SameBlocked(B, O); }))
		{
			return TEXT("blocked binding ") + BlockedText(B);
		}
	}
	if (Bindings.Num() != Other.Bindings.Num())
	{
		return FString::Printf(TEXT("%d, %d actions"), Bindings.Num(), Other.Bindings.Num());
	}
	for (const auto& Pair : Bindings)
	{
		const TArray<FSlot>* Slots = Other.Bindings.Find(Pair.Key);
		if (!Slots || Slots->Num() != Pair.Value.Num())
		{
			return TEXT("action ") + Pair.Key.ToString();
		}
		for (int32 S = 0; S < Pair.Value.Num(); ++S)
		{
			const FSlot& A = Pair.Value[S];
			const FSlot& B = (*Slots)[S];
			if (!(A.Chord == B.Chord) || A.ControllerModifiers != B.ControllerModifiers)
			{
				return FString::Printf(TEXT("%s.%d: %s, %s"), *Pair.Key.ToString(), S, *SlotText(A), *SlotText(B));
			}
		}
	}
	return FString();
}

FKeySet ReadActive()
{
	FKeySet Set;
	for (const ACEInputBindings::FAction& Action : ACEInputBindings::Actions())
	{
		TArray<FKeySet::FSlot>& Slots = Set.Bindings.Add(Action.Key);
		Slots.SetNum(ACEInputBindings::BindingSlots);
		for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
		{
			Slots[S].Chord = ACEInputBindings::Get(Action.Key, S);
			Slots[S].ControllerModifiers = ACEInputBindings::GetControllerModifiers(Action.Key, S);
		}
	}
	Set.Blocked = ACEInputBindings::GetBlockedBindings();
	Set.KeymapFileName = ACEInputBindings::GetKeymapFileName();
	return Set;
}

bool ApplyActive(const FKeySet& Set)
{
	if (ACEInputBindings::IsEditing())
	{
		return false;
	}
	TSet<FString> Groups;
	for (const auto& B : ACEInputBindings::GetBlockedBindings())
	{
		Groups.Add(B.Group);
	}
	for (const auto& B : Set.Blocked)
	{
		Groups.Add(B.Group);
	}
	ACEInputBindings::BeginEdit();
	// Set removes a key from another action only when this set has it on the action being set,
	// so replaying the whole set gives exactly this set. Empty slots are set as empty chords.
	for (const ACEInputBindings::FAction& Action : ACEInputBindings::Actions())
	{
		const TArray<FKeySet::FSlot>* Slots = Set.Bindings.Find(Action.Key);
		for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
		{
			const FKeySet::FSlot* Slot = Slots && Slots->IsValidIndex(S) ? &(*Slots)[S] : nullptr;
			ACEInputBindings::Set(Action.Key, S, Slot ? Slot->Chord : FInputChord(), Slot ? Slot->ControllerModifiers : TArray<FKey>());
		}
	}
	ACEInputBindings::ReplaceBlockedBindings(Groups, Set.Blocked);
	ACEInputBindings::SetKeymapFileName(Set.KeymapFileName);
	ACEInputBindings::Commit();
	return true;
}

void Save(ESet Which, const FKeySet& Set)
{
	const FString Section = SetSection(Which);
	GConfig->EmptySection(*Section, GGameUserSettingsIni);
	for (const auto& Pair : Set.Bindings)
	{
		for (int32 S = 0; S < Pair.Value.Num(); ++S)
		{
			GConfig->SetString(*Section, *FString::Printf(TEXT("%s.%d"), *Pair.Key.ToString(), S), *SlotText(Pair.Value[S]), GGameUserSettingsIni);
		}
	}
	TArray<FString> Blocked;
	for (const auto& B : Set.Blocked)
	{
		Blocked.Add(BlockedText(B));
	}
	GConfig->SetArray(*Section, TEXT("Blocked"), Blocked, GGameUserSettingsIni);
	GConfig->SetString(*Section, TEXT("KeymapFileName"), *Set.KeymapFileName, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

bool Load(ESet Which, FKeySet& Set)
{
	const FString Section = SetSection(Which);
	FString FileName;
	if (!GConfig->GetString(*Section, TEXT("KeymapFileName"), FileName, GGameUserSettingsIni))
	{
		return false;
	}
	Set = FKeySet();
	Set.KeymapFileName = FileName;
	for (const ACEInputBindings::FAction& Action : ACEInputBindings::Actions())
	{
		TArray<FKeySet::FSlot>& Slots = Set.Bindings.Add(Action.Key);
		Slots.SetNum(ACEInputBindings::BindingSlots);
		for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
		{
			FString Text;
			if (GConfig->GetString(*Section, *FString::Printf(TEXT("%s.%d"), *Action.Key.ToString(), S), Text, GGameUserSettingsIni))
			{
				ParseSlot(Text, Slots[S]);
			}
			else
			{
				// An action added after the set was stored starts with its default key.
				if (Action.DefaultBindings.IsValidIndex(S))
				{
					Slots[S].Chord = Action.DefaultBindings[S];
				}
			}
		}
	}
	TArray<FString> Blocked;
	GConfig->GetArray(*Section, TEXT("Blocked"), Blocked, GGameUserSettingsIni);
	for (const FString& Text : Blocked)
	{
		TArray<FString> F;
		Text.ParseIntoArray(F, TEXT("|"), false);
		if (F.Num() == 7)
		{
			Set.Blocked.Add({F[0], FInputChord(FKey(*F[1]), F[2] == TEXT("1"), F[3] == TEXT("1"), F[4] == TEXT("1"), F[5] == TEXT("1")), FCString::Atoi(*F[6])});
		}
	}
	return true;
}

namespace
{
	/** The default layout (2026-12-16): the player's keys are retail's defaults, nothing of their own (no key changed, none blocked). */
	bool IsRetailDefault(const FKeySet& Player)
	{
		if (!Player.Blocked.IsEmpty())
		{
			return false;
		}
		for (const ACEInputBindings::FAction& Action : ACEInputBindings::Actions())
		{
			const TArray<FKeySet::FSlot>* Slots = Player.Bindings.Find(Action.Key);
			for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
			{
				const FInputChord Want = S < Action.DefaultBindings.Num() ? Action.DefaultBindings[S] : FInputChord();
				const bool bHas = Slots && Slots->IsValidIndex(S);
				const FInputChord Have = bHas ? (*Slots)[S].Chord : FInputChord();
				if (!(Have == Want) || (bHas && !(*Slots)[S].ControllerModifiers.IsEmpty()))
				{
					return false;
				}
			}
		}
		return true;
	}
}

FKeySet MakeFirstNewSet(const FKeySet& Player)
{
	// The default layout (gvbz, 2026-12-16): a player with no keys of their own starts with the new interface's default set (gvbz's).
	if (PersonalUIDefaultLayout::IsEnabled() && IsRetailDefault(Player))
	{
		FKeySet Defaults = PersonalUIKeybinds::DefaultSet();
		Defaults.KeymapFileName = Player.KeymapFileName;
		return Defaults;
	}
	FKeySet Set = Player;
	TMap<FKey, int32> Contexts;
	for (const ACEInputBindings::FAction& Action : ACEInputBindings::Actions())
	{
		Contexts.Add(Action.Key, Action.Context);
	}
	for (const FDefault& Default : NewDefaults())
	{
		const FKey Key = ActionKey(Default.Label);
		const int32 Context = Contexts.FindRef(Key);
		// As ACEInputBindings::Set: one key, one action in a context, and an explicit binding replaces a DoNothing.
		for (auto& Pair : Set.Bindings)
		{
			if (Contexts.FindRef(Pair.Key) != Context)
			{
				continue;
			}
			for (FKeySet::FSlot& Slot : Pair.Value)
			{
				if (Slot.Chord == Default.Chord && Slot.ControllerModifiers.IsEmpty())
				{
					Slot = FKeySet::FSlot();
				}
			}
		}
		Set.Blocked.RemoveAll([&](const ACEInputBindings::FBlockedBinding& B) { return B.Context == Context && B.Chord == Default.Chord; });
		TArray<FKeySet::FSlot>& Slots = Set.Bindings.FindOrAdd(Key);
		Slots.SetNum(ACEInputBindings::BindingSlots);
		int32 Free = 0;
		while (Free < 3 && Slots[Free].Chord.Key.IsValid())
		{
			++Free;
		}
		Slots[Free < 3 ? Free : 0] = {Default.Chord, {}};
	}
	// Run 2 (2026-11-29): the removed commands dropped, and the tab commands' keys where they are free.
	PersonalUIKeybinds::Upgrade(Set);
	return Set;
}

ESet ActiveSet()
{
	FString Name;
	ESet Set = ESet::Retail;
	if (GConfig->GetString(StateSection, TEXT("ActiveKeySet"), Name, GGameUserSettingsIni))
	{
		ParseSet(Name, Set);
	}
	return Set;
}

FKey QuickShowKey()
{
	static const FKey Key = ACEInputBindings::Action(TEXT("QuickShowUI"));
	return Key;
}

namespace
{
	/** A do-nothing entry for a key alone, in any group. One with a modifier (Ctrl+1) is another key. */
	bool IsDoNothingFor(const ACEInputBindings::FBlockedBinding& B, const FInputChord& Chord)
	{
		return Chord.Key.IsValid() && Chord == FInputChord(Chord.Key) && B.Chord == Chord;
	}
}

bool KeepQuickShowKey(FKeySet& Set)
{
	const TArray<FKeySet::FSlot>* Slots = Set.Bindings.Find(QuickShowKey());
	bool bHasKey = false;
	for (int32 S = 0; Slots && S < FMath::Min(Slots->Num(), PersonalUIKeybinds::SlotGamepad); ++S)
	{
		bHasKey |= (*Slots)[S].Chord.Key.IsValid();
	}
	if (!bHasKey)
	{
		PersonalUIKeybinds::PutChord(Set, QuickShowKey(), PersonalUIKeybinds::SlotKey1, FInputChord(EKeys::LeftControl), {});
		UE_LOG(LogTemp, Display, TEXT("NewInterface: Quick-show had no key: Left Control set"));
		Slots = Set.Bindings.Find(QuickShowKey());
	}
	// A do-nothing entry of another group that is active with the command's (QuickslotCommands) wins over it in ACEInputBindings::Matches.
	const int32 Removed = Set.Blocked.RemoveAll([Slots](const ACEInputBindings::FBlockedBinding& B)
	{
		for (int32 S = 0; S < FMath::Min(Slots->Num(), PersonalUIKeybinds::SlotGamepad); ++S)
		{
			if (IsDoNothingFor(B, (*Slots)[S].Chord))
			{
				return true;
			}
		}
		return false;
	});
	if (Removed > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("NewInterface: Quick-show's key was a do-nothing key: cleared"));
	}
	return !bHasKey || Removed > 0;
}

bool KeepActiveQuickShowKey()
{
	if (ACEInputBindings::IsEditing())
	{
		return false;
	}
	// Every poll: three slots and the do-nothing list read, nothing allocated while the command has a key that is free.
	bool bHasKey = false, bDoNothing = false;
	for (int32 S = 0; S < PersonalUIKeybinds::SlotGamepad; ++S)
	{
		const FInputChord Chord = ACEInputBindings::Get(QuickShowKey(), S);
		bHasKey |= Chord.Key.IsValid();
		for (const ACEInputBindings::FBlockedBinding& B : ACEInputBindings::GetBlockedBindings())
		{
			bDoNothing |= IsDoNothingFor(B, Chord);
		}
	}
	if (bHasKey && !bDoNothing)
	{
		return false;
	}
	if (ActiveSet() != ESet::NewInterface)
	{
		return false;
	}
	FKeySet Set = ReadActive();
	if (!KeepQuickShowKey(Set))
	{
		return false;
	}
	// Saved as a key set on the Keybinds page is: the active keys and the new set's own section, the file written a second later.
	PersonalUISettingsSave::FHold Hold(TEXT("Keybinds"));
	ApplyActive(Set);
	Save(ESet::NewInterface, Set);
	PersonalUIShortcutBars::Redraw();
	return true;
}

bool Swap(ESet To)
{
	if (ACEInputBindings::IsEditing())
	{
		return false;
	}
	const ESet From = ActiveSet();
	if (From == To)
	{
		return true;
	}
	Save(From, ReadActive());
	FKeySet Target;
	if (!Load(To, Target))
	{
		// Only the new set can be missing: the retail set is stored before the first swap away from it.
		Target = To == ESet::NewInterface ? MakeFirstNewSet(ReadActive()) : ReadActive();
		Save(To, Target);
	}
	if (To == ESet::NewInterface)
	{
		// Run 2: the removed commands are never bound in the new set (a command added later starts with its retail default).
		PersonalUIKeybinds::DropRemoved(Target);
		PersonalUIKeybinds::ClearShortcutClashes(Target);
	}
	// The pending marker is stored before the keys are committed, so a stop between the two is finished at the next start.
	SetMarker(TEXT("PendingKeySet"), SetName(To));
	ApplyActive(Target);
	SetMarker(TEXT("ActiveKeySet"), SetName(To));
	SetMarker(TEXT("PendingKeySet"), FString());
	return true;
}

TConstArrayView<FRename> Renames()
{
	static const FRename List[] = {{TEXT("Journal"), TEXT("Quests")}, {TEXT("Map"), TEXT("World")}};
	return List;
}

TArray<FString> KeySections()
{
	return {TEXT("ACE.InputBindings"), SetSection(ESet::Retail), SetSection(ESet::NewInterface)};
}

int32 RenameActions(bool bStopAfterCopy)
{
	auto LineKey = [](const TCHAR* Label, int32 Slot)
	{
		return FString::Printf(TEXT("%s.%d"), *ActionKey(Label).ToString(), Slot);
	};
	int32 Changed = 0;
	bool bActiveChanged = false;
	// 1. Copy each old line to the new id where the new id has none yet.
	for (const FString& Section : KeySections())
	{
		for (const FRename& Rename : Renames())
		{
			for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
			{
				FString Old, New;
				if (GConfig->GetString(*Section, *LineKey(Rename.From, S), Old, GGameUserSettingsIni)
					&& !GConfig->GetString(*Section, *LineKey(Rename.To, S), New, GGameUserSettingsIni))
				{
					GConfig->SetString(*Section, *LineKey(Rename.To, S), *Old, GGameUserSettingsIni);
					++Changed;
					bActiveChanged |= Section == TEXT("ACE.InputBindings");
				}
			}
		}
	}
	if (Changed)
	{
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	if (bStopAfterCopy)
	{
		return Changed;
	}
	// 2. Remove the old lines.
	int32 Removed = 0;
	for (const FString& Section : KeySections())
	{
		for (const FRename& Rename : Renames())
		{
			for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
			{
				FString Old;
				if (GConfig->GetString(*Section, *LineKey(Rename.From, S), Old, GGameUserSettingsIni))
				{
					GConfig->RemoveKey(*Section, *LineKey(Rename.From, S), GGameUserSettingsIni);
					++Removed;
					bActiveChanged |= Section == TEXT("ACE.InputBindings");
				}
			}
		}
	}
	if (Removed)
	{
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	if (bActiveChanged && !ACEInputBindings::IsEditing())
	{
		// The active keys may have been read before (the launcher); read them again with the new ids.
		ACEInputBindings::Reload();
	}
	if (Changed + Removed)
	{
		UE_LOG(LogTemp, Log, TEXT("NewInterface: key actions renamed (Journal to Quests, Map to World): %d lines copied, %d old lines removed"), Changed, Removed);
	}
	return Changed + Removed;
}

TConstArrayView<const TCHAR*> RemovedLabels()
{
	static const TCHAR* const List[] = {TEXT("Books"), TEXT("Community"), TEXT("Spells"), TEXT("Character"), TEXT("Quests"), TEXT("World"), TEXT("Settings")};
	return List;
}

int32 RemoveActions(int32 StopAfter)
{
	int32 Removed = 0;
	bool bActiveChanged = false;
	// Each line is removed on its own, so a stop in the middle leaves only lines the next start removes.
	for (const FString& Section : KeySections())
	{
		for (const TCHAR* Label : RemovedLabels())
		{
			for (int32 S = 0; S < ACEInputBindings::BindingSlots && (StopAfter < 0 || Removed < StopAfter); ++S)
			{
				const FString Key = FString::Printf(TEXT("%s.%d"), *ActionKey(Label).ToString(), S);
				FString Old;
				if (GConfig->GetString(*Section, *Key, Old, GGameUserSettingsIni))
				{
					GConfig->RemoveKey(*Section, *Key, GGameUserSettingsIni);
					++Removed;
					bActiveChanged |= Section == TEXT("ACE.InputBindings");
				}
			}
		}
	}
	if (Removed)
	{
		GConfig->Flush(false, GGameUserSettingsIni);
		UE_LOG(LogTemp, Log, TEXT("NewInterface: key actions removed (Books and the six section commands): %d saved lines removed"), Removed);
	}
	if (bActiveChanged && !ACEInputBindings::IsEditing())
	{
		ACEInputBindings::Reload();
	}
	return Removed;
}

void CheckAtStart()
{
	FString Name;
	ESet Pending;
	if (!GConfig->GetString(StateSection, TEXT("PendingKeySet"), Name, GGameUserSettingsIni) || !ParseSet(Name, Pending))
	{
		return;
	}
	FKeySet Target;
	const bool bLoaded = Load(Pending, Target);
	if (bLoaded && Pending == ESet::NewInterface)
	{
		PersonalUIKeybinds::DropRemoved(Target);
		PersonalUIKeybinds::ClearShortcutClashes(Target);
	}
	if (bLoaded && ApplyActive(Target))
	{
		SetMarker(TEXT("ActiveKeySet"), SetName(Pending));
		UE_LOG(LogTemp, Log, TEXT("NewInterface: finished the stopped swap to the %s key set"), SetName(Pending));
	}
	SetMarker(TEXT("PendingKeySet"), FString());
}
}
