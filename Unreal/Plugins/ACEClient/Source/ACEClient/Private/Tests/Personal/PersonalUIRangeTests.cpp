#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "Engine/GameInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalUIRange.h"
#include "UObject/StrongObjectPtr.h"

/**
 * Plan 50 (gvbz, 2026-12-12): the range rules of the Shortcut Menu's attack slots (PersonalUIRange.h). The formulas against a table, the
 * DAT's range text for every spell, and the attack spell rule. The slots, the option and the pictures are in PersonalUIShortcutBarsTests.cpp.
 */
namespace PersonalUIRangeTests
{
	namespace R = PersonalUIRange;
	using PersonalUIShortcuts::FSlot;

	constexpr int32 TestSpell = 9901;

	/** A war spell of the test's own: 30 m + 0.2 m per point. */
	R::FSpell War()
	{
		R::FSpell S;
		S.bRead = S.bHasRange = S.bAttack = true;
		S.Base = 30.f;
		S.PerPoint = .2f;
		S.School = 1;
		return S;
	}

	R::FFacts Facts(int32 Mode, float Meters)
	{
		R::FFacts F;
		F.bActive = true;
		F.Mode = Mode;
		F.Target = 0x80000400;
		F.Flat = F.Full = F.Cylinder = Meters;
		// Gvbz's and the Obsidian Golem's setup heights (DAT 0x0200196F, 0x020007D8; scale 1), on flat ground.
		F.SelfHeight = 1.835f;
		F.TargetHeight = 2.085f;
		F.Spellbook.Add(34, 100);
		F.Buffed.Add(34, 200);
		F.Caster = 0x80000300;
		F.CasterSpell = TestSpell;
		F.Launcher = 0x80000500;
		return F;
	}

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

