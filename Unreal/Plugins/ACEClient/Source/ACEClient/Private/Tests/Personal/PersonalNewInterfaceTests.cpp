#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIHide.h"
#include "Algo/Find.h"
#include "Components/ContentWidget.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "ImageUtils.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEInputBindings.h"
#include "ACERuntimeOptions.h"
#include "ACESession.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUILayoutResolver.h"
#include "UI/ACEUIResourceResolver.h"
#include "UI/ACEVideoSettingsWidget.h"
#include "Personal/PersonalOptionCheckBox.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalNewInterfaceSwitch.h"
#include "Personal/UI/PersonalNewInterfacePlugin.h"
#include "Misc/Guid.h"

namespace PersonalNewInterfaceTests
{
	/** The settings (options and key bindings) are read from a file of the test's own, never the developer's. */
	struct FSettingsFixture
	{
		FString Previous;
		FConfigFile File;
		explicit FSettingsFixture(const TCHAR* Name)
		{
			Previous = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			ACEInputBindings::Reload();
		}
		~FSettingsFixture()
		{
			if (ACEInputBindings::IsEditing())
			{
				ACEInputBindings::Cancel();
			}
			GGameUserSettingsIni = Previous;
			ACEInputBindings::Reload();
			FPersonalNewInterface::SetActive(false);
		}
	};

	/** A switch acting on test state instead of the client. */
	struct FFakeClient
	{
		bool bWaypoint = true;
		bool bLayer = false;
		TMap<FString, bool> Visible;
		TArray<FString> Notices;

		FPersonalNewInterfaceSwitch::FActions Actions()
		{
			FPersonalNewInterfaceSwitch::FActions A;
			A.SwapKeys = [](bool bNew) { return PersonalNewInterfaceKeys::Swap(bNew ? PersonalNewInterfaceKeys::ESet::NewInterface : PersonalNewInterfaceKeys::ESet::Retail); };
			A.IsWaypointEnabled = [this] { return bWaypoint; };
			A.SetWaypointEnabled = [this](bool b) { bWaypoint = b; };
			A.IsElementVisible = [this](const FString& Name) { return Visible.FindRef(Name); };
			A.SetElementVisible = [this](const FString& Name, bool b) { Visible.Add(Name, b); };
			A.SetLayer = [this](bool b) { bLayer = b; };
			A.Notice = [this](const FString& Text) { Notices.Add(Text); };
			return A;
		}
	};

	UWidget* FindLabel(UWidget* Widget)
	{
		if (Cast<UTextBlock>(Widget))
		{
			return Widget;
		}
		if (auto* Content = Cast<UContentWidget>(Widget))
		{
			return FindLabel(Content->GetContent());
		}
		return nullptr;
	}

	FString LabelText(UWidget* Widget)
	{
		const UTextBlock* Text = Cast<UTextBlock>(FindLabel(Widget));
		return Text ? Text->GetText().ToString() : FString();
	}
}

// The option row (label, default, section Interface at the end of the options window) and personal.NewInterface.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalNewInterfaceSettingsTest, "ACE.Personal.NewInterface.Settings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalNewInterfaceSettingsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalNewInterfaceTests;
	FSettingsFixture Settings(TEXT("NewInterfaceSettings.ini"));
	IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.NewInterface"));
	if (!TestNotNull(TEXT("personal.NewInterface exists"), Variable))
	{
		return false;
	}
	const int32 SavedVariable = Variable->GetInt();
	ON_SCOPE_EXIT { Variable->Set(SavedVariable, ECVF_SetByConsole); };

	TestEqual(TEXT("Off by default"), ACERuntimeOptions::Get(TEXT("PersonalNewInterface")), 0.f);
	const auto* Option = Algo::FindByPredicate(ACERuntimeOptions::Values, [](const ACERuntimeOptions::FOption& O) { return FCString::Strcmp(O.Key, TEXT("PersonalNewInterface")) == 0; });
	if (TestNotNull(TEXT("Option PersonalNewInterface"), Option))
	{
		TestEqual(TEXT("Option label"), FString(Option->Label), FString(TEXT("New Interface")));
	}

	// Console variable: -1 follows the option, 0 off, 1 on.
	Variable->Set(-1, ECVF_SetByConsole);
	TestFalse(TEXT("-1 follows the option (off)"), UPersonalNewInterfaceSubsystem::IsWanted());
	ACERuntimeOptions::Set(TEXT("PersonalNewInterface"), 1.f);
	TestTrue(TEXT("-1 follows the option (on)"), UPersonalNewInterfaceSubsystem::IsWanted());
	Variable->Set(0, ECVF_SetByConsole);
	TestFalse(TEXT("0 is off whatever the option"), UPersonalNewInterfaceSubsystem::IsWanted());
	ACERuntimeOptions::Set(TEXT("PersonalNewInterface"), 0.f);
	Variable->Set(1, ECVF_SetByConsole);
	TestTrue(TEXT("1 is on whatever the option"), UPersonalNewInterfaceSubsystem::IsWanted());
	Variable->Set(-1, ECVF_SetByConsole);

	// The Shortcut Bars (2026-11-29): the New Interface row left retail's Config page; the plugin entry New Interface is its switch now.
	auto* GI = NewObject<UGameInstance>(GEngine);
	auto* Resources = NewObject<UACEUIResourceResolver>();
	Resources->Initialize(nullptr);
	auto* Canvas = NewObject<UACEUICanvasWidget>();
	Canvas->Initialize();
	Canvas->SetResourceResolver(Resources);
	auto* Options = NewObject<UACEVideoSettingsWidget>(Canvas);
	Options->Initialize();
	const TSharedRef<SWidget> OptionsSlate = Options->TakeWidget();
	TestNull(TEXT("No New Interface row on the retail Config page"), Options->WidgetTree->FindWidget(TEXT("PersonalNewInterface")));
	TestNull(TEXT("No Interface Scale row"), Options->WidgetTree->FindWidget(TEXT("PersonalInterfaceScale")));
	TestNull(TEXT("No Health Bars Above Mobs row"), Options->WidgetTree->FindWidget(TEXT("HealthBarsAboveMobs")));
	(void)GI;
	return true;
}

