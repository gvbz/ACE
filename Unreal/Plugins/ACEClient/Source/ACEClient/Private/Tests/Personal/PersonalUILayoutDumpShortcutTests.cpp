#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Brushes/SlateColorBrush.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIItemList.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIRecoveryOptions.h"
#include "Personal/UI/PersonalUIRecoveryWidgets.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISpells.h"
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

	PersonalUIShortcuts::FListItem ListItem(int32 Guid, const TCHAR* Name, int32 Role = 0, int32 Vital = 0)
	{
		PersonalUIShortcuts::FListItem L;
		L.Guid = Guid;
		L.Name = Name;
		L.Icon = 0x06001000 + (Guid & 0xFF);
		L.ItemType = 0x80;
		L.Role = Role;
		L.Vital = Vital;
		return L;
	}

	PersonalUIShortcuts::FListItem ListSpell(int32 Spell, const TCHAR* Name)
	{
		PersonalUIShortcuts::FListItem L;
		L.Spell = Spell;
		L.Name = Name;
		return L;
	}

	/**
	 * The macro window with its lists filled: the art the lists and the icon grid draw (item icons need a pack's state), a world where
	 * some items are carried and the others not (drawn as not available), and the picker's icons. All put back at the end.
	 */
	struct FFilledMacro
	{
		FPersonalUIBackpackSnapshot Pack;
		FPersonalUIBackpackArt Art;
		PersonalUISpells::FEnv SpellsEnv;
		explicit FFilledMacro()
		{
			const FSlateBrush* Spell = PersonalUILayoutDump::ArtBrush(SpellColor, TEXT("spell icon"));
			const FSlateBrush* ItemIcon = PersonalUILayoutDump::ArtBrush(ItemColor, TEXT("item icon"));
			Pack.bValid = true;
			Pack.PlayerGuid = Player;
			Art.Item = [ItemIcon](const FPersonalUIBackpackItem&) { FPersonalUIBackpackIcons I; I.Icon = ItemIcon; return I; };
			PersonalUIBackpack::SetSnapshotForTests(&Pack);
			PersonalUIBackpack::SetArtForTests(&Art);
			SpellsEnv.Icon = [Spell](int32 Id) -> const FSlateBrush* { return Id > 0 ? Spell : nullptr; };
			PersonalUISpells::SetEnvForTests(&SpellsEnv);
			PersonalUIShortcutMacro::SetIconSourceForTests([](bool bAll)
			{
				TArray<PersonalUIShortcutMacro::FIcon> Out;
				for (int32 I = 0; I < (bAll ? 293 : 12); ++I)
				{
					Out.Add({uint32(0x06001000 + I), I % 5 == 0 ? FString::Printf(TEXT("Mana Stone %d"), I) : FString(), 0});
				}
				return Out;
			});
			SB::FWorld W;
			W.bInWorld = true;
			W.Player = Player;
			for (const int32 Guid : {0x80000601, 0x80000602, 0x80000611, 0x80000612, 0x80000621, 0x80000623, 0x80000631, 0x80000632, 0x80000633})
			{
				FACEWorldObject O;
				O.Guid = Guid;
				O.Name = TEXT("Carried");
				W.Inventory.Add(O);
			}
			W.KnownSpells = {2001, 2002, 2003, 2004};
			SB::SetWorldForTests(W);
		}
		~FFilledMacro()
		{
			SB::SetWorldForTests({});
			PersonalUIShortcutMacro::SetIconSourceForTests(nullptr);
			PersonalUISpells::SetEnvForTests(nullptr);
			PersonalUIBackpack::SetArtForTests(nullptr);
			PersonalUIBackpack::SetSnapshotForTests(nullptr);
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

		// The macro window filled: the Macro tab's icons with one picked; Auto Buff's Casting Items and Additional Spells and Items, Summon's
		// Essences, Health Recovery's items: each list scrolls, has a row not carried, a long name, a row selected and another hovered.
		{
			FFilledMacro Filled;
			using PersonalUIShortcutMacro::EFunction;
			using ERole = PersonalUIRecovery::ERole;
			struct FFilledCase
			{
				const TCHAR* State;
				bool bFunction;
				EFunction Function;
				FSlot Slot;
			};
			FSlot Buffs = FSlot::MakeBuffs();
			Buffs.CastingItems = {ListItem(0x80000601, TEXT("Test Orb")), ListItem(0x80000602, TEXT("Test Wand")), ListItem(0x80000603, TEXT("Test Staff Not Carried")),
				ListItem(0x80000604, TEXT("Test Scepter of the Long Name That Runs Past the Row's End"))};
			Buffs.Added = {ListSpell(2001, TEXT("Strength Self VII")), ListItem(0x80000611, TEXT("Test Mana Stone")), ListSpell(2002, TEXT("Incantation of Melee Defense Mastery Self of the Long Name")),
				ListItem(0x80000613, TEXT("Test Gem Not Carried")), ListSpell(2003, TEXT("Quickness Self VII"))};
			FSlot Summon = FSlot::MakeSummon();
			Summon.Essences = {ListItem(0x80000621, TEXT("Test Essence")), ListItem(0x80000622, TEXT("Test Essence Not Carried")), ListItem(0x80000623, TEXT("Test Essence of the Long Name That Runs Past the Row's End")),
				ListItem(0x80000624, TEXT("Another Essence Not Carried"))};
			FSlot Health = FSlot::MakeRecovery(PersonalUIRecovery::EVital::Health);
			Health.RecoveryItems = {ListItem(0x80000631, TEXT("Test Healing Kit"), int32(ERole::Kit), 1), ListItem(0x80000632, TEXT("Test Health Potion"), int32(ERole::Food), 1),
				ListItem(0x80000633, TEXT("Test Life Wand"), int32(ERole::Caster)), ListItem(0x80000634, TEXT("Test Food Not Carried"), int32(ERole::Food), 1)};
			const FFilledCase FilledCases[] = {{TEXT("macro_filled"), false, EFunction::BuffSequence, FSlot()}, {TEXT("auto_buff_filled"), true, EFunction::BuffSequence, Buffs},
				{TEXT("summon_filled"), true, EFunction::Summon, Summon}, {TEXT("health_recovery_filled"), true, EFunction::HealthRecovery, Health}};
			for (const FFilledCase& C : FilledCases)
			{
				PersonalUIWindows::CloseAll();
				SB::CloseMacroWindow(TEXT("test"));
				PersonalUIWindows::Forget(SB::MacroWindowId);
				SB::SetPage(0, TEXT("test"));
				const int32 Place = PersonalUIShortcuts::PlaceOf(2, 5);
				SB::Clear(Place, TEXT("test"));
				if (!C.Slot.IsEmpty())
				{
					SB::Bind(Place, C.Slot, TEXT("test"));
				}
				SB::OpenMacroWindow(Place, TEXT("test"));
				const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(SB::MacroWindow());
				if (!W)
				{
					AddError(TEXT("the macro window did not open"));
					continue;
				}
				TArray<TSharedPtr<SPersonalUIItemList>> Lists;
				if (C.bFunction)
				{
					W->ShowTab(PersonalUIShortcutMacro::ETab::Function, TEXT("test"));
					W->ChooseFunction(C.Function);
					Lists = {W->GetCastingList(), W->GetAddedList(), W->GetEssenceList(), W->GetRecoveryOptions() ? W->GetRecoveryOptions()->GetItemList() : nullptr};
				}
				else
				{
					W->GetCommandsInput()->SetText(FText::FromString(TEXT("/hom\n/wait 30000\n/f I'm home.")));
					W->PickIcon(0x06001003);
				}
				for (const TSharedPtr<SPersonalUIItemList>& L : Lists)
				{
					if (L && L->GetRows().Num() > 1)
					{
						L->Select(1);
					}
				}
				D.MoveTo(SB::MacroWindowId, At);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, TEXT("macro_window"), C.State, Scale, SB::MacroWindowId, Screen, [Lists]()
				{
					for (const TSharedPtr<SPersonalUIItemList>& L : Lists)
					{
						if (L && L->GetRows().Num() > 2)
						{
							Hover(L->GetRows()[2]);
						}
					}
				});
			}
			SB::CloseMacroWindow(TEXT("test"));
			SB::Clear(PersonalUIShortcuts::PlaceOf(2, 5), TEXT("test"));
		}
	}
	PersonalUIWindows::CloseAll();
	return true;
}
#endif
