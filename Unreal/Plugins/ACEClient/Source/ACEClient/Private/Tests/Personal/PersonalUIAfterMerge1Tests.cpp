#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAmountWindow.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUISalvage.h"
#include "Personal/UI/PersonalUISelfRatings.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerRow.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIVendor.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, after-merge build 1 (2026-12-01): the vendor's amount box opens only from a click on an item of the Items page, Buy on
 * the Buying page with a row selected buys the row's whole amount. No client and no renderer.
 */
namespace PersonalUIAfterMerge1Tests
{
	using FRetailVendor = FPersonalNewInterface::FRetailVendor;
	using EVendorAct = FPersonalNewInterface::EVendorAct;

	struct FFixture
	{
		explicit FFixture(const TCHAR* Name)
		{
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json")));
			FPersonalUIStyle::SetDataDirForTests(FString());
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
			PersonalUIAmountWindow::SetScreenForTests(FIntPoint(1920, 1080));
		}
		~FFixture()
		{
			PersonalUIVendor::SetSourceForTests(nullptr);
			PersonalUIVendor::Reset();
			PersonalUIAmountWindow::Reset();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
		}
	};

	/** A made-up vendor of ten items; odd ones stack to 50. Every act recorded. */
	struct FVendorWorld
	{
		FRetailVendor V;
		TMap<int32, FACEWorldObject> Objects;
		TArray<FString> Acts;
		static constexpr int32 First = 0x7D100001;

		FVendorWorld()
		{
			V.Vendor = 0x7C100001;
			V.Filter = 1;
			V.Filters = {1};
			V.SellRate = 1.f;
			V.BuyRate = 1.f;
			V.Funds = 100000;
			V.Pyreals = 100000;
			for (int32 I = 0; I < 10; ++I)
			{
				FACEWorldObject O;
				O.Guid = First + I;
				O.Name = FString::Printf(TEXT("Thing %02d"), I + 1);
				O.StackSize = 1;
				O.Value = 10 * (I + 1);
				O.ItemType = 0x2000;
				Objects.Add(O.Guid, O);
				V.Stock.Add(O.Guid);
			}
		}
		void Select(int32 Guid, bool bStacks)
		{
			V.Selected = Guid;
			V.Amount = 1;
			V.AmountMax = bStacks ? 50 : 1;
		}
		PersonalUIVendor::FSource Source()
		{
			PersonalUIVendor::FSource S;
			S.Read = [this](FRetailVendor& Out) { Out = V; return V.Vendor != 0; };
			S.Act = [this](EVendorAct Act, int32 A) { Acts.Add(FString::Printf(TEXT("%d:%d"), int32(Act), A)); };
			S.Object = [this](int32 Guid, FACEWorldObject& Out) { const FACEWorldObject* O = Objects.Find(Guid); if (O) Out = *O; return O != nullptr; };
			S.Examine = [](int32) {};
			return S;
		}
	};

	FString ActText(EVendorAct Act, int32 A = 0)
	{
		return FString::Printf(TEXT("%d:%d"), int32(Act), A);
	}

	TSharedPtr<SPersonalUIVendor> Open(const PersonalUIVendor::FSource& Src)
	{
		PersonalUIVendor::SetSourceForTests(&Src);
		PersonalUIVendor::Reset();
		PersonalUIVendor::Tick(0.f);
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(PersonalUIVendor::WindowId);
		const TSharedPtr<SPersonalUIVendor> V = Frame ? SPersonalUIVendor::FindIn(Frame->GetContent()) : nullptr;
		if (V)
		{
			V->SetSlotRectForTests(FSlateRect(300.f, 400.f, 340.f, 440.f));
		}
		return V;
	}

	bool BoxShown(const TSharedPtr<SPersonalUIVendor>& V)
	{
		return PersonalUIAmountWindow::IsShown() || V->GetAmountBox().IsValid();
	}
}

// Step 2, case 1: a vendor window that opens with a stackable item selected shows no amount box.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1AmountOpenTest, "ACE.Personal.UI.AfterMerge1.AmountBoxNotOnOpen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1AmountOpenTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	FFixture Fixture(TEXT("AfterMerge1AmountOpen"));
	FVendorWorld W;
	W.Select(FVendorWorld::First, true);
	const PersonalUIVendor::FSource Src = W.Source();
	const TSharedPtr<SPersonalUIVendor> V = Open(Src);
	if (!TestTrue(TEXT("the vendor window"), V.IsValid()))
	{
		return false;
	}
	for (int32 I = 0; I < 3; ++I)
	{
		PersonalUIVendor::Tick(0.f);
		V->PlaceAmountBox();
	}
	TestFalse(TEXT("the window opened with a stackable item selected: no box"), BoxShown(V));
	PersonalUIVendor::ItemClicked(FVendorWorld::First);
	PersonalUIVendor::Tick(0.f);
	V->PlaceAmountBox();
	TestTrue(TEXT("a click on the item: the box"), BoxShown(V) && PersonalUIAmountWindow::Piece() == V->GetAmountBox());
	return true;
}

