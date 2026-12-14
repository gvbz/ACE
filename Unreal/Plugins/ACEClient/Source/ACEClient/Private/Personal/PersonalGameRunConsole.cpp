#include "Personal/PersonalGameRunConsole.h"
#include "GameFramework/InputSettings.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace PersonalGameRunConsole
{
FName KeyName()
{
#if WITH_EDITOR
	static const FName Name = []
	{
		FString Value;
		if (!FParse::Value(FCommandLine::Get(), TEXT("PersonalConsoleKey="), Value) || Value.IsEmpty() || Value.Equals(TEXT("None"), ESearchCase::IgnoreCase))
		{
			return FName();
		}
		const FKey Key(*Value);
		if (!Key.IsValid())
		{
			UE_LOG(LogTemp, Warning, TEXT("PersonalUI: console key: '%s' is not a key; no console key"), *Value);
			return FName();
		}
		return Key.GetFName();
	}();
	return Name;
#else
	return FName();
#endif
}

void Tick()
{
#if WITH_EDITOR
	const FName Name = KeyName();
	if (Name.IsNone())
	{
		return;
	}
	UInputSettings* Settings = GetMutableDefault<UInputSettings>();
	const FKey Key(Name);
	if (Settings && !Settings->ConsoleKeys.Contains(Key))
	{
		Settings->ConsoleKeys.AddUnique(Key);
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: console key %s on the console keys' list (game mode run)"), *Name.ToString());
	}
#endif
}
}
