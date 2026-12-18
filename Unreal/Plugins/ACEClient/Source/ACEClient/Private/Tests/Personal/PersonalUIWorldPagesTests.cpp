#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "ACETypes.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Mods/ACEWaypoint.h"
#include "Mods/ACEWaypointTowns.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIAtlasPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIGemHeading.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapPage.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Tests/ACETestDatDirectory.h"

/**
 * New interface, map build 2 (2026-12-04): the Map page and the Atlas page without a renderer (the pages' own frame work is called
 * directly), and the main menu window's size on the Map page.
 */
namespace PersonalUIWorldPagesTests
{
	using PersonalUIWorld::EShow;

	/** A position in Holtburg at 42.1N 33.6E (landblock A9B4), as the map tests'. */
	FACEPosition Holtburg()
	{
		FACEPosition P;
		P.CellId = int32(0xA9B40000u);
		P.Location = FVector(84.0, 12.0, 0.0);
		return P;
	}

	/** A position in the dungeon the map tests use (0143). */
	FACEPosition Dungeon()
	{
		FACEPosition P;
		P.CellId = int32(0x01430171u);
		P.Location = FVector(30.0, -40.0, 0.0);
		return P;
	}

	/**
	 * A test's surroundings: its own per-character and windows files, the character in Holtburg, the Show options and zooms at their
	 * defaults (the player's own are put back at the end), the atlas loaded.
	 */
	struct FFixture
	{
		FString HudPath;
		FString PreviousIni;
		FConfigFile File;

		explicit FFixture(const TCHAR* Name)
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIWorld");
			// The settings (the Show options, the zoom) go to a file of the test's, as the chat tests' do: the player's own stay untouched.
			PreviousIni = GGameUserSettingsIni;
			GGameUserSettingsIni = Dir / (FString(Name) + TEXT(".ini"));
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			PersonalUIWindows::SetSavePathForTests(Dir / (FString(Name) + TEXT(".windows.json")));
			HudPath = Dir / (FString(Name) + TEXT(".hud.json"));
			IFileManager::Get().Delete(*HudPath, false, true, true);
			PersonalUIHud::SetSavePathForTests(HudPath);
			PersonalUIHud::SetCharacterForTests(TEXT("test/map"));
			PersonalUIMapDestination::ResetForTests();
			PersonalUIWorld::ResetForTests();
			PersonalUIWorld::SetFilter(FString());
			PersonalUIWorld::SetPlayerForTests(Holtburg());
			PersonalUIWorld::SetDateTimeForTests(FString(TEXT("Frostfell 29, 122 P.Y.  Midsong")));
			PersonalUIAtlas::SetPathsForTests(FString(), Dir / (FString(Name) + TEXT(".atlas.json")));
			IFileManager::Get().Delete(*PersonalUIAtlas::SavedPath(), false, true, true);
			PersonalUIAtlas::WaitForTests();
		}

