#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACETypes.h"
#include "Mods/ACEWaypoint.h"
#include "Mods/ACEWaypointTiles.h"
#include "Mods/ACEWaypointTowns.h"
#include "Personal/UI/PersonalUIMapPaint.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUIMapView.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SVirtualWindow.h"
#include "Widgets/SWindow.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalFarTerrainSubsystem.h"
#include "Async/Async.h"
#include "ACEDatSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Tests/ACETestDatDirectory.h"
#include "UObject/StrongObjectPtr.h"

/**
 * New interface, the map source (map build 1, 2026-12-04): the view's math, the far view, the live tiles, the paint function and the
 * dungeon loader, with the DAT files.
 */
namespace PersonalUIMapTests
{
	/** A position in Holtburg at 42.1N 33.6E (landblock A9B4). */
	FACEPosition Holtburg()
	{
		FACEPosition P;
		P.CellId = int32(0xA9B40000u);
		P.Location = FVector(84.0, 12.0, 0.0);
		return P;
	}

	FPersonalUIMapView View(FVector2D Center, double PixelsPerUnit, double AngleDeg, FIntPoint Size)
	{
		FPersonalUIMapView V;
		V.Center = Center;
		V.PixelsPerUnit = PixelsPerUnit;
		V.AngleDeg = AngleDeg;
		V.Size = Size;
		return V;
	}

	/** The source's surroundings in a test: the test DAT folder, no far terrain. */
	FPersonalUIMapSource::FEnvironment TestEnvironment()
	{
		FPersonalUIMapSource::FEnvironment E = FPersonalUIMapSource::DefaultEnvironment();
		E.DatDirectory = [] { return ACETestDatDirectory(); };
		E.FarTerrainTexture = []() -> UTexture2D* { return nullptr; };
		return E;
	}

	/** A game instance with the client's DAT subsystem on the test DAT folder, for the dungeon loader. */
	struct FDatWorld
	{
		UWorld* World = nullptr;
		UGameInstance* GI = nullptr;
		UACEDatSubsystem* Dat = nullptr;
		bool bOk = false;

		FDatWorld()
		{
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			GI = NewObject<UGameInstance>(GEngine);
			World->SetGameInstance(GI);
			Context.OwningGameInstance = GI;
			Context.SetCurrentWorld(World);
			GI->Init();
			Dat = GI->GetSubsystem<UACEDatSubsystem>();
			bOk = Dat && Dat->LoadDatDirectory(ACETestDatDirectory());
		}

