#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUIWidgets.h"

/**
 * Interface Scale tests: the rounded corners of a thin border with its dark edge, read from a rendered picture (any type with At(X, Y) giving an
 * FColor). The expected pixels are the plan's table, mixed in the stored (sRGB) values as the mock-up did, with B read from the pixels
 * just outside each one: from the outer corner, 68% B + 32% edge, 8% B + 92% edge beside it, 21% edge + 79% line inside; the edge is
 * black at 85% (15% B), the line #907854.
 */
namespace PersonalUICornerCheck
{
	struct FResult
	{
		bool bOk = false;
		/** Where the outer corner pixel was found, and its distance from the one asked for. */
		FIntPoint At = FIntPoint::ZeroValue;
		FIntPoint Offset = FIntPoint::ZeroValue;
		/** The largest difference in any channel over the 3 x 3 pixels checked. */
		int32 Error = 255;
		FString Detail;
	};

	template <typename TPicture>
	FResult CornerAt(const TPicture& P, FIntPoint C, FIntPoint D)
	{
		auto Get = [&](int32 I, int32 J) { return P.At(C.X + D.X * I, C.Y + D.Y * J); };
		auto Mix = [](const FColor& A, float Ka, const FColor& B, float Kb)
		{
			return FVector3f(A.R * Ka + B.R * Kb, A.G * Ka + B.G * Kb, A.B * Ka + B.B * Kb);
		};
		const FColor Line = PersonalUIPaint::ThinLine().ToFColor(true);
		const float E = 1.f - PersonalUIThinBorder::Edge().A;
		const FColor Black(0, 0, 0, 255);
		const FColor B00 = Get(-1, 0), B00b = Get(0, -1);
		const FColor Bavg((B00.R + B00b.R) / 2, (B00.G + B00b.G) / 2, (B00.B + B00b.B) / 2, 255);
		struct FWant
		{
			int32 I, J;
			FVector3f Color;
		};
		const float Outer = PersonalUIThinBorder::CornerOuter, Side = PersonalUIThinBorder::CornerSide, Inner = PersonalUIThinBorder::CornerInnerOverEdge;
		const FWant Wants[] = {
			{0, 0, Mix(Bavg, (1.f - Outer) + Outer * E, Black, 0.f)},
			{1, 0, Mix(Get(1, -1), (1.f - Side) + Side * E, Black, 0.f)},
			{0, 1, Mix(Get(-1, 1), (1.f - Side) + Side * E, Black, 0.f)},
			{1, 1, Mix(Line, Inner, Bavg, (1.f - Inner) * E)},
			{2, 0, Mix(Get(2, -1), E, Black, 0.f)},
			{0, 2, Mix(Get(-1, 2), E, Black, 0.f)},
			{2, 1, Mix(Line, 1.f, Black, 0.f)},
			{1, 2, Mix(Line, 1.f, Black, 0.f)},
		};
		FResult R;
		R.At = C;
		R.Error = 0;
		for (const FWant& W : Wants)
		{
			const FColor Got = Get(W.I, W.J);
			const int32 Diff = FMath::Max3(FMath::Abs(int32(Got.R) - FMath::RoundToInt(W.Color.X)), FMath::Abs(int32(Got.G) - FMath::RoundToInt(W.Color.Y)),
				FMath::Abs(int32(Got.B) - FMath::RoundToInt(W.Color.Z)));
			R.Error = FMath::Max(R.Error, Diff);
			R.Detail += FString::Printf(TEXT(" (%d,%d) %d,%d,%d want %.0f,%.0f,%.0f;"), W.I, W.J, Got.R, Got.G, Got.B, W.Color.X, W.Color.Y, W.Color.Z);
		}
		R.bOk = R.Error <= 4;
		return R;
	}

	/** Corner 0 top left, 1 top right, 2 bottom left, 3 bottom right of Outer (Max exclusive), searched within Reach pixels of it. */
	template <typename TPicture>
	FResult Corner(const TPicture& P, const FIntRect& Outer, int32 Which, int32 Reach = 2)
	{
		const FIntPoint C = Which == 0 ? Outer.Min : Which == 1 ? FIntPoint(Outer.Max.X - 1, Outer.Min.Y) : Which == 2 ? FIntPoint(Outer.Min.X, Outer.Max.Y - 1)
			: Outer.Max - FIntPoint(1, 1);
		const FIntPoint D(Which == 0 || Which == 2 ? 1 : -1, Which < 2 ? 1 : -1);
		FResult Best;
		for (int32 Y = -Reach; Y <= Reach; ++Y)
		{
			for (int32 X = -Reach; X <= Reach; ++X)
			{
				FResult R = CornerAt(P, C + FIntPoint(X, Y), D);
				R.Offset = FIntPoint(X, Y);
				if (R.Error < Best.Error)
				{
					Best = R;
				}
			}
		}
		return Best;
	}

	/**
	 * Checks the corners (Mask: bit 0 top left, 1 top right, 2 bottom left, 3 bottom right; a corner with a piece drawn over the border
	 * is left out by its caller); the text for the test lines.
	 */
	template <typename TPicture>
	bool AllCorners(const TPicture& P, const FIntRect& Outer, TArray<FString>& Lines, int32 Mask = 15)
	{
		static const TCHAR* Names[] = {TEXT("top left"), TEXT("top right"), TEXT("bottom left"), TEXT("bottom right")};
		bool bAll = true;
		for (int32 Which = 0; Which < 4; ++Which)
		{
			if (!(Mask & (1 << Which)))
			{
				continue;
			}
			const FResult R = Corner(P, Outer, Which);
			bAll &= R.bOk && R.Offset == FIntPoint::ZeroValue;
			Lines.Add(FString::Printf(TEXT("%s at %d,%d (offset %d,%d): largest difference %d;%s"), Names[Which], R.At.X, R.At.Y, R.Offset.X, R.Offset.Y, R.Error, *R.Detail));
		}
		return bAll;
	}
}
