#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformOutputDevices.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ACELoginSettings.h"
#include "ACETypes.h"
#include "ACEClientSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Personal/PersonalFarScenerySubsystem.h"
#include "Personal/PersonalTestRun.h"

namespace PersonalTestRunTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	FACELoginSettings MakeSettings(const FString& Password)
	{
		FACELoginSettings S;
		S.bProfileFormat = true;
		S.Servers.Add({TEXT("server-local"), TEXT("Local Test"), TEXT("127.0.0.1"), 9000});
		S.Servers.Add({TEXT("server-conquest"), TEXT("Conquest"), TEXT("example.invalid"), 9000});
		FACELoginAccount A;
		A.Id = TEXT("account-main"); A.Username = TEXT("testuser"); A.Password = Password;
		S.Accounts.Add(A);
		FACELoginAccount B;
		B.Id = TEXT("account-alt"); B.Username = TEXT("second user"); B.Alias = TEXT("My Alt"); B.Password = Password + TEXT("2");
		S.Accounts.Add(B);
		FACELoginAccount C;
		C.Id = TEXT("account-nopw"); C.Username = TEXT("nopassword");
		S.Accounts.Add(C);
		S.SelectedServerId = TEXT("server-conquest");
		S.SelectedAccountId = TEXT("account-alt");
		return S;
	}

	FString Folder()
	{
		return FPaths::ProjectSavedDir() / TEXT("Automation/PersonalTestRun");
	}

	/** Every log line written while it exists. */
	class FCapture : public FOutputDevice
	{
	public:
		FCapture() { GLog->AddOutputDevice(this); }
		virtual ~FCapture() override { GLog->RemoveOutputDevice(this); }
		virtual void Serialize(const TCHAR* V, ELogVerbosity::Type, const FName& Category) override
		{
			FScopeLock Lock(&Guard);
			Text += Category.ToString() + TEXT(": ") + V + TEXT("\n");
		}
		virtual bool CanBeUsedOnAnyThread() const override { return true; }
		FString Get() { FScopeLock Lock(&Guard); return Text; }
	private:
		FCriticalSection Guard;
		FString Text;
	};

	/** The password's bytes as UTF-8 and as UTF-16, in a file's raw bytes. */
	bool FileHolds(const FString& Path, const FString& Secret)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_AllowWrite))
		{
			return false;
		}
		auto Holds = [&Bytes](const uint8* Data, int32 Size)
		{
			for (int32 i = 0; Size > 0 && i + Size <= Bytes.Num(); ++i)
			{
				if (FMemory::Memcmp(Bytes.GetData() + i, Data, Size) == 0) return true;
			}
			return false;
		};
		const FTCHARToUTF8 Utf8(*Secret);
		const FTCHARToUTF16 Utf16(*Secret);
		return Holds(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length())
			|| Holds(reinterpret_cast<const uint8*>(Utf16.Get()), Utf16.Length() * sizeof(UTF16CHAR));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTestRunArgumentsTest, "ACE.Personal.TestRun.Arguments", PersonalTestRunTests::Flags)
bool FPersonalTestRunArgumentsTest::RunTest(const FString&)
{
	using namespace PersonalTestRun;
	FString Server, Account, Error;
	TestTrue(TEXT("server and account"), ParseLogin(TEXT("Local Test/testuser"), Server, Account, Error));
	TestEqual(TEXT("server"), Server, TEXT("Local Test"));
	TestEqual(TEXT("account"), Account, TEXT("testuser"));
	TestTrue(TEXT("spaces in both, trimmed"), ParseLogin(TEXT("  My Local Server / second user "), Server, Account, Error));
	TestEqual(TEXT("server with spaces"), Server, TEXT("My Local Server"));
	TestEqual(TEXT("account with spaces"), Account, TEXT("second user"));
	TestTrue(TEXT("split at the first '/'"), ParseLogin(TEXT("A/b/c"), Server, Account, Error));
	TestEqual(TEXT("first part"), Server, TEXT("A"));
	TestEqual(TEXT("rest"), Account, TEXT("b/c"));
	for (const TCHAR* Bad : {TEXT(""), TEXT("Local Test"), TEXT("Local Test/"), TEXT("/testuser"), TEXT("  /  "), TEXT("/")})
	{
		Error.Reset();
		TestFalse(FString::Printf(TEXT("'%s' refused"), Bad), ParseLogin(Bad, Server, Account, Error));
		TestFalse(FString::Printf(TEXT("'%s' has an error"), Bad), Error.IsEmpty());
		TestTrue(FString::Printf(TEXT("'%s' leaves no parts"), Bad), Server.IsEmpty() && Account.IsEmpty());
	}

	FString Value;
	const TCHAR* Line = TEXT("ACUnreal.exe -windowed -PersonalLogin=\"Local Test/second user\" -PersonalCharacter=Hero -log");
	TestTrue(TEXT("login argument found"), GetLoginArgument(Line, Value));
	TestEqual(TEXT("quoted value with spaces"), Value, TEXT("Local Test/second user"));
	TestTrue(TEXT("character argument found"), GetCharacterArgument(Line, Value));
	TestEqual(TEXT("character value"), Value, TEXT("Hero"));
	TestTrue(TEXT("quoted character with a space"), GetCharacterArgument(TEXT("-PersonalCharacter=\"Two Words\""), Value));
	TestEqual(TEXT("character with a space"), Value, TEXT("Two Words"));
	TestFalse(TEXT("no login argument"), GetLoginArgument(TEXT("ACUnreal.exe -windowed -log"), Value));
	TestFalse(TEXT("no character argument"), GetCharacterArgument(TEXT("ACUnreal.exe -windowed -log"), Value));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTestRunProfileTest, "ACE.Personal.TestRun.Profile", PersonalTestRunTests::Flags)
