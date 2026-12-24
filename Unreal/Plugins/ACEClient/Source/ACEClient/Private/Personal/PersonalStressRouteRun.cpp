#include "Personal/PersonalStressRoute.h"
#include "ACEClientSubsystem.h"
#include "ACEInputBindings.h"
#include "ACEPlayerController.h"
#include "ACEProfiling.h"
#include "ACESession.h"
#include "ACETerrainPresenterComponent.h"
#include "ACETypes.h"
#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Personal/PersonalLandTextures.h"
#include "Personal/PersonalTestRunSubsystem.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "UObject/UObjectIterator.h"

/**
 * personal.StressRoute.Run: the run itself. The character is moved by the client's own bound keys, pressed and let go from here, so
 * its steps, its collision, the packets to the server and all loading are those of play. One ticker while it runs, nothing otherwise.
 */
namespace PersonalStressRoute
{
namespace
{
	/** The character's run rate with a Run skill of exactly 800, the game's fastest: 18 m/s. */
	constexpr float RunRate = 4.5f;
	constexpr double RunSpeed = RunRate * 4.;
	/** Steps aside without getting on that fail the run. */
	constexpr int32 MostSidesteps = 6;
	/** Meters ahead on the route the character heads for. */
	constexpr double LookAhead = 9.;
	/** Seconds behind the timetable, and meters off the route, that fail the run. */
	constexpr double BehindSeconds = 8., AwayMeters = 30.;
	/** Seconds at the start before the run, for the far land and the first landblocks; seconds of a pen that count as its arrival. */
	constexpr double SettleSeconds = 25., ArrivalSeconds = 5.;
	constexpr double TeleportSeconds = 90.;

	TAutoConsoleVariable<int32> CVarTestHitch(TEXT("personal.StressRoute.TestHitch"), 0,
		TEXT("Measuring: at five crossings of the run the game thread sleeps this many milliseconds, to prove that a hitch is found. 0: never."));

	TAutoConsoleVariable<FString> CVarPictures(TEXT("personal.StressRoute.Pictures"), TEXT(""),
		TEXT("Measuring: landblocks of the route (B874,BA77): after the crossing into each, pictures 0.5, 1, 2 and 3 seconds on, at the same places in every run. pens: one at each pen, 2 seconds before leaving. Empty: none."));
	constexpr double PictureSeconds[] = {.5, 1., 2., 3.};

	struct FHeldKey
	{
		FKey Action;
		FKey Physical;
		bool bWanted = false;
	};

	struct FRun
	{
		enum class EStep : uint8 { Start, Settle, Route, PenTravel, Pen };

		TWeakObjectPtr<UWorld> World;
		FString Name, Folder;
		FRoute Route;
		EStep Step = EStep::Start;
		double StepAt = 0., Last = 0., LastFlush = 0.;
		int32 Pen = INDEX_NONE;

		double Along = 0., RouteSeconds = 0., StuckAt = 0., StuckAlong = 0., SidestepUntil = 0.;
		int32 Turning = 0, Sidesteps = 0, SidestepsHere = 0, Crossings = 0, HitchesLeft = 0, Jumps = 0;
		FVector2D LastPlace = FVector2D::ZeroVector;
		FIntPoint LastBlock = FIntPoint(-1, -1);
		FHeldKey Forward{EKeys::W}, Left{EKeys::A}, Right{EKeys::D}, SideLeft{EKeys::Q}, SideRight{EKeys::E}, Back{EKeys::S};

		TArray<FFrameTimes> Frames;
		TArray<FMark> Marks;
		TArray<FString> Legs;
		/** What the client's own timers say of the frames over 20 ms. */
		TMap<int32, FString> What;
		uint8 Leg = 0;
		bool bRecording = false;
		/** Pictures still to take after a crossing: their names and the way along the route to each. */
		TArray<TPair<FString, double>> Pictures;
		/** Every landblock that was placed at a crossing or an arrival, and those of them with ground without its texture. */
		TSet<uint32> Seen, Bare;
		/** Meters a second with the character's own size: a Lugian is 1.3 times as fast. */
		double Speed = RunSpeed;
		/** Vertical sync and the frame limits hide what a frame costs: off during the run, put back after. */
		TArray<TPair<IConsoleVariable*, FString>> Limits;
	};
	TUniquePtr<FRun> Run;

