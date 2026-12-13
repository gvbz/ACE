#if WITH_DEV_AUTOMATION_TESTS
#include "Personal/UI/PersonalUIExamine.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Misc/AutomationTest.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIHudWidgets.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"

/**
 * New interface, before the merge (2026-12-01): a window being sized builds nothing again and makes no texture, font or brush again; its
 * pieces move in place. One test per window fixed. No renderer needed.
 */
namespace PersonalUIPreMergeTests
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

	/** The geometry a window gives its content: Width by Height pixels inside. */
	FGeometry Inside(int32 WidthPx, int32 HeightPx)
	{
		return FGeometry::MakeRoot(FVector2D(PersonalUIScale::Units(WidthPx), PersonalUIScale::Units(HeightPx)), FSlateLayoutTransform(PersonalUIScale::Factor()));
	}

	/** Twenty spells in effect (more than the list shows), each with a time, a name and a description. */
	void SetSpells()
	{
		TArray<FACEActiveEnchantment> All;
		for (int32 I = 0; I < 20; ++I)
		{
			FACEActiveEnchantment E;
			E.SpellId = 2000 + I;
			E.SpellCategory = 700 + I;
			E.PowerLevel = 1;
			E.bBeneficial = true;
			E.Duration = 3600.f;
			E.StartTime = 0.f;
			E.ReceivedAt = 100.0;
			All.Add(E);
		}
		PersonalUIHud::SetEnchantmentsForTests(All);
		PersonalUIHud::SetSpellTextForTests([](int32 Id, FString& Name, FString& Description)
		{
			if (Id < 2000 || Id >= 2020)
			{
				return false;
			}
			Name = FString::Printf(TEXT("Spell %02d"), Id - 2000);
			Description = TEXT("Increases the Melee Defense skill modifier of a weapon or magic caster by 20%.");
			return true;
		});
		PersonalUIHud::SetShowTimesForTests(true);
	}
}

