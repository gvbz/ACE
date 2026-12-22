#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalFarLightsFlames.h"
#include "Personal/PersonalFarLightsNear.h"
#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalFarLightsTable.h"
#include "Personal/PersonalWorldIndex.h"
#include "ProceduralMeshComponent.h"

class UMaterialInstanceDynamic;

/**
 * Far lights (plan 62): the world pack's lights as additive sprites in one mesh, past the distance where the client draws its
 * own flames. A sprite is a small bright core with a soft round halo around it, both about the same point, each with a strength and a
 * size of its own. For a light whose object has a flame the point is the flame's brightest, and the core is upright with the
 * flame's shape and color; another light's core is round, at its own place. A flame's far light and the client's own flame change
 * over by shares (PersonalFarLightsHandoff): the halo with the flame, a lamp's core with the scene light the client gives it, so a lamp
 * has its bright center at every distance. A room light shows at the openings it reaches, from the outside only; an outdoor object's light
 * that stands in a building's room is one too. Every light has a kind
 * (its object's setup, outdoors or in a room) with values of its own in the kind table (PersonalFarLightsTable).
 * The rules and the math; no state. Lengths are meters unless a name says otherwise; places are the world's: east, north, up
 * from landblock 0, 0.
 */
namespace PersonalFarLights
{
	constexpr float BlockMeters = 192.f;
	/** The bright core's radius as a share of the halo's, at Core Size and Halo Size 1. A flame is as wide as its core. */
	constexpr float CoreShare = .2f;
	/** The halo's strength beside the core in clear air. */
	constexpr float HaloBase = .15f;
	/** A flame's halo also has a round body as wide as the flame, at this strength; its core has the rest, so the two are 1 in the middle. */
	constexpr float FlameBody = .6f;
	/** A light with no flame this near to a flame has no far light of its own: it would be full from 100 m, on a flame the client draws to its own cut. */
	constexpr float BesideMeters = 3.f;
	/**
	 * A lamp or torch the client lights with its setup's light in place of a glow card (FFlame::bFixture) hands off this many times as far
	 * as its flame's own cut: street lamps at 256 m, wall torches at 128 m. The card marked the flame's end; the light on the ground does not.
	 */
	constexpr float FixtureReach = 2.f;
	/** The client draws its own objects, and so their flames, within this many landblocks of the player's: only those lights can hand off. */
	constexpr int32 NearRing = 3;
	/**
	 * The values a kind starts with, worked out from its near light and fitted to the kinds tuned by hand (2026-12-19): the core is
	 * the bright middle of the flame's glow (GlowCore of its lit width) or, for a flame with no glow, TongueCore of its width; the
	 * halo reaches 2.5 widths times HaloWide * width^HaloPower; the core is StartCore times as strong as the halo; and the strength
	 * is such that all the sprite's light (Flux) is GlowFlux for each square meter of the glow as the client draws it (its lit
	 * width squared, times its opacity), or TongueFlux for each square meter of a flame with no glow (width times height): the
	 * tuned kinds send 0.08 to 0.49 and 0.62 to 1.9. A light with no flame takes the values of the tuned lamp 02000364.
	 */
	constexpr float GlowCore = .1f, TongueCore = .25f, HaloWide = .62f, HaloPower = .36f, GlowFlux = .25f, TongueFlux = 1.1f, StartCore = 4.f;
	constexpr float RoundStrength = .35f, RoundSize = .65f, RoundCoreSize = .2f;
	/** The core is drawn out to this many of its radii. */
	constexpr float CoreEdge = 3.f;
	/** A light of this falloff and intensity has brightness 1. Nine of ten DAT lights have intensity 100; the lowest is 20. */
	constexpr float ReferenceFalloff = 6.f;
	constexpr float ReferenceIntensity = 100.f;
	/** A flame's core beside a round light's of the same intensity, and how much a flame's size adds: the eighth root of its area, within these limits. */
	constexpr float FlameGain = 2.5f;
	constexpr float FlameSizeLow = .8f, FlameSizeHigh = 1.25f;
	/** A flame is drawn no narrower or lower than this, and no flatter or slimmer than these shares of height to width. */
	constexpr float FlameLowest = .1f;
	constexpr float FlameTallLow = .5f, FlameTallHigh = 8.f;
	/** A flame's narrowest part, at its base and tip, as a share of its widest. */
	constexpr float FlameEnds = .3f, FlameHeightShare = .8f, FlameLow = 1.1f, FlameTip = .6f;
	/** How much of the twinkle goes to the size. */
	constexpr float TwinkleSize = .3f;
	/** A flame that twinkles does so by this share of Twinkle to all of it, and at these shares of Twinkle Speed; each from its place. */
	constexpr float TwinkleLow = .5f, TwinkleSlow = .6f, TwinkleFast = 1.6f;
	/** An opening shows in full when the view is this far (the cosine to its way out) from edge-on; not at all edge-on or from inside. */
	constexpr float FaceFull = .25f;
	/** The most an opening's lights add up to. */
	constexpr float OpeningMost = 4.f;
	/** A light goes out softly behind an edge: each tap around its middle fades over this band, or this share of the distance. */
	constexpr float DepthSoftMeters = .75f;
	constexpr float DepthShare = .004f;
	/**
	 * What stands in front of the light's middle itself hides it: nothing is taken up to WallFull meters (a lantern's own glass and
	 * frame), all of it from WallHidden, at any distance where the client draws objects. Past that there are no walls, and the far
	 * terrain's coarser ground comes up over many lights: there only the band above acts.
	 */
	constexpr float WallFull = .2f, WallHidden = .28f;
	/**
	 * A light's own object does not hide it: where the object's model reaches further toward the camera than WallFull, the band above
	 * starts at the model's end instead. The model is taken as a box about the light with the world's axes (FSprite::Sides), kept in
	 * steps rounded up and AheadMargin larger: AheadStep each to a meter, longer ones past it (AheadMeters). No more than AheadMost,
	 * level, is allowed for; for a light with no flame, whose model can be a house's wall, AheadMostLight.
	 */
	constexpr float AheadMost = 7.5f, AheadMostLight = 1.5f, AheadStep = .05f, AheadMargin = .02f;
	constexpr int32 AheadStepsMost = 30, AheadStepsNear = 20;
	/** What a step past AheadStepsNear is longer. */
	constexpr float AheadStepFar = (AheadMost - AheadStepsMost * AheadStep) / (AheadStepsMost - AheadStepsNear);
	/** How far so many steps are, in meters: AheadMost at AheadStepsMost. */
	inline float AheadMeters(float Steps) { return Steps * AheadStep + FMath::Max(Steps - AheadStepsNear, 0.f) * AheadStepFar; }

