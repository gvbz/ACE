#include "Personal/UI/PersonalUICommunityModel.h"
#include "UI/ACERetailAllegianceTitle.h"

const FPersonalUIAllegianceMember* FPersonalUIAllegiance::FindVassal(int32 Guid) const
{
	return Guid ? Vassals.FindByPredicate([Guid](const FPersonalUIAllegianceMember& V) { return V.Guid == Guid; }) : nullptr;
}

const FPersonalUIFellow* FPersonalUIFellowship::FindFellow(int32 Guid) const
{
	return Guid ? Fellows.FindByPredicate([Guid](const FPersonalUIFellow& F) { return F.Guid == Guid; }) : nullptr;
}

bool FPersonalUICommunitySnapshot::operator==(const FPersonalUICommunitySnapshot& Other) const
{
	if (!(bValid == Other.bValid && PlayerGuid == Other.PlayerGuid && Allegiance == Other.Allegiance && Fellowship == Other.Fellowship
		&& Friends == Other.Friends && Squelches == Other.Squelches && Target == Other.Target && Options.Num() == Other.Options.Num()))
	{
		return false;
	}
	for (const TPair<int32, bool>& Each : Options)
	{
		const bool* Found = Other.Options.Find(Each.Key);
		if (!Found || *Found != Each.Value)
		{
			return false;
		}
	}
	return true;
}

const FPersonalUIFriend* FPersonalUICommunitySnapshot::FindFriend(int32 Guid) const
{
	return Guid ? Friends.FindByPredicate([Guid](const FPersonalUIFriend& F) { return F.Guid == Guid; }) : nullptr;
}

const FPersonalUISquelch* FPersonalUICommunitySnapshot::FindSquelch(int32 Guid, const FString& Name) const
{
	// Retail keys a squelch by its id and name together (an account squelch has no character id).
	return Name.IsEmpty() ? nullptr : Squelches.FindByPredicate([Guid, &Name](const FPersonalUISquelch& E) { return E.Guid == Guid && E.Name == Name; });
}

