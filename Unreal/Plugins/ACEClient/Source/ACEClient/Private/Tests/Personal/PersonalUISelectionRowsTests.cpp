#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalSelectionLog.h"

// New interface, fixes 2 (2026-11-28), item 2: the log row for a change of the selection. (The file's name does not contain the log's
// own name: the log leaves its own frames out of the row.)

namespace PersonalUISelectionRowsTests
{
	PersonalSelectionLog::FFrame Frame(const TCHAR* Function, const TCHAR* File, int32 Line = 1)
	{
		PersonalSelectionLog::FFrame F;
		F.Function = Function;
		F.File = File;
		F.Line = Line;
		return F;
	}

	/** A stack as the event sees it: the stack walk, the log, the delegate, the selection's path, then the caller's frames. */
	TArray<PersonalSelectionLog::FFrame> Stack(TArray<PersonalSelectionLog::FFrame> Callers)
	{
		TArray<PersonalSelectionLog::FFrame> All = {
			Frame(TEXT("FWindowsPlatformStackWalk::CaptureStackBackTrace"), TEXT("WindowsPlatformStackWalk.cpp")),
			Frame(TEXT("PersonalSelectionLogData::OnSelection"), TEXT("PersonalSelectionLog.cpp")),
			Frame(TEXT("TBaseStaticDelegateInstance<void __cdecl(FACESelectedObject const &)>::ExecuteIfSafe"), TEXT("DelegateInstancesImpl.h")),
			Frame(TEXT("TMulticastDelegateBase<FDefaultDelegateUserPolicy>::Broadcast"), TEXT("MulticastDelegateBase.h")),
			Frame(TEXT("FACESession::SetSelectedObjectInternal"), TEXT("ACESession.cpp"), 4591),
			Frame(TEXT("FACESession::SelectObject"), TEXT("ACESession.cpp"), 4666),
			Frame(TEXT("UACEClientSubsystem::SelectObject"), TEXT("ACEClientSubsystem.cpp"), 638)};
		All.Append(Callers);
		return All;
	}

	FString CallerOfStack(TArray<PersonalSelectionLog::FFrame> Callers)
	{
		return PersonalSelectionLog::CallerOf(PersonalSelectionLog::CallerFrames(Stack(MoveTemp(Callers))));
	}

	FACEWorldObject Creature(int32 Guid, const TCHAR* Name)
	{
		FACEWorldObject O;
		O.Guid = Guid;
		O.Name = Name;
		O.ItemType = ACEItemType::Creature;
		O.bHasPosition = true;
		return O;
	}
}