	/** Option row PersonalFarLights: the Far Lights check box. Also personal.FarLights.Draw. */
	inline constexpr const TCHAR* OptionKey = TEXT("PersonalFarLights");
	/** Made by the PersonalFarLightsMaterial commandlet (PersonalFarLightsMaterial.h). */
	inline constexpr const TCHAR* MaterialPackage = TEXT("/Game/Personal/M_PersonalFarLights");
	inline constexpr const TCHAR* MaterialPath = TEXT("/Game/Personal/M_PersonalFarLights.M_PersonalFarLights");

	/** The five kinds named by hand (client v185), by their setup outdoors; every other kind's name is read from the data (KindName). */
	struct FNamed
	{
		uint32 Setup;
		const TCHAR* Name;
	};
	inline constexpr FNamed Named[] = {{0x020005D8, TEXT("Yellow Lamp")}, {0x020005AE, TEXT("Fire")}, {0x02000719, TEXT("Blue Lamp")},
		{0x0200071A, TEXT("Low Yellow Lamp")}, {0x02000624, TEXT("Brazier")}};

	/** The dashboard's values (personal.FarLights.*). The client's FarLights.json sets them at start; these are the values without it. */
	struct FSettings
	{
		float Strength = .6f, Size = 1.f, LowestPixels = .5f, FogDimming = .85f, FogHalo = .25f;
		/** The bright center's and the glow around it, under Strength and Size. */
		float CoreStrength = 1.f, CoreSize = 1.f, HaloStrength = 1.f, HaloSize = 1.f;
		/** A light is full this far before the client cuts its flame, and fades in over the band before that. Meters. */
		float Handoff = 0.f, HandoffBand = 10.f;
		/** A flame that comes in or goes out inside the band changes over with its far light in this many seconds. */
		float HandoffTime = .5f;
		/** How far from the character the client's own near lights reach outdoors, in meters, and how many lamps it lights (PersonalFarLightsNear). */
		float NearDistance = 100.f;
		int32 NearCount = 32;
		/** How far from the character the doors' lights are drawn, in meters: 80 by default, 40 is the client's own. */
		float DoorDistance = PersonalFarLightsNear::DoorLightDefault;
		/** By day a flame's far light is at DayStrength of its night level, and its halo at DayStrength times DayHalo (DayGain). */
		float DayStrength = 1.f, DayHalo = .5f;
		/** Past FarDimmingStart a light dims further, down to 1 - FarDimming at FarDimmingEnd and beyond. */
		float FarDimming = 1.f, FarDimmingStart = 2000.f, FarDimmingEnd = 8000.f;
		/** Flames vary by up to this share of their brightness; TwinkleSpeed scales how fast; TwinkleShare of them do. */
		float Twinkle = .2f, TwinkleSpeed = .8f, TwinkleShare = .4f;
		/** 0 none, 1 openings lit from their own room, 2 also from the rooms next door. */
		int32 RoomLights = 2;
		/** On every opening's sprite, and on every flame's height, on top of the kind table. */
		float RoomStrength = .5f, FlameHeight = .85f;
		/** The size of every opening's halo; its core stays as it is. */
		float RoomHalo = 1.f;
		/** By day a room light is at this share of its night level (DayGain). */
		float RoomDay = .3f;
		/** A flame's twinkle comes in from its cut to this many times the cut (TwinkleIn): the client's own flame does not twinkle. */
		float TwinkleFull = 2.f;
		/** A light smaller than Lowest Size on the screen: how fast it gets fainter from there, as a power of the distance (Pin). 2 is what its light alone would do; 0 is not at all. */
		float PinFade = 1.f;
		/** The least brightness of such a pinpoint, which hardly falls (PinHold): what every light still has at the far terrain's reach. */
		float PinLeast = .13f;
	};
	/** The option, and not Classic rendering. */
	bool IsOn();
	FSettings Settings();
	/** personal.FarLights.Pass: 0 with the world (exposure, bloom, anti-aliasing), 1 with the client's particles, after the tonemapper (editor builds). */
	bool AfterDOF();

