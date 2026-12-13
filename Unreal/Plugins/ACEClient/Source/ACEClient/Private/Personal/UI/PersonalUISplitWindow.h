#pragma once

#include "CoreMinimal.h"

class SConstraintCanvas;
class SPersonalUITargetBar;
class SWidget;

/**
 * New interface, stage D5 1b: the split window (decided by gvbz after the in-game check, 2026-11-26). Split Stack opens it for one
 * stack of 2 or more; the target bar never becomes the split box any more.
 * - The pieces and sizes of the D5 split box (the TargetBar_Split reference, the targetbar_split* and targetbar_close* pieces):
 *   the stack's name with its count, Split, the close box, the slider and the number field (SPersonalUITargetBar built as the
 *   split window).
 * - Its place: 4 css px under the item's slot, its left edge on the slot's left edge; with no room under the item, 4 css px above
 *   it; near a screen edge it shifts to stay whole on screen. Drawn on the new interface's modal layer, over the Backpack window
 *   and every pack window. It does not move and has no Pin.
 * - It closes on Split, the close box, Escape (after a menu, a drag and a series; before the selection), a press anywhere outside
 *   it (a press on the stack's own slot only when it ends as a click, so the stack can still be dragged), another item selected,
 *   the stack leaving the inventory, and when the window under it moves, scrolls, closes or is pinned.
 * - The quantity, Split, Enter and a drag of the stack while it is open: as decided for D5 (PersonalUITargetBar's rules).
 */
namespace PersonalUISplitWindow
{
	// --- Rules (no Slate) --------------------------------------------------------------------------------------------------------
	/** Its top left for a slot (pixels on a screen of that size): under the slot, else above it, shifted to stay on screen. */
	FIntPoint PlacePx(const FIntRect& SlotPx, FIntPoint SizePx, FIntPoint ScreenPx, int32 Step);
	/** Its size in pixels at a step (the D5 split box's: 294 by 63 css px). */
	FIntPoint SizePx(int32 Step);

	// --- State -------------------------------------------------------------------------------------------------------------------
	/**
	 * Opens it for a stack under the stack's slot: the slot where the right-click menu was opened (a page or a pack window), else
	 * the first page or pack window that shows the stack. False (nothing opens) for no stack of 2 or more, or no slot showing it.
	 */
	bool Open(int32 Stack);
	/** Tests: opens it for a stack under a slot rectangle (desktop pixels) in a window of the desk (empty: none). */
	bool OpenAt(int32 Stack, const FSlateRect& SlotAbsolute, const FString& WindowId);
	void Close(const TCHAR* Why);
	bool IsOpen();
	/** The stack it is open for, or 0. */
	int32 Stack();
	/** The quantity a drag of this item carries while the window is open for it, else 0. */
	int32 AmountFor(int32 Guid);
	int32 Quantity();
	void SetQuantity(int32 Quantity);
	/** The number field's text applied (Enter or the field left); returns the quantity now. */
	int32 SetQuantityText(const FString& Text);
	/** Split is available: an empty slot for the new stack, and no series running. */
	bool CanSplit();
	/** Split: the queue's one step; the window closes. False when nothing was started. */
	bool DoSplit();
	/** Why it closed last (log and tests). */
	FString LastCloseReason();

	/** Where it is now (desktop pixels; empty while closed). */
	FSlateRect RectAbsolute();
	/** The slot it was opened under (desktop pixels). */
	FSlateRect SlotAbsolute();
	/** The desk's window it was opened over (a Backpack window or a pack window), or empty. */
	FString WindowId();

	// --- Slate ---------------------------------------------------------------------------------------------------------------------
	/** On the new interface's modal layer (null: taken off). */
	void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer);
	/** Its piece over the whole screen (made on first use; tests draw it themselves). */
	TSharedRef<SWidget> Host();
	TSharedPtr<SPersonalUITargetBar> Widget();
	/** Once a frame: it closes when the stack, the selection or the window under it goes (or moves). */
	void Tick();
	/** Logs out, tests: closed, nothing remembered. */
	void Reset();
	FString Describe();
	/** The slot host where the item's right-click menu opened last (set by the slot hosts). */
	void NoteMenuHost(const void* Host);
}
