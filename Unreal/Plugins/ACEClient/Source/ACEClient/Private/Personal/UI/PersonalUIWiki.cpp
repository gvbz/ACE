#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Misc/ConfigCacheIni.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIShortcutBars.h"

namespace PersonalUIWiki
{
namespace
{
	const TCHAR* const SettingsSection = TEXT("Personal.UI");
	const TCHAR* const OnKey = TEXT("WikiWindow");
	const TCHAR* const AddressKey = TEXT("WikiAddress");
	const TCHAR* const PageSizeKey = TEXT("WikiPageSize");

	struct FOption
	{
		bool bLoaded = false;
		bool bMemoryOnly = false;
		FString LoadedFrom;
		bool bOn = false;
		FString Address;
		int32 PageSize = PageSizeDefault;
		int32 Serial = 0;
	};

	FOption& Option()
	{
		static FOption O;
		// Read once, and again when the settings file is another one (tests put their own in place of the player's).
		if (!O.bLoaded || (!O.bMemoryOnly && O.LoadedFrom != GGameUserSettingsIni))
		{
			O.bLoaded = true;
			O.LoadedFrom = GGameUserSettingsIni;
			// On: gvbz's default (2026-12-16).
			O.bOn = PersonalUIDefaultLayout::IsEnabled();
			O.Address.Reset();
			O.PageSize = PageSizeDefault;
			if (GConfig && !O.bMemoryOnly)
			{
				GConfig->GetInt(SettingsSection, PageSizeKey, O.PageSize, GGameUserSettingsIni);
				O.PageSize = FMath::Clamp(O.PageSize, PageSizeMin, PageSizeMax);
				GConfig->GetBool(SettingsSection, OnKey, O.bOn, GGameUserSettingsIni);
				FString Kept;
				GConfig->GetString(SettingsSection, AddressKey, Kept, GGameUserSettingsIni);
				// A hand-edited file gets the same rule.
				O.Address = IsAddressTaken(Kept) ? Kept : FString();
			}
		}
		return O;
	}

	/** The authority of an http or https address (between the scheme and the first /, ? or #); false for any other text. */
	bool Authority(const FString& Url, FString& Out)
	{
		const FString Text = Url.TrimStartAndEnd();
		int32 From = 0;
		if (Text.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase))
		{
			From = 7;
		}
		else if (Text.StartsWith(TEXT("https://"), ESearchCase::IgnoreCase))
		{
			From = 8;
		}
		else
		{
			return false;
		}
		int32 To = From;
		while (To < Text.Len() && Text[To] != TEXT('/') && Text[To] != TEXT('?') && Text[To] != TEXT('#') && Text[To] != TEXT('\\'))
		{
			++To;
		}
		Out = Text.Mid(From, To - From);
		return !Out.IsEmpty();
	}

	/** Splits host and port; false for a user part, a bad port or an empty host. */
	bool SplitAuthority(const FString& In, FString& OutHost)
	{
		if (In.Contains(TEXT("@")))
		{
			return false;
		}
		FString Host = In, Port;
		int32 Colon = INDEX_NONE;
		if (In.FindLastChar(TEXT(':'), Colon))
		{
			Host = In.Left(Colon);
			Port = In.Mid(Colon + 1);
			if (Port.IsEmpty() || Port.Len() > 5)
			{
				return false;
			}
			for (const TCHAR C : Port)
			{
				if (C < TEXT('0') || C > TEXT('9'))
				{
					return false;
				}
			}
			const int32 Number = FCString::Atoi(*Port);
			if (Number < 1 || Number > 65535)
			{
				return false;
			}
		}
		if (Host.IsEmpty() || Host.Contains(TEXT(":")))
		{
			return false;
		}
		OutHost = Host.ToLower();
		return true;
	}
}

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: wiki: %s"), *Text);
}

FString HostOf(const FString& Url)
{
	FString Auth, Host;
	return Authority(Url, Auth) && SplitAuthority(Auth, Host) ? Host : FString();
}

bool IsPrivateHost(const FString& Host)
{
	if (Host.Equals(TEXT("localhost"), ESearchCase::IgnoreCase))
	{
		return true;
	}
	TArray<FString> Parts;
	Host.ParseIntoArray(Parts, TEXT("."), false);
	if (Parts.Num() != 4)
	{
		return false;
	}
	int32 N[4];
	for (int32 I = 0; I < 4; ++I)
	{
		const FString& Part = Parts[I];
		// Plain decimal only: no sign, no hex, no octal form (a leading zero), which a browser would read as another address.
		if (Part.IsEmpty() || Part.Len() > 3 || (Part.Len() > 1 && Part[0] == TEXT('0')))
		{
			return false;
		}
		for (const TCHAR C : Part)
		{
			if (C < TEXT('0') || C > TEXT('9'))
			{
				return false;
			}
		}
		N[I] = FCString::Atoi(*Part);
		if (N[I] > 255)
		{
			return false;
		}
	}
	return N[0] == 10 || N[0] == 127 || (N[0] == 172 && N[1] >= 16 && N[1] <= 31) || (N[0] == 192 && N[1] == 168);
}