bool FPersonalTestRunProfileTest::RunTest(const FString&)
{
	using namespace PersonalTestRun;
	const FACELoginSettings Settings = PersonalTestRunTests::MakeSettings(TEXT("made-up-1"));
	FLoginTarget Target;
	FString Error;
	TestTrue(TEXT("by user name, case ignored"), FindLoginTarget(Settings, TEXT("local test"), TEXT("TESTUSER"), Target, Error));
	TestEqual(TEXT("server id"), Target.ServerId, TEXT("server-local"));
	TestEqual(TEXT("account id"), Target.AccountId, TEXT("account-main"));
	TestEqual(TEXT("server name"), Target.ServerName, TEXT("Local Test"));
	TestTrue(TEXT("by user name with a space"), FindLoginTarget(Settings, TEXT("Conquest"), TEXT("second user"), Target, Error));
	TestEqual(TEXT("alt account id"), Target.AccountId, TEXT("account-alt"));
	TestTrue(TEXT("by alias"), FindLoginTarget(Settings, TEXT("Conquest"), TEXT("my alt"), Target, Error));
	TestEqual(TEXT("alias account id"), Target.AccountId, TEXT("account-alt"));
	TestTrue(TEXT("by display name"), FindLoginTarget(Settings, TEXT("Conquest"), TEXT("My Alt (second user)"), Target, Error));

	TestFalse(TEXT("server not found"), FindLoginTarget(Settings, TEXT("Nowhere"), TEXT("testuser"), Target, Error));
	TestTrue(TEXT("server error names the saved entries"), Error.Contains(TEXT("'Nowhere'")) && Error.Contains(TEXT("'Local Test'")) && Error.Contains(TEXT("'Conquest'")));
	TestTrue(TEXT("no target after an error"), Target.ServerId.IsEmpty() && Target.AccountId.IsEmpty());
	TestFalse(TEXT("account not found"), FindLoginTarget(Settings, TEXT("Local Test"), TEXT("nobody"), Target, Error));
	TestTrue(TEXT("account error names the saved accounts"), Error.Contains(TEXT("'nobody'")) && Error.Contains(TEXT("'testuser'")) && Error.Contains(TEXT("'My Alt (second user)'")));
	TestFalse(TEXT("account without a saved password"), FindLoginTarget(Settings, TEXT("Local Test"), TEXT("nopassword"), Target, Error));
	TestTrue(TEXT("no saved password error"), Error.Contains(TEXT("no saved password")));
	FACELoginSettings Empty;
	TestFalse(TEXT("no saved servers"), FindLoginTarget(Empty, TEXT("Local Test"), TEXT("testuser"), Target, Error));
	TestTrue(TEXT("none saved"), Error.Contains(TEXT("none")));

	// A launcher file that is not there: an error, no target.
	const FString Missing = PersonalTestRunTests::Folder() / TEXT("Missing.dat");
	IFileManager::Get().Delete(*Missing, false, true, true);
	AddExpectedErrorPlain(TEXT("PersonalTestRun: login not started: the launcher's saved logins could not be read"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("profile file not found"), PrepareLogin(TEXT("Local Test/testuser"), Missing, Target, Error));
	TestTrue(TEXT("no target from a missing file"), Target.ServerId.IsEmpty() && Target.AccountId.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTestRunCharacterTest, "ACE.Personal.TestRun.Character", PersonalTestRunTests::Flags)
bool FPersonalTestRunCharacterTest::RunTest(const FString&)
{
	using namespace PersonalTestRun;
	TArray<FACECharacterInfo> Characters;
	FACECharacterInfo A; A.CharacterId = 0x50000001; A.Name = TEXT("+Hero"); Characters.Add(A);
	FACECharacterInfo B; B.CharacterId = 0x50000002; B.Name = TEXT("Two Words"); Characters.Add(B);
	FACECharacterInfo C; C.CharacterId = 0x50000003; C.Name = TEXT("Leaving"); C.DeleteSeconds = 3600; Characters.Add(C);
	int32 Id = 0;
	FString Error;
	TestTrue(TEXT("admin name without '+'"), FindCharacter(Characters, TEXT("hero"), Id, Error));
	TestEqual(TEXT("admin id"), Id, 0x50000001);
	TestTrue(TEXT("with '+'"), FindCharacter(Characters, TEXT("+Hero"), Id, Error));
	TestTrue(TEXT("name with a space"), FindCharacter(Characters, TEXT(" two words "), Id, Error));
	TestEqual(TEXT("space id"), Id, 0x50000002);
	TestFalse(TEXT("character not found"), FindCharacter(Characters, TEXT("Nobody"), Id, Error));
	TestEqual(TEXT("no id"), Id, 0);
	TestTrue(TEXT("error names the characters"), Error.Contains(TEXT("'Nobody'")) && Error.Contains(TEXT("'+Hero'")) && Error.Contains(TEXT("'Two Words'")));
	TestFalse(TEXT("waiting to be deleted"), FindCharacter(Characters, TEXT("Leaving"), Id, Error));
	TestTrue(TEXT("deletion error"), Error.Contains(TEXT("deleted")));
	TestFalse(TEXT("empty name"), FindCharacter(Characters, TEXT("  "), Id, Error));
	TestFalse(TEXT("no characters"), FindCharacter({}, TEXT("Hero"), Id, Error));

	// The in-world line's position: outdoor coordinates, or the cell inside.
	TestEqual(TEXT("outdoor coordinates and the cell"), FormatPosition(0xA9B40019), TEXT("42.1N, 33.6E (cell 0xA9B40019)"));
	TestEqual(TEXT("inside"), FormatPosition(0x01D90123), TEXT("dungeon or building (cell 0x01D90123)"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTestRunPasswordTest, "ACE.Personal.TestRun.Password", PersonalTestRunTests::Flags)
bool FPersonalTestRunPasswordTest::RunTest(const FString&)
{
	using namespace PersonalTestRun;
	// Made up for this test; no real account has it.
	const FString Secret = TEXT("Zq7-madeup-Pw!93");
	const FString Folder = PersonalTestRunTests::Folder();
	const FString ProfilePath = Folder / TEXT("LastLogin.dat");
	IFileManager::Get().DeleteDirectory(*Folder, false, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Folder, false, true); };
	if (!TestTrue(TEXT("test profile saved"), ACELoginSettings::Save(PersonalTestRunTests::MakeSettings(Secret), ProfilePath)))
	{
		return false;
	}

	FLoginTarget Target;
	FString Error;
	{
		PersonalTestRunTests::FCapture Capture;
		TestTrue(TEXT("login prepared from the test profile"), PrepareLogin(TEXT("Local Test/testuser"), ProfilePath, Target, Error));
		TestEqual(TEXT("server id"), Target.ServerId, TEXT("server-local"));
		TestEqual(TEXT("account id"), Target.AccountId, TEXT("account-main"));
		FLoginTarget Alt;
		TestTrue(TEXT("alias prepared"), PrepareLogin(TEXT("Conquest/My Alt"), ProfilePath, Alt, Error));

		AddExpectedErrorPlain(TEXT("PersonalTestRun: login not started"), EAutomationExpectedErrorFlags::Contains, 4);
		FLoginTarget Bad;
		TestFalse(TEXT("unknown server"), PrepareLogin(TEXT("Nowhere/testuser"), ProfilePath, Bad, Error));
		TestFalse(TEXT("unknown account"), PrepareLogin(TEXT("Local Test/nobody"), ProfilePath, Bad, Error));
		TestFalse(TEXT("no saved password"), PrepareLogin(TEXT("Local Test/nopassword"), ProfilePath, Bad, Error));
		TestFalse(TEXT("missing account part"), PrepareLogin(TEXT("Local Test/"), ProfilePath, Bad, Error));
		GLog->Flush();

		const FString Lines = Capture.Get();
		TestTrue(TEXT("the run logged its lines"), Lines.Contains(TEXT("PersonalTestRun: login with server 'Local Test', account 'testuser'")));
		TestFalse(TEXT("no password in the log lines"), Lines.Contains(Secret));
		TestFalse(TEXT("no second password in the log lines"), Lines.Contains(Secret + TEXT("2")));
		for (const FLoginTarget* T : {&Target, &Alt})
		{
			TestFalse(TEXT("no password in what the launcher is given"),
				T->ServerId.Contains(Secret) || T->AccountId.Contains(Secret) || T->ServerName.Contains(Secret) || T->AccountName.Contains(Secret));
		}
	}

	// The loaded copy has every password cleared.
	FACELoginSettings Loaded;
	TestTrue(TEXT("test profile loads"), ACELoginSettings::Load(Loaded, ProfilePath));
	TestEqual(TEXT("loaded password"), Loaded.Accounts[0].Password, Secret);
	ClearPasswords(Loaded);
	TestTrue(TEXT("passwords cleared"), Loaded.Password.IsEmpty() && Loaded.Accounts[0].Password.IsEmpty() && Loaded.Accounts[1].Password.IsEmpty());

	// Every file in the run's folder (only the encrypted test profile; the run writes nothing else) and the log file.
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Folder, TEXT("*"), true, false);
	TestEqual(TEXT("the run wrote no file of its own"), Files.Num(), 1);
	for (const FString& File : Files)
	{
		TestFalse(FString::Printf(TEXT("no password in %s"), *FPaths::GetCleanFilename(File)), PersonalTestRunTests::FileHolds(File, Secret));
	}
	const FString LogFile = FPlatformOutputDevices::GetAbsoluteLogFilename();
	if (IFileManager::Get().FileSize(*LogFile) > 0)
	{
		TestFalse(TEXT("no password in the log file"), PersonalTestRunTests::FileHolds(LogFile, Secret));
	}
	else
	{
		AddInfo(TEXT("No log file in this run; the captured log lines were checked."));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTestRunScreenshotNameTest, "ACE.Personal.TestRun.ScreenshotName", PersonalTestRunTests::Flags)
bool FPersonalTestRunScreenshotNameTest::RunTest(const FString&)
{
	using namespace PersonalTestRun;
	FString Name, Error;
	TestTrue(TEXT("plain name"), CheckScreenshotName(TEXT("StageA_run_off"), Name, Error));
	TestEqual(TEXT("plain"), Name, TEXT("StageA_run_off"));
	TestTrue(TEXT("dots and dashes"), CheckScreenshotName(TEXT("run-1.2"), Name, Error));
	TestTrue(TEXT(".png removed"), CheckScreenshotName(TEXT("Shot.PNG"), Name, Error));
	TestEqual(TEXT("without extension"), Name, TEXT("Shot"));
	TestTrue(TEXT("64 characters"), CheckScreenshotName(FString::ChrN(64, TEXT('a')), Name, Error));
	for (const FString& Bad : {FString(), FString(TEXT("  ")), FString(TEXT("../x")), FString(TEXT("..")), FString(TEXT("a/b")), FString(TEXT("a\\b")),
		FString(TEXT("C:x")), FString(TEXT("C:\\Temp\\x")), FString(TEXT("/abs")), FString(TEXT(".hidden")), FString(TEXT("a b")), FString(TEXT("a..b")),
		FString(TEXT("caf\u00e9")), FString(TEXT(".png")), FString::ChrN(65, TEXT('a')), FString(TEXT("a*b")), FString(TEXT("a?b"))})
	{
		Error.Reset();
		TestFalse(FString::Printf(TEXT("'%s' refused"), *Bad), CheckScreenshotName(Bad, Name, Error));
		TestFalse(FString::Printf(TEXT("'%s' has an error"), *Bad), Error.IsEmpty());
	}
	const FString Path = ScreenshotPath(TEXT("StageA_run_on"));
	TestTrue(TEXT("full path"), !FPaths::IsRelative(Path));
	TestTrue(TEXT("Saved/Screenshots/<name>.png"), Path.EndsWith(TEXT("Saved/Screenshots/StageA_run_on.png")));
	return true;
}

// Commands before the world: the one command file reader (the far scenery world subsystem) runs in the client's
// only world from the login screen on, so it reads the file at the login screen and at character selection too.
// There is no second reader, so a command never runs twice. Here: a bare game world, no server (the session is
// disconnected, as at the login screen).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalTestRunCommandsTest, "ACE.Personal.TestRun.CommandsBeforeWorld", PersonalTestRunTests::Flags)
bool FPersonalTestRunCommandsTest::RunTest(const FString&)
{
	const FString CommandFile = FPaths::ProjectSavedDir() / TEXT("Personal/FarSceneryCommands.txt");
	if (IFileManager::Get().FileExists(*CommandFile))
	{
		AddInfo(TEXT("A command file exists in the editor's Saved folder; skipped"));
		return true;
	}
	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false)
		.CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	UGameInstance* Game = NewObject<UGameInstance>(GEngine);
	World->SetGameInstance(Game);
	Context.OwningGameInstance = Game;
	Context.SetCurrentWorld(World);
	Game->OnWorldChanged(nullptr, World);
	Game->Init();
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*CommandFile); Game->Shutdown(); GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };

	UPersonalFarScenerySubsystem* Far = World->GetSubsystem<UPersonalFarScenerySubsystem>();
	const UACEClientSubsystem* Client = Game->GetSubsystem<UACEClientSubsystem>();
	if (!TestNotNull(TEXT("The reader exists in a game world"), Far) || !TestNotNull(TEXT("The client subsystem exists"), Client))
	{
		return false;
	}
	TestTrue(TEXT("Not in the world: the session is disconnected, as at the login screen"), Client->GetSessionState() == EACESessionState::Disconnected);

	TArray<FString> Runs;
	IConsoleObject* Command = IConsoleManager::Get().RegisterConsoleCommand(TEXT("personal.TestRunCommands.Record"), TEXT("Test command."),
		FConsoleCommandWithArgsDelegate::CreateLambda([&Runs](const TArray<FString>& Args) { Runs.Add(FString::Join(Args, TEXT(" "))); }), ECVF_Default);
	ON_SCOPE_EXIT { IConsoleManager::Get().UnregisterConsoleObject(Command, false); };
	PersonalTestRunTests::FCapture Capture;
	auto Write = [&CommandFile](const TCHAR* Text, double Seconds)
	{
		FFileHelper::SaveStringToFile(Text, *CommandFile);
		IFileManager::Get().SetTimeStamp(*CommandFile, FDateTime::UtcNow() + FTimespan::FromSeconds(Seconds));
	};

	Far->bCommandFileSeen = false;
	Far->CommandFileTime = FDateTime();
	Far->RunCommandFile();
	TestEqual(TEXT("No file: nothing runs"), Runs.Num(), 0);
	Write(TEXT("personal.TestRunCommands.Record first\n"), 5.);
	Far->RunCommandFile();
	TestEqual(TEXT("A command written before the world runs"), Runs.Num(), 1);
	Far->RunCommandFile();
	Far->RunCommandFile();
	TestEqual(TEXT("It runs once, not again while the file does not change"), Runs.Num(), 1);
	Write(TEXT("personal.TestRunCommands.Record second\nTestRunCommands.Outside\n"), 10.);
	Far->RunCommandFile();
	TestEqual(TEXT("The next command runs"), Runs.Num(), 2);
	if (Runs.Num() == 2)
	{
		TestEqual(TEXT("In order"), Runs[0] + TEXT("|") + Runs[1], FString(TEXT("first|second")));
	}
	// Read while being written: still empty, then finished within the same second (time stamps have whole seconds).
	Write(TEXT(""), 15.);
	Far->RunCommandFile();
	TestEqual(TEXT("An empty file runs nothing"), Runs.Num(), 2);
	Write(TEXT("personal.TestRunCommands.Record third\n"), 15.);
	Far->RunCommandFile();
	TestEqual(TEXT("The finished file with the same time stamp still runs"), Runs.Num(), 3);
	Far->RunCommandFile();
	TestEqual(TEXT("Once"), Runs.Num(), 3);
	const FString Log = Capture.Get();
	const FString Line = TEXT("PersonalFarScenery: command 'personal.TestRunCommands.Record first'");
	int32 Lines = 0;
	for (int32 At = Log.Find(Line); At != INDEX_NONE; At = Log.Find(Line, ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 1))
	{
		++Lines;
	}
	TestEqual(TEXT("One log line per command run"), Lines, 1);
	TestFalse(TEXT("A line outside personal. is not run"), Log.Contains(TEXT("command 'TestRunCommands.Outside'")));
	return true;
}
#endif
