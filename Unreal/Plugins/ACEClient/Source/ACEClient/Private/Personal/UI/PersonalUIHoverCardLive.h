#pragma once

#include "CoreMinimal.h"
#include "Layout/SlateRect.h"
#include "Personal/UI/PersonalUIHoverCard.h"

class SPersonalUIHoverCard;
class SPersonalUIPopupAnchor;
class SWidget;
struct FACEAppraisalInfo;

/**
 * New interface, Hover Descriptions (plan 56): the option and the card in the game.
 * - The option: Settings, Config, User Interface Options, directly after Scrolling Combat Text; on at first, at once, saved per
 *   computer in GameUserSettings.ini [Personal.UI] HoverDescriptions. In effect only with the new interface on. Off, every
 *   tooltip is as before and the Spellbook's and the effects window's rows show none.
 * - A slot that shows an item's or a spell's tooltip asks OpenItem or OpenSpell at the moment its tooltip would open. True: the
 *   card is open on the slot's own popup anchor (as a tooltip: it takes no clicks, and closes on leaving the slot or on any
 *   press). False: the slot shows its tooltip as before (the option off, or nothing known of the item).
 * - The card is made once when it opens. An item the client has no details of (not in the item database and not asked here
 *   before) shows the simple card and gets one quiet appraisal (PersonalUIAuto::MarkQuiet and RequestBackgroundAppraisal); when
 *   its reply comes while the card is open, the card becomes the full card in place. One request an item; none while one is
 *   waiting, none for an item the client does not know.
 * - Nothing here runs per frame: a card changes only on an appraisal's reply (the session's event). While a card is held, its
 *   slot and item are checked five times a second (CheckHeld).
 * - Holding Shift (prompt 2, 2026-12-14), for an item's card only (a spell's card has nothing to open): while Shift is down the open
 *   card is held. It stays when the pointer leaves its slot (the slot's tooltip path asks KeepOnLeave), the pointer can move onto it,
 *   and a spell row or the Enchantments line under the pointer gets its light band and a second window beside it: the spell's card,
 *   or the Enchantments window (every enchantment's name with its short effect line). At the card's right, at its left where there
 *   is no room, kept on the screen (PlaceSide). Moving to another row swaps it; leaving the rows closes it. Shift pressed before the
 *   card opens holds it once it opens. Releasing Shift closes the second window, and the card too unless the pointer rests on the
 *   card's own slot. A press closes the card as before; Shift and a click on a slot select a range as before. Shift is read from key
 *   events (PersonalUIControls::SetKeyListener).
 * - Prompt 3: a held card closes, with its second window, when the game loses focus (Shift then counts as up, as its release is
 *   not seen while another program is in front), and when its slot goes away (the item moved or used up, its window closed: the
 *   slot's widget is gone) or the client no longer has its item.
 * - The short effect lines (EffectLine) come from the bundled file Data/Personal/UI/SpellEffects.txt, made by
 *   Personal/Tools/Make-SpellEffects.py from the test server's world database, and read once, at the first use.
 * Console: personal.UI.HoverCard log | on | off | card <hex item id> | spell <id> (the last two log that card row by row, for runs) |
 * hots (the open card's place and the middle of each row that opens a second window, for runs).
 */
namespace PersonalUIHoverCard
{
	inline constexpr const TCHAR* OptionLabel = TEXT("Hover Descriptions");
	inline constexpr const TCHAR* SettingsSection = TEXT("Personal.UI");
	inline constexpr const TCHAR* SettingsKey = TEXT("HoverDescriptions");
	/** A request with no reply after this long is no longer waited for (the item can be asked once more). */
	inline constexpr double AnswerSeconds = 10.0;
	/** How often a held card's slot and item are checked (CheckHeld), only while it is held. */
	inline constexpr float HeldCheckSeconds = 0.2f;

	bool IsOn();
	void SetOn(bool bOn, const TCHAR* Source);
	/** Config's Defaults: on. True when it changed. */
	bool SetDefault();
	/** On, with the new interface on. */
	bool IsInEffect();
	void SetNewInterfaceForTests(TOptional<bool> bActive);

	/** What the game gives a card (tests: stand-ins). */
	struct FEnv
	{
		/** The item as the client has it now, with the details the item database or an earlier hover has; false: not known. */
		TFunction<bool(int32 Guid, FItem& Out)> Item;
		TFunction<FViewer()> Viewer;
		FNames Names;
		TFunction<bool(int32 SpellId, FSpell& Out)> Spell;
		/** Sends the quiet appraisal. */
		TFunction<void(int32 Guid)> Request;
		TFunction<double()> Now;
		/** The details of an appraisal's reply. */
		TFunction<TSharedPtr<const PersonalUIItemDb::FDetails>(const FACEAppraisalInfo& Info)> Details;
		/** The pointer rests on a slot now (Shift released: the card stays only then). */
		TFunction<bool(const TSharedPtr<const SWidget>& Slot)> OverSlot;
		/** A spell's short effect line (unset: the bundled file's); empty: none. */
		TFunction<FString(int32 SpellId)> Effect;
	};
	void SetEnvForTests(TOptional<FEnv> Env);

	/**
	 * Where a card goes for a pointer (desktop pixels): just past the cursor's picture at its lower right (Offset, PersonalUITipPlace);
	 * left of the pointer where it does not fit at the right; moved up as far as it must to stay inside Bounds. It never covers
	 * the pointer.
	 */
	FVector2D Place(FVector2D Pointer, FVector2D Offset, FVector2D Size, const FSlateRect& Bounds);

