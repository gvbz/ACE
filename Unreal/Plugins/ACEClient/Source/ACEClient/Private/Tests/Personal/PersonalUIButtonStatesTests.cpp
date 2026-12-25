#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Misc/ScopeExit.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Layout/Geometry.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"

namespace PersonalUIButtonStatesTests
{
	const TCHAR* LookName(EPersonalUIPressLook Look)
	{
		return Look == EPersonalUIPressLook::Held ? TEXT("held") : Look == EPersonalUIPressLook::Hover ? TEXT("hover") : TEXT("ready");
	}

	/**
	 * The mouse as Slate sends it to a piece at 10,10 (100 x 40): moving onto it gives OnMouseEnter, then OnMouseMove; moving
	 * off while held gives OnMouseMove (the piece has the mouse captured), then OnMouseLeave; off while not held, OnMouseLeave.
	 */
	struct FMouse
	{
		TSharedRef<SPersonalUIPressable> Piece;
		FGeometry Geometry = FGeometry::MakeRoot(FVector2f(100.f, 40.f), FSlateLayoutTransform(FVector2f(10.f, 10.f)));
		FVector2D On = FVector2D(60.0, 30.0);
		FVector2D Off = FVector2D(300.0, 300.0);
		bool bOn = false;

		explicit FMouse(const TSharedRef<SPersonalUIPressable>& InPiece) : Piece(InPiece) {}

		FPointerEvent Event(FKey Button) const
		{
			const FVector2D At = bOn ? On : Off;
			TSet<FKey> Pressed;
			if (Button.IsValid())
			{
				Pressed.Add(Button);
			}
			return FPointerEvent(0, At, At, Pressed, Button, 0.f, FModifierKeysState());
		}
		void MoveOn()
		{
			bOn = true;
			Piece->OnMouseEnter(Geometry, Event(EKeys::Invalid));
			Piece->OnMouseMove(Geometry, Event(EKeys::Invalid));
		}
		void MoveOff()
		{
			bOn = false;
			if (Piece->GetPress().IsHeld())
			{
				Piece->OnMouseMove(Geometry, Event(EKeys::Invalid));
			}
			Piece->OnMouseLeave(Event(EKeys::Invalid));
		}
		void Down(FKey Button = EKeys::LeftMouseButton) { Piece->OnMouseButtonDown(Geometry, Event(Button)); }
		void Up(FKey Button = EKeys::LeftMouseButton) { Piece->OnMouseButtonUp(Geometry, Event(Button)); }
	};
}

