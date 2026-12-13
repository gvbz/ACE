#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIHudWidgets.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerRow.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITrade.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * New interface, the second fixes after gvbz's audit (2026-11-30): where the interface options sit on Config, a window being sized
 * builds nothing again (Config, examine), the status bar at every Interface Scale step, the examine window's one width, model area and
 * inscription block, the trade window's 11 whole slots, several items dropped on the vendor, trade and salvage windows, the chain
 * scrollbars. No renderer needed.
 */
namespace PersonalUIAuditFixes2Tests
{
	struct FScope
	{
		FScope()
		{
			FPersonalUIStyle::SetDataDirForTests(FString());
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
		}
		~FScope()
		{
			FPersonalNewInterface::SetActive(false);
			PersonalUIScale::SetTestStep(0);
		}
	};

	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FIntRect PlacedOf(const SPersonalUISettingsPage& Page, const TCHAR* Name)
	{
		const FIntRect* R = Page.GetPlaced().Find(Name);
		return R ? *R : FIntRect();
	}

	/** A child's rect on a pixel canvas (an empty rect when it is not on it). */
	FIntRect RectOn(const TSharedPtr<SPersonalUIPxCanvas>& Canvas, const TSharedPtr<SWidget>& Child)
	{
		FChildren* Children = Canvas ? Canvas->GetChildren() : nullptr;
		for (int32 I = 0; Children && Child && I < Children->Num(); ++I)
		{
			if (Children->GetChildAt(I) == Child.ToSharedRef())
			{
				return Canvas->RectAtWidth(I, Canvas->GetSizePx().X);
			}
		}
		return FIntRect();
	}

	PersonalUIExamine::FModel ItemModel(int32 Lines, bool bInscription)
	{
		PersonalUIExamine::FModel M;
		M.Kind = PersonalUIExamine::EKind::Item;
		M.Guid = 0x80000001;
		M.Title = TEXT("Item");
		M.TopRows.Add({TEXT("Value"), TEXT("10"), FLinearColor::White});
		M.TopRows.Add({TEXT("Burden"), TEXT("5"), FLinearColor::White});
		for (int32 I = 0; I < Lines; ++I)
		{
			M.Lines.Add({TEXT("Another line of the item's text."), FLinearColor::White});
		}
		M.bInscription = bInscription;
		M.bCanEdit = bInscription;
		return M;
	}

	PersonalUIExamine::FModel CreatureModel(PersonalUIExamine::EKind Kind)
	{
		PersonalUIExamine::FModel M;
		M.Kind = Kind;
		M.Guid = 0x50000002;
		M.Title = TEXT("Drudge");
		M.HeadLines = {TEXT("Drudge")};
		M.Level = TEXT("10");
		for (const TCHAR* Stat : {TEXT("Strength"), TEXT("Endurance"), TEXT("Coordination")})
		{
			M.Stats.Add({Stat, TEXT("100"), FLinearColor::White});
		}
		return M;
	}
}

