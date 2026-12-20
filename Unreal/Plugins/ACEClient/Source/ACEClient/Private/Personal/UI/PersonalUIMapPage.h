#pragma once

#include "CoreMinimal.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalUIMapMarks.h"
#include "Personal/UI/PersonalUIMapPaint.h"
#include "Personal/UI/PersonalUIMapView.h"
#include "Personal/UI/PersonalUITerrainOverlay.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class SPersonalUICharacterRow;
class SPersonalUICheck;
class SPersonalUIGemHeading;
class SPersonalUIHeading;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUIQuestsRow;
class SPersonalUIScrollBox;
class SPersonalUITextInput;
namespace PersonalUIMapSurfaceData { struct FKept; }

/**
 * New interface, map build 2 (2026-12-04): the Map page's map. The map itself comes from the shared source (FPersonalUIMapSource,
 * asked from Tick every frame as a rectangle); this piece adds the dark border with its tick marks, the marks, and the mouse.
 *
 * - It opens centered on the character at the kept zoom and follows the character until the Center gem turns that off or the map
 *   is dragged (PersonalUIWorld's view).
 * - The wheel zooms the map and never the camera: around the character while the view follows it (the Center gem on), at the
 *   pointer while it does not. A left drag pans and ends the follow; a press and release without a drag is a click:
 *   on a mark the place becomes the destination, on a numbered dot the Waypoints list shows that group's places, on an empty spot
 *   the spot becomes the destination.
 * - Marks by Waypoint's rules and with his functions (PersonalUIMapMarks, ACEWaypoint::LayoutLabels, GetWaypointMapRoute,
 *   GetPluginMarkers): towns and points of interest as gold diamonds, portals purple, labels without overlap, places closer than
 *   28 css px as one numbered dot, the route UCM runs in gold with its current leg green, the character as a gold triangle along its
 *   facing, the destination as a green ring.
 * - Indoors with Dungeon Layout on, the map is the dungeon's outline at a zoom of its own.
 *
 * Standards 3.8: the marks are collected again only when a Show option, the filter, the atlas, the dungeon or (looked at once a
 * second) the live objects change; the groups only when the marks or the zoom change. The places on screen and the labels are laid
 * out for one view and then only moved with the map at paint (LaidShiftPx): a view that slides, as it does on every frame while it
 * follows the character, gets a new layout only after LayoutSlackCss of sliding, and one more when it comes to rest, so the resting
 * map is laid out for exactly what it shows. A zoom, a new size, a Show option, the destination or new marks lay it out at once.
 * The Waypoints list follows the sliding view and the moving character at most once in ListSeconds, and at once on everything else.
 * A frame without a change compares a few numbers and makes nothing.
 */
