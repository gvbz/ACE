#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Personal/PersonalWorldPack.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PersonalWorldPackSubsystem.generated.h"

/**
 * Holds the world pack of the DAT files the client plays with. It starts when the client has opened its cell DAT (at
 * world entry): from its file, or built once in the background. It does not depend on Far Terrain or the artwork.
 */
UCLASS()
class UPersonalWorldPackSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	bool IsReady() const { return Pack.IsValid(); }
	/** Null until it is ready. A reader may keep it and read it on a worker. */
	PersonalWorldPack::FPackPtr GetPack() const { return Pack; }
	/** On the game thread, each time a pack is ready. Check IsReady first: it may be there already. */
	FSimpleMulticastDelegate OnReady;

private:
	friend class FPersonalWorldPackFileTest;
	friend class FPersonalSkyVisibilityPassTest;
	bool Tick(float DeltaTime);
	void Start(const FString& DatDirectory, const FString& Folder);
	void Stop();

	PersonalWorldPack::FPackPtr Pack;
	/** The folder the pack is for. A failed pack is not tried again for the same one. */
	FString StartedFor;
	TSharedPtr<PersonalHorizon::FCancel, ESPMode::ThreadSafe> Cancel;
	FTSTicker::FDelegateHandle Ticker;
};
