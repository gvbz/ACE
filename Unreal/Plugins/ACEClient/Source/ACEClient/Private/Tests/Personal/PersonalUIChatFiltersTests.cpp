#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "ACERetailChat.h"
#include "Personal/UI/PersonalUIChatFilters.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIHeadTable.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"

/**
 * Plan 54 (2026-12-14): the chat filters of Settings, Chat. The 32 filters against lines of their kind and of a neighboring kind (the
 * game's wording: the client's combat lines, the server's messages, the plugin's examples); a filter unticked for one window through his
 * HandleChatMessage (hidden there, shown in the others; a channel unticked stays hidden); every box ticked: no matching; saved and
 * loaded; Defaults; the new interface off; the cost of a matched line; and the page (the rows, the head in place, the wheel, a box, the
 * names cut with an ellipsis). The pictures are in the Settings picture tests.
 */
namespace PersonalUIChatFiltersTests
{
	using namespace PersonalUIChatTests;
	namespace CF = PersonalUIChatFilters;
	namespace T = ACEChatMessageType;

	struct FLine
	{
		FString Text;
		int32 Type = T::Magic;
		FString Sender;
		FString SenderType = TEXT("server");
	};

	struct FCase
	{
		const TCHAR* Key;
		TArray<FLine> Yes;
		FLine No;
	};

	FLine L(const TCHAR* Text, int32 Type, const TCHAR* Sender = TEXT(""), const TCHAR* SenderType = TEXT("server"))
	{
		return FLine{Text, Type, Sender, SenderType};
	}

