#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Widgets/Layout/SBox.h"
#include "Misc/ScopeExit.h"
#include "ACEOpcodes.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIHudCombat.h"
#include "Personal/UI/PersonalUIHudWidgets.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/** Layout dump: the standing pieces (vitals, status bar, effects, Link Status, target window, combat bar and jump meter). */
namespace PersonalUILayoutDumpStanding
{
	using namespace PersonalUIHud;

	FACEActiveEnchantment Ench(int32 Spell, int32 Category, bool bBeneficial, float Duration, double Received)
	{
		FACEActiveEnchantment E;
		E.SpellId = Spell;
		E.SpellCategory = Category;
		E.PowerLevel = 1;
		E.bBeneficial = bBeneficial;
		E.Duration = Duration;
		E.StartTime = 0.f;
		E.ReceivedAt = Received;
		return E;
	}

	/** Spells in effect: names of the game's spells, times left from a few minutes to an hour, one without end. */
	void SetSpells(double Now)
	{
		struct FSpell
		{
			const TCHAR* Name;
			float Seconds;
		};
		static const FSpell Spells[] = {{TEXT("Strength Self VI"), 3480.f}, {TEXT("Endurance Self VI"), 3420.f}, {TEXT("Coordination Self VI"), 2710.f},
			{TEXT("Quickness Self VI"), 1835.f}, {TEXT("Focus Self VI"), 1200.f}, {TEXT("Willpower Self VI"), 905.f}, {TEXT("Armor Self VI"), 640.f},
			{TEXT("Regeneration Self VI"), 300.f}, {TEXT("Major Melee Defense"), -1.f}, {TEXT("Impenetrability VI"), 95.f}};
		TArray<FACEActiveEnchantment> All;
		for (int32 I = 0; I < UE_ARRAY_COUNT(Spells); ++I)
		{
			All.Add(Ench(1000 + I, 500 + I, true, Spells[I].Seconds > 0.f ? Spells[I].Seconds + 0.5f : -1.f, Now));
		}
		SetEnchantmentsForTests(All);
		SetSpellTextForTests([](int32 Id, FString& Name, FString& Description)
		{
			const int32 I = Id - 1000;
			if (I < 0 || I >= UE_ARRAY_COUNT(Spells))
			{
				return false;
			}
			Name = Spells[I].Name;
			Description = TEXT("Increases the caster's Strength by 35 points.");
			return true;
		});
		SetShowTimesForTests(true);
	}

	/** More spells than the list shows (its bar), from an hour to under a minute left, one without end, a name too long for its row. */
	void SetManySpells(double Now, bool bHarmful)
	{
		struct FSpell
		{
			const TCHAR* Name;
			float Seconds;
		};
		static const FSpell Good[] = {{TEXT("Strength Self VII"), 3480.f}, {TEXT("Endurance Self VII"), 3420.f}, {TEXT("Coordination Self VII"), 2710.f},
			{TEXT("Quickness Self VII"), 1835.f}, {TEXT("Focus Self VII"), 1200.f}, {TEXT("Willpower Self VII"), 905.f}, {TEXT("Armor Self VII"), 640.f},
			{TEXT("Regeneration Self VII"), 300.f}, {TEXT("Major Melee Defense"), -1.f}, {TEXT("Impenetrability VII"), 95.f}, {TEXT("Rejuvenation Self VII"), 40.f},
			{TEXT("Mana Renewal Self VII"), 2400.f}, {TEXT("Acid Protection Self VII"), 2100.f}, {TEXT("Blade Protection Self VII"), 2050.f},
			{TEXT("Fire Protection Self VII"), 1990.f}, {TEXT("Incantation of Melee Defense Mastery Self of the Long Test Name"), 3300.f},
			{TEXT("Heart Seeker Self VII"), 1500.f}, {TEXT("Defender Self VII"), 1450.f}};
		static const FSpell Bad[] = {{TEXT("Vulnerability Other VII"), 120.f}, {TEXT("Imperil Other VII"), 75.f}, {TEXT("Weakness Other VII"), 30.f},
			{TEXT("Slowness Other VII"), 210.f}, {TEXT("Corrosion VII"), 15.f}, {TEXT("Clumsiness Other VII"), 180.f}};
		const FSpell* List = bHarmful ? Bad : Good;
		const int32 Num = bHarmful ? UE_ARRAY_COUNT(Bad) : UE_ARRAY_COUNT(Good);
		TArray<FACEActiveEnchantment> All;
		for (int32 I = 0; I < Num; ++I)
		{
			All.Add(Ench(3000 + I, 700 + I, !bHarmful, List[I].Seconds > 0.f ? List[I].Seconds + 0.5f : -1.f, Now));
		}
		SetEnchantmentsForTests(All);
		SetSpellTextForTests([List, Num](int32 Id, FString& Name, FString& Description)
		{
			const int32 I = Id - 3000;
			if (I < 0 || I >= Num)
			{
				return false;
			}
			Name = List[I].Name;
			Description = TEXT("Changes the target's attributes for a while.");
			return true;
		});
		SetShowTimesForTests(true);
	}