// The two key actions (no Books since stage D1; 2026-11-30: of the sections only Backpack has one), and a retail keymap export with one
// of them bound.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalNewInterfaceKeysTest, "ACE.Personal.NewInterface.Keys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalNewInterfaceKeysTest::RunTest(const FString& Parameters)
{
	using namespace PersonalNewInterfaceTests;
	FSettingsFixture Settings(TEXT("NewInterfaceKeys.ini"));
	const TCHAR* Expected[] = {TEXT("Backpack"), TEXT("Compass")};
	// 2026-11-30 (gvbz, audit): the other six sections have no command.
	for (const TCHAR* Gone : {TEXT("Community"), TEXT("Spells"), TEXT("Character"), TEXT("Quests"), TEXT("World"), TEXT("Settings")})
	{
		const FKey Id = ACEInputBindings::Action(*(FString(TEXT("personal.")) + Gone));
		TestNull(FString::Printf(TEXT("No action personal.%s"), Gone), ACEInputBindings::Actions().FindByPredicate([&](const ACEInputBindings::FAction& A) { return A.Key == Id; }));
	}
	for (const TCHAR* Label : Expected)
	{
		const FKey Id = ACEInputBindings::Action(*(FString(TEXT("personal.")) + Label));
		const auto* Action = ACEInputBindings::Actions().FindByPredicate([&](const ACEInputBindings::FAction& A) { return A.Key == Id; });
		if (!TestNotNull(FString::Printf(TEXT("Action personal.%s"), Label), Action))
		{
			continue;
		}
		TestEqual(TEXT("Label"), FString(Action->Label), FString(Label));
		TestEqual(TEXT("On the UI page"), FString(Action->Page), FString(TEXT("UI")));
		TestEqual(TEXT("General context"), Action->Context, 0);
		for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
		{
			TestFalse(FString::Printf(TEXT("%s has no default key in slot %d"), Label, S), Action->DefaultBindings.IsValidIndex(S) && Action->DefaultBindings[S].Key.IsValid());
			TestFalse(FString::Printf(TEXT("%s is unbound in slot %d"), Label, S), ACEInputBindings::Get(Id, S).Key.IsValid());
		}
	}
	int32 Count = 0;
	for (const auto& A : ACEInputBindings::Actions())
	{
		Count += A.Key.ToString().StartsWith(TEXT("ACE.personal.")) ? 1 : 0;
	}
	// Run 2 (2026-11-29): the eight, and one command per page tab of the main menu window (Keybinds excepted); the Shortcut Bars
	// (2026-11-29): their 48 places and two page commands.
	// The wiki window's fixes (2026-12-05): and the Wiki Window entry.
	// Automation build 4 (2026-12-07): and the Find Target entry. Hide UI (2026-12-08): and the Hide UI entry. Autopack (2026-12-08): and the Autopack entry.
	TestEqual(TEXT("Two own actions, the Wiki Window, Find Target, Hide UI, Autopack and Global Inventory entries, the page commands and the Shortcut Bars' commands"), Count, 2 + 5 + PersonalUIKeybinds::PageActions().Num() + PersonalUIShortcutBars::Actions().Num());
	TestEqual(TEXT("22 page commands (Cantrips and Luminance)"), PersonalUIKeybinds::PageActions().Num(), 22);
	TestNull(TEXT("No Books action"), ACEInputBindings::Actions().FindByPredicate([](const ACEInputBindings::FAction& A) { return A.Key == ACEInputBindings::Action(TEXT("personal.Books")); }));

	const FString ExportPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalNewInterface/Keys.keymap");
	FString Error;
	ACEInputBindings::BeginEdit();
	ACEInputBindings::Set(PersonalNewInterfaceKeys::ActionKey(TEXT("Backpack")), 0, FInputChord(EKeys::F7));
	TestTrue(TEXT("Save As succeeds with an own action bound"), ACEInputBindings::ExportRetailKeymapFile(ExportPath, Error));
	TestEqual(TEXT("No export error"), Error, FString());
	FString Text;
	FFileHelper::LoadFileToString(Text, *ExportPath);
	TestFalse(TEXT("The own actions are not in the retail keymap"), Text.Contains(TEXT("personal")) || Text.Contains(TEXT("DIK_F7")));
	ACEInputBindings::Cancel();
	return true;
}

