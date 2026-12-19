#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalTerrainShadow.h"
#include "Personal/PersonalWorldPack.h"
#include "Subsystems/WorldSubsystem.h"
#include "PersonalSkyVisibility.generated.h"

class UACETerrainPresenterComponent;
class UCameraComponent;
class UMaterial;
class UMaterialInstanceDynamic;
class UTexture2D;

/**
 * Sky visibility: places that see little open sky (valley floors, the feet of cliffs) get less light. A post-process material
 * on the player's camera multiplies the picture, before the particles are added, by the sky visibility of the ground below
 * each pixel, from the world pack.
 */
namespace PersonalSkyVisibility
{
	constexpr int32 Dim = PersonalHorizon::Dim;
	/** The effect is full at the ground and gone this many meters above it. */
	constexpr float FadeHeight = 30.f;

	/** Option row PersonalSkyVisibility: the Sky Visibility check box. Also personal.SkyVisibility.Draw. */
	inline constexpr const TCHAR* OptionKey = TEXT("PersonalSkyVisibility");
	/** Made by the PersonalSkyVisibilityMaterial commandlet (PersonalSkyVisibilityMaterial.h). */
	inline constexpr const TCHAR* MaterialPackage = TEXT("/Game/Personal/M_PersonalSkyVisibility");
	inline constexpr const TCHAR* MaterialPath = TEXT("/Game/Personal/M_PersonalSkyVisibility.M_PersonalSkyVisibility");
	/** The client's fog distances, which its own materials read too. */
	inline constexpr const TCHAR* FogValuesPath = TEXT("/Game/ACE/RuntimeMaterials/MPC_ACEWorldFog_v2.MPC_ACEWorldFog_v2");

	/** The option, and not Classic rendering. */
	bool IsOn();

	/** The dashboard's values; not saved. */
	struct FSettings
	{
		/** How much light a place without any open sky loses in a hill's shadow, and where no hill shades it. */
		float Strength = .85f;
		float StrengthInSun = 1.f;
		float Contrast = 1.f;
	};
	FSettings Settings();

	/**
	 * The far terrain's rule: outdoors and inside buildings, not in a dungeon. A dungeon is an indoor cell in a landblock
	 * without buildings (UACETerrainPresenterComponent::NeedsExteriorTerrain).
	 */
	bool IsShownAt(const UACETerrainPresenterComponent& Terrain, uint32 Cell);

	/** How much of the fog covers a pixel, as the client's materials work it out. Centimeters. */
	float Fog(float Distance, float FogStart, float FogEnd, float FogAmount);
	/** The material's math: what the picture is multiplied with. Shadow is 0 in the sun and 1 in a hill's shadow, Above in meters. */
	float Darkening(float Visible, float Shadow, float Above, float FogShare, const FSettings& With);

	struct FTextures
	{
		/** The pack's sky layer; the ground's height indexes; the 256 heights. */
		UTexture2D* Sky = nullptr;
		UTexture2D* Ground = nullptr;
		UTexture2D* Heights = nullptr;
	};
	void SetTextures(UMaterialInstanceDynamic& Material, const FTextures& Textures);
	/** Shadow is null without a terrain shadow: then every place counts as in the sun. */
	void SetParameters(UMaterialInstanceDynamic& Material, const FSettings& With, const PersonalTerrainShadow::FCurrent* Shadow, float WorldScale);
}

/** Reads the layer when the world pack is ready and keeps the pass on the player's camera, except in dungeons. */
UCLASS()
class UPersonalSkyVisibilitySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	friend class FPersonalSkyVisibilityPassTest;
	/** True when the pass can be drawn with this pack. Starts what is missing: the layer, the ground, the material. */
	bool Follow(const PersonalWorldPack::FPackPtr& Current);
	/** The material file and the layer's texture. False when one is missing, said once in the log. */
	bool Prepare();
	void StartLayer();
	/** The camera the player sees the world through; null on the loading screen, in portal space and in dungeons. */
	UCameraComponent* WantedCamera();
	/** Moves the pass to this camera; null takes it off. */
	void Attach(UCameraComponent* Camera);

	UPROPERTY()
	TObjectPtr<UMaterial> Material;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Instance;
	UPROPERTY()
	TObjectPtr<UTexture2D> Sky;
	TWeakObjectPtr<UCameraComponent> AttachedTo;
	TWeakObjectPtr<UACETerrainPresenterComponent> Presenter;

	PersonalWorldPack::FPackPtr Pack;
	bool bReady = false;
	bool bFailed = false;
};
