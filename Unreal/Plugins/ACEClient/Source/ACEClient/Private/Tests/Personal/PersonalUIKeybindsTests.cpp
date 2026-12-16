// New interface, stage E5 run 2 (2026-11-29): the Settings section's Keybinds page.
// - Commands: the groups and their commands against ACEInputBindings::Actions() less the removed commands; one command per tab from
//   the menu's own tab list (Keybinds excepted); the removed commands; labels in title case.
// - Page: at every step the spacing rule, the groups (a click through the widget shows a group), one row and three cells per command.
// - Capture: a click on a cell through the widget, then keys, mouse buttons, the wheel and a gamepad button through Slate's input
//   path (FSlateApplication, as the player's): a key, a combination, Escape (no change), Backspace (cleared), a conflict (Yes moves
//   it, No changes nothing), the gamepad column, the third key.
// - UI fixes (2026-12-08): no Apply and no Reset; a key set, a file loaded and Defaults take effect at once (saved as the new set and
//   made the active keys); the retail set untouched by every action.
// - Files: Save As and Load File in the own folder and form; a retail key file refused with a line saying why.
// - Lock: a game key and a world click do nothing while the page exists (pinned too); they work again after another page or closing.
// - Removed: the new set binds none of the removed commands, so their keys reach nothing.
// - Upgrade: run 2's one-time change on a copy of gvbz's own set (when it is on this computer).
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIHide.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Widgets/SVirtualWindow.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIMouseLook.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

namespace PersonalUIKeybindsTests
{
	using PersonalUIKeybinds::FKeySet;
	using PersonalNewInterfaceKeys::ESet;

	/** A settings file of its own (never written), the keys read from it; the questions answered by the test. */
	struct FKeysFile
	{
		FString PreviousIni;
		FConfigFile File;
		PersonalUIKeybinds::FEnv Env;
		TArray<FString> Notices;
		TArray<FString> Asked;
		FString Answer = TEXT("Yes");

		explicit FKeysFile(const TCHAR* Name, const FString& ReadFrom = FString())
		{
			PreviousIni = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			if (!ReadFrom.IsEmpty())
			{
				// A copy in memory of another settings file (read only: never written).
				File.Read(ReadFrom);
			}
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			ACEInputBindings::Reload();
			Env.Folder = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIKeybinds/Files");
			IFileManager::Get().DeleteDirectory(*Env.Folder, false, true);
			Env.Notices = &Notices;
			Env.Ask = [this](const FString& Text, const TArray<FString>& Buttons, TFunction<void(const FString&)> OnAnswer)
			{
				Asked.Add(Text);
				if (!Answer.IsEmpty() && OnAnswer)
				{
					OnAnswer(Buttons.Contains(Answer) ? Answer : Buttons.Last());
				}
			};
			PersonalUIKeybinds::SetEnvForTests(&Env);
			PersonalUIKeybinds::ResetForTests();
		}

		~FKeysFile()
		{
			PersonalUIKeybinds::ResetForTests();
			PersonalUIKeybinds::SetEnvForTests(nullptr);
			if (ACEInputBindings::IsEditing())
			{
				ACEInputBindings::Cancel();
			}
			GGameUserSettingsIni = PreviousIni;
			ACEInputBindings::Reload();
		}

		/** The new interface's set active ([ACE.InputBindings]) and a retail set stored, as in play with the new interface on. */
		void NewInterfaceActive()
		{
			using namespace PersonalNewInterfaceKeys;
			Save(ESet::Retail, ReadActive());
			FKeySet New = MakeFirstNewSet(ReadActive());
			ApplyActive(New);
			Save(ESet::NewInterface, New);
			GConfig->SetString(TEXT("Personal.NewInterface"), TEXT("ActiveKeySet"), TEXT("NewInterface"), GGameUserSettingsIni);
			PersonalUIKeybinds::ResetForTests();
		}

		static FString Section(const FString& Name)
		{
			TArray<FString> Lines;
			GConfig->GetSection(*Name, Lines, GGameUserSettingsIni);
			return FString::Join(Lines, TEXT("\n"));
		}
	};

	/** Hit testing as Slate does it (no renderer needed), as in the Settings fixes tests. */
	struct FKbScene
	{
		TSharedRef<SVirtualWindow> Window;
		FHittestGrid Grid;
		FIntPoint Size;

		FKbScene(const TSharedRef<SWidget>& Content, FIntPoint InSize)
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

		static FPointerEvent Event(FIntPoint P, bool bHeld)
		{
			const FVector2D At = FVector2D(P) + FVector2D(0.5, 0.5);
			TSet<FKey> Pressed;
			if (bHeld)
			{
				Pressed.Add(EKeys::LeftMouseButton);
			}
			return FPointerEvent(0, At, At, Pressed, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
		}

		/** A left click routed as Slate routes it; the widget that took the press. */
		TSharedPtr<SWidget> Click(FIntPoint P)
		{
			Paint();
			const TArray<FWidgetAndPointer> Path = Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false);
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				const FName Type = Path[I].Widget->GetType();
				if (Type != FName(TEXT("SVirtualWindow")) && Path[I].Widget->OnMouseButtonDown(Path[I].Geometry, Event(P, true)).IsEventHandled())
				{
					Path[I].Widget->OnMouseButtonUp(Path[I].Geometry, Event(P, false));
					Paint();
					return Path[I].Widget;
				}
			}
			return nullptr;
		}
	};

	FIntRect RectOf(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget)
		{
			return FIntRect();
		}
		const FGeometry& G = Widget->GetPaintSpaceGeometry();
		const FVector2f P = G.GetAbsolutePosition(), S = G.GetAbsoluteSize();
		const FIntPoint Min(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y));
		return FIntRect(Min, Min + FIntPoint(FMath::RoundToInt(S.X), FMath::RoundToInt(S.Y)));
	}

	FIntPoint Mid(const FIntRect& R)
	{
		return R.Min + R.Size() / 2;
	}

	FModifierKeysState Mods(bool bShift, bool bCtrl, bool bAlt)
	{
		return FModifierKeysState(bShift, false, bCtrl, false, bAlt, false, false, false, false);
	}

	/** A key pressed and let go through Slate's input path (its pre-processors first, as the player's key). */
	void Tap(FKey Key, const FModifierKeysState& M = FModifierKeysState())
	{
		FSlateApplication& App = FSlateApplication::Get();
		App.ProcessKeyDownEvent(FKeyEvent(Key, M, 0, false, 0, 0));
		App.ProcessKeyUpEvent(FKeyEvent(Key, M, 0, false, 0, 0));
	}

	/** Ctrl (or Shift, Alt) held, the key pressed and let go, then the modifier let go. */
	void Combination(FKey Modifier, FKey Key, const FModifierKeysState& Held)
	{
		FSlateApplication& App = FSlateApplication::Get();
		App.ProcessKeyDownEvent(FKeyEvent(Modifier, Held, 0, false, 0, 0));
		App.ProcessKeyDownEvent(FKeyEvent(Key, Held, 0, false, 0, 0));
		App.ProcessKeyUpEvent(FKeyEvent(Key, Held, 0, false, 0, 0));
		App.ProcessKeyUpEvent(FKeyEvent(Modifier, FModifierKeysState(), 0, false, 0, 0));
	}

	FKey CommandKey(const FString& Label)
	{
		const PersonalUIKeybinds::FCommand* C = PersonalUIKeybinds::Commands().FindByPredicate([&Label](const PersonalUIKeybinds::FCommand& X) { return X.Label == Label; });
		return C ? C->Key : FKey();
	}

	struct FPageScene
	{
		TSharedRef<SPersonalUISettingsPage> Page;
		FKbScene Scene;

		explicit FPageScene(int32 Step)
			: Page(PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Keybinds))
			, Scene(SNew(SPersonalUIScaler)[Page], FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), Step))
		{
			Scene.Paint();
		}

		void Tick()
		{
			Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
			Scene.Paint();
		}

		bool ShowGroup(const TCHAR* Name)
		{
			const int32 G = PersonalUIKeybinds::Groups().IndexOfByPredicate([Name](const TCHAR* X) { return FCString::Strcmp(X, Name) == 0; });
			if (!Page->GetGroupRows().IsValidIndex(G))
			{
				return false;
			}
			Scene.Click(Mid(RectOf(Page->GetGroupRows()[G])));
			Tick();
			return Page->GetKeyGroup() == G;
		}

		/** A click on a cell through the widget, after scrolling its row into view. */
		bool ClickCell(FKey Command, int32 Slot)
		{
			TSharedPtr<SPersonalUIKeyCell> Cell = Page->GetKeyCell(Command, Slot);
			if (!Cell)
			{
				return false;
			}
			FIntRect R = RectOf(Cell);
			const FIntRect Box = RectOf(Page->GetScrollBox());
			if (R.Max.Y > Box.Max.Y || R.Min.Y < Box.Min.Y)
			{
				Page->GetScrollBox()->SetOffsetPx(FMath::Max(0.f, Page->GetScrollBox()->GetOffsetPx() + float(R.Min.Y - Box.Min.Y)));
				Scene.Paint();
				R = RectOf(Cell);
			}
			return Scene.Click(Mid(R)) == Cell;
		}
	};
}

