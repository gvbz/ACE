// New interface: the resample of the Interface Scale build (PersonalUIResample.h).
#include "Personal/UI/PersonalUIResample.h"

namespace PersonalUIResample
{
namespace
{
	constexpr double Support = 3.0;

	double Sinc(double X)
	{
		if (X == 0.0)
		{
			return 1.0;
		}
		X *= UE_DOUBLE_PI;
		return FMath::Sin(X) / X;
	}

	double Kernel(double X)
	{
		return X > -Support && X < Support ? Sinc(X) * Sinc(X / Support) : 0.0;
	}

	/** The weights of one axis, as Pillow works them out (precompute_coeffs): per output pixel its first source pixel and weights. */
	struct FAxis
	{
		TArray<int32> First;
		TArray<int32> Count;
		/** Count weights per output pixel, at a stride of Taps. */
		TArray<float> Weights;
		int32 Taps = 0;
		/** The source pixels an output pixel covers (the filter's main lobe), for the alpha's limits. */
		TArray<int32> NearFirst;
		TArray<int32> NearLast;
	};

	/** InSize pixels to OutSize, the source span [SrcFrom, SrcTo) landing on [DstFrom, DstTo). */
	FAxis MakeAxis(int32 InSize, int32 OutSize, int32 SrcFrom, int32 SrcTo, int32 DstFrom, int32 DstTo)
	{
		FAxis A;
		const double Scale = double(SrcTo - SrcFrom) / double(DstTo - DstFrom);
		const double FilterScale = FMath::Max(Scale, 1.0);
		const double Reach = Support * FilterScale;
		A.Taps = int32(FMath::CeilToDouble(Reach)) * 2 + 1;
		A.First.SetNum(OutSize);
		A.Count.SetNum(OutSize);
		A.Weights.SetNumZeroed(OutSize * A.Taps);
		A.NearFirst.SetNum(OutSize);
		A.NearLast.SetNum(OutSize);
		for (int32 O = 0; O < OutSize; ++O)
		{
			const double Center = SrcFrom + (O + 0.5 - DstFrom) * Scale;
			// Pillow truncates toward zero here (a C cast of a value that can be negative).
			const int32 Min = FMath::Clamp(int32(Center - Reach + 0.5), 0, InSize - 1);
			const int32 Max = FMath::Clamp(int32(Center + Reach + 0.5), Min + 1, InSize);
			const int32 N = FMath::Min(Max - Min, A.Taps);
			A.NearFirst[O] = FMath::Clamp(FMath::FloorToInt32(Center - FilterScale * 0.5 + 1e-6), 0, InSize - 1);
			A.NearLast[O] = FMath::Clamp(FMath::CeilToInt32(Center + FilterScale * 0.5 - 1e-6) - 1, A.NearFirst[O], InSize - 1);
			double Sum = 0.0;
			double W[64];
			check(N <= UE_ARRAY_COUNT(W));
			for (int32 I = 0; I < N; ++I)
			{
				W[I] = Kernel((I + Min - Center + 0.5) / FilterScale);
				Sum += W[I];
			}
			for (int32 I = 0; I < N; ++I)
			{
				A.Weights[O * A.Taps + I] = float(Sum != 0.0 ? W[I] / Sum : 0.0);
			}
			A.First[O] = Min;
			A.Count[O] = N;
		}
		return A;
	}
}

bool Lanczos(const uint8* Src, int32 SrcW, int32 SrcH, int32 DstW, int32 DstH, TArray<uint8>& Out)
{
	return Lanczos(Src, SrcW, SrcH, FIntRect(0, 0, SrcW, SrcH), DstW, DstH, FIntRect(0, 0, DstW, DstH), Out);
}

bool Lanczos(const uint8* Src, int32 SrcW, int32 SrcH, const FIntRect& SrcBox, int32 DstW, int32 DstH, const FIntRect& DstBox, TArray<uint8>& Out)
{
	if (!Src || SrcW <= 0 || SrcH <= 0 || DstW <= 0 || DstH <= 0 || SrcW > 4096 || SrcH > 4096 || DstW > 4096 || DstH > 4096
		|| SrcBox.Width() <= 0 || SrcBox.Height() <= 0 || DstBox.Width() <= 0 || DstBox.Height() <= 0)
	{
		return false;
	}
	// The alpha kept within the alphas Near of the pixels covered, the premultiplied colors with it (no echo beside a hard edge).
	auto Limit = [](float& C0, float& C1, float& C2, float& A, float Low, float High)
	{
		if (A > High)
		{
			const float K = A > 1e-6f ? High / A : 0.f;
			C0 *= K;
			C1 *= K;
			C2 *= K;
			A = High;
		}
		else if (A < Low)
		{
			A = Low;
		}
	};
	// Premultiplied, 0 to 1.
	TArray<float> In;
	In.SetNumUninitialized(SrcW * SrcH * 4);
	for (int32 I = 0; I < SrcW * SrcH; ++I)
	{
		const float A = Src[I * 4 + 3] / 255.f;
		In[I * 4] = Src[I * 4] / 255.f * A;
		In[I * 4 + 1] = Src[I * 4 + 1] / 255.f * A;
		In[I * 4 + 2] = Src[I * 4 + 2] / 255.f * A;
		In[I * 4 + 3] = A;
	}
	// Across first, then down (as Pillow).
	const FAxis X = MakeAxis(SrcW, DstW, SrcBox.Min.X, SrcBox.Max.X, DstBox.Min.X, DstBox.Max.X);
	TArray<float> Mid;
	Mid.SetNumZeroed(DstW * SrcH * 4);
	for (int32 Y = 0; Y < SrcH; ++Y)
	{
		const float* Row = &In[Y * SrcW * 4];
		float* To = &Mid[Y * DstW * 4];
		for (int32 O = 0; O < DstW; ++O)
		{
			const float* K = &X.Weights[O * X.Taps];
			const float* P = Row + X.First[O] * 4;
			float C0 = 0.f, C1 = 0.f, C2 = 0.f, C3 = 0.f;
			for (int32 I = 0; I < X.Count[O]; ++I, P += 4)
			{
				C0 += P[0] * K[I];
				C1 += P[1] * K[I];
				C2 += P[2] * K[I];
				C3 += P[3] * K[I];
			}
			float Low = 1.f, High = 0.f;
			for (int32 I = X.NearFirst[O]; I <= X.NearLast[O]; ++I)
			{
				Low = FMath::Min(Low, Row[I * 4 + 3]);
				High = FMath::Max(High, Row[I * 4 + 3]);
			}
			Limit(C0, C1, C2, C3, Low, High);
			To[O * 4] = C0;
			To[O * 4 + 1] = C1;
			To[O * 4 + 2] = C2;
			To[O * 4 + 3] = C3;
		}
	}
	const FAxis Yx = MakeAxis(SrcH, DstH, SrcBox.Min.Y, SrcBox.Max.Y, DstBox.Min.Y, DstBox.Max.Y);
	Out.SetNumUninitialized(DstW * DstH * 4);
	for (int32 O = 0; O < DstH; ++O)
	{
		const float* K = &Yx.Weights[O * Yx.Taps];
		for (int32 Col = 0; Col < DstW; ++Col)
		{
			float C[4] = {0.f, 0.f, 0.f, 0.f};
			for (int32 I = 0; I < Yx.Count[O]; ++I)
			{
				const float* P = &Mid[((Yx.First[O] + I) * DstW + Col) * 4];
				C[0] += P[0] * K[I];
				C[1] += P[1] * K[I];
				C[2] += P[2] * K[I];
				C[3] += P[3] * K[I];
			}
			float Low = 1.f, High = 0.f;
			for (int32 I = Yx.NearFirst[O]; I <= Yx.NearLast[O]; ++I)
			{
				Low = FMath::Min(Low, Mid[(I * DstW + Col) * 4 + 3]);
				High = FMath::Max(High, Mid[(I * DstW + Col) * 4 + 3]);
			}
			Limit(C[0], C[1], C[2], C[3], Low, High);
			// Clipped to 0..1, then back to straight alpha (no color where nothing is covered).
			const float A = FMath::Clamp(C[3], 0.f, 1.f);
			uint8* D = &Out[(O * DstW + Col) * 4];
			for (int32 Ch = 0; Ch < 3; ++Ch)
			{
				const float V = A > 1e-4f ? FMath::Clamp(C[Ch], 0.f, 1.f) / A : 0.f;
				D[Ch] = uint8(FMath::Clamp(FMath::RoundToInt(V * 255.f), 0, 255));
			}
			D[3] = uint8(FMath::Clamp(FMath::RoundToInt(A * 255.f), 0, 255));
		}
	}
	return true;
}
}
