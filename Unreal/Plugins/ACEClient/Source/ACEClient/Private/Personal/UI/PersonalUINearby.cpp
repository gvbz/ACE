// New interface: the Nearby tab's rules and state (PersonalUINearby.h).
#include "Personal/UI/PersonalUINearby.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalFarPick.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIWorld.h"

namespace PersonalUINearbyData
{
	using namespace PersonalUINearby;

	/** Oracle of Dereth's word lists (NearbyItem): a name holding one of these, without case. */
	const TCHAR* const InteractionWords[] = {TEXT("lever"), TEXT("switch"), TEXT("button"), TEXT("pedestal"), TEXT("altar")};
	const TCHAR* const InterestWords[] = {TEXT("key"), TEXT("gate"), TEXT("door"), TEXT("cache"), TEXT("crystal"), TEXT("orb"), TEXT("idol"), TEXT("fragment")};
	/** The sign icons Oracle of Dereth tests (Decal's 4819 and 9046, without the 0x06 file prefix). */
	constexpr int32 SignIcons[] = {0x12D3, 0x2356};

	struct FSeen
	{
		FString Name;
		EKind Kind = EKind::Other;
		/** Seconds; a very low number when it was there at the window's first build (not known when it came). */
		double First = 0.0;
		int32 Missed = 0;
	};

	struct FHub
	{
		TArray<FObject> Objects;
		TMap<int32, FSeen> Seen;
		bool bFresh = true;
		double NextBuild = 0.0;
		int32 Builds = 0;
		double LastSeconds = 0.0;
		TOptional<TArray<FObject>> TestObjects;
		TOptional<double> TestNow;
	};

	FHub& Hub()
	{
		static FHub H;
		return H;
	}

	double Now()
	{
		return Hub().TestNow.IsSet() ? Hub().TestNow.GetValue() : FPlatformTime::Seconds();
	}

	constexpr double Unknown = -1.0e12;

	/** Same area as the Find Target set's (the host's rule): the same landblock, or both outdoors. */
	bool SameArea(const FACEPosition& A, const FACEPosition& B)
	{
		return A.IsValid() && B.IsValid() && ((uint32(A.CellId) >> 16 == uint32(B.CellId) >> 16) || ((A.CellId & 0xFFFF) < 0x100 && (B.CellId & 0xFFFF) < 0x100));
	}