// The groups and their commands, the tab commands, the removed commands.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsCommandsTest, "ACE.Personal.UI.Keybinds.Commands",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsCommandsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	TArray<FString> GroupNames;
	for (const TCHAR* G : PersonalUIKeybinds::Groups())
	{
		GroupNames.Add(G);
	}
	// The Shortcut Bars (2026-11-29): a seventh group.
	TestEqual(TEXT("the groups"), FString::Join(GroupNames, TEXT("|")), FString(TEXT("Main Menu|Movement|Camera|Combat|UI|Emotes|Shortcut Menu")));
	// One command per page tab, in the window's order, from the menu's own list; Keybinds has none. 2026-11-30 (gvbz, audit): of the
	// sections only the one with no pages (Backpack) has a command.
	TArray<FString> Expected;
	for (const PersonalUIMenu::FSection& S : PersonalUIMenu::Sections())
	{
		if (S.Pages.Num() == 0)
		{
			Expected.Add(S.Name);
		}
		for (const TCHAR* P : S.Pages)
		{
			if (FString(P) != TEXT("Keybinds"))
			{
				Expected.Add(FString(S.Name) + TEXT(": ") + P);
			}
		}
	}
	TArray<FString> MainMenu;
	for (const PersonalUIKeybinds::FCommand& C : PersonalUIKeybinds::CommandsOf(PersonalUIKeybinds::GroupMainMenu))
	{
		MainMenu.Add(C.Label);
	}
	TestEqual(TEXT("Main Menu: one command per tab, from the menu's tab list, Keybinds excepted"), FString::Join(MainMenu, TEXT("|")), FString::Join(Expected, TEXT("|")));
	AddInfo(FString::Printf(TEXT("Main Menu (%d): %s"), MainMenu.Num(), *FString::Join(MainMenu, TEXT(", "))));
	// Every action of the binder is in exactly one group unless removed (or Compass's own section-less command, in UI).
	TSet<FKey> Shown;
	for (const PersonalUIKeybinds::FCommand& C : PersonalUIKeybinds::Commands())
	{
		TestFalse(TEXT("shown once: ") + C.Label, Shown.Contains(C.Key));
		Shown.Add(C.Key);
		TestFalse(TEXT("a removed command is not shown: ") + C.Label, PersonalUIKeybinds::IsRemoved(C.Key));
		TestEqual(TEXT("title case: ") + C.Label, C.Label, PersonalUIKeybinds::Title(C.Label));
	}
	int32 Removed = 0;
	for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
	{
		if (PersonalUIKeybinds::IsRemoved(A.Key))
		{
			++Removed;
			continue;
		}
		TestTrue(FString::Printf(TEXT("the binder's %s is on the page"), A.Label), Shown.Contains(A.Key));
		TestFalse(FString::Printf(TEXT("no Character Settings group (%s)"), A.Label), FString(A.Page) == TEXT("CharacterSettings"));
	}
	// The Shortcut Bars (2026-11-29): Shortcut 1 to 16 are back (the Auxiliary Menu's), in the group Shortcut Menu; 17 and 18 are removed.
	// Hide UI fixes (2026-12-08): his Show / Hide Interface is removed too.
	TestEqual(TEXT("the removed commands (create shortcut, spells 12, spell bar 9, retail panels 15, Shortcut 17 and 18, Show / Hide Interface, World panel)"), Removed, 41);
	TestEqual(TEXT("every removed id is an action of the binder"), PersonalUIKeybinds::RemovedKeys().Num(), 41);
	for (int32 G = 0; G < PersonalUIKeybinds::Groups().Num(); ++G)
	{
		TArray<FString> Labels;
		for (const PersonalUIKeybinds::FCommand& C : PersonalUIKeybinds::CommandsOf(G))
		{
			Labels.Add(C.Label);
		}
		AddInfo(FString::Printf(TEXT("%s (%d): %s"), PersonalUIKeybinds::Groups()[G], Labels.Num(), *FString::Join(Labels, TEXT(", "))));
	}
	TestEqual(TEXT("Movement"), PersonalUIKeybinds::CommandsOf(1).Num(), 10);
	TestTrue(TEXT("labels: Run / Walk Modifier, Quick-Show Pinned Windows (Hold), Bird's-Eye Camera"), !CommandKey(TEXT("Run / Walk Modifier")).GetFName().IsNone()
		&& !CommandKey(TEXT("Quick-Show Pinned Windows (Hold)")).GetFName().IsNone() && !CommandKey(TEXT("Bird's-Eye Camera")).GetFName().IsNone());
	// Key names as retail's window shows them.
	TestEqual(TEXT("key name: L Shift"), PersonalUIKeybinds::KeyText(FInputChord(EKeys::LeftShift)), FString(TEXT("L Shift")));
	TestEqual(TEXT("key name: Alt+A"), PersonalUIKeybinds::KeyText(FInputChord(EKeys::A, false, false, true, false)), FString(TEXT("Alt+A")));
	TestEqual(TEXT("key name: Space"), PersonalUIKeybinds::KeyText(FInputChord(EKeys::SpaceBar)), FString(TEXT("Space")));
	TestEqual(TEXT("key name: RT+A / Cross"), PersonalUIKeybinds::KeyText(FInputChord(EKeys::Gamepad_FaceButton_Bottom), {EKeys::Gamepad_RightTrigger}), FString(TEXT("RT+A / Cross")));
	return true;
}

// At every step: the spacing rule and the pieces; a group shown by a click on it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsPageTest, "ACE.Personal.UI.Keybinds.Page",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	FKeysFile Keys(TEXT("PersonalUIKeybindsPage.ini"));
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		FPageScene S(Step);
		const TSharedRef<SPersonalUISettingsPage>& P = S.Page;
		auto Placed = [&P](const FString& Name) { const FIntRect* R = P->GetPlaced().Find(Name); return R ? *R : FIntRect(); };
		const int32 Pad = PersonalUISizes::CssPx(16.f, Step);
		const int32 Right = PersonalUISizes::CssPx(P->GetArea().Right(), Step), Bottom = PersonalUISizes::CssPx(P->GetArea().Bottom(), Step);
		TestEqual(At + TEXT("the group list 16 from the left and top"), Placed(TEXT("group Main Menu")).Min, FIntPoint(Pad, Pad));
		TestEqual(At + TEXT("seven groups (Shortcut Bars the seventh)"), P->GetGroupRows().Num(), 7);
		const FIntRect Box = Placed(TEXT("table box"));
		TestEqual(At + TEXT("the table box 16 from the top"), Box.Min.Y, Pad);
		TestTrue(At + TEXT("the table box ends 16 from the right"), FMath::Abs(Box.Max.X - Right) <= 1);
		TestTrue(At + TEXT("Load File... 12 below the box"), FMath::Abs(Placed(TEXT("button Load File...")).Min.Y - (Box.Max.Y + PersonalUISizes::CssPx(12.f, Step))) <= 1);
		TestTrue(At + TEXT("Save As... ends 16 from the right"), FMath::Abs(Placed(TEXT("button Save As...")).Max.X - Right) <= 1);
		TestTrue(At + TEXT("the footer on the bottom line"), FMath::Abs(Placed(TEXT("button Defaults")).Max.Y - Bottom) <= 1);
		TestTrue(At + TEXT("the footer ends 16 from the right"), FMath::Abs(Placed(TEXT("button Defaults")).Max.X - Right) <= 1);
		TestTrue(At + TEXT("the footer 12 below Load File..."), FMath::Abs(Placed(TEXT("button Defaults")).Min.Y - (Placed(TEXT("button Load File...")).Max.Y + PersonalUISizes::CssPx(12.f, Step))) <= 2);
		// Main Menu: three cells per command.
		for (const PersonalUIKeybinds::FCommand& C : PersonalUIKeybinds::CommandsOf(0))
		{
			for (const int32 Slot : PersonalUIKeybinds::ShownSlots)
			{
				TestTrue(At + TEXT("a cell: ") + C.Label, P->GetKeyCell(C.Key, Slot).IsValid());
			}
		}
		TestFalse(At + TEXT("UI fixes: no Apply and no Reset"), P->GetButton(TEXT("Apply")).IsValid() || P->GetButton(TEXT("Reset")).IsValid());
		TestTrue(At + TEXT("Defaults available"), P->GetButton(TEXT("Defaults"))->IsEnabled());
		// A click on a group shows it.
		TestTrue(At + TEXT("a click on Movement shows it"), S.ShowGroup(TEXT("Movement")));
		TestTrue(At + TEXT("Movement's rows"), P->GetKeyCell(CommandKey(TEXT("Move Forward")), 0).IsValid() && !P->GetKeyCell(CommandKey(TEXT("Backpack")), 0).IsValid());
		TestEqual(At + TEXT("Move Forward shows W"), P->GetKeyCell(CommandKey(TEXT("Move Forward")), 0)->GetCellText(), FString(TEXT("W")));
		TestTrue(At + TEXT("a click on Emotes shows it"), S.ShowGroup(TEXT("Emotes")));
	}
	return true;
}

// Capture through the widget and Slate's input path; the conflict question; the gamepad column; the third key.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsCaptureTest, "ACE.Personal.UI.Keybinds.Capture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsCaptureTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FKeysFile Keys(TEXT("PersonalUIKeybindsCapture.ini"));
	Keys.NewInterfaceActive();
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	FPageScene S(100);
	using PersonalUIKeybinds::DraftChord;
	TestTrue(TEXT("Movement"), S.ShowGroup(TEXT("Movement")));
	const FKey Jump = CommandKey(TEXT("Jump")), Autorun = CommandKey(TEXT("Autorun")), StrafeLeft = CommandKey(TEXT("Strafe Left"));

	// A key: Jump's Key 2 takes P (free in the new set: Attributes is removed).
	TestTrue(TEXT("a click on Jump's Key 2 is the cell's"), S.ClickCell(Jump, 1));
	TestTrue(TEXT("the cell waits"), PersonalUIKeybinds::IsCapturing(Jump, 1));
	TestEqual(TEXT("the waiting cell says so"), S.Page->GetKeyCell(Jump, 1)->GetCellText(), FString(TEXT("Press a Key")));
	Tap(EKeys::P);
	TestFalse(TEXT("the key ends the wait"), PersonalUIKeybinds::IsCapturing());
	TestTrue(TEXT("Jump Key 2 = P"), DraftChord(Jump, 1) == FInputChord(EKeys::P));
	TestTrue(TEXT("UI fixes: in effect at once"), ACEInputBindings::Get(Jump, 1) == FInputChord(EKeys::P));
	TestTrue(TEXT("UI fixes: the lock is back on after the key took effect"), ACEInputBindings::IsEditing());
	S.Tick();
	TestEqual(TEXT("the cell shows P"), S.Page->GetKeyCell(Jump, 1)->GetCellText(), FString(TEXT("P")));
	TestFalse(TEXT("UI fixes: no Apply and no Reset"), S.Page->GetButton(TEXT("Apply")).IsValid() || S.Page->GetButton(TEXT("Reset")).IsValid());

	// A combination: Ctrl held, J pressed and let go.
	S.ClickCell(Jump, 1);
	Combination(EKeys::LeftControl, EKeys::J, Mods(false, true, false));
	TestTrue(TEXT("Ctrl+J"), DraftChord(Jump, 1) == FInputChord(EKeys::J, false, true, false, false));
	TestEqual(TEXT("Ctrl+J named as retail does"), PersonalUIKeybinds::KeyText(DraftChord(Jump, 1)), FString(TEXT("Ctrl+J")));
	// A mouse button with Shift (retail's selector takes mouse buttons with modifiers), and the wheel.
	S.ClickCell(Jump, 1);
	FSlateApplication::Get().ProcessMouseButtonDownEvent(nullptr, FPointerEvent(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>(), EKeys::MiddleMouseButton, 0.f, Mods(true, false, false)));
	FSlateApplication::Get().ProcessMouseButtonUpEvent(FPointerEvent(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>(), EKeys::MiddleMouseButton, 0.f, Mods(true, false, false)));
	TestTrue(TEXT("Shift+Middle Mouse Button"), DraftChord(Jump, 1) == FInputChord(EKeys::MiddleMouseButton, true, false, false, false));
	S.ClickCell(Jump, 1);
	FPointerEvent Wheel(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>(), EKeys::Invalid, 1.f, FModifierKeysState());
	FSlateApplication::Get().ProcessMouseWheelOrGestureEvent(Wheel, nullptr);
	TestTrue(TEXT("the wheel"), DraftChord(Jump, 1) == FInputChord(EKeys::MouseScrollUp));
	// Escape ends the wait with no change.
	S.ClickCell(Jump, 1);
	Tap(EKeys::Escape);
	TestFalse(TEXT("Escape ends the wait"), PersonalUIKeybinds::IsCapturing());
	TestTrue(TEXT("Escape changes nothing"), DraftChord(Jump, 1) == FInputChord(EKeys::MouseScrollUp));
	// Backspace alone clears the cell.
	S.ClickCell(Jump, 1);
	Tap(EKeys::BackSpace);
	TestFalse(TEXT("Backspace clears the cell"), DraftChord(Jump, 1).Key.IsValid());

	// A conflict: Q is Autorun's. No changes nothing; Yes moves it (retail's rule: one key, one command).
	Keys.Answer = TEXT("No");
	S.ClickCell(Jump, 1);
	Tap(EKeys::Q);
	TestEqual(TEXT("the question names the key and both commands"), Keys.Asked.Num() ? Keys.Asked.Last() : FString(), FString(TEXT("Q is used by Autorun. Use it for Jump instead?")));
	TestTrue(TEXT("No: Autorun keeps Q, Jump gets nothing"), DraftChord(Autorun, 0) == FInputChord(EKeys::Q) && !DraftChord(Jump, 1).Key.IsValid());
	Keys.Answer = TEXT("Yes");
	S.ClickCell(Jump, 1);
	Tap(EKeys::Q);
	TestTrue(TEXT("Yes: Jump has Q"), DraftChord(Jump, 1) == FInputChord(EKeys::Q));
	TestFalse(TEXT("Yes: Autorun lost Q"), DraftChord(Autorun, 0).Key.IsValid());
	// HUD sizes side item (2026-11-29): a Shortcut Menu slot's command named in the question as the page names it (Row 1, Slot 1).
	Keys.Answer = TEXT("No");
	S.ClickCell(Jump, 1);
	Tap(EKeys::One);
	TestEqual(TEXT("the question names the slot command Row 1, Slot 1"), Keys.Asked.Num() ? Keys.Asked.Last() : FString(), FString(TEXT("1 is used by Row 1, Slot 1. Use it for Jump instead?")));
	TestTrue(TEXT("No: Jump keeps Q"), DraftChord(Jump, 1) == FInputChord(EKeys::Q));
	Keys.Answer = TEXT("Yes");

	// The gamepad column takes a gamepad button; a keyboard key does not end its wait.
	S.ClickCell(Jump, PersonalUIKeybinds::SlotGamepad);
	Tap(EKeys::K);
	TestTrue(TEXT("a keyboard key leaves the gamepad cell waiting"), PersonalUIKeybinds::IsCapturing(Jump, PersonalUIKeybinds::SlotGamepad));
	Tap(EKeys::Gamepad_FaceButton_Top);
	TestTrue(TEXT("the gamepad cell takes Y / Triangle"), DraftChord(Jump, PersonalUIKeybinds::SlotGamepad) == FInputChord(EKeys::Gamepad_FaceButton_Top));
	// A key cell does not take a gamepad button.
	S.ClickCell(Jump, 0);
	Tap(EKeys::Gamepad_FaceButton_Left);
	TestTrue(TEXT("a gamepad button leaves a key cell waiting"), PersonalUIKeybinds::IsCapturing(Jump, 0));
	Tap(EKeys::Escape);

	// Two keys: Strafe Left has a third (Alt+Left); it stays until Key 1 or Key 2 changes.
	TestTrue(TEXT("Strafe Left's third key"), DraftChord(StrafeLeft, PersonalUIKeybinds::SlotThird) == FInputChord(EKeys::Left, false, false, true, false));
	S.ClickCell(StrafeLeft, PersonalUIKeybinds::SlotGamepad);
	Tap(EKeys::Gamepad_DPad_Left);
	TestTrue(TEXT("the gamepad cell leaves the third key"), DraftChord(StrafeLeft, PersonalUIKeybinds::SlotThird).Key.IsValid());
	S.ClickCell(StrafeLeft, 1);
	Tap(EKeys::Comma);
	TestFalse(TEXT("Key 2 changed: the third key is cleared"), DraftChord(StrafeLeft, PersonalUIKeybinds::SlotThird).Key.IsValid());
	// UI fixes: what the conflict's Yes moved is in effect too.
	TestTrue(TEXT("in effect: Jump has Q, Autorun not"), ACEInputBindings::Get(Jump, 1) == FInputChord(EKeys::Q) && !ACEInputBindings::Get(Autorun, 0).Key.IsValid());
	return true;
}