		~FDatWorld()
		{
			GI->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	/** The dungeon of the tests, by one of its cells (Waypoint's own fixture, ACEWaypointPanel.cpp:1710). */
	constexpr uint32 DungeonCell = 0x01430171u;

	/** Ticks until the source's dungeon is complete. Seconds, or negative on a timeout; ticks and the ticks over 2.5 ms are counted. */
	double LoadDungeon(FPersonalUIMapSource& Source, int32& OutTicks, int32& OutLongTicks)
	{
		const double Start = FPlatformTime::Seconds();
		OutTicks = OutLongTicks = 0;
		while (!Source.Dungeon().IsComplete())
		{
			if (FPlatformTime::Seconds() - Start > 180.0)
			{
				return -1.0;
			}
			const double Before = FPlatformTime::Seconds();
			Source.Tick();
			++OutTicks;
			OutLongTicks += FPlatformTime::Seconds() - Before > 0.0025 ? 1 : 0;
		}
		return FPlatformTime::Seconds() - Start;
	}

	/** The height most of the dungeon's outline lies at. */
	double CommonFloor(const FPersonalUIMapDungeon& Dungeon)
	{
		TMap<int32, int32> Count;
		for (const FPersonalUIMapDungeon::FLine& Line : Dungeon.Lines())
		{
			++Count.FindOrAdd(FMath::RoundToInt(Line.Z));
		}
		int32 Best = 0, BestCount = -1;
		for (const TPair<int32, int32>& Pair : Count)
		{
			if (Pair.Value > BestCount || (Pair.Value == BestCount && Pair.Key < Best))
			{
				Best = Pair.Key;
				BestCount = Pair.Value;
			}
		}
		return double(Best);
	}

	/** A view that shows the whole dungeon with a margin. */
	FPersonalUIMapView DungeonView(const FPersonalUIMapDungeon& Dungeon, FIntPoint Size, double AngleDeg, double Zoom = 1.0)
	{
		const FVector2D Extent = Dungeon.Bounds().GetSize();
		const double Fit = 0.9 * FMath::Min(Size.X, Size.Y) / FMath::Max3(Extent.X, Extent.Y, 1e-6);
		return View(Dungeon.Bounds().GetCenter(), Fit * Zoom, AngleDeg, Size);
	}

	/** Ticks the source until Done says so; the longest single tick in seconds, or a negative value on a timeout. */
	template <class F>
	double TickUntil(FPersonalUIMapSource& Source, double TimeoutSeconds, F&& Done)
	{
		const double Start = FPlatformTime::Seconds();
		double Longest = 0.0;
		while (true)
		{
			const double Before = FPlatformTime::Seconds();
			Source.Tick();
			Longest = FMath::Max(Longest, FPlatformTime::Seconds() - Before);
			if (Done())
			{
				return Longest;
			}
			if (FPlatformTime::Seconds() - Start > TimeoutSeconds)
			{
				return -1.0;
			}
			FPlatformProcess::Sleep(0.002f);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMapMathTest, "ACE.Personal.UI.Map.Math",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMapMathTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMapTests;
	const FBox2D World = PersonalUIMap::World();
	TestEqual(TEXT("the world's low corner"), World.Min, FVector2D(-101.95, -101.95));
	TestTrue(TEXT("the world's high corner"), World.Max.Equals(FVector2D(102.05, 102.05), 1e-9));
	TestTrue(TEXT("a map unit is 240 m"), FMath::IsNearlyEqual(PersonalUIMap::UnitsPerMeter(), 1.0 / 240.0, 1e-12));
	TestTrue(TEXT("2 km across 560 px"), FMath::IsNearlyEqual(PersonalUIMap::PixelsPerUnitFor(2000.0, 560), 67.2, 1e-9));

	// Known places, against Waypoint's own text.
	const FVector2D Town = PersonalUIMap::MapOf(Holtburg());
	TestEqual(TEXT("Holtburg as Waypoint writes it"), ACEWaypoint::Format(Town), FString(TEXT("42.10N, 33.60E")));
	const ACEWaypointTowns::FTown* Listed = Algo::FindByPredicate(ACEWaypointTowns::Locations,
		[](const ACEWaypointTowns::FTown& T) { return FString(T.Name) == TEXT("Holtburg"); });
	TestNotNull(TEXT("Holtburg in Waypoint's town list"), Listed);
	if (Listed)
	{
		TestTrue(TEXT("Holtburg at the town list's place"), Town.Equals(FVector2D(Listed->EastWest, Listed->NorthSouth), 1e-9));
	}

	// Round trips, and where the compass points lie.
	const FVector2D Probes[] = {Town, FVector2D(-50.25, 71.5), World.Min, World.Max, FVector2D(0.0, 0.0)};
	for (const double Angle : {0.0, 45.0, 180.0})
	{
		const FPersonalUIMapView V = View(Town + FVector2D(1.5, -0.75), 67.2, Angle, FIntPoint(560, 420));
		for (const FVector2D& Probe : Probes)
		{
			const FVector2D Pixel = PersonalUIMap::ToPixel(V, Probe);
			TestTrue(FString::Printf(TEXT("map to pixel and back at %.0f"), Angle), PersonalUIMap::ToMap(V, Pixel).Equals(Probe, 1e-9));
		}
		for (const FVector2D& Pixel : {FVector2D(0.0, 0.0), FVector2D(560.0, 420.0), FVector2D(13.0, 401.5)})
		{
			TestTrue(FString::Printf(TEXT("pixel to map and back at %.0f"), Angle),
				PersonalUIMap::ToPixel(V, PersonalUIMap::ToMap(V, Pixel)).Equals(Pixel, 1e-9));
		}
		TestTrue(TEXT("the center is the view's middle"), PersonalUIMap::ToPixel(V, V.Center).Equals(FVector2D(280.0, 210.0), 1e-9));
	}
	{
		const FPersonalUIMapView North = View(Town, 100.0, 0.0, FIntPoint(400, 400));
		TestTrue(TEXT("north up: north is above"), PersonalUIMap::ToPixel(North, Town + FVector2D(0.0, 1.0)).Equals(FVector2D(200.0, 100.0), 1e-9));
		TestTrue(TEXT("north up: east is to the right"), PersonalUIMap::ToPixel(North, Town + FVector2D(1.0, 0.0)).Equals(FVector2D(300.0, 200.0), 1e-9));
		const FPersonalUIMapView South = View(Town, 100.0, 180.0, FIntPoint(400, 400));
		TestTrue(TEXT("180: north is below"), PersonalUIMap::ToPixel(South, Town + FVector2D(0.0, 1.0)).Equals(FVector2D(200.0, 300.0), 1e-9));
		TestTrue(TEXT("180: east is to the left"), PersonalUIMap::ToPixel(South, Town + FVector2D(1.0, 0.0)).Equals(FVector2D(100.0, 200.0), 1e-9));
		// Heading 90 (east) up: east is above, north to the left.
		const FPersonalUIMapView East = View(Town, 100.0, 90.0, FIntPoint(400, 400));
		TestTrue(TEXT("90: east is above"), PersonalUIMap::ToPixel(East, Town + FVector2D(1.0, 0.0)).Equals(FVector2D(200.0, 100.0), 1e-9));
		TestTrue(TEXT("90: north is to the left"), PersonalUIMap::ToPixel(East, Town + FVector2D(0.0, 1.0)).Equals(FVector2D(100.0, 200.0), 1e-9));
		// The same basis as Waypoint's heading-up map.
		const FVector2D Facing(FMath::Sin(FMath::DegreesToRadians(45.0)), FMath::Cos(FMath::DegreesToRadians(45.0)));
		const FPersonalUIMapView Turned = View(Town, 100.0, 45.0, FIntPoint(400, 400));
		const FVector2D Delta(0.3, -0.2);
		TestTrue(TEXT("45: Waypoint's ToMap with the facing up"),
			PersonalUIMap::ToPixel(Turned, Town + Delta).Equals(FVector2D(200.0, 200.0) + ACEWaypoint::ToMap(Delta, Facing) * 100.0, 1e-9));
		TestTrue(TEXT("45: the facing direction is straight up"), PersonalUIMap::ToPixel(Turned, Town + Facing).Equals(FVector2D(200.0, 100.0), 1e-9));
	}

	// A zoom around a point keeps that point under the pointer.
	for (const double Angle : {0.0, 45.0, 180.0})
	{
		FPersonalUIMapView V = View(Town, 67.2, Angle, FIntPoint(560, 560));
		const FVector2D Pointer(431.0, 97.0);
		const FVector2D Held = PersonalUIMap::ToMap(V, Pointer);
		PersonalUIMap::ZoomAt(V, Pointer, 1.25, 2.0, 2000.0);
		TestTrue(TEXT("zoom in: the scale"), FMath::IsNearlyEqual(V.PixelsPerUnit, 84.0, 1e-9));
		TestTrue(FString::Printf(TEXT("zoom in at %.0f: the point stays"), Angle), PersonalUIMap::ToPixel(V, Held).Equals(Pointer, 1e-6));
		PersonalUIMap::ZoomAt(V, Pointer, 1.0 / 1.25, 2.0, 2000.0);
		TestTrue(FString::Printf(TEXT("zoom back at %.0f: the view as before"), Angle), V.Center.Equals(Town, 1e-9) && FMath::IsNearlyEqual(V.PixelsPerUnit, 67.2, 1e-9));
	}
	{
		FPersonalUIMapView V = View(Town, 67.2, 0.0, FIntPoint(560, 560));
		PersonalUIMap::ZoomAt(V, FVector2D(280.0, 280.0), 1000.0, 2.0, 2000.0);
		TestEqual(TEXT("zoom stops at the upper limit"), V.PixelsPerUnit, 2000.0);
		PersonalUIMap::ZoomAt(V, FVector2D(280.0, 280.0), 1e-6, 2.0, 2000.0);
		TestEqual(TEXT("zoom stops at the lower limit"), V.PixelsPerUnit, 2.0);
	}

	// A pan moves the map by pixels.
	for (const double Angle : {0.0, 45.0, 180.0})
	{
		FPersonalUIMapView V = View(Town, 67.2, Angle, FIntPoint(560, 560));
		const FVector2D Grabbed(120.0, 300.0), Drag(37.0, -52.0);
		const FVector2D Held = PersonalUIMap::ToMap(V, Grabbed);
		PersonalUIMap::Pan(V, Drag);
		TestTrue(FString::Printf(TEXT("pan at %.0f: the grabbed point follows the pointer"), Angle), PersonalUIMap::ToPixel(V, Held).Equals(Grabbed + Drag, 1e-6));
	}

	// The center stays inside the world.
	{
		FPersonalUIMapView V = View(FVector2D(100.0, -100.0), 10.0, 0.0, FIntPoint(400, 400));
		PersonalUIMap::Pan(V, FVector2D(-5000.0, -5000.0));
		TestTrue(TEXT("pan stops at the world's edge"), V.Center.Equals(FVector2D(World.Max.X, World.Min.Y), 1e-9));
		PersonalUIMap::Pan(V, FVector2D(100000.0, 100000.0));
		TestTrue(TEXT("pan stops at the other edge"), V.Center.Equals(FVector2D(World.Min.X, World.Max.Y), 1e-9));
		V.Center = FVector2D(500.0, -500.0);
		PersonalUIMap::ClampCenter(V);
		TestTrue(TEXT("a center outside is moved in"), V.Center.Equals(FVector2D(World.Max.X, World.Min.Y), 1e-9));
		V = View(World.Max, 10.0, 45.0, FIntPoint(400, 400));
		PersonalUIMap::ZoomAt(V, FVector2D(0.0, 0.0), 0.25, 2.0, 2000.0);
		TestTrue(TEXT("a zoom keeps the center inside"), World.IsInsideOrOn(V.Center));
	}

	// What a view needs from the tile builder.
	{
		const FPersonalUIMapView V = View(Town, 100.0, 0.0, FIntPoint(400, 200));
		const FBox2D Box = PersonalUIMap::VisibleBox(V);
		TestTrue(TEXT("the visible box, north up"), Box.Min.Equals(Town - FVector2D(2.0, 1.0), 1e-9) && Box.Max.Equals(Town + FVector2D(2.0, 1.0), 1e-9));
		const FPersonalUIMapView Turned = View(Town, 100.0, 90.0, FIntPoint(400, 200));
		const FBox2D TurnedBox = PersonalUIMap::VisibleBox(Turned);
		TestTrue(TEXT("the visible box, turned 90"), TurnedBox.Min.Equals(Town - FVector2D(1.0, 2.0), 1e-9) && TurnedBox.Max.Equals(Town + FVector2D(1.0, 2.0), 1e-9));
		const FBox2D Disc = PersonalUIMap::VisibleDiscBox(View(Town, 100.0, 45.0, FIntPoint(340, 340)));
		TestTrue(TEXT("the disc's box does not grow with the angle"), Disc.Min.Equals(Town - FVector2D(1.7, 1.7), 1e-9) && Disc.Max.Equals(Town + FVector2D(1.7, 1.7), 1e-9));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMapFarViewTest, "ACE.Personal.UI.Map.FarView",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMapFarViewTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMapTests;
	constexpr int32 Size = FPersonalFarTerrainBake::ColorTextureSize;
	const FString Directory = ACETestDatDirectory();
	const PersonalFarTerrainBake::FKey Key = PersonalFarTerrainBake::SourceKey(Directory);
	if (!TestTrue(TEXT("the DAT files are there"), Key.IsSet()))
	{
		return false;
	}
	const bool bCacheBefore = IFileManager::Get().FileExists(*PersonalFarTerrainBake::CachePath(Key));

	// The far terrain off: the source loads the bake itself (the disk cache, or a build that then writes it), on a worker.
	{
		FPersonalUIMapSource Source(TestEnvironment());
		TestNull(TEXT("no far view before it is asked for"), Source.FarTexture());
		const double Start = FPlatformTime::Seconds();
		Source.EnsureFar();
		TestTrue(TEXT("the load is started, not waited for"), Source.IsFarLoading() && !Source.FarTexture());
		// Every tick but the last only looks at the worker's future; the last one makes the texture.
		double LongestWaiting = 0.0, Longest = 0.0;
		while (!Source.FarTexture() && FPlatformTime::Seconds() - Start < 120.0)
		{
			const double Before = FPlatformTime::Seconds();
			Source.Tick();
			const double Took = FPlatformTime::Seconds() - Before;
			Longest = FMath::Max(Longest, Took);
			if (!Source.FarTexture())
			{
				LongestWaiting = FMath::Max(LongestWaiting, Took);
				FPlatformProcess::Sleep(0.002f);
			}
		}
		if (!TestNotNull(TEXT("the far view arrives"), Source.FarTexture()))
		{
			return false;
		}
		// Reported, not judged (map build 2): one hitch on a loaded PC is no fault of the source.
		AddInfo(FString::Printf(TEXT("Far view: the longest tick that only waits for the worker %.3f ms"), LongestWaiting * 1000.0));
		TestEqual(TEXT("the far view's width"), Source.FarTexture()->GetSizeX(), Size);
		TestEqual(TEXT("the far view's height"), Source.FarTexture()->GetSizeY(), Size);
		TestTrue(TEXT("sRGB, as the far terrain's texture"), Source.FarTexture()->SRGB);
		TestFalse(TEXT("its own texture, not the far terrain's"), Source.IsFarShared());
		TestTrue(TEXT("the brush draws the texture"), Source.FarBrush().GetResourceObject() == Source.FarTexture());
		TestTrue(TEXT("the cache file is there afterwards"), IFileManager::Get().FileExists(*PersonalFarTerrainBake::CachePath(Key)));
		AddInfo(FString::Printf(TEXT("Far view %s: %.2f s to the texture; the longest tick %.1f ms (the one that makes the texture)"),
			bCacheBefore ? TEXT("from the disk cache") : TEXT("built from the DAT files (no cache yet)"), FPlatformTime::Seconds() - Start, Longest * 1000.0));
		const uint32 Version = Source.FarVersion();
		Source.Tick();
		TestEqual(TEXT("nothing changes once it is there"), Source.FarVersion(), Version);
	}

	// Built without a cache: the same picture.
	{
		auto Built = MakeShared<TArray<FColor>, ESPMode::ThreadSafe>();
		FPersonalUIMapSource::FEnvironment E = TestEnvironment();
		E.LoadBake = [Built](const FString& Dir)
		{
			return Async(EAsyncExecution::ThreadPool, [Dir, Built]() -> PersonalFarTerrainBake::FBakePtr
			{
				auto Bake = MakeShared<FPersonalFarTerrainBake, ESPMode::ThreadSafe>();
				if (!PersonalFarTerrainBake::Build(Dir, *Bake))
				{
					return PersonalFarTerrainBake::FBakePtr();
				}
				Bake->BuildColorPixels();
				*Built = Bake->ColorPixels;
				return Bake;
			});
		};
		FPersonalUIMapSource Source(E);
		const double Start = FPlatformTime::Seconds();
		Source.EnsureFar();
		const double Longest = TickUntil(Source, 120.0, [&] { return Source.FarTexture() != nullptr; });
		if (!TestTrue(TEXT("the far view arrives from a build"), Longest >= 0.0 && Source.FarTexture() != nullptr))
		{
			return false;
		}
		AddInfo(FString::Printf(TEXT("Far view built from the DAT files: %.2f s to the texture"), FPlatformTime::Seconds() - Start));
		TestEqual(TEXT("the built far view's width"), Source.FarTexture()->GetSizeX(), Size);
		FPersonalFarTerrainBake Cached;
		if (TestTrue(TEXT("the cache loads"), Cached.Load(PersonalFarTerrainBake::CachePath(Key), Key.Both())))
		{
			Cached.BuildColorPixels();
			TestTrue(TEXT("the build and the cache give the same picture"), Cached.ColorPixels == *Built);
			TSet<uint32> Colors;
			for (const FColor& C : Cached.ColorPixels)
			{
				Colors.Add(C.DWColor());
			}
			TestTrue(TEXT("the picture has the terrain types' colors"), Colors.Num() >= 8 && Colors.Num() <= FPersonalFarTerrainBake::RoadCode + 1);
			AddInfo(FString::Printf(TEXT("Far view: %d colors"), Colors.Num()));
		}
	}

	// The far terrain holds its texture: the map draws that one and loads nothing.
	{
		const TStrongObjectPtr<UTexture2D> FarTerrains(UTexture2D::CreateTransient(4, 4, PF_B8G8R8A8));
		int32 Loads = 0;
		FPersonalUIMapSource::FEnvironment E = TestEnvironment();
		E.FarTerrainTexture = [&FarTerrains] { return FarTerrains.Get(); };
		const auto Inner = E.LoadBake;
		E.LoadBake = [&Loads, Inner](const FString& Dir) { ++Loads; return Inner(Dir); };
		FPersonalUIMapSource Source(E);
		Source.EnsureFar();
		TestTrue(TEXT("the far terrain's texture at once"), Source.FarTexture() == FarTerrains.Get());
		TestTrue(TEXT("marked as shared"), Source.IsFarShared());
		Source.Tick();
		TestEqual(TEXT("no load of its own"), Loads, 0);
	}
	// The far terrain's texture comes later: the map lets its own go.
	{
		const TStrongObjectPtr<UTexture2D> FarTerrains(UTexture2D::CreateTransient(4, 4, PF_B8G8R8A8));
		bool bOn = false;
		FPersonalUIMapSource::FEnvironment E = TestEnvironment();
		E.FarTerrainTexture = [&FarTerrains, &bOn]() -> UTexture2D* { return bOn ? FarTerrains.Get() : nullptr; };
		FPersonalUIMapSource Source(E);
		Source.EnsureFar();
		TickUntil(Source, 120.0, [&] { return Source.FarTexture() != nullptr; });
		const TWeakObjectPtr<UTexture2D> Own(Source.FarTexture());
		TestTrue(TEXT("first its own"), Own.IsValid() && !Source.IsFarShared());
		const uint32 Version = Source.FarVersion();
		bOn = true;
		Source.Tick();
		TestTrue(TEXT("then the far terrain's"), Source.FarTexture() == FarTerrains.Get() && Source.IsFarShared());
		TestTrue(TEXT("the change is told"), Source.FarVersion() != Version);
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
		TestFalse(TEXT("the own copy is gone"), Own.IsValid());
		// The far terrain's world ends: the map keeps the texture it draws.
		bOn = false;
		Source.Tick();
		TestTrue(TEXT("kept after the far terrain is gone"), Source.FarTexture() == FarTerrains.Get());
	}
	// The client's own way to the far terrain's texture: a game world's subsystem, which has none before the far terrain is shown.
	{
		const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
		Context.SetCurrentWorld(World);
		const UPersonalFarTerrainSubsystem* FarTerrain = World->GetSubsystem<UPersonalFarTerrainSubsystem>();
		TestNotNull(TEXT("a game world has the far terrain's subsystem"), FarTerrain);
		TestNull(TEXT("no texture before the far terrain is shown"), FarTerrain ? FarTerrain->GetColorTexture() : nullptr);
		TestNull(TEXT("the source's default way finds none either"), FPersonalUIMapSource::DefaultEnvironment().FarTerrainTexture());
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	return true;
}

namespace PersonalUIMapTests
{
	const FName PageView(TEXT("Page"));
	const FName CompassView(TEXT("Compass"));

	/** The tiles the builder holds for a box at a scale (its detail step, reaching into the box). */
	int32 TilesFor(const FPersonalUIMapSource& Source, const FBox2D& Box, double Scale)
	{
		const FIntPoint Detail = FACEWaypointTiles::Detail(Scale);
		int32 Count = 0;
		if (const auto* Tiles = Source.Tiles())
		{
			for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Tiles)
			{
				if (Tile->Key.Z == Detail.X && Tile->Resolution == Detail.Y && FACEWaypointTiles::Bounds(Tile->Key).Intersect(Box))
				{
					++Count;
				}
			}
		}
		return Count;
	}

	/** Asks for the views and ticks until none waits for a tile. Seconds it took, or negative on a timeout; the longest tick in OutLongest. */
	double FillViews(FPersonalUIMapSource& Source, TConstArrayView<TTuple<FName, FPersonalUIMapView, EPersonalUIMapShape>> Views, double& OutLongest,
		TFunctionRef<void()> EachTick = [] {}, double TimeoutSeconds = 120.0)
	{
		const double Start = FPlatformTime::Seconds();
		OutLongest = 0.0;
		while (FPlatformTime::Seconds() - Start < TimeoutSeconds)
		{
			for (const auto& V : Views)
			{
				Source.Ask(V.Get<0>(), V.Get<1>(), V.Get<2>());
			}
			const double Before = FPlatformTime::Seconds();
			Source.Tick();
			OutLongest = FMath::Max(OutLongest, FPlatformTime::Seconds() - Before);
			EachTick();
			bool bLoading = false;
			for (const auto& V : Views)
			{
				bLoading |= Source.IsLoading(V.Get<0>());
			}
			if (!bLoading)
			{
				return FPlatformTime::Seconds() - Start;
			}
			FPlatformProcess::Sleep(0.001f);
		}
		return -1.0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMapTilesTest, "ACE.Personal.UI.Map.Tiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMapTilesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMapTests;
	using FAsk = TTuple<FName, FPersonalUIMapView, EPersonalUIMapShape>;
	if (!TestTrue(TEXT("the DAT files are there"), PersonalFarTerrainBake::SourceKey(ACETestDatDirectory()).IsSet()))
	{
		return false;
	}
	const FVector2D Town = PersonalUIMap::MapOf(Holtburg());

	// The fit of the views' needs into Waypoint's limits.
	{
		int32 Tiles = 0;
		int64 Pixels = 0;
		const FPersonalUIMapView Page = View(Town, PersonalUIMap::PixelsPerUnitFor(2000.0, 560), 0.0, FIntPoint(560, 560));
		FPersonalUIMapSource::TileNeed(PersonalUIMap::VisibleBox(Page), Page.PixelsPerUnit, Tiles, Pixels);
		TestTrue(TEXT("2 km on 560 px: 256 px tiles of 4 landblocks"), FACEWaypointTiles::Detail(Page.PixelsPerUnit) == FIntPoint(4, 256) && Tiles >= 9 && Tiles <= 16 && Pixels == int64(Tiles) * 256 * 256);
		FPersonalUIMapSource::TileNeed(PersonalUIMap::VisibleBox(Page), 1.0, Tiles, Pixels);
		TestEqual(TEXT("no tiles under the builder's lowest scale"), Tiles, 0);
		FPersonalUIMapSource::TileNeed(FBox2D(FVector2D(300.0, 300.0), FVector2D(301.0, 301.0)), 100.0, Tiles, Pixels);
		TestEqual(TEXT("no tiles outside the world"), Tiles, 0);

		const FBox2D Boxes[] = {FBox2D(Town - FVector2D(1.2, 1.2), Town + FVector2D(1.2, 1.2)), FBox2D(Town - FVector2D(0.5, 0.5), Town + FVector2D(0.5, 0.5))};
		double Scales[] = {1400.0, 300.0};
		FPersonalUIMapSource::FitScales(Boxes, Scales);
		int32 TotalTiles = 0;
		int64 TotalPixels = 0;
		for (int32 I = 0; I < 2; ++I)
		{
			FPersonalUIMapSource::TileNeed(Boxes[I], Scales[I], Tiles, Pixels);
			TotalTiles += Tiles;
			TotalPixels += Pixels;
		}
		TestTrue(TEXT("two views too large together are brought inside the limits"), TotalTiles <= FPersonalUIMapSource::MaxTiles && TotalPixels <= FPersonalUIMapSource::MaxTilePixels);
		TestTrue(TEXT("the larger one gives way, the smaller keeps its scale"), Scales[0] < 1400.0 && Scales[1] == 300.0);
		double Small[] = {67.2, 272.0};
		FPersonalUIMapSource::FitScales(Boxes, Small);
		TestTrue(TEXT("views that fit keep their scales"), Small[0] == 67.2 && Small[1] == 272.0);
	}

	double Clock = 1000.0;
	FPersonalUIMapSource::FEnvironment E = TestEnvironment();
	E.Now = [&Clock] { return Clock; };
	FPersonalUIMapSource Source(E);
	TestNull(TEXT("no tiles before a view asks"), Source.Tiles());

	// One view: Holtburg, 560 px, 2 km across.
	const FPersonalUIMapView Page = View(Town, PersonalUIMap::PixelsPerUnitFor(2000.0, 560), 0.0, FIntPoint(560, 560));
	const FBox2D PageBox = PersonalUIMap::VisibleBox(Page);
	int32 PageNeed = 0;
	int64 PagePixels = 0;
	FPersonalUIMapSource::TileNeed(PageBox, Page.PixelsPerUnit, PageNeed, PagePixels);
	// What the builder is asked for (map follow cost, 2026-12-04): the view's box with its margin, grown to the tile grid.
	const FBox2D PageAskBox = FPersonalUIMapSource::SnapToTiles(PageBox, Page.PixelsPerUnit);
	int32 PageAsked = 0;
	FPersonalUIMapSource::TileNeed(PageAskBox, Page.PixelsPerUnit, PageAsked, PagePixels);
	TestTrue(TEXT("the asked box holds the view and its tiles, and at most one more row of tiles on each side"), PageAskBox.IsInside(PageBox) && PageAsked >= PageNeed && PageAsked <= PageNeed + 16);
	{
		// The asked box is the same while the view slides inside its tiles.
		FPersonalUIMapView Slid = Page;
		PersonalUIMap::Pan(Slid, FVector2D(3.0, -2.0));
		TestTrue(TEXT("a view that slides a little asks for the same box"), FPersonalUIMapSource::SnapToTiles(PersonalUIMap::VisibleBox(Slid), Slid.PixelsPerUnit) == PageAskBox);
		TestTrue(TEXT("under the builder's lowest scale the box is the view's"), FPersonalUIMapSource::SnapToTiles(PageBox, 1.0) == PageBox);
	}
	{
		const FAsk Asks[] = {FAsk(PageView, Page, EPersonalUIMapShape::Rectangle)};
		// Arrival order: nearest the view's center first (the builder's rule).
		TArray<const FACEWaypointTiles::FTile*> Seen;
		TArray<double> Distances;
		double Longest = 0.0;
		const double Seconds = FillViews(Source, Asks, Longest, [&]
		{
			if (const auto* Tiles = Source.Tiles())
			{
				for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Tiles)
				{
					if (!Seen.Contains(Tile.Get()))
					{
						Seen.Add(Tile.Get());
						Distances.Add((FACEWaypointTiles::Bounds(Tile->Key).GetCenter() - PageAskBox.GetCenter()).SizeSquared());
					}
				}
			}
		});
		if (!TestTrue(TEXT("the view's tiles arrive"), Seconds >= 0.0 && Source.Tiles() != nullptr))
		{
			return false;
		}
		TestEqual(TEXT("every tile the view needs is there"), TilesFor(Source, PageBox, Page.PixelsPerUnit), PageNeed);
		TestEqual(TEXT("and no other than the asked box's"), Source.Tiles()->Num(), PageAsked);
		bool bNearestFirst = true;
		for (int32 I = 1; I < Distances.Num(); ++I)
		{
			bNearestFirst &= Distances[I] >= Distances[I - 1] - 1e-9;
		}
		TestTrue(TEXT("nearest the center first"), bNearestFirst);
		for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Source.Tiles())
		{
			TestTrue(TEXT("a tile has its texture"), Tile->Texture.IsValid() && Tile->Texture->GetSizeX() == Tile->Resolution);
		}
		TestEqual(TEXT("the scale asked is the view's"), Source.AskedScale(PageView), Page.PixelsPerUnit);
		AddInfo(FString::Printf(TEXT("560 px at 2 km: %d tiles (%d in view) in %.2f s (%.0f ms each), %.1f MiB; the longest tick %.1f ms"), PageAsked, PageNeed, Seconds,
			Seconds * 1000.0 / FMath::Max(1, PageAsked), Source.TileBytes() / 1048576.0, Longest * 1000.0));
	}

	// A frame without a change asks the builder nothing.
	{
		const int64 Calls = Source.BuilderCalls();
		const uint32 Version = Source.TilesVersion();
		for (int32 Frame = 0; Frame < 10; ++Frame)
		{
			Clock += 0.016;
			Source.Ask(PageView, Page, EPersonalUIMapShape::Rectangle);
			Source.Tick();
		}
		TestEqual(TEXT("ten frames without a change: the builder is not asked"), Source.BuilderCalls(), Calls);
		TestEqual(TEXT("and no tile comes or goes"), Source.TilesVersion(), Version);
		TestFalse(TEXT("the view is full"), Source.IsLoading(PageView));
	}

	// A move by half the view: the tiles still in view are kept, the new ones arrive.
	{
		FPersonalUIMapView Moved = Page;
		PersonalUIMap::Pan(Moved, FVector2D(-280.0, 0.0));
		const FBox2D MovedBox = PersonalUIMap::VisibleBox(Moved);
		TArray<const FACEWaypointTiles::FTile*> Before;
		for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Source.Tiles())
		{
			if (FACEWaypointTiles::Bounds(Tile->Key).Intersect(MovedBox))
			{
				Before.Add(Tile.Get());
			}
		}
		const FAsk Asks[] = {FAsk(PageView, Moved, EPersonalUIMapShape::Rectangle)};
		double Longest = 0.0;
		const double Seconds = FillViews(Source, Asks, Longest);
		int32 MovedNeed = 0;
		int64 MovedPixels = 0;
		FPersonalUIMapSource::TileNeed(MovedBox, Moved.PixelsPerUnit, MovedNeed, MovedPixels);
		TestTrue(TEXT("the moved view fills"), Seconds >= 0.0);
		TestEqual(TEXT("every tile the moved view needs is there"), TilesFor(Source, MovedBox, Moved.PixelsPerUnit), MovedNeed);
		int32 Kept = 0;
		for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Source.Tiles())
		{
			Kept += Before.Contains(Tile.Get()) ? 1 : 0;
		}
		TestEqual(TEXT("the tiles still in view are the same ones"), Kept, Before.Num());
		AddInfo(FString::Printf(TEXT("560 px at 2 km, moved by half the view: %d new tiles in %.2f s"), MovedNeed - Before.Num(), Seconds));
	}

	// No view asks: the tiles stay for the hold time, then go.
	{
		const uint32 Version = Source.TilesVersion();
		Clock += FPersonalUIMapSource::TileHoldSeconds - 1.0;
		Source.Tick();
		TestNotNull(TEXT("kept just before the time is up"), Source.Tiles());
		Clock += 2.0;
		const bool bMore = Source.Tick();
		TestNull(TEXT("let go after the time"), Source.Tiles());
		TestTrue(TEXT("the change is told"), Source.TilesVersion() != Version);
		TestEqual(TEXT("no tile memory left"), Source.TileBytes(), int64(0));
		// The far view goes with the tiles (map build 2), also one still on its way: the source has no work left.
		TestNull(TEXT("the far view's texture is let go with the tiles"), Source.FarTexture());
		TestFalse(TEXT("no far view on its way either"), Source.IsFarLoading());
		TestFalse(TEXT("no work left: the ticker ends"), bMore);
		TestFalse(TEXT("and stays ended"), Source.Tick());
	}

	// The far view's texture alone is held for the hold time and let go after it; the next view gets it again.
	{
		const TStrongObjectPtr<UTexture2D> FarTerrains(UTexture2D::CreateTransient(4, 4, PF_B8G8R8A8));
		bool bOn = true;
		double FarClock = 500.0;
		FPersonalUIMapSource::FEnvironment FarE = TestEnvironment();
		FarE.Now = [&FarClock] { return FarClock; };
		FarE.FarTerrainTexture = [&FarTerrains, &bOn]() -> UTexture2D* { return bOn ? FarTerrains.Get() : nullptr; };
		FPersonalUIMapSource Held(FarE);
		// A world view: wider than the limit for live tiles, so the far view alone.
		const FBox2D WorldBox = PersonalUIMap::World();
		const FPersonalUIMapView Whole = View(WorldBox.GetCenter(), 700.0 / WorldBox.GetSize().X, 0.0, FIntPoint(700, 700));
		Held.Ask(PageView, Whole, EPersonalUIMapShape::Rectangle);
		Held.Tick();
		TestTrue(TEXT("a shown view has the far view"), Held.FarTexture() == FarTerrains.Get());
		// The far terrain ends; the view closes.
		bOn = false;
		FarClock += FPersonalUIMapSource::TileHoldSeconds - 1.0;
		TestTrue(TEXT("held: the ticker goes on"), Held.Tick());
		TestTrue(TEXT("the far view is kept just before the time is up"), Held.FarTexture() == FarTerrains.Get());
		FarClock += 2.0;
		const uint32 Version = Held.FarVersion();
		TestFalse(TEXT("after the time no work is left"), Held.Tick());
		TestNull(TEXT("the far view's texture is let go (verifier's finding 2 of build 1)"), Held.FarTexture());
		TestTrue(TEXT("the change is told"), Held.FarVersion() != Version);
		bOn = true;
		Held.Ask(PageView, Whole, EPersonalUIMapShape::Rectangle);
		Held.Tick();
		TestTrue(TEXT("the next view gets the far view again"), Held.FarTexture() == FarTerrains.Get());
	}

	// The tile limit (map build 2): a view wider than LiveTilesMaxMeters asks the builder for nothing and draws the far view alone.
	{
		double LimitClock = 100.0;
		FPersonalUIMapSource::FEnvironment LimitE = TestEnvironment();
		LimitE.Now = [&LimitClock] { return LimitClock; };
		FPersonalUIMapSource Limited(LimitE);
		const double Limit = FPersonalUIMapSource::LiveTilesMaxMeters;
		TestEqual(TEXT("the hold time is five minutes"), FPersonalUIMapSource::TileHoldSeconds, 300.0);
		TestTrue(TEXT("a view at the limit wants tiles"), FPersonalUIMapSource::WantsTiles(View(Town, PersonalUIMap::PixelsPerUnitFor(Limit, 560), 0.0, FIntPoint(560, 560))));
		TestFalse(TEXT("a view just over it does not"), FPersonalUIMapSource::WantsTiles(View(Town, PersonalUIMap::PixelsPerUnitFor(Limit * 1.01, 560), 0.0, FIntPoint(560, 560))));
		TestFalse(TEXT("the longer side counts"), FPersonalUIMapSource::WantsTiles(View(Town, PersonalUIMap::PixelsPerUnitFor(Limit * 0.8, 560), 0.0, FIntPoint(840, 560))));
		const FPersonalUIMapView Wide = View(Town, PersonalUIMap::PixelsPerUnitFor(Limit * 2.0, 560), 0.0, FIntPoint(560, 560));
		TestTrue(TEXT("the builder itself would make tiles at this scale"), Wide.PixelsPerUnit >= FPersonalUIMapSource::MinTileScale);
		for (int32 Frame = 0; Frame < 5; ++Frame)
		{
			LimitClock += 0.016;
			Limited.Ask(PageView, Wide, EPersonalUIMapShape::Rectangle);
			Limited.Tick();
		}
		TestEqual(TEXT("a wide view: the builder is not asked"), Limited.BuilderCalls(), int64(0));
		TestNull(TEXT("a wide view: no builder, no tiles"), Limited.Tiles());
		TestTrue(TEXT("a wide view draws the far view alone"), Limited.IsFarAlone(PageView));
		TestFalse(TEXT("a wide view waits for no tile"), Limited.IsLoading(PageView));
		// Zoomed in under the limit the tiles come; zoomed out again they stay held but are not drawn in the wide view.
		const FAsk Close[] = {FAsk(PageView, Page, EPersonalUIMapShape::Rectangle)};
		double Longest = 0.0;
		TestTrue(TEXT("zoomed in: the tiles arrive"), FillViews(Limited, Close, Longest) >= 0.0 && Limited.Tiles() && Limited.Tiles()->Num() == PageAsked);
		TestFalse(TEXT("zoomed in: not the far view alone"), Limited.IsFarAlone(PageView));
		const int64 Calls = Limited.BuilderCalls();
		for (int32 Frame = 0; Frame < 5; ++Frame)
		{
			LimitClock += 0.016;
			Limited.Ask(PageView, Wide, EPersonalUIMapShape::Rectangle);
			Limited.Tick();
		}
		TestEqual(TEXT("zoomed out again: the builder is not asked"), Limited.BuilderCalls(), Calls);
		FPersonalUIMapPainter WidePainter;
		FPersonalUIMapPaintArgs WideArgs;
		WideArgs.View = Wide;
		WidePainter.Build(Limited, WideArgs, FSlateRenderTransform(), 1.f);
		int32 TileBatches = 0;
		for (const FPersonalUIMapPainter::FBatch& Batch : WidePainter.Batches())
		{
			TileBatches += Batch.Kind == FPersonalUIMapPainter::EBatch::Tile ? 1 : 0;
		}
		TestEqual(TEXT("the wide view draws no tile, though the builder still holds some"), TileBatches, 0);
		TestTrue(TEXT("the tiles are held"), Limited.Tiles() && Limited.Tiles()->Num() > 0);

		// A single view larger than the builder's limits at every scale (finding 3 of build 1) says so and draws the far view alone.
		// No screen is that large at 4 km; the fit is tried on its own.
		const FBox2D Huge[] = {FBox2D(Town - FVector2D(8.0, 8.0), Town + FVector2D(8.0, 8.0))};
		double HugeScale[] = {40000.0};
		FPersonalUIMapSource::FitScales(Huge, HugeScale);
		int32 Tiles = 0;
		int64 Pixels = 0;
		FPersonalUIMapSource::TileNeed(Huge[0], HugeScale[0], Tiles, Pixels);
		TestTrue(TEXT("a view over the limits is brought inside them or under the lowest scale"), Tiles <= FPersonalUIMapSource::MaxTiles && Pixels <= FPersonalUIMapSource::MaxTilePixels);
		AddInfo(FString::Printf(TEXT("A 16 unit box at 40,000 px per unit is fitted to %.1f px per unit (%d tiles)"), HugeScale[0], Tiles));
	}

	// Two views at once, from nothing: the Map page and the Compass's disc turned 45 degrees. One builder serves both, in turns.
	{
		const FPersonalUIMapView Compass = View(Town, PersonalUIMap::PixelsPerUnitFor(300.0, 340), 45.0, FIntPoint(340, 340));
		const FBox2D CompassBox = PersonalUIMap::VisibleDiscBox(Compass);
		int32 CompassNeed = 0;
		int64 CompassPixels = 0;
		FPersonalUIMapSource::TileNeed(CompassBox, Compass.PixelsPerUnit, CompassNeed, CompassPixels);
		int32 CompassAsked = 0;
		FPersonalUIMapSource::TileNeed(FPersonalUIMapSource::SnapToTiles(CompassBox, Compass.PixelsPerUnit), Compass.PixelsPerUnit, CompassAsked, CompassPixels);
		TestTrue(TEXT("the two views use different detail steps"), FACEWaypointTiles::Detail(Compass.PixelsPerUnit).X != FACEWaypointTiles::Detail(Page.PixelsPerUnit).X);
		const FAsk Asks[] = {FAsk(PageView, Page, EPersonalUIMapShape::Rectangle), FAsk(CompassView, Compass, EPersonalUIMapShape::Disc)};
		// Whose tile each arrival is, in order.
		TArray<const FACEWaypointTiles::FTile*> Seen;
		TArray<bool> ForCompass;
		double Longest = 0.0;
		const double Seconds = FillViews(Source, Asks, Longest, [&]
		{
			if (const auto* Tiles = Source.Tiles())
			{
				for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Tiles)
				{
					if (!Seen.Contains(Tile.Get()))
					{
						Seen.Add(Tile.Get());
						ForCompass.Add(Tile->Key.Z == FACEWaypointTiles::Detail(Compass.PixelsPerUnit).X);
					}
				}
			}
		});
		TestTrue(TEXT("both views fill"), Seconds >= 0.0);
		TestEqual(TEXT("the page's tiles"), TilesFor(Source, PageBox, Page.PixelsPerUnit), PageNeed);
		TestEqual(TEXT("the compass's tiles"), TilesFor(Source, CompassBox, Compass.PixelsPerUnit), CompassNeed);
		TestEqual(TEXT("one builder holds both"), Source.Tiles()->Num(), PageAsked + CompassAsked);
		// While both wait, the arrivals alternate.
		const int32 Shared = 2 * FMath::Min(PageAsked, CompassAsked);
		bool bTurns = ForCompass.Num() >= Shared;
		for (int32 I = 1; bTurns && I < Shared; ++I)
		{
			bTurns = ForCompass[I] != ForCompass[I - 1];
		}
		TestTrue(TEXT("the views take turns"), bTurns);
		AddInfo(FString::Printf(TEXT("Two views from nothing (560 px at 2 km, 340 px disc at 300 m): %d + %d tiles in %.2f s, %.1f MiB"),
			PageAsked, CompassAsked, Seconds, Source.TileBytes() / 1048576.0));

		// Drawn: each view's painter has the far view and the tiles that reach into the view, inside its shape.
		FPersonalUIMapPainter PagePainter, CompassPainter;
		FPersonalUIMapPaintArgs PageArgs, CompassArgs;
		PageArgs.View = Page;
		CompassArgs.View = Compass;
		CompassArgs.Shape = EPersonalUIMapShape::Disc;
		for (const double FarStart = FPlatformTime::Seconds(); !Source.FarTexture() && FPlatformTime::Seconds() - FarStart < 120.0;)
		{
			FillViews(Source, Asks, Longest);
		}
		TestNotNull(TEXT("the far view arrives while the views are shown"), Source.FarTexture());
		TestTrue(TEXT("the page's geometry is made"), PagePainter.Build(Source, PageArgs, FSlateRenderTransform(), 1.f));
		TestTrue(TEXT("the compass's geometry is made"), CompassPainter.Build(Source, CompassArgs, FSlateRenderTransform(), 1.f));
		const auto Count = [](const FPersonalUIMapPainter& Painter, FPersonalUIMapPainter::EBatch Kind)
		{
			int32 N = 0;
			for (const FPersonalUIMapPainter::FBatch& Batch : Painter.Batches())
			{
				N += Batch.Kind == Kind && Batch.Vertices.Num() >= 3 ? 1 : 0;
			}
			return N;
		};
		TestEqual(TEXT("the page draws the ground"), Count(PagePainter, FPersonalUIMapPainter::EBatch::Ground), 1);
		TestEqual(TEXT("the page draws the far view"), Count(PagePainter, FPersonalUIMapPainter::EBatch::Far), 1);
		// The tiles that reach into the page's view: its own, and those of the compass's finer ones that lie in it.
		int32 InPage = 0;
		for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Source.Tiles())
		{
			const FBox2D Common = FACEWaypointTiles::Bounds(Tile->Key).Overlap(PageBox);
			InPage += Common.bIsValid && Common.GetSize().X > 1e-9 && Common.GetSize().Y > 1e-9 ? 1 : 0;
		}
		TestTrue(TEXT("the page draws its tiles and the compass's finer ones inside it"), Count(PagePainter, FPersonalUIMapPainter::EBatch::Tile) == InPage && InPage >= PageNeed + CompassNeed);
		TestEqual(TEXT("the compass draws the far view"), Count(CompassPainter, FPersonalUIMapPainter::EBatch::Far), 1);
		TestTrue(TEXT("the compass draws its tiles, over the page's coarser ones"), Count(CompassPainter, FPersonalUIMapPainter::EBatch::Tile) >= CompassNeed);
		bool bInRect = true, bInDisc = true, bWhole = true, bFineAbove = true;
		for (const FPersonalUIMapPainter::FBatch& Batch : PagePainter.Batches())
		{
			for (const FSlateVertex& V : Batch.Vertices)
			{
				bInRect &= V.Position.X >= -0.01f && V.Position.Y >= -0.01f && V.Position.X <= 560.01f && V.Position.Y <= 560.01f;
				bWhole &= FMath::IsNearlyEqual(V.Position.X, FMath::RoundToFloat(V.Position.X), 0.001f) && FMath::IsNearlyEqual(V.Position.Y, FMath::RoundToFloat(V.Position.Y), 0.001f);
			}
		}
		int32 CoarseLayer = 0, FineLayer = 0;
		for (const FPersonalUIMapPainter::FBatch& Batch : CompassPainter.Batches())
		{
			for (const FSlateVertex& V : Batch.Vertices)
			{
				bInDisc &= FVector2f::Distance(V.Position, FVector2f(170.f, 170.f)) <= 170.01f;
			}
			if (const TSharedPtr<FACEWaypointTiles::FTile> Tile = Batch.Tile.Pin())
			{
				(Tile->Key.Z == FACEWaypointTiles::Detail(Compass.PixelsPerUnit).X ? FineLayer : CoarseLayer) = Batch.Layer;
			}
		}
		bFineAbove = FineLayer > CoarseLayer && CoarseLayer > 1;
		TestTrue(TEXT("the page's geometry stays inside its rectangle"), bInRect);
		TestTrue(TEXT("north up: every corner on a whole pixel"), bWhole);
		TestTrue(TEXT("the compass's geometry stays inside its disc"), bInDisc);
		TestTrue(TEXT("finer tiles lie above coarser ones, both above the far view"), bFineAbove);

