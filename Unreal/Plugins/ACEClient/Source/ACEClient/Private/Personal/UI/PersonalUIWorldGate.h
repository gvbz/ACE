#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"
#include "Layout/Visibility.h"

class SConstraintCanvas;

/**
 * New interface (gvbz, 2026-11-30): every own window and piece on screen is hidden as soon as the character leaves the world (a
 * logout, a quit, a lost connection) and shown again when a character is in the world. The layers that hold them (the window
 * layer and the modal layer, PersonalNewInterfaceSubsystem) read the session's state at every paint, so the frame that shows
 * character selection never shows them, also when that frame is the last one before the client closes (a quit from the world,
 * where the layers were removed only at the next tick and stayed drawn over character selection while the client closed).
 */
namespace PersonalUIWorldGate
{
	/** Shown only in the world (and not with the desktop interface hidden). */
	EVisibility LayerVisibility(EACESessionState State, bool bDesktopHidden);
	/** A layer for the pieces: a canvas that takes no click where it is empty, shown as LayerVisibility says from these sources. */
	TSharedRef<SConstraintCanvas> MakeLayer(const TCHAR* Tag, TFunction<EACESessionState()> State, TFunction<bool()> DesktopHidden);
}
