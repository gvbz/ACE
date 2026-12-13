// New interface, Global Inventory: the Cantrips and Luminance pages (PersonalUICharacterSummary.h).
#include "Personal/UI/PersonalUICharacterSummary.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "Engine/GameInstance.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIGlobalInventoryData.h"
#include "Personal/UI/PersonalUIGlobalInventoryRules.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "HAL/IConsoleManager.h"

namespace PersonalUICharacterSummaryData
{
	using namespace PersonalUICharacterSummary;
	namespace Data = PersonalUIGlobalInventoryData;

	struct FTestInputs
	{
		TOptional<FCantripsInput> Cantrips;
		TOptional<TMap<int32, int32>> Luminance;
	};
	FTestInputs& Tests()
	{
		static FTestInputs T;
		return T;
	}

	FLinearColor Green() { return FLinearColor::FromSRGBColor(FColor(121, 210, 121)); }
	FLinearColor Yellow() { return FLinearColor::FromSRGBColor(FColor(226, 196, 86)); }

	/** The plugin's WARD (main.lua 2042): the first group of its priorities, the wards and Armor. */
	bool IsWard(const FString& N)
	{
		for (const TCHAR* W : {TEXT("Bludgeoning Ward"), TEXT("Piercing Ward"), TEXT("Slashing Ward"), TEXT("Acid Ward"), TEXT("Flame Ward"), TEXT("Frost Ward"), TEXT("Storm Ward"), TEXT("Armor")})
		{
			if (N == W) return true;
		}
		return false;
	}

	/** A row's icon: its highest spell (the plugin's CANTRIP_ICON, made from the client's spell table). */
	int32 IconSpellOf(const Data::FCantripRow& C)
	{
		for (int32 T = 4; T >= 0; --T)
		{
			if (C.Spells[T] > 0) return C.Spells[T];
		}
		return 0;
	}

	/** The spells of an item-level set at a level (set_spells, main.lua 2116). */
	const TArray<int32>* SetSpells(int32 Set, int32 Level)
	{
		const TArray<Data::FLevelSpells>* L = Data::LevelSets().Find(Set);
		if (!L || L->Num() == 0) return nullptr;
		const TArray<int32>* Out = &(*L)[0].Spells;
		for (const Data::FLevelSpells& T : *L)
		{
			if (T.Level <= Level) Out = &T.Spells;
		}
		return Out;
	}

	/** The level an item-level set shows on this character: the last step whose spells are all active (M.tick, main.lua 3088). */
	int32 SetLevel(int32 Set, const TSet<int32>& Active)
	{
		const TArray<Data::FLevelSpells>* L = Data::LevelSets().Find(Set);
		if (!L || L->Num() == 0) return 0;
		int32 Lv = (*L)[0].Level;
		for (const Data::FLevelSpells& T : *L)
		{
			bool bAll = true;
			for (const int32 Sid : T.Spells) if (!Active.Contains(Sid)) { bAll = false; break; }
			if (bAll) Lv = T.Level;
		}
		return Lv;
	}

	/** An item's spells (item_spells, main.lua 2125): its own, then its set's (aetheria with ratings without the set's rating spells). */
	TArray<TPair<int32, FString>> ItemSpells(const FWorn& W, const TSet<int32>& Active, const TFunction<FString(int32)>& SpellName)
	{
		TArray<TPair<int32, FString>> List;
		TSet<int32> Seen;
		for (int32 X = 0; X < W.Spells.Num(); ++X)
		{
			bool bAlready = false;
			Seen.Add(W.Spells[X], &bAlready);
			if (!bAlready) List.Add({W.Spells[X], W.SpellNames.IsValidIndex(X) ? W.SpellNames[X] : FString()});
		}
		const int32 Set = W.Ints.FindRef(265);
		bool bRated = false;
		if (Set >= 35 && Set <= 39)
		{
			for (const uint32 K : {370u, 371u, 374u, 375u, 376u, 379u}) if (W.Ints.Contains(K)) bRated = true;
		}
		if (const TArray<int32>* SS = SetSpells(Set, SetLevel(Set, Active)))
		{
			for (const int32 Sid : *SS)
			{
				if (!Seen.Contains(Sid) && !(bRated && Data::RatingSpells().Contains(Sid)))
				{
					Seen.Add(Sid);
					List.Add({Sid, SpellName ? SpellName(Sid) : FString()});
				}
			}
		}
		return List;
	}

