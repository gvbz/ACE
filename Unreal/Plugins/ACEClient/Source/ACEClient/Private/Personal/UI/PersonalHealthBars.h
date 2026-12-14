#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class AACEPlayerController;
class FACESession;
class SConstraintCanvas;
class SPersonalHealthBars;

/**
 * New interface: Health Bars Above Mobs (decided by gvbz on 2026-11-28; the texture README's section "Health bars above monsters").
 * - The option: off by default, saved in GameUserSettings.ini [Personal.UI] HealthBarsAboveMobs behind IsOn / SetOn (the Config page's
 *   Interface section today, the new Settings later). It works only with the new interface on.
 * - Which monsters: the ones the player attacked (PersonalCreatureWatch's marks).
 * - A bar shows the monster's share of health (full until one is known), no text. It goes away at death, when the monster is deleted,
 *   on a portal or world change, logout or a character change (the mark ends); while the monster is not drawn (hidden, or its cell
 *   not visible); beyond 50 m; and 15 s after the last attack sent at it or the last change of its health (a new attack shows it again).
 *   At most 16, the nearest first.
 * - Servers: with the health-bar extension (VR capability 8192) the client asks for every nearby creature's health (VR feature bit 8)
 *   while the option and the new interface are on, and every marked monster has a bar. Without it only the selected monster's health
 *   is current: the bar shows for the selected monster only, if it is marked. Nothing changes for a headset (its bits stay as they are).
 * - Look: worldbar_health_empty, then worldbar_health_full clipped from the right at the share, at the 100% set's baked size at every
 *   Interface Scale (DrawStep) and every distance, centred above the top of the selection sphere (over the selection brackets), on whole pixels. One widget for all bars,
 *   in the new interface's window layer under every window (hidden with the interface), taking no clicks.
 */
namespace PersonalHealthBars
{
	inline constexpr const TCHAR* SettingsSection = TEXT("Personal.UI");
	inline constexpr const TCHAR* SettingsKey = TEXT("HealthBarsAboveMobs");
	inline constexpr int32 MaxBars = 16;
	inline constexpr float MaxDistanceM = 50.f;
	inline constexpr double ShowSeconds = 15.0;
	/** The VR request's feature bit for health bars, and the server's capability flag that offers it. */
	inline constexpr uint32 SubscriptionBit = 8u;
	inline constexpr uint32 ServerFlag = 8192u;

	// --- The option -------------------------------------------------------------------------------------------------------------
	/** The saved option (off when never saved). */
	bool IsOn();
	void SetOn(bool bOn);
	/** The row can be used: the New Interface option (or its console override) is on. */
	bool IsRowAvailable();
	/** The option is on and the new interface is applied in the world. */
	bool IsInEffect();
	/** Tests: the new interface's state as IsInEffect reads it (unset: the game's). */
	void SetNewInterfaceForTests(TOptional<bool> bOn);

	// --- The subscription ----------------------------------------------------------------------------------------------------------
	/** The bit to add to the VR feature request: 8 when no headset sends its own bits, the server offers it and the option is in effect. */
	uint32 SubscriptionBits(bool bHeadset, uint32 ServerCapabilities, bool bInEffect);
	/** The server has the health-bar extension (every marked monster stays current). */
	bool AllCurrent(uint32 ServerCapabilities);

	// --- Which bars --------------------------------------------------------------------------------------------------------------
	struct FCandidate
	{
		int32 Guid = 0;
		bool bHealthKnown = false;
		float Health = 1.f;
		double LastAttack = 0.0;
		double LastHealthChange = 0.0;
		/** From the player, metres. */
		float DistanceM = 0.f;
		/** Drawn: not hidden, its cell visible. */
		bool bDrawn = true;
		/** Dying, a corpse, or a health of 0. */
		bool bDead = false;
		bool bSelected = false;
	};
	struct FChosen
	{
		int32 Guid = 0;
		float Share = 1.f;
		float DistanceM = 0.f;
	};
	/** The bars to draw, the nearest first, at most 16. */
	TArray<FChosen> Choose(TArrayView<const FCandidate> Candidates, double Now, bool bAllCurrent);
	/** Why a candidate has no bar (empty: it has one, unless more than 16 are nearer). */
	FString WhyHidden(const FCandidate& Candidate, double Now, bool bAllCurrent);