	// The material's math, as the shader code has it (PersonalFarLightsMaterial.cpp).
	inline float HaloWidth(float FogShare, float FogHalo) { return 1.f + FogHalo * FogShare; }
	inline float CoreGain(float FogShare, float FogDimming) { return 1.f - FogDimming * FogShare; }
	inline float HaloGain(float FogShare, float FogDimming, float FogHalo) { return HaloBase * (1.f - .5f * FogDimming * FogShare) / HaloWidth(FogShare, FogHalo); }
	/** How much a core of CoreShare * Radius is enlarged so it is never under LowestPixels; the halo by its own radius. PixelsAtOne: pixels a length covers at a distance of the same length. */
	inline float Grow(float Radius, float Distance, float PixelsAtOne, float LowestPixels)
	{
		return FMath::Max(LowestPixels * Distance / FMath::Max(Radius * CoreShare * PixelsAtOne, 1.e-4f), 1.f);
	}
	/** An enlarged sprite sends the same light: it dims with the square of the distance. */
	inline float Dimming(float InGrow) { return 1.f / (InGrow * InGrow); }
	/**
	 * A pinpoint stands for a light at least this large, in meters: a lantern's glass. The least brightness is that of a light of this size,
	 * whatever the light's own, and goes by PinHold, a power of the distance: under a wide glow it does not show until the glow is fainter.
	 * A room light has PinRoom of it: a client's lit room seen from the far rooms' end is fainter than a lamp.
	 */
	constexpr float PinSmall = .08f, PinHold = .05f, PinRoom = .7f;
	/**
	 * A pinpoint never starts brighter than the near light at its cut: its least brightness is no more than what the light itself has there as
	 * a pinpoint, and falls from it. Middle as in Pin, for a light the client draws no more than a trace of at its cut (under PinNone) there is
	 * nothing to start from: it keeps the least brightness, so that it is seen at all. A light with no flame has no near light: Cut 0.
	 */
	constexpr float PinNone = .0025f;
	inline float PinCap(float Least, float Middle, float Across, float Distance, float Cut, float PixelsAtOne, float LowestPixels)
	{
		if (Cut <= 0.f || Middle < PinNone) return Least;
		const float Size = FMath::Max(Across, PinSmall) * PixelsAtOne / (LowestPixels * Cut);
		return FMath::Min(Least, Middle * FMath::Min(Size, Size * Size) * FMath::Pow(FMath::Max(Distance / Cut, 1.f), -PinHold));
	}
	/**
	 * How bright a light's pinpoint is, in clear air: Middle is the brightness in its middle, Across its radius (the core's and CoreShare of
	 * the halo's, by how bright each is there). 0 while the light is larger than Lowest Size. It is drawn where it is more than what the
	 * light's enlarged core and halo have. Up to its cut (0: none) a light under Lowest Size goes by its area, as the client's own does there,
	 * whatever the window's size; the slower Pinpoint Fade starts at the cut.
	 */
	inline float Pin(float Middle, float Across, float Distance, float PixelsAtOne, float LowestPixels, float PinFade, float PinLeast, float Cut = 0.f)
	{
		const float Radius = LowestPixels * Distance / PixelsAtOne, Small = Radius / FMath::Max(Across, PinSmall), Least = Radius / PinSmall;
		const float AtCut = Cut > 0.f ? FMath::Max(LowestPixels * Cut / PixelsAtOne / FMath::Max(Across, PinSmall), 1.f) : 1.f;
		return FMath::Max(Small > 1.f ? Middle * FMath::Pow(FMath::Min(Small, AtCut), -2.f) * FMath::Pow(FMath::Max(Small / AtCut, 1.f), -PinFade) : 0.f,
			PinCap(PinLeast * FMath::SmoothStep(1.f, 1.5f, Least) * FMath::Pow(FMath::Max(Least, 1.f), -PinHold), Middle, Across, Distance, Cut, PixelsAtOne, LowestPixels));
	}
	/**
	 * The client adds its flame pictures to the finished picture in the display's own values; a far light is part of the scene, before the
	 * tone curve, which is steep for a faint light and flat for a bright one. A far light in its handoff therefore has what makes the display
	 * show its share of what the whole one shows (HandoffLight), so that the two together stay as bright all the way. The curve is taken as
	 * u / (1 + u), u the light against DisplayHalf to the power of DisplayPower, over a night of DisplayNight: within 4% of the engine's
	 * filmic curve at the client's exposure, for a light of 0.005 to 5.
	 */
	constexpr float DisplayHalf = 1.3333f, DisplayPower = 1.5f, DisplayNight = .0467f, DisplayGamma = 2.2f;
	inline float DisplayShare(float Light) { const float U = FMath::Pow(FMath::Max(Light, 0.f) / DisplayHalf, DisplayPower); return U / (1.f + U); }
	/** The same as the display has it: the client adds its flames to that, not to the light it stands for. */
	inline float DisplayValue(float Light) { return FMath::Pow(DisplayShare(Light), 1.f / DisplayGamma); }
	inline float HandoffLight(float Light, float Share)
	{
		const float Shown = FMath::Pow(FMath::Lerp(DisplayValue(DisplayNight), DisplayValue(Light + DisplayNight), Share), DisplayGamma);
		return FMath::Max(DisplayHalf * FMath::Pow(Shown / (1.f - Shown), 1.f / DisplayPower) - DisplayNight, 0.f);
	}
	/** How much of its twinkle a flame has: none at its cut and nearer, all of it from Full times the cut. */
	inline float TwinkleIn(float Distance, float Cut, float Full) { return Cut > 0.f ? FMath::SmoothStep(Cut, FMath::Max(Cut * Full, Cut + 1.f), Distance) : 1.f; }
	/** A round light's strength at R, 0 at the center and 1 at the halo's edge, before brightness, color and the fades. Halo: Room Light Halo for an opening, whose halo is that much wider with the same core. */
	inline float LightAmount(float R, float FogShare, float InGrow, const FSettings& With, float Halo = 1.f)
	{
		const float Core = FMath::Exp(-FMath::Square(R * HaloWidth(FogShare, With.FogHalo) * Halo * With.HaloSize / (CoreShare * With.CoreSize)));
		return (CoreGain(FogShare, With.FogDimming) * With.CoreStrength * Core
			+ HaloGain(FogShare, With.FogDimming, With.FogHalo) * With.HaloStrength * FMath::Square(1.f - FMath::Min(R, 1.f))) * Dimming(InGrow);
	}
	/** How far up and down a flame's core goes, in half widths, for a flame Tall times as high as wide: where it is down to a third. */
	inline float FlameHalf(float Tall) { return FlameHeightShare * (Tall + FlameEnds); }
	/** A flame's width at S, -1 at its base and 1 at its tip, as a share of its half width: wide low, slim toward the tip. */
	inline float FlameSlim(float S) { return FMath::Lerp(FlameLow, FlameTip, FMath::SmoothStep(-1.f, 1.f, S)); }
	/** A flame's shape about its middle: 1 there, X and Y in half widths, for a flame Tall times as high as wide. Upright, slim toward the tip, with no edge anywhere: a bright one shows every edge it has. */
	inline float FlameShape(float X, float Y, float Tall)
	{
		const float Up = Y / FlameHalf(Tall);
		return FMath::Exp(-FMath::Square(X / FlameSlim(Up)) - FMath::Square(Up));
	}
	/**
	 * A sprite's strength in clear air, not enlarged, before brightness, color and the fades: X across and Y up from its middle, in
	 * meters. CoreRadius and HaloRadius as drawn; Tall: a flame's height in widths, 0 for a round light. As the material has it.
	 */
	float Amount(float X, float Y, float CoreRadius, float HaloRadius, float CoreStrength, float HaloStrength, float Tall);
	/** The same before 2026-12-19, when a flame's halo had the flame's shape and its core was round: for kinds tuned then. */
	float AmountBefore(float X, float Y, float CoreRadius, float HaloRadius, float CoreStrength, float HaloStrength, float Tall);
	/** All the light a sprite sends: Amount (or AmountBefore) over its whole quad, in square meters. */
	float Flux(float CoreRadius, float HaloRadius, float CoreStrength, float HaloStrength, float Tall, bool bBefore = false);
	/** 1 up to Start, 1 - FarDimming from End on, a smooth step between. */
	inline float FarDim(float Distance, float Start, float End, float FarDimming)
	{
		return 1.f - FarDimming * FMath::SmoothStep(Start, FMath::Max(End, Start + 1.f), Distance);
	}
	/** A flame's own twinkle, from its place (Unreal units): whether it twinkles at all (Share of the flames do), and its shares of Twinkle and Twinkle Speed. */
	struct FTwinkle
	{
		bool bOn = false;
		float Amount = 1.f, Speed = 1.f;
	};
	FTwinkle TwinkleOf(const FVector& PlaceUnits, float Share);
	/** A flame's twinkle at a time: -Twinkle to Twinkle at most, three mixed waves with phases from the light's place. 0 for a flame that does not twinkle. */
	float Flicker(const FVector& PlaceUnits, float Seconds, float Twinkle, float TwinkleSpeed, float Share = 1.f);
	/** How much of an opening shows: Toward is the cosine between its way out and the way to the camera. */
	inline float Facing(float Toward) { return FMath::SmoothStep(0.f, FaceFull, Toward); }
	/** 0 up to Start, 1 from End; 1 everywhere when End is not past Start. */
	inline float FadeIn(float Distance, float Start, float End) { return End > Start ? FMath::SmoothStep(Start, End, Distance) : 1.f; }
	inline float DepthSoft(float Distance) { return FMath::Max(DepthSoftMeters, Distance * DepthShare); }
	/** 1 when nothing is in front of the light, 0 when the scene is Soft or more in front of it. */
	inline float DepthFade(float SceneDepth, float LightDepth, float Soft) { return FMath::Clamp((SceneDepth - LightDepth + Soft) / Soft, 0.f, 1.f); }
	/** A side's reach in whole steps, as the mesh carries it. */
	inline int32 AheadSteps(float Side)
	{
		int32 Steps = 0;
		while (Steps < AheadStepsMost && AheadMeters(float(Steps)) < Side - 1.e-4f) ++Steps;
		return Steps;
	}
	/** How far the light's own model stands in front of it toward a camera in the direction To (east, north, up): where the way there leaves the box of Sides. */
	float Ahead(const FVector4f& Sides, const FVector3f& To);
	/** What a wall in front of the light leaves of it, where the client draws objects. Own: Ahead, for its own model. */
	inline float WallFade(float SceneDepth, float LightDepth, float Own = 0.f)
	{
		return 1.f - FMath::Clamp((LightDepth - SceneDepth - FMath::Max(WallFull, Own)) / (WallHidden - WallFull), 0.f, 1.f);
	}
	/** How far from the camera an object can be drawn when the furthest ring of landblocks with objects is Ring, in meters. */
	inline float WallsEnd(int32 Ring) { return (Ring + 1) * BlockMeters * UE_SQRT_2; }
	/**
	 * The same with the far scenery's buildings: they reach BuildingsEnd meters from the player, the camera is Camera meters from the
	 * player, and a cell more is for what stands higher or lower. No further, because the far terrain's coarser ground is past it.
	 */
	inline float WallsEnd(int32 ClientRing, float BuildingsEnd, float Camera)
	{
		return FMath::Max(WallsEnd(ClientRing), BuildingsEnd > 0.f ? BuildingsEnd + Camera + BlockMeters / 8.f : 0.f);
	}
	float Brightness(float Intensity, float Falloff);
	/** A flame's: from the light's intensity, more for a larger flame. */
	float FlameBrightness(float Intensity, float Height, float Width);
	/** Night: up through dusk, 0 by day, the stars' curve (PersonalFarWindows::NightAmount). */
	float Darkness(float DayFraction);
	/** A flame's level at Night as a share of its night level, ByDay by day: the client draws its own flames by day too. A room light has a day level of its own (RoomDay): the client's rooms are lit by day too. A light with no flame is at Night itself. */
	inline float DayGain(float Night, float ByDay) { return FMath::Lerp(ByDay, 1.f, FMath::Clamp(Night, 0.f, 1.f)); }
	/** Whether a far light is drawn at all at Night: a flame's, a room's, or another's. */
	inline bool IsDrawn(bool bFlame, float Night, const FSettings& With, bool bRoom = false) { return Night > 0.f || (bFlame && With.DayStrength > 0.f) || (bRoom && With.RoomDay > 0.f); }

