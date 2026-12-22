#pragma once

#include "CoreMinimal.h"

class UACEScriptComponent;

/**
 * Far lights: the handoff between a far light and the client's own flame. One share for each lit object: the near share, 0 while
 * the far light stands alone and 1 while the client's flame does. The far light is drawn at one less the share and the client's
 * flame and point light at the share, so the two together stay the same. The share follows the distance over Handoff Band while
 * the client can draw the flame; where the flame comes in or goes out inside the band (a late load, a teleport), it moves over
 * Handoff Time. The far light's core has a share of its own (NearCore): a lamp's bright center near by is the client's scene light
 * on its model, which not every lamp gets (Near Light Count), so the core goes as that light comes. Every other flame's core goes with it. The far lights subsystem works the shares out; the client's script component only reads its own
 * (UACEScriptComponent::PersonalFlameShare). Game thread.
 */
namespace PersonalFarLightsHandoff
{
	/** A share this small asks the client to draw the flame, and shows nothing yet. */
	constexpr float Waking = 1.e-3f;
	/** Objects are found by their place within this, in Unreal units. */
	constexpr double SamePlace = 30.;

	/** The near share by distance: 1 a band before the cut and nearer, 0 at the cut and beyond. */
	inline float Near(float Distance, float Cut, float Band)
	{
		return 1.f - FMath::SmoothStep(FMath::Max(Cut - FMath::Max(Band, .01f), 0.f), FMath::Max(Cut, .01f), Distance);
	}
	/** A share one step nearer its target: no more than the whole of it in Time seconds. */
	inline float Toward(float Share, float Target, float Seconds, float Time)
	{
		const float Most = Time > 0.f ? FMath::Max(Seconds, 0.f) / Time : 1.f;
		return FMath::Clamp(Share + FMath::Clamp(Target - Share, -Most, Most), 0.f, 1.f);
	}
	/**
	 * The share after Seconds. bDrawable: the client has the object and can draw its flame (loaded, shown, its script running).
	 * bDrawing: it draws the flame now. A flame that can be drawn and is not yet is asked for with Waking, and the share waits.
	 */
	inline float Advance(float Share, bool bDrawable, bool bDrawing, float Distance, float Cut, float Band, float Seconds, float Time)
	{
		const float Target = bDrawable ? Near(Distance, Cut, Band) : 0.f;
		if (Target > 0.f && !bDrawing) return FMath::Max(Share, Waking);
		return Toward(Share, Target, Seconds, Time);
	}
	/**
	 * The core's near share. bPoint: the object is a lamp or torch whose glow card the client replaces with a scene light from its setup
	 * (client v187), which is then its bright center; without one the core goes with the flame, which has its own.
	 * bLit: that light is on now. Left: how much of it its distance leaves (PersonalFarLightsNear::Fade). A light that comes or goes
	 * at once (the count) moves the core over Handoff Time.
	 */
	inline float NearCore(float Core, float Share, bool bPoint, bool bLit, float Left, float Seconds, float Time)
	{
		return bPoint ? Toward(Core, bLit ? Share * FMath::Clamp(Left, 0.f, 1.f) : 0.f, Seconds, Time) : Share;
	}
	/** What is left for the far light. */
	inline float Far(float Share) { return 1.f - FMath::Clamp(Share, 0.f, 1.f); }
	/** The far light's share as the mesh carries it: all of it until the client's flame is drawn. */
	inline float FarLight(float Share) { return Share <= Waking ? 1.f : Far(Share); }

	/** A landblock object's script component makes itself known (UACEScriptComponent, when it is set up). */
	void Register(UACEScriptComponent& Component);
	/** The known component of the object of Setup at a place (Unreal units), or null. */
	UACEScriptComponent* Find(const FVector& PlaceUnits, uint32 Setup);
	/** Called with each component as it makes itself known, so its share is set before its first flame is drawn. One listener: the far lights subsystem. */
	void Listen(const void* Owner, TFunction<void(UACEScriptComponent&, const FVector& PlaceUnits)> Heard);
	void StopListening(const void* Owner);
	/** Whether the client can draw the component's flame, and whether it does. A lamp whose glow card the client replaces with a scene light (client v187) is drawn by that light. */
	void State(const UACEScriptComponent& Component, bool& bOutDrawable, bool& bOutDrawing);
	/** Sets a component's share. From 0 to more, the component is woken so it draws its flame in this frame. */
	void SetShare(UACEScriptComponent& Component, float Share);
	/** Gives a component back to the client: its flame is cut at its own distance, at once, as without far lights. */
	void Release(UACEScriptComponent& Component);
}
