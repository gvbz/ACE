#pragma once

#include "CoreMinimal.h"

/**
 * The window ground's color in a picture: the mean of each channel over an area, some rectangles left out (text, buttons), for the
 * color checks of the picture tests (stage D1, prompt 1b). The client's area and the reference's area are measured on their own
 * pictures, so a reference laid out on fractions of pixels is still compared over the same part of the window.
 */
namespace PersonalUIGroundCheck
{
	struct FMean
	{
		double R = 0.0;
		double G = 0.0;
		double B = 0.0;
		int64 Count = 0;

		/** The largest difference of one channel. */
		double LargestDiff(const FMean& Other) const
		{
			return FMath::Max3(FMath::Abs(R - Other.R), FMath::Abs(G - Other.G), FMath::Abs(B - Other.B));
		}

		/**
		 * The same color at Other's brightness (the sum of the channels scaled to Other's). The body fade and the clouding are black
		 * over the ground, so they change the brightness and not the color: where the client's fade and the reference's differ
		 * (short bodies), the colors are compared this way.
		 */
		FMean ScaledTo(const FMean& Other) const
		{
			FMean Out = *this;
			const double Sum = R + G + B;
			const double K = Sum > 0.0 ? (Other.R + Other.G + Other.B) / Sum : 0.0;
			Out.R *= K;
			Out.G *= K;
			Out.B *= K;
			return Out;
		}

		FString ToString() const { return FString::Printf(TEXT("%.2f, %.2f, %.2f"), R, G, B); }
	};

	/** The middle half of a rectangle (25% to 75% across and down): the middle of the page. */
	inline FIntRect MiddleHalf(const FIntRect& R)
	{
		return FIntRect(R.Min.X + R.Width() / 4, R.Min.Y + R.Height() / 4, R.Max.X - R.Width() / 4, R.Max.Y - R.Height() / 4);
	}

	/** The mean over Area, inside the picture, without the pixels in any of Skip. PictureT has W, H and At(X, Y) -> FColor. */
	template <typename PictureT>
	FMean Mean(const PictureT& Picture, const FIntRect& Area, TConstArrayView<FIntRect> Skip = {})
	{
		FMean Out;
		double R = 0.0, G = 0.0, B = 0.0;
		for (int32 Y = FMath::Max(0, Area.Min.Y); Y < FMath::Min(Area.Max.Y, Picture.H); ++Y)
		{
			for (int32 X = FMath::Max(0, Area.Min.X); X < FMath::Min(Area.Max.X, Picture.W); ++X)
			{
				const FIntPoint P(X, Y);
				if (Skip.ContainsByPredicate([&P](const FIntRect& S) { return S.Contains(P); }))
				{
					continue;
				}
				const FColor C = Picture.At(X, Y);
				R += C.R;
				G += C.G;
				B += C.B;
				++Out.Count;
			}
		}
		if (Out.Count)
		{
			Out.R = R / Out.Count;
			Out.G = G / Out.Count;
			Out.B = B / Out.Count;
		}
		return Out;
	}
}
