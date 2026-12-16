// The new interface's default key set: the one place to edit it.
//
// gvbz's set (2026-12-16): DefaultKeys below lists every key of it, in the key files' own text (Key|Shift|Ctrl|Alt|Cmd, then the held
// keys). Every other command has no key; Alt+Z is blocked (Hide UI fixes). A command added later starts with no key until a line is
// added here.
//
// The set as it was defined before (retail's default keys, the tab commands' and the slot rows' keys, and KbOverrides) stays for the
// upgrades of older stored sets (UpgradeDefaultSet), so a player's own set never takes keys from the new defaults.
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIHide.h"

namespace PersonalUIKeybinds
{
namespace
{
	struct FKbOverride
	{
		FKey Command;
		FInputChord Key1;
		FInputChord Key2;
		FInputChord Gamepad;
	};

	/** The set before 2026-12-16 (UpgradeDefaultSet): changes to retail's defaults, applied after the tab commands. */
	TArray<FKbOverride> KbOverrides()
	{
		return {
			// Wiki Window (2026-12-05): no key at first.
			{ACEInputBindings::Action(PersonalUIWiki::KeyCommand), FInputChord(), FInputChord(), FInputChord()},
			// Find Target (automation build 4, 2026-12-07): Ctrl+F.
			{ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand), FInputChord(EKeys::F, false, true, false, false), FInputChord(), FInputChord()},
			// Hide UI (Hide UI fixes, 2026-12-08): Alt+X; X stays Move backward's second key (Alt+X is the more specific chord).
			{ACEInputBindings::Action(PersonalUIHide::KeyCommand), HideUIChord(), FInputChord(), FInputChord()},
		};
	}

	struct FDefaultKey
	{
		const TCHAR* Command;
		int32 Slot;
		const TCHAR* Text;
	};

