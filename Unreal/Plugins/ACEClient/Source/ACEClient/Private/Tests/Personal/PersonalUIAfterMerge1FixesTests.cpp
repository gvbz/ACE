#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/IConsoleManager.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUISelfRatings.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Misc/ConfigCacheIni.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, fixes after build 1 of the stage after the merge (2026-12-01): the Ratings rows' quiet appraisal of oneself asked for
 * before the character is in the world, and an examine of oneself while it is out; the per-frame work left (the Shortcut Menu's mark,
 * Config's controls); Config's Apply and Reset after a change outside the page. No client and no renderer.
 */
namespace PersonalUIAfterMerge1FixesTests
{
	struct FFixture
	{
		explicit FFixture(const TCHAR* Name)
		{
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json")));
			FPersonalUIStyle::SetDataDirForTests(FString());
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
		}
		~FFixture()
		{
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
		}
	};

	/** The Config page at 100%, and its geometry for a tick. */
	struct FConfigPage
	{
		TSharedRef<SPersonalUISettingsPage> Page;
		FGeometry G;
		explicit FConfigPage(EPersonalUISettingsPage Which = EPersonalUISettingsPage::Config)
			: Page(PersonalUISettings::MakePage(TEXT("Test"), Which))
		{
			Page->SlatePrepass(1.f);
			const FIntPoint Body = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), 100);
			G = FGeometry::MakeRoot(FVector2D(PersonalUIScale::Units(Body.X), PersonalUIScale::Units(Body.Y)), FSlateLayoutTransform(PersonalUIScale::Factor()));
		}
		void Tick(int32 Frames = 1)
		{
			for (int32 N = 0; N < Frames; ++N)
			{
				Page->Tick(G, 0.0, 0.f);
			}
		}
	};
}

// Step 2: a self-appraisal asked for before the character is in the world is kept, and sent once (not again) when it is.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1FixesRatingsEarlyTest, "ACE.Personal.UI.AfterMerge1Fixes.RatingsAskedBeforeInWorld",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1FixesRatingsEarlyTest::RunTest(const FString& Parameters)
{
	constexpr int32 Self = 0x50000001;
	PersonalUISelfRatings::SetTestMode(true, Self);
	ON_SCOPE_EXIT { PersonalUISelfRatings::SetTestMode(false); };
	PersonalUISelfRatings::SetInWorldForTests(false);
	PersonalUISelfRatings::Request(TEXT("test: the page opened before the character is in the world"));
	TestEqual(TEXT("not in the world: nothing sent"), PersonalUISelfRatings::RequestsSentForTests(), 0);
	TestTrue(TEXT("the wish is kept"), PersonalUISelfRatings::Describe().Contains(TEXT("another wanted")));
	PersonalUISelfRatings::Tick();
	TestEqual(TEXT("still not in the world: still nothing sent"), PersonalUISelfRatings::RequestsSentForTests(), 0);
	PersonalUISelfRatings::SetInWorldForTests(true);
	PersonalUISelfRatings::Tick();
	TestEqual(TEXT("in the world: the kept request is sent"), PersonalUISelfRatings::RequestsSentForTests(), 1);
	TestFalse(TEXT("and the wish is done"), PersonalUISelfRatings::Describe().Contains(TEXT("another wanted")));
	FACEAppraisalInfo Info;
	Info.ObjectGuid = Self;
	Info.bIsCreature = true;
	Info.DamageRating = 6;
	PersonalUISelfRatings::HandleAppraisal(Info, Self);
	PersonalUISelfRatings::Tick();
	TestEqual(TEXT("its answer fills the rows"), PersonalUISelfRatings::RowText(0), FString(TEXT("6")));
	TestEqual(TEXT("sent once"), PersonalUISelfRatings::RequestsSentForTests(), 1);
	return true;
}

