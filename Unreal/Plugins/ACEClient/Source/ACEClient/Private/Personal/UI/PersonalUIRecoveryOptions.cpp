// New interface, automation build C: the recovery functions' options (PersonalUIRecoveryOptions.h).
#include "Personal/UI/PersonalUIRecoveryOptions.h"
#include "Dom/JsonObject.h"

namespace PersonalUIRecovery
{
const TCHAR* VitalName(EVital V)
{
	return V == EVital::Stamina ? TEXT("Stamina") : V == EVital::Mana ? TEXT("Mana") : TEXT("Health");
}

const TCHAR* FunctionName(EVital V)
{
	return V == EVital::Stamina ? TEXT("Stamina Recovery") : V == EVital::Mana ? TEXT("Mana Recovery") : TEXT("Health Recovery");
}

TOptional<EVital> VitalOfBooster(int32 Booster)
{
	// ACE's PropertyAttribute2nd: MaxHealth 1, Health 2, MaxStamina 3, Stamina 4, MaxMana 5, Mana 6 (kits and food carry the current one).
	switch (Booster)
	{
	case 1:
	case 2: return EVital::Health;
	case 3:
	case 4: return EVital::Stamina;
	case 5:
	case 6: return EVital::Mana;
	default: return {};
	}
}

const TCHAR* MethodName(EMethod M, EVital V)
{
	switch (M)
	{
	case EMethod::Kit: return V == EVital::Stamina ? TEXT("Stamina Kit") : V == EVital::Mana ? TEXT("Mana Kit") : TEXT("Healing Kit");
	case EMethod::StaminaToHealth: return TEXT("Stamina to Health");
	case EMethod::ManaToHealth: return TEXT("Mana to Health");
	case EMethod::HealSelf: return TEXT("Heal Self");
	case EMethod::RevitalizeSelf: return TEXT("Revitalize Self");
	case EMethod::StaminaToMana: return TEXT("Stamina to Mana");
	case EMethod::Food: return TEXT("Food or Potion");
	default: return TEXT("");
	}
}

const TCHAR* MethodKey(EMethod M)
{
	switch (M)
	{
	case EMethod::Kit: return TEXT("kit");
	case EMethod::StaminaToHealth: return TEXT("stamina_to_health");
	case EMethod::ManaToHealth: return TEXT("mana_to_health");
	case EMethod::HealSelf: return TEXT("heal_self");
	case EMethod::RevitalizeSelf: return TEXT("revitalize_self");
	case EMethod::StaminaToMana: return TEXT("stamina_to_mana");
	case EMethod::Food: return TEXT("food");
	default: return TEXT("");
	}
}

TOptional<EMethod> MethodFromKey(const FString& Key)
{
	for (int32 I = 0; I < int32(EMethod::Count); ++I)
	{
		if (Key.Equals(MethodKey(EMethod(I)), ESearchCase::IgnoreCase))
		{
			return EMethod(I);
		}
	}
	return {};
}

bool IsSpell(EMethod M)
{
	return M == EMethod::StaminaToHealth || M == EMethod::ManaToHealth || M == EMethod::HealSelf || M == EMethod::RevitalizeSelf || M == EMethod::StaminaToMana;
}

TArray<EMethod> MethodsOf(EVital V)
{
	switch (V)
	{
	case EVital::Stamina: return {EMethod::Kit, EMethod::RevitalizeSelf, EMethod::Food};
	case EVital::Mana: return {EMethod::Kit, EMethod::StaminaToMana, EMethod::Food};
	default: return {EMethod::Kit, EMethod::StaminaToHealth, EMethod::ManaToHealth, EMethod::HealSelf, EMethod::Food};
	}
}

const TCHAR* ListName(EList L)
{
	return L == EList::Emergency ? TEXT("Emergency") : TEXT("Normal");
}

bool FOptions::operator==(const FOptions& O) const
{
	return Combat == O.Combat && NonCombat == O.NonCombat && Emergency == O.Emergency && Normal == O.Normal && Urgent == O.Urgent;
}

bool HasEmergency(EVital V)
{
	return V == EVital::Health;
}

FOptions Defaults(EVital V)
{
	FOptions O;
	O.Combat = V == EVital::Mana ? 30 : 45;
	O.NonCombat = 45;
	O.Emergency = HasEmergency(V) ? 15 : 0;
	for (const EMethod M : MethodsOf(V))
	{
		O.Normal.Add({M, true});
	}
	if (HasEmergency(V))
	{
		// The Virindi Tank profile's order under the emergency level: the spells and food first, the kit last and off.
		O.Urgent = {{EMethod::StaminaToHealth, true}, {EMethod::ManaToHealth, true}, {EMethod::HealSelf, true}, {EMethod::Food, true}, {EMethod::Kit, false}};
	}
	return O;
}

int32 SnapThreshold(int32 Value, bool bEmergency)
{
	const int32 Min = bEmergency ? EmergencyMin : ThresholdMin;
	const int32 Snapped = FMath::RoundToInt(float(Value) / float(ThresholdStep)) * ThresholdStep;
	return FMath::Clamp(Snapped, Min, ThresholdMax);
}

namespace
{
	void NormalizeList(TArray<FMethodState>& List, EVital V, const TCHAR* Which, TArray<FString>* Problems)
	{
		const TArray<EMethod> Methods = MethodsOf(V);
		TArray<FMethodState> Out;
		for (const FMethodState& S : List)
		{
			if (!Methods.Contains(S.Method) || Out.ContainsByPredicate([&S](const FMethodState& E) { return E.Method == S.Method; }))
			{
				if (Problems)
				{
					Problems->Add(FString::Printf(TEXT("%s list: '%s' dropped (not a method of %s, or listed twice)"), Which, MethodKey(S.Method), FunctionName(V)));
				}
				continue;
			}
			Out.Add(S);
		}
		for (const EMethod M : Methods)
		{
			if (!Out.ContainsByPredicate([M](const FMethodState& E) { return E.Method == M; }))
			{
				Out.Add({M, true});
				if (Problems)
				{
					Problems->Add(FString::Printf(TEXT("%s list: '%s' missing, added at the end"), Which, MethodKey(M)));
				}
			}
		}
		List = MoveTemp(Out);
	}
}

void Normalize(FOptions& O, EVital V, TArray<FString>* Problems)
{
	O.Combat = SnapThreshold(O.Combat, false);
	O.NonCombat = SnapThreshold(O.NonCombat, false);
	O.Emergency = HasEmergency(V) ? SnapThreshold(O.Emergency, true) : 0;
	NormalizeList(O.Normal, V, TEXT("normal"), Problems);
	if (HasEmergency(V))
	{
		NormalizeList(O.Urgent, V, TEXT("emergency"), Problems);
	}
	else
	{
		O.Urgent.Reset();
	}
}

bool CanMoveUp(const TArray<FMethodState>& List, int32 Index)
{
	return Index > 0 && Index < List.Num();
}

bool CanMoveDown(const TArray<FMethodState>& List, int32 Index)
{
	return Index >= 0 && Index < List.Num() - 1;
}

bool MoveUp(TArray<FMethodState>& List, int32 Index)
{
	if (!CanMoveUp(List, Index))
	{
		return false;
	}
	List.Swap(Index, Index - 1);
	return true;
}

bool MoveDown(TArray<FMethodState>& List, int32 Index)
{
	if (!CanMoveDown(List, Index))
	{
		return false;
	}
	List.Swap(Index, Index + 1);
	return true;
}

bool Toggle(TArray<FMethodState>& List, int32 Index)
{
	if (!List.IsValidIndex(Index))
	{
		return false;
	}
	List[Index].bOn = !List[Index].bOn;
	return true;
}

namespace
{
	TArray<TSharedPtr<FJsonValue>> ListToJson(const TArray<FMethodState>& List)
	{
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FMethodState& S : List)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("method"), MethodKey(S.Method));
			O->SetBoolField(TEXT("on"), S.bOn);
			Out.Add(MakeShared<FJsonValueObject>(O));
		}
		return Out;
	}

	bool ListFromJson(const TSharedPtr<FJsonObject>& Json, const TCHAR* Field, TArray<FMethodState>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Json->TryGetArrayField(Field, Values))
		{
			return false;
		}
		Out.Reset();
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			const TSharedPtr<FJsonObject> O = V.IsValid() ? V->AsObject() : nullptr;
			FString Key;
			if (!O || !O->TryGetStringField(TEXT("method"), Key))
			{
				continue;
			}
			const TOptional<EMethod> M = MethodFromKey(Key);
			if (!M.IsSet())
			{
				continue;
			}
			FMethodState S;
			S.Method = M.GetValue();
			O->TryGetBoolField(TEXT("on"), S.bOn);
			Out.Add(S);
		}
		return true;
	}
}

