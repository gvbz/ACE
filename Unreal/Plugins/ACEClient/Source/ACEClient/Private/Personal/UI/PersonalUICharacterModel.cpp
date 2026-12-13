#include "Personal/UI/PersonalUICharacterModel.h"
#include "ACETypes.h"
#include <ctime>

// The client's title names (a static table generated from ACE's CharacterTitle names), in an own namespace so the unity build
// never sees it twice in one place.
namespace PersonalUICharacterTitleTable
{
#include "Protocol/ACECharacterTitleNames.inl"
}

FString FPersonalUICharacterStat::Key() const
{
	const TCHAR* Prefix = Kind == EPersonalUIStatKind::Attribute ? TEXT("attribute") : Kind == EPersonalUIStatKind::Vital ? TEXT("vital") : TEXT("skill");
	return FString::Printf(TEXT("%s:%d"), Prefix, Id);
}

bool FPersonalUICharacterStat::IsRaisedWithXp() const
{
	return Kind != EPersonalUIStatKind::Skill || Group == EPersonalUISkillGroup::Specialized || Group == EPersonalUISkillGroup::Trained;
}

FString FPersonalUICharacterSnapshot::HeaderLine() const
{
	TArray<FString> Parts;
	for (const FString* Part : {&Gender, &Heritage, &Title})
	{
		if (!Part->IsEmpty())
		{
			Parts.Add(*Part);
		}
	}
	return FString::Join(Parts, TEXT(" "));
}

namespace
{
	uint64 GFindStatCalls = 0;
}

uint64 FPersonalUICharacterSnapshot::FindStatCalls()
{
	return GFindStatCalls;
}

const FPersonalUICharacterStat* FPersonalUICharacterSnapshot::FindStat(const FString& Key) const
{
	++GFindStatCalls;
	for (const TArray<FPersonalUICharacterStat>* List : {&Attributes, &Vitals, &Skills})
	{
		for (const FPersonalUICharacterStat& Stat : *List)
		{
			if (Stat.Key() == Key)
			{
				return &Stat;
			}
		}
	}
	return nullptr;
}

FString FPersonalUICharacterSnapshot::DisplayTitleName() const
{
	for (const FPersonalUICharacterTitle& T : Titles)
	{
		if (T.Id == DisplayTitle)
		{
			return T.Name;
		}
	}
	return DisplayTitle != 0 ? PersonalUICharacterModel::TitleNameFromClient(DisplayTitle) : FString();
}

