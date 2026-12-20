#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Dat/ACESetupMeshBuilder.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarLightsFlames.h"
#include "Personal/PersonalFarLightsReach.h"
#include "Tests/ACETestDatDirectory.h"

namespace PersonalFarLightsPartsTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	template <typename T, typename F> bool ReadDat(const FACEDatDatabase& Database, uint32 Id, T& Out, F&& Unpack)
	{
		TArray<uint8> Bytes;
		if (!Database.ReadFile(Id, Bytes)) return false;
		FACEDatCursor Cursor(Bytes);
		return Unpack(Cursor, Out);
	}

	/** UACEDatSubsystem::TryEstimateGfxLight (client v185), on a decoded picture: the luminosity an emitter's point light is made from; 0 for none. */
	float LightLum(const FACEDatDecodedSurface& Picture)
	{
		FLinearColor Color = FLinearColor::White;
		if (Picture.bIsSolid) Color = Picture.SolidColor;
		else if (Picture.bHasPixels && Picture.Pixels.Num() > 0)
		{
			double R = 0., G = 0., B = 0., W = 0.;
			for (const FColor& P : Picture.Pixels)
			{
				const float Wt = FMath::Max(P.A / 255.f, FMath::Max3(P.R, P.G, P.B) / 255.f);
				if (Wt < .04f) continue;
				R += P.R * Wt;
				G += P.G * Wt;
				B += P.B * Wt;
				W += Wt;
			}
			if (W <= KINDA_SMALL_NUMBER) return 0.f;
			Color = FLinearColor(float(R / (W * 255.)), float(G / (W * 255.)), float(B / (W * 255.)), 1.f);
		}
		else return 0.f;
		const float Lum = Color.GetLuminance();
		return Lum <= KINDA_SMALL_NUMBER || (Lum < .08f && Picture.Luminosity < .2f) ? 0.f : Picture.Luminosity;
	}
}

