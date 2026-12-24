#if WITH_DEV_AUTOMATION_TESTS
// New interface, Global Inventory (2026-12-09): the window (sizes, columns, the tabs, Remove and its question, the gem's switch),
// the Cantrips and Luminance pages on made-up data, and the pictures with the alignment scan.
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Misc/AutomationTest.h"
#include "Async/TaskGraphInterfaces.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUICharacterSummary.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "Personal/UI/PersonalUIHoverCardWidget.h"
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Personal/UI/PersonalUIGlobalInventoryRules.h"
#include "Personal/UI/PersonalUIGlobalInventoryWindow.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Tests/Personal/PersonalUITestSteps.h"

namespace PersonalUIGlobalInventoryWindowTests
{
	using namespace PersonalUIItemDb;
	namespace GI = PersonalUIGlobalInventory;
	namespace Win = PersonalUIGlobalInventoryWindow;

	FItem Item(int32 Guid, const TCHAR* Name, int32 Class, std::initializer_list<TPair<uint32, int32>> Ints, std::initializer_list<TPair<int32, const TCHAR*>> Spells = {},
		EPlace Place = EPlace::Pack, int64 Slots = 0)
	{
		FItem It;
		It.Guid = Guid;
		It.Name = Name;
		It.Class = Class;
		It.Icon = 0x06001000 + Guid % 50;
		It.Place = Place;
		It.WornSlot = Place == EPlace::Worn ? Slots : 0;
		It.ValidSlots = Slots;
		It.Seen = 1765000000;
		TSharedRef<FDetails> D = MakeShared<FDetails>();
		for (const TPair<uint32, int32>& P : Ints) D->Ints.Add(P.Key, P.Value);
		for (const TPair<int32, const TCHAR*>& S : Spells) { D->Spells.Add(S.Key); D->SpellNames.Add(S.Value); }
		It.Details = D;
		It.Appraised = 1765000000;
		It.bWantsDetails = true;
		return It;
	}

	FItem Stub(int32 Guid, const TCHAR* Name, int32 Class, int64 Slots)
	{
		FItem It;
		It.Guid = Guid;
		It.Name = Name;
		It.Class = Class;
		It.Icon = 0x06001000 + Guid % 50;
		It.ValidSlots = Slots;
		It.bWantsDetails = true;
		return It;
	}

	/** The store in a folder of its own: +Gvbz logged in, Run Mule A and Run Mule B saved, as the mock-ups' rows. */
	struct FScope
	{
		FString Folder;
		FString WindowsPath;
		bool bWasActive = false;
		explicit FScope(int32 Step = 100)
		{
			Folder = FPaths::ProjectSavedDir() / TEXT("Automation/GlobalInventory") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
			Store::SetRootForTests(Folder);
			SetUnixNowForTests(1765000000);
			ResetForTests();
			GI::ResetForTests(true);
			PersonalUIFeatures::ResetForTests(true);
			PersonalUIWindows::CloseAll();
			WindowsPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIGlobalInventory.windows.json");
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIWindows::SetSavePathForTests(WindowsPath);
			bWasActive = FPersonalNewInterface::IsActive();
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(Step);
			PersonalUIWindows::Desk().SetScreen(FIntPoint(PersonalUISizes::CssPx(1400.f, Step), PersonalUISizes::CssPx(900.f, Step)), Step);
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			SetSessionForTests(TEXT("ace-test"), TEXT("+Gvbz"));
			FCharacter* Me = CurrentForTests();
			Me->Items = {
				Item(0x101, TEXT("Celdon Breastplate"), 2, {{265, 14}, {374, 2}, {375, 1}}, {{6107, TEXT("Legendary Strength")}, {4696, TEXT("Epic Invulnerability")}}, EPlace::Worn, 0x200),
				Item(0x102, TEXT("Jeweled Wand"), 31, {{158, 2}, {159, 34}, {105, 8}, {179, 4096}}, {{6075, TEXT("Legendary War Magic Prowess")}}),
				Item(0x103, TEXT("Diamond"), 11, {}),
			};
			FCharacter A;
			A.Server = TEXT("ace-test");
			A.Name = TEXT("Run Mule A");
			A.Updated = 1765000000 - 3 * 3600;
			A.Items = {
				Item(0x201, TEXT("Gold Celdon Girth"), 2, {{265, 14}, {374, 1}}, {{6104, TEXT("Legendary Endurance")}, {2573, TEXT("Major Endurance")}}, EPlace::Pack, 0x400),
				Item(0x202, TEXT("Diforsa Helm"), 2, {{265, 14}, {375, 2}}, {{6055, TEXT("Legendary Invulnerability")}}, EPlace::Pack, 0x01),
				Item(0x203, TEXT("Fire Staff"), 31, {{158, 2}, {159, 34}, {105, 9}}, {{4715, TEXT("Epic War Magic Prowess")}}),
			};
			Store::Save(A);
			FCharacter B;
			B.Server = TEXT("ace-test");
			B.Name = TEXT("Run Mule B");
			B.bImported = true;
			B.Items = {
				Item(0x301, TEXT("Lorica Breastplate"), 2, {{265, 14}, {374, 1}, {375, 1}}, {{6106, TEXT("Legendary Coordination")}}, EPlace::Pack, 0x200),
				Stub(0x302, TEXT("Scalemail Hauberk"), 2, 0x600),
				Item(0x303, TEXT("Baton"), 31, {{105, 6}}),
			};
			Store::Save(B);
			Store::WaitForSaves();
		}
		~FScope()
		{
			Win::ResetForTests();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
			FPersonalNewInterface::SetActive(bWasActive);
			PersonalUIFeatures::ResetForTests(false);
			GI::ResetForTests(false);
			Store::WaitForSaves();
			ResetForTests();
			SetUnixNowForTests({});
			Store::SetRootForTests(FString());
			IFileManager::Get().DeleteDirectory(*Folder, false, true);
		}
		/** Looks at the store, then waits for the other characters' reads (on a worker, back on the game thread). */
		void Load()
		{
			GI::Update();
			for (int32 I = 0; I < 200 && GI::CharacterLines().Num() < 3; ++I)
			{
				FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
				FPlatformProcess::Sleep(0.01f);
				GI::Update();
			}
			for (int32 I = 0; I < 100; ++I)
			{
				FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
				bool bAll = true;
				for (const GI::FCharacterLine& L : GI::CharacterLines()) bAll &= !L.Updated.IsEmpty();
				if (bAll) break;
				FPlatformProcess::Sleep(0.01f);
			}
			GI::Update();
		}
	};

