#pragma once

#include "CoreMinimal.h"

class FACESession;
class FOutputDevice;
class UACEDatSubsystem;

/**
 * New interface: Scrolling Combat Text (plan 52, decided by gvbz on 2026-12-12 and 2026-12-13). The reading and the matching; the
 * drawing is SPersonalCombatText (PersonalCombatTextWidget.h).
 * - What shows: above a monster, the player's damage to it (a critical hit apart), Evade when it evades the player's attack, Resist when
 *   it resists the player's spell. Above the player: damage taken, nothing else.
 * - Sources (server v179 checked): the player's melee and missile hits and the monster's evades from FACESession::OnCombatFeedback (a
 *   hit for 0 is told from an evade by the hit's chat line just before it); spell damage, resists and damage over time from the system
 *   chat lines (FACESession::OnChatMessage, no sender); hits on the player from their chat lines.
 * - Placement (gvbz, 2026-12-13; plan 52, "After the testing grounds"): two modes.
 *   Exact, where the server answered the capability ping with bit 64 (health feedback; Thwargle's server code): the client asks for the
 *   health change message 0xF7D2 (bit 1 of the 0xF7D0 kind 4 subscription, through the Health Bars' hook in SendVRSubscriptions) on a
 *   flat screen while the option is in effect. Each of the player's own lines or hit events is paired with the 0xF7D2 of the same amount
 *   on a monster of that name within PairSeconds either side; the entry goes on that monster. A killing blow's event carries the applied
 *   change (smaller than the line's): when no event of the same amount came, the line goes to the monster of that name whose smaller
 *   change came in the window, with the line's amount (at once when every monster of that name within 50 m is dying, else when the window ends).
 *   A 0xF7D2 with no line of the player's shows nothing. Lines with no 0xF7D2 (evade,
 *   resist, a hit for 0, an event that did not come) follow the selected rule.
 *   Selected, on any other server (and for those lines): entries only on the selected monster. Melee and missile hits and evades when
 *   the last melee or missile attack was sent at it. Spell damage, resists and damage over time when the line names it and no other
 *   monster of that name is within 50 m. With another of that name there: only the first damage or resist line after a cast sent at
 *   the selected monster, when the spell has one target (the DAT: IsSingleTarget), one line per cast, and only when every other cast
 *   sent in the CastGuardSeconds before it was single-target and got its line; nothing from rings, volleys, blasts or walls, no damage
 *   over time.
 *   Console personal.UI.CombatText exact <0|1|auto> overrides the mode (tests, gvbz's check); not saved.
 * - The option: off by default, saved in GameUserSettings.ini [Personal.UI] ScrollingCombatText. In effect only with the new interface
 *   on; off, no message is read (the session's events are not bound) and the entries are dropped.
 * - The motion (first values, tuned in game by the console verbs, kept per computer): rise 60 px in 1.2 s, fade over the last 0.4 s;
 *   a new entry on the same target pushes the older ones up one line. At most 6 entries per target and 48 in all, the oldest first.
 */
namespace PersonalCombatText
{
	inline constexpr const TCHAR* SettingsSection = TEXT("Personal.UI");
	inline constexpr const TCHAR* SettingsKey = TEXT("ScrollingCombatText");
	inline constexpr float MaxDistanceM = 50.f;
	inline constexpr int32 MaxPerTarget = 6;
	inline constexpr int32 MaxTotal = 48;
	/** A line and its 0xF7D2: at most this far apart, either order (the testing grounds measured up to 4 ms, one frame). */
	inline constexpr double PairSeconds = .2;
	/** Selected mode: a cast's line is looked for this long after the cast was sent. */
	inline constexpr double CastLifeSeconds = 10.0;
	/** Selected mode: the casts sent this long before a single-target cast must each have had their line for it to be trusted. */
	inline constexpr double CastGuardSeconds = 5.0;
	/** The server capability bit of the health change message, and the subscription bit that asks for it. */
	inline constexpr uint32 HealthFeedbackFlag = 64u;
	inline constexpr uint32 HealthFeedbackBit = 1u;
	/** The player's entries are kept under this target (not a guid). */
	inline constexpr int32 PlayerTarget = 0;

	// --- The option -------------------------------------------------------------------------------------------------------------
	bool IsOn();
	void SetOn(bool bOn, const TCHAR* Source);
	/** The option is on and the new interface is applied in the world. */
	bool IsInEffect();
	/** Tests: the new interface's state as IsInEffect reads it (unset: the game's). */
	void SetNewInterfaceForTests(TOptional<bool> bOn);

