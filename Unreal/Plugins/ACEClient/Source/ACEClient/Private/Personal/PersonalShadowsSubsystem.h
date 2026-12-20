#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Personal/PersonalShadows.h"
#include "Subsystems/WorldSubsystem.h"
#include "PersonalShadowsSubsystem.generated.h"

class UDirectionalLightComponent;

/**
 * The range and the cascade exponent of the sun's shadow maps, written when they differ: this feature's at Shadows High and Cinematic, else the client's, with the
 * camera's distance from the character on the range.
 */
UCLASS()
class UPersonalShadowsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	void Update();

private:
	UDirectionalLightComponent* FindSun();
	TWeakObjectPtr<UDirectionalLightComponent> Sun;
	PersonalShadows::FLayoutKeeper Keeper;
	/** The cascades the client gave the sun at the last update. */
	int32 Cascades = 0;
	FTimerHandle Timer;
};
