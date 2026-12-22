#include "Personal/PersonalFarLightsFlames.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Dat/ACESetupMeshBuilder.h"
#include "Personal/PersonalFarLightsNear.h"

namespace PersonalFarLightsFlames
{
namespace
{
	template <typename T, typename F> bool ReadDat(const FACEDatDatabase& Database, uint32 Id, T& Out, F&& Unpack)
	{
		TArray<uint8> Bytes;
		if (!Database.ReadFile(Id, Bytes)) return false;
		FACEDatCursor Cursor(Bytes);
		return Unpack(Cursor, Out);
	}

	float Safe(float Value, float Default = 0.f) { return FMath::IsFinite(Value) ? Value : Default; }

	/**
	 * The picture's average color as the client draws it, at full level, by the light of each pixel: its color times its alpha (an
	 * additive picture that does not use its alpha has 1 there). OutLevel: the average light, 0 for a black picture. And the share of the picture's width and height that is lit: 1 for an even picture, less for a spot in its middle
	 * (the spread of the light across it, against an even picture's).
	 */
	FLinearColor PictureColor(const FACEDatDecodedSurface& Picture, FVector2f& OutShare, float& OutLevel)
	{
		OutShare = FVector2f(1.f, 1.f);
		FLinearColor Color = FLinearColor::White;
		OutLevel = 1.f;
		if (Picture.bIsSolid) Color = Picture.SolidColor;
		else if (Picture.bHasPixels && Picture.Width > 0 && Picture.Height > 0 && Picture.Pixels.Num() >= Picture.Width * Picture.Height)
		{
			double R = 0., G = 0., B = 0., Light = 0., SumX = 0., SumY = 0., SumXX = 0., SumYY = 0.;
			for (int32 Y = 0; Y < Picture.Height; ++Y)
				for (int32 X = 0; X < Picture.Width; ++X)
				{
					const FColor& Pixel = Picture.Pixels[Y * Picture.Width + X];
					const FLinearColor Linear(Pixel);
					const double Share = Pixel.A / 255.;
					R += Linear.R * Share;
					G += Linear.G * Share;
					B += Linear.B * Share;
					const double Lit = FMath::Max3(Linear.R, Linear.G, Linear.B) * Share, U = (X + .5) / Picture.Width, V = (Y + .5) / Picture.Height;
					Light += Lit;
					SumX += Lit * U;
					SumY += Lit * V;
					SumXX += Lit * U * U;
					SumYY += Lit * V * V;
				}
			const double Pixels = double(Picture.Width) * Picture.Height;
			Color = FLinearColor(float(R / Pixels), float(G / Pixels), float(B / Pixels));
			if (Light > 0.)
			{
				// An even picture's spread is 1 / sqrt(12).
				const double SpreadX = FMath::Sqrt(FMath::Max(SumXX / Light - FMath::Square(SumX / Light), 0.)), SpreadY = FMath::Sqrt(FMath::Max(SumYY / Light - FMath::Square(SumY / Light), 0.));
				OutShare = FVector2f(FMath::Clamp(float(SpreadX * FMath::Sqrt(12.)), .05f, 1.f), FMath::Clamp(float(SpreadY * FMath::Sqrt(12.)), .05f, 1.f));
			}
		}
		OutLevel = FMath::Clamp(FMath::Max3(Color.R, Color.G, Color.B), 0.f, 1.f);
		return FullLevel(Color);
	}

	/** A particle at one age of its life: its middle, half the height of its picture, its opacity. */
	struct FSpot
	{
		FVector3f At;
		float Half, Opacity;
	};

