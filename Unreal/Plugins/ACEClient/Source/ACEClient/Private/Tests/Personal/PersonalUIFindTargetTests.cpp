#if WITH_DEV_AUTOMATION_TESTS
// New interface, automation build 4 (2026-12-07): Third Eye held off, the detection, the Find Target window, the Compass's gems and
// red x, Remote Arrow.
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceSwitch.h"
#include "HAL/FileManager.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "ACEInputBindings.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIFindTargetAlerts.h"

// Step 3: Third Eye is off while the new interface is on and put back as it was when it goes off, as the Action Deck; remembered across a
// restart with the interface on. A missing Third Eye needs nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFindTargetThirdEyeTest, "ACE.Personal.UI.FindTarget.ThirdEyeHeld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFindTargetThirdEyeTest::RunTest(const FString& Parameters)
{
	const FString PreviousIni = GGameUserSettingsIni;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIFindTargetThirdEye.ini");
	FConfigFile File;
	File.NoSave = true;
	GConfig->SetFile(GGameUserSettingsIni, &File);
	ON_SCOPE_EXIT { GGameUserSettingsIni = PreviousIni; };
	struct FWorld
	{
		bool bEye = true;
		bool bDeck = true;
		bool bWaypoint = false;
		int32 EyeWrites = 0;
	};
	TSharedRef<FWorld> W = MakeShared<FWorld>();
	auto MakeActions = [W]
	{
		FPersonalNewInterfaceSwitch::FActions A;
		A.SwapKeys = [](bool) { return true; };
		A.IsWaypointEnabled = [W] { return W->bWaypoint; };
		A.SetWaypointEnabled = [W](bool b) { W->bWaypoint = b; };
		A.IsDeckEnabled = [W] { return W->bDeck; };
		A.SetDeckEnabled = [W](bool b) { W->bDeck = b; };
		A.IsThirdEyeEnabled = [W] { return W->bEye; };
		A.SetThirdEyeEnabled = [W](bool b) { W->bEye = b; ++W->EyeWrites; };
		A.IsElementVisible = [](const FString&) { return false; };
		A.SetElementVisible = [](const FString&, bool) {};
		A.SetLayer = [](bool) {};
		A.Notice = [](const FString&) {};
		return A;
	};
	const bool bWasActive = FPersonalNewInterface::IsActive();
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
	{
		FPersonalNewInterfaceSwitch Switch(MakeActions());
		Switch.Update(true, true, FString());
		TestTrue(TEXT("on: Third Eye turned off"), Switch.IsApplied() && !W->bEye);
		TestTrue(TEXT("on: its earlier state kept (on)"), Switch.GetThirdEyeBefore().Get(false));
		TestTrue(TEXT("on: the Action Deck off too, as before"), !W->bDeck);
		W->bEye = true;
		Switch.Update(true, true, FString());
		TestFalse(TEXT("on: turned on again in the Plugin Manager, off again at the next tick"), W->bEye);
		FPersonalNewInterfaceSwitch Restarted(MakeActions());
		Restarted.LoadStored();
		TestTrue(TEXT("restart: the earlier state remembered"), Restarted.GetThirdEyeBefore().Get(false));
		Switch.Update(false, true, FString());
		TestTrue(TEXT("off: Third Eye back on, as the player left it"), !Switch.IsApplied() && W->bEye);
		TestFalse(TEXT("off: nothing remembered"), Switch.GetThirdEyeBefore().IsSet());
	}
	{
		// Third Eye the player had off stays off, and nothing is written when the interface goes off.
		W->bEye = false;
		FPersonalNewInterfaceSwitch Switch(MakeActions());
		Switch.Update(true, true, FString());
		const int32 Writes = W->EyeWrites;
		Switch.Update(false, true, FString());
		TestTrue(TEXT("Third Eye that was off: still off after"), !W->bEye && W->EyeWrites == Writes);
	}
	{
		// No Third Eye at all: nothing to do.
		FPersonalNewInterfaceSwitch::FActions A = MakeActions();
		A.IsThirdEyeEnabled = nullptr;
		A.SetThirdEyeEnabled = nullptr;
		FPersonalNewInterfaceSwitch Switch(MoveTemp(A));
		Switch.Update(true, true, FString());
		Switch.Update(false, true, FString());
		TestTrue(TEXT("no Third Eye: the switch works"), !Switch.IsApplied());
	}
	return true;
}

namespace PersonalUIFindTargetTestsData
{
	using namespace PersonalUIFindTarget;

	FSeenObject Obj(int32 Guid, const TCHAR* Name, double Meters, bool bDead = false, int32 ClassId = 1)
	{
		FSeenObject O;
		O.Guid = Guid;
		O.Name = Name;
		O.Meters = Meters;
		O.bDead = bDead;
		O.ClassId = ClassId;
		O.Position.CellId = 0xA9B40001;
		O.Position.Location = FVector(84.0 + Meters, 12.0, 0.0);
		return O;
	}

	/** The hub in memory, a test world and the outputs; everything put back at the end. */
	struct FHubScope
	{
		TArray<FString> Out;
		double Now = 1000.0;
		FTestWorld World;

		FHubScope()
		{
			ResetForTests();
			SetNowForTests(Now);
			SetOutputForTests([this](const FString& What) { Out.Add(What); });
			SetWorldForTests(World);
		}
		~FHubScope()
		{
			SetWorldForTests({});
			SetOutputForTests(nullptr);
			SetNowForTests({});
			ResetForTests();
		}
		void Set(const TArray<FSeenObject>& Set)
		{
			World.Set = Set;
			SetWorldForTests(World);
		}
		void At(double Seconds)
		{
			Now = Seconds;
			SetNowForTests(Now);
		}
		TArray<FString> Take(const TCHAR* Prefix)
		{
			TArray<FString> Found = Out.FilterByPredicate([Prefix](const FString& S) { return S.StartsWith(Prefix); });
			Out.Reset();
			return Found;
		}
	};
}

