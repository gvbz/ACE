#include "Personal/UI/PersonalUIThumbButtons.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "ACEInputBindings.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "GenericPlatform/GenericApplication.h"
#include "Input/Events.h"
#include "InputKeyEventArgs.h"
#include "Layout/WidgetPath.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogPersonalThumbButtons, Log, All);

namespace PersonalUIThumbButtons
{
namespace
{
	const FEnv* TestEnv = nullptr;

	void Where(FSlateApplication& App, const FPointerEvent& Event, bool& bCaptor, bool& bOwn)
	{
		const TSharedPtr<FSlateUser> User = App.GetUser(Event.GetUserIndex());
		bCaptor = User && User->HasCapture(Event.GetPointerIndex());
		if (bCaptor)
		{
			bOwn = IsOwnPath(User->GetCaptorPath(Event.GetPointerIndex()));
			return;
		}
		bOwn = IsOwnPath(App.LocateWindowUnderMouse(Event.GetScreenSpacePosition(), App.GetInteractiveTopLevelWindows(), false, Event.GetUserIndex()));
	}
}

bool IsThumb(FKey Button)
{
	// The wheel's keys count as mouse buttons in the engine; they stay as they are.
	return Button.IsMouseButton() && !Button.IsAxis1D() && !Button.IsTouch() && Button != EKeys::LeftMouseButton && Button != EKeys::RightMouseButton
		&& Button != EKeys::MiddleMouseButton && Button != EKeys::MouseScrollUp && Button != EKeys::MouseScrollDown;
}

bool IsOwnPath(const FWidgetPath& Path)
{
	if (PersonalUIHit::IsOverPiece(Path))
	{
		return true;
	}
	// An own window's frame: its blocker lies inside it, under the content.
	static const FName FrameType(TEXT("SPersonalUIFrameWindow"));
	for (int32 I = 0; I < Path.Widgets.Num(); ++I)
	{
		if (Path.Widgets[I].Widget->GetType() == FrameType)
		{
			return true;
		}
	}
	return false;
}

FGameTarget GameTargetOf(UGameViewportClient* Client)
{
	FGameTarget Target;
	if (!Client)
	{
		return Target;
	}
	Target.Client = Client;
	Target.Viewport = Client->Viewport;
	const UWorld* World = Client->GetWorld();
	Target.Player = World ? World->GetFirstPlayerController() : nullptr;
	return Target;
}

bool Deliver(FSlateApplication& App, const FGameTarget& Target, ERoute Route, const FPointerEvent& Event, EInputEvent Kind)
{
	if (Route == ERoute::Slate || !Target.Client || !Target.Viewport || !Target.Player)
	{
		UE_LOG(LogPersonalThumbButtons, Warning, TEXT("Thumb button %s (event %d) left to Slate: no %s."), *Event.GetEffectingButton().ToString(), int32(Kind),
			Route == ERoute::Slate ? TEXT("route") : !Target.Client ? TEXT("game viewport client") : !Target.Viewport ? TEXT("viewport") : TEXT("player controller"));
		return false;
	}
	// Slate treats a double click while a widget holds the mouse as a press; over the world the viewport gives the double click as it is.
	const EInputEvent Sent = Route == ERoute::Game && Kind == IE_DoubleClick ? IE_Pressed : Kind;
	Target.Client->InputKey(FInputKeyEventArgs(Target.Viewport, Event.GetInputDeviceId(), Event.GetEffectingButton(), Sent, 1.f, false, Event.GetEventTimestamp()));
	// As Slate does after a release: the last button let go ends the window's hold on the mouse (the preprocessor takes the release
	// before Slate's own step).
	if (Kind == IE_Released && App.GetPressedMouseButtons().Num() == 0 && App.GetPlatformApplication())
	{
		App.GetPlatformApplication()->SetCapture(nullptr);
	}
	return true;
}

ERoute RouteOf(FKey Button, bool bCaptor, bool bOwn)
{
	if (!IsThumb(Button) || !bOwn)
	{
		return ERoute::Slate;
	}
	return bCaptor ? ERoute::Game : ERoute::Viewport;
}

bool Handle(FSlateApplication& App, UGameViewportClient* Client, const FPointerEvent& Event, EInputEvent Kind)
{
	// While keys are being bound (retail's keymap window, the Keybinds page) no binding acts, and a key capture registered after the
	// new interface's preprocessor must still see the button: Slate routes it as before.
	if (!IsThumb(Event.GetEffectingButton()) || ACEInputBindings::IsEditing())
	{
		return false;
	}
	bool bCaptor = false;
	bool bOwn = false;
	if (TestEnv && TestEnv->Where)
	{
		TestEnv->Where(Event, bCaptor, bOwn);
	}
	else
	{
		Where(App, Event, bCaptor, bOwn);
	}
	const ERoute Route = RouteOf(Event.GetEffectingButton(), bCaptor, bOwn);
	if (Route == ERoute::Slate)
	{
		return false;
	}
	if (TestEnv && TestEnv->Deliver)
	{
		TestEnv->Deliver(Route, Event, Kind);
		return true;
	}
	return Deliver(App, GameTargetOf(Client), Route, Event, Kind);
}

void SetEnvForTests(const FEnv* Env)
{
	TestEnv = Env;
}
}
