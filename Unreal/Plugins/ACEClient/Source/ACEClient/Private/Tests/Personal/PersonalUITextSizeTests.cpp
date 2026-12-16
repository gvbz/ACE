#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Widgets/SVirtualWindow.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIHudCombat.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUIShortcutMacro.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Tests/Personal/PersonalUITextSizeCheck.h"

/**
 * New interface, 2026-11-29 (gvbz): all regular text is 15 css px. Every own window and page at 100% (the main menu window on each section
 * and page, a pack window, the Shortcut Menu and its slot menu, the macro window, the status bar, the effects and link windows, the combat
 * bar, a question window, the target window and a tooltip), each text by its font (PersonalUITextSizeCheck.h): regular 15; headings and
 * both tab rows 18 bold, window titles 17 bold, the names that stay 16 bold, the small sizes as they are. The list of every text walked is
 * written to Saved/Automation/PersonalUI/TextSizes.txt.
 */
namespace PersonalUITextSizeTests
{
	struct FTextScene
	{
		TSharedRef<SVirtualWindow> Window;
		FHittestGrid Grid;
		FIntPoint Size;

		FTextScene(const TSharedRef<SWidget>& Content, FIntPoint InSize)
			: Window(SNew(SVirtualWindow).Size(FVector2D(InSize)))
			, Size(InSize)
		{
			Window->SetContent(Content);
		}

