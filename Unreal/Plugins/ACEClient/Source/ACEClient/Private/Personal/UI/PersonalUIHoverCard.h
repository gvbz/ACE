#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIItemDbStore.h"

/**
 * New interface, Hover Descriptions (plan 56, 2026-12-14): the card shown on hovering an item or a spell, in place of the small
 * tooltip. This file is the card's content and its layout, with no Slate and no client, so both are tested alone:
 * - FItem, FViewer, FSpell: what the card is made from (the item as the client has it and its appraised details from the item
 *   database's store; the character, for Requires; a spell's rows from the spell table).
 * - FCard: the head and the sections in the standard's order (Package_Check_Findings_Plan.md, "The card's standard"). A section
 *   with nothing to show is not in the card.
 * - FLayout: the card drawn at a step: every text, box, bar, rule and icon at its place in pixels, with the cuts and the wrapped
 *   lines made. Built once when the card opens and when its details change; the widget only paints it.
 * The option, the hover and the quiet appraisal are in PersonalUIHoverCardLive.h; the widget in PersonalUIHoverCardWidget.h.
 */
namespace PersonalUIHoverCard
{
	/**
	 * The card's width in css px. 304 as designed (gvbz, 2026-12-12); since 2026-12-14 the whole card is scaled by 15/13, so 351:
	 * every size and distance of the 304 design times 351/304, rounded to a whole css px (Scaled), with the text sizes of EFont.
	 */
	inline constexpr int32 WidthCss = 351;
	inline constexpr int32 DesignWidthCss = 304;
	/** A size or distance of the 304 design at the card's size: times 351/304, a whole css px. */
	float Scaled(float DesignCss);
	/** A Ratings row holds this many cells; a cell is as wide as one of them however few the item has. */
	inline constexpr int32 RatingsAcross = 4;
	/** The text's limits: on a card with Spells or protections, and on a short card. */
	inline constexpr int32 TextLinesLong = 3;
	inline constexpr int32 TextLinesShort = 6;

	enum class EInk : uint8
	{
		White,
		Muted,
		Gold,
		Green,
		Red,
		Spell,
	};
	const TCHAR* InkName(EInk Ink);

	enum class ESection : uint8
	{
		Main,
		Protections,
		Ratings,
		Properties,
		Tags,
		Spells,
		Requires,
		Enchantments,
		Text,
		Foot,
	};
	const TCHAR* SectionName(ESection Section);

	enum class ERow : uint8
	{
		/** A label with a large value at the right (Armor Level, Damage, Damage Modifier). */
		Big,
		/** A label with a value at the right. */
		Row,
		/** A section's title, with a muted text at the right (Spellcraft 200, 8 active). */
		Title,
		/** One of the eight protections: Icon is its place (0 slashing to 7 nether), Label its word, Value its number. */
		Protection,
		/** The tags, each a small plate (Items). */
		Chips,
		/** Small figures side by side: Items the values, Items2 the labels; Across: how many share the row. */
		Cells,
		/** A spell: Icon its id, Label its name, Value its note (cast on use). */
		Spell,
		/** A bar under a label and a value: Mana (blue, Note: the cost line) and Uses (gold). */
		Bar,
		/** One short line in the note size (the Enchantments line). */
		Note,
		/** A text wrapped by words, at most MaxLines lines, the last cut with ... (bSmall: the muted ingredients line). */
		Para,
		/** Value and Burden: Label the value, Value the burden. */
		Foot,
	};

	struct FRow
	{
		ERow Kind = ERow::Row;
		FString Label;
		FString Value;
		EInk LabelInk = EInk::Muted;
		EInk ValueInk = EInk::White;
		TArray<FString> Items;
		TArray<FString> Items2;
		/** Cells: each value's ink (empty: white). */
		TArray<EInk> ItemInks;
		FString Note;
		/** Bar: 0 to 1. */
		float Share = 0.f;
		bool bBlue = false;
		int32 Icon = 0;
		int32 MaxLines = TextLinesLong;
		bool bSmall = false;
		/** Cells: how many share the row's width (0: as many as there are). */
		int32 Across = 0;
	};

	struct FSection
	{
		ESection Id = ESection::Main;
		TArray<FRow> Rows;
	};

	/** The head's picture: an item's icon as the Backpack draws it, or a spell's. */
	struct FIcon
	{
		int32 Spell = 0;
		int32 Icon = 0;
		int32 Overlay = 0;
		int32 Underlay = 0;
		int32 Effects = 0;
		int32 ItemType = 0;
	};

	struct FCard
	{
		FString Name;
		/** The muted line under the name. */
		FString Sub;
		FIcon Icon;
		TArray<FSection> Sections;
		/** The head and the foot only: the client has no details of the item yet. */
		bool bSimple = false;
		/** The enchantments the Enchantments line counts, each once: the spell (0: not known) and its full name (the second window). */
		TArray<int32> EnchantIds;
		TArray<FString> EnchantNames;

