// New interface, Global Inventory: the plugin's rules (PersonalUIGlobalInventoryRules.h).
#include "Personal/UI/PersonalUIGlobalInventoryRules.h"
#include "Internationalization/Regex.h"
#include "Personal/UI/PersonalUIGlobalInventoryData.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

namespace PersonalUIGlobalInventoryRulesData
{
	using namespace PersonalUIGlobalInventoryRules;
	namespace Data = PersonalUIGlobalInventoryData;

	// Decal's keys (main.lua 293).
	constexpr uint32 SLOTS = 218103822u, COVER = 218103821u, OVERLAY = 218103849u, UNDERLAY = 218103850u, STACK = 218103814u, STACKMAX = 218103815u;
	constexpr uint32 K_MAXDMG = 218103842u, K_ATK = 167772172u, K_DEF = 29u, K_VSMON = 152u, K_DMGMOD = 167772174u, K_WORK = 167772169u;

	bool Starts(const FString& S, const TCHAR* P) { return S.StartsWith(P, ESearchCase::CaseSensitive); }
	bool Ends(const FString& S, const TCHAR* P) { return S.EndsWith(P, ESearchCase::CaseSensitive); }
	bool Has(const FString& S, const TCHAR* P) { return S.Contains(P, ESearchCase::CaseSensitive); }
	bool Has(const FString& S, const FString& P) { return S.Contains(P, ESearchCase::CaseSensitive); }

	/** math.floor(x + 0.5): the first round (main.lua 246), used up to line 761. */
	int64 Round1(double X) { return int64(FMath::FloorToDouble(X + 0.5)); }
	/** The second round (main.lua 762): halves away from zero. */
	int64 Round2(double X) { return X >= 0.0 ? int64(FMath::FloorToDouble(X + 0.5)) : -int64(FMath::FloorToDouble(-X + 0.5)); }
	/** g1: a value rounded to one decimal, as C#'s default number text (main.lua 247). */
	FString G1(double V) { return V == FMath::FloorToDouble(V) ? FString::Printf(TEXT("%lld"), int64(V)) : FString::Printf(TEXT("%.1f"), V); }
	FString Num(int64 V) { return FString::Printf(TEXT("%lld"), V); }
	FString Join(const TArray<FString>& Parts, const TCHAR* Sep) { return FString::Join(Parts, Sep); }

	FString Named(const TMap<int32, FString>& M, int64 K, const FString& Missing)
	{
		const FString* S = M.Find(int32(K));
		return S ? *S : Missing;
	}

	/** rx: the plugin's .NET regexes with (?i) and \b (ICU has both). */
	bool Rx(const FString& Text, const TCHAR* Pattern)
	{
		static TMap<FString, TSharedPtr<FRegexPattern>> Cache;
		TSharedPtr<FRegexPattern>& P = Cache.FindOrAdd(Pattern);
		if (!P)
		{
			P = MakeShared<FRegexPattern>(Pattern);
		}
		FRegexMatcher M(*P, Text);
		return M.FindNext();
	}

	// --- Classification (main.lua 296) ---
	bool IsFoolproof(const FView& It) { return Ends(It.Name(), TEXT(" Foolproof")); }
	bool IsClothing(const FView& It)
	{
		return It.Class() == OC::Clothing && !IsCloak(It) && It.I(28) == 0 && (It.I(SLOTS) & (0x02 | 0x40)) != 0;
	}
	bool NeedsNoAppraisal(const FView& It)
	{
		if (IsAetheria(It) || IsRare(It))
		{
			return false;
		}
		const int32 C = It.Class();
		return C == OC::Salvage || C == OC::SpellComponent || C == OC::Food || C == OC::Money || C == OC::TradeNote || C == OC::Plant
			|| C == OC::Ust || C == OC::Foci || C == OC::Bundle || C == OC::Container;
	}
	FString Material(const FView& It)
	{
		const int64 M = It.I(131);
		if (M <= 0)
		{
			return FString();
		}
		return Named(Data::Materials(), M, FString::Printf(TEXT("Unknown Material %lld"), M));
	}
	/** full_name: the material in front unless the name has it (the store's name has it already). */
	FString FullName(const FView& It)
	{
		const FString M = Material(It);
		if (!M.IsEmpty() && !Starts(It.Name(), *(M + TEXT(" "))))
		{
			return M + TEXT(" ") + It.Name();
		}
		return It.Name();
	}
	FString WithCount(const FView& It, const FString& Name)
	{
		const int64 N = It.I(STACK, It.Item.Stack);
		return N > 1 ? FString::Printf(TEXT("%s (%lld)"), *Name, N) : Name;
	}

