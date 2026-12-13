#include "Personal/PersonalTestRunSubsystem.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACELoginSettings.h"
#include "ACELoginWidget.h"
#include "ACESession.h"
#include "ACEUpdateSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

namespace PersonalTestRunConsole
{
	UPersonalTestRunSubsystem* Find(UWorld* World)
	{
		const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UPersonalTestRunSubsystem>() : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs Screenshot(TEXT("personal.Screenshot"),
		TEXT("personal.Screenshot <name>: the client's screenshot, with the interface, to Saved/Screenshots/<name>.png. Packaged client and -game only."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			UPersonalTestRunSubsystem* TestRun = Find(World);
			if (!TestRun)
			{
				UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: personal.Screenshot works only in the packaged client or with -game"));
				return;
			}
			TestRun->RequestScreenshot(FString::Join(Args, TEXT(" ")));
		}));

	FAutoConsoleCommandWithWorld Quit(TEXT("personal.Quit"),
		TEXT("Leaves the world (as the logout command does), then closes the client normally. Packaged client and -game only."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			UPersonalTestRunSubsystem* TestRun = Find(World);
			if (!TestRun)
			{
				UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: personal.Quit works only in the packaged client or with -game"));
				return;
			}
			TestRun->RequestQuit();
		}));

	// 2026-11-30: a logout to character selection alone (personal.Quit from there closes the client at once).
	FAutoConsoleCommandWithWorld EnterWorld(TEXT("personal.EnterWorld"),
		TEXT("At character selection after personal.Logout: enters the world with the run's character again. Packaged client and -game only."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (UPersonalTestRunSubsystem* Run = Find(World))
			{
				Run->EnterAgain();
				UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: entering the world again when at character selection"));
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: personal.EnterWorld: not the packaged client"));
			}
		}));

	FAutoConsoleCommandWithWorld Logout(TEXT("personal.Logout"),
		TEXT("Leaves the world to character selection (as the logout command does); the client stays open. Packaged client and -game only."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
			UACEClientSubsystem* Client = GI ? GI->GetSubsystem<UACEClientSubsystem>() : nullptr;
			if (!Find(World) || !Client || Client->GetSessionState() != EACESessionState::InWorld)
			{
				UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: personal.Logout: not in the world, or not the packaged client"));
				return;
			}
			Client->Logout();
			UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: logout requested (to character selection)"));
		}));
}

namespace
{
	/** Wait this long with the launcher ready, at character selection, or in the world before the next step. */
	constexpr double LauncherSettleSeconds = 1.0;
	constexpr double CharacterSelectSettleSeconds = 2.0;
	constexpr double InWorldSettleSeconds = 5.0;
	/** Time limits: the launcher to appear, the login to leave the launcher, the logout before closing anyway. */
	constexpr double LauncherLimitSeconds = 120.0;
	constexpr double LoginStartLimitSeconds = 10.0;
	constexpr double LogoutLimitSeconds = 40.0;
}

bool UPersonalTestRunSubsystem::IsAvailable()
{
	return !GIsEditor && !IsRunningDedicatedServer() && !IsRunningCommandlet();
}

bool UPersonalTestRunSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return IsAvailable() && Super::ShouldCreateSubsystem(Outer);
}

void UPersonalTestRunSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UACEClientSubsystem>();
	StartedAt = FPlatformTime::Seconds();

	FString Login;
	if (PersonalTestRun::GetLoginArgument(FCommandLine::Get(), Login))
	{
		FString Error;
		bLoginWanted = PersonalTestRun::PrepareLogin(Login, ACELoginSettings::GetPath(), LoginTarget, Error);
	}
	if (PersonalTestRun::GetCharacterArgument(FCommandLine::Get(), CharacterName))
	{
		CharacterName.TrimStartAndEndInline();
		UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: will enter the world with '%s'"), *CharacterName);
	}
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPersonalTestRunSubsystem::Tick));
}

void UPersonalTestRunSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	FScreenshotRequest::OnScreenshotRequestProcessed().Remove(ScreenshotHandle);
	Super::Deinitialize();
}

bool UPersonalTestRunSubsystem::Tick(float)
{
	const double Now = FPlatformTime::Seconds();
	TickLogin(Now);
	TickCharacter(Now);
	TickInWorld(Now);
	TickQuit(Now);
	return true;
}