	/** Slot: the piece that shows the item (its going away closes a held card); none: only the item is checked. */
	bool OpenItem(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, int32 Guid, FVector2D Pointer, const TSharedPtr<const SWidget>& Slot = nullptr);
	bool OpenSpell(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, int32 SpellId, FVector2D Pointer);
	/**
	 * Plan 57: the card of a Global Inventory row, from the item database's record (FromRecord). bLive: the item is the logged-in
	 * character's and outside a storage; when the client knows it, the card is the one its slot shows (and may ask its quiet
	 * appraisal). Otherwise the record's card, and nothing is appraised: an item of another character never is. Alive: true while the
	 * row is still shown; a held card closes when it goes (CheckHeld). Shift holds it as a slot's card.
	 */
	bool OpenRecord(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, const PersonalUIItemDb::FItem& Record, bool bLive, FVector2D Pointer, TFunction<bool()> Alive);
	/** The open card was made from a record (OpenRecord without the client's object). */
	bool IsRecordCard();
	/** The card open on an anchor; null: none (a tooltip, a menu, nothing). */
	TSharedPtr<SPersonalUIHoverCard> CardOn(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor);

	// --- Holding Shift ----------------------------------------------------------------------------------------------------------
	/** A Shift key went down or up (the key listener; tests). */
	void SetShift(bool bLeft, bool bDown);
	bool IsShiftDown();
	/** An item's card is open and held, on any anchor, or on this one. */
	bool IsHeld();
	bool IsHeldOn(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor);
	/**
	 * Asked by a slot's tooltip path when the pointer has left the slot (never on a press): true when the card on the anchor is held,
	 * so it stays open. Slot: the piece the pointer left (the card's own slot).
	 */
	bool KeepOnLeave(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, const TSharedPtr<const SWidget>& Slot);
	/** The game gained or lost focus (the application's activation event; tests). Lost: Shift counts as up and a held card closes. */
	void SetActive(bool bActive);
	/** A held card whose slot went away, or whose item the client no longer has, closes: true then. Run while a card is held; tests. */
	bool CheckHeld();
	/**
	 * Where the second window goes (desktop pixels): 2 css px right of the card, left of it where it does not fit at the right, moved
	 * in to stay inside Bounds. A spell's card with its top 11 design px above the row's band (RowPx, pixels in the card); the
	 * Enchantments window with its foot on the card's foot, its top never above the card's.
	 */
	FVector2D PlaceSide(const FSlateRect& Card, const FIntRect& RowPx, FVector2D Size, const FSlateRect& Bounds, bool bEnchantments, int32 Step);
	/**
	 * The second window of a card's hot part (an index of its layout's Hots), set on the card beside it: the spell's card of a spell
	 * row, the Enchantments window of the Enchantments line. CardAt: the card's top left (desktop pixels). False: none (no such part,
	 * a spell the table does not have).
	 */
	bool OpenSide(const TSharedRef<SPersonalUIHoverCard>& Card, int32 Hot, FVector2D CardAt, const FSlateRect& Bounds);
	/** The Enchantments window's lines for a card: each enchantment's short effect line, else the game's sentence of its spell. */
	TArray<FEnchantLine> EnchantLines(const FCard& Card);

	// --- The short effect lines ---------------------------------------------------------------------------------------------------
	inline constexpr const TCHAR* EffectsFile = TEXT("SpellEffects.txt");
	/** The file's lines "<spell id><tab><line>" (a line starting with # is a note) as a table; how many it took. */
	int32 ParseEffects(const FString& Text, TMap<int32, FString>& Out);
	/** A spell's short effect line from the bundled file, read at the first call; empty: the spell has none. */
	FString EffectLine(int32 SpellId);
	/** How often the file was read (once), and how many lines it has. */
	int32 NumEffectLoads();
	int32 NumEffects();
	/** Tests: read from another file (unset: the bundled one), and forget what was read. */
	void SetEffectsFileForTests(TOptional<FString> Path);
	/** The cards as they would open, without an anchor (tests, the pictures). False: no card. */
	bool MakeItemCard(int32 Guid, FCard& Out);
	bool MakeSpellCard(int32 SpellId, FCard& Out);

	/** An appraisal's reply: kept for the item, and the open card of that item laid out again. */
	void TakeReply(const FACEAppraisalInfo& Info);
	/** The quiet appraisals sent since the start (or the reset), and whether one is waited for. */
	int32 NumRequests();
	bool IsWaiting(int32 Guid);
	/** The time between the last simple card's request and its reply (seconds; below 0: none yet). */
	double LastWaitSeconds();
	void ResetForTests();
	FString Describe();

	/**
	 * The rest on a row that has no tooltip of its own (the Spellbook's spells, the effects window's rows): asked once a tick by the
	 * row's page with the spell under the pointer (0: none). After half a second on one row its card opens on the page's anchor;
	 * it closes when the pointer leaves the row or a button is pressed. Nothing opens while the option is off, or while the anchor
	 * shows something else.
	 * The page finds the row under the pointer only when the pointer has moved or its list has changed (FRowUnder), not at each tick.
	 */
	struct FRowRest
	{
		void Tick(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, int32 SpellUnderPointer, double Now);
		bool IsOpen() const { return bOpen; }

	private:
		int32 Spell = 0;
		double Since = 0.0;
		bool bDone = false;
		bool bOpen = false;
	};

	/**
	 * The row under the pointer, looked for only when something changed: the pointer's place, or the list (Revision: any number the
	 * page changes with its rows, their order or their scroll place). Get calls Find then, and gives the last answer otherwise.
	 */
	struct FRowUnder
	{
		int32 Get(FVector2D Pointer, uint32 Revision, TFunctionRef<int32()> Find);
		/** How often Find ran (tests). */
		int32 Finds = 0;

	private:
		FVector2D LastPointer = FVector2D(-1e9, -1e9);
		uint32 LastRevision = MAX_uint32;
		int32 Last = 0;
	};
}