// Two key sets: swap and swap back give the starting set; the first new set; no swap while editing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalNewInterfaceKeySetsTest, "ACE.Personal.NewInterface.KeySets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalNewInterfaceKeySetsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalNewInterfaceKeys;
	using namespace PersonalNewInterfaceTests;
	FSettingsFixture Settings(TEXT("NewInterfaceKeySets.ini"));
	const FKey Backpack = ActionKey(TEXT("Backpack"));
	const FKey LieDown = EKeys::B;

	// A player's own keys: a changed key, a second slot, a gamepad combination, a DoNothing override and a keymap file name.
	ACEInputBindings::BeginEdit();
	ACEInputBindings::Set(EKeys::W, 1, FInputChord(EKeys::Up, false, true, false, false));
	ACEInputBindings::Set(ACEInputBindings::Action(TEXT("Examine")), 3, FInputChord(EKeys::Gamepad_FaceButton_Left), {EKeys::Gamepad_LeftShoulder});
	ACEInputBindings::Set(ActionKey(TEXT("Compass")), 1, FInputChord(EKeys::F10, true, false, false, false));
	ACEInputBindings::ReplaceBlockedBindings({TEXT("Movement")}, {{TEXT("Movement"), FInputChord(EKeys::Up, false, false, true, false), 0}});
	ACEInputBindings::SetKeymapFileName(TEXT("player.keymap"));
	ACEInputBindings::Commit();
	const FKeySet Start = ReadActive();
	TestTrue(TEXT("Lie down starts on B"), ACEInputBindings::Get(LieDown, 0) == FInputChord(EKeys::B));
	TestEqual(TEXT("Retail set is active at first"), ActiveSet(), ESet::Retail);

	TestTrue(TEXT("Swap to the new set"), Swap(ESet::NewInterface));
	TestEqual(TEXT("New set active"), ActiveSet(), ESet::NewInterface);
	const FKeySet FirstNew = ReadActive();
	TestEqual(TEXT("First new set is the player's set with the new defaults"), FirstNew.Difference(MakeFirstNewSet(Start)), FString());
	TestTrue(TEXT("B is on Backpack in the new set"), ACEInputBindings::Get(Backpack, 0) == FInputChord(EKeys::B));
	bool bLieDownHasB = false;
	for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
	{
		bLieDownHasB |= ACEInputBindings::Get(LieDown, S) == FInputChord(EKeys::B);
	}
	TestFalse(TEXT("Lie down loses B in the new set"), bLieDownHasB);
	{
		// Run 2 (2026-11-29): also the removed commands without keys, and the tab commands' keys where they are free (F12 after
		// Inventory). 2026-11-30: the six section commands are gone, and their keys with them (F3, F5, F8).
		FKeySet Expected = Start;
		Expected.Bindings[Backpack][0] = {FInputChord(EKeys::B), {}};
		Expected.Bindings[Backpack][1] = {FInputChord(EKeys::F12), {}};
		Expected.Bindings[LieDown][0] = {};
		for (const FKey Removed : PersonalUIKeybinds::RemovedKeys())
		{
			for (FKeySet::FSlot& Slot : Expected.Bindings[Removed])
			{
				Slot = {};
			}
		}
		// The Shortcut Bars (2026-11-29): retail's Shortcut 1 to 18 without their retail keys; the bars' slot keys where free.
		for (int32 I = 0; I < 18; ++I)
		{
			for (FKeySet::FSlot& Slot : Expected.Bindings[ACEInputBindings::Shortcut(I)])
			{
				Slot = {};
			}
		}
		for (const PersonalUIKeybinds::FSlotDefault& D : PersonalUIKeybinds::SlotDefaults())
		{
			Expected.Bindings.FindOrAdd(D.Command).SetNum(ACEInputBindings::BindingSlots);
			Expected.Bindings[D.Command][0] = FirstNew.Bindings.Contains(D.Command) ? FirstNew.Bindings[D.Command][0] : FKeySet::FSlot();
		}
		for (const ACEInputBindings::FAction& A : PersonalUIShortcutBars::Actions())
		{
			Expected.Bindings.FindOrAdd(A.Key).SetNum(ACEInputBindings::BindingSlots);
		}
		// Automation build 4: Find Target with Ctrl+F (free in a retail set).
		{
			const FKey FindTarget = ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand);
			Expected.Bindings.FindOrAdd(FindTarget).SetNum(ACEInputBindings::BindingSlots);
			Expected.Bindings[FindTarget][0] = {FInputChord(EKeys::F, false, true, false, false), {}};
		}
		// Hide UI fixes (2026-12-08): Hide UI with Alt+X (free in a retail set); his Show / Hide Interface removed (above) and its Alt+Z blocked.
		{
			const FKey Hide = ACEInputBindings::Action(PersonalUIHide::KeyCommand);
			Expected.Bindings.FindOrAdd(Hide).SetNum(ACEInputBindings::BindingSlots);
			Expected.Bindings[Hide][0] = {PersonalUIKeybinds::HideUIChord(), {}};
			Expected.Blocked.Add({TEXT("MovementCommands"), FInputChord(EKeys::Z, false, false, true, false), 0});
		}
		TestEqual(TEXT("The changes are B and F12 on Backpack, B off Lie down, the free tab keys, the removed commands' keys gone, Shortcut 1 to 18 without keys, Ctrl+F on Find Target, Alt+X on Hide UI, Alt+Z blocked"), FirstNew.Difference(Expected), FString());
		TestEqual(TEXT("The bars' Slot 1 gets 1 (Shortcut 1 had it in retail)"), FirstNew.Bindings[PersonalUIShortcutBars::SlotCommand(0)][0].Chord, FInputChord(EKeys::One));
	}
	FKeySet StoredRetail;
	TestTrue(TEXT("Retail set stored"), Load(ESet::Retail, StoredRetail));
	TestEqual(TEXT("Stored retail set is the starting set"), StoredRetail.Difference(Start), FString());

	TestTrue(TEXT("Swap back"), Swap(ESet::Retail));
	TestEqual(TEXT("Swap and swap back give exactly the starting set"), ReadActive().Difference(Start), FString());
	TestTrue(TEXT("Lie down has B again"), ACEInputBindings::Get(LieDown, 0) == FInputChord(EKeys::B));
	TestEqual(TEXT("Keymap file name back"), ACEInputBindings::GetKeymapFileName(), FString(TEXT("player.keymap")));
	TestEqual(TEXT("Blocked bindings back"), ACEInputBindings::GetBlockedBindings().Num(), 1);

	// The keyboard layout window edits the active set; the edit is kept with that set.
	Swap(ESet::NewInterface);
	ACEInputBindings::BeginEdit();
	ACEInputBindings::Set(ActionKey(TEXT("Compass")), 0, FInputChord(EKeys::N, true, false, false, false));
	ACEInputBindings::Commit();
	const FKeySet EditedNew = ReadActive();
	Swap(ESet::Retail);
	TestEqual(TEXT("Retail set unchanged by the new set's edit"), ReadActive().Difference(Start), FString());
	TestFalse(TEXT("Compass key only in the new set"), ACEInputBindings::Get(ActionKey(TEXT("Compass")), 0).Key.IsValid());
	Swap(ESet::NewInterface);
	TestEqual(TEXT("New set keeps its edit"), ReadActive().Difference(EditedNew), FString());

	// No swap while the keyboard layout window is open.
	ACEInputBindings::BeginEdit();
	TestFalse(TEXT("No swap while editing"), Swap(ESet::Retail));
	TestEqual(TEXT("Set unchanged while editing"), ActiveSet(), ESet::NewInterface);
	ACEInputBindings::Cancel();
	TestEqual(TEXT("Keys unchanged while editing"), ReadActive().Difference(EditedNew), FString());
	Swap(ESet::Retail);

	// Stored lines in the same form as [ACE.InputBindings].
	FString Line;
	GConfig->GetString(TEXT("Personal.InputBindings.NewInterface"), TEXT("ACE.personal.Backpack.0"), Line, GGameUserSettingsIni);
	TestEqual(TEXT("Stored Backpack line"), Line, FString(TEXT("B|0|0|0|0")));
	AddInfo(TEXT("[Personal.InputBindings.NewInterface] ACE.personal.Backpack.0=") + Line);
	return true;
}

