#include "Personal/PersonalStressRoute.h"
#include "Algo/BinarySearch.h"

namespace PersonalStressRoute
{
bool Read(const FString& Text, FRoute& Out, FString& OutError)
{
	Out = {};
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (int32 L = 0; L < Lines.Num(); ++L)
	{
		if (Lines[L].StartsWith(TEXT("#")) || Lines[L].TrimStartAndEnd().IsEmpty()) continue;
		TArray<FString> Cells;
		Lines[L].TrimEnd().ParseIntoArray(Cells, TEXT("\t"), false);
		auto Numbers = [&](int32 First, int32 Count)
		{
			for (int32 I = First; I < First + Count; ++I) if (!Cells[I].IsNumeric()) return false;
			return true;
		};
		if (Cells[0] == TEXT("point") && Cells.Num() == 5 && Numbers(1, 3) && Out.Pens.IsEmpty() && !Cells[4].IsEmpty())
		{
			const FVector2D Place(FCString::Atod(*Cells[1]), FCString::Atod(*Cells[2]));
			if (!Out.Points.IsEmpty() && FVector2D::Distance(Place, Out.Points.Last().Place) < .01)
			{
				OutError = FString::Printf(TEXT("line %d: the same place twice"), L + 1);
				return false;
			}
			Out.At.Add(Out.Points.IsEmpty() ? 0. : Out.At.Last() + FVector2D::Distance(Place, Out.Points.Last().Place));
			Out.Points.Add({Place, FCString::Atod(*Cells[3]), Cells[4]});
		}
		else if (Cells[0] == TEXT("pen") && Cells.Num() == 7 && Numbers(3, 4) && Cells[2].StartsWith(TEXT("0x")))
		{
			Out.Pens.Add({Cells[1], uint32(FParse::HexNumber(*Cells[2] + 2)), FVector(FCString::Atod(*Cells[3]), FCString::Atod(*Cells[4]), FCString::Atod(*Cells[5])), FCString::Atod(*Cells[6])});
		}
		else
		{
			OutError = FString::Printf(TEXT("line %d is not a point or a pen"), L + 1);
			return false;
		}
	}
	if (Out.Points.Num() < 2)
	{
		OutError = TEXT("fewer than two points");
		return false;
	}
	return true;
}

FVector2D FRoute::PlaceAt(double Along) const
{
	if (Points.Num() < 2) return Points.IsEmpty() ? FVector2D::ZeroVector : Points[0].Place;
	const int32 I = FMath::Clamp(Algo::UpperBound(At, Along) - 1, 0, Points.Num() - 2);
	return FMath::Lerp(Points[I].Place, Points[I + 1].Place, FMath::Clamp((Along - At[I]) / (At[I + 1] - At[I]), 0., 1.));
}

const FString& FRoute::StretchAt(double Along) const
{
	return Points[FMath::Clamp(Algo::UpperBound(At, Along) - 1, 0, Points.Num() - 1)].Stretch;
}

double FRoute::Nearest(const FVector2D& Place, double From, double Ahead, double& OutAway) const
{
	double Best = From;
	OutAway = FVector2D::Distance(Place, PlaceAt(From));
	for (int32 I = FMath::Max(Algo::UpperBound(At, From) - 1, 0); I + 1 < Points.Num() && At[I] <= From + Ahead; ++I)
	{
		const FVector2D Way = (Points[I + 1].Place - Points[I].Place) / (At[I + 1] - At[I]);
		const double Along = FMath::Clamp(At[I] + FVector2D::DotProduct(Place - Points[I].Place, Way), FMath::Max(From, At[I]), FMath::Max(From, FMath::Min(From + Ahead, At[I + 1])));
		const double Away = FVector2D::Distance(Place, PlaceAt(Along));
		if (Away < OutAway)
		{
			OutAway = Away;
			Best = Along;
		}
	}
	return Best;
}

int32 FRoute::Crossings() const
{
	int32 Count = 0;
	for (int32 I = 0; I + 1 < Points.Num(); ++I)
	{
		const FIntPoint A = BlockOf(Points[I].Place), B = BlockOf(Points[I + 1].Place);
		Count += FMath::Abs(A.X - B.X) + FMath::Abs(A.Y - B.Y);
	}
	return Count;
}

FString Teleloc(const FVector2D& Place, double Height, double Degrees)
{
	const FIntPoint Block = BlockOf(Place);
	const double X = Place.X - Block.X * BlockMeters, Y = Place.Y - Block.Y * BlockMeters;
	const uint32 Cell = (uint32(Block.X) << 24) | (uint32(Block.Y) << 16) | uint32(FMath::Clamp(int32(X / 24.), 0, 7) * 8 + FMath::Clamp(int32(Y / 24.), 0, 7) + 1);
	const double Half = FMath::DegreesToRadians(-Degrees) * .5;
	return FString::Printf(TEXT("@teleloc 0x%08X %.2f %.2f %.3f %.5f 0 0 %.5f"), Cell, X, Y, Height, FMath::Cos(Half), FMath::Sin(Half));
}

int32 Turn(int32 Now, double Error, double DegreesNextFrame)
{
	constexpr double StartDegrees = 4.;
	Error = FRotator::NormalizeAxis(Error);
	const int32 Way = Error > 0. ? 1 : -1;
	if (Now != 0 && Way == Now && FMath::Abs(Error) > DegreesNextFrame * .5) return Now;
	return FMath::Abs(Error) > FMath::Max(StartDegrees, DegreesNextFrame * .5) ? Way : 0;
}

const FMark* NearestMark(TConstArrayView<FMark> Marks, int32 Frame)
{
	const FMark* Best = nullptr;
	for (const FMark& Mark : Marks) if (!Best || FMath::Abs(Mark.Frame - Frame) < FMath::Abs(Best->Frame - Frame)) Best = &Mark;
	return Best;
}

double AtRank(TArray<float>& Values, double Share)
{
	if (Values.IsEmpty()) return 0.;
	Values.Sort();
	return Values[FMath::Clamp(FMath::CeilToInt32(Share * Values.Num()) - 1, 0, Values.Num() - 1)];
}

FNumbers Measure(TConstArrayView<FFrameTimes> Frames, TFunctionRef<bool(const FFrameTimes&)> Take, int32 Worst)
{
	FNumbers Out;
	TArray<float> Ms, Game, Render, Gpu;
	for (int32 I = 0; I < Frames.Num(); ++I)
	{
		const FFrameTimes& Frame = Frames[I];
		if (!Take(Frame)) continue;
		if (Frame.Kind == EFrame::Loading)
		{
			++Out.LoadingFrames;
			Out.LoadingSeconds += Frame.Ms / 1000.;
			continue;
		}
		Ms.Add(Frame.Ms);
		Game.Add(Frame.Game);
		Render.Add(Frame.Render);
		Gpu.Add(Frame.Gpu);
		Out.Seconds += Frame.Ms / 1000.;
		Out.Over20 += Frame.Ms > 20.f;
		Out.Over50 += Frame.Ms > 50.f;
		Out.WorstFrames.Add(I);
	}
	Out.Frames = Ms.Num();
	Out.Median = AtRank(Ms, .5);
	Out.P99 = AtRank(Ms, .99);
	Out.P999 = AtRank(Ms, .999);
	Out.Worst = Ms.IsEmpty() ? 0. : Ms.Last();
	for (const float Value : Ms) Out.OverTwice += Value > 2. * Out.Median;
	Out.MedianGame = AtRank(Game, .5);
	Out.MedianRender = AtRank(Render, .5);
	Out.MedianGpu = AtRank(Gpu, .5);
	Out.WorstFrames.StableSort([&](int32 A, int32 B) { return Frames[A].Ms > Frames[B].Ms; });
	if (Out.WorstFrames.Num() > Worst) Out.WorstFrames.SetNum(Worst);
	return Out;
}
}
