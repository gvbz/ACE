#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Widgets/Layout/SDPIScaler.h"

/**
 * New interface: the Interface Scale setting, any whole percent from 80 to 120 (plan 48, 2026-12-11; it was 80, 100, 120, 140, 160).
 * - Saved as the option PersonalInterfaceScale. With no saved value (first start), the step comes from the monitor's height:
 *   up to 900 pixels 80%, up to 1200 100%, taller 120%; then it is saved. A saved 140 or 160 reads as 120 (and is saved as such at
 *   the next change); the option's own range in ACERuntimeOptions stays 80 to 160.
 * - personal.InterfaceScale <80-120> sets the step for this run without saving it; 0 follows the option again.
 * - The new pieces are drawn at exactly the step in physical pixels, whatever Desktop UI Scale is: each piece sits in an
 *   SPersonalUIScaler, whose factor is step / 100 / the scale Slate already applies (Desktop UI Scale and the Windows scale).
 *   Inside it a size of N physical pixels is N / (step / 100) Slate units (Units).
 */
namespace PersonalUIScale
{
	inline constexpr const TCHAR* OptionKey = TEXT("PersonalInterfaceScale");

	/** The first-start rule. */
	int32 StepForScreenHeight(int32 Height);
	/** The nearest step: the nearest whole percent, 80 for anything lower, 120 for anything higher (100 for a value that is not finite). */
	int32 NearestStep(float Percent);
	/** A whole percent from 80 to 120. */
	bool IsStep(int32 Value);
	/**
	 * The Shortcut Menu's own rule (its pieces' textures at its own scale, as before plan 48): the nearest of the baked sets 80, 100,
	 * 120, 140 and 160, rounded to 20 (80 for anything lower, 160 for anything higher).
	 */
	int32 NearestTextureSet(float Percent);

	/**
	 * The active step: a test override, then personal.InterfaceScale, then the option (100 until the first start is resolved). The option
	 * is read from the settings file at most once a frame (frame cost, 2026-12-03), and again after Save, Update and the test calls.
	 */
	int32 Step();
	/** Tests: how many times the option has been read from the settings file for Step() and SavedStep(). */
	int32 OptionReadsForTests();
	/** Where the active step comes from: option, console, first start, test. */
	FString Source();
	inline float Factor() { return Step() / 100.f; }

	bool HasSavedValue();
	int32 SavedStep();
	/** Saves a step as the option. */
	void Save(int32 Step);
	/** Plan 48: the first-start step for the screen as Update last saw it (100 before a height is known). */
	int32 DefaultStep();
	/** Plan 48: Config's Defaults: saves DefaultStep. True when the option changed. */
	bool SetDefault();

	/**
	 * Once per tick from the new interface's subsystem: resolves the first start when there is no saved value and the screen
	 * height is known (ScreenHeight > 0), then logs and broadcasts a change of the active step:
	 * PersonalUI: Interface Scale <step>% (<source>).
	 */
	void Update(int32 ScreenHeight);
	/** Broadcast after the active step changed (the style set has already switched to it). */
	FSimpleMulticastDelegate& OnChanged();

	/** Tests: a step that wins over everything (0 removes it). Broadcasts like a change, without the log line. */
	void SetTestStep(int32 Step);
	/** Tests: forget what Update last saw, so the next Update logs again. */
	void ResetForTests();

	/** Physical pixels to Slate units inside a piece's scaler, at the active step. */
	inline float Units(int32 Px) { return Px / Factor(); }
	inline float Units(PersonalUISizes::ESize Size) { return Units(PersonalUISizes::Px(Size, Step())); }
	inline int32 Px(PersonalUISizes::ESize Size) { return PersonalUISizes::Px(Size, Step()); }
	/** Slate units (inside the scaler) up to the next whole physical pixel. */
	inline float SnapUnitsUp(float InUnits) { return FMath::CeilToFloat(InUnits * Factor() - 0.01f) / Factor(); }
}

/**
 * Puts its content at exactly the Interface Scale step in physical pixels. The factor is step / 100 divided by the layout scale
 * Slate already applies above it (Desktop UI Scale with the Windows scale in the game, or a test's own scaler), so the pieces
 * do not change size with Desktop UI Scale.
 */
class SPersonalUIScaler : public SDPIScaler
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIScaler)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;

	/** The factor under a given outer scale. */
	static float FactorFor(float OuterScale);

protected:
	virtual float GetRelativeLayoutScale(int32 ChildIndex, float LayoutScaleMultiplier) const override;
};