	bool HasWord(const FString& Name, TArrayView<const TCHAR* const> Words)
	{
		for (const TCHAR* W : Words)
		{
			if (Name.Contains(W, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	/** The Default order's kind rank: players and fellows, monsters, NPCs, vendors, portals, lifestones, corpses, signs, the rest. */
	int32 Rank(EKind Kind)
	{
		switch (Kind)
		{
		case EKind::Player:
		case EKind::Fellow: return 0;
		case EKind::Monster: return 1;
		case EKind::Npc: return 2;
		case EKind::Vendor: return 3;
		case EKind::Portal: return 4;
		case EKind::Lifestone: return 5;
		case EKind::Corpse: return 6;
		case EKind::Sign: return 7;
		default: return 8;
		}
	}

	TArray<FObject> Collect()
	{
		FHub& H = Hub();
		const int32 Range = PersonalUIFindTarget::Options().RangeMeters;
		TArray<FObject> Out;
		if (H.TestObjects.IsSet())
		{
			for (const FObject& O : H.TestObjects.GetValue())
			{
				if (O.Meters <= double(Range) && !O.Name.IsEmpty())
				{
					Out.Add(O);
				}
			}
		}
		else
		{
			UACEClientSubsystem* Client = PersonalUITargetBar::Client();
			const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
			const FACEPosition Player = PersonalUIWorld::Player();
			if (!Session.IsValid() || !Player.IsValid())
			{
				return Out;
			}
			const int32 Self = Client->GetPlayerGuid();
			TSet<int32> Fellows;
			for (const FACEFellowshipMember& M : Client->GetFellowship().Members)
			{
				Fellows.Add(M.Guid);
			}
			const FVector From = Player.ToUnrealLocation();
			const double MaxSq = FMath::Square(double(Range) * 100.0);
			for (const TPair<int32, FACEWorldObject>& Pair : Session->GetWorldObjects())
			{
				const FACEWorldObject& O = Pair.Value;
				if (O.Guid == Self || O.Name.TrimStartAndEnd().IsEmpty() || !O.IsSelectableWorldObject() || !SameArea(Player, O.Position))
				{
					continue;
				}
				const double DistSq = FVector::DistSquared(From, O.Position.ToUnrealLocation());
				if (DistSq > MaxSq)
				{
					continue;
				}
				FObject N;
				N.Guid = O.Guid;
				N.Name = O.Name.Left(PersonalUIFindTarget::MaxNameChars);
				N.Kind = KindOf(O, Fellows);
				N.Meters = FMath::Sqrt(DistSq) / 100.0;
				N.Position = O.Position;
				N.IconId = O.IconId;
				N.OverlayId = O.IconOverlayId;
				N.UnderlayId = O.IconUnderlayId;
				N.UiEffects = O.UiEffects;
				N.ItemType = O.ItemType;
				N.bPet = O.PetOwnerId != 0;
				Out.Add(MoveTemp(N));
			}
		}
		if (Out.Num() > Cap)
		{
			Out.Sort([](const FObject& A, const FObject& B) { return A.Meters != B.Meters ? A.Meters < B.Meters : A.Guid < B.Guid; });
			Out.SetNum(Cap);
		}
		return Out;
	}
}

namespace PersonalUINearby
{
using namespace PersonalUINearbyData;

const TCHAR* KindName(EKind Kind)
{
	static const TCHAR* const Names[] = {TEXT("player"), TEXT("fellow"), TEXT("monster"), TEXT("NPC"), TEXT("vendor"), TEXT("portal"), TEXT("lifestone"),
		TEXT("corpse"), TEXT("sign"), TEXT("door"), TEXT("other")};
	return Names[FMath::Clamp(int32(Kind), 0, int32(EKind::Other))];
}

const TCHAR* SortName(ESort Sort)
{
	static const TCHAR* const Names[NumSorts] = {TEXT("Sort by Default"), TEXT("Sort by Distance"), TEXT("Sort by Name"), TEXT("Sort by Relevance")};
	return Names[FMath::Clamp(int32(Sort), 0, NumSorts - 1)];
}

int32 BoxOf(EKind Kind)
{
	return Kind == EKind::Player || Kind == EKind::Fellow ? 0 : Kind == EKind::Monster ? 1 : 2;
}

EKind KindOf(const FACEWorldObject& O, const TSet<int32>& Fellows)
{
	if (O.bIsPlayer)
	{
		return Fellows.Contains(O.Guid) ? EKind::Fellow : EKind::Player;
	}
	if (O.IsCorpse())
	{
		return EKind::Corpse;
	}
	if ((O.ItemType & ACEItemType::Portal) != 0 || (O.ObjectDescriptionFlags & ACEObjectDescFlag::Portal) != 0)
	{
		return EKind::Portal;
	}
	if (O.IsLifeStone())
	{
		return EKind::Lifestone;
	}
	if (O.IsVendor())
	{
		return EKind::Vendor;
	}
	if ((O.ItemType & ACEItemType::Creature) != 0 || O.IsGiveOrCreatureTarget())
	{
		return O.IsAttackable() ? EKind::Monster : EKind::Npc;
	}
	if (O.IsDoor())
	{
		return EKind::Door;
	}
	for (const int32 Icon : SignIcons)
	{
		if ((O.IconId & 0xFFFFFF) == Icon)
		{
			return EKind::Sign;
		}
	}
	return EKind::Other;
}

FString GroupKey(const FObject& O)
{
	switch (O.Kind)
	{
	case EKind::Player: return TEXT("Players");
	case EKind::Fellow: return TEXT("Fellow: ") + O.Name;
	case EKind::Portal: return TEXT("Portals");
	case EKind::Npc: return TEXT("NPCs");
	case EKind::Vendor: return TEXT("Vendors");
	case EKind::Corpse: return TEXT("Corpses");
	case EKind::Lifestone: return TEXT("Lifestones");
	case EKind::Sign: return TEXT("Signs");
	default: return O.Name;
	}
}

double Relevance(const FObject& O, bool bUnique, double Age)
{
	const bool bPlayer = O.Kind == EKind::Player || O.Kind == EKind::Fellow;
	const bool bMonster = O.Kind == EKind::Monster;
	const bool bCorpse = O.Kind == EKind::Corpse;
	double S = 0.0;
	// Newly seen.
	S += Age <= 5.0 ? 1000.0 : Age <= 15.0 ? 600.0 : Age <= 30.0 ? 250.0 : 0.0;
	// A name no other object has.
	if (bUnique && !bPlayer)
	{
		S += bMonster ? 350.0 : 500.0;
	}
	// The kind.
	if (bPlayer)
	{
		S -= 200.0;
	}
	else if (O.Name == TEXT("Exploration Marker"))
	{
		S += 450.0;
	}
	else if (O.Kind == EKind::Npc || O.Kind == EKind::Vendor)
	{
		S += 180.0;
	}
	else if (O.Kind == EKind::Portal)
	{
		S += 120.0;
	}
	else if (bCorpse)
	{
		S -= bUnique ? 300.0 : 600.0;
	}
	else
	{
		S += 300.0;
	}
	// Words of things to use, and long known things, for what is not a player, monster or corpse.
	if (!bPlayer && !bMonster && !bCorpse)
	{
		S += HasWord(O.Name, InteractionWords) ? 900.0 : 0.0;
		S += HasWord(O.Name, InterestWords) ? 650.0 : 0.0;
		if (Age > 60.0)
		{
			S -= FMath::Min(500.0, (Age - 60.0) * 2.0);
		}
	}
	// Someone's creature.
	if (O.Name.Contains(TEXT("'s Legendary"), ESearchCase::IgnoreCase) || O.bPet)
	{
		S -= 2500.0;
	}
	// Nearer is higher.
	return S + 400.0 / (1.0 + FMath::Max(0.0, O.Meters) / 20.0);
}

void SortObjects(TArray<FObject>& Objects, ESort Sort, const TMap<int32, double>& Ages)
{
	const auto ByName = [](const FObject& A, const FObject& B) { return A.Name.Compare(B.Name, ESearchCase::IgnoreCase); };
	switch (Sort)
	{
	case ESort::Default:
		Objects.Sort([&](const FObject& A, const FObject& B)
		{
			const int32 RA = Rank(A.Kind), RB = Rank(B.Kind);
			if (RA != RB) return RA < RB;
			if (A.Meters != B.Meters) return A.Meters < B.Meters;
			const int32 N = ByName(A, B);
			return N != 0 ? N < 0 : A.Guid < B.Guid;
		});
		break;
	case ESort::Distance:
		Objects.Sort([&](const FObject& A, const FObject& B)
		{
			if (A.Meters != B.Meters) return A.Meters < B.Meters;
			const int32 N = ByName(A, B);
			return N != 0 ? N < 0 : A.Guid < B.Guid;
		});
		break;
	case ESort::Name:
		Objects.Sort([&](const FObject& A, const FObject& B)
		{
			const int32 N = ByName(A, B);
			if (N != 0) return N < 0;
			return A.Meters != B.Meters ? A.Meters < B.Meters : A.Guid < B.Guid;
		});
		break;
	default:
	{
		TMap<FString, int32> Names;
		for (const FObject& O : Objects)
		{
			++Names.FindOrAdd(O.Name.ToLower());
		}
		TMap<int32, double> Scores;
		for (const FObject& O : Objects)
		{
			const double* Age = Ages.Find(O.Guid);
			Scores.Add(O.Guid, Relevance(O, Names[O.Name.ToLower()] == 1, Age ? *Age : TNumericLimits<double>::Max()));
		}
		Objects.Sort([&](const FObject& A, const FObject& B)
		{
			const double SA = Scores[A.Guid], SB = Scores[B.Guid];
			if (SA != SB) return SA > SB;
			if (A.Meters != B.Meters) return A.Meters < B.Meters;
			const int32 N = ByName(A, B);
			return N != 0 ? N < 0 : A.Guid < B.Guid;
		});
		break;
	}
	}
}

TArray<FRow> Rows(const TArray<FObject>& Sorted, const FFilter& Filter, const TSet<FString>& Open)
{
	const FString Needle = Filter.Name.TrimStartAndEnd();
	TArray<const FObject*> Shown;
	for (const FObject& O : Sorted)
	{
		if (Filter.bShow[BoxOf(O.Kind)] && (Needle.IsEmpty() || O.Name.Contains(Needle, ESearchCase::IgnoreCase)))
		{
			Shown.Add(&O);
		}
	}
	const auto ObjectRow = [](const FObject& O, bool bMember)
	{
		FRow R;
		R.bMember = bMember;
		R.Key = GroupKey(O).ToLower();
		R.Text = O.Kind == EKind::Fellow ? GroupKey(O) : O.Name;
		R.Guid = O.Guid;
		R.Meters = O.Meters;
		return R;
	};
	TArray<FRow> Out;
	if (Filter.bExpandAll)
	{
		for (const FObject* O : Shown)
		{
			Out.Add(ObjectRow(*O, false));
		}
		return Out;
	}
	TArray<FString> Order;
	TMap<FString, TArray<const FObject*>> Groups;
	for (const FObject* O : Shown)
	{
		const FString Key = GroupKey(*O).ToLower();
		TArray<const FObject*>* G = Groups.Find(Key);
		if (!G)
		{
			Order.Add(Key);
			G = &Groups.Add(Key);
		}
		G->Add(O);
	}
	for (const FString& Key : Order)
	{
		const TArray<const FObject*>& G = Groups[Key];
		if (G.Num() == 1)
		{
			Out.Add(ObjectRow(*G[0], false));
			continue;
		}
		const FObject* Nearest = G[0];
		for (const FObject* O : G)
		{
			if (O->Meters < Nearest->Meters)
			{
				Nearest = O;
			}
		}
		FRow R;
		R.bGroup = true;
		R.Key = Key;
		R.Count = G.Num();
		R.Text = FString::Printf(TEXT("%s (%d)"), *GroupKey(*G[0]), G.Num());
		R.Guid = Nearest->Guid;
		R.Meters = Nearest->Meters;
		R.bOpen = Open.Contains(Key);
		Out.Add(R);
		if (R.bOpen)
		{
			for (const FObject* O : G)
			{
				Out.Add(ObjectRow(*O, true));
			}
		}
	}
	return Out;
}

// --- The hub ------------------------------------------------------------------------------------------------------------------------------

bool Due()
{
	return Now() >= Hub().NextBuild;
}

void Resort()
{
	FHub& H = Hub();
	TMap<int32, double> Ages;
	for (const FObject& O : H.Objects)
	{
		Ages.Add(O.Guid, AgeOf(O.Guid));
	}
	SortObjects(H.Objects, ESort(FMath::Clamp(PersonalUIFindTarget::Options().NearbySort, 0, NumSorts - 1)), Ages);
}

void Build(const TCHAR* Why)
{
	FHub& H = Hub();
	const double Start = FPlatformTime::Seconds();
	const double T = Now();
	H.NextBuild = T + BuildSeconds;
	++H.Builds;
	H.Objects = Collect();
	// First-seen times: an object new since the last build is seen now; at the window's first build it was there before (not known when).
	TSet<int32> Here;
	for (const FObject& O : H.Objects)
	{
		Here.Add(O.Guid);
		FSeen* S = H.Seen.Find(O.Guid);
		if (!S || S->Name != O.Name || S->Kind != O.Kind)
		{
			H.Seen.Add(O.Guid, {O.Name, O.Kind, H.bFresh ? Unknown : T, 0});
		}
		else
		{
			S->Missed = 0;
		}
	}
	for (auto It = H.Seen.CreateIterator(); It; ++It)
	{
		if (!Here.Contains(It->Key) && ++It->Value.Missed >= MissedBuilds)
		{
			It.RemoveCurrent();
		}
	}
	H.bFresh = false;
	Resort();
	H.LastSeconds = FPlatformTime::Seconds() - Start;
	(void)Why;
}

const TArray<FObject>& Objects()
{
	return Hub().Objects;
}

const FObject* Find(int32 Guid)
{
	return Hub().Objects.FindByPredicate([Guid](const FObject& O) { return O.Guid == Guid; });
}

double AgeOf(int32 Guid)
{
	const FSeen* S = Hub().Seen.Find(Guid);
	return !S || S->First == Unknown ? TNumericLimits<double>::Max() : Now() - S->First;
}

void Forget()
{
	FHub& H = Hub();
	H.Objects.Reset();
	H.Seen.Reset();
	H.bFresh = true;
	H.NextBuild = 0.0;
}

int32 BuildCount()
{
	return Hub().Builds;
}

double LastBuildSeconds()
{
	return Hub().LastSeconds;
}

void SelectAndSetDestination(int32 Guid, const TCHAR* Why)
{
	const FObject* O = Find(Guid);
	if (!O)
	{
		return;
	}
	const FString Name = O->Name;
	FACEPosition At = O->Position;
	if (!Hub().TestObjects.IsSet())
	{
		// Where the object is now (the destination does not follow it).
		UACEClientSubsystem* Client = PersonalUITargetBar::Client();
		const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
		if (const FACEWorldObject* W = Session.IsValid() ? Session->GetWorldObjects().Find(Guid) : nullptr)
		{
			At = W->Position;
		}
	}
	PersonalUIFindTarget::SelectInWorld(Guid, Why);
	PersonalFarPick::Pick(Guid);
	if (At.IsValid())
	{
		PersonalUIMapDestination::Set(ACEWaypoint::Coordinates(At), Name, PersonalUIMapDestination::DungeonOf(At), TEXT("Find Target"));
	}
}

void SetObjectsForTests(TOptional<TArray<FObject>> InObjects)
{
	Hub().TestObjects = MoveTemp(InObjects);
}

void SetNowForTests(TOptional<double> InNow)
{
	Hub().TestNow = InNow;
}

void ResetForTests()
{
	const int32 Builds = Hub().Builds;
	Hub() = FHub();
	Hub().Builds = Builds;
}
}
