// New interface, own chat windows: the chat keys (PersonalUIChat.h).
#include "Personal/UI/PersonalUIChat.h"
#include "ACEInputBindings.h"
#include "ACEPlayerController.h"
#include "Framework/Commands/InputChord.h"
#include "Input/Events.h"

namespace PersonalUIChat
{
bool HandleKeyDown(const FKeyEvent& Event)
{
	// Thwargle's Begin chat (Enter and /) and Toggle Chat Entry end in his own entries (FocusChatEntryWindow), which are hidden while the
	// own window shows. The new interface's key pre-processor asks here first: while no text has the keyboard and no key is being bound,
	// the two chords give the keyboard to the own main input and go no further (his controller and his canvas never see them). The
	// character that follows a key (the / of the Begin chat key) then goes to the input, which has the keyboard by then. Minimized, the
	// windows come back first (PersonalUIChat::FocusInput).
	// With the keyboard in an own input the pre-processor lets every key through: Toggle Chat Entry is taken by the input itself
	// (UPersonalChatEntry), Enter sends.
	// Build 2: his keys ToggleFloatingChatWindow1 to 4 (Keybinds) open and close the own chat windows; his own path ends in his windows,
	// which are replaced and stay shut. Minimized, the windows come back and that window opens.
	if (!IsShown() || Event.IsRepeat() || ACEInputBindings::IsEditing() || ACEInputBindings::IsTextEntryFocused())
	{
		return false;
	}
	const FSource& S = Source();
	APlayerController* PC = S.Player ? S.Player() : nullptr;
	if (const AACEPlayerController* Own = Cast<AACEPlayerController>(PC); Own && Own->IsDesktopInterfaceHidden())
	{
		return false;
	}
	const FInputChord Chord(Event.GetKey(), Event.IsShiftDown(), Event.IsControlDown(), Event.IsAltDown(), Event.IsCommandDown());
	if (ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("ToggleChat")), Chord, PC))
	{
		// Map build 2: to the chat window used last, as retail and as his; the main input when that window is closed or has no input.
		FocusInput(TEXT("Toggle Chat Entry"), LastUsedInput());
		return true;
	}
	if (ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("Chat")), Chord, PC))
	{
		FocusInput(TEXT("Begin chat"));
		return true;
	}
	static const TCHAR* const WindowKeys[NumWindows] = {nullptr, TEXT("ToggleFloatingChatWindow1"), TEXT("ToggleFloatingChatWindow2"),
		TEXT("ToggleFloatingChatWindow3"), TEXT("ToggleFloatingChatWindow4")};
	for (int32 W = 1; W < NumWindows; ++W)
	{
		if (!ACEInputBindings::Matches(ACEInputBindings::Action(WindowKeys[W]), Chord, PC))
		{
			continue;
		}
		if (IsMinimized())
		{
			SetMinimized(false, WindowKeys[W]);
			SetWindowOpen(W, true, WindowKeys[W]);
		}
		else
		{
			ToggleWindow(W, WindowKeys[W]);
		}
		return true;
	}
	return false;
}
}
