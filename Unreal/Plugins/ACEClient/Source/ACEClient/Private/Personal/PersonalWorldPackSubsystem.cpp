#include "Personal/PersonalWorldPackSubsystem.h"
#include "Personal/PersonalDatKey.h"
#include "Personal/PersonalFarTerrainSubsystem.h"
#include "ACEDatSubsystem.h"
#include "Async/Async.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Tasks/Task.h"

bool UPersonalWorldPackSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return PLATFORM_DESKTOP && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UPersonalWorldPackSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Tests make many game instances; the pack's own test starts it itself.
	if (GIsAutomationTesting) return;
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPersonalWorldPackSubsystem::Tick), 1.f);
}

void UPersonalWorldPackSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(Ticker);
	Stop();
	Super::Deinitialize();
}

void UPersonalWorldPackSubsystem::Stop()
{
	if (Cancel) *Cancel = true;
	Cancel.Reset();
	Pack.Reset();
	StartedFor.Reset();
}

bool UPersonalWorldPackSubsystem::Tick(float DeltaTime)
{
	const UACEDatSubsystem* Dat = GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
	if (Dat && Dat->IsCellReady() && Dat->GetDatDirectory() != StartedFor) Start(Dat->GetDatDirectory(), PersonalDatKey::SavedFolder());
	return true;
}

void UPersonalWorldPackSubsystem::Start(const FString& DatDirectory, const FString& Folder)
{
	Stop();
	StartedFor = DatDirectory;
	Cancel = MakeShared<PersonalHorizon::FCancel, ESPMode::ThreadSafe>(false);
	PersonalWorldPack::FSource Source;
	Source.DatDirectory = DatDirectory;
	Source.Folder = Folder;
	Source.Artwork = ACELegionsSky::ActiveEnvironment();
	const UWorld* World = GetGameInstance()->GetWorld();
	if (const auto* Far = World ? World->GetSubsystem<UPersonalFarTerrainSubsystem>() : nullptr) Source.Bake = Far->GetBake();
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Weak = TWeakObjectPtr<UPersonalWorldPackSubsystem>(this), Source = MoveTemp(Source), Token = Cancel]()
	{
		PersonalWorldPack::FPackPtr Made = PersonalWorldPack::LoadOrBuild(Source, Token.Get());
		if (!Made) return;
		AsyncTask(ENamedThreads::GameThread, [Weak, Made, Token]()
		{
			UPersonalWorldPackSubsystem* Self = Weak.Get();
			if (!Self || Self->Cancel != Token) return;
			Self->Pack = Made;
			Self->OnReady.Broadcast();
		});
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}
