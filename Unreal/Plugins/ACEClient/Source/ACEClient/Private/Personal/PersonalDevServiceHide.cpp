#include "Personal/PersonalDevServiceHide.h"
#include "Engine/GameInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Mods/ACEPluginSubsystem.h"

bool PersonalDevServiceHide::IsWanted(const TCHAR* CommandLine)
{
	return CommandLine && FParse::Param(CommandLine, TEXT("PersonalHideDevDashboard"));
}

bool UPersonalDevServiceHideSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !GIsEditor && !IsRunningDedicatedServer() && !IsRunningCommandlet()
		&& PersonalDevServiceHide::IsWanted(FCommandLine::Get()) && Super::ShouldCreateSubsystem(Outer);
}

void UPersonalDevServiceHideSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UACEPluginSubsystem>();
	// Saved as closed before the plugin windows are first opened, so the dashboard is not opened at all.
	if (UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>())
	{
		Plugins->SavePluginWindowVisibility(PersonalDevServiceHide::PluginId, false);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalDevServiceHide: the Development Dashboard window stays closed for this run"));
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPersonalDevServiceHideSubsystem::Tick), 0.5f);
}

void UPersonalDevServiceHideSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	Super::Deinitialize();
}

bool UPersonalDevServiceHideSubsystem::Tick(float)
{
	// Closed again if anything opens it during the run.
	UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>();
	if (Plugins && Plugins->IsPluginWindowOpen(PersonalDevServiceHide::PluginId))
	{
		Plugins->TogglePluginWindow(PersonalDevServiceHide::PluginId);
		UE_LOG(LogTemp, Display, TEXT("PersonalDevServiceHide: closed the Development Dashboard window"));
	}
	return true;
}
