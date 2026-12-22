#pragma once

#include "CoreMinimal.h"

class FACEDatDatabase;
class FACEDatTextureResolver;
struct FACEDatDecodedSurface;
struct FACEDatSetupModel;

/**
 * Far lights: the flame of a lit object, from the particle emitters of its default script. Where the client draws it, how far
 * its particles travel in their life, their size and the color of their picture. An own copy of the rules in
 * UACEScriptComponent (CreateEmitter, SpawnParticle, ApplyParticlePose); a test compares the places with the client's.
 * Meters; off the game thread.
 */
namespace PersonalFarLightsFlames
{
	/** Emitters this far apart, level, belong to one flame. */
	constexpr float JoinMeters = 1.f;
	/** A particle fainter than this is not counted as part of the flame. */
	constexpr float LowestOpacity = .1f;
	/** The client's flame cut when a particle model has no degrade distance of its own. */
	constexpr float DefaultReach = 100.f;

	/** One emitter, in the object's own space. */
	struct FEmitter
	{
		uint32 Id = 0;
		/** Where its particles are born: the part's resting frame and the hook's offset. */
		FVector3f Birth = FVector3f::ZeroVector;
		/** How far a particle moves while it shows: the part that turns with the object, and the part in the world's axes. */
		FVector3f LocalTravel = FVector3f::ZeroVector, GlobalTravel = FVector3f::ZeroVector;
		/** The particle picture's width and height at birth and where it stops showing, and how far from the birth place particles start. */
		float StartWidth = 0.f, StartHeight = 0.f, EndWidth = 0.f, EndHeight = 0.f, Spread = 0.f;
		/** How opaque a particle is at birth and where it stops showing. */
		float StartOpacity = 1.f, EndOpacity = 1.f;
		/** The picture's average color as drawn, at full level. Level: how much light the picture gives, 0 for one that is black (smoke), 1 for an even one at full level. */
		FLinearColor Color = FLinearColor::White;
		float Level = 1.f;
		/** The client makes a point light of it (PointLuminosity). */
		bool bPoint = false;
		/** A glow card the client replaces with a scene light from the setup's DAT light, on a placed object that has one (IsFixtureHalo in UACEScriptComponent, client v187). */
		bool bFixture = false;
		float FixtureRadius = 0.f;
		/** Drawn additive or with a luminosity: a flame or a glow, not smoke. */
		bool bBright = false;
		/** It keeps emitting. */
		bool bLasting = false;
		/** How long a particle lives, in seconds; the picture's own luminosity and whether it is drawn additive; the particle type (1 to 12). */
		float Life = 0.f, Luminosity = 0.f;
		bool bAdditive = false;
		int32 Type = 1;
		/** The camera distance at which the client stops drawing it. */
		float Reach = DefaultReach;
	};

	/** A flame in the landblock's space. */
	struct FFlame
	{
		/** The middle of its base. */
		FVector3f Base = FVector3f::ZeroVector;
		/** Where it is brightest: the middle of what its emitters draw, each particle by its opacity along its way. For particles that stay in place, the emitter's own place. */
		FVector3f Core = FVector3f::ZeroVector;
		float Height = 0.f, Width = 0.f;
		/** Its emitters' colors by the light each gives. With none that gives any (bLit false) the DAT light's, set by PersonalFarLightsReach. */
		FLinearColor Color = FLinearColor::White;
		bool bLit = true;
		/** One of the object's emitters makes a point light. */
		bool bPoint = false;
		/** One of them is a card the client replaces with the setup's light: the object's bright center near by is that light. Its radius in meters. */
		bool bFixture = false;
		float FixtureRadius = 0.f;
		float Reach = DefaultReach;
		/** How many emitters it is made of. */
		int32 Emitters = 0;
		/**
		 * The lit width of its glow: the largest of its emitters whose particles stay in place and keep their size (the soft round
		 * picture around a lamp or a brazier), and how opaque that is drawn. 0: it has none, only tongues of flame.
		 */
		float Glow = 0.f, GlowOpacity = 1.f;
	};

	/** A color with its largest part at 1; white for none. */
	inline FLinearColor FullLevel(const FLinearColor& Color)
	{
		const float Level = FMath::Max3(Color.R, Color.G, Color.B);
		return Level > 1.e-4f ? FLinearColor(Color.R / Level, Color.G / Level, Color.B / Level) : FLinearColor::White;
	}
	/** The luminosity an emitter's point light is made from, by its decoded picture; 0 for none (UACEDatSubsystem::TryEstimateGfxLight, client v185). */
	float PointLuminosity(const FACEDatDecodedSurface& Picture);
	/** The emitters the client creates for a setup's default script, in the script's order. */
	void ReadEmitters(const FACEDatDatabase& Portal, FACEDatTextureResolver& Textures, const FACEDatSetupModel& Setup, TArray<FEmitter>& Out);

	/**
	 * Whether an emitter looks like fire or light, for an object with no DAT light (client v185's DAT files, 161 setups looked at):
	 * bright (additive or luminous) and lasting; its picture gives some light (FireLevel: black smoke gives none) and shows
	 * (LowestOpacity or more at some age); it has a color (FireColor or more of saturation: white is smoke, mist, steam and the
	 * spray of a waterfall); and its particles are as large as a flame or a glow, FireWidthLow to FireWidthHigh meters at their
	 * largest (smaller are motes, sparkles, fireflies and a fountain's drops; larger are sheets of fog). Dust is not bright; a
	 * burst of sparks does not last. And its particles stay together: a flame more than FieldWide times as wide as its largest
	 * particle is a field of them (falling petals, drifting lights), not a flame (PlaceAll).
	 */
	constexpr float FireLevel = .004f, FireColor = .35f, FireWidthLow = .35f, FireWidthHigh = 12.f, FieldWide = 3.25f;
	/** How much color a picture's color has: 0 for white or grey, 1 for a pure one. */
	inline float Saturation(const FLinearColor& Color)
	{
		const float Most = FMath::Max3(Color.R, Color.G, Color.B);
		return Most > 1.e-4f ? (Most - FMath::Min3(Color.R, Color.G, Color.B)) / Most : 0.f;
	}
	bool IsFire(const FEmitter& Emitter);
	/**
	 * The flames of an object with no light, from its fire emitters alone: emitters within JoinMeters of each other, level, are
	 * one flame, by the rules of Place. Empty when it has none.
	 */
	void PlaceAll(TConstArrayView<FEmitter> Emitters, const FVector3f& Origin, const FQuat4f& Rotation, TArray<FFlame>& Out);

	/**
	 * The flame of one light of an object at Origin and Rotation. The emitter rule: of the bright lasting emitters (all lasting
	 * ones when none is bright, all when none lasts) the one born nearest the light is the anchor; every one within JoinMeters of
	 * it, level, is joined: the lowest base, the highest tip, the widest width, the colors by the light each gives. False without emitters.
	 */
	bool Place(TConstArrayView<FEmitter> Emitters, const FVector3f& LightOrigin, const FVector3f& Origin, const FQuat4f& Rotation, FFlame& Out);
}
