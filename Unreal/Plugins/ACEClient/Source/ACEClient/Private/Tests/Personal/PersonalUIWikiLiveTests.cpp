#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUIWikiStandIn.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "IPAddress.h"
#include "Misc/App.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "RenderingThread.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

/**
 * New interface, the wiki window (2026-12-05): the tests that need the test wiki (http://10.0.0.2:8080/wiki/Home, on gvbz's own
 * network) and a real browser. A group of its own, outside ACE.Personal: it starts the engine's browser, which then stays loaded in
 * the test process, and the tests of ACE.Personal hold that nothing of it is loaded. Skipped, saying so, when 10.0.0.2 cannot be
 * reached or there is no renderer (run it with -RenderOffscreen).
 */
namespace PersonalUIWikiLive
{
	namespace Wiki = PersonalUIWiki;

	bool CanReach(const TCHAR* Ip, int32 Port, double Seconds)
	{
		ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		if (!Sockets)
		{
			return false;
		}
		const TSharedRef<FInternetAddr> Address = Sockets->CreateInternetAddr();
		bool bValid = false;
		Address->SetIp(Ip, bValid);
		Address->SetPort(Port);
		FSocket* Socket = bValid ? Sockets->CreateSocket(NAME_Stream, TEXT("PersonalUIWikiLive"), Address->GetProtocolType()) : nullptr;
		if (!Socket)
		{
			return false;
		}
		Socket->SetNonBlocking(true);
		Socket->Connect(*Address);
		const bool bConnected = Socket->Wait(ESocketWaitConditions::WaitForWrite, FTimespan::FromSeconds(Seconds)) && Socket->GetConnectionState() == SCS_Connected;
		Socket->Close();
		Sockets->DestroySocket(Socket);
		return bConnected;
	}

