#pragma once

#include "CoreMinimal.h"

class AACEPlayerController;
class AACEWorldEntityActor;
class FACESession;
class UACEClientSubsystem;
struct FACEWorldObject;

/**
 * New interface: the monsters the player fights, as one small service (the health bars above monsters are its first user; the
 * combat stage is meant to use it too).
 * - The mark: the first melee attack, missile attack or targeted spell sent at a monster marks it, by its guid, whoever sent it
 *   (by hand, a bar, the Action Deck or a plugin): FACESession::SendGameAction hands every action to OnActionSent (one marked line).
 *   Only attackable monsters: not players, not pets, not friendly creatures; a helpful spell (the spell table's Beneficial flag)
 *   marks nothing. Untargeted spells name no monster and mark nothing. Every later attack at a marked monster is remembered too.
 * - The health feed: FACESession::OnObjectHealth, the share per guid (UpdateHealth: the selected target, or every nearby creature
 *   with the server's health-bar subscription).
 * - The end of a mark: death (a health of 0, the dying motion or a corpse), the monster deleted, a portal or world change, logging
 *   out or a character change.
 * - The point above a creature: the top of its selection sphere (the DAT setup's, as the selection brackets use it), the visual
 *   bounds as the fallback.
 */
namespace PersonalCreatureWatch
{
	enum class EAttack : uint8
	{
		Melee,
		Missile,
		Spell,
	};
	const TCHAR* AttackName(EAttack Attack);

	/** A marked monster. Times are the service's clock (seconds). */
	struct FMark
	{
		int32 Guid = 0;
		double MarkedAt = 0.0;
		double LastAttack = 0.0;
		/** The last time its share changed (0: never). */
		double LastHealthChange = 0.0;
		bool bHealthKnown = false;
		float Health = 1.f;
		int32 Attacks = 0;
	};

	// --- Rules (no client) -----------------------------------------------------------------------------------------------------
	/** The target of a melee (0x0008), missile (0x000A) or targeted spell (0x004A) action; false for any other action. */
	bool ParseAttack(uint32 ActionType, const TArray<uint8>& Payload, int32& OutGuid, EAttack& OutAttack, int32& OutSpell);
	/** An attackable monster: a creature, not the player, not a player, not a pet, attackable (not dying, not a corpse). */
	bool IsMonster(const FACEWorldObject& Object, int32 PlayerGuid);
	/** A spell with the spell table's Beneficial flag (0x4). Unknown spells are not helpful. */
	bool IsHelpfulSpell(int32 SpellId);

	// --- Sources (the game's, or a test's) --------------------------------------------------------------------------------------
	/** The client (null: none); set by the new interface's subsystem. */
	void SetClientSource(TFunction<UACEClientSubsystem*()> Source);
	UACEClientSubsystem* Client();
	/** Tests: the world objects, the spell rule, the clock and the player (null functions: the game's). */
	void SetObjectSourceForTests(TFunction<bool(int32 Guid, FACEWorldObject& Out)> Source);
	void SetHelpfulSpellForTests(TFunction<bool(int32 SpellId)> Source);
	void SetClockForTests(TFunction<double()> Clock);
	void SetPlayerGuidForTests(int32 Guid);
	/** Tests: every game action the session sends (the one marked line in FACESession::SendGameAction) is handed here too. */
	void SetSentSinkForTests(TFunction<void(uint32 ActionType, const TArray<uint8>& Payload)> Sink);
	double Now();
	int32 PlayerGuid();
	bool FindObject(int32 Guid, FACEWorldObject& Out);

	// --- Events -------------------------------------------------------------------------------------------------------------------
	/** Every game action the session sends (the marked line in FACESession::SendGameAction calls this through the global hook). */
	void OnActionSent(uint32 ActionType, const TArray<uint8>& Payload);
	/** An attack at a guid: marks an attackable monster (true), remembers the time for a marked one; else nothing. */
	bool OnAttack(int32 Guid, EAttack Attack, int32 SpellId);
	/** A share of health (UpdateHealth). A share of 0 or less ends the mark (death). */
	void OnHealth(int32 Guid, float Fraction);
	/** The object was deleted: its mark ends. */
	void OnDeleted(int32 Guid);
	/** Every mark ends (portal or world change, logout, character change). */
	void Clear(const TCHAR* Why);
	/** Ends one mark (death seen on the client: the dying motion or a corpse). */
	void EndMark(int32 Guid, const TCHAR* Why);

	/**
	 * Once a tick from the new interface's subsystem: follows the client's session (its health and delete events), and ends every
	 * mark on a portal or world change, logout or a character change; ends the marks of monsters that died or are gone.
	 */
	void Tick();
	/** Tests: forgets the marks and the session (no log line). */
	void Reset();

	// --- What it knows -------------------------------------------------------------------------------------------------------------
	/** Automation build 3: when the player last sent an attack or a harmful spell at a monster (the service's clock); kept past the mark's end. 0: never. */
	double LastAttackAt();
	/** Scrolling Combat Text: the monster the last attack or harmful spell was sent at (0: none); kept past the mark's end. */
	int32 LastAttackGuid();
	const TMap<int32, FMark>& Marks();
	const FMark* FindMark(int32 Guid);
	/** Ends, for the log (the last few, newest last). */
	const TArray<FString>& RecentEnds();

	// --- The point above a creature --------------------------------------------------------------------------------------------------
	/** The world actor of a guid (the presenter's index, or a search in preview worlds). */
	AACEWorldEntityActor* FindActor(UWorld* World, int32 Guid);
	/** The selection sphere in the world (centre and radius, cm): the DAT setup's, rotated and scaled with the creature. */
	bool SelectionSphere(AACEPlayerController* PC, int32 Guid, FVector& OutCenter, float& OutRadius);
	/**
	 * The top centre of the creature on the screen, in viewport pixels: the top of its selection sphere facing the camera (where the
	 * selection brackets' square starts), else the top of its visual bounds. False when it is behind the camera or unknown.
	 */
	bool ScreenTopPx(AACEPlayerController* PC, int32 Guid, FVector2D& OutPx);
	/** The point ScreenTopPx projects, in the world (false when unknown). */
	bool WorldTop(AACEPlayerController* PC, int32 Guid, FVector& OutTop);
	/** A world point on the screen, in viewport pixels; false when it is behind the camera. */
	bool ProjectPx(AACEPlayerController* PC, const FVector& Point, FVector2D& OutPx);

	FString Describe();
}
