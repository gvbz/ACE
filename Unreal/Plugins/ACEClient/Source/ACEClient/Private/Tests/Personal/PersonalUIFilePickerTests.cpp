// Long check fixes (plan 46, after section 74): Find Target's Choose Sound... and the item database's Import VGI Database... open their
// file pickers off the game thread. A stand-in dialog on the picker's own thread waits until the test lets it close; meanwhile the game
// thread keeps ticking (frames counted), the picker counts as open and a second one is refused; when it closes (no file), the answer
// comes back on the game thread and the button is available again.
#include "Misc/AutomationTest.h"
#include "HAL/PlatformProcess.h"
#include "Personal/UI/PersonalUIFilePicker.h"
#include "Personal/UI/PersonalUIFindTargetAlerts.h"
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include <atomic>

#if WITH_DEV_AUTOMATION_TESTS

namespace PersonalUIFilePickerTests
{
	/** The frames the game thread must tick while the picker is open. */
	constexpr uint64 Frames = 30;

	struct FRun
	{
		std::atomic<bool> bRelease{false};
		std::atomic<bool> bShown{false};
		std::atomic<uint32> DialogThread{0};
		uint32 GameThread = 0;
		uint64 FrameAtOpen = 0;
		double OpenedAt = 0.0;
		FString Title;
	};

	/** The stand-in dialog: on the picker's thread, open until released (at most 20 s), then closed without a file. */
	void StandIn(const TSharedRef<FRun>& Run)
	{
		PersonalUIFilePicker::SetDialogForTests([Run](const PersonalUIFilePicker::FOptions& Options, FString& OutPath)
		{
			Run->DialogThread = FPlatformTLS::GetCurrentThreadId();
			Run->bShown = true;
			const double Until = FPlatformTime::Seconds() + 20.0;
			while (!Run->bRelease && FPlatformTime::Seconds() < Until)
			{
				FPlatformProcess::Sleep(0.005f);
			}
			OutPath.Reset();
			return true;
		});
	}