	const TCHAR* const Headings[] = {TEXT("Attributes"), TEXT("Armor and Wards"), TEXT("Specialized Skills"), TEXT("Trained Skills"), TEXT("Essence and Vitality"),
		TEXT("Sets"), TEXT("Other Bonuses")};

	// --- Luminance (Oracle of Dereth's Character > Luminance; the texts of the mock-up) ---
	const FAura Nalicana[] = {
		{TEXT("Aetheric Vision"), TEXT("Increase chance of aetheria surge"), 338, false, 5},
		{TEXT("Glory"), TEXT("Increase critical damage rating"), 335, false, 5},
		{TEXT("Temperance"), TEXT("Increase critical damage reduction rating"), 336, false, 5},
		{TEXT("Protection"), TEXT("Increase damage reduction rating"), 334, false, 5},
		{TEXT("Valor"), TEXT("Increase damage rating"), 333, false, 5},
		{TEXT("Purity"), TEXT("Increase healing rating"), 342, false, 5},
		{TEXT("Mana Infusion"), TEXT("Increase the mana provided by mana stones"), 340, false, 5},
		{TEXT("Mana Flow"), TEXT("Reduce the mana consumption of items"), 339, false, 5},
		{TEXT("Craftsman"), TEXT("Increase crafting and tinkering skills level"), 343, false, 5},
		{TEXT("World"), TEXT("Increase all skills by 1"), 365, false, 10}};
	const FAura Specialization = {TEXT("Specialization"), TEXT("Increase all specialized skills by 2"), 344, false, 5};
	/** Each seer's own aura: the levels of 333 to 336 above Nalicana's 5. */
	const FAura SeerAuras[4] = {
		{TEXT("Destruction"), TEXT("Increase damage rating"), 333, true, 5},
		{TEXT("Invulnerability"), TEXT("Increase damage reduction rating"), 334, true, 5},
		{TEXT("Retribution"), TEXT("Increase critical damage rating"), 335, true, 5},
		{TEXT("Hardening"), TEXT("Increase critical damage reduction rating"), 336, true, 5}};

	int32 CountOf(const FAura& A, const TMap<int32, int32>& Ints)
	{
		const int32 V = FMath::Max(0, Ints.FindRef(A.Property));
		return FMath::Clamp(A.bAboveFive ? V - 5 : (A.Property >= 333 && A.Property <= 336 ? FMath::Min(V, 5) : V), 0, A.Cap);
	}

	UACEClientSubsystem* Client()
	{
		return PersonalUITargetBar::Client();
	}

	FString ClientSpellName(int32 Id)
	{
		UACEClientSubsystem* C = Client();
		UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
		FString Name;
		uint32 Icon = 0;
		return Dat && Dat->TryGetSpellInfo(uint32(Id), Name, Icon) && !Name.IsEmpty() ? Name : FString::Printf(TEXT("Spell %d"), Id);
	}