// Step 4: the watch list: add, the same text twice, the two kinds, without case, on and off, remove, 128 names, 256 characters.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFindTargetListTest, "ACE.Personal.UI.FindTarget.WatchList",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFindTargetListTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFindTarget;
	TArray<FWatchName> L;
	TestTrue(TEXT("add Drudge (Contains)"), Add(L, TEXT("Drudge"), false));
	TestTrue(TEXT("a new name is on"), L.Last().bOn);
	TestEqual(TEXT("the same text and kind, other case: refused"), CanAdd(L, TEXT("drudge"), false), EAddRefusal::Duplicate);
	TestTrue(TEXT("the same text, the other kind: added"), Add(L, TEXT("DRUDGE"), true));
	TestEqual(TEXT("empty: refused"), CanAdd(L, TEXT("   "), false), EAddRefusal::Empty);
	TestEqual(TEXT("257 characters: refused"), CanAdd(L, FString::ChrN(257, TEXT('a')), false), EAddRefusal::TooLong);
	TestTrue(TEXT("256 characters: added"), Add(L, FString::ChrN(256, TEXT('a')), false));
	TestEqual(TEXT("the order the names were added in"), L[1].Text, FString(TEXT("DRUDGE")));
	FWatchName Exact{TEXT("Drudge Skulker"), true, true}, Part{TEXT("skulk"), false, true};
	TestTrue(TEXT("Exact: equal without case"), NameMatches(Exact, TEXT("drudge skulker")));
	TestFalse(TEXT("Exact: a longer name does not match"), NameMatches(Exact, TEXT("Drudge Skulker Chief")));
	TestTrue(TEXT("Contains: a part, without case"), NameMatches(Part, TEXT("Drudge Skulker")));
	TestFalse(TEXT("no regular expressions"), NameMatches(FWatchName{TEXT("Dr.dge"), false, true}, TEXT("Drudge")));
	TArray<FWatchName> Full;
	for (int32 I = 0; I < MaxNames; ++I)
	{
		Add(Full, FString::Printf(TEXT("Name %d"), I), false);
	}
	TestEqual(TEXT("128 names"), Full.Num(), MaxNames);
	TestEqual(TEXT("the 129th: refused"), CanAdd(Full, TEXT("Another"), false), EAddRefusal::Full);
	PersonalUIFindTargetTestsData::FHubScope Scope;
	TestTrue(TEXT("hub: added"), AddName(TEXT("Mosswart"), false, TEXT("test")));
	TestTrue(TEXT("hub: turned off"), SetNameOn(0, false, TEXT("test")) && !Names()[0].bOn);
	TestTrue(TEXT("hub: turned on"), SetNameOn(0, true, TEXT("test")) && Names()[0].bOn);
	TestTrue(TEXT("hub: removed"), RemoveName(0, TEXT("test")) && Names().Num() == 0);
	TestFalse(TEXT("hub: nothing to remove"), RemoveName(0, TEXT("test")));
	return true;
}

// Step 4: the detection: the range, dead, the character itself (not in the set), off, a name turned off, the order; new and the
// 30 seconds; a match kept per name until the list changes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFindTargetDetectionTest, "ACE.Personal.UI.FindTarget.Detection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFindTargetDetectionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFindTarget;
	using PersonalUIFindTargetTestsData::Obj;
	TArray<FWatchName> L;
	Add(L, TEXT("Drudge"), false);
	Add(L, TEXT("Tusker Guard"), true);
	FOptions O;
	FDetector D;
	TArray<FSeenObject> Set = {Obj(1, TEXT("Drudge Prowler"), 57.0), Obj(2, TEXT("Drudge Skulker"), 38.0), Obj(3, TEXT("Tusker Guard"), 226.0),
		Obj(4, TEXT("Tusker Guard Captain"), 20.0), Obj(5, TEXT("Drudge Slinker"), 10.0, true), Obj(6, TEXT("Mosswart"), 5.0)};
	FLook Look = D.Look(Set, L, 1, O, 100.0);
	TestEqual(TEXT("three targets (not the dead one, not the longer exact name, not an unwatched one)"), Look.Targets.Num(), 3);
	TestTrue(TEXT("nearest first"), Look.Targets.Num() == 3 && Look.Targets[0].Guid == 2 && Look.Targets[1].Guid == 1 && Look.Targets[2].Guid == 3);
	TestEqual(TEXT("all three new"), Look.New.Num(), 3);
	TestEqual(TEXT("distance text in whole meters"), MetersText(38.7), FString(TEXT("38 m")));
	Look = D.Look(Set, L, 1, O, 110.0);
	TestEqual(TEXT("a second look: none new"), Look.New.Num(), 0);
	const int32 Worked = D.MatchesWorkedOut();
	D.Look(Set, L, 1, O, 111.0);
	TestEqual(TEXT("the matches kept per name until the list changes"), D.MatchesWorkedOut(), Worked);
	O.RangeMeters = 50;
	Look = D.Look(Set, L, 1, O, 112.0);
	TestEqual(TEXT("Detection Range 50 m: only the one at 38 m"), Look.Targets.Num(), 1);
	O.RangeMeters = 240;
	// The target at 57 m leaves for 30 s and comes back: new again; back within 30 s: not new.
	TArray<FSeenObject> Without = Set;
	Without.RemoveAll([](const FSeenObject& S) { return S.Guid == 1; });
	D.Look(Without, L, 1, O, 113.0);
	Look = D.Look(Set, L, 1, O, 140.0);
	TestEqual(TEXT("back after 28 s: not new"), Look.New.Num(), 0);
	D.Look(Without, L, 1, O, 141.0);
	Look = D.Look(Set, L, 1, O, 171.5);
	TestTrue(TEXT("back after more than 30 s: new"), Look.New.ContainsByPredicate([](const FTarget& X) { return X.Guid == 1; }));
	TArray<FSeenObject> Renamed = Set;
	Renamed[1].Name = TEXT("Drudge Skulker Chief");
	Look = D.Look(Renamed, L, 1, O, 172.0);
	TestTrue(TEXT("a change of its name: new"), Look.New.Num() == 1 && Look.New[0].Guid == 2);
	Renamed[1].ClassId = 99;
	Look = D.Look(Renamed, L, 1, O, 173.0);
	TestTrue(TEXT("a change of its class: new"), Look.New.Num() == 1 && Look.New[0].Guid == 2);
	L[0].bOn = false;
	Look = D.Look(Set, L, 2, O, 174.0);
	TestEqual(TEXT("Drudge turned off: only the Tusker Guard"), Look.Targets.Num(), 1);
	O.bWatch = false;
	Look = D.Look(Set, L, 2, O, 175.0);
	TestEqual(TEXT("watching off: nothing"), Look.Targets.Num(), 0);
	// The hub: twice a second at most, the character is not in the set.
	PersonalUIFindTargetTestsData::FHubScope Scope;
	AddName(TEXT("Drudge"), false, TEXT("test"));
	Scope.Set(Set);
	Tick();
	const int32 After = TargetsSerial();
	TestEqual(TEXT("hub: two drudges"), LastLook().Targets.Num(), 2);
	Scope.At(1000.3);
	Scope.Set({Obj(7, TEXT("Drudge Lord"), 3.0)});
	Tick();
	TestEqual(TEXT("hub: no look within half a second"), TargetsSerial(), After);
	Scope.At(1000.6);
	Tick();
	TestTrue(TEXT("hub: the next look half a second later"), TargetsSerial() != After && LastLook().Targets.Num() == 1);
	return true;
}

