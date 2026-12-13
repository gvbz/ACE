#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"

namespace PersonalUIFrame
{
namespace
{
	struct FColorF
	{
		float R = 0.f, G = 0.f, B = 0.f, A = 0.f;
	};

	/** What one bake shows, in image rows (fractional). */
	struct FBake
	{
		/** Both frame lines (a framed piece). */
		bool bLines = false;
		float LinesTop = 0.f;
		float LinesBottom = 0.f;
		/** The bottom line alone (the title bar has only that one). */
		bool bBottomLine = false;
		float BottomLine = 0.f;
		bool bExtent = false;
		float ExtentTop = 0.f;
		float ExtentBottom = 0.f;
		bool bInner = false;
		float InnerTop = 0.f;
	};

	TMap<FString, FBake> Bakes;

	float Luma(const FColorF& C) { return 0.299f * C.R + 0.587f * C.G + 0.114f * C.B; }

	float Distance(const FColorF& A, const FColorF& B)
	{
		return FMath::Max3(FMath::Abs(A.R - B.R), FMath::Abs(A.G - B.G), FMath::Abs(A.B - B.B));
	}

	/** How much of a pixel V is line color L rather than the color G next to it, 0 to 1. */
	float Coverage(const FColorF& V, const FColorF& L, const FColorF& G)
	{
		const float DR = L.R - G.R, DG = L.G - G.G, DB = L.B - G.B;
		const float Den = DR * DR + DG * DG + DB * DB;
		if (Den < 1.f)
		{
			return 0.f;
		}
		return FMath::Clamp(((V.R - G.R) * DR + (V.G - G.G) * DG + (V.B - G.B) * DB) / Den, 0.f, 1.f);
	}

	// A frame line is the brightest run of rows near the top (the gold top line) or near the bottom (the bottom line): rows
	// within this of the brightest row's color.
	constexpr float LineTolerance = 30.f;

	/** The inner edge of the top frame line: the end of the brightest run in the top two fifths, its partly covered row counted. */
	bool TopLineInnerEdge(const TArray<FColorF>& Col, float& Out)
	{
		const int32 N = Col.Num();
		int32 Best = 0;
		for (int32 Y = 0; Y < N * 2 / 5; ++Y)
		{
			Best = Luma(Col[Y]) > Luma(Col[Best]) ? Y : Best;
		}
		int32 End = Best;
		while (End + 1 < N && Distance(Col[End + 1], Col[Best]) < LineTolerance)
		{
			++End;
		}
		if (End + 2 >= N / 2 || Luma(Col[Best]) < 1.f)
		{
			return false;
		}
		Out = float(End + 1) + Coverage(Col[End + 1], Col[End], Col[End + 2]);
		return true;
	}

	/** The inner edge (top) of the bottom frame line: the start of the brightest run in the bottom two fifths. */
	bool BottomLineInnerEdge(const TArray<FColorF>& Col, float& Out)
	{
		const int32 N = Col.Num();
		int32 Best = N - 1;
		for (int32 Y = N - 1; Y > N * 3 / 5; --Y)
		{
			Best = Luma(Col[Y]) > Luma(Col[Best]) ? Y : Best;
		}
		int32 Start = Best;
		while (Start - 1 >= 0 && Distance(Col[Start - 1], Col[Best]) < LineTolerance)
		{
			--Start;
		}
		if (Start - 2 <= N / 2 || Luma(Col[Best]) < 1.f)
		{
			return false;
		}
		Out = float(Start) - Coverage(Col[Start - 1], Col[Start], Col[Start - 2]);
		return true;
	}

	constexpr float Clear = 1.f / 255.f;
	constexpr float Opaque = 254.f / 255.f;

	/** The rows the bake covers, top and bottom; a partly covered first or last row counts its part. */
	bool Extent(const TArray<FColorF>& Col, float& Top, float& Bottom)
	{
		const int32 N = Col.Num();
		int32 First = 0;
		while (First < N && Col[First].A < Clear)
		{
			++First;
		}
		int32 Last = N - 1;
		while (Last > First && Col[Last].A < Clear)
		{
			--Last;
		}
		if (First >= Last)
		{
			return false;
		}
		Top = Col[First].A >= Opaque ? float(First) : float(First) + 1.f - Col[First].A;
		Bottom = Col[Last].A >= Opaque ? float(Last + 1) : float(Last) + Col[Last].A;
		return true;
	}

