#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "ACECharacterOptions.h"
#include "ACERetailChat.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUICommunity.h"
#include "Personal/UI/PersonalUIQuests.h"
#include "Personal/UI/PersonalUISpells.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIResourceResolver.h"
#include "UI/ACEVideoSettingsWidget.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "ACECameraSettings.h"
#include "ACERuntimeOptions.h"
#include "ACEScreenshotSettings.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/EditableTextBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PersonalUISettingsTests
{
	/** A settings file of its own and a fake client: nothing reaches the player's settings or a server. */
	struct FSettingsWorld
	{
		FString PreviousIni;
		FConfigFile File;
		uint32 O1 = ACECharacterOptions::Options1Default;
		uint32 O2 = ACECharacterOptions::Options2Default;
		TArray<uint64> Chat = {ACERetailChat::MainWindowDefault, ACERetailChat::FloatyDefaults[0], ACERetailChat::FloatyDefaults[1], ACERetailChat::FloatyDefaults[2],
			ACERetailChat::FloatyDefaults[3]};
		FVector2D Opacity = FVector2D(.5f, 1.f);
		TArray<FString> Sent;
		TArray<FString> Retail;
		PersonalUISettings::FEnv Env;

		FSettingsWorld()
		{
			PreviousIni = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUISettings.ini");
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			Env.Options1 = [this] { return O1; };
			Env.Options2 = [this] { return O2; };
			Env.SendOption = [this](int32 Option, bool bOn)
			{
				// The client keeps the option as it sends it (FACESession::SendSetSingleCharacterOption).
				const FACECharacterOptionDesc* D = ACECharacterOptions::Find(Option);
				uint32& W = D->bInOptions2 ? O2 : O1;
				W = bOn ? (W | D->Flag) : (W & ~D->Flag);
				Sent.Add(FString::Printf(TEXT("0x%02X %d"), Option, bOn ? 1 : 0));
			};
			Env.SyncRetailOption = [this](int32 Option, bool bOn) { Retail.Add(FString::Printf(TEXT("option 0x%02X %d"), Option, bOn ? 1 : 0)); };
			Env.ChatFilter = [this](int32 W) { return Chat.IsValidIndex(W) ? Chat[W] : 0ull; };
			Env.SetChatFilters = [this](const TArray<uint64>& Masks) { Chat = Masks; Retail.Add(TEXT("chat filters")); };
			Env.ChatOpacity = [this] { return Opacity; };
			Env.SetChatOpacity = [this](float I, float A) { Opacity = FVector2D(I, A); Retail.Add(TEXT("chat opacity")); };
			Env.ClickRetail = [this](const FString& Name) { Retail.Add(TEXT("click ") + Name); return true; };
			PersonalUISettings::SetEnvForTests(&Env);
		}

		~FSettingsWorld()
		{
			PersonalUISettings::SetEnvForTests(nullptr);
			GGameUserSettingsIni = PreviousIni;
		}

		void SetLive(int32 Option, bool bOn)
		{
			const FACECharacterOptionDesc* D = ACECharacterOptions::Find(Option);
			uint32& W = D->bInOptions2 ? O2 : O1;
			W = bOn ? (W | D->Flag) : (W & ~D->Flag);
		}
	};

	FIntRect PlacedRect(const TMap<FString, FIntRect>& Placed, const FString& Name)
	{
		const FIntRect* R = Placed.Find(Name);
		return R ? *R : FIntRect();
	}
}

// The lists: the Character page's rows against the client's list (count and order of the binder's OptionsRows), labels in title case;
// the chat groups; the Game Play buttons and their retail elements.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsListsTest, "ACE.Personal.UI.Settings.Lists",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsListsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettings;
	const TArray<FCharacterRow>& Rows = CharacterRows();
	int32 Headings = 0, Options = 0;
	TArray<FString> HeadingNames;
	for (const FCharacterRow& R : Rows)
	{
		Headings += R.Option == INDEX_NONE ? 1 : 0;
		Options += R.Option != INDEX_NONE ? 1 : 0;
		if (R.Option == INDEX_NONE)
		{
			HeadingNames.Add(R.Label);
		}
	}
	TestEqual(TEXT("52 options"), Options, 52);
	TestEqual(TEXT("6 headings"), FString::Join(HeadingNames, TEXT(", ")), FString(TEXT("UI Behavior, UI Display, Grouping, Other Players, Character Behavior, Chat")));
	// The binder builds its list from the same rows: the same count (the order is the binder's code, copied).
	UACEUIGameplayBinder* Binder = NewObject<UACEUIGameplayBinder>();
	TestEqual(TEXT("as many rows as the client's Character tab"), Rows.Num(), FPersonalNewInterface::RetailOptionsRowCount(Binder, TEXT("CharacterSettingsPage")));
	// Every character option of the client's table on its page: the Character page has all of them but mouse turning (Config).
	TArray<const FACECharacterOptionDesc*> Page;
	ACECharacterOptions::GetPageOptions(ACECharacterOptions::PageCharacter, Page);
	TestEqual(TEXT("every Character option of the client's table"), Page.Num(), Options);
	TestEqual(TEXT("first row"), Rows[1].Label, FString(TEXT("Keep Combat Targets in View")));
	TestEqual(TEXT("title case"), TitleCase(TEXT("pick up items into main pack")), FString(TEXT("Pick Up Items Into Main Pack")));
	TestEqual(TEXT("title case, small words"), TitleCase(TEXT("show your helm or head gear")), FString(TEXT("Show Your Helm or Head Gear")));
	TestEqual(TEXT("title case, hyphen"), TitleCase(TEXT("auto-repeat attacks")), FString(TEXT("Auto-Repeat Attacks")));
	TestEqual(TEXT("title case keeps capitals"), TitleCase(TEXT("Listen to LFG chat")), FString(TEXT("Listen to LFG Chat")));
	// Stage F side item 3: the last word is always capitalized.
	TestEqual(TEXT("title case, the last word"), TitleCase(TEXT("Zoom camera in")), FString(TEXT("Zoom Camera In")));
	TestEqual(TEXT("title case, the last word of two"), TitleCase(TEXT("log in")), FString(TEXT("Log In")));
	TestEqual(TEXT("title case, a small word not last"), TitleCase(TEXT("zoom in on target")), FString(TEXT("Zoom in on Target")));
	// The labels exactly as the README's second delivery lists them (capitals included), in order.
	const TCHAR* Readme = TEXT("UI Behavior|Keep Combat Targets in View|Salvage Multiple Materials at Once|Pick Up Items Into Main Pack|")
		TEXT("UI Display|Vivid Targeting Indicator|Display 3D Tooltips|Show Coordinates by the Radar|Side by Side Vitals|Display Spell Durations|Disable Most Weather Effects|")
		TEXT("Disable Distance Fog|Always Daylight Outdoors|Disable House Restriction Effects|Use Crafting Success Dialog|Confirm Use of Rare Gems|Display Timestamps|")
		TEXT("Filter Language|Show Your Helm or Head Gear|Show Your Cloak|Lock UI|")
		TEXT("Grouping|Ignore Allegiance Requests|Ignore Fellowship Requests|Show Allegiance Logons|Share Fellowship XP and Luminance|Share Fellowship Loot|Auto-Accept Fellowship Requests|")
		TEXT("Other Players|Accept Corpse Looting Permissions|Attempt to Deceive Other Players|Let Other Players Give You Items|Ignore All Trade Requests|Drag Item to Player Opens Trade|")
		TEXT("Others May See Your Date of Birth|Others May See Your Age|Others May See Your Chess Rank|Others May See Your Fishing Skill|Others May See Your Deaths|")
		TEXT("Others May See Your Titles|Appear Offline|")
		TEXT("Character Behavior|Run as Default Movement|Advanced Combat Interface|Auto-Target|Auto-Repeat Attacks|Use Charge Attack|Lead Missile Targets|Use Fast Missiles|")
		TEXT("Chat|Stay in Chat Mode After Sending|Listen to Allegiance Chat|Listen to General Chat|Listen to Trade Chat|Listen to LFG Chat|Listen to Roleplay Chat|")
		TEXT("Listen to Society Chat|Listen to PK Death Messages");
	TArray<FString> Labels;
	for (const FCharacterRow& R : Rows)
	{
		Labels.Add(R.Label);
	}
	TestEqual(TEXT("the Character labels as the README lists them"), FString::Join(Labels, TEXT("|")), FString(Readme));
	TArray<FString> Groups;
	for (const FChatGroup& G : ChatGroups())
	{
		Groups.Add(G.Label);
	}
	TestEqual(TEXT("the 15 chat groups, as the README names them"), FString::Join(Groups, TEXT("|")),
		FString(TEXT("Gameplay|Combat|Magic|Area Speech|Tells|Allegiance|Fellowship|General|Trade|LFG|Roleplay|Society|Errors|Assessment Notices|Plugin Chat")));
	TArray<FString> Buttons;
	for (const TCHAR* B : GamePlayButtons())
	{
		Buttons.Add(B);
		// Keybinds (gvbz, 2026-12-22) opens the own page: no element of retail's.
		TestEqual(FString::Printf(TEXT("%s has retail's element"), B), !RetailButtonName(B).IsEmpty(), FString(B) != TEXT("Keybinds"));
	}
	TestEqual(TEXT("Game Play buttons in order"), FString::Join(Buttons, TEXT("|")), FString(TEXT("Leave World|Quit|Help|Keybinds|Plugin Manager|Reset Graphics")));
	return true;
}