// Step 7: the chat line for one, three and five targets; its window and the closed window; at most one line a second; one sound for a
// look; Test with Sound Alert off; the world marks' cap.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFindTargetAlertsTest, "ACE.Personal.UI.FindTarget.Alerts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFindTargetAlertsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFindTarget;
	using PersonalUIFindTargetTestsData::Obj;
	auto T = [](int32 Guid, const TCHAR* Name, double M) { FTarget X; X.Guid = Guid; X.Name = Name; X.Meters = M; return X; };
	TestEqual(TEXT("one"), ChatLine({T(1, TEXT("Drudge Skulker"), 38.2)}), FString(TEXT("Target Detected: Drudge Skulker (38 m)")));
	TestEqual(TEXT("three"), ChatLine({T(1, TEXT("A"), 1), T(2, TEXT("B"), 2), T(3, TEXT("C"), 3)}), FString(TEXT("Target Detected: A (1 m), B (2 m), C (3 m)")));
	TestEqual(TEXT("five"), ChatLine({T(1, TEXT("A"), 1), T(2, TEXT("B"), 2), T(3, TEXT("C"), 3), T(4, TEXT("D"), 4), T(5, TEXT("E"), 5)}),
		FString(TEXT("Target Detected: A (1 m), B (2 m), C (3 m), +2 More")));
	TestEqual(TEXT("window 2 open: there"), ChatTarget(EChat::Window2, [](int32 W) { return W == 2; }), EChat::Window2);
	TestEqual(TEXT("window 2 closed: the main chat"), ChatTarget(EChat::Window2, [](int32) { return false; }), EChat::Main);
	PersonalUIFindTargetTestsData::FHubScope Scope;
	AddName(TEXT("Drudge"), false, TEXT("test"));
	SetChatWindow(EChat::Window2, TEXT("test"));
	Scope.World.OpenChatWindows = {2};
	Scope.Set({Obj(1, TEXT("Drudge Skulker"), 38.0), Obj(2, TEXT("Drudge Prowler"), 12.0)});
	Tick();
	TArray<FString> Chat = Scope.Take(TEXT("chat"));
	TestEqual(TEXT("one line for both, nearest first, in window 2"), Chat.Num() == 1 ? Chat[0] : FString(), FString(TEXT("chat 2 Target Detected: Drudge Prowler (12 m), Drudge Skulker (38 m)")));
	Scope.At(1000.6);
	Scope.World.OpenChatWindows.Reset();
	Scope.Set({Obj(1, TEXT("Drudge Skulker"), 38.0), Obj(2, TEXT("Drudge Prowler"), 12.0), Obj(3, TEXT("Drudge Lord"), 50.0)});
	Tick();
	TestEqual(TEXT("a line within the second waits"), Scope.Take(TEXT("chat")).Num(), 0);
	Scope.At(1001.1);
	Tick();
	Chat = Scope.Take(TEXT("chat"));
	TestEqual(TEXT("the next second: window 2 closed, the main chat"), Chat.Num() == 1 ? Chat[0] : FString(), FString(TEXT("chat 0 Target Detected: Drudge Lord (50 m)")));
	// The sound: one for a look with new targets, none without; Test with Sound Alert off.
	SetSound(true, TEXT("test"));
	Scope.At(1002.0);
	Scope.Set({Obj(4, TEXT("Drudge A"), 1.0), Obj(5, TEXT("Drudge B"), 2.0), Obj(6, TEXT("Drudge C"), 3.0)});
	Tick();
	TestEqual(TEXT("three new in one look: one sound"), Scope.Take(TEXT("sound")).Num(), 1);
	Scope.At(1002.6);
	Tick();
	TestEqual(TEXT("no new: no sound"), Scope.Take(TEXT("sound")).Num(), 0);
	SetSound(false, TEXT("test"));
	TestSound(TEXT("test"));
	TestEqual(TEXT("Test with Sound Alert off: one sound at 70%"), Scope.Take(TEXT("sound")), TArray<FString>{TEXT("sound default 70")});
	// The world marks: the nearest 16 while the option is on.
	TArray<FSeenObject> Many;
	for (int32 I = 0; I < 20; ++I)
	{
		Many.Add(Obj(100 + I, TEXT("Drudge"), 10.0 + I));
	}
	SetMarkWorld(true, TEXT("test"));
	Scope.Set(Many);
	Scope.At(1003.5);
	Tick();
	TArray<FString> Marks = Scope.Take(TEXT("marks"));
	TestEqual(TEXT("Mark Targets in the World: the nearest 16"), Marks.Num() ? Marks.Last() : FString(), FString(TEXT("marks 16")));
	SetWatch(false, TEXT("test"));
	TestEqual(TEXT("watching off: the list empty"), LastLook().Targets.Num(), 0);
	Scope.Set({Obj(200, TEXT("Drudge New"), 1.0)});
	Scope.At(1010.0);
	Tick();
	TestEqual(TEXT("watching off: no alert"), Scope.Take(TEXT("chat")).Num() + Scope.Take(TEXT("sound")).Num(), 0);
	return true;
}

