#include "Personal/UI/PersonalUISettingsSave.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"

namespace PersonalUISettingsSave
{
namespace
{
	struct FSaveState
	{
		int32 Depth = 0;
		/** The file's own NoSave before the first hold (a test's file is never written). */
		bool bWasNoSave = false;
		bool bPending = false;
		double Due = 0.0;
		int32 Writes = 0;
		TFunction<double()> Clock;
		bool bQuitHook = false;
		bool bInWorld = false;
	};

	FSaveState& SaveState()
	{
		static FSaveState S;
		return S;
	}

	double Now()
	{
		return SaveState().Clock ? SaveState().Clock() : FPlatformTime::Seconds();
	}

	FConfigFile* SettingsFile()
	{
		if (!GConfig || GGameUserSettingsIni.IsEmpty())
		{
			return nullptr;
		}
		// As FConfigCacheIni::Flush finds the file it writes.
		FConfigBranch* Branch = GConfig->FindBranch(FName(*GGameUserSettingsIni), GGameUserSettingsIni);
		return Branch ? &Branch->InMemoryFile : nullptr;
	}

	void HookQuit()
	{
		FSaveState& S = SaveState();
		if (!S.bQuitHook)
		{
			S.bQuitHook = true;
			FCoreDelegates::OnPreExit.AddStatic(&SaveAtQuit);
		}
	}
}

FHold::FHold(const TCHAR* What)
{
	FSaveState& S = SaveState();
	if (S.Depth++ == 0)
	{
		HookQuit();
		if (FConfigFile* File = SettingsFile())
		{
			S.bWasNoSave = File->NoSave;
			File->NoSave = true;
		}
	}
}

FHold::~FHold()
{
	FSaveState& S = SaveState();
	if (--S.Depth == 0)
	{
		if (FConfigFile* File = SettingsFile())
		{
			File->NoSave = S.bWasNoSave;
		}
		// The file is written once, a second after the last change.
		S.bPending = true;
		S.Due = Now() + DelaySeconds;
	}
}

void Tick()
{
	const FSaveState& S = SaveState();
	if (S.bPending && S.Depth == 0 && Now() >= S.Due)
	{
		SaveNow(TEXT("a second after the last change"));
	}
}

void SaveNow(const TCHAR* Why)
{
	FSaveState& S = SaveState();
	if (!S.bPending || S.Depth > 0)
	{
		return;
	}
	S.bPending = false;
	++S.Writes;
	if (GConfig && !GGameUserSettingsIni.IsEmpty())
	{
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings saved (%s)"), Why);
}

bool IsPending()
{
	return SaveState().bPending;
}

void NoteWorld(bool bInWorld)
{
	FSaveState& S = SaveState();
	if (S.bInWorld && !bInWorld)
	{
		SaveNow(TEXT("logout"));
	}
	S.bInWorld = bInWorld;
}

void SaveAtQuit()
{
	SaveNow(TEXT("quit"));
}

bool IsQuitHooked()
{
	return SaveState().bQuitHook;
}

int32 Writes()
{
	return SaveState().Writes;
}

void SetClockForTests(TFunction<double()> Clock)
{
	SaveState().Clock = MoveTemp(Clock);
}

void ResetForTests()
{
	FSaveState& S = SaveState();
	S.bPending = false;
	S.Due = 0.0;
	S.Writes = 0;
}
}