	AACEPlayerController* Player(const FRun& R)
	{
		return R.World.IsValid() ? Cast<AACEPlayerController>(R.World->GetFirstPlayerController()) : nullptr;
	}
	UACEClientSubsystem* ClientOf(const FRun& R)
	{
		return R.World.IsValid() && R.World->GetGameInstance() ? R.World->GetGameInstance()->GetSubsystem<UACEClientSubsystem>() : nullptr;
	}
	void Hold(AACEPlayerController& PC, FHeldKey& Key, bool bDown)
	{
		if (!Key.Physical.IsValid()) return;
		Key.bWanted = bDown;
		// The viewport lets go of every key when the window loses the focus, so what counts is the key's own state.
		if (PC.IsInputKeyDown(Key.Physical) != bDown) PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key.Physical, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	}
	void LetGo(FRun& R)
	{
		if (AACEPlayerController* PC = Player(R)) for (FHeldKey* Key : {&R.Forward, &R.Left, &R.Right, &R.SideLeft, &R.SideRight, &R.Back}) if (Key->bWanted) Hold(*PC, *Key, false);
	}
	void Mark(FRun& R, const FString& Id)
	{
		R.Marks.Add({R.Frames.Num(), Id});
		TRACE_BOOKMARK(TEXT("%s"), *Id);
	}
	void CheckGround(FRun& R)
	{
		for (const auto& Pair : PersonalLandTextures::Placed(*R.World))
		{
			R.Seen.Add(Pair.Key);
			if (Pair.Value > 0) R.Bare.Add(Pair.Key);
		}
	}
	uint8 LegOf(FRun& R, const FString& LegName) { return uint8(R.Legs.AddUnique(LegName)); }

