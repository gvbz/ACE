#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Containers/BitArray.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Personal/UI/PersonalUIMapView.h"

class UTexture2D;
struct FPersonalFarTerrainBake;
enum class EPersonalUIMapShape : uint8;

/**
 * Plan 47 (2026-12-10): impassable terrain and contour lines on the Compass and the Map page.
 *
 * - The data: kept from the far terrain bake once it is loaded (its own load on a worker, from the bake's disk cache or a build; the
 *   map source's bake and its letting go are not touched): each corner's height index and the height table, a bit per ground
 *   triangle (too steep: its normal's Z below Thwargle's ACEPluginTerrain::WalkableZ, the triangles split as his
 *   FACELandblockMeshBuilder::GetSplitDir), a bit per landblock (open sea: all 81 corners of water types 16 to 20). About 5.2 MB.
 * - The layer: for a view, one picture over the map's snapped box (FPersonalUIMapSource::SnapToTiles, standards 5.17), made on a
 *   worker at one texel per view pixel: the red (#FF342C at 40%) over the too-steep triangles and the open sea, the contour lines
 *   (#302110 at 55%, 1 px; every fifth at 80%, 1.6 px) every StepMeters. Made again only when the snapped box, the texel size,
 *   the options or the step change, or the data arrives; the painter draws it as one more picture, moved and turned with the map.
 * - Options: Settings, Config, User Interface Options ([Personal.UI], per computer): Compass Impassable Terrain (on), Compass Contour
 *   Lines (on), Map Impassable Terrain (off), Map Contour Lines (off).
 * - The Map page draws the layer only while the view is at most MapLimitMeters across (4,000 m; personal.UI.Terrain limit <m> for
 *   the session).
 */
namespace PersonalUITerrain
{
	// --- Options -------------------------------------------------------------------------------------------------------------------
	enum class EOption : uint8
	{
		CompassRed,
		CompassLines,
		MapRed,
		MapLines,
		Count,
	};
	inline constexpr int32 NumOptions = int32(EOption::Count);
	const TCHAR* OptionLabel(EOption Option);
	/** The setting's key in [Personal.UI]. */
	const TCHAR* OptionKey(EOption Option);
	bool DefaultOn(EOption Option);
	bool IsOn(EOption Option);
	void SetOn(EOption Option, bool bOn, const TCHAR* Why);
	/** Config's Defaults: the four as at first. Returns how many changed. */
	int32 Defaults(const TCHAR* Why);
	/** Grows with every change of an option. */
	uint32 OptionsRevision();
	/** Tests: the options read again from the settings file, and the Map page's limit back to its start. */
	void ResetOptionsForTests();

	// --- The Map page's limit ------------------------------------------------------------------------------------------------------
	inline constexpr double DefaultMapLimitMeters = 4000.0;
	/** The widest Map page view (meters across, its longer side) that draws the layer. */
	double MapLimitMeters();
	/** For the session only (not saved): personal.UI.Terrain limit <metres>. */
	void SetMapLimitMeters(double Meters);
	/** A view's width and longer side in meters. */
	double WidthMeters(const FPersonalUIMapView& View);
	double LongerMeters(const FPersonalUIMapView& View);
	/** The Map page draws the layer: outdoors, and the view at most MapLimitMeters across on its longer side. */
	bool MapShows(const FPersonalUIMapView& View, bool bIndoors);

	// --- The rules -----------------------------------------------------------------------------------------------------------------
	/** The contour step for a view this many meters across: 5, 10, 25, 50, 100 m up to 200, 500, 1,000, 2,000, 4,000 m; 0 wider. */
	int32 StepMeters(double MetersAcross);
	/** Thwargle's rule: the triangle's normal Z below ACEPluginTerrain::WalkableZ. Corners in any one unit (meters or centimeters). */
	bool IsTooSteep(const FVector& A, const FVector& B, const FVector& C);
	/** The triangle (0 or 1) of the cell whose low corner is cell corner (X, Y) that holds the point at (FX, FY) inside it (0 to 1, east and north). */
	int32 HalfAt(int32 X, int32 Y, double FX, double FY);

	/** What is kept from the bake. Corners and cells are counted from the world's low (south-west) corner, X east, Y north. */
	struct FData
	{
		static constexpr int32 Dim = 2041;
		static constexpr int32 Cells = Dim - 1;
		static constexpr int32 Blocks = 255;
		TArray<uint8> HeightIndex;
		float HeightTable[256] = {};
		/** Two bits a cell: (X * Cells + Y) * 2 + half. */
		TBitArray<> Steep;
		/** A bit a landblock: BX * Blocks + BY. */
		TBitArray<> Sea;
		int32 SteepCount = 0;
		int32 SeaCount = 0;

