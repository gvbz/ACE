#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Brushes/SlateColorBrush.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUIShortcutMacro.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/** Layout dump: the Shortcut Menu (1 to 4 rows, unpinned and pinned), the Auxiliary Menu and the macro window. */
namespace PersonalUILayoutDumpShortcut
{
	namespace SB = PersonalUIShortcutBars;
	using PersonalUIShortcuts::FSlot;

	constexpr int32 Player = 0x50000001;
	const FColor SpellColor(0x3a, 0x5a, 0x8a), ItemColor(0x8a, 0x5a, 0x2a);

	struct FScope
	{
		FString Folder;
		SB::FUseEnv Use;
		SB::FAuxEnv Aux;
		int32 AuxItems[PersonalUIShortcuts::AuxSlots] = {};
		FSlateColorBrush SpellBrush{FLinearColor(SpellColor)};
		FSlateColorBrush ItemBrush{FLinearColor(ItemColor)};

		FScope()
		{
			Folder = FPaths::ProjectSavedDir() / TEXT("Automation/LayoutDump/Shortcuts.bars");
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
			PersonalUILayoutDump::ArtTints().Add(SpellColor, TEXT("spell icon"));
			PersonalUILayoutDump::ArtTints().Add(ItemColor, TEXT("item icon"));
			SB::ResetForTests();
			SB::SetFolderForTests(Folder);
			SB::SetCharacterForTests(TEXT("Test Server"), Player);
			Use.CastSpell = [](int32) { return true; };
			Use.CastWith = [](int32, int32) { return true; };
			Use.UseItem = [](int32) {};
			Use.UseKit = [](int32) { return true; };
			Use.TargetSelf = [] {};
			Use.Attack = [](int32) {};
			Use.Dispatch = [](const FString&) { return true; };
			Use.Notice = [](const FString&) {};
			SB::SetUseEnvForTests(&Use);
			Aux.Get = [this](int32 Slot) { return AuxItems[Slot]; };
			Aux.Add = [](int32, int32, int32) {};
			Aux.Remove = [](int32) {};
			Aux.Use = [](int32) {};
			Aux.Stack = [](int32 Guid) { return (Guid & 3) == 0 ? 25 : 1; };
			SB::SetAuxEnvForTests(&Aux);
			const FSlateBrush* Spell = PersonalUILayoutDump::ArtBrush(SpellColor, TEXT("spell icon"));
			const FSlateBrush* ItemIcon = PersonalUILayoutDump::ArtBrush(ItemColor, TEXT("item icon"));
			PersonalUIShortcutBarsWidgets::SetIconsForTests([Spell, ItemIcon](const FSlot& S, int32 AuxItem)
			{
				PersonalUIShortcutBarsWidgets::FIcons I;
				I.Icon = AuxItem ? ItemIcon : S.IsEmpty() ? nullptr : Spell;
				I.bSpell = S.Kind == PersonalUIShortcuts::EKind::Spell;
				return I;
			});
			SB::SetWorldForTests({});
		}

		~FScope()
		{
			SB::CloseMacroWindow(TEXT("test"));
			PersonalUIWindows::CloseAll();
			SB::ResetForTests();
			PersonalUIShortcutBarsWidgets::SetIconsForTests(nullptr);
			PersonalUIShortcutMacro::SetIconSourceForTests(nullptr);
			SB::SetUseEnvForTests(nullptr);
			SB::SetAuxEnvForTests(nullptr);
		}
	};