namespace PersonalUICharacterModel
{
FString Number(int64 Value)
{
	const bool bNegative = Value < 0;
	FString Digits = FString::Printf(TEXT("%lld"), bNegative ? -Value : Value);
	FString Out;
	for (int32 I = 0; I < Digits.Len(); ++I)
	{
		if (I > 0 && (Digits.Len() - I) % 3 == 0)
		{
			Out.AppendChar(TEXT(','));
		}
		Out.AppendChar(Digits[I]);
	}
	return bNegative ? TEXT("-") + Out : Out;
}

FString Dash()
{
	return FString::Chr(TCHAR(0x2013));
}

FString GroupName(EPersonalUISkillGroup Group)
{
	switch (Group)
	{
	case EPersonalUISkillGroup::Specialized: return TEXT("Specialized Skills");
	case EPersonalUISkillGroup::Trained: return TEXT("Trained Skills");
	case EPersonalUISkillGroup::Untrained: return TEXT("Untrained Skills");
	default: return TEXT("Unusable Skills");
	}
}

FRaise PlanRaise(const FPersonalUICharacterStat& Stat, int64 Unassigned, int32 Times)
{
	FRaise Out;
	if (!Stat.IsRaisedWithXp())
	{
		Out.Why = Stat.Group == EPersonalUISkillGroup::Untrained ? TEXT("untrained (trained with skill credits)") : TEXT("unusable");
		return Out;
	}
	if (!Stat.bCostKnown)
	{
		Out.Why = TEXT("the cost table is not loaded");
		return Out;
	}
	if (Stat.bAtMax || Stat.MaxSpend <= 0)
	{
		Out.Why = TEXT("at the maximum");
		return Out;
	}
	const int64 Wanted = Times >= 10 ? Stat.TenCost : Stat.NextCost;
	if (Wanted <= 0)
	{
		Out.Why = TEXT("no cost");
		return Out;
	}
	// As retail's RaiseSelectedStat: the whole cost or nothing; never more than the stat can take.
	if (Unassigned < Wanted)
	{
		Out.Why = FString::Printf(TEXT("not enough experience (%s of %s)"), *Number(Unassigned), *Number(Wanted));
		return Out;
	}
	Out.bCan = true;
	Out.Xp = FMath::Min(Wanted, Stat.MaxSpend);
	Out.Points = Times >= 10 ? FMath::Max(1, Stat.TenPoints) : 1;
	return Out;
}

bool CanTrain(const FPersonalUICharacterStat& Stat, int32 Credits)
{
	return Stat.Kind == EPersonalUIStatKind::Skill && (Stat.Group == EPersonalUISkillGroup::Untrained || Stat.Group == EPersonalUISkillGroup::Unusable)
		&& Stat.TrainCost > 0 && Credits >= Stat.TrainCost;
}

float RaiseShare(const FPersonalUICharacterStat& Stat, int64 Unassigned)
{
	if (Stat.bAtMax || Stat.NextCost <= 0 || Unassigned >= Stat.NextCost)
	{
		return 1.f;
	}
	return FMath::Clamp(float(double(FMath::Max<int64>(0, Unassigned)) / double(Stat.NextCost)), 0.f, 1.f);
}

TArray<TPair<EPersonalUISkillGroup, TArray<int32>>> SkillGroups(const FPersonalUICharacterSnapshot& S)
{
	TArray<TPair<EPersonalUISkillGroup, TArray<int32>>> Out;
	for (const EPersonalUISkillGroup Group : {EPersonalUISkillGroup::Specialized, EPersonalUISkillGroup::Trained, EPersonalUISkillGroup::Untrained, EPersonalUISkillGroup::Unusable})
	{
		TArray<int32> Rows;
		for (int32 I = 0; I < S.Skills.Num(); ++I)
		{
			if (S.Skills[I].Group == Group)
			{
				Rows.Add(I);
			}
		}
		if (Rows.Num() > 0)
		{
			Out.Add({Group, MoveTemp(Rows)});
		}
	}
	return Out;
}

FString PkWords(int32 Status)
{
	// As the retail panel's header (FormatPkStatus in the binder).
	if ((Status & 0x04) != 0) { return TEXT("Player Killer"); }
	if ((Status & 0x40) != 0) { return TEXT("Player Killer Lite"); }
	if ((Status & 0x20) != 0) { return TEXT("Free"); }
	return TEXT("Non-Player Killer");
}

FString GenderName(int32 Gender)
{
	return Gender == 1 ? TEXT("Male") : Gender == 2 ? TEXT("Female") : FString();
}

FString HeritageName(int32 Heritage)
{
	// As the retail panel's header (FormatGenderHeritageTitle in the binder).
	static const TCHAR* Names[] = {TEXT(""), TEXT("Aluvian"), TEXT("Gharu'ndim"), TEXT("Sho"), TEXT("Viamontian"), TEXT("Umbraen"), TEXT("Gearknight"),
		TEXT("Tumerok"), TEXT("Lugian"), TEXT("Empyrean"), TEXT("Penumbraen"), TEXT("Undead"), TEXT("Olthoi"), TEXT("Olthoi")};
	return Heritage > 0 && Heritage < int32(UE_ARRAY_COUNT(Names)) ? FString(Names[Heritage]) : FString();
}

FString BornText(int64 UnixSeconds)
{
	if (UnixSeconds <= 0)
	{
		return FString();
	}
	// Local time, as retail's character information (it adds the seconds; the card has none).
	const time_t Timestamp = time_t(UnixSeconds);
	tm Local{};
#if PLATFORM_WINDOWS
	const bool bValid = localtime_s(&Local, &Timestamp) == 0;
#else
	const bool bValid = localtime_r(&Timestamp, &Local) != nullptr;
#endif
	if (!bValid)
	{
		return FString();
	}
	return FString::Printf(TEXT("%d/%d/%d %d:%02d %s"), Local.tm_mon + 1, Local.tm_mday, Local.tm_year + 1900,
		Local.tm_hour % 12 ? Local.tm_hour % 12 : 12, Local.tm_min, Local.tm_hour >= 12 ? TEXT("PM") : TEXT("AM"));
}

FString TimePlayed(int64 Seconds)
{
	struct FUnit { int64 Seconds; const TCHAR* One; const TCHAR* Many; };
	static const FUnit Units[] = {
		{365 * 86400, TEXT("Year"), TEXT("Years")},
		{30 * 86400, TEXT("Month"), TEXT("Months")},
		{7 * 86400, TEXT("Week"), TEXT("Weeks")},
		{86400, TEXT("Day"), TEXT("Days")},
		{3600, TEXT("Hour"), TEXT("Hours")},
		{60, TEXT("Minute"), TEXT("Minutes")},
		{1, TEXT("Second"), TEXT("Seconds")},
	};
	int64 Left = FMath::Max<int64>(0, Seconds);
	TArray<FString> Parts;
	for (const FUnit& Unit : Units)
	{
		const int64 N = Left / Unit.Seconds;
		Left -= N * Unit.Seconds;
		if (N > 0 && Parts.Num() < 3)
		{
			Parts.Add(FString::Printf(TEXT("%lld %s"), N, N == 1 ? Unit.One : Unit.Many));
		}
	}
	return Parts.Num() ? FString::Join(Parts, TEXT(" ")) : FString(TEXT("0 Seconds"));
}

FString TitleNameFromClient(int32 TitleId)
{
	return TitleId > 0 ? FString(PersonalUICharacterTitleTable::GetCharacterTitleName(uint32(TitleId))) : FString();
}

int32 AttributeIcon(int32 AttributeId)
{
	// The retail panel's icons (DidAttrIcon* in the binder).
	switch (AttributeId)
	{
	case 1: return 0x060002C8;
	case 2: return 0x060002C4;
	case 3: return 0x060002C6;
	case 4: return 0x060002C9;
	case 5: return 0x060002C5;
	case 6: return 0x060002C7;
	default: return 0;
	}
}

int32 VitalIcon(int32 VitalId)
{
	return VitalId == 1 ? 0x06004C3B : VitalId == 3 ? 0x06004C3C : VitalId == 5 ? 0x06004C3D : 0;
}

void FillCosts(FPersonalUICharacterStat& Stat, int32 AdvancementClass, const FSource& Source)
{
	Stat.bCostKnown = false;
	Stat.bAtMax = false;
	Stat.NextCost = Stat.TenCost = Stat.MaxSpend = 0;
	Stat.TenPoints = 0;
	if (!Stat.IsRaisedWithXp() || !Source.XpToNext)
	{
		return;
	}
	int64 Next = 0, Max = 0;
	if (!Source.XpToNext(Stat, AdvancementClass, 1, Next, Max))
	{
		return;
	}
	Stat.bCostKnown = true;
	Stat.MaxSpend = Max;
	if (Next <= 0 || Max <= 0)
	{
		Stat.bAtMax = true;
		return;
	}
	Stat.NextCost = Next;
	// The +10: the cost of up to ten points (the table stops at the maximum), and how many points that is.
	int64 Ten = Next, Last = Next;
	int32 Points = 1;
	for (int32 N = 2; N <= 10; ++N)
	{
		int64 Cost = 0, Unused = 0;
		if (!Source.XpToNext(Stat, AdvancementClass, N, Cost, Unused) || Cost <= Last)
		{
			break;
		}
		Ten = Last = Cost;
		Points = N;
	}
	Stat.TenCost = Ten;
	Stat.TenPoints = Points;
}

namespace
{
	FPersonalUICharacterStat MakeAttribute(const FACEPlayerVitals& V, int32 Id, const TCHAR* Name, const FSource& Source)
	{
		FPersonalUICharacterStat S;
		S.Kind = EPersonalUIStatKind::Attribute;
		S.Id = Id;
		S.Name = Name;
		S.IconDid = AttributeIcon(Id);
		S.Unbuffed = V.GetAttributeBase(Id);
		S.Buffed = V.GetAttributeCurrent(Id);
		S.XpSpent = V.GetAttributeXpSpent(Id);
		// No tooltip on an attribute row (gvbz, 2026-11-27: the client has no description text for attributes).
		FillCosts(S, 0, Source);
		return S;
	}

