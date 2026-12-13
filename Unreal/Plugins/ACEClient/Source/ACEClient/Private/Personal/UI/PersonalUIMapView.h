#pragma once

#include "CoreMinimal.h"

struct FACEPosition;

/**
 * New interface, the map source (map build 1, 2026-12-04): a view of the map. The Map page and the Compass each hold one.
 * Map units are Waypoint's (ACEWaypoint::Coordinates): X east, Y north, one unit 240 m, the world from -101.95 to 102.05.
 */
struct FPersonalUIMapView
{
	/** The map point at the view's middle. */
	FVector2D Center = FVector2D::ZeroVector;
	/** Physical pixels per map unit. */
	double PixelsPerUnit = 1.0;
	/** The compass heading that points up, in degrees clockwise from north. 0 is north up. */
	double AngleDeg = 0.0;
	/** Size in physical pixels. */
	FIntPoint Size = FIntPoint::ZeroValue;

	bool operator==(const FPersonalUIMapView& Other) const
	{
		return Center == Other.Center && PixelsPerUnit == Other.PixelsPerUnit && AngleDeg == Other.AngleDeg && Size == Other.Size;
	}
	bool operator!=(const FPersonalUIMapView& Other) const { return !(*this == Other); }
};

/** The view's math. Every map unit comes from Waypoint's own functions (ACEWaypoint::Coordinates, ToMap, FromMap, FACEWaypointTiles::Bounds). */
namespace PersonalUIMap
{
	/** The whole world in map units (-101.95 to 102.05 on both axes). */
	FBox2D World();
	/** A position's map point. */
	FVector2D MapOf(const FACEPosition& Position);
	/** Map units per meter (1 / 240), read from Waypoint's function. */
	double UnitsPerMeter();
	/** Pixels per map unit that put this many meters across this many pixels. */
	double PixelsPerUnitFor(double MetersAcross, int32 Pixels);

	/** The map direction that points up in the view (north at angle 0). */
	FVector2D Up(const FPersonalUIMapView& View);
	/** A map point's pixel in the view, from the view's top left. */
	FVector2D ToPixel(const FPersonalUIMapView& View, FVector2D Map);
	/** The map point under a pixel of the view. */
	FVector2D ToMap(const FPersonalUIMapView& View, FVector2D Pixel);

	/** Keeps the center inside the world. */
	void ClampCenter(FPersonalUIMapView& View);
	/** Moves the map by pixels (a drag: the map follows the pointer). */
	void Pan(FPersonalUIMapView& View, FVector2D PixelDelta);
	/**
	 * Zooms by a factor, kept between the two limits. The map point under Pixel stays under it, unless the center would leave the
	 * world.
	 */
	void ZoomAt(FPersonalUIMapView& View, FVector2D Pixel, double Factor, double MinPixelsPerUnit, double MaxPixelsPerUnit);

	/** The map box that holds the whole view rectangle, at any angle. */
	FBox2D VisibleBox(const FPersonalUIMapView& View);
	/** The map box that holds the disc inside the view (its diameter the view's smaller side). */
	FBox2D VisibleDiscBox(const FPersonalUIMapView& View);
}