// Step 2, case 2: the box open on Items, then Buying (or Selling), then Items again: no box until the item is clicked again.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1AmountBackTest, "ACE.Personal.UI.AfterMerge1.AmountBoxNotOnComingBack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1AmountBackTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	FFixture Fixture(TEXT("AfterMerge1AmountBack"));
	FVendorWorld W;
	const PersonalUIVendor::FSource Src = W.Source();
	const TSharedPtr<SPersonalUIVendor> V = Open(Src);
	if (!TestTrue(TEXT("the vendor window"), V.IsValid()))
	{
		return false;
	}
	const int32 Item = FVendorWorld::First + 2;
	auto Frame = [&] { PersonalUIVendor::Tick(0.f); V->PlaceAmountBox(); };
	PersonalUIVendor::ItemClicked(Item);
	W.Select(Item, true);
	Frame();
	TestTrue(TEXT("Items, a click: the box"), BoxShown(V));
	for (const int32 Page : {1, 2})
	{
		W.V.Page = Page;
		Frame();
		TestFalse(FString::Printf(TEXT("page %d: no box"), Page), BoxShown(V));
		W.V.Page = 0;
		Frame();
		Frame();
		TestFalse(FString::Printf(TEXT("back on Items from page %d, the item still selected: no box"), Page), BoxShown(V));
		PersonalUIVendor::ItemClicked(Item);
		Frame();
		TestTrue(FString::Printf(TEXT("back from page %d, a click on the item: the box"), Page), BoxShown(V));
	}
	return true;
}

// Step 2, case 3: a click on a Buying row selects that item in retail; back on Items it opens no box.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1AmountBuyingRowTest, "ACE.Personal.UI.AfterMerge1.AmountBoxNotAfterBuyingRow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1AmountBuyingRowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	FFixture Fixture(TEXT("AfterMerge1AmountBuyingRow"));
	FVendorWorld W;
	const PersonalUIVendor::FSource Src = W.Source();
	const TSharedPtr<SPersonalUIVendor> V = Open(Src);
	if (!TestTrue(TEXT("the vendor window"), V.IsValid()))
	{
		return false;
	}
	const int32 Item = FVendorWorld::First, Other = FVendorWorld::First + 4;
	auto Frame = [&] { PersonalUIVendor::Tick(0.f); V->PlaceAmountBox(); };
	W.V.Page = 1;
	W.V.Buy = {{5, Item}, {3, Other}};
	Frame();
	W.Acts.Reset();
	PersonalUIVendor::ItemClicked(Other);
	TestEqual(TEXT("the row click is retail's select"), W.Acts, TArray<FString>({ActText(EVendorAct::Select, Other)}));
	W.Select(Other, true);
	W.V.Amount = 3;
	Frame();
	TestFalse(TEXT("Buying: no box"), BoxShown(V));
	W.V.Page = 0;
	Frame();
	Frame();
	TestFalse(TEXT("Items after a click on a Buying row: no box for that item"), BoxShown(V));
	PersonalUIVendor::ItemClicked(Other);
	Frame();
	TestTrue(TEXT("a click on it on Items: the box"), BoxShown(V));
	return true;
}

