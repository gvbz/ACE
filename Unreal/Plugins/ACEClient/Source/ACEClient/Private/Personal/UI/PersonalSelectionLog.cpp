#include "Personal/UI/PersonalSelectionLog.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "Async/Async.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformStackWalk.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include <atomic>

DEFINE_LOG_CATEGORY_STATIC(LogPersonalSelection, Log, All);

namespace PersonalSelectionLogData
{
	/** A change taken on the game thread; its frames are named later. */
	struct FSlPending
	{
		int32 BeforeGuid = 0;
		FString BeforeName;
		int32 AfterGuid = 0;
		FString AfterName;
		FString When;
		TArray<uint64> Pcs;
	};

	struct FSlState
	{
		TWeakPtr<FACESession> Session;
		FDelegateHandle Handle;
		/** The selection last seen: SetSelectedObjectInternal raises the serial; a meter or name update keeps it. */
		bool bSeen = false;
		uint32 LastSerial = 0;
		int32 LastGuid = 0;
		FString LastName;
		FCriticalSection Lock;
		TArray<FSlPending> Waiting;
		TFuture<void> Worker;
		TFunction<void(const FString&)> Sink;
		std::atomic<int32> Rows{0};
		/** Bound by a test: Tick leaves it. */
		bool bHeldForTests = false;
	};

	FSlState& SlState()
	{
		static FSlState S;
		return S;
	}

	bool Has(const FString& Text, const TCHAR* Part)
	{
		return Text.Contains(Part, ESearchCase::CaseSensitive);
	}

	/** The selection's own path: everything from here down to the event is the same for every caller. */
	bool IsPathFrame(const PersonalSelectionLog::FFrame& F)
	{
		return Has(F.Function, TEXT("SetSelectedObjectInternal")) || Has(F.Function, TEXT("FACESession::SelectObject"))
			|| Has(F.Function, TEXT("UACEClientSubsystem::SelectObject")) || Has(F.Function, TEXT("UACEClientSubsystem::SelectInventoryObject"));
	}

	/** Delegate and function plumbing, the log and the stack walk: left out of the row. */
	bool IsPlumbing(const PersonalSelectionLog::FFrame& F)
	{
		const FString& N = F.Function;
		return N.IsEmpty() || Has(N, TEXT("DelegateInstance")) || Has(N, TEXT("TDelegate")) || Has(N, TEXT("TMulticastDelegate"))
			|| Has(N, TEXT("TBaseDelegate")) || Has(N, TEXT("UE::Core::Private")) || Has(N, TEXT("TFunctionRef")) || Has(N, TEXT("Invoke<"))
			|| Has(N, TEXT("std::invoke")) || Has(N, TEXT("PersonalSelectionLog")) || Has(N, TEXT("StackWalk"))
			|| Has(F.File, TEXT("PersonalSelectionLog"));
	}

	bool IsConsole(const PersonalSelectionLog::FFrame& F)
	{
		const FString Text = F.Function + TEXT(" ") + F.File;
		return Has(Text, TEXT("ConsoleManager")) || Has(Text, TEXT("FConsoleCommand")) || Has(Text, TEXT("ProcessConsoleExec"))
			|| Has(Text, TEXT("UEngine::Exec")) || Has(Text, TEXT("UGameEngine::Exec")) || Has(Text, TEXT("UGameViewportClient::Exec"))
			|| Has(Text, TEXT("UConsole::"));
	}