	enum class EKind : uint8 { Light, Flame, Opening };
	struct FSprite
	{
		/** The middle of the core and of the halo: a light's place, a flame's brightest point. */
		FVector Place = FVector::ZeroVector;
		FLinearColor Color = FLinearColor::White;
		/** The halo's radius: a round light's falloff; for a flame its half width over CoreShare. The core's is CoreShare of it. */
		float Radius = 0.f, Brightness = 0.f;
		/** Its kind's, on top of Radius and Brightness. */
		float CoreStrength = 1.f, CoreSize = 1.f, HaloStrength = 1.f, HaloSize = 1.f;
		/**
		 * A flame's: it hands off to the client's own flame by a share, not by distance. Cut: where the client cuts that flame, in
		 * meters from the camera. Object and Setup: the client's object it belongs to, by its place (the world's meters). bNear: in
		 * reach of the client's objects, so its share can change. Far: its share now, 1 the whole far light. bPoint: the client gives
		 * the object a scene light in place of its glow card (FFlame::bFixture), and the core waits for that.
		 */
		bool bHandoff = false, bNear = false, bPoint = false;
		float Cut = 0.f, Far = 1.f;
		FVector Object = FVector::ZeroVector;
		uint32 Setup = 0;
		/** A flame's size; 0 for the others. */
		float Height = 0.f, Width = 0.f;
		/** Fades in between these distances from the camera; both 0: by Far alone. */
		float FadeStart = 0.f, FadeEnd = 0.f;
		EKind Kind = EKind::Light;
		bool bRoom = false;
		/** A flame's: its kind may twinkle. */
		bool bTwinkle = true;
		/** An opening's way out. */
		FVector3f Normal = FVector3f::UpVector;
		/** How far the light's own model reaches from it: east, west, north, south, in meters. */
		FVector4f Sides = FVector4f(0.f, 0.f, 0.f, 0.f);
	};