	/**
	 * Cantrips fix (2026-12-09): Gvbz's five Reinforced Shou-jen pieces (class ids 46641 to 46645, set 89) with their spell lists as
	 * ace-test's world database gives them, their object ids on ace-test, and the spells active on Gvbz from them (his enchantments,
	 * cast by the pieces: their own, and set 89's at five pieces cast by the Jacket and the Mask). Gvbz's specialized skills.
	 */
	PersonalUICharacterSummary::FCantripsInput ShouJenInput()
	{
		using namespace PersonalUICharacterSummary;
		static const TMap<int32, FString> Names = {
			{4020, TEXT("Epic Deception Prowess")}, {4297, TEXT("Incantation of Coordination Self")}, {4299, TEXT("Incantation of Endurance Self")},
			{4319, TEXT("Incantation of Quickness Self")}, {4325, TEXT("Incantation of Strength Self")}, {4329, TEXT("Incantation of Willpower Self")},
			{4391, TEXT("Incantation of Acid Bane")}, {4393, TEXT("Incantation of Blade Bane")}, {4397, TEXT("Incantation of Bludgeon Bane")},
			{4401, TEXT("Incantation of Flame Bane")}, {4403, TEXT("Incantation of Frost Bane")}, {4407, TEXT("Incantation of Impenetrability")},
			{4409, TEXT("Incantation of Lightning Bane")}, {4412, TEXT("Incantation of Piercing Bane")}, {4522, TEXT("Incantation of Missile Weapon Mastery Self")},
			{4542, TEXT("Incantation of Deception Mastery Self")}, {4558, TEXT("Incantation of Impregnability Self")}, {4572, TEXT("Incantation of Jumping Mastery Self")},
			{4616, TEXT("Incantation of Sprint Self")}, {4687, TEXT("Epic Missile Weapon Aptitude")}, {4695, TEXT("Epic Impregnability")},
			{4699, TEXT("Epic Jumping Prowess")}, {4710, TEXT("Epic Sprint")}};
		const auto Piece = [](const TCHAR* Name, std::initializer_list<int32> Spells)
		{
			FWorn W;
			W.Name = Name;
			W.Spells = Spells;
			for (const int32 S : W.Spells) W.SpellNames.Add(Names.FindRef(S));
			W.Ints.Add(265, 89);
			return W;
		};
		FCantripsInput In;
		In.SpellName = [](int32 Id) { const FString* N = Names.Find(Id); return N ? *N : FString::Printf(TEXT("Spell %d"), Id); };
		In.Training = [](int32 Skill) { return Skill == 6 || Skill == 7 || Skill == 15 || Skill == 20 || Skill == 22 || Skill == 24 || Skill == 47 || Skill == 51 || Skill == 52 ? 3 : 1; };
		In.Worn = {
			{int32(0x80002FC9u), Piece(TEXT("Reinforced Shou-jen Jika-Tabi"), {4319, 4391, 4393, 4397, 4401, 4403, 4407, 4409, 4412, 4616, 4710})},
			{int32(0x80002FD6u), Piece(TEXT("Reinforced Shou-jen Shozoku Trousers"), {4299, 4391, 4393, 4397, 4401, 4403, 4407, 4409, 4412, 4572, 4699})},
			{int32(0x80003071u), Piece(TEXT("Reinforced Shou-jen Shozoku Gauntlets"), {4325, 4391, 4393, 4397, 4401, 4403, 4407, 4409, 4412, 4522, 4687})},
			{int32(0x80003074u), Piece(TEXT("Reinforced Shou-jen Shozoku Jacket"), {4297, 4391, 4393, 4397, 4401, 4403, 4407, 4409, 4412, 4558, 4695})},
			{int32(0x80003077u), Piece(TEXT("Reinforced Shou-jen Shozoku Mask"), {4020, 4329, 4391, 4393, 4397, 4401, 4403, 4407, 4409, 4412, 4542})}};
		// Set 89 at five pieces: Epic Coordination 3963, Epic Quickness 4019, Epic Dirty Fighting 5893, Epic Sneak Attack 5897.
		In.Active = {3963, 4019, 4020, 4297, 4299, 4319, 4325, 4329, 4522, 4542, 4558, 4572, 4616, 4687, 4695, 4699, 4710, 5893, 5897};
		return In;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventoryWindowTest, "ACE.Personal.UI.GlobalInventory.Window",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventoryWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIGlobalInventoryWindowTests;
	FScope Scope;
	Scope.Load();
	// The rows of three characters; worn items only with Worn ticked.
	TestEqual(TEXT("three characters"), GI::CharacterLines().Num(), 3);
	TestEqual(TEXT("nine rows, the worn one not shown"), GI::Result().Shown.Num(), 8);
	TestEqual(TEXT("the count"), GI::CountText(), FString(TEXT("8 of 9 items")));
	GI::FFilter F;
	F.bWorn = true;
	GI::SetFilter(F, TEXT("test"));
	TestEqual(TEXT("with Worn: all"), GI::CountText(), FString(TEXT("9 items on 3 characters")));
	TestEqual(TEXT("the first sort: this character first"), GI::Result().Rows[GI::Result().Shown[0]].Character, FString(TEXT("+Gvbz")));
	// Armor and Adept.
	F.Category = PersonalUIGlobalInventoryRules::CategoryIndex('A');
	F.Subs.Add(TEXT("st:Adept"));
	GI::SetFilter(F, TEXT("test"));
	TestEqual(TEXT("Armor and Adept: four pieces"), GI::Result().Matches, 4);
	const int32 Searches = GI::NumSearches();
	GI::Update();
	GI::Update();
	TestEqual(TEXT("nothing searched again without a change"), GI::NumSearches(), Searches);
	// Characters.
	TArray<GI::FCharacterLine> Lines = GI::CharacterLines();
	TestTrue(TEXT("Characters: the lines"), Lines.Num() == 3 && Lines[0].Name == TEXT("+Gvbz") && Lines[0].Updated == TEXT("Now") && Lines[1].Updated == TEXT("3 h ago") && Lines[2].Updated == TEXT("Imported"));
	TestFalse(TEXT("the character logged in cannot be removed"), GI::CanRemove(TEXT("+Gvbz")));
	TestTrue(TEXT("another can"), GI::CanRemove(TEXT("Run Mule B")));
	GI::SetQuestionAnswerForTests(false);
	GI::AskRemove(TEXT("Run Mule B"));
	TestEqual(TEXT("the question"), GI::LastQuestionForTests(), FString(TEXT("Remove Run Mule B's Saved Items?")));
	TestTrue(TEXT("Cancel: still there"), Store::Exists(TEXT("ace-test"), TEXT("Run Mule B")));
	GI::SetQuestionAnswerForTests(true);
	GI::AskRemove(TEXT("Run Mule B"));
	TestFalse(TEXT("Remove: gone"), Store::Exists(TEXT("ace-test"), TEXT("Run Mule B")));
	TestEqual(TEXT("two lines left"), GI::CharacterLines().Num(), 2);

	// The window: 1280 by 768 at first, 1120 by 500 at the smallest, the screen at the largest.
	Win::Open(TEXT("test"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	TestTrue(TEXT("open"), Win::IsOpen());
	TestEqual(TEXT("its size at first"), D.Rect(Win::WindowId).Size(), FIntPoint(1280, 768));
	FPersonalUIWindowSaved Small;
	Small.bHasSize = true;
	Small.InsideCss = FVector2D(200.0, 100.0);
	D.SetSaved(Win::WindowId, &Small);
	// Long check fixes: the smallest width is set by the longest row of check boxes (16 css px from the frame at both sides).
	const int32 FramePx = PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, 100);
	const int32 Smallest = FMath::Max(1120, SPersonalUIGlobalInventoryWindow::MinInsideWidthPx(100) + 2 * FramePx);
	TestTrue(FString::Printf(TEXT("the smallest width from the longest row: %d (was 1120)"), Smallest), Smallest > 1120);
	TestEqual(TEXT("never under the longest row's width by 500"), D.Rect(Win::WindowId).Size(), FIntPoint(Smallest, 500));
	FPersonalUIWindowSaved Big;
	Big.bHasSize = true;
	Big.InsideCss = FVector2D(5000.0, 5000.0);
	D.SetSaved(Win::WindowId, &Big);
	TestEqual(TEXT("never over the screen"), D.Rect(Win::WindowId).Size(), D.GetScreen());
	// At most 1720 wide at 100% (times Interface Scale) on a wide screen; a saved wider size is cut to it when the window opens.
	{
		const FIntPoint Before = D.GetScreen();
		for (const int32 Step : {100, 80, 120})
		{
			Win::Close(TEXT("test"));
			PersonalUIScale::SetTestStep(Step);
			D.SetScreen(FIntPoint(3440, 1440), Step);
			D.SetSaved(Win::WindowId, &Big);
			Win::Open(TEXT("test"));
			const int32 Widest = PersonalUISizes::CssPx(1720.f - 2.f * FramePx, Step) + 2 * PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step);
			TestEqual(FString::Printf(TEXT("%d%%: a saved 5000 wide opens at the widest, %d, as tall as the screen"), Step, Widest), D.Rect(Win::WindowId).Size(),
				FIntPoint(Widest, 1440));
			TestEqual(FString::Printf(TEXT("%d%%: the widest is 1720 times the scale"), Step), Widest, FMath::RoundToInt(1720.f * Step / 100.f));
		}
		Win::Close(TEXT("test"));
		PersonalUIScale::SetTestStep(100);
		D.SetScreen(FIntPoint(1600, 900), 100);
		D.SetSaved(Win::WindowId, &Big);
		Win::Open(TEXT("test"));
		TestEqual(TEXT("a screen narrower than 1720: never wider than the screen"), D.Rect(Win::WindowId).Size(), FIntPoint(1600, 900));
		D.SetScreen(Before, 100);
		D.SetSaved(Win::WindowId, &Big);
	}
	// The columns at the smallest width: Details takes what is left (110 css px); narrower, the others shrink in proportion.
	const TSharedPtr<SPersonalUIGlobalInventoryWindow> C = Win::Content();
	if (TestTrue(TEXT("the content"), C.IsValid()))
	{
		const TArray<FIntPoint> Narrow = C->GetItems()->ColumnsPx(1112 - 32 - 2);
		TestTrue(TEXT("smallest: the fixed columns as drawn, Details the rest"), Narrow.Num() == 6 && Narrow[0].Y == 150 && Narrow[4].Y == 100 && Narrow[5].Y == 1078 - 40 - 720);
		// Long check fixes (item 21): the item icons' column (40 css px) first, as built; then Character 150, Item Name 230, Type 130,
		// Effect 110, Info 100 at every step; Details the rest, growing with the window.
		for (const int32 Step : PersonalUITestSteps::Steps())
		{
			PersonalUIScale::SetTestStep(Step);
			C->GetItems()->SetStepForTests(Step);
			auto Px = [Step](float Css) { return PersonalUISizes::CssPx(Css, Step); };
			const int32 RowsW = Px(1236.f);
			const TArray<FIntPoint> At = C->GetItems()->ColumnsPx(RowsW);
			const int32 Want[] = {Px(150.f), Px(230.f), Px(130.f), Px(110.f), Px(100.f)};
			bool bWidths = At.Num() == 6 && At[0].X == Px(40.f);
			for (int32 I = 0; I < 5 && bWidths; ++I)
			{
				bWidths = At[I].Y == Want[I] && At[I + 1].X == At[I].X + At[I].Y;
			}
			TestTrue(FString::Printf(TEXT("%d%%: the icon column (%d px), then Character to Info at 150, 230, 130, 110, 100 css px"), Step, At.Num() ? At[0].X : -1), bWidths);
			TestTrue(FString::Printf(TEXT("%d%%: Details the rest (%d px of %d)"), Step, At.Num() == 6 ? At[5].Y : -1, RowsW), At.Num() == 6 && At[5].X + At[5].Y == RowsW);
			const TArray<FIntPoint> Wider = C->GetItems()->ColumnsPx(RowsW + Px(200.f));
			TestTrue(FString::Printf(TEXT("%d%%: Details grows with the window, the others stay"), Step), Wider.Num() == 6 && Wider[5].Y == At[5].Y + Px(200.f) && Wider[4].Y == At[4].Y);
		}
		PersonalUIScale::SetTestStep(100);
		C->GetItems()->SetStepForTests(100);
		// Long check fixes: Doubles and Worn follow Others with the row's own gap (16 css px), their text orange; each check box
		// takes a click on its box as on its text (its row is hit-testable whatever the window's visibility for it).
		{
			// The places are worked out where the window is arranged.
			FArrangedChildren Arranged(EVisibility::Visible);
			C->ArrangeChildren(FGeometry::MakeRoot(FVector2D(PersonalUIScale::Units(1272), PersonalUIScale::Units(760)), FSlateLayoutTransform(PersonalUIScale::Factor())), Arranged);
		}
		const FIntRect Others = C->GetPlaced().FindRef(TEXT("check Others")), Doubles = C->GetPlaced().FindRef(TEXT("check Doubles")), Worn = C->GetPlaced().FindRef(TEXT("check Worn"));
		TestTrue(FString::Printf(TEXT("Doubles %d px after Others, Worn %d after Doubles (16)"), Doubles.Min.X - Others.Max.X, Worn.Min.X - Doubles.Max.X),
			Doubles.Min.X - Others.Max.X == 16 && Worn.Min.X - Doubles.Max.X == 16);
		const FLinearColor Orange = FLinearColor::FromSRGBColor(FColor(240, 160, 70));
		for (const TCHAR* Name : {TEXT("Doubles"), TEXT("Worn")})
		{
			const TSharedPtr<SPersonalUICheck> Check = C->GetCheck(Name);
			if (Check)
			{
				// The label's color attribute is read in the prepass.
				Check->SlatePrepass(1.f);
			}
			const FLinearColor Got = Check && Check->GetLabel() ? Check->GetLabel()->GetColorAndOpacity().GetSpecifiedColor() : FLinearColor::Black;
			TestTrue(FString::Printf(TEXT("%s: its text orange (240, 160, 70; got %s)"), Name, *Got.ToFColorSRGB().ToString()), Got.ToFColorSRGB() == FColor(240, 160, 70));
		}
		const TSharedPtr<SPersonalUICheck> Armor = C->GetCheck(TEXT("Armor"));
		TestTrue(TEXT("a category's check box is hit-testable on its box (Visible, and its row too)"), Armor && Armor->GetVisibility() == EVisibility::Visible
			&& Armor->GetChildren()->Num() > 0 && Armor->GetChildren()->GetChildAt(0)->GetVisibility() == EVisibility::Visible);
		const TArray<FIntPoint> Tight = C->GetItems()->ColumnsPx(800);
		TestTrue(TEXT("narrower: Details keeps 100, the others shrink"), Tight[5].Y >= 100 && Tight[0].Y < 150 && FMath::Abs(Tight[1].Y * 150 - Tight[0].Y * 230) < 230);
		// A tab change builds nothing.
		const int32 Builds = C->Builds();
		Win::ShowTab(GI::ETab::Characters, TEXT("test"));
		Win::ShowTab(GI::ETab::Settings, TEXT("test"));
		Win::ShowTab(GI::ETab::Inventory, TEXT("test"));
		TestEqual(TEXT("tabs build nothing"), C->Builds(), Builds);
		TestEqual(TEXT("the last tab kept"), GI::LastTab(), GI::ETab::Inventory);
	}
	// Enable Global Inventory off: closed, the gem not available, nothing opens.
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::GlobalInventory, false, TEXT("test"));
	TestFalse(TEXT("off: closed"), Win::IsOpen());
	TestFalse(TEXT("off: the gem not available"), PersonalUIFeatures::IsGlobalInventoryAvailable());
	Win::Toggle(TEXT("key"));
	TestFalse(TEXT("off: the key does nothing"), Win::IsOpen());
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::GlobalInventory, true, TEXT("test"));
	Win::Toggle(TEXT("key"));
	TestTrue(TEXT("on: the key opens it"), Win::IsOpen());
	Win::Toggle(TEXT("gem"));
	TestFalse(TEXT("and closes it"), Win::IsOpen());
	// The row click: this character's item selected in the world and its description in chat; another's only in chat.
	GI::SetFilter(GI::FFilter(), TEXT("test"));
	GI::Update();
	const int32 Chat0 = GI::ChatForTests().Num();
	GI::ClickRow(0);
	TestTrue(TEXT("this character's row: selected in the world"), GI::SelectedInWorldForTests() != 0 && GI::ChatForTests().Num() == Chat0 + 1);
	const GI::FResult& R = GI::Result();
	for (int32 I = 0; I < R.Shown.Num(); ++I)
	{
		if (R.Rows[R.Shown[I]].Character == TEXT("Run Mule A"))
		{
			GI::ClickRow(I);
			TestTrue(TEXT("another character's: (Last on Run Mule A)"), GI::ChatForTests().Last().EndsWith(TEXT("(Last on Run Mule A)")));
			break;
		}
	}
	return true;
}

