#pragma once

#include "CoreMinimal.h"

/** The character options the Community pages show (retail's panel sets them with SetSingleCharacterOption). */
namespace PersonalUICommunityOption
{
	inline constexpr int32 IgnoreAllegianceRequests = 0x01;
	inline constexpr int32 IgnoreFellowshipRequests = 0x02;
	inline constexpr int32 ShareFellowshipXP = 0x0F;
	inline constexpr int32 ShareFellowshipLoot = 0x11;
	inline constexpr int32 AutoAcceptFellowshipRequests = 0x12;
	inline constexpr int32 AppearOffline = 0x27;
}

/** A member of the allegiance as the page shows it. */
struct FPersonalUIAllegianceMember
{
	int32 Guid = 0;
	/** The name with its allegiance title in front (retail's FullName). */
	FString Name;
	/** The title alone (the patron's row shows it). */
	FString Title;
	bool bOnline = false;
	/** XP passed up (retail's CPTithed; int64 since v178). */
	int64 XP = 0;

	bool operator==(const FPersonalUIAllegianceMember& Other) const = default;
};

struct FPersonalUIAllegiance
{
	/** The server sent the character's allegiance data (a character with no allegiance has none). */
	bool bAny = false;
	FString Name;
	/** The character's own title, rank as shown (buffed when the effective rank differs) and the rank itself. */
	FString Title;
	int32 ShownRank = 0;
	int32 Rank = 0;
	int32 Followers = 0;
	/** Monarch's row (when the character is not the monarch), with its follower count; the patron's row (when not the monarch). */
	bool bMonarchRow = false;
	FPersonalUIAllegianceMember Monarch;
	int32 MonarchFollowers = 0;
	bool bPatronRow = false;
	FPersonalUIAllegianceMember Patron;
	int32 MonarchGuid = 0;
	int32 PatronGuid = 0;
	TArray<FPersonalUIAllegianceMember> Vassals;

	bool operator==(const FPersonalUIAllegiance& Other) const = default;
	const FPersonalUIAllegianceMember* FindVassal(int32 Guid) const;
};

struct FPersonalUIFellow
{
	int32 Guid = 0;
	FString Name;
	int32 Level = 0;
	/** Retail's nominal XP share in percent; -1 when it cannot be worked out (shown as --). */
	int32 Share = -1;
	int32 Health = 0, HealthMax = 0, Stamina = 0, StaminaMax = 0, Mana = 0, ManaMax = 0;

	bool operator==(const FPersonalUIFellow& Other) const = default;
};

struct FPersonalUIFellowship
{
	bool bIn = false;
	FString Name;
	int32 LeaderGuid = 0;
	bool bOpen = false;
	bool bShareXP = false;
	TArray<FPersonalUIFellow> Fellows;

	bool operator==(const FPersonalUIFellowship& Other) const = default;
	const FPersonalUIFellow* FindFellow(int32 Guid) const;
};

struct FPersonalUIFriend
{
	int32 Guid = 0;
	FString Name;
	bool bOnline = false;

	bool operator==(const FPersonalUIFriend& Other) const = default;
};

struct FPersonalUISquelch
{
	int32 Guid = 0;
	FString Name;
	bool bAccount = false;

	bool operator==(const FPersonalUISquelch& Other) const = default;
};

/** The player selected in the world (Swear and Recruit act on it). */
struct FPersonalUIWorldTarget
{
	int32 Guid = 0;
	FString Name;
	bool bPlayer = false;

	bool operator==(const FPersonalUIWorldTarget& Other) const = default;
};

/** What the Community pages show from the client. */
struct FPersonalUICommunitySnapshot
{
	bool bValid = false;
	int32 PlayerGuid = 0;
	FPersonalUIAllegiance Allegiance;
	FPersonalUIFellowship Fellowship;
	/** In retail's order: online first, then by name. */
	TArray<FPersonalUIFriend> Friends;
	/** In retail's order: by name. */
	TArray<FPersonalUISquelch> Squelches;
	FPersonalUIWorldTarget Target;
	/** The six character options, by option number. */
	TMap<int32, bool> Options;

	bool operator==(const FPersonalUICommunitySnapshot& Other) const;
	bool Option(int32 Number) const { return Options.FindRef(Number); }
	const FPersonalUIFriend* FindFriend(int32 Guid) const;
	const FPersonalUISquelch* FindSquelch(int32 Guid, const FString& Name) const;
};

/**
 * New interface, stage E4: the Community section's rules, as retail's social panel applies them in this client (v166,
 * ACEUIGameplayBinder_Social.cpp and the click handlers in ACEUIGameplayBinder.cpp), with gvbz's decisions of 2026-11-27. No Slate.
 */
