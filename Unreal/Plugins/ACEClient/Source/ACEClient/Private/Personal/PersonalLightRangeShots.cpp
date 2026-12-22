#include "Containers/Ticker.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Personal/PersonalFarLightsSubsystem.h"
#include "Personal/PersonalLightRangeRow.h"
#include "Personal/PersonalTestRun.h"
#include "Personal/PersonalTestRunSubsystem.h"

// The light range's pictures in the client (plan 69), a development command: at one spot the client's own lights alone, the far lights alone,
// neither, both as the game shows them, and the far lights off, one after the other, each once the view has settled.
namespace PersonalLightRangeShots
{
namespace
{
	struct FShot { const TCHAR* Name; int32 Only; int32 Draw; };
	constexpr FShot All[] = {{TEXT("bare"), 3, 1}, {TEXT("client"), 1, 1}, {TEXT("client_2"), 1, 1}, {TEXT("client_3"), 1, 1}, {TEXT("client_4"), 1, 1}, {TEXT("far"), 2, 1}, {TEXT("auto"), 0, 1}, {TEXT("off"), 0, 0}};
	/** Seconds after a change: the shares change over in half a second, and the anti-aliasing gathers. */
	constexpr double Settle = 1.;
	struct FRun
	{
		TWeakObjectPtr<UWorld> World;
		FString Name;
		int32 At = -1;
		double Next = 0.;
		FString Waiting;
	};
	TSharedPtr<FRun> Run;