	void Save(const FRun& R)
	{
		auto Block = [](uint16 Id) { return FString::Printf(TEXT("%04X"), Id); };
		auto Nearest = [&](int32 Frame)
		{
			const FMark* Found = NearestMark(R.Marks, Frame);
			return Found ? FString::Printf(TEXT("%s\t%d"), *Found->Id, Frame - Found->Frame) : FString(TEXT("\t0"));
		};
		FString Text = TEXT("frame\tleg\tkind\tms\tgame\trender\trhi\tgpu\teast\tnorth\tlandblock\n");
		Text.Reserve(R.Frames.Num() * 80);
		for (int32 I = 0; I < R.Frames.Num(); ++I)
		{
			const FFrameTimes& F = R.Frames[I];
			Text.Appendf(TEXT("%d\t%s\t%s\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.1f\t%.1f\t%s\n"), I, *R.Legs[F.Leg], F.Kind == EFrame::Loading ? TEXT("loading") : TEXT("play"),
				F.Ms, F.Game, F.Render, F.Rhi, F.Gpu, F.Place.X, F.Place.Y, *Block(F.Block));
		}
		FFileHelper::SaveStringToFile(Text, *(R.Folder / TEXT("frames.tsv")));
		Text = TEXT("frame\tmark\n");
		for (const FMark& M : R.Marks) Text.Appendf(TEXT("%d\t%s\n"), M.Frame, *M.Id);
		FFileHelper::SaveStringToFile(Text, *(R.Folder / TEXT("marks.tsv")));

		Text = TEXT("leg\tframes\tseconds\tmedian\tp99\tp999\tworst\tover20\tover50\tovertwice\tgame\trender\tgpu\tloading_frames\tloading_seconds\n");
		FString Worst = TEXT("leg\trank\tframe\tms\tgame\trender\tgpu\teast\tnorth\tlandblock\tmark\tframes_after\twhat\n");
		auto Add = [&](const FString& LegName, TFunctionRef<bool(const FFrameTimes&)> Take)
		{
			const FNumbers N = Measure(R.Frames, Take);
			Text.Appendf(TEXT("%s\t%d\t%.2f\t%.3f\t%.3f\t%.3f\t%.3f\t%d\t%d\t%d\t%.3f\t%.3f\t%.3f\t%d\t%.2f\n"), *LegName, N.Frames, N.Seconds, N.Median, N.P99, N.P999, N.Worst,
				N.Over20, N.Over50, N.OverTwice, N.MedianGame, N.MedianRender, N.MedianGpu, N.LoadingFrames, N.LoadingSeconds);
			for (int32 I = 0; I < N.WorstFrames.Num(); ++I)
			{
				const FFrameTimes& F = R.Frames[N.WorstFrames[I]];
				const FString* Costs = R.What.Find(N.WorstFrames[I]);
				Worst.Appendf(TEXT("%s\t%d\t%d\t%.2f\t%.2f\t%.2f\t%.2f\t%.1f\t%.1f\t%s\t%s\t%s\n"), *LegName, I + 1, N.WorstFrames[I], F.Ms, F.Game, F.Render, F.Gpu, F.Place.X, F.Place.Y,
					*Block(F.Block), *Nearest(N.WorstFrames[I]), Costs ? **Costs : TEXT(""));
			}
		};
		Add(TEXT("whole"), [](const FFrameTimes&) { return true; });
		TArray<bool> InRun;
		for (const FString& LegName : R.Legs) InRun.Add(!LegName.StartsWith(TEXT("pen-")));
		Add(TEXT("run"), [&](const FFrameTimes& F) { return InRun[F.Leg]; });
		Add(TEXT("pens"), [&](const FFrameTimes& F) { return !InRun[F.Leg]; });
		for (int32 L = 0; L < R.Legs.Num(); ++L) Add(R.Legs[L], [&](const FFrameTimes& F) { return F.Leg == L; });
		FFileHelper::SaveStringToFile(Text, *(R.Folder / TEXT("numbers.tsv")));
		FFileHelper::SaveStringToFile(Worst, *(R.Folder / TEXT("worst.tsv")));
	}

	void MoveLog(bool bOn);
	/** Ends the run. Without a reason it is complete; the script waits for either line. */
	bool End(const FString& Why = FString())
	{
		FRun& R = *Run;
		LetGo(R);
		MoveLog(false);
		for (const auto& Limit : R.Limits) Limit.Key->Set(*Limit.Value, ECVF_SetByConsole);
		if (!R.Frames.IsEmpty()) Save(R);
		if (R.World.IsValid())
		{
			CheckGround(R);
			UE_LOG(LogTemp, Display, TEXT("PersonalStressRoute: ground, %d landblocks seen, %d with a section without its texture; %s"), R.Seen.Num(), R.Bare.Num(), *PersonalLandTextures::Summary(*R.World));
		}
		if (Why.IsEmpty())
			UE_LOG(LogTemp, Display, TEXT("PersonalStressRoute: complete, route %s: %d of %d points, %d crossings, %d pens, %d frames, %d sidesteps, %d jumps, %.1f s on the route"),
				*R.Name, R.Route.Points.Num(), R.Route.Points.Num(), R.Crossings, R.Route.Pens.Num(), R.Frames.Num(), R.Sidesteps, R.Jumps, R.RouteSeconds)
		else
			UE_LOG(LogTemp, Error, TEXT("PersonalStressRoute: FAILED, route %s: %s; at %.1f of %.1f m, %.1f east %.1f north, landblock %02X%02X, %d crossings"),
				*R.Name, *Why, R.Along, R.Route.Length(), R.LastPlace.X, R.LastPlace.Y, FMath::Max(R.LastBlock.X, 0), FMath::Max(R.LastBlock.Y, 0), R.Crossings);
		Run.Reset();
		return false;
	}
	void Say(const FRun& R, const FString& Line)
	{
		if (const UACEClientSubsystem* Client = ClientOf(R)) if (const auto Session = Client->GetSession()) Session->SendTalk(Line);
	}
	void Enter(FRun& R, FRun::EStep Step, double Now)
	{
		R.Step = Step;
		R.StepAt = Now;
	}
	void TravelToPen(FRun& R, double Now)
	{
		const FPen& Pen = R.Route.Pens[R.Pen];
		R.Leg = LegOf(R, Pen.Name + TEXT("-arrival"));
		Mark(R, Pen.Name + TEXT(" teleport"));
		Say(R, FString::Printf(TEXT("@teleloc 0x%08X %.2f %.2f %.3f 1 0 0 0"), Pen.Cell, Pen.Place.X, Pen.Place.Y, Pen.Place.Z));
		Enter(R, FRun::EStep::PenTravel, Now);
	}

