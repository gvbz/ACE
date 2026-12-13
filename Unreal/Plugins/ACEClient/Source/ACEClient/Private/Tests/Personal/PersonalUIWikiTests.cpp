#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "ACEInputBindings.h"
#include "Misc/ConfigCacheIni.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIWikiWindow.h"
#include "Tests/Personal/PersonalUIWikiStandIn.h"
#include "ACETypes.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIGemHeading.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapPage.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIWikiBrowser.h"

#include "Tests/Personal/PersonalUIWikiStandIn.h"

/** New interface, the wiki window (2026-12-05): the option, the address rule and the gem (no browser, no network). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiGemTest, "ACE.Personal.UI.Wiki.Gem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiGemTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	FOptionScope Scope;
	FMapScope Map(TEXT("WikiGem"));
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		PersonalUIScale::SetTestStep(Step);
		Wiki::SetOn(false, TEXT("test"));
		const TSharedRef<SPersonalUIMapPage> Page = SNew(SPersonalUIMapPage).WindowId(TEXT("Test"));
		Page->SlatePrepass(1.f);
		const TSharedPtr<SPersonalUIGemHeading> Line = Page->GetMapHeading();
		const TArray<TSharedPtr<SPersonalUIGem>>& Gems = Line->GetGems();
		if (!TestTrue(TEXT("the Dereth line's gems: Compass, Zoom In, Zoom Out, Center on Character, and apart from them the wiki gem"), Gems.Num() == 4 && Line->GetExtraGems().Num() == 1))
		{
			return false;
		}
		const TSharedPtr<SPersonalUIGem> Gem = Line->GetExtraGems()[0];
		const int32 Width = Page->MapRectPx().Width();
		const int32 GemPx = PersonalUISizes::Px(PersonalUISizes::ESize::GemSmall, Step);
		const int32 Pitch = GemPx + PersonalUISizes::CssPx(10.f, Step);
		const int32 Last = Width - PersonalUISizes::CssPx(100.f, Step) - GemPx;
		// Off: the line as built before the wiki gem (four gems, the last one 100 css px before the line's end, one pitch apart).
		const TArray<int32> Off = Line->GemLeftsPx(Width);
		TestTrue(FString::Printf(TEXT("%d%%, option off: the wiki gem is not on the line"), Step), !Line->IsExtraGemShown(0) && Gem->GetVisibility() == EVisibility::Collapsed);
		TestTrue(FString::Printf(TEXT("%d%%, option off: the four gems where they were built"), Step), Off[3] == Last && Off[2] == Last - Pitch && Off[1] == Last - 2 * Pitch && Off[0] == Last - 3 * Pitch);
		// On: the wiki gem between Compass and Zoom In; the Compass gem one pitch to the left; the others stay.
		Wiki::SetOn(true, TEXT("test"));
		Page->SlatePrepass(1.f);
		const TArray<int32> On = Line->GemLeftsPx(Width);
		TestTrue(FString::Printf(TEXT("%d%%, option on: the wiki gem is on the line"), Step), Line->IsExtraGemShown(0) && Gem->GetVisibility() == EVisibility::Visible);
		TestTrue(FString::Printf(TEXT("%d%%, option on: it sits where the Compass gem was, the Compass gem one pitch to the left"), Step),
			Line->ExtraGemLeftsPx(Width)[0] == Off[0] && On[0] == Off[0] - Pitch);
		TestTrue(FString::Printf(TEXT("%d%%, option on: zoom in, zoom out and center stay"), Step), On[1] == Off[1] && On[2] == Off[2] && On[3] == Off[3]);
		// The gem: the built small gem, its face a picture per look, lit while the window is open.
		TestTrue(TEXT("the built small gold gem, with a face picture for each look"), Gem->IsSmall() && Gem->HasLookSymbols() && Gem->GetBodyName() == FName(TEXT("gem_sm_off"))
			&& Gem->GetSymbolName() == FName(TEXT("sym_wiki_sm_off")) && !Gem->IsSymbolLowered());
		for (const TCHAR* Look : {TEXT("off"), TEXT("off_hover"), TEXT("held"), TEXT("on"), TEXT("on_hover"), TEXT("on_held")})
		{
			const FName Piece(*FString::Printf(TEXT("sym_wiki_sm_%s"), Look));
			TestTrue(FString::Printf(TEXT("%d%%: the theme has %s"), Step, *Piece.ToString()), FPersonalUIStyle::Get().HasPiece(Piece) && !FPersonalUIStyle::Get().IsFallback(Piece));
		}
		TestTrue(TEXT("its name for the tooltip"), SPersonalUIMapPage::GemNames()[SPersonalUIMapPage::WikiGem] == TEXT("ACCPP Wiki")
			&& Page->Piece(TEXT("gem"), SPersonalUIMapPage::WikiGem) == Gem);
		TestFalse(TEXT("the window is closed: not lit"), Gem->IsOn());
		Gem->Click();
		TestTrue(TEXT("a click opens the wiki window; the gem is lit"), Wiki::IsWindowOpen() && Gem->IsOn() && Gem->GetSymbolName() == FName(TEXT("sym_wiki_sm_on"))
			&& Gem->GetBodyName() == FName(TEXT("gem_sm_on")));
		Gem->Click();
		TestTrue(TEXT("a click closes it again"), !Wiki::IsWindowOpen() && !Gem->IsOn());
		// The option turned off while the window is open closes it.
		Gem->Click();
		Wiki::SetOn(false, TEXT("test"));
		Page->SlatePrepass(1.f);
		TestTrue(TEXT("the option off closes the window and takes the gem off the line"), !Wiki::IsWindowOpen() && !Line->IsExtraGemShown(0));
		TestTrue(TEXT("and the line is as before"), Line->GemLeftsPx(Width) == Off);
	}
	// The other gems of the window: the theme's signs.
	for (const TCHAR* Sign : {TEXT("back"), TEXT("forward"), TEXT("reload")})
	{
		for (const bool bOnSign : {false, true})
		{
			const FName Piece = SPersonalUIGem::SymbolName(Sign, true, bOnSign);
			TestTrue(FString::Printf(TEXT("the theme has %s"), *Piece.ToString()), FPersonalUIStyle::Get().HasPiece(Piece) && !FPersonalUIStyle::Get().IsFallback(Piece));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiAddressTest, "ACE.Personal.UI.Wiki.Address",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiAddressTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	// Each private range, with http and https.
	for (const TCHAR* Taken : {TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("https://10.255.255.255/"), TEXT("http://172.16.0.1/wiki"), TEXT("http://172.31.255.4:80/"),
		TEXT("http://192.168.1.20/wiki/Home"), TEXT("https://192.168.0.1:8443/w/index.php?title=Home"), TEXT("http://localhost:8080/wiki/Home"), TEXT("HTTP://LOCALHOST/"),
		TEXT("http://127.0.0.1:8080/"), TEXT("http://127.44.3.2"), TEXT("  http://10.0.0.2:8080/wiki/Home  ")})
	{
		TestTrue(FString::Printf(TEXT("taken: %s"), Taken), Wiki::IsAddressTaken(Taken));
	}
	// A public host, the ranges' neighbors, other schemes, bad text, and the forms a browser would read as another address.
	for (const TCHAR* Refused : {TEXT("http://example.com/wiki"), TEXT("https://8.8.8.8/"), TEXT("http://172.15.0.1/"), TEXT("http://172.32.0.1/"), TEXT("http://192.169.1.1/"),
		TEXT("http://11.0.0.1/"), TEXT("http://126.0.0.1/"), TEXT("ftp://10.0.0.2/"), TEXT("file:///C:/wiki.html"), TEXT("10.0.0.2:8080/wiki/Home"), TEXT("wiki"), TEXT(""),
		TEXT("http://"), TEXT("http://10.0.0.2@example.com/"), TEXT("http://example.com@10.0.0.2/"), TEXT("http://10.0.0.2.example.com/"), TEXT("http://localhost.example.com/"),
		TEXT("http://010.0.0.2/"), TEXT("http://0x0a.0.0.2/"), TEXT("http://10.0.0/"), TEXT("http://10.0.0.256/"), TEXT("http://10.0.0.2:0/"), TEXT("http://10.0.0.2:99999/"),
		TEXT("http://10.0.0.2:80a/"), TEXT("http://10.0.0.2/wiki page"), TEXT("http://10.0.0.2\\@example.com/"), TEXT("javascript:alert(1)"), TEXT("http://[::1]/")})
	{
		TestFalse(FString::Printf(TEXT("not taken: '%s'"), Refused), Wiki::IsAddressTaken(Refused));
	}
	TestEqual(TEXT("the host, without the port, in lower case"), Wiki::HostOf(TEXT("HTTP://LocalHost:8080/wiki/Home")), FString(TEXT("localhost")));
	TestEqual(TEXT("the host of the test wiki"), Wiki::HostOf(TEXT("http://10.0.0.2:8080/wiki/Home")), FString(TEXT("10.0.0.2")));

	// The kept address: a taken text is kept, another text is not and shows the notice, an empty text clears it.
	FOptionScope Scope;
	TestTrue(TEXT("off by default, no address"), !Wiki::IsOn() && Wiki::Address().IsEmpty());
	const int32 Serial = Wiki::Serial();
	TestTrue(TEXT("a private address is taken"), Wiki::SetAddressText(TEXT(" http://10.0.0.2:8080/wiki/Home "), TEXT("test")));
	TestEqual(TEXT("and kept, trimmed"), Wiki::Address(), FString(TEXT("http://10.0.0.2:8080/wiki/Home")));
	TestTrue(TEXT("the change is counted"), Wiki::Serial() > Serial);
	TestFalse(TEXT("a public address is not taken"), Wiki::SetAddressText(TEXT("https://example.com/wiki"), TEXT("test")));
	TestEqual(TEXT("the notice shows"), PersonalUIShortcutBars::LastNotice(), FString(Wiki::AddressNotice));
	TestEqual(TEXT("the address kept before stays"), Wiki::Address(), FString(TEXT("http://10.0.0.2:8080/wiki/Home")));
	TestTrue(TEXT("an empty text clears it"), Wiki::SetAddressText(TEXT(""), TEXT("test")) && Wiki::Address().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiOptionTest, "ACE.Personal.UI.Wiki.Option",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiOptionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	FOptionScope Scope;
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	const TSharedRef<SPersonalUISettingsPage> Config = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	const TSharedPtr<SPersonalUICheck> Check = Config->GetCheck(Wiki::OptionLabel);
	const TSharedPtr<SPersonalUITextInput> Field = Config->GetField(SPersonalUISettingsPage::WikiAddressField);
	if (!TestTrue(TEXT("the check box Self Hosted Wiki Page and the address box are on Settings, Config"), Check.IsValid() && Field.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("its label reads Self Hosted Wiki Page; there is no check box named Wiki Window any more"), FString(Wiki::OptionLabel) == TEXT("Self Hosted Wiki Page")
		&& Config->GetPlaced().Contains(TEXT("content:check Self Hosted Wiki Page")) && !Config->GetCheck(TEXT("Wiki Window")).IsValid() && !Config->GetPlaced().Contains(TEXT("content:check Wiki Window")));
	TestTrue(TEXT("a check box, off by default"), Check->GetKind() == EPersonalUICheckKind::Checkbox && !Check->IsChecked() && !Wiki::IsOn());
	TestTrue(TEXT("no Wiki Dark Mode row"), !Config->GetCheck(TEXT("Wiki Dark Mode")).IsValid());
	// The two rows: the check box in the rows of User Interface Options, the address box under it, 32 high, as wide as the rows.
	const FIntRect* CheckAt = Config->GetPlaced().Find(*(FString(TEXT("content:check ")) + Wiki::OptionLabel));
	const FIntRect* FieldAt = Config->GetPlaced().Find(TEXT("content:field Wiki Address"));
	// Plan 47: the four terrain rows come between Rotate Compass with Character and this one; the last of them is Map Contour Lines.
	const FIntRect* Above = Config->GetPlaced().Find(TEXT("content:check Map Contour Lines"));
	if (TestTrue(TEXT("both rows are placed, under Map Contour Lines"), CheckAt && FieldAt && Above))
	{
		TestTrue(TEXT("the check box is the next row (32 below)"), CheckAt->Min.X == Above->Min.X && CheckAt->Min.Y == Above->Min.Y + 32);
		TestTrue(TEXT("the address box is under it, 32 high"), FieldAt->Min.X == CheckAt->Min.X && FieldAt->Min.Y == CheckAt->Min.Y + 32 && FieldAt->Height() == 32);
	}
	// Not available while the check box is off.
	TestTrue(TEXT("off: the address box is drawn not available and cannot be used"), !Field->IsEnabled() && FMath::IsNearlyEqual(Field->GetRenderOpacity(), .45f));
	Check->Click();
	Config->SlatePrepass(1.f);
	Config->Tick(FGeometry(), 0.0, 0.f);
	TestTrue(TEXT("a click turns the option on at once"), Wiki::IsOn() && Check->IsChecked());
	TestTrue(TEXT("on: the address box can be used"), Field->IsEnabled() && FMath::IsNearlyEqual(Field->GetRenderOpacity(), 1.f));
	Wiki::SetOn(false, TEXT("test"));
	Config->Tick(FGeometry(), 0.0, 0.f);
	TestTrue(TEXT("turned off elsewhere: the page's controls follow"), !Check->IsChecked() && !Field->IsEnabled());
	// A page made while the option is on, with an address kept: the box shows it.
	Wiki::SetOn(true, TEXT("test"));
	Wiki::SetAddressText(TEXT("http://192.168.1.20/wiki/Home"), TEXT("test"));
	const TSharedRef<SPersonalUISettingsPage> Again = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	const TSharedPtr<SPersonalUITextInput> FieldAgain = Again->GetField(SPersonalUISettingsPage::WikiAddressField);
	TestTrue(TEXT("made with the option on: checked, the address shown, available"), Again->GetCheck(Wiki::OptionLabel)->IsChecked() && FieldAgain->IsEnabled()
		&& FieldAgain->GetText().ToString() == TEXT("http://192.168.1.20/wiki/Home"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiNamesTest, "ACE.Personal.UI.Wiki.Names",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiNamesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	namespace Keys = PersonalNewInterfaceKeys;
	namespace Binds = PersonalUIKeybinds;
	// --- Only the label changed: a setting saved before the new label still turns the option on ---------------------------------------------
	{
		const FString PreviousIni = GGameUserSettingsIni;
		FConfigFile File;
		File.NoSave = true;
		GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIWiki/WikiNames.ini");
		GConfig->SetFile(GGameUserSettingsIni, &File);
		ON_SCOPE_EXIT
		{
			GGameUserSettingsIni = PreviousIni;
			Wiki::ResetForTests(false);
		};
		GConfig->SetBool(TEXT("Personal.UI"), TEXT("WikiWindow"), true, GGameUserSettingsIni);
		GConfig->SetString(TEXT("Personal.UI"), TEXT("WikiAddress"), TEXT("http://10.0.0.2:8080/wiki/Home"), GGameUserSettingsIni);
		Wiki::ResetForTests(false);
		TestTrue(TEXT("settings saved under the old label keep working ([Personal.UI] WikiWindow, WikiAddress)"), Wiki::IsOn() && Wiki::Address() == TEXT("http://10.0.0.2:8080/wiki/Home"));
		Wiki::SetOn(false, TEXT("test"));
		bool bKept = true;
		TestTrue(TEXT("and the option is still written there"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("WikiWindow"), bKept, GGameUserSettingsIni) && !bKept);
	}

	// --- The Keybinds entry: Wiki Window, in the group and the form of the other window entries, no key at first -------------------------------
	const FKey Command = ACEInputBindings::Action(Wiki::KeyCommand);
	const FKey Compass = Keys::ActionKey(TEXT("Compass"));
	const Binds::FCommand* Entry = Binds::FindCommand(Command);
	const Binds::FCommand* Other = Binds::FindCommand(Compass);
	if (!TestTrue(TEXT("Keybinds has the entry, and the Compass entry to compare with"), Entry && Other))
	{
		return false;
	}
	TestTrue(TEXT("it is named Wiki Window"), Entry->Label == TEXT("Wiki Window"));
	TestTrue(FString::Printf(TEXT("it is in the group of the other window entries (%s), in their form (no context)"), Binds::Groups()[Entry->Group]), Entry->Group == Other->Group
		&& FString(Binds::Groups()[Entry->Group]) == TEXT("UI") && Entry->Context == Other->Context && Entry->Context == 0);
	{
		const TArray<Binds::FCommand> Group = Binds::CommandsOf(Entry->Group);
		const int32 At = Group.IndexOfByPredicate([Command](const Binds::FCommand& C) { return C.Key == Command; });
		const int32 CompassAt = Group.IndexOfByPredicate([Compass](const Binds::FCommand& C) { return C.Key == Compass; });
		TestTrue(TEXT("once, after Compass"), At == CompassAt + 1 && Group.FilterByPredicate([](const Binds::FCommand& C) { return C.Label == TEXT("Wiki Window"); }).Num() == 1);
	}
	{
		bool bListed = false;
		for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
		{
			if (A.Key == Command)
			{
				// (The client fills every action's default keys up to its slots; none of them is a key.)
				bListed = FString(A.Page) == TEXT("UI") && FString(A.Label) == TEXT("Wiki Window") && A.Context == 0
					&& !A.DefaultBindings.ContainsByPredicate([](const FInputChord& Chord) { return Chord.Key.IsValid(); });
			}
		}
		TestTrue(TEXT("the client's own action list has it, on the UI page, with no default key"), bListed);
		const Binds::FKeySet Defaults = Binds::DefaultSet();
		const TArray<Keys::FKeySet::FSlot>* Slots = Defaults.Bindings.Find(Command);
		bool bNoKey = Slots && Slots->Num() == ACEInputBindings::BindingSlots;
		for (int32 S = 0; bNoKey && S < Slots->Num(); ++S)
		{
			bNoKey = !(*Slots)[S].Chord.Key.IsValid() && (*Slots)[S].ControllerModifiers.IsEmpty();
		}
		TestTrue(TEXT("the default table has it, with no key"), bNoKey);
	}

	// --- What the key does --------------------------------------------------------------------------------------------------------------------
	FOptionScope Scope;
	FMapScope Map(TEXT("WikiNames"));
	FStandInScope StandIn;
	PersonalUIScale::SetTestStep(100);
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
	Wiki::SetAddressText(TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("test"));
	Wiki::Tick();
	Keys::RunWikiKey(TEXT("test"));
	TestTrue(TEXT("the option off: the key does nothing"), !Wiki::IsOn() && !Wiki::IsWindowOpen() && StandIn.Made == 0);
	Wiki::SetOn(true, TEXT("test"));
	Wiki::Tick();
	Keys::RunWikiKey(TEXT("test"));
	TestTrue(TEXT("the option on: the key opens the window"), Wiki::IsWindowOpen() && StandIn.Made == 1);
	Keys::RunWikiKey(TEXT("test"));
	TestTrue(TEXT("pressed again: it closes the window"), !Wiki::IsWindowOpen() && !Wiki::IsMinimized());
	Keys::RunWikiKey(TEXT("test"));
	Wiki::SetMinimized(true, TEXT("test"));
	TestTrue(TEXT("minimized"), Wiki::IsMinimized() && !Wiki::IsWindowOpen());
	Keys::RunWikiKey(TEXT("test"));
	TestTrue(TEXT("the key brings a minimized window back"), Wiki::IsWindowOpen() && !Wiki::IsMinimized() && StandIn.Made == 1);
	Wiki::SetOn(false, TEXT("test"));
	Wiki::Tick();
	Keys::RunWikiKey(TEXT("test"));
	TestTrue(TEXT("the option off again: nothing"), !Wiki::IsWindowOpen());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiNotLoadedTest, "ACE.Personal.UI.Wiki.NotLoaded",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiNotLoadedTest::RunTest(const FString& Parameters)
{
	// Standards 3.8: with the window never opened in this run, nothing of the browser is loaded. The tests of this group make no
	// real browser (the group that does is ACE.PersonalWiki), so the engine's module must still be unloaded here.
	TestFalse(TEXT("the engine's WebBrowser module is not loaded"), PersonalUIWikiBrowser::IsModuleLoaded());
	TestEqual(TEXT("no browser was made"), PersonalUIWikiBrowser::NumMade(), 0);
	return true;
}
#endif
