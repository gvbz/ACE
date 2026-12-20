#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Shadow casters and the sun's range. Always, at every Shadows level: casters are measured from the character, and the camera's
 * distance from the character is added to the range of the sun's shadow maps (PersonalLoadCenter).
 * At Shadows High and Cinematic, always (no option since 2026-12-20): trees and rocks cast whenever they are loaded, and the sun's
 * shadow maps have a longer range with an exponent of their own. At Low and Medium, and with Classic rendering, those are the client's.
 */
namespace PersonalShadows
{
	/** Shadows at High or Cinematic, and not Classic rendering. */
	bool IsActive();
	/** sg.ShadowQuality: 0 Off, 1 Low, 2 Medium, 3 High, 4 Cinematic. */
	inline bool IsActiveAt(int32 ShadowQuality, bool bClassic) { return !bClassic && ShadowQuality >= 3; }

	/** personal.Shadows.Range (300 to 3000 m), in cm. */
	float RangeCm();
	/** personal.Shadows.Exponent, 1 to 5. */
	float Exponent();

	/** Where the client measures its shadow casters from: the character, at every Shadows level; the camera without one. */
	FVector ReferencePoint(const UWorld* World, const FVector& Camera);
	/** Up to which distance trees and rocks cast: no limit, or the client's when not active. Asked for every landblock. */
	float FloraShadowDistCm(float ClientCm);

	/** The two values of the sun's shadow maps this feature sets. */
	struct FLayout
	{
		float RangeCm = 0.f;
		float Exponent = 0.f;
		bool operator==(const FLayout& Other) const = default;
	};
	/** Keeps the client's values while others are on the light, to go on from them and to put them back. */
	class FLayoutKeeper
	{
	public:
		/** The values the light should have now: Own while active, else the client's, with Added (cm) on the range. Current is what it has. */
		FLayout Next(const FLayout& Current, bool bActive, const FLayout& Own, float Added);
		void Reset() { bHolding = false; }
	private:
		bool bHolding = false;
		FLayout Client, Written;
	};
}
