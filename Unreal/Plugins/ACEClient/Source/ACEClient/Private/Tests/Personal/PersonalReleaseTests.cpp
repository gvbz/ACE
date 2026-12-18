#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ACEClientBuild.h"
#include "ACEUpdateSubsystem.h"
#include "Engine/GameInstance.h"
#include "Personal/PersonalRelease.h"

// The fork's releases: where the update check and the downloads go, the channel, and what is offered.
namespace PersonalReleaseTests
{
	/** A manifest as Personal-Release.ps1 writes it. */
	FString Manifest(int32 Number, const FString& File, const FString& Version)
	{
		return FString::Printf(TEXT("{\"version\":%d,\"windowsVersion\":\"%s\",\"updates\":{\"schema\":1,\"windows\":{\"file\":\"%s\",\"bytes\":3,\"sha256\":\"%s\"}}}"),
			Number, *Version, *File, *FString::ChrN(64, TEXT('a')));
	}

	FString Manifest(int32 Number)
	{
		return Manifest(Number, PersonalRelease::InstallerFile(Number), FString::Printf(TEXT("%s.%d"), ACEClientBuild::Version, Number));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalReleaseAddressesTest, "ACE.Personal.Release.Addresses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalReleaseAddressesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalRelease;
	const FString File = InstallerFile(7);
	TestEqual(TEXT("the installer's name"), File, FString(TEXT("ACpp-Setup-v7.exe")));
	const FString Asked = DownloadURL(7, File);
	TestEqual(TEXT("the download"), Asked, FString(TEXT("https://github.com/gvbz/ACE/releases/download/acpp-v7/ACpp-Setup-v7.exe")));
	TestEqual(TEXT("the notes of a build"), NotesURL(7), FString(TEXT("https://github.com/gvbz/ACE/releases/tag/acpp-v7")));
	TestEqual(TEXT("the list of releases"), NotesURL(0), FString(TEXT("https://github.com/gvbz/ACE/releases")));

	TestTrue(TEXT("the requested address itself"), IsAllowedDownload(Asked, Asked));
	TestTrue(TEXT("GitHub's store for release files"), IsAllowedDownload(Asked, TEXT("https://release-assets.githubusercontent.com/github-production-release-asset/1/2?sp=r")));
	TestFalse(TEXT("another host"), IsAllowedDownload(Asked, TEXT("https://other.invalid/ACpp-Setup-v7.exe")));
	TestFalse(TEXT("a host that only starts alike"), IsAllowedDownload(Asked, TEXT("https://release-assets.githubusercontent.com.other.invalid/a.exe")));
	TestFalse(TEXT("without https"), IsAllowedDownload(Asked, TEXT("http://release-assets.githubusercontent.com/a.exe")));
	TestFalse(TEXT("Thwargle's host"), IsAllowedDownload(Asked, TEXT("https://thwargle.com/downloads/ac/v186/AC-Unreal-Setup-v186.exe")));

	TestEqual(TEXT("the window's title on desktop"), WindowTitle(ACEClientBuild::DesktopProductName), FString(TEXT("AC++")));
	TestEqual(TEXT("the VR name stays"), WindowTitle(ACEClientBuild::VRProductName), FString(ACEClientBuild::VRProductName));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalReleaseChannelTest, "ACE.Personal.Release.Channel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalReleaseChannelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalRelease;
	// A settings file of the test's own, never the developer's.
	const FString PreviousIni = GGameUserSettingsIni;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalRelease.ini");
	FConfigFile Settings;
	Settings.NoSave = true;
	GConfig->SetFile(GGameUserSettingsIni, &Settings);
	GConfig->EmptySection(SettingsSection, GGameUserSettingsIni);
	ON_SCOPE_EXIT { GGameUserSettingsIni = PreviousIni; };

	TestEqual(TEXT("nothing saved: the build's default"), Channel(), FString(DefaultChannel));
	FString Saved;
	TestTrue(TEXT("and it is saved"), GConfig->GetString(SettingsSection, ChannelKey, Saved, GGameUserSettingsIni) && Saved == DefaultChannel);

	auto With = [](const TCHAR* Value)
	{
		GConfig->SetString(SettingsSection, ChannelKey, Value, GGameUserSettingsIni);
		return ManifestURL();
	};
	const FString Stable = TEXT("https://raw.githubusercontent.com/gvbz/ACE/acpp-channel/stable.json");
	TestEqual(TEXT("test"), With(TEXT("test")), FString(TEXT("https://raw.githubusercontent.com/gvbz/ACE/acpp-channel/test.json")));
	TestEqual(TEXT("stable"), With(TEXT("stable")), Stable);
	TestEqual(TEXT("a bad value is stable"), With(TEXT("../../other/main/x")), Stable);
	TestEqual(TEXT("an empty value is stable"), With(TEXT("")), Stable);
	TestTrue(TEXT("a saved value is left as it is"), GConfig->GetString(SettingsSection, ChannelKey, Saved, GGameUserSettingsIni) && Saved.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalReleaseOfferTest, "ACE.Personal.Release.Offer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalReleaseOfferTest::RunTest(const FString& Parameters)
{
	using namespace PersonalReleaseTests;
	constexpr int32 Build = PersonalRelease::Build;
	FACEUpdateRelease Parsed;
	FString Error;
	const FString Version = ACEClientBuild::Version;
	TestFalse(TEXT("Thwargle's installer is refused"),
		ACEUpdates::ParseManifest(Manifest(Build + 1, FString::Printf(TEXT("AC-Unreal-Setup-v%d.exe"), Build + 1), Version), false, Parsed, Error));
	TestFalse(TEXT("another build's installer is refused"),
		ACEUpdates::ParseManifest(Manifest(Build + 1, PersonalRelease::InstallerFile(Build + 2), Version), false, Parsed, Error));
	// His parser takes digits and dots only; the release script writes the version that way.
	TestFalse(TEXT("a version with a name in it is refused"),
		ACEUpdates::ParseManifest(Manifest(Build + 1, PersonalRelease::InstallerFile(Build + 1), FString::Printf(TEXT("AC++ %d (%s)"), Build + 1, *Version)), false, Parsed, Error));

	for (int32 Number = FMath::Max(1, Build - 1); Number <= Build + 1; ++Number)
	{
		UACEUpdateSubsystem* Updater = NewObject<UACEUpdateSubsystem>(NewObject<UGameInstance>());
		if (TestTrue(FString::Printf(TEXT("the manifest of build %d is read"), Number), ACEUpdates::ParseManifest(Manifest(Number), false, Updater->Release, Error)))
		{
			Updater->State = EACEUpdateState::Downloading;
			Updater->Cancel(); // back to Available only for a newer build
			TestEqual(FString::Printf(TEXT("build %d offered to build %d"), Number, Build), Updater->State == EACEUpdateState::Available, Number > Build);
		}
	}
	return true;
}
#endif
