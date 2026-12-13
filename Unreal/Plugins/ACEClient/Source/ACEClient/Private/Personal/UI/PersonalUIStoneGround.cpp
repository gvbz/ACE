#include "Personal/UI/PersonalUIStoneGround.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace PersonalUIStoneGround
{
int32 Paint(FSlateWindowElementList& Out, int32 LayerId, const FGeometry& Geometry, const FIntRect& Rect, FIntPoint Origin, float Alpha)
{
	const float A = FMath::Clamp(Alpha, 0.f, 1.f);
	if (Rect.Width() <= 0 || Rect.Height() <= 0 || A <= 0.f)
	{
		return LayerId + 4;
	}
	const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	auto Px = [&Geometry](int32 X, int32 Y, int32 W, int32 H) { return PersonalUIPaint::Px(Geometry, float(X), float(Y), float(W), float(H)); };
	const FPaintGeometry Box = Px(Rect.Min.X, Rect.Min.Y, Rect.Width(), Rect.Height());
	// 1. The ground color.
	FSlateDrawElement::MakeBox(Out, LayerId, Box, White, ESlateDrawEffect::None, PersonalUIInterfaceLook::GroundColor().CopyWithNewOpacity(A));
	// 2, 3. Stone, then grain, tiled from the origin: each box starts a whole number of tiles at or before the rectangle's top left,
	//       on the origin's grid, and is cut at the rectangle.
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const FLinearColor TileTint(1.f, 1.f, 1.f, A);
	Out.PushClip(FSlateClippingZone(Box));
	int32 Layer = LayerId + 1;
	for (const TCHAR* Tile : {TEXT("tile_stone"), TEXT("tile_grain")})
	{
		const FSlateBrush* Brush = Style.GetBrush(Tile);
		const int32 TileW = FMath::Max(1, FMath::RoundToInt(Brush->ImageSize.X));
		const int32 TileH = FMath::Max(1, FMath::RoundToInt(Brush->ImageSize.Y));
		const int32 X = Origin.X + FMath::FloorToInt(float(Rect.Min.X - Origin.X) / TileW) * TileW;
		const int32 Y = Origin.Y + FMath::FloorToInt(float(Rect.Min.Y - Origin.Y) / TileH) * TileH;
		FSlateDrawElement::MakeBox(Out, Layer++, Px(X, Y, Rect.Max.X - X, Rect.Max.Y - Y), Brush, ESlateDrawEffect::None, TileTint);
	}
	Out.PopClip();
	// 4. The even shade.
	FSlateDrawElement::MakeBox(Out, LayerId + 3, Box, White, ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, Shade * A));
	return LayerId + 4;
}
}
