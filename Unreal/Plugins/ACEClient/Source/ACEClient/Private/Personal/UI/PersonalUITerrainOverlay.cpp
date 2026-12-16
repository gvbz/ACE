#include "Personal/UI/PersonalUITerrainOverlay.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIMapPerf.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Mods/ACEPluginTerrain.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"

namespace PersonalUITerrain
{
namespace
{
	const TCHAR* const Section = TEXT("Personal.UI");

	struct FOptionState
	{
		bool bLoaded[NumOptions] = {};
		bool bOn[NumOptions] = {};
		uint32 Revision = 0;
		double Limit = DefaultMapLimitMeters;
	};

	FOptionState& Options()
	{
		static FOptionState S;
		return S;
	}

	struct FDataState
	{
		FDataPtr Value;
		FDataPtr Test;
		bool bTest = false;
		TFuture<FDataPtr> Pending;
		bool bFailed = false;
		double NextTry = 0.0;
		uint32 Version = 0;
	};

	FDataState& DataState()
	{
		static FDataState S;
		return S;
	}

	void Log(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUITerrain: %s"), *Line);
	}

	/** Water: terrain types 16 to 20 (FACELandblockMeshBuilder's CalcCellWater). */
	bool IsWaterType(uint8 Type)
	{
		return Type >= 16 && Type <= 20;
	}

