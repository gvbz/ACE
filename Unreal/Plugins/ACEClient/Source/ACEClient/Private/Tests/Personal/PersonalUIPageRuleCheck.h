#pragma once

#include "CoreMinimal.h"

/**
 * Tests of the main menu pages (2026-11-28): the table heads' one look (PersonalUITableHead), measured on a test's own picture
 * (any type with FColor At(int32 X, int32 Y)).
 */
namespace PersonalUIPageRuleCheck
{
	inline bool Near(const FColor& C, const FColor& Want, int32 Tolerance)
	{
		return FMath::Abs(int32(C.R) - int32(Want.R)) <= Tolerance && FMath::Abs(int32(C.G) - int32(Want.G)) <= Tolerance && FMath::Abs(int32(C.B) - int32(Want.B)) <= Tolerance;
	}

	/** thin-line, #907854: the line under every head row. */
	inline FColor ThinLine() { return FColor(0x90, 0x78, 0x54); }
	/** The table's ground, #070708. */
	inline FColor TableGround() { return FColor(0x07, 0x07, 0x08); }

	struct FHeadLook
	{
		/**
		 * Pixels of the line's rows, across the head's whole width, not the box's own line (the row just above the head, the same
		 * thin-line under the same shading at the window's edges) and not thin-line in the middle.
		 */
		int32 LineMisses = 0;
		int32 LineSamples = 0;
		/** The row just above the line is not thin-line (the line is LinePx high, not the old 2 css px rule). */
		bool bOneLine = false;
		/** The head's ground near its right end (no text there): the table's ground. */
		FColor Ground;
	};

	/** Head: the head row's rect in the picture; LinePx: 1 css px at the step (PersonalUISizes Outline). */
	template <typename TPicture>
	FHeadLook Measure(const TPicture& Pic, const FIntRect& Head, int32 LinePx)
	{
		FHeadLook Out;
		for (int32 X = Head.Min.X; X < Head.Max.X; X += 3)
		{
			for (int32 K = 1; K <= LinePx; ++K)
			{
				++Out.LineSamples;
				// thin-line itself, or the box's own line beside it (the same line under the window edges' shading; at 80% the box's
				// bake draws its line a little lighter on its fraction, the head's line is on whole pixels).
				const FColor Box = Pic.At(X, Head.Min.Y - 1), Line = Pic.At(X, Head.Max.Y - K);
				// Under the shading at the window's left and right edges: thin-line darkened (its channels in thin-line's proportions,
				// at most 30% darker).
				const float Scale = Line.G > 0 ? float(ThinLine().G) / float(Line.G) : 99.f;
				const bool bShaded = Scale >= 1.f && Scale <= 1.3f && FMath::Abs(Line.R * Scale - ThinLine().R) <= 6.f && FMath::Abs(Line.B * Scale - ThinLine().B) <= 6.f;
				if (!Near(Line, ThinLine(), 3) && !bShaded && !(Near(Line, Box, 4) && Near(Box, ThinLine(), 24)))
				{
					++Out.LineMisses;
				}
			}
		}
		int32 Above = 0;
		for (int32 X = Head.Min.X + 2; X < Head.Max.X - 2; X += 3)
		{
			Above += Near(Pic.At(X, Head.Max.Y - LinePx - 1), ThinLine(), 24) ? 1 : 0;
		}
		Out.bOneLine = Above == 0;
		Out.Ground = Pic.At(Head.Max.X - 3, Head.Max.Y - LinePx - 3);
		return Out;
	}
}
