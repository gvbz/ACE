#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Layout/SBox.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIChess.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUIHudCombat.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUILoot.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, the fixes after gvbz's audit of 2026-11-30: the Escape order, no Pin on the pack windows, the spell menu, the Settings
 * groups and the Config page's height, the Keybinds commands, the examine window's one size and its inscription box, the loot window's
 * width, the scrollbar with nothing to scroll, the combat bar's slider, the chess pieces' pictures. No renderer needed.
 */
namespace PersonalUIAuditFixesTests
{
	struct FAuditDesk
	{
		explicit FAuditDesk(const TCHAR* Name)
		{
			// A fresh file: no place or size kept from an earlier run.
			const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json"));
			IFileManager::Get().Delete(*Path, false, true, true);
			PersonalUIWindows::SetSavePathForTests(Path);
			FPersonalUIStyle::SetDataDirForTests(FString());
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::Desk().SetScreen(FIntPoint(1920, 1200), 100);
			// Quick-show held: the windows move and size.
			PersonalUIWindows::SetQuickShowForTests(true);
		}
		~FAuditDesk()
		{
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetQuickShowForTests(false);
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
		}
	};

	FPersonalUIWindowSpec PlainSpec(const TCHAR* Id)
	{
		FPersonalUIWindowSpec Spec;
		Spec.Id = Id;
		Spec.Title = Id;
		Spec.DefaultInsideCss = FVector2D(200.0, 100.0);
		return Spec;
	}

	FString OpenIds(std::initializer_list<const TCHAR*> Ids)
	{
		FString Out;
		for (const TCHAR* Id : Ids)
		{
			Out += PersonalUIWindows::IsOpen(Id) ? FString(Id) + TEXT(";") : FString();
		}
		return Out;
	}
}

// Escape closes the window that was opened last, then the one before it; the main menu window and the examine window as every other
// window; never a window that Escape does not close (a pack window); a small popup first; with nothing left the key goes on (Settings).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAuditEscapeOrderTest, "ACE.Personal.UI.Audit.EscapeOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAuditEscapeOrderTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixesTests;
	FAuditDesk Fixture(TEXT("AuditEscape"));
	FPersonalUIWindowSpec Menu = PlainSpec(TEXT("AuditMenu"));
	Menu.bMainMenu = true;
	Menu.Title.Reset();
	FPersonalUIWindowSpec Pack = PlainSpec(TEXT("AuditPack"));
	Pack.bNoEscape = true;
	const TSharedRef<SWidget> VendorContent = SNew(SBox);
	// Opened in this order: the main menu window, a vendor, a pack window, the examine window.
	PersonalUIWindows::Open(Menu, SNew(SBox));
	PersonalUIWindows::Open(PlainSpec(TEXT("AuditVendor")), VendorContent);
	PersonalUIWindows::Open(Pack, SNew(SBox));
	PersonalUIWindows::Open(PlainSpec(TEXT("AuditExamine")), SNew(SBox));
	// Bringing a window to the front, or showing it again while it is open, does not change the order.
	PersonalUIWindows::Raise(TEXT("AuditMenu"));
	PersonalUIWindows::Open(PlainSpec(TEXT("AuditVendor")), VendorContent);
	const auto All = {TEXT("AuditMenu"), TEXT("AuditVendor"), TEXT("AuditPack"), TEXT("AuditExamine")};
	TestEqual(TEXT("all four open"), OpenIds(All), FString(TEXT("AuditMenu;AuditVendor;AuditPack;AuditExamine;")));
	// A small popup first.
	bool bPopup = true;
	FPersonalNewInterface::FEscapeWindow Popup;
	Popup.Group = FPersonalNewInterface::EEscapeGroup::SmallPopup;
	Popup.IsOpen = [&bPopup] { return bPopup; };
	Popup.Close = [&bPopup] { bPopup = false; };
	const int32 PopupId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Popup));
	ON_SCOPE_EXIT { FPersonalNewInterface::Unregister(PopupId); };
	TestTrue(TEXT("Escape 1 is taken"), FPersonalNewInterface::HandleEscape(false));
	TestFalse(TEXT("Escape 1: the small popup first"), bPopup);
	TestEqual(TEXT("Escape 1 closes no window"), OpenIds(All), FString(TEXT("AuditMenu;AuditVendor;AuditPack;AuditExamine;")));
	TestTrue(TEXT("Escape 2 is taken"), FPersonalNewInterface::HandleEscape(false));
	TestEqual(TEXT("Escape 2: the examine window (opened last)"), OpenIds(All), FString(TEXT("AuditMenu;AuditVendor;AuditPack;")));
	TestTrue(TEXT("Escape 3 is taken"), FPersonalNewInterface::HandleEscape(false));
	TestEqual(TEXT("Escape 3: the vendor (the pack window is skipped; the main menu window in front is not next)"), OpenIds(All), FString(TEXT("AuditMenu;AuditPack;")));
	TestTrue(TEXT("Escape 4 is taken"), FPersonalNewInterface::HandleEscape(false));
	TestEqual(TEXT("Escape 4: the main menu window, as every other window"), OpenIds(All), FString(TEXT("AuditPack;")));
	TestFalse(TEXT("Escape 5: nothing left to close: the key goes on (it opens Settings, Game Play)"), FPersonalNewInterface::HandleEscape(false));
	TestEqual(TEXT("Escape never closes the pack window"), OpenIds(All), FString(TEXT("AuditPack;")));
	// A window opened again later is last again.
	PersonalUIWindows::Open(PlainSpec(TEXT("AuditExamine")), SNew(SBox));
	PersonalUIWindows::Open(Menu, SNew(SBox));
	PersonalUIWindows::Raise(TEXT("AuditExamine"));
	FPersonalNewInterface::HandleEscape(false);
	TestEqual(TEXT("opened again: the one opened last closes first, whichever is in front"), OpenIds(All), FString(TEXT("AuditPack;AuditExamine;")));
	return true;
}