	/** gvbz's set (his key file of 2026-12-16 09:16): every key, by command and slot (0 Key 1, 1 Key 2, 2 the third key, 3 Gamepad). */
	TConstArrayView<FDefaultKey> DefaultKeys()
	{
		static const FDefaultKey List[] = {
			{TEXT("ACE.personal.Backpack"), 0, TEXT("B|0|0|0|0")},
			{TEXT("ACE.personal.Community.Fellowship"), 0, TEXT("L|0|0|0|0")},
			{TEXT("ACE.personal.Spells.Spellbook"), 0, TEXT("J|0|0|0|0")},
			{TEXT("ACE.personal.Character.Skills"), 0, TEXT("K|0|0|0|0")},
			{TEXT("ACE.personal.World.Map"), 0, TEXT("M|0|0|0|0")},
			{TEXT("ACE.personal.Settings.Config"), 0, TEXT("O|0|0|0|0")},
			{TEXT("W"), 0, TEXT("W|0|0|0|0")},
			{TEXT("W"), 1, TEXT("Up|0|0|0|0")},
			{TEXT("S"), 0, TEXT("S|0|0|0|0")},
			{TEXT("S"), 1, TEXT("Down|0|0|0|0")},
			{TEXT("A"), 1, TEXT("Left|0|0|0|0")},
			{TEXT("D"), 1, TEXT("Right|0|0|0|0")},
			{TEXT("Q"), 0, TEXT("A|0|0|0|0")},
			{TEXT("E"), 0, TEXT("D|0|0|0|0")},
			{TEXT("LeftShift"), 0, TEXT("LeftShift|0|0|0|0")},
			{TEXT("SpaceBar"), 0, TEXT("SpaceBar|0|0|0|0")},
			{TEXT("NumLock"), 0, TEXT("MiddleMouseButton|0|0|0|0")},
			{TEXT("NumPadFour"), 0, TEXT("NumPadFour|0|0|0|0")},
			{TEXT("NumPadSix"), 0, TEXT("NumPadSix|0|0|0|0")},
			{TEXT("NumPadEight"), 0, TEXT("NumPadEight|0|0|0|0")},
			{TEXT("NumPadTwo"), 0, TEXT("NumPadTwo|0|0|0|0")},
			{TEXT("Add"), 0, TEXT("Subtract|0|0|0|0")},
			{TEXT("Add"), 1, TEXT("MouseScrollUp|0|0|0|0")},
			{TEXT("Subtract"), 0, TEXT("Add|0|0|0|0")},
			{TEXT("Subtract"), 1, TEXT("MouseScrollDown|0|0|0|0")},
			{TEXT("ACE.ToggleClassicRendering"), 0, TEXT("V|0|0|1|0")},
			{TEXT("ACE.ToggleWorldView"), 0, TEXT("H|0|0|1|0")},
			{TEXT("NumPadZero"), 0, TEXT("NumPadZero|0|0|0|0")},
			{TEXT("NumPadFive"), 0, TEXT("Decimal|0|0|0|0")},
			{TEXT("NumPadThree"), 0, TEXT("NumPadFive|0|0|0|0")},
			{TEXT("ACE.CameraActivateAlternateMode"), 0, TEXT("Divide|0|0|0|0")},
			{TEXT("ACE.Alternate.CameraRotateLeft"), 0, TEXT("Left|0|0|0|0")},
			{TEXT("ACE.Alternate.CameraRotateRight"), 0, TEXT("Right|0|0|0|0")},
			{TEXT("ACE.Alternate.CameraRotateUp"), 0, TEXT("Up|0|0|0|0")},
			{TEXT("ACE.Alternate.CameraRotateDown"), 0, TEXT("Down|0|0|0|0")},
			{TEXT("ACE.CameraViewMapMode"), 0, TEXT("ACENumpadEnter|0|0|0|0")},
			{TEXT("Tilde"), 0, TEXT("Tilde|0|0|0|0")},
			{TEXT("Home"), 0, TEXT("Home|0|0|0|0")},
			{TEXT("Apostrophe"), 0, TEXT("Semicolon|0|0|0|0")},
			{TEXT("ACE.ClosestMonster"), 0, TEXT("Tab|0|0|0|0")},
			{TEXT("ACE.MeleeDecrease"), 0, TEXT("Insert|0|0|0|0")},
			{TEXT("ACE.MeleeIncrease"), 0, TEXT("PageUp|0|0|0|0")},
			{TEXT("ACE.MeleeLow"), 0, TEXT("Delete|0|0|0|0")},
			{TEXT("ACE.MeleeMedium"), 0, TEXT("End|0|0|0|0")},
			{TEXT("ACE.MeleeHigh"), 0, TEXT("PageDown|0|0|0|0")},
			{TEXT("ACE.MissileDecrease"), 0, TEXT("Insert|0|0|0|0")},
			{TEXT("ACE.MissileIncrease"), 0, TEXT("PageUp|0|0|0|0")},
			{TEXT("ACE.MissileLow"), 0, TEXT("Delete|0|0|0|0")},
			{TEXT("ACE.MissileMedium"), 0, TEXT("End|0|0|0|0")},
			{TEXT("ACE.MissileHigh"), 0, TEXT("PageDown|0|0|0|0")},
			{TEXT("LeftBracket"), 0, TEXT("LeftBracket|0|0|0|0")},
			{TEXT("RightBracket"), 0, TEXT("RightBracket|0|0|0|0")},
			{TEXT("F"), 0, TEXT("R|0|0|0|0")},
			{TEXT("ACE.Pickup"), 0, TEXT("F|0|0|0|0")},
			{TEXT("ACE.Examine"), 0, TEXT("E|0|1|0|0")},
			{TEXT("ACE.Chat"), 0, TEXT("Enter|0|0|0|0")},
			{TEXT("ACE.QuickShowUI"), 0, TEXT("LeftControl|0|0|0|0")},
			{TEXT("Escape"), 0, TEXT("Escape|0|0|0|0")},
			{TEXT("ACE.SelectionClosestPlayer"), 0, TEXT("Slash|0|0|0|0")},
			{TEXT("ACE.SelectionPreviousPlayer"), 0, TEXT("Comma|0|0|0|0")},
			{TEXT("ACE.SelectionNextPlayer"), 0, TEXT("Period|0|0|0|0")},
			{TEXT("ACE.SelectionClosestCompassItem"), 0, TEXT("BackSpace|0|0|0|0")},
			{TEXT("ACE.TogglePluginManager"), 0, TEXT("F1|1|1|0|0")},
			{TEXT("ACE.LOGOUT"), 0, TEXT("Escape|1|0|0|0")},
			{TEXT("ACE.CaptureScreenshot"), 0, TEXT("Multiply|0|0|0|0")},
			{TEXT("ACE.personal.Compass"), 0, TEXT("N|0|0|0|0")},
			{TEXT("ACE.personal.FindTarget"), 0, TEXT("F|0|1|0|0")},
			{TEXT("ACE.personal.HideUI"), 0, TEXT("X|0|0|1|0")},
			{TEXT("J"), 0, TEXT("H|0|0|0|0")},
			{TEXT("ACE.Laugh"), 0, TEXT("Y|0|0|0|0")},
			{TEXT("ACE.Cheer"), 0, TEXT("U|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot1"), 0, TEXT("One|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot2"), 0, TEXT("Two|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot3"), 0, TEXT("Three|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot4"), 0, TEXT("Four|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot5"), 0, TEXT("Five|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot6"), 0, TEXT("Six|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot7"), 0, TEXT("Seven|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot8"), 0, TEXT("Eight|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot9"), 0, TEXT("Nine|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot10"), 0, TEXT("Zero|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot11"), 0, TEXT("Hyphen|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot12"), 0, TEXT("Equals|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot13"), 0, TEXT("One|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot14"), 0, TEXT("Two|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot15"), 0, TEXT("Three|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot16"), 0, TEXT("Four|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot17"), 0, TEXT("Five|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot18"), 0, TEXT("Six|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot19"), 0, TEXT("Seven|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot20"), 0, TEXT("Eight|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot21"), 0, TEXT("Nine|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot22"), 0, TEXT("Zero|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot23"), 0, TEXT("Hyphen|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot24"), 0, TEXT("Equals|0|0|0|0|C")},
			{TEXT("ACE.personal.ShortcutBars.Slot25"), 0, TEXT("One|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot26"), 0, TEXT("Two|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot27"), 0, TEXT("Three|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot28"), 0, TEXT("Four|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot29"), 0, TEXT("Five|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot30"), 0, TEXT("Six|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot31"), 0, TEXT("Seven|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot32"), 0, TEXT("Eight|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot33"), 0, TEXT("Nine|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot34"), 0, TEXT("Zero|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot35"), 0, TEXT("Hyphen|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot36"), 0, TEXT("Equals|0|0|0|0|V")},
			{TEXT("ACE.personal.ShortcutBars.Slot37"), 0, TEXT("One|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot38"), 0, TEXT("Two|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot39"), 0, TEXT("Three|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot40"), 0, TEXT("Four|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot41"), 0, TEXT("Five|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot42"), 0, TEXT("Six|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot43"), 0, TEXT("Seven|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot44"), 0, TEXT("Eight|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot45"), 0, TEXT("Nine|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot46"), 0, TEXT("Zero|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot47"), 0, TEXT("Hyphen|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.Slot48"), 0, TEXT("Equals|0|0|1|0")},
			{TEXT("ACE.personal.ShortcutBars.NextPage"), 0, TEXT("ThumbMouseButton2|0|0|0|0")},
			{TEXT("ACE.personal.ShortcutBars.PreviousPage"), 0, TEXT("ThumbMouseButton|0|0|0|0")},
			{TEXT("ACE.Shortcut1"), 0, TEXT("F1|0|0|0|0")},
			{TEXT("ACE.Shortcut2"), 0, TEXT("F2|0|0|0|0")},
			{TEXT("ACE.Shortcut3"), 0, TEXT("F3|0|0|0|0")},
			{TEXT("ACE.Shortcut4"), 0, TEXT("F4|0|0|0|0")},
			{TEXT("ACE.Shortcut5"), 0, TEXT("F5|0|0|0|0")},
			{TEXT("ACE.Shortcut6"), 0, TEXT("F6|0|0|0|0")},
			{TEXT("ACE.Shortcut7"), 0, TEXT("F7|0|0|0|0")},
			{TEXT("ACE.Shortcut8"), 0, TEXT("F8|0|0|0|0")},
			{TEXT("ACE.Shortcut9"), 0, TEXT("F1|0|0|0|0|C")},
			{TEXT("ACE.Shortcut10"), 0, TEXT("F2|0|0|0|0|C")},
			{TEXT("ACE.Shortcut11"), 0, TEXT("F3|0|0|0|0|C")},
			{TEXT("ACE.Shortcut12"), 0, TEXT("F4|0|0|0|0|C")},
			{TEXT("ACE.Shortcut13"), 0, TEXT("F5|0|0|0|0|C")},
			{TEXT("ACE.Shortcut14"), 0, TEXT("F6|0|0|0|0|C")},
			{TEXT("ACE.Shortcut15"), 0, TEXT("F7|0|0|0|0|C")},
			{TEXT("ACE.Shortcut16"), 0, TEXT("F8|0|0|0|0|C")},
		};
		return List;
	}

