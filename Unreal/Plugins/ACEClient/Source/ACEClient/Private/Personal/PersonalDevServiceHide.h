#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PersonalDevServiceHide.generated.h"

namespace PersonalDevServiceHide
{
	/** The Development Dashboard plugin. */
	constexpr const TCHAR* PluginId = TEXT("devdash");

	/** True when the command line has -PersonalHideDevDashboard. */
	bool IsWanted(const TCHAR* CommandLine);
}

/**
 * -PersonalHideDevDashboard, for test runs: the Development Dashboard window stays closed for the run,
 * so it is not in the screenshots. The plugin stays enabled; its saved visibility becomes closed.
 * Only outside the editor (packaged client, or the editor with -game), and only with the argument.
 */
UCLASS()
class UPersonalDevServiceHideSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	bool Tick(float DeltaTime);

	FTSTicker::FDelegateHandle Ticker;
};