		~FFixture()
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWorld::SetFilter(FString());
			PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
			PersonalUIWorld::SetDateTimeForTests(TOptional<FString>());
			PersonalUIMapDestination::ResetForTests();
			PersonalUIWorld::ResetForTests();
			IFileManager::Get().Delete(*PersonalUIAtlas::SavedPath(), false, true, true);
			PersonalUIAtlas::SetPathsForTests(FString(), FString());
			PersonalUIHud::SetCharacterForTests(FString());
			PersonalUIHud::SetSavePathForTests(FString());
			IFileManager::Get().Delete(*HudPath, false, true, true);
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
			GGameUserSettingsIni = PreviousIni;
			PersonalUIWorld::ResetForTests();
		}
	};

	int32 Css(float Value, int32 Step = 100)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The page's frame, as its Tick: the map's work at the map area's size, then the page's own. */
	void Frame(const TSharedRef<SPersonalUIMapPage>& Page)
	{
		Page->GetSurface()->Update(Page->MapRectPx().Size());
		Page->Refresh(FPlatformTime::Seconds());
		// A layout pass: the pieces' attributes (a gem's availability) and the list's content height are read then.
		Page->SlatePrepass(1.f);
	}

	void Frame(const TSharedRef<SPersonalUIAtlasPage>& Page)
	{
		Page->Refresh();
		Page->SlatePrepass(1.f);
	}

	int32 CountKind(const SPersonalUIMapSurface& Surface, EPersonalUIMapMark Kind)
	{
		int32 N = 0;
		for (const FPersonalUIMapMark& Mark : Surface.GetMarks())
		{
			N += Mark.Kind == Kind ? 1 : 0;
		}
		return N;
	}

	int32 World()
	{
		return PersonalUIMenu::FindSection(TEXT("World"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldMapPageTest, "ACE.Personal.UI.World.MapPage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldMapPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldPagesTests;
	namespace Dest = PersonalUIMapDestination;
	FFixture F(TEXT("MapPage"));
	PersonalUIScale::SetTestStep(100);
	const FACEPosition Here = Holtburg();
	const FVector2D HereMap = ACEWaypoint::Coordinates(Here);
	const TSharedRef<SPersonalUIMapPage> Page = SNew(SPersonalUIMapPage).WindowId(TEXT("Test"));
	const TSharedRef<SPersonalUIMapSurface> Map = Page->GetSurface().ToSharedRef();
	Frame(Page);

	// --- The layout at the normal size and at 1200 by 900 --------------------------------------------------------------------------
	{
		const FIntRect Area = Page->MapRectPx(), Column = Page->ColumnRectPx();
		TestTrue(FString::Printf(TEXT("the map area at 880 by 700: 500 by 538 at 16, 60 (%d by %d at %d, %d)"), Area.Width(), Area.Height(), Area.Min.X, Area.Min.Y),
			Area == FIntRect(16, 60, 516, 598));
		TestTrue(TEXT("the column: 320 wide, 20 after the map, to the content area's right"), Column.Width() == 320 && Column.Min.X == Area.Max.X + 20 && Column.Max.X == 872 - 16);
		const int32 ListH = Page->ListRectPx().Height();
		TestEqual(TEXT("the Waypoints list at the normal size: five rows"), ListH, 5 * 29);
		const int32 LayOuts = Page->LayOuts(), Builds = Page->Builds();
		Page->SetExtraPx(FIntPoint(320, 200));
		const FIntRect Large = Page->MapRectPx(), LargeColumn = Page->ColumnRectPx();
		TestTrue(FString::Printf(TEXT("the map area at 1200 by 900: 820 by 738 (%d by %d)"), Large.Width(), Large.Height()), Large == FIntRect(16, 60, 836, 798));
		TestTrue(TEXT("the column keeps its width and moves with the window's right edge"), LargeColumn.Width() == 320 && LargeColumn.Min.X == Large.Max.X + 20);
		TestEqual(TEXT("the Waypoints list takes the extra height"), Page->ListRectPx().Height(), ListH + 200);
		TestTrue(TEXT("a new size lays the pieces out once and builds nothing"), Page->LayOuts() == LayOuts + 1 && Page->Builds() == Builds);
		Page->SetExtraPx(FIntPoint(320, 200));
		TestEqual(TEXT("the same size again lays nothing out"), Page->LayOuts(), LayOuts + 1);
		Page->SetExtraPx(FIntPoint::ZeroValue);
		Frame(Page);
	}

	// --- The view: centered on the character at the kept zoom, following ---------------------------------------------------------------
	{
		const FPersonalUIMapView& View = Map->GetView();
		TestTrue(TEXT("the view is the map area inside its 8 px border"), View.Size == FIntPoint(500 - 16, 538 - 16));
		TestTrue(TEXT("it opens centered on the character"), View.Center.Equals(HereMap, 1e-9) && PersonalUIWorld::IsFollowing());
		TestTrue(TEXT("at the kept zoom (2 km across by default)"), FMath::IsNearlyEqual(View.Size.X / View.PixelsPerUnit * 240.0, PersonalUIWorld::DefaultZoomMeters, 1e-6));
		FACEPosition Moved = Here;
		Moved.Location += FVector(48.0, 24.0, 0.0);
		PersonalUIWorld::SetPlayerForTests(Moved);
		Frame(Page);
		TestTrue(TEXT("it follows the character"), Map->GetView().Center.Equals(ACEWaypoint::Coordinates(Moved), 1e-9));
		PersonalUIWorld::SetPlayerForTests(Here);
		Frame(Page);
	}

	// --- The values ------------------------------------------------------------------------------------------------------------------
	{
		TestEqual(TEXT("Coordinates: the character's, Waypoint's text with two decimals"), Page->ValueText(0), ACEWaypoint::Format(HereMap));
		TestEqual(TEXT("Date"), Page->ValueText(1), FString(TEXT("Frostfell 29, 122 P.Y.")));
		TestEqual(TEXT("Time"), Page->ValueText(2), FString(TEXT("Midsong")));
		TestTrue(TEXT("no destination: both values empty"), Page->ValueText(3).IsEmpty() && Page->ValueText(4).IsEmpty());
		const TSharedPtr<SPersonalUIGem> Clear = Page->GetDestinationHeading()->GetGems()[0];
		TestFalse(TEXT("Clear is not available without a destination"), Clear->IsEnabled());
		Dest::Set(HereMap + FVector2D(412.0 / 240.0, 0.0), FString(), 0, TEXT("test"));
		Frame(Page);
		TestEqual(TEXT("the destination's coordinates"), Page->ValueText(3), Dest::CoordinatesText());
		TestEqual(TEXT("the distance in meters"), Page->ValueText(4), FString(TEXT("412 m")));
		TestTrue(TEXT("Clear is available with a destination"), Clear->IsEnabled());
		Clear->Click();
		Frame(Page);
		TestTrue(TEXT("Clear clears the destination and both values"), !Dest::Has() && Page->ValueText(3).IsEmpty() && Page->ValueText(4).IsEmpty());
	}

	// --- Map fixes: the Clear gem sits as far from its line's right end as the Center gem does on Dereth ----------------------------------
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		PersonalUIScale::SetTestStep(Step);
		const TSharedRef<SPersonalUIMapPage> Sized = SNew(SPersonalUIMapPage).WindowId(TEXT("TestTail"));
		const int32 Gem = PersonalUISizes::Px(PersonalUISizes::ESize::GemSmall, Step);
		for (const FIntPoint Extra : {FIntPoint::ZeroValue, FIntPoint(Css(320.f, Step), Css(200.f, Step))})
		{
			Sized->SetExtraPx(Extra);
			const int32 DerethWidth = Sized->MapRectPx().Width(), DestinationWidth = Sized->ColumnRectPx().Width();
			const int32 DerethTail = DerethWidth - (Sized->GetMapHeading()->GemLeftsPx(DerethWidth).Last() + Gem);
			const TArray<int32> Lefts = Sized->GetDestinationHeading()->GemLeftsPx(DestinationWidth);
			const int32 ClearTail = DestinationWidth - (Lefts.Last() + Gem);
			TestTrue(FString::Printf(TEXT("%d%%, %d px wider: the Clear gem's tail of line (%d) is the Center gem's (%d), 100 css px"), Step, Extra.X, ClearTail, DerethTail),
				ClearTail == DerethTail && ClearTail == Css(100.f, Step));
			TestTrue(FString::Printf(TEXT("%d%%: one gem, after the title, on the line"), Step), Lefts.Num() == 1 && Lefts[0] > Sized->GetDestinationHeading()->LineLeftPx());
		}
	}
	PersonalUIScale::SetTestStep(100);

	// --- Map fixes: a destination that cannot be pointed to from where the character is ----------------------------------------------------
	{
		const FACEPosition Inside = Dungeon();
		const FVector2D InsideMap = ACEWaypoint::Coordinates(Inside);
		// Outdoors, a destination outdoors: as built.
		Dest::Set(HereMap + FVector2D(412.0 / 240.0, 0.0), FString(), 0, TEXT("test"));
		Frame(Page);
		TestTrue(TEXT("outdoors, a destination outdoors: a distance, and its mark on the map"), Page->ValueText(4) == TEXT("412 m") && Map->IsDestinationShown() && !Map->IsDungeonMode());
		// Indoors, the destination outdoors.
		PersonalUIWorld::SetPlayerForTests(Inside);
		Frame(Page);
		TestTrue(TEXT("indoors, a destination outdoors: Distance is empty, its coordinates stay"), Map->IsDungeonMode() && Page->ValueText(4).IsEmpty() && Page->ValueText(3) == Dest::CoordinatesText());
		TestFalse(TEXT("and its mark is not drawn on the dungeon's outline"), Map->IsDestinationShown());
		PersonalUIWorld::SetShow(EShow::DungeonLayout, false, TEXT("test"));
		Frame(Page);
		TestTrue(TEXT("Dungeon Layout off: the outdoor map shows it; still no distance from indoors"), !Map->IsDungeonMode() && Map->IsDestinationShown() && Page->ValueText(4).IsEmpty());
		PersonalUIWorld::SetShow(EShow::DungeonLayout, true, TEXT("test"));
		// Indoors, the destination in another dungeon.
		Dest::Set(InsideMap + FVector2D(0.05, 0.0), FString(), 0x01440000u, TEXT("test"));
		Frame(Page);
		TestTrue(TEXT("a destination in another dungeon: Distance is empty, no mark"), Page->ValueText(4).IsEmpty() && !Map->IsDestinationShown() && Page->ValueText(3) == Dest::CoordinatesText());
		// Indoors, the destination in this dungeon: as built.
		Dest::Set(InsideMap + FVector2D(0.05, 0.0), FString(), 0x01430000u, TEXT("test"));
		Frame(Page);
		TestTrue(TEXT("a destination in this dungeon: a distance (12 m), and its mark on the outline"), Page->ValueText(4) == TEXT("12 m") && Map->IsDestinationShown());
		PersonalUIWorld::SetPlayerForTests(Here);
		Dest::Clear(TEXT("test"));
		Frame(Page);
	}

	// --- The Center gem is a toggle; the wheel and the zoom gems while it is on and off; the range -----------------------------------------
	const TArray<TSharedPtr<SPersonalUIGem>>& Gems = Page->GetMapHeading()->GetGems();
	{
		const FVector2D At(150.0, 400.0);
		const double Before = Map->GetView().PixelsPerUnit;
		const FName CenterOn(TEXT("sym_center_on_character_sm_on")), CenterOff(TEXT("sym_center_on_character_sm_off"));
		TestTrue(TEXT("following: the Center gem shows the gems' on look"), PersonalUIWorld::IsFollowing() && Gems[3]->IsOn() && Gems[3]->GetSymbolName() == CenterOn
			&& Gems[3]->GetBodyName() == FName(TEXT("gem_sm_on")));
		// On: the wheel zooms around the character, wherever the pointer is, and the follow stays on.
		Map->WheelAt(At, 1.f);
		Frame(Page);
		TestTrue(TEXT("on: one notch zooms in by 1.25"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before * PersonalUIWorld::WheelZoomFactor, 1e-6));
		TestTrue(TEXT("on: the wheel zooms around the character and the follow stays on"), PersonalUIWorld::IsFollowing() && Map->GetView().Center.Equals(HereMap, 1e-9));
		Map->WheelAt(At, -1.f);
		Frame(Page);
		TestTrue(TEXT("on: and back"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before, 1e-6) && PersonalUIWorld::IsFollowing());
		// A click turns it off: the map stays where it is, also when the character walks on.
		Gems[3]->Click();
		Frame(Page);
		TestTrue(TEXT("a click turns the follow off; the gem shows its usual look"), !PersonalUIWorld::IsFollowing() && !Gems[3]->IsOn() && Gems[3]->GetSymbolName() == CenterOff
			&& Gems[3]->GetBodyName() == FName(TEXT("gem_sm_off")));
		TestTrue(TEXT("off: the map stays where it is"), Map->GetView().Center.Equals(HereMap, 1e-9));
		FACEPosition Walked = Here;
		Walked.Location += FVector(36.0, -12.0, 0.0);
		PersonalUIWorld::SetPlayerForTests(Walked);
		Frame(Page);
		TestTrue(TEXT("off: the map stays while the character walks"), Map->GetView().Center.Equals(HereMap, 1e-9));
		// Off: the wheel zooms at the pointer.
		const FVector2D Under = Map->MapAt(At);
		Map->WheelAt(At, 1.f);
		Frame(Page);
		TestTrue(TEXT("off: one notch zooms in by 1.25"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before * PersonalUIWorld::WheelZoomFactor, 1e-6));
		TestTrue(TEXT("off: the map point under the pointer stays under it"), Map->MapAt(At).Equals(Under, 1e-6) && !PersonalUIWorld::IsFollowing());
		Map->WheelAt(At, -1.f);
		Frame(Page);
		TestTrue(TEXT("off: and back"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before, 1e-6) && Map->MapAt(At).Equals(Under, 1e-6));
		// Off: the zoom gems zoom around the map's middle.
		const FVector2D Middle = Map->GetView().Center;
		Gems[1]->Click();
		Frame(Page);
		TestTrue(TEXT("off: Zoom In by 1.5 around the map's middle"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before * 1.5, 1e-6) && Map->GetView().Center.Equals(Middle, 1e-9)
			&& !PersonalUIWorld::IsFollowing());
		Gems[2]->Click();
		Frame(Page);
		TestTrue(TEXT("off: Zoom Out back by 1.5, the middle kept"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before, 1e-6) && Map->GetView().Center.Equals(Middle, 1e-9));
		// A click turns it on: the map goes to the character.
		Gems[3]->Click();
		Frame(Page);
		TestTrue(TEXT("a click turns the follow on: the map goes to the character"), PersonalUIWorld::IsFollowing() && Gems[3]->IsOn()
			&& Map->GetView().Center.Equals(ACEWaypoint::Coordinates(Walked), 1e-9));
		// On: the zoom gems zoom around the character.
		Gems[1]->Click();
		Frame(Page);
		TestTrue(TEXT("on: Zoom In by 1.5 around the character, still following"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before * 1.5, 1e-6) && PersonalUIWorld::IsFollowing()
			&& Map->GetView().Center.Equals(ACEWaypoint::Coordinates(Walked), 1e-9));
		Gems[2]->Click();
		Frame(Page);
		TestTrue(TEXT("on: Zoom Out back by 1.5"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before, 1e-6) && PersonalUIWorld::IsFollowing());
		PersonalUIWorld::SetPlayerForTests(Here);
		Frame(Page);
		for (int32 I = 0; I < 60; ++I)
		{
			Map->WheelAt(FVector2D(250.0, 270.0), 1.f);
			Frame(Page);
		}
		const FPersonalUIMapView Near = Map->GetView();
		TestTrue(FString::Printf(TEXT("zoomed all the way in: about 100 m across (%.1f m)"), Near.Size.X / Near.PixelsPerUnit * 240.0),
			FMath::IsNearlyEqual(Near.Size.X / Near.PixelsPerUnit * 240.0, PersonalUIWorld::MinZoomMeters, 1e-6));
		for (int32 I = 0; I < 80; ++I)
		{
			Map->WheelAt(FVector2D(250.0, 270.0), -1.f);
			Frame(Page);
		}
		const FPersonalUIMapView Far = Map->GetView();
		TestTrue(FString::Printf(TEXT("zoomed all the way out: the whole world in the area (%.0f m across its smaller side)"), FMath::Min(Far.Size.X, Far.Size.Y) / Far.PixelsPerUnit * 240.0),
			FMath::IsNearlyEqual(FMath::Min(Far.Size.X, Far.Size.Y) / Far.PixelsPerUnit * 240.0, PersonalUIWorld::WorldMeters, 1e-3));
		TestTrue(TEXT("the world zoom draws the far view alone"), !FPersonalUIMapSource::WantsTiles(Far));
		AddInfo(FString::Printf(TEXT("Zoom range at 880 by 700: %.0f m to %.0f m across the map area's width (%d px)"), PersonalUIWorld::MinZoomMeters, Map->MaxMeters(), Far.Size.X));
		PersonalUIWorld::SetZoomMeters(false, PersonalUIWorld::DefaultZoomMeters, nullptr);
		PersonalUIWorld::CenterOnCharacter(TEXT("test"));
		Frame(Page);
		// The zoom is kept per computer: the settings read again have it.
		PersonalUIWorld::SetZoomMeters(false, 1234.0, TEXT("test"));
		PersonalUIWorld::ResetForTests();
		PersonalUIWorld::SetPlayerForTests(Here);
		PersonalUIWorld::SetDateTimeForTests(FString(TEXT("Frostfell 29, 122 P.Y.  Midsong")));
		TestEqual(TEXT("the zoom is kept (read again from the settings)"), PersonalUIWorld::ZoomMeters(false), 1234.0);
		PersonalUIWorld::SetZoomMeters(false, PersonalUIWorld::DefaultZoomMeters, nullptr);
		Frame(Page);
	}

	// --- A drag pans and stops the follow; Center starts it again; the gems ---------------------------------------------------------------
	{
		TestTrue(TEXT("four gems on Dereth: Compass, Zoom In, Zoom Out, Center on Character"), Gems.Num() == 4 && Gems[0]->GetSymbolName() == FName(TEXT("sym_compass_sm_on"))
			&& Gems[1]->GetSymbolName() == FName(TEXT("sym_zoom_in_sm_off")) && Gems[2]->GetSymbolName() == FName(TEXT("sym_zoom_out_sm_off"))
			&& Gems[3]->GetSymbolName() == FName(TEXT("sym_center_on_character_sm_on")));
		TestTrue(TEXT("following before the drag"), PersonalUIWorld::IsFollowing());
		const FVector2D Grabbed = Map->MapAt(FVector2D(200.0, 200.0));
		Map->DragBy(FVector2D(60.0, -35.0));
		Frame(Page);
		TestTrue(TEXT("the map moved with the pointer"), Map->MapAt(FVector2D(260.0, 165.0)).Equals(Grabbed, 1e-6));
		TestTrue(TEXT("a drag turns the follow off, and the Center gem with it"), !PersonalUIWorld::IsFollowing() && !Gems[3]->IsOn());
		FACEPosition Moved = Here;
		Moved.Location += FVector(30.0, 0.0, 0.0);
		PersonalUIWorld::SetPlayerForTests(Moved);
		const FVector2D Kept = Map->GetView().Center;
		Frame(Page);
		TestTrue(TEXT("the view stays while the character walks"), Map->GetView().Center.Equals(Kept, 1e-9));
		Gems[3]->Click();
		Frame(Page);
		TestTrue(TEXT("Center goes back to the character and follows again"), PersonalUIWorld::IsFollowing() && Map->GetView().Center.Equals(ACEWaypoint::Coordinates(Moved), 1e-9));
		PersonalUIWorld::SetPlayerForTests(Here);
		Frame(Page);
		const double Before = Map->GetView().PixelsPerUnit;
		Gems[1]->Click();
		Frame(Page);
		TestTrue(TEXT("Zoom In: by 1.5 around the map's middle, still following"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before * 1.5, 1e-6) && PersonalUIWorld::IsFollowing()
			&& Map->GetView().Center.Equals(HereMap, 1e-9));
		Gems[2]->Click();
		Frame(Page);
		TestTrue(TEXT("Zoom Out: back by 1.5"), FMath::IsNearlyEqual(Map->GetView().PixelsPerUnit, Before, 1e-6));
		// The Compass gem: a show state per character, on by default; it shows the gems' on look while it is on. Nothing else yet.
		TestTrue(TEXT("the Compass's show state is on by default, the gem on"), PersonalUIWorld::IsCompassShown() && Gems[0]->IsOn() && Gems[0]->GetSymbolName() == FName(TEXT("sym_compass_sm_on"))
			&& Gems[0]->GetBodyName() == FName(TEXT("gem_sm_on")));
		Gems[0]->Click();
		TestTrue(TEXT("a click turns it off, the usual look"), !PersonalUIWorld::IsCompassShown() && !Gems[0]->IsOn() && Gems[0]->GetSymbolName() == FName(TEXT("sym_compass_sm_off"))
			&& Gems[0]->GetBodyName() == FName(TEXT("gem_sm_off")));
		Gems[0]->Click();
		TestTrue(TEXT("and on again"), PersonalUIWorld::IsCompassShown());
		// The gems are the built small gem, as every other gem.
		TestTrue(TEXT("a gem at rest: the small gold gem with its sign at full shade"), Gems[1]->IsSmall() && Gems[1]->GetBodyName() == FName(TEXT("gem_sm_off")) && Gems[1]->GetSymbolShade() == 1.f
			&& !Gems[1]->IsSymbolLowered());
		const TSharedPtr<SPersonalUIGem> Clear = Page->GetDestinationHeading()->GetGems()[0];
		TestTrue(TEXT("a gem that is not available: the not-available gem"), !Clear->IsEnabled() && Clear->GetBodyName() == FName(TEXT("gem_sm_disabled")) && Clear->GetSymbolName() == FName(TEXT("sym_clear_sm_off")));
	}

	// --- Show: the defaults, each box, kept ---------------------------------------------------------------------------------------------
	{
		const TArray<TSharedPtr<SPersonalUICheck>>& Checks = Page->GetChecks();
		TestEqual(TEXT("seven check boxes"), Checks.Num(), 7);
		const EShow Order[] = {EShow::Towns, EShow::Portals, EShow::PointsOfInterest, EShow::Labels, EShow::ActiveRoute, EShow::DungeonLayout, EShow::FillWalkableAreas};
		bool bDefaults = true;
		for (int32 I = 0; I < 7 && I < Checks.Num(); ++I)
		{
			bDefaults &= Checks[I]->IsChecked() == (Order[I] != EShow::PointsOfInterest && Order[I] != EShow::FillWalkableAreas);
		}
		TestTrue(TEXT("defaults: Points of Interest and Fill Walkable Areas off, the others on"), bDefaults);
		TestTrue(TEXT("towns and portals are marked at first"), CountKind(*Map, EPersonalUIMapMark::Town) >= 57 && CountKind(*Map, EPersonalUIMapMark::Portal) > 500);
		TestEqual(TEXT("no points of interest while their box is off"), CountKind(*Map, EPersonalUIMapMark::PointOfInterest), 0);
		const int32 Builds = Page->Builds();
		PersonalUIWorld::SetShow(EShow::Towns, false, TEXT("test"));
		Frame(Page);
		TestEqual(TEXT("Towns off: no town marks"), CountKind(*Map, EPersonalUIMapMark::Town), 0);
		PersonalUIWorld::SetShow(EShow::Towns, true, TEXT("test"));
		PersonalUIWorld::SetShow(EShow::Portals, false, TEXT("test"));
		Frame(Page);
		TestTrue(TEXT("Portals off: no portal marks, the towns back"), CountKind(*Map, EPersonalUIMapMark::Portal) == 0 && CountKind(*Map, EPersonalUIMapMark::Town) >= 57);
		PersonalUIWorld::SetShow(EShow::Portals, true, TEXT("test"));
		PersonalUIWorld::SetShow(EShow::PointsOfInterest, true, TEXT("test"));
		Frame(Page);
		TestTrue(TEXT("Points of Interest on (2 km across): the atlas's other places"), CountKind(*Map, EPersonalUIMapMark::PointOfInterest) > 1000);
		// Zoomed out past a third of the world they go, unless the filter has text (as Waypoint).
		PersonalUIWorld::SetZoomMeters(false, 30000.0, nullptr);
		Frame(Page);
		TestEqual(TEXT("zoomed far out: no points of interest"), CountKind(*Map, EPersonalUIMapMark::PointOfInterest), 0);
		PersonalUIWorld::SetFilter(TEXT("lifestone"));
		Frame(Page);
		TestTrue(TEXT("with text in the filter they show at every zoom"), CountKind(*Map, EPersonalUIMapMark::PointOfInterest) > 0);
		PersonalUIWorld::SetFilter(FString());
		PersonalUIWorld::SetZoomMeters(false, PersonalUIWorld::DefaultZoomMeters, nullptr);
		Frame(Page);
		TestTrue(TEXT("labels are laid out while Labels is on"), Map->GetLabels().Num() > 0);
		{
			// No two labels overlap (Waypoint's layout).
			bool bApart = true;
			const TArray<SPersonalUIMapSurface::FLabel>& Labels = Map->GetLabels();
			for (int32 A = 0; A < Labels.Num(); ++A)
			{
				for (int32 B = A + 1; B < Labels.Num(); ++B)
				{
					bApart &= !(FMath::Abs(Labels[A].At.Y - Labels[B].At.Y) < 14.0 && FMath::Abs(Labels[A].At.X - Labels[B].At.X) < 4.0);
				}
			}
			TestTrue(TEXT("no two labels at the same place"), bApart);
		}
		PersonalUIWorld::SetShow(EShow::Labels, false, TEXT("test"));
		Frame(Page);
		TestTrue(TEXT("Labels off: no labels, the marks stay"), Map->GetLabels().Num() == 0 && Map->GetSingles().Num() + Map->GetDots().Num() > 0);
		PersonalUIWorld::SetShow(EShow::Labels, true, TEXT("test"));
		// Active Route: the route UCM runs (here the test's).
		TArray<ACEWaypoint::FRoutePoint> Route;
		for (int32 I = 0; I < 3; ++I)
		{
			ACEWaypoint::FRoutePoint Point;
			Point.Position = Here;
			Point.Position.Location += FVector(40.0 * I, 30.0 * I, 0.0);
			Point.Index = I + 1;
			Point.Connect = I > 0;
			Point.Current = I == 1;
			Route.Add(Point);
		}
		Map->SetLiveForTests(TOptional<TArray<FPersonalUIMapLivePortal>>(), Route, TOptional<TArray<SPersonalUIMapSurface::FPluginMark>>());
		Frame(Page);
		TestEqual(TEXT("Active Route on: the route is drawn"), Map->GetRoute().Num(), 3);
		PersonalUIWorld::SetShow(EShow::ActiveRoute, false, TEXT("test"));
		Frame(Page);
		TestEqual(TEXT("Active Route off: no route, at once"), Map->GetRoute().Num(), 0);
		PersonalUIWorld::SetShow(EShow::ActiveRoute, true, TEXT("test"));
		Map->SetLiveForTests(TOptional<TArray<FPersonalUIMapLivePortal>>(), TOptional<TArray<ACEWaypoint::FRoutePoint>>(), TOptional<TArray<SPersonalUIMapSurface::FPluginMark>>());
		// The boxes are the page's own controls: a click on one changes its option.
		Checks[2]->Click();
		TestFalse(TEXT("a click on Points of Interest turns it off"), PersonalUIWorld::Show(EShow::PointsOfInterest));
		Checks[6]->Click();
		TestTrue(TEXT("a click on Fill Walkable Areas turns it on"), PersonalUIWorld::Show(EShow::FillWalkableAreas));
		// Kept per computer: read again from the settings.
		PersonalUIWorld::ResetForTests();
		PersonalUIWorld::SetPlayerForTests(Here);
		PersonalUIWorld::SetDateTimeForTests(FString(TEXT("Frostfell 29, 122 P.Y.  Midsong")));
		TestTrue(TEXT("the options are kept (read again from the settings)"), PersonalUIWorld::Show(EShow::FillWalkableAreas) && !PersonalUIWorld::Show(EShow::PointsOfInterest) && PersonalUIWorld::Show(EShow::Towns));
		PersonalUIWorld::SetShow(EShow::FillWalkableAreas, false, TEXT("test"));
		Frame(Page);
		TestEqual(TEXT("the Show options act without building the page again"), Page->Builds(), Builds);
	}

	// --- The filter --------------------------------------------------------------------------------------------------------------------
	{
		PersonalUIWorld::SetFilter(TEXT("holt"));
		Frame(Page);
		bool bAll = Map->GetMarks().Num() > 0;
		for (const FPersonalUIMapMark& Mark : Map->GetMarks())
		{
			bAll &= Mark.Name.Contains(TEXT("holt"), ESearchCase::IgnoreCase);
		}
		TestTrue(TEXT("Filter Map by Name keeps the marks whose name contains the text"), bAll);
		bool bListed = Page->NumRowsShown() > 0;
		for (int32 I = 0; I < Page->NumRowsShown(); ++I)
		{
			bListed &= Page->RowText(I).Contains(TEXT("holt"), ESearchCase::IgnoreCase);
		}
		TestTrue(TEXT("and the Waypoints list's rows"), bListed);
		PersonalUIWorld::SetFilter(FString());
		Frame(Page);
	}

	// --- The Waypoints list: the places in view, nearest first, 30 at most ----------------------------------------------------------------
	{
		PersonalUIWorld::SetShow(EShow::PointsOfInterest, true, TEXT("test"));
		PersonalUIWorld::SetZoomMeters(false, 6000.0, nullptr);
		Frame(Page);
		const TArray<SPersonalUIMapSurface::FPlace>& Listed = Map->GetListed();
		const FBox2D Visible = PersonalUIMap::VisibleBox(Map->GetView());
		int32 InView = 0;
		for (const FPersonalUIMapMark& Mark : Map->GetMarks())
		{
			InView += Visible.IsInside(Mark.Map) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("more than 30 places in view (%d): the list holds 30"), InView), InView > 30 && Listed.Num() == SPersonalUIMapSurface::MaxListed && Page->NumRowsShown() == 30);
		bool bOrdered = true, bInside = true;
		for (int32 I = 0; I < Listed.Num(); ++I)
		{
			bInside &= Visible.IsInside(Listed[I].Map);
			bOrdered &= I == 0 || FVector2D::DistSquared(Listed[I - 1].Map, HereMap) <= FVector2D::DistSquared(Listed[I].Map, HereMap) + 1e-12;
		}
		TestTrue(TEXT("every listed place is inside the view"), bInside);
		TestTrue(TEXT("nearest to the character first"), bOrdered);
		TestEqual(TEXT("the rows show the places' names"), Page->RowText(0), Listed[0].Name);
		// The standard scrollbar, only when there is something to scroll.
		TestTrue(TEXT("30 rows in a box of five: the list scrolls"), Page->GetList()->MaxOffsetPx() > 0.f && !Page->GetList()->GetBar()->IsChain());
		// A click on a row sets the destination; the destination's row is the selected one.
		TestEqual(TEXT("no row selected without a destination"), Page->SelectedRow(), int32(INDEX_NONE));
		const SPersonalUIMapSurface::FPlace Fourth = Listed[3];
		Page->GetRows()[3]->Click();
		Frame(Page);
		TestTrue(TEXT("a click on a row: that place is the destination"), Dest::Has() && Dest::Get().Coordinates == Fourth.Map && Dest::Get().Name == Fourth.Name);
		TestTrue(TEXT("and its row is the selected row"), Page->SelectedRow() == 3 && Page->GetRows()[3]->IsSelected() && !Page->GetRows()[2]->IsSelected());
		Dest::Clear(TEXT("test"));
		// Fewer places: fewer rows, no bar.
		PersonalUIWorld::SetShow(EShow::PointsOfInterest, false, TEXT("test"));
		PersonalUIWorld::SetShow(EShow::Portals, false, TEXT("test"));
		PersonalUIWorld::SetZoomMeters(false, 1500.0, nullptr);
		Frame(Page);
		TestTrue(FString::Printf(TEXT("only the town in view: one row, nothing to scroll (%d rows)"), Page->NumRowsShown()), Page->NumRowsShown() >= 1 && Page->NumRowsShown() <= 5 && Page->GetList()->MaxOffsetPx() == 0.f);
		PersonalUIWorld::SetShow(EShow::Portals, true, TEXT("test"));
		PersonalUIWorld::SetZoomMeters(false, PersonalUIWorld::DefaultZoomMeters, nullptr);
		Frame(Page);
	}

	// --- Clicks on the map: a mark, a numbered dot, an empty spot ------------------------------------------------------------------------
	{
		PersonalUIWorld::SetShow(EShow::PointsOfInterest, true, TEXT("test"));
		PersonalUIWorld::SetZoomMeters(false, 3000.0, nullptr);
		Frame(Page);
		const FVector2D Origin(Map->MapRectPx().Min);
		if (TestTrue(TEXT("marks drawn alone and numbered dots at 3 km across"), Map->GetSingles().Num() > 0 && Map->GetDots().Num() > 0))
		{
			// A mark: far enough from every dot to be the one hit.
			const SPersonalUIMapSurface::FSingle Single = Map->GetSingles()[0];
			const FPersonalUIMapMark Mark = Map->GetMarks()[Single.Mark];
			Map->ClickAt(Origin + Single.At + FVector2D(2.0, -2.0));
			TestTrue(TEXT("a click on a mark: that place is the destination, with its name"), Dest::Has() && Dest::Get().Coordinates == Mark.Map && Dest::Get().Name == Mark.Name);
			Dest::Clear(TEXT("test"));
			// A numbered dot: the Waypoints list shows the group's places, until the map is moved or zoomed.
			const SPersonalUIMapSurface::FDot Dot = Map->GetDots()[0];
			const int32 Members = Map->GetClusters()[Dot.Cluster].Indices.Num();
			TestEqual(TEXT("a dot shows its count"), Dot.Count, FString::FromInt(Members));
			bool bClose = true;
			for (const int32 Index : Map->GetClusters()[Dot.Cluster].Indices)
			{
				bClose &= FVector2D::Distance(PersonalUIMap::ToPixel(Map->GetView(), Map->GetMarks()[Index].Map), Dot.At) <= 28.0 + 1e-6;
			}
			TestTrue(TEXT("its places are closer than 28 px to it"), bClose);
			Map->ClickAt(Origin + Dot.At);
			Frame(Page);
			TestFalse(TEXT("a click on a dot sets no destination"), Dest::Has());
			TestTrue(TEXT("the Waypoints list shows the group's places"), Map->IsGroupListed() && Map->GetListed().Num() == Members && Page->NumRowsShown() == Members);
			Frame(Page);
			TestTrue(TEXT("it stays while the map is still"), Map->IsGroupListed() && Page->NumRowsShown() == Members);
			Map->DragBy(FVector2D(5.0, 0.0));
			Frame(Page);
			TestFalse(TEXT("moving the map goes back to the view's places"), Map->IsGroupListed());
		}
		// An empty spot: the spot itself.
		PersonalUIWorld::SetShow(EShow::PointsOfInterest, false, TEXT("test"));
		PersonalUIWorld::SetShow(EShow::Towns, false, TEXT("test"));
		PersonalUIWorld::SetShow(EShow::Portals, false, TEXT("test"));
		PersonalUIWorld::CenterOnCharacter(TEXT("test"));
		Frame(Page);
		const FVector2D Spot(Origin + FVector2D(100.0, 300.0));
		const FVector2D SpotMap = Map->MapAt(Spot);
		Map->ClickAt(Spot);
		TestTrue(TEXT("a click on an empty spot: the spot is the destination, without a name"), Dest::Has() && Dest::Get().Coordinates.Equals(SpotMap, 1e-9) && Dest::Get().Name.IsEmpty() && Dest::Get().DungeonLandblock == 0);
		Map->ClickAt(FVector2D(2.0, 2.0));
		TestTrue(TEXT("a click on the border does nothing"), Dest::Get().Coordinates.Equals(SpotMap, 1e-9));
		Dest::Clear(TEXT("test"));
		PersonalUIWorld::SetShow(EShow::Towns, true, TEXT("test"));
		PersonalUIWorld::SetShow(EShow::Portals, true, TEXT("test"));
		PersonalUIWorld::SetZoomMeters(false, PersonalUIWorld::DefaultZoomMeters, nullptr);
		Frame(Page);
	}

	// --- Indoors: the dungeon's layout at a zoom of its own; the session's portal objects ----------------------------------------------------
	{
		const FACEPosition Inside = Dungeon();
		TArray<FPersonalUIMapLivePortal> Portals;
		Portals.Add({Inside, TEXT("Portal to Surface")});
		FACEPosition Elsewhere = Inside;
		Elsewhere.CellId = int32(0x01440171u);
		Portals.Add({Elsewhere, TEXT("Portal in Another Dungeon")});
		Portals.Add({Here, TEXT("Holtburg Test Portal")});
		Map->SetLiveForTests(Portals, TOptional<TArray<ACEWaypoint::FRoutePoint>>(), TOptional<TArray<SPersonalUIMapSurface::FPluginMark>>());
		Frame(Page);
		TestTrue(TEXT("outdoors: the outdoor portal object is marked, the indoor ones are not"), Map->GetMarks().ContainsByPredicate([](const FPersonalUIMapMark& M) { return M.Name == TEXT("Holtburg Test Portal"); })
			&& !Map->GetMarks().ContainsByPredicate([](const FPersonalUIMapMark& M) { return M.Name == TEXT("Portal to Surface"); }));
		PersonalUIWorld::SetPlayerForTests(Inside);
		Frame(Page);
		TestTrue(TEXT("indoors with Dungeon Layout on: the map shows the dungeon"), Map->IsDungeonMode() && Map->GetLandblock() == 0x01430000u);
		TestTrue(TEXT("at the dungeon's own zoom"), FMath::IsNearlyEqual(Map->GetView().Size.X / Map->GetView().PixelsPerUnit * 240.0, PersonalUIWorld::DefaultDungeonZoomMeters, 1e-6));
		TestTrue(TEXT("only this dungeon's portal objects are marked"), Map->GetMarks().Num() == 1 && Map->GetMarks()[0].Name == TEXT("Portal to Surface") && Map->GetMarks()[0].DungeonLandblock == 0x01430000u);
		const FVector2D Spot(FVector2D(Map->MapRectPx().Min) + FVector2D(40.0, 40.0));
		Map->ClickAt(Spot);
		TestTrue(TEXT("a click indoors: the destination carries the dungeon's landblock"), Dest::Has() && Dest::Get().DungeonLandblock == 0x01430000u);
		Frame(Page);
		TestFalse(TEXT("and has a distance"), Page->ValueText(4).IsEmpty());
		PersonalUIWorld::SetShow(EShow::DungeonLayout, false, TEXT("test"));
		Frame(Page);
		TestFalse(TEXT("Dungeon Layout off: the outdoor map, also indoors"), Map->IsDungeonMode());
		PersonalUIWorld::SetShow(EShow::DungeonLayout, true, TEXT("test"));
		Dest::Clear(TEXT("test"));
		PersonalUIWorld::SetPlayerForTests(Here);
		Map->SetLiveForTests(TOptional<TArray<FPersonalUIMapLivePortal>>(), TOptional<TArray<ACEWaypoint::FRoutePoint>>(), TOptional<TArray<SPersonalUIMapSurface::FPluginMark>>());
		Frame(Page);
	}

	// --- Nothing is made on a frame without a change; the cost ---------------------------------------------------------------------------
	{
		PersonalUIWorld::SetShow(EShow::PointsOfInterest, true, TEXT("test"));
		Dest::Set(HereMap + FVector2D(1.2, 0.8), FString(), 0, TEXT("test"));
		Frame(Page);
		Frame(Page);
		const int32 Marks = Map->MarkBuilds(), Clusters = Map->ClusterBuilds(), LayoutsMade = Map->LayoutBuilds(), ListSerial = Map->ListSerial();
		const int32 Builds = Page->Builds(), LayOuts = Page->LayOuts(), Rows = Page->GetRows().Num();
		const int64 Calls = FPersonalUIMapSource::Get().BuilderCalls();
		constexpr int32 Frames = 2000;
		const double Start = FPlatformTime::Seconds();
		for (int32 I = 0; I < Frames; ++I)
		{
			Map->Update(Page->MapRectPx().Size());
			Page->Refresh(FPlatformTime::Seconds());
		}
		const double Still = (FPlatformTime::Seconds() - Start) * 1e6 / Frames;
		TestTrue(TEXT("still frames: no marks, groups, places or list worked out"), Map->MarkBuilds() == Marks && Map->ClusterBuilds() == Clusters && Map->LayoutBuilds() == LayoutsMade && Map->ListSerial() == ListSerial);
		TestTrue(TEXT("still frames: no widget built, nothing laid out"), Page->Builds() == Builds && Page->LayOuts() == LayOuts && Page->GetRows().Num() == Rows);
		// The live objects are looked at once a second, and change nothing when they are the same.
		Map->LookAgainForTests();
		Frame(Page);
		TestTrue(TEXT("the look at the live objects, with nothing new, works nothing out"), Map->MarkBuilds() == Marks && Map->LayoutBuilds() == LayoutsMade);
		// Panning: the places on screen and the labels are worked out, the marks and the groups are not.
		const double PanStart = FPlatformTime::Seconds();
		constexpr int32 PanFrames = 400;
		for (int32 I = 0; I < PanFrames; ++I)
		{
			Map->DragBy(FVector2D(I % 2 ? 3.0 : -3.0, 1.0));
			Map->Update(Page->MapRectPx().Size());
			Page->Refresh(FPlatformTime::Seconds());
		}
		const double Pan = (FPlatformTime::Seconds() - PanStart) * 1e6 / PanFrames;
		TestTrue(TEXT("panning: the marks and the groups are not worked out again"), Map->MarkBuilds() == Marks && Map->ClusterBuilds() == Clusters);
		TestTrue(TEXT("panning: the places on screen are laid out again only after the slack, not on every frame"), Map->LayoutBuilds() < LayoutsMade + PanFrames / 4);
		TestTrue(TEXT("panning builds no widget"), Page->Builds() == Builds && Page->LayOuts() == LayOuts);
		AddInfo(FString::Printf(TEXT("Map page, a frame's own work (the map's tick and the page's, without Slate's paint): still %.2f us; panning %.1f us (%d marks, %d drawn alone, %d dots, %d labels)"),
			Still, Pan, Map->GetMarks().Num(), Map->GetSingles().Num(), Map->GetDots().Num(), Map->GetLabels().Num()));
		(void)Calls;
		Dest::Clear(TEXT("test"));
		PersonalUIWorld::SetShow(EShow::PointsOfInterest, false, TEXT("test"));
		PersonalUIWorld::CenterOnCharacter(TEXT("test"));
	}
	FPersonalUIMapSource::Get().Shutdown();
	return true;
}