	const FVector3f RedColor(255.f, 52.f, 44.f);
	const FVector3f LineColor(48.f, 33.f, 16.f);
	constexpr float RedAlpha = .40f;
	constexpr float MinorAlpha = .55f, MajorAlpha = .80f;
	/** Half widths in texels: 1 px and 1.6 px lines. */
	constexpr float MinorHalf = .5f, MajorHalf = .8f;
}

// --- Options -------------------------------------------------------------------------------------------------------------------------

const TCHAR* OptionLabel(EOption Option)
{
	switch (Option)
	{
	case EOption::CompassRed: return TEXT("Compass Impassable Terrain");
	case EOption::CompassLines: return TEXT("Compass Contour Lines");
	case EOption::MapRed: return TEXT("Map Impassable Terrain");
	case EOption::MapLines: return TEXT("Map Contour Lines");
	default: return TEXT("");
	}
}

const TCHAR* OptionKey(EOption Option)
{
	switch (Option)
	{
	case EOption::CompassRed: return TEXT("CompassImpassableTerrain");
	case EOption::CompassLines: return TEXT("CompassContourLines");
	case EOption::MapRed: return TEXT("MapImpassableTerrain");
	case EOption::MapLines: return TEXT("MapContourLines");
	default: return TEXT("");
	}
}

bool DefaultOn(EOption Option)
{
	// Map Contour Lines on too: gvbz's default (2026-12-16).
	return Option == EOption::CompassRed || Option == EOption::CompassLines || (Option == EOption::MapLines && PersonalUIDefaultLayout::IsEnabled());
}

bool IsOn(EOption Option)
{
	FOptionState& S = Options();
	const int32 I = int32(Option);
	if (I < 0 || I >= NumOptions)
	{
		return false;
	}
	if (!S.bLoaded[I])
	{
		S.bLoaded[I] = true;
		S.bOn[I] = DefaultOn(Option);
		if (GConfig)
		{
			GConfig->GetBool(Section, OptionKey(Option), S.bOn[I], GGameUserSettingsIni);
		}
	}
	return S.bOn[I];
}

void SetOn(EOption Option, bool bOn, const TCHAR* Why)
{
	const int32 I = int32(Option);
	if (I < 0 || I >= NumOptions || IsOn(Option) == bOn)
	{
		return;
	}
	FOptionState& S = Options();
	S.bOn[I] = bOn;
	++S.Revision;
	if (GConfig)
	{
		GConfig->SetBool(Section, OptionKey(Option), bOn, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	PersonalUIInterfaceLook::BumpOptionsRevision();
	Log(FString::Printf(TEXT("%s %s (%s)"), OptionLabel(Option), bOn ? TEXT("on") : TEXT("off"), Why ? Why : TEXT("")));
}

int32 Defaults(const TCHAR* Why)
{
	int32 Changed = 0;
	for (int32 I = 0; I < NumOptions; ++I)
	{
		const EOption Option = EOption(I);
		if (IsOn(Option) != DefaultOn(Option))
		{
			SetOn(Option, DefaultOn(Option), Why);
			++Changed;
		}
	}
	return Changed;
}

uint32 OptionsRevision()
{
	return Options().Revision;
}

void ResetOptionsForTests()
{
	FOptionState& S = Options();
	for (int32 I = 0; I < NumOptions; ++I)
	{
		S.bLoaded[I] = false;
	}
	S.Limit = DefaultMapLimitMeters;
	++S.Revision;
}

double MapLimitMeters()
{
	return Options().Limit;
}

void SetMapLimitMeters(double Meters)
{
	if (FMath::IsFinite(Meters) && Meters > 0.0)
	{
		Options().Limit = Meters;
		++Options().Revision;
	}
}

double WidthMeters(const FPersonalUIMapView& View)
{
	return View.PixelsPerUnit > 0.0 ? double(View.Size.X) / (View.PixelsPerUnit * PersonalUIMap::UnitsPerMeter()) : 0.0;
}

double LongerMeters(const FPersonalUIMapView& View)
{
	return View.PixelsPerUnit > 0.0 ? double(FMath::Max(View.Size.X, View.Size.Y)) / (View.PixelsPerUnit * PersonalUIMap::UnitsPerMeter()) : 0.0;
}

bool MapShows(const FPersonalUIMapView& View, bool bIndoors)
{
	return !bIndoors && LongerMeters(View) <= MapLimitMeters();
}

// --- The rules -----------------------------------------------------------------------------------------------------------------------

int32 StepMeters(double MetersAcross)
{
	struct FStep
	{
		double Upto;
		int32 Step;
	};
	static constexpr FStep Steps[] = {{200.0, 5}, {500.0, 10}, {1000.0, 25}, {2000.0, 50}, {4000.0, 100}};
	for (const FStep& S : Steps)
	{
		if (MetersAcross <= S.Upto)
		{
			return S.Step;
		}
	}
	return 0;
}

bool IsTooSteep(const FVector& A, const FVector& B, const FVector& C)
{
	// As Thwargle's overlay reads a triangle (ACEPluginTerrain.cpp): the unit normal's Z, against his WalkableZ.
	const float NormalZ = float(FMath::Abs(FVector::CrossProduct(B - A, C - A).GetSafeNormal().Z));
	return NormalZ < ACEPluginTerrain::WalkableZ;
}

int32 HalfAt(int32 X, int32 Y, double FX, double FY)
{
	// FACELandblockMeshBuilder::BuildLandblock: split, the triangles (TL, LL, LR) and (TL, LR, TR) on the TL-LR diagonal; else (TR, LL, LR)
	// and (TR, TL, LL) on the LL-TR diagonal. Half 0 is the one with LL and LR.
	const bool bSplit = FACELandblockMeshBuilder::GetSplitDir((uint32(X / 8) << 24) | (uint32(Y / 8) << 16), X % 8, Y % 8);
	return bSplit ? (FX + FY < 1.0 ? 0 : 1) : (FX > FY ? 0 : 1);
}

int64 FData::Bytes() const
{
	return int64(sizeof(FData)) + HeightIndex.GetAllocatedSize() + Steep.GetAllocatedSize() + Sea.GetAllocatedSize();
}

void FData::FromCorners(TArray<uint8> InHeightIndex, const float (&InHeightTable)[256], TFunctionRef<uint8(int32 X, int32 Y)> TerrainType, FData& Out)
{
	Out.HeightIndex = MoveTemp(InHeightIndex);
	FMemory::Memcpy(Out.HeightTable, InHeightTable, sizeof(Out.HeightTable));
	// The cells' two bits, made in parallel into bytes and packed after.
	TArray<uint8> Bits;
	Bits.SetNumZeroed(Cells * Cells);
	const FData& D = Out;
	ParallelFor(Cells, [&D, &Bits](int32 X)
	{
		for (int32 Y = 0; Y < Cells; ++Y)
		{
			const double M = 24.0;
			const FVector LL(X * M, Y * M, D.Height(X, Y)), LR((X + 1) * M, Y * M, D.Height(X + 1, Y));
			const FVector TL(X * M, (Y + 1) * M, D.Height(X, Y + 1)), TR((X + 1) * M, (Y + 1) * M, D.Height(X + 1, Y + 1));
			const bool bSplit = FACELandblockMeshBuilder::GetSplitDir((uint32(X / 8) << 24) | (uint32(Y / 8) << 16), X % 8, Y % 8);
			const bool bLow = bSplit ? IsTooSteep(TL, LL, LR) : IsTooSteep(TR, LL, LR);
			const bool bHigh = bSplit ? IsTooSteep(TL, LR, TR) : IsTooSteep(TR, TL, LL);
			Bits[X * Cells + Y] = uint8((bLow ? 1 : 0) | (bHigh ? 2 : 0));
		}
	});
	Out.Steep.Init(false, Cells * Cells * 2);
	Out.SteepCount = 0;
	for (int32 I = 0; I < Bits.Num(); ++I)
	{
		if (Bits[I] & 1)
		{
			Out.Steep[I * 2] = true;
			++Out.SteepCount;
		}
		if (Bits[I] & 2)
		{
			Out.Steep[I * 2 + 1] = true;
			++Out.SteepCount;
		}
	}
	// Open sea: a landblock whose 9 by 9 corners are all water.
	Out.Sea.Init(false, Blocks * Blocks);
	Out.SeaCount = 0;
	for (int32 BX = 0; BX < Blocks; ++BX)
	{
		for (int32 BY = 0; BY < Blocks; ++BY)
		{
			bool bAll = true;
			for (int32 VX = 0; VX <= 8 && bAll; ++VX)
			{
				for (int32 VY = 0; VY <= 8 && bAll; ++VY)
				{
					bAll = IsWaterType(TerrainType(BX * 8 + VX, BY * 8 + VY));
				}
			}
			if (bAll)
			{
				Out.Sea[BX * Blocks + BY] = true;
				++Out.SeaCount;
			}
		}
	}
}

void FData::FromBake(const FPersonalFarTerrainBake& Bake, FData& Out)
{
	const TArray<uint8>& Raw = Bake.TerrainRaw;
	FromCorners(Bake.HeightIndex, Bake.HeightTable, [&Raw](int32 X, int32 Y) { return uint8((Raw[FMath::Clamp(X, 0, Dim - 1) * Dim + FMath::Clamp(Y, 0, Dim - 1)] >> 2) & 0x1F); }, Out);
}

FDataPtr Data()
{
	FDataState& S = DataState();
	if (S.bTest)
	{
		return S.Test;
	}
	if (S.Value.IsValid() || S.bFailed)
	{
		return S.Value;
	}
	if (S.Pending.IsValid())
	{
		if (!S.Pending.IsReady())
		{
			return nullptr;
		}
		S.Value = S.Pending.Get();
		S.Pending = TFuture<FDataPtr>();
		S.bFailed = !S.Value.IsValid();
		if (S.Value.IsValid())
		{
			++S.Version;
			Log(FString::Printf(TEXT("data kept: %.1f MB, %d of %d triangles too steep, %d landblocks of open sea"), double(S.Value->Bytes()) / (1024.0 * 1024.0),
				S.Value->SteepCount, FData::Cells * FData::Cells * 2, S.Value->SeaCount));
		}
		return S.Value;
	}
	// Not started: the DAT files must be open (asked at most once a second).
	const double Now = FPlatformTime::Seconds();
	if (Now < S.NextTry)
	{
		return nullptr;
	}
	S.NextTry = Now + 1.0;
	const FString Directory = FPersonalUIMapSource::DefaultEnvironment().DatDirectory();
	if (Directory.IsEmpty())
	{
		return nullptr;
	}
	S.Pending = Async(EAsyncExecution::ThreadPool, [Directory, Art = ACELegionsSky::ActiveEnvironment()]() -> FDataPtr
	{
		FPersonalFarTerrainBake Bake;
		if (!PersonalFarTerrainBake::LoadOrBuild(Directory, Bake, Art) || !Bake.IsValid())
		{
			return nullptr;
		}
		TSharedPtr<FData, ESPMode::ThreadSafe> Made = MakeShared<FData, ESPMode::ThreadSafe>();
		FData::FromBake(Bake, *Made);
		return Made;
	});
	return nullptr;
}

uint32 DataVersion()
{
	return DataState().Version;
}

void SetDataForTests(FDataPtr InData)
{
	FDataState& S = DataState();
	S.bTest = InData.IsValid();
	S.Test = InData;
	++S.Version;
}

void MakePixels(const FData& Data, const FLayerAsk& Ask, TArray<FColor>& Out)
{
	const int32 W = Ask.Texels.X, H = Ask.Texels.Y;
	Out.Reset();
	Out.SetNumZeroed(FMath::Max(0, W * H));
	if (W <= 0 || H <= 0 || !Data.IsValid() || !Ask.Box.bIsValid || (!Ask.bRed && !(Ask.bLines && Ask.Step > 0)))
	{
		return;
	}
	// Map units to cells: one cell is 24 m; the world's low corner is cell corner 0.
	const FVector2D WorldMin = PersonalUIMap::World().Min;
	const double CellsPerUnit = 1.0 / (PersonalUIMap::UnitsPerMeter() * 24.0);
	const FVector2D Size = Ask.Box.GetSize();
	const double TexelsPerMeter = double(W) / (Size.X / PersonalUIMap::UnitsPerMeter());
	const double Step = double(Ask.Step);
	const bool bLines = Ask.bLines && Ask.Step > 0;
	ParallelFor(H, [&](int32 Row)
	{
		for (int32 Col = 0; Col < W; ++Col)
		{
			FVector3f Sum(0.f);
			float SumA = 0.f;
			// Four samples a texel (the red's hard edges and the lines without stair steps).
			for (int32 S = 0; S < 4; ++S)
			{
				const double U = (double(Col) + (S & 1 ? .75 : .25)) / double(W), V = (double(Row) + (S & 2 ? .75 : .25)) / double(H);
				const double MapX = Ask.Box.Min.X + U * Size.X, MapY = Ask.Box.Max.Y - V * Size.Y;
				const double CX = (MapX - WorldMin.X) * CellsPerUnit, CY = (MapY - WorldMin.Y) * CellsPerUnit;
				if (CX < 0.0 || CY < 0.0 || CX >= double(FData::Cells) || CY >= double(FData::Cells))
				{
					continue;
				}
				const int32 X = FMath::FloorToInt32(CX), Y = FMath::FloorToInt32(CY);
				const double FX = CX - X, FY = CY - Y;
				const int32 Half = HalfAt(X, Y, FX, FY);
				float A = 0.f;
				FVector3f Rgb(0.f);
				if (Ask.bRed && (Data.IsSteep(X, Y, Half) || Data.IsSea(X / 8, Y / 8)))
				{
					A = RedAlpha;
					Rgb = RedColor * RedAlpha;
				}
				if (bLines)
				{
					const double H00 = Data.Height(X, Y), H10 = Data.Height(X + 1, Y), H01 = Data.Height(X, Y + 1), H11 = Data.Height(X + 1, Y + 1);
					const bool bSplit = FACELandblockMeshBuilder::GetSplitDir((uint32(X / 8) << 24) | (uint32(Y / 8) << 16), X % 8, Y % 8);
					double Height = 0.0, DX = 0.0, DY = 0.0;
					if (bSplit && Half == 0)
					{
						Height = H00 + FX * (H10 - H00) + FY * (H01 - H00);
						DX = H10 - H00;
						DY = H01 - H00;
					}
					else if (bSplit)
					{
						Height = H11 + (1.0 - FX) * (H01 - H11) + (1.0 - FY) * (H10 - H11);
						DX = H11 - H01;
						DY = H11 - H10;
					}
					else if (Half == 0)
					{
						Height = H00 + FX * (H10 - H00) + FY * (H11 - H10);
						DX = H10 - H00;
						DY = H11 - H10;
					}
					else
					{
						Height = H00 + FY * (H01 - H00) + FX * (H11 - H01);
						DX = H11 - H01;
						DY = H01 - H00;
					}
					// The slope per meter; the distance to the nearest line in texels from it (flat ground has none).
					const double Grad = FMath::Sqrt(DX * DX + DY * DY) / 24.0;
					if (Grad > 1e-4)
					{
						const double K = FMath::RoundToDouble(Height / Step);
						const double Away = FMath::Abs(Height / Step - K) * Step / Grad * TexelsPerMeter;
						const bool bMajor = FMath::Abs(int64(K)) % 5 == 0;
						const float L = FMath::Clamp(float((bMajor ? MajorHalf : MinorHalf) + .5 - Away), 0.f, 1.f) * (bMajor ? MajorAlpha : MinorAlpha);
						Rgb = Rgb * (1.f - L) + LineColor * L;
						A = A * (1.f - L) + L;
					}
				}
				Sum += Rgb;
				SumA += A;
			}
			if (SumA <= 0.f)
			{
				continue;
			}
			const FVector3f Straight = Sum / SumA;
			Out[Row * W + Col] = FColor(uint8(FMath::Clamp(FMath::RoundToInt32(Straight.X), 0, 255)), uint8(FMath::Clamp(FMath::RoundToInt32(Straight.Y), 0, 255)),
				uint8(FMath::Clamp(FMath::RoundToInt32(Straight.Z), 0, 255)), uint8(FMath::Clamp(FMath::RoundToInt32(SumA / 4.f * 255.f), 0, 255)));
		}
	});
}

namespace
{
	FAutoConsoleCommand TerrainCommand(TEXT("personal.UI.Terrain"),
		TEXT("Impassable terrain and contour lines: limit <metres> sets the Map page's limit for the session (not saved); limit alone prints it. describe."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("describe"));
			if (Verb == TEXT("limit"))
			{
				if (Args.Num() > 1)
				{
					const double Meters = FCString::Atod(*Args[1]);
					if (Meters > 0.0)
					{
						SetMapLimitMeters(Meters);
						Log(FString::Printf(TEXT("Map page limit %.0f m across (this session)"), MapLimitMeters()));
						return;
					}
				}
				Log(FString::Printf(TEXT("Map page limit %.0f m across"), MapLimitMeters()));
				return;
			}
			const FDataPtr D = Data();
			FString Opts;
			for (int32 I = 0; I < NumOptions; ++I)
			{
				Opts += FString::Printf(TEXT("%s%s %s"), I ? TEXT(", ") : TEXT(""), OptionLabel(EOption(I)), IsOn(EOption(I)) ? TEXT("on") : TEXT("off"));
			}
			Log(FString::Printf(TEXT("%s; data %s; Map page limit %.0f m"), *Opts,
				D.IsValid() ? *FString::Printf(TEXT("%.1f MB, %d triangles too steep, %d landblocks of open sea"), double(D->Bytes()) / (1024.0 * 1024.0), D->SteepCount, D->SeaCount) : TEXT("not there yet"),
				MapLimitMeters()));
			for (const FPersonalUITerrainLayer* Layer : FPersonalUITerrainLayer::Live())
			{
				Log(TEXT("layer ") + Layer->Describe());
			}
		}));
}
}

