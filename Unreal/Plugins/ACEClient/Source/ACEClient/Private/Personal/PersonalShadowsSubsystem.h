#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Personal/PersonalShadows.h"
#include "Subsystems/WorldSubsystem.h"
#include "PersonalShadowsSubsystem.generated.h"

class UDirectionalLightComponent;

/** Fixed Shadows on the sun: writes the range and the cascade exponent when they differ, and puts the client's back. */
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
	FTimerHandle Timer;
};