	TArray<FCase> Cases()
	{
		const FLine Melee = L(TEXT("Ivory Gromnie bites your upper leg for 12 points of piercing damage!"), T::CombatEnemy);
		const FLine Hit = L(TEXT("You slash Testing Dummy for 45 points of slashing damage!"), T::CombatSelf);
		const FLine SpellOnYou = L(TEXT("Drudge Ravener blasts you for 50 points with Flame Bolt VII."), T::Magic);
		const FLine YourSpell = L(TEXT("You blast Drudge Ravener for 120 points with Flame Bolt VII."), T::Magic);
		const FLine Resist = L(TEXT("You resist the spell cast by Drudge Ravener"), T::Magic);
		const FLine Resisted = L(TEXT("Drudge Ravener resists your spell"), T::Magic);
		const FLine FailsYou = L(TEXT("Imperil Other VI fails to affect you because you are not a player killer!"), T::Magic);
		const FLine YouFail = L(TEXT("You fail to affect Drudge Ravener because you are not a player killer!"), T::Magic);
		const FLine Periodic = L(TEXT("You receive 40 points of periodic fire damage."), T::Magic);
		const FLine PeriodicHeal = L(TEXT("You receive 20 points of periodic healing."), T::Magic);
		const FLine Evaded = L(TEXT("You evaded Ivory Gromnie!"), T::CombatEnemy);
		const FLine AttackEvaded = L(TEXT("Testing Dummy evaded your attack!"), T::CombatSelf);
		const FLine Aetheria = L(TEXT("Aetheria surges on Drudge Ravener with the power of Surge of Destruction!"), T::Spellcasting);
		const FLine Dirty = L(TEXT("Dirty Fighting! Gvbz delivers a Bleeding Assault to Drudge Ravener!"), T::Magic);
		const FLine Expired = L(TEXT("The spell Strength Self VI on Gvbz has expired."), T::Magic);
		const FLine SelfBuff = L(TEXT("You cast Strength Self VI on yourself"), T::Magic);
		const FLine OtherBuff = L(TEXT("You cast Strength Other VIII on Gvbz"), T::Magic);
		const FLine OthersCast = L(TEXT("Gvbz cast Strength Other VIII on you."), T::Magic);
		const FLine HealSelf = L(TEXT("You cast Heal Self VII and restore 80 points of your health."), T::Magic);
		const FLine Regen = L(TEXT("Gvbz casts Heal Other VII and restores 80 points of your health."), T::Magic);
		const FLine Drain = L(TEXT("Gvbz casts Drain Health Other VI on you and drains 40 points of your health."), T::Magic);
		const FLine Potion = L(TEXT("The Mana Potion restores 80 points of your Mana."), T::Magic);
		const FLine Comps = L(TEXT("The spell consumed the following components: Lead Scarab, Powdered Quartz"), T::Magic);
		const FLine Fizzle = L(TEXT("Your spell fizzled."), T::Magic);
		const FLine Salvage = L(TEXT("You obtain 10 Steel (ws 10.00) using your knowledge of Salvaging."), T::Salvaging);
		const FLine NpcTell = L(TEXT("Welcome, traveler."), T::Tell, TEXT("Ambassador Fehyin"), TEXT("npc"));
		const FLine VendorTell = L(TEXT("Pleasure doing business!"), T::Tell, TEXT("Thomas the Squire"), TEXT("vendor"));
		FLine Salvage0 = Salvage;
		Salvage0.Type = T::Broadcast;
		FLine NpcAsVendor = NpcTell;
		NpcAsVendor.SenderType = TEXT("vendor");
		FLine VendorAsNpc = VendorTell;
		VendorAsNpc.SenderType = TEXT("npc");
		return {
			{TEXT("spell_dmg_you"), {SpellOnYou}, YourSpell},
			{TEXT("melee_dmg_you"), {Melee}, Hit},
			{TEXT("you_evaded"), {Evaded}, AttackEvaded},
			{TEXT("you_resist"), {Resist}, Resisted},
			{TEXT("fails_you"), {FailsYou}, YouFail},
			{TEXT("periodic_dmg"), {Periodic, L(TEXT("You receive 30 points of periodic harm."), T::Magic)}, PeriodicHeal},
			{TEXT("dmg_target"), {Hit}, Melee},
			{TEXT("resisted"), {Resisted}, Resist},
			{TEXT("evaded_you"), {AttackEvaded}, Evaded},
			{TEXT("deaths"), {L(TEXT("You obliterate Drudge Ravener!"), T::Broadcast), L(TEXT("Drudge Ravener died!"), T::Broadcast),
				L(TEXT("Testgoon was killed by Ivory Gromnie."), T::Broadcast)}, L(TEXT("Welcome to Asheron's Call!"), T::Broadcast)},
			{TEXT("all_casts"), {OthersCast, SelfBuff}, Fizzle},
			{TEXT("spell_words"), {L(TEXT("Malar Zhavik"), T::Spellcasting, TEXT("Gvbz"), TEXT("player"))}, L(TEXT("Malar Zhavik"), T::Speech, TEXT("Gvbz"), TEXT("player"))},
			{TEXT("comps"), {Comps}, Expired},
			{TEXT("aetheria"), {Aetheria}, Dirty},
			{TEXT("cloak"), {L(TEXT("Your cloak reduced the damage from 120 down to 0!"), T::Magic), L(TEXT("The cloak of Gvbz weaves the magic of Shroud of Darkness!"), T::Spellcasting)}, Fizzle},
			{TEXT("dirty"), {Dirty}, Aetheria},
			{TEXT("salvage"), {Salvage}, Salvage0},
			{TEXT("expired"), {Expired}, SelfBuff},
			{TEXT("you_cast"), {OtherBuff, SelfBuff}, OthersCast},
			{TEXT("you_fail"), {YouFail}, FailsYou},
			{TEXT("fizzle"), {Fizzle}, SelfBuff},
			{TEXT("self_buffs"), {SelfBuff}, OtherBuff},
			{TEXT("heal_self"), {HealSelf}, Regen},
			{TEXT("you_dmg_spell"), {YourSpell, L(TEXT("Critical hit! You singe Drudge Skulker for 85 points with Flame Bolt VII."), T::Magic)}, SpellOnYou},
			{TEXT("drain_you"), {Drain}, Regen},
			{TEXT("regen"), {Regen}, Drain},
			{TEXT("stam_regen"), {L(TEXT("Gvbz casts Revitalize Other VI and gives you 50 points of your Stamina."), T::Magic)}, Potion},
			{TEXT("heal_kit"), {L(TEXT("You heal yourself for 60 Health points with Treated Healing Kit."), T::Magic), L(TEXT("Gvbz heals you for 50 Health points."), T::Magic)}, HealSelf},
			{TEXT("periodic_heal"), {PeriodicHeal}, Periodic},
			{TEXT("consumable"), {Potion}, Comps},
			{TEXT("npc_tells"), {NpcTell}, VendorTell},
			{TEXT("vendor_tells"), {VendorTell}, NpcTell},
		};
	}

	bool Match(const TCHAR* Key, const FLine& Line)
	{
		return CF::Matches(CF::FindFilter(Key), Line.Text, Line.Sender, Line.Type, Line.SenderType);
	}

	FIntRect RectOf(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget)
		{
			return FIntRect();
		}
		const FGeometry& G = Widget->GetPaintSpaceGeometry();
		const FVector2f P = G.GetAbsolutePosition(), S = G.GetAbsoluteSize();
		const FIntPoint Min(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y));
		return FIntRect(Min, Min + FIntPoint(FMath::RoundToInt(S.X), FMath::RoundToInt(S.Y)));
	}

	FIntRect PlacedRect(const TSharedRef<SPersonalUISettingsPage>& Page, const FString& Name)
	{
		const FIntRect* R = Page->GetPlaced().Find(Name);
		return R ? *R : FIntRect();
	}

	uint64 TypeBit(int32 Type)
	{
		return 1ull << (uint32(Type) & 63);
	}

	int32 Count(TConstArrayView<FACEChatDisplayLine> Lines, const FString& Text)
	{
		int32 N = 0;
		for (const FACEChatDisplayLine& Each : Lines)
		{
			N += Each.Text.Contains(Text) ? 1 : 0;
		}
		return N;
	}

	/** A settings file of the test's own, never written; the filters read from it. */
	struct FIni
	{
		FString PreviousIni;
		FConfigFile File;
		explicit FIni(const TCHAR* Name)
		{
			PreviousIni = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			CF::ReloadForTests();
		}
		~FIni()
		{
			GGameUserSettingsIni = PreviousIni;
			CF::ReloadForTests();
		}
	};
}

