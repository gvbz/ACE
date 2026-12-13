// New interface, after-merge build 4a: the element changer's table (PersonalUIShortcutElements.h).
#include "Personal/UI/PersonalUIShortcutElements.h"
#include "ACEDatSubsystem.h"
#include "Personal/UI/PersonalUIHud.h"
#include "ACEClientSubsystem.h"
#include "Engine/GameInstance.h"

namespace PersonalUIShortcutElementsData
{
	using namespace PersonalUIShortcutElements;

	struct FState
	{
		TOptional<TArray<FSpellFacts>> TestSpells;
		bool bTestBuilt = false;
		FTable Test;
		FTable Dat;
		bool bDatBuilt = false;
		double NextTry = 0.0;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	/** The first category of each form's seven, by form (Bolt and Arc both Missile). */
	constexpr uint32 FormBase[NumForms] = {117, 117, 243, 207, 131, 138, 222, 229, 236};
	/** A category's offset in its form (acid, bludgeon, cold, electric, fire, pierce, slash) to the changers' element. */
	constexpr int32 OffsetElement[Count] = {Acid, Bludgeon, Frost, Lightning, Fire, Pierce, Slash};
}

namespace PersonalUIShortcutElements
{
using namespace PersonalUIShortcutElementsData;

const TCHAR* Name(int32 Element)
{
	static const TCHAR* const Names[Count] = {TEXT("Fire"), TEXT("Frost"), TEXT("Acid"), TEXT("Lightning"), TEXT("Pierce"), TEXT("Bludgeon"), TEXT("Slash")};
	return Element >= 0 && Element < Count ? Names[Element] : TEXT("");
}

int32 FromName(const FString& InName)
{
	const FString N = InName.TrimStartAndEnd().ToLower();
	for (int32 E = 0; E < Count; ++E)
	{
		if (N == FString(Name(E)).ToLower())
		{
			return E;
		}
	}
	if (N == TEXT("cold")) return Frost;
	if (N == TEXT("electric")) return Lightning;
	if (N == TEXT("piercing")) return Pierce;
	if (N == TEXT("bludgeoning")) return Bludgeon;
	if (N == TEXT("slashing") || N == TEXT("blade")) return Slash;
	return INDEX_NONE;
}

const TCHAR* FormName(int32 Form)
{
	static const TCHAR* const Names[NumForms] = {TEXT("bolt"), TEXT("arc"), TEXT("streak"), TEXT("volley"), TEXT("blast"), TEXT("burst"), TEXT("ring"), TEXT("wall"), TEXT("strike")};
	return Form >= 0 && Form < NumForms ? Names[Form] : TEXT("");
}

bool FormOfCategory(uint32 Category, int32& OutForm, int32& OutElement)
{
	OutForm = INDEX_NONE;
	OutElement = INDEX_NONE;
	for (int32 F = 0; F < NumForms; ++F)
	{
		// Arc shares Bolt's categories (the name tells it).
		if (F == Arc)
		{
			continue;
		}
		if (Category >= FormBase[F] && Category < FormBase[F] + uint32(Count))
		{
			OutForm = F;
			OutElement = OffsetElement[Category - FormBase[F]];
			return true;
		}
	}
	return false;
}

bool IsArcName(const FString& SpellName)
{
	TArray<FString> Words;
	SpellName.ParseIntoArrayWS(Words);
	for (const FString& W : Words)
	{
		if (W.Equals(TEXT("Arc"), ESearchCase::CaseSensitive))
		{
			return true;
		}
	}
	return false;
}

FTable Build(const TArray<FSpellFacts>& Spells)
{
	FTable T;
	TArray<FSpellFacts> Sorted = Spells;
	Sorted.Sort([](const FSpellFacts& A, const FSpellFacts& B) { return A.Id < B.Id; });
	for (const FSpellFacts& S : Sorted)
	{
		int32 Form = INDEX_NONE, Element = INDEX_NONE;
		if (S.Id <= 0 || S.School != WarSchool || S.Level < 1 || S.Level > 8 || !FormOfCategory(S.Category, Form, Element))
		{
			continue;
		}
		bool bListedArc = false;
		for (const int32 Listed : ArcsWithoutTheWord)
		{
			bListedArc |= Listed == S.Id;
		}
		if (Form == Bolt && (IsArcName(S.Name) || bListedArc))
		{
			Form = Arc;
		}
		T.Places.Add(S.Id, {Form, Element, S.Level});
		T.Facts.Add(S.Id, S);
		const FIntVector Key(Form, S.Level, Element);
		T.All.FindOrAdd(Key).Add(S.Id);
		// Sorted by id: the first one found is the lowest (the own short list is never switched to).
		bool bNever = false;
		for (const int32 Never : NeverSwitchedTo)
		{
			bNever |= Never == S.Id;
		}
		if (!bNever && !T.Spells.Contains(Key))
		{
			T.Spells.Add(Key, S.Id);
		}
		if (Form == Bolt && S.Level == 1 && !T.Icons[Element])
		{
			T.Icons[Element] = S.Icon;
		}
	}
	return T;
}

TArray<FSpellFacts> ReadSpells(UACEDatSubsystem* Dat)
{
	TArray<FSpellFacts> Out;
	if (!Dat)
	{
		return Out;
	}
	for (int32 Id = 1; Id <= MaxProbeId; ++Id)
	{
		uint32 School = 0, Power = 0, Category = 0, Flags = 0;
		double Duration = 0.0;
		int32 Form = INDEX_NONE, Element = INDEX_NONE;
		if (!Dat->TryGetPluginSpellInfo(uint32(Id), School, Power, Category, Flags, Duration) || School != WarSchool || !FormOfCategory(Category, Form, Element))
		{
			continue;
		}
		FSpellFacts F;
		F.Id = Id;
		F.School = School;
		F.Category = Category;
		uint32 LevelSchool = 0, Level = 0;
		Dat->TryGetSpellSchoolAndLevel(uint32(Id), LevelSchool, Level);
		F.Level = int32(Level);
		Dat->TryGetSpellInfo(uint32(Id), F.Name, F.Icon);
		Out.Add(MoveTemp(F));
	}
	return Out;
}

const FTable& Table()
{
	FState& S = State();
	if (S.TestSpells.IsSet())
	{
		if (!S.bTestBuilt)
		{
			S.Test = Build(S.TestSpells.GetValue());
			S.bTestBuilt = true;
		}
		return S.Test;
	}
	if (!S.bDatBuilt && FPlatformTime::Seconds() >= S.NextTry)
	{
		// Read once the DAT is loaded; before that, tried again at most once a second.
		S.NextTry = FPlatformTime::Seconds() + 1.0;
		UACEClientSubsystem* C = PersonalUIHud::Client();
		UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
		const TArray<FSpellFacts> Spells = ReadSpells(Dat);
		if (Spells.Num())
		{
			S.Dat = Build(Spells);
			S.bDatBuilt = true;
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: Shortcut Bars element changer: %d war spells of the seven elements at levels 1 to 8, %d forms and levels"),
				S.Dat.Places.Num(), S.Dat.Spells.Num());
		}
	}
	return S.Dat;
}

void SetSpellsForTests(TOptional<TArray<FSpellFacts>> Spells)
{
	FState& S = State();
	S.TestSpells = MoveTemp(Spells);
	S.bTestBuilt = false;
	S.Test = FTable();
}

bool PlaceOf(const FTable& T, int32 SpellId, FPlace& Out)
{
	if (const FPlace* P = T.Places.Find(SpellId))
	{
		Out = *P;
		return true;
	}
	return false;
}

int32 SpellAt(const FTable& T, int32 Form, int32 Level, int32 Element)
{
	const int32* Found = T.Spells.Find(FIntVector(Form, Level, Element));
	return Found ? *Found : 0;
}

int32 Counterpart(const FTable& T, int32 SpellId, int32 Element)
{
	FPlace P;
	if (!PlaceOf(T, SpellId, P) || Element < 0 || Element >= Count)
	{
		return 0;
	}
	if (P.Element == Element)
	{
		return SpellId;
	}
	return SpellAt(T, P.Form, P.Level, Element);
}

int32 CommonElement(const FTable& T, const TArray<int32>& SpellIds)
{
	int32 Common = INDEX_NONE;
	for (const int32 Id : SpellIds)
	{
		FPlace P;
		if (!PlaceOf(T, Id, P))
		{
			continue;
		}
		if (Common != INDEX_NONE && Common != P.Element)
		{
			return INDEX_NONE;
		}
		Common = P.Element;
	}
	return Common;
}
}
