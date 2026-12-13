#include "Personal/UI/PersonalUIMapPerf.h"
#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalUIMapView.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "RenderTimer.h"

namespace PersonalUIMapPerf
{
int32 GOn = 0;

namespace
{
	constexpr int32 NumTimers = int32(ETimer::Count);
	constexpr int32 NumCounters = int32(ECounter::Count);
	const TCHAR* const TimerNames[NumTimers] = {TEXT("surface_update"), TEXT("look_at_live"), TEXT("build_marks"), TEXT("build_layout"), TEXT("build_list"),
		TEXT("page_refresh"), TEXT("update_list"), TEXT("tick_tiles"), TEXT("builder_update"), TEXT("paint"), TEXT("painter_build"),
		TEXT("compass_update"), TEXT("compass_paint"), TEXT("terrain_ask")};
	const TCHAR* const CounterNames[NumCounters] = {TEXT("mark_builds"), TEXT("group_builds"), TEXT("layouts"), TEXT("lists"), TEXT("row_updates"), TEXT("rows_made"),
		TEXT("builder_calls"), TEXT("tiles_arrived"), TEXT("painter_builds"), TEXT("compass_lists"), TEXT("compass_marks"), TEXT("terrain_builds")};

	/** What is added up over a second, and over a case. */
	struct FSpan
	{
		TArray<float> Frame, Game, Render, Gpu;
		double TimerSeconds[NumTimers] = {};
		double TimerMost[NumTimers] = {};
		int32 TimerCalls[NumTimers] = {};
		int32 Counters[NumCounters] = {};
		double Start = 0.0;

		void Reset(double Now)
		{
			*this = FSpan();
			Start = Now;
		}
	};

	struct FState
	{
		FSpan Second;
		FSpan Case;
		FString CaseName;
		FVector2D CaseFrom = FVector2D::ZeroVector;
		bool bCase = false;
		double Began = 0.0;
		FTSTicker::FDelegateHandle Ticker;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	FString Folder()
	{
		return FPaths::ProjectSavedDir() / TEXT("Personal/MapPerf");
	}

	float Median(TArray<float> Values)
	{
		if (Values.IsEmpty())
		{
			return 0.f;
		}
		Values.Sort();
		return Values[Values.Num() / 2];
	}

	float Worst(const TArray<float>& Values)
	{
		float Most = 0.f;
		for (const float V : Values)
		{
			Most = FMath::Max(Most, V);
		}
		return Most;
	}

	float Mean(const TArray<float>& Values)
	{
		double Sum = 0.0;
		for (const float V : Values)
		{
			Sum += V;
		}
		return Values.Num() ? float(Sum / Values.Num()) : 0.f;
	}

	FVector2D PlayerMap()
	{
		const FACEPosition P = PersonalUIWorld::Player();
		return P.IsValid() ? ACEWaypoint::Coordinates(P) : FVector2D::ZeroVector;
	}

	void Append(const TCHAR* File, const FString& Head, const FString& Row)
	{
		const FString Path = Folder() / File;
		const bool bNew = !FPaths::FileExists(Path);
		FFileHelper::SaveStringToFile((bNew ? Head + LINE_TERMINATOR : FString()) + Row + LINE_TERMINATOR, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
			&IFileManager::Get(), FILEWRITE_Append);
	}

	/** The timers (ms a frame, calls) and the counters of a span, as columns. */
	FString Columns(const FSpan& Span)
	{
		const int32 Frames = FMath::Max(1, Span.Frame.Num());
		FString Out;
		for (int32 I = 0; I < NumTimers; ++I)
		{
			Out += FString::Printf(TEXT(",%.4f,%.3f,%d"), Span.TimerSeconds[I] * 1000.0 / Frames, Span.TimerMost[I] * 1000.0, Span.TimerCalls[I]);
		}
		for (int32 I = 0; I < NumCounters; ++I)
		{
			Out += FString::Printf(TEXT(",%d"), Span.Counters[I]);
		}
		return Out;
	}

	FString ColumnHead()
	{
		FString Out;
		for (int32 I = 0; I < NumTimers; ++I)
		{
			Out += FString::Printf(TEXT(",%s_ms_frame,%s_most_ms,%s_calls"), TimerNames[I], TimerNames[I], TimerNames[I]);
		}
		for (int32 I = 0; I < NumCounters; ++I)
		{
			Out += FString::Printf(TEXT(",%s"), CounterNames[I]);
		}
		return Out;
	}