// --- A view's layer -----------------------------------------------------------------------------------------------------------------

namespace
{
	TArray<const FPersonalUITerrainLayer*>& LiveLayers()
	{
		static TArray<const FPersonalUITerrainLayer*> Layers;
		return Layers;
	}
}

FPersonalUITerrainLayer::~FPersonalUITerrainLayer()
{
	// A picture on its way keeps what it needs (the data and the ask); its result is dropped.
	LiveLayers().Remove(this);
}

TArray<const FPersonalUITerrainLayer*> FPersonalUITerrainLayer::Live()
{
	return LiveLayers();
}

FString FPersonalUITerrainLayer::Describe() const
{
	const TCHAR* Name = LastShape == EPersonalUIMapShape::Disc ? TEXT("Compass") : TEXT("Map page");
	if (!bShown || !Made.IsValid())
	{
		return FString::Printf(TEXT("%s: nothing drawn (%.0f m across; %d pictures made)"), Name, LastMeters, BuildCount);
	}
	return FString::Printf(TEXT("%s: drawn, %.0f m across, red %d, lines %d, step %d m, %d x %d texels over %.0f m, %d pictures made, the last in %.1f ms%s"), Name, LastMeters,
		MadeAsk.bRed ? 1 : 0, MadeAsk.bLines ? 1 : 0, MadeAsk.Step, MadeAsk.Texels.X, MadeAsk.Texels.Y, MadeAsk.Box.GetSize().X / PersonalUIMap::UnitsPerMeter(), BuildCount, LastMs,
		Pending.IsValid() ? TEXT(", one on its way") : TEXT(""));
}

