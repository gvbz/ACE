// New interface, Autopack: the rules, the character's list and the run's plan (PersonalUIAutopack.h).
#include "Personal/UI/PersonalUIAutopack.h"
#include "ACEClientSubsystem.h"
#include "ACETypes.h"
#include "Engine/GameInstance.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/PersonalObjectClass.h"
#include "Personal/UI/PersonalUIHud.h"
#include "UI/ACERetailObjectNames.h"

namespace PersonalUIAutopackData
{
	using namespace PersonalUIAutopack;
	const TCHAR* const SectionName = TEXT("Autopack");

	/** Each body part's coverage bits: its under layer (where it has one) and its outer layer. */
	const uint32 PartBits[NumBodyParts] = {
		ACECoverageMask::Head,
		ACECoverageMask::UnderwearChest | ACECoverageMask::OuterwearChest,
		ACECoverageMask::UnderwearAbdomen | ACECoverageMask::OuterwearAbdomen,
		ACECoverageMask::UnderwearUpperArms | ACECoverageMask::OuterwearUpperArms,
		ACECoverageMask::UnderwearLowerArms | ACECoverageMask::OuterwearLowerArms,
		ACECoverageMask::Hands,
		ACECoverageMask::UnderwearUpperLegs | ACECoverageMask::OuterwearUpperLegs,
		ACECoverageMask::UnderwearLowerLegs | ACECoverageMask::OuterwearLowerLegs,
		ACECoverageMask::Feet,
	};

	const int64 SlotMasks[NumEquipSlots] = {
		ACEEquipMask::NeckWear,
		ACEEquipMask::WristWearLeft | ACEEquipMask::WristWearRight,
		ACEEquipMask::FingerWearLeft | ACEEquipMask::FingerWearRight,
		ACEEquipMask::TrinketOne,
		ACEEquipMask::Cloak,
		ACEEquipMask::MeleeWeapon,
		ACEEquipMask::MissileWeapon,
		ACEEquipMask::MissileAmmo,
		ACEEquipMask::Held,
		ACEEquipMask::Shield,
		ACEEquipMask::TwoHanded,
		ACEEquipMask::SigilOne,
		ACEEquipMask::SigilTwo,
		ACEEquipMask::SigilThree,
	};

	struct FHub
	{
		TArray<FRule> Rules;
		int32 ReadSerial = -1;
		bool bMemoryOnly = false;
		int32 Serial = 0;
		int32 Selected = INDEX_NONE;
		TFunction<bool(int32, FItem&)> TestItems;
	};

	FHub& Hub()
	{
		static FHub H;
		return H;
	}

	TArray<FRule>& Current()
	{
		FHub& H = Hub();
		if (H.bMemoryOnly)
		{
			return H.Rules;
		}
		const int32 Serial = PersonalUIHud::ChatStateSerial();
		if (H.ReadSerial != Serial)
		{
			H.ReadSerial = Serial;
			H.Rules = FromJson(PersonalUIHud::CharacterSection(SectionName));
			H.Selected = INDEX_NONE;
			++H.Serial;
		}
		return H.Rules;
	}

	void Changed(const FString& What, const TCHAR* Why)
	{
		FHub& H = Hub();
		++H.Serial;
		if (!H.bMemoryOnly)
		{
			PersonalUIHud::SetCharacterSection(SectionName, ToJson(H.Rules));
		}
		Log(FString::Printf(TEXT("%s (%s)"), *What, Why ? Why : TEXT("")));
	}

	bool ChoiceMatches(const FString& InChoice, const FString& Text)
	{
		FString Choice = InChoice;
		const bool bStart = Choice.StartsWith(TEXT("^"));
		if (bStart)
		{
			Choice.RightChopInline(1);
		}
		const bool bEnd = Choice.EndsWith(TEXT("$"));
		if (bEnd)
		{
			Choice.LeftChopInline(1);
		}
		if (Choice.IsEmpty())
		{
			return false;
		}
		if (bStart && bEnd)
		{
			return Text.Equals(Choice, ESearchCase::CaseSensitive);
		}
		if (bStart)
		{
			return Text.StartsWith(Choice, ESearchCase::CaseSensitive);
		}
		if (bEnd)
		{
			return Text.EndsWith(Choice, ESearchCase::CaseSensitive);
		}
		return Text.Contains(Choice, ESearchCase::CaseSensitive);
	}

