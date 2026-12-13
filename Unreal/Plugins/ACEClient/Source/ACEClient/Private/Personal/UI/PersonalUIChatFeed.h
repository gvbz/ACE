#pragma once

#include "CoreMinimal.h"

struct FACEChatDisplayLine;
class UACEUIGameplayBinder;

/**
 * New interface, own chat windows, build 1 (gvbz, 2026-12-03; the analysis report 2026-12-03_UI_ChatRebuild_Analysis_P1): the feed.
 * The chat system stays Thwargle's: every line is routed, filtered, colored and formatted by his binder and stored per chat window
 * (ChatDisplayLines, 120 a window, each with a serial), with one revision number that goes up on every stored line and every clear. The
 * own window reads that store as his VR chat does (ACEVRChat.cpp): it compares the revision once a frame; on a change it drops the lines
 * older than the first stored serial and takes the stored lines above the last serial it has. A store with fewer lines than the own log
 * (@clear) empties the own log first. A frame without a change costs the one comparison.
 */
namespace PersonalUIChatFeed
{
	struct FLine
	{
		uint64 Serial = 0;
		FString Text;
		/** The click sender (a click on the line starts a tell to it); empty for none. */
		FString Sender;
		FLinearColor Color = FLinearColor::White;
	};

	/** What a read changed: the lines dropped from the front (all of them: bCleared) and the lines added at the end. */
	struct FChange
	{
		int32 Dropped = 0;
		int32 Added = 0;
		bool bCleared = false;
		bool Any() const { return Dropped > 0 || Added > 0 || bCleared; }
	};

	/** One chat window's lines as last read, with no Slate. */
	struct FFeed
	{
		TArray<FLine> Lines;
		/** His revision at the last read. */
		uint64 Revision = 0;
		bool bRead = false;

		/** The store did not change since the last read. */
		bool IsCurrent(uint64 InRevision) const { return bRead && Revision == InRevision; }
		/** Takes the store at a revision. */
		FChange Take(uint64 InRevision, TConstArrayView<FACEChatDisplayLine> Store);
		/** Forgets everything: the next read fills the log from the store. */
		void Reset();
	};

	/** Tests: how many reads found a changed revision, and how many frames asked. */
	int32 ReadsForTests();
	int32 AsksForTests();
	void ResetCountsForTests();
	/** Reads a binder's store for a window into a feed when its revision changed; an unchanged revision returns at once. */
	FChange Read(FFeed& Feed, const UACEUIGameplayBinder* Binder, int32 Window);
}