	/** The table's spells by name (the first id of a name). */
	TMap<FString, int32> SpellsByName(UACEDatSubsystem* Dat, TArray<int32>& OutAll)
	{
		TMap<FString, int32> Names;
		for (int32 Id = 1; Id < 7000; ++Id)
		{
			FString Name;
			uint32 Icon = 0;
			if (Dat->TryGetSpellInfo(uint32(Id), Name, Icon))
			{
				OutAll.Add(Id);
				if (!Names.Contains(Name))
				{
					Names.Add(Name, Id);
				}
			}
		}
		return Names;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRangeFormulasTest, "ACE.Personal.UI.Range.Formulas",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRangeFormulasTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRangeTests;
	R::ResetForTests();
	R::SetSpellForTests(TestSpell, War());
	ON_SCOPE_EXIT { R::ResetForTests(); };
	const int32 Magic = int32(ACECombatMode::Magic), Melee = int32(ACECombatMode::Melee), Missile = int32(ACECombatMode::Missile);

	// The three formulas and their caps.
	TestTrue(TEXT("spell: 30 + 100 x 0.2 = 50"), FMath::IsNearlyEqual(R::SpellLimit(30.f, .2f, 100), 50.f, 1e-3f));
	TestTrue(TEXT("spell: the 75 m cap"), FMath::IsNearlyEqual(R::SpellLimit(30.f, .2f, 400), 75.f, 1e-3f));
	TestTrue(TEXT("missile: 25^2 x 0.10204 = 63.78"), FMath::IsNearlyEqual(R::MissileLimit(25.0), 63.776f, 1e-2f));
	TestTrue(TEXT("missile: the 77.70 m cap"), FMath::IsNearlyEqual(R::MissileLimit(40.0), 77.697f, 1e-2f));
	TestTrue(TEXT("missile: velocity 0 gives 40.8 m"), FMath::IsNearlyEqual(R::MissileLimit(0.0), 40.816f, 1e-2f));
	TestTrue(TEXT("missile: velocity 20 gives 40.8 m"), FMath::IsNearlyEqual(R::MissileLimit(20.0), 40.816f, 1e-2f));
	TestEqual(TEXT("the schools' skills"), FString::Printf(TEXT("%d %d %d %d %d %d"), R::SchoolSkill(1), R::SchoolSkill(2), R::SchoolSkill(3), R::SchoolSkill(4), R::SchoolSkill(5), R::SchoolSkill(0)),
		FString(TEXT("34 33 32 31 43 0")));

	// The range text.
	float Base = 0.f, Per = 0.f;
	TestTrue(TEXT("the range line parses"), R::ParseSpellRange(TEXT("War Magic\nDifficulty: 1\nBase mana: 5\nRange: 30.0 m + 0.200 m per skill point\nBase duration: 60 seconds"), Base, Per)
		&& FMath::IsNearlyEqual(Base, 30.f) && FMath::IsNearlyEqual(Per, .2f));
	TestFalse(TEXT("a self spell: no range"), R::ParseSpellRange(TEXT("Creature Enchantment\nDifficulty: 1\nBase mana: 5\nTarget: Self"), Base, Per));
	TestFalse(TEXT("another wording: no range"), R::ParseSpellRange(TEXT("Range: 30 meters"), Base, Per));

	struct FCase
	{
		const TCHAR* Name;
		FSlot Slot;
		R::FFacts Facts;
		bool bJudged;
		float Limit;
		bool bOut;
	};
	TArray<FCase> Cases;
	const FSlot Spell = FSlot::MakeSpell(TestSpell, TEXT("Test Bolt"), 0), Wand = FSlot::MakeWand(), MeleeSlot = FSlot::MakeAttack(false, PersonalUIShortcuts::HeightMedium),
		MissileSlot = FSlot::MakeAttack(true, PersonalUIShortcuts::HeightMedium);
	Cases.Add({TEXT("spell at 49.9 m: in"), Spell, Facts(Magic, 49.9f), true, 50.f, false});
	Cases.Add({TEXT("spell at 50.1 m: out"), Spell, Facts(Magic, 50.1f), true, 50.f, true});
	{
		R::FFacts F = Facts(Magic, 74.9f);
		F.Spellbook.Add(34, 400);
		Cases.Add({TEXT("spell with skill 400 at 74.9 m: the cap, in"), Spell, F, true, 75.f, false});
		F.Flat = 75.1f;
		Cases.Add({TEXT("spell with skill 400 at 75.1 m: the cap, out"), Spell, F, true, 75.f, true});
	}
	Cases.Add({TEXT("spell in melee mode: not judged"), Spell, Facts(Melee, 100.f), false, 0.f, false});
	{
		R::FFacts F = Facts(Magic, 74.f);
		F.CasterItem.bKnown = true;
		F.CasterItem.Spellcraft = 150;
		Cases.Add({TEXT("wand with spellcraft 150 at 74 m: 60 m, out"), Wand, F, true, 60.f, true});
		F.CasterItem.Spellcraft = 0;
		Cases.Add({TEXT("wand without spellcraft (buffed 200) at 74 m: 70 m, out"), Wand, F, true, 70.f, true});
		F.Flat = 69.f;
		Cases.Add({TEXT("wand without spellcraft at 69 m: in"), Wand, F, true, 70.f, false});
		F.CasterItem.bKnown = false;
		Cases.Add({TEXT("wand not appraised yet: not judged"), Wand, F, false, 0.f, false});
		F.CasterItem.bKnown = true;
		F.Caster = 0;
		Cases.Add({TEXT("wand with no caster held: not judged"), Wand, F, false, 0.f, false});
	}
	{
		R::FFacts F = Facts(Melee, 20.f);
		Cases.Add({TEXT("melee without Use Charge Attack at 20 m: in, no limit"), MeleeSlot, F, true, 0.f, false});
		F.bCharge = true;
		Cases.Add({TEXT("melee with Use Charge Attack at 20 m: out"), MeleeSlot, F, true, 15.f, true});
		F.Cylinder = 14.9f;
		Cases.Add({TEXT("melee with Use Charge Attack at 14.9 m: in"), MeleeSlot, F, true, 15.f, false});
	}
	{
		R::FFacts F = Facts(Missile, 41.f);
		F.LauncherItem.bKnown = true;
		F.LauncherItem.Velocity = 0.0;
		Cases.Add({TEXT("missile with no velocity at 41 m: 40.8 m, out"), MissileSlot, F, true, 40.816f, true});
		F.Full = 40.f;
		Cases.Add({TEXT("missile with no velocity at 40 m: in"), MissileSlot, F, true, 40.816f, false});
		F.LauncherItem.Velocity = 40.0;
		F.Full = 77.f;
		Cases.Add({TEXT("missile with velocity 40 at 77 m: the cap, in"), MissileSlot, F, true, 77.697f, false});
		F.Full = 78.f;
		Cases.Add({TEXT("missile with velocity 40 at 78 m: the cap, out"), MissileSlot, F, true, 77.697f, true});
		F.LauncherItem.bKnown = false;
		Cases.Add({TEXT("missile with the velocity not known: not judged"), MissileSlot, F, false, 0.f, false});
	}
	Cases.Add({TEXT("Target Self: not judged"), FSlot::MakeSelf(), Facts(Magic, 100.f), false, 0.f, false});
	{
		R::FFacts F = Facts(Magic, 100.f);
		F.bActive = false;
		Cases.Add({TEXT("no range work (off, peace or no enemy): not judged"), Spell, F, false, 0.f, false});
	}
	for (const FCase& C : Cases)
	{
		const R::FJudge J = R::Judge(C.Slot, C.Facts, nullptr);
		TestTrue(FString::Printf(TEXT("%s (judged %d, limit %.3f, out %d; %s)"), C.Name, J.bJudged, J.Limit, J.bOut, *J.Why),
			J.bJudged == C.bJudged && J.bOut == C.bOut && FMath::IsNearlyEqual(J.Limit, C.Limit, 1e-2f));
	}
	return true;
}

// Missile limit fix (2026-12-13): the server's two tests (the distance with height, and the arc aimed at the slot's height) against the
// edges measured on ace-test (Gvbz, Obsidian Golem; Personal\Reports\2026-12-13_UI_Range_Shade_Fixes_P1.md). Each case: the farthest
// place the server took the shot (in) and the nearest one it answered "Out of Range!" (out), 0.5 m apart.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRangeMissileMeasuredTest, "ACE.Personal.UI.Range.MissileMeasured",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRangeMissileMeasuredTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRangeTests;
	struct FMeasured
	{
		const TCHAR* Name;
		double Velocity;
		float Flat;
		float Full;
		float Rise;
		int32 Height;
		bool bOut;
	};
	const int32 Medium = PersonalUIShortcuts::HeightMedium;
	const FMeasured Cases[] = {
		{TEXT("War Bow, flat: taken at 76.0 m"), 27.3, 76.00f, 76.00f, 0.f, Medium, false},
		{TEXT("War Bow, flat: refused at 76.5 m"), 27.3, 76.50f, 76.50f, 0.f, Medium, true},
		{TEXT("Starter Crossbow, flat: taken at 40.5 m"), 20.0, 40.50f, 40.50f, 0.f, Medium, false},
		{TEXT("Starter Crossbow, flat: refused at 41.0 m"), 20.0, 41.00f, 41.00f, 0.f, Medium, true},
		{TEXT("Atlatl, flat: taken at 63.0 m"), 24.9, 63.00f, 63.00f, 0.f, Medium, false},
		{TEXT("Atlatl, flat: refused at 63.5 m"), 24.9, 63.50f, 63.50f, 0.f, Medium, true},
		{TEXT("Shortbow, flat: taken at 63.0 m"), 24.9, 63.00f, 63.00f, 0.f, Medium, false},
		{TEXT("Shortbow, flat: refused at 63.5 m"), 24.9, 63.50f, 63.50f, 0.f, Medium, true},
		{TEXT("War Bow, target 5.8 m higher: taken at 70.0 m flat"), 27.3, 70.00f, 70.24f, 5.82f, Medium, false},
		{TEXT("War Bow, target 5.9 m higher: refused at 70.5 m flat (the arc)"), 27.3, 70.50f, 70.74f, 5.86f, Medium, true},
		{TEXT("War Bow, target 6.0 m lower: taken at 75.74 m"), 27.3, 75.50f, 75.74f, -6.00f, Medium, false},
		{TEXT("War Bow, target 6.0 m lower: refused at 76.24 m"), 27.3, 76.00f, 76.24f, -6.00f, Medium, true},
		{TEXT("War Bow, target 13.4 m higher: taken at 61.5 m flat"), 27.3, 61.50f, 62.94f, 13.36f, Medium, false},
		{TEXT("War Bow, target 13.5 m higher: refused at 62.0 m flat (the arc)"), 27.3, 62.00f, 63.45f, 13.49f, Medium, true},
		{TEXT("War Bow, target 16.5 m lower: taken at 75.82 m"), 27.3, 74.00f, 75.82f, -16.51f, Medium, false},
		{TEXT("War Bow, target 16.6 m lower: refused at 76.34 m"), 27.3, 74.50f, 76.34f, -16.64f, Medium, true},
	};
	for (const FMeasured& C : Cases)
	{
		R::FFacts F = Facts(int32(ACECombatMode::Missile), C.Flat);
		F.Full = C.Full;
		F.Rise = C.Rise;
		F.LauncherItem.bKnown = true;
		F.LauncherItem.Velocity = C.Velocity;
		const R::FJudge J = R::Judge(FSlot::MakeAttack(true, C.Height), F, nullptr);
		TestTrue(FString::Printf(TEXT("%s (limit %.2f m, arc reach %.2f m: %s)"), C.Name, J.Limit, J.Reach, J.bOut ? TEXT("red") : TEXT("clear")),
			J.bJudged && J.bOut == C.bOut);
	}
	// The aim height: on the 13.4 m slope a High shot (the target's top) reaches less far than a Medium one, a Low one farther.
	{
		R::FFacts F = Facts(int32(ACECombatMode::Missile), 61.5f);
		F.Full = 62.94f;
		F.Rise = 13.36f;
		F.LauncherItem.bKnown = true;
		F.LauncherItem.Velocity = 27.3;
		const R::FJudge High = R::Judge(FSlot::MakeAttack(true, PersonalUIShortcuts::HeightHigh), F, nullptr);
		const R::FJudge Mid = R::Judge(FSlot::MakeAttack(true, Medium), F, nullptr);
		const R::FJudge Low = R::Judge(FSlot::MakeAttack(true, PersonalUIShortcuts::HeightLow), F, nullptr);
		TestTrue(FString::Printf(TEXT("reach High %.2f < Medium %.2f < Low %.2f"), High.Reach, Mid.Reach, Low.Reach), High.Reach < Mid.Reach && Mid.Reach < Low.Reach);
		TestTrue(TEXT("at 61.5 m: High red, Medium and Low clear"), High.bOut && !Mid.bOut && !Low.bOut);
	}
	// The formulas: the arc's reach on flat ground with no rise is the range v^2 / 9.8; heights not known: not judged.
	TestTrue(TEXT("arc reach, no rise: 76.05 m for 27.3"), FMath::IsNearlyEqual(R::MissileArcReach(27.3, 0.f), 76.046f, 1e-2f));
	TestTrue(TEXT("speed: 20 for none, at most 50"), R::MissileSpeed(0.0) == 20.0 && R::MissileSpeed(60.0) == 50.0 && R::MissileSpeed(27.3) == 27.3);
	TestTrue(TEXT("aim rise, Medium: 2.085 / 2 - 0.8454 x 1.835"), FMath::IsNearlyEqual(R::MissileAimRise(0.f, 1.835f, 2.085f, Medium), -0.5088f, 1e-3f));
	{
		R::FFacts F = Facts(int32(ACECombatMode::Missile), 50.f);
		F.LauncherItem.bKnown = true;
		F.LauncherItem.Velocity = 27.3;
		F.TargetHeight = -1.f;
		const R::FJudge J = R::Judge(FSlot::MakeAttack(true, Medium), F, nullptr);
		TestTrue(FString::Printf(TEXT("the target's height not known: not judged (%s)"), *J.Why), !J.bJudged && !J.bOut);
	}
	return true;
}