	FString BitNames(uint32 Bits, int32 Count, const TCHAR* (*Name)(int32))
	{
		TArray<FString> Names;
		for (int32 I = 0; I < Count; ++I)
		{
			if (Bits & (1u << I))
			{
				Names.Add(Name(I));
			}
		}
		return FString::Join(Names, TEXT(", "));
	}

	const TCHAR* TestKey(ETest Test)
	{
		static const TCHAR* const Keys[] = {TEXT("matches"), TEXT("is"), TEXT("includes"), TEXT("atLeast"), TEXT("atMost")};
		return Keys[FMath::Clamp(int32(Test), 0, 4)];
	}
	const TCHAR* FieldKey(EField Field)
	{
		static const TCHAR* const Keys[NumFields] = {TEXT("name"), TEXT("inscription"), TEXT("class"), TEXT("coverage"), TEXT("equipSlot"), TEXT("material"), TEXT("value")};
		return Keys[FMath::Clamp(int32(Field), 0, NumFields - 1)];
	}
}

namespace PersonalUIAutopack
{
using namespace PersonalUIAutopackData;

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Autopack %s"), *Text);
}

FString PackName(int32 Pack)
{
	return Pack <= 0 ? FString(TEXT("Main Pack")) : FString::Printf(TEXT("Pack %d"), FMath::Min(Pack, NumPacks - 1));
}

const TCHAR* FieldName(EField Field)
{
	static const TCHAR* const Names[NumFields] = {TEXT("Name"), TEXT("Inscription"), TEXT("Object Class"), TEXT("Coverage"), TEXT("Equip Slot"), TEXT("Material"), TEXT("Value")};
	return Names[FMath::Clamp(int32(Field), 0, NumFields - 1)];
}

const TCHAR* TestName(ETest Test)
{
	static const TCHAR* const Names[] = {TEXT("matches"), TEXT("is"), TEXT("includes"), TEXT("at least"), TEXT("at most")};
	return Names[FMath::Clamp(int32(Test), 0, 4)];
}

TArray<ETest> TestsOf(EField Field)
{
	switch (Field)
	{
	case EField::Name:
	case EField::Inscription: return {ETest::Matches};
	case EField::ObjectClass:
	case EField::Material: return {ETest::Is};
	case EField::Coverage:
	case EField::EquipSlot: return {ETest::Is, ETest::Includes};
	case EField::Value: return {ETest::AtLeast, ETest::AtMost};
	}
	return {ETest::Is};
}

const TCHAR* BodyPartName(int32 Part)
{
	static const TCHAR* const Names[NumBodyParts] = {TEXT("Head"), TEXT("Chest"), TEXT("Abdomen"), TEXT("Upper Arms"), TEXT("Lower Arms"), TEXT("Hands"), TEXT("Upper Legs"), TEXT("Lower Legs"), TEXT("Feet")};
	return Names[FMath::Clamp(Part, 0, NumBodyParts - 1)];
}

uint32 BodyPartsOf(uint32 Coverage)
{
	uint32 Out = 0;
	for (int32 I = 0; I < NumBodyParts; ++I)
	{
		if (Coverage & PartBits[I])
		{
			Out |= 1u << I;
		}
	}
	return Out;
}

bool IsKnownCoverage(uint32 Coverage)
{
	uint32 Known = 0;
	for (const uint32 B : PartBits)
	{
		Known |= B;
	}
	return Coverage != 0 && (Coverage & ~Known) == 0;
}

const TCHAR* EquipSlotName(int32 Slot)
{
	static const TCHAR* const Names[NumEquipSlots] = {TEXT("Necklace"), TEXT("Bracelet"), TEXT("Ring"), TEXT("Trinket"), TEXT("Cloak"), TEXT("Melee Weapon"), TEXT("Missile Weapon"),
		TEXT("Ammunition"), TEXT("Held"), TEXT("Shield"), TEXT("Two-Handed"), TEXT("Blue Aetheria"), TEXT("Yellow Aetheria"), TEXT("Red Aetheria")};
	return Names[FMath::Clamp(Slot, 0, NumEquipSlots - 1)];
}

int64 EquipSlotMask(int32 Slot)
{
	return SlotMasks[FMath::Clamp(Slot, 0, NumEquipSlots - 1)];
}

