// New interface, after-merge build 1 (2026-12-01): the Backpack page's Ratings rows from a quiet appraisal of oneself (PersonalUISelfRatings.h).
#include "Personal/UI/PersonalUISelfRatings.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Containers/Ticker.h"

namespace PersonalUISelfRatings
{
namespace
{
	/** Package check (2026-12-02): how long a quiet request (and the examine window's skip) waits for its reply. */
	constexpr double ReplyTimeout = 10.0;

	struct FState
	{
		TOptional<FValues> Values;
		uint32 Revision = 0;
		/** The guid a quiet request is out for (0: none), and whether another is wanted after it. */
		int32 Pending = 0;
		double PendingSince = 0.0;
		bool bWanted = false;
		/** Fixes after build 1: the guid whose next reply the examine window skips (0: none), taken by the examine window itself. */
		int32 ExamineSkip = 0;
		int32 SelfGuid = 0;
		TWeakPtr<FACESession> BoundSession;
		FDelegateHandle AppraisalHandle;
		FDelegateHandle EnchantmentsHandle;
		/** Package check: runs WaitTick while a request or the skip is out, with or without a Backpack page. */
		FTSTicker::FDelegateHandle WaitTicker;
		bool bTestMode = false;
		bool bTestInWorld = true;
		/** Ratings reply (2026-12-02): the session a request listens to in test mode (none: no listening). */
		TSharedPtr<FACESession> TestSession;
		int32 TestRequests = 0;
		double TestNow = 0.0;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	double Now()
	{
		return S().bTestMode ? S().TestNow : FPlatformTime::Seconds();
	}

	void StopWaitTicker()
	{
		FState& St = S();
		if (St.WaitTicker.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(St.WaitTicker);
			St.WaitTicker.Reset();
		}
	}

	void StartWaitTicker()
	{
		FState& St = S();
		if (St.WaitTicker.IsValid())
		{
			return;
		}
		St.WaitTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
		{
			WaitTick();
			FState& Now2 = S();
			if (Now2.Pending == 0 && Now2.ExamineSkip == 0)
			{
				// Done: returning false removes this ticker.
				Now2.WaitTicker.Reset();
				return false;
			}
			return true;
		}));
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: ratings %s"), *Text);
	}

	void Unbind()
	{
		FState& St = S();
		if (const TSharedPtr<FACESession> Old = St.BoundSession.Pin())
		{
			Old->OnAppraisal.Remove(St.AppraisalHandle);
			Old->OnEnchantmentsChanged.Remove(St.EnchantmentsHandle);
		}
		St.BoundSession.Reset();
		St.AppraisalHandle.Reset();
		St.EnchantmentsHandle.Reset();
	}

	/**
	 * Ratings reply (2026-12-02): listens to the session's appraisals and enchantments (none: stops listening). Called before a request
	 * goes, not only from the page's Tick: a server on the local network answers within the frame the page is built in, before its
	 * first Tick.
	 */
	void Listen(const TSharedPtr<FACESession>& Session)
	{
		FState& St = S();
		if (Session == St.BoundSession.Pin())
		{
			return;
		}
		Unbind();
		if (!Session)
		{
			return;
		}
		St.BoundSession = Session;
		St.AppraisalHandle = Session->OnAppraisal.AddLambda([](const FACEAppraisalInfo& Info) { HandleAppraisal(Info, S().SelfGuid); });
		// Enchantments change the totals: asked again while a Backpack page is open.
		St.EnchantmentsHandle = Session->OnEnchantmentsChanged.AddLambda([]
		{
			if (PersonalUIBackpack::Pages().Num() > 0)
			{
				S().bWanted = true;
			}
		});
	}

	/** Sends the request; false when it cannot go yet (the character is not in the world): the caller keeps the wish. */
	bool Send()
	{
		FState& St = S();
		if (St.bTestMode)
		{
			if (!St.bTestInWorld)
			{
				return false;
			}
			Listen(St.TestSession);
			St.Pending = St.SelfGuid;
			St.ExamineSkip = St.SelfGuid;
			St.PendingSince = Now();
			StartWaitTicker();
			++St.TestRequests;
			return true;
		}
		UACEClientSubsystem* C = PersonalUIServerWindows::Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		const int32 Self = C ? C->GetPlayerGuid() : 0;
		if (!Session || Session->GetState() != EACESessionState::InWorld || Self == 0)
		{
			return false;
		}
		St.SelfGuid = Self;
		Listen(Session);
		St.Pending = Self;
		St.ExamineSkip = Self;
		St.PendingSince = Now();
		StartWaitTicker();
		C->RequestBackgroundAppraisal(Self);
		Log(TEXT("appraisal of oneself sent"));
		return true;
	}
}

int32 FValues::Row(int32 Index) const
{
	switch (Index)
	{
	case 0: return Damage;
	case 1: return DamageResist;
	case 2: return CritDamage;
	case 3: return CritDamageResist;
	default: return 0;
	}
}

FValues FromAppraisal(const FACEAppraisalInfo& Info)
{
	// The fields the examine text's Dmg/CritDmg lines use (ACEAppraisalFormatting.h), filled from properties 307, 314, 308 and 316;
	// the server leaves out a total of 0, and the field stays 0.
	FValues V;
	V.Damage = Info.DamageRating;
	V.CritDamage = Info.CritDamageRating;
	V.DamageResist = Info.DamageResistRating;
	V.CritDamageResist = Info.CritDamageResistRating;
	return V;
}

