#pragma once

#include "CoreMinimal.h"

class IConsoleVariable;
class USpotLightComponent;

/**
 * Far lights: how far the client's own near lights reach outdoors. Two systems of the client light the ground at night: the
 * pooled point lights of flames and lamps (UACEEffectLightSubsystem: ace.FXLightMaxDistance and ace.FXLightBudget, the nearest
 * to the camera first), and a shadowed spot light in each door of a building's room (AACEEnvCellActor, 40 m from the camera, no
 * limit to their number). Near Light Distance and Near Light Count are put into the first, Door Light Distance into the second,
 * and taken back in a dungeon, in a room with no view outside and with the far lights off. Outdoors the lamps' count is Near
 * Light Count alone; the video option Effect light limit is the count where the client's values apply. Of a door's light only the
 * distance is set, faded as the client fades it: full to half of it, gone at its end. Its shadow, cone, strength and radius are
 * the client's at every distance and hour, and the doors have no count. Game thread.
 */
namespace PersonalFarLightsNear
{
	constexpr float DistanceLow = 25.f, DistanceHigh = 200.f;
	constexpr int32 CountLow = 8, CountHigh = 64;
	/** The client's own distance for a door's light and the fade before it, in Unreal units (AACEEnvCellActor::LoadEnvCell). */
	constexpr float DoorDistance = 4000.f, DoorFade = 2000.f;
	/** Door Light Distance in meters: from the client's own. */
	constexpr float DoorDistanceLow = 40.f, DoorDistanceHigh = 100.f;
	/** The point lights fade over this last share of their distance (UACEEffectLightSubsystem, DistanceFade). */
	constexpr float FadeShare = .2f;
	/** An emitter whose picture has less luminosity gets no point light (UACEScriptComponent::TickParticleLights). */
	constexpr float LowestLuminosity = .05f;

	/** How much of a point light's strength is left at a distance from the camera: the client's own curve. Both in one unit. */
	inline float Fade(float Distance, float End)
	{
		return End > 0.f ? 1.f - FMath::SmoothStep((1.f - FadeShare) * End, End, Distance) : 0.f;
	}
	/**
	 * The engine leaves out a light that is small on the screen (r.MinScreenRadiusForLights, 0.03): a lamp's, 4.8 m in radius, past
	 * about 146 m, nearer with a wide view. What it has to be for such a light to be whole to Distance meters, with half as much to spare.
	 */
	inline float ScreenRadius(float Distance) { return .9f * 4.8f / (1.5f * FMath::Max(Distance, 1.f)); }
	/** Where the client's point lights end now, in Unreal units: the variable, and 15 m with Dynamic lights on Low. */
	float PointEnd();

	/** The client's variables and door lights while they have the far lights' values. */
	class FReach
	{
	public:
		/** Each frame outdoors. Distance and Count: the lamps'. Distances in meters. */
		void Apply(const UWorld& World, float Distance, int32 Count, float DoorLightDistance, float WorldScale);
		/** Back to the client's values. */
		void Release();
		bool IsApplied() const { return bApplied; }
		/** The doors' lights that have the far lights' distance now. */
		int32 Doors() const { return Held.Num(); }
	private:
		/** A variable of the client with another value in it. A value the client or the console sets meanwhile becomes the one it gets back. */
		struct FHeld
		{
			IConsoleVariable* Variable = nullptr;
			float Client = 0.f, Written = 0.f;
			bool bHeld = false;
			void Hold(const TCHAR* Name, TFunctionRef<float(float Client)> Value);
			void Release();
		};
		void ApplyDoors(const UWorld& World, float Distance);
		FHeld Distances, Budget, Small;
		/** The doors' lights, as of the last look at them. */
		TArray<TWeakObjectPtr<USpotLightComponent>> Held;
		double NextDoors = 0.;
		float DoorsAt = 0.f;
		int32 Option = -1;
		bool bApplied = false;
	};
}
