#pragma once

#include "CoreMinimal.h"
#include "Layout/Visibility.h"
#include "Types/SlateEnums.h"

class SWidget;
class FSlateWindowElementList;
struct FGeometry;

/**
 * New interface: the head row of every table with one (Components, Contracts, the Journal's pages, Friends, Squelch), drawn by
 * this one piece of code so they all look the same (gvbz, 2026-11-28: "this is the point of using a pallet and standards"):
 * - no ground of its own: behind it is the table's ground while the table has rows (the rows scrolled under it stay hidden),
 *   nothing when the table is empty (no band);
 * - the line under it: 1 css px in thin-line (the line the box is drawn with) over the table's full width, replacing the 2 css
 *   px gold rule;
 * - the texts: bold, the text size (15/21), 0.04em, gold-400, each in its column with 8 css px at each side, on the line's box 4
 *   css px down, centered on their capitals; aligned left or right as the column says.
 * The row is as high as a table row (the text's line and 8: 29 css px). The page adds it with SPersonalUIPxCanvas::AddOnTop at
 * the table's top left, as wide as the table (up to the bar, or the box's inside without it).
 */
struct FPersonalUITableColumn
{
	FString Text;
	/** The column's edges in the table, css px from its left. */
	float LeftCss = 0.f;
	float RightCss = 0.f;
	EHorizontalAlignment Align = HAlign_Left;
};

namespace PersonalUITableHead
{
	/** The head row's height: a table row, the text's line and 4 css px above and under it. */
	float HeightCss();
	/** The table's ground (.ac-table: stone-950, #070708). */
	FLinearColor Ground();
	/** The head's text color (gold-400, #cab06d). */
	FLinearColor TextColor();
	/** The line under the head row: thin-line, 1 css px (whole pixels at a step: 1, or 2 at 160%). */
	int32 LinePx(int32 Step);

	/** Paints the head row's look in a box of Size pixels: the table's ground when bGround, then the line at its foot. */
	void Paint(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, FIntPoint Size, bool bGround);

	/**
	 * The head row, WidthPx wide and HeightCss high at a step. bRows: the table has rows (the ground behind the head). The text
	 * boxes are added to OutTexts (for the tests), one per column. WrapCell, when set, wraps each column's cell (the column's
	 * whole width and the row's height) in what the page needs, for example a click that sorts by it; else the head takes no
	 * hits.
	 */
	TSharedRef<SWidget> Make(TConstArrayView<FPersonalUITableColumn> Columns, int32 WidthPx, bool bRows, int32 Step, TArray<TSharedPtr<SWidget>>& OutTexts,
		TFunction<TSharedRef<SWidget>(int32 Column, const TSharedRef<SWidget>& Cell)> WrapCell = nullptr);
}