// Config: the interface options are rows of User Interface Options (after its present rows), Shortcut Menu Options is the category
// directly below it; the groups Interface and Shortcut Menu are gone; each still takes effect at once.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAudit2ConfigOptionsTest, "ACE.Personal.UI.Audit2.ConfigOptions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAudit2ConfigOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixes2Tests;
	FScope Scope;
	const TSharedRef<SPersonalUISettingsPage> Config = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	const TArray<FString>& Headings = Config->GetHeadingTexts();
	TestFalse(TEXT("no group Interface"), Headings.Contains(TEXT("Interface")));
	TestFalse(TEXT("no group Shortcut Menu"), Headings.Contains(TEXT("Shortcut Menu")));
	TestTrue(TEXT("the category User Interface Options"), Headings.Contains(TEXT("User Interface Options")));
	TestTrue(TEXT("the category Shortcut Menu Options"), Headings.Contains(TEXT("Shortcut Menu Options")));
	TestEqual(TEXT("Shortcut Menu Options comes directly after User Interface Options"), Headings.IndexOfByKey(FString(TEXT("Shortcut Menu Options"))),
		Headings.IndexOfByKey(FString(TEXT("User Interface Options"))) + 1);
	TestEqual(TEXT("Screenshots comes after Shortcut Menu Options"), Headings.IndexOfByKey(FString(TEXT("Screenshots"))),
		Headings.IndexOfByKey(FString(TEXT("Shortcut Menu Options"))) + 1);
	const FIntRect Category = PlacedOf(*Config, TEXT("content:heading User Interface Options"));
	const FIntRect LastOld = PlacedOf(*Config, TEXT("content:select Lua Plugin Text Scale"));
	const FIntRect Shortcut = PlacedOf(*Config, TEXT("content:heading Shortcut Menu Options"));
	const FIntRect Screenshots = PlacedOf(*Config, TEXT("content:heading Screenshots"));
	TestTrue(TEXT("the present rows are placed"), Category.Height() > 0 && LastOld.Height() > 0 && Shortcut.Height() > 0 && Screenshots.Height() > 0);
	// The interface options, in order, between the category's present rows and Shortcut Menu Options.
	// Plan 48: Interface Scale is a slider in the drop-down's place.
	const TCHAR* Interface[] = {TEXT("content:slider track Interface Scale"), TEXT("content:select Background Color"), TEXT("content:slider track Main Window Opacity"),
		TEXT("content:slider track Pack Window Opacity"), TEXT("content:toggle Snap Windows"), TEXT("content:toggle Health Bars Above Mobs")};
	int32 Last = LastOld.Max.Y;
	for (const TCHAR* Name : Interface)
	{
		const FIntRect R = PlacedOf(*Config, Name);
		TestTrue(FString::Printf(TEXT("%s is under the row before it"), Name), R.Height() > 0 && R.Min.Y >= Last);
		TestTrue(FString::Printf(TEXT("%s is in the category's column"), Name), R.Min.X >= Category.Min.X && R.Max.X <= Category.Max.X);
		Last = R.Max.Y;
	}
	TestTrue(TEXT("Shortcut Menu Options is under the interface options"), Shortcut.Min.Y >= Last);
	TestEqual(TEXT("Shortcut Menu Options is in the same column"), Shortcut.Min.X, Category.Min.X);
	Last = Shortcut.Max.Y;
	const TCHAR* Menu[] = {TEXT("content:select Shortcut Menu Rows"), TEXT("content:slider track Shortcut Menu Opacity"), TEXT("content:toggle Show Auxiliary Shortcut Menu"),
		TEXT("content:toggle Show Target Effect Timers"), TEXT("content:toggle Show Key Labels")};
	for (const TCHAR* Name : Menu)
	{
		const FIntRect R = PlacedOf(*Config, Name);
		TestTrue(FString::Printf(TEXT("%s is under the row before it"), Name), R.Height() > 0 && R.Min.Y >= Last);
		Last = R.Max.Y;
	}
	TestTrue(TEXT("Screenshots is under the Shortcut Menu's options"), Screenshots.Min.Y >= Last);
	// At once: a toggle of the moved options writes its setting with no Apply.
	const bool bSnap = PersonalUIWindowSettings::IsSnapSaved();
	if (const TSharedPtr<SPersonalUICheck> Snap = Config->GetCheck(TEXT("Snap Windows")))
	{
		// The toggle shows and writes the setting itself (no draft, no Apply).
		TestEqual(TEXT("Snap Windows shows the setting"), Snap->IsChecked(), bSnap);
		PersonalUIWindowSettings::SetSnapSaved(!bSnap);
		// After-merge build 2: the toggle is set on the page's next frame after a change (not read by a binding on every frame).
		Config->Tick(FGeometry(), 0.0, 0.f);
		TestEqual(TEXT("Snap Windows follows the setting on the next frame"), Snap->IsChecked(), !bSnap);
		PersonalUIWindowSettings::SetSnapSaved(bSnap);
	}
	return true;
}

