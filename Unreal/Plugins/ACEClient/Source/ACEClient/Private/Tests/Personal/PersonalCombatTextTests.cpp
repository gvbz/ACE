#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ScopeLock.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/GameInstance.h"
#include "ACEDatSubsystem.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SOverlay.h"
#include "ACEOpcodes.h"
#include "ACETypes.h"
#include "Protocol/ACECombatChat.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Personal/UI/PersonalCombatTextWidget.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIShortcutElements.h"

/**
 * Scrolling Combat Text (plan 52): the line forms, the placement (exact by 0xF7D2, and the selected monster only), the mode and the
 * subscription, the single-target spells of the DAT, the player's entries, the option, the motion and limits, and the pictures at the
 * five test steps.
 */
namespace PersonalCombatTextTests
{
	using namespace PersonalCombatText;

	/** A settings file of the test's own (never saved), the option on, the new interface on, a test clock and test sources. */
	struct FFixture
	{
		FString Previous;
		FConfigFile File;
		double Clock = 100.0;
		int32 Selected = 0;
		uint32 Capabilities = 0;
		TMap<FString, TArray<FCandidate>> Monsters;
		TSet<int32> SingleSpells;
		/** Every entry added (entries expire while the test clock jumps). */
		TArray<FEntry> Seen;

		explicit FFixture(bool bOn = true)
		{
			Previous = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / TEXT("CombatTextSettings.ini");
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			ClearTuningForTests();
			Reset();
			PersonalCombatTextView::Reset();
			PersonalCreatureWatch::SetClockForTests([this] { return Clock; });
			SetCandidatesForTests([this](const FString& Name)
			{
				const TArray<FCandidate>* Found = Monsters.Find(Name);
				return Found ? *Found : TArray<FCandidate>();
			});
			SetSelectedForTests([this] { return Selected; });
			SetAddedForTests([this](const FEntry& E) { Seen.Add(E); });
			SetSingleTargetForTests([this](int32 Spell) { return SingleSpells.Contains(Spell); });
			SetServerCapabilitiesForTests(TOptional<uint32>(Capabilities));
			PersonalCreatureWatch::SetHelpfulSpellForTests([](int32) { return false; });
			SetNewInterfaceForTests(true);
			if (bOn)
			{
				SetOn(true, TEXT("test"));
			}
		}
		~FFixture()
		{
			Reset();
			PersonalCombatTextView::Reset();
			SetCandidatesForTests(nullptr);
			SetSelectedForTests(nullptr);
			SetAddedForTests(nullptr);
			SetSingleTargetForTests(nullptr);
			SetServerCapabilitiesForTests(TOptional<uint32>());
			PersonalCreatureWatch::SetHelpfulSpellForTests(nullptr);
			SetPlaceSourceForTests(nullptr);
			PersonalCreatureWatch::SetObjectSourceForTests(nullptr);
			SetNewInterfaceForTests(TOptional<bool>());
			PersonalCreatureWatch::SetClockForTests(nullptr);
			GGameUserSettingsIni = Previous;
			ClearTuningForTests();
		}

		void SetCapabilities(uint32 Value)
		{
			Capabilities = Value;
			SetServerCapabilitiesForTests(TOptional<uint32>(Value));
		}

		/** The texts of the entries added on a target, the oldest first, joined by commas. */
		FString Texts(int32 Target) const
		{
			TArray<FString> Out;
			for (const FEntry& E : Seen)
			{
				if (E.Target == Target)
				{
					Out.Add(E.Text);
				}
			}
			return FString::Join(Out, TEXT(","));
		}

		/** Time passes and the tick flushes the lines that waited for their 0xF7D2. */
		void Pass(double Seconds)
		{
			Clock += Seconds;
			Flush(Clock);
		}

		/** Entries on a target, the oldest first. */
		TArray<FEntry> On(int32 Target) const
		{
			TArray<FEntry> Out;
			for (const FEntry& E : Entries())
			{
				if (E.Target == Target)
				{
					Out.Add(E);
				}
			}
			return Out;
		}
	};

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[Y * W + X]; }
	};

	bool SavePng(const FString& Path, const FPicture& Picture)
	{
		TArray<FColor> Opaque = Picture.Pixels;
		for (FColor& P : Opaque)
		{
			P.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Picture.W, Picture.H, Opaque, Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Png, *Path);
	}

	FString PictureDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI");
	}

	FString ThemeDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUITheme="), Dir) ? Dir : FString();
	}

	/** Offscreen at scale 1 (one Slate unit is one pixel), as the other picture tests draw. */
	FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size)
	{
		FPicture Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false);
		const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(1.f)[Content];
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			Renderer.DrawWidget(Target, Root, FVector2D(Size), 0.f);
		}
		FlushRenderingCommands();
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Out.Pixels);
		Out.W = Size.X;
		Out.H = Size.Y;
		Target->ReleaseResource();
		return Out;
	}

	const TCHAR* const Skulker = TEXT("Drudge Skulker");
	const TCHAR* const Dummy = TEXT("Testing Dummy");
	/** The grounds' group of five Drudge Skulkers, the lone dummy, the Mite Squib and the Minion Leader. */
	constexpr int32 Sk1 = 0x70000001, Sk2 = 0x70000002, Sk3 = 0x70000003, Sk4 = 0x70000004, Sk5 = 0x70000005, Dum = 0x70000010, Squib = 0x70000020, Leader = 0x70000030;
	/** Spells of the tests: a bolt and a damage over time spell (one target), a ring (untargeted), a volley and a blast. */
	constexpr int32 BoltSpell = 27, NetherSpell = 5356, RingSpell = 1784, VolleySpell = 1238, BlastSpell = 1785;

	void AddGrounds(FFixture& F)
	{
		F.Monsters.Add(Skulker, {{Sk1, 40.f}, {Sk2, 40.5f}, {Sk3, 41.f}, {Sk4, 41.5f}, {Sk5, 42.f}});
		F.Monsters.Add(Dummy, {{Dum, 20.f}});
		F.Monsters.Add(TEXT("Mite Squib"), {{Squib, 30.f}});
		F.Monsters.Add(TEXT("Minion Leader"), {{Leader, 30.f}});
		F.SingleSpells = {BoltSpell, NetherSpell};
	}

	FString RingLine(int32 Amount)
	{
		return FString::Printf(TEXT("You singe Drudge Skulker for %d points with Cassius' Ring of Fire."), Amount);
	}

	/** The entries added on these targets. */
	int32 Total(const FFixture& F, std::initializer_list<int32> Targets)
	{
		int32 N = 0;
		for (const FEntry& E : F.Seen)
		{
			for (const int32 T : Targets)
			{
				N += E.Target == T ? 1 : 0;
			}
		}
		return N;
	}
}

// Each line form parses: the monster's name (with spaces and apostrophes), the damage, the critical hit; the drain form; the lines
// that are not the player's damage, evades or resists, and the player's own evades and resists, give nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextLinesTest, "ACE.Personal.UI.CombatText.Lines",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextLinesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	struct FCase
	{
		FString Text;
		int32 Type;
		ELine Kind;
		const TCHAR* Name;
		int32 Amount;
		bool bCritical;
	};
	const int32 Magic = ACEChatMessageType::Magic, Self = ACEChatMessageType::CombatSelf, Enemy = ACEChatMessageType::CombatEnemy, Combat = ACEChatMessageType::Combat;
	const FCase Cases[] = {
		// The player's spell on a monster (SpellProjectile.cs): prefixes, a name with spaces, with an apostrophe, the augmentation's tail.
		{TEXT("You blast Drudge Skulker for 87 points with Lightning Bolt VI."), Magic, ELine::SpellDamage, Skulker, 87, false},
		{TEXT("Critical hit! You incinerate Mu-miyah Grave-robber for 412 points with Flame Bolt VII."), Magic, ELine::SpellDamage, TEXT("Mu-miyah Grave-robber"), 412, true},
		{TEXT("Critical hit! Overpower! You freeze Olthoi Soldier for 300 points with Frost Bolt VII. Your critical hit was avoided with their augmentation!"), Magic, ELine::SpellDamage, TEXT("Olthoi Soldier"), 300, true},
		{TEXT("Sneak Attack! You scorch Tusker's Guard for 15 points with Flame Bolt I."), Magic, ELine::SpellDamage, TEXT("Tusker's Guard"), 15, false},
		// The drain form (a vital-lowering projectile, and life magic's harm on another).
		{TEXT("With Harm Other VI you drain 120 points of health from Drudge Skulker."), Magic, ELine::SpellDamage, Skulker, 120, false},
		{TEXT("With Exhaustion Bolt you drain 40 points of stamina from Gromnie Lord's Guard."), Magic, ELine::SpellDamage, TEXT("Gromnie Lord's Guard"), 40, false},
		// A resist (WorldObject_Magic.cs).
		{TEXT("Gromnie Lord's Guard resists your spell"), Magic, ELine::Resist, TEXT("Gromnie Lord's Guard"), 0, false},
		// Damage over time (Monster_Combat.cs, with show_dot_messages): nether, Aetheria, bleed.
		{TEXT("You wither Shadow Child for 33 points of periodic nether damage!"), Magic, ELine::Dot, TEXT("Shadow Child"), 33, false},
		{TEXT("With Surge of Affliction you deplete 40 points of health from Drudge Skulker!"), Magic, ELine::Dot, Skulker, 40, false},
		{TEXT("You bleed Drudge Skulker for 12 points of periodic health damage!"), Self, ELine::Dot, Skulker, 12, false},
		// The client's lines of the physical hits (ACECombatChat) and the evade.
		{ACECombatChat::FormatAttackerNotification(Skulker, 0x1, .3f, 25, true, 0), Self, ELine::PhysicalHit, Skulker, 25, true},
		{ACECombatChat::FormatAttackerNotification(TEXT("Tusker's Guard"), 0x4, .01f, 1, false, 0x4), Self, ELine::PhysicalHit, TEXT("Tusker's Guard"), 1, false},
		{ACECombatChat::FormatAttackerNotification(Skulker, 0, 0.f, 0, false, 0), Self, ELine::PhysicalHit, Skulker, 0, false},
		{ACECombatChat::FormatEvasionAttacker(TEXT("Tusker's Guard")), Self, ELine::Evade, TEXT("Tusker's Guard"), 0, false},
		// Hits on the player: melee and missile (the client's line, with a body part or without), spells, the drain, damage over time.
		{ACECombatChat::FormatDefenderNotification(Skulker, 0x4, .2f, 18, 3, true, 0), Enemy, ELine::PlayerDamage, TEXT(""), 18, true},
		{ACECombatChat::FormatDefenderNotification(TEXT("Tusker's Guard"), 0x2, .05f, 1, 0, false, 0x2), Enemy, ELine::PlayerDamage, TEXT(""), 1, false},
		{TEXT("Critical hit! Drudge Shaman blasts you for 55 points with Lightning Bolt III."), Magic, ELine::PlayerDamage, TEXT(""), 55, true},
		{TEXT("Drudge Shaman scorches you for 20 points with Flame Bolt II. Your augmentation allows you to avoid a critical hit!"), Magic, ELine::PlayerDamage, TEXT(""), 20, false},
		{TEXT("Drudge Shaman casts Harm Self and drains 30 points of your health."), Magic, ELine::PlayerDamage, TEXT(""), 30, false},
		{TEXT("You receive 9 points of periodic nether damage."), Magic, ELine::PlayerDamage, TEXT(""), 9, false},
		{TEXT("You receive 7 points of periodic damage."), Combat, ELine::PlayerDamage, TEXT(""), 7, false},
		// Nothing: the player's own evades and resists, healing, a drain of stamina, a spell's restore, the Lifestone's protection.
		{TEXT("You resist the spell cast by Drudge Shaman"), Magic, ELine::None, TEXT(""), 0, false},
		{ACECombatChat::FormatEvasionDefender(Skulker), Enemy, ELine::None, TEXT(""), 0, false},
		{TEXT("You receive 9 points of periodic healing."), Combat, ELine::None, TEXT(""), 0, false},
		{TEXT("Drudge Shaman casts Exhaustion Self and drains 30 points of your stamina."), Magic, ELine::None, TEXT(""), 0, false},
		{TEXT("With Heal Other VI you restore 80 points of health to Gvbz."), Magic, ELine::None, TEXT(""), 0, false},
		{TEXT("The Lifestone's magic protects Drudge Skulker from the attack!"), Magic, ELine::None, TEXT(""), 0, false},
		{TEXT("You cast Heal Self VI and restore 80 points of your health."), Magic, ELine::None, TEXT(""), 0, false},
		// A spell line in another chat type is not read as one.
		{TEXT("You blast Drudge Skulker for 87 points with Lightning Bolt VI."), ACEChatMessageType::Speech, ELine::None, TEXT(""), 0, false},
	};
	for (const FCase& C : Cases)
	{
		const FLine L = ParseLine(C.Text, C.Type);
		const FString At = FString::Printf(TEXT("'%s' (type %d)"), *C.Text, C.Type);
		TestEqual(At + TEXT(": kind"), int32(L.Kind), int32(C.Kind));
		if (C.Kind != ELine::None)
		{
			TestEqual(At + TEXT(": name"), L.Name, FString(C.Name));
			TestEqual(At + TEXT(": damage"), L.Amount, C.Amount);
			TestEqual(At + TEXT(": critical"), L.bCritical, C.bCritical);
		}
	}
	return true;
}

