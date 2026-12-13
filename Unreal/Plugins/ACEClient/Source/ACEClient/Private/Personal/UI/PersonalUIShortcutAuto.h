#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutModel.h"

class FACESession;

/**
 * New interface, after-merge build 4b (gvbz, 2026-12-01 and 2026-12-02; the analysis report 2026-12-02_UI_Build4b_Analysis): what the
 * Shortcut Menu does by itself, driven by its pass (every 0.15 s from the menu's tick, while the menu is shown; PersonalUIShortcutBars::Tick).
 * - Ammunition: a missile weapon (bow, crossbow, atlatl) wielded from a slot takes the ammunition of the nearest slot above it (the same
 *   column, the rows shown, the first one counted upward whose ammunition is exactly the weapon's kind). It is wielded once the weapon's swap
 *   is no longer pending, and only if the weapon was wielded; the client drops a second wield while one is pending.
 * - A summoning essence's slot (an item of cooldown group 213, known without an examine): two rows in its menu, Autocast and Autofill
 *   Spirit, saved with the slot (FSlot::bAutocast, bAutofill), and marks on the slot.
 * - Autocast (one slot at a time): in a combat mode the essence is used as its slot's use would, each time its cooldown has ended and the
 *   client is not busy; it waits while the player's own pet is out and at 0 uses. A refusal for skill, level, mastery or heritage turns it
 *   off; other refusals do not. In peace mode it does nothing. Automation build 3 (gvbz, 2026-12-05): only while the selected object is a
 *   creature that can be attacked and the character has, since it was selected, cast a spell at it or sent a melee or missile attack
 *   at it; a new selection, no selection, the creature's death or leaving the combat mode starts the count again (IsEngaged).
 * - Autofill Spirit: in peace mode, with the client not busy, an essence with fewer uses left than Autofill Spirit Below gets the first
 *   Encapsulated Spirit (class id 49485) the character carries used on it (a full refill, one spirit; the server puts the character in
 *   peace mode, so it never acts in a combat mode). With none carried the notice NoSpiritLine shows once, again only after a spirit was
 *   found or the row was switched off and on.
 * The calls go through PersonalUIShortcutBars::UseCalls (the client's, or a test's).
 */
namespace PersonalUIShortcutAuto
{
	using PersonalUIShortcutBars::FWorld;
	using PersonalUIShortcuts::FBook;
	using PersonalUIShortcuts::FSlot;

	/** Retail's cooldown group of the summoning essences (Thwargle's ACEPetDevice.h; custom essences may differ). */
	inline constexpr int32 EssenceCooldown = 213;
	/** The menu rows of an essence's slot. */
	inline constexpr const TCHAR* AutocastRow = TEXT("Autocast");
	inline constexpr const TCHAR* AutofillRow = TEXT("Autofill Spirit");

	/** The Encapsulated Spirit's class id. */
	inline constexpr int32 SpiritClass = 49485;
	inline constexpr const TCHAR* NoSpiritLine = TEXT("No Encapsulated Spirit Available in Inventory");
	/** After an Autocast use the pass waits this long before the next (the server's cooldown arrives in between). */
	inline constexpr double ActWaitSeconds = 3.0;
	/** A refusal heard this long after an Autocast use belongs to it. */
	inline constexpr double RefusalSeconds = 5.0;

	/** The longest wait for a weapon's swap; after it the ammunition is dropped (the client's own swap gives up after 15 s). */
	inline constexpr double AmmoWaitSeconds = 20.0;

	// --- Telling items apart (from the create message, no examine) ----------------------------------------------------------------
	/** A launcher: wielded in the missile weapon slot with an ammunition kind (a thrown weapon has none). */
	bool IsMissileWeapon(const FACEWorldObject& Item);
	/** Ammunition: wielded in the ammunition slot. */
	bool IsAmmo(const FACEWorldObject& Item);
	/** Wielded by the player. */
	bool IsWielded(const FACEWorldObject& Item, int32 Player);
	/** A carried item by id (null: none). */
	const FACEWorldObject* Find(const FWorld& W, int32 Guid);
	/**
	 * The carried item a slot means here: its own id when that is carried and matches, else the matching one with the lowest id. Spent items
	 * (0 uses) count, unlike the use's readiness rule.
	 */
	const FACEWorldObject* ItemOf(const FSlot& Slot, const FWorld& W);
	/** A summoning essence: its cooldown group. */
	bool IsEssence(const FACEWorldObject& Item);
	/** An item slot whose carried item is an essence. */
	bool IsEssenceSlot(const FSlot& Slot, const FWorld& W);