// Config dragged taller: nothing is built again while the height changes. The page, every row's widget and the scroll box are the same
// objects after every new height; only the scroll box's height and the footer's place follow it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAudit2ConfigHeightTest, "ACE.Personal.UI.Audit2.ConfigHeight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAudit2ConfigHeightTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixes2Tests;
	FScope Scope;
	const TSharedRef<SPersonalUISettingsPage> Config = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	Config->SlatePrepass(1.f);
	const FIntPoint Body = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), 100);
	const int32 Built = Config->GetBuildCount();
	const TSharedPtr<SPersonalUIPxCanvas> Canvas = Config->GetCanvas();
	const TSharedPtr<SPersonalUIScrollBox> Box = Config->GetScrollBox();
	const TSharedPtr<SPersonalUISlider> Slider = Config->GetSlider(TEXT("Main Window Opacity"));
	// Plan 48: Interface Scale became a slider; Background Color is the page's drop-down here.
	const TSharedPtr<SPersonalUISelect> Select = Config->GetSelect(TEXT("Background Color"));
	const TSharedPtr<SPersonalUICheck> Check = Config->GetCheck(TEXT("Snap Windows"));
	// UI fixes (2026-12-08): the footer is Defaults alone.
	const TSharedPtr<SPersonalUIButton> Apply = Config->GetButton(TEXT("Defaults"));
	TestTrue(TEXT("the page's pieces"), Canvas && Box && Slider && Select && Check && Apply);
	if (!Canvas || !Box)
	{
		return false;
	}
	const int32 View0 = Box->ViewPx();
	const FIntRect Apply0 = PlacedOf(*Config, TEXT("button Defaults"));
	const FIntRect Row0 = PlacedOf(*Config, TEXT("content:select Interface Scale"));
	int32 Layouts = Config->GetHeightLayouts();
	// A drag of the bottom frame: a new height at every frame, as the tick reads it from the page's own geometry.
	for (int32 Extra = 1; Extra <= 300; Extra += 7)
	{
		const FGeometry G = FGeometry::MakeRoot(FVector2D(PersonalUIScale::Units(Body.X), PersonalUIScale::Units(Body.Y + Extra)), FSlateLayoutTransform(PersonalUIScale::Factor()));
		Config->Tick(G, 0.0, 0.f);
		const FString At = FString::Printf(TEXT("%d px taller: "), Extra);
		TestEqual(At + TEXT("the page took the height"), Config->GetExtraHeightPx(), Extra);
		TestEqual(At + TEXT("the page was not built again"), Config->GetBuildCount(), Built);
		TestEqual(At + TEXT("the pieces were moved once"), Config->GetHeightLayouts(), ++Layouts);
		TestTrue(At + TEXT("the same canvas and scroll box"), Config->GetCanvas() == Canvas && Config->GetScrollBox() == Box);
		TestTrue(At + TEXT("the same row widgets"), Config->GetSlider(TEXT("Main Window Opacity")) == Slider && Config->GetSelect(TEXT("Background Color")) == Select
			&& Config->GetCheck(TEXT("Snap Windows")) == Check && Config->GetButton(TEXT("Defaults")) == Apply);
		TestEqual(At + TEXT("the scroll box is that much taller"), Box->ViewPx(), View0 + Extra);
		TestEqual(At + TEXT("the footer is that much lower"), PlacedOf(*Config, TEXT("button Defaults")).Min.Y, Apply0.Min.Y + Extra);
		TestEqual(At + TEXT("the footer on the canvas"), RectOn(Canvas, Apply), PlacedOf(*Config, TEXT("button Defaults")));
		TestEqual(At + TEXT("the canvas is the page's size"), Canvas->GetSizePx(), Body + FIntPoint(0, Extra));
		TestEqual(At + TEXT("a row keeps its place in the content"), PlacedOf(*Config, TEXT("content:select Interface Scale")), Row0);
	}
	// The same height again: nothing at all.
	Config->SetExtraHeightPx(Config->GetExtraHeightPx());
	TestEqual(TEXT("the same height moves nothing"), Config->GetHeightLayouts(), Layouts);
	// Back to the normal size: the first places again, still nothing built.
	Config->SetExtraHeightPx(0);
	TestEqual(TEXT("normal size: the scroll box"), Box->ViewPx(), View0);
	TestEqual(TEXT("normal size: the footer"), PlacedOf(*Config, TEXT("button Defaults")), Apply0);
	TestEqual(TEXT("normal size: not built again"), Config->GetBuildCount(), Built);
	return true;
}