	/** The client's inputs: worn items (from the store, or the session's appraisals with Enable Global Inventory off), enchantments, skills. */
	FCantripsInput CantripsNow()
	{
		if (Tests().Cantrips.IsSet())
		{
			return Tests().Cantrips.GetValue();
		}
		FCantripsInput In;
		In.SpellName = [](int32 Id) { return ClientSpellName(Id); };
		// Cantrips fix (2026-12-09): the skills' training read from the client now. The snapshot is read only while a page of
		// Attributes to Information is open, so with Cantrips the first Character page of a session no skill counted as trained.
		PersonalUICharacter::ReadNow();
		const FPersonalUICharacterSnapshot& Snap = PersonalUICharacter::Current();
		TMap<int32, int32> Training;
		for (const FPersonalUICharacterStat& S : Snap.Skills)
		{
			Training.Add(S.Id, S.Group == EPersonalUISkillGroup::Specialized ? 3 : S.Group == EPersonalUISkillGroup::Trained ? 2 : 1);
		}
		In.Training = [Training](int32 Id) { return Training.FindRef(Id); };
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (!Session)
		{
			return In;
		}
		TArray<FACEActiveEnchantment> Ench;
		Session->GetActiveEnchantments(Ench);
		for (const FACEActiveEnchantment& E : Ench) In.Active.Add(E.SpellId);
		const PersonalUIItemDb::FCharacter* Store = PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::GlobalInventory) ? PersonalUIItemDb::Current() : nullptr;
		if (Store)
		{
			for (const PersonalUIItemDb::FItem& It : Store->Items)
			{
				if (It.Place != PersonalUIItemDb::EPlace::Worn) continue;
				FWorn W;
				W.Name = It.Name;
				if (It.Details)
				{
					W.Spells = It.Details->Spells;
					W.SpellNames = It.Details->SpellNames;
					W.Ints = It.Details->Ints;
				}
				In.Worn.Add({It.Guid, MoveTemp(W)});
			}
		}
		else
		{
			// Enable Global Inventory off: what the client has appraised this session.
			const UACEPluginSubsystem* Plugins = C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEPluginSubsystem>() : nullptr;
			TArray<FACEWorldObject> Worn;
			Session->GetEquippedItems(Worn);
			for (const FACEWorldObject& O : Worn)
			{
				FWorn W;
				W.Name = O.Name;
				const FACEAppraisalInfo* A = Plugins ? Plugins->GetPluginAppraisals().Find(O.Guid) : nullptr;
				if (A && A->bSuccess)
				{
					W.Spells = A->SpellIds;
					for (const int32 Id : W.Spells) W.SpellNames.Add(ClientSpellName(Id));
					W.Ints = A->IntProperties;
				}
				In.Worn.Add({O.Guid, MoveTemp(W)});
			}
		}
		In.Worn.Sort([](const TPair<int32, FWorn>& A, const TPair<int32, FWorn>& B) { return A.Key < B.Key; });
		return In;
	}

	TMap<int32, int32> LuminanceNow(int64& OutAvailable, int64& OutMaximum)
	{
		OutAvailable = OutMaximum = 0;
		if (Tests().Luminance.IsSet())
		{
			return Tests().Luminance.GetValue();
		}
		TMap<int32, int32> Out;
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (!Session)
		{
			return Out;
		}
		const FACEPlayerVitals& V = Session->GetPlayerVitals();
		for (int32 K = 333; K <= 344; ++K) if (const int32* X = V.StatQualityInts.Find(K)) Out.Add(K, *X);
		if (const int32* X = V.StatQualityInts.Find(365)) Out.Add(365, *X);
		OutAvailable = V.AvailableLuminance;
		OutMaximum = V.MaximumLuminance;
		return Out;
	}
}

