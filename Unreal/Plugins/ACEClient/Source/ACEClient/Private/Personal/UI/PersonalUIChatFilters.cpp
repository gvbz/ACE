// New interface: chat filters on Settings, Chat (PersonalUIChatFilters.h).
#include "Personal/UI/PersonalUIChatFilters.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Misc/ConfigCacheIni.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUISettingsSave.h"

namespace PersonalUIChatFiltersData
{
	using namespace PersonalUIChatFilters;
	const TCHAR* const SettingsSection = TEXT("Personal.UI");
	const TCHAR* const SettingsKey = TEXT("ChatFilters");
	/** gvbz's default (2026-12-16): the boxes he left ticked, in the saved text's form (a filter's hidden windows as a mask). */
	const TCHAR* const DefaultText = TEXT("spell_dmg_you:15,melee_dmg_you:15,you_evaded:15,you_resist:15,fails_you:15,periodic_dmg:15,dmg_target:14,resisted:15,evaded_you:15,deaths:15,all_casts:15,spell_words:31,comps:15,aetheria:15,cloak:15,dirty:15,salvage:30,expired:15,you_cast:30,you_fail:30,fizzle:30,self_buffs:30,heal_self:30,you_dmg_spell:30,drain_you:15,regen:30,stam_regen:30,heal_kit:30,periodic_heal:30,consumable:30,npc_tells:29,vendor_tells:29");

	/** A rule as the plugin writes it (filter_rules): a type (or any), a sender kind ("server" unless given; empty: any), the text. */
	FACEPluginChatFilter Rule(int32 ChatType, const TCHAR* Contains, const TCHAR* Prefix = nullptr, bool bCaseSensitive = false)
	{
		FACEPluginChatFilter F;
		F.ChatType = ChatType;
		F.SenderType = TEXT("server");
		F.Contains = Contains ? Contains : TEXT("");
		F.Prefix = Prefix ? Prefix : TEXT("");
		F.CaseSensitive = bCaseSensitive;
		return F;
	}

	FACEPluginChatFilter Exact(const TCHAR* Text)
	{
		FACEPluginChatFilter F = Rule(INDEX_NONE, nullptr);
		F.Exact = Text;
		return F;
	}

	FACEPluginChatFilter FromSender(int32 ChatType, const TCHAR* SenderType)
	{
		FACEPluginChatFilter F = Rule(ChatType, nullptr);
		F.SenderType = SenderType;
		return F;
	}

	/** The plugin's DEATHS: the kill lines (Broadcast, type 0), one pattern of its alternatives. */
	FACEPluginChatFilter Deaths()
	{
		static const TCHAR* const Parts[] = {TEXT(" apart!$"), TEXT(" in twain!$"), TEXT("torn to ribbons"), TEXT("killing blow nearly turns"),
			TEXT(" through!$"), TEXT("fatally punctured"), TEXT("perforated corpse"), TEXT("sharp, stabbing pain"), TEXT("lifeless pulp"),
			TEXT(" shattered by "), TEXT("force of .+ assault"), TEXT("deafening silence"), TEXT("fiery end!$"), TEXT("to cinders"),
			TEXT("incinerated by"), TEXT("seared corpse"), TEXT(" cold!$"), TEXT("icy death!$"), TEXT("frozen fate"), TEXT("liquified by"),
			TEXT("strength dissolves"), TEXT("oozing mass!$"), TEXT("^Blistered by "), TEXT("^Electricity "), TEXT("coruscates over"),
			TEXT("dessicated by"), TEXT("strength withers"), TEXT("twisted corpse!$"), TEXT("obliterates? "), TEXT("smites? .+ mightily!$"),
			TEXT("next Morningthaw!$"), TEXT("utterly destroyed by"), TEXT("with dire consequences!$"), TEXT("death several times over!$"),
			TEXT("ancestors feel it!$"), TEXT("lifestone flinches!$"), TEXT("^You killed "), TEXT(" killed by "), TEXT(" died!$")};
		TArray<FString> List;
		for (const TCHAR* P : Parts)
		{
			List.Add(P);
		}
		FACEPluginChatFilter F = Rule(0, nullptr);
		F.Pattern = FString::Join(List, TEXT("|"));
		return F;
	}