uint32 EquipSlotsOf(int64 Locations)
{
	uint32 Out = 0;
	for (int32 I = 0; I < NumEquipSlots; ++I)
	{
		if (Locations & SlotMasks[I])
		{
			Out |= 1u << I;
		}
	}
	return Out;
}

bool IsKnownEquipMask(int64 Locations)
{
	int64 Known = 0;
	for (const int64 M : SlotMasks)
	{
		Known |= M;
	}
	return Locations != 0 && (Locations & ~Known) == 0;
}

FString MaterialName(int32 Material)
{
	return Material >= 1 && Material <= NumMaterials ? FString(ACERetailObjectNames::GetMaterialTypeName(uint32(Material))) : FString(TEXT("Unknown"));
}

TArray<int32> ClassNumbers()
{
	TArray<int32> Out;
	for (const EPersonalObjectClass C : PersonalObjectClass::Order())
	{
		Out.Add(PersonalObjectClass::Number(C));
	}
	return Out;
}

FString ClassName(int32 Class)
{
	return PersonalObjectClass::Name(PersonalObjectClass::FromNumber(Class));
}

FCondition MakeCondition(EField Field)
{
	FCondition C;
	C.Field = Field;
	C.Test = TestsOf(Field)[0];
	if (Field == EField::ObjectClass)
	{
		C.Number = ClassNumbers()[0];
	}
	else if (Field == EField::Material)
	{
		C.Number = 1;
	}
	return C;
}

FItem MakeItem(const FACEWorldObject& Object, const FACEAppraisalInfo* Appraisal)
{
	FItem Out;
	Out.Guid = Object.Guid;
	Out.Name = Object.Name;
	if (Appraisal)
	{
		Out.Inscription = Appraisal->Inscription;
	}
	Out.Class = PersonalObjectClass::Number(PersonalObjectClass::Classify(Object));
	// The coverage the create message gives; where it has none, the client's own rule from the equip mask (ACEInferClothingPriority).
	Out.Coverage = Object.bHasClothingPriority ? uint32(Object.ClothingPriority) : ACEInferClothingPriority(Object.ValidLocations, Object.ItemType);
	Out.ValidLocations = Object.ValidLocations;
	Out.Material = Object.MaterialType;
	Out.Value = Object.Value;
	return Out;
}

bool PatternMatches(const FString& Pattern, const FString& Text)
{
	TArray<FString> Choices;
	Pattern.ParseIntoArray(Choices, TEXT("|"), true);
	for (const FString& Choice : Choices)
	{
		if (ChoiceMatches(Choice, Text))
		{
			return true;
		}
	}
	return false;
}

bool ConditionMatches(const FCondition& C, const FItem& Item)
{
	switch (C.Field)
	{
	case EField::Name:
		return PatternMatches(C.Text, Item.Name);
	case EField::Inscription:
		// Only an item with an appraisal of this session; none is asked for.
		return Item.Inscription.IsSet() && PatternMatches(C.Text, Item.Inscription.GetValue());
	case EField::ObjectClass:
		return Item.Class == C.Number;
	case EField::Coverage:
	case EField::EquipSlot:
	{
		if (C.Bits == 0)
		{
			return false;
		}
		const uint32 Has = C.Field == EField::Coverage ? BodyPartsOf(Item.Coverage) : EquipSlotsOf(Item.ValidLocations);
		return C.Test == ETest::Includes ? (Has & C.Bits) == C.Bits : Has == C.Bits;
	}
	case EField::Material:
		return Item.Material != 0 && Item.Material == C.Number;
	case EField::Value:
		return C.Test == ETest::AtMost ? Item.Value <= C.Number : Item.Value >= C.Number;
	}
	return false;
}

bool RuleMatches(const FRule& Rule, const FItem& Item)
{
	if (Rule.Conditions.IsEmpty())
	{
		return false;
	}
	for (const FCondition& C : Rule.Conditions)
	{
		if (!ConditionMatches(C, Item))
		{
			return false;
		}
	}
	return true;
}

int32 FirstMatch(TConstArrayView<FRule> Rules, const FItem& Item)
{
	for (int32 I = 0; I < Rules.Num(); ++I)
	{
		if (Rules[I].bOn && RuleMatches(Rules[I], Item))
		{
			return I;
		}
	}
	return INDEX_NONE;
}