class SPersonalUIMapSurface : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIMapSurface) {}
	SLATE_END_ARGS()

	/** The border around the map, css px. */
	static constexpr float BorderCss = 8.f;
	/** A press that moves further than this (css px) is a drag. */
	static constexpr float DragStartCss = 4.f;
	/** The Waypoints list's cap. */
	static constexpr int32 MaxListed = 30;
	/** Seconds between two looks at the live objects (portals, plugin markers, the route). */
	static constexpr double LiveSeconds = 1.0;
	/** A sliding view keeps its layout until it has moved this far (css px); marks this far outside the view are laid out with it. */
	static constexpr float LayoutSlackCss = 8.f;
	/** Seconds between two builds of the Waypoints list while only the view slides or the character moves. */
	static constexpr double ListSeconds = 0.5;
	/** The source's name for this view. */
	static FName ViewName();

	struct FPlace
	{
		FVector2D Map = FVector2D::ZeroVector;
		FString Name;
		EPersonalUIMapMark Kind = EPersonalUIMapMark::Town;
		uint32 DungeonLandblock = 0;
	};
	/**
	 * A mark drawn alone, a numbered dot, a label: places in the pixels of the view they were laid out for (from the map's top left
	 * inside the border). Where they are now: plus LaidShiftPx.
	 */
	struct FSingle
	{
		int32 Mark = INDEX_NONE;
		FVector2D At = FVector2D::ZeroVector;
	};
	struct FDot
	{
		int32 Cluster = INDEX_NONE;
		FVector2D At = FVector2D::ZeroVector;
		FString Count;
	};
	struct FLabel
	{
		int32 Mark = INDEX_NONE;
		FVector2D At = FVector2D::ZeroVector;
		FString Text;
	};
	struct FPluginMark
	{
		FVector2D Map = FVector2D::ZeroVector;
		FString Shape;
		FLinearColor Color = FLinearColor::White;
	};

	void Construct(const FArguments& InArgs);

	// --- What is shown ---------------------------------------------------------------------------------------------------------------
	const FPersonalUIMapView& GetView() const { return View; }
	/** The map shows a dungeon's outline (the character is indoors and Dungeon Layout is on). */
	bool IsDungeonMode() const { return bDungeonMode; }
	uint32 GetLandblock() const { return Landblock; }
	/** The destination's mark is drawn on the map shown: one outdoors on the outdoor map, one indoors on its own dungeon's outline. */
	bool IsDestinationShown() const;
	/** The zoom's ends for this area, in meters across its width. */
	double MinMeters() const;
	double MaxMeters() const;
	const TArray<FPersonalUIMapMark>& GetMarks() const { return Marks; }
	const TArray<FSingle>& GetSingles() const { return Singles; }
	const TArray<FDot>& GetDots() const { return Dots; }
	const TArray<FLabel>& GetLabels() const { return Labels; }
	/** How far the view has slid since the layout, in pixels: added to every laid-out place at paint and at a click. */
	FVector2D LaidShiftPx() const { return LaidShift; }
	/** Times the Waypoints list was worked out (ListSerial goes up only when its places changed). */
	int32 ListBuilds() const { return ListBuildCount; }
	/** Tests: the clock the list's pace uses, in place of the computer's (unset: the computer's). */
	void SetNowForTests(TOptional<double> Seconds) { TestNow = Seconds; }
	const TArray<ACEWaypoint::FMapCluster>& GetClusters() const { return Clusters; }
	const TArray<ACEWaypoint::FRoutePoint>& GetRoute() const { return Route; }
	const TArray<FPluginMark>& GetPluginMarks() const { return PluginMarks; }
	/** The Waypoints list: the places in view, nearest the character first, MaxListed at most; or a clicked group's places. */
	const TArray<FPlace>& GetListed() const { return Listed; }
	bool IsGroupListed() const { return bGroupListed; }
	int32 ListSerial() const { return ListSerialValue; }
	/** How often each part was worked out (tests, the cost). */
	int32 MarkBuilds() const { return MarkBuildCount; }
	int32 ClusterBuilds() const { return ClusterBuildCount; }
	int32 LayoutBuilds() const { return LayoutBuildCount; }
	const FPersonalUIMapPainter& GetPainter() const { return Painter; }
	/** The terrain layer (impassable terrain, contour lines). */
	const FPersonalUITerrainLayer& GetTerrain() const { return Terrain; }

	// --- The mouse, also for the tests (points in pixels from the widget's top left) ---------------------------------------------------
	/** The map area inside the border, in pixels from the widget's top left. */
	FIntRect MapRectPx() const;
	/** A map point's pixel in the widget. */
	FVector2D PixelOf(FVector2D Map) const;
	FVector2D MapAt(FVector2D WidgetPx) const;
	/** One wheel notch up (1) or down (-1) at a point. */
	void WheelAt(FVector2D WidgetPx, float Notches);
	void DragBy(FVector2D DeltaPx);
	void ClickAt(FVector2D WidgetPx);
	/** The zoom gems: by a factor around the map's middle, which is the character while the view follows it (above 1 zooms in). */
	void ZoomBy(double Factor);
	/** The frame's work at a size (Tick calls it; tests too). */
	void Update(FIntPoint WidgetSizePx);
	/** Tests: the live objects in place of the client's (unset: the client's). */
	void SetLiveForTests(TOptional<TArray<FPersonalUIMapLivePortal>> Portals, TOptional<TArray<ACEWaypoint::FRoutePoint>> InRoute, TOptional<TArray<FPluginMark>> InPluginMarks);
	/** Tests: the live objects are looked at again at the next update. */
	void LookAgainForTests() { NextLive = 0.0; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void LookAtLive(double Now);
	void BuildMarks();
	void BuildLayout();
	void BuildList();
	void PaceList(double Now);
	FVector2D WidgetPxOf(const FGeometry& Geometry, const FPointerEvent& Event) const;
	double Meters() const;
	void SetMeters(double InMeters, const TCHAR* Why);

	int32 Step = 100;
	FIntPoint WidgetSize = FIntPoint::ZeroValue;
	FPersonalUIMapView View;
	bool bDungeonMode = false;
	uint32 Landblock = 0;
	FACEPosition Player;
	mutable FPersonalUIMapPainter Painter;
	FPersonalUITerrainLayer Terrain;
	/** What the paint keeps between frames (the border's and the diamonds' vertices). */
	TSharedPtr<PersonalUIMapSurfaceData::FKept> KeptPaint;

	// The live objects, looked at once a second.
	double NextLive = 0.0;
	TArray<FPersonalUIMapLivePortal> LivePortals;
	TArray<ACEWaypoint::FRoutePoint> Route;
	TArray<FPluginMark> PluginMarks;
	uint32 LiveHash = 0;
	int32 LiveSerial = 0;
	TOptional<TArray<FPersonalUIMapLivePortal>> TestPortals;
	TOptional<TArray<ACEWaypoint::FRoutePoint>> TestRoute;
	TOptional<TArray<FPluginMark>> TestPluginMarks;

	// The marks and what they were made from.
	TArray<FPersonalUIMapMark> Marks;
	TArray<int32> LabelWidths;
	struct FMarksKey
	{
		int32 Settings = -1;
		int32 Atlas = -1;
		int32 Live = -1;
		bool bDungeon = false;
		uint32 Landblock = 0;
		bool bPoisAtZoom = false;
		/** Housing windows: the house's facts (its mark). */
		int32 House = -1;
		bool bValid = false;
	};
	FMarksKey MarksKey;
	int32 MarksSerial = 0;
	TArray<ACEWaypoint::FMapCluster> Clusters;
	int32 ClustersOfMarks = -1;
	double ClustersScale = 0.0;
	int32 ClustersSerial = 0;

	// What is on screen and what it was made from.
	TArray<FSingle> Singles;
	TArray<FDot> Dots;
	TArray<FLabel> Labels;
	struct FLayoutKey
	{
		/** The view the layout was made for. */
		FPersonalUIMapView View;
		int32 Clusters = -1;
		int32 Destination = -1;
		int32 Settings = -1;
		/** The character's place in that view. */
		FVector2D PlayerPx = FVector2D(-1e6, -1e6);
		bool bValid = false;
	};
	FLayoutKey LayoutKey;
	FVector2D LaidShift = FVector2D::ZeroVector;
	/** The last frame's slide and character place: the same again means the view has come to rest. */
	FVector2D LastShift = FVector2D::ZeroVector;
	FVector2D LastPlayerPx = FVector2D(-1e6, -1e6);
	/** What the Waypoints list was made from, and when. */
	struct FListKey
	{
		int32 Marks = -1;
		int32 ViewSerial = -1;
		FIntPoint Size = FIntPoint::ZeroValue;
		double PixelsPerUnit = 0.0;
		bool bValid = false;
	};
	FListKey ListKey;
	FVector2D ListCenter = FVector2D::ZeroVector;
	FVector2D ListFrom = FVector2D::ZeroVector;
	double ListAt = 0.0;
	TOptional<double> TestNow;
	TArray<FPlace> Listed;
	bool bGroupListed = false;
	FPersonalUIMapView GroupView;
	int32 GroupOfMarks = -1;
	int32 ListSerialValue = 0;

	// The press.
	bool bPressed = false;
	bool bDragging = false;
	FVector2D PressAt = FVector2D::ZeroVector;
	FVector2D LastAt = FVector2D::ZeroVector;

	int32 MarkBuildCount = 0;
	int32 ClusterBuildCount = 0;
	int32 LayoutBuildCount = 0;
	int32 ListBuildCount = 0;
};

