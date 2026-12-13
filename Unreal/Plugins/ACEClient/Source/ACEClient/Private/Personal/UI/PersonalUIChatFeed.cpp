// New interface, own chat windows: the feed (PersonalUIChatFeed.h).
#include "Personal/UI/PersonalUIChatFeed.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "UI/ACEUIGameplayBinder.h"

namespace PersonalUIChatFeed
{
namespace
{
	int32 Reads = 0;
	int32 Asks = 0;
}

FChange FFeed::Take(uint64 InRevision, TConstArrayView<FACEChatDisplayLine> Store)
{
	FChange Change;
	Revision = InRevision;
	bRead = true;
	// The lines older than the first stored one are gone from his store (the cap of 120, or a clear).
	int32 Drop = 0;
	if (Store.Num() == 0)
	{
		Drop = Lines.Num();
	}
	else
	{
		while (Drop < Lines.Num() && Lines[Drop].Serial < Store[0].Serial)
		{
			++Drop;
		}
		// Fewer stored lines than the own log still has: the store was cleared and filled again.
		if (Lines.Num() - Drop > Store.Num())
		{
			Drop = Lines.Num();
		}
	}
	if (Drop > 0)
	{
		Change.Dropped = Drop;
		Change.bCleared = Drop == Lines.Num();
		Lines.RemoveAt(0, Drop, EAllowShrinking::No);
	}
	const uint64 Last = Lines.Num() ? Lines.Last().Serial : 0;
	for (const FACEChatDisplayLine& Each : Store)
	{
		if (Each.Serial > Last)
		{
			FLine& Line = Lines.AddDefaulted_GetRef();
			Line.Serial = Each.Serial;
			Line.Text = Each.Text;
			Line.Sender = Each.Sender;
			Line.Color = Each.Color;
			++Change.Added;
		}
	}
	return Change;
}

void FFeed::Reset()
{
	Lines.Reset();
	Revision = 0;
	bRead = false;
}

int32 ReadsForTests()
{
	return Reads;
}

int32 AsksForTests()
{
	return Asks;
}

void ResetCountsForTests()
{
	Reads = 0;
	Asks = 0;
}

FChange Read(FFeed& Feed, const UACEUIGameplayBinder* Binder, int32 Window)
{
	++Asks;
	const uint64 Revision = FPersonalNewInterface::ChatRevision(Binder);
	if (!Binder || Feed.IsCurrent(Revision))
	{
		return FChange();
	}
	++Reads;
	return Feed.Take(Revision, FPersonalNewInterface::ChatLines(Binder, Window));
}
}