// The caller named from the frames, and the row's words.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISelectionRowsCallerTest, "ACE.Personal.UI.Fixes.SelectionCaller",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISelectionRowsCallerTest::RunTest(const FString& Parameters)
{
	using PersonalUISelectionRowsTests::Frame;
	using PersonalUISelectionRowsTests::CallerOfStack;
	const TArray<PersonalSelectionLog::FFrame> Click = PersonalSelectionLog::CallerFrames(PersonalUISelectionRowsTests::Stack({
		Frame(TEXT("AACEPlayerController::PollObjectClick"), TEXT("ACEPlayerController.cpp"), 8700),
		Frame(TEXT("AACEPlayerController::PlayerTick"), TEXT("ACEPlayerController.cpp"), 1200)}));
	TestEqual(TEXT("The path and the plumbing left out"), Click.Num(), 2);
	TestEqual(TEXT("The first frame is the caller's"), Click.Num() ? Click[0].Function : FString(), FString(TEXT("AACEPlayerController::PollObjectClick")));
	TestEqual(TEXT("World click"), PersonalSelectionLog::CallerOf(Click), FString(TEXT("world click")));
	TestEqual(TEXT("Target bar (its gem)"), CallerOfStack({Frame(TEXT("SPersonalUITargetToolbar::OnMouseButtonUp"), TEXT("PersonalUITargetToolbar.cpp"))}),
		FString(TEXT("target bar")));
	TestEqual(TEXT("Target bar's console command"), CallerOfStack({
		Frame(TEXT("PersonalUITargetBar::`anonymous namespace'::<lambda_1>::operator()"), TEXT("PersonalUITargetBar.cpp")),
		Frame(TEXT("TDelegate<void __cdecl(TArray<FString> const &,UWorld *)>::Execute"), TEXT("DelegateSignatureImpl.inl")),
		Frame(TEXT("FConsoleCommandWithWorldAndArgs::Execute"), TEXT("ConsoleManager.cpp")),
		Frame(TEXT("FConsoleManager::ProcessUserConsoleInput"), TEXT("ConsoleManager.cpp"))}), FString(TEXT("console (target bar)")));
	TestEqual(TEXT("Key (the retail keyboard actions)"), CallerOfStack({Frame(TEXT("UACEUIGameplayBinder::CycleKeyboardSelection"), TEXT("ACEUIGameplayBinder_KeyboardActions.cpp"))}),
		FString(TEXT("key")));
	TestEqual(TEXT("Key (the controller's nearest target)"), CallerOfStack({Frame(TEXT("AACEPlayerController::CycleNearbyTarget"), TEXT("ACEPlayerController.cpp"))}),
		FString(TEXT("key")));
	TestEqual(TEXT("Key (the controller's keys, inlined into its PlayerTick in the packaged client)"), CallerOfStack({
		Frame(TEXT("AACEPlayerController::PlayerTick"), TEXT("ACEPlayerController.cpp"), 1210), Frame(TEXT("APlayerController::TickActor"), TEXT(""))}),
		FString(TEXT("key")));
	TestEqual(TEXT("Server (an object gone)"), CallerOfStack({Frame(TEXT("FACESession::DeleteWorldObject"), TEXT("ACESession.cpp")),
		Frame(TEXT("FACESession::HandleGameMessage"), TEXT("ACESession.cpp"))}), FString(TEXT("server")));
	TestEqual(TEXT("Plugin"), CallerOfStack({Frame(TEXT("UACEPluginSubsystem::Execute"), TEXT("ACEPluginSubsystem.cpp"))}), FString(TEXT("plugin")));
	TestEqual(TEXT("Retail's auto-target"), CallerOfStack({Frame(TEXT("UACEUIGameplayBinder::TryAutoTargetOnCombatEnter"), TEXT("ACEUIGameplayBinder.cpp"))}),
		FString(TEXT("combat auto-target")));
	TestEqual(TEXT("Unknown"), CallerOfStack({Frame(TEXT("Foo::Bar"), TEXT("Foo.cpp"))}), FString(TEXT("other")));
	const FString Row = PersonalSelectionLog::Row(0x8000ABCD, TEXT("Drudge Skulker"), 0x80001234, TEXT("Cow"), TEXT("12:00:00.000 UTC, frame 7"), Click);
	TestEqual(TEXT("The row"), Row, FString(TEXT("Selection: 0x8000ABCD 'Drudge Skulker' -> 0x80001234 'Cow' by world click at 12:00:00.000 UTC, frame 7 ")
		TEXT("[AACEPlayerController::PollObjectClick ACEPlayerController.cpp:8700 < AACEPlayerController::PlayerTick ACEPlayerController.cpp:1200]")));
	TestTrue(TEXT("Nothing before or after: none"), PersonalSelectionLog::Row(0, FString(), 0x80001234, TEXT("Cow"), TEXT("t"), Click).StartsWith(TEXT("Selection: none -> 0x80001234 'Cow'")));
	return true;
}

