#include "Personal/PersonalRelease.h"
#include "ACEClientBuild.h"
#include "Misc/ConfigCacheIni.h"

namespace PersonalRelease
{
FString Channel()
{
	FString Saved;
	if (GConfig && GConfig->GetString(SettingsSection, ChannelKey, Saved, GGameUserSettingsIni))
	{
		return Saved == TEXT("test") ? TEXT("test") : TEXT("stable");
	}
	if (GConfig)
	{
		GConfig->SetString(SettingsSection, ChannelKey, DefaultChannel, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	return DefaultChannel;
}

FString ManifestURL()
{
	return FString::Printf(TEXT("https://raw.githubusercontent.com/gvbz/ACE/acpp-channel/%s.json"), *Channel());
}

FString InstallerFile(int32 Number)
{
	return FString::Printf(TEXT("ACpp-Setup-v%d.exe"), Number);
}

FString DownloadURL(int32 Number, const FString& File)
{
	return FString::Printf(TEXT("https://github.com/gvbz/ACE/releases/download/acpp-v%d/%s"), Number, *File);
}

bool IsAllowedDownload(const FString& Requested, const FString& Final)
{
	return Final == Requested || Final.StartsWith(TEXT("https://release-assets.githubusercontent.com/"));
}

FString NotesURL(int32 Number)
{
	return Number > 0 ? FString::Printf(TEXT("https://github.com/gvbz/ACE/releases/tag/acpp-v%d"), Number) : FString(TEXT("https://github.com/gvbz/ACE/releases"));
}

FString WindowTitle(const FString& ProductName)
{
	return ProductName == ACEClientBuild::DesktopProductName ? FString(TEXT("AC++")) : ProductName;
}
}
