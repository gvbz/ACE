#include "Personal/PersonalFarLights.h"
#include "ACERuntimeOptions.h"
#include "ACETypes.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Personal/PersonalFarLightsNear.h"
#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalFarWindows.h"
#include "Personal/PersonalOptionVariable.h"
#include "Personal/PersonalFarScenery.h"
#include "ProceduralMeshComponent.h"

namespace PersonalFarLights
{
namespace
{
	constexpr int32 Blocks = 255;

	FPersonalOptionVariable OptionVariable(TEXT("personal.FarLights.Draw"), OptionKey, true,
		TEXT("1 far lights are drawn, by day those of flames (Day Strength) and rooms (Room Light Day); 0 off. The same setting as the option Far Lights."));
	TAutoConsoleVariable<float> CVarStrength(TEXT("personal.FarLights.Strength"), .6f, TEXT("0 to 4: how bright the far lights are."));
	TAutoConsoleVariable<float> CVarSize(TEXT("personal.FarLights.Size"), 1.f, TEXT("0.1 to 4: a light's size, times its falloff or its flame's size."));
	TAutoConsoleVariable<float> CVarCoreStrength(TEXT("personal.FarLights.CoreStrength"), 1.f, TEXT("0 to 10: how bright a light's small center is, under Light Strength."));
	TAutoConsoleVariable<float> CVarCoreSize(TEXT("personal.FarLights.CoreSize"), 1.f, TEXT("0.1 to 4: how large a light's small center is, under Light Size."));
	TAutoConsoleVariable<float> CVarHaloStrength(TEXT("personal.FarLights.HaloStrength"), 1.f, TEXT("0 to 4: how bright the glow around a light's center is, under Light Strength."));
	TAutoConsoleVariable<float> CVarHaloSize(TEXT("personal.FarLights.HaloSize"), 1.f, TEXT("0.25 to 4: how large the glow around a light's center is, under Light Size."));
	TAutoConsoleVariable<float> CVarHandoff(TEXT("personal.FarLights.Handoff"), 0.f, TEXT("0 to 30 m: how far before the distance where the client cuts an object's flame its far light is full."));
	TAutoConsoleVariable<float> CVarHandoffBand(TEXT("personal.FarLights.HandoffBand"), 10.f, TEXT("2 to 50 m: the band before that over which the far light fades out and the client's flame fades in by the same amount."));
	TAutoConsoleVariable<float> CVarHandoffTime(TEXT("personal.FarLights.HandoffTime"), .5f, TEXT("0.1 to 2 s: how long the two take to change over where the client's flame comes in or goes out inside the band (a late load, a teleport)."));
	TAutoConsoleVariable<float> CVarNearDistance(TEXT("personal.FarLights.NearLightDistance"), 100.f, TEXT("25 to 320 m from the character, outdoors: how far the client's own lights on the ground reach. They fade over the last fifth. The client's own: 35 m. Doors: Door Light Distance."));
	TAutoConsoleVariable<int32> CVarNearCount(TEXT("personal.FarLights.NearLightCount"), 32, TEXT("8 to 64, outdoors: how many lamps have that light, the nearest to the character first. The video option Effect light limit applies in dungeons only."));
	TAutoConsoleVariable<float> CVarDoorDistance(TEXT("personal.FarLights.DoorLightDistance"), PersonalFarLightsNear::DoorLightDefault, TEXT("40 to 100 m from the character: how far the client's door lights are drawn, faded over the last 20 m, with the far lights on or off. 80 by default; 40: the client's own."));
	TAutoConsoleVariable<float> CVarDayStrength(TEXT("personal.FarLights.DayStrength"), 1.f, TEXT("0 to 1: a flame's far light by day, as a share of its night level; between the two at dusk and dawn. 0: none by day. Room lights: Room Light Day. Lights with no flame are off by day."));
	TAutoConsoleVariable<float> CVarDayHalo(TEXT("personal.FarLights.DayHalo"), .5f, TEXT("0 to 1: the glow around a flame's far light by day, on top of Day Strength."));
	TAutoConsoleVariable<float> CVarLowestSize(TEXT("personal.FarLights.LowestSize"), .5f, TEXT("0.5 to 4 pixels: a light's core is never narrower on screen; past that distance it dims."));
	TAutoConsoleVariable<float> CVarFogDimming(TEXT("personal.FarLights.FogDimming"), .85f, TEXT("0 to 1: how much of a light the fog between it and the camera takes."));
	TAutoConsoleVariable<float> CVarFogHalo(TEXT("personal.FarLights.FogHalo"), .25f, TEXT("0 to 4: how much wider and softer a light's halo is in fog."));
	TAutoConsoleVariable<float> CVarFarDimming(TEXT("personal.FarLights.FarDimming"), 1.f, TEXT("0 to 1: how much of a light is taken at Far Dimming End and beyond, on top of the fog. 1: gone there."));
	TAutoConsoleVariable<float> CVarFarDimmingStart(TEXT("personal.FarLights.FarDimmingStart"), 2000.f, TEXT("0 to 10000 m: where that dimming starts."));
	TAutoConsoleVariable<float> CVarFarDimmingEnd(TEXT("personal.FarLights.FarDimmingEnd"), 8000.f, TEXT("500 to 20000 m: where that dimming is full."));
	TAutoConsoleVariable<float> CVarTwinkle(TEXT("personal.FarLights.Twinkle"), .2f, TEXT("0 to 0.5: flames vary by up to this share of their brightness, each by its own amount and out of step with the others."));
	TAutoConsoleVariable<float> CVarTwinkleSpeed(TEXT("personal.FarLights.TwinkleSpeed"), .8f, TEXT("0.25 to 4: how fast flames twinkle; each at its own speed around this."));
	TAutoConsoleVariable<float> CVarTwinkleShare(TEXT("personal.FarLights.TwinkleShare"), .4f, TEXT("0 to 1: the share of the flames that twinkle."));
	TAutoConsoleVariable<float> CVarTwinkleFull(TEXT("personal.FarLights.TwinkleFull"), 2.f, TEXT("1 to 10: a flame's twinkle comes in from where its far light takes over to this many times that distance."));
	TAutoConsoleVariable<float> CVarPinLeast(TEXT("personal.FarLights.PinStrength"), .13f, TEXT("0 to 2: how bright the pinpoint of a light as small as Lowest Size is at least, out to the far terrain's reach."));
	TAutoConsoleVariable<float> CVarPinFade(TEXT("personal.FarLights.PinFade"), 1.f, TEXT("0 to 2: how fast a light gets fainter once it is as small as Lowest Size, down to Pinpoint Strength, as a power of the distance. 2: as its light does; 0: not at all."));
	TAutoConsoleVariable<float> CVarFlameHeight(TEXT("personal.FarLights.FlameHeight"), .85f, TEXT("0.25 to 2: the height of every flame, on top of its kind's."));
	TAutoConsoleVariable<int32> CVarRoomLights(TEXT("personal.FarLights.RoomLights"), 2,
		TEXT("Room lights past the far rooms, shown at the openings they reach: 0 none, 1 from the opening's own room, 2 also from the rooms next door."));
	TAutoConsoleVariable<float> CVarRoomStrength(TEXT("personal.FarLights.RoomLightStrength"), .5f, TEXT("0 to 2: the strength of every room light, on top of its kind's."));
	TAutoConsoleVariable<float> CVarRoomDay(TEXT("personal.FarLights.RoomLightDay"), .3f, TEXT("0 to 1: a room light by day, as a share of its night level; between the two at dusk and dawn. 0: none by day."));
	TAutoConsoleVariable<float> CVarRoomHalo(TEXT("personal.FarLights.RoomLightHalo"), 1.f, TEXT("0.5 to 4: the size of every room light's halo at its opening; the bright core stays as it is."));
	// Not on the dashboard.
	TAutoConsoleVariable<int32> CVarPass(TEXT("personal.FarLights.Pass"), 0,
		TEXT("0 drawn with the world: exposure, bloom and anti-aliasing apply, and sky visibility darkens the sprites; 1 drawn with the client's particles, after the tonemapper (editor builds only)."));
}

bool IsOn() { return OptionVariable.IsOn() && !ACERuntimeOptions::ClassicRendering(); }
bool AfterDOF() { return WITH_EDITOR && CVarPass.GetValueOnGameThread() != 0; }

FSettings Settings()
{
	FSettings Now;
	Now.Strength = FMath::Clamp(CVarStrength.GetValueOnGameThread(), 0.f, 4.f);
	Now.Size = FMath::Clamp(CVarSize.GetValueOnGameThread(), .1f, 4.f);
	Now.CoreStrength = FMath::Clamp(CVarCoreStrength.GetValueOnGameThread(), 0.f, PersonalFarLightsTable::CoreStrengthHigh);
	Now.CoreSize = FMath::Clamp(CVarCoreSize.GetValueOnGameThread(), PersonalFarLightsTable::CoreSizeLow, PersonalFarLightsTable::CoreSizeHigh);
	Now.HaloStrength = FMath::Clamp(CVarHaloStrength.GetValueOnGameThread(), 0.f, PersonalFarLightsTable::PartStrengthHigh);
	Now.HaloSize = FMath::Clamp(CVarHaloSize.GetValueOnGameThread(), PersonalFarLightsTable::HaloSizeLow, PersonalFarLightsTable::HaloSizeHigh);
	Now.Handoff = FMath::Clamp(CVarHandoff.GetValueOnGameThread(), 0.f, 30.f);
	Now.HandoffBand = FMath::Clamp(CVarHandoffBand.GetValueOnGameThread(), 2.f, 50.f);
	Now.HandoffTime = FMath::Clamp(CVarHandoffTime.GetValueOnGameThread(), .1f, 2.f);
	Now.NearDistance = FMath::Clamp(CVarNearDistance.GetValueOnGameThread(), PersonalFarLightsNear::DistanceLow, PersonalFarLightsNear::DistanceHigh);
	Now.NearCount = FMath::Clamp(CVarNearCount.GetValueOnGameThread(), PersonalFarLightsNear::CountLow, PersonalFarLightsNear::CountHigh);
	Now.DoorDistance = FMath::Clamp(CVarDoorDistance.GetValueOnGameThread(), PersonalFarLightsNear::DoorDistanceLow, PersonalFarLightsNear::DoorDistanceHigh);
	Now.DayStrength = FMath::Clamp(CVarDayStrength.GetValueOnGameThread(), 0.f, 1.f);
	Now.DayHalo = FMath::Clamp(CVarDayHalo.GetValueOnGameThread(), 0.f, 1.f);
	Now.LowestPixels = FMath::Clamp(CVarLowestSize.GetValueOnGameThread(), .5f, 4.f);
	Now.FogDimming = FMath::Clamp(CVarFogDimming.GetValueOnGameThread(), 0.f, 1.f);
	Now.FogHalo = FMath::Clamp(CVarFogHalo.GetValueOnGameThread(), 0.f, 4.f);
	Now.FarDimming = FMath::Clamp(CVarFarDimming.GetValueOnGameThread(), 0.f, 1.f);
	Now.FarDimmingStart = FMath::Clamp(CVarFarDimmingStart.GetValueOnGameThread(), 0.f, 10000.f);
	Now.Twinkle = FMath::Clamp(CVarTwinkle.GetValueOnGameThread(), 0.f, .5f);
	Now.TwinkleSpeed = FMath::Clamp(CVarTwinkleSpeed.GetValueOnGameThread(), .25f, 4.f);
	Now.FarDimmingEnd = FMath::Clamp(CVarFarDimmingEnd.GetValueOnGameThread(), 500.f, 20000.f);
	Now.TwinkleShare = FMath::Clamp(CVarTwinkleShare.GetValueOnGameThread(), 0.f, 1.f);
	Now.FlameHeight = FMath::Clamp(CVarFlameHeight.GetValueOnGameThread(), .25f, 2.f);
	Now.RoomStrength = FMath::Clamp(CVarRoomStrength.GetValueOnGameThread(), 0.f, 2.f);
	Now.RoomHalo = FMath::Clamp(CVarRoomHalo.GetValueOnGameThread(), .5f, 4.f);
	Now.RoomDay = FMath::Clamp(CVarRoomDay.GetValueOnGameThread(), 0.f, 1.f);
	Now.TwinkleFull = FMath::Clamp(CVarTwinkleFull.GetValueOnGameThread(), 1.f, 10.f);
	Now.PinLeast = FMath::Clamp(CVarPinLeast.GetValueOnGameThread(), 0.f, 2.f);
	Now.PinFade = FMath::Clamp(CVarPinFade.GetValueOnGameThread(), 0.f, 2.f);
	Now.RoomLights = FMath::Clamp(CVarRoomLights.GetValueOnGameThread(), 0, 2);
	return Now;
}

FRules Rules(const FSettings& With)
{
	FRules Now;
	Now.RoomLights = With.RoomLights;
	Now.Handoff = With.Handoff;
	Now.HandoffBand = With.HandoffBand;
	Now.Table = PersonalFarLightsTable::Current();
	Now.Untuned = PersonalFarLightsTable::Untuned();
	Now.RoomStrength = With.RoomStrength;
	Now.FlameHeight = With.FlameHeight;
	return Now;
}

float Ahead(const FVector4f& Sides, const FVector3f& To)
{
	const FVector3f Way = To.GetSafeNormal();
	const float East = AheadMeters(float(AheadSteps(Way.X > 0.f ? Sides.X : Sides.Y))) + AheadMargin, North = AheadMeters(float(AheadSteps(Way.Y > 0.f ? Sides.Z : Sides.W))) + AheadMargin;
	// The way leaves the box level, so it is longer for a camera above; past 60 degrees no more than from there.
	return FMath::Min3(East / FMath::Max(FMath::Abs(Way.X), 1.e-3f), North / FMath::Max(FMath::Abs(Way.Y), 1.e-3f), AheadMost / FMath::Max(Way.Size2D(), .5f));
}

float Brightness(float Intensity, float Falloff)
{
	return FMath::Clamp(Intensity / ReferenceIntensity, .25f, 4.f) * FMath::Sqrt(FMath::Max(Falloff, 0.f) / ReferenceFalloff);
}

float FlameBrightness(float Intensity, float Height, float Width)
{
	return FMath::Clamp(Intensity / ReferenceIntensity, .25f, 4.f) * FlameGain * FMath::Clamp(FMath::Pow(FMath::Max(Height * Width, 0.f), .125f), FlameSizeLow, FlameSizeHigh);
}

FTwinkle TwinkleOf(const FVector& PlaceUnits, float Share)
{
	const FVector3f Place(PlaceUnits);
	const float X = FMath::Frac(Place.X * .000731f), Y = FMath::Frac(Place.Y * .000913f), Z = FMath::Frac(Place.Z * .000577f);
	FTwinkle Own;
	// Share 0 takes none and 1 all, whatever the place gives.
	Own.bOn = FMath::Frac(X * 7.f + Y * 13.f + Z * 29.f) * .999f + 5.e-4f <= Share;
	Own.Amount = FMath::Lerp(TwinkleLow, 1.f, FMath::Frac(X * 31.f + Y * 3.f + Z * 11.f));
	Own.Speed = FMath::Lerp(TwinkleSlow, TwinkleFast, FMath::Frac(X * 17.f + Y * 37.f + Z * 5.f));
	return Own;
}

float Flicker(const FVector& PlaceUnits, float Seconds, float Twinkle, float TwinkleSpeed, float Share)
{
	const FTwinkle Own = TwinkleOf(PlaceUnits, Share);
	if (!Own.bOn) return 0.f;
	const FVector3f Place(PlaceUnits);
	const float T = Seconds * TwinkleSpeed * Own.Speed;
	const float X = FMath::Frac(Place.X * .000731f) * UE_TWO_PI, Y = FMath::Frac(Place.Y * .000913f) * UE_TWO_PI, Z = FMath::Frac(Place.Z * .000577f) * UE_TWO_PI;
	return Twinkle * Own.Amount * (FMath::Sin(T * 2.3f + X) + .6f * FMath::Sin(T * 3.7f + Y) + .4f * FMath::Sin(T * 6.1f + Z)) * .5f;
}

float Darkness(float DayFraction) { return PersonalFarWindows::NightAmount(DayFraction); }

float Amount(float X, float Y, float CoreRadius, float HaloRadius, float CoreStrength, float HaloStrength, float Tall)
{
	const float Core = FMath::Max(CoreRadius, 1.e-4f), Halo = FMath::Max(HaloRadius, 1.e-4f);
	const float R = FMath::Sqrt(X * X + Y * Y), Soft = FMath::Square(1.f - FMath::Min(R / Halo, 1.f));
	if (Tall <= 0.f) return CoreStrength * FMath::Exp(-FMath::Square(R / Core)) + HaloStrength * HaloBase * Soft;
	return CoreStrength * (1.f - FlameBody) * FlameShape(X / Core, Y / Core, Tall)
		+ HaloStrength * (FlameBody * FMath::Exp(-FMath::Square(R / (CoreShare * Halo))) + HaloBase * Soft);
}

float AmountBefore(float X, float Y, float CoreRadius, float HaloRadius, float CoreStrength, float HaloStrength, float Tall)
{
	if (Tall <= 0.f) return Amount(X, Y, CoreRadius, HaloRadius, CoreStrength, HaloStrength, 0.f);
	const float Core = FMath::Max(CoreRadius, 1.e-4f), Halo = FMath::Max(HaloRadius, 1.e-4f);
	const float QX = X / Halo, QY = Y / Halo, BodyHalf = CoreShare * Tall;
	const float Axis = FMath::Max(FMath::Abs(QY) - FMath::Max(BodyHalf - CoreShare, 0.f), 0.f);
	const float Soft = FMath::Square(1.f - FMath::Min(FMath::Sqrt(QX * QX + Axis * Axis), 1.f));
	return CoreStrength * (1.f - FlameBody) * FMath::Exp(-(X * X + Y * Y) / (Core * Core))
		+ HaloStrength * (FlameBody * FlameShape(QX / CoreShare, QY / CoreShare, Tall) + HaloBase * Soft);
}

float Flux(float CoreRadius, float HaloRadius, float CoreStrength, float HaloStrength, float Tall, bool bBefore)
{
	// The quad the material draws, and the same before: a flame's was higher than wide.
	const float Wide = FMath::Max(HaloRadius, CoreEdge * CoreRadius);
	const float High = Tall <= 0.f ? Wide : FMath::Max(bBefore ? HaloRadius * (CoreShare * Tall + 1.f - CoreShare) : HaloRadius, CoreRadius * CoreEdge * FlameHalf(Tall));
	// The core is small beside the halo: each on a grid of its own size, the halo's without the core.
	auto Over = [&](float HalfX, float HalfY, float Core, float Halo)
	{
		constexpr int32 Steps = 96;
		double Sum = 0.;
		for (int32 I = 0; I < Steps; ++I)
			for (int32 J = 0; J < Steps; ++J)
			{
				const float X = (2.f * (I + .5f) / Steps - 1.f) * HalfX, Y = (2.f * (J + .5f) / Steps - 1.f) * HalfY;
				Sum += bBefore ? AmountBefore(X, Y, CoreRadius, HaloRadius, Core, Halo, Tall) : Amount(X, Y, CoreRadius, HaloRadius, Core, Halo, Tall);
			}
		return float(Sum * (2. * HalfX / Steps) * (2. * HalfY / Steps));
	};
	const float CoreHalfY = Tall <= 0.f || bBefore ? CoreEdge * CoreRadius : CoreRadius * CoreEdge * FlameHalf(Tall);
	return Over(CoreEdge * CoreRadius, CoreHalfY, CoreStrength, 0.f) + Over(Wide, High, 0.f, HaloStrength);
}

namespace
{
	float Stepped(float Value, float Step) { return FMath::RoundToFloat(Value / Step) * Step; }
	/** A flame's height in widths as the sprites have it, for a kind's largest flame. */
	float TallOf(const FKindInfo& Kind, float OwnHeight = 1.f)
	{
		const float Width = FMath::Max(Kind.Width, FlameLowest);
		return FMath::Clamp(FMath::Max(Kind.Height, FlameLowest), Width * FlameTallLow, Width * FlameTallHigh) / Width * OwnHeight;
	}
	/** The core's radius in meters as the near light shows it. */
	float NearCore(const FKindInfo& Kind) { return Kind.Glow > 0.f ? GlowCore * Kind.Glow : TongueCore * FMath::Max(Kind.Width, FlameLowest); }
}

PersonalFarLightsTable::FKindValues StartValues(const FKindInfo& Kind)
{
	using namespace PersonalFarLightsTable;
	FKindValues Start;
	Start.bTuned = false;
	if (Kind.bRoom) return Start;
	Start.CoreStrength = StartCore;
	if (!Kind.bFlame)
	{
		Start.Strength = RoundStrength;
		Start.Size = RoundSize;
		Start.CoreSize = RoundCoreSize;
		return Start;
	}
	const float Width = FMath::Max(Kind.Width, FlameLowest);
	Start.Size = FMath::Clamp(Stepped(HaloWide * FMath::Pow(Width, HaloPower), .05f), SizeLow, SizeHigh);
	Start.CoreSize = FMath::Clamp(Stepped(NearCore(Kind) / (.5f * Width * Start.Size), .05f), CoreSizeLow, CoreSizeHigh);
	// The halo's reach in meters, the brightness a flame of this size has at Kind Strength 1, and the near flame's lit area.
	const float Reach = .5f * Width * Start.Size / CoreShare, Bright = FlameBrightness(ReferenceIntensity, FMath::Max(Kind.Height, FlameLowest), Width);
	const float Wanted = Kind.Glow > 0.f ? GlowFlux * Kind.Glow * Kind.Glow * FMath::Clamp(Kind.GlowOpacity, .05f, 1.f) : TongueFlux * Width * FMath::Max(Kind.Height, FlameLowest);
	const float AtOne = Bright * Flux(Reach * CoreShare * Start.CoreSize, Reach, Start.CoreStrength, 1.f, TallOf(Kind));
	Start.Strength = FMath::Clamp(Stepped(Wanted / FMath::Max(AtOne, 1.e-6f), .01f), .01f, StrengthHigh);
	return Start;
}

PersonalFarLightsTable::FKindValues Split(const PersonalFarLightsTable::FKindValues& Old, const FKindInfo& Kind)
{
	using namespace PersonalFarLightsTable;
	if (Kind.bRoom || Old.Strength <= 0.f) return Old;
	FKindValues Now = Old;
	Now.CoreStrength = StartCore;
	// Any radius: both sides of the comparison scale with it.
	float Halo = 1.f, Tall = 0.f;
	if (Kind.bFlame)
	{
		const float Width = FMath::Max(Kind.Width, FlameLowest);
		Now.CoreSize = FMath::Clamp(Stepped(NearCore(Kind) / (.5f * Width * Old.Size), .05f), CoreSizeLow, CoreSizeHigh);
		Halo = .5f * Width * Old.Size / CoreShare;
		Tall = TallOf(Kind, Old.Height);
	}
	else Now.CoreSize = RoundCoreSize;
	const float Before = Flux(Halo * CoreShare, Halo, 1.f, 1.f, Tall, true), After = Flux(Halo * CoreShare * Now.CoreSize, Halo, Now.CoreStrength, 1.f, Tall);
	Now.Strength = FMath::Clamp(Stepped(Old.Strength * Before / FMath::Max(After, 1.e-6f), .01f), .01f, StrengthHigh);
	return Now;
}

int32 Fill(const FIndex& Index)
{
	using namespace PersonalFarLightsTable;
	FTable Table = *Current();
	const bool bFromBefore = LoadedVersion() < FileVersion;
	int32 Started = 0;
	for (const FKindInfo& Kind : Index.Kinds)
	{
		FKindValues* Found = Table.Kinds.Find(Key(Kind.Setup, Kind.bRoom));
		if (!Found)
		{
			Table.Kinds.Add(Key(Kind.Setup, Kind.bRoom), Kind.Start);
			++Started;
		}
		else if (bFromBefore && Found->bTuned && Found->CoreStrength == 1.f && Found->CoreSize == 1.f && Found->HaloStrength == 1.f && Found->HaloSize == 1.f)
			*Found = Split(*Found, Kind);
	}
	Replace(MoveTemp(Table));
	return Started;
}

FString KindName(const FKindInfo& Kind)
{
	if (!Kind.bRoom)
		for (const FNamed& Known : Named)
			if (Known.Setup == Kind.Setup) return Known.Name;
	if (Kind.bMixed) return FString::Printf(TEXT("Light %08X"), Kind.Setup);
	// Hue in degrees, saturation, value.
	const FLinearColor HSV = Kind.Color.LinearRGBToHSV();
	const float Hue = HSV.R;
	const TCHAR* Color = HSV.G < .15f ? TEXT("White") : Hue < 8.f || Hue >= 345.f ? TEXT("Red") : Hue < 12.f ? TEXT("Orange") : Hue < 70.f ? TEXT("Yellow")
		: Hue < 170.f ? TEXT("Green") : Hue < 200.f ? TEXT("Teal") : Hue < 260.f ? TEXT("Blue") : Hue < 300.f ? TEXT("Purple") : TEXT("Pink");
	const TCHAR* What = Kind.bRoom ? TEXT("Room Light") : !Kind.bFlame ? TEXT("Lamp") : Kind.Height >= 3.f ? TEXT("Fire") : TEXT("Flame");
	return FString::Printf(TEXT("%s %s"), Color, What);
}

FString KindText(const FKindInfo& Kind, const PersonalFarLightsTable::FKindValues& Values)
{
	return FString::Printf(TEXT("%s %08X (%s, %s)"), Values.Name.IsEmpty() ? *Kind.Name : *Values.Name, Kind.Setup, Kind.bRoom ? TEXT("room") : TEXT("outdoor"), *FString::FormatAsNumber(Kind.Count));
}

FString KindList(const FIndex& Index, const PersonalFarLightsTable::FTable& Table)
{
	return FString::JoinBy(Index.Kinds, TEXT("\n"), [&](const FKindInfo& Kind) { return KindText(Kind, Table.Of(Kind.Setup, Kind.bRoom)); });
}

TMap<uint64, FFact> FactsOf(TConstArrayView<PersonalFarLightsReach::FLightWay> Ways)
{
	using PersonalFarLightsReach::EWay;
	TMap<uint64, FFact> Facts;
	for (const PersonalFarLightsReach::FLightWay& Way : Ways)
	{
		FFact& Fact = Facts.FindOrAdd(PersonalFarLightsReach::Key(Way.Landblock, Way.Place, Way.Color));
		Fact.bInReach |= Way.Way == EWay::OwnInReach || Way.Way == EWay::NextInReach;
		Fact.bInside |= Way.bInside;
		Fact.Setup = Way.Setup;
		Fact.Object = Way.Object;
		Fact.Sides = Way.Sides;
		Fact.bEffect = Way.bEffect;
		if (!Way.bFlame) continue;
		Fact.bFlame = true;
		Fact.Flame = Way.Flame;
	}
	return Facts;
}

int32 MakeIndex(TArray<PersonalWorldIndex::FLight>&& Lights, const TMap<uint64, FFact>* Facts, FIndex& Out, TArray<PersonalFarLightsReach::FOpening>&& Openings,
	TConstArrayView<PersonalFarLightsReach::FLightWay> Ways)
{
	auto BlockOf = [](uint16 Landblock) { return int32(Landblock >> 8) * Blocks + int32(Landblock & 0xFF); };
	auto InWorld = [](uint16 Landblock) { return (Landblock >> 8) < Blocks && (Landblock & 0xFF) < Blocks; };
	Out = FIndex();
	Out.Lights = MoveTemp(Lights);
	// The flames of objects with no light, as lights like the pack's: their facts are found by the same key.
	if (Facts)
		for (const PersonalFarLightsReach::FLightWay& Way : Ways)
		{
			if (!Way.bEffect || !InWorld(Way.Landblock)) continue;
			PersonalWorldIndex::FLight& Light = Out.Lights.AddDefaulted_GetRef();
			Light.Landblock = Way.Landblock;
			Light.Source = PersonalWorldIndex::ESource::StaticObject;
			Light.Place = Way.Place;
			Light.Color = Way.Color;
			Light.Intensity = Way.Intensity;
			Light.Falloff = Way.Falloff;
			++Out.Effects;
		}
	Out.Lights.RemoveAll([&](const PersonalWorldIndex::FLight& Light) { return !InWorld(Light.Landblock); });
	Out.Lights.StableSort([&](const PersonalWorldIndex::FLight& A, const PersonalWorldIndex::FLight& B) { return BlockOf(A.Landblock) < BlockOf(B.Landblock); });
	Out.First.Init(0, Blocks * Blocks + 1);
	for (const auto& Light : Out.Lights) ++Out.First[BlockOf(Light.Landblock) + 1];
	for (int32 I = 0; I < Blocks * Blocks; ++I) Out.First[I + 1] += Out.First[I];
	Out.InReach.Init(false, Out.Lights.Num());
	Out.Inside.Init(false, Out.Lights.Num());
	Out.Beside.Init(false, Out.Lights.Num());
	Out.Kind.Init(INDEX_NONE, Out.Lights.Num());
	Out.FlameOf.Init(INDEX_NONE, Out.Lights.Num());
	Out.Sides.Init(FVector4f(0.f, 0.f, 0.f, 0.f), Out.Lights.Num());
	Out.Object.Init(FVector3f::ZeroVector, Out.Lights.Num());

	// The kinds, as they are met; put in order at the end.
	TMap<uint64, int32> KindAt;
	TArray<FLinearColor> FirstColor;
	TArray<int32> Samples;
	auto KindFor = [&](uint32 Setup, bool bRoom, const FLinearColor& Color)
	{
		int32& At = KindAt.FindOrAdd(PersonalFarLightsTable::Key(Setup, bRoom), INDEX_NONE);
		if (At == INDEX_NONE)
		{
			At = Out.Kinds.AddDefaulted();
			Out.Kinds[At].Setup = Setup;
			Out.Kinds[At].bRoom = bRoom;
			FirstColor.Add(Color);
			Samples.Add(0);
		}
		FKindInfo& Kind = Out.Kinds[At];
		Kind.Color += Color;
		++Samples[At];
		const FLinearColor Apart = Color - FirstColor[At];
		Kind.bMixed |= FMath::Max3(FMath::Abs(Apart.R), FMath::Abs(Apart.G), FMath::Abs(Apart.B)) > .2f;
		return At;
	};
	int32 Found = 0;
	if (Facts)
		for (int32 I = 0; I < Out.Lights.Num(); ++I)
		{
			const auto& Light = Out.Lights[I];
			const FFact* Fact = Facts->Find(PersonalFarLightsReach::Key(Light.Landblock, Light.Place, Light.Color));
			if (!Fact) continue;
			if (Fact->bInReach)
			{
				Out.InReach[I] = true;
				++Found;
			}
			if (Light.Source >= PersonalWorldIndex::ESource::OpenRoom) continue;
			if (Fact->bFlame) Out.FlameOf[I] = Out.Flames.Add(Fact->Flame);
			Out.Inside[I] = Fact->bInside;
			Out.Sides[I] = Fact->Sides;
			Out.Object[I] = Fact->Object;
			if (Fact->bInside) continue;
			if (Fact->Setup == 0) continue;
			const int32 At = KindFor(Fact->Setup, false, Fact->bFlame ? Fact->Flame.Color : FLinearColor(FColor(Light.Color)));
			Out.Kind[I] = At;
			FKindInfo& Kind = Out.Kinds[At];
			++Kind.Count;
			Kind.Amount += Brightness(Light.Intensity, Light.Falloff) * Light.Falloff;
			Kind.LightColor += PersonalFarLightsFlames::FullLevel(FLinearColor(FColor(Light.Color)));
			if (!Fact->bFlame) continue;
			Kind.bFlame = true;
			Kind.bEffect = Fact->bEffect;
			Kind.bFixture |= Fact->Flame.bFixture;
			if (Fact->Flame.bFixture && (Out.LeastFixture <= 0.f || Fact->Flame.FixtureRadius < Out.LeastFixture)) Out.LeastFixture = Fact->Flame.FixtureRadius;
			Kind.bLit = Fact->Flame.bLit;
			if (Fact->Flame.Height < Kind.Height) continue;
			Kind.Height = Fact->Flame.Height;
			Kind.Width = Fact->Flame.Width;
			Kind.Glow = Fact->Flame.Glow;
			Kind.GlowOpacity = Fact->Flame.GlowOpacity;
		}

	// The lights with no flame that stand with one, by landblock.
	for (int32 Block = 0; Block < Blocks * Blocks; ++Block)
		for (int32 I = Out.First[Block]; I < Out.First[Block + 1]; ++I)
		{
			if (Out.FlameOf[I] != INDEX_NONE || Out.Lights[I].Source >= PersonalWorldIndex::ESource::OpenRoom || Out.Inside[I]) continue;
			for (int32 J = Out.First[Block]; J < Out.First[Block + 1] && !Out.Beside[I]; ++J)
				if (Out.FlameOf[J] != INDEX_NONE && !Out.Inside[J] && FVector3f::Dist(Out.Flames[Out.FlameOf[J]].Core, Out.Lights[I].Place) <= BesideMeters) Out.Beside[I] = true;
		}

	Out.Openings = MoveTemp(Openings);
	Out.Openings.RemoveAll([&](const PersonalFarLightsReach::FOpening& Opening) { return !InWorld(Opening.Landblock); });
	Out.Openings.StableSort([&](const PersonalFarLightsReach::FOpening& A, const PersonalFarLightsReach::FOpening& B) { return BlockOf(A.Landblock) < BlockOf(B.Landblock); });
	Out.FirstOpening.Init(0, Blocks * Blocks + 1);
	for (const auto& Opening : Out.Openings) ++Out.FirstOpening[BlockOf(Opening.Landblock) + 1];
	for (int32 I = 0; I < Blocks * Blocks; ++I) Out.FirstOpening[I + 1] += Out.FirstOpening[I];
	for (int32 Set = 0; Set < 2; ++Set)
	{
		Out.OpeningKind[Set].Init(INDEX_NONE, Out.Openings.Num());
		for (int32 I = 0; I < Out.Openings.Num(); ++I)
		{
			const PersonalFarLightsReach::FLit& Lit = Out.Openings[I].Lit[Set];
			if (Lit.Brightness <= 0.f) continue;
			const int32 At = KindFor(Lit.Setup, true, Lit.Color);
			Out.OpeningKind[Set][I] = At;
			if (Set == 0) continue;
			++Out.Kinds[At].Count;
			Out.Kinds[At].Amount += FMath::Min(Lit.Brightness, OpeningMost) * Lit.Falloff;
		}
	}

	// A room light's kind, for Select Nearest: the one its setup has at the openings.
	if (Facts)
		for (int32 I = 0; I < Out.Lights.Num(); ++I)
		{
			const auto& Light = Out.Lights[I];
			if (Light.Source < PersonalWorldIndex::ESource::OpenRoom && !Out.Inside[I]) continue;
			const FFact* Fact = Facts->Find(PersonalFarLightsReach::Key(Light.Landblock, Light.Place, Light.Color));
			if (const int32* At = Fact ? KindAt.Find(PersonalFarLightsTable::Key(Fact->Setup, true)) : nullptr) Out.Kind[I] = *At;
		}

	// Largest first.
	TArray<int32> Order, NewAt;
	for (int32 I = 0; I < Out.Kinds.Num(); ++I)
	{
		Out.Kinds[I].Color = Out.Kinds[I].Color / float(FMath::Max(Samples[I], 1));
		Out.Kinds[I].LightColor = Out.Kinds[I].LightColor / float(FMath::Max(Samples[I], 1));
		Out.Kinds[I].Name = KindName(Out.Kinds[I]);
		Out.Kinds[I].Start = StartValues(Out.Kinds[I]);
		Order.Add(I);
	}
	Order.Sort([&](int32 A, int32 B)
	{
		const FKindInfo& One = Out.Kinds[A];
		const FKindInfo& Two = Out.Kinds[B];
		return One.Amount != Two.Amount ? One.Amount > Two.Amount : PersonalFarLightsTable::Key(One.Setup, One.bRoom) < PersonalFarLightsTable::Key(Two.Setup, Two.bRoom);
	});
	NewAt.SetNum(Order.Num());
	TArray<FKindInfo> Sorted;
	for (int32 I = 0; I < Order.Num(); ++I)
	{
		NewAt[Order[I]] = I;
		Sorted.Add(MoveTemp(Out.Kinds[Order[I]]));
	}
	Out.Kinds = MoveTemp(Sorted);
	for (int32& Kind : Out.Kind) if (Kind != INDEX_NONE) Kind = NewAt[Kind];
	for (TArray<int32>& Set : Out.OpeningKind)
		for (int32& Kind : Set) if (Kind != INDEX_NONE) Kind = NewAt[Kind];
	return Found;
}

void Build(const FIndex& Index, FIntPoint Center, const FRules& Rules, TArray<FSprite>& Out, FCounts* Counts)
{
	using ESource = PersonalWorldIndex::ESource;
	using PersonalFarLightsTable::FKindValues;
	Out.Reset();
	FCounts Made;
	if (!Rules.bDungeon && Index.First.Num() == Blocks * Blocks + 1)
	{
		TArray<FKindValues> Values;
		Values.SetNum(Index.Kinds.Num());
		if (Rules.Table)
			for (int32 I = 0; I < Values.Num(); ++I) Values[I] = PersonalFarLightsTable::Drawn(Rules.Table->Of(Index.Kinds[I].Setup, Index.Kinds[I].bRoom), Rules.Untuned);
		const FKindValues Plain;
		auto Parts = [](FSprite& Sprite, const FKindValues& Own)
		{
			Sprite.CoreStrength = Own.CoreStrength;
			Sprite.CoreSize = Own.CoreSize;
			Sprite.HaloStrength = Own.HaloStrength;
			Sprite.HaloSize = Own.HaloSize;
		};
		const int32 Set = Rules.RoomLights >= 2 ? 1 : 0;
		const bool bOpenings = Rules.RoomLights > 0 && Index.FirstOpening.Num() == Blocks * Blocks + 1;
		for (int32 X = FMath::Max(Center.X - Rules.Reach, 0); X <= FMath::Min(Center.X + Rules.Reach, Blocks - 1); ++X)
			for (int32 Y = FMath::Max(Center.Y - Rules.Reach, 0); Y <= FMath::Min(Center.Y + Rules.Reach, Blocks - 1); ++Y)
			{
				const int32 From = Index.First[X * Blocks + Y], To = Index.First[X * Blocks + Y + 1];
				const int32 FromOpening = bOpenings ? Index.FirstOpening[X * Blocks + Y] : 0, ToOpening = bOpenings ? Index.FirstOpening[X * Blocks + Y + 1] : 0;
				if (From == To && FromOpening == ToOpening) continue;
				const FVector Corner(X * double(BlockMeters), Y * double(BlockMeters), 0.);
				// No point of the landblock is further from a player in Center than this.
				const float Furthest = (FMath::Max(FMath::Abs(X - Center.X), FMath::Abs(Y - Center.Y)) + 1) * BlockMeters * UE_SQRT_2;
				const bool bRoomsShow = Furthest > Rules.RoomsEnd * PersonalFarScenery::RoomsFadeStartFraction;
				for (int32 I = From; I < To; ++I)
				{
					const PersonalWorldIndex::FLight& Light = Index.Lights[I];
					const FVector Place = Corner + FVector(Light.Place);
					const FLinearColor Color = FLinearColor(FColor(Light.Color));
					// A room light shows at the openings it reaches, below.
					if (Light.Source >= ESource::OpenRoom || (Index.Inside.IsValidIndex(I) && Index.Inside[I])) continue;
					if (Index.Beside.IsValidIndex(I) && Index.Beside[I]) continue;
					const int32 Kind = Index.Kind.IsValidIndex(I) && Values.IsValidIndex(Index.Kind[I]) ? Index.Kind[I] : INDEX_NONE;
					const FKindValues& Own = Kind != INDEX_NONE ? Values[Kind] : Plain;
					const PersonalFarLightsFlames::FFlame* Flame = Index.FlameOf.IsValidIndex(I) && Index.Flames.IsValidIndex(Index.FlameOf[I]) ? &Index.Flames[Index.FlameOf[I]] : nullptr;
					FSprite Sprite;
					if (Flame)
					{
						// On the client's flame, where it is brightest, with its shape and color.
						const float Width = FMath::Max(Flame->Width, FlameLowest);
						const float Height = FMath::Clamp(FMath::Max(Flame->Height, FlameLowest), Width * FlameTallLow, Width * FlameTallHigh);
						Sprite.Kind = EKind::Flame;
						Sprite.Place = Corner + FVector(Flame->Core) + FVector(0., 0., Own.Lift);
						Sprite.Color = Flame->Color;
						Sprite.Width = Width * Own.Size;
						Sprite.Height = Height * Own.Size * Own.Height * Rules.FlameHeight;
						Sprite.Radius = .5f * Sprite.Width / CoreShare;
						Sprite.Brightness = FlameBrightness(Light.Intensity, Height, Width) * Own.Strength;
						Sprite.bTwinkle = Own.bTwinkle;
						// It changes over with the client's own flame by a share: full until the client draws that.
						Sprite.bHandoff = true;
						Sprite.bNear = FMath::Max(FMath::Abs(X - Center.X), FMath::Abs(Y - Center.Y)) <= NearRing;
						Sprite.Cut = FMath::Max(Flame->Reach * (Flame->bFixture ? FixtureReach : 1.f) - Rules.Handoff, 0.f);
						Sprite.Object = Corner + FVector(Index.Object.IsValidIndex(I) ? Index.Object[I] : Light.Place);
						Sprite.Setup = Kind != INDEX_NONE ? Index.Kinds[Kind].Setup : 0;
						Sprite.bPoint = Flame->bFixture;
					}
					else
					{
						Sprite.Place = Place;
						Sprite.Color = Color;
						Sprite.Radius = Light.Falloff * Own.Size;
						Sprite.Brightness = Brightness(Light.Intensity, Light.Falloff) * Own.Strength;
					}
					if (Own.Strength <= 0.f) continue;
					Parts(Sprite, Own);
					Sprite.Color = PersonalFarLightsTable::Tinted(Sprite.Color, Own.Tint);
					if (Index.Sides.IsValidIndex(I)) Sprite.Sides = Index.Sides[I];
					if (!Flame)
					{
						// The client draws no light for it: full from 100 m, as before.
						Sprite.FadeEnd = FMath::Max(PersonalFarLightsFlames::DefaultReach - Rules.Handoff, 0.f);
						Sprite.FadeStart = FMath::Max(Sprite.FadeEnd - Rules.HandoffBand, 0.f);
					}
					Out.Add(Sprite);
					++Made.Outdoor;
					Made.Flames += Flame != nullptr;
				}
				for (int32 I = FromOpening; I < ToOpening; ++I)
				{
					const PersonalFarLightsReach::FOpening& Opening = Index.Openings[I];
					const PersonalFarLightsReach::FLit& Lit = Opening.Lit[Set];
					const int32 Kind = Index.OpeningKind[Set][I];
					if (Lit.Brightness <= 0.f || !Values.IsValidIndex(Kind)) continue;
					const float Strength = Values[Kind].Strength * Rules.RoomStrength;
					if (!bRoomsShow || Strength <= 0.f) continue;
					// A point of light at the opening, seen from the outside. It fades in where the far rooms end.
					FSprite& Sprite = Out.AddDefaulted_GetRef();
					Sprite.Kind = EKind::Opening;
					Sprite.bRoom = true;
					Sprite.Place = Corner + FVector(Opening.Place);
					Sprite.Normal = Opening.Normal;
					Sprite.Color = Lit.Color;
					Sprite.Radius = Lit.Falloff * Values[Kind].Size;
					Sprite.Brightness = FMath::Min(Lit.Brightness, OpeningMost) * Strength;
					Parts(Sprite, Values[Kind]);
					Sprite.Color = PersonalFarLightsTable::Tinted(Sprite.Color, Values[Kind].Tint);
					Sprite.FadeEnd = Rules.RoomsEnd;
					Sprite.FadeStart = Rules.RoomsEnd * PersonalFarScenery::RoomsFadeStartFraction;
					++Made.Room;
				}
			}
	}
	if (Counts) *Counts = Made;
}

int32 NearestKind(const FIndex& Index, const FVector& From, double* Far, ENearest Among)
{
	auto CornerOf = [](uint16 Landblock) { return FVector((Landblock >> 8) * double(BlockMeters), (Landblock & 0xFF) * double(BlockMeters), 0.); };
	int32 Best = INDEX_NONE;
	double Nearest = MAX_dbl;
	auto Take = [&](int32 Kind, const FVector& Place)
	{
		if (!Index.Kinds.IsValidIndex(Kind) || (Among != ENearest::Any && Index.Kinds[Kind].bRoom != (Among == ENearest::Room))) return;
		const double Away = FVector::DistSquared(Place, From);
		if (Away >= Nearest) return;
		Nearest = Away;
		Best = Kind;
	};
	for (int32 I = 0; I < Index.Lights.Num(); ++I)
	{
		FVector3f Place = Index.Lights[I].Place;
		if (const int32 Flame = Index.FlameOf[I]; Flame != INDEX_NONE) Place = Index.Flames[Flame].Core;
		Take(Index.Kind[I], CornerOf(Index.Lights[I].Landblock) + FVector(Place));
	}
	for (int32 I = 0; I < Index.Openings.Num(); ++I) Take(Index.OpeningKind[1][I], CornerOf(Index.Openings[I].Landblock) + FVector(Index.Openings[I].Place));
	if (Far) *Far = Best != INDEX_NONE ? FMath::Sqrt(Nearest) : 0.;
	return Best;
}

TArray<FPlace> Places(const FIndex& Index, int32 Kind, const FVector& From)
{
	TArray<FPlace> Found;
	if (!Index.Kinds.IsValidIndex(Kind)) return Found;
	auto CornerOf = [](uint16 Landblock) { return FVector((Landblock >> 8) * double(BlockMeters), (Landblock & 0xFF) * double(BlockMeters), 0.); };
	if (Index.Kinds[Kind].bRoom)
	{
		for (int32 I = 0; I < Index.Openings.Num(); ++I)
			if (Index.OpeningKind[1][I] == Kind || Index.OpeningKind[0][I] == Kind) Found.Add({CornerOf(Index.Openings[I].Landblock) + FVector(Index.Openings[I].Place), FVector(Index.Openings[I].Normal)});
	}
	else
		for (int32 I = 0; I < Index.Lights.Num(); ++I)
			if (Index.Kind[I] == Kind)
				Found.Add({CornerOf(Index.Lights[I].Landblock) + FVector(Index.FlameOf[I] != INDEX_NONE ? Index.Flames[Index.FlameOf[I]].Base : Index.Lights[I].Place), FVector::ZeroVector});
	// Two as far away stay in the index's order.
	Found.StableSort([&](const FPlace& A, const FPlace& B) { return FVector::DistSquared(A.Target, From) < FVector::DistSquared(B.Target, From); });
	return Found;
}

FString PlaceLine(const FPlace& Place, bool bRoom, const FVector& From)
{
	const FVector& Target = Place.Target;
	// Outside an opening; else on the side the player comes from.
	FVector2D Away = Place.Out.Size2D() > .3 ? FVector2D(Place.Out).GetSafeNormal() : FVector2D(From - Target).GetSafeNormal();
	if (Away.IsNearlyZero()) Away = FVector2D(0., -1.);
	const double Highest = Blocks * double(BlockMeters) - .01;
	const FVector Stand(FMath::Clamp(Target.X + Away.X * (bRoom ? 6. : 4.), 0., Highest), FMath::Clamp(Target.Y + Away.Y * (bRoom ? 6. : 4.), 0., Highest), Target.Z);
	const int32 BlockX = FMath::FloorToInt32(Stand.X / BlockMeters), BlockY = FMath::FloorToInt32(Stand.Y / BlockMeters);
	const double X = Stand.X - BlockX * double(BlockMeters), Y = Stand.Y - BlockY * double(BlockMeters);
	const uint32 Cell = uint32(FMath::Clamp(int32(X / 24.), 0, 7) * 8 + FMath::Clamp(int32(Y / 24.), 0, 7) + 1);
	// The server's identity faces north; a turn about the vertical toward the light.
	const double Turn = FMath::Atan2(Away.X, -Away.Y);
	return FString::Printf(TEXT("@teleloc 0x%02X%02X%04X %.6f %.6f %.6f %.6f 0.000000 0.000000 %.6f"), BlockX, BlockY, Cell, X, Y, Stand.Z, FMath::Cos(.5 * Turn), FMath::Sin(.5 * Turn));
}

FString GoLine(const FIndex& Index, int32 Kind, const FVector& From)
{
	const TArray<FPlace> Found = Places(Index, Kind, From);
	return Found.IsEmpty() ? FString() : PlaceLine(Found[0], Index.Kinds[Kind].bRoom, From);
}

int64 FMesh::Bytes() const { return int64(Vertices.Num()) * sizeof(FProcMeshVertex) + int64(Triangles.Num()) * sizeof(uint32); }

FVector Origin(FIntPoint Center, float WorldScale)
{
	return FACEPosition::AceVectorToUnreal(FVector(Center.X * double(BlockMeters), Center.Y * double(BlockMeters), 0.), WorldScale);
}

void MakeMesh(TConstArrayView<FSprite> Sprites, FIntPoint Center, float WorldScale, FMesh& Out)
{
	Out = FMesh();
	const int32 Corners = Sprites.Num() * 4;
	Out.Vertices.Reserve(Corners);
	Out.Corner.Reserve(Corners);
	Out.Core.Reserve(Corners);
	Out.Halo.Reserve(Corners);
	Out.Fade.Reserve(Corners);
	Out.Normals.Reserve(Corners);
	Out.Tangents.Reserve(Corners);
	Out.Colors.Reserve(Corners);
	Out.Triangles.Reserve(Sprites.Num() * 6);
	const FVector Middle = Origin(Center, WorldScale);
	static const FVector2D Quad[4] = {{-1., -1.}, {1., -1.}, {1., 1.}, {-1., 1.}};
	for (const FSprite& Sprite : Sprites)
	{
		const int32 First = Out.Vertices.Num();
		const FVector Place = FACEPosition::AceVectorToUnreal(Sprite.Place, WorldScale) - Middle;
		// The color at full level in the vertex, its level with the brightness: eight bits keep the hue of a dim light.
		const float Level = FMath::Max(FMath::Max3(Sprite.Color.R, Sprite.Color.G, Sprite.Color.B), 1.e-4f);
		FColor Color = FLinearColor(Sprite.Color.R / Level, Sprite.Color.G / Level, Sprite.Color.B / Level).ToFColor(false);
		Color.A = Sprite.FadeEnd > 0.f ? uint8(FMath::FloorToInt32(255.f * FMath::Clamp(Sprite.FadeStart / FMath::Max(Sprite.FadeEnd, 1.e-4f), 0.f, 1.f))) : ShareByte(Sprite.Far);
		const double Tall = FMath::Max(Sprite.Height / FMath::Max(Sprite.Width, 1.e-4f), .1f);
		const double Kind = Sprite.Kind == EKind::Flame ? (Sprite.bTwinkle ? Tall : -Tall)
			: Sprite.Kind == EKind::Opening ? FMesh::KindOpening : FMesh::KindLight;
		// East is -X.
		const FVector2D Steps(1 + 32 * AheadSteps(Sprite.Sides.Y) + AheadSteps(Sprite.Sides.X), 1 + 32 * AheadSteps(Sprite.Sides.Z) + AheadSteps(Sprite.Sides.W));
		FVector Normal = FVector::UpVector, Side = FVector::ForwardVector;
		if (Sprite.Kind == EKind::Opening)
		{
			Normal = FACEPosition::AceVectorToUnreal(FVector(Sprite.Normal)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			Side = FVector::CrossProduct(FVector::UpVector, Normal).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		}
		for (int32 I = 0; I < 4; ++I)
		{
			Out.Vertices.Add(Place);
			Out.Corner.Add(Quad[I] * Steps);
			Out.Core.Emplace(Sprite.Radius * CoreShare * Sprite.CoreSize * WorldScale, Sprite.Brightness * Sprite.CoreStrength * Level);
			Out.Halo.Emplace(Sprite.Radius * Sprite.HaloSize * WorldScale, Sprite.Brightness * Sprite.HaloStrength * Level);
			Out.Fade.Emplace(Sprite.bHandoff ? -Sprite.Cut : Sprite.FadeEnd, Kind);
			Out.Normals.Add(Normal);
			Out.Tangents.Emplace(Side, false);
			Out.Colors.Add(Color);
		}
		Out.Triangles.Append({First, First + 1, First + 2, First, First + 2, First + 3});
	}
}

void SetParameters(UMaterialInstanceDynamic& Material, const FSettings& With, float Night, float WorldScale, float ObjectsEnd)
{
	Material.SetScalarParameterValue(TEXT("SizeScale"), With.Size);
	Material.SetScalarParameterValue(TEXT("CoreStrength"), With.CoreStrength);
	Material.SetScalarParameterValue(TEXT("CoreSize"), With.CoreSize);
	Material.SetScalarParameterValue(TEXT("HaloStrength"), With.HaloStrength);
	Material.SetScalarParameterValue(TEXT("HaloSize"), With.HaloSize);
	Material.SetScalarParameterValue(TEXT("LowestPixels"), With.LowestPixels);
	Material.SetScalarParameterValue(TEXT("FogHalo"), With.FogHalo);
	Material.SetScalarParameterValue(TEXT("Twinkle"), With.Twinkle);
	Material.SetScalarParameterValue(TEXT("TwinkleSpeed"), With.TwinkleSpeed);
	Material.SetScalarParameterValue(TEXT("FogDimming"), With.FogDimming);
	Material.SetScalarParameterValue(TEXT("FarDimming"), With.FarDimming);
	Material.SetScalarParameterValue(TEXT("FarStart"), With.FarDimmingStart * WorldScale);
	Material.SetScalarParameterValue(TEXT("FarEnd"), With.FarDimmingEnd * WorldScale);
	Material.SetScalarParameterValue(TEXT("TwinkleShare"), With.TwinkleShare);
	Material.SetScalarParameterValue(TEXT("LightGain"), With.Strength * Night);
	Material.SetScalarParameterValue(TEXT("RoomGain"), With.Strength * DayGain(Night, With.RoomDay));
	Material.SetScalarParameterValue(TEXT("PinFade"), With.PinFade);
	Material.SetScalarParameterValue(TEXT("PinLeast"), With.PinLeast);
	Material.SetScalarParameterValue(TEXT("TwinkleFull"), With.TwinkleFull);
	Material.SetScalarParameterValue(TEXT("UnitsAMeter"), WorldScale);
	Material.SetScalarParameterValue(TEXT("FlameCoreGain"), With.Strength * DayGain(Night, With.DayStrength));
	Material.SetScalarParameterValue(TEXT("FlameHaloGain"), With.Strength * DayGain(Night, With.DayStrength * With.DayHalo));
	Material.SetScalarParameterValue(TEXT("DepthSoft"), DepthSoftMeters * WorldScale);
	Material.SetScalarParameterValue(TEXT("WallsEnd"), ObjectsEnd * WorldScale);
	Material.SetScalarParameterValue(TEXT("RoomHalo"), With.RoomHalo);
}
}
