#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Brushes/SlateColorBrush.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Widgets/SVirtualWindow.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPieceNames.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISplitWindow.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * Frame cost of the Backpack and Config pages (2026-12-03): the work done while a page is open and nothing changes, and while the
 * pointer moves over it. Each page in a main menu window on the windows' layer, painted frame by frame as Slate paints a frame (its
 * widgets ticked and painted), the pointer's moves routed through the hit test grid as Slate routes them (leave, enter, move, cursor
 * query). Counted: the option read for the Interface Scale step (at most once a frame), piece names made (none once each look has
 * been drawn), the style's lookups of a piece's look (one a piece) and the page's builds (none). The time a frame takes is logged, with no limit (it depends on the machine). The step
 * comes from the option here, not from a test step, so the option's reads are what the game does. No renderer needed.
 */
namespace PersonalUIFrameCostTests
{
	constexpr int32 Frames = 120;

	/** A window painted frame by frame, with the pointer moved over it. */
	struct FCostScene
	{
		TSharedRef<SVirtualWindow> Window;
		FHittestGrid Grid;
		FIntPoint Size;
		TArray<TWeakPtr<SWidget>> Hovered;
		FVector2D Last = FVector2D(-100.0, -100.0);

		FCostScene(const TSharedRef<SWidget>& Content, FIntPoint InSize)
			: Window(SNew(SVirtualWindow).Size(FVector2D(InSize)))
			, Size(InSize)
		{
			Window->SetContent(Content);
		}

		void Paint()
		{
			++GFrameCounter;
			Window->SlatePrepass(1.f);
			const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(Size), FSlateLayoutTransform());
			Grid.SetHittestArea(FVector2D::ZeroVector, FVector2D(Size));
			Grid.Clear();
			FSlateWindowElementList Elements(Window);
			const FPaintArgs Args(nullptr, Grid, FVector2D::ZeroVector, FApp::GetCurrentTime(), 1.f / 60.f);
			Window->Paint(Args, Geometry, Geometry.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
		}

		/** The pointer moved to a point, as Slate routes a move: leave the widgets no longer under it, enter the new ones, the move and the cursor query. */
		void Move(FVector2D At)
		{
			const FPointerEvent Event(0, At, Last, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState());
			const TArray<FWidgetAndPointer> Path = Grid.GetBubblePath(At, 0.f, false);
			for (const TWeakPtr<SWidget>& Weak : Hovered)
			{
				const TSharedPtr<SWidget> Was = Weak.Pin();
				if (Was && !Path.ContainsByPredicate([&Was](const FWidgetAndPointer& W) { return &W.Widget.Get() == Was.Get(); }))
				{
					Was->OnMouseLeave(Event);
				}
			}
			TArray<TWeakPtr<SWidget>> Now;
			for (const FWidgetAndPointer& W : Path)
			{
				if (!Hovered.ContainsByPredicate([&W](const TWeakPtr<SWidget>& H) { return H.Pin().Get() == &W.Widget.Get(); }))
				{
					W.Widget->OnMouseEnter(W.Geometry, Event);
				}
				Now.Add(W.Widget);
			}
			Hovered = MoveTemp(Now);
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				if (Path[I].Widget->OnMouseMove(Path[I].Geometry, Event).IsEventHandled())
				{
					break;
				}
			}
			for (int32 I = Path.Num() - 1; I >= 0; --I)
			{
				if (Path[I].Widget->OnCursorQuery(Path[I].Geometry, Event).IsEventHandled())
				{
					break;
				}
			}
			Last = At;
		}