	/**
	 * The latent steps: the game thread ticks Frames frames with the picker open (IsOpen true throughout), then the dialog is let go;
	 * when the answer is back on the game thread, IsOpen is false and CanOpen true.
	 */
	void Latent(FAutomationTestBase* Test, const TSharedRef<FRun>& Run, const FString& What, TFunction<bool()> IsOpen, TFunction<bool()> CanOpen, TFunction<void()> Done)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Run, What, IsOpen]
		{
			if (GFrameCounter - Run->FrameAtOpen < Frames && FPlatformTime::Seconds() - Run->OpenedAt < 10.0)
			{
				if (!IsOpen())
				{
					Test->AddError(FString::Printf(TEXT("%s: the picker closed by itself after %llu frames"), *What, GFrameCounter - Run->FrameAtOpen));
					return true;
				}
				return false;
			}
			const uint64 Ticked = GFrameCounter - Run->FrameAtOpen;
			Test->TestTrue(FString::Printf(TEXT("%s: the game thread ticked %llu frames while the picker was open (%d wanted)"), *What, Ticked, int32(Frames)), Ticked >= Frames);
			Test->TestTrue(FString::Printf(TEXT("%s: the dialog shown on a thread of its own"), *What), Run->bShown && Run->DialogThread != 0 && Run->DialogThread != Run->GameThread);
			Test->TestTrue(FString::Printf(TEXT("%s: still open"), *What), IsOpen());
			Run->bRelease = true;
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Run, What, IsOpen, CanOpen, Done]
		{
			if (IsOpen() && FPlatformTime::Seconds() - Run->OpenedAt < 30.0)
			{
				return false;
			}
			Test->TestFalse(FString::Printf(TEXT("%s: closed without a file, the answer back on the game thread"), *What), IsOpen());
			Test->TestTrue(FString::Printf(TEXT("%s: available again"), *What), CanOpen());
			Test->TestEqual(FString::Printf(TEXT("%s: no picker open"), *What), PersonalUIFilePicker::OpenCount(), 0);
			PersonalUIFilePicker::SetDialogForTests({});
			Done();
			return true;
		}));
	}

	TSharedRef<FRun> Start()
	{
		const TSharedRef<FRun> Run = MakeShared<FRun>();
		Run->GameThread = FPlatformTLS::GetCurrentThreadId();
		Run->FrameAtOpen = GFrameCounter;
		Run->OpenedAt = FPlatformTime::Seconds();
		StandIn(Run);
		return Run;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFilePickerChooseSoundTest, "ACE.Personal.UI.FilePicker.ChooseSound",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFilePickerChooseSoundTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFilePickerTests;
	PersonalUIFindTargetAlerts::SetDialogForTests(TOptional<FString>());
	const TSharedRef<FRun> Run = Start();
	TSharedRef<int32> Chosen = MakeShared<int32>(0);
	const double Before = FPlatformTime::Seconds();
	const bool bOpened = PersonalUIFindTargetAlerts::ChooseSound([Chosen](const FString&, const FString&) { ++*Chosen; });
	TestTrue(FString::Printf(TEXT("Choose Sound...: the picker opens and the call returns at once (%.1f ms)"), (FPlatformTime::Seconds() - Before) * 1000.0),
		bOpened && FPlatformTime::Seconds() - Before < 1.0);
	TestTrue(TEXT("Choose Sound...: open"), PersonalUIFindTargetAlerts::IsChoosingSound() && PersonalUIFilePicker::OpenCount() == 1);
	TestFalse(TEXT("Choose Sound...: a second one refused while it is open"), PersonalUIFindTargetAlerts::ChooseSound([](const FString&, const FString&) {}));
	Latent(this, Run, TEXT("Choose Sound..."), [] { return PersonalUIFindTargetAlerts::IsChoosingSound(); }, [] { return !PersonalUIFindTargetAlerts::IsChoosingSound(); },
		[this, Chosen] { TestEqual(TEXT("Choose Sound...: no file, nothing given"), *Chosen, 0); });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFilePickerItemDbImportTest, "ACE.Personal.UI.FilePicker.ItemDbImport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFilePickerItemDbImportTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFilePickerTests;
	PersonalUIGlobalInventory::ResetForTests(true);
	PersonalUIItemDb::SetSessionForTests(TEXT("ace-test"), TEXT("Picker Test"));
	if (!TestTrue(TEXT("Import VGI Database...: available before"), PersonalUIGlobalInventory::CanImport()))
	{
		PersonalUIItemDb::ResetForTests();
		PersonalUIGlobalInventory::ResetForTests(false);
		return false;
	}
	const TSharedRef<FRun> Run = Start();
	const double Before = FPlatformTime::Seconds();
	PersonalUIGlobalInventory::ImportWithPicker(TEXT("test"));
	TestTrue(FString::Printf(TEXT("Import VGI Database...: the call returns at once (%.1f ms)"), (FPlatformTime::Seconds() - Before) * 1000.0), FPlatformTime::Seconds() - Before < 1.0);
	TestTrue(TEXT("Import VGI Database...: open, Import not available meanwhile"), !PersonalUIGlobalInventory::CanImport() && PersonalUIFilePicker::OpenCount() == 1);
	Latent(this, Run, TEXT("Import VGI Database..."), [] { return PersonalUIFilePicker::OpenCount() > 0; }, [] { return PersonalUIGlobalInventory::CanImport(); },
		[this]
		{
			TestFalse(TEXT("Import VGI Database...: no file, no import"), PersonalUIItemDb::IsImporting());
			PersonalUIItemDb::ResetForTests();
			PersonalUIGlobalInventory::ResetForTests(false);
		});
	return true;
}

// The settings page's Browse... (the Legions portal.dat and the screenshots folder): the same picker, off the game thread.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFilePickerBrowseTest, "ACE.Personal.UI.FilePicker.Browse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFilePickerBrowseTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFilePickerTests;
	const TSharedRef<FRun> Run = Start();
	PersonalUISettingsConfig::BrowseScreenshots();
	TestTrue(TEXT("Browse...: open on its own thread"), PersonalUISettingsConfig::IsBrowsing() && PersonalUIFilePicker::OpenCount() == 1);
	PersonalUISettingsConfig::BrowseLegions();
	TestEqual(TEXT("Browse...: one at a time"), PersonalUIFilePicker::OpenCount(), 1);
	Latent(this, Run, TEXT("Browse..."), [] { return PersonalUISettingsConfig::IsBrowsing(); }, [] { return !PersonalUISettingsConfig::IsBrowsing(); }, [] {});
	return true;
}

#endif
