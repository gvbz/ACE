#if WITH_DEV_AUTOMATION_TESTS
// New interface, Hide UI (2026-12-08; plan Hide_UI_Plan.md): the key command, the rule, the layers hidden and shown with nothing built
// or changed, the keys that act and the keys that do nothing, what is ended, the notices, the question windows' presses.
#include "Misc/AutomationTest.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "Input/HittestGrid.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIHide.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWorldGate.h"

namespace PersonalUIHideTests
{
	/** The hidden state of a test in place of the controller's, the new interface on; both put back at the end. */
	struct FHideScope
	{
		bool bHidden = false;
		bool bWasActive = false;
		FHideScope()
		{
			bWasActive = FPersonalNewInterface::IsActive();
			FPersonalNewInterface::SetActive(true);
			PersonalUIHide::SetStateForTests([this] { return bHidden; }, [this](bool bOn) { bHidden = bOn; });
		}
		~FHideScope()
		{
			bHidden = false;
			PersonalUIHide::Tick();
			PersonalUIHide::SetStateForTests(nullptr, nullptr);
			FPersonalNewInterface::SetActive(bWasActive);
		}
	};

	/** A desk of its own (a fresh windows file), at 100%. */
	struct FDeskScope
	{
		explicit FDeskScope(const TCHAR* Name)
		{
			const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json"));
			IFileManager::Get().Delete(*Path, false, true, true);
			PersonalUIWindows::SetSavePathForTests(Path);
			FPersonalUIStyle::SetDataDirForTests(FString());
			PersonalUIScale::SetTestStep(100);
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::Desk().SetScreen(FIntPoint(800, 600), 100);
		}
		~FDeskScope()
		{
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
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

	/** A hit-test scene (a copy of the Shortcut Menu tests' helper, reduced): the widget a press at a point would reach. */
	struct FHitScene
	{
		TSharedRef<SVirtualWindow> Window;
		FHittestGrid Grid;
		FIntPoint Size;
		FHitScene(const TSharedRef<SWidget>& Content, FIntPoint InSize) : Window(SNew(SVirtualWindow).Size(FVector2D(InSize))), Size(InSize)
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
		/** The own windows under a point (a press, a hover, the wheel or a drop there would reach them). */
		int32 NumUnder(FIntPoint P)
		{
			Paint();
			int32 N = 0;
			for (const FWidgetAndPointer& Each : Grid.GetBubblePath(FVector2D(P) + FVector2D(0.5, 0.5), 0.f, false))
			{
				N += Each.Widget->GetType() == FName(TEXT("SPersonalUIFrameWindow")) ? 1 : 0;
			}
			return N;
		}
	};

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
	};

	FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size)
	{
		FPicture Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false);
		const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(1.f)[Content];
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			Renderer.DrawWidget(Target, Root, FVector2D(Size), 0.f);
		}
		FlushRenderingCommands();
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Out.Pixels);
		Out.W = Size.X;
		Out.H = Size.Y;
		Target->ReleaseResource();
		return Out;
	}

	int32 NumDiffering(const FPicture& A, const FPicture& B)
	{
		int32 N = 0;
		for (int32 I = 0; I < A.Pixels.Num() && I < B.Pixels.Num(); ++I)
		{
			const FColor P = A.Pixels[I], Q = B.Pixels[I];
			N += (P.R != Q.R || P.G != Q.G || P.B != Q.B) ? 1 : 0;
		}
		return N;
	}
}

