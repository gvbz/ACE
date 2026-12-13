#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Personal/PersonalTestRun.h"
#include "PersonalTestRunSubsystem.generated.h"

class UACELoginWidget;

/**
 * Test runs (PersonalTestRun.h) with the live client: the login and character arguments, the "in world" line,
 * personal.Screenshot and personal.Quit. Only outside the editor (packaged client, or the editor with -game).
 * Without -PersonalLogin or -PersonalCharacter it does nothing at the login screen and in the world.
 * Each step is tried once; an error goes to the log and the client stays where it is.
 */
UCLASS()
class UPersonalTestRunSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	/** Automation build 4 (2026-12-07): enter the world with the run's character again, at character selection after personal.Logout. */
	void EnterAgain() { bCharacterDone = false; CharacterSelectSince = 0; }
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** True in the packaged client and the editor's -game mode. */
	static bool IsAvailable();

	/** personal.Screenshot: false (and an error line) when the name is not allowed or a screenshot is pending. */
	bool RequestScreenshot(const FString& Name);
	/** personal.Quit: leave the world, then close the client. */
	void RequestQuit();

private:
	bool Tick(float DeltaTime);
	UACELoginWidget* FindLauncher() const;
	void TickLogin(double Now);
	void TickCharacter(double Now);
	void TickInWorld(double Now);
	void TickQuit(double Now);
	void FinishScreenshot();

	FTSTicker::FDelegateHandle Ticker;

	// Login
	bool bLoginWanted = false;
	bool bLoginStarted = false;
	bool bLoginWatched = false;
	PersonalTestRun::FLoginTarget LoginTarget;
	double LauncherReadySince = 0;
	double LoginStartedAt = 0;
	double StartedAt = 0;

	// Character
	FString CharacterName;
	bool bCharacterDone = false;
	double CharacterSelectSince = 0;

	// In world
	double SettledSince = 0;
	bool bInWorldLogged = false;

	// Screenshot
	FString PendingScreenshot;
	FDelegateHandle ScreenshotHandle;

	// Quit
	bool bQuitRequested = false;
	bool bLogoutSent = false;
	double QuitRequestedAt = 0;
};
