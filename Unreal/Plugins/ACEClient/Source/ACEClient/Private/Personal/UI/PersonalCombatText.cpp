#include "Personal/UI/PersonalCombatText.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIShortcutElements.h"
#include "ACEClientSubsystem.h"
#include "ACEPlayerController.h"
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Internationalization/Regex.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/OutputDevice.h"
#include "Protocol/ACECombatChat.h"

namespace PersonalCombatTextData
{
	using namespace PersonalCombatText;

	/** Exact mode: a line of the player's waiting for its 0xF7D2. */
	struct FWaiting
	{
		FString Name;
		int32 Amount = 0;
		FString Text;
		EStyle Style = EStyle::Damage;
		ESource Source = ESource::Cast;
		double At = 0.0;
	};

	/** Exact mode: a 0xF7D2 (a loss of health) waiting for its line. */
	struct FFeedback
	{
		int32 Guid = 0;
		int32 Amount = 0;
		double At = 0.0;
	};

	/** Selected mode: a harmful spell sent (Target 0: untargeted). */
	struct FCast
	{
		int32 Target = 0;
		int32 Spell = 0;
		double At = 0.0;
		bool bSingle = false;
		/** Its line came (or, for a multi-target spell, never counts as come). */
		bool bAnswered = false;
	};

	struct FState
	{
		TOptional<bool> TestNewInterface;
		TOptional<FTuning> Tuning;
		TArray<FEntry> Entries;
		int64 NextSerial = 1;
		TFunction<void()> AddedHook;
		TFunction<void(const FEntry&)> AddedSink;
		TFunction<TArray<FCandidate>(const FString&)> CandidateSource;
		TFunction<int32()> SelectedSource;
		TFunction<bool(int32)> SingleSource;
		TOptional<uint32> TestCapabilities;
		TOptional<EMode> ModeOverride;
		/** The name of the physical hit whose chat line came just before its event (a hit for 0 is not an evade). */
		FString PendingHit;
		TArray<FWaiting> Waiting;
		TArray<FFeedback> Feedback;
		TArray<FCast> Casts;
		/** The monster the last melee or missile attack was sent at. */
		int32 LastPhysicalTarget = 0;
		TWeakPtr<FACESession> Session;
		FDelegateHandle ChatHandle;
		FDelegateHandle FeedbackHandle;
		FDelegateHandle HealthHandle;
		int32 SeenTeleport = -1;
		bool bLoggedState = false;
		bool bLastInEffect = false;
		/** The subscription bits asked for in this session. */
		uint32 Asked = 0;
		TWeakPtr<FACESession> AskedSession;
		/** The login line: written once per session in the world. */
		TWeakPtr<FACESession> PlacementSession;
		bool bLoggedPlacement = false;
		double InWorldSince = -1.0;
		FCounts Counts;
		/** The kept places above monsters (kill fix). */
		TMap<int32, FVector> Places;
		TFunction<TOptional<FVector>(int32)> PlaceHook;
		TFunction<TOptional<FVector>(int32)> PlaceTestSource;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Log(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: combat text: %s"), *Line);
	}

	/** The test log's switch (off at start; Reset leaves it as it is). */
	bool bTestLog = false;

	/** A line for each event: only while the test log is on. */
	void TestLog(const FString& Line)
	{
		if (bTestLog)
		{
			Log(Line);
		}
	}

	/**
	 * The console's fill and frames (pre-merge, the cost of the shading): until FillUntil, MaxPerTarget entries are kept on each of the
	 * places (made-up targets, no monster), one added per place and tick as they expire; frames: each frame's time while recording.
	 */
	struct FFill
	{
		TArray<TPair<int32, FVector>> Places;
		double Start = 0.0;
		double Until = 0.0;
		int32 Min = MAX_int32;
		int32 Max = 0;
		/** Ticks counted (from 1 s after the start) and those with every entry the limits allow. */
		int32 Ticks = 0;
		int32 Full = 0;
	};
	FFill Fill;
	struct FFrames
	{
		FDelegateHandle Handle;
		double Last = 0.0;
		TArray<double> Ms;
	};
	FFrames Frames;

	void EndFill()
	{
		if (!Fill.Places.IsEmpty())
		{
			Log(FString::Printf(TEXT("fill ended: %d to %d entries from 1 s after the start, %d in %d of %d ticks"), Fill.Min == MAX_int32 ? 0 : Fill.Min, Fill.Max,
				MaxTotal, Fill.Full, Fill.Ticks));
		}
		Fill = FFill();
	}

	void TickFill(double Now)
	{
		if (Fill.Places.IsEmpty())
		{
			return;
		}
		if (Now >= Fill.Until)
		{
			EndFill();
			return;
		}
		// Most of them numbers, a critical hit and a word, as in a fight.
		static const TCHAR* const Texts[] = {TEXT("98"), TEXT("412"), TEXT("127"), TEXT("253"), TEXT("Evade"), TEXT("61")};
		static const EStyle Styles[] = {EStyle::Damage, EStyle::Critical, EStyle::Damage, EStyle::Damage, EStyle::Word, EStyle::Damage};
		Expire(Now);
		for (const TPair<int32, FVector>& Place : Fill.Places)
		{
			State().Places.Add(Place.Key, Place.Value);
			const int32 Guid = Place.Key;
			const int32 Mine = State().Entries.FilterByPredicate([Guid](const FEntry& E) { return E.Target == Guid; }).Num();
			if (Mine < MaxPerTarget)
			{
				const int32 K = int32(State().NextSerial % 6);
				Add(Guid, Texts[K], Styles[K]);
			}
		}
		if (Now - Fill.Start >= 1.0)
		{
			Fill.Min = FMath::Min(Fill.Min, State().Entries.Num());
			Fill.Max = FMath::Max(Fill.Max, State().Entries.Num());
			++Fill.Ticks;
			Fill.Full += State().Entries.Num() >= MaxTotal ? 1 : 0;
		}
	}

	const TCHAR* TuningKey(const FString& Verb)
	{
		if (Verb == TEXT("rise")) return TEXT("CombatTextRise");
		if (Verb == TEXT("time")) return TEXT("CombatTextTime");
		if (Verb == TEXT("fade")) return TEXT("CombatTextFade");
		if (Verb == TEXT("size")) return TEXT("CombatTextSize");
		if (Verb == TEXT("crit")) return TEXT("CombatTextCrit");
		return nullptr;
	}

	float* TuningField(FTuning& T, const FString& Verb)
	{
		if (Verb == TEXT("rise")) return &T.RisePx;
		if (Verb == TEXT("time")) return &T.TimeS;
		if (Verb == TEXT("fade")) return &T.FadeS;
		if (Verb == TEXT("size")) return &T.SizePx;
		if (Verb == TEXT("crit")) return &T.CritPx;
		return nullptr;
	}

	const TCHAR* const TuningVerbs[] = {TEXT("rise"), TEXT("time"), TEXT("fade"), TEXT("size"), TEXT("crit")};

	bool InRange(const FString& Verb, float V)
	{
		if (!FMath::IsFinite(V)) return false;
		if (Verb == TEXT("rise")) return V >= 0.f && V <= 600.f;
		if (Verb == TEXT("time")) return V >= .2f && V <= 10.f;
		if (Verb == TEXT("fade")) return V >= 0.f && V <= 10.f;
		return V >= 6.f && V <= 120.f; // size, crit
	}

	TSharedPtr<FACESession> LiveSession()
	{
		UACEClientSubsystem* C = PersonalCreatureWatch::Client();
		return C ? C->GetSession() : nullptr;
	}