// Step 3: the key command Hide UI in the group UI after Find Target, no default key in the retail set; both key columns as for any command.
// Hide UI fixes (2026-12-08): Alt+X in the new interface's default set (ACE.Personal.UI.Hide.OneCommand tests the rest).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHideKeyTest, "ACE.Personal.UI.Hide.Key",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHideKeyTest::RunTest(const FString& Parameters)
{
	const FKey Command = ACEInputBindings::Action(PersonalUIHide::KeyCommand);
	const TArray<ACEInputBindings::FAction> Actions = PersonalNewInterfaceKeys::Actions();
	const int32 Find = Actions.IndexOfByPredicate([](const ACEInputBindings::FAction& A) { return A.Key == ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand); });
	const int32 Hide = Actions.IndexOfByPredicate([&Command](const ACEInputBindings::FAction& A) { return A.Key == Command; });
	TestTrue(TEXT("Hide UI right after Find Target"), Find != INDEX_NONE && Hide == Find + 1);
	TestTrue(TEXT("its name and its group"), Hide != INDEX_NONE && FString(Actions[Hide].Label) == TEXT("Hide UI") && FString(Actions[Hide].Page) == TEXT("UI"));
	TestTrue(TEXT("no default key in the retail set"), Hide != INDEX_NONE && Actions[Hide].DefaultBindings.IsEmpty());
	const PersonalUIKeybinds::FKeySet Set = PersonalUIKeybinds::DefaultSet();
	const auto* Slots = Set.Bindings.Find(Command);
	TestTrue(TEXT("in the new interface's default set, with Alt+X"), Slots && Slots->Num() > 0 && (*Slots)[0].Chord == FInputChord(EKeys::X, false, false, true, false));
	// The Keybinds page: in the group UI right after Find Target, with its two key columns (not a removed command).
	const PersonalUIKeybinds::FCommand* Own = PersonalUIKeybinds::FindCommand(Command);
	const PersonalUIKeybinds::FCommand* Target = PersonalUIKeybinds::FindCommand(ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand));
	TestTrue(TEXT("on the Keybinds page in Find Target's group"), Own && Target && Own->Group == Target->Group && Own->Label == TEXT("Hide UI"));
	const TArray<PersonalUIKeybinds::FCommand> Group = Own ? PersonalUIKeybinds::CommandsOf(Own->Group) : TArray<PersonalUIKeybinds::FCommand>();
	const int32 At = Group.IndexOfByPredicate([&Command](const PersonalUIKeybinds::FCommand& C) { return C.Key == Command; });
	TestTrue(TEXT("its row right after Find Target's"), At > 0 && Group[At - 1].Key == ACEInputBindings::Action(PersonalUIFindTarget::KeyCommand));
	TestFalse(TEXT("both key columns can be bound (not a removed command)"), PersonalUIKeybinds::IsRemoved(Command));
	return true;
}

// Step 4: a press hides, the same command shows again; nothing with the new interface off; Show (a login, a switch) shows; not kept.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHideToggleTest, "ACE.Personal.UI.Hide.Toggle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHideToggleTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHideTests;
	FHideScope Scope;
	FPersonalNewInterface::SetActive(false);
	PersonalUIHide::Toggle(TEXT("test"));
	TestFalse(TEXT("the new interface off: a press does nothing"), Scope.bHidden || PersonalUIHide::IsHidden());
	FPersonalNewInterface::SetActive(true);
	PersonalUIHide::Toggle(TEXT("test"));
	TestTrue(TEXT("a press hides"), Scope.bHidden && PersonalUIHide::IsHidden());
	PersonalUIHide::Toggle(TEXT("test"));
	TestTrue(TEXT("a press of the same command shows it again"), !Scope.bHidden && !PersonalUIHide::IsHidden());
	PersonalUIHide::Toggle(TEXT("test"));
	PersonalUIHide::Show(TEXT("new interface on"));
	TestFalse(TEXT("a login or a switch of the new interface shows it"), Scope.bHidden);
	PersonalUIHide::Show(TEXT("test"));
	TestFalse(TEXT("Show with it shown changes nothing"), Scope.bHidden);
	// The hidden state is read from the controller (his flag, which a logout resets); with the new interface off it is not the own rule's.
	Scope.bHidden = true;
	FPersonalNewInterface::SetActive(false);
	TestFalse(TEXT("with the new interface off nothing counts as hidden here"), PersonalUIHide::IsHidden());
	FPersonalNewInterface::SetActive(true);
	Scope.bHidden = false;
	return true;
}

