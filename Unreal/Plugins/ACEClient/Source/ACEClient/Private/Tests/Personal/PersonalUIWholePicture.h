#pragma once

#include "CoreMinimal.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Personal/UI/PersonalUISizes.h"

/**
 * Interface Scale fixes (2026-12-11): the picture tests at a step without palette rectangles (the palette was rendered at the made steps only).
 * There the client's whole picture is compared with its reference, Reference/<step>/<name>.png, a picture of the client taken before: the
 * same size, and the pixels within the tolerance the tests have at 100%. Nothing is left out: the same build draws the same pixels.
 * 80 and 120 are compared the same way, there with the slots of made-up items left out, as the tests leave them out at 100%.
 * The state a test reads from the palette's rectangles (rows, names, checks) comes from the 100% ones (RectsKey).
 */
namespace PersonalUIWholePicture
{
	/** The step has no palette rectangles: the whole picture is compared. */
	inline bool At(int32 Step)
	{
		return !PersonalUISizes::IsMadeStep(Step);
	}

	/**
	 * Every step but 100: every picture is compared whole, and a difference over the limits fails the test. At 80 and 120 (the other made
	 * steps) the reference is the client's own picture too, and the pieces' places are checked against the rectangles beside it.
	 * At 100 the tests whose pixels were only logged compare whole as well (they call Compare at every step); the others have their own
	 * limits there, with the text left out.
	 */
	inline bool Compared(int32 Step)
	{
		return Step != 100;
	}

	/** The step whose rectangles give a test its state. */
	inline int32 RectsStep(int32 Step)
	{
		return At(Step) ? 100 : Step;
	}

	inline FString RectsKey(int32 Step)
	{
		return FString::FromInt(RectsStep(Step));
	}

	/** A PNG's pixels, opaque. */
	inline bool Read(const FString& Path, FIntPoint& Size, TArray<FColor>& Pixels)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
		{
			return false;
		}
		const TSharedPtr<IImageWrapper> Decoder = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Raw;
		if (!Decoder || !Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Decoder->GetRaw(ERGBFormat::BGRA, 8, Raw))
		{
			return false;
		}
		Size = FIntPoint(int32(Decoder->GetWidth()), int32(Decoder->GetHeight()));
		Pixels.SetNumUninitialized(Size.X * Size.Y);
		FMemory::Memcpy(Pixels.GetData(), Raw.GetData(), FMath::Min<int64>(Raw.Num(), int64(Pixels.Num()) * 4));
		return true;
	}

	/** The size of the 100% reference at a step, for a test that cuts its picture to the reference's size. Zero when there is none. */
	inline FIntPoint SizeFrom100(const FString& ThemeDir, const FString& Name, int32 Step)
	{
		FIntPoint Size = FIntPoint::ZeroValue;
		TArray<FColor> Pixels;
		if (ThemeDir.IsEmpty() || !Read(ThemeDir / FString::Printf(TEXT("Reference/100/%s.png"), *Name), Size, Pixels))
		{
			return FIntPoint::ZeroValue;
		}
		return FIntPoint(PersonalUISizes::CssPx(float(Size.X), Step), PersonalUISizes::CssPx(float(Size.Y), Step));
	}

	/**
	 * Client: any picture type with W, H and At(X, Y). Base: the client picture's path without .png; a difference picture goes beside it.
	 * MadeUp: the slots of made-up items (no game icon), left out at the made steps.
	 */
	template <typename TPicture>
	void Compare(FAutomationTestBase& Test, const FString& ThemeDir, int32 Step, const FString& Name, const TPicture& Client, const FString& Base,
		const TArray<FIntRect>& MadeUp = TArray<FIntRect>())
	{
		if (ThemeDir.IsEmpty())
		{
			return;
		}
		const FString Path = ThemeDir / FString::Printf(TEXT("Reference/%d/%s.png"), Step, *Name);
		FIntPoint Size = FIntPoint::ZeroValue;
		TArray<FColor> Reference;
		if (!Read(Path, Size, Reference))
		{
			// The steps the tests run at have a reference for every picture; any other step is a run by hand.
			const FString Text = FString::Printf(TEXT("%d%%: %s: no whole-picture reference (%s)"), Step, *Name, *Path);
			if (Step == 80 || Step == 90 || Step == 100 || Step == 110 || Step == 120)
			{
				Test.AddError(Text);
			}
			else
			{
				Test.AddInfo(Text);
			}
			return;
		}
		Test.TestTrue(FString::Printf(TEXT("%d%%: %s: the client's size is the reference's (%dx%d, %dx%d)"), Step, *Name, Client.W, Client.H, Size.X, Size.Y),
			Client.W == Size.X && Client.H == Size.Y);
		double Sum = 0.0;
		int64 Count = 0, Over = 0, Differing = 0;
		const int32 W = FMath::Min(Client.W, Size.X), H = FMath::Min(Client.H, Size.Y);
		TArray<FColor> Diff;
		Diff.Init(FColor::Black, FMath::Max(1, W * H));
		const bool bLeaveOut = !At(Step) && MadeUp.Num() > 0;
		for (int32 Y = 0; Y < H; ++Y)
		{
			for (int32 X = 0; X < W; ++X)
			{
				if (bLeaveOut && MadeUp.ContainsByPredicate([X, Y](const FIntRect& R) { return R.Contains(FIntPoint(X, Y)); }))
				{
					Diff[Y * W + X] = FColor(0, 0, 60, 255);
					continue;
				}
				const FColor A = Client.At(X, Y), B = Reference[Y * Size.X + X];
				const int32 DR = FMath::Abs(A.R - B.R), DG = FMath::Abs(A.G - B.G), DB = FMath::Abs(A.B - B.B), Most = FMath::Max3(DR, DG, DB);
				Sum += (DR + DG + DB) / 3.0;
				++Count;
				Over += Most > 24 ? 1 : 0;
				Differing += Most > 0 ? 1 : 0;
				const uint8 V = uint8(FMath::Min(255, Most * 4));
				Diff[Y * W + X] = FColor(V, V, V, 255);
			}
		}
		const double Mean = Count ? Sum / Count : 255.0, Share = Count ? double(Over) / Count : 1.0;
		const bool bOk = Mean <= 1.5 && Share <= 0.01;
		const FString Text = FString::Printf(TEXT("%d%%: %s: the whole picture matches the reference (mean %.2f, share > 24 %.2f%%, %lld of %lld pixels differ)"), Step, *Name, Mean, Share * 100.0, Differing, Count);
		Test.AddInfo(Text);
		Test.TestTrue(Text, bOk);
		if (Differing > 0)
		{
			const TSharedPtr<IImageWrapper> Encoder = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper")).CreateImageWrapper(EImageFormat::PNG);
			if (Encoder && Encoder->SetRaw(Diff.GetData(), int64(Diff.Num()) * 4, W, H, ERGBFormat::BGRA, 8))
			{
				FFileHelper::SaveArrayToFile(Encoder->GetCompressed(), *(Base + TEXT("_diff.png")));
			}
		}
	}
}
