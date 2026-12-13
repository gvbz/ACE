#include "Personal/UI/PersonalUIModalCamera.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "ACEInputBindings.h"
#include "ACEPlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/InputChord.h"
#include "Input/Events.h"
#include "Layout/WidgetPath.h"

namespace PersonalUIModalCamera
{
ESpot SpotOf(const FWidgetPath& Path)
{
	for (int32 I = Path.Widgets.Num() - 1; I >= 0; --I)
	{
		const SWidget& Widget = *Path.Widgets[I].Widget;
		if (Widget.GetTag() == PersonalUIHit::BlockerTag && Widget.GetVisibility() == EVisibility::Visible)
		{
			// The modal layer holds its blocker directly; a window's blocker is inside the window.
			static const FName ModalType(TEXT("SPersonalUIModal"));
			return I > 0 && Path.Widgets[I - 1].Widget->GetType() == ModalType ? ESpot::Backdrop : ESpot::Window;
		}
	}
	return ESpot::None;
}

ESpot SpotAt(FVector2D Absolute)
{
	if (!FSlateApplication::IsInitialized())
	{
		return ESpot::None;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	return SpotOf(Slate.LocateWindowUnderMouse(Absolute, Slate.GetInteractiveTopLevelWindows(), false));
}

bool IsCameraButton(const FPointerEvent& Event)
{
	const FKey Button = Event.GetEffectingButton();
	if (Button == EKeys::RightMouseButton || Button == EKeys::LeftMouseButton)
	{
		return true;
	}
	return Button.IsMouseButton() && ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("CameraInstantMouseLook")),
		FInputChord(Button, Event.IsShiftDown(), Event.IsControlDown(), Event.IsAltDown(), Event.IsCommandDown()));
}

bool LetsPressThrough(const FPointerEvent& Event, bool bOverWindow)
{
	return !bOverWindow && IsCameraButton(Event);
}

bool LetsReleaseThrough(const FPointerEvent& Event)
{
	return IsCameraButton(Event);
}

bool EatsPress(int32 OpenModals, const TSet<FKey>& PressedButtons, const FPointerEvent& Event)
{
	// Slate adds the button to its pressed set before the preprocessors see the press.
	const FKey Button = Event.GetEffectingButton();
	return OpenModals > 0 && PressedButtons.Num() > (PressedButtons.Contains(Button) ? 1 : 0) && !IsCameraButton(Event);
}

bool OverUI(bool bOverUI, const AACEPlayerController* PC)
{
	if (!bOverUI || !FPersonalNewInterface::IsActive() || !FSlateApplication::IsInitialized())
	{
		return bOverUI;
	}
	const FVector2D Cursor = FSlateApplication::Get().GetCursorPos();
	if (SpotAt(Cursor) != ESpot::Backdrop)
	{
		return bOverUI;
	}
	return FPersonalNewInterface::IsRetailWindowAt(PC ? PC->GetActionDeckBinder() : nullptr, Cursor);
}
}
