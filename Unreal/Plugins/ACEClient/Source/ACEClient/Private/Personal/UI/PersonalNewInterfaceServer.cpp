// New interface, stage G (2026-11-30): the windows the server opens. Retail's own steps for them, read and called through the
// binder's friend line (ACEUIGameplayBinder.h) and the controller's (ACEPlayerController.h, marked new-interface).
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIServerQuestions.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"

int32 FPersonalNewInterface::RetailLootContainer(const UACEUIGameplayBinder* Binder)
{
	return Binder ? Binder->OpenLootContainerGuid : 0;
}

int32 FPersonalNewInterface::RetailLootPack(const UACEUIGameplayBinder* Binder)
{
	if (!Binder || Binder->OpenLootContainerGuid == 0)
	{
		return 0;
	}
	return Binder->OpenLootSelectedPackGuid != 0 ? Binder->OpenLootSelectedPackGuid : Binder->OpenLootContainerGuid;
}

void FPersonalNewInterface::ShowRetailLootPack(UACEUIGameplayBinder* Binder, int32 Pack)
{
	if (!Binder || Binder->OpenLootContainerGuid == 0 || Pack == 0)
	{
		return;
	}
	// As retail's click on a pack slot of its loot window (the binder's pack slot press): the pack shown, its row scrolled to the start.
	Binder->OpenLootSelectedPackGuid = Pack;
	Binder->ExtItemScrollOffset = 0;
	Binder->LastLootOverlayHash = ~uint64(0);
}

void FPersonalNewInterface::CloseRetailLoot(UACEUIGameplayBinder* Binder)
{
	if (Binder && Binder->OpenLootContainerGuid != 0)
	{
		Binder->HideExternalContainer(true);
	}
}

bool FPersonalNewInterface::IsRetailVendorOpen(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->OpenVendorGuid != 0;
}

bool FPersonalNewInterface::IsRetailTradeOpen(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->bTradeOpen;
}

bool FPersonalNewInterface::HideLootOverlays(UACEUIGameplayBinder* Binder)
{
	if (!Binder || !bActive || !IsWindowReplaced(TEXT("RootGameplay_FloatyEnvPanel_Field")))
	{
		return false;
	}
	// The same collapse retail's refresh does with no loot open; its hash forgotten, so the next refresh with the window shown
	// again (the new interface off) draws every slot.
	for (UBorder* B : Binder->ExtItemSlots) { if (B) B->SetVisibility(ESlateVisibility::Collapsed); }
	for (UBorder* B : Binder->ExtItemSlotBgs) { if (B) B->SetVisibility(ESlateVisibility::Collapsed); }
	for (UBorder* B : Binder->ExtItemSlotSelected) { if (B) B->SetVisibility(ESlateVisibility::Collapsed); }
	for (UBorder* B : Binder->ExtPackSlots) { if (B) B->SetVisibility(ESlateVisibility::Collapsed); }
	for (UBorder* B : Binder->ExtPackSlotBgs) { if (B) B->SetVisibility(ESlateVisibility::Collapsed); }
	Binder->bLootOverlaysCollapsed = true;
	Binder->LastLootOverlayHash = ~uint64(0);
	return true;
}

bool FPersonalNewInterface::IsRetailExamineShown(const UACEUIGameplayBinder* Binder)
{
	if (!Binder || !Binder->Manager)
	{
		return false;
	}
	const TSharedPtr<FACEUIElement> Exam = Binder->Manager->FindElementByName(TEXT("RootGameplay_FloatyExamination_Field"));
	return Exam.IsValid() && Exam->bVisible;
}

void FPersonalNewInterface::CloseRetailExamination(UACEUIGameplayBinder* Binder)
{
	if (Binder && IsRetailExamineShown(Binder))
	{
		Binder->ShowExamination(false);
		Binder->RefreshExaminationOverlay();
	}
}

bool FPersonalNewInterface::MouseLookState(const AACEPlayerController* PC, bool& bOutToggled)
{
	bOutToggled = PC && PC->bMouseLookToggled;
	return PC && PC->bMouseLookActive;
}