// Fellowship spells (flag 0x2000): the server never checks their range (TargetCategory.Fellowship), so they are never range shaded.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRangeFellowshipTest, "ACE.Personal.UI.Range.Fellowship",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRangeFellowshipTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRangeTests;
	ON_SCOPE_EXIT { R::ResetForTests(); };
	R::ResetForTests();
	R::FSpell S = War();
	S.bFellowship = true;
	R::SetSpellForTests(TestSpell, S);
	const FSlot Spell = FSlot::MakeSpell(TestSpell, TEXT("Test Fellowship Bolt"), 0);
	const R::FJudge J = R::Judge(Spell, Facts(int32(ACECombatMode::Magic), 500.f), nullptr);
	TestTrue(FString::Printf(TEXT("a fellowship attack spell at 500 m: not judged, clear (%s)"), *J.Why), !J.bJudged && !J.bOut);
	S.bFellowship = false;
	R::SetSpellForTests(TestSpell, S);
	TestTrue(TEXT("the same spell without the flag at 500 m: red"), R::Judge(Spell, Facts(int32(ACECombatMode::Magic), 500.f), nullptr).bOut);
	// Every attack spell of the DAT with the flag reads as a fellowship spell (45 at client v179).
	TStrongObjectPtr<UACEDatSubsystem> Owner;
	UACEDatSubsystem* Dat = LoadDat(*this, Owner);
	if (!Dat)
	{
		return true;
	}
	TArray<int32> All;
	SpellsByName(Dat, All);
	int32 Fellowship = 0, Judged = 0;
	R::FFacts F = Facts(int32(ACECombatMode::Magic), 500.f);
	for (const int32 Id : All)
	{
		const R::FSpell& Read = R::SpellOf(Dat, Id);
		if (!Read.bAttack || !Read.bFellowship)
		{
			continue;
		}
		++Fellowship;
		F.Spellbook.Add(R::SchoolSkill(Read.School), 100);
		Judged += R::Judge(FSlot::MakeSpell(Id, TEXT("spell"), 0), F, Dat).bJudged ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("attack spells flagged fellowship: %d"), Fellowship));
	TestEqual(TEXT("attack spells flagged fellowship (client v179)"), Fellowship, 45);
	TestEqual(TEXT("none of them judged"), Judged, 0);
	return true;
}

