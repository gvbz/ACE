#include "Personal/PersonalShadowsSubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Personal/PersonalLoadCenter.h"
#include "TimerManager.h"

bool UPersonalShadowsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return PLATFORM_DESKTOP && World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UPersonalShadowsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	InWorld.GetTimerManager().SetTimer(Timer, this, &UPersonalShadowsSubsystem::Update, .1f, true);
}

void UPersonalShadowsSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(Timer);
	Super::Deinitialize();
}

UDirectionalLightComponent* UPersonalShadowsSubsystem::FindSun()
{
	if (UDirectionalLightComponent* Known = Sun.Get()) return Known;
	Keeper.Reset();
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		// The client's own sun (AACESkyDomeActor::UpdateWorldLighting).
		if (!It->ActorHasTag(TEXT("ACERuntimeLight"))) continue;
		Sun = It->FindComponentByClass<UDirectionalLightComponent>();
		break;
	}
	return Sun.Get();
}

void UPersonalShadowsSubsystem::Update()
{
	UDirectionalLightComponent* Light = FindSun();
	if (!Light) return;
	// Another shadow level: the client has written its values anew, even where its new range is by chance the one written here (300 m
	// and 300 m more at Medium are its 600 m at High).
	if (Cascades != Light->DynamicShadowCascades) Keeper.Reset();
	Cascades = Light->DynamicShadowCascades;
	const PersonalShadows::FLayout Current{Light->DynamicShadowDistanceMovableLight, Light->CascadeDistributionExponent};
	const PersonalShadows::FLayout Next = Keeper.Next(Current, PersonalShadows::IsActive(), {PersonalShadows::RangeCm(), PersonalShadows::Exponent()},
		PersonalLoadCenter::Added(GetWorld()));
	// Each does nothing when the value is the same.
	Light->SetDynamicShadowDistanceMovableLight(Next.RangeCm);
	Light->SetCascadeDistributionExponent(Next.Exponent);
}
