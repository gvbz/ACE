// New interface, item database: the quiet appraisals for the store (PersonalUIItemDbQueue.h).
#include "Personal/UI/PersonalUIItemDbQueue.h"

namespace PersonalUIItemDb
{
int32 FQueue::Next(TConstArrayView<FWanted> Wanted, double Now, double LastOtherQuiet, bool bOn)
{
	if (!bOn)
	{
		return 0;
	}
	if (PendingGuid != 0)
	{
		// A storage item's reply not here in LateSeconds: this opening goes at one a second.
		if (bPendingStorage && Now - SentAt > LateSeconds)
		{
			Slow(TEXT("a reply later than 2 s"));
		}
		if (Now - SentAt < AnswerSeconds)
		{
			return 0;
		}
		// No reply: that try is spent.
		PendingGuid = 0;
	}
	if (Now - LastOtherQuiet < AfterOtherSeconds)
	{
		return 0;
	}
	const FWanted* Pick = nullptr;
	for (const FWanted& W : Wanted)
	{
		if (W.Guid != 0 && W.bWorn && !GaveUp(W.Guid))
		{
			Pick = &W;
			break;
		}
	}
	if (!Pick)
	{
		for (const FWanted& W : Wanted)
		{
			if (W.Guid != 0 && !GaveUp(W.Guid))
			{
				Pick = &W;
				break;
			}
		}
	}
	if (!Pick)
	{
		return 0;
	}
	const bool bFast = Pick->bStorage && OpeningGuid != 0 && !bSlowed;
	if (Now - SentAt < (bFast ? FastIntervalSeconds : IntervalSeconds))
	{
		return 0;
	}
	++TriesOf.FindOrAdd(Pick->Guid);
	PendingGuid = Pick->Guid;
	bPendingStorage = Pick->bStorage;
	SentAt = Now;
	++Sent;
	if (Pick->bStorage)
	{
		++FastSent;
	}
	return Pick->Guid;
}

void FQueue::Replied(int32 Guid, double Now)
{
	if (Guid != 0 && Guid == PendingGuid)
	{
		if (bPendingStorage && Now >= 0.0)
		{
			FastReplies.Add(Now - SentAt);
			if (Now - SentAt > LateSeconds)
			{
				Slow(TEXT("a reply later than 2 s"));
			}
		}
		PendingGuid = 0;
		bPendingStorage = false;
	}
}

void FQueue::Refused(int32 Guid)
{
	if (Guid != 0 && Guid == PendingGuid && bPendingStorage)
	{
		Slow(TEXT("a refusal"));
	}
}

void FQueue::SetOpening(int32 StorageGuid)
{
	if (StorageGuid == OpeningGuid)
	{
		return;
	}
	OpeningGuid = StorageGuid;
	bSlowed = false;
	FastSent = 0;
	FastReplies.Reset();
	SlowedReason.Reset();
}

void FQueue::Slow(const TCHAR* Why)
{
	if (!bSlowed)
	{
		bSlowed = true;
		SlowedReason = Why;
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: ItemDb storage 0x%08X: one a second from now (%s)"), uint32(OpeningGuid), Why);
	}
}

void FQueue::Forget(int32 Guid)
{
	TriesOf.Remove(Guid);
}

void FQueue::Reset()
{
	*this = FQueue();
}
}