void FPersonalUITerrainLayer::Ask(const FPersonalUIMapView& View, EPersonalUIMapShape Shape, bool bRed, bool bLines, double MetersAcross)
{
	using namespace PersonalUITerrain;
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::TerrainAsk);
	if (!bListed)
	{
		bListed = true;
		LiveLayers().Add(this);
	}
	LastShape = Shape;
	LastMeters = MetersAcross;
	TakeResult();
	const PersonalUITerrain::FDataPtr D = (bRed || bLines) && View.Size.X > 0 && View.Size.Y > 0 ? Data() : nullptr;
	if (!D.IsValid())
	{
		if (bShown)
		{
			bShown = false;
			++VersionValue;
		}
		return;
	}
	// The map source's box for this view (standards 5.17): only a tile crossing gives a new one.
	const FBox2D Visible = Shape == EPersonalUIMapShape::Disc ? PersonalUIMap::VisibleDiscBox(View) : PersonalUIMap::VisibleBox(View);
	FBox2D Box = FPersonalUIMapSource::SnapToTiles(Visible, View.PixelsPerUnit);
	if (Box == Visible)
	{
		// Under the builder's lowest scale the box is not snapped: a grid of half the view's size, with a margin of a quarter of it.
		const double G = FMath::Max(0.5 * FMath::Max(Visible.GetSize().X, Visible.GetSize().Y), 1e-6);
		const FVector2D Margin(0.5 * G, 0.5 * G);
		const FVector2D Min = Visible.Min - Margin, Max = Visible.Max + Margin;
		Box = FBox2D(FVector2D(FMath::FloorToDouble(Min.X / G) * G, FMath::FloorToDouble(Min.Y / G) * G), FVector2D(FMath::CeilToDouble(Max.X / G) * G, FMath::CeilToDouble(Max.Y / G) * G));
	}
	FLayerAsk Wanted;
	Wanted.Box = Box;
	Wanted.Texels = FIntPoint(FMath::Clamp(FMath::CeilToInt32(Box.GetSize().X * View.PixelsPerUnit), 1, MaxTexels),
		FMath::Clamp(FMath::CeilToInt32(Box.GetSize().Y * View.PixelsPerUnit), 1, MaxTexels));
	Wanted.bRed = bRed;
	Wanted.bLines = bLines;
	Wanted.Step = bLines ? StepMeters(MetersAcross) : 0;
	Wanted.DataVersion = DataVersion();
	WantedAsk = Wanted;
	if (Wanted != MadeAsk && !Pending.IsValid())
	{
		Start(Wanted);
	}
	const bool bNowShown = Made.IsValid();
	if (bNowShown != bShown)
	{
		bShown = bNowShown;
		++VersionValue;
	}
}