// ---------------------------------------------------------------------------------------------------------------------------
// The filters: the plugin's list, and each against a line of its kind and a line of a neighboring kind

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatFiltersRulesTest, "ACE.Personal.UI.ChatFilters.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatFiltersRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatFiltersTests;
	// Plan 54's list, in order.
	const TArray<FString> Plan = {TEXT("Spell Damage"), TEXT("Melee and Missile Damage"), TEXT("You Evaded"), TEXT("You Resist a Spell"), TEXT("Fails to Affect You"),
		TEXT("Periodic Damage"), TEXT("Damage"), TEXT("Your Spell Resisted"), TEXT("Your Attack Evaded"), TEXT("Death Messages"), TEXT("All Casts"), TEXT("Spell Words"),
		TEXT("Burned Components"), TEXT("Aetheria Surge"), TEXT("Cloak"), TEXT("Dirty Fighting"), TEXT("Salvage"), TEXT("Spell Expired"), TEXT("You Cast"),
		TEXT("You Fail to Affect"), TEXT("Spell Fizzle"), TEXT("Self Buffs"), TEXT("Heal Self"), TEXT("Your Damage Spells"), TEXT("Drain Spells on You"),
		TEXT("Regen Spells"), TEXT("Stamina Regen Spells"), TEXT("Healing Kits"), TEXT("Periodic Healing"), TEXT("Food and Potions"), TEXT("NPC Tells"), TEXT("Vendor Tells")};
	const TArray<int32> PlanHeadings = {0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6};
	TestEqual(TEXT("32 filters, as the plugin's source has"), CF::Filters().Num(), 32);
	TestEqual(TEXT("7 headings"), FString::Join(CF::Headings(), TEXT("|")),
		FString(TEXT("Attacks on You|Attacks on Your Target|Misc|You Cast|Others Cast|Recharge|Messages")));
	for (int32 I = 0; I < FMath::Min(Plan.Num(), CF::Filters().Num()); ++I)
	{
		TestEqual(FString::Printf(TEXT("filter %d: the plan's name"), I), FString(CF::Filters()[I].Name), Plan[I]);
		TestEqual(FString::Printf(TEXT("%s: under the plan's heading"), *Plan[I]), CF::Filters()[I].Heading, PlanHeadings[I]);
	}
	const TArray<FCase> List = Cases();
	TestEqual(TEXT("a case for every filter"), List.Num(), CF::Filters().Num());
	for (const FCase& C : List)
	{
		if (!TestTrue(FString(C.Key) + TEXT(": a filter"), CF::FindFilter(C.Key) != INDEX_NONE))
		{
			continue;
		}
		for (const FLine& Y : C.Yes)
		{
			TestTrue(FString::Printf(TEXT("%s matches \"%s\" (type %d)"), C.Key, *Y.Text, Y.Type), Match(C.Key, Y));
		}
		TestFalse(FString::Printf(TEXT("%s does not match \"%s\" (type %d, %s)"), C.Key, *C.No.Text, C.No.Type, *C.No.SenderType), Match(C.Key, C.No));
	}
	// The sender: a server rule never matches a player's line; case as the plugin has it.
	TestFalse(TEXT("a server rule does not match a player's line of the same words"),
		Match(TEXT("spell_dmg_you"), L(TEXT("Drudge Ravener blasts you for 50 points with Flame Bolt VII."), T::Magic, TEXT("Gvbz"), TEXT("player"))));
	TestTrue(TEXT("case ignored where the plugin ignores it"), Match(TEXT("you_evaded"), L(TEXT("YOU EVADED Ivory Gromnie!"), T::CombatEnemy)));
	TestFalse(TEXT("Your Damage Spells: \"You \" case sensitive, as the plugin has it"), Match(TEXT("you_dmg_spell"), L(TEXT("you blast Drudge Ravener for 120 points with Flame Bolt VII."), T::Magic)));
	TestFalse(TEXT("Healing Kits: \" heal \" case sensitive, as the plugin has it"), Match(TEXT("heal_kit"), L(TEXT("You Heal yourself for 60 Health points."), T::Magic)));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Plan 57 (gvbz, 2026-12-15): You Cast and Others Cast decide their lines; All Casts only the cast lines none of them matches. The other
