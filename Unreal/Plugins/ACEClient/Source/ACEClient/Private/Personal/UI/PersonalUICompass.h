#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"

struct FPersonalUIWindowSpec;

/**
 * New interface, map build 3 (2026-12-04): the Compass. An on-screen piece (standards 5.11): a round map in a gold ring that always
 * follows the character, with the live objects around it, and under it the character's coordinates, the destination's, an arrow
 * to the destination and the distance. It replaces retail's radar. This file holds its rules, with no Slate; the widget is in
 * PersonalUICompassWidget.h.
 *
 * - Sizes (css px at 100%): the ring across 340 by default, 248 to 500. Only the map changes with the size.
 * - The wheel over the round map zooms it from 100 m to 1,000 m across, 300 m at first (interim values).
 * - Kept per character in UIHud.json: its place (the window "HudCompass"), and in "Map" its size ("compassSize"), its zoom
 *   ("compassZoom") and whether it shows ("compass", the Map page's Compass gem).
 * - Rotate Compass with Character (Settings, Config; [Personal.UI] CompassRotate; off by default): the map and the letters turn so
 *   the character's facing is up.
 * - Live objects: every object the session knows that retail's radar would show (his ShouldShowOnRadar), in retail's shapes and
 *   colors, with no range limit and no cap. None of the Map page's places; the one map place is the destination.
 */
namespace PersonalUICompass
{
	extern const TCHAR* const WindowId;
	/** Retail's radar: registered as a replaced window while the new interface is on. */
	extern const TCHAR* const RetailRadarWindow;

	// --- Sizes (css px at 100%) ---------------------------------------------------------------------------------------------------
	inline constexpr double DefaultRingCss = 340.0;
	/** gvbz's default (2026-12-16). */
	inline constexpr double GvbzRingCss = 396.0;
	inline constexpr double MinRingCss = 248.0;
	inline constexpr double MaxRingCss = 500.0;
	/** The ring's band, from its inner edge to its outer one; the round map ends under its inner edge. */
	inline constexpr float BandCss = 15.f;
	/** Room around the ring (its dark outer edge, the Lock Interface gem's outer part). */
	inline constexpr float PadCss = 12.f;
	/** Wide enough for coordinates with two decimals in the regular bold text (the mock-up's 106 held one decimal). */
	inline constexpr float PlateWidthCss = 132.f;
	inline constexpr float PlateHeightCss = 28.f;
	inline constexpr float PlateGapCss = 3.f;
	/** From the ring's foot to the top plate. */
	inline constexpr float PlatesTopCss = 15.f;
	inline constexpr float DistanceGapCss = 4.f;
	inline constexpr float DistanceLineCss = 19.f;
	inline constexpr float InputWidthCss = 132.f;
	inline constexpr float InputHeightCss = 32.f;
	/** Automation build 4: the gems on the ring, one gem pitch apart along it (standards 3.10: 30 and 8). */
	inline constexpr double GemPitchCss = 38.0;
	/**
	 * Compass bezel (2026-12-09): the three gems centered between W and N: Remote Arrow at this screen bearing, Lock Interface
	 * one pitch toward W, Find Target one pitch toward N, on the band's middle at every ring size. They stay put when the view turns.
	 */
	inline constexpr double RemoteGemDeg = 315.0;

	/**
	 * Compass bezel: the graduations cut into the gold face, every 5 degrees from N clockwise, none at N, E, S and W (the
	 * letters). Each from GraduationInsetCss inside the ring's outer radius toward the middle, dark and opaque; lengths and widths in
	 * css px, so they follow the step as the band does. They turn with the letters.
	 */
	struct FGraduation
	{
		/** Degrees clockwise from N, north up. */
		double Deg = 0.0;
		float LengthCss = 0.f;
		float WidthCss = 0.f;
	};
	/** In order of Deg: 8.0 by 1.8 at NE, SE, SW and NW; 5.5 by 1.4 every 15 degrees; 3.2 by 1.1 every 5 degrees (68 marks). */
	TConstArrayView<FGraduation> Graduations();
	inline constexpr float GraduationInsetCss = 1.6f;
	inline const FColor GraduationDark = FColor(48, 33, 16);
	/** A mark's long sides fade over this many pixels (alpha), half on each side of its edge, so a thin mark does not alias. */
	inline constexpr double GraduationSoftPx = 0.5;
	/** Automation build 4: the red x over a detected target (Find Target): 7 across, its lines about 2 wide, plain #FF342C. */
	inline constexpr double CrossCss = 7.0;
	inline constexpr double CrossLineCss = 2.0;
	/** A target outside the disc: its x held this far inside the disc's edge. */
	inline constexpr double CrossEdgeCss = 5.0;
	inline const FColor CrossRed = FColor(0xFF, 0x34, 0x2C);
	/**
	 * UI fixes (2026-12-08): the x drawn from whole-pixel squares, so its two strokes are always the same. At a step: the box
	 * CrossCss and the line CrossLineCss in whole pixels (standards 3.1); a pixel of the box is in the "\" stroke when its middle is
	 * nearer the box's diagonal than half the line (as the hard-edged stroke of before covered it at a whole-pixel middle), and the
	 * "/" stroke is its mirror. The runs: X from, X to (inclusive), row, in the box's pixels from its top left.
	 */
	int32 CrossSizePx(int32 Step);
	int32 CrossLinePx(int32 Step);
	TArray<FIntVector> CrossRuns(int32 SizePx, int32 LinePx);
	/** The box's top left in whole pixels for an x whose middle is at Middle (pixels, maybe fractional). */
	FIntPoint CrossTopLeft(FVector2D Middle, int32 SizePx);