UACELoginWidget* UPersonalTestRunSubsystem::FindLauncher() const
{
	const UGameInstance* GI = GetGameInstance();
	for (TObjectIterator<UACELoginWidget> It; It; ++It)
	{
		UACELoginWidget* Widget = *It;
		if (IsValid(Widget) && Widget->GetGameInstance() == GI && Widget->IsDefaultLayoutBuilt() && Widget->IsInViewport() && Widget->IsVisible())
		{
			return Widget;
		}
	}
	return nullptr;
}

void UPersonalTestRunSubsystem::TickLogin(double Now)
{
	UACEClientSubsystem* Client = GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
	const EACESessionState State = Client ? Client->GetSessionState() : EACESessionState::Disconnected;
	if (bLoginWanted && !bLoginStarted)
	{
		const UACEUpdateSubsystem* Updater = GetGameInstance()->GetSubsystem<UACEUpdateSubsystem>();
		UACELoginWidget* Launcher = FindLauncher();
		const bool bReady = Launcher && Client && State == EACESessionState::Disconnected && !(Updater && Updater->IsBusy());
		LauncherReadySince = bReady ? (LauncherReadySince > 0 ? LauncherReadySince : Now) : 0;
		if (bReady && Now - LauncherReadySince >= LauncherSettleSeconds)
		{
			// The launcher's own path: select the saved server and account, then its Log in button.
			// It logs in with the password it holds; only the entries' ids pass through here.
			Launcher->RunAction(TEXT("selectserver"), LoginTarget.ServerId);
			Launcher->RunAction(TEXT("selectaccount"), LoginTarget.AccountId);
			Launcher->RunAction(TEXT("launch"));
			bLoginStarted = bLoginWatched = true;
			LoginStartedAt = Now;
			UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: login started (server '%s', account '%s')"), *LoginTarget.ServerName, *LoginTarget.AccountName);
		}
		else if (Now - StartedAt > LauncherLimitSeconds)
		{
			bLoginWanted = false;
			UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: login not started: the launcher was not ready within %.0f s"), LauncherLimitSeconds);
		}
		return;
	}
	if (bLoginWatched)
	{
		if (State == EACESessionState::Failed)
		{
			const TSharedPtr<FACESession> Session = Client->GetSession();
			UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: login failed: %s"),
				Session && !Session->GetConnectionError().IsEmpty() ? *Session->GetConnectionError() : TEXT("see the lines above"));
			bLoginWatched = false;
		}
		else if (State == EACESessionState::CharacterSelect || State == EACESessionState::EnteringWorld || State == EACESessionState::InWorld)
		{
			UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: logged in, at character selection"));
			bLoginWatched = false;
		}
		else if (State == EACESessionState::Disconnected && Now - LoginStartedAt > LoginStartLimitSeconds)
		{
			UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: login failed: the launcher did not connect (its status line says why)"));
			bLoginWatched = false;
		}
	}
}

void UPersonalTestRunSubsystem::TickCharacter(double Now)
{
	if (CharacterName.IsEmpty() || bCharacterDone)
	{
		return;
	}
	UACEClientSubsystem* Client = GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	const bool bAtSelection = Session && Session->GetState() == EACESessionState::CharacterSelect && Session->GetCharacters().Num() > 0;
	CharacterSelectSince = bAtSelection ? (CharacterSelectSince > 0 ? CharacterSelectSince : Now) : 0;
	if (!bAtSelection || Now - CharacterSelectSince < CharacterSelectSettleSeconds)
	{
		return;
	}
	bCharacterDone = true;
	int32 CharacterId = 0;
	FString Error;
	if (!PersonalTestRun::FindCharacter(Session->GetCharacters(), CharacterName, CharacterId, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: not entering the world: %s"), *Error);
		return;
	}
	if (Client->EnterWorld(CharacterId))
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: entering the world with '%s'"), *CharacterName);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: not entering the world: the session refused '%s'"), *CharacterName);
	}
}

