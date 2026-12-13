#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "Engine/GameInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalUIAutoBuffPlan.h"
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "Personal/UI/PersonalUISpellsModel.h"
#include "UObject/StrongObjectPtr.h"

/**
 * Plan 51 (gvbz, 2026-12-13): Auto Buff's planner (PersonalUIAutoBuffPlan.h) against the game's spell table and against made-up
 * characters. The slot, the run, the added list, Summon and the pictures are in PersonalUIShortcutBarsTests.cpp.
 */
namespace PersonalUIAutoBuffTests
{
	namespace P = PersonalUIAutoBuffPlan;
	namespace BS = PersonalUIBuffSequence;

	UACEDatSubsystem* LoadDat(FAutomationTestBase& Test, TStrongObjectPtr<UACEDatSubsystem>& Owner)
	{
		FString Dir = TEXT("C:/Turbine/Asheron's Call");
		FParse::Value(FCommandLine::Get(), TEXT("-RetailDatDir="), Dir);
		if (!FPaths::DirectoryExists(Dir))
		{
			Test.AddInfo(TEXT("DAT files not found: skipped."));
			return nullptr;
		}
		Owner.Reset(NewObject<UACEDatSubsystem>(NewObject<UGameInstance>()));
		return Test.TestTrue(TEXT("the DAT files load"), Owner->LoadDatDirectory(Dir)) ? Owner.Get() : nullptr;
	}

	/**
	 * The made-up spell table: id, school (2 Life, 3 Item, 4 Creature), category, power. Self spells (flags 0xC) of 1800 s; 16001 to 16002
	 * Impenetrability and 16201 a bane (cast at the character, flags 0x4); 6702 a heal of Healing Mastery's category with no duration.
	 */
	struct FRow
	{
		int32 Id;
		int32 School;
		int32 Category;
		int32 Power;
	};
	const TArray<FRow>& Rows()
	{
		static const TArray<FRow> T = {
			{4301, 4, 43, 1}, {4302, 4, 43, 100}, {4306, 4, 43, 250},
			{901, 4, 9, 50}, {1101, 4, 11, 50}, {5101, 4, 51, 50}, {4701, 4, 47, 50}, {4501, 4, 45, 50}, {4901, 4, 49, 50}, {64501, 4, 645, 50},
			{101, 4, 1, 1}, {102, 4, 1, 100}, {103, 4, 1, 200}, {104, 4, 1, 300},
			{301, 4, 3, 50}, {501, 4, 5, 50}, {701, 4, 7, 50},
			{3101, 4, 31, 50}, {6701, 4, 67, 50}, {6702, 4, 67, 60},
			{9301, 2, 93, 50}, {9501, 2, 95, 50}, {9701, 2, 97, 50}, {11501, 2, 115, 50}, {10101, 2, 101, 50}, {11301, 2, 113, 50},
			{16001, 3, 160, 50}, {16002, 3, 160, 150}, {16201, 3, 162, 50},
			{19501, 3, 195, 50}, {69501, 3, 695, 50}, {15601, 3, 156, 50}, {15401, 3, 154, 50}, {15201, 3, 152, 50}, {15801, 3, 158, 50},
		};
		return T;
	}

	BS::FSpell TestSpell(int32 Id)
	{
		BS::FSpell S;
		for (const FRow& R : Rows())
		{
			if (R.Id == Id)
			{
				S.bFound = true;
				S.School = R.School;
				S.Category = R.Category;
				S.Power = R.Power;
				const bool bArmor = R.Category == 160 || R.Category == 162;
				S.Flags = bArmor ? 0x4 : 0xC;
				// 6702: Heal Self in Healing Mastery's category (no duration): never a run's.
				S.Duration = Id == 6702 ? 0.0 : 1800.0;
			}
		}
		return S;
	}

	TArray<int32> AllIds()
	{
		TArray<int32> Out;
		for (const FRow& R : Rows())
		{
			Out.Add(R.Id);
		}
		return Out;
	}