	/** The zoom, in meters across the round map. Interim values. */
	inline constexpr double MinMeters = 100.0;
	inline constexpr double MaxMeters = 1000.0;
	inline constexpr double DefaultMeters = 300.0;
	/** gvbz's default (2026-12-16): 100 m out three steps of 1.25. */
	inline constexpr double GvbzMeters = 195.3125;
	inline constexpr double WheelFactor = 1.25;
	/** Arrival: this near the destination, in meters. */
	inline constexpr double ArriveMeters = 3.0;
	/** A click picks the nearest mark this near, css px (retail's six pixels). */
	inline constexpr double PickCss = 6.0;
	/** Seconds between two looks at which objects are listed. */
	inline constexpr double ListSeconds = 0.1;
	/** An object this far above or below the character is drawn darker (retail's 5 m, 65%). */
	inline constexpr double DimMeters = 5.0;

	double ClampRing(double RingCss);
	double ClampMeters(double Meters);

	/** Where the pieces are, in pixels from the piece's top left at a step. */
	struct FLayout
	{
		int32 Step = 100;
		FIntPoint Size = FIntPoint::ZeroValue;
		/** The ring across, pixels. */
		int32 RingPx = 0;
		FVector2D Center = FVector2D::ZeroVector;
		double RingRadius = 0.0;
		/** The round map: its radius and its square. */
		double MapRadius = 0.0;
		FIntRect Map;
		FIntRect LockGem;
		/** Lock Interface, Remote Arrow (at RemoteGemDeg), Find Target, clockwise toward N on the band's middle, one pitch apart. */
		FIntRect RemoteGem;
		FIntRect FindGem;
		FIntRect EnterGem;
		/** The character's coordinates (0) and the destination's (1). */
		FIntRect Plate[2];
		FIntRect Input;
		FVector2D Arrow = FVector2D::ZeroVector;
		FIntRect Distance;
		/** Everything under the ring, for the mouse. */
		FIntRect Block;
	};
	FLayout LayoutForRing(double RingCss, int32 Step);
	/** The same from the ring's pixels (what a widget's size gives). */
	FLayout LayoutForRingPx(int32 RingPx, int32 Step);
	/** From the piece's whole width. */
	FLayout LayoutForSize(FIntPoint SizePx, int32 Step);
	/** The whole piece at a ring size and a step. */
	FIntPoint SizePx(double RingCss, int32 Step);

	// --- What is kept -------------------------------------------------------------------------------------------------------------
	/** The current character's ring size, css px; while the ring is dragged, the dragged size. */
	double RingCss();
	/** Kept for the character and saved. */
	void SetRingCss(double RingCss, const TCHAR* Why);
	/** A drag's size, not saved until SetRingCss. */
	void SetRingLive(TOptional<double> RingCss);
	double ZoomMeters();
	void SetZoomMeters(double Meters, const TCHAR* Why);
	/** Rotate Compass with Character. */
	bool IsRotating();
	void SetRotating(bool bOn, const TCHAR* Why);
	/** The Map page's Compass gem and the key action personal.Compass. */
	bool IsShown();
	void ToggleShown(const TCHAR* Why);

	// --- The character and the destination ----------------------------------------------------------------------------------------
	/** The compass heading the character faces, degrees clockwise from north. */
	double HeadingDeg(const FACEPosition& Player);
	/** The top plate: the coordinates with two decimals; indoors "Dungeon"; empty outside the world. */
	FString PlayerText(const FACEPosition& Player);
	enum class EArrow : uint8
	{
		/** No destination: not drawn. */
		None,
		/** Drawn, turned to the destination from the character's facing. */
		Points,
		/** The destination cannot be pointed to (in another dungeon, or outdoors from indoors): drawn not available. */
		NotAvailable,
	};
	/** The arrow, and its turn in degrees clockwise from straight ahead (his ACEWaypoint::RelativeBearing). */
	EArrow Arrow(const FACEPosition& Player, double& OutDeg);
	/** Within ArriveMeters of the destination. */
	bool HasArrived(const FACEPosition& Player);
	/** The destination's mark is drawn: there is one, and it can be pointed to (PersonalUIMapDestination::CanPointFrom). */
	bool ShowsDestination(const FACEPosition& Player);

