#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "ACEInputBindings.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/InputChord.h"
#include "Input/Events.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Rendering/DrawElements.h"
#include "Styling/StyleDefaults.h"
#include "Styling/WidgetStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SVirtualWindow.h"
#include "Personal/PersonalCamera.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIModalCamera.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWidgets.h"

namespace PersonalUIModalCameraTests
{
	using PersonalUIModalCamera::ESpot;

	/** Lays out and paints the window, which fills its hit-test grid as on screen. Nothing is drawn: no renderer is needed. */
	void Paint(const TSharedRef<SVirtualWindow>& Window)
	{
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			Window->SlatePrepass(1.f);
			FSlateWindowElementList Elements(Window);
			Window->PaintWindow(FSlateApplication::Get().GetCurrentTime(), 0.f, Elements, FWidgetStyle(), true);
		}
	}

	FBox2D BoxOf(const TSharedPtr<SWidget>& Widget)
	{
		const FGeometry& G = Widget->GetPaintSpaceGeometry();
		const FVector2D P = FVector2D(G.GetAbsolutePosition()), S = FVector2D(G.GetAbsoluteSize());
		return FBox2D(P, P + S);
	}

	/** Slate's hit-test path at a point, as LocateWindowUnderMouse gives it. */
	FWidgetPath PathAt(const TSharedRef<SVirtualWindow>& Window, FVector2D Point)
	{
		return FWidgetPath(Window->GetHittestGrid().GetBubblePath(Point, 0.f, false));
	}

	FPointerEvent Mouse(FVector2D Point, const FKey& Button)
	{
		return FPointerEvent(0, Point, Point, TSet<FKey>{Button}, Button, 0.f, FModifierKeysState());
	}

	const TCHAR* SpotName(ESpot Spot)
	{
		return Spot == ESpot::Backdrop ? TEXT("backdrop") : Spot == ESpot::Window ? TEXT("window") : TEXT("none");
	}
}