	/** A character: every listed skill at Advancement 3 (or the class given) and Current. */
	TMap<int32, P::FSkill> Skills(std::initializer_list<TPair<int32, int32>> Current, std::initializer_list<int32> Untrained = {})
	{
		TMap<int32, P::FSkill> Out;
		for (const TPair<int32, int32>& C : Current)
		{
			Out.Add(C.Key, P::FSkill{3, C.Value});
		}
		for (const int32 U : Untrained)
		{
			Out.FindOrAdd(U).Advancement = 1;
		}
		return Out;
	}
}

// The planner against made-up characters (plan 51): which families, the level by the buffed skill less 30, the lower level, an untrained
// school left out, the order of the five groups (the added list is the run's, AutoBuffRun), the auras by the item held, the level asked
// again after the magic group raised the skill, a heal of a mastery's category and a fellowship spell never taken.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoBuffPlannerTest, "ACE.Personal.UI.AutoBuff.Planner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoBuffPlannerTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutoBuffTests;
	BS::SetSpellSourceForTests(&TestSpell);
	P::SetNameSourceForTests([](int32 Id) { return FString::Printf(TEXT("Spell %d"), Id); });
	ON_SCOPE_EXIT
	{
		BS::Reset();
		P::Reset();
	};
	P::FCharacter C;
	C.Known = AllIds();
	// Creature 31 at 180 (150 usable), Item 32 at 130 (100 usable), Life 33 untrained, War 34, Mana Conversion 16, Void 43 not listed;
	// Heavy Weapons 44 trained (its mastery, category 31); Healing 21 trained (Healing Mastery, category 67).
	C.Skills = Skills({{31, 180}, {32, 130}, {44, 10}, {21, 10}}, {33});
	C.Held = P::EHeld::Caster;
	const TArray<int32> Plan = P::Plan(C);
	// The magic group: Creature Enchantment Mastery at 100 (250 needs 280), Focus, Willpower, Item Enchantment Mastery (trained); not Mana
	// Conversion, Life, War or Void Magic Mastery (not trained). Then Strength at 100 (200 needs 230), Endurance, Coordination, Quickness,
	// the trained skills' masteries by skill id: Healing Mastery (21; the heal of its category at 60 is not taken) and Heavy Weapon Mastery
	// (44). Life is not trained: no regenerations, Armor or protections. Impenetrability at 50 (150 needs 180), the bane. The caster's
	// auras: Hermetic Link, Spirit Drinker, Defender.
	TestEqual(TEXT("the plan: which, at which level, in the five groups' order"), Plan,
		TArray<int32>({4302, 901, 1101, 4501, 102, 301, 701, 501, 6701, 3101, 16001, 16201, 19501, 69501, 15601}));
	// The margin: power 100 is cast with the buffed skill at 130, not at 129; then the next lower level.
	C.Skills = Skills({{31, 130}});
	TestEqual(TEXT("Creature at 130: Strength at 100"), P::LevelFor(P::FamilyOf(101), C), 102);
	C.Skills = Skills({{31, 129}});
	TestEqual(TEXT("Creature at 129: the next lower level known (power 1)"), P::LevelFor(P::FamilyOf(101), C), 101);
	C.Skills = Skills({{31, 30}});
	TestEqual(TEXT("Creature at 30: none (power 1 needs 31)"), P::LevelFor(P::FamilyOf(101), C), 0);
	C.Skills = Skills({{31, 999}});
	C.Known.Remove(104);
	TestEqual(TEXT("the highest known: 300 not known, 200"), P::LevelFor(P::FamilyOf(101), C), 103);
	C.Known = AllIds();
	// An untrained school: its families are left out.
	C.Skills = Skills({{31, 500}, {32, 500}, {33, 500}}, {32});
	const TArray<int32> NoItem = P::Plan(C);
	TestTrue(TEXT("Item Enchantment not trained: no banes, Impenetrability or auras"), !NoItem.Contains(16001) && !NoItem.Contains(16201) && !NoItem.Contains(19501)
		&& NoItem.Contains(9301) && NoItem.Contains(11501));
	// The order: the magic group first, the others, the armor, the auras.
	C.Skills = Skills({{31, 500}, {32, 500}, {33, 500}, {16, 500}, {34, 500}, {43, 500}});
	TestEqual(TEXT("every school trained: the order"), P::Plan(C), TArray<int32>({4306, 901, 1101, 5101, 4701, 4501, 4901, 64501, 104, 301, 701, 501, 9301, 9501, 9701, 11501, 10101,
		11301, 16002, 16201, 19501, 69501, 15601}));
	// The auras follow the item held.
	C.Held = P::EHeld::Weapon;
	const TArray<int32> Weapon = P::Plan(C);
	TestEqual(TEXT("a weapon held: Blood Drinker, Heart Seeker, Swift Killer, Defender last"), TArray<int32>(Weapon.GetData() + Weapon.Num() - 4, 4),
		TArray<int32>({15401, 15201, 15801, 15601}));
	C.Held = P::EHeld::None;
	TestFalse(TEXT("nothing held: no aura"), P::Plan(C).Contains(15601));
	// The level asked again: Creature Enchantment Mastery cast first raises Creature from 180 to 260: Strength is cast at 200 then.
	C.Skills = Skills({{31, 180}});
	TestEqual(TEXT("before: Strength at 100"), P::LevelFor(P::FamilyOf(102), C), 102);
	C.Skills = Skills({{31, 260}});
	TestEqual(TEXT("after the magic group: Strength at 200"), P::LevelFor(P::FamilyOf(102), C), 103);
	// A family is its category: an added spell of a family the planner casts is the same family.
	TestTrue(TEXT("one family per category"), P::FamilyOf(101) == P::FamilyOf(104) && !(P::FamilyOf(101) == P::FamilyOf(301)));
	TestEqual(TEXT("the stems of the game's names"), P::NameStemOf(TEXT("Incantation of Strength Self")) + TEXT("|") + P::NameStemOf(TEXT("Strength Self VI")) + TEXT("|")
		+ P::NameStemOf(TEXT("Might of the Lugians")), FString(TEXT("Strength Self|Strength Self|Might of the Lugians")));
	return true;
}