	// --- Where and how ------------------------------------------------------------------------------------------------------------
	/**
	 * Over the world, the bars do not scale with the interface (gvbz, 2026-12-13): at every Interface Scale they are drawn at this step,
	 * the 100% set's pictures, sizes and gap.
	 */
	inline constexpr int32 DrawStep = 100;
	/** The gap between the bar's image and the top of the selection brackets, css px. */
	inline constexpr float GapCss = 4.f;
	/** The bar's image (its black edge included) in pixels, at a step: the baked size (66 by 10 css px). */
	FIntPoint ImageSizePx(int32 Step);
	/** The image's top left for a point (the top centre of the creature, viewport pixels): centred, its foot a gap above. */
	FIntPoint ImageTopLeftPx(FVector2D AnchorPx, int32 Step, int32 BracketPx);
	/** The full image is drawn from its left edge to this column (pixels from the image's left): the fill room's share. */
	int32 FillClipPx(float Share, int32 Step, int32 ImageWidth);

	// --- The layer ----------------------------------------------------------------------------------------------------------------
	/** On the new interface's window layer, under the windows and the target bar (null: taken off). */
	void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer);
	/** The bars' widget (made on first use). */
	TSharedRef<SPersonalHealthBars> Widget();
	/**
	 * Once a tick from the new interface's subsystem: asks the server for the subscription again when the option comes into effect or
	 * leaves it (and at world entry with it on).
	 */
	void Tick();
	/** Logs out, tests: the state forgotten. */
	void Reset();
	FString Describe();
}

/** The global hook the marked line in FACESession::SendVRSubscriptions declares and calls (no include line in Thwargle's file): the
 *  Health Bars' bit 8 and Scrolling Combat Text's bit 1. */
uint32 PersonalHealthBarsSubscription(bool bHeadset, uint32 ServerCapabilities);

/** All bars in one leaf widget over the whole viewport; it takes no clicks. */
class SPersonalHealthBars : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalHealthBars) {}
	SLATE_END_ARGS()

	struct FShown
	{
		int32 Guid = 0;
		float Share = 1.f;
		/** The image's top left in pixels from the widget's top left. */
		FIntPoint TopLeft = FIntPoint::ZeroValue;
		/** The anchor: the creature's top centre, pixels. */
		FVector2D Anchor = FVector2D::ZeroVector;
		float DistanceM = 0.f;
	};

	void Construct(const FArguments& InArgs);

	/** Tests: draw these instead of the game's (unset: the game's, collected every frame). */
	void SetBarsForTests(TOptional<TArray<FShown>> Bars);
	const TArray<FShown>& GetShown() const { return Shown; }
	/** Microseconds spent collecting and painting, averaged over the last second, and the bars then. */
	double GetAverageMicroseconds() const { return AverageMicroseconds; }
	/** The marked monsters as the last frame saw them (for the log). */
	const TArray<PersonalHealthBars::FCandidate>& GetCandidates() const { return LastCandidates; }
	double GetCandidatesTime() const { return LastCandidatesTime; }
	bool GetCandidatesAllCurrent() const { return bLastAllCurrent; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

private:
	void Collect();

	TOptional<TArray<FShown>> TestBars;
	TArray<FShown> Shown;
	mutable double SpentSeconds = 0.0;
	double WindowStart = 0.0;
	int32 WindowFrames = 0;
	double AverageMicroseconds = 0.0;
	TSet<int32> LastGuids;
	TArray<PersonalHealthBars::FCandidate> LastCandidates;
	double LastCandidatesTime = 0.0;
	bool bLastAllCurrent = false;
};