	/** WEAPON_MAX (main.lua 66 and 732): skill, mastery, multi, max damage, damage mod, elemental bonus, elemental vs monsters. */
	struct FWeaponMax { int32 Skill, Mastery, Multi; double Dmg, Mod, Elem, Vs; };
	const FWeaponMax WeaponMaxTable[] = {
		{44, 3, 0, 74, 0, 0, 0}, {44, 6, 0, 71, 0, 0, 0}, {44, 6, 1, 38, 0, 0, 0}, {44, 4, 0, 69, 0, 0, 0}, {44, 5, 0, 72, 0, 0, 0}, {44, 2, 0, 71, 0, 0, 0},
		{44, 2, 1, 38, 0, 0, 0}, {44, 7, 0, 70, 0, 0, 0}, {44, 1, 0, 59, 0, 0, 0}, {45, 3, 0, 61, 0, 0, 0}, {45, 6, 0, 58, 0, 0, 0}, {45, 6, 1, 28, 0, 0, 0},
		{45, 4, 0, 57, 0, 0, 0}, {45, 5, 0, 60, 0, 0, 0}, {45, 2, 0, 58, 0, 0, 0}, {45, 2, 1, 28, 0, 0, 0}, {45, 7, 0, 57, 0, 0, 0}, {45, 1, 0, 48, 0, 0, 0},
		{46, 3, 0, 61, 0, 0, 0}, {46, 6, 0, 58, 0, 0, 0}, {46, 6, 1, 28, 0, 0, 0}, {46, 4, 0, 57, 0, 0, 0}, {46, 5, 0, 60, 0, 0, 0}, {46, 2, 0, 58, 0, 0, 0},
		{46, 2, 1, 28, 0, 0, 0}, {46, 7, 0, 57, 0, 0, 0}, {46, 1, 0, 48, 0, 0, 0}, {41, 11, 1, 45, 0, 0, 0}, {41, 11, 0, 48, 0, 0, 0},
		{47, 8, 0, 0, 140, 22, 0}, {47, 9, 0, 0, 165, 22, 0}, {47, 10, 0, 0, 160, 22, 0},
		{34, 0, 0, 0, 0, 0, 1.18}, {43, 0, 0, 0, 0, 0, 1.18}, {43, 12, 0, 0, 0, 0, 1.18}};
	enum class EMax : uint8 { Dmg, Mod, Elem, Vs };
	double WMax(int64 Skill, int64 Mastery, int32 Multi, EMax Field)
	{
		for (const FWeaponMax& E : WeaponMaxTable)
		{
			if (E.Skill == Skill && E.Mastery == Mastery && E.Multi == Multi)
			{
				return Field == EMax::Dmg ? E.Dmg : Field == EMax::Mod ? E.Mod : Field == EMax::Elem ? E.Elem : E.Vs;
			}
		}
		return 0.0;
	}
	/** weapon_skill (main.lua 336). */
	int64 WeaponSkill(const FView& It)
	{
		const int64 S = It.I(159);
		if (S != 0)
		{
			return S;
		}
		const int64 M = It.I(353);
		if (It.Class() == OC::MeleeWeapon)
		{
			if (M == 11) return 41;
			if (WMax(45, M, 0, EMax::Dmg) > 0) return 45;
			if (WMax(44, M, 0, EMax::Dmg) > 0) return 44;
		}
		else if (It.Class() == OC::MissileWeapon)
		{
			if (WMax(47, M, 0, EMax::Mod) > 0) return 47;
		}
		else if (It.Class() == OC::WandStaffOrb)
		{
			if (WMax(34, M, 0, EMax::Vs) > 0) return 34;
			if (WMax(43, M, 0, EMax::Vs) > 0) return 43;
		}
		return 0;
	}
	const TCHAR* const RX_NETHER = TEXT("(?i)\\b(Nether|Corrupted)\\b");
	const TCHAR* const RX_HEAVY = TEXT("(?i)\\b(Silifi|Lugian|War Axe|Battle|Dirk|Stiletto|Jambiya|Mazule|Mace|Morning|Glaive|Trident|Partizan|Nabut|Stick|Takuba|Flamberge|Ken|Long|Tachi|Schlager|Nekode|Cestus)\\b");
	const TCHAR* const RX_FINESSE = TEXT("(?i)\\b(Hatchet|Shou-ono|Tungi|Hammer|Poniard|Knife|Lancet|Board|Tofun|Dabus|Naginata|Budiaq|Jo|Bastone|Scimitar|Yaoji|Short|Sabra|Simi|Rapier|Claw|Wraps)\\b");
	const TCHAR* const RX_LIGHT = TEXT("(?i)\\b(Dolabra|Ono|Hand|War Hammer|Khanjar|Dagger|Club|Kasrullah|Spear|Yari|Quarter|Broad|Shamshir|Epee|Katar|Knuckles)\\b");
	const TCHAR* const RX_XBOW = TEXT("(?i)\\b(Crossbow|Arbalest)\\b");
	const TCHAR* const RX_THROWN = TEXT("(?i)\\b(Atlatl|Slingshot)\\b");
	FString GuessWeaponType(const FView& It)
	{
		const FString& N = It.Name();
		if (It.Class() == OC::WandStaffOrb) return Rx(N, RX_NETHER) ? TEXT("Nether") : TEXT("War");
		if (It.Class() == OC::MeleeWeapon)
		{
			if ((It.I(SLOTS) & 0x02000000) != 0) return TEXT("Two Hand");
			if (Rx(N, RX_HEAVY)) return TEXT("Heavy");
			if (Rx(N, RX_FINESSE)) return TEXT("Finesse");
			if (Rx(N, RX_LIGHT)) return TEXT("Light");
			return TEXT("Melee");
		}
		if (It.Class() == OC::MissileWeapon)
		{
			if (Rx(N, RX_XBOW)) return TEXT("Crossbow");
			if (Rx(N, RX_THROWN)) return TEXT("Thrown");
			return TEXT("Bow");
		}
		return FString();
	}
	FString CasterSchool(const FView& It)
	{
		if (It.I(158) == 2)
		{
			const int64 A = It.I(159);
			if (A == 34) return TEXT("War");
			if (A == 33) return TEXT("Life");
			if (A == 43) return TEXT("Nether");
		}
		if ((It.I(45) & 1024) != 0) return TEXT("Nether");
		if (It.Identified()) return TEXT("No Wield");
		return GuessWeaponType(It);
	}
	FString WeaponType(const FView& It)
	{
		if (It.Class() == OC::WandStaffOrb) return CasterSchool(It);
		const int64 S = WeaponSkill(It);
		if (S == 44) return TEXT("Heavy");
		if (S == 45) return TEXT("Light");
		if (S == 46) return TEXT("Finesse");
		if (S == 41) return TEXT("Two Hand");
		return GuessWeaponType(It);
	}
	FString SlotCoverage(const FView& It)
	{
		const int32 M = ArmorSlots(It);
		const auto Hs = [M](int32 B) { return (M & B) != 0; };
		static const TPair<int32, const TCHAR*> SlotNames[] = {{1, TEXT("Head")}, {2, TEXT("Chest")}, {4, TEXT("Abdomen")}, {8, TEXT("Upper Arms")},
			{16, TEXT("Lower Arms")}, {32, TEXT("Hands")}, {64, TEXT("Upper Legs")}, {128, TEXT("Lower Legs")}, {256, TEXT("Feet")}};
		TArray<FString> Covered;
		for (const TPair<int32, const TCHAR*>& P : SlotNames)
		{
			if (Hs(P.Key)) Covered.Add(P.Value);
		}
		if (Hs(2) && Hs(4) && Hs(8) && Hs(16) && Hs(64) && Hs(128)) return TEXT("Robe");
		if (Covered.Num() == 0) return FString();
		if (Covered.Num() == 1) return Covered[0];
		if (Hs(256) && Hs(128) && Covered.Num() == 2) return TEXT("Feet");
		if (Covered.Num() >= 3)
		{
			FString G;
			if (Hs(4) && Hs(64) && Hs(128) && !Hs(2) && !Hs(8) && !Hs(16)) G = TEXT("Leggings");
			else if (Hs(2) && Hs(4) && Hs(8) && !Hs(16) && !Hs(64) && !Hs(128)) G = TEXT("Chest");
			else if (Hs(2) && Hs(4) && Hs(8) && Hs(16) && !Hs(64) && !Hs(128)) G = TEXT("Chest");
			if (!G.IsEmpty()) return FString::Printf(TEXT("%s %d-slot"), *G, Covered.Num());
		}
		TArray<FString> Out;
		for (int32 I = 0; I < Covered.Num();)
		{
			const FString& A = Covered[I];
			const FString B = Covered.IsValidIndex(I + 1) ? Covered[I + 1] : FString();
			if (A == TEXT("Upper Arms") && B == TEXT("Lower Arms")) { Out.Add(TEXT("Upper Lower Arms")); I += 2; }
			else if (A == TEXT("Upper Legs") && B == TEXT("Lower Legs")) { Out.Add(TEXT("Upper Lower Legs")); I += 2; }
			else { Out.Add(A); ++I; }
		}
		return Join(Out, TEXT(" "));
	}
	FString SlotName(const FView& It)
	{
		const int64 S = It.I(SLOTS);
		if (It.Class() == OC::Clothing && It.I(28) == 0)
		{
			if ((S & 0x02) != 0) return TEXT("Shirt");
			if ((S & 0x40) != 0) return TEXT("Pants");
		}
		if (It.Class() == OC::Jewelry)
		{
			if ((S & 0xC0000) != 0) return TEXT("Ring");
			if ((S & 0x30000) != 0) return TEXT("Bracelet");
			if ((S & 0x8000) != 0) return TEXT("Necklace");
			if ((S & 0x4000000) != 0) return TEXT("Trinket");
			const FString N = It.Name().ToLower();
			if (Has(N, TEXT("ring")) || Has(N, TEXT("band")) || Has(N, TEXT("signet"))) return TEXT("Ring");
			if (Has(N, TEXT("bracelet"))) return TEXT("Bracelet");
			for (const TCHAR* W : {TEXT("necklace"), TEXT("gorget"), TEXT("amulet"), TEXT("pendant"), TEXT("choker"), TEXT("locket")}) if (Has(N, W)) return TEXT("Necklace");
			for (const TCHAR* W : {TEXT("trinket"), TEXT("compass"), TEXT("pocket"), TEXT("goggles"), TEXT("puzzle box"), TEXT(" top"), TEXT("scarab")}) if (Has(N, W)) return TEXT("Trinket");
			return TEXT("Jewelry");
		}
		if ((S & 0x200000) != 0) return TEXT("Shield");
		return SlotCoverage(It);
	}
	FString AetheriaColor(const FView& It)
	{
		const int64 S = It.I(SLOTS);
		if ((S & 0x10000000) != 0) return TEXT("Blue");
		if ((S & 0x20000000) != 0) return TEXT("Yellow");
		if ((S & 0x40000000) != 0) return TEXT("Red");
		return FString();
	}
	int64 OverlayLevel(const FView& It) { const int64 O = It.I(OVERLAY); return O == 0 ? 0 : O - 27700 + 1; }
	FString SetFull(const FView& It) { const int64 S = It.I(265); return S == 0 ? FString() : Named(Data::SetFull(), S, TEXT("Unknown Set")); }
	FString SetShort(const FView& It) { const int64 S = It.I(265); return S != 0 ? Named(Data::SetShort(), S, FString()) : FString(); }
	FString ItemSlotName(const FView& It)
	{
		if (IsWeapon(It)) return WeaponType(It);
		if (IsArmorClothing(It) || IsJewelry(It)) return SlotName(It);
		if (IsAetheria(It)) { const FString C = AetheriaColor(It); return C.IsEmpty() ? FString(TEXT("Aetheria")) : TEXT("Aetheria ") + C; }
		if (IsCloak(It)) return TEXT("Cloak");
		if (IsSummon(It)) return TEXT("Summon");
		if (IsRare(It)) return TEXT("Rare");
		if (IsFoolproof(It)) return TEXT("Foolproof");
		if (It.Class() == OC::SpellComponent) return TEXT("Component");
		if (It.Class() == OC::CraftedFletching) return TEXT("Fletching");
		if (It.Class() == OC::CraftedAlchemy) return TEXT("Alchemy");
		if (It.Class() == OC::CraftedCooking || It.Class() == OC::BaseCooking) return TEXT("Cooking");
		return Named(Data::ObjectClassNames(), It.Class(), TEXT("Unknown"));
	}
	FString ElementName(const FView& It)
	{
		if (!IsWeapon(It)) return FString();
		const int64 Dt = It.Class() == OC::WandStaffOrb ? It.I(45) : It.I(218103841u);
		if ((Dt & 1) != 0) return TEXT("Slash");
		if ((Dt & 2) != 0) return TEXT("Pierce");
		if ((Dt & 4) != 0) return TEXT("Bludgeon");
		if ((Dt & 8) != 0) return TEXT("Cold");
		if ((Dt & 16) != 0) return TEXT("Fire");
		if ((Dt & 32) != 0) return TEXT("Acid");
		if ((Dt & 64) != 0) return TEXT("Lightning");
		if ((Dt & 1024) != 0) return TEXT("Nether");
		return FString();
	}
	FString SummonSpec(const FView& It)
	{
		if (!IsSummon(It)) return FString();
		if (Rx(It.Name(), TEXT("(?i)Moar|Grievver|Phyntos"))) return TEXT("Naturalist");
		if (Rx(It.Name(), TEXT("(?i)Zombie|Spectre|Skeleton|Maiden"))) return TEXT("Necromancer");
		if (Rx(It.Name(), TEXT("(?i)Elemental|Child|Wisp|Knight|K'nath"))) return TEXT("Primalist");
		return TEXT("Generic");
	}