	/** What a frame tells about the caller, or null. */
	const TCHAR* KindOf(const PersonalSelectionLog::FFrame& F)
	{
		const FString Text = F.Function + TEXT(" ") + F.File;
		if (Has(Text, TEXT("::RunTest")) || Has(Text, TEXT("FAutomationTestFramework")))
		{
			return TEXT("test");
		}
		if (Has(Text, TEXT("PersonalUITargetBar")) || Has(Text, TEXT("PersonalUITargetToolbar")))
		{
			return TEXT("target bar");
		}
		if (Has(Text, TEXT("PollObjectClick")) || Has(Text, TEXT("IdentifyAtScreenPosition")))
		{
			return TEXT("world click");
		}
		// The controller's key selections (CycleNearbyTarget, SelectLastAttacker) are inlined into its PlayerTick in the packaged
		// client; its world click (PollObjectClick) is a frame of its own and is named above.
		if (Has(Text, TEXT("Keyboard")) || Has(Text, TEXT("CycleNearbyTarget")) || Has(Text, TEXT("SelectLastAttacker")) || Has(Text, TEXT("InputKey"))
			|| Has(Text, TEXT("AACEPlayerController::PlayerTick")))
		{
			return TEXT("key");
		}
		if (Has(Text, TEXT("ACEPlugin")) || Has(Text, TEXT("ActionDeck")) || Has(Text, TEXT("Lua")) || Has(Text, TEXT("sol::")))
		{
			return TEXT("plugin");
		}
		if (Has(Text, TEXT("FACESession::")) || Has(Text, TEXT("ACESession")))
		{
			return TEXT("server");
		}
		if (Has(Text, TEXT("PersonalHealthBars")))
		{
			return TEXT("health bar click");
		}
		if (Has(Text, TEXT("Personal")))
		{
			return TEXT("new interface");
		}
		if (Has(Text, TEXT("TryAutoTargetOnCombatEnter")))
		{
			return TEXT("combat auto-target");
		}
		if (Has(Text, TEXT("TryHandleOverlayClick")))
		{
			return TEXT("retail overlay click");
		}
		if (Has(Text, TEXT("UACEUIGameplayBinder")) || Has(Text, TEXT("ACEUIGameplayBinder")))
		{
			return TEXT("retail interface");
		}
		if (Has(Text, TEXT("UACEGameHUDWidget")))
		{
			return TEXT("retail HUD");
		}
		if (Has(Text, TEXT("ACEVR")))
		{
			return TEXT("VR");
		}
		if (Has(Text, TEXT("ACEMobile")))
		{
			return TEXT("mobile");
		}
		if (Has(Text, TEXT("ACEWorldPresenter")))
		{
			return TEXT("world (object gone)");
		}
		if (Has(Text, TEXT("UACEClientSubsystem")))
		{
			return TEXT("client");
		}
		return nullptr;
	}

	FString Describe(int32 Guid, const FString& Name)
	{
		return Guid ? FString::Printf(TEXT("0x%08X '%s'"), uint32(Guid), *Name) : FString(TEXT("none"));
	}

	TArray<PersonalSelectionLog::FFrame> Named(const TArray<uint64>& Pcs)
	{
		TArray<PersonalSelectionLog::FFrame> Out;
		for (const uint64 Pc : Pcs)
		{
			FProgramCounterSymbolInfo Info;
			FPlatformStackWalk::ProgramCounterToSymbolInfo(Pc, Info);
			PersonalSelectionLog::FFrame F;
			F.Function = ANSI_TO_TCHAR(Info.FunctionName);
			F.File = FPaths::GetCleanFilename(FString(ANSI_TO_TCHAR(Info.Filename)));
			F.Line = Info.LineNumber;
			Out.Add(MoveTemp(F));
		}
		return Out;
	}

	void Write(const FSlPending& P, bool bSink)
	{
		const TArray<PersonalSelectionLog::FFrame> Frames = PersonalSelectionLog::CallerFrames(Named(P.Pcs));
		const FString Line = PersonalSelectionLog::Row(P.BeforeGuid, P.BeforeName, P.AfterGuid, P.AfterName, P.When, Frames);
		UE_LOG(LogPersonalSelection, Display, TEXT("%s"), *Line);
		++SlState().Rows;
		if (bSink && SlState().Sink)
		{
			SlState().Sink(Line);
		}
	}

	TArray<FSlPending> TakeWaiting()
	{
		FSlState& S = SlState();
		FScopeLock Guard(&S.Lock);
		TArray<FSlPending> Out = MoveTemp(S.Waiting);
		S.Waiting.Reset();
		return Out;
	}