	/**
	 * A frame with a clear middle (the window frames): where it ends at the top, going in. Its rows are the ones at least half
	 * covered (its lines and its dark inner outline); the faint inner shadow under them is not frame.
	 */
	bool InnerTop(const TArray<FColorF>& Col, float& Out)
	{
		const int32 N = Col.Num();
		int32 Y = 0;
		while (Y < N / 2 && Col[Y].A < 0.5f)
		{
			++Y;
		}
		if (Y >= N / 2 || Col[N / 2].A >= Clear)
		{
			return false;
		}
		while (Y < N / 2 && Col[Y].A >= 0.5f)
		{
			++Y;
		}
		Out = float(Y);
		return true;
	}

	float Median(TArray<float>& Values)
	{
		Values.Sort();
		return Values[Values.Num() / 2];
	}

	const FBake& Measure(FName Piece, int32 Step)
	{
		const FString Path = FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Step, *Piece.ToString());
		if (const FBake* Found = Bakes.Find(Path))
		{
			return *Found;
		}
		FBake& Bake = Bakes.Add(Path);
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
		{
			return Bake;
		}
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Decoder = Module.CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Raw;
		if (!Decoder || !Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) || Decoder->GetWidth() < 8 || Decoder->GetHeight() < 8
			|| Decoder->GetWidth() > 4096 || Decoder->GetHeight() > 4096 || !Decoder->GetRaw(ERGBFormat::RGBA, 8, Raw))
		{
			return Bake;
		}
		const int32 W = int32(Decoder->GetWidth()), H = int32(Decoder->GetHeight());
		// Five columns around the middle (clear of the corners and of a dropdown's arrow), each measured on its own; the median.
		TArray<float> LinesTop, LinesBottom, BottomOnly, ExtentTop, ExtentBottom, Inner;
		const int32 Spread = FMath::Max(1, W / 20);
		for (int32 I = -2; I <= 2; ++I)
		{
			const int32 X = FMath::Clamp(W / 2 + I * Spread, 0, W - 1);
			TArray<FColorF> Col;
			Col.SetNum(H);
			for (int32 Y = 0; Y < H; ++Y)
			{
				const uint8* P = &Raw[(int64(Y) * W + X) * 4];
				const float A = P[3] / 255.f;
				// Over black: the frame's lines are opaque; a partly clear row reads darker.
				Col[Y] = FColorF{P[0] * A, P[1] * A, P[2] * A, A};
			}
			float Top = 0.f, Bottom = 0.f;
			const bool bBottom = BottomLineInnerEdge(Col, Bottom);
			if (bBottom)
			{
				BottomOnly.Add(Bottom);
			}
			if (bBottom && TopLineInnerEdge(Col, Top) && Top < Bottom)
			{
				LinesTop.Add(Top);
				LinesBottom.Add(Bottom);
			}
			if (Extent(Col, Top, Bottom))
			{
				ExtentTop.Add(Top);
				ExtentBottom.Add(Bottom);
			}
			if (InnerTop(Col, Top))
			{
				Inner.Add(Top);
			}
		}
		if (LinesTop.Num() >= 3)
		{
			Bake.bLines = true;
			Bake.LinesTop = Median(LinesTop);
			Bake.LinesBottom = Median(LinesBottom);
		}
		if (BottomOnly.Num() >= 3)
		{
			Bake.bBottomLine = true;
			Bake.BottomLine = Median(BottomOnly);
		}
		if (ExtentTop.Num() >= 3)
		{
			Bake.bExtent = true;
			Bake.ExtentTop = Median(ExtentTop);
			Bake.ExtentBottom = Median(ExtentBottom);
		}
		if (Inner.Num() >= 3)
		{
			Bake.bInner = true;
			Bake.InnerTop = Median(Inner);
		}
		return Bake;
	}

	/**
	 * Plan 48: the baked set a step's framed pieces are drawn from: the step at a baked set, else the matching made step (80 for 80 to
	 * 87%, 100 for 88 to 112%, 120 for 113 to 120%). The bake is measured there, and its rows mapped through its own nine-slice.
	 */
	int32 SetOf(int32 Step)
	{
		return PersonalUISizes::IsTextureSet(Step) ? Step : PersonalUISizes::MatchingMadeStep(Step);
	}

	int32 PadPx(const FPersonalUIStyle::FPiece& Piece, int32 Step)
	{
		// As FPersonalUIStyle::PadPx.
		return FMath::RoundToInt(Piece.PadCss * Step / 100.f);
	}
}