// Step 3: the player examines themselves while the quiet request is out. The quiet reply (the first) fills the rows and opens nothing; the
// player's own reply opens the examine window. Both orders the session may call the two handlers in.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1FixesRatingsTwoRepliesTest, "ACE.Personal.UI.AfterMerge1Fixes.RatingsTwoReplies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1FixesRatingsTwoRepliesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1FixesTests;
	constexpr int32 Self = 0x50000001;
	FFixture Fixture(TEXT("AfterMerge1FixesTwoReplies"));
	int32 Wanted = 0;
	uint64 Serial = 100;
	PersonalUIExamine::FTestEnv Env;
	Env.SelectedObject = [] { return 0; };
	Env.RequestGuid = [&Wanted] { return Wanted; };
	Env.RequestSerial = [&Serial] { return Serial; };
	PersonalUIExamine::SetEnvForTests(&Env);
	PersonalUISelfRatings::SetTestMode(true, Self);
	ON_SCOPE_EXIT
	{
		PersonalUIExamine::Close(TEXT("test"));
		PersonalUIExamine::SetEnvForTests(nullptr);
		PersonalUISelfRatings::SetTestMode(false);
	};
	// Shown and closed: the window's dismissal is at this serial, and every request below comes after it.
	PersonalUIExamine::FModel Earlier;
	Earlier.Kind = PersonalUIExamine::EKind::Player;
	Earlier.Guid = Self;
	PersonalUIExamine::Show(Earlier, TEXT("test"));
	PersonalUIExamine::Close(TEXT("test"));
	for (const bool bExamineFirst : {true, false})
	{
		const TCHAR* Order = bExamineFirst ? TEXT("examine's handler first") : TEXT("the rows' handler first");
		PersonalUISelfRatings::SetTestMode(true, Self);
		PersonalUIExamine::Close(TEXT("test"));
		Wanted = 0;
		PersonalUISelfRatings::Request(TEXT("test: the page opened"));
		// The player examines themselves while the quiet request is out.
		Wanted = Self;
		++Serial;
		FACEAppraisalInfo Info;
		Info.ObjectGuid = Self;
		Info.bIsCreature = true;
		Info.DamageRating = bExamineFirst ? 7 : 8;
		auto Reply = [&]
		{
			if (bExamineFirst)
			{
				PersonalUIExamine::HandleAppraisal(Info);
				PersonalUISelfRatings::HandleAppraisal(Info, Self);
			}
			else
			{
				PersonalUISelfRatings::HandleAppraisal(Info, Self);
				PersonalUIExamine::HandleAppraisal(Info);
			}
		};
		Reply();
		TestFalse(FString::Printf(TEXT("%s: the quiet reply opens no examine window"), Order), PersonalUIExamine::IsOpen());
		TestEqual(FString::Printf(TEXT("%s: the quiet reply fills the rows"), Order), PersonalUISelfRatings::RowText(0), FString::FromInt(Info.DamageRating));
		// The player's own reply, in the same frame (no tick between).
		Reply();
		TestTrue(FString::Printf(TEXT("%s: the player's own reply opens the examine window"), Order), PersonalUIExamine::IsOpen());
		TestEqual(FString::Printf(TEXT("%s: it shows oneself"), Order), PersonalUIExamine::Shown().Guid, Self);
		PersonalUISelfRatings::Tick();
		TestFalse(FString::Printf(TEXT("%s: nothing left to skip"), Order), PersonalUISelfRatings::IsQuietReply(Self));
	}
	// A quiet reply the examine window never saw is not kept for a later reply the player asks for.
	PersonalUISelfRatings::SetTestMode(true, Self);
	PersonalUIExamine::Close(TEXT("test"));
	Wanted = 0;
	PersonalUISelfRatings::Request(TEXT("test: the page opened"));
	FACEAppraisalInfo Info;
	Info.ObjectGuid = Self;
	Info.bIsCreature = true;
	PersonalUISelfRatings::HandleAppraisal(Info, Self);
	PersonalUISelfRatings::Tick();
	Wanted = Self;
	++Serial;
	PersonalUIExamine::HandleAppraisal(Info);
	TestTrue(TEXT("a later examine of oneself opens the window"), PersonalUIExamine::IsOpen());
	return true;
}

// Step 4: the Shortcut Menu's protection mark is worked out once per change of the item, the client's inventory, the Backpack's snapshot or
// the protection, not on every paint.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1FixesMarkTest, "ACE.Personal.UI.AfterMerge1Fixes.ShortcutMarkNotPerPaint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1FixesMarkTest::RunTest(const FString& Parameters)
{
	constexpr int32 Item = 0x7FFF0001, Other = 0x7FFF0002;
	FPersonalUIBackpackSnapshot Snapshot;
	PersonalUIBackpack::SetSnapshotForTests(&Snapshot);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetSnapshotForTests(nullptr); };
	SPersonalUIShortcutSlot::FMarkCache Cache;
	const int32 Before = SPersonalUIShortcutSlot::MarkUpdatesForTests();
	for (int32 N = 0; N < 5; ++N)
	{
		TestFalse(TEXT("an item in no protected place: no mark"), SPersonalUIShortcutSlot::IsItemMarkedCached(Cache, Item));
	}
	TestEqual(TEXT("five paints with no change: worked out once"), SPersonalUIShortcutSlot::MarkUpdatesForTests(), Before + 1);
	PersonalUIBackpack::SetSnapshotForTests(&Snapshot);
	SPersonalUIShortcutSlot::IsItemMarkedCached(Cache, Item);
	SPersonalUIShortcutSlot::IsItemMarkedCached(Cache, Item);
	TestEqual(TEXT("a new snapshot: once more"), SPersonalUIShortcutSlot::MarkUpdatesForTests(), Before + 2);
	SPersonalUIShortcutSlot::IsItemMarkedCached(Cache, Other);
	SPersonalUIShortcutSlot::IsItemMarkedCached(Cache, Other);
	TestEqual(TEXT("another item in the slot: once more"), SPersonalUIShortcutSlot::MarkUpdatesForTests(), Before + 3);
	return true;
}

