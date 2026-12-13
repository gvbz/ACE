#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

/** The look of a clickable piece from the mouse: ready, hover (cursor on it), held (left button down on it, cursor on it). */
enum class EPersonalUIPressLook : uint8
{
	Ready,
	Hover,
	Held,
};

/**
 * New interface: how every clickable piece answers the mouse (gvbz, 2026-11-24).
 * - Hover look while the cursor is on it.
 * - Held look while the left button, pressed on it, is down and the cursor is on it; the ready look while the cursor is off
 *   it, and held again when it comes back before the release.
 * - It acts only when the left button is released with the cursor on it. A release elsewhere does nothing.
 * - A piece that cannot act (disabled, waiting) shows no hover or held look and never acts.
 * The rules only, with no Slate, so they can be tested alone. SPersonalUIPressable feeds them from the mouse events.
 */
struct FPersonalUIPress
{
	/** Left button down over the piece. A press starts only when it can act. Returns whether it started. */
	bool Down(bool bCanAct);
	/** The cursor is on the piece or not. */
	void SetOver(bool bInOver) { bOver = bInOver; }
	/** Left button up; bInOver: the cursor is on the piece. True when the piece acts. Ends the press. */
	bool Up(bool bInOver, bool bCanAct);
	/** The press ends without acting (capture lost). */
	void Cancel() { bHeld = false; }
	EPersonalUIPressLook Look(bool bCanAct) const;
	bool IsHeld() const { return bHeld; }
	bool IsOver() const { return bOver; }

private:
	bool bHeld = false;
	bool bOver = false;
};

/**
 * The base of every clickable piece of the new interface: buttons, window buttons, and the pieces of the later stages.
 * It takes the mouse events and keeps an FPersonalUIPress; a piece paints from GetLook() and gets OnAct on a release over it.
 */
class SPersonalUIPressable : public SCompoundWidget
{
public:
	/** The look from the mouse, or the forced look (pictures). Ready while the piece cannot act. */
	EPersonalUIPressLook GetLook() const;
	/** Whether the piece can act now: enabled, and whatever the piece adds (CanActNow). */
	bool CanAct() const { return IsEnabled() && CanActNow(); }
	const FPersonalUIPress& GetPress() const { return Press; }
	/** Tests: act as a click does, without the mouse. */
	void Click() { if (CanAct()) { OnAct.ExecuteIfBound(); } }

	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	/** The default cursor: a piece that takes a press shows no frame cursor over it (a window's move band, stage C). */
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override
	{
		return FCursorReply::Cursor(EMouseCursor::Default);
	}

protected:
	/** What the piece adds to IsEnabled (a waiting button cannot act). */
	virtual bool CanActNow() const { return true; }
	/** Ends the press without acting (an item slot's press that became a drag). */
	void CancelPress() { Press.Cancel(); }

	FSimpleDelegate OnAct;
	TOptional<EPersonalUIPressLook> ForceLook;

private:
	FPersonalUIPress Press;
};
