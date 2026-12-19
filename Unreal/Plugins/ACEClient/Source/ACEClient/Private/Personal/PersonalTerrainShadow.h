#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalHorizon.h"
#include "Personal/PersonalWorldPack.h"
#include "Subsystems/WorldSubsystem.h"
#include "PersonalTerrainShadow.generated.h"

class ADirectionalLight;
class UDirectionalLightComponent;
class UMaterial;
class UMaterialInstanceDynamic;
class UTexture2D;

/**
 * Terrain shadow: a light function on the sun reads the horizon angles of the world pack by world position and takes
 * the sun's light away where the land toward the sun stands higher than the sun. It covers everything the sun lights:
 * loaded land, far terrain and objects. A point above the ground gets the horizon of its own height.
 */
namespace PersonalTerrainShadow
{
	constexpr int32 Dim = PersonalHorizon::Dim;
	constexpr int32 Directions = PersonalHorizon::Directions;

	/** Option row PersonalTerrainShadows: the Terrain Shadows check box. Also personal.TerrainShadow.Draw. */
	inline constexpr const TCHAR* OptionKey = TEXT("PersonalTerrainShadows");
	/** Made by the PersonalTerrainShadowMaterial commandlet (PersonalTerrainShadowMaterial.h). */
	inline constexpr const TCHAR* MaterialPackage = TEXT("/Game/Personal/M_PersonalTerrainShadow");
	inline constexpr const TCHAR* MaterialPath = TEXT("/Game/Personal/M_PersonalTerrainShadow.M_PersonalTerrainShadow");

	/** The two stored directions in the textures: red has the even one, green the odd one. */
	struct FPair
	{
		int32 Even = INDEX_NONE;
		int32 Odd = INDEX_NONE;
		bool IsSet() const { return Even != INDEX_NONE; }
		bool operator==(const FPair& Other) const { return Even == Other.Even && Odd == Other.Odd; }
	};

	/** Where the light comes from: Step counts stored directions (0 to 16) from east, counterclockwise. */
	struct FSun
	{
		float Step = 0.f;
		/** Tangent of the light's height above the horizon; negative below it. */
		float Tangent = 0.f;
	};
	/** From the light's travel direction in Unreal coordinates (east is -X, north +Y). */
	FSun SunOf(const FVector& LightDirection);

	/** The stored directions on both sides of the sun's bearing. */
	FPair PairOf(float Step);
	/** Weight of the green (odd) channel. A sun outside the pair's sector gets the nearer of the two. */
	float BlendOf(const FPair& Pair, float Step);

	/**
	 * The ground in meters at a place in cells, as loaded terrain draws it: the cell's two triangles. Ground is the
	 * pack's layer, Heights its 256 heights. The material does the same.
	 */
	float GroundAt(const TArray<uint8>& Ground, const TArray<float>& Heights, double CornerX, double CornerY);
	/** A stored horizon as seen from Above meters over the ground. Below the ground counts as on it. */
	float HorizonAbove(float Tangent, float InverseDistance, float Above);
	/** The material's math: 1 in light, 1 - Strength in shadow. Horizons are tangents, EdgeSoftness the full width of the edge. */
	float Light(float EvenHorizon, float OddHorizon, float Blend, float SunTangent, float EdgeSoftness, float Strength);

	/** The option, and not Classic rendering. At Shadows Off the engine leaves light functions out (r.LightFunctionQuality 0). */
	bool IsOn();
	float EdgeSoftness();
	float Strength();
	bool TallObjects();

	/** Two bytes a corner: the two directions of one layer. */
	void Interleave(const TArray<uint8>& Even, const TArray<uint8>& Odd, TArray<uint8>& Out);

	struct FTextures
	{
		/** Horizon angles and horizon distances, two directions each; the ground's height indexes; the 256 heights. */
		UTexture2D* Angles = nullptr;
		UTexture2D* Distances = nullptr;
		UTexture2D* Ground = nullptr;
		UTexture2D* Heights = nullptr;
	};
	UTexture2D* MakeTexture(int32 Width, int32 Height, EPixelFormat Format);
	/** Queues a whole texture's upload. The bytes live until the copy is done. */
	void Upload(UTexture2D& Texture, const TSharedRef<TArray<uint8>, ESPMode::ThreadSafe>& Bytes);
	void SetTextures(UMaterialInstanceDynamic& Material, const FTextures& Textures);
	void SetParameters(UMaterialInstanceDynamic& Material, float Blend, float SunTangent, float WorldScale);
	/** What the sun's function draws now, for another pass that needs the same shadow. */
	struct FCurrent
	{
		UTexture2D* Angles = nullptr;
		UTexture2D* Distances = nullptr;
		float Blend = 0.f;
		float SunTangent = 0.f;
		float EdgeSoftness = 0.f;
		float Strength = 0.f;
		bool bTallObjects = false;
	};
	/** Puts the function on the light, seen at every distance; null takes it off. */
	void SetFunction(UDirectionalLightComponent& Light, UMaterialInstanceDynamic* Material);

	/** The client's one call: every time the sun's direction is set, before its 0.12 degree step. */
	void UpdateSun(ADirectionalLight& Sun, const FVector& LightDirection, float WorldScale);
}

/** Holds the terrain shadow's textures and material for the world, filled from the world pack once it is ready. */
UCLASS()
class UPersonalTerrainShadowSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	void UpdateSun(UDirectionalLightComponent& Light, const FVector& LightDirection, float WorldScale);
	/** Unset while there is no terrain shadow: the option off, the textures not ready, or Shadows Off. */
	TOptional<PersonalTerrainShadow::FCurrent> GetCurrent() const;

private:
	/** The material file and the direction textures. False when one is missing, said once in the log. */
	bool Prepare();
	void UsePack(const PersonalWorldPack::FPackPtr& NewPack);
	/** Reads two directions on a worker, then replaces both direction textures. */
	void StartSwap(const PersonalTerrainShadow::FPair& Pair);

	UPROPERTY()
	TObjectPtr<UMaterial> Material;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Instance;
	UPROPERTY()
	TObjectPtr<UTexture2D> Angles;
	UPROPERTY()
	TObjectPtr<UTexture2D> Distances;

	PersonalWorldPack::FPackPtr Pack;
	/** What the textures have now. */
	PersonalTerrainShadow::FPair Shown;
	/** Where the light comes from, while the function is on it. */
	TOptional<PersonalTerrainShadow::FSun> Drawn;
	bool bSwapBusy = false;
	bool bFailed = false;
};
