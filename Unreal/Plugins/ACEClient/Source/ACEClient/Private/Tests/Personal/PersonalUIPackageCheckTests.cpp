#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Interfaces/IPluginManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISelfRatings.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, package check (2026-12-02): every picture the texture list names is in the client's own folder (the package's data check
 * compares that folder with the package); the Ratings rows' quiet reply that comes after the last Backpack page closed opens no examine
 * window. No client and no renderer.
 */
namespace PersonalUIPackageCheckTests
{
	constexpr int32 Self = 0x50000001;

	/** The new interface on at 100%, the Ratings rows in test mode, the examine window with a test env, an empty Backpack snapshot. */
	struct FFixture
	{
		int32 Wanted = 0;
		uint64 Serial = 100;
		PersonalUIExamine::FTestEnv Env;
		FPersonalUIBackpackSnapshot Snapshot;

		explicit FFixture(const TCHAR* Name)
		{
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json")));
			FPersonalUIStyle::SetDataDirForTests(FString());
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
			Env.SelectedObject = [] { return 0; };
			Env.RequestGuid = [this] { return Wanted; };
			Env.RequestSerial = [this] { return Serial; };
			PersonalUIExamine::SetEnvForTests(&Env);
			PersonalUISelfRatings::SetTestMode(true, Self);
			PersonalUIBackpack::SetSnapshotForTests(&Snapshot);
		}
		~FFixture()
		{
			PersonalUIExamine::Close(TEXT("test"));
			PersonalUIExamine::SetEnvForTests(nullptr);
			PersonalUISelfRatings::SetTestMode(false);
			PersonalUIBackpack::SetSnapshotForTests(nullptr);
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
		}
	};

	/** A Backpack page opens (it asks quietly) and closes, the last one. */
	void OpenAndCloseLastPage(FAutomationTestBase& Test)
	{
		TSharedPtr<SPersonalUIBackpackPage> Page = PersonalUIBackpack::MakePage();
		Test.TestTrue(TEXT("the page opened: the quiet request is out"), PersonalUISelfRatings::IsQuietReply(Self));
		Page.Reset();
		Test.TestEqual(TEXT("no page open"), PersonalUIBackpack::Pages().Num(), 0);
		Test.TestTrue(TEXT("the last page closed: the skip is kept"), PersonalUISelfRatings::IsQuietReply(Self));
		Test.TestTrue(TEXT("and the wait ticks with no page open"), PersonalUISelfRatings::IsWaitTickingForTests());
	}

	FACEAppraisalInfo ReplyAboutSelf(int32 DamageRating)
	{
		FACEAppraisalInfo Info;
		Info.ObjectGuid = Self;
		Info.bIsCreature = true;
		Info.DamageRating = DamageRating;
		return Info;
	}

	/** One reply, both handlers, in the order the session may call them. */
	void Reply(const FACEAppraisalInfo& Info, bool bExamineFirst)
	{
		if (bExamineFirst)
		{
			PersonalUIExamine::HandleAppraisal(Info);
			PersonalUISelfRatings::HandleAppraisal(Info, Self);
		}
		else
		{
			PersonalUISelfRatings::HandleAppraisal(Info, Self);
			PersonalUIExamine::HandleAppraisal(Info);
		}
	}
}