	// --- Ratings, imbues, spells (main.lua 501) ---
	FString Ratings(const FView& It)
	{
		const int64 D = It.I(370), DR = It.I(371), C = It.I(372), CR = It.I(373), CD = It.I(374), CDR = It.I(375), HB = It.I(376), V = It.I(379);
		if (D + DR + C + CR + CD + CDR + HB + V <= 0) return FString();
		TArray<FString> P;
		if (D > 0) P.Add(TEXT("D") + Num(D));
		if (DR > 0) P.Add(TEXT("DR") + Num(DR));
		if (C > 0) P.Add(TEXT("C") + Num(C));
		if (CD > 0) P.Add(TEXT("CD") + Num(CD));
		if (CR > 0) P.Add(TEXT("CR") + Num(CR));
		if (CDR > 0) P.Add(TEXT("CDR") + Num(CDR));
		if (HB > 0) P.Add(TEXT("HB") + Num(HB));
		if (V > 0) P.Add(TEXT("V") + Num(V));
		return Join(P, TEXT(" "));
	}
	bool IsImbued(const FView& It) { return It.I(179) != 0 || It.I(303) != 0 || It.I(304) != 0 || It.I(305) != 0 || It.I(306) != 0; }
	FString Imbues(const FView& It)
	{
		static const TPair<int64, const TCHAR*> Bits[] = {{1, TEXT("CS")}, {2, TEXT("CB")}, {4, TEXT("AR")}, {8, TEXT("SR")}, {16, TEXT("PR")}, {32, TEXT("BR")},
			{64, TEXT("AcR")}, {128, TEXT("CR")}, {256, TEXT("LR")}, {512, TEXT("FR")}, {1024, TEXT("MeleeImbue")}, {4096, TEXT("MagicImbue")},
			{8192, TEXT("Hematited")}, {0x4000, TEXT("NR")}, {536870912, TEXT("Absorb")}};
		TArray<FString> P;
		const int64 M = It.I(179);
		if (M > 0)
		{
			for (const TPair<int64, const TCHAR*>& B : Bits) if ((M & B.Key) != 0) P.Add(B.Value);
		}
		switch (It.I(263))
		{
		case 1: P.Add(TEXT("SlashCleave")); break;
		case 2: P.Add(TEXT("PierceCleave")); break;
		case 4: P.Add(TEXT("BludgeCleave")); break;
		case 8: P.Add(TEXT("ColdCleave")); break;
		case 16: P.Add(TEXT("FireCleave")); break;
		case 32: P.Add(TEXT("AcidCleave")); break;
		case 64: P.Add(TEXT("LightCleave")); break;
		default: break;
		}
		if (It.F(136) > 1) P.Add(TEXT("CB"));
		if (It.F(147) > 0) P.Add(TEXT("BS"));
		return Join(P, TEXT(" "));
	}
	const TCHAR* const Tiers[] = {TEXT("Legendary "), TEXT("Epic "), TEXT("Major "), TEXT("Moderate "), TEXT("Minor ")};
	int32 Tier(const FString& N) { for (int32 I = 0; I < 5; ++I) if (Starts(N, Tiers[I])) return I; return 5; }
	FString BaseName(const FString& N) { const int32 T = Tier(N); return T < 5 ? N.Mid(FCString::Strlen(Tiers[T])) : N; }
	TArray<FString> Distinct(const TArray<FString>& List)
	{
		TArray<FString> Out;
		TSet<FString> Seen;
		for (const FString& N : List)
		{
			bool bAlready = false;
			Seen.Add(N.ToLower(), &bAlready);
			if (!bAlready) Out.Add(N);
		}
		return Out;
	}
	bool ShowSpell(const FString& N, bool bLoot, bool bUnench)
	{
		if (!bLoot) return true;
		const bool bBane = Has(N, TEXT(" Bane")) || Starts(N, TEXT("Brogard"));
		if (bBane && !bUnench) return false;
		bool bImpen = false;
		for (const TCHAR* T : Tiers) if (Has(N, FString(T) + TEXT("Impenetrability"))) bImpen = true;
		if (!bImpen && !bBane && !Has(N, TEXT("Augmented")))
		{
			for (const TCHAR* R : {TEXT(" I"), TEXT(" II"), TEXT(" III"), TEXT(" IV"), TEXT(" V"), TEXT(" VI")}) if (Ends(N, R)) return false;
		}
		return true;
	}
	FString CantripsString(const FView& It)
	{
		TArray<FString> P;
		for (const FString& N : It.SpellNames()) if (!Ends(N, TEXT(" Bane")) && Tier(N) < 5) P.Add(N);
		P.StableSort([](const FString& A, const FString& B) { return Tier(A) < Tier(B); });
		return Join(Distinct(P), TEXT(", "));
	}
	FString CloakProc(const FView& It)
	{
		static const TPair<const TCHAR*, const TCHAR*> Procs[] = {{TEXT("Cloaked in Skill"), TEXT("CiS")}, {TEXT("Shroud of Darkness (Melee)"), TEXT("Melee Shroud")},
			{TEXT("Shroud of Darkness (Missile)"), TEXT("Missile Shroud")}, {TEXT("Shroud of Darkness (Magic)"), TEXT("Magic Shroud")}, {TEXT("Shroud of Darkness"), TEXT("Shroud")},
			{TEXT("Horizon's Blades"), TEXT("Blade Ring")}, {TEXT("Tectonic Rifts"), TEXT("Bludgeon Ring")}, {TEXT("Nuhmudira's Spines"), TEXT("Piercing Ring")},
			{TEXT("Searing Disc"), TEXT("Acid Ring")}, {TEXT("Cassius' Ring of Fire"), TEXT("Fire Ring")}, {TEXT("Halo of Frost"), TEXT("Frost Ring")},
			{TEXT("Eye of the Storm"), TEXT("Lightning Ring")}, {TEXT("Clouded Soul"), TEXT("Void Ring")}, {TEXT("Major Melee"), TEXT("Melee Ring")},
			{TEXT("Major Magic"), TEXT("Magic Ring")}};
		if (It.SpellNames().Num() > 0)
		{
			const FString& N = It.SpellNames()[0];
			for (const TPair<const TCHAR*, const TCHAR*>& P : Procs) if (Has(N, P.Key)) return P.Value;
			return N;
		}
		if (It.I(352) != 0) return TEXT("-200 Damage");
		return FString();
	}
	FString AetheriaSurge(const FView& It)
	{
		for (const FString& N : It.SpellNames())
		{
			for (const TCHAR* W : {TEXT("Destruction"), TEXT("Protection"), TEXT("Regeneration"), TEXT("Affliction"), TEXT("Festering"), TEXT("Mana")}) if (Has(N, W)) return W;
		}
		return FString();
	}

	// --- Requirements and numbers (main.lua 604) ---
	FString SkillName(int64 S) { return Named(Data::Skills(), S, FString::Printf(TEXT("Unknown Skill %lld"), S)); }
	FString WieldName(const FView& It)
	{
		if (It.I(160) > 0)
		{
			if (It.I(158) == 7 && It.I(159) == 1) return TEXT("Wield Lvl");
			return SkillName(It.I(159));
		}
		if (It.I(369) > 0) return TEXT("Wield Lvl");
		if (It.I(366) > 0 && Data::Skills().Contains(int32(It.I(366)))) return Data::Skills()[int32(It.I(366))];
		return FString();
	}
	int64 WieldLevel(const FView& It)
	{
		if (It.I(160) > 0) return It.I(160);
		if (It.I(369) > 0) return It.I(369);
		if (It.I(367) > 0) return It.I(367);
		return 0;
	}
	FString WieldString(const FView& It) { const FString N = WieldName(It); return N.IsEmpty() ? FString() : N + TEXT(" ") + Num(WieldLevel(It)); }
	FString TinksString(const FView& It) { const int64 T = It.I(171); return T > 0 ? TEXT("Tinks ") + Num(T) : FString(); }
	FString SlayerString(const FView& It)
	{
		const int64 S = It.I(166);
		return S <= 0 ? FString() : Named(Data::SlayerSpecies(), S, TEXT("Unknown")) + TEXT(" Slayer");
	}
	FString WeaponExtras(const FView& It)
	{
		TArray<FString> P;
		const double Msl = FMath::FloorToDouble((It.F(149, 1) - 1) * 1000 + 0.5) / 10;
		if (Msl != 0) P.Add(G1(Msl) + TEXT("%msl.d"));
		const double Mgc = FMath::FloorToDouble((It.F(150, 1) - 1) * 1000 + 0.5) / 10;
		if (Mgc != 0) P.Add(G1(Mgc) + TEXT("%mgc.d"));
		return Join(P, TEXT(", "));
	}
	FString SummonScores(const FView& It)
	{
		const double D = It.I(370), C = It.I(372), CD = It.I(374), DR = It.I(371), CR = It.I(373), CDR = It.I(375);
		const int64 Dmg = Round1(((0.625 * (1 + D / 100) * (0.9 - C / 100) + 2 * (1 + (D + CD) / 100) * (0.1 + C / 100)) - 0.7625) * 165.9751);
		const int64 Def = Round1((0.7625 - (0.625 * (1 - DR / 100) * (0.9 + CR / 1000) + 2 * (1 - (DR + CDR) / 100) * (0.1 - CR / 1000))) / 0.002065);
		return FString::Printf(TEXT("DMG %lld%% | DEF %lld%%"), Dmg, Def);
	}
	FString HealingKitString(const FView& It)
	{
		TArray<FString> P;
		const int64 Skill = It.I(90);
		if (Skill != 0) P.Add(FString(Skill > 0 ? TEXT("+") : TEXT("")) + Num(Skill) + TEXT(" Skill"));
		const double Restore = It.F(100);
		if (Restore > 0) P.Add(FString::Printf(TEXT("+%lld%% Bonus"), Round1(Restore * 100)));
		return Join(P, TEXT(" | "));
	}
	FString ManaStoneString(const FView& It)
	{
		TArray<FString> P;
		const double E = It.F(87);
		if (E > 0) P.Add(G1(FMath::FloorToDouble(E * 1000 + 0.5) / 10) + TEXT("% Efficient"));
		const double D = It.F(137);
		if (D > 0) P.Add(G1(FMath::FloorToDouble(D * 1000 + 0.5) / 10) + TEXT("% Chance"));
		return Join(P, TEXT(" | "));
	}
	double SalvageWork(const FView& It) { return It.F(K_WORK); }
	FString DamageString(const FView& It)
	{
		TArray<FString> P;
		const int64 High = It.I(K_MAXDMG);
		const double Var = It.F(167772171u);
		if (High != 0 && Var != 0) P.Add(FString::Printf(TEXT("%.2f-%lld"), double(High) - double(High) * Var, High));
		else if (High != 0) P.Add(Num(High));
		if (It.I(204) != 0) P.Add(TEXT("+") + Num(It.I(204)));
		const int64 Pct = Round1((It.F(K_DMGMOD, 1) - 1) * 100);
		if (Pct != 0) P.Add(TEXT("+") + Num(Pct) + TEXT("%"));
		const int64 Vs = Round1((It.F(152, 1) - 1) * 100);
		if (Vs != 0) P.Add(TEXT("+") + Num(Vs) + TEXT("%vs. Monsters"));
		return Join(P, TEXT(", "));
	}
	FString BonusesString(const FView& It)
	{
		TArray<FString> P;
		const int64 A = Round1((It.F(K_ATK, 1) - 1) * 100);
		if (A != 0) P.Add(TEXT("+") + Num(A) + TEXT("%a"));
		const int64 Md = Round1((It.F(29, 1) - 1) * 100);
		if (Md != 0) P.Add(Num(Md) + TEXT("%md"));
		const double Mg = FMath::FloorToDouble((It.F(150, 1) - 1) * 1000 + 0.5) / 10;
		if (Mg != 0) P.Add(G1(Mg) + TEXT("%mgc.d"));
		const double Ms = FMath::FloorToDouble((It.F(149, 1) - 1) * 1000 + 0.5) / 10;
		if (Ms != 0) P.Add(G1(Ms) + TEXT("%msl.d"));
		const int64 Mc = Round1(It.F(144) * 100);
		if (Mc != 0) P.Add(Num(Mc) + TEXT("%mc"));
		return Join(P, TEXT(", "));
	}
	FString SummonReqs(const FView& It)
	{
		TArray<FString> P;
		if (It.I(369) > 0) P.Add(TEXT("Lvl ") + Num(It.I(369)));
		if (It.I(115) > 0 && (It.I(159) != It.I(176) || It.I(160) < It.I(115))) P.Add(SkillName(It.I(176)) + TEXT(" ") + Num(It.I(115)) + TEXT(" to Activate"));
		if (It.I(366) > 0 && It.I(367) > 0) P.Add(SkillName(It.I(366)) + TEXT(" ") + Num(It.I(367)));
		if (It.I(368) > 0 && It.I(367) > 0) P.Add(TEXT("Spec ") + SkillName(It.I(368)) + TEXT(" ") + Num(It.I(367)));
		return Join(P, TEXT(", "));
	}
	FString Protections(const FView& It)
	{
		if (It.Class() != OC::Armor || It.I(36) == 0) return FString();
		TArray<FString> P;
		for (uint32 K = 167772160u; K <= 167772166u; ++K) P.Add(FString::Printf(TEXT("%.1f"), It.F(K)));
		// Decal's order Slash/Pierce/Bludgeon/Acid/Lightning/Fire/Cold; OOD prints Slash/Pierce/Bludgeon/Cold/Fire/Acid/Lightning.
		return TEXT("[") + Join({P[0], P[1], P[2], P[6], P[5], P[3], P[4]}, TEXT("/")) + TEXT("]");
	}

