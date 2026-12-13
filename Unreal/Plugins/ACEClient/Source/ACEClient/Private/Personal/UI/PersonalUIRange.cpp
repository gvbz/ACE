#include "Personal/UI/PersonalUIRange.h"
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "Personal/UI/PersonalUIItemDb.h"

namespace PersonalUIRangeData
{
	struct FState
	{
		TMap<int32, PersonalUIRange::FSpell> Spells;
		TMap<int32, PersonalUIRange::FSpell> TestSpells;
		/** Appraisal replies heard for the items asked for. */
		TMap<int32, PersonalUIRange::FItem> Heard;
		TSet<int32> Asked;
		int32 AskedCount = 0;
		TWeakPtr<FACESession> Listened;
		FDelegateHandle Handle;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Listen(const TSharedPtr<FACESession>& Session)
	{
		FState& S = State();
		if (S.Listened.Pin() == Session)
		{
			return;
		}
		if (const TSharedPtr<FACESession> Old = S.Listened.Pin())
		{
			Old->OnAppraisal.Remove(S.Handle);
		}
		S.Listened = Session;
		S.Handle = Session ? Session->OnAppraisal.AddLambda([](const FACEAppraisalInfo& Info) { PersonalUIRange::TakeReply(Info); }) : FDelegateHandle();
	}
}

namespace PersonalUIRange
{
float SpellLimit(float Base, float PerPoint, int32 Skill)
{
	return FMath::Min(Base + float(FMath::Max(0, Skill)) * PerPoint, SpellCapM);
}

float MissileLimit(double Velocity)
{
	const double V = Velocity > 0.0 ? Velocity : double(DefaultVelocity);
	return FMath::Min(float(V * V) * MissileFactor, MissileCapM);
}

double MissileSpeed(double Velocity)
{
	return FMath::Min(Velocity > 0.0 ? Velocity : double(DefaultVelocity), MaxSpeed);
}

float MissileAimRise(float FeetRise, float SelfHeight, float TargetHeight, int32 AttackHeight)
{
	// Creature_Missile.cs GetAimVelocity: origin.Z += Height x ProjSpawnHeight; dest.Z += target.Height / GetAimHeight (1, 2, 3).
	const int32 Divisor = FMath::Clamp(AttackHeight, 1, 3);
	return FeetRise + TargetHeight / float(Divisor) - SelfHeight * SpawnHeight;
}

bool MissileArcReaches(double Speed, float Flat, float Rise)
{
	// Trajectory.cs solve_ballistic_arc: no solution when the root is negative.
	const double S2 = Speed * Speed;
	return S2 * S2 - Gravity * (Gravity * double(Flat) * double(Flat) + 2.0 * double(Rise) * S2) >= 0.0;
}

float MissileArcReach(double Speed, float Rise)
{
	const double R = Speed * Speed / Gravity;
	return float(FMath::Sqrt(FMath::Max(0.0, R * R - 2.0 * double(Rise) * R)));
}

bool ParseSpellRange(const FString& Examination, float& OutBase, float& OutPerPoint)
{
	TArray<FString> Lines;
	Examination.ParseIntoArrayLines(Lines, false);
	for (const FString& Line : Lines)
	{
		// TryGetSpellExamination: "Range: %.1f m + %.3f m per skill point".
		if (!Line.StartsWith(TEXT("Range: ")))
		{
			continue;
		}
		const FString Rest = Line.Mid(7);
		FString Base, Tail;
		if (!Rest.Split(TEXT(" m + "), &Base, &Tail) || !Tail.EndsWith(TEXT(" m per skill point")))
		{
			return false;
		}
		const FString Per = Tail.LeftChop(18);
		if (!Base.IsNumeric() || !Per.IsNumeric())
		{
			return false;
		}
		OutBase = FCString::Atof(*Base);
		OutPerPoint = FCString::Atof(*Per);
		return true;
	}
	return false;
}

int32 SchoolSkill(uint32 School)
{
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

const FSpell& SpellOf(UACEDatSubsystem* Dat, int32 SpellId)
{
	using namespace PersonalUIRangeData;
	FState& S = State();
	if (const FSpell* Test = S.TestSpells.Find(SpellId))
	{
		return *Test;
	}
	if (const FSpell* Kept = S.Spells.Find(SpellId))
	{
		return *Kept;
	}
	static const FSpell None;
	if (!Dat || SpellId <= 0)
	{
		return None;
	}
	FSpell Spell;
	Spell.bRead = true;
	FString Text;
	uint32 Level = 0;
	if (!Dat->TryGetSpellExamination(uint32(SpellId), Text))
	{
		// Not in the table (or the table is not read yet): asked again next time.
		return None;
	}
	Spell.bHasRange = ParseSpellRange(Text, Spell.Base, Spell.PerPoint);
	Dat->TryGetSpellSchoolAndLevel(uint32(SpellId), Spell.School, Level);
	Spell.bAttack = Dat->IsPluginSingleTargetOffensiveSpell(uint32(SpellId));
	uint32 InfoSchool = 0, Power = 0, Category = 0, Flags = 0;
	double Duration = 0.0;
	Spell.bFellowship = Dat->TryGetPluginSpellInfo(uint32(SpellId), InfoSchool, Power, Category, Flags, Duration) && (Flags & FellowshipFlag) != 0;
	return S.Spells.Add(SpellId, Spell);
}

void SetSpellForTests(int32 SpellId, TOptional<FSpell> Spell)
{
	using namespace PersonalUIRangeData;
	if (Spell.IsSet())
	{
		State().TestSpells.Add(SpellId, Spell.GetValue());
	}
	else
	{
		State().TestSpells.Remove(SpellId);
	}
}

FItem ItemFrom(const FACEAppraisalInfo& Info)
{
	FItem I;
	I.bKnown = true;
	I.Velocity = Info.bHasWeaponProfile ? Info.WeaponMaxVelocity : 0.0;
	I.Spellcraft = Info.IntProperties.FindRef(ItemSpellcraftProperty);
	return I;
}

FItem HeldItem(int32 Guid, const TSharedPtr<FACESession>& Session, TFunctionRef<void(int32 Guid)> Ask)
{
	using namespace PersonalUIRangeData;
	FItem I;
	if (Guid == 0)
	{
		return I;
	}
	// The item database's details (worn items are appraised first; kept while Enable Global Inventory is on).
	if (const PersonalUIItemDb::FCharacter* Character = PersonalUIItemDb::Current())
	{
		const PersonalUIItemDb::FItem* Item = Character->FindItem(Guid);
		if (Item && Item->Details.IsValid())
		{
			I.bKnown = true;
			I.Velocity = Item->Details->bWeapon ? Item->Details->WeaponMaxVelocity : 0.0;
			I.Spellcraft = Item->Details->Ints.FindRef(ItemSpellcraftProperty);
			return I;
		}
	}
	FState& S = State();
	if (const FItem* Heard = S.Heard.Find(Guid))
	{
		return *Heard;
	}
	if (!S.Asked.Contains(Guid))
	{
		S.Asked.Add(Guid);
		++S.AskedCount;
		if (Session)
		{
			Listen(Session);
		}
		Ask(Guid);
	}
	return I;
}

void TakeReply(const FACEAppraisalInfo& Info)
{
	using namespace PersonalUIRangeData;
	FState& S = State();
	if (Info.bSuccess && S.Asked.Contains(Info.ObjectGuid))
	{
		S.Heard.Add(Info.ObjectGuid, ItemFrom(Info));
	}
}

int32 AskedCount()
{
	return PersonalUIRangeData::State().AskedCount;
}

FJudge Judge(const PersonalUIShortcuts::FSlot& Slot, const FFacts& F, UACEDatSubsystem* Dat)
{
	using PersonalUIShortcuts::EKind;
	FJudge J;
	if (!F.bActive)
	{
		J.Why = TEXT("no range work");
		return J;
	}
	switch (Slot.Kind)
	{
	case EKind::Spell:
	case EKind::Wand:
	{
		const bool bWand = Slot.Kind == EKind::Wand;
		if (F.Mode != int32(ACECombatMode::Magic))
		{
			J.Why = TEXT("not its mode");
			return J;
		}
		const int32 SpellId = bWand ? F.CasterSpell : Slot.Spell;
		if (bWand && (F.Caster == 0 || SpellId == 0))
		{
			J.Why = TEXT("no caster with a spell");
			return J;
		}
		const FSpell& S = SpellOf(Dat, SpellId);
		if (!S.bAttack)
		{
			J.Why = TEXT("not an attack spell");
			return J;
		}
		if (S.bFellowship)
		{
			J.Why = TEXT("fellowship spell (the server does not check its range)");
			return J;
		}
		if (!S.bHasRange)
		{
			J.Why = TEXT("no range line");
			return J;
		}
		const int32 SkillId = SchoolSkill(S.School);
		int32 Skill = 0;
		if (bWand)
		{
			if (!F.CasterItem.bKnown)
			{
				J.Why = TEXT("caster not appraised yet");
				return J;
			}
			Skill = F.CasterItem.Spellcraft > 0 ? F.CasterItem.Spellcraft : F.Buffed.FindRef(SkillId);
		}
		else
		{
			const int32* Known = F.Spellbook.Find(SkillId);
			if (!Known)
			{
				J.Why = TEXT("school skill not known");
				return J;
			}
			Skill = *Known;
		}
		if (F.Flat < 0.f)
		{
			J.Why = TEXT("no distance");
			return J;
		}
		J.bJudged = J.bLimit = true;
		J.Limit = SpellLimit(S.Base, S.PerPoint, Skill);
		J.Distance = F.Flat;
		break;
	}
	case EKind::Melee:
		if (F.Mode != int32(ACECombatMode::Melee))
		{
			J.Why = TEXT("not its mode");
			return J;
		}
		J.bJudged = true;
		J.Distance = F.Cylinder;
		if (F.bCharge)
		{
			if (F.Cylinder < 0.f)
			{
				J.bJudged = false;
				J.Why = TEXT("no distance");
				return J;
			}
			J.bLimit = true;
			J.Limit = ChargeLimitM;
		}
		break;
	case EKind::Missile:
		if (F.Mode != int32(ACECombatMode::Missile))
		{
			J.Why = TEXT("not its mode");
			return J;
		}
		if (F.Launcher == 0)
		{
			J.Why = TEXT("no launcher");
			return J;
		}
		if (!F.LauncherItem.bKnown)
		{
			J.Why = TEXT("launcher not appraised yet");
			return J;
		}
		if (F.Full < 0.f || F.Flat < 0.f)
		{
			J.Why = TEXT("no distance");
			return J;
		}
		if (F.SelfHeight <= 0.f || F.TargetHeight <= 0.f)
		{
			J.Why = TEXT("heights not known");
			return J;
		}
		{
			J.bJudged = J.bLimit = J.bArc = true;
			J.Limit = MissileLimit(F.LauncherItem.Velocity);
			J.Distance = F.Full;
			// The arc, aimed at the slot's height: Player_Missile.cs refuses the shot when GetAimVelocity finds none.
			const double Speed = MissileSpeed(F.LauncherItem.Velocity);
			const float Rise = MissileAimRise(F.Rise, F.SelfHeight, F.TargetHeight, Slot.Height);
			J.Flat = F.Flat;
			J.Reach = MissileArcReach(Speed, Rise);
			J.bArcReaches = MissileArcReaches(Speed, F.Flat, Rise);
		}
		break;
	default:
		J.Why = TEXT("not an attack slot");
		return J;
	}
	// The server refuses past the limit (distanceTo > maxRange): the slot turns red exactly there.
	J.bOut = J.bLimit && (J.Distance > J.Limit || !J.bArcReaches);
	return J;
}

void ResetForTests()
{
	using namespace PersonalUIRangeData;
	FState& S = State();
	if (const TSharedPtr<FACESession> Old = S.Listened.Pin())
	{
		Old->OnAppraisal.Remove(S.Handle);
	}
	S = FState();
}
}