// Step 3: Buy on the Buying page is retail's row buy; with a row selected the row's whole amount is bought (the amount retail's step is
// given), with none selected retail's step is as before (0: nothing set). The double click stays retail's.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1BuyRowTest, "ACE.Personal.UI.AfterMerge1.BuyWholeRow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1BuyRowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	const TArray<TPair<int32, int32>> Buy = {{5, 0x7D100001}, {12, 0x7D100002}, {1, 0x7D100003}};
	TestEqual(TEXT("row 2 selected: its whole 12"), FPersonalNewInterface::VendorRowAmount(Buy, 0x7D100002), 12);
	TestEqual(TEXT("row 1 selected: its whole 5"), FPersonalNewInterface::VendorRowAmount(Buy, 0x7D100001), 5);
	TestEqual(TEXT("no row selected: 0 (retail's step as is)"), FPersonalNewInterface::VendorRowAmount(Buy, 0), 0);
	TestEqual(TEXT("an item not in the list selected: 0 (retail's step as is)"), FPersonalNewInterface::VendorRowAmount(Buy, 0x7D100009), 0);
	FFixture Fixture(TEXT("AfterMerge1BuyRow"));
	FVendorWorld W;
	const PersonalUIVendor::FSource Src = W.Source();
	const TSharedPtr<SPersonalUIVendor> V = Open(Src);
	if (!TestTrue(TEXT("the vendor window"), V.IsValid()))
	{
		return false;
	}
	W.V.Page = 1;
	W.V.Buy = Buy;
	W.Select(0x7D100002, true);
	W.V.Amount = 3;
	PersonalUIVendor::Tick(0.f);
	W.Acts.Reset();
	PersonalUIVendor::Press(TEXT("Buy"));
	PersonalUIVendor::ItemDoubleClicked(0x7D100002);
	TestEqual(TEXT("Buy is retail's row buy; the double click is retail's"), W.Acts,
		TArray<FString>({ActText(EVendorAct::BuyRow), ActText(EVendorAct::DoubleClick, 0x7D100002)}));
	return true;
}

// Step 4: the progress text at the pointer is at the tooltips' place (the cursor picture's reach plus the gap), moved in on an axis near
// the screen's edge and never flipped above the pointer; while it shows, a hover tooltip is not drawn.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1ProgressTest, "ACE.Personal.UI.AfterMerge1.ProgressAtTipPlace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1ProgressTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	PersonalUIScale::SetTestStep(100);
	PersonalUITipPlace::SetCursorReachForTests(FVector2D(15.0, 28.0));
	ON_SCOPE_EXIT { PersonalUITipPlace::SetCursorReachForTests(TOptional<FVector2D>()); PersonalUIScale::SetTestStep(0); PersonalUITooltips::SetHoverHidden(false); };
	const FVector2D Offset = PersonalUITipPlace::OffsetPx(100);
	TestEqual(TEXT("the tooltips' offset: the reach plus 2"), Offset, FVector2D(17.0, 30.0));
	const FVector2D Size(150.0, 25.0), Room(1920.0, 1080.0);
	TestEqual(TEXT("free: the tooltips' place"), PersonalUIBackpack::ProgressPlace(FVector2D(100.0, 100.0), Size, Room, Offset), FVector2D(117.0, 130.0));
	TestEqual(TEXT("at the right edge: moved in on x only"), PersonalUIBackpack::ProgressPlace(FVector2D(1900.0, 100.0), Size, Room, Offset), FVector2D(1770.0, 130.0));
	TestEqual(TEXT("at the bottom: moved in on y only, not above the pointer"), PersonalUIBackpack::ProgressPlace(FVector2D(100.0, 1070.0), Size, Room, Offset), FVector2D(117.0, 1055.0));
	TestEqual(TEXT("at the corner: moved in on both"), PersonalUIBackpack::ProgressPlace(FVector2D(1910.0, 1075.0), Size, Room, Offset), FVector2D(1770.0, 1055.0));
	const TSharedRef<SPersonalUITooltip> Hover = SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(TEXT("Pack")));
	const TSharedRef<SPersonalUITooltip> Progress = SNew(SPersonalUITooltip).bOneLine(true).bAtPointer(true).Title(FText::FromString(TEXT("Moving Items: 4 of 23")));
	PersonalUITooltips::SetHoverHidden(false);
	TestTrue(TEXT("no progress: a hover tooltip is drawn"), Hover->IsDrawn());
	PersonalUITooltips::SetHoverHidden(true);
	TestFalse(TEXT("progress shown: a hover tooltip is not drawn"), Hover->IsDrawn());
	TestTrue(TEXT("progress shown: the progress text is"), Progress->IsDrawn());
	return true;
}

