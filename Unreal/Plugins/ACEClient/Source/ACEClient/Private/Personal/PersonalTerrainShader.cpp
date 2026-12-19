#include "Personal/PersonalTerrainShader.h"

#if WITH_EDITOR
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Misc/PackageName.h"
#include "Personal/PersonalHorizon.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace PersonalTerrainShader
{
// Corner X is east (-X in Unreal), corner Y north, a texel's center on its corner.
const TCHAR* const Place = TEXT(R"(float2 Corner = float2(-Position.x, Position.y) * CellsPerUnit;
float2 UV = (Corner + 0.5) / DIM.0;
)");

// The ground is the cell's two triangles, split as FACELandblockMeshBuilder::GetSplitDir does.
const TCHAR* const Ground = TEXT(R"(	int2 Cell = clamp(int2(floor(Corner)), 0, DIM - 2);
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
)");

const TCHAR* const Horizons = TEXT(R"(float2 Horizons = Texture2DSampleLevel(Angles, AnglesSampler, UV, 0).rg * MAXTANGENT;
)");

const TCHAR* const Raised = TEXT(R"(	float2 Near = Texture2DSampleLevel(Distances, DistancesSampler, UV, 0).rg;
	Horizons -= Above * Near * Near / CELLMETERS;
)");

const TCHAR* const Lit = TEXT(R"(float Horizon = lerp(Horizons.x, Horizons.y, Blend);
float Lit = saturate((SunTangent - Horizon) / max(EdgeSoftness, 0.0001) + 0.5);
)");

FString WithNumbers(FString Code)
{
	Code.ReplaceInline(TEXT("MAXTANGENT"), *FString::Printf(TEXT("%.1f"), PersonalHorizon::MaxTangent), ESearchCase::CaseSensitive);
	Code.ReplaceInline(TEXT("CELLMETERS"), *FString::Printf(TEXT("%.1f"), PersonalHorizon::CellMeters), ESearchCase::CaseSensitive);
	Code.ReplaceInline(TEXT("DIM"), *FString::FromInt(PersonalHorizon::Dim), ESearchCase::CaseSensitive);
	return Code;
}

FMaker::FMaker(UMaterial& InMaterial, const TCHAR* Description, ECustomMaterialOutputType Output)
	: Material(InMaterial), Custom(NewObject<UMaterialExpressionCustom>(&InMaterial))
{
	Custom->Description = Description;
	Custom->OutputType = Output;
	Custom->Inputs.Reset();
}

void FMaker::Add(UMaterialExpression* Expression)
{
	Expression->Material = &Material;
	Material.GetEditorOnlyData()->ExpressionCollection.AddExpression(Expression);
}

void FMaker::Input(const TCHAR* Pin, UMaterialExpression* Expression)
{
	FCustomInput& In = Custom->Inputs.AddDefaulted_GetRef();
	In.InputName = Pin;
	In.Input.Connect(0, Expression);
	Add(Expression);
}

void FMaker::Texture(const TCHAR* Name)
{
	auto* Parameter = NewObject<UMaterialExpressionTextureObjectParameter>(&Material);
	Parameter->ParameterName = Name;
	Parameter->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
	Parameter->UpdateParameterGuid(true, true);
	Input(Name, Parameter);
}

void FMaker::Scalar(const TCHAR* Name, float Default)
{
	auto* Parameter = NewObject<UMaterialExpressionScalarParameter>(&Material);
	Parameter->ParameterName = Name;
	Parameter->DefaultValue = Default;
	Parameter->UpdateParameterGuid(true, true);
	Input(Name, Parameter);
}

void FMaker::Finish(const FString& Code)
{
	Custom->Code = Code;
	Add(Custom);
	Material.GetEditorOnlyData()->EmissiveColor.Connect(0, Custom);
	Material.PreEditChange(nullptr);
	Material.PostEditChange();
}

int32 Save(UMaterial& Material)
{
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
	UPackage* Package = Material.GetPackage();
	const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bSaved = UPackage::SavePackage(Package, &Material, *File, Args);
	UE_LOG(LogTemp, Display, TEXT("PersonalTerrainShader: %s '%s'"), bSaved ? TEXT("saved") : TEXT("cannot save"), *File);
	return bSaved ? 0 : 1;
}
}
#endif