namespace PersonalUIGlobalInventoryWindowTests
{
	/** The shown index of a character's row of an item; INDEX_NONE: not shown. */
	int32 ShownRow(const TCHAR* Character, int32 Guid)
	{
		const GI::FResult& R = GI::Result();
		for (int32 I = 0; I < R.Shown.Num(); ++I)
		{
			const GI::FRow& Row = R.Rows[R.Shown[I]];
			if (Row.Guid == Guid && Row.Character == Character)
			{
				return I;
			}
		}
		return INDEX_NONE;
	}
}

// (gvbz, 2026-12-15) a row of the table shows the item's hover card, from the item database's record, for every character's
// items: after the rest on the row, in place of the cut cells' tooltips while Hover Descriptions is on; another character's item is
// never appraised (none is for a record); one without details shows the short card; a press or leaving the row closes it; held with
// Shift it stays when the pointer leaves, and closes when its row is no longer shown. With the option off the table shows no cards.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventoryRowCardsTest, "ACE.Personal.UI.GlobalInventory.RowCards",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventoryRowCardsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIGlobalInventoryWindowTests;
	namespace HC = PersonalUIHoverCard;
	FScope Scope;
	Scope.Load();
	GI::FFilter F;
	F.bWorn = true;
	GI::SetFilter(F, TEXT("test"));
	HC::ResetForTests();
	HC::SetNewInterfaceForTests(true);
	const bool bWasOn = HC::IsOn();
	HC::SetOn(true, TEXT("test"));
	ON_SCOPE_EXIT { HC::SetShift(true, false); HC::SetOn(bWasOn, TEXT("test")); HC::SetNewInterfaceForTests({}); HC::ResetForTests(); };
	Win::Open(TEXT("test"));
	const TSharedPtr<SPersonalUIGlobalInventoryWindow> C = Win::Content();
	const TSharedPtr<SPersonalUIGlobalInventoryTable> T = C ? C->GetItems() : nullptr;
	if (!TestTrue(TEXT("the item table"), T.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("Hover Descriptions on: the rows show cards"), T->ShowsCards());
	const int32 Staff = ShownRow(TEXT("Run Mule A"), 0x203), Hauberk = ShownRow(TEXT("Run Mule B"), 0x302), Wand = ShownRow(TEXT("+Gvbz"), 0x102);
	if (!TestTrue(TEXT("the rows of another character, a stub and this character"), Staff != INDEX_NONE && Hauberk != INDEX_NONE && Wand != INDEX_NONE))
	{
		return false;
	}
	PersonalUIItemDb::FItem Record;
	bool bLive = true;
	TestTrue(TEXT("another character's row: its record, not the client's"), GI::RecordOf(Staff, Record, bLive) && Record.Guid == 0x203 && !bLive && Record.HasDetails());
	TestTrue(TEXT("this character's row: its record, the client's item"), GI::RecordOf(Wand, Record, bLive) && Record.Guid == 0x102 && bLive);
	const int32 Requests = HC::NumRequests();
	// Another character's item: the card from its record, no appraisal.
	TestTrue(TEXT("the card opens on another character's row"), T->ShowCardFor(Staff));
	TSharedPtr<SPersonalUIHoverCard> Card = HC::CardOn(T->GetAnchor());
	TestTrue(TEXT("its card: the item's name, the full card"), Card && Card->ItemGuid == 0x203 && Card->GetCard().Name == TEXT("Fire Staff") && !Card->GetCard().bSimple);
	TestTrue(TEXT("a record's card"), HC::IsRecordCard());
	// An item without details: the short card.
	TestTrue(TEXT("the card opens on a stub's row"), T->ShowCardFor(Hauberk));
	Card = HC::CardOn(T->GetAnchor());
	TestTrue(TEXT("no details: the short card"), Card && Card->ItemGuid == 0x302 && Card->GetCard().bSimple);
	// This character's item (the client does not know it here): its record's card.
	TestTrue(TEXT("the card opens on this character's row"), T->ShowCardFor(Wand));
	TestEqual(TEXT("nothing appraised"), HC::NumRequests(), Requests);
	// The rest: half a second on a row; leaving it closes the card; a press too.
	T->RestForTests(INDEX_NONE, false, 10.0);
	TestFalse(TEXT("off the rows: the card closed"), HC::CardOn(T->GetAnchor()).IsValid());
	T->RestForTests(Staff, false, 10.0);
	T->RestForTests(Staff, false, 10.3);
	TestFalse(TEXT("0.3 s on a row: no card yet"), HC::CardOn(T->GetAnchor()).IsValid());
	T->RestForTests(Staff, false, 10.6);
	TestTrue(TEXT("0.6 s: the row's card"), HC::CardOn(T->GetAnchor()) && HC::CardOn(T->GetAnchor())->ItemGuid == 0x203);
	T->RestForTests(Hauberk, false, 10.7);
	TestFalse(TEXT("another row: the card closes"), HC::CardOn(T->GetAnchor()).IsValid());
	T->RestForTests(Hauberk, false, 11.3);
	TestTrue(TEXT("its card after the rest"), HC::CardOn(T->GetAnchor()) && HC::CardOn(T->GetAnchor())->ItemGuid == 0x302);
	T->RestForTests(Hauberk, true, 11.4);
	TestFalse(TEXT("a press closes it"), HC::CardOn(T->GetAnchor()).IsValid());
	// Holding Shift: the card stays when the pointer leaves the row; it closes when its row goes.
	T->RestForTests(INDEX_NONE, false, 12.0);
	T->RestForTests(Staff, false, 12.0);
	T->RestForTests(Staff, false, 12.6);
	HC::SetShift(true, true);
	TestTrue(TEXT("Shift: held"), HC::IsHeldOn(T->GetAnchor()));
	T->RestForTests(INDEX_NONE, false, 12.7);
	TestTrue(TEXT("held: it stays when the pointer leaves the row"), HC::CardOn(T->GetAnchor()).IsValid());
	TestFalse(TEXT("its row still shown: nothing closes it"), HC::CheckHeld());
	GI::FFilter Other = F;
	Other.Text = TEXT("Lorica");
	GI::SetFilter(Other, TEXT("test"));
	GI::Update();
	TestTrue(TEXT("its row no longer shown: the held card closes"), HC::CheckHeld() && !HC::CardOn(T->GetAnchor()).IsValid());
	HC::SetShift(true, false);
	GI::SetFilter(F, TEXT("test"));
	GI::Update();
	// The option off: no cards (the cut cells' tooltips as before).
	HC::SetOn(false, TEXT("test"));
	TestFalse(TEXT("Hover Descriptions off: no cards"), T->ShowsCards() || T->ShowCardFor(Staff));
	return true;
}