FString ConditionText(const FCondition& C)
{
	switch (C.Field)
	{
	case EField::Name: return TEXT("Name: ") + C.Text;
	case EField::Inscription: return TEXT("Inscription: ") + C.Text;
	case EField::ObjectClass: return TEXT("Class: ") + ClassName(C.Number);
	case EField::Coverage:
		return FString(TEXT("Coverage: ")) + (C.Test == ETest::Includes ? TEXT("includes ") : TEXT("")) + BitNames(C.Bits, NumBodyParts, &BodyPartName);
	case EField::EquipSlot:
		return FString(TEXT("Equip Slot: ")) + (C.Test == ETest::Includes ? TEXT("includes ") : TEXT("")) + BitNames(C.Bits, NumEquipSlots, &EquipSlotName);
	case EField::Material: return TEXT("Material: ") + MaterialName(C.Number);
	case EField::Value: return FString::Printf(TEXT("Value: %s %d"), TestName(C.Test), C.Number);
	}
	return FString();
}

FString MatchesText(const FRule& Rule)
{
	TArray<FString> Parts;
	for (const FCondition& C : Rule.Conditions)
	{
		Parts.Add(ConditionText(C));
	}
	return FString::Join(Parts, TEXT(" \u00B7 "));
}

FString WholeNamePattern(const FString& Name)
{
	return TEXT("^") + Name + TEXT("$");
}

FRule RuleFromItem(const FItem& Item, int32 Pack)
{
	FRule R;
	R.Name = Item.Name;
	R.Pack = FMath::Clamp(Pack, 0, NumPacks - 1);
	FCondition Name = MakeCondition(EField::Name);
	Name.Text = WholeNamePattern(Item.Name);
	R.Conditions.Add(Name);
	FCondition Class = MakeCondition(EField::ObjectClass);
	Class.Number = Item.Class;
	R.Conditions.Add(Class);
	if (const uint32 Parts = BodyPartsOf(Item.Coverage))
	{
		FCondition C = MakeCondition(EField::Coverage);
		C.Bits = Parts;
		R.Conditions.Add(C);
	}
	if (const uint32 Slots = EquipSlotsOf(Item.ValidLocations))
	{
		FCondition C = MakeCondition(EField::EquipSlot);
		C.Bits = Slots;
		R.Conditions.Add(C);
	}
	if (Item.Material >= 1 && Item.Material <= NumMaterials)
	{
		FCondition C = MakeCondition(EField::Material);
		C.Number = Item.Material;
		R.Conditions.Add(C);
	}
	return R;
}

TSharedRef<FJsonObject> ToJson(const TArray<FRule>& Rules)
{
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> List;
	for (const FRule& R : Rules)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetBoolField(TEXT("on"), R.bOn);
		O->SetStringField(TEXT("name"), R.Name);
		O->SetNumberField(TEXT("pack"), R.Pack);
		TArray<TSharedPtr<FJsonValue>> Conditions;
		for (const FCondition& C : R.Conditions)
		{
			TSharedRef<FJsonObject> CO = MakeShared<FJsonObject>();
			CO->SetStringField(TEXT("field"), FieldKey(C.Field));
			CO->SetStringField(TEXT("test"), TestKey(C.Test));
			if (C.Field == EField::Name || C.Field == EField::Inscription)
			{
				CO->SetStringField(TEXT("text"), C.Text);
			}
			else if (C.Field == EField::Coverage || C.Field == EField::EquipSlot)
			{
				CO->SetNumberField(TEXT("bits"), C.Bits);
			}
			else
			{
				CO->SetNumberField(TEXT("number"), C.Number);
			}
			Conditions.Add(MakeShared<FJsonValueObject>(CO));
		}
		O->SetArrayField(TEXT("conditions"), Conditions);
		List.Add(MakeShared<FJsonValueObject>(O));
	}
	J->SetArrayField(TEXT("rules"), List);
	return J;
}