// Exact placement by 0xF7D2 (server capability bit 64): a ring's five lines with five events in mixed order; an event before its line and
// after it, inside the window and outside it; a killing blow; a critical hit (a spell's and a melee hit's); damage over time on two of the same
// name; an event with no line (nothing); a gain (nothing); an event of another name's monster (no pair); a resist and an evade (the selected rule).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextExactTest, "ACE.Personal.UI.CombatText.Exact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextExactTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	FFixture F;
	AddGrounds(F);
	F.SetCapabilities(0x7FFFF);
	TestEqual(TEXT("Bit 64: exact"), int32(Mode()), int32(EMode::Exact));
	const double Ms = .001;
	// The ring: each line and its event within 4 ms, some events first, some after.
	OnHealthFeedback(Sk2, -80, 1);
	F.Clock += Ms;
	OnChat(RingLine(68), TEXT(""), ACEChatMessageType::Magic);
	OnChat(RingLine(80), TEXT(""), ACEChatMessageType::Magic);
	F.Clock += 3 * Ms;
	OnHealthFeedback(Sk1, -68, 1);
	OnHealthFeedback(Sk5, -108, 1);
	OnChat(RingLine(104), TEXT(""), ACEChatMessageType::Magic);
	OnChat(RingLine(74), TEXT(""), ACEChatMessageType::Magic);
	F.Clock += Ms;
	OnChat(RingLine(108), TEXT(""), ACEChatMessageType::Magic);
	OnHealthFeedback(Sk4, -74, 1);
	F.Clock += 4 * Ms;
	OnHealthFeedback(Sk3, -104, 1);
	F.Pass(1.0);
	TestEqual(TEXT("Ring: 68 on A"), F.Texts(Sk1), FString(TEXT("68")));
	TestEqual(TEXT("Ring: 80 on B"), F.Texts(Sk2), FString(TEXT("80")));
	TestEqual(TEXT("Ring: 104 on C"), F.Texts(Sk3), FString(TEXT("104")));
	TestEqual(TEXT("Ring: 74 on D"), F.Texts(Sk4), FString(TEXT("74")));
	TestEqual(TEXT("Ring: 108 on E"), F.Texts(Sk5), FString(TEXT("108")));
	TestEqual(TEXT("Ring: five paired"), Counts().Paired, 5);
	Reset();
	F.Seen.Reset();
	F.SetCapabilities(0x7FFFF);

	// The window: 0.2 s either side.
	OnHealthFeedback(Sk3, -50, 1);
	F.Clock += .15;
	OnChat(TEXT("You blast Drudge Skulker for 50 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("An event 0.15 s before its line: paired"), F.Texts(Sk3), FString(TEXT("50")));
	OnChat(TEXT("You blast Drudge Skulker for 51 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	F.Clock += .15;
	OnHealthFeedback(Sk4, -51, 1);
	TestEqual(TEXT("An event 0.15 s after its line: paired"), F.Texts(Sk4), FString(TEXT("51")));
	OnHealthFeedback(Sk5, -52, 1);
	F.Clock += .3;
	OnChat(TEXT("You blast Drudge Skulker for 52 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	F.Pass(.3);
	TestEqual(TEXT("An event 0.3 s before its line: not paired, nothing (nothing selected)"), F.On(Sk5).Num(), 0);

	// A killing blow: the event has the applied change (smaller); after the window, the line's amount on that monster.
	OnChat(TEXT("You blast Drudge Skulker for 120 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	F.Clock += 2 * Ms;
	OnHealthFeedback(Sk2, -45, 1);
	TestEqual(TEXT("Killing blow: nothing before the window ends"), F.On(Sk2).Num(), 0);
	F.Pass(.25);
	TestEqual(TEXT("Killing blow: the line's amount on the dying monster"), F.Texts(Sk2), FString(TEXT("120")));
	TestEqual(TEXT("Counted as a killing blow"), Counts().KillingBlows, 1);

	// A critical hit keeps its look: a spell's line and a melee hit's event.
	OnChat(TEXT("Critical hit! You incinerate Drudge Skulker for 300 points with Flame Bolt VII."), TEXT(""), ACEChatMessageType::Magic);
	OnHealthFeedback(Sk1, -300, 1);
	OnChat(ACECombatChat::FormatAttackerNotification(Skulker, 0x1, .4f, 61, true, 0), TEXT(""), ACEChatMessageType::CombatSelf);
	OnCombatFeedback(Skulker, 61, false, true);
	OnHealthFeedback(Sk5, -61, 0);
	const TArray<FEntry> OnA = F.On(Sk1), OnE = F.On(Sk5);
	TestTrue(TEXT("A spell's critical hit on A, critical"), OnA.Num() == 1 && OnA[0].Text == TEXT("300") && OnA[0].Style == EStyle::Critical);
	TestTrue(TEXT("A melee critical hit on E, critical"), OnE.Num() == 1 && OnE[0].Text == TEXT("61") && OnE[0].Style == EStyle::Critical);
	F.Pass(1.0);
	Reset();
	F.Seen.Reset();
	F.SetCapabilities(0x7FFFF);

	// Damage over time on two of the same name, the same amount: one tick on each.
	for (const int32 Guid : {Sk1, Sk2})
	{
		OnChat(TEXT("You scar Drudge Skulker for 20 points of periodic nether damage!"), TEXT(""), ACEChatMessageType::Magic);
		OnHealthFeedback(Guid, -20, 1);
	}
	F.Pass(.5);
	TestTrue(TEXT("Damage over time: one 20 on each of the two"), F.Texts(Sk1) == TEXT("20") && F.Texts(Sk2) == TEXT("20") && Total(F, {Sk3, Sk4, Sk5}) == 0);

	// An event with no line, regeneration and an event of another name's monster: nothing.
	const int32 Before = Entries().Num();
	OnHealthFeedback(Sk3, -33, 1);
	OnHealthFeedback(Sk4, 1, 0);
	F.Pass(.5);
	TestEqual(TEXT("An event with no line, a gain: nothing"), Entries().Num(), Before);
	OnHealthFeedback(Dum, -40, 1);
	OnChat(TEXT("You blast Drudge Skulker for 40 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	F.Pass(.5);
	TestEqual(TEXT("The event of a monster of another name: no pair, nothing on it"), F.On(Dum).Num(), 0);
	TestEqual(TEXT("And nothing on the Skulkers (nothing selected)"), Total(F, {Sk1, Sk2, Sk3, Sk4, Sk5}), 2);

	// A resist and an evade have no 0xF7D2: the selected rule.
	F.Selected = Squib;
	OnChat(TEXT("Mite Squib resists your spell"), TEXT(""), ACEChatMessageType::Magic);
	TestTrue(TEXT("Resist on the selected Mite Squib, the only one of its name"), F.Texts(Squib) == TEXT("Resist") && F.On(Squib)[0].Style == EStyle::Word);
	F.Selected = Leader;
	OnAttackSent(false, Leader, 0);
	OnCombatFeedback(TEXT("Minion Leader"), 0, false, false);
	OnChat(ACECombatChat::FormatEvasionAttacker(TEXT("Minion Leader")), TEXT(""), ACEChatMessageType::CombatSelf);
	TestEqual(TEXT("Evade on the selected Minion Leader, the attack sent at it"), F.Texts(Leader), FString(TEXT("Evade")));
	// A resist with another of its name and no single-target cast: nothing.
	F.Selected = Sk1;
	OnChat(TEXT("Drudge Skulker resists your spell"), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("A Skulker's resist, others of its name in range: nothing"), F.Texts(Sk1), FString(TEXT("20")));
	return true;
}

// The kill fix (2026-12-13): a monster killed by its first hit shows its number where it stood. Its place is kept from the 0xF7D2 (exact) or
// from the line or data event placed on it (selected mode, a melee hit); a dying monster with no kept place takes the place the client still
// has. Five Skulkers killed by one ring: five entries, each at its own place. A monster with entries that then dies: its last living place.
// The kept places are dropped once nothing needs them. A killing blow on a dying monster is placed at once; on one not known to be dying,
// after the window, as before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextKillTest, "ACE.Personal.UI.CombatText.Kill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextKillTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	FFixture F;
	AddGrounds(F);
	F.SetCapabilities(0x7FFFF);
	// Each Skulker stands at its own place; once dying, the game's place of it falls (the death motion), and a corpse has none.
	TSet<int32> Dying;
	TMap<int32, FVector> Standing;
	for (const int32 Guid : {Sk1, Sk2, Sk3, Sk4, Sk5})
	{
		Standing.Add(Guid, FVector(1000.f * (Guid - Sk1), 500.f, 180.f));
	}
	const FVector Fallen(0.f, 0.f, -300.f);
	SetPlaceSourceForTests([&](int32 Guid)
	{
		const FVector* At = Standing.Find(Guid);
		return At ? TOptional<FVector>(Dying.Contains(Guid) ? *At + Fallen : *At) : TOptional<FVector>();
	});
	PersonalCreatureWatch::SetObjectSourceForTests([&](int32 Guid, FACEWorldObject& Out)
	{
		if (!Standing.Contains(Guid))
		{
			return false;
		}
		Out = FACEWorldObject();
		Out.Guid = Guid;
		Out.bDying = Dying.Contains(Guid);
		return true;
	});
	auto Drawn = [&](int32 Guid, FVector& At)
	{
		return PlaceOf(Guid, !Dying.Contains(Guid), [&]
		{
			const FVector* S = Standing.Find(Guid);
			return S ? TOptional<FVector>(Dying.Contains(Guid) ? *S + Fallen : *S) : TOptional<FVector>();
		}, At);
	};
	const double Ms = .001;

	// Exact mode, a bolt that kills a Skulker with no entry before, the only one of its name in range: its 0xF7D2 while it stands, its
	// death, then the line: at once, where it stood.
	F.Monsters.Add(Skulker, {{Sk1, 40.f}});
	OnHealthFeedback(Sk1, -42, 1);
	F.Clock += Ms;
	Dying.Add(Sk1);
	OnChat(TEXT("You blast Drudge Skulker for 545 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("A first-hit kill: its number at once, no wait"), F.Texts(Sk1), FString(TEXT("545")));
	TestEqual(TEXT("Counted as a killing blow"), Counts().KillingBlows, 1);
	FVector At;
	TestTrue(TEXT("A first-hit kill: drawn"), Drawn(Sk1, At));
	TestEqual(TEXT("A first-hit kill: at the place it stood"), At, Standing[Sk1]);

	// The same with another Skulker alive in range: an equal amount could still come to it, so the window's wait stays; then the killing
	// blow, at the place it stood.
	F.Monsters.Add(Skulker, {{Sk4, 40.f}, {Sk5, 41.f}});
	OnHealthFeedback(Sk4, -42, 1);
	F.Clock += Ms;
	Dying.Add(Sk4);
	OnChat(TEXT("You blast Drudge Skulker for 412 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("Another of the name alive: nothing before the window ends"), F.On(Sk4).Num(), 0);
	F.Pass(.25);
	TestEqual(TEXT("Another of the name alive: the killing blow after the window"), F.Texts(Sk4), FString(TEXT("412")));
	TestTrue(TEXT("Another of the name alive: drawn where it stood"), Drawn(Sk4, At) && At == Standing[Sk4]);
	Dying.Remove(Sk4);

	// The line first, then its 0xF7D2, then the death: placed at the first flush that sees it dying, inside the window.
	F.Monsters.Add(Skulker, {{Sk2, 40.f}});
	OnChat(TEXT("You blast Drudge Skulker for 300 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	F.Clock += 2 * Ms;
	OnHealthFeedback(Sk2, -42, 1);
	F.Pass(.02);
	TestEqual(TEXT("Line first, not yet dying: waits"), F.On(Sk2).Num(), 0);
	Dying.Add(Sk2);
	F.Pass(.02);
	TestEqual(TEXT("Line first, then dying: placed inside the window"), F.Texts(Sk2), FString(TEXT("300")));
	TestTrue(TEXT("Line first: drawn where it stood"), Drawn(Sk2, At) && At == Standing[Sk2]);

	// A melee hit (the data event) that kills: the same.
	F.Monsters.Add(Skulker, {{Sk3, 40.f}});
	OnHealthFeedback(Sk3, -42, 0);
	Dying.Add(Sk3);
	OnChat(ACECombatChat::FormatAttackerNotification(Skulker, 0x1, .4f, 61, false, 0), TEXT(""), ACEChatMessageType::CombatSelf);
	OnCombatFeedback(Skulker, 61, false, false);
	TestEqual(TEXT("A melee kill: its number at once"), F.Texts(Sk3), FString(TEXT("61")));
	TestTrue(TEXT("A melee kill: drawn where it stood"), Drawn(Sk3, At) && At == Standing[Sk3]);

	// The kept places go once nothing needs them: the entries gone and no waiting 0xF7D2.
	F.Pass(2.0);
	Expire(F.Clock);
	PrunePlaces();
	TestEqual(TEXT("Nothing needs them: no kept place"), KeptPlaces().Num(), 0);
	// A 0xF7D2 with no line keeps its place only while it waits.
	Dying.Reset();
	OnHealthFeedback(Sk4, -10, 1);
	TestTrue(TEXT("A waiting 0xF7D2 keeps its place"), KeptPlaces().Contains(Sk4));
	F.Pass(.5);
	TestFalse(TEXT("Its time over, the place is dropped"), KeptPlaces().Contains(Sk4));
	Reset();
	F.Seen.Reset();
	F.SetCapabilities(0x7FFFF);
	AddGrounds(F);

	// One ring that kills the five: each 0xF7D2 of 42 while they stand, then their deaths, then the five lines: five entries, one each, each
	// drawn at its own monster's place.
	for (const int32 Guid : {Sk1, Sk2, Sk3, Sk4, Sk5})
	{
		OnHealthFeedback(Guid, -42, 1);
	}
	F.Clock += Ms;
	Dying = {Sk1, Sk2, Sk3, Sk4, Sk5};
	for (const int32 Amount : {545, 512, 498, 530, 601})
	{
		OnChat(RingLine(Amount), TEXT(""), ACEChatMessageType::Magic);
	}
	int32 Each = 0;
	for (const int32 Guid : {Sk1, Sk2, Sk3, Sk4, Sk5})
	{
		Each += F.On(Guid).Num() == 1 && Drawn(Guid, At) && At == Standing[Guid] ? 1 : 0;
	}
	TestEqual(TEXT("Ring kill: five entries, each at its own monster's place"), Each, 5);
	TestEqual(TEXT("Ring kill: five killing blows, no wait"), Counts().KillingBlows, 5);
	F.Pass(2.0);
	Reset();
	F.Seen.Reset();
	F.SetCapabilities(0x7FFFF);

	// A ring whose line comes before its own 0xF7D2: A's line of 42 while A still stands and B, dying, has a smaller loss (its killing
	// blow, 30, its line still to come). A's line waits for its own event; B keeps its own line.
	Dying.Reset();
	OnHealthFeedback(Sk2, -30, 1);
	Dying.Add(Sk2);
	F.Clock += Ms;
	OnChat(RingLine(42), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("A still alive: its line does not go to the dying B"), F.On(Sk2).Num(), 0);
	F.Clock += Ms;
	OnHealthFeedback(Sk1, -42, 1);
	TestEqual(TEXT("A's own event: A's line on A"), F.Texts(Sk1), FString(TEXT("42")));
	Dying.Add(Sk1);
	for (const int32 Guid : {Sk3, Sk4, Sk5})
	{
		Dying.Add(Guid);
	}
	OnChat(RingLine(77), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("B's line: on B"), F.Texts(Sk2), FString(TEXT("77")));
	F.Pass(2.0);
	Reset();
	F.Seen.Reset();
	F.SetCapabilities(0x7FFFF);

	// A monster with entries before that then dies: its last living place, as before (not where it falls).
	Dying.Reset();
	OnChat(TEXT("You blast Drudge Skulker for 20 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	OnHealthFeedback(Sk5, -20, 1);
	TestTrue(TEXT("Alive: drawn where it stands"), Drawn(Sk5, At) && At == Standing[Sk5]);
	Standing[Sk5] += FVector(200.f, 0.f, 0.f);
	TestTrue(TEXT("Alive: follows it"), Drawn(Sk5, At) && At == Standing[Sk5]);
	const FVector LastAlive = Standing[Sk5];
	Dying.Add(Sk5);
	TestTrue(TEXT("Dying: its last living place"), Drawn(Sk5, At) && At == LastAlive);
	F.Pass(2.0);
	Reset();
	F.Seen.Reset();
	F.SetCapabilities(0x7FFFF);

	// Selected mode (no 0xF7D2): the selected Skulker, the only one of its name, killed by its first hit; the line comes once it is dying.
	F.SetCapabilities(0);
	F.Monsters.Add(Skulker, {{Sk1, 10.f}});
	F.Selected = Sk1;
	Dying = {Sk1};
	OnChat(TEXT("You blast Drudge Skulker for 545 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("Selected mode: the number on the selected Skulker"), F.Texts(Sk1), FString(TEXT("545")));
	TestTrue(TEXT("Selected mode: drawn at the place the client still had for it at the line"), Drawn(Sk1, At) && At == Standing[Sk1] + Fallen);
	// A dying monster with no kept place at all: the place the client still has.
	F.Pass(2.0);
	Reset();
	F.Seen.Reset();
	Dying = {Sk2};
	TestTrue(TEXT("No kept place, dying: the place the client still has"), Drawn(Sk2, At) && At == Standing[Sk2] + Fallen);
	Reset();
	Dying = {Sk3};
	Standing.Remove(Sk3);
	TestFalse(TEXT("No kept place and none known: not drawn"), Drawn(Sk3, At));
	Reset();
	F.SetCapabilities(0x7FFFF);
	AddGrounds(F);

	// The killing blow's wait stays where the monster is not known to be dying (an equal amount could still come).
	Standing.Add(Sk3, FVector(0.f, 0.f, 0.f));
	Dying.Reset();
	OnHealthFeedback(Sk3, -45, 1);
	F.Clock += 2 * Ms;
	OnChat(TEXT("You blast Drudge Skulker for 120 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("Not dying: nothing before the window ends"), F.On(Sk3).Num(), 0);
	F.Clock += 2 * Ms;
	OnHealthFeedback(Sk4, -120, 1);
	TestEqual(TEXT("An equal amount came in the window: it takes the line"), F.Texts(Sk4), FString(TEXT("120")));
	F.Pass(.5);
	TestEqual(TEXT("And the smaller loss takes nothing"), F.On(Sk3).Num(), 0);
	return true;
}

// Selected mode (no capability answer): entries only on the selected monster. Nothing on one not selected; a line naming the selected
// monster with none and with another of its name within 50 m; the single-target cast case (one line per cast, the guard); damage over time
// with none and with another of its name; a ring's, a volley's and a blast's lines with another of the name (nothing); melee hits and evades
// by the attack sent.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextSelectedTest, "ACE.Personal.UI.CombatText.Selected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextSelectedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	FFixture F;
	AddGrounds(F);
	TestEqual(TEXT("No capability answer: selected"), int32(Mode()), int32(EMode::Selected));
	const auto Spell = [](const TCHAR* Name, int32 Amount)
	{
		OnChat(FString::Printf(TEXT("You blast %s for %d points with Lightning Bolt I."), Name, Amount), TEXT(""), ACEChatMessageType::Magic);
	};
	// Not selected: nothing, by spell or by hit.
	F.Selected = Sk1;
	Spell(Dummy, 50);
	OnAttackSent(false, Dum, 0);
	OnChat(ACECombatChat::FormatAttackerNotification(Dummy, 0x1, .2f, 20, false, 0), TEXT(""), ACEChatMessageType::CombatSelf);
	OnCombatFeedback(Dummy, 20, false, false);
	TestEqual(TEXT("Nothing on the dummy, not selected"), F.On(Dum).Num(), 0);
	TestEqual(TEXT("Nothing on any Skulker"), Total(F, {Sk1, Sk2, Sk3, Sk4, Sk5}), 0);
	// The selected dummy, the only one of its name: every spell and damage over time line, and the hits of attacks sent at it.
	F.Selected = Dum;
	Spell(Dummy, 51);
	OnChat(TEXT("You wither Testing Dummy for 33 points of periodic nether damage!"), TEXT(""), ACEChatMessageType::Magic);
	OnChat(TEXT("Testing Dummy resists your spell"), TEXT(""), ACEChatMessageType::Magic);
	OnChat(ACECombatChat::FormatAttackerNotification(Dummy, 0x1, .2f, 21, false, 0), TEXT(""), ACEChatMessageType::CombatSelf);
	OnCombatFeedback(Dummy, 21, false, false);
	TestEqual(TEXT("The lone selected dummy: the bolt, the tick, the resist, the hit"), F.Texts(Dum), FString(TEXT("51,33,Resist,21")));
	// The selected Skulker with four others of its name: a line with no cast before it shows nothing.
	F.Selected = Sk1;
	Spell(Skulker, 60);
	TestEqual(TEXT("A Skulker's line, no cast: nothing"), Total(F, {Sk1, Sk2, Sk3, Sk4, Sk5}), 0);
	// The single-target cast: its first line on the selected one, one line per cast.
	F.Clock += 1.0;
	OnAttackSent(true, Sk1, BoltSpell);
	F.Clock += 1.5;
	Spell(Skulker, 61);
	Spell(Skulker, 62);
	TestEqual(TEXT("A bolt at the selected Skulker: its first line only"), F.Texts(Sk1), FString(TEXT("61")));
	F.Clock += 1.0;
	OnAttackSent(true, Sk1, BoltSpell);
	F.Clock += 1.5;
	OnChat(TEXT("Drudge Skulker resists your spell"), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("The next bolt's resist: on it"), F.Texts(Sk1), FString(TEXT("61,Resist")));
	// A cast at another Skulker had no line yet: the next cast at the selected one is not trusted.
	F.Clock += 1.0;
	OnAttackSent(true, Sk2, BoltSpell);
	F.Clock += 1.0;
	OnAttackSent(true, Sk1, BoltSpell);
	F.Clock += 1.5;
	Spell(Skulker, 63);
	Spell(Skulker, 64);
	TestEqual(TEXT("A bolt at another Skulker before it, no line between: nothing"), Total(F, {Sk1, Sk2, Sk3, Sk4, Sk5}), 2);
	// Damage over time from a single-target spell at the selected Skulker, others of its name in range: nothing.
	F.Clock += 6.0;
	OnAttackSent(true, Sk1, NetherSpell);
	F.Clock += 1.5;
	OnChat(TEXT("You wither Drudge Skulker for 33 points of periodic nether damage!"), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("Damage over time, others of the name: nothing"), Total(F, {Sk1, Sk2, Sk3, Sk4, Sk5}), 2);
	// A ring, a volley and a blast: nothing, and the bolt cast right after them is not trusted either (the guard, 5 s).
	for (const TPair<int32, int32>& Cast : {TPair<int32, int32>(0, RingSpell), TPair<int32, int32>(Sk1, VolleySpell), TPair<int32, int32>(Sk1, BlastSpell)})
	{
		F.Clock += 6.0;
		OnAttackSent(true, Cast.Key, Cast.Value);
		F.Clock += 1.5;
		for (const int32 Amount : {70, 71, 72})
		{
			Spell(Skulker, Amount);
		}
		OnChat(TEXT("Drudge Skulker resists your spell"), TEXT(""), ACEChatMessageType::Magic);
	}
	TestEqual(TEXT("A ring's, a volley's and a blast's lines and resists: nothing"), Total(F, {Sk1, Sk2, Sk3, Sk4, Sk5}), 2);
	F.Clock += 1.0;
	OnAttackSent(true, Sk1, BoltSpell);
	F.Clock += 1.5;
	Spell(Skulker, 73);
	TestEqual(TEXT("A bolt 2.5 s after a blast: nothing"), Total(F, {Sk1, Sk2, Sk3, Sk4, Sk5}), 2);
	F.Clock += 6.0;
	OnAttackSent(true, Sk1, BoltSpell);
	F.Clock += 1.5;
	Spell(Skulker, 74);
	TestEqual(TEXT("A bolt 6 s later: on it"), F.Texts(Sk1), FString(TEXT("61,Resist,74")));
	// The untargeted ring comes through the session's sent actions too (CastUntargetedSpell's payload is the spell).
	F.Clock += 6.0;
	OnActionSent(ACEGameAction::CastTargetedSpell, TArray<uint8>{0x01, 0x00, 0x00, 0x70, uint8(BoltSpell), 0x00, 0x00, 0x00});
	OnActionSent(ACEGameAction::CastUntargetedSpell, TArray<uint8>{uint8(RingSpell & 0xFF), uint8(RingSpell >> 8), 0x00, 0x00});
	F.Clock += 1.5;
	Spell(Skulker, 75);
	TestEqual(TEXT("A ring sent (untargeted) after the bolt: the line is not trusted"), F.Texts(Sk1), FString(TEXT("61,Resist,74")));
	// Melee: hits and evades only when the attack was sent at the selected one.
	OnAttackSent(false, Sk2, 0);
	OnChat(ACECombatChat::FormatAttackerNotification(Skulker, 0x1, .2f, 22, false, 0), TEXT(""), ACEChatMessageType::CombatSelf);
	OnCombatFeedback(Skulker, 22, false, false);
	TestEqual(TEXT("A hit from an attack sent at another Skulker: nothing"), Total(F, {Sk1, Sk2, Sk3, Sk4, Sk5}), 3);
	OnAttackSent(false, Sk1, 0);
	OnChat(ACECombatChat::FormatAttackerNotification(Skulker, 0x1, .2f, 23, false, 0), TEXT(""), ACEChatMessageType::CombatSelf);
	OnCombatFeedback(Skulker, 23, false, false);
	OnCombatFeedback(Skulker, 0, false, false);
	OnChat(ACECombatChat::FormatEvasionAttacker(Skulker), TEXT(""), ACEChatMessageType::CombatSelf);
	TestEqual(TEXT("A hit and an evade from attacks sent at the selected Skulker"), F.Texts(Sk1), FString(TEXT("61,Resist,74,23,Evade")));
	// The event of a 0xF7D2 is not read in selected mode.
	OnHealthFeedback(Sk1, -90, 1);
	F.Pass(1.0);
	TestEqual(TEXT("Selected mode: 0xF7D2 not read"), F.Texts(Sk1), FString(TEXT("61,Resist,74,23,Evade")));
	TestEqual(TEXT("Nothing above any monster but the selected ones"), Total(F, {Sk2, Sk3, Sk4, Sk5, Squib, Leader}), 0);
	return true;
}

// The mode: bit 64 gives exact, no answer selected, the console's value overrides it. The login line. The subscription bits (through the
// Health Bars' hook in SendVRSubscriptions): with each option off, both on, with a headset, and without bit 64.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextModeTest, "ACE.Personal.UI.CombatText.Mode",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextModeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	FFixture F(false);
	F.SetCapabilities(0x7FFFF);
	TestEqual(TEXT("Bit 64: exact"), int32(Mode()), int32(EMode::Exact));
	F.SetCapabilities(0);
	TestEqual(TEXT("No answer: selected"), int32(Mode()), int32(EMode::Selected));
	F.SetCapabilities(0x7FFBF);
	TestEqual(TEXT("An answer without bit 64: selected"), int32(Mode()), int32(EMode::Selected));
	F.SetCapabilities(0x7FFFF);
	SetModeOverride(EMode::Selected);
	TestEqual(TEXT("exact 0 with bit 64: selected"), int32(Mode()), int32(EMode::Selected));
	F.SetCapabilities(0);
	SetModeOverride(EMode::Exact);
	TestEqual(TEXT("exact 1 without an answer: exact"), int32(Mode()), int32(EMode::Exact));
	SetModeOverride(TOptional<EMode>());
	TestEqual(TEXT("exact auto: by the server again"), int32(Mode()), int32(EMode::Selected));
	TestEqual(TEXT("The login line, ace-test"), PlacementLine(EMode::Exact, 0x7FFFF), FString(TEXT("personal: combat text placement exact (server capabilities 0x7FFFF)")));
	TestEqual(TEXT("The login line, no answer"), PlacementLine(EMode::Selected, 0), FString(TEXT("personal: combat text placement selected (no capability answer)")));

	// The subscription: the hook's bits (the Health Bars' option is off in this settings file).
	const uint32 Caps = 0x7FFFF;
	TestEqual(TEXT("Option off: nothing added"), PersonalHealthBarsSubscription(false, Caps), 0u);
	SetOn(true, TEXT("test"));
	TestEqual(TEXT("Both on: bit 1"), PersonalHealthBarsSubscription(false, Caps), HealthFeedbackBit);
	TestEqual(TEXT("Both on, a headset: nothing added (the VR code asks for its bits)"), PersonalHealthBarsSubscription(true, Caps), 0u);
	TestEqual(TEXT("Both on, no bit 64: nothing"), PersonalHealthBarsSubscription(false, 0x7FFBF), 0u);
	TestEqual(TEXT("Both on, no answer: nothing"), PersonalHealthBarsSubscription(false, 0), 0u);
	SetNewInterfaceForTests(false);
	TestEqual(TEXT("New Interface off: nothing added"), PersonalHealthBarsSubscription(false, Caps), 0u);
	SetNewInterfaceForTests(true);
	SetOn(false, TEXT("test"));
	TestEqual(TEXT("Scrolling Combat Text off: nothing added"), PersonalHealthBarsSubscription(false, Caps), 0u);
	TestEqual(TEXT("The rule: flat, in effect, bit 64"), SubscriptionBits(false, Caps, true), 1u);
	return true;
}

// The DAT's spells (skipped without the DAT): every war ring, volley, blast, burst and wall is not single-target; every war bolt, arc,
// streak and strike that Thwargle's single-target rule takes is. Projectile spells of other schools taken as single-target whose name has
// Ring, Volley, Blast or Wall are listed (none expected: Nether Blast has the war blasts' category, Mana Blast is on the short list). The counts go to Saved/Automation/PersonalUI/CombatTextSingleTarget.txt.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextSingleTargetDatTest, "ACE.Personal.UI.CombatText.SingleTarget.Dat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextSingleTargetDatTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	namespace EL = PersonalUIShortcutElements;
	FString Dir = TEXT("C:/Turbine/Asheron's Call");
	FParse::Value(FCommandLine::Get(), TEXT("RetailDatDir="), Dir);
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UACEDatSubsystem> Dat(NewObject<UACEDatSubsystem>(Instance.Get()));
	if (!FPaths::DirectoryExists(Dir) || !Dat->LoadDatDirectory(Dir))
	{
		AddInfo(TEXT("DAT files not found: skipped."));
		return true;
	}
	TMap<int32, int32> SingleByForm, MultiByForm;
	TArray<FString> Lines, OtherNamed;
	int32 Singles = 0, Wrong = 0, OtherProjectiles = 0, OtherSingles = 0;
	TMap<int32, int32> OtherSingleByForm, OtherMultiByForm;
	for (int32 Id = 1; Id <= 7000; ++Id)
	{
		uint32 School = 0, Power = 0, Category = 0, Flags = 0;
		double Duration = 0.0;
		if (!Dat->TryGetPluginSpellInfo(uint32(Id), School, Power, Category, Flags, Duration))
		{
			continue;
		}
		const bool bSingle = IsSingleTargetIn(*Dat.Get(), Id);
		Singles += bSingle ? 1 : 0;
		FString Name;
		uint32 Icon = 0;
		Dat->TryGetSpellInfo(uint32(Id), Name, Icon);
		int32 Form = INDEX_NONE, Element = INDEX_NONE;
		if (School == EL::WarSchool && EL::FormOfCategory(Category, Form, Element))
		{
			(bSingle ? SingleByForm : MultiByForm).FindOrAdd(Form)++;
			const bool bMulti = Form == EL::Volley || Form == EL::Blast || Form == EL::Burst || Form == EL::Ring || Form == EL::Wall;
			if (bMulti && bSingle)
			{
				++Wrong;
				AddError(FString::Printf(TEXT("%d '%s' (%s) is taken as single-target"), Id, *Name, EL::FormName(Form)));
			}
			continue;
		}
		uint32 Bitfield = 0, TargetType = 0;
		bool bProjectile = false;
		Dat->TryGetRetailSpellTargeting(uint32(Id), Bitfield, TargetType, bProjectile);
		if (School == EL::WarSchool || !bProjectile)
		{
			continue;
		}
		++OtherProjectiles;
		OtherSingles += bSingle ? 1 : 0;
		if (EL::FormOfCategory(Category, Form, Element))
		{
			(bSingle ? OtherSingleByForm : OtherMultiByForm).FindOrAdd(Form)++;
		}
		for (const TCHAR* Word : {TEXT("Ring"), TEXT("Volley"), TEXT("Blast"), TEXT("Wall")})
		{
			if (bSingle && Name.Contains(Word, ESearchCase::CaseSensitive))
			{
				OtherNamed.Add(FString::Printf(TEXT("%d '%s' (school %u, category %u)"), Id, *Name, School, Category));
				break;
			}
		}
	}
	for (int32 Form = 0; Form < EL::NumForms; ++Form)
	{
		Lines.Add(FString::Printf(TEXT("War %s: %d single-target, %d not"), EL::FormName(Form), SingleByForm.FindRef(Form), MultiByForm.FindRef(Form)));
	}
	for (int32 Form = 0; Form < EL::NumForms; ++Form)
	{
		if (OtherSingleByForm.FindRef(Form) + OtherMultiByForm.FindRef(Form))
		{
			Lines.Add(FString::Printf(TEXT("Other schools' projectiles with the war %s category: %d single-target, %d not"), EL::FormName(Form), OtherSingleByForm.FindRef(Form), OtherMultiByForm.FindRef(Form)));
		}
	}
	Lines.Add(FString::Printf(TEXT("Single-target spells in all: %d; other schools' projectile spells %d, single-target %d"), Singles, OtherProjectiles, OtherSingles));
	Lines.Add(FString::Printf(TEXT("Other schools' projectiles, single-target, a name with Ring, Volley, Blast or Wall: %d"), OtherNamed.Num()));
	Lines.Append(OtherNamed);
	FFileHelper::SaveStringArrayToFile(Lines, *(FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI/CombatTextSingleTarget.txt")));
	for (const FString& L : Lines)
	{
		AddInfo(L);
	}
	TestEqual(TEXT("No war ring, volley, blast, burst or wall is single-target"), Wrong, 0);
	TestTrue(TEXT("War bolts are single-target"), SingleByForm.FindRef(EL::Bolt) > 50);
	TestTrue(TEXT("War streaks are single-target"), SingleByForm.FindRef(EL::Streak) > 20);
	TestEqual(TEXT("No other school's ring, volley, blast or wall by name"), OtherNamed.Num(), 0);
	return true;
}

// The player's entries: hits, spells and damage over time in red; no evade and no resist; and the monster's hit for 0 against its evade.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextPlayerTest, "ACE.Personal.UI.CombatText.Player",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextPlayerTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	FFixture F;
	F.Monsters.Add(Skulker, {{0x70000001, 3.f}});
	F.Selected = 0x70000001;
	OnAttackSent(false, 0x70000001, 0);
	OnChat(ACECombatChat::FormatDefenderNotification(Skulker, 0x4, .2f, 18, 3, false, 0), TEXT(""), ACEChatMessageType::CombatEnemy);
	OnChat(TEXT("Critical hit! Drudge Shaman blasts you for 55 points with Lightning Bolt III."), TEXT(""), ACEChatMessageType::Magic);
	OnChat(TEXT("You receive 9 points of periodic nether damage."), TEXT(""), ACEChatMessageType::Magic);
	// The player's own evade and resist.
	OnCombatFeedback(Skulker, 0, true, false);
	OnChat(ACECombatChat::FormatEvasionDefender(Skulker), TEXT(""), ACEChatMessageType::CombatEnemy);
	OnChat(TEXT("You resist the spell cast by Drudge Shaman"), TEXT(""), ACEChatMessageType::Magic);
	// A hit for 0 on the player shows a red 0 (gvbz, 2026-12-13).
	OnChat(ACECombatChat::FormatDefenderNotification(Skulker, 0x4, 0.f, 0, 3, false, 0), TEXT(""), ACEChatMessageType::CombatEnemy);
	const TArray<FEntry> Mine = F.On(PlayerTarget);
	TestEqual(TEXT("Four entries above the player"), Mine.Num(), 4);
	if (Mine.Num() == 4)
	{
		TestTrue(TEXT("A hit for 0: a red 0"), Mine[3].Text == TEXT("0") && Mine[3].Style == EStyle::Player);
		TestEqual(TEXT("The melee hit"), Mine[0].Text, FString(TEXT("18")));
		TestEqual(TEXT("The spell"), Mine[1].Text, FString(TEXT("55")));
		TestEqual(TEXT("Damage over time"), Mine[2].Text, FString(TEXT("9")));
		TestTrue(TEXT("All in the player's red"), Mine[0].Style == EStyle::Player && Mine[1].Style == EStyle::Player && Mine[2].Style == EStyle::Player);
	}
	TestEqual(TEXT("Nothing on the monster for the player's evade and resist"), F.On(0x70000001).Num(), 0);
	// The monster's side: a hit for 0 (its line first) shows 0; an evade (the event first, its line after) shows Evade once.
	OnChat(ACECombatChat::FormatAttackerNotification(Skulker, 0x1, 0.f, 0, false, 0), TEXT(""), ACEChatMessageType::CombatSelf);
	OnCombatFeedback(Skulker, 0, false, false);
	OnCombatFeedback(Skulker, 0, false, false);
	OnChat(ACECombatChat::FormatEvasionAttacker(Skulker), TEXT(""), ACEChatMessageType::CombatSelf);
	OnChat(ACECombatChat::FormatAttackerNotification(Skulker, 0x1, .4f, 61, true, 0), TEXT(""), ACEChatMessageType::CombatSelf);
	OnCombatFeedback(Skulker, 61, false, true);
	const TArray<FEntry> Monster = F.On(0x70000001);
	TestEqual(TEXT("Three entries on the monster"), Monster.Num(), 3);
	if (Monster.Num() == 3)
	{
		TestTrue(TEXT("A hit for 0 shows 0"), Monster[0].Text == TEXT("0") && Monster[0].Style == EStyle::Damage);
		TestTrue(TEXT("An evade shows Evade"), Monster[1].Text == TEXT("Evade") && Monster[1].Style == EStyle::Word);
		TestTrue(TEXT("A critical hit"), Monster[2].Text == TEXT("61") && Monster[2].Style == EStyle::Critical);
	}
	// A line with a sender (someone's speech) is never read.
	OnChat(TEXT("You receive 9 points of periodic nether damage."), TEXT("Gvbz"), ACEChatMessageType::Magic);
	TestEqual(TEXT("A line with a sender: nothing"), F.On(PlayerTarget).Num(), 4);
	return true;
}

// The option: off by default and stored; off, nothing is read and nothing drawn (the session's events are not bound and the widget
// sleeps); on, an entry at the next message. Defaults sets it off. The tuning verbs.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextOptionTest, "ACE.Personal.UI.CombatText.Option",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextOptionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	FFixture F(false);
	F.Monsters.Add(Skulker, {{0x70000001, 3.f}});
	F.Selected = 0x70000001;
	TestFalse(TEXT("Off by default"), IsOn());
	TestFalse(TEXT("Not in effect while off"), IsInEffect());
	const TSharedRef<SPersonalCombatText> Widget = PersonalCombatTextView::Widget();
	OnChat(TEXT("You blast Drudge Skulker for 87 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	OnCombatFeedback(Skulker, 40, false, false);
	OnChat(TEXT("You receive 9 points of periodic nether damage."), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("Off: nothing read"), Counts().Lines, 0);
	TestEqual(TEXT("Off: no entry"), Entries().Num(), 0);
	TestFalse(TEXT("Off: the widget does not tick"), Widget->IsAwake());
	Tick();
	TestFalse(TEXT("Off: the session's events are not bound"), IsListening());
	SetOn(true, TEXT("test"));
	bool bStored = false;
	TestTrue(TEXT("Stored under [Personal.UI] ScrollingCombatText"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("ScrollingCombatText"), bStored, GGameUserSettingsIni) && bStored);
	TestTrue(TEXT("In effect with the new interface on"), IsInEffect());
	OnChat(TEXT("You blast Drudge Skulker for 87 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("On: an entry at the next message"), Entries().Num(), 1);
	TestTrue(TEXT("On: the widget ticks from the first entry"), Widget->IsAwake());
	// The entries gone: the widget's tick puts it to sleep.
	F.Clock += Tuning().TimeS + .01;
	Widget->Tick(FGeometry(), 0.0, 0.f);
	TestFalse(TEXT("The entries gone: the widget sleeps"), Widget->IsAwake());
	TestEqual(TEXT("And shows nothing"), Widget->GetShown().Num(), 0);
	SetNewInterfaceForTests(false);
	TestFalse(TEXT("Not in effect with the new interface off"), IsInEffect());
	OnChat(TEXT("You blast Drudge Skulker for 87 points with Lightning Bolt VI."), TEXT(""), ACEChatMessageType::Magic);
	TestEqual(TEXT("New interface off: nothing read"), Entries().Num(), 0);
	SetNewInterfaceForTests(true);
	SetOn(false, TEXT("test"));
	TestFalse(TEXT("Saved off"), IsOn());

	// The tuning: defaults, the verbs at once and kept, a value out of range refused.
	const FTuning D = DefaultTuning();
	TestTrue(TEXT("First values: rise 60, time 1.2, fade 0.4, size 28, crit 42"),
		D.RisePx == 60.f && FMath::IsNearlyEqual(D.TimeS, 1.2f) && FMath::IsNearlyEqual(D.FadeS, .4f) && D.SizePx == 28.f && D.CritPx == 42.f);
	TestTrue(TEXT("rise 80"), SetTuning(TEXT("rise"), 80.f));
	TestTrue(TEXT("time 2"), SetTuning(TEXT("Time"), 2.f));
	TestEqual(TEXT("At once"), Tuning().RisePx, 80.f);
	float Kept = 0.f;
	TestTrue(TEXT("Kept per computer ([Personal.UI] CombatTextRise)"), GConfig->GetFloat(TEXT("Personal.UI"), TEXT("CombatTextRise"), Kept, GGameUserSettingsIni) && Kept == 80.f);
	TestFalse(TEXT("A size of 500 is refused"), SetTuning(TEXT("size"), 500.f));
	TestFalse(TEXT("An unknown verb is refused"), SetTuning(TEXT("speed"), 5.f));
	TestEqual(TEXT("The size kept"), Tuning().SizePx, 28.f);
	ClearTuningForTests();
	TestEqual(TEXT("Cleared: the defaults"), Tuning().RisePx, 60.f);
	// The console's test: one entry of each kind on the selected monster, and the player's.
	SetOn(true, TEXT("test"));
	F.Selected = 0x70000001;
	ShowTest(nullptr);
	TestEqual(TEXT("test: five entries on the selected monster"), F.On(0x70000001).Num(), 5);
	TestEqual(TEXT("test: one on the player"), F.On(PlayerTarget).Num(), 1);
	return true;
}

// The test log (pre-merge): off at start; while off no line for each 0xF7D2, entry placed or entry painted; the console's log 1 turns it on.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextTestLogTest, "ACE.Personal.UI.CombatText.TestLog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextTestLogTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	class FCapture : public FOutputDevice
	{
	public:
		FCapture() { GLog->AddOutputDevice(this); }
		virtual ~FCapture() override { GLog->RemoveOutputDevice(this); }
		virtual void Serialize(const TCHAR* V, ELogVerbosity::Type, const FName&) override
		{
			FScopeLock Lock(&Guard);
			Lines.Add(V);
		}
		virtual bool CanBeUsedOnAnyThread() const override { return true; }
		/** The captured lines that contain a text. */
		int32 Count(const TCHAR* Text)
		{
			GLog->Flush();
			FScopeLock Lock(&Guard);
			return Lines.FilterByPredicate([Text](const FString& L) { return L.Contains(Text); }).Num();
		}
		void Clear()
		{
			GLog->Flush();
			FScopeLock Lock(&Guard);
			Lines.Reset();
		}
	private:
		FCriticalSection Guard;
		TArray<FString> Lines;
	};
	const bool bWas = IsTestLog();
	ON_SCOPE_EXIT { SetTestLog(bWas); };
	SetTestLog(false);
	FFixture F;
	AddGrounds(F);
	F.SetCapabilities(0x7FFFF);
	FCapture Capture;
	auto Hit = [&F](int32 Guid, int32 Amount)
	{
		OnHealthFeedback(Guid, -Amount, 1);
		OnChat(RingLine(Amount), TEXT(""), ACEChatMessageType::Magic);
		F.Pass(1.0);
	};
	// The painted line: an entry drawn (a renderer only).
	const bool bRender = !GUsingNullRHI && FApp::CanEverRender();
	if (bRender)
	{
		FPersonalUIStyle::SetDataDirForTests(FString());
	}
	auto Paint = [&](int64 Serial)
	{
		if (!bRender)
		{
			return;
		}
		SPersonalCombatText::FShown Item;
		Item.Text = TEXT("68");
		Item.X = 50.f;
		Item.Bottom = 50.f;
		Item.Target = Sk1;
		Item.Serial = Serial;
		const TSharedRef<SPersonalCombatText> Text = SNew(SPersonalCombatText);
		Text->SetShownForTests(TArray<SPersonalCombatText::FShown>{Item});
		Render(Text, FIntPoint(100, 60));
	};

	Hit(Sk1, 68);
	Paint(1);
	TestEqual(TEXT("Off: the entry placed"), F.Texts(Sk1), FString(TEXT("68")));
	TestEqual(TEXT("Off: no line for the 0xF7D2"), Capture.Count(TEXT("combat text: 0xF7D2 0x")), 0);
	TestEqual(TEXT("Off: no line for the entry placed"), Capture.Count(TEXT("combat text: '68' (spell) on 0x")), 0);
	TestEqual(TEXT("Off: no line for the entry painted"), Capture.Count(TEXT("combat text: painted entry")), 0);

	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.UI.CombatText log 1"), *GLog, nullptr);
	TestTrue(TEXT("log 1: on"), IsTestLog());
	Capture.Clear();
	Hit(Sk2, 80);
	Paint(2);
	TestEqual(TEXT("On: a line for the 0xF7D2"), Capture.Count(TEXT("combat text: 0xF7D2 0x70000002 -80")), 1);
	TestEqual(TEXT("On: a line for the entry placed"), Capture.Count(TEXT("combat text: '80' (spell) on 0x70000002")), 1);
	if (bRender)
	{
		TestEqual(TEXT("On: a line for the entry painted"), Capture.Count(TEXT("combat text: painted entry 2")), 1);
	}

	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("personal.UI.CombatText log 0"), *GLog, nullptr);
	TestFalse(TEXT("log 0: off"), IsTestLog());
	Capture.Clear();
	Hit(Sk3, 104);
	Paint(3);
	TestEqual(TEXT("Off again: no line for the 0xF7D2"), Capture.Count(TEXT("combat text: 0xF7D2 0x")), 0);
	TestEqual(TEXT("Off again: no line for the entry placed"), Capture.Count(TEXT("(spell) on 0x")), 0);
	TestEqual(TEXT("Off again: no line for the entry painted"), Capture.Count(TEXT("combat text: painted entry")), 0);
	TestEqual(TEXT("Off again: the entry placed"), F.Texts(Sk3), FString(TEXT("104")));
	// The option's lines stay.
	SetOn(false, TEXT("test"));
	TestEqual(TEXT("The option's line is written with the test log off"), Capture.Count(TEXT("combat text: option off (test, saved)")), 1);
	return true;
}

// The motion and the limits: the rise, the fade over the last part, the push of older entries by a line, 6 per target and 48 in all.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextMotionTest, "ACE.Personal.UI.CombatText.Motion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextMotionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	FFixture F;
	const int32 Step = 100;
	// One entry: rises 60 px in 1.2 s, full until 0.8 s, then fades out.
	Add(1, TEXT("10"), EStyle::Damage);
	auto Only = [Step](double Now) { const TArray<FPlaced> P = Layout(1, Now, Step); return P.Num() ? P[0] : FPlaced(); };
	TestEqual(TEXT("Starts at the start point"), Only(F.Clock).OffsetPx, 0.f);
	TestTrue(TEXT("Halfway at 0.6 s: 30 px"), FMath::IsNearlyEqual(Only(F.Clock + .6).OffsetPx, 30.f, .01f));
	TestTrue(TEXT("Full at 0.8 s"), FMath::IsNearlyEqual(Only(F.Clock + .8).Alpha, 1.f, .001f));
	TestTrue(TEXT("Half faded at 1.0 s"), FMath::IsNearlyEqual(Only(F.Clock + 1.0).Alpha, .5f, .01f));
	TestEqual(TEXT("Gone at 1.2 s"), Layout(1, F.Clock + 1.2, Step).Num(), 0);
	// At 120% the rise is 72 px.
	TestTrue(TEXT("120%: 36 px at 0.6 s"), FMath::IsNearlyEqual(Layout(1, F.Clock + .6, 120)[0].OffsetPx, 36.f, .01f));
	// A newer entry pushes the older one up one line (half of each size and the gap: 28/2 + 15/2 + 8), eased in over 0.1 s.
	F.Clock += .2;
	Add(1, TEXT("Evade"), EStyle::Word);
	const float Line = (28.f + 15.f) * .5f + LineGapCss;
	TArray<FPlaced> Two = Layout(1, F.Clock + .1, Step);
	TestEqual(TEXT("Two entries, the newest first"), Two.Num(), 2);
	if (Two.Num() == 2)
	{
		TestEqual(TEXT("The newest is the word"), Entries()[Two[0].Index].Text, FString(TEXT("Evade")));
		TestTrue(TEXT("The newest has risen 5 px in 0.1 s"), FMath::IsNearlyEqual(Two[0].OffsetPx, 5.f, .01f));
		TestTrue(FString::Printf(TEXT("The older one: its rise (15 px) and one line (%.1f px)"), Line), FMath::IsNearlyEqual(Two[1].OffsetPx, 15.f + Line, .01f));
		TestTrue(TEXT("They never overlap"), Two[1].OffsetPx - Two[0].OffsetPx >= Line - .01f);
	}
	TArray<FPlaced> Half = Layout(1, F.Clock + .05, Step);
	TestTrue(TEXT("The push eases in (half a line at 0.05 s)"), Half.Num() == 2 && FMath::IsNearlyEqual(Half[1].OffsetPx, 12.5f + Line * .5f, .01f));
	// The limits: 6 per target, the oldest first; 48 in all.
	Reset();
	for (int32 I = 0; I < 8; ++I)
	{
		Add(7, FString::FromInt(I), EStyle::Damage);
	}
	const TArray<FEntry> Seven = F.On(7);
	TestEqual(TEXT("At most 6 on a target"), Seven.Num(), 6);
	TestTrue(TEXT("The oldest went first"), Seven.Num() == 6 && Seven[0].Text == TEXT("2") && Seven.Last().Text == TEXT("7"));
	Reset();
	for (int32 T = 1; T <= 10; ++T)
	{
		for (int32 I = 0; I < 5; ++I)
		{
			Add(T, FString::Printf(TEXT("%d.%d"), T, I), EStyle::Damage);
		}
	}
	TestEqual(TEXT("At most 48 in all"), Entries().Num(), 48);
	TestEqual(TEXT("The oldest went first"), Entries()[0].Text, FString(TEXT("1.2")));
	// Expired entries are dropped.
	Expire(F.Clock + 1.2);
	TestEqual(TEXT("All gone after their time"), Entries().Num(), 0);
	// The sizes at a step (the widget draws at DrawStep, 100, at every Interface Scale); a critical hit is larger, the words smaller.
	TestEqual(TEXT("Numbers 28 px at 100%"), SizePx(EStyle::Damage, 100), 28);
	TestEqual(TEXT("A critical hit 42 px at 100%"), SizePx(EStyle::Critical, 100), 42);
	TestEqual(TEXT("The words 15 px at 100%"), SizePx(EStyle::Word, 100), 15);
	TestEqual(TEXT("Numbers 22 px at 80%"), SizePx(EStyle::Damage, 80), 22);
	TestEqual(TEXT("A critical hit 50 px at 120%"), SizePx(EStyle::Critical, 120), 50);
	// The start point: above the bar when one shows, else above the brackets' box; the player above the head.
	TestEqual(TEXT("Above the bar's top by 4 px"), PersonalCombatTextView::StartBottomPx(300.f, false, TOptional<int32>(270), 12.f, 100), 266.f);
	TestEqual(TEXT("No bar: above the brackets by 4 px"), PersonalCombatTextView::StartBottomPx(300.f, false, TOptional<int32>(), 12.f, 100), 284.f);
	TestEqual(TEXT("The player: above the head"), PersonalCombatTextView::StartBottomPx(300.f, true, TOptional<int32>(270), 12.f, 100), 296.f);
	return true;
}

// Pictures (-RenderOffscreen) at the five test steps: a monster with a health bar and a column of four (a number, a critical hit, Evade,
// a number), a monster without a bar and Resist, the player's red number; against Reference/<step>/CombatText.png. Over the world nothing
// scales with the interface (pre-merge): the scene is drawn as at 100% at every step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextPicturesTest, "ACE.Personal.UI.CombatText.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	const TCHAR* Name = TEXT("CombatText");
	static const FSlateColorBrush GroundBrush(FLinearColor(FColor(0x30, 0x34, 0x30)));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		FFixture F;
		// The scene's own sizes: the drawing's step, not the interface's.
		const int32 Draw = PersonalCombatTextView::DrawStep;
		const float S = Draw / 100.f;
		const FIntPoint Canvas(PersonalUISizes::CssPx(420.f, Draw), PersonalUISizes::CssPx(240.f, Draw));
		// Monster 1 with a bar: 98, then 412 (critical), Evade, 127 at 0.2 s intervals; seen 0.1 s after the last.
		const FVector2D Anchor1(FMath::RoundToDouble(110.0 * S) + .4, FMath::RoundToDouble(200.0 * S) + .6);
		const FVector2D Anchor2(FMath::RoundToDouble(250.0 * S), FMath::RoundToDouble(200.0 * S));
		const FVector2D AnchorMe(FMath::RoundToDouble(360.0 * S), FMath::RoundToDouble(200.0 * S));
		const double T0 = F.Clock;
		Add(1, TEXT("98"), EStyle::Damage);
		F.Clock = T0 + .2;
		Add(1, TEXT("412"), EStyle::Critical);
		F.Clock = T0 + .4;
		Add(1, TEXT("Evade"), EStyle::Word);
		Add(2, TEXT("Resist"), EStyle::Word);
		F.Clock = T0 + .5;
		Add(PlayerTarget, TEXT("36"), EStyle::Player);
		F.Clock = T0 + .6;
		Add(1, TEXT("127"), EStyle::Damage);
		const double Now = T0 + .7;
		const int32 Bracket = FMath::RoundToInt(12.f * S);
		SPersonalHealthBars::FShown Bar;
		Bar.Guid = 1;
		Bar.Share = .62f;
		Bar.Anchor = Anchor1;
		Bar.TopLeft = PersonalHealthBars::ImageTopLeftPx(Anchor1, PersonalHealthBars::DrawStep, Bracket);
		TArray<SPersonalCombatText::FShown> Items;
		auto Put = [&](int32 Target, FVector2D Anchor, bool bPlayer, TOptional<int32> BarTop)
		{
			const float Start = PersonalCombatTextView::StartBottomPx(float(Anchor.Y), bPlayer, BarTop, float(Bracket), Draw);
			for (const FPlaced& P : Layout(Target, Now, Draw))
			{
				const FEntry& E = Entries()[P.Index];
				SPersonalCombatText::FShown& Item = Items.AddDefaulted_GetRef();
				Item.Text = E.Text;
				Item.Style = E.Style;
				Item.X = float(Anchor.X);
				Item.Bottom = Start - P.OffsetPx;
				Item.Alpha = P.Alpha;
				Item.Target = Target;
			}
		};
		Put(1, Anchor1, false, TOptional<int32>(Bar.TopLeft.Y));
		Put(2, Anchor2, false, TOptional<int32>());
		Put(PlayerTarget, AnchorMe, true, TOptional<int32>());
		TestEqual(At + TEXT(": six entries placed"), Items.Num(), 6);
		const TSharedRef<SPersonalHealthBars> Bars = SNew(SPersonalHealthBars);
		Bars->SetBarsForTests(TArray<SPersonalHealthBars::FShown>{Bar});
		const TSharedRef<SPersonalCombatText> Text = SNew(SPersonalCombatText);
		Text->SetShownForTests(Items);
		const TSharedRef<SWidget> Scene = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&GroundBrush).Padding(0.f)]
			+ SOverlay::Slot()[Bars]
			+ SOverlay::Slot()[Text];
		Render(Scene, Canvas);
		const FPicture Pic = Render(Scene, Canvas);
		const FString Base = PictureDir() / TEXT("CombatText") / FString::Printf(TEXT("%d/%s"), Step, Name);
		TestTrue(At + TEXT(": the picture saved"), SavePng(Base + TEXT(".png"), Pic));
		// Every entry drew: pixels not the ground in a box around its place; the critical hit orange, the player's red.
		const FColor Ground(0x30, 0x34, 0x30);
		for (const SPersonalCombatText::FShown& Item : Items)
		{
			const int32 Size = SizePx(Item.Style, Draw);
			int32 Inked = 0, Orange = 0, Red = 0, Gold = 0;
			for (int32 Y = FMath::Max(0, FMath::RoundToInt(Item.Bottom) - Size - 4); Y < FMath::Min(Pic.H, FMath::RoundToInt(Item.Bottom) + 4); ++Y)
			{
				for (int32 X = FMath::Max(0, FMath::RoundToInt(Item.X) - 2 * Size); X < FMath::Min(Pic.W, FMath::RoundToInt(Item.X) + 2 * Size); ++X)
				{
					const FColor C = Pic.At(X, Y);
					if (FMath::Abs(C.R - Ground.R) + FMath::Abs(C.G - Ground.G) + FMath::Abs(C.B - Ground.B) > 60)
					{
						++Inked;
						Orange += C.R > 200 && C.G > 70 && C.G < 190 && C.B < 110 ? 1 : 0;
						Red += C.R > 150 && C.G < 90 && C.B < 90 ? 1 : 0;
						Gold += C.R > 180 && C.G > 140 && C.B < C.G && C.B > 40 ? 1 : 0;
					}
				}
			}
			const FString What = At + FString::Printf(TEXT(": '%s'"), *Item.Text);
			TestTrue(What + FString::Printf(TEXT(" drew (%d pixels)"), Inked), Inked > Size * 2);
			// The smooth shading: the face's colour per pixel row (the green of the row's brightest face pixel, red above 140: not the edge,
			// not the ground; the first and last face rows left out, as their pixels are blended with the edge) runs evenly from the top's
			// to the foot's, with no step of more than 14 between neighbouring rows.
			if ((Item.Style == EStyle::Damage || Item.Style == EStyle::Player) && Item.Alpha > .99f)
			{
				const PersonalCombatTextView::FLook Look = PersonalCombatTextView::LookOf(Item.Style);
				TArray<int32> Greens;
				for (int32 Y = FMath::Max(0, FMath::RoundToInt(Item.Bottom) - Size - 4); Y < FMath::Min(Pic.H, FMath::RoundToInt(Item.Bottom) + 4); ++Y)
				{
					int32 Count = 0, Brightest = -1, Green = 0;
					for (int32 X = FMath::Max(0, FMath::RoundToInt(Item.X) - 2 * Size); X < FMath::Min(Pic.W, FMath::RoundToInt(Item.X) + 2 * Size); ++X)
					{
						const FColor P = Pic.At(X, Y);
						if (P.R > 140)
						{
							++Count;
							if (P.R + P.G > Brightest)
							{
								Brightest = P.R + P.G;
								Green = P.G;
							}
						}
					}
					if (Count >= 3)
					{
						Greens.Add(Green);
					}
				}
				if (Greens.Num() > 2)
				{
					Greens.RemoveAt(0);
					Greens.Pop();
				}
				int32 Largest = 0;
				for (int32 I = 1; I < Greens.Num(); ++I)
				{
					Largest = FMath::Max(Largest, FMath::Abs(Greens[I] - Greens[I - 1]));
				}
				const FString Run = Greens.Num() ? FString::Printf(TEXT(" (%d rows, green %d at the top, %d at the foot, largest step %d; the run %d to %d)"), Greens.Num(),
					Greens[0], Greens.Last(), Largest, Look.Top.G, Look.Bottom.G) : FString(TEXT(" (no face rows)"));
				TestTrue(What + TEXT(": the face runs from light at the top to deep at the foot") + Run, Greens.Num() >= Size / 3
					&& FMath::Abs(Greens[0] - int32(Look.Top.G)) <= 24 && FMath::Abs(Greens.Last() - int32(Look.Bottom.G)) <= 24);
				TestTrue(What + TEXT(": no visible step") + Run, Greens.Num() >= 2 && Largest <= 14);
			}
			if (Item.Style == EStyle::Critical)
			{
				TestTrue(What + FString::Printf(TEXT(" orange (%d pixels)"), Orange), Orange > Size);
			}
			else if (Item.Style == EStyle::Player)
			{
				TestTrue(What + FString::Printf(TEXT(" red (%d pixels)"), Red), Red > Size);
			}
			else if (Item.Alpha > .99f)
			{
				TestTrue(What + FString::Printf(TEXT(" gold (%d pixels)"), Gold), Gold > Size / 2);
			}
		}
		// The column: the newest lowest, just above the bar; nothing of the text over the bar's image.
		int32 OverBar = 0;
		const FIntPoint BarSize = PersonalHealthBars::ImageSizePx(PersonalHealthBars::DrawStep);
		for (int32 Y = Bar.TopLeft.Y; Y < Bar.TopLeft.Y + BarSize.Y; ++Y)
		{
			for (int32 X = Bar.TopLeft.X - 10; X < Bar.TopLeft.X + BarSize.X + 10; ++X)
			{
				const FColor C = Pic.At(X, Y);
				OverBar += C.R > 200 && C.G > 150 ? 1 : 0;
			}
		}
		TestEqual(At + TEXT(": no gold over the bar"), OverBar, 0);
		PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Name, Pic, Base);
	}
	return true;
}

// Over the world nothing scales with the interface (pre-merge, gvbz 2026-12-13): the combat text (sizes, edge, glow, rise, line spacing,
// gaps), the health bar above a monster (its pictures, frame and gap) and the selection brackets' size are the same at 80, 100 and 120%.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalCombatTextNotScaledTest, "ACE.Personal.UI.CombatText.NotScaled",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalCombatTextNotScaledTest::RunTest(const FString& Parameters)
{
	using namespace PersonalCombatTextTests;
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	const int32 Steps[] = {80, 100, 120};
	// The brackets: Thwargle's, 12 retail pixels at the retail canvas's scale and the viewport's; the interface's step is not in it.
	for (const int32 Step : Steps)
	{
		PersonalUIScale::SetTestStep(Step);
		TestEqual(FString::Printf(TEXT("%d%%: the brackets' corner 12 px"), Step), FPersonalNewInterface::SelectionCornerPx(nullptr, 1.f), 12.f);
		TestEqual(FString::Printf(TEXT("%d%%: the brackets' corner at a viewport scale of 1.5"), Step), FPersonalNewInterface::SelectionCornerPx(nullptr, 1.5f), 18.f);
	}
	TestEqual(TEXT("The text's step"), PersonalCombatTextView::DrawStep, 100);
	TestEqual(TEXT("The bars' step"), PersonalHealthBars::DrawStep, 100);
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): the drawn sizes are left to the -RenderOffscreen run."));
		return true;
	}
	FPersonalUIStyle::SetDataDirForTests(FString());
	static const FSlateColorBrush GroundBrush(FLinearColor(FColor(0x30, 0x34, 0x30)));
	const FColor Ground(0x30, 0x34, 0x30);
	// The same scene at each step: a bar at 62% under a number, a critical hit (its glow) and Evade; Resist with no bar; the player's.
	SPersonalHealthBars::FShown Bar;
	Bar.Guid = 1;
	Bar.Share = .62f;
	Bar.Anchor = FVector2D(110.4, 200.6);
	Bar.TopLeft = FIntPoint(77, 175);
	auto Item = [](const TCHAR* Text, EStyle Style, float X, float Bottom)
	{
		SPersonalCombatText::FShown I;
		I.Text = Text;
		I.Style = Style;
		I.X = X;
		I.Bottom = Bottom;
		return I;
	};
	const TArray<SPersonalCombatText::FShown> Items = {Item(TEXT("98"), EStyle::Damage, 110.f, 171.f), Item(TEXT("412"), EStyle::Critical, 110.f, 128.f),
		Item(TEXT("Evade"), EStyle::Word, 110.f, 92.f), Item(TEXT("Resist"), EStyle::Word, 250.f, 184.f), Item(TEXT("36"), EStyle::Player, 360.f, 196.f)};
	const FIntPoint Canvas(420, 240);
	struct FDrawn
	{
		FPicture Pic;
		FIntRect Inked;
		int32 BarWidth = 0;
	};
	TArray<FDrawn> Drawn;
	for (const int32 Step : Steps)
	{
		PersonalUIScale::SetTestStep(Step);
		const TSharedRef<SPersonalHealthBars> Bars = SNew(SPersonalHealthBars);
		Bars->SetBarsForTests(TArray<SPersonalHealthBars::FShown>{Bar});
		const TSharedRef<SPersonalCombatText> Text = SNew(SPersonalCombatText);
		Text->SetShownForTests(Items);
		const TSharedRef<SWidget> Scene = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&GroundBrush).Padding(0.f)]
			+ SOverlay::Slot()[Bars]
			+ SOverlay::Slot()[Text];
		Render(Scene, Canvas);
		FDrawn& D = Drawn.AddDefaulted_GetRef();
		D.Pic = Render(Scene, Canvas);
		SavePng(PictureDir() / TEXT("CombatText") / FString::Printf(TEXT("NotScaled_%d.png"), Step), D.Pic);
		D.Inked = FIntRect(MAX_int32, MAX_int32, MIN_int32, MIN_int32);
		for (int32 Y = 0; Y < D.Pic.H; ++Y)
		{
			for (int32 X = 0; X < D.Pic.W; ++X)
			{
				const FColor C = D.Pic.At(X, Y);
				if (FMath::Abs(C.R - Ground.R) + FMath::Abs(C.G - Ground.G) + FMath::Abs(C.B - Ground.B) > 30)
				{
					D.Inked.Min = FIntPoint(FMath::Min(D.Inked.Min.X, X), FMath::Min(D.Inked.Min.Y, Y));
					D.Inked.Max = FIntPoint(FMath::Max(D.Inked.Max.X, X + 1), FMath::Max(D.Inked.Max.Y, Y + 1));
				}
			}
		}
		// The bar's drawn width on its middle row.
		const int32 MidY = Bar.TopLeft.Y + PersonalHealthBars::ImageSizePx(PersonalHealthBars::DrawStep).Y / 2;
		for (int32 X = 0; X < D.Pic.W; ++X)
		{
			const FColor C = D.Pic.At(X, MidY);
			D.BarWidth += FMath::Abs(C.R - Ground.R) + FMath::Abs(C.G - Ground.G) + FMath::Abs(C.B - Ground.B) > 6 ? 1 : 0;
		}
	}
	const FDrawn& At100 = Drawn[1];
	TestTrue(TEXT("100%: drawn"), At100.Inked.Width() > 0 && At100.BarWidth > 0);
	for (int32 I = 0; I < Drawn.Num(); ++I)
	{
		const FDrawn& D = Drawn[I];
		const FString At = FString::Printf(TEXT("%d%%"), Steps[I]);
		TestEqual(At + TEXT(": the bar as wide as at 100%"), D.BarWidth, At100.BarWidth);
		TestTrue(At + FString::Printf(TEXT(": the drawing's bounds as at 100%% (%d,%d to %d,%d; %d,%d to %d,%d)"), D.Inked.Min.X, D.Inked.Min.Y, D.Inked.Max.X, D.Inked.Max.Y,
			At100.Inked.Min.X, At100.Inked.Min.Y, At100.Inked.Max.X, At100.Inked.Max.Y), D.Inked == At100.Inked);
		int32 Differing = 0;
		for (int32 P = 0; P < D.Pic.Pixels.Num(); ++P)
		{
			const FColor A = D.Pic.Pixels[P], B = At100.Pic.Pixels[P];
			Differing += FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B)) > 2 ? 1 : 0;
		}
		TestEqual(At + TEXT(": every pixel as at 100%"), Differing, 0);
	}
	return true;
}

#endif