// Step 6: the protection mark replaces the orange square: drawn at the icon's bottom left inside the border, at mark_protected's size
// (10, 12, 14, 17, 19 at the five steps); the slot's ground is no longer slot_protected.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1MarkTest, "ACE.Personal.UI.AfterMerge1.ProtectionMark",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1MarkTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	// Plan 48: 12 css px at the five test steps.
	const TMap<int32, int32> Sizes = {{80, 10}, {90, 11}, {100, 12}, {110, 13}, {120, 14}};
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		const int32 Slot = PersonalUISizes::Px(PersonalUISizes::ESize::ItemSlot, Step);
		const int32 Border = PersonalUISizes::CssPx(2.f, Step);
		const FIntRect M = SPersonalUIItemSlot::MarkRectPx(FIntPoint(Slot, Slot), Step);
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		TestEqual(At + TEXT("the mark's size is mark_protected's"), M.Width(), Sizes.FindRef(Step));
		TestEqual(At + TEXT("square"), M.Height(), M.Width());
		TestEqual(At + TEXT("at the icon's left (inside the border)"), M.Min.X, Border);
		TestEqual(At + TEXT("at the icon's bottom (inside the border)"), M.Max.Y, Slot - Border);
		TestEqual(At + TEXT("held: down with the icon"), SPersonalUIItemSlot::MarkRectPx(FIntPoint(Slot, Slot), Step, 1).Max.Y, Slot - Border + 1);
	}
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	const TSharedRef<SPersonalUIItemSlot> Protected = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).bProtected(true);
	TestTrue(TEXT("a protected slot shows the mark"), Protected->IsMarkShown());
	TestTrue(TEXT("and no orange square"), Protected->GetOutlineName().IsNone());
	const TSharedRef<SPersonalUIItemSlot> Both = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).bProtected(true).bSelected(true);
	TestTrue(TEXT("selected and protected: the blue square and the mark"), Both->GetOutlineName() == FName(TEXT("slot_selected")) && Both->IsMarkShown());
	return true;
}

// Step 7: a Backpack height saved before under a window id (Menu1) is taken over once as the page's height; the window ids keep no
// height (their place stays); the next time nothing is taken over.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1TakeOverTest, "ACE.Personal.UI.AfterMerge1.BackpackHeightTakenOver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1TakeOverTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation") / TEXT("AfterMerge1TakeOver.windows.json");
	IFileManager::Get().Delete(*Path, false, true, true);
	FFixture Fixture(TEXT("AfterMerge1TakeOver"));
	ON_SCOPE_EXIT { PersonalUIMenu::CloseAll(TEXT("test")); PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId); PersonalUIWindows::Forget(TEXT("Menu1")); PersonalUIWindows::Forget(TEXT("Menu2")); };
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	D.SetScreen(FIntPoint(1920, 1200), 100);
	PersonalUIMenu::CloseAll(TEXT("test"));
	PersonalUIWindows::Forget(PersonalUIMenu::BackpackPageId);
	FPersonalUIWindowSaved Old;
	Old.InsideCss = FVector2D(872.0, 692.0 + 138.0);
	Old.bHasSize = true;
	Old.Place = FVector2D(0.25, 0.5);
	Old.bHasPlace = true;
	D.SetSaved(TEXT("Menu2"), &Old);
	Old.InsideCss.Y = 692.0 + 92.0;
	D.SetSaved(TEXT("Menu1"), &Old);
	const FString Id = PersonalUIMenu::OpenNew(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE, FString(), TEXT("test"));
	TestEqual(TEXT("Menu1's height is the page's (Menu1 first)"), PersonalUIMenu::KeptHeightCss(PersonalUIMenu::BackpackPageId), 692.f + 92.f);
	TestEqual(TEXT("the Backpack opens at it"), D.InsidePx(Id).Y, 692 + 92);
	const FPersonalUIWindowSaved* M1 = D.FindSaved(TEXT("Menu1"));
	const FPersonalUIWindowSaved* M2 = D.FindSaved(TEXT("Menu2"));
	TestTrue(TEXT("the window ids keep no height"), M1 && !M1->bHasSize && M2 && !M2->bHasSize);
	TestTrue(TEXT("Menu1 keeps its place"), M1 && M1->bHasPlace && M1->Place.Equals(FVector2D(0.25, 0.5)));
	TestFalse(TEXT("once: nothing to take over again"), PersonalUIMenu::TakeOverBackpackHeight());
	TestEqual(TEXT("Config has no height from it"), PersonalUIMenu::KeptHeightCss(PersonalUIMenu::ConfigPageId), 0.f);
	return true;
}