	/** One slot as the key files write it: Key|Shift|Ctrl|Alt|Cmd[|held keys, comma separated]. */
	bool ParseDefaultSlot(const FString& Text, PersonalNewInterfaceKeys::FKeySet::FSlot& Slot)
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
}

TConstArrayView<FTabDefault> TabDefaults()
{
	// Decided by gvbz (2026-11-29), for the upgrades of older sets since 2026-12-16. Settings starts empty: the engine takes F11 in the
	// packaged client, and Escape opens Settings.
	static const FTabDefault List[] = {
		// 2026-11-30 (gvbz, audit): the other sections have no command any more (Community F3, Spells F5, Character F8, World F10 went with them).
		{TEXT("Backpack"), {FInputChord(EKeys::B), FInputChord(EKeys::F12)}},
	};
	return List;
}

TArray<FSlotDefault> SlotDefaults()
{
	// Decided by gvbz (2026-11-29), for the upgrades of older sets since 2026-12-16: the bottom row 1 to 9, 0, -, =; the second row with
	// Ctrl, the third with Shift, the fourth with Alt. The two page commands and Shortcut 1 to 18 have none.
	TArray<FSlotDefault> Out;
	for (int32 Place = 0; Place < PersonalUIShortcuts::Places; ++Place)
	{
		Out.Add({PersonalUIShortcutBars::SlotCommand(Place), PersonalUIShortcuts::DefaultChord(Place)});
	}
	return Out;
}

