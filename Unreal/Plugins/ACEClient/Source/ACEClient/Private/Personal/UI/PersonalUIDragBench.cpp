#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"

/**
 * New interface, stage D5 1b (point 9): frame times while a piece is dragged, measured in the running client. Each frame of the
 * drag moves the piece once (or more) on a circle and comes back; the frame times of as many idle frames before it are the base.
 * - bar: the target bar as it is dragged now (drawn there; its place written once at the end).
 * - barold: the target bar as D5 dragged it (the place and the windows' file written at every mouse move).
 * - menu: the Backpack's main menu window, by its title (the desk's drag; written once at the end).
 * - pack <n>: the nth pack's window of the column, by its head row.
 * One log line with the mean, the 95th percentile and the worst frame, idle and dragging, and the time spent in the moves.
 */
namespace PersonalUIDragBench
{
namespace
{
	struct FBench
	{
		FString What;
		FString WindowId;
		int32 Frames = 120;
		int32 Moves = 1;
		int32 Frame = 0;
		bool bDragging = false;
		FIntPoint Start = FIntPoint::ZeroValue;
		TArray<double> Idle;
		TArray<double> Drag;
		double MoveSeconds = 0.0;
		FTSTicker::FDelegateHandle Handle;
	};

	TSharedPtr<FBench>& Current()
	{
		static TSharedPtr<FBench> Bench;
		return Bench;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: drag bench %s"), *Text);
	}

	FString Stats(TArray<double> Times)
	{
		if (Times.Num() == 0)
		{
			return TEXT("none");
		}
		Times.Sort();
		double Sum = 0.0;
		for (const double T : Times)
		{
			Sum += T;
		}
		const double Mean = Sum / Times.Num();
		const double P95 = Times[FMath::Min(Times.Num() - 1, FMath::FloorToInt(0.95 * Times.Num()))];
		return FString::Printf(TEXT("mean %.2f ms (%.0f fps), 95%% %.2f ms, worst %.2f ms"), Mean * 1000.0, Mean > 0.0 ? 1.0 / Mean : 0.0, P95 * 1000.0, Times.Last() * 1000.0);
	}

	/** A point on a circle of 80 px, frame by frame, back at the start at the end. */
	FIntPoint Offset(int32 Step, int32 Steps)
	{
		const double A = 2.0 * PI * double(Step) / double(FMath::Max(1, Steps));
		return FIntPoint(FMath::RoundToInt(80.0 * (FMath::Cos(A) - 1.0)), FMath::RoundToInt(80.0 * FMath::Sin(A)));
	}

	void MoveOnce(FBench& B, int32 Step, int32 Steps)
	{
		const FIntPoint O = Offset(Step, Steps);
		const double T0 = FPlatformTime::Seconds();
		if (B.What == TEXT("bar"))
		{
			PersonalUITargetBar::MoveTo(B.Start + O, false);
		}
		else if (B.What == TEXT("barold"))
		{
			PersonalUITargetBar::MoveTo(B.Start + O, true);
		}
		else
		{
			PersonalUIWindows::Desk().DragTo(O, false);
		}
		B.MoveSeconds += FPlatformTime::Seconds() - T0;
	}

	bool Begin(FBench& B)
	{
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		if (B.What == TEXT("bar") || B.What == TEXT("barold"))
		{
			B.Start = PersonalUITargetBar::RectPx(PersonalUITargetBar::EForm::Bar).Min;
			return true;
		}
		if (B.WindowId.IsEmpty() || !Desk.IsOpen(B.WindowId))
		{
			return false;
		}
		// As the mouse with Quick-show held: the window's title (or a pack window's head row) taken.
		Desk.Options.bQuickShow = true;
		return Desk.BeginDrag(B.WindowId, EPersonalUIZone::Move);
	}

	void End(FBench& B)
	{
		if (B.What == TEXT("bar") || B.What == TEXT("barold"))
		{
			PersonalUITargetBar::MoveTo(B.Start, false);
			PersonalUITargetBar::EndMove();
			return;
		}
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		Desk.DragTo(FIntPoint::ZeroValue, false);
		Desk.EndDrag();
		Desk.Options.bQuickShow = false;
	}

	bool Tick(float DeltaTime)
	{
		const TSharedPtr<FBench> B = Current();
		if (!B)
		{
			return false;
		}
		const double Dt = FApp::GetDeltaTime();
		if (!B->bDragging)
		{
			if (B->Frame > 0)
			{
				B->Idle.Add(Dt);
			}
			if (++B->Frame > B->Frames)
			{
				if (!Begin(*B))
				{
					Log(FString::Printf(TEXT("%s: nothing to drag"), *B->What));
					Current().Reset();
					return false;
				}
				B->bDragging = true;
				B->Frame = 0;
			}
			return true;
		}
		if (B->Frame > 0)
		{
			B->Drag.Add(Dt);
		}
		if (B->Frame < B->Frames)
		{
			for (int32 M = 0; M < B->Moves; ++M)
			{
				MoveOnce(*B, B->Frame * B->Moves + M + 1, B->Frames * B->Moves);
			}
			++B->Frame;
			return true;
		}
		End(*B);
		const int32 Calls = B->Frames * B->Moves;
		Log(FString::Printf(TEXT("%s: %d frames, %d move(s) a frame; idle: %s; dragging: %s; in the moves: %.3f ms a frame"), *B->What, B->Frames, B->Moves,
			*Stats(B->Idle), *Stats(B->Drag), Calls > 0 ? B->MoveSeconds * 1000.0 / B->Frames : 0.0));
		Current().Reset();
		return false;
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.DragBench"),
		TEXT("New interface, stage D5 1b: frame times while a piece is dragged. bar | barold (as D5 dragged it: saved at every move) | menu (the Backpack window) | ")
		TEXT("pack <n> (the nth pack's window), then [frames] [moves a frame]. The idle frames before it are the base. One log line."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			if (Current())
			{
				Log(TEXT("one is running"));
				return;
			}
			const TSharedPtr<FBench> B = MakeShared<FBench>();
			B->What = Args.Num() ? Args[0].ToLower() : FString(TEXT("bar"));
			int32 At = 1;
			if (B->What == TEXT("menu"))
			{
				B->WindowId = PersonalUIMenu::FindShowing(PersonalUIMenu::FindSection(TEXT("Backpack")), INDEX_NONE);
			}
			else if (B->What == TEXT("pack") && Args.IsValidIndex(1))
			{
				const int32 N = FCString::Atoi(*Args[1]) - 1;
				const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
				B->WindowId = Snap.Packs.IsValidIndex(N) ? PersonalUIPackWindows::IdFor(Snap.Packs[N].Guid) : FString();
				At = 2;
			}
			B->Frames = Args.IsValidIndex(At) ? FMath::Clamp(FCString::Atoi(*Args[At]), 10, 2000) : 240;
			B->Moves = Args.IsValidIndex(At + 1) ? FMath::Clamp(FCString::Atoi(*Args[At + 1]), 1, 20) : 1;
			Current() = B;
			B->Handle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
			Log(FString::Printf(TEXT("%s started (%s)"), *B->What, B->WindowId.IsEmpty() ? TEXT("no window") : *B->WindowId));
		}));
}
}
