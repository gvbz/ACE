#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Brushes/SlateColorBrush.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "ACETypes.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIHouse.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerQuestions.h"
#include "Personal/UI/PersonalUIServerRow.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * Housing windows (plan 45, 2026-12-09): the House window and its two questions. No client: a made-up crystal through the window's
 * source. Pictures go to Saved/Automation/PersonalUI/Housing/<step>/<name>.png (every step; -RenderOffscreen).
 */
namespace PersonalUIHousingTests
{
	using FRetailHouse = FPersonalNewInterface::FRetailHouse;
	using FRetailHouseLine = FPersonalNewInterface::FRetailHouseLine;
	using EHouseAct = FPersonalNewInterface::EHouseAct;

	int32 Px(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	/** A made-up crystal: the offer, the items given, and every act (applied as retail's would). */
	struct FHouseWorld
	{
		FRetailHouse H;
		TMap<int32, FACEWorldObject> Objects;
		TArray<FString> Acts;

		FHouseWorld()
		{
			H.Lord = 0x7A000001;
			H.Type = 1;
			H.PlayerGuid = 0x50000001;
			AddObject(int32(0x80000301), TEXT("Trade Note (250,000)"), 1);
			AddObject(int32(0x80000302), TEXT("Trade Note (50,000)"), 1);
			AddObject(int32(0x80000303), TEXT("Writ of Refuge"), 1);
			AddObject(int32(0x80000304), TEXT("Littoral Siraluun Claw"), 1);
			AddObject(int32(0x80000305), TEXT("Pyreal"), 25000);
		}
		void AddObject(int32 Guid, const TCHAR* Name, int32 Stack)
		{
			FACEWorldObject O;
			O.Guid = Guid;
			O.Name = Name;
			O.StackSize = Stack;
			Objects.Add(Guid, O);
		}
		/** The mock-up's cottage: 300,000 Pyreals, a Writ of Refuge, a Littoral Siraluun Claw (Lines: one to five of them and more). */
		void Buy(int32 Lines, int64 Given)
		{
			H.bRentTab = false;
			H.OwnerGuid = 0;
			H.OwnerName.Reset();
			H.Lines.Reset();
			static const TCHAR* Names[] = {TEXT("Pyreals"), TEXT("Writ of Refuge"), TEXT("Littoral Siraluun Claw"), TEXT("Mana Scarabs"), TEXT("Shards of Gaerlan")};
			for (int32 I = 0; I < Lines; ++I)
			{
				FRetailHouseLine L;
				L.Name = Names[I % 5];
				L.Required = I == 0 ? 300000 : 1;
				L.Given = I == 0 ? FMath::Min<int64>(Given, 300000) : (Given >= 300000 ? 1 : 0);
				H.Lines.Add(L);
			}
			H.bCanPay = Given >= 300000;
		}
		void Maintenance(int64 Given, bool bCanPay)
		{
			H.bRentTab = true;
			H.OwnerGuid = 0x50000002;
			H.OwnerName = TEXT("+Gvbz");
			FRetailHouseLine L;
			L.Name = TEXT("Pyreals");
			L.Required = 30000;
			L.Given = Given;
			H.Lines = {L};
			H.bCanPay = bCanPay;
		}
		PersonalUIHouse::FSource Source()
		{
			PersonalUIHouse::FSource S;
			S.Read = [this](FRetailHouse& Out) { Out = H; return H.Lord != 0; };
			S.Act = [this](EHouseAct Act, int32 A, int32 Amount)
			{
				Acts.Add(FString::Printf(TEXT("%d:%d:%d"), int32(Act), A, Amount));
				switch (Act)
				{
				case EHouseAct::Tab:
					if (!H.bSplitting && !H.bQuestion)
					{
						H.bRentTab = A == 1;
						H.Selected = 0;
					}
					break;
				case EHouseAct::Select: H.Selected = A; break;
				case EHouseAct::ClearItem: H.Items.Remove(H.Selected); H.Selected = 0; break;
				case EHouseAct::ClearList: H.Items.Reset(); H.Selected = 0; break;
				case EHouseAct::Remove: H.Items.Remove(A); break;
				case EHouseAct::Close: H.Lord = 0; break;
				default: break;
				}
			};
			S.Object = [this](int32 Guid, FACEWorldObject& Out) { const FACEWorldObject* O = Objects.Find(Guid); if (O) Out = *O; return O != nullptr; };
			S.Examine = [this](int32 Guid) { Acts.Add(FString::Printf(TEXT("examine:%d"), Guid)); };
			return S;
		}
	};

	FString ActText(EHouseAct Act, int32 A = 0, int32 Amount = 0)
	{
		return FString::Printf(TEXT("%d:%d:%d"), int32(Act), A, Amount);
	}

	/** The desk for a test: its own windows file, the new interface on. */
	struct FDesk
	{
		explicit FDesk(const TCHAR* Name)
		{
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json")));
			FPersonalNewInterface::SetActive(true);
		}
		~FDesk()
		{
			PersonalUIHouse::SetSourceForTests(nullptr);
			PersonalUIHouse::Reset();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
		}
	};

	TSharedPtr<SPersonalUIHouse> Window()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(PersonalUIHouse::WindowId);
		return Frame ? SPersonalUIHouse::FindIn(Frame->GetContent()) : nullptr;
	}