// The status bar: at every Interface Scale step the window is the row of buttons and 3 css px around it, and a bar that is open when
// the step changes lays its buttons out again for the new step.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAudit2StatusBarTest, "ACE.Personal.UI.Audit2.StatusBar",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAudit2StatusBarTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixes2Tests;
	FScope Scope;
	TestEqual(TEXT("242 by 38 at 100%"), SPersonalUIStatusBar::SizePx(100), FIntPoint(242, 38));
	// One bar, built at 100%, kept while the step changes (as the bar on screen is).
	const TSharedRef<SPersonalUIStatusBar> Bar = SNew(SPersonalUIStatusBar);
	TestEqual(TEXT("built at 100%"), Bar->GetBuiltStep(), 100);
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Size = SPersonalUIStatusBar::SizePx(Step);
		const FIntRect First = SPersonalUIStatusBar::ButtonRectPx(0, Step), Last = SPersonalUIStatusBar::ButtonRectPx(PersonalUIHud::NumIndicators - 1, Step);
		TestEqual(At + TEXT("the window ends 3 css px right of the last button"), Size.X - Last.Max.X, Css(3.f, Step));
		TestEqual(At + TEXT("the row starts 3 css px inside the window"), First.Min.X, Css(3.f, Step));
		TestEqual(At + TEXT("3 css px above and under the row"), FIntPoint(First.Min.Y, Size.Y - First.Max.Y), FIntPoint(Css(3.f, Step), Css(3.f, Step)));
		// The tick's step check.
		Bar->RebuildIfStepChanged();
		Bar->SlatePrepass(1.f);
		TestEqual(At + TEXT("the open bar is laid out for the step"), Bar->GetBuiltStep(), Step);
		const FVector2D Desired = Bar->GetDesiredSize();
		TestEqual(At + TEXT("the bar's own size is the window's"), FIntPoint(FMath::RoundToInt(Desired.X * PersonalUIScale::Factor()), FMath::RoundToInt(Desired.Y * PersonalUIScale::Factor())), Size);
		for (int32 I = 0; I < PersonalUIHud::NumIndicators; ++I)
		{
			TestTrue(At + FString::Printf(TEXT("button %d"), I), Bar->GetButton(PersonalUIHud::EIndicator(I)).IsValid());
		}
	}
	return true;
}

