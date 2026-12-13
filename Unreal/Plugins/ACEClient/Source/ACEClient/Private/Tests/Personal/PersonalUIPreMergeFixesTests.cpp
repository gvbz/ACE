#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Engine/GameInstance.h"
#include "Layout/Children.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Text/STextBlock.h"
#include "ACEDatSubsystem.h"
#include "ACETypes.h"
#include "ACEMouseCursorWidget.h"
#include "Tests/ACETestDatDirectory.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAmountWindow.h"
#include "Personal/UI/PersonalUIBarber.h"
#include "Personal/UI/PersonalUIDatArt.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerRow.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISplitWindow.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIVendor.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, fixes before the merge (2026-12-01, after gvbz's in-game check of a6b6edc75): the vendor's amount box (its own piece
 * over the windows, closed when its amount is used, none on the Buying page), the vendor's selection (nothing built, the row's scroll
 * position kept), the vendor's width (whole slots), the barber's shade drag, the tooltips' place and their one standard. No client and
 * no renderer; the barber test reads the retail DAT files.
 */
namespace PersonalUIPreMergeFixesTests
{
	using FRetailVendor = FPersonalNewInterface::FRetailVendor;
	using EVendorAct = FPersonalNewInterface::EVendorAct;

	int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	struct FDeskFixture
	{
		explicit FDeskFixture(const TCHAR* Name)
		{
			PersonalUIWindows::SetSavePathForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / (FString(Name) + TEXT(".windows.json")));
			FPersonalUIStyle::SetDataDirForTests(FString());
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
		}
		~FDeskFixture()
		{
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIWindows::SetSavePathForTests(FString());
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
		}
	};

	/** A made-up vendor: forty stock items (more than the row shows), every act recorded. Odd items stack to 50. */
	struct FVendorWorld
	{
		FRetailVendor V;
		TMap<int32, FACEWorldObject> Objects;
		TArray<FString> Acts;
		static constexpr int32 First = 0x7D000001;

		FVendorWorld()
		{
			V.Vendor = 0x7C000001;
			V.Filter = 1;
			V.Filters = {1, 10};
			V.SellRate = 1.f;
			V.BuyRate = 1.f;
			V.Funds = 100000;
			V.Pyreals = 100000;
			for (int32 I = 0; I < 40; ++I)
			{
				Add(First + I, *FString::Printf(TEXT("Thing %02d"), I + 1), 10 * (I + 1));
				V.Stock.Add(First + I);
			}
			Add(0x80000101, TEXT("Wand"), 200);
			Add(0x80000102, TEXT("Staff"), 300);
		}
		void Add(int32 Guid, const TCHAR* Name, int32 Value)
		{
			FACEWorldObject O;
			O.Guid = Guid;
			O.Name = Name;
			O.StackSize = 1;
			O.Value = Value;
			O.ItemType = 0x2000;
			Objects.Add(Guid, O);
		}
		/** Selects an item as retail's click does: the amount starts at one; a stackable one has a limit of 50. */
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

	TSharedPtr<SPersonalUIVendor> VendorContent()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(PersonalUIVendor::WindowId);
		return Frame ? SPersonalUIVendor::FindIn(Frame->GetContent()) : nullptr;
	}

	/** Whether a widget is somewhere inside another one. */
	bool IsInside(const TSharedPtr<SWidget>& Root, const TSharedPtr<SWidget>& Wanted, int32 Depth = 0)
	{
		if (!Root || !Wanted || Depth > 40)
		{
			return false;
		}
		if (Root == Wanted)
		{
			return true;
		}
		FChildren* Children = Root->GetAllChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (IsInside(Children->GetChildAt(I), Wanted, Depth + 1))
			{
				return true;
			}
		}
		return false;
	}

	void TextBlocks(const TSharedRef<SWidget>& Root, TArray<TSharedRef<STextBlock>>& Out, int32 Depth = 0)
	{
		static const FName Text(TEXT("STextBlock"));
		if (Root->GetType() == Text)
		{
			Out.Add(StaticCastSharedRef<STextBlock>(Root));
		}
		FChildren* Children = Root->GetAllChildren();
		for (int32 I = 0; Children && Depth < 40 && I < Children->Num(); ++I)
		{
			TextBlocks(Children->GetChildAt(I), Out, Depth + 1);
		}
	}

	/** A widget's desired size in pixels at the step. */
	FIntPoint DesiredPx(const TSharedRef<SWidget>& Widget)
	{
		Widget->SlatePrepass(1.f);
		const FVector2D D = FVector2D(Widget->GetDesiredSize()) * double(PersonalUIScale::Factor());
		return FIntPoint(FMath::RoundToInt(D.X), FMath::RoundToInt(D.Y));
	}

	/** A cursor widget as the client's (UACEMouseCursorWidget): twice the picture's size, the picture in its lower right quarter less the hot spot. */
	TSharedRef<SWidget> CursorLike(FVector2D Picture, FVector2D Hot)
	{
		static FSlateBrush Brush;
		return SNew(SBox).WidthOverride(float(Picture.X * 2.0)).HeightOverride(float(Picture.Y * 2.0))
			[
				SNew(SConstraintCanvas)
				+ SConstraintCanvas::Slot().Anchors(FAnchors(0.f, 0.f)).Alignment(FVector2D::ZeroVector)
					.Offset(FMargin(float(Picture.X - Hot.X), float(Picture.Y - Hot.Y), float(Picture.X), float(Picture.Y)))
				[
					SNew(SImage).Image(&Brush)
				]
			];
	}
}

