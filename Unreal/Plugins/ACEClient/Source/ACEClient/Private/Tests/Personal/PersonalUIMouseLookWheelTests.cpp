#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Rendering/DrawElements.h"
#include "Styling/StyleDefaults.h"
#include "Styling/WidgetStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "Personal/PersonalCamera.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIMouseLook.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"

namespace PersonalUIMouseLookWheelTests
{
	using namespace PersonalUIMouseLook;

	/** One tick of the world: mouse look, the buttons, a ConfirmWindow, and the time. */
	struct FTick
	{
		double Time;
		bool bLook;
		bool bLeftPressed;
		bool bLeftDown;
		bool bRightDown;
		/** Expected: act on a left press (select; a second within 0.5 s on the same object uses). */
		bool bLeft;
		/** Expected: running forward may go on (only checked while both buttons are held). */
		bool bRun;
	};

	struct FScenario
	{
		const TCHAR* Name;
		bool bNewInterface;
		bool bModal;
		TArray<FTick> Ticks;
	};

	/** Runs the ticks; returns the number of points checked. */
	int32 Run(FAutomationTestBase& Test, const FScenario& Scenario)
	{
		FState State;
		int32 Points = 0;
		for (int32 I = 0; I < Scenario.Ticks.Num(); ++I)
		{
			const FTick& Tick = Scenario.Ticks[I];
			FInput Input;
			Input.bNewInterface = Scenario.bNewInterface;
			Input.bModal = Scenario.bModal;
			Input.bLook = Tick.bLook;
			Input.bLeftPressed = Tick.bLeftPressed;
			Input.bLeftDown = Tick.bLeftDown;
			Input.bRightDown = Tick.bRightDown;
			Input.Now = Tick.Time;
			const FResult Result = Step(State, Input);
			const FString Where = FString::Printf(TEXT("%s, tick %d (%.2f s)"), Scenario.Name, I, Tick.Time);
			Test.TestEqual(*(Where + TEXT(": left acts")), Result.bLeft, Tick.bLeft);
			++Points;
			if (Tick.bLeftDown && Tick.bRightDown)
			{
				Test.TestEqual(*(Where + TEXT(": runs forward")), Result.bRunForward, Tick.bRun);
				++Points;
			}
		}
		return Points;
	}

	void Paint(const TSharedRef<SVirtualWindow>& Window)
	{
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			Window->SlatePrepass(1.f);
			FSlateWindowElementList Elements(Window);
			Window->PaintWindow(FSlateApplication::Get().GetCurrentTime(), 0.f, Elements, FWidgetStyle(), true);
		}
	}

	FWidgetPath PathAt(const TSharedRef<SVirtualWindow>& Window, FVector2D Point)
	{
		return FWidgetPath(Window->GetHittestGrid().GetBubblePath(Point, 0.f, false));
	}

	TSharedRef<SWidget> Panel(const TSharedRef<SWidget>& Content)
	{
		return SNew(SBorder).Visibility(EVisibility::Visible).BorderImage(FStyleDefaults::GetNoBrush()).Padding(0.f)[Content];
	}

	/** A plugin-style window with a scroll list of the given number of 20 px rows in a 200 x 150 box. */
	TSharedRef<SWidget> ScrollList(int32 Rows)
	{
		const TSharedRef<SScrollBox> Box = SNew(SScrollBox);
		for (int32 I = 0; I < Rows; ++I)
		{
			Box->AddSlot()[SNew(SBox).HeightOverride(20.f)[Panel(SNullWidget::NullWidget)]];
		}
		return Panel(SNew(SBox).WidthOverride(200.f).HeightOverride(150.f)[Box]);
	}
}

