#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "PersonalFarLightsMaterial.generated.h"

class UMaterial;

#if WITH_EDITOR
namespace PersonalFarLightsMaterial
{
	/** The shader code of the three custom nodes: a corner's offset, the color, and what the vertices give the pixels (the place on the sprite, how far the light's own model stands in front of it, how much of an opening shows). The file has to have the same (ACE.Personal.FarLights.Material). */
	FString VertexCode();
	FString PixelCode();
	FString CarriedCode();
	/**
	 * Makes the material. It reads the client's fog values (MPC_ACEWorldFog_v2); null when they are missing. With a package it is
	 * the file's; without, a transient one for a test or for the pass after the tonemapper (personal.FarLights.Pass 1).
	 */
	UMaterial* Make(UObject* Outer, FName Name, bool bAfterDOF = false);
}
#endif

/**
 * Makes Content/Personal/M_PersonalFarLights.uasset. Run it after a change of the code, with the editor closed:
 * UnrealEditor-Cmd ACUnreal.uproject -run=PersonalFarLightsMaterial
 */
UCLASS()
class UPersonalFarLightsMaterialCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