// Step 4: the keys while hidden. Escape, Enter's chat keys and every key that opens, closes or changes a window do nothing; Hide UI, the
// slot and page keys and the Auxiliary Menu's keys are never eaten; shown, nothing is eaten.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHideKeysTest, "ACE.Personal.UI.Hide.Keys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHideKeysTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHideTests;
	FHideScope Scope;
	const TArray<FKey> Blocked = PersonalUIHide::BlockedCommands();
	using ACEInputBindings::Action;
	for (const FKey& K : {FKey(EKeys::Escape), Action(TEXT("Chat")), Action(TEXT("ToggleChat")), Action(TEXT("Examine")), Action(TEXT("ToggleFloatingChatWindow1")),
		PersonalNewInterfaceKeys::ActionKey(TEXT("Backpack")), PersonalNewInterfaceKeys::ActionKey(TEXT("Compass")), Action(PersonalUIWiki::KeyCommand),
		Action(PersonalUIFindTarget::KeyCommand), PersonalUIShortcutBars::ToggleCommand(), FKey(EKeys::I), Action(TEXT("ToggleKeyboardPanel"))})
	{
		TestTrue(FString::Printf(TEXT("does nothing while hidden: %s"), *K.ToString()), Blocked.Contains(K));
	}
	for (const PersonalUIKeybinds::FTabCommand& T : PersonalUIKeybinds::TabCommands())
	{
		TestTrue(FString::Printf(TEXT("a page tab's key does nothing while hidden: %s"), *T.Label), Blocked.Contains(T.Key));
	}
	for (const FKey& K : {Action(PersonalUIHide::KeyCommand), PersonalUIShortcutBars::SlotCommand(0), PersonalUIShortcutBars::PageCommand(true),
		PersonalUIShortcutBars::PageCommand(false), ACEInputBindings::Shortcut(0), FKey(EKeys::W), Action(TEXT("ToggleInterface"))})
	{
		TestFalse(FString::Printf(TEXT("not in the list: %s"), *K.ToString()), Blocked.Contains(K));
	}
	// With the keys in use: Escape's own key, and each blocked or acting command's Key 1 where it has one.
	const FInputChord Escape(EKeys::Escape);
	TestFalse(TEXT("shown: Escape is not eaten"), PersonalUIHide::EatsChordForTests(Escape));
	Scope.bHidden = true;
	TestTrue(TEXT("hidden: Escape is eaten"), PersonalUIHide::EatsChordForTests(Escape));
	int32 Checked = 0;
	for (const FKey& K : Blocked)
	{
		const FInputChord C = ACEInputBindings::Get(K, 0);
		if (C.Key.IsValid() && C.Key != EKeys::Escape)
		{
			bool bAllowedToo = ACEInputBindings::Matches(Action(PersonalUIHide::KeyCommand), C);
			for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
			{
				bAllowedToo |= ACEInputBindings::Matches(PersonalUIShortcutBars::SlotCommand(P), C);
			}
			if (!bAllowedToo)
			{
				TestTrue(FString::Printf(TEXT("hidden: %s's key %s is eaten"), *K.ToString(), *C.GetInputText().ToString()), PersonalUIHide::EatsChordForTests(C));
				++Checked;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d blocked commands with a key checked"), Checked));
	for (const FKey& K : {PersonalUIShortcutBars::SlotCommand(0), PersonalUIShortcutBars::PageCommand(true), ACEInputBindings::Shortcut(0), Action(PersonalUIHide::KeyCommand)})
	{
		const FInputChord C = ACEInputBindings::Get(K, 0);
		if (C.Key.IsValid())
		{
			TestFalse(FString::Printf(TEXT("hidden: %s's key acts"), *K.ToString()), PersonalUIHide::EatsChordForTests(C));
		}
	}
	TestFalse(TEXT("hidden: a movement key acts"), PersonalUIHide::EatsChordForTests(FInputChord(EKeys::W)));
	// Question windows: a hidden one takes no press (the press rule counts none).
	TestEqual(TEXT("hidden: no question window counts for the presses"), PersonalUIHide::CountModals(1), 0);
	Scope.bHidden = false;
	TestEqual(TEXT("shown: as built"), PersonalUIHide::CountModals(1), 1);
	return true;
}

// Step 4: ended when hidden as by Escape: the open menus and list boxes (Escape order 2000); the split box, a selection, a rename or an
// inscription (other orders) stay. A notice while hidden is not shown, also not after.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHideEndedTest, "ACE.Personal.UI.Hide.Ended",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHideEndedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHideTests;
	FHideScope Scope;
	bool bMenu = true, bList = true, bSplit = true, bRename = true;
	auto Register = [](bool& bOpen, int32 Order)
	{
		FPersonalNewInterface::FEscapeWindow E;
		E.Group = FPersonalNewInterface::EEscapeGroup::SmallPopup;
		E.IsOpen = [&bOpen] { return bOpen; };
		E.Close = [&bOpen] { bOpen = false; };
		E.ZOrder = [Order] { return Order; };
		return FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(E));
	};
	const int32 Ids[] = {Register(bMenu, 2000), Register(bList, 2000), Register(bSplit, 1000), Register(bRename, 3000)};
	ON_SCOPE_EXIT
	{
		for (const int32 Id : Ids)
		{
			FPersonalNewInterface::Unregister(Id);
		}
	};
	PersonalUIHide::Toggle(TEXT("test"));
	TestTrue(TEXT("hidden"), PersonalUIHide::IsHidden());
	TestTrue(TEXT("an open menu and an open list box are closed"), !bMenu && !bList);
	TestTrue(TEXT("the split box, a selection, a rename stay"), bSplit && bRename);
	TestTrue(TEXT("what was ended: the popups"), PersonalUIHide::EndedForTests().Contains(TEXT("popups")));
	// Shown again: nothing is closed by showing.
	PersonalUIHide::Toggle(TEXT("test"));
	TestTrue(TEXT("shown: the others are as they were"), bSplit && bRename);
	// Notices.
	PersonalUIHud::Notices().Reset();
	PersonalUIHide::Toggle(TEXT("test"));
	TestTrue(TEXT("hidden: a notice is taken (retail's does not show)"), PersonalUIHud::TakeNotice(TEXT("No empty slots available.")));
	TestEqual(TEXT("hidden: the notice is not kept, so it does not show after"), PersonalUIHud::Notices().Num(), 0);
	PersonalUIHide::Toggle(TEXT("test"));
	TestTrue(TEXT("shown: notices as built"), PersonalUIHud::TakeNotice(TEXT("No empty slots available.")) && PersonalUIHud::Notices().Num() == 1);
	PersonalUIHud::Notices().Reset();
	return true;
}

