#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "PersonalTerrainShadowMaterial.generated.h"

class UMaterial;

#if WITH_EDITOR
namespace PersonalTerrainShadowMaterial
{
	/** The light function's shader code. The file has to have the same (ACE.Personal.TerrainShadows.Material). */
	FString Code();
	/** Makes the material in a package. The textures are the engine's white one until the client sets its own. */
	UMaterial* Make(UPackage* Package, FName Name);
}
#endif

/**
 * Makes Content/Personal/M_PersonalTerrainShadow.uasset. Run it after a change of the code, with the editor closed:
 * UnrealEditor-Cmd ACUnreal.uproject -run=PersonalTerrainShadowMaterial
 */
UCLASS()
class UPersonalTerrainShadowMaterialCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
