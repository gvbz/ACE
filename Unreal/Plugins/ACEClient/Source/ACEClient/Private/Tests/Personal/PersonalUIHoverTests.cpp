#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/HittestGrid.h"
#include "Layout/WidgetPath.h"
#include "Rendering/DrawElements.h"
#include "Styling/WidgetStyle.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SVirtualWindow.h"
#include "Styling/StyleDefaults.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWidgets.h"

namespace PersonalUIHoverTests
{
	/**
	 * The world's rule, as in AACEPlayerController::IsMouseOverBlockingUI (ACEPlayerController.cpp): from the top widget under
	 * the cursor down, a Visible widget of these types stops the world's hover tooltip, hover highlight and click.
	 * Update this copy if that list changes.
	 */
	bool IsBlockingType(const SWidget& W)
	{
		const FString Type = W.GetTypeAsString();
		return W.GetTag() == TEXT("Waypoint.MapSurface")
			|| Type == TEXT("SButton")
			|| Type == TEXT("SBorder")
			|| Type == TEXT("SImage")
			|| Type == TEXT("SScrollBar")
			|| Type == TEXT("SScrollBox")
			|| Type.Contains(TEXT("EditableText"))
			|| Type.Contains(TEXT("RetailTextEntry"))
			|| Type.Contains(TEXT("SCheckBox"))
			|| Type.Contains(TEXT("SSlider"))
			|| Type.Contains(TEXT("SCombo"));
	}

	struct FHit
	{
		/** Slate found a widget path at the point. */
		bool bPath = false;
		/** The world's rule stops there. */
		bool bBlocked = false;
		/** The widget that stops it is a new-interface blocker. */
		bool bByBlocker = false;
	};

	/** What the world's check sees at a point: Slate's hit-test path there (as LocateWindowUnderMouse), then the rule. */
	FHit At(const TSharedRef<SVirtualWindow>& Window, FVector2D Point)
	{
		FHit Hit;
		const TArray<FWidgetAndPointer> Path = Window->GetHittestGrid().GetBubblePath(Point, 0.f, false);
		Hit.bPath = Path.Num() > 0;
		for (int32 I = Path.Num() - 1; I >= 0; --I)
		{
			const SWidget& W = *Path[I].Widget;
			if (W.GetVisibility() == EVisibility::Visible && IsBlockingType(W))
			{
				Hit.bBlocked = true;
				Hit.bByBlocker = W.GetTag() == PersonalUIHit::BlockerTag;
				break;
			}
		}
		return Hit;
	}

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
}

// ---------------------------------------------------------------------------------------------------------------------------