	/** The rows waiting are written on a worker (one at a time, in order). */
	void StartWorker()
	{
		FSlState& S = SlState();
		if (S.Worker.IsValid() && !S.Worker.IsReady())
		{
			return;
		}
		{
			FScopeLock Guard(&S.Lock);
			if (S.Waiting.IsEmpty())
			{
				return;
			}
		}
		S.Worker = Async(EAsyncExecution::ThreadPool, []
		{
			for (const FSlPending& P : TakeWaiting())
			{
				Write(P, false);
			}
		});
	}

	void OnSelection(const FACESelectedObject& Sel)
	{
		FSlState& S = SlState();
		if (S.bSeen && Sel.SelectionSerial == S.LastSerial)
		{
			// A meter or name update of the same selection (no SelectObject).
			if (Sel.Guid == S.LastGuid)
			{
				S.LastName = Sel.Name;
			}
			return;
		}
		// A lower serial: the session was reset (it leaves the world without an event), so nothing was selected before.
		const bool bReset = S.bSeen && Sel.SelectionSerial < S.LastSerial;
		const int32 BeforeGuid = bReset ? 0 : S.LastGuid;
		FString BeforeName = bReset ? FString() : S.LastName;
		S.bSeen = true;
		S.LastSerial = Sel.SelectionSerial;
		if (Sel.Guid == BeforeGuid)
		{
			S.LastName = Sel.Name;
			return;
		}
		S.LastGuid = Sel.Guid;
		S.LastName = Sel.Name;
		if (!FPersonalNewInterface::IsActive())
		{
			return;
		}
		if (BeforeName.IsEmpty() && BeforeGuid)
		{
			if (const TSharedPtr<FACESession> Session = S.Session.Pin())
			{
				if (const FACEWorldObject* Obj = Session->GetWorldObjects().Find(BeforeGuid))
				{
					BeforeName = Obj->Name;
				}
			}
		}
		FSlPending P;
		P.BeforeGuid = BeforeGuid;
		P.BeforeName = MoveTemp(BeforeName);
		P.AfterGuid = Sel.Guid;
		P.AfterName = Sel.Name;
		P.When = FString::Printf(TEXT("%s UTC, frame %llu"), *FDateTime::UtcNow().ToString(TEXT("%H:%M:%S.%s")), uint64(GFrameCounter));
		uint64 Pcs[40] = {};
		const uint32 Depth = FPlatformStackWalk::CaptureStackBackTrace(Pcs, UE_ARRAY_COUNT(Pcs));
		P.Pcs.Append(Pcs, int32(Depth));
		{
			FScopeLock Guard(&S.Lock);
			S.Waiting.Add(MoveTemp(P));
		}
	}

	void BindTo(const TSharedPtr<FACESession>& Session)
	{
		FSlState& S = SlState();
		if (S.Session.HasSameObject(Session.Get()) && Session.IsValid() == S.Handle.IsValid())
		{
			return;
		}
		if (const TSharedPtr<FACESession> Old = S.Session.Pin())
		{
			Old->OnSelectionChanged.Remove(S.Handle);
		}
		S.Handle.Reset();
		S.Session = Session;
		S.bSeen = false;
		S.LastGuid = 0;
		S.LastName.Reset();
		if (Session)
		{
			// The selection now is the one before the first change.
			const FACESelectedObject& Now = Session->GetSelectedObject();
			S.bSeen = true;
			S.LastSerial = Now.SelectionSerial;
			S.LastGuid = Now.Guid;
			S.LastName = Now.Name;
			S.Handle = Session->OnSelectionChanged.AddStatic(&OnSelection);
		}
	}

	FAutoConsoleCommand Command(TEXT("personal.UI.SelectionLog"),
		TEXT("New interface, fixes 2: the selection log (LogPersonalSelection). Says whether it listens and how many rows it wrote."),
		FConsoleCommandDelegate::CreateLambda([]
		{
			FSlState& S = SlState();
			UE_LOG(LogPersonalSelection, Display, TEXT("Selection log: %s, new interface %s, %d rows written, selected now %s"),
				S.Session.IsValid() ? TEXT("listening") : TEXT("not listening"), FPersonalNewInterface::IsActive() ? TEXT("on") : TEXT("off"),
				S.Rows.load(), *Describe(S.LastGuid, S.LastName));
		}));
}