	/** The game's monsters of a name within 50 m: creatures, not players, not pets, not corpses (a dying one still takes its last number). */
	TArray<FCandidate> GameCandidates(const FString& Name)
	{
		TArray<FCandidate> Out;
		const TSharedPtr<FACESession> Live = LiveSession();
		if (!Live)
		{
			return Out;
		}
		const int32 Player = Live->GetPlayerGuid();
		const FVector Me = Live->GetPlayerPosition().ToUnrealLocation(1.f);
		for (const TPair<int32, FACEWorldObject>& Pair : Live->GetWorldObjects())
		{
			const FACEWorldObject& O = Pair.Value;
			if (O.Guid == 0 || O.Guid == Player || (O.ItemType & ACEItemType::Creature) == 0 || O.bIsPlayer || O.PetOwnerId != 0 || O.IsCorpse()
				|| !O.bHasPosition || O.ContainerId != 0 || !O.Name.Equals(Name, ESearchCase::CaseSensitive))
			{
				continue;
			}
			const float Distance = float(FVector::Dist(O.Position.ToUnrealLocation(1.f), Me));
			if (Distance <= MaxDistanceM)
			{
				Out.Add({O.Guid, Distance});
			}
		}
		return Out;
	}

	TArray<FCandidate> CandidatesOf(const FString& Name)
	{
		return State().CandidateSource ? State().CandidateSource(Name) : GameCandidates(Name);
	}

	int32 SelectedGuid()
	{
		if (State().SelectedSource)
		{
			return State().SelectedSource();
		}
		UACEClientSubsystem* C = PersonalCreatureWatch::Client();
		return C && C->GetSelectedObject().bValid ? C->GetSelectedObject().Guid : 0;
	}

	bool Contains(const TArray<FCandidate>& Candidates, int32 Guid)
	{
		return Guid != 0 && Candidates.ContainsByPredicate([Guid](const FCandidate& C) { return C.Guid == Guid; });
	}

	const TCHAR* SourceName(ESource Source)
	{
		switch (Source)
		{
		case ESource::Physical: return TEXT("hit");
		case ESource::Cast: return TEXT("spell");
		default: return TEXT("damage over time");
		}
	}

	/** A spell's line placed on a monster: the oldest single-target cast at it that had no line yet has had it. */
	void Answer(int32 Guid)
	{
		for (FCast& C : State().Casts)
		{
			if (C.bSingle && !C.bAnswered && C.Target == Guid)
			{
				C.bAnswered = true;
				return;
			}
		}
	}

	void Place(int32 Guid, const FString& Name, const FString& Text, EStyle Style, ESource Source, const TCHAR* How)
	{
		// The place it stood when the client knew it was hit (a 0xF7D2 kept it already; a line or data event keeps it here).
		if (!State().Places.Contains(Guid))
		{
			KeepPlace(Guid);
		}
		Add(Guid, Text, Style);
		if (Source == ESource::Cast)
		{
			Answer(Guid);
		}
		TestLog(FString::Printf(TEXT("'%s' (%s%s) on 0x%08X '%s': %s"), *Text, SourceName(Source), Style == EStyle::Critical ? TEXT(", critical") : TEXT(""),
			uint32(Guid), *Name, How));
	}

	void Drop(const FString& Name, const FString& Text, ESource Source, const FString& Why)
	{
		++State().Counts.NoMonster;
		TestLog(FString::Printf(TEXT("'%s' (%s) '%s': no entry (%s)"), *Text, SourceName(Source), *Name, *Why));
	}

	/**
	 * Selected mode: the first line of the last cast, when it was a single-target spell at the selected monster that had no line yet, and
	 * every other cast sent in the CastGuardSeconds before it was single-target and had its line.
	 */
	bool TakeCast(int32 Selected, double Now)
	{
		TArray<FCast>& Casts = State().Casts;
		Casts.RemoveAll([Now](const FCast& C) { return Now - C.At > CastLifeSeconds; });
		if (Casts.IsEmpty())
		{
			return false;
		}
		FCast& Last = Casts.Last();
		if (!Last.bSingle || Last.bAnswered || Last.Target != Selected)
		{
			return false;
		}
		for (int32 I = 0; I < Casts.Num() - 1; ++I)
		{
			if (Last.At - Casts[I].At <= CastGuardSeconds && (!Casts[I].bSingle || !Casts[I].bAnswered))
			{
				return false;
			}
		}
		Last.bAnswered = true;
		return true;
	}

	/** The selected rule (selected mode, and the lines with no 0xF7D2 in exact mode). */
	void BySelected(const FString& Name, const FString& Text, EStyle Style, ESource Source)
	{
		FState& S = State();
		const int32 Selected = SelectedGuid();
		if (!Selected)
		{
			Drop(Name, Text, Source, TEXT("nothing selected"));
			return;
		}
		const TArray<FCandidate> Candidates = CandidatesOf(Name);
		if (!Contains(Candidates, Selected))
		{
			Drop(Name, Text, Source, FString::Printf(TEXT("the selected 0x%08X is not a '%s' within 50 m"), uint32(Selected), *Name));
			return;
		}
		if (Source == ESource::Physical)
		{
			if (S.LastPhysicalTarget == Selected)
			{
				Place(Selected, Name, Text, Style, Source, TEXT("selected, the attack was sent at it"));
			}
			else
			{
				Drop(Name, Text, Source, TEXT("the last melee or missile attack was not sent at the selected monster"));
			}
			return;
		}
		if (Candidates.Num() == 1)
		{
			Place(Selected, Name, Text, Style, Source, TEXT("selected, the only one of that name within 50 m"));
			return;
		}
		if (Source == ESource::Dot)
		{
			Drop(Name, Text, Source, FString::Printf(TEXT("damage over time, %d of that name within 50 m"), Candidates.Num()));
			return;
		}
		if (TakeCast(Selected, PersonalCreatureWatch::Now()))
		{
			Place(Selected, Name, Text, Style, Source, *FString::Printf(TEXT("selected, the first line of a single-target cast at it (%d of that name within 50 m)"), Candidates.Num()));
			return;
		}
		Drop(Name, Text, Source, FString::Printf(TEXT("%d of that name within 50 m, not the first line of a single-target cast at the selected monster"), Candidates.Num()));
	}

	/**
	 * Exact mode: a 0xF7D2 of the amount on a monster of the name, in the window (none: INDEX_NONE). A killing blow: a smaller loss, the
	 * nearest in time; with bDyingOnly, only on a monster that is dying or a corpse.
	 */
	int32 FindFeedback(const FWaiting& L, bool bKillingBlow, bool bDyingOnly = false)
	{
		const TArray<FFeedback>& Feedback = State().Feedback;
		if (Feedback.IsEmpty())
		{
			return INDEX_NONE;
		}
		const TArray<FCandidate> Candidates = CandidatesOf(L.Name);
		// At once only where no equal amount can still come: every monster of the name is dying (a monster's killing 0xF7D2 comes before its
		// death). One still alive could take the line's own 0xF7D2 in the window.
		if (bDyingOnly && Candidates.ContainsByPredicate([](const FCandidate& C) { return !IsDying(C.Guid); }))
		{
			return INDEX_NONE;
		}
		int32 Best = INDEX_NONE;
		for (int32 I = 0; I < Feedback.Num(); ++I)
		{
			const FFeedback& E = Feedback[I];
			const bool bAmount = bKillingBlow ? E.Amount < L.Amount : E.Amount == L.Amount;
			if (!bAmount || FMath::Abs(E.At - L.At) > PairSeconds + 1e-9 || !Contains(Candidates, E.Guid) || (bDyingOnly && !IsDying(E.Guid)))
			{
				continue;
			}
			if (!bKillingBlow)
			{
				return I; // The oldest first.
			}
			if (Best == INDEX_NONE || FMath::Abs(E.At - L.At) < FMath::Abs(Feedback[Best].At - L.At))
			{
				Best = I;
			}
		}
		return Best;
	}