/**
 * Map follow cost (2026-12-04): a view that follows a moving character slides a little on every frame. Over 120 such frames the
 * marks' layout, the Waypoints list, the map's picture and the tile builder's asks must not be made again on every frame.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldFollowCostTest, "ACE.Personal.UI.World.FollowCost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldFollowCostTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldPagesTests;
	FFixture F(TEXT("FollowCost"));
	PersonalUIScale::SetTestStep(100);
	constexpr int32 Frames = 120;
	// A step a frame: 0.25 m, a run of 15 m a second at 60 frames a second. 30 m in all.
	const FVector StepMeters(-0.25, 0.05, 0.0);
	const auto At = [&](int32 Frame)
	{
		FACEPosition P = Holtburg();
		P.Location += StepMeters * double(Frame);
		return P;
	};
	const TSharedRef<SPersonalUIMapPage> Page = SNew(SPersonalUIMapPage).WindowId(TEXT("Test"));
	const TSharedRef<SPersonalUIMapSurface> Map = Page->GetSurface().ToSharedRef();
	// The paint's geometry without a renderer: the painter's build, as the map's paint calls it.
	FPersonalUIMapPainter Painter;
	Painter.SetKeepWhileSliding(true);
	const auto Paint = [&]
	{
		FPersonalUIMapPaintArgs Args;
		Args.View = Map->GetView();
		Args.Origin = FVector2D(Map->MapRectPx().Min);
		Args.bDungeon = Map->IsDungeonMode();
		Painter.Build(FPersonalUIMapSource::Get(), Args, FSlateRenderTransform(), 1.f);
	};
	double Clock = 100.0;
	const auto OneFrame = [&](const FACEPosition& Position)
	{
		// 60 frames a second on the list's clock.
		Clock += 1.0 / 60.0;
		Map->SetNowForTests(Clock);
		PersonalUIWorld::SetPlayerForTests(Position);
		Map->Update(Page->MapRectPx().Size());
		Page->Refresh(FPlatformTime::Seconds());
		Paint();
	};

	for (const double Meters : {300.0, 2000.0, 6000.0})
	{
		PersonalUIWorld::SetZoomMeters(false, Meters, nullptr);
		PersonalUIWorld::CenterOnCharacter(TEXT("test"));
		OneFrame(At(0));
		OneFrame(At(0));
		OneFrame(At(0));
		const int32 Layouts = Map->LayoutBuilds(), Lists = Map->ListBuilds(), Marks = Map->MarkBuilds(), Groups = Map->ClusterBuilds(), Pictures = Painter.Builds();
		const int32 Rows = Page->GetRows().Num(), Builds = Page->Builds();
		for (int32 Frame = 1; Frame <= Frames; ++Frame)
		{
			OneFrame(At(Frame));
		}
		const int32 NewLayouts = Map->LayoutBuilds() - Layouts, NewLists = Map->ListBuilds() - Lists, NewPictures = Painter.Builds() - Pictures;
		const double SlidPx = FVector2D(StepMeters.X, StepMeters.Y).Size() * Frames * PersonalUIMap::UnitsPerMeter() * Map->GetView().PixelsPerUnit;
		AddInfo(FString::Printf(TEXT("Following at %.0f m across, %d frames (%.0f px slid): %d layouts, %d list builds, %d picture builds"), Meters, Frames, SlidPx, NewLayouts, NewLists, NewPictures));
		TestTrue(TEXT("the view followed the character"), PersonalUIWorld::IsFollowing() && Map->GetView().Center.Equals(ACEWaypoint::Coordinates(At(Frames)), 1e-9));
		// One layout for every slack's worth of sliding, never one a frame.
		const int32 LayoutsAllowed = 2 + FMath::CeilToInt32(SlidPx / double(SPersonalUIMapSurface::LayoutSlackCss));
		TestTrue(FString::Printf(TEXT("%.0f m: following makes no new layout on every frame (%d in %d frames, at most %d)"), Meters, NewLayouts, Frames, LayoutsAllowed),
			NewLayouts <= LayoutsAllowed && NewLayouts < Frames / 4);
		// Two seconds on the list's clock: the list at most twice a second.
		TestTrue(FString::Printf(TEXT("%.0f m: the Waypoints list is worked out at most twice a second (%d in 2 s)"), Meters, NewLists), NewLists <= 5);
		const int32 PicturesAllowed = 2 + FMath::CeilToInt32(SlidPx / double(FPersonalUIMapPainter::SlideMarginPx(Map->GetView())));
		TestTrue(FString::Printf(TEXT("%.0f m: the map's picture is kept and moved, not cut again on every frame (%d builds, at most %d)"), Meters, NewPictures, PicturesAllowed),
			NewPictures <= PicturesAllowed);
		TestTrue(TEXT("the marks and the groups are not worked out again, and no widget is made"), Map->MarkBuilds() == Marks && Map->ClusterBuilds() == Groups
			&& Page->GetRows().Num() == Rows && Page->Builds() == Builds);
		// The layout moved with the map: a mark drawn alone is where its place is on the map now.
		bool bPlaced = true;
		for (const SPersonalUIMapSurface::FSingle& Single : Map->GetSingles())
		{
			const FVector2D Now = FVector2D(Map->MapRectPx().Min) + Single.At + Map->LaidShiftPx();
			bPlaced &= Map->GetMarks().IsValidIndex(Single.Mark) && Now.Equals(Map->PixelOf(Map->GetMarks()[Single.Mark].Map), 0.01);
		}
		TestTrue(FString::Printf(TEXT("%.0f m: the marks drawn alone are at their places on the map (%d)"), Meters, Map->GetSingles().Num()), bPlaced);
		// At rest the layout and the picture are made once more, for exactly what shows.
		OneFrame(At(Frames));
		OneFrame(At(Frames));
		TestTrue(TEXT("at rest: laid out and cut for the resting view, nothing left to move"), Map->LaidShiftPx().IsNearlyZero(1e-6) && Painter.Slide().IsNearlyZero(1e-6));
		const int32 RestLayouts = Map->LayoutBuilds(), RestPictures = Painter.Builds();
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			OneFrame(At(Frames));
		}
		TestTrue(TEXT("at rest: nothing more is made"), Map->LayoutBuilds() == RestLayouts && Painter.Builds() == RestPictures);
	}
	Map->SetNowForTests(TOptional<double>());

	// The tile builder: asked when the view crosses into another tile, not on every frame. With the DAT files, a source of its own.
	if (TestTrue(TEXT("the DAT files are there"), PersonalFarTerrainBake::SourceKey(ACETestDatDirectory()).IsSet()))
	{
		FPersonalUIMapSource::FEnvironment E = FPersonalUIMapSource::DefaultEnvironment();
		E.DatDirectory = [] { return ACETestDatDirectory(); };
		E.FarTerrainTexture = []() -> UTexture2D* { return nullptr; };
		FPersonalUIMapSource Source(E);
		static const FName Name(TEXT("FollowCost"));
		FPersonalUIMapView View;
		View.Size = FIntPoint(484, 522);
		View.PixelsPerUnit = PersonalUIMap::PixelsPerUnitFor(300.0, View.Size.X);
		// Ticks until the view has its tiles; false on a timeout.
		const auto Fill = [&]
		{
			const double Start = FPlatformTime::Seconds();
			do
			{
				Source.Ask(Name, View, EPersonalUIMapShape::Rectangle);
				Source.Tick();
				if (!Source.IsLoading(Name))
				{
					return true;
				}
				FPlatformProcess::Sleep(0.002f);
			} while (FPlatformTime::Seconds() - Start < 120.0);
			return false;
		};
		View.Center = ACEWaypoint::Coordinates(At(0));
		bool bFilled = Fill();
		int32 AskedFrames = 0, Crossings = 0;
		FBox2D Asked = FPersonalUIMapSource::SnapToTiles(PersonalUIMap::VisibleBox(View), View.PixelsPerUnit);
		for (int32 Frame = 1; Frame <= Frames && bFilled; ++Frame)
		{
			View.Center = ACEWaypoint::Coordinates(At(Frame));
			const FBox2D Box = FPersonalUIMapSource::SnapToTiles(PersonalUIMap::VisibleBox(View), View.PixelsPerUnit);
			Crossings += Box == Asked ? 0 : 1;
			Asked = Box;
			const int64 Calls = Source.BuilderCalls();
			Source.Ask(Name, View, EPersonalUIMapShape::Rectangle);
			Source.Tick();
			AskedFrames += Source.BuilderCalls() != Calls ? 1 : 0;
			// A tile on its way is waited for outside the count: the builder is rightly asked while it loads.
			bFilled = Fill();
		}
		TestTrue(TEXT("the view's tiles arrive"), bFilled);
		AddInfo(FString::Printf(TEXT("Following at 300 m across, %d frames: the builder asked on %d frames, %d tile crossings, %d tiles held"), Frames, AskedFrames, Crossings,
			Source.Tiles() ? Source.Tiles()->Num() : 0));
		TestTrue(FString::Printf(TEXT("following asks the builder only on a tile crossing (%d frames of %d, %d crossings)"), AskedFrames, Frames, Crossings),
			AskedFrames <= Crossings && Crossings <= 4);
		Source.Shutdown();
	}
	FPersonalUIMapSource::Get().Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldAtlasPageTest, "ACE.Personal.UI.World.AtlasPage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldAtlasPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldPagesTests;
	namespace Dest = PersonalUIMapDestination;
	namespace Atlas = PersonalUIAtlas;
	FFixture F(TEXT("AtlasPage"));
	PersonalUIScale::SetTestStep(100);
	const TSharedRef<SPersonalUIAtlasPage> Page = SNew(SPersonalUIAtlasPage).WindowId(TEXT("Test"));
	Frame(Page);

	TestEqual(TEXT("the count with thousands separators"), Page->CountText(), FString(TEXT("5,066 of 5,066 Locations")));
	TestEqual(TEXT("every place listed"), Page->GetFiltered().Num(), 5066);
	// Rows only for what shows.
	const int32 RowH = Css(SPersonalUIAtlasPage::RowCss);
	const int32 Fit = Page->GetTable()->ViewPx() / RowH;
	TestTrue(FString::Printf(TEXT("5,066 places, %d row widgets (%d rows fit)"), Page->GetRows().Num(), Fit), Page->GetRows().Num() <= Fit + 2 && Page->GetRows().Num() >= Fit && Page->RowsMade() == Page->GetRows().Num());
	TestTrue(TEXT("the standard scrollbar (standards 3.8), not the chain bar"), !Page->GetTable()->GetBar()->IsChain() && Page->GetTable()->MaxOffsetPx() > 0.f);
	const TArray<FACEWaypointLandmark>& Places = Atlas::Places();
	TestTrue(TEXT("the first row: the first place by name, its type and its location with two decimals"), Page->CellText(0, 0) == Places[0].Name && Page->CellText(0, 1) == Places[0].Type
		&& Page->CellText(0, 2) == ACEWaypoint::Format(Places[0].Coordinates));
	AddInfo(FString::Printf(TEXT("Atlas page: first rows '%s' (%s, %s), '%s'"), *Page->CellText(0, 0), *Page->CellText(0, 1), *Page->CellText(0, 2), *Page->CellText(1, 0)));

	// The type list: All Types, then every type in the data by name.
	{
		const TArray<FString>& Options = Page->TypeOptions();
		TestTrue(TEXT("the type list starts with All Types and has every type"), Options.Num() == Atlas::Types().Num() + 1 && Options[0] == TEXT("All Types") && Options.Contains(TEXT("Dungeon")));
		AddInfo(FString::Printf(TEXT("Atlas page types: %s"), *FString::Join(Options, TEXT(", "))));
		const int32 DungeonOption = Options.IndexOfByKey(FString(TEXT("Dungeon")));
		Page->SetType(DungeonOption);
		Frame(Page);
		bool bAll = Page->GetFiltered().Num() > 0;
		for (const int32 Index : Page->GetFiltered())
		{
			bAll &= Places[Index].Type == TEXT("Dungeon");
		}
		TestTrue(TEXT("a type: only its places"), bAll);
		TestEqual(TEXT("the count follows"), Page->CountText(), FString::Printf(TEXT("%d of 5,066 Locations"), Page->GetFiltered().Num()));
		// Search by Name with the type.
		Page->SetSearch(TEXT("cave"));
		Frame(Page);
		bool bMatch = Page->GetFiltered().Num() > 0;
		for (const int32 Index : Page->GetFiltered())
		{
			bMatch &= Places[Index].Type == TEXT("Dungeon") && Places[Index].Name.Contains(TEXT("cave"), ESearchCase::IgnoreCase);
		}
		TestTrue(TEXT("Search by Name keeps the places whose name contains the text"), bMatch);
		Page->SetType(0);
		Page->SetSearch(TEXT("zzz no such place"));
		Frame(Page);
		TestTrue(TEXT("no match: no rows, nothing to scroll"), Page->GetFiltered().Num() == 0 && Page->CellText(0, 0).IsEmpty() && Page->GetTable()->MaxOffsetPx() == 0.f && Page->CountText() == TEXT("0 of 5,066 Locations"));
		Page->SetSearch(FString());
		Frame(Page);
		TestEqual(TEXT("the search cleared: every place again"), Page->GetFiltered().Num(), 5066);
	}

	// Scrolling moves the same row widgets to the places that come into view.
	{
		const int32 Made = Page->RowsMade();
		Page->ScrollToPlace(2500);
		Frame(Page);
		TestEqual(TEXT("scrolled: the first row is the place scrolled to"), Page->FirstShown(), 2500);
		TestEqual(TEXT("its texts"), Page->CellText(0, 0), Places[Page->GetFiltered()[2500]].Name);
		TestEqual(TEXT("no row widget was made for it"), Page->RowsMade(), Made);
		// Still: nothing is worked out.
		const int32 Updates = Page->RowUpdates();
		constexpr int32 Frames = 5000;
		double Start = FPlatformTime::Seconds();
		for (int32 I = 0; I < Frames; ++I)
		{
			Page->Refresh();
		}
		const double Still = (FPlatformTime::Seconds() - Start) * 1e6 / Frames;
		TestTrue(TEXT("still frames give no row a new place and make no widget"), Page->RowUpdates() == Updates && Page->RowsMade() == Made);
		// Scrolling a row a frame.
		constexpr int32 ScrollFrames = 500;
		Start = FPlatformTime::Seconds();
		for (int32 I = 0; I < ScrollFrames; ++I)
		{
			Page->ScrollToPlace(1000 + I);
			Page->Refresh();
		}
		const double Scrolling = (FPlatformTime::Seconds() - Start) * 1e6 / ScrollFrames;
		TestEqual(TEXT("scrolling makes no widget either"), Page->RowsMade(), Made);
		AddInfo(FString::Printf(TEXT("Atlas page, the table's own work a frame (without Slate's paint): still %.3f us; scrolling one row a frame %.1f us (%d row widgets for 5,066 places)"),
			Still, Scrolling, Page->GetRows().Num()));
		Page->ScrollToPlace(0);
		Frame(Page);
	}

	// A click on a row: the destination, the Map page's view centered there, the Map page not opened, its zoom kept.
	{
		PersonalUIWorld::CenterOnCharacter(TEXT("test"));
		const double Zoom = PersonalUIWorld::ZoomMeters(false);
		const int32 Windows = PersonalUIMenu::OpenWindows().Num();
		TestTrue(TEXT("no destination: nothing after Destination"), Page->DestinationName().IsEmpty() && Page->DestinationCoordinates().IsEmpty() && Page->SelectedFiltered() == INDEX_NONE);
		const FACEWaypointLandmark Ninth = Places[Page->GetFiltered()[9]];
		Page->GetRows()[9]->Click();
		Frame(Page);
		TestTrue(TEXT("a click on a row: the place is the destination"), Dest::Has() && Dest::Get().Coordinates == Ninth.Coordinates && Dest::Get().Name == Ninth.Name);
		TestTrue(TEXT("the Map page's view is centered on it"), !PersonalUIWorld::IsFollowing() && PersonalUIWorld::Center() == Ninth.Coordinates);
		TestEqual(TEXT("its zoom is kept"), PersonalUIWorld::ZoomMeters(false), Zoom);
		TestEqual(TEXT("the Map page is not opened"), PersonalUIMenu::OpenWindows().Num(), Windows);
		TestTrue(TEXT("the chosen row is lit"), Page->SelectedFiltered() == 9 && Page->GetRows()[9]->IsSelected() && !Page->GetRows()[8]->IsSelected());
		TestTrue(TEXT("under the table: the place's name and its coordinates"), Page->DestinationName() == Ninth.Name && Page->DestinationCoordinates() == ACEWaypoint::Format(Ninth.Coordinates));
		// A destination that is no atlas place: the coordinates alone.
		Dest::Set(FVector2D(12.345, -67.891), FString(), 0, TEXT("test"));
		Frame(Page);
		TestTrue(TEXT("a destination that is no atlas place: the coordinates alone, no row lit"), Page->DestinationName().IsEmpty() && Page->DestinationCoordinates() == TEXT("67.89S, 12.35E")
			&& Page->SelectedFiltered() == INDEX_NONE);
		Dest::Clear(TEXT("test"));
		Frame(Page);
		TestTrue(TEXT("cleared: nothing after Destination"), Page->DestinationCoordinates().IsEmpty());
	}

	// An import: the count follows (the picker itself is his; the file's text goes the same way).
	{
		int32 Added = 0;
		FString Error;
		TestTrue(TEXT("an import"), Atlas::ImportText(TEXT("<locations><loc name=\"Aaa Test Place\" type=\"Landmark\" NS=\"1.5\" EW=\"2.5\" /></locations>"), Added, Error) && Added == 1);
		Frame(Page);
		TestEqual(TEXT("the count follows the import"), Page->CountText(), FString(TEXT("5,067 of 5,067 Locations")));
		TestTrue(TEXT("the new place is in the table"), Page->GetFiltered().ContainsByPredicate([&Places](int32 Index) { return Places[Index].Name == TEXT("Aaa Test Place"); }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldWindowSizeTest, "ACE.Personal.UI.World.WindowSize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldWindowSizeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldPagesTests;
	FFixture F(TEXT("WindowSize"));
	PersonalUIScale::SetTestStep(100);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.SetScreen(FIntPoint(1600, 1200), 100);
	D.Options = FPersonalUIDeskOptions();
	D.Options.bUiLocked = false;
	D.Options.bSnap = false;
	D.SetSaved(PersonalUIMenu::MapPageId, nullptr);
	const int32 MapPage = PersonalUIMenu::FindPage(World(), TEXT("Map")), AtlasPage = PersonalUIMenu::FindPage(World(), TEXT("Atlas"));
	const FString Id = PersonalUIMenu::OpenNew(World(), MapPage, FString(), TEXT("test"));
	D.MoveTo(Id, FIntPoint(100, 100));
	const FIntPoint Normal(872, 692);
	TestTrue(TEXT("the Map page opens at the normal size"), D.InsidePx(Id) == Normal && PersonalUIMenu::IsMapShown(Id));
	const auto Drag = [&](EPersonalUIZone Zone, FIntPoint Delta)
	{
		const bool bBegan = D.BeginDrag(Id, Zone);
		if (bBegan)
		{
			D.DragTo(Delta, false);
			D.EndDrag();
		}
		return bBegan;
	};
	// By the right and the bottom edge, by the pixel.
	TestTrue(TEXT("the right edge can be dragged on the Map page"), Drag(EPersonalUIZone::Right, FIntPoint(137, 0)));
	TestTrue(FString::Printf(TEXT("wider by the pixel (%d by %d)"), D.InsidePx(Id).X, D.InsidePx(Id).Y), D.InsidePx(Id) == Normal + FIntPoint(137, 0));
	TestTrue(TEXT("the bottom edge too"), Drag(EPersonalUIZone::Bottom, FIntPoint(0, 61)) && D.InsidePx(Id) == Normal + FIntPoint(137, 61));
	TestTrue(TEXT("and the corner"), Drag(EPersonalUIZone::BottomRight, FIntPoint(183, 139)) && D.InsidePx(Id) == Normal + FIntPoint(320, 200));
	TestFalse(TEXT("the left and the top edge do not size it"), Drag(EPersonalUIZone::Left, FIntPoint(-50, 0)) || Drag(EPersonalUIZone::Top, FIntPoint(0, -50)));
	// Kept as Page.Map, per computer.
	const FPersonalUIWindowSaved* Kept = D.FindSaved(PersonalUIMenu::MapPageId);
	TestTrue(TEXT("kept as Page.Map (1192 by 892 inside)"), Kept && Kept->bHasSize && Kept->InsideCss.Equals(FVector2D(1192.0, 892.0), 0.01));
	// Never smaller than the normal size.
	Drag(EPersonalUIZone::BottomRight, FIntPoint(-900, -900));
	TestTrue(TEXT("never smaller than the normal 880 by 700"), D.InsidePx(Id) == Normal && D.Rect(Id).Size() == FIntPoint(880, 700));
	// Up to the screen.
	Drag(EPersonalUIZone::BottomRight, FIntPoint(5000, 5000));
	const FIntRect Rect = D.Rect(Id);
	TestTrue(FString::Printf(TEXT("up to the screen and no further (right %d, bottom %d of 1600 by 1200)"), Rect.Max.X, Rect.Max.Y), Rect.Max.X <= 1600 && Rect.Max.Y <= 1200 && Rect.Max.X >= 1590 && Rect.Max.Y >= 1190);
	Drag(EPersonalUIZone::BottomRight, FIntPoint(-5000, -5000));
	Drag(EPersonalUIZone::BottomRight, FIntPoint(320, 200));
	TestTrue(TEXT("1200 by 900 again"), D.Rect(Id).Size() == FIntPoint(1200, 900));
	// The other pages keep the normal size; the Map page's size comes back with it.
	PersonalUIMenu::Show(Id, World(), AtlasPage, TEXT("test"));
	TestTrue(TEXT("the Atlas page has the normal size"), D.InsidePx(Id) == Normal);
	TestFalse(TEXT("and cannot be sized"), Drag(EPersonalUIZone::Right, FIntPoint(50, 0)) || Drag(EPersonalUIZone::Bottom, FIntPoint(0, 50)));
	PersonalUIMenu::Show(Id, World(), MapPage, TEXT("test"));
	TestTrue(TEXT("back on the Map page: its kept size"), D.InsidePx(Id) == Normal + FIntPoint(320, 200));
	// The Backpack keeps its bottom edge only.
	PersonalUIMenu::Show(Id, PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, TEXT("test"));
	const FIntPoint Backpack = D.InsidePx(Id);
	TestFalse(TEXT("the Backpack's right edge does not size it"), Drag(EPersonalUIZone::Right, FIntPoint(80, 0)));
	TestTrue(TEXT("the Backpack keeps the normal width"), Backpack.X == 872 && D.InsidePx(Id).X == 872);
	// Closed and opened again; a smaller screen shortens it to fit.
	PersonalUIMenu::CloseAll(TEXT("test"));
	const FString Again = PersonalUIMenu::OpenNew(World(), MapPage, FString(), TEXT("test"));
	TestTrue(TEXT("opened again: the kept size"), D.InsidePx(Again) == Normal + FIntPoint(320, 200));
	D.SetScreen(FIntPoint(1000, 800), 100);
	TestTrue(FString::Printf(TEXT("a screen it no longer fits: shortened to fit (%d by %d)"), D.Rect(Again).Width(), D.Rect(Again).Height()), D.Rect(Again).Width() <= 1000 && D.Rect(Again).Height() <= 800
		&& D.Rect(Again).Width() >= 880 && D.Rect(Again).Height() >= 700);
	D.SetSaved(PersonalUIMenu::MapPageId, nullptr);
	return true;
}

#endif