	TArray<FFilter> MakeFilters()
	{
		// Message types (ACEChatMessageType): Broadcast 0, Tell 3, Magic 7, Spellcasting 17, CombatEnemy 21, CombatSelf 22, Salvaging 25.
		const int32 Any = INDEX_NONE;
		auto F = [](const TCHAR* Key, const TCHAR* Name, int32 Heading, TArray<FACEPluginChatFilter> Rules)
		{
			FFilter Out;
			Out.Key = Key;
			Out.Name = Name;
			Out.Heading = Heading;
			Out.Rules = MoveTemp(Rules);
			return Out;
		};
		FACEPluginChatFilter SpellWords = Rule(17, nullptr);
		SpellWords.SenderType.Empty();
		return {
			// Attacks on You
			F(TEXT("spell_dmg_you"), TEXT("Spell Damage"), 0, {Rule(7, TEXT(" you for "))}),
			F(TEXT("melee_dmg_you"), TEXT("Melee and Missile Damage"), 0, {Rule(21, TEXT(" for "))}),
			F(TEXT("you_evaded"), TEXT("You Evaded"), 0, {Rule(21, nullptr, TEXT("You evaded "))}),
			F(TEXT("you_resist"), TEXT("You Resist a Spell"), 0, {Rule(Any, nullptr, TEXT("You resist the spell cast by "))}),
			F(TEXT("fails_you"), TEXT("Fails to Affect You"), 0, {Rule(Any, TEXT(" fails to affect you"))}),
			F(TEXT("periodic_dmg"), TEXT("Periodic Damage"), 0, {Rule(Any, TEXT("damage."), TEXT("You receive ")), Rule(Any, TEXT("periodic harm"), TEXT("You receive "))}),
			// Attacks on Your Target
			F(TEXT("dmg_target"), TEXT("Damage"), 1, {Rule(22, TEXT(" for "))}),
			F(TEXT("resisted"), TEXT("Your Spell Resisted"), 1, {Rule(Any, TEXT(" resists your spell"))}),
			F(TEXT("evaded_you"), TEXT("Your Attack Evaded"), 1, {Rule(22, TEXT(" evaded your attack"))}),
			F(TEXT("deaths"), TEXT("Death Messages"), 1, {Deaths()}),
			// Misc
			F(TEXT("all_casts"), TEXT("All Casts"), 2, {Rule(7, TEXT(" cast"))}),
			F(TEXT("spell_words"), TEXT("Spell Words"), 2, {SpellWords}),
			F(TEXT("comps"), TEXT("Burned Components"), 2, {Rule(Any, nullptr, TEXT("The spell consumed the following components"))}),
			F(TEXT("aetheria"), TEXT("Aetheria Surge"), 2, {Rule(Any, nullptr, TEXT("Aetheria surges on "))}),
			F(TEXT("cloak"), TEXT("Cloak"), 2, {Rule(Any, nullptr, TEXT("Your cloak ")), Rule(Any, nullptr, TEXT("The cloak of "))}),
			F(TEXT("dirty"), TEXT("Dirty Fighting"), 2, {Rule(Any, nullptr, TEXT("Dirty Fighting! "))}),
			F(TEXT("salvage"), TEXT("Salvage"), 2, {Rule(25, nullptr, TEXT("You obtain "))}),
			F(TEXT("expired"), TEXT("Spell Expired"), 2, {Rule(Any, TEXT(" has expired."))}),
			// You Cast
			F(TEXT("you_cast"), TEXT("You Cast"), 3, {Rule(7, nullptr, TEXT("You cast "))}),
			F(TEXT("you_fail"), TEXT("You Fail to Affect"), 3, {Rule(Any, nullptr, TEXT("You fail to affect "))}),
			F(TEXT("fizzle"), TEXT("Spell Fizzle"), 3, {Exact(TEXT("Your spell fizzled."))}),
			F(TEXT("self_buffs"), TEXT("Self Buffs"), 3, {Rule(Any, TEXT(" on yourself"), TEXT("You cast "))}),
			F(TEXT("heal_self"), TEXT("Heal Self"), 3, {Rule(Any, TEXT(" and restore "), TEXT("You cast "))}),
			F(TEXT("you_dmg_spell"), TEXT("Your Damage Spells"), 3, {Rule(Any, TEXT(" points with "), TEXT("You "), true), Rule(Any, TEXT(" points with "), TEXT("Critical hit! You "))}),
			// Others Cast
			F(TEXT("drain_you"), TEXT("Drain Spells on You"), 4, {Rule(Any, TEXT(" and drains "))}),
			F(TEXT("regen"), TEXT("Regen Spells"), 4, {Rule(Any, TEXT(" and restores "))}),
			F(TEXT("stam_regen"), TEXT("Stamina Regen Spells"), 4, {Rule(Any, TEXT(" points of your Stamina"))}),
			// Recharge
			F(TEXT("heal_kit"), TEXT("Healing Kits"), 5, {Rule(Any, TEXT(" heal "), TEXT("You "), true), Rule(Any, TEXT(" heals you for "))}),
			F(TEXT("periodic_heal"), TEXT("Periodic Healing"), 5, {Rule(Any, TEXT("periodic healing"), TEXT("You receive "))}),
			F(TEXT("consumable"), TEXT("Food and Potions"), 5, {Rule(Any, TEXT(" points of your "), TEXT("The "))}),
			// Messages
			F(TEXT("npc_tells"), TEXT("NPC Tells"), 6, {FromSender(3, TEXT("npc"))}),
			F(TEXT("vendor_tells"), TEXT("Vendor Tells"), 6, {FromSender(3, TEXT("vendor"))}),
		};
	}

