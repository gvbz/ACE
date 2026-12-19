#include "Personal/PersonalTerrainGround.h"
#include "Async/Async.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Personal/PersonalTerrainShadow.h"
#include "Tasks/Task.h"

bool UPersonalTerrainGroundSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return PLATFORM_DESKTOP && World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UPersonalTerrainGroundSubsystem::Deinitialize()
{
	Pack.Reset();
	Super::Deinitialize();
}

bool UPersonalTerrainGroundSubsystem::Ask(const PersonalWorldPack::FPackPtr& Wanted)
{
	if (!Wanted) return false;
	if (Wanted != Pack)
	{
		Pack = Wanted;
		bReady = false;
		Start();
	}
	return bReady;
}

void UPersonalTerrainGroundSubsystem::Start()
{
	using FBytes = TSharedRef<TArray<uint8>, ESPMode::ThreadSafe>;
	if (!Ground) Ground = PersonalTerrainShadow::MakeTexture(PersonalHorizon::Dim, PersonalHorizon::Dim, PF_G8);
	if (!Heights) Heights = PersonalTerrainShadow::MakeTexture(256, 1, PF_R32_FLOAT);
	if (!Ground || !Heights)
	{
		UE_LOG(LogTemp, Warning, TEXT("PersonalTerrainGround: a texture cannot be made; no terrain shadow and no sky visibility"));
		return;
	}
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Weak = TWeakObjectPtr<UPersonalTerrainGroundSubsystem>(this), Source = Pack]()
	{
		const FBytes GroundPixels = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>(), HeightPixels = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>();
		const bool bRead = Source->Read(EPersonalWorldLayer::Ground, 0, *GroundPixels) && GroundPixels->Num() == PersonalHorizon::PlaneBytes
			&& Source->Read(EPersonalWorldLayer::Heights, 2, *HeightPixels) && HeightPixels->Num() == 256 * sizeof(float);
		AsyncTask(ENamedThreads::GameThread, [=]()
		{
			UPersonalTerrainGroundSubsystem* Self = Weak.Get();
			if (!Self || Self->Pack != Source) return;
			if (!bRead)
			{
				UE_LOG(LogTemp, Warning, TEXT("PersonalTerrainGround: the world pack has no ground; no terrain shadow and no sky visibility"));
				return;
			}
			PersonalTerrainShadow::Upload(*Self->Ground, GroundPixels);
			PersonalTerrainShadow::Upload(*Self->Heights, HeightPixels);
			Self->bReady = true;
			UE_LOG(LogTemp, Log, TEXT("PersonalTerrainGround: ready"));
		});
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}