// Step 8: the Ratings rows from an appraisal of oneself: the properties behind the examine text's lines; one quiet request at a time,
// asked again after the answer when wanted meanwhile; only an appraisal of oneself counts; a quiet reply is known as one until the next
// tick (the examine window skips it).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1RatingsTest, "ACE.Personal.UI.AfterMerge1.SelfRatings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1RatingsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	constexpr int32 Self = 0x50000001, Other = 0x50000002;
	PersonalUISelfRatings::SetTestMode(true, Self);
	ON_SCOPE_EXIT { PersonalUISelfRatings::SetTestMode(false); };
	const FString Dash = FString::Chr(TCHAR(0x2013));
	for (int32 I = 0; I < 4; ++I)
	{
		TestEqual(FString::Printf(TEXT("row %d before the first answer: the dash"), I + 1), PersonalUISelfRatings::RowText(I), Dash);
	}
	TestEqual(TEXT("the examine text's properties: 307, 314, 308, 316"),
		FString::Printf(TEXT("%d %d %d %d"), PersonalUISelfRatings::DamageProperty, PersonalUISelfRatings::CritDamageProperty, PersonalUISelfRatings::DamageResistProperty, PersonalUISelfRatings::CritDamageResistProperty),
		FString(TEXT("307 314 308 316")));
	PersonalUISelfRatings::Request(TEXT("test: the page opened"));
	TestEqual(TEXT("one request sent"), PersonalUISelfRatings::RequestsSentForTests(), 1);
	TestTrue(TEXT("its reply is a quiet one"), PersonalUISelfRatings::IsQuietReply(Self));
	PersonalUISelfRatings::OnWornChanged();
	TestEqual(TEXT("worn items changed while one is out: no second request yet"), PersonalUISelfRatings::RequestsSentForTests(), 1);
	FACEAppraisalInfo Info;
	Info.ObjectGuid = Other;
	Info.bIsCreature = true;
	Info.DamageRating = 9;
	PersonalUISelfRatings::HandleAppraisal(Info, Self);
	TestEqual(TEXT("an appraisal of someone else: nothing"), PersonalUISelfRatings::RowText(0), Dash);
	Info.ObjectGuid = Self;
	Info.DamageRating = 4;
	Info.CritDamageRating = 2;
	Info.DamageResistRating = 3;
	Info.CritDamageResistRating = 5;
	const uint32 Before = PersonalUISelfRatings::Revision();
	PersonalUISelfRatings::HandleAppraisal(Info, Self);
	TestTrue(TEXT("an answer: a new revision"), PersonalUISelfRatings::Revision() != Before);
	TestEqual(TEXT("Damage: DamageRating"), PersonalUISelfRatings::RowText(0), FString(TEXT("4")));
	TestEqual(TEXT("Damage Resist: DamageResistRating"), PersonalUISelfRatings::RowText(1), FString(TEXT("3")));
	TestEqual(TEXT("Critical Damage: CritDamageRating"), PersonalUISelfRatings::RowText(2), FString(TEXT("2")));
	TestEqual(TEXT("Critical Damage Reduction: CritDamageResistRating"), PersonalUISelfRatings::RowText(3), FString(TEXT("5")));
	TestTrue(TEXT("the reply is still known as quiet this frame"), PersonalUISelfRatings::IsQuietReply(Self));
	PersonalUISelfRatings::Tick();
	TestEqual(TEXT("the next tick: the request wanted meanwhile is sent"), PersonalUISelfRatings::RequestsSentForTests(), 2);
	Info.DamageRating = 0;
	Info.CritDamageRating = 0;
	Info.DamageResistRating = 0;
	Info.CritDamageResistRating = 0;
	PersonalUISelfRatings::HandleAppraisal(Info, Self);
	PersonalUISelfRatings::Tick();
	TestFalse(TEXT("after the tick: no quiet reply pending"), PersonalUISelfRatings::IsQuietReply(Self));
	for (int32 I = 0; I < 4; ++I)
	{
		TestEqual(FString::Printf(TEXT("row %d: a total the server leaves out shows 0"), I + 1), PersonalUISelfRatings::RowText(I), FString(TEXT("0")));
	}
	TestEqual(TEXT("no timer: nothing more sent"), PersonalUISelfRatings::RequestsSentForTests(), 2);
	return true;
}

