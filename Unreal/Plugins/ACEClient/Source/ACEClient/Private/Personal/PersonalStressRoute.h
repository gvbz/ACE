#pragma once

#include "CoreMinimal.h"

/**
 * The stress route: a fixed run through heavy landblocks, then stands in front of crowds, with every frame's times. For measuring;
 * nothing runs until personal.StressRoute.Run. The parts here have no state and are tested by ACE.Personal.StressRoute.
 * Places are meters from the west and the south edge of the world: X east, Y north.
 */
namespace PersonalStressRoute
{
	constexpr double BlockMeters = 192.;

	struct FPoint
	{
		FVector2D Place = FVector2D::ZeroVector;
		/** Of the ground, in meters. */
		double Height = 0.;
		/** The stretch that starts here; it is a leg of the table. */
		FString Stretch;
	};
	/** A place to stand at after the run. */
	struct FPen
	{
		FString Name;
		uint32 Cell = 0;
		FVector Place = FVector::ZeroVector;
		double Seconds = 0.;
	};
	struct FRoute
	{
		TArray<FPoint> Points;
		TArray<FPen> Pens;
		/** The way along the points to each of them. */
		TArray<double> At;

		double Length() const { return At.IsEmpty() ? 0. : At.Last(); }
		FVector2D PlaceAt(double Along) const;
		const FString& StretchAt(double Along) const;
		/** The nearest place on the route between From and From + Ahead, as the way along it; how far off in OutAway. */
		double Nearest(const FVector2D& Place, double From, double Ahead, double& OutAway) const;
		/** How many landblock borders the line of the route crosses. */
		int32 Crossings() const;
	};
	/** "point <east> <north> <height> <stretch>" and "pen <name> <cell> <x> <y> <z> <seconds>", split by tabs; '#' starts a comment. */
	bool Read(const FString& Text, FRoute& Out, FString& OutError);

	inline FIntPoint BlockOf(const FVector2D& Place) { return FIntPoint(FMath::FloorToInt32(Place.X / BlockMeters), FMath::FloorToInt32(Place.Y / BlockMeters)); }
	/** Degrees clockwise from north. */
	inline double Heading(const FVector2D& Way) { return FMath::RadiansToDegrees(FMath::Atan2(Way.X, Way.Y)); }
	/** The client's own @teleloc line for a place outdoors, facing Degrees clockwise from north. */
	FString Teleloc(const FVector2D& Place, double Height, double Degrees);

	/**
	 * Which way to turn, held like a key: 1 right, -1 left, 0 neither. A turn starts past StartDegrees and ends when the next frame
	 * would pass the heading. Error: degrees clockwise from the character's heading to the wanted one.
	 */
	int32 Turn(int32 Now, double Error, double DegreesNextFrame);

	enum class EFrame : uint8
	{
		Play,
		/** A loading screen or portal space: counted apart. */
		Loading
	};
	struct FFrameTimes
	{
		float Ms = 0.f, Game = 0.f, Render = 0.f, Rhi = 0.f, Gpu = 0.f;
		FVector2f Place = FVector2f::ZeroVector;
		uint16 Block = 0;
		EFrame Kind = EFrame::Play;
		uint8 Leg = 0;
	};
	struct FMark
	{
		int32 Frame = 0;
		FString Id;
	};
	/** The mark nearest to a frame, before or after it; null without marks. Marks are in the order of their frames. */
	const FMark* NearestMark(TConstArrayView<FMark> Marks, int32 Frame);

	struct FNumbers
	{
		int32 Frames = 0, Over20 = 0, Over50 = 0, OverTwice = 0, LoadingFrames = 0;
		double Seconds = 0., LoadingSeconds = 0., Median = 0., P99 = 0., P999 = 0., Worst = 0., MedianGame = 0., MedianRender = 0., MedianGpu = 0.;
		/** Indexes of the longest frames, longest first. */
		TArray<int32> WorstFrames;
	};
	/** The table's numbers over the frames Take says yes to. Loading frames are only counted. A percentile is the value at that rank. */
	FNumbers Measure(TConstArrayView<FFrameTimes> Frames, TFunctionRef<bool(const FFrameTimes&)> Take, int32 Worst = 10);
	double AtRank(TArray<float>& Values, double Share);
}