// Step 2: the amount box is its own piece over the windows (not inside the vendor window, whose frame is drawn over its content), under
// the item's slot by the split window's rule; it follows the slot without being made again and goes with the window.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeFixesAmountBoxTest, "ACE.Personal.UI.PreMergeFixes.AmountBoxOnTop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeFixesAmountBoxTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPreMergeFixesTests;
	using namespace PersonalUIVendor;
	FDeskFixture Fixture(TEXT("PreMergeFixesAmountBox"));
	FVendorWorld W;
	W.Select(FVendorWorld::First + 1, true);
	const FSource Src = W.Source();
	SetSourceForTests(&Src);
	const FIntPoint Screen(1920, 1080);
	PersonalUIAmountWindow::SetScreenForTests(Screen);
	ON_SCOPE_EXIT { SetSourceForTests(nullptr); PersonalUIVendor::Reset(); PersonalUIAmountWindow::Reset(); };
	PersonalUIVendor::Reset();
	PersonalUIVendor::Tick(0.f);
	const TSharedPtr<SPersonalUIVendor> V = VendorContent();
	if (!TestTrue(TEXT("the vendor window"), V.IsValid()))
	{
		return false;
	}
	TestFalse(TEXT("no box before the item's slot is known"), PersonalUIAmountWindow::IsShown());
	// After-merge build 1: the box opens only from a click on the item.
	ItemClicked(FVendorWorld::First + 1);
	const FSlateRect Slot(300.f, 400.f, 340.f, 440.f);
	V->SetSlotRectForTests(Slot);
	V->PlaceAmountBox();
	const TSharedPtr<SPersonalUIAmountBox> Box = V->GetAmountBox();
	TestTrue(TEXT("the amount box for the stackable item"), Box.IsValid());
	TestTrue(TEXT("shown as its own piece"), PersonalUIAmountWindow::IsShown() && PersonalUIAmountWindow::Piece() == Box);
	const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId);
	TestFalse(TEXT("not a part of the vendor window (its frame is drawn over its content)"), IsInside(Frame, Box));
	TestTrue(TEXT("a part of the piece over the windows"), IsInside(PersonalUIAmountWindow::Host(), Box));
	const FIntPoint Size = SPersonalUIAmountBox::SizePx(100);
	TestEqual(TEXT("its size: the split box's, 294 by 63"), Size, FIntPoint(294, 63));
	const FIntPoint Under = PersonalUISplitWindow::PlacePx(FIntRect(300, 400, 340, 440), Size, Screen, 100);
	TestEqual(TEXT("the split window's place: 4 under the slot, on its left edge"), Under, FIntPoint(300, 444));
	const FSlateRect R = PersonalUIAmountWindow::RectAbsolute();
	TestTrue(TEXT("placed there, whole"), R.Left == 300.f && R.Top == 444.f && R.Right == 300.f + Size.X && R.Bottom == 444.f + Size.Y);
	// The window moved or the row scrolled: the box follows; it is the same box.
	const FSlateRect Moved(520.f, 610.f, 560.f, 650.f);
	V->SetSlotRectForTests(Moved);
	V->PlaceAmountBox();
	TestTrue(TEXT("the slot moved: the same box"), V->GetAmountBox() == Box && PersonalUIAmountWindow::Piece() == Box);
	TestTrue(TEXT("the slot moved: the box under it"), PersonalUIAmountWindow::RectAbsolute().Left == 520.f && PersonalUIAmountWindow::RectAbsolute().Top == 654.f);
	// No room under the item: above it. Near the right edge: moved in.
	V->SetSlotRectForTests(FSlateRect(1800.f, 1030.f, 1840.f, 1070.f));
	V->PlaceAmountBox();
	const FSlateRect Edge = PersonalUIAmountWindow::RectAbsolute();
	TestTrue(TEXT("at the screen's bottom right: above the slot and whole on screen"), Edge.Bottom == 1026.f && Edge.Right == 1920.f);
	// A new amount and a build of the window leave the box as it is.
	W.V.Amount = 7;
	PersonalUIVendor::Tick(0.f);
	V->Refresh(true);
	V->PlaceAmountBox();
	TestTrue(TEXT("a build of the window: the same box"), V->GetAmountBox() == Box && PersonalUIAmountWindow::Piece() == Box);
	TestEqual(TEXT("the box follows the amount"), Box->GetValue(), 7);
	// An item that does not stack: no box.
	W.Select(FVendorWorld::First + 2, false);
	PersonalUIVendor::Tick(0.f);
	V->PlaceAmountBox();
	TestFalse(TEXT("an item bought one at a time: no box"), PersonalUIAmountWindow::IsShown() || V->GetAmountBox().IsValid());
	// The window closes: the box goes with it.
	W.Select(FVendorWorld::First + 1, true);
	ItemClicked(FVendorWorld::First + 1);
	PersonalUIVendor::Tick(0.f);
	V->PlaceAmountBox();
	TestTrue(TEXT("shown again"), PersonalUIAmountWindow::IsShown());
	CloseByPlayer(TEXT("test"));
	TestFalse(TEXT("the window closed: no box"), PersonalUIAmountWindow::IsShown());
	return true;
}