void FPersonalNewInterface::SetMouseLook(AACEPlayerController* PC, bool bOn, bool bToggled)
{
	if (!PC)
	{
		return;
	}
	// As the controller's own toggle (the mouse look key): the toggle first, then the look on or off (the cursor shown and put back
	// where the look started, or hidden).
	PC->bMouseLookToggled = bToggled;
	if (PC->bMouseLookActive != bOn)
	{
		PC->SetMouseLookActive(bOn);
	}
}

bool FPersonalNewInterface::PendingServerConfirmation(const UACEUIGameplayBinder* Binder, uint32& OutType, uint32& OutContext, FString& OutPrompt)
{
	const TSharedPtr<FACESession> Session = SessionOf(Binder);
	if (!Binder || !Session || Session->GetState() != EACESessionState::InWorld)
	{
		return false;
	}
	const bool bLocal = Binder->PendingAllegianceGuid != 0 || Binder->bHousePaymentConfirm || Binder->bChessQuitConfirm || Binder->PendingChatConfirmation;
	if (!bLocal && Session->GetConfirmations().IsEmpty())
	{
		return false;
	}
	// The same as UACEUIGameplayBinder::RefreshServerConfirmation works the question out.
	OutType = bLocal ? 0 : Session->GetConfirmations()[0].Type;
	OutContext = bLocal ? uint32(Binder->bChessQuitConfirm ? Binder->ChessBoardGuid : (Binder->bHousePaymentConfirm ? Binder->OpenHouseLord : Binder->PendingAllegianceGuid))
		: Session->GetConfirmations()[0].Context;
	const FString ChatPrompt = Binder->PendingChatConfirmation == ACEGameAction::Suicide
		? TEXT("Do you really want to kill your character? You may drop items and accrue a vitae penalty.")
		: Binder->ChatConfirmationStage == 1
		? TEXT("Do you really want to abandon your house? Items on hooks or in storage will stay with the house, and you will lose access to them.")
		: TEXT("Are you absolutely certain you wish to abandon your house? Click Yes only if you are sure.");
	OutPrompt = Binder->PendingChatConfirmation ? ChatPrompt
		: bLocal ? (Binder->bChessQuitConfirm ? FString(TEXT("Are you sure you want to resign this game?")) : (Binder->bHousePaymentConfirm ? Binder->HouseConfirmPrompt : Binder->PendingAllegiancePrompt))
		: Session->GetConfirmations()[0].Prompt;
	return true;
}

void FPersonalNewInterface::AnswerServerConfirmation(UACEUIGameplayBinder* Binder, bool bAccept)
{
	if (!Binder)
	{
		return;
	}
	// Retail's own answer: it reads ServerConfirmType and ServerConfirmContext, which the takeover keeps as retail would.
	uint32 Type = 0, Context = 0;
	FString Prompt;
	if (PendingServerConfirmation(Binder, Type, Context, Prompt))
	{
		Binder->ServerConfirmType = Type;
		Binder->ServerConfirmContext = Context;
	}
	Binder->FinishServerConfirmation(bAccept);
}