/**
 * New interface, map build 2 (2026-12-04): the Map page of the World section, as MapPage_NoScroll_Sizes.png. The map on the left
 * with the gems on Dereth (Compass, Zoom In, Zoom Out, Center on Character); on the right a column 320 css px wide with Position,
 * Destination (and its Clear gem), Show and Waypoints. On this page the main menu window sizes by its right and bottom edges: the
 * map takes the room, the column keeps its width and its list gets longer. A new size moves the pieces in place; nothing is built.
 */
class SPersonalUIMapPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIMapPage) {}
		SLATE_ARGUMENT(FString, WindowId)
	SLATE_END_ARGS()

	/** The right column's width and the room between it and the map, css px. */
	static constexpr float ColumnCss = 320.f;
	static constexpr float ColumnGapCss = 20.f;
	/** The map's top: 12 css px under the gems on Dereth. */
	static constexpr float MapTopCss = 60.f;
	static constexpr float ListTopCss = 453.f;
	static constexpr float ListRowCss = 29.f;
	/** The line after the last gem on Dereth and after the Clear gem on Destination, css px: the same on both. */
	static constexpr int32 HeadingTailCss = 100;
	/** The gems' names (their tooltips; the signs are sym_<name>_sm_*). */
	static const TArray<FString>& GemNames();
	/**
	 * The wiki window (2026-12-05): the wiki gem is the name after Clear (WikiGem). It is the last gem given to the Dereth line
	 * (WikiHeadingGem) and the second on the line, between Compass and Zoom In, shown only while Wiki Window is on; the line keeps
	 * it apart from its four own gems (SPersonalUIGemHeading::GetExtraGems).
	 */
	static constexpr int32 WikiGem = 5;
	static constexpr int32 WikiHeadingGem = 4;

	void Construct(const FArguments& InArgs);

	TSharedPtr<SPersonalUIMapSurface> GetSurface() const { return Surface; }
	TSharedPtr<SPersonalUIGemHeading> GetMapHeading() const { return MapHeading; }
	TSharedPtr<SPersonalUIGemHeading> GetDestinationHeading() const { return DestinationHeading; }
	TSharedPtr<SPersonalUITextInput> GetFilter() const { return Filter; }
	const TArray<TSharedPtr<SPersonalUICheck>>& GetChecks() const { return Checks; }
	TSharedPtr<SPersonalUIScrollBox> GetList() const { return ListBox; }
	const TArray<TSharedPtr<SPersonalUIQuestsRow>>& GetRows() const { return Rows; }
	int32 NumRowsShown() const { return RowsShown; }
	int32 SelectedRow() const { return SelectedRowIndex; }
	/** The value texts as shown: 0 Coordinates, 1 Date, 2 Time, 3 the destination's Coordinates, 4 Distance. */
	FString ValueText(int32 Which) const;
	FString RowText(int32 Row) const;
	void ClickRow(int32 Row);
	/** The map area's and the column's places in the page, pixels. */
	FIntRect MapRectPx() const;
	FIntRect ColumnRectPx() const;
	FIntRect ListRectPx() const;
	/** The page's size beyond the normal one, pixels. */
	FIntPoint GetExtraPx() const { return ExtraPx; }
	/** Tests: the page laid out for a body this much larger than the normal one. */
	void SetExtraPx(FIntPoint Extra);
	/** How often the page's pieces were built (once) and laid out (once per new size). */
	int32 Builds() const { return BuildCount; }
	int32 LayOuts() const { return LayOutCount; }
	/** Tests: the page's own frame work without a geometry (the values, the list, the tips). */
	void Refresh(double Now);
	/** The console's where verb: a piece by name; null when there is none. OutAt is set for a map point. */
	TSharedPtr<SWidget> Piece(const FString& What, int32 N) const;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	/** A click on the destination's Coordinates: taken only by the Development Dashboard's admin teleport (PersonalAdminTeleport). */
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	void Build();
	void LayOut();
	void UpdateList();
	void TickTips(double Now);
	FIntRect RectCss(float X, float Y, float W, float H) const;
	FIntPoint BodyPx() const;

	FString WindowId;
	int32 Step = 100;
	FIntPoint ExtraPx = FIntPoint::ZeroValue;
	TSharedPtr<SPersonalUIPopupAnchor> TipAnchor;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIPxCanvas> Column;
	TSharedPtr<SPersonalUIGemHeading> MapHeading;
	TSharedPtr<SPersonalUIGemHeading> DestinationHeading;
	TSharedPtr<SPersonalUIMapSurface> Surface;
	TArray<TSharedPtr<SPersonalUIHeading>> Headings;
	TArray<TSharedPtr<SPersonalUICharacterRow>> ValueRows;
	TSharedPtr<SPersonalUITextInput> Filter;
	TArray<TSharedPtr<SPersonalUICheck>> Checks;
	TSharedPtr<SPersonalUIScrollBox> ListBox;
	TSharedPtr<SPersonalUIPxCanvas> ListContent;
	TArray<TSharedPtr<SPersonalUIQuestsRow>> Rows;
	TArray<FText> RowTexts;
	int32 RowsShown = 0;
	int32 SelectedRowIndex = INDEX_NONE;
	int32 ListSerialSeen = -1;
	int32 DestinationSeen = -1;
	bool bListBar = false;

	// The values, made again only when what they show changed.
	FText Values[5];
	FACEPosition PlayerSeen;
	bool bPlayerSeen = false;
	int32 DistanceOfDestination = -1;
	double NextDate = 0.0;

	// Tooltips: the gems'.
	TArray<TPair<TWeakPtr<SWidget>, FString>> Tips;
	TWeakPtr<SWidget> TipOver;
	double TipSince = 0.0;
	bool bTipOpen = false;

	int32 BuildCount = 0;
	int32 LayOutCount = 0;
};
