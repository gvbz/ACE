#include "Personal/PersonalFarLightsNear.h"
#include "ACERuntimeOptions.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Personal/PersonalLoadCenter.h"
#include "UObject/UObjectIterator.h"

namespace PersonalFarLightsNear
{
namespace
{
	/** New doors are looked for this often, in seconds. */
	constexpr double DoorSeconds = .25;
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
	HoldSmall(World, FMath::Max(Distance, DoorLightDistance), WorldScale);
	ApplyDoors(World, DoorLightDistance * WorldScale);
}

void FReach::ApplyClient(const UWorld& World, float DoorLightDistance, float WorldScale)
{
	ReleaseVariables();
	// Outdoors as in a dungeon and a room with no view outside: no lamp near the character goes out by zoom.
	HoldSmall(World, FMath::Max(PointEnd() / FMath::Max(WorldScale, 1.f), DoorLightDistance), WorldScale);
	ApplyDoors(World, DoorLightDistance * WorldScale);
}

void FReach::HoldSmall(const UWorld& World, float Distance, float WorldScale)
{
	const float Away = PersonalLoadCenter::Added(&World) / FMath::Max(WorldScale, 1.f);
	Small.Hold(TEXT("r.MinScreenRadiusForLights"), [&](float Client) { return FMath::Min(Client, ScreenRadius(Distance + Away, LampRadius)); });
}

void FReach::ApplyDoors(const UWorld& World, float Distance)
{
	Held.RemoveAllSwap([](const FDoor& Door) { return !Door.Light.IsValid(); }, EAllowShrinking::No);
	if (const double Now = FPlatformTime::Seconds(); Now >= NextDoors)
	{
		NextDoors = Now + DoorSeconds;
		for (TObjectIterator<USpotLightComponent> It; It; ++It)
		{
			const AActor* Owner = It->GetOwner();
			if (It->GetWorld() != &World || !It->IsRegistered() || !Owner || !Owner->ActorHasTag(TEXT("ACEDoorwaySpill"))
				|| Held.ContainsByPredicate([&](const FDoor& Door) { return Door.Light == *It; })) continue;
			// Once: the engine makes the light anew with another draw distance, but not with another strength.
			It->SetMaxDrawDistance(0.f);
			Held.Add({*It, It->Intensity, It->Intensity});
		}
	}
	const FVector From = PersonalLoadCenter::Location(&World);
	for (FDoor& Door : Held)
	{
		USpotLightComponent& Light = *Door.Light;
		// Another strength than the one written last is the client's new one.
		if (Light.Intensity != Door.Written) Door.Client = Light.Intensity;
		// The middle of its bounds, as the engine measures it.
		Light.SetIntensity(Door.Client * DoorShare(float(FVector::Dist(From, Light.GetBoundingSphere().Center)), Distance));
		Door.Written = Light.Intensity;
	}
}

void FReach::ReleaseVariables()
{
	if (!bApplied) return;
	bApplied = false;
	// Classic rendering has set its own count already: the variable is not what was written, and stays.
	if (ACERuntimeOptions::ClassicRendering()) Budget.Client = float(ACERuntimeOptions::ClassicDynamicLightLimit);
	Budget.Release();
	Distances.Release();
	Option = -1;
}

void FReach::Release()
{
	ReleaseVariables();
	Small.Release();
	NextDoors = 0.;
	for (const FDoor& Door : Held)
		if (USpotLightComponent* Light = Door.Light.Get())
		{
			Light->SetIntensity(Light->Intensity == Door.Written ? Door.Client : Light->Intensity);
			Light->SetMaxDrawDistance(DoorDistance);
		}
	Held.Reset();
}
}