namespace PersonalSelectionLog
{

TArray<FFrame> CallerFrames(TConstArrayView<FFrame> AllFrames)
{
	int32 Start = 0;
	for (int32 I = 0; I < AllFrames.Num(); ++I)
	{
		if (PersonalSelectionLogData::IsPathFrame(AllFrames[I]))
		{
			Start = I + 1;
		}
	}
	TArray<FFrame> Out;
	for (int32 I = Start; I < AllFrames.Num(); ++I)
	{
		if (!PersonalSelectionLogData::IsPlumbing(AllFrames[I]) && !PersonalSelectionLogData::IsPathFrame(AllFrames[I]))
		{
			Out.Add(AllFrames[I]);
		}
	}
	return Out;
}

FString CallerOf(TConstArrayView<FFrame> Frames)
{
	const int32 Look = FMath::Min(Frames.Num(), 12);
	const TCHAR* Kind = nullptr;
	bool bConsole = false;
	for (int32 I = 0; I < Look; ++I)
	{
		bConsole = bConsole || PersonalSelectionLogData::IsConsole(Frames[I]);
		if (!Kind)
		{
			Kind = PersonalSelectionLogData::KindOf(Frames[I]);
		}
	}
	const FString Name = Kind ? FString(Kind) : FString(TEXT("other"));
	return bConsole ? FString::Printf(TEXT("console (%s)"), *Name) : Name;
}

FString Row(int32 BeforeGuid, const FString& BeforeName, int32 AfterGuid, const FString& AfterName, const FString& When,
	TConstArrayView<FFrame> Frames)
{
	TArray<FString> Shown;
	for (int32 I = 0; I < Frames.Num() && Shown.Num() < 5; ++I)
	{
		FString F = Frames[I].Function.Replace(TEXT("`anonymous namespace'::"), TEXT("")).Left(120);
		if (!Frames[I].File.IsEmpty())
		{
			F += FString::Printf(TEXT(" %s:%d"), *Frames[I].File, Frames[I].Line);
		}
		Shown.Add(F);
	}
	return FString::Printf(TEXT("Selection: %s -> %s by %s at %s [%s]"), *PersonalSelectionLogData::Describe(BeforeGuid, BeforeName), *PersonalSelectionLogData::Describe(AfterGuid, AfterName),
		*CallerOf(Frames), *When, Shown.IsEmpty() ? TEXT("no frames") : *FString::Join(Shown, TEXT(" < ")));
}

void Bind(const TSharedPtr<FACESession>& Session)
{
	PersonalSelectionLogData::BindTo(Session);
	PersonalSelectionLogData::SlState().bHeldForTests = Session.IsValid();
}

void Unbind()
{
	PersonalSelectionLogData::BindTo(nullptr);
	PersonalSelectionLogData::SlState().bHeldForTests = false;
	FlushForTests();
}

void Tick()
{
	if (!PersonalSelectionLogData::SlState().bHeldForTests)
	{
		UACEClientSubsystem* Client = PersonalUITargetBar::Client();
		PersonalSelectionLogData::BindTo(Client ? Client->GetSession() : nullptr);
	}
	PersonalSelectionLogData::StartWorker();
}

void SetRowSinkForTests(TFunction<void(const FString&)> Sink)
{
	PersonalSelectionLogData::SlState().Sink = MoveTemp(Sink);
}

void FlushForTests()
{
	PersonalSelectionLogData::FSlState& S = PersonalSelectionLogData::SlState();
	if (S.Worker.IsValid())
	{
		S.Worker.Wait();
	}
	for (const PersonalSelectionLogData::FSlPending& P : PersonalSelectionLogData::TakeWaiting())
	{
		PersonalSelectionLogData::Write(P, true);
	}
}

int32 RowsWritten()
{
	return PersonalSelectionLogData::SlState().Rows.load();
}
}
