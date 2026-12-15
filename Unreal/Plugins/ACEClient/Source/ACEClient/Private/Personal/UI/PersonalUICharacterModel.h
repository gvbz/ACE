#pragma once

#include "CoreMinimal.h"

struct FACEPlayerVitals;

/**
 * New interface, stage E1: what the Character section shows, read from the client and kept as a snapshot, with the rules for the
 * raise arrows, training and the Information rows. No Slate here, so the rules can be tested on a made-up character.
 * Where each value comes from in the client (v166): see PersonalUICharacterModel::Read.
 */

enum class EPersonalUIStatKind : uint8
{
	Attribute,
	Vital,
	Skill,
};

/** Retail's skill groups, in retail's order (Specialized, Trained, Untrained, Unusable). */
enum class EPersonalUISkillGroup : uint8
{
	Specialized,
	Trained,
	Untrained,
	Unusable,
};

/** One row of Attributes or Skills: an attribute, a vital or a skill. */
struct FPersonalUICharacterStat
{
	EPersonalUIStatKind Kind = EPersonalUIStatKind::Attribute;
	/** Attribute 1..6, vital 1 (Health), 3 (Stamina), 5 (Mana), or the skill id. */
	int32 Id = 0;
	FString Name;
	/** The game's icon (a DAT image id). */
	int32 IconDid = 0;
	/** Attribute and skill: the unbuffed value; vital: the unbuffed maximum. */
	int32 Unbuffed = 0;
	/** Attribute and skill: the buffed value; vital: the buffed maximum. */
	int32 Buffed = 0;
	/** Vital: the current value. */
	int32 Current = 0;
	int32 XpSpent = 0;
	EPersonalUISkillGroup Group = EPersonalUISkillGroup::Trained;
	/** The cost table answered (the client's DAT experience table). */
	bool bCostKnown = false;
	/** Raised as far as the table goes: the bar is full and shows no cost. */
	bool bAtMax = false;
	/** The experience still needed for the next point. */
	int64 NextCost = 0;
	/** The experience for the next 10 points, or for what is left to the maximum. */
	int64 TenCost = 0;
	/** The points the +10 arrow raises (10, or what is left). */
	int32 TenPoints = 0;
	/** The most experience the stat can still take (to the maximum). */
	int64 MaxSpend = 0;
	/** An untrained skill: the skill credits to train it (the DAT's TrainedCost). */
	int32 TrainCost = 0;
	/** A skill's tooltip text: retail's formula line and the DAT description (lines split by \n). Attributes and vitals have none. */
	FString Tip;

	/** attribute:<id>, vital:<id> or skill:<id>. */
	FString Key() const;
	int32 Bonus() const { return Buffed - Unbuffed; }
	/** An attribute, a vital, or a trained or specialized skill: raised with experience. */
	bool IsRaisedWithXp() const;
	bool operator==(const FPersonalUICharacterStat& Other) const = default;
};

struct FPersonalUICharacterTitle
{
	int32 Id = 0;
	FString Name;
	bool operator==(const FPersonalUICharacterTitle& Other) const = default;
};

struct FPersonalUICharacterInfoRow
{
	FString Label;
	FString Value;
	bool operator==(const FPersonalUICharacterInfoRow& Other) const = default;
};

struct FPersonalUICharacterInfoGroup
{
	FString Heading;
	TArray<FPersonalUICharacterInfoRow> Rows;
	bool operator==(const FPersonalUICharacterInfoGroup& Other) const = default;
};

/** Everything the four pages show. */
struct FPersonalUICharacterSnapshot
{
	bool bValid = false;
	FString Name;
	FString Gender;
	FString Heritage;
	/** The display title's name (retail's template name when there is none). */
	FString Title;
	FString PkStatus;
	int32 Level = 0;
	bool bHasLuminance = false;
	int64 Luminance = 0;
	int64 MaxLuminance = 0;
	int64 TotalXp = 0;
	/** The level table answered. */
	bool bLevelKnown = false;
	bool bMaxLevel = false;
	int64 XpToNextLevel = 0;
	/** The gold bar: how far into the level (0..1). */
	float LevelShare = 0.f;
	int64 Unassigned = 0;
	int32 SkillCredits = 0;
	/** Strength, Endurance, Coordination, Quickness, Focus, Self (retail's order). */
	TArray<FPersonalUICharacterStat> Attributes;
	/** Health, Stamina, Mana. */
	TArray<FPersonalUICharacterStat> Vitals;
	/** By group in retail's order, then by name. Inactive skills are left out. */
	TArray<FPersonalUICharacterStat> Skills;
	int32 DisplayTitle = 0;
	/** Alphabetical. */
	TArray<FPersonalUICharacterTitle> Titles;
	/** Information: the left box (Character, Resistances, Innate Attributes, Masteries, Ranks, Burden) and the right one. */
	TArray<FPersonalUICharacterInfoGroup> InfoLeft;
	TArray<FPersonalUICharacterInfoGroup> InfoRight;

