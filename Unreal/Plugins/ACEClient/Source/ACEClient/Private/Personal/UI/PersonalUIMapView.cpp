#include "Personal/UI/PersonalUIMapView.h"
#include "ACETypes.h"
#include "Mods/ACEWaypoint.h"
#include "Mods/ACEWaypointTiles.h"

namespace PersonalUIMap
{
FBox2D World()
{
	// All 255 landblocks, by Waypoint's tile bounds.
	return FACEWaypointTiles::Bounds(FIntVector(0, 0, 255));
}

FVector2D MapOf(const FACEPosition& Position)
{
	return ACEWaypoint::Coordinates(Position);
}

double UnitsPerMeter()
{
	FACEPosition Origin, OneMeter;
	OneMeter.Location = FVector(1.0, 0.0, 0.0);
	return ACEWaypoint::Coordinates(OneMeter).X - ACEWaypoint::Coordinates(Origin).X;
}

double PixelsPerUnitFor(double MetersAcross, int32 Pixels)
{
	const double Units = MetersAcross * UnitsPerMeter();
	return Units > 0.0 ? double(Pixels) / Units : 1.0;
}

FVector2D Up(const FPersonalUIMapView& View)
{
	const double Radians = FMath::DegreesToRadians(View.AngleDeg);
	return FVector2D(FMath::Sin(Radians), FMath::Cos(Radians));
}

FVector2D ToPixel(const FPersonalUIMapView& View, FVector2D Map)
{
	return FVector2D(View.Size) * 0.5 + ACEWaypoint::ToMap(Map - View.Center, Up(View)) * View.PixelsPerUnit;
}

FVector2D ToMap(const FPersonalUIMapView& View, FVector2D Pixel)
{
	return View.Center + ACEWaypoint::FromMap((Pixel - FVector2D(View.Size) * 0.5) / View.PixelsPerUnit, Up(View));
}

void ClampCenter(FPersonalUIMapView& View)
{
	const FBox2D Bounds = World();
	View.Center.X = FMath::Clamp(View.Center.X, Bounds.Min.X, Bounds.Max.X);
	View.Center.Y = FMath::Clamp(View.Center.Y, Bounds.Min.Y, Bounds.Max.Y);
}

void Pan(FPersonalUIMapView& View, FVector2D PixelDelta)
{
	View.Center -= ACEWaypoint::FromMap(PixelDelta / View.PixelsPerUnit, Up(View));
	ClampCenter(View);
}

void ZoomAt(FPersonalUIMapView& View, FVector2D Pixel, double Factor, double MinPixelsPerUnit, double MaxPixelsPerUnit)
{
	const FVector2D Held = ToMap(View, Pixel);
	View.PixelsPerUnit = FMath::Clamp(View.PixelsPerUnit * Factor, MinPixelsPerUnit, MaxPixelsPerUnit);
	View.Center = Held - ACEWaypoint::FromMap((Pixel - FVector2D(View.Size) * 0.5) / View.PixelsPerUnit, Up(View));
	ClampCenter(View);
}

FBox2D VisibleBox(const FPersonalUIMapView& View)
{
	FBox2D Box(ForceInit);
	const FVector2D Size(View.Size);
	for (const FVector2D& Corner : {FVector2D::ZeroVector, FVector2D(Size.X, 0.0), Size, FVector2D(0.0, Size.Y)})
	{
		Box += ToMap(View, Corner);
	}
	return Box;
}

FBox2D VisibleDiscBox(const FPersonalUIMapView& View)
{
	const double Radius = 0.5 * FMath::Min(View.Size.X, View.Size.Y) / View.PixelsPerUnit;
	return FBox2D(View.Center - FVector2D(Radius, Radius), View.Center + FVector2D(Radius, Radius));
}
}
