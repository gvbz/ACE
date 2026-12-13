#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Engine/EngineBaseTypes.h"

class APlayerController;
class FSlateApplication;
class FViewport;
class FWidgetPath;
class UGameViewportClient;
struct FPointerEvent;

/**
 * New interface, automation build B thumb keys (gvbz, 2026-12-06): a mouse button that is not the left, right or middle one (the thumb
 * buttons) is never taken by an own window or piece. Pressed or let go over one, it goes to the game as it does over the world, so every
 * action bound to it works there: the new interface's input preprocessor gives the key straight to the game viewport client, as the game
 * viewport does over the world, with no Slate routing (the fix of 2026-12-07: a path built to the viewport widget has no pointer positions,
 * and Slate's pointer routing asserted on it). While an own piece holds the mouse (a held press, a drag), the piece keeps the mouse. When
 * nothing can be delivered (no viewport client, viewport or player controller), the button is left to Slate and one log line says so.
 * The left, right and middle buttons and the wheel are not touched, nor is any button while keys are being bound (a key capture must see it).
 */
namespace PersonalUIThumbButtons
{
	/** A mouse button other than left, right and middle. */
	bool IsThumb(FKey Button);

	enum class ERoute : uint8
	{
		/** Slate routes it as before. */
		Slate,
		/** To the game viewport client as the game viewport gives it over the world (a double click stays a double click). */
		Viewport,
		/** To the game viewport client while an own piece holds the mouse and keeps it (a double click is a press, as Slate makes it). */
		Game,
	};

	/** A path ends in an own window or piece: it runs through a piece's blocker or an own window's frame. */
	bool IsOwnPath(const FWidgetPath& Path);

	/** bCaptor: a widget holds the mouse. bOwn: the path the event would take (the captor's, else the one under the pointer) is own. */
	ERoute RouteOf(FKey Button, bool bCaptor, bool bOwn);

	/** The input preprocessor's press (IE_Pressed), double click (IE_DoubleClick) and release (IE_Released). True: Slate routes it no further. */
	bool Handle(FSlateApplication& App, UGameViewportClient* Client, const FPointerEvent& Event, EInputEvent Kind);

	/** What the delivery needs; a missing piece is null. */
	struct FGameTarget
	{
		UGameViewportClient* Client = nullptr;
		FViewport* Viewport = nullptr;
		APlayerController* Player = nullptr;
	};
	FGameTarget GameTargetOf(UGameViewportClient* Client);

	/** The key to the game viewport client's InputKey (no Slate routing). False, nothing sent and one log line, when a piece is missing. */
	bool Deliver(FSlateApplication& App, const FGameTarget& Target, ERoute Route, const FPointerEvent& Event, EInputEvent Kind);

	/** Tests: where the event would go and its delivery, in place of Slate's and the viewport client's. */
	struct FEnv
	{
		TFunction<void(const FPointerEvent&, bool& bCaptor, bool& bOwn)> Where;
		TFunction<void(ERoute, const FPointerEvent&, EInputEvent)> Deliver;
	};
	void SetEnvForTests(const FEnv* Env);
}
