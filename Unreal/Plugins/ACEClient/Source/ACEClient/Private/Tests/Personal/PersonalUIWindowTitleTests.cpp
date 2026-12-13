#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"

// Where a window's title goes across its title bar: centered on the window; moved left just enough to clear the window buttons
// and the side padding; cut from the side padding when it still does not fit.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWindowTitleTest, "ACE.Personal.UI.WindowTitle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWindowTitleTest::RunTest(const FString& Parameters)
{
	using PersonalUISizes::ESize;

	auto Expect = [this](const TCHAR* What, int32 BarW, int32 TextW, int32 Left, int32 Right, int32 X, int32 W, bool bCut, float Middle = -1.f)
	{
		const FPersonalUITitlePlace P = SPersonalUIWindow::PlaceTitle(BarW, TextW, Left, Right, Middle);
		TestTrue(FString::Printf(TEXT("%s: bar %d, text %d, clear %d and %d gives x %d, width %d%s (got x %d, width %d%s)"), What, BarW, TextW, Left, Right,
			X, W, bCut ? TEXT(", cut") : TEXT(""), P.X, P.W, P.bCut ? TEXT(", cut") : TEXT("")), P.X == X && P.W == W && P.bCut == bCut);
	};

	// A 400 px bar with 8 px side padding and the close button (8 + 24 + 8 kept clear at the right).
	Expect(TEXT("Short title: centered on the bar"), 400, 60, 8, 40, 170, 60, false);
	Expect(TEXT("Odd half difference: rounded"), 401, 60, 8, 40, 171, 60, false);
	Expect(TEXT("Glyphs' middle right of the box's middle: moved left by as much"), 400, 60, 8, 40, 168, 60, false, 32.f);
	Expect(TEXT("Glyphs' middle left of the box's middle: moved right by as much"), 400, 60, 8, 40, 171, 60, false, 28.6f);
	Expect(TEXT("Glyphs' middle, too long to be centered: the clearance still holds"), 400, 340, 8, 40, 20, 340, false, 160.f);
	Expect(TEXT("Just fits centered"), 400, 320, 8, 40, 40, 320, false);
	Expect(TEXT("Too long to be centered: moved left to clear the buttons"), 400, 340, 8, 40, 20, 340, false);
	Expect(TEXT("Fills the room exactly"), 400, 352, 8, 40, 8, 352, false);
	Expect(TEXT("Too long for the room: cut"), 400, 353, 8, 40, 8, 352, true);
	Expect(TEXT("No window buttons: the side padding on both sides"), 400, 384, 8, 8, 8, 384, false);
	Expect(TEXT("No room at all"), 40, 10, 8, 40, 8, 0, true);
	Expect(TEXT("No text"), 400, 0, 8, 40, 200, 0, false);

	// At every step, a 200 css px window with the close button, with both window buttons, and with none: a short title's center
	// is the bar's center within half a pixel, and the title never reaches the room kept clear.
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const int32 BarW = PersonalUISizes::CssPx(200.f, Step);
		const int32 Pad = PersonalUISizes::Px(ESize::TitleBarPadding, Step);
		const int32 Button = PersonalUISizes::Px(ESize::WindowButton, Step);
		const int32 Gap = PersonalUISizes::Px(ESize::Space2, Step);
		const int32 Space = PersonalUISizes::Px(ESize::WindowButtonSpace, Step);
		const int32 Rights[] = {Pad, Space + Button + Pad, Space + 2 * Button + Gap + Pad};
		for (const int32 Right : Rights)
		{
			for (int32 TextW = 1; TextW <= BarW; ++TextW)
			{
				const FPersonalUITitlePlace P = SPersonalUIWindow::PlaceTitle(BarW, TextW, Pad, Right);
				const bool bInside = P.X >= Pad && P.X + P.W <= BarW - Right;
				const bool bCentered = FMath::Abs((P.X + P.W / 2.0) - BarW / 2.0) <= 0.5;
				const bool bFitsCentered = FMath::RoundToInt(BarW / 2.f - TextW / 2.f) + TextW <= BarW - Right;
				if (!bInside || (bFitsCentered && !bCentered) || (P.bCut != (TextW > BarW - Pad - Right)))
				{
					AddError(FString::Printf(TEXT("%d%%, clear %d at the right, text %d: x %d, width %d%s"), Step, Right, TextW, P.X, P.W, P.bCut ? TEXT(", cut") : TEXT("")));
					break;
				}
			}
		}
	}
	return true;
}
#endif