	bool SameColor(const FLinearColor& A, const FLinearColor& B)
	{
		return A.Equals(B, 0.01f);
	}

	/** The mock-up's cottage, owned and paid, as the House page's facts (bought 12/9/2026 6:11 PM UTC). */
	const FSlateColorBrush& Ground()
	{
		static const FSlateColorBrush Brush(FLinearColor(FColor(0x30, 0x30, 0x34)));
		return Brush;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The House window

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHousingWindowTest, "ACE.Personal.UI.Housing.Window",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHousingWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHousingTests;
	using namespace PersonalUIHouse;
	FDesk Desk(TEXT("HousingWindow"));
	FHouseWorld W;
	const FSource Src = W.Source();
	SetSourceForTests(&Src);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();

	// The texts and colors.
	W.Buy(3, 0);
	TestEqual(TEXT("Owner: None (grey)"), OwnerLine(W.H)[1].Text, FString(TEXT("None")));
	TestTrue(TEXT("None in grey"), SameColor(OwnerLine(W.H)[1].Color, PersonalUIText::InkMuted()));
	TestEqual(TEXT("a requirement: given / required name, thousands separators"), RequirementLine(W.H.Lines[0])[0].Text + RequirementLine(W.H.Lines[0])[1].Text,
		FString(TEXT("0 / 300,000 Pyreals")));
	TestTrue(TEXT("short: the given amount yellow"), SameColor(RequirementLine(W.H.Lines[0])[0].Color, ShortColor()));
	TestTrue(TEXT("the rest in the body color"), SameColor(RequirementLine(W.H.Lines[0])[1].Color, PersonalUIText::Ink()));
	W.Buy(3, 300000);
	TestEqual(TEXT("enough: 300,000 / 300,000"), RequirementLine(W.H.Lines[0])[0].Text, FString(TEXT("300,000")));
	TestTrue(TEXT("enough: green"), SameColor(RequirementLine(W.H.Lines[0])[0].Color, EnoughColor()));
	W.Maintenance(30000, true);
	TestEqual(TEXT("an owner: the name"), OwnerLine(W.H)[1].Text, FString(TEXT("+Gvbz")));
	TestTrue(TEXT("an owner: green"), SameColor(OwnerLine(W.H)[1].Color, EnoughColor()));

	// The buttons' states.
	W.Buy(3, 0);
	W.H.Items.Reset();
	TArray<TPair<FString, bool>> B = ButtonsFor(W.H);
	TestTrue(TEXT("empty row: Clear Item, Clear List and Buy House not available"), B.Num() == 3 && !B[0].Value && !B[1].Value && B[2].Key == TEXT("Buy House") && !B[2].Value);
	W.Buy(3, 300000);
	W.H.Items = {int32(0x80000301), int32(0x80000302), int32(0x80000303), int32(0x80000304)};
	B = ButtonsFor(W.H);
	TestTrue(TEXT("items given, none selected: Clear List, Buy House available, Clear Item not"), !B[0].Value && B[1].Value && B[2].Value);
	W.H.Selected = int32(0x80000302);
	TestTrue(TEXT("an item selected: Clear Item available"), ButtonsFor(W.H)[0].Value);
	W.H.bSplitting = true;
	TestFalse(TEXT("a split waits: Buy House not available"), ButtonsFor(W.H)[2].Value);
	W.H.bSplitting = false;
	W.Maintenance(0, false);
	TestEqual(TEXT("Maintenance: Pay Maintenance"), ButtonsFor(W.H)[2].Key, FString(TEXT("Pay Maintenance")));

	// The height: the vendor's with up to three text lines, 22 css px more for each line over three.
	TestEqual(TEXT("1 line: 204"), InsideHeightCss(1), 204.f);
	TestEqual(TEXT("3 lines: 204"), InsideHeightCss(3), 204.f);
	TestEqual(TEXT("4 lines: 226"), InsideHeightCss(4), 226.f);
	TestEqual(TEXT("6 lines: 270"), InsideHeightCss(6), 270.f);

	// The window at every step, both tabs, one to five requirement lines.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		D.SetScreen(FIntPoint(Px(1600.f, Step), Px(1000.f, Step)), Step);
		for (int32 Tab = 0; Tab < 2; ++Tab)
		{
			for (int32 Lines = 1; Lines <= 5; ++Lines)
			{
				const FString Case = FString::Printf(TEXT("%s %s, %d lines"), *At, Tab ? TEXT("Maintenance") : TEXT("Buy"), Lines);
				PersonalUIHouse::Reset();
				PersonalUIWindows::CloseAll();
				W.H.Lord = 0x7A000001;
				W.Buy(Lines, 300000);
				W.H.bRentTab = Tab == 1;
				W.H.Items = {int32(0x80000301), int32(0x80000303)};
				W.H.Selected = 0;
				PersonalUIHouse::Tick(0.f);
				const TSharedPtr<SPersonalUIHouse> C = Window();
				if (!TestTrue(Case + TEXT(": open"), IsOpen() && C.IsValid()))
				{
					continue;
				}
				C->SlatePrepass(1.f);
				TestEqual(Case + TEXT(": the text lines (owner and requirements)"), C->NumLinesShown(), Lines + 1);
				TestEqual(Case + TEXT(": the inside"), D.InsidePx(WindowId), InsidePx(Step, Lines + 1));
				TestEqual(Case + TEXT(": the vendor's width"), InsidePx(Step, Lines + 1).X, 2 * Px(14.f, Step) + SPersonalUIServerRow::WidthPxForSlots(SlotsShown, Step));
				TestEqual(Case + TEXT(": the last line's text"), C->GetLineShown(Lines), RequirementLine(W.H.Lines[Lines - 1])[0].Text + RequirementLine(W.H.Lines[Lines - 1])[1].Text);
				TestTrue(Case + TEXT(": the payment button's label"), C->GetButton(Tab ? TEXT("Pay Maintenance") : TEXT("Buy House")).IsValid());
				TestEqual(Case + TEXT(": two items in the row"), C->GetRow().IsValid() ? int32(C->GetRow()->FindSlot(int32(0x80000303)).IsValid()) : 0, 1);
			}
		}
	}
	PersonalUIScale::SetTestStep(100);
	D.SetScreen(FIntPoint(1600, 1000), 100);

