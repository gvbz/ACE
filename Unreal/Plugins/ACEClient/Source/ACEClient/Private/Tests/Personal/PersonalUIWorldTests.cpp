#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACETypes.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIWorld.h"

bool PersonalWaypointArrowOff();

/**
 * New interface, map build 2 (2026-12-04): the own destination, Thwargle's arrow kept off, the atlas.
 */
namespace PersonalUIWorldTests
{
	/** A position in Holtburg at 42.1N 33.6E (landblock A9B4), as the map tests'. */
	FACEPosition Holtburg()
	{
		FACEPosition P;
		P.CellId = int32(0xA9B40000u);
		P.Location = FVector(84.0, 12.0, 0.0);
		return P;
	}

	/** The per-character file and the destination's state of a test, put back at its end. */
	struct FScope
	{
		FString HudPath;

		explicit FScope(const TCHAR* Name)
		{
			HudPath = FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".hud.json"));
			IFileManager::Get().Delete(*HudPath, false, true, true);
			PersonalUIHud::SetSavePathForTests(HudPath);
			PersonalUIMapDestination::ResetForTests();
			PersonalUIWorld::ResetForTests();
		}

		~FScope()
		{
			PersonalUIMapDestination::ResetForTests();
			PersonalUIWorld::ResetForTests();
			PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
			PersonalUIHud::SetCharacterForTests(FString());
			PersonalUIHud::SetSavePathForTests(FString());
			IFileManager::Get().Delete(*HudPath, false, true, true);
		}
	};

	/** A game instance with its subsystems (Thwargle's plugin host among them). */
	struct FGameWorld
	{
		UWorld* World = nullptr;
		UGameInstance* GI = nullptr;

		FGameWorld()
		{
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			GI = NewObject<UGameInstance>(GEngine);
			World->SetGameInstance(GI);
			Context.OwningGameInstance = GI;
			Context.SetCurrentWorld(World);
			GI->Init();
		}

		~FGameWorld()
		{
			GI->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldDestinationTest, "ACE.Personal.UI.World.Destination",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldDestinationTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldTests;
	namespace Dest = PersonalUIMapDestination;
	FScope Scope(TEXT("PersonalUIWorld.Destination"));
	PersonalUIHud::SetCharacterForTests(TEXT("test/first"));

	// Set and clear.
	TestFalse(TEXT("no destination at first"), Dest::Has());
	TestTrue(TEXT("no coordinates text without one"), Dest::CoordinatesText().IsEmpty());
	const int32 Serial = Dest::Serial();
	TestTrue(TEXT("a destination is set"), Dest::Set(FVector2D(12.4, -87.2), TEXT("A Place"), 0, TEXT("test")));
	TestTrue(TEXT("it is there"), Dest::Has() && Dest::Get().Coordinates == FVector2D(12.4, -87.2) && Dest::Get().Name == TEXT("A Place") && Dest::Get().DungeonLandblock == 0);
	TestTrue(TEXT("the change is told"), Dest::Serial() != Serial);
	TestEqual(TEXT("the coordinates in Waypoint's form, two decimals"), Dest::CoordinatesText(), FString(TEXT("87.20S, 12.40E")));
	TestEqual(TEXT("and they are Waypoint's own text"), Dest::CoordinatesText(), ACEWaypoint::Format(FVector2D(12.4, -87.2)));
	TestFalse(TEXT("a point outside the world is refused"), Dest::Set(FVector2D(150.0, 0.0), FString(), 0, TEXT("test")));
	TestTrue(TEXT("the destination before stays"), Dest::Get().Coordinates == FVector2D(12.4, -87.2));
	TestTrue(TEXT("coordinates as text"), Dest::SetFromText(TEXT("42.1N, 33.6E"), TEXT("test")) && Dest::Get().Coordinates.Equals(FVector2D(33.6, 42.1), 1e-9) && Dest::Get().Name.IsEmpty());
	TestFalse(TEXT("a text that is no coordinate pair is refused"), Dest::SetFromText(TEXT("Holtburg"), TEXT("test")));

	// The distance: Waypoint's (the map distance times 240), straight.
	const FACEPosition Here = Holtburg();
	const FVector2D HereMap = ACEWaypoint::Coordinates(Here);
	Dest::Set(HereMap + FVector2D(1.0, 0.0), FString(), 0, TEXT("test"));
	TestTrue(TEXT("one map unit east is 240 m"), Dest::DistanceMeters(Here).IsSet() && FMath::IsNearlyEqual(Dest::DistanceMeters(Here).GetValue(), 240.0, 1e-6));
	TestEqual(TEXT("the distance text"), Dest::DistanceText(Here), FString(TEXT("240 m")));
	Dest::Set(HereMap + FVector2D(3.0, 4.0), FString(), 0, TEXT("test"));
	TestTrue(TEXT("the straight distance"), FMath::IsNearlyEqual(Dest::DistanceMeters(Here).GetValue(), 1200.0, 1e-6));
	TestFalse(TEXT("no distance for a position that is not valid"), Dest::DistanceMeters(FACEPosition()).IsSet());
	// Indoors: the destination carries the dungeon's landblock; from another dungeon there is no distance (as Waypoint shows none).
	FACEPosition Inside;
	Inside.CellId = int32(0x01430171u);
	Inside.Location = FVector(30.0, -40.0, 0.0);
	TestEqual(TEXT("an indoor position's landblock"), Dest::DungeonOf(Inside), 0x01430000u);
	TestEqual(TEXT("an outdoor position has none"), Dest::DungeonOf(Here), 0u);
	Dest::Set(ACEWaypoint::Coordinates(Inside), FString(), Dest::DungeonOf(Inside), TEXT("test"));
	FACEPosition SameDungeon = Inside;
	SameDungeon.Location += FVector(10.0, 0.0, 0.0);
	TestTrue(TEXT("a distance inside the same dungeon"), Dest::DistanceMeters(SameDungeon).IsSet() && FMath::IsNearlyEqual(Dest::DistanceMeters(SameDungeon).GetValue(), 10.0, 1e-6));
	FACEPosition OtherDungeon = Inside;
	OtherDungeon.CellId = int32(0x01440171u);
	TestFalse(TEXT("none from another dungeon"), Dest::DistanceMeters(OtherDungeon).IsSet());
	TestTrue(TEXT("and no distance text"), Dest::DistanceText(OtherDungeon).IsEmpty());

	// It stays after arrival until it is cleared.
	Dest::Set(HereMap, TEXT("Here"), 0, TEXT("test"));
	Dest::Tick();
	TestTrue(TEXT("standing on it, it stays"), Dest::Has() && FMath::IsNearlyZero(Dest::DistanceMeters(Here).GetValue(), 1e-6));
	Dest::Clear(TEXT("test"));
	TestFalse(TEXT("cleared"), Dest::Has());

	// Saved per character.
	Dest::Set(FVector2D(33.6, 42.1), TEXT("Holtburg"), 0, TEXT("test"));
	FString Text;
	TestTrue(TEXT("the per-character file is written"), FFileHelper::LoadFileToString(Text, *Scope.HudPath) && Text.Contains(TEXT("\"Map\"")) && Text.Contains(TEXT("Holtburg")));
	PersonalUIHud::SetCharacterForTests(TEXT("test/second"));
	Dest::Tick();
	TestFalse(TEXT("another character has none"), Dest::Has());
	Dest::Set(ACEWaypoint::Coordinates(Inside), FString(), Dest::DungeonOf(Inside), TEXT("test"));
	PersonalUIHud::SetCharacterForTests(TEXT("test/first"));
	Dest::Tick();
	TestTrue(TEXT("the first character's is back"), Dest::Has() && Dest::Get().Coordinates == FVector2D(33.6, 42.1) && Dest::Get().Name == TEXT("Holtburg"));
	// As after a start of the client: everything forgotten, the file read again.
	Dest::ResetForTests();
	PersonalUIHud::ReloadForTests();
	PersonalUIHud::SetCharacterForTests(TEXT("test/second"));
	Dest::Tick();
	TestTrue(TEXT("read from the file: the second character's, with its dungeon"), Dest::Has() && Dest::Get().Coordinates.Equals(ACEWaypoint::Coordinates(Inside), 1e-9) && Dest::Get().DungeonLandblock == 0x01430000u);
	PersonalUIHud::SetCharacterForTests(TEXT("test/first"));
	Dest::Tick();
	TestTrue(TEXT("read from the file: the first character's, with its name"), Dest::Has() && Dest::Get().Coordinates == FVector2D(33.6, 42.1) && Dest::Get().Name == TEXT("Holtburg"));
	Dest::Clear(TEXT("test"));
	Dest::ResetForTests();
	PersonalUIHud::ReloadForTests();
	PersonalUIHud::SetCharacterForTests(TEXT("test/first"));
	Dest::Tick();
	TestFalse(TEXT("a cleared destination stays cleared after a start"), Dest::Has());

	// The Compass's show state: per character, on by default.
	TestTrue(TEXT("the Compass is shown by default"), PersonalUIWorld::IsCompassShown());
	PersonalUIWorld::SetCompassShown(false, TEXT("test"));
	PersonalUIHud::SetCharacterForTests(TEXT("test/second"));
	TestTrue(TEXT("another character's Compass state is its own"), PersonalUIWorld::IsCompassShown());
	PersonalUIHud::SetCharacterForTests(TEXT("test/first"));
	TestFalse(TEXT("the first character's is kept"), PersonalUIWorld::IsCompassShown());
	TestTrue(TEXT("the destination's change did not touch it"), (Dest::Set(FVector2D(1.0, 1.0), FString(), 0, TEXT("test")), !PersonalUIWorld::IsCompassShown()));
	Dest::Clear(TEXT("test"));

	// A plugin's destination is taken over: the plugin host is looked at ten times a second.
	{
		bool bHostHas = true;
		FVector2D HostPoint(5.0, 6.0);
		uint32 HostDungeon = 0;
		int32 Looks = 0;
		double Clock = 100.0;
		Dest::SetClockForTests([&Clock] { return Clock; });
		Dest::SetWatchSourceForTests([&](FVector2D& Point, uint32& Dungeon)
		{
			++Looks;
			Point = HostPoint;
			Dungeon = HostDungeon;
			return bHostHas;
		});
		Dest::Tick();
		TestFalse(TEXT("what the host has when the watch begins (Waypoint's old profile target) is not taken"), Dest::Has());
		for (int32 Frame = 0; Frame < 10; ++Frame)
		{
			Clock += 0.016;
			Dest::Tick();
		}
		TestTrue(FString::Printf(TEXT("ten frames, the host is looked at once or twice more (%d looks)"), Looks), Looks >= 2 && Looks <= 3);
		// A plugin sets one (UACEPluginSubsystem::SetWaypoint(..., true)).
		HostPoint = FVector2D(-20.5, 30.25);
		HostDungeon = 0x01430000u;
		Clock += Dest::WatchSeconds;
		Dest::Tick();
		TestTrue(TEXT("a plugin's destination becomes the own one, with its dungeon"), Dest::Has() && Dest::Get().Coordinates == FVector2D(-20.5, 30.25) && Dest::Get().DungeonLandblock == 0x01430000u);
		// The player sets another by a click; the plugin's stays in the host and is not taken again.
		Dest::Set(FVector2D(1.0, 2.0), TEXT("Clicked"), 0, TEXT("test"));
		Clock += Dest::WatchSeconds;
		Dest::Tick();
		TestTrue(TEXT("the host's unchanged destination does not replace a later own one"), Dest::Get().Name == TEXT("Clicked"));
		// The plugin clears: the host shows Waypoint's old target again.
		HostPoint = FVector2D(5.0, 6.0);
		HostDungeon = 0;
		Clock += Dest::WatchSeconds;
		Dest::Tick();
		TestFalse(TEXT("a plugin's clear clears the own destination"), Dest::Has());
		// A host with nothing at all after a plugin's destination.
		HostPoint = FVector2D(7.0, 8.0);
		Clock += Dest::WatchSeconds;
		Dest::Tick();
		TestTrue(TEXT("the next plugin destination is taken"), Dest::Has() && Dest::Get().Coordinates == FVector2D(7.0, 8.0));
		bHostHas = false;
		Clock += Dest::WatchSeconds;
		Dest::Tick();
		TestFalse(TEXT("cleared when the host has none"), Dest::Has());
		Dest::SetWatchSourceForTests(nullptr);
		Dest::SetClockForTests(nullptr);
	}

	// A link or a row: the destination is set and the Map page's view centered there, its zoom kept.
	{
		PersonalUIWorld::SetPlayerForTests(Here);
		const double Zoom = PersonalUIWorld::ZoomMeters(false);
		TestTrue(TEXT("the view follows the character at first"), PersonalUIWorld::IsFollowing() && PersonalUIWorld::Center().Equals(HereMap, 1e-9));
		PersonalUIWorld::GoTo(FVector2D(-47.3, 13.0), TEXT("A Ruin"), 0, TEXT("test"));
		TestTrue(TEXT("the place is the destination"), Dest::Has() && Dest::Get().Coordinates == FVector2D(-47.3, 13.0) && Dest::Get().Name == TEXT("A Ruin"));
		TestTrue(TEXT("the view is centered on it and no longer follows"), !PersonalUIWorld::IsFollowing() && PersonalUIWorld::Center() == FVector2D(-47.3, 13.0));
		TestEqual(TEXT("the zoom is kept"), PersonalUIWorld::ZoomMeters(false), Zoom);
		PersonalUIWorld::CenterOnCharacter(TEXT("test"));
		TestTrue(TEXT("Center follows the character again"), PersonalUIWorld::IsFollowing() && PersonalUIWorld::Center().Equals(HereMap, 1e-9));
		Dest::Clear(TEXT("test"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldArrowTest, "ACE.Personal.UI.World.Arrow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldArrowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIWorldTests;
	namespace Dest = PersonalUIMapDestination;
	FScope Scope(TEXT("PersonalUIWorld.Arrow"));
	PersonalUIHud::SetCharacterForTests(TEXT("test/arrow"));
	FGameWorld W;
	UACEPluginSubsystem* Host = W.GI->GetSubsystem<UACEPluginSubsystem>();
	if (!TestNotNull(TEXT("Thwargle's plugin host"), Host))
	{
		return false;
	}
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(false);
	TestFalse(TEXT("the new interface off: the arrow's show check is his alone"), PersonalWaypointArrowOff());
	FPersonalNewInterface::SetActive(true);
	TestTrue(TEXT("the new interface on: the marked line keeps the arrow shut"), PersonalWaypointArrowOff());
	FPersonalNewInterface::SetActive(bWasActive);
	// With Waypoint enabled his SetWaypoint writes the Waypoint profile's target: what it was is put back at the end.
	FVector2D Before = FVector2D::ZeroVector;
	uint32 BeforeDungeon = 0;
	const bool bHadBefore = Host->GetWaypoint(Before, BeforeDungeon);
	ON_SCOPE_EXIT
	{
		FPersonalNewInterface::SetActive(bWasActive);
		Host->ClearWaypoint();
		if (bHadBefore && Host->IsWaypointEnabled())
		{
			Host->SetWaypoint(Before, BeforeDungeon);
		}
	};
	Host->ClearWaypoint();
	AddInfo(FString::Printf(TEXT("Waypoint is %s in the test's plugin host"), Host->IsWaypointEnabled() ? TEXT("enabled (its target is his profile's)") : TEXT("disabled (its target is the in-memory plugin target)")));
	double Clock = 10.0;
	Dest::SetClockForTests([&Clock] { return Clock; });
	Dest::SetWatchSourceForTests([Host](FVector2D& Point, uint32& Dungeon) { return Host->GetWaypoint(Point, Dungeon); });

	FPersonalNewInterface::SetActive(true);
	Dest::Tick();
	TestFalse(TEXT("no destination before the plugin sets one"), Dest::Has());

	// A plugin's destination (the Lua service waypoint's set, an object action): SetWaypoint(..., true).
	const FVector2D Point(33.6, 42.1);
	Host->SetWaypoint(Point, 0, true);
	FVector2D Read;
	uint32 Dungeon = 0;
	TestTrue(TEXT("the host has the plugin's destination"), Host->GetWaypoint(Read, Dungeon) && Read == Point);
	Clock += Dest::WatchSeconds;
	Dest::Tick();
	TestTrue(TEXT("it is the own destination now"), Dest::Has() && Dest::Get().Coordinates == Point);
	// His own check would open the arrow whenever its preference is on; the marked line comes before it.
	AddInfo(FString::Printf(TEXT("His ShouldShowWaypointArrow says %s; the marked line in ACEPluginDesktop.cpp asks PersonalWaypointArrowOff first"),
		Host->ShouldShowWaypointArrow() ? TEXT("show") : TEXT("hide")));
	TestTrue(TEXT("the arrow stays shut with a plugin's destination set"), PersonalWaypointArrowOff());

	// The plugin's clear.
	Host->ClearWaypoint();
	Clock += Dest::WatchSeconds;
	Dest::Tick();
	TestFalse(TEXT("the plugin's clear clears the own destination"), Dest::Has());
	Dest::SetWatchSourceForTests(nullptr);
	Dest::SetClockForTests(nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldAtlasTest, "ACE.Personal.UI.World.Atlas",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldAtlasTest::RunTest(const FString& Parameters)
{
	namespace Atlas = PersonalUIAtlas;
	const FString SavedPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIWorld.Atlas.json");
	IFileManager::Get().Delete(*SavedPath, false, true, true);
	// The client's bundled file, an own saved file of the test's.
	Atlas::SetPathsForTests(FString(), FString());
	const FString Bundled = Atlas::BundledPath();
	Atlas::SetPathsForTests(Bundled, SavedPath);
	ON_SCOPE_EXIT
	{
		Atlas::SetPathsForTests(FString(), FString());
		IFileManager::Get().Delete(*SavedPath, false, true, true);
	};
	TestTrue(TEXT("the bundled atlas is in the fork's own data"), Bundled.Contains(TEXT("Data/Personal/Atlas/locations.xml")) && IFileManager::Get().FileExists(*Bundled));
	TestTrue(TEXT("the GoArrow license is beside it"), IFileManager::Get().FileExists(*(FPaths::GetPath(Bundled) / TEXT("LICENSE_GOARROW.txt"))));
	TestFalse(TEXT("nothing is read before it is asked for"), Atlas::IsLoaded());
	const double Start = FPlatformTime::Seconds();
	Atlas::EnsureLoaded();
	const double Asked = (FPlatformTime::Seconds() - Start) * 1000.0;
	Atlas::WaitForTests();
	if (!TestTrue(TEXT("the atlas loads"), Atlas::IsLoaded()))
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("Atlas: asked in %.3f ms on the game thread; read and put in order in %.1f ms on a worker; taken in %.3f ms on the game thread"), Asked, Atlas::LastLoadWorkerMs(), Atlas::LastLoadGameThreadMs()));
	TestTrue(TEXT("the game thread's part of the load stays under 2 ms"), Asked < 2.0 && Atlas::LastLoadGameThreadMs() < 2.0);
	TestEqual(TEXT("the bundled places"), Atlas::BundledCount(), 5066);
	TestEqual(TEXT("all of them listed"), Atlas::Places().Num(), 5066);
	TestEqual(TEXT("none imported yet"), Atlas::ImportedCount(), 0);
	bool bSorted = true;
	for (int32 I = 1; I < Atlas::Places().Num(); ++I)
	{
		bSorted &= Atlas::Places()[I - 1].Name.Compare(Atlas::Places()[I].Name, ESearchCase::IgnoreCase) <= 0;
	}
	TestTrue(TEXT("by name"), bSorted);
	// The type list: every type in the data, by name.
	const TArray<FString>& Types = Atlas::Types();
	TestTrue(TEXT("the types of the data"), Types.Contains(TEXT("Dungeon")) && Types.Contains(TEXT("Landmark")) && Types.Contains(TEXT("Town")) && Types.Contains(TEXT("Vendor")) && Types.Num() >= 17);
	bool bTypesSorted = true;
	for (int32 I = 1; I < Types.Num(); ++I)
	{
		bTypesSorted &= Types[I - 1].Compare(Types[I], ESearchCase::IgnoreCase) < 0;
	}
	TestTrue(TEXT("the types by name, each once"), bTypesSorted);
	AddInfo(FString::Printf(TEXT("Atlas types (%d): %s"), Types.Num(), *FString::Join(Types, TEXT(", "))));
	TestTrue(TEXT("Waypoint's rule for a portal"), Atlas::IsPortalType(TEXT("WildernessPortal")) && Atlas::IsPortalType(TEXT("Dungeon")) && !Atlas::IsPortalType(TEXT("Vendor")) && Atlas::IsTownType(TEXT("Town")));

	// An import of a sample file: new places are added and kept in the own file; a known place is not added twice.
	const FACEWaypointLandmark Known = Atlas::Places()[100];
	const FString Sample = FString::Printf(TEXT("<locations>\n<loc name=\"Zz Test Camp\" type=\"Landmark\" NS=\"12.5\" EW=\"-34.25\" />\n")
		TEXT("<loc name=\"Zz Test Portal\" type=\"TestPortal\" NS=\"-1.5\" EW=\"2.5\" exitNS=\"10\" exitEW=\"20\" />\n")
		TEXT("<loc name=\"%s\" type=\"%s\" NS=\"%.6f\" EW=\"%.6f\" />\n</locations>\n"),
		*Known.Name.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("\""), TEXT("&quot;")), *Known.Type, Known.Coordinates.Y, Known.Coordinates.X);
	const int32 Serial = Atlas::Serial();
	int32 Added = 0;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("the sample imports (%s)"), *Error), Atlas::ImportText(Sample, Added, Error)))
	{
		return false;
	}
	TestEqual(TEXT("two new places; the known one is not added twice"), Added, 2);
	TestEqual(TEXT("the count follows"), Atlas::Places().Num(), 5068);
	TestEqual(TEXT("the bundled count stays"), Atlas::BundledCount(), 5066);
	TestTrue(TEXT("the change is told"), Atlas::Serial() != Serial);
	TestTrue(TEXT("the new type is in the list"), Atlas::Types().Contains(TEXT("TestPortal")));
	const FACEWaypointLandmark* Camp = Atlas::Places().FindByPredicate([](const FACEWaypointLandmark& P) { return P.Name == TEXT("Zz Test Camp"); });
	TestTrue(TEXT("the new place with its coordinates"), Camp && Camp->Type == TEXT("Landmark") && Camp->Coordinates.Equals(FVector2D(-34.25, 12.5), 1e-6));
	TestTrue(TEXT("the own file is written"), IFileManager::Get().FileExists(*SavedPath));
	TestFalse(TEXT("his locations.json is not the own file"), SavedPath.Contains(TEXT("ClientPlugins")) || Atlas::SavedPath().Contains(TEXT("ClientPlugins")));
	Added = -1;
	TestTrue(TEXT("the same file again"), Atlas::ImportText(Sample, Added, Error));
	TestEqual(TEXT("adds nothing"), Added, 0);
	TestEqual(TEXT("no double entries"), Atlas::Places().Num(), 5068);
	TestFalse(TEXT("a file that is no atlas is refused"), Atlas::ImportText(TEXT("not an atlas"), Added, Error));
	TestEqual(TEXT("and changes nothing"), Atlas::Places().Num(), 5068);

	// As after a start: the bundled places and the own file's.
	Atlas::SetPathsForTests(Bundled, SavedPath);
	Atlas::WaitForTests();
	TestEqual(TEXT("after a start: the imported places are back"), Atlas::Places().Num(), 5068);
	TestEqual(TEXT("two of them imported"), Atlas::ImportedCount(), 2);
	const FACEWaypointLandmark* Portal = Atlas::Places().FindByPredicate([](const FACEWaypointLandmark& P) { return P.Name == TEXT("Zz Test Portal"); });
	TestTrue(TEXT("a travel exit is kept"), Portal && Portal->TravelExit.IsSet() && Portal->TravelExit->Equals(FVector2D(20.0, 10.0), 1e-6));
	return true;
}

#endif