		void Paint()
		{
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				++GFrameCounter;
				Window->SlatePrepass(1.f);
				const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(Size), FSlateLayoutTransform());
				Grid.SetHittestArea(FVector2D::ZeroVector, FVector2D(Size));
				Grid.Clear();
				FSlateWindowElementList Elements(Window);
				const FPaintArgs Args(nullptr, Grid, FVector2D::ZeroVector, FApp::GetCurrentTime(), 0.f);
				Window->Paint(Args, Geometry, Geometry.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
			}
		}
	};

	FPersonalUIBackpackItem Item(int32 Guid, const TCHAR* Name, int32 Count = 0)
	{
		FPersonalUIBackpackItem I;
		I.Guid = Guid;
		I.Tip = Count > 1 ? FString::Printf(TEXT("%d %s"), Count, Name) : FString(Name);
		I.Count = Count;
		I.IconId = 0x06001000 + (Guid & 0xFF);
		return I;
	}

	FPersonalUIBackpackSnapshot Inventory()
	{
		FPersonalUIBackpackSnapshot S;
		S.bValid = true;
		S.Server = TEXT("Test Server");
		S.Character = TEXT("Tester");
		S.PlayerGuid = 0x50000001;
		FPersonalUIBackpackPack& Main = S.Packs.AddDefaulted_GetRef();
		Main.Guid = S.PlayerGuid;
		Main.bMain = true;
		Main.Name = TEXT("Backpack");
		Main.Slots = 102;
		for (int32 I = 0; I < 12; ++I)
		{
			Main.Items.Add(Item(0x80001000 + I, TEXT("Healing Potion"), I % 3 == 0 ? 12 : 0));
		}
		FPersonalUIBackpackPack& Pack = S.Packs.AddDefaulted_GetRef();
		Pack.Guid = 0x80000101;
		Pack.Name = TEXT("Pack");
		Pack.Slots = 24;
		Pack.Icon = Item(Pack.Guid, TEXT("Pack"));
		Pack.Items.Add(Item(0x80002000, TEXT("Pyreals"), 250));
		return S;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITextSizesTest, "ACE.Personal.UI.TextSizes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITextSizesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUITextSizeTests;
	namespace Check = PersonalUITextSizeCheck;
	namespace SB = PersonalUIShortcutBars;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	const FString Base = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUITextSizes");
	IFileManager::Get().Delete(*(Base + TEXT(".windows.json")), false, true, true);
	IFileManager::Get().Delete(*(Base + TEXT(".hud.json")), false, true, true);
	PersonalUIWindows::SetSavePathForTests(Base + TEXT(".windows.json"));
	PersonalUIHud::SetSavePathForTests(Base + TEXT(".hud.json"));
	PersonalUIBackpack::SetSavePathForTests(Base + TEXT(".backpack.json"));
	FPersonalUIStyle::SetDataDirForTests(FString());
	FPersonalUIBackpackSnapshot Snapshot = Inventory();
	PersonalUIBackpack::SetSnapshotForTests(&Snapshot);
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT
	{
		SB::CloseMacroWindow(TEXT("test"));
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIPackWindows::HideAll();
		PersonalUIWindows::CloseAll();
		PersonalUIHudCombat::SetStateForTests(TOptional<PersonalUIHudCombat::FCombatState>());
		SB::ResetForTests();
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUIBackpack::SetSavePathForTests(FString());
		PersonalUIHud::SetCharacterForTests(FString());
		PersonalUIHud::SetSavePathForTests(FString());
		PersonalUIWindows::SetSavePathForTests(FString());
		PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
		PersonalUIScale::SetTestStep(0);
		PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
	};
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	D.SetScreen(Screen, 100);
	D.Options = FPersonalUIDeskOptions();
	FTextScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
	TArray<FString> Lines = {TEXT("Where | text | widget | face | css px")};
	int32 Walked = 0;
	// The names that stay 16 css px bold.
	TSet<FString> Names = {SB::MainName, TEXT("Pack"), TEXT("Backpack"), TEXT("Smaller"), TEXT("Larger"), TEXT("A Tooltip's Title")};
	auto Window = [](const FString& Id) -> TSharedPtr<SWidget> { return PersonalUIWindows::Find(Id); };

	// The main menu window: every section and page.
	for (int32 S = 0; S < PersonalUIMenu::Sections().Num(); ++S)
	{
		const int32 Pages = FMath::Max(1, PersonalUIMenu::NumPages(S));
		for (int32 P = 0; P < Pages; ++P)
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			const int32 Page = PersonalUIMenu::NumPages(S) ? P : INDEX_NONE;
			const FString Id = PersonalUIMenu::OpenNew(S, Page, FString(), TEXT("test"));
			Scene.Paint();
			const FString Where = PersonalUIMenu::SectionName(S) + (Page != INDEX_NONE ? TEXT(", ") + PersonalUIMenu::PageName(S, Page) : FString());
			const TSharedPtr<SWidget> W = Window(Id);
			if (!TestTrue(Where + TEXT(": the window"), W.IsValid()))
			{
				continue;
			}
			// The section row and the page row: 18 bold.
			TMap<FString, float> Required = {{PersonalUIMenu::SectionName(S), 18.f}};
			if (Page != INDEX_NONE)
			{
				Required.Add(PersonalUIMenu::PageName(S, Page), 18.f);
			}
			// The book's text is 16 css px on 26 px lines on purpose (Books_writable.png).
			const bool bBooks = PersonalUIMenu::SectionName(S) == TEXT("Quests") && Page != INDEX_NONE && PersonalUIMenu::PageName(S, Page) == TEXT("Books");
			Walked += Check::Check(*this, W.ToSharedRef(), Where, Names, Required, bBooks, &Lines);
		}
	}
	PersonalUIMenu::CloseAll(TEXT("test"));

	// The main pack's window (the final testing fixes: the only pack window): its name stays 16 bold.
	PersonalUIPackWindows::Open(Snapshot.Packs[0].Guid, EPersonalUIPressLook::Ready);
	Scene.Paint();
	if (const TSharedPtr<SWidget> W = Window(PersonalUIPackWindows::IdFor(Snapshot.Packs[0].Guid)))
	{
		Walked += Check::Check(*this, W.ToSharedRef(), TEXT("Main pack window"), Names, {{TEXT("Backpack"), 16.f}}, false, &Lines);
	}
	PersonalUIPackWindows::HideAll();

	// The Shortcut Menu (no name since HUD sizes, 2026-11-29), its slot menu (rows 15), the Auxiliary Menu, the macro window.
	SB::ResetForTests();
	SB::SetFolderForTests(Base + TEXT(".bars"));
	SB::SetCharacterForTests(TEXT("Test Server"), 0x50000001);
	PersonalUIHud::SetCharacterForTests(TEXT("test/textsizes"));
	SB::SyncWindowsForTests();
	D.MoveTo(SB::MainId, FIntPoint(300, 600));
	Scene.Paint();
	const TSharedPtr<SPersonalUIShortcutBar> Bar = Window(SB::MainId) ? SPersonalUIShortcutBar::FindIn(PersonalUIWindows::Find(SB::MainId)->GetContent()) : nullptr;
	if (TestTrue(TEXT("the Shortcut Menu"), Bar.IsValid()))
	{
		Walked += Check::Check(*this, Window(SB::MainId).ToSharedRef(), TEXT("Shortcut Menu"), Names, {}, false, &Lines);
		Bar->OpenMenu(0, FVector2D(400.0, 500.0));
		Scene.Paint();
		if (const TSharedPtr<SWidget> Menu = Bar->GetMenu())
		{
			Walked += Check::Check(*this, Menu.ToSharedRef(), TEXT("Slot menu"), Names, {{TEXT("Set Key..."), 15.f}, {TEXT("Clear Slot"), 15.f}}, false, &Lines);
		}
		Bar->GetAnchor()->Close();
		Bar->ShowTitleTip(TEXT("Larger"), FVector2D(400.0, 500.0));
		Scene.Paint();
		Bar->CloseTip();
	}
	if (const TSharedPtr<SWidget> Aux = Window(SB::AuxId))
	{
		Walked += Check::Check(*this, Aux.ToSharedRef(), TEXT("Auxiliary Menu"), Names, {}, false, &Lines);
	}
	SB::OpenMacroWindow(0, TEXT("test"));
	Scene.Paint();
	if (const TSharedPtr<SWidget> Macro = SB::MacroWindow())
	{
		// Automation build B tabs: no title and no headings over the parts; the Macro tab, then the Function tab with its heading.
		Walked += Check::Check(*this, Macro.ToSharedRef(), TEXT("Macro window, Macro tab"), Names,
			{{TEXT("Macro Name"), 15.f}, {TEXT("Commands, One per Line"), 15.f}, {TEXT("Save"), 15.f}, {TEXT("All Icons"), 15.f}}, false, &Lines);
		StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(Macro)->ShowTab(PersonalUIShortcutMacro::ETab::Function, TEXT("test"));
		Scene.Paint();
		Walked += Check::Check(*this, Macro.ToSharedRef(), TEXT("Macro window, Function tab"), Names, {{TEXT("Function Type"), 18.f}, {TEXT("Save"), 15.f}}, false, &Lines);
	}
	SB::CloseMacroWindow(TEXT("test"));
	PersonalUIWindows::CloseAll();

	// The status bar, the effects window (both lists), the link status window, the combat bar.
	PersonalUIHud::OpenPiecesForTests();
	PersonalUIHud::ToggleEffects(PersonalUIHud::EEffects::Beneficial, TEXT("test"));
	PersonalUIHud::ToggleLink(TEXT("test"));
	PersonalUIHudCombat::FCombatState Combat;
	Combat.bValid = true;
	Combat.Mode = 2;
	PersonalUIHudCombat::SetStateForTests(Combat);
	PersonalUIHudCombat::SyncWindowsForTests();
	Scene.Paint();
	for (const TCHAR* Id : {PersonalUIHud::StatusId, PersonalUIHud::VitalsId, PersonalUIHud::EffectsId, PersonalUIHud::LinkId, PersonalUIHudCombat::CombatId})
	{
		if (const TSharedPtr<SWidget> W = Window(Id))
		{
			TMap<FString, float> Required;
			if (FString(Id) == PersonalUIHud::EffectsId)
			{
				Required.Add(TEXT("Beneficial Spells in Effect"), 17.f);
			}
			else if (FString(Id) == PersonalUIHud::LinkId)
			{
				Required.Add(TEXT("Link Status"), 17.f);
			}
			else if (FString(Id) == PersonalUIHudCombat::CombatId)
			{
				Required.Add(TEXT("Medium"), 15.f);
			}
			Walked += Check::Check(*this, W.ToSharedRef(), Id, Names, Required, false, &Lines);
		}
		else
		{
			AddInfo(FString::Printf(TEXT("%s not open here"), Id));
		}
	}
	PersonalUIHud::ToggleEffects(PersonalUIHud::EEffects::Harmful, TEXT("test"));
	Scene.Paint();
	if (const TSharedPtr<SWidget> W = Window(PersonalUIHud::EffectsId))
	{
		Walked += Check::Check(*this, W.ToSharedRef(), TEXT("Harmful Spells in Effect"), Names, {{TEXT("Harmful Spells in Effect"), 17.f}}, false, &Lines);
	}
	PersonalUIHudCombat::SetStateForTests(TOptional<PersonalUIHudCombat::FCombatState>());
	PersonalUIWindows::CloseAll();

	// A question window (Log Off), its text and buttons 15, its title 17.
	if (const FPersonalUIConfirmForm* Form = FPersonalUIConfirmForm::Find(TEXT("ConfirmLogOff")))
	{
		const TSharedRef<SPersonalUIConfirm> Question = SNew(SPersonalUIConfirm).Form(*Form);
		FTextScene Q(SNew(SPersonalUIScaler)[Question], Screen);
		Q.Paint();
		Walked += Check::Check(*this, Question, TEXT("Question (Log Off)"), Names, {}, false, &Lines);
	}

	// The target window with a creature selected: its name is one of the small sizes (12 bold).
	PersonalUITargetBar::SetSelectionForTests(FPersonalUITargetSelection());
	{
		FPersonalUITargetSelection Sel;
		Sel.bValid = true;
		Sel.Guid = 0x70000010;
		Sel.Name = TEXT("Young Mosswart");
		Sel.bShowHealth = true;
		Sel.Health = .6f;
		PersonalUITargetBar::SetSelectionForTests(Sel);
		FTextScene T(PersonalUITargetBar::Host(), Screen);
		T.Paint();
		T.Paint();
		Walked += Check::Check(*this, PersonalUITargetBar::Host(), TEXT("Target window"), Names, {{TEXT("Young Mosswart"), 12.f}}, false, &Lines);
	}

	// A tooltip: its title and its lines 13 (the title was 16 until 2026-12-01).
	{
		TArray<FPersonalUITipLine> TipLines;
		TipLines.Add({TEXT("Value"), TEXT("1,000")});
		const TSharedRef<SPersonalUITooltip> Tip = SNew(SPersonalUITooltip).Title(FText::FromString(TEXT("A Tooltip's Title"))).Lines(TipLines);
		FTextScene T(SNew(SPersonalUIScaler)[Tip], FIntPoint(400, 300));
		T.Paint();
		Walked += Check::Check(*this, Tip, TEXT("Tooltip"), Names, {{TEXT("A Tooltip's Title"), 13.f}}, false, &Lines);
	}

	TestTrue(FString::Printf(TEXT("texts walked: %d"), Walked), Walked > 200);
	AddInfo(FString::Printf(TEXT("%d texts walked; the list: %s"), Walked, *(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI/TextSizes.txt"))));
	FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\n")), *(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI/TextSizes.txt")));
	return true;
}
#endif
