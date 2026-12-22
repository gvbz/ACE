#include "Personal/PersonalFarLightsMaterial.h"

#if WITH_EDITOR
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/PackageName.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarScenery.h"
#include "Personal/PersonalSkyVisibility.h"
#include "Personal/PersonalTerrainShader.h"
#include "UObject/Package.h"

namespace PersonalFarLightsMaterial
{
namespace
{
	using namespace PersonalFarLights;

	// What every node needs: the distance, the fog between light and camera as the client's materials work it out, the twinkle,
	// the core's and the halo's radius as drawn, and the quad's half width and height. The same as Grow, HaloWidth, Flicker, TwinkleIn
	// and PersonalSkyVisibility::Fog. The quad holds the round halo and a flame's upright core. Each part is enlarged by its own size to Lowest Size, so each keeps its light.
	// What the vertices carry: FMesh. Kind: a flame's height in widths, negative for one that never twinkles; 100 a round light,
	// 102 an opening. Fog and Room Light Halo widen the halo, not the core.
	// A light smaller than Lowest Size on the screen is a pinpoint of that size (Pin): from there it only gets fainter, and slower than its
	// light would, down to a least brightness (Pinpoint Strength) that hardly falls, so that every light is still seen at the far terrain's
	// reach. It never starts brighter than the client's light is at the cut (PinCap).
	// A flame's fade is 0 or below: less its cut, from which its twinkle comes in.
	// A flame twinkles when its place picks it (Twinkle Share), by its own amount and at its own speed: TwinkleOf.
	const TCHAR* const Shared = TEXT(R"(float Dist = max(distance(Center, Eye), 1.0);
float FogShare = saturate((Dist - FogStart) / max(FogEnd - FogStart, 1.0) * FogAmount);
float Kind = Fade.y;
float Flame = step(abs(Kind), 99.0);
float Steady = step(Kind, 0.0);
float Opening = step(101.5, Kind);
float Tall = lerp(1.0, abs(Kind), Flame);
float PixelsAtOne = 0.5 * ResolvedView.ViewSizeAndInvSize.y * ResolvedView.ViewToClip[1][1];
float3 Unit = frac(Center * float3(0.000731, 0.000913, 0.000577));
float3 Seed = Unit * 6.2831853;
float Picked = step(frac(Unit.x * 7.0 + Unit.y * 13.0 + Unit.z * 29.0) * 0.999 + 5.0e-4, TwinkleShare) * Flame * (1.0 - Steady);
float Much = lerp(TWINKLELOW, 1.0, frac(Unit.x * 31.0 + Unit.y * 3.0 + Unit.z * 11.0));
float Clock = Time * TwinkleSpeed * lerp(TWINKLESLOW, TWINKLEFAST, frac(Unit.x * 17.0 + Unit.y * 37.0 + Unit.z * 5.0));
float Cut = max(-Fade.x, 0.0);
float TwinkleIn = Cut > 0.0 ? smoothstep(Cut, max(Cut * TwinkleFull, Cut + 1.0), Dist / UnitsAMeter) : 1.0;
float Flicker = Twinkle * TwinkleIn * Much * Picked * (sin(Clock * 2.3 + Seed.x) + 0.6 * sin(Clock * 3.7 + Seed.y) + 0.4 * sin(Clock * 6.1 + Seed.z)) * 0.5;
float CoreRadius = Core.x * SizeScale * CoreSize * (1.0 + TWINKLESIZE * Flicker);
float HaloRadius = Halo.x * SizeScale * HaloSize * (1.0 + TWINKLESIZE * Flicker);
float CoreGrow = max(LowestPixels * Dist / max(CoreRadius * PixelsAtOne, 1.0e-4), 1.0);
float HaloGrow = max(LowestPixels * Dist / max(HaloRadius * CORESHARE * PixelsAtOne, 1.0e-4), 1.0);
float PinRadius = LowestPixels * Dist / max(PixelsAtOne, 1.0e-4);
float Width = 1.0 + FogHalo * FogShare;
float Spread = Width * lerp(1.0, RoomHalo, Opening);
float CoreDrawn = CoreRadius * CoreGrow;
float HaloDrawn = max(HaloRadius * HaloGrow * Spread, 1.0e-4);
float2 Edge = max(float2(max(HaloDrawn, PinRadius * COREEDGE), max(HaloDrawn, PinRadius * COREEDGE)), CoreDrawn * float2(COREEDGE, lerp(COREEDGE, COREEDGE * FLAMEHEIGHTSHARE * (Tall + FLAMEENDS), Flame)));
)");