// UI fixes (2026-12-08; rewritten from the draft's test): the options layer takes effect at once. Character: a check box sends its one
// option at once, only when it changes it, and retail's copy is told; Defaults sends only what differs. Chat: a group and the linked
// opacities set at once; the main window's Gameplay stays; Defaults. Defaults asks first, with Defaults and Cancel.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsOptionsTest, "ACE.Personal.UI.Settings.Options",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettings;
	using namespace PersonalUISettingsTests;
	FSettingsWorld W;
	// Character.
	TestTrue(TEXT("a check box sends its option at once"), SetCharacterOption(0x07, true, TEXT("test")));
	TestTrue(TEXT("and another"), SetCharacterOption(0x25, false, TEXT("test")));
	TestFalse(TEXT("an option already so is not sent"), SetCharacterOption(0x07, true, TEXT("test")));
	TestEqual(TEXT("single-option messages, only what changed"), FString::Join(W.Sent, TEXT(", ")), FString(TEXT("0x07 1, 0x25 0")));
	TestEqual(TEXT("retail's Character tab told after each"), FString::Join(W.Retail, TEXT(", ")), FString(TEXT("option 0x07 1, option 0x25 0")));
	TestTrue(TEXT("the box shows the client's option"), IsOptionSet(0x07) && !IsOptionSet(0x25));
	W.Sent.Reset();
	TestEqual(TEXT("Defaults: only the two that differ are sent"), DefaultsCharacter(TEXT("test")), 2);
	bool bAllDefaults = true;
	for (const FCharacterRow& R : CharacterRows())
	{
		if (const FACECharacterOptionDesc* D = R.Option == INDEX_NONE ? nullptr : ACECharacterOptions::Find(R.Option))
		{
			bAllDefaults &= IsOptionSet(R.Option) == (((D->bInOptions2 ? ACECharacterOptions::Options2Default : ACECharacterOptions::Options1Default) & D->Flag) != 0);
		}
	}
	TestTrue(TEXT("Defaults: retail's defaults in effect"), bAllDefaults);

	// Chat.
	W.Retail.Reset();
	TestTrue(TEXT("window 1 shows Tells by default"), HasGroup(ChatFilter(1), 4));
	SetChatGroup(1, 4, false, TEXT("test"));
	TestTrue(TEXT("a group off at once"), !HasGroup(W.Chat[1], 4));
	SetChatGroup(3, 8, true, TEXT("test"));
	TestTrue(TEXT("a group on at once"), HasGroup(W.Chat[3], 8));
	SetChatGroup(0, 0, false, TEXT("test"));
	TestTrue(TEXT("the main window keeps Gameplay"), HasGroup(W.Chat[0], 0));
	SetChatOpacity(true, .3f);
	TestEqual(TEXT("active below inactive pulls inactive down (linked), at once"), W.Opacity, FVector2D(.3f, .3f));
	SetChatOpacity(false, .8f);
	TestEqual(TEXT("inactive above active pushes active up"), W.Opacity, FVector2D(.8f, .8f));
	DefaultsChat(TEXT("test"));
	TestTrue(TEXT("Defaults: the masks at once"), HasGroup(W.Chat[1], 4) && !HasGroup(W.Chat[3], 8));
	TestEqual(TEXT("Defaults: the opacities at once"), W.Opacity, FVector2D(.5f, 1.f));

	// Defaults asks first: Cancel changes nothing, Defaults sets the page's options.
	TArray<FString> Asked;
	FString Answer = TEXT("Cancel");
	W.Env.Ask = [&Asked, &Answer](const FString& Text, const TArray<FString>& Buttons, TFunction<void(const FString&)> OnAnswer)
	{
		Asked.Add(Text + TEXT(" [") + FString::Join(Buttons, TEXT(", ")) + TEXT("]"));
		OnAnswer(Answer);
	};
	SetCharacterOption(0x07, true, TEXT("test"));
	W.Sent.Reset();
	AskDefaults(EPersonalUISettingsPage::Character, TEXT("test"));
	TestEqual(TEXT("the question, its buttons Defaults and Cancel"), Asked.Num() ? Asked[0] : FString(),
		FString(TEXT("Set every option on this page to its default? [Defaults, Cancel]")));
	TestTrue(TEXT("Cancel: nothing sent"), W.Sent.IsEmpty() && IsOptionSet(0x07));
	Answer = TEXT("Defaults");
	AskDefaults(EPersonalUISettingsPage::Character, TEXT("test"));
	TestEqual(TEXT("Defaults: the option sent at once"), FString::Join(W.Sent, TEXT(", ")), FString(TEXT("0x07 0")));
	W.Env.Ask = nullptr;

	// Game Play buttons: retail's own handler.
	W.Retail.Reset();
	TestTrue(TEXT("Help done"), ClickGamePlay(TEXT("Help"), TEXT("test")));
	TestFalse(TEXT("Keyboard Layout is no button any more (package check, 2026-12-12)"), ClickGamePlay(TEXT("Keyboard Layout"), TEXT("test")));
	TestEqual(TEXT("through retail's element"), FString::Join(W.Retail, TEXT(", ")), FString(TEXT("click GameplayOptions_Help_Button")));
	return true;
}

// Retail's copies follow an own write (a real binder): the Character tab's draft and snapshot, the chat Reset snapshots.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsRetailCopyTest, "ACE.Personal.UI.Settings.RetailCopy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsRetailCopyTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsTests;
	FSettingsWorld W;
	UACEUIGameplayBinder* Binder = NewObject<UACEUIGameplayBinder>();
	uint32 D1, D2, S1, S2;
	FPersonalNewInterface::SyncRetailCharacterOption(Binder, 0x07, true);
	FPersonalNewInterface::SyncRetailCharacterOption(Binder, 0x2F, true);
	FPersonalNewInterface::RetailCharacterDraftForTests(Binder, D1, D2, S1, S2);
	TestTrue(TEXT("option 1 word: draft and snapshot"), (D1 & 0x80u) && (S1 & 0x80u));
	TestTrue(TEXT("option 2 word: draft and snapshot"), (D2 & 0x00100000u) && (S2 & 0x00100000u));
	FPersonalNewInterface::SyncRetailCharacterOption(Binder, 0x07, false);
	FPersonalNewInterface::RetailCharacterDraftForTests(Binder, D1, D2, S1, S2);
	TestTrue(TEXT("off again"), !(D1 & 0x80u) && !(S1 & 0x80u));
	FPersonalNewInterface::SetRetailChatFilters(Binder, {0x1234ull});
	TestEqual(TEXT("the main window's mask"), FPersonalNewInterface::RetailChatFilter(Binder, 0), 0x1234ull);
	const TArray<uint64> Snap = FPersonalNewInterface::RetailChatSnapshotForTests(Binder);
	TestTrue(TEXT("the Reset snapshot follows"), Snap.Num() >= 1 && Snap[0] == 0x1234ull);
	FPersonalNewInterface::SetRetailChatOpacity(Binder, .9f, .4f);
	TestEqual(TEXT("opacities linked as retail links them"), FPersonalNewInterface::RetailChatOpacity(Binder), FVector2D(.9f, .9f));
	return true;
}

// The takeover: Escape and the gem (ShowPanelPage) open Game Play; the O and F11 keys (ToggleGameplayPanel, no tab) the page shown
// last, and close it again; the Config action (tab ConfigPage) opens Config.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsTakeoverTest, "ACE.Personal.UI.Settings.Takeover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsTakeoverTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsTests;
	FSettingsWorld W;
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUISettings.windows.json"));
	PersonalUIMenu::RegisterKeys();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT
	{
		FPersonalNewInterface::SetActive(false);
		PersonalUIMenu::UnregisterKeys();
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::CloseAll();
		PersonalUIWindows::SetSavePathForTests(FString());
	};
	const int32 Settings = PersonalUIMenu::FindSection(TEXT("Settings"));
	TestTrue(TEXT("the options panel is taken over (the Settings gem is enabled)"), FPersonalNewInterface::HasPageTakeover(TEXT("OptionsPanel_Field")));
	TestTrue(TEXT("Escape, no window: taken"), FPersonalNewInterface::ShowPanelPage(nullptr, TEXT("OptionsPanel_Field")));
	FString Front = PersonalUIMenu::FrontWindow();
	TestTrue(TEXT("Escape opens Settings on Game Play"), PersonalUIMenu::SectionOf(Front) == Settings && PersonalUIMenu::PageOf(Front) == int32(EPersonalUISettingsPage::GamePlay));
	TestTrue(TEXT("a second Escape closes it (the main menu window's Escape)"), FPersonalNewInterface::HandleEscape(false) && PersonalUIMenu::OpenWindows().Num() == 0);
	// Another page shown: O opens the page shown last.
	PersonalUIMenu::SectionKey(Settings, int32(EPersonalUISettingsPage::Chat), TEXT("test"));
	PersonalUIMenu::CloseAll(TEXT("test"));
	TestEqual(TEXT("the last page is Chat"), PersonalUISettings::LastPage(), EPersonalUISettingsPage::Chat);
	TestTrue(TEXT("O: taken"), FPersonalNewInterface::ToggleGameplayPanel(nullptr, TEXT("OptionsPanel_Field"), FString()));
	Front = PersonalUIMenu::FrontWindow();
	TestTrue(TEXT("O opens the page shown last"), PersonalUIMenu::SectionOf(Front) == Settings && PersonalUIMenu::PageOf(Front) == int32(EPersonalUISettingsPage::Chat));
	FPersonalNewInterface::ToggleGameplayPanel(nullptr, TEXT("OptionsPanel_Field"), FString());
	TestEqual(TEXT("O again closes it"), PersonalUIMenu::OpenWindows().Num(), 0);
	// The gem's path (ShowPanelPage) opens Game Play even after Chat was shown.
	FPersonalNewInterface::ShowPanelPage(nullptr, TEXT("OptionsPanel_Field"));
	TestEqual(TEXT("the gem opens Game Play"), PersonalUIMenu::PageOf(PersonalUIMenu::FrontWindow()), int32(EPersonalUISettingsPage::GamePlay));
	PersonalUIMenu::CloseAll(TEXT("test"));
	// The Config action (tab ConfigPage): the Config page; again: closed.
	TestTrue(TEXT("the Config action is taken"), FPersonalNewInterface::ToggleGameplayPanel(nullptr, TEXT("OptionsPanel_Field"), TEXT("ConfigPage")));
	TestEqual(TEXT("the Config action opens Config"), PersonalUIMenu::PageOf(PersonalUIMenu::FrontWindow()), int32(EPersonalUISettingsPage::Config));
	FPersonalNewInterface::ToggleGameplayPanel(nullptr, TEXT("OptionsPanel_Field"), TEXT("ConfigPage"));
	TestEqual(TEXT("the Config action again closes it"), PersonalUIMenu::OpenWindows().Num(), 0);
	PersonalUIMenu::CloseAll(TEXT("test"));
	FPersonalNewInterface::SetActive(false);
	TestFalse(TEXT("new interface off: retail's panel"), FPersonalNewInterface::ShowPanelPage(nullptr, TEXT("OptionsPanel_Field")));
	return true;
}