	// --- The marks' facts ----------------------------------------------------------------------------------------------------------
	/**
	 * Read again with every read of the world and after every redraw (never per frame): the uses left of the essence of each slot that has a
	 * row on, and whether the character is in peace mode (a mode change still pending keeps the last; out of the world: peace).
	 */
	void ReadMarks(const FBook& Book, const FWorld& W);
	/** The uses left of the essence of a slot with a row on (Structure), -1 when none is carried or the slot has no row on. */
	int32 UsesLeft(int32 Page, int32 Place);
	bool IsPeace();
	/**
	 * Fixes after build 4b: the carried item whose uses an item slot shows: the one a use takes (the readiness rule: not spent, the slot's
	 * own id first, else the lowest id); with only spent ones carried, ItemOf. Null when none is carried.
	 */
	const FACEWorldObject* UsesItemOf(const FSlot& Slot, const FWorld& W);
	/**
	 * Fixes after build 4b: the uses left (Structure, at least 0) shown on an item slot of any page whose item has a full count of uses
	 * (MaxStructure above 0), -1 otherwise. Read with the marks' facts (each read of the world and each redraw), never per frame.
	 */
	int32 UsesShown(int32 Page, int32 Place);
	/** Fixes after build 4b: an item slot's carried item is a summoning essence (the same reads). */
	bool IsEssenceShown(int32 Page, int32 Place);

	// --- Ammunition ---------------------------------------------------------------------------------------------------------------
	/**
	 * The ammunition above a place of a page: the same column, the rows above it among the rows shown, counted upward; the first slot whose
	 * carried item is ammunition of exactly AmmoType (the server's check). Anything else is passed over. 0 for none.
	 */
	int32 AmmoAbove(const FBook& Book, int32 Page, int32 Place, int32 Rows, int32 AmmoType, const FWorld& W);
	/**
	 * A slot's item was used (Item and W as they were at the press; Serial the world's read count then). A missile weapon not yet wielded
	 * waits with the ammunition above it for the pass. A weapon already held goes back in the pack as before; nothing is waited for.
	 */
	void ItemUsed(const FBook& Book, int32 Page, int32 Place, int32 Rows, const FACEWorldObject& Item, const FWorld& W, int64 Serial, double Now);
	/** The ammunition waiting for its weapon, or 0. */
	int32 PendingAmmo();
	/**
	 * The swap's fix (2026-12-04; the research report 2026-12-04_UI_SwapResearch, cause C): the ammunition step never changes worn
	 * ammunition in a combat mode. The server's reload chain keeps the ammunition it was made with: stowed then, the old one is drawn in
	 * the hand and the new one is not. So, when the weapon's swap has ended:
	 * - the worn ammunition is of the class of the one above (the same stack, or another stack of it): nothing;
	 * - other ammunition is worn (another class: Fire Arrows are not Arrows) and the character is not in peace mode: nothing; a change of
	 *   ammunition in a combat mode happens only inside the peace-first sequence below, in peace mode;
	 * - none is worn, or the character is in peace mode: the ammunition above is wielded, as before.
	 */
	/** Two items of one class: the class id (the name, icon and item type when one has none). */
	bool SameClass(const FACEWorldObject& A, const FACEWorldObject& B);
	/**
	 * The character is in peace mode: the server confirmed it, or it has sent no mode since login and the client's own is peace. A mode
	 * change that is pending is not peace mode.
	 */
	bool InPeace(const FWorld& W);