	// Every sprite is moved apart about its own place. A round light faces the camera; a flame stands upright and turns
	// to the camera about the vertical only.
	const TCHAR* const Moved = TEXT(R"(float2 P = sign(Corner) * Edge;
float3 Round = ResolvedView.ViewRight * P.x + ResolvedView.ViewUp * P.y;
float3 Away = Center - Eye;
float3 Side = normalize(float3(-Away.y, Away.x, 0.0) + float3(1.0e-3, 0.0, 0.0));
float3 Upright = Side * P.x + float3(0.0, 0.0, 1.0) * P.y;
return lerp(Round, Upright, Flame);)");

	// For the pixels: where on the sprite (units from the light), how far the light's own model stands in front of it toward the
	// camera (Ahead), and how much of an opening shows: from the outside only, less as the view turns edge-on to it; the mesh's
	// normal is the opening's way out.
	const TCHAR* const ToPixel = TEXT(R"(float2 P = sign(Corner) * Edge;
float3 To = normalize(Eye - Center);
float2 Steps = abs(Corner) - 1.0;
float2 Plus = floor(Steps / 32.0);
float2 Minus = Steps - 32.0 * Plus;
float2 Out = lerp(Minus, Plus, step(0.0, To.xy));
float2 Way = (Out * AHEADSTEP + max(Out - AHEADNEAR, 0.0) * AHEADFAR + AHEADMARGIN) / max(abs(To.xy), 1.0e-3);
float Ahead = min(min(Way.x, Way.y), AHEADMOST / max(length(To.xy), 0.5)) * DepthSoft / DEPTHSOFTMETERS;
float Face = lerp(1.0, smoothstep(0.0, FACEFULL, dot(normalize(Normal), To)), Opening);
return float4(P, Ahead, Face);)");