// Steps 4 and 7: the watch list and every option kept across a save and a load, per character; a character with none starts empty with
// the first values.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFindTargetKeptTest, "ACE.Personal.UI.FindTarget.Kept",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFindTargetKeptTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFindTarget;
	const FString HudPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIFindTargetKept.hud.json");
	IFileManager::Get().Delete(*HudPath, false, true, true);
	PersonalUIHud::SetSavePathForTests(HudPath);
	ON_SCOPE_EXIT
	{
		PersonalUIHud::SetCharacterForTests(FString());
		PersonalUIHud::SetSavePathForTests(FString());
		IFileManager::Get().Delete(*HudPath, false, true, true);
		ResetForTests();
	};
	PersonalUIHud::ReloadForTests();
	PersonalUIHud::SetCharacterForTests(TEXT("test/first"));
	ReloadState();
	const FOptions First = Options();
	TestTrue(TEXT("first values: Watch for Targets on, Mark off, 240 m, Chat Alert on to Main Chat, Sound off, 70%"), First.bWatch && !First.bMarkWorld
		&& First.RangeMeters == 240 && First.bChat && First.Chat == EChat::Main && !First.bSound && First.VolumePercent == 70 && First.IsDefaultSound());
	TestEqual(TEXT("the list starts empty"), Names().Num(), 0);
	AddName(TEXT("Drudge"), false, TEXT("test"));
	AddName(TEXT("Tusker Guard"), true, TEXT("test"));
	SetNameOn(1, false, TEXT("test"));
	SetWatch(false, TEXT("test"));
	SetMarkWorld(true, TEXT("test"));
	SetRange(123, TEXT("test"));
	SetChat(false, TEXT("test"));
	SetChatWindow(EChat::Window3, TEXT("test"));
	SetSound(true, TEXT("test"));
	SetVolume(42, TEXT("test"));
	SetSoundFile(TEXT("C:/x/find_target-abc.wav"), TEXT("bell.wav"), TEXT("test"));
	PersonalUIHud::SetCharacterForTests(TEXT("test/second"));
	TestEqual(TEXT("another character: its own, empty list"), Names().Num(), 0);
	AddName(TEXT("Mosswart"), false, TEXT("test"));
	PersonalUIHud::ReloadForTests();
	PersonalUIHud::SetCharacterForTests(TEXT("test/first"));
	ReloadState();
	TestTrue(TEXT("read back: the names in order with their kinds and states"), Names().Num() == 2 && Names()[0].Text == TEXT("Drudge") && !Names()[0].bExact && Names()[0].bOn
		&& Names()[1].Text == TEXT("Tusker Guard") && Names()[1].bExact && !Names()[1].bOn);
	const FOptions& O = Options();
	TestTrue(TEXT("read back: every option"), !O.bWatch && O.bMarkWorld && O.RangeMeters == 125 && !O.bChat && O.Chat == EChat::Window3 && O.bSound && O.VolumePercent == 40
		&& O.SoundFile == TEXT("C:/x/find_target-abc.wav") && O.SoundLabel() == TEXT("bell.wav"));
	PersonalUIHud::SetCharacterForTests(TEXT("test/second"));
	TestTrue(TEXT("the second character's own list"), Names().Num() == 1 && Names()[0].Text == TEXT("Mosswart"));
	UseDefaultSound(TEXT("test"));
	TestEqual(TEXT("Use Default: Default Chime"), Options().SoundLabel(), FString(TEXT("Default Chime")));
	return true;
}

namespace PersonalUIFindTargetTestsData
{
	/** The desk drawn by the test (its own windows' file), the new interface on, the hub in memory with a test world. */
	struct FWindowScope : FHubScope
	{
		FString WindowsPath;
		bool bWasActive = false;

		FWindowScope()
		{
			PersonalUIWindows::CloseAll();
			WindowsPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIFindTargetWindow.windows.json");
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIWindows::SetSavePathForTests(WindowsPath);
			bWasActive = FPersonalNewInterface::IsActive();
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
			PersonalUIWindows::Desk().SetScreen(FIntPoint(1600, 1200), 100);
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIFindTargetWindow::ResetForTests();
			PersonalUIMapDestination::ResetForTests();
		}
		~FWindowScope()
		{
			PersonalUIFindTargetWindow::ResetForTests();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
			FPersonalNewInterface::SetActive(bWasActive);
			PersonalUIMapDestination::ResetForTests();
		}
		TSharedPtr<SPersonalUIFindTargetWindow> Window()
		{
			const TSharedPtr<SPersonalUIFindTargetWindow> W = PersonalUIFindTargetWindow::Content();
			if (W)
			{
				W->Tick(FGeometry(), 0.0, 0.f);
			}
			return W;
		}
	};
}

