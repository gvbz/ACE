// The new interface's default key set: the one place to edit it (gvbz, at the end of the interface revamp).
//
// Until it is defined, the set is: every command keeps retail's default keys (ACEInputBindings::Actions(), its three key columns and
// its gamepad column), the removed commands have none, and the tab commands get the keys of TabDefaults below. A key put on a tab
// command leaves any other command of its context, as ACEInputBindings::Set does (B leaves Lie down).
//
// To change a key: add a line to KbOverrides (a command's id as ACEInputBindings names it, then its Key 1, Key 2 and Gamepad).
#include "Personal/UI/PersonalUIKeybinds.h"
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

	/** Changes to retail's defaults, applied after the tab commands. Only the entries below until gvbz defines the set. */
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
}

TConstArrayView<FTabDefault> TabDefaults()
{
	// Decided by gvbz (2026-11-29). Settings starts empty: the engine takes F11 in the packaged client, and Escape opens Settings.
	static const FTabDefault List[] = {
		// 2026-11-30 (gvbz, audit): the other sections have no command any more (Community F3, Spells F5, Character F8, World F10 went with them).
		{TEXT("Backpack"), {FInputChord(EKeys::B), FInputChord(EKeys::F12)}},
	};
	return List;
}

TArray<FSlotDefault> SlotDefaults()
{
	// Decided by gvbz (2026-11-29), until he defines the final set: the bottom row 1 to 9, 0, -, =; the second row with Ctrl, the third
	// with Shift, the fourth with Alt. The two page commands and Shortcut 1 to 18 have none.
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
