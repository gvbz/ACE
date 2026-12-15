#pragma once

#include "CoreMinimal.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUIMapPaint.h"
#include "Personal/UI/PersonalUIMapView.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUITerrainOverlay.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SPanel.h"

class SPersonalUIGem;
class SPersonalUIPopupAnchor;
class SPersonalUITextInput;
namespace PersonalUICompassWidgetData { struct FKept; }

/**
 * New interface, map build 3 (2026-12-04): the Compass's widget (PersonalUICompass.h has its rules). It draws in physical pixels at
 * the active Interface Scale step inside its window on the desk; it has no ground, frame or title of its own.
 *
 * - The round map comes from the shared source (FPersonalUIMapSource, asked from Tick every frame as a disc) through a painter that
 *   keeps its picture while the view slides and turns (FPersonalUIMapPainter::SetKeepWhileSliding): a moving Compass makes no new
 *   map geometry.
 * - Drawn in code: the ring (a band of the same width at every size, in the colors measured in the mock-up), the letters, the view
 *   cone, the character's arrow, the plates, the destination arrow, the texts. The two gems are the built small gem.
 * - Standards 3.8: every place is worked out from the size of the frame being drawn. The ring's vertices are kept until the size,
 *   the step or the place on screen changes; the bezel's graduations (plan 44) have their own vertices, made again also when the view
 *   turns. Which objects are listed is looked at ListSeconds apart; their places follow them every
 *   frame as a few numbers each, without a layout pass and without a widget for a mark.
 * - The mouse: a wheel turn over the round map zooms it; a left click on a mark selects the object, a right click also examines it;
 *   a click on no mark does nothing and does not reach the world. A drag on the ring's band sizes it and a drag anywhere moves it,
 *   under the move rule (standards 4.1).
 * - A mark's tooltip (map fixes, 2026-12-04): the pointer resting on a mark (the nearest within six pixels, as for a click) shows
 *   the object's name in the standard tooltip, after half a second as the gems', and at once after a click on the mark. The mark
 *   under the pointer is looked for only while the pointer is over the round map, and only when the pointer or a mark moved; with
 *   the pointer elsewhere nothing is done for it. None while the piece is moved or sized, or while the input is open.
 */