	// The presses are retail's steps.
	PersonalUIHouse::Reset();
	W.H.Lord = 0x7A000001;
	W.Buy(3, 300000);
	W.H.Items = {int32(0x80000301), int32(0x80000302), int32(0x80000303), int32(0x80000304)};
	W.H.Selected = 0;
	PersonalUIHouse::Tick(0.f);
	W.Acts.Reset();
	Press(TEXT("Clear Item"));
	TestEqual(TEXT("Clear Item with nothing selected: nothing"), W.Acts.Num(), 0);
	ItemClicked(int32(0x80000302));
	TestEqual(TEXT("a click selects (retail's slot click)"), W.H.Selected, int32(0x80000302));
	Press(TEXT("Clear Item"));
	TestTrue(TEXT("Clear Item: the selected item out of the row"), !W.H.Items.Contains(int32(0x80000302)) && W.H.Items.Num() == 3);
	ItemDoubleClicked(int32(0x80000304));
	TestTrue(TEXT("a double click: out of the row (retail's)"), !W.H.Items.Contains(int32(0x80000304)));
	{
		PersonalUIBackpack::FDropTarget Ground;
		Ground.Kind = PersonalUIBackpack::EDropKind::Ground;
		RowItemDropped(int32(0x80000303), Ground);
		TestTrue(TEXT("dragged out of the row and let go elsewhere: out of the row"), !W.H.Items.Contains(int32(0x80000303)));
		PersonalUIBackpack::FDropTarget Self;
		Self.Kind = PersonalUIBackpack::EDropKind::Retail;
		Self.RetailKind = PersonalUIBackpack::ERetailKind::House;
		Self.bOwnWindow = true;
		RowItemDropped(int32(0x80000301), Self);
		TestTrue(TEXT("let go on the window itself: stays"), W.H.Items.Contains(int32(0x80000301)));
	}
	Press(TEXT("Clear List"));
	TestEqual(TEXT("Clear List: the row empty"), W.H.Items.Num(), 0);
	W.Acts.Reset();
	Press(TEXT("Buy House"));
	TestEqual(TEXT("Buy House: retail's payment step"), W.Acts, TArray<FString>({ActText(EHouseAct::Pay)}));
	W.H.bCanPay = false;
	W.Acts.Reset();
	Press(TEXT("Buy House"));
	TestEqual(TEXT("Buy House not available: nothing"), W.Acts.Num(), 0);
	// The tabs: retail's tab step; not taken while a split waits or the question is open.
	PickTab(1);
	TestTrue(TEXT("Maintenance tab"), W.H.bRentTab);
	W.H.bQuestion = true;
	PickTab(0);
	TestTrue(TEXT("the question open: the tab change waits"), W.H.bRentTab);
	W.H.bQuestion = false;
	W.H.bSplitting = true;
	PickTab(0);
	TestTrue(TEXT("a split waits: the tab change waits"), W.H.bRentTab);
	W.H.bSplitting = false;
	PickTab(0);
	TestFalse(TEXT("Buy tab again"), W.H.bRentTab);
	// The owner's name cut with an ellipsis, whole in the tooltip.
	{
		W.Maintenance(0, false);
		W.H.OwnerName = TEXT("An unusually long house owner's character name that goes on and on and on and on and on and on");
		PersonalUIHouse::Tick(0.f);
		const TSharedPtr<SPersonalUIHouse> C = Window();
		TestTrue(TEXT("a long owner name: cut, whole in the tooltip"), C && C->IsOwnerCut() && C->GetLineShown(0).EndsWith(TEXT("\x2026"))
			&& C->GetOwnerTip() == TEXT("Owner: ") + W.H.OwnerName);
		W.H.OwnerName = TEXT("+Gvbz");
		PersonalUIHouse::Tick(0.f);
		TestTrue(TEXT("a short name: not cut"), Window() && !Window()->IsOwnerCut() && Window()->GetLineShown(0) == TEXT("Owner: +Gvbz"));
	}
	// The window's colors as drawn.
	{
		W.Buy(3, 0);
		W.H.Lines[1].Given = 1;
		PersonalUIHouse::Tick(0.f);
		const TSharedPtr<SPersonalUIHouse> C = Window();
		TestTrue(TEXT("drawn: 0 yellow, 1 / 1 green"), C && SameColor(C->GetLineColors(1)[0], ShortColor()) && SameColor(C->GetLineColors(2)[0], EnoughColor()));
	}
	// Closing: retail closes it (walking away, another window, the server): the window follows; its own Close is retail's close.
	W.H.Lord = 0;
	PersonalUIHouse::Tick(0.f);
	TestFalse(TEXT("retail closed: the window closes"), IsOpen() || PersonalUIWindows::IsOpen(WindowId));
	W.H.Lord = 0x7A000001;
	PersonalUIHouse::Tick(0.f);
	W.Acts.Reset();
	CloseByPlayer(TEXT("test"));
	TestTrue(TEXT("Close: retail's close"), W.Acts.Contains(ActText(EHouseAct::Close)) && !PersonalUIWindows::IsOpen(WindowId));
	// The window's spec: the vendor's (snaps, not sizable, its first place).
	const FPersonalUIWindowSpec Spec = MakeSpec();
	TestTrue(TEXT("the vendor's spec: snaps, not sizable, at 0.5, 0.72"), Spec.bSnaps && Spec.Resize == EPersonalUIResize::None && Spec.DefaultPlace == FVector2D(0.5, 0.72));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Drops on the House window and the two questions

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHousingDropsTest, "ACE.Personal.UI.Housing.Drops",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHousingDropsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpack;
	FPersonalUIBackpackSnapshot S;
	S.bValid = true;
	S.PlayerGuid = 0x50000001;
	FPersonalUIBackpackPack Main;
	Main.Guid = 0x50000001;
	Main.bMain = true;
	Main.Slots = 102;
	FPersonalUIBackpackItem Note, Stack;
	Note.Guid = 0x80000101;
	Stack.Guid = 0x80000102;
	Stack.Count = 25000;
	Main.Items = {Note, Stack};
	FPersonalUIBackpackPack Side;
	Side.Guid = 0x80000200;
	Side.Slots = 24;
	FPersonalUIBackpackItem C1, C2, C3;
	C1.Guid = 0x80000201;
	C2.Guid = 0x80000202;
	C3.Guid = 0x80000203;
	Side.Items = {C1, C2, C3};
	S.Packs = {Main, Side};
	FDropTarget House;
	House.Kind = EDropKind::Retail;
	House.RetailKind = ERetailKind::House;
	House.bOwnWindow = true;
	FOpenPacks State;
	State.SetCharacter(FOpenPacks::Key(TEXT("Test Server"), TEXT("Test")));
	FItemFacts Facts;
	// The house needs everything but C3 (retail's CanStageHousePayment).
	Facts.HouseTakes = [](int32 Item) { return Item != 0x80000203; };