// pairs of filters that match one line, each with its example (both hide it, as before).

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatFiltersCastGroupsTest, "ACE.Personal.UI.ChatFilters.CastGroups",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatFiltersCastGroupsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatFiltersTests;
	FIni Ini(TEXT("PersonalUIChatFiltersCastGroups.ini"));
	const bool bWasActive = FPersonalNewInterface::IsActive();
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(bWasActive); };
	const int32 AllCasts = CF::FindFilter(TEXT("all_casts")), YouCast = CF::FindFilter(TEXT("you_cast")), Regen = CF::FindFilter(TEXT("regen"));
	const FLine Own = L(TEXT("You cast Strength Other VI on Gvbz."), T::Magic);
	const FLine OwnSelf = L(TEXT("You cast Strength Self VI on yourself."), T::Magic);
	const FLine Other = L(TEXT("Olthoi Warrior casts Imperil Other VI on Gvbz."), T::Magic);
	const FLine Healed = L(TEXT("Gvbz casts Heal Other VI on you and restores 80 points of your Health."), T::Magic);
	const FLine Resist = L(TEXT("You resist the spell cast by Olthoi Warrior."), T::Magic);
	auto Hidden = [](const FLine& Line) { return int32(CF::HiddenWindows(nullptr, Line.Text, Line.Sender, Line.Type)); };
	TestTrue(TEXT("the character's own cast matches both All Casts and You Cast (the overlap)"), Match(TEXT("all_casts"), Own) && Match(TEXT("you_cast"), Own));

	// You Cast ticked, All Casts unticked (Main): the character's own casts show.
	CF::SetShown(0, AllCasts, false, TEXT("test"));
	TestEqual(TEXT("You Cast ticked, All Casts unticked: the own cast shows in Main"), Hidden(Own), 0);
	TestEqual(TEXT("the same for a self buff (Self Buffs, ticked)"), Hidden(OwnSelf), 0);
	TestEqual(TEXT("an Others Cast line (Regen Spells, ticked) shows"), Hidden(Healed), 0);
	TestEqual(TEXT("a cast no You Cast or Others Cast filter matches: All Casts hides it"), Hidden(Other), 1);
	TestEqual(TEXT("another pair is unchanged: You Resist a Spell ticked, All Casts unticked, the line hidden"), Hidden(Resist), 1);
	// The reverse: All Casts ticked, You Cast unticked: the own casts are hidden.
	CF::SetShown(0, AllCasts, true, TEXT("test"));
	CF::SetShown(0, YouCast, false, TEXT("test"));
	TestEqual(TEXT("All Casts ticked, You Cast unticked: the own cast hidden in Main"), Hidden(Own), 1);
	TestEqual(TEXT("an other's cast still shows"), Hidden(Other), 0);
	// An Others Cast filter unticked hides its line whatever All Casts says.
	CF::SetShown(0, YouCast, true, TEXT("test"));
	CF::SetShown(0, Regen, false, TEXT("test"));
	TestEqual(TEXT("Regen Spells unticked: its line hidden with All Casts ticked"), Hidden(Healed), 1);
	CF::SetShown(0, AllCasts, false, TEXT("test"));
	CF::SetShown(0, Regen, true, TEXT("test"));
	TestEqual(TEXT("Regen Spells ticked, All Casts unticked: its line shows"), Hidden(Healed), 0);
	// Windows apart: All Casts unticked in window 2 only, You Cast unticked in window 3 only.
	CF::Defaults(TEXT("test"));
	CF::SetShown(2, AllCasts, false, TEXT("test"));
	CF::SetShown(3, YouCast, false, TEXT("test"));
	TestEqual(TEXT("per window: the own cast hidden only where You Cast is unticked"), Hidden(Own), 1 << 3);
	TestEqual(TEXT("per window: an other's cast hidden only where All Casts is unticked"), Hidden(Other), 1 << 2);
	CF::Defaults(TEXT("test"));

	// The other pairs that can match one line (the report's list): both filters match the example.
	struct FPair
	{
		const TCHAR* A;
		const TCHAR* B;
		FLine Line;
	};
	const FPair Pairs[] = {
		{TEXT("all_casts"), TEXT("you_resist"), Resist},
		{TEXT("you_cast"), TEXT("self_buffs"), OwnSelf},
		{TEXT("you_cast"), TEXT("heal_self"), L(TEXT("You cast Heal Self VI and restore 80 points of your Health."), T::Magic)},
		{TEXT("regen"), TEXT("stam_regen"), L(TEXT("Gvbz casts Revitalize Other VI on you and restores 80 points of your Stamina."), T::Magic)},
		{TEXT("stam_regen"), TEXT("consumable"), L(TEXT("The Stamina Elixir restores 50 points of your Stamina."), T::Magic)},
		{TEXT("heal_kit"), TEXT("you_dmg_spell"), L(TEXT("You heal yourself for 35 Health points with Treated Healing Kit."), T::Magic)},
	};
	for (const FPair& P : Pairs)
	{
		TestTrue(FString::Printf(TEXT("%s and %s both match \"%s\""), P.A, P.B, *P.Line.Text), Match(P.A, P.Line) && Match(P.B, P.Line));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The windows: a filter unticked for one window, a channel unticked, every box ticked, saved and loaded, Defaults, the new interface off

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatFiltersWindowsTest, "ACE.Personal.UI.ChatFilters.Windows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatFiltersWindowsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatFiltersTests;
	FChatWorld W(TEXT("PersonalUIChatFilters"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	CF::ReloadForTests();
	ON_SCOPE_EXIT { CF::ReloadForTests(); };
	const uint64 All = ~0ull;
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, {All, All, All, All, All});
	const int32 Melee = CF::FindFilter(TEXT("melee_dmg_you")), Damage = CF::FindFilter(TEXT("dmg_target"));
	const FString Bite = TEXT("Ivory Gromnie bites your upper leg for 12 points of piercing damage!");
	const FString Slash = TEXT("You slash Testing Dummy for 45 points of slashing damage!");
	auto Seen = [&W](const FString& Text)
	{
		TArray<int32> N;
		for (int32 Window = 0; Window < 5; ++Window)
		{
			N.Add(Count(W.Store(Window), Text));
		}
		return N;
	};

	// Every box ticked: the line in every window, nothing matched.
	TestFalse(TEXT("all boxes start ticked"), CF::AnyHidden());
	CF::FCounts Before = CF::CountsForTests();
	W.Line(Bite, T::CombatEnemy);
	TestEqual(TEXT("all ticked: the line in all five windows"), Seen(Bite), TArray<int32>({1, 1, 1, 1, 1}));
	TestEqual(TEXT("all ticked: no line matched"), CF::CountsForTests().Lines, Before.Lines);
	TestEqual(TEXT("all ticked: no rule tested"), CF::CountsForTests().Rules, Before.Rules);

	// Melee and Missile Damage and Damage unticked for Main only.
	CF::SetShown(0, Melee, false, TEXT("test"));
	CF::SetShown(0, Damage, false, TEXT("test"));
	TestFalse(TEXT("Melee and Missile Damage unticked for Main"), CF::IsShown(0, Melee));
	TestTrue(TEXT("and ticked for window 1"), CF::IsShown(1, Melee));
	Before = CF::CountsForTests();
	W.Line(Bite, T::CombatEnemy);
	TestEqual(TEXT("a hit on you: absent from Main, in windows 1 to 4"), Seen(Bite), TArray<int32>({1, 2, 2, 2, 2}));
	TestEqual(TEXT("the line matched once, not once per window"), CF::CountsForTests().Lines, Before.Lines + 1);
	W.Line(Slash, T::CombatSelf);
	TestEqual(TEXT("your hit: absent from Main, in windows 1 to 4"), Seen(Slash), TArray<int32>({0, 1, 1, 1, 1}));
	W.Line(TEXT("You evaded Ivory Gromnie!"), T::CombatEnemy);
	TestEqual(TEXT("an evade (another filter, ticked) still in Main"), Count(W.Store(0), TEXT("You evaded Ivory Gromnie!")), 1);
	// A channel unticked: the line stays hidden there whatever the filter says (Melee is ticked for window 2).
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, {All, All, All & ~TypeBit(T::CombatEnemy), All, All});
	W.Line(Bite, T::CombatEnemy);
	TestEqual(TEXT("window 2 without Combat: hidden there though its filter box is ticked"), Seen(Bite), TArray<int32>({1, 3, 2, 3, 3}));
	FPersonalNewInterface::SetRetailChatFilters(W.Binder, {All, All, All, All, All});
	// Death messages are in Gameplay, which Main always shows: the filter still hides them there.
	const int32 Deaths = CF::FindFilter(TEXT("deaths"));
	CF::SetShown(0, Deaths, false, TEXT("test"));
	W.Line(TEXT("You obliterate Ivory Gromnie!"), T::Broadcast);
	TestEqual(TEXT("a kill line: hidden from Main (Gameplay is Always), in window 1"), Seen(TEXT("You obliterate Ivory Gromnie!")), TArray<int32>({0, 1, 1, 1, 1}));
	// NPC tells: the sender's kind from the world's objects.
	{
		FACEWorldObject Npc;
		Npc.Guid = 0x80000101;
		Npc.Name = TEXT("Ambassador Fehyin");
		Npc.ItemType = ACEItemType::Creature;
		FPersonalNewInterface::AddWorldObjectForTests(*W.Session, Npc);
		const int32 Tells = CF::FindFilter(TEXT("npc_tells"));
		CF::SetShown(3, Tells, false, TEXT("test"));
		W.Line(TEXT("Welcome, traveler."), T::Tell, TEXT("Ambassador Fehyin"));
		W.Line(TEXT("Hello there."), T::Tell, TEXT("Somebody Else"));
		TestEqual(TEXT("an NPC's tell: hidden from window 3"), Seen(TEXT("Welcome, traveler.")), TArray<int32>({1, 1, 1, 0, 1}));
		TestEqual(TEXT("a tell from someone not near: in window 3"), Seen(TEXT("Hello there.")), TArray<int32>({1, 1, 1, 1, 1}));
		CF::SetShown(3, Tells, true, TEXT("test"));
	}

	// The cost of one matched line (the hook as his HandleChatMessage calls it).
	{
		const int32 N = 20000;
		const double T0 = FPlatformTime::Seconds();
		uint8 Any = 0;
		for (int32 I = 0; I < N; ++I)
		{
			Any |= FPersonalNewInterface::ChatFilterHidden(nullptr, Bite, FString(), T::CombatEnemy);
		}
		const double Us = (FPlatformTime::Seconds() - T0) / N * 1e6;
		TestEqual(TEXT("cost: the line hidden from Main"), int32(Any), 1);
		for (int32 I = 0; I < CF::Filters().Num(); ++I)
		{
			CF::SetShown(1, I, false, TEXT("test"));
		}
		const FString Plain = TEXT("Gvbz says, \"anyone selling a Shadow Sword?\"");
		const double T1 = FPlatformTime::Seconds();
		for (int32 I = 0; I < N; ++I)
		{
			Any |= FPersonalNewInterface::ChatFilterHidden(nullptr, Plain, FString(), T::Broadcast);
		}
		const double UsAll = (FPlatformTime::Seconds() - T1) / N * 1e6;
		AddInfo(FString::Printf(TEXT("Cost of one line: %.2f us with 3 filters unticked (a matched line); %.2f us with all 32 unticked for a window (a server line of type 0 that matches none: every rule of its type tested, Death Messages' pattern too)"), Us, UsAll));
		TestTrue(TEXT("cost: under 50 us a line"), Us < 50.0 && UsAll < 50.0);
		for (int32 I = 0; I < CF::Filters().Num(); ++I)
		{
			CF::SetShown(1, I, true, TEXT("test"));
		}
	}

	// Saved and loaded: the settings file has the unticked boxes; read again, the same boxes.
	{
		FString Stored;
		GConfig->GetString(TEXT("Personal.UI"), TEXT("ChatFilters"), Stored, GGameUserSettingsIni);
		TestEqual(TEXT("saved: [Personal.UI] ChatFilters, the unticked windows per filter"), Stored, FString(TEXT("melee_dmg_you:1,dmg_target:1,deaths:1")));
		CF::ReloadForTests();
		TestTrue(TEXT("loaded: Melee and Missile Damage unticked for Main"), !CF::IsShown(0, Melee) && CF::IsShown(1, Melee));
		TestTrue(TEXT("loaded: Damage and Death Messages unticked for Main"), !CF::IsShown(0, Damage) && !CF::IsShown(0, Deaths));
		int32 Hidden = 0;
		for (int32 I = 0; I < CF::Filters().Num(); ++I)
		{
			for (int32 Window = 0; Window < CF::NumWindows; ++Window)
			{
				Hidden += CF::IsShown(Window, I) ? 0 : 1;
			}
		}
		TestEqual(TEXT("loaded: three boxes unticked, no more"), Hidden, 3);
		W.Line(Bite, T::CombatEnemy);
		TestEqual(TEXT("loaded: a hit on you still absent from Main, in windows 1 to 4"), Seen(Bite), TArray<int32>({1, 4, 3, 4, 4}));
	}

	// The new interface off: nothing of this runs.
	{
		FPersonalNewInterface::SetActive(false);
		Before = CF::CountsForTests();
		TestEqual(TEXT("off: the hook hides nothing"), int32(FPersonalNewInterface::ChatFilterHidden(nullptr, Bite, FString(), T::CombatEnemy)), 0);
		W.Line(Slash, T::CombatSelf);
		TestEqual(TEXT("off: no line matched"), CF::CountsForTests().Lines, Before.Lines);
		TestEqual(TEXT("off: your hit in Main as today"), Count(W.Store(0), Slash), 1);
		FPersonalNewInterface::SetActive(true);
	}

	// Defaults (Settings, Chat): every filter box ticked again.
	PersonalUISettings::Defaults(EPersonalUISettingsPage::Chat, TEXT("test"));
	TestFalse(TEXT("Defaults: every box ticked"), CF::AnyHidden());
	FString Stored;
	GConfig->GetString(TEXT("Personal.UI"), TEXT("ChatFilters"), Stored, GGameUserSettingsIni);
	TestEqual(TEXT("Defaults: saved with nothing unticked"), Stored, FString());
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The page: the rows, the head in place, the box columns moved, the wheel, a box, the names

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIChatFiltersPageTest, "ACE.Personal.UI.ChatFilters.Page",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIChatFiltersPageTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIChatFiltersTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: skipped."));
		return true;
	}
	FIni Ini(TEXT("PersonalUIChatFiltersPage.ini"));
	PersonalUISettings::FEnv Env;
	TArray<FString> Calls;
	Env.ChatFilter = [](int32 W) { return W == 0 ? ACERetailChat::MainWindowDefault : ACERetailChat::FloatyDefaults[FMath::Clamp(W - 1, 0, 3)]; };
	Env.SetChatFilters = [&Calls](const TArray<uint64>&) { Calls.Add(TEXT("chat filters")); };
	Env.ChatOpacity = [] { return FVector2D(.5f, 1.f); };
	Env.SetChatOpacity = [](float, float) {};
	Env.Ask = [](const FString&, const TArray<FString>&, TFunction<void(const FString&)> Answer) { Answer(TEXT("Defaults")); };
	PersonalUISettings::SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		PersonalUISettings::SetEnvForTests(nullptr);
		PersonalUIScale::SetTestStep(0);
	};
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Settings"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const TSharedRef<SPersonalUISettingsPage> Page = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Chat);
		FChatScene Scene(SNew(SPersonalUIScaler)[Page], FPersonalUIPageArea::SectionBodyPx(Section, Step), false);
		Scene.Paint();
		const TSharedPtr<SPersonalUIScrollBox> Box = Page->GetScrollBox();
		const TSharedPtr<SPersonalUIHeadTable> Table = Page->GetHeadTable();
		if (!TestTrue(At + TEXT("the table and its box"), Box.IsValid() && Table.IsValid()))
		{
			continue;
		}
		auto Css = [Step](float V) { return PersonalUISizes::CssPx(V, Step); };
		const int32 BarPx = SPersonalUIScrollbar::ThicknessPx();

		// The rows: 15 channels, 7 headings, 32 filters; the filters' five boxes each, all ticked.
		const TArray<FString> FilterKeys = Page->GetCheckKeys().FilterByPredicate([](const FString& K) { return K.StartsWith(TEXT("f")) && K.Contains(TEXT("-")); });
		TestEqual(At + TEXT("five boxes for each of the 32 filters"), FilterKeys.Num(), 160);
		TestTrue(At + TEXT("every filter box ticked"), !FilterKeys.ContainsByPredicate([&Page](const FString& K) { return !Page->GetCheck(K)->IsChecked(); }));
		TestEqual(At + TEXT("the channels' boxes as before (75 less Main's Gameplay)"),
			Page->GetCheckKeys().FilterByPredicate([](const FString& K) { return K.Contains(TEXT(":")); }).Num(), 74);
		const FIntRect Row0 = PlacedRect(Page, TEXT("content:row 0")), First = PlacedRect(Page, TEXT("content:heading row 0"));
		const FIntRect Filter0 = PlacedRect(Page, TEXT("content:filter row 0")), Last = PlacedRect(Page, TEXT("content:filter row 31"));
		TestEqual(At + TEXT("the first heading follows the 15 channel rows"), First.Min.Y, Css(2.f * 29.f + 15.f * 29.f));
		TestTrue(At + TEXT("a filter row as high as a channel row (each edge rounded at the step)"), FMath::Abs(Filter0.Height() - Row0.Height()) <= 1 && FMath::Abs(Filter0.Height() - Css(29.f)) <= 1);
		TestEqual(At + TEXT("the last filter row ends the content (54 rows under the head)"), Last.Max.Y, Css(2.f * 29.f + 54.f * 29.f));
		for (int32 H = 0; H < CF::Headings().Num(); ++H)
		{
			const FIntRect R = PlacedRect(Page, FString::Printf(TEXT("content:heading row %d"), H));
			bool bBox = false;
			for (const TPair<FString, FIntRect>& P : Page->GetPlaced())
			{
				bBox |= P.Key.StartsWith(TEXT("content:check ")) && P.Value.Min.Y < R.Max.Y && P.Value.Max.Y > R.Min.Y;
			}
			TestFalse(At + CF::Headings()[H] + TEXT(": a heading has no boxes"), bBox);
			const FIntRect Line = PlacedRect(Page, FString::Printf(TEXT("content:heading line %d"), H));
			TestTrue(At + CF::Headings()[H] + TEXT(": the thin line under it, across the table"), Line.Max.Y == R.Max.Y && Line.Height() == 1 && Line.Min.X == 0);
		}
		// The five box columns moved left by the bar; a filter's boxes under the channels' ones.
		const FIntRect Check11 = PlacedRect(Page, TEXT("content:check 1:1"));
		TestEqual(At + TEXT("window 1's boxes moved left by the bar"), Check11.Min.X, Css(219.f + 92.73f + (51.05f - 20.f) / 2.f) - BarPx);
		TestEqual(At + TEXT("a filter's window 1 box under the channels' one"), PlacedRect(Page, TEXT("content:check f1-0")).Min.X, Check11.Min.X);
		TestEqual(At + TEXT("a filter's Main box under the channels' one"), PlacedRect(Page, TEXT("content:check f0-0")).Min.X, PlacedRect(Page, TEXT("content:check 0:1")).Min.X);
		TestTrue(At + TEXT("the table box scrolls (its bar)"), Box->IsNeeded());
		// The names: whole, and none reaches the Main box.
		const int32 MainBoxX = PlacedRect(Page, TEXT("content:check 0:1")).Min.X;
		const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Body());
		for (int32 I = 0; I < CF::Filters().Num(); ++I)
		{
			const FString Key = FString::Printf(TEXT("filter row %d"), I);
			const FIntRect R = PlacedRect(Page, TEXT("content:") + Key);
			const FString Shown = Page->GetRowText(Key);
			TestTrue(At + FString::Printf(TEXT("%s: shown whole or cut, within its place, before the Main box"), CF::Filters()[I].Name),
				(Shown == CF::Filters()[I].Name || Shown.EndsWith(TEXT("..."))) && R.Max.X <= MainBoxX && R.Min.X + PersonalUIText::DrawnWidthPx(Shown, Font, Step) <= R.Max.X);
		}
		const FString Long = TEXT("Melee and Missile Damage from Every Creature Near You");
		const FString Cut = SPersonalUISettingsPage::FitRowName(Long, Css(150.f), Step);
		TestTrue(At + TEXT("a name too long for its place is cut with ..."), Cut.EndsWith(TEXT("...")) && Cut.Len() < Long.Len() && PersonalUIText::DrawnWidthPx(Cut, Font, Step) <= Css(150.f));

		// The head stays in place; the rows scroll by the wheel to the end and back.
		const TSharedPtr<SWidget> Head = Table->GetChildren()->GetChildAt(1);
		const FIntRect HeadAt = RectOf(Head), BoxAt = RectOf(Box);
		TestEqual(At + TEXT("the head at the box's top"), HeadAt.Min.Y, BoxAt.Min.Y);
		int32 Notches = 0;
		while (Box->GetOffsetPx() < Box->MaxOffsetPx() && Notches < 100)
		{
			Scene.Wheel(Middle(BoxAt), -1.f);
			++Notches;
		}
		TestEqual(At + TEXT("the wheel scrolls to the end"), Box->GetOffsetPx(), Box->MaxOffsetPx());
		AddInfo(At + FString::Printf(TEXT("%d notches to the end (%.0f px)"), Notches, Box->GetOffsetPx()));
		TestEqual(At + TEXT("scrolled: the head where it was"), RectOf(Head), HeadAt);
		const FIntRect LastBox = RectOf(Page->GetCheck(TEXT("f4-31")));
		TestTrue(At + TEXT("scrolled: the last row's boxes in view"), LastBox.Min.Y >= HeadAt.Max.Y && LastBox.Max.Y <= BoxAt.Max.Y && LastBox.Max.X <= BoxAt.Max.X - BarPx);
		// A box ticked: in effect at once; the page keeps its place and is not built again.
		const int32 Built = Page->GetBuildCount();
		const float Offset = Box->GetOffsetPx();
		Scene.Click(Middle(LastBox));
		TestFalse(At + TEXT("a click on Vendor Tells' window 4 box unticks it at once"), CF::IsShown(4, 31));
		for (int32 I = 0; I < 3; ++I)
		{
			Page->Tick(Page->GetCachedGeometry(), 0.0, .016f);
			Scene.Paint();
		}
		TestEqual(At + TEXT("the page keeps its place"), Box->GetOffsetPx(), Offset);
		TestEqual(At + TEXT("the page not built again"), Page->GetBuildCount(), Built);
		// Back to the top by the wheel.
		while (Box->GetOffsetPx() > 0.f && Notches-- > -100)
		{
			Scene.Wheel(Middle(BoxAt), 1.f);
		}
		TestEqual(At + TEXT("the wheel scrolls back to the top"), Box->GetOffsetPx(), 0.f);
		// One row scrolled under the head: its box is gone (a click there does not reach it).
		Box->SetOffsetPx(float(Css(29.f)));
		Scene.Paint();
		const TSharedPtr<SPersonalUICheck> Under = Page->GetCheck(TEXT("1:0"));
		const bool bWas = Under->IsChecked();
		Calls.Reset();
		Scene.Click(Middle(RectOf(Under)));
		TestTrue(At + TEXT("a row under the head takes no click"), Under->IsChecked() == bWas && Calls.Num() == 0);
		TestTrue(At + TEXT("that row is under the head"), RectOf(Under).Max.Y <= HeadAt.Max.Y);
		// Defaults ticks every filter box again.
		PersonalUISettings::AskDefaults(EPersonalUISettingsPage::Chat, TEXT("test"));
		TestTrue(At + TEXT("Defaults: Vendor Tells' window 4 box ticked again"), CF::IsShown(4, 31) && !CF::AnyHidden());
		Scene.Paint();
		TestTrue(At + TEXT("Defaults: the page shows it"), Page->GetCheck(TEXT("f4-31"))->IsChecked());
	}
	return true;
}

#endif
