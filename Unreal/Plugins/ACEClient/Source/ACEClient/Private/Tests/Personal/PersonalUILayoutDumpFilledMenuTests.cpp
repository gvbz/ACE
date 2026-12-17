#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIAtlasPage.h"
#include "Personal/UI/PersonalUIHousePage.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapPage.h"
#include "Personal/UI/PersonalUIQuests.h"
#include "Personal/UI/PersonalUIQuestsModel.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUICharacterModel.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUICharacterSummary.h"
#include "Personal/UI/PersonalUICommunity.h"
#include "Personal/UI/PersonalUICommunityModel.h"
#include "Personal/UI/PersonalUICommunityPage.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUISpellsModel.h"
#include "Personal/UI/PersonalUISpellsPage.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * Layout dump, filled pages: the Community, Spells, Character, Quests and World pages with made-up data (every kind of row each draws: a plain
 * one, the hovered and the selected one, a long text cut, enough rows for the scrollbar, each mark). States <page>_filled.
 */
namespace PersonalUILayoutDumpFilledMenu
{
	constexpr int32 Player = 0x50000001;
	const FColor SpellColor(0x3a, 0x5a, 0x8a), ItemColor(0x8a, 0x5a, 0x2a);

	void Fresh()
	{
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::CloseAll();
		for (int32 N = 1; N <= 5; ++N)
		{
			PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
		}
	}

	// --- Community -------------------------------------------------------------------------------------------------------------

	FPersonalUIAllegianceMember Member(int32 Guid, const FString& Name, const TCHAR* Title = TEXT(""), int64 XP = 0)
	{
		FPersonalUIAllegianceMember M;
		M.Guid = Guid;
		M.Name = Name;
		M.Title = Title;
		M.XP = XP;
		return M;
	}

	FPersonalUIFellow Fellow(int32 Guid, const TCHAR* Name, int32 Level, int32 Share, float Health, float Stamina, float Mana)
	{
		FPersonalUIFellow F;
		F.Guid = Guid;
		F.Name = Name;
		F.Level = Level;
		F.Share = Share;
		F.HealthMax = 500;
		F.StaminaMax = 600;
		F.ManaMax = 400;
		F.Health = FMath::RoundToInt(F.HealthMax * Health);
		F.Stamina = FMath::RoundToInt(F.StaminaMax * Stamina);
		F.Mana = FMath::RoundToInt(F.ManaMax * Mana);
		return F;
	}