namespace PersonalUICharacterSummary
{
using namespace PersonalUICharacterSummaryData;

TConstArrayView<const TCHAR*> CantripHeadings()
{
	return Headings;
}

TArray<FLine> BuildCantrips(const FCantripsInput& In)
{
	const TArray<Data::FCantripRow>& Rows = Data::Cantrips();
	// spell -> {items giving it, the first item's name}: the worn items' own spells and their sets' spells.
	TMap<int32, TPair<int32, FString>> Src;
	TArray<TArray<TPair<int32, FString>>> Spells;
	for (const TPair<int32, FWorn>& W : In.Worn)
	{
		Spells.Add(ItemSpells(W.Value, In.Active, In.SpellName));
		for (const TPair<int32, FString>& S : Spells.Last())
		{
			if (TPair<int32, FString>* X = Src.Find(S.Key)) ++X->Key; else Src.Add(S.Key, {1, W.Value.Name});
		}
	}
	const auto TierOf = [&In](const Data::FCantripRow& C) { for (int32 T = 5; T >= 1; --T) { const int32 Sid = C.Spells[T - 1]; if (Sid > 0 && In.Active.Contains(Sid)) return T; } return 0; };
	const auto Trained = [&In](const Data::FCantripRow& C, int32 Lvl) { return In.Training && In.Training(C.Skill) == Lvl; };
	TArray<const Data::FCantripRow*> Sections[7];
	TSet<int32> SummaryOf;
	for (const Data::FCantripRow& C : Rows)
	{
		for (const int32 Sid : C.Spells) if (Sid > 0) SummaryOf.Add(Sid);
		const FString N = C.Name;
		if (C.Skill == 0 && (N == TEXT("Health Gain") || N == TEXT("Stamina Gain") || N == TEXT("Mana Gain"))) Sections[6].Add(&C);
		else if (C.Skill == 0 && IsWard(N)) Sections[1].Add(&C);
		else if (C.Skill == 0) Sections[0].Add(&C);
		else if (C.Skill > 0 && Trained(C, 3)) Sections[2].Add(&C);
		else if (C.Skill > 0 && Trained(C, 2)) Sections[3].Add(&C);
		else if (C.Skill == -3 || C.Skill == -4) Sections[4].Add(&C);
		else if ((C.Skill == -1 || C.Skill == -2) && TierOf(C) > 0) Sections[5].Add(&C);
	}
	for (int32 X = 2; X <= 3; ++X)
	{
		Sections[X].StableSort([](const Data::FCantripRow& P, const Data::FCantripRow& Q) { return FString(P.Name).ToLower() < FString(Q.Name).ToLower(); });
	}
	static const TCHAR* const Tier[] = {TEXT("Minor"), TEXT("Moderate"), TEXT("Major"), TEXT("Epic"), TEXT("Legendary")};
	const auto Level = [&Src](const Data::FCantripRow& C, int32 T) -> FString
	{
		if (T == 0) return TEXT("-");
		if (C.Skill == -2) { static const TCHAR* const L[] = {TEXT("2 pieces"), TEXT("4 pieces"), TEXT("6 pieces"), TEXT("8 pieces"), TEXT("9 pieces")}; return L[T - 1]; }
		if (C.Skill == -1) { static const TCHAR* const L[] = {TEXT(""), TEXT("2 pieces"), TEXT("3 pieces"), TEXT("4 pieces"), TEXT("5 pieces")}; return L[T - 1]; }
		if (C.Skill == -3) { static const TCHAR* const L[] = {TEXT("+15 health"), TEXT("+20 health"), TEXT("+25 health"), TEXT("+25 health"), TEXT("+30 health")}; return L[T - 1]; }
		if (C.Skill == -4) { static const TCHAR* const L[] = {TEXT(""), TEXT("+5 health"), TEXT("+10 health"), TEXT("+15 health"), TEXT("+20 health")}; return L[T - 1]; }
		const TPair<int32, FString>* X = Src.Find(C.Spells[T - 1]);
		return FString(Tier[T - 1]) + (X && X->Key > 1 ? FString::Printf(TEXT(" (%d)"), X->Key) : FString());
	};
	TArray<FLine> Out;
	for (int32 Si = 0; Si < 7; ++Si)
	{
		if (Sections[Si].Num() == 0 && Si != 6) continue;
		FLine H;
		H.Kind = ELineKind::Heading;
		H.Name = Headings[Si];
		const int32 HeadingAt = Out.Add(H);
		for (const Data::FCantripRow* C : Sections[Si])
		{
			FLine L;
			const int32 T = TierOf(*C);
			L.Name = C->Name;
			if ((C->Skill == -3 || C->Skill == -4) && T > 0 && In.SpellName) L.Name = In.SpellName(C->Spells[T - 1]);
			L.Level = Level(*C, T);
			L.bNone = T == 0;
			const TPair<int32, FString>* X = T > 0 ? Src.Find(C->Spells[T - 1]) : nullptr;
			L.From = X ? X->Value : FString();
			L.IconSpell = IconSpellOf(*C);
			Out.Add(L);
		}
		if (Si == 6)
		{
			// Other spells of worn items that raise a skill or attribute (quest items, rare jewelry): spell, amount, item.
			struct FOther { FString Name; int32 Amount; FString What; FString Item; };
			TArray<FOther> Other;
			TSet<int32> Seen;
			for (int32 I = 0; I < In.Worn.Num(); ++I)
			{
				for (const TPair<int32, FString>& Sp : Spells[I])
				{
					const Data::FItemBonus* B = Data::ItemBonuses().Find(Sp.Key);
					if (B && !SummaryOf.Contains(Sp.Key) && !Seen.Contains(Sp.Key))
					{
						Seen.Add(Sp.Key);
						Other.Add({Sp.Value.IsEmpty() ? FString::Printf(TEXT("Spell %d"), Sp.Key) : Sp.Value, B->Amount,
							Data::ItemBonusOf().IsValidIndex(B->What - 1) ? Data::ItemBonusOf()[B->What - 1] : FString(), In.Worn[I].Value.Name});
					}
				}
			}
			Other.StableSort([](const FOther& P, const FOther& Q) { return P.What != Q.What ? P.What < Q.What : P.Amount > Q.Amount; });
			for (const FOther& O : Other)
			{
				FLine L;
				L.Name = O.Name;
				L.Level = FString::Printf(TEXT("+%d %s"), O.Amount, *O.What);
				L.From = O.Item;
				// bonus_icon: the row of that name (Jump, Summoning and Health by their rows' names), or the one it starts.
				const FString N = O.What == TEXT("Jump") ? FString(TEXT("Jumping")) : O.What == TEXT("Summoning") ? FString(TEXT("Summoning Prowess")) : O.What == TEXT("Health") ? FString(TEXT("Health Gain")) : O.What;
				for (const Data::FCantripRow& C : Rows)
				{
					if (N == C.Name || FString(C.Name).StartsWith(N + TEXT(" ("), ESearchCase::CaseSensitive)) { L.IconSpell = IconSpellOf(C); break; }
				}
				Out.Add(L);
			}
			if (Out.Num() == HeadingAt + 1) Out.RemoveAt(HeadingAt);
		}
	}
	return Out;
}

const TCHAR* SeerName(int32 Seer)
{
	static const TCHAR* const Names[NumSeers] = {TEXT("Seer: Nalicana"), TEXT("Seer: Ka'hiri"), TEXT("Seer: Shade of Lady Adja"), TEXT("Seer: Liam of Gelid"), TEXT("Seer: Lord Tyragar")};
	return Names[FMath::Clamp(Seer, 0, NumSeers - 1)];
}

int64 LevelCost(const FAura& A, int32 Level)
{
	// loresraat.org's token pages (they match the total of gvbz's Oracle of Dereth screenshot, 2026-12-09).
	if (Level < 1 || Level > A.Cap) return 0;
	if (A.Property == 365) return 100000LL * Level;
	if (A.bAboveFive || A.Property == 344) return 300000LL + 50000LL * Level;
	return 50000LL + 50000LL * Level;
}

TArray<FLuminanceLine> BuildLuminance(const TMap<int32, int32>& Ints, int32& OutChosenSeer)
{
	TArray<FLuminanceLine> Out;
	const auto Add = [&Out](const FAura& A, int32 Count)
	{
		FLuminanceLine L;
		L.Text = A.Name;
		L.Count = Count;
		L.Cap = A.Cap;
		L.Description = A.Description;
		for (int32 Level = 1; Level <= A.Cap; ++Level) { L.Full += LevelCost(A, Level); if (Level <= Count) L.Spent += LevelCost(A, Level); }
		L.bShared = A.Property == Specialization.Property;
		Out.Add(L);
	};
	const auto Head = [&Out](int32 Seer) { FLuminanceLine L; L.bHeading = true; L.Text = SeerName(Seer); Out.Add(L); };
	Head(0);
	for (const FAura& A : Nalicana) Add(A, CountOf(A, Ints));
	// The seer: the one whose aura passes Nalicana's 5 (a quest flag the client does not have). None: the levels show under each.
	TArray<int32> Chosen;
	for (int32 S = 0; S < 4; ++S) if (Ints.FindRef(SeerAuras[S].Property) > 5) Chosen.Add(S);
	OutChosenSeer = Chosen.Num() == 1 ? Chosen[0] + 1 : INDEX_NONE;
	for (int32 S = 0; S < 4; ++S)
	{
		Head(S + 1);
		const bool bMay = Chosen.Num() == 0 || Chosen.Contains(S);
		Add(Specialization, bMay ? CountOf(Specialization, Ints) : 0);
		Add(SeerAuras[S], CountOf(SeerAuras[S], Ints));
	}
	return Out;
}

FString LuminanceSpentText(const TArray<FLuminanceLine>& Lines)
{
	// Nalicana's auras, then one seer's two auras for the total. A level shown under two seers (Specialization while the seer
	// cannot be told) is counted once; each seer's own aura reads its own property.
	int64 Spent = 0, Total = 0, Shared = 0, SharedFull = 0, SeerFull = 0;
	bool bNalicana = true;
	for (const FLuminanceLine& L : Lines)
	{
		if (L.bHeading) { bNalicana = L.Text == SeerName(0); continue; }
		if (bNalicana) { Spent += L.Spent; Total += L.Full; }
		else if (L.bShared) { Shared = FMath::Max(Shared, L.Spent); SharedFull = FMath::Max(SharedFull, L.Full); }
		else { Spent += L.Spent; SeerFull = FMath::Max(SeerFull, L.Full); }
	}
	Spent += Shared;
	Total += SharedFull + SeerFull;
	const int32 Percent = Total > 0 ? int32(FMath::RoundToDouble(100.0 * double(Spent) / double(Total))) : 0;
	return FString::Printf(TEXT("%s / %s (%d%%)"), *PersonalUIGlobalInventoryRules::Commas(Spent), *PersonalUIGlobalInventoryRules::Commas(Total), Percent);
}

TSharedRef<SWidget> MakePage(const FString& WindowId, int32 PageIndex)
{
	return SNew(SPersonalUICharacterSummaryPage).PageIndex(PageIndex);
}

void SetCantripsForTests(TOptional<FCantripsInput> In)
{
	Tests().Cantrips = MoveTemp(In);
}

void SetLuminanceForTests(TOptional<TMap<int32, int32>> Ints)
{
	Tests().Luminance = MoveTemp(Ints);
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The page

void SPersonalUICharacterSummaryPage::Construct(const FArguments& InArgs)
{
	PageIndex = InArgs._PageIndex;
	Build();
	ScaleChanged = PersonalUIScale::OnChanged().AddLambda([Weak = TWeakPtr<SPersonalUICharacterSummaryPage>(SharedThis(this))]
	{
		if (const TSharedPtr<SPersonalUICharacterSummaryPage> P = Weak.Pin())
		{
			P->Build();
		}
	});
}

FString SPersonalUICharacterSummaryPage::Signature() const
{
	using namespace PersonalUICharacterSummaryData;
	FString Sig;
	if (PageIndex == PersonalUICharacterSummary::CantripsPage)
	{
		const FCantripsInput In = CantripsNow();
		for (const TPair<int32, FWorn>& W : In.Worn)
		{
			Sig += FString::Printf(TEXT("%d:%d:%d;"), W.Key, W.Value.Spells.Num(), W.Value.Ints.FindRef(265));
			for (const int32 S : W.Value.Spells) Sig += FString::FromInt(S) + TEXT(",");
		}
		TArray<int32> Act = In.Active.Array();
		Act.Sort();
		Sig += TEXT("|");
		for (const int32 S : Act) Sig += FString::FromInt(S) + TEXT(",");
		Sig += TEXT("|");
		for (const Data::FCantripRow& C : Data::Cantrips()) if (C.Skill > 0 && In.Training) Sig += FString::FromInt(In.Training(C.Skill));
	}
	else
	{
		int64 Avail = 0, Max = 0;
		const TMap<int32, int32> Ints = LuminanceNow(Avail, Max);
		for (int32 K = 333; K <= 365; ++K) if (const int32* V = Ints.Find(K)) Sig += FString::Printf(TEXT("%d=%d;"), K, *V);
	}
	return Sig;
}

void SPersonalUICharacterSummaryPage::Build()
{
	using namespace PersonalUICharacterSummaryData;
	Step = PersonalUIScale::Step();
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Character"));
	const FIntPoint SizePx = FPersonalUIPageArea::SectionBodyPx(Section, Step);
	const FPersonalUIPageArea Area = FPersonalUIPageArea::ForSection(Section, Step);
	Placed.Reset();
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(SizePx);
	const auto R = [this](float X, float Y, float W, float H) { return FIntRect(PersonalUISizes::CssPx(X, Step), PersonalUISizes::CssPx(Y, Step), PersonalUISizes::CssPx(X + W, Step), PersonalUISizes::CssPx(Y + H, Step)); };
	float BoxTop = Area.Top();
	if (PageIndex == PersonalUICharacterSummary::LuminancePage)
	{
		// The value row Luminance Spent (28 high) over the box, 12 above it.
		const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Body());
		const FIntRect Row = R(Area.Left(), Area.Top(), Area.Width(), 28.f);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(Row.Height()), Font, Step);
		Canvas->Add(SNew(SBox).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)[SNew(STextBlock).Text(FText::FromString(TEXT("Luminance Spent"))).Font(Font).ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))], Row);
		Canvas->Add(SNew(SBox).HAlign(HAlign_Right).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Font(Font).ColorAndOpacity(FSlateColor(Green())).Text_Lambda([]
				{
					int64 A = 0, M = 0;
					int32 Seer = INDEX_NONE;
					return FText::FromString(PersonalUICharacterSummary::LuminanceSpentText(PersonalUICharacterSummary::BuildLuminance(LuminanceNow(A, M), Seer)));
				})
			], Row);
		Placed.Add(TEXT("value row"), Row);
		BoxTop = Area.Top() + 28.f + 12.f;
	}
	SAssignNew(Content, SPersonalUIPxCanvas);
	Content->SetFollowWidth(true);
	SAssignNew(Box, SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(Area.Width())).HeightCss(FMath::RoundToInt(Area.FillTo(BoxTop))).StepCss(28)[Content.ToSharedRef()];
	{
		const FIntRect BoxRect(PersonalUISizes::CssPx(Area.Left(), Step), PersonalUISizes::CssPx(BoxTop, Step), PersonalUISizes::CssPx(Area.Right(), Step), PersonalUISizes::CssPx(Area.Bottom(), Step));
		Box->SetViewHeightPx(BoxRect.Height());
		Canvas->Add(Box.ToSharedRef(), BoxRect);
		Placed.Add(TEXT("box"), BoxRect);
	}
	ChildSlot[Canvas.ToSharedRef()];
	BuildContent();
}

