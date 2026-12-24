// Quick-show always has a key in AC++ (gvbz, 2026-12-22; PersonalNewInterfaceKeys::KeepQuickShowKey): a set with none in Key 1 to Key 3 gets
// Left Control in Key 1, from the poll and from every change on the Keybinds page, and its key is on no do-nothing list. The key states
// are built here.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIShortcutBars.h"

namespace PersonalQuickShowKeyTests
{
	using namespace PersonalNewInterfaceKeys;
	using FSlot = FKeySet::FSlot;

	const FInputChord LeftControl(EKeys::LeftControl);
	/** Left Control as it is pressed: the key with its own modifier down. */
	const FInputChord Pressed(EKeys::LeftControl, false, true, false, false);
	const FInputChord CtrlF(EKeys::F, false, true, false, false);

	/** A settings file of its own (never written), retail's default keys active. */
	struct FKeysFixture
	{
		FString Previous;
		FConfigFile File;
		PersonalUIKeybinds::FEnv Env;
		TArray<FString> Notices;

		explicit FKeysFixture(const TCHAR* Name)
		{
			Previous = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			ACEInputBindings::Reload();
			Env.Folder = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalQuickShowKey");
			IFileManager::Get().DeleteDirectory(*Env.Folder, false, true);
			Env.Notices = &Notices;
			PersonalUIKeybinds::SetEnvForTests(&Env);
			PersonalUIKeybinds::ResetForTests();
		}

		~FKeysFixture()
		{
			PersonalUIKeybinds::ResetForTests();
			PersonalUIKeybinds::SetEnvForTests(nullptr);
			if (ACEInputBindings::IsEditing())
			{
				ACEInputBindings::Cancel();
			}
			GGameUserSettingsIni = Previous;
			ACEInputBindings::Reload();
			FPersonalNewInterface::SetActive(false);
		}
	};

	FInputChord ChordOf(const FKeySet& Set, FKey Command, int32 Slot)
	{
		const TArray<FSlot>* Slots = Set.Bindings.Find(Command);
		return Slots && Slots->IsValidIndex(Slot) ? (*Slots)[Slot].Chord : FInputChord();
	}

	void Put(FKeySet& Set, FKey Command, int32 Slot, const FInputChord& Chord)
	{
		TArray<FSlot>& Slots = Set.Bindings.FindOrAdd(Command);
		Slots.SetNum(ACEInputBindings::BindingSlots);
		Slots[Slot] = {Chord, {}};
	}

	void ClearQuickShow(FKeySet& Set)
	{
		for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
		{
			Put(Set, QuickShowKey(), S, FInputChord());
		}
	}

	/** One of the game's own polls with AC++ on. */
	void PollOnce()
	{
		FPersonalNewInterface::SetActive(true);
		Poll(NewObject<APlayerController>());
	}

	/** A retail keymap whose UICommands mark Left Control as a key that does nothing. */
	const TCHAR* const Keymap = TEXT(R"KEYMAP(
"User Defined Keymap" [ 00000000-0000-0000-0000-000000000000 ]
Devices [ Keyboard [ GUID_SysKeyboard ] Mouse [ GUID_SysMouse ] ]
MetaKeys [ 1 [ 0 DIK_LSHIFT ] 2 [ 0 DIK_LCONTROL ] 3 [ 0 DIK_LMENU ] ]
Bindings [
MovementCommands [ MovementForward [ "" [ 0 DIK_W ] ] MovementBackup [ "" [ 0 DIK_S ] ] ]
UICommands [ USE [ "" [ 0 DIK_R ] ] DoNothing [ "" [ 0 DIK_LCONTROL ] ] DoNothing [ "" [ 0 DIK_F11 ] ] ]
]
)KEYMAP");

	bool Import(FAutomationTestBase& Test)
	{
		ACEInputBindings::BeginEdit();
		const ACEInputBindings::FImportResult Result = ACEInputBindings::ImportRetailKeymap(Keymap);
		Test.TestTrue(TEXT("the keymap imports: ") + Result.Error, Result.bSuccess);
		// Still being edited: the rule waits.
		Test.TestFalse(TEXT("nothing while the keys are edited"), KeepActiveQuickShowKey());
		ACEInputBindings::Commit();
		bool bAny = false;
		for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
		{
			bAny |= ACEInputBindings::Get(QuickShowKey(), S).Key.IsValid();
		}
		Test.TestFalse(TEXT("the import leaves Quick-show without a key (the state the rule is for)"), bAny);
		return Result.bSuccess;
	}