// A pack window and the main pack's window have no Pin: a saved pinned state is ignored, the head always shows, Escape does not close them.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAuditPackNoPinTest, "ACE.Personal.UI.Audit.PackWindowNoPin",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAuditPackNoPinTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixesTests;
	FAuditDesk Fixture(TEXT("AuditPackPin"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const int32 Pack = 0x7A000010;
	const FPersonalUIWindowSpec Spec = PersonalUIPackWindows::MakeSpec(Pack);
	TestFalse(TEXT("a pack window's spec has no Pin"), Spec.bPin);
	TestTrue(TEXT("Escape never closes a pack window"), Spec.bNoEscape);
	// A pinned state saved before the audit: ignored.
	FPersonalUIWindowSaved Saved;
	Saved.bPinned = true;
	D.SetSaved(Spec.Id, &Saved);
	PersonalUIWindows::Open(Spec, SNew(SBox));
	TestFalse(TEXT("a saved pinned state is ignored"), D.IsPinned(Spec.Id));
	TestTrue(TEXT("the head always shows"), D.IsChromeShown(Spec.Id));
	PersonalUIWindows::SetQuickShowForTests(false);
	D.Options.bQuickShow = false;
	TestTrue(TEXT("the head shows without Quick-show too"), D.IsChromeShown(Spec.Id));
	TestFalse(TEXT("it cannot be pinned"), D.SetPinned(Spec.Id, true));
	TestFalse(TEXT("Escape does not close it"), FPersonalNewInterface::HandleEscape(false));
	TestTrue(TEXT("still open"), PersonalUIWindows::IsOpen(Spec.Id));
	// The other windows with Pin keep it (the main menu window).
	TestTrue(TEXT("the main menu window keeps Pin"), PersonalUIMenu::MakeSpec(TEXT("Menu1")).bPin);
	return true;
}

// The Spellbook's menu: Add to Shortcut Menu, Remove from Spellbook; no Examine.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAuditSpellMenuTest, "ACE.Personal.UI.Audit.SpellMenu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAuditSpellMenuTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("the spell menu's rows, in order"), FString::Join(PersonalUISpells::MenuRowTexts(), TEXT("|")), FString(TEXT("Examine|Add to Shortcut Menu|Remove from Spellbook")));
	return true;
}