	// --- Fix round B (2026-12-03): the swap between missile weapons in a combat mode ---------------------------------------------------
	// The analysis report 2026-12-03_UI_Checks_Analysis, Part B. The server refuses a launcher while ammunition of another kind is worn, so
	// the client stows it; done in a combat mode, the server leaves that mode on the way and several requests for missile mode raced. So,
	// only when ammunition of another kind than the launcher's is worn (by AmmoType, no shared bit) and the press comes in a combat mode
	// (one the server confirmed), the slot's use is this sequence, one request at a time, each after the one before was confirmed:
	//   1. peace mode asked; wait until the server confirmed it;
	//   2. the launcher wielded (the session stows the old ammunition and launcher first); wait until no swap is pending and it is worn;
	//   3. the ammunition of the slot above wielded; wait the same way;
	//   4. missile mode asked, once.
	// Each wait has a limit; when one runs out, or a wield was refused, the sequence stops where it is with no further request. With no
	// fitting ammunition above: steps 1 and 2, the character stays in peace mode and the notice OutOfAmmoLine shows. Every other press (the
	// same kind worn, no ammunition worn, a press in peace mode or with no confirmed mode, a weapon that is no launcher) is as before,
	// with nothing added.
	//
	// The swap's fix (2026-12-04; the research report 2026-12-04_UI_SwapResearch, choice 2): the sequence is the slot's use for every
	// swap between launchers from a confirmed combat mode, the same kind included (bow to bow). Through his session such a swap leaves
	// about 3 s of stance animation queued on the server; a press before it has drained puts the character out of combat mode. Through
	// peace mode it does not, and it is faster. Step 3 is then: the ammunition of the slot above is wielded when it is of another class
	// than the worn one, or none is worn; otherwise the worn ammunition stays and the step is skipped. With no fitting ammunition worn
	// or above at that point the character stays in peace mode with OutOfAmmoLine. Missile mode is asked with no wait before it.
	// The same day, by the fix's measurement on ace-test (30 swaps a run at 2 s and 1 s between presses: bow to sword 6 and 14 out of
	// combat mode through his session, bow to wand 10 and 15; through peace mode 0 in all four, and the confirmed mode comes sooner):
	// the sequence is also the slot's use from a launcher to another weapon (a melee or two handed weapon, a caster, a thrown weapon)
	// and from another weapon to a launcher. There the weapon is brought in by his own item use (it picks the place and stows the
	// weapon held), and the mode asked at the end is the weapon's (SwapModeOf). With nothing held the rule of fix round B stays (the
	// sequence only when ammunition of another kind is worn). Between two weapons that are no launchers nothing is changed.
	/** Where the sequence stands. */
	enum class ESwapStep : uint8
	{
		None,
		/** Peace mode was asked. */
		Peace,
		/** The launcher's wield was sent. */
		Weapon,
		/** The ammunition's wield was sent. */
		Ammo,
		/** The swap's fix: the weapon's mode was asked (missile for a launcher); the server's answer is waited for. */
		Mode,
	};
	/** The longest wait for the server's peace mode. */
	inline constexpr double SwapPeaceWaitSeconds = 10.0;
	/** The longest wait for the launcher's, and for the ammunition's, wield (as AmmoWaitSeconds). */
	inline constexpr double SwapWieldWaitSeconds = 20.0;
	/** The notice when the launcher has no fitting ammunition in the slot above (the server's own words for it). */
	inline constexpr const TCHAR* OutOfAmmoLine = TEXT("You are out of ammunition!");
	/** The ammunition the player wears, or null. */
	const FACEWorldObject* WornAmmo(const FWorld& W);
	/** The launcher the player holds (a missile weapon with an ammunition kind), or null. */
	const FACEWorldObject* WornLauncher(const FWorld& W);
	/** The weapon the player holds: worn as a melee, missile or two handed weapon, or held (a caster). Null: none. */
	const FACEWorldObject* WornWeapon(const FWorld& W);
	/**
	 * The combat mode a weapon is used in: missile for a launcher or a thrown weapon, magic for a caster, melee for a melee or two
	 * handed weapon; 0 for anything else.
	 */
	int32 SwapModeOf(const FACEWorldObject& Item);
	/**
	 * The press is the sequence's: a confirmed combat mode and a weapon not yet wielded, which is a launcher while another weapon is
	 * held (a launcher included) or ammunition of another kind is worn (fix round B), or another weapon while a launcher is held.
	 */
	bool NeedsPeaceFirst(const FACEWorldObject& Item, const FWorld& W);
	/**
	 * Asked before an item slot's use is made (Item and W as at the press). True: the use is not made, the sequence has it: it starts
	 * here (peace mode asked), or it runs and the press is a weapon slot's (KeepPress). The use of an item that is no weapon while it
	 * runs returns false and ends nothing: that use goes on as always.
	 */
	bool TakeItemUse(const FBook& Book, int32 Page, int32 Place, int32 Rows, const FACEWorldObject& Item, const FWorld& W, int64 Serial, double Now);
	/** Where the sequence stands now (None: not running). */
	ESwapStep SwapStep();

