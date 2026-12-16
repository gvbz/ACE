// New interface, menu fix (2026-12-16): the pop-ups in a game window that is not at the desktop's origin. A borderless window in the
// middle of a larger monitor, or full screen on a monitor left of the main one (negative desktop coordinates): Slate paints the window
// in its own space and routes presses in desktop space. The scene below paints a window placed there with SWindow::PaintWindow, as a
// frame in play, and sends a press through the input preprocessor's rule first, then down its hit-test grid's path.
// - Popups: in the Settings Game Play box, the Background Color drop-down opens, a click on a row picks it, a press outside closes it;
//   a right-click menu opens at the point and a click on a row acts; a submenu opens to the side with room. At 80, 100 and 120%, with
//   the window at 0,0 (as every earlier test), at 760,180 (1920x1080 on the 3440x1440 monitor) and at -3840,0 (the 4K monitor).
// - ChatWindows: with the default layout on, the chat button's right-click list opens chat windows 1 to 4 one by one, each whole on
//   the screen, and closes them again, at 1920x1080, 2560x1440, 3440x1440 and 3840x2160, each in its window's place.
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Widgets/Layout/SBox.h"

namespace PersonalUIDesktopSpaceTests
{
	/** A game window whose client area is at Offset on the desktop. Points are desktop points. */
	struct FOffsetScene
	{
		TSharedRef<SVirtualWindow> Window;
		FIntPoint Size;
		FVector2D Offset;
		TOptional<FWidgetAndPointer> Handler;

		FOffsetScene(const TSharedRef<SWidget>& Content, FIntPoint InSize, FVector2D InOffset)
			: Window(SNew(SVirtualWindow).Size(FVector2D(InSize)))
			, Size(InSize)
			, Offset(InOffset)
		{
			Window->SetContent(Content);
			Window->SetCachedScreenPosition(Offset);
		}

		/** As a frame in play: SWindow::PaintWindow (its grid at the window's place, the paint offset by it, deferred pop-ups last). */
		void Paint()
		{
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				++GFrameCounter;
				Window->SlatePrepass(1.f);
				FSlateWindowElementList Elements(Window);
				Window->PaintWindow(FApp::GetCurrentTime(), 0.f, Elements, FWidgetStyle(), true);
			}
		}

		static FPointerEvent Event(FVector2D At, FKey Button, bool bHeld)
		{
			TSet<FKey> Pressed;
			if (bHeld)
			{
				Pressed.Add(Button);
			}
			return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
		}

		static bool IsWindowWidget(const SWidget& Widget)
		{
			return Widget.GetType() == FName(TEXT("SVirtualWindow")) || Widget.GetType() == FName(TEXT("SWindow"));
		}

