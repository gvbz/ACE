#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIControlsTest.h"

class SWidget;

/**
 * New interface, stage B2: the palette's B2_Window board (the controls put together: text inputs, open dropdowns, a section row
 * over a page tab row, a list in a scroll box, the chain scrollbar, both scrollbars lying down, a slider, item slots, both
 * right-click menus, a tooltip, the rules and headings), drawn by the picture test and shown live in personal.UI.Test Window.
 */
namespace PersonalUIWindowBoard
{
	/** The names in rects.json, in the board's order. */
	TConstArrayView<const TCHAR*> Names();

	/** The board's size in pixels at the active step, with MarginCss around it (the palette's board: 48). */
	FIntPoint SizePx(float MarginCss);

	/**
	 * The board at the active step. bForce (pictures): every piece in its ready look, the dropdowns open and the scroll box's
	 * handle where the palette draws it. Else every piece is live: scrolling, tabs, a right click on a slot opens a menu,
	 * hovering a slot shows its tooltip; what happens is written to the log.
	 */
	TSharedRef<SWidget> Make(float MarginCss, bool bForce, TArray<PersonalUIControlBoard::FPiece>* OutPieces = nullptr);
}

namespace PersonalUIWindowTest
{
	/** The test window: a thin-frame window titled Window with the board inside; × calls OnClose. */
	TSharedRef<SWidget> MakeWindow(FSimpleDelegate OnClose);
}