// Settings: the Interface and Shortcut Menu groups are on Config, not on Game Play; no Target Bar Opacity (the target window is always at
// 100%); the Config page sizes from the bottom edge and goes back to the normal size with another page or when the window is closed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAuditSettingsTest, "ACE.Personal.UI.Audit.Settings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAuditSettingsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixesTests;
	using PersonalUIInterfaceLook::EOpacity;
	FAuditDesk Fixture(TEXT("AuditSettings"));
	const TSharedRef<SPersonalUISettingsPage> GamePlay = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::GamePlay);
	const TSharedRef<SPersonalUISettingsPage> Config = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	TestEqual(TEXT("Game Play has its five buttons"), GamePlay->GetButtonLabels().Num(), 5);
	// The interface options are rows of User Interface Options, the Shortcut Menu's a category of their own below it, both on Game Play.
	TestTrue(TEXT("Game Play has User Interface Options"), GamePlay->GetHeadingTexts().Contains(TEXT("User Interface Options")));
	TestTrue(TEXT("Game Play has Shortcut Menu Options"), GamePlay->GetHeadingTexts().Contains(TEXT("Shortcut Menu Options")));
	TestFalse(TEXT("Config has no User Interface Options"), Config->GetHeadingTexts().Contains(TEXT("User Interface Options")));
	for (const TCHAR* Label : {TEXT("Main Window Opacity"), TEXT("Pack Window Opacity"), TEXT("Shortcut Menu Opacity")})
	{
		TestTrue(FString::Printf(TEXT("Game Play has the slider %s"), Label), GamePlay->GetSlider(Label).IsValid());
		TestFalse(FString::Printf(TEXT("Config has no slider %s"), Label), Config->GetSlider(Label).IsValid());
	}
	// Interface Scale is a slider (80 to 120 by 1) in the drop-down's place.
	TestTrue(TEXT("Game Play has the slider Interface Scale"), GamePlay->GetSlider(TEXT("Interface Scale")).IsValid() && !GamePlay->GetSelect(TEXT("Interface Scale")).IsValid());
	for (const TCHAR* Label : {TEXT("Background Color"), TEXT("Shortcut Menu Rows")})
	{
		TestTrue(FString::Printf(TEXT("Game Play has the choice %s"), Label), GamePlay->GetSelect(Label).IsValid());
	}
	for (const TCHAR* Label : {TEXT("Snap Windows"), TEXT("Health Bars Above Mobs"), TEXT("Show Auxiliary Shortcut Menu")})
	{
		TestTrue(FString::Printf(TEXT("Game Play has the toggle %s"), Label), GamePlay->GetCheck(Label).IsValid());
	}
	// After-merge build 2: Vertical Vitals Bars left the interface (the vitals' saved form, switched by their buttons).
	TestFalse(TEXT("no Vertical Vitals Bars on Config"), Config->GetCheck(TEXT("Vertical Vitals Bars")).IsValid());
	TestFalse(TEXT("no Target Bar Opacity on Config"), Config->GetSlider(TEXT("Target Bar Opacity")).IsValid());
	TestFalse(TEXT("no Target Bar Opacity on Game Play"), GamePlay->GetSlider(TEXT("Target Bar Opacity")).IsValid());
	TestEqual(TEXT("the target window is at 100%"), PersonalUIInterfaceLook::GetOpacity(EOpacity::TargetBar), 100);
	PersonalUIInterfaceLook::SetOpacityLive(EOpacity::TargetBar, 40);
	TestEqual(TEXT("the target window stays at 100% whatever is set"), PersonalUIInterfaceLook::GetOpacity(EOpacity::TargetBar), 100);

	// The Config page's height.
	const int32 Settings = PersonalUIMenu::FindSection(TEXT("Settings"));
	const int32 ConfigPage = PersonalUIMenu::FindPage(Settings, TEXT("Config")), GamePlayPage = PersonalUIMenu::FindPage(Settings, TEXT("Game Play"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FString Id = PersonalUIMenu::OpenNew(Settings, GamePlayPage, FString(), TEXT("test"));
	const int32 Normal = PersonalUISizes::CssPx(PersonalUIMenu::InsideHeightCss, 100);
	TestFalse(TEXT("Game Play does not size"), D.FindSpec(Id)->ResizesY());
	PersonalUIMenu::Show(Id, Settings, ConfigPage, TEXT("test"));
	TestTrue(TEXT("Config is the page shown"), PersonalUIMenu::IsConfigShown(Id));
	TestTrue(TEXT("Config sizes from the bottom edge"), D.FindSpec(Id)->ResizesY() && !D.FindSpec(Id)->ResizesX() && !D.FindSpec(Id)->ResizesTop());
	TestEqual(TEXT("Config opens at the normal size"), D.InsidePx(Id).Y, Normal);
	if (TestTrue(TEXT("the bottom edge drags"), D.BeginDrag(Id, EPersonalUIZone::Bottom)))
	{
		D.DragTo(FIntPoint(0, 137), true);
		D.EndDrag();
	}
	TestEqual(TEXT("dragged taller by any amount"), D.InsidePx(Id).Y, Normal + 137);
	if (D.BeginDrag(Id, EPersonalUIZone::Bottom))
	{
		D.DragTo(FIntPoint(0, -400), true);
		D.EndDrag();
	}
	TestEqual(TEXT("never shorter than the normal size"), D.InsidePx(Id).Y, Normal);
	if (D.BeginDrag(Id, EPersonalUIZone::Bottom))
	{
		D.DragTo(FIntPoint(0, 90), true);
		D.EndDrag();
	}
	TestEqual(TEXT("taller again"), D.InsidePx(Id).Y, Normal + 90);
	// After-merge build 1 (gvbz, 2026-12-01): Config keeps its own height, saved under its own id (not the window's), across page tabs,
	// closing the window and logging out (the windows' file).
	const FPersonalUIWindowSaved* Saved = D.FindSaved(Id);
	TestFalse(TEXT("the Config page's height is not saved with the window"), Saved && Saved->bHasSize);
	TestEqual(TEXT("it is kept under the page's id"), PersonalUIMenu::KeptHeightCss(PersonalUIMenu::ConfigPageId), float(PersonalUIMenu::InsideHeightCss + 90.f));
	TestTrue(TEXT("in the windows' file"), D.ToJson()->HasField(PersonalUIMenu::ConfigPageId));
	PersonalUIMenu::Show(Id, Settings, GamePlayPage, TEXT("test"));
	TestEqual(TEXT("another page: the normal size"), D.InsidePx(Id).Y, Normal);
	PersonalUIMenu::Show(Id, Settings, ConfigPage, TEXT("test"));
	TestEqual(TEXT("back on Config: its height (kept)"), D.InsidePx(Id).Y, Normal + 90);
	if (D.BeginDrag(Id, EPersonalUIZone::Bottom))
	{
		D.DragTo(FIntPoint(0, 60), true);
		D.EndDrag();
	}
	PersonalUIMenu::Close(Id, TEXT("test"));
	const FString Again = PersonalUIMenu::OpenNew(Settings, ConfigPage, FString(), TEXT("test"));
	TestEqual(TEXT("closed and opened again: its height"), D.InsidePx(Again).Y, Normal + 150);
	{
		// Logging out and in: the file read again.
		FPersonalUIDesk Read;
		Read.FromJson(D.ToJson());
		const FPersonalUIWindowSaved* FromFile = Read.FindSaved(PersonalUIMenu::ConfigPageId);
		TestTrue(TEXT("read again from the file: its height"), FromFile && FromFile->bHasSize && FMath::IsNearlyEqual(FromFile->InsideCss.Y, double(PersonalUIMenu::InsideHeightCss + 150.f), 0.01));
	}
	// The Backpack sizes from the bottom edge too, with a height of its own (none kept here: the normal size).
	PersonalUIMenu::Show(Again, 0, INDEX_NONE, TEXT("test"));
	TestTrue(TEXT("the Backpack still sizes from the bottom edge"), D.FindSpec(Again)->ResizesY());
	TestEqual(TEXT("the Backpack's height is its own"), D.InsidePx(Again).Y, Normal);
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIWindows::Forget(PersonalUIMenu::ConfigPageId);
	PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
	return true;
}

// Keybinds, group Main Menu: of the sections only Backpack has a command; every page tab has its own.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAuditKeybindsTest, "ACE.Personal.UI.Audit.Keybinds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAuditKeybindsTest::RunTest(const FString& Parameters)
{
	TArray<FString> SectionCommands;
	int32 PageCommands = 0;
	for (const PersonalUIKeybinds::FTabCommand& T : PersonalUIKeybinds::TabCommands())
	{
		if (T.Page == INDEX_NONE)
		{
			SectionCommands.Add(T.Label);
		}
		else
		{
			++PageCommands;
		}
	}
	TestEqual(TEXT("the only section command"), FString::Join(SectionCommands, TEXT("|")), FString(TEXT("Backpack")));
	// Every page tab but Keybinds: Community 4, Spells 2, Character 4, Quests 3, World 3, Settings 4.
	TestEqual(TEXT("a command for every page tab"), PageCommands, 22);
	TArray<FString> MainMenu;
	for (const PersonalUIKeybinds::FCommand& C : PersonalUIKeybinds::Commands())
	{
		if (C.Group == 0)
		{
			MainMenu.Add(C.Label);
		}
	}
	TestEqual(TEXT("the Main Menu group: Backpack and the 22 page tabs"), MainMenu.Num(), 23);
	for (const TCHAR* Section : {TEXT("Community"), TEXT("Spells"), TEXT("Character"), TEXT("Quests"), TEXT("World"), TEXT("Settings")})
	{
		TestFalse(FString::Printf(TEXT("no command for the section %s"), Section), MainMenu.Contains(Section));
		const FKey Old = PersonalNewInterfaceKeys::ActionKey(Section);
		TestFalse(FString::Printf(TEXT("%s is no action any more"), Section),
			ACEInputBindings::Actions().ContainsByPredicate([&Old](const ACEInputBindings::FAction& A) { return A.Key == Old; }));
		TestFalse(FString::Printf(TEXT("%s is in no group of the page"), Section),
			PersonalUIKeybinds::Commands().ContainsByPredicate([&Old](const PersonalUIKeybinds::FCommand& C) { return C.Key == Old; }));
		TestTrue(FString::Printf(TEXT("%s: its saved keys are removed at start"), Section),
			PersonalNewInterfaceKeys::RemovedLabels().ContainsByPredicate([Section](const TCHAR* L) { return FCString::Strcmp(L, Section) == 0; }));
	}
	TestTrue(TEXT("Backpack is still an action"), ACEInputBindings::Actions().ContainsByPredicate([](const ACEInputBindings::FAction& A)
	{
		return A.Key == PersonalNewInterfaceKeys::ActionKey(TEXT("Backpack"));
	}));
	TestTrue(TEXT("Community: Fellowship has its command"), MainMenu.Contains(TEXT("Community: Fellowship")));
	TestTrue(TEXT("Settings: Game Play has its command"), MainMenu.Contains(TEXT("Settings: Game Play")));
	for (const PersonalUIKeybinds::FTabDefault& Default : PersonalUIKeybinds::TabDefaults())
	{
		TestEqual(TEXT("the only section default key is Backpack's"), FString(Default.Label), FString(TEXT("Backpack")));
	}
	return true;
}

// The examine window: one height for every kind, kept when another kind is shown; sized from the bottom edge; it stays open when the
// selection is cleared; an item has no inner box, and its inscription takes 300 characters.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAuditExamineTest, "ACE.Personal.UI.Audit.Examine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAuditExamineTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixesTests;
	using namespace PersonalUIExamine;
	FAuditDesk Fixture(TEXT("AuditExamine"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FTestEnv Env;
	Env.SelectedObject = [] { return 0; };
	SetEnvForTests(&Env);
	ON_SCOPE_EXIT { PersonalUIExamine::Close(TEXT("test")); SetEnvForTests(nullptr); };
	PersonalUIWindows::Forget(WindowId);
	FModel Item;
	Item.Kind = EKind::Item;
	Item.Guid = 0x80000001;
	Item.Title = TEXT("Wand");
	Item.TopRows.Add({TEXT("Value"), TEXT("10"), FLinearColor::White});
	Item.Lines.Add({TEXT("A wand."), FLinearColor::White});
	Item.bInscription = true;
	Item.bCanEdit = true;
	FModel Spell;
	Spell.Kind = EKind::Spell;
	Spell.Title = TEXT("Spell");
	Spell.School = TEXT("War Magic");
	FModel Player;
	Player.Kind = EKind::Player;
	Player.Guid = 0x50000002;
	Player.Title = TEXT("Player");
	FModel Creature = Player;
	Creature.Kind = EKind::Creature;
	// One height.
	const int32 Default = PersonalUISizes::CssPx(DefaultHeightCss, 100);
	for (const FModel* M : {&Item, &Spell, &Player, &Creature})
	{
		TestEqual(TEXT("every kind opens at the one height"), int32(InsideCss(*M).Y), int32(DefaultHeightCss));
		const FPersonalUIWindowSpec Spec = MakeSpec(*M);
		TestTrue(TEXT("sized from the bottom edge only"), Spec.ResizesY() && !Spec.ResizesX() && !Spec.ResizesTop());
		TestFalse(TEXT("no Pin"), Spec.bPin);
	}
	Show(Item, TEXT("test"));
	TestEqual(TEXT("an item at the default height"), D.InsidePx(WindowId).Y, Default);
	if (TestTrue(TEXT("the bottom edge drags"), D.BeginDrag(WindowId, EPersonalUIZone::Bottom)))
	{
		D.DragTo(FIntPoint(0, 200), true);
		D.EndDrag();
	}
	TestEqual(TEXT("dragged taller"), D.InsidePx(WindowId).Y, Default + 200);
	Show(Spell, TEXT("test"));
	TestEqual(TEXT("a spell: the height set is kept"), D.InsidePx(WindowId).Y, Default + 200);
	TestEqual(TEXT("a spell: the one width"), D.InsidePx(WindowId).X, 360);
	Show(Player, TEXT("test"));
	TestEqual(TEXT("a player: the height set is kept"), D.InsidePx(WindowId).Y, Default + 200);
	TestEqual(TEXT("a player: the one width"), D.InsidePx(WindowId).X, 360);
	Show(Creature, TEXT("test"));
	TestEqual(TEXT("a creature: the height set is kept"), D.InsidePx(WindowId).Y, Default + 200);
	PersonalUIExamine::Close(TEXT("test"));
	Show(Item, TEXT("test"));
	TestEqual(TEXT("closed and opened: the height set is remembered"), D.InsidePx(WindowId).Y, Default + 200);
	TestEqual(TEXT("an item: the one width"), D.InsidePx(WindowId).X, 360);
	if (D.BeginDrag(WindowId, EPersonalUIZone::Bottom))
	{
		D.DragTo(FIntPoint(0, -2000), true);
		D.EndDrag();
	}
	TestEqual(TEXT("dragged shorter: down to the least height"), D.InsidePx(WindowId).Y, PersonalUISizes::CssPx(MinHeightCss, 100));
	// It stays open when the selection is cleared (a click elsewhere in the world).
	TestTrue(TEXT("open before the selection is cleared"), IsOpen());
	HandleSelection(0, FString(), false);
	TestTrue(TEXT("the selection cleared: it stays open"), IsOpen() && PersonalUIWindows::IsOpen(WindowId));
	TestEqual(TEXT("it keeps showing what it showed"), Shown().Title, FString(TEXT("Wand")));
	// A new selection is still followed.
	HandleSelection(0x80000002, TEXT("Sword"), true);
	TestEqual(TEXT("a new selection is followed"), Shown().Title, FString(TEXT("Sword")));

	// The item's content: no inner box, no caption; the inscription box.
	const TSharedRef<SPersonalUIExamine> W = SNew(SPersonalUIExamine).Model(Item);
	// Audit fixes 2: the content is always in the window's scroll box; its bar is there only while there is something to scroll.
	W->SlatePrepass(1.f);
	TestTrue(TEXT("an item whose content fits has nothing to scroll"), W->GetScrollBox().IsValid() && !W->GetScrollBox()->IsNeeded());
	TestFalse(TEXT("no Inscription caption"), W->GetPiece(TEXT("inscription label")).IsValid());
	if (TestTrue(TEXT("the inscription box"), W->GetInscriptionBox().IsValid()))
	{
		TestEqual(TEXT("the inscription takes 300 characters"), W->GetInscriptionBox()->GetMaxLength(), 300);
		TestTrue(TEXT("the inscription box has its own scrollbar for a longer text"), W->GetInscriptionBox()->GetAreaScroll().IsValid());
	}
	TestEqual(TEXT("retail's limit"), InscriptionMaxLength, 300);
	FString Long;
	for (int32 I = 0; I < 400; ++I)
	{
		Long += TEXT("a");
	}
	TestEqual(TEXT("a pasted text is cut at 300"), SPersonalUITextInput::CutToLength(Long, InscriptionMaxLength).Len(), 300);
	TestEqual(TEXT("the inscription box is four lines high (4 by 21 and 10 above and below)"), int32(InscriptionBoxCss), 104);
	// Long check fixes: the line (2) in place of the box's frame, then the area (the box's 104 and the 18 under it).
	TestEqual(TEXT("the block under the text, no signature"), int32(InscriptionBlockCss(Item)), 2 + 104 + 18);
	FModel Signed = Item;
	Signed.Inscription = TEXT("Mine");
	Signed.Scribe = TEXT("+Gvbz");
	TestEqual(TEXT("the block under the text, with a signature"), int32(InscriptionBlockCss(Signed)), 2 + 104 + 36);
	// A long item text makes the content taller than the window: the shared scrollbar.
	FModel LongItem = Item;
	for (int32 I = 0; I < 40; ++I)
	{
		LongItem.Lines.Add({TEXT("Another line of the item's text."), FLinearColor::White});
	}
	TestTrue(TEXT("a long item's content is taller than the window"), ContentCss(LongItem).Y > double(DefaultHeightCss));
	const TSharedRef<SPersonalUIExamine> LongW = SNew(SPersonalUIExamine).Model(LongItem);
	LongW->SlatePrepass(1.f);
	TestTrue(TEXT("a long item gets the window's scrollbar"), LongW->GetScrollBox().IsValid() && LongW->GetScrollBox()->IsNeeded());
	// The header line: a spell, a player and (audit fixes 2) a creature have it; no band.
	const TSharedRef<SPersonalUIExamine> SpellW = SNew(SPersonalUIExamine).Model(Spell);
	const TSharedRef<SPersonalUIExamine> PlayerW = SNew(SPersonalUIExamine).Model(Player);
	const TSharedRef<SPersonalUIExamine> CreatureW = SNew(SPersonalUIExamine).Model(Creature);
	TestTrue(TEXT("a spell: the title's line under the header block, no band"), SpellW->GetPiece(TEXT("header line")).IsValid() && !SpellW->GetPiece(TEXT("rule")).IsValid());
	TestTrue(TEXT("a player: the title's line under the header block, no band"), PlayerW->GetPiece(TEXT("header line")).IsValid() && !PlayerW->GetPiece(TEXT("rule")).IsValid());
	TestTrue(TEXT("a creature: the same line, no band"), CreatureW->GetPiece(TEXT("header line")).IsValid() && !CreatureW->GetPiece(TEXT("rule")).IsValid());
	TestTrue(TEXT("a player and a creature have the model"), PlayerW->GetPiece(TEXT("model")).IsValid() && CreatureW->GetPiece(TEXT("model")).IsValid());
	return true;
}

// The loot window opens 18 pack places wide and can be dragged wider by whole slots, never narrower.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAuditLootWidthTest, "ACE.Personal.UI.Audit.LootWidth",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAuditLootWidthTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixesTests;
	FAuditDesk Fixture(TEXT("AuditLoot"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIWindowSpec Spec = PersonalUILoot::MakeSpec();
	Spec.OnClosed = nullptr;
	TestTrue(TEXT("the width sizes, the height does not"), Spec.ResizesX() && !Spec.ResizesY());
	PersonalUIWindows::Forget(Spec.Id);
	PersonalUIWindows::Open(Spec, SNew(SBox));
	D.MoveTo(Spec.Id, FIntPoint(300, 300));
	const int32 Default = PersonalUISizes::CssPx(PersonalUILoot::DefaultWidthCss, 100), Slot = PersonalUISizes::CssPx(42.f, 100);
	TestEqual(TEXT("it opens 18 pack places wide (900)"), D.InsidePx(Spec.Id).X, Default);
	auto Drag = [&D, &Spec](EPersonalUIZone Zone, int32 Dx)
	{
		if (D.BeginDrag(Spec.Id, Zone))
		{
			D.DragTo(FIntPoint(Dx, 0), true);
			D.EndDrag();
		}
	};
	Drag(EPersonalUIZone::Right, 100);
	TestEqual(TEXT("dragged 100 wider: two whole slots"), D.InsidePx(Spec.Id).X, Default + 2 * Slot);
	Drag(EPersonalUIZone::Right, 30);
	TestEqual(TEXT("30 more: one more whole slot"), D.InsidePx(Spec.Id).X, Default + 3 * Slot);
	Drag(EPersonalUIZone::Right, -1000);
	TestEqual(TEXT("never narrower than the default"), D.InsidePx(Spec.Id).X, Default);
	Drag(EPersonalUIZone::Left, -84);
	TestEqual(TEXT("the left edge sizes it too"), D.InsidePx(Spec.Id).X, Default + 2 * Slot);
	TestEqual(TEXT("the height stays"), D.InsidePx(Spec.Id).Y, PersonalUISizes::CssPx(138.f, 100));
	return true;
}

// A scrollbar with nothing to scroll is not drawn; the combat bar's slider runs the whole bar; the chess pieces are retail's pictures.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAuditPiecesTest, "ACE.Personal.UI.Audit.Pieces",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAuditPiecesTest::RunTest(const FString& Parameters)
{
	// The scrollbar.
	const TSharedRef<SPersonalUIScrollbar> Fits = SNew(SPersonalUIScrollbar).bHorizontal(true).ViewSize(300.f).ContentSize(300.f);
	const TSharedRef<SPersonalUIScrollbar> Scrolls = SNew(SPersonalUIScrollbar).bHorizontal(true).ViewSize(300.f).ContentSize(500.f);
	const TSharedRef<SPersonalUIScrollbar> Board = SNew(SPersonalUIScrollbar).ViewSize(300.f).ContentSize(300.f).ForceThumbCss(FVector2D(10.0, 40.0));
	TestFalse(TEXT("nothing to scroll: no part of the bar is drawn"), Fits->IsDrawn());
	TestTrue(TEXT("something to scroll: the bar is drawn"), Scrolls->IsDrawn());
	TestTrue(TEXT("a picture's forced handle is drawn"), Board->IsDrawn());

	// The combat bar.
	using namespace PersonalUIHudCombat;
	for (const float Width : {MinWidthCss, 800.f, MaxWidthCss})
	{
		const FLayout L = Layout(Width, 40.f);
		const FString At = FString::Printf(TEXT("%.0f wide: "), Width);
		TestEqual(At + TEXT("the green at 0 ends at the bar's left end"), BrightEnd(L, 0.f), L.Bar.X);
		TestEqual(At + TEXT("the green at 100 ends at the bar's right end"), BrightEnd(L, 1.f), L.Bar.Right());
		TestEqual(At + TEXT("the slider at 0 starts at the bar's left end"), MarkLeft(L, 0.f), L.Bar.X);
		TestEqual(At + TEXT("the slider at 100 ends at the bar's right end"), MarkLeft(L, 1.f) + MarkCss, L.Bar.Right());
		TestTrue(At + TEXT("Speed is clear of the slider at 0"), L.LeftWord.X >= L.Bar.X + MarkCss);
		TestTrue(At + TEXT("the right word is clear of the slider at 100"), L.RightWord.Right() <= L.Bar.Right() - MarkCss);
		TestEqual(At + TEXT("a press at the bar's left end is 0"), ValueAt(L, L.Bar.X, 0.f), 0.f);
		TestEqual(At + TEXT("a press at the bar's right end is 100"), ValueAt(L, L.Bar.Right(), MarkCss), 1.f);
	}

	// The chess pieces (1 pawn, 2 knight, 3 bishop, 4 rook, 5 queen, 6 king; the DAT's order is pawn, bishop, knight, rook, queen, king).
	const uint32 White[] = {0x06004CFD, 0x06004CFF, 0x06004CFE, 0x06004D00, 0x06004D01, 0x06004D02};
	for (int32 Kind = 1; Kind <= 6; ++Kind)
	{
		TestEqual(FString::Printf(TEXT("white piece %d"), Kind), PersonalUIChess::PiecePicture(int8(Kind)), White[Kind - 1]);
		TestEqual(FString::Printf(TEXT("black piece %d"), Kind), PersonalUIChess::PiecePicture(int8(-Kind)), White[Kind - 1] + 6);
	}
	TestEqual(TEXT("an empty square has no picture"), PersonalUIChess::PiecePicture(0), 0u);
	return true;
}
#endif
