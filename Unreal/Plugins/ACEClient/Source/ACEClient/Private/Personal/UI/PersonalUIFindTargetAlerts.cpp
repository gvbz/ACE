// New interface, automation build 4: Find Target's sound, file dialog and world marks (PersonalUIFindTargetAlerts.h).
#include "Personal/UI/PersonalUIFindTargetAlerts.h"
#include "Personal/UI/PersonalUIHide.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACERuntimeOptions.h"
#include "ACEWorldEntityActor.h"
#include "ACEWorldPresenterComponent.h"
#include "Audio.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Personal/UI/PersonalUIFilePicker.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"

namespace PersonalUIFindTargetAlertsData
{
	constexpr int64 MaxBytes = 1024 * 1024;

	struct FAlerts
	{
		int32 Plays = 0;
		bool bPickerOpen = false;
		TOptional<FString> TestAnswer;
		TArray<int32> Marks;
		double NextDraw = 0.0;
		TStrongObjectPtr<AActor> MarkActor;
		TStrongObjectPtr<UProceduralMeshComponent> MarkMesh;
		bool bMeshHasSection = false;
	};

	FAlerts& Alerts()
	{
		static FAlerts A;
		return A;
	}

	UWorld* World()
	{
		UACEClientSubsystem* Client = PersonalUITargetBar::Client();
		const UGameInstance* GI = Client ? Client->GetGameInstance() : nullptr;
		return GI ? GI->GetWorld() : nullptr;
	}

	/** As the host's CompletePCMFile (ACEPluginSound.cpp:39-70): a whole RIFF file with one PCM16 format and one data chunk. */
	bool CompletePcmFile(const TArray<uint8>& Data)
	{
		if (Data.Num() < 44 || FMemory::Memcmp(Data.GetData(), "RIFF", 4) || FMemory::Memcmp(Data.GetData() + 8, "WAVE", 4))
		{
			return false;
		}
		const auto U16 = [&](uint64 At) { return uint32(Data[int32(At)]) | (uint32(Data[int32(At + 1)]) << 8); };
		const auto U32 = [&](uint64 At) { return U16(At) | (U16(At + 2) << 16); };
		const uint64 End = uint64(U32(4)) + 8;
		if (End != uint64(Data.Num()))
		{
			return false;
		}
		bool bFormat = false, bData = false;
		uint32 Channels = 0, SampleBytes = 0;
		uint64 At = 12;
		while (At < End)
		{
			if (End - At < 8)
			{
				return false;
			}
			const uint32 Size = U32(At + 4);
			const uint64 Body = At + 8;
			if (uint64(Size) > End - Body)
			{
				return false;
			}
			if (!FMemory::Memcmp(Data.GetData() + At, "fmt ", 4))
			{
				if (bFormat || Size < 16)
				{
					return false;
				}
				const uint32 Format = U16(Body), Rate = U32(Body + 4);
				Channels = U16(Body + 2);
				if ((Format != 1 && Format != 0xfffe) || (Format == 0xfffe && Size < 40) || Channels < 1 || Channels > 2 || Rate < 8000 || Rate > 48000
					|| U16(Body + 14) != 16 || U16(Body + 12) != Channels * 2 || U32(Body + 8) != Rate * Channels * 2)
				{
					return false;
				}
				bFormat = true;
			}
			else if (!FMemory::Memcmp(Data.GetData() + At, "data", 4))
			{
				if (bData)
				{
					return false;
				}
				SampleBytes = Size;
				bData = true;
			}
			At = Body + uint64(Size) + (Size & 1u);
			if (At > End)
			{
				return false;
			}
		}
		return bFormat && bData && SampleBytes && SampleBytes % (Channels * 2u) == 0;
	}