	FPersonalUICharacterStat MakeVital(const FACEPlayerVitals& V, int32 Id, const TCHAR* Name, const FSource& Source)
	{
		FPersonalUICharacterStat S;
		S.Kind = EPersonalUIStatKind::Vital;
		S.Id = Id;
		S.Name = Name;
		S.IconDid = VitalIcon(Id);
		S.Unbuffed = V.GetVitalBase(Id);
		S.Buffed = Id == 1 ? V.MaxHealth : Id == 3 ? V.MaxStamina : V.MaxMana;
		S.Current = Id == 1 ? V.Health : Id == 3 ? V.Stamina : V.Mana;
		S.XpSpent = Id == 1 ? V.HealthXpSpent : Id == 3 ? V.StaminaXpSpent : V.ManaXpSpent;
		// No tooltip on a vital row (gvbz, 2026-11-27).
		FillCosts(S, 0, Source);
		return S;
	}
}

void Read(const FACEPlayerVitals& V, const FSource& Source, FPersonalUICharacterSnapshot& Out)
{
	Out = FPersonalUICharacterSnapshot();
	Out.bValid = V.bValid;
	Out.Name = Source.Name;
	Out.Gender = GenderName(V.Gender);
	Out.Heritage = HeritageName(V.HeritageGroup);
	Out.DisplayTitle = Source.DisplayTitle;
	for (const int32 Id : Source.TitleIds)
	{
		if (Id > 0)
		{
			Out.Titles.Add({Id, Source.TitleName ? Source.TitleName(Id) : TitleNameFromClient(Id)});
		}
	}
	Out.Titles.Sort([](const FPersonalUICharacterTitle& A, const FPersonalUICharacterTitle& B) { return A.Name < B.Name || (A.Name == B.Name && A.Id < B.Id); });
	// The display title (gvbz, 2026-11-27); retail's header shows the template name, used when there is no title.
	Out.Title = Out.DisplayTitle != 0 ? Out.DisplayTitleName() : V.TemplateName;
	Out.PkStatus = PkWords(V.PlayerKillerStatus);
	Out.Level = V.Level;
	Out.bHasLuminance = V.bHasLuminanceBalance || V.MaximumLuminance > 0;
	Out.Luminance = V.AvailableLuminance;
	Out.MaxLuminance = V.MaximumLuminance;
	Out.TotalXp = V.TotalExperience;
	Out.Unassigned = V.AvailableExperience;
	Out.SkillCredits = V.AvailableSkillCredits;
	if (Source.XpToLevel)
	{
		int64 Needed = 0;
		float Share = 0.f;
		Out.bLevelKnown = Source.XpToLevel(V.TotalExperience, V.Level, Needed, Share);
		Out.XpToNextLevel = Needed;
		Out.LevelShare = FMath::Clamp(Share, 0.f, 1.f);
		Out.bMaxLevel = Out.bLevelKnown && Needed <= 0;
		if (Out.bMaxLevel)
		{
			Out.LevelShare = 1.f;
		}
	}

	// Retail's order (the binder's attribute rows): Strength, Endurance, Coordination, Quickness, Focus, Self.
	Out.Attributes.Add(MakeAttribute(V, 1, TEXT("Strength"), Source));
	Out.Attributes.Add(MakeAttribute(V, 2, TEXT("Endurance"), Source));
	Out.Attributes.Add(MakeAttribute(V, 4, TEXT("Coordination"), Source));
	Out.Attributes.Add(MakeAttribute(V, 3, TEXT("Quickness"), Source));
	Out.Attributes.Add(MakeAttribute(V, 5, TEXT("Focus"), Source));
	Out.Attributes.Add(MakeAttribute(V, 6, TEXT("Self"), Source));
	Out.Vitals.Add(MakeVital(V, 1, TEXT("Health"), Source));
	Out.Vitals.Add(MakeVital(V, 3, TEXT("Stamina"), Source));
	Out.Vitals.Add(MakeVital(V, 5, TEXT("Mana"), Source));

	for (const FACESkillInfo& Sk : V.Skills)
	{
		// As the retail Skills page: Inactive skills are left out; an untrained skill that needs training is unusable.
		if (Sk.SkillId <= 0 || Sk.AdvancementClass < 1)
		{
			continue;
		}
		FPersonalUICharacterStat S;
		S.Kind = EPersonalUIStatKind::Skill;
		S.Id = Sk.SkillId;
		S.Name = Sk.Name;
		int32 Icon = 0;
		FString DatName;
		if (Source.SkillInfo && Source.SkillInfo(Sk.SkillId, DatName, Icon))
		{
			S.IconDid = Icon;
			if (S.Name.IsEmpty())
			{
				S.Name = DatName;
			}
		}
		if (Sk.AdvancementClass >= 3)
		{
			S.Group = EPersonalUISkillGroup::Specialized;
		}
		else if (Sk.AdvancementClass == 2)
		{
			S.Group = EPersonalUISkillGroup::Trained;
		}
		else
		{
			int32 MinLevel = 0;
			if (Source.MinLevel)
			{
				Source.MinLevel(Sk.SkillId, MinLevel);
			}
			S.Group = MinLevel <= 1 ? EPersonalUISkillGroup::Untrained : EPersonalUISkillGroup::Unusable;
		}
		S.Unbuffed = Sk.GetDisplayBase();
		S.Buffed = Sk.Current;
		S.XpSpent = Sk.XpSpent;
		// Every untrained skill can be trained with skill credits, also one not usable untrained (retail's rule; gvbz 2026-11-28).
		if ((S.Group == EPersonalUISkillGroup::Untrained || S.Group == EPersonalUISkillGroup::Unusable) && Source.TrainedCost)
		{
			Source.TrainedCost(Sk.SkillId, S.TrainCost);
		}
		S.Tip = Source.SkillTip ? Source.SkillTip(Sk.SkillId) : FString();
		FillCosts(S, Sk.AdvancementClass, Source);
		Out.Skills.Add(MoveTemp(S));
	}
	Out.Skills.Sort([](const FPersonalUICharacterStat& A, const FPersonalUICharacterStat& B)
	{
		return A.Group != B.Group ? uint8(A.Group) < uint8(B.Group) : A.Name < B.Name;
	});
	ReadInformation(V, Source, Out);
}

void ReadInformation(const FACEPlayerVitals& V, const FSource& Source, FPersonalUICharacterSnapshot& Out)
{
	using FRow = FPersonalUICharacterInfoRow;
	using FGroup = FPersonalUICharacterInfoGroup;
	const auto Int = [&V](int32 Property) { return V.StatQualityInts.FindRef(Property); };
	const auto Has = [&V](int32 Property) { return V.StatQualityInts.Contains(Property); };
	const auto Times = [](int32 N) { return FString::Printf(TEXT("%d %s"), N, N == 1 ? TEXT("Time") : TEXT("Times")); };
	Out.InfoLeft.Reset();
	Out.InfoRight.Reset();
	auto AddGroup = [](TArray<FGroup>& To, const TCHAR* Heading, TArray<FRow> Rows)
	{
		if (Rows.Num() > 0)
		{
			To.Add({Heading, MoveTemp(Rows)});
		}
	};

	// Character: born (PropertyInt 98), time played (125), deaths (43), enlightenment (390).
	{
		const FString Born = Has(98) ? BornText(Int(98)) : FString();
		AddGroup(Out.InfoLeft, TEXT("Character"), {
			{TEXT("Born"), Born.IsEmpty() ? Dash() : Born},
			{TEXT("Time Played"), Has(125) ? TimePlayed(FMath::Max(0, V.AgeSeconds)) : Dash()},
			{TEXT("Deaths"), Number(V.NumDeaths)},
			{TEXT("Enlightenment Tiers"), Number(Int(390))},
		});
	}
	// Resistances: retail computes them from the unbuffed Strength and Endurance.
	{
		static const TCHAR* Words[] = {TEXT("None"), TEXT("Poor"), TEXT("Mediocre"), TEXT("Hardy"), TEXT("Resilient"), TEXT("Indomitable")};
		const int32 Sum = V.Strength + V.Endurance, Regen = V.Strength + 2 * V.Endurance;
		const int32 R = Sum <= 200 ? 0 : Sum <= 260 ? 1 : Sum <= 320 ? 2 : Sum <= 380 ? 3 : Sum <= 440 ? 4 : 5;
		const int32 G = Regen <= 200 ? 0 : Regen <= 346 ? 1 : Regen <= 470 ? 2 : Regen <= 580 ? 3 : Regen <= 690 ? 4 : 5;
		AddGroup(Out.InfoLeft, TEXT("Resistances"), {
			{TEXT("Natural Resistances"), Words[R]},
			{TEXT("Drain Resistances"), Words[R]},
			{TEXT("Regeneration Bonus"), Words[G]},
		});
	}
	// Innate attributes: the unbuffed value less the raised points.
	AddGroup(Out.InfoLeft, TEXT("Innate Attributes"), {
		{TEXT("Strength"), Number(V.Strength - V.StrengthRanks)},
		{TEXT("Endurance"), Number(V.Endurance - V.EnduranceRanks)},
		{TEXT("Coordination"), Number(V.Coordination - V.CoordinationRanks)},
		{TEXT("Quickness"), Number(V.Quickness - V.QuicknessRanks)},
		{TEXT("Focus"), Number(V.Focus - V.FocusRanks)},
		{TEXT("Self"), Number(V.Self - V.SelfRanks)},
	});
	// Masteries (354 melee, 355 ranged, 362 summoning): only those set, as retail.
	{
		static const TCHAR* Masteries[] = {TEXT("Unknown"), TEXT("Unarmed Weapons"), TEXT("Swords"), TEXT("Axes"), TEXT("Maces"), TEXT("Spears"), TEXT("Daggers"),
			TEXT("Staves"), TEXT("Bows"), TEXT("Crossbows"), TEXT("Thrown Weapons"), TEXT("Two Handed Weapons"), TEXT("Magical Spells")};
		TArray<FRow> Rows;
		for (const int32 P : {354, 355})
		{
			if (const int32 M = Int(P); M > 0)
			{
				Rows.Add({P == 354 ? TEXT("Melee") : TEXT("Ranged"), Masteries[M < int32(UE_ARRAY_COUNT(Masteries)) ? M : 0]});
			}
		}
		if (const int32 M = Int(362); M > 0)
		{
			Rows.Add({TEXT("Summoning"), M == 1 ? TEXT("Primalist") : M == 2 ? TEXT("Necromancer") : M == 3 ? TEXT("Naturalist") : TEXT("Unknown")});
		}
		AddGroup(Out.InfoLeft, TEXT("Masteries"), MoveTemp(Rows));
	}
	AddGroup(Out.InfoLeft, TEXT("Ranks"), {
		{TEXT("Chess Rank"), Number(V.ChessRank)},
		{TEXT("Fishing Skill"), Number(V.FishingSkill)},
	});
	// Burden: retail's capacity ((150 + 30 per Seventh Mule augmentation, at most 150) x buffed Strength) against the burden.
	{
		TArray<FRow> Rows;
		FString Status = Dash();
		if (Source.bBurdenKnown)
		{
			const int32 Capacity = FMath::Max(1, (150 + FMath::Clamp(30 * V.CarryingCapacityAugs, 0, 150)) * V.GetBuffedStrength());
			Status = Source.Burden <= Capacity ? FString(TEXT("Not Overburdened")) : FString::Printf(TEXT("Overburdened by %s"), *Number(Source.Burden - Capacity));
		}
		Rows.Add({TEXT("Status"), Status});
		if (V.CarryingCapacityAugs > 0)
		{
			Rows.Add({TEXT("Might of the Seventh Mule"), Times(V.CarryingCapacityAugs)});
			Rows.Add({TEXT("Carrying Capacity"), FString::Printf(TEXT("+%d%%"), 20 * V.CarryingCapacityAugs)});
		}
		AddGroup(Out.InfoLeft, TEXT("Burden"), MoveTemp(Rows));
	}

	// Luminance augmentations: the properties retail reads, each with its count (the first five of 333 to 336 are the base aura,
	// the rest the Seer's).
	{
		struct FLum { int32 Property; const TCHAR* Base; const TCHAR* BaseEffect; const TCHAR* Spec; const TCHAR* SpecEffect; int32 Multiplier; };
		static const FLum Lum[] = {
			{333, TEXT("Aura of Valor"), TEXT("Damage Rating"), TEXT("Aura of Destruction"), TEXT("Seer Damage Rating"), 1},
			{334, TEXT("Aura of Protection"), TEXT("Damage Reduction"), TEXT("Aura of Invulnerability"), TEXT("Seer Damage Reduction"), 1},
			{335, TEXT("Aura of Glory"), TEXT("Critical Damage Rating"), TEXT("Aura of Retribution"), TEXT("Seer Critical Damage Rating"), 1},
			{336, TEXT("Aura of Temperance"), TEXT("Critical Reduction"), TEXT("Aura of Hardening"), TEXT("Seer Critical Reduction"), 1},
			{338, TEXT("Aura of Aetheric Vision"), TEXT("Aetheria Surge Rating"), nullptr, nullptr, 1},
			{339, TEXT("Aura of Mana Flow"), TEXT("Item Mana Use Rating"), nullptr, nullptr, 5},
			{340, TEXT("Aura of Mana Infusion"), TEXT("Mana Stone Rating"), nullptr, nullptr, 5},
			{342, TEXT("Aura of Purity"), TEXT("Healing Rating"), nullptr, nullptr, 1},
			{343, TEXT("Aura of the Craftsman"), TEXT("Tinkering Skills"), nullptr, nullptr, 1},
			{344, nullptr, nullptr, TEXT("Aura of the Specialist"), TEXT("Seer Specialized Skills"), 2},
			{365, TEXT("Aura of the World"), TEXT("All Base Skills"), nullptr, nullptr, 1},
		};
		TArray<FRow> Rows;
		for (const FLum& L : Lum)
		{
			const int32 Count = Int(L.Property);
			if (Count <= 0)
			{
				continue;
			}
			if (L.Base)
			{
				const int32 N = (L.Spec ? FMath::Min(Count, 5) : Count) * L.Multiplier;
				Rows.Add({L.Base, FString::Printf(TEXT("%s +%d"), L.BaseEffect, N)});
			}
			if (L.Spec && (!L.Base || Count > 5))
			{
				const int32 N = (L.Base ? Count - 5 : Count) * L.Multiplier;
				Rows.Add({L.Spec, FString::Printf(TEXT("%s +%d"), L.SpecEffect, N)});
			}
		}
		AddGroup(Out.InfoRight, TEXT("Luminance Augmentations"), MoveTemp(Rows));
	}
	// Augmentations, in retail's order (Nether Resistance has no retail text, so retail shows none); the skills specialized by
	// an essence in their own group (the card's). Names from retail's texts (string table 0x23000001).
	{
		enum class EForm : uint8 { Times, Once, Percent5, NoFoci, Effect };
		struct FAug { int32 Property; const TCHAR* Label; EForm Form; const TCHAR* Effect; };
		static const FAug Augs[] = {
			{218, TEXT("Innate Strength"), EForm::Times, nullptr},
			{219, TEXT("Innate Endurance"), EForm::Times, nullptr},
			{220, TEXT("Innate Coordination"), EForm::Times, nullptr},
			{221, TEXT("Innate Quickness"), EForm::Times, nullptr},
			{222, TEXT("Innate Focus"), EForm::Times, nullptr},
			{223, TEXT("Innate Self"), EForm::Times, nullptr},
			{240, TEXT("Slashing Resistance"), EForm::Times, nullptr},
			{241, TEXT("Piercing Resistance"), EForm::Times, nullptr},
			{242, TEXT("Bludgeoning Resistance"), EForm::Times, nullptr},
			{243, TEXT("Acid Resistance"), EForm::Times, nullptr},
			{244, TEXT("Fire Resistance"), EForm::Times, nullptr},
			{245, TEXT("Cold Resistance"), EForm::Times, nullptr},
			{246, TEXT("Electric Resistance"), EForm::Times, nullptr},
			{229, TEXT("Pack Carrying Capacity"), EForm::Once, nullptr},
			{230, TEXT("Burden Bearing"), EForm::Times, nullptr},
			{231, TEXT("Fewer Items Dropped on Death"), EForm::Times, nullptr},
			{232, TEXT("Spells Kept Through Death"), EForm::Once, nullptr},
			{233, TEXT("Critical Hit Protection"), EForm::Once, nullptr},
			{234, TEXT("Experience From Kills"), EForm::Percent5, nullptr},
			{235, TEXT("Salvage"), EForm::Times, nullptr},
			{236, TEXT("Imbue Chance"), EForm::Percent5, nullptr},
			{237, TEXT("Regeneration Rate"), EForm::Times, nullptr},
			{238, TEXT("Spell Duration"), EForm::Times, nullptr},
			{294, TEXT("Infused Creature Magic"), EForm::NoFoci, nullptr},
			{295, TEXT("Infused Item Magic"), EForm::NoFoci, nullptr},
			{296, TEXT("Infused Life Magic"), EForm::NoFoci, nullptr},
			{297, TEXT("Infused War Magic"), EForm::NoFoci, nullptr},
			{328, TEXT("Infused Void Magic"), EForm::NoFoci, nullptr},
			{300, TEXT("Master of the Steel Circle"), EForm::Effect, TEXT("Melee Skills +10")},
			{301, TEXT("Master of the Focused Eye"), EForm::Effect, TEXT("Missile Skills +10")},
			{302, TEXT("Master of the Five Fold Path"), EForm::Effect, TEXT("Magic Skills +10")},
			{309, TEXT("Frenzy of the Slayer"), EForm::Effect, TEXT("Damage Rating +3")},
			{310, TEXT("Iron Skin of the Invincible"), EForm::Effect, TEXT("Damage Resistance +3")},
			{298, TEXT("Eye of the Remorseless"), EForm::Effect, TEXT("Critical Chance +1%")},
			{299, TEXT("Hand of the Remorseless"), EForm::Effect, TEXT("Critical Damage Rating +3")},
			{326, TEXT("Jack of All Trades"), EForm::Effect, TEXT("All Skills +5")},
		};
		TArray<FRow> Rows;
		for (const FAug& A : Augs)
		{
			const int32 Count = Int(A.Property);
			if (Count <= 0)
			{
				continue;
			}
			FString Value;
			switch (A.Form)
			{
			case EForm::Times: Value = Times(Count); break;
			case EForm::Once: Value = TEXT("Augmented"); break;
			case EForm::Percent5: Value = FString::Printf(TEXT("+%d%%"), 5 * Count); break;
			case EForm::NoFoci: Value = TEXT("No Foci Needed"); break;
			default: Value = A.Effect; break;
			}
			Rows.Add({A.Label, Value});
		}
		AddGroup(Out.InfoRight, TEXT("Augmentations"), MoveTemp(Rows));

		struct FEssence { int32 Property; const TCHAR* Skill; const TCHAR* Essence; };
		static const FEssence Essences[] = {
			{224, TEXT("Salvaging"), TEXT("Ciandra's Essence")},
			{225, TEXT("Item Tinkering"), TEXT("Yoshi's Essence")},
			{226, TEXT("Armor Tinkering"), TEXT("Jibril's Essence")},
			{227, TEXT("Magic Item Tinkering"), TEXT("Celdiseth's Essence")},
			{228, TEXT("Weapon Tinkering"), TEXT("Koga's Essence")},
			{293, TEXT("Gearcraft"), TEXT("Tristra's Essence")},
		};
		TArray<FRow> Spec;
		for (const FEssence& E : Essences)
		{
			if (Int(E.Property) > 0)
			{
				Spec.Add({E.Skill, E.Essence});
			}
		}
		AddGroup(Out.InfoRight, TEXT("Skills Specialized by Essence"), MoveTemp(Spec));
	}
}
}