		// No work on a frame without a change: no geometry, nothing asked of the builder.
		const int64 Calls = Source.BuilderCalls();
		const int32 PageBuilds = PagePainter.Builds(), CompassBuilds = CompassPainter.Builds();
		for (int32 Frame = 0; Frame < 10; ++Frame)
		{
			Source.Ask(PageView, Page, EPersonalUIMapShape::Rectangle);
			Source.Ask(CompassView, Compass, EPersonalUIMapShape::Disc);
			Source.Tick();
			TestFalse(TEXT("a frame without a change: the page makes no geometry"), PagePainter.Build(Source, PageArgs, FSlateRenderTransform(), 1.f));
			TestFalse(TEXT("a frame without a change: the compass makes no geometry"), CompassPainter.Build(Source, CompassArgs, FSlateRenderTransform(), 1.f));
		}
		TestTrue(TEXT("the geometry was made once each"), PagePainter.Builds() == PageBuilds && CompassPainter.Builds() == CompassBuilds);
		TestEqual(TEXT("two full views, nothing moves: the builder is not asked"), Source.BuilderCalls(), Calls);
		// A change makes it again: the view turned, and the widget moved on the screen.
		CompassArgs.View.AngleDeg = 50.0;
		TestTrue(TEXT("a turned view is made again"), CompassPainter.Build(Source, CompassArgs, FSlateRenderTransform(), 1.f));
		const FVector2f Before = PagePainter.Batches()[0].Vertices[0].Position;
		TestTrue(TEXT("a moved widget is made again"), PagePainter.Build(Source, PageArgs, FSlateRenderTransform(FVector2f(40.f, 25.f)), 1.f));
		TestTrue(TEXT("and lies where the widget is"), PagePainter.Batches()[0].Vertices[0].Position.Equals(Before + FVector2f(40.f, 25.f), 0.001f));
		// The Compass alone goes on; the page's tiles stay until Waypoint's limits push them out.
		for (int32 Frame = 0; Frame < 3; ++Frame)
		{
			Source.Ask(CompassView, Compass, EPersonalUIMapShape::Disc);
			Source.Tick();
		}
		TestEqual(TEXT("the compass keeps its tiles when the page closes"), TilesFor(Source, CompassBox, Compass.PixelsPerUnit), CompassNeed);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMapDungeonTest, "ACE.Personal.UI.Map.Dungeon",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMapDungeonTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMapTests;
	FDatWorld W;
	if (!TestTrue(TEXT("the DAT files load"), W.bOk))
	{
		return false;
	}
	FPersonalUIMapSource::FEnvironment E = TestEnvironment();
	E.Dat = [&W] { return W.Dat; };
	FPersonalUIMapSource Source(E);
	const FPersonalUIMapDungeon& Dungeon = Source.Dungeon();
	TestFalse(TEXT("no dungeon before a view asks"), Dungeon.IsLoading() || Dungeon.IsComplete());
	TestFalse(TEXT("no work without a dungeon"), Source.Tick());