	// --- Weapons' Info (main.lua 742) ---
	const TMap<int32, TPair<uint32, double>>& IntCantrips()
	{
		static const TMap<int32, TPair<uint32, double>> M = {{2598, {K_MAXDMG, 2}}, {2586, {K_MAXDMG, 4}}, {4661, {K_MAXDMG, 7}}, {6089, {K_MAXDMG, 10}}};
		return M;
	}
	const TMap<int32, TPair<uint32, double>>& DblCantrips()
	{
		static const TMap<int32, TPair<uint32, double>> M = {{3251, {K_VSMON, .01}}, {3250, {K_VSMON, .03}}, {4670, {K_VSMON, .05}}, {6098, {K_VSMON, .07}},
			{2603, {K_ATK, .03}}, {2591, {K_ATK, .05}}, {4666, {K_ATK, .07}}, {6094, {K_ATK, .09}},
			{2600, {K_DEF, .03}}, {3985, {K_DEF, .04}}, {2588, {K_DEF, .05}}, {4663, {K_DEF, .07}}, {6091, {K_DEF, .09}}};
		return M;
	}
	double BuffedInt(const FView& It, uint32 Key)
	{
		double V = double(It.I(Key));
		for (const int32 Sp : It.SpellIds())
		{
			const TPair<uint32, double>* C = IntCantrips().Find(Sp);
			if (C && C->Key == Key) V += C->Value;
		}
		return V;
	}
	double BuffedDbl(const FView& It, uint32 Key, double D = 0.0)
	{
		if (!It.HasF(Key)) return D;
		double V = It.F(Key);
		for (const int32 Sp : It.SpellIds())
		{
			const TPair<uint32, double>* C = DblCantrips().Find(Sp);
			if (C && C->Key == Key) V += C->Value;
		}
		return V;
	}
	bool TwoHandSpear(const FView& It)
	{
		const FString N = It.Name().ToLower();
		for (const TCHAR* W : {TEXT("spear"), TEXT("pike"), TEXT("assagai"), TEXT("yari"), TEXT("naginata"), TEXT("trident")}) if (Has(N, W)) return true;
		return false;
	}
	int64 WMastery(const FView& It) { const int64 M = It.I(353); if (M != 0) return M; return It.I(159) == 41 ? 11 : 0; }
	int64 WSkill(const FView& It) { return WeaponSkill(It); }
	bool MultiStrike(const FView& It)
	{
		const int64 Cu = It.I(47), M = It.I(353);
		return Cu == 160 || Cu == 166 || Cu == 486 || (Cu == 4 && M == 11 && !TwoHandSpear(It));
	}
	FString WeaponInfo(const FView& It)
	{
		TArray<FString> P;
		if (const TOptional<int32> Od = WeaponOD(It)) P.Add(FString::Printf(TEXT("OD %s%d"), *Od >= 0 ? TEXT("+") : TEXT(""), *Od));
		const int32 A = WeaponAttack(It), M = WeaponMelee(It);
		if (A != 0) P.Add(FString::Printf(TEXT("%d%%"), A));
		if (M != 0) P.Add(FString::Printf(TEXT("%d%%"), M));
		const int64 W = It.I(105);
		if (W > 0) P.Add(TEXT("w") + Num(W));
		return Join(P, TEXT(" | "));
	}

