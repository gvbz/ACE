#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "PersonalSkyVisibilityMaterial.generated.h"

class UMaterial;

#if WITH_EDITOR
namespace PersonalSkyVisibilityMaterial
{
	/** The pass's shader code. The file has to have the same (ACE.Personal.SkyVisibility.Material). */
	FString Code();
	/** Makes the material in a package. It reads the client's fog values (MPC_ACEWorldFog_v2); null when they are missing. */
	UMaterial* Make(UPackage* Package, FName Name);
}
#endif

/**
 * Makes Content/Personal/M_PersonalSkyVisibility.uasset. Run it after a change of the code, with the editor closed:
 * UnrealEditor-Cmd ACUnreal.uproject -run=PersonalSkyVisibilityMaterial
 */
UCLASS()
class UPersonalSkyVisibilityMaterialCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Params) override;
};