TArray<FRule> FromJson(const TSharedPtr<FJsonObject>& J)
{
	TArray<FRule> Out;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!J.IsValid() || !J->TryGetArrayField(TEXT("rules"), List))
	{
		return Out;
	}
	for (const TSharedPtr<FJsonValue>& V : *List)
	{
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (!V.IsValid() || !V->TryGetObject(O) || Out.Num() >= MaxRules)
		{
			continue;
		}
		FRule R;
		(*O)->TryGetBoolField(TEXT("on"), R.bOn);
		(*O)->TryGetStringField(TEXT("name"), R.Name);
		int32 Pack = 0;
		(*O)->TryGetNumberField(TEXT("pack"), Pack);
		R.Pack = FMath::Clamp(Pack, 0, NumPacks - 1);
		const TArray<TSharedPtr<FJsonValue>>* Conditions = nullptr;
		if ((*O)->TryGetArrayField(TEXT("conditions"), Conditions))
		{
			for (const TSharedPtr<FJsonValue>& CV : *Conditions)
			{
				const TSharedPtr<FJsonObject>* CO = nullptr;
				FString Field, Test;
				if (!CV.IsValid() || !CV->TryGetObject(CO) || !(*CO)->TryGetStringField(TEXT("field"), Field) || R.Conditions.Num() >= MaxConditions)
				{
					continue;
				}
				int32 F = INDEX_NONE;
				for (int32 I = 0; I < NumFields; ++I)
				{
					if (Field == FieldKey(EField(I)))
					{
						F = I;
					}
				}
				if (F == INDEX_NONE)
				{
					continue;
				}
				FCondition C = MakeCondition(EField(F));
				(*CO)->TryGetStringField(TEXT("test"), Test);
				for (const ETest T : TestsOf(C.Field))
				{
					if (Test == TestKey(T))
					{
						C.Test = T;
					}
				}
				(*CO)->TryGetStringField(TEXT("text"), C.Text);
				(*CO)->TryGetNumberField(TEXT("number"), C.Number);
				double Bits = 0.0;
				if ((*CO)->TryGetNumberField(TEXT("bits"), Bits))
				{
					C.Bits = uint32(Bits);
				}
				R.Conditions.Add(C);
			}
		}
		Out.Add(MoveTemp(R));
	}
	return Out;
}

// --- The run's plan ---------------------------------------------------------------------------------------------------------------

int32 PackGuid(const FPersonalUIBackpackSnapshot& Snapshot, int32 Pack)
{
	if (!Snapshot.bValid || Snapshot.Packs.IsEmpty())
	{
		return 0;
	}
	if (Pack <= 0)
	{
		return Snapshot.Packs[0].Guid;
	}
	int32 N = 0;
	for (int32 I = 1; I < Snapshot.Packs.Num(); ++I)
	{
		if (!Snapshot.Packs[I].bFocus && ++N == Pack)
		{
			return Snapshot.Packs[I].Guid;
		}
	}
	return 0;
}

int32 PackNumber(const FPersonalUIBackpackSnapshot& Snapshot, int32 Guid)
{
	for (int32 P = 0; P < NumPacks; ++P)
	{
		if (const int32 G = PackGuid(Snapshot, P); G != 0 && G == Guid)
		{
			return P;
		}
	}
	return INDEX_NONE;
}