	/** As the host's LoadWave (ACEPluginSound.cpp:71-89), with its lines. */
	bool LoadWave(const FString& Path, TArray<uint8>& Data, FWaveModInfo& Wave, FString& Error)
	{
		const int64 Size = IFileManager::Get().FileSize(*Path);
		if (Size < 0)
		{
			Error = TEXT("Sound file was not found. Choose it again or use the default chime.");
			return false;
		}
		if (Size < 44 || Size > MaxBytes || !FFileHelper::LoadFileToArray(Data, *Path) || Data.Num() < 44 || Data.Num() > MaxBytes || !CompletePcmFile(Data)
			|| !Wave.ReadWaveInfo(Data.GetData(), Data.Num(), nullptr, true) || !Wave.pFormatTag || *Wave.pFormatTag != 1 || !Wave.pChannels || *Wave.pChannels < 1
			|| *Wave.pChannels > 2 || !Wave.pBitsPerSample || *Wave.pBitsPerSample != 16 || !Wave.pSamplesPerSec || *Wave.pSamplesPerSec < 8000 || *Wave.pSamplesPerSec > 48000
			|| !Wave.SampleDataStart || !Wave.SampleDataSize || Wave.SampleDataSize % (*Wave.pChannels * 2u) != 0
			|| Wave.SampleDataSize > 10u * (*Wave.pSamplesPerSec) * (*Wave.pChannels) * 2u)
		{
			Error = TEXT("Choose a PCM16 WAV: mono or stereo, 8–48 kHz, up to 10 seconds and 1 MiB.");
			return false;
		}
		const UPTRINT Start = reinterpret_cast<UPTRINT>(Wave.SampleDataStart);
		const UPTRINT Begin = reinterpret_cast<UPTRINT>(Data.GetData());
		if (Start < Begin || Start - Begin > uint64(Data.Num()) || uint64(Wave.SampleDataSize) > uint64(Data.Num()) - (Start - Begin))
		{
			Error = TEXT("The WAV is truncated or has an invalid sample-data chunk.");
			return false;
		}
		return true;
	}
}

