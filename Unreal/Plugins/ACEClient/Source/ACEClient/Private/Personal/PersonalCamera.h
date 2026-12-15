#pragma once

#include "CoreMinimal.h"

class AACEPlayerController;
class USpringArmComponent;

/** Camera preferences: remembered zoom, adjustable height, optional free zoom and saved pitch. */
namespace PersonalCamera
{
	/** With Free Camera Restriction on: same zoom-out limit at every angle. Retail allows 450 only straight above. */
	constexpr float MaxDistanceAc = 450.f;
	constexpr float MinDistanceAc = 0.5f;
	constexpr float MinPitch = -89.f;
	constexpr float MaxPitch = 20.f;
	/** Seconds the camera must stay unchanged before its position is saved. */
	constexpr float SaveDelaySeconds = 1.f;

	/** Option rows (check boxes, off by default). */
	constexpr const TCHAR* SaveKey = TEXT("PersonalCameraSave");
	constexpr const TCHAR* FreeKey = TEXT("PersonalCameraFree");

	/** Save Camera Position: also keep pitch between sessions. Zoom is always saved. */
	bool SavePosition();
	/** Free Camera Restriction: one zoom-out limit at every angle. */
	bool FreeZoom();

	/** Orbit pivot height above the feet, in AC units. First person keeps retail's height. */
	float PivotHeightAc(bool bInHead);

	/** Zoom-out limit: 450 units with Free Camera Restriction, else retail's limit for this angle. */
	float MaxArmLength(const FRotator& Rotation, float ScaleCm);

	/** Apply saved zoom after the login reset, and pitch when Save Camera Position is on. */
	void Restore(USpringArmComponent* Boom, float& UserArmLength, float ScaleCm);

	/** Save the requested distance after input settles; optionally save pitch too. */
	void Update(const USpringArmComponent* Boom, float UserArmLength, float ScaleCm, bool bSpecialView, float DeltaSeconds);

	/** The world's "over UI" for the camera buttons (UpdateMouseLook). Behind a new-interface ConfirmWindow: PersonalUIModalCamera::OverUI. */
	bool OverUIForMouseLook(bool bOverUI, const AACEPlayerController* PC);

	/** The left press PollObjectClick acts on, and the run forward with both buttons, with the new interface: PersonalUIMouseLook::LeftPress. */
	bool LeftPressForMouseLook(const AACEPlayerController* PC, bool bLeftPressed, bool bMouseLookActive, bool bInstantMouseLookHeld, bool& bMouseForwardActive);

	/** The "over UI" that stops the wheel zoom (ApplyCameraWheelZoom). With the new interface: PersonalUIWheel::OverUIForZoom. */
	bool OverUIForWheelZoom(bool bOverUI);

	/**
	 * Interface v179 fixes (gvbz, 2026-12-10): UpdateDesktopWorldView's SetDesktopWorldViewEnabled. His v171 3D view resize (the SmartBox
	 * and its resize bars, the inset world view) is off while the new interface is applied: bGameplay, and false then. The world view
	 * fills the screen, no bars, no edge drag; his stored view size is not written while it is off (SaveFloatyLayout skips it).
	 */
	bool DesktopWorldView(bool bGameplay);

	/**
	 * The world hover name (PollObjectHover). With the new interface: PersonalUIHud::TakeHoverName (the own one-line tooltip, none with
	 * Display 3D Tooltips off); true then, and retail's tooltip stays hidden. Defined in PersonalUIHudRetail.cpp.
	 */
	bool HoverName(const AACEPlayerController* PC, const FString& Name, FVector2D CursorPixels);

	/** Commit pending changes before logout/shutdown, even during the save delay. */
	void Flush();
}