// The world's hover tooltip and highlight stop over a new-interface window, and everywhere while a ConfirmWindow's modal
// layer is open.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHoverTest, "ACE.Personal.UI.Hover",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHoverTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHoverTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddError(TEXT("Slate is not initialized"));
		return false;
	}
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };

	const FVector2D Screen(1200.0, 800.0);
	const TCHAR* Edges[] = {TEXT("left"), TEXT("top"), TEXT("right"), TEXT("bottom")};
	int32 Points = 0;

	for (const int32 Step : {80, 160})
	{
		PersonalUIScale::SetTestStep(Step);
		for (const FPersonalUIConfirmForm& Form : FPersonalUIConfirmForm::TestForms())
		{
			for (const bool bModal : {false, true})
			{
				const FString Case = FString::Printf(TEXT("%s at %d%%, %s"), *Form.Name, Step, bModal ? TEXT("modal") : TEXT("window only"));
				const TSharedRef<SPersonalUIConfirm> Confirm = SNew(SPersonalUIConfirm).Form(Form);
				// As in the game: the new interface's layer (an empty canvas that takes no clicks), with the piece in a slot.
				const TSharedRef<SConstraintCanvas> Layer = SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible);
				TSharedPtr<SWidget> Host;
				if (bModal)
				{
					Host = SNew(SPersonalUIModal)[Confirm];
				}
				else
				{
					Host = SNew(SPersonalUIScaler)[SNew(SPersonalUISnapCenter)[Confirm]];
				}
				Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(1000)[Host.ToSharedRef()];
				const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(Screen);
				Window->SetContent(Layer);
				Paint(Window);

				// Without the blocker the world's rule would not stop at any of the pieces' own widgets.
				TestFalse(*(Case + TEXT(": the window's own type is not on the world's list")), IsBlockingType(*Confirm->GetWindow()));
				TestFalse(*(Case + TEXT(": the modal layer's own type is not on the world's list")), bModal && IsBlockingType(*Host));
				for (const TSharedPtr<SPersonalUIButton>& Button : Confirm->GetButtons())
				{
					TestFalse(*(Case + TEXT(": a button's own type is not on the world's list")), IsBlockingType(*Button));
				}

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
				for (const TPair<FString, FVector2D>& Point : Inside)
				{
					const FHit Hit = At(Window, Point.Value);
					TestTrue(*FString::Printf(TEXT("%s: %s has a hit-test path"), *Case, *Point.Key), Hit.bPath);
					TestTrue(*FString::Printf(TEXT("%s: no world hover over the %s"), *Case, *Point.Key), Hit.bBlocked && Hit.bByBlocker);
					++Points;
				}

				// Outside the window: 3 px beyond each edge, and the screen's corners.
				const FVector2D Mid = Box.GetCenter();
				const TArray<FVector2D> Outside = {
					FVector2D(Box.Min.X - 3.0, Mid.Y), FVector2D(Mid.X, Box.Min.Y - 3.0),
					FVector2D(Box.Max.X + 3.0, Mid.Y), FVector2D(Mid.X, Box.Max.Y + 3.0),
					FVector2D(5.0, 5.0), Screen - FVector2D(5.0, 5.0)};
				for (int32 I = 0; I < Outside.Num(); ++I)
				{
					const FString Where = I < 4 ? FString::Printf(TEXT("3 px beyond the %s edge"), Edges[I]) : FString(I == 4 ? TEXT("the screen's top left") : TEXT("the screen's bottom right"));
					const FHit Hit = At(Window, Outside[I]);
					if (bModal)
					{
						// The modal layer covers the whole screen: its own blocker stops the world's hover everywhere.
						TestTrue(*FString::Printf(TEXT("%s: no world hover at %s"), *Case, *Where), Hit.bBlocked && Hit.bByBlocker);
					}
					else
					{
						TestFalse(*FString::Printf(TEXT("%s: the world hovers at %s"), *Case, *Where), Hit.bBlocked);
					}
					++Points;
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d points checked"), Points));
	return true;
}

// The retail stat, spell and map tooltips (UACEUIGameplayBinder::GetStatTooltipAt) are skipped while the cursor is over a
// new-interface piece, and work as before everywhere else and while the new interface is off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIRetailTooltipsTest, "ACE.Personal.UI.RetailTooltips",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIRetailTooltipsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHoverTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddError(TEXT("Slate is not initialized"));
		return false;
	}
	const bool bWasActive = FPersonalNewInterface::IsActive();
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); FPersonalNewInterface::SetActive(bWasActive); };

	const FVector2D Screen(1200.0, 800.0);
	int32 Points = 0;
	// What GetStatTooltipAt's line decides from the hit-test path at a point (as LocateWindowUnderMouse gives it).
	auto Skips = [](const TSharedRef<SVirtualWindow>& Window, FVector2D Point)
	{
		return PersonalUIHit::IsOverPiece(FWidgetPath(Window->GetHittestGrid().GetBubblePath(Point, 0.f, false)));
	};

	for (const int32 Step : {80, 160})
	{
		PersonalUIScale::SetTestStep(Step);
		for (const FPersonalUIConfirmForm& Form : FPersonalUIConfirmForm::TestForms())
		{
			for (const bool bModal : {false, true})
			{
				const FString Case = FString::Printf(TEXT("%s at %d%%, %s"), *Form.Name, Step, bModal ? TEXT("modal") : TEXT("window only"));
				const TSharedRef<SPersonalUIConfirm> Confirm = SNew(SPersonalUIConfirm).Form(Form);
				// Under the new interface's layer, a Visible border over the whole screen stands for the retail chrome and the
				// plugin windows, which the world's rule stops on but which are not new-interface pieces.
				const TSharedRef<SConstraintCanvas> Layer = SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible);
				TSharedPtr<SWidget> Host;
				if (bModal)
				{
					Host = SNew(SPersonalUIModal)[Confirm];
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
				const TArray<FVector2D> Inside = {Box.GetCenter(), Box.Min + FVector2D(2.0, 2.0), Box.Max - FVector2D(2.0, 2.0),
					BoxOf(Confirm->GetTextBox()).GetCenter(), BoxOf(Confirm->GetButtons().Last()).GetCenter()};
				for (const FVector2D& Point : Inside)
				{
					TestTrue(*FString::Printf(TEXT("%s: no retail tooltip at %s inside the window"), *Case, *Point.ToString()), Skips(Window, Point));
					++Points;
				}
				const FVector2D Mid = Box.GetCenter();
				const TArray<FVector2D> Outside = {FVector2D(Box.Min.X - 3.0, Mid.Y), FVector2D(Mid.X, Box.Max.Y + 3.0), FVector2D(5.0, 5.0), Screen - FVector2D(5.0, 5.0)};
				for (const FVector2D& Point : Outside)
				{
					// The modal layer covers the screen; a window alone leaves the rest to the retail tooltips.
					TestEqual(*FString::Printf(TEXT("%s: retail tooltip skipped at %s outside the window"), *Case, *Point.ToString()), Skips(Window, Point), bModal);
					++Points;
				}
			}
		}
	}

	// The retail chrome or a plugin window alone (no new-interface piece): the tooltips as before.
	{
		const TSharedRef<SVirtualWindow> Window = SNew(SVirtualWindow).Size(Screen);
		Window->SetContent(SNew(SBorder).Visibility(EVisibility::Visible).BorderImage(FStyleDefaults::GetNoBrush()));
		Paint(Window);
		TestTrue(TEXT("Retail chrome alone: a hit-test path"), Window->GetHittestGrid().GetBubblePath(FVector2D(600.0, 400.0), 0.f, false).Num() > 0);
		TestFalse(TEXT("Retail chrome alone: retail tooltip shown"), Skips(Window, FVector2D(600.0, 400.0)));
		++Points;
	}

	// The real check over the game's windows: never while the new interface is off; nothing where no window is.
	FPersonalNewInterface::SetActive(false);
	for (const FVector2D& Point : {FVector2D(5.0, 5.0), FVector2D(600.0, 400.0), FVector2D(-100000.0, -100000.0)})
	{
		TestFalse(*FString::Printf(TEXT("New interface off: retail tooltip shown at %s"), *Point.ToString()), FPersonalNewInterface::IsCursorOverPiece(Point));
		++Points;
	}
	FPersonalNewInterface::SetActive(true);
	TestFalse(TEXT("New interface on, no window at the point: retail tooltip shown"), FPersonalNewInterface::IsCursorOverPiece(FVector2D(-100000.0, -100000.0)));
	++Points;
	AddInfo(FString::Printf(TEXT("%d points checked"), Points));
	return true;
}
#endif