// The effects window dragged taller or shorter: nothing is built again while the height changes. The list, its rows, the line and the
// description are the same objects after every new height; the list takes the height and the line and the description move with the
// bottom, to the places a build at that height gives.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeEffectsHeightTest, "ACE.Personal.UI.PreMerge.EffectsHeight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeEffectsHeightTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPreMergeTests;
	FScope Scope;
	SetSpells();
	PersonalUIHud::SelectSpell(0, TEXT("test"));
	ON_SCOPE_EXIT
	{
		PersonalUIHud::SelectSpell(0, TEXT("test"));
		PersonalUIHud::SetEnchantmentsForTests({});
		PersonalUIHud::SetSpellTextForTests(nullptr);
		PersonalUIHud::SetShowTimesForTests({});
	};
	// Long check fixes (plan 46): the Effects window is the examine window's width.
	const int32 W = Css(PersonalUIHud::EffectsInsideWidthCss, 100), H0 = Css(576.f, 100);
	const TSharedRef<SPersonalUIEffects> E = SNew(SPersonalUIEffects).List(PersonalUIHud::EEffects::Beneficial).Now(100.0);
	E->SlatePrepass(1.f);
	// The window's first layout: the normal height.
	E->Tick(Inside(W, H0), 0.0, 0.f);
	const int32 Built = E->GetBuildCount();
	const TSharedPtr<SPersonalUIPxCanvas> Canvas = E->GetCanvas();
	const TSharedPtr<SPersonalUIScrollBox> Box = E->GetScrollBox();
	const TSharedPtr<SPersonalUIListRow> First = E->GetRow(0), Last = E->GetRow(19);
	const TSharedPtr<SWidget> Rule = E->GetRuleLine(), Hint = E->GetHintBox();
	TestEqual(TEXT("twenty rows"), E->GetRows().Num(), 20);
	TestTrue(TEXT("the window's pieces"), Canvas && Box && First && Last && Rule && Hint);
	if (!Canvas || !Box || !Rule || !Hint)
	{
		return false;
	}
	TestEqual(TEXT("normal height: nothing extra"), E->GetExtraHeightPx(), 0);
	const int32 View0 = Box->ViewPx();
	const FIntRect Box0 = RectOn(Canvas, Box), Rule0 = RectOn(Canvas, Rule), Hint0 = RectOn(Canvas, Hint);
	TestTrue(TEXT("the pieces are on the canvas"), Box0.Height() > 0 && Rule0.Height() > 0 && Hint0.Height() > 0);
	int32 Layouts = E->GetHeightLayouts();
	// A drag of the bottom edge: a new height at every frame, as the tick reads it from the content's own geometry. Taller, then shorter
	// than the normal height.
	TArray<int32> Extras;
	for (int32 Extra = 1; Extra <= 300; Extra += 7)
	{
		Extras.Add(Extra);
	}
	for (int32 Extra = -3; Extra >= -200; Extra -= 11)
	{
		Extras.Add(Extra);
	}
	for (const int32 Extra : Extras)
	{
		E->Tick(Inside(W, H0 + Extra), 0.0, 0.f);
		const FString At = FString::Printf(TEXT("%d px: "), Extra);
		TestEqual(At + TEXT("the content took the height"), E->GetExtraHeightPx(), Extra);
		TestEqual(At + TEXT("the content was not built again"), E->GetBuildCount(), Built);
		TestEqual(At + TEXT("the pieces were moved once"), E->GetHeightLayouts(), ++Layouts);
		TestTrue(At + TEXT("the same canvas and list"), E->GetCanvas() == Canvas && E->GetScrollBox() == Box);
		TestTrue(At + TEXT("the same rows"), E->GetRow(0) == First && E->GetRow(19) == Last);
		TestTrue(At + TEXT("the same line and description"), E->GetRuleLine() == Rule && E->GetHintBox() == Hint);
		TestEqual(At + TEXT("the list is that much taller"), Box->ViewPx(), View0 + Extra);
		TestEqual(At + TEXT("the list on the canvas"), RectOn(Canvas, Box), FIntRect(Box0.Min, Box0.Max + FIntPoint(0, Extra)));
		TestEqual(At + TEXT("the line is that much lower"), RectOn(Canvas, Rule), Rule0 + FIntPoint(0, Extra));
		TestEqual(At + TEXT("the description is that much lower"), RectOn(Canvas, Hint), Hint0 + FIntPoint(0, Extra));
		TestEqual(At + TEXT("the canvas is the inside's size"), Canvas->GetSizePx(), FIntPoint(W, H0 + Extra));
	}
	// The same height again: nothing at all.
	E->Tick(Inside(W, H0 + Extras.Last()), 0.0, 0.f);
	TestEqual(TEXT("the same height moves nothing"), E->GetHeightLayouts(), Layouts);
	// A selected spell: the description's own pieces are made once (a change of what is shown, not of the size), then move like the rest.
	PersonalUIHud::SelectSpell(2005, TEXT("test"));
	E->Tick(Inside(W, H0 + Extras.Last()), 0.0, 0.f);
	const TSharedPtr<SWidget> Name = E->GetNameBox(), Text = E->GetTextBox();
	TestTrue(TEXT("selected: the name and the text"), Name.IsValid() && Text.IsValid());
	TestEqual(TEXT("selected: the list was not built again"), E->GetBuildCount(), Built);
	E->Tick(Inside(W, H0), 0.0, 0.f);
	const FIntRect Name0 = RectOn(Canvas, Name), Text0 = RectOn(Canvas, Text);
	for (const int32 Extra : {40, 41, 150, -60})
	{
		E->Tick(Inside(W, H0 + Extra), 0.0, 0.f);
		const FString At = FString::Printf(TEXT("selected, %d px: "), Extra);
		TestEqual(At + TEXT("not built again"), E->GetBuildCount(), Built);
		TestTrue(At + TEXT("the same name and text"), E->GetNameBox() == Name && E->GetTextBox() == Text);
		TestEqual(At + TEXT("the name is that much lower"), RectOn(Canvas, Name), Name0 + FIntPoint(0, Extra));
		TestEqual(At + TEXT("the text is that much lower"), RectOn(Canvas, Text), Text0 + FIntPoint(0, Extra));
	}
	// The places are the ones a build at this height gives (a build is what a new height did before).
	E->Tick(Inside(W, H0 + 123), 0.0, 0.f);
	const FIntRect MovedBox = RectOn(Canvas, E->GetScrollBox()), MovedRule = RectOn(Canvas, E->GetRuleLine()), MovedName = RectOn(Canvas, E->GetNameBox()),
		MovedText = RectOn(Canvas, E->GetTextBox());
	const int32 MovedView = E->GetScrollBox()->ViewPx();
	const FIntPoint MovedSize = Canvas->GetSizePx();
	E->Refresh();
	TestEqual(TEXT("Refresh builds"), E->GetBuildCount(), Built + 1);
	TestEqual(TEXT("built at the height: the list"), RectOn(Canvas, E->GetScrollBox()), MovedBox);
	TestEqual(TEXT("built at the height: the list's view"), E->GetScrollBox()->ViewPx(), MovedView);
	TestEqual(TEXT("built at the height: the line"), RectOn(Canvas, E->GetRuleLine()), MovedRule);
	TestEqual(TEXT("built at the height: the name"), RectOn(Canvas, E->GetNameBox()), MovedName);
	TestEqual(TEXT("built at the height: the text"), RectOn(Canvas, E->GetTextBox()), MovedText);
	TestEqual(TEXT("built at the height: the canvas"), Canvas->GetSizePx(), MovedSize);
	// Back to the normal size: the first places again.
	const int32 Rebuilt = E->GetBuildCount();
	E->Tick(Inside(W, H0), 0.0, 0.f);
	TestEqual(TEXT("normal size: not built again"), E->GetBuildCount(), Rebuilt);
	TestEqual(TEXT("normal size: the list"), RectOn(Canvas, E->GetScrollBox()), Box0);
	TestEqual(TEXT("normal size: the line"), RectOn(Canvas, E->GetRuleLine()), Rule0);
	return true;
}
// Long check fixes (plan 46, item 22): the Effects window's line above the description is as far from the bottom frame as the examine
// window's line above an item's inscription area (124 css px, the examine's own sizes and rounding) at every step; the list ends 10 css
// px above the line (16 sooner than before), the description starts 10 under it; the window's size is unchanged.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIPreMergeEffectsLineTest, "ACE.Personal.UI.PreMerge.EffectsLine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIPreMergeEffectsLineTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIPreMergeTests;
	FScope Scope;
	SetSpells();
	PersonalUIHud::SelectSpell(2005, TEXT("test"));
	ON_SCOPE_EXIT
	{
		PersonalUIHud::SelectSpell(0, TEXT("test"));
		PersonalUIHud::SetEnchantmentsForTests({});
		PersonalUIHud::SetSpellTextForTests(nullptr);
		PersonalUIHud::SetShowTimesForTests({});
	};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		const FString At = FString::Printf(TEXT("%d%%: "), Step);
		const int32 W = Css(PersonalUIHud::EffectsInsideWidthCss, Step), H = Css(576.f, Step);
		const TSharedRef<SPersonalUIEffects> E = SNew(SPersonalUIEffects).List(PersonalUIHud::EEffects::Beneficial).Now(100.0);
		E->SlatePrepass(1.f);
		E->Tick(Inside(W, H), 0.0, 0.f);
		const TSharedPtr<SPersonalUIPxCanvas> Canvas = E->GetCanvas();
		if (!TestTrue(At + TEXT("the window's pieces"), Canvas && E->GetScrollBox() && E->GetRuleLine() && E->GetNameBox()))
		{
			return false;
		}
		const FIntRect Rule = RectOn(Canvas, E->GetRuleLine()), List = RectOn(Canvas, E->GetScrollBox()), Name = RectOn(Canvas, E->GetNameBox());
		// The examine window: its line's top is the area (the box and the 18 under it) and the line above the inside's bottom.
		const int32 Examine = Css(PersonalUIExamine::InscriptionBoxCss + 18.f, Step) + Css(PersonalUIExamine::InscriptionLineCss, Step);
		TestEqual(At + FString::Printf(TEXT("the line's top %d px above the bottom frame, as the examine window's"), H - Rule.Min.Y), H - Rule.Min.Y, Examine);
		TestTrue(At + FString::Printf(TEXT("124 css px within a pixel (%d)"), H - Rule.Min.Y), FMath::Abs((H - Rule.Min.Y) - 124.0 * Step / 100.0) <= 1.0);
		TestEqual(At + TEXT("the line 2 css px"), Rule.Height(), Css(2.f, Step));
		TestEqual(At + TEXT("the list ends 10 css px above the line"), Rule.Min.Y - List.Max.Y, Css(10.f, Step));
		TestEqual(At + TEXT("the description starts 10 css px under the line"), Name.Min.Y - Rule.Max.Y, Css(10.f, Step));
		TestEqual(At + TEXT("the window's size unchanged"), Canvas->GetSizePx(), FIntPoint(W, H));
		TestTrue(At + FString::Printf(TEXT("the list ends about 16 css px sooner than before (%d px, at 458 css: %d)"), List.Max.Y, Css(458.f, Step)), FMath::Abs((Css(458.f, Step) - List.Max.Y) - 16.0 * Step / 100.0) <= 1.0);
	}
	return true;
}
#endif
