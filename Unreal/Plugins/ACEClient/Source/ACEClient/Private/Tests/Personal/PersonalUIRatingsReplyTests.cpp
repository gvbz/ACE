#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalUISelfRatings.h"

/**
 * New interface, Ratings reply (2026-12-02): on ace-test the reply to the quiet appraisal of oneself came within the frame the Backpack
 * page was built in, before the page's first Tick, which was the only place the rows started listening to the session: the reply was
 * not heard and the rows stayed on the dash. No client and no renderer.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRatingsReplyBeforeTickTest, "ACE.Personal.UI.RatingsReply.ReplyBeforeFirstTickFillsRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRatingsReplyBeforeTickTest::RunTest(const FString& Parameters)
{
	constexpr int32 Self = 0x50000001;
	PersonalUISelfRatings::SetTestMode(true, Self);
	const TSharedPtr<FACESession> Session = MakeShared<FACESession>();
	ON_SCOPE_EXIT { PersonalUISelfRatings::SetTestMode(false); };
	PersonalUISelfRatings::SetSessionForTests(Session);

	// The page opens and asks; the session answers at once, with no Tick in between.
	PersonalUISelfRatings::Request(TEXT("test: the page opened"));
	TestEqual(TEXT("one request sent"), PersonalUISelfRatings::RequestsSentForTests(), 1);
	FACEAppraisalInfo Info;
	Info.ObjectGuid = Self;
	Info.bIsCreature = true;
	Info.bSuccess = true;
	Info.DamageRating = 3;
	Info.CritDamageResistRating = 2;
	Session->OnAppraisal.Broadcast(Info);
	TestEqual(TEXT("the reply before the first Tick fills Damage"), PersonalUISelfRatings::RowText(0), FString(TEXT("3")));
	TestEqual(TEXT("and Damage Resist (left out: 0)"), PersonalUISelfRatings::RowText(1), FString(TEXT("0")));
	TestEqual(TEXT("and Critical Damage Reduction"), PersonalUISelfRatings::RowText(3), FString(TEXT("2")));
	TestTrue(TEXT("the request is answered"), PersonalUISelfRatings::Describe().Contains(TEXT("request none")));
	PersonalUISelfRatings::WaitTick();
	TestFalse(TEXT("nothing left to skip after it"), PersonalUISelfRatings::IsQuietReply(Self));

	// The next request (worn items changed) is heard the same way.
	PersonalUISelfRatings::OnWornChanged();
	TestEqual(TEXT("a second request sent"), PersonalUISelfRatings::RequestsSentForTests(), 2);
	Info.DamageRating = 4;
	Session->OnAppraisal.Broadcast(Info);
	TestEqual(TEXT("its reply fills the rows"), PersonalUISelfRatings::RowText(0), FString(TEXT("4")));
	TestTrue(TEXT("and answers it"), PersonalUISelfRatings::Describe().Contains(TEXT("request none")));
	return true;
}
#endif
