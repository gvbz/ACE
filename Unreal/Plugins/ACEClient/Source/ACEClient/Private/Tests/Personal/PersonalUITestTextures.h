#pragma once

#include "CoreMinimal.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Personal/UI/PersonalUIStyle.h"

/**
 * Interface Scale tests: a piece's picture as it is drawn at a step, as a PNG file. At a made step (and for a nine-slice, tile or flat line
 * between them) it is the baked set's own file; for a resampled picture between the made steps it is the resample, written once per
 * run to Saved/Automation/PersonalUI/Resampled/<step>/<piece>.png (with its alpha). The tests that read a step's textures read them here.
 */
namespace PersonalUITestTextures
{
	inline FString Png(const FString& Piece, int32 Step)
	{
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		if (const int32 Set = Style.SetAt(FName(*Piece), Step))
		{
			return FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Set, *Piece);
		}
		const FString Path = FPaths::ProjectSavedDir() / FString::Printf(TEXT("Automation/PersonalUI/Resampled/%d/%s.png"), Step, *Piece);
		static TSet<FString> Written;
		if (Written.Contains(Path))
		{
			return Path;
		}
		TArray<uint8> Bgra;
		FIntPoint Size;
		if (Style.DrawnPixels(FName(*Piece), Step, Bgra, Size))
		{
			IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
			const TSharedPtr<IImageWrapper> Encoder = Module.CreateImageWrapper(EImageFormat::PNG);
			if (Encoder && Encoder->SetRaw(Bgra.GetData(), Bgra.Num(), Size.X, Size.Y, ERGBFormat::BGRA, 8))
			{
				FFileHelper::SaveArrayToFile(Encoder->GetCompressed(), *Path);
				Written.Add(Path);
			}
		}
		return Path;
	}
}