// Steps 3 and 4: the box closes when its amount is used (Buy, Add to List, the double click that buys) and opens again with a click on
// the item; the Buying page has no box and Clear Item still works there.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeFixesAmountUsedTest, "ACE.Personal.UI.PreMergeFixes.AmountBoxCloses",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeFixesAmountUsedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPreMergeFixesTests;
	using namespace PersonalUIVendor;
	FDeskFixture Fixture(TEXT("PreMergeFixesAmountUsed"));
	FVendorWorld W;
	const int32 Item = FVendorWorld::First + 1, Other = FVendorWorld::First + 3;
	W.Select(Item, true);
	const FSource Src = W.Source();
	SetSourceForTests(&Src);
	PersonalUIAmountWindow::SetScreenForTests(FIntPoint(1920, 1080));
	ON_SCOPE_EXIT { SetSourceForTests(nullptr); PersonalUIVendor::Reset(); PersonalUIAmountWindow::Reset(); };
	PersonalUIVendor::Reset();
	PersonalUIVendor::Tick(0.f);
	const TSharedPtr<SPersonalUIVendor> V = VendorContent();
	if (!TestTrue(TEXT("the vendor window"), V.IsValid()))
	{
		return false;
	}
	V->SetSlotRectForTests(FSlateRect(300.f, 400.f, 340.f, 440.f));
	auto Frame = [&]
	{
		PersonalUIVendor::Tick(0.f);
		V->PlaceAmountBox();
	};
	auto IsOpenFor = [&](int32 Guid)
	{
		return PersonalUIAmountWindow::IsShown() && V->GetAmountBox().IsValid() && PersonalUIAmountWindow::Piece() == V->GetAmountBox() && W.V.Selected == Guid;
	};
	// After-merge build 1: the box opens only from a click on the item.
	ItemClicked(Item);
	Frame();
	TestTrue(TEXT("Items: the box for the clicked stackable item"), IsOpenFor(Item));
	// Buy.
	W.Acts.Reset();
	Press(TEXT("Buy"));
	TestEqual(TEXT("Buy: retail's buy"), W.Acts, TArray<FString>({ActText(EVendorAct::Buy)}));
	TestFalse(TEXT("Buy: the box closed at once"), PersonalUIAmountWindow::IsShown() || V->GetAmountBox().IsValid());
	TestEqual(TEXT("Buy: closed for that item"), V->GetAmountClosedFor(), Item);
	Frame();
	Frame();
	TestFalse(TEXT("Buy: it stays closed (the item is still selected)"), PersonalUIAmountWindow::IsShown());
	// A click on the item opens it again.
	ItemClicked(Item);
	Frame();
	TestTrue(TEXT("a click on the item: the box again"), IsOpenFor(Item));
	// Add to List.
	W.Acts.Reset();
	Press(TEXT("Add to List"));
	TestEqual(TEXT("Add to List: retail's step"), W.Acts, TArray<FString>({ActText(EVendorAct::AddToList)}));
	TestFalse(TEXT("Add to List: the box closed at once"), PersonalUIAmountWindow::IsShown() || V->GetAmountBox().IsValid());
	Frame();
	TestFalse(TEXT("Add to List: it stays closed"), PersonalUIAmountWindow::IsShown());
	// Another stackable item: its box.
	W.Select(Other, true);
	ItemClicked(Other);
	Frame();
	TestTrue(TEXT("another item: its box"), IsOpenFor(Other));
	// The double click that buys: the amount is used.
	ItemDoubleClicked(Other);
	TestFalse(TEXT("double click (buys): the box closed"), PersonalUIAmountWindow::IsShown());
	Frame();
	TestFalse(TEXT("double click: it stays closed"), PersonalUIAmountWindow::IsShown());
	// A button that is not available uses no amount: the box stays.
	W.Select(Item, true);
	ItemClicked(Item);
	Frame();
	TestTrue(TEXT("the first item again: its box"), IsOpenFor(Item));
	W.V.Stock.Remove(Item);
	W.Acts.Reset();
	Press(TEXT("Buy"));
	TestEqual(TEXT("Buy not available: nothing sent"), W.Acts.Num(), 0);
	W.V.Stock.Insert(Item, 1);
	// Step 4: the Buying page has no box; selecting a row for Clear Item still works.
	W.V.Page = 1;
	W.V.Buy = {{5, Item}, {3, Other}};
	W.V.Selected = Other;
	W.V.Amount = 3;
	W.V.AmountMax = 3;
	Frame();
	TestFalse(TEXT("Buying: no amount box for the selected row"), PersonalUIAmountWindow::IsShown() || V->GetAmountBox().IsValid());
	ItemClicked(Item);
	W.V.Selected = Item;
	W.V.Amount = 5;
	W.V.AmountMax = 5;
	Frame();
	TestFalse(TEXT("Buying: a click on a row opens no amount box"), PersonalUIAmountWindow::IsShown() || V->GetAmountBox().IsValid());
	TestTrue(TEXT("Buying: Clear Item can be used for the selected row"), V->CanPress(TEXT("Clear Item")));
	W.Acts.Reset();
	Press(TEXT("Clear Item"));
	TestEqual(TEXT("Buying: Clear Item is retail's"), W.Acts, TArray<FString>({ActText(EVendorAct::ClearItem)}));
	// Selling: none either (as before).
	W.V.Page = 2;
	W.V.Sell = {{1, 0x80000101}};
	W.V.SellSelected = 0x80000101;
	Frame();
	TestFalse(TEXT("Selling: no amount box"), PersonalUIAmountWindow::IsShown());
	// Back on Items with a stackable item selected: the box.
	W.V.Page = 0;
	W.Select(Other, true);
	ItemClicked(Other);
	Frame();
	TestTrue(TEXT("Items again: the box"), IsOpenFor(Other));
	return true;
}