// Step 9, Config: the page compares nothing on a frame without a change. UI fixes (2026-12-08; rewritten: no Apply or Reset to work
// out): its controls are set from what is in effect only when it changed, not on every frame; they still follow a change.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1ConfigFrameTest, "ACE.Personal.UI.AfterMerge1.ConfigNoComparePerFrame",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1ConfigFrameTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	FFixture Fixture(TEXT("AfterMerge1ConfigFrame"));
	const TSharedRef<SPersonalUISettingsPage> Config = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	Config->SlatePrepass(1.f);
	const FIntPoint Body = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), 100);
	const FGeometry G = FGeometry::MakeRoot(FVector2D(PersonalUIScale::Units(Body.X), PersonalUIScale::Units(Body.Y)), FSlateLayoutTransform(PersonalUIScale::Factor()));
	TestFalse(TEXT("Config has no Apply"), Config->GetButton(TEXT("Apply")).IsValid());
	Config->Tick(G, 0.0, 0.f);
	const int32 First = Config->GetDraftControlUpdates();
	for (int32 N = 0; N < 10; ++N)
	{
		Config->Tick(G, 0.0, 0.f);
	}
	TestEqual(TEXT("ten frames with no change: the controls not set again"), Config->GetDraftControlUpdates(), First);
	const float Was = PersonalUISettingsConfig::Value(TEXT("MasterVolume"));
	PersonalUISettingsConfig::SetValue(TEXT("MasterVolume"), Was > .5f ? Was - .25f : Was + .25f);
	Config->Tick(G, 0.0, 0.f);
	TestEqual(TEXT("a change: set once"), Config->GetDraftControlUpdates(), First + 1);
	Config->Tick(G, 0.0, 0.f);
	TestEqual(TEXT("then not again"), Config->GetDraftControlUpdates(), First + 1);
	PersonalUISettingsConfig::SetValue(TEXT("MasterVolume"), Was);
	return true;
}

// Step 5: the salvage row is exactly 18 whole slots wide at every step, from the slot numbers (as the vendor's); it ends left of the
// Salvage button, whose place and the window's size are as before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAfterMerge1SalvageRowTest, "ACE.Personal.UI.AfterMerge1.SalvageRowWholeSlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAfterMerge1SalvageRowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAfterMerge1Tests;
	FFixture Fixture(TEXT("AfterMerge1SalvageRow"));
	FPersonalNewInterface::FRetailSalvage Salvage;
	Salvage.Tool = 1;
	TMap<int32, FACEWorldObject> Objects;
	for (int32 I = 0; I < 25; ++I)
	{
		FACEWorldObject O;
		O.Guid = 0x80000600 + I;
		O.Name = TEXT("Thing");
		O.StackSize = 1;
		Objects.Add(O.Guid, O);
		Salvage.Queue.Add(O.Guid);
	}
	PersonalUISalvage::FSource SS;
	SS.Read = [&Salvage](FPersonalNewInterface::FRetailSalvage& Out) { Out = Salvage; return Salvage.Tool != 0; };
	SS.Act = [](FPersonalNewInterface::ESalvageAct, int32) { return true; };
	SS.Object = [&Objects](int32 Guid, FACEWorldObject& Out) { const FACEWorldObject* O = Objects.Find(Guid); if (O) Out = *O; return O != nullptr; };
	PersonalUISalvage::SetSourceForTests(&SS);
	ON_SCOPE_EXIT { PersonalUISalvage::SetSourceForTests(nullptr); PersonalUISalvage::Reset(); };
	TestEqual(TEXT("18 slots"), PersonalUISalvage::SlotsShown, 18);
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		PersonalUISalvage::Reset();
		PersonalUIWindows::CloseAll();
		PersonalUISalvage::Tick(0.f);
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(PersonalUISalvage::WindowId);
		const TSharedPtr<SPersonalUISalvage> S = Frame ? SPersonalUISalvage::FindIn(Frame->GetContent()) : nullptr;
		if (!TestTrue(At + TEXT("the salvage window"), S.IsValid() && S->GetRow().IsValid()))
		{
			continue;
		}
		auto Css = [Step](float V) { return PersonalUISizes::CssPx(V, Step); };
		const int32 W = SPersonalUIServerRow::WidthPxForSlots(18, Step);
		TestEqual(At + TEXT("the row's view is 18 whole slots (pitch times 18 less the last gap)"), W - 2 * Css(4.f) + Css(2.f), 18 * Css(42.f));
		S->GetRow()->SlatePrepass(1.f);
		TestEqual(At + TEXT("the row is that wide"), FMath::RoundToInt(S->GetRow()->GetDesiredSize().X * PersonalUIScale::Factor()), W);
		TestTrue(At + TEXT("the row ends left of the Salvage button (790)"), Css(14.f) + W < Css(790.f));
		const FPersonalUIWindowSpec* Spec = PersonalUIWindows::Desk().FindSpec(PersonalUISalvage::WindowId);
		TestTrue(At + TEXT("the window's size as before (900 by 106)"), Spec && Spec->DefaultInsideCss == FVector2D(900.0, 106.0));
	}
	return true;
}

#endif