// Steps 5 and 6: the window opens and closes (its key command's action), 460 by 476 at 100% (plan 46, item 23), the three tabs, Escape, the place kept, the
// tab it opens on; the rows' clicks and Set as Destination; the filter; each button's not available cases.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFindTargetWindowTest, "ACE.Personal.UI.FindTarget.Window",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFindTargetWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFindTarget;
	using namespace PersonalUIFindTargetWindow;
	using PersonalUIFindTargetTestsData::Obj;
	PersonalUIFindTargetTestsData::FWindowScope Scope;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	Toggle(TEXT("test"));
	TestTrue(TEXT("Toggle opens it"), IsOpen());
	TestEqual(TEXT("460 by 476 outside at 100% (plan 46, item 23; was 612 by 444)"), D.Rect(WindowId).Size(), FIntPoint(460, 476));
	// Plan 55: Nearby is the first tab and the one shown when it opens.
	TestEqual(TEXT("it opens on Nearby"), Tab(), ETab::Nearby);
	const FPersonalUIWindowSpec* S = D.FindSpec(WindowId);
	TestTrue(TEXT("not sizable, snaps, no Pin, kept per computer (not its owner's), in the Escape order"), S && S->Resize == EPersonalUIResize::None && S->bSnaps && !S->bPin && !S->bOwnSave && !S->bHud && !S->bNoEscape);
	TSharedPtr<SPersonalUIFindTargetWindow> W = Scope.Window();
	if (!TestTrue(TEXT("its content"), W.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("the tab row and Close"), W->GetTabRow().IsValid() && W->GetCloseButton().IsValid());
	TestTrue(TEXT("Filter by Name as its placeholder"), W->GetFilterInput().IsValid() && W->GetPlaced().Contains(TEXT("input Filter by Name")));
	// The place kept, the tab it last showed.
	D.MoveTo(WindowId, FIntPoint(123, 234));
	W->ShowTab(ETab::WatchList, TEXT("test"));
	Toggle(TEXT("test"));
	TestFalse(TEXT("Toggle closes it"), IsOpen());
	Open(TEXT("test"));
	TestEqual(TEXT("the place kept"), D.Rect(WindowId).Min, FIntPoint(123, 234));
	TestEqual(TEXT("it opens on Nearby again, whatever tab it last showed (plan 55)"), Tab(), ETab::Nearby);
	TestTrue(TEXT("Escape closes it"), FPersonalNewInterface::HandleEscape(false) && !IsOpen());
	Open(TEXT("test"));
	W = Scope.Window();
	W->ShowTab(ETab::Detected, TEXT("test"));
	// Detected: rows nearest first, the filter, the clicks.
	AddName(TEXT("Drudge"), false, TEXT("test"));
	Scope.Set({Obj(1, TEXT("Drudge Prowler"), 57.0), Obj(2, TEXT("Drudge Skulker"), 38.4), Obj(3, TEXT("Mosswart"), 10.0)});
	LookNow(TEXT("test"));
	W = Scope.Window();
	TestEqual(TEXT("the rows, nearest first, distances in whole meters"), W->DetectedTexts(), TArray<FString>{TEXT("Drudge Skulker 38 m"), TEXT("Drudge Prowler 57 m")});
	const int32 Builds = W->DetectedBuilds();
	LookNow(TEXT("test"));
	Scope.Window();
	TestEqual(TEXT("the same targets: the rows not built again"), W->DetectedBuilds(), Builds);
	W->SetFilter(TEXT("prowl"));
	Scope.Window();
	TestEqual(TEXT("the filter, without case"), W->DetectedTexts(), TArray<FString>{TEXT("Drudge Prowler 57 m")});
	W->SetFilter(FString());
	Scope.Window();
	Scope.Out.Reset();
	W->ClickRow(1);
	TestTrue(TEXT("a left click selects the row and the object in the world"), W->GetSelectedGuid() == 1 && Scope.Out.Contains(TEXT("select 1")));
	// Long check fixes (plan 46): a left click also sets the destination; a right click opens no menu.
	W->RightClickRow(0, FVector2D(300.0, 300.0));
	TestTrue(TEXT("a right click: no menu, nothing selected"), W->GetSelectedGuid() == 1 && !W->IsMenuOpen());
	W->ClickRow(0);
	TestTrue(TEXT("a left click: selected in the world and set as the destination"), W->GetSelectedGuid() == 2 && Scope.Out.Contains(TEXT("select 2")) && PersonalUIMapDestination::Has());
	FACEPosition At = Obj(2, TEXT(""), 38.4).Position;
	TestTrue(TEXT("the destination is the object's place now"), PersonalUIMapDestination::Has() && PersonalUIMapDestination::Get().Coordinates.Equals(ACEWaypoint::Coordinates(At), 1e-9));
	Scope.Set({Obj(1, TEXT("Drudge Prowler"), 57.0), Obj(2, TEXT("Drudge Skulker"), 80.0)});
	TestTrue(TEXT("it does not follow the object"), PersonalUIMapDestination::Get().Coordinates.Equals(ACEWaypoint::Coordinates(At), 1e-9));
	// Watch List: the buttons' not available cases.
	W->ShowTab(ETab::WatchList, TEXT("test"));
	W->SetNameText(FString());
	TestFalse(TEXT("Add Name: not with an empty input"), W->CanAddName());
	W->SetNameText(TEXT("drudge"));
	TestFalse(TEXT("Add Name: not with a text already in the list with that kind"), W->CanAddName());
	W->SetExact(true);
	TestTrue(TEXT("Add Name: the other kind"), W->CanAddName());
	TestTrue(TEXT("Add Name adds it and empties the input"), W->AddName(TEXT("test")) && W->GetNameText().IsEmpty() && Names().Num() == 2 && Names()[1].bExact);
	Scope.World.Selected = 0;
	Scope.Set(Scope.World.Set);
	TestFalse(TEXT("Add Selected Target: not with nothing selected"), W->CanAddSelected());
	Scope.World.Selected = 2;
	Scope.Set(Scope.World.Set);
	TestTrue(TEXT("Add Selected Target with an object selected"), W->CanAddSelected() && W->AddSelected(TEXT("test")) && Names().Last().Text == TEXT("Drudge Skulker") && Names().Last().bExact);
	TestFalse(TEXT("Add Selected Target: not when it is in the list"), W->CanAddSelected());
	W->SelectName(INDEX_NONE);
	TestFalse(TEXT("Remove: not with no row selected"), W->CanRemove());
	Scope.Window();
	TestEqual(TEXT("the rows: check box, name, kind"), W->WatchTexts(), TArray<FString>{TEXT("[x] Drudge Contains"), TEXT("[x] drudge Exact"), TEXT("[x] Drudge Skulker Exact")});
	TestEqual(TEXT("one check box per row"), W->GetWatchChecks().Num(), 3);
	SetNameOn(0, false, TEXT("test"));
	Scope.Window();
	TestFalse(TEXT("a name that is off: its row drawn dimmed"), W->GetWatchRows()[0]->IsAvailable());
	W->SelectName(1);
	TestTrue(TEXT("Remove removes the selected row"), W->CanRemove() && W->RemoveSelected(TEXT("test")) && Names().Num() == 2);
	while (Names().Num() < MaxNames)
	{
		AddName(FString::Printf(TEXT("Filler %d"), Names().Num()), false, TEXT("test"));
	}
	W->SetNameText(TEXT("Another"));
	TestFalse(TEXT("Add Name: not with a full list"), W->CanAddName());
	// Options: the pieces, and no help text.
	TestTrue(TEXT("Options: its check boxes, sliders, list box and buttons"), W->GetCheck(TEXT("Watch for Targets")) && W->GetCheck(TEXT("Mark Targets in the World")) && W->GetCheck(TEXT("Chat Alert"))
		&& W->GetCheck(TEXT("Sound Alert")) && W->GetSlider(TEXT("Detection Range")) && W->GetSlider(TEXT("Alert Volume")) && W->GetChatSelect() && W->GetButton(TEXT("Choose Sound..."))
		&& W->GetButton(TEXT("Use Default")) && W->GetButton(TEXT("Test")));
	TestEqual(TEXT("the list box's rows"), W->GetChatSelect()->GetOptions(), TArray<FString>{TEXT("Main Chat"), TEXT("Chat Window 1"), TEXT("Chat Window 2"), TEXT("Chat Window 3"), TEXT("Chat Window 4")});
	W->ShowTab(ETab::Options, TEXT("test"));
	W->SlatePrepass(1.f);
	TestFalse(TEXT("Use Default: not while the default is in use"), W->GetButton(TEXT("Use Default"))->IsEnabled());
	for (const TPair<FString, FIntRect>& P : W->GetPlaced())
	{
		TestFalse(FString::Printf(TEXT("no help text: '%s'"), *P.Key), P.Key.Contains(TEXT("hint")) || P.Key.Contains(TEXT("help")) || P.Key.Contains(TEXT("empty")));
	}
	// Choose Sound...: a refused file changes nothing; a good one is taken.
	PersonalUIFindTargetAlerts::SetDialogForTests(FPaths::ProjectSavedDir() / TEXT("Automation/NotASound.txt"));
	PersonalUIFindTargetAlerts::ChooseSound([](const FString& File, const FString& Name) { SetSoundFile(File, Name, TEXT("test")); });
	TestTrue(TEXT("a refused file changes nothing"), Options().IsDefaultSound());
	PersonalUIFindTargetAlerts::SetDialogForTests(PersonalUIFindTargetAlerts::DefaultSoundPath());
	PersonalUIFindTargetAlerts::ChooseSound([](const FString& File, const FString& Name) { SetSoundFile(File, Name, TEXT("test")); });
	W->SlatePrepass(1.f);
	TestTrue(TEXT("a file under the limits: its copy and name"), !Options().IsDefaultSound() && Options().SoundLabel() == TEXT("find_target.wav") && W->GetButton(TEXT("Use Default"))->IsEnabled());
	PersonalUIFindTargetAlerts::SetDialogForTests(TOptional<FString>());
	return true;
}

