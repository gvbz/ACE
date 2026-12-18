#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Fixed Shadows: what casts a shadow and how far shadows reach no longer change with the camera. Casters are measured
 * from the player, trees and rocks cast whenever they are loaded, and the sun's shadow maps have one fixed range.
 * Only at Shadows High and Cinematic; at the other levels, and with the option off, everything is the client's.
 */
namespace PersonalShadows
{
	/** Option row PersonalFixedShadows: the Fixed Shadows check box. Also personal.Shadows.Fixed. */
	inline constexpr const TCHAR* OptionKey = TEXT("PersonalFixedShadows");

	/** The option, and not Classic rendering. */
	bool IsOn();
	/** On, and Shadows at High or Cinematic. */
	bool IsActive();
	/** sg.ShadowQuality: 0 Off, 1 Low, 2 Medium, 3 High, 4 Cinematic. */
	inline bool IsActiveAt(bool bOn, int32 ShadowQuality) { return bOn && ShadowQuality >= 3; }

	/** personal.Shadows.Range (300 to 3000 m), in cm. */
	float RangeCm();
	/** personal.Shadows.Exponent, 1 to 5. */
	float Exponent();

	/** Where the client measures its shadow casters from: the player, or the camera as before when not active. */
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
	/** Keeps the client's values while the feature's own are on the light, to put them back. */
	class FLayoutKeeper
	{
	public:
		/** The values the light should have now. Current is what it has. */
		FLayout Next(const FLayout& Current, bool bActive, const FLayout& Own);
		void Reset() { bHolding = false; }
	private:
		bool bHolding = false;
		FLayout Client, Written;
	};
}