	// --- Sub-filter tags (main.lua 895) ---
	FString WeaponTag(const FString& Type)
	{
		static const TPair<const TCHAR*, const TCHAR*> M[] = {{TEXT("Heavy"), TEXT("HW")}, {TEXT("Finesse"), TEXT("FW")}, {TEXT("Light"), TEXT("LW")}, {TEXT("Two Hand"), TEXT("2H")},
			{TEXT("War"), TEXT("War")}, {TEXT("Nether"), TEXT("Void")}, {TEXT("Thrown"), TEXT("TW")}, {TEXT("Bow"), TEXT("Bow")}, {TEXT("Crossbow"), TEXT("XBow")}};
		for (const TPair<const TCHAR*, const TCHAR*>& P : M) if (Type.Equals(P.Key, ESearchCase::CaseSensitive)) return P.Value;
		return TEXT("Other");
	}
	FString SalvageTag(const FString& Material)
	{
		for (const TCHAR* M : {TEXT("Iron"), TEXT("Granite"), TEXT("Mahogany"), TEXT("Green Garnet"), TEXT("Velvet"), TEXT("Brass"), TEXT("Steel")}) if (Material.Equals(M, ESearchCase::CaseSensitive)) return M;
		for (const TCHAR* M : {TEXT("Red Garnet"), TEXT("Jet"), TEXT("Imperial Topaz"), TEXT("Emerald"), TEXT("Black Garnet"), TEXT("Aquamarine"), TEXT("White Sapphire"), TEXT("Sunstone"), TEXT("Onyx")}) if (Material.Equals(M, ESearchCase::CaseSensitive)) return TEXT("Rends");
		for (const TCHAR* M : {TEXT("Yellow Topaz"), TEXT("Zircon"), TEXT("Peridot"), TEXT("Hematite"), TEXT("Fire Opal"), TEXT("Black Opal"), TEXT("Diamond"), TEXT("Ruby"), TEXT("Gromnie Hide"), TEXT("Pyreal")}) if (Material.Equals(M, ESearchCase::CaseSensitive)) return TEXT("Imbues");
		return TEXT("Other");
	}
	FString OtherTag(int32 Class)
	{
		switch (Class)
		{
		case OC::BaseAlchemy: case OC::CraftedAlchemy: return TEXT("Alchemy");
		case OC::SpellComponent: return TEXT("Component");
		case OC::BaseCooking: case OC::CraftedCooking: return TEXT("Cooking");
		case OC::Food: return TEXT("Food");
		case OC::Gem: return TEXT("Gem");
		case OC::HealingKit: return TEXT("HealingKit");
		case OC::Key: return TEXT("Key");
		case OC::Lockpick: return TEXT("Lockpick");
		case OC::ManaStone: return TEXT("ManaStone");
		case OC::Misc: return TEXT("Misc");
		default: return TEXT("Other");
		}
	}
	FString CloakProcTag(const FString& C2)
	{
		if (C2 == TEXT("-200 Damage")) return TEXT("-200");
		if (C2 == TEXT("CiS")) return TEXT("CiS");
		if (C2 == TEXT("Melee Shroud")) return TEXT("Melee");
		if (C2 == TEXT("Missile Shroud")) return TEXT("Missile");
		if (C2 == TEXT("Magic Shroud")) return TEXT("Magic");
		for (const TCHAR* N : {TEXT("Blade Ring"), TEXT("Bludgeon Ring"), TEXT("Piercing Ring"), TEXT("Acid Ring"), TEXT("Fire Ring"), TEXT("Frost Ring"), TEXT("Lightning Ring"),
			TEXT("Void Ring"), TEXT("Melee Ring"), TEXT("Magic Ring")}) if (C2.Equals(N, ESearchCase::CaseSensitive)) return TEXT("AoE");
		return TEXT("Other");
	}
	FString SetTag(int64 Set)
	{
		switch (Set)
		{
		case 0: return TEXT("No Set");
		case 14: return TEXT("Adept");
		case 16: return TEXT("Defender");
		case 20: return TEXT("Dextrous");
		case 19: return TEXT("Hearty");
		case 21: return TEXT("Wise");
		default: return TEXT("Other");
		}
	}
	TArray<FString> SpellNamesOf(const FString& C4)
	{
		TArray<FString> Out;
		int32 Start = 0;
		for (int32 I = 0; I <= C4.Len(); ++I)
		{
			if (I == C4.Len() || C4[I] == TEXT(','))
			{
				FString E = C4.Mid(Start, I - Start);
				int32 A = 0;
				while (A < E.Len() && E[A] == TEXT(' ')) ++A;
				Out.Add(E.Mid(A));
				Start = I + 1;
			}
		}
		return Out;
	}
	/** count_word: non-overlapping occurrences. */
	int32 CountWord(const FString& Hay, const FString& W)
	{
		if (W.IsEmpty()) return 0;
		int32 N = 0, From = 0;
		while (true)
		{
			const int32 At = Hay.Find(W, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (At == INDEX_NONE) return N;
			++N;
			From = At + W.Len();
		}
	}
	/** The sort's category order (CAT_ORDER, main.lua 701). */
	int32 CatOrder(TCHAR Cat)
	{
		switch (Cat)
		{
		case 'W': return 0;
		case 'A': return 1;
		case 'J': return 2;
		case 'K': return 3;
		case 'S': return 4;
		case 'E': return 5;
		case 'V': return 6;
		case 'C': return 7;
		default: return 9;
		}
	}
}

namespace PersonalUIGlobalInventoryRules
{
using namespace PersonalUIGlobalInventoryRulesData;

// --- FView --------------------------------------------------------------------------------------------------------------------------------

FView::FView(const FItem& InItem)
	: Item(InItem)
	, D(InItem.Details.Get())
{
}

int64 FView::I(uint32 Key, int64 Default) const
{
	if (D)
	{
		if (const int32* V = D->Ints.Find(Key))
		{
			return *V;
		}
	}
	// What the client has without an appraisal (the plugin's record, ACEPluginAutomation.cpp): indices for the icon's parts.
	switch (Key)
	{
	case 218103808u: return Item.Wcid;
	case 218103809u: return Item.Icon ? int64(uint32(Item.Icon) & 0x00FFFFFFu) : Default;
	case STACK: return FMath::Max(1, Item.Stack);
	case STACKMAX: return Item.MaxStack;
	case COVER: return Item.Coverage;
	case SLOTS: return Item.ValidSlots;
	case 218103824u: return Item.Effects;
	case 218103834u: return Item.ItemType;
	case OVERLAY: return int64(uint32(Item.Overlay) & 0x00FFFFFFu);
	case UNDERLAY: return int64(uint32(Item.Underlay) & 0x00FFFFFFu);
	case 131u: return Item.Material;
	case 91u: return Item.MaxStructure;
	case 92u: return Item.Structure;
	case 10u: return Worn() ? Item.WornSlot : 0;
	default: return Default;
	}
}

bool FView::HasI(uint32 Key) const
{
	if (D && D->Ints.Contains(Key))
	{
		return true;
	}
	switch (Key)
	{
	case 218103808u: case 218103809u: case STACK: case STACKMAX: case COVER: case SLOTS: case 218103824u: case 218103834u: case OVERLAY: case UNDERLAY:
	case 131u: case 91u: case 92u: case 10u:
		return true;
	default:
		return false;
	}
}

double FView::F(uint32 Key, double Default) const
{
	if (D)
	{
		if (const double* V = D->Floats.Find(Key))
		{
			return *V;
		}
	}
	if (Key == K_WORK && Item.Workmanship >= 0.0)
	{
		return Item.Workmanship;
	}
	return Default;
}

bool FView::HasF(uint32 Key) const
{
	return (D && D->Floats.Contains(Key)) || (Key == K_WORK && Item.Workmanship >= 0.0);
}

FString FView::S(uint32 Key) const
{
	const FString* V = D ? D->Strings.Find(Key) : nullptr;
	return V ? *V : FString();
}

TConstArrayView<int32> FView::SpellIds() const
{
	return D ? TConstArrayView<int32>(D->Spells) : TConstArrayView<int32>();
}

TConstArrayView<FString> FView::SpellNames() const
{
	return D ? TConstArrayView<FString>(D->SpellNames) : TConstArrayView<FString>();
}

// --- Classification ----------------------------------------------------------------------------------------------------------------------

bool IsWeapon(const FView& It) { return It.Class() == OC::MeleeWeapon || It.Class() == OC::MissileWeapon || It.Class() == OC::WandStaffOrb; }
bool IsCloak(const FView& It) { return It.Class() == OC::Clothing && It.I(SLOTS) == 0x8000000; }
bool IsArmorClothing(const FView& It) { return (It.Class() == OC::Armor || It.Class() == OC::Clothing) && !IsCloak(It); }
bool IsJewelry(const FView& It) { return It.Class() == OC::Jewelry; }
bool IsSummon(const FView& It) { return It.Class() == OC::Misc && It.I(91) == 50 && (Ends(It.Name(), TEXT("Essence")) || Has(It.Name(), TEXT("Essence ("))); }
bool IsAetheria(const FView& It) { return It.Name() == TEXT("Aetheria") || (It.I(SLOTS) & 0x70000000) != 0; }
bool IsRare(const FView& It) { return It.I(UNDERLAY) == 23308; }
bool IsSalvage(const FView& It) { return It.Class() == OC::Salvage; }
bool IsAmmo(const FView& It) { return It.Class() == OC::MissileWeapon && It.I(STACKMAX) > 0; }

int32 ArmorSlots(const FView& It)
{
	const int64 S = It.I(SLOTS), C = It.I(COVER);
	int32 R = 0;
	if ((S & 0x01) != 0 || (C & 0x4000) != 0) R |= 1;
	if ((S & 0x200) != 0 || (S & 0x02) != 0 || (C & 0x08) != 0 || (C & 0x400) != 0) R |= 2;
	if ((S & 0x400) != 0 || (S & 0x04) != 0 || (C & 0x10) != 0 || (C & 0x800) != 0) R |= 4;
	if ((S & 0x800) != 0 || (S & 0x08) != 0 || (C & 0x20) != 0 || (C & 0x1000) != 0) R |= 8;
	if ((S & 0x1000) != 0 || (S & 0x10) != 0 || (C & 0x40) != 0 || (C & 0x2000) != 0) R |= 16;
	if ((S & 0x20) != 0 || (C & 0x8000) != 0) R |= 32;
	if ((S & 0x2000) != 0 || (S & 0x40) != 0 || (C & 0x02) != 0 || (C & 0x100) != 0) R |= 64;
	if ((S & 0x4000) != 0 || (S & 0x80) != 0 || (C & 0x04) != 0 || (C & 0x200) != 0) R |= 128;
	if ((S & 0x100) != 0 || (C & 0x10000) != 0) R |= 256;
	return R;
}

TCHAR Category(const FView& It)
{
	if (IsWeapon(It) && !IsAmmo(It)) return 'W';
	if (IsClothing(It)) return 'C';
	if (IsArmorClothing(It)) return 'A';
	if (IsJewelry(It)) return 'J';
	if (IsCloak(It)) return 'K';
	if (IsSummon(It)) return 'S';
	if (IsAetheria(It)) return 'E';
	if (IsSalvage(It) || IsFoolproof(It)) return 'V';
	return 'O';
}

FString Col1(const FView& It)
{
	FString T = ItemSlotName(It);
	if (IsWeapon(It))
	{
		const FString E = ElementName(It);
		if (!E.IsEmpty() && E != T) T += TEXT(" ") + E;
	}
	else if (IsSummon(It))
	{
		T = SummonSpec(It);
	}
	return T;
}

FString Col2(const FView& It)
{
	if (IsWeapon(It)) return Imbues(It);
	if (IsCloak(It)) return CloakProc(It);
	if (IsArmorClothing(It) || IsJewelry(It)) return SetShort(It);
	if (IsSalvage(It)) return Named(PersonalUIGlobalInventoryData::SalvageTinkerSkills(), It.I(131), TEXT("Unknown Tink"));
	return FString();
}

TOptional<int32> WeaponOD(const FView& It)
{
	// Worn: the values include active buffs.
	if (It.Worn()) return {};
	int64 R = 0;
	if (It.Class() == OC::MeleeWeapon)
	{
		if (!It.HasI(K_MAXDMG)) return {};
		const double Mx = WMax(WSkill(It), WMastery(It), MultiStrike(It) ? 1 : 0, EMax::Dmg);
		if (Mx <= 0) return {};
		R = Round2(BuffedInt(It, K_MAXDMG) - Mx);
	}
	else if (It.Class() == OC::MissileWeapon)
	{
		const int64 M = WMastery(It);
		const double Arrow = M == 8 ? 40 : M == 9 ? 53 : M == 10 ? 42 : -1;
		if (Arrow < 0) return {};
		const int64 Sk = WSkill(It);
		const double Mod = WMax(Sk, M, 0, EMax::Mod);
		double Elem = WMax(Sk, M, 0, EMax::Elem);
		if (Elem <= 0) Elem = 22;
		const int64 DMod = Round2((It.F(K_DMGMOD, 1) - 1) * 100);
		const int64 Tinks = It.I(171);
		int64 Left = 10;
		if (It.F(K_WORK, -1) >= 0)
		{
			if (Tinks > 0) { Left -= Tinks; if (It.I(179) == 0) Left -= 1; }
			else Left -= 1;
		}
		else Left = 0;
		const double MaxMod = (Mod + 100 + 4 * Left) / 100;
		if (MaxMod <= 0) return {};
		double Dmg = BuffedInt(It, K_MAXDMG);
		if (Dmg <= 10) Dmg += 24;
		const double Calc = (1 + double(DMod + 4 * Left) / 100) * (double(It.I(204)) + Dmg + Arrow) / MaxMod;
		R = Round2(Calc - (Elem + 24 + Arrow));
	}
	else if (It.Class() == OC::WandStaffOrb)
	{
		double Vs = WMax(WSkill(It), WMastery(It), 0, EMax::Vs);
		if (Vs <= 0) Vs = 1.18;
		R = Round2((BuffedDbl(It, K_VSMON) - 1) * 100 - (Vs - 1) * 100);
	}
	else
	{
		return {};
	}
	if (R < -15 || R > 30) return {};
	return int32(R);
}

int32 WeaponAttack(const FView& It) { return int32(Round2((BuffedDbl(It, K_ATK, 1) - 1) * 100)); }
int32 WeaponMelee(const FView& It) { return int32(Round2((BuffedDbl(It, K_DEF, 1) - 1) * 100)); }

FString Col3(const FView& It)
{
	if (IsWeapon(It)) return WeaponInfo(It);
	if (IsSalvage(It)) { const double W = SalvageWork(It); return W > 0 ? FString::Printf(TEXT("Work %.2f"), W) : FString(); }
	if (It.Class() == OC::HealingKit) return HealingKitString(It);
	if (It.Class() == OC::ManaStone) return ManaStoneString(It);
	if (IsCloak(It) || IsAetheria(It)) return Ratings(It);
	if (IsSummon(It)) return SummonScores(It);
	if (IsArmorClothing(It) || IsJewelry(It)) return Ratings(It);
	return FString();
}

FString SpellsString(const FView& It)
{
	if (It.SpellNames().Num() == 0) return FString();
	// spell_list: with their ids when the counts agree; then by id, highest first.
	TArray<TPair<int32, FString>> List;
	const bool bIds = It.SpellNames().Num() == It.SpellIds().Num();
	for (int32 I = 0; I < It.SpellNames().Num(); ++I) List.Add({bIds ? It.SpellIds()[I] : 0, It.SpellNames()[I]});
	List.StableSort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key > B.Key; });
	const bool bLoot = It.I(131) != 0, bUnench = It.I(36) != 0;
	TArray<FString> Cantrips, Others;
	for (const TPair<int32, FString>& P : List)
	{
		if (ShowSpell(P.Value, bLoot, bUnench))
		{
			(Tier(P.Value) < 5 ? Cantrips : Others).Add(P.Value);
		}
	}
	Cantrips.StableSort([](const FString& A, const FString& B)
	{
		const int32 TA = Tier(A), TB = Tier(B);
		if (TA != TB) return TA < TB;
		return BaseName(A).ToLower() < BaseName(B).ToLower();
	});
	Cantrips.Append(Others);
	return Join(Distinct(Cantrips), TEXT(", "));
}

