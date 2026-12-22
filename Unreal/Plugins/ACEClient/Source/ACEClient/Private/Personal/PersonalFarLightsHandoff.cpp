#include "Personal/PersonalFarLightsHandoff.h"
#include "ACERegionSceneryActor.h"
#include "ACEScriptComponent.h"

namespace PersonalFarLightsHandoff
{
namespace
{
	constexpr double CellUnits = 100.;
	TMultiMap<FIntVector, TWeakObjectPtr<UACEScriptComponent>> Known;
	const void* Listener = nullptr;
	TFunction<void(UACEScriptComponent&, const FVector&)> OnHeard;
	int32 SinceSweep = 0;

	FIntVector CellOf(const FVector& PlaceUnits)
	{
		return FIntVector(FMath::FloorToInt32(PlaceUnits.X / CellUnits), FMath::FloorToInt32(PlaceUnits.Y / CellUnits), FMath::FloorToInt32(PlaceUnits.Z / CellUnits));
	}
}

void Register(UACEScriptComponent& Component)
{
	// Only objects a landblock places: they have a light in the world pack. Region scenery (snow, insects) has none.
	const auto* Scenery = Cast<AACERegionSceneryActor>(Component.GetOwner());
	if (!Scenery || Scenery->IsRegionTerrainScenery()) return;
	const FVector Place = Scenery->GetActorLocation();
	const FIntVector Cell = CellOf(Place);
	const TWeakObjectPtr<UACEScriptComponent> Weak(&Component);
	if (!Known.FindPair(Cell, Weak)) Known.Add(Cell, Weak);
	// Now and then, the ones that are gone.
	if (++SinceSweep >= 256)
	{
		SinceSweep = 0;
		for (auto It = Known.CreateIterator(); It; ++It)
			if (!It.Value().IsValid()) It.RemoveCurrent();
	}
	if (OnHeard) OnHeard(Component, Place);
}

UACEScriptComponent* Find(const FVector& PlaceUnits, uint32 Setup)
{
	const FIntVector Cell = CellOf(PlaceUnits);
	UACEScriptComponent* Best = nullptr;
	double Nearest = FMath::Square(SamePlace);
	TArray<TWeakObjectPtr<UACEScriptComponent>, TInlineAllocator<4>> Here;
	for (int32 X = -1; X <= 1; ++X)
		for (int32 Y = -1; Y <= 1; ++Y)
			for (int32 Z = -1; Z <= 1; ++Z)
			{
				Here.Reset();
				Known.MultiFind(Cell + FIntVector(X, Y, Z), Here);
				for (const auto& Weak : Here)
				{
					UACEScriptComponent* Component = Weak.Get();
					const AActor* Owner = Component ? Component->GetOwner() : nullptr;
					if (!Owner || Component->GetSetupId() != Setup) continue;
					const double Away = FVector::DistSquared(Owner->GetActorLocation(), PlaceUnits);
					if (Away > Nearest) continue;
					Nearest = Away;
					Best = Component;
				}
			}
	return Best;
}

void Listen(const void* Owner, TFunction<void(UACEScriptComponent&, const FVector&)> Heard)
{
	Listener = Owner;
	OnHeard = MoveTemp(Heard);
}

void StopListening(const void* Owner)
{
	if (Listener != Owner) return;
	Listener = nullptr;
	OnHeard = nullptr;
}

void State(const UACEScriptComponent& Component, bool& bOutDrawable, bool& bOutDrawing)
{
	bOutDrawable = bOutDrawing = false;
	const AActor* Owner = Component.GetOwner();
	// A landblock outside the client's detail ring hides the object and stops its script; so does a building the player is in.
	if (!Owner || Owner->IsHidden() || !Component.IsComponentTickEnabled()) return;
	int32 Emitters = 0, Degraded = 0, Particles = 0, Lights = 0;
	Component.AccumulateParticleAudit(Emitters, Degraded, Particles, Lights);
	bOutDrawable = Emitters > 0;
	// A replaced card counts as not drawn (degraded) for the client, though its light shows.
	bOutDrawing = Degraded < Emitters || Component.PersonalUsesFixtureLight();
}

void SetShare(UACEScriptComponent& Component, float Share)
{
	const bool bWake = Component.PersonalFlameShare <= 0.f && Share > 0.f;
	Component.bPersonalFarLight = true;
	Component.PersonalFlameShare = FMath::Clamp(Share, 0.f, 1.f);
	// An idle component ticks every tenth of a second: this one has a flame to bring in now.
	if (bWake && Component.GetComponentTickInterval() > 0.f) Component.SetComponentTickIntervalAndCooldown(0.f);
}

void Release(UACEScriptComponent& Component)
{
	Component.bPersonalFarLight = false;
	Component.PersonalFlameShare = 1.f;
}
}