void FPersonalUITerrainLayer::Start(const PersonalUITerrain::FLayerAsk& Ask)
{
	const PersonalUITerrain::FDataPtr D = PersonalUITerrain::Data();
	if (!D.IsValid())
	{
		return;
	}
	PendingAsk = Ask;
	++BuildCount;
	PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::TerrainBuilds);
	Pending = Async(EAsyncExecution::ThreadPool, [D, Ask]() -> TSharedPtr<FResult, ESPMode::ThreadSafe>
	{
		TSharedPtr<FResult, ESPMode::ThreadSafe> Result = MakeShared<FResult, ESPMode::ThreadSafe>();
		const double Begin = FPlatformTime::Seconds();
		Result->Ask = Ask;
		PersonalUITerrain::MakePixels(*D, Ask, Result->Pixels);
		Result->Ms = (FPlatformTime::Seconds() - Begin) * 1000.0;
		return Result;
	});
}

void FPersonalUITerrainLayer::TakeResult()
{
	if (!Pending.IsValid() || !Pending.IsReady())
	{
		return;
	}
	const TSharedPtr<FResult, ESPMode::ThreadSafe> Result = Pending.Get();
	Pending = TFuture<TSharedPtr<FResult, ESPMode::ThreadSafe>>();
	if (!Result.IsValid())
	{
		return;
	}
	UTexture2D* Texture = FACEDatTextureResolver::CreateTransientRgbaUi(Result->Ask.Texels.X, Result->Ask.Texels.Y, Result->Pixels);
	if (!Texture)
	{
		return;
	}
	Made.Reset(Texture);
	BrushValue = FSlateBrush();
	BrushValue.SetResourceObject(Texture);
	BrushValue.ImageSize = FVector2D(Result->Ask.Texels);
	MadeAsk = Result->Ask;
	LastMs = Result->Ms;
	++VersionValue;
	UE_LOG(LogTemp, Log, TEXT("PersonalUITerrain: layer %d x %d texels (%.0f m across the box, %d m step, red %d, lines %d) made in %.1f ms"),
		MadeAsk.Texels.X, MadeAsk.Texels.Y, MadeAsk.Box.GetSize().X / PersonalUIMap::UnitsPerMeter(), MadeAsk.Step, MadeAsk.bRed ? 1 : 0, MadeAsk.bLines ? 1 : 0, LastMs);
	// The view changed again while it was made: the next one now.
	if (WantedAsk != MadeAsk && WantedAsk.Texels.X > 0)
	{
		Start(WantedAsk);
	}
}

void FPersonalUITerrainLayer::WaitForTests()
{
	if (Pending.IsValid())
	{
		Pending.Wait();
		TakeResult();
	}
	if (Pending.IsValid())
	{
		Pending.Wait();
		TakeResult();
	}
	const bool bNowShown = Made.IsValid() && (WantedAsk.bRed || WantedAsk.bLines);
	if (bNowShown != bShown)
	{
		bShown = bNowShown;
		++VersionValue;
	}
}

void FPersonalUITerrainLayer::Reset()
{
	Made.Reset();
	BrushValue = FSlateBrush();
	MadeAsk = PersonalUITerrain::FLayerAsk();
	WantedAsk = PersonalUITerrain::FLayerAsk();
	bShown = false;
	++VersionValue;
}