	struct FRules
	{
		int32 RoomLights = 2;
		/**
		 * A light with no flame is full this far before 100 m and fades in over the band before that: the client draws no light for
		 * it. A flame's cut is this much nearer than the client's own; its band and time are the subsystem's (PersonalFarLightsHandoff).
		 */
		float Handoff = 0.f, HandoffBand = 10.f;
		/** Where the far rooms end: room lights fade in as the rooms fade out (PersonalFarScenery::RoomsFadeStartFraction). */
		float RoomsEnd = 8.f * BlockMeters;
		/** The far terrain's reach in landblocks. */
		int32 Reach = 8;
		bool bDungeon = false;
		/** The kind table; none: every kind at 1 and on. */
		PersonalFarLightsTable::FTablePtr Table;
		/** On every opening's sprite, and on every flame's height. */
		float RoomStrength = 1.f, FlameHeight = 1.f;
		/** On the halo of every kind not tuned by hand. */
		PersonalFarLightsTable::FUntuned Untuned;
		bool operator==(const FRules&) const = default;
	};
	/** The rules as the console variables and the live kind table have them; RoomsEnd, Reach and bDungeon are the caller's. */
	FRules Rules(const FSettings& With);

	/** What the DAT pass found for a light of the pack (PersonalFarLightsReach). */
	struct FFact
	{
		/** The light's falloff reaches an opening to the outside, of its own room or of the next. */
		bool bInReach = false;
		/** An outdoor object's light that stands in a building's room. */
		bool bInside = false;
		/** The object's setup, and its place in the landblock's space. */
		uint32 Setup = 0;
		FVector3f Object = FVector3f::ZeroVector;
		/** The object's flame, outdoors. */
		bool bFlame = false;
		PersonalFarLightsFlames::FFlame Flame;
		/** FLightWay::Sides. */
		FVector4f Sides = FVector4f(0.f, 0.f, 0.f, 0.f);
		/** FLightWay::bEffect. */
		bool bEffect = false;
	};
	/** The facts by PersonalFarLightsReach::Key. */
	TMap<uint64, FFact> FactsOf(TConstArrayView<PersonalFarLightsReach::FLightWay> Ways);