// (gvbz, 2026-12-15) a click on a row of an item this character carries also sets the Backpack's own selection (4.6), so its slot
// shows selected on the Backpack page and in the main pack's window. Before, the click set only the client's selected object (the target
// window followed it); the slots draw the Backpack's selection, which nothing set. A row of another character, or of an item not carried,
// leaves the selection.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventoryRowSelectionTest, "ACE.Personal.UI.GlobalInventory.RowSelection",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventoryRowSelectionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIGlobalInventoryWindowTests;
	FScope Scope;
	Scope.Load();
	GI::FFilter F;
	F.bWorn = true;
	GI::SetFilter(F, TEXT("test"));
	// The Backpack's inventory: the wand in the main pack (the diamond is not carried).
	FPersonalUIBackpackSnapshot S;
	S.bValid = true;
	S.PlayerGuid = 0x50000001;
	FPersonalUIBackpackPack& Main = S.Packs.AddDefaulted_GetRef();
	Main.Guid = S.PlayerGuid;
	Main.bMain = true;
	Main.Slots = 102;
	FPersonalUIBackpackItem Wand;
	Wand.Guid = 0x102;
	Main.Items.Add(Wand);
	PersonalUIBackpack::SetSnapshotForTests(&S);
	ON_SCOPE_EXIT { PersonalUIBackpack::Selection().Clear(); PersonalUIBackpack::SetSnapshotForTests(nullptr); };
	PersonalUIBackpack::Selection().Clear();
	const int32 Mine = ShownRow(TEXT("+Gvbz"), 0x102), Diamond = ShownRow(TEXT("+Gvbz"), 0x103), Theirs = ShownRow(TEXT("Run Mule A"), 0x201);
	if (!TestTrue(TEXT("the rows"), Mine != INDEX_NONE && Diamond != INDEX_NONE && Theirs != INDEX_NONE))
	{
		return false;
	}
	GI::ClickRow(Mine);
	TestEqual(TEXT("this character's carried item: the Backpack's selection is that item alone"), PersonalUIBackpack::Selection().Get(), TArray<int32>({0x102}));
	TestEqual(TEXT("and the world's selection as before"), GI::SelectedInWorldForTests(), 0x102);
	GI::ClickRow(Theirs);
	TestEqual(TEXT("another character's row: the selection stays"), PersonalUIBackpack::Selection().Get(), TArray<int32>({0x102}));
	GI::ClickRow(Diamond);
	TestEqual(TEXT("an item not carried: the selection stays"), PersonalUIBackpack::Selection().Get(), TArray<int32>({0x102}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventoryPagesTest, "ACE.Personal.UI.GlobalInventory.CharacterPages",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventoryPagesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterSummary;
	// Cantrips: Legendary Strength on two items (a double), Adept's Set at 4 pieces, a bonus spell, Heavy Weapons specialized.
	FCantripsInput In;
	In.SpellName = [](int32 Id) { return Id == 2052 ? FString(TEXT("Shield of Light")) : FString::Printf(TEXT("Spell %d"), Id); };
	In.Training = [](int32 Skill) { return Skill == 44 ? 3 : Skill == 21 ? 2 : 1; };
	FWorn A;
	A.Name = TEXT("Celdon Breastplate");
	A.Spells = {6107, 2052};
	A.SpellNames = {TEXT("Legendary Strength"), TEXT("Shield of Light")};
	FWorn B;
	B.Name = TEXT("Amuli Coat");
	B.Spells = {6107, 6072};
	B.SpellNames = {TEXT("Legendary Strength"), TEXT("Legendary Heavy Weapon Aptitude")};
	In.Worn = {{0x10, A}, {0x11, B}};
	In.Active = {6107, 4826, 6072};
	const TArray<FLine> Lines = BuildCantrips(In);
	const auto Find = [&Lines](const TCHAR* Name) { return Lines.FindByPredicate([Name](const FLine& L) { return L.Kind == ELineKind::Row && L.Name == Name; }); };
	const FLine* Str = Find(TEXT("Strength"));
	TestTrue(TEXT("a double: Legendary (2) from the first item"), Str && Str->Level == TEXT("Legendary (2)") && Str->From == TEXT("Celdon Breastplate"));
	const FLine* End = Find(TEXT("Endurance"));
	TestTrue(TEXT("none: - in grey"), End && End->Level == TEXT("-") && End->bNone && End->From.IsEmpty());
	const FLine* Set = Find(TEXT("Adept's Set"));
	TestTrue(TEXT("a set: in pieces"), Set && Set->Level == TEXT("4 pieces"));
	const FLine* Heavy = Find(TEXT("Heavy Weapons"));
	TestTrue(TEXT("a specialized skill"), Heavy && Heavy->Level == TEXT("Legendary") && Heavy->From == TEXT("Amuli Coat"));
	TestTrue(TEXT("a trained skill listed"), Find(TEXT("Healing")) != nullptr);
	TestTrue(TEXT("an untrained skill not listed"), Find(TEXT("Alchemy")) == nullptr);
	const FLine* Bonus = Find(TEXT("Shield of Light"));
	TestTrue(TEXT("a bonus spell under Other Bonuses"), Bonus && Bonus->Level == TEXT("+225 Armor") && Bonus->From == TEXT("Celdon Breastplate"));
	TArray<FString> Heads;
	for (const FLine& L : Lines) if (L.Kind == ELineKind::Heading) Heads.Add(L.Name);
	TestEqual(TEXT("the headings"), FString::Join(Heads, TEXT(", ")), FString(TEXT("Attributes, Armor and Wards, Specialized Skills, Trained Skills, Essence and Vitality, Sets, Other Bonuses")));

	// Luminance: full, partly, 0; Shade of Lady Adja told from Invulnerability above 5.
	TMap<int32, int32> Ints = {{338, 5}, {342, 3}, {334, 10}, {344, 5}, {365, 10}};
	int32 Seer = INDEX_NONE;
	TArray<FLuminanceLine> L = BuildLuminance(Ints, Seer);
	const auto Count = [&L](int32 Heading, const TCHAR* Name)
	{
		int32 H = -1;
		for (const FLuminanceLine& X : L)
		{
			if (X.bHeading) { ++H; continue; }
			if (H == Heading && X.Text == Name) return FString::Printf(TEXT("%d/%d"), X.Count, X.Cap);
		}
		return FString();
	};
	TestEqual(TEXT("Shade of Lady Adja chosen"), Seer, 2);
	TestEqual(TEXT("full"), Count(0, TEXT("Aetheric Vision")), FString(TEXT("5/5")));
	TestEqual(TEXT("partly"), Count(0, TEXT("Purity")), FString(TEXT("3/5")));
	TestEqual(TEXT("zero"), Count(0, TEXT("Valor")), FString(TEXT("0/5")));
	TestEqual(TEXT("Protection: Nalicana's 5"), Count(0, TEXT("Protection")), FString(TEXT("5/5")));
	TestEqual(TEXT("World: of 10"), Count(0, TEXT("World")), FString(TEXT("10/10")));
	TestEqual(TEXT("Invulnerability: above 5"), Count(2, TEXT("Invulnerability")), FString(TEXT("5/5")));
	TestEqual(TEXT("Specialization under the chosen seer"), Count(2, TEXT("Specialization")), FString(TEXT("5/5")));
	TestEqual(TEXT("not under another"), Count(1, TEXT("Specialization")), FString(TEXT("0/5")));
	// By hand: Aetheric Vision 5 (1,000,000), Purity 3 (100,000 + 150,000 + 200,000), Protection 5 (1,000,000), World 10
	// (5,500,000), Specialization 5 and Invulnerability 5 (2,250,000 each): 12,450,000 of 19,000,000, 65.5%.
	TestEqual(TEXT("Luminance Spent: a partial set"), LuminanceSpentText(L), FString(TEXT("12,450,000 / 19,000,000 (66%)")));
	TestEqual(TEXT("Luminance Spent: nothing bought"), LuminanceSpentText(BuildLuminance(TMap<int32, int32>(), Seer)), FString(TEXT("0 / 19,000,000 (0%)")));
	TMap<int32, int32> All = {{338, 5}, {335, 5}, {336, 5}, {334, 5}, {333, 10}, {342, 5}, {340, 5}, {339, 5}, {343, 5}, {365, 10}, {344, 5}};
	TestEqual(TEXT("Luminance Spent: everything of one seer (Ka'hiri)"), LuminanceSpentText(BuildLuminance(All, Seer)), FString(TEXT("19,000,000 / 19,000,000 (100%)")));
	TestEqual(TEXT("Ka'hiri told"), Seer, 1);
	TestEqual(TEXT("Luminance Spent: Specialization 3 under every seer, counted once (350,000 + 400,000 + 450,000)"),
		LuminanceSpentText(BuildLuminance(TMap<int32, int32>{{344, 3}}, Seer)), FString(TEXT("1,200,000 / 19,000,000 (6%)")));
	Ints.Add(334, 5);
	L = BuildLuminance(Ints, Seer);
	TestEqual(TEXT("no aura above 5: no seer told"), Seer, int32(INDEX_NONE));
	TestTrue(TEXT("Specialization under each seer it may belong to"), Count(1, TEXT("Specialization")) == TEXT("5/5") && Count(4, TEXT("Specialization")) == TEXT("5/5"));
	TestEqual(TEXT("Luminance Spent: Specialization shown under four seers, counted once"), LuminanceSpentText(L), FString(TEXT("10,200,000 / 19,000,000 (54%)")));

	// The pages: built once, again only when what they show changes.
	SetCantripsForTests(In);
	SetLuminanceForTests(Ints);
	const TSharedRef<SPersonalUICharacterSummaryPage> P = SNew(SPersonalUICharacterSummaryPage).PageIndex(CantripsPage);
	TestTrue(TEXT("the Cantrips page's lines"), P->LineTexts().Contains(TEXT("Strength | Legendary (2) | Celdon Breastplate")));
	P->Tick(FGeometry(), 0.0, 0.f);
	TestEqual(TEXT("no change: not made again"), P->Builds(), 1);
	const TSharedRef<SPersonalUICharacterSummaryPage> Lum = SNew(SPersonalUICharacterSummaryPage).PageIndex(LuminancePage);
	TestTrue(TEXT("the Luminance page's lines"), Lum->LineTexts().Contains(TEXT("Heading: Seer: Liam of Gelid")) && Lum->LineTexts().Contains(TEXT("3/5 | Purity | Increase healing rating")));
	// Long check fixes: above every heading after the first, the Information page's gap after a group, 14 css px.
	for (const TSharedRef<SPersonalUICharacterSummaryPage>& Page : {P, Lum})
	{
		const TArray<float>& Gaps = Page->GetHeadingGaps();
		bool bAll = Gaps.Num() > 0;
		for (const float Gap : Gaps) bAll &= Gap == 14.f;
		TestTrue(FString::Printf(TEXT("%s: the group gap (14 css px) above each of the %d headings after the first"), Page == P ? TEXT("Cantrips") : TEXT("Luminance"), Gaps.Num()), bAll);
	}
	SetCantripsForTests({});
	SetLuminanceForTests({});
	TArray<FString> Pages;
	for (const TCHAR* Page : PersonalUIMenu::Sections()[PersonalUIMenu::FindSection(TEXT("Character"))].Pages) Pages.Add(Page);
	TestEqual(TEXT("the Character section's pages"), FString::Join(Pages, TEXT(", ")), FString(TEXT("Attributes, Skills, Titles, Information, Cantrips, Luminance")));
	return true;
}

// Cantrips fix (2026-12-09): the page with Gvbz's five Reinforced Shou-jen pieces. Each piece has one cantrip, on its row with its name;
// set 89's four cantrips show their level with no item, as the plugin's build_sum (a set's spells are not an item's own, and set 89
// is not an item-level set); the pieces' Incantation spells are not cantrips and not in the plugin's item bonuses, so they show nowhere;
// a cantrip on two items reads (2) with the first item's name.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventoryShouJenTest, "ACE.Personal.UI.GlobalInventory.CantripsShouJen",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventoryShouJenTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICharacterSummary;
	FCantripsInput In = PersonalUIGlobalInventoryWindowTests::ShouJenInput();
	const auto Text = [](const TArray<FLine>& Lines)
	{
		TArray<FString> Out;
		FString Heading;
		for (const FLine& L : Lines)
		{
			if (L.Kind == ELineKind::Heading) Heading = L.Name;
			else Out.Add(FString::Printf(TEXT("%s: %s | %s | %s"), *Heading, *L.Name, *L.Level, *L.From));
		}
		return Out;
	};
	const TArray<FLine> Lines = BuildCantrips(In);
	const TArray<FString> Rows = Text(Lines);
	AddInfo(TEXT("The Cantrips page with the five pieces: ") + FString::Join(Rows.FilterByPredicate([](const FString& R) { return !R.Contains(TEXT("| - |")); }), TEXT(" || ")));
	const TCHAR* const Expected[] = {
		TEXT("Attributes: Coordination | Epic | "),
		TEXT("Attributes: Quickness | Epic | "),
		TEXT("Specialized Skills: Deception | Epic | Reinforced Shou-jen Shozoku Mask"),
		TEXT("Specialized Skills: Dirty Fighting | Epic | "),
		TEXT("Specialized Skills: Jumping | Epic | Reinforced Shou-jen Shozoku Trousers"),
		TEXT("Specialized Skills: Missile Defense (Impregnability) | Epic | Reinforced Shou-jen Shozoku Jacket"),
		TEXT("Specialized Skills: Missile Weapons | Epic | Reinforced Shou-jen Shozoku Gauntlets"),
		TEXT("Specialized Skills: Run (Sprint) | Epic | Reinforced Shou-jen Jika-Tabi"),
		TEXT("Specialized Skills: Sneak Attack | Epic | ")};
	for (const TCHAR* E : Expected)
	{
		TestTrue(FString::Printf(TEXT("the row %s"), E), Rows.Contains(E));
	}
	int32 Lit = 0;
	for (const FLine& L : Lines) Lit += L.Kind == ELineKind::Row && !L.bNone ? 1 : 0;
	TestEqual(TEXT("nine rows with a level: the five pieces' cantrips and set 89's four"), Lit, 9);
	for (const TPair<int32, FWorn>& W : In.Worn)
	{
		int32 Named = 0;
		for (const FLine& L : Lines) Named += L.From == W.Value.Name ? 1 : 0;
		TestEqual(FString::Printf(TEXT("%s: named on its one cantrip's row"), *W.Value.Name), Named, 1);
	}
	TArray<FString> Other;
	bool bIn = false;
	for (const FLine& L : Lines)
	{
		if (L.Kind == ELineKind::Heading) { bIn = L.Name == TEXT("Other Bonuses"); continue; }
		if (bIn) Other.Add(L.Name + TEXT(" ") + L.Level);
	}
	TestEqual(TEXT("Other Bonuses: the three gains only (the Incantations are not the plugin's item bonuses)"), FString::Join(Other, TEXT(", ")), FString(TEXT("Health Gain -, Stamina Gain -, Mana Gain -")));
	// A cantrip on two items: a second Jika-Tabi, after the first by object id.
	FWorn Second = In.Worn[0].Value;
	In.Worn.Add({int32(0x80003080u), Second});
	const TArray<FString> Two = Text(BuildCantrips(In));
	TestTrue(TEXT("two items: Epic (2) with the first item's name"), Two.Contains(TEXT("Specialized Skills: Run (Sprint) | Epic (2) | Reinforced Shou-jen Jika-Tabi")));
	TestTrue(TEXT("a set's cantrip stays one, without (2)"), Two.Contains(TEXT("Specialized Skills: Sneak Attack | Epic | ")));
	// The page itself shows the same lines.
	SetCantripsForTests(PersonalUIGlobalInventoryWindowTests::ShouJenInput());
	const TSharedRef<SPersonalUICharacterSummaryPage> P = SNew(SPersonalUICharacterSummaryPage).PageIndex(CantripsPage);
	TestTrue(TEXT("the page: the Mask's row"), P->LineTexts().Contains(TEXT("Deception | Epic | Reinforced Shou-jen Shozoku Mask")));
	TestTrue(TEXT("the page: Sneak Attack with no item"), P->LineTexts().Contains(TEXT("Sneak Attack | Epic | ")));
	SetCantripsForTests({});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventoryPicturesTest, "ACE.Personal.UI.GlobalInventory.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventoryPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIGlobalInventoryWindowTests;
	namespace Pic = PersonalUIChatTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	const FString Out = Pic::PictureDir() / TEXT("GlobalInventory");
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | the gold lines' first and last column and row in the body (expected) | what it shows"));
	const auto IsGold = [](FColor P) { return P.R >= 80 && P.G >= 45 && int32(P.R) - int32(P.B) >= 35 && int32(P.G) - int32(P.B) >= 10 && P.R >= P.G; };
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		FScope Scope(Step);
		Scope.Load();
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		const FIntPoint Screen(Pic::Css(1360.f, Step), Pic::Css(840.f, Step));
		D.SetScreen(Screen, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay) + SOverlay::Slot()[SNew(Pic::SBackdrop)] + SOverlay::Slot()[Pic::DeskRoot()];
		Win::Open(TEXT("picture"));
		D.MoveTo(Win::WindowId, FIntPoint(Pic::Css(40.f, Step), Pic::Css(40.f, Step)));
		const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Win::Content();
		if (!TestTrue(At + TEXT(": the window"), W.IsValid()))
		{
			continue;
		}
		struct FShot { const TCHAR* Name; GI::ETab Tab; bool bArmor; bool bSmall; const TCHAR* What; };
		TArray<FShot> Shots = {{TEXT("GlobalInventory_Window_All"), GI::ETab::Inventory, false, false, TEXT("nothing ticked, sorted by Character")}};
		if (Step == 100)
		{
			Shots.Add({TEXT("GlobalInventory_Window_Armor"), GI::ETab::Inventory, true, false, TEXT("Armor and Adept ticked")});
			Shots.Add({TEXT("GlobalInventory_Window_Characters"), GI::ETab::Characters, false, false, TEXT("Characters")});
			Shots.Add({TEXT("GlobalInventory_Window_Settings"), GI::ETab::Settings, false, false, TEXT("Settings")});
			Shots.Add({TEXT("GlobalInventory_Window_Smallest"), GI::ETab::Inventory, true, true, TEXT("1120 by 500, Armor and Adept")});
		}
		for (const FShot& Shot : Shots)
		{
			GI::FFilter F;
			if (Shot.bArmor)
			{
				F.Category = PersonalUIGlobalInventoryRules::CategoryIndex('A');
				F.Subs.Add(TEXT("st:Adept"));
				F.bWorn = true;
			}
			GI::SetFilter(F, TEXT("picture"));
			FPersonalUIWindowSaved Size;
			Size.bHasSize = true;
			Size.InsideCss = Shot.bSmall ? FVector2D(1112.0, 492.0) : FVector2D(1272.0, 760.0);
			D.SetSaved(Win::WindowId, &Size);
			D.MoveTo(Win::WindowId, FIntPoint(Pic::Css(40.f, Step), Pic::Css(40.f, Step)));
			Win::ShowTab(Shot.Tab, TEXT("picture"));
			W->Tick(FGeometry(), 0.0, 0.f);
			W->Tick(FGeometry(), 0.0, 0.f);
			Pic::Render(Root, Screen);
			const FIntRect R = D.Rect(Win::WindowId);
			const Pic::FPicture Picture = Pic::Crop(Pic::Render(Root, Screen), R);
			Pic::SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Shot.Name), Picture);
			const int32 Frame = PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step);
			const int32 In = Frame + Pic::Css(4.f, Step);
			// The tab row as the main menu window's (its tabs 8 css px down, the row SectionRowPx high).
			const FIntRect Body(In, Frame + PersonalUIMenu::SectionRowPx(Step) + 2, R.Width() - In, R.Height() - In);
			// The scan: the first and last columns with a vertical gold run, the first and last rows with a horizontal one.
			int32 SL = -1, SR = -1, ST = -1, SB = -1;
			const int32 MinV = Pic::Css(24.f, Step), MinH = Pic::Css(60.f, Step);
			for (int32 X = Body.Min.X; X < Body.Max.X; ++X)
			{
				int32 Run = 0, Best = 0;
				for (int32 Y = Body.Min.Y; Y < Body.Max.Y; ++Y) { Run = IsGold(Picture.At(X, Y)) ? Run + 1 : 0; Best = FMath::Max(Best, Run); }
				if (Best >= MinV) { SL = SL < 0 ? X : SL; SR = X; }
			}
			for (int32 Y = Body.Min.Y; Y < Body.Max.Y; ++Y)
			{
				int32 Run = 0, Best = 0;
				for (int32 X = Body.Min.X; X < Body.Max.X; ++X) { Run = IsGold(Picture.At(X, Y)) ? Run + 1 : 0; Best = FMath::Max(Best, Run); }
				if (Best >= MinH) { ST = ST < 0 ? Y : ST; SB = Y; }
			}
			const FIntPoint Inside = D.InsidePx(Win::WindowId);
			if (Shot.Tab == GI::ETab::Characters)
			{
				// Nothing is selected, so Remove, the lowest piece, is not available and its frame is grey (2026-12-23), not gold: the last row
				// with a run of pixels lighter than the page, which is black there.
				for (int32 Y = SB + 1; Y < Body.Max.Y; ++Y)
				{
					int32 Run = 0, Best = 0;
					for (int32 X = Body.Min.X; X < Body.Max.X; ++X) { const FColor C = Picture.At(X, Y); Run = FMath::Max3(C.R, C.G, C.B) >= 24 ? Run + 1 : 0; Best = FMath::Max(Best, Run); }
					SB = Best >= MinH ? Y : SB;
				}
			}
			const int32 EL = Frame + Pic::Css(16.f, Step), ER = Frame + Inside.X - Pic::Css(16.f, Step) - 1, ET = Frame + Pic::Css(52.f, Step), EB = Frame + Inside.Y - Pic::Css(16.f, Step) - 1;
			const FString Scan = FString::Printf(TEXT("columns %d and %d (%d and %d), rows %d and %d (%d and %d)"), SL, SR, EL, ER, ST, SB, ET, EB);
			const bool bOn = SL == EL && SR == ER && ST == ET && SB == EB;
			if (Shot.Tab != GI::ETab::Settings)
			{
				TestTrue(FString::Printf(TEXT("%s %s: every edge on the content lines: %s"), *At, Shot.Name, *Scan), bOn);
			}
			Summary.Add(FString::Printf(TEXT("%s | %d | %s | %s"), Shot.Name, Step, *Scan, Shot.What));
		}
		Win::Close(TEXT("picture"));
		// The two Character pages at 100%, each at its page's size (the main menu window's body under the Character section's tab rows).
		if (Step == 100)
		{
			using namespace PersonalUICharacterSummary;
			FCantripsInput In;
			In.SpellName = [](int32 Id) { return FString::Printf(TEXT("Spell %d"), Id); };
			In.Training = [](int32 Skill) { return Skill == 44 || Skill == 6 ? 3 : Skill == 21 ? 2 : 1; };
			FWorn A;
			A.Name = TEXT("Celdon Breastplate");
			A.Spells = {6107, 4696};
			A.SpellNames = {TEXT("Legendary Strength"), TEXT("Epic Invulnerability")};
			FWorn B;
			B.Name = TEXT("Amuli Coat");
			B.Spells = {6107, 6072};
			B.SpellNames = {TEXT("Legendary Strength"), TEXT("Legendary Heavy Weapon Aptitude")};
			In.Worn = {{0x10, A}, {0x11, B}};
			In.Active = {6107, 6072, 4696, 2573, 4827};
			SetCantripsForTests(In);
			SetLuminanceForTests(TMap<int32, int32>{{338, 5}, {335, 5}, {336, 5}, {334, 10}, {333, 5}, {342, 3}, {340, 5}, {339, 5}, {343, 5}, {365, 10}, {344, 5}});
			const FIntPoint PageSize = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Character")), Step);
			for (const int32 Page : {CantripsPage, LuminancePage})
			{
				const TSharedRef<SWidget> PageRoot = SNew(SOverlay) + SOverlay::Slot()[SNew(Pic::SBackdrop)] + SOverlay::Slot()[SNew(SPersonalUICharacterSummaryPage).PageIndex(Page)];
				const Pic::FPicture P = Pic::Render(PageRoot, PageSize);
				const FString Name = Page == CantripsPage ? TEXT("Character_Cantrips_Page") : TEXT("Character_Luminance_Page");
				Pic::SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *Name), P);
				Summary.Add(FString::Printf(TEXT("%s | %d | page %d by %d | the page alone"), *Name, Step, PageSize.X, PageSize.Y));
			}
			// Cantrips fix (2026-12-09): the page with Gvbz's five Reinforced Shou-jen pieces, from the top and scrolled to Specialized Skills.
			SetCantripsForTests(ShouJenInput());
			{
				const TSharedRef<SPersonalUICharacterSummaryPage> Page = SNew(SPersonalUICharacterSummaryPage).PageIndex(CantripsPage);
				const TSharedRef<SWidget> PageRoot = SNew(SOverlay) + SOverlay::Slot()[SNew(Pic::SBackdrop)] + SOverlay::Slot()[Page];
				Pic::SavePng(Out / FString::Printf(TEXT("%d/Character_Cantrips_Page_ShouJen.png"), Step), Pic::Render(PageRoot, PageSize));
				// The page's own spacing (BuildContent): 10 at the top, a heading 30 (and 4 before all but the first), a row 28.
				float Y = 10.f;
				bool bFirstHeading = true;
				for (const FString& T : Page->LineTexts())
				{
					if (T.StartsWith(TEXT("Heading: ")))
					{
						Y += bFirstHeading ? 0.f : 4.f;
						bFirstHeading = false;
						if (T == TEXT("Heading: Specialized Skills")) break;
						Y += 30.f;
					}
					else
					{
						Y += 28.f;
					}
				}
				Page->GetBox()->SetOffsetPx(float(Pic::Css(Y - 10.f, Step)));
				Pic::SavePng(Out / FString::Printf(TEXT("%d/Character_Cantrips_Page_ShouJen_Specialized.png"), Step), Pic::Render(PageRoot, PageSize));
				Summary.Add(FString::Printf(TEXT("Character_Cantrips_Page_ShouJen | %d | page %d by %d | the five Reinforced Shou-jen pieces, the top and Specialized Skills"), Step, PageSize.X, PageSize.Y));
			}
			SetCantripsForTests({});
			SetLuminanceForTests({});
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	AddInfo(FString::Printf(TEXT("Global Inventory pictures in %s: %s"), *Out, *FString::Join(Summary, TEXT(" || "))));
	return true;
}
#endif
