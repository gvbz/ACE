#include "Personal/UI/PersonalUISpellsModel.h"
#include "Personal/UI/PersonalUICharacterModel.h"
#include "ACESpellbookFilters.h"
#include "ACETypes.h"

const FPersonalUISpell* FPersonalUISpellsSnapshot::FindSpell(int32 Id) const
{
	return Spells.FindByPredicate([Id](const FPersonalUISpell& S) { return S.Id == Id; });
}

const FPersonalUIComponent* FPersonalUISpellsSnapshot::FindComponent(int32 Wcid) const
{
	return Components.FindByPredicate([Wcid](const FPersonalUIComponent& C) { return C.Wcid == Wcid; });
}

namespace PersonalUISpellsModel
{
FString Number(int64 Value)
{
	return PersonalUICharacterModel::Number(Value);
}

FString Dash()
{
	return PersonalUICharacterModel::Dash();
}

// --- Filters -------------------------------------------------------------------------------------------------------------

const TArray<int32>& SchoolsInPageOrder()
{
	// The card's two columns: Creature, Item / Life, War / Void (retail's spellbook lists them in this order too).
	static const TArray<int32> Order = {4, 3, 2, 1, 5};
	return Order;
}

FString SchoolLabel(int32 School)
{
	switch (School)
	{
	case 1: return TEXT("War");
	case 2: return TEXT("Life");
	case 3: return TEXT("Item");
	case 4: return TEXT("Creature");
	case 5: return TEXT("Void");
	default: return FString();
	}
}

bool IsSchoolOn(uint32 Filters, int32 School)
{
	// Retail's binder masks: a school's bit is its magic school less 1 (ACESpellbookFilters::Schools).
	return School >= 1 && School <= 5 && (ACESpellbookFilters::Schools(Filters) & (1u << (School - 1))) != 0;
}

bool IsLevelOn(uint32 Filters, int32 Level)
{
	return Level >= 1 && Level <= 8 && (ACESpellbookFilters::Levels(Filters) & (1u << (Level - 1))) != 0;
}

uint32 WithSchool(uint32 Filters, int32 School, bool bOn)
{
	if (School < 1 || School > 5)
	{
		return Filters;
	}
	uint32 Schools = ACESpellbookFilters::Schools(Filters);
	Schools = bOn ? (Schools | (1u << (School - 1))) : (Schools & ~(1u << (School - 1)));
	return ACESpellbookFilters::ToWire(Schools, ACESpellbookFilters::Levels(Filters), Filters);
}

uint32 WithLevel(uint32 Filters, int32 Level, bool bOn)
{
	if (Level < 1 || Level > 8)
	{
		return Filters;
	}
	uint32 Levels = ACESpellbookFilters::Levels(Filters);
	Levels = bOn ? (Levels | (1u << (Level - 1))) : (Levels & ~(1u << (Level - 1)));
	return ACESpellbookFilters::ToWire(ACESpellbookFilters::Schools(Filters), Levels, Filters);
}

bool Passes(const FPersonalUISpell& Spell, uint32 Filters)
{
	// With nothing checked the list is empty (gvbz, 2026-11-27).
	if (ACESpellbookFilters::Schools(Filters) == 0 && ACESpellbookFilters::Levels(Filters) == 0)
	{
		return false;
	}
	// As retail's FilteredSpellbook: a spell with no school (or no level) passes that part.
	const bool bSchool = Spell.School >= 1 && Spell.School <= 5 ? IsSchoolOn(Filters, Spell.School) : true;
	const bool bLevel = Spell.Level >= 1 && Spell.Level <= 8 ? IsLevelOn(Filters, Spell.Level) : true;
	return bSchool && bLevel;
}

uint8 KindsOf(uint32 Flags, uint32 TargetType, double Duration, uint32 School)
{
	uint8 Kinds = 0;
	if (Flags & FlagSelfTargeted)
	{
		Kinds |= KindSelf;
	}
	else if (TargetType != 0)
	{
		Kinds |= KindOther;
		if (School == 3 && (Flags & FlagBeneficial) && (TargetType & ~EquipmentTargets) == 0)
		{
			Kinds |= KindSelf;
		}
	}
	if (Flags & FlagBeneficial)
	{
		Kinds |= KindBeneficial;
	}
	else if (Duration != 0.0)
	{
		Kinds |= KindHarmful;
	}
	return Kinds;
}

const TArray<uint8>& KindsInPageOrder()
{
	static const TArray<uint8> Order = {KindSelf, KindOther, KindHarmful, KindBeneficial};
	return Order;
}

FString KindLabel(uint8 Kind)
{
	switch (Kind)
	{
	case KindSelf: return TEXT("Self");
	case KindOther: return TEXT("Other");
	case KindHarmful: return TEXT("Harmful");
	case KindBeneficial: return TEXT("Beneficial");
	default: return FString();
	}
}

bool Passes(const FPersonalUISpell& Spell, uint32 Filters, uint8 KindFilters)
{
	if (!Passes(Spell, Filters))
	{
		return false;
	}
	const uint8 Targets = KindFilters & (KindSelf | KindOther), Effects = KindFilters & (KindHarmful | KindBeneficial);
	return (Targets == 0 || (Spell.Kinds & Targets) != 0) && (Effects == 0 || (Spell.Kinds & Effects) != 0);
}

TArray<int32> Shown(const FPersonalUISpellsSnapshot& S)
{
	TArray<int32> Ids;
	for (const FPersonalUISpell& Spell : S.Spells)
	{
		if (Passes(Spell, S.Filters, S.KindFilters))
		{
			Ids.Add(Spell.Id);
		}
	}
	return Ids;
}

void Sort(TArray<FPersonalUISpell>& Spells)
{
	Spells.Sort([](const FPersonalUISpell& A, const FPersonalUISpell& B) { return A.Order != B.Order ? A.Order < B.Order : A.Id < B.Id; });
}

// --- The description box -------------------------------------------------------------------------------------------------

FPersonalUISpellDetails ParseExamination(const FString& Examination, const FString& Description)
{
	FPersonalUISpellDetails D;
	if (Examination.IsEmpty())
	{
		return D;
	}
	D.bKnown = true;
	D.Difficulty = D.BaseMana = D.Range = D.Duration = Dash();
	// The head: the school, then "Label: value" lines, up to the first empty line.
	FString Head = Examination, Rest;
	Examination.Split(TEXT("\n\n"), &Head, &Rest);
	TArray<FString> Lines;
	Head.ParseIntoArray(Lines, TEXT("\n"), false);
	if (Lines.Num())
	{
		D.School = Lines[0].TrimStartAndEnd();
	}
	for (int32 I = 1; I < Lines.Num(); ++I)
	{
		FString Label, Value;
		if (!Lines[I].Split(TEXT(": "), &Label, &Value))
		{
			continue;
		}
		Value.TrimStartAndEndInline();
		if (Label == TEXT("Difficulty"))
		{
			D.Difficulty = Value;
		}
		else if (Label == TEXT("Base mana"))
		{
			D.BaseMana = Value;
		}
		else if (Label == TEXT("Range"))
		{
			D.Range = Value;
		}
		else if (Label == TEXT("Target") && Value == TEXT("Self"))
		{
			D.Range = TEXT("Self");
		}
		else if (Label == TEXT("Base duration"))
		{
			D.Duration = Value;
		}
	}
	// The ingredients are the last part, when the formula has any.
	static const FString Ingredients(TEXT("Ingredients: "));
	const int32 At = Rest.Find(TEXT("\n\n") + Ingredients, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
	if (At != INDEX_NONE)
	{
		D.Ingredients = Rest.Mid(At + 2).TrimStartAndEnd();
		Rest.LeftInline(At);
	}
	else if (Rest.StartsWith(Ingredients))
	{
		D.Ingredients = Rest.TrimStartAndEnd();
		Rest.Reset();
	}
	D.Description = Description.IsEmpty() ? Rest.TrimStartAndEnd() : Description.TrimStartAndEnd();
	return D;
}

// --- Components ----------------------------------------------------------------------------------------------------------

FString GroupName(int32 Type)
{
	// Retail's headings (ACEUIGameplayBinder_Components.cpp ComponentTypeName).
	switch (Type)
	{
	case 1: return TEXT("Scarabs");
	case 2: return TEXT("Herbs");
	case 3: return TEXT("Powders");
	case 4: return TEXT("Potions");
	case 5: return TEXT("Talismans");
	case 6: return TEXT("Tapers");
	case 7: return TEXT("Peas");
	default: return TEXT("Other Components");
	}
}

const TArray<FString>& ListedComponents()
{
	static const TArray<FString> Names = {TEXT("Lead Scarab"), TEXT("Iron Scarab"), TEXT("Copper Scarab"), TEXT("Silver Scarab"), TEXT("Gold Scarab"),
		TEXT("Pyreal Scarab"), TEXT("Platinum Scarab"), TEXT("Diamond Scarab"), TEXT("Mana Scarab"), TEXT("Prismatic Taper"), TEXT("Chorizite")};
	return Names;
}

TArray<TPair<FString, TArray<int32>>> ComponentGroups(const FPersonalUISpellsSnapshot& S)
{
	TArray<TPair<FString, TArray<int32>>> Groups;
	int32 LastType = MIN_int32;
	for (int32 I = 0; I < S.Components.Num(); ++I)
	{
		const int32 Type = S.Components[I].Type >= 1 && S.Components[I].Type <= 7 ? S.Components[I].Type : 0;
		if (Groups.Num() == 0 || Type != LastType)
		{
			LastType = Type;
			Groups.Emplace(GroupName(Type), TArray<int32>());
		}
		Groups.Last().Value.Add(I);
	}
	return Groups;
}

FKeep PlanKeep(const FString& Text, int32 Current, int32 Limit)
{
	// As retail's HandleComponentCommitted: the number in the field, 0 to the component's limit; sent only when it changes.
	FString Digits;
	for (const TCHAR C : Text)
	{
		if (FChar::IsDigit(C))
		{
			Digits.AppendChar(C);
		}
	}
	FKeep K;
	K.Amount = Digits.IsEmpty() ? 0 : FMath::Clamp(FCString::Atoi(*Digits.Left(6)), 0, Limit);
	K.bSend = K.Amount != Current;
	return K;
}

FString KeepText(int32 Amount)
{
	return FString::FromInt(FMath::Max(0, Amount));
}

// --- The Action Deck -----------------------------------------------------------------------------------------------------

TArray<int32> DeckOrder(bool bFourthRow)
{
	TArray<int32> Order;
	TArray<int32> DataRows = {2, 1, 0};
	if (bFourthRow)
	{
		DataRows.Add(3);
	}
	for (const int32 Row : DataRows)
	{
		for (int32 Column = 0; Column < DeckColumns; ++Column)
		{
			Order.Add(Row * DeckColumns + Column);
		}
	}
	return Order;
}

int32 FirstEmptySlot(bool bFourthRow, TFunctionRef<bool(int32 Index)> IsEmpty)
{
	for (const int32 Index : DeckOrder(bFourthRow))
	{
		if (IsEmpty(Index))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FString DeckSlotWords(int32 Index, bool bFourthRow)
{
	const int32 Position = DeckOrder(bFourthRow).IndexOfByKey(Index);
	if (Position == INDEX_NONE)
	{
		return FString::Printf(TEXT("slot %d (not shown)"), Index);
	}
	return FString::Printf(TEXT("row %d from the bottom, slot %d from the left (deck slot %d)"), Position / DeckColumns + 1, Position % DeckColumns + 1, Index);
}

// --- Reading -------------------------------------------------------------------------------------------------------------

void AddCarried(TMap<int32, int32>& Carried, const TArray<FACEWorldObject>& PackItems)
{
	for (const FACEWorldObject& Item : PackItems)
	{
		if (Item.WeenieClassId != 0)
		{
			Carried.FindOrAdd(Item.WeenieClassId) += FMath::Max(1, Item.StackSize);
		}
	}
}

void Read(const FSource& Source, FPersonalUISpellsSnapshot& Out)
{
	Out = FPersonalUISpellsSnapshot();
	Out.bValid = true;
	Out.Filters = Source.Filters;
	Out.KindFilters = Source.KindFilters;
	TSet<int32> Seen;
	for (const int32 Id : Source.Known)
	{
		if (Id <= 0 || Seen.Contains(Id))
		{
			continue;
		}
		Seen.Add(Id);
		FPersonalUISpell Spell;
		Spell.Id = Id;
		if (!Source.SpellInfo || !Source.SpellInfo(Id, Spell.Name, Spell.School, Spell.Level, Spell.Order) || Spell.Name.IsEmpty())
		{
			// As retail's row when the DAT has no name.
			Spell.Name = FString::Printf(TEXT("Spell %d"), Id);
		}
		Spell.Kinds = Source.SpellKinds ? Source.SpellKinds(Id) : 0;
		Out.Spells.Add(MoveTemp(Spell));
	}
	Sort(Out.Spells);
	// Only the listed components, in the list's order (stage E2 1b), each with its DAT entry (weenie class, type, icon).
	for (const FString& Name : ListedComponents())
	{
		const FComponentInfo* Found = Source.Components.FindByPredicate([&Name](const FComponentInfo& Each) { return Each.Name == Name && Each.Wcid != 0; });
		if (!Found)
		{
			continue;
		}
		const FComponentInfo& Info = *Found;
		FPersonalUIComponent C;
		C.Wcid = Info.Wcid;
		C.Name = Info.Name;
		C.Type = Info.Type;
		C.IconDid = Info.IconDid;
		C.Held = Source.Carried.FindRef(Info.Wcid);
		C.Keep = Source.Desired.FindRef(Info.Wcid);
		Out.Components.Add(MoveTemp(C));
	}
}
}