// Due and not due (plan 51; the built rule): none on, less than the limit left, a buff of the category at a higher power on, one at a
// lower power, an item's buff with no end; 20 minutes with Buff While Idle; a bane by its own record.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoBuffDueTest, "ACE.Personal.UI.AutoBuff.Due",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoBuffDueTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutoBuffTests;
	BS::SetSpellSourceForTests(&TestSpell);
	ON_SCOPE_EXIT { BS::Reset(); };
	const BS::FSpell Strength = BS::SpellOf(102);
	using FE = BS::FEnchantment;
	TestTrue(TEXT("none on: due"), BS::IsDue(Strength, {}, BS::LimitSeconds));
	TestTrue(TEXT("4 minutes left: due"), BS::IsDue(Strength, {FE{1, 100, 240.0}}, BS::LimitSeconds));
	TestFalse(TEXT("10 minutes left: not due"), BS::IsDue(Strength, {FE{1, 100, 600.0}}, BS::LimitSeconds));
	TestTrue(TEXT("10 minutes left, Buff While Idle's 20: due"), BS::IsDue(Strength, {FE{1, 100, 600.0}}, BS::IdleLimitSeconds));
	TestFalse(TEXT("a higher power of the category on: not due"), BS::IsDue(Strength, {FE{1, 300, 1500.0}}, BS::LimitSeconds));
	TestTrue(TEXT("a lower power on: due"), BS::IsDue(Strength, {FE{1, 1, 1500.0}}, BS::LimitSeconds));
	TestTrue(TEXT("another category on: due"), BS::IsDue(Strength, {FE{3, 300, 1500.0}}, BS::LimitSeconds));
	TestFalse(TEXT("an item's buff with no end: not due"), BS::IsDue(Strength, {FE{1, 100, -1.0}}, BS::LimitSeconds));
	const BS::FSpell Bane = BS::SpellOf(16201);
	TestTrue(TEXT("a bane: cast at the character, by its own record"), Bane.IsArmorBuff() && BS::IsItemDue(Bane, -1.0, BS::LimitSeconds) && !BS::IsItemDue(Bane, 1200.0, BS::LimitSeconds));
	return true;
}

