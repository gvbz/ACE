#include "Personal/PersonalDevServiceHide.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Mods/ACEPluginSubsystem.h"

bool PersonalDevServiceHide::IsWanted(const TCHAR* CommandLine)
{
	return CommandLine && FParse::Param(CommandLine, TEXT("PersonalHideDevDashboard"));
}

PersonalDevServiceHide::EStep PersonalDevServiceHide::Decide(bool bOpen, bool bInWorld, double Now, double LastPress, FWatch& Watch)
{
	if (bInWorld && Watch.InWorldAt < 0.0)
	{
		Watch.InWorldAt = Now;
	}
	if (Watch.InWorldAt >= 0.0 && Now - Watch.InWorldAt > StartSeconds)
	{
		return EStep::Stop;
	}
	if (!bOpen)
	{
		return EStep::Watch;
	}
	// Open: by the user when a key or mouse button was pressed just before; otherwise by itself.
	return LastPress >= 0.0 && Now - LastPress <= UserSeconds ? EStep::Stop : EStep::Close;
}

/** Notes the time of every key and mouse button press (only notes: nothing is eaten). */
class FPersonalDevServiceHideInput final : public IInputProcessor
{
public:
	double LastPress = -1.0;
	virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent&) override
	{
		LastPress = FPlatformTime::Seconds();
		return false;
	}
	virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent&) override
	{
		LastPress = FPlatformTime::Seconds();
		return false;
	}
	virtual const TCHAR* GetDebugName() const override { return TEXT("PersonalDevServiceHideInput"); }
};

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
	UE_LOG(LogTemp, Display, TEXT("PersonalDevServiceHide: the Development Dashboard window does not open by itself at the start of this run"));
	if (FSlateApplication::IsInitialized())
	{
		Input = MakeShared<FPersonalDevServiceHideInput>();
		FSlateApplication::Get().RegisterInputPreProcessor(Input);
	}
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPersonalDevServiceHideSubsystem::Tick), 0.1f);
}

void UPersonalDevServiceHideSubsystem::Deinitialize()
{
	Stop();
	Super::Deinitialize();
}

void UPersonalDevServiceHideSubsystem::Stop()
{
	if (Ticker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
		Ticker.Reset();
	}
	if (Input.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Input);
	}
	Input.Reset();
}

bool UPersonalDevServiceHideSubsystem::Tick(float)
{
	// Only the start of the run: a window that opens by itself is closed; one the user opens stays open and ends the hide.
	using namespace PersonalDevServiceHide;
	UACEPluginSubsystem* Plugins = GetGameInstance()->GetSubsystem<UACEPluginSubsystem>();
	const UACEClientSubsystem* Client = GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	const bool bInWorld = Session && Session->GetState() == EACESessionState::InWorld;
	const bool bOpen = Plugins && Plugins->IsPluginWindowOpen(PluginId);
	switch (Decide(bOpen, bInWorld, FPlatformTime::Seconds(), Input.IsValid() ? Input->LastPress : -1.0, Watch))
	{
	case EStep::Close:
		Plugins->TogglePluginWindow(PluginId);
		UE_LOG(LogTemp, Display, TEXT("PersonalDevServiceHide: closed the Development Dashboard window (it opened by itself at the start)"));
		return true;
	case EStep::Stop:
		UE_LOG(LogTemp, Display, TEXT("PersonalDevServiceHide: %s; the hide ends for this run"),
			bOpen ? TEXT("the Development Dashboard window was opened by the user and stays open") : TEXT("the start of the run is over"));
		Ticker.Reset();
		if (Input.IsValid() && FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(Input);
		}
		Input.Reset();
		return false;
	default:
		return true;
	}
}