// Step 4: the layers hidden (PersonalUIWorldGate with the hidden flag): nothing drawn and no press, hover, wheel or drop taken where a
// window is; shown again every window as it was, the same widgets (none built), its place, size and pin; a window opened while hidden
// opens hidden and is there when shown.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHideLayersTest, "ACE.Personal.UI.Hide.Layers",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHideLayersTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHideTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	TestEqual(TEXT("in the world, hidden: the layers are collapsed"), PersonalUIWorldGate::LayerVisibility(EACESessionState::InWorld, true), EVisibility::Collapsed);
	TestEqual(TEXT("in the world, shown: as built"), PersonalUIWorldGate::LayerVisibility(EACESessionState::InWorld, false), EVisibility::SelfHitTestInvisible);
	FDeskScope Desk(TEXT("PersonalUIHideLayers"));
	FHideScope Scope;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(800, 600);
	// The layer as the subsystem makes it, its hidden source the test's.
	const TSharedRef<SConstraintCanvas> Layer = PersonalUIWorldGate::MakeLayer(TEXT("PersonalNewInterfaceLayer"), [] { return EACESessionState::InWorld; },
		[&Scope] { return Scope.bHidden; });
	PersonalUIWindows::SetLayer(Layer);
	ON_SCOPE_EXIT { PersonalUIWindows::SetLayer(nullptr); };
	const TSharedRef<SWidget> Content = SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(FLinearColor::Red);
	FPersonalUIWindowSpec SpecA = PlainSpec(TEXT("HideA"));
	SpecA.bPin = true;
	PersonalUIWindows::Open(SpecA, Content);
	D.MoveTo(TEXT("HideA"), FIntPoint(100, 100));
	TestTrue(TEXT("pinned before hiding"), D.SetPinned(TEXT("HideA"), true) && D.IsPinned(TEXT("HideA")));
	const FIntRect Rect = D.Rect(TEXT("HideA"));
	const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(TEXT("HideA"));
	const FIntPoint Middle = (Rect.Min + Rect.Max) / 2;
	const TSharedRef<SWidget> Scene = SNew(SOverlay) + SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(FLinearColor::Blue)]
		+ SOverlay::Slot()[Layer];
	FHitScene Hits(Scene, Screen);
	const int32 ShownUnder = Hits.NumUnder(Middle);
	TestTrue(TEXT("shown: a press there reaches the window"), ShownUnder > 0);
	Scope.bHidden = true;
	PersonalUIHide::Tick();
	TestEqual(TEXT("hidden: a press, a hover, the wheel or a drop there reaches nothing of it (the world behind)"), Hits.NumUnder(Middle), 0);
	TestEqual(TEXT("hidden: the layer collapsed"), Layer->GetVisibility(), EVisibility::Collapsed);
	// A window opened while hidden (as one the server opens): open, not drawn, there when shown.
	PersonalUIWindows::Open(PlainSpec(TEXT("HideB")), SNew(SBox));
	TestTrue(TEXT("hidden: a window opened now is open"), PersonalUIWindows::IsOpen(TEXT("HideB")));
	TestEqual(TEXT("hidden: still nothing under the pointer"), Hits.NumUnder(Middle), 0);
	if (!GUsingNullRHI && FApp::CanEverRender())
	{
		const FPicture Hidden = Render(Scene, Screen);
		const FPicture Ground = Render(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"))).BorderBackgroundColor(FLinearColor::Blue), Screen);
		TestEqual(TEXT("hidden: the picture is the world alone"), NumDiffering(Hidden, Ground), 0);
	}
	Scope.bHidden = false;
	PersonalUIHide::Tick();
	TestTrue(TEXT("shown: a press reaches the window again"), Hits.NumUnder(Middle) > 0);
	TestTrue(TEXT("shown: the same frame window and content (nothing built)"), PersonalUIWindows::Find(TEXT("HideA")) == Frame && Frame && Frame->GetContent() == Content);
	TestEqual(TEXT("shown: its place and size"), D.Rect(TEXT("HideA")), Rect);
	TestTrue(TEXT("shown: still pinned, still open"), D.IsPinned(TEXT("HideA")) && PersonalUIWindows::IsOpen(TEXT("HideA")));
	TestTrue(TEXT("shown: the window opened while hidden is there"), PersonalUIWindows::IsOpen(TEXT("HideB")));
	if (!GUsingNullRHI && FApp::CanEverRender())
	{
		Scope.bHidden = true;
		const FPicture Before = Render(Scene, Screen);
		Scope.bHidden = false;
		const FPicture Shown = Render(Scene, Screen);
		const FPicture Again = Render(Scene, Screen);
		TestTrue(TEXT("shown: the window is drawn"), NumDiffering(Before, Shown) > 0);
		TestEqual(TEXT("shown twice: the same picture"), NumDiffering(Shown, Again), 0);
	}
	return true;
}

#endif