FKeySet DefaultSet()
{
	using FSlot = PersonalNewInterfaceKeys::FKeySet::FSlot;
	// Automation tests: the set before 2026-12-16 unless a test turns gvbz's defaults on (PersonalUIDefaultLayout::IsEnabled).
	if (!PersonalUIDefaultLayout::IsEnabled())
	{
		return UpgradeDefaultSet();
	}
	FKeySet Set;
	Set.KeymapFileName = FString();
	for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
	{
		Set.Bindings.Add(A.Key).SetNum(ACEInputBindings::BindingSlots);
	}
	for (const FDefaultKey& D : DefaultKeys())
	{
		TArray<FSlot>* Slots = Set.Bindings.Find(FKey(D.Command));
		FSlot Slot;
		if (Slots && D.Slot >= 0 && D.Slot < ACEInputBindings::BindingSlots && ParseDefaultSlot(D.Text, Slot) && !IsRemoved(FKey(D.Command)))
		{
			(*Slots)[D.Slot] = Slot;
		}
	}
	// Hide UI fixes (2026-12-08): his Show / Hide Interface is removed; its Alt+Z does nothing (not Strafe left's Z).
	BlockInterfaceKey(Set);
	return Set;
}

FKeySet UpgradeDefaultSet()
{
	using FSlot = PersonalNewInterfaceKeys::FKeySet::FSlot;
	FKeySet Set;
	Set.KeymapFileName = FString();
	for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
	{
		TArray<FSlot>& Slots = Set.Bindings.Add(A.Key);
		Slots.SetNum(ACEInputBindings::BindingSlots);
		// The removed commands, and retail's Shortcut 1 to 18 (the auxiliary bar's: no default key until gvbz defines the set).
		if (IsRemoved(A.Key) || PersonalUIShortcutBars::AuxCommandIndex(A.Key) != INDEX_NONE)
		{
			continue;
		}
		for (int32 S = 0; S < ACEInputBindings::BindingSlots && S < A.DefaultBindings.Num(); ++S)
		{
			Slots[S].Chord = A.DefaultBindings[S];
		}
	}
	auto Context = [](FKey Key)
	{
		for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
		{
			if (A.Key == Key)
			{
				return A.Context;
			}
		}
		return 0;
	};
	auto Put = [&Set, &Context](FKey Command, int32 Slot, const FInputChord& Chord)
	{
		const int32 C = Context(Command);
		if (Chord.Key.IsValid())
		{
			for (TPair<FKey, TArray<FSlot>>& Pair : Set.Bindings)
			{
				if (Context(Pair.Key) == C)
				{
					for (FSlot& S : Pair.Value)
					{
						if (S.ControllerModifiers.IsEmpty() && S.Chord == Chord)
						{
							S = FSlot();
						}
					}
				}
			}
		}
		TArray<FSlot>& Slots = Set.Bindings.FindOrAdd(Command);
		Slots.SetNum(ACEInputBindings::BindingSlots);
		Slots[Slot] = {Chord, {}};
	};
	for (const FTabDefault& D : TabDefaults())
	{
		for (int32 I = 0; I < D.Chords.Num() && I < 2; ++I)
		{
			Put(PersonalNewInterfaceKeys::ActionKey(D.Label), I, D.Chords[I]);
		}
	}
	// The Shortcut Bars' slots (2026-11-29): the Action Deck's row defaults; - and = leave Previous and Next Radar Object.
	for (const FSlotDefault& D : SlotDefaults())
	{
		Put(D.Command, SlotKey1, D.Chord);
	}
	for (const FKbOverride& O : KbOverrides())
	{
		Put(O.Command, SlotKey1, O.Key1);
		Put(O.Command, SlotKey2, O.Key2);
		Put(O.Command, SlotThird, FInputChord());
		Put(O.Command, SlotGamepad, O.Gamepad);
	}
	// Hide UI fixes (2026-12-08): his Show / Hide Interface is removed; its Alt+Z does nothing (not Strafe left's Z).
	BlockInterfaceKey(Set);
	return Set;
}
}