	struct FState
	{
		/** Per filter: the windows it is unticked in (bit W). */
		TArray<uint8> Hidden;
		/** The filters with any window unticked, and all their windows together. */
		TArray<int32> Active;
		uint8 AnyWindow = 0;
		bool bLoaded = false;
		FString LoadedFrom;
		FCounts Counts;
	};

	void Index(FState& S)
	{
		S.Active.Reset();
		S.AnyWindow = 0;
		for (int32 I = 0; I < S.Hidden.Num(); ++I)
		{
			if (S.Hidden[I])
			{
				S.Active.Add(I);
				S.AnyWindow |= S.Hidden[I];
			}
		}
	}

	FState& State()
	{
		static FState S;
		// Read once, and again when the settings file is another one (tests put their own in place of the player's).
		if (!S.bLoaded || S.LoadedFrom != GGameUserSettingsIni)
		{
			S.bLoaded = true;
			S.LoadedFrom = GGameUserSettingsIni;
			S.Hidden.Init(0, Filters().Num());
			FString Text = PersonalUIDefaultLayout::IsEnabled() ? DefaultText : TEXT("");
			if (GConfig)
			{
				GConfig->GetString(SettingsSection, SettingsKey, Text, GGameUserSettingsIni);
			}
			{
				TArray<FString> Parts;
				Text.ParseIntoArray(Parts, TEXT(","));
				for (const FString& Part : Parts)
				{
					FString Key, Mask;
					const int32 I = Part.Split(TEXT(":"), &Key, &Mask) ? FindFilter(Key.TrimStartAndEnd()) : INDEX_NONE;
					if (I != INDEX_NONE)
					{
						S.Hidden[I] = uint8(FCString::Atoi(*Mask) & 0x1f);
					}
				}
			}
			Index(S);
		}
		return S;
	}

