#pragma once

#include "CoreMinimal.h"

/**
 * New interface, own chat windows: a chat log's scrolling, with no Slate, as Thwargle's logs scroll (the analysis report's checklist):
 * - at the bottom it stays at the bottom while lines arrive and while wrapped lines grow;
 * - off the bottom the reading position is kept: new lines do not move it, and when the oldest rows are dropped the offset goes up by
 *   their height;
 * - lines that arrive off the bottom set the unread mark (the jump-to-newest arrow); reaching the bottom clears it;
 * - a log that fits its view is at the bottom.
 * Heights and offsets are physical pixels; the offset is from the first row's top.
 */
struct FPersonalUIChatScroll
{
	TArray<int32> Heights;
	int32 ContentPx = 0;
	int32 ViewPx = 0;
	float OffsetPx = 0.f;
	bool bStick = true;
	bool bUnread = false;

	int32 MaxOffset() const { return FMath::Max(0, ContentPx - ViewPx); }
	/** There is something to scroll (the scrollbar shows). */
	bool IsNeeded() const { return ContentPx > ViewPx; }

	/** After any change: at the bottom when it sticks or everything fits, else inside the range. */
	void Settle()
	{
		if (MaxOffset() == 0)
		{
			bStick = true;
			bUnread = false;
		}
		OffsetPx = bStick ? float(MaxOffset()) : FMath::Clamp(OffsetPx, 0.f, float(MaxOffset()));
	}

	void Clear()
	{
		Heights.Reset();
		ContentPx = 0;
		OffsetPx = 0.f;
		bStick = true;
		bUnread = false;
	}

	/** A new line at the end. */
	void Add(int32 HeightPx)
	{
		Heights.Add(HeightPx);
		ContentPx += HeightPx;
		if (!bStick)
		{
			bUnread = true;
		}
		Settle();
	}

	/** The oldest rows dropped: off the bottom, the same lines stay in view. */
	void DropFirst(int32 Count)
	{
		Count = FMath::Clamp(Count, 0, Heights.Num());
		int32 Dropped = 0;
		for (int32 I = 0; I < Count; ++I)
		{
			Dropped += Heights[I];
		}
		Heights.RemoveAt(0, Count, EAllowShrinking::No);
		ContentPx -= Dropped;
		if (!bStick)
		{
			OffsetPx = FMath::Max(0.f, OffsetPx - float(Dropped));
		}
		Settle();
	}

	/** The rows wrapped again (another width or font): off the bottom, the row at the view's top stays there. */
	void SetHeights(const TArray<int32>& New)
	{
		int32 Row = 0, Top = 0;
		while (Row < Heights.Num() && Top + Heights[Row] <= OffsetPx)
		{
			Top += Heights[Row++];
		}
		const float Into = OffsetPx - float(Top);
		Heights = New;
		ContentPx = 0;
		int32 NewTop = 0;
		for (int32 I = 0; I < Heights.Num(); ++I)
		{
			if (I < Row)
			{
				NewTop += Heights[I];
			}
			ContentPx += Heights[I];
		}
		if (!bStick)
		{
			OffsetPx = float(NewTop) + (Heights.IsValidIndex(Row) ? FMath::Min(Into, float(FMath::Max(0, Heights[Row] - 1))) : 0.f);
		}
		Settle();
	}

	void SetView(int32 InViewPx)
	{
		ViewPx = FMath::Max(0, InViewPx);
		Settle();
	}

	/** The wheel, the scrollbar: at the end it sticks again and the unread mark goes. */
	void ScrollTo(float InOffset)
	{
		OffsetPx = FMath::Clamp(InOffset, 0.f, float(MaxOffset()));
		bStick = OffsetPx >= float(MaxOffset()) - .5f;
		if (bStick)
		{
			bUnread = false;
		}
	}

	void ScrollBy(float DeltaPx)
	{
		ScrollTo(OffsetPx + DeltaPx);
	}

	/** The jump-to-newest arrow, a send. */
	void ToEnd()
	{
		bStick = true;
		bUnread = false;
		Settle();
	}
};
