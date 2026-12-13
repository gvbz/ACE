#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/ICursor.h"

class SWidget;
class UGameViewportClient;

/**
 * Stage D5 1c: the hourglass in place of every software cursor the game has (the default cursor, and the move and resize
 * cursors the new windows and the retail windows give over their edges, or over a whole window while the UI is unlocked).
 * Slate draws the widget a cursor kind is mapped to when it asks the widgets under the pointer for the cursor; that happens on a
 * pointer move, so the caller asks for the cursor again after each change (PersonalUIBackpack's RequestCursorQuery).
 */
namespace PersonalUIBusyCursor
{
	/** The cursor kinds that are replaced (those the viewport has a software widget for). */
	const TArray<EMouseCursor::Type>& Kinds();
	/** On: each kind with a widget maps to Busy, and its own widget is kept. Off: the kept widgets go back. False: nothing changed. */
	bool Apply(UGameViewportClient* Viewport, const TSharedPtr<SWidget>& Busy, bool bOn);
	bool IsOn();
	/** Tests: forget the kept widgets. */
	void ResetForTests();
}