// Step 5: a click on an item builds nothing. The name, the price and the buttons are set in place; the item row is the same object and
// keeps its scroll position, also through a new amount and through a build of the same list (the funds changed).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeFixesSelectionTest, "ACE.Personal.UI.PreMergeFixes.VendorSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeFixesSelectionTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPreMergeFixesTests;
	using namespace PersonalUIVendor;
	FDeskFixture Fixture(TEXT("PreMergeFixesSelection"));
	FVendorWorld W;
	const FSource Src = W.Source();
	SetSourceForTests(&Src);
	ON_SCOPE_EXIT { SetSourceForTests(nullptr); PersonalUIVendor::Reset(); PersonalUIAmountWindow::Reset(); };
	PersonalUIVendor::Reset();
	PersonalUIVendor::Tick(0.f);
	const TSharedPtr<SPersonalUIVendor> V = VendorContent();
	if (!TestTrue(TEXT("the vendor window"), V.IsValid()))
	{
		return false;
	}
	const TSharedPtr<SPersonalUIServerRow> Row = V->GetRow();
	const TSharedPtr<SPersonalUIButton> Buy = V->GetButton(TEXT("Buy"));
	const TSharedPtr<SWidget> Name = V->GetText(TEXT("name")), Cost = V->GetText(TEXT("cost"));
	const TSharedPtr<SPersonalUISelect> Category = V->GetCategory();
	TestTrue(TEXT("the window's pieces"), Row && Buy && Name && Cost && Category);
	if (!Row)
	{
		return false;
	}
	TestEqual(TEXT("forty items in the row"), Row->NumSlots(), 40);
	TestTrue(TEXT("the row scrolls"), Row->GetContentPx() > Row->GetViewPx());
	TestEqual(TEXT("nothing selected: no name"), V->GetNameShown(), FString());
	TestEqual(TEXT("nothing selected: no price"), V->GetCostShown(), FString());
	TestFalse(TEXT("nothing selected: Buy not available"), V->CanPress(TEXT("Buy")) || V->CanPress(TEXT("Add to List")));
	// Scrolled to the right, then clicks on items along the row.
	Row->SetOffsetPx(float(12 * Css(42.f, 100)));
	const float Offset = Row->GetOffsetPx();
	TestTrue(TEXT("scrolled"), Offset > 0.f);
	const int32 Built = V->GetBuildCount();
	int32 Updates = V->GetSelectionUpdates();
	for (const int32 Index : {14, 15, 30, 13, 14, 39})
	{
		const int32 Guid = FVendorWorld::First + Index;
		ItemClicked(Guid);
		W.Select(Guid, Index % 2 == 1);
		PersonalUIVendor::Tick(0.f);
		const FString At = FString::Printf(TEXT("item %d: "), Index + 1);
		TestEqual(At + TEXT("the window was not built again"), V->GetBuildCount(), Built);
		TestEqual(At + TEXT("the selection was set in place once"), V->GetSelectionUpdates(), ++Updates);
		TestTrue(At + TEXT("the same row, button, texts and drop-down"), V->GetRow() == Row && V->GetButton(TEXT("Buy")) == Buy && V->GetText(TEXT("name")) == Name
			&& V->GetText(TEXT("cost")) == Cost && V->GetCategory() == Category);
		TestEqual(At + TEXT("the scroll position stays"), Row->GetOffsetPx(), Offset);
		TestEqual(At + TEXT("the name shown"), V->GetNameShown(), FString::Printf(TEXT("Thing %02d"), Index + 1));
		TestEqual(At + TEXT("the price shown"), V->GetCostShown(), FString::Join(TextsFor(W.V, Src.Object).CostParts, TEXT("")));
		TestTrue(At + TEXT("Buy and Add to List available"), V->CanPress(TEXT("Buy")) && V->CanPress(TEXT("Add to List")));
		// The same selection again: nothing.
		PersonalUIVendor::Tick(0.f);
		TestEqual(At + TEXT("the same selection sets nothing"), V->GetSelectionUpdates(), Updates);
	}
	// A new amount: the price in place, the scroll position stays.
	W.V.Amount = 20;
	PersonalUIVendor::Tick(0.f);
	TestEqual(TEXT("a new amount: not built"), V->GetBuildCount(), Built);
	TestEqual(TEXT("a new amount: the scroll position stays"), Row->GetOffsetPx(), Offset);
	TestEqual(TEXT("a new amount: its price (20 at 400)"), V->GetCostShown(), FString(TEXT("costs 8,000p (you have 100,000p)")));
	// The selection cleared (retail's Clear): empty texts, the buttons not available; still nothing built.
	W.V.Selected = 0;
	W.V.Amount = 0;
	W.V.AmountMax = 0;
	PersonalUIVendor::Tick(0.f);
	TestEqual(TEXT("selection cleared: not built"), V->GetBuildCount(), Built);
	TestTrue(TEXT("selection cleared: no name, no price"), V->GetNameShown().IsEmpty() && V->GetCostShown().IsEmpty());
	TestFalse(TEXT("selection cleared: Buy not available"), V->CanPress(TEXT("Buy")));
	// A purchase changes the funds: the page is built once, and the row (a new one) is at the same scroll position.
	W.Select(FVendorWorld::First + 14, false);
	PersonalUIVendor::Tick(0.f);
	W.V.Funds -= 150;
	PersonalUIVendor::Tick(0.f);
	TestEqual(TEXT("the funds changed: built once"), V->GetBuildCount(), Built + 1);
	TestTrue(TEXT("the funds changed: a row"), V->GetRow().IsValid());
	TestEqual(TEXT("the funds changed: the scroll position stays"), V->GetRow() ? V->GetRow()->GetOffsetPx() : -1.f, Offset);
	TestEqual(TEXT("the funds changed: the price line"), V->GetCostShown(), FString(TEXT("costs 150p (you have 99,850p)")));
	// Another category is another list: from its start.
	W.V.Filter = 10;
	PersonalUIVendor::Tick(0.f);
	TestEqual(TEXT("another category: built"), V->GetBuildCount(), Built + 2);
	TestEqual(TEXT("another category: from the start"), V->GetRow() ? V->GetRow()->GetOffsetPx() : -1.f, 0.f);
	// Selling: a selection in the list builds nothing either; Clear Item follows it.
	W.V.Page = 2;
	W.V.Sell = {{1, 0x80000101}, {1, 0x80000102}};
	W.V.SellSelected = 0;
	PersonalUIVendor::Tick(0.f);
	const int32 SellBuilt = V->GetBuildCount();
	TestFalse(TEXT("Selling, nothing selected: Clear Item not available"), V->CanPress(TEXT("Clear Item")));
	W.V.SellSelected = 0x80000102;
	PersonalUIVendor::Tick(0.f);
	TestEqual(TEXT("Selling, a row selected: not built"), V->GetBuildCount(), SellBuilt);
	TestTrue(TEXT("Selling, a row selected: Clear Item available"), V->CanPress(TEXT("Clear Item")));
	return true;
}