	void Save(const FState& S)
	{
		TArray<FString> Parts;
		for (int32 I = 0; I < S.Hidden.Num(); ++I)
		{
			if (S.Hidden[I])
			{
				Parts.Add(FString::Printf(TEXT("%s:%d"), Filters()[I].Key, S.Hidden[I]));
			}
		}
		if (GConfig)
		{
			GConfig->SetString(SettingsSection, SettingsKey, *FString::Join(Parts, TEXT(",")), GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	void Log(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Chat filters %s"), *Line);
	}

	/** The headings You Cast (3) and Others Cast (4): their filters decide a line before All Casts. */
	bool IsCastGroup(int32 Heading)
	{
		return Heading == 3 || Heading == 4;
	}
}

namespace PersonalUIChatFilters
{
using namespace PersonalUIChatFiltersData;

const TArray<FString>& Headings()
{
	static const TArray<FString> List = {TEXT("Attacks on You"), TEXT("Attacks on Your Target"), TEXT("Misc"), TEXT("You Cast"), TEXT("Others Cast"),
		TEXT("Recharge"), TEXT("Messages")};
	return List;
}

const TArray<FFilter>& Filters()
{
	static const TArray<FFilter> List = MakeFilters();
	return List;
}

int32 FindFilter(const FString& Key)
{
	return Filters().IndexOfByPredicate([&Key](const FFilter& F) { return Key == F.Key; });
}

bool IsShown(int32 Window, int32 Filter)
{
	const FState& S = State();
	return !S.Hidden.IsValidIndex(Filter) || Window < 0 || Window >= NumWindows || (S.Hidden[Filter] & (1u << Window)) == 0;
}

void SetShown(int32 Window, int32 Filter, bool bShown, const TCHAR* Source)
{
	FState& S = State();
	if (!S.Hidden.IsValidIndex(Filter) || Window < 0 || Window >= NumWindows)
	{
		return;
	}
	const uint8 Before = S.Hidden[Filter];
	S.Hidden[Filter] = bShown ? uint8(Before & ~(1u << Window)) : uint8(Before | (1u << Window));
	if (S.Hidden[Filter] == Before)
	{
		return;
	}
	Index(S);
	{
		PersonalUISettingsSave::FHold Hold(TEXT("Chat filter"));
		Save(S);
	}
	Log(FString::Printf(TEXT("%s window %d %s (%s)"), Filters()[Filter].Key, Window, bShown ? TEXT("on") : TEXT("off"), Source));
}

void Defaults(const TCHAR* Source)
{
	FState& S = State();
	// gvbz's default (2026-12-16) in place of every box ticked.
	const TArray<uint8> Before = S.Hidden;
	for (uint8& H : S.Hidden)
	{
		H = 0;
	}
	TArray<FString> Parts;
	FString(PersonalUIDefaultLayout::IsEnabled() ? DefaultText : TEXT("")).ParseIntoArray(Parts, TEXT(","));
	for (const FString& Part : Parts)
	{
		FString Key, Mask;
		const int32 I = Part.Split(TEXT(":"), &Key, &Mask) ? FindFilter(Key.TrimStartAndEnd()) : INDEX_NONE;
		if (I != INDEX_NONE)
		{
			S.Hidden[I] = uint8(FCString::Atoi(*Mask) & 0x1f);
		}
	}
	if (S.Hidden == Before)
	{
		return;
	}
	Index(S);
	{
		PersonalUISettingsSave::FHold Hold(TEXT("Chat filters Defaults"));
		Save(S);
	}
	Log(FString::Printf(TEXT("Defaults (%s)"), Source));
}

bool AnyHidden()
{
	return State().Active.Num() > 0;
}

bool Matches(int32 Filter, const FString& Text, const FString& Sender, int32 ChatType, const FString& SenderType)
{
	if (!Filters().IsValidIndex(Filter))
	{
		return false;
	}
	for (const FACEPluginChatFilter& R : Filters()[Filter].Rules)
	{
		++State().Counts.Rules;
		if (UACEPluginSubsystem::MatchesPluginChat(R, Text, Sender, ChatType, SenderType))
		{
			return true;
		}
	}
	return false;
}

uint8 HiddenWindows(const UACEPluginSubsystem* Plugins, const FString& Text, const FString& Sender, int32 ChatType)
{
	if (!FPersonalNewInterface::IsActive())
	{
		return 0;
	}
	FState& S = State();
	if (S.Active.Num() == 0)
	{
		return 0;
	}
	++S.Counts.Lines;
	// The sender's kind as the plugin's rules see it: the server's for no sender; a lookup over the world's objects only for a rule
	// that asks for another kind, on a line of its type.
	const FString Server = TEXT("server"), Other = TEXT("-");
	FString Looked;
	bool bLooked = false;
	auto LineMatches = [&](int32 I)
	{
		for (const FACEPluginChatFilter& R : Filters()[I].Rules)
		{
			if (R.ChatType != INDEX_NONE && R.ChatType != ChatType)
			{
				continue;
			}
			const FString* Kind = &Other;
			if (R.SenderType == Server)
			{
				if (!Sender.IsEmpty())
				{
					continue;
				}
				Kind = &Server;
			}
			else if (!R.SenderType.IsEmpty())
			{
				if (!bLooked)
				{
					bLooked = true;
					Looked = Sender.IsEmpty() ? Server : Plugins ? Plugins->PluginChatSenderType(Sender) : FString(TEXT("unknown"));
				}
				Kind = &Looked;
			}
			++S.Counts.Rules;
			if (UACEPluginSubsystem::MatchesPluginChat(R, Text, Sender, ChatType, *Kind))
			{
				return true;
			}
		}
		return false;
	};
	// (gvbz, 2026-12-15) All Casts decides only the cast lines no filter of You Cast or Others Cast matches; a line one of
	// those matches is decided by it alone (before, any unticked filter that matched hid the line: You Cast ticked did not show the
	// character's own casts while All Casts was unticked). It is looked at last, and only when it could hide more.
	const int32 AllCasts = FindFilter(TEXT("all_casts"));
	uint8 Hidden = 0;
	for (const int32 I : S.Active)
	{
		const uint8 Mask = S.Hidden[I];
		if (I == AllCasts || (Hidden & Mask) == Mask)
		{
			continue;
		}
		if (LineMatches(I))
		{
			Hidden |= Mask;
		}
	}
	if (S.Hidden.IsValidIndex(AllCasts) && (Hidden & S.Hidden[AllCasts]) != S.Hidden[AllCasts] && LineMatches(AllCasts))
	{
		bool bCastGroup = false;
		for (int32 I = 0; I < Filters().Num() && !bCastGroup; ++I)
		{
			bCastGroup = IsCastGroup(Filters()[I].Heading) && LineMatches(I);
		}
		if (!bCastGroup)
		{
			Hidden |= S.Hidden[AllCasts];
		}
	}
	return Hidden;
}

FCounts CountsForTests()
{
	return State().Counts;
}

void ReloadForTests()
{
	FState& S = State();
	S.bLoaded = false;
	State().Counts = FCounts();
}
}

uint8 FPersonalNewInterface::ChatFilterHidden(const UACEPluginSubsystem* Plugins, const FString& Text, const FString& Sender, int32 ChatType)
{
	return PersonalUIChatFilters::HiddenWindows(Plugins, Text, Sender, ChatType);
}