	/** A kind of light: an object's setup, outdoors or in a room. */
	struct FKindInfo
	{
		uint32 Setup = 0;
		bool bRoom = false;
		/** Its lights outdoors have a flame. */
		bool bFlame = false;
		/** Its flames are those of objects with no DAT light (FLightWay::bEffect). */
		bool bEffect = false;
		/** The client lights it with its setup's light in place of its glow card (FFlame::bFixture). */
		bool bFixture = false;
		/** Outdoors its lights; for a room kind the openings whose brightest light it is with Room Lights 2. */
		int32 Count = 0;
		/** How much light it puts into the world: each light's brightness times its falloff. The kinds are in this order, largest first. */
		float Amount = 0.f;
		/** The average color, the largest flame's height, and whether its lights differ in color. */
		FLinearColor Color = FLinearColor(0.f, 0.f, 0.f, 0.f);
		/** The average color of its DAT lights, at full level. For a flame not what is drawn, unless its pictures have no light (FFlame::bLit). */
		FLinearColor LightColor = FLinearColor(0.f, 0.f, 0.f, 0.f);
		bool bLit = true;
		float Height = 0.f;
		bool bMixed = false;
		/** That flame's width, and its glow (FFlame::Glow, GlowOpacity). */
		float Width = 0.f, Glow = 0.f, GlowOpacity = 1.f;
		/** From the data (KindName). */
		FString Name;
		/** The values it starts with (StartValues). */
		PersonalFarLightsTable::FKindValues Start;
	};
	/** A kind's start values, worked out from its near light; not tuned. A room kind: 1 for all. */
	PersonalFarLightsTable::FKindValues StartValues(const FKindInfo& Kind);
	/**
	 * A kind tuned before a core and a halo had values of their own: as large and, all its light taken together, as bright as it
	 * was, and its height; the start values only split that into core and halo. A kind at strength 0 and a room kind stay as they are.
	 */
	PersonalFarLightsTable::FKindValues Split(const PersonalFarLightsTable::FKindValues& Old, const FKindInfo& Kind);
	/** A kind's name from what the data shows: its color, and lamp, flame, fire or room light; Light <setup> where the colors differ. */
	FString KindName(const FKindInfo& Kind);