// The examine window: one width for all kinds; the creature's line; a new height builds nothing again; the text keeps its place from the
// top; an item's inscription box stays at the window's bottom and only what is above it scrolls; the model's area keeps its size in a
// taller window; the chain scrollbars.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAudit2ExamineTest, "ACE.Personal.UI.Audit2.Examine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAudit2ExamineTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixes2Tests;
	using namespace PersonalUIExamine;
	FScope Scope;
	const int32 Step = 100;
	FModel Spell;
	Spell.Kind = EKind::Spell;
	Spell.Title = TEXT("Spell");
	Spell.School = TEXT("War Magic");
	const FModel Item = ItemModel(3, true), Player = CreatureModel(EKind::Player), Creature = CreatureModel(EKind::Creature);
	const FModel* const All[] = {&Item, &Spell, &Player, &Creature};
	for (const FModel* M : All)
	{
		TestTrue(TEXT("every kind is 360 wide and opens 412 high"), InsideCss(*M).Equals(FVector2D(360.0, 412.0)));
		const FPersonalUIWindowSpec Spec = MakeSpec(*M);
		TestTrue(TEXT("the window's size is that"), Spec.DefaultInsideCss.Equals(FVector2D(360.0, 412.0)));
		TestTrue(TEXT("sized from the bottom edge only"), Spec.ResizesY() && !Spec.ResizesX());
	}
	// The line under the header block: the same on a spell, a player and a creature; no band.
	const FModel* const Lined[] = {&Spell, &Player, &Creature};
	for (const FModel* M : Lined)
	{
		const TSharedRef<SPersonalUIExamine> W = SNew(SPersonalUIExamine).Model(*M);
		TestTrue(TEXT("the line under the header block, no band"), W->GetPiece(TEXT("header line")).IsValid() && !W->GetPiece(TEXT("rule")).IsValid());
	}
	// The model's area: under the header block of the window as it opens; the same in a taller window; ending at the bottom of a shorter one.
	const FBox2D Open = ModelRectCss(Creature, DefaultHeightCss);
	TestTrue(TEXT("the model's area: the whole width, down to the opening height"), Open.Min.X == 0.0 && Open.Max.X == 360.0 && Open.Max.Y == double(DefaultHeightCss) && Open.Min.Y > 0.0);
	TestTrue(TEXT("the model's area is the same in a taller window"), ModelRectCss(Creature, 900.f) == Open);
	TestEqual(TEXT("the model's area ends at a shorter window's bottom"), ModelRectCss(Creature, 300.f).Max.Y, 300.0);
	{
		const TSharedRef<SPersonalUIExamine> W = SNew(SPersonalUIExamine).Model(Creature);
		W->SlatePrepass(1.f);
		const TSharedPtr<SWidget> Picture = W->GetPiece(TEXT("model"));
		TestTrue(TEXT("a creature has the model"), Picture.IsValid());
		W->SetViewHeightPx(Css(DefaultHeightCss, Step));
		const FIntRect AtOpen = RectOn(W->GetBackCanvas(), Picture);
		W->SetViewHeightPx(900);
		TestEqual(TEXT("the model keeps its size in a taller window"), RectOn(W->GetBackCanvas(), Picture), AtOpen);
		W->SetViewHeightPx(300);
		TestEqual(TEXT("the model's area is not cut at a shorter window's bottom"), RectOn(W->GetBackCanvas(), Picture).Max.Y, 300);
		TestEqual(TEXT("the model's area starts at the same place"), RectOn(W->GetBackCanvas(), Picture).Min, AtOpen.Min);
	}
	// A long item with an inscription: the window dragged from short to tall, a new height at every frame.
	{
		const FModel Long = ItemModel(40, true);
		const TSharedRef<SPersonalUIExamine> W = SNew(SPersonalUIExamine).Model(Long);
		W->SlatePrepass(1.f);
		const TSharedPtr<SPersonalUIScrollBox> Box = W->GetScrollBox();
		const TSharedPtr<SPersonalUITextInput> Inscription = W->GetInscriptionBox();
		const TSharedPtr<SWidget> FirstLine = W->GetPiece(TEXT("line 0")), Row = W->GetPiece(TEXT("row Value"));
		TestTrue(TEXT("the item's pieces"), Box && Inscription && FirstLine && Row);
		if (!Box || !Inscription)
		{
			return false;
		}
		TestTrue(TEXT("the window's scrollbar is the chain bar"), Box->GetBar() && Box->GetBar()->IsChain());
		TestTrue(TEXT("the inscription box's scrollbar is the chain bar"), Inscription->GetAreaScroll() && Inscription->GetAreaScroll()->GetBar() && Inscription->GetAreaScroll()->GetBar()->IsChain());
		const int32 Built = W->GetBuildCount();
		// Long check fixes (plan 46): no box; the area down to the window's bottom (the box's 104 and the 18 under it), the line (2) on it,
		// and what scrolls reaches down to the line.
		const int32 BoxH = Css(InscriptionBoxCss + 18.f, Step), Below = 0, Gap = Css(InscriptionLineCss, Step);
		int32 Layouts = W->GetHeightLayouts();
		for (int32 Height = Css(MinHeightCss, Step); Height <= 1100; Height += 13)
		{
			const FString At = FString::Printf(TEXT("%d px high: "), Height);
			const FGeometry G = FGeometry::MakeRoot(FVector2D(PersonalUIScale::Units(Css(InsideWidthCss, Step)), PersonalUIScale::Units(Height)), FSlateLayoutTransform(PersonalUIScale::Factor()));
			W->Tick(G, 0.0, 0.f);
			W->SlatePrepass(1.f);
			TestEqual(At + TEXT("not built again"), W->GetBuildCount(), Built);
			TestEqual(At + TEXT("the pieces were moved once"), W->GetHeightLayouts(), ++Layouts);
			TestTrue(At + TEXT("the same pieces"), W->GetScrollBox() == Box && W->GetInscriptionBox() == Inscription && W->GetPiece(TEXT("line 0")) == FirstLine && W->GetPiece(TEXT("row Value")) == Row);
			const FIntRect InscriptionRect = RectOn(W->GetOuterCanvas(), Inscription), BoxRect = RectOn(W->GetOuterCanvas(), Box);
			TestEqual(At + TEXT("the inscription's area at the window's bottom"), InscriptionRect.Max.Y, Height - Below);
			TestEqual(At + TEXT("the inscription's area as high as the box and the space under it were"), InscriptionRect.Height(), BoxH);
			TestEqual(At + TEXT("what scrolls starts at the window's top"), BoxRect.Min, FIntPoint(0, 0));
			TestEqual(At + TEXT("what scrolls ends at the line over the inscription"), BoxRect.Max.Y, InscriptionRect.Min.Y - Gap);
			TestEqual(At + TEXT("the scroll box shows that much"), Box->ViewPx(), BoxRect.Height());
			TestTrue(At + TEXT("nothing reaches outside the window"), InscriptionRect.Max.Y <= Height && BoxRect.Max.Y <= Height && W->GetOuterCanvas()->GetSizePx().Y == Height);
			TestEqual(At + TEXT("the text stays at its place from the top"), Box->GetOffsetPx(), 0.f);
		}
		// The text is longer than the short window shows and fits the tall one: the bar only while it is needed.
		W->SetViewHeightPx(Css(MinHeightCss, Step));
		W->SlatePrepass(1.f);
		TestTrue(TEXT("short: the content scrolls"), Box->IsNeeded());
		W->SetViewHeightPx(1400);
		W->SlatePrepass(1.f);
		TestFalse(TEXT("tall: nothing to scroll, no bar"), Box->IsNeeded());
	}
	return true;
}

