#pragma once

#include "CoreMinimal.h"
#include "Personal/PersonalWorldPack.h"
#include "Subsystems/WorldSubsystem.h"
#include "PersonalTerrainGround.generated.h"

class UTexture2D;

/**
 * The world's ground height on the graphics card, once for everything that needs it (Terrain Shadows, Sky Visibility): the
 * height index of every corner, and the 256 heights in meters. Made when the first of them asks.
 */
UCLASS()
class UPersonalTerrainGroundSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** True once the textures have this pack's ground. The first call with a pack starts the reading on a worker. */
	bool Ask(const PersonalWorldPack::FPackPtr& Wanted);
	/** The same two objects for every pack; null before the first Ask. */
	UTexture2D* GetGround() const { return Ground; }
	UTexture2D* GetHeights() const { return Heights; }

private:
	void Start();

	UPROPERTY()
	TObjectPtr<UTexture2D> Ground;
	UPROPERTY()
	TObjectPtr<UTexture2D> Heights;

	PersonalWorldPack::FPackPtr Pack;
	bool bReady = false;
};