	Source.AskDungeon(DungeonCell);
	TestEqual(TEXT("the dungeon's landblock"), Dungeon.Landblock(), 0x01430000u);
	TestTrue(TEXT("the loading has begun"), Dungeon.IsLoading() && Source.Tick());
	int32 Ticks = 0, LongTicks = 0;
	const double Seconds = LoadDungeon(Source, Ticks, LongTicks);
	if (!TestTrue(TEXT("the dungeon loads"), Seconds >= 0.0))
	{
		return false;
	}
	TestTrue(TEXT("its cells, 4,096 at most"), Dungeon.CellCount() > 0 && Dungeon.CellCount() <= FPersonalUIMapDungeon::MaxCells && Dungeon.CellsRead() == Dungeon.CellCount());
	TestTrue(TEXT("two cells a tick at most"), Ticks >= int32(Dungeon.CellCount()) / FPersonalUIMapDungeon::CellsPerTick);
	TestTrue(TEXT("outlines and floor triangles"), Dungeon.Lines().Num() > 0 && Dungeon.Fills().Num() > 0);
	TestTrue(TEXT("the seams inside the floors are gone, as in Waypoint"), Dungeon.Lines().Num() < Dungeon.InputEdgeCount());
	TestTrue(TEXT("the outlines have a size"), Dungeon.Bounds().bIsValid && Dungeon.Bounds().GetSize().X > 0.0 && Dungeon.Bounds().GetSize().Y > 0.0);
	// The budget is looked at before each cell and each outline piece: a tick ends within one such piece after 2 ms.
	// Reported, not judged (map build 2).
	AddInfo(FString::Printf(TEXT("Dungeon 0143 tick times: %d of %d over 2.5 ms; the longest %.2f ms"), LongTicks, Ticks, Dungeon.LongestTick() * 1000.0));
	TestFalse(TEXT("no work left when it is complete"), Source.Tick());
	AddInfo(FString::Printf(TEXT("Dungeon 0143: %u cells, %d floor edges -> %d outline pieces, %d floor triangles; %.2f s in %d ticks, the longest %.2f ms, %d over 2.5 ms"),
		Dungeon.CellCount(), Dungeon.InputEdgeCount(), Dungeon.Lines().Num(), Dungeon.Fills().Num(), Seconds, Ticks, Dungeon.LongestTick() * 1000.0, LongTicks));

	// The same landblock again keeps what is loaded.
	const uint32 Version = Dungeon.Version();
	const int32 LineCount = Dungeon.Lines().Num();
	Source.AskDungeon(0x01430100u);
	TestTrue(TEXT("another cell of the same dungeon keeps it"), Dungeon.Version() == Version && Dungeon.IsComplete());