// Step 4: Config's sliders and check boxes are set from what is in effect when it changes, not read on every frame; they follow a
// change. UI fixes (2026-12-08): a change is in effect at once (no draft); the slider's handle follows too.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1FixesConfigControlsTest, "ACE.Personal.UI.AfterMerge1Fixes.ConfigControlsNotPerFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1FixesConfigControlsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1FixesTests;
	using PersonalUISettingsConfig::EKind;
	using PersonalUISettingsConfig::FRow;
	FFixture Fixture(TEXT("AfterMerge1FixesConfigControls"));
	FConfigPage C;
	const FRow* Volume = PersonalUISettingsConfig::FindRow(TEXT("MasterVolume"));
	const FRow* Check = PersonalUISettingsConfig::Rows().FindByPredicate([](const FRow& R) { return R.Kind == EKind::Check && PersonalUISettingsConfig::IsEnabled(R); });
	if (!TestTrue(TEXT("Master Volume and an enabled check box"), Volume && Check && C.Page->GetCheck(Check->Label).IsValid()))
	{
		return false;
	}
	C.Tick();
	const int32 First = C.Page->GetDraftControlUpdates();
	C.Tick(10);
	TestEqual(TEXT("ten frames with no change: the controls not set again"), C.Page->GetDraftControlUpdates(), First);
	const float Was = PersonalUISettingsConfig::Value(Volume->Key);
	const float Now = Was > .5f ? Was - .25f : Was + .25f;
	PersonalUISettingsConfig::SetValue(Volume->Key, Now);
	const bool bWasOn = PersonalUISettingsConfig::Value(Check->Key) > .5f;
	PersonalUISettingsConfig::SetValue(Check->Key, bWasOn ? 0.f : 1.f);
	C.Tick();
	TestEqual(TEXT("a change: set once"), C.Page->GetDraftControlUpdates(), First + 1);
	TestEqual(TEXT("the slider shows the new value"), C.Page->GetSliderValueText(Volume->Label), PersonalUISettingsConfig::ValueText(*Volume, Now));
	TestTrue(TEXT("the slider's handle too"), FMath::IsNearlyEqual(C.Page->GetSlider(Volume->Label)->GetValue(), Now, 1e-3f));
	TestEqual(TEXT("the check box shows the new value"), C.Page->GetCheck(Check->Label)->IsChecked(), !bWasOn);
	C.Tick(3);
	TestEqual(TEXT("then not again"), C.Page->GetDraftControlUpdates(), First + 1);
	PersonalUISettingsConfig::SetValue(Volume->Key, Was);
	PersonalUISettingsConfig::SetValue(Check->Key, bWasOn ? 1.f : 0.f);
	C.Tick();
	TestEqual(TEXT("set back: the check box back"), C.Page->GetCheck(Check->Label)->IsChecked(), bWasOn);
	return true;
}

// Step 5: a setting changed outside the page while it is open (the console, retail's page) updates the page's controls on the change's
// own event, with no compare on frames without one. UI fixes (2026-12-08): no Apply or Reset to update; the controls are set in place.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1FixesConfigLiveTest, "ACE.Personal.UI.AfterMerge1Fixes.ConfigFollowsOutsideChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1FixesConfigLiveTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1FixesTests;
	FFixture Fixture(TEXT("AfterMerge1FixesConfigLive"));
	float VSync = 0.f;
	PersonalUISettingsConfig::FEnv Env;
	Env.EngineValue = [&VSync](const FString& Key) { return Key == TEXT("VSync") ? VSync : 0.f; };
	Env.EngineText = [](const FString& Key) { return FString(); };
	PersonalUISettingsConfig::SetEnvForTests(&Env);
	ON_SCOPE_EXIT { PersonalUISettingsConfig::SetEnvForTests(nullptr); };
	FConfigPage C;
	const FString Label = PersonalUISettingsConfig::FindRow(TEXT("VSync"))->Label;
	const TSharedPtr<SPersonalUICheck> Box = C.Page->GetCheck(Label);
	if (!TestTrue(TEXT("Config with its VSync box, no Apply or Reset"), Box.IsValid() && !C.Page->GetButton(TEXT("Apply")).IsValid() && !C.Page->GetButton(TEXT("Reset")).IsValid()))
	{
		return false;
	}
	C.Tick();
	TestFalse(TEXT("VSync off"), Box->IsChecked());
	// VSync turned on elsewhere: nothing told yet, nothing compared.
	VSync = 1.f;
	const int32 Quiet = C.Page->GetDraftControlUpdates();
	C.Tick(10);
	TestEqual(TEXT("frames with no event: no compare"), C.Page->GetDraftControlUpdates(), Quiet);
	// Every ACERuntimeOptions::Apply sets r.TonemapperGamma (the same value): the page hears it as it hears r.VSync from the engine.
	IConsoleVariable* Gamma = IConsoleManager::Get().FindConsoleVariable(TEXT("r.TonemapperGamma"));
	if (TestNotNull(TEXT("r.TonemapperGamma"), Gamma))
	{
		Gamma->Set(*Gamma->GetString(), ECVF_SetByGameSetting);
		C.Tick();
		TestEqual(TEXT("an outside change: set once"), C.Page->GetDraftControlUpdates(), Quiet + 1);
		TestTrue(TEXT("the box shows what is in effect"), Box->IsChecked());
		C.Tick(3);
		TestEqual(TEXT("then not again"), C.Page->GetDraftControlUpdates(), Quiet + 1);
	}
	// Changed back on retail's page by an option check box (no Apply): told directly.
	VSync = 0.f;
	PersonalUISettingsConfig::NoteLiveChanged();
	C.Tick();
	TestFalse(TEXT("back: the box off"), Box->IsChecked());
	return true;
}