	/** The engine's frame work a blocking test must do itself: the tickers (the browser's message loop) and the page's own frame. */
	bool Pump(double Seconds, TFunctionRef<bool()> Done)
	{
		const double Start = FPlatformTime::Seconds();
		while (FPlatformTime::Seconds() - Start < Seconds)
		{
			FTSTicker::GetCoreTicker().Tick(0.02f);
			if (const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Wiki::WindowId))
			{
				if (const TSharedPtr<SPersonalUIWikiWindow> Content = StaticCastSharedPtr<SPersonalUIWikiWindow>(Frame->GetContent()))
				{
					Content->GetPage()->Tick(FGeometry::MakeRoot(FVector2D(990.0, 700.0), FSlateLayoutTransform()), 0.0, 0.02f);
				}
			}
			FlushRenderingCommands();
			if (Done())
			{
				return true;
			}
			FPlatformProcess::Sleep(0.02f);
		}
		return Done();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWikiLiveBrowserTest, "ACE.WikiLive.Browser",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWikiLiveBrowserTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWikiLive;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("Skipped: no renderer (-nullrhi); the browser needs one."));
		return true;
	}
	if (!CanReach(TEXT("10.0.0.2"), 8080, 3.0))
	{
		AddInfo(TEXT("Skipped: the test wiki at 10.0.0.2:8080 cannot be reached."));
		return true;
	}
	PersonalUIWikiTests::FOptionScope Scope;
	PersonalUIWikiTests::FMapScope Map(TEXT("WikiLive"));
	Wiki::ResetPageForTests();
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT
	{
		Wiki::CloseWindow(TEXT("test"));
		Wiki::ResetPageForTests();
		FPersonalNewInterface::SetActive(bWasActive);
		PersonalUIScale::SetTestStep(0);
	};
	PersonalUIScale::SetTestStep(100);
	const FString Home = TEXT("http://10.0.0.2:8080/wiki/Home");
	const int32 MadeBefore = PersonalUIWikiBrowser::NumMade();
	Wiki::SetOn(true, TEXT("test"));
	Wiki::SetAddressText(Home, TEXT("test"));
	Wiki::Tick();
	TestEqual(TEXT("the option on, the window not opened: no browser is made"), PersonalUIWikiBrowser::NumMade(), MadeBefore);
	Wiki::OpenWindow(TEXT("test"));
	const TSharedPtr<IWebBrowserWindow> Browser = Wiki::Browser();
	if (!TestTrue(TEXT("the first open makes a real browser"), Wiki::IsWindowOpen() && Browser.IsValid() && PersonalUIWikiBrowser::NumMade() == MadeBefore + 1 && PersonalUIWikiBrowser::IsModuleLoaded()))
	{
		return false;
	}
	// Plain http to the private address loads.
	const bool bLoaded = Pump(40.0, [&Browser] { return Browser->GetDocumentLoadingState() == EWebBrowserDocumentState::Completed && !Browser->IsLoading(); });
	TestTrue(FString::Printf(TEXT("the Home page loads (%s, '%s')"), *Wiki::PageUrl(), *Browser->GetTitle()), bLoaded && Wiki::PageUrl() == Home && Browser->GetTitle().Contains(TEXT("ACCPP Wiki")));
	TestTrue(TEXT("the page draws: the browser has a picture"), Pump(10.0, [&Browser] { return Browser->GetTexture(false) != nullptr; }));
	// Only the wiki, in the real browser: the page itself asks for a picture, a frame and a navigation on another private host.
	const int32 Refused = Wiki::NumRefused(), Emptied = Wiki::NumAnsweredEmpty();
	if (GEngine)
	{
		GEngine->Exec(nullptr, TEXT("personal.UI.Wiki probe"));
	}
	Pump(6.0, [Refused, Emptied] { return Wiki::NumRefused() >= Refused + 2 && Wiki::NumAnsweredEmpty() >= Emptied + 1; });
	TestTrue(FString::Printf(TEXT("a frame and a navigation to another host are refused (%d)"), Wiki::NumRefused() - Refused), Wiki::NumRefused() >= Refused + 2);
	TestTrue(FString::Printf(TEXT("a picture from another host is answered empty (%d)"), Wiki::NumAnsweredEmpty() - Emptied), Wiki::NumAnsweredEmpty() >= Emptied + 1);
	Pump(1.0, [] { return false; });
	TestTrue(TEXT("and the page stays where it was"), Wiki::PageUrl() == Home);
	// A link on the wiki is followed; Back comes back.
	Browser->LoadURL(TEXT("http://10.0.0.2:8080/wiki/Holtburg"));
	TestTrue(TEXT("another page of the wiki loads"), Pump(40.0, [&Browser] { return Wiki::PageUrl().EndsWith(TEXT("/Holtburg")) && !Browser->IsLoading(); }));
	TestTrue(TEXT("then there is a page to go back to"), Pump(3.0, [] { return Wiki::CanGoBack(); }));
	Wiki::GoBack();
	TestTrue(TEXT("Back goes back to Home"), Pump(20.0, [&Home] { return Wiki::PageUrl() == Home; }));
	// The page's size in the real browser: the device pixel ratio the page sees is Interface Scale times the page's size, the page is
	// laid out again in that many css px, and a change needs no new browser and keeps the page's place.
	{
		auto Ask = [] 
		{
			const int32 Before = Wiki::Probe().Serial;
			Wiki::AskProbe();
			return Pump(6.0, [Before] { return Wiki::Probe().Serial > Before; });
		};
		const int32 Made = PersonalUIWikiBrowser::NumMade();
		TestTrue(TEXT("the page answers"), Ask());
		const FPersonalUIWikiProbe First = Wiki::Probe();
		TestTrue(FString::Printf(TEXT("at first (125%%): device pixel ratio %.3f, inner width %d css px for 990 px"), First.DevicePixelRatio, First.InnerWidth),
			FMath::IsNearlyEqual(First.DevicePixelRatio, 1.25, 0.01) && FMath::Abs(First.InnerWidth - 792) <= 1);
		Browser->ExecuteJavascript(TEXT("window.scrollTo(0,300);"));
		Pump(1.0, [] { return false; });
		Wiki::SetPageSize(150, TEXT("test"));
		Pump(2.0, [] { return false; });
		TestTrue(TEXT("the page answers at 150%"), Ask());
		const FPersonalUIWikiProbe Larger = Wiki::Probe();
		TestTrue(FString::Printf(TEXT("150%%: device pixel ratio %.3f, inner width %d css px, scrolled %d css px, the same browser on its page"), Larger.DevicePixelRatio, Larger.InnerWidth, Larger.ScrollY),
			FMath::IsNearlyEqual(Larger.DevicePixelRatio, 1.5, 0.01) && FMath::Abs(Larger.InnerWidth - 660) <= 1 && PersonalUIWikiBrowser::NumMade() == Made && Wiki::Browser() == Browser && Wiki::PageUrl() == Home);
		AddInfo(FString::Printf(TEXT("the page's place after the change: scrolled %d css px (300 before)"), Larger.ScrollY));
		TestTrue(TEXT("the page's place on the page is kept (about)"), Larger.ScrollY > 150 && Larger.ScrollY < 450);
		Wiki::SetPageSize(100, TEXT("test"));
		Pump(2.0, [] { return false; });
		TestTrue(TEXT("the page answers at 100%"), Ask());
		TestTrue(FString::Printf(TEXT("100%%: device pixel ratio %.3f, inner width %d css px"), Wiki::Probe().DevicePixelRatio, Wiki::Probe().InnerWidth),
			FMath::IsNearlyEqual(Wiki::Probe().DevicePixelRatio, 1.0, 0.01) && FMath::Abs(Wiki::Probe().InnerWidth - 990) <= 1 && PersonalUIWikiBrowser::NumMade() == Made);
		Wiki::ResetPageSize(TEXT("test"));
		Pump(1.0, [] { return false; });
	}
	// Closed: the page is kept. The option off: it is let go.
	Wiki::CloseWindow(TEXT("test"));
	TestTrue(TEXT("closed: the page is kept"), Wiki::Browser() == Browser);
	Wiki::SetOn(false, TEXT("test"));
	Wiki::Tick();
	TestTrue(TEXT("the option off: the page is let go"), !Wiki::Browser().IsValid());
	return true;
}
#endif