// UI fixes (2026-12-08; rewritten from the draft's test): a key set takes effect at once (the active keys and the stored new set);
// Defaults asks first and then takes effect at once; the retail set untouched by every action of the page.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsDraftTest, "ACE.Personal.UI.Keybinds.Draft",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsDraftTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	FKeysFile Keys(TEXT("PersonalUIKeybindsDraft.ini"));
	Keys.NewInterfaceActive();
	const FString Retail = FKeysFile::Section(TEXT("Personal.InputBindings.Retail"));
	TestTrue(TEXT("a retail set is stored"), Retail.Len() > 100);
	PersonalUIScale::SetTestStep(100);
	PersonalUISettings::FEnv SettingsEnv;
	FString Answer = TEXT("Cancel");
	TArray<FString> Asked;
	SettingsEnv.Ask = [&Answer, &Asked](const FString& Text, const TArray<FString>& Buttons, TFunction<void(const FString&)> OnAnswer) { Asked.Add(Text); OnAnswer(Answer); };
	PersonalUISettings::SetEnvForTests(&SettingsEnv);
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); PersonalUISettings::SetEnvForTests(nullptr); };
	{
		FPageScene S(100);
		const FKey Jump = CommandKey(TEXT("Jump")), Backpack = CommandKey(TEXT("Backpack")), LieDown = CommandKey(TEXT("Lie Down"));
		PersonalUIKeybinds::SetDraft(Jump, 1, FInputChord(EKeys::P));
		TestTrue(TEXT("in effect at once"), ACEInputBindings::Get(Jump, 1) == FInputChord(EKeys::P));
		FKeySet Stored;
		TestTrue(TEXT("the new set stored"), PersonalNewInterfaceKeys::Load(ESet::NewInterface, Stored) && Stored.Bindings.FindRef(Jump)[1].Chord == FInputChord(EKeys::P));
		TestTrue(TEXT("the lock is back on after the change"), ACEInputBindings::IsEditing());
		TestEqual(TEXT("the footer: Defaults alone"), S.Page->GetButtonLabels().Last(), FString(TEXT("Defaults")));
		TestFalse(TEXT("no Apply, no Reset"), S.Page->GetButton(TEXT("Apply")).IsValid() || S.Page->GetButton(TEXT("Reset")).IsValid());
		// Defaults asks first; Cancel changes nothing.
		S.Page->GetButton(TEXT("Defaults"))->Click();
		S.Tick();
		TestEqual(TEXT("Defaults asks"), Asked.Num() ? Asked.Last() : FString(), FString(PersonalUISettings::DefaultsQuestion));
		TestTrue(TEXT("Cancel: Jump keeps P"), ACEInputBindings::Get(Jump, 1) == FInputChord(EKeys::P));
		Answer = TEXT("Defaults");
		const int32 Builds = S.Page->GetBuildCount();
		S.Page->GetButton(TEXT("Defaults"))->Click();
		S.Tick();
		TestEqual(TEXT("Defaults builds nothing"), S.Page->GetBuildCount(), Builds);
		TestTrue(TEXT("Defaults: Backpack B and F12"), PersonalUIKeybinds::DraftChord(Backpack, 0) == FInputChord(EKeys::B) && PersonalUIKeybinds::DraftChord(Backpack, 1) == FInputChord(EKeys::F12));
		// 2026-11-30 (gvbz, audit): the other sections have no command, so no default key; the page commands start empty.
		TestTrue(TEXT("Defaults: no section command but Backpack"), CommandKey(TEXT("Community")).GetFName().IsNone() && CommandKey(TEXT("Spells")).GetFName().IsNone()
			&& CommandKey(TEXT("Character")).GetFName().IsNone() && CommandKey(TEXT("World")).GetFName().IsNone() && CommandKey(TEXT("Settings")).GetFName().IsNone());
		TestFalse(TEXT("Defaults: a page command starts empty"), PersonalUIKeybinds::DraftChord(CommandKey(TEXT("Community: Fellowship")), 0).Key.IsValid());
		TestFalse(TEXT("Defaults: Lie Down without B"), PersonalUIKeybinds::DraftChord(LieDown, 0) == FInputChord(EKeys::B));
		TestFalse(TEXT("Defaults: in effect at once (Jump without P, retail's default)"), ACEInputBindings::Get(Jump, 1) == FInputChord(EKeys::P));
		bool bRemovedBound = false;
		for (const TPair<FKey, TArray<PersonalNewInterfaceKeys::FKeySet::FSlot>>& Pair : PersonalUIKeybinds::Draft().Bindings)
		{
			for (const auto& Slot : Pair.Value)
			{
				bRemovedBound |= PersonalUIKeybinds::IsRemoved(Pair.Key) && Slot.Chord.Key.IsValid();
			}
		}
		TestFalse(TEXT("Defaults: no removed command bound"), bRemovedBound);
	}
	TestFalse(TEXT("the page gone: the lock is off"), PersonalUIKeybinds::IsLocked() || ACEInputBindings::IsEditing());
	TestEqual(TEXT("the retail set untouched by a key, Defaults and a file"), FKeysFile::Section(TEXT("Personal.InputBindings.Retail")), Retail);
	return true;
}

// Key files: the own folder and form; a retail key file refused.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsFilesTest, "ACE.Personal.UI.Keybinds.Files",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsFilesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	FKeysFile Keys(TEXT("PersonalUIKeybindsFiles.ini"));
	Keys.NewInterfaceActive();
	const FString Retail = FKeysFile::Section(TEXT("Personal.InputBindings.Retail"));
	const FKey Jump = CommandKey(TEXT("Jump"));
	PersonalUIKeybinds::AcquireLock();
	ON_SCOPE_EXIT { PersonalUIKeybinds::ReleaseLock(); };
	PersonalUIKeybinds::SetDraft(Jump, 1, FInputChord(EKeys::P));
	// Save As: the name asked in a field (here answered as typed), the ending added, in the own folder.
	FString Error;
	const FString Path = PersonalUIKeybinds::SavePath(TEXT("mine"));
	TestTrue(TEXT("the path: the own folder, .nikeys"), Path.StartsWith(PersonalUIKeybinds::KeyFileFolder()) && Path.EndsWith(TEXT("mine.nikeys")));
	TestTrue(TEXT("saved"), PersonalUIKeybinds::SaveFile(Path, Error));
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *Path);
	TestTrue(TEXT("its first line is the own header"), Lines.Num() > 10 && Lines[0] == PersonalUIKeybinds::KeyFileHeader);
	TestFalse(TEXT("no removed command written"), Lines.ContainsByPredicate([](const FString& L) { return L.StartsWith(ACEInputBindings::Action(TEXT("SpellSlot1")).ToString() + TEXT(".")) || L.StartsWith(ACEInputBindings::SpellSlot(0).ToString() + TEXT(".")); }));
	TestTrue(TEXT("Shortcut 1 written (back for the auxiliary bar)"), Lines.ContainsByPredicate([](const FString& L) { return L.StartsWith(ACEInputBindings::Shortcut(0).ToString() + TEXT(".")); }));
	TestEqual(TEXT("the page shows the file's name"), PersonalUIKeybinds::FileName(), FString(TEXT("mine.nikeys")));
	// Load: in effect at once (UI fixes).
	PersonalUIKeybinds::SetDraft(Jump, 1, FInputChord(EKeys::O));
	TestFalse(TEXT("Jump Key 2 changed to O"), PersonalUIKeybinds::DraftChord(Jump, 1) == FInputChord(EKeys::P));
	TestTrue(TEXT("loaded"), PersonalUIKeybinds::LoadFile(Path, Error));
	TestTrue(TEXT("the file's keys on the page"), PersonalUIKeybinds::DraftChord(Jump, 1) == FInputChord(EKeys::P));
	TestTrue(TEXT("UI fixes: the file's keys in effect at once"), ACEInputBindings::Get(Jump, 1) == FInputChord(EKeys::P));
	// A retail key file is refused, with the line saying why; the draft stays.
	const FString RetailPath = PersonalUIKeybinds::KeyFileFolder() / TEXT("acclient.keymap");
	FFileHelper::SaveStringToFile(TEXT("{\r\n  Version 1\r\n  Movement\r\n  {\r\n  }\r\n}\r\n"), *RetailPath);
	Error.Reset();
	TestFalse(TEXT("a retail key file is refused"), PersonalUIKeybinds::LoadFile(RetailPath, Error));
	TestTrue(TEXT("the line says why: ") + Error, Error.Contains(TEXT("is a retail key file")));
	TestTrue(TEXT("the keys as they were"), PersonalUIKeybinds::DraftChord(Jump, 1) == FInputChord(EKeys::P));
	// Through the page's Load File... (the question answered Load, the first file in the folder: acclient.keymap, sorted first).
	Keys.Notices.Reset();
	Keys.Answer = TEXT("Load");
	PersonalUIKeybinds::AskLoad();
	TestTrue(TEXT("Load File... with the retail file: the notice says why"), Keys.Notices.Num() == 1 && Keys.Notices[0].Contains(TEXT("is a retail key file")));
	TestEqual(TEXT("the files listed: both in the own folder"), PersonalUIKeybinds::KeyFiles().Num(), 2);
	TestEqual(TEXT("the retail set untouched by files"), FKeysFile::Section(TEXT("Personal.InputBindings.Retail")), Retail);
	return true;
}

