#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "CoreMinimal.h"
#include "Personal/PersonalFarLights.h"

class FAutomationTestBase;

/**
 * The light range (plan 67, section 3.3): one of each far light kind, built by the client as in the world, seen near (the client's
 * own object, flame and point light, inside the flame's cut), just past the cut (the far light alone), at 300 m and at 1 km, at night
 * through the game's post-processing with a fixed exposure; and three towns at night and at midday. Writes a table, a header with
 * every setting, a crop per kind and view and the town pictures. Test code: it changes nothing a player sees.
 */
namespace PersonalLightRange
{
	/** The views of a kind, in the table's order. */
	enum class EView : uint8 { Near, PastCut, At300, At1000 };
	inline constexpr int32 Views = 4;
	inline const TCHAR* ViewName(EView View)
	{
		switch (View)
		{
		case EView::Near: return TEXT("near");
		case EView::PastCut: return TEXT("past_cut");
		case EView::At300: return TEXT("300m");
		default: return TEXT("1km");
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
		/** The color of all its light together, at full level. */
		FLinearColor Color = FLinearColor::Black;
	};
	FSeen Measure(TConstArrayView<FLinearColor> Pixels, int32 Width, float MetersAPixel);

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
	};
	/** The command line's: -LightRangeOut=, -LightRangeCommit=, -LightRangeSet=, -LightRangeKinds=<n> (the first n kinds), -LightRangeNoTowns. */
	FOptions OptionsFromCommandLine();

	/** One run of the range. Test: for errors and notes. Returns false when the scene could not be built. */
	bool Run(FAutomationTestBase& Test, const FOptions& Options);
}
#endif