// The trade window: 968 wide inside; at every step each slot area is exactly as wide as 11 whole slots, and the row's bar is the chain one.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAudit2TradeTest, "ACE.Personal.UI.Audit2.Trade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAudit2TradeTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAuditFixes2Tests;
	FScope Scope;
	TestEqual(TEXT("11 slots in each area"), PersonalUITrade::SlotsPerSide, 11);
	TestEqual(TEXT("968 by 152 inside at 100%"), PersonalUITrade::InsidePx(100), FIntPoint(968, 152));
	const FPersonalUIWindowSpec Spec = PersonalUITrade::MakeSpec();
	TestTrue(TEXT("the window gives its own pixels"), bool(Spec.InsidePxAt));
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		PersonalUIScale::SetTestStep(Step);
		if (Spec.InsidePxAt)
		{
			TestEqual(At + TEXT("the window's inside"), Spec.InsidePxAt(Step), PersonalUITrade::InsidePx(Step));
		}
		const int32 RowW = SPersonalUIServerRow::WidthPxForSlots(PersonalUITrade::SlotsPerSide, Step);
		// 14, their area, 4, the line, your area, 13 (css px but the areas).
		TestEqual(At + TEXT("the two areas and what is around them make the width"), PersonalUITrade::InsidePx(Step).X,
			Css(14.f, Step) + RowW + Css(4.f, Step) + FMath::Max(1, Css(1.f, Step)) + RowW + Css(13.f, Step));
		const TSharedRef<SPersonalUIServerRow> Row = SNew(SPersonalUIServerRow).FitSlots(PersonalUITrade::SlotsPerSide).MinSlots(PersonalUITrade::SlotsPerSide).bBar(true);
		Row->SlatePrepass(1.f);
		TestEqual(At + TEXT("11 slots drawn"), Row->NumSlots(), 11);
		TestEqual(At + TEXT("the area is exactly the 11 slots: nothing of a slot's width left, nothing cut"), Row->GetViewPx(), Row->GetContentPx());
		TestEqual(At + TEXT("the slots: 11 of 42 css px less the last gap"), Row->GetContentPx(), 11 * Css(42.f, Step) - Css(2.f, Step));
		TestTrue(At + TEXT("the chain bar, and nothing of it drawn with nothing to scroll"), Row->GetBar() && Row->GetBar()->IsChain() && !Row->GetBar()->IsDrawn());
	}
	return true;
}