FString RowText(int32 Index)
{
	const TOptional<FValues>& V = S().Values;
	return V.IsSet() ? FString::FromInt(V->Row(Index)) : FString::Chr(TCHAR(0x2013));
}

const TOptional<FValues>& Get()
{
	return S().Values;
}

uint32 Revision()
{
	return S().Revision;
}

void Request(const TCHAR* Why)
{
	FState& St = S();
	St.bWanted = true;
	Log(FString::Printf(TEXT("asked for (%s)%s"), Why, St.Pending ? TEXT(", after the one that is out") : TEXT("")));
	// Fixes after build 1: the wish is kept until the request goes (before the character is in the world, the page's Tick sends it then).
	if (St.Pending == 0 && Send())
	{
		St.bWanted = false;
	}
}

void HandleAppraisal(const FACEAppraisalInfo& Info, int32 SelfGuid)
{
	FState& St = S();
	if (SelfGuid == 0 || Info.ObjectGuid != SelfGuid)
	{
		return;
	}
	// Any appraisal of oneself carries the totals (the player's own examine too).
	const FValues V = FromAppraisal(Info);
	if (!St.Values.IsSet() || !(St.Values.GetValue() == V))
	{
		St.Values = V;
		++St.Revision;
		Log(FString::Printf(TEXT("Damage %d, Damage Resist %d, Critical Damage %d, Critical Damage Reduction %d"), V.Damage, V.DamageResist, V.CritDamage, V.CritDamageResist));
	}
	else if (St.Revision == 0)
	{
		++St.Revision;
	}
	if (St.Pending == Info.ObjectGuid)
	{
		St.Pending = 0;
	}
}

bool IsQuietReply(int32 Guid)
{
	return Guid != 0 && S().ExamineSkip == Guid;
}

bool TakeQuietReply(int32 Guid)
{
	FState& St = S();
	if (Guid == 0 || St.ExamineSkip != Guid)
	{
		return false;
	}
	St.ExamineSkip = 0;
	return true;
}

void OnLastPageClosed()
{
	FState& St = S();
	// Package check (2026-12-02): the skip is kept until the quiet reply comes or its time runs out, so a late reply opens nothing; the
	// wait ticker follows it with no page open.
	if (St.Pending != 0 || St.ExamineSkip != 0)
	{
		Log(TEXT("the last Backpack page closed: the examine window's skip kept until the reply or the timeout"));
		StartWaitTicker();
	}
}

void WaitTick()
{
	FState& St = S();
	// Fixes after build 1: the quiet reply came (and the examine window, which takes it in the same broadcast, had its chance): nothing
	// left to skip, so a later reply the player asked for is never taken for it.
	if (St.Pending == 0)
	{
		St.ExamineSkip = 0;
	}
	// A request with no answer (the server dropped it) does not block the next one, or the examine window, forever.
	if (St.Pending != 0 && Now() - St.PendingSince > ReplyTimeout)
	{
		Log(TEXT("no reply to the appraisal of oneself: the request and the examine window's skip dropped"));
		St.Pending = 0;
		St.ExamineSkip = 0;
	}
}

void Tick()
{
	FState& St = S();
	WaitTick();
	if (!St.bTestMode)
	{
		UACEClientSubsystem* C = PersonalUIServerWindows::Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		const int32 Self = C ? C->GetPlayerGuid() : 0;
		if (Self != St.SelfGuid)
		{
			// Another character (or none): its numbers are not known yet.
			St.SelfGuid = Self;
			St.Values.Reset();
			St.Pending = 0;
			St.ExamineSkip = 0;
			++St.Revision;
		}
		Listen(Session);
	}
	if (St.bWanted && St.Pending == 0 && Send())
	{
		St.bWanted = false;
	}
}

void OnWornChanged()
{
	Request(TEXT("worn items changed"));
}

void SetTestMode(bool bOn, int32 SelfGuid)
{
	Reset();
	S().bTestMode = bOn;
	S().SelfGuid = bOn ? SelfGuid : 0;
	S().Revision = 1000;
}

void SetInWorldForTests(bool bInWorld)
{
	S().bTestInWorld = bInWorld;
}

void SetSessionForTests(const TSharedPtr<FACESession>& Session)
{
	S().TestSession = Session;
}

int32 RequestsSentForTests()
{
	return S().TestRequests;
}

void AdvanceTimeForTests(double Seconds)
{
	S().TestNow += Seconds;
}

bool IsWaitTickingForTests()
{
	return S().WaitTicker.IsValid();
}

void Reset()
{
	Unbind();
	StopWaitTicker();
	const bool bTest = S().bTestMode;
	S() = FState();
	S().bTestMode = bTest;
}

FString Describe()
{
	const FState& St = S();
	return FString::Printf(TEXT("rows %s, %s, %s, %s; request %s%s"), *RowText(0), *RowText(1), *RowText(2), *RowText(3),
		St.Pending ? TEXT("out") : TEXT("none"), St.bWanted ? TEXT(", another wanted") : TEXT(""));
}
}