	/**
	 * Exact mode: a line with no 0xF7D2 of its amount, when a smaller loss of a monster of its name that is dying or a corpse is already
	 * there and every monster of its name is dying: a killing blow, placed on that monster at once (not after the window). True when placed.
	 */
	bool PlaceKillingBlow(const FWaiting& L, double Now)
	{
		FState& S = State();
		const int32 Found = FindFeedback(L, true, true);
		if (Found == INDEX_NONE)
		{
			return false;
		}
		const FFeedback E = S.Feedback[Found];
		S.Feedback.RemoveAt(Found);
		++S.Counts.Paired;
		++S.Counts.KillingBlows;
		Place(E.Guid, L.Name, L.Text, L.Style, L.Source, *FString::Printf(TEXT("killing blow (dying), its 0xF7D2 of %d %.0f ms %s the line, placed %.0f ms after the line"),
			E.Amount, FMath::Abs(L.At - E.At) * 1000.0, E.At <= L.At ? TEXT("before") : TEXT("after"), (Now - L.At) * 1000.0));
		return true;
	}

	/** A line of the player's damage to a monster (amount above 0) or an evade, resist or hit for 0 (Amount 0), by the mode. */
	void OnMonsterLine(const FString& Name, int32 Amount, const FString& Text, EStyle Style, ESource Source)
	{
		FState& S = State();
		const double Now = PersonalCreatureWatch::Now();
		if (Mode() != EMode::Exact || Amount <= 0)
		{
			BySelected(Name, Text, Style, Source);
			return;
		}
		Flush(Now);
		FWaiting L;
		L.Name = Name;
		L.Amount = Amount;
		L.Text = Text;
		L.Style = Style;
		L.Source = Source;
		L.At = Now;
		const int32 Found = FindFeedback(L, false);
		if (Found != INDEX_NONE)
		{
			const FFeedback E = S.Feedback[Found];
			S.Feedback.RemoveAt(Found);
			++S.Counts.Paired;
			Place(E.Guid, Name, Text, Style, Source, *FString::Printf(TEXT("its 0xF7D2 %.0f ms before"), (Now - E.At) * 1000.0));
			return;
		}
		if (PlaceKillingBlow(L, Now))
		{
			return;
		}
		S.Waiting.Add(MoveTemp(L));
	}

	void Unbind()
	{
		FState& S = State();
		if (const TSharedPtr<FACESession> Old = S.Session.Pin())
		{
			Old->OnChatMessage.Remove(S.ChatHandle);
			Old->OnCombatFeedback.Remove(S.FeedbackHandle);
			Old->OnHealthFeedback.Remove(S.HealthHandle);
		}
		S.Session.Reset();
		S.ChatHandle.Reset();
		S.FeedbackHandle.Reset();
		S.HealthHandle.Reset();
		S.PendingHit.Reset();
		S.Waiting.Reset();
		S.Feedback.Reset();
		S.Places.Reset();
	}

	// The line forms, as the server writes them (ACE.Server v179: SpellProjectile.cs, WorldObject_Magic.cs, Monster_Combat.cs,
	// Player_Combat.cs) and as the client writes the physical hits' lines (ACECombatChat).
	const FRegexPattern& DrainPattern()
	{
		static const FRegexPattern P(TEXT("^With (.+) you drain ([0-9]+) points of (?:health|stamina|mana) from (.+)\\.$"));
		return P;
	}
	const FRegexPattern& AetheriaDotPattern()
	{
		static const FRegexPattern P(TEXT("^With Surge of Affliction you [A-Za-z]+ ([0-9]+) points of health from (.+)!$"));
		return P;
	}
	const FRegexPattern& ResistPattern()
	{
		static const FRegexPattern P(TEXT("^(.+) resists your spell$"));
		return P;
	}
	const FRegexPattern& BleedPattern()
	{
		static const FRegexPattern P(TEXT("^You bleed (.+) for ([0-9]+) points of periodic health damage!$"));
		return P;
	}
	const FRegexPattern& PhysicalHitPattern()
	{
		static const FRegexPattern P(TEXT("^(Critical hit!  ?)?(?:Sneak Attack! )?(?:Recklessness! )?You [A-Za-z]+ (.+) for ([0-9]+) points? of (?:[A-Za-z]+ )?damage!"));
		return P;
	}
	const FRegexPattern& EvadePattern()
	{
		static const FRegexPattern P(TEXT("^(.+) evaded your attack[.!]$")); // the client's line ends with a period since v181 (retail)
		return P;
	}
	const FRegexPattern& PlayerPhysicalPattern()
	{
		static const FRegexPattern P(TEXT("^(Critical hit! )?(?:Sneak Attack! )?(?:Reckless! )?.+ [A-Za-z]+ (?:you|your [A-Za-z ]+) for ([0-9]+) points? of (?:[A-Za-z]+ )?damage!"));
		return P;
	}
	const FRegexPattern& PlayerSpellPattern()
	{
		static const FRegexPattern P(TEXT("^(Critical hit! )?(?:Overpower! )?(?:Sneak Attack! )?.+ [A-Za-z]+ you for ([0-9]+) points with .+\\.(?: Your augmentation allows you to avoid a critical hit!)?$"));
		return P;
	}
	const FRegexPattern& PlayerDrainPattern()
	{
		static const FRegexPattern P(TEXT("^.+ casts .+ and drains ([0-9]+) points of your health\\.$"));
		return P;
	}
	const FRegexPattern& PlayerDotPattern()
	{
		static const FRegexPattern P(TEXT("^You receive ([0-9]+) points of periodic (?:nether )?damage\\.$"));
		return P;
	}