		bool IsValid() const { return HeightIndex.Num() == Dim * Dim && Steep.Num() == Cells * Cells * 2 && Sea.Num() == Blocks * Blocks; }
		float Height(int32 X, int32 Y) const { return HeightTable[HeightIndex[FMath::Clamp(X, 0, Dim - 1) * Dim + FMath::Clamp(Y, 0, Dim - 1)]]; }
		bool IsSteep(int32 X, int32 Y, int32 Half) const { return X >= 0 && Y >= 0 && X < Cells && Y < Cells && Steep[(X * Cells + Y) * 2 + Half]; }
		bool IsSea(int32 BlockX, int32 BlockY) const { return BlockX >= 0 && BlockY >= 0 && BlockX < Blocks && BlockY < Blocks && Sea[BlockX * Blocks + BlockY]; }
		int64 Bytes() const;
		/** From a filled bake: the heights, and the steep and sea bits made. */
		static void FromBake(const FPersonalFarTerrainBake& Bake, FData& Out);
		/** Tests: from heights and terrain types given per corner (index X * Dim + Y), the bits made by the same rules. */
		static void FromCorners(TArray<uint8> HeightIndex, const float (&HeightTable)[256], TFunctionRef<uint8(int32 X, int32 Y)> TerrainType, FData& Out);
	};
	using FDataPtr = TSharedPtr<const FData, ESPMode::ThreadSafe>;

	/** The world's data: null until it is there; the first call starts its load on a worker (needs the DAT files). */
	FDataPtr Data();
	/** Changes when the data arrives. */
	uint32 DataVersion();
	/** Tests: the data to use (null: load as in play). */
	void SetDataForTests(FDataPtr InData);

	/** What a layer is made of. */
	struct FLayerAsk
	{
		/** Map units (ACEWaypoint's: X east, Y north). */
		FBox2D Box = FBox2D(ForceInit);
		FIntPoint Texels = FIntPoint::ZeroValue;
		bool bRed = false;
		bool bLines = false;
		int32 Step = 0;
		uint32 DataVersion = 0;
		bool operator==(const FLayerAsk& O) const
		{
			return Box == O.Box && Texels == O.Texels && bRed == O.bRed && bLines == O.bLines && Step == O.Step && DataVersion == O.DataVersion;
		}
		bool operator!=(const FLayerAsk& O) const { return !(*this == O); }
	};
	/** The layer's pixels (straight alpha, sRGB), row 0 the north edge. Runs on any thread. */
	void MakePixels(const FData& Data, const FLayerAsk& Ask, TArray<FColor>& Out);
	/** The most texels a layer has on a side; a larger box is drawn coarser. */
	inline constexpr int32 MaxTexels = 2048;
}

/** One view's layer: the Compass and the Map page each hold one. */
class FPersonalUITerrainLayer
{
public:
	~FPersonalUITerrainLayer();
	/**
	 * From the view's Tick, every frame it is shown: what it draws now. Nothing to draw (indoors, both options off, past the limit):
	 * bRed and bLines false. A new picture is started on a worker only when the made one no longer fits (snapped box, texels,
	 * options, step, data); a frame in which the view only slides inside its snapped box or turns starts nothing.
	 */
	void Ask(const FPersonalUIMapView& View, EPersonalUIMapShape Shape, bool bRed, bool bLines, double MetersAcross);
	/** The picture to draw now, or null (not shown, or not made yet). */
	UTexture2D* Texture() const { return bShown ? Made.Get() : nullptr; }
	const FSlateBrush& Brush() const { return BrushValue; }
	/** The map box the picture covers. */
	const FBox2D& Box() const { return MadeAsk.Box; }
	const PersonalUITerrain::FLayerAsk& MadeFor() const { return MadeAsk; }
	/** Changes when what is drawn changes (a new picture, shown or not). */
	uint32 Version() const { return VersionValue; }
	/** Pictures started, and the last one's time on the worker. */
	int32 Builds() const { return BuildCount; }
	double LastBuildMs() const { return LastMs; }
	bool IsBuilding() const { return Pending.IsValid(); }
	/** Tests: waits for the picture on its way and takes it. */
	void WaitForTests();
	/** Lets the picture go. */
	void Reset();
	/** One line for personal.UI.Terrain describe: what is drawn now and what it was made for. */
	FString Describe() const;
	/** The layers alive now (the Compass's, the Map page's), for personal.UI.Terrain describe. */
	static TArray<const FPersonalUITerrainLayer*> Live();

private:
	struct FResult
	{
		PersonalUITerrain::FLayerAsk Ask;
		TArray<FColor> Pixels;
		double Ms = 0.0;
	};
	void Start(const PersonalUITerrain::FLayerAsk& Ask);
	void TakeResult();

	TStrongObjectPtr<UTexture2D> Made;
	FSlateBrush BrushValue;
	PersonalUITerrain::FLayerAsk MadeAsk;
	PersonalUITerrain::FLayerAsk WantedAsk;
	PersonalUITerrain::FLayerAsk PendingAsk;
	TFuture<TSharedPtr<FResult, ESPMode::ThreadSafe>> Pending;
	bool bShown = false;
	bool bListed = false;
	EPersonalUIMapShape LastShape = EPersonalUIMapShape(0);
	double LastMeters = 0.0;
	uint32 VersionValue = 0;
	int32 BuildCount = 0;
	double LastMs = 0.0;
};