	void Set(const TCHAR* Name, int32 Value)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name)) Variable->Set(Value, ECVF_SetByConsole);
	}

	bool Step(float)
	{
		UWorld* World = Run ? Run->World.Get() : nullptr;
		UPersonalTestRunSubsystem* Shots = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPersonalTestRunSubsystem>() : nullptr;
		const double Now = FPlatformTime::Seconds();
		auto End = [&](const TCHAR* How)
		{
			Set(TEXT("personal.FarLights.Only"), 0);
			Set(TEXT("personal.FarLights.Draw"), 1);
			UE_LOG(LogTemp, Display, TEXT("LIGHTRANGESHOTS %s %s"), Run ? *Run->Name : TEXT(""), How);
			Run.Reset();
			return false;
		};
		if (!Shots) return End(TEXT("stopped: no world"));
		if (Now < Run->Next) return true;
		if (!Run->Waiting.IsEmpty())
		{
			// The file is written in a later frame.
			if (IFileManager::Get().FileSize(*Run->Waiting) <= 0) return Now < Run->Next + 10. ? true : End(TEXT("stopped: a picture was not saved"));
			Run->Waiting.Reset();
		}
		else if (Run->At >= 0)
		{
			const FString Name = Run->Name + TEXT("_") + All[Run->At].Name;
			if (!Shots->RequestScreenshot(Name)) { Run->Next = Now + .25; return true; }
			if (All[Run->At].Only == 0 && All[Run->At].Draw)
				if (const auto* Lights = World->GetSubsystem<UPersonalFarLightsSubsystem>()) Lights->LogHandoff(200.f);
			Run->Waiting = PersonalTestRun::ScreenshotPath(Name);
			Run->Next = Now + .1;
			return true;
		}
		if (++Run->At >= UE_ARRAY_COUNT(All)) return End(TEXT("done"));
		Set(TEXT("personal.FarLights.Only"), All[Run->At].Only);
		Set(TEXT("personal.FarLights.Draw"), All[Run->At].Draw);
		// The same view again, for a flame's mean: no need to settle.
		const bool bSame = Run->At > 0 && All[Run->At - 1].Only == All[Run->At].Only && All[Run->At - 1].Draw == All[Run->At].Draw;
		Run->Next = Now + (bSame ? .15 : Settle);
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs Shots(TEXT("personal.LightRange.Shots"),
		TEXT("Development only: personal.LightRange.Shots <name>: the pictures from here, <name>_bare (no lights), _client and _client_2 to _4 (the client's alone, a flame moves), _far (the far lights alone), _auto (as shown) and _off (Far Lights off)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Run || Args.Num() != 1 || !World)
			{
				UE_LOG(LogTemp, Warning, TEXT("LIGHTRANGESHOTS %s"), Run ? TEXT("is still taking pictures") : TEXT("needs a name"));
				return;
			}
			Run = MakeShared<FRun>();
			Run->World = World;
			Run->Name = Args[0];
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Step));
		}));

	/** The whole row, each group from its cut (personal.LightRange.Cuts): goes there, and of the group shows every nth light at once. */
	struct FCuts
	{
		struct FView { int32 Group = 0, Part = 0; TSet<int32> Numbers; };
		TWeakObjectPtr<UWorld> World;
		TArray<UPersonalFarLightsSubsystem::FRowGroup> Groups;
		TArray<FView> Views;
		int32 View = -1, Mode = 0, Shot = 0, At = -1;
		double Next = 0., Cut = 0.;
		FString Waiting;
	};
	TSharedPtr<FCuts> Cuts;
	struct FMode { const TCHAR* Name; int32 Only, Shots; };
	constexpr FMode Modes[] = {{TEXT("client"), 1, 4}, {TEXT("far"), 2, 1}, {TEXT("bare"), 3, 1}};
	/** Seconds until flames have grown (some take 15 s), until a new place is there, and between two pictures of a moving flame. */
	constexpr double Grow = 16., Arrive = 4., Between = .3;

	void Say(UWorld* World, const FString& Text) { GEngine->Exec(World, *(TEXT("personal.UI.Buffs chat ") + Text)); }

	bool StepCuts(float)
	{
		UWorld* World = Cuts ? Cuts->World.Get() : nullptr;
		auto* Take = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPersonalTestRunSubsystem>() : nullptr;
		auto* Lights = World ? World->GetSubsystem<UPersonalFarLightsSubsystem>() : nullptr;
		const double Now = FPlatformTime::Seconds();
		auto End = [&](const TCHAR* How)
		{
			Set(TEXT("personal.FarLights.Only"), 0);
			UE_LOG(LogTemp, Display, TEXT("LIGHTRANGECUTS %s"), How);
			Cuts.Reset();
			return false;
		};
		if (!Take || !Lights) return End(TEXT("stopped: no world"));
		// A switch with the camera still would leave the old picture in the anti-aliasing for seconds: the view starts anew.
		if (Cuts->Cut > 0. && Now >= Cuts->Cut)
		{
			Cuts->Cut = 0.;
			if (const APlayerController* Player = World->GetFirstPlayerController(); Player && Player->PlayerCameraManager) Player->PlayerCameraManager->SetGameCameraCutThisFrame();
		}
		if (Now < Cuts->Next) return true;
		if (!Cuts->Waiting.IsEmpty())
		{
			if (IFileManager::Get().FileSize(*Cuts->Waiting) <= 0) return Now < Cuts->Next + 10. ? true : End(TEXT("stopped: a picture was not saved"));
			Cuts->Waiting.Reset();
			if (++Cuts->Shot < Modes[Cuts->Mode].Shots) return true;
			Cuts->Shot = 0;
			++Cuts->Mode;
		}
		else if (Cuts->View >= 0 && Cuts->At == Cuts->Mode)
		{
			const FCuts::FView& View = Cuts->Views[Cuts->View];
			const FString Name = FString::Printf(TEXT("cut_%s-%d_%s_%d"), *Cuts->Groups[View.Group].Name, View.Part, Modes[Cuts->Mode].Name, Cuts->Shot + 1);
			if (!Take->RequestScreenshot(Name)) { Cuts->Next = Now + .1; return true; }
			Cuts->Waiting = PersonalTestRun::ScreenshotPath(Name);
			Cuts->Next = Now + Between;
			return true;
		}
		if (Cuts->View < 0 || Cuts->Mode >= UE_ARRAY_COUNT(Modes))
		{
			if (++Cuts->View >= Cuts->Views.Num()) return End(TEXT("done"));
			const FCuts::FView& View = Cuts->Views[Cuts->View];
			Cuts->Mode = 0;
			Cuts->At = -1;
			Set(TEXT("personal.FarLights.Only"), Modes[0].Only);
			if (View.Part == 0)
			{
				Say(World, TEXT("/time set night"));
				Say(World, PersonalLightRangeRow::Line(Cuts->Groups[View.Group].Middle));
				Cuts->Next = Now + (Cuts->View == 0 ? Grow : Arrive);
				return true;
			}
		}
		// The next mode; the group's part is shown after the flames of all of it have grown.
		if (Cuts->Mode == 0) Lights->ShowRow(Cuts->Groups[Cuts->Views[Cuts->View].Group].Name, Cuts->Views[Cuts->View].Numbers);
		Set(TEXT("personal.FarLights.Only"), Modes[Cuts->Mode].Only);
		Cuts->At = Cuts->Mode;
		Cuts->Cut = Now + .4;
		Cuts->Next = Now + 1.;
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs CutsCommand(TEXT("personal.LightRange.Cuts"),
		TEXT("Development only: personal.LightRange.Cuts <meters up> [setups, 020005B2,020005D8]: places the light range's row with its lights at least that high and takes pictures of each group from its cut, a few lights at once: cut_<group>-<part>_client_1 to _5 (the client's lights alone), _far_1 and _bare_1 (neither), of every kind or only of these. Night; the character is moved."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			auto* Lights = World ? World->GetSubsystem<UPersonalFarLightsSubsystem>() : nullptr;
			if (Cuts || Args.IsEmpty() || !Lights) { UE_LOG(LogTemp, Warning, TEXT("LIGHTRANGECUTS is running, or needs a height")); return; }
			Lights->PlaceRow(true, FString(), 1, 0, FCString::Atof(*Args[0]));
			TArray<FString> Wanted;
			if (Args.Num() > 1) Args[1].ParseIntoArray(Wanted, TEXT(","));
			TSharedPtr<FCuts> New = MakeShared<FCuts>();
			New->World = World;
			New->Groups = Lights->GetRowGroups();
			for (int32 G = 0; G < New->Groups.Num(); ++G)
			{
				const TArray<uint32>& Setups = New->Groups[G].Setups;
				const int32 Every = Setups.Num() > 18 ? 3 : Setups.Num() > 8 ? 2 : 1, First = New->Views.Num();
				// Two of them never next to each other: each goes into the first part whose last one is Every places away.
				TArray<int32> Last;
				for (int32 N = 0; N < Setups.Num(); ++N)
				{
					if (!Wanted.IsEmpty() && !Wanted.Contains(FString::Printf(TEXT("%08X"), Setups[N]))) continue;
					int32 Part = Last.IndexOfByPredicate([&](int32 L) { return N - L >= Every; });
					if (Part == INDEX_NONE)
					{
						Part = Last.Add(N);
						New->Views.Add({G, Part});
					}
					Last[Part] = N;
					New->Views[First + Part].Numbers.Add(N);
					UE_LOG(LogTemp, Display, TEXT("LIGHTRANGEPART %s-%d %08X"), *New->Groups[G].Name, Part, Setups[N]);
				}
			}
			Cuts = New;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&StepCuts));
		}));
}
}