// Step 6: the window's inside is 14, the row of 21 whole slots, 14 across at every step, and the row shows whole slots only.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeFixesVendorWidthTest, "ACE.Personal.UI.PreMergeFixes.VendorWidth",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeFixesVendorWidthTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPreMergeFixesTests;
	using namespace PersonalUIVendor;
	FDeskFixture Fixture(TEXT("PreMergeFixesVendorWidth"));
	FVendorWorld W;
	const FSource Src = W.Source();
	SetSourceForTests(&Src);
	ON_SCOPE_EXIT { SetSourceForTests(nullptr); PersonalUIVendor::Reset(); PersonalUIAmountWindow::Reset(); };
	TestEqual(TEXT("21 whole slots"), SlotsShown, 21);
	TestEqual(TEXT("916 by 204 inside at 100% (it was 900)"), InsidePx(100), FIntPoint(916, 204));
	const FPersonalUIWindowSpec Spec = MakeSpec();
	TestTrue(TEXT("the window takes its inside from the slots"), bool(Spec.InsidePxAt));
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const int32 Pitch = Css(42.f, Step), Gap = Css(2.f, Step), Slot = PersonalUISizes::Px(PersonalUISizes::ESize::ItemSlot, Step);
		const int32 RowW = SPersonalUIServerRow::WidthPxForSlots(SlotsShown, Step);
		TestEqual(At + TEXT("the inside: 14, the row, 14"), InsidePx(Step).X, 2 * Css(14.f, Step) + RowW);
		TestTrue(At + TEXT("wider than before"), InsidePx(Step).X > Css(900.f, Step));
		if (Spec.InsidePxAt)
		{
			TestEqual(At + TEXT("the window's inside"), Spec.InsidePxAt(Step), InsidePx(Step));
		}
		PersonalUIVendor::Reset();
		PersonalUIVendor::Tick(0.f);
		const TSharedPtr<SPersonalUIVendor> V = VendorContent();
		if (!TestTrue(At + TEXT("the vendor window"), V.IsValid() && V->GetRow().IsValid()))
		{
			continue;
		}
		V->GetTabRow()->SlatePrepass(1.f);
		const int32 View = V->GetRow()->GetViewPx();
		TestEqual(At + TEXT("the row's view is 21 slots and the 20 gaps between them"), View, SlotsShown * Pitch - Gap);
		TestEqual(At + TEXT("the last slot shown ends on the view's edge"), (SlotsShown - 1) * Pitch + Slot, View);
		TestEqual(At + TEXT("the tab row is as wide as the inside"), FMath::RoundToInt(V->GetTabRow()->GetDesiredSize().X * PersonalUIScale::Factor()), InsidePx(Step).X);
		// With fewer items than that, 21 slots are drawn and nothing scrolls.
		W.V.Stock.SetNum(3);
		PersonalUIVendor::Reset();
		PersonalUIVendor::Tick(0.f);
		const TSharedPtr<SPersonalUIVendor> Few = VendorContent();
		TestTrue(At + TEXT("three items: 21 slots, nothing to scroll"), Few && Few->GetRow() && Few->GetRow()->NumSlots() == SlotsShown && Few->GetRow()->GetContentPx() == Few->GetRow()->GetViewPx());
		W.V.Stock.Reset();
		for (int32 I = 0; I < 40; ++I)
		{
			W.V.Stock.Add(FVendorWorld::First + I);
		}
	}
	return true;
}

