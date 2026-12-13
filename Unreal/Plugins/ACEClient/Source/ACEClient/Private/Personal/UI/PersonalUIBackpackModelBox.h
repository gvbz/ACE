#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class FPersonalUIBackpackSlotHost;

/**
 * New interface, dragging on the model (gvbz, 2026-12-03): the Backpack page's model box takes the mouse. A worn item picked
 * under the pointer (PersonalUIBackpackPick::ItemAt) acts through the same calls as its equipment place's slot:
 * - a click selects it (ItemPressed on the press, ItemClicked on the release over the box);
 * - a double click: ItemDoubleClicked;
 * - a press and a move past the slot's drag threshold (SPersonalUIItemSlot::DragThresholdPx): BeginDrag; the drop is the existing one;
 * - a right click: the item's menu (the host's OpenMenuFor).
 * Where nothing is picked, a click clears the selection (EmptyClicked, as an empty slot); a right click, a double click or a drag
 * there does nothing. Ctrl and Shift presses on the model do nothing, on an item or beside it.
 * The content (the painted box and the character's picture) is drawn as before; it takes no press itself.
 */
class SPersonalUIBackpackModelBox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIBackpackModelBox)
		{
			_Visibility = EVisibility::Visible;
		}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		/** The page's slot host: its menu and its list order. */
		SLATE_ARGUMENT(TSharedPtr<FPersonalUIBackpackSlotHost>, Host)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** The worn item under a point (desktop pixels) of the box as last painted; 0: none. */
	int32 ItemAt(FVector2D Absolute) const;
	/** The point's place in the picture (0 to 1 across and down) in a geometry of the box. */
	static FVector2D PictureUV(const FGeometry& Geometry, FVector2D Absolute);

	/**
	 * The worn item under the pointer while it is on the box, for the tooltip. The pick runs only after the pointer moved on the
	 * box, at most once a frame; otherwise the last pick's item. 0: none, or the pointer is off the box.
	 */
	int32 HoverItem();
	/** Tests: how many hover picks ran. */
	int32 GetHoverPicks() const { return HoverPicks; }

	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;

private:
	static int32 ItemAtUV(FVector2D UV);
	static bool HasModifier(const FPointerEvent& MouseEvent) { return MouseEvent.IsControlDown() || MouseEvent.IsShiftDown(); }
	TArray<int32> ListOrder() const;

	TWeakPtr<FPersonalUIBackpackSlotHost> Host;
	/** A left press on the box: held until the release or a drag; the item picked at the press (0: none). */
	bool bHeld = false;
	int32 PressItem = 0;
	FVector2D PressAbs = FVector2D::ZeroVector;
	bool bRightDown = false;
	/** The pointer's last place on the box, whether it moved since the last hover pick, that pick's frame and item. */
	FVector2D HoverAbs = FVector2D::ZeroVector;
	bool bHoverMoved = false;
	bool bHoverOn = false;
	uint64 HoverFrame = MAX_uint64;
	int32 HoverPicked = 0;
	int32 HoverPicks = 0;
};
