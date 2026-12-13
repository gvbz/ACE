// Own chat windows: what the own window reads and calls in the binder, through its friend line (PersonalNewInterface.h).
#include "Personal/UI/PersonalNewInterface.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "HAL/PlatformTime.h"
#include "UI/ACEChatEntry.h"
#include "UI/ACEUIGameplayBinder.h"

uint64 FPersonalNewInterface::ChatRevision(const UACEUIGameplayBinder* Binder)
{
	return Binder ? Binder->ChatDisplayRevision : 0;
}

TConstArrayView<FACEChatDisplayLine> FPersonalNewInterface::ChatLines(const UACEUIGameplayBinder* Binder, int32 Window)
{
	if (!Binder || Window < 0 || Window >= UE_ARRAY_COUNT(Binder->ChatDisplayLines))
	{
		return TConstArrayView<FACEChatDisplayLine>();
	}
	return Binder->ChatDisplayLines[Window];
}

int32 FPersonalNewInterface::ChatLineCap()
{
	return UACEUIGameplayBinder::MaxChatLines;
}

int32 FPersonalNewInterface::ChatChannel(const UACEUIGameplayBinder* Binder)
{
	return Binder ? Binder->ChatSendChannel : 0;
}

void FPersonalNewInterface::SetChatChannel(UACEUIGameplayBinder* Binder, int32 Channel)
{
	if (Binder)
	{
		Binder->SetChatSendChannel(Channel);
	}
}

FString FPersonalNewInterface::ChatChannelCaption(int32 Channel)
{
	return UACEUIGameplayBinder::ChatSendChannelLabel(Channel);
}

bool FPersonalNewInterface::SendChat(UACEUIGameplayBinder* Binder, const FString& Text, int32 Window)
{
	if (!Binder)
	{
		return false;
	}
	UEditableTextBox* Entry = Binder->GetChatEntryWidget(Window);
	if (UACEChatEntry* His = Cast<UACEChatEntry>(Entry))
	{
		His->SetChatText(FString());
	}
	else if (Entry)
	{
		Entry->SetText(FText::GetEmpty());
	}
	const bool bTaken = Binder->TrySendChatFromEntry(&Text, Window);
	// His focus handoff is for his own entry, which is hidden: the own input keeps or leaves the keyboard itself.
	Binder->CancelPendingChatRefocus();
	return bTaken;
}

FString FPersonalNewInterface::TakeChatPrefill(UACEUIGameplayBinder* Binder, int32 Window)
{
	UEditableTextBox* Entry = Binder ? Binder->GetChatEntryWidget(Window) : nullptr;
	if (!Entry)
	{
		return FString();
	}
	const FString Text = Entry->GetText().ToString();
	if (!Text.IsEmpty())
	{
		if (UACEChatEntry* His = Cast<UACEChatEntry>(Entry))
		{
			His->SetChatText(FString());
		}
		else
		{
			Entry->SetText(FText::GetEmpty());
		}
	}
	return Text;
}

int32 FPersonalNewInterface::ChatSourceWindowForTests(const UACEUIGameplayBinder* Binder)
{
	return Binder ? Binder->ChatSourceWindow : INDEX_NONE;
}

void FPersonalNewInterface::ToggleRetailChatWindowForTests(UACEUIGameplayBinder* Binder, int32 Window)
{
	if (Binder)
	{
		Binder->HandleNamedClick(FString::Printf(TEXT("FloatingChat%d"), Window));
	}
}

FString FPersonalNewInterface::ChatWindowTitle(const UACEUIGameplayBinder* Binder, int32 Window)
{
	return Binder && Binder->FloatyChatTitles.IsValidIndex(Window - 1) ? Binder->FloatyChatTitles[Window - 1] : FString();
}

UACEClientSubsystem* FPersonalNewInterface::ChatClient(const UACEUIGameplayBinder* Binder)
{
	return Binder ? Binder->Client.Get() : nullptr;
}

bool FPersonalNewInterface::StaysInChat(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->Client && (Binder->Client->GetCharacterOptions1() & 0x00000800u) != 0;
}

void FPersonalNewInterface::SetLastTellSenderForTests(FACESession& Session, int32 Guid, const FString& Name)
{
	Session.LastTellSenderGuid = Guid;
	Session.LastTellSenderName = Name;
}

void FPersonalNewInterface::SetCharacterOptions1ForTests(FACESession& Session, uint32 Options)
{
	Session.CharacterOptions1 = Options;
}

int32 FPersonalNewInterface::RetailChatLogRowsForTests(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->ChatLog ? Binder->ChatLog->GetChildrenCount() : 0;
}

double FPersonalNewInterface::RetailChatLogPrepassForTests(UACEUIGameplayBinder* Binder)
{
	if (!Binder || !Binder->ChatLog)
	{
		return 0.0;
	}
	const double Start = FPlatformTime::Seconds();
	Binder->ChatLog->ForceLayoutPrepass();
	return FPlatformTime::Seconds() - Start;
}
