#pragma once

#include "CoreMinimal.h"

/**
 * Research into the weapon swap (2026-12-04): a trace of what a swap sends, what the server answers and what the client holds, one line
 * each with a time in milliseconds, in a file under Personal\Logs\SwapTrace. Off by default; personal.SwapTrace 1 starts a new file,
 * 0 ends it. It changes nothing in the game.
 *
 * Seen directly:
 * - sent: every game action (the marked line in FACESession::SendGameAction, through PersonalCreatureWatchSent), with the item and the
 *   mode for GetAndWieldItem, PutItemInContainer and ChangeCombatMode; movement is left out;
 * - received: chat lines (the server's out of ammunition line among them), the player's motion (stance and action), AttackDone, and
 *   InventoryServerSaveFailed (the session's log line).
 * Seen through the session's broadcasts, with no line of their own in his code:
 * - ParentEvent and a held item's WieldItem (both end in one attachment broadcast; told apart by the item's position sequence, which
 *   only ParentEvent moves);
 * - PickupEvent, a ParentEvent with no parent and InventoryPutObjInContainer (all end in one broadcast that removes the picture; told
 *   apart by the item's state at that moment). One the session drops for an old sequence is not seen.
 * Read each frame instead (a line when it changes): the CombatMode property (its count of arrivals and its value), WieldItem of
 * ammunition (the worn ammunition), and the state: the confirmed mode, the worn launcher and weapon, the worn ammunition, its parent
 * (in the hand or not), which ammunition is drawn in the world, whether a swap is pending, and the own sequence's step.
 */
namespace PersonalSwapTrace
{
	/** What a frame's read holds (also for the runner's notes). */
	struct FState
	{
		bool bInWorld = false;
		int32 Player = 0;
		/** The mode the server confirmed (1 peace, 2 melee, 4 missile, 8 magic), 0 while a change is pending. */
		int32 Confirmed = 0;
		/** The client's own mode (set at once by a request), the server's CombatMode property, and the request not yet answered. */
		int32 ClientMode = 0;
		int32 ServerMode = 0;
		int32 PendingMode = 0;
		int32 DeferredMode = INDEX_NONE;
		uint32 ModeArrivals = 0;
		/** Worn: the launcher, the other weapon (melee, two handed or held), the ammunition. */
		int32 Launcher = 0;
		int32 Weapon = 0;
		int32 Ammo = 0;
		int32 AmmoKind = 0;
		int32 LauncherKind = 0;
		int32 AmmoStack = 0;
		/** The worn ammunition's parent: in the hand when the parent is the player and the place is not 0. */
		bool bAmmoInHand = false;
		int32 AmmoParentPlace = 0;
		/** Every carried ammunition with the player as its parent, and every one that has a picture in the world (its actor, not hidden). */
		TArray<int32> InHand;
		TArray<int32> Drawn;
		/** The session's swap: the item waited for, the stows left, whether its wield went out, the mode it restores. */
		int32 SwapItem = 0;
		int32 SwapStows = 0;
		bool bSwapWieldSent = false;
		int32 SwapRestoreMode = 0;
		/** The own sequence's step (PersonalUIShortcutAuto::ESwapStep) and the ammunition waiting for its weapon. */
		int32 OwnStep = 0;
		int32 OwnAmmoWait = 0;
		bool bAttack = false;
		uint32 Stance = 0;
	};

	bool IsOn();
	/** The state now (the client's). */
	FState Read();
	/** A state in the trace's words, on one line. */
	FString Describe(const FState& S);
	/** An item in the trace's words: its id and name. */
	FString ItemWords(int32 Guid);
	/** A line of the caller's, with the trace's time (nothing while off). */
	void Line(const FString& Text);
	/** A sent game action (from PersonalCreatureWatchSent). */
	void Sent(uint32 ActionType, const TArray<uint8>& Payload);
}