	void WriteSecond(double Now)
	{
		FState& S = State();
		const FSpan& Span = S.Second;
		if (Span.Frame.IsEmpty())
		{
			return;
		}
		const FVector2D At = PlayerMap();
		const FString Row = FString::Printf(TEXT("%.1f,%s,%d,%.3f,%.3f,%.3f,%.3f,%.3f"), Now - S.Began, S.bCase ? *S.CaseName : TEXT(""), Span.Frame.Num(), Median(Span.Frame),
			Worst(Span.Frame), Mean(Span.Game), Mean(Span.Render), Mean(Span.Gpu))
			+ Columns(Span)
			+ FString::Printf(TEXT(",%.4f,%.4f,%.0f,%d"), At.X, At.Y, PersonalUIWorld::ZoomMeters(false), PersonalUIWorld::IsFollowing() ? 1 : 0);
		Append(TEXT("seconds.csv"), TEXT("seconds,case,frames,frame_median_ms,frame_worst_ms,game_ms,render_ms,gpu_ms") + ColumnHead() + TEXT(",east,north,zoom_m,following"), Row);
		const int32 Frames = Span.Frame.Num();
		UE_LOG(LogTemp, Log, TEXT("PersonalUIMapPerf: %s %d frames, frame %.2f ms (worst %.2f), game %.2f, render %.2f, gpu %.2f; a frame: update %.4f (layout %.4f, list %.4f), "
			"page %.4f, tiles %.4f (builder %.4f), paint %.4f (build %.4f), compass %.4f (paint %.4f), terrain %.4f ms; layouts %d, lists %d, rows %d, builder calls %d, tiles %d, painter builds %d, terrain builds %d"),
			S.bCase ? *S.CaseName : TEXT("-"), Frames, Median(Span.Frame), Worst(Span.Frame), Mean(Span.Game), Mean(Span.Render), Mean(Span.Gpu),
			Span.TimerSeconds[int32(ETimer::SurfaceUpdate)] * 1000.0 / Frames, Span.TimerSeconds[int32(ETimer::BuildLayout)] * 1000.0 / Frames,
			Span.TimerSeconds[int32(ETimer::BuildList)] * 1000.0 / Frames, Span.TimerSeconds[int32(ETimer::PageRefresh)] * 1000.0 / Frames,
			Span.TimerSeconds[int32(ETimer::TickTiles)] * 1000.0 / Frames, Span.TimerSeconds[int32(ETimer::BuilderUpdate)] * 1000.0 / Frames,
			Span.TimerSeconds[int32(ETimer::Paint)] * 1000.0 / Frames, Span.TimerSeconds[int32(ETimer::PainterBuild)] * 1000.0 / Frames,
			Span.TimerSeconds[int32(ETimer::CompassUpdate)] * 1000.0 / Frames, Span.TimerSeconds[int32(ETimer::CompassPaint)] * 1000.0 / Frames,
			Span.TimerSeconds[int32(ETimer::TerrainAsk)] * 1000.0 / Frames,
			Span.Counters[int32(ECounter::Layouts)], Span.Counters[int32(ECounter::Lists)], Span.Counters[int32(ECounter::RowUpdates)],
			Span.Counters[int32(ECounter::BuilderCalls)], Span.Counters[int32(ECounter::TilesArrived)], Span.Counters[int32(ECounter::PainterBuilds)],
			Span.Counters[int32(ECounter::TerrainBuilds)]);
	}

	void EndCase(double Now)
	{
		FState& S = State();
		if (!S.bCase)
		{
			return;
		}
		S.bCase = false;
		const FSpan& Span = S.Case;
		TArray<float> Sorted = Span.Frame;
		Sorted.Sort();
		const float P95 = Sorted.Num() ? Sorted[FMath::Min(Sorted.Num() - 1, FMath::FloorToInt32(0.95f * Sorted.Num()))] : 0.f;
		const double Seconds = Now - Span.Start;
		const FVector2D At = PlayerMap();
		const double Moved = FVector2D::Distance(At, S.CaseFrom) / PersonalUIMap::UnitsPerMeter();
		const FString Row = FString::Printf(TEXT("%s,%.1f,%d,%.1f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f"), *S.CaseName, Seconds, Span.Frame.Num(),
			Seconds > 0.0 ? Span.Frame.Num() / Seconds : 0.0, Median(Span.Frame), P95, Worst(Span.Frame), Median(Span.Game), Worst(Span.Game), Median(Span.Render), Worst(Span.Render),
			Median(Span.Gpu), Worst(Span.Gpu))
			+ Columns(Span)
			+ FString::Printf(TEXT(",%.0f,%.0f,%d"), Moved, PersonalUIWorld::ZoomMeters(false), PersonalUIWorld::IsFollowing() ? 1 : 0);
		Append(TEXT("cases.csv"), TEXT("case,seconds,frames,fps,frame_median_ms,frame_p95_ms,frame_worst_ms,game_median_ms,game_worst_ms,render_median_ms,render_worst_ms,"
			"gpu_median_ms,gpu_worst_ms") + ColumnHead() + TEXT(",moved_m,zoom_m,following"), Row);
		UE_LOG(LogTemp, Log, TEXT("PersonalUIMapPerf: case %s ended: %.1f s, %d frames, frame median %.2f ms, worst %.2f ms, moved %.0f m"), *S.CaseName, Seconds, Span.Frame.Num(),
			Median(Span.Frame), Worst(Span.Frame), Moved);
	}