namespace PersonalUIFindTargetAlerts
{
using namespace PersonalUIFindTargetAlertsData;

FString DefaultSoundPath()
{
	return FPersonalUIStyle::DataDir() / PersonalUIFindTarget::DefaultSoundFile;
}

bool CheckWave(const FString& Path, FString& OutError)
{
	TArray<uint8> Data;
	FWaveModInfo Wave;
	return LoadWave(Path, Data, Wave, OutError);
}

int32 PlaysAsked()
{
	return Alerts().Plays;
}

bool Play(const FString& Path, float InVolume)
{
	++Alerts().Plays;
	TArray<uint8> Data;
	FWaveModInfo Wave;
	FString Error;
	if (!LoadWave(Path, Data, Wave, Error))
	{
		PersonalUIFindTarget::Log(FString::Printf(TEXT("the sound '%s' cannot be played: %s"), *Path, *Error));
		return false;
	}
	UWorld* W = World();
	const float Volume = FMath::Clamp(InVolume, 0.f, 1.f) * ACERuntimeOptions::SoundGain(false);
	// As the host: a muted client or no world accepts the request and plays nothing.
	if (Volume <= 0.f || !W)
	{
		return true;
	}
	const float Duration = float(Wave.SampleDataSize) / float(*Wave.pSamplesPerSec * (*Wave.pChannels) * 2);
	USoundWaveProcedural* Sound = NewObject<USoundWaveProcedural>(GetTransientPackage());
	Sound->SetSampleRate(*Wave.pSamplesPerSec);
	Sound->NumChannels = *Wave.pChannels;
	Sound->Duration = Duration;
	Sound->bLooping = false;
	Sound->QueueAudio(Wave.SampleDataStart, Wave.SampleDataSize);
	if (UAudioComponent* Audio = UGameplayStatics::SpawnSound2D(W, Sound, Volume))
	{
		// A procedural source otherwise stays alive making silence.
		FTimerHandle Stop;
		W->GetTimerManager().SetTimer(Stop, FTimerDelegate::CreateWeakLambda(Audio, [Audio] { Audio->Stop(); }), Duration + .1f, false);
	}
	return true;
}

bool ImportSound(const FString& Source, FString& OutFile, FString& OutName, FString& OutError)
{
	if (!FPaths::GetExtension(Source).Equals(TEXT("wav"), ESearchCase::IgnoreCase))
	{
		OutError = TEXT("Choose a WAV sound file.");
		return false;
	}
	TArray<uint8> Data;
	FWaveModInfo Wave;
	if (!LoadWave(Source, Data, Wave, OutError))
	{
		return false;
	}
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("Personal/Sounds");
	const FString Path = Directory / (TEXT("find_target-") + FSHA1::HashBuffer(Data.GetData(), Data.Num()).ToString() + TEXT(".wav"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString Temporary = Path + TEXT(".tmp");
	if (!FFileHelper::SaveArrayToFile(Data, *Temporary) || !IFileManager::Get().Move(*Path, *Temporary, true, true))
	{
		IFileManager::Get().Delete(*Temporary, false, true);
		OutError = TEXT("Could not save the chosen sound. Your previous sound is unchanged.");
		return false;
	}
	OutFile = Path;
	OutName.Reset();
	for (const TCHAR C : FPaths::GetCleanFilename(Source))
	{
		if (!FChar::IsControl(C))
		{
			OutName.AppendChar(C);
		}
	}
	OutName = OutName.Left(256);
	return true;
}

void SetDialogForTests(TOptional<FString> Answer)
{
	Alerts().TestAnswer = MoveTemp(Answer);
}

namespace
{
	/** On the game thread: the chosen file copied to its own place and given to Done; a cancel or a refused file changes nothing. */
	void SoundChosen(const FString& Selected, const TFunction<void(const FString& File, const FString& Name)>& Done)
	{
		if (Selected.IsEmpty())
		{
			PersonalUIFindTarget::Log(TEXT("Choose Sound...: closed without a file"));
			return;
		}
		FString File, Name, Error;
		if (!ImportSound(Selected, File, Name, Error))
		{
			// A refused file changes nothing.
			PersonalUIFindTarget::Log(FString::Printf(TEXT("Choose Sound...: '%s' refused: %s"), *Selected, *Error));
			return;
		}
		Done(File, Name);
	}
}

bool IsChoosingSound()
{
	return Alerts().bPickerOpen;
}

bool ChooseSound(TFunction<void(const FString& File, const FString& Name)> Done)
{
	FAlerts& A = Alerts();
	if (A.bPickerOpen)
	{
		return false;
	}
	if (A.TestAnswer.IsSet())
	{
		PersonalUIFindTarget::Log(TEXT("Choose Sound...: the file dialog (the test's answer)"));
		SoundChosen(A.TestAnswer.GetValue(), Done);
		return true;
	}
	// Long check fixes (plan 46, after section 74): the dialog ran on the game thread, so the client stood still while it was open and
	// the session ended after 75 s (the connection's receive timeout), as Autopack's Import did. Now it has its own thread; the file chosen
	// is taken on the game thread when it closes. Another Choose Sound... is not available meanwhile.
	PersonalUIFilePicker::FOptions Options;
	Options.Title = TEXT("Choose an alert sound");
	Options.FilterName = TEXT("WAV sounds");
	Options.FilterSpec = TEXT("*.wav");
	A.bPickerOpen = true;
	const bool bOpened = PersonalUIFilePicker::Open(Options, [Done = MoveTemp(Done)](bool bOk, const FString& Selected)
	{
		Alerts().bPickerOpen = false;
		if (!bOk)
		{
			PersonalUIFindTarget::Log(TEXT("Choose Sound...: the file dialog could not open"));
			return;
		}
		SoundChosen(Selected, Done);
	});
	if (!bOpened)
	{
		A.bPickerOpen = false;
		PersonalUIFindTarget::Log(TEXT("Choose Sound...: no file dialog on this platform"));
		return false;
	}
	PersonalUIFindTarget::Log(TEXT("Choose Sound...: the file dialog opens (on its own thread)"));
	return true;
}

void SetWorldMarks(const TArray<int32>& Guids)
{
	FAlerts& A = Alerts();
	if (A.Marks == Guids)
	{
		return;
	}
	A.Marks = Guids;
	A.NextDraw = 0.0;
	if (Guids.IsEmpty() && A.MarkMesh.IsValid() && A.bMeshHasSection)
	{
		A.MarkMesh->ClearAllMeshSections();
		A.bMeshHasSection = false;
	}
}

const TArray<int32>& WorldMarks()
{
	return Alerts().Marks;
}

void Tick()
{
	FAlerts& A = Alerts();
	// Hide UI: the marks' mesh is hidden while the interface is hidden and shown again as it was (nothing drawn again).
	const bool bHide = PersonalUIHide::IsHidden();
	if (A.MarkMesh.IsValid() && A.MarkMesh->IsVisible() == bHide)
	{
		A.MarkMesh->SetVisibility(!bHide);
	}
	if (bHide || A.Marks.IsEmpty())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	if (Now < A.NextDraw)
	{
		return;
	}
	A.NextDraw = Now + .1;
	UWorld* W = World();
	UACEClientSubsystem* C = PersonalUITargetBar::Client();
	if (!W || !C)
	{
		return;
	}
	// The host's world marker (ACEPluginCompanion.cpp:517-546), drawn the same way by an own actor.
	if (!A.MarkMesh.IsValid() || A.MarkMesh->GetWorld() != W)
	{
		if (A.MarkActor.IsValid())
		{
			A.MarkActor->Destroy();
		}
		AActor* Actor = W->SpawnActor<AActor>();
		if (!Actor)
		{
			return;
		}
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(Actor);
		Actor->SetRootComponent(Mesh);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetCanEverAffectNavigation(false);
		if (UACEDatSubsystem* Dat = C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>())
		{
			Mesh->SetMaterial(0, Dat->GetVertexColorMaterial());
		}
		Mesh->RegisterComponentWithWorld(W);
		A.MarkActor.Reset(Actor);
		A.MarkMesh.Reset(Mesh);
		A.bMeshHasSection = false;
	}
	const FVector Origin = C->GetPlayerPosition().ToUnrealLocation();
	const APlayerController* PC = C->GetGameInstance()->GetFirstLocalPlayerController();
	const FVector Right = PC ? PC->GetControlRotation().RotateVector(FVector::RightVector) : FVector::RightVector;
	const UACEWorldPresenterComponent* Presenter = W->GetAuthGameMode() ? W->GetAuthGameMode()->FindComponentByClass<UACEWorldPresenterComponent>() : nullptr;
	const FLinearColor Green(.15f, 1.f, .3f);
	TArray<FVector> Vertices, Normals;
	TArray<FLinearColor> Colors;
	TArray<int32> Indices;
	for (const int32 Guid : A.Marks)
	{
		FACEWorldObject O;
		if (!C->GetWorldObject(Guid, O))
		{
			continue;
		}
		FVector Center = O.Position.ToUnrealLocation() - Origin + FVector(0, 0, 220);
		if (AACEWorldEntityActor* Actor = Presenter ? Presenter->FindEntityActor(Guid) : nullptr)
		{
			Center = Actor->GetActorLocation() + FVector(0, 0, FMath::Max(30.f, Actor->GetMeleeBodyHeight()) + 35) - Origin;
		}
		const auto Tri = [&](FVector2D P, FVector2D Q, FVector2D R)
		{
			const int32 Base = Vertices.Num();
			for (const FVector2D V : {P, Q, R})
			{
				Vertices.Add(Center + Right * V.X + FVector::UpVector * V.Y);
				Normals.Add(FVector::ForwardVector);
				Colors.Add(Green);
			}
			Indices.Append({Base, Base + 1, Base + 2, Base + 2, Base + 1, Base});
		};
		// The diamond.
		Tri({0, 16}, {14, 0}, {0, -16});
		Tri({0, 16}, {0, -16}, {-14, 0});
	}
	A.MarkMesh->SetWorldLocation(Origin);
	A.MarkMesh->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, {}, Colors, {}, false);
	A.bMeshHasSection = true;
}
}