namespace PersonalUICommunityModel
{
	// --- Allegiance ---------------------------------------------------------------------------------------------------------
	/** Retail's name with its title (AllegianceSystem::GetTitle); the name alone for an unknown rank, heritage or gender. */
	FString TitledName(const FString& Name, int32 Rank, int32 Heritage, int32 Gender);
	/** Rank: <title> [<rank>] · Followers: <n> (the card's line); the title left out when there is none. */
	FString RankLine(const FPersonalUIAllegiance& A);
	/** <n> Followers, with retail's thousands separators. */
	FString FollowersText(int32 Count);
	/** XP Produced: <n>. */
	FString XPText(int64 Value);
	/** Swear: no patron yet, and the world target a player who is not the character, the monarch or a vassal. */
	bool CanSwear(const FPersonalUICommunitySnapshot& S);
	/** Break: there is a patron (it acts on the patron). */
	bool CanBreak(const FPersonalUICommunitySnapshot& S);
	/** Kick: the selected row is a vassal. */
	bool CanKick(const FPersonalUICommunitySnapshot& S, int32 SelectedVassal);
	/** Break allegiance with <patron>? */
	FString BreakText(const FString& Patron);

	// --- Fellowship ---------------------------------------------------------------------------------------------------------
	/** Retail's nominal XP shares (gmFellowshipUI::UpdateFellowStats): even split table, else by each level's XP cost; -1: unknown. */
	TArray<int32> Shares(bool bShareXP, bool bEvenShare, const TArray<int32>& Levels, TFunctionRef<bool(int32 Level, uint64& Cost)> LevelCost);
	/** <level>/<share>% (-- when the share is unknown). */
	FString FellowStats(const FPersonalUIFellow& F);
	/** <n> Members (1 Member). */
	FString MembersText(int32 Count);
	/** Create Fellowship: not in one; waits while the name is empty (the button's waiting look). */
	bool CanCreate(const FPersonalUICommunitySnapshot& S);
	bool IsLeader(const FPersonalUICommunitySnapshot& S);
	bool CanQuit(const FPersonalUICommunitySnapshot& S);
	/** Open and Disband: the leader. */
	bool CanOpen(const FPersonalUICommunitySnapshot& S);
	bool CanDisband(const FPersonalUICommunitySnapshot& S);
	/** Leader and Dismiss: the leader, with another fellow selected. */
	bool CanLeader(const FPersonalUICommunitySnapshot& S, int32 SelectedFellow);
	bool CanDismiss(const FPersonalUICommunitySnapshot& S, int32 SelectedFellow);
	/** Recruit: the leader or an open fellowship, fewer than nine, the world target a player not in it and not the character. */
	bool CanRecruit(const FPersonalUICommunitySnapshot& S);
	/** Retail's word on Open: Close while the fellowship is open. */
	FString OpenWord(const FPersonalUICommunitySnapshot& S);
	/** Retail's Quit: a leader who quits hands the lead to the first other fellow first (0: none). */
	int32 QuitHandOver(const FPersonalUICommunitySnapshot& S);
	/** The name Create sends (trimmed, at most 32 characters). */
	FString FellowshipName(const FString& Typed);

	// --- Friends and Squelch ------------------------------------------------------------------------------------------------
	/** Retail's order (gmFriendsUI::FindSortedInsertPosition): online first, then by name. */
	void SortFriends(TArray<FPersonalUIFriend>& Friends);
	/** Retail's order: by name. */
	void SortSquelches(TArray<FPersonalUISquelch>& Squelches);
	/** Send Tell: an online friend selected. Remove: a friend selected. Add: fewer than 50 friends (waits while the name is empty). */
	bool CanTell(const FPersonalUICommunitySnapshot& S, int32 SelectedFriend);
	bool CanRemoveFriend(const FPersonalUICommunitySnapshot& S, int32 SelectedFriend);
	bool CanAddFriend(const FPersonalUICommunitySnapshot& S);
	/** The chat input Send Tell writes: /tell <name>, */
	FString TellText(const FString& Name);
	FString RemoveFriendText(const FString& Name);
	/** Squelch's Remove: an entry selected; Squelch Character and Squelch Account: fewer than 50 (wait while the name is empty). */
	bool CanRemoveSquelch(const FPersonalUICommunitySnapshot& S, int32 Guid, const FString& Name);
	bool CanSquelch(const FPersonalUICommunitySnapshot& S);
	/** A name typed in a field, as the buttons send it (trimmed). */
	FString Typed(const FString& Text);
}