// The lock: while the page exists (pinned too) a game key and a world click do nothing; another page or closing ends it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsLockTest, "ACE.Personal.UI.Keybinds.Lock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsLockTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	FKeysFile Keys(TEXT("PersonalUIKeybindsLock.ini"));
	Keys.NewInterfaceActive();
	const FString SavePath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIMenu/KeybindsLock.json");
	IFileManager::Get().Delete(*SavePath, false, true, true);
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIWindows::SetSavePathForTests(SavePath);
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.SetScreen(FIntPoint(1600, 1000), 100);
	ON_SCOPE_EXIT
	{
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::CloseAll();
		PersonalUIWindows::SetSavePathForTests(FString());
		PersonalUIScale::SetTestStep(0);
	};
	const FInputChord W(EKeys::W);
	const FKey Forward = EKeys::W;
	auto KeyWorks = [&] { return ACEInputBindings::Matches(Forward, W); };
	auto ClickWorks = [] { bool bForward = false; return PersonalUIMouseLook::LeftPress(nullptr, true, false, false, bForward); };
	TestTrue(TEXT("before: W moves forward"), KeyWorks());
	TestTrue(TEXT("before: a click in the world goes through"), ClickWorks());
	const int32 Settings = PersonalUIMenu::FindSection(TEXT("Settings"));
	const FString Id = PersonalUIMenu::OpenNew(Settings, int32(EPersonalUISettingsPage::Keybinds), FString(), TEXT("test"));
	TestTrue(TEXT("Keybinds shown: locked"), PersonalUIKeybinds::IsLocked());
	TestFalse(TEXT("Keybinds shown: W does nothing"), KeyWorks());
	TestFalse(TEXT("Keybinds shown: a click in the world does nothing"), ClickWorks());
	PersonalUIMenu::SetPinned(Id, true);
	TestFalse(TEXT("pinned on Keybinds: W still does nothing"), KeyWorks());
	TestFalse(TEXT("pinned on Keybinds: a click still does nothing"), ClickWorks());
	PersonalUIMenu::SetPinned(Id, false);
	PersonalUIMenu::Show(Id, Settings, int32(EPersonalUISettingsPage::GamePlay), TEXT("test"));
	TestFalse(TEXT("another page: unlocked"), PersonalUIKeybinds::IsLocked());
	TestTrue(TEXT("another page: W works"), KeyWorks());
	TestTrue(TEXT("another page: a click works"), ClickWorks());
	PersonalUIMenu::Show(Id, Settings, int32(EPersonalUISettingsPage::Keybinds), TEXT("test"));
	TestFalse(TEXT("Keybinds again: locked"), KeyWorks());
	PersonalUIMenu::Show(Id, PersonalUIMenu::FindSection(TEXT("World")), 0, TEXT("test"));
	TestTrue(TEXT("another section (World): W works"), KeyWorks());
	PersonalUIMenu::Show(Id, Settings, int32(EPersonalUISettingsPage::Keybinds), TEXT("test"));
	TestFalse(TEXT("Keybinds once more: locked"), KeyWorks());
	PersonalUIMenu::Close(Id, TEXT("test"));
	TestTrue(TEXT("closed: W works"), KeyWorks());
	TestTrue(TEXT("closed: a click works"), ClickWorks());
	TestFalse(TEXT("closed: not editing"), ACEInputBindings::IsEditing());
	return true;
}

// The removed commands bind nothing in the new set, so their keys reach nothing; the tab commands open their tabs.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsRemovedTest, "ACE.Personal.UI.Keybinds.Removed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsRemovedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	FKeysFile Keys(TEXT("PersonalUIKeybindsRemoved.ini"));
	// Retail's own set: 1 uses shortcut 1; in magic mode it is spell 1.
	TestTrue(TEXT("retail: 1 is Shortcut 1"), ACEInputBindings::Matches(ACEInputBindings::Shortcut(0), FInputChord(EKeys::One)));
	Keys.NewInterfaceActive();
	for (const FKey Removed : PersonalUIKeybinds::RemovedKeys())
	{
		for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
		{
			TestFalse(TEXT("the new set binds nothing on ") + Removed.ToString(), ACEInputBindings::Get(Removed, S).Key.IsValid());
		}
	}
	TestFalse(TEXT("new set: 1 reaches no shortcut"), ACEInputBindings::Matches(ACEInputBindings::Shortcut(0), FInputChord(EKeys::One)));
	ACEInputBindings::SetCombatContext(8);
	TestFalse(TEXT("new set, magic mode: 1 reaches no spell"), ACEInputBindings::Matches(ACEInputBindings::SpellSlot(0), FInputChord(EKeys::One)));
	TestFalse(TEXT("new set, magic mode: End casts nothing"), ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("SpellCast")), FInputChord(EKeys::End)));
	ACEInputBindings::SetCombatContext(1);
	TestFalse(TEXT("new set: F12 opens no retail inventory"), ACEInputBindings::Matches(EKeys::I, FInputChord(EKeys::F12)));
	TestTrue(TEXT("new set: F12 is Backpack's"), ACEInputBindings::Matches(PersonalNewInterfaceKeys::ActionKey(TEXT("Backpack")), FInputChord(EKeys::F12)));
	// A swap back to the stored new set drops removed keys even if a file put one there.
	FKeySet Dirty = PersonalNewInterfaceKeys::ReadActive();
	Dirty.Bindings.FindOrAdd(ACEInputBindings::Shortcut(0)).SetNum(ACEInputBindings::BindingSlots);
	Dirty.Bindings[ACEInputBindings::Shortcut(0)][0].Chord = FInputChord(EKeys::One);
	PersonalNewInterfaceKeys::Save(ESet::NewInterface, Dirty);
	PersonalNewInterfaceKeys::Swap(ESet::Retail);
	TestTrue(TEXT("retail again: 1 is Shortcut 1"), ACEInputBindings::Matches(ACEInputBindings::Shortcut(0), FInputChord(EKeys::One)));
	PersonalNewInterfaceKeys::Save(ESet::NewInterface, Dirty);
	PersonalNewInterfaceKeys::Swap(ESet::NewInterface);
	TestFalse(TEXT("new set again: 1 still reaches no shortcut"), ACEInputBindings::Matches(ACEInputBindings::Shortcut(0), FInputChord(EKeys::One)));
	// A page command bound to a key opens the window on its page; the same again closes it (as the section keys).
	const FString SavePath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIMenu/KeybindsTabs.json");
	IFileManager::Get().Delete(*SavePath, false, true, true);
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIWindows::SetSavePathForTests(SavePath);
	PersonalUIScale::SetTestStep(100);
	PersonalUIBackpack::SetEmptyPagesForTests(true);
	PersonalUIWindows::Desk().SetScreen(FIntPoint(1600, 1000), 100);
	ON_SCOPE_EXIT
	{
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::CloseAll();
		PersonalUIWindows::SetSavePathForTests(FString());
		PersonalUIBackpack::SetEmptyPagesForTests(false);
		PersonalUIScale::SetTestStep(0);
	};
	const PersonalUIKeybinds::FTabCommand* Atlas = PersonalUIKeybinds::TabCommands().FindByPredicate([](const PersonalUIKeybinds::FTabCommand& T) { return T.Label == TEXT("World: Atlas"); });
	if (TestTrue(TEXT("World: Atlas has a command"), Atlas != nullptr))
	{
		TestTrue(TEXT("its own key id"), Atlas->Key == PersonalUIKeybinds::PageActionKey(TEXT("World"), TEXT("Atlas")));
		PersonalUIKeybinds::RunTabCommand(*Atlas, TEXT("test"));
		const FString Front = PersonalUIMenu::FrontWindow();
		TestTrue(TEXT("World: Atlas's command opens the window on Atlas"), PersonalUIMenu::SectionOf(Front) == Atlas->Section && PersonalUIMenu::PageOf(Front) == Atlas->Page);
		PersonalUIKeybinds::RunTabCommand(*Atlas, TEXT("test"));
		TestFalse(TEXT("the same again closes it"), PersonalUIMenu::IsOpen(Front));
	}
	return true;
}

// Interface v179 fixes: a retail Shortcut key (QuickslotContext) beside a Shortcut Menu slot's key is cleared when a set is applied
// (his Quickslot command would win the key); nothing else changes. On a made set, and on a copy of gvbz's own set (read only).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsShortcutClashesTest, "ACE.Personal.UI.Keybinds.ShortcutClashes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsShortcutClashesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	using namespace PersonalNewInterfaceKeys;
	using FSlot = PersonalNewInterfaceKeys::FKeySet::FSlot;
	auto SlotOf = [](const FKeySet& Set, FKey Key, int32 S) { const TArray<FSlot>* Slots = Set.Bindings.Find(Key); return Slots && Slots->IsValidIndex(S) ? (*Slots)[S].Chord : FInputChord(); };
	auto Put = [](FKeySet& Set, FKey Key, int32 S, const FInputChord& Chord) { TArray<FSlot>& Slots = Set.Bindings.FindOrAdd(Key); Slots.SetNum(ACEInputBindings::BindingSlots); Slots[S] = {Chord, {}}; };
	const FInputChord One(EKeys::One), Free(EKeys::F9, true, true, false, false);
	const FKey Shortcut1 = ACEInputBindings::Shortcut(0), Shortcut2 = ACEInputBindings::Shortcut(1), Slot1 = PersonalUIShortcutBars::SlotCommand(0);
	{
		FKeysFile Keys(TEXT("PersonalUIKeybindsClashes.ini"));
		Keys.NewInterfaceActive();
		GConfig->SetInt(TEXT("Personal.NewInterface"), TEXT("KeySetVersion"), PersonalUIKeybinds::KeySetVersion, GGameUserSettingsIni);
		FKeySet Set = ReadActive();
		TestTrue(TEXT("the new set: Shortcut Menu slot 1 is on 1"), SlotOf(Set, Slot1, 0) == One);
		Put(Set, Shortcut1, 0, One);
		Put(Set, Shortcut2, 1, Free);
		// On the set: Shortcut 1's 1 goes, Shortcut 2's free key stays, nothing else changes.
		FKeySet Cleared = Set;
		TArray<FString> Lines;
		TestEqual(TEXT("one key cleared"), PersonalUIKeybinds::ClearShortcutClashes(Cleared, &Lines), 1);
		AddInfo(TEXT("made set: ") + FString::Join(Lines, TEXT("; ")));
		FKeySet Expected = Set;
		Put(Expected, Shortcut1, 0, FInputChord());
		TestTrue(TEXT("Shortcut 1 loses 1, Shortcut 2 keeps its free key, slot 1 keeps 1, the rest is as it was"), Cleared == Expected);
		FKeySet Again = Cleared;
		TestEqual(TEXT("a second pass clears nothing"), PersonalUIKeybinds::ClearShortcutClashes(Again), 0);
		// At a start, the active new set (already at the current key set version).
		ApplyActive(Set);
		TestTrue(TEXT("before: 1 reaches Shortcut 1 (his Quickslot command wins)"), ACEInputBindings::Matches(Shortcut1, One));
		const TArray<FString> Start = PersonalUIKeybinds::UpgradeAtStart();
		TestFalse(TEXT("start: 1 no longer reaches Shortcut 1"), ACEInputBindings::Matches(Shortcut1, One));
		TestTrue(TEXT("start: Shortcut 2 keeps its key"), ACEInputBindings::Matches(Shortcut2, Free));
		TestTrue(TEXT("start: slot 1 keeps 1"), ACEInputBindings::Get(Slot1, 0) == One);
		TestTrue(TEXT("start: the cleared key is reported"), Start.Num() == 1 && Start[0].Contains(TEXT("Shortcut 1")));
		FKeySet Stored;
		TestTrue(TEXT("start: the stored new set is the cleared one"), Load(ESet::NewInterface, Stored) && SlotOf(Stored, Shortcut1, 0) == FInputChord());
		// At a start with the retail set active: the stored new set.
		Swap(ESet::Retail);
		Save(ESet::NewInterface, Set);
		PersonalUIKeybinds::UpgradeAtStart();
		TestTrue(TEXT("retail active at a start: the stored new set is cleared"), Load(ESet::NewInterface, Stored) && SlotOf(Stored, Shortcut1, 0) == FInputChord()
			&& SlotOf(Stored, Shortcut2, 1) == Free);
		TestTrue(TEXT("and the retail set keeps its Shortcut 1 on 1"), ACEInputBindings::Matches(Shortcut1, One));
		// A swap to the new set.
		Save(ESet::NewInterface, Set);
		Swap(ESet::NewInterface);
		TestFalse(TEXT("swap: 1 does not reach Shortcut 1"), ACEInputBindings::Matches(Shortcut1, One));
		TestTrue(TEXT("swap: Shortcut 2 keeps its key"), ACEInputBindings::Matches(Shortcut2, Free));
		// Defaults: the default set has no retail Shortcut key beside a slot.
		FKeySet Defaults = PersonalUIKeybinds::DefaultSet();
		TestEqual(TEXT("the default set has no such key"), PersonalUIKeybinds::ClearShortcutClashes(Defaults), 0);
		PersonalUIKeybinds::Defaults(TEXT("test"));
		TestFalse(TEXT("Defaults: 1 does not reach Shortcut 1"), ACEInputBindings::Matches(Shortcut1, One));
	}
	// gvbz's own set (read only, a copy in memory): what the clearing would do to it.
	const FString Own = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("VRWindowsArchive/Windows/ACUnreal/Saved/Config/Windows/GameUserSettings.ini"));
	if (!IFileManager::Get().FileExists(*Own))
	{
		AddInfo(TEXT("gvbz's packaged settings are not on this computer: the copy is skipped."));
		return true;
	}
	FKeysFile Keys(TEXT("PersonalUIKeybindsClashesOwn.ini"), Own);
	FString Active;
	GConfig->GetString(TEXT("Personal.NewInterface"), TEXT("ActiveKeySet"), Active, GGameUserSettingsIni);
	FKeySet Set;
	const bool bActive = Active == TEXT("NewInterface");
	if (bActive)
	{
		Set = ReadActive();
	}
	else if (!Load(ESet::NewInterface, Set))
	{
		AddInfo(TEXT("gvbz's settings have no new key set: nothing to clear."));
		return true;
	}
	TArray<FString> Lines;
	const int32 N = PersonalUIKeybinds::ClearShortcutClashes(Set, &Lines);
	AddInfo(FString::Printf(TEXT("gvbz's set (%s): %d cleared%s%s"), bActive ? TEXT("active") : TEXT("stored"), N, N ? TEXT(": ") : TEXT(""), *FString::Join(Lines, TEXT("; "))));
	return true;
}

