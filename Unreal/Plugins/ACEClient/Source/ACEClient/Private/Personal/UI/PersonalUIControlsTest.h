#pragma once

#include "CoreMinimal.h"

class SWidget;

/**
 * New interface, stage B2: the palette's B2_States board (every control in three columns: ready, hover, held), drawn by the
 * picture test with the looks forced and shown live in the test window of personal.UI.Test Controls.
 */
namespace PersonalUIControlBoard
{
	/** The rows of B2_States, top to bottom. */
	TConstArrayView<const TCHAR*> Rows();
	/** The rows built so far; the others stay empty. */
	bool IsBuilt(const FString& Row);
	/** The column looks: ready, hover, held. */
	TConstArrayView<const TCHAR*> Columns();

	/** The board's size in pixels at the active step, with MarginCss around the three columns (the palette's board: 48). */
	FIntPoint SizePx(float MarginCss);

	struct FPiece
	{
		/** As rects.json names it: <row>.<column>, for example gem_off.hover. */
		FString Name;
		TSharedPtr<SWidget> Widget;
	};

	/** The board at the active step. bForce: each column in its look whatever the mouse does (pictures); else every piece is live. */
	TSharedRef<SWidget> Make(float MarginCss, bool bForce, TArray<FPiece>* OutPieces = nullptr);
}

namespace PersonalUIControlsTest
{
	/** The test window: a thin-frame window titled Controls with the board inside, every piece live; × calls OnClose. */
	TSharedRef<SWidget> MakeWindow(FSimpleDelegate OnClose);
}
