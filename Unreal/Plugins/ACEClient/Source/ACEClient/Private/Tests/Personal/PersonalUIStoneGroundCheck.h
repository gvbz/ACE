#pragma once

#include "CoreMinimal.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Personal/UI/PersonalUIStoneGround.h"
#include "Personal/UI/PersonalUIStyle.h"

/**
 * The stone ground of the small windows (2026-11-29; PersonalUIStoneGround.h) in a rendered picture: every pixel of an area against
 * a model of its layers over the flat ground under the window (each layer over the last, in 8-bit sRGB, as the references are
 * drawn): the Background Color at A, tile_stone and tile_grain at their alpha times A (tiled from the window's top left), then black
 * at 75% times A.
 */
namespace PersonalUIStoneGroundCheck
{
	struct FTile
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		const FColor& At(int32 X, int32 Y) const { return Pixels[(((Y % H) + H) % H) * W + (((X % W) + W) % W)]; }
	};

	inline bool LoadTile(const TCHAR* Name, int32 Step, FTile& Out)
	{
		TArray<uint8> Bytes;
		// Plan 48: the tile of the set it is drawn from (the matching made step between the made steps).
		const int32 Set = FPersonalUIStyle::Get().SetAt(Name, Step);
		if (!FFileHelper::LoadFileToArray(Bytes, *(FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Set, Name)), FILEREAD_Silent))
		{
			return false;
		}
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Decoder = Module.CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Raw;
		if (!Decoder || !Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) || !Decoder->GetRaw(ERGBFormat::BGRA, 8, Raw))
		{
			return false;
		}
		Out.W = int32(Decoder->GetWidth());
		Out.H = int32(Decoder->GetHeight());
		Out.Pixels.SetNumUninitialized(Out.W * Out.H);
		FMemory::Memcpy(Out.Pixels.GetData(), Raw.GetData(), Raw.Num());
		return Out.W > 0 && Out.H > 0;
	}

	struct FTiles
	{
		FTile Stone;
		FTile Grain;
		bool Load(int32 Step) { return LoadTile(TEXT("tile_stone"), Step, Stone) && LoadTile(TEXT("tile_grain"), Step, Grain); }
	};

	/** The model's color at a pixel X, Y from the window's top left. */
	inline FVector3d Model(const FTiles& T, FColor Under, FColor Ground, int32 X, int32 Y, float A)
	{
		auto Over = [](FVector3d C, FVector3d Top, double Alpha) { return C * (1.0 - Alpha) + Top * Alpha; };
		auto V = [](FColor C) { return FVector3d(C.R, C.G, C.B); };
		FVector3d C = V(Under);
		C = Over(C, V(Ground), A);
		const FColor S = T.Stone.At(X, Y), G = T.Grain.At(X, Y);
		C = Over(C, V(S), S.A / 255.0 * A);
		C = Over(C, V(G), G.A / 255.0 * A);
		C = Over(C, FVector3d::ZeroVector, PersonalUIStoneGround::Shade * A);
		return C;
	}

	struct FResult
	{
		/** Mean and largest difference of a channel, client against the model. */
		double Mean = 0.0;
		double Largest = 0.0;
		/** The spread (standard deviation) of the client's brightness and the model's: stone, not a flat color. */
		double Spread = 0.0;
		double ModelSpread = 0.0;
		/** Mean of each channel, client and model. */
		FVector3d ClientMean = FVector3d::ZeroVector;
		FVector3d ModelMean = FVector3d::ZeroVector;
		int64 Count = 0;

		FString ToString() const
		{
			return FString::Printf(TEXT("%lld px: mean difference %.2f, largest %.0f; spread %.2f (model %.2f); mean %.1f,%.1f,%.1f (model %.1f,%.1f,%.1f)"), Count, Mean, Largest,
				Spread, ModelSpread, ClientMean.X, ClientMean.Y, ClientMean.Z, ModelMean.X, ModelMean.Y, ModelMean.Z);
		}
	};

	/**
	 * Compares Area (picture pixels) with the model, the tiles lined up to Origin (picture pixels), leaving out Skip. PictureT has
	 * At(X, Y) -> FColor.
	 */
	template <typename PictureT>
	FResult Compare(const PictureT& P, const FIntRect& Area, FIntPoint Origin, TConstArrayView<FIntRect> Skip, FColor Under, FColor Ground, const FTiles& T, float A)
	{
		FResult R;
		double Sum = 0.0, L = 0.0, LL = 0.0, M = 0.0, MM = 0.0;
		for (int32 Y = Area.Min.Y; Y < Area.Max.Y; ++Y)
		{
			for (int32 X = Area.Min.X; X < Area.Max.X; ++X)
			{
				const FIntPoint Pt(X, Y);
				if (Skip.ContainsByPredicate([&Pt](const FIntRect& S) { return S.Contains(Pt); }))
				{
					continue;
				}
				const FColor C = P.At(X, Y);
				const FVector3d Want = Model(T, Under, Ground, X - Origin.X, Y - Origin.Y, A);
				const FVector3d Got(C.R, C.G, C.B);
				const FVector3d D = (Got - Want).GetAbs();
				Sum += (D.X + D.Y + D.Z) / 3.0;
				R.Largest = FMath::Max(R.Largest, FMath::Max3(D.X, D.Y, D.Z));
				const double GotL = (Got.X + Got.Y + Got.Z) / 3.0, WantL = (Want.X + Want.Y + Want.Z) / 3.0;
				L += GotL;
				LL += GotL * GotL;
				M += WantL;
				MM += WantL * WantL;
				R.ClientMean += Got;
				R.ModelMean += Want;
				++R.Count;
			}
		}
		if (R.Count > 0)
		{
			const double N = double(R.Count);
			R.Mean = Sum / N;
			R.Spread = FMath::Sqrt(FMath::Max(0.0, LL / N - FMath::Square(L / N)));
			R.ModelSpread = FMath::Sqrt(FMath::Max(0.0, MM / N - FMath::Square(M / N)));
			R.ClientMean /= N;
			R.ModelMean /= N;
		}
		return R;
	}

	/** The spread of brightness over an area (a flat ground has none). */
	template <typename PictureT>
	double Spread(const PictureT& P, const FIntRect& Area, TConstArrayView<FIntRect> Skip = {})
	{
		double L = 0.0, LL = 0.0;
		int64 N = 0;
		for (int32 Y = Area.Min.Y; Y < Area.Max.Y; ++Y)
		{
			for (int32 X = Area.Min.X; X < Area.Max.X; ++X)
			{
				const FIntPoint Pt(X, Y);
				if (Skip.ContainsByPredicate([&Pt](const FIntRect& S) { return S.Contains(Pt); }))
				{
					continue;
				}
				const FColor C = P.At(X, Y);
				const double V = (C.R + C.G + C.B) / 3.0;
				L += V;
				LL += V * V;
				++N;
			}
		}
		return N ? FMath::Sqrt(FMath::Max(0.0, LL / N - FMath::Square(L / N))) : 0.0;
	}
}
