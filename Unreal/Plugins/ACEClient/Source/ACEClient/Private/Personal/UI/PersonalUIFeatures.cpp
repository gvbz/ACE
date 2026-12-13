// New interface, Autopack: the switches of whole features (PersonalUIFeatures.h).
#include "Personal/UI/PersonalUIFeatures.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Personal/UI/PersonalUIAutopackWindow.h"
#include "Personal/UI/PersonalUIGlobalInventoryWindow.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"

namespace PersonalUIFeaturesData
{
	using namespace PersonalUIFeatures;
	const TCHAR* const SettingsSection = TEXT("Personal.UI");
	const TCHAR* const Keys[NumFeatures] = {TEXT("EnableAutopack"), TEXT("EnableGlobalInventory"), TEXT("EnableFindTarget")};

	struct FSwitches
	{
		bool bOn[NumFeatures] = {true, true, true};
		bool bLoaded = false;
		bool bMemoryOnly = false;
		FString LoadedFrom;
		int32 Serial = 0;
	};

	FSwitches& Switches()
	{
		static FSwitches S;
		// Read once, and again when the settings file is another one (tests put their own in place of the player's).
		if (!S.bLoaded || (!S.bMemoryOnly && S.LoadedFrom != GGameUserSettingsIni))
		{
			S.bLoaded = true;
			S.LoadedFrom = GGameUserSettingsIni;
			for (int32 I = 0; I < NumFeatures; ++I)
			{
				S.bOn[I] = true;
				if (GConfig && !S.bMemoryOnly)
				{
					GConfig->GetBool(SettingsSection, Keys[I], S.bOn[I], GGameUserSettingsIni);
				}
			}
		}
		return S;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Features %s"), *Text);
	}
}

namespace PersonalUIFeatures
{
using namespace PersonalUIFeaturesData;

const TCHAR* OptionLabel(EFeature Feature)
{
	static const TCHAR* const Labels[NumFeatures] = {TEXT("Enable Autopack"), TEXT("Enable Global Inventory"), TEXT("Enable Find Target")};
	return Labels[FMath::Clamp(int32(Feature), 0, NumFeatures - 1)];
}

bool IsOn(EFeature Feature)
{
	return Switches().bOn[FMath::Clamp(int32(Feature), 0, NumFeatures - 1)];
}

void SetOn(EFeature Feature, bool bOn, const TCHAR* Why)
{
	FSwitches& S = Switches();
	const int32 I = FMath::Clamp(int32(Feature), 0, NumFeatures - 1);
	if (S.bOn[I] == bOn)
	{
		return;
	}
	S.bOn[I] = bOn;
	++S.Serial;
	if (GConfig && !S.bMemoryOnly)
	{
		GConfig->SetBool(SettingsSection, Keys[I], bOn, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	Log(FString::Printf(TEXT("%s %s (%s)"), OptionLabel(Feature), bOn ? TEXT("on") : TEXT("off"), Why ? Why : TEXT("")));
	switch (Feature)
	{
	case EFeature::Autopack:
		// Off: the window closes and a run in progress ends as by Escape. On: the window stays closed until it is opened.
		PersonalUIAutopackWindow::NoteSwitched(bOn);
		break;
	case EFeature::FindTarget:
		// Off: the window closes; the detection, the alerts and the marks stop (PersonalUIFindTarget::Tick). On: as after a login.
		if (!bOn)
		{
			PersonalUIFindTargetWindow::Close(TEXT("Enable Find Target off"));
		}
		PersonalUIFindTarget::NoteSwitched(bOn);
		break;
	case EFeature::GlobalInventory:
		// Plan 42: the item database follows it in its tick (PersonalUIItemDb::Tick: off, it stops; on, it starts as after a login).
		// Plan 43: off closes the Global Inventory window.
		PersonalUIGlobalInventoryWindow::NoteSwitched(bOn);
		break;
	}
	PersonalUIInterfaceLook::BumpOptionsRevision();
}

int32 Serial()
{
	return Switches().Serial;
}

bool IsGlobalInventoryAvailable()
{
	// Plan 43: the gem opens the window while the option is on; off, it is drawn not available (standards 3.8).
	return IsOn(EFeature::GlobalInventory);
}

void ResetForTests(bool bMemoryOnly)
{
	FSwitches& S = Switches();
	S.bMemoryOnly = bMemoryOnly;
	S.bLoaded = false;
	++S.Serial;
	Switches();
}

FString Describe()
{
	TArray<FString> Parts;
	for (int32 I = 0; I < NumFeatures; ++I)
	{
		Parts.Add(FString::Printf(TEXT("%s %s"), OptionLabel(EFeature(I)), IsOn(EFeature(I)) ? TEXT("on") : TEXT("off")));
	}
	return FString::Join(Parts, TEXT(", "));
}
}

namespace PersonalUIFeaturesConsole
{
	using namespace PersonalUIFeatures;

	FAutoConsoleCommand Command(TEXT("personal.UI.Features"),
		TEXT("New interface, the Enable options of Settings, Config: autopack|globalinventory|findtarget <0|1>; describe."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("describe"));
			const bool bOn = Args.Num() > 1 && FCString::Atoi(*Args[1]) != 0;
			if (Verb == TEXT("autopack")) SetOn(EFeature::Autopack, bOn, TEXT("console"));
			else if (Verb == TEXT("globalinventory")) SetOn(EFeature::GlobalInventory, bOn, TEXT("console"));
			else if (Verb == TEXT("findtarget")) SetOn(EFeature::FindTarget, bOn, TEXT("console"));
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: Features (console) %s"), *Describe());
		}));
}