float DrawnY(FName Piece, int32 InStep, int32 BoxH, float ImageY)
{
	const int32 Step = SetOf(InStep);
	const FPersonalUIStyle::FPiece* Found = FPersonalUIStyle::Get().FindPiece(Piece);
	const FPersonalUIStyle::FStepInfo* Info = Found ? Found->Steps.Find(Step) : nullptr;
	if (!Info || Info->Size.Y <= 0)
	{
		return ImageY;
	}
	// Painted over the box grown by the pad; the top and bottom margins at 1:1, the middle stretched over the rest. A box
	// shorter than the two margins draws them smaller, in proportion (as Slate does).
	const float Pad = float(PadPx(*Found, Step));
	const float Ih = float(Info->Size.Y);
	const float Mt = Info->MarginsPx.Top, Mb = Info->MarginsPx.Bottom;
	const float Drawn = float(BoxH) + 2.f * Pad;
	const float Shrink = Mt + Mb > Drawn && Drawn > 0.f ? Drawn / (Mt + Mb) : 1.f;
	auto Map = [&](float Y)
	{
		if (Y <= Mt || Ih - Mt - Mb <= 0.f)
		{
			return Y * Shrink - Pad;
		}
		if (Y >= Ih - Mb)
		{
			return float(BoxH) + Pad - (Ih - Y) * Shrink;
		}
		return Mt - Pad + (Y - Mt) * (Drawn - Mt - Mb) / (Ih - Mt - Mb);
	};
	if (Step != InStep)
	{
		// Plan 48 fixes: between the made steps the box is not the set's height, so a part of the bake is stretched or drawn smaller (the
		// whole title bar, which has no margins), with nearest filtering: each row of the bake covers whole pixels, from the first pixel
		// whose middle it reaches. The line is where those are (the title bar's at 90%: 34, not 34.2).
		const float Row = FMath::FloorToFloat(ImageY);
		const float From = FMath::CeilToFloat(Map(Row) - 0.5f), To = FMath::CeilToFloat(Map(Row + 1.f) - 0.5f);
		return From + (To - From) * (ImageY - Row);
	}
	return Map(ImageY);
}

FSpan FramedInside(FName Piece, int32 Step, int32 BoxH, float CssHeight, float BorderCss)
{
	const FBake& Bake = Measure(Piece, SetOf(Step));
	if (Bake.bLines)
	{
		return FSpan{DrawnY(Piece, Step, BoxH, Bake.LinesTop), DrawnY(Piece, Step, BoxH, Bake.LinesBottom)};
	}
	const float K = Step / 100.f;
	const FPersonalUIStyle::FPiece* Found = FPersonalUIStyle::Get().FindPiece(Piece);
	if (!Found || !Found->Steps.Contains(SetOf(Step)))
	{
		return FSpan{BorderCss * K, float(BoxH) - BorderCss * K};
	}
	// In the bake's pixels (its set's scale).
	const float Ks = SetOf(Step) / 100.f;
	const float Element = Found->PadCss * Ks;
	return FSpan{DrawnY(Piece, Step, BoxH, Element + BorderCss * Ks), DrawnY(Piece, Step, BoxH, Element + (CssHeight - BorderCss) * Ks)};
}

FSpan DrawnExtent(FName Piece, int32 Step, int32 BoxH)
{
	const FBake& Bake = Measure(Piece, SetOf(Step));
	if (!Bake.bExtent)
	{
		return FSpan{0.f, float(BoxH)};
	}
	return FSpan{DrawnY(Piece, Step, BoxH, Bake.ExtentTop), DrawnY(Piece, Step, BoxH, Bake.ExtentBottom)};
}

float FrameInnerTop(FName Piece, int32 Step, int32 WindowH)
{
	const FBake& Bake = Measure(Piece, SetOf(Step));
	return Bake.bInner ? DrawnY(Piece, Step, WindowH, Bake.InnerTop) : -1.f;
}

float FootLineTop(FName Piece, int32 Step, int32 BoxH)
{
	const FBake& Bake = Measure(Piece, SetOf(Step));
	return Bake.bBottomLine ? DrawnY(Piece, Step, BoxH, Bake.BottomLine) : -1.f;
}

int32 RowLinePx(int32 Step)
{
	return PersonalUISizes::CssPx(1.f, Step);
}

FSpan StoneRowInside(FName ListPiece, int32 Step, int32 BorderPx, int32 RowH, int32 Rows, int32 Row)
{
	FSpan Inside{Row > 0 ? float(RowLinePx(Step)) : 0.f, float(RowH)};
	if (Row == 0 || Row == Rows - 1)
	{
		// The frame's lines as drawn over the list's box, from the list's top; then from this row's top.
		const int32 ListH = 2 * BorderPx + Rows * RowH;
		const FSpan Frame = FramedInside(ListPiece, Step, ListH, ListH * 100.f / Step, BorderPx * 100.f / Step);
		const float RowTop = float(BorderPx + Row * RowH);
		if (Row == 0)
		{
			Inside.Top = Frame.Top - RowTop;
		}
		if (Row == Rows - 1)
		{
			Inside.Bottom = Frame.Bottom - RowTop;
		}
	}
	return Inside;
}

void ResetForTests()
{
	Bakes.Reset();
}
}