// Every spell of the table: its range line parses, or it has none. A few known spells give their numbers. Counts per school in the log.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRangeSpellTableTest, "ACE.Personal.UI.Range.SpellTable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRangeSpellTableTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRangeTests;
	R::ResetForTests();
	ON_SCOPE_EXIT { R::ResetForTests(); };
	TStrongObjectPtr<UACEDatSubsystem> Owner;
	UACEDatSubsystem* Dat = LoadDat(*this, Owner);
	if (!Dat)
	{
		return true;
	}
	TArray<int32> All;
	const TMap<FString, int32> Names = SpellsByName(Dat, All);
	TestTrue(TEXT("the table has spells"), All.Num() > 1000);
	static const TCHAR* SchoolNames[] = {TEXT("Unknown"), TEXT("War"), TEXT("Life"), TEXT("Item"), TEXT("Creature"), TEXT("Void")};
	int32 Spells[6] = {}, Ranged[6] = {}, Attack[6] = {}, AttackRanged[6] = {}, AttackNoRange[6] = {}, Fellowship[6] = {};
	int32 Unparsed = 0;
	for (const int32 Id : All)
	{
		FString Text;
		if (!Dat->TryGetSpellExamination(uint32(Id), Text))
		{
			continue;
		}
		float Base = 0.f, Per = 0.f;
		const bool bLine = Text.Contains(TEXT("\nRange: "));
		const bool bParsed = R::ParseSpellRange(Text, Base, Per);
		if (bLine != bParsed)
		{
			++Unparsed;
			AddError(FString::Printf(TEXT("spell %d: a range line that does not parse"), Id));
		}
		const R::FSpell& S = R::SpellOf(Dat, Id);
		const int32 K = FMath::Min<int32>(S.School, 5);
		uint32 School = 0, Power = 0, Category = 0, Flags = 0;
		double Duration = 0.0;
		Dat->TryGetPluginSpellInfo(uint32(Id), School, Power, Category, Flags, Duration);
		++Spells[K];
		Ranged[K] += S.bHasRange ? 1 : 0;
		Attack[K] += S.bAttack ? 1 : 0;
		AttackRanged[K] += S.bAttack && S.bHasRange ? 1 : 0;
		AttackNoRange[K] += S.bAttack && !S.bHasRange ? 1 : 0;
		// The server does not check the range of a fellowship spell (TargetCategory.Fellowship, Player_Magic.cs).
		Fellowship[K] += S.bAttack && (Flags & 0x2000u) ? 1 : 0;
	}
	TestEqual(TEXT("every range line parses"), Unparsed, 0);
	for (int32 K = 0; K < 6; ++K)
	{
		AddInfo(FString::Printf(TEXT("%s: %d spells, %d with a range, %d attack spells (%d with a range, %d without), %d attack spells flagged fellowship"),
			SchoolNames[K], Spells[K], Ranged[K], Attack[K], AttackRanged[K], AttackNoRange[K], Fellowship[K]));
	}
	// A few known spells (the numbers the client's own DAT reader gives, client v179).
	struct FKnown
	{
		const TCHAR* Name;
		float Base;
		float Per;
	};
	const FKnown Known[] = {
		{TEXT("Flame Bolt I"), 30.f, .7f},
		{TEXT("Nether Bolt I"), 30.f, .7f},
		{TEXT("Harm Other I"), 10.f, 0.f},
		{TEXT("Weakness Other I"), 5.f, 1.f},
	};
	for (const FKnown& K : Known)
	{
		const int32* Id = Names.Find(K.Name);
		if (!TestNotNull(FString::Printf(TEXT("%s is in the table"), K.Name), Id))
		{
			continue;
		}
		const R::FSpell& S = R::SpellOf(Dat, *Id);
		AddInfo(FString::Printf(TEXT("%s (%d): %.1f m + %.3f m per point"), K.Name, *Id, S.Base, S.PerPoint));
		TestTrue(FString::Printf(TEXT("%s: %.1f m + %.3f m per point (read %.1f + %.3f)"), K.Name, K.Base, K.Per, S.Base, S.PerPoint),
			S.bHasRange && FMath::IsNearlyEqual(S.Base, K.Base, 1e-3f) && FMath::IsNearlyEqual(S.PerPoint, K.Per, 1e-4f));
	}
	const int32* Self = Names.Find(TEXT("Strength Self I"));
	TestTrue(TEXT("Strength Self I: no range line"), Self && !R::SpellOf(Dat, *Self).bHasRange);
	return true;
}