// Run 2's one-time change on a set saved before it: on a made set, and on a copy of gvbz's own set when it is on this computer.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsUpgradeTest, "ACE.Personal.UI.Keybinds.Upgrade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsUpgradeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	using FSlot = PersonalNewInterfaceKeys::FKeySet::FSlot;
	auto SlotOf = [](const FKeySet& Set, FKey Key, int32 S) { const TArray<FSlot>* Slots = Set.Bindings.Find(Key); return Slots && Slots->IsValidIndex(S) ? (*Slots)[S].Chord : FInputChord(); };
	// A made set: retail keys, Backpack on B (the first new set before run 2), a page command missing.
	{
		FKeysFile Keys(TEXT("PersonalUIKeybindsUpgrade.ini"));
		FKeySet Old = PersonalNewInterfaceKeys::ReadActive();
		Old.Bindings.Remove(PersonalUIKeybinds::PageActionKey(TEXT("Settings"), TEXT("Chat")));
		Old.Bindings.FindOrAdd(PersonalNewInterfaceKeys::ActionKey(TEXT("Backpack")))[0].Chord = FInputChord(EKeys::B);
		Old.Bindings.FindOrAdd(EKeys::B)[0].Chord = FInputChord();
		TArray<FString> Report;
		FKeySet New = Old;
		PersonalUIKeybinds::Upgrade(New, &Report);
		AddInfo(TEXT("made set: ") + FString::Join(Report, TEXT("; ")));
		TestFalse(TEXT("Shortcut 1 dropped"), SlotOf(New, ACEInputBindings::Shortcut(0), 0).Key.IsValid());
		TestFalse(TEXT("Inventory's F12 dropped"), SlotOf(New, EKeys::I, 0).Key.IsValid());
		TestTrue(TEXT("Settings: Chat added"), New.Bindings.Contains(PersonalUIKeybinds::PageActionKey(TEXT("Settings"), TEXT("Chat"))));
		TestTrue(TEXT("Backpack: B kept, F12 added (free after Inventory)"), SlotOf(New, PersonalNewInterfaceKeys::ActionKey(TEXT("Backpack")), 0) == FInputChord(EKeys::B)
			&& SlotOf(New, PersonalNewInterfaceKeys::ActionKey(TEXT("Backpack")), 1) == FInputChord(EKeys::F12));
		// 2026-11-30 (gvbz, audit): the six section commands are gone; nothing is put on them.
		TestFalse(TEXT("no key on the removed section commands"), SlotOf(New, PersonalNewInterfaceKeys::ActionKey(TEXT("Community")), 0).Key.IsValid()
			|| SlotOf(New, PersonalNewInterfaceKeys::ActionKey(TEXT("Spells")), 0).Key.IsValid()
			|| SlotOf(New, PersonalNewInterfaceKeys::ActionKey(TEXT("Character")), 0).Key.IsValid()
			|| SlotOf(New, PersonalNewInterfaceKeys::ActionKey(TEXT("World")), 0).Key.IsValid());
		TestFalse(TEXT("World panel's F10 dropped (package check, 2026-12-12)"), SlotOf(New, ACEInputBindings::Action(TEXT("World")), 0).Key.IsValid());
		TestTrue(TEXT("the rest as it was (Jump: Space)"), SlotOf(New, EKeys::SpaceBar, 0) == FInputChord(EKeys::SpaceBar));
		FKeySet Again = New;
		TArray<FString> Second;
		PersonalUIKeybinds::Upgrade(Again, &Second);
		TestTrue(TEXT("a second upgrade changes no key"), Again == New);
	}
	// gvbz's own set (read only, a copy in memory).
	const FString Own = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("VRWindowsArchive/Windows/ACUnreal/Saved/Config/Windows/GameUserSettings.ini"));
	if (!IFileManager::Get().FileExists(*Own))
	{
		AddInfo(TEXT("gvbz's packaged settings are not on this computer: the copy is skipped."));
		return true;
	}
	FKeysFile Keys(TEXT("PersonalUIKeybindsUpgradeOwn.ini"), Own);
	FString Active;
	GConfig->GetString(TEXT("Personal.NewInterface"), TEXT("ActiveKeySet"), Active, GGameUserSettingsIni);
	FKeySet Set;
	const bool bStored = Active == TEXT("NewInterface") || PersonalNewInterfaceKeys::Load(ESet::NewInterface, Set);
	if (Active == TEXT("NewInterface"))
	{
		Set = PersonalNewInterfaceKeys::ReadActive();
	}
	if (!bStored)
	{
		AddInfo(TEXT("gvbz's settings have no new key set yet: nothing to change."));
		return true;
	}
	// From the set's own version, as at a start: a set at version 3 or later keeps every key the player put on a slot.
	const int32 Version = GConfig->GetIntOrDefault(TEXT("Personal.NewInterface"), TEXT("KeySetVersion"), 0, GGameUserSettingsIni);
	TArray<FString> Report;
	FKeySet New = Set;
	PersonalUIKeybinds::Upgrade(New, &Report, Version);
	AddInfo(FString::Printf(TEXT("gvbz's set (%s, version %d): %s"), Active == TEXT("NewInterface") ? TEXT("active") : TEXT("stored"), Version, *FString::Join(Report, TEXT("; "))));
	int32 Kept = 0, Changed = 0;
	for (const TPair<FKey, TArray<FSlot>>& Pair : Set.Bindings)
	{
		for (int32 S = 0; S < Pair.Value.Num(); ++S)
		{
			const bool bSame = SlotOf(New, Pair.Key, S) == Pair.Value[S].Chord;
			if (PersonalUIKeybinds::IsRemoved(Pair.Key))
			{
				TestFalse(TEXT("gvbz's set: removed command dropped: ") + Pair.Key.ToString(), SlotOf(New, Pair.Key, S).Key.IsValid());
			}
			else if (Version >= 3 && (PersonalUIShortcutBars::AuxCommandIndex(Pair.Key) != INDEX_NONE || PersonalUIShortcutBars::PlaceOfCommand(Pair.Key) != INDEX_NONE))
			{
				TestTrue(TEXT("gvbz's set: his Shortcut key kept: ") + Pair.Key.ToString(), bSame);
			}
			else if (PersonalUIShortcutBars::AuxCommandIndex(Pair.Key) != INDEX_NONE)
			{
				// The Shortcut Bars (version 3): Shortcut 1 to 16 come back with no key.
				TestFalse(TEXT("gvbz's set: Shortcut command without a key: ") + Pair.Key.ToString(), SlotOf(New, Pair.Key, S).Key.IsValid());
			}
			else if (PersonalUIShortcutBars::PlaceOfCommand(Pair.Key) != INDEX_NONE)
			{
				// The bars' slots: a default only where the key is free in its context (the rest of his keys stay, checked above and below).
				TestTrue(TEXT("gvbz's set: a slot's key is its default or none: ") + Pair.Key.ToString(), !SlotOf(New, Pair.Key, S).Key.IsValid()
					|| SlotOf(New, Pair.Key, S) == PersonalUIShortcuts::DefaultChord(PersonalUIShortcutBars::PlaceOfCommand(Pair.Key)));
			}
			else if (Pair.Key == ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand))
			{
				// Automation build 4 (version 5): Find Target gets Ctrl+F where it had no key and Ctrl+F is free.
				TestTrue(TEXT("gvbz's set: Find Target's key is his or Ctrl+F"), bSame || SlotOf(New, Pair.Key, S) == FInputChord(EKeys::F, false, true, false, false));
			}
			else if (Pair.Key == ACEInputBindings::Action(PersonalUIHide::KeyCommand))
			{
				// Hide UI fixes (version 6): Hide UI gets Alt+X where it had no key and Alt+X is free.
				TestTrue(TEXT("gvbz's set: Hide UI's key is his or Alt+X"), bSame || SlotOf(New, Pair.Key, S) == PersonalUIKeybinds::HideUIChord());
			}
			else if (PersonalUIKeybinds::V179Commands().Contains(Pair.Key))
			{
				// Interface on v179 (version 7): a command of v168 or v174 gets the default set's key where it had none and the key is free.
				const FKeySet Defaults = PersonalUIKeybinds::DefaultSet();
				TestTrue(TEXT("gvbz's set: a v179 command's key is his or its default: ") + Pair.Key.ToString(), bSame || SlotOf(New, Pair.Key, S) == SlotOf(Defaults, Pair.Key, S));
			}
			else if (!PersonalUIKeybinds::TabCommands().ContainsByPredicate([&Pair](const PersonalUIKeybinds::FTabCommand& T) { return T.Key == Pair.Key; }))
			{
				TestTrue(TEXT("gvbz's set: his key kept: ") + Pair.Key.ToString(), bSame);
			}
			(bSame ? Kept : Changed) += 1;
		}
	}
	AddInfo(FString::Printf(TEXT("gvbz's set: %d slots kept, %d changed"), Kept, Changed));
	return true;
}
// Hide UI fixes (2026-12-08): one hide command in the new interface. Hide UI has Alt+X in the new set's defaults and gets it once in a set
// from before (version 5 to 6) where Alt+X is free; his Show / Hide Interface is a removed command there (no row, no key, Alt+Z does
// nothing, not even Strafe left's Z) and is as it was in his set; Alt+X does not also move backward (X).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHideOneCommandTest, "ACE.Personal.UI.Hide.OneCommand",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHideOneCommandTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	using FSlot = PersonalNewInterfaceKeys::FKeySet::FSlot;
	const FKey Hide = ACEInputBindings::Action(PersonalUIHide::KeyCommand);
	const FKey Toggle = ACEInputBindings::Action(TEXT("ToggleInterface"));
	const FKey Compass = PersonalNewInterfaceKeys::ActionKey(TEXT("Compass"));
	const FInputChord AltX(EKeys::X, false, false, true, false), AltZ(EKeys::Z, false, false, true, false);
	auto SlotOf = [](const FKeySet& Set, FKey Key, int32 S) { const TArray<FSlot>* Slots = Set.Bindings.Find(Key); return Slots && Slots->IsValidIndex(S) ? (*Slots)[S].Chord : FInputChord(); };
	auto AnyKey = [&SlotOf](const FKeySet& Set, FKey Key) { bool bAny = false; for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S) { bAny |= SlotOf(Set, Key, S).Key.IsValid(); } return bAny; };
	auto Blocks = [&AltZ](const FKeySet& Set) { return Set.Blocked.ContainsByPredicate([&AltZ](const ACEInputBindings::FBlockedBinding& B) { return B.Context == 0 && B.Chord == AltZ; }); };
	auto SetSlot = [](FKeySet& Set, FKey Key, int32 S, const FInputChord& Chord) { TArray<FSlot>& Slots = Set.Bindings.FindOrAdd(Key); Slots.SetNum(ACEInputBindings::BindingSlots); Slots[S] = {Chord, {}}; };

	// The new set's defaults.
	const FKeySet Defaults = PersonalUIKeybinds::DefaultSet();
	TestTrue(TEXT("defaults: Hide UI has Alt+X (Key 1)"), SlotOf(Defaults, Hide, 0) == AltX && PersonalUIKeybinds::HideUIChord() == AltX);
	TestTrue(TEXT("defaults: Move backward keeps X"), SlotOf(Defaults, EKeys::S, 0) == FInputChord(EKeys::X) || SlotOf(Defaults, EKeys::S, 1) == FInputChord(EKeys::X));
	AddInfo(FString::Printf(TEXT("Move backward's keys: %s, %s"), *PersonalUIKeybinds::KeyText(SlotOf(Defaults, EKeys::S, 0)), *PersonalUIKeybinds::KeyText(SlotOf(Defaults, EKeys::S, 1))));
	TestTrue(TEXT("his Show / Hide Interface is a removed command in the new set"), PersonalUIKeybinds::IsRemoved(Toggle));
	TestFalse(TEXT("defaults: no key on his Show / Hide Interface"), AnyKey(Defaults, Toggle));
	TestTrue(TEXT("defaults: Alt+Z blocked (it does nothing)"), Blocks(Defaults));
	TestTrue(TEXT("the Keybinds page: no row for his Show / Hide Interface"), PersonalUIKeybinds::FindCommand(Toggle) == nullptr);
	const PersonalUIKeybinds::FCommand* Row = PersonalUIKeybinds::FindCommand(Hide);
	TestTrue(TEXT("the Keybinds page: Hide UI in the group UI"), Row && FString(PersonalUIKeybinds::Groups()[Row->Group]) == TEXT("UI"));
	// His set: his command with Alt+Z, as it was.
	const ACEInputBindings::FAction* His = ACEInputBindings::Actions().FindByPredicate([&Toggle](const ACEInputBindings::FAction& A) { return A.Key == Toggle; });
	TestTrue(TEXT("his set: Show / Hide Interface with Alt+Z"), His && His->DefaultBindings.Num() > 0 && His->DefaultBindings[0] == AltZ);

	// Version 5 to 6, Alt+X free: Alt+X added once, his Alt+Z dropped and blocked; a set at 6 changes nothing again.
	FKeySet Old = Defaults;
	SetSlot(Old, Hide, 0, FInputChord());
	SetSlot(Old, Toggle, 0, AltZ);
	Old.Blocked.Reset();
	TArray<FString> Report;
	PersonalUIKeybinds::Upgrade(Old, &Report, 5);
	AddInfo(TEXT("version 5 to 6: ") + FString::Join(Report, TEXT("; ")));
	TestTrue(TEXT("version 5 to 6, Alt+X free: added on Hide UI"), SlotOf(Old, Hide, 0) == AltX && Report.Contains(TEXT("added Alt+X on Hide UI (Key 1)")));
	TestFalse(TEXT("version 5 to 6: his Alt+Z dropped"), AnyKey(Old, Toggle));
	TestTrue(TEXT("version 5 to 6: Alt+Z blocked"), Blocks(Old) && Report.Contains(TEXT("blocked Alt+Z (Show / Hide Interface removed)")));
	FKeySet Again = Old;
	PersonalUIKeybinds::Upgrade(Again, nullptr, 6);
	TestTrue(TEXT("a set at version 6: nothing changes again"), Again == Old);
	FKeySet Cleared = Old;
	SetSlot(Cleared, Hide, 0, FInputChord());
	PersonalUIKeybinds::Upgrade(Cleared, nullptr, 6);
	TestFalse(TEXT("a set at version 6: a key the player cleared stays cleared"), AnyKey(Cleared, Hide));

	// Version 5 to 6, Alt+X taken (and Alt+Z taken): nothing added, the other command keeps its key, no block.
	FKeySet Taken = Defaults;
	SetSlot(Taken, Hide, 0, FInputChord());
	SetSlot(Taken, Compass, 0, AltX);
	SetSlot(Taken, Compass, 1, AltZ);
	Taken.Blocked.Reset();
	TArray<FString> TakenReport;
	PersonalUIKeybinds::Upgrade(Taken, &TakenReport, 5);
	TestFalse(TEXT("version 5 to 6, Alt+X taken: nothing added on Hide UI"), AnyKey(Taken, Hide));
	TestTrue(TEXT("version 5 to 6, Alt+X taken: the report says so"), TakenReport.Contains(TEXT("not added Alt+X on Hide UI (the key is taken)")));
	TestTrue(TEXT("version 5 to 6, Alt+X taken: Compass keeps Alt+X and Alt+Z"), SlotOf(Taken, Compass, 0) == AltX && SlotOf(Taken, Compass, 1) == AltZ);
	TestFalse(TEXT("version 5 to 6, Alt+Z taken: no block"), Blocks(Taken));

	// In play: his set, then the new set (made at the first switch from his keys), then the defaults applied.
	FKeysFile Keys(TEXT("PersonalUIHideOneCommand.ini"));
	TestTrue(TEXT("his set: Alt+Z is his Show / Hide Interface"), ACEInputBindings::Matches(Toggle, AltZ));
	TestFalse(TEXT("his set: Alt+X is not Hide UI's"), ACEInputBindings::Matches(Hide, AltX));
	TestFalse(TEXT("his set: Alt+Z does not strafe left"), ACEInputBindings::Matches(EKeys::Q, AltZ));
	Keys.NewInterfaceActive();
	auto CheckPlay = [&](const TCHAR* Where)
	{
		TestTrue(FString::Printf(TEXT("%s: Alt+X is Hide UI's"), Where), ACEInputBindings::Matches(Hide, AltX));
		TestFalse(FString::Printf(TEXT("%s: Alt+X does not move backward"), Where), ACEInputBindings::Matches(EKeys::S, AltX));
		TestTrue(FString::Printf(TEXT("%s: X still moves backward"), Where), ACEInputBindings::Matches(EKeys::S, FInputChord(EKeys::X)));
		TestFalse(FString::Printf(TEXT("%s: Alt+Z reaches no Show / Hide Interface"), Where), ACEInputBindings::Matches(Toggle, AltZ));
		TestFalse(FString::Printf(TEXT("%s: Alt+Z does not strafe left"), Where), ACEInputBindings::Matches(EKeys::Q, AltZ));
		TestTrue(FString::Printf(TEXT("%s: Z still strafes left"), Where), ACEInputBindings::Matches(EKeys::Q, FInputChord(EKeys::Z)));
		bool bAnyAltZ = false;
		for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
		{
			bAnyAltZ |= ACEInputBindings::Matches(A.Key, AltZ);
		}
		TestFalse(FString::Printf(TEXT("%s: Alt+Z reaches no command"), Where), bAnyAltZ);
	};
	CheckPlay(TEXT("the first new set"));
	PersonalNewInterfaceKeys::ApplyActive(PersonalUIKeybinds::DefaultSet());
	CheckPlay(TEXT("the defaults"));
	// A key put on Alt+Z later takes the block away (the page's rule, as ACEInputBindings::Set).
	PersonalUIKeybinds::ResetForTests();
	PersonalUIKeybinds::SetDraft(Compass, 0, AltZ);
	TestFalse(TEXT("Alt+Z put on Compass: the block goes"), Blocks(PersonalUIKeybinds::Draft()));
	// Back to his set: his command and his key as they were.
	PersonalNewInterfaceKeys::Swap(ESet::Retail);
	TestTrue(TEXT("his set again: Alt+Z is his Show / Hide Interface"), ACEInputBindings::Matches(Toggle, AltZ));
	TestFalse(TEXT("his set again: Alt+X is not Hide UI's"), ACEInputBindings::Matches(Hide, AltX));
	return true;
}
// Interface on v179 (2026-12-10): the commands Thwargle's v168 and v174 gave retail's default keys. The new set's defaults have them
// where the interface's keys did not win (Chat window 1 to 4 lose Alt+1 to Alt+4 to the Shortcut Menu's fourth row); a set from
// version 6 gets them once, each where the key is free in its context and only on a command with no key; Begin chat keeps its keys.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsVersion7Test, "ACE.Personal.UI.Keybinds.Version7",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsVersion7Test::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	using FSlot = PersonalNewInterfaceKeys::FKeySet::FSlot;
	using ACEInputBindings::Action;
	auto SlotOf = [](const FKeySet& Set, FKey Key, int32 S) { const TArray<FSlot>* Slots = Set.Bindings.Find(Key); return Slots && Slots->IsValidIndex(S) ? (*Slots)[S].Chord : FInputChord(); };
	auto AnyKey = [&SlotOf](const FKeySet& Set, FKey Key) { bool bAny = false; for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S) { bAny |= SlotOf(Set, Key, S).Key.IsValid(); } return bAny; };
	auto SetSlot = [](FKeySet& Set, FKey Key, int32 S, const FInputChord& Chord) { TArray<FSlot>& Slots = Set.Bindings.FindOrAdd(Key); Slots.SetNum(ACEInputBindings::BindingSlots); Slots[S] = {Chord, {}}; };
	const FKey Previous = Action(TEXT("SelectionPreviousSelection")), Closest = Action(TEXT("SelectionClosestPlayer")), Help = Action(TEXT("ToggleHelp"));
	const FKey Plugins = Action(TEXT("TogglePluginManager")), Hold = Action(TEXT("CameraActivateAlternateMode")), Classic = Action(TEXT("ToggleClassicRendering"));
	const FKey Chat = Action(TEXT("Chat")), Compass = PersonalNewInterfaceKeys::ActionKey(TEXT("Compass"));
	const FInputChord AltV(EKeys::V, false, false, true, false), Slash(EKeys::Slash), Enter(EKeys::Enter);
	struct FRotate { const TCHAR* Id; FKey Key; };
	const FRotate Rotates[] = {{TEXT("Alternate.CameraRotateLeft"), EKeys::Left}, {TEXT("Alternate.CameraRotateRight"), EKeys::Right},
		{TEXT("Alternate.CameraRotateUp"), EKeys::Up}, {TEXT("Alternate.CameraRotateDown"), EKeys::Down}};
	TestEqual(TEXT("the key set's version"), PersonalUIKeybinds::KeySetVersion, 8);
	TestEqual(TEXT("fourteen commands"), PersonalUIKeybinds::V179Commands().Num(), 14);

	// The new set's defaults.
	const FKeySet Defaults = PersonalUIKeybinds::DefaultSet();
	TestTrue(TEXT("defaults: Previous selection P"), SlotOf(Defaults, Previous, 0) == FInputChord(EKeys::P));
	TestTrue(TEXT("defaults: Closest player /"), SlotOf(Defaults, Closest, 0) == Slash);
	TestTrue(TEXT("defaults: Begin chat Enter only"), SlotOf(Defaults, Chat, 0) == Enter && !SlotOf(Defaults, Chat, 1).Key.IsValid());
	TestTrue(TEXT("defaults: Help F1"), SlotOf(Defaults, Help, 0) == FInputChord(EKeys::F1));
	TestTrue(TEXT("defaults: Plugin Manager Ctrl+Shift+F1"), SlotOf(Defaults, Plugins, 0) == FInputChord(EKeys::F1, true, true, false, false));
	TestTrue(TEXT("defaults: Hold alternate camera Num / and F2"), SlotOf(Defaults, Hold, 0) == FInputChord(EKeys::Divide) && SlotOf(Defaults, Hold, 1) == FInputChord(EKeys::F2));
	for (const FRotate& R : Rotates)
	{
		TestTrue(FString::Printf(TEXT("defaults: %s on its arrow key"), R.Id), SlotOf(Defaults, Action(R.Id), 0) == FInputChord(R.Key));
	}
	TestTrue(TEXT("defaults: Toggle classic rendering Alt+V"), SlotOf(Defaults, Classic, 0) == AltV);
	for (int32 I = 1; I <= 4; ++I)
	{
		const FKey Window = Action(*FString::Printf(TEXT("ToggleFloatingChatWindow%d"), I));
		TestFalse(FString::Printf(TEXT("defaults: Chat window %d has no key (the Shortcut Menu's Alt+%d wins)"), I, I), AnyKey(Defaults, Window));
		TestTrue(FString::Printf(TEXT("defaults: the fourth row's slot %d has Alt+%d"), I, I),
			SlotOf(Defaults, PersonalUIShortcutBars::SlotCommand(3 * PersonalUIShortcuts::Columns + I - 1), 0)
				== FInputChord(I == 1 ? EKeys::One : I == 2 ? EKeys::Two : I == 3 ? EKeys::Three : EKeys::Four, false, false, true, false));
	}

	// A set from version 6: no keys on the fourteen commands, Begin chat with Enter and / (its keys before v168).
	FKeySet Old = Defaults;
	for (const FKey K : PersonalUIKeybinds::V179Commands())
	{
		Old.Bindings.Remove(K);
	}
	SetSlot(Old, Chat, 1, Slash);
	const FKeySet Before = Old;
	TArray<FString> Report;
	PersonalUIKeybinds::Upgrade(Old, &Report, 6);
	AddInfo(TEXT("version 6 to 7: ") + FString::Join(Report, TEXT("; ")));
	TestTrue(TEXT("version 6 to 7: Previous selection gets P"), SlotOf(Old, Previous, 0) == FInputChord(EKeys::P));
	TestTrue(TEXT("version 6 to 7: Help gets F1"), SlotOf(Old, Help, 0) == FInputChord(EKeys::F1));
	TestTrue(TEXT("version 6 to 7: Plugin Manager gets Ctrl+Shift+F1"), SlotOf(Old, Plugins, 0) == FInputChord(EKeys::F1, true, true, false, false));
	TestTrue(TEXT("version 6 to 7: Hold alternate camera gets Num / and F2"), SlotOf(Old, Hold, 0) == FInputChord(EKeys::Divide) && SlotOf(Old, Hold, 1) == FInputChord(EKeys::F2));
	for (const FRotate& R : Rotates)
	{
		TestTrue(FString::Printf(TEXT("version 6 to 7: %s gets its arrow key (free in the alternate camera context)"), R.Id), SlotOf(Old, Action(R.Id), 0) == FInputChord(R.Key));
	}
	TestTrue(TEXT("version 6 to 7: Toggle classic rendering gets Alt+V"), SlotOf(Old, Classic, 0) == AltV && Report.Contains(TEXT("added Alt+V on Toggle classic rendering (Key 1)")));
	TestFalse(TEXT("version 6 to 7: / is taken (Begin chat): Closest player gets none"), AnyKey(Old, Closest));
	TestTrue(TEXT("version 6 to 7: the report says / is taken"), Report.ContainsByPredicate([](const FString& L) { return L.StartsWith(TEXT("not added")) && L.Contains(TEXT("Closest player")) && L.EndsWith(TEXT("(the key is taken)")); }));
	TestTrue(TEXT("version 6 to 7: Begin chat keeps Enter and /"), SlotOf(Old, Chat, 0) == Enter && SlotOf(Old, Chat, 1) == Slash);
	for (int32 I = 1; I <= 4; ++I)
	{
		TestFalse(FString::Printf(TEXT("version 6 to 7: Chat window %d gets none"), I), AnyKey(Old, Action(*FString::Printf(TEXT("ToggleFloatingChatWindow%d"), I))));
	}
	int32 Other = 0;
	for (const TPair<FKey, TArray<FSlot>>& Pair : Before.Bindings)
	{
		for (int32 S = 0; S < Pair.Value.Num(); ++S)
		{
			if (SlotOf(Old, Pair.Key, S) != Pair.Value[S].Chord)
			{
				++Other;
				AddError(FString::Printf(TEXT("version 6 to 7 changed %s slot %d"), *Pair.Key.ToString(), S + 1));
			}
		}
	}
	TestEqual(TEXT("version 6 to 7: nothing else changes"), Other, 0);
	TestTrue(TEXT("version 6 to 7: the blocked keys as they were"), Old.Blocked.Num() == Before.Blocked.Num());
	FKeySet Again = Old;
	PersonalUIKeybinds::Upgrade(Again, nullptr, 7);
	TestTrue(TEXT("a set at version 7: nothing changes again"), Again == Old);

	// A key the player changed stays: Toggle classic rendering on F9 gets no Alt+V.
	FKeySet Changed = Before;
	SetSlot(Changed, Classic, 0, FInputChord(EKeys::F9));
	PersonalUIKeybinds::Upgrade(Changed, nullptr, 6);
	TestTrue(TEXT("a changed key stays (F9, no Alt+V)"), SlotOf(Changed, Classic, 0) == FInputChord(EKeys::F9) && !SlotOf(Changed, Classic, 1).Key.IsValid());

	// The chord taken in the stored set: Compass on Alt+V keeps it, Toggle classic rendering gets none.
	FKeySet Taken = Before;
	SetSlot(Taken, Compass, 0, AltV);
	TArray<FString> TakenReport;
	PersonalUIKeybinds::Upgrade(Taken, &TakenReport, 6);
	TestFalse(TEXT("Alt+V taken: Toggle classic rendering gets none"), AnyKey(Taken, Classic));
	TestTrue(TEXT("Alt+V taken: Compass keeps it"), SlotOf(Taken, Compass, 0) == AltV);
	TestTrue(TEXT("Alt+V taken: the report says so"), TakenReport.Contains(TEXT("not added Alt+V on Toggle classic rendering (the key is taken)")));
	return true;
}


