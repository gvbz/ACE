#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * New interface, dragging on the model (gvbz, 2026-12-03): the worn item under a point of the Backpack page's character model.
 * - One ray from the rig's capture camera through the point (PersonalUIBackpackRig::FRig::RayAt), tested against the triangles
 *   of the figure's part meshes in world space. No physics trace: the rig's parts have no collision.
 * - The nearest hit gives a Setup part, the part a body region (Thwargle's table from the retail paper doll's part lighting,
 *   UACEUIGameplayBinder's gmPaperDollUI::GetSelectionMaskFromObject, copied here as data), the region's mask the outermost worn
 *   item covering it (Thwargle's FindUpperEquippedItem, through FPersonalNewInterface::UpperWornItem).
 * - Weapons, shields, casters, jewelry, cloak, trinket and ammunition have no region: they are not picked. Bare skin (no worn item
 *   on the region), a part outside the table, or a point beside the figure picks nothing.
 * - Figures whose parts do not match the table (Olthoi, Gear Knight) are not handled separately.
 */
namespace PersonalUIBackpackPick
{
	/** A body region: its mask (clothing and armor bits) and its Setup part numbers (-1: none). */
	struct FRegion
	{
		int64 Mask = 0;
		int32 Parts[4] = {-1, -1, -1, -1};
	};
	/** The nine regions: head, chest, abdomen, upper arms, lower arms, hands, upper legs, lower legs, feet. */
	TConstArrayView<FRegion> Regions();
	/** The region mask of a Setup part; 0 when the part has no region. */
	int64 RegionMaskOfPart(int32 Part);

	/** The ray against one triangle, both sides: the distance along Dir (in units of Dir) when it hits in front of the origin. */
	bool RayHitsTriangle(const FVector& Origin, const FVector& Dir, const FVector& A, const FVector& B, const FVector& C, double& OutT);

	/** What a trace found and what it cost. */
	struct FTrace
	{
		/** The Setup part hit nearest the origin; INDEX_NONE: none. */
		int32 Part = INDEX_NONE;
		double T = 0.0;
		/** The triangles tested (parts whose bounds the ray misses are not opened). */
		int32 TrianglesTested = 0;
		/** Every triangle of the figure's shown parts. */
		int32 TrianglesTotal = 0;
	};
	/** The ray (world space) against every shown part of the character on an actor (its appearance component's part meshes). */
	FTrace TraceFigure(AActor* Actor, const FVector& Origin, const FVector& Dir);

	/**
	 * The worn item under a point of the model's picture (UV: 0 to 1 across and down); 0: none. Asks the actions' environment
	 * (PersonalUIBackpack::Env: ModelPartAt, UpperWorn).
	 */
	int32 ItemAt(FVector2D UV);
	/** The part to region to item step alone (tests): the item for a part through UpperWorn. */
	int32 ItemForPart(int32 Part, const TFunction<int32(int64 Mask)>& UpperWorn);

	/** The last pick in the game (ModelPartAt): its time in seconds and its triangles. */
	struct FPickCost
	{
		double Seconds = 0.0;
		int32 TrianglesTested = 0;
		int32 TrianglesTotal = 0;
		int32 Picks = 0;
	};
	const FPickCost& LastCost();
	void NoteCost(double Seconds, const FTrace& Trace);
}
