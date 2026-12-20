#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericApplication.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "PersonalFreeCamera.generated.h"

class AACEPlayerController;
class ACameraActor;
class IInputProcessor;
class UGameInstance;
class UCameraComponent;

/**
 * Free camera, a tool for checking that needs the Development Dashboard: personal.FreeCamera 1|0, and the switch on its Admin tab.
 * An own camera is the view target of the client's controller. The character stays put and stays the load center, so what is
 * loaded, lit, heard and casts does not follow the camera; what is drawn does. W, A, S, D fly it, E and Q go up and down, and so do
 * the mouse's forward and back thumb buttons, which do nothing else while it flies; Shift is four times as fast, the wheel changes
 * the speed, and the mouse turns it with the right button held, up and down inverted with Invert Mouse (personal.FreeCamera.InvertMouse).
 * Over a window the mouse is the window's, and in a text field the keys are the text's. The client's Hide UI key hides and shows the
 * interface, the Development Dashboard with it; so does Hide Interface (personal.FreeCamera.HideInterface). When it ends the interface
 * is as it was at the start. Off at a portal and at log off.
 */
namespace PersonalFreeCamera
{
	/** Meters per second: at the start, and the wheel's range. */
	constexpr float SpeedStart = 20.f, SpeedLow = 2.f, SpeedHigh = 1000.f, WheelFactor = 1.25f, FastFactor = 4.f;
	constexpr float DegreesPerPixel = .15f;
	/** The free camera's component while it is the view, else null. */
	UCameraComponent* Camera(const UWorld* World);
	/** Keys that stay the client's while it flies: Escape, Enter, the function keys, the console's and the modifiers. */
	bool IsClientKey(const FKey& Key);
	/** Up: E and the forward thumb button. Down: Q and the back one. */
	inline bool IsRise(const FKey& Key) { return Key == EKeys::E || Key == EKeys::ThumbMouseButton2; }
	inline bool IsLower(const FKey& Key) { return Key == EKeys::Q || Key == EKeys::ThumbMouseButton; }
	/** Up 1, down -1 or 0 for the keys and buttons held. */
	inline double UpAxis(const TSet<FKey>& Held)
	{
		double Up = 0.;
		for (const FKey& Key : Held) Up += IsRise(Key) ? 1. : IsLower(Key) ? -1. : 0.;
		return FMath::Clamp(Up, -1., 1.);
	}
	/** The pitch after a mouse move of Pixels down the screen: down looks down, inverted down looks up. Clamped to 89 degrees. */
	inline double Pitch(double Pitch, double Pixels, bool bInvert)
	{
		return FMath::Clamp(FRotator::NormalizeAxis(Pitch) + (bInvert ? 1. : -1.) * Pixels * DegreesPerPixel, -89., 89.);
	}
	/** The Development Dashboard is enabled in the client's plugins. */
	bool HasDashboard(const UGameInstance* Game);
}

UCLASS()
class UPersonalFreeCameraSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
	friend class FPersonalFreeCameraTest;
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Starts at the view as it is now. False without a character. */
	bool Start();
	/** Back to the character's camera, unless something else took the view since. */
	void Stop();
	bool IsFlying() const { return Actor != nullptr; }
	ACameraActor* GetActor() const { return Actor; }

	/** From the input preprocessor; true: the event goes no further. The client's Hide UI chord passes. */
	bool OnKey(const FKey& Key, bool bDown, const FModifierKeysState& Modifiers = FModifierKeysState());
	bool OnMouseButton(const FKey& Button, bool bDown, const FVector2D& Cursor);
	bool OnMouseMove(const FVector2D& Cursor);
	bool OnWheel(float Steps);

private:
	/** Why it cannot fly now; empty when it can. */
	FString WhyNot() const;
	bool IsOverUI() const;
	void Fly(float DeltaTime);

	UPROPERTY()
	TObjectPtr<ACameraActor> Actor;
	TSharedPtr<IInputProcessor> Input;
	/** Keys and buttons whose press was taken: their release is taken too. */
	TSet<FKey> Held;
	FVector2D Anchor = FVector2D::ZeroVector;
	bool bLooking = false;
	float Speed = PersonalFreeCamera::SpeedStart;
	/** The interface at the start, put back at the end; the Hide Interface switch as last applied (-1: not yet). */
	bool bInterfaceWasHidden = false;
	int32 HideSeen = -1;
};
