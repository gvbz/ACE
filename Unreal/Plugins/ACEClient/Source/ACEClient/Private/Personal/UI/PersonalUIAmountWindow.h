#pragma once

#include "CoreMinimal.h"
#include "Layout/SlateRect.h"

class SConstraintCanvas;
class SWidget;

/**
 * New interface, fixes before the merge (2026-12-01): the vendor's amount box as its own piece over every window, the way the
 * Backpack's split window is (PersonalUISplitWindow). Before, the box was a child of the vendor window's content, and a window draws
 * its frame over its content, so the frame's bottom line showed through the box.
 * - One box at a time, on the new interface's modal layer (as the split window, at the same order).
 * - Its place is the split window's rule (PersonalUISplitWindow::PlacePx): 4 css px under the item's slot, its left edge on the
 *   slot's; with no room under the item, above it; near a screen edge shifted to stay whole on screen.
 * - It follows its slot (SetSlot): a new place moves the piece, nothing is built.
 */
namespace PersonalUIAmountWindow
{
	/** Shows a piece of this size (pixels at the step) for a slot (desktop pixels). The owner is whoever shows it (its key to hide it). */
	void Show(const TSharedRef<SWidget>& Piece, FIntPoint SizePx, const FSlateRect& SlotAbsolute, const void* Owner);
	/** The slot moved (the window moved, the row scrolled): the box follows. */
	void SetSlot(const FSlateRect& SlotAbsolute, const void* Owner);
	/** Hides the owner's box (null: whoever's). */
	void Hide(const void* Owner);
	bool IsShown();
	/** The piece shown now and who shows it. */
	TSharedPtr<SWidget> Piece();
	const void* Owner();
	/** Where it is now (desktop pixels; empty while hidden) and the slot it is under. */
	FSlateRect RectAbsolute();
	FSlateRect SlotAbsolute();

	/** On the new interface's modal layer (null: taken off). */
	void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer);
	/** Its piece over the whole screen (made on first use; tests draw it themselves). */
	TSharedRef<SWidget> Host();
	/** Tests: the screen it is placed on (desktop pixels from 0,0); unset: the host's own. */
	void SetScreenForTests(TOptional<FIntPoint> Screen);
	void Reset();
}
