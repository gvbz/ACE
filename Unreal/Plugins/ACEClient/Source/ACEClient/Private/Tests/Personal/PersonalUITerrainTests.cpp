// Impassable terrain and contour lines on the Compass and the Map page.
// - Rules: against Thwargle's own, for the landblocks around Holtburg and the steep coast at 14.0N 82.8W: every ground triangle of his
//   landblock meshes that his ACEPluginTerrain::Shade colors as too steep (Slopes on) is marked by the data, and no other; the open sea
//   agrees with his mesh builder's BlockWaterType. With the layer's build times at 1,000 m (Compass) and 4 km (Map page).
// - Contours: a known plane gives straight lines at the right heights (every fifth stronger); the step table at each boundary; the
//   too-steep and sea rules on made corners.
// - Layer: made again only when the snapped box, the options or the step change; a view that slides inside its box or turns starts
//   nothing. The painter draws it outdoors only.
// - Options and Defaults; the Config rows; the Map page's limit and its console verb.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITerrainTestData.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Mods/ACEPluginTerrain.h"
#include "Personal/UI/PersonalUIMapPaint.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUITerrainOverlay.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/OutputDeviceNull.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

namespace PersonalUITerrainTests
{
	using namespace PersonalUITerrain;

	/** A plane rising 2 m a cell to the east up to corner 255 (heights 0 to 510 m), grass everywhere. */
	FDataPtr Plane()
	{
		static FDataPtr Data;
		if (!Data.IsValid())
		{
			TArray<uint8> Index;
			Index.SetNumUninitialized(FData::Dim * FData::Dim);
			for (int32 X = 0; X < FData::Dim; ++X)
			{
				FMemory::Memset(Index.GetData() + X * FData::Dim, uint8(FMath::Min(X, 255)), FData::Dim);
			}
			float Table[256];
			for (int32 I = 0; I < 256; ++I)
			{
				Table[I] = 2.f * float(I);
			}
			TSharedPtr<FData, ESPMode::ThreadSafe> Made = MakeShared<FData, ESPMode::ThreadSafe>();
			FData::FromCorners(MoveTemp(Index), Table, [](int32, int32) { return uint8(0); }, *Made);
			Data = Made;
		}
		return Data;
	}

	/** The map point of a cell corner. */
	FVector2D MapOfCells(double X, double Y)
	{
		return PersonalUIMap::World().Min + FVector2D(X, Y) / 10.0;
	}

	FPersonalUIMapView ViewAt(FVector2D Center, double MetersAcross, FIntPoint Size, double AngleDeg = 0.0)
	{
		FPersonalUIMapView View;
		View.Center = Center;
		View.Size = Size;
		View.AngleDeg = AngleDeg;
		View.PixelsPerUnit = PersonalUIMap::PixelsPerUnitFor(MetersAcross, Size.X);
		return View;
	}

	/** The options' file for a test: a settings file in memory, the options read from it. */
	struct FOptionsFile
	{
		FString Previous;
		FConfigFile File;
		FOptionsFile()
		{
			Previous = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUITerrain.ini");
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			ResetOptionsForTests();
		}
		~FOptionsFile()
		{
			GGameUserSettingsIni = Previous;
			ResetOptionsForTests();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITerrainRulesTest, "ACE.Personal.UI.Terrain.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITerrainRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUITerrainTests;
	const FDataPtr D = PersonalUITerrainTestData::World();
	if (!TestTrue(TEXT("the world's terrain data from the far terrain bake"), D.IsValid() && D->IsValid()))
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("data kept: %.2f MB; %d of %d triangles too steep, %d landblocks of open sea"), double(D->Bytes()) / (1024.0 * 1024.0), D->SteepCount,
		FData::Cells * FData::Cells * 2, D->SeaCount));
	TestTrue(TEXT("the data is about 5 MB (heights and bits, not the bake)"), D->Bytes() < 6 * 1024 * 1024);

