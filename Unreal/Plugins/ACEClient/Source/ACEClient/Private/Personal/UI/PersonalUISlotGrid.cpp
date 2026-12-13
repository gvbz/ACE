// New interface: the slot grid (PersonalUISlotGrid.h).
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUISizes.h"

namespace PersonalUISlotGrid
{
int32 CssPx(float Css, int32 Percent, bool bHalfUp)
{
	return bHalfUp ? PersonalUISizes::CssPxHalfUp(Css, Percent) : PersonalUISizes::CssPx(Css, Percent);
}

int32 SlotPx(int32 Percent, bool bHalfUp)
{
	return CssPx(SlotCss, Percent, bHalfUp);
}

int32 GapPx(int32 Percent, bool bHalfUp)
{
	return CssPx(GapCss, Percent, bHalfUp);
}

int32 PitchPx(int32 Percent, bool bHalfUp)
{
	return SlotPx(Percent, bHalfUp) + GapPx(Percent, bHalfUp);
}

int32 RunPx(int32 N, int32 Percent, bool bHalfUp)
{
	return N > 0 ? N * SlotPx(Percent, bHalfUp) + (N - 1) * GapPx(Percent, bHalfUp) : 0;
}

int32 HeadPx(int32 Percent, bool bHalfUp)
{
	return CssPx(HeadCss, Percent, bHalfUp);
}

int32 PadTopPx(int32 Percent, bool bHalfUp)
{
	return CssPx(PadTopCss, Percent, bHalfUp);
}

int32 HeadGapPx(int32 Percent, bool bHalfUp)
{
	return CssPx(HeadGapCss, Percent, bHalfUp);
}

int32 PadSidePx(int32 Percent, bool bHalfUp)
{
	return CssPx(PadSideCss, Percent, bHalfUp);
}

int32 EightWidePx(int32 Percent, bool bHalfUp)
{
	return CssPx(2.f * PadSideCss + 8.f * SlotCss + 7.f * GapCss, Percent, bHalfUp);
}

int32 PadLeftPx(int32 Percent, bool bHalfUp)
{
	return (EightWidePx(Percent, bHalfUp) - RunPx(8, Percent, bHalfUp)) / 2;
}

int32 PadRightPx(int32 Percent, bool bHalfUp)
{
	return EightWidePx(Percent, bHalfUp) - RunPx(8, Percent, bHalfUp) - PadLeftPx(Percent, bHalfUp);
}

int32 PadBottomPx(int32 Percent, bool bHalfUp)
{
	return CssPx(PadBottomCss, Percent, bHalfUp);
}

int32 SlotsTopPx(int32 Percent, bool bHalfUp)
{
	return PadTopPx(Percent, bHalfUp) + HeadPx(Percent, bHalfUp) + HeadGapPx(Percent, bHalfUp);
}
}