	int32 Number(const FString& Digits)
	{
		const int64 V = FCString::Atoi64(*Digits);
		return int32(FMath::Clamp<int64>(V, 0, MAX_int32));
	}
}

namespace PersonalCombatText
{
using namespace PersonalCombatTextData;

// --- The test log ---------------------------------------------------------------------------------------------------------------

bool IsTestLog()
{
	return bTestLog;
}

void SetTestLog(bool bOn)
{
	bTestLog = bOn;
}

// --- The option -----------------------------------------------------------------------------------------------------------------

bool IsOn()
{
	// On: gvbz's default (2026-12-16).
	bool bOn = PersonalUIDefaultLayout::IsEnabled();
	if (GConfig)
	{
		GConfig->GetBool(SettingsSection, SettingsKey, bOn, GGameUserSettingsIni);
	}
	return bOn;
}

void SetOn(bool bOn, const TCHAR* Source)
{
	if (!GConfig)
	{
		return;
	}
	GConfig->SetBool(SettingsSection, SettingsKey, bOn, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	PersonalUIInterfaceLook::BumpOptionsRevision();
	Log(FString::Printf(TEXT("option %s (%s, saved)"), bOn ? TEXT("on") : TEXT("off"), Source));
}

bool IsInEffect()
{
	const bool bNewInterface = State().TestNewInterface.IsSet() ? State().TestNewInterface.GetValue() : FPersonalNewInterface::IsActive();
	return bNewInterface && IsOn();
}

void SetNewInterfaceForTests(TOptional<bool> bOn)
{
	State().TestNewInterface = bOn;
}

// --- The tuning -----------------------------------------------------------------------------------------------------------------

FTuning DefaultTuning()
{
	return FTuning();
}

FTuning Tuning()
{
	auto& S = State();
	if (!S.Tuning.IsSet())
	{
		FTuning T;
		if (GConfig)
		{
			for (const TCHAR* Verb : TuningVerbs)
			{
				float V = 0.f;
				if (GConfig->GetFloat(SettingsSection, TuningKey(Verb), V, GGameUserSettingsIni) && InRange(Verb, V))
				{
					*TuningField(T, Verb) = V;
				}
			}
		}
		S.Tuning = T;
	}
	return S.Tuning.GetValue();
}

bool SetTuning(const FString& Verb, float Value)
{
	const FString Lower = Verb.ToLower();
	FTuning T = Tuning();
	float* Field = TuningField(T, Lower);
	if (!Field || !InRange(Lower, Value))
	{
		return false;
	}
	*Field = Value;
	State().Tuning = T;
	if (GConfig)
	{
		GConfig->SetFloat(SettingsSection, TuningKey(Lower), Value, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	Log(FString::Printf(TEXT("%s %g (saved); %s"), *Lower, Value, *DescribeTuning()));
	return true;
}

FString DescribeTuning()
{
	const FTuning T = Tuning();
	return FString::Printf(TEXT("rise %g px, time %g s, fade %g s, size %g px, crit %g px"), T.RisePx, T.TimeS, T.FadeS, T.SizePx, T.CritPx);
}

void ClearTuningForTests()
{
	if (GConfig)
	{
		for (const TCHAR* Verb : TuningVerbs)
		{
			GConfig->RemoveKey(SettingsSection, TuningKey(Verb), GGameUserSettingsIni);
		}
	}
	State().Tuning.Reset();
}

// --- Lines --------------------------------------------------------------------------------------------------------------------------

FLine ParseLine(const FString& Text, int32 Type)
{
	FLine Out;
	if (Type == ACEChatMessageType::Magic)
	{
		// The player's spell on a monster: the projectile line (Thwargle's parser; with its prefixes) and the nether damage over time line.
		FString Target;
		int32 Amount = 0;
		bool bCritical = false;
		if (ACECombatChat::ParseOutgoingSpellDamage(Text, Target, Amount, bCritical))
		{
			const bool bDot = Text.Contains(TEXT(" points of periodic "), ESearchCase::CaseSensitive);
			Out.Kind = bDot ? ELine::Dot : ELine::SpellDamage;
			Out.Name = Target;
			Out.Amount = Amount;
			Out.bCritical = !bDot && bCritical;
			return Out;
		}
		{
			FRegexMatcher M(AetheriaDotPattern(), Text);
			if (M.FindNext())
			{
				Out.Kind = ELine::Dot;
				Out.Amount = Number(M.GetCaptureGroup(1));
				Out.Name = M.GetCaptureGroup(2);
				return Out;
			}
		}
		{
			FRegexMatcher M(DrainPattern(), Text);
			if (M.FindNext())
			{
				Out.Kind = ELine::SpellDamage;
				Out.Amount = Number(M.GetCaptureGroup(2));
				Out.Name = M.GetCaptureGroup(3);
				return Out;
			}
		}
		{
			FRegexMatcher M(ResistPattern(), Text);
			if (M.FindNext())
			{
				Out.Kind = ELine::Resist;
				Out.Name = M.GetCaptureGroup(1);
				return Out;
			}
		}
		{
			FRegexMatcher M(PlayerSpellPattern(), Text);
			if (M.FindNext())
			{
				Out.Kind = ELine::PlayerDamage;
				Out.bCritical = !M.GetCaptureGroup(1).IsEmpty();
				Out.Amount = Number(M.GetCaptureGroup(2));
				return Out;
			}
		}
		{
			FRegexMatcher M(PlayerDrainPattern(), Text);
			if (M.FindNext())
			{
				Out.Kind = ELine::PlayerDamage;
				Out.Amount = Number(M.GetCaptureGroup(1));
				return Out;
			}
		}
	}
	if (Type == ACEChatMessageType::Magic || Type == ACEChatMessageType::Combat)
	{
		FRegexMatcher M(PlayerDotPattern(), Text);
		if (M.FindNext())
		{
			Out.Kind = ELine::PlayerDamage;
			Out.Amount = Number(M.GetCaptureGroup(1));
			return Out;
		}
	}
	if (Type == ACEChatMessageType::CombatSelf)
	{
		{
			FRegexMatcher M(BleedPattern(), Text);
			if (M.FindNext())
			{
				Out.Kind = ELine::Dot;
				Out.Name = M.GetCaptureGroup(1);
				Out.Amount = Number(M.GetCaptureGroup(2));
				return Out;
			}
		}
		{
			FRegexMatcher M(PhysicalHitPattern(), Text);
			if (M.FindNext())
			{
				Out.Kind = ELine::PhysicalHit;
				Out.bCritical = !M.GetCaptureGroup(1).IsEmpty();
				Out.Name = M.GetCaptureGroup(2);
				Out.Amount = Number(M.GetCaptureGroup(3));
				return Out;
			}
		}
		{
			FRegexMatcher M(EvadePattern(), Text);
			if (M.FindNext())
			{
				Out.Kind = ELine::Evade;
				Out.Name = M.GetCaptureGroup(1);
				return Out;
			}
		}
	}
	if (Type == ACEChatMessageType::CombatEnemy)
	{
		FRegexMatcher M(PlayerPhysicalPattern(), Text);
		if (M.FindNext())
		{
			Out.Kind = ELine::PlayerDamage;
			Out.bCritical = !M.GetCaptureGroup(1).IsEmpty();
			Out.Amount = Number(M.GetCaptureGroup(2));
			return Out;
		}
	}
	return Out;
}

// --- Placement ----------------------------------------------------------------------------------------------------------------------

uint32 ServerCapabilities()
{
	if (State().TestCapabilities.IsSet())
	{
		return State().TestCapabilities.GetValue();
	}
	const TSharedPtr<FACESession> Live = LiveSession();
	return Live ? FPersonalNewInterface::VRCapabilitiesOf(*Live) : 0u;
}

EMode Mode()
{
	if (State().ModeOverride.IsSet())
	{
		return State().ModeOverride.GetValue();
	}
	return (ServerCapabilities() & HealthFeedbackFlag) != 0 ? EMode::Exact : EMode::Selected;
}

const TCHAR* ModeName(EMode Value)
{
	return Value == EMode::Exact ? TEXT("exact") : TEXT("selected");
}

void SetModeOverride(TOptional<EMode> Value)
{
	State().ModeOverride = Value;
	Log(FString::Printf(TEXT("placement %s (%s)"), ModeName(Mode()), Value.IsSet() ? TEXT("console") : TEXT("auto")));
}

TOptional<EMode> ModeOverride()
{
	return State().ModeOverride;
}

uint32 SubscriptionBits(bool bHeadset, uint32 Capabilities, bool bInEffect)
{
	// With a headset the VR code asks for bit 1 itself; nothing is added or taken away here.
	return !bHeadset && bInEffect && (Capabilities & HealthFeedbackFlag) != 0 ? HealthFeedbackBit : 0u;
}

FString PlacementLine(EMode Value, uint32 Capabilities)
{
	return FString::Printf(TEXT("personal: combat text placement %s %s"), ModeName(Value),
		Capabilities ? *FString::Printf(TEXT("(server capabilities 0x%X)"), Capabilities) : TEXT("(no capability answer)"));
}

bool IsSingleTargetIn(UACEDatSubsystem& Dat, int32 SpellId)
{
	using namespace PersonalUIShortcutElements;
	for (const int32 Multi : MultiTargetSpells)
	{
		if (SpellId == Multi)
		{
			return false;
		}
	}
	if (SpellId <= 0 || !Dat.IsPluginSingleTargetOffensiveSpell(uint32(SpellId)))
	{
		return false;
	}
	uint32 School = 0, Power = 0, Category = 0, Flags = 0;
	double Duration = 0.0;
	if (!Dat.TryGetPluginSpellInfo(uint32(SpellId), School, Power, Category, Flags, Duration))
	{
		return false;
	}
	// The form by the DAT's category, in any school (Nether Blast has the war blasts' category); a war spell of no known form is not taken
	// as single-target.
	int32 Form = INDEX_NONE, Element = INDEX_NONE;
	if (FormOfCategory(Category, Form, Element))
	{
		return Form == Bolt || Form == Arc || Form == Streak || Form == Strike;
	}
	return School != WarSchool;
}

bool IsSingleTarget(int32 SpellId)
{
	if (State().SingleSource)
	{
		return State().SingleSource(SpellId);
	}
	UACEClientSubsystem* C = PersonalCreatureWatch::Client();
	UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
	return Dat && IsSingleTargetIn(*Dat, SpellId);
}

// --- Entries ------------------------------------------------------------------------------------------------------------------------

void Add(int32 Target, const FString& Text, EStyle Style)
{
	auto& S = State();
	const double Now = PersonalCreatureWatch::Now();
	Expire(Now);
	int32 Mine = 0;
	for (const FEntry& E : S.Entries)
	{
		Mine += E.Target == Target ? 1 : 0;
	}
	if (Mine >= MaxPerTarget)
	{
		const int32 Oldest = S.Entries.IndexOfByPredicate([Target](const FEntry& E) { return E.Target == Target; });
		S.Entries.RemoveAt(Oldest);
	}
	if (S.Entries.Num() >= MaxTotal)
	{
		S.Entries.RemoveAt(0);
	}
	FEntry& E = S.Entries.AddDefaulted_GetRef();
	E.Target = Target;
	E.Text = Text;
	E.Style = Style;
	E.Born = Now;
	E.Serial = S.NextSerial++;
	++S.Counts.Entries;
	if (S.AddedSink)
	{
		S.AddedSink(E);
	}
	if (S.AddedHook)
	{
		S.AddedHook();
	}
}

const TArray<FEntry>& Entries()
{
	return State().Entries;
}

void Expire(double Now)
{
	// The time is a float: an entry is gone at its time within a microsecond.
	const double Time = double(Tuning().TimeS) - 1e-6;
	State().Entries.RemoveAll([Now, Time](const FEntry& E) { return Now - E.Born >= Time; });
}

bool HasEntries()
{
	return State().Entries.Num() > 0;
}

void SetAddedHook(TFunction<void()> Hook)
{
	State().AddedHook = MoveTemp(Hook);
}

void SetAddedForTests(TFunction<void(const FEntry&)> Sink)
{
	State().AddedSink = MoveTemp(Sink);
}

void SetPlaceHook(TFunction<TOptional<FVector>(int32 Guid)> Hook)
{
	State().PlaceHook = MoveTemp(Hook);
}

void SetPlaceSourceForTests(TFunction<TOptional<FVector>(int32 Guid)> Source)
{
	State().PlaceTestSource = MoveTemp(Source);
}

void KeepPlace(int32 Guid)
{
	auto& S = State();
	if (Guid == 0 || Guid == PlayerTarget)
	{
		return;
	}
	const TFunction<TOptional<FVector>(int32)>& Source = S.PlaceTestSource ? S.PlaceTestSource : S.PlaceHook;
	const TOptional<FVector> Now = Source ? Source(Guid) : TOptional<FVector>();
	if (Now.IsSet())
	{
		S.Places.Add(Guid, Now.GetValue());
	}
}

bool PlaceOf(int32 Guid, bool bAlive, TFunctionRef<TOptional<FVector>()> SeenNow, FVector& Out)
{
	auto& S = State();
	if (bAlive)
	{
		// Follows the monster while it lives.
		const TOptional<FVector> Seen = SeenNow();
		if (Seen.IsSet())
		{
			S.Places.Add(Guid, Seen.GetValue());
			Out = Seen.GetValue();
			return true;
		}
	}
	if (const FVector* Kept = S.Places.Find(Guid))
	{
		Out = *Kept;
		return true;
	}
	if (bAlive)
	{
		return false;
	}
	// Dying with no kept place (killed by its first hit, the place not known at the hit): the place the client still has for it.
	const TOptional<FVector> Still = SeenNow();
	if (!Still.IsSet())
	{
		return false;
	}
	S.Places.Add(Guid, Still.GetValue());
	Out = Still.GetValue();
	return true;
}

void PrunePlaces()
{
	auto& S = State();
	if (S.Places.IsEmpty())
	{
		return;
	}
	for (auto It = S.Places.CreateIterator(); It; ++It)
	{
		const int32 Guid = It.Key();
		const bool bEntry = S.Entries.ContainsByPredicate([Guid](const FEntry& E) { return E.Target == Guid; });
		const bool bWaiting = S.Feedback.ContainsByPredicate([Guid](const FFeedback& E) { return E.Guid == Guid; });
		if (!bEntry && !bWaiting)
		{
			It.RemoveCurrent();
		}
	}
}

const TMap<int32, FVector>& KeptPlaces()
{
	return State().Places;
}

bool IsDying(int32 Guid)
{
	FACEWorldObject Object;
	return PersonalCreatureWatch::FindObject(Guid, Object) && (Object.bDying || Object.IsCorpse());
}

int32 SizePx(EStyle Style, int32 Step)
{
	const FTuning T = Tuning();
	// The mock-up's sizes: numbers 28, a critical hit 42, the words 15 (with numbers of 28).
	const float Css = Style == EStyle::Critical ? T.CritPx : Style == EStyle::Word ? T.SizePx * 15.f / 28.f : T.SizePx;
	return FMath::Max(1, FMath::RoundToInt(Css * Step / 100.f));
}

TArray<FPlaced> Layout(int32 Target, double Now, int32 Step)
{
	TArray<FPlaced> Out;
	const FTuning T = Tuning();
	const TArray<FEntry>& All = State().Entries;
	const float Scale = Step / 100.f;
	float Push = 0.f;
	int32 Newer = INDEX_NONE;
	for (int32 I = All.Num() - 1; I >= 0; --I)
	{
		const FEntry& E = All[I];
		if (E.Target != Target)
		{
			continue;
		}
		const double Age = FMath::Max(0.0, Now - E.Born);
		if (Age >= double(T.TimeS) - 1e-6)
		{
			continue;
		}
		if (Newer != INDEX_NONE)
		{
			// One line: half of each neighbour's size and the gap; it eases in over 0.1 s after the newer entry came.
			const FEntry& N = All[Newer];
			const float Line = (SizePx(N.Style, Step) + SizePx(E.Style, Step)) * .5f + LineGapCss * Scale;
			Push += Line * float(FMath::Clamp((Now - N.Born) / PushSeconds, 0.0, 1.0));
		}
		FPlaced& P = Out.AddDefaulted_GetRef();
		P.Index = I;
		P.OffsetPx = T.RisePx * Scale * float(FMath::Clamp(Age / T.TimeS, 0.0, 1.0)) + Push;
		P.Alpha = T.FadeS > 0.f ? float(FMath::Clamp((T.TimeS - Age) / T.FadeS, 0.0, 1.0)) : 1.f;
		Newer = I;
	}
	return Out;
}

// --- The game -----------------------------------------------------------------------------------------------------------------------

void OnCombatFeedback(const FString& Name, int32 Damage, bool bDefender, bool bCritical)
{
	auto& S = State();
	const FString Pending = MoveTemp(S.PendingHit);
	S.PendingHit.Reset();
	if (bDefender || !IsInEffect())
	{
		return; // The player's own evades are not shown.
	}
	++S.Counts.Lines;
	if (Damage > 0 || Pending.Equals(Name, ESearchCase::CaseSensitive))
	{
		const int32 Amount = FMath::Max(0, Damage);
		OnMonsterLine(Name, Amount, FString::FromInt(Amount), bCritical ? EStyle::Critical : EStyle::Damage, ESource::Physical);
	}
	else
	{
		OnMonsterLine(Name, 0, TEXT("Evade"), EStyle::Word, ESource::Physical);
	}
}

void OnChat(const FString& Text, const FString& Sender, int32 Type)
{
	auto& S = State();
	if (!Sender.IsEmpty() || !IsInEffect())
	{
		return;
	}
	const FLine Line = ParseLine(Text, Type);
	switch (Line.Kind)
	{
	case ELine::PhysicalHit:
		// The event follows with the number; the line only tells a hit for 0 from an evade.
		S.PendingHit = Line.Name;
		return;
	case ELine::Evade:
	case ELine::None:
		return;
	default:
		break;
	}
	++S.Counts.Lines;
	switch (Line.Kind)
	{
	case ELine::SpellDamage:
		OnMonsterLine(Line.Name, Line.Amount, FString::FromInt(Line.Amount), Line.bCritical ? EStyle::Critical : EStyle::Damage, ESource::Cast);
		break;
	case ELine::Resist:
		OnMonsterLine(Line.Name, 0, TEXT("Resist"), EStyle::Word, ESource::Cast);
		break;
	case ELine::Dot:
		OnMonsterLine(Line.Name, Line.Amount, FString::FromInt(Line.Amount), EStyle::Damage, ESource::Dot);
		break;
	case ELine::PlayerDamage:
		Add(PlayerTarget, FString::FromInt(Line.Amount), EStyle::Player);
		TestLog(FString::Printf(TEXT("'%d' on the player"), Line.Amount));
		break;
	default:
		break;
	}
}

void OnHealthFeedback(int32 Guid, int32 Change, uint32 Flags)
{
	auto& S = State();
	if (!IsInEffect() || Mode() != EMode::Exact || Change >= 0 || Change == MIN_int32 || Guid == 0)
	{
		return; // A gain (regeneration, healing) is never the player's damage.
	}
	const double Now = PersonalCreatureWatch::Now();
	Flush(Now);
	FFeedback E;
	E.Guid = Guid;
	E.Amount = -Change;
	E.At = Now;
	TestLog(FString::Printf(TEXT("0xF7D2 0x%08X %d (flags %u)"), uint32(Guid), Change, Flags));
	// Its place now, while it still stands: a monster killed by this hit has its number there.
	KeepPlace(Guid);
	// A line that came first: the oldest of the same amount whose name is this monster's.
	for (int32 I = 0; I < S.Waiting.Num(); ++I)
	{
		const FWaiting& L = S.Waiting[I];
		if (L.Amount == E.Amount && Contains(CandidatesOf(L.Name), Guid))
		{
			const FWaiting Found = L;
			S.Waiting.RemoveAt(I);
			++S.Counts.Paired;
			Place(Guid, Found.Name, Found.Text, Found.Style, Found.Source, *FString::Printf(TEXT("its 0xF7D2 %.0f ms after"), (Now - Found.At) * 1000.0));
			return;
		}
	}
	S.Feedback.Add(E);
}

void Flush(double Now)
{
	auto& S = State();
	// A killing blow whose monster is now dying: at once, not after the window.
	for (int32 I = 0; I < S.Waiting.Num();)
	{
		const FWaiting L = S.Waiting[I];
		if (Now - L.At <= PairSeconds && PlaceKillingBlow(L, Now))
		{
			S.Waiting.RemoveAt(I);
			continue;
		}
		++I;
	}
	while (S.Waiting.Num() && Now - S.Waiting[0].At > PairSeconds)
	{
		const FWaiting L = S.Waiting[0];
		S.Waiting.RemoveAt(0);
		// A killing blow: the event has the change applied, smaller than the line's amount.
		const int32 Found = FindFeedback(L, true);
		if (Found != INDEX_NONE)
		{
			const FFeedback E = S.Feedback[Found];
			S.Feedback.RemoveAt(Found);
			++S.Counts.Paired;
			++S.Counts.KillingBlows;
			Place(E.Guid, L.Name, L.Text, L.Style, L.Source, *FString::Printf(TEXT("killing blow, its 0xF7D2 of %d"), E.Amount));
			continue;
		}
		TestLog(FString::Printf(TEXT("'%s' '%s': no 0xF7D2 within %.0f ms, the selected rule"), *L.Text, *L.Name, PairSeconds * 1000.0));
		BySelected(L.Name, L.Text, L.Style, L.Source);
	}
	// An event no line took in time: nothing (regeneration is a gain and never kept; this is anything the player did not do).
	S.Feedback.RemoveAll([Now](const FFeedback& E) { return Now - E.At > 2.0 * PairSeconds; });
	PrunePlaces();
}

void OnActionSent(uint32 ActionType, const TArray<uint8>& Payload)
{
	int32 Guid = 0, Spell = 0;
	PersonalCreatureWatch::EAttack Attack = PersonalCreatureWatch::EAttack::Melee;
	if (PersonalCreatureWatch::ParseAttack(ActionType, Payload, Guid, Attack, Spell))
	{
		OnAttackSent(Attack == PersonalCreatureWatch::EAttack::Spell, Guid, Spell);
	}
	else if (ActionType == ACEGameAction::CastUntargetedSpell && Payload.Num() >= 4)
	{
		OnAttackSent(true, 0, int32(uint32(Payload[0]) | (uint32(Payload[1]) << 8) | (uint32(Payload[2]) << 16) | (uint32(Payload[3]) << 24)));
	}
}

void OnAttackSent(bool bSpell, int32 Target, int32 SpellId)
{
	auto& S = State();
	if (!IsInEffect())
	{
		return;
	}
	if (!bSpell)
	{
		S.LastPhysicalTarget = Target;
		return;
	}
	if (PersonalCreatureWatch::IsHelpfulSpell(SpellId))
	{
		return; // A helpful spell makes no damage or resist line of the player's.
	}
	const double Now = PersonalCreatureWatch::Now();
	S.Casts.RemoveAll([Now](const FCast& C) { return Now - C.At > CastLifeSeconds; });
	if (S.Casts.Num() >= 16)
	{
		S.Casts.RemoveAt(0);
	}
	FCast& C = S.Casts.AddDefaulted_GetRef();
	C.Target = Target;
	C.Spell = SpellId;
	C.At = Now;
	C.bSingle = Target != 0 && IsSingleTarget(SpellId);
}

void SetCandidatesForTests(TFunction<TArray<FCandidate>(const FString& Name)> Source)
{
	State().CandidateSource = MoveTemp(Source);
}

void SetSelectedForTests(TFunction<int32()> Source)
{
	State().SelectedSource = MoveTemp(Source);
}

void SetServerCapabilitiesForTests(TOptional<uint32> Capabilities)
{
	State().TestCapabilities = Capabilities;
}

void SetSingleTargetForTests(TFunction<bool(int32 SpellId)> Source)
{
	State().SingleSource = MoveTemp(Source);
}

void Tick()
{
	auto& S = State();
	UACEClientSubsystem* C = PersonalCreatureWatch::Client();
	const TSharedPtr<FACESession> Live = C ? C->GetSession() : nullptr;
	const bool bInWorld = Live && C->GetSessionState() == EACESessionState::InWorld;
	const bool bInEffect = IsInEffect();
	const double Now = PersonalCreatureWatch::Now();
	if (bInEffect != S.bLastInEffect || !S.bLoggedState)
	{
		S.bLastInEffect = bInEffect;
		S.bLoggedState = true;
		Log(FString::Printf(TEXT("%s (option %s, new interface %s); %s"), bInEffect ? TEXT("in effect") : TEXT("not in effect"),
			IsOn() ? TEXT("on") : TEXT("off"), FPersonalNewInterface::IsActive() ? TEXT("on") : TEXT("off"), *DescribeTuning()));
	}
	// The login line, whatever the option (gvbz checks any server by it): at the capability answer, or 10 s in the world without one.
	if (!bInWorld || Live != S.PlacementSession.Pin())
	{
		S.PlacementSession = bInWorld ? Live : nullptr;
		S.bLoggedPlacement = false;
		S.InWorldSince = bInWorld ? Now : -1.0;
	}
	if (bInWorld && !S.bLoggedPlacement)
	{
		const uint32 Caps = FPersonalNewInterface::VRCapabilitiesOf(*Live);
		if (Caps != 0 || Now - S.InWorldSince > 10.0)
		{
			S.bLoggedPlacement = true;
			UE_LOG(LogTemp, Display, TEXT("%s"), *PlacementLine(Mode(), Caps));
		}
	}
	// The subscription (bit 1): asked for when the option comes into effect on a server with bit 64, dropped when it leaves it. A headset's
	// bits stay as the VR code sends them.
	if (Live != S.AskedSession.Pin() || !bInWorld)
	{
		S.AskedSession = bInWorld ? Live : nullptr;
		S.Asked = 0;
	}
	if (bInWorld && !FPersonalNewInterface::HasHeadsetFeedback(*Live))
	{
		const uint32 Caps = FPersonalNewInterface::VRCapabilitiesOf(*Live);
		const uint32 Want = SubscriptionBits(false, Caps, bInEffect);
		if (Want != S.Asked)
		{
			const bool bDrop = S.Asked != 0 && Want == 0;
			FPersonalNewInterface::ResendVRSubscriptions(*Live, bDrop);
			Log(FString::Printf(TEXT("subscription %s (server capabilities 0x%X)"), Want ? TEXT("asked for (bit 1, 0xF7D2)") : TEXT("dropped"), Caps));
			S.Asked = Want;
		}
	}
	if (!bInEffect || !bInWorld)
	{
		if (S.Session.IsValid() || S.ChatHandle.IsValid())
		{
			Unbind();
			Log(TEXT("not listening"));
		}
		S.Entries.Reset();
		S.Casts.Reset();
		S.LastPhysicalTarget = 0;
		S.SeenTeleport = -1;
		return;
	}
	if (Live != S.Session.Pin())
	{
		Unbind();
		S.Session = Live;
		S.ChatHandle = Live->OnChatMessage.AddLambda([](const FString& Text, const FString& Sender, int32 Type) { OnChat(Text, Sender, Type); });
		S.FeedbackHandle = Live->OnCombatFeedback.AddLambda([](const FString& Name, int32 Damage, bool bDefender, bool bCritical)
		{
			OnCombatFeedback(Name, Damage, bDefender, bCritical);
		});
		S.HealthHandle = Live->OnHealthFeedback.AddLambda([](int32 Guid, int32 Change, uint32 Flags) { OnHealthFeedback(Guid, Change, Flags); });
		Log(FString::Printf(TEXT("listening, placement %s"), ModeName(Mode())));
	}
	// A portal: the entries of the place left are dropped.
	const int32 Teleport = C->GetTeleportSeq();
	if (Teleport != S.SeenTeleport)
	{
		S.SeenTeleport = Teleport;
		S.Entries.Reset();
		S.Waiting.Reset();
		S.Feedback.Reset();
		S.Casts.Reset();
		S.Places.Reset();
	}
	TickFill(Now);
	Flush(Now);
}

bool IsListening()
{
	return State().ChatHandle.IsValid();
}

void Reset()
{
	auto& S = State();
	Unbind();
	S.Entries.Reset();
	S.Casts.Reset();
	S.LastPhysicalTarget = 0;
	S.ModeOverride.Reset();
	S.SeenTeleport = -1;
	S.bLoggedState = false;
	S.Asked = 0;
	S.AskedSession.Reset();
	S.PlacementSession.Reset();
	S.bLoggedPlacement = false;
	S.InWorldSince = -1.0;
	S.Counts = FCounts();
}

void ShowTest(FOutputDevice* Out)
{
	int32 Selected = 0;
	if (State().SelectedSource)
	{
		Selected = State().SelectedSource();
	}
	else if (UACEClientSubsystem* C = PersonalCreatureWatch::Client())
	{
		Selected = C->GetSelectedObject().bValid ? C->GetSelectedObject().Guid : 0;
	}
	if (Selected)
	{
		Add(Selected, TEXT("98"), EStyle::Damage);
		Add(Selected, TEXT("412"), EStyle::Critical);
		Add(Selected, TEXT("Evade"), EStyle::Word);
		Add(Selected, TEXT("Resist"), EStyle::Word);
		Add(Selected, TEXT("127"), EStyle::Damage);
	}
	Add(PlayerTarget, TEXT("36"), EStyle::Player);
	const FString Line = Selected ? FString::Printf(TEXT("test: 5 entries on 0x%08X and 1 on the player"), uint32(Selected))
		: FString(TEXT("test: nothing selected; 1 entry on the player"));
	Log(Line);
	if (Out)
	{
		Out->Log(Line);
	}
}

const FCounts& Counts()
{
	return State().Counts;
}

FString DescribeMode()
{
	const uint32 Caps = ServerCapabilities();
	return FString::Printf(TEXT("placement %s (%s; server capabilities %s)"), ModeName(Mode()), ModeOverride().IsSet() ? TEXT("console") : TEXT("auto"),
		Caps ? *FString::Printf(TEXT("0x%X"), Caps) : TEXT("no answer"));
}

FString Describe()
{
	const auto& S = State();
	return FString::Printf(TEXT("option %s, %s, %s; %s; %s; %d entries; read %d, entries %d (by 0xF7D2 %d, killing blows %d), no entry %d"),
		IsOn() ? TEXT("on") : TEXT("off"), IsInEffect() ? TEXT("in effect") : TEXT("not in effect"), IsListening() ? TEXT("listening") : TEXT("not listening"),
		*DescribeMode(), *DescribeTuning(), S.Entries.Num(), S.Counts.Lines, S.Counts.Entries, S.Counts.Paired, S.Counts.KillingBlows, S.Counts.NoMonster);
}
}

namespace PersonalCombatTextConsole
{
	FAutoConsoleCommandWithWorldArgsAndOutputDevice Command(TEXT("personal.UI.CombatText"),
		TEXT("New interface: Scrolling Combat Text. rise <px> | time <s> | fade <s> | size <px> | crit <px> (each at once, kept per computer; ")
		TEXT("with no value: the current values); test (one entry of each kind on the selected monster and on the player); on | off (the option); ")
		TEXT("log (the state); log <0|1> (the test log: a line for each 0xF7D2, entry placed and entry painted; off at start); ")
		TEXT("test runs: fill <s> (6 entries on each of 8 places in front of the character, kept for s seconds; 0 stops); frames start | stop <label> (frame times: mean, 99th percentile)."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
		{
			using namespace PersonalCombatText;
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString(TEXT("log"));
			if (Verb == TEXT("rise") || Verb == TEXT("time") || Verb == TEXT("fade") || Verb == TEXT("size") || Verb == TEXT("crit"))
			{
				if (Args.Num() >= 2 && !SetTuning(Verb, FCString::Atof(*Args[1])))
				{
					Ar.Log(FString::Printf(TEXT("personal.UI.CombatText: %s %s is out of range"), *Verb, *Args[1]));
				}
				Ar.Log(TEXT("personal.UI.CombatText: ") + DescribeTuning());
				return;
			}
			if (Verb == TEXT("test"))
			{
				ShowTest(&Ar);
				return;
			}
			if (Verb == TEXT("exact"))
			{
				if (Args.Num() >= 2)
				{
					const FString Value = Args[1].ToLower();
					if (Value == TEXT("0") || Value == TEXT("1"))
					{
						SetModeOverride(Value == TEXT("1") ? EMode::Exact : EMode::Selected);
					}
					else if (Value == TEXT("auto"))
					{
						SetModeOverride(TOptional<EMode>());
					}
					else
					{
						Ar.Log(FString::Printf(TEXT("personal.UI.CombatText: exact %s: give 0, 1 or auto"), *Args[1]));
					}
				}
				Ar.Log(TEXT("personal.UI.CombatText: ") + DescribeMode());
				return;
			}
			if (Verb == TEXT("fill"))
			{
				// Test runs (the cost of the shading): MaxPerTarget entries kept on each of 8 places in front of the character, 8 to 29 m
				// ahead, 3 m left and right by turns, at the height of the character's top, for the seconds given (0 stops).
				const double Seconds = Args.Num() >= 2 ? FMath::Max(0.0, double(FCString::Atof(*Args[1]))) : 30.0;
				PersonalCombatTextData::EndFill();
				UACEClientSubsystem* C = PersonalCreatureWatch::Client();
				AACEPlayerController* PC = World ? Cast<AACEPlayerController>(World->GetFirstPlayerController()) : nullptr;
				if (!PC && C && C->GetGameInstance())
				{
					PC = Cast<AACEPlayerController>(C->GetGameInstance()->GetFirstLocalPlayerController());
				}
				if (Seconds > 0.0 && PC && C)
				{
					FVector ViewLoc;
					FRotator ViewRot;
					PC->GetPlayerViewPoint(ViewLoc, ViewRot);
					FVector Top = ViewLoc;
					PersonalCreatureWatch::WorldTop(PC, C->GetPlayerGuid(), Top);
					const float Metre = FMath::Max(PC->WorldScale, 1.f);
					const FRotator Yaw(0.f, ViewRot.Yaw, 0.f);
					const FVector Ahead = Yaw.Vector(), Right = FRotationMatrix(Yaw).GetScaledAxis(EAxis::Y);
					for (int32 I = 0; I < MaxTotal / MaxPerTarget; ++I)
					{
						const FVector At = Top + Ahead * (8.f + 3.f * I) * Metre + Right * (I % 2 ? 3.f : -3.f) * Metre;
						PersonalCombatTextData::Fill.Places.Emplace(0x0FFFFF01 + I, At);
					}
					PersonalCombatTextData::Fill.Start = PersonalCreatureWatch::Now();
					PersonalCombatTextData::Fill.Until = PersonalCombatTextData::Fill.Start + Seconds;
				}
				const FString Line = PersonalCombatTextData::Fill.Places.Num()
					? FString::Printf(TEXT("fill: %d entries on each of %d places for %.0f s"), MaxPerTarget, PersonalCombatTextData::Fill.Places.Num(), Seconds)
					: FString(TEXT("fill: stopped"));
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: combat text: %s"), *Line);
				Ar.Log(TEXT("personal.UI.CombatText: ") + Line);
				return;
			}
			if (Verb == TEXT("frames") && Args.Num() >= 2)
			{
				// Test runs: each frame's time (from one frame's end to the next) from start to stop; stop logs the mean and the 99th percentile.
				auto& F = PersonalCombatTextData::Frames;
				if (F.Handle.IsValid())
				{
					FCoreDelegates::OnEndFrame.Remove(F.Handle);
					F.Handle.Reset();
				}
				FString Line;
				if (Args[1].ToLower() == TEXT("start"))
				{
					F.Ms.Reset();
					F.Last = FPlatformTime::Seconds();
					F.Handle = FCoreDelegates::OnEndFrame.AddLambda([]
					{
						auto& G = PersonalCombatTextData::Frames;
						const double Now = FPlatformTime::Seconds();
						G.Ms.Add((Now - G.Last) * 1000.0);
						G.Last = Now;
					});
					Line = TEXT("frames: recording");
				}
				else
				{
					const FString Label = Args.Num() >= 3 ? Args[2] : FString(TEXT("-"));
					TArray<double> Sorted = F.Ms;
					Sorted.Sort();
					double Sum = 0.0;
					for (const double Ms : Sorted)
					{
						Sum += Ms;
					}
					const int32 N = Sorted.Num();
					Line = N ? FString::Printf(TEXT("frames %s: %d frames, %.2f s, mean %.3f ms (%.1f FPS), p99 %.3f ms, max %.3f ms, entries %d"), *Label, N,
						Sum / 1000.0, Sum / N, N * 1000.0 / Sum, Sorted[FMath::Clamp(FMath::CeilToInt(.99 * N) - 1, 0, N - 1)], Sorted.Last(), Entries().Num())
						: FString::Printf(TEXT("frames %s: none recorded"), *Label);
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: combat text: %s"), *Line);
				Ar.Log(TEXT("personal.UI.CombatText: ") + Line);
				return;
			}
			if (Verb == TEXT("log") && Args.Num() >= 2)
			{
				if (Args[1] == TEXT("0") || Args[1] == TEXT("1"))
				{
					SetTestLog(Args[1] == TEXT("1"));
				}
				else
				{
					Ar.Log(FString::Printf(TEXT("personal.UI.CombatText: log %s: give 0 or 1"), *Args[1]));
				}
				const FString Line = FString::Printf(TEXT("test log %s"), IsTestLog() ? TEXT("on") : TEXT("off"));
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: combat text: %s"), *Line);
				Ar.Log(TEXT("personal.UI.CombatText: ") + Line);
				return;
			}
			if (Verb == TEXT("on") || Verb == TEXT("off"))
			{
				SetOn(Verb == TEXT("on"), TEXT("console"));
			}
			const FString Text = Describe();
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: combat text: %s"), *Text);
			Ar.Log(TEXT("personal.UI.CombatText: ") + Text);
		}));
}