	// --- The tuning (screen pixels: drawn as at 100% at every Interface Scale; seconds) ---------------------------------------------
	struct FTuning
	{
		float RisePx = 60.f;
		float TimeS = 1.2f;
		float FadeS = .4f;
		float SizePx = 28.f;
		float CritPx = 42.f;
	};
	FTuning DefaultTuning();
	/** The values in effect: the saved ones, else the defaults. */
	FTuning Tuning();
	/** One value by its verb (rise, time, fade, size, crit), kept per computer. False for an unknown verb or a value out of range. */
	bool SetTuning(const FString& Verb, float Value);
	FString DescribeTuning();
	/** Tests: forgets the saved values. */
	void ClearTuningForTests();

	// --- Lines ----------------------------------------------------------------------------------------------------------------------
	enum class ELine : uint8
	{
		None,
		/** The player's spell damaged a monster (the projectile line, or the drain form). */
		SpellDamage,
		/** <Name> resists your spell. */
		Resist,
		/** Damage over time on a monster (nether, Aetheria, bleed); sent only with the server's show_dot_messages. */
		Dot,
		/** The chat line of the player's melee or missile hit (the client writes it from the hit's data). */
		PhysicalHit,
		/** <Name> evaded your attack. (! before v181) */
		Evade,
		/** A monster hit the player: melee or missile (the client's line), a spell, damage over time. */
		PlayerDamage,
	};
	struct FLine
	{
		ELine Kind = ELine::None;
		/** The monster's name (empty for the player's damage). */
		FString Name;
		int32 Amount = 0;
		bool bCritical = false;
	};
	/** A system chat line (no sender) of the given chat type. Any other line: None. */
	FLine ParseLine(const FString& Text, int32 Type);

	// --- Placement ------------------------------------------------------------------------------------------------------------------
	enum class ESource : uint8
	{
		Physical,
		Cast,
		Dot,
	};
	struct FCandidate
	{
		int32 Guid = 0;
		float DistanceM = 0.f;
	};
	enum class EMode : uint8
	{
		Exact,
		Selected,
	};
	/** The mode in use: the console's override, else Exact when the server's capabilities have bit 64. */
	EMode Mode();
	const TCHAR* ModeName(EMode Mode);
	/** The console's override (unset: auto). */
	void SetModeOverride(TOptional<EMode> Mode);
	TOptional<EMode> ModeOverride();
	/** The server's capability answer (0: none yet). */
	uint32 ServerCapabilities();
	/** The bits the option adds to the 0xF7D0 kind 4 subscription: bit 1 on a flat screen, in effect, with the server's bit 64. */
	uint32 SubscriptionBits(bool bHeadset, uint32 ServerCapabilities, bool bInEffect);
	/** The log line at login: "personal: combat text placement <exact|selected> (server capabilities 0x<bits>)" or "(no capability answer)". */
	FString PlacementLine(EMode Mode, uint32 ServerCapabilities);
	/**
	 * A spell with one target (not a ring, volley, blast, wall or untargeted): Thwargle's IsPluginSingleTargetOffensiveSpell, and when its DAT
	 * category is one of the war forms' (void magic's Nether Blast uses the war blasts' 135), a bolt, arc, streak or strike; a war spell of no
	 * known form is not; nor are the spells of the own short list MultiTargetSpells. Unknown spells: false.
	 */
	bool IsSingleTarget(int32 SpellId);
	/** The own short list: spells with several projectiles whose category is no war form's (Mana Blast, 3908: three bolts). */
	inline constexpr int32 MultiTargetSpells[] = {3908};
	/** The same from a given DAT (tests). */
	bool IsSingleTargetIn(UACEDatSubsystem& Dat, int32 SpellId);

	// --- Entries --------------------------------------------------------------------------------------------------------------------
	enum class EStyle : uint8
	{
		Damage,
		Critical,
		Word,
		Player,
	};
	struct FEntry
	{
		/** The monster's guid, or PlayerTarget. */
		int32 Target = 0;
		FString Text;
		EStyle Style = EStyle::Damage;
		double Born = 0.0;
		/** Counted from 1 (for the log). */
		int64 Serial = 0;
	};
	/** Adds an entry now (the oldest of its target or of all go first past the limits). */
	void Add(int32 Target, const FString& Text, EStyle Style);
	/** The entries, the oldest first. Entries older than the time are dropped first. */
	const TArray<FEntry>& Entries();
	void Expire(double Now);
	bool HasEntries();
	/** Called when an entry is added (the widget starts its tick); null: none. */
	void SetAddedHook(TFunction<void()> Hook);
	/** Tests: every entry as it is added (null: none). */
	void SetAddedForTests(TFunction<void(const FEntry&)> Sink);