		const FSection* Find(ESection Id) const;
		bool Has(ESection Id) const { return Find(Id) != nullptr; }
		/** The sections' names in order, joined by commas (tests, the log). */
		FString Order() const;
		/**
		 * Every row as text, one a line (tests, the log): the name, the sub-line, then per section "[Name]" and its rows as
		 * "label = value" with an ink that is not the row's usual one in braces.
		 */
		FString Describe() const;
	};

	// --- What a card is made from -------------------------------------------------------------------------------------------

	struct FItem
	{
		int32 Guid = 0;
		/** With its material in front ("Pine War Bow"). */
		FString Name;
		FIcon Icon;
		/** Decal's ObjectClass (PersonalObjectClass). */
		int32 Class = 0;
		int32 Material = 0;
		/** -1: not known. */
		int32 Value = -1;
		int32 Burden = -1;
		int32 Structure = 0;
		int32 MaxStructure = 0;
		/** Salvage's workmanship from the description (-1: none). */
		double Workmanship = -1.0;
		/** The coverage mask from the description (the details' int 4 wins). */
		int32 Coverage = 0;
		int64 ValidSlots = 0;
		/** The spell the item casts when used (the description's SpellDID); 0: none. */
		int32 UseSpell = 0;
		/** Wielded by the character now. */
		bool bWielded = false;
		TSharedPtr<const PersonalUIItemDb::FDetails> Details;
	};

	struct FViewerSkill
	{
		/** Buffed, and without buffs. */
		int32 Current = 0;
		int32 Base = 0;
		/** 0 inactive, 1 untrained, 2 trained, 3 specialized. */
		int32 Training = 0;
	};

	/** The character, for Requires and the auras. bValid false: nothing is judged (no green, no red). */
	struct FViewer
	{
		bool bValid = false;
		FString Name;
		int32 Level = 0;
		int32 Heritage = 0;
		int32 AllegianceRank = -1;
		TMap<int32, FViewerSkill> Skills;
		/** Strength to Self at 1 to 6: buffed, and without buffs. */
		int32 Attribute[7] = {0, 0, 0, 0, 0, 0, 0};
		int32 AttributeBase[7] = {0, 0, 0, 0, 0, 0, 0};
		/** Health, stamina, mana maximums at 0 to 2: buffed, and without buffs. */
		int32 Vital[3] = {0, 0, 0};
		int32 VitalBase[3] = {0, 0, 0};
		/** The names of the auras on the character that raise a wielded weapon's or caster's values (the client's active enchantments). */
		TArray<FString> WeaponAuras;
		/** Their spells, as WeaponAuras (may be shorter: then not known). */
		TArray<int32> WeaponAuraIds;
	};

	/**
	 * The names the card needs from the game's tables. Each may be unset (the card then shows the number). A skill without a name
	 * (unset, or the table has none) is not shown in Requires.
	 */
	struct FNames
	{
		TFunction<FString(int32 Skill)> Skill;
		TFunction<FString(int32 Material)> Material;
		TFunction<FString(int32 CreatureType)> Slayer;
		TFunction<FString(int32 Heritage)> Heritage;
		TFunction<FString(int32 Set)> Set;
	};

	/** A spell's rows (the spell table's examination text, read by SpellFromExamination). */
	struct FSpell
	{
		int32 Id = 0;
		FString Name;
		FString School;
		int32 Difficulty = 0;
		int32 BaseMana = 0;
		bool bSelf = false;
		/** Empty: none. */
		FString Range;
		/** Seconds; 0: none. */
		double Duration = 0.0;
		FString Effect;
		FString Ingredients;
	};

	// --- The rules ------------------------------------------------------------------------------------------------------------

	/** The card of an item with details; without (Item.Details null): the simple card. */
	FCard BuildItem(const FItem& Item, const FViewer& Viewer, const FNames& Names);
	/**
	 * Plan 57: a card's item from the item database's record (a Global Inventory row, any character's): the stored name, art, class,
	 * material, coverage, slots, structure and workmanship, and the stored details. Value and burden come from the details; with none
	 * the card is the short card. Never wielded (a record is not the client's object).
	 */
	FItem FromRecord(const PersonalUIItemDb::FItem& Record);
	FCard BuildSpell(const FSpell& Spell);
	/** The client's examination text of a spell (UACEDatSubsystem::TryGetSpellExamination) as the card's rows. */
	FSpell SpellFromExamination(int32 Id, const FString& Name, const FString& Examination);

	/** 1,800. */
	FString Number(int64 Value);
	/** A duration in the card's words: 90 minutes, 45 seconds, 1.5 minutes. */
	FString DurationText(double Seconds);
	/** The kind word of an item's sub-line for a Decal class and its details (Sword, Caster, Mana Kit, Spell Component). */
	FString KindWord(const FItem& Item);
	/** The Enchantments line: the spells' short names, the banes counted together ("Banes (7), Impenetrability"). */
	FString EnchantmentLine(const TArray<FString>& SpellNames);
	/** An enchantment's short name: without Incantation of, Aura of, Self, Other and its level. */
	FString ShortEnchantment(const FString& SpellName);
	/** The spells that are the item's own, in order, and those marked as enchantments on it (FDetails::Spells and EnchantSpells). */
	void SplitSpells(const PersonalUIItemDb::FDetails& Details, TArray<int32>& OutOwn, TArray<int32>& OutCastOn);
	/** An item that gains levels with experience: its level and maximum as the examine window gives them ("2 / 5"); else empty. */
	FString ItemLevelText(const PersonalUIItemDb::FDetails& Details);
	/** A text says only the item's name: compared without case, a leading The or A, and the final period. */
	bool RepeatsName(const FString& Text, const FString& Name);