namespace PersonalUICommunityModel
{
// --- Allegiance ------------------------------------------------------------------------------------------------------------

FString TitledName(const FString& Name, int32 Rank, int32 Heritage, int32 Gender)
{
	const FString Title = ACERetailAllegiance::Title(Rank, Heritage, Gender);
	return Title.IsEmpty() ? Name : Title + TEXT(" ") + Name;
}

FString FollowersText(int32 Count)
{
	return FText::AsNumber(Count).ToString() + (Count == 1 ? TEXT(" Follower") : TEXT(" Followers"));
}

FString RankLine(const FPersonalUIAllegiance& A)
{
	const FString Rank = A.Title.IsEmpty() ? FString::Printf(TEXT("[%d]"), A.ShownRank) : FString::Printf(TEXT("%s [%d]"), *A.Title, A.ShownRank);
	return FString::Printf(TEXT("Rank: %s \u00B7 Followers: %s"), *Rank, *FText::AsNumber(A.Followers).ToString());
}

FString XPText(int64 Value)
{
	return TEXT("XP Produced: ") + FText::AsNumber(Value).ToString();
}

bool CanSwear(const FPersonalUICommunitySnapshot& S)
{
	// Retail CanActivateAllegianceControl (SwearButton).
	const FPersonalUIAllegiance& A = S.Allegiance;
	const int32 T = S.Target.Guid;
	return A.PatronGuid == 0 && T != 0 && S.Target.bPlayer && T != S.PlayerGuid && T != A.MonarchGuid && !A.FindVassal(T);
}

bool CanBreak(const FPersonalUICommunitySnapshot& S)
{
	return S.Allegiance.PatronGuid != 0;
}

bool CanKick(const FPersonalUICommunitySnapshot& S, int32 SelectedVassal)
{
	return S.Allegiance.FindVassal(SelectedVassal) != nullptr;
}

FString BreakText(const FString& Patron)
{
	return FString::Printf(TEXT("Break allegiance with %s?"), *Patron);
}

// --- Fellowship ------------------------------------------------------------------------------------------------------------

TArray<int32> Shares(bool bShareXP, bool bEvenShare, const TArray<int32>& Levels, TFunctionRef<bool(int32 Level, uint64& Cost)> LevelCost)
{
	// Retail gmFellowshipUI::UpdateFellowStats / FellowshipSystem::GetEvenSplitXPPctg (ACEUIGameplayBinder_Social.cpp).
	TArray<int32> Out;
	Out.Init(bShareXP ? -1 : 0, Levels.Num());
	if (!bShareXP || Levels.IsEmpty())
	{
		return Out;
	}
	if (bEvenShare)
	{
		constexpr int32 RetailPercent[] = {0, 100, 75, 60, 55, 50, 45, 40, 35, 31, 28};
		if (Levels.Num() < UE_ARRAY_COUNT(RetailPercent))
		{
			Out.Init(RetailPercent[Levels.Num()], Levels.Num());
		}
		return Out;
	}
	TArray<uint64> Costs;
	double Total = 0;
	for (const int32 Level : Levels)
	{
		uint64 Cost = 0;
		if (!LevelCost(Level, Cost))
		{
			return Out;
		}
		Costs.Add(Cost);
		Total += double(Cost);
	}
	if (Total <= 0.0)
	{
		return Out;
	}
	for (int32 I = 0; I < Out.Num(); ++I)
	{
		Out[I] = FMath::FloorToInt(100.0 * double(Costs[I]) / Total + 1.e-9);
	}
	return Out;
}

FString FellowStats(const FPersonalUIFellow& F)
{
	return F.Share >= 0 ? FString::Printf(TEXT("%d/%d%%"), F.Level, F.Share) : FString::Printf(TEXT("%d/--"), F.Level);
}

FString MembersText(int32 Count)
{
	return FString::Printf(TEXT("%d %s"), Count, Count == 1 ? TEXT("Member") : TEXT("Members"));
}

bool CanCreate(const FPersonalUICommunitySnapshot& S)
{
	return !S.Fellowship.bIn;
}

bool IsLeader(const FPersonalUICommunitySnapshot& S)
{
	return S.Fellowship.bIn && S.Fellowship.LeaderGuid == S.PlayerGuid;
}

bool CanQuit(const FPersonalUICommunitySnapshot& S)
{
	return S.Fellowship.bIn;
}

bool CanOpen(const FPersonalUICommunitySnapshot& S)
{
	return IsLeader(S);
}

bool CanDisband(const FPersonalUICommunitySnapshot& S)
{
	return IsLeader(S);
}

bool CanLeader(const FPersonalUICommunitySnapshot& S, int32 SelectedFellow)
{
	return IsLeader(S) && SelectedFellow != S.PlayerGuid && S.Fellowship.FindFellow(SelectedFellow);
}

bool CanDismiss(const FPersonalUICommunitySnapshot& S, int32 SelectedFellow)
{
	return CanLeader(S, SelectedFellow);
}

bool CanRecruit(const FPersonalUICommunitySnapshot& S)
{
	const FPersonalUIFellowship& F = S.Fellowship;
	const int32 T = S.Target.Guid;
	return F.bIn && (IsLeader(S) || F.bOpen) && F.Fellows.Num() < 9 && T != 0 && T != S.PlayerGuid && S.Target.bPlayer && !F.FindFellow(T);
}

FString OpenWord(const FPersonalUICommunitySnapshot& S)
{
	return S.Fellowship.bIn && S.Fellowship.bOpen ? TEXT("Close") : TEXT("Open");
}

int32 QuitHandOver(const FPersonalUICommunitySnapshot& S)
{
	if (!IsLeader(S))
	{
		return 0;
	}
	for (const FPersonalUIFellow& F : S.Fellowship.Fellows)
	{
		if (F.Guid != S.Fellowship.LeaderGuid)
		{
			return F.Guid;
		}
	}
	return 0;
}

FString FellowshipName(const FString& Text)
{
	return Text.TrimStartAndEnd().Left(32);
}

// --- Friends and Squelch ---------------------------------------------------------------------------------------------------

void SortFriends(TArray<FPersonalUIFriend>& Friends)
{
	Friends.Sort([](const FPersonalUIFriend& A, const FPersonalUIFriend& B) { return A.bOnline != B.bOnline ? A.bOnline : A.Name < B.Name; });
}

void SortSquelches(TArray<FPersonalUISquelch>& Squelches)
{
	Squelches.Sort([](const FPersonalUISquelch& A, const FPersonalUISquelch& B) { return A.Name < B.Name; });
}

bool CanTell(const FPersonalUICommunitySnapshot& S, int32 SelectedFriend)
{
	const FPersonalUIFriend* F = S.FindFriend(SelectedFriend);
	return F && F->bOnline;
}

bool CanRemoveFriend(const FPersonalUICommunitySnapshot& S, int32 SelectedFriend)
{
	return S.FindFriend(SelectedFriend) != nullptr;
}

bool CanAddFriend(const FPersonalUICommunitySnapshot& S)
{
	return S.Friends.Num() < 50;
}

FString TellText(const FString& Name)
{
	return FString::Printf(TEXT("/tell %s, "), *Name);
}

FString RemoveFriendText(const FString& Name)
{
	return FString::Printf(TEXT("Remove %s from your friends?"), *Name);
}

bool CanRemoveSquelch(const FPersonalUICommunitySnapshot& S, int32 Guid, const FString& Name)
{
	return S.FindSquelch(Guid, Name) != nullptr;
}

bool CanSquelch(const FPersonalUICommunitySnapshot& S)
{
	return S.Squelches.Num() < 50;
}

FString Typed(const FString& Text)
{
	return Text.TrimStartAndEnd();
}
}