	// Thwargle's landblock meshes, as the loaded terrain is built.
	const FString DatDir = ACETestDatDirectory();
	FACEDatDatabase Portal, Cell, HighRes;
	if (!TestTrue(TEXT("the DAT files open"), Portal.Open(DatDir / TEXT("client_portal.dat")) && Cell.Open(DatDir / TEXT("client_cell_1.dat")) && HighRes.Open(DatDir / TEXT("client_highres.dat"))))
	{
		return false;
	}
	FACEDatTextureResolver Textures(&Portal, &HighRes);
	FACELandblockMeshBuilder Builder(&Portal, &Cell, &Textures);
	FACEPluginTerrain Slopes;
	Slopes.Slopes = true;
	Slopes.Water = false;
	struct FPlace
	{
		const TCHAR* Name;
		double North, East;
	};
	const FPlace Places[] = {{TEXT("Holtburg"), PersonalUITerrainTestData::HoltburgNorth, PersonalUITerrainTestData::HoltburgEast},
		{TEXT("the coast at 14.0N 82.8W"), PersonalUITerrainTestData::CoastNorth, PersonalUITerrainTestData::CoastEast}};
	int32 AllCompared = 0, AllSteep = 0, AllBlocks = 0;
	for (const FPlace& Place : Places)
	{
		const FVector2D C = PersonalUITerrainTestData::Cells(Place.North, Place.East);
		const int32 BX0 = FMath::FloorToInt32(C.X / 8.0), BY0 = FMath::FloorToInt32(C.Y / 8.0);
		int32 Compared = 0, His = 0, Ours = 0, Differ = 0, Blocks = 0, Sea = 0, SeaDiffer = 0;
		TSet<int64> Seen;
		for (int32 BX = BX0 - 2; BX <= BX0 + 2; ++BX)
		{
			for (int32 BY = BY0 - 2; BY <= BY0 + 2; ++BY)
			{
				FACEBuiltLandblockMesh Mesh;
				if (!TestTrue(FString::Printf(TEXT("%s: his landblock %02X%02X builds"), Place.Name, BX, BY), Builder.BuildLandblock((uint32(BX) << 24) | (uint32(BY) << 16), 100, Mesh)))
				{
					continue;
				}
				// The open sea: the 5 by 5 landblocks around the place.
				++Blocks;
				const bool bHisSea = Mesh.BlockWaterType == 2;
				Sea += bHisSea ? 1 : 0;
				if (bHisSea != D->IsSea(BX, BY))
				{
					++SeaDiffer;
					AddError(FString::Printf(TEXT("%s: landblock %02X%02X: his BlockWaterType %d, the data's open sea %d"), Place.Name, BX, BY, Mesh.BlockWaterType, D->IsSea(BX, BY) ? 1 : 0));
				}
				// The slopes: the 3 by 3 landblocks his overlay reads.
				if (FMath::Abs(BX - BX0) > 1 || FMath::Abs(BY - BY0) > 1)
				{
					continue;
				}
				for (const FACEBuiltLandblockSection& Section : Mesh.Sections)
				{
					for (int32 T = 0; T + 2 < Section.Triangles.Num(); T += 3)
					{
						const FVector A = Section.Vertices[Section.Triangles[T]], B = Section.Vertices[Section.Triangles[T + 1]], V = Section.Vertices[Section.Triangles[T + 2]];
						const FVector Center = (A + B + V) / 3.0;
						// His local axes: X west in centimeters, Y north.
						const double East = -Center.X / 100.0 / 24.0, North = Center.Y / 100.0 / 24.0;
						const int32 CX = FMath::Clamp(FMath::FloorToInt32(East), 0, 7), CY = FMath::Clamp(FMath::FloorToInt32(North), 0, 7);
						const int32 X = BX * 8 + CX, Y = BY * 8 + CY;
						const int32 Half = HalfAt(X, Y, East - CX, North - CY);
						if (Seen.Contains((int64(X) * FData::Cells + Y) * 2 + Half))
						{
							continue;
						}
						Seen.Add((int64(X) * FData::Cells + Y) * 2 + Half);
						// His overlay's own reading of the triangle (ACEPluginTerrain.cpp).
						const float Nz = float(FMath::Abs(FVector::CrossProduct(B - A, V - A).GetSafeNormal().Z));
						const float Depth = FACELandblockMeshBuilder::GetWaterDepthAc(Mesh, -Center.X / 100.0, Center.Y / 100.0);
						const bool bHis = ACEPluginTerrain::Shade(Nz, Depth, Mesh.BlockWaterType, Slopes).A > .001f;
						const bool bOurs = D->IsSteep(X, Y, Half);
						++Compared;
						His += bHis ? 1 : 0;
						Ours += bOurs ? 1 : 0;
						if (bHis != bOurs)
						{
							++Differ;
							if (Differ <= 5)
							{
								AddError(FString::Printf(TEXT("%s: cell %d, %d half %d: his Shade %s (normal Z %.4f), the data %s"), Place.Name, X, Y, Half, bHis ? TEXT("too steep") : TEXT("clear"), Nz,
									bOurs ? TEXT("too steep") : TEXT("clear")));
							}
						}
					}
				}
			}
		}
		TestEqual(FString::Printf(TEXT("%s: every ground triangle of the 3 by 3 landblocks compared"), Place.Name), Compared, 9 * 128);
		TestEqual(FString::Printf(TEXT("%s: the triangles his Shade colors as too steep and the data's agree"), Place.Name), Differ, 0);
		TestEqual(FString::Printf(TEXT("%s: the open sea agrees with his BlockWaterType"), Place.Name), SeaDiffer, 0);
		AddInfo(FString::Printf(TEXT("%s: %d triangles compared, %d too steep by his Shade, %d by the data, %d differ; %d landblocks compared for the sea, %d open sea, %d differ"),
			Place.Name, Compared, His, Ours, Differ, Blocks, Sea, SeaDiffer));
		AllCompared += Compared;
		AllSteep += His;
		AllBlocks += Blocks;
	}
	TestTrue(TEXT("the coast has too-steep triangles to compare"), AllSteep > 0);
	// The open sea itself: the landblocks of open sea in the data within 10 landblocks of the coast, and as many of their neighbors that
	// are not, against his BlockWaterType.
	{
		const FVector2D C = PersonalUITerrainTestData::Cells(PersonalUITerrainTestData::CoastNorth, PersonalUITerrainTestData::CoastEast);
		const int32 BX0 = FMath::FloorToInt32(C.X / 8.0), BY0 = FMath::FloorToInt32(C.Y / 8.0);
		int32 SeaBlocks = 0, LandBlocks = 0, SeaDiffer = 0;
		for (int32 BX = BX0 - 10; BX <= BX0 + 10; ++BX)
		{
			for (int32 BY = BY0 - 10; BY <= BY0 + 10; ++BY)
			{
				const bool bOurs = D->IsSea(BX, BY);
				if ((bOurs ? SeaBlocks : LandBlocks) >= 40)
				{
					continue;
				}
				FACEBuiltLandblockMesh Mesh;
				if (!Builder.BuildLandblock((uint32(BX) << 24) | (uint32(BY) << 16), 100, Mesh))
				{
					continue;
				}
				(bOurs ? SeaBlocks : LandBlocks) += 1;
				if (bOurs != (Mesh.BlockWaterType == 2))
				{
					++SeaDiffer;
					AddError(FString::Printf(TEXT("landblock %02X%02X: his BlockWaterType %d, the data's open sea %d"), BX, BY, Mesh.BlockWaterType, bOurs ? 1 : 0));
				}
			}
		}
		TestTrue(FString::Printf(TEXT("near the coast: %d landblocks of open sea and %d others compared, %d differ"), SeaBlocks, LandBlocks, SeaDiffer), SeaBlocks > 0 && SeaDiffer == 0);
		AddInfo(FString::Printf(TEXT("open sea near the coast: %d landblocks of open sea and %d others compared with his BlockWaterType, %d differ"), SeaBlocks, LandBlocks, SeaDiffer));
		AllBlocks += SeaBlocks + LandBlocks;
	}
	AddInfo(FString::Printf(TEXT("in all: %d triangles and %d landblocks compared"), AllCompared, AllBlocks));