	/** The brightest height of the spots together, and the middle of the spots that make it. Where a stretch is as bright, its middle. */
	FVector3f Brightest(TConstArrayView<FSpot> Spots, float Low, float High)
	{
		constexpr int32 Steps = 64;
		auto Given = [](const FSpot& Spot, float Z) { return Spot.Opacity * FMath::Exp(-FMath::Square((Z - Spot.At.Z) / FMath::Max(Spot.Half, .01f))); };
		float Level[Steps + 1], Most = 0.f;
		for (int32 I = 0; I <= Steps; ++I)
		{
			Level[I] = 0.f;
			for (const FSpot& Spot : Spots) Level[I] += Given(Spot, FMath::Lerp(Low, High, float(I) / Steps));
			Most = FMath::Max(Most, Level[I]);
		}
		float Sum = 0.f, Z = 0.f;
		for (int32 I = 0; I <= Steps; ++I)
		{
			if (Level[I] < .95f * Most) continue;
			Sum += Level[I];
			Z += Level[I] * FMath::Lerp(Low, High, float(I) / Steps);
		}
		Z = Sum > 0.f ? Z / Sum : .5f * (Low + High);
		FVector2f Middle(0.f, 0.f);
		float Weight = 0.f;
		for (const FSpot& Spot : Spots)
		{
			const float Share = Given(Spot, Z) + 1.e-6f;
			Middle += FVector2f(Spot.At.X, Spot.At.Y) * Share;
			Weight += Share;
		}
		return FVector3f(Middle.X / Weight, Middle.Y / Weight, Z);
	}
}

float PointLuminosity(const FACEDatDecodedSurface& Picture)
{
	FLinearColor Color = FLinearColor::White;
	if (Picture.bIsSolid) Color = Picture.SolidColor;
	else if (Picture.bHasPixels && Picture.Pixels.Num() > 0)
	{
		double R = 0., G = 0., B = 0., Weight = 0.;
		for (const FColor& Pixel : Picture.Pixels)
		{
			const float Share = FMath::Max(Pixel.A / 255.f, FMath::Max3(Pixel.R, Pixel.G, Pixel.B) / 255.f);
			if (Share < .04f) continue;
			R += Pixel.R * Share;
			G += Pixel.G * Share;
			B += Pixel.B * Share;
			Weight += Share;
		}
		if (Weight <= KINDA_SMALL_NUMBER) return 0.f;
		Color = FLinearColor(float(R / (Weight * 255.)), float(G / (Weight * 255.)), float(B / (Weight * 255.)), 1.f);
	}
	else return 0.f;
	const float Luminance = Color.GetLuminance();
	return Luminance <= KINDA_SMALL_NUMBER || (Luminance < .08f && Picture.Luminosity < .2f) ? 0.f : Picture.Luminosity;
}

void ReadEmitters(const FACEDatDatabase& Portal, FACEDatTextureResolver& Textures, const FACEDatSetupModel& Setup, TArray<FEmitter>& Out)
{
	Out.Reset();
	FACEDatPhysicsScript Script;
	// As the client: a live actor with a script only for a 0x33 default script (ACELandblockActor.cpp, TrySpawnOneScenery).
	if ((Setup.DefaultScript >> 24) != 0x33 || !ReadDat(Portal, Setup.DefaultScript, Script, &ACEDatUnpack::UnpackPhysicsScript)) return;
	// The client's own reading of a particle model, with its degrade table.
	FACESetupMeshBuilder Models(const_cast<FACEDatDatabase*>(&Portal), nullptr, &Textures);
	const TArray<FTransform3f>& Frames = Setup.DefaultPlacementFrames;
	// UACEDatSubsystem::TryGetSetupFixtureLight: the light such a card is replaced with.
	const FACEDatLightInfo* Light = nullptr;
	for (const auto& Pair : Setup.Lights)
		if (Pair.Value.Intensity > 0.f && Pair.Value.Falloff > 0.f && (Pair.Value.Color & 0xFFFFFFu) != 0)
		{
			Light = &Pair.Value;
			break;
		}
	for (const FACEDatPhysicsScriptEntry& Entry : Script.Entries)
	{
		const FACEDatAnimationHook& Hook = Entry.Hook;
		if (Hook.Type != EACEAnimationHookType::CreateParticle && Hook.Type != EACEAnimationHookType::CreateBlockingParticle) continue;
		FACEDatParticleEmitterInfo Info;
		if (!ReadDat(Portal, Hook.Id, Info, &ACEDatUnpack::UnpackParticleEmitterInfo)) continue;
		// UACEScriptComponent::CreateEmitter: only the hardware model is drawn, and two models never.
		const uint32 Draw = Info.HwGfxObjId;
		if (Draw == 0 || Draw == 0x010001ECu || Draw == 0x0100168Bu) continue;
		FEmitter& Emitter = Out.AddDefaulted_GetRef();
		Emitter.Id = Hook.Id;
		Emitter.bLasting = Info.TotalSeconds <= 0. && Info.TotalParticles == 0;
		Emitter.Life = float(FMath::Max(Info.Lifespan, 0.));
		Emitter.Type = FMath::Clamp(Info.ParticleType, 1, 12);

		// Particle::Init: the part's frame without its scale, or the object's for part -1; then the hook's offset. The part's
		// frame is the default placement's, as the client's live actor has it (a part its default animation turns is not followed).
		const FVector3f HookOrigin = Hook.Frame.GetTranslation();
		const int32 Part = Hook.PartIndex == 0xFFFFFFFFu ? -1 : int32(Hook.PartIndex);
		FQuat4f Turn = FQuat4f::Identity;
		Emitter.Birth = HookOrigin;
		if (Frames.IsValidIndex(Part))
		{
			Turn = Frames[Part].GetRotation();
			Emitter.Birth = Frames[Part].GetTranslation() + Turn.RotateVector(HookOrigin);
		}

		// The picture: its size, color and reach.
		FVector2f Size(0.f, 0.f);
		FACEDatGfxObj Model;
		if (Models.LoadGfxObj(Draw, Model))
		{
			// IsFixtureHalo: a wall torch's, a lamp's and two colored sconces' card, still, of one size, for ever, a single one that faces the camera.
			Emitter.bFixture = Light && Hook.Type == EACEAnimationHookType::CreateParticle && Model.DrawMode == 2 && Info.ParticleType == 1 && Info.MaxParticles == 1 && !Info.TotalParticles && Info.TotalSeconds <= 0.
				&& Info.StartScale >= 1.f && Info.StartScale == Info.FinalScale && Info.StartTrans == Info.FinalTrans && (Draw == 0x0100160Du || Draw == 0x010016FDu || Draw == 0x01001748u || Draw == 0x01001749u);
			// UACEScriptComponent::CreateEmitter: the light's falloff times 1.3.
			if (Emitter.bFixture) Emitter.FixtureRadius = Light->Falloff * 1.3f;
			Emitter.Reach = Model.MaxDegradeDistance > 0.f ? Model.MaxDegradeDistance : DefaultReach;
			FBox3f Box(ForceInit);
			for (const auto& Vertex : Model.Vertices) Box += Vertex.Value.Origin;
			if (Box.IsValid)
			{
				const FVector3f Extent = Box.GetSize();
				Size.X = FMath::Max(Extent.X, Extent.Y);
				// A picture that lies flat is turned to the camera or seen from above: as high as wide.
				Size.Y = Extent.Z > .01f ? Extent.Z : 0.f;
			}
			FACEDatDecodedSurface Picture;
			if (!Model.Surfaces.IsEmpty() && Textures.ResolveSurface(Model.Surfaces[0], Picture))
			{
				// The picture is taken to lie across the model: its width along the model's, its height up.
				FVector2f Share;
				Emitter.Color = PictureColor(Picture, Share, Emitter.Level);
				Emitter.bPoint = PointLuminosity(Picture) >= PersonalFarLightsNear::LowestLuminosity;
				Emitter.bBright = Picture.bAdditive || Picture.Luminosity > 0.f;
				Emitter.bAdditive = Picture.bAdditive;
				Emitter.Luminosity = Picture.Luminosity;
				Size.X *= Share.X;
				Size.Y *= Share.Y;
			}
			if (Size.Y <= 0.f) Size.Y = Size.X;
		}

		// SpawnParticle: the scales and the opacity at both ends; the part of the life the particle shows.
		const float StartScale = FMath::Clamp(Safe(Info.StartScale, 1.f), .1f, 10.f), FinalScale = FMath::Clamp(Safe(Info.FinalScale, 1.f), .1f, 10.f);
		const float StartOpacity = 1.f - FMath::Clamp(Safe(Info.StartTrans), 0.f, 1.f), FinalOpacity = 1.f - FMath::Clamp(Safe(Info.FinalTrans), 0.f, 1.f);
		float Shown = 1.f;
		if (FinalOpacity < LowestOpacity && StartOpacity > LowestOpacity) Shown = (StartOpacity - LowestOpacity) / (StartOpacity - FinalOpacity);
		const float EndScale = FMath::Lerp(StartScale, FinalScale, Shown);
		Emitter.StartOpacity = StartOpacity;
		Emitter.EndOpacity = FMath::Lerp(StartOpacity, FinalOpacity, Shown);
		Emitter.StartWidth = Size.X * StartScale;
		Emitter.StartHeight = Size.Y * StartScale;
		Emitter.EndWidth = Size.X * EndScale;
		Emitter.EndHeight = Size.Y * EndScale;
		Emitter.Spread = FMath::Max(FMath::Abs(Safe(Info.MinOffset)), FMath::Abs(Safe(Info.MaxOffset)));

		// ApplyParticlePose over the shown life, with the middle of each random range.
		const float T = float(FMath::Max(Info.Lifespan, 0.)) * Shown;
		const FVector3f A = Info.A * (.5f * (Safe(Info.MinA) + Safe(Info.MaxA))), B = Info.B * (.5f * (Safe(Info.MinB) + Safe(Info.MaxB)));
		const FVector3f C = Info.C * (.5f * (Safe(Info.MinC) + Safe(Info.MaxC)));
		switch (FMath::Clamp(Info.ParticleType, 1, 12))
		{
		case 2: Emitter.LocalTravel = Turn.RotateVector(A) * T; break;
		case 3: case 4: Emitter.LocalTravel = Turn.RotateVector(A) * T; Emitter.GlobalTravel = B * (.5f * T * T); break;
		case 5: Emitter.LocalTravel = Turn.RotateVector(A) * T; Emitter.Spread += C.GetAbsMax(); break;
		case 8: case 9: Emitter.LocalTravel = Turn.RotateVector(A * T + B * (.5f * T * T)); break;
		case 10: case 11: Emitter.GlobalTravel = A * T + B * (.5f * T * T); break;
		case 12: Emitter.GlobalTravel = A * T; break;
		// Still, and the bursts (explode, implode), which are no flames: at the birth place.
		default: break;
		}
	}
}

bool IsFire(const FEmitter& Emitter)
{
	const float Width = FMath::Max(Emitter.StartWidth, Emitter.EndWidth);
	return Emitter.bBright && Emitter.bLasting && Emitter.Level >= FireLevel && FMath::Max(Emitter.StartOpacity, Emitter.EndOpacity) >= LowestOpacity
		&& Saturation(Emitter.Color) >= FireColor && Width >= FireWidthLow && Width <= FireWidthHigh;
}

void PlaceAll(TConstArrayView<FEmitter> Emitters, const FVector3f& Origin, const FQuat4f& Rotation, TArray<FFlame>& Out)
{
	Out.Reset();
	TArray<FEmitter, TInlineAllocator<8>> Fire;
	for (const FEmitter& Emitter : Emitters)
		if (IsFire(Emitter)) Fire.Add(Emitter);
	auto Level = [&](const FEmitter& Emitter) { const FVector3f At = Rotation.RotateVector(Emitter.Birth); return FVector2f(At.X, At.Y); };
	while (!Fire.IsEmpty())
	{
		// The first one left and every one within reach of it.
		const FVector3f Anchor = Fire[0].Birth;
		const FVector2f AnchorLevel = Level(Fire[0]);
		TArray<FEmitter, TInlineAllocator<8>> Group;
		for (int32 I = Fire.Num() - 1; I >= 0; --I)
		{
			if (FVector2f::Distance(Level(Fire[I]), AnchorLevel) > JoinMeters) continue;
			Group.Insert(Fire[I], 0);
			Fire.RemoveAt(I, 1, EAllowShrinking::No);
		}
		float Largest = 0.f;
		for (const FEmitter& Emitter : Group) Largest = FMath::Max3(Largest, Emitter.StartWidth, Emitter.EndWidth);
		FFlame Flame;
		if (Place(Group, Anchor, Origin, Rotation, Flame) && Flame.bLit && Flame.Width <= FieldWide * Largest) Out.Add(Flame);
	}
}

bool Place(TConstArrayView<FEmitter> Emitters, const FVector3f& LightOrigin, const FVector3f& Origin, const FQuat4f& Rotation, FFlame& Out)
{
	auto Among = [&](bool bBright, bool bLasting)
	{
		TArray<const FEmitter*, TInlineAllocator<8>> Found;
		for (const FEmitter& Emitter : Emitters)
			if ((Emitter.bBright || !bBright) && (Emitter.bLasting || !bLasting)) Found.Add(&Emitter);
		return Found;
	};
	auto Taken = Among(true, true);
	if (Taken.IsEmpty()) Taken = Among(false, true);
	if (Taken.IsEmpty()) Taken = Among(false, false);
	if (Taken.IsEmpty()) return false;

	const FVector3f Light = Origin + Rotation.RotateVector(LightOrigin);
	auto Born = [&](const FEmitter& Emitter) { return Origin + Rotation.RotateVector(Emitter.Birth); };
	const FEmitter* Anchor = Taken[0];
	for (const FEmitter* Emitter : Taken)
		if (FVector3f::DistSquared(Born(*Emitter), Light) < FVector3f::DistSquared(Born(*Anchor), Light)) Anchor = Emitter;
	const FVector3f AnchorPlace = Born(*Anchor);

	float Low = MAX_flt, High = -MAX_flt, Weight = 0.f, Given = 0.f;
	FVector2f Middle(0.f, 0.f);
	FLinearColor Color(0.f, 0.f, 0.f, 0.f);
	TArray<FSpot> Spots;
	Out = FFlame();
	Out.Reach = 0.f;
	for (const FEmitter& Emitter : Emitters)
	{
		Out.bPoint |= Emitter.bPoint;
		Out.bFixture |= Emitter.bFixture;
		Out.FixtureRadius = FMath::Max(Out.FixtureRadius, Emitter.FixtureRadius);
	}
	for (const FEmitter* Emitter : Taken)
	{
		const FVector3f Start = Born(*Emitter);
		if (FVector2f::Distance(FVector2f(Start.X, Start.Y), FVector2f(AnchorPlace.X, AnchorPlace.Y)) > JoinMeters) continue;
		const FVector3f End = Start + Rotation.RotateVector(Emitter->LocalTravel) + Emitter->GlobalTravel;
		// The picture's middle is at the particle: half of it is below the birth place and half above the last place it shows.
		const float Bottom = FMath::Min(Start.Z - .5f * Emitter->StartHeight, End.Z - .5f * Emitter->EndHeight);
		const float Top = FMath::Max(Start.Z + .5f * Emitter->StartHeight, End.Z + .5f * Emitter->EndHeight);
		const float Width = FMath::Max(Emitter->StartWidth, Emitter->EndWidth) + 2.f * Emitter->Spread + FVector2f::Distance(FVector2f(Start.X, Start.Y), FVector2f(End.X, End.Y));
		Low = FMath::Min(Low, Bottom);
		High = FMath::Max(High, Top);
		Out.Width = FMath::Max(Out.Width, Width);
		const bool bStill = FVector3f::Dist(Start, End) < .02f && FMath::IsNearlyEqual(Emitter->StartWidth, Emitter->EndWidth, .01f + .05f * Emitter->StartWidth);
		if (bStill && Emitter->StartWidth > Out.Glow)
		{
			Out.Glow = Emitter->StartWidth;
			Out.GlowOpacity = FMath::Max(Emitter->StartOpacity, Emitter->EndOpacity);
		}
		Out.Reach = FMath::Max(Out.Reach, Emitter->Reach);
		const float Size = FMath::Max((Top - Bottom) * Width, 1.e-4f);
		Middle += FVector2f(Start.X, Start.Y) * Size;
		// The light it gives: its area, its picture's light and how opaque it is. Black smoke gives none.
		const float Shine = Size * Emitter->Level * .5f * (Emitter->StartOpacity + Emitter->EndOpacity);
		Color += Emitter->Color * Shine;
		Given += Shine;
		Weight += Size;
		// The particles at ages spread over the shown life, as if they moved evenly.
		constexpr int32 Ages = 16;
		for (int32 I = 0; I < Ages; ++I)
		{
			const float Age = (I + .5f) / Ages;
			Spots.Add({FMath::Lerp(Start, End, Age), .5f * FMath::Lerp(Emitter->StartHeight, Emitter->EndHeight, Age), FMath::Lerp(Emitter->StartOpacity, Emitter->EndOpacity, Age)});
		}
		++Out.Emitters;
	}
	Out.Base = FVector3f(Middle.X / Weight, Middle.Y / Weight, Low);
	Out.Height = High - Low;
	Out.Core = Brightest(Spots, Low, High);
	Out.bLit = Given > 1.e-5f;
	Out.Color = Out.bLit ? Color * (1.f / Given) : FLinearColor::White;
	Out.Color.A = 1.f;
	return true;
}
}
