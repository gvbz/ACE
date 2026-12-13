#include "Personal/UI/PersonalUIRetailText.h"
#include "ACECharacterCreation.h"

namespace PersonalUIRetailText
{
namespace
{
	struct FRetailStringTable
	{
		FACECharacterCreation Strings;
		bool bTried = false;
		bool bLoaded = false;
	};

	FRetailStringTable& StringTable()
	{
		static FRetailStringTable T;
		return T;
	}
}

bool Load(const FString& DatDirectory)
{
	FRetailStringTable& T = StringTable();
	if (T.bLoaded)
	{
		return true;
	}
	if (T.bTried || DatDirectory.IsEmpty())
	{
		return false;
	}
	T.bTried = true;
	T.bLoaded = T.Strings.LoadStrings(DatDirectory, PersonalUIRetailText::Table);
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: retail string table 0x%08X %s"), PersonalUIRetailText::Table, T.bLoaded ? TEXT("read") : TEXT("not read"));
	return T.bLoaded;
}

FString FromDat(uint32 Id, const FString& Name)
{
	const FRetailStringTable& T = StringTable();
	const TArray<FString>* Parts = T.bLoaded ? T.Strings.StringParts.Find(Id) : nullptr;
	if (!Parts || Parts->IsEmpty())
	{
		return FString();
	}
	// The parts with the variable between them (these texts have one variable: the name).
	FString Out;
	for (int32 I = 0; I < Parts->Num(); ++I)
	{
		Out += (I > 0 ? Name : FString()) + (*Parts)[I];
	}
	return Out;
}

FString Copy(uint32 Id, const FString& Name)
{
	switch (Id)
	{
	case SwearQuestion: return FString::Printf(TEXT("Do you wish to swear to %s?"), *Name);
	case KickQuestion: return FString::Printf(TEXT("Are you sure you wish to kick %s from your allegiance?"), *Name);
	default: return FString();
	}
}

FString Question(uint32 Id, const FString& Name, bool* bFromDat)
{
	const FString Dat = FromDat(Id, Name);
	if (bFromDat)
	{
		*bFromDat = !Dat.IsEmpty();
	}
	return Dat.IsEmpty() ? Copy(Id, Name) : Dat;
}

void ResetForTests()
{
	StringTable() = FRetailStringTable();
}
}
