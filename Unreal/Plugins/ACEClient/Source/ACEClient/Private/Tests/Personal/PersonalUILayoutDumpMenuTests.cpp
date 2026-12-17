#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Brushes/SlateColorBrush.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/** Layout dump: the main menu window on every page of every section, and the main pack's window. */
namespace PersonalUILayoutDumpMenu
{
	constexpr int32 Player = 0x50000001;

	FPersonalUIBackpackItem Item(int32 Guid, const FString& Tip, int32 Count = 0)
	{
		FPersonalUIBackpackItem Out;
		Out.Guid = Guid;
		Out.Tip = Tip;
		Out.Count = Count;
		Out.IconId = 0x06001000 + (Guid & 0xFF);
		return Out;
	}

	/** A made-up inventory: the main pack with 38 items (some stacks), side packs of 24 slots, three worn items, burden 210%. */
	FPersonalUIBackpackSnapshot Inventory(int32 SidePacks = 5)
	{
		FPersonalUIBackpackSnapshot S;
		S.bValid = true;
		S.Server = TEXT("Test Server");
		S.Character = TEXT("Tester");
		S.PlayerGuid = Player;
		FPersonalUIBackpackPack& Main = S.Packs.AddDefaulted_GetRef();
		Main.Guid = Player;
		Main.bMain = true;
		Main.Name = TEXT("Backpack");
		Main.Slots = 102;
		const TMap<int32, int32> Counts = {{2, 12}, {3, 100}, {5, 35}, {12, 100}, {13, 12}, {16, 35}, {20, 12}, {23, 100}, {26, 35}, {29, 12}, {34, 35}, {35, 100}};
		for (int32 I = 0; I < 38; ++I)
		{
			const int32 Count = Counts.FindRef(I);
			Main.Items.Add(Item(0x80001000 + I, Count ? FString::Printf(TEXT("%d Healing Potions"), Count) : FString::Printf(TEXT("Item %d"), I), Count));
		}
		for (int32 P = 0; P < SidePacks; ++P)
		{
			FPersonalUIBackpackPack& Pack = S.Packs.AddDefaulted_GetRef();
			Pack.Guid = 0x80000101 + P;
			Pack.Name = P == 0 ? FString(TEXT("Pack")) : FString::Printf(TEXT("Pack %d"), P + 1);
			Pack.Slots = 24;
			Pack.Icon = Item(Pack.Guid, Pack.Name);
			const int32 N = P == 0 ? 5 : (P * 5) % 24;
			for (int32 I = 0; I < N; ++I)
			{
				Pack.Items.Add(Item(0x80002000 + P * 100 + I, P == 0 ? TEXT("250 Pyreals") : TEXT("Gem"), P == 0 ? 250 : 0));
			}
		}
		S.Worn.SetNum(PersonalUIBackpack::Places().Num());
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("Chest"))] = Item(0x80003001, TEXT("Chainmail Tunic"));
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("LeftRing"))] = Item(0x80003002, TEXT("Gold Ring"));
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("Weapon"))] = Item(0x80003003, TEXT("Long Sword"));
		S.Capacity = 10000;
		S.Burden = 21000;
		S.ModelHash = 1;
		S.SigilsUnlocked = 7;
		S.PackPlaces = SidePacks;
		return S;
	}

	/** Item icons stand in as plain colors (written as game art). */
	const FColor IconColor(0x8a, 0x5a, 0x2a), MainColor(0x6a, 0x4a, 0x2a);

	FPersonalUIBackpackArt Art()
	{
		const FSlateBrush* IconBrush = PersonalUILayoutDump::ArtBrush(IconColor, TEXT("item icon"));
		const FSlateBrush* MainBrush = PersonalUILayoutDump::ArtBrush(MainColor, TEXT("item icon"));
		FPersonalUIBackpackArt A;
		A.Item = [IconBrush](const FPersonalUIBackpackItem&) { FPersonalUIBackpackIcons I; I.Icon = IconBrush; return I; };
		A.MainPack = [MainBrush](bool) { FPersonalUIBackpackIcons I; I.Icon = MainBrush; return I; };
		return A;
	}

	/** The pack's state, the made-up inventory and its art, the menu's own files. */
	struct FScope
	{
		FPersonalUIBackpackSnapshot Snapshot = Inventory();
		FPersonalUIBackpackArt Icons = Art();
		FPersonalUIBackpackEnv Env;
		FScope()
		{
			PersonalUILayoutDump::ArtTints().Add(IconColor, TEXT("item icon"));
			PersonalUILayoutDump::ArtTints().Add(MainColor, TEXT("item icon"));
			PersonalUIBackpack::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation/LayoutDump/Backpack.json"));
			IFileManager::Get().Delete(*(FPaths::ProjectSavedDir() / TEXT("Automation/LayoutDump/Backpack.json")), false, true, true);
			PersonalUIBackpack::SetEnvForTests(&Env);
			PersonalUIBackpack::SetSnapshotForTests(&Snapshot);
			PersonalUIBackpack::SetArtForTests(&Icons);
			PersonalUIControls::SetListInPlaceForTests(true);
			PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
		}
		~FScope()
		{
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIBackpack::SetSnapshotForTests(nullptr);
			PersonalUIBackpack::SetArtForTests(nullptr);
			PersonalUIBackpack::SetEnvForTests(nullptr);
			PersonalUIBackpack::SetSavePathForTests(FString());
			PersonalUIControls::SetListInPlaceForTests(false);
		}
	};

	/** "Game Play" to "game_play". */
	FString FileName(const FString& Name)
	{
		FString Out;
		for (const TCHAR C : Name.ToLower())
		{
			Out.AppendChar(FChar::IsAlnum(C) ? C : TEXT('_'));
		}
		return Out;
	}

	void Fresh()
	{
		PersonalUIMenu::CloseAll(TEXT("test"));
		PersonalUIWindows::CloseAll();
		for (int32 N = 1; N <= 5; ++N)
		{
			PersonalUIWindows::Forget(FString::Printf(TEXT("Menu%d"), N));
		}
		PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
		PersonalUIWindows::Forget(PersonalUIMenu::ConfigPageId);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpMenuTest, "PersonalDump.UILayouts.Menu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpMenuTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	using namespace PersonalUILayoutDumpMenu;
	if (!CanDraw(*this))
	{
		return true;
	}
	FFixture Fixture(TEXT("Menu"));
	FScope Scope;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	for (const int32 Scale : Scales())
	{
		const FIntPoint Screen = SetStep(Scale, FVector2D(1400.0, 1100.0));
		const FIntPoint At(PersonalUISizes::CssPx(100.f, Scale), PersonalUISizes::CssPx(100.f, Scale));
		const int32 NumSections = PersonalUIMenu::Sections().Num();
		for (int32 Section = 0; Section < NumSections; ++Section)
		{
			const FString Page = FileName(PersonalUIMenu::SectionName(Section));
			const int32 Pages = PersonalUIMenu::NumPages(Section);
			for (int32 P = 0; P < FMath::Max(1, Pages); ++P)
			{
				Fresh();
				const FString Id = PersonalUIMenu::OpenNew(Section, Pages ? P : INDEX_NONE, FString(), TEXT("test"));
				if (Id.IsEmpty())
				{
					AddError(FString::Printf(TEXT("%d%%: section %s page %d did not open"), Scale, *Page, P));
					continue;
				}
				D.MoveTo(Id, At);
				const FString State = Pages ? FileName(PersonalUIMenu::PageName(Section, P)) : FString(TEXT("page"));
				DumpDesk(*this, Page, State, Scale, Id, Screen);
				// The frame itself: the Backpack's window unpinned and pinned.
				if (Section == PersonalUIMenu::FindSection(TEXT("Backpack")))
				{
					DumpDesk(*this, TEXT("main_menu_window"), TEXT("unpinned"), Scale, Id, Screen);
					PersonalUIMenu::SetPinned(Id, true);
					DumpDesk(*this, TEXT("main_menu_window"), TEXT("pinned"), Scale, Id, Screen);
					PersonalUIMenu::SetPinned(Id, false);
				}
			}
		}

		// The main pack's window.
		Fresh();
		if (PersonalUIPackWindows::Open(Player))
		{
			const FString Id = PersonalUIPackWindows::IdFor(Player);
			D.MoveTo(Id, At);
			DumpDesk(*this, TEXT("main_pack_window"), TEXT("main_pack"), Scale, Id, Screen);
		}
		else
		{
			AddError(TEXT("the main pack's window did not open"));
		}
	}
	Fresh();
	return true;
}
#endif