// Step 7: a drag of the shade from one end to the other. What the preview shows (the model that is applied) changes far fewer times than
// the pointer moves, and it does change (the model follows the drag); a move that leaves the shade where it is changes nothing at all.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeFixesBarberShadeTest, "ACE.Personal.UI.PreMergeFixes.BarberShade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeFixesBarberShadeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBarber;
	auto* GI = NewObject<UGameInstance>();
	auto* Dat = NewObject<UACEDatSubsystem>(GI);
	if (!Dat->LoadDatDirectory(ACETestDatDirectory()) || !Dat->GetPortalDat())
	{
		AddInfo(TEXT("The retail DAT files are not on this computer: skipped."));
		return true;
	}
	ON_SCOPE_EXIT { Dat->Deinitialize(); };
	FEditor E;
	FString Error;
	if (!TestTrue(TEXT("the character creation data"), E.Model.Load(*Dat->GetPortalDat(), Error)))
	{
		return false;
	}
	E.Model.SelectHeritage(10);
	E.Model.SelectSex(1);
	const FACEBarberProfile Profile = E.Model.MakeBarberProfile();
	if (!TestTrue(TEXT("the barber's edit"), E.Model.RestoreBarber(Profile, 10, 1)))
	{
		return false;
	}
	E.Original = Profile;
	E.Initial = E.Model.Selection;
	E.bLoaded = true;
	// The stage's rule (UpdateStage): the model is applied when what is shown is not what was applied last.
	for (const int32 Field : {0, 4})
	{
		const TCHAR* What = Field == 0 ? TEXT("hair") : TEXT("skin");
		E.ColorField = Field;
		SetShade(E, 0.0);
		FShown Applied = ShownFor(E, false);
		TestTrue(FString::Printf(TEXT("%s: the preview's model"), What), Applied.bValid);
		// 64 css px of travel at 160% is about 102 pixels; a slow drag gives a pointer move for each, and more than one per pixel.
		const int32 Moves = 512;
		int32 Applies = 0, Dirty = 0;
		for (int32 I = 1; I <= Moves; ++I)
		{
			E.bDirty = false;
			SetShade(E, double(I) / double(Moves));
			Dirty += E.bDirty ? 1 : 0;
			const FShown Now = ShownFor(E, false);
			if (!(Now == Applied))
			{
				Applied = Now;
				++Applies;
			}
		}
		AddInfo(FString::Printf(TEXT("Barber, %s shade dragged across in %d pointer moves: the model applied %d times (before: %d times)"), What, Moves, Applies, Moves));
		TestTrue(FString::Printf(TEXT("%s: the model follows the drag (%d changes)"), What, Applies), Applies >= 2);
		TestTrue(FString::Printf(TEXT("%s: applied only when what is shown changes (%d of %d moves)"), What, Applies, Moves), Applies * 4 < Moves);
		TestEqual(FString::Printf(TEXT("%s: every new shade is noted"), What), Dirty, Moves);
		// Moves that leave the shade where it is: nothing is marked, nothing to apply.
		E.bDirty = false;
		SetShade(E, 1.0);
		SetShade(E, 1.5);
		TestFalse(FString::Printf(TEXT("%s: the same shade (and past the end) changes nothing"), What), E.bDirty);
		TestTrue(FString::Printf(TEXT("%s: the same model"), What), ShownFor(E, false) == Applied);
		// The same shade shows the same model: the end of the drag is what a single set of that shade shows.
		SetShade(E, 0.25);
		const FShown Quarter = ShownFor(E, false);
		SetShade(E, 0.9);
		SetShade(E, 0.25);
		TestTrue(FString::Printf(TEXT("%s: a shade always shows the same model"), What), ShownFor(E, false) == Quarter);
	}
	// The eyes have no shade: nothing changes.
	E.ColorField = 1;
	E.bDirty = false;
	SetShade(E, 0.3);
	TestFalse(TEXT("eyes: no shade, nothing changes"), E.bDirty);
	// Zooming out (the animation) is a change of what is shown.
	TestFalse(TEXT("the animation is part of what is shown"), ShownFor(E, true) == ShownFor(E, false));
	return true;
}