FString Col4(const FView& It)
{
	FString C;
	if (IsWeapon(It)) C = CantripsString(It);
	else if (IsCloak(It)) C = FString::Printf(TEXT("Level %lld, %s"), OverlayLevel(It), *SetFull(It));
	else if (IsAetheria(It))
	{
		TArray<FString> P;
		if (OverlayLevel(It) > 0) P.Add(TEXT("Level ") + Num(OverlayLevel(It)));
		if (!SetShort(It).IsEmpty()) P.Add(SetShort(It));
		const FString S = AetheriaSurge(It);
		if (!S.IsEmpty()) P.Add(S);
		C = Join(P, TEXT(", "));
	}
	else if (IsArmorClothing(It) || IsJewelry(It) || IsRare(It)) C = SpellsString(It);
	else if (IsSalvage(It)) C = Named(PersonalUIGlobalInventoryData::SalvageDescriptions(), It.I(131), FString());
	else C = It.S(16);
	TArray<FString> Parts;
	if (IsWeapon(It)) { const FString Sl = SlayerString(It); if (!Sl.IsEmpty()) Parts.Add(Sl); }
	if (!C.IsEmpty()) Parts.Add(C);
	const FString W = WieldString(It);
	if (!W.IsEmpty() && (IsSummon(It) || WieldName(It) != TEXT("Wield Lvl"))) Parts.Add(W);
	const FString T = TinksString(It);
	if (!T.IsEmpty()) Parts.Add(T);
	if (IsWeapon(It)) { const FString X = WeaponExtras(It); if (!X.IsEmpty()) Parts.Add(X); }
	return Join(Parts, TEXT(", "));
}

FString Description(const FView& It)
{
	TArray<FString> P;
	const auto Add = [&P](const FString& V) { if (!V.IsEmpty()) P.Add(V); };
	Add(FullName(It));
	const int64 M = It.I(353);
	if (M > 0) Add(Named(PersonalUIGlobalInventoryData::Masteries(), M, FString::Printf(TEXT("Unknown Mastery %lld"), M)));
	if (IsSummon(It)) Add(SummonScores(It));
	Add(SetFull(It));
	const FString R = Ratings(It);
	if (!R.IsEmpty()) Add(TEXT("[") + R + TEXT("]"));
	if (It.I(28) > 0) Add(TEXT("AL ") + Num(It.I(28)));
	Add(Imbues(It));
	Add(TinksString(It));
	Add(DamageString(It));
	Add(BonusesString(It));
	Add(SpellsString(It));
	Add(WieldString(It));
	Add(SummonReqs(It));
	if (It.I(109) > 0) Add(TEXT("Diff ") + Num(It.I(109)));
	if (IsSalvage(It))
	{
		const double W = SalvageWork(It);
		if (W > 0) Add(FString::Printf(TEXT("Work %.2f"), W));
	}
	else if (It.I(105) > 0 && It.I(171) != 10)
	{
		Add(TEXT("Craft ") + Num(It.I(105)));
	}
	Add(Protections(It));
	if (It.I(19) > 0) Add(TEXT("Value ") + Commas(It.I(19)));
	if (It.I(5) > 0) Add(TEXT("BU ") + Num(It.I(5)));
	if (It.Class() == OC::Misc && Has(It.Name(), TEXT("Keyring"))) Add(FString::Printf(TEXT("Keys: %lld, Uses: %lld"), It.I(193), It.I(92)));
	return Join(P, TEXT(", "));
}

FString Tags(const FView& It, TCHAR Cat, const FString& C1, const FString& C2)
{
	TArray<FString> T;
	const auto Add = [&T](const TCHAR* G, const FString& V) { T.Add(FString(G) + TEXT(":") + V); };
	if (Cat == 'W')
	{
		Add(TEXT("wt"), WeaponTag(WeaponType(It)));
		const FString L = C1.ToLower();
		static const TCHAR* const Elements[][3] = {{TEXT("Bludge"), TEXT("bludge"), nullptr}, {TEXT("Pierce"), TEXT("pierce"), nullptr}, {TEXT("Slash"), TEXT("slash"), nullptr},
			{TEXT("Lightning"), TEXT("lightning"), TEXT("storm")}, {TEXT("Acid"), TEXT("acid"), nullptr}, {TEXT("Fire"), TEXT("fire"), TEXT("flame")},
			{TEXT("Cold"), TEXT("cold"), TEXT("frost")}, {TEXT("Nether"), TEXT("nether"), TEXT("void")}};
		for (const auto& E : Elements)
		{
			if (Has(L, E[1]) || (E[2] && Has(L, E[2]))) Add(TEXT("el"), E[0]);
		}
	}
	else if (Cat == 'A')
	{
		const int32 M = ArmorSlots(It);
		static const TPair<int32, const TCHAR*> Parts[] = {{1, TEXT("Head")}, {2, TEXT("Chest")}, {4, TEXT("Abdomen")}, {8, TEXT("UArm")}, {16, TEXT("LArm")},
			{32, TEXT("Hands")}, {64, TEXT("ULeg")}, {128, TEXT("LLeg")}, {256, TEXT("Feet")}};
		for (const TPair<int32, const TCHAR*>& P : Parts) if ((M & P.Key) != 0) Add(TEXT("as"), P.Value);
		if ((It.D && It.D->Ints.Contains(265)) || It.Identified()) Add(TEXT("st"), SetTag(It.I(265)));
	}
	else if (Cat == 'C')
	{
		const FString G = SlotName(It);
		if (G == TEXT("Shirt") || G == TEXT("Pants"))
		{
			Add(TEXT("cl"), G);
			const int32 Need = G == TEXT("Shirt") ? (2 | 8 | 16) : (4 | 64 | 128);
			Add(TEXT("cv"), (ArmorSlots(It) & Need) == Need ? TEXT("Full coverage") : TEXT("Partial coverage"));
		}
	}
	else if (Cat == 'J')
	{
		if (IsImbued(It)) Add(TEXT("ji"), TEXT("Imbued"));
		else if (It.Identified()) Add(TEXT("ji"), TEXT("Not Imbued"));
		const FString S = SlotName(It);
		if (S == TEXT("Necklace") || S == TEXT("Trinket") || S == TEXT("Bracelet") || S == TEXT("Ring")) Add(TEXT("js"), S);
	}
	else if (Cat == 'K')
	{
		const int64 Lv = OverlayLevel(It);
		Add(TEXT("kl"), Lv >= 1 && Lv <= 5 ? Num(Lv) : FString(TEXT("Other")));
		Add(TEXT("kp"), CloakProcTag(C2));
	}
	else if (Cat == 'V')
	{
		Add(TEXT("sv"), SalvageTag(Material(It)));
	}
	else if (Cat == 'O')
	{
		Add(TEXT("oc"), IsRare(It) ? FString(TEXT("Rare")) : OtherTag(It.Class()));
	}
	else if (Cat == 'S')
	{
		const FString S = SummonSpec(It);
		Add(TEXT("sm"), S == TEXT("Naturalist") || S == TEXT("Necromancer") || S == TEXT("Primalist") ? S : FString(TEXT("Other")));
	}
	else if (Cat == 'E')
	{
		const int64 Lv = OverlayLevel(It);
		if (Lv >= 1 && Lv <= 5) Add(TEXT("al"), Num(Lv));
		const FString C = AetheriaColor(It);
		if (!C.IsEmpty()) Add(TEXT("ac"), C);
		const FString S = SetShort(It);
		if (!S.IsEmpty()) Add(TEXT("ag"), S);
		const FString U = AetheriaSurge(It);
		if (!U.IsEmpty()) Add(TEXT("au"), U);
	}
	return TEXT("|") + Join(T, TEXT("|")) + TEXT("|");
}

bool Doubles(TCHAR Cat, const FString& C4, const FString& Combined)
{
	if (Cat == 'W')
	{
		int32 Leg = 0, Epic = 0;
		for (const FString& N : SpellNamesOf(C4))
		{
			const bool L = Starts(N, TEXT("Legendary ")), E = Starts(N, TEXT("Epic "));
			if (L || E)
			{
				const FString B = N.Mid(L ? 10 : 5).ToLower();
				if (B == TEXT("blood thirst") || B == TEXT("defender") || B == TEXT("heart seeker") || B == TEXT("spirit drinker"))
				{
					(L ? Leg : Epic) += 1;
				}
			}
		}
		if (Leg > 0) return Leg >= 2;
		return Epic >= 2;
	}
	const FString L = Combined.ToLower();
	const int32 Leg = CountWord(L, TEXT("legendary"));
	if (Leg >= 2) return true;
	if (Leg > 0) return false;
	const int32 Epic = CountWord(L, TEXT("epic"));
	if (Epic >= 2) return true;
	if (Epic > 0) return false;
	return CountWord(L, TEXT("major")) >= 2;
}

EListing Listing(const FView& It)
{
	if (It.Class() == OC::Container) return EListing::None;
	if (NeedsNoAppraisal(It)) return EListing::Full;
	if (IsAmmo(It)) return EListing::None;
	if (It.Identified()) return EListing::Full;
	if (It.Class() == OC::Misc && !(IsSummon(It) || IsAetheria(It) || IsFoolproof(It))) return EListing::None;
	return EListing::Stub;
}

// --- Rows ----------------------------------------------------------------------------------------------------------------------------------

FString FRow::CharacterText() const
{
	if (!Storage.IsEmpty()) return FString::Printf(TEXT("%s (%s)"), *Character, *Storage);
	return bWorn ? Character + TEXT(" (worn)") : Character;
}