	/** The pack's lights by landblock, with what the DAT pass found for each; the openings room lights reach; the kinds. */
	struct FIndex
	{
		TArray<PersonalWorldIndex::FLight> Lights;
		/** For landblock X * 255 + Y its first light; one more entry at the end. */
		TArray<int32> First;
		TBitArray<> InReach;
		/** Outdoor objects' lights in a building's room: room lights, with no sprite at their place. */
		TBitArray<> Inside;
		/** A light's kind: index into Kinds, or -1 (no DAT pass, or a room light whose kind is the brightest at no opening). */
		TArray<int32> Kind;
		TArray<FKindInfo> Kinds;
		/** The openings by landblock, as First; an opening's kind with Room Lights 1 and 2, or -1 where none of that set reaches it. */
		TArray<PersonalFarLightsReach::FOpening> Openings;
		TArray<int32> FirstOpening;
		TArray<int32> OpeningKind[2];
		/** A light with no flame that stands with a flame (BesideMeters): one lamp made of two objects. The flame's far light is that of both. */
		TBitArray<> Beside;
		/** Index into Flames, or -1. */
		TArray<int32> FlameOf;
		TArray<PersonalFarLightsFlames::FFlame> Flames;
		/** Each light's FSprite::Sides. */
		TArray<FVector4f> Sides;
		/** Each outdoor light's object: its place in the landblock's space. */
		TArray<FVector3f> Object;
		/** The smallest radius of a scene light the client puts in place of a glow card, in meters (FFlame::FixtureRadius); 0 without any. */
		float LeastFixture = 0.f;
		/** How many of Lights are flames of objects with no DAT light: not in the pack, added from the DAT pass. */
		int32 Effects = 0;
	};
	/**
	 * The live kind table for the index's kinds: a kind the table does not have takes its start values; a kind of a version 1 file
	 * that was tuned with its core and halo still at 1 is split (Split). Game thread. Returns how many kinds took start values.
	 */
	int32 Fill(const FIndex& Index);
	/**
	 * Facts: by PersonalFarLightsReach::Key, or null when the DAT pass did not run. Ways: the DAT pass's, for its flames of objects
	 * with no light (bEffect), which become lights of the index. Returns how many lights are in reach of an opening.
	 */
	int32 MakeIndex(TArray<PersonalWorldIndex::FLight>&& Lights, const TMap<uint64, FFact>* Facts, FIndex& Out, TArray<PersonalFarLightsReach::FOpening>&& Openings = TArray<PersonalFarLightsReach::FOpening>(),
		TConstArrayView<PersonalFarLightsReach::FLightWay> Ways = TConstArrayView<PersonalFarLightsReach::FLightWay>());

