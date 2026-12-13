#include "Personal/UI/PersonalUIPress.h"
#include "InputCoreTypes.h"

bool FPersonalUIPress::Down(bool bCanAct)
{
	bHeld = bCanAct;
	return bHeld;
}

bool FPersonalUIPress::Up(bool bInOver, bool bCanAct)
{
	const bool bActs = bHeld && bInOver && bCanAct;
	bHeld = false;
	bOver = bInOver;
	return bActs;
}

EPersonalUIPressLook FPersonalUIPress::Look(bool bCanAct) const
{
	if (!bCanAct || !bOver)
	{
		return EPersonalUIPressLook::Ready;
	}
	return bHeld ? EPersonalUIPressLook::Held : EPersonalUIPressLook::Hover;
}

// ---------------------------------------------------------------------------------------------------------------------------

EPersonalUIPressLook SPersonalUIPressable::GetLook() const
{
	return ForceLook.IsSet() ? ForceLook.GetValue() : Press.Look(CanAct());
}

void SPersonalUIPressable::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
	Press.SetOver(true);
}

void SPersonalUIPressable::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	Press.SetOver(false);
}

FReply SPersonalUIPressable::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// While held the piece has the mouse captured and gets every move: on or off it from its own geometry.
	if (Press.IsHeld())
	{
		Press.SetOver(MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()));
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SPersonalUIPressable::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	Press.SetOver(MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()));
	if (!Press.Down(CanAct()))
	{
		return FReply::Handled();
	}
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPersonalUIPressable::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// The second click of a double-click is a press of its own.
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUIPressable::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	FReply Reply = FReply::Handled();
	if (HasMouseCapture())
	{
		Reply.ReleaseMouseCapture();
	}
	if (Press.Up(MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()), CanAct()))
	{
		OnAct.ExecuteIfBound();
	}
	return Reply;
}

void SPersonalUIPressable::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	Press.Cancel();
}