bool BuildRow(const FItem& Item, const FString& Character, const FString& Storage, FRow& Out)
{
	const FView It(Item);
	const EListing L = Listing(It);
	if (L == EListing::None)
	{
		return false;
	}
	Out = FRow();
	Out.Guid = Item.Guid;
	Out.Character = Character;
	Out.Storage = Storage;
	Out.bWorn = It.Worn();
	Out.Cat = Category(It);
	Out.Icon = Item.Icon;
	Out.Overlay = Item.Overlay;
	Out.Underlay = Item.Underlay;
	Out.Effects = Item.Effects;
	Out.ItemType = Item.ItemType;
	Out.Stack = Item.Stack;
	if (L == EListing::Stub)
	{
		Out.bStub = true;
		Out.Name = WithCount(It, It.Name());
		Out.Type = Col1(It);
		Out.DescriptionText = It.Name() + TEXT(" (details unavailable)");
		Out.Tags = Tags(It, Out.Cat, Out.Type, FString());
	}
	else
	{
		Out.Name = WithCount(It, FullName(It));
		Out.Type = Col1(It);
		Out.Effect = Col2(It);
		Out.Info = Col3(It);
		Out.Details = Col4(It);
		Out.Tags = Tags(It, Out.Cat, Out.Type, Out.Effect);
		if (IsSalvage(It))
		{
			Out.Work = int32(FMath::FloorToDouble(SalvageWork(It) * 100 + 0.5));
			Out.OD = Out.Attack = Out.Melee = Out.Work;
		}
		else
		{
			Out.Work = int32(It.I(105));
			if (IsWeapon(It))
			{
				Out.OD = WeaponOD(It);
				Out.Attack = WeaponAttack(It);
				Out.Melee = WeaponMelee(It);
			}
		}
		Out.bDouble = Doubles(Out.Cat, Out.Details, Out.Name + TEXT(" ") + Out.Type + TEXT(" ") + Out.Effect + TEXT(" ") + Out.Info + TEXT(" ") + Out.Details);
		Out.DescriptionText = Description(It);
	}
	Out.Search = (Out.Name + TEXT(" ") + Out.Type + TEXT(" ") + Out.Details + TEXT(" ") + Out.Effect + TEXT(" ") + Out.Info + TEXT(" ") + Out.Character).ToLower();
	return true;
}

// --- The filter ------------------------------------------------------------------------------------------------------------------------------

FQuery ParseText(const FString& Text)
{
	FQuery Q;
	FString Unq;
	for (int32 I = 0; I < Text.Len();)
	{
		if (Text[I] == TEXT('"'))
		{
			int32 J = I + 1;
			while (J < Text.Len() && Text[J] != TEXT('"')) ++J;
			if (J >= Text.Len())
			{
				Q = FQuery();
				Q.Error = TEXT("Close the quoted search phrase.");
				return Q;
			}
			const FString Ph = Text.Mid(I + 1, J - I - 1).ToLower();
			if (!Ph.IsEmpty()) Q.Phrases.Add(Ph);
			Unq.AppendChar(TEXT('\1'));
			I = J + 1;
		}
		else
		{
			Unq.AppendChar(Text[I]);
			++I;
		}
	}
	// Words split on spaces and the phrases' places.
	TArray<FString> Words;
	FString Cur;
	const auto Flush = [&] { if (!Cur.IsEmpty()) { Words.Add(Cur.ToLower()); Cur.Reset(); } };
	for (const TCHAR C : Unq)
	{
		if (C == TEXT(' ') || C == TEXT('\t')) Flush();
		else if (C == TEXT('\1')) { Flush(); Words.Add(TEXT("\1")); }
		else Cur.AppendChar(C);
	}
	Flush();
	for (int32 K = 0; K < Words.Num(); ++K)
	{
		const FString& W = Words[K];
		if (W == TEXT("\1")) continue;
		const FString* Nx = Words.IsValidIndex(K + 1) ? &Words[K + 1] : nullptr;
		if (Nx && *Nx != TEXT("\1") && (W == TEXT("legendary") || W == TEXT("epic") || W == TEXT("major") || W == TEXT("minor")))
		{
			// "Legendary X" is kept as a phrase.
			Q.Phrases.Add(W + TEXT(" ") + *Nx);
			++K;
			continue;
		}
		int32 Star = INDEX_NONE;
		for (int32 P = W.Len() - 1; P >= 1; --P)
		{
			if (W[P] == TEXT('*')) { Star = P; break; }
		}
		const FString After = Star != INDEX_NONE ? W.Mid(Star + 1) : FString();
		if (Star != INDEX_NONE && !After.IsEmpty() && After.IsNumeric() && !After.Contains(TEXT(".")) && !After.Contains(TEXT("-")) && FCString::Atoi(*After) > 0)
		{
			Q.Terms.Add({W.Left(Star), FCString::Atoi(*After)});
		}
		else
		{
			Q.Terms.Add({W, 1});
		}
	}
	return Q;
}

TCHAR CategoryLetter(int32 Index)
{
	static const TCHAR Letters[NumCategories] = {'W', 'A', 'C', 'J', 'K', 'S', 'E', 'V', 'O'};
	return Letters[FMath::Clamp(Index, 0, NumCategories - 1)];
}

const TCHAR* CategoryLabel(int32 Index)
{
	static const TCHAR* const Labels[NumCategories] = {TEXT("Weapons"), TEXT("Armor"), TEXT("Clothing"), TEXT("Jewelry"), TEXT("Cloaks"), TEXT("Summons"),
		TEXT("Aetheria"), TEXT("Salvage"), TEXT("Others")};
	return Labels[FMath::Clamp(Index, 0, NumCategories - 1)];
}

int32 CategoryIndex(TCHAR Cat)
{
	for (int32 I = 0; I < NumCategories; ++I) if (CategoryLetter(I) == Cat) return I;
	return INDEX_NONE;
}

const TArray<TArray<FSub>>& SubGroups(TCHAR Cat)
{
	static const TMap<TCHAR, TArray<TArray<FSub>>> Subs = []
	{
		const auto L = [](const TCHAR* G, std::initializer_list<TPair<const TCHAR*, const TCHAR*>> List)
		{
			TArray<FSub> Out;
			for (const TPair<const TCHAR*, const TCHAR*>& V : List) Out.Add({G, V.Key, V.Value ? V.Value : V.Key});
			return Out;
		};
		TMap<TCHAR, TArray<TArray<FSub>>> M;
		M.Add('W', {L(TEXT("wt"), {{TEXT("HW"), nullptr}, {TEXT("FW"), nullptr}, {TEXT("LW"), nullptr}, {TEXT("2H"), nullptr}, {TEXT("Bow"), nullptr}, {TEXT("XBow"), nullptr},
			{TEXT("TW"), nullptr}, {TEXT("War"), nullptr}, {TEXT("Void"), nullptr}, {TEXT("Other"), nullptr}}),
			L(TEXT("el"), {{TEXT("Bludge"), nullptr}, {TEXT("Pierce"), nullptr}, {TEXT("Slash"), nullptr}, {TEXT("Lightning"), nullptr}, {TEXT("Acid"), nullptr}, {TEXT("Fire"), nullptr},
			{TEXT("Cold"), nullptr}, {TEXT("Nether"), nullptr}})});
		M.Add('A', {L(TEXT("as"), {{TEXT("Head"), nullptr}, {TEXT("Chest"), nullptr}, {TEXT("Abdomen"), nullptr}, {TEXT("UArm"), nullptr}, {TEXT("LArm"), nullptr},
			{TEXT("Hands"), nullptr}, {TEXT("ULeg"), nullptr}, {TEXT("LLeg"), nullptr}, {TEXT("Feet"), nullptr}}),
			L(TEXT("st"), {{TEXT("No Set"), nullptr}, {TEXT("Adept"), nullptr}, {TEXT("Defender"), nullptr}, {TEXT("Dextrous"), TEXT("Dexterous")}, {TEXT("Hearty"), nullptr},
			{TEXT("Wise"), nullptr}, {TEXT("Other"), nullptr}})});
		M.Add('C', {L(TEXT("cl"), {{TEXT("Shirt"), nullptr}, {TEXT("Pants"), nullptr}}), L(TEXT("cv"), {{TEXT("Full coverage"), nullptr}, {TEXT("Partial coverage"), nullptr}})});
		M.Add('J', {L(TEXT("js"), {{TEXT("Necklace"), nullptr}, {TEXT("Trinket"), nullptr}, {TEXT("Bracelet"), nullptr}, {TEXT("Ring"), nullptr}}),
			L(TEXT("ji"), {{TEXT("Imbued"), nullptr}, {TEXT("Not Imbued"), nullptr}})});
		M.Add('K', {L(TEXT("kl"), {{TEXT("1"), nullptr}, {TEXT("2"), nullptr}, {TEXT("3"), nullptr}, {TEXT("4"), nullptr}, {TEXT("5"), nullptr}, {TEXT("Other"), nullptr}}),
			L(TEXT("kp"), {{TEXT("-200"), nullptr}, {TEXT("CiS"), nullptr}, {TEXT("Melee"), nullptr}, {TEXT("Missile"), nullptr}, {TEXT("Magic"), nullptr}, {TEXT("AoE"), nullptr},
			{TEXT("Other"), nullptr}})});
		M.Add('V', {L(TEXT("sv"), {{TEXT("Iron"), nullptr}, {TEXT("Granite"), nullptr}, {TEXT("Mahogany"), nullptr}, {TEXT("Green Garnet"), nullptr}, {TEXT("Velvet"), nullptr},
			{TEXT("Brass"), nullptr}, {TEXT("Steel"), nullptr}, {TEXT("Rends"), nullptr}, {TEXT("Imbues"), nullptr}, {TEXT("Other"), nullptr}})});
		M.Add('O', {L(TEXT("oc"), {{TEXT("Alchemy"), nullptr}, {TEXT("Component"), nullptr}, {TEXT("Cooking"), nullptr}, {TEXT("Food"), nullptr}, {TEXT("Gem"), nullptr},
			{TEXT("HealingKit"), nullptr}, {TEXT("Key"), nullptr}, {TEXT("Lockpick"), nullptr}, {TEXT("ManaStone"), nullptr}, {TEXT("Misc"), nullptr}, {TEXT("Rare"), nullptr},
			{TEXT("Other"), nullptr}})});
		M.Add('S', {L(TEXT("sm"), {{TEXT("Naturalist"), nullptr}, {TEXT("Necromancer"), nullptr}, {TEXT("Primalist"), nullptr}, {TEXT("Other"), nullptr}})});
		M.Add('E', {L(TEXT("al"), {{TEXT("1"), nullptr}, {TEXT("2"), nullptr}, {TEXT("3"), nullptr}, {TEXT("4"), nullptr}, {TEXT("5"), nullptr}}),
			L(TEXT("ac"), {{TEXT("Blue"), nullptr}, {TEXT("Yellow"), nullptr}, {TEXT("Red"), nullptr}}),
			L(TEXT("ag"), {{TEXT("Defense"), nullptr}, {TEXT("Destruction"), nullptr}, {TEXT("Fury"), nullptr}, {TEXT("Growth"), nullptr}, {TEXT("Vigor"), nullptr}}),
			L(TEXT("au"), {{TEXT("Affliction"), nullptr}, {TEXT("Destruction"), TEXT("Destruction Surge")}, {TEXT("Festering"), nullptr}, {TEXT("Protection"), nullptr},
			{TEXT("Regeneration"), nullptr}})});
		return M;
	}();
	static const TArray<TArray<FSub>> None;
	const TArray<TArray<FSub>>* Found = Subs.Find(Cat);
	return Found ? *Found : None;
}

