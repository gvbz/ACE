#pragma once

#include "CoreMinimal.h"

class IConsoleVariable;
class USpotLightComponent;

/**
 * How far the client's own near lights reach, all of it measured from the character. Two systems of the client light the ground
 * at night: the pooled point lights of flames and lamps (UACEEffectLightSubsystem: ace.FXLightMaxDistance and ace.FXLightBudget,
 * the nearest first), and a shadowed spot light in each door of a building's room (AACEEnvCellActor, 40 m, no limit to their
 * number). With the far lights on and outdoors, Near Light Distance and Near Light Count are put into the first; in a dungeon, in a
 * room with no view outside and with the far lights off the client's own apply to it. Door Light Distance (80 m by default) is the
 * second's in every case.
 * Outdoors the lamps' count is Near Light Count alone; the video option Effect light limit is the count where the client's apply.
 *
 * Two limits are the engine's, which measures them from the view, so they are handled here whether the far lights are on or off.
 * A door's light: its draw distance is opened once, and its strength follows the character's distance with the client's fade, over
 * the last 20 m. Its shadow, cone and radius are the client's, and the doors have no count. A light that is small on the screen:
 * the limit is worked out with the camera's distance from the character added, outdoors, in dungeons and in rooms with no view outside. Game thread.
 */
namespace PersonalFarLightsNear
{
	constexpr float DistanceLow = 25.f, DistanceHigh = 320.f;
	constexpr int32 CountLow = 8, CountHigh = 64;
	/** The client's own distance for a door's light and the fade at its end, in Unreal units (AACEEnvCellActor::LoadEnvCell). */
	constexpr float DoorDistance = 4000.f, DoorFade = 2000.f;
	/** Door Light Distance in meters: from the client's own. */
	constexpr float DoorDistanceLow = 40.f, DoorDistanceHigh = 100.f;
	/** Door Light Distance by default, in meters, with the far lights on or off. */
	constexpr float DoorLightDefault = 80.f;
	/** The point lights fade over this last share of their distance (UACEEffectLightSubsystem, DistanceFade). */
	constexpr float FadeShare = .2f;
	/** An emitter whose picture has less luminosity gets no point light (UACEScriptComponent::TickParticleLights). */
	constexpr float LowestLuminosity = .05f;

	/** How much of a point light's strength is left at a distance from the character: the client's own curve. Both in one unit. */
	inline float Fade(float Distance, float End)
	{
		return End > 0.f ? 1.f - FMath::SmoothStep((1.f - FadeShare) * End, End, Distance) : 0.f;
	}
	/** How much of a door light's strength is left at a distance from the character: the engine's own line for the client's fade. In Unreal units. */
	inline float DoorShare(float Distance, float End) { return FMath::Clamp((End - Distance) / DoorFade, 0.f, 1.f); }
	/**
	 * The engine leaves out a light that is small on the screen (r.MinScreenRadiusForLights, 0.03): a flame's, 4.8 m in radius, past
	 * about 146 m, nearer with a wide view. A lamp's scene light has its setup's radius (PersonalFarLights::FIndex::LeastFixture), so the
	 * smaller of the two counts. What it has to be for such a light to be whole to Distance meters, with half as much to spare.
	 */
	constexpr float FlameLight = 4.8f;
	inline float ScreenRadius(float Distance, float Radius = FlameLight) { return .9f * FMath::Min(Radius, FlameLight) / (1.5f * FMath::Max(Distance, 1.f)); }
	/** Where the client's point lights end now, in Unreal units: the variable, and 15 m with Dynamic lights on Low. */
	float PointEnd();

	/** The client's variables while they have the far lights' values, and the two limits that are the engine's. */
	class FReach
	{
	public:
		/** Each frame outdoors with the far lights on. Distance and Count: the lamps'. Distances in meters. */
		void Apply(const UWorld& World, float Distance, int32 Count, float DoorLightDistance, float WorldScale);
		/** The smallest radius of the lamps' scene lights, in meters, once the lights are read; 0: not known. */
		void SetLeastFixture(float Meters) { LampRadius = Meters > 0.f ? FMath::Min(Meters, FlameLight) : FlameLight; }
		/** Each frame otherwise: the client's own distances and count, the doors to DoorLightDistance meters from the character, and no lamp in reach left out for its size. */
		void ApplyClient(const UWorld& World, float DoorLightDistance, float WorldScale);
		/** Everything as the client made it, at the end. */
		void Release();
		/** The far lights' values are in the client's variables. */
		bool IsApplied() const { return bApplied; }
		/** The doors' lights whose strength is set here. */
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
		/** A door's light: the strength the client gave it, and the one written last. */
		struct FDoor
		{
			TWeakObjectPtr<USpotLightComponent> Light;
			float Client = 0.f, Written = 0.f;
		};
		void ReleaseVariables();
		/** The engine's limit for lights small on the screen, for lights up to Distance meters from the character. */
		void HoldSmall(const UWorld& World, float Distance, float WorldScale);
		/** Distance in Unreal units. */
		void ApplyDoors(const UWorld& World, float Distance);
		FHeld Distances, Budget, Small;
		/** The doors' lights, as of the last look for new ones. */
		TArray<FDoor> Held;
		double NextDoors = 0.;
		int32 Option = -1;
		float LampRadius = FlameLight;
		bool bApplied = false;
	};
}
