#include "Personal/PersonalLoadCenter.h"
#include "ACEDatSubsystem.h"
#include "ACEPlayerController.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace PersonalLoadCenter
{
namespace
{
	/** The view is the portal tunnel's: its camera stands at the world's origin, not near the character. */
	bool IsTunnelView(const UWorld& World, const APlayerController& Controller)
	{
		const auto* Client = Cast<AACEPlayerController>(&Controller);
		const UGameInstance* Game = World.GetGameInstance();
		const auto* Dat = Game ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
		return (Client && Client->IsWorldTransitionActive()) || (Dat && Dat->IsInPortalSpace());
	}
}

FVector Location(const UWorld* World, const FVector& Camera)
{
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	return Pawn ? Pawn->GetActorLocation() : Camera;
}

FVector Location(const UWorld* World)
{
	FVector Eye = FVector::ZeroVector;
	FRotator Turn;
	if (const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr) Controller->GetPlayerViewPoint(Eye, Turn);
	return Location(World, Eye);
}

float CameraDistance(const UWorld* World)
{
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn || IsTunnelView(*World, *Controller)) return 0.f;
	FVector Eye;
	FRotator Turn;
	Controller->GetPlayerViewPoint(Eye, Turn);
	return float(FVector::Dist(Eye, Pawn->GetActorLocation()));
}

float NextStep(float Kept, float Distance)
{
	return FMath::Abs(Distance - Kept) < StepUnits ? Kept : FMath::RoundToFloat(Distance / StepUnits) * StepUnits;
}

float Added(const UWorld* World)
{
	auto* Center = World ? World->GetSubsystem<UPersonalLoadCenterSubsystem>() : nullptr;
	return Center ? Center->Added() : 0.f;
}
}

bool UPersonalLoadCenterSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return PLATFORM_DESKTOP && World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UPersonalLoadCenterSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPersonalLoadCenterSubsystem, STATGROUP_Tickables);
}

void UPersonalLoadCenterSubsystem::Deinitialize()
{
	ClearListener();
	Super::Deinitialize();
}

float UPersonalLoadCenterSubsystem::Added()
{
	Kept = PersonalLoadCenter::NextStep(Kept, PersonalLoadCenter::CameraDistance(GetWorld()));
	return Kept;
}

void UPersonalLoadCenterSubsystem::Tick(float DeltaTime)
{
	UpdateListener();
}

void UPersonalLoadCenterSubsystem::ClearListener()
{
	if (APlayerController* Controller = Listening.Get()) Controller->ClearAudioListenerOverride();
	Listening = nullptr;
}

void UPersonalLoadCenterSubsystem::UpdateListener()
{
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const auto* Client = Cast<AACEPlayerController>(Controller);
	// 0 without a pawn and in portal space: the engine's own listener, the camera.
	const bool bWas = Listening.IsValid() && Listening == Controller;
	if (!PersonalLoadCenter::ListensAtCharacter(bWas, PersonalLoadCenter::CameraDistance(GetWorld())) || (Client && Client->IsVRActive()))
	{
		ClearListener();
		return;
	}
	if (Listening != Controller) ClearListener();
	Listening = Controller;
	FVector Eye;
	FRotator Turn;
	Controller->GetPlayerViewPoint(Eye, Turn);
	Controller->SetAudioListenerOverride(nullptr, PersonalLoadCenter::Location(GetWorld(), Eye), Turn);
}
