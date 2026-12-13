// New interface, Autopack: the .utl reader (PersonalUIAutopackImport.h).
#include "Personal/UI/PersonalUIAutopackImport.h"

namespace PersonalUIAutopackImportData
{
	using namespace PersonalUIAutopack;
	constexpr int64 KeyCoverage = 218103821;
	constexpr int64 KeyEquipSlots = 218103822;
	constexpr int64 KeyMaterial = 131;
	constexpr int64 KeyValue = 19;

	struct FLines
	{
		TArray<FString> Lines;
		int32 At = 0;
		/** Each line's break in characters (2 for CR LF, 1 for LF), as the length lines count it. */
		int32 Break = 2;

		bool Next(FString& Out)
		{
			if (!Lines.IsValidIndex(At))
			{
				return false;
			}
			Out = Lines[At++];
			return true;
		}
	};

	bool ParseInt(const FString& Text, int64& Out)
	{
		const FString T = Text.TrimStartAndEnd();
		if (T.IsEmpty() || !(T.IsNumeric()))
		{
			return false;
		}
		Out = FCString::Atoi64(*T);
		return true;
	}
}

namespace PersonalUIAutopackImport
{
using namespace PersonalUIAutopackImportData;

FResult Read(const FString& Text)
{
	FResult Out;
	FLines L;
	L.Break = Text.Contains(TEXT("\r\n")) ? 2 : 1;
	Text.Replace(TEXT("\r\n"), TEXT("\n")).ParseIntoArray(L.Lines, TEXT("\n"), false);
	FString Line;
	int64 Count = 0;
	if (!L.Next(Line) || Line.TrimStartAndEnd() != TEXT("UTL") || !L.Next(Line) || !L.Next(Line) || !ParseInt(Line, Count) || Count < 0)
	{
		Out.Error = TEXT("not a .utl file");
		return Out;
	}
	for (int64 N = 0; N < Count; ++N)
	{
		FString Name, Info, Head;
		if (!L.Next(Name) || !L.Next(Info) || !L.Next(Head))
		{
			Out.Error = FString::Printf(TEXT("the file ends in rule %lld of %lld"), N + 1, Count);
			return Out;
		}
		TArray<FString> Parts;
		Head.TrimStartAndEnd().ParseIntoArray(Parts, TEXT(";"), true);
		int64 Action = 0;
		if (Parts.Num() < 2 || !ParseInt(Parts[1], Action))
		{
			Out.Error = FString::Printf(TEXT("rule %lld ('%s'): no 'priority;action;types' line"), N + 1, *Name);
			return Out;
		}
		TArray<int64> Types;
		for (int32 I = 2; I < Parts.Num(); ++I)
		{
			int64 T = 0;
			if (!ParseInt(Parts[I], T))
			{
				Out.Error = FString::Printf(TEXT("rule %lld ('%s'): a requirement type '%s'"), N + 1, *Name, *Parts[I]);
				return Out;
			}
			Types.Add(T);
		}
		int64 Keep = 0;
		if (Action == 10)
		{
			FString KeepLine;
			if (!L.Next(KeepLine) || !ParseInt(KeepLine, Keep))
			{
				Out.Error = FString::Printf(TEXT("rule %lld ('%s'): no Keep # count"), N + 1, *Name);
				return Out;
			}
		}
		// Each requirement: its length line, then its value lines up to that length.
		TArray<TArray<FString>> Values;
		for (int32 I = 0; I < Types.Num(); ++I)
		{
			FString LenLine;
			int64 Length = 0;
			if (!L.Next(LenLine) || !ParseInt(LenLine, Length))
			{
				Out.Error = FString::Printf(TEXT("rule %lld ('%s'): no length of requirement %d"), N + 1, *Name, I + 1);
				return Out;
			}
			TArray<FString>& V = Values.AddDefaulted_GetRef();
			int64 Used = 0;
			while (Used < Length)
			{
				FString ValueLine;
				if (!L.Next(ValueLine))
				{
					Out.Error = FString::Printf(TEXT("rule %lld ('%s'): requirement %d ends early"), N + 1, *Name, I + 1);
					return Out;
				}
				V.Add(ValueLine);
				Used += ValueLine.Len() + L.Break;
			}
		}
		FRule Rule;
		Rule.Name = Name;
		FString Why;
		for (int32 I = 0; I < Types.Num() && Why.IsEmpty(); ++I)
		{
			const TArray<FString>& V = Values[I];
			const int64 Type = Types[I];
			int64 Key = 0, Number = 0;
			if (Type == 9999)
			{
				Rule.bOn = !(V.Num() > 0 && V[0].TrimStartAndEnd().Equals(TEXT("true"), ESearchCase::IgnoreCase));
			}
			else if (Type == 1)
			{
				if (V.Num() < 2 || !ParseInt(V[1], Key) || (Key != 1 && Key != 7))
				{
					Why = FString::Printf(TEXT("requirement 1 on key %s"), V.Num() > 1 ? *V[1] : TEXT("?"));
					continue;
				}
				FCondition C = MakeCondition(Key == 1 ? EField::Name : EField::Inscription);
				C.Text = V[0];
				Rule.Conditions.Add(C);
			}
			else if (Type == 7)
			{
				if (V.Num() < 1 || !ParseInt(V[0], Number) || !ClassNumbers().Contains(int32(Number)))
				{
					Why = FString::Printf(TEXT("object class %s"), V.Num() > 0 ? *V[0] : TEXT("?"));
					continue;
				}
				FCondition C = MakeCondition(EField::ObjectClass);
				C.Number = int32(Number);
				Rule.Conditions.Add(C);
			}
			else if (Type == 12 || Type == 3 || Type == 2)
			{
				if (V.Num() < 2 || !ParseInt(V[0], Number) || !ParseInt(V[1], Key))
				{
					Why = FString::Printf(TEXT("requirement %lld unreadable"), Type);
					continue;
				}
				if (Key == KeyValue)
				{
					if (Type != 2)
					{
						FCondition C = MakeCondition(EField::Value);
						C.Test = ETest::AtLeast;
						C.Number = int32(Number);
						Rule.Conditions.Add(C);
					}
					if (Type != 3)
					{
						FCondition C = MakeCondition(EField::Value);
						C.Test = ETest::AtMost;
						C.Number = int32(Number);
						Rule.Conditions.Add(C);
					}
				}
				else if (Type != 12)
				{
					Why = FString::Printf(TEXT("requirement %lld on key %lld"), Type, Key);
				}
				else if (Key == KeyCoverage && IsKnownCoverage(uint32(Number)))
				{
					FCondition C = MakeCondition(EField::Coverage);
					C.Bits = BodyPartsOf(uint32(Number));
					Rule.Conditions.Add(C);
				}
				else if (Key == KeyEquipSlots && IsKnownEquipMask(Number))
				{
					FCondition C = MakeCondition(EField::EquipSlot);
					C.Bits = EquipSlotsOf(Number);
					Rule.Conditions.Add(C);
				}
				else if (Key == KeyMaterial && Number >= 1 && Number <= NumMaterials)
				{
					FCondition C = MakeCondition(EField::Material);
					C.Number = int32(Number);
					Rule.Conditions.Add(C);
				}
				else
				{
					Why = FString::Printf(TEXT("requirement %lld on key %lld with %lld"), Type, Key, Number);
				}
			}
			else
			{
				Why = FString::Printf(TEXT("requirement %lld"), Type);
			}
		}
		if (Action != 10)
		{
			if (Action == 1 && !Rule.bOn)
			{
				++Out.Headers;
			}
			else
			{
				Out.Skipped.Add(FString::Printf(TEXT("'%s': action %lld"), *Name, Action));
			}
			continue;
		}
		if (Why.IsEmpty() && (Keep < 0 || Keep >= NumPacks))
		{
			Why = FString::Printf(TEXT("Keep # %lld"), Keep);
		}
		if (Why.IsEmpty() && Rule.Conditions.Num() > MaxConditions)
		{
			Why = FString::Printf(TEXT("%d conditions"), Rule.Conditions.Num());
		}
		if (!Why.IsEmpty())
		{
			Out.Skipped.Add(FString::Printf(TEXT("'%s': %s"), *Name, *Why));
			continue;
		}
		Rule.Pack = int32(Keep);
		Out.Rules.Add(MoveTemp(Rule));
	}
	// The SalvageCombine block after the rules is not read.
	Out.bRead = true;
	return Out;
}

FString ChatLine(int32 Added, int32 Skipped, int32 NotFitted)
{
	FString Text = FString::Printf(TEXT("Autopack: %d %s added, %d skipped"), Added, Added == 1 ? TEXT("rule") : TEXT("rules"), Skipped);
	if (NotFitted > 0)
	{
		Text += FString::Printf(TEXT(", %d did not fit (%d at most)"), NotFitted, MaxRules);
	}
	return Text + TEXT(".");
}
}