// The Interface group's settings: saved at once, read by the paint functions (the ground color, the main window's background share
// for the main menu window only, the pack ground, the target bar's solid parts).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsInterfaceTest, "ACE.Personal.UI.Settings.Interface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsInterfaceTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsTests;
	using PersonalUIInterfaceLook::EOpacity;
	FSettingsWorld W;
	TestEqual(TEXT("Umber by default"), PersonalUIInterfaceLook::GetBackground(), 0);
	TestEqual(TEXT("the window ground is Umber #19140E"), SPersonalUIWindow::GroundColor(), FLinearColor(FColor(0x19, 0x14, 0x0E)));
	const TCHAR* Names[] = {TEXT("Umber"), TEXT("Grey"), TEXT("Slate Blue"), TEXT("Oxblood"), TEXT("Moss"), TEXT("Violet Dusk")};
	const FColor Colors[] = {FColor(0x19, 0x14, 0x0E), FColor(0x15, 0x15, 0x17), FColor(0x0F, 0x14, 0x1B), FColor(0x1A, 0x0F, 0x0E), FColor(0x10, 0x16, 0x10), FColor(0x15, 0x11, 0x1B)};
	for (int32 I = 0; I < 6; ++I)
	{
		PersonalUIInterfaceLook::SetBackground(I);
		FString Stored;
		GConfig->GetString(TEXT("Personal.UI"), TEXT("BackgroundColor"), Stored, GGameUserSettingsIni);
		TestEqual(FString::Printf(TEXT("%s saved"), Names[I]), Stored, FString(Names[I]));
		TestEqual(FString::Printf(TEXT("%s: the window ground at once"), Names[I]), SPersonalUIWindow::GroundColor(), FLinearColor(Colors[I]));
	}
	TestEqual(TEXT("main default 100"), PersonalUIInterfaceLook::GetOpacity(EOpacity::MainWindow), 100);
	TestEqual(TEXT("pack default 60 (today's look)"), PersonalUIInterfaceLook::GetOpacity(EOpacity::PackWindow), 60);
	TestEqual(TEXT("target bar default 100"), PersonalUIInterfaceLook::GetOpacity(EOpacity::TargetBar), 100);
	PersonalUIInterfaceLook::SetOpacity(EOpacity::PackWindow, 5);
	TestEqual(TEXT("at least 20"), PersonalUIInterfaceLook::GetOpacity(EOpacity::PackWindow), 20);
	PersonalUIInterfaceLook::SetOpacity(EOpacity::MainWindow, 45);
	TestEqual(TEXT("whole percent, as an alpha"), PersonalUIInterfaceLook::Alpha(EOpacity::MainWindow), .45f);
	const TSharedRef<SPersonalUIWindow> Main = SNew(SPersonalUIWindow).bMainWindowOpacity(true);
	const TSharedRef<SPersonalUIWindow> Question = SNew(SPersonalUIWindow);
	TestEqual(TEXT("the main menu window's background at the setting"), Main->BackgroundAlpha(), .45f);
	TestEqual(TEXT("a question window stays solid"), Question->BackgroundAlpha(), 1.f);
	// The target bar (run 2): only the two gold lines stay solid; the black middle, the stance picture and the bag fade.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const PersonalUITargetToolbar::FLayoutPx L = PersonalUITargetToolbar::Layout(Step);
		const TArray<FIntRect> Solid = PersonalUITargetToolbar::SolidGroundParts(L, Step);
		const FIntPoint Middle((L.Stance.Max.X + L.Pack.Min.X) / 2, (L.Ground.Min.Y + L.Ground.Max.Y) / 2);
		auto IsSolid = [&Solid](FIntPoint P) { return Solid.ContainsByPredicate([&P](const FIntRect& R) { return R.Contains(P); }); };
		TestEqual(FString::Printf(TEXT("%d%%: two solid parts, the gold lines"), Step), Solid.Num(), 2);
		TestFalse(FString::Printf(TEXT("%d%%: the middle fades"), Step), IsSolid(Middle));
		TestFalse(FString::Printf(TEXT("%d%%: the stance picture fades"), Step), IsSolid(FIntPoint((L.Stance.Min.X + L.Stance.Max.X) / 2, Middle.Y)));
		TestFalse(FString::Printf(TEXT("%d%%: the bag fades"), Step), IsSolid(FIntPoint((L.Pack.Min.X + L.Pack.Max.X) / 2, Middle.Y)));
		TestTrue(FString::Printf(TEXT("%d%%: the top line solid, across the whole ground"), Step), IsSolid(FIntPoint(Middle.X, L.Ground.Min.Y)) && IsSolid(L.Ground.Min));
		TestTrue(FString::Printf(TEXT("%d%%: the bottom line solid"), Step), IsSolid(FIntPoint(Middle.X, L.Ground.Max.Y - 1)));
	}
	PersonalUIWindowSettings::SetSnapSaved(false);
	TestFalse(TEXT("Snap Windows saved off"), PersonalUIWindowSettings::IsSnapSaved());
	PersonalUIWindowSettings::SetSnapSaved(true);
	TestTrue(TEXT("Snap Windows saved on"), PersonalUIWindowSettings::IsSnapSaved());
	return true;
}

