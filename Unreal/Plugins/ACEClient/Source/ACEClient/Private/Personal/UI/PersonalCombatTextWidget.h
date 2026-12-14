#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Widgets/SLeafWidget.h"

class SConstraintCanvas;
class SPersonalCombatText;

/**
 * New interface: Scrolling Combat Text, the drawing (the entries come from PersonalCombatText). One leaf widget over the whole viewport
 * in the new interface's window layer, beside the health bars', taking no clicks. While there are no entries it paints nothing and does
 * not tick.
 * - The start point: the health bars' anchor (PersonalCreatureWatch, the top of the selection sphere). Just above the bar when Health
 *   Bars Above Mobs shows one for that monster, else just above the selection brackets' box. The player's: above the character's head.
 * - Entries follow the monster; from its death (dying, a corpse, gone) they stay where it stood until they fade. Hidden past 50 m;
 *   Hide UI and the new interface off hide the layer.
 * - The look (style 2 of the mock-up, Mockups_2026-12-12_damage_numbers_2.py): Quattrocento Bold. The face one even run from a light
 *   gold at the top of the glyphs to a deep gold at their foot (gvbz's choice 1, Smooth, of Mockups_2026-12-13_combat_text_gradient.py:
 *   one band per pixel row, each the face clipped to its row), with a dark edge and a soft shadow; a critical hit larger, orange to red, with a soft glow; Evade and Resist in small
 *   capitals, the same gold, smaller; the player's numbers in red. No texture, no font material.
 * - Over the world, the text does not scale with the interface (gvbz, 2026-12-13): at every Interface Scale it is drawn as at 100%
 *   (DrawStep), so the console values (size, crit, rise) are screen pixels.
 */
namespace PersonalCombatTextView
{
	/** The step the text is drawn at, whatever Interface Scale is: sizes, edge, glow, rise, line spacing and gaps. */
	inline constexpr int32 DrawStep = 100;
	/** The gap between the start point and the bar or the brackets' box, css px. */
	inline constexpr float GapCss = 4.f;

	/** The top of the digits and capitals above the baseline, a share of the size (Quattrocento Bold, measured in the test pictures: 19
	 *  rows at 28 px, 28 at 42, 10 at 15): where the run starts. It ends at the baseline. */
	inline constexpr float GlyphTopShare = .68f;

	struct FLook
	{
		/** The run's ends: the top of the glyphs and their foot (the baseline). */
		FColor Top;
		FColor Bottom;
		FLinearColor Edge;
		FLinearColor Glow;
		/** The dark edge's width, css px. */
		float StrokeCss = 2.f;
		bool bGlow = false;
		/** Letter spacing (thousandths of an em) and capitals: the words. */
		int32 LetterSpacing = 0;
		bool bCapitals = false;
	};
	FLook LookOf(PersonalCombatText::EStyle Style);

	/**
	 * The start point's foot in pixels: above the bar (its image's top) when one shows, else above the brackets' box (the anchor less the
	 * brackets' size). The player: above the anchor.
	 */
	float StartBottomPx(float AnchorY, bool bPlayer, TOptional<int32> BarTopPx, float BracketPx, int32 Step);

	/** On the new interface's window layer, beside the health bars (null: taken off). */
	void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer);
	TSharedRef<SPersonalCombatText> Widget();
	/** Logout, tests: the frozen anchors and the test entries forgotten. */
	void Reset();
}

class SPersonalCombatText : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalCombatText) {}
	SLATE_END_ARGS()

	struct FShown
	{
		FString Text;
		PersonalCombatText::EStyle Style = PersonalCombatText::EStyle::Damage;
		/** The text's centre and foot, pixels from the widget's top left. */
		float X = 0.f;
		float Bottom = 0.f;
		float Alpha = 1.f;
		int32 Target = 0;
		/** The entry's serial (0: a test's). */
		int64 Serial = 0;
	};

	void Construct(const FArguments& InArgs);
	/** An entry came: tick from now on (until the entries are gone). */
	void Wake();
	bool IsAwake() const { return bAwake; }

	/** Tests: draw these instead of the game's (unset: the game's, collected every frame while there are entries). */
	void SetShownForTests(TOptional<TArray<FShown>> Items);
	const TArray<FShown>& GetShown() const { return Shown; }
	void ForgetPainted() { Painted.Reset(); }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

private:
	void Collect();
	void Sleep();

	TOptional<TArray<FShown>> TestShown;
	TArray<FShown> Shown;
	/** The entries already logged as painted (the places above the monsters are kept in PersonalCombatText). */
	mutable TSet<int64> Painted;
	bool bAwake = false;
};