	/** The client's own lines about what stops the character, into the log while it is held up. */
	void MoveLog(bool bOn)
	{
		if (IConsoleVariable* Debug = IConsoleManager::Get().FindConsoleVariable(TEXT("ace.Movement.Debug"))) Debug->Set(bOn ? 2 : 0, ECVF_SetByConsole);
	}

	/** Takes a picture and says how much of the client's own land was there. False: another one is still being saved. */
	bool TakePicture(const FRun& R, const FString& Name, const FIntPoint& Block)
	{
		auto* Shots = R.World->GetGameInstance()->GetSubsystem<UPersonalTestRunSubsystem>();
		if (!Shots || !Shots->RequestScreenshot(Name)) return false;
		int32 Missing = 0, Nearest = 0;
		for (TObjectIterator<UACETerrainPresenterComponent> It; It; ++It)
		{
			if (It->GetWorld() != R.World.Get()) continue;
			for (int32 X = -It->LoadRadius; X <= It->LoadRadius; ++X)
				for (int32 Y = -It->LoadRadius; Y <= It->LoadRadius; ++Y)
					if (!It->IsLandblockSpawned(uint32(Block.X + X) << 24 | uint32(Block.Y + Y) << 16))
					{
						const int32 Away = FMath::Max(FMath::Abs(X), FMath::Abs(Y));
						Nearest = Missing++ ? FMath::Min(Nearest, Away) : Away;
					}
		}
		UE_LOG(LogTemp, Display, TEXT("PersonalStressRoute: picture %s, %d landblocks not placed yet, the nearest %d away"), *Name, Missing, Nearest);
		return true;
	}

	void Steer(FRun& R, AACEPlayerController& PC, const FACEPosition& Position, const FVector2D& Place, double Now, double Seconds)
	{
		double Away = 0.;
		R.Along = R.Route.Nearest(Place, R.Along, 40., Away);
		const double Error = FRotator::NormalizeAxis(Heading(R.Route.PlaceAt(R.Along + LookAhead) - Place) - Position.GetAceHeadingDegrees());
		// CMotionInterp's turn with the run key: 1.5 x 1.5 radians a second.
		R.Turning = Turn(R.Turning, Error, FMath::RadiansToDegrees(2.25) * FMath::Min(Seconds, .05));
		Hold(PC, R.Right, R.Turning > 0);
		Hold(PC, R.Left, R.Turning < 0);
		// Held up by something the route does not know (creatures): back and to one side, further each time and to the other side, then on.
		if (R.Along > R.StuckAlong + 2.)
		{
			R.StuckAlong = R.Along;
			R.StuckAt = Now;
			if (R.SidestepsHere > 0) MoveLog(false);
			R.SidestepsHere = 0;
		}
		if (Now - R.StuckAt > .7 && Now > R.SidestepUntil)
		{
			++R.Sidesteps;
			++R.SidestepsHere;
			MoveLog(true);
			R.SidestepUntil = Now + .2 + .15 * R.SidestepsHere;
			R.StuckAt = R.SidestepUntil;
			UE_LOG(LogTemp, Display, TEXT("PersonalStressRoute: held up at %.1f m, %.1f east %.1f north, back and aside"), R.Along, Place.X, Place.Y);
		}
		const bool bSide = Now < R.SidestepUntil;
		Hold(PC, R.Back, bSide);
		Hold(PC, R.Forward, !bSide && FMath::Abs(Error) < 75.);
		Hold(PC, R.SideRight, bSide && R.Sidesteps % 2 == 1);
		Hold(PC, R.SideLeft, bSide && R.Sidesteps % 2 == 0);
		R.LastPlace = Place;
	}

