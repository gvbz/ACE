#pragma once

#include "CoreMinimal.h"

struct FACEAppraisalInfo;
class FACESession;

/**
 * New interface, after-merge build 1 (gvbz, 2026-12-01): the four Ratings rows of the Backpack page show the server's totals from an
 * appraisal of oneself, the numbers behind the examine text's Dmg/CritDmg %Rating and %Resist lines (ACEAppraisalFormatting.h).
 * - The appraisal is asked for quietly (UACEClientSubsystem::RequestBackgroundAppraisal) when the Backpack page opens and when worn
 *   items or enchantments change while it is open. Not on a timer. At most one request is out at a time.
 * - It opens no examine window and prints nothing: retail's examine never gets a background reply the player did not ask for (the
 *   client's filter), and the new interface's examine window skips it (TakeQuietReply). An examine the player asks for works as before,
 *   also one of oneself while the quiet request is out: the window opens once, on the player's own reply (fixes after build 1).
 * - Asked for before the character is in the world, the request is kept and sent once it is (fixes after build 1).
 * - Ratings reply (2026-12-02): the rows listen to the session before the request goes, so a reply in the same frame (a server on the
 *   local network) is heard.
 * - The server sends each total only when it is not 0: a missing one is 0. Before the first answer the rows show the dash.
 */
namespace PersonalUISelfRatings
{
	/** The appraisal's int properties the rows show: DamageRating 307, CritDamageRating 314, DamageResistRating 308, CritDamageResistRating 316. */
	inline constexpr int32 DamageProperty = 307;
	inline constexpr int32 CritDamageProperty = 314;
	inline constexpr int32 DamageResistProperty = 308;
	inline constexpr int32 CritDamageResistProperty = 316;

	/** In the page's row order: Damage, Damage Resist, Critical Damage, Critical Damage Reduction. */
	struct FValues
	{
		int32 Damage = 0;
		int32 DamageResist = 0;
		int32 CritDamage = 0;
		int32 CritDamageResist = 0;
		int32 Row(int32 Index) const;
		bool operator==(const FValues& O) const = default;
	};
	FValues FromAppraisal(const FACEAppraisalInfo& Info);
	/** The row's text: the number, or the en dash before the first answer. */
	FString RowText(int32 Index);

	/** The totals of the last answer about oneself; unset before the first one (or after another character entered the world). */
	const TOptional<FValues>& Get();
	/** Grows with every answer (the page sets its texts when it changed). */
	uint32 Revision();

	/** Asks for an appraisal of oneself now, or after the one that is out (Why: for the log). */
	void Request(const TCHAR* Why);
	/** An appraisal reply: about oneself (SelfGuid), it gives the totals. */
	void HandleAppraisal(const FACEAppraisalInfo& Info, int32 SelfGuid);
	/** The next reply about Guid answers the quiet request (not one the player asked for). */
	bool IsQuietReply(int32 Guid);
	/**
	 * The examine window's own check, first for every reply: true for the reply to the quiet request, which it skips, and then false
	 * for the replies after it. Its own state, so the order the session calls the two handlers in does not matter.
	 */
	bool TakeQuietReply(int32 Guid);
	/** Once a frame while a Backpack page is open: follows the session (its events), runs WaitTick and sends a request asked for. */
	void Tick();
	/**
	 * Package check (gvbz, 2026-12-02): the quiet request's wait, run by a core ticker from the request until its reply or its timeout,
	 * with or without a Backpack page (and by Tick). Its reply came: the skip goes; 10 s with no reply: the request and the skip go.
	 */
	void WaitTick();
	/**
	 * After-merge build 2 (gvbz, 2026-12-02): the last Backpack page closed. Package check (2026-12-02): the examine window's skip is kept
	 * until the quiet reply comes or its 10 s run out (WaitTick, with no page open), so a late reply never opens the examine window.
	 */
	void OnLastPageClosed();
	/** Worn items changed on the page: ask again. */
	void OnWornChanged();

	/** Tests: no client, oneself is SelfGuid; requests are counted instead of sent. Off: everything forgotten. */
	void SetTestMode(bool bOn, int32 SelfGuid = 0);
	/** Tests: whether the character is in the world (a request cannot go before; true by default). */
	void SetInWorldForTests(bool bInWorld);
	/** Tests (ratings reply, 2026-12-02): the session a request listens to, set after SetTestMode (none by default: no listening). */
	void SetSessionForTests(const TSharedPtr<FACESession>& Session);
	int32 RequestsSentForTests();
	/** Tests: the clock the timeout reads in test mode (starts at 0 with SetTestMode). */
	void AdvanceTimeForTests(double Seconds);
	/** Tests: whether the wait ticker runs. */
	bool IsWaitTickingForTests();
	void Reset();
	FString Describe();
}