// Stage F side items 2 and 4 (2026-11-29): the row whose cell was clicked is the selected row (the tables' darker grey), while the
// cell waits and after it, until another row is clicked; a key name that does not fit its cell is shortened on the page (Middle Mouse
// Button to Middle Mouse), the saved key unchanged.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsRowsTest, "ACE.Personal.UI.Keybinds.Rows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsRowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FKeysFile Keys(TEXT("PersonalUIKeybindsRows.ini"));
	Keys.NewInterfaceActive();
	ON_SCOPE_EXIT
	{
		PersonalUIKeybinds::CancelCapture();
		PersonalUIKeybinds::SelectCommand(FKey());
		PersonalUIScale::SetTestStep(0);
	};
	// 2026-11-30: the sections' own commands are gone; two page commands stand in for them here.
	const FKey Community = CommandKey(TEXT("Community: Fellowship")), Backpack = CommandKey(TEXT("Backpack")), Spells = CommandKey(TEXT("Spells: Spellbook"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIKeybinds::SelectCommand(FKey());
		FPageScene S(Step);
		TestTrue(At + TEXT("Main Menu"), S.ShowGroup(TEXT("Main Menu")));
		TestFalse(At + TEXT("no row selected at first"), S.Page->GetKeyRow(Community)->IsSelected() || S.Page->GetKeyRow(Backpack)->IsSelected());
		// A click on Community's Key 2 cell (through the widget): its row is selected while it waits.
		TestTrue(At + TEXT("the click is the cell's"), S.ClickCell(Community, 1));
		TestTrue(At + TEXT("the cell waits"), PersonalUIKeybinds::IsCapturing(Community, 1));
		S.Tick();
		TestTrue(At + TEXT("waiting: its row selected"), S.Page->GetKeyRow(Community)->IsSelected() && !S.Page->GetKeyRow(Backpack)->IsSelected());
		Tap(EKeys::Escape);
		S.Tick();
		TestFalse(At + TEXT("Escape ended the wait"), PersonalUIKeybinds::IsCapturing());
		TestTrue(At + TEXT("after the wait: still selected"), S.Page->GetKeyRow(Community)->IsSelected());
		// A click on Backpack's row (its command's name, not a cell) selects it instead.
		const FIntRect Row = RectOf(S.Page->GetKeyRow(Backpack));
		S.Scene.Click(FIntPoint(Row.Min.X + PersonalUISizes::CssPx(40.f, Step), Mid(Row).Y));
		S.Tick();
		TestTrue(At + TEXT("another row clicked: it is the selected one"), S.Page->GetKeyRow(Backpack)->IsSelected() && !S.Page->GetKeyRow(Community)->IsSelected());
		// Spells' Key 2 takes the middle mouse button: retail's name does not fit the cell; the page shows a shorter form.
		TestTrue(At + TEXT("Spells' Key 2 waits"), S.ClickCell(Spells, 1));
		FSlateApplication::Get().ProcessMouseButtonDownEvent(nullptr, FPointerEvent(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>(), EKeys::MiddleMouseButton, 0.f, FModifierKeysState()));
		FSlateApplication::Get().ProcessMouseButtonUpEvent(FPointerEvent(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>(), EKeys::MiddleMouseButton, 0.f, FModifierKeysState()));
		S.Tick();
		S.Tick();
		TestTrue(At + TEXT("the key is the middle mouse button"), PersonalUIKeybinds::DraftChord(Spells, 1) == FInputChord(EKeys::MiddleMouseButton));
		const TSharedPtr<SPersonalUIKeyCell> Cell = S.Page->GetKeyCell(Spells, 1);
		if (TestTrue(At + TEXT("the cell"), Cell.IsValid()))
		{
			TestEqual(At + TEXT("retail's name"), Cell->GetCellText(), FString(TEXT("Middle Mouse Button")));
			const FString Shown = Cell->GetShownText();
			TestEqual(At + TEXT("shown as Middle Mouse"), Shown, FString(TEXT("Middle Mouse")));
			TestTrue(At + TEXT("it fits"), PersonalUIText::DrawnWidthPx(Shown, Cell->GetLabel()->GetFont(), Step) <= SPersonalUIKeyCell::TextRoomPx(RectOf(Cell).Width(), Step));
			TestTrue(At + TEXT("the row of the cell clicked last is the selected one"), S.Page->GetKeyRow(Spells)->IsSelected());
		}
	}
	return true;
}