// Long check fixes (plan 46, item 23; FindTarget_Narrow_*.png): the window 460 by 476 outside at 100%, every size worked out from the
// content's edges (16 css px in from the frame) and the 12 css px gap at every step. Detected: the filter and the list across, one more row
// in view. Watch List: Exact Name ends at the right edge, Name 12 before it; the list across, ending 12 above the buttons; Add Name, Add
// Selected Target, Remove in a row from the left edge, 12 apart, each as wide as its text needs, ending 16 above the inside's end.
// Options: Mark Targets in the World under Watch for Targets (its box under the other box), the rows below 32 lower; Main Chat and Default
// Chime end at the right edge; Choose Sound..., Use Default, Test on one row, 12 apart, sharing the width. A saved size from before is
// not used.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFindTargetNarrowTest, "ACE.Personal.UI.FindTarget.Narrow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFindTargetNarrowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFindTarget;
	using namespace PersonalUIFindTargetWindow;
	PersonalUIFindTargetTestsData::FWindowScope Scope;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIWindows::CloseAll();
		PersonalUIScale::SetTestStep(Step);
		D.SetScreen(FIntPoint(PersonalUISizes::CssPx(1600.f, Step), PersonalUISizes::CssPx(1200.f, Step)), Step);
		auto Px = [Step](float Css) { return PersonalUISizes::CssPx(Css, Step); };
		Toggle(TEXT("test"));
		const TSharedPtr<SPersonalUIFindTargetWindow> W = Scope.Window();
		if (!TestTrue(At + TEXT("the window"), W.IsValid()))
		{
			return false;
		}
		const int32 Frame = PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step);
		const FIntPoint Inside(Px(InsideWidthCss), Px(InsideHeightCss));
		TestEqual(At + TEXT("the window's size: the inside (452 by 468 css px) and the thin frame"), D.Rect(WindowId).Size(), Inside + FIntPoint(2 * Frame, 2 * Frame));
		if (Step == 100)
		{
			TestEqual(At + TEXT("460 by 476 outside"), D.Rect(WindowId).Size(), FIntPoint(460, 476));
		}
		const TMap<FString, FIntRect>& P = W->GetPlaced();
		const int32 L = Px(16.f), R = Inside.X - Px(16.f), Gap = Px(12.f), Bottom = Inside.Y - Px(16.f);
		auto Has = [&P](const TCHAR* Key) { return P.Contains(Key); };
		if (!TestTrue(At + TEXT("the pieces"), Has(TEXT("input Filter by Name")) && Has(TEXT("detected list")) && Has(TEXT("input Name")) && Has(TEXT("check Exact Name"))
			&& Has(TEXT("watch list")) && Has(TEXT("button Add Name")) && Has(TEXT("button Add Selected Target")) && Has(TEXT("button Remove"))
			&& Has(TEXT("check Watch for Targets")) && Has(TEXT("check Mark Targets in the World")) && Has(TEXT("select Chat Alert")) && Has(TEXT("sound name"))
			&& Has(TEXT("button Choose Sound...")) && Has(TEXT("button Use Default")) && Has(TEXT("button Test"))))
		{
			return false;
		}
		auto Span = [](const FIntRect& Q) { return FString::Printf(TEXT("%d..%d, %d..%d"), Q.Min.X, Q.Max.X, Q.Min.Y, Q.Max.Y); };
		// Detected.
		const FIntRect Filter = P[TEXT("input Filter by Name")], DList = P[TEXT("detected list")];
		TestTrue(At + TEXT("Detected: the filter across the content (") + Span(Filter) + TEXT(")"), FMath::Abs(Filter.Min.X - L) <= 1 && FMath::Abs(Filter.Max.X - R) <= 1);
		TestTrue(At + TEXT("Detected: the list across, to 16 above the end (") + Span(DList) + TEXT(")"), FMath::Abs(DList.Min.X - L) <= 1 && FMath::Abs(DList.Max.X - R) <= 1 && FMath::Abs(DList.Max.Y - Bottom) <= 1);
		// The list was 324 css px high (436 less 96 and 16); now 356: one more whole row in view (11 at 100%).
		TestEqual(At + FString::Printf(TEXT("Detected: one more whole row in view (%d, before %d)"), DList.Height() / Px(32.f), Px(324.f) / Px(32.f)), DList.Height() / Px(32.f), Px(324.f) / Px(32.f) + 1);
		// Watch List.
		const FIntRect Name = P[TEXT("input Name")], Exact = P[TEXT("check Exact Name")], WList = P[TEXT("watch list")];
		const FIntRect Add = P[TEXT("button Add Name")], Sel = P[TEXT("button Add Selected Target")], Rem = P[TEXT("button Remove")];
		TestTrue(At + TEXT("Watch List: Exact Name ends at the right edge, Name from the left edge to 12 before it (") + Span(Name) + TEXT("; ") + Span(Exact) + TEXT(")"),
			Exact.Max.X == R && Name.Min.X == L && Exact.Min.X - Name.Max.X == Gap);
		TestTrue(At + TEXT("Watch List: Exact Name as wide as its label needs"), Exact.Width() == PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step)
			+ PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step) + PersonalUIFonts::WidthPx(TEXT("Exact Name"), PersonalUIFonts::Body(), Step) + 2);
		TestTrue(At + TEXT("Watch List: the list across, ending 12 above the buttons (") + Span(WList) + TEXT(")"), WList.Min.X == L && WList.Max.X == R && Add.Min.Y - WList.Max.Y == Gap);
		TestTrue(At + TEXT("Watch List: the buttons on one row, their bottom 16 above the inside's end"), Add.Min.Y == Sel.Min.Y && Sel.Min.Y == Rem.Min.Y && Add.Max.Y == Bottom);
		TestTrue(At + FString::Printf(TEXT("Watch List: the buttons from the left edge, 12 apart (%d, %d, %d wide)"), Add.Width(), Sel.Width(), Rem.Width()),
			Add.Min.X == L && Sel.Min.X - Add.Max.X == Gap && Rem.Min.X - Sel.Max.X == Gap && Rem.Max.X <= R);
		TestTrue(At + TEXT("Watch List: each button as wide as its text needs"), Add.Width() == SPersonalUIButton::WidthPx(FText::FromString(TEXT("Add Name")), false)
			&& Sel.Width() == SPersonalUIButton::WidthPx(FText::FromString(TEXT("Add Selected Target")), false) && Rem.Width() == SPersonalUIButton::WidthPx(FText::FromString(TEXT("Remove")), false));
		// Options.
		const FIntRect Watch = P[TEXT("check Watch for Targets")], Mark = P[TEXT("check Mark Targets in the World")], Chat = P[TEXT("select Chat Alert")], Sound = P[TEXT("sound name")];
		const FIntRect Choose = P[TEXT("button Choose Sound...")], Default = P[TEXT("button Use Default")], Test = P[TEXT("button Test")];
		TestTrue(At + TEXT("Options: Mark Targets in the World under Watch for Targets, its box under the other box, 32 lower"), Mark.Min.X == Watch.Min.X && FMath::Abs(Mark.Min.Y - Watch.Min.Y - Px(32.f)) <= 1);
		TestTrue(At + TEXT("Options: the rows below 32 css px lower (Detection Range's label at 160.5)"), P.Contains(TEXT("label Detection Range")) && FMath::Abs(P[TEXT("label Detection Range")].Min.Y - Px(160.5f)) <= 1);
		TestTrue(At + TEXT("Options: Main Chat ends at the right edge, as built 188 wide"), Chat.Max.X == R && Chat.Width() == Px(188.f));
		TestTrue(At + TEXT("Options: Default Chime ends at the right edge"), Sound.Max.X == R);
		TestTrue(At + FString::Printf(TEXT("Options: Choose Sound..., Use Default, Test on one row, 12 apart, sharing the width (%d, %d, %d)"), Choose.Width(), Default.Width(), Test.Width()),
			Choose.Min.Y == Default.Min.Y && Default.Min.Y == Test.Min.Y && Choose.Min.X == L && Default.Min.X - Choose.Max.X == Gap && Test.Min.X - Default.Max.X == Gap && Test.Max.X == R
			&& Choose.Width() == Default.Width() && FMath::Abs(Test.Width() - Choose.Width()) <= 2);
		TestTrue(At + TEXT("every piece inside the content"), [&] { for (const TPair<FString, FIntRect>& Q : P) { if (Q.Key != TEXT("tabs") && Q.Key != TEXT("close") && (Q.Value.Min.X < L - 1 || Q.Value.Max.X > R + 1 || Q.Value.Max.Y > Bottom + 1)) { AddInfo(Q.Key + TEXT(" ") + FString::Printf(TEXT("%d..%d, %d..%d"), Q.Value.Min.X, Q.Value.Max.X, Q.Value.Min.Y, Q.Value.Max.Y)); return false; } } return true; }());
		Toggle(TEXT("test"));
	}
	// A size saved from before (612 by 444): the new size is used.
	PersonalUIScale::SetTestStep(100);
	D.SetScreen(FIntPoint(1600, 1200), 100);
	FPersonalUIWindowSaved Old;
	Old.bHasSize = true;
	Old.InsideCss = FVector2D(604.0, 436.0);
	D.SetSaved(WindowId, &Old);
	Toggle(TEXT("test"));
	TestEqual(TEXT("a saved size from before (604 by 436 inside): not used, 460 by 476"), D.Rect(WindowId).Size(), FIntPoint(460, 476));
	Toggle(TEXT("test"));
	return true;
}

