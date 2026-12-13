#include "Personal/UI/PersonalUIBackpackModelBox.h"
#include "Personal/UI/PersonalUIBackpackBlink.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPick.h"
#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "InputCoreTypes.h"

void SPersonalUIBackpackModelBox::Construct(const FArguments& InArgs)
{
	Host = InArgs._Host;
	SetVisibility(InArgs._Visibility);
	ChildSlot[InArgs._Content.Widget];
}

FVector2D SPersonalUIBackpackModelBox::PictureUV(const FGeometry& Geometry, FVector2D Absolute)
{
	// The picture fills the box (SPersonalUIBackpackPage's model paint).
	const FVector2D Size = FVector2D(Geometry.GetLocalSize());
	if (Size.X <= 0.0 || Size.Y <= 0.0)
	{
		return FVector2D(-1.0, -1.0);
	}
	return FVector2D(Geometry.AbsoluteToLocal(Absolute)) / Size;
}

int32 SPersonalUIBackpackModelBox::ItemAtUV(FVector2D UV)
{
	return PersonalUIBackpackPick::ItemAt(UV);
}

int32 SPersonalUIBackpackModelBox::ItemAt(FVector2D Absolute) const
{
	return ItemAtUV(PictureUV(GetPaintSpaceGeometry(), Absolute));
}

TArray<int32> SPersonalUIBackpackModelBox::ListOrder() const
{
	const TSharedPtr<FPersonalUIBackpackSlotHost> H = Host.Pin();
	return H && H->ListOrder ? H->ListOrder() : PersonalUIBackpack::CurrentListOrder();
}

FReply SPersonalUIBackpackModelBox::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2D At = MouseEvent.GetScreenSpacePosition();
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		bRightDown = true;
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	bHeld = false;
	PressItem = 0;
	// Ctrl and Shift on the model: nothing (gvbz, 2026-12-03).
	if (HasModifier(MouseEvent))
	{
		return FReply::Handled();
	}
	bHeld = true;
	PressAbs = At;
	PressItem = ItemAtUV(PictureUV(MyGeometry, At));
	if (PressItem != 0)
	{
		// As the slot: a press on an item not selected selects it at once (so a drag carries it).
		PersonalUIBackpack::FScopedClickList List(ListOrder());
		PersonalUIBackpack::ItemPressed(PressItem, false, false);
	}
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

int32 SPersonalUIBackpackModelBox::HoverItem()
{
	if (!bHoverOn)
	{
		return 0;
	}
	if (bHoverMoved && HoverFrame != GFrameCounter)
	{
		bHoverMoved = false;
		HoverFrame = GFrameCounter;
		HoverPicked = ItemAt(HoverAbs);
		++HoverPicks;
	}
	return HoverPicked;
}

void SPersonalUIBackpackModelBox::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SCompoundWidget::OnMouseLeave(MouseEvent);
	bHoverOn = false;
	bHoverMoved = false;
	HoverPicked = 0;
}

FReply SPersonalUIBackpackModelBox::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// The tooltip's pick waits for the next frame's question (HoverItem).
	if (MouseEvent.GetScreenSpacePosition() != HoverAbs || !bHoverOn)
	{
		HoverAbs = MouseEvent.GetScreenSpacePosition();
		bHoverMoved = true;
	}
	const bool bWasOn = bHoverOn;
	bHoverOn = MyGeometry.IsUnderLocation(HoverAbs);
	if (bHoverOn && !bWasOn)
	{
		// Fix round B: the pending use's cursor over the model: the worn item under the pointer, the character where none is picked.
		const TWeakPtr<SPersonalUIBackpackModelBox> Weak = SharedThis(this);
		PersonalUIBackpack::NoteHover([Weak](int32& OutItem)
		{
			const TSharedPtr<SPersonalUIBackpackModelBox> Box = Weak.Pin();
			if (!Box || !Box->bHoverOn)
			{
				return false;
			}
			OutItem = Box->HoverItem();
			return true;
		});
	}
	if (!bHeld)
	{
		return FReply::Unhandled();
	}
	FReply Reply = FReply::Handled();
	// Fix round B: while a use is pending the press stays a press (as the slot): no drag, and its release is the click.
	if (FVector2D::Distance(MouseEvent.GetScreenSpacePosition(), PressAbs) > SPersonalUIItemSlot::DragThresholdPx() && !PersonalUIBackpack::IsUsePending())
	{
		// The press becomes a drag (of the item picked at the press), or ends with nothing done where nothing was picked.
		bHeld = false;
		if (PressItem != 0)
		{
			PersonalUIBackpack::FScopedClickList List(ListOrder());
			PersonalUIBackpack::BeginDrag(PressItem, MouseEvent.GetScreenSpacePosition());
		}
		if (HasMouseCapture())
		{
			Reply.ReleaseMouseCapture();
		}
	}
	return Reply;
}

FReply SPersonalUIBackpackModelBox::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2D At = MouseEvent.GetScreenSpacePosition();
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		const bool bWasDown = bRightDown;
		bRightDown = false;
		if (bWasDown && !HasModifier(MouseEvent) && MyGeometry.IsUnderLocation(At))
		{
			const int32 Item = ItemAtUV(PictureUV(MyGeometry, At));
			const TSharedPtr<FPersonalUIBackpackSlotHost> H = Host.Pin();
			if (Item != 0 && H)
			{
				H->OpenMenuFor(Item, At);
			}
		}
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	FReply Reply = FReply::Handled();
	if (HasMouseCapture())
	{
		Reply.ReleaseMouseCapture();
	}
	const bool bWasHeld = bHeld;
	bHeld = false;
	if (bWasHeld && MyGeometry.IsUnderLocation(At))
	{
		if (PressItem != 0)
		{
			// Automation build 1: the clicked item blinks on the model (not when the click was the target of a pending use).
			const bool bUse = PersonalUIBackpack::IsUsePending();
			PersonalUIBackpack::FScopedClickList List(ListOrder());
			PersonalUIBackpack::ItemClicked(PressItem, false, false);
			if (!bUse)
			{
				PersonalUIBackpackBlink::Start(PressItem);
			}
		}
		else if (!PersonalUIBackpack::TakeUseOnCharacter())
		{
			// As an empty slot. Fix round B: with a use pending the character was its target instead (gvbz, 2026-12-03).
			PersonalUIBackpack::EmptyClicked();
		}
	}
	return Reply;
}

FReply SPersonalUIBackpackModelBox::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		// As the slot: another button's second press is a press of its own.
		return OnMouseButtonDown(MyGeometry, MouseEvent);
	}
	// As the slot: the second press of a double click uses the item; it starts no press, so it neither acts again nor drags.
	bHeld = false;
	if (!HasModifier(MouseEvent))
	{
		const int32 Item = ItemAtUV(PictureUV(MyGeometry, MouseEvent.GetScreenSpacePosition()));
		if (Item != 0)
		{
			PersonalUIBackpack::ItemDoubleClicked(Item);
		}
	}
	return FReply::Handled();
}

void SPersonalUIBackpackModelBox::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bHeld = false;
}
