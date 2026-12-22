#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "CoreMinimal.h"
#include "Personal/PersonalFarLights.h"

class FAutomationTestBase;

/**
 * The light range (plan 67, section 3.3): one of each far light kind, built by the client as in the world, seen near (the client's
 * own object, flame and point light, inside the flame's cut), just past the cut (the far light alone), at 300 m, 1 km, 3 km and at the
 * far terrain's reach, at night through the game's post-processing, exposure and anti-aliasing; the match view: the client's light
 * alone and the far light alone from one camera at the cut; the handoff sequence: frames through the handoff band with both as the
 * game mixes them; and three towns at night and at midday. Writes a table, a header with every setting, a crop per kind and view and
 * the town pictures. The measures leave the ground out: it is hidden for them, and what stands behind the light is taken away. Test
 * code: it changes nothing a player sees.
 */
namespace PersonalLightRange
{
	/** The views of a kind, in the table's order. */
	enum class EView : uint8 { Near, PastCut, At300, At1000, At3000, AtReach, MatchNear, MatchFar };
	inline constexpr int32 Views = 8;
	/** The far terrain's largest reach (Far Terrain Radius 96), in meters. */
	inline constexpr float ReachMeters = 96.f * 192.f;
	inline const TCHAR* ViewName(EView View)
	{
		switch (View)
		{
		case EView::Near: return TEXT("near");
		case EView::PastCut: return TEXT("past_cut");
		case EView::At300: return TEXT("300m");
		case EView::At1000: return TEXT("1km");
		case EView::At3000: return TEXT("3km");
		case EView::AtReach: return TEXT("reach");
		case EView::MatchNear: return TEXT("match_near");
		default: return TEXT("match_far");
		}
	}

	/** How a kind is hosted: the client's object at a place of its own, a real opening of its building, or not at all (listed). */
	enum class EHost : uint8 { Object, Room, None };

	/** A kind of the far lights' table and where the range takes it from. */
	struct FPlanned
	{
		int32 Kind = INDEX_NONE;
		EHost Host = EHost::None;
		/** Index into the index's Lights (Object) or Openings (Room). */
		int32 Item = INDEX_NONE;
		/** Why it is not hosted. */
		FString Reason;
	};
	/** Every kind of the index, in its order, with its host or the reason it has none. RoomLights: the set openings are lit by (1 or 2). */
	TArray<FPlanned> Plan(const PersonalFarLights::FIndex& Index, int32 RoomLights);

	/** What a picture shows of one light, measured on a crop around it. Levels are the displayed linear light (after the tone curve). */
	struct FSeen
	{
		/** The mean of the five brightest pixels' largest channel. */
		float Peak = 0.f;
		/** Radii, as circles of the same area, of what is over half, a tenth and a thirtieth of the peak, in meters at the light's distance. */
		float Half = 0.f, Tenth = 0.f, Thirtieth = 0.f;
		/** The mean level between a thirtieth and half of the peak (decision 26's halo brightness). */
		float HaloLevel = 0.f;
		/** All the crop's light: the sum of each pixel's mean channel. */
		double Sum = 0.;
		/** The middle of what is over half of the peak, across and up from the picture's middle, and how much higher than wide that part is. */
		float Side = 0.f, Up = 0.f, Tall = 1.f;
		/** The light within a few pixels of the picture's middle, and its color. */
		double Close = 0.;
		FLinearColor CloseColor = FLinearColor(0.f, 0.f, 0.f, 0.f);
		/** The color of all its light together, at full level. */
		FLinearColor Color = FLinearColor::Black;
	};
	/** Background: the same view without the light, taken away first; empty for none. The areas are counted on the picture enlarged four times, so that a light of a few pixels has a size between whole pixels. */
	FSeen Measure(TConstArrayView<FLinearColor> Pixels, int32 Width, float MetersAPixel, TConstArrayView<FLinearColor> Background = TConstArrayView<FLinearColor>());

	/** A run's options. Out: the run folder; empty runs nothing. */
	struct FOptions
	{
		FString Out;
		/** Written into the header. */
		FString Commit;
		/** Only these kinds (by index into the index's Kinds); empty: all. */
		TArray<int32> Only;
		/** Values changed for the run: "personal.FarLights.<name>=<value>" or "kind:<setup hex>[r]:<field>=<value>", separated by ';'. */
		FString Set;
		bool bTowns = true;
		/** Only three kinds: the first hosted as an object with a flame, as an object with none, and at an opening. */
		bool bSample = false;
		/** Only these setups (outdoor kinds), each near view also probed at several distances and frame counts into probe.tsv. */
		TArray<uint32> Probe;
		/** Only the kinds of these setups, without the probe's pictures (-LightRangeSetups=, hexadecimal, commas). */
		TArray<uint32> Setups;
		/** The handoff sequence of every kind that hands off, into sequence.tsv. */
		bool bSequence = false;
		/** Works out each kind's values from its near light (Fit), draws the far views with them, and writes them to fit.tsv and FarLights_fit.json. */
		bool bFit = false;
		/** The scene light behind the lights (-LightRangeBehind=), to compare with a place whose ground is brighter than the usual night; below 0: the usual. */
		float Behind = -1.f;
		/** The scene's exposure (-LightRangeExposure=), to check it against far lights in the client; 0: the usual. */
		float Exposure = 0.f;
		/** The view's width in degrees (-LightRangeView=); 0: 90. WindowView: as many pixels to a meter as in a window of 3440 x 1440 with the game's own view, for lights of a pixel or two. */
		float View = 0.f;
		static constexpr float WindowView = 66.7f;
		/** Only the kinds whose place in the table leaves Part when divided by Parts: a run in several processes. */
		int32 Part = 0, Parts = 1;
		/** Only these setups (outdoor kinds) at a real place each, from where a character of the client can stand, into places.tsv: to compare with the client. */
		TArray<uint32> Places;
		/** An earlier run's real_places.tsv: the same places again. */
		FString PlacesFrom;
	};
	/** The command line's: -LightRangeOut=, -LightRangeCommit=, -LightRangeSet=, -LightRangeKinds=<n> (the first n kinds), -LightRangeNoTowns, -LightRangeSequence, -LightRangePart=<i>/<n>, -LightRangePlaces=<setups>. */
	FOptions OptionsFromCommandLine();

	/** One run of the range. Test: for errors and notes. Returns false when the scene could not be built. */
	bool Run(FAutomationTestBase& Test, const FOptions& Options);
}
#endif
