#include "Personal/PersonalTestRun.h"
#include "ACELoginSettings.h"
#include "ACETypes.h"
#include "ACERetailCommandSyntax.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace PersonalTestRun
{
	namespace
	{
		void ClearString(FString& Text)
		{
			TArray<TCHAR, FString::AllocatorType>& Chars = Text.GetCharArray();
			if (Chars.Num() > 0)
			{
				FMemory::Memzero(Chars.GetData(), Chars.Num() * sizeof(TCHAR));
			}
			Text.Empty();
		}
	}

	bool ParseLogin(const FString& Value, FString& OutServer, FString& OutAccount, FString& OutError)
	{
		OutServer.Reset();
		OutAccount.Reset();
		FString Server, Account;
		if (!Value.Split(TEXT("/"), &Server, &Account, ESearchCase::CaseSensitive, ESearchDir::FromStart))
		{
			OutError = TEXT("-PersonalLogin needs \"<server entry>/<account>\"");
			return false;
		}
		Server.TrimStartAndEndInline();
		Account.TrimStartAndEndInline();
		if (Server.IsEmpty() || Account.IsEmpty())
		{
			OutError = Server.IsEmpty() ? TEXT("-PersonalLogin has no server entry before '/'") : TEXT("-PersonalLogin has no account after '/'");
			return false;
		}
		OutServer = MoveTemp(Server);
		OutAccount = MoveTemp(Account);
		return true;
	}

	bool FindLoginTarget(const FACELoginSettings& Settings, const FString& Server, const FString& Account, FLoginTarget& OutTarget, FString& OutError)
	{
		OutTarget = FLoginTarget();
		const FACELoginServer* FoundServer = Settings.Servers.FindByPredicate([&](const FACELoginServer& S)
		{
			return S.Name.TrimStartAndEnd().Equals(Server, ESearchCase::IgnoreCase);
		});
		if (!FoundServer)
		{
			TArray<FString> Names;
			for (const FACELoginServer& S : Settings.Servers)
			{
				Names.Add(TEXT("'") + S.Name + TEXT("'"));
			}
			OutError = FString::Printf(TEXT("no saved server entry '%s' (saved: %s)"), *Server,
				Names.IsEmpty() ? TEXT("none") : *FString::Join(Names, TEXT(", ")));
			return false;
		}
		const FACELoginAccount* FoundAccount = Settings.Accounts.FindByPredicate([&](const FACELoginAccount& A)
		{
			return A.Username.Equals(Account, ESearchCase::IgnoreCase) || (!A.Alias.IsEmpty() && A.Alias.Equals(Account, ESearchCase::IgnoreCase))
				|| A.DisplayName().Equals(Account, ESearchCase::IgnoreCase);
		});
		if (!FoundAccount)
		{
			TArray<FString> Names;
			for (const FACELoginAccount& A : Settings.Accounts)
			{
				Names.Add(TEXT("'") + A.DisplayName() + TEXT("'"));
			}
			OutError = FString::Printf(TEXT("no saved account '%s' (saved: %s)"), *Account,
				Names.IsEmpty() ? TEXT("none") : *FString::Join(Names, TEXT(", ")));
			return false;
		}
		if (FoundAccount->Password.IsEmpty())
		{
			OutError = FString::Printf(TEXT("account '%s' has no saved password"), *FoundAccount->DisplayName());
			return false;
		}
		OutTarget.ServerName = FoundServer->Name;
		OutTarget.AccountName = FoundAccount->DisplayName();
		OutTarget.ServerId = FoundServer->Id;
		OutTarget.AccountId = FoundAccount->Id;
		return true;
	}

	void ClearPasswords(FACELoginSettings& Settings)
	{
		ClearString(Settings.Password);
		for (FACELoginAccount& A : Settings.Accounts)
		{
			ClearString(A.Password);
		}
	}

	bool PrepareLogin(const FString& Argument, const FString& ProfilePath, FLoginTarget& OutTarget, FString& OutError)
	{
		OutTarget = FLoginTarget();
		FString Server, Account;
		bool bFound = ParseLogin(Argument, Server, Account, OutError);
		if (bFound)
		{
			FACELoginSettings Settings;
			if (!ACELoginSettings::Load(Settings, ProfilePath))
			{
				OutError = TEXT("the launcher's saved logins could not be read");
				bFound = false;
			}
			else
			{
				bFound = FindLoginTarget(Settings, Server, Account, OutTarget, OutError);
			}
			ClearPasswords(Settings);
		}
		if (bFound)
		{
			UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: login with server '%s', account '%s'"), *OutTarget.ServerName, *OutTarget.AccountName);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("PersonalTestRun: login not started: %s"), *OutError);
		}
		return bFound;
	}

	bool FindCharacter(const TArray<FACECharacterInfo>& Characters, const FString& Name, int32& OutCharacterId, FString& OutError)
	{
		OutCharacterId = 0;
		FString Wanted = Name.TrimStartAndEnd();
		Wanted.RemoveFromStart(TEXT("+"));
		if (Wanted.IsEmpty())
		{
			OutError = TEXT("-PersonalCharacter has no name");
			return false;
		}
		TArray<FString> Names;
		for (const FACECharacterInfo& C : Characters)
		{
			FString Plain = C.Name;
			Plain.RemoveFromStart(TEXT("+"));
			if (Plain.Equals(Wanted, ESearchCase::IgnoreCase))
			{
				if (C.DeleteSeconds != 0)
				{
					OutError = FString::Printf(TEXT("character '%s' is waiting to be deleted"), *C.Name);
					return false;
				}
				OutCharacterId = C.CharacterId;
				return true;
			}
			Names.Add(TEXT("'") + C.Name + TEXT("'"));
		}
		OutError = FString::Printf(TEXT("no character '%s' on this account (characters: %s)"), *Wanted,
			Names.IsEmpty() ? TEXT("none") : *FString::Join(Names, TEXT(", ")));
		return false;
	}

	bool CheckScreenshotName(const FString& Name, FString& OutName, FString& OutError)
	{
		FString Base = Name.TrimStartAndEnd();
		Base.RemoveFromEnd(TEXT(".png"), ESearchCase::IgnoreCase);
		bool bValid = !Base.IsEmpty() && Base.Len() <= 64 && !Base.Contains(TEXT("..")) && !Base.StartsWith(TEXT("."));
		for (const TCHAR C : Base)
		{
			bValid &= (C < 128 && FChar::IsAlnum(C)) || C == TEXT('_') || C == TEXT('-') || C == TEXT('.');
		}
		if (!bValid)
		{
			OutName.Reset();
			OutError = FString::Printf(TEXT("screenshot name '%s' is not allowed: use 1 to 64 letters, digits, '_', '-' or '.', no folder"), *Name);
			return false;
		}
		OutName = MoveTemp(Base);
		return true;
	}

	FString ScreenshotPath(const FString& Name)
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / Name + TEXT(".png"));
	}

	FString FormatPosition(uint32 CellId)
	{
		const FString Cell = FString::Printf(TEXT("cell 0x%08X"), CellId);
		if ((CellId & 0xffff) == 0 || (CellId & 0xffff) > 0x40)
		{
			return FString::Printf(TEXT("dungeon or building (%s)"), *Cell);
		}
		return FString::Printf(TEXT("%s (%s)"), *ACERetailCommandSyntax::CorpseCoordinates(CellId), *Cell);
	}

	bool GetLoginArgument(const TCHAR* CommandLine, FString& OutValue)
	{
		return FParse::Value(CommandLine, TEXT("PersonalLogin="), OutValue, false);
	}

	bool GetCharacterArgument(const TCHAR* CommandLine, FString& OutValue)
	{
		return FParse::Value(CommandLine, TEXT("PersonalCharacter="), OutValue, false);
	}
}