	// Drawn: black ground, then the outlines inside the shape; the floors near the height bright and above the others.
	const double Floor = CommonFloor(Dungeon);
	for (const EPersonalUIMapShape Shape : {EPersonalUIMapShape::Rectangle, EPersonalUIMapShape::Disc})
	{
		FPersonalUIMapPainter Painter;
		FPersonalUIMapPaintArgs Args;
		Args.View = DungeonView(Dungeon, FIntPoint(340, 340), Shape == EPersonalUIMapShape::Disc ? 45.0 : 0.0, 2.0);
		Args.Shape = Shape;
		Args.bDungeon = true;
		Args.FloorHeight = Floor;
		TestTrue(TEXT("the dungeon's geometry is made"), Painter.Build(Source, Args, FSlateRenderTransform(), 1.f));
		int32 Kinds[5] = {};
		int32 NearLayer = -1, OtherLayer = -1;
		bool bInside = true;
		for (const FPersonalUIMapPainter::FBatch& Batch : Painter.Batches())
		{
			++Kinds[int32(Batch.Kind)];
			for (const FSlateVertex& V : Batch.Vertices)
			{
				bInside &= Shape == EPersonalUIMapShape::Disc ? FVector2f::Distance(V.Position, FVector2f(170.f, 170.f)) <= 170.01f
					: V.Position.X >= -0.01f && V.Position.Y >= -0.01f && V.Position.X <= 340.01f && V.Position.Y <= 340.01f;
			}
			if (Batch.Kind == FPersonalUIMapPainter::EBatch::Lines && Batch.Vertices.Num() > 0)
			{
				(Batch.Vertices[1].Color == FPersonalUIMapPainter::LineColor(true) ? NearLayer : OtherLayer) = Batch.Layer;
			}
		}
		TestTrue(TEXT("the ground and the outlines, no far view and no tiles"), Kinds[int32(FPersonalUIMapPainter::EBatch::Ground)] == 1
			&& Kinds[int32(FPersonalUIMapPainter::EBatch::Lines)] >= 1 && Kinds[int32(FPersonalUIMapPainter::EBatch::Far)] == 0 && Kinds[int32(FPersonalUIMapPainter::EBatch::Tile)] == 0);
		TestEqual(TEXT("no floor triangles unless asked for"), Kinds[int32(FPersonalUIMapPainter::EBatch::Fill)], 0);
		TestTrue(TEXT("the ground is black"), Painter.Batches()[0].Vertices[0].Color == FColor::Black);
		TestTrue(TEXT("the dungeon's geometry stays inside the shape"), bInside);
		TestTrue(TEXT("the floors near the height lie above the others"), NearLayer > OtherLayer && OtherLayer > 0);

		TestFalse(TEXT("a frame without a change makes no geometry"), Painter.Build(Source, Args, FSlateRenderTransform(), 1.f));
		// The height moves inside the band of the same floors: nothing is made again.
		Args.FloorHeight = Floor + 0.001;
		TestFalse(TEXT("a step up on the same floor makes no geometry"), Painter.Build(Source, Args, FSlateRenderTransform(), 1.f));
		// Far above everything: every floor is dim.
		Args.FloorHeight = Floor + 1000.0;
		TestTrue(TEXT("another floor is made again"), Painter.Build(Source, Args, FSlateRenderTransform(), 1.f));
		bool bAllDim = true;
		for (const FPersonalUIMapPainter::FBatch& Batch : Painter.Batches())
		{
			bAllDim &= Batch.Kind != FPersonalUIMapPainter::EBatch::Lines || Batch.Vertices[1].Color == FPersonalUIMapPainter::LineColor(false);
		}
		TestTrue(TEXT("far from every floor all outlines are dim"), bAllDim);
		// The option to shade the floors.
		Args.FloorHeight = Floor;
		Args.bFillFloors = true;
		TestTrue(TEXT("the shaded floors are made"), Painter.Build(Source, Args, FSlateRenderTransform(), 1.f));
		int32 Fills = 0;
		for (const FPersonalUIMapPainter::FBatch& Batch : Painter.Batches())
		{
			Fills += Batch.Kind == FPersonalUIMapPainter::EBatch::Fill ? Batch.Indices.Num() / 3 : 0;
		}
		TestTrue(TEXT("floor triangles are drawn"), Fills > 0);
	}