// On a session: one row for each change, with the object before, the object after and the caller (this test, from the real call stack);
// none when the selection stays the same or the new interface is off; the selection itself the same with and without the log.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISelectionRowsLiveTest, "ACE.Personal.UI.Fixes.SelectionRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISelectionRowsLiveTest::RunTest(const FString& Parameters)
{
	const int32 PlayerGuid = 0x50000001, CowGuid = 0x8000A001, DrudgeGuid = 0x8000A002;
	const bool bWasActive = FPersonalNewInterface::IsActive();
	TArray<FString> Rows;
	auto MakeSession = [&]
	{
		TSharedPtr<FACESession> S = MakeShared<FACESession>();
		FPersonalNewInterface::SetInWorldForTests(*S, PlayerGuid);
		FPersonalNewInterface::AddWorldObjectForTests(*S, PersonalUISelectionRowsTests::Creature(CowGuid, TEXT("Cow")));
		FPersonalNewInterface::AddWorldObjectForTests(*S, PersonalUISelectionRowsTests::Creature(DrudgeGuid, TEXT("Drudge Skulker")));
		return S;
	};
	const TSharedPtr<FACESession> Logged = MakeSession();
	const TSharedPtr<FACESession> Plain = MakeSession();
	ON_SCOPE_EXIT
	{
		PersonalSelectionLog::Unbind();
		PersonalSelectionLog::SetRowSinkForTests(nullptr);
		FPersonalNewInterface::SetActive(bWasActive);
	};
	PersonalSelectionLog::SetRowSinkForTests([&Rows](const FString& Row) { Rows.Add(Row); });
	PersonalSelectionLog::Bind(Logged);
	FPersonalNewInterface::SetActive(true);
	// The same steps on both sessions; only the first is logged.
	auto Select = [&](int32 Guid)
	{
		Logged->SelectObject(Guid);
		Plain->SelectObject(Guid);
		PersonalSelectionLog::FlushForTests();
	};
	auto Same = [&](const TCHAR* What)
	{
		const FACESelectedObject& A = Logged->GetSelectedObject();
		const FACESelectedObject& B = Plain->GetSelectedObject();
		TestTrue(FString::Printf(TEXT("%s: the selection the same with and without the log"), What), A.Guid == B.Guid && A.Name == B.Name
			&& A.bValid == B.bValid && A.SelectionSerial == B.SelectionSerial && Logged->GetPreviousSelectedObjectGuid() == Plain->GetPreviousSelectedObjectGuid());
	};

	Select(CowGuid);
	if (TestEqual(TEXT("A change: one row"), Rows.Num(), 1))
	{
		TestTrue(TEXT("The row: nothing before, the Cow after"), Rows[0].StartsWith(TEXT("Selection: none -> 0x8000A001 'Cow' by test at ")));
		TestTrue(TEXT("The row: this test's frame"), Rows[0].Contains(TEXT("FPersonalUISelectionRowsLiveTest::RunTest")));
		TestFalse(TEXT("The row: no frame of the selection's path"), Rows[0].Contains(TEXT("SetSelectedObjectInternal")) || Rows[0].Contains(TEXT("FACESession::SelectObject")));
		AddInfo(FString::Printf(TEXT("Example row: %s"), *Rows[0]));
	}
	Same(TEXT("Cow"));
	Select(CowGuid);
	TestEqual(TEXT("The same object again: no row"), Rows.Num(), 1);
	Logged->OnSelectionChanged.Broadcast(Logged->GetSelectedObject());
	PersonalSelectionLog::FlushForTests();
	TestEqual(TEXT("A meter update of the same selection: no row"), Rows.Num(), 1);
	Same(TEXT("Cow again"));
	Select(DrudgeGuid);
	if (TestEqual(TEXT("Another object: one more row"), Rows.Num(), 2))
	{
		TestTrue(TEXT("The row: the Cow before, the Drudge after"), Rows[1].StartsWith(TEXT("Selection: 0x8000A001 'Cow' -> 0x8000A002 'Drudge Skulker' by test")));
	}
	Same(TEXT("Drudge"));
	Select(0);
	if (TestEqual(TEXT("Nothing selected: one more row"), Rows.Num(), 3))
	{
		TestTrue(TEXT("The row: the Drudge before, none after"), Rows[2].StartsWith(TEXT("Selection: 0x8000A002 'Drudge Skulker' -> none by test")));
	}
	Same(TEXT("None"));
	FPersonalNewInterface::SetActive(false);
	const int32 Written = PersonalSelectionLog::RowsWritten();
	Select(CowGuid);
	TestEqual(TEXT("The new interface off: no row"), Rows.Num(), 3);
	TestEqual(TEXT("The new interface off: nothing written to the log"), PersonalSelectionLog::RowsWritten(), Written);
	TestEqual(TEXT("The new interface off: the Cow still selected"), Logged->GetSelectedObject().Guid, CowGuid);
	Same(TEXT("Off"));
	FPersonalNewInterface::SetActive(true);
	Select(DrudgeGuid);
	if (TestEqual(TEXT("On again: a row"), Rows.Num(), 4))
	{
		TestTrue(TEXT("The row: the Cow (selected while off) before"), Rows[3].StartsWith(TEXT("Selection: 0x8000A001 'Cow' -> 0x8000A002 'Drudge Skulker' by test")));
	}
	Same(TEXT("On again"));
	return true;
}
#endif
