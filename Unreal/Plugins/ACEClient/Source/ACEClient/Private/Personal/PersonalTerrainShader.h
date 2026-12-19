#pragma once

#include "CoreMinimal.h"

#if WITH_EDITOR
#include "Materials/MaterialExpressionCustom.h"

class UMaterial;

/**
 * What the materials that read the world pack's textures have in common (M_PersonalTerrainShadow, M_PersonalSkyVisibility): the
 * shader code in parts, and the making and saving of a material with one custom node. A change of a part changes both files.
 */
namespace PersonalTerrainShader
{
	/** Corner (X is east, Y north) and UV, from Position and CellsPerUnit. */
	extern const TCHAR* const Place;
	/** Above: meters over the ground, 0 below it, as PersonalTerrainShadow::GroundAt. After Place. */
	extern const TCHAR* const Ground;
	/** Horizons: the tangents of the two directions, seen from the ground. After Place. */
	extern const TCHAR* const Horizons;
	/** The same seen from Above, as PersonalTerrainShadow::HorizonAbove. After Ground and Horizons. */
	extern const TCHAR* const Raised;
	/** Lit: 1 in light, 0 in a hill's shadow, as PersonalTerrainShadow::Light with a strength of 1. After Horizons. */
	extern const TCHAR* const Lit;
	/** Writes the world's numbers into the code: DIM, MAXTANGENT and CELLMETERS. */
	FString WithNumbers(FString Code);

	/** Fills a material with one custom node. Every input is a node of its own with the pin's name. */
	class FMaker
	{
	public:
		FMaker(UMaterial& InMaterial, const TCHAR* Description, ECustomMaterialOutputType Output);
		void Input(const TCHAR* Pin, UMaterialExpression* Expression);
		/** A texture parameter: the engine's white one until the client sets its own. */
		void Texture(const TCHAR* Name);
		void Scalar(const TCHAR* Name, float Default);
		/** The node's result is the emissive color. */
		void Finish(const FString& Code);

	private:
		void Add(UMaterialExpression* Expression);
		UMaterial& Material;
		UMaterialExpressionCustom* Custom;
	};

	/** Writes the material and its package to the content folder. For the commandlets, whose result it returns. */
	int32 Save(UMaterial& Material);
}
#endif
