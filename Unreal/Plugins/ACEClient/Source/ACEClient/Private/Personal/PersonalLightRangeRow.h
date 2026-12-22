#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalFarLights.h"

/**
 * Light range in the world (plan 69): every outdoor kind of far light once, on the flat sand of the test grounds, placed by the client and
 * by nothing else (personal.LightRange.Place, a development command; the server has no part in it). The kinds are grouped by where they
 * hand off, each group on an arc about a middle, so from the middle every light of it is as far away as its handoff: Inside is a point
 * before the band's near end, where the client's own lights are whole, and Past one just past the cut, where the far lights are. The math; no state.
 */
namespace PersonalLightRangeRow
{
	/** The sand: landblocks E4 to E7 east, EE to F4 north, at height 0, with nothing in them; 4 landblocks from the nearest of the server's test grounds. */
	constexpr int32 BlockX = 0xE4, BlockY = 0xEE;
	/** The lights' two lines from the south edge of that, in meters: the groups that hand off up to NearGroups meters, and the others behind them. */
	constexpr float NearLine = 560.f, FarLine = 1180.f, NearGroups = 130.f;
	/** Standing points, in meters from a group's middle: toward its lights, and away from them. */
	constexpr float InsideStep = 25.f, PastStep = 6.f;
	/** The most lights on one arc, half its angle in degrees, and the least room between two lights in meters. */
	constexpr int32 MostOnArc = 26;
	constexpr float HalfArc = 50.f, LeastRoom = 5.f;
	/** A light lower over its object's foot than this is lifted to it: the ground would hide it from far off. */
	constexpr float LowestLight = 1.5f;

	struct FPlaced
	{
		int32 Kind = INDEX_NONE;
		/** The world's meters; Z: the object's foot. */
		FVector Place = FVector::ZeroVector;
	};
	struct FGroup
	{
		FString Name;
		float Cut = 0.f;
		FVector2D Middle = FVector2D::ZeroVector, Inside = FVector2D::ZeroVector, Past = FVector2D::ZeroVector;
		TArray<FPlaced> Lights;
	};
	/** The groups for kinds with these cuts (0: not placed), nearest first; kinds keep the index's order within a group. */
	TArray<FGroup> Layout(TConstArrayView<float> Cuts);
	/** Where all of it is seen from: 300 m and 1 km south of the lights' middle. */
	FVector2D Viewpoint(float Away);
	/** The @teleloc line of a point of the sand, facing north. */
	FString Line(const FVector2D& Point);
}