// UI fixes (2026-12-08, step 3): a click on a row changes only the selection: no revision of the set and nothing built again, the
// band repainted under the row's text and key buttons for sure (the table paints it from a layer below them), and no key label moving
// between two frames. A key set keeps the scroll place and builds nothing either.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsRowClicksTest, "ACE.Personal.UI.Fixes.KeybindsRowClicks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsRowClicksTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FKeysFile Keys(TEXT("PersonalUIKeybindsRowClicks.ini"));
	Keys.NewInterfaceActive();
	ON_SCOPE_EXIT
	{
		PersonalUIKeybinds::CancelCapture();
		PersonalUIKeybinds::SelectCommand(FKey());
		PersonalUIScale::SetTestStep(0);
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUIKeybinds::SelectCommand(FKey());
		FPageScene S(Step);
		int32 Clicks = 0;
		for (const TCHAR* Group : {TEXT("Main Menu"), TEXT("Movement"), TEXT("Combat"), TEXT("UI")})
		{
			TestTrue(At + Group, S.ShowGroup(Group));
			S.Tick();
			const int32 Builds = S.Page->GetBuildCount();
			const int32 Revision = PersonalUIKeybinds::Revision();
			const TArray<PersonalUIKeybinds::FCommand> Commands = PersonalUIKeybinds::CommandsOf(S.Page->GetKeyGroup());
			for (int32 I = 0; I < Commands.Num() && I < 8; ++I)
			{
				// Scrolled between the clicks: the row two rows from the top of the box.
				const TSharedPtr<SKbRowGround> Ground = S.Page->GetKeyRow(Commands[I].Key);
				if (!TestTrue(At + TEXT("the row"), Ground.IsValid()))
				{
					continue;
				}
				const FIntRect Box = RectOf(S.Page->GetScrollBox());
				FIntRect R = RectOf(Ground);
				S.Page->GetScrollBox()->SetOffsetPx(FMath::Max(0.f, S.Page->GetScrollBox()->GetOffsetPx() + float(R.Min.Y - Box.Min.Y) - float(2 * R.Height())));
				S.Scene.Paint();
				R = RectOf(Ground);
				const TSharedPtr<SPersonalUIKeyCell> Cell = S.Page->GetKeyCell(Commands[I].Key, PersonalUIKeybinds::SlotKey1);
				const FIntRect LabelBefore = Cell ? RectOf(Cell->GetLabel()) : FIntRect();
				const float Offset = S.Page->GetScrollBox()->GetOffsetPx();
				S.Scene.Click(FIntPoint(R.Min.X + PersonalUISizes::CssPx(40.f, Step), Mid(R).Y));
				S.Tick();
				++Clicks;
				TestTrue(At + TEXT("the clicked row is selected"), Ground->IsSelected());
				TestEqual(At + TEXT("the scroll place kept"), S.Page->GetScrollBox()->GetOffsetPx(), Offset);
				if (Cell)
				{
					TestEqual(At + TEXT("the key label did not move (two frames)"), RectOf(Cell->GetLabel()), LabelBefore);
					// The band under the row's key buttons: every layer it used is below the first layer of each of its cells.
					for (const int32 Slot : PersonalUIKeybinds::ShownSlots)
					{
						const TSharedPtr<SPersonalUIKeyCell> Each = S.Page->GetKeyCell(Commands[I].Key, Slot);
						TestTrue(At + TEXT("the band is painted under the key button"), Each.IsValid()
							&& Ground->GetPersistentState().OutgoingLayerId < Each->GetPersistentState().LayerId);
					}
				}
			}
			TestEqual(At + Group + TEXT(": row clicks built nothing"), S.Page->GetBuildCount(), Builds);
			TestEqual(At + Group + TEXT(": row clicks raised no revision"), PersonalUIKeybinds::Revision(), Revision);
		}
		TestTrue(At + TEXT("at least 30 row clicks"), Clicks >= 30);
		const TSharedPtr<SPersonalUIPxCanvas> Table = S.Page->GetKeyRow(PersonalUIKeybinds::CommandsOf(S.Page->GetKeyGroup())[0].Key).IsValid()
			? StaticCastSharedPtr<SPersonalUIPxCanvas>(S.Page->GetKeyRow(PersonalUIKeybinds::CommandsOf(S.Page->GetKeyGroup())[0].Key)->GetParentWidget()) : nullptr;
		TestTrue(At + TEXT("the band is the table's child under the others"), Table.IsValid()
			&& Table->IsUnder(S.Page->GetKeyRow(PersonalUIKeybinds::CommandsOf(S.Page->GetKeyGroup())[0].Key).Get()));
		// A key set by a capture: the page updates in place (no build) and keeps its scroll place.
		const TArray<PersonalUIKeybinds::FCommand> Shown = PersonalUIKeybinds::CommandsOf(S.Page->GetKeyGroup());
		// The row clicked last (in view, the table scrolled down to it).
		const PersonalUIKeybinds::FCommand Last = Shown[FMath::Min(7, Shown.Num() - 1)];
		const int32 Builds = S.Page->GetBuildCount();
		const int32 Updates = S.Page->GetKeybindsUpdates();
		TestTrue(At + TEXT("the row's Key 2 waits"), S.ClickCell(Last.Key, 1));
		const float Offset = S.Page->GetScrollBox()->GetOffsetPx();
		Combination(EKeys::LeftControl, EKeys::F9, Mods(false, true, false));
		S.Tick();
		S.Tick();
		TestTrue(At + TEXT("the key set"), PersonalUIKeybinds::DraftChord(Last.Key, 1).Key == EKeys::F9);
		TestEqual(At + TEXT("a key set builds nothing"), S.Page->GetBuildCount(), Builds);
		TestTrue(At + TEXT("the page updated in place"), S.Page->GetKeybindsUpdates() > Updates);
		TestEqual(At + TEXT("a key set keeps the scroll place"), S.Page->GetScrollBox()->GetOffsetPx(), Offset);
	}
	return true;
}

