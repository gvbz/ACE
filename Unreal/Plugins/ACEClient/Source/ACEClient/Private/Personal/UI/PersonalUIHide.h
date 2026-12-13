#pragma once

#include "CoreMinimal.h"
#include "Input/Events.h"

class AACEPlayerController;
class APlayerController;
class SWidget;

/**
 * New interface, Hide UI (gvbz, 2026-12-08; plan Hide_UI_Plan.md): the key command Hide UI (Keybinds group UI, after Find Target; Alt+X
 * in the new set, none in the retail set) hides everything drawn over the world for clean screenshots; a press of the same command shows
 * it again. It is the new interface's one hide command: his Show / Hide Interface is a removed command there (PersonalUIKeybinds).
 *
 * - It uses the client's own hidden interface (AACEPlayerController::SetDesktopInterfaceHidden, the public call behind his Show / Hide
 *   Interface): the retail canvas, his plugin windows and world plates, his hover tooltip and frame rate are hidden by it, and the
 *   new interface's two layers already follow it (PersonalUIWorldGate). Nothing is closed and no widget is built: the layers are
 *   collapsed, so they are neither drawn nor hit.
 * - This file adds the new interface's rules: only with the new interface on; ended on hiding as by Escape (a drag, a pending use, an
 *   open menu or list box, an input with the keyboard, its text kept); the Plugin Manager panel (his, not gated by his flag) hidden and
 *   shown again; while hidden, the keys that would open, close or change a window, Enter, the chat keys and Escape do nothing, while the
 *   Shortcut and Auxiliary Menus' slot and page keys and every movement, combat, targeting and camera key act. Shown after a login and
 *   at every switch of the new interface. Not kept.
 */
namespace PersonalUIHide
{
	/** The Keybinds entry (group UI, after Find Target, Alt+X in the new set): its name and its command id. */
	inline const TCHAR* const KeyLabel = TEXT("Hide UI");
	inline const TCHAR* const KeyCommand = TEXT("personal.HideUI");

	/** The controller whose interface is hidden (the new interface's subsystem sets it every frame). */
	void SetController(AACEPlayerController* PC);
	/** True while the new interface is on and its interface is hidden. */
	bool IsHidden();
	/** A press of Hide UI: hides, or shows again. Nothing with the new interface off. */
	void Toggle(const TCHAR* Source);
	/** Shows the interface if it is hidden (a login, a switch of the new interface). */
	void Show(const TCHAR* Source);

	/** Once a frame: a change made elsewhere (his Show / Hide Interface key) gets the same endings. */
	void Tick();

	/** The key poll (PersonalNewInterfaceKeys::Poll): Hide UI's press. True when it was pressed. */
	bool PollKey(APlayerController* PC);
	/**
	 * The new interface's input processor, before anything else: while hidden, a key press that would open, close or change a window,
	 * the chat keys and Escape are eaten, so nothing of the game or the interface sees them. Hide UI, the Shortcut Menu's slot and page
	 * keys and the Auxiliary Menu's keys never are.
	 */
	bool EatsKey(const FKeyEvent& Event);
	/** The question windows open, as the press rule counts them: none while hidden (a hidden window takes no press). */
	int32 CountModals(int32 Open);

	// --- Tests ---------------------------------------------------------------------------------------------------------------------
	/** The commands whose keys do nothing while hidden (tests read the list). */
	TArray<FKey> BlockedCommands();
	/** Tests: the hidden state read and set here in place of the controller's (unset: the controller's). */
	void SetStateForTests(TFunction<bool()> Get, TFunction<void(bool)> Set);
	/** Tests: what the last hiding ended ("drags", "use", "popups", "focus", "plugin manager"), in that order. */
	TArray<FString> EndedForTests();
	/** Tests: the commands matched by a chord while hidden, in place of the controller's bindings. */
	bool EatsChordForTests(const struct FInputChord& Chord);
	FString Describe();
}
