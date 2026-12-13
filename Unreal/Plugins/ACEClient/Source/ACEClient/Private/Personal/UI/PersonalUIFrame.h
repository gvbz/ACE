#pragma once

#include "CoreMinimal.h"

/**
 * New interface: where a baked piece's frame is drawn (the theme README, "Measured on the drawn frame"). The bakes are the
 * palette rendered by a browser, which snaps lines and boxes to whole pixels or leaves parts of pixels as it lays them out,
 * so a piece's frame can sit a few tenths of a pixel from its whole-pixel layout box. These read the frame from the bake's
 * pixels (a few columns around its middle) and map it through the nine-slice the piece is painted with
 * (PersonalUIControlsData::PaintBox: the box grown by the piece's pad on every side, the margins at 1:1, the middle stretched).
 * Values are device pixels from the box's top, fractional.
 */
namespace PersonalUIFrame
{
	struct FSpan
	{
		float Top = 0.f;
		float Bottom = 0.f;
		float Height() const { return Bottom - Top; }
		float Middle() const { return (Top + Bottom) / 2.f; }
	};

	/**
	 * A framed piece (buttons, inputs, dropdown faces) painted over a box BoxH px tall: between the inner edges of its top and
	 * bottom frame lines, partly covered rows counted. When the bake cannot be read or shows no lines: the palette's geometry
	 * (the element pad_css x step in from the image's edge, CssHeight x step tall, a border of BorderCss x step).
	 */
	FSpan FramedInside(FName Piece, int32 Step, int32 BoxH, float CssHeight, float BorderCss);
	/** A piece without frame lines (tabs, list rows) painted over a box: the rows its bake covers, partly covered rows counted. The box when the bake cannot be read. */
	FSpan DrawnExtent(FName Piece, int32 Step, int32 BoxH);
	/**
	 * A window frame (frame_thin, frame_full) painted over a window: where it ends at the top, going in (its covered rows, its
	 * dark inner outline included), from the window's top. -1 when the bake cannot be read.
	 */
	float FrameInnerTop(FName Piece, int32 Step, int32 WindowH);
	/** The top edge of the line at the foot of a piece (the title bar's line), from the box's top. -1 when the bake cannot be read. */
	float FootLineTop(FName Piece, int32 Step, int32 BoxH);

	/** Where a row of a piece's bake lands when the piece is painted over a box BoxH px tall. */
	float DrawnY(FName Piece, int32 Step, int32 BoxH, float ImageY);

	/** The line between stone dropdown rows and stone menu rows: 1 css px at the step, in whole pixels. */
	int32 RowLinePx(int32 Step);

	/**
	 * A stone row of a list or menu (ListPiece: drop_list, menu_frame, painted over the list's box) whose Rows rows of RowH px
	 * sit BorderPx inside it, one under the other: below its black line (rows after the first), or from the frame's top line
	 * as drawn (the first row); to the next row's line, or to the frame's bottom line as drawn (the last row). From the row's
	 * top.
	 */
	FSpan StoneRowInside(FName ListPiece, int32 Step, int32 BorderPx, int32 RowH, int32 Rows, int32 Row);

	/** Tests: forget the measured bakes. */
	void ResetForTests();
}
