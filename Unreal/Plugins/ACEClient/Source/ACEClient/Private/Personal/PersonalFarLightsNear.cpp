#include "Personal/PersonalFarLightsNear.h"
#include "ACERuntimeOptions.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UObjectIterator.h"

namespace PersonalFarLightsNear
{
namespace
{
	/** The doors are looked at this often, in seconds: their lights do not move. */
	constexpr double DoorSeconds = .25;
	void SetDoor(USpotLightComponent& Light, float Distance)
	{
		Light.SetMaxDrawDistance(Distance);
		Light.SetMaxDistanceFadeRange(Distance * DoorFade / DoorDistance);
	}
}

float PointEnd()
{
	static const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("ace.FXLightMaxDistance"));
	const float Set = Variable ? FMath::Max(Variable->GetFloat(), 0.f) : 0.f;
	return ACERuntimeOptions::DynamicLightingQuality() == 1 ? FMath::Min(Set, 1500.f) : Set;
}

void FReach::FHeld::Hold(const TCHAR* Name, TFunctionRef<float(float Client)> Value)
{
	if (!Variable) Variable = IConsoleManager::Get().FindConsoleVariable(Name);
	if (!Variable) return;
	const float Now = Variable->GetFloat();
	if (!bHeld || !FMath::IsNearlyEqual(Now, Written, 1.e-4f)) Client = Now;
	bHeld = true;
	const float Wanted = Value(Client);
	// With the priority it has: the client and the console can still set it, and the next frame puts this back.
	if (!FMath::IsNearlyEqual(Now, Wanted, 1.e-4f))
	{
		if (Variable->IsVariableInt()) Variable->SetWithCurrentPriority(FMath::RoundToInt32(Wanted));
		else Variable->SetWithCurrentPriority(Wanted);
	}
	Written = Variable->GetFloat();
}

void FReach::FHeld::Release()
{
	if (bHeld && Variable && FMath::IsNearlyEqual(Variable->GetFloat(), Written, 1.e-4f))
	{
		if (Variable->IsVariableInt()) Variable->SetWithCurrentPriority(FMath::RoundToInt32(Client));
		else Variable->SetWithCurrentPriority(Client);
	}
	bHeld = false;
}

void FReach::Apply(const UWorld& World, float Distance, int32 Count, float DoorLightDistance, float WorldScale)
{
	bApplied = true;
	// Near Light Count alone: the video option is the count only where the client's values apply, and what the variable gets back.
	const int32 Limit = FMath::RoundToInt32(ACERuntimeOptions::Get(TEXT("EffectLightLimit")));
	const int32 Lights = FMath::Clamp(Count, CountLow, CountHigh);
	Budget.Hold(TEXT("ace.FXLightBudget"), [&](float) { return float(Lights); });
	// The option itself, not the variable it sets: one changed to the very count that is held cannot be seen in the variable.
	if (Option >= 0 && Option != Limit) Budget.Client = float(Limit);
	Option = Limit;
	Distances.Hold(TEXT("ace.FXLightMaxDistance"), [&](float) { return Distance * WorldScale; });
	Small.Hold(TEXT("r.MinScreenRadiusForLights"), [&](float Client) { return FMath::Min(Client, ScreenRadius(FMath::Max(Distance, DoorLightDistance))); });
	ApplyDoors(World, DoorLightDistance * WorldScale);
}

void FReach::ApplyDoors(const UWorld& World, float Distance)
{
	const double Now = FPlatformTime::Seconds();
	if (Now < NextDoors && DoorsAt == Distance) return;
	NextDoors = Now + DoorSeconds;
	DoorsAt = Distance;
	Held.Reset();
	for (TObjectIterator<USpotLightComponent> It; It; ++It)
	{
		const AActor* Owner = It->GetOwner();
		if (It->GetWorld() != &World || !It->IsRegistered() || !Owner || !Owner->ActorHasTag(TEXT("ACEDoorwaySpill"))) continue;
		SetDoor(**It, Distance);
		Held.Add(*It);
	}
}

void FReach::Release()
{
	if (!bApplied) return;
	bApplied = false;
	// Classic rendering has set its own count already: the variable is not what was written, and stays.
	if (ACERuntimeOptions::ClassicRendering()) Budget.Client = float(ACERuntimeOptions::ClassicDynamicLightLimit);
	Budget.Release();
	Distances.Release();
	Small.Release();
	Option = -1;
	NextDoors = 0.;
	for (const TWeakObjectPtr<USpotLightComponent>& Weak : Held)
		if (USpotLightComponent* Light = Weak.Get())
			SetDoor(*Light, DoorDistance);
	Held.Reset();
}
}