	// --- Live objects -------------------------------------------------------------------------------------------------------------
	struct FWorld
	{
		int32 Self = 0;
		int32 Selected = 0;
		FACEFellowshipInfo Fellowship;
	};
	struct FObject
	{
		int32 Guid = 0;
		/** Retail's shape (ACERadarVisuals::Pixel). */
		int32 Shape = 4;
		/** Retail's color (ACERadarColors), not darkened. */
		FColor Color = FColor::White;
		bool bSelected = false;
		FACEPosition Position;
	};
	/** His ShouldShowOnRadar. */
	bool ShowsOnRadar(const FACEWorldObject& Object, int32 SelfGuid);
	/** Retail's shape for an object (his RefreshRadarOverlays): 6 a fellow, 5 the leader, 2 the same monarch, 3 the same PK status, 4 others. */
	int32 ShapeOf(const FACEWorldObject& Object, const FACEWorldObject* Self, const FACEFellowshipInfo& Fellowship);
	/** One object as the Compass lists it. */
	FObject Listed(const FACEWorldObject& Object, const FACEWorldObject* Self, const FWorld& World);
	/** The color drawn: darker when the object is DimMeters or more above or below (retail's 65% of each sRGB value). */
	FColor DrawnColor(FColor Color, double ObjectZ, double PlayerZ);
	/** The shape's pixels as rows of runs, in pixels from its middle (-3..3): X from, X to (inclusive), Y. */
	TConstArrayView<FIntVector> ShapeRuns(int32 Shape, bool bSelected);

	/** The session's objects that show, with the world they are in. Tests give their own. */
	void Collect(FWorld& OutWorld, TArray<FObject>& Out);
	/** An object's position now; false when the session no longer knows it. */
	bool PositionOf(int32 Guid, FACEPosition& Out);
	/**
	 * An object's name as the target window shows it when it is selected (his ACERetailObjectNames::Name, as PersonalUITargetBar's
	 * Selection); empty when the session no longer knows the object.
	 */
	FString NameOf(int32 Guid);
	/** A click on a mark: the object is selected in the world; a right click also examines it (as retail's radar). */
	void Select(int32 Guid, bool bExamine);
	struct FTestWorld
	{
		FWorld World;
		TArray<FACEWorldObject> Objects;
	};
	void SetWorldForTests(TOptional<FTestWorld> World);
	/** Tests: what a click did, in place of the client ("select <guid>", "examine <guid>"). */
	void SetSelectForTests(TFunction<void(int32 Guid, bool bExamine)> Select);

	// --- Copy the coordinates (long check fixes) ----------------------------------------------------------------------------
	inline const TCHAR* const CopiedNotice = TEXT("Coordinates copied.");
	/** A left click on the character's coordinates plate: its text as shown goes to the clipboard and the notice shows. Indoors
	 * (`Dungeon`) or with no text nothing is copied. True when copied. */
	bool CopyCoordinates(const FString& Shown);
	/** Tests: the clipboard's stand-in (unset: the Windows clipboard). */
	void SetClipboardForTests(TFunction<void(const FString&)> Copy);

	// --- Lock Interface -----------------------------------------------------------------------------------------------------------
	/** The UI lock as it is set (not as it reads while Quick-show is held). */
	bool IsUiLocked();
	void ToggleUiLock(const TCHAR* Why);
	void SetUiLockForTests(TOptional<bool> bLocked);

	// --- The hub ------------------------------------------------------------------------------------------------------------------
	FPersonalUIWindowSpec Spec();
	/** Retail's radar as a replaced window, and the key action. */
	void Register();
	void Unregister();
	bool IsRegistered();
	/** Once a frame: the piece shown or hidden by its state while the new interface is on; his radar's own widgets hidden with it. */
	void Tick();
	/** His radar's picture element hidden while the new interface is on and shown again when it is off (Tick does it; tests call it). */
	void SyncRetailRadar(bool bForce);
	/** Opens or closes the piece by its state now (tests: the desk drawn by the test). */
	void Sync();
	FString Describe();
	void Log(const FString& Text);
	/** Tests: everything forgotten (nothing is written). */
	void ResetForTests();
}