// The attack spell rule (Thwargle's IsPluginSingleTargetOffensiveSpell).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRangeAttackRuleTest, "ACE.Personal.UI.Range.AttackRule",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRangeAttackRuleTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIRangeTests;
	R::ResetForTests();
	ON_SCOPE_EXIT { R::ResetForTests(); };
	TStrongObjectPtr<UACEDatSubsystem> Owner;
	UACEDatSubsystem* Dat = LoadDat(*this, Owner);
	if (!Dat)
	{
		return true;
	}
	TArray<int32> All;
	const TMap<FString, int32> Names = SpellsByName(Dat, All);
	struct FRule
	{
		const TCHAR* Name;
		const TCHAR* Kind;
		bool bAttack;
	};
	const FRule Rules[] = {
		{TEXT("Flame Bolt I"), TEXT("a war bolt"), true},
		{TEXT("Nether Bolt I"), TEXT("a void spell"), true},
		{TEXT("Harm Other I"), TEXT("a life debuff"), true},
		{TEXT("Weakness Other I"), TEXT("a creature debuff"), true},
		{TEXT("Strength Self I"), TEXT("a self buff"), false},
		{TEXT("Strength Other I"), TEXT("a buff on another"), false},
		{TEXT("Cassius' Ring of Fire"), TEXT("a ring spell"), false},
		{TEXT("Portal Recall"), TEXT("a recall"), false},
		{TEXT("Lifestone Recall"), TEXT("a recall"), false},
	};
	for (const FRule& Rule : Rules)
	{
		const int32* Id = Names.Find(Rule.Name);
		if (!TestNotNull(FString::Printf(TEXT("%s is in the table"), Rule.Name), Id))
		{
			continue;
		}
		const R::FSpell& S = R::SpellOf(Dat, *Id);
		TestEqual(FString::Printf(TEXT("%s (%d), %s: %s"), Rule.Name, *Id, Rule.Kind, Rule.bAttack ? TEXT("an attack spell") : TEXT("not an attack spell")), S.bAttack, Rule.bAttack);
		TestEqual(FString::Printf(TEXT("%s: the rule is Thwargle's"), Rule.Name), S.bAttack, Dat->IsPluginSingleTargetOffensiveSpell(uint32(*Id)));
	}
	return true;
}

#endif