bool FPersonalNewInterface::TakeServerConfirmation(UACEUIGameplayBinder* Binder)
{
	if (!Binder || !bActive)
	{
		return false;
	}
	// Retail's box stays hidden; its prompt stays empty, as with no question (RefreshServerPopup waits on the own window instead).
	if (Binder->ServerConfirmRoot)
	{
		Binder->ServerConfirmRoot->bVisible = false;
	}
	for (UTextBlock* Label : Binder->ServerConfirmLabels)
	{
		if (Label)
		{
			Label->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	Binder->ServerConfirmPrompt.Reset();
	PersonalUIServerQuestions::RefreshConfirmation(Binder);
	return true;
}

bool FPersonalNewInterface::TakeManaStoneConfirmation(UACEUIGameplayBinder* Binder, int32 Source, const FACEWorldObject& Target)
{
	if (!Binder || !bActive)
	{
		return false;
	}
	// Retail's state as ShowManaStoneConfirmation sets it (its answer reads it); retail's window is never built.
	Binder->ManaStoneConfirmSource = Source;
	Binder->ManaStoneConfirmTarget = Target.Guid;
	if (Binder->ManaStoneConfirmRoot)
	{
		Binder->ManaStoneConfirmRoot->bVisible = false;
	}
	PersonalUIServerQuestions::AskManaStone(Binder, Source, Target);
	return true;
}

void FPersonalNewInterface::ManaStoneQuestion(const UACEUIGameplayBinder* Binder, int32& OutSource, int32& OutTarget)
{
	OutSource = Binder ? Binder->ManaStoneConfirmSource : 0;
	OutTarget = Binder ? Binder->ManaStoneConfirmTarget : 0;
}

void FPersonalNewInterface::AnswerManaStone(UACEUIGameplayBinder* Binder, bool bAccept)
{
	if (Binder && Binder->ManaStoneConfirmSource)
	{
		Binder->FinishManaStoneConfirmation(bAccept);
	}
}

void FPersonalNewInterface::SetManaStoneQuestionForTests(UACEUIGameplayBinder* Binder, int32 Source, int32 Target)
{
	if (Binder)
	{
		Binder->ManaStoneConfirmSource = Source;
		Binder->ManaStoneConfirmTarget = Target;
	}
}

bool FPersonalNewInterface::TakeServerPopup(UACEUIGameplayBinder* Binder)
{
	if (!Binder || !bActive)
	{
		return false;
	}
	if (Binder->ServerPopupRoot)
	{
		Binder->ServerPopupRoot->bVisible = false;
	}
	for (UTextBlock* Label : Binder->ServerPopupLabels)
	{
		if (Label)
		{
			Label->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	Binder->ServerPopupId = 0;
	Binder->ServerPopupPrompt.Reset();
	PersonalUIServerQuestions::RefreshPopup(Binder);
	return true;
}

/** The marked line in ACEUIGameplayBinder_ServerMessages.cpp (that file has no include of the new interface): RefreshServerPopup's takeover. */
bool PersonalTakeServerPopup(UACEUIGameplayBinder* Binder)
{
	return FPersonalNewInterface::TakeServerPopup(Binder);
}

void FPersonalNewInterface::AnswerServerPopup(UACEUIGameplayBinder* Binder, uint64 Id)
{
	if (Binder)
	{
		Binder->FinishServerPopup(Id);
	}
}

const FACEAppraisalInfo* FPersonalNewInterface::RetailLastAppraisal(const UACEUIGameplayBinder* Binder)
{
	return Binder ? &Binder->LastAppraisal : nullptr;
}

UWorld* FPersonalNewInterface::WorldOf(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->PlayerController ? Binder->PlayerController->GetWorld() : nullptr;
}

namespace PersonalNewInterfaceServerData
{
	TSharedPtr<FACESession>& TestSession()
	{
		static TSharedPtr<FACESession> Session;
		return Session;
	}
}

TSharedPtr<FACESession> FPersonalNewInterface::SessionOf(const UACEUIGameplayBinder* Binder)
{
	if (PersonalNewInterfaceServerData::TestSession())
	{
		return PersonalNewInterfaceServerData::TestSession();
	}
	return Binder && Binder->Client ? Binder->Client->GetSession() : nullptr;
}

void FPersonalNewInterface::SetServerSessionForTests(TSharedPtr<FACESession> Session)
{
	PersonalNewInterfaceServerData::TestSession() = MoveTemp(Session);
}

void FPersonalNewInterface::SetChessResignQuestionForTests(UACEUIGameplayBinder* Binder, bool bAsked)
{
	if (Binder)
	{
		Binder->bChessQuitConfirm = bAsked;
	}
}

bool FPersonalNewInterface::IsChessResignQuestionForTests(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->bChessQuitConfirm;
}

void FPersonalNewInterface::AddServerPopupForTests(FACESession& Session, const FString& Message)
{
	FACEServerPopup Popup;
	Popup.Id = ++Session.NextServerPopupId;
	Popup.Message = Message;
	Session.ServerPopups.Add(Popup);
}

void FPersonalNewInterface::AddConfirmationForTests(FACESession& Session, uint32 Type, uint32 Context, const FString& Prompt)
{
	FACEConfirmation C;
	C.Type = Type;
	C.Context = Context;
	C.Prompt = Prompt;
	Session.Confirmations.Add(C);
}