	struct FCounts
	{
		int32 Outdoor = 0, Room = 0, Flames = 0;
		int32 Sprites() const { return Outdoor + Room; }
	};
	/** The sprites while the player is in landblock Center. Off the game thread. */
	void Build(const FIndex& Index, FIntPoint Center, const FRules& Rules, TArray<FSprite>& Out, FCounts* Counts = nullptr);

	/** Which lights Select Nearest looks at: outdoors the outdoor lights (the flames of objects with no light among them), in a room the room lights. */
	enum class ENearest : uint8 { Any, Outdoor, Room };
	/**
	 * The kind of the light nearest From (the world's meters), -1 when there is none: every light outdoors where it is drawn, every
	 * room light at its own place and at the openings it lights. Far: how far away it is.
	 */
	int32 NearestKind(const FIndex& Index, const FVector& From, double* Far = nullptr, ENearest Among = ENearest::Any);
	/** A light of a kind to go to: where it is (a flame's base, an opening's middle) and, for an opening, its way out. The world's meters. */
	struct FPlace
	{
		FVector Target = FVector::ZeroVector, Out = FVector::ZeroVector;
	};
	/** Every light of a kind, the nearest to From first. A room kind: the openings it lights. */
	TArray<FPlace> Places(const FIndex& Index, int32 Kind, const FVector& From);
	/** The @teleloc line that puts the player a few meters from a place, facing it: outside an opening, else on the side of From. */
	FString PlaceLine(const FPlace& Place, bool bRoom, const FVector& From);
	/** The @teleloc line that puts the player a few meters from the light of a kind nearest From (the world's meters), facing it; empty when the kind has none. */
	FString GoLine(const FIndex& Index, int32 Kind, const FVector& From);
	/** Yellow Room Light 020005D9 (room, 2,363): a kind's entry in the dashboard's list. Values: the table's entry, for its name. */
	FString KindText(const FKindInfo& Kind, const PersonalFarLightsTable::FKindValues& Values);
	/** Every kind's entry, a line each, in the index's order. */
	FString KindList(const FIndex& Index, const PersonalFarLightsTable::FTable& Table);

	/**
	 * One quad a sprite: the four corners at the sprite's place, moved apart by the material. In Unreal units, about Origin. The mesh
	 * component keeps the pairs as 16 bit floats (whole numbers to 2,048, nothing past 65,504), so distances are meters in them.
	 */
	struct FMesh
	{
		TArray<FVector> Vertices;
		/** An opening's way out; up for the others. */
		TArray<FVector> Normals;
		TArray<FProcMeshTangent> Tangents;
		/**
		 * Corner: which corner by the signs; past 1, the steps the light's own model reaches (AheadSteps), 32 times the one plus the other:
		 * toward +X and -X in the first, +Y and -Y in the second. Core and Halo: radius in units and brightness. Fade: where the fade
		 * ends, in meters, or, for a flame that hands off by its share, less its cut; and the kind: a flame's height in widths, negative when it never twinkles, or one of the Kind values.
		 */
		TArray<FVector2D> Corner, Core, Halo, Fade;
		static constexpr double KindLight = 100., KindOpening = 102.;
		/** The light's hue; in alpha the fade's start as a share of its end, or, where the fade's end is 0 or below, the sprite's share (FSprite::Far). */
		TArray<FColor> Colors;
		TArray<int32> Triangles;
		int64 Bytes() const;
	};
	FVector Origin(FIntPoint Center, float WorldScale);
	void MakeMesh(TConstArrayView<FSprite> Sprites, FIntPoint Center, float WorldScale, FMesh& Out);
	/** A share as the mesh carries it. */
	inline uint8 ShareByte(float Share) { return uint8(FMath::RoundToInt32(255.f * FMath::Clamp(Share, 0.f, 1.f))); }

	/** Night: 0 by day, 1 at night (Darkness); the flames by DayGain. ObjectsEnd: how far from the camera the client draws objects, in meters (WallsEnd). */
	void SetParameters(UMaterialInstanceDynamic& Material, const FSettings& With, float Night, float WorldScale, float ObjectsEnd);
}