bool IsAddressTaken(const FString& Text)
{
	const FString Trimmed = Text.TrimStartAndEnd();
	for (const TCHAR C : Trimmed)
	{
		// No spaces, control characters or backslashes (which a browser reads as slashes).
		if (C <= TEXT(' ') || C == TEXT('\\') || C == 0x7f)
		{
			return false;
		}
	}
	const FString Host = HostOf(Trimmed);
	return !Host.IsEmpty() && IsPrivateHost(Host);
}

bool IsSameHost(const FString& Url, const FString& Host)
{
	const FString Other = HostOf(Url);
	return !Host.IsEmpty() && !Other.IsEmpty() && Other.Equals(Host, ESearchCase::IgnoreCase);
}

bool IsOn()
{
	return Option().bOn;
}

void SetOn(bool bOn, const TCHAR* Why)
{
	FOption& O = Option();
	if (O.bOn == bOn)
	{
		return;
	}
	O.bOn = bOn;
	++O.Serial;
	if (!bOn)
	{
		CloseWindow(TEXT("option off"));
	}
	if (GConfig && !O.bMemoryOnly)
	{
		GConfig->SetBool(SettingsSection, OnKey, bOn, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	PersonalUIInterfaceLook::BumpOptionsRevision();
	Log(FString::Printf(TEXT("%s %s (%s)"), OptionLabel, bOn ? TEXT("on") : TEXT("off"), Why ? Why : TEXT("")));
}

const FString& Address()
{
	return Option().Address;
}

bool SetAddressText(const FString& Text, const TCHAR* Why)
{
	FOption& O = Option();
	const FString Trimmed = Text.TrimStartAndEnd();
	if (!Trimmed.IsEmpty() && !IsAddressTaken(Trimmed))
	{
		Log(FString::Printf(TEXT("the address '%s' is not taken (%s)"), *Trimmed, Why ? Why : TEXT("")));
		PersonalUIShortcutBars::Notice(AddressNotice);
		return false;
	}
	if (O.Address == Trimmed)
	{
		return true;
	}
	O.Address = Trimmed;
	++O.Serial;
	if (GConfig && !O.bMemoryOnly)
	{
		GConfig->SetString(SettingsSection, AddressKey, *Trimmed, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	PersonalUIInterfaceLook::BumpOptionsRevision();
	Log(FString::Printf(TEXT("the address is '%s' (%s)"), *Trimmed, Why ? Why : TEXT("")));
	return true;
}

void ToggleWindow(const TCHAR* Why)
{
	if (IsMinimized())
	{
		SetMinimized(false, Why);
	}
	else if (IsWindowOpen())
	{
		CloseWindow(Why);
	}
	else
	{
		OpenWindow(Why);
	}
}

int32 Serial()
{
	return Option().Serial;
}

int32 PageSize()
{
	return Option().PageSize;
}

void SetPageSize(int32 Percent, const TCHAR* Why)
{
	FOption& O = Option();
	const int32 Size = FMath::Clamp(Percent, PageSizeMin, PageSizeMax);
	if (O.PageSize == Size)
	{
		return;
	}
	O.PageSize = Size;
	++O.Serial;
	if (GConfig && !O.bMemoryOnly)
	{
		GConfig->SetInt(SettingsSection, PageSizeKey, Size, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	Log(FString::Printf(TEXT("the page's size is %d%% (%s)"), Size, Why ? Why : TEXT("")));
}

int32 PageSizeAfter(int32 From, int32 Steps)
{
	// The steps are 75, 85 ... 195; 200 is the last step up, and the first step down from it is 195.
	int32 Size = FMath::Clamp(From, PageSizeMin, PageSizeMax);
	for (int32 I = 0; I < FMath::Abs(Steps); ++I)
	{
		const int32 Index = (Size - PageSizeMin) / PageSizeStep;
		const bool bOnStep = (Size - PageSizeMin) % PageSizeStep == 0;
		if (Steps > 0)
		{
			Size = FMath::Min(PageSizeMax, PageSizeMin + (Index + 1) * PageSizeStep);
		}
		else
		{
			Size = FMath::Max(PageSizeMin, PageSizeMin + (bOnStep ? Index - 1 : Index) * PageSizeStep);
		}
	}
	return Size;
}

void StepPageSize(int32 Steps, const TCHAR* Why)
{
	SetPageSize(PageSizeAfter(PageSize(), Steps), Why);
}

void ResetPageSize(const TCHAR* Why)
{
	SetPageSize(PageSizeDefault, Why);
}

void ResetForTests(bool bMemoryOnly)
{
	FOption& O = Option();
	const int32 Serial = O.Serial + 1;
	O = FOption();
	O.bMemoryOnly = bMemoryOnly;
	O.Serial = Serial;
	PersonalUIInterfaceLook::BumpOptionsRevision();
}
}