// Slot keys kept (2026-12-16): a Shortcut Menu slot's key belongs to its row and slot. One key on slot 1 of each row (row 2 and 3 as gvbz
// set them: C held with 1, V held with 1) and on Shortcut 1 of the Auxiliary Menu stays through every row count, a key file's save, a
// change after it, and a start: ACEInputBindings reads the settings file again as the client does when it starts. Before the fix that
// read emptied a key with a held keyboard key (only a gamepad button was taken as held), so C+1 and V+1 were gone after a restart.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIKeybindsSlotKeysKeptTest, "ACE.Personal.UI.Keybinds.SlotKeysKept",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIKeybindsSlotKeysKeptTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIKeybindsTests;
	FKeysFile Keys(TEXT("PersonalUIKeybindsSlotKeys.ini"));
	Keys.NewInterfaceActive();
	struct FWant
	{
		FString Label;
		FKey Command;
		FInputChord Chord;
		TArray<FKey> Held;
	};
	auto Slot = [](int32 Row, int32 Column) { return PersonalUIShortcutBars::SlotCommand(PersonalUIShortcuts::PlaceOf(Row, Column)); };
	const FInputChord CtrlShift1(EKeys::One, true, true, false, false), CtrlShift4(EKeys::Four, true, true, false, false), CtrlShift5(EKeys::Five, true, true, false, false);
	TArray<FWant> Want = {
		{TEXT("Row 1, Slot 1 (Ctrl+Shift+1)"), Slot(0, 0), CtrlShift1, {}},
		{TEXT("Row 2, Slot 1 (C+1)"), Slot(1, 0), FInputChord(EKeys::One), {EKeys::C}},
		{TEXT("Row 3, Slot 1 (V+1)"), Slot(2, 0), FInputChord(EKeys::One), {EKeys::V}},
		{TEXT("Row 4, Slot 1 (Ctrl+Shift+4)"), Slot(3, 0), CtrlShift4, {}},
		{TEXT("Shortcut 1 (Ctrl+Shift+5)"), PersonalUIShortcutBars::AuxCommand(0), CtrlShift5, {}},
	};
	for (const FWant& W : Want)
	{
		PersonalUIKeybinds::SetDraft(W.Command, PersonalUIKeybinds::SlotKey1, W.Chord, W.Held);
	}
	auto Check = [this, &Want](const FString& When)
	{
		for (const FWant& W : Want)
		{
			TestTrue(When + TEXT(": in effect ") + W.Label, ACEInputBindings::Get(W.Command, 0) == W.Chord && ACEInputBindings::GetControllerModifiers(W.Command, 0) == W.Held);
			TestTrue(When + TEXT(": on the page ") + W.Label, PersonalUIKeybinds::DraftChord(W.Command, PersonalUIKeybinds::SlotKey1) == W.Chord
				&& PersonalUIKeybinds::DraftModifiers(W.Command, PersonalUIKeybinds::SlotKey1) == W.Held);
		}
	};
	Check(TEXT("set"));
	// Every row count, down and up again.
	for (const int32 Rows : {3, 2, 1, 2, 3, 4})
	{
		PersonalUIShortcutBars::SetRows(Rows);
		Check(FString::Printf(TEXT("%d rows"), Rows));
	}
	// A key file saved, then a change after it (not in the file), then the row count down and up.
	FString Error;
	const FString File = PersonalUIKeybinds::SavePath(TEXT("SlotKeysKept"));
	TestTrue(TEXT("the key file saved"), PersonalUIKeybinds::SaveFile(File, Error));
	const TArray<FWant> InFile = Want;
	Want.Add({TEXT("Row 4, Slot 2 (V+2, after the save)"), Slot(3, 1), FInputChord(EKeys::Two), {EKeys::V}});
	PersonalUIKeybinds::SetDraft(Want.Last().Command, PersonalUIKeybinds::SlotKey1, Want.Last().Chord, Want.Last().Held);
	PersonalUIShortcutBars::SetRows(3);
	Check(TEXT("a change after the save, 3 rows"));
	// A start with 3 rows: the settings file read again, as the client reads it when it starts.
	ACEInputBindings::Reload();
	PersonalUIKeybinds::ResetForTests();
	Check(TEXT("after a start with 3 rows"));
	PersonalUIShortcutBars::SetRows(4);
	Check(TEXT("after a start, 4 rows"));
	PersonalNewInterfaceKeys::FKeySet Stored;
	TestTrue(TEXT("the stored new set"), PersonalNewInterfaceKeys::Load(ESet::NewInterface, Stored));
	for (const FWant& W : Want)
	{
		const TArray<PersonalNewInterfaceKeys::FKeySet::FSlot>* Slots = Stored.Bindings.Find(W.Command);
		TestTrue(TEXT("stored: ") + W.Label, Slots && Slots->Num() > 0 && (*Slots)[0].Chord == W.Chord && (*Slots)[0].ControllerModifiers == W.Held);
	}
	// The key file loaded again: its keys, read back from the file.
	TestTrue(TEXT("the key file loaded"), PersonalUIKeybinds::LoadFile(File, Error));
	Want = InFile;
	Check(TEXT("the key file loaded"));
	ACEInputBindings::Reload();
	PersonalUIKeybinds::ResetForTests();
	Check(TEXT("the key file loaded, after a start"));
	return true;
}

#endif
