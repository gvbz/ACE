#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Tests/Personal/PersonalUIWikiStandIn.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/GameInstance.h"
#include "ACEDatSubsystem.h"
#include "Tests/ACETestDatDirectory.h"
#include "Personal/UI/PersonalUIBarber.h"
#include "Personal/UI/PersonalUIDatArt.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/** Layout dump: the barber (the game's own pictures for its controls, from the DAT files) and the wiki window's frame (a still stand-in page). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpDatTest, "PersonalDump.UILayouts.Dat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpDatTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	if (!CanDraw(*this))
	{
		return true;
	}
	FFixture Fixture(TEXT("Dat"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	auto* GI = NewObject<UGameInstance>();
	auto* Dat = NewObject<UACEDatSubsystem>(GI);
	if (!TestTrue(TEXT("the DAT files"), Dat->LoadDatDirectory(ACETestDatDirectory())) || !Dat->GetPortalDat())
	{
		return false;
	}
	PersonalUIDatArt::SetResolverForTests(Dat->GetTextureResolver());
	ON_SCOPE_EXIT { PersonalUIDatArt::SetResolverForTests(nullptr); Dat->Deinitialize(); };

	// The barber: a male of the Shadowbound heritage, from the model's own profile.
	FACECharacterCreation Base;
	FString Error;
	if (!TestTrue(TEXT("the character creation data"), Base.Load(*Dat->GetPortalDat(), Error)))
	{
		return false;
	}
	Base.SelectHeritage(10);
	Base.SelectSex(1);
	const FACEBarberProfile Profile = Base.MakeBarberProfile();
	PersonalUIBarber::FTestEnv Env;
	Env.Read = [&](FACEBarberProfile& P, uint32& H, uint32& G, uint32& R) { P = Profile; H = 10; G = 1; R = 1; return true; };
	Env.Finish = [](const FACEBarberProfile&) { return true; };
	Env.Load = [&](FACECharacterCreation& Model, FACECharacterCreation& Strings)
	{
		FString E;
		const bool bOk = Model.Load(*Dat->GetPortalDat(), E);
		Strings.LoadStrings(Dat->GetDatDirectory(), 0x23000001);
		return bOk;
	};
	PersonalUIBarber::SetEnvForTests(&Env);
	ON_SCOPE_EXIT { PersonalUIBarber::SetEnvForTests(nullptr); PersonalUIBarber::Reset(); };

	for (const int32 Scale : Scales())
	{
		const FIntPoint Screen = SetStep(Scale, FVector2D(1300.0, 1000.0));
		const FIntPoint At(PersonalUISizes::CssPx(40.f, Scale), PersonalUISizes::CssPx(40.f, Scale));
		PersonalUIWindows::CloseAll();
		PersonalUIBarber::Reset();
		PersonalUIBarber::Tick(0.f);
		if (PersonalUIWindows::IsOpen(PersonalUIBarber::WindowId))
		{
			D.MoveTo(PersonalUIBarber::WindowId, At);
			if (const TSharedPtr<SPersonalUIBarber> Opened = SPersonalUIBarber::FindIn(PersonalUIWindows::Find(PersonalUIBarber::WindowId)->GetContent()))
			{
				Opened->Refresh(true);
			}
			DumpDesk(*this, TEXT("barber"), TEXT("window"), Scale, PersonalUIBarber::WindowId, Screen);
		}
		else
		{
			AddError(TEXT("the barber did not open"));
		}
		PersonalUIBarber::Reset();
		PersonalUIWindows::CloseAll();
	}

	// The wiki window's frame, with a still stand-in for the page.
	{
		using PersonalUIWikiTests::FMapScope;
		using PersonalUIWikiTests::FOptionScope;
		using PersonalUIWikiTests::FStandInScope;
		FOptionScope Options;
		FMapScope Map(TEXT("LayoutDumpWiki"));
		FStandInScope StandIn;
		for (const int32 Scale : Scales())
		{
			const FIntPoint Screen = SetStep(Scale, FVector2D(1200.0, 900.0));
			PersonalUIWindows::CloseAll();
			PersonalUIWiki::SetOn(true, TEXT("test"));
			PersonalUIWindows::Forget(PersonalUIWiki::WindowId);
			PersonalUIWiki::OpenWindow(TEXT("test"));
			D.MoveTo(PersonalUIWiki::WindowId, FIntPoint(PersonalUISizes::CssPx(60.f, Scale), PersonalUISizes::CssPx(60.f, Scale)));
			DumpDesk(*this, TEXT("wiki"), TEXT("window"), Scale, PersonalUIWiki::WindowId, Screen);
		}
		PersonalUIWindows::CloseAll();
	}
	return true;
}
#endif