	const FDropPlan One = PlanDrop(S, {int32(Note.Guid)}, House, Facts);
	TestTrue(TEXT("one item: given by own steps (retail's staging)"), One.Steps.Num() == 1 && One.Steps[0].Kind == EStepKind::HouseAdd && One.Series == ESeries::House);
	const FDropPlan Several = PlanDrop(S, {int32(Note.Guid), int32(C1.Guid), int32(C3.Guid)}, House, Facts);
	TestTrue(TEXT("several selected: each the house takes, one step each"), Several.Steps.Num() == 2 && Several.Steps[1].Item == C1.Guid);
	TestEqual(TEXT("an item the house does not take: nothing (the cursor: does not fit)"), PlanDrop(S, {int32(C3.Guid)}, House, Facts).Steps.Num(), 0);
	const FDropPlan Part = PlanDrop(S, {int32(Stack.Guid)}, House, Facts, 4000);
	TestTrue(TEXT("part of a stack (the split box): one step with the amount (retail's split first)"), Part.Steps.Num() == 1 && Part.Steps[0].Kind == EStepKind::HouseAdd && Part.Steps[0].Amount == 4000);
	const FPackDropPlan Pack = PlanPackDrop(S, State, Side.Guid, House, FItemFacts());
	TestTrue(TEXT("a pack: its items one at a time"), Pack.Kind == EPackDrop::Contents && Pack.Plan.Steps.Num() == 3 && Pack.Plan.Steps[0].Kind == EStepKind::HouseAdd);
	State.SetItemProtected(C2.Guid, true);
	const FPackDropPlan Protected = PlanPackDrop(S, State, Side.Guid, House, FItemFacts());
	TestTrue(TEXT("a pack with a protected item: the protected item left out (5.2)"), Protected.Plan.Steps.Num() == 2 && !Protected.Plan.Steps.ContainsByPredicate([&C2](const FStep& St) { return St.Item == C2.Guid; }));
	TestEqual(TEXT("a protected item dragged by itself: it goes in"), PlanDrop(S, {int32(C2.Guid)}, House, FItemFacts()).Steps.Num(), 1);
	State.SetPackProtected(Side.Guid, true);
	TestEqual(TEXT("a protected pack: nothing"), PlanPackDrop(S, State, Side.Guid, House, FItemFacts()).Kind, EPackDrop::None);
	TestEqual(TEXT("the series' words"), FString(SeriesVerb(ESeries::House)), FString(TEXT("Adding Items")));

