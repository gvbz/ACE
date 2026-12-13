#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalUIShortcutModel.h"

class FACESession;
class UACEDatSubsystem;

/**
 * New interface, plan 50 (gvbz, 2026-12-12): the range rules of the Shortcut Menu's attack slots, as the server checks them (ACE.Server,
 * read for client v179). No widget code: the Shortcut Menu's world pass (PersonalUIShortcutBars.cpp) fills FFacts and asks Judge per slot.
 * - Spell: in range when the flat distance (no height), center to center, is at most min(base range + skill x range per point, 75 m),
 *   skill = the school's InitLevel + Ranks (Player_Magic.cs VerifySpellRange).
 * - Wand spell: the same with the held caster's own spell; skill = the caster's ItemSpellcraft, or the buffed skill without one.
 * - Missile (fix 2026-12-13): two tests, both the server's (Player_Missile.cs LaunchMissile, Creature_Missile.cs).
 *   1. TargetInRange: the distance with height, center to center, at most min(MaximumVelocity^2 x 0.10204, 77.70 m); 40.8 m for a
 *      launcher whose velocity is 0 or absent.
 *   2. GetAimVelocity: a ballistic arc (gravity 9.8, speed MaximumVelocity, 20 when absent, at most 50) from 0.8454 x the shooter's height
 *      above its feet to the target's feet plus its height / 1, 2 or 3 (the slot's High, Medium or Low). No arc: "Out of Range!".
 *      Its second solve (the spawn point moved by the aim angle) never fails where this one passes, so it is left out.
 *   Fast missiles: the server's speed modifier (fast_missile_modifier) cannot be read here, so the arc is judged without it: with
 *   Use Fast Missiles on, the slot may turn red early, never late.
 * - Melee: always in range; with Use Charge Attack on, the cylinder distance at most 15 m (MoveToManager's FailDistance).
 */
namespace PersonalUIRange
{
	inline constexpr float SpellCapM = 75.f;
	/** 85 yards with the server's 1.094 yards per meter. */
	inline constexpr float MissileCapM = 85.f / 1.094f;
	inline constexpr float MissileFactor = 0.1020408163f;
	/** The server's velocity when the launcher has none: 20, which gives 40.8 m. */
	inline constexpr float DefaultVelocity = 20.f;
	/** The arc test's numbers (PhysicsGlobals.Gravity, MaxVelocity; Creature_Missile.cs ProjSpawnHeight). */
	inline constexpr double Gravity = 9.8;
	inline constexpr double MaxSpeed = 50.0;
	inline constexpr float SpawnHeight = .8454f;
	/** SpellFlags.FellowshipSpell: the server never checks such a spell's range (TargetCategory.Fellowship). */
	inline constexpr uint32 FellowshipFlag = 0x2000;
	inline constexpr float ChargeLimitM = 15.f;
	/** The character option Use Charge Attack (ACE CharacterOption 0x19, CharacterOptions1 0x10000000). */
	inline constexpr int32 UseChargeAttackOption = 0x19;
	/** The appraisal's ItemSpellcraft (PropertyInt 106). */
	inline constexpr uint32 ItemSpellcraftProperty = 106;

	/** min(Base + Skill x PerPoint, 75). */
	float SpellLimit(float Base, float PerPoint, int32 Skill);
	/** min(Velocity^2 x 0.10204, 77.70); 40.8 for a velocity of 0 or less. */
	float MissileLimit(double Velocity);
	/** The arc's speed: the velocity (20 when 0 or less), at most 50. */
	double MissileSpeed(double Velocity);
	/** The aim point's height above the projectile's start: the feet's rise + target height / attack height (1 High, 2 Medium, 3 Low)
	 *  - 0.8454 x the shooter's height. */
	float MissileAimRise(float FeetRise, float SelfHeight, float TargetHeight, int32 AttackHeight);
	/** The server's arc test: speed^4 - g (g x flat^2 + 2 x rise x speed^2) >= 0. */
	bool MissileArcReaches(double Speed, float Flat, float Rise);
	/** The farthest flat distance the arc reaches at that rise (0 when none). */
	float MissileArcReach(double Speed, float Rise);
	/** "Range: 30.0 m + 0.200 m per skill point" in the text TryGetSpellExamination makes. False when the text has no such line. */
	bool ParseSpellRange(const FString& Examination, float& OutBase, float& OutPerPoint);
	/** The skill of a magic school (TryGetSpellSchoolAndLevel: 1 War, 2 Life, 3 Item, 4 Creature, 5 Void): 34, 33, 32, 31, 43; 0: none. */
	int32 SchoolSkill(uint32 School);