	/** A page with spells bound: every row's first eight slots and its eleventh. */
	void Fill(int32 Page)
	{
		SB::SetPage(Page, TEXT("test"));
		for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
		{
			SB::Clear(P, TEXT("test"));
		}
		for (int32 Row = 0; Row < PersonalUIShortcuts::MaxRows; ++Row)
		{
			for (int32 C : {0, 1, 2, 3, 4, 5, 6, 7, 10})
			{
				SB::Bind(PersonalUIShortcuts::PlaceOf(Row, C), FSlot::MakeSpell(1000 + Row * 20 + C, TEXT("Spell"), 0), TEXT("test"));
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpShortcutTest, "PersonalDump.UILayouts.Shortcut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpShortcutTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	using namespace PersonalUILayoutDumpShortcut;
	if (!CanDraw(*this))
	{
		return true;
	}
	FFixture Fixture(TEXT("Shortcut"));
	FScope Scope;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Scale : Scales())
	{
		const FIntPoint Screen = SetStep(Scale, FVector2D(1400.0, 950.0));
		const FIntPoint At(PersonalUISizes::CssPx(100.f, Scale), PersonalUISizes::CssPx(100.f, Scale));
		for (int32 Rows = 1; Rows <= 4; ++Rows)
		{
			for (const bool bPinned : {false, true})
			{
				PersonalUIWindows::CloseAll();
				SB::CloseMacroWindow(TEXT("test"));
				D.SetSaved(SB::MainId, nullptr);
				D.SetSaved(SB::AuxId, nullptr);
				SB::SetRows(Rows);
				Fill(0);
				SB::SyncWindowsForTests();
				PersonalUIWindows::Close(SB::AuxId, TEXT("test"));
				D.MoveTo(SB::MainId, At);
				PersonalUIWindows::SetPinned(SB::MainId, bPinned);
				DumpDesk(*this, TEXT("shortcut_menu"), FString::Printf(TEXT("%d_row%s%s"), Rows, Rows > 1 ? TEXT("s") : TEXT(""), bPinned ? TEXT("_pinned") : TEXT("")), Scale, SB::MainId, Screen);
				PersonalUIWindows::SetPinned(SB::MainId, false);
			}
		}

		// The Auxiliary Menu: items on ten of its sixteen slots.
		PersonalUIWindows::CloseAll();
		D.SetSaved(SB::MainId, nullptr);
		D.SetSaved(SB::AuxId, nullptr);
		for (int32 I = 0; I < PersonalUIShortcuts::AuxSlots; ++I)
		{
			Scope.AuxItems[I] = (I % 8) < 5 ? 0x80000100 + I : 0;
		}
		SB::SetRows(3);
		SB::SyncWindowsForTests();
		PersonalUIWindows::Close(SB::MainId, TEXT("test"));
		D.MoveTo(SB::AuxId, At);
		DumpDesk(*this, TEXT("auxiliary_menu"), TEXT("items"), Scale, SB::AuxId, Screen);

		// The macro window: a plain macro, and each function with options.
		struct FCase
		{
			const TCHAR* State;
			bool bFunction;
			PersonalUIShortcutMacro::EFunction Function;
		};
		const FCase Cases[] = {{TEXT("macro"), false, PersonalUIShortcutMacro::EFunction::BuffSequence},
			{TEXT("auto_buff"), true, PersonalUIShortcutMacro::EFunction::BuffSequence},
			{TEXT("health_recovery"), true, PersonalUIShortcutMacro::EFunction::HealthRecovery},
			{TEXT("stamina_recovery"), true, PersonalUIShortcutMacro::EFunction::StaminaRecovery},
			{TEXT("mana_recovery"), true, PersonalUIShortcutMacro::EFunction::ManaRecovery},
			{TEXT("summon"), true, PersonalUIShortcutMacro::EFunction::Summon},
			{TEXT("attack"), true, PersonalUIShortcutMacro::EFunction::MissileMedium}};
		for (const FCase& C : Cases)
		{
			PersonalUIWindows::CloseAll();
			SB::CloseMacroWindow(TEXT("test"));
			PersonalUIWindows::Forget(SB::MacroWindowId);
			SB::SetPage(0, TEXT("test"));
			SB::Clear(PersonalUIShortcuts::PlaceOf(2, 5), TEXT("test"));
			SB::OpenMacroWindow(PersonalUIShortcuts::PlaceOf(2, 5), TEXT("test"));
			const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
			if (!W)
			{
				AddError(TEXT("the macro window did not open"));
				continue;
			}
			if (C.bFunction)
			{
				W->ShowTab(PersonalUIShortcutMacro::ETab::Function, TEXT("test"));
				W->ChooseFunction(C.Function);
			}
			else
			{
				W->GetCommandsInput()->SetText(FText::FromString(TEXT("/hom\n/wait 30000\n/f I'm home.")));
			}
			D.MoveTo(SB::MacroWindowId, At);
			DumpDesk(*this, TEXT("macro_window"), C.State, Scale, SB::MacroWindowId, Screen);
		}
		SB::CloseMacroWindow(TEXT("test"));
	}
	PersonalUIWindows::CloseAll();
	return true;
}
#endif