	/** A vassal of a patron sworn to a monarch, with twenty-four vassals of its own; a fellowship of nine the character leads; friends, squelches. */
	FPersonalUICommunitySnapshot Community()
	{
		FPersonalUICommunitySnapshot S;
		S.bValid = true;
		S.PlayerGuid = Player;
		for (const int32 O : {PersonalUICommunityOption::IgnoreAllegianceRequests, PersonalUICommunityOption::IgnoreFellowshipRequests, PersonalUICommunityOption::ShareFellowshipLoot,
			PersonalUICommunityOption::AutoAcceptFellowshipRequests, PersonalUICommunityOption::AppearOffline})
		{
			S.Options.Add(O, false);
		}
		S.Options.Add(PersonalUICommunityOption::ShareFellowshipXP, true);

		FPersonalUIAllegiance& A = S.Allegiance;
		A.bAny = true;
		A.Name = TEXT("Order of the Test Banner");
		A.Title = TEXT("Knight");
		A.ShownRank = 5;
		A.Rank = 5;
		A.Followers = 24;
		A.MonarchGuid = 0x50000010;
		A.PatronGuid = 0x50000011;
		A.bMonarchRow = true;
		A.Monarch = Member(A.MonarchGuid, TEXT("High King Monarch Name"), TEXT("High King"));
		A.MonarchFollowers = 1258;
		A.bPatronRow = true;
		A.Patron = Member(A.PatronGuid, TEXT("Baron Patron Name"), TEXT("Baron"));
		const TCHAR* Vassals[] = {TEXT("Yeoman Vassal One"), TEXT("Squire Vassal Two"), TEXT("Vassal Three"), TEXT("Yeoman Vassal Four"),
			TEXT("Knight Vassal Five With a Name Long Enough to Be Cut at the Row's End"), TEXT("Vassal Six"), TEXT("Squire Vassal Seven"), TEXT("Vassal Eight"),
			TEXT("Vassal Nine"), TEXT("Yeoman Vassal Ten"), TEXT("Vassal Eleven"), TEXT("Vassal Twelve"), TEXT("Squire Vassal Thirteen"), TEXT("Vassal Fourteen"),
			TEXT("Vassal Fifteen"), TEXT("Vassal Sixteen"), TEXT("Vassal Seventeen"), TEXT("Vassal Eighteen"), TEXT("Vassal Nineteen"), TEXT("Vassal Twenty"),
			TEXT("Vassal Twenty-One"), TEXT("Vassal Twenty-Two"), TEXT("Vassal Twenty-Three"), TEXT("Vassal Twenty-Four")};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Vassals); ++I)
		{
			A.Vassals.Add(Member(0x50000100 + I, Vassals[I], TEXT(""), I == 4 ? 18452371 : (I * 7919) % 120000));
		}

		FPersonalUIFellowship& F = S.Fellowship;
		F.bIn = true;
		F.Name = TEXT("Test Fellows");
		F.LeaderGuid = Player;
		F.bShareXP = true;
		F.Fellows = {Fellow(Player, TEXT("Player Name"), 275, 12, 1.f, 1.f, 1.f), Fellow(0x50000201, TEXT("Fellow Two"), 240, 12, .62f, .85f, .3f),
			Fellow(0x50000202, TEXT("Fellow Three"), 251, 12, .2f, .4f, .9f), Fellow(0x50000203, TEXT("Fellow Four"), 180, 10, 1.f, .1f, .55f),
			Fellow(0x50000204, TEXT("Fellow Five"), 126, -1, .75f, 1.f, .05f), Fellow(0x50000205, TEXT("Fellow Six"), 275, 12, .45f, .6f, .7f),
			Fellow(0x50000206, TEXT("Fellow Seven"), 98, -1, 1.f, 1.f, 0.f), Fellow(0x50000207, TEXT("Fellow Eight"), 264, 12, .9f, .3f, .8f),
			Fellow(0x50000208, TEXT("Fellow Nine With a Long Name"), 201, 11, .35f, .5f, .65f)};

		const TCHAR* Online[] = {TEXT("Friend Alder"), TEXT("Friend Birch"), TEXT("Friend Cedar"), TEXT("Friend Elm"), TEXT("Friend Juniper"), TEXT("Friend Maple"),
			TEXT("Friend With a Name Long Enough to Be Cut"), TEXT("Friend Willow")};
		const TCHAR* Offline[] = {TEXT("Friend Ash"), TEXT("Friend Beech"), TEXT("Friend Cypress"), TEXT("Friend Fir"), TEXT("Friend Hazel"), TEXT("Friend Larch"),
			TEXT("Friend Linden"), TEXT("Friend Oak"), TEXT("Friend Pine"), TEXT("Friend Poplar"), TEXT("Friend Rowan"), TEXT("Friend Spruce"), TEXT("Friend Yew"), TEXT("Friend Holly")};
		int32 Guid = 0x50000300;
		for (const TCHAR* N : Online)
		{
			S.Friends.Add({Guid++, N, true});
		}
		for (const TCHAR* N : Offline)
		{
			S.Friends.Add({Guid++, N, false});
		}
		PersonalUICommunityModel::SortFriends(S.Friends);

		const TCHAR* Characters[] = {TEXT("Squelched One"), TEXT("Squelched Two"), TEXT("Squelched Three"), TEXT("Squelched Four"), TEXT("Squelched Five"),
			TEXT("Squelched Six"), TEXT("Squelched Seven"), TEXT("Squelched Eight"), TEXT("Squelched Nine"), TEXT("Squelched Ten"), TEXT("Squelched Eleven"),
			TEXT("Squelched Twelve"), TEXT("Squelched Character With a Name Long Enough to Be Cut")};
		const TCHAR* Accounts[] = {TEXT("Account One"), TEXT("Account Two"), TEXT("Account Three"), TEXT("Account Four"), TEXT("Account Five"),
			TEXT("Account Six"), TEXT("Account Seven"), TEXT("Account Eight"), TEXT("Account Nine")};
		Guid = 0x50000400;
		for (const TCHAR* N : Characters)
		{
			S.Squelches.Add({Guid++, N, false});
		}
		for (const TCHAR* N : Accounts)
		{
			S.Squelches.Add({0, N, true});
		}
		PersonalUICommunityModel::SortSquelches(S.Squelches);
		return S;
	}

	TSharedPtr<SPersonalUICommunityPage> CommunityPage(const FString& Id)
	{
		for (const TSharedRef<SPersonalUICommunityPage>& P : PersonalUICommunity::Pages())
		{
			if (P->GetWindowId() == Id)
			{
				return P;
			}
		}
		return nullptr;
	}

	// --- Spells ----------------------------------------------------------------------------------------------------------------

	FPersonalUISpellsSnapshot Spells()
	{
		struct FMadeUp
		{
			const TCHAR* Name;
			int32 School;
			int32 Level;
		};
		static const FMadeUp List[] = {
			{TEXT("Acid Protection Self VII"), 2, 7}, {TEXT("Armor Self VII"), 2, 7}, {TEXT("Blade Protection Self VII"), 2, 7}, {TEXT("Bludgeon Protection Self VII"), 2, 7},
			{TEXT("Cold Protection Self VII"), 2, 7}, {TEXT("Fire Protection Self VII"), 2, 7}, {TEXT("Heal Self VII"), 2, 7}, {TEXT("Imperil Other VII"), 2, 7},
			{TEXT("Lightning Protection Self VII"), 2, 7}, {TEXT("Piercing Protection Self VII"), 2, 7}, {TEXT("Regeneration Self VII"), 2, 7}, {TEXT("Revitalize Self VII"), 2, 7},
			{TEXT("Coordination Self VII"), 4, 7}, {TEXT("Endurance Self VII"), 4, 7}, {TEXT("Focus Self VII"), 4, 7}, {TEXT("Quickness Self VII"), 4, 7},
			{TEXT("Strength Self VII"), 4, 7}, {TEXT("Willpower Self VII"), 4, 7}, {TEXT("Incantation of Melee Defense Mastery Self"), 4, 8},
			{TEXT("Blood Drinker Self VII"), 3, 7}, {TEXT("Defender Self VII"), 3, 7}, {TEXT("Heart Seeker Self VII"), 3, 7}, {TEXT("Impenetrability VII"), 3, 7},
			{TEXT("Swift Killer Self VII"), 3, 7}, {TEXT("Flame Bolt VII"), 1, 7}, {TEXT("Force Bolt VII"), 1, 7}, {TEXT("Lightning Arc VII"), 1, 7},
			{TEXT("Incantation of Whirling Blade Streak Toward the Target Far Away"), 1, 8}, {TEXT("Nether Bolt VII"), 5, 7}, {TEXT("Corrosion VII"), 5, 7},
			{TEXT("Portal Recall"), 3, 1}, {TEXT("Lifestone Recall"), 3, 1}};
		// Through the client's own reading (its order and its fixed list of components): the spells known, the components carried and kept.
		PersonalUISpellsModel::FSource Src;
		for (int32 I = 0; I < UE_ARRAY_COUNT(List); ++I)
		{
			Src.Known.Add(2000 + I);
		}
		Src.Filters = 0x3FFFu;
		Src.SpellInfo = [](int32 Id, FString& Name, int32& School, int32& Level, uint32& Order)
		{
			const int32 I = Id - 2000;
			if (I < 0 || I >= UE_ARRAY_COUNT(List))
			{
				return false;
			}
			Name = List[I].Name;
			School = List[I].School;
			Level = List[I].Level;
			Order = uint32(I);
			return true;
		};
		Src.Components = {{693, TEXT("Chorizite"), 1, 0x06001A0C}, {691, TEXT("Copper Scarab"), 1, 0x06001A01}, {7300, TEXT("Dark Scarab"), 1, 0x06001A0B},
			{689, TEXT("Diamond Scarab"), 1, 0x06001A02}, {687, TEXT("Gold Scarab"), 1, 0x06001A05}, {688, TEXT("Iron Scarab"), 1, 0x06001A06},
			{686, TEXT("Lead Scarab"), 1, 0x06001A07}, {37155, TEXT("Mana Scarab"), 1, 0x06001A08}, {8897, TEXT("Platinum Scarab"), 1, 0x06001A09},
			{692, TEXT("Pyreal Scarab"), 1, 0x06001A0A}, {690, TEXT("Silver Scarab"), 1, 0x06001A0D}, {7299, TEXT("Hyssop"), 2, 0x06001A03},
			{1650, TEXT("Prismatic Taper"), 6, 0x06001A04}};
		auto Held = [](int32 Wcid, int32 Stack)
		{
			FACEWorldObject O;
			O.WeenieClassId = Wcid;
			O.StackSize = Stack;
			return O;
		};
		PersonalUISpellsModel::AddCarried(Src.Carried, {Held(691, 45), Held(687, 12), Held(688, 30), Held(686, 8), Held(37155, 250), Held(8897, 18), Held(690, 64),
			Held(1650, 12345), Held(689, 1)});
		Src.Desired = {{691, 25}, {687, 10}, {37155, 100}, {1650, 2000}};
		FPersonalUISpellsSnapshot S;
		PersonalUISpellsModel::Read(Src, S);
		return S;
	}

	TSharedPtr<SPersonalUISpellsPage> SpellsPage(const FString& Id)
	{
		for (const TSharedRef<SPersonalUISpellsPage>& P : PersonalUISpells::Pages())
		{
			if (P->GetWindowId() == Id)
			{
				return P;
			}
		}
		return nullptr;
	}

	// --- Character -------------------------------------------------------------------------------------------------------------

	/** A made-up cumulative experience table: rank r costs 10 * r more than the rank before. */
	TArray<int64> Table(int32 Ranks)
	{
		TArray<int64> T;
		T.Add(0);
		for (int32 R = 1; R <= Ranks; ++R)
		{
			T.Add(T.Last() + 10 * R);
		}
		return T;
	}

	bool XpToNext(const TArray<int64>& List, int32 Spent, int32 RankCount, int64& Needed, int64& Max)
	{
		Needed = Max = 0;
		int32 Next = INDEX_NONE;
		for (int32 I = 0; I < List.Num(); ++I)
		{
			if (List[I] > Spent)
			{
				Next = I;
				break;
			}
		}
		if (Next == INDEX_NONE)
		{
			return true;
		}
		const int32 Target = FMath::Min(List.Num() - 1, Next + FMath::Max(1, RankCount) - 1);
		Needed = List[Target] - Spent;
		Max = FMath::Max<int64>(0, List.Last() - Spent);
		return true;
	}

	const TArray<int64>& AttributeTable() { static const TArray<int64> T = Table(190); return T; }
	const TArray<int64>& VitalTable() { static const TArray<int64> T = Table(196); return T; }
	const TArray<int64>& TrainedTable() { static const TArray<int64> T = Table(208); return T; }
	const TArray<int64>& SpecializedTable() { static const TArray<int64> T = Table(226); return T; }

	FACESkillInfo Skill(int32 Id, const TCHAR* Name, int32 Sac, int32 Base, int32 Current, int32 Ranks = 0)
	{
		FACESkillInfo S;
		S.SkillId = Id;
		S.Name = Name;
		S.AdvancementClass = Sac;
		S.Base = Base;
		S.Current = Current;
		S.Ranks = Ranks;
		S.XpSpent = int32(Sac >= 3 ? SpecializedTable()[FMath::Min(Ranks, 226)] : Sac == 2 ? TrainedTable()[FMath::Min(Ranks, 208)] : 0);
		return S;
	}

	/** A made-up level 275 character: attributes raised, one buffed down; skills in every group, enough for the list to scroll. */
	FACEPlayerVitals Vitals()
	{
		FACEPlayerVitals V;
		V.bValid = true;
		V.Level = 275;
		V.Gender = 1;
		V.HeritageGroup = 5;
		V.TemplateName = TEXT("Adventurer");
		V.PlayerKillerStatus = 0x02;
		V.TotalExperience = 191226079405;
		V.AvailableExperience = 8202023334;
		V.AvailableLuminance = 254000;
		V.MaximumLuminance = 1500000;
		V.bHasLuminanceBalance = true;
		V.AvailableSkillCredits = 3;
		auto Attr = [&](int32& Value, int32& Start, int32& Ranks, int32& Spent, float& Add, int32 InStart, int32 InRanks, int32 Bonus)
		{
			Start = InStart;
			Ranks = InRanks;
			Value = InStart + InRanks;
			Spent = int32(AttributeTable()[InRanks]);
			Add = float(Bonus);
		};
		Attr(V.Strength, V.StrengthStart, V.StrengthRanks, V.StrengthXpSpent, V.StrengthEnchantAdd, 100, 185, 85);
		Attr(V.Endurance, V.EnduranceStart, V.EnduranceRanks, V.EnduranceXpSpent, V.EnduranceEnchantAdd, 100, 100, 70);
		Attr(V.Coordination, V.CoordinationStart, V.CoordinationRanks, V.CoordinationXpSpent, V.CoordinationEnchantAdd, 100, 190, 85);
		Attr(V.Quickness, V.QuicknessStart, V.QuicknessRanks, V.QuicknessXpSpent, V.QuicknessEnchantAdd, 60, 100, -20);
		Attr(V.Focus, V.FocusStart, V.FocusRanks, V.FocusXpSpent, V.FocusEnchantAdd, 90, 100, 70);
		Attr(V.Self, V.SelfStart, V.SelfRanks, V.SelfXpSpent, V.SelfEnchantAdd, 100, 100, 0);
		V.Health = 600;
		V.MaxHealth = 689;
		V.BaseMaxHealth = 500;
		V.HealthXpSpent = int32(VitalTable()[50]);
		V.Stamina = 512;
		V.MaxStamina = 843;
		V.BaseMaxStamina = 700;
		V.StaminaXpSpent = int32(VitalTable()[60]);
		V.Mana = V.MaxMana = 776;
		V.BaseMaxMana = 600;
		V.ManaXpSpent = int32(VitalTable()[70]);
		V.Skills = {
			Skill(6, TEXT("Melee Defense"), 3, 416, 670, 100), Skill(44, TEXT("Heavy Weapons"), 3, 420, 618, 110), Skill(49, TEXT("Dual Wield"), 3, 380, 540, 90),
			Skill(14, TEXT("Arcane Lore"), 2, 226, 480, 80), Skill(24, TEXT("Run"), 2, 508, 762, 120), Skill(22, TEXT("Jump"), 2, 401, 655, 120),
			Skill(7, TEXT("Missile Defense"), 2, 310, 440, 95), Skill(15, TEXT("Magic Defense"), 2, 298, 432, 95), Skill(21, TEXT("Healing"), 2, 254, 389, 70),
			Skill(36, TEXT("Loyalty"), 2, 160, 160, 10), Skill(33, TEXT("Life Magic"), 2, 330, 470, 100), Skill(31, TEXT("Creature Enchantment"), 2, 335, 475, 100),
			Skill(32, TEXT("Item Enchantment"), 2, 320, 460, 100), Skill(37, TEXT("Fletching"), 2, 150, 150, 5),
			Skill(20, TEXT("Deception"), 1, 50, 50), Skill(19, TEXT("Assess Person"), 1, 15, 15), Skill(27, TEXT("Assess Creature"), 1, 15, 15),
			Skill(23, TEXT("Lockpick"), 1, 48, 48), Skill(39, TEXT("Cooking"), 1, 30, 30), Skill(40, TEXT("Salvaging"), 1, 0, 0),
			Skill(48, TEXT("Shield"), 1, 56, 56), Skill(38, TEXT("Alchemy"), 1, 15, 15), Skill(54, TEXT("Summoning"), 1, 0, 0), Skill(35, TEXT("Leadership"), 1, 30, 30),
		};
		V.StatQualityInts.Add(98, 1782660840);
		V.StatQualityInts.Add(390, 9);
		V.StatQualityInts.Add(354, 1);
		V.StatQualityInts.Add(362, 2);
		V.StatQualityInts.Add(333, 7);
		V.StatQualityInts.Add(339, 5);
		V.StatQualityInts.Add(219, 10);
		V.StatQualityInts.Add(246, 2);
		V.StatQualityInts.Add(229, 1);
		V.StatQualityInts.Add(234, 1);
		V.StatQualityInts.Add(294, 1);
		V.StatQualityInts.Add(309, 1);
		V.StatQualityInts.Add(224, 1);
		V.NumDeaths = 574;
		V.ChessRank = 1400;
		V.FishingSkill = 0;
		V.CarryingCapacityAugs = 5;
		return V;
	}

	const TArray<FString>& TitleNames()
	{
		static const TArray<FString> Names = {TEXT("Adventurer of the Test Lands"), TEXT("Annihilator"), TEXT("Bug Butcher"), TEXT("Champion of the Test Arena"), TEXT("Drudge Slayer"),
			TEXT("Explorer"), TEXT("Friend of the Mosswarts"), TEXT("Gladiator"), TEXT("Hero of the Long Road Who Walked Every Path in the Lands"), TEXT("Lore Keeper"),
			TEXT("Master of Arms"), TEXT("Olthoi Hunter"), TEXT("Pathfinder"), TEXT("Seeker"), TEXT("Slayer of Tests"), TEXT("Test Tinker"), TEXT("Tusker Tamer"),
			TEXT("Wanderer"), TEXT("Warden"), TEXT("Wayfarer")};
		return Names;
	}

	FPersonalUICharacterSnapshot Character()
	{
		PersonalUICharacterModel::FSource S;
		S.Name = TEXT("Test Character");
		S.DisplayTitle = 103;
		for (int32 I = 0; I < TitleNames().Num(); ++I)
		{
			S.TitleIds.Add(100 + I);
		}
		S.bBurdenKnown = true;
		S.Burden = 1000;
		S.SkillInfo = [](int32 Id, FString& Name, int32& Icon) { Icon = 0x06001000 + Id; return true; };
		S.TrainedCost = [](int32 Id, int32& Cost) { Cost = Id == 20 ? 4 : Id == 19 ? 2 : 6; return true; };
		S.MinLevel = [](int32 Id, int32& Level) { Level = Id == 38 || Id == 54 ? 2 : 1; return true; };
		S.SkillTip = [](int32 Id) { return FString::Printf(TEXT("Skill %d."), Id); };
		S.XpToNext = [](const FPersonalUICharacterStat& Stat, int32 Sac, int32 Ranks, int64& Needed, int64& Max)
		{
			const TArray<int64>& T = Stat.Kind == EPersonalUIStatKind::Attribute ? AttributeTable() : Stat.Kind == EPersonalUIStatKind::Vital ? VitalTable()
				: Sac >= 3 ? SpecializedTable() : TrainedTable();
			return XpToNext(T, Stat.XpSpent, Ranks, Needed, Max);
		};
		S.XpToLevel = [](int64, int32, int64& Needed, float& Share) { Needed = 2031075423; Share = 0.38f; return true; };
		S.TitleName = [](int32 Id) { return TitleNames().IsValidIndex(Id - 100) ? TitleNames()[Id - 100] : FString(); };
		FPersonalUICharacterSnapshot Out;
		PersonalUICharacterModel::Read(Vitals(), S, Out);
		return Out;
	}

	PersonalUICharacterSummary::FCantripsInput Cantrips()
	{
		using namespace PersonalUICharacterSummary;
		FCantripsInput In;
		In.SpellName = [](int32 Id) { return FString::Printf(TEXT("Spell %d"), Id); };
		In.Training = [](int32 Skill) { return Skill == 44 || Skill == 6 ? 3 : Skill == 21 ? 2 : 1; };
		FWorn A;
		A.Name = TEXT("Celdon Breastplate of the Long Test Name That Runs Past Its Column");
		A.Spells = {6107, 4696};
		A.SpellNames = {TEXT("Legendary Strength"), TEXT("Epic Invulnerability")};
		FWorn B;
		B.Name = TEXT("Amuli Coat");
		B.Spells = {6107, 6072};
		B.SpellNames = {TEXT("Legendary Strength"), TEXT("Legendary Heavy Weapon Aptitude")};
		In.Worn = {{0x10, A}, {0x11, B}};
		In.Active = {6107, 6072, 4696, 2573, 4827};
		return In;
	}

	TSharedPtr<SPersonalUICharacterPage> CharacterPage(const FString& Id)
	{
		for (const TSharedRef<SPersonalUICharacterPage>& P : PersonalUICharacter::Pages())
		{
			if (P->GetWindowId() == Id)
			{
				return P;
			}
		}
		return nullptr;
	}

	// --- Quests ----------------------------------------------------------------------------------------------------------------

	FPersonalUIContractSource Contract(int32 Id, const TCHAR* Name, int32 Stage)
	{
		FPersonalUIContractSource S;
		S.Id = Id;
		S.Stage = Stage;
		S.bInfo = true;
		S.Name = Name;
		S.Description = FString::Printf(TEXT("The text of %s, as the contract giver tells it."), Name);
		S.NameNPCStart = TEXT("Contract Giver Name");
		S.CellNPCStart = 0x2B11001Bu;
		S.OriginNPCStart = FVector3f(156.f, 40.f, 0.f);
		S.CellQuestArea = 0x2B110100u;
		S.OriginQuestArea = FVector3f(72.f, 96.f, 0.f);
		return S;
	}

	/** Every status (available, in progress, a count, done, done with its repeat timer, a timed one), enough for the bar; a name cut at its cell. */
	FPersonalUIQuestsSnapshot Quests()
	{
		FPersonalUIQuestsSnapshot S;
		S.bValid = true;
		TArray<FPersonalUIContractSource> All;
		const TCHAR* InProgress[] = {TEXT("Kill: Test Drudges"), TEXT("Collect: Test Feathers"), TEXT("Deliver the Test Letter"), TEXT("Kill: Test Mosswarts"),
			TEXT("Explore the Test Caverns"), TEXT("Kill: Test Banderlings"), TEXT("Kill: Test Golems"), TEXT("Collect: Test Shards")};
		int32 Id = 100;
		for (const TCHAR* N : InProgress)
		{
			All.Add(Contract(Id++, N, 2));
		}
		const TCHAR* Available[] = {TEXT("Kill: Test Wisps"), TEXT("Kill: Test Olthoi"), TEXT("A Contract Name Long Enough to Run Past the Column Into the Status")};
		for (const TCHAR* N : Available)
		{
			All.Add(Contract(Id++, N, 1));
		}
		FPersonalUIContractSource Count = Contract(Id++, TEXT("Hunting: Test Armoredillos"), 9);
		Count.DescriptionProgress = TEXT("%d/30 Armoredillos");
		All.Add(Count);
		All.Add(Contract(Id++, TEXT("Done: Test Trial"), 3));
		All.Add(Contract(Id++, TEXT("Done: Test Errand"), 3));
		FPersonalUIContractSource Repeat = Contract(Id++, TEXT("Daily: Test Patrol"), 3);
		Repeat.TimeWhenRepeats = 72000.0;
		All.Add(Repeat);
		FPersonalUIContractSource Repeat2 = Contract(Id++, TEXT("Daily: Test Hunt"), 3);
		Repeat2.TimeWhenRepeats = 3600.0;
		Repeat2.Elapsed = 600.0;
		All.Add(Repeat2);
		FPersonalUIContractSource Timed = Contract(Id++, TEXT("Escort: Timed Test Run"), 2);
		Timed.TimeWhenDone = 3600.0;
		Timed.Elapsed = 60.0;
		All.Add(Timed);
		const TCHAR* More[] = {TEXT("Kill: Test Skeletons"), TEXT("Kill: Test Shadows"), TEXT("Collect: Test Gems"), TEXT("Kill: Test Tuskers"), TEXT("Kill: Test Virindi")};
		for (const TCHAR* N : More)
		{
			All.Add(Contract(Id++, N, 2));
		}
		for (const FPersonalUIContractSource& Each : All)
		{
			S.Contracts.Add(PersonalUIQuestsModel::MakeContract(Each));
		}
		PersonalUIQuestsModel::Sort(S.Contracts, EPersonalUIContractSort::Name, false);
		auto Book = [](int32 Guid, const TCHAR* Name)
		{
			FPersonalUIBookItem B;
			B.Guid = Guid;
			B.Name = Name;
			B.bCarried = true;
			B.IconId = 0x06001000 + Guid % 100;
			return B;
		};
		S.Books = {Book(1001, TEXT("Test Tome")), Book(1002, TEXT("Blank Book")), Book(1003, TEXT("A Note")), Book(1004, TEXT("Travel Journal"))};
		return S;
	}

	TArray<FPersonalUIJournalPage> Journal()
	{
		TArray<FPersonalUIJournalPage> Pages;
		const TCHAR* Titles[] = {TEXT("Test Notes"), TEXT("Command Notes"), TEXT("Test Dungeon Route"), TEXT("Keys and Doors"), TEXT("Trade Prices"), TEXT("Buff List"),
			TEXT("A Page Title Long Enough to Run Past Its Column"), TEXT("Cooking Recipes"), TEXT("Portal Ties"), TEXT("Quest Timers"), TEXT("Salvage Notes"), TEXT("Friends' Hours"),
			TEXT("Hunting Spots"), TEXT("Gear Plan"), TEXT("Augmentations"), TEXT("Luminance"), TEXT("Daily Runs"), TEXT("Misc")};
		const TCHAR* Labels[] = {TEXT(""), TEXT("cmd"), TEXT("rt1"), TEXT("key2"), TEXT("tr3"), TEXT("bf4")};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Titles); ++I)
		{
			FPersonalUIJournalPage P;
			P.Title = Titles[I];
			P.Label = Labels[I % UE_ARRAY_COUNT(Labels)];
			P.Notes = FString::Printf(TEXT("The notes of page %d."), I + 1);
			P.Location = I % 3 == 0 ? FString(TEXT("42.1N, 33.6E")) : FString(TEXT("None"));
			P.Days = I % 4 == 1 ? 1 : 0;
			P.Hours = I % 4 == 1 ? 20 : 0;
			P.Minutes = I % 4 == 1 ? 30 : 0;
			Pages.Add(P);
		}
		return Pages;
	}

	/** An open book of two pages by another character with a long name (cut with an ellipsis), the first page long enough to scroll. */
	FACEBookInfo OpenBook()
	{
		FACEBookInfo B;
		B.bOpen = true;
		B.BookGuid = 1001;
		B.MaxPages = 10;
		B.MaxCharsPerPage = 4000;
		FString Long;
		for (int32 I = 0; I < 24; ++I)
		{
			Long += TEXT("The words on this page tell of a long walk through the test lands, past the river and over the hills to the old tower. ");
		}
		for (const FString& Text : {Long, FString(TEXT("A second, short page."))})
		{
			B.Pages.Add(Text);
			B.PageTextIncluded.Add(true);
			FACEBookPageAuthor A;
			A.Guid = 0x50000999;
			A.Name = TEXT("Author Name With a Title Long Enough to Be Cut");
			B.PageAuthors.Add(A);
		}
		B.NumPages = B.Pages.Num();
		B.CurrentPage = 0;
		return B;
	}

	TSharedPtr<SPersonalUIQuestsPage> QuestsPage(const FString& Id)
	{
		for (const TSharedRef<SPersonalUIQuestsPage>& P : PersonalUIQuests::Pages())
		{
			if (P->GetWindowId() == Id)
			{
				return P;
			}
		}
		return nullptr;
	}

	// --- World -----------------------------------------------------------------------------------------------------------------

	/** A place in Holtburg at 42.1N 33.6E (landblock A9B4). */
	FACEPosition Holtburg()
	{
		FACEPosition P;
		P.CellId = int32(0xA9B40000u);
		P.Location = FVector(84.0, 12.0, 0.0);
		return P;
	}

	/** An owned cottage, its maintenance paid or not. */
	PersonalUIHousing::FFacts House(bool bPaid)
	{
		PersonalUIHousing::FFacts F;
		F.bQueried = true;
		F.bOwned = true;
		F.Type = 1;
		F.BuyTime = 1796839860;
		F.RentTime = F.BuyTime;
		F.Purchased = F.BuyTime;
		auto Pay = [](int32 Required, int32 Paid, const TCHAR* Name, const TCHAR* Plural)
		{
			FACEHousePayment P;
			P.Required = Required;
			P.Paid = Paid;
			P.Name = Name;
			P.PluralName = Plural;
			return P;
		};
		F.Buy = {Pay(300000, 300000, TEXT("Pyreal"), TEXT("Pyreals")), Pay(1, 1, TEXT("Writ of Refuge"), TEXT("Writs of Refuge")), Pay(1, 1, TEXT("Littoral Siraluun Claw"), TEXT(""))};
		F.Rent = {Pay(30000, bPaid ? 30000 : 12000, TEXT("Pyreal"), TEXT("Pyreals"))};
		F.bHasLocation = true;
		F.Coordinates = FVector2D(29.1, 48.0);
		F.LocationText = TEXT("48.0N, 29.1E");
		return F;
	}

	FString SavedAtlas()
	{
		return FPaths::ProjectSavedDir() / TEXT("Automation/LayoutDump/FilledMenu.atlas.json");
	}

	FString JournalFile()
	{
		return FPaths::ProjectSavedDir() / TEXT("Automation/LayoutDump/FilledMenu.journal.json");
	}

	/** The pages' data and art while the test runs; all put back after. */
	struct FScope
	{
		FPersonalUICommunitySnapshot CommunityData = Community();
		PersonalUICommunity::FEnv CommunityEnv;
		FPersonalUISpellsSnapshot SpellsData = Spells();
		PersonalUISpells::FEnv SpellsEnv;
		FPersonalUICharacterSnapshot CharacterData = Character();
		FPersonalUIQuestsSnapshot QuestsData = Quests();
		PersonalUIQuests::FEnv QuestsEnv;
		TSharedRef<FACESession> Session = MakeShared<FACESession>();

		FScope()
		{
			PersonalUILayoutDump::ArtTints().Add(SpellColor, TEXT("spell icon"));
			PersonalUILayoutDump::ArtTints().Add(ItemColor, TEXT("item icon"));
			const FSlateBrush* Spell = PersonalUILayoutDump::ArtBrush(SpellColor, TEXT("spell icon"));
			const FSlateBrush* Item = PersonalUILayoutDump::ArtBrush(ItemColor, TEXT("item icon"));
			PersonalUICommunity::SetEnvForTests(&CommunityEnv);
			PersonalUICommunity::SetSnapshotForTests(&CommunityData);
			SpellsEnv.Icon = [Spell, Item](int32 Id) -> const FSlateBrush* { return Id > 0 ? Spell : Id < 0 ? Item : nullptr; };
			SpellsEnv.Details = [](int32 Id)
			{
				return PersonalUISpellsModel::ParseExamination(TEXT("Life Magic\nDifficulty: 325\nBase mana: 70\nRange: 5.0 m + 0.250 m per skill point\nBase duration: 240 seconds\n\n")
					TEXT("Increases the target's natural armor by 200 points.\n\nIngredients: Platinum Scarab, Prismatic Taper (4)"), TEXT("Increases the target's natural armor by 200 points."));
			};
			PersonalUISpells::SetEnvForTests(&SpellsEnv);
			PersonalUISpells::SetSnapshotForTests(&SpellsData);
			PersonalUICharacter::SetSnapshotForTests(&CharacterData);
			PersonalUICharacter::SetIconsForTests([Item](int32) { return Item; });
			PersonalUICharacter::SetNoPendingForTests(true);
			PersonalUICharacterSummary::SetCantripsForTests(Cantrips());
			// Luminance: Nalicana's auras full, partly raised and not raised; the seers' with some.
			PersonalUICharacterSummary::SetLuminanceForTests(TMap<int32, int32>{{338, 5}, {335, 3}, {336, 0}, {334, 2}, {333, 5}, {342, 1}, {340, 5}, {339, 0}, {343, 4}, {365, 6}, {344, 2}});
			// Quests: the journal's file, the open book from a session of its own, the books' art.
			FFileHelper::SaveStringToFile(PersonalUIQuestsModel::WriteJournal(Journal()), *JournalFile());
			QuestsEnv.Session = [this]() -> FACESession* { return &Session.Get(); };
			QuestsEnv.OpenBook = [](int32) {};
			QuestsEnv.JournalPath = [] { return JournalFile(); };
			QuestsEnv.JournalWritten = [] {};
			QuestsEnv.Icons = [Item](const FPersonalUIBookItem&) { FPersonalUIBackpackIcons I; I.Icon = Item; return I; };
			PersonalUIQuests::ResetForTests();
			PersonalUIQuests::SetEnvForTests(&QuestsEnv);
			PersonalUIQuests::SetSnapshotForTests(&QuestsData);
			// World: the client's atlas (its places are the game's), the character in Holtburg, an owned house.
			PersonalUIMapDestination::ResetForTests();
			PersonalUIWorld::ResetForTests();
			PersonalUIWorld::SetPlayerForTests(Holtburg());
			PersonalUIWorld::SetDateTimeForTests(FString(TEXT("Frostfell 29, 122 P.Y.  Midsong")));
			IFileManager::Get().Delete(*SavedAtlas(), false, true, true);
			PersonalUIAtlas::SetPathsForTests(FString(), SavedAtlas());
			PersonalUIAtlas::WaitForTests();
			PersonalUIAtlas::Tick();
			PersonalUIHousing::SetNowForTests(int64(1796839860) + 10 * 86400);
		}
		~FScope()
		{
			Fresh();
			PersonalUICommunity::SetSnapshotForTests(nullptr);
			PersonalUICommunity::SetEnvForTests(nullptr);
			PersonalUICommunity::ResetForTests();
			PersonalUISpells::SetSnapshotForTests(nullptr);
			PersonalUISpells::SetEnvForTests(nullptr);
			PersonalUICharacter::SetSnapshotForTests(nullptr);
			PersonalUICharacter::SetIconsForTests(nullptr);
			PersonalUICharacter::SetNoPendingForTests(false);
			PersonalUICharacterSummary::SetCantripsForTests({});
			PersonalUICharacterSummary::SetLuminanceForTests({});
			PersonalUIQuests::SetEnvForTests(nullptr);
			PersonalUIQuests::SetSnapshotForTests(nullptr);
			PersonalUIQuests::ResetForTests();
			IFileManager::Get().Delete(*JournalFile(), false, true, true);
			PersonalUIHousing::SetFactsForTests({});
			PersonalUIHousing::SetNowForTests({});
			PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
			PersonalUIWorld::SetDateTimeForTests(TOptional<FString>());
			PersonalUIMapDestination::ResetForTests();
			PersonalUIWorld::ResetForTests();
			PersonalUIAtlas::SetPathsForTests(FString(), FString());
			IFileManager::Get().Delete(*SavedAtlas(), false, true, true);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpFilledMenuTest, "PersonalDump.UILayouts.FilledMenu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpFilledMenuTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	using namespace PersonalUILayoutDumpFilledMenu;
	if (!CanDraw(*this))
	{
		return true;
	}
	FFixture Fixture(TEXT("FilledMenu"));
	FScope Scope;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Scale : Scales())
	{
		const FIntPoint Screen = SetStep(Scale, FVector2D(1400.0, 1100.0));
		const FIntPoint At(PersonalUISizes::CssPx(100.f, Scale), PersonalUISizes::CssPx(100.f, Scale));
		// Opens a section's page in a new main menu window at the place every dump uses.
		auto Open = [&](const TCHAR* Section, const TCHAR* Page) -> FString
		{
			Fresh();
			const int32 S = PersonalUIMenu::FindSection(Section);
			const FString Id = PersonalUIMenu::OpenNew(S, PersonalUIMenu::FindPage(S, Page), FString(), TEXT("test"));
			if (Id.IsEmpty())
			{
				AddError(FString::Printf(TEXT("%d%%: %s, %s did not open"), Scale, Section, Page));
				return Id;
			}
			D.MoveTo(Id, At);
			Paint(DeskScene(), Screen);
			return Id;
		};

		// Community: a row selected and another hovered on each page with rows.
		struct FCommunityCase
		{
			const TCHAR* Page;
			const TCHAR* State;
			int32 Selected;
			int32 Hovered;
		};
		const FCommunityCase CommunityCases[] = {{TEXT("Allegiance"), TEXT("allegiance_filled"), 1, 3}, {TEXT("Fellowship"), TEXT("fellowship_filled"), 2, 3},
			{TEXT("Friends"), TEXT("friends_filled"), 2, 4}, {TEXT("Squelch"), TEXT("squelch_filled"), 1, 3}};
		for (const FCommunityCase& C : CommunityCases)
		{
			const FString Id = Open(TEXT("Community"), C.Page);
			const TSharedPtr<SPersonalUICommunityPage> P = CommunityPage(Id);
			if (!P)
			{
				AddError(FString::Printf(TEXT("%d%%: the Community page %s was not found"), Scale, C.Page));
				continue;
			}
			P->ClickRow(C.Selected);
			Paint(DeskScene(), Screen);
			const int32 Hovered = C.Hovered;
			DumpDesk(*this, TEXT("community"), C.State, Scale, Id, Screen, [P, Hovered]() { Hover(P->GetRow(Hovered)); });
		}

		// Spells: the Spellbook with a spell selected and another hovered; the Components with every column filled.
		{
			const FString Id = Open(TEXT("Spells"), TEXT("Spellbook"));
			if (const TSharedPtr<SPersonalUISpellsPage> P = SpellsPage(Id))
			{
				const TArray<TSharedPtr<SPersonalUISpellRow>>& Rows = P->GetSpellRows();
				if (Rows.Num() > 3 && Rows[1])
				{
					Rows[1]->Click();
				}
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("spells"), TEXT("spellbook_filled"), Scale, Id, Screen, [P]() { if (P->GetSpellRows().Num() > 3) Hover(P->GetSpellRows()[3]); });
			}
			const FString CompId = Open(TEXT("Spells"), TEXT("Components"));
			DumpDesk(*this, TEXT("spells"), TEXT("components_filled"), Scale, CompId, Screen);
		}

		// Character: a row selected and another hovered on Attributes, Skills and Titles; Information, Cantrips and Luminance filled.
		{
			struct FCharacterCase
			{
				const TCHAR* Page;
				const TCHAR* State;
				const TCHAR* SelectKey;
				const TCHAR* HoverKey;
			};
			const FCharacterCase Cases[] = {{TEXT("Attributes"), TEXT("attributes_filled"), TEXT("attribute:4"), TEXT("attribute:2")},
				{TEXT("Skills"), TEXT("skills_filled"), TEXT("skill:24"), TEXT("skill:14")}};
			for (const FCharacterCase& C : Cases)
			{
				const FString Id = Open(TEXT("Character"), C.Page);
				const TSharedPtr<SPersonalUICharacterPage> P = CharacterPage(Id);
				if (!P)
				{
					AddError(FString::Printf(TEXT("%d%%: the Character page %s was not found"), Scale, C.Page));
					continue;
				}
				if (const TSharedPtr<SPersonalUICharacterRow> Row = P->GetRow(C.SelectKey))
				{
					Row->Click();
				}
				Paint(DeskScene(), Screen);
				const FString HoverKey = C.HoverKey;
				DumpDesk(*this, TEXT("character"), C.State, Scale, Id, Screen, [P, HoverKey]() { Hover(P->GetRow(HoverKey)); });
			}
			{
				const FString Id = Open(TEXT("Character"), TEXT("Titles"));
				if (const TSharedPtr<SPersonalUICharacterPage> P = CharacterPage(Id))
				{
					if (P->GetTitleRows().Num() > 5 && P->GetTitleRows()[5])
					{
						P->GetTitleRows()[5]->Click();
					}
					Paint(DeskScene(), Screen);
					DumpDesk(*this, TEXT("character"), TEXT("titles_filled"), Scale, Id, Screen, [P]() { if (P->GetTitleRows().Num() > 1) Hover(P->GetTitleRows()[1]); });
				}
			}
			for (const TPair<const TCHAR*, const TCHAR*> Page : {TPair<const TCHAR*, const TCHAR*>{TEXT("Information"), TEXT("information_filled")},
				{TEXT("Cantrips"), TEXT("cantrips_filled")}, {TEXT("Luminance"), TEXT("luminance_filled")}})
			{
				const FString Id = Open(TEXT("Character"), Page.Key);
				DumpDesk(*this, TEXT("character"), Page.Value, Scale, Id, Screen);
			}
		}
		// Quests: a contract selected and another hovered; the journal's pages, one selected and another hovered; an open book.
		{
			const FString Id = Open(TEXT("Quests"), TEXT("Contracts"));
			if (const TSharedPtr<SPersonalUIQuestsPage> P = QuestsPage(Id))
			{
				// The timed contract selected (its timer shows), the first hovered.
				P->SelectContract(116);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("quests"), TEXT("contracts_filled"), Scale, Id, Screen, [P]() { Hover(P->GetContractRow(100)); });
			}
			const FString JournalId = Open(TEXT("Quests"), TEXT("Journal"));
			if (const TSharedPtr<SPersonalUIQuestsPage> P = QuestsPage(JournalId))
			{
				PersonalUIQuests::SelectJournalPage(1, TEXT("test"));
				P->Tick(FGeometry(), 0.0, 0.f);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("quests"), TEXT("journal_filled"), Scale, JournalId, Screen, [P]() { Hover(P->GetJournalRow(3)); });
			}
			const FString BooksId = Open(TEXT("Quests"), TEXT("Books"));
			if (const TSharedPtr<SPersonalUIQuestsPage> P = QuestsPage(BooksId))
			{
				PersonalUIQuests::Tick(0.f);
				FPersonalNewInterface::SetBookForTests(Scope.Session.Get(), Player, OpenBook());
				PersonalUIQuests::ReadNow();
				P->Tick(FGeometry(), 0.0, 0.f);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("quests"), TEXT("books_filled"), Scale, BooksId, Screen);
			}
		}

		// World: the Map's list of the places in view (one selected, one hovered), the Atlas (a place chosen, another hovered), the House.
		{
			PersonalUIWorld::SetShow(PersonalUIWorld::EShow::PointsOfInterest, true, TEXT("test"));
			PersonalUIWorld::SetZoomMeters(false, 6000.0, nullptr);
			// The view on the character (the Center gem on), so the character's arrow is in the map.
			PersonalUIWorld::CenterOnCharacter(TEXT("test"));
			const FString MapId = Open(TEXT("World"), TEXT("Map"));
			if (const TSharedPtr<SPersonalUIMapPage> P = StaticCastSharedPtr<SPersonalUIMapPage>(PersonalUIWorld::PageForTests(EPersonalUIWorldPage::Map)))
			{
				P->GetSurface()->Update(P->MapRectPx().Size());
				P->Refresh(FPlatformTime::Seconds());
				P->ClickRow(1);
				P->Refresh(FPlatformTime::Seconds());
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("world"), TEXT("map_filled"), Scale, MapId, Screen, [P]() { if (P->GetRows().Num() > 3) Hover(P->GetRows()[3]); });
			}
			PersonalUIMapDestination::ResetForTests();
			const FString AtlasId = Open(TEXT("World"), TEXT("Atlas"));
			if (const TSharedPtr<SPersonalUIAtlasPage> P = StaticCastSharedPtr<SPersonalUIAtlasPage>(PersonalUIWorld::PageForTests(EPersonalUIWorldPage::Atlas)))
			{
				P->Refresh();
				P->ClickPlace(2);
				P->Refresh();
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("world"), TEXT("atlas_filled"), Scale, AtlasId, Screen, [P]() { if (P->GetRows().Num() > 5) Hover(P->GetRows()[5]); });
			}
			PersonalUIMapDestination::ResetForTests();
			for (const bool bPaid : {false, true})
			{
				PersonalUIHousing::SetFactsForTests(House(bPaid));
				const FString HouseId = Open(TEXT("World"), TEXT("House"));
				DumpDesk(*this, TEXT("world"), bPaid ? TEXT("house_paid") : TEXT("house_filled"), Scale, HouseId, Screen);
			}
			PersonalUIHousing::SetFactsForTests({});
			PersonalUIWorld::SetShow(PersonalUIWorld::EShow::PointsOfInterest, false, TEXT("test"));
		}
	}
	Fresh();
	return true;
}
#endif