// Hover, held and release for the red, grey and window buttons, the shared rules alone, and every look's texture.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIButtonStatesTest, "ACE.Personal.UI.ButtonStates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIButtonStatesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIButtonStatesTests;
	using ELook = EPersonalUIPressLook;
	FPersonalUIStyle::SetDataDirForTests(FString());
	PersonalUIScale::SetTestStep(120);
	ON_SCOPE_EXIT
	{
		PersonalUIScale::SetTestStep(0);
	};

	// The rules alone.
	{
		FPersonalUIPress Press;
		TestTrue(TEXT("Rules: ready at first"), Press.Look(true) == ELook::Ready);
		Press.SetOver(true);
		TestTrue(TEXT("Rules: hover with the cursor on it"), Press.Look(true) == ELook::Hover);
		TestTrue(TEXT("Rules: a press starts"), Press.Down(true));
		TestTrue(TEXT("Rules: held"), Press.Look(true) == ELook::Held);
		Press.SetOver(false);
		TestTrue(TEXT("Rules: ready when the cursor moves off while held"), Press.Look(true) == ELook::Ready);
		Press.SetOver(true);
		TestTrue(TEXT("Rules: held again when it comes back"), Press.Look(true) == ELook::Held);
		TestTrue(TEXT("Rules: release over it acts"), Press.Up(true, true));
		TestFalse(TEXT("Rules: a second release does not act"), Press.Up(true, true));
		Press.Down(true);
		TestFalse(TEXT("Rules: release off it does not act"), Press.Up(false, true));
		Press.Down(true);
		Press.Cancel();
		TestFalse(TEXT("Rules: no act after the press was cancelled"), Press.Up(true, true));
		Press.SetOver(true);
		TestFalse(TEXT("Rules: no press when it cannot act"), Press.Down(false));
		TestTrue(TEXT("Rules: no hover when it cannot act"), Press.Look(false) == ELook::Ready);
		TestFalse(TEXT("Rules: no act when it cannot act"), Press.Up(true, false));
	}

	struct FCase
	{
		FString Name;
		TSharedRef<SPersonalUIPressable> Piece;
		int32* Acts;
		/** The texture the piece paints now. */
		TFunction<FName()> Brush;
		/** The textures for ready, hover and held. */
		FName Expected[3];
		/** The texture while disabled. */
		FName Disabled;
	};
	int32 RedActs = 0, RedLowActs = 0, GreyActs = 0, GreyLowActs = 0, MenuActs = 0, CloseActs = 0, MinimizeActs = 0;
	auto MakeButton = [](EPersonalUIButtonColor Color, bool bLow, int32& Acts)
	{
		return SNew(SPersonalUIButton).Text(FText::FromString(TEXT("Ok"))).Color(Color).bLow(bLow)
			.OnClicked(FSimpleDelegate::CreateLambda([&Acts] { ++Acts; }));
	};
	auto ButtonCase = [&MakeButton](const TCHAR* Name, EPersonalUIButtonColor Color, bool bLow, int32& Acts) -> FCase
	{
		const TSharedRef<SPersonalUIButton> Button = MakeButton(Color, bLow, Acts);
		using S = EPersonalUIButtonState;
		return {Name, Button, &Acts, [Button, Color, bLow] { return SPersonalUIButton::BrushName(Color, bLow, Button->GetState()); },
			{SPersonalUIButton::BrushName(Color, bLow, S::Ready), SPersonalUIButton::BrushName(Color, bLow, S::Hover), SPersonalUIButton::BrushName(Color, bLow, S::Pressed)}, SPersonalUIButton::BrushName(Color, bLow, S::Disabled)};
	};
	auto WindowCase = [](const TCHAR* Name, EPersonalUIWindowButton Kind, int32& Acts) -> FCase
	{
		const TSharedRef<SPersonalUIWindowButton> Button = SNew(SPersonalUIWindowButton).Kind(Kind)
			.OnClicked(FSimpleDelegate::CreateLambda([&Acts] { ++Acts; }));
		return {Name, Button, &Acts, [Button, Kind] { return SPersonalUIWindowButton::BrushName(Kind, Button->GetLook()); },
			{SPersonalUIWindowButton::BrushName(Kind, ELook::Ready), SPersonalUIWindowButton::BrushName(Kind, ELook::Hover), SPersonalUIWindowButton::BrushName(Kind, ELook::Held)}, SPersonalUIWindowButton::BrushName(Kind, ELook::Ready)};
	};
	TArray<FCase> Cases;
	Cases.Add(ButtonCase(TEXT("red"), EPersonalUIButtonColor::Red, false, RedActs));
	Cases.Add(ButtonCase(TEXT("red low-profile"), EPersonalUIButtonColor::Red, true, RedLowActs));
	Cases.Add(ButtonCase(TEXT("grey"), EPersonalUIButtonColor::Grey, false, GreyActs));
	Cases.Add(ButtonCase(TEXT("grey low-profile"), EPersonalUIButtonColor::Grey, true, GreyLowActs));
	Cases.Add(ButtonCase(TEXT("menu"), EPersonalUIButtonColor::Menu, false, MenuActs));
	Cases.Add(WindowCase(TEXT("close"), EPersonalUIWindowButton::Close, CloseActs));
	Cases.Add(WindowCase(TEXT("minimize"), EPersonalUIWindowButton::Minimize, MinimizeActs));

	// The three looks are three different baked textures, read at every step.
	const TCHAR* Expected[][3] = {
		{TEXT("button_red"), TEXT("button_red_hover"), TEXT("button_red_pressed")},
		{TEXT("button_red_low"), TEXT("button_red_low_hover"), TEXT("button_red_low_pressed")},
		{TEXT("button_grey"), TEXT("button_grey_hover"), TEXT("button_grey_pressed")},
		{TEXT("button_grey_low"), TEXT("button_grey_low_hover"), TEXT("button_grey_low_pressed")},
		{TEXT("button_menu"), TEXT("button_menu_hover"), TEXT("button_menu_pressed")},
		{TEXT("winbtn_close"), TEXT("winbtn_close_hover"), TEXT("winbtn_close_held")},
		{TEXT("winbtn_minimize"), TEXT("winbtn_minimize_hover"), TEXT("winbtn_minimize_held")},
	};
	for (int32 C = 0; C < Cases.Num(); ++C)
	{
		for (int32 L = 0; L < 3; ++L)
		{
			TestEqual(FString::Printf(TEXT("%s, %s: texture"), *Cases[C].Name, LookName(ELook(L))), Cases[C].Expected[L], FName(Expected[C][L]));
		}
	}
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		for (const FCase& Case : Cases)
		{
			for (const FName& Piece : Case.Expected)
			{
				TestFalse(FString::Printf(TEXT("%s at %d%% is read"), *Piece.ToString(), Step), FPersonalUIStyle::Get().IsFallback(Piece));
			}
		}
	}
	PersonalUIScale::SetTestStep(120);
	// Disabled and waiting looks (no hover).
	TestEqual(TEXT("Red disabled texture"), SPersonalUIButton::BrushName(EPersonalUIButtonColor::Red, false, EPersonalUIButtonState::Disabled), FName(TEXT("button_red_disabled")));
	TestEqual(TEXT("Grey disabled texture"), SPersonalUIButton::BrushName(EPersonalUIButtonColor::Grey, false, EPersonalUIButtonState::Disabled), FName(TEXT("button_grey_disabled")));
	for (const EPersonalUIButtonState State : {EPersonalUIButtonState::Disabled, EPersonalUIButtonState::Waiting})
	{
		TestEqual(TEXT("Red low-profile not-available texture"), SPersonalUIButton::BrushName(EPersonalUIButtonColor::Red, true, State), FName(TEXT("button_red_low_disabled")));
		TestEqual(TEXT("Grey low-profile not-available texture"), SPersonalUIButton::BrushName(EPersonalUIButtonColor::Grey, true, State), FName(TEXT("button_grey_low_disabled")));
	}

	for (FCase& Case : Cases)
	{
		FMouse Mouse(Case.Piece);
		auto Check = [&](const TCHAR* When, ELook Look, int32 Acts)
		{
			TestTrue(FString::Printf(TEXT("%s, %s: look %s (is %s)"), *Case.Name, When, LookName(Look), LookName(Case.Piece->GetLook())), Case.Piece->GetLook() == Look);
			TestEqual(FString::Printf(TEXT("%s, %s: texture"), *Case.Name, When), Case.Brush(), Case.Piece->IsEnabled() ? Case.Expected[int32(Look)] : Case.Disabled);
			TestEqual(FString::Printf(TEXT("%s, %s: acted %d times"), *Case.Name, When, Acts), *Case.Acts, Acts);
		};
		Check(TEXT("at first"), ELook::Ready, 0);

		// 1. Press and release over it: acts once.
		Mouse.MoveOn();
		Check(TEXT("1, cursor on it"), ELook::Hover, 0);
		Mouse.Down();
		Check(TEXT("1, pressed"), ELook::Held, 0);
		Mouse.Up();
		Check(TEXT("1, released over it"), ELook::Hover, 1);
		Mouse.Up();
		Check(TEXT("1, a second release"), ELook::Hover, 1);

		// 2. Press, move off, release: nothing.
		Mouse.Down();
		Check(TEXT("2, pressed"), ELook::Held, 1);
		Mouse.MoveOff();
		Check(TEXT("2, moved off while held"), ELook::Ready, 1);
		Mouse.Up();
		Check(TEXT("2, released off it"), ELook::Ready, 1);

		// 3. Press, move off, move back, release: acts.
		Mouse.MoveOn();
		Mouse.Down();
		Mouse.MoveOff();
		Check(TEXT("3, moved off while held"), ELook::Ready, 1);
		Mouse.MoveOn();
		Check(TEXT("3, moved back while held"), ELook::Held, 1);
		Mouse.Up();
		Check(TEXT("3, released over it"), ELook::Hover, 2);

		// 4. A press that began elsewhere, released over it; the right button; a lost capture: nothing.
		Mouse.MoveOff();
		Mouse.MoveOn();
		Mouse.Up();
		Check(TEXT("4, released over it after a press elsewhere"), ELook::Hover, 2);
		Mouse.Down(EKeys::RightMouseButton);
		Check(TEXT("4, right button down"), ELook::Hover, 2);
		Mouse.Up(EKeys::RightMouseButton);
		Check(TEXT("4, right button up"), ELook::Hover, 2);
		Mouse.Down();
		Case.Piece->OnMouseCaptureLost(FCaptureLostEvent(0, 0));
		Check(TEXT("4, capture lost while held"), ELook::Hover, 2);
		Mouse.Up();
		Check(TEXT("4, released after the capture was lost"), ELook::Hover, 2);

		// 5. Disabled: no hover, no held, never acts; enabled again, as before.
		Case.Piece->SetEnabled(false);
		Check(TEXT("5, disabled, cursor on it"), ELook::Ready, 2);
		Mouse.Down();
		Check(TEXT("5, disabled, pressed"), ELook::Ready, 2);
		Mouse.Up();
		Check(TEXT("5, disabled, released over it"), ELook::Ready, 2);
		Case.Piece->Click();
		Check(TEXT("5, disabled, a click without the mouse"), ELook::Ready, 2);
		Mouse.Down();
		Case.Piece->SetEnabled(true);
		Mouse.Up();
		Check(TEXT("5, pressed while disabled, released when enabled"), ELook::Hover, 2);
		Mouse.Down();
		Case.Piece->SetEnabled(false);
		Mouse.Up();
		Check(TEXT("5, pressed, disabled before the release"), ELook::Ready, 2);
		Case.Piece->SetEnabled(true);
		Mouse.MoveOff();
	}

	// A disabled and a waiting button show their own face and never act.
	{
		int32 Acts = 0;
		const TSharedRef<SPersonalUIButton> Disabled = SNew(SPersonalUIButton).Text(FText::FromString(TEXT("Ok")))
			.OnClicked(FSimpleDelegate::CreateLambda([&Acts] { ++Acts; }));
		Disabled->SetEnabled(false);
		const TSharedRef<SPersonalUIButton> Waiting = SNew(SPersonalUIButton).Text(FText::FromString(TEXT("Ok"))).bWaiting(true)
			.OnClicked(FSimpleDelegate::CreateLambda([&Acts] { ++Acts; }));
		for (const TSharedRef<SPersonalUIButton>& Button : {Disabled, Waiting})
		{
			const bool bWaiting = Button == Waiting;
			const EPersonalUIButtonState State = bWaiting ? EPersonalUIButtonState::Waiting : EPersonalUIButtonState::Disabled;
			const TCHAR* Name = bWaiting ? TEXT("Waiting") : TEXT("Disabled");
			FMouse Mouse(Button);
			Mouse.MoveOn();
			TestTrue(FString::Printf(TEXT("%s: its own look with the cursor on it"), Name), Button->GetState() == State);
			Mouse.Down();
			TestTrue(FString::Printf(TEXT("%s: its own look when pressed"), Name), Button->GetState() == State);
			Mouse.Up();
			TestTrue(FString::Printf(TEXT("%s: its own look after the release"), Name), Button->GetState() == State);
		}
		TestEqual(TEXT("Disabled and waiting buttons never act"), Acts, 0);
	}

	// The ConfirmWindow's close button answers the cancel answer, on a release over it only.
	if (const FPersonalUIConfirmForm* LogOff = FPersonalUIConfirmForm::Find(TEXT("ConfirmLogOff")))
	{
		TArray<FString> Answers;
		const TSharedRef<SPersonalUIConfirm> Confirm = SNew(SPersonalUIConfirm).Form(*LogOff)
			.OnAnswer(FOnPersonalUIConfirmAnswer::CreateLambda([&Answers](const FString& Button) { Answers.Add(Button); }));
		const TSharedPtr<SPersonalUIWindowButton> Close = Confirm->GetWindow()->GetCloseButton();
		if (TestTrue(TEXT("ConfirmLogOff has a close button"), Close.IsValid()))
		{
			FMouse Mouse(Close.ToSharedRef());
			Mouse.MoveOn();
			Mouse.Down();
			Mouse.MoveOff();
			Mouse.Up();
			TestEqual(TEXT("Close: pressed, released off it: no answer"), Answers.Num(), 0);
			Mouse.MoveOn();
			Mouse.Down();
			TestTrue(TEXT("Close: held look"), Close->GetLook() == ELook::Held);
			Mouse.Up();
			TestEqual(TEXT("Close: released over it: the cancel answer"), FString::Join(Answers, TEXT("|")), FString(TEXT("Cancel")));
		}
		TestFalse(TEXT("ConfirmLogOff has no minimize button"), Confirm->GetWindow()->GetMinimizeButton().IsValid());
	}
	return true;
}
#endif