TSharedRef<FJsonObject> ToJson(const FOptions& O, EVital V)
{
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetNumberField(TEXT("combat"), O.Combat);
	J->SetNumberField(TEXT("non_combat"), O.NonCombat);
	if (HasEmergency(V))
	{
		J->SetNumberField(TEXT("emergency"), O.Emergency);
	}
	J->SetArrayField(TEXT("normal"), ListToJson(O.Normal));
	if (HasEmergency(V))
	{
		J->SetArrayField(TEXT("emergency_list"), ListToJson(O.Urgent));
	}
	return J;
}

FOptions FromJson(const TSharedPtr<FJsonObject>& Json, EVital V, TArray<FString>* Problems)
{
	FOptions O = Defaults(V);
	if (Json)
	{
		Json->TryGetNumberField(TEXT("combat"), O.Combat);
		Json->TryGetNumberField(TEXT("non_combat"), O.NonCombat);
		Json->TryGetNumberField(TEXT("emergency"), O.Emergency);
		ListFromJson(Json, TEXT("normal"), O.Normal);
		ListFromJson(Json, TEXT("emergency_list"), O.Urgent);
	}
	Normalize(O, V, Problems);
	return O;
}

FString Describe(const FOptions& O, EVital V)
{
	auto List = [V](const TArray<FMethodState>& L)
	{
		FString Out;
		for (const FMethodState& S : L)
		{
			Out += FString::Printf(TEXT("%s%s %s"), Out.IsEmpty() ? TEXT("") : TEXT(", "), MethodName(S.Method, V), S.bOn ? TEXT("on") : TEXT("off"));
		}
		return Out;
	};
	FString Out = FString::Printf(TEXT("combat %d%%, non-combat %d%%"), O.Combat, O.NonCombat);
	if (HasEmergency(V))
	{
		Out += FString::Printf(TEXT(", emergency below %d%%"), O.Emergency);
	}
	Out += FString::Printf(TEXT("; normal [%s]"), *List(O.Normal));
	if (HasEmergency(V))
	{
		Out += FString::Printf(TEXT("; emergency [%s]"), *List(O.Urgent));
	}
	return Out;
}

const TCHAR* RoleName(ERole R)
{
	switch (R)
	{
	case ERole::Caster: return TEXT("Caster");
	case ERole::Kit: return TEXT("Kit");
	case ERole::Food: return TEXT("Food or Potion");
	default: return TEXT("");
	}
}
}