// Step 4: every piece in the client's Data/Personal/UI/Textures/manifest.json has its picture in the client's own folder at every step the
// manifest lists. The client's folder, not the theme folder the picture tests read.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackageCheckManifestTest, "ACE.Personal.UI.PackageCheck.ManifestPiecesInClientFolder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackageCheckManifestTest::RunTest(const FString& Parameters)
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ACEClient"));
	if (!TestTrue(TEXT("the ACEClient plugin"), Plugin.IsValid()))
	{
		return false;
	}
	const FString Dir = Plugin->GetBaseDir() / TEXT("Data/Personal/UI/Textures");
	FString Json;
	TSharedPtr<FJsonObject> Root;
	if (!TestTrue(TEXT("the client's manifest.json reads"), FFileHelper::LoadFileToString(Json, *(Dir / TEXT("manifest.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) && Root.IsValid()))
	{
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* StepValues = nullptr;
	const TSharedPtr<FJsonObject>* Pieces = nullptr;
	if (!TestTrue(TEXT("it lists steps and pieces"), Root->TryGetArrayField(TEXT("steps"), StepValues) && Root->TryGetObjectField(TEXT("pieces"), Pieces)))
	{
		return false;
	}
	TArray<int32> Steps;
	for (const TSharedPtr<FJsonValue>& Value : *StepValues)
	{
		Steps.Add(int32(Value->AsNumber()));
	}
	TestTrue(TEXT("at least one step"), Steps.Num() > 0);
	TestTrue(TEXT("at least one piece"), (*Pieces)->Values.Num() > 0);
	int32 Checked = 0;
	TArray<FString> Missing;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Piece : (*Pieces)->Values)
	{
		for (const int32 Step : Steps)
		{
			const FString Path = Dir / FString::Printf(TEXT("%d/%s.png"), Step, *Piece.Key);
			++Checked;
			if (!FPaths::FileExists(Path))
			{
				Missing.Add(FString::Printf(TEXT("%d/%s.png"), Step, *Piece.Key));
			}
		}
	}
	for (int32 N = 0; N < FMath::Min(Missing.Num(), 20); ++N)
	{
		AddError(FString::Printf(TEXT("not in the client's folder: %s"), *Missing[N]));
	}
	TestEqual(TEXT("pictures missing from the client's folder"), Missing.Num(), 0);
	AddInfo(FString::Printf(TEXT("%d pieces at %d steps: %d pictures"), (*Pieces)->Values.Num(), Steps.Num(), Checked));
	return true;
}

// Step 6: the last Backpack page closes and the quiet reply comes after it (within its 10 s): it fills the rows and opens no examine window,
// also when the window's other filters let it through. Both orders the session may call the two handlers in.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackageCheckLateReplyTest, "ACE.Personal.UI.PackageCheck.RatingsLateReplyOpensNothing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackageCheckLateReplyTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPackageCheckTests;
	FFixture Fixture(TEXT("PackageCheckLateReply"));
	for (const bool bExamineFirst : {true, false})
	{
		const TCHAR* Order = bExamineFirst ? TEXT("examine's handler first") : TEXT("the rows' handler first");
		PersonalUISelfRatings::SetTestMode(true, Self);
		PersonalUIExamine::SetEnvForTests(&Fixture.Env);
		OpenAndCloseLastPage(*this);
		// Frames pass with no page open, under the timeout.
		PersonalUISelfRatings::AdvanceTimeForTests(4.0);
		PersonalUISelfRatings::WaitTick();
		TestTrue(FString::Printf(TEXT("%s: 4 s later the skip is still kept"), Order), PersonalUISelfRatings::IsQuietReply(Self));
		const FACEAppraisalInfo Info = ReplyAboutSelf(bExamineFirst ? 5 : 6);
		Reply(Info, bExamineFirst);
		TestFalse(FString::Printf(TEXT("%s: the late quiet reply opens no examine window"), Order), PersonalUIExamine::IsOpen());
		TestEqual(FString::Printf(TEXT("%s: it fills the rows"), Order), PersonalUISelfRatings::RowText(0), FString::FromInt(Info.DamageRating));
		PersonalUISelfRatings::WaitTick();
		TestFalse(FString::Printf(TEXT("%s: then nothing left to skip"), Order), PersonalUISelfRatings::IsQuietReply(Self));
		// The same reply with no skip opens the window: the other filters let it through.
		PersonalUIExamine::HandleAppraisal(Info);
		TestTrue(FString::Printf(TEXT("%s: a reply not skipped opens the window"), Order), PersonalUIExamine::IsOpen());
		PersonalUIExamine::Close(TEXT("test"));
	}
	return true;
}

// Step 6: the last page closes, the player examines themselves while the quiet request is out, both replies come: the window opens once,
// on the player's own reply.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackageCheckSelfExamineTest, "ACE.Personal.UI.PackageCheck.RatingsSelfExamineAfterLastPageOpensOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackageCheckSelfExamineTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPackageCheckTests;
	FFixture Fixture(TEXT("PackageCheckSelfExamine"));
	for (const bool bExamineFirst : {true, false})
	{
		const TCHAR* Order = bExamineFirst ? TEXT("examine's handler first") : TEXT("the rows' handler first");
		PersonalUISelfRatings::SetTestMode(true, Self);
		PersonalUIExamine::SetEnvForTests(&Fixture.Env);
		Fixture.Wanted = 0;
		OpenAndCloseLastPage(*this);
		// The player examines themselves.
		Fixture.Wanted = Self;
		++Fixture.Serial;
		const FACEAppraisalInfo Info = ReplyAboutSelf(bExamineFirst ? 7 : 8);
		int32 Opens = 0;
		Reply(Info, bExamineFirst);
		Opens += PersonalUIExamine::IsOpen() ? 1 : 0;
		TestFalse(FString::Printf(TEXT("%s: the quiet reply (first) opens nothing"), Order), PersonalUIExamine::IsOpen());
		Reply(Info, bExamineFirst);
		TestTrue(FString::Printf(TEXT("%s: the player's own reply opens the window"), Order), PersonalUIExamine::IsOpen());
		TestEqual(FString::Printf(TEXT("%s: it shows oneself"), Order), PersonalUIExamine::Shown().Guid, Self);
		Opens += PersonalUIExamine::IsOpen() ? 1 : 0;
		TestEqual(FString::Printf(TEXT("%s: opened once"), Order), Opens, 1);
		PersonalUISelfRatings::WaitTick();
		TestFalse(FString::Printf(TEXT("%s: nothing left to skip"), Order), PersonalUISelfRatings::IsQuietReply(Self));
		PersonalUIExamine::Close(TEXT("test"));
	}
	return true;
}

// Step 6: the last page closes and no reply comes: the wait (with no page open) drops the skip after the timeout, and the request with it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPackageCheckTimeoutTest, "ACE.Personal.UI.PackageCheck.RatingsNoReplyTimesOut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPackageCheckTimeoutTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPackageCheckTests;
	FFixture Fixture(TEXT("PackageCheckTimeout"));
	OpenAndCloseLastPage(*this);
	PersonalUISelfRatings::AdvanceTimeForTests(9.5);
	PersonalUISelfRatings::WaitTick();
	TestTrue(TEXT("9.5 s with no reply: the skip is kept"), PersonalUISelfRatings::IsQuietReply(Self));
	PersonalUISelfRatings::AdvanceTimeForTests(1.0);
	PersonalUISelfRatings::WaitTick();
	TestFalse(TEXT("10.5 s with no reply: the skip is gone"), PersonalUISelfRatings::IsQuietReply(Self));
	TestTrue(TEXT("and the request with it"), PersonalUISelfRatings::Describe().Contains(TEXT("request none")));
	// A self-examine after that opens its window on the first reply.
	Fixture.Wanted = Self;
	++Fixture.Serial;
	PersonalUIExamine::HandleAppraisal(ReplyAboutSelf(9));
	TestTrue(TEXT("a self-examine after the timeout opens its window"), PersonalUIExamine::IsOpen());
	// The next quiet request can go.
	PersonalUISelfRatings::Request(TEXT("test: the page opened again"));
	TestEqual(TEXT("a new request is sent"), PersonalUISelfRatings::RequestsSentForTests(), 2);
	return true;
}
#endif