	// --- The swap's fix (2026-12-04): a press during a running swap (the research's cause D, choice 3) ----------------------------------
	// The sequence runs from its peace request until the server has answered its missile request (the step Mode; without an answer in
	// SwapModeWaitSeconds it ends there). While it runs, a press on a weapon slot does not take the old path (stow and wield through his
	// session, in the middle of the sequence) and does not end the sequence:
	// - a press on the slot of the launcher the sequence is bringing in is dropped, and with it a press kept before (the last press says
	//   which weapon is wanted, and that one is coming);
	// - a press on any other weapon slot is kept, the last one only, and run as a new press of that slot (UseAt) when the sequence has
	//   ended, however it ended.
	// A press on a slot that is no weapon is used as always and ends nothing.
	/** The longest wait for the server's answer to the missile request (the session's own wait for a mode answer). */
	inline constexpr double SwapModeWaitSeconds = 5.0;
	/** A weapon: wielded as a melee, missile or two handed weapon, or held (a caster). */
	bool IsWeapon(const FACEWorldObject& Item);
	/**
	 * A slot's press while the sequence runs (asked before the readiness rules refuse a busy client). True: the press is the sequence's,
	 * kept or dropped, and nothing is sent for it now. False: the sequence does not run, or the item is no weapon.
	 */
	bool KeepPress(int32 Page, int32 Place, const FACEWorldObject& Item);
	/** The item of the press kept for after the sequence, or 0. */
	int32 KeptPress();

	// --- Autocast -----------------------------------------------------------------------------------------------------------------
	/**
	 * A server text that refuses a use for a requirement: skill or attribute too low, a skill to specialize, the level, the mastery, the
	 * heritage (WorldObject_Use.cs and PetDevice.cs, in the client's wording).
	 */
	bool IsRequirementRefusal(const FString& Text);
	/** A chat line heard (the session's; tests call it): a requirement refusal soon after an Autocast use turns Autocast off for that slot. */
	void Heard(const FString& Text, double Now);
	/** Listens to this session's chat lines (once per session). */
	void Listen(const TSharedPtr<FACESession>& Session);

	// --- Automation build 3: the enemy the essence's Autocast needs -----------------------------------------------------------------------
	/** The selection changed (the session's; tests call it): the count starts again for the new one. */
	void SelectionChanged(int32 Guid, double Now);
	/** A spell cast through the held caster at a target (a wand slot's use; the session's use request, tests call it). */
	void WandCast(int32 Target, double Now);
	/**
	 * A combat mode, the selected object a creature that can be attacked, and an attack or spell sent at it since it was selected and
	 * since the combat mode was entered. Read by the pass; a read outside these starts the count again.
	 */
	bool IsEngaged(const FWorld& W, double Now);

	// --- Autofill Spirit -------------------------------------------------------------------------------------------------------------
	/** The spirit to use: the carried Encapsulated Spirit with the lowest id, or 0. */
	int32 SpiritIn(const FWorld& W);
	/** A slot's Autofill Spirit row was switched: its notice of no spirit may show again. */
	void RowSwitched(int32 Page, int32 Place);

	// --- The pass -------------------------------------------------------------------------------------------------------------------
	/** One run of the pass on a world read after the press (Serial counts the reads). */
	void Pass(const FBook& Book, const FWorld& W, int64 Serial, double Now);
	/** Everything back as at the start. */
	void Reset();
}
