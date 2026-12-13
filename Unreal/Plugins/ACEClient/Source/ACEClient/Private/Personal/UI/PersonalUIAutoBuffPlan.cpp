// New interface, plan 51: Auto Buff's planner (PersonalUIAutoBuffPlan.h).
#include "Personal/UI/PersonalUIAutoBuffPlan.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "Engine/GameInstance.h"
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "Personal/UI/PersonalUIShortcutBars.h"

namespace PersonalUIAutoBuffPlanData
{
	struct FState
	{
		TFunction<FString(int32)> NameSource;
		TFunction<TMap<int32, PersonalUIAutoBuffPlan::FSkill>()> SkillSource;
		/** The names read from the game's data (the table does not change). */
		TMap<int32, FString> Names;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	/**
	 * UCM's skill_categories (main.lua:99-102): a raising category and the skill it raises. The weapon categories of retired skills are
	 * kept as UCM has them (they map to the skills ACE still trains).
	 */
	const TMap<int32, int32>& SkillOfCategory()
	{
		static const TMap<int32, int32> Map = {{17, 45}, {19, 47}, {21, 3}, {23, 46}, {25, 5}, {27, 9}, {29, 10}, {31, 44}, {33, 12}, {35, 13}, {37, 6}, {39, 7}, {41, 15},
			{43, 31}, {45, 32}, {47, 33}, {49, 34}, {51, 16}, {53, 14}, {55, 29}, {57, 18}, {59, 30}, {61, 28}, {63, 27}, {65, 20}, {67, 21}, {69, 22}, {71, 35}, {73, 23},
			{75, 36}, {77, 24}, {205, 19}, {216, 39}, {218, 37}, {221, 38}, {593, 41}, {645, 43}, {665, 52}, {668, 49}, {671, 50}, {674, 48}, {677, 51}, {696, 54}};
		return Map;
	}

	// The server's categories (SpellCategory.cs).
	constexpr int32 CreatureMastery = 43, ItemMastery = 45, LifeMastery = 47, WarMastery = 49, ManaConversionMastery = 51, VoidMastery = 645;
	constexpr int32 Strength = 1, Endurance = 3, Quickness = 5, Coordination = 7, Focus = 9, Self = 11;
	constexpr int32 Regeneration = 93, Rejuvenation = 95, ManaRenewal = 97;
	constexpr int32 ArmorSelf = 115;
	constexpr int32 Impenetrability = 160;
	constexpr uint32 FlagFellowship = 0x2000;
	constexpr int32 HeartSeeker = 152, BloodDrinker = 154, Defender = 156, SwiftKiller = 158, HermeticLink = 195, SpiritDrinker = 695;

	/** The magic group's order (UCM's casting_buff_order): a mastery only for a trained skill; Focus and Willpower always. */
	const TArray<int32>& MagicOrder()
	{
		static const TArray<int32> Order = {CreatureMastery, Focus, Self, ManaConversionMastery, LifeMastery, ItemMastery, WarMastery, VoidMastery};
		return Order;
	}

	bool IsAttribute(int32 Category)
	{
		return Category == Strength || Category == Endurance || Category == Quickness || Category == Coordination || Category == Focus || Category == Self;
	}

