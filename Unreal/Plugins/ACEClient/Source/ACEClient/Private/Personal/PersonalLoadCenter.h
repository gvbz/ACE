#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PersonalLoadCenter.generated.h"

class APlayerController;

/**
 * Load from player: what is loaded, lit, heard or casts a shadow is measured from the character, always. How things are drawn
 * (detail by size on the screen, the fog, the sky) stays with the camera. Where the engine measures a limit from the view, the
 * camera's distance from the character is added to it. Game thread.
 */
namespace PersonalLoadCenter
{
	/** The character: the pawn's place of the first controller; without a pawn the point passed in, the camera. */
	FVector Location(const UWorld* World, const FVector& Camera);
	/** The same with the first controller's view as the camera. */
	FVector Location(const UWorld* World);
	/** How far the camera is from the character, in Unreal units. 0 without a pawn, and while the view is the portal tunnel's. */
	float CameraDistance(const UWorld* World);

	/** What is added to the engine's limits goes in steps of 10 m, so that they are not set anew in every frame of a zoom. */
	constexpr float StepUnits = 1000.f;
	/** The step after Kept: the nearest one, once the distance is a whole step away from Kept. */
	float NextStep(float Kept, float Distance);
	/** CameraDistance in those steps: 0 until the camera is 10 m away, and never more than 10 m off. */
	float Added(const UWorld* World);

	/** Nearer than this the camera counts as the character's own eyes, and the ears go back to it. */
	constexpr float FirstPersonUnits = 200.f;
	/** Past this the ears go to the character. Between the two they stay where they are, so they do not switch back and forth at the edge. */
	constexpr float ListenerAwayUnits = 300.f;
	/** Whether the ears are at the character, from the camera's distance and where they were. */
	inline bool ListensAtCharacter(bool bWas, float Distance) { return Distance > (bWas ? FirstPersonUnits : ListenerAwayUnits); }
}

/** Keeps the step of PersonalLoadCenter::Added, and the ears at the character with the camera's facing. */
UCLASS()
class UPersonalLoadCenterSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	float Added();

private:
	/** The engine's listener override, only while there is a pawn and the camera is away from it. */
	void UpdateListener();
	void ClearListener();
	float Kept = 0.f;
	/** The controller whose listener is overridden. */
	TWeakObjectPtr<APlayerController> Listening;
};