	bool IsBlocked(FKey Key)
	{
		return ACEInputBindings::GetBlockedBindings().ContainsByPredicate([Key](const ACEInputBindings::FBlockedBinding& B) { return B.Chord == FInputChord(Key); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalQuickShowKeySetTest, "ACE.Personal.NewInterface.QuickShowKey.Set",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalQuickShowKeySetTest::RunTest(const FString& Parameters)
{
	using namespace PersonalQuickShowKeyTests;
	FKeysFixture Fixture(TEXT("PersonalQuickShowKeySet.ini"));
	const FKey FindTarget = ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand), Jump = EKeys::SpaceBar;
	TestTrue(TEXT("on"), Swap(ESet::NewInterface));
	const FKeySet Start = ReadActive();
	TestTrue(TEXT("the default: Left Control on Quick-show, Ctrl+F on Find Target"), ChordOf(Start, QuickShowKey(), 0) == LeftControl && ChordOf(Start, FindTarget, 0) == CtrlF);
	PollOnce();
	TestEqual(TEXT("with its key: nothing changes"), ReadActive().Difference(Start), FString());

	// No key on the command; a gamepad key does not count and stays; another command holds plain Left Control.
	FKeySet Empty = Start;
	ClearQuickShow(Empty);
	for (TPair<FKey, TArray<FSlot>>& Pair : Empty.Bindings)
	{
		// The gamepad key used here is on no other command.
		for (FSlot& Slot : Pair.Value)
		{
			Slot = Slot.Chord == FInputChord(EKeys::Gamepad_LeftShoulder) ? FSlot() : Slot;
		}
	}
	Put(Empty, QuickShowKey(), PersonalUIKeybinds::SlotGamepad, FInputChord(EKeys::Gamepad_LeftShoulder));
	Put(Empty, Jump, 2, LeftControl);
	ApplyActive(Empty);
	TestEqual(TEXT("the state is active as built"), ReadActive().Difference(Empty), FString());
	PollOnce();
	FKeySet Expected = Empty;
	Put(Expected, QuickShowKey(), 0, LeftControl);
	Put(Expected, Jump, 2, FInputChord());
	TestEqual(TEXT("no key: Left Control on Key 1, off the other command, the rest and the chords with Ctrl as they were"), ReadActive().Difference(Expected), FString());
	FKeySet Stored;
	TestTrue(TEXT("stored as the new set"), Load(ESet::NewInterface, Stored));
	TestEqual(TEXT("the stored set is the active one"), Stored.Difference(Expected), FString());
	TestTrue(TEXT("Left Control shows the pinned windows"), ACEInputBindings::Matches(QuickShowKey(), Pressed));
	TestFalse(TEXT("a second time: nothing to do"), KeepActiveQuickShowKey());

	// Left Control on the do-nothing list with the command empty: only its entry goes.
	FKeySet Nothing = Start;
	ClearQuickShow(Nothing);
	Nothing.Blocked.Add({TEXT("UICommands"), LeftControl, 0});
	Nothing.Blocked.Add({TEXT("UICommands"), FInputChord(EKeys::F11), 0});
	ApplyActive(Nothing);
	TestTrue(TEXT("before: Left Control does nothing"), IsBlocked(EKeys::LeftControl) && !ACEInputBindings::Matches(QuickShowKey(), Pressed));
	PollOnce();
	TestTrue(TEXT("the do-nothing list: Left Control off it and on Quick-show, the other entry stays"), !IsBlocked(EKeys::LeftControl) && IsBlocked(EKeys::F11)
		&& ACEInputBindings::Get(QuickShowKey(), 0) == LeftControl && ACEInputBindings::Matches(QuickShowKey(), Pressed));

	// Another key in any of Key 1 to Key 3: the command and Left Control are left alone.
	for (int32 S = 0; S < PersonalUIKeybinds::SlotGamepad; ++S)
	{
		FKeySet Moved = Nothing;
		Put(Moved, QuickShowKey(), S, FInputChord(EKeys::F9));
		ApplyActive(Moved);
		PollOnce();
		TestEqual(FString::Printf(TEXT("another key in Key %d stays, Left Control is not added"), S + 1), ReadActive().Difference(Moved), FString());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalQuickShowKeyOtherGroupTest, "ACE.Personal.NewInterface.QuickShowKey.OtherGroup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalQuickShowKeyOtherGroupTest::RunTest(const FString& Parameters)
{
	using namespace PersonalQuickShowKeyTests;
	FKeysFixture Fixture(TEXT("PersonalQuickShowKeyOtherGroup.ini"));
	// Left Control and Ctrl+1 do nothing in QuickslotCommands, a group that is active with the command's own.
	const FInputChord Ctrl1(EKeys::One, false, true, false, false);
	auto Block = [&](FKeySet& Set)
	{
		Set.Blocked.Add({TEXT("QuickslotCommands"), LeftControl, ACEInputBindings::QuickslotContext});
		Set.Blocked.Add({TEXT("QuickslotCommands"), Ctrl1, ACEInputBindings::QuickslotContext});
	};
	FKeySet Retail = ReadActive();
	Block(Retail);
	ApplyActive(Retail);
	TestFalse(TEXT("AC++ off: the rule does nothing"), KeepActiveQuickShowKey());
	TestEqual(TEXT("AC++ off: the retail set unchanged"), ReadActive().Difference(Retail), FString());
	TestTrue(TEXT("on"), Swap(ESet::NewInterface));
	FKeySet Before = ReadActive();
	Before.Blocked.Reset();
	Block(Before);
	ApplyActive(Before);
	TestTrue(TEXT("before: the command has Left Control, and it does nothing"), ACEInputBindings::Get(QuickShowKey(), 0) == LeftControl && IsBlocked(EKeys::LeftControl)
		&& !ACEInputBindings::Matches(QuickShowKey(), Pressed));
	ACEInputBindings::BeginEdit();
	TestFalse(TEXT("nothing while the keys are edited"), KeepActiveQuickShowKey());
	ACEInputBindings::Cancel();
	PollOnce();
	FKeySet Expected = Before;
	Expected.Blocked.RemoveAll([](const ACEInputBindings::FBlockedBinding& B) { return B.Chord == LeftControl; });
	TestEqual(TEXT("only the entry for Left Control goes; Ctrl+1 still does nothing"), ReadActive().Difference(Expected), FString());
	TestTrue(TEXT("Ctrl+1 is still on the list"), ReadActive().Blocked.Num() == 1 && ReadActive().Blocked[0].Chord == Ctrl1);
	TestTrue(TEXT("Left Control shows the pinned windows"), ACEInputBindings::Matches(QuickShowKey(), Pressed));
	TestFalse(TEXT("a second time: nothing to do"), KeepActiveQuickShowKey());
	FKeySet Stored;
	TestTrue(TEXT("stored as the new set"), Load(ESet::NewInterface, Stored) && Stored == Expected);

	// No key at all, and Left Control on the other group's list: the key is given and is free.
	FKeySet Empty = Before;
	ClearQuickShow(Empty);
	ApplyActive(Empty);
	PollOnce();
	TestTrue(TEXT("no key: Left Control given and off the list"), ACEInputBindings::Matches(QuickShowKey(), Pressed) && !IsBlocked(EKeys::LeftControl));

	// The command on another key: Left Control stays on the list.
	FKeySet Moved = Before;
	Put(Moved, QuickShowKey(), 0, FInputChord(EKeys::F9));
	ApplyActive(Moved);
	PollOnce();
	TestEqual(TEXT("another key: Left Control's entry stays"), ReadActive().Difference(Moved), FString());
	TestTrue(TEXT("the retail set unchanged"), Load(ESet::Retail, Stored) && Stored == Retail);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalQuickShowKeyImportTest, "ACE.Personal.NewInterface.QuickShowKey.Import",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalQuickShowKeyImportTest::RunTest(const FString& Parameters)
{
	using namespace PersonalQuickShowKeyTests;
	{
		// Imported while AC++ is on.
		FKeysFixture Fixture(TEXT("PersonalQuickShowKeyImportOn.ini"));
		TestTrue(TEXT("on"), Swap(ESet::NewInterface));
		FKeySet Retail, RetailAfter;
		TestTrue(TEXT("a retail set is stored"), Load(ESet::Retail, Retail));
		if (!Import(*this))
		{
			return false;
		}
		PollOnce();
		TestTrue(TEXT("AC++ on: the next poll puts Left Control back"), ACEInputBindings::Get(QuickShowKey(), 0) == LeftControl && !IsBlocked(EKeys::LeftControl)
			&& ACEInputBindings::Matches(QuickShowKey(), Pressed));
		TestTrue(TEXT("AC++ on: the keymap's other keys stay"), ACEInputBindings::Get(EKeys::F, 0) == FInputChord(EKeys::R) && IsBlocked(EKeys::F11));
		TestTrue(TEXT("AC++ on: the retail set as it was"), Load(ESet::Retail, RetailAfter) && RetailAfter == Retail);
	}
	{
		// Imported while AC++ is off, then the switch to it.
		FKeysFixture Fixture(TEXT("PersonalQuickShowKeyImportOff.ini"));
		if (!Import(*this))
		{
			return false;
		}
		const FKeySet Retail = ReadActive();
		TestFalse(TEXT("AC++ off: the rule does nothing"), KeepActiveQuickShowKey());
		FPersonalNewInterface::SetActive(false);
		Poll(NewObject<APlayerController>());
		TestEqual(TEXT("AC++ off: the retail set unchanged"), ReadActive().Difference(Retail), FString());
		TestTrue(TEXT("switched on"), Swap(ESet::NewInterface));
		PollOnce();
		TestTrue(TEXT("after the switch: Left Control on Quick-show"), ACEInputBindings::Get(QuickShowKey(), 0) == LeftControl && !IsBlocked(EKeys::LeftControl)
			&& ACEInputBindings::Matches(QuickShowKey(), Pressed));
		FKeySet Stored;
		TestTrue(TEXT("the stored retail set unchanged"), Load(ESet::Retail, Stored) && Stored == Retail);
		TestTrue(TEXT("switched off"), Swap(ESet::Retail));
		TestEqual(TEXT("the retail set comes back as imported"), ReadActive().Difference(Retail), FString());
		// A stored new set without a key, as a player locked out before this rule has it.
		FKeySet Locked;
		Load(ESet::NewInterface, Locked);
		ClearQuickShow(Locked);
		Locked.Blocked.Add({TEXT("UICommands"), LeftControl, 0});
		Save(ESet::NewInterface, Locked);
		Swap(ESet::NewInterface);
		ACEInputBindings::Reload();
		PollOnce();
		TestTrue(TEXT("a set locked out before: Left Control back at the next start"), ACEInputBindings::Get(QuickShowKey(), 0) == LeftControl && !IsBlocked(EKeys::LeftControl));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalQuickShowKeyPageTest, "ACE.Personal.NewInterface.QuickShowKey.Page",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalQuickShowKeyPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalQuickShowKeyTests;
	using namespace PersonalUIKeybinds;
	FKeysFixture Fixture(TEXT("PersonalQuickShowKeyPage.ini"));
	const FKey Quick = QuickShowKey(), Jump = EKeys::SpaceBar;
	TestTrue(TEXT("on"), Swap(ESet::NewInterface));
	FKeySet Retail, RetailAfter;
	Load(ESet::Retail, Retail);
	FPersonalNewInterface::SetActive(true);
	AcquireLock();
	ON_SCOPE_EXIT { ReleaseLock(); };
	TestTrue(TEXT("the command is on the page"), FindCommand(Quick) != nullptr);
	ClearDraft(Quick, SlotKey1);
	TestTrue(TEXT("its last key cleared: Left Control shows at once, and is in effect"), DraftChord(Quick, SlotKey1) == LeftControl && ACEInputBindings::Get(Quick, 0) == LeftControl);
	TestTrue(TEXT("the lock is on again"), ACEInputBindings::IsEditing());
	SetDraft(Jump, SlotKey2, LeftControl);
	TestTrue(TEXT("Left Control on another command while it is Quick-show's only key: back on Quick-show"), DraftChord(Quick, SlotKey1) == LeftControl && !DraftChord(Jump, SlotKey2).Key.IsValid());
	SetDraft(Quick, SlotKey1, FInputChord(EKeys::F9));
	SetDraft(Jump, SlotKey2, LeftControl);
	TestTrue(TEXT("with another key on Quick-show, Left Control can go on another command"), DraftChord(Quick, SlotKey1) == FInputChord(EKeys::F9) && DraftChord(Jump, SlotKey2) == LeftControl);
	ClearDraft(Quick, SlotKey1);
	TestTrue(TEXT("that key cleared: Left Control comes back from the other command"), DraftChord(Quick, SlotKey1) == LeftControl && !DraftChord(Jump, SlotKey2).Key.IsValid());
	// A key file without a key for it, and with Left Control on its do-nothing list.
	const FString Path = KeyFileFolder() / TEXT("none.nikeys");
	FFileHelper::SaveStringToFile(FString(KeyFileHeader) + TEXT("\r\n") + Jump.ToString() + TEXT(".0=P|0|0|0|0\r\nBlocked=UICommands|LeftControl|0|0|0|0|0\r\n"), *Path);
	FString Error;
	TestTrue(TEXT("the file loads: ") + Error, LoadFile(Path, Error));
	TestTrue(TEXT("the file's key, and Left Control on Quick-show"), DraftChord(Jump, SlotKey1) == FInputChord(EKeys::P) && DraftChord(Quick, SlotKey1) == LeftControl
		&& !IsBlocked(EKeys::LeftControl));
	SetDraft(Quick, SlotKey1, FInputChord(EKeys::F9));
	PersonalUIKeybinds::Defaults(TEXT("test"));
	TestTrue(TEXT("Defaults: Left Control"), DraftChord(Quick, SlotKey1) == LeftControl);
	TestTrue(TEXT("the retail set untouched"), Load(ESet::Retail, RetailAfter) && RetailAfter == Retail);
	return true;
}
#endif
