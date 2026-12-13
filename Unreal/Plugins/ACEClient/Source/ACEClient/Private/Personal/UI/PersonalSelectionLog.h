#pragma once

#include "CoreMinimal.h"

class FACESession;

/**
 * New interface, fixes 2 (2026-11-28): a log row for every change of the selected object, to explain the selection that jumped after a
 * click into magic mode (one of six clicks selected a Cow). Removed again once the cause is found.
 *
 * Every change of the selection goes through FACESession::SetSelectedObjectInternal, which broadcasts the session's OnSelectionChanged
 * at once (on the same call stack). This file listens to that event from its own code (no line in the session's file): a change of the
 * selected object (another id) writes one row with the object before, the object after (id and name) and who asked for it.
 *
 * About 60 places call SelectObject (the world click, keys, the retail interface, the new interface, the session's own server handlers,
 * plugins, VR); they cannot be told apart in one place, so the row carries a short call stack (the frames above the selection's own
 * path) and a caller name read from it (world click, target bar, key, server, plugin, console, ...).
 *
 * It changes nothing else: what is selected and when stay the same. Only the return addresses are taken at the change (a few
 * microseconds); their names are read on a worker thread, so the first row, which loads the symbols, does not hold up the game. Each row
 * says when the change happened (UTC time and frame).
 *
 * Written only while the new interface is on, under the log category LogPersonalSelection.
 */
namespace PersonalSelectionLog
{
	struct FFrame
	{
		FString Function;
		FString File;
		int32 Line = 0;
	};

	/** The caller's name from the frames above the selection's path: the first frame that tells, "console (...)" for a console command. */
	FString CallerOf(TConstArrayView<FFrame> Frames);
	/** The frames above the selection's own path (the log, delegates, SetSelectedObjectInternal, SelectObject), without delegate plumbing. */
	TArray<FFrame> CallerFrames(TConstArrayView<FFrame> AllFrames);
	/** One row: Selection: <before> -> <after> by <caller> at <when> [<frames>]. */
	FString Row(int32 BeforeGuid, const FString& BeforeName, int32 AfterGuid, const FString& AfterName, const FString& When,
		TConstArrayView<FFrame> Frames);

	/** Each tick: listens to the client's session (again when it is another). */
	void Tick();
	/** Listens to this session (tests; Tick does it for the client's). */
	void Bind(const TSharedPtr<FACESession>& Session);
	/** Stops listening and writes what waits. */
	void Unbind();

	/** Tests: the rows written are also given here; Flush writes what waits at once (on the calling thread). */
	void SetRowSinkForTests(TFunction<void(const FString&)> Sink);
	void FlushForTests();
	int32 RowsWritten();
}
