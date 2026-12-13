#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Input/Events.h"

/**
 * Frame cost of the Backpack and Config pages (2026-12-03): a pointer moving over a window for frame time measurements, with no real
 * pointer (a measured run on a PC whose desktop the run script cannot reach). personal.UI.PointerSweep <seconds> <x1> <y1> <x2> <y2>
 * [rows] [speed] gives Slate one mouse move a frame, as Windows gives a moving mouse, along a raster of rows over the rect (desktop
 * pixels): along each row, down to the next, to the last row and back the same way, at speed px per second (800, 6 rows unless given).
 * The place is worked out from the clock, so the path and the speed are the same in every run. personal.UI.PointerSweep stop ends it;
 * at its end one move goes back to the real pointer's place. Nothing else reads it.
 */
namespace PersonalUIPointerSweepData
{
	struct FSweep
	{
		TArray<FVector2D> Points;
		double Length = 0.0;
		double Speed = 800.0;
		double Start = 0.0;
		double Seconds = 0.0;
		int32 Moves = 0;
		FVector2D Last = FVector2D::ZeroVector;
		FTSTicker::FDelegateHandle Ticker;
	};

	FSweep& Sweep()
	{
		static FSweep S;
		return S;
	}

	FVector2D PointAt(const FSweep& S, double Distance)
	{
		const double Total = S.Length;
		if (Total <= 0.0 || S.Points.Num() < 2)
		{
			return S.Points.Num() ? S.Points[0] : FVector2D::ZeroVector;
		}
		// Forward, then back the same way.
		double D = FMath::Fmod(Distance, 2.0 * Total);
		if (D > Total)
		{
			D = 2.0 * Total - D;
		}
		for (int32 I = 1; I < S.Points.Num(); ++I)
		{
			const double Segment = FVector2D::Distance(S.Points[I - 1], S.Points[I]);
			if (D <= Segment || I == S.Points.Num() - 1)
			{
				return FMath::Lerp(S.Points[I - 1], S.Points[I], Segment > 0.0 ? FMath::Min(1.0, D / Segment) : 0.0);
			}
			D -= Segment;
		}
		return S.Points.Last();
	}

	void Stop(const TCHAR* Why)
	{
		FSweep& S = Sweep();
		if (S.Ticker.IsValid())
		{
			FTSTicker::RemoveTicker(S.Ticker);
			S.Ticker.Reset();
			// The pointer back where the real one is, so nothing stays hovered at the path's last point.
			if (FSlateApplication::IsInitialized())
			{
				FSlateApplication& Slate = FSlateApplication::Get();
				Slate.ProcessMouseMoveEvent(FPointerEvent(FSlateApplicationBase::CursorUserIndex, FSlateApplicationBase::CursorPointerIndex, Slate.GetCursorPos(), S.Last,
					Slate.GetPressedMouseButtons(), EKeys::Invalid, 0.f, Slate.GetModifierKeys()));
			}
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: pointer sweep ended (%s): %d moves in %.1f s"), Why, S.Moves, FPlatformTime::Seconds() - S.Start);
		}
	}

	bool Tick(float)
	{
		FSweep& S = Sweep();
		const double Elapsed = FPlatformTime::Seconds() - S.Start;
		if (Elapsed >= S.Seconds || !FSlateApplication::IsInitialized())
		{
			Stop(TEXT("time"));
			return false;
		}
		FSlateApplication& Slate = FSlateApplication::Get();
		const FVector2D At = PointAt(S, Elapsed * S.Speed);
		const FPointerEvent Move(FSlateApplicationBase::CursorUserIndex, FSlateApplicationBase::CursorPointerIndex, At, S.Last,
			Slate.GetPressedMouseButtons(), EKeys::Invalid, 0.f, Slate.GetModifierKeys());
		Slate.ProcessMouseMoveEvent(Move);
		S.Last = At;
		++S.Moves;
		return true;
	}

	FAutoConsoleCommand PointerSweepCommand(TEXT("personal.UI.PointerSweep"),
		TEXT("personal.UI.PointerSweep <seconds> <x1> <y1> <x2> <y2> [rows] [speed]: one mouse move a frame along a raster over the rect (desktop px); stop ends it."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (Args.Num() == 1 && Args[0].Equals(TEXT("stop"), ESearchCase::IgnoreCase))
			{
				Stop(TEXT("stop"));
				return;
			}
			if (Args.Num() < 5)
			{
				UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.PointerSweep <seconds> <x1> <y1> <x2> <y2> [rows] [speed]"));
				return;
			}
			Stop(TEXT("a new sweep"));
			FSweep& S = Sweep();
			S.Seconds = FCString::Atod(*Args[0]);
			const double X1 = FCString::Atod(*Args[1]), Y1 = FCString::Atod(*Args[2]), X2 = FCString::Atod(*Args[3]), Y2 = FCString::Atod(*Args[4]);
			const int32 Rows = Args.Num() > 5 ? FMath::Max(1, FCString::Atoi(*Args[5])) : 6;
			S.Speed = Args.Num() > 6 ? FMath::Max(1.0, FCString::Atod(*Args[6])) : 800.0;
			S.Points.Reset();
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				const double Y = Rows > 1 ? Y1 + (Y2 - Y1) * Row / (Rows - 1) : Y1;
				S.Points.Add(FVector2D(Row % 2 ? X2 : X1, Y));
				S.Points.Add(FVector2D(Row % 2 ? X1 : X2, Y));
			}
			S.Length = 0.0;
			for (int32 I = 1; I < S.Points.Num(); ++I)
			{
				S.Length += FVector2D::Distance(S.Points[I - 1], S.Points[I]);
			}
			S.Start = FPlatformTime::Seconds();
			S.Moves = 0;
			S.Last = S.Points[0];
			S.Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: pointer sweep %.1f s over %.0f,%.0f to %.0f,%.0f, %d rows, %.0f px/s, path %.0f px"),
				S.Seconds, X1, Y1, X2, Y2, Rows, S.Speed, S.Length);
		}));
}