// The switch: waits for each window with its notice; Waypoint off and restored; turned off again; the retail windows it hid; the start check.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalNewInterfaceSwitchTest, "ACE.Personal.NewInterface.Switch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalNewInterfaceSwitchTest::RunTest(const FString& Parameters)
{
	using namespace PersonalNewInterfaceKeys;
	using namespace PersonalNewInterfaceTests;
	FSettingsFixture Settings(TEXT("NewInterfaceSwitch.ini"));

	TestEqual(TEXT("Vendor"), FPersonalNewInterface::BlockingWindowName(true, false, false, false, false), FString(TEXT("vendor window")));
	TestEqual(TEXT("Trade"), FPersonalNewInterface::BlockingWindowName(false, true, false, false, false), FString(TEXT("trade window")));
	TestEqual(TEXT("Loot"), FPersonalNewInterface::BlockingWindowName(false, false, true, false, false), FString(TEXT("loot window")));
	TestEqual(TEXT("Salvage"), FPersonalNewInterface::BlockingWindowName(false, false, false, true, false), FString(TEXT("salvage window")));
	TestEqual(TEXT("Keyboard"), FPersonalNewInterface::BlockingWindowName(false, false, false, false, true), FString(TEXT("keyboard layout window")));
	TestEqual(TEXT("None"), FPersonalNewInterface::BlockingWindowName(false, false, false, false, false), FString());
	TestEqual(TEXT("No binder, no window"), FPersonalNewInterface::BlockingWindow(nullptr), FString());
	ACEInputBindings::BeginEdit();
	TestEqual(TEXT("The keyboard layout window's draft blocks"), FPersonalNewInterface::BlockingWindow(nullptr), FString(TEXT("keyboard layout window")));
	ACEInputBindings::Cancel();

	const FString Radar = TEXT("RootGameplay_Radar_Field");
	const int32 RadarId = FPersonalNewInterface::RegisterReplacedWindow(Radar);
	ON_SCOPE_EXIT { FPersonalNewInterface::Unregister(RadarId); };

	for (const bool bWaypointBefore : {true, false})
	{
		FFakeClient Fake;
		Fake.bWaypoint = bWaypointBefore;
		Fake.Visible.Add(Radar, true);
		Fake.Visible.Add(TEXT("RootGameplay_FloatyMainChat_Field"), true);
		FPersonalNewInterfaceSwitch Switch(Fake.Actions());
		Switch.LoadStored();
		TestFalse(TEXT("Off at first"), Switch.IsApplied());

		Switch.Update(true, false, FString());
		TestFalse(TEXT("Not outside the world"), Switch.IsApplied());

		// Waits while each window is open, with one notice each time it starts waiting.
		for (const TCHAR* Window : {TEXT("vendor window"), TEXT("trade window"), TEXT("loot window"), TEXT("salvage window"), TEXT("keyboard layout window")})
		{
			Fake.Notices.Reset();
			Switch.Update(true, true, Window);
			Switch.Update(true, true, Window);
			TestFalse(FString::Printf(TEXT("Waits for the %s"), Window), Switch.IsApplied());
			TestEqual(TEXT("Waiting for"), Switch.GetWaitingFor(), FString(Window));
			TestEqual(TEXT("One notice"), Fake.Notices.Num(), 1);
			TestEqual(TEXT("Notice text"), Fake.Notices.Num() ? Fake.Notices[0] : FString(), FString::Printf(TEXT("Close the %s to switch the interface."), Window));
			Switch.Update(false, true, Window);
			TestEqual(TEXT("Not waiting once it is no longer wanted"), Switch.GetWaitingFor(), FString());
		}
		Fake.Notices.Reset();
		Switch.Update(true, true, TEXT("trade window"));
		Switch.Update(true, true, FString());
		TestTrue(TEXT("Switches as soon as the window closes"), Switch.IsApplied() && Switch.IsWorldApplied());
		TestTrue(TEXT("Hooks active"), FPersonalNewInterface::IsActive());
		TestEqual(TEXT("Trade notice shown"), Fake.Notices.Num(), 1);
		TestEqual(TEXT("New key set active"), ActiveSet(), ESet::NewInterface);
		TestTrue(TEXT("B on Backpack"), ACEInputBindings::Get(ActionKey(TEXT("Backpack")), 0) == FInputChord(EKeys::B));
		TestFalse(TEXT("Waypoint off"), Fake.bWaypoint);
		TestEqual(TEXT("Waypoint's earlier state remembered"), Switch.GetWaypointBefore().Get(!bWaypointBefore), bWaypointBefore);
		TestTrue(TEXT("Layer shown"), Fake.bLayer);
		TestFalse(TEXT("Replaced retail window hidden"), Fake.Visible.FindRef(Radar));
		TestTrue(TEXT("Other retail windows stay"), Fake.Visible.FindRef(TEXT("RootGameplay_FloatyMainChat_Field")));

		Fake.bWaypoint = true;
		Switch.Update(true, true, FString());
		TestFalse(TEXT("Waypoint turned off again when enabled while on"), Fake.bWaypoint);

		// A restart with the new interface on: the stored state is read back.
		{
			FFakeClient Other;
			FPersonalNewInterfaceSwitch Restarted(Other.Actions());
			Restarted.LoadStored();
			TestTrue(TEXT("Restart: still applied"), Restarted.IsApplied());
			TestEqual(TEXT("Restart: earlier Waypoint state stored"), Restarted.GetWaypointBefore().Get(!bWaypointBefore), bWaypointBefore);
		}

		// Leaving and entering the world again.
		Switch.Update(true, false, FString());
		TestFalse(TEXT("Layer removed outside the world"), Fake.bLayer);
		TestFalse(TEXT("Hooks pass through outside the world"), FPersonalNewInterface::IsActive());
		Fake.Visible.Add(Radar, true);
		Switch.Update(true, true, FString());
		TestTrue(TEXT("World entry with it on: applied again"), Switch.IsWorldApplied() && Fake.bLayer && !Fake.Visible.FindRef(Radar));

		// Turning off waits as well, then restores everything.
		Fake.Notices.Reset();
		Switch.Update(false, true, TEXT("vendor window"));
		TestTrue(TEXT("Turning off waits for the vendor window"), Switch.IsApplied());
		TestEqual(TEXT("Vendor notice"), Fake.Notices.Num() ? Fake.Notices[0] : FString(), FString(TEXT("Close the vendor window to switch the interface.")));
		Switch.Update(false, true, FString());
		TestFalse(TEXT("Off"), Switch.IsApplied() || Switch.IsWorldApplied() || FPersonalNewInterface::IsActive());
		TestEqual(TEXT("Retail key set active"), ActiveSet(), ESet::Retail);
		TestTrue(TEXT("B on Lie down again"), ACEInputBindings::Get(EKeys::B, 0) == FInputChord(EKeys::B));
		TestEqual(TEXT("Waypoint back to its earlier state"), Fake.bWaypoint, bWaypointBefore);
		TestFalse(TEXT("Layer removed"), Fake.bLayer);
		TestTrue(TEXT("Retail window shown again"), Fake.Visible.FindRef(Radar));
		TestFalse(TEXT("Earlier Waypoint state no longer stored"), GConfig->DoesSectionExist(TEXT("Personal.NewInterface"), GGameUserSettingsIni)
			&& GConfig->GetStr(TEXT("Personal.NewInterface"), TEXT("WaypointBefore"), GGameUserSettingsIni).Len() > 0);
	}

	// The start check: a stop between committing the keys and storing the marker.
	{
		Swap(ESet::NewInterface);
		const FKeySet NewSet = ReadActive();
		Swap(ESet::Retail);
		const FKeySet RetailSet = ReadActive();
		GConfig->SetString(TEXT("Personal.NewInterface"), TEXT("PendingKeySet"), TEXT("NewInterface"), GGameUserSettingsIni);
		TestEqual(TEXT("Marker still says Retail"), ActiveSet(), ESet::Retail);
		CheckAtStart();
		TestEqual(TEXT("Start check finishes the swap"), ActiveSet(), ESet::NewInterface);
		TestEqual(TEXT("The new set is active after the start check"), ReadActive().Difference(NewSet), FString());
		TestEqual(TEXT("Pending marker removed"), GConfig->GetStr(TEXT("Personal.NewInterface"), TEXT("PendingKeySet"), GGameUserSettingsIni), FString());
		Swap(ESet::Retail);
		TestEqual(TEXT("And back"), ReadActive().Difference(RetailSet), FString());
	}
	return true;
}