// The pages at every step: their pieces and the spacing rule (16 css px from the body's edges; the scroll box or the footer ending
// on the bottom line); the rows against the lists; the disabled rows do nothing. UI fixes (2026-12-08): no Apply and no Reset; the
// footer has only Defaults, at the right.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsPagesTest, "ACE.Personal.UI.Settings.Pages",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsPagesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsTests;
	FSettingsWorld W;
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		const int32 Pad = PersonalUISizes::CssPx(16.f, Step);
		auto Bottom = [Step](const FPersonalUIPageArea& A) { return PersonalUISizes::CssPx(A.Bottom(), Step); };
		auto Right = [Step](const FPersonalUIPageArea& A) { return PersonalUISizes::CssPx(A.Right(), Step); };

		// Game Play.
		const TSharedRef<SPersonalUISettingsPage> G = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::GamePlay);
		TestEqual(At + TEXT("Game Play buttons"), FString::Join(G->GetButtonLabels(), TEXT("|")), FString(TEXT("Leave World|Quit|Help|Keybinds|Plugin Manager|Reset Graphics")));
		TestEqual(At + TEXT("the first button 16 from the top"), PlacedRect(G->GetPlaced(), TEXT("button Leave World")).Min.Y, Pad);
		TestEqual(At + TEXT("the buttons close up: Help 42 under Quit"), PlacedRect(G->GetPlaced(), TEXT("button Help")).Min.Y, PersonalUISizes::CssPx(16.f + 84.f, Step));
		// The body split at its center, 16 between the halves: the buttons centered across the left half, the box of User Interface
		// Options and Shortcut Menu Options in the right half, as far from the right edge as the left half is from the left one.
		{
			const FIntRect GBox = PlacedRect(G->GetPlaced(), TEXT("scroll box"));
			const int32 Gap = PersonalUISizes::CssPx(16.f, Step);
			const int32 LeftEnd = GBox.Min.X - Gap;
			TestTrue(At + TEXT("Game Play: the box from the top to the bottom line"), GBox.Min.Y == Pad && FMath::Abs(GBox.Max.Y - Bottom(G->GetArea())) <= 1);
			TestTrue(At + FString::Printf(TEXT("Game Play: the box 16 from the right (%d, %d)"), GBox.Max.X, Right(G->GetArea())), FMath::Abs(GBox.Max.X - Right(G->GetArea())) <= 1);
			TestTrue(At + FString::Printf(TEXT("Game Play: the halves as wide (%d, %d)"), LeftEnd - Pad, GBox.Width()), FMath::Abs((LeftEnd - Pad) - GBox.Width()) <= 1);
			TestTrue(At + TEXT("Game Play: the split at the page's center"), FMath::Abs((LeftEnd + GBox.Min.X) - PersonalUISizes::CssPx(G->GetArea().Left() + G->GetArea().Right(), Step)) <= 2);
			for (const FString& Label : G->GetButtonLabels())
			{
				const FIntRect B = PlacedRect(G->GetPlaced(), TEXT("button ") + Label);
				TestTrue(At + FString::Printf(TEXT("Game Play: %s 276 wide"), *Label), FMath::Abs(B.Width() - PersonalUISizes::CssPx(276.f, Step)) <= 1);
				TestTrue(At + FString::Printf(TEXT("Game Play: %s centered across the left half (%d to %d in %d to %d)"), *Label, B.Min.X, B.Max.X, Pad, LeftEnd),
					FMath::Abs((B.Min.X - Pad) - (LeftEnd - B.Max.X)) <= 1);
			}
			TestFalse(At + TEXT("Game Play: no Defaults"), G->GetButton(TEXT("Defaults")).IsValid());
			TestTrue(At + TEXT("Game Play: the box scrolls"), G->GetScrollBox().IsValid() && G->GetContentHeightCss() > G->GetArea().Height());
			TestEqual(At + TEXT("Game Play: the two groups"), FString::Join(G->GetHeadingTexts(), TEXT("|")), FString(TEXT("User Interface Options|Shortcut Menu Options")));
			// Every row inside the box's content, left of the scrollbar.
			const int32 ContentW = GBox.Width() - PersonalUISizes::CssPx(14.f, Step);
			for (const TPair<FString, FIntRect>& P : G->GetPlaced())
			{
				if (P.Key.StartsWith(TEXT("content:")))
				{
					TestTrue(At + FString::Printf(TEXT("Game Play: %s inside the box (%d to %d of %d)"), *P.Key, P.Value.Min.X, P.Value.Max.X, ContentW), P.Value.Min.X >= 0 && P.Value.Max.X <= ContentW + 1);
				}
			}
			// The rows, in their order: the client's rows of User Interface Options, the interface options, then Shortcut Menu Options.
			const TCHAR* Order[] = {TEXT("content:heading User Interface Options"), TEXT("content:select Chat Font"), TEXT("content:select Chat Font Size"),
				TEXT("content:select Lua Plugin Text Scale"), TEXT("content:slider track Interface Scale"), TEXT("content:select Background Color"),
				TEXT("content:slider track Main Window Opacity"), TEXT("content:slider track Pack Window Opacity"), TEXT("content:toggle Snap Windows"),
				TEXT("content:toggle Health Bars Above Mobs"), TEXT("content:heading Shortcut Menu Options"), TEXT("content:select Shortcut Menu Rows"),
				TEXT("content:toggle Shortcut Range Indicator")};
			int32 Last = -1;
			for (const TCHAR* Name : Order)
			{
				const FIntRect R = PlacedRect(G->GetPlaced(), Name);
				TestTrue(At + FString::Printf(TEXT("Game Play: %s under the row before it"), Name), R.Height() > 0 && R.Min.Y > Last);
				Last = R.Min.Y;
			}
			TestEqual(At + TEXT("Pack Window Opacity shows 60"), G->GetSlider(TEXT("Pack Window Opacity"))->GetValue(), 60.f);
		}

		// Character.
		const TSharedRef<SPersonalUISettingsPage> C = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Character);
		TestEqual(At + TEXT("52 check boxes"), C->GetCheckKeys().Num(), 52);
		TestEqual(At + TEXT("6 headings"), C->GetHeadingTexts().Num(), 6);
		const FIntRect Box = PlacedRect(C->GetPlaced(), TEXT("scroll box"));
		TestEqual(At + TEXT("the scroll box 16 from the left and top"), Box.Min, FIntPoint(Pad, Pad));
		TestTrue(At + TEXT("the scroll box ends 12 above the footer"), FMath::Abs(Box.Max.Y - (PlacedRect(C->GetPlaced(), TEXT("button Defaults")).Min.Y - PersonalUISizes::CssPx(12.f, Step))) <= 1);
		TestTrue(At + TEXT("the footer on the bottom line"), FMath::Abs(PlacedRect(C->GetPlaced(), TEXT("button Defaults")).Max.Y - Bottom(C->GetArea())) <= 1);
		TestTrue(At + TEXT("the footer ends 16 from the right"), FMath::Abs(PlacedRect(C->GetPlaced(), TEXT("button Defaults")).Max.X - Right(C->GetArea())) <= 1);
		TestTrue(At + TEXT("the content scrolls (taller than the box)"), C->GetContentHeightCss() > 538.f);
		TestEqual(At + TEXT("UI fixes: the footer is Defaults alone"), FString::Join(C->GetButtonLabels(), TEXT("|")), FString(TEXT("Defaults")));
		TestTrue(At + TEXT("Defaults always available"), C->GetButton(TEXT("Defaults"))->IsEnabled());

		// Chat.
		const TSharedRef<SPersonalUISettingsPage> H = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Chat);
		TestEqual(At + TEXT("75 check boxes less the main window's Gameplay"), H->GetCheckKeys().FilterByPredicate([](const FString& K) { return K.Contains(TEXT(":")); }).Num(), 74);
		TestFalse(At + TEXT("no box for the main window's Gameplay (Always)"), H->GetCheck(TEXT("0:0")).IsValid());
		TestTrue(At + TEXT("the table fills the column to the bottom line"), FMath::Abs(PlacedRect(H->GetPlaced(), TEXT("table box")).Max.Y - Bottom(H->GetArea())) <= 1);
		// The chat filters' rows under the channels: the table scrolls, with its bar.
		H->SlatePrepass(1.f);
		TestTrue(At + TEXT("the table scrolls (the filter rows)"), H->GetScrollBox()->IsNeeded());
		TestTrue(At + TEXT("the footer on the bottom line"), FMath::Abs(PlacedRect(H->GetPlaced(), TEXT("button Defaults")).Max.Y - Bottom(H->GetArea())) <= 1);
		// Own chat windows, build 2: Hide Chat Window Inputs is no row on the Settings pages any more (the setting is only in the Chat
		// box's right-click list); the sliders above its old place are where they were.
		TestFalse(At + TEXT("no Hide Chat Window Inputs row on Settings, Chat"), H->GetCheck(TEXT("Hide Chat Window Inputs")).IsValid() || H->GetCheckKeys().Contains(TEXT("Hide Chat Window Inputs")));
		TestTrue(At + TEXT("the two opacity sliders are still there"), H->GetSlider(TEXT("Inactive Opacity")).IsValid() && H->GetSlider(TEXT("Active Opacity")).IsValid());
		TestFalse(At + TEXT("UI fixes: Chat has no Apply or Reset"), H->GetButton(TEXT("Apply")).IsValid() || H->GetButton(TEXT("Reset")).IsValid());
		TestTrue(At + TEXT("window 1's Tells box shows what is in effect"), H->GetCheck(TEXT("1:4")) && H->GetCheck(TEXT("1:4"))->IsChecked());

		// Config.
		const TSharedRef<SPersonalUISettingsPage> G2 = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
		TestFalse(At + TEXT("no Hide Chat Window Inputs row on Settings, Config"), G2->GetCheck(TEXT("Hide Chat Window Inputs")).IsValid() || G2->GetCheckKeys().Contains(TEXT("Hide Chat Window Inputs")));
		const FIntRect ConfigBox = PlacedRect(G2->GetPlaced(), TEXT("scroll box"));
		TestEqual(At + TEXT("Config: the scroll box 16 from the left and top"), ConfigBox.Min, FIntPoint(Pad, Pad));
		TestTrue(At + TEXT("Config: the footer on the bottom line"), FMath::Abs(PlacedRect(G2->GetPlaced(), TEXT("button Defaults")).Max.Y - Bottom(G2->GetArea())) <= 1);
		TestTrue(At + TEXT("Config: the footer ends 16 from the right"), FMath::Abs(PlacedRect(G2->GetPlaced(), TEXT("button Defaults")).Max.X - Right(G2->GetArea())) <= 1);
		// User Interface Options and Shortcut Menu Options are on Game Play; what followed them closes up.
		TestEqual(At + TEXT("Config: 6 headings"), FString::Join(G2->GetHeadingTexts(), TEXT("|")),
			FString(TEXT("Sound Options|Camera Options|Graphics Options|Rendering Quality Options|Input Options|Screenshots")));
		TestTrue(At + TEXT("Config: none of the moved rows"), !G2->GetSlider(TEXT("Interface Scale")).IsValid() && !G2->GetSelect(TEXT("Chat Font")).IsValid()
			&& !G2->GetCheck(TEXT("Snap Windows")).IsValid() && !G2->GetSelect(TEXT("Shortcut Menu Rows")).IsValid());
		// After-merge build 2 (gvbz, 2026-12-01): Vertical Vitals Bars left Config (the vitals' buttons switch the saved form).
		TestFalse(At + TEXT("no Vertical Vitals Bars on Config"), G2->GetCheck(TEXT("Vertical Vitals Bars")).IsValid());
		TestTrue(At + TEXT("Config: the content scrolls"), G2->GetContentHeightCss() > 538.f);
		TestTrue(At + TEXT("Config: the two fields"), G2->GetField(TEXT("LegionsDatPath")).IsValid() && G2->GetField(TEXT("ScreenshotDirectory")).IsValid());
	}
	return true;
}