	/** A run's spell lasts: UCM keeps sustained buffs only (300 s or more; no end counts too), so a heal or a burst spell of a shared category is not taken. */
	bool IsSustained(const PersonalUIBuffSequence::FSpell& Facts)
	{
		return Facts.Duration < 0.0 || Facts.Duration >= 300.0;
	}
}

namespace PersonalUIAutoBuffPlan
{
using namespace PersonalUIAutoBuffPlanData;

int32 SchoolSkill(int32 School)
{
	// The spell table's schools: 1 War, 2 Life, 3 Item, 4 Creature, 5 Void (UCM's combat_school_skill).
	switch (School)
	{
	case 1: return 34;
	case 2: return 33;
	case 3: return 32;
	case 4: return 31;
	case 5: return 43;
	default: return 0;
	}
}

bool FCharacter::IsTrained(int32 Skill) const
{
	const FSkill* S = Skills.Find(Skill);
	return S && S->Advancement >= 2;
}

int32 FCharacter::Current(int32 Skill) const
{
	const FSkill* S = Skills.Find(Skill);
	return S ? S->Current : 0;
}

TArray<int32> MasteryCategories(int32 Skill)
{
	TArray<int32> Out;
	for (const TPair<int32, int32>& Pair : SkillOfCategory())
	{
		if (Pair.Value == Skill)
		{
			Out.Add(Pair.Key);
		}
	}
	Out.Sort();
	return Out;
}

bool IsSharedCategory(int32 Category)
{
	// Read from the game's data (ACE.Personal.UI.AutoBuff.SpellTable, client v179): no family of the planner shares its category with
	// another sustained self family, so none is told by name. Kept as the place to add one.
	(void)Category;
	return false;
}

FString NameStemOf(const FString& Name)
{
	FString Stem = Name.TrimStartAndEnd();
	if (Stem.StartsWith(TEXT("Incantation of "), ESearchCase::CaseSensitive))
	{
		return Stem.RightChop(15);
	}
	static const TCHAR* Levels[] = {TEXT(" VIII"), TEXT(" VII"), TEXT(" VI"), TEXT(" IV"), TEXT(" V"), TEXT(" III"), TEXT(" II"), TEXT(" I")};
	for (const TCHAR* L : Levels)
	{
		if (Stem.EndsWith(L, ESearchCase::CaseSensitive))
		{
			return Stem.LeftChop(FCString::Strlen(L));
		}
	}
	return Stem;
}

FFamily FamilyOf(int32 Spell)
{
	FFamily F;
	F.Category = PersonalUIBuffSequence::SpellOf(Spell).Category;
	if (IsSharedCategory(F.Category))
	{
		F.Stem = NameStemOf(NameOf(Spell));
	}
	return F;
}

bool InFamily(int32 Spell, const FFamily& Family)
{
	const PersonalUIBuffSequence::FSpell Facts = PersonalUIBuffSequence::SpellOf(Spell);
	if (!Facts.bFound || Facts.Category != Family.Category)
	{
		return false;
	}
	return Family.Stem.IsEmpty() || NameStemOf(NameOf(Spell)) == Family.Stem;
}

bool IsAuraCategory(int32 Category)
{
	return Category == HeartSeeker || Category == BloodDrinker || Category == Defender || Category == SwiftKiller || Category == HermeticLink || Category == SpiritDrinker;
}

bool IsCastOnCharacter(int32 Spell)
{
	return PersonalUIBuffSequence::SpellOf(Spell).IsCast();
}

TArray<FFamily> Families(const FCharacter& C)
{
	TArray<FFamily> Out;
	auto Add = [&Out](int32 Category, EGroup Group)
	{
		FFamily F;
		F.Category = Category;
		F.Group = Group;
		if (!Out.Contains(F))
		{
			Out.Add(F);
		}
	};
	// 1. The magic group.
	for (const int32 Category : MagicOrder())
	{
		const int32* Skill = SkillOfCategory().Find(Category);
		if (IsAttribute(Category) || (Skill && C.IsTrained(*Skill)))
		{
			Add(Category, EGroup::Magic);
		}
	}
	// 2. The other attributes, the other trained skills (by the skill table's order), the regenerations, Armor and the protections.
	for (const int32 Category : {Strength, Endurance, Coordination, Quickness})
	{
		Add(Category, EGroup::Other);
	}
	TArray<int32> Skills;
	C.Skills.GetKeys(Skills);
	Skills.Sort();
	for (const int32 Skill : Skills)
	{
		if (!C.IsTrained(Skill))
		{
			continue;
		}
		for (const int32 Category : MasteryCategories(Skill))
		{
			Add(Category, EGroup::Other);
		}
	}
	for (const int32 Category : {Regeneration, Rejuvenation, ManaRenewal, ArmorSelf, 101, 103, 105, 107, 109, 111, 113})
	{
		Add(Category, EGroup::Other);
	}
	// 3. Impenetrability and the banes (acid, bludgeon, cold, lightning, fire, pierce, slash).
	for (const int32 Category : {Impenetrability, 162, 164, 166, 168, 170, 172, 174})
	{
		Add(Category, EGroup::Armor);
	}
	// 4. The auras of the item held when the run starts.
	if (C.Held == EHeld::Caster)
	{
		for (const int32 Category : {HermeticLink, SpiritDrinker, Defender})
		{
			Add(Category, EGroup::Aura);
		}
	}
	else if (C.Held == EHeld::Weapon)
	{
		for (const int32 Category : {BloodDrinker, HeartSeeker, SwiftKiller, Defender})
		{
			Add(Category, EGroup::Aura);
		}
	}
	return Out;
}

int32 LevelFor(const FFamily& Family, const FCharacter& C, bool bAdded)
{
	int32 Best = 0, BestPower = -1;
	for (const int32 Id : C.Known)
	{
		if (!InFamily(Id, Family) || !IsCastOnCharacter(Id))
		{
			continue;
		}
		const PersonalUIBuffSequence::FSpell Facts = PersonalUIBuffSequence::SpellOf(Id);
		const int32 Skill = SchoolSkill(Facts.School);
		// A school that is not trained: the family is not cast. A level is cast only with the buffed skill at its power plus the margin.
		// A fellowship spell (flag 0x2000, UCM leaves it out too) is not cast on oneself.
		if ((!bAdded && !IsSustained(Facts)) || (Facts.Flags & FlagFellowship) || !Skill || !C.IsTrained(Skill) || Facts.Power > C.Current(Skill) - SkillMargin)
		{
			continue;
		}
		if (Facts.Power > BestPower || (Facts.Power == BestPower && Id > Best))
		{
			Best = Id;
			BestPower = Facts.Power;
		}
	}
	return Best;
}

TArray<int32> Plan(const FCharacter& C)
{
	TArray<int32> Out;
	for (const FFamily& F : Families(C))
	{
		if (const int32 Spell = LevelFor(F, C))
		{
			Out.Add(Spell);
		}
	}
	return Out;
}

FString NameOf(int32 Spell)
{
	FState& S = State();
	if (S.NameSource)
	{
		return S.NameSource(Spell);
	}
	if (const FString* Known = S.Names.Find(Spell))
	{
		return *Known;
	}
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	UACEDatSubsystem* D = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
	if (!D || !D->IsDatReady())
	{
		return FString();
	}
	return S.Names.Add(Spell, NameFrom(D, Spell));
}

FString NameFrom(UACEDatSubsystem* Dat, int32 Spell)
{
	FString Name;
	uint32 Icon = 0;
	if (Dat && Spell > 0)
	{
		Dat->TryGetSpellInfo(uint32(Spell), Name, Icon);
	}
	return Name;
}

void SetNameSourceForTests(TFunction<FString(int32 Spell)> Source)
{
	State().NameSource = MoveTemp(Source);
}

FCharacter ReadCharacter(const TArray<int32>& Known, EHeld Held)
{
	FCharacter Out;
	Out.Known = Known;
	Out.Held = Held;
	if (State().SkillSource)
	{
		Out.Skills = State().SkillSource();
		return Out;
	}
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
	if (!Session)
	{
		return Out;
	}
	for (const FACESkillInfo& Skill : Session->GetPlayerVitals().Skills)
	{
		Out.Skills.Add(Skill.SkillId, FSkill{Skill.AdvancementClass, Skill.Current});
	}
	return Out;
}

void SetSkillSourceForTests(TFunction<TMap<int32, FSkill>()> Source)
{
	State().SkillSource = MoveTemp(Source);
}

FString Describe(const FFamily& Family)
{
	static const TCHAR* Groups[] = {TEXT("magic"), TEXT("other"), TEXT("armor"), TEXT("aura")};
	return FString::Printf(TEXT("category %d%s (%s)"), Family.Category, Family.Stem.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" '%s'"), *Family.Stem),
		Groups[FMath::Clamp(int32(Family.Group), 0, 3)]);
}

void Reset()
{
	FState& S = State();
	S.NameSource = nullptr;
	S.SkillSource = nullptr;
}
}
