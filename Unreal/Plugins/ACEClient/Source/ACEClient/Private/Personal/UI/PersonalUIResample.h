#pragma once

#include "CoreMinimal.h"

/**
 * New interface, plan 48 (Interface Scale from 80 to 120% in steps of 1%): the resample that makes the art and control pictures of a
 * step between the made steps (80, 100, 120) from the next larger made step. A separable Lanczos filter (a = 3, widened by the
 * reduction as a downscaling filter) on premultiplied alpha, the values as stored (sRGB), as the mock-ups' script did
 * (Mockups_2026-12-11_scale_art.py: Pillow's LANCZOS on premultiplied channels). Own code, so no engine module is added.
 * The filter's faint echo beside a hard edge is kept out of the alpha: a pixel's alpha stays within the alphas of the source pixels it
 * covers, so nothing shows outside a piece's edge that its source does not have there.
 */
namespace PersonalUIResample
{
	/**
	 * Src is SrcW x SrcH pixels, 4 bytes each with alpha as the fourth (BGRA or RGBA: the three color bytes are treated alike).
	 * Out is made DstW x DstH in the same order. False for a size of 0 or less or a source that is too short.
	 */
	bool Lanczos(const uint8* Src, int32 SrcW, int32 SrcH, int32 DstW, int32 DstH, TArray<uint8>& Out);
	/**
	 * The same with a box of the source (SrcBox, in its pixels) landing exactly on a box of the result (DstBox): a piece's own box
	 * without its pad, so its edges stay on whole pixels. The pad around it is scaled by the same amount.
	 */
	bool Lanczos(const uint8* Src, int32 SrcW, int32 SrcH, const FIntRect& SrcBox, int32 DstW, int32 DstH, const FIntRect& DstBox, TArray<uint8>& Out);
}