class SPersonalUICompass : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICompass)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		/** Pictures: the gems in this look whatever the mouse does. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	/** The rows the round shape is hit-tested by (each as wide as the ring is there). */
	static constexpr int32 HitRows = 16;
	/** The source's name for this view. */
	static FName ViewName();

	SPersonalUICompass();
	void Construct(const FArguments& InArgs);

	/** A listed object, with where it is in the view now. */
	struct FMark
	{
		PersonalUICompass::FObject Object;
		/** In pixels of the round map's square. */
		FVector2D Px = FVector2D::ZeroVector;
		bool bInside = false;
		/** The session no longer knows the object (its mark stays until the next look at the list): not picked. */
		bool bGone = false;
		FColor Drawn = FColor::White;
	};

	// --- What is shown ---------------------------------------------------------------------------------------------------------------
	const PersonalUICompass::FLayout& GetLayout() const { return Layout; }
	const FPersonalUIMapView& GetView() const { return View; }
	bool IsDungeonMode() const { return bDungeon; }
	const TArray<FMark>& GetMarks() const { return Marks; }
	/** Times the list of objects was looked at. */
	int32 ListBuilds() const { return ListBuildCount; }
	/** Times the ring's vertices were made. */
	int32 RingBuilds() const;
	/** The ring's band across: css px from the outer radius (inward negative) and the sRGB color there (plan 44's table). */
	struct FRingStop
	{
		float Css;
		FColor Color;
	};
	static TConstArrayView<FRingStop> RingStops();
	/** Compass bezel (plan 44): times the graduations' vertices were made, and how many there are now (8 a mark). */
	int32 GraduationBuilds() const;
	int32 GraduationVertices() const;
	const FPersonalUIMapPainter& GetPainter() const { return Painter; }
	/** Plan 47: the terrain layer (impassable terrain, contour lines). */
	const FPersonalUITerrainLayer& GetTerrain() const { return Terrain; }
	/** A letter's middle in the widget's pixels: 0 N, 1 E, 2 S, 3 W. */
	FVector2D LetterPx(int32 Which) const;
	/** Where the view cone and the character's arrow point on screen, degrees clockwise from up. */
	double FacingOnScreenDeg() const;
	/** The destination arrow: whether and how it is drawn, and its turn on screen in degrees clockwise from up. */
	PersonalUICompass::EArrow GetArrow() const { return ArrowState; }
	double ArrowDeg() const { return ArrowTurn; }
	/** The plates' texts and the distance, as shown. */
	const FString& PlateText(int32 Which) const { return Texts[FMath::Clamp(Which, 0, 1)]; }
	const FString& DistanceText() const { return Texts[2]; }
	/** The top plate's text is green (arrival). */
	bool IsTopGreen() const { return bArrived; }
	/** The destination's mark is drawn, and where (the widget's pixels). */
	bool IsDestinationDrawn() const { return bDestinationDrawn; }
	FVector2D DestinationPx() const { return DestinationAt; }
	TSharedPtr<SPersonalUIGem> GetLockGem() const { return LockGem; }
	TSharedPtr<SPersonalUIGem> GetEnterGem() const { return EnterGem; }
	/** Automation build 4: the Remote Arrow and Find Target gems on the ring. */
	TSharedPtr<SPersonalUIGem> GetRemoteGem() const { return RemoteGem; }
	TSharedPtr<SPersonalUIGem> GetFindGem() const { return FindGem; }
	/** Automation build 4: a red x over a detected target (the nearest 16), where it is drawn now. */
	enum class ECross : uint8
	{
		/** Over the target's own mark, centered on it. */
		OverMark,
		/** Alone at the target's place (retail's radar shows no mark for it). */
		Alone,
		/** Outside the disc at the zoom: held inside the disc's edge in its direction. */
		AtEdge,
	};
	struct FCross
	{
		int32 Guid = 0;
		/** Its middle, in the widget's pixels. */
		FVector2D Px = FVector2D::ZeroVector;
		ECross Kind = ECross::Alone;
	};
	const TArray<FCross>& GetCrosses() const { return Crosses; }
	/** The destination arrow and its distance are drawn here (not while Remote Arrow is on). */
	bool DrawsDestinationArrow() const;
	/**
	 * Automation build 4: the destination arrow as the Compass draws it, at a size (1 the Compass's; Remote Arrow's 3), its middle at
	 * a point in pixels from the geometry's top left, turned clockwise from up; not available: grey and faint. Remote Arrow draws it
	 * with this same code.
	 */
	static void PaintDestinationArrow(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, FVector2D Middle, double TurnDeg, bool bAvailable, double Factor);
	TSharedPtr<SPersonalUITextInput> GetInput() const { return Input; }
	FString GetOpenTip() const { return OpenTip; }

	// --- The mouse and the input, also for the tests (points in pixels from the widget's top left) -------------------------------------
	/** A map point's pixel in the widget. */
	FVector2D PixelOf(FVector2D Map) const;
	/** The frame's work at a size (Tick calls it; tests too). */
	void Update(FIntPoint WidgetSizePx);
	/** Wheel notches at a point: zooms when the point is on the round map. True when it did. */
	bool WheelAt(FVector2D WidgetPx, float Notches);
	/** A click (press and release) at a point: the guid of the mark it took, or 0. */
	int32 ClickAt(FVector2D WidgetPx, bool bRight);
	/** Long check fixes (plan 46): a left click released on the character's coordinates plate copies its text. True when copied. */
	bool PlateClickAt(FVector2D WidgetPx);
	/** A drag on the ring's band from one point to another, as the pointer's (the ring's middle stays). True when the piece may be sized now. */
	bool SizeBy(FVector2D FromWidgetPx, FVector2D ToWidgetPx);
	bool IsInputOpen() const { return bInputOpen; }
	void OpenInput();
	/** Escape, or a click elsewhere: closes the input and sets nothing. */
	void CancelInput();
	/** Enter with this text: true when it was taken (the destination is set and the input closed). */
	bool SubmitInput(const FString& Text);
	/**
	 * Plan 57: a click on Enter Coordinates. With the input open (or open when the gem was pressed: the press takes the keyboard from
	 * it): the input closes and the destination is cleared, by the Map page's clear gem's code. With it closed: it opens.
	 */
	void EnterGemClicked();
	/**
	 * The pointer for the marks' tooltip: on the piece at this point (pixels from the widget's top left), or not on it (unset). Tick
	 * gives it from Slate; tests give their own. Then the mark under it is looked for, if the pointer is over the round map and it
	 * or a mark moved; the tooltip opens and closes by it.
	 */
	void PointerAt(TOptional<FVector2D> WidgetPx, double Now);
	/** The mark under the pointer (0: none), and the mark the open tooltip is for (0: none). */
	int32 HoverMark() const { return HoverGuid; }
	int32 TipMark() const { return OpenTipGuid; }
	/** Times the mark under the pointer was looked for. */
	int32 HoverLooks() const { return HoverLookCount; }
	/** Tests: the pointer the piece's own tick reads in place of Slate's (a point in the widget's pixels), and where on screen it is for the tooltip's place. */
	void SetPointerForTests(TOptional<FVector2D> WidgetPx, FVector2D AbsolutePx = FVector2D::ZeroVector) { TestPointer = WidgetPx; TestPointerAbsolute = AbsolutePx; }
	/** Tests: the piece reads as being moved. */
	void SetMovingForTests(TOptional<bool> bMoving) { TestMoving = bMoving; }
	/** Tests: the clock the list's pace uses (unset: the computer's). */
	void SetNowForTests(TOptional<double> Seconds) { TestNow = Seconds; }
	static TSharedPtr<SPersonalUICompass> FindIn(const TSharedPtr<SWidget>& Content);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual FChildren* GetChildren() override { return &Children; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	enum class EZone : uint8
	{
		None,
		Map,
		Band,
		Block,
	};
	EZone ZoneAt(FVector2D WidgetPx) const;
	FVector2D WidgetPxOf(const FGeometry& Geometry, const FPointerEvent& Event) const;
	void LookAtObjects(double Now);
	void PlaceMarks();
	void UpdateTexts();
	void TickTips(double Now);
	void TickInput();
	/** The ring's size for a pointer this far from its middle, a grab this far outside the ring's radius (pixels). */
	void SizeTo(double DistancePx);
	void FinishSizing();
	int32 PickMark(FVector2D WidgetPx) const;
	bool IsBeingMoved() const;
	void CloseTip();

	TSlotlessChildren<SWidget> Children;
	TArray<TSharedPtr<SWidget>> Rows;
	TSharedPtr<SWidget> BlockHit;
	TSharedPtr<SPersonalUIGem> LockGem;
	TSharedPtr<SPersonalUIGem> EnterGem;
	TSharedPtr<SPersonalUIGem> RemoteGem;
	TSharedPtr<SPersonalUIGem> FindGem;
	TArray<FCross> Crosses;
	void PlaceCrosses();
	TSharedPtr<SPersonalUITextInput> Input;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;

	int32 Step = 100;
	PersonalUICompass::FLayout Layout;
	FPersonalUIMapView View;
	FACEPosition Player;
	bool bDungeon = false;
	double Heading = 0.0;
	mutable FPersonalUIMapPainter Painter;
	FPersonalUITerrainLayer Terrain;
	TSharedPtr<PersonalUICompassWidgetData::FKept> Kept;

	// The live objects.
	TArray<FMark> Marks;
	double NextList = 0.0;
	int32 ListBuildCount = 0;
	TOptional<double> TestNow;

	// The plates.
	FString Texts[3];
	int32 TextWidths[3] = {0, 0, 0};
	int32 TextStep = 0;
	FIntPoint PlayerShown = FIntPoint(MAX_int32, MAX_int32);
	bool bPlayerDungeonShown = false;
	int32 DestinationShown = -1;
	int32 DistanceShown = MIN_int32;
	bool bArrived = false;
	PersonalUICompass::EArrow ArrowState = PersonalUICompass::EArrow::None;
	double ArrowTurn = 0.0;
	bool bDestinationDrawn = false;
	FVector2D DestinationAt = FVector2D::ZeroVector;

	// The input.
	bool bInputOpen = false;
	bool bRefocus = false;
	bool bInputFocused = false;
	/** Plan 57: the input was open when Enter Coordinates was pressed (the press took the keyboard and closed it). */
	bool bOpenAtGemPress = false;

	// The press.
	bool bPressed = false;
	bool bRightPressed = false;
	/** A left press on the character's coordinates plate, waiting for its release. */
	bool bPlatePressed = false;
	bool bSizing = false;
	FVector2D PressAt = FVector2D::ZeroVector;
	FVector2D SizeCenterAbsolute = FVector2D::ZeroVector;
	FIntPoint SizeCenterDesk = FIntPoint::ZeroValue;
	double SizeGrab = 0.0;

	// Tooltips: the gems' and a mark's.
	TWeakPtr<SWidget> TipOver;
	int32 TipOverGuid = 0;
	double TipSince = 0.0;
	FString OpenTip;
	int32 OpenTipGuid = 0;
	// The pointer over the round map.
	bool bPointerOnMap = false;
	FVector2D PointerPx = FVector2D::ZeroVector;
	bool bMarksMoved = false;
	int32 HoverGuid = 0;
	/** The mark the last click took: its tooltip shows at once. */
	int32 ClickedGuid = 0;
	int32 HoverLookCount = 0;
	TOptional<bool> TestMoving;
	TOptional<FVector2D> TestPointer;
	FVector2D TestPointerAbsolute = FVector2D::ZeroVector;
	/** Where the last mouse move over the piece was (the widget's pixels, and on the screen); unset once the pointer has left. */
	TOptional<FVector2D> SeenPointer;
	FVector2D SeenPointerAbsolute = FVector2D::ZeroVector;
};
