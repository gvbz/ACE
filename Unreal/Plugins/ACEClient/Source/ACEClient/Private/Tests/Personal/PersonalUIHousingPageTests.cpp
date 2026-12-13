#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Brushes/SlateColorBrush.h"
#include "Misc/ScopeExit.h"
#include "Mods/ACEWaypoint.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUICharacterModel.h"
#include "Personal/UI/PersonalUICoordinateLink.h"
#include "Personal/UI/PersonalUIHousePage.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapPage.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWorld.h"

/**
 * Housing windows (plan 45, 2026-12-09): the World section's House page (its rows and their rules against fixed times, the link, House
 * Recall) and its pictures in the three states (with the chat tests' setup: the main menu window). Pictures go to
 * Saved/Automation/PersonalUI/Housing/<step>/<name>.png.
 */
namespace PersonalUIHousingPageTests
{
	int32 Px(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	bool SameColor(const FLinearColor& A, const FLinearColor& B)
	{
		return A.Equals(B, 0.01f);
	}

	/** The desk for a test: its own windows file, the new interface on. */
	struct FDesk
	{
		explicit FDesk(const TCHAR* Name)
		{
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json")));
			FPersonalNewInterface::SetActive(true);
		}
		~FDesk()
		{
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
		}
	};

	PersonalUIHousing::FFacts Owned(bool bPaid)
	{
		using namespace PersonalUIHousing;
		FFacts F;
		F.bQueried = true;
		F.bOwned = true;
		F.Type = 1;
		F.BuyTime = 1796839860;
		F.RentTime = F.BuyTime;
		F.Purchased = F.BuyTime;
		auto Pay = [](int32 Required, int32 Paid, const TCHAR* Name, const TCHAR* Plural)
		{
			FACEHousePayment P;
			P.Required = Required;
			P.Paid = Paid;
			P.Name = Name;
			P.PluralName = Plural;
			return P;
		};
		F.Buy = {Pay(300000, 0, TEXT("Pyreal"), TEXT("Pyreals")), Pay(1, 0, TEXT("Writ of Refuge"), TEXT("Writs of Refuge")), Pay(1, 0, TEXT("Littoral Siraluun Claw"), TEXT(""))};
		F.Rent = {Pay(30000, bPaid ? 30000 : 0, TEXT("Pyreal"), TEXT("Pyreals"))};
		F.bHasLocation = true;
		F.Coordinates = FVector2D(29.1, 48.0);
		F.LocationText = TEXT("48.0N, 29.1E");
		return F;
	}

	PersonalUIHousing::FFacts NoHouse(int64 Purchased)
	{
		PersonalUIHousing::FFacts F;
		F.bQueried = true;
		F.Purchased = Purchased;
		return F;
	}

	FString Date(int64 T)
	{
		return FString::Printf(TEXT("t%lld"), T);
	}

	const FSlateColorBrush& Ground()
	{
		static const FSlateColorBrush Brush(FLinearColor(FColor(0x30, 0x30, 0x34)));
		return Brush;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The House page

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHousingPageTest, "ACE.Personal.UI.Housing.Page",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHousingPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHousingPageTests;
	using namespace PersonalUIHousing;
	const int64 Day = 86400;
	auto Value = [](const FPage& P, const FString& Heading, const FString& Label, int64* Time = nullptr) -> FString
	{
		for (const TArray<FGroup>* Side : {&P.Left, &P.Right})
		{
			for (const FGroup& G : *Side)
			{
				for (const FRow& R : G.Rows)
				{
					if (G.Heading == Heading && R.Label == Label)
					{
						if (Time) *Time = R.Time;
						return R.ValueText();
					}
				}
			}
		}
		return TEXT("(none)");
	};
	// Owned and paid, ten days after the purchase.
	FFacts F = Owned(true);
	const int64 Now = F.BuyTime + 10 * Day;
	FPage P = PageFor(F, Now, &Date);
	int64 T = 0;
	TestEqual(TEXT("paid: Type"), Value(P, TEXT("House"), TEXT("Type")), FString(TEXT("Cottage")));
	TestEqual(TEXT("paid: Location (the outdoor cell's text)"), Value(P, TEXT("House"), TEXT("Location")), FString(TEXT("48.0N, 29.1E")));
	TestTrue(TEXT("paid: Location is a link"), P.Left[0].Rows[1].bLink);
	TestTrue(TEXT("paid: Bought (the purchase time)"), Value(P, TEXT("House"), TEXT("Bought"), &T) == Date(F.BuyTime) && T == F.BuyTime);
	TestEqual(TEXT("paid: Purchase Price: Pyreals"), Value(P, TEXT("Purchase Price"), TEXT("Pyreals")), FString(TEXT("300,000")));
	TestEqual(TEXT("paid: Purchase Price: Writ of Refuge (singular for one)"), Value(P, TEXT("Purchase Price"), TEXT("Writ of Refuge")), FString(TEXT("1")));
	TestEqual(TEXT("paid: Maintenance: Pyreals"), Value(P, TEXT("Maintenance"), TEXT("Pyreals")), FString(TEXT("30,000 / 30,000")));
	TestEqual(TEXT("paid: Status"), Value(P, TEXT("Maintenance"), TEXT("Status")), FString(TEXT("Paid for This Period")));
	TestTrue(TEXT("paid: Period Ends: the rent time plus 30 days"), Value(P, TEXT("Maintenance"), TEXT("Period Ends"), &T) != TEXT("(none)") && T == F.RentTime + 30 * Day);
	TestTrue(TEXT("paid: Next Due: plus two periods"), Value(P, TEXT("Maintenance"), TEXT("Next Due"), &T) != TEXT("(none)") && T == F.RentTime + 60 * Day);
	TestEqual(TEXT("paid: no Pay By"), Value(P, TEXT("Maintenance"), TEXT("Pay By")), FString(TEXT("(none)")));
	TestTrue(TEXT("paid: Next Purchase: Landscape House the purchase plus 30 days while ahead"), Value(P, TEXT("Next Purchase"), TEXT("Landscape House"), &T) != TEXT("(none)") && T == F.Purchased + 30 * Day);
	TestEqual(TEXT("paid: Next Purchase: Apartment"), Value(P, TEXT("Next Purchase"), TEXT("Apartment")), FString(TEXT("After Abandoning")));
	TestTrue(TEXT("paid: House Recall available"), P.bRecall);
	P = PageFor(F, F.Purchased + 31 * Day, &Date);
	TestEqual(TEXT("after the 30 days: Landscape House After Abandoning"), Value(P, TEXT("Next Purchase"), TEXT("Landscape House")), FString(TEXT("After Abandoning")));
	// Owned and not paid.
	F = Owned(false);
	P = PageFor(F, Now, &Date);
	TestEqual(TEXT("not paid: the paid amount and the required"), Value(P, TEXT("Maintenance"), TEXT("Pyreals")), FString(TEXT("0 / 30,000")));
	TestTrue(TEXT("not paid: the paid amount yellow, the rest green"), SameColor(P.Right[0].Rows[0].Value[0].Color, Yellow()) && SameColor(P.Right[0].Rows[0].Value[1].Color, Green()));
	TestEqual(TEXT("not paid: Status"), Value(P, TEXT("Maintenance"), TEXT("Status")), FString(TEXT("Not Paid")));
	TestTrue(TEXT("not paid: Pay By the period's end, yellow"), Value(P, TEXT("Maintenance"), TEXT("Pay By"), &T) != TEXT("(none)") && T == F.RentTime + 30 * Day);
	TestEqual(TEXT("not paid: no Next Due"), Value(P, TEXT("Maintenance"), TEXT("Next Due")), FString(TEXT("(none)")));
	// Maintenance free.
	F = Owned(false);
	F.Rent.Reset();
	F.bMaintenanceFree = true;
	P = PageFor(F, Now, &Date);
	TestEqual(TEXT("maintenance free: Status"), Value(P, TEXT("Maintenance"), TEXT("Status")), FString(TEXT("Maintenance Free")));
	TestTrue(TEXT("maintenance free: no date rows"), Value(P, TEXT("Maintenance"), TEXT("Period Ends")) == TEXT("(none)") && Value(P, TEXT("Maintenance"), TEXT("Next Due")) == TEXT("(none)"));
	// An apartment: no Location row; the period 90 days.
	F = Owned(true);
	F.Type = 4;
	F.bHasLocation = false;
	P = PageFor(F, Now, &Date);
	TestEqual(TEXT("apartment: Type"), Value(P, TEXT("House"), TEXT("Type")), FString(TEXT("Apartment")));
	TestEqual(TEXT("apartment: no Location row"), Value(P, TEXT("House"), TEXT("Location")), FString(TEXT("(none)")));
	TestTrue(TEXT("apartment: Period Ends after 90 days"), Value(P, TEXT("Maintenance"), TEXT("Period Ends"), &T) != TEXT("(none)") && T == F.RentTime + 90 * Day);
	TestTrue(TEXT("apartment: Next Due after 180 days"), Value(P, TEXT("Maintenance"), TEXT("Next Due"), &T) != TEXT("(none)") && T == F.RentTime + 180 * Day);
	// No house.
	P = PageFor(NoHouse(Now - 10 * Day), Now, &Date);
	TestTrue(TEXT("no house: the line"), P.Left.Num() == 1 && P.Left[0].Rows.Num() == 1 && P.Left[0].Rows[0].Label == TEXT("You do not own a house."));
	TestTrue(TEXT("no house: Landscape House the date while the 30 days run"), Value(P, TEXT("Next Purchase"), TEXT("Landscape House"), &T) != TEXT("(none)") && T == Now + 20 * Day);
	TestEqual(TEXT("no house: Apartment Now"), Value(P, TEXT("Next Purchase"), TEXT("Apartment")), FString(TEXT("Now")));
	TestFalse(TEXT("no house: House Recall not available"), P.bRecall);
	P = PageFor(NoHouse(0), Now, &Date);
	TestEqual(TEXT("no house, never bought: Landscape House Now"), Value(P, TEXT("Next Purchase"), TEXT("Landscape House")), FString(TEXT("Now")));
	// Before the answer: empty.
	TestTrue(TEXT("before the server answers: both boxes empty"), PageFor(FFacts(), Now, &Date).Left.Num() == 0 && PageFor(FFacts(), Now, &Date).Right.Num() == 0);
	// Dates in local time, as the Information page's Born.
	TestEqual(TEXT("dates: the Information page's Born"), DateText(F.BuyTime), PersonalUICharacterModel::BornText(F.BuyTime));
	// The outdoor cell, as retail (HouseMapLocation): Gvbz's cottage's landblock and the text.
	{
		FACEHouseInfo Info;
		Info.bOwned = true;
		Info.HouseType = 1;
		Info.Position.CellId = int32(0xA3BB0020u);
		Info.Position.Location = FVector(144.0, 72.0, 0.0);
		FIntPoint Cell;
		TestTrue(TEXT("a landscape house: its cell (Gvbz's cottage's landblock A3BB)"), OutdoorCell(Info, Cell) && Cell == FIntPoint(1310, 1499));
		AddInfo(FString::Printf(TEXT("cell %d, %d: %s"), Cell.X, Cell.Y, *CellText(Cell)));
		TestEqual(TEXT("the cell's text as retail's"), CellText(FIntPoint(1310, 1499)), FString(TEXT("48.0N, 29.1E")));
		const FVector2D C = CellCoordinates(FIntPoint(1310, 1499));
		TestTrue(TEXT("the mark's coordinates: 29.1E, 48.0N"), FMath::IsNearlyEqual(C.X, 29.1, 1e-6) && FMath::IsNearlyEqual(C.Y, 48.0, 1e-6));
		Info.HouseType = 4;
		TestFalse(TEXT("an apartment: no cell"), OutdoorCell(Info, Cell));
	}

	// The page at every step: the three states, the link, House Recall.
	{
		FDesk Desk(TEXT("HousingPage"));
		ON_SCOPE_EXIT { SetFactsForTests(TOptional<FFacts>()); SetNowForTests(TOptional<int64>()); PersonalUIMapDestination::ResetForTests(); };
		SetNowForTests(Now);
		for (const int32 Step : PersonalUITestSteps::Steps())
		{
			const FString At = FString::Printf(TEXT("%d%%"), Step);
			PersonalUIScale::SetTestStep(Step);
			SetFactsForTests(Owned(true));
			const int32 Queries = QueriesSent();
			const TSharedRef<SPersonalUIHousePage> Page = SNew(SPersonalUIHousePage).WindowId(TEXT("Test"));
			Page->SlatePrepass(1.f);
			TestEqual(At + TEXT(": opening the page asks the server"), QueriesSent(), Queries + 1);
			TestEqual(At + TEXT(": paid: Status shown"), Page->ValueOf(TEXT("Maintenance"), TEXT("Status")), FString(TEXT("Paid for This Period")));
			TestTrue(At + TEXT(": the link and House Recall"), Page->GetLink().IsValid() && Page->GetLink()->GetText() == TEXT("48.0N, 29.1E") && Page->GetRecall().IsValid() && Page->GetRecall()->CanAct());
			SetFactsForTests(Owned(false));
			Page->Refresh();
			TestEqual(At + TEXT(": a new answer: built again, Not Paid"), Page->ValueOf(TEXT("Maintenance"), TEXT("Status")), FString(TEXT("Not Paid")));
			SetFactsForTests(NoHouse(0));
			Page->Refresh();
			TestTrue(At + TEXT(": no house: no link"), !Page->GetLink().IsValid() && Page->ValueOf(TEXT("Next Purchase"), TEXT("Apartment")) == TEXT("Now"));
		}
		// The link: the destination set (named House), the Map page's view centered on it; the Map page is not opened.
		PersonalUIScale::SetTestStep(100);
		SetFactsForTests(Owned(true));
		PersonalUIMapDestination::ResetForTests();
		const TSharedRef<SPersonalUIHousePage> Page = SNew(SPersonalUIHousePage).WindowId(TEXT("Test"));
		const int32 Windows = PersonalUIMenu::OpenWindows().Num();
		Page->GetLink()->Click();
		TestTrue(TEXT("the link: the destination is the house"), PersonalUIMapDestination::Has() && PersonalUIMapDestination::Get().Coordinates.Equals(FVector2D(29.1, 48.0), 1e-6)
			&& PersonalUIMapDestination::Get().Name == TEXT("House"));
		TestTrue(TEXT("the link: the Map page's view centered there"), PersonalUIWorld::Center().Equals(FVector2D(29.1, 48.0), 1e-6));
		TestEqual(TEXT("the link: the Map page is not opened"), PersonalUIMenu::OpenWindows().Num(), Windows);
		const int32 Recalls = RecallsSent();
		Recall(TEXT("test"));
		TestEqual(TEXT("House Recall: sent"), RecallsSent(), Recalls + 1);
		SetFactsForTests(NoHouse(0));
		Recall(TEXT("test"));
		TestEqual(TEXT("no house: House Recall sends nothing"), RecallsSent(), Recalls + 1);
		PersonalUIWorld::ResetForTests();
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The pictures

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHousingPagePicturesTest, "ACE.Personal.UI.Housing.PagePictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHousingPagePicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHousingPageTests;
	using namespace PersonalUIChatTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FChatWorld CW(TEXT("PersonalUIHousingPagePictures"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), CW.bOk))
	{
		return false;
	}
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	// The character near Gvbz's cottage (48.0N, 29.1E), in its landblock, for the Map page.
	FACEPosition Here;
	Here.CellId = int32(0xA3BB0000u);
	Here.Location = FVector(40.0, 150.0, 0.0);
	PersonalUIWorld::ResetForTests();
	PersonalUIMapDestination::ResetForTests();
	PersonalUIWorld::SetPlayerForTests(Here);
	PersonalUIWorld::SetDateTimeForTests(FString(TEXT("Frostfell 29, 122 P.Y.  Midsong")));
	PersonalUIAtlas::SetPathsForTests(FString(), FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIHousingPictures.atlas.json"));
	PersonalUIAtlas::WaitForTests();
	PersonalUIHousing::SetNowForTests(Owned(true).BuyTime + 10 * 86400);
	ON_SCOPE_EXIT
	{
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::CloseAll();
		PersonalUIHousing::SetFactsForTests(TOptional<PersonalUIHousing::FFacts>());
		PersonalUIHousing::SetNowForTests(TOptional<int64>());
		D.SetSaved(PersonalUIMenu::MapPageId, nullptr);
		PersonalUIMapDestination::ResetForTests();
		PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
		PersonalUIWorld::SetDateTimeForTests(TOptional<FString>());
		PersonalUIWorld::ResetForTests();
		PersonalUIAtlas::SetPathsForTests(FString(), FString());
		FPersonalUIMapSource::Get().Shutdown();
		PersonalUIScale::SetTestStep(0);
	};
	const FString Out = PictureDir() / TEXT("Housing");
	const int32 World = PersonalUIMenu::FindSection(TEXT("World"));
	const int32 HousePage = PersonalUIMenu::FindPage(World, TEXT("House"));
	TArray<FString> Made;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Px(1400.f, Step), Px(1100.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		D.Options.bUiLocked = false;
		D.Options.bSnap = false;
		const int32 M = Px(20.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		const auto Save = [&](const FString& Name, const FIntRect& Rect)
		{
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *Name), Crop(Picture, FIntRect(Rect.Min - FIntPoint(M, M), Rect.Max + FIntPoint(M, M))));
			Made.Add(FString::Printf(TEXT("%d/%s"), Step, *Name));
		};
		// The House page in its three states.
		const TPair<const TCHAR*, PersonalUIHousing::FFacts> Pages[] = {
			{TEXT("World_House_Page_Paid"), Owned(true)}, {TEXT("World_House_Page_Due"), Owned(false)}, {TEXT("World_House_Page_None"), NoHouse(0)}};
		for (const TPair<const TCHAR*, PersonalUIHousing::FFacts>& P : Pages)
		{
			PersonalUIHousing::SetFactsForTests(P.Value);
			PersonalUIMenu::CloseAll(TEXT("test"));
			for (int32 N = 1; N <= 4; ++N)
			{
				PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
			}
			const FString Id = PersonalUIMenu::OpenNew(World, HousePage, FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Px(40.f, Step), Px(40.f, Step)));
			TestTrue(At + TEXT(": the House page shows: ") + P.Key, PersonalUIWorld::PageForTests(EPersonalUIWorldPage::House).IsValid());
			Save(P.Key, D.Rect(Id));
		}

	}
	AddInfo(FString::Printf(TEXT("House page pictures (%d): %s"), Made.Num(), *FString::Join(Made, TEXT(", "))));
	return true;
}

#endif