FString SubKey(const FSub& Sub)
{
	return FString(Sub.Group) + TEXT(":") + Sub.Tag;
}

bool Matches(const FRow& Row, const FFilter& Filter, const FQuery& Query)
{
	if (!Query.Error.IsEmpty()) return false;
	if (Row.bWorn && !Filter.bWorn) return false;
	if (Filter.bDoubles && !Row.bDouble) return false;
	if (Filter.Category != INDEX_NONE)
	{
		const TCHAR Cat = CategoryLetter(Filter.Category);
		if (Row.Cat != Cat) return false;
		// Each sub-filter group with a box ticked: one of its ticked boxes.
		for (const TArray<FSub>& Group : SubGroups(Cat))
		{
			bool bAny = false, bOk = false;
			for (const FSub& S : Group)
			{
				const FString Key = SubKey(S);
				if (Filter.Subs.Contains(Key))
				{
					bAny = true;
					if (Row.Tags.Contains(TEXT("|") + Key + TEXT("|"), ESearchCase::CaseSensitive)) bOk = true;
				}
			}
			if (bAny && !bOk) return false;
		}
	}
	for (const FString& Ph : Query.Phrases) if (!Row.Search.Contains(Ph, ESearchCase::CaseSensitive)) return false;
	for (const TPair<FString, int32>& T : Query.Terms)
	{
		if (!Row.Search.Contains(T.Key, ESearchCase::CaseSensitive)) return false;
		// word*2: (?:word.*){2}, the word at least twice, not overlapping.
		if (T.Value > 1 && CountWord(Row.Search, T.Key) < T.Value) return false;
	}
	return true;
}

// --- The sort ----------------------------------------------------------------------------------------------------------------------------------

const TCHAR* ColumnLabel(EColumn Column)
{
	static const TCHAR* const Labels[NumColumns] = {TEXT("Character"), TEXT("Item Name"), TEXT("Type"), TEXT("Effect"), TEXT("Info"), TEXT("Details")};
	return Labels[FMath::Clamp(int32(Column), 0, NumColumns - 1)];
}

namespace
{
	const TCHAR* ColumnCode(EColumn Column)
	{
		static const TCHAR* const Codes[NumColumns] = {TEXT("ch"), TEXT("n"), TEXT("a"), TEXT("b"), TEXT("c"), TEXT("d")};
		return Codes[int32(Column)];
	}
}

FSort NextSort(const FSort& S, EColumn Column, bool bWeaponsListed)
{
	if (Column == EColumn::Character) return S == TEXT("ch+") ? TEXT("ch-") : TEXT("ch+");
	if (Column == EColumn::Info)
	{
		if (bWeaponsListed) return S == TEXT("co-") ? TEXT("ca-") : S == TEXT("ca-") ? TEXT("cm-") : S == TEXT("cm-") ? TEXT("cw-") : TEXT("co-");
		return S == TEXT("c+") ? TEXT("c-") : TEXT("c+");
	}
	const FString Col = ColumnCode(Column);
	return S == Col + TEXT("+") ? Col + TEXT("-") : Col + TEXT("+");
}

EColumn SortedColumn(const FSort& Sort, bool& bAscending)
{
	bAscending = !Sort.EndsWith(TEXT("-"));
	if (Sort == TEXT("cur") || Sort.StartsWith(TEXT("ch"))) return EColumn::Character;
	switch (Sort.IsEmpty() ? TEXT('c') : Sort[0])
	{
	case 'n': return EColumn::Name;
	case 'a': return EColumn::Type;
	case 'b': return EColumn::Effect;
	case 'c': return EColumn::Info;
	default: return EColumn::Details;
	}
}

TArray<int32> Order(const TArray<FRow>& Rows, const FSort& Sort, const FString& Me)
{
	// sort_key (main.lua 1265): a group of two characters (empty last, then the category) and a text, made unique by the character
	// and the item; descending keeps the groups in order and reverses each.
	TArray<FString> Keys;
	Keys.SetNum(Rows.Num());
	const FString Col = Sort.Left(1);
	const bool bNum = Sort == TEXT("co-") || Sort == TEXT("ca-") || Sort == TEXT("cm-") || Sort == TEXT("cw-");
	const auto Pad = [](int64 N) { return FString::Printf(TEXT("%09lld"), FMath::Clamp<int64>(N, 0, 999999999)); };
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const FRow& R = Rows[I];
		const FString Ln = R.Name.ToLower(), Lch = R.Character.ToLower();
		FString Grp, Key;
		if (Sort == TEXT("cur")) { Grp = R.Character == Me ? TEXT("00") : TEXT("10"); Key = Lch + TEXT("\1") + Ln; }
		else if (Sort == TEXT("ch+") || Sort == TEXT("ch-")) { Grp = TEXT("00"); Key = Lch + TEXT("\1") + Ln; }
		else if (Sort == TEXT("n+") || Sort == TEXT("n-")) { Grp = TEXT("00"); Key = Ln; }
		else if (Sort == TEXT("a+") || Sort == TEXT("a-")) { Grp = R.Type.IsEmpty() ? TEXT("10") : TEXT("00"); Key = R.Type.ToLower() + TEXT("\1") + Ln; }
		else
		{
			const FString V = (Col == TEXT("b") ? R.Effect : Col == TEXT("c") ? R.Info : R.Details).ToLower();
			Grp = FString::Printf(TEXT("%s%d"), V.IsEmpty() ? TEXT("1") : TEXT("0"), CatOrder(R.Cat));
			if (bNum)
			{
				const TOptional<int32>& X = Sort == TEXT("co-") ? R.OD : Sort == TEXT("ca-") ? R.Attack : Sort == TEXT("cm-") ? R.Melee : R.Work;
				Key = Pad((X.IsSet() ? int64(X.GetValue()) : -1000) + 1000) + TEXT("\1") + V + TEXT("\1") + Ln;
			}
			else
			{
				Key = V + TEXT("\1") + Ln;
			}
		}
		// The storage after the character keeps an item in a storage apart from a carried one of the same id.
		Keys[I] = Grp + TEXT("\2") + Key + TEXT("\1") + Lch + TEXT("\1") + R.Storage.ToLower() + TEXT("\1") + FString::FromInt(R.Guid);
	}
	TArray<int32> Out;
	Out.Reserve(Rows.Num());
	for (int32 I = 0; I < Rows.Num(); ++I) Out.Add(I);
	// Ordinal compare (Lua compares bytes): FString's < ignores case, so compare the characters.
	Out.StableSort([&Keys](int32 A, int32 B) { return FCString::Strcmp(*Keys[A], *Keys[B]) < 0; });
	if (Sort.EndsWith(TEXT("-")))
	{
		TArray<int32> Desc;
		Desc.Reserve(Out.Num());
		for (int32 Start = 0; Start < Out.Num();)
		{
			int32 End = Start;
			while (End + 1 < Out.Num() && Keys[Out[End + 1]].Left(2) == Keys[Out[Start]].Left(2)) ++End;
			for (int32 K = End; K >= Start; --K) Desc.Add(Out[K]);
			Start = End + 1;
		}
		return Desc;
	}
	return Out;
}

FString Commas(int64 N)
{
	const FString S = FString::Printf(TEXT("%lld"), N < 0 ? -N : N);
	FString Out;
	for (int32 I = 0; I < S.Len(); ++I)
	{
		if (I > 0 && (S.Len() - I) % 3 == 0) Out.AppendChar(TEXT(','));
		Out.AppendChar(S[I]);
	}
	return N < 0 ? TEXT("-") + Out : Out;
}

FString CountText(int32 MatchCount, int32 Total, int32 Characters)
{
	if (MatchCount == Total)
	{
		return FString::Printf(TEXT("%s %s on %d %s"), *Commas(Total), Total == 1 ? TEXT("item") : TEXT("items"), Characters, Characters == 1 ? TEXT("character") : TEXT("characters"));
	}
	return FString::Printf(TEXT("%s of %s items"), *Commas(MatchCount), *Commas(Total));
}

FString ExportJson(const FString& Server, int64 Saved, const TArray<const FRow*>& Rows)
{
	FString Text;
	const TSharedRef<TJsonWriter<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>> W = TJsonWriterFactory<TCHAR, TPrettyJsonPrintPolicy<TCHAR>>::Create(&Text);
	W->WriteObjectStart();
	W->WriteValue(TEXT("server"), Server);
	W->WriteValue(TEXT("saved"), Saved);
	W->WriteValue(TEXT("count"), Rows.Num());
	W->WriteArrayStart(TEXT("items"));
	for (const FRow* R : Rows)
	{
		W->WriteObjectStart();
		W->WriteValue(TEXT("character"), R->Storage.IsEmpty() ? R->Character : R->CharacterText());
		W->WriteValue(TEXT("worn"), R->bWorn);
		W->WriteValue(TEXT("name"), R->Name);
		W->WriteValue(TEXT("type"), R->Type);
		W->WriteValue(TEXT("effect"), R->Effect);
		W->WriteValue(TEXT("info"), R->Info);
		W->WriteValue(TEXT("details"), R->Details);
		W->WriteValue(TEXT("description"), R->DescriptionText);
		W->WriteObjectEnd();
	}
	W->WriteArrayEnd();
	W->WriteObjectEnd();
	W->Close();
	return Text;
}

TArray<FString> ChatLines(const FRow& Row, const FString& Me)
{
	FString Text = Row.DescriptionText + (Row.Character != Me ? FString::Printf(TEXT(" (Last on %s)"), *Row.Character) : FString());
	TArray<FString> Out;
	while (!Text.IsEmpty() && Out.Num() < 3)
	{
		FString Part = Text;
		if (Part.Len() > 480)
		{
			int32 Cut = 0;
			// The last ", " that ends by the 480th character.
			for (int32 J = 479; J >= 1; --J)
			{
				if (Text[J - 1] == TEXT(',') && Text[J] == TEXT(' ')) { Cut = J; break; }
			}
			if (Cut > 0) { Part = Text.Left(Cut - 1); Text = Text.Mid(Cut + 1); }
			else { Part = Text.Left(480); Text = Text.Mid(480); }
		}
		else
		{
			Text.Reset();
		}
		Out.Add(Part);
	}
	return Out;
}
}