// Step 8: a tooltip opens just past the lower right corner of the cursor's picture as drawn, for every cursor size, step and screen.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeFixesTipPlaceTest, "ACE.Personal.UI.PreMergeFixes.TooltipPlace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeFixesTipPlaceTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPreMergeFixesTests;
	ON_SCOPE_EXIT { PersonalUITipPlace::SetCursorReachForTests({}); PersonalUIScale::SetTestStep(0); };
	// The cursor's picture as the client lays it out: retail's pointer is 15 by 28, its hot spot its top left.
	const FVector2D Pointer15x28(15.0, 28.0);
	TestEqual(TEXT("retail's pointer, Cursor size 100%: reaches 15 right and 28 below the pointer"),
		PersonalUITipPlace::ReachOf(CursorLike(Pointer15x28, FVector2D::ZeroVector), 1.f), Pointer15x28);
	for (const float Size : {0.5f, 1.f, 1.25f, 2.f, 3.f})
	{
		const FVector2D Picture = Pointer15x28 * double(Size);
		TestEqual(FString::Printf(TEXT("Cursor size %.0f%%: the picture's own size"), Size * 100.f), PersonalUITipPlace::ReachOf(CursorLike(Picture, FVector2D::ZeroVector), 1.f), Picture);
	}
	TestEqual(TEXT("Slate.SoftwareCursorScale 2: twice that"), PersonalUITipPlace::ReachOf(CursorLike(Pointer15x28, FVector2D::ZeroVector), 2.f), Pointer15x28 * 2.0);
	// A cursor with its hot spot inside the picture (the targeting pointers, 14,14; the move and size pointers, 16,16 of 32).
	TestEqual(TEXT("a hot spot inside the picture: only what is right of and below it"),
		PersonalUITipPlace::ReachOf(CursorLike(FVector2D(32.0, 32.0), FVector2D(14.0, 14.0)), 1.f), FVector2D(18.0, 18.0));
	// A cursor widget with no picture in it: its lower right quarter (Slate draws its middle on the pointer).
	TestEqual(TEXT("no picture: half the widget"), PersonalUITipPlace::ReachOf(SNew(SBox).WidthOverride(40.f).HeightOverride(60.f), 1.f), FVector2D(20.0, 30.0));
	// The offset: the reach and 2 css px at the step. The tooltip's top left is right of and below the picture's lower right corner.
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		PersonalUIScale::SetTestStep(Step);
		const int32 Gap = Css(PersonalUITipPlace::GapCss, Step);
		for (const float Size : {0.5f, 0.75f, 1.f, 1.5f, 2.f, 3.f})
		{
			const FString At = FString::Printf(TEXT("%d%%, Cursor size %.0f%%: "), Step, Size * 100.f);
			const FVector2D Reach = PersonalUITipPlace::ReachOf(CursorLike(Pointer15x28 * double(Size), FVector2D::ZeroVector), 1.f);
			PersonalUITipPlace::SetCursorReachForTests(Reach);
			const FVector2D Offset = PersonalUITipPlace::OffsetPx(Step);
			TestEqual(At + TEXT("the offset is the rule's"), Offset, PersonalUITipPlace::OffsetFor(Reach, Step));
			TestTrue(At + TEXT("clear of the cursor's picture"), Offset.X >= Reach.X + Gap && Offset.Y >= Reach.Y + Gap);
			TestTrue(At + TEXT("and only slightly: within a pixel of the gap"), Offset.X < Reach.X + Gap + 1.0 && Offset.Y < Reach.Y + Gap + 1.0);
			TestEqual(At + TEXT("whole pixels"), Offset, FVector2D(FMath::RoundToDouble(Offset.X), FMath::RoundToDouble(Offset.Y)));
			TestEqual(At + TEXT("the target window's tooltips use it"), PersonalUITargetToolbar::TipOffsetPx(Step), Offset);
			// On a 5120 by 1440 screen and a 1280 by 720 one: beside the pointer; at the edges moved in on that axis only.
			for (const FVector2D& ScreenSize : {FVector2D(5120.0, 1440.0), FVector2D(1280.0, 720.0)})
			{
				const FSlateRect Screen(0.f, 0.f, float(ScreenSize.X), float(ScreenSize.Y));
				const FVector2D Tip(184.0, 29.0);
				const FVector2D P(ScreenSize.X * 0.5, ScreenSize.Y * 0.5);
				TestEqual(At + TEXT("in the middle: at the offset"), PersonalUITargetToolbar::TipPlace(P, Tip, Screen, Step), P + Offset);
				const FVector2D Right = PersonalUITargetToolbar::TipPlace(FVector2D(ScreenSize.X - 20.0, P.Y), Tip, Screen, Step);
				TestTrue(At + TEXT("at the right edge: on screen and still below the cursor"), Right.X + Tip.X <= ScreenSize.X && Right.Y == P.Y + Offset.Y);
				const FVector2D Bottom = PersonalUITargetToolbar::TipPlace(FVector2D(P.X, ScreenSize.Y - 5.0), Tip, Screen, Step);
				TestTrue(At + TEXT("at the bottom edge: on screen and still right of the cursor"), Bottom.Y + Tip.Y <= ScreenSize.Y && Bottom.X == P.X + Offset.X);
			}
		}
	}
	// The old fixed place (14 by 22 css px) was inside the pointer's picture at 100%: the fault.
	TestTrue(TEXT("the old place was under the pointer's picture"), 14.0 < Pointer15x28.X && 22.0 < Pointer15x28.Y);
	PersonalUITipPlace::SetCursorReachForTests({});
	// The retail pointer's picture in the DAT (the size the client's cursor has at Cursor size 100%), when the DAT is here.
	auto* Dat = NewObject<UACEDatSubsystem>(NewObject<UGameInstance>());
	if (Dat->LoadDatDirectory(ACETestDatDirectory()) && Dat->GetTextureResolver())
	{
		PersonalUIDatArt::SetResolverForTests(Dat->GetTextureResolver());
		const FIntPoint Default = PersonalUIDatArt::SizeOf(UACEMouseCursorWidget::DefaultCursorDid), Over = PersonalUIDatArt::SizeOf(UACEMouseCursorWidget::InteractableCursorDid);
		AddInfo(FString::Printf(TEXT("Cursor: retail's pointer picture 0x%08X is %d by %d; over an object 0x%08X, %d by %d; targeting 0x%08X, %d by %d; move 0x%08X, %d by %d"),
			UACEMouseCursorWidget::DefaultCursorDid, Default.X, Default.Y, UACEMouseCursorWidget::InteractableCursorDid, Over.X, Over.Y,
			UACEMouseCursorWidget::TargetCursorDid, PersonalUIDatArt::SizeOf(UACEMouseCursorWidget::TargetCursorDid).X, PersonalUIDatArt::SizeOf(UACEMouseCursorWidget::TargetCursorDid).Y,
			UACEMouseCursorWidget::MoveCursorDid, PersonalUIDatArt::SizeOf(UACEMouseCursorWidget::MoveCursorDid).X, PersonalUIDatArt::SizeOf(UACEMouseCursorWidget::MoveCursorDid).Y));
		TestTrue(TEXT("retail's pointer picture is larger than the old fixed place"), Default.X > 14 || Default.Y > 22);
		PersonalUIDatArt::SetResolverForTests(nullptr);
		Dat->Deinitialize();
	}
	else
	{
		AddInfo(TEXT("The retail DAT files are not on this computer: the pointer's picture was not measured."));
	}
	return true;
}