	/** A spell's range, read once from the DAT's examination text and kept. */
	struct FSpell
	{
		bool bRead = false;
		bool bHasRange = false;
		float Base = 0.f;
		float PerPoint = 0.f;
		uint32 School = 0;
		/** Thwargle's IsPluginSingleTargetOffensiveSpell. */
		bool bAttack = false;
		/** Flag 0x2000: a fellowship spell, never range checked by the server. */
		bool bFellowship = false;
	};
	const FSpell& SpellOf(UACEDatSubsystem* Dat, int32 SpellId);
	/** Tests: a spell's range in place of the DAT's (unset: the DAT's). */
	void SetSpellForTests(int32 SpellId, TOptional<FSpell> Spell);

	/** What the held item's appraisal tells: known once its details are there. */
	struct FItem
	{
		bool bKnown = false;
		double Velocity = 0.0;
		/** ItemSpellcraft, 0: none. */
		int32 Spellcraft = 0;
	};
	FItem ItemFrom(const FACEAppraisalInfo& Info);
	/**
	 * The held item's facts: the item database's details, else an appraisal reply heard here, else one quiet appraisal asked (as the Global
	 * Inventory window asks it) and nothing known until its reply. One ask per item.
	 */
	FItem HeldItem(int32 Guid, const TSharedPtr<FACESession>& Session, TFunctionRef<void(int32 Guid)> Ask);
	/** An appraisal reply (the session's, or a test's): kept for an item asked for. */
	void TakeReply(const FACEAppraisalInfo& Info);
	/** How many quiet appraisals were asked (tests and the console). */
	int32 AskedCount();

	/** The facts of one read of the world, filled only with the option on, in a combat mode, with an enemy selected. */
	struct FFacts
	{
		bool bActive = false;
		int32 Mode = 0;
		int32 Target = 0;
		/** Meters, center to center: without height, with height; and the cylinder distance (edge to edge). Negative: not known. */
		float Flat = -1.f;
		float Full = -1.f;
		float Cylinder = -1.f;
		/** The target's feet above the character's (meters), and the two setup heights x scale (negative: not known). */
		float Rise = 0.f;
		float SelfHeight = -1.f;
		float TargetHeight = -1.f;
		/** The two positions the distances come from (the console's line, in @loc's form). */
		FACEPosition SelfAt;
		FACEPosition TargetAt;
		bool bCharge = false;
		/** By skill id: InitLevel + Ranks, and the buffed skill (Current). */
		TMap<int32, int32> Spellbook;
		TMap<int32, int32> Buffed;
		int32 Caster = 0;
		int32 CasterSpell = 0;
		FItem CasterItem;
		int32 Launcher = 0;
		FItem LauncherItem;
	};

	/** A slot judged against the facts. */
	struct FJudge
	{
		/** An attack slot in its own mode with every number known. */
		bool bJudged = false;
		/** A limit applies (melee without Use Charge Attack has none). */
		bool bLimit = false;
		float Limit = 0.f;
		float Distance = 0.f;
		bool bOut = false;
		/** Missile: the arc's farthest flat distance and the flat distance, and whether the arc reaches. */
		bool bArc = false;
		float Reach = 0.f;
		float Flat = 0.f;
		bool bArcReaches = true;
		/** Why it is not judged, for the console. */
		FString Why;
	};
	FJudge Judge(const PersonalUIShortcuts::FSlot& Slot, const FFacts& Facts, UACEDatSubsystem* Dat);

	void ResetForTests();
}
