#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIPxCanvas;
class SPersonalUIScrollBox;

/**
 * New interface, Global Inventory (plan 43, 2026-12-09; mock-ups Mockups\Character_Cantrips_Page.png, Character_Luminance_Page.png): two
 * pages of the Character section after Information, each with its own key command in the Keybinds group Main Menu (no key).
 * - Cantrips: the Global Inventory plugin's Character Summary (main.lua M.build_sum, CANTRIPS, WARD, the sets and the item bonuses):
 *   headings Attributes, Armor and Wards, Specialized Skills, Trained Skills, Essence and Vitality, Sets, Other Bonuses; each row the
 *   cantrip's icon (the client's spell table), its name, its level in green ((2) for two items; sets in pieces; - in grey for none)
 *   and the item it comes from in grey. From the worn items' spells and the active enchantments; the worn items' details from the
 *   store, or with Enable Global Inventory off from the session's appraisals. Made again only when what is worn, an appraisal of a
 *   worn item, the enchantments or the trained skills change.
 * - Luminance: Luminance Spent, then a heading per seer with each aura's count (green when full, yellow when partly done, grey at
 *   0), name and description. From the character's properties (PropertyInt 333 to 344 and 365, PropertyInt64 6 and 7), made again
 *   when they change; no Refresh.
 */
namespace PersonalUICharacterSummary
{
	// --- Cantrips ---
	/** A worn item: its name, its spells (ids and names, in order) and its set (265) and rating properties. */
	struct FWorn
	{
		FString Name;
		TArray<int32> Spells;
		TArray<FString> SpellNames;
		TMap<uint32, int32> Ints;
	};
	struct FCantripsInput
	{
		/** By object id, worn items only. */
		TArray<TPair<int32, FWorn>> Worn;
		/** The active enchantments' spells. */
		TSet<int32> Active;
		/** A skill's training: 3 specialized, 2 trained, else neither. */
		TFunction<int32(int32 SkillId)> Training;
		/** The client's spell table. */
		TFunction<FString(int32 SpellId)> SpellName;
	};
	enum class ELineKind : uint8 { Heading, Row };
	struct FLine
	{
		ELineKind Kind = ELineKind::Row;
		FString Name;
		/** "Legendary (2)", "4 pieces", "+20 health", "+5 Strength", "-". */
		FString Level;
		bool bNone = false;
		FString From;
		/** The spell whose icon the row shows (0: none). */
		int32 IconSpell = 0;
	};
	/** The page's lines (M.build_sum). */
	TArray<FLine> BuildCantrips(const FCantripsInput& In);
	/** The headings, in order. */
	TConstArrayView<const TCHAR*> CantripHeadings();

	// --- Luminance ---
	struct FAura
	{
		const TCHAR* Name;
		const TCHAR* Description;
		/** The property it reads; for a seer's own aura, the levels above Nalicana's 5. */
		int32 Property;
		bool bAboveFive;
		int32 Cap;
	};
	struct FLuminanceLine
	{
		bool bHeading = false;
		FString Text;
		int32 Count = 0;
		int32 Cap = 0;
		FString Description;
		/** Luminance spent on the levels bought, and on every level. */
		int64 Spent = 0;
		int64 Full = 0;
		/** Specialization: shown under each seer it may belong to, counted once. */
		bool bShared = false;
	};
	/** Luminance of one level (1 to the cap): Nalicana's auras 100,000 to 300,000, World 100,000 to 1,000,000, a seer's 350,000 to 550,000. */
	int64 LevelCost(const FAura& A, int32 Level);
	/** The seers' headings and rows from the character's properties. ChosenSeer: told from which aura passes 5 (INDEX_NONE: none). */
	TArray<FLuminanceLine> BuildLuminance(const TMap<int32, int32>& Ints, int32& OutChosenSeer);
	/** Luminance Spent's value: the luminance of the levels bought over that of Nalicana's auras and one seer's two (19,000,000). */
	FString LuminanceSpentText(const TArray<FLuminanceLine>& Lines);
	inline constexpr int32 NumSeers = 5;
	const TCHAR* SeerName(int32 Seer);

	/** The pages (PersonalUIMenuWindow.cpp): page 4 Cantrips, 5 Luminance of the Character section. */
	TSharedRef<SWidget> MakePage(const FString& WindowId, int32 PageIndex);
	inline constexpr int32 CantripsPage = 4;
	inline constexpr int32 LuminancePage = 5;

	/** Tests: the inputs instead of the client's (unset: the client's). */
	void SetCantripsForTests(TOptional<FCantripsInput> In);
	void SetLuminanceForTests(TOptional<TMap<int32, int32>> Ints);
}

class SPersonalUICharacterSummaryPage : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICharacterSummaryPage) : _PageIndex(4) {}
		SLATE_ARGUMENT(int32, PageIndex)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** The texts of the lines shown, "Heading: X" or "Name | Level | From" (tests, the run). */
	TArray<FString> LineTexts() const;
	int32 Builds() const { return BuildCount; }
	/** Plan 46: above each heading after the first, css px from the last row's bottom to the heading's top. */
	const TArray<float>& GetHeadingGaps() const { return HeadingGaps; }
	TSharedPtr<SPersonalUIScrollBox> GetBox() const { return Box; }
	/** The page's placed pieces in pixels from the page's top left (the alignment scan). */
	const TMap<FString, FIntRect>& GetPlaced() const { return Placed; }

private:
	void Build();
	void BuildContent();
	FString Signature() const;

	int32 PageIndex = 4;
	int32 Step = 100;
	TArray<float> HeadingGaps;
	int32 BuildCount = 0;
	FString Shown;
	double NextLook = 0.0;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIScrollBox> Box;
	TSharedPtr<SPersonalUIPxCanvas> Content;
	TArray<FString> Texts;
	TMap<FString, FIntRect> Placed;
	FDelegateHandle ScaleChanged;
};
