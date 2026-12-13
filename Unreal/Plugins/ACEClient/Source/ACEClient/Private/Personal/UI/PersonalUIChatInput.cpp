// New interface, own chat windows: the own inputs and sending (PersonalUIChat.h).
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIChatEntry.h"
#include "Personal/UI/PersonalUIChatScroll.h"
#include "Personal/UI/PersonalUIChatTarget.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Framework/Application/SlateApplication.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

namespace PersonalUIChatInputData
{
	/** One input per chat window, each with its own history (his chat entry's). */
	struct FState
	{
		TStrongObjectPtr<UPersonalChatEntry> Entry[PersonalUIChat::NumWindows];
		TWeakObjectPtr<UACEUIGameplayBinder> EntryBinder[PersonalUIChat::NumWindows];
		int32 LineHeightPx = 0;
		int32 LineStep = 0;
		/** The window whose input had the keyboard last. */
		int32 LastUsed = 0;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	bool IsWindow(int32 Window)
	{
		return Window >= 0 && Window < PersonalUIChat::NumWindows;
	}

	UACEUIGameplayBinder* Binder()
	{
		const PersonalUIChat::FSource& S = PersonalUIChat::Source();
		return S.Binder ? S.Binder() : nullptr;
	}
}

namespace PersonalUIChat
{
UPersonalChatEntry* Input(int32 Window)
{
	using namespace PersonalUIChatInputData;
	if (!IsWindow(Window))
	{
		return nullptr;
	}
	FState& S = State();
	UACEUIGameplayBinder* B = Binder();
	TStrongObjectPtr<UPersonalChatEntry>& Entry = S.Entry[Window];
	if (!Entry.IsValid())
	{
		Entry.Reset(NewObject<UPersonalChatEntry>(GetTransientPackage()));
		Entry->Setup(B, Window);
		S.EntryBinder[Window] = B;
		if (S.LineHeightPx > 0)
		{
			Entry->SetLineHeightPx(S.LineHeightPx, S.LineStep);
		}
	}
	else if (B && S.EntryBinder[Window].Get() != B)
	{
		// Another binder (the world entered again): his reply expansion reads the new one. The history stays.
		Entry->InitializeChat(B);
		S.EntryBinder[Window] = B;
	}
	return Entry.Get();
}

void AttachInput(const TSharedRef<SPersonalUIChatBody>& InBody)
{
	const int32 Window = InBody->GetWindow();
	UPersonalChatEntry* Entry = Input(Window);
	if (const TSharedPtr<SPersonalUIChatInputBox> Box = InBody->GetInputBox(); Box && Entry)
	{
		Box->SetEntry(Entry->TakeWidget());
	}
	// A press on another window or on the world takes the keyboard from the input, as a press outside his entry does.
	const TWeakPtr<SPersonalUIChatBody> Weak = InBody;
	PersonalUIControls::AddPressListener(InBody, [Weak, Window](FVector2D Absolute)
	{
		const TSharedPtr<SPersonalUIChatBody> B = Weak.Pin();
		if (Window == 0)
		{
			// The Chat box's lists: a press on the box while a list is open only closes it (asked before the list's anchor closes it).
			PersonalUIChatTarget::NotePress(Absolute);
		}
		if (B && IsInputFocused(Window) && !B->GetPaintSpaceGeometry().IsUnderLocation(Absolute))
		{
			LeaveInput(TEXT("a press outside"), Window);
		}
	});
}

void SetInputLineHeight(int32 LineHeightPx, int32 Step)
{
	using namespace PersonalUIChatInputData;
	FState& S = State();
	if (S.LineHeightPx == LineHeightPx && S.LineStep == Step)
	{
		return;
	}
	S.LineHeightPx = LineHeightPx;
	S.LineStep = Step;
	for (const TStrongObjectPtr<UPersonalChatEntry>& Entry : S.Entry)
	{
		if (Entry.IsValid() && LineHeightPx > 0)
		{
			Entry->SetLineHeightPx(LineHeightPx, Step);
		}
	}
}

bool IsInputFocused(int32 Window)
{
	using namespace PersonalUIChatInputData;
	const UPersonalChatEntry* Entry = IsWindow(Window) ? State().Entry[Window].Get() : nullptr;
	return Entry && Entry->IsFocused();
}

void FocusInput(const TCHAR* Why, int32 Window)
{
	if (Window == 0 && IsMinimized())
	{
		// Anything that asks for the main input brings the windows back (Begin chat, Toggle Chat Entry, Send Tell).
		SetMinimized(false, Why);
	}
	if (!HasInput(Window) || !IsWindowShown(Window))
	{
		return;
	}
	// Every way to an input comes through here (a press on it, a key, a tell): this window's input is the one used last.
	PersonalUIChatInputData::State().LastUsed = Window;
	UPersonalChatEntry* Entry = Input(Window);
	const TSharedPtr<SWidget> Editable = Entry ? Entry->Editable() : nullptr;
	if (!Editable || !FSlateApplication::IsInitialized() || Entry->IsFocused())
	{
		return;
	}
	FSlateApplication::Get().SetKeyboardFocus(Editable, EFocusCause::SetDirectly);
	Log(FString::Printf(TEXT("input %d has the keyboard (%s)"), Window, Why));
}

int32 LastUsedInput()
{
	const int32 Window = PersonalUIChatInputData::State().LastUsed;
	return PersonalUIChatInputData::IsWindow(Window) && HasInput(Window) && IsWindowShown(Window) ? Window : 0;
}

void LeaveInput(const TCHAR* Why, int32 Window)
{
	if (!IsInputFocused(Window) || !FSlateApplication::IsInitialized())
	{
		return;
	}
	// As his ClearChatEntryFocus: the keyboard goes back to the game's viewport.
	FSlateApplication& Slate = FSlateApplication::Get();
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	Slate.SetAllUserFocusToGameViewport();
	Log(FString::Printf(TEXT("input %d gave up the keyboard (%s)"), Window, Why));
}

FString InputText(int32 Window)
{
	using namespace PersonalUIChatInputData;
	const UPersonalChatEntry* Entry = IsWindow(Window) ? State().Entry[Window].Get() : nullptr;
	return Entry ? Entry->GetText().ToString() : FString();
}

void SetInputText(const FString& Text, int32 Window)
{
	if (UPersonalChatEntry* Entry = Input(Window))
	{
		Entry->SetChatText(Text);
	}
}

void StartTell(const FString& Text, int32 Window)
{
	// As his StartTell: the text in the input, the caret after it, and the keyboard.
	SetInputText(Text, Window);
	FocusInput(TEXT("tell"), Window);
}

bool SendFromInput(const TCHAR* Why, int32 Window)
{
	UPersonalChatEntry* Entry = Input(Window);
	UACEUIGameplayBinder* B = PersonalUIChatInputData::Binder();
	if (!Entry || !B)
	{
		return false;
	}
	const FString Text = Entry->GetText().ToString();
	if (!FPersonalNewInterface::SendChat(B, Text, Window))
	{
		return false;
	}
	// As the VR chat after his TrySendChatFromEntry: the line in the own history, the input cleared. A bare /r, /mr or /pr left its
	// prefill in his entry of that window: it is moved into the own input.
	const FString Line = Text.TrimStartAndEnd();
	if (!Line.IsEmpty())
	{
		Entry->RememberSubmitted(Line);
	}
	const FString Prefill = FPersonalNewInterface::TakeChatPrefill(B, Window);
	Entry->SetChatText(Prefill);
	Scroll(Window).ToEnd();
	// After a send the keyboard stays or leaves by his stay-in-chat option; with a prefill it stays, as his refocus does.
	const bool bStay = !Prefill.IsEmpty() || FPersonalNewInterface::StaysInChat(B);
	Log(FString::Printf(TEXT("sent from window %d (%s): %d characters%s; the keyboard %s"), Window, Why, Line.Len(), Prefill.IsEmpty() ? TEXT("") : TEXT(", prefill moved over"), bStay ? TEXT("stays") : TEXT("leaves")));
	if (bStay)
	{
		FocusInput(TEXT("stay in chat"), Window);
	}
	else
	{
		LeaveInput(TEXT("sent"), Window);
	}
	return true;
}

void SenderClicked(const FString& Sender, int32 Window)
{
	// A chat window whose input is hidden has nowhere to write: the tell starts in the main window's input.
	StartTell(FString::Printf(TEXT("@tell %s, "), *Sender), HasInput(Window) ? Window : 0);
}

void SendClicked(int32 Window)
{
	SendFromInput(TEXT("Send"), Window);
}

void InputBoxPressed(int32 Window)
{
	FocusInput(TEXT("a press on the input"), Window);
}

void ResetInputForTests()
{
	using namespace PersonalUIChatInputData;
	FState& S = State();
	for (TStrongObjectPtr<UPersonalChatEntry>& Entry : S.Entry)
	{
		if (Entry.IsValid())
		{
			Entry->ReleaseSlateResources(true);
		}
	}
	S = FState();
}
}