// With the new interface on: the left button during mouse look (select and use at the middle of the view, nothing behind a
// ConfirmWindow, no select while running forward), running forward only from a press made in mouse look, and where the wheel goes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIMouseLookWheelTest, "ACE.Personal.UI.MouseLookWheel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIMouseLookWheelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIMouseLookWheelTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddError(TEXT("Slate is not initialized"));
		return false;
	}
	const bool bWasActive = FPersonalNewInterface::IsActive();
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); FPersonalNewInterface::SetActive(bWasActive); };
	int32 Points = 0;

	// Mouse look and the left button. Columns: time, look, left pressed, left down, right down, expected left acts, expected run.
	// Mouse look by the right button starts on the tick the right button goes down.
	const TArray<FScenario> Scenarios = {
		{TEXT("No window: a single left click in mouse look selects on the release"), true, false, {
			{0.00, true, false, false, true, false, true},
			{0.10, true, true, true, true, false, true},
			{0.20, true, false, false, true, true, true},
			{0.40, true, false, false, true, false, true}}},
		{TEXT("No window: a double left click in mouse look selects, then acts again within 0.5 s (use)"), true, false, {
			{0.00, true, false, false, true, false, true},
			{0.10, true, true, true, true, false, true},
			{0.18, true, false, false, true, true, true},
			{0.30, true, true, true, true, false, true},
			{0.38, true, false, false, true, true, true}}},
		{TEXT("No window: holding both buttons runs forward and selects nothing"), true, false, {
			{0.00, true, false, false, true, false, true},
			{0.10, true, true, true, true, false, true},
			{0.50, true, false, true, true, false, true},
			{1.50, true, false, true, true, false, true},
			{1.60, true, false, false, true, false, true}}},
		{TEXT("No window: a press held past the click time selects nothing"), true, false, {
			{0.00, true, false, false, true, false, true},
			{0.10, true, true, true, true, false, true},
			{0.10 + ClickSeconds + 0.01, true, false, false, true, false, true}}},
		{TEXT("No window: press and release in one tick is a click"), true, false, {
			{0.00, true, false, false, true, false, true},
			{0.10, true, true, false, true, true, true}}},
		{TEXT("No window: the right button let go first ends mouse look, the click is dropped"), true, false, {
			{0.00, true, false, false, true, false, true},
			{0.10, true, true, true, true, false, true},
			{0.15, false, false, true, false, false, true},
			{0.20, false, false, false, false, false, true}}},
		{TEXT("No window: toggled mouse look without the right button acts on the press, as before"), true, false, {
			{0.00, true, false, false, false, false, true},
			{0.10, true, true, true, false, true, true},
			{0.20, true, false, false, false, false, true}}},
		{TEXT("No window: with the cursor shown the press acts at once, as before"), true, false, {
			{0.00, false, true, true, false, true, true},
			{0.10, false, false, false, false, false, true}}},
		{TEXT("Run forward does not start from a left press made with the cursor shown"), true, false, {
			{0.00, false, true, true, false, true, true},
			{0.10, true, false, true, true, false, false},
			{0.50, true, false, true, true, false, false},
			{0.60, true, false, false, true, false, true},
			{0.70, true, true, true, true, false, true},
			{1.20, true, false, true, true, false, true}}},
		{TEXT("Run forward from a left drag (orbit) and then the right button"), true, false, {
			{0.00, false, true, true, false, true, true},
			{0.10, true, false, true, false, false, true},
			{0.20, true, false, true, true, false, true},
			{0.80, true, false, true, true, false, true}}},
		{TEXT("ConfirmWindow: a left click in mouse look selects nothing"), true, true, {
			{0.00, true, false, false, true, false, true},
			{0.10, true, true, true, true, false, true},
			{0.15, true, false, false, true, false, true},
			{0.20, true, true, false, true, false, true}}},
		{TEXT("ConfirmWindow: holding both buttons runs forward"), true, true, {
			{0.00, true, false, false, true, false, true},
			{0.10, true, true, true, true, false, true},
			{1.10, true, false, true, true, false, true},
			{1.20, true, false, false, true, false, true}}},
		{TEXT("ConfirmWindow: toggled mouse look, a left press selects nothing"), true, true, {
			{0.00, true, false, false, false, false, true},
			{0.10, true, true, true, false, false, true}}},
		{TEXT("ConfirmWindow: with the cursor shown the press goes to the world's gate, which stops it"), true, true, {
			{0.00, false, true, true, false, true, true}}},
		{TEXT("ConfirmWindow: run forward does not start from a press made with the cursor shown"), true, true, {
			{0.00, false, true, true, false, true, true},
			{0.10, true, false, true, true, false, false}}},
		{TEXT("New interface off: the press acts at once in mouse look and running forward is unchanged"), false, false, {
			{0.00, false, true, true, false, true, true},
			{0.10, true, false, true, true, false, true},
			{0.20, true, false, false, true, false, true},
			{0.30, true, true, true, true, true, true},
			{0.90, true, false, true, true, false, true}}},
		{TEXT("New interface off with a ConfirmWindow counted: unchanged"), false, true, {
			{0.00, true, false, false, true, false, true},
			{0.10, true, true, true, true, true, true}}},
	};
	for (const FScenario& Scenario : Scenarios)
	{
		Points += Run(*this, Scenario);
	}

	// The wheel: which pieces use it. The pieces lie on a Visible border that stands for the retail chrome.
	const FVector2D Screen(1200.0, 800.0);
	{
		const TSharedRef<SWidget> Marked = Panel(SNullWidget::NullWidget);
		TestFalse(TEXT("Wheel: a piece is not marked until it is"), PersonalUIWheel::UsesWheel(*Marked));
		PersonalUIWheel::MarkUsesWheel(Marked);
		PersonalUIWheel::MarkUsesWheel(Marked);
		TestTrue(TEXT("Wheel: a marked piece uses the wheel"), PersonalUIWheel::UsesWheel(*Marked));
		Points += 2;
	}
	struct FPiece
	{
		const TCHAR* Name;
		TSharedRef<SWidget> Widget;
		FVector2D At;
		bool bUsesWheel;
	};
	for (const bool bModal : {false, true})
	{
		PersonalUIScale::SetTestStep(100);
		const TSharedRef<SWidget> Marked = Panel(SNew(SBox).WidthOverride(200.f).HeightOverride(150.f));
		PersonalUIWheel::MarkUsesWheel(Marked);
		const TSharedRef<SWidget> Map = Panel(SNew(SBox).WidthOverride(200.f).HeightOverride(150.f));
		Map->SetTag(TEXT("Waypoint.MapSurface"));
		const TArray<FPiece> Pieces = {
			{TEXT("a plugin window's scroll list with more rows than fit"), ScrollList(40), FVector2D(50.0, 50.0), true},
			{TEXT("a plugin window's list whose rows all fit (no scroll bar)"), ScrollList(3), FVector2D(300.0, 50.0), false},
			{TEXT("a plugin window without a list"), Panel(SNew(SBox).WidthOverride(200.f).HeightOverride(150.f)), FVector2D(550.0, 50.0), false},
			{TEXT("a new-interface piece marked as using the wheel"), Marked, FVector2D(50.0, 300.0), true},
			{TEXT("a Waypoint map"), Map, FVector2D(300.0, 300.0), true},
		};
		const TSharedRef<SConstraintCanvas> Canvas = SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible);
		for (const FPiece& Piece : Pieces)
		{
			Canvas->AddSlot().Anchors(FAnchors(0.f, 0.f)).Offset(FMargin(Piece.At.X, Piece.At.Y, 200.f, 150.f))[Piece.Widget];
		}
		const TSharedRef<SPersonalUIConfirm> Confirm = SNew(SPersonalUIConfirm).Form(FPersonalUIConfirmForm::TestForms()[0]);
		TSharedPtr<SPersonalUIModal> Modal;
		const TSharedRef<SOverlay> Content = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).Visibility(EVisibility::Visible).BorderImage(FStyleDefaults::GetNoBrush())]
			+ SOverlay::Slot()[Canvas];
		if (bModal)
		{
			Content->AddSlot()[SAssignNew(Modal, SPersonalUIModal)[Confirm]];
		}
		const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(Screen);
		Window->SetContent(Content);
		Paint(Window);

		for (const FPiece& Piece : Pieces)
		{
			const FVector2D Point = Piece.At + FVector2D(100.0, 75.0);
			// Behind a ConfirmWindow's backdrop nothing is reached: the wheel zooms the camera there.
			const bool bExpected = Piece.bUsesWheel && !bModal;
			TestEqual(*FString::Printf(TEXT("Wheel, %s: %s %s"), bModal ? TEXT("ConfirmWindow open") : TEXT("no window"), Piece.Name,
				bExpected ? TEXT("takes the wheel") : TEXT("leaves the wheel to the camera")),
				PersonalUIWheel::IsOverWheelPiece(PathAt(Window, Point)), bExpected);
			++Points;
		}
		TestFalse(*FString::Printf(TEXT("Wheel, %s: the retail chrome stand-in leaves the wheel to the camera"), bModal ? TEXT("ConfirmWindow open") : TEXT("no window")),
			PersonalUIWheel::IsOverWheelPiece(PathAt(Window, FVector2D(900.0, 700.0))));
		++Points;
		if (bModal)
		{
			const FGeometry& WindowGeometry = Confirm->GetWindow()->GetPaintSpaceGeometry();
			const FVector2D Middle = FVector2D(WindowGeometry.GetAbsolutePosition()) + FVector2D(WindowGeometry.GetAbsoluteSize()) * 0.5;
			TestFalse(TEXT("Wheel, ConfirmWindow open: over the window it goes to the camera"), PersonalUIWheel::IsOverWheelPiece(PathAt(Window, Middle)));
			const FPointerEvent Wheel(0, Middle, Middle, TSet<FKey>(), EKeys::MouseWheelAxis, 1.f, FModifierKeysState());
			TestFalse(TEXT("Wheel, ConfirmWindow open: the modal layer lets the wheel go on"), Modal->OnMouseWheel(Modal->GetPaintSpaceGeometry(), Wheel).IsEventHandled());
			// A window that uses the wheel (later stages: a scroll box in it) keeps it.
			PersonalUIWheel::MarkUsesWheel(Confirm->GetWindow().ToSharedRef());
			TestTrue(TEXT("Wheel, ConfirmWindow open: a window marked as using the wheel takes it"), PersonalUIWheel::IsOverWheelPiece(PathAt(Window, Middle)));
			Points += 3;
		}
	}

	// The marked line in ApplyCameraWheelZoom. The real cursor is over no game window here, so: unchanged while the new
	// interface is off; with it on, the answer is whether the cursor is over a piece that uses the wheel.
	FPersonalNewInterface::SetActive(false);
	TestTrue(TEXT("Wheel zoom, new interface off: over UI stays over UI"), PersonalCamera::OverUIForWheelZoom(true));
	TestFalse(TEXT("Wheel zoom, new interface off: not over UI stays so"), PersonalCamera::OverUIForWheelZoom(false));
	FPersonalNewInterface::SetActive(true);
	const bool bCursorOnPiece = PersonalUIWheel::IsOverWheelPieceAt(FSlateApplication::Get().GetCursorPos());
	TestEqual(TEXT("Wheel zoom, new interface on: over UI only over a piece that uses the wheel"), PersonalCamera::OverUIForWheelZoom(true), bCursorOnPiece);
	TestEqual(TEXT("Wheel zoom, new interface on: the same when the retail check says not over UI"), PersonalCamera::OverUIForWheelZoom(false), bCursorOnPiece);
	Points += 5;

	AddInfo(FString::Printf(TEXT("%d points checked"), Points));
	return true;
}
#endif
