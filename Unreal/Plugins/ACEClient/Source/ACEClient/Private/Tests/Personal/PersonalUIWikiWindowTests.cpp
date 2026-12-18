#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Misc/ConfigCacheIni.h"
#include "Tests/Personal/PersonalUIWikiStandIn.h"
#include "ACEInputBindings.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIChatWidgets.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIGemHeading.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Rendering/RenderingCommon.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SViewport.h"

/**
 * New interface, the wiki window (2026-12-05): the window, the navigation rule, the right-click menu and the keys, with a stand-in
 * for the browser (no browser is made, no network is used).
 */
namespace PersonalUIWikiTests
{
	TSharedPtr<SPersonalUIWikiWindow> OpenContent()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Wiki::WindowId);
		const TSharedPtr<SWidget> Content = Frame ? Frame->GetContent() : nullptr;
		return Content && Content->GetType() == FName(TEXT("SPersonalUIWikiWindow")) ? StaticCastSharedPtr<SPersonalUIWikiWindow>(Content) : nullptr;
	}

	FGeometry PageGeometry(double W = 990.0, double H = 700.0)
	{
		return FGeometry::MakeRoot(FVector2D(W, H), FSlateLayoutTransform());
	}

	/** The page's frames until a browser made just now has its size (it is left alone for a few frames first). */
	void TickPage(const TSharedPtr<SPersonalUIWikiEditableTextPage>& Page, double W = 990.0, double H = 700.0)
	{
		for (int32 I = 0; I < 12; ++I)
		{
			Page->Tick(PageGeometry(W, H), 0.0, 0.f);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiWindowTest, "ACE.Personal.UI.Wiki.Window",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	FOptionScope Scope;
	FMapScope Map(TEXT("WikiWindow"));
	FStandInScope StandIn;
	const FString Id = Wiki::WindowId;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };

	// --- The frame's rules ---------------------------------------------------------------------------------------------------------------
	const FPersonalUIWindowSpec Spec = Wiki::MakeSpec();
	TestTrue(TEXT("the thin frame, no Pin, no title bar of the frame's (the head is the content's)"), !Spec.bFullFrame && !Spec.bPin && Spec.Title.IsEmpty());
	TestTrue(TEXT("sizable on every edge and corner, by the pixel"), Spec.Resize == EPersonalUIResize::All && !Spec.IsStepped() && !Spec.RowStepPx && !Spec.bNoCorners);
	TestTrue(TEXT("it snaps, Escape closes it, it is kept in the windows' file"), Spec.Snaps() && !Spec.bNoEscape && !Spec.bHud && !Spec.bOwnSave);
	Wiki::SetOn(true, TEXT("test"));
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		PersonalUIScale::SetTestStep(Step);
		D.SetScreen(FIntPoint(3440, 1440), Step);
		PersonalUIWindows::Forget(Id);
		Wiki::OpenWindow(TEXT("test"));
		if (!TestTrue(FString::Printf(TEXT("%d%%: the window opens"), Step), Wiki::IsWindowOpen()))
		{
			return false;
		}
		D.Options.bUiLocked = false;
		const int32 Frame = PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step);
		const FIntPoint First(PersonalUISizes::CssPx(1016.f, Step) + 2 * Frame, PersonalUISizes::CssPx(760.f, Step) + 2 * Frame);
		const FIntPoint Smallest(PersonalUISizes::CssPx(472.f, Step) + 2 * Frame, PersonalUISizes::CssPx(352.f, Step) + 2 * Frame);
		const FIntRect At = D.Rect(Id);
		TestTrue(FString::Printf(TEXT("%d%%: 1024 by 768 css px at first (%d by %d px)"), Step, At.Width(), At.Height()), At.Size() == First);
		TestTrue(FString::Printf(TEXT("%d%%: in the middle of the screen"), Step), FMath::Abs((At.Min.X + At.Max.X) / 2 - 1720) <= 1 && FMath::Abs((At.Min.Y + At.Max.Y) / 2 - 720) <= 1);
		TestEqual(FString::Printf(TEXT("%d%%: the head moves it"), Step), D.MoveBottomPx(Id), Frame + PersonalUISizes::CssPx(Wiki::HeadCss, Step));
		// By the pixel, never under 480 by 360, never past the screen.
		TestTrue(TEXT("a drag of the corner sizes it"), D.BeginDrag(Id, EPersonalUIZone::BottomRight));
		D.DragTo(FIntPoint(-37, -11), true);
		D.EndDrag();
		TestTrue(FString::Printf(TEXT("%d%%: sized by the pixel"), Step), D.Rect(Id).Size() == First - FIntPoint(37, 11));
		D.BeginDrag(Id, EPersonalUIZone::BottomRight);
		D.DragTo(FIntPoint(-5000, -5000), true);
		D.EndDrag();
		TestTrue(FString::Printf(TEXT("%d%%: never under 480 by 360 css px (%d by %d px)"), Step, D.Rect(Id).Width(), D.Rect(Id).Height()), D.Rect(Id).Size() == Smallest);
		for (const EPersonalUIZone Zone : {EPersonalUIZone::TopLeft, EPersonalUIZone::BottomRight})
		{
			D.BeginDrag(Id, Zone);
			D.DragTo(Zone == EPersonalUIZone::TopLeft ? FIntPoint(-9000, -9000) : FIntPoint(9000, 9000), true);
			D.EndDrag();
		}
		const FIntRect Largest = D.Rect(Id);
		TestTrue(FString::Printf(TEXT("%d%%: never past the screen (%d,%d to %d,%d)"), Step, Largest.Min.X, Largest.Min.Y, Largest.Max.X, Largest.Max.Y),
			Largest.Min.X >= 0 && Largest.Min.Y >= 0 && Largest.Max.X <= 3440 && Largest.Max.Y <= 1440 && Largest.Width() > First.X);
		// The pieces' places follow the frame being drawn.
		const FIntPoint Inside = D.InsidePx(Id);
		const SPersonalUIWikiWindow::FLayout L = SPersonalUIWikiWindow::LayoutFor(Inside, Step);
		const int32 Pad = PersonalUISizes::CssPx(Wiki::PagePadCss, Step);
		TestTrue(FString::Printf(TEXT("%d%%: the page's box under the head, 12 css px from the inside's edges"), Step),
			L.Box == FIntRect(Pad, PersonalUISizes::CssPx(Wiki::HeadCss, Step), Inside.X - Pad, Inside.Y - Pad));
		TestTrue(FString::Printf(TEXT("%d%%: the page inside the thin line (%d px)"), Step, L.Line), L.Line == PersonalUISizes::CssPx(1.f, Step)
			&& L.Page == FIntRect(L.Box.Min + FIntPoint(L.Line, L.Line), L.Box.Max - FIntPoint(L.Line, L.Line)));
		{
			// Minimize: the window button, left of Close with the chat's gap (4 css px); the title line ends 9 css px before it.
			const int32 Button = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
			TestTrue(FString::Printf(TEXT("%d%%: Minimize is the window button, left of Close with 4 css px between"), Step), L.Minimize.Size() == FIntPoint(Button, Button)
				&& L.Minimize.Min.Y == L.Close.Min.Y && L.Close.Min.X - L.Minimize.Max.X == PersonalUISizes::CssPx(4.f, Step));
			TestTrue(FString::Printf(TEXT("%d%%: the title line and its tail end before Minimize"), Step), L.Minimize.Min.X - L.Heading.Max.X == PersonalUISizes::CssPx(9.f, Step));
		}
		TestTrue(FString::Printf(TEXT("%d%%: Close and the title line share a middle, in the head"), Step), FMath::Abs((L.Close.Min.Y + L.Close.Max.Y) - (L.Heading.Min.Y + L.Heading.Max.Y)) <= 1
			&& L.Close.Max.Y < L.Box.Min.Y && L.Heading.Max.X < L.Close.Min.X && L.Close.Max.X < Inside.X);
		Wiki::CloseWindow(TEXT("test"));
		PersonalUIWindows::Forget(Id);
	}
	PersonalUIScale::SetTestStep(100);
	D.SetScreen(FIntPoint(1600, 1200), 100);

	// --- The head: the title line, the gems, Close ----------------------------------------------------------------------------------------
	Wiki::SetAddressText(TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("test"));
	Wiki::Tick();
	Wiki::OpenWindow(TEXT("test"));
	D.Options.bUiLocked = false;
	const TSharedPtr<SPersonalUIFrameWindow> FrameWindow = PersonalUIWindows::Find(Id);
	const TSharedPtr<SPersonalUIWikiWindow> Content = OpenContent();
	if (!TestTrue(TEXT("the window's content"), Content.IsValid() && FrameWindow.IsValid()))
	{
		return false;
	}
	Content->SlatePrepass(1.f);
	TestTrue(TEXT("four gems on the title line, their tooltips in order: Back, Forward, Reload, Home"), Content->GetHeading()->GetGems().Num() == 4
		&& SPersonalUIWikiWindow::GemNames() == TArray<FString>({TEXT("Back"), TEXT("Forward"), TEXT("Reload"), TEXT("Home")}));
	TestTrue(TEXT("Close, and no Pin"), Content->GetCloseButton().IsValid() && Content->GetCloseButton()->GetKind() == EPersonalUIWindowButton::Close
		&& FrameWindow->GetWindow().IsValid() && !FrameWindow->GetWindow()->GetPinButton().IsValid() && !FrameWindow->GetWindow()->GetCloseButton().IsValid());
	{
		// The gems toward the right end with the usual tail (100 css px after the last one), 38 apart.
		const int32 Width = SPersonalUIWikiWindow::LayoutFor(D.InsidePx(Id), 100).Heading.Width();
		const TArray<int32> Lefts = Content->GetHeading()->GemLeftsPx(Width);
		TestTrue(TEXT("the gems: Home, the last one, 100 px before the line's end; Reload, Forward and Back before it, 38 apart"), Lefts.Num() == 4 && Lefts[3] == Width - 100 - 28
			&& Lefts[2] == Lefts[3] - 38 && Lefts[1] == Lefts[2] - 38 && Lefts[0] == Lefts[1] - 38);
		TestTrue(TEXT("their signs in that order"), Content->GetGem(0)->GetSymbolName() == FName(TEXT("sym_back_sm_off")) && Content->GetGem(1)->GetSymbolName() == FName(TEXT("sym_forward_sm_off"))
			&& Content->GetGem(2)->GetSymbolName() == FName(TEXT("sym_reload_sm_off")) && Content->GetGem(3)->GetSymbolName() == FName(TEXT("sym_home_sm_off")));
	}

	// --- First open: the entered address; opened again: the page it was on; a changed address at once -----------------------------------
	const TSharedPtr<FStandInBrowser> Browser = StandIn.Last();
	if (!TestTrue(TEXT("the first open makes the page on the entered address"), StandIn.Made == 1 && Browser.IsValid() && Browser->GetUrl() == TEXT("http://10.0.0.2:8080/wiki/Home")))
	{
		return false;
	}
	TestTrue(TEXT("the page is held to the address's host"), Wiki::WikiHost() == TEXT("10.0.0.2"));
	TestTrue(TEXT("nowhere to go: Back and Forward are drawn not available, Reload is available"), !Content->GetGem(0)->IsEnabled() && !Content->GetGem(1)->IsEnabled()
		&& Content->GetGem(2)->IsEnabled() && Content->GetGem(0)->GetBodyName() == FName(TEXT("gem_sm_disabled")) && Content->GetGem(0)->GetSymbolName() == FName(TEXT("sym_back_sm_off"))
		&& Content->GetGem(1)->GetSymbolName() == FName(TEXT("sym_forward_sm_off")) && Content->GetGem(2)->GetSymbolName() == FName(TEXT("sym_reload_sm_off")));
	TestTrue(TEXT("a link on the wiki is followed"), Browser->Navigate(TEXT("http://10.0.0.2:8080/wiki/Holtburg")));
	Content->SlatePrepass(1.f);
	TestTrue(TEXT("then Back is available, Forward is not"), Content->GetGem(0)->IsEnabled() && !Content->GetGem(1)->IsEnabled());
	Content->GetGem(0)->Click();
	Content->SlatePrepass(1.f);
	TestTrue(TEXT("Back goes back; Forward is available"), Browser->GetUrl() == TEXT("http://10.0.0.2:8080/wiki/Home") && !Content->GetGem(0)->IsEnabled() && Content->GetGem(1)->IsEnabled());
	Content->GetGem(1)->Click();
	TestTrue(TEXT("Forward goes forward"), Browser->GetUrl() == TEXT("http://10.0.0.2:8080/wiki/Holtburg"));
	const int32 Reloads = Browser->Reloads;
	Content->GetGem(2)->Click();
	TestEqual(TEXT("Reload reloads"), Browser->Reloads, Reloads + 1);
	// Home opens the entered address, in the same browser; the page before it is one step back.
	TestTrue(TEXT("Home is available"), Content->GetGem(3)->IsEnabled());
	Content->GetGem(3)->Click();
	Content->SlatePrepass(1.f);
	TestTrue(TEXT("Home opens the entered address"), StandIn.Made == 1 && Browser->GetUrl() == TEXT("http://10.0.0.2:8080/wiki/Home") && Browser->History.Num() == 3 && Content->GetGem(0)->IsEnabled());
	Content->GetGem(0)->Click();
	TestTrue(TEXT("Back from Home: the page it was on"), Browser->GetUrl() == TEXT("http://10.0.0.2:8080/wiki/Holtburg"));
	// The page's scale: its size in css px, its device scale factor the step.
	// A new browser is left alone for a few frames (its texture is made first), then gets its size.
	Content->GetPage()->Tick(PageGeometry(), 0.0, 0.f);
	TestTrue(TEXT("a new browser is not sized on its first frame"), Browser->ViewSize == FIntPoint::ZeroValue);
	TickPage(Content->GetPage());
	TestTrue(TEXT("100%, the page at its first size (125%): the browser's scale is 1.25, its size the page area in css px (990 by 700 px is 792 by 560)"), Wiki::PageSize() == 125
		&& Browser->ViewSize == FIntPoint(792, 560) && FMath::IsNearlyEqual(Browser->Scale(), 1.25f));
	TestTrue(TEXT("the page's size in css px at a step, rounded up"), SPersonalUIWikiEditableTextPage::ViewSizeCss(FIntPoint(1000, 600), 120) == FIntPoint(834, 500)
		&& SPersonalUIWikiEditableTextPage::ViewSizeCss(FIntPoint(1600, 800), 160) == FIntPoint(1000, 500) && SPersonalUIWikiEditableTextPage::ViewSizeCss(FIntPoint(800, 600), 80) == FIntPoint(1000, 750));
	// Closed and opened again: the same page, hidden while closed.
	Content->GetCloseButton()->Click();
	TestTrue(TEXT("Close closes the window; the page is kept, hidden"), !Wiki::IsWindowOpen() && Wiki::Browser() == Browser && Browser->bDisabled);
	Wiki::OpenWindow(TEXT("test"));
	TestTrue(TEXT("opened again in the same run: the page it was on, no new browser"), Wiki::IsWindowOpen() && StandIn.Made == 1 && Wiki::Browser() == Browser && !Browser->bDisabled
		&& Wiki::PageUrl() == TEXT("http://10.0.0.2:8080/wiki/Holtburg"));
	// A changed address is opened at once.
	Wiki::SetAddressText(TEXT("http://192.168.1.20/wiki/Home"), TEXT("test"));
	Wiki::Tick();
	TestTrue(TEXT("a changed address is opened at once, in the same browser"), StandIn.Made == 1 && Browser->GetUrl() == TEXT("http://192.168.1.20/wiki/Home") && Wiki::WikiHost() == TEXT("192.168.1.20"));
	TestFalse(TEXT("an address that is not taken changes nothing"), Wiki::SetAddressText(TEXT("https://example.com/"), TEXT("test")));
	Wiki::Tick();
	TestTrue(TEXT("the page stays"), Browser->GetUrl() == TEXT("http://192.168.1.20/wiki/Home"));
	// A new Interface Scale step: the page is made again on its page, at the new scale.
	// 120 is the largest step (it was 140).
	PersonalUIScale::SetTestStep(120);
	if (const TSharedPtr<SPersonalUIWikiWindow> Again = OpenContent(); TestTrue(TEXT("the window is still there at 120%"), Again.IsValid()))
	{
		TickPage(Again->GetPage(), 1200.0, 600.0);
		const TSharedPtr<FStandInBrowser> Scaled = StandIn.Last();
		TestTrue(TEXT("120%: a browser at the new scale (1.2 times 1.25), on the page it was on"), StandIn.Made == 2 && Scaled.IsValid() && Scaled != Browser && FMath::IsNearlyEqual(Scaled->Scale(), 1.5f)
			&& Scaled->GetUrl() == TEXT("http://192.168.1.20/wiki/Home") && Browser->bClosed);
		TestTrue(TEXT("120%: its size in css px (1200 px across is 800)"), Scaled.IsValid() && Scaled->ViewSize == FIntPoint(800, 400));
	}
	PersonalUIScale::SetTestStep(100);

	// --- The place and the size are kept per computer --------------------------------------------------------------------------------------
	D.MoveTo(Id, FIntPoint(123, 77));
	D.BeginDrag(Id, EPersonalUIZone::BottomRight);
	D.DragTo(FIntPoint(-200, -100), true);
	D.EndDrag();
	const FIntRect Kept = D.Rect(Id);
	PersonalUIWindows::Save();
	Wiki::CloseWindow(TEXT("test"));
	{
		FString Json;
		TestTrue(TEXT("the windows' file holds the window"), FFileHelper::LoadFileToString(Json, *PersonalUIWindows::SavePath()) && Json.Contains(TEXT("\"Wiki\"")));
	}
	// As a new start: the desk reads the file again.
	const FString Path = PersonalUIWindows::SavePath();
	PersonalUIWindows::SetSavePathForTests(FString());
	PersonalUIWindows::SetSavePathForTests(Path);
	D.SetScreen(FIntPoint(1600, 1200), 100);
	Wiki::OpenWindow(TEXT("test"));
	TestTrue(FString::Printf(TEXT("opened again where it was, as large as it was (%d,%d %d by %d)"), D.Rect(Id).Min.X, D.Rect(Id).Min.Y, D.Rect(Id).Width(), D.Rect(Id).Height()),
		D.Rect(Id) == Kept && Kept.Min == FIntPoint(123, 77));

	// --- Escape closes it; the option off closes it and lets the page go --------------------------------------------------------------------
	TestTrue(TEXT("Escape closes the window"), FPersonalNewInterface::HandleEscape(false) && !Wiki::IsWindowOpen());
	Wiki::OpenWindow(TEXT("test"));
	Wiki::SetOn(false, TEXT("test"));
	Wiki::Tick();
	TestTrue(TEXT("the option off: the window closes and the page is let go"), !Wiki::IsWindowOpen() && !Wiki::Browser().IsValid());
	Wiki::OpenWindow(TEXT("test"));
	TestFalse(TEXT("the option off: the window does not open"), Wiki::IsWindowOpen());
	// No address: the window opens nothing.
	Wiki::SetOn(true, TEXT("test"));
	Wiki::SetAddressText(TEXT(""), TEXT("test"));
	Wiki::Tick();
	const int32 MadeBefore = StandIn.Made;
	Wiki::OpenWindow(TEXT("test"));
	TestTrue(TEXT("no address: the window opens with no page; no browser is made"), Wiki::IsWindowOpen() && !Wiki::Browser().IsValid() && StandIn.Made == MadeBefore);
	Wiki::CloseWindow(TEXT("test"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiCursorTest, "ACE.Personal.UI.Wiki.Cursor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiCursorTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	// The rule alone: the game's regular cursor for everything the browser reports, a hand too.
	for (const EMouseCursor::Type Any : {EMouseCursor::Default, EMouseCursor::None, EMouseCursor::TextEditBeam, EMouseCursor::ResizeLeftRight, EMouseCursor::ResizeUpDown,
		EMouseCursor::ResizeSouthEast, EMouseCursor::ResizeSouthWest, EMouseCursor::CardinalCross, EMouseCursor::Crosshairs, EMouseCursor::Hand, EMouseCursor::GrabHand,
		EMouseCursor::GrabHandClosed, EMouseCursor::SlashedCircle, EMouseCursor::Custom})
	{
		TestTrue(FString::Printf(TEXT("the browser's cursor %d: the game's regular cursor"), int32(Any)), Wiki::PageCursor(Any) == EMouseCursor::Default);
	}

	// Before the scopes: the stand-ins below are let go when the page's scope ends.
	int32 Cleared = 0;
	FOptionScope Scope;
	FMapScope Map(TEXT("WikiCursor"));
	FStandInScope StandIn;
	PersonalUIScale::SetTestStep(100);
	Wiki::SetCursorForTests([&Cleared] { ++Cleared; });
	Wiki::SetOn(true, TEXT("test"));
	Wiki::SetAddressText(TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("test"));
	Wiki::Tick();
	Wiki::OpenWindow(TEXT("test"));
	const TSharedPtr<FStandInBrowser> Browser = StandIn.Last();
	const TSharedPtr<SPersonalUIWikiWindow> Content = OpenContent();
	if (!TestTrue(TEXT("the page and the window"), Browser.IsValid() && Content.IsValid()))
	{
		return false;
	}
	const TSharedPtr<SPersonalUIWikiEditableTextPage> Page = Content->GetPage();
	const FPointerEvent Over(0, FVector2D(100.0, 100.0), FVector2D(100.0, 100.0), TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState());
	auto Shown = [&Page, &Over] { return Page->OnCursorQuery(PageGeometry(), Over); };
	// Over the page: the regular cursor, whatever the browser reports.
	TestTrue(TEXT("before the browser reported anything: the regular cursor"), Shown().IsEventHandled() && Shown().GetCursorType() == EMouseCursor::Default);
	Browser->Cursor = EMouseCursor::TextEditBeam;
	TestTrue(TEXT("on plain text (the browser reports a text beam): the regular cursor"), Shown().IsEventHandled() && Shown().GetCursorType() == EMouseCursor::Default);
	Browser->Cursor = EMouseCursor::None;
	TestTrue(TEXT("the browser reports no cursor: the regular cursor"), Shown().GetCursorType() == EMouseCursor::Default);
	Browser->Cursor = EMouseCursor::ResizeLeftRight;
	TestTrue(TEXT("the browser reports arrows: the regular cursor"), Shown().GetCursorType() == EMouseCursor::Default);
	Browser->Cursor = EMouseCursor::Hand;
	TestTrue(TEXT("on a link (the browser reports a hand): the regular cursor, no hand"), Shown().IsEventHandled() && Shown().GetCursorType() == EMouseCursor::Default);
	Browser->Cursor = EMouseCursor::Custom;
	TestTrue(TEXT("on a link, as the engine reports it on Windows (its Custom type): the regular cursor"), Shown().GetCursorType() == EMouseCursor::Default);
	const int32 LeavesBefore = Browser->Leaves;
	// The browser's shape is taken back from the system cursor with every query, so it never lies over the game's cursor.
	int32 Before = Cleared;
	Shown();
	TestEqual(TEXT("every query takes the browser's shape back"), Cleared, Before + 1);
	// Off the page again: the page reports no cursor of its own any more, and the shape is taken back at once.
	Before = Cleared;
	Page->OnMouseLeave(Over);
	TestTrue(TEXT("the pointer leaves the page: the browser is told, and its shape is taken back at once"), Browser->Leaves == LeavesBefore + 1 && Cleared == Before + 1);
	// While a browser lives its shape is taken back every frame (it reports a cursor when it likes).
	Before = Cleared;
	Wiki::Tick();
	TestEqual(TEXT("a frame with a browser takes the shape back"), Cleared, Before + 1);
	Before = Cleared;
	Wiki::CloseWindow(TEXT("test"));
	TestTrue(TEXT("the window closed: the shape is taken back"), Cleared > Before);
	Before = Cleared;
	Wiki::Tick();
	TestEqual(TEXT("closed, the browser kept: still every frame"), Cleared, Before + 1);
	Wiki::OpenWindow(TEXT("test"));
	Before = Cleared;
	Wiki::SetOn(false, TEXT("test"));
	Wiki::Tick();
	TestTrue(TEXT("the option off: the shape is taken back with the page let go"), Cleared > Before && !Wiki::Browser().IsValid());
	Before = Cleared;
	Wiki::Tick();
	Wiki::Tick();
	TestEqual(TEXT("with no browser nothing is done"), Cleared, Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiMinimizeTest, "ACE.Personal.UI.Wiki.Minimize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiMinimizeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	int32 Cleared = 0;
	FOptionScope Scope;
	FMapScope Map(TEXT("WikiMinimize"));
	FStandInScope StandIn;
	const FString Id = Wiki::WindowId;
	const FString MinId = Wiki::MinimizedId;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
	Wiki::SetCursorForTests([&Cleared] { ++Cleared; });
	PersonalUIScale::SetTestStep(100);
	D.SetScreen(FIntPoint(1600, 1200), 100);
	Wiki::SetOn(true, TEXT("test"));
	Wiki::SetAddressText(TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("test"));
	Wiki::Tick();
	Wiki::SetMinimized(true, TEXT("test"));
	TestTrue(TEXT("a window that is not open is not minimized"), !Wiki::IsMinimized() && !PersonalUIWindows::IsOpen(MinId));
	Wiki::OpenWindow(TEXT("test"));
	D.Options.bUiLocked = false;
	D.MoveTo(Id, FIntPoint(123, 77));
	D.BeginDrag(Id, EPersonalUIZone::BottomRight);
	D.DragTo(FIntPoint(-200, -100), true);
	D.EndDrag();
	const FIntRect Kept = D.Rect(Id);
	const TSharedPtr<FStandInBrowser> Browser = StandIn.Last();
	const TSharedPtr<SPersonalUIWikiWindow> Content = OpenContent();
	if (!TestTrue(TEXT("the page and the window"), Browser.IsValid() && Content.IsValid() && Content->GetMinimizeButton().IsValid()))
	{
		return false;
	}
	Browser->Navigate(TEXT("http://10.0.0.2:8080/wiki/Holtburg"));
	TestTrue(TEXT("Minimize is the chat window's minimize button"), Content->GetMinimizeButton()->GetPieceName() == FName(TEXT("winbtn_minimize")));
	const FIntRect Body = D.BodyRect(Id);
	const SPersonalUIWikiWindow::FLayout L = SPersonalUIWikiWindow::LayoutFor(Body.Size(), 100);
	const FIntRect ButtonAt(Body.Min + L.Minimize.Min, Body.Min + L.Minimize.Max);
	TestTrue(TEXT("open: not minimized, no small frame"), !Wiki::IsMinimized() && !PersonalUIWindows::IsOpen(MinId) && Wiki::IsWindowOpenOrMinimized());

	// --- Minimize: the window becomes the small frame with one button, on the spot of Minimize --------------------------------------------
	const int32 Reloads = Browser->Reloads, Pages = Browser->History.Num();
	int32 Before = Cleared;
	Content->GetMinimizeButton()->Click();
	TestTrue(TEXT("Minimize: the window is off the desk, the small frame on it"), !Wiki::IsWindowOpen() && Wiki::IsMinimized() && PersonalUIWindows::IsOpen(MinId));
	TestTrue(TEXT("the page is kept: the same browser, not loaded again, hidden"), StandIn.Made == 1 && Wiki::Browser() == Browser && Browser->bDisabled && !Browser->bClosed
		&& Browser->Reloads == Reloads && Browser->History.Num() == Pages && Wiki::PageUrl() == TEXT("http://10.0.0.2:8080/wiki/Holtburg"));
	TestTrue(TEXT("nothing of the browser's cursor stays"), Cleared > Before);
	TestTrue(TEXT("the wiki gem on the Dereth line stays lit"), Wiki::IsWindowOpenOrMinimized());
	const FIntRect Small = D.Rect(MinId);
	const int32 Side = PersonalUIChat::MinimizedSidePx(100);
	const FIntRect SmallButton = SPersonalUIChatMinimized::ButtonPx(100);
	TestTrue(FString::Printf(TEXT("the small frame is the chat's: %d px a side (%d by %d)"), Side, Small.Width(), Small.Height()), Side == 32 && Small.Size() == FIntPoint(Side, Side));
	TestTrue(FString::Printf(TEXT("its button lies on the place of the window's Minimize, by the window's top right corner (%d,%d against %d,%d)"), Small.Min.X + SmallButton.Min.X, Small.Min.Y + SmallButton.Min.Y,
		ButtonAt.Min.X, ButtonAt.Min.Y), FIntRect(Small.Min + SmallButton.Min, Small.Min + SmallButton.Max) == ButtonAt && Kept.Max.X - Small.Max.X < 48 && Small.Min.Y - Kept.Min.Y < 16);
	{
		const FPersonalUIWindowSpec Spec = Wiki::MinimizedSpec();
		TestTrue(TEXT("the small frame, as the chat's: Escape never closes it, it is never moved or sized, it is not saved by itself"), Spec.bNoEscape && Spec.bHud && Spec.bFixed && Spec.bOwnSave
			&& Spec.Resize == EPersonalUIResize::None && !Spec.bSnaps);
		const FPersonalUIWindowSpec ChatSpec = PersonalUIChat::MinimizedSpec();
		TestTrue(TEXT("the same rules as the chat's small frame"), Spec.bNoEscape == ChatSpec.bNoEscape && Spec.bHud == ChatSpec.bHud && Spec.bFixed == ChatSpec.bFixed && Spec.bOwnLook == ChatSpec.bOwnLook);
	}
	// The page takes no keys and no mouse: its widget is off the desk with the window.
	TestTrue(TEXT("minimized: the window's content is not on the desk (the page takes no keys and no mouse)"), !OpenContent().IsValid());
	// Escape, as the chat's rule: it does nothing to a minimized window.
	FPersonalNewInterface::HandleEscape(false);
	PersonalUIMenu::CloseAll(TEXT("test"));
	TestTrue(TEXT("Escape leaves a minimized window minimized"), Wiki::IsMinimized() && PersonalUIWindows::IsOpen(MinId) && !Wiki::IsWindowOpen());
	// A frame: the small frame stays where it is; the browser's cursor shape is still taken back.
	Wiki::Tick();
	TestTrue(TEXT("a frame later the small frame is where it was"), D.Rect(MinId) == Small);

	// --- Kept with the window's place in the windows' file ----------------------------------------------------------------------------------
	{
		FString Json;
		TestTrue(TEXT("the windows' file holds the minimized state with the window"), FFileHelper::LoadFileToString(Json, *PersonalUIWindows::SavePath()) && Json.Contains(TEXT("\"Wiki\""))
			&& Json.Contains(TEXT("\"minimized\"")) && !Json.Contains(TEXT("\"WikiMin\"")));
		const FPersonalUIWindowSaved Round = FPersonalUIDesk::SavedFromJson(FPersonalUIDesk::SavedToJson(*D.FindSaved(Id), false));
		TestTrue(TEXT("the state is read back as written"), Round.bMinimized && Round.bHasPlace && Round.bHasSize);
		TestFalse(TEXT("a window that is not minimized has no such field"), FPersonalUIDesk::SavedToJson(FPersonalUIWindowSaved(), false)->HasField(TEXT("minimized")));
	}
	// As a new start: the desk reads the file again; the small frame is back with the first frame, and no browser is made for it.
	const FString Path = PersonalUIWindows::SavePath();
	PersonalUIWindows::CloseAll();
	PersonalUIWindows::SetSavePathForTests(FString());
	PersonalUIWindows::SetSavePathForTests(Path);
	D.SetScreen(FIntPoint(1600, 1200), 100);
	TestTrue(TEXT("read again: minimized, the small frame not yet on the desk"), Wiki::IsMinimized() && !PersonalUIWindows::IsOpen(MinId));
	Wiki::Tick();
	TestTrue(TEXT("the next frame puts the small frame back at its place, with no new browser"), PersonalUIWindows::IsOpen(MinId) && D.Rect(MinId) == Small && StandIn.Made == 1 && !Wiki::IsWindowOpen());

	// --- The small frame's button brings the window back at its place and size, on its page -------------------------------------------------
	const TSharedPtr<SPersonalUIFrameWindow> SmallFrame = PersonalUIWindows::Find(MinId);
	const TSharedPtr<SWidget> SmallContent = SmallFrame ? SmallFrame->GetContent() : nullptr;
	if (!TestTrue(TEXT("the small frame's content is the chat's small frame"), SmallContent.IsValid() && SmallContent->GetType() == FName(TEXT("SPersonalUIChatMinimized"))))
	{
		return false;
	}
	const TSharedPtr<SPersonalUIChatPieceButton> Restore = StaticCastSharedPtr<SPersonalUIChatMinimized>(SmallContent)->GetButton();
	TestTrue(TEXT("its button is the window button with the bar; its sign is not lit"), Restore.IsValid() && Restore->GetPieceName() == FName(TEXT("winbtn"))
		&& Restore->GetSignColor() == PersonalUIChatWidgets::ArrowColor());
	Restore->Click();
	TestTrue(TEXT("the button brings the window back; the small frame is gone"), Wiki::IsWindowOpen() && !Wiki::IsMinimized() && !PersonalUIWindows::IsOpen(MinId));
	TestTrue(FString::Printf(TEXT("at its place and size (%d,%d %d by %d)"), D.Rect(Id).Min.X, D.Rect(Id).Min.Y, D.Rect(Id).Width(), D.Rect(Id).Height()), D.Rect(Id) == Kept);
	TestTrue(TEXT("on the page it was on: the same browser, shown again, not loaded again"), StandIn.Made == 1 && Wiki::Browser() == Browser && !Browser->bDisabled && Browser->Reloads == Reloads
		&& Browser->History.Num() == Pages && Wiki::PageUrl() == TEXT("http://10.0.0.2:8080/wiki/Holtburg"));
	{
		FString Json;
		TestTrue(TEXT("the windows' file no longer says minimized"), FFileHelper::LoadFileToString(Json, *PersonalUIWindows::SavePath()) && !Json.Contains(TEXT("\"minimized\"")));
	}
	// The same spot minimizes and restores: the window's Minimize is where the small frame's button was.
	{
		const FIntRect BodyNow = D.BodyRect(Id);
		const SPersonalUIWikiWindow::FLayout Now = SPersonalUIWikiWindow::LayoutFor(BodyNow.Size(), 100);
		TestTrue(TEXT("the same spot minimizes and restores"), FIntRect(BodyNow.Min + Now.Minimize.Min, BodyNow.Min + Now.Minimize.Max) == ButtonAt);
	}

	// --- The wiki gem's click, and closing a minimized window ---------------------------------------------------------------------------------
	Wiki::SetMinimized(true, TEXT("test"));
	TestTrue(TEXT("minimized again"), Wiki::IsMinimized() && !Wiki::IsWindowOpen());
	Wiki::ToggleWindow(TEXT("gem"));
	TestTrue(TEXT("a click on the wiki gem brings a minimized window back"), Wiki::IsWindowOpen() && !Wiki::IsMinimized() && !PersonalUIWindows::IsOpen(MinId) && D.Rect(Id) == Kept);
	Wiki::ToggleWindow(TEXT("gem"));
	TestTrue(TEXT("the next click closes it (closed, not minimized)"), !Wiki::IsWindowOpen() && !Wiki::IsMinimized() && !Wiki::IsWindowOpenOrMinimized());
	Wiki::OpenWindow(TEXT("test"));
	Wiki::SetMinimized(true, TEXT("test"));
	Before = Cleared;
	Wiki::SetOn(false, TEXT("test"));
	Wiki::Tick();
	TestTrue(TEXT("the option off: no small frame, not minimized, the page let go, the gem not lit"), !Wiki::IsMinimized() && !PersonalUIWindows::IsOpen(MinId) && !Wiki::IsWindowOpen()
		&& !Wiki::Browser().IsValid() && !Wiki::IsWindowOpenOrMinimized() && Cleared > Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiPageSizeTest, "ACE.Personal.UI.Wiki.PageSize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiPageSizeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	using FPageWidget = SPersonalUIWikiEditableTextPage;
	// --- The steps alone: 75 to 200 in steps of 10, 125 at first ------------------------------------------------------------------------------
	TestTrue(TEXT("125% at first, from 75% to 200%, in steps of 10%"), Wiki::PageSizeDefault == 125 && Wiki::PageSizeMin == 75 && Wiki::PageSizeMax == 200 && Wiki::PageSizeStep == 10);
	{
		TArray<int32> Up, Down;
		for (int32 Size = 75; Up.Num() < 20 && (Up.IsEmpty() || Up.Last() != Size); Size = Wiki::PageSizeAfter(Size, 1))
		{
			Up.Add(Size);
		}
		for (int32 Size = 200; Down.Num() < 20 && (Down.IsEmpty() || Down.Last() != Size); Size = Wiki::PageSizeAfter(Size, -1))
		{
			Down.Add(Size);
		}
		TestTrue(TEXT("up from 75: 85 ... 195, then 200, then no further"), Up == TArray<int32>({75, 85, 95, 105, 115, 125, 135, 145, 155, 165, 175, 185, 195, 200}));
		TestTrue(TEXT("down from 200: 195, 185 ... 75, then no further"), Down == TArray<int32>({200, 195, 185, 175, 165, 155, 145, 135, 125, 115, 105, 95, 85, 75}));
		TestTrue(TEXT("several steps at once; a value out of range is brought in first"), Wiki::PageSizeAfter(125, 3) == 155 && Wiki::PageSizeAfter(125, -2) == 105 && Wiki::PageSizeAfter(500, -1) == 195
			&& Wiki::PageSizeAfter(10, 1) == 85 && Wiki::PageSizeAfter(125, 0) == 125);
	}
	TestTrue(TEXT("the browser's scale is Interface Scale times the page's size"), FMath::IsNearlyEqual(Wiki::PageFactor(100, 125), 1.25f) && FMath::IsNearlyEqual(Wiki::PageFactor(160, 200), 3.2f)
		&& FMath::IsNearlyEqual(Wiki::PageFactor(80, 75), 0.6f) && FMath::IsNearlyEqual(Wiki::PageFactor(100, 100), 1.f));
	TestTrue(TEXT("the page's size in css px: the area divided by both, rounded up (the page is laid out again, not stretched)"), FPageWidget::ViewSizeCss(FIntPoint(1000, 600), 100, 125) == FIntPoint(800, 480)
		&& FPageWidget::ViewSizeCss(FIntPoint(1000, 600), 100, 150) == FIntPoint(667, 400) && FPageWidget::ViewSizeCss(FIntPoint(1000, 600), 160, 125) == FIntPoint(500, 300)
		&& FPageWidget::ViewSizeCss(FIntPoint(990, 700), 100, 75) == FIntPoint(1320, 934));
	auto Chord = [](FKey Key, bool bCtrl, bool bAlt = false)
	{
		return FKeyEvent(Key, FModifierKeysState(false, false, bCtrl, false, bAlt, false, false, false, false), 0, false, 0, 0);
	};
	{
		int32 Steps = 0;
		bool bReset = false;
		TestTrue(TEXT("Ctrl+plus (the main keys' and the number pad's): a step up"), FPageWidget::IsPageSizeKey(Chord(EKeys::Equals, true), Steps, bReset) && Steps == 1 && !bReset
			&& FPageWidget::IsPageSizeKey(Chord(EKeys::Add, true), Steps, bReset) && Steps == 1);
		TestTrue(TEXT("Ctrl+minus: a step down"), FPageWidget::IsPageSizeKey(Chord(EKeys::Hyphen, true), Steps, bReset) && Steps == -1 && !bReset
			&& FPageWidget::IsPageSizeKey(Chord(EKeys::Subtract, true), Steps, bReset) && Steps == -1);
		TestTrue(TEXT("Ctrl+0: back to the first size"), FPageWidget::IsPageSizeKey(Chord(EKeys::Zero, true), Steps, bReset) && bReset && Steps == 0
			&& FPageWidget::IsPageSizeKey(Chord(EKeys::NumPadZero, true), Steps, bReset) && bReset);
		TestTrue(TEXT("without Ctrl, or with another key, nothing"), !FPageWidget::IsPageSizeKey(Chord(EKeys::Equals, false), Steps, bReset) && !FPageWidget::IsPageSizeKey(Chord(EKeys::Zero, false), Steps, bReset)
			&& !FPageWidget::IsPageSizeKey(Chord(EKeys::C, true), Steps, bReset) && !FPageWidget::IsPageSizeKey(Chord(EKeys::Equals, true, true), Steps, bReset));
	}

	// --- Kept per computer: written to the settings and read again ----------------------------------------------------------------------------
	{
		const FString PreviousIni = GGameUserSettingsIni;
		FConfigFile File;
		File.NoSave = true;
		GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIWiki/WikiPageSize.ini");
		GConfig->SetFile(GGameUserSettingsIni, &File);
		ON_SCOPE_EXIT
		{
			GGameUserSettingsIni = PreviousIni;
			Wiki::ResetForTests(false);
		};
		Wiki::ResetForTests(false);
		TestEqual(TEXT("nothing kept: 125%"), Wiki::PageSize(), 125);
		Wiki::SetPageSize(155, TEXT("test"));
		int32 Kept = 0;
		TestTrue(TEXT("a change is written to the settings ([Personal.UI] WikiPageSize)"), GConfig->GetInt(TEXT("Personal.UI"), TEXT("WikiPageSize"), Kept, GGameUserSettingsIni) && Kept == 155);
		Wiki::ResetForTests(false);
		TestEqual(TEXT("read again as at a new start: the size kept"), Wiki::PageSize(), 155);
		GConfig->SetInt(TEXT("Personal.UI"), TEXT("WikiPageSize"), 900, GGameUserSettingsIni);
		Wiki::ResetForTests(false);
		TestEqual(TEXT("a hand-edited value out of range is brought in"), Wiki::PageSize(), 200);
	}

	// --- In the window: Ctrl+wheel and the keys change it; the living browser is given the new scale ------------------------------------------
	FOptionScope Scope;
	FMapScope Map(TEXT("WikiPageSize"));
	FStandInScope StandIn;
	PersonalUIScale::SetTestStep(100);
	Wiki::SetOn(true, TEXT("test"));
	Wiki::SetAddressText(TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("test"));
	Wiki::Tick();
	Wiki::OpenWindow(TEXT("test"));
	const TSharedPtr<FStandInBrowser> Browser = StandIn.Last();
	const TSharedPtr<SPersonalUIWikiWindow> Content = OpenContent();
	if (!TestTrue(TEXT("the page and the window"), Browser.IsValid() && Content.IsValid()))
	{
		return false;
	}
	const TSharedPtr<FPageWidget> Page = Content->GetPage();
	Browser->Navigate(TEXT("http://10.0.0.2:8080/wiki/Holtburg"));
	TickPage(Page, 1000.0, 600.0);
	TestTrue(TEXT("at first: 125%, the browser at 1.25, 1000 px across laid out as 800 css px"), Wiki::PageSize() == 125 && FMath::IsNearlyEqual(Browser->Scale(), 1.25f) && Browser->ViewSize == FIntPoint(800, 480)
		&& FMath::IsNearlyEqual(Wiki::PageFactorNow(), 1.25f));
	auto Wheel = [](float Delta, bool bCtrl)
	{
		return FPointerEvent(0, FVector2D(100.0, 100.0), FVector2D(100.0, 100.0), TSet<FKey>(), EKeys::Invalid, Delta, FModifierKeysState(false, false, bCtrl, false, false, false, false, false, false));
	};
	// Without Ctrl the wheel scrolls the page as before.
	TestTrue(TEXT("the wheel without Ctrl goes to the page"), Page->OnMouseWheel(PageGeometry(1000.0, 600.0), Wheel(-1.f, false)).IsEventHandled() && Browser->Wheels == 1 && Wiki::PageSize() == 125);
	// Ctrl+wheel: a step a notch, and the page is not scrolled.
	TestTrue(TEXT("Ctrl+wheel up: 135%; the page does not get the wheel"), Page->OnMouseWheel(PageGeometry(1000.0, 600.0), Wheel(1.f, true)).IsEventHandled() && Wiki::PageSize() == 135 && Browser->Wheels == 1);
	TickPage(Page, 1000.0, 600.0);
	TestTrue(TEXT("the same browser, on its page, is given the new scale and laid out again (1000 px is 741 css px)"), StandIn.Made == 1 && Wiki::Browser() == Browser && !Browser->bClosed
		&& FMath::IsNearlyEqual(Browser->Scale(), 1.35f) && Browser->ViewSize == FIntPoint(741, 445) && Browser->GetUrl().EndsWith(TEXT("/Holtburg")) && Browser->Reloads == 0 && Browser->History.Num() == 2);
	Page->OnMouseWheel(PageGeometry(1000.0, 600.0), Wheel(-1.f, true));
	Page->OnMouseWheel(PageGeometry(1000.0, 600.0), Wheel(-1.f, true));
	TestTrue(TEXT("Ctrl+wheel down twice: 115%"), Wiki::PageSize() == 115 && Browser->Wheels == 1);
	// The keys (the page has the keyboard): the page does not get them.
	const int32 KeysDown = Browser->KeysDown, KeysUp = Browser->KeysUp, Chars = Browser->Chars;
	Page->OnKeyDown(PageGeometry(), Chord(EKeys::Equals, true));
	Page->OnKeyUp(PageGeometry(), Chord(EKeys::Equals, true));
	TestEqual(TEXT("Ctrl+plus: a step up"), Wiki::PageSize(), 125);
	Page->OnKeyDown(PageGeometry(), Chord(EKeys::Hyphen, true));
	Page->OnKeyDown(PageGeometry(), Chord(EKeys::Subtract, true));
	TestEqual(TEXT("Ctrl+minus twice: two steps down"), Wiki::PageSize(), 105);
	Page->OnKeyDown(PageGeometry(), Chord(EKeys::Zero, true));
	TestEqual(TEXT("Ctrl+0: back to 125%"), Wiki::PageSize(), 125);
	Page->OnKeyChar(PageGeometry(), FCharacterEvent(TEXT('0'), FModifierKeysState(false, false, true, false, false, false, false, false, false), 0, false));
	TestTrue(TEXT("the page gets none of these keys or their characters"), Browser->KeysDown == KeysDown && Browser->KeysUp == KeysUp && Browser->Chars == Chars);
	Page->OnKeyDown(PageGeometry(), Chord(EKeys::Equals, false));
	TestTrue(TEXT("the same key without Ctrl is typed into the page"), Browser->KeysDown == KeysDown + 1 && Wiki::PageSize() == 125);
	// The limits.
	for (int32 I = 0; I < 30; ++I)
	{
		Page->OnMouseWheel(PageGeometry(1000.0, 600.0), Wheel(1.f, true));
	}
	TestEqual(TEXT("never over 200%"), Wiki::PageSize(), 200);
	TickPage(Page, 1000.0, 600.0);
	TestTrue(TEXT("200%: the browser at 2, 1000 px across laid out as 500 css px"), FMath::IsNearlyEqual(Browser->Scale(), 2.f) && Browser->ViewSize == FIntPoint(500, 300) && StandIn.Made == 1);
	for (int32 I = 0; I < 30; ++I)
	{
		Page->OnMouseWheel(PageGeometry(1000.0, 600.0), Wheel(-1.f, true));
	}
	TestEqual(TEXT("never under 75%"), Wiki::PageSize(), 75);
	TickPage(Page, 1000.0, 600.0);
	TestTrue(TEXT("75%: the browser at 0.75, 1000 px across laid out as 1334 css px"), FMath::IsNearlyEqual(Browser->Scale(), 0.75f) && Browser->ViewSize == FIntPoint(1334, 800) && StandIn.Made == 1);
	// With Interface Scale: the two multiplied (the browser is made again for the step, on its page).
	Wiki::ResetPageSize(TEXT("test"));
	// 120 is the largest step (it was 160).
	PersonalUIScale::SetTestStep(120);
	if (const TSharedPtr<SPersonalUIWikiWindow> Again = OpenContent(); TestTrue(TEXT("the window at 120%"), Again.IsValid()))
	{
		TickPage(Again->GetPage(), 1200.0, 600.0);
		const TSharedPtr<FStandInBrowser> Scaled = StandIn.Last();
		TestTrue(TEXT("120% and 125%: the browser at 1.5, 1200 px across laid out as 800 css px"), StandIn.Made == 2 && Scaled.IsValid() && FMath::IsNearlyEqual(Scaled->Scale(), 1.5f) && Scaled->ViewSize == FIntPoint(800, 400)
			&& Scaled->GetUrl().EndsWith(TEXT("/Holtburg")));
	}
	// A size changed while the window is closed is the page's when it opens again.
	PersonalUIScale::SetTestStep(100);
	Wiki::CloseWindow(TEXT("test"));
	Wiki::SetPageSize(150, TEXT("test"));
	Wiki::OpenWindow(TEXT("test"));
	if (const TSharedPtr<SPersonalUIWikiWindow> Again = OpenContent(); TestTrue(TEXT("the window opened again"), Again.IsValid()))
	{
		TickPage(Again->GetPage(), 1000.0, 600.0);
		TestTrue(TEXT("opened again: the page at the size set meanwhile"), FMath::IsNearlyEqual(StandIn.Last()->Scale(), 1.5f) && StandIn.Last()->ViewSize == FIntPoint(667, 400));
	}
	Wiki::CloseWindow(TEXT("test"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiOnlyTheWikiTest, "ACE.Personal.UI.Wiki.OnlyTheWiki",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiOnlyTheWikiTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	// The rule alone.
	const FString Host = TEXT("10.0.0.2");
	for (const TCHAR* Allowed : {TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("https://10.0.0.2/w/index.php?title=Special:Search&search=olthoi"), TEXT("http://10.0.0.2/"), TEXT("HTTP://10.0.0.2:81/other"),
		TEXT("about:blank"), TEXT("about:srcdoc"), TEXT("chrome-error://chromewebdata/")})
	{
		TestTrue(FString::Printf(TEXT("allowed: %s"), Allowed), Wiki::AllowsNavigation(Allowed, Host));
	}
	for (const TCHAR* Refused : {TEXT("https://www.mediawiki.org/"), TEXT("http://10.0.0.3/wiki/Home"), TEXT("http://example.com/?u=http://10.0.0.2/"), TEXT("http://10.0.0.2.example.com/"),
		TEXT("http://10.0.0.2@example.com/"), TEXT("ftp://10.0.0.2/file"), TEXT("file:///C:/Windows/win.ini"), TEXT("javascript:alert(1)"), TEXT("data:text/html,<p>x</p>"),
		TEXT("mailto:someone@example.com"), TEXT("chrome://settings"), TEXT("devtools://devtools/bundled/inspector.html"), TEXT("")})
	{
		TestFalse(FString::Printf(TEXT("refused: '%s'"), Refused), Wiki::AllowsNavigation(Refused, Host));
	}
	for (const TCHAR* Empty : {TEXT("https://upload.wikimedia.org/a.png"), TEXT("http://10.0.0.3/a.js"), TEXT("https://fonts.googleapis.com/css"), TEXT("wss://example.com/socket"), TEXT("ws://10.0.0.3/socket"),
		TEXT("ftp://example.com/a"), TEXT("http://10.0.0.2.example.com/a.png")})
	{
		TestTrue(FString::Printf(TEXT("answered empty: %s"), Empty), Wiki::AnswersEmpty(Empty, Host));
	}
	for (const TCHAR* Kept : {TEXT("http://10.0.0.2:8080/w/load.php?modules=site"), TEXT("https://10.0.0.2/w/images/a.png"), TEXT("data:image/png;base64,AAAA"), TEXT("blob:http://10.0.0.2/1234"),
		TEXT("about:blank"), TEXT("chrome-error://chromewebdata/")})
	{
		TestFalse(FString::Printf(TEXT("not answered empty: %s"), Kept), Wiki::AnswersEmpty(Kept, Host));
	}

	// Through the page's browser, as the engine asks.
	FOptionScope Scope;
	FMapScope Map(TEXT("WikiOnly"));
	FStandInScope StandIn;
	PersonalUIScale::SetTestStep(100);
	Wiki::SetOn(true, TEXT("test"));
	Wiki::SetAddressText(TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("test"));
	Wiki::Tick();
	Wiki::OpenWindow(TEXT("test"));
	const TSharedPtr<FStandInBrowser> Browser = StandIn.Last();
	if (!TestTrue(TEXT("the page"), Browser.IsValid() && Wiki::IsWindowOpen()))
	{
		return false;
	}
	const int32 Refused = Wiki::NumRefused();
	TestTrue(TEXT("the same host: a link is followed"), Browser->Navigate(TEXT("http://10.0.0.2:8080/wiki/Holtburg")) && Browser->GetUrl().EndsWith(TEXT("/Holtburg")));
	TestFalse(TEXT("another host: a link is refused"), Browser->Navigate(TEXT("https://www.mediawiki.org/wiki/Help")));
	TestTrue(TEXT("and nothing happens: the page stays"), Browser->GetUrl().EndsWith(TEXT("/Holtburg")) && Wiki::NumRefused() == Refused + 1);
	TestFalse(TEXT("another host: a redirect is refused"), Browser->Navigate(TEXT("http://example.com/"), true));
	TestFalse(TEXT("another host: a frame is refused"), Browser->Navigate(TEXT("https://www.youtube.com/embed/x"), false, false));
	TestTrue(TEXT("the page stays"), Browser->GetUrl().EndsWith(TEXT("/Holtburg")) && Wiki::NumRefused() == Refused + 3);
	// A new window is never made.
	TestTrue(TEXT("no window maker is given to the browser, so it can make none"), !Browser->OnCreateWindow().IsBound());
	TestFalse(TEXT("another host: a new window is refused"), Browser->Popup(TEXT("https://example.com/")));
	TestTrue(TEXT("counted, and the page stays"), Wiki::NumRefused() == Refused + 4 && Browser->GetUrl().EndsWith(TEXT("/Holtburg")));
	TestFalse(TEXT("the wiki's own host: a new window is refused as a window"), Browser->Popup(TEXT("http://10.0.0.2:8080/wiki/Arwic")));
	if (const TSharedPtr<SPersonalUIWikiWindow> Content = OpenContent())
	{
		Content->GetPage()->Tick(PageGeometry(), 0.0, 0.f);
	}
	TestTrue(TEXT("its address opens in the window itself"), Browser->GetUrl() == TEXT("http://10.0.0.2:8080/wiki/Arwic"));
	// What a page asks for from another host gets an empty answer.
	const int32 Emptied = Wiki::NumAnsweredEmpty();
	FString Body = TEXT("not touched");
	TestTrue(TEXT("a picture from another host: answered, empty"), Browser->Request(TEXT("https://upload.wikimedia.org/a.png"), Body) && Body.IsEmpty());
	Body = TEXT("not touched");
	TestTrue(TEXT("a script from another host: answered, empty"), Browser->Request(TEXT("https://example.com/tracker.js"), Body) && Body.IsEmpty() && Wiki::NumAnsweredEmpty() == Emptied + 2);
	Body = TEXT("not touched");
	TestTrue(TEXT("the wiki's own files are loaded as they are"), !Browser->Request(TEXT("http://10.0.0.2:8080/w/load.php?modules=startup"), Body) && Body == TEXT("not touched"));
	// The browser's own menu, its dialogs and its keys.
	TestTrue(TEXT("the browser's own right-click menu never shows"), Browser->OnSuppressContextMenu().IsBound() && Browser->OnSuppressContextMenu().Execute());
	TestTrue(TEXT("the browser's own alert and confirm windows never show"), Browser->OnShowDialog().IsBound()
		&& Browser->OnShowDialog().Execute(TWeakPtr<IWebBrowserDialog>()) == EWebBrowserDialogEventResponse::Ignore);
	auto Chord = [](FKey Key, bool bShift, bool bCtrl)
	{
		return FKeyEvent(Key, FModifierKeysState(bShift, false, bCtrl, false, false, false, false, false, false), 0, false, 0, 0);
	};
	using FPageWidget = SPersonalUIWikiEditableTextPage;
	TestTrue(TEXT("print, save, open, view source and the developer tools' keys never reach the page"), FPageWidget::IsBlockedKey(Chord(EKeys::P, false, true))
		&& FPageWidget::IsBlockedKey(Chord(EKeys::S, false, true)) && FPageWidget::IsBlockedKey(Chord(EKeys::O, false, true)) && FPageWidget::IsBlockedKey(Chord(EKeys::U, false, true))
		&& FPageWidget::IsBlockedKey(Chord(EKeys::I, true, true)) && FPageWidget::IsBlockedKey(Chord(EKeys::F12, false, false)));
	TestTrue(TEXT("copy, paste, select all and typing do"), !FPageWidget::IsBlockedKey(Chord(EKeys::C, false, true)) && !FPageWidget::IsBlockedKey(Chord(EKeys::V, false, true))
		&& !FPageWidget::IsBlockedKey(Chord(EKeys::A, false, true)) && !FPageWidget::IsBlockedKey(Chord(EKeys::P, false, false)));
	Browser->FinishLoad();
	TestTrue(TEXT("the page's script: printing does nothing, a file field opens no dialog"), Browser->Scripts.Num() > 0 && Browser->Scripts.Last().Contains(TEXT("window.print=function(){}"))
		&& Browser->Scripts.Last().Contains(TEXT("t.type==='file'")));
	Wiki::CloseWindow(TEXT("test"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiMenuTest, "ACE.Personal.UI.Wiki.Menu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiMenuTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	namespace Dest = PersonalUIMapDestination;
	auto Context = [](const TCHAR* Selection, const TCHAR* Text, int32 Offset)
	{
		FPersonalUIWikiContext C;
		C.Selection = Selection;
		C.Text = Text;
		C.Offset = Offset;
		return C;
	};
	const TCHAR* Line = TEXT("The town's lifestone is at 42.1N, 33.6E, south of the meeting hall.");
	const int32 OnPair = FString(Line).Find(TEXT("33.6E"));
	// The rows: Copy for a selection, Add to Waypoint for coordinates, none for neither.
	TestTrue(TEXT("a selection without coordinates: Copy"), Wiki::ContextRows(Context(TEXT("meeting hall"), TEXT(""), INDEX_NONE)) == TArray<FString>({TEXT("Copy")}));
	TestTrue(TEXT("a selection that holds coordinates: Copy, Add to Waypoint"),
		Wiki::ContextRows(Context(TEXT("is at 42.1N, 33.6E, south"), TEXT(""), INDEX_NONE)) == TArray<FString>({TEXT("Copy"), TEXT("Add to Waypoint")}));
	TestTrue(TEXT("nothing selected, the pointer on coordinates: Add to Waypoint"), Wiki::ContextRows(Context(TEXT(""), Line, OnPair)) == TArray<FString>({TEXT("Add to Waypoint")}));
	TestTrue(TEXT("nothing selected, the pointer on other text: no row"), Wiki::ContextRows(Context(TEXT(""), Line, 6)).IsEmpty());
	TestTrue(TEXT("nothing selected, the pointer on no text: no row"), Wiki::ContextRows(Context(TEXT(""), TEXT(""), INDEX_NONE)).IsEmpty());
	TestTrue(TEXT("a selection wins over the text under the pointer"), Wiki::ContextRows(Context(TEXT("meeting hall"), Line, OnPair)) == TArray<FString>({TEXT("Copy")}));
	{
		FString Text;
		FVector2D At;
		TestTrue(TEXT("the pair under the pointer, as ACEWaypoint::Parse takes it"), Wiki::ContextCoordinates(Context(TEXT(""), Line, OnPair), Text, At) && Text == TEXT("42.1N, 33.6E")
			&& At.Equals(FVector2D(33.6, 42.1), 1e-9));
		TestTrue(TEXT("the first pair of a selection"), Wiki::ContextCoordinates(Context(TEXT("from 10.5S 20.25W to 1.0N, 2.0E"), TEXT(""), INDEX_NONE), Text, At) && At.Equals(FVector2D(-20.25, -10.5), 1e-9));
	}

	FOptionScope Scope;
	FMapScope Map(TEXT("WikiMenu"));
	FStandInScope StandIn;
	PersonalUIScale::SetTestStep(100);
	Wiki::SetOn(true, TEXT("test"));
	Wiki::SetAddressText(TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("test"));
	Wiki::Tick();
	Wiki::OpenWindow(TEXT("test"));
	const TSharedPtr<FStandInBrowser> Browser = StandIn.Last();
	const TSharedPtr<SPersonalUIWikiWindow> Content = OpenContent();
	if (!TestTrue(TEXT("the page and the window"), Browser.IsValid() && Content.IsValid()))
	{
		return false;
	}
	TArray<FString> Copied;
	Wiki::SetClipboardForTests([&Copied](const FString& Text) { Copied.Add(Text); });
	ON_SCOPE_EXIT { Wiki::SetClipboardForTests(nullptr); };
	// The page reports a right click through its script's console line; only a line with this browser's token counts.
	Browser->FinishLoad();
	const FString Token = Browser->Token();
	if (!TestTrue(TEXT("the page's script was run in the document, with a token"), !Token.IsEmpty() && Browser->Scripts.Last().Contains(TEXT("contextmenu"))))
	{
		return false;
	}
	auto Report = [&Browser, &Token](const TCHAR* Selection, const TCHAR* Text, int32 Offset, bool bToken = true)
	{
		const FString Json = FString::Printf(TEXT("{\"k\":\"ctx\",\"sel\":\"%s\",\"text\":\"%s\",\"off\":%d}"), Selection, Text, Offset);
		Browser->Console((bToken ? Token : FString(TEXT("PersonalWiki:0:"))) + Json);
	};
	auto MenuRows = [&Content]
	{
		TArray<FString> Out;
		if (const TSharedPtr<SPersonalUIMenu> Menu = Content->GetMenu())
		{
			for (const FPersonalUIMenuItem& Item : Menu->GetItems())
			{
				Out.Add(Item.Text);
			}
		}
		return Out;
	};
	Report(TEXT("meeting hall"), TEXT(""), -1, false);
	TestTrue(TEXT("a line without the token opens nothing"), MenuRows().IsEmpty());
	Report(TEXT(""), TEXT("The town lies in the north-east of Dereth."), 9);
	TestTrue(TEXT("a right click on plain text, nothing selected: no menu"), MenuRows().IsEmpty());
	Report(TEXT("meeting hall"), TEXT(""), -1);
	TestTrue(TEXT("a right click with a selection: the client's menu with Copy"), MenuRows() == TArray<FString>({TEXT("Copy")}));
	if (const TSharedPtr<SPersonalUIMenu> Menu = Content->GetMenu())
	{
		Menu->Pick(0);
	}
	TestTrue(TEXT("Copy copies the selection and closes the menu"), Copied == TArray<FString>({TEXT("meeting hall")}) && MenuRows().IsEmpty());

	// Add to Waypoint: the destination, the Map page's view centered on it and zoomed to about 300 m; the Map page is not opened.
	Dest::ResetForTests();
	PersonalUIWorld::ResetForTests();
	const int32 Windows = PersonalUIMenu::OpenWindows().Num();
	TestTrue(TEXT("before: no destination, the view following at its own zoom"), !Dest::Has() && PersonalUIWorld::IsFollowing() && PersonalUIWorld::ZoomMeters(false) != Wiki::WaypointZoomMeters);
	Report(TEXT(""), TEXT("The lifestone is at 42.1N, 33.6E, south of the hall."), 24);
	TestTrue(TEXT("a right click on coordinates: Add to Waypoint"), MenuRows() == TArray<FString>({TEXT("Add to Waypoint")}));
	if (const TSharedPtr<SPersonalUIMenu> Menu = Content->GetMenu())
	{
		Menu->Pick(0);
	}
	TestTrue(TEXT("it sets the destination"), Dest::Has() && Dest::Get().Coordinates.Equals(FVector2D(33.6, 42.1), 1e-9) && Dest::Get().DungeonLandblock == 0);
	TestTrue(TEXT("centers the Map page's view on it"), !PersonalUIWorld::IsFollowing() && PersonalUIWorld::Center().Equals(FVector2D(33.6, 42.1), 1e-9));
	TestEqual(TEXT("and zooms the map to 300 m across"), PersonalUIWorld::ZoomMeters(false), Wiki::WaypointZoomMeters);
	TestEqual(TEXT("the Map page is not opened"), PersonalUIMenu::OpenWindows().Num(), Windows);
	Report(TEXT("at 10.5S 20.25W"), TEXT(""), -1);
	TestTrue(TEXT("a selection with coordinates: both rows"), MenuRows() == TArray<FString>({TEXT("Copy"), TEXT("Add to Waypoint")}));
	if (const TSharedPtr<SPersonalUIMenu> Menu = Content->GetMenu())
	{
		Menu->Pick(1);
	}
	TestTrue(TEXT("Add to Waypoint from a selection"), Dest::Get().Coordinates.Equals(FVector2D(-20.25, -10.5), 1e-9) && Copied.Num() == 1);
	// The wheel is the page's, not the camera's.
	TestTrue(TEXT("the page uses the wheel (the camera does not zoom over it)"), PersonalUIWheel::UsesWheel(*Content->GetPage()));
	const FPointerEvent Wheel(0, FVector2D(100.0, 100.0), FVector2D(100.0, 100.0), TSet<FKey>(), EKeys::Invalid, -1.f, FModifierKeysState());
	TestTrue(TEXT("a wheel notch goes to the page and no further"), Content->GetPage()->OnMouseWheel(PageGeometry(), Wheel).IsEventHandled() && Browser->Wheels == 1);
	Wiki::CloseWindow(TEXT("test"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiKeysTest, "ACE.Personal.UI.Wiki.Keys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiKeysTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiTests;
	if (!FSlateApplication::IsInitialized())
	{
		return true;
	}
	class FGameViewport : public ISlateViewport
	{
	public:
		int32 Keys = 0;
		virtual FIntPoint GetSize() const override { return FIntPoint(320, 100); }
		virtual FSlateShaderResource* GetViewportRenderTargetTexture() const override { return nullptr; }
		virtual bool RequiresVsync() const override { return false; }
		virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& Event) override { ++Keys; return FReply::Handled(); }
	};
	FOptionScope Scope;
	FMapScope Map(TEXT("WikiKeys"));
	FStandInScope StandIn;
	PersonalUIScale::SetTestStep(100);
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
	Wiki::SetOn(true, TEXT("test"));
	Wiki::SetAddressText(TEXT("http://10.0.0.2:8080/wiki/Home"), TEXT("test"));
	Wiki::Tick();
	Wiki::OpenWindow(TEXT("test"));
	const TSharedPtr<FStandInBrowser> Browser = StandIn.Last();
	if (!TestTrue(TEXT("the page"), Browser.IsValid() && Wiki::IsWindowOpen()))
	{
		return false;
	}
	// The window's content in a real Slate window beside a game viewport, so the keyboard has somewhere to be.
	FSlateApplication& Slate = FSlateApplication::Get();
	const TSharedRef<FGameViewport> Game = MakeShared<FGameViewport>();
	const TSharedRef<SViewport> Viewport = SNew(SViewport).ViewportInterface(Game);
	const TSharedRef<SPersonalUIWikiWindow> Content = SNew(SPersonalUIWikiWindow);
	const TSharedRef<SWindow> Window = SNew(SWindow).ClientSize(FVector2D(1100.0, 900.0))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(100.f)[Viewport]]
			+ SVerticalBox::Slot()[Content]
		];
	const TSharedPtr<SViewport> PreviousViewport = Slate.GetGameViewport();
	const TSharedPtr<SWidget> PreviousFocus = Slate.GetUserFocusedWidget(0);
	Slate.AddWindow(Window, false);
	Slate.RegisterGameViewport(Viewport);
	ON_SCOPE_EXIT
	{
		Slate.UnregisterGameViewport();
		if (PreviousViewport)
		{
			Slate.RegisterGameViewport(PreviousViewport.ToSharedRef());
		}
		Slate.RequestDestroyWindow(Window);
		if (PreviousFocus)
		{
			Slate.SetUserFocus(0, PreviousFocus);
		}
		Wiki::CloseWindow(TEXT("test"));
	};
	auto Key = [&Slate](FKey K)
	{
		Slate.ProcessKeyDownEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
		Slate.ProcessKeyUpEvent(FKeyEvent(K, FModifierKeysState(), 0, false, 0, 0));
	};
	const TSharedPtr<SPersonalUIWikiEditableTextPage> Page = Content->GetPage();
	Slate.SetAllUserFocusToGameViewport();
	Key(EKeys::W);
	TestEqual(TEXT("the window open, the page without the keyboard: the game gets its keys"), Game->Keys, 1);
	TestTrue(TEXT("opening the window gave the page no keyboard"), !Page->HasKeyboard() && !ACEInputBindings::IsTextEntryFocused());
	// A click in the page gives it the keyboard (the press's reply asks for it; here it is then given directly).
	const FPointerEvent Press(0, FVector2D(50.0, 50.0), FVector2D(50.0, 50.0), TSet<FKey>({EKeys::LeftMouseButton}), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	const FReply Reply = Page->OnMouseButtonDown(PageGeometry(), Press);
	TestTrue(TEXT("a press in the page asks for the keyboard and goes to the page"), Reply.IsEventHandled() && Reply.GetUserFocusRecepient() == Page && Browser->Presses == 1);
	Slate.SetKeyboardFocus(Page, EFocusCause::Mouse);
	TestTrue(TEXT("the page has the keyboard"), Page->HasKeyboard() && Browser->bFocused);
	TestTrue(TEXT("the game's own check for typing sees it: no game key and no interface key fires"), ACEInputBindings::IsTextEntryFocused());
	const int32 Before = Browser->KeysDown;
	// F2 for the function keys: the 5.9 editor keeps F1 for its own assistant, ahead of every widget.
	for (const FKey K : {EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::I, EKeys::M, EKeys::F2, EKeys::Enter, EKeys::SpaceBar, EKeys::Tab})
	{
		Key(K);
	}
	Slate.ProcessKeyCharEvent(FCharacterEvent(TEXT('w'), FModifierKeysState(), 0, false));
	TestEqual(TEXT("typed keys go to the page"), Browser->KeysDown, Before + 10);
	TestEqual(TEXT("and their characters"), Browser->Chars, 1);
	TestEqual(TEXT("the game gets none of them"), Game->Keys, 1);
	TestTrue(TEXT("a key the page does not use goes no further"), Browser->OnUnhandledKeyDown().IsBound() && Browser->OnUnhandledKeyDown().Execute(FKeyEvent(EKeys::F5, FModifierKeysState(), 0, false, 0, 0)));
	// Escape first takes the keyboard from the page; the window stays open. The next Escape closes it by the usual rule.
	Key(EKeys::Escape);
	TestTrue(TEXT("Escape takes the keyboard from the page"), !Page->HasKeyboard() && !Browser->bFocused && Viewport->HasKeyboardFocus() && !ACEInputBindings::IsTextEntryFocused());
	TestTrue(TEXT("the window stays open, and Escape was not typed into the page"), Wiki::IsWindowOpen() && Browser->KeysDown == Before + 10);
	Key(EKeys::W);
	TestEqual(TEXT("the game gets its keys again"), Game->Keys, 2);
	TestTrue(TEXT("a second Escape closes the window by the usual rule"), FPersonalNewInterface::HandleEscape(false) && !Wiki::IsWindowOpen());
	// A click outside the page gives the keyboard back to the game.
	Wiki::OpenWindow(TEXT("test"));
	Slate.SetKeyboardFocus(Page, EFocusCause::Mouse);
	TestTrue(TEXT("the page has the keyboard again"), Page->HasKeyboard());
	PersonalUIControls::HandlePressAt(FVector2D(-5000.0, -5000.0));
	TestTrue(TEXT("a press outside the page gives the keyboard back to the game"), !Page->HasKeyboard() && Viewport->HasKeyboardFocus());
	// The window closed while the page has the keyboard: the keyboard goes back too.
	Slate.SetKeyboardFocus(Page, EFocusCause::Mouse);
	Wiki::CloseWindow(TEXT("test"));
	TestTrue(TEXT("the window closed: the keyboard is back with the game"), !ACEInputBindings::IsTextEntryFocused() && Viewport->HasKeyboardFocus());
	return true;
}
#endif
