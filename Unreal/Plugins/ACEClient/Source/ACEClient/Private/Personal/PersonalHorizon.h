#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalFarTerrainBake.h"
#include <atomic>

/**
 * The terrain's horizon at every 24 m corner of the world: how high the land stands against the sky toward each of
 * 16 directions, and the distance that gives a point above the corner its own horizon. Direction 0 is east, then
 * counterclockwise.
 */
namespace PersonalHorizon
{
	constexpr int32 Dim = FPersonalFarTerrainBake::Dim;
	constexpr int32 Directions = 16;
	/** How far a ray looks, in cells: 11.5 km. */
	constexpr int32 RangeCells = 480;
	constexpr float CellMeters = 24.f;
	/** The tangent an angle byte of 255 means (63.4 degrees). The scale is linear. */
	constexpr float MaxTangent = 2.f;
	/** The stored distance is right for a point this many meters above the corner. */
	constexpr float FitHeight = 30.f;
	constexpr int32 PlaneBytes = Dim * Dim;

	using FCancel = std::atomic<bool>;

	struct FPoint
	{
		/** Tangent of the horizon's angle, never below 0. */
		float Tangent = 0.f;
		/**
		 * Meters: Tangent - FitHeight / Distance is the horizon's tangent seen from FitHeight above the corner. Between the
		 * point that sets Tangent and the one that sets the higher horizon. 0 when no land is higher than the corner.
		 */
		float Distance = 0.f;
	};

	/** The heights as floats: level 0 per corner, then the bake's smoothed levels. */
	class FHeights
	{
	public:
		/** Needs a bake with its height levels. */
		explicit FHeights(const FPersonalFarTerrainBake& Bake);

		/** Marches over every corner line to 32 cells, then over the smoothed levels. */
		FPoint Horizon(int32 X, int32 Y, int32 Direction) const;
		/**
		 * For tests: highest tangent toward a bearing, from a point Above meters over the corner, over the full-detail
		 * triangles to the edge of the world. Between two triangle edges the slope only rises or falls, so the edges give
		 * the exact value. Never below 0; a result below Floor only means "below Floor".
		 */
		double Exact(int32 X, int32 Y, double Radians, double Above, double Floor) const;
		float At(int32 X, int32 Y) const { return Level[0][X * Size[0] + Y]; }

	private:
		float Smooth(int32 L, float X, float Y) const;
		TArray<float> Level[4];
		int32 Size[4] = {};
		float MaxHeight = 0.f;
	};

	uint8 EncodeTangent(float Tangent);
	float DecodeTangent(uint8 Value);
	/** 255 * sqrt(24 m / distance), so near distances are finer: 24 m is 255, 1 km is 40, 11.5 km is 12. 0 is no horizon. */
	uint8 EncodeDistance(const FPoint& Point);
	/**
	 * 1 / distance in meters, 0 without a horizon. A point H meters above the ground has the horizon tangent - H * this.
	 * Right at the ground and at FitHeight; between them and higher up it is close.
	 */
	float DecodeInverseDistance(uint8 Value);

	/** One plane a direction, in texture order: Y (north) * Dim + X (east). False when cancelled. */
	bool Build(const FHeights& Heights, TArray<uint8>& OutTangents, TArray<uint8>& OutDistances, const FCancel* Cancel = nullptr);
	/**
	 * sin(horizon - slope) from the two tangents: the part of a direction's sky the land hides beyond the corner's own slope.
	 * A slope that falls away lowers nothing, and a horizon behind the corner's own plane hides nothing.
	 */
	float HiddenSky(float HorizonTangent, float SlopeTangent);
	/**
	 * Share of the sky dome (solid angle) the surrounding land leaves open, 255 = all of it, in texture order. From every plane
	 * of tangents, the ground as height indexes in texture order, and the 256 heights in meters.
	 */
	void BuildSky(const TArray<uint8>& Tangents, const TArray<uint8>& Ground, const TArray<float>& Heights, TArray<uint8>& Out);
}