	/** Gender, heritage and display title on one line. */
	FString HeaderLine() const;
	const FPersonalUICharacterStat* FindStat(const FString& Key) const;
	/** After-merge build 1: how often FindStat ran (tests: a frame with no change does no lookup). */
	static uint64 FindStatCalls();
	/** The display title's name, or empty. */
	FString DisplayTitleName() const;
	/** A title's name from Titles, or the unknown-title name. */
	FString TitleName(int32 TitleId) const;
	bool operator==(const FPersonalUICharacterSnapshot& Other) const = default;
};

namespace PersonalUICharacterModel
{
	/** 1,234,567 (always with commas, whatever the computer's language). */
	FString Number(int64 Value);
	/** The en dash a row shows when the client does not have its value. */
	FString Dash();
	FString GroupName(EPersonalUISkillGroup Group);

	/** What one click on an arrow does. */
	struct FRaise
	{
		bool bCan = false;
		/** The experience sent. */
		int64 Xp = 0;
		/** The points it buys. */
		int32 Points = 0;
		/** Why not, for the log. */
		FString Why;
	};
	/**
	 * Raise by 1 (Times 1) or by 10 (Times 10, or what is left to the maximum), as retail's RaiseSelectedStat: the whole cost or
	 * nothing (no partial raise), never more than the stat can take. An untrained or unusable skill is never raised this way.
	 */
	FRaise PlanRaise(const FPersonalUICharacterStat& Stat, int64 Unassigned, int32 Times);
	/** An untrained skill with a known cost the credits cover. */
	bool CanTrain(const FPersonalUICharacterStat& Stat, int32 Credits);
	/** The XP to Raise bar's share: the unassigned experience against the next point's cost, full when it can be afforded or at the maximum. */
	float RaiseShare(const FPersonalUICharacterStat& Stat, int64 Unassigned);
	/** The groups of the Skills page in retail's order, a group with no skill left out: the group and its rows (indices into Skills). */
	TArray<TPair<EPersonalUISkillGroup, TArray<int32>>> SkillGroups(const FPersonalUICharacterSnapshot& S);

	/** Retail's words for the player killer status (PropertyInt 134), as the retail panel's header. */
	FString PkWords(int32 Status);
	FString GenderName(int32 Gender);
	FString HeritageName(int32 Heritage);
	/** Born: M/D/YYYY h:mm AM (local time), from a unix time. Empty for 0. */
	FString BornText(int64 UnixSeconds);
	/** Time Played: the three largest units that are not 0 (Years, Months, Weeks, Days, Hours, Minutes, Seconds). */
	FString TimePlayed(int64 Seconds);

	/** What Read needs from the client besides the player's stats; tests fill it with made-up answers. */
	struct FSource
	{
		FString Name;
		int32 DisplayTitle = 0;
		TArray<int32> TitleIds;
		bool bBurdenKnown = false;
		int32 Burden = 0;
		/** The DAT skill table: name and icon. */
		TFunction<bool(int32 SkillId, FString& OutName, int32& OutIcon)> SkillInfo;
		TFunction<bool(int32 SkillId, int32& OutCost)> TrainedCost;
		/** 1: usable untrained; 2: needs training (an untrained skill is then unusable). */
		TFunction<bool(int32 SkillId, int32& OutMinLevel)> MinLevel;
		/** Retail's skill tooltip: the formula line and the DAT description. */
		TFunction<FString(int32 SkillId)> SkillTip;
		/**
		 * The DAT experience table: experience still needed for RankCount more points, and the most the stat can still take.
		 * Attributes and vitals: from the ranks the server reports (v176); skills: from the experience spent.
		 */
		TFunction<bool(const FPersonalUICharacterStat& Stat, int32 AdvancementClass, int32 RankCount, int64& OutNeeded, int64& OutMax)> XpToNext;
		/** The DAT level table: experience to the next level and the share of the level done. */
		TFunction<bool(int64 TotalXp, int32 Level, int64& OutNeeded, float& OutShare)> XpToLevel;
		TFunction<FString(int32 TitleId)> TitleName;
	};

	/** The snapshot from the player's stats (FACEPlayerVitals) and the source. */
	void Read(const FACEPlayerVitals& V, const FSource& Source, FPersonalUICharacterSnapshot& Out);
	/** The Information rows, as retail's character information shows them, in the card's groups; an empty group is left out. */
	void ReadInformation(const FACEPlayerVitals& V, const FSource& Source, FPersonalUICharacterSnapshot& Out);
	/** Costs of one stat from the source (NextCost, TenCost, TenPoints, MaxSpend, bAtMax). */
	void FillCosts(FPersonalUICharacterStat& Stat, int32 AdvancementClass, const FSource& Source);
	/** A title with no name from the source, as the client's Titles panel shows it (v180: names come from the DAT). */
	FString UnknownTitleName(int32 TitleId);
	/** The attribute's and vital's game icons (the retail panel's DAT ids). */
	int32 AttributeIcon(int32 AttributeId);
	int32 VitalIcon(int32 VitalId);
}