	bool Tick(float)
	{
		FRun& R = *Run;
		const double Now = FPlatformTime::Seconds(), Seconds = Now - R.Last;
		R.Last = Now;
		AACEPlayerController* PC = Player(R);
		UACEClientSubsystem* Client = ClientOf(R);
		if (!PC || !Client || Client->GetSessionState() != EACESessionState::InWorld) return End(TEXT("the character left the world"));
		const bool bLoading = Client->IsInPortalSpace();
		FACEPosition Position;
		const bool bPosition = PC->TryGetLocallyPredictedPosition(Position);
		if (!bPosition) Position = Client->GetPlayerPosition();
		const uint32 Cell = uint32(Position.CellId);
		const FVector2D Place((Cell >> 24) * BlockMeters + Position.Location.X, ((Cell >> 16) & 0xFF) * BlockMeters + Position.Location.Y);
		const FIntPoint Block(Cell >> 24, (Cell >> 16) & 0xFF);

		// The ticker runs after the world: from the last tick to this one is the frame that ends now, with what it loaded.
		if (R.bRecording)
		{
			FFrameTimes Frame;
			Frame.Ms = float(Seconds * 1000.);
			Frame.Game = FPlatformTime::ToMilliseconds(GGameThreadTime);
			Frame.Render = FPlatformTime::ToMilliseconds(GRenderThreadTime);
			Frame.Rhi = FPlatformTime::ToMilliseconds(GRHIThreadTime);
			Frame.Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
			Frame.Place = FVector2f(Place);
			Frame.Block = uint16(Cell >> 16);
			Frame.Kind = bLoading ? EFrame::Loading : EFrame::Play;
			Frame.Leg = R.Leg;
			if (Frame.Ms > 20.f && !bLoading) R.What.Add(R.Frames.Num(), ACEProfiling::DescribeLastFrame());
			R.Frames.Add(Frame);
		}

		switch (R.Step)
		{
		case FRun::EStep::Start:
			if (!bLoading && Now - R.StepAt > 2. && FVector2D::Distance(Place, R.Route.Points[0].Place) < 5.) Enter(R, FRun::EStep::Settle, Now);
			else if (Now - R.StepAt > TeleportSeconds) return End(TEXT("the character did not get to the start"));
			break;

		case FRun::EStep::Settle:
			if (Now - R.StepAt < SettleSeconds) break;
			if (!FMath::IsNearlyEqual(Client->GetRunRate(), RunRate, .001f)) return End(FString::Printf(TEXT("the run rate is %.3f, not %.3f: a Run skill of exactly 800, no burden and some stamina are needed"), Client->GetRunRate(), RunRate));
			if (const FACEWorldObject* Self = Client->FindWorldObject(Client->GetPlayerGuid()); Self && Self->Scale > 0.f) R.Speed = RunSpeed * Self->Scale;
			R.bRecording = true;
			R.LastBlock = Block;
			R.StuckAt = Now;
			R.LastPlace = Place;
			R.Leg = LegOf(R, R.Route.StretchAt(0.));
			Mark(R, FString::Printf(TEXT("start %02X%02X"), Block.X, Block.Y));
			Enter(R, FRun::EStep::Route, Now);
			UE_LOG(LogTemp, Display, TEXT("PersonalStressRoute: running, route %s, %.0f m at %.1f m/s"), *R.Name, R.Route.Length(), R.Speed);
			break;

		case FRun::EStep::Route:
		{
			if (bLoading) return End(TEXT("a loading screen on the route"));
			R.RouteSeconds += Seconds;
			if (FVector2D::Distance(Place, R.LastPlace) > FMath::Max(12., R.Speed * Seconds * 2.)) ++R.Jumps;
			Steer(R, *PC, Position, Place, Now, Seconds);
			R.Leg = LegOf(R, R.Route.StretchAt(R.Along));
			if (Block != R.LastBlock)
			{
				++R.Crossings;
				Mark(R, FString::Printf(TEXT("crossing %d %02X%02X>%02X%02X"), R.Crossings, R.LastBlock.X, R.LastBlock.Y, Block.X, Block.Y));
				R.LastBlock = Block;
				CheckGround(R);
				TArray<FString> Wanted;
				CVarPictures.GetValueOnGameThread().ParseIntoArray(Wanted, TEXT(","));
				const FString Here = FString::Printf(TEXT("%02X%02X"), Block.X, Block.Y);
				if (Wanted.Contains(Here))
					for (const double After : PictureSeconds) R.Pictures.Emplace(FString::Printf(TEXT("%s_%.1f"), *Here, After), R.Along + After * R.Speed);
				const int32 Hitch = CVarTestHitch.GetValueOnGameThread(), Every = FMath::Max(R.Route.Crossings() / 6, 1);
				if (Hitch > 0 && R.Crossings % Every == 0 && R.HitchesLeft > 0)
				{
					--R.HitchesLeft;
					UE_LOG(LogTemp, Display, TEXT("PersonalStressRoute: test hitch of %d ms at crossing %d"), Hitch, R.Crossings);
					FPlatformProcess::SleepNoStats(Hitch / 1000.f);
				}
			}
			if (const int32 Due = R.Pictures.IndexOfByPredicate([&](const TPair<FString, double>& Picture) { return R.Along >= Picture.Value; }); Due != INDEX_NONE)
				if (TakePicture(R, R.Pictures[Due].Key, Block)) R.Pictures.RemoveAt(Due);
			const double Away = FVector2D::Distance(Place, R.Route.PlaceAt(R.Along));
			if (Away > AwayMeters) return End(FString::Printf(TEXT("%.0f m off the route"), Away));
			if (R.SidestepsHere > MostSidesteps) return End(TEXT("held up, no way past"));
			if (R.RouteSeconds - R.Along / R.Speed > BehindSeconds) return End(FString::Printf(TEXT("%.1f s behind the timetable"), R.RouteSeconds - R.Along / R.Speed));
			if (R.Route.Length() - R.Along > 4.) break;
			LetGo(R);
			Mark(R, TEXT("end of the run"));
			R.Pen = 0;
			if (R.Route.Pens.IsEmpty()) return End();
			TravelToPen(R, Now);
			break;
		}

		case FRun::EStep::PenTravel:
		{
			const FPen& Pen = R.Route.Pens[R.Pen];
			const FVector2D Stand(((Pen.Cell >> 24) & 0xFF) * BlockMeters + Pen.Place.X, ((Pen.Cell >> 16) & 0xFF) * BlockMeters + Pen.Place.Y);
			if (!bLoading && Now - R.StepAt > 1. && FVector2D::Distance(Place, Stand) < 5.)
			{
				Mark(R, Pen.Name + TEXT(" arrival"));
				CheckGround(R);
				if (CVarPictures.GetValueOnGameThread().Contains(TEXT("pens"))) R.Pictures.Emplace(FString::Printf(TEXT("%02X%02X_%d.9"), Block.X, Block.Y, R.Pen + 1), Pen.Seconds - 2.);
				Enter(R, FRun::EStep::Pen, Now);
			}
			else if (Now - R.StepAt > TeleportSeconds) return End(FString::Printf(TEXT("the character did not get to %s"), *Pen.Name));
			break;
		}

		case FRun::EStep::Pen:
		{
			const FPen& Pen = R.Route.Pens[R.Pen];
			if (Now - R.StepAt > ArrivalSeconds) R.Leg = LegOf(R, Pen.Name);
			if (!R.Pictures.IsEmpty() && Now - R.StepAt > R.Pictures[0].Value && TakePicture(R, R.Pictures[0].Key, Block)) R.Pictures.RemoveAt(0);
			if (Now - R.StepAt < Pen.Seconds) break;
			if (++R.Pen >= R.Route.Pens.Num()) return End();
			TravelToPen(R, Now);
			break;
		}
		}
		return true;
	}