// The target bar's health and mana pictures have no padding and are the place's size at every step; the Character gem's
// pictures are there; every question window shows the accepting button at the left and the cancelling one at the right, and each
// button still answers what it answered.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsSideChangesTest, "ACE.Personal.UI.Settings.SideChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsSideChangesTest::RunTest(const FString& Parameters)
{
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		Style.SyncStep();
		const PersonalUITargetToolbar::FLayoutPx L = PersonalUITargetToolbar::Layout(Step);
		for (const TCHAR* Piece : {TEXT("toolbar_meter_health_empty"), TEXT("toolbar_meter_health_full"), TEXT("toolbar_meter_mana_empty"), TEXT("toolbar_meter_mana_full")})
		{
			TestEqual(FString::Printf(TEXT("%d%%: %s has no padding"), Step, Piece), Style.PadPx(Piece), 0);
			TestEqual(FString::Printf(TEXT("%d%%: %s fills the place"), Step, Piece), Style.SizePx(Piece), L.Meter.Size());
		}
		for (const TCHAR* Piece : {TEXT("sym_character_xs_off"), TEXT("sym_character_xs_on")})
		{
			TestTrue(FString::Printf(TEXT("%d%%: %s is there"), Step, Piece), Style.SizePx(Piece).X > 0 && !Style.IsFallback(Piece));
		}
	}
	PersonalUIScale::SetTestStep(0);

	// The question windows, before (the form's order) and after (the window's order).
	struct FCase
	{
		FPersonalUIConfirmForm Form;
		const TCHAR* Shown;
	};
	auto Form = [](const TCHAR* Name, std::initializer_list<const TCHAR*> Buttons, const TCHAR* Cancel)
	{
		FPersonalUIConfirmForm F;
		F.Name = Name;
		F.Text = TEXT("?");
		for (const TCHAR* B : Buttons)
		{
			F.Buttons.Add(B);
		}
		F.Cancel = Cancel;
		return F;
	};
	const FCase Cases[] = {
		{*FPersonalUIConfirmForm::Find(TEXT("ConfirmLogOff")), TEXT("Ok|Cancel")},
		{*FPersonalUIConfirmForm::Find(TEXT("ConfirmServer")), TEXT("Yes|No")},
		{*FPersonalUIConfirmForm::Find(TEXT("ConfirmMessage")), TEXT("OK")},
		{*FPersonalUIConfirmForm::Find(TEXT("ConfirmDeletePage")), TEXT("Delete|Cancel")},
		{PersonalUICommunity::SwearForm(TEXT("A")), TEXT("Yes|No")},
		{PersonalUICommunity::KickForm(TEXT("A")), TEXT("Yes|No")},
		{PersonalUICommunity::BreakForm(TEXT("A")), TEXT("Break|Cancel")},
		{PersonalUICommunity::RemoveFriendForm(TEXT("A")), TEXT("Remove|Cancel")},
		{PersonalUIQuests::AbandonForm(TEXT("A")), TEXT("Abandon|Cancel")},
		{PersonalUIQuests::DeleteBookPageForm(0), TEXT("Delete|Cancel")},
		{PersonalUISpells::RemoveForm(TEXT("A")), TEXT("Remove|Cancel")},
		{Form(TEXT("Train"), {TEXT("Cancel"), TEXT("Train")}, TEXT("Cancel")), TEXT("Train|Cancel")},
		{Form(TEXT("Give"), {TEXT("Cancel"), TEXT("Give")}, TEXT("Cancel")), TEXT("Give|Cancel")},
		{Form(TEXT("Drop"), {TEXT("Cancel"), TEXT("Drop")}, TEXT("Cancel")), TEXT("Drop|Cancel")},
	};
	for (const FCase& Case : Cases)
	{
		TestEqual(Case.Form.Name + TEXT(": shown"), FString::Join(Case.Form.ShownButtons(), TEXT("|")), FString(Case.Shown));
		TArray<FString> Answers;
		const TSharedRef<SPersonalUIConfirm> Window = SNew(SPersonalUIConfirm).Form(Case.Form)
			.OnAnswer(FOnPersonalUIConfirmAnswer::CreateLambda([&Answers](const FString& B) { Answers.Add(B); }));
		for (const TSharedPtr<SPersonalUIButton>& B : Window->GetButtons())
		{
			B->Click();
		}
		Window->AnswerCancel();
		TestEqual(Case.Form.Name + TEXT(": each button answers its own label, Escape the cancel"), FString::Join(Answers, TEXT("|")),
			FString(Case.Shown) + TEXT("|") + Case.Form.Cancel);
		AddInfo(FString::Printf(TEXT("%s: before %s, after %s"), *Case.Form.Name, *FString::Join(Case.Form.Buttons, TEXT(", ")), *FString::Join(Case.Form.ShownButtons(), TEXT(", "))));
	}
	return true;
}

// The Config page's rows against the client's own Config page (UACEVideoSettingsWidget, its Interface group left out): as many
// sliders, check boxes, drop-downs and text fields, and the client's labels in the client's order. A row Thwargle adds later fails
// here until the page has it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsConfigRowsTest, "ACE.Personal.UI.Settings.ConfigRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsConfigRowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsConfig;
	using namespace PersonalUISettingsTests;
	FSettingsWorld W;
	auto* Resources = NewObject<UACEUIResourceResolver>();
	Resources->Initialize(nullptr);
	auto* Canvas = NewObject<UACEUICanvasWidget>();
	Canvas->Initialize();
	Canvas->SetResourceResolver(Resources);
	auto* Options = NewObject<UACEVideoSettingsWidget>(Canvas);
	Options->Initialize();
	Options->TakeWidget();
	int32 RetailSliders = 0, RetailChecks = 0, RetailSelects = 0, RetailFields = 0;
	TArray<FString> RetailTexts;
	Options->WidgetTree->ForEachWidget([&](UWidget* Widget)
	{
		if (Widget->GetFName() == TEXT("PersonalNewInterface"))
		{
			return; // the Interface group stays on the retail page
		}
		RetailSliders += Widget->IsA<USlider>() ? 1 : 0;
		RetailChecks += Widget->IsA<UCheckBox>() ? 1 : 0;
		RetailSelects += Widget->IsA<UComboBoxString>() ? 1 : 0;
		RetailFields += Widget->IsA<UEditableTextBox>() ? 1 : 0;
		if (const UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			RetailTexts.Add(Text->GetText().ToString());
		}
	});
	int32 Sliders = 0, Checks = 0, Selects = 0, Fields = 0;
	for (const FRow& R : Rows())
	{
		// Lumen Indirect Lighting (Experimental) is a row where his page shows it (SupportsDesktopLumenGI), as the client's page counted here.
		Sliders += R.Kind == EKind::Slider ? 1 : 0;
		Checks += R.Kind == EKind::Check && IsShown(R) ? 1 : 0;
		Selects += R.Kind == EKind::Select ? 1 : 0;
		Fields += R.Kind == EKind::Legions || R.Kind == EKind::Screenshots ? 1 : 0;
	}
	TestEqual(TEXT("sliders as the client's page"), Sliders, RetailSliders);
	TestEqual(TEXT("check boxes as the client's page (New Interface left out)"), Checks, RetailChecks);
	// HUD sizes side item (2026-11-29): Desktop UI Scale is left out (the new interface has Interface Scale).
	TestEqual(TEXT("drop-downs as the client's page, Desktop UI Scale left out"), Selects + 1, RetailSelects);
	TestTrue(TEXT("the client's page has Desktop UI Scale"), RetailTexts.ContainsByPredicate([](const FString& T) { return T.StartsWith(TEXT("Desktop UI"), ESearchCase::IgnoreCase); }));
	TestEqual(TEXT("text fields as the client's page"), Fields, RetailFields);
	// The labels in the client's order (the Legions field's label is its hint, not a text; the status line has no label).
	int32 At = 0;
	for (const FRow& R : Rows())
	{
		if (R.Kind == EKind::Legions || R.Kind == EKind::Status || !IsShown(R))
		{
			continue;
		}
		const int32 Found = RetailTexts.IndexOfByPredicate([&R](const FString& T) { return T == R.RetailLabel; });
		TestTrue(FString::Printf(TEXT("the client's row '%s'"), *R.RetailLabel), Found != INDEX_NONE);
		TestTrue(FString::Printf(TEXT("'%s' in the client's order"), *R.RetailLabel), Found >= At);
		At = FMath::Max(At, Found);
	}
	TestFalse(TEXT("no Interface group on the page"), Rows().ContainsByPredicate([](const FRow& R) { return R.Label == TEXT("Interface") || R.Key == TEXT("PersonalNewInterface"); }));
	TestEqual(TEXT("Use Mouse Turning is the last row of Input Options"), Rows()[Rows().IndexOfByPredicate([](const FRow& R) { return R.Label == TEXT("User Interface Options"); }) - 1].Label,
		FString(TEXT("Use Mouse Turning")));
	return true;
}