// Step 6: the key command Find Target in the group UI after Wiki Window, Ctrl+F in the new set's defaults and added once to a set from before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFindTargetKeyTest, "ACE.Personal.UI.FindTarget.Key",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFindTargetKeyTest::RunTest(const FString& Parameters)
{
	const FKey Command = ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand);
	const TArray<ACEInputBindings::FAction> Actions = PersonalNewInterfaceKeys::Actions();
	const int32 Wiki = Actions.IndexOfByPredicate([](const ACEInputBindings::FAction& A) { return A.Key == ACEInputBindings::Action(PersonalUIWiki::KeyCommand); });
	const int32 Find = Actions.IndexOfByPredicate([&Command](const ACEInputBindings::FAction& A) { return A.Key == Command; });
	TestTrue(TEXT("Find Target right after Wiki Window"), Wiki != INDEX_NONE && Find == Wiki + 1);
	TestTrue(TEXT("its name and its group"), Find != INDEX_NONE && FString(Actions[Find].Label) == TEXT("Find Target") && FString(Actions[Find].Page) == TEXT("UI"));
	const PersonalUIKeybinds::FKeySet Set = PersonalUIKeybinds::DefaultSet();
	const auto* Slots = Set.Bindings.Find(Command);
	const FInputChord CtrlF(EKeys::F, false, true, false, false);
	TestTrue(TEXT("the default key: Ctrl+F"), Slots && Slots->Num() > 0 && (*Slots)[0].Chord == CtrlF);
	const auto* Pickup = Set.Bindings.Find(ACEInputBindings::Action(TEXT("Pickup")));
	TestTrue(TEXT("Pick up selected object keeps plain F (Ctrl+F is the more specific chord)"), Pickup && Pickup->Num() > 0 && (*Pickup)[0].Chord == FInputChord(EKeys::F));
	// A set from before (version 4) gets Ctrl+F once.
	PersonalUIKeybinds::FKeySet Old = Set;
	Old.Bindings.Remove(Command);
	TArray<FString> Report;
	PersonalUIKeybinds::Upgrade(Old, &Report, 4);
	const auto* Added = Old.Bindings.Find(Command);
	TestTrue(TEXT("version 4 to 5: Ctrl+F added"), Added && (*Added)[0].Chord == CtrlF && Report.Contains(TEXT("added Ctrl+F on Find Target (Key 1)")));
	PersonalUIKeybinds::FKeySet Cleared = Set;
	(*Cleared.Bindings.Find(Command))[0] = {};
	PersonalUIKeybinds::Upgrade(Cleared, nullptr, 5);
	TestFalse(TEXT("a set at version 5: a key the player cleared stays cleared"), (*Cleared.Bindings.Find(Command))[0].Chord.Key.IsValid());
	return true;
}

#endif