	// The questions (standards 3.9): retail's local confirmation, its words, with a title and their own buttons.
	using namespace PersonalUIServerQuestions;
	const FPersonalUIConfirmForm BuyForm = ConfirmationForm(HouseBuyText());
	TestTrue(TEXT("buy: the title Buy House"), BuyForm.Title == TEXT("Buy House"));
	TestEqual(TEXT("buy: the text"), BuyForm.Text, FString(TEXT("When you buy a landscape house like this one, you are restricted from buying another for 30 days. Are you sure you want to buy this house?")));
	TestEqual(TEXT("buy: Buy House at the left, Cancel at the right"), BuyForm.ShownButtons(), TArray<FString>({TEXT("Buy House"), TEXT("Cancel")}));
	TestEqual(TEXT("buy: Escape answers Cancel"), BuyForm.Cancel, FString(TEXT("Cancel")));
	const FPersonalUIConfirmForm RentForm = ConfirmationForm(HouseMaintenanceText());
	TestTrue(TEXT("maintenance: the title and the text"), RentForm.Title == TEXT("Pay Maintenance") && RentForm.Text == TEXT("You are paying maintenance on someone else's house. Are you sure you wish to continue?"));
	TestEqual(TEXT("maintenance: Pay Maintenance and Cancel"), RentForm.ShownButtons(), TArray<FString>({TEXT("Pay Maintenance"), TEXT("Cancel")}));
	TestTrue(TEXT("another server question keeps Yes and No"), ConfirmationForm(TEXT("Something else?")).Buttons == TArray<FString>({TEXT("Yes"), TEXT("No")}));
	{
		FString Got;
		const TSharedRef<SPersonalUIConfirm> Q = SNew(SPersonalUIConfirm).Form(BuyForm).OnAnswer(FOnPersonalUIConfirmAnswer::CreateLambda([&Got](const FString& B) { Got = B; }));
		Q->AnswerCancel(TEXT("escape"));
		TestEqual(TEXT("the window: Escape answers Cancel"), Got, FString(TEXT("Cancel")));
		Q->Answer(TEXT("Buy House"));
		TestEqual(TEXT("the window: Buy House"), Got, FString(TEXT("Buy House")));
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The pictures

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHousingWindowPicturesTest, "ACE.Personal.UI.Housing.WindowPictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHousingWindowPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHousingTests;
	using namespace PersonalUIChatTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FDesk Desk(TEXT("HousingWindowPictures"));
	FHouseWorld W;
	const PersonalUIHouse::FSource Src = W.Source();
	PersonalUIHouse::SetSourceForTests(&Src);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	ON_SCOPE_EXIT
	{
		PersonalUIHouse::SetSourceForTests(nullptr);
		PersonalUIHouse::Reset();
		PersonalUIWindows::CloseAll();
		PersonalUIScale::SetTestStep(0);
	};
	const FString Out = PictureDir() / TEXT("Housing");
	TArray<FString> Made;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Px(1400.f, Step), Px(1100.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		D.Options.bUiLocked = false;
		D.Options.bSnap = false;
		const int32 M = Px(20.f, Step);
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[DeskRoot()];
		const auto Save = [&](const FString& Name, const FIntRect& Rect)
		{
			Render(Root, Screen);
			const FPicture Picture = Render(Root, Screen);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *Name), Crop(Picture, FIntRect(Rect.Min - FIntPoint(M, M), Rect.Max + FIntPoint(M, M))));
			Made.Add(FString::Printf(TEXT("%d/%s"), Step, *Name));
		};
		// The House window in the mock-up's four states.
		struct FState { const TCHAR* Name; TFunction<void()> Set; };
		const FState States[] = {
			{TEXT("House_Window_Buy"), [&] { W.Buy(3, 0); W.H.Items.Reset(); W.H.Selected = 0; }},
			{TEXT("House_Window_Buy_Ready"), [&] { W.Buy(3, 300000); W.H.Items = {int32(0x80000301), int32(0x80000302), int32(0x80000303), int32(0x80000304)}; W.H.Selected = 0; }},
			{TEXT("House_Window_Maintenance"), [&] { W.Maintenance(30000, true); W.H.Items = {int32(0x80000302)}; W.H.Selected = 0; }},
			{TEXT("House_Window_Maintenance_Paid"), [&] { W.Maintenance(30000, false); W.H.Items.Reset(); W.H.Selected = 0; }},
		};
		for (const FState& St : States)
		{
			PersonalUIHouse::Reset();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Forget(PersonalUIHouse::WindowId);
			W.H.Lord = 0x7A000001;
			St.Set();
			PersonalUIHouse::Tick(0.f);
			D.MoveTo(PersonalUIHouse::WindowId, FIntPoint(Px(40.f, Step), Px(40.f, Step)));
			TestTrue(At + TEXT(": the House window shows: ") + St.Name, PersonalUIWindows::IsOpen(PersonalUIHouse::WindowId));
			Save(St.Name, D.Rect(PersonalUIHouse::WindowId));
		}
		PersonalUIHouse::Reset();
		PersonalUIWindows::CloseAll();