// Thwargle's two options of v180 to v184 on Config: Use AC1 Daytime Sky Colors with his sky rows, available while the imported sky is on,
// and Lumen Indirect Lighting (Experimental) after Uniform Dungeon Lighting, shown only where SupportsDesktopLumenGI(); both set and
// applied at once. Config's Defaults sets both to his defaults (the colors on, Lumen off) and leaves the options that moved to Game Play.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsConfigNewOptionsTest, "ACE.Personal.UI.Settings.ConfigNewOptions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsConfigNewOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsConfig;
	using namespace PersonalUISettingsTests;
	FSettingsWorld W;
	PersonalUIScale::SetTestStep(100);
	bool bLumen = false;
	FEnv Env;
	Env.SetEngine = [](const FString&, float, const FString&) {};
	Env.SendOption = [](int32, bool) {};
	Env.ResetRetail = [] {};
	Env.LegionsCache = [](bool& E, bool& C, bool& T, bool& G, bool& B) { E = C = T = G = B = true; return true; };
	Env.SupportsLumen = [&bLumen] { return bLumen; };
	SetEnvForTests(&Env);
	ResetForTests();
	const float WasSky = ACERuntimeOptions::Get(TEXT("LegionsSky")), WasColors = ACERuntimeOptions::Get(TEXT("LegionsAC1DayColors")),
		WasLumen = ACERuntimeOptions::Get(TEXT("DesktopLumenGI")), WasFont = ACERuntimeOptions::Get(TEXT("ChatFontSize"));
	const bool bWasCombat = PersonalCombatText::IsOn(), bWasRange = PersonalUIShortcutBars::RangeIndicator();
	ON_SCOPE_EXIT
	{
		ACERuntimeOptions::Set(TEXT("LegionsSky"), WasSky);
		ACERuntimeOptions::Set(TEXT("LegionsAC1DayColors"), WasColors);
		ACERuntimeOptions::Set(TEXT("DesktopLumenGI"), WasLumen);
		ACERuntimeOptions::Set(TEXT("ChatFontSize"), WasFont);
		ACERuntimeOptions::Apply();
		PersonalCombatText::SetOn(bWasCombat, TEXT("test"));
		PersonalUIShortcutBars::SetRangeIndicator(bWasRange);
		SetEnvForTests(nullptr);
		ResetForTests();
		PersonalUIScale::SetTestStep(0);
	};
	const FRow* Colors = FindRow(TEXT("LegionsAC1DayColors"));
	const FRow* Lumen = FindRow(TEXT("DesktopLumenGI"));
	if (!TestTrue(TEXT("both rows"), Colors && Lumen))
	{
		return false;
	}
	TestEqual(TEXT("the label Use AC1 Daytime Sky Colors"), Colors->Label, FString(TEXT("Use AC1 Daytime Sky Colors")));
	TestEqual(TEXT("the label Lumen Indirect Lighting (Experimental)"), Lumen->Label, FString(TEXT("Lumen Indirect Lighting (Experimental)")));
	TestTrue(TEXT("both check boxes, in the right column"), Colors->Kind == EKind::Check && Lumen->Kind == EKind::Check && Colors->Column == 1 && Lumen->Column == 1);
	const int32 SkyAt = Rows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("LegionsSky"); });
	const int32 ColorsAt = Rows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("LegionsAC1DayColors"); });
	const int32 GroundAt = Rows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("LegionsGround"); });
	const int32 DungeonAt = Rows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("UniformDungeonLighting"); });
	TestTrue(TEXT("the colors after Use Imported AC2 Sky, first of the AC2 toggles"), SkyAt < ColorsAt && ColorsAt + 1 == GroundAt);
	TestEqual(TEXT("Lumen directly after Uniform Dungeon Lighting"), Rows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("DesktopLumenGI"); }), DungeonAt + 1);

	// Lumen shown only where it can run.
	{
		bLumen = false;
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
		TestFalse(TEXT("no Lumen: no row"), Page->GetCheck(Lumen->Label).IsValid() || Page->GetPlaced().Contains(TEXT("content:check ") + Lumen->Label));
	}
	bLumen = true;
	const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	const TSharedPtr<SPersonalUICheck> LumenBox = Page->GetCheck(Lumen->Label);
	const FIntRect* LumenAt = Page->GetPlaced().Find(TEXT("content:check ") + Lumen->Label);
	const FIntRect* DungeonRect = Page->GetPlaced().Find(TEXT("content:check ") + FindRow(TEXT("UniformDungeonLighting"))->Label);
	if (TestTrue(TEXT("Lumen supported: the row"), LumenBox.IsValid() && LumenAt && DungeonRect))
	{
		TestTrue(TEXT("under Uniform Dungeon Lighting, in its column"), LumenAt->Min.X == DungeonRect->Min.X && LumenAt->Min.Y > DungeonRect->Max.Y);
		ACERuntimeOptions::Set(TEXT("DesktopLumenGI"), 0.f);
		LumenBox->Click();
		TestTrue(TEXT("a click turns Lumen on at once"), ACERuntimeOptions::Get(TEXT("DesktopLumenGI")) > .5f);
	}
	const FIntPoint Body = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), 100);
	const FGeometry G = FGeometry::MakeRoot(FVector2D(PersonalUIScale::Units(Body.X), PersonalUIScale::Units(Body.Y)), FSlateLayoutTransform(PersonalUIScale::Factor()));

	// The colors: available while the imported sky is on; the box follows in place.
	SetValue(TEXT("LegionsSky"), 0.f);
	ACERuntimeOptions::Set(TEXT("LegionsAC1DayColors"), 1.f);
	Page->Tick(G, 0.0, 0.f);
	const TSharedPtr<SPersonalUICheck> ColorsBox = Page->GetCheck(Colors->Label);
	if (TestTrue(TEXT("the colors' row"), ColorsBox.IsValid()))
	{
		const int32 Built = Page->GetBuildCount();
		TestTrue(TEXT("the imported sky off: not available, not ticked"), !ColorsBox->IsEnabled() && !ColorsBox->IsChecked() && !IsEnabled(*Colors));
		SetValue(TEXT("LegionsAC1DayColors"), 0.f);
		TestTrue(TEXT("not available: a set does nothing"), ACERuntimeOptions::Get(TEXT("LegionsAC1DayColors")) > .5f);
		SetValue(TEXT("LegionsSky"), 1.f);
		Page->Tick(G, 0.0, 0.f);
		TestTrue(TEXT("the imported sky on: available and ticked (on by default)"), ColorsBox->IsEnabled() && ColorsBox->IsChecked() && Page->GetCheck(Colors->Label) == ColorsBox);
		TestEqual(TEXT("set in place, nothing built"), Page->GetBuildCount(), Built);
		ColorsBox->Click();
		TestTrue(TEXT("a click turns the colors off at once"), ACERuntimeOptions::Get(TEXT("LegionsAC1DayColors")) <= .5f);
		TestEqual(TEXT("his line"), Status(), FString(TEXT("Outdoor artwork updated.")));
	}

	// Defaults: both to his defaults; the moved options as they are.
	ACERuntimeOptions::Set(TEXT("LegionsAC1DayColors"), 0.f);
	ACERuntimeOptions::Set(TEXT("DesktopLumenGI"), 1.f);
	ACERuntimeOptions::Set(TEXT("ChatFontSize"), 3.f);
	PersonalCombatText::SetOn(true, TEXT("test"));
	PersonalUIShortcutBars::SetRangeIndicator(false);
	const int32 ScaleBefore = PersonalUIScale::SavedStep();
	Defaults(TEXT("test"));
	TestTrue(TEXT("Defaults: AC1 daytime sky colors on"), ACERuntimeOptions::Get(TEXT("LegionsAC1DayColors")) > .5f);
	TestTrue(TEXT("Defaults: Lumen off"), ACERuntimeOptions::Get(TEXT("DesktopLumenGI")) <= .5f);
	TestEqual(TEXT("Defaults leaves Chat Font Size (on Game Play)"), FMath::RoundToInt(ACERuntimeOptions::Get(TEXT("ChatFontSize"))), 3);
	TestTrue(TEXT("Defaults leaves Scrolling Combat Text on"), PersonalCombatText::IsOn());
	TestFalse(TEXT("Defaults leaves Shortcut Range Indicator off"), PersonalUIShortcutBars::RangeIndicator());
	TestEqual(TEXT("Defaults leaves Interface Scale"), PersonalUIScale::SavedStep(), ScaleBefore);
	Page->Tick(G, 0.0, 0.f);
	// The colors' click above set the import's status line: the page was laid out again, with new check boxes.
	if (const TSharedPtr<SPersonalUICheck> Now = Page->GetCheck(Lumen->Label))
	{
		TestFalse(TEXT("the Lumen box follows"), Now->IsChecked());
	}
	return true;
}

