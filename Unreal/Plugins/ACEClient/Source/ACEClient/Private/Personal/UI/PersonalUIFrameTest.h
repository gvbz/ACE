#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIWindowFrame.h"

class SWidget;
class UWorld;

/**
 * New interface, stage C: the four test windows of the window frame (personal.UI.Test Frames), each showing its id and its size:
 * - TestFixed: thin frame, title Fixed, Close only, fixed size.
 * - TestSlots: thin frame, title Slots, Pin and Close, every edge and corner in steps of one 40 css px slot, 4 by 1 to 12 by 12
 *   slots; a grid of empty item slots that reflows.
 * - TestChat: thin frame, no title bar (as chat windows), every edge and corner, at least 240 by 120 css px.
 * - TestFull: full frame, title Full, Pin and Close, the bottom edge only; it does not snap.
 */
namespace PersonalUIFrameTest
{
	TConstArrayView<FPersonalUIWindowSpec> Specs();
	const FPersonalUIWindowSpec* FindSpec(const FString& Id);
	/** A test window's content: its id and size (and TestSlots' grid of slots), live. */
	TSharedRef<SWidget> MakeBody(const FString& Id);
	/** Opens the four on the desk (no game needed: pictures and tests). */
	void OpenOnDesk();

	/** personal.UI.Test Frames: needs the new interface on in the world. */
	bool Open(UWorld* World);
	void Close();
	/** personal.UI.Test Reset: forgets the saved state of the four. */
	void Reset();
	/** personal.UI.Test Pin <id> [0|1]: On -1 toggles. */
	void Pin(const FString& Id, int32 On);
	/** personal.UI.Test Front <id>: as a press on it. */
	void Front(const FString& Id);
	/** personal.UI.Test Move <id> <x> <y>: brings it to the front and puts its top left at x, y css px (kept on screen). */
	void Move(const FString& Id, float XCss, float YCss);
	/** personal.UI.Test PluginManager: opens or closes the Plugin Manager. */
	void TogglePluginManager(UWorld* World);
}
