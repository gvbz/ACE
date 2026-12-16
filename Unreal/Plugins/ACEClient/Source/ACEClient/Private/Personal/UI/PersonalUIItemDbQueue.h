#pragma once

#include "CoreMinimal.h"

/**
 * New interface, item database: the quiet appraisals for the store, with no client.
 * - One a second, worn items first, the rest in the store's order; three tries an item at most (a try with no reply in
 *   AnswerSeconds counts; the next item is not asked before).
 * - The other quiet appraisals (the Backpack's Ratings, Recharge Equipment, the recovery items, Thwargle's automations) are not
 *   changed and go first: the store's request waits AfterOtherSeconds after the last moment one of them was out.
 * - Nothing while the option is off (the caller passes bOn).
 * - The Global Inventory build (gvbz, 2026-12-09): while a storage is open its items go four a second (one every FastIntervalSeconds); the packs stay at
 *   one a second (they come first, so the storage waits for them). If the server refuses one of the storage's or a reply comes later
 *   than LateSeconds, that opening drops back to one a second (SetOpening starts a new opening).
 */
namespace PersonalUIItemDb
{
	class FQueue
	{
	public:
		static constexpr double IntervalSeconds = 1.0;
		static constexpr double AfterOtherSeconds = 1.0;
		/** The plugin's ID_TIMEOUT (main.lua 47). */
		static constexpr double AnswerSeconds = 6.0;
		static constexpr int32 MaxTries = 3;
		/** An open storage's items. */
		static constexpr double FastIntervalSeconds = 0.25;
		static constexpr double LateSeconds = 2.0;

		struct FWanted
		{
			int32 Guid = 0;
			bool bWorn = false;
			/** In the storage open now: four a second while that opening is not slowed. */
			bool bStorage = false;
		};

		/** The item to appraise now (and it counts as sent), or 0. LastOtherQuiet: when another quiet appraisal was last out. */
		int32 Next(TConstArrayView<FWanted> Wanted, double Now, double LastOtherQuiet, bool bOn);
		/** A reply for this item came: the wait ends if it was the one asked. Now: when (a storage item's late reply slows the opening). */
		void Replied(int32 Guid, double Now = -1.0);
		/** The server refused this item's appraisal: a storage item's slows the opening to one a second. */
		void Refused(int32 Guid);
		/** The storage open now (0: none); another one starts a new opening at four a second. */
		void SetOpening(int32 StorageGuid);
		int32 Opening() const { return OpeningGuid; }
		/** This opening dropped back to one a second. */
		bool IsSlowed() const { return bSlowed; }
		/** The storage's appraisals of this opening: sent, answered, the reply times (s) and why it slowed. */
		int32 NumFastSent() const { return FastSent; }
		const TArray<double>& FastReplyTimes() const { return FastReplies; }
		const FString& SlowedWhy() const { return SlowedReason; }
		/** The item asked and still waited for; 0: none. */
		int32 Pending() const { return PendingGuid; }
		bool IsPending(int32 Guid) const { return Guid != 0 && Guid == PendingGuid; }
		int32 Tries(int32 Guid) const { return TriesOf.FindRef(Guid); }
		bool GaveUp(int32 Guid) const { return Tries(Guid) >= MaxTries; }
		/** Its look changed: three new tries. */
		void Forget(int32 Guid);
		void Reset();
		int32 NumSent() const { return Sent; }
		/** The time of the last request. */
		double LastSentAt() const { return SentAt; }

	private:
		int32 PendingGuid = 0;
		bool bPendingStorage = false;
		double SentAt = -1.0e9;
		int32 OpeningGuid = 0;
		bool bSlowed = false;
		int32 FastSent = 0;
		TArray<double> FastReplies;
		FString SlowedReason;
		void Slow(const TCHAR* Why);
		TMap<int32, int32> TriesOf;
		int32 Sent = 0;
	};
}