FRunPlan PlanRun(const FPersonalUIBackpackSnapshot& Snapshot, const PersonalUIBackpack::FOpenPacks& State, TConstArrayView<FRule> Rules, TFunctionRef<bool(int32 Guid, FItem& Out)> ItemOf)
{
	using namespace PersonalUIBackpack;
	FRunPlan Out;
	Out.Plan.Series = ESeries::Move;
	if (!Snapshot.bValid)
	{
		return Out;
	}
	// Room in each pack as the moves go (an item that leaves makes room for one that comes later), and the slot at its end.
	TMap<int32, int32> Room, Count;
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		if (!Pack.bFocus)
		{
			Room.Add(Pack.Guid, FMath::Max(0, Pack.Slots - Pack.Items.Num()));
			Count.Add(Pack.Guid, Pack.Items.Num());
		}
	}
	for (const int32 Guid : PackedItems(Snapshot))
	{
		const FItemPlace Place = FindItem(Snapshot, Guid);
		const FPersonalUIBackpackPack* From = Place.IsValid() ? Snapshot.FindPack(Place.Pack) : nullptr;
		if (!From || From->bFocus)
		{
			continue;
		}
		++Out.Items;
		FItem Item;
		if (!ItemOf(Guid, Item))
		{
			continue;
		}
		const int32 Rule = FirstMatch(Rules, Item);
		if (Rule == INDEX_NONE)
		{
			continue;
		}
		const int32 To = PackGuid(Snapshot, Rules[Rule].Pack);
		if (To == Place.Pack)
		{
			continue;
		}
		const FString What = FString::Printf(TEXT("%08X '%s' by rule %d '%s' to %s"), uint32(Guid), *Item.Name, Rule + 1, *Rules[Rule].Name, *PackName(Rules[Rule].Pack));
		if (IsProtected(Snapshot, State, Guid))
		{
			++Out.Protected;
			Out.Lines.Add(What + TEXT(": protected, stays"));
			continue;
		}
		if (To == 0)
		{
			++Out.NoPack;
			Out.Lines.Add(What + TEXT(": no such pack, stays"));
			continue;
		}
		int32& ToRoom = Room.FindOrAdd(To);
		if (ToRoom <= 0)
		{
			++Out.Full;
			Out.Lines.Add(What + TEXT(": the pack is full, stays"));
			continue;
		}
		--ToRoom;
		++Room.FindOrAdd(Place.Pack);
		FStep Step;
		Step.Kind = EStepKind::Move;
		Step.Item = Guid;
		Step.Target = To;
		Step.Placement = Count.FindOrAdd(To)++;
		--Count.FindOrAdd(Place.Pack);
		Out.Plan.Steps.Add(Step);
		Out.Lines.Add(What);
	}
	return Out;
}

// --- The hub --------------------------------------------------------------------------------------------------------------------

const TArray<FRule>& Rules()
{
	return Current();
}

int32 Serial()
{
	Current();
	return Hub().Serial;
}

int32 AddRule(const FRule& Rule, int32 After, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	if (L.Num() >= MaxRules)
	{
		return INDEX_NONE;
	}
	const int32 At = L.IsValidIndex(After) ? After + 1 : L.Num();
	FRule R = Rule;
	R.Pack = FMath::Clamp(R.Pack, 0, NumPacks - 1);
	if (R.Conditions.Num() > MaxConditions)
	{
		R.Conditions.SetNum(MaxConditions);
	}
	L.Insert(MoveTemp(R), At);
	Changed(FString::Printf(TEXT("rule %d '%s' added"), At + 1, *L[At].Name), Why);
	return At;
}

int32 NewRule(int32 After, const TCHAR* Why)
{
	FRule R;
	R.Name = TEXT("New Rule");
	R.Pack = 0;
	return AddRule(R, After, Why);
}

bool DeleteRule(int32 Index, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	if (!L.IsValidIndex(Index))
	{
		return false;
	}
	const FString Name = L[Index].Name;
	L.RemoveAt(Index);
	Changed(FString::Printf(TEXT("rule %d '%s' deleted"), Index + 1, *Name), Why);
	return true;
}

int32 MoveRule(int32 Index, int32 By, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	const int32 To = Index + By;
	if (!L.IsValidIndex(Index) || !L.IsValidIndex(To) || By == 0)
	{
		return INDEX_NONE;
	}
	L.Swap(Index, To);
	Changed(FString::Printf(TEXT("rule '%s' moved from %d to %d"), *L[To].Name, Index + 1, To + 1), Why);
	return To;
}

bool SetRuleOn(int32 Index, bool bOn, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	if (!L.IsValidIndex(Index) || L[Index].bOn == bOn)
	{
		return false;
	}
	L[Index].bOn = bOn;
	Changed(FString::Printf(TEXT("rule %d '%s' %s"), Index + 1, *L[Index].Name, bOn ? TEXT("on") : TEXT("off")), Why);
	return true;
}

bool SetRuleName(int32 Index, const FString& Name, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	if (!L.IsValidIndex(Index) || L[Index].Name == Name)
	{
		return false;
	}
	L[Index].Name = Name;
	Changed(FString::Printf(TEXT("rule %d named '%s'"), Index + 1, *Name), Why);
	return true;
}

bool SetRulePack(int32 Index, int32 Pack, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	Pack = FMath::Clamp(Pack, 0, NumPacks - 1);
	if (!L.IsValidIndex(Index) || L[Index].Pack == Pack)
	{
		return false;
	}
	L[Index].Pack = Pack;
	Changed(FString::Printf(TEXT("rule %d to %s"), Index + 1, *PackName(Pack)), Why);
	return true;
}

