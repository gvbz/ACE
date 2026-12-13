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
#include "Personal/UI/PersonalUIHousePage.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapMarks.h"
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
 * Housing windows (plan 45, 2026-12-09): the house mark of the Map page (its facts and its place among the marks) and its picture on the
 * built Map page (with the chat tests' setup and the DAT files). Pictures go to Saved/Automation/PersonalUI/Housing/<step>/<name>.png.
 */
namespace PersonalUIHousingMapTests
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
// The Map page's house mark

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHousingMapMarkTest, "ACE.Personal.UI.Housing.MapMark",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHousingMapMarkTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHousingMapTests;
	using namespace PersonalUIHousing;
	ON_SCOPE_EXIT { SetFactsForTests(TOptional<FFacts>()); };
	SetFactsForTests(Owned(true));
	FVector2D At;
	TestTrue(TEXT("a landscape house owned: the mark at its cell"), MapMark(At) && At.Equals(FVector2D(29.1, 48.0), 1e-6));
	FFacts Apartment = Owned(true);
	Apartment.Type = 4;
	SetFactsForTests(Apartment);
	TestFalse(TEXT("an apartment: no mark"), MapMark(At));
	SetFactsForTests(NoHouse(0));
	TestFalse(TEXT("no house: no mark"), MapMark(At));
	// The marks: the house named House, outdoors, with no Show box of its own (towns and portals off too), not in a dungeon.
	FPersonalUIMapMarkOptions O;
	O.bTowns = false;
	O.bPortals = false;
	O.House = FVector2D(29.1, 48.0);
	TArray<FPersonalUIMapMark> Marks;
	PersonalUIMapMarks::Collect(O, {}, {}, Marks);
	TestTrue(TEXT("the house mark, named House"), Marks.Num() == 1 && Marks[0].Kind == EPersonalUIMapMark::House && Marks[0].Name == TEXT("House") && Marks[0].Map.Equals(FVector2D(29.1, 48.0)));
	O.bDungeon = true;
	PersonalUIMapMarks::Collect(O, {}, {}, Marks);
	TestEqual(TEXT("in a dungeon's layout: no house mark"), Marks.Num(), 0);
	O.bDungeon = false;
	O.Filter = TEXT("Holtburg");
	PersonalUIMapMarks::Collect(O, {}, {}, Marks);
	TestEqual(TEXT("the name filter: as every mark"), Marks.Num(), 0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The picture

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHousingMapPicturesTest, "ACE.Personal.UI.Housing.MapPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHousingMapPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHousingMapTests;
	using namespace PersonalUIChatTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FChatWorld CW(TEXT("PersonalUIHousingMapPictures"));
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
	const int32 MapPage = PersonalUIMenu::FindPage(World, TEXT("Map"));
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
		// The Map page with the house mark (the character at the house; the label with Labels on).
		{
			PersonalUIHousing::SetFactsForTests(Owned(true));
			PersonalUIMenu::CloseAll(TEXT("test"));
			for (int32 N = 1; N <= 4; ++N)
			{
				PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
			}
			D.SetSaved(PersonalUIMenu::MapPageId, nullptr);
			PersonalUIWorld::CenterOnCharacter(TEXT("test"));
			PersonalUIWorld::SetZoomMeters(false, PersonalUIWorld::DefaultZoomMeters, nullptr);
			const FString Id = PersonalUIMenu::OpenNew(World, MapPage, FString(), TEXT("test"));
			D.MoveTo(Id, FIntPoint(Px(40.f, Step), Px(40.f, Step)));
			FPersonalUIMapSource& Source = FPersonalUIMapSource::Get();
			const double Start = FPlatformTime::Seconds();
			while (FPlatformTime::Seconds() - Start < 180.0)
			{
				Render(Root, Screen);
				Source.Tick();
				if (Source.FarTexture() != nullptr && !Source.IsLoading(SPersonalUIMapSurface::ViewName()))
				{
					break;
				}
				FPlatformProcess::Sleep(0.005f);
			}
			const TSharedPtr<SPersonalUIMapPage> Map = StaticCastSharedPtr<SPersonalUIMapPage>(PersonalUIWorld::PageForTests(EPersonalUIWorldPage::Map));
			const bool bHouse = Map && Map->GetSurface() && Map->GetSurface()->GetMarks().ContainsByPredicate([](const FPersonalUIMapMark& Mk) { return Mk.Kind == EPersonalUIMapMark::House; });
			TestTrue(At + TEXT(": the Map page has the house mark"), bHouse);
			Save(TEXT("World_Map_HouseMark"), D.Rect(Id));
			PersonalUIMenu::CloseAll(TEXT("test"));
		}
	}
	AddInfo(FString::Printf(TEXT("Map pictures (%d): %s"), Made.Num(), *FString::Join(Made, TEXT(", "))));
	return true;
}

#endif