		/** A fixed raster over a rect (six rows, 8 px apart along a row), one frame painted after each move. Returns the frames. */
		int32 Sweep(const FIntRect& R)
		{
			int32 N = 0;
			for (int32 Row = 0; Row < 6; ++Row)
			{
				const int32 Y = R.Min.Y + (R.Height() * (2 * Row + 1)) / 12;
				for (int32 X = R.Min.X + 4; X < R.Max.X - 4; X += 8)
				{
					Move(FVector2D(Row % 2 ? R.Max.X - (X - R.Min.X) : X, Y) + FVector2D(0.5, 0.5));
					Paint();
					++N;
				}
			}
			Move(FVector2D(-100.0, -100.0));
			Paint();
			return N + 1;
		}
	};

	/** The work counted. */
	struct FCostCounts
	{
		int32 OptionReads = 0;
		int32 NamesMade = 0;
		int32 Lookups = 0;

		static FCostCounts Now()
		{
			FCostCounts C;
			C.OptionReads = PersonalUIScale::OptionReadsForTests();
			C.NamesMade = PersonalUIPieceNames::MadeForTests();
			C.Lookups = FPersonalUIStyle::LookupsForTests();
			return C;
		}
		FCostCounts operator-(const FCostCounts& O) const
		{
			FCostCounts C;
			C.OptionReads = OptionReads - O.OptionReads;
			C.NamesMade = NamesMade - O.NamesMade;
			C.Lookups = Lookups - O.Lookups;
			return C;
		}
	};

	FPersonalUIBackpackItem Item(int32 Guid, int32 Count = 0)
	{
		FPersonalUIBackpackItem Out;
		Out.Guid = Guid;
		Out.Tip = FString::Printf(TEXT("Item %d"), Guid & 0xFFF);
		Out.Count = Count;
		Out.IconId = 0x06001000 + (Guid & 0xFF);
		return Out;
	}

	/** About gvbz's character: the main backpack with 38 items (some stacks), five side packs, three worn items. */
	FPersonalUIBackpackSnapshot MakeInventory()
	{
		FPersonalUIBackpackSnapshot S;
		S.bValid = true;
		S.Server = TEXT("Test Server");
		S.Character = TEXT("Tester");
		S.PlayerGuid = 0x50000001;
		FPersonalUIBackpackPack& Main = S.Packs.AddDefaulted_GetRef();
		Main.Guid = S.PlayerGuid;
		Main.bMain = true;
		Main.Name = TEXT("Backpack");
		Main.Slots = 102;
		for (int32 I = 0; I < 38; ++I)
		{
			Main.Items.Add(Item(0x80001000 + I, I % 5 == 2 ? 12 : 0));
		}
		for (int32 P = 0; P < 5; ++P)
		{
			FPersonalUIBackpackPack& Pack = S.Packs.AddDefaulted_GetRef();
			Pack.Guid = 0x80000101 + P;
			Pack.Name = FString::Printf(TEXT("Pack %d"), P + 1);
			Pack.Slots = 24;
			Pack.Icon = Item(Pack.Guid);
			for (int32 I = 0; I < 3 + P * 4; ++I)
			{
				Pack.Items.Add(Item(0x80002000 + P * 100 + I, I == 0 ? 250 : 0));
			}
		}
		S.Worn.SetNum(PersonalUIBackpack::Places().Num());
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("Chest"))] = Item(0x80003001);
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("LeftRing"))] = Item(0x80003002);
		S.Worn[PersonalUIBackpack::FindPlace(TEXT("Weapon"))] = Item(0x80003003);
		S.Capacity = 10000;
		S.Burden = 8000;
		S.ModelHash = 1;
		S.SigilsUnlocked = 7;
		S.PackPlaces = 5;
		return S;
	}

	FPersonalUIBackpackArt FlatArt()
	{
		static const FSlateColorBrush IconBrush(FLinearColor(FColor(0x8a, 0x5a, 0x2a)));
		FPersonalUIBackpackArt Art;
		Art.Item = [](const FPersonalUIBackpackItem&) { FPersonalUIBackpackIcons I; I.Icon = &IconBrush; return I; };
		Art.MainPack = [](bool) { FPersonalUIBackpackIcons I; I.Icon = &IconBrush; return I; };
		return Art;
	}

	/** The windows' file, the inventory and the menus of the test, never the developer's; the step from the option. */
	struct FCostFixture
	{
		FPersonalUIBackpackEnv None;
		explicit FCostFixture(const TCHAR* Name)
		{
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIFrameCost");
			IFileManager::Get().Delete(*(Dir / Name), false, true, true);
			FPersonalUIStyle::SetDataDirForTests(FString());
			PersonalUIScale::SetTestStep(0);
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::SetSavePathForTests(Dir / (FString(Name) + TEXT(".windows.json")));
			PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
			PersonalUIWindows::Forget(PersonalUIMenu::ConfigPageId);
			PersonalUIBackpack::SetSavePathForTests(Dir / Name);
			PersonalUIBackpack::SetEnvForTests(&None);
			PersonalUITargetBar::Reset();
			PersonalUISplitWindow::Reset();
			PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
		}
		~FCostFixture()
		{
			PersonalUITargetBar::Reset();
			PersonalUISplitWindow::Reset();
			PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
			PersonalUIBackpack::SetEnvForTests(nullptr);
			PersonalUIMenu::CloseAll(TEXT("test"));
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIBackpack::SetSnapshotForTests(nullptr);
			PersonalUIBackpack::SetArtForTests(nullptr);
			PersonalUIBackpack::SetSavePathForTests(FString());
			PersonalUIScale::ResetForTests();
		}
	};

	/** Paints still frames, then the pointer over the window twice (the first time makes each look's names); logs and returns the counts. */
	struct FCostResult
	{
		FCostCounts Still;
		FCostCounts Moving;
		int32 MovingFrames = 0;
	};

	FCostResult Run(FAutomationTestBase& Test, FCostScene& Scene, const FIntRect& WindowRect, const TCHAR* What)
	{
		FCostResult R;
		for (int32 N = 0; N < 3; ++N)
		{
			Scene.Paint();
		}
		const FCostCounts Before = FCostCounts::Now();
		double Start = FPlatformTime::Seconds();
		for (int32 N = 0; N < Frames; ++N)
		{
			Scene.Paint();
		}
		const double StillMs = (FPlatformTime::Seconds() - Start) * 1000.0 / Frames;
		R.Still = FCostCounts::Now() - Before;
		Scene.Sweep(WindowRect);
		const FCostCounts BeforeMoving = FCostCounts::Now();
		Start = FPlatformTime::Seconds();
		R.MovingFrames = Scene.Sweep(WindowRect);
		const double MovingMs = (FPlatformTime::Seconds() - Start) * 1000.0 / FMath::Max(1, R.MovingFrames);
		R.Moving = FCostCounts::Now() - BeforeMoving;
		Test.AddInfo(FString::Printf(TEXT("%s, step %d: still %.3f ms a frame (%d frames: %d option reads, %d names made, %d style lookups); pointer moving %.3f ms a frame (%d frames: %d option reads, %d names made, %d style lookups)"),
			What, PersonalUIScale::Step(), StillMs, Frames, R.Still.OptionReads, R.Still.NamesMade, R.Still.Lookups, MovingMs, R.MovingFrames, R.Moving.OptionReads, R.Moving.NamesMade, R.Moving.Lookups));
		return R;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFrameCostBackpackTest, "ACE.Personal.UI.FrameCost.Backpack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFrameCostBackpackTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFrameCostTests;
	FCostFixture Fixture(TEXT("Backpack.json"));
	const FPersonalUIBackpackSnapshot S = MakeInventory();
	const FPersonalUIBackpackArt Art = FlatArt();
	PersonalUIBackpack::SetSnapshotForTests(&S);
	PersonalUIBackpack::SetArtForTests(&Art);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	D.SetScreen(Screen, PersonalUIScale::Step());
	FCostScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
	const FString Id = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
	D.MoveTo(Id, FIntPoint(100, 50));
	Scene.Paint();
	const TArray<TSharedRef<SPersonalUIBackpackPage>> Pages = PersonalUIBackpack::Pages();
	if (!TestTrue(TEXT("a Backpack page"), Pages.Num() == 1))
	{
		return false;
	}
	const TSharedRef<SPersonalUIBackpackPage> Page = Pages[0];
	// Every pack open, as many slots as the page can show.
	for (const FPersonalUIBackpackPack& Pack : S.Packs)
	{
		if (!Pack.bMain)
		{
			PersonalUIBackpack::SetPackOpen(Pack.Guid, true);
		}
	}
	Scene.Paint();
	TestEqual(TEXT("six blocks open"), Page->GetBlocks().Num(), 6);
	const SPersonalUIBackpackPage::FStats Built = Page->GetStats();
	const FCostResult R = Run(*this, Scene, D.Rect(Id), TEXT("Backpack page"));
	const SPersonalUIBackpackPage::FStats After = Page->GetStats();
	TestTrue(TEXT("nothing changes: the option read at most once a frame"), R.Still.OptionReads <= Frames);
	TestTrue(TEXT("the pointer moving: the option read at most once a frame"), R.Moving.OptionReads <= R.MovingFrames);
	TestEqual(TEXT("nothing changes: no piece name made"), R.Still.NamesMade, 0);
	TestEqual(TEXT("the pointer moving: no piece name made once each look was drawn"), R.Moving.NamesMade, 0);
	TestTrue(TEXT("nothing built again: slots, blocks, worn items, column, burden, layouts"), After.Slots == Built.Slots && After.Blocks == Built.Blocks
		&& After.Worn == Built.Worn && After.Column == Built.Column && After.Burden == Built.Burden && After.Layouts == Built.Layouts);
	TestEqual(TEXT("the model: no update"), After.Model, Built.Model);
	// 2026-12-03: a piece's look in one lookup; the page with this inventory asks 260 times a frame.
	TestTrue(TEXT("nothing changes: at most 260 style lookups a frame"), R.Still.Lookups <= 260 * Frames);
	TestTrue(TEXT("the pointer moving: at most 260 style lookups a frame"), R.Moving.Lookups <= 260 * R.MovingFrames);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIFrameCostConfigTest, "ACE.Personal.UI.FrameCost.Config",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIFrameCostConfigTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIFrameCostTests;
	FCostFixture Fixture(TEXT("Config.json"));
	FPersonalNewInterface::SetActive(true);
	ON_SCOPE_EXIT { FPersonalNewInterface::SetActive(false); };
	PersonalUISettingsConfig::FEnv Env;
	Env.EngineValue = [](const FString&) { return 0.f; };
	Env.EngineText = [](const FString&) { return FString(); };
	PersonalUISettingsConfig::SetEnvForTests(&Env);
	ON_SCOPE_EXIT { PersonalUISettingsConfig::SetEnvForTests(nullptr); };
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FIntPoint Screen(1600, 1000);
	D.SetScreen(Screen, PersonalUIScale::Step());
	FCostScene Scene(SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()], Screen);
	const int32 Settings = PersonalUIMenu::FindSection(TEXT("Settings"));
	const FString Id = PersonalUIMenu::OpenNew(Settings, PersonalUIMenu::FindPage(Settings, TEXT("Config")), FString(), TEXT("test"));
	D.MoveTo(Id, FIntPoint(100, 50));
	Scene.Paint();
	TSharedPtr<SPersonalUISettingsPage> Page;
	for (const TSharedRef<SPersonalUISettingsPage>& Each : PersonalUISettings::Pages())
	{
		Page = Each;
	}
	if (!TestTrue(TEXT("a Config page"), Page.IsValid() && Page->GetScrollBox().IsValid()))
	{
		return false;
	}
	Scene.Paint();
	const int32 Builds = Page->GetBuildCount();
	const int32 Draft = Page->GetDraftControlUpdates();
	const int32 Interface = Page->GetInterfaceControlUpdates();
	const FCostResult R = Run(*this, Scene, D.Rect(Id), TEXT("Config page"));
	TestTrue(TEXT("nothing changes: the option read at most once a frame"), R.Still.OptionReads <= Frames);
	TestTrue(TEXT("the pointer moving: the option read at most once a frame"), R.Moving.OptionReads <= R.MovingFrames);
	TestEqual(TEXT("nothing changes: no piece name made"), R.Still.NamesMade, 0);
	TestEqual(TEXT("the pointer moving: no piece name made once each look was drawn"), R.Moving.NamesMade, 0);
	TestEqual(TEXT("the page not built again"), Page->GetBuildCount(), Builds);
	TestEqual(TEXT("the draft's controls not set again"), Page->GetDraftControlUpdates(), Draft);
	TestEqual(TEXT("the interface options' controls not set again"), Page->GetInterfaceControlUpdates(), Interface);
	// 2026-12-03: a piece's look in one lookup; the page asks 124 times a frame.
	TestTrue(TEXT("nothing changes: at most 124 style lookups a frame"), R.Still.Lookups <= 124 * Frames);
	TestTrue(TEXT("the pointer moving: at most 124 style lookups a frame"), R.Moving.Lookups <= 124 * R.MovingFrames);
	return true;
}
#endif