	// One dungeon is kept: another landblock replaces it.
	Source.AskDungeon(0x01440100u);
	TestTrue(TEXT("a new landblock drops the old dungeon"), Dungeon.Landblock() == 0x01440000u && Dungeon.Lines().IsEmpty() && Dungeon.Fills().IsEmpty() && Dungeon.Version() != Version);
	Source.AskDungeon(DungeonCell);
	TestTrue(TEXT("and back: loaded again from the start"), Dungeon.Landblock() == 0x01430000u && Dungeon.IsLoading() && Dungeon.Lines().IsEmpty());
	TestTrue(TEXT("the dungeon loads again"), LoadDungeon(Source, Ticks, LongTicks) >= 0.0);
	TestEqual(TEXT("the same outlines as before"), Dungeon.Lines().Num(), LineCount);
	return true;
}

namespace PersonalUIMapTests
{
	// --- Pictures (copies of the chat tests' helpers) ------------------------------------------------------------------------------

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[FMath::Clamp(Y, 0, H - 1) * W + FMath::Clamp(X, 0, W - 1)]; }
		FColor At(FVector2D P) const { return At(FMath::FloorToInt(P.X), FMath::FloorToInt(P.Y)); }
	};

	FString PictureDir()
	{
		FString Dir;
		return (FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI")) / TEXT("Map");
	}

	bool SavePng(const FString& Name, const FPicture& Picture)
	{
		TArray<FColor> Opaque = Picture.Pixels;
		for (FColor& P : Opaque)
		{
			P.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Picture.W, Picture.H, Opaque, Png);
		const FString Path = PictureDir() / Name + TEXT(".png");
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Png, *Path);
	}

	FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size)
	{
		FPicture Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false);
		const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(1.f)[Content];
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			Renderer.DrawWidget(Target, Root, FVector2D(Size), 0.f);
		}
		FlushRenderingCommands();
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Out.Pixels);
		Out.W = Size.X;
		Out.H = Size.Y;
		Target->ReleaseResource();
		return Out;
	}

	/** A widget that draws one view with the paint function, as the Map page and the Compass will. */
	class SMapProbe : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SMapProbe) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		FPersonalUIMapSource* Source = nullptr;
		FPersonalUIMapPaintArgs Args;
		mutable FPersonalUIMapPainter Painter;
		mutable double PaintSeconds = 0.0;
		mutable int32 Paints = 0;
		/** Map build 3: called before each paint with its number, to change what is drawn from one paint to the next (a moving view). */
		TFunction<void(SMapProbe& Probe, int32 Paint)> BeforePaint;
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(Args.View.Size); }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId,
			const FWidgetStyle&, bool) const override
		{
			if (BeforePaint)
			{
				BeforePaint(*const_cast<SMapProbe*>(this), Paints);
			}
			const double Start = FPlatformTime::Seconds();
			const int32 Next = Painter.Paint(*Source, Args, AllottedGeometry, OutDrawElements, LayerId);
			PaintSeconds += FPlatformTime::Seconds() - Start;
			++Paints;
			return Next;
		}
	};

	FPicture RenderArgs(FPersonalUIMapSource& Source, const FPersonalUIMapPaintArgs& Args)
	{
		const TSharedRef<SMapProbe> Probe = SNew(SMapProbe);
		Probe->Source = &Source;
		Probe->Args = Args;
		return Render(Probe, Args.View.Size);
	}

	FPicture RenderView(FPersonalUIMapSource& Source, const FPersonalUIMapView& V, EPersonalUIMapShape Shape)
	{
		FPersonalUIMapPaintArgs Args;
		Args.View = V;
		Args.Shape = Shape;
		return RenderArgs(Source, Args);
	}

	int32 Channel(FColor A, FColor B)
	{
		return FMath::Max3(FMath::Abs(int32(A.R) - B.R), FMath::Abs(int32(A.G) - B.G), FMath::Abs(int32(A.B) - B.B));
	}

	bool IsEmpty(FColor C)
	{
		return C.A == 0 || (C.R == 0 && C.G == 0 && C.B == 0);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMapPicturesTest, "ACE.Personal.UI.Map.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMapPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMapTests;
	using FAsk = TTuple<FName, FPersonalUIMapView, EPersonalUIMapShape>;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	const FString Directory = ACETestDatDirectory();
	const PersonalFarTerrainBake::FKey Key = PersonalFarTerrainBake::SourceKey(Directory);
	if (!TestTrue(TEXT("the DAT files are there"), Key.IsSet()))
	{
		return false;
	}
	const FVector2D Town = PersonalUIMap::MapOf(Holtburg());
	const FBox2D World = PersonalUIMap::World();
	FPersonalUIMapSource Source(TestEnvironment());

	// The plain ground, before the far view is there.
	const FPersonalUIMapView Whole = View(World.GetCenter(), 700.0 / World.GetSize().X, 0.0, FIntPoint(700, 700));
	const FColor Ground = RenderView(Source, Whole, EPersonalUIMapShape::Rectangle).At(350, 350);
	const FColor Wanted = FPersonalUIMapPainter::GroundColor().ToFColor(true);
	TestTrue(FString::Printf(TEXT("the plain dark ground (%d %d %d, wanted %d %d %d)"), Ground.R, Ground.G, Ground.B, Wanted.R, Wanted.G, Wanted.B), Channel(Ground, Wanted) <= 2);

	Source.EnsureFar();
	if (!TestTrue(TEXT("the far view arrives"), TickUntil(Source, 120.0, [&] { return Source.FarTexture() != nullptr; }) >= 0.0))
	{
		return false;
	}

	// The whole world, the far view only.
	{
		const FPicture Picture = RenderView(Source, Whole, EPersonalUIMapShape::Rectangle);
		SavePng(TEXT("Map_World_Far_700"), Picture);
		TSet<uint32> Colors;
		for (const FColor& C : Picture.Pixels)
		{
			Colors.Add(C.DWColor());
		}
		TestTrue(TEXT("the world picture has the terrain's colors"), Colors.Num() > 50);
		// Map build 2: the bake's faulty edges are drawn as sea (the block at the north-west corner, the west and south strips).
		const FColor Sea = FPersonalUIMapPainter::SeaColor();
		int32 NotSea = 0;
		for (const FIntPoint At : {FIntPoint(0, 0), FIntPoint(5, 5), FIntPoint(15, 13), FIntPoint(0, 100), FIntPoint(0, 300), FIntPoint(0, 500), FIntPoint(200, 699), FIntPoint(400, 699), FIntPoint(690, 699)})
		{
			NotSea += Channel(Picture.At(At.X, At.Y), Sea) > 3 ? 1 : 0;
		}
		TestEqual(TEXT("the far picture's north-west block and its west and south strips are drawn in the sea's color"), NotSea, 0);
	}

	// The far view as it is in the bake: color and place of every cell corner, north up and turned.
	{
		FPersonalFarTerrainBake Bake;
		if (TestTrue(TEXT("the cache loads"), Bake.Load(PersonalFarTerrainBake::CachePath(Key), Key.Both())))
		{
			for (const double Angle : {0.0, 45.0})
			{
				// 160 px per map unit: a 24 m cell is 16 px, and the pixel on a cell corner shows that corner's color nearly alone.
				const FPersonalUIMapView Near = View(Town, 160.0, Angle, FIntPoint(560, 560));
				const FPicture Picture = RenderView(Source, Near, EPersonalUIMapShape::Rectangle);
				const FIntPoint Middle(FMath::RoundToInt((Town.X - World.Min.X) * 10.0), FMath::RoundToInt((Town.Y - World.Min.Y) * 10.0));
				// Counted against the bake as it is, and against the bake turned upside down or mirrored: only the first may fit.
				int32 Checked = 0, Same = 0, SameFlipped = 0, SameMirrored = 0;
				for (int32 DX = -12; DX <= 12; ++DX)
				{
					for (int32 DY = -12; DY <= 12; ++DY)
					{
						const FIntPoint Cell = Middle + FIntPoint(DX, DY);
						const FVector2D Pixel = PersonalUIMap::ToPixel(Near, World.Min + FVector2D(Cell) * 0.1);
						if (Pixel.X < 4.0 || Pixel.Y < 4.0 || Pixel.X > 556.0 || Pixel.Y > 556.0)
						{
							continue;
						}
						++Checked;
						const FColor Shown = Picture.At(Pixel);
						Same += Channel(Shown, Bake.ColorAt(Cell.X, Cell.Y)) <= 12 ? 1 : 0;
						SameFlipped += Channel(Shown, Bake.ColorAt(Cell.X, Middle.Y - DY)) <= 12 ? 1 : 0;
						SameMirrored += Channel(Shown, Bake.ColorAt(Middle.X - DX, Cell.Y)) <= 12 ? 1 : 0;
					}
				}
				TestTrue(FString::Printf(TEXT("at %.0f degrees the far view shows each cell corner's color at its place (%d of %d; upside down %d, mirrored %d)"),
					Angle, Same, Checked, SameFlipped, SameMirrored), Checked > 300 && Same >= Checked * 97 / 100 && SameFlipped < Same && SameMirrored < Same);
			}
		}
	}

	// Holtburg, 560 px, about 2 km across: the far view only, then with every tile.
	const FPersonalUIMapView Page = View(Town, PersonalUIMap::PixelsPerUnitFor(2000.0, 560), 0.0, FIntPoint(560, 560));
	{
		const FPicture Far = RenderView(Source, Page, EPersonalUIMapShape::Rectangle);
		SavePng(TEXT("Map_Holtburg_Far_560"), Far);
		const FAsk Asks[] = {FAsk(PageView, Page, EPersonalUIMapShape::Rectangle)};
		double Longest = 0.0;
		TestTrue(TEXT("Holtburg's tiles arrive"), FillViews(Source, Asks, Longest) >= 0.0);
		const FPicture Tiles = RenderView(Source, Page, EPersonalUIMapShape::Rectangle);
		SavePng(TEXT("Map_Holtburg_Tiles_560"), Tiles);
		int32 Differ = 0;
		for (int32 I = 0; I < Far.Pixels.Num(); ++I)
		{
			Differ += Channel(Far.Pixels[I], Tiles.Pixels[I]) > 3 ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("the tiles are drawn over the far view (%d of %d px differ)"), Differ, Far.Pixels.Num()), Differ > Far.Pixels.Num() / 4);
		// The tiles show the same land as the far view under them: the same broad color nearly everywhere.
		int32 Close = 0, Probes = 0;
		for (int32 Y = 20; Y < 560; Y += 40)
		{
			for (int32 X = 20; X < 560; X += 40)
			{
				FIntVector SumFar(0), SumTiles(0);
				for (int32 J = -8; J < 8; ++J)
				{
					for (int32 I = -8; I < 8; ++I)
					{
						const FColor A = Far.At(X + I, Y + J), B = Tiles.At(X + I, Y + J);
						SumFar += FIntVector(A.R, A.G, A.B);
						SumTiles += FIntVector(B.R, B.G, B.B);
					}
				}
				++Probes;
				Close += FMath::Max3(FMath::Abs(SumFar.X - SumTiles.X), FMath::Abs(SumFar.Y - SumTiles.Y), FMath::Abs(SumFar.Z - SumTiles.Z)) / 256 <= 40 ? 1 : 0;
			}
		}
		TestTrue(FString::Printf(TEXT("the tiles lie where the far view shows the same land (%d of %d patches)"), Close, Probes), Close >= Probes * 8 / 10);
	}

	// The Compass's disc, 340 px: about 300 m and about 1 km across north up, and 1 km turned 45 degrees.
	{
		const FPersonalUIMapView Disc300 = View(Town, PersonalUIMap::PixelsPerUnitFor(300.0, 340), 0.0, FIntPoint(340, 340));
		const FPersonalUIMapView Disc1000 = View(Town, PersonalUIMap::PixelsPerUnitFor(1000.0, 340), 0.0, FIntPoint(340, 340));
		FPersonalUIMapView Turned = Disc1000;
		Turned.AngleDeg = 45.0;
		FPicture Pictures[3];
		const TTuple<const TCHAR*, FPersonalUIMapView> Cases[] = {
			MakeTuple(TEXT("Map_Disc_300m_340"), Disc300), MakeTuple(TEXT("Map_Disc_1km_340"), Disc1000), MakeTuple(TEXT("Map_Disc_1km_340_Turned45"), Turned)};
		for (int32 I = 0; I < 3; ++I)
		{
			const FAsk Asks[] = {FAsk(CompassView, Cases[I].Get<1>(), EPersonalUIMapShape::Disc)};
			double Longest = 0.0;
			TestTrue(TEXT("the disc's tiles arrive"), FillViews(Source, Asks, Longest) >= 0.0);
			Pictures[I] = RenderView(Source, Cases[I].Get<1>(), EPersonalUIMapShape::Disc);
			SavePng(Cases[I].Get<0>(), Pictures[I]);
			int32 Outside = 0, Hollow = 0;
			for (int32 Y = 0; Y < 340; ++Y)
			{
				for (int32 X = 0; X < 340; ++X)
				{
					const double Distance = FVector2D::Distance(FVector2D(X + 0.5, Y + 0.5), FVector2D(170.0, 170.0));
					Outside += Distance > 171.0 && !IsEmpty(Pictures[I].At(X, Y)) ? 1 : 0;
					Hollow += Distance < 169.0 && IsEmpty(Pictures[I].At(X, Y)) ? 1 : 0;
				}
			}
			TestEqual(FString::Printf(TEXT("%s: nothing drawn outside the disc"), Cases[I].Get<0>()), Outside, 0);
			TestEqual(FString::Printf(TEXT("%s: the disc is filled to its edge"), Cases[I].Get<0>()), Hollow, 0);
		}
		// Turned: every map point shows the same land as north up, at its turned place.
		int32 Checked = 0, Same = 0;
		for (int32 I = 0; I < 400; ++I)
		{
			const double Angle = I * 2.399963, Radius = 150.0 * FMath::Sqrt((I + 0.5) / 400.0);
			const FVector2D Pixel = FVector2D(170.0, 170.0) + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
			const FVector2D There = PersonalUIMap::ToPixel(Turned, PersonalUIMap::ToMap(Disc1000, Pixel));
			if (FVector2D::Distance(There, FVector2D(170.0, 170.0)) < 160.0)
			{
				++Checked;
				Same += Channel(Pictures[1].At(Pixel), Pictures[2].At(There)) <= 48 ? 1 : 0;
			}
		}
		TestTrue(FString::Printf(TEXT("turned 45 degrees the disc shows the same land at the turned places (%d of %d)"), Same, Checked), Checked > 300 && Same >= Checked * 85 / 100);
	}

	// No seams: tiles alone (no far view under them) leave no ground showing between them, north up and turned.
	{
		FPersonalUIMapSource::FEnvironment E = TestEnvironment();
		// A bake that never arrives.
		const auto Never = MakeShared<TPromise<PersonalFarTerrainBake::FBakePtr>>();
		E.LoadBake = [Never](const FString&) { return Never->GetFuture(); };
		FPersonalUIMapSource Bare(E);
		for (const double Angle : {0.0, 45.0, 17.0})
		{
			for (const EPersonalUIMapShape Shape : {EPersonalUIMapShape::Rectangle, EPersonalUIMapShape::Disc})
			{
				// A scale at which tile edges fall between pixels.
				const FPersonalUIMapView V = View(Town + FVector2D(0.013, 0.007), 263.7, Angle, FIntPoint(340, 340));
				const FAsk Asks[] = {FAsk(PageView, V, Shape)};
				double Longest = 0.0;
				TestTrue(TEXT("the tiles arrive"), FillViews(Bare, Asks, Longest) >= 0.0);
				TestNull(TEXT("no far view in this source"), Bare.FarTexture());
				const FPicture Picture = RenderView(Bare, V, Shape);
				int32 Bare340 = 0;
				for (int32 Y = 0; Y < 340; ++Y)
				{
					for (int32 X = 0; X < 340; ++X)
					{
						const bool bInside = Shape == EPersonalUIMapShape::Rectangle || FVector2D::Distance(FVector2D(X + 0.5, Y + 0.5), FVector2D(170.0, 170.0)) < 169.0;
						Bare340 += bInside && Channel(Picture.At(X, Y), Ground) <= 1 ? 1 : 0;
					}
				}
				TestTrue(FString::Printf(TEXT("no ground between the tiles at %.0f degrees, %s (%d px)"), Angle, Shape == EPersonalUIMapShape::Disc ? TEXT("disc") : TEXT("rectangle"), Bare340),
					Bare340 < 6);
			}
		}
		// A promise must be kept before it goes; the source does not tick again.
		Never->SetValue(PersonalFarTerrainBake::FBakePtr());
	}

	// The dungeon 0143: the whole of it in a rectangle (plain and with the floors shaded), and closer in a disc turned 45 degrees.
	{
		FDatWorld W;
		if (!TestTrue(TEXT("the DAT files load"), W.bOk))
		{
			return false;
		}
		FPersonalUIMapSource::FEnvironment E = TestEnvironment();
		E.Dat = [&W] { return W.Dat; };
		FPersonalUIMapSource Indoors(E);
		Indoors.AskDungeon(DungeonCell);
		int32 Ticks = 0, LongTicks = 0;
		if (!TestTrue(TEXT("the dungeon loads"), LoadDungeon(Indoors, Ticks, LongTicks) >= 0.0))
		{
			return false;
		}
		const auto CountNear = [](const FPicture& Picture, FColor Color, int32 Tolerance)
		{
			int32 N = 0;
			for (const FColor& P : Picture.Pixels)
			{
				N += Channel(P, Color) <= Tolerance ? 1 : 0;
			}
			return N;
		};
		FPersonalUIMapPaintArgs Args;
		Args.bDungeon = true;
		Args.FloorHeight = CommonFloor(Indoors.Dungeon());
		Args.View = DungeonView(Indoors.Dungeon(), FIntPoint(560, 560), 0.0);
		const FPicture Plain = RenderArgs(Indoors, Args);
		SavePng(TEXT("Map_Dungeon_0143_Rect_560"), Plain);
		TestTrue(TEXT("the dungeon on a black ground"), Plain.At(1, 1) == FColor(0, 0, 0, Plain.At(1, 1).A) && CountNear(Plain, FColor::Black, 0) > Plain.Pixels.Num() / 2);
		TestTrue(TEXT("the floors near the height in the bright color"), CountNear(Plain, FPersonalUIMapPainter::LineColor(true), 40) > 200);
		TestTrue(TEXT("the other floors in the dim color"), CountNear(Plain, FPersonalUIMapPainter::LineColor(false), 16) > 50);
		Args.bFillFloors = true;
		const FPicture Filled = RenderArgs(Indoors, Args);
		SavePng(TEXT("Map_Dungeon_0143_Rect_560_Filled"), Filled);
		TestTrue(TEXT("the shaded floors"), CountNear(Filled, FPersonalUIMapPainter::FillColor(true), 3) > 500 && CountNear(Plain, FPersonalUIMapPainter::FillColor(true), 3) == 0);
		Args.bFillFloors = false;
		Args.Shape = EPersonalUIMapShape::Disc;
		Args.View = DungeonView(Indoors.Dungeon(), FIntPoint(340, 340), 45.0, 2.0);
		const FPicture Disc = RenderArgs(Indoors, Args);
		SavePng(TEXT("Map_Dungeon_0143_Disc_340_Turned45"), Disc);
		int32 Outside = 0;
		for (int32 Y = 0; Y < 340; ++Y)
		{
			for (int32 X = 0; X < 340; ++X)
			{
				Outside += FVector2D::Distance(FVector2D(X + 0.5, Y + 0.5), FVector2D(170.0, 170.0)) > 171.0 && !IsEmpty(Disc.At(X, Y)) ? 1 : 0;
			}
		}
		TestEqual(TEXT("the dungeon's disc: nothing drawn outside it"), Outside, 0);
		TestTrue(TEXT("the dungeon's disc: outlines inside it"), CountNear(Disc, FPersonalUIMapPainter::LineColor(true), 40) > 200);
	}
	return true;
}