// Interface v179 fixes (gvbz, 2026-12-10): his five AC2 artwork options on Config. Each row's availability for each of his
// ACELegionsSky::HasCache flags (a box shows ticked only while available and on), a box sets its option and applies at once, the import
// status line's texts (his, at his moments), Defaults turns the five off; on the page: the line drawn under the field (the rows below
// move down), the unavailable rows not available.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsConfigArtworkTest, "ACE.Personal.UI.Settings.ConfigArtwork",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsConfigArtworkTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsConfig;
	using namespace PersonalUISettingsTests;
	FSettingsWorld W;
	PersonalUIScale::SetTestStep(100);
	struct FFlags
	{
		bool bSky = false, bEnvironment = false, bCards = false, bTrees = false, bDetail = false, bBoulders = false;
	};
	FFlags Flags;
	bool bImportOk = true;
	FString ImportError, StatusDuringImport;
	int32 Imports = 0;
	FEnv Env;
	Env.LegionsCache = [&Flags](bool& E, bool& C, bool& T, bool& G, bool& B)
	{
		E = Flags.bEnvironment;
		C = Flags.bCards;
		T = Flags.bTrees;
		G = Flags.bDetail;
		B = Flags.bBoulders;
		return Flags.bSky;
	};
	Env.Import = [&](const FString&, FString& Error)
	{
		++Imports;
		StatusDuringImport = Status();
		Error = ImportError;
		return bImportOk;
	};
	SetEnvForTests(&Env);
	ResetForTests();
	ON_SCOPE_EXIT
	{
		SetEnvForTests(nullptr);
		ResetForTests();
		PersonalUIScale::SetTestStep(0);
	};
	const TCHAR* const Keys[] = {TEXT("LegionsGround"), TEXT("LegionsGrass"), TEXT("LegionsGroundCover"), TEXT("LegionsBoulders"), TEXT("LegionsTrees")};
	const TCHAR* const Labels[] = {TEXT("AC2 Ground Textures"), TEXT("AC2 Grass Textures"), TEXT("AC2 Interactive Grass"), TEXT("AC2 Boulder Textures"), TEXT("AC2 Tree Models")};

	// The rows: under the import row, the status line, then his five in his order.
	const int32 Field = Rows().IndexOfByPredicate([](const FRow& R) { return R.Kind == EKind::Legions; });
	if (!TestTrue(TEXT("the import row"), Rows().IsValidIndex(Field + 6)))
	{
		return false;
	}
	TestEqual(TEXT("the field's hint"), Rows()[Field].Label, FString(TEXT("AC2 Folder or portal.dat")));
	TestEqual(TEXT("the row's retail label (his)"), Rows()[Field].RetailLabel, FString(TEXT("AC2 folder or portal.dat")));
	TestTrue(TEXT("the status line under the field"), Rows()[Field + 1].Kind == EKind::Status && Rows()[Field + 1].Column == 1);
	// Thwargle's v184: Use AC1 Daytime Sky Colors first of his sky toggles, then the five.
	TestEqual(TEXT("then Use AC1 Daytime Sky Colors"), Rows()[Field + 2].Key, FString(TEXT("LegionsAC1DayColors")));
	for (int32 I = 0; I < 5; ++I)
	{
		const FRow& R = Rows()[Field + 3 + I];
		TestTrue(FString::Printf(TEXT("row %d: %s, a check box in the right column"), I + 1, Labels[I]), R.Kind == EKind::Check && R.Key == Keys[I] && R.Label == Labels[I] && R.Column == 1);
	}

	// Availability for each of his flags (his RefreshLegionsOptions), and his message for each case.
	for (const TCHAR* Key : Keys)
	{
		ACERuntimeOptions::Set(Key, 1.f);
	}
	struct FCase
	{
		const TCHAR* Name;
		FFlags F;
		bool Available[5];
		const TCHAR* Message;
	};
	const FCase Cases[] = {
		{TEXT("nothing imported"), {}, {false, false, false, false, false}, TEXT("")},
		{TEXT("sky only"), {true}, {false, false, false, false, false}, TEXT("This import contains sky artwork only.")},
		{TEXT("the environment"), {true, true}, {true, true, false, false, true}, TEXT("This import has no interactive grass.")},
		{TEXT("and the cards"), {true, true, true}, {true, true, true, false, true}, TEXT("This import includes a limited set of tree models.")},
		{TEXT("and Dereth's trees"), {true, true, true, true}, {true, true, true, false, true}, TEXT("This import has no ground detail layer.")},
		{TEXT("and the ground detail"), {true, true, true, true, true}, {true, true, true, false, true}, TEXT("This import has no matching boulder textures.")},
		{TEXT("everything"), {true, true, true, true, true, true}, {true, true, true, true, true}, nullptr},
		{TEXT("boulders without the environment"), {true, false, false, false, false, true}, {false, false, false, true, false}, TEXT("This import contains sky artwork only.")},
	};
	for (const FCase& C : Cases)
	{
		Flags = C.F;
		const FString Before = Status();
		RefreshArtwork();
		for (int32 I = 0; I < 5; ++I)
		{
			const FRow* R = FindRow(Keys[I]);
			TestEqual(FString::Printf(TEXT("%s: %s available"), C.Name, Labels[I]), R && IsEnabled(*R), C.Available[I]);
			TestEqual(FString::Printf(TEXT("%s: %s ticked only while available (the option is on)"), C.Name, Labels[I]), Value(Keys[I]) > .5f, C.Available[I]);
		}
		TestEqual(FString::Printf(TEXT("%s: his message"), C.Name), Status(), C.Message ? FString(C.Message) : Before);
	}

	// A box: sets its option and applies (ACERuntimeOptions::Apply: Use Imported AC2 Sky, stored but not applied yet, takes effect).
	Flags = {true, true, true, true, true, true};
	RefreshArtwork();
	ACERuntimeOptions::Set(TEXT("ClassicRendering"), 0.f);
	ACERuntimeOptions::Set(TEXT("LegionsSky"), 0.f);
	ACERuntimeOptions::Apply();
	ACERuntimeOptions::Set(TEXT("LegionsTrees"), 0.f);
	ACERuntimeOptions::Set(TEXT("LegionsSky"), 1.f);
	TestFalse(TEXT("before: the stored sky option is not applied"), ACERuntimeOptions::LegionsSky());
	SetValue(TEXT("LegionsTrees"), 1.f);
	TestTrue(TEXT("a box sets its option"), ACERuntimeOptions::Get(TEXT("LegionsTrees")) > .5f && Value(TEXT("LegionsTrees")) > .5f);
	TestTrue(TEXT("and applies at once"), ACERuntimeOptions::LegionsSky());
	TestEqual(TEXT("his line after a box"), Status(), FString(TEXT("Outdoor artwork updated.")));
	SetValue(TEXT("LegionsTrees"), 0.f);
	TestFalse(TEXT("off again"), ACERuntimeOptions::Get(TEXT("LegionsTrees")) > .5f);
	Flags = {true, true, false, true, true, false};
	RefreshArtwork();
	SetValue(TEXT("LegionsBoulders"), 0.f);
	TestTrue(TEXT("a row not available cannot be changed"), ACERuntimeOptions::Get(TEXT("LegionsBoulders")) > .5f);

	// The import's lines.
	SetText(TEXT("LegionsDatPath"), FString());
	ImportLegions();
	TestEqual(TEXT("Import with an empty field"), Status(), FString(TEXT("Enter the folder containing your AC2 portal.dat.")));
	TestEqual(TEXT("and nothing is imported"), Imports, 0);
	SetText(TEXT("LegionsDatPath"), TEXT("C:/AC2"));
	bImportOk = false;
	ImportError = TEXT("No AC2 portal.dat was found there.");
	ImportLegions();
	TestEqual(TEXT("while importing"), StatusDuringImport, FString(TEXT("Importing artwork from your AC2 DATs\u2026")));
	TestEqual(TEXT("a failed import: his error"), Status(), ImportError);
	bImportOk = true;
	Flags = {true, true, true, true, true, true};
	ACERuntimeOptions::Set(TEXT("LegionsSky"), 0.f);
	ACERuntimeOptions::Apply();
	ACERuntimeOptions::Set(TEXT("LegionsSky"), 1.f);
	ImportLegions();
	TestEqual(TEXT("a good import"), Status(), FString(TEXT("Imported. Choose the artwork to use.")));
	TestTrue(TEXT("a good import applies (his, since v168)"), ACERuntimeOptions::LegionsSky());
	TestTrue(TEXT("and the rows are available again"), IsArtworkAvailable(TEXT("LegionsBoulders")) && IsArtworkAvailable(TEXT("LegionsTrees")));
	Flags = {true, true, false};
	ImportLegions();
	TestEqual(TEXT("a good import with the environment and no cards: his RefreshLegionsOptions line"), Status(), FString(TEXT("This import has no interactive grass.")));
	Flags = {true};
	ImportLegions();
	TestEqual(TEXT("a good import with sky artwork only"), Status(), FString(TEXT("Sky imported. These DATs lack supported outdoor artwork.")));
	TestFalse(TEXT("and the five are not available"), IsArtworkAvailable(TEXT("LegionsGround")) || IsArtworkAvailable(TEXT("LegionsGroundCover")) || IsArtworkAvailable(TEXT("LegionsBoulders")));

	// Defaults: the five off (also one not available now).
	for (const TCHAR* Key : Keys)
	{
		ACERuntimeOptions::Set(Key, 1.f);
	}
	Defaults(TEXT("test"));
	for (const TCHAR* Key : Keys)
	{
		TestFalse(FString(TEXT("Defaults turns off ")) + Key, ACERuntimeOptions::Get(Key) > .5f);
	}

	// The page: no line while there is no message; a message is drawn under the field and the rows below move down by it.
	ResetForTests();
	Flags = {true, true, true, true, true, false};
	const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	auto PlacedAt = [&Page](const FString& Name) { const FIntRect* R = Page->GetPlaced().Find(TEXT("content:") + Name); return R ? *R : FIntRect(); };
	const FIntPoint Body = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), 100);
	auto TickPage = [&] { Page->Tick(FGeometry::MakeRoot(FVector2D(PersonalUIScale::Units(Body.X), PersonalUIScale::Units(Body.Y)), FSlateLayoutTransform(PersonalUIScale::Factor())), 0.0, 0.f); };
	TestEqual(TEXT("page made: his RefreshLegionsOptions line"), Status(), FString(TEXT("This import has no matching boulder textures.")));
	TestEqual(TEXT("the line is drawn"), Page->GetConfigStatusText(), Status());
	const FIntRect Line = PlacedAt(TEXT("status")), Hint = PlacedAt(TEXT("field AC2 Folder or portal.dat")), Ground = PlacedAt(TEXT("check AC2 Ground Textures"));
	TestTrue(TEXT("under the field, above the five rows"), Line.Height() > 0 && Line.Min.Y >= Hint.Max.Y && Ground.Min.Y >= Line.Max.Y);
	TestTrue(TEXT("Boulder Textures is not available, Ground Textures is"), Page->GetCheck(TEXT("AC2 Boulder Textures")) && !Page->GetCheck(TEXT("AC2 Boulder Textures"))->IsEnabled()
		&& Page->GetCheck(TEXT("AC2 Ground Textures")) && Page->GetCheck(TEXT("AC2 Ground Textures"))->IsEnabled());
	const FIntRect FogWith = PlacedAt(TEXT("check Fog Colors by Weather"));
	const int32 Builds = Page->GetBuildCount();
	// An import's lines: the page lays its rows out again at its next frame.
	SetText(TEXT("LegionsDatPath"), TEXT("C:/AC2"));
	ImportLegions();
	TickPage();
	TestTrue(TEXT("a new message: the page is laid out again"), Page->GetBuildCount() > Builds && Page->GetConfigStatusText() == Status());
	ResetForTests();
	TickPage();
	TestTrue(TEXT("no message: no line"), Page->GetConfigStatusText().IsEmpty() && PlacedAt(TEXT("status")).Area() == 0);
	const FIntRect FogWithout = PlacedAt(TEXT("check Fog Colors by Weather"));
	TestEqual(TEXT("the rows below move up by the line and its gap (21 + 10 css px)"), FogWith.Min.Y - FogWithout.Min.Y, PersonalUISizes::CssPx(31.f, 100));
	return true;
}