	// The halo is round for every light. A flame's core has the flame's own shape, upright (FlameShape); its halo also has a round
	// body as wide as the flame. A sprite whose fade ends at 0 is drawn by its share alone (FSprite::Far), which the mesh carries
	// where the others have their fade's start. A light is hidden by what stands in front of its middle, so its halo is not cut by the ground below it. Four taps around it
	// let it go out softly behind an edge; a flame's lower two are at its own height, not on what it stands on. As far as objects
	// are drawn, a wall in front of the middle itself hides it whatever the taps find (WallFade): the scene's depth there comes
	// from the four pixels around it, between which one over the depth of a flat surface is linear, so a wall seen at a slant hides
	// it too. The light's own model is allowed for in both. The middle is put on
	// the screen with the view's own matrix: the camera's place is the translated world's origin. A flame has gains of its own for
	// its core and its halo, which stay up by day (DayGain).
	const TCHAR* const Colored = TEXT(R"(float2 P = Carried.xy;
float Ahead = Carried.z;
float RoundCore = exp(-dot(P, P) / max(CoreDrawn * CoreDrawn, 1.0e-4));
float2 U = P / max(CoreDrawn, 1.0e-2);
float Up = U.y / (FLAMEHEIGHTSHARE * (Tall + FLAMEENDS));
float Over = U.x / lerp(FLAMELOW, FLAMETIP, smoothstep(-1.0, 1.0, Up));
float FlameCore = exp(-Over * Over - Up * Up);
float CoreShape = lerp(RoundCore, FlameCore, Flame);
float2 Q = P / HaloDrawn;
float SoftHalo = pow(1.0 - min(length(Q), 1.0), 2.0);
float Body = exp(-pow(length(Q) * Width / CORESHARE, 2.0)) * Flame;
float ByDistance = smoothstep(Fade.x * FadeShare, max(Fade.x, Fade.x * FadeShare + 1.0e-3), Dist * DEPTHSOFTMETERS / DepthSoft);
float Seen = lerp(FadeShare, ByDistance, step(1.0e-3, Fade.x));
float FarDim = 1.0 - FarDimming * smoothstep(FarStart, max(FarEnd, FarStart + 1.0), Dist);
float Clear = 1.0 - FogDimming * FogShare;
float CoreAmount = Clear * (1.0 - FLAMEBODY * Flame) * CoreShape * Core.y * CoreStrength / (CoreGrow * CoreGrow);
float HaloAmount = (Clear * FLAMEBODY * Body + HALOBASE * (1.0 - 0.5 * FogDimming * FogShare) / Width * SoftHalo) * Halo.y * HaloStrength / (HaloGrow * HaloGrow);
float RoundGain = lerp(LightGain, RoomGain, Opening);
float CoreGain = lerp(RoundGain, FlameCoreGain, Flame);
float HaloGain = lerp(RoundGain, FlameHaloGain, Flame);
float CoreMiddle = (1.0 - FLAMEBODY * Flame) * Core.y * CoreStrength * CoreGain;
float HaloMiddle = (FLAMEBODY * Flame + HALOBASE) * Halo.y * HaloStrength * HaloGain;
float Middle = CoreMiddle + HaloMiddle;
float Across = max((CoreMiddle * CoreRadius + HaloMiddle * HaloRadius * CORESHARE) / max(Middle, 1.0e-6), PINSMALL * UnitsAMeter);
float PinGrow = PinRadius / Across;
float LeastGrow = PinRadius / (PINSMALL * UnitsAMeter);
float Least = PinLeast * lerp(1.0, PINROOM, Opening) * CoreGain * smoothstep(1.0, 1.5, LeastGrow) * pow(max(LeastGrow, 1.0), -PINHOLD);
float NearCut = max(Flame, Opening) * abs(Fade.x);
float CutSize = Across * PixelsAtOne / max(LowestPixels * NearCut * UnitsAMeter, 1.0);
float CutGrow = NearCut > 0.0 ? max(1.0 / max(CutSize, 1.0e-4), 1.0) : 1.0;
float CutPin = Middle * min(CutSize, CutSize * CutSize) * pow(max(Dist / max(NearCut * UnitsAMeter, 1.0), 1.0), -PINHOLD);
if (NearCut > 0.0 && Middle >= PINNONE) Least = min(Least, CutPin);
float Own = PinGrow > 1.0 ? Middle * pow(min(PinGrow, CutGrow), -2.0) * pow(max(PinGrow / CutGrow, 1.0), -PinFade) : 0.0;
float Pin = max(Own, Least) > 0.0 ? Clear * max(Own, Least) * exp(-dot(P, P) / max(PinRadius * PinRadius, 1.0e-4)) : 0.0;
float LightAmount = max(CoreAmount * CoreGain + HaloAmount * HaloGain, Pin) * (1.0 + Flicker) * FarDim;
float4 Clip = mul(float4(Center - Eye, 1.0), ResolvedView.TranslatedWorldToClip);
float LightDepth = max(Clip.w, 1.0);
float2 CenterUV = Clip.xy / LightDepth * float2(0.5, -0.5) + 0.5;
float Soft = max(DepthSoft, Dist * DEPTHSHARE);
float2 Tap = max(CoreDrawn * PixelsAtOne / Dist, 1.0) * 0.7 * ResolvedView.ViewSizeAndInvSize.zw;
float Shown = 0.0;
for (int I = 0; I < 4; ++I)
{
	float2 UV = saturate(CenterUV + Tap * float2((I & 1) != 0 ? 1.0 : -1.0, (I & 2) != 0 ? 1.0 - Flame : -1.0));
	Shown += saturate((CalcSceneDepth(ViewportUVToBufferUV(UV)) - LightDepth + Ahead + Soft) / Soft) * 0.25;
}
float2 Texel = CenterUV * ResolvedView.ViewSizeAndInvSize.xy - 0.5;
float2 Part = frac(Texel);
float OneOver = 0.0;
for (int J = 0; J < 4; ++J)
{
	float2 Next = float2((J & 1) != 0 ? 1.0 : 0.0, (J & 2) != 0 ? 1.0 : 0.0);
	float2 Share = lerp(1.0 - Part, Part, Next);
	float2 UV = saturate((floor(Texel) + Next + 0.5) * ResolvedView.ViewSizeAndInvSize.zw);
	OneOver += Share.x * Share.y / max(CalcSceneDepth(ViewportUVToBufferUV(UV)), 1.0);
}
float InFront = (LightDepth - 1.0 / max(OneOver, 1.0e-12)) / DepthSoft;
float WallFrom = max(WALLFULL, Ahead / DepthSoft);
if (Dist < WallsEnd) Shown = min(Shown, 1.0 - saturate((InFront - WallFrom) / (WALLHIDDEN - WALLFULL)));
float Amount = Seen * LightAmount * Shown * Carried.w;
if (Fade.x < 0.0 && FadeShare < 0.999)
{
	float Whole = LightAmount * Shown * Carried.w;
	float NightPart = pow(DISPLAYNIGHT / DISPLAYHALF, DISPLAYPOWER);
	float WholePart = pow((Whole + DISPLAYNIGHT) / DISPLAYHALF, DISPLAYPOWER);
	float Display = pow(lerp(pow(NightPart / (1.0 + NightPart), 1.0 / DISPLAYGAMMA), pow(WholePart / (1.0 + WholePart), 1.0 / DISPLAYGAMMA), FadeShare), DISPLAYGAMMA);
	Amount = max(DISPLAYHALF * pow(Display / (1.0 - Display), 1.0 / DISPLAYPOWER) - DISPLAYNIGHT, 0.0);
}
return Tint.rgb * Amount;)");