// The game's spell table (client v179): the Regeneration family is there, with the group the Spellbook gives it; each family the planner
// casts, with its self spells by stem (the stems of one category tell whether a category is shared); Blackmoor's Favor's spell.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutoBuffSpellTableTest, "ACE.Personal.UI.AutoBuff.SpellTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutoBuffSpellTableTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutoBuffTests;
	TStrongObjectPtr<UACEDatSubsystem> Owner;
	UACEDatSubsystem* Dat = LoadDat(*this, Owner);
	if (!Dat)
	{
		return true;
	}
	BS::SetSpellSourceForTests([Dat](int32 Id) { return BS::SpellFrom(Dat, Id); });
	P::SetNameSourceForTests([Dat](int32 Id) { return P::NameFrom(Dat, Id); });
	ON_SCOPE_EXIT
	{
		BS::Reset();
		P::Reset();
	};
	TMap<FString, int32> ByName;
	TArray<int32> All;
	for (int32 Id = 1; Id < 7000; ++Id)
	{
		const FString Name = P::NameFrom(Dat, Id);
		if (!Name.IsEmpty())
		{
			All.Add(Id);
			if (!ByName.Contains(Name))
			{
				ByName.Add(Name, Id);
			}
		}
	}
	TestTrue(TEXT("the table has spells"), All.Num() > 1000);

	// Step 2: the Regeneration family in the table, and what the Spellbook's groups make of it.
	for (const TCHAR* Name : {TEXT("Regeneration Self I"), TEXT("Regeneration Self VI"), TEXT("Incantation of Regeneration Self"), TEXT("Rejuvenation Self I"), TEXT("Mana Renewal Self I")})
	{
		const int32* Id = ByName.Find(Name);
		if (!TestNotNull(FString::Printf(TEXT("%s is in the table"), Name), Id))
		{
			continue;
		}
		const BS::FSpell S = BS::SpellOf(*Id);
		uint32 School = 0, Level = 0, TargetFlags = 0, TargetType = 0;
		Dat->TryGetSpellSchoolAndLevel(uint32(*Id), School, Level);
		Dat->TryGetSpellTargeting(uint32(*Id), TargetFlags, TargetType);
		const uint8 Kinds = PersonalUISpellsModel::KindsOf(S.Flags, TargetType, S.Duration, School);
		AddInfo(FString::Printf(TEXT("%s: id %d, school %d, level %d, category %d, power %d, flags 0x%X, duration %.0f s, target type 0x%X, Spellbook groups%s%s%s%s, a run's self buff %s"),
			Name, *Id, School, Level, S.Category, S.Power, S.Flags, S.Duration, TargetType, Kinds & PersonalUISpellsModel::KindSelf ? TEXT(" Self") : TEXT(""),
			Kinds & PersonalUISpellsModel::KindOther ? TEXT(" Other") : TEXT(""), Kinds & PersonalUISpellsModel::KindHarmful ? TEXT(" Harmful") : TEXT(""),
			Kinds & PersonalUISpellsModel::KindBeneficial ? TEXT(" Beneficial") : TEXT(""), S.IsSelfBuff() ? TEXT("yes") : TEXT("no")));
	}
	if (const int32* Id = ByName.Find(TEXT("Regeneration Self I")))
	{
		TestEqual(TEXT("Regeneration Self I: Life magic"), BS::SpellOf(*Id).School, 2);
		TestEqual(TEXT("Regeneration Self I: category 93 (HealthAccelerating)"), BS::SpellOf(*Id).Category, 93);
		TestTrue(TEXT("Regeneration Self I: a self buff"), BS::SpellOf(*Id).IsSelfBuff());
	}

	// Step 3: every family the planner can cast (a character with every skill trained, holding a caster, then a weapon).
	P::FCharacter Everyone;
	for (int32 Skill = 1; Skill <= 54; ++Skill)
	{
		Everyone.Skills.Add(Skill, P::FSkill{3, 999});
	}
	TArray<P::FFamily> Families;
	for (const P::EHeld Held : {P::EHeld::Caster, P::EHeld::Weapon})
	{
		Everyone.Held = Held;
		for (const P::FFamily& F : P::Families(Everyone))
		{
			if (!Families.Contains(F))
			{
				Families.Add(F);
			}
		}
	}
	int32 Empty = 0;
	for (const P::FFamily& F : Families)
	{
		TMap<FString, TArray<int32>> Stems;
		int32 Targeted = 0, Short = 0;
		for (const int32 Id : All)
		{
			const BS::FSpell S = BS::SpellOf(Id);
			if (S.Category != F.Category || !S.IsCast())
			{
				continue;
			}
			if (S.Duration >= 0.0 && S.Duration < 300.0)
			{
				++Short;
				continue;
			}
			Targeted += S.IsArmorBuff() ? 1 : 0;
			Stems.FindOrAdd(P::NameStemOf(P::NameFrom(Dat, Id))).Add(Id);
		}
		FString Words;
		int32 School = 0;
		for (const TPair<FString, TArray<int32>>& Pair : Stems)
		{
			int32 Low = MAX_int32, High = 0;
			for (const int32 Id : Pair.Value)
			{
				Low = FMath::Min(Low, BS::SpellOf(Id).Power);
				High = FMath::Max(High, BS::SpellOf(Id).Power);
				School = BS::SpellOf(Id).School;
			}
			Words += FString::Printf(TEXT("%s'%s' %d (power %d to %d)"), Words.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key, Pair.Value.Num(), Low, High);
		}
		Empty += Stems.IsEmpty() ? 1 : 0;
		AddInfo(FString::Printf(TEXT("family %s, school %d: %s%s%s"), *P::Describe(F), School, Words.IsEmpty() ? TEXT("no self spell") : *Words,
			Targeted ? *FString::Printf(TEXT("; %d cast at the character"), Targeted) : TEXT(""), Short ? *FString::Printf(TEXT("; %d under 300 s left out"), Short) : TEXT("")));
	}
	AddInfo(FString::Printf(TEXT("%d families, %d with no self spell in the table"), Families.Num(), Empty));
	// The auras: the player's own (Self) are self spells (flags 0xE); the Other ones and the items' are cast at a target and not taken.
	for (const int32 Id : All)
	{
		const BS::FSpell S = BS::SpellOf(Id);
		if (P::IsAuraCategory(S.Category) && (S.Flags & BS::FlagBeneficial))
		{
			uint32 TargetFlags = 0, TargetType = 0;
			Dat->TryGetSpellTargeting(uint32(Id), TargetFlags, TargetType);
			AddInfo(FString::Printf(TEXT("aura %d '%s': category %d, power %d, flags 0x%X, target type 0x%X, cast by a run: %s"), Id, *P::NameFrom(Dat, Id), S.Category, S.Power, S.Flags,
				TargetType, S.IsSelfBuff() ? TEXT("yes, a self spell") : TEXT("no")));
		}
	}

	// The added list's example: Blackmoor's Favor (its gem casts it).
	for (const int32 Id : All)
	{
		const FString Name = P::NameFrom(Dat, Id);
		if (Name.Contains(TEXT("Blackmoor")))
		{
			const BS::FSpell S = BS::SpellOf(Id);
			AddInfo(FString::Printf(TEXT("'%s': id %d, school %d, category %d, power %d, flags 0x%X, duration %.0f s"), *Name, Id, S.School, S.Category, S.Power, S.Flags, S.Duration));
		}
	}
	return true;
}
#endif