// UI fixes (2026-12-08; rewritten from the draft's test): each Config option takes effect when it is set, per storage kind (presentation
// options, the camera's settings, the screenshot folder, the engine's settings one at a time, mouse turning's option), the retail
// widget showing the same values after each; a slider's drag step sets only what is cheap; Defaults (Use Mouse Turning on) at once.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUISettingsConfigTest, "ACE.Personal.UI.Settings.Config",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUISettingsConfigTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUISettingsConfig;
	using namespace PersonalUISettingsTests;
	FSettingsWorld W;
	auto* Resources = NewObject<UACEUIResourceResolver>();
	Resources->Initialize(nullptr);
	auto* Canvas = NewObject<UACEUICanvasWidget>();
	Canvas->Initialize();
	Canvas->SetResourceResolver(Resources);
	auto* Retail = NewObject<UACEVideoSettingsWidget>(Canvas);
	Retail->Initialize();
	Retail->TakeWidget();
	TMap<FString, float> Engine = {{TEXT("Display"), 1.f}, {TEXT("VSync"), 0.f}, {TEXT("GraphicsQuality"), 2.f}};
	TMap<FString, FString> EngineTexts = {{TEXT("Resolution"), TEXT("1920 x 1080")}, {TEXT("FrameLimit"), TEXT("Unlimited")}};
	TArray<FString> Did;
	FEnv Env;
	Env.EngineValue = [&Engine](const FString& K) { return Engine.FindRef(K); };
	Env.EngineText = [&EngineTexts](const FString& K) { return EngineTexts.FindRef(K); };
	Env.SetEngine = [&](const FString& Key, float V, const FString& T)
	{
		Did.Add(FString::Printf(TEXT("engine %s %s"), *Key, T.IsEmpty() ? *FString::FromInt(FMath::RoundToInt(V)) : *T));
		if (Key == TEXT("Resolution") || Key == TEXT("FrameLimit"))
		{
			EngineTexts.Add(Key, T);
			return;
		}
		Engine.Add(Key, V);
		if (Key == TEXT("GraphicsQuality") && V < 4.5f)
		{
			for (const TCHAR* Q : {TEXT("TextureQuality"), TEXT("ViewDistanceQuality"), TEXT("ShadowQuality"), TEXT("VisualEffectQuality"), TEXT("PostProcessingQuality"),
				TEXT("AntiAliasingQuality"), TEXT("FoliageQuality"), TEXT("ShadingQuality")})
			{
				Engine.Add(Q, V);
			}
		}
	};
	Env.SendOption = [&Did](int32 Option, bool bOn) { Did.Add(FString::Printf(TEXT("option 0x%02X %d"), Option, bOn ? 1 : 0)); ACECameraSettings::SetUseMouseTurning(bOn); };
	Env.ResetRetail = [&Did, Retail] { Did.Add(TEXT("retail reset")); Retail->ResetVideo(); };
	SetEnvForTests(&Env);
	ON_SCOPE_EXIT { SetEnvForTests(nullptr); };

	const float Master = Value(TEXT("MasterVolume"));
	const bool bTurning = Value(TEXT("UseMouseTurning")) > .5f;
	const uint32 Revision0 = Revision();
	SetValue(TEXT("MasterVolume"), .4f);
	TestEqual(TEXT("presentation option in effect at once"), ACERuntimeOptions::Get(TEXT("MasterVolume")), .4f);
	TestTrue(TEXT("a change raises the page's revision"), Revision() != Revision0);
	TestEqual(TEXT("the retail widget read again after the change"), Did.Num() ? Did.Last() : FString(), FString(TEXT("retail reset")));
	auto* RetailMaster = Cast<USlider>(Retail->WidgetTree->FindWidget(TEXT("MasterVolume")));
	TestTrue(TEXT("the retail widget shows the same value"), RetailMaster && FMath::IsNearlyEqual(RetailMaster->GetValue(), .4f));
	SetValue(TEXT("InvertMouseY"), 1.f);
	TestTrue(TEXT("camera setting in effect at once"), ACECameraSettings::GetInvertMouseY());
	auto* RetailInvert = Cast<UCheckBox>(Retail->WidgetTree->FindWidget(TEXT("InvertMouseY")));
	TestTrue(TEXT("the retail widget's check box too"), RetailInvert && RetailInvert->IsChecked());
	Did.Reset();
	SetValue(TEXT("Display"), 2.f);
	SetValue(TEXT("GraphicsQuality"), 0.f);
	SetText(TEXT("Resolution"), TEXT("1280 x 720"));
	TestTrue(TEXT("engine settings one at a time (display, preset, resolution)"), Did.Contains(TEXT("engine Display 2")) && Did.Contains(TEXT("engine GraphicsQuality 0"))
		&& Did.Contains(TEXT("engine Resolution 1280 x 720")));
	TestTrue(TEXT("a preset sets the eight groups (as ChangeQuality)"), Value(TEXT("ShadowQuality")) == 0.f && Value(TEXT("ShadingQuality")) == 0.f);
	Did.Reset();
	SetText(TEXT("Resolution"), TEXT("1280 x 720"));
	TestFalse(TEXT("the same resolution again changes nothing"), Did.ContainsByPredicate([](const FString& D) { return D.StartsWith(TEXT("engine")); }));
	SetText(TEXT("ScreenshotDirectory"), FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/Shots")));
	TestEqual(TEXT("screenshot folder in effect at once"), ACEScreenshotSettings::GetDirectory(), FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation/Shots")));
	SetValue(TEXT("UseMouseTurning"), bTurning ? 0.f : 1.f);
	TestTrue(TEXT("mouse turning through the option's message"), Did.Contains(FString::Printf(TEXT("option 0x31 %d"), bTurning ? 0 : 1)));
	// A slider's drag step: the value is in effect, the retail widget is not read again (only when it is let go).
	Did.Reset();
	SetValue(TEXT("ScreenBrightness"), 1.3f, false);
	TestEqual(TEXT("a drag step: the brightness in effect"), ACERuntimeOptions::Get(TEXT("ScreenBrightness")), 1.3f);
	TestFalse(TEXT("a drag step: the retail widget not read again"), Did.Contains(TEXT("retail reset")));
	SetValue(TEXT("ScreenBrightness"), 1.3f, true);
	TestTrue(TEXT("let go: the retail widget read again"), Did.Contains(TEXT("retail reset")));
	// The slow sliders.
	TArray<FString> Slow;
	for (const FRow& R : Rows())
	{
		if (IsSlow(R))
		{
			Slow.Add(R.Key);
		}
	}
	TestEqual(TEXT("the sliders set when let go"), FString::Join(Slow, TEXT(", ")), FString(TEXT("PersonalFarTerrainRadius, PersonalFarSceneryRadius, PersonalMaxFogDistance")));
	// Defaults, at once.
	Defaults(TEXT("test"));
	TestEqual(TEXT("Defaults: master volume 1"), ACERuntimeOptions::Get(TEXT("MasterVolume")), 1.f);
	TestEqual(TEXT("Defaults: Use Mouse Turning on"), Value(TEXT("UseMouseTurning")), 1.f);
	TestEqual(TEXT("Defaults: Texture Filtering 16x"), Value(TEXT("Anisotropy")), 4.f);
	TestEqual(TEXT("Defaults: Display Fullscreen"), Value(TEXT("Display")), 0.f);
	TestEqual(TEXT("Defaults: High"), Value(TEXT("GraphicsQuality")), 2.f);
	TestEqual(TEXT("Defaults: the retail widget read again last"), Did.Last(), FString(TEXT("retail reset")));
	// Put back what this test wrote to its own settings file.
	SetValue(TEXT("MasterVolume"), Master);
	SetValue(TEXT("InvertMouseY"), 0.f);
	SetValue(TEXT("ScreenBrightness"), 1.f);
	SetValue(TEXT("UseMouseTurning"), bTurning ? 1.f : 0.f);
	return true;
}
#endif