	FString WithNumbers(FString Code)
	{
		Code.ReplaceInline(TEXT("CORESHARE"), *FString::Printf(TEXT("%.4f"), CoreShare), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("HALOBASE"), *FString::Printf(TEXT("%.4f"), HaloBase), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("COREEDGE"), *FString::Printf(TEXT("%.4f"), CoreEdge), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("FLAMEBODY"), *FString::Printf(TEXT("%.4f"), FlameBody), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("AHEADSTEP"), *FString::Printf(TEXT("%.4f"), AheadStep), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("AHEADNEAR"), *FString::Printf(TEXT("%.1f"), float(AheadStepsNear)), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("AHEADFAR"), *FString::Printf(TEXT("%.4f"), AheadStepFar), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("AHEADMOST"), *FString::Printf(TEXT("%.4f"), AheadMost), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("DEPTHSOFTMETERS"), *FString::Printf(TEXT("%.4f"), DepthSoftMeters), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("DEPTHSHARE"), *FString::Printf(TEXT("%.5f"), DepthShare), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("FLAMEHEIGHTSHARE"), *FString::Printf(TEXT("%.4f"), FlameHeightShare), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("FLAMELOW"), *FString::Printf(TEXT("%.4f"), FlameLow), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("FLAMETIP"), *FString::Printf(TEXT("%.4f"), FlameTip), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("FLAMEENDS"), *FString::Printf(TEXT("%.4f"), FlameEnds), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("TWINKLESIZE"), *FString::Printf(TEXT("%.4f"), TwinkleSize), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("TWINKLELOW"), *FString::Printf(TEXT("%.4f"), TwinkleLow), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("TWINKLESLOW"), *FString::Printf(TEXT("%.4f"), TwinkleSlow), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("TWINKLEFAST"), *FString::Printf(TEXT("%.4f"), TwinkleFast), ESearchCase::CaseSensitive);
		// In shares of the depth band, which the shader has in the world's units.
		Code.ReplaceInline(TEXT("WALLFULL"), *FString::Printf(TEXT("%.5f"), WallFull / DepthSoftMeters), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("WALLHIDDEN"), *FString::Printf(TEXT("%.5f"), WallHidden / DepthSoftMeters), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("AHEADMARGIN"), *FString::Printf(TEXT("%.4f"), AheadMargin), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("DISPLAYNIGHT"), *FString::Printf(TEXT("%.4f"), DisplayNight), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("DISPLAYHALF"), *FString::Printf(TEXT("%.4f"), DisplayHalf), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("DISPLAYGAMMA"), *FString::Printf(TEXT("%.4f"), DisplayGamma), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("DISPLAYPOWER"), *FString::Printf(TEXT("%.4f"), DisplayPower), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("PINROOM"), *FString::Printf(TEXT("%.4f"), PinRoom), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("PINHOLD"), *FString::Printf(TEXT("%.4f"), PinHold), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("PINNONE"), *FString::Printf(TEXT("%.5f"), PinNone), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("PINSMALL"), *FString::Printf(TEXT("%.4f"), PinSmall), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("FACEFULL"), *FString::Printf(TEXT("%.4f"), FaceFull), ESearchCase::CaseSensitive);
		return Code;
	}