	/**
	 * Ratings and properties an item carries only in its text (Conquest's custom items): blocks of a head line ending in "Ratings:"
	 * or "Property Details:" and entries "- Name: Value", on lines of their own or run together on one line.
	 */
	struct FTextExtras
	{
		/** Label (as a cell shows it) and value ("1"). */
		TArray<TPair<FString, FString>> Ratings;
		/** Name as written and value with Dmg and Crit written out ("2.2x Damage"). */
		TArray<TPair<FString, FString>> Properties;
		/** What the text says outside those blocks (trimmed; empty: nothing). */
		FString Rest;
		bool bAny = false;
	};
	FTextExtras ParseTextExtras(const FString& Text);
	/** A rating's cell label: Dmg, Dmg Res, Crit, Crit Dmg, Crit Resist, CDR; a text's own name without "PvE" and "Rating". */
	FString RatingLabel(const FString& Name);

	/** One enchantment of the second window: its name, and its short effect line or (bSentence) the game's sentence. */
	struct FEnchantLine
	{
		FString Name;
		FString Effect;
		bool bSentence = false;
	};

	// --- The layout -------------------------------------------------------------------------------------------------------------

	/** The card's text sizes (gvbz, 2026-12-14): the 304 design's 10, 11, 12, 13, 15 and 18 as 12, 13, 14, 15, 17 and 21. */
	enum class EFont : uint8
	{
		Regular12,
		Regular13,
		Regular14,
		Regular15,
		Bold14,
		Bold15,
		Bold17,
		Bold21,
		Count
	};
	/** The font's size in css px, and whether it is bold. */
	int32 FontCss(EFont Font);
	bool FontBold(EFont Font);

	enum class EOp : uint8
	{
		Text,
		/** A flat box. */
		Fill,
		/** A plate with a 1 px edge: Color its ground, Edge its edge, Radius its corners. */
		Plate,
		/** The rule under the head, fading at both ends. */
		FadeRule,
		/** The head's icon (the card's FIcon), with its thin line around it. */
		HeadIcon,
		/** A spell's icon (Id), 18 css px. */
		SpellIcon,
		/** A protection's icon (Id: 0 slashing to 7 nether). */
		ProtectionIcon,
	};

	struct FOp
	{
		EOp Kind = EOp::Text;
		FIntRect Rect;
		FString Text;
		EFont Font = EFont::Regular15;
		FColor Color = FColor::White;
		FColor Edge = FColor::Black;
		int32 Radius = 0;
		int32 Id = 0;
	};

	/** A part of an item's card that opens a second window while Shift holds the card: a spell row, or the Enchantments line. */
	struct FHot
	{
		/** The row's light band, pixels in the card. */
		FIntRect Rect;
		/** A spell row's spell; 0: the Enchantments line. */
		int32 Spell = 0;
	};

	struct FLayout
	{
		int32 Step = 100;
		FIntPoint Size = FIntPoint::ZeroValue;
		TArray<FOp> Ops;
		TArray<FHot> Hots;
		/** The hot part at a point (pixels in the card); INDEX_NONE: none. */
		int32 HotAt(FIntPoint Px) const;

		/** The texts as drawn, top to bottom then left to right (tests). */
		TArray<FString> Texts() const;
		/** A text's op by its exact text; null: not drawn. */
		const FOp* FindText(const FString& Text) const;
	};

	/** A text's width in pixels at a step. */
	using FMeasure = TFunctionRef<int32(const FString& Text, EFont Font)>;

	FLayout Lay(const FCard& Card, int32 Step, FMeasure Measure);
	/**
	 * The second window of the Enchantments line: the title with "<n> active" at its right, then each enchantment's name in the
	 * spell color with its effect under it (a short line; a sentence on at most two lines, the second cut with ...). The card's width.
	 */
	FLayout LayEnchantments(const TArray<FEnchantLine>& Lines, int32 Step, FMeasure Measure);
	/** The light band of a hovered row (the Shift mock-up). */
	FColor BandColor();
	/** A text cut with ... to fit a width (the text itself when it fits). */
	FString Fit(const FString& Text, EFont Font, int32 WidthPx, FMeasure Measure);
	/** A text broken by words into lines no wider than a width. */
	TArray<FString> Wrap(const FString& Text, EFont Font, int32 WidthPx, FMeasure Measure);

	/** The card's colors: white, muted and gold are the tooltip's; green, red and the spell blue are the card's own. */
	FColor InkColor(EInk Ink);
	FColor LineColor();
	FColor DimLineColor();
	FColor ManaColor();
}