	bool Tick(float)
	{
		FState& S = State();
		if (!IsOn())
		{
			S.Ticker.Reset();
			return false;
		}
		const double Now = FPlatformTime::Seconds();
		// The engine's numbers are the last finished frame's.
		const float Frame = float(FApp::GetDeltaTime() * 1000.0);
		const float Game = FPlatformTime::ToMilliseconds(GGameThreadTime);
		const float Render = FPlatformTime::ToMilliseconds(GRenderThreadTime);
		const float Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		for (FSpan* Span : {&S.Second, &S.Case})
		{
			if (Span == &S.Case && !S.bCase)
			{
				continue;
			}
			Span->Frame.Add(Frame);
			Span->Game.Add(Game);
			Span->Render.Add(Render);
			Span->Gpu.Add(Gpu);
		}
		if (Now - S.Second.Start >= 1.0)
		{
			WriteSecond(Now);
			S.Second.Reset(Now);
		}
		return true;
	}

	void OnChanged(IConsoleVariable*)
	{
		FState& S = State();
		if (IsOn() && !S.Ticker.IsValid())
		{
			const double Now = FPlatformTime::Seconds();
			S.Began = Now;
			S.Second.Reset(Now);
			S.Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
			UE_LOG(LogTemp, Log, TEXT("PersonalUIMapPerf: on; files in %s"), *FPaths::ConvertRelativePathToFull(Folder()));
		}
		else if (!IsOn())
		{
			EndCase(FPlatformTime::Seconds());
			UE_LOG(LogTemp, Log, TEXT("PersonalUIMapPerf: off"));
		}
	}

	FAutoConsoleVariableRef Variable(TEXT("personal.UI.MapPerf"), GOn,
		TEXT("New interface, the map's cost: 1 turns the map's timers and counters on (one line a second to the log and to Saved/Personal/MapPerf/seconds.csv). 0: off."),
		FConsoleVariableDelegate::CreateStatic(&OnChanged));

	FAutoConsoleCommand CaseCommand(TEXT("personal.UI.MapPerf.Case"),
		TEXT("New interface, the map's cost (needs personal.UI.MapPerf 1): <name> starts a case; end closes it with one line in Saved/Personal/MapPerf/cases.csv."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (!IsOn() || Args.IsEmpty())
			{
				UE_LOG(LogTemp, Log, TEXT("PersonalUIMapPerf: no case (personal.UI.MapPerf is off, or no name)"));
				return;
			}
			FState& S = State();
			const double Now = FPlatformTime::Seconds();
			EndCase(Now);
			if (!Args[0].Equals(TEXT("end"), ESearchCase::IgnoreCase))
			{
				S.CaseName = Args[0];
				S.Case.Reset(Now);
				S.CaseFrom = PlayerMap();
				S.bCase = true;
				UE_LOG(LogTemp, Log, TEXT("PersonalUIMapPerf: case %s started"), *S.CaseName);
			}
		}));
}

void Add(ETimer Timer, double Seconds)
{
	FState& S = State();
	S.Second.TimerSeconds[int32(Timer)] += Seconds;
	S.Second.TimerMost[int32(Timer)] = FMath::Max(S.Second.TimerMost[int32(Timer)], Seconds);
	++S.Second.TimerCalls[int32(Timer)];
	if (S.bCase)
	{
		S.Case.TimerSeconds[int32(Timer)] += Seconds;
		S.Case.TimerMost[int32(Timer)] = FMath::Max(S.Case.TimerMost[int32(Timer)], Seconds);
		++S.Case.TimerCalls[int32(Timer)];
	}
}

void Count(ECounter Counter, int32 N)
{
	if (!IsOn())
	{
		return;
	}
	FState& S = State();
	S.Second.Counters[int32(Counter)] += N;
	if (S.bCase)
	{
		S.Case.Counters[int32(Counter)] += N;
	}
}
}