	// --- The place above a monster (kill fix, 2026-12-13) ---------------------------------------------------------------------------
	/**
	 * A monster's place in the world is kept from the moment the client knows it was hit (its 0xF7D2, or the line or data event placed on
	 * it), so a monster that dies from its first hit still has its number where it stood. A place is dropped once no entry of the monster
	 * and no waiting 0xF7D2 of it needs it.
	 */
	/** The game's place above a monster now (the widget sets it: the top of its selection sphere); unset when unknown. */
	void SetPlaceHook(TFunction<TOptional<FVector>(int32 Guid)> Hook);
	/** Tests: the place above a monster now (null: the hook's). */
	void SetPlaceSourceForTests(TFunction<TOptional<FVector>(int32 Guid)> Source);
	/** Keeps the monster's place now, when known. */
	void KeepPlace(int32 Guid);
	/**
	 * Where a monster's entries are drawn: while it is alive, the place it has now (kept); dying, a corpse or gone, the kept place, else the
	 * place the client still has for it (kept). False: no place.
	 */
	bool PlaceOf(int32 Guid, bool bAlive, TFunctionRef<TOptional<FVector>()> SeenNow, FVector& Out);
	/** Drops the places no entry and no waiting 0xF7D2 needs. */
	void PrunePlaces();
	const TMap<int32, FVector>& KeptPlaces();
	/** Exact mode: the monster is dying or a corpse (the client's object; tests: PersonalCreatureWatch's object source). */
	bool IsDying(int32 Guid);

	/** The size of a style's text in pixels at a step. */
	int32 SizePx(EStyle Style, int32 Step);
	struct FPlaced
	{
		/** Index into Entries(). */
		int32 Index = 0;
		/** Above the start point, pixels (rise and push). */
		float OffsetPx = 0.f;
		float Alpha = 1.f;
	};
	/** A target's entries placed now, the newest first: each rises; a newer entry pushes the older ones up one line. */
	TArray<FPlaced> Layout(int32 Target, double Now, int32 Step);
	/** The gap between the push of two neighbouring entries (the line spacing beyond their half sizes), css px. */
	inline constexpr float LineGapCss = 8.f;
	/** The push takes this long to reach a full line. */
	inline constexpr double PushSeconds = .1;

	// --- The game -------------------------------------------------------------------------------------------------------------------
	/** FACESession::OnCombatFeedback. */
	void OnCombatFeedback(const FString& Name, int32 Damage, bool bDefender, bool bCritical);
	/** FACESession::OnChatMessage. */
	void OnChat(const FString& Text, const FString& Sender, int32 Type);
	/** FACESession::OnHealthFeedback (0xF7D2): a guid's health change. */
	void OnHealthFeedback(int32 Guid, int32 Change, uint32 Flags);
	/** Every game action the session sends (PersonalCreatureWatchSent): the melee, missile and spell attacks. */
	void OnActionSent(uint32 ActionType, const TArray<uint8>& Payload);
	/** An attack sent: melee or missile at a guid, or a spell (Target 0: untargeted). */
	void OnAttackSent(bool bSpell, int32 Target, int32 SpellId);
	/**
	 * Exact mode: a waiting line with a smaller loss of a dying monster of its name already there, every monster of its name dying, goes on
	 * that monster at once (a killing blow); the lines whose time to find their 0xF7D2 is over go by the killing blow, else the selected rule.
	 */
	void Flush(double Now);
	/** Tests: the monsters of a name within 50 m (null: the game's). */
	void SetCandidatesForTests(TFunction<TArray<FCandidate>(const FString& Name)> Source);
	/** Tests: the selected object (null: the game's). */
	void SetSelectedForTests(TFunction<int32()> Source);
	/** Tests: the server's capabilities (unset: the session's). */
	void SetServerCapabilitiesForTests(TOptional<uint32> Capabilities);
	/** Tests: which spells have one target (null: the DAT's). */
	void SetSingleTargetForTests(TFunction<bool(int32 SpellId)> Source);
	/** Once a tick from the new interface's subsystem: binds the session's events while in effect, unbinds them and drops the entries when not. */
	void Tick();
	/** Is the session's events bound (the option read messages)? */
	bool IsListening();
	/** Tests and logout: the entries and the bindings forgotten. */
	void Reset();
	/** The console's test: one entry of each kind on the selected monster, and the player's. */
	void ShowTest(FOutputDevice* Out);
	/** The mode in use and why (console, auto), with the server's capabilities. */
	FString DescribeMode();
	FString Describe();
	/**
	 * The test log (pre-merge, 2026-12-13): the lines written for each event, each 0xF7D2 in exact mode, each entry placed and each entry
	 * painted, are written only while this is on (personal.UI.CombatText log 1); off at start, not saved. The login line, the lines on the
	 * option coming into effect and on the subscription are always written.
	 */
	bool IsTestLog();
	void SetTestLog(bool bOn);
	/** Counts since the last Reset, for the log and the tests: lines read, entries added, lines that showed nothing, entries placed by
	 *  their 0xF7D2 (killing blows among them). */
	struct FCounts
	{
		int32 Lines = 0;
		int32 Entries = 0;
		int32 NoMonster = 0;
		int32 Paired = 0;
		int32 KillingBlows = 0;
	};
	const FCounts& Counts();
}