	/** One custom node with its inputs; every input is a node of its own with the pin's name. */
	struct FNode
	{
		UMaterial& Material;
		UMaterialExpressionCustom* Custom;
		FNode(UMaterial& InMaterial, const TCHAR* Description, ECustomMaterialOutputType Output, const FString& Code)
			: Material(InMaterial), Custom(NewObject<UMaterialExpressionCustom>(&InMaterial))
		{
			Custom->Description = Description;
			Custom->OutputType = Output;
			Custom->Code = Code;
			Custom->Inputs.Reset();
			Add(Custom);
		}
		void Add(UMaterialExpression* Expression)
		{
			Expression->Material = &Material;
			Material.GetEditorOnlyData()->ExpressionCollection.AddExpression(Expression);
		}
		void Input(const TCHAR* Pin, UMaterialExpression* Expression, int32 Output = 0)
		{
			FCustomInput& In = Custom->Inputs.AddDefaulted_GetRef();
			In.InputName = Pin;
			In.Input.Connect(Output, Expression);
			Add(Expression);
		}
		template <typename T> T* Input(const TCHAR* Pin, int32 Output = 0)
		{
			T* Expression = NewObject<T>(&Material);
			Input(Pin, Expression, Output);
			return Expression;
		}
		void Scalar(const TCHAR* Name, float Default)
		{
			auto* Parameter = NewObject<UMaterialExpressionScalarParameter>(&Material);
			Parameter->ParameterName = Name;
			Parameter->DefaultValue = Default;
			Parameter->UpdateParameterGuid(true, true);
			Input(Name, Parameter);
		}
		void TexCoord(const TCHAR* Pin, int32 Channel) { Input<UMaterialExpressionTextureCoordinate>(Pin)->CoordinateIndex = Channel; }
		/** The inputs of the shared code. */
		void Common(UMaterialParameterCollection& FogValues, bool bWithOffsets)
		{
			Input<UMaterialExpressionWorldPosition>(TEXT("Center"))->WorldPositionShaderOffset = bWithOffsets ? WPT_Default : WPT_ExcludeAllShaderOffsets;
			Input<UMaterialExpressionCameraPositionWS>(TEXT("Eye"));
			Input<UMaterialExpressionTime>(TEXT("Time"));
			TexCoord(TEXT("Core"), 1);
			TexCoord(TEXT("Halo"), 2);
			TexCoord(TEXT("Fade"), 3);
			const FSettings Default;
			Scalar(TEXT("SizeScale"), Default.Size);
			Scalar(TEXT("CoreSize"), Default.CoreSize);
			Scalar(TEXT("HaloSize"), Default.HaloSize);
			Scalar(TEXT("LowestPixels"), Default.LowestPixels);
			Scalar(TEXT("FogHalo"), Default.FogHalo);
			Scalar(TEXT("Twinkle"), Default.Twinkle);
			Scalar(TEXT("TwinkleSpeed"), Default.TwinkleSpeed);
			Scalar(TEXT("TwinkleShare"), Default.TwinkleShare);
			Scalar(TEXT("RoomHalo"), Default.RoomHalo);
			Scalar(TEXT("TwinkleFull"), Default.TwinkleFull);
			Scalar(TEXT("UnitsAMeter"), 100.f);
			for (const TCHAR* Value : {TEXT("FogStart"), TEXT("FogEnd"), TEXT("FogAmount")})
			{
				auto* Parameter = Input<UMaterialExpressionCollectionParameter>(Value);
				Parameter->Collection = &FogValues;
				Parameter->ParameterName = Value;
				Parameter->ParameterId = FogValues.GetParameterId(Value);
			}
		}
	};
}

FString VertexCode() { return WithNumbers(FString(Shared) + Moved); }
FString PixelCode() { return WithNumbers(FString(Shared) + Colored); }
FString CarriedCode() { return WithNumbers(FString(Shared) + ToPixel); }

UMaterial* Make(UObject* Outer, FName Name, bool bAfterDOF)
{
	auto* FogValues = LoadObject<UMaterialParameterCollection>(nullptr, PersonalSkyVisibility::FogValuesPath);
	if (!FogValues) return nullptr;
	auto* Mat = NewObject<UMaterial>(Outer, Name, Outer && Outer->IsA<UPackage>() && Name != NAME_None ? RF_Public | RF_Standalone : RF_Transient);
	Mat->MaterialDomain = MD_Surface;
	Mat->BlendMode = BLEND_Additive;
	Mat->SetShadingModel(MSM_Unlit);
	Mat->TwoSided = true;
	// The depth is tested in the shader, at the light's middle.
	Mat->bDisableDepthTest = true;
	// The engine's fog is off in this client; the sprite takes the client's fog from its collection.
	Mat->bUseTranslucencyVertexFog = false;
	Mat->TranslucencyPass = bAfterDOF ? MTP_AfterDOF : MTP_BeforeDOF;
	Mat->FloatPrecisionMode = MFPM_Full;

	FNode Vertex(*Mat, TEXT("PersonalFarLightsCorner"), CMOT_Float3, VertexCode());
	// In the vertex shader the position is the mesh's own: the sprite's place.
	Vertex.Common(*FogValues, true);
	Vertex.TexCoord(TEXT("Corner"), 0);
	FNode Carried(*Mat, TEXT("PersonalFarLightsCarried"), CMOT_Float4, CarriedCode());
	Carried.Common(*FogValues, true);
	Carried.TexCoord(TEXT("Corner"), 0);
	Carried.Input<UMaterialExpressionVertexNormalWS>(TEXT("Normal"));
	Carried.Scalar(TEXT("DepthSoft"), DepthSoftMeters * 100.f);
	FNode Pixel(*Mat, TEXT("PersonalFarLightsColor"), CMOT_Float3, PixelCode());
	Pixel.Common(*FogValues, false);
	Pixel.Input<UMaterialExpressionVertexColor>(TEXT("Tint"));
	// Its output 0 is the color alone, 4 the alpha.
	Pixel.Input<UMaterialExpressionVertexColor>(TEXT("FadeShare"), 4);
	// The code reads the depth itself (CalcSceneDepth); this node gives the material the scene's textures for it.
	Pixel.Input<UMaterialExpressionSceneDepth>(TEXT("SceneHere"));
	const FSettings Default;
	Pixel.Scalar(TEXT("CoreStrength"), Default.CoreStrength);
	Pixel.Scalar(TEXT("HaloStrength"), Default.HaloStrength);
	Pixel.Scalar(TEXT("FogDimming"), Default.FogDimming);
	Pixel.Scalar(TEXT("FarDimming"), Default.FarDimming);
	Pixel.Scalar(TEXT("FarStart"), Default.FarDimmingStart * 100.f);
	Pixel.Scalar(TEXT("FarEnd"), Default.FarDimmingEnd * 100.f);
	Pixel.Scalar(TEXT("LightGain"), Default.Strength);
	Pixel.Scalar(TEXT("PinFade"), Default.PinFade);
	Pixel.Scalar(TEXT("PinLeast"), Default.PinLeast);
	Pixel.Scalar(TEXT("RoomGain"), Default.Strength);
	Pixel.Scalar(TEXT("FlameCoreGain"), Default.Strength);
	Pixel.Scalar(TEXT("FlameHaloGain"), Default.Strength);
	Pixel.Scalar(TEXT("DepthSoft"), DepthSoftMeters * 100.f);
	Pixel.Scalar(TEXT("WallsEnd"), WallsEnd(PersonalFarScenery::InteriorRings) * 100.f);
	auto* Interpolated = NewObject<UMaterialExpressionVertexInterpolator>(Mat);
	Interpolated->Input.Connect(0, Carried.Custom);
	Pixel.Input(TEXT("Carried"), Interpolated);
	Mat->GetEditorOnlyData()->WorldPositionOffset.Connect(0, Vertex.Custom);
	Mat->GetEditorOnlyData()->EmissiveColor.Connect(0, Pixel.Custom);
	Mat->PreEditChange(nullptr);
	Mat->PostEditChange();
	return Mat;
}
}
#endif

int32 UPersonalFarLightsMaterialCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace PersonalFarLights;
	// The file is made anew, not changed: the one on disk is not loaded first, and the engine would refuse to save over it.
	UPackage* Package = CreatePackage(MaterialPackage);
	Package->MarkAsFullyLoaded();
	UMaterial* Material = PersonalFarLightsMaterial::Make(Package, *FPackageName::GetShortName(MaterialPackage));
	return Material ? PersonalTerrainShader::Save(*Material) : 1;
#else
	return 1;
#endif
}