// After-merge build 2, step 7: Config's interface options (the opacity sliders, Snap Windows, Health Bars Above Mobs, the Shortcut Menu's
// options) are set on their controls once per change of an option (PersonalUIInterfaceLook::OptionsRevision), not read on every frame; they
// follow a change made on the page or elsewhere.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge2InterfaceOptionsTest, "ACE.Personal.UI.AfterMerge2.InterfaceOptionsNotPerFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge2InterfaceOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1FixesTests;
	FFixture Fixture(TEXT("AfterMerge2InterfaceOptions"));
	// The options are saved in GameUserSettings.ini: a file of the test's own.
	const FString PreviousIni = GGameUserSettingsIni;
	FConfigFile File;
	File.NoSave = true;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / TEXT("AfterMerge2InterfaceOptions.ini");
	GConfig->SetFile(GGameUserSettingsIni, &File);
	ON_SCOPE_EXIT
	{
		GConfig->Remove(GGameUserSettingsIni);
		GGameUserSettingsIni = PreviousIni;
	};
	FConfigPage C(EPersonalUISettingsPage::GamePlay);
	C.Tick();
	const int32 First = C.Page->GetInterfaceControlUpdates();
	C.Tick(10);
	TestEqual(TEXT("ten frames with no change: the interface controls not set"), C.Page->GetInterfaceControlUpdates(), First);
	// Health Bars Above Mobs changed outside the page: once, and the toggle shows it.
	const bool bWas = PersonalHealthBars::IsOn();
	PersonalHealthBars::SetOn(!bWas);
	C.Tick(3);
	TestEqual(TEXT("an option changed: set once"), C.Page->GetInterfaceControlUpdates(), First + 1);
	TestEqual(TEXT("the toggle shows the new value"), C.Page->GetCheck(TEXT("Health Bars Above Mobs"))->IsChecked(), !bWas);
	// A slider's step (live, not saved): its value text follows.
	PersonalUIInterfaceLook::SetOpacityLive(PersonalUIInterfaceLook::EOpacity::MainWindow, 55);
	C.Tick(3);
	TestEqual(TEXT("a slider moved: set once more"), C.Page->GetInterfaceControlUpdates(), First + 2);
	TestEqual(TEXT("its value text"), C.Page->GetSliderValueText(TEXT("Main Window Opacity")), FString(TEXT("55%")));
	// The Shortcut Menu's options and Snap Windows.
	const bool bKeys = PersonalUIShortcutBars::ShowKeyLabels();
	PersonalUIShortcutBars::SetShowKeyLabels(!bKeys);
	const bool bSnap = PersonalUIWindowSettings::IsSnapSaved();
	PersonalUIWindowSettings::SetSnapSaved(!bSnap);
	C.Tick(3);
	TestEqual(TEXT("two more changes in one frame: set once"), C.Page->GetInterfaceControlUpdates(), First + 3);
	TestTrue(TEXT("Show Key Labels and Snap Windows show the new values"), C.Page->GetCheck(TEXT("Show Key Labels"))->IsChecked() == !bKeys
		&& C.Page->GetCheck(TEXT("Snap Windows"))->IsChecked() == !bSnap);
	C.Tick(10);
	TestEqual(TEXT("then not again"), C.Page->GetInterfaceControlUpdates(), First + 3);
	PersonalUIInterfaceLook::SaveOpacity(PersonalUIInterfaceLook::EOpacity::MainWindow);
	return true;
}
#endif
