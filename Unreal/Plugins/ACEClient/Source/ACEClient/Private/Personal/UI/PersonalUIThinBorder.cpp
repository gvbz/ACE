// New interface: the thin border with rounded corners of the Interface Scale build (PersonalUIThinBorder.h).
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Brushes/SlateColorBrush.h"
#include "Rendering/DrawElements.h"

namespace PersonalUIThinBorder
{
namespace
{
	const FSlateBrush* White()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	void Fill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, int32 X, int32 Y, int32 W, int32 H, const FLinearColor& Color)
	{
		if (W > 0 && H > 0 && Color.A > 0.f)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), float(W), float(H)), White(), ESlateDrawEffect::None, Color);
		}
	}

	/** A ring T px wide on R, its four corner squares left out when bNoCorners. */
	void Ring(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& R, int32 T, const FLinearColor& Color, int32 Skip)
	{
		const int32 W = R.Width(), H = R.Height();
		Fill(Out, Layer, G, R.Min.X + Skip, R.Min.Y, W - 2 * Skip, T, Color);
		Fill(Out, Layer, G, R.Min.X + Skip, R.Max.Y - T, W - 2 * Skip, T, Color);
		Fill(Out, Layer, G, R.Min.X, R.Min.Y + FMath::Max(Skip, T), T, H - 2 * FMath::Max(Skip, T), Color);
		Fill(Out, Layer, G, R.Max.X - T, R.Min.Y + FMath::Max(Skip, T), T, H - 2 * FMath::Max(Skip, T), Color);
	}
}

FLinearColor Edge()
{
	return FLinearColor(0.f, 0.f, 0.f, .85f);
}

void Paint(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& Outer, int32 Px, bool bEdge)
{
	const FLinearColor Line = PersonalUIPaint::ThinLine();
	const int32 T = FMath::Max(1, Px);
	const FIntRect Inner(Outer.Min + FIntPoint(T), Outer.Max - FIntPoint(T));
	if (T > 1 || Outer.Width() < 6 || Outer.Height() < 6)
	{
		// Square, as before the Interface Scale build.
		if (bEdge)
		{
			Ring(Out, Layer, G, Outer, T, Edge(), 0);
			Ring(Out, Layer, G, Inner, T, Line, 0);
		}
		else
		{
			Ring(Out, Layer, G, Outer, T, Line, 0);
		}
		return;
	}
	// The straight runs: each ring without its 2 x 2 corners.
	const FLinearColor Outermost = bEdge ? Edge() : Line;
	Ring(Out, Layer, G, Outer, 1, Outermost, 2);
	if (bEdge)
	{
		Ring(Out, Layer, G, Inner, 1, Line, 1);
	}
	// The corners, from each outer corner pixel inward.
	const FIntPoint Corners[] = {{Outer.Min.X, Outer.Min.Y}, {Outer.Max.X - 1, Outer.Min.Y}, {Outer.Min.X, Outer.Max.Y - 1}, {Outer.Max.X - 1, Outer.Max.Y - 1}};
	const FIntPoint Inward[] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
	for (int32 I = 0; I < 4; ++I)
	{
		const FIntPoint C = Corners[I], D = Inward[I];
		Fill(Out, Layer, G, C.X, C.Y, 1, 1, Outermost.CopyWithNewOpacity(Outermost.A * CornerOuter));
		Fill(Out, Layer, G, C.X + D.X, C.Y, 1, 1, Outermost.CopyWithNewOpacity(Outermost.A * CornerSide));
		Fill(Out, Layer, G, C.X, C.Y + D.Y, 1, 1, Outermost.CopyWithNewOpacity(Outermost.A * CornerSide));
		if (bEdge)
		{
			Fill(Out, Layer, G, C.X + D.X, C.Y + D.Y, 1, 1, Edge());
			Fill(Out, Layer, G, C.X + D.X, C.Y + D.Y, 1, 1, Line.CopyWithNewOpacity(CornerInnerOverEdge));
		}
		else
		{
			// Over the window's ground, which the caller draws there (inside the line).
			Fill(Out, Layer, G, C.X + D.X, C.Y + D.Y, 1, 1, Line.CopyWithNewOpacity(CornerInnerOverGround));
		}
	}
}
}