	// The layer's build time on the worker: the Compass at 1,000 m across (the coast, 340 px), the Map page at 4 km (Holtburg, 500 by 538 px).
	SetDataForTests(D);
	ON_SCOPE_EXIT
	{
		SetDataForTests(nullptr);
	};
	{
		FPersonalUITerrainLayer Compass;
		Compass.Ask(ViewAt(FVector2D(PersonalUITerrainTestData::CoastEast, PersonalUITerrainTestData::CoastNorth), 1000.0, FIntPoint(340, 340)), EPersonalUIMapShape::Disc, true, true, 1000.0);
		Compass.WaitForTests();
		FPersonalUITerrainLayer Map;
		Map.Ask(ViewAt(FVector2D(PersonalUITerrainTestData::HoltburgEast, PersonalUITerrainTestData::HoltburgNorth), 4000.0, FIntPoint(500, 538)), EPersonalUIMapShape::Rectangle, true, true, 4000.0);
		Map.WaitForTests();
		TestTrue(TEXT("both layers are made"), Compass.Texture() != nullptr && Map.Texture() != nullptr);
		AddInfo(FString::Printf(TEXT("build times on the worker: the Compass at 1,000 m %d x %d texels in %.1f ms (step %d m); the Map page at 4 km %d x %d texels in %.1f ms (step %d m)"),
			Compass.MadeFor().Texels.X, Compass.MadeFor().Texels.Y, Compass.LastBuildMs(), Compass.MadeFor().Step, Map.MadeFor().Texels.X, Map.MadeFor().Texels.Y, Map.LastBuildMs(), Map.MadeFor().Step));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITerrainContoursTest, "ACE.Personal.UI.Terrain.Contours",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITerrainContoursTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUITerrainTests;
	// The step table at each boundary.
	const TPair<double, int32> Table[] = {{100.0, 5}, {200.0, 5}, {200.5, 10}, {500.0, 10}, {500.5, 25}, {1000.0, 25}, {1000.5, 50}, {2000.0, 50}, {2000.5, 100}, {4000.0, 100}, {4000.5, 0}};
	for (const TPair<double, int32>& Row : Table)
	{
		TestEqual(FString::Printf(TEXT("the step at %.1f m across"), Row.Key), StepMeters(Row.Key), Row.Value);
	}

	// A known plane: 2 m a cell to the east, so 1 m of height every 12 m. A box from cell 40 to 60 both ways, 480 texels across: one
	// texel a meter. With 5 m steps a line every 60 m, at 960 + 60 k m from the world's west edge; every fifth (100 m) stronger.
	const FDataPtr P = Plane();
	TestEqual(TEXT("the plane: nothing too steep"), P->SteepCount, 0);
	FLayerAsk Ask;
	Ask.Box = FBox2D(MapOfCells(40.0, 40.0), MapOfCells(60.0, 60.0));
	Ask.Texels = FIntPoint(480, 480);
	Ask.bLines = true;
	Ask.Step = 5;
	TArray<FColor> Pixels;
	MakePixels(*P, Ask, Pixels);
	const auto Alpha = [&](int32 Col, int32 Row) { return int32(Pixels[Row * 480 + Col].A); };
	bool bStraight = true;
	for (int32 Row = 1; Row < 480 && bStraight; ++Row)
	{
		for (int32 Col = 0; Col < 480; ++Col)
		{
			bStraight &= Pixels[Row * 480 + Col] == Pixels[Col];
		}
	}
	TestTrue(TEXT("the lines are straight: every row the same"), bStraight);
	int32 Lines = 0;
	for (int32 K = 17; K <= 23; ++K)
	{
		const int32 At = 60 * K - 960;
		const bool bMajor = K % 5 == 0;
		// The line lies on the border of two texels: their alpha together is the line's (1 px at 55%: 140; 1.6 px at 80%: 326).
		const int32 Peak = Alpha(At - 1, 0) + Alpha(At, 0);
		const bool bLine = FMath::Abs(Peak - (bMajor ? 326 : 140)) <= 25 && Alpha(At - 5, 0) == 0 && Alpha(At + 5, 0) == 0;
		TestTrue(FString::Printf(TEXT("a %s line at %d m height, at texel %d (alpha %d)"), bMajor ? TEXT("strong") : TEXT("thin"), 5 * K, At, Peak), bLine);
		Lines += bLine ? 1 : 0;
	}
	TestTrue(TEXT("the strong line (100 m) is stronger than a thin one"), FMath::Max(Alpha(60 * 20 - 961, 0), Alpha(60 * 20 - 960, 0)) > FMath::Max(Alpha(60 * 19 - 961, 0), Alpha(60 * 19 - 960, 0)));
	{
		const int32 Col = Alpha(60 * 19 - 961, 0) >= Alpha(60 * 19 - 960, 0) ? 60 * 19 - 961 : 60 * 19 - 960;
		TestEqual(TEXT("the line color (#302110)"), FColor(Pixels[Col].R, Pixels[Col].G, Pixels[Col].B), FColor(48, 33, 16));
	}
	int32 Red = 0;
	for (const FColor& C : Pixels)
	{
		Red += C.R > 200 ? 1 : 0;
	}
	TestEqual(TEXT("no red on the plane"), Red, 0);
	// Red off, lines off: nothing.
	Ask.bLines = false;
	MakePixels(*P, Ask, Pixels);
	TestTrue(TEXT("both off: an empty picture"), !Pixels.ContainsByPredicate([](const FColor& C) { return C.A != 0; }));

	// The too-steep rule on made corners: 30 m a cell (normal Z 0.62) is too steep, 20 m a cell (0.77) is not; and the open sea.
	for (const float Rise : {30.f, 20.f})
	{
		TArray<uint8> Index;
		Index.SetNumUninitialized(FData::Dim * FData::Dim);
		for (int32 X = 0; X < FData::Dim; ++X)
		{
			FMemory::Memset(Index.GetData() + X * FData::Dim, uint8(FMath::Min(X, 20)), FData::Dim);
		}
		float Heights[256];
		for (int32 I = 0; I < 256; ++I)
		{
			Heights[I] = Rise * float(I);
		}
		FData Made;
		FData::FromCorners(MoveTemp(Index), Heights, [](int32 X, int32 Y) { return uint8(X < 16 && Y < 16 ? 17 : 0); }, Made);
		TestEqual(FString::Printf(TEXT("a rise of %.0f m a cell: both triangles of cell 5, 5 %s"), Rise, Rise > 25.f ? TEXT("too steep") : TEXT("clear")),
			Made.IsSteep(5, 5, 0) && Made.IsSteep(5, 5, 1), Rise > 25.f);
		TestFalse(TEXT("flat ground past the rise is clear"), Made.IsSteep(30, 5, 0) || Made.IsSteep(30, 5, 1));
		TestTrue(TEXT("open sea: only the landblock whose 81 corners are all water"), Made.SeaCount == 1 && Made.IsSea(0, 0) && !Made.IsSea(1, 0) && !Made.IsSea(0, 1));
		// Red over a too-steep triangle and the open sea, #FF342C at 40%.
		FLayerAsk RedAsk;
		RedAsk.Box = FBox2D(MapOfCells(4.0, 20.0), MapOfCells(6.0, 22.0));
		RedAsk.Texels = FIntPoint(48, 48);
		RedAsk.bRed = true;
		TArray<FColor> RedPixels;
		MakePixels(Made, RedAsk, RedPixels);
		TestEqual(FString::Printf(TEXT("a rise of %.0f m a cell: the red over it"), Rise), RedPixels[24 * 48 + 24], Rise > 25.f ? FColor(255, 52, 44, 102) : FColor(0, 0, 0, 0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITerrainLayerTest, "ACE.Personal.UI.Terrain.Layer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITerrainLayerTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUITerrainTests;
	SetDataForTests(Plane());
	ON_SCOPE_EXIT
	{
		SetDataForTests(nullptr);
	};
	FPersonalUITerrainLayer Layer;
	const FVector2D Start = MapOfCells(120.0, 120.0);
	FPersonalUIMapView View = ViewAt(Start, 400.0, FIntPoint(340, 340));
	Layer.Ask(View, EPersonalUIMapShape::Disc, true, true, 400.0);
	TestTrue(TEXT("the first ask starts one picture"), Layer.Builds() == 1 && Layer.IsBuilding());
	Layer.WaitForTests();
	TestTrue(TEXT("and it is there"), Layer.Texture() != nullptr && !Layer.IsBuilding());
	TestEqual(TEXT("10 m lines at 400 m across"), Layer.MadeFor().Step, 10);
	const FBox2D Box = Layer.Box();
	TestTrue(TEXT("its box holds the disc"), Box.IsInside(PersonalUIMap::VisibleDiscBox(View).Min) && Box.IsInside(PersonalUIMap::VisibleDiscBox(View).Max));
	TestTrue(FString::Printf(TEXT("one texel a view pixel or finer (%d texels for %.1f px)"), Layer.MadeFor().Texels.X, Box.GetSize().X * View.PixelsPerUnit),
		Layer.MadeFor().Texels.X >= FMath::FloorToInt32(Box.GetSize().X * View.PixelsPerUnit));
	const uint32 Version = Layer.Version();
	// Sliding a little and turning: nothing is started, nothing changes.
	for (int32 I = 1; I <= 20; ++I)
	{
		View.Center = Start + FVector2D(0.5 * I, 0.25 * I) * PersonalUIMap::UnitsPerMeter();
		View.AngleDeg = 9.0 * I;
		Layer.Ask(View, EPersonalUIMapShape::Disc, true, true, 400.0);
	}
	TestTrue(TEXT("a view that slides inside its box and turns starts nothing"), Layer.Builds() == 1 && !Layer.IsBuilding() && Layer.Version() == Version);
	// Sliding on: a new picture only when the snapped box changes (a tile crossing).
	int32 Crossings = 0, Wrong = 0;
	FBox2D Last = Box;
	for (int32 I = 1; I <= 200; ++I)
	{
		View.Center = Start + FVector2D(10.0 * I, 0.0) * PersonalUIMap::UnitsPerMeter();
		const int32 Before = Layer.Builds();
		Layer.Ask(View, EPersonalUIMapShape::Disc, true, true, 400.0);
		Layer.WaitForTests();
		const FBox2D Now = FPersonalUIMapSource::SnapToTiles(PersonalUIMap::VisibleDiscBox(View), View.PixelsPerUnit);
		const bool bCrossed = !(Now == Last);
		Crossings += bCrossed ? 1 : 0;
		Wrong += (Layer.Builds() - Before == (bCrossed ? 1 : 0)) ? 0 : 1;
		Last = Now;
	}
	TestTrue(FString::Printf(TEXT("2 km slid in 10 m steps: %d tile crossings, each one picture, none between"), Crossings), Crossings > 0 && Wrong == 0);
	// An option change, a step change: a new picture each.
	int32 Builds = Layer.Builds();
	Layer.Ask(View, EPersonalUIMapShape::Disc, true, false, 400.0);
	Layer.WaitForTests();
	TestTrue(TEXT("lines off: a new picture, without lines"), Layer.Builds() == Builds + 1 && !Layer.MadeFor().bLines && Layer.MadeFor().bRed);
	Builds = Layer.Builds();
	Layer.Ask(View, EPersonalUIMapShape::Disc, true, true, 400.0);
	Layer.WaitForTests();
	View.PixelsPerUnit = PersonalUIMap::PixelsPerUnitFor(600.0, 340);
	Layer.Ask(View, EPersonalUIMapShape::Disc, true, true, 600.0);
	Layer.WaitForTests();
	TestTrue(TEXT("zoomed to 600 m: 25 m lines"), Layer.Builds() == Builds + 2 && Layer.MadeFor().Step == 25);
	// Both off: nothing drawn.
	Layer.Ask(View, EPersonalUIMapShape::Disc, false, false, 600.0);
	TestTrue(TEXT("both options off: no picture drawn"), Layer.Texture() == nullptr);

	// The painter: the picture over the map outdoors, one more batch; indoors none.
	Layer.Ask(View, EPersonalUIMapShape::Disc, true, true, 600.0);
	Layer.WaitForTests();
	FPersonalUIMapSource::FEnvironment Env;
	Env.DatDirectory = [] { return FString(); };
	Env.FarTerrainTexture = []() -> UTexture2D* { return nullptr; };
	Env.Dat = []() -> UACEDatSubsystem* { return nullptr; };
	Env.LoadBake = [](const FString&) { return MakeFulfilledPromise<PersonalFarTerrainBake::FBakePtr>(nullptr).GetFuture(); };
	Env.Now = [] { return 0.0; };
	FPersonalUIMapSource Source(Env);
	FPersonalUIMapPainter Painter;
	Painter.SetKeepWhileSliding(true);
	FPersonalUIMapPaintArgs Args;
	Args.View = View;
	Args.Shape = EPersonalUIMapShape::Disc;
	Args.Terrain = &Layer;
	const auto TerrainBatches = [&Painter]
	{
		int32 N = 0;
		for (const FPersonalUIMapPainter::FBatch& B : Painter.Batches())
		{
			N += B.Kind == FPersonalUIMapPainter::EBatch::Terrain && B.Vertices.Num() > 0 ? 1 : 0;
		}
		return N;
	};
	Painter.Build(Source, Args, FSlateRenderTransform(), 1.f);
	TestEqual(TEXT("outdoors: the terrain picture is drawn over the map"), TerrainBatches(), 1);
	TestTrue(TEXT("and it is the last of the map's pictures (under the marks the view draws after)"), Painter.Batches().Last().Kind == FPersonalUIMapPainter::EBatch::Terrain);
	const int32 PainterBuilds = Painter.Builds();
	Args.View.Center += FVector2D(3.0, 2.0) * PersonalUIMap::UnitsPerMeter();
	Args.View.AngleDeg += 20.0;
	Painter.Build(Source, Args, FSlateRenderTransform(), 1.f);
	TestEqual(TEXT("sliding and turning: the painter keeps its geometry"), Painter.Builds(), PainterBuilds);
	Args.bDungeon = true;
	Painter.Build(Source, Args, FSlateRenderTransform(), 1.f);
	TestEqual(TEXT("indoors: no terrain picture"), TerrainBatches(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITerrainOptionsTest, "ACE.Personal.UI.Terrain.Options",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITerrainOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUITerrainTests;
	FOptionsFile File;
	const TCHAR* const Labels[] = {TEXT("Compass Impassable Terrain"), TEXT("Compass Contour Lines"), TEXT("Map Impassable Terrain"), TEXT("Map Contour Lines")};
	for (int32 I = 0; I < NumOptions; ++I)
	{
		const EOption Option = EOption(I);
		TestEqual(FString::Printf(TEXT("the label of option %d"), I), FString(OptionLabel(Option)), FString(Labels[I]));
		TestEqual(FString::Printf(TEXT("%s at first"), Labels[I]), IsOn(Option), I < 2);
	}
	// Each acts at once and is kept per computer in [Personal.UI].
	SetOn(EOption::MapRed, true, TEXT("test"));
	SetOn(EOption::CompassLines, false, TEXT("test"));
	bool bKept = false;
	TestTrue(TEXT("kept: Map Impassable Terrain on"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("MapImpassableTerrain"), bKept, GGameUserSettingsIni) && bKept);
	TestTrue(TEXT("kept: Compass Contour Lines off"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("CompassContourLines"), bKept, GGameUserSettingsIni) && !bKept);
	ResetOptionsForTests();
	TestTrue(TEXT("read again after a start"), IsOn(EOption::MapRed) && !IsOn(EOption::CompassLines));
	// Config's Defaults leaves them (they are on Game Play, which has no Defaults); their own Defaults sets them as at first.
	PersonalUIScale::SetTestStep(100);
	PersonalUISettingsConfig::FEnv Env;
	PersonalUISettingsConfig::SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		PersonalUISettingsConfig::SetEnvForTests(nullptr);
		PersonalUIScale::SetTestStep(0);
	};
	PersonalUISettingsConfig::Defaults(TEXT("test"));
	TestTrue(TEXT("Config's Defaults: the options as they were"), IsOn(EOption::MapRed) && !IsOn(EOption::CompassLines));
	PersonalUITerrain::Defaults(TEXT("test"));
	TestTrue(TEXT("Defaults: Compass on, Map page off"), IsOn(EOption::CompassRed) && IsOn(EOption::CompassLines) && !IsOn(EOption::MapRed) && !IsOn(EOption::MapLines));
	// The four rows on Game Play, after Rotate Compass with Character, in this order.
	const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::GamePlay);
	const TArray<FString>& Keys = Page->GetCheckKeys();
	const int32 Rotate = Keys.IndexOfByKey(FString(TEXT("Rotate Compass with Character")));
	bool bOrder = Keys.IsValidIndex(Rotate + 4);
	for (int32 I = 0; I < 4 && bOrder; ++I)
	{
		bOrder = Keys[Rotate + 1 + I] == Labels[I];
	}
	TestTrue(TEXT("Game Play: the four rows after Rotate Compass with Character"), bOrder);
	const TSharedPtr<SPersonalUICheck> Map = Page->GetCheck(TEXT("Map Impassable Terrain"));
	TestTrue(TEXT("Game Play: the rows show the options"), Page->GetCheck(TEXT("Compass Impassable Terrain")) && Page->GetCheck(TEXT("Compass Impassable Terrain"))->IsChecked() && Map && !Map->IsChecked());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUITerrainMapLimitTest, "ACE.Personal.UI.Terrain.MapLimit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUITerrainMapLimitTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUITerrainTests;
	FOptionsFile File;
	const FVector2D Here(PersonalUITerrainTestData::HoltburgEast, PersonalUITerrainTestData::HoltburgNorth);
	TestEqual(TEXT("the limit starts at 4,000 m"), MapLimitMeters(), 4000.0);
	TestTrue(TEXT("a 3 km view shows the layers"), MapShows(ViewAt(Here, 3000.0, FIntPoint(500, 538)), false));
	TestFalse(TEXT("indoors nothing"), MapShows(ViewAt(Here, 3000.0, FIntPoint(500, 538)), true));
	TestFalse(TEXT("a view wider than 4 km on its longer side shows none"), MapShows(ViewAt(Here, 3900.0, FIntPoint(500, 538)), false));
	FOutputDeviceNull Null;
	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.UI.Terrain limit 2500"), Null, nullptr);
	TestEqual(TEXT("personal.UI.Terrain limit 2500 sets it for the session"), MapLimitMeters(), 2500.0);
	TestFalse(TEXT("then a 3 km view shows none"), MapShows(ViewAt(Here, 3000.0, FIntPoint(500, 538)), false));
	TestTrue(TEXT("and a 2 km view does"), MapShows(ViewAt(Here, 2000.0, FIntPoint(500, 538)), false));
	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.UI.Terrain limit"), Null, nullptr);
	TestEqual(TEXT("limit alone changes nothing"), MapLimitMeters(), 2500.0);
	bool bSaved = false;
	TestFalse(TEXT("not saved"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("MapTerrainLimit"), bSaved, GGameUserSettingsIni));
	return true;
}
#endif