void UPersonalTestRunSubsystem::TickInWorld(double Now)
{
	if (!bLoginWanted && CharacterName.IsEmpty())
	{
		return;
	}
	const UACEClientSubsystem* Client = GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	const UACEDatSubsystem* Dat = GetGameInstance()->GetSubsystem<UACEDatSubsystem>();
	const bool bInWorld = Session && Session->GetState() == EACESessionState::InWorld;
	if (!bInWorld)
	{
		SettledSince = 0;
		bInWorldLogged = false;
		return;
	}
	// Settled: in the world, out of portal space, with the player object and its cell, for a few seconds in a row.
	const bool bSettled = Client->GetUIElementManager() && !(Dat && Dat->IsInPortalSpace())
		&& Session->GetPlayerPosition().CellId != 0 && !Session->GetPlayerName().IsEmpty();
	SettledSince = bSettled ? (SettledSince > 0 ? SettledSince : Now) : 0;
	if (bSettled && !bInWorldLogged && Now - SettledSince >= InWorldSettleSeconds)
	{
		bInWorldLogged = true;
		UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: in world %s at %s"), *Session->GetPlayerName(),
			*PersonalTestRun::FormatPosition(uint32(Session->GetPlayerPosition().CellId)));
	}
}

bool UPersonalTestRunSubsystem::RequestScreenshot(const FString& Name)
{
	FString CheckedName, Error;
	if (!PersonalTestRun::CheckScreenshotName(Name, CheckedName, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: no screenshot: %s"), *Error);
		return false;
	}
	if (!PendingScreenshot.IsEmpty() || FScreenshotRequest::IsScreenshotRequested())
	{
		UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: no screenshot: another screenshot is being saved"));
		return false;
	}
	if (!GEngine || !GEngine->GameViewport || !GEngine->GameViewport->Viewport)
	{
		UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: no screenshot: the game view is not available"));
		return false;
	}
	const FString Path = PersonalTestRun::ScreenshotPath(CheckedName);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	IFileManager::Get().Delete(*Path, false, true, true);
	// As the client's own screenshot (RequestGameplayScreenshot): with the game interface, but under the given name.
	FScreenshotRequest::RequestScreenshot(Path, true, false, false, FIntRect(), true);
	PendingScreenshot = Path;
	ScreenshotHandle = FScreenshotRequest::OnScreenshotRequestProcessed().AddUObject(this, &UPersonalTestRunSubsystem::FinishScreenshot);
	return true;
}

void UPersonalTestRunSubsystem::FinishScreenshot()
{
	FScreenshotRequest::OnScreenshotRequestProcessed().Remove(ScreenshotHandle);
	ScreenshotHandle.Reset();
	FString Path = MoveTemp(PendingScreenshot);
	PendingScreenshot.Reset();
	if (Path.IsEmpty())
	{
		return;
	}
	FPaths::MakePlatformFilename(Path);
	if (IFileManager::Get().FileSize(*Path) > 0)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: screenshot %s"), *Path);
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: screenshot not saved: %s"), *Path);
	}
}

void UPersonalTestRunSubsystem::RequestQuit()
{
	if (bQuitRequested)
	{
		return;
	}
	bQuitRequested = true;
	QuitRequestedAt = FPlatformTime::Seconds();
	UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: quit requested"));
}

void UPersonalTestRunSubsystem::TickQuit(double Now)
{
	if (!bQuitRequested)
	{
		return;
	}
	UACEClientSubsystem* Client = GetGameInstance()->GetSubsystem<UACEClientSubsystem>();
	const EACESessionState State = Client ? Client->GetSessionState() : EACESessionState::Disconnected;
	const bool bInWorld = State == EACESessionState::InWorld || State == EACESessionState::EnteringWorld;
	if (bInWorld && Now - QuitRequestedAt < LogoutLimitSeconds)
	{
		if (!bLogoutSent)
		{
			bLogoutSent = true;
			Client->Logout();
			UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: leaving the world"));
		}
		return;
	}
	if (bInWorld)
	{
		UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: still in the world after %.0f s; closing anyway"), LogoutLimitSeconds);
	}
	else if (bLogoutSent)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: left the world"));
	}
	bQuitRequested = false;
	UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: closing the client"));
	UWorld* World = GetGameInstance()->GetWorld();
	UKismetSystemLibrary::QuitGame(World, GetGameInstance()->GetFirstLocalPlayerController(), EQuitPreference::Quit, false);
}
