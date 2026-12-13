#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

struct FPersonalUIWindowSpec;

/**
 * New interface, automation build 4 (gvbz, 2026-12-07; mock-up Mockups\RemoteArrow_3x_4x_5x_OnScreen_3440x1440.png, the left arrow):
 * Remote Arrow. The Compass's gem turns it on and off (off at first; kept per character in UIHud.json, "RemoteArrow").
 * - On: the Compass draws no destination arrow and no distance. An own on-screen piece (HudRemoteArrow) draws the destination arrow at 3
 *   times its size (126 css px tip to wing at 100%, following Interface Scale), the same shape, colors, turn and states as the small one,
 *   from the same code (SPersonalUICompass::PaintDestinationArrow), and under it, centered, the distance in bold 18 (#E8DEC4) with a dark
 *   edge. No frame and no ground. Nothing with no destination; not available with no distance where the destination cannot be pointed
 *   to; it stays after arrival.
 * - The mouse: only while the Quick-show key is held (as the chat windows, standards 4.1), locked or not: then a drag anywhere on its box
 *   moves it and the box shows the thin line (also with nothing drawn in it). Without the key every press goes to the world.
 * - Not sizable, no snapping. Its place per character (UIHud.json with the other pieces); first place centered across, its top at 12% of
 *   the screen's height; kept on the screen on a scale or screen change. It stays as set while the Compass is hidden; hidden while the
 *   new interface is off.
 */
namespace PersonalUIRemoteArrow
{
	extern const TCHAR* const WindowId;
	/** The small arrow's size times this. */
	inline constexpr double Factor = 3.0;
	/** The box (css px at 100%): room for the arrow at any turn, then the distance's line. */
	inline constexpr float ArrowBoxCss = 144.f;
	inline constexpr float TextLineCss = 26.f;
	inline constexpr float TextCss = 18.f;
	/** First place: the top at this share of the screen's height, centered across. */
	inline constexpr double FirstTopShare = 0.12;
	inline const FColor TextInk = FColor(0xE8, 0xDE, 0xC4);

	bool IsOn();
	void SetOn(bool bOn, const TCHAR* Why);
	/** The piece's inside at a step. */
	FIntPoint SizePx(int32 Step);
	FPersonalUIWindowSpec Spec();
	/** Opens or closes the piece by its state (the new interface on, a character, Remote Arrow on). */
	void Sync();
	/** Once a frame while the new interface is on. */
	void Tick();
	/** The first place for a screen: centered across, its top at 12% of the screen's height (pixels). */
	FIntPoint FirstPlace(FIntPoint ScreenPx, FIntPoint SizePx);
	FString Describe();
	void Log(const FString& Text);
	/** Tests: the state in memory only. */
	void ResetForTests();
	/** The current character's state read again from UIHud.json (after ResetForTests). */
	void ReloadState();
}

class SPersonalUIRemoteArrow : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIRemoteArrow)
		{
			// Never takes the mouse: without the Quick-show key presses go to the world; with it the frame's catcher takes them.
			_Visibility = EVisibility::HitTestInvisible;
		}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The frame's work: the arrow's state and turn, the distance's text (tests call it). */
	void Update();

	PersonalUICompass::EArrow GetArrow() const { return ArrowState; }
	double ArrowDeg() const { return ArrowTurn; }
	const FString& DistanceText() const { return Distance; }
	/** The thin line around the box is drawn (the Quick-show key held). */
	bool IsLineShown() const;
	/** The arrow's middle in the piece's pixels at a step. */
	static FVector2D ArrowMiddlePx(int32 Step);

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	PersonalUICompass::EArrow ArrowState = PersonalUICompass::EArrow::None;
	double ArrowTurn = 0.0;
	FString Distance;
	int32 DistanceShown = MIN_int32;
	int32 TextWidth = 0;
	int32 TextStep = 0;
};