	void Start(const TArray<FString>& Args, UWorld* World)
	{
		auto Fail = [](const FString& Why) { UE_LOG(LogTemp, Error, TEXT("PersonalStressRoute: FAILED, not started: %s"), *Why); };
		if (Args.Num() != 1) return Fail(TEXT("personal.StressRoute.Run <route>"));
		if (Run) return Fail(TEXT("a run is on already"));
		if (!UPersonalTestRunSubsystem::IsAvailable()) return Fail(TEXT("only in the packaged client or with -game"));
		auto R = MakeUnique<FRun>();
		R->World = World;
		R->Name = FPaths::GetBaseFilename(Args[0]);
		R->Folder = FPaths::ProjectSavedDir() / TEXT("Personal/StressRoute") / (R->Name + TEXT("_run"));
		const FString File = FPaths::ProjectSavedDir() / TEXT("Personal/StressRoute") / (R->Name + TEXT(".tsv"));
		FString Text, Error;
		if (!FFileHelper::LoadFileToString(Text, *File)) return Fail(TEXT("no route file ") + File);
		if (!Read(Text, R->Route, Error)) return Fail(Error);
		AACEPlayerController* PC = Player(*R);
		const UACEClientSubsystem* Client = ClientOf(*R);
		if (!PC || !Client || Client->GetSessionState() != EACESessionState::InWorld) return Fail(TEXT("no character in the world"));
		for (FHeldKey* Key : {&R->Forward, &R->Left, &R->Right, &R->SideLeft, &R->SideRight, &R->Back})
		{
			Key->Physical = ACEInputBindings::LiveKeyboardKey(Key->Action);
			if (!Key->Physical.IsValid()) return Fail(FString::Printf(TEXT("no key for %s"), *Key->Action.ToString()));
		}
		IFileManager::Get().DeleteDirectory(*R->Folder, false, true);
		for (const TCHAR* Limit : {TEXT("r.VSync"), TEXT("t.MaxFPS")})
			if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Limit))
			{
				R->Limits.Add({Variable, Variable->GetString()});
				Variable->Set(TEXT("0"), ECVF_SetByConsole);
			}
		R->Frames.Reserve(200000);
		R->HitchesLeft = 5;
		R->Last = R->StepAt = FPlatformTime::Seconds();
		const FVector2D From = R->Route.Points[0].Place;
		Say(*R, Teleloc(From, R->Route.Points[0].Height + .1, Heading(R->Route.PlaceAt(LookAhead) - From)));
		UE_LOG(LogTemp, Display, TEXT("PersonalStressRoute: to the start of %s, %d points, %.0f m, %d crossings, %d pens"), *R->Name, R->Route.Points.Num(), R->Route.Length(), R->Route.Crossings(), R->Route.Pens.Num());
		Run = MoveTemp(R);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
	}

	FAutoConsoleCommandWithWorldAndArgs CommandRun(TEXT("personal.StressRoute.Run"),
		TEXT("Measuring: moves the character along Saved/Personal/StressRoute/<route>.tsv at 18 m/s, then to its pens, and writes every frame's times to <route>_run beside it. For an admin character with a Run skill of 800."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Start));
}
}
