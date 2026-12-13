#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Brushes/SlateColorBrush.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIAtlasPage.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUICoordinateLink.h"
#include "Personal/UI/PersonalUIGemHeading.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapPage.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIQuests.h"
#include "Personal/UI/PersonalUIQuestsModel.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Tests/Personal/PersonalUITerrainTestData.h"
#include "Widgets/Layout/SBorder.h"

/**
 * New interface, map build 2 (2026-12-04), with the chat tests' setup (a game instance with its client, session and DAT files, the
 * binder from the DAT layout, the new interface on): a chat coordinate link's click, Toggle Chat Entry to the window used last,
 * retail's World panel taken over, and the pictures.
 */
namespace PersonalUIWorldLinksTests
{
	using namespace PersonalUIChatTests;

	FACEPosition Holtburg()
	{
		FACEPosition P;
		P.CellId = int32(0xA9B40000u);
		P.Location = FVector(84.0, 12.0, 0.0);
		return P;
	}

	int32 World()
	{
		return PersonalUIMenu::FindSection(TEXT("World"));
	}

	bool FrontShows(int32 Section, int32 Page)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == Section && PersonalUIMenu::PageOf(Front) == Page;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldChatLinkTest, "ACE.Personal.UI.World.ChatLink",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldChatLinkTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldLinksTests;
	namespace Dest = PersonalUIMapDestination;
	FChatWorld W(TEXT("PersonalUIWorldChatLink"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	Dest::ResetForTests();
	PersonalUIWorld::ResetForTests();
	ON_SCOPE_EXIT
	{
		Dest::ResetForTests();
		PersonalUIWorld::ResetForTests();
		PersonalUIMenu::CloseAll(TEXT("test"));
	};
	W.Show(100, FIntPoint(1200, 800), FIntRect(40, 400, 700, 660));
	W.Line(TEXT("No coordinates in this line."));
	W.Line(TEXT("Meet me at 42.1N, 33.6E by the well, then at 10.5S 20.25W."));
	Chat::SyncForTests();
	const TArray<Chat::FRow>& Rows = Chat::Rows();
	if (!TestTrue(TEXT("two own rows"), Rows.Num() == 2 && Rows[0].Block.IsValid() && Rows[1].Block.IsValid()))
	{
		return false;
	}
	UACERetailTextBlock* Plain = Rows[0].Block.Get();
	UACERetailTextBlock* Linked = Rows[1].Block.Get();
	TestEqual(TEXT("a line without coordinates has no link"), Plain->TextLinks.Num(), 0);
	const FString Text = Linked->GetText().ToString();
	const int32 First = Text.Find(TEXT("42.1N, 33.6E")), Second = Text.Find(TEXT("10.5S 20.25W"));
	TestTrue(TEXT("both coordinate pairs of a line are links, each over its own text"), Linked->TextLinks.Num() == 2 && Linked->TextLinks[0] == FIntPoint(First, First + 12)
		&& Linked->TextLinks[1] == FIntPoint(Second, Second + 12));
	// His row draws a link (its blue, the line under it, the hand) where IsLinkAt says so: with the new interface on, whether
	// Waypoint is enabled or not (the own links do not ask his plugin host).
	TestTrue(TEXT("the row shows the links while the new interface is on"), Linked->IsLinkAt(First + 3) && Linked->IsLinkAt(Second) && !Linked->IsLinkAt(0) && !Linked->IsLinkAt(First + 12));
	TestTrue(TEXT("in his link blue, as the Contracts links"), Linked->GetGlyphColor(First + 3, FLinearColor::White) == SPersonalUICoordinateLink::Color(EPersonalUIPressLook::Ready));
	FPersonalNewInterface::SetActive(false);
	TestFalse(TEXT("not with the new interface off"), Linked->IsLinkAt(First + 3));
	FPersonalNewInterface::SetActive(true);
	// The click, as his row hands it over on a release over a link (OnLinkClicked with the character's index).
	const int32 Windows = PersonalUIMenu::OpenWindows().Num();
	const double Zoom = PersonalUIWorld::ZoomMeters(false);
	TestFalse(TEXT("no destination before the click"), Dest::Has());
	TestTrue(TEXT("a click on the first link is taken"), Linked->OnLinkClicked && Linked->OnLinkClicked(First + 3));
	TestTrue(TEXT("it sets the own destination"), Dest::Has() && Dest::Get().Coordinates.Equals(FVector2D(33.6, 42.1), 1e-9) && Dest::Get().DungeonLandblock == 0);
	TestTrue(TEXT("and centers the Map page's view on it, its zoom kept"), !PersonalUIWorld::IsFollowing() && PersonalUIWorld::Center().Equals(FVector2D(33.6, 42.1), 1e-9)
		&& PersonalUIWorld::ZoomMeters(false) == Zoom);
	TestEqual(TEXT("the Map page is not opened"), PersonalUIMenu::OpenWindows().Num(), Windows);
	TestTrue(TEXT("a click on the second link"), Linked->OnLinkClicked(Second + 1) && Dest::Get().Coordinates.Equals(FVector2D(-20.25, -10.5), 1e-9));
	TestFalse(TEXT("a click beside the links is not a link's"), Linked->OnLinkClicked(1));
	// A line with a sender keeps its click on the name; the link comes first only on the link.
	W.Line(TEXT("Asheron tells you, \"go to 5.0N, 6.0E\""), ACEChatMessageType::Tell, TEXT("Asheron"));
	Chat::SyncForTests();
	UACERetailTextBlock* Tell = Chat::Rows().Last().Block.Get();
	TestTrue(TEXT("a tell with coordinates: the sender's click and the link both"), Tell->OnTextClicked.IsBound() && Tell->TextLinks.Num() == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldToggleChatEntryTest, "ACE.Personal.UI.World.ToggleChatEntry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldToggleChatEntryTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldLinksTests;
	FChatWorld W(TEXT("PersonalUIWorldToggleChatEntry"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	const bool bHidWas = Chat::HideInputs();
	ON_SCOPE_EXIT { Chat::SetHideInputs(bHidWas, TEXT("test")); };
	Chat::SetHideInputs(false, TEXT("test"));
	W.Show(100, FIntPoint(1200, 800), FIntRect(40, 400, 700, 660));
	W.ShowWindow(2, FIntRect(720, 400, 1100, 660));
	FChatScene Scene(DeskRoot(), FIntPoint(1200, 800), true);
	Scene.Paint();
	FSlateApplication& Slate = FSlateApplication::Get();
	const auto Toggle = [&]
	{
		Slate.ProcessKeyDownEvent(FKeyEvent(EKeys::Tab, FModifierKeysState(), 0, false, 0, 0));
		Slate.ProcessKeyUpEvent(FKeyEvent(EKeys::Tab, FModifierKeysState(), 0, false, 0, 0));
		Scene.Paint();
	};
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	TestEqual(TEXT("no input used yet: the main one"), Chat::LastUsedInput(), 0);
	Toggle();
	TestTrue(TEXT("Toggle Chat Entry, nothing used before: the main input"), Chat::IsInputFocused(0) && !Chat::IsInputFocused(2));
	Toggle();
	TestFalse(TEXT("again: back to the game"), Chat::IsInputFocused(0));
	// Chat window 2's input is used (a press on it ends in FocusInput).
	Chat::InputBoxPressed(2);
	Scene.Paint();
	TestTrue(TEXT("chat window 2's input has the keyboard"), Chat::IsInputFocused(2));
	TestEqual(TEXT("it is the window used last"), Chat::LastUsedInput(), 2);
	Toggle();
	TestFalse(TEXT("Toggle Chat Entry in it: back to the game"), Chat::IsInputFocused(2));
	Toggle();
	TestTrue(TEXT("Toggle Chat Entry goes to the chat window used last, as retail and as his"), Chat::IsInputFocused(2) && !Chat::IsInputFocused(0));
	Toggle();
	// Its input hidden: the main input.
	Chat::SetHideInputs(true, TEXT("test"));
	Chat::SyncForTests();
	Scene.Paint();
	TestEqual(TEXT("its input hidden: the main window counts"), Chat::LastUsedInput(), 0);
	Toggle();
	TestTrue(TEXT("Toggle Chat Entry with that window's input hidden: the main input"), Chat::IsInputFocused(0));
	Toggle();
	Chat::SetHideInputs(false, TEXT("test"));
	Chat::SyncForTests();
	Scene.Paint();
	// Used again, then closed: the main input.
	Chat::InputBoxPressed(2);
	Scene.Paint();
	Toggle();
	Chat::SetWindowOpen(2, false, TEXT("test"));
	Chat::SyncForTests();
	Scene.Paint();
	TestEqual(TEXT("that window closed: the main window counts"), Chat::LastUsedInput(), 0);
	Toggle();
	TestTrue(TEXT("Toggle Chat Entry with that window closed: the main input"), Chat::IsInputFocused(0));
	Toggle();
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldTakeoverTest, "ACE.Personal.UI.World.Takeover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldTakeoverTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldLinksTests;
	FChatWorld W(TEXT("PersonalUIWorldTakeover"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIMenu::RegisterKeys();
	ON_SCOPE_EXIT { PersonalUIMenu::CloseAll(TEXT("test")); };
	const TCHAR* Panel = TEXT("WorldPanel_Field");
	const int32 Map = PersonalUIMenu::FindPage(World(), TEXT("Map")), House = PersonalUIMenu::FindPage(World(), TEXT("House"));
	const auto Visible = [&](const TCHAR* Name)
	{
		const TSharedPtr<FACEUIElement> Element = W.Manager->FindElementByName(Name);
		return Element.IsValid() && Element->bVisible;
	};
	TestTrue(TEXT("retail's World panel is taken over"), FPersonalNewInterface::HasPageTakeover(Panel));
	TestEqual(TEXT("the World section's key page is Map"), PersonalUIMenu::KeyPage(World()), Map);
	// Retail's World key (ToggleGameplayPanel without a tab).
	W.Binder->ToggleGameplayPanel(Panel);
	TestTrue(TEXT("the World key opens the new section on Map"), FrontShows(World(), Map));
	TestFalse(TEXT("the retail panel stays closed"), Visible(Panel));
	W.Binder->ToggleGameplayPanel(Panel);
	TestEqual(TEXT("the World key again closes it"), PersonalUIMenu::OpenWindows().Num(), 0);
	// Toggle House Panel (its tab).
	W.Binder->ToggleGameplayPanel(Panel, TEXT("HousePage"));
	TestTrue(TEXT("Toggle House Panel opens the House page (empty)"), FrontShows(World(), House) && !Visible(Panel));
	W.Binder->ToggleGameplayPanel(Panel, TEXT("HousePage"));
	TestEqual(TEXT("again closes it"), PersonalUIMenu::OpenWindows().Num(), 0);
	// The toolbar's World button (ShowPanelPage, no tab): Map; a window on the section comes to the front and keeps its page.
	W.Binder->OpenGameplayPanel(Panel);
	TestTrue(TEXT("the toolbar's World button: Map"), FrontShows(World(), Map) && !Visible(Panel));
	PersonalUIMenu::OnPageTab(PersonalUIMenu::FrontWindow(), PersonalUIMenu::FindPage(World(), TEXT("Atlas")));
	W.Binder->OpenGameplayPanel(Panel);
	TestTrue(TEXT("with the section open it stays on its page"), FrontShows(World(), PersonalUIMenu::FindPage(World(), TEXT("Atlas"))) && PersonalUIMenu::OpenWindows().Num() == 1);
	PersonalUIMenu::CloseAll(TEXT("test"));
	// With the new interface off his panel is his again.
	FPersonalNewInterface::SetActive(false);
	W.Binder->ToggleGameplayPanel(Panel);
	TestEqual(TEXT("the new interface off: no new window"), PersonalUIMenu::OpenWindows().Num(), 0);
	W.Binder->ToggleGameplayPanel(Panel);
	FPersonalNewInterface::SetActive(true);
	FPersonalUIMapSource::Get().Shutdown();
	return true;
}

namespace PersonalUIWorldLinksTests
{
	const FSlateColorBrush& Ground()
	{
		static const FSlateColorBrush Brush(FLinearColor(FColor(0x30, 0x30, 0x34)));
		return Brush;
	}

	/** Renders until the map of the Map page is there: the far view, and no tile on its way (or a dungeon complete). */
	FPicture RenderMap(const TSharedRef<SWidget>& Root, FIntPoint Screen, bool bDungeon, bool& bOutReady)
	{
		FPersonalUIMapSource& Source = FPersonalUIMapSource::Get();
		const double Start = FPlatformTime::Seconds();
		bOutReady = false;
		while (FPlatformTime::Seconds() - Start < 180.0)
		{
			Render(Root, Screen);
			Source.Tick();
			bOutReady = bDungeon ? Source.Dungeon().IsComplete() : (Source.FarTexture() != nullptr && !Source.IsLoading(SPersonalUIMapSurface::ViewName()));
			if (bOutReady)
			{
				break;
			}
			FPlatformProcess::Sleep(0.005f);
		}
		Render(Root, Screen);
		return Render(Root, Screen);
	}

	FPicture Enlarge(const FPicture& P, int32 Times)
	{
		FPicture Out;
		Out.W = P.W * Times;
		Out.H = P.H * Times;
		Out.Pixels.SetNumUninitialized(Out.W * Out.H);
		for (int32 Y = 0; Y < Out.H; ++Y)
		{
			for (int32 X = 0; X < Out.W; ++X)
			{
				Out.Pixels[Y * Out.W + X] = P.At(X / Times, Y / Times);
			}
		}
		return Out;
	}

	FPicture Stack(const FPicture& A, const FPicture& B)
	{
		FPicture Out;
		Out.W = FMath::Max(A.W, B.W);
		Out.H = A.H + B.H;
		Out.Pixels.Init(FColor(0x30, 0x30, 0x34), Out.W * Out.H);
		for (int32 Y = 0; Y < A.H; ++Y)
		{
			FMemory::Memcpy(&Out.Pixels[Y * Out.W], &A.Pixels[Y * A.W], A.W * sizeof(FColor));
		}
		for (int32 Y = 0; Y < B.H; ++Y)
		{
			FMemory::Memcpy(&Out.Pixels[(A.H + Y) * Out.W], &B.Pixels[Y * B.W], B.W * sizeof(FColor));
		}
		return Out;
	}

	FIntRect RectOf(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget)
		{
			return FIntRect();
		}
		const FGeometry& G = Widget->GetPaintSpaceGeometry();
		const FVector2f P = G.GetAbsolutePosition(), S = G.GetAbsoluteSize();
		const FIntPoint Min(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y));
		return FIntRect(Min, Min + FIntPoint(FMath::RoundToInt(S.X), FMath::RoundToInt(S.Y)));
	}
}

/**
 * The pictures of map build 2, with the character at a fixed place (Holtburg, as the build 1 pictures). At every step: the Map page
 * at the normal size with a destination, the Atlas page with a chosen row. At 100%: the Map page at 1200 by 900, the Map page indoors
 * with Dungeon Layout, the Contracts page with its links, a chat row with a coordinate link, the two title lines with their gems
 * enlarged 3 times.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldPicturesTest, "ACE.Personal.UI.World.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldLinksTests;
	namespace Dest = PersonalUIMapDestination;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FChatWorld W(TEXT("PersonalUIWorldPictures"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	PersonalUIControls::SetListInPlaceForTests(true);
	PersonalUIHud::SetCharacterForTests(TEXT("test/pictures"));
	Dest::ResetForTests();
	PersonalUIWorld::ResetForTests();
	const FACEPosition Here = Holtburg();
	const FVector2D HereMap = ACEWaypoint::Coordinates(Here);
	PersonalUIWorld::SetPlayerForTests(Here);
	PersonalUIWorld::SetDateTimeForTests(FString(TEXT("Frostfell 29, 122 P.Y.  Midsong")));
	PersonalUIAtlas::SetPathsForTests(FString(), FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIWorldPictures.atlas.json"));
	IFileManager::Get().Delete(*PersonalUIAtlas::SavedPath(), false, true, true);
	PersonalUIAtlas::WaitForTests();
	PersonalUIMenu::RegisterKeys();
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	ON_SCOPE_EXIT
	{
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIQuests::SetSnapshotForTests(nullptr);
		PersonalUIQuests::ResetForTests();
		D.SetSaved(PersonalUIMenu::MapPageId, nullptr);
		Dest::ResetForTests();
		PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
		PersonalUIWorld::SetDateTimeForTests(TOptional<FString>());
		PersonalUIWorld::ResetForTests();
		PersonalUIAtlas::SetPathsForTests(FString(), FString());
		PersonalUIHud::SetCharacterForTests(FString());
		PersonalUIControls::SetListInPlaceForTests(false);
		FPersonalUIMapSource::Get().Shutdown();
	};
	const FString Out = PictureDir() / TEXT("World");
	const int32 MapPage = PersonalUIMenu::FindPage(World(), TEXT("Map")), AtlasPage = PersonalUIMenu::FindPage(World(), TEXT("Atlas"));
	const auto MapWidget = [] { return StaticCastSharedPtr<SPersonalUIMapPage>(PersonalUIWorld::PageForTests(EPersonalUIWorldPage::Map)); };
	const auto AtlasWidget = [] { return StaticCastSharedPtr<SPersonalUIAtlasPage>(PersonalUIWorld::PageForTests(EPersonalUIWorldPage::Atlas)); };
	TArray<FString> Made;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1400.f, Step), Css(1100.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		D.Options.bUiLocked = false;
		D.Options.bSnap = false;
		D.SetSaved(PersonalUIMenu::MapPageId, nullptr);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		PersonalUIMenu::CloseAll(TEXT("test"));
		for (int32 N = 1; N <= 4; ++N)
		{
			PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
		}
		PersonalUIWorld::CenterOnCharacter(TEXT("test"));
		PersonalUIWorld::SetZoomMeters(false, PersonalUIWorld::DefaultZoomMeters, nullptr);
		Dest::Set(HereMap + FVector2D(0.62, 0.41), FString(), 0, TEXT("test"));
		const auto Save = [&](const TCHAR* Name, const FPicture& Picture)
		{
			const FString Path = Out / FString::Printf(TEXT("%d/%s.png"), Step, Name);
			SavePng(Path, Picture);
			Made.Add(FString::Printf(TEXT("%d/%s"), Step, Name));
		};

		// The Map page at the normal size, with a destination.
		const FString Id = PersonalUIMenu::OpenNew(World(), MapPage, FString(), TEXT("test"));
		D.MoveTo(Id, FIntPoint(Css(60.f, Step), Css(60.f, Step)));
		bool bReady = false;
		FPicture Picture = RenderMap(Root, Screen, false, bReady);
		const TSharedPtr<SPersonalUIMapPage> Map = MapWidget();
		if (!TestTrue(At + TEXT(": the Map page shows, its map loaded"), Map.IsValid() && bReady))
		{
			continue;
		}
		TestTrue(At + TEXT(": the Map page's window has the normal size"), D.InsidePx(Id) == FIntPoint(Css(872.f, Step), Css(692.f, Step)));
		Save(TEXT("Map_Page"), Crop(Picture, D.Rect(Id)));
		// Plan 47: at 100%, both Map options on (2 km across: 50 m lines), with the world's data from the bake.
		if (Step == 100)
		{
			if (const PersonalUITerrain::FDataPtr TerrainData = PersonalUITerrainTestData::World())
			{
				using PersonalUITerrain::EOption;
				PersonalUITerrain::SetDataForTests(TerrainData);
				PersonalUITerrain::SetOn(EOption::MapRed, true, TEXT("test"));
				PersonalUITerrain::SetOn(EOption::MapLines, true, TEXT("test"));
				RenderMap(Root, Screen, false, bReady);
				const FPersonalUITerrainLayer& Layer = Map->GetSurface()->GetTerrain();
				const_cast<FPersonalUITerrainLayer&>(Layer).WaitForTests();
				const FPicture WithTerrain = RenderMap(Root, Screen, false, bReady);
				Save(TEXT("Map_Page_Terrain"), Crop(WithTerrain, D.Rect(Id)));
				TestTrue(FString::Printf(TEXT("Map page, both Map options on: the layer is drawn, %d m lines (%d x %d texels, %.1f ms)"), Layer.MadeFor().Step, Layer.MadeFor().Texels.X,
					Layer.MadeFor().Texels.Y, Layer.LastBuildMs()), Layer.Texture() != nullptr && Layer.MadeFor().Step == 50 && Layer.MadeFor().bRed && Layer.MadeFor().bLines);
				PersonalUITerrain::SetOn(EOption::MapRed, false, TEXT("test"));
				PersonalUITerrain::SetOn(EOption::MapLines, false, TEXT("test"));
				PersonalUITerrain::SetDataForTests(nullptr);
				Picture = RenderMap(Root, Screen, false, bReady);
				TestTrue(TEXT("Map page, the options off again: no layer"), Layer.Texture() == nullptr);
			}
			else
			{
				AddInfo(TEXT("No terrain data (no DAT files): the Map page's terrain picture is skipped."));
			}
		}
		// The pieces' places against the mock-up's measures (css px in the window: the map at 20, 142; 500 by 538; the column at 540).
		const FIntRect Window = D.Rect(Id);
		const FIntRect Area = RectOf(Map->GetSurface());
		TestTrue(FString::Printf(TEXT("%s: the map area at %d, %d in the window, %d by %d"), *At, Area.Min.X - Window.Min.X, Area.Min.Y - Window.Min.Y, Area.Width(), Area.Height()),
			FMath::Abs(Area.Min.X - Window.Min.X - Css(20.f, Step)) <= 1 && FMath::Abs(Area.Min.Y - Window.Min.Y - Css(142.f, Step)) <= 2 && FMath::Abs(Area.Width() - Css(500.f, Step)) <= 1
			&& FMath::Abs(Area.Height() - Css(538.f, Step)) <= 2);
		{
			// The map is drawn: the middle of the map area is not the plain ground, and its border is the wooden band.
			const FColor Middle = Picture.At(Area.Min.X + Area.Width() / 2 + Css(40.f, Step), Area.Min.Y + Area.Height() / 2 + Css(60.f, Step));
			const FColor Plain = FPersonalUIMapPainter::GroundColor().ToFColor(true);
			TestTrue(At + TEXT(": the map shows land or sea, not the plain ground"), FMath::Abs(int32(Middle.R) - Plain.R) + FMath::Abs(int32(Middle.G) - Plain.G) + FMath::Abs(int32(Middle.B) - Plain.B) > 12);
			// (2 css px in: the band's outer part, clear of the tick marks.)
			const FColor Band = Picture.At(Area.Min.X + Css(2.f, Step), Area.Min.Y + Area.Height() / 2 + 1);
			TestTrue(At + TEXT(": the border's wooden band"), Band.R > Band.B + 30 && Band.R > 70);
		}
		if (Step == 100)
		{
			// The two title lines with their gems, enlarged 3 times.
			const FIntRect Dereth = RectOf(Map->GetMapHeading()), Destination = RectOf(Map->GetDestinationHeading());
			const FIntPoint Grow(4, 10);
			Save(TEXT("Map_TitleLines_x3"), Stack(Enlarge(Crop(Picture, FIntRect(Dereth.Min - Grow, Dereth.Max + Grow)), 3), Enlarge(Crop(Picture, FIntRect(Destination.Min - Grow, Destination.Max + Grow)), 3)));
			AddInfo(FString::Printf(TEXT("Map page at 100%%: the map area %d by %d at 880 by 700 (the map inside its border %d by %d)"), Area.Width(), Area.Height(),
				Map->GetSurface()->GetView().Size.X, Map->GetSurface()->GetView().Size.Y));

			{
				// The cost of a frame with the Map page open: Slate's layout pass, ticks and paint of the whole desk (the window, its
				// tab rows and the page) into an element list, without the renderer. A pass is one frame.
				FChatScene Scene(DeskRoot(), Screen, false);
				Scene.Paint();
				constexpr int32 Paints = 150;
				double Start = FPlatformTime::Seconds();
				for (int32 I = 0; I < Paints; ++I)
				{
					Scene.Paint();
				}
				const double Still = (FPlatformTime::Seconds() - Start) * 1000.0 / (2 * Paints);
				const int32 Layouts = Map->GetSurface()->LayoutBuilds();
				Start = FPlatformTime::Seconds();
				for (int32 I = 0; I < Paints; ++I)
				{
					Map->GetSurface()->DragBy(FVector2D(I % 2 ? 3.0 : -3.0, 1.0));
					Scene.Paint();
				}
				// Each Paint is two passes: the one in which the map moved, and a still one.
				const double Panning = (FPlatformTime::Seconds() - Start) * 1000.0 / Paints - Still;
				TestEqual(TEXT("the still frames worked out no places"), Map->GetSurface()->LayoutBuilds(), Layouts + Paints);
				AddInfo(FString::Printf(TEXT("Map page open at 100%% (880 by 700), a frame of the whole desk (Slate's layout pass, ticks and paint, no renderer): still %.3f ms; a frame in which the map is panned %.3f ms"),
					Still, Panning));
				PersonalUIWorld::CenterOnCharacter(TEXT("test"));
				Render(Root, Screen);
			}

			// At 1200 by 900: dragged by its corner.
			// (A render reads the desk's options from the client again: unlocked once more for the drag.)
			D.Options.bUiLocked = false;
			D.Options.bSnap = false;
			if (TestTrue(TEXT("the Map page's corner can be dragged"), D.BeginDrag(Id, EPersonalUIZone::BottomRight)))
			{
				D.DragTo(FIntPoint(320, 200), false);
				D.EndDrag();
			}
			Picture = RenderMap(Root, Screen, false, bReady);
			TestTrue(TEXT("the Map page at 1200 by 900"), D.Rect(Id).Size() == FIntPoint(1200, 900) && bReady);
			const FIntRect Large = RectOf(Map->GetSurface());
			TestTrue(FString::Printf(TEXT("the map area takes the room: %d by %d"), Large.Width(), Large.Height()), Large.Width() == 820 && FMath::Abs(Large.Height() - 738) <= 2);
			TestTrue(TEXT("the column keeps its width at the window's right"), RectOf(Map->GetDestinationHeading()).Width() == 320 && RectOf(Map->GetDestinationHeading()).Max.X == D.Rect(Id).Max.X - 4 - 16);
			AddInfo(FString::Printf(TEXT("Map page at 100%%: the map area %d by %d at 1200 by 900"), Large.Width(), Large.Height()));
			Save(TEXT("Map_Page_1200x900"), Crop(Picture, D.Rect(Id)));
			D.Options.bUiLocked = false;
			D.Options.bSnap = false;
			if (D.BeginDrag(Id, EPersonalUIZone::BottomRight))
			{
				D.DragTo(FIntPoint(-320, -200), false);
				D.EndDrag();
			}

			// Indoors with Dungeon Layout: the dungeon the map tests use, the character at one of its cells.
			FACEPosition Inside;
			Inside.CellId = int32(0x01430171u);
			Inside.Location = FVector(30.0, -40.0, 0.0);
			PersonalUIWorld::SetPlayerForTests(Inside);
			Dest::Set(ACEWaypoint::Coordinates(Inside) + FVector2D(0.12, 0.08), FString(), 0x01430000u, TEXT("test"));
			Picture = RenderMap(Root, Screen, true, bReady);
			if (TestTrue(TEXT("the dungeon's layout loads"), bReady && Map->GetSurface()->IsDungeonMode()))
			{
				// The whole dungeon in view.
				const FBox2D Bounds = FPersonalUIMapSource::Get().Dungeon().Bounds();
				PersonalUIWorld::SetCenter(Bounds.GetCenter());
				PersonalUIWorld::SetZoomMeters(true, FMath::Max(Bounds.GetSize().X, Bounds.GetSize().Y * Area.Width() / Area.Height()) * 240.0 * 1.15, nullptr);
				Picture = RenderMap(Root, Screen, true, bReady);
				Save(TEXT("Map_Page_Dungeon"), Crop(Picture, D.Rect(Id)));
				const FColor Black = Picture.At(Area.Min.X + Css(12.f, Step), Area.Min.Y + Css(12.f, Step));
				TestTrue(TEXT("indoors the map's ground is black"), Black.R < 8 && Black.G < 8 && Black.B < 8);
			}
			PersonalUIWorld::SetPlayerForTests(Here);
			PersonalUIWorld::CenterOnCharacter(TEXT("test"));
			PersonalUIWorld::SetZoomMeters(true, PersonalUIWorld::DefaultDungeonZoomMeters, nullptr);
			Dest::Set(HereMap + FVector2D(0.62, 0.41), FString(), 0, TEXT("test"));
			Render(Root, Screen);
		}

		// The Atlas page with a chosen row.
		PersonalUIMenu::Show(Id, World(), AtlasPage, TEXT("test"));
		Render(Root, Screen);
		const TSharedPtr<SPersonalUIAtlasPage> Atlas = AtlasWidget();
		if (TestTrue(At + TEXT(": the Atlas page shows"), Atlas.IsValid() && Atlas->GetFiltered().Num() == PersonalUIAtlas::Places().Num() && Atlas->GetRows().Num() > 9))
		{
			Atlas->ClickPlace(9);
			Render(Root, Screen);
			Picture = Render(Root, Screen);
			TestTrue(At + TEXT(": the Atlas page's window has the normal size"), D.InsidePx(Id) == FIntPoint(Css(872.f, Step), Css(692.f, Step)));
			TestTrue(At + TEXT(": the chosen row is lit and named under the table"), Atlas->SelectedFiltered() == 9 && !Atlas->DestinationName().IsEmpty());
			Save(TEXT("Atlas_Page"), Crop(Picture, D.Rect(Id)));
			const FIntRect Table = RectOf(Atlas->GetTable());
			TestTrue(FString::Printf(TEXT("%s: the table at %d, %d in the window, %d wide"), *At, Table.Min.X - D.Rect(Id).Min.X, Table.Min.Y - D.Rect(Id).Min.Y, Table.Width()),
				FMath::Abs(Table.Min.X - D.Rect(Id).Min.X - Css(20.f, Step)) <= 1 && FMath::Abs(Table.Width() - Css(840.f, Step)) <= 1);
			if (Step == 100)
			{
				AddInfo(FString::Printf(TEXT("Atlas page at 100%%: %d row widgets, the chosen row '%s' at %s"), Atlas->GetRows().Num(), *Atlas->DestinationName(), *Atlas->DestinationCoordinates()));
				// The cost of a frame with the Atlas page open, as for the Map page.
				FChatScene Scene(DeskRoot(), Screen, false);
				Scene.Paint();
				constexpr int32 Paints = 150;
				double Start = FPlatformTime::Seconds();
				for (int32 I = 0; I < Paints; ++I)
				{
					Scene.Paint();
				}
				const double Still = (FPlatformTime::Seconds() - Start) * 1000.0 / (2 * Paints);
				const int32 RowsBefore = Atlas->RowsMade();
				Start = FPlatformTime::Seconds();
				for (int32 I = 0; I < Paints; ++I)
				{
					Atlas->ScrollToPlace(1000 + I);
					Scene.Paint();
				}
				const double Scrolling = (FPlatformTime::Seconds() - Start) * 1000.0 / Paints - Still;
				TestEqual(TEXT("scrolling the table made no row widget"), Atlas->RowsMade(), RowsBefore);
				AddInfo(FString::Printf(TEXT("Atlas page open at 100%%, a frame of the whole desk (Slate's layout pass, ticks and paint, no renderer): still %.3f ms; a frame in which the table scrolls by a row %.3f ms"),
					Still, Scrolling));
				Atlas->ScrollToPlace(0);
				Render(Root, Screen);
			}
		}
		PersonalUIMenu::CloseAll(TEXT("test"));

		if (Step == 100)
		{
			// The Contracts page with its links.
			FPersonalUIQuestsSnapshot Snap;
			Snap.bValid = true;
			FPersonalUIContract Contract;
			Contract.Id = 13;
			Contract.Name = TEXT("A'nekshay Bracer Collecting");
			Contract.Status = TEXT("In Progress");
			Contract.SortStatus = Contract.Status;
			Contract.Contact = TEXT("T'ing Setsuko");
			Contract.bContactPoint = true;
			Contract.ContactPoint = FVector2D(-66.90, -88.18);
			Contract.ContactLocation = ACEWaypoint::Format(Contract.ContactPoint);
			Contract.bAreaPoint = true;
			Contract.AreaPoint = FVector2D(-67.25, -87.95);
			Contract.AreaDungeon = 0x2B110000u;
			Contract.QuestArea = ACEWaypoint::Format(Contract.AreaPoint);
			Contract.Timing = TEXT("Not Timed");
			Contract.Text = TEXT("T'ing Setsuko wants ten A'nekshay bracers.");
			Snap.Contracts.Add(Contract);
			PersonalUIQuests::ResetForTests();
			PersonalUIQuests::SetSnapshotForTests(&Snap);
			const int32 Quests = PersonalUIMenu::FindSection(TEXT("Quests"));
			const FString QuestsId = PersonalUIMenu::OpenNew(Quests, PersonalUIMenu::FindPage(Quests, TEXT("Contracts")), FString(), TEXT("test"));
			D.MoveTo(QuestsId, FIntPoint(60, 60));
			PersonalUIQuests::Tick(0.f);
			Render(Root, Screen);
			PersonalUIQuests::Tick(0.f);
			Picture = Render(Root, Screen);
			TSharedPtr<SPersonalUIQuestsPage> Page;
			for (const TSharedRef<SPersonalUIQuestsPage>& Each : PersonalUIQuests::Pages())
			{
				Page = Each;
			}
			if (TestTrue(TEXT("the Contracts page with its two links"), Page.IsValid() && Page->GetContractLinks().Num() == 2 && Page->GetContractLinks()[0]->GetVisibility() == EVisibility::Visible))
			{
				Save(TEXT("Contracts_Links"), Crop(Picture, D.Rect(QuestsId)));
				// A link is drawn in the chat rows' link blue (more blue than red, by far), with its line under the text.
				const FIntRect Link = RectOf(Page->GetContractLinks()[0]);
				int32 Blue = 0;
				for (int32 Y = Link.Min.Y; Y < Link.Max.Y; ++Y)
				{
					for (int32 X = Link.Min.X; X < Link.Max.X; ++X)
					{
						const FColor C = Picture.At(X, Y);
						Blue += C.B > 180 && C.R < 150 ? 1 : 0;
					}
				}
				TestTrue(FString::Printf(TEXT("the link's text and line are drawn in the link blue (%d px)"), Blue), Blue > Link.Width());
				const FIntRect Value = RectOf(Page->GetStatRows()[1]->GetValueBox());
				TestTrue(TEXT("the link ends where the rows' values end"), FMath::Abs(Link.Max.X - Value.Max.X) <= 1);
			}
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIQuests::SetSnapshotForTests(nullptr);
			PersonalUIQuests::ResetForTests();

			// A chat row with a coordinate link.
			W.Show(100, Screen, FIntRect(40, 400, 700, 660));
			W.Line(TEXT("Asheron says, \"The portal is at 42.1N, 33.6E, north of the well.\""));
			Chat::SyncForTests();
			Render(Root, Screen);
			Picture = Render(Root, Screen);
			Save(TEXT("Chat_CoordinateLink"), Crop(Picture, D.Rect(Chat::WindowId)));
			TestTrue(TEXT("the chat row has its link"), Chat::Rows().Num() > 0 && Chat::Rows().Last().Block->TextLinks.Num() == 1);
			PersonalUIWindows::Close(Chat::WindowId, TEXT("test"));
		}
	}
	AddInfo(FString::Printf(TEXT("Map build 2 pictures in %s: %s"), *Out, *FString::Join(Made, TEXT(", "))));
	return true;
}

#endif
