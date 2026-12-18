#include "Personal/PersonalTerrainShadowMaterial.h"

#if WITH_EDITOR
#include "Engine/Texture2D.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/PackageName.h"
#include "Personal/PersonalTerrainShadow.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

FString PersonalTerrainShadowMaterial::Code()
{
	// The same as PersonalTerrainShadow::GroundAt, HorizonAbove and Light. Corner X is east (-X in Unreal), corner Y north, a
	// texel's center on its corner. The ground is the cell's two triangles, split as FACELandblockMeshBuilder::GetSplitDir does.
	FString Text = TEXT(R"(float2 Corner = float2(-Position.x, Position.y) * CellsPerUnit;
float2 UV = (Corner + 0.5) / DIM.0;
float2 Horizons = Texture2DSampleLevel(Angles, AnglesSampler, UV, 0).rg * MAXTANGENT;
if (TallObjects > 0.5)
{
	int2 Cell = clamp(int2(floor(Corner)), 0, DIM - 2);
	float2 In = saturate(Corner - float2(Cell));
	float4 Index = float4(Ground.Load(int3(Cell, 0)).r, Ground.Load(int3(Cell + int2(1, 0), 0)).r, Ground.Load(int3(Cell + int2(0, 1), 0)).r, Ground.Load(int3(Cell + int2(1, 1), 0)).r);
	int4 Entry = int4(round(Index * 255.0));
	float SW = Heights.Load(int3(Entry.x, 0, 0)).r;
	float SE = Heights.Load(int3(Entry.y, 0, 0)).r;
	float NW = Heights.Load(int3(Entry.z, 0, 0)).r;
	float NE = Heights.Load(int3(Entry.w, 0, 0)).r;
	uint2 C = uint2(Cell);
	uint Word = C.x * C.y * 0x0CCAC033u - C.x * 0x421BE3BDu + C.y * 0x6C1AC587u - 0x519B8F25u;
	float Land;
	if ((Word & 0x80000000u) == 0u)
		Land = In.x + In.y <= 1.0 ? SW + In.x * (SE - SW) + In.y * (NW - SW) : NE + (1.0 - In.x) * (NW - NE) + (1.0 - In.y) * (SE - NE);
	else
		Land = In.x >= In.y ? SW + In.x * (SE - SW) + In.y * (NE - SE) : SW + In.y * (NW - SW) + In.x * (NE - NW);
	float Above = max(Position.z * CellsPerUnit * CELLMETERS - Land, 0.0);
	float2 Near = Texture2DSampleLevel(Distances, DistancesSampler, UV, 0).rg;
	Horizons -= Above * Near * Near / CELLMETERS;
}
float Horizon = lerp(Horizons.x, Horizons.y, Blend);
float Lit = saturate((SunTangent - Horizon) / max(EdgeSoftness, 0.0001) + 0.5);
return lerp(1.0 - Strength, 1.0, Lit);)");
	Text.ReplaceInline(TEXT("MAXTANGENT"), *FString::Printf(TEXT("%.1f"), PersonalHorizon::MaxTangent), ESearchCase::CaseSensitive);
	Text.ReplaceInline(TEXT("CELLMETERS"), *FString::Printf(TEXT("%.1f"), PersonalHorizon::CellMeters), ESearchCase::CaseSensitive);
	Text.ReplaceInline(TEXT("DIM"), *FString::FromInt(PersonalHorizon::Dim), ESearchCase::CaseSensitive);
	return Text;
}

UMaterial* PersonalTerrainShadowMaterial::Make(UPackage* Package, FName Name)
{
	auto* Mat = NewObject<UMaterial>(Package, Name, RF_Public | RF_Standalone);
	Mat->MaterialDomain = MD_LightFunction;
	Mat->FloatPrecisionMode = MFPM_Full;
	auto* Data = Mat->GetEditorOnlyData();
	auto Add = [&](UMaterialExpression* Expression)
	{
		Expression->Material = Mat;
		Data->ExpressionCollection.AddExpression(Expression);
	};
	auto* Custom = NewObject<UMaterialExpressionCustom>(Mat);
	Custom->Description = TEXT("PersonalTerrainShadow");
	Custom->OutputType = CMOT_Float1;
	Custom->Inputs.Reset();
	auto Input = [&](const TCHAR* Pin, UMaterialExpression* Expression)
	{
		FCustomInput& In = Custom->Inputs.AddDefaulted_GetRef();
		In.InputName = Pin;
		In.Input.Connect(0, Expression);
		Add(Expression);
	};
	// Reading the world position is also what keeps the function out of the engine's light function atlas.
	Input(TEXT("Position"), NewObject<UMaterialExpressionWorldPosition>(Mat));
	for (const TCHAR* Texture : {TEXT("Angles"), TEXT("Distances"), TEXT("Ground"), TEXT("Heights")})
	{
		auto* Parameter = NewObject<UMaterialExpressionTextureObjectParameter>(Mat);
		Parameter->ParameterName = Texture;
		Parameter->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		Parameter->UpdateParameterGuid(true, true);
		Input(Texture, Parameter);
	}
	const TPair<const TCHAR*, float> Scalars[] = {{TEXT("CellsPerUnit"), 1.f / 2400.f}, {TEXT("Blend"), 0.f}, {TEXT("SunTangent"), 1.f},
		{TEXT("EdgeSoftness"), .03f}, {TEXT("Strength"), 1.f}, {TEXT("TallObjects"), 1.f}};
	for (const auto& Scalar : Scalars)
	{
		auto* Parameter = NewObject<UMaterialExpressionScalarParameter>(Mat);
		Parameter->ParameterName = Scalar.Key;
		Parameter->DefaultValue = Scalar.Value;
		Parameter->UpdateParameterGuid(true, true);
		Input(Scalar.Key, Parameter);
	}
	Custom->Code = Code();
	Add(Custom);
	Data->EmissiveColor.Connect(0, Custom);
	Mat->PreEditChange(nullptr);
	Mat->PostEditChange();
	return Mat;
}
#endif

int32 UPersonalTerrainShadowMaterialCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace PersonalTerrainShadow;
	UPackage* Package = CreatePackage(MaterialPackage);
	UMaterial* Material = PersonalTerrainShadowMaterial::Make(Package, *FPackageName::GetShortName(MaterialPackage));
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
	const FString File = FPackageName::LongPackageNameToFilename(MaterialPackage, FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bSaved = UPackage::SavePackage(Package, Material, *File, Args);
	UE_LOG(LogTemp, Display, TEXT("PersonalTerrainShadowMaterial: %s '%s'"), bSaved ? TEXT("saved") : TEXT("cannot save"), *File);
	return bSaved ? 0 : 1;
#else
	return 1;
#endif
}