// The four hooks in the binder: pass-through while off or with nothing registered; with test takeovers, routed or kept hidden.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalNewInterfaceHooksTest, "ACE.Personal.NewInterface.Hooks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalNewInterfaceHooksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalNewInterfaceTests;
	FSettingsFixture Settings(TEXT("NewInterfaceHooks.ini"));
	auto* GI = NewObject<UGameInstance>();
	auto* Dat = NewObject<UACEDatSubsystem>(GI);
	if (!TestTrue(TEXT("Retail DAT files"), Dat->LoadDatDirectory(ACETestDatDirectory())))
	{
		return false;
	}
	auto* Resources = NewObject<UACEUIResourceResolver>();
	Resources->Initialize(Dat);
	auto* Manager = NewObject<UACEUIElementManager>();
	Manager->Initialize();
	auto* Layout = NewObject<UACEUILayoutResolver>();
	Layout->Initialize(Dat, Manager);
	if (!TestTrue(TEXT("Gameplay layout"), Layout->LoadLayout(0x21000005)))
	{
		return false;
	}
	auto* Canvas = NewObject<UACEUICanvasWidget>();
	Canvas->Initialize();
	Canvas->InitializeCanvas(Manager);
	Canvas->SetResourceResolver(Resources);
	const TSharedRef<SWidget> CanvasSlate = Canvas->TakeWidget();
	// No session: the hooks need none, and the client's getters answer without one.
	auto* Client = NewObject<UACEClientSubsystem>(GI);
	auto* Binder = NewObject<UACEUIGameplayBinder>();
	Binder->Initialize(Client, Manager, Canvas, nullptr);
	Canvas->SetGameplayBinder(Binder);
	ON_SCOPE_EXIT { Binder->Shutdown(); Canvas->SetGameplayBinder(nullptr); Manager->Shutdown(); Dat->Deinitialize(); };

	auto Visible = [&](const TCHAR* Name)
	{
		const TSharedPtr<FACEUIElement> Element = Manager->FindElementByName(Name);
		return Element.IsValid() && Element->bVisible;
	};
	const TCHAR* Panel = TEXT("RootGameplay_FloatyPanel_Field");
	const TCHAR* Inventory = TEXT("InventoryPanel_Field");
	const TCHAR* Skills = TEXT("SkillManagementPanel_Field");
	auto RetailPassesThrough = [&](const TCHAR* When)
	{
		Binder->ToggleGameplayPanel(Inventory);
		TestTrue(FString::Printf(TEXT("%s: the retail panel opens"), When), Visible(Panel) && Visible(Inventory));
		Binder->ToggleGameplayPanel(Inventory);
		TestFalse(FString::Printf(TEXT("%s: and closes"), When), Visible(Panel));
		Binder->ToggleGameplayPanel(Skills, TEXT("SkillPage"));
		TestTrue(FString::Printf(TEXT("%s: a page on a tab opens"), When), Visible(Panel) && Visible(Skills));
		Binder->ToggleGameplayPanel(Skills, TEXT("SkillPage"));
		TestFalse(FString::Printf(TEXT("%s: the same tab closes it"), When), Visible(Panel));
		Binder->RefreshDesktopHUD();
		TestTrue(FString::Printf(TEXT("%s: vitals show"), When), Visible(TEXT("RootGameplay_FloatySideVitals_Field")) || Visible(TEXT("RootGameplay_FloatyVitals_Field")));
		Binder->HandleEscape();
		TestTrue(FString::Printf(TEXT("%s: Escape opens the retail options"), When), Visible(Panel) && Visible(TEXT("OptionsPanel_Field")));
		Binder->HandleEscape();
		TestFalse(FString::Printf(TEXT("%s: Escape closes the options"), When), Visible(Panel));
	};

	FPersonalNewInterface::SetActive(false);
	RetailPassesThrough(TEXT("Off"));
	FPersonalNewInterface::SetActive(true);
	RetailPassesThrough(TEXT("On, nothing registered"));

	// Test takeovers: the inventory page, the skill pages (every tab), the options page, the panel window and the vitals.
	struct FTestWindow
	{
		bool bOpen = false;
		FString Tab;
		int32 Opens = 0;
	};
	FTestWindow Backpack, Character, Settings2;
	auto Takeover = [](const TCHAR* Page, FTestWindow& W)
	{
		FPersonalNewInterface::FPageTakeover T;
		T.Page = Page;
		T.Open = [&W](const FString& Tab) { W.bOpen = true; W.Tab = Tab; ++W.Opens; };
		T.Close = [&W] { W.bOpen = false; };
		T.IsOpen = [&W](const FString& Tab) { return W.bOpen && (Tab.IsEmpty() || W.Tab == Tab); };
		return FPersonalNewInterface::RegisterPage(MoveTemp(T));
	};
	TArray<int32> Ids;
	Ids.Add(Takeover(Inventory, Backpack));
	Ids.Add(Takeover(Skills, Character));
	Ids.Add(Takeover(TEXT("OptionsPanel_Field"), Settings2));
	ON_SCOPE_EXIT { for (const int32 Id : Ids) FPersonalNewInterface::Unregister(Id); };
	TestEqual(TEXT("Three takeovers registered"), FPersonalNewInterface::NumTakeovers(), 3);

	FPersonalNewInterface::SetActive(false);
	RetailPassesThrough(TEXT("Off, takeovers registered"));
	TestEqual(TEXT("Off: no takeover opened"), Backpack.Opens + Character.Opens + Settings2.Opens, 0);

	FPersonalNewInterface::SetActive(true);
	Binder->ToggleGameplayPanel(Inventory);
	TestTrue(TEXT("ToggleGameplayPanel routes the page to the new window"), Backpack.bOpen);
	TestFalse(TEXT("The retail panel stays closed"), Visible(Panel));
	Binder->ToggleGameplayPanel(Inventory);
	TestFalse(TEXT("Toggle closes the new window"), Backpack.bOpen);
	Binder->ToggleGameplayPanel(Skills, TEXT("SkillPage"));
	TestTrue(TEXT("Page and tab routed"), Character.bOpen && Character.Tab == TEXT("SkillPage"));
	Binder->ToggleGameplayPanel(Skills, TEXT("AttributePage"));
	TestTrue(TEXT("Another tab switches the new window"), Character.bOpen && Character.Tab == TEXT("AttributePage"));
	Binder->ToggleGameplayPanel(Skills, TEXT("AttributePage"));
	TestFalse(TEXT("The same page and tab closes it"), Character.bOpen);
	TestFalse(TEXT("Retail panel never opened"), Visible(Panel));
	Binder->HandleEscape();
	TestTrue(TEXT("ShowPanelPage routes Escape's options page to the new window"), Settings2.bOpen);
	TestFalse(TEXT("Retail options stay closed"), Visible(Panel));

	// Replaced windows stay hidden.
	Ids.Add(FPersonalNewInterface::RegisterReplacedWindow(Panel));
	Ids.Add(FPersonalNewInterface::RegisterReplacedWindow(TEXT("RootGameplay_FloatySideVitals_Field")));
	Ids.Add(FPersonalNewInterface::RegisterReplacedWindow(TEXT("RootGameplay_FloatyVitals_Field")));
	FPersonalNewInterface::Unregister(Ids[0]);
	Binder->ToggleGameplayPanel(Inventory);
	TestFalse(TEXT("SetFloatyVisible keeps a replaced window hidden"), Visible(Panel));
	Binder->ToggleGameplayPanel(Inventory);
	Binder->RefreshDesktopHUD();
	TestFalse(TEXT("RefreshVitalsOverlays keeps replaced vitals hidden"), Visible(TEXT("RootGameplay_FloatySideVitals_Field")) || Visible(TEXT("RootGameplay_FloatyVitals_Field")));
	FPersonalNewInterface::SetActive(false);
	Binder->RefreshDesktopHUD();
	TestTrue(TEXT("Off: vitals show again"), Visible(TEXT("RootGameplay_FloatySideVitals_Field")) || Visible(TEXT("RootGameplay_FloatyVitals_Field")));
	for (const int32 Id : Ids)
	{
		FPersonalNewInterface::Unregister(Id);
	}
	Ids.Reset();
	TestEqual(TEXT("Test registrations removed"), FPersonalNewInterface::NumTakeovers(), 0);
	return true;
}

