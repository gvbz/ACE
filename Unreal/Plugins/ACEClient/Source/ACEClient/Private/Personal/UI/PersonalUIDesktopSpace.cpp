#include "Personal/UI/PersonalUIDesktopSpace.h"
#include "Types/PaintArgs.h"
#include "Widgets/SWidget.h"

namespace PersonalUIDesktopSpace
{
FSlateRect Rect(const FPaintArgs& Args, const FGeometry& PaintGeometry)
{
	const FVector2D Offset = Args.GetWindowToDesktopTransform();
	return PaintGeometry.GetLayoutBoundingRect().OffsetBy(Offset);
}

FVector2D ToPaint(const FPaintArgs& Args, FVector2D Desktop)
{
	const FVector2D Offset = Args.GetWindowToDesktopTransform();
	return Desktop - Offset;
}

FVector2D OffsetTo(const SWidget& Widget, const FGeometry& Geometry)
{
	const FGeometry& Paint = Widget.GetPaintSpaceGeometry();
	const FVector2D At = FVector2D(Geometry.GetAbsolutePosition());
	const FVector2D PaintAt = FVector2D(Paint.GetAbsolutePosition());
	if (Paint.GetLocalSize().IsNearlyZero() || !At.Equals(PaintAt, 0.5))
	{
		return FVector2D::ZeroVector;
	}
	return PaintAt - FVector2D(Widget.GetTickSpaceGeometry().GetAbsolutePosition());
}

FVector2D Origin(const SWidget& Widget, const FGeometry& Geometry)
{
	return FVector2D(Geometry.GetAbsolutePosition()) - OffsetTo(Widget, Geometry);
}

FVector2D ToLocal(const SWidget& Widget, const FGeometry& Geometry, FVector2D Desktop)
{
	return FVector2D(Geometry.AbsoluteToLocal(Desktop + OffsetTo(Widget, Geometry)));
}
}