// Step 9: one tooltip. A tooltip with only a title (an item of the vendor, trade, salvage and loot windows, a Shortcut Menu head button)
// is the pack window's one-line tooltip: the same text, padding and frame. A tooltip with lines has every line in that size and is as
// wide as its widest line. None has a width of its own.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeFixesTooltipTest, "ACE.Personal.UI.PreMergeFixes.TooltipStandard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeFixesTooltipTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPreMergeFixesTests;
	FPersonalUIStyle::SetDataDirForTests(FString());
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	TestTrue(TEXT("the tooltip lines' text: regular 13/19"), PersonalUIFonts::Small().Css == 13.f && PersonalUIFonts::Small().LineCss == 19.f && !PersonalUIFonts::Small().bBold);
	TestTrue(TEXT("a title over lines: the same size, its face (bold) as it was"), PersonalUIFonts::TipTitle().Css == 13.f && PersonalUIFonts::TipTitle().LineCss == 19.f && PersonalUIFonts::TipTitle().bBold);
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		PersonalUIScale::SetTestStep(Step);
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		const int32 Border = Css(2.f, Step), PadX = Css(9.f, Step), PadY = Css(3.f, Step), Line = PersonalUIFonts::LineHeightPx(PersonalUIFonts::Small(), Step);
		const FSlateFontInfo SmallFont = PersonalUIFonts::Font(PersonalUIFonts::Small());
		for (const TCHAR* Text : {TEXT("Prismatic Taper"), TEXT("Book"), TEXT("12 Healing Potions"), TEXT("Smaller")})
		{
			const FString For = At + Text + TEXT(": ");
			// The reference: the pack window's item tooltip (FPersonalUIBackpackSlotHost::OpenTip).
			const TSharedRef<SPersonalUITooltip> Pack = SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Text));
			// The vendor's, trade's, salvage's and loot's item tooltip (SPersonalUIItemSlot::ShowTooltip) and the Shortcut Menu's head buttons'.
			const TSharedRef<SPersonalUITooltip> Slot = SNew(SPersonalUITooltip).Title(FText::FromString(Text)).Lines(TArray<FPersonalUITipLine>());
			const FIntPoint PackSize = DesiredPx(Pack), SlotSize = DesiredPx(Slot);
			TestEqual(For + TEXT("a title alone is the pack window's tooltip: the same size"), SlotSize, PackSize);
			TestEqual(For + TEXT("one line high: the line and 3 above and below inside the frame"), PackSize.Y, Line + 2 * (Border + PadY));
			TArray<TSharedRef<STextBlock>> PackTexts, SlotTexts;
			TextBlocks(Pack, PackTexts);
			TextBlocks(Slot, SlotTexts);
			if (TestTrue(For + TEXT("one text each"), PackTexts.Num() == 1 && SlotTexts.Num() == 1))
			{
				TestTrue(For + TEXT("the same font: the tooltip lines' text"), SlotTexts[0]->GetFont() == PackTexts[0]->GetFont() && PackTexts[0]->GetFont() == SmallFont);
				TestEqual(For + TEXT("the same color"), SlotTexts[0]->GetColorAndOpacity().GetSpecifiedColor(), PackTexts[0]->GetColorAndOpacity().GetSpecifiedColor());
				// The frame wraps the text: the text's width, 9 at each side (within the pixels a letter's ink can reach past its advance), no more.
				const int32 TextW = FMath::CeilToInt(PackTexts[0]->GetDesiredSize().X * PersonalUIScale::Factor());
				TestTrue(For + FString::Printf(TEXT("the frame wraps the text (%d wide for a text of %d)"), PackSize.X, TextW),
					PackSize.X >= TextW + 2 * Border && PackSize.X <= TextW + 2 * (Border + PadX) + Css(4.f, Step));
			}
			TestTrue(For + TEXT("no width of its own (it was 250 css px inside)"), SlotSize.X < Css(200.f, Step));
		}
		// A tooltip with lines (a Shortcut Menu slot): the lines kept, each in the tooltip lines' size, as wide as the widest.
		TArray<FPersonalUITipLine> Lines;
		Lines.Add({TEXT("Key: 3"), FString()});
		Lines.Add({TEXT("Drag an item or a spell here."), FString()});
		const TSharedRef<SPersonalUITooltip> Tip = SNew(SPersonalUITooltip).Title(FText::FromString(TEXT("Empty Slot"))).Lines(Lines);
		const FIntPoint TipSize = DesiredPx(Tip);
		TArray<TSharedRef<STextBlock>> Texts;
		TextBlocks(Tip, Texts);
		int32 Widest = 0, Shown = 0;
		for (const TSharedRef<STextBlock>& Each : Texts)
		{
			if (Each->GetText().IsEmpty())
			{
				continue;
			}
			++Shown;
			TestEqual(At + TEXT("with lines: every line in the tooltip lines' size: ") + Each->GetText().ToString(), Each->GetFont().Size, SmallFont.Size);
			Widest = FMath::Max(Widest, FMath::CeilToInt(Each->GetDesiredSize().X * PersonalUIScale::Factor()));
		}
		TestEqual(At + TEXT("with lines: the title and its two lines"), Shown, 3);
		TestTrue(At + FString::Printf(TEXT("with lines: as wide as its widest line and the padding (%d for %d)"), TipSize.X, Widest),
			FMath::Abs(TipSize.X - (Widest + 2 * (Border + PadX))) <= 2);
		TestEqual(At + TEXT("with lines: three lines high with the one-line tooltip's padding"), TipSize.Y, 3 * Line + 2 * (Border + PadY));
		if (Texts.Num() > 0)
		{
			TestTrue(At + TEXT("with lines: the title's face as it was (bold)"), Texts[0]->GetFont() == PersonalUIFonts::Font(PersonalUIFonts::TipTitle()));
		}
		// A long text keeps its wrap width: 320 css px.
		const FString Long = TEXT("Increases the Melee Defense skill modifier of a weapon or magic caster by twenty percent for the duration of the spell.");
		const FIntPoint LongSize = DesiredPx(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Long)));
		TestTrue(At + FString::Printf(TEXT("a long text is wrapped at 320 css px (%d wide, %d high)"), LongSize.X, LongSize.Y),
			LongSize.X <= Css(320.f, Step) + 2 * Border && LongSize.X > Css(200.f, Step) && LongSize.Y >= 2 * Line + 2 * (Border + PadY));
	}
	return true;
}
#endif
