#include "Personal/PersonalTerrainShadowMaterial.h"

#if WITH_EDITOR
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/PackageName.h"
#include "Personal/PersonalTerrainShader.h"
#include "Personal/PersonalTerrainShadow.h"
#include "UObject/Package.h"

FString PersonalTerrainShadowMaterial::Code()
{
	// The same as PersonalTerrainShadow::GroundAt, HorizonAbove and Light.
	using namespace PersonalTerrainShader;
	return WithNumbers(FString(Place) + Horizons + TEXT("if (TallObjects > 0.5)\n{\n") + Ground + Raised + TEXT("}\n") + Lit
		+ TEXT("return lerp(1.0 - Strength, 1.0, Lit);"));
}

UMaterial* PersonalTerrainShadowMaterial::Make(UPackage* Package, FName Name)
{
	auto* Mat = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
	Mat->MaterialDomain = MD_LightFunction;
	Mat->FloatPrecisionMode = MFPM_Full;
	PersonalTerrainShader::FMaker Maker(*Mat, TEXT("PersonalTerrainShadow"), CMOT_Float1);
	// Reading the world position is also what keeps the function out of the engine's light function atlas.
	Maker.Input(TEXT("Position"), NewObject<UMaterialExpressionWorldPosition>(Mat));
	for (const TCHAR* Texture : {TEXT("Angles"), TEXT("Distances"), TEXT("Ground"), TEXT("Heights")}) Maker.Texture(Texture);
	const TPair<const TCHAR*, float> Scalars[] = {{TEXT("CellsPerUnit"), 1.f / 2400.f}, {TEXT("Blend"), 0.f}, {TEXT("SunTangent"), 1.f},
		{TEXT("EdgeSoftness"), .03f}, {TEXT("Strength"), 1.f}, {TEXT("TallObjects"), 1.f}};
	for (const auto& Scalar : Scalars) Maker.Scalar(Scalar.Key, Scalar.Value);
	Maker.Finish(Code());
	return Mat;
}
#endif

int32 UPersonalTerrainShadowMaterialCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace PersonalTerrainShadow;
	return PersonalTerrainShader::Save(*PersonalTerrainShadowMaterial::Make(CreatePackage(MaterialPackage), *FPackageName::GetShortName(MaterialPackage)));
#else
	return 1;
#endif
}
