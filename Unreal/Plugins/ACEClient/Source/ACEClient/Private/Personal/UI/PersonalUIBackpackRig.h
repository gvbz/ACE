#pragma once

#include "CoreMinimal.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class UTextureRenderTarget2D;
class USceneCaptureComponent2D;
class UWorld;
struct FACEWorldObject;

/**
 * New interface, stage D2 (from gvbz's check, 2026-11-26): the Backpack page's character model.
 * - Lit as the client's retail paper doll (UACEUIGameplayBinder::EnsurePaperDollPreviewRig and RefreshPaperDollPreview): the
 *   parts with their own materials, the rig's point light, the same capture settings, drawn the same way (the client's capture
 *   image: premultiplied, the opacity inverted).
 * - Facing front, posed in the inventory's pose (ResolvePaperDollAnimation).
 * - The camera is fitted to the posed figure: it fills the model box from head to feet with MarginCss above and below, centered
 *   both ways, for every heritage and size; farther back only if the figure would be wider than the box.
 */
namespace PersonalUIBackpackRig
{
	/** The picture: the model box (190 by 245 css px) at twice its size. */
	inline constexpr int32 TargetW = 380;
	inline constexpr int32 TargetH = 490;
	inline constexpr float BoxHeightCss = 245.f;
	/** The margin above the head and below the feet. */
	inline constexpr float MarginCss = 8.f;
	/** The retail creature camera's field of view (CreatureMode's 45 degrees, vertical). */
	inline constexpr float VerticalFovDegrees = 45.f;

	struct FFit
	{
		bool bValid = false;
		/** The camera's place; it looks along +Y with no tilt. */
		FVector Camera = FVector::ZeroVector;
		/** The figure was wider than the box at its height: the camera is farther back, the height not filled. */
		bool bWidthLimited = false;
	};

	/**
	 * A camera looking along +Y at which the points fill the picture's height less MarginShare of it at the top and at the
	 * bottom (and the same margin in pixels at the sides), centered both ways. Aspect: the picture's width over its height.
	 */
	FFit FitCamera(TConstArrayView<FVector> Points, float Aspect, float MarginShare);

	/** The posed figure's points in world space: every shown part's vertices (the corners of its bounds when it has none). */
	void FigurePoints(AActor* Actor, TArray<FVector>& Out);

	/**
	 * The rig: an actor far from the playfield with the character, the retail paper doll's light and a scene capture. Its owner
	 * calls Release (no destructor: the page's rig lives in a static, past the object system at exit).
	 */
	class FRig
	{
	public:
		bool IsIn(UWorld* World) const;
		bool Ensure(UWorld* World);
		/** Puts a character on the rig in the given pose, facing front, fits the camera and captures. False if it cannot. */
		bool Apply(const FACEWorldObject& Object, uint32 PoseAnimation);
		void CaptureAgain();
		void Release();

		/**
		 * Dragging on the model (2026-12-03): the capture camera's ray through a point of the picture (UV: 0 to 1 across and down),
		 * in world space, from the capture's own place, turn and horizontal field of view at the picture's aspect. False with no fit.
		 */
		bool RayAt(FVector2D UV, FVector& OutOrigin, FVector& OutDir) const;
		/** The Setup part of the figure under a point of the picture; INDEX_NONE: none. Its time and triangles go to PersonalUIBackpackPick::LastCost. */
		int32 PartAt(FVector2D UV) const;

		UTextureRenderTarget2D* GetTarget() const { return Target.Get(); }
		AActor* GetActor() const { return Actor.Get(); }
		const FFit& GetFit() const { return Fit; }

	private:
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<USceneCaptureComponent2D> CaptureComponent;
		TStrongObjectPtr<UTextureRenderTarget2D> Target;
		FFit Fit;
	};
}