bool AddCondition(int32 Index, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	if (!L.IsValidIndex(Index) || L[Index].Conditions.Num() >= MaxConditions)
	{
		return false;
	}
	L[Index].Conditions.Add(MakeCondition(EField::Name));
	Changed(FString::Printf(TEXT("rule %d: condition %d added"), Index + 1, L[Index].Conditions.Num()), Why);
	return true;
}

bool RemoveCondition(int32 Index, int32 Condition, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	if (!L.IsValidIndex(Index) || !L[Index].Conditions.IsValidIndex(Condition))
	{
		return false;
	}
	L[Index].Conditions.RemoveAt(Condition);
	Changed(FString::Printf(TEXT("rule %d: condition %d removed"), Index + 1, Condition + 1), Why);
	return true;
}

bool SetCondition(int32 Index, int32 Condition, const FCondition& Value, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	if (!L.IsValidIndex(Index) || !L[Index].Conditions.IsValidIndex(Condition) || L[Index].Conditions[Condition] == Value)
	{
		return false;
	}
	FCondition V = Value;
	if (!TestsOf(V.Field).Contains(V.Test))
	{
		V.Test = TestsOf(V.Field)[0];
	}
	L[Index].Conditions[Condition] = V;
	Changed(FString::Printf(TEXT("rule %d: condition %d is '%s %s'"), Index + 1, Condition + 1, FieldName(V.Field), *ConditionText(V)), Why);
	return true;
}

int32 AppendRules(TConstArrayView<FRule> In, const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	int32 Added = 0;
	for (const FRule& R : In)
	{
		if (L.Num() >= MaxRules)
		{
			break;
		}
		L.Add(R);
		++Added;
	}
	if (Added > 0)
	{
		Changed(FString::Printf(TEXT("%d rules added at the end"), Added), Why);
	}
	return Added;
}

void ClearRules(const TCHAR* Why)
{
	TArray<FRule>& L = Current();
	if (L.Num() > 0)
	{
		L.Reset();
		Hub().Selected = INDEX_NONE;
		Changed(TEXT("every rule deleted"), Why);
	}
}

bool AnyRuleOn()
{
	return Current().ContainsByPredicate([](const FRule& R) { return R.bOn; });
}

int32 SelectedRule()
{
	Current();
	return Hub().Selected;
}

void SetSelectedRule(int32 Index)
{
	Current();
	Hub().Selected = Index;
}

bool ItemOf(int32 Guid, FItem& Out)
{
	if (Hub().TestItems)
	{
		return Hub().TestItems(Guid, Out);
	}
	UACEClientSubsystem* Client = PersonalUITargetBar::Client();
	FACEWorldObject Object;
	if (!Client || !Client->GetWorldObject(Guid, Object))
	{
		return false;
	}
	// The appraisals of this session: the plugin host keeps every appraisal the client gets (ObserveAppraisal), until the character
	// changes or the object goes.
	const UGameInstance* GI = Client->GetGameInstance();
	const UACEPluginSubsystem* Plugins = GI ? GI->GetSubsystem<UACEPluginSubsystem>() : nullptr;
	const FACEAppraisalInfo* Appraisal = Plugins ? Plugins->GetPluginAppraisals().Find(Guid) : nullptr;
	Out = MakeItem(Object, Appraisal && Appraisal->bSuccess ? Appraisal : nullptr);
	return true;
}

void SetItemSourceForTests(TFunction<bool(int32 Guid, FItem& Out)> Source)
{
	Hub().TestItems = MoveTemp(Source);
}

void ResetForTests()
{
	FHub& H = Hub();
	const int32 Serial = H.Serial + 1;
	H = FHub();
	H.bMemoryOnly = true;
	H.Serial = Serial;
}

void ReloadState()
{
	FHub& H = Hub();
	H.bMemoryOnly = false;
	H.ReadSerial = -1;
	Current();
}

FString Describe()
{
	const TArray<FRule>& L = Current();
	int32 On = 0;
	for (const FRule& R : L)
	{
		On += R.bOn ? 1 : 0;
	}
	return FString::Printf(TEXT("%d rules (%d on), rule %d selected"), L.Num(), On, Hub().Selected + 1);
}
}