/**
 * Map build 3, the disc without a cut on every frame: a disc that follows a moving and turning position keeps its geometry as the
 * rectangle does for the same slide, outdoors and indoors, and the kept geometry is moved and turned to where the map is.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMapKeptDiscTest, "ACE.Personal.UI.Map.KeptDisc",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMapKeptDiscTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMapTests;
	constexpr int32 Frames = 120;
	const FVector2D Town = PersonalUIMap::MapOf(Holtburg());
	// A step a frame: 0.25 m (a run of 15 m a second at 60 frames a second), and a turn of 1.5 degrees.
	const FVector2D StepMap = FVector2D(-0.25, 0.05) * PersonalUIMap::UnitsPerMeter();
	constexpr double StepDeg = 1.5;
	const FIntPoint Size(310, 310);
	const double Scale = PersonalUIMap::PixelsPerUnitFor(300.0, Size.X);

	TestTrue(TEXT("the mask's corners reach about 2% of the radius outside the circle"), FMath::IsNearlyEqual(FPersonalUIMapPainter::MaskReach(), 0.0196, 0.0005));

	const auto Run = [&](FPersonalUIMapSource& Source, bool bDungeon, FVector2D Start, double PixelsPerUnit, double FloorHeight, const TCHAR* Where, int32 Frames)
	{
		FPersonalUIMapPainter Rectangle, Disc, Cut;
		Rectangle.SetKeepWhileSliding(true);
		Disc.SetKeepWhileSliding(true);
		const auto Frame = [&](int32 Index)
		{
			FPersonalUIMapPaintArgs Args;
			Args.View = View(Start + StepMap * double(Index), PixelsPerUnit, 0.0, Size);
			Args.Origin = FVector2D(15.0, 15.0);
			Args.bDungeon = bDungeon;
			Args.FloorHeight = FloorHeight;
			Rectangle.Build(Source, Args, FSlateRenderTransform(), 1.f);
			// The disc follows the same position and turns as well.
			Args.Shape = EPersonalUIMapShape::Disc;
			Args.View.AngleDeg = StepDeg * double(Index);
			Disc.Build(Source, Args, FSlateRenderTransform(), 1.f);
			Cut.Build(Source, Args, FSlateRenderTransform(), 1.f);
			return Args;
		};
		Frame(0);
		Frame(0);
		Frame(0);
		const int32 RectangleBefore = Rectangle.Builds(), DiscBefore = Disc.Builds(), CutBefore = Cut.Builds();
		FPersonalUIMapPaintArgs Last;
		for (int32 Index = 1; Index <= Frames; ++Index)
		{
			Last = Frame(Index);
		}
		const int32 RectangleBuilds = Rectangle.Builds() - RectangleBefore, DiscBuilds = Disc.Builds() - DiscBefore, CutBuilds = Cut.Builds() - CutBefore;
		AddInfo(FString::Printf(TEXT("Kept disc, %s, %d frames moving and turning: the kept disc %d picture builds, the rectangle for the same slide %d, a disc cut on every frame %d"),
			Where, Frames, DiscBuilds, RectangleBuilds, CutBuilds));
		TestTrue(FString::Printf(TEXT("%s: the kept disc makes no picture build beyond the rectangle's (%d against %d)"), Where, DiscBuilds, RectangleBuilds), DiscBuilds <= RectangleBuilds);
		TestTrue(FString::Printf(TEXT("%s: and far fewer than one a frame (%d in %d)"), Where, DiscBuilds, Frames), DiscBuilds <= Frames / 20);
		TestEqual(FString::Printf(TEXT("%s: a disc that is not kept is cut on every frame"), Where), CutBuilds, Frames);
		TestTrue(FString::Printf(TEXT("%s: the kept disc is cut by its mask of %d zones and holds no round cut"), Where, FPersonalUIMapPainter::DiscMaskQuads),
			Disc.IsKeptWide() && Disc.Clips().Num() == FPersonalUIMapPainter::DiscMaskQuads);
		// The mask: every corner of every zone at the same distance from the disc's middle, the first zone upright.
		const FVector2D Middle = FVector2D(15.0, 15.0) + FVector2D(Size) * 0.5;
		bool bMask = Disc.Clips().Num() > 0 && Disc.Clips()[0].IsAxisAligned();
		for (const FSlateClippingZone& Zone : Disc.Clips())
		{
			for (const FVector2f& Corner : {Zone.TopLeft, Zone.TopRight, Zone.BottomLeft, Zone.BottomRight})
			{
				bMask &= FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(Corner), Middle), 0.5 * Size.X * UE_DOUBLE_SQRT_2, 1.0);
			}
		}
		TestTrue(FString::Printf(TEXT("%s: the mask's zones are squares around the disc"), Where), bMask);
		// At rest: made once more for exactly what shows, then nothing.
		Frame(Frames);
		Frame(Frames);
		TestTrue(FString::Printf(TEXT("%s: at rest nothing is left to move or turn"), Where), Disc.Slide().IsNearlyZero(1e-6) && FMath::IsNearlyZero(Disc.TurnDeg(), 1e-9));
		const int32 Rest = Disc.Builds();
		for (int32 Index = 0; Index < 30; ++Index)
		{
			Frame(Frames);
		}
		TestEqual(FString::Printf(TEXT("%s: at rest nothing more is made"), Where), Disc.Builds(), Rest);
		return DiscBuilds;
	};

	// Outdoors, with the far view where the DAT files are there.
	FPersonalUIMapSource Source(TestEnvironment());
	const bool bDat = PersonalFarTerrainBake::SourceKey(ACETestDatDirectory()).IsSet();
	if (TestTrue(TEXT("the DAT files are there"), bDat))
	{
		Source.EnsureFar();
		TestTrue(TEXT("the far view arrives"), TickUntil(Source, 120.0, [&] { return Source.FarTexture() != nullptr; }) >= 0.0);
	}
	Run(Source, false, Town, Scale, 0.0, TEXT("outdoors"), 120);
	// A longer run, past the kept margin several times.
	Run(Source, false, Town, Scale, 0.0, TEXT("outdoors, 600 frames"), 600);

	// The kept geometry is where the map is: the far view's corners, moved and turned, against the view's own math.
	if (Source.FarTexture())
	{
		FPersonalUIMapPainter Disc;
		Disc.SetKeepWhileSliding(true);
		FPersonalUIMapPaintArgs Args;
		Args.Shape = EPersonalUIMapShape::Disc;
		Args.Origin = FVector2D(15.0, 15.0);
		Args.View = View(Town, Scale, 30.0, Size);
		const FSlateRenderTransform ToScreen(1.25f, FVector2f(40.f, 20.f));
		TestTrue(TEXT("the first frame makes the geometry"), Disc.Build(Source, Args, ToScreen, 1.25f));
		Args.View.Center += FVector2D(0.011, -0.006);
		Args.View.AngleDeg = 71.0;
		TestFalse(TEXT("a slide and a turn make none"), Disc.Build(Source, Args, ToScreen, 1.25f));
		TestTrue(TEXT("the turn is the angles' difference"), FMath::IsNearlyEqual(Disc.TurnDeg(), 41.0, 1e-9));
		const FBox2D World = PersonalUIMap::World();
		constexpr float Texels = float(FPersonalFarTerrainBake::ColorTextureSize);
		constexpr float Low = 0.5f / Texels, High = (float(FPersonalFarTerrainBake::Dim - 1) + 0.5f) / Texels;
		int32 Checked = 0;
		double Worst = 0.0;
		for (const FPersonalUIMapPainter::FBatch& Batch : Disc.Batches())
		{
			if (Batch.Kind != FPersonalUIMapPainter::EBatch::Far)
			{
				continue;
			}
			for (const FSlateVertex& Vertex : Batch.Vertices)
			{
				// The vertex's map point from its texture point; its place now from the view.
				const FVector2D Map(World.Min.X + double(Vertex.TexCoords[0] - Low) / double(High - Low) * World.GetSize().X,
					World.Min.Y + double(Vertex.TexCoords[1] - Low) / double(High - Low) * World.GetSize().Y);
				const FVector2D Wanted = FVector2D(ToScreen.TransformPoint(FVector2f((Args.Origin + PersonalUIMap::ToPixel(Args.View, Map)) / 1.25)));
				Worst = FMath::Max(Worst, FVector2D::Distance(FVector2D(Disc.OnScreenNow(Vertex.Position)), Wanted));
				++Checked;
			}
		}
		TestTrue(FString::Printf(TEXT("the kept far view, moved and turned, is where the map is (%d corners, %.3f px off at most)"), Checked, Worst), Checked >= 3 && Worst < 0.75);
	}

	// Indoors: the dungeon's outlines.
	if (bDat)
	{
		FDatWorld W;
		if (TestTrue(TEXT("the DAT files load"), W.bOk))
		{
			FPersonalUIMapSource::FEnvironment E = TestEnvironment();
			E.Dat = [&W] { return W.Dat; };
			FPersonalUIMapSource Indoors(E);
			Indoors.AskDungeon(DungeonCell);
			int32 Ticks = 0, LongTicks = 0;
			if (TestTrue(TEXT("the dungeon loads"), LoadDungeon(Indoors, Ticks, LongTicks) >= 0.0))
			{
				Run(Indoors, true, Indoors.Dungeon().Bounds().GetCenter(), Scale, CommonFloor(Indoors.Dungeon()), TEXT("indoors"), 120);
				Run(Indoors, true, Indoors.Dungeon().Bounds().GetCenter(), Scale, CommonFloor(Indoors.Dungeon()), TEXT("indoors, 600 frames"), 600);
			}
			Indoors.Shutdown();
		}
	}
	Source.Shutdown();

	// Drawn: the kept disc after a slide and a turn shows what a disc cut for that view shows, and nothing outside its mask.
	if (GUsingNullRHI || !FApp::CanEverRender() || !bDat)
	{
		AddInfo(TEXT("No renderer (-nullrhi): the kept disc's picture skipped."));
		return true;
	}
	FPersonalUIMapSource Drawn(TestEnvironment());
	Drawn.EnsureFar();
	if (!TestTrue(TEXT("the far view arrives"), TickUntil(Drawn, 120.0, [&] { return Drawn.FarTexture() != nullptr; }) >= 0.0))
	{
		return false;
	}
	const FPersonalUIMapView End = View(Town, PersonalUIMap::PixelsPerUnitFor(1000.0, 340), 45.0, FIntPoint(340, 340));
	const TTuple<FName, FPersonalUIMapView, EPersonalUIMapShape> Asks[] = {MakeTuple(CompassView, End, EPersonalUIMapShape::Disc)};
	double Longest = 0.0;
	TestTrue(TEXT("the disc's tiles arrive"), FillViews(Drawn, Asks, Longest) >= 0.0);
	const FPicture Fresh = RenderView(Drawn, End, EPersonalUIMapShape::Disc);
	const TSharedRef<SMapProbe> Probe = SNew(SMapProbe);
	Probe->Source = &Drawn;
	Probe->Args.Shape = EPersonalUIMapShape::Disc;
	Probe->Args.View = End;
	Probe->Painter.SetKeepWhileSliding(true);
	// Three paints: made for a view 30 px and 45 degrees away, then moved and turned to the end view in two steps.
	Probe->BeforePaint = [End](SMapProbe& P, int32 Paint)
	{
		const double Left = double(FMath::Max(0, 2 - Paint)) / 2.0;
		P.Args.View = End;
		P.Args.View.Center = End.Center + FVector2D(18.0, -24.0) / End.PixelsPerUnit * Left;
		P.Args.View.AngleDeg = End.AngleDeg - 45.0 * Left;
	};
	const FPicture Kept = Render(Probe, FIntPoint(340, 340));
	SavePng(TEXT("Map_Disc_1km_340_Turned45_Kept"), Kept);
	TestEqual(TEXT("the kept disc was made once for the three paints"), Probe->Painter.Builds(), 1);
	int32 Outside = 0, Hollow = 0, Checked = 0, Same = 0;
	const double Reach = 170.0 * (1.0 + FPersonalUIMapPainter::MaskReach());
	for (int32 Y = 0; Y < 340; ++Y)
	{
		for (int32 X = 0; X < 340; ++X)
		{
			const double Distance = FVector2D::Distance(FVector2D(X + 0.5, Y + 0.5), FVector2D(170.0, 170.0));
			Outside += Distance > Reach + 1.0 && !IsEmpty(Kept.At(X, Y)) ? 1 : 0;
			Hollow += Distance < 169.0 && IsEmpty(Kept.At(X, Y)) ? 1 : 0;
			if (Distance < 165.0)
			{
				++Checked;
				Same += Channel(Kept.At(X, Y), Fresh.At(X, Y)) <= 48 ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("the kept disc: nothing drawn outside its mask"), Outside, 0);
	TestEqual(TEXT("the kept disc: filled to the circle"), Hollow, 0);
	TestTrue(FString::Printf(TEXT("the kept disc, moved and turned, shows what a disc cut for the view shows (%d of %d px)"), Same, Checked), Same >= Checked * 97 / 100);
	Drawn.Shutdown();
	return true;
}

/**
 * The map source's times and memory on this PC, written to the log as "MAP MEASURE" lines (map build 1, step 8). Nothing is judged
 * here but that each part ran.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMapMeasureTest, "ACE.Personal.UI.Map.Measure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMapMeasureTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMapTests;
	using FAsk = TTuple<FName, FPersonalUIMapView, EPersonalUIMapShape>;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): measurements skipped."));
		return true;
	}
	const FString Directory = ACETestDatDirectory();
	const PersonalFarTerrainBake::FKey Key = PersonalFarTerrainBake::SourceKey(Directory);
	if (!TestTrue(TEXT("the DAT files are there"), Key.IsSet()))
	{
		return false;
	}
	const auto Note = [this](const FString& Line) { AddInfo(TEXT("MAP MEASURE | ") + Line); };
	const double MiB = 1048576.0;
	const FVector2D Town = PersonalUIMap::MapOf(Holtburg());

	// --- The far view ---
	{
		// From the disk cache (written by the first load on this PC): three runs, the middle one.
		TArray<double> Total, Making;
		int64 Bytes = 0;
		for (int32 Run = 0; Run < 3; ++Run)
		{
			FPersonalUIMapSource Source(TestEnvironment());
			const double Start = FPlatformTime::Seconds();
			Source.EnsureFar();
			double Last = 0.0;
			while (!Source.FarTexture() && FPlatformTime::Seconds() - Start < 120.0)
			{
				const double Before = FPlatformTime::Seconds();
				Source.Tick();
				Last = FPlatformTime::Seconds() - Before;
			}
			if (!TestNotNull(TEXT("the far view arrives"), Source.FarTexture()))
			{
				return false;
			}
			Total.Add(FPlatformTime::Seconds() - Start);
			Making.Add(Last);
			Bytes = Source.FarTexture()->CalcTextureMemorySizeEnum(TMC_AllMips);
		}
		Total.Sort();
		Making.Sort();
		Note(FString::Printf(TEXT("far view from the disk cache: %.0f ms to the texture, of it %.1f ms on the game thread (making the texture); the rest on a worker"), Total[1] * 1000.0, Making[1] * 1000.0));
		Note(FString::Printf(TEXT("far view memory: %.1f MiB in graphics memory (2048 x 2048 with mips), when the map holds its own; 0 more when the far terrain's is used"), Bytes / MiB));

		FPersonalUIMapSource::FEnvironment E = TestEnvironment();
		E.LoadBake = [](const FString& Dir)
		{
			return Async(EAsyncExecution::ThreadPool, [Dir]() -> PersonalFarTerrainBake::FBakePtr
			{
				auto Bake = MakeShared<FPersonalFarTerrainBake, ESPMode::ThreadSafe>();
				if (!PersonalFarTerrainBake::Build(Dir, *Bake))
				{
					return PersonalFarTerrainBake::FBakePtr();
				}
				Bake->BuildLevels();
				Bake->BuildColorPixels();
				return Bake;
			});
		};
		FPersonalUIMapSource Source(E);
		const double Start = FPlatformTime::Seconds();
		Source.EnsureFar();
		double LongestWaiting = 0.0;
		while (!Source.FarTexture() && FPlatformTime::Seconds() - Start < 120.0)
		{
			const double Before = FPlatformTime::Seconds();
			Source.Tick();
			if (!Source.FarTexture())
			{
				LongestWaiting = FMath::Max(LongestWaiting, FPlatformTime::Seconds() - Before);
				FPlatformProcess::Sleep(0.002f);
			}
		}
		TestNotNull(TEXT("the far view arrives from a build"), Source.FarTexture());
		Note(FString::Printf(TEXT("far view built from the DAT files (no cache): %.2f s to the texture, on a worker; the longest game-thread tick while waiting %.3f ms"),
			FPlatformTime::Seconds() - Start, LongestWaiting * 1000.0));
	}

	// --- Live tiles: time to a full view, from nothing and after a move of half the view ---
	const FPersonalUIMapView Disc = View(Town, PersonalUIMap::PixelsPerUnitFor(300.0, 340), 0.0, FIntPoint(340, 340));
	const FPersonalUIMapView Page = View(Town, PersonalUIMap::PixelsPerUnitFor(2000.0, 560), 0.0, FIntPoint(560, 560));
	struct FCase
	{
		const TCHAR* Name;
		FName ViewName;
		FPersonalUIMapView V;
		EPersonalUIMapShape Shape;
	};
	const FCase Cases[] = {{TEXT("340 px disc at 300 m across"), CompassView, Disc, EPersonalUIMapShape::Disc}, {TEXT("560 px square at 2 km across"), PageView, Page, EPersonalUIMapShape::Rectangle}};
	for (const FCase& Case : Cases)
	{
		// A new source: no tiles and a builder that has not opened the DAT files yet (as after the tiles were let go).
		FPersonalUIMapSource Source(TestEnvironment());
		Source.EnsureFar();
		TickUntil(Source, 120.0, [&] { return Source.FarTexture() != nullptr; });
		const FAsk Asks[] = {FAsk(Case.ViewName, Case.V, Case.Shape)};
		double Longest = 0.0, FirstTile = -1.0;
		const double Begin = FPlatformTime::Seconds();
		const double Cold = FillViews(Source, Asks, Longest, [&]
		{
			if (FirstTile < 0.0 && Source.Tiles() && Source.Tiles()->Num() > 0)
			{
				FirstTile = FPlatformTime::Seconds() - Begin;
			}
		});
		TestTrue(TEXT("the view fills"), Cold >= 0.0);
		const int32 ColdTiles = Source.Tiles() ? Source.Tiles()->Num() : 0;
		const int64 ColdBytes = Source.TileBytes();
		FPersonalUIMapView Moved = Case.V;
		PersonalUIMap::Pan(Moved, FVector2D(-0.5 * Case.V.Size.X, 0.0));
		TArray<const FACEWaypointTiles::FTile*> Before;
		for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Source.Tiles())
		{
			Before.Add(Tile.Get());
		}
		const FAsk MovedAsks[] = {FAsk(Case.ViewName, Moved, Case.Shape)};
		const double Warm = FillViews(Source, MovedAsks, Longest);
		int32 NewTiles = 0;
		for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Source.Tiles())
		{
			NewTiles += Before.Contains(Tile.Get()) ? 0 : 1;
		}
		const FIntPoint Detail = FACEWaypointTiles::Detail(Case.V.PixelsPerUnit);
		Note(FString::Printf(TEXT("%s (tiles of %d landblock(s), %d px): from nothing %.2f s for %d tiles, the first after %.2f s (the builder opens the DAT files), then %.0f ms each; %.1f MiB"),
			Case.Name, Detail.X, Detail.Y, Cold, ColdTiles, FirstTile, ColdTiles > 1 ? (Cold - FirstTile) * 1000.0 / (ColdTiles - 1) : 0.0, ColdBytes / MiB));
		Note(FString::Printf(TEXT("%s: after a move of half the view %.2f s for %d new tiles (%.0f ms each)"), Case.Name, Warm, NewTiles, NewTiles > 0 ? Warm * 1000.0 / NewTiles : 0.0));
	}

	// --- The whole world, 700 px: since map build 2 the far view alone (wider than the limit for live tiles) ---
	{
		const FBox2D World = PersonalUIMap::World();
		const FPersonalUIMapView Whole = View(World.GetCenter(), 700.0 / World.GetSize().X, 0.0, FIntPoint(700, 700));
		FPersonalUIMapSource Source(TestEnvironment());
		Source.EnsureFar();
		TickUntil(Source, 120.0, [&] { return Source.FarTexture() != nullptr; });
		const FAsk Asks[] = {FAsk(PageView, Whole, EPersonalUIMapShape::Rectangle)};
		double Longest = 0.0;
		const double Seconds = FillViews(Source, Asks, Longest, [] {}, 600.0);
		const FIntPoint Detail = FACEWaypointTiles::Detail(Whole.PixelsPerUnit);
		Note(FString::Printf(TEXT("the whole world on 700 px (%.2f px per map unit; tiles of %d landblocks, %d px): %s, %d tiles, %.1f MiB"), Whole.PixelsPerUnit, Detail.X, Detail.Y,
			Seconds >= 0.0 ? *FString::Printf(TEXT("full after %.1f s"), Seconds) : TEXT("not full after 600 s"), Source.Tiles() ? Source.Tiles()->Num() : 0, Source.TileBytes() / MiB));
		Note(FString::Printf(TEXT("the whole world on 700 px draws the far view alone: %s; the builder was asked %lld times"),
			Source.IsFarAlone(PageView) ? TEXT("yes") : TEXT("no"), Source.BuilderCalls()));
	}

	// --- Memory with one view full and with two; the paint function's time on the game thread ---
	{
		FPersonalUIMapSource Source(TestEnvironment());
		Source.EnsureFar();
		TickUntil(Source, 120.0, [&] { return Source.FarTexture() != nullptr; });
		const TSharedRef<SWindow> Window = StaticCastSharedRef<SWindow>(SNew(SVirtualWindow).Size(FVector2D(560.0, 560.0)));
		FPersonalUIMapPainter PagePainter, DiscPainter;
		FPersonalUIMapPaintArgs PageArgs, DiscArgs;
		PageArgs.View = Page;
		DiscArgs.View = Disc;
		DiscArgs.Shape = EPersonalUIMapShape::Disc;
		const FGeometry PageGeometry = FGeometry::MakeRoot(FVector2D(560.0, 560.0), FSlateLayoutTransform());
		const FGeometry DiscGeometry = FGeometry::MakeRoot(FVector2D(340.0, 340.0), FSlateLayoutTransform());
		const auto PaintOnce = [&Window, &Source](FPersonalUIMapPainter& Painter, const FPersonalUIMapPaintArgs& Args, const FGeometry& Geometry)
		{
			FSlateWindowElementList Elements(Window);
			const double Start = FPlatformTime::Seconds();
			Painter.Paint(Source, Args, Geometry, Elements, 0);
			return FPlatformTime::Seconds() - Start;
		};

		// The page fills: every frame in which a tile arrives is timed (the source's tick, which takes the tile from the builder and
		// makes its texture, and the paint that makes the geometry again).
		TArray<double> ArrivalTick, ArrivalPaint;
		const FAsk PageAsks[] = {FAsk(PageView, Page, EPersonalUIMapShape::Rectangle)};
		uint32 Version = Source.TilesVersion();
		const double FillStart = FPlatformTime::Seconds();
		do
		{
			Source.Ask(PageView, Page, EPersonalUIMapShape::Rectangle);
			const double Before = FPlatformTime::Seconds();
			Source.Tick();
			const double TickSeconds = FPlatformTime::Seconds() - Before;
			const int32 Builds = PagePainter.Builds();
			const double PaintSeconds = PaintOnce(PagePainter, PageArgs, PageGeometry);
			if (Source.TilesVersion() != Version && Source.Tiles() && Source.Tiles()->Num() > 0)
			{
				Version = Source.TilesVersion();
				ArrivalTick.Add(TickSeconds);
				ArrivalPaint.Add(PaintSeconds);
				TestTrue(TEXT("a tile's arrival makes the geometry again"), PagePainter.Builds() == Builds + 1);
			}
			FPlatformProcess::Sleep(0.001f);
		}
		while (Source.IsLoading(PageView) && FPlatformTime::Seconds() - FillStart < 120.0);
		const int64 OneView = Source.TileBytes();
		const int32 OneViewTiles = Source.Tiles() ? Source.Tiles()->Num() : 0;
		const auto Average = [](const TArray<double>& Values)
		{
			double Sum = 0.0;
			for (const double V : Values)
			{
				Sum += V;
			}
			return Values.Num() > 0 ? Sum / Values.Num() : 0.0;
		};
		Note(FString::Printf(TEXT("a frame in which a tile arrives (%d frames, 560 px square): the source's tick %.2f ms on average, %.2f ms at most (the builder makes the tile's texture); the paint function %.3f ms on average, %.3f ms at most"),
			ArrivalTick.Num(), Average(ArrivalTick) * 1000.0, FMath::Max(ArrivalTick) * 1000.0, Average(ArrivalPaint) * 1000.0, FMath::Max(ArrivalPaint) * 1000.0));

		// Both views full.
		const FAsk Both[] = {FAsk(PageView, Page, EPersonalUIMapShape::Rectangle), FAsk(CompassView, Disc, EPersonalUIMapShape::Disc)};
		double Longest = 0.0;
		TestTrue(TEXT("both views fill"), FillViews(Source, Both, Longest) >= 0.0);
		Note(FString::Printf(TEXT("tile memory: one view full (560 px square at 2 km) %d tiles, %.1f MiB; two views full (plus the 340 px disc at 300 m) %d tiles, %.1f MiB; Waypoint's limit is 64 tiles or 8 Mpx, about 43 MiB with mips, plus his blend cache of up to 16 MiB in main memory"),
			OneViewTiles, OneView / MiB, Source.Tiles()->Num(), Source.TileBytes() / MiB));

		// Frames without a change: the views ask, the source ticks, the paint function runs.
		PaintOnce(PagePainter, PageArgs, PageGeometry);
		PaintOnce(DiscPainter, DiscArgs, DiscGeometry);
		constexpr int32 Frames = 2000;
		const int64 Calls = Source.BuilderCalls();
		const int32 Builds = PagePainter.Builds() + DiscPainter.Builds();
		double AskTick = 0.0, PagePaint = 0.0, DiscPaint = 0.0;
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			const double Before = FPlatformTime::Seconds();
			Source.Ask(PageView, Page, EPersonalUIMapShape::Rectangle);
			Source.Ask(CompassView, Disc, EPersonalUIMapShape::Disc);
			Source.Tick();
			AskTick += FPlatformTime::Seconds() - Before;
			PagePaint += PaintOnce(PagePainter, PageArgs, PageGeometry);
			DiscPaint += PaintOnce(DiscPainter, DiscArgs, DiscGeometry);
		}
		TestEqual(TEXT("frames without a change ask the builder nothing"), Source.BuilderCalls(), Calls);
		TestEqual(TEXT("frames without a change make no geometry"), PagePainter.Builds() + DiscPainter.Builds(), Builds);
		int32 PageVertices = 0, DiscVertices = 0;
		for (const FPersonalUIMapPainter::FBatch& Batch : PagePainter.Batches())
		{
			PageVertices += Batch.Vertices.Num();
		}
		for (const FPersonalUIMapPainter::FBatch& Batch : DiscPainter.Batches())
		{
			DiscVertices += Batch.Vertices.Num();
		}
		Note(FString::Printf(TEXT("a frame without a change (average of %d, both views shown): both asks and the source's tick %.4f ms; the paint function %.4f ms for the 560 px square (%d draws, %d vertices) and %.4f ms for the 340 px disc (%d draws, %d vertices)"),
			Frames, AskTick * 1000.0 / Frames, PagePaint * 1000.0 / Frames, PagePainter.Batches().Num(), PageVertices, DiscPaint * 1000.0 / Frames, DiscPainter.Batches().Num(), DiscVertices));

		// A frame in which the view moves (the Compass following and turning with the character): the geometry is made again.
		double Moving = 0.0;
		for (int32 Frame = 0; Frame < 200; ++Frame)
		{
			DiscArgs.View.AngleDeg = Frame * 0.7;
			DiscArgs.View.Center = Town + FVector2D(Frame * 0.0002, 0.0);
			Moving += PaintOnce(DiscPainter, DiscArgs, DiscGeometry);
		}
		Note(FString::Printf(TEXT("a frame in which the view moves and turns (340 px disc, geometry made again): the paint function %.4f ms on average"), Moving * 1000.0 / 200));
	}

	// --- The dungeon's paint ---
	{
		FDatWorld W;
		FPersonalUIMapSource::FEnvironment E = TestEnvironment();
		E.Dat = [&W] { return W.Dat; };
		FPersonalUIMapSource Source(E);
		Source.AskDungeon(DungeonCell);
		int32 Ticks = 0, LongTicks = 0;
		const double Seconds = LoadDungeon(Source, Ticks, LongTicks);
		if (TestTrue(TEXT("the dungeon loads"), W.bOk && Seconds >= 0.0))
		{
			const TSharedRef<SWindow> Window = StaticCastSharedRef<SWindow>(SNew(SVirtualWindow).Size(FVector2D(340.0, 340.0)));
			const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(340.0, 340.0), FSlateLayoutTransform());
			FPersonalUIMapPainter Painter;
			FPersonalUIMapPaintArgs Args;
			Args.View = DungeonView(Source.Dungeon(), FIntPoint(340, 340), 0.0, 2.0);
			Args.Shape = EPersonalUIMapShape::Disc;
			Args.bDungeon = true;
			Args.bFillFloors = true;
			Args.FloorHeight = CommonFloor(Source.Dungeon());
			double Still = 0.0, Turning = 0.0;
			for (int32 Frame = 0; Frame < 400; ++Frame)
			{
				if (Frame >= 200)
				{
					Args.View.AngleDeg = Frame * 0.7;
				}
				FSlateWindowElementList Elements(Window);
				const double Start = FPlatformTime::Seconds();
				Painter.Paint(Source, Args, Geometry, Elements, 0);
				(Frame >= 200 ? Turning : Still) += FPlatformTime::Seconds() - Start;
			}
			int32 Vertices = 0;
			for (const FPersonalUIMapPainter::FBatch& Batch : Painter.Batches())
			{
				Vertices += Batch.Vertices.Num();
			}
			Note(FString::Printf(TEXT("dungeon 0143 (%u cells, %d outline pieces, %d floor triangles): loaded in %d ticks, the longest %.2f ms; the paint function for a 340 px disc with shaded floors %.4f ms on a frame without a change and %.4f ms on a frame in which it turns (%d vertices)"),
				Source.Dungeon().CellCount(), Source.Dungeon().Lines().Num(), Source.Dungeon().Fills().Num(), Ticks, Source.Dungeon().LongestTick() * 1000.0,
				Still * 1000.0 / 200, Turning * 1000.0 / 200, Vertices));
		}
	}
	return true;
}
#endif
