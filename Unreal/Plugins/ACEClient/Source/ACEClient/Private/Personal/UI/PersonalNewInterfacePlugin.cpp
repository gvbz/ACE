// New interface, the plugin entry (PersonalNewInterfacePlugin.h).
#include "Personal/UI/PersonalNewInterfacePlugin.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "ACERuntimeOptions.h"
#include "Dom/JsonObject.h"
#include "Misc/ConfigCacheIni.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace PersonalNewInterfacePluginData
{
	struct FEntryState
	{
		TWeakObjectPtr<UACEPluginSubsystem> Plugins;
		bool bRegisterInTests = false;
		/** The entry had no saved choice: the old option's value, to be written once. */
		TOptional<bool> PendingSave;
	};

	FEntryState& EntryState()
	{
		static FEntryState S;
		return S;
	}

	/** The saved choice in the plugins' settings file ("enabled:", "disabled"), read from the file (the subsystem's copy is private). */
	bool ReadSavedIn(const FString& Directory, FString& Out)
	{
		FString Text;
		TSharedPtr<FJsonObject> Json;
		if (!FFileHelper::LoadFileToString(Text, *(Directory / TEXT("settings.json")), FFileHelper::EHashOptions::None, FILEREAD_Silent)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json)
		{
			return false;
		}
		return Json->TryGetStringField(PersonalNewInterfacePlugin::Id, Out);
	}

	TSharedPtr<FACEClientPlugin> FindEntry(const UACEPluginSubsystem& Plugins)
	{
		const TSharedPtr<FACEClientPlugin>* P = Plugins.Plugins.FindByPredicate([](const TSharedPtr<FACEClientPlugin>& E) { return E && E->Id == PersonalNewInterfacePlugin::Id; });
		return P ? *P : nullptr;
	}
}

namespace PersonalNewInterfacePlugin
{
void Register(UACEPluginSubsystem& Plugins)
{
	using namespace PersonalNewInterfacePluginData;
	FEntryState& S = EntryState();
	S.Plugins = &Plugins;
	if (GIsAutomationTesting && !S.bRegisterInTests)
	{
		return;
	}
	if (FindEntry(Plugins))
	{
		return;
	}
	TSharedRef<FACEClientPlugin> P = MakeShared<FACEClientPlugin>();
	P->Id = Id;
	P->Name = Name;
	P->Version = TEXT("1");
	P->Description = Description;
	P->Api = 1;
	// A folder of its own that is not an installed or catalog one (no Uninstall); staged with the client's own data.
	const TSharedPtr<IPlugin> Client = IPluginManager::Get().FindPlugin(TEXT("ACEClient"));
	P->Directory = Client ? Client->GetBaseDir() / TEXT("Data/Personal/UI/NewInterface") : FString();
	TSharedRef<FJsonObject> Presentation = MakeShared<FJsonObject>();
	Presentation->SetStringField(TEXT("controls"), TEXT("none"));
	Presentation->SetBoolField(TEXT("settings"), false);
	Presentation->SetBoolField(TEXT("status"), false);
	TSharedRef<FJsonObject> Manifest = MakeShared<FJsonObject>();
	Manifest->SetStringField(TEXT("id"), Id);
	Manifest->SetStringField(TEXT("name"), Name);
	Manifest->SetStringField(TEXT("version"), P->Version);
	Manifest->SetStringField(TEXT("description"), Description);
	Manifest->SetNumberField(TEXT("api"), 1);
	Manifest->SetArrayField(TEXT("permissions"), {});
	Manifest->SetObjectField(TEXT("presentation"), Presentation);
	P->Manifest = Manifest;
	P->Presentation = Presentation;
	P->Profile = MakeShared<FJsonObject>();
	P->Status = TEXT("No game actions");
	// Its saved choice, as Discover reads every entry's ("enabled:" with no permissions); with none yet, the old New Interface option.
	bool bSavedOn = false;
	if (SavedSwitchIn(Plugins.UserDirectory(), bSavedOn))
	{
		P->Enabled = bSavedOn;
		S.PendingSave.Reset();
	}
	else
	{
		P->Enabled = SavedOptionOrDefault();
		S.PendingSave = P->Enabled;
	}
	Plugins.Plugins.Add(P);
	UE_LOG(LogTemp, Log, TEXT("NewInterface: plugin entry '%s' registered (%s%s)"), Id, P->Enabled ? TEXT("on") : TEXT("off"),
		S.PendingSave.IsSet() ? TEXT(", from the old New Interface option") : TEXT(""));
}

void MigrateSaved(UACEPluginSubsystem& Plugins)
{
	using namespace PersonalNewInterfacePluginData;
	FEntryState& S = EntryState();
	if (!S.PendingSave.IsSet() || !FindEntry(Plugins))
	{
		return;
	}
	const bool bOn = S.PendingSave.GetValue();
	S.PendingSave.Reset();
	// Written as a saved choice (counted first by the enabled limit from now on).
	Plugins.SetEnabled(Id, bOn);
	const TSharedPtr<FACEClientPlugin> P = FindEntry(Plugins);
	UE_LOG(LogTemp, Log, TEXT("NewInterface: the New Interface choice (%s) moved into the plugins' settings file: the entry is %s"), bOn ? TEXT("on") : TEXT("off"),
		P && P->Enabled ? TEXT("on") : TEXT("off"));
}

bool IsEntryEnabled(bool& bOutEnabled)
{
	using namespace PersonalNewInterfacePluginData;
	const UACEPluginSubsystem* Plugins = EntryState().Plugins.Get();
	const TSharedPtr<FACEClientPlugin> P = Plugins ? FindEntry(*Plugins) : nullptr;
	if (!P)
	{
		return false;
	}
	bOutEnabled = P->Enabled;
	return true;
}

bool SavedOptionOrDefault()
{
	float Value = 0.f;
	if (GConfig && GConfig->GetFloat(TEXT("ACE.Presentation"), TEXT("PersonalNewInterface"), Value, GGameUserSettingsIni))
	{
		return ACERuntimeOptions::Get(TEXT("PersonalNewInterface")) > 0.5f;
	}
	// gvbz (2026-12-16): New Interface on for a profile with nothing saved for it.
	return PersonalUIDefaultLayout::IsEnabled();
}

bool SavedSwitchIn(const FString& Directory, bool& bOutOn)
{
	FString Saved;
	if (!PersonalNewInterfacePluginData::ReadSavedIn(Directory, Saved))
	{
		return false;
	}
	// As Register reads it.
	bOutOn = Saved == TEXT("enabled:");
	return true;
}

void SetRegisterInTestsForTests(bool bRegister)
{
	PersonalNewInterfacePluginData::EntryState().bRegisterInTests = bRegister;
	// A test's registration leaves no choice to be written.
	PersonalNewInterfacePluginData::EntryState().PendingSave.Reset();
}

FString Describe()
{
	bool bOn = false;
	return IsEntryEnabled(bOn) ? FString::Printf(TEXT("plugin entry %s"), bOn ? TEXT("on") : TEXT("off")) : FString(TEXT("no plugin entry"));
}
}