	void Pieces()
	{
		FVitals V;
		V.bValid = true;
		V.Health = {689, 689};
		V.Stamina = {607, 843};
		V.Mana = {349, 776};
		SetVitalsForTests(V);
		SetShowNumbersForTests(true);
		FACELinkStatus Link;
		Link.bConnected = true;
		Link.bHasPing = true;
		Link.RoundTripSeconds = 0.093f;
		SetLinkStatusForTests(Link);
	}

	void Clear()
	{
		PersonalUIWindows::CloseAll();
		CloseEffects(TEXT("test"));
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		D.Options = FPersonalUIDeskOptions();
		for (const TCHAR* Id : WindowIds())
		{
			D.SetSaved(Id, nullptr);
		}
	}

	FPersonalUITargetSelection Target(int32 Guid, const TCHAR* Name, TOptional<float> Health, TOptional<float> Mana = TOptional<float>())
	{
		FPersonalUITargetSelection S;
		S.bValid = Guid != 0;
		S.Guid = Guid;
		S.Name = Name;
		S.bShowHealth = Health.IsSet();
		S.Health = Health.Get(1.f);
		S.bShowMana = Mana.IsSet();
		S.Mana = Mana.Get(1.f);
		return S;
	}

	struct FToolbarWorld
	{
		int32 Mode = int32(ACECombatMode::NonCombat);
		bool bPackOpen = false;
		TSet<int32> Open;
		PersonalUITargetToolbar::FEnv Env;
		FToolbarWorld()
		{
			Env.CombatMode = [this] { return Mode; };
			Env.Ammo = [] { return 0; };
			Env.IsPackOpen = [this] { return bPackOpen; };
			Env.IsSectionOpen = [this](int32 Gem) { return Open.Contains(Gem); };
			Env.IsGemEnabled = [](int32) { return true; };
			Env.ClickStance = [] {};
			Env.ClickPack = [] {};
			Env.ClickGem = [](int32) {};
			Env.Use = [] {};
			Env.Examine = [] {};
			Env.PutInMainPack = [](int32, int32) {};
			Env.IsDragOverPack = [] { return false; };
			PersonalUITargetToolbar::SetEnvForTests(&Env);
		}
		~FToolbarWorld()
		{
			PersonalUITargetToolbar::SetEnvForTests(nullptr);
			PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpStandingTest, "PersonalDump.UILayouts.Standing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpStandingTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	using namespace PersonalUILayoutDumpStanding;
	if (!CanDraw(*this))
	{
		return true;
	}
	FFixture Fixture(TEXT("Standing"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const double Now = 50000.0;
	ON_SCOPE_EXIT
	{
		SetVitalsForTests({});
		SetShowNumbersForTests({});
		SetIndicatorsForTests({});
		SetEnchantmentsForTests({});
		SetSpellTextForTests(nullptr);
		SetShowTimesForTests({});
		SetLinkStatusForTests({});
		PersonalUIHudCombat::SetStateForTests({});
	};
	for (const int32 Scale : Scales())
	{
		const FIntPoint Screen = SetStep(Scale, FVector2D(1300.0, 900.0));
		const FIntPoint At(PersonalUISizes::CssPx(100.f, Scale), PersonalUISizes::CssPx(100.f, Scale));
		Pieces();

		// Vitals, in each of the four arrangements.
		const TPair<EVitalsForm, const TCHAR*> Forms[] = {{EVitalsForm::HorizontalStacked, TEXT("horizontal")}, {EVitalsForm::HorizontalRow, TEXT("one_row")},
			{EVitalsForm::VerticalStacked, TEXT("vertical")}, {EVitalsForm::VerticalColumn, TEXT("one_column")}};
		for (const TPair<EVitalsForm, const TCHAR*>& Form : Forms)
		{
			Clear();
			SetIndicatorsForTests(FIndicators());
			// The vertical bars as long as the horizontal ones (gvbz's layout stretches them to the screen's height).
			if (Form.Key == EVitalsForm::VerticalStacked)
			{
				FPersonalUIWindowSaved Saved;
				Saved.bHasSize = true;
				Saved.InsideCss = FVector2D(78.0, 210.0);
				D.SetSaved(VitalsId, &Saved);
			}
			SetVitalsForm(Form.Key, TEXT("test"));
			OpenPiecesForTests();
			PersonalUIWindows::Close(StatusId);
			D.MoveTo(VitalsId, At);
			DumpDesk(*this, TEXT("vitals"), Form.Value, Scale, VitalsId, Screen);
		}

		// The status bar: the usual signs, warnings, alarm.
		for (int32 Case = 0; Case < 3; ++Case)
		{
			Clear();
			FIndicators I;
			if (Case == 0)
			{
				I.bBeneficial = true;
			}
			else if (Case == 1)
			{
				I.Link = EBand::Yellow; I.bBeneficial = true; I.bHarmful = true; I.bVitae = true; I.Burden = EBand::Yellow;
			}
			else
			{
				I.Link = EBand::Red; I.bHarmful = true; I.bVitae = true; I.Burden = EBand::Red; I.bChess = true;
			}
			SetIndicatorsForTests(I);
			SetVitalsForm(EVitalsForm::HorizontalStacked, TEXT("test"));
			OpenPiecesForTests();
			PersonalUIWindows::Close(VitalsId);
			D.MoveTo(StatusId, At);
			DumpDesk(*this, TEXT("status_bar"), Case == 0 ? TEXT("usual") : Case == 1 ? TEXT("warnings") : TEXT("alarm"), Scale, StatusId, Screen);
		}

		// The effects window: nothing selected, a spell selected.
		for (const bool bSelected : {false, true})
		{
			Clear();
			SetSpells(Now);
			SelectSpell(0, TEXT("test"));
			ToggleEffects(EEffects::Beneficial, TEXT("test"));
			PersonalUIWindows::Open(*D.FindSpec(EffectsId), SNew(SPersonalUIEffects).List(EEffects::Beneficial).Now(Now));
			if (bSelected)
			{
				SelectSpell(1003, TEXT("test"));
			}
			D.MoveTo(EffectsId, At);
			DumpDesk(*this, TEXT("effects"), bSelected ? TEXT("selected") : TEXT("list"), Scale, EffectsId, Screen);
		}

		// The effects window filled: more spells than fit, one about to run out, one without end, a long name cut; a spell selected and
		// another hovered. Then the harmful list.
		for (const bool bHarmful : {false, true})
		{
			Clear();
			SetManySpells(Now, bHarmful);
			SelectSpell(0, TEXT("test"));
			const EEffects List = bHarmful ? EEffects::Harmful : EEffects::Beneficial;
			ToggleEffects(List, TEXT("test"));
			TSharedPtr<SPersonalUIEffects> Effects;
			PersonalUIWindows::Open(*D.FindSpec(EffectsId), SAssignNew(Effects, SPersonalUIEffects).List(List).Now(Now));
			SelectSpell(bHarmful ? 3002 : 3003, TEXT("test"));
			D.MoveTo(EffectsId, At);
			Paint(DeskScene(), Screen);
			DumpDesk(*this, TEXT("effects"), bHarmful ? TEXT("harmful") : TEXT("list_filled"), Scale, EffectsId, Screen, [Effects]() { Hover(Effects->GetRow(1)); });
		}

		// Link Status.
		Clear();
		ToggleLink(TEXT("test"));
		D.MoveTo(LinkId, At);
		DumpDesk(*this, TEXT("link_status"), TEXT("window"), Scale, LinkId, Screen);

		// The combat bar (melee, missile) and the jump meter.
		{
			namespace HC = PersonalUIHudCombat;
			struct FCase
			{
				const TCHAR* State;
				int32 Mode;
				float Mark;
				bool bJump;
			};
			const FCase Cases[] = {{TEXT("melee"), 2, .5f, false}, {TEXT("missile"), 4, .25f, false}, {TEXT("jump_meter"), 1, .5f, true}};
			for (const FCase& C : Cases)
			{
				Clear();
				HC::FCombatState S;
				S.bValid = true;
				S.Mode = C.Mode;
				S.Mark = C.Mark;
				S.Height = HC::Medium;
				S.bAutoRepeat = true;
				S.bAutoTarget = true;
				S.bViewCombat = false;
				if (C.bJump)
				{
					S.Jump = .62f;
				}
				HC::SetStateForTests(S);
				HC::SyncWindowsForTests();
				const FString Id = C.bJump ? HC::JumpId : HC::CombatId;
				D.MoveTo(Id, At);
				DumpDesk(*this, TEXT("combat_bar"), C.State, Scale, Id, Screen);
			}
			HC::SetStateForTests({});
			HC::SyncWindowsForTests();
		}

		// The target window in each stance.
		{
			Clear();
			FToolbarWorld World;
			struct FCase
			{
				const TCHAR* State;
				int32 Mode;
				bool bOpen;
				int32 OnGem;
				FPersonalUITargetSelection Sel;
			};
			const FCase Cases[] = {
				{TEXT("peace"), int32(ACECombatMode::NonCombat), false, INDEX_NONE, Target(0x70000010, TEXT("Young Mosswart"), 0.62f)},
				{TEXT("melee"), int32(ACECombatMode::Melee), true, 1, FPersonalUITargetSelection()},
				{TEXT("missile"), int32(ACECombatMode::Missile), false, INDEX_NONE, Target(0x70000020, TEXT("Peerless Sparking Atlan Sword"), {})},
				{TEXT("magic"), int32(ACECombatMode::Magic), false, INDEX_NONE, Target(0x80001010, TEXT("Orb of the Ironsea"), {}, 0.74f)},
			};
			const PersonalUITargetToolbar::FLayoutPx L = PersonalUITargetToolbar::Layout(Scale);
			for (const FCase& C : Cases)
			{
				World.Mode = C.Mode;
				World.bPackOpen = C.bOpen;
				World.Open.Reset();
				if (C.OnGem != INDEX_NONE)
				{
					World.Open.Add(C.OnGem);
				}
				PersonalUITargetBar::SetSelectionForTests(C.Sel);
				TSharedRef<SWidget> Bar = SNew(SBox).WidthOverride(PersonalUIScale::Units(L.Size.X)).HeightOverride(PersonalUIScale::Units(L.Size.Y))[SNew(SPersonalUITargetToolbar)];
				DumpWidget(*this, TEXT("target_window"), C.State, Scale, Bar, PersonalUISizes::CssPx(48.f, Scale));
			}
		}
	}
	Clear();
	return true;
}
#endif