void SPersonalUICharacterSummaryPage::BuildContent()
{
	constexpr float GroupGapCss = 14.f;
	using namespace PersonalUICharacterSummaryData;
	++BuildCount;
	Shown = Signature();
	Content->Clear();
	Texts.Reset();
	HeadingGaps.Reset();
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Character"));
	const FPersonalUIPageArea Area = FPersonalUIPageArea::ForSection(Section, Step);
	const float W = Area.Width() - float(SPersonalUIScrollbar::ThicknessPx()) * 100.f / Step;
	const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Body());
	const auto Css = [this](float V) { return PersonalUISizes::CssPx(V, Step); };
	const auto Text = [&](const FString& S, const FLinearColor& Color, float X, float Y, float TW, EHorizontalAlignment Align = HAlign_Left)
	{
		const FIntRect Rect(Css(X), Css(Y), Css(X + TW), Css(Y + 28.f));
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(Rect.Height()), Font, Step);
		Content->Add(SNew(SBox).HAlign(Align).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f).Visibility(EVisibility::HitTestInvisible)
			[
				SNew(STextBlock).Text(FText::FromString(S)).Font(Font).ColorAndOpacity(FSlateColor(Color)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			], Rect);
	};
	float Y = 10.f;
	bool bFirst = true;
	const auto Heading = [&](const FString& S)
	{
		// Long check fixes (plan 46): above every heading after the first, the Information page's gap after a group (14 css px).
		if (!bFirst)
		{
			Y += GroupGapCss;
			HeadingGaps.Add(GroupGapCss);
		}
		bFirst = false;
		Content->Add(SNew(SPersonalUIHeading).Text(FText::FromString(S)).WidthCss(FMath::RoundToInt(W - 20.f)), FIntRect(Css(10.f), Css(Y), Css(W - 10.f), Css(Y + 20.f)));
		Texts.Add(TEXT("Heading: ") + S);
		Y += 30.f;
	};
	if (PageIndex == PersonalUICharacterSummary::CantripsPage)
	{
		for (const FLine& L : BuildCantrips(CantripsNow()))
		{
			if (L.Kind == ELineKind::Heading)
			{
				Heading(L.Name);
				continue;
			}
			if (L.IconSpell)
			{
				const int32 SpellId = L.IconSpell;
				const float IconCss = 22.f;
				Content->Add(SNew(SImage).Image_Lambda([SpellId] { return PersonalUISpells::SpellIcon(SpellId); }).Visibility(EVisibility::HitTestInvisible),
					FIntRect(Css(10.f), Css(Y + 3.f), Css(10.f + IconCss), Css(Y + 3.f + IconCss)));
			}
			Text(L.Name, PersonalUIText::Ink(), 42.f, Y, 250.f);
			Text(L.Level, L.bNone ? PersonalUIText::InkMuted() : Green(), 300.f, Y, 150.f);
			Text(L.From, PersonalUIText::InkMuted(), 460.f, Y, W - 470.f);
			Texts.Add(FString::Printf(TEXT("%s | %s | %s"), *L.Name, *L.Level, *L.From));
			Y += 28.f;
		}
	}
	else
	{
		int64 A = 0, M = 0;
		int32 Seer = INDEX_NONE;
		for (const PersonalUICharacterSummary::FLuminanceLine& L : PersonalUICharacterSummary::BuildLuminance(LuminanceNow(A, M), Seer))
		{
			if (L.bHeading)
			{
				Heading(L.Text);
				continue;
			}
			const FLinearColor Ink = L.Count >= L.Cap ? Green() : L.Count > 0 ? Yellow() : PersonalUIText::InkMuted();
			Text(FString::Printf(TEXT("%d/%d"), L.Count, L.Cap), Ink, 10.f, Y, 66.f, HAlign_Right);
			Text(L.Text, PersonalUIText::Ink(), 92.f, Y, 200.f);
			Text(L.Description, PersonalUIText::InkMuted(), 300.f, Y, W - 310.f);
			Texts.Add(FString::Printf(TEXT("%d/%d | %s | %s"), L.Count, L.Cap, *L.Text, *L.Description));
			Y += 28.f;
		}
	}
	Content->SetSizePx(FIntPoint(Css(W), Css(Y + 6.f)));
}

void SPersonalUICharacterSummaryPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Looked at twice a second; made again only when what it shows changed.
	const double Now = FPlatformTime::Seconds();
	if (Now < NextLook)
	{
		return;
	}
	NextLook = Now + 0.5;
	if (Signature() != Shown)
	{
		BuildContent();
	}
}

TArray<FString> SPersonalUICharacterSummaryPage::LineTexts() const
{
	return Texts;
}

// personal.UI.CharacterSummary: the two pages' lines in the log (the run).
namespace PersonalUICharacterSummaryConsole
{
	FAutoConsoleCommand Command(TEXT("personal.UI.CharacterSummary"), TEXT("New interface: the Cantrips and Luminance pages' lines in the log, as the pages make them now."),
		FConsoleCommandDelegate::CreateLambda([]
		{
			using namespace PersonalUICharacterSummary;
			using namespace PersonalUICharacterSummaryData;
			for (const FLine& L : BuildCantrips(CantripsNow()))
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: CharacterSummary Cantrips %s"), L.Kind == ELineKind::Heading ? *(TEXT("== ") + L.Name) : *FString::Printf(TEXT("%s | %s | %s"), *L.Name, *L.Level, *L.From));
			}
			int64 A = 0, M = 0;
			int32 Seer = INDEX_NONE;
			const TMap<int32, int32> Ints = LuminanceNow(A, M);
			const TArray<FLuminanceLine> Lines = BuildLuminance(Ints, Seer);
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: CharacterSummary Luminance Spent %s (luminance %lld of %lld; seer %d)"), *LuminanceSpentText(Lines), A, M, Seer);
			for (const FLuminanceLine& L : Lines)
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: CharacterSummary Luminance %s"), L.bHeading ? *(TEXT("== ") + L.Text) : *FString::Printf(TEXT("%d/%d %s"), L.Count, L.Cap, *L.Text));
			}
		}));
}