// While a ConfirmWindow's modal layer is open, a camera button pressed outside the window goes on to the game for the camera,
// the world's gate still stops world actions there, and inside the window every press stays with the window.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIModalCameraTest, "ACE.Personal.UI.ModalCamera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIModalCameraTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIModalCameraTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddError(TEXT("Slate is not initialized"));
		return false;
	}
	const bool bWasActive = FPersonalNewInterface::IsActive();
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); FPersonalNewInterface::SetActive(bWasActive); };

	// Hold mouse look: middle by default; the test follows the keymap in use.
	const bool bMiddleLooks = ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("CameraInstantMouseLook")), FInputChord(EKeys::MiddleMouseButton));
	AddInfo(FString::Printf(TEXT("Hold mouse look is %son the middle button"), bMiddleLooks ? TEXT("") : TEXT("not ")));
	struct FButton
	{
		FKey Key;
		bool bCamera;
	};
	const TArray<FButton> Buttons = {
		{EKeys::RightMouseButton, true}, {EKeys::LeftMouseButton, true}, {EKeys::MiddleMouseButton, bMiddleLooks},
		{EKeys::ThumbMouseButton, ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("CameraInstantMouseLook")), FInputChord(EKeys::ThumbMouseButton))}};

	const FVector2D Screen(1200.0, 800.0);
	const TCHAR* Edges[] = {TEXT("left"), TEXT("top"), TEXT("right"), TEXT("bottom")};
	int32 Points = 0;
	const int32 OpenBefore = SPersonalUIModal::NumOpen();

	for (const int32 Step : {80, 160})
	{
		PersonalUIScale::SetTestStep(Step);
		for (const FPersonalUIConfirmForm& Form : FPersonalUIConfirmForm::TestForms())
		{
			for (const bool bModal : {false, true})
			{
				const FString Case = FString::Printf(TEXT("%s at %d%%, %s"), *Form.Name, Step, bModal ? TEXT("modal") : TEXT("window only"));
				const TSharedRef<SPersonalUIConfirm> Confirm = SNew(SPersonalUIConfirm).Form(Form);
				// As in the game: the new interface's layer over a Visible border that stands for the retail chrome.
				const TSharedRef<SConstraintCanvas> Layer = SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible);
				TSharedPtr<SPersonalUIModal> Modal;
				TSharedPtr<SWidget> Host;
				if (bModal)
				{
					Host = SAssignNew(Modal, SPersonalUIModal)[Confirm];
					TestEqual(*(Case + TEXT(": the modal layer is counted as open")), SPersonalUIModal::NumOpen(), OpenBefore + 1);
				}
				else
				{
					Host = SNew(SPersonalUIScaler)[SNew(SPersonalUISnapCenter)[Confirm]];
				}
				Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(1000)[Host.ToSharedRef()];
				const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(Screen);
				Window->SetContent(SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SBorder).Visibility(EVisibility::Visible).BorderImage(FStyleDefaults::GetNoBrush())]
					+ SOverlay::Slot()[Layer]);
				Paint(Window);

				const FBox2D Box = BoxOf(Confirm->GetWindow());
				if (!TestTrue(*(Case + TEXT(": the window is laid out inside the screen")),
					Box.GetSize().X > 50.0 && Box.GetSize().Y > 50.0 && Box.Min.X > 10.0 && Box.Min.Y > 10.0
					&& Box.Max.X < Screen.X - 10.0 && Box.Max.Y < Screen.Y - 10.0))
				{
					continue;
				}

				// Inside the window: the middle, 2 px in from each corner, the text, each button and the close button.
				TArray<TPair<FString, FVector2D>> Inside = {
					{TEXT("middle"), Box.GetCenter()},
					{TEXT("top left corner"), Box.Min + FVector2D(2.0, 2.0)},
					{TEXT("top right corner"), FVector2D(Box.Max.X - 2.0, Box.Min.Y + 2.0)},
					{TEXT("bottom left corner"), FVector2D(Box.Min.X + 2.0, Box.Max.Y - 2.0)},
					{TEXT("bottom right corner"), Box.Max - FVector2D(2.0, 2.0)},
					{TEXT("text"), BoxOf(Confirm->GetTextBox()).GetCenter()},
				};
				for (int32 I = 0; I < Confirm->GetButtons().Num(); ++I)
				{
					Inside.Add({FString::Printf(TEXT("button %d"), I + 1), BoxOf(Confirm->GetButtons()[I]).GetCenter()});
				}
				if (const TSharedPtr<SPersonalUIWindowButton> Close = Confirm->GetWindow()->GetCloseButton())
				{
					Inside.Add({TEXT("close button"), BoxOf(Close).GetCenter()});
				}
				// Outside the window: 3 px beyond each edge, and the screen's corners.
				const FVector2D Mid = Box.GetCenter();
				TArray<TPair<FString, FVector2D>> Outside = {
					{FString::Printf(TEXT("3 px beyond the %s edge"), Edges[0]), FVector2D(Box.Min.X - 3.0, Mid.Y)},
					{FString::Printf(TEXT("3 px beyond the %s edge"), Edges[1]), FVector2D(Mid.X, Box.Min.Y - 3.0)},
					{FString::Printf(TEXT("3 px beyond the %s edge"), Edges[2]), FVector2D(Box.Max.X + 3.0, Mid.Y)},
					{FString::Printf(TEXT("3 px beyond the %s edge"), Edges[3]), FVector2D(Mid.X, Box.Max.Y + 3.0)},
					{TEXT("the screen's top left"), FVector2D(5.0, 5.0)},
					{TEXT("the screen's bottom right"), Screen - FVector2D(5.0, 5.0)},
				};

				for (const bool bIn : {true, false})
				{
					for (const TPair<FString, FVector2D>& Point : bIn ? Inside : Outside)
					{
						const FString Where = FString::Printf(TEXT("%s: %s"), *Case, *Point.Key);
						const FWidgetPath Path = PathAt(Window, Point.Value);
						const ESpot Spot = PersonalUIModalCamera::SpotOf(Path);
						const ESpot Expected = bIn ? ESpot::Window : bModal ? ESpot::Backdrop : ESpot::None;
						TestTrue(*FString::Printf(TEXT("%s is on the %s (found %s)"), *Where, SpotName(Expected), SpotName(Spot)), Spot == Expected);
						++Points;
						if (!bModal)
						{
							continue;
						}
						// The world's gate (a Visible SBorder on the path) still stops at a new-interface blocker everywhere: no select, use,
						// identify or hover tooltip from the press.
						TestTrue(*(Where + TEXT(": the world's gate still stops world actions")), PersonalUIHit::IsOverPiece(Path));
						// The modal's own window test agrees with the hit-test path.
						TestEqual(*(Where + TEXT(": the modal sees the point on its window as the path does")), Modal->IsOverWindow(Point.Value), bIn);
						for (const FButton& Button : Buttons)
						{
							const FPointerEvent Event = Mouse(Point.Value, Button.Key);
							const bool bThrough = !bIn && Button.bCamera;
							const FString What = FString::Printf(TEXT("%s, %s"), *Where, *Button.Key.ToString());
							TestEqual(*(What + TEXT(": press goes on to the game")), !Modal->OnMouseButtonDown(Modal->GetPaintSpaceGeometry(), Event).IsEventHandled(), bThrough);
							TestEqual(*(What + TEXT(": double click goes on to the game")), !Modal->OnMouseButtonDoubleClick(Modal->GetPaintSpaceGeometry(), Event).IsEventHandled(), bThrough);
							TestEqual(*(What + TEXT(": release goes on to the game")), !Modal->OnMouseButtonUp(Modal->GetPaintSpaceGeometry(), Event).IsEventHandled(), Button.bCamera);
						}
						const FPointerEvent Wheel(0, Point.Value, Point.Value, TSet<FKey>(), EKeys::MouseWheelAxis, 1.f, FModifierKeysState());
						TestFalse(*(Where + TEXT(": the wheel goes on to the camera zoom")), Modal->OnMouseWheel(Modal->GetPaintSpaceGeometry(), Wheel).IsEventHandled());
					}
				}
			}
			TestEqual(*FString::Printf(TEXT("%s at %d%%: the modal layer is no longer counted once gone"), *Form.Name, Step), SPersonalUIModal::NumOpen(), OpenBefore);
		}
	}

	// The retail chrome alone: not a new-interface piece.
	{
		const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(Screen);
		Window->SetContent(SNew(SBorder).Visibility(EVisibility::Visible).BorderImage(FStyleDefaults::GetNoBrush()));
		Paint(Window);
		TestTrue(TEXT("Retail chrome alone: none"), PersonalUIModalCamera::SpotOf(PathAt(Window, FVector2D(600.0, 400.0))) == ESpot::None);
		++Points;
	}

	// The preprocessor: while a modal layer is open, a second button that is not a camera button is eaten. Camera buttons go
	// on (running forward with both; the world selects nothing behind the window). Slate adds the button to its pressed set
	// before the preprocessors see the press.
	const FKey R = EKeys::RightMouseButton, L = EKeys::LeftMouseButton, M = EKeys::MiddleMouseButton, T = EKeys::ThumbMouseButton;
	const bool bThumbLooks = Buttons[3].bCamera;
	struct FPress
	{
		int32 Modals;
		TSet<FKey> Pressed;
		FKey Button;
		bool bEaten;
		const TCHAR* Name;
	};
	const TArray<FPress> Presses = {
		{1, {R}, R, false, TEXT("right alone, modal open")},
		{1, {L}, L, false, TEXT("left alone, modal open")},
		{1, {R, L}, L, false, TEXT("left while right is held, modal open")},
		{1, {L, R}, R, false, TEXT("right while left is held, modal open")},
		{1, {R, M}, M, !bMiddleLooks, TEXT("middle while right is held, modal open")},
		{1, {R, T}, T, !bThumbLooks, TEXT("thumb while right is held, modal open")},
		{2, {M, R}, R, false, TEXT("right while middle is held, two modals open")},
		{1, {M}, M, false, TEXT("middle alone, modal open (the layer blocks it)")},
		{1, {}, R, false, TEXT("right, not yet in the pressed set, modal open")},
		{0, {R, L}, L, false, TEXT("left while right is held, no modal")},
		{0, {R, M}, M, false, TEXT("middle while right is held, no modal")},
		{0, {L}, L, false, TEXT("left alone, no modal")},
	};
	for (const FPress& Press : Presses)
	{
		TestEqual(*FString::Printf(TEXT("Preprocessor: %s"), Press.Name),
			PersonalUIModalCamera::EatsPress(Press.Modals, Press.Pressed, Mouse(FVector2D(600.0, 400.0), Press.Button)), Press.bEaten);
		++Points;
	}

	// The world's "over UI" for the camera buttons (the marked line in UpdateMouseLook). The backdrop branch reads the real
	// cursor over the game window, so here only what holds anywhere: unchanged while the new interface is off, false stays false,
	// and no retail window without the retail interface.
	FPersonalNewInterface::SetActive(false);
	TestTrue(TEXT("Over UI, new interface off: true stays true"), PersonalCamera::OverUIForMouseLook(true, nullptr));
	TestFalse(TEXT("Over UI, new interface off: false stays false"), PersonalCamera::OverUIForMouseLook(false, nullptr));
	FPersonalNewInterface::SetActive(true);
	TestFalse(TEXT("Over UI, new interface on: false stays false"), PersonalCamera::OverUIForMouseLook(false, nullptr));
	if (PersonalUIModalCamera::SpotAt(FSlateApplication::Get().GetCursorPos()) != ESpot::Backdrop)
	{
		TestTrue(TEXT("Over UI, new interface on, cursor not on a modal backdrop: true stays true"), PersonalCamera::OverUIForMouseLook(true, nullptr));
	}
	TestFalse(TEXT("No retail window without the retail interface"), FPersonalNewInterface::IsRetailWindowAt(nullptr, FVector2D(600.0, 400.0)));
	Points += 5;

	AddInfo(FString::Printf(TEXT("%d points checked"), Points));
	return true;
}
#endif