/**
 * Every outdoor kind's three parts as the client draws them (v185): the object's model, each emitter of its flame, and the pooled
 * point light. Writes Saved/Automation/FarLights_Crossfade_Parts.csv.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsPartsTest, "ACE.Personal.FarLights.Parts", PersonalFarLightsPartsTests::Flags)
bool FPersonalFarLightsPartsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsPartsTests;
	using namespace PersonalFarLightsReach;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	TArray<FLightWay> Ways;
	if (!TestTrue(TEXT("The DAT pass runs"), Run(Cell, Portal, Ways))) return false;
	// The DAT lights only: the flames of objects with no light have a test of their own (Effects).
	Ways.RemoveAll([](const FLightWay& Way) { return Way.bEffect; });

	struct FKind
	{
		int32 Lights = 0, WithFlame = 0;
		float FlameReach = 0.f, Falloff = 0.f, Intensity = 0.f, Height = 0.f, Width = 0.f;
		int32 Emitters = 0;
	};
	TMap<uint32, FKind> Kinds;
	for (const FLightWay& Way : Ways)
	{
		if (Way.Way != EWay::Outdoor || Way.bInside) continue;
		FKind& Kind = Kinds.FindOrAdd(Way.Setup);
		++Kind.Lights;
		Kind.Falloff = FMath::Max(Kind.Falloff, Way.Falloff);
		Kind.Intensity = FMath::Max(Kind.Intensity, Way.Intensity);
		if (!Way.bFlame) continue;
		++Kind.WithFlame;
		Kind.FlameReach = FMath::Max(Kind.FlameReach, Way.Flame.Reach);
		Kind.Height = FMath::Max(Kind.Height, Way.Flame.Height);
		Kind.Width = FMath::Max(Kind.Width, Way.Flame.Width);
		Kind.Emitters = FMath::Max(Kind.Emitters, Way.Flame.Emitters);
	}
	TArray<uint32> Order;
	Kinds.GetKeys(Order);
	Order.Sort([&](uint32 A, uint32 B) { return Kinds[A].Lights != Kinds[B].Lights ? Kinds[A].Lights > Kinds[B].Lights : A < B; });

	FACEDatTextureResolver Textures(&Portal, nullptr);
	FACESetupMeshBuilder Meshes(&Portal, nullptr, &Textures);
	FString Csv = TEXT("setup,lights,live_actor,model_from,model_degrade_table_m,emitters,flame_emitters_joined,emitter_reach_lowest_m,emitter_reach_highest_m,far_light_cut_m,point_light,point_light_full_m,point_light_end_m,last_part,in_parts,emitter_list\n");
	int32 Total = 0, InParts = 0, NoFlame = 0, NoPoint = 0, Live = 0;
	for (const uint32 Id : Order)
	{
		const FKind& Kind = Kinds[Id];
		Total += Kind.Lights;
		FACEDatSetupModel Setup;
		if (!ReadDat(Portal, Id, Setup, &ACEDatUnpack::UnpackSetupModel)) continue;
		const bool bLive = (Setup.DefaultScript >> 24) == 0x33;
		Live += bLive;
		float ModelDegrade = 0.f, ModelLum = 0.f;
		for (const uint32 Part : Setup.Parts)
		{
			FACEDatGfxObj Model;
			if (Part == 0 || !Meshes.LoadGfxObj(Part, Model)) continue;
			ModelDegrade = FMath::Max(ModelDegrade, Model.MaxDegradeDistance);
			for (const uint32 Surface : Model.Surfaces)
				if (FACEDatDecodedSurface Picture; Textures.ResolveSurface(Surface, Picture)) ModelLum = FMath::Max(ModelLum, Picture.Luminosity);
		}
		TArray<PersonalFarLightsFlames::FEmitter> Emitters;
		PersonalFarLightsFlames::ReadEmitters(Portal, Textures, Setup, Emitters);
		float Low = MAX_flt, High = 0.f;
		bool bPoint = false;
		FString List;
		for (const auto& Emitter : Emitters)
		{
			FACEDatParticleEmitterInfo Info;
			ReadDat(Portal, Emitter.Id, Info, &ACEDatUnpack::UnpackParticleEmitterInfo);
			FACEDatGfxObj Model;
			FACEDatDecodedSurface Picture;
			float Lum = 0.f;
			if (Meshes.LoadGfxObj(Info.HwGfxObjId, Model) && !Model.Surfaces.IsEmpty() && Textures.ResolveSurface(Model.Surfaces[0], Picture)) Lum = LightLum(Picture);
			// UACEScriptComponent::TickParticleLights: an emitter with less gets no light.
			const bool bLit = Lum >= .05f;
			bPoint |= bLit;
			Low = FMath::Min(Low, Emitter.Reach);
			High = FMath::Max(High, Emitter.Reach);
			List += FString::Printf(TEXT("%s%08X gfx %08X reach %.0f %s%s size %.2fx%.2f to %.2fx%.2f opacity %.2f to %.2f light %.2f"), List.IsEmpty() ? TEXT("") : TEXT(" | "), Emitter.Id, Info.HwGfxObjId,
				Emitter.Reach, Emitter.bBright ? TEXT("bright") : TEXT("dull"), Emitter.bLasting ? TEXT(" lasting") : TEXT(" burst"), Emitter.StartWidth, Emitter.StartHeight, Emitter.EndWidth, Emitter.EndHeight,
				Emitter.StartOpacity, Emitter.EndOpacity, Lum);
		}
		if (Emitters.IsEmpty()) Low = 0.f;
		const bool bFlame = Kind.WithFlame > 0;
		NoFlame += !bFlame;
		NoPoint += !bPoint;
		// In parts: the emitters do not all come in at one distance, or the point light comes in after the flame.
		const bool bParts = bFlame && (High - Low > .5f || bPoint);
		InParts += bParts;
		Csv += FString::Printf(TEXT("%08X,%d,%s,%s,%.0f,%d,%d,%.0f,%.0f,%.0f,%s,%s,%s,%s,%s,\"%s\"\n"), Id, Kind.Lights, bLive ? TEXT("yes") : TEXT("no"),
			TEXT("ring 2 of the player's landblock (384 m or more)"), ModelDegrade, Emitters.Num(), Kind.Emitters, Low, High, bFlame ? Kind.FlameReach : 0.f,
			bPoint ? TEXT("yes") : TEXT("no"), bPoint ? TEXT("28") : TEXT(""), bPoint ? TEXT("35") : TEXT(""),
			bPoint ? TEXT("point light") : bFlame ? TEXT("flame") : TEXT("model"), bParts ? TEXT("yes") : TEXT("no"), *List);
		if (Id == 0x02000719 || Id == 0x02001239 || Id == 0x02000624 || Id == 0x020005D8 || Id == 0x020005AE)
			Note(FString::Printf(TEXT("Parts %08X: %d lights, live %d, model table %.0f m, flame %.2f x %.2f, cut %.0f, point light %d: %s"), Id, Kind.Lights, bLive, ModelDegrade, Kind.Width, Kind.Height, Kind.FlameReach, bPoint, *List));
		Note(FString::Printf(TEXT("Kind %08X lights %d falloff %.2f intensity %.0f flame %.2f x %.2f modellum %.2f emitters %d"), Id, Kind.Lights, Kind.Falloff, Kind.Intensity, Kind.Width, Kind.Height, ModelLum, Emitters.Num()));
	}
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/FarLights_Crossfade_Parts.csv");
	TestTrue(TEXT("The table is written"), FFileHelper::SaveStringToFile(Csv, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	Note(FString::Printf(TEXT("Parts: %d setups, %d lights; %d live actors; %d with no flame, %d with no point light; %d arrive in parts; table %s"), Order.Num(), Total, Live, NoFlame, NoPoint, InParts, *Path));
	TestEqual(TEXT("The outdoor kinds"), Order.Num(), 75);
	TestEqual(TEXT("Their lights"), Total, 2034);
	return true;
}
#endif