// Escape with the new interface on: use-with first (to retail), then small popups, pop-up windows, the main menu window; none open goes to retail.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalNewInterfaceEscapeTest, "ACE.Personal.NewInterface.Escape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalNewInterfaceEscapeTest::RunTest(const FString& Parameters)
{
	using EGroup = FPersonalNewInterface::EEscapeGroup;
	struct FWindow
	{
		const TCHAR* Name;
		EGroup Group;
		int32 Z;
		bool bOpen = true;
	};
	FWindow Windows[] = {
		{TEXT("Main menu"), EGroup::MainMenu, 0},
		{TEXT("Vendor"), EGroup::PopupWindow, 1},
		{TEXT("Examine"), EGroup::PopupWindow, 2},
		{TEXT("Confirm"), EGroup::SmallPopup, 0},
		{TEXT("Split stack"), EGroup::SmallPopup, 0},
	};
	TArray<int32> Ids;
	for (FWindow& W : Windows)
	{
		FPersonalNewInterface::FEscapeWindow E;
		E.Group = W.Group;
		E.IsOpen = [&W] { return W.bOpen; };
		E.Close = [&W] { W.bOpen = false; };
		E.ZOrder = [&W] { return W.Z; };
		Ids.Add(FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(E)));
	}
	ON_SCOPE_EXIT { for (const int32 Id : Ids) FPersonalNewInterface::Unregister(Id); FPersonalNewInterface::SetActive(false); };
	auto OpenNames = [&]
	{
		FString Names;
		for (const FWindow& W : Windows)
		{
			Names += W.bOpen ? FString(W.Name) + TEXT(";") : FString();
		}
		return Names;
	};

	FPersonalNewInterface::SetActive(false);
	TestFalse(TEXT("Off: the key goes to retail"), FPersonalNewInterface::HandleEscape(false));
	FPersonalNewInterface::SetActive(true);
	TestFalse(TEXT("Use-with active: the key goes to retail (it cancels use-with)"), FPersonalNewInterface::HandleEscape(true));
	TestEqual(TEXT("Use-with closes nothing"), OpenNames(), FString(TEXT("Main menu;Vendor;Examine;Confirm;Split stack;")));
	const TCHAR* Expected[] = {
		TEXT("Main menu;Vendor;Examine;Confirm;"),   // small popups, the front (last registered) first
		TEXT("Main menu;Vendor;Examine;"),
		TEXT("Main menu;Vendor;"),                   // pop-up windows, the highest first
		TEXT("Main menu;"),
		TEXT(""),                                    // the main menu window
	};
	for (const TCHAR* Step : Expected)
	{
		TestTrue(TEXT("A new window was open: the key is consumed"), FPersonalNewInterface::HandleEscape(false));
		TestEqual(TEXT("Escape order"), OpenNames(), FString(Step));
	}
	TestFalse(TEXT("None open: the key goes to retail (deselect, then Settings)"), FPersonalNewInterface::HandleEscape(false));
	return true;
}
// AC++ name (2026-12-17): only the shown name changed. A profile saved before it (the plugin entry's saved switch under the id
// newinterface, [Personal.NewInterface] ActiveKeySet=NewInterface, the keys in [Personal.InputBindings.NewInterface]) loads with its
// switch, key set and keys unchanged; the entry shows as AC++.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalNewInterfaceSavedProfileTest, "ACE.Personal.NewInterface.SavedProfile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalNewInterfaceSavedProfileTest::RunTest(const FString& Parameters)
{
	using namespace PersonalNewInterfaceKeys;
	using namespace PersonalNewInterfaceTests;
	FSettingsFixture Settings(TEXT("NewInterfaceSavedProfile.ini"));
	TestEqual(TEXT("the entry's id"), FString(PersonalNewInterfacePlugin::Id), FString(TEXT("newinterface")));
	TestEqual(TEXT("the key set's saved name"), FString(SetName(ESet::NewInterface)), FString(TEXT("NewInterface")));
	TestEqual(TEXT("the key files' first line"), FString(PersonalUIKeybinds::KeyFileHeader), FString(TEXT("[ACUnreal.NewInterfaceKeys]")));

	// The key set and keys, as written before the change.
	const FKey Backpack = ActionKey(TEXT("Backpack"));
	GConfig->SetString(TEXT("Personal.NewInterface"), TEXT("ActiveKeySet"), TEXT("NewInterface"), GGameUserSettingsIni);
	GConfig->SetString(TEXT("Personal.InputBindings.NewInterface"), TEXT("KeymapFileName"), TEXT("player.keymap"), GGameUserSettingsIni);
	GConfig->SetString(TEXT("Personal.InputBindings.NewInterface"), *(Backpack.ToString() + TEXT(".0")), TEXT("F9|0|1|0|0"), GGameUserSettingsIni);
	TestEqual(TEXT("the saved key set is active"), ActiveSet(), ESet::NewInterface);
	FKeySet Stored;
	if (TestTrue(TEXT("the saved key set loads"), Load(ESet::NewInterface, Stored)))
	{
		TestEqual(TEXT("its keymap file name"), Stored.KeymapFileName, FString(TEXT("player.keymap")));
		const TArray<FKeySet::FSlot>* Slots = Stored.Bindings.Find(Backpack);
		TestTrue(TEXT("its Backpack key (Ctrl+F9)"), Slots && Slots->Num() > 0 && (*Slots)[0].Chord == FInputChord(EKeys::F9, false, true, false, false));
	}

	// The switch, saved in the plugins' settings file under the id, on and then off, read as the entry reads it.
	const FString Folder = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalNewInterfaceSaved") / FGuid::NewGuid().ToString();
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Folder, false, true); };
	for (const TCHAR* Saved : {TEXT("enabled:"), TEXT("disabled")})
	{
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"newinterface\":\"%s\"}"), Saved), *(Folder / TEXT("settings.json")));
		bool bOn = false;
		TestTrue(FString::Printf(TEXT("the saved switch %s is read"), Saved), PersonalNewInterfacePlugin::SavedSwitchIn(Folder, bOn));
		TestEqual(FString::Printf(TEXT("the saved switch %s kept"), Saved), bOn, FCString::Strcmp(Saved, TEXT("enabled:")) == 0);
	}
	TestEqual(TEXT("the entry's shown name"), FString(PersonalNewInterfacePlugin::Name), FString(TEXT("AC++")));
	return true;
}
#endif