		// The two questions.
		for (const bool bBuy : {true, false})
		{
			const TSharedRef<SPersonalUIConfirm> Q = SNew(SPersonalUIConfirm).Form(PersonalUIServerQuestions::HouseForm(bBuy));
			const FIntPoint Size = FIntPoint(FMath::CeilToInt(Q->GetDesiredSize().X), FMath::CeilToInt(Q->GetDesiredSize().Y));
			Q->SlatePrepass(1.f);
			const FVector2D Want = Q->GetDesiredSize();
			const FIntPoint QSize(FMath::Max(Size.X, FMath::CeilToInt(Want.X)), FMath::Max(Size.Y, FMath::CeilToInt(Want.Y)));
			const FIntPoint Canvas = QSize + FIntPoint(2 * M, 2 * M);
			const TSharedRef<SWidget> QRoot = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SPersonalUIScaler)[Q]];
			Render(QRoot, Canvas);
			const FPicture Picture = Render(QRoot, Canvas);
			const FString Name = bBuy ? TEXT("House_Question_Buy") : TEXT("House_Question_Maintenance");
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, *Name), Picture);
			Made.Add(FString::Printf(TEXT("%d/%s"), Step, *Name));
		}

	}
	AddInfo(FString::Printf(TEXT("House window pictures (%d): %s"), Made.Num(), *FString::Join(Made, TEXT(", "))));
	return true;
}

#endif