		/** A press as in play: the input preprocessor first (it closes what the press is outside of), then the widgets under it. */
		TSharedPtr<SWidget> Press(FVector2D At, FKey Button = EKeys::LeftMouseButton)
		{
			Paint();
			PersonalUIControls::HandlePressAt(At);
			const TArray<FWidgetAndPointer> Path = Window->GetHittestGrid().GetBubblePath(At, 0.f, false);
			const FPointerEvent Down = Event(At, Button, true);
			for (const FWidgetAndPointer& Each : Path)
			{
				if (!IsWindowWidget(Each.Widget.Get()) && Each.Widget->OnPreviewMouseButtonDown(Each.Geometry, Down).IsEventHandled())
				{
					Handler.Reset();
					return Each.Widget;
				}
			}
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				if (!IsWindowWidget(Path[I].Widget.Get()) && Path[I].Widget->OnMouseButtonDown(Path[I].Geometry, Down).IsEventHandled())
				{
					Handler = Path[I];
					return Path[I].Widget;
				}
			}
			Handler.Reset();
			return nullptr;
		}

		void Release(FVector2D At, FKey Button = EKeys::LeftMouseButton)
		{
			if (Handler.IsSet())
			{
				const FWidgetAndPointer H = Handler.GetValue();
				Handler.Reset();
				H.Widget->OnMouseButtonUp(H.Geometry, Event(At, Button, false));
			}
		}

		TSharedPtr<SWidget> Click(FVector2D At, FKey Button = EKeys::LeftMouseButton)
		{
			const TSharedPtr<SWidget> Took = Press(At, Button);
			Release(At, Button);
			Paint();
			return Took;
		}

		bool IsOnScreen(const FSlateRect& R) const
		{
			return R.Left >= Offset.X - .5 && R.Top >= Offset.Y - .5 && R.Right <= Offset.X + Size.X + .5 && R.Bottom <= Offset.Y + Size.Y + .5;
		}
	};

	/** A widget's middle on the desktop, where a press on it lands. */
	FVector2D MiddleOf(const TSharedPtr<SWidget>& Widget)
	{
		return FVector2D(Widget->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(.5f, .5f)));
	}

	FSlateRect RectOf(const TSharedPtr<SWidget>& Widget)
	{
		return Widget->GetTickSpaceGeometry().GetLayoutBoundingRect();
	}

	/** Every earlier test's window at 0,0; 1920x1080 in the middle of the 3440x1440 monitor; full screen on the 4K monitor at its left. */
	const FVector2D Offsets[] = {FVector2D(0.0, 0.0), FVector2D(760.0, 180.0), FVector2D(-3840.0, 0.0)};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDesktopSpacePopupsTest, "ACE.Personal.UI.DesktopSpace.Popups",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDesktopSpacePopupsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIDesktopSpaceTests;
	// A settings file of the test's, never written: the Background Color picked here reaches no player's settings.
	const FString PreviousIni = GGameUserSettingsIni;
	FConfigFile File;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIDesktopSpace.ini");
	File.NoSave = true;
	GConfig->SetFile(GGameUserSettingsIni, &File);
	PersonalUISettings::FEnv Env;
	PersonalUISettings::SetEnvForTests(&Env);
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	const int32 BackgroundBefore = PersonalUIInterfaceLook::GetBackground();
	ON_SCOPE_EXIT
	{
		PersonalUIInterfaceLook::SetBackground(BackgroundBefore);
		PersonalUIInterfaceLook::SavePending();
		SPersonalUIMenu::SetScreenForTests(TOptional<FSlateRect>());
		FPersonalNewInterface::SetActive(bWasActive);
		PersonalUIScale::SetTestStep(0);
		PersonalUISettings::SetEnvForTests(nullptr);
		GGameUserSettingsIni = PreviousIni;
	};
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Settings"));
	const int32 Colors = PersonalUIInterfaceLook::BackgroundNames().Num();
	for (const int32 Step : {80, 100, 120})
	{
		PersonalUIScale::SetTestStep(Step);
		for (const FVector2D& Offset : Offsets)
		{
			const FString At = FString::Printf(TEXT("%d%%, the window at %.0f,%.0f: "), Step, Offset.X, Offset.Y);
			// The Background Color drop-down in the Game Play box (the box's scroll box, as the options moved there in 94c358f42).
			{
				const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::GamePlay);
				FOffsetScene Scene(SNew(SPersonalUIScaler)[Page], FPersonalUIPageArea::SectionBodyPx(Section, Step), Offset);
				Scene.Paint();
				if (Page->GetScrollBox())
				{
					Page->GetScrollBox()->SetOffsetPx(0.f);
					Scene.Paint();
				}
				const TSharedPtr<SPersonalUISelect> Select = Page->GetSelect(TEXT("Background Color"));
				if (!TestTrue(At + TEXT("the Background Color drop-down in the Game Play box"), Select.IsValid() && Page->GetScrollBox().IsValid()))
				{
					continue;
				}
				TestTrue(At + TEXT("the drop-down is inside the box, in view"), RectOf(Page->GetScrollBox()).ContainsPoint(MiddleOf(Select)));
				const int32 Want = (PersonalUIInterfaceLook::GetBackground() + 2) % Colors;
				Scene.Click(MiddleOf(Select));
				const TSharedPtr<SPersonalUISelectList> List = Select->GetList();
				if (!TestTrue(At + TEXT("a click on the face opens the list"), Select->IsOpen() && List.IsValid() && List->GetRows().IsValidIndex(Want)))
				{
					continue;
				}
				TestTrue(At + TEXT("the list below the face, on screen"), RectOf(List).Top >= RectOf(Select).Bottom - .5f && Scene.IsOnScreen(RectOf(List)));
				const FVector2D OnRow = MiddleOf(List->GetRows()[Want]);
				Scene.Press(OnRow);
				TestTrue(At + TEXT("a press on a row is over the list: the list stays open"), Select->IsOpen());
				Scene.Release(OnRow);
				Scene.Paint();
				TestEqual(At + TEXT("the release picks the row: the Background Color changes"), PersonalUIInterfaceLook::GetBackground(), Want);
				TestEqual(At + TEXT("the drop-down shows it"), Select->GetSelected(), Want);
				TestFalse(At + TEXT("the list closes after the pick"), Select->IsOpen());
				Scene.Click(MiddleOf(Select));
				TestTrue(At + TEXT("opened again"), Select->IsOpen());
				Scene.Press(Offset + FVector2D(4.0, 4.0));
				TestFalse(At + TEXT("a press outside closes it"), Select->IsOpen());
				TestEqual(At + TEXT("without a change"), PersonalUIInterfaceLook::GetBackground(), Want);
			}
			// A right-click menu at the pointer (an item's, a slot's: they all open in an anchor at a desktop point).
			{
				const FIntPoint Size(1600, 900);
				TSharedPtr<SPersonalUIPopupAnchor> Anchor;
				const TSharedRef<SWidget> Root = SNew(SPersonalUIScaler)
				[
					SAssignNew(Anchor, SPersonalUIPopupAnchor)[SNew(SBox).WidthOverride(PersonalUIScale::Units(Size.X)).HeightOverride(PersonalUIScale::Units(Size.Y))]
				];
				FOffsetScene Scene(Root, Size, Offset);
				Scene.Paint();
				int32 Picked = 0;
				TArray<FPersonalUIMenuItem> Items;
				Items.AddDefaulted_GetRef().Text = TEXT("Examine");
				Items.Last().OnPicked = FSimpleDelegate::CreateLambda([&Picked] { ++Picked; });
				Items.AddDefaulted_GetRef().Text = TEXT("Move to Pack");
				Items.Last().Sub.AddDefaulted_GetRef().Text = TEXT("Pack 1");
				Items.Last().Sub.AddDefaulted_GetRef().Text = TEXT("Pack 2");
				Items.AddDefaulted_GetRef().Text = TEXT("Drop");
				const FVector2D Point = Offset + FVector2D(200.0, 150.0);
				Anchor->Open(SNew(SPersonalUIMenu).Items(Items), Point, true);
				Scene.Paint();
				const TSharedPtr<SPersonalUIMenu> Menu = StaticCastSharedPtr<SPersonalUIMenu>(Anchor->GetPopup());
				if (!TestTrue(At + TEXT("the menu opens"), Anchor->IsMenuOpen() && Menu.IsValid() && Menu->GetRows().Num() == 3))
				{
					continue;
				}
				TestTrue(At + TEXT("the menu at the point"), FVector2D(RectOf(Menu).GetTopLeft()).Equals(Point, 1.0));
				const FVector2D OnRow = MiddleOf(Menu->GetRows()[0]);
				Scene.Press(OnRow);
				TestTrue(At + TEXT("a press on a row is over the menu: it stays open"), Anchor->IsMenuOpen());
				Scene.Release(OnRow);
				Scene.Paint();
				TestEqual(At + TEXT("the release on Examine acts"), Picked, 1);
				// A submenu goes to the side with room on the window's screen.
				const FSlateRect Screen(Offset, Offset + FVector2D(Size));
				SPersonalUIMenu::SetScreenForTests(Screen);
				for (const bool bRightEdge : {false, true})
				{
					const FVector2D MenuAt = bRightEdge ? Offset + FVector2D(double(Size.X - Menu->SizePx().X - 10), 150.0) : Point;
					Anchor->Open(SNew(SPersonalUIMenu).Items(Items), MenuAt, true);
					Scene.Paint();
					const TSharedPtr<SPersonalUIMenu> Again = StaticCastSharedPtr<SPersonalUIMenu>(Anchor->GetPopup());
					Again->OpenSub(1);
					Scene.Paint();
					const FString Where = bRightEdge ? TEXT("at the window's right edge") : TEXT("with room");
					TestEqual(At + TEXT("the submenu ") + Where + TEXT(": to the left only without room"), Again->GetSubPlacePx().X < 0, bRightEdge);
					TestEqual(At + TEXT("its row's arrow says so ") + Where, Again->GetRows()[1]->OpensLeft(), bRightEdge);
					TestTrue(At + TEXT("the submenu on screen ") + Where, Again->GetSub().IsValid() && Scene.IsOnScreen(RectOf(Again->GetSub())));
				}
				SPersonalUIMenu::SetScreenForTests(TOptional<FSlateRect>());
				Anchor->Close();
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDesktopSpaceChatWindowsTest, "ACE.Personal.UI.DesktopSpace.ChatWindows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDesktopSpaceChatWindowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIDesktopSpaceTests;
	using namespace PersonalUIChatTests;
	FChatWorld W(TEXT("PersonalUIDesktopSpaceChat"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	PersonalUIDefaultLayout::SetEnabledForTests(true);
	ON_SCOPE_EXIT { PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>()); };
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	struct FCase
	{
		FIntPoint Screen;
		FVector2D Offset;
	};
	// Each size where the layout tool puts it: 1920x1080 and 2560x1440 in the middle of the 3440x1440 monitor, 3440x1440 full screen
	// on it, 3840x2160 full screen on the 4K monitor left of it.
	const FCase Cases[] = {{FIntPoint(1920, 1080), FVector2D(760.0, 180.0)}, {FIntPoint(2560, 1440), FVector2D(440.0, 0.0)},
		{FIntPoint(3440, 1440), FVector2D(0.0, 0.0)}, {FIntPoint(3840, 2160), FVector2D(-3840.0, 0.0)}};
	for (const FCase& Case : Cases)
	{
		const FString At = FString::Printf(TEXT("%dx%d at %.0f,%.0f: "), Case.Screen.X, Case.Screen.Y, Case.Offset.X, Case.Offset.Y);
		// Nothing of the player's: every chat window at its default place.
		PersonalUIScale::SetTestStep(100);
		Desk.SetScreen(Case.Screen, 100);
		for (int32 N = 1; N <= 4; ++N)
		{
			if (Chat::IsWindowOpen(N))
			{
				Chat::SetWindowOpen(N, false, TEXT("test"));
			}
			W.HisNumbered[N].Reset();
			PersonalUIWindows::Forget(Chat::WindowIdOf(N));
		}
		if (PersonalUIWindows::IsOpen(Chat::WindowId))
		{
			PersonalUIWindows::Close(Chat::WindowId, TEXT("test"));
		}
		PersonalUIWindows::Forget(Chat::WindowId);
		W.His.Reset();
		Chat::SyncForTests();
		FOffsetScene Scene(DeskRoot(), Case.Screen, Case.Offset);
		Scene.Paint();
		const TSharedPtr<SPersonalUIChatBody> Body = Chat::Body(0);
		const TSharedPtr<SPersonalUIPopupAnchor> Anchor = Chat::Anchor(0);
		if (!TestTrue(At + TEXT("the main chat window, its Chat box and its anchor"), Body && Body->GetTarget() && Anchor && Chat::IsWindowShown(0)))
		{
			continue;
		}
		Scene.Click(MiddleOf(Body->GetTarget()), EKeys::RightMouseButton);
		const TSharedPtr<SPersonalUIChatWindowsList> List = PersonalUIChatList::IsOpen() ? StaticCastSharedPtr<SPersonalUIChatWindowsList>(Anchor->GetPopup()) : nullptr;
		if (!TestTrue(At + TEXT("a right click on the Chat box opens the chat windows' list"), List.IsValid()))
		{
			continue;
		}
		TestTrue(At + TEXT("the list on screen"), Scene.IsOnScreen(RectOf(List)));
		for (int32 N = 1; N <= 4; ++N)
		{
			const TSharedPtr<SPersonalUICheck> Check = List->GetCheck(N - 1);
			const FVector2D OnCheck = FVector2D(RectOf(Check).GetTopLeft()) + FVector2D(8.0, 8.0);
			Scene.Click(OnCheck);
			const FIntRect R = Desk.Rect(Chat::WindowIdOf(N));
			TestTrue(At + FString::Printf(TEXT("Chat Window %d opens from the list"), N), Chat::IsWindowOpen(N) && Chat::IsWindowShown(N) && Check->IsChecked());
			TestTrue(At + FString::Printf(TEXT("Chat Window %d whole on the screen (%d,%d %dx%d)"), N, R.Min.X, R.Min.Y, R.Width(), R.Height()),
				R.Width() > 0 && R.Height() > 0 && R.Min.X >= 0 && R.Min.Y >= 0 && R.Max.X <= Case.Screen.X && R.Max.Y <= Case.Screen.Y);
			TestTrue(At + FString::Printf(TEXT("the list stays open after Chat Window %d"), N), PersonalUIChatList::IsOpen());
		}
		for (int32 N = 1; N <= 4; ++N)
		{
			const TSharedPtr<SPersonalUICheck> Check = List->GetCheck(N - 1);
			Scene.Click(FVector2D(RectOf(Check).GetTopLeft()) + FVector2D(8.0, 8.0));
			TestTrue(At + FString::Printf(TEXT("Chat Window %d closes from the list"), N), !Chat::IsWindowOpen(N) && !Chat::IsWindowShown(N) && !Check->IsChecked());
		}
		PersonalUIChatList::Close();
	}
	return true;
}
#endif