// Several items dropped on the vendor's selling area, the trade window and the salvage window: one step for each selected item; an item
// the window refuses is left out and the others still go in.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAudit2SeveralItemsTest, "ACE.Personal.UI.Audit2.SeveralItems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAudit2SeveralItemsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIBackpack;
	FPersonalUIBackpackSnapshot Snap;
	Snap.bValid = true;
	Snap.PlayerGuid = 0x50000001;
	FPersonalUIBackpackPack Main;
	Main.Guid = 0x50000001;
	Main.bMain = true;
	Main.Slots = 102;
	const TArray<int32> Items = {int32(0x80000101), int32(0x80000102), int32(0x80000103)};
	for (const int32 Guid : Items)
	{
		FPersonalUIBackpackItem Item;
		Item.Guid = Guid;
		Main.Items.Add(Item);
	}
	Snap.Packs.Add(Main);
	const TPair<ERetailKind, EStepKind> Windows[] = {{ERetailKind::VendorSell, EStepKind::SellAdd}, {ERetailKind::Trade, EStepKind::TradeAdd}, {ERetailKind::Salvage, EStepKind::SalvageAdd}};
	for (const TPair<ERetailKind, EStepKind>& W : Windows)
	{
		const FString At = FString::Printf(TEXT("window kind %d: "), int32(W.Key));
		FDropTarget Target;
		Target.Kind = EDropKind::Retail;
		Target.RetailKind = W.Key;
		Target.bOwnWindow = true;
		const FDropPlan Plan = PlanDrop(Snap, Items, Target, FItemFacts());
		TestEqual(At + TEXT("a step for each selected item"), Plan.Steps.Num(), 3);
		TestFalse(At + TEXT("no question first"), Plan.bAskFirst);
		for (int32 I = 0; I < Plan.Steps.Num(); ++I)
		{
			TestTrue(At + FString::Printf(TEXT("step %d adds item %d"), I, I), Plan.Steps[I].Kind == W.Value && Plan.Steps[I].Item == Items[I]);
		}
		// The window refuses the second item (the vendor does not buy it): it is left out, the first and the third go in.
		TArray<int32> Sent;
		FQueueSink Sink;
		Sink.CanSend = [](const FStep& Step) { return Step.Item != int32(0x80000102); };
		Sink.Send = [&Sent](const FStep& Step) { Sent.Add(Step.Item); };
		Sink.Poll = [](const FStep&) { return EStepState::Done; };
		FQueue Queue;
		TestTrue(At + TEXT("the series starts"), Queue.Start(Plan.Series, Plan.Steps, Sink, 0.0, Plan.bStopOnRefusal));
		for (int32 Tick = 1; Tick < 10 && Queue.IsRunning(); ++Tick)
		{
			Queue.Tick(double(Tick));
		}
		TestFalse(At + TEXT("the series ends"), Queue.IsRunning());
		TestEqual(At + TEXT("the items the window takes went in, in order"), Sent, TArray<int32>({int32(0x80000101), int32(0x80000103)}));
		TestEqual(At + TEXT("one left out"), Queue.NumSkipped(), 1);
	}
	return true;
}
#endif
