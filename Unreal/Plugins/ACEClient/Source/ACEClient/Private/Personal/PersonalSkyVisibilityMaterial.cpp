#include "Personal/PersonalSkyVisibilityMaterial.h"

#if WITH_EDITOR
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/PackageName.h"
#include "Personal/PersonalSkyVisibility.h"
#include "Personal/PersonalTerrainShader.h"
#include "UObject/Package.h"

FString PersonalSkyVisibilityMaterial::Code()
{
	// The same as PersonalSkyVisibility::Fog and Darkening. The first line leaves the sky alone: it is drawn without depth, so the
	// depth there is far beyond the world's 49 km.
	using namespace PersonalTerrainShader;
	FString Text = FString(TEXT("if (Depth.r > 5.0e7) return Scene.rgb;\n")) + Place
		+ TEXT("float Visible = Texture2DSampleLevel(Sky, SkySampler, UV, 0).r;\n") + Ground
		+ TEXT("float Shade = 0.0;\nif (HasShadow > 0.5)\n{\n") + Horizons + TEXT("if (TallObjects > 0.5)\n{\n") + Raised + TEXT("}\n") + Lit
		+ TEXT(R"(Shade = (1.0 - Lit) * ShadowStrength;
}
float FogShare = saturate((distance(Position, Eye) - FogStart) / max(FogEnd - FogStart, 1.0) * FogAmount);
float K = lerp(StrengthInSun, Strength, Shade);
float Fade = (1.0 - saturate(Above / FADEHEIGHT)) * (1.0 - FogShare);
return Scene.rgb * (1.0 - K * pow(saturate(1.0 - Visible), Contrast) * Fade);)");
	Text.ReplaceInline(TEXT("FADEHEIGHT"), *FString::Printf(TEXT("%.1f"), PersonalSkyVisibility::FadeHeight), ESearchCase::CaseSensitive);
	return WithNumbers(MoveTemp(Text));
}

UMaterial* PersonalSkyVisibilityMaterial::Make(UPackage* Package, FName Name)
{
	auto* FogValues = LoadObject<UMaterialParameterCollection>(nullptr, PersonalSkyVisibility::FogValuesPath);
	if (!FogValues) return nullptr;
	auto* Mat = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
	Mat->MaterialDomain = MD_PostProcess;
	// After the world, water and glass are drawn, before the AfterDOF particles, bloom and the tonemapper.
	Mat->BlendableLocation = BL_SceneColorBeforeDOF;
	Mat->FloatPrecisionMode = MFPM_Full;
	PersonalTerrainShader::FMaker Maker(*Mat, TEXT("PersonalSkyVisibility"), CMOT_Float3);
	for (const auto& Pin : {TPair<const TCHAR*, ESceneTextureId>{TEXT("Scene"), PPI_PostProcessInput0}, TPair<const TCHAR*, ESceneTextureId>{TEXT("Depth"), PPI_SceneDepth}})
	{
		auto* Picture = NewObject<UMaterialExpressionSceneTexture>(Mat);
		Picture->SceneTextureId = Pin.Value;
		Maker.Input(Pin.Key, Picture);
	}
	Maker.Input(TEXT("Position"), NewObject<UMaterialExpressionWorldPosition>(Mat));
	Maker.Input(TEXT("Eye"), NewObject<UMaterialExpressionCameraPositionWS>(Mat));
	for (const TCHAR* Texture : {TEXT("Sky"), TEXT("Ground"), TEXT("Heights"), TEXT("Angles"), TEXT("Distances")}) Maker.Texture(Texture);
	const PersonalSkyVisibility::FSettings Default;
	const TPair<const TCHAR*, float> Scalars[] = {{TEXT("CellsPerUnit"), 1.f / 2400.f}, {TEXT("Strength"), Default.Strength},
		{TEXT("StrengthInSun"), Default.StrengthInSun}, {TEXT("Contrast"), Default.Contrast}, {TEXT("HasShadow"), 0.f}, {TEXT("Blend"), 0.f},
		{TEXT("SunTangent"), 1.f}, {TEXT("EdgeSoftness"), .03f}, {TEXT("ShadowStrength"), 1.f}, {TEXT("TallObjects"), 1.f}};
	for (const auto& Scalar : Scalars) Maker.Scalar(Scalar.Key, Scalar.Value);
	for (const TCHAR* Value : {TEXT("FogStart"), TEXT("FogEnd"), TEXT("FogAmount")})
	{
		auto* Parameter = NewObject<UMaterialExpressionCollectionParameter>(Mat);
		Parameter->Collection = FogValues;
		Parameter->ParameterName = Value;
		Parameter->ParameterId = FogValues->GetParameterId(Value);
		Maker.Input(Value, Parameter);
	}
	Maker.Finish(Code());
	return Mat;
}
#endif

int32 UPersonalSkyVisibilityMaterialCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace PersonalSkyVisibility;
	UMaterial* Material = PersonalSkyVisibilityMaterial::Make(CreatePackage(MaterialPackage), *FPackageName::GetShortName(MaterialPackage));
	return Material ? PersonalTerrainShader::Save(*Material) : 1;
#else
	return 1;
#endif
}
