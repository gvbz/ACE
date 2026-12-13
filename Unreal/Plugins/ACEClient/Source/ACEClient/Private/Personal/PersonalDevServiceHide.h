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

	/** Range shading fixes (2026-12-13): the hide acts only at the start of a run, and never on a window the user opens. */
	/** The start: from the client's start until this long after the character first enters the world. */
	inline constexpr double StartSeconds = 15.0;
	/** A window found open this soon after a key or mouse button press was opened by the user (the plugin bar, its key, the Plugin Manager). */
	inline constexpr double UserSeconds = 1.0;

	enum class EStep : uint8
	{
		/** Nothing to do now. */
		Watch,
		/** Opened by itself at the start: closed. */
		Close,
		/** The start is over, or the user opened it: the hide ends for this run. */
		Stop,
	};

	struct FWatch
	{
		/** When the character first entered the world (-1: not yet). */
		double InWorldAt = -1.0;
	};

	/** One look at the window: open or not, in the world or not, the time, and the last key or mouse button press (-1: none). */
	EStep Decide(bool bOpen, bool bInWorld, double Now, double LastPress, FWatch& Watch);
}

class FPersonalDevServiceHideInput;

/**
 * -PersonalHideDevDashboard, for test runs: the Development Dashboard window does not open by itself at the start of the run,
 * so it is not in the screenshots. The plugin stays enabled; its saved visibility becomes closed. Opened by the user (the plugin bar,
 * its key, the Plugin Manager), it stays open. Only outside the editor (packaged client, or the editor with -game), and only with the argument.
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

	void Stop();

	FTSTicker::FDelegateHandle Ticker;
	PersonalDevServiceHide::FWatch Watch;
	TSharedPtr<FPersonalDevServiceHideInput> Input;
};
