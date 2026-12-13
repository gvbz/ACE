// New interface, stage G (2026-11-30): the server's questions in the new question window (PersonalUIServerQuestions.h).
#include "Personal/UI/PersonalUIServerQuestions.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACERetailObjectNames.h"
#include "UI/ACEUIGameplayBinder.h"

namespace PersonalUIServerQuestions
{
namespace
{
	struct FState
	{
		EKind Shown = EKind::None;
		uint32 Type = 0;
		uint32 Context = 0;
		FString Prompt;
		uint64 PopupId = 0;
		int32 Source = 0;
		int32 Target = 0;
		/** The question window that is ours (another question replacing it is not ours). */
		TWeakPtr<SPersonalUIConfirm> Window;
		TWeakObjectPtr<UWorld> TestWorld;
		bool bTestWorld = false;
		TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> TestAsk;
		FPersonalUIConfirmForm LastForm;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: server question %s"), *Text);
	}

	UWorld* World(const UACEUIGameplayBinder* Binder)
	{
		return S().bTestWorld ? S().TestWorld.Get() : FPersonalNewInterface::WorldOf(Binder);
	}

	/** Ours is still the window shown. */
	bool IsOursShown()
	{
		if (S().TestAsk)
		{
			return S().Shown != EKind::None;
		}
		const TSharedPtr<SPersonalUIConfirm> Current = PersonalUIQuestion::Current();
		return S().Shown != EKind::None && Current && Current == S().Window.Pin();
	}

	/** Another question (the client's own) is open: the server's waits. */
	bool IsOtherQuestionOpen()
	{
		if (S().TestAsk)
		{
			return false;
		}
		const TSharedPtr<SPersonalUIConfirm> Current = PersonalUIQuestion::Current();
		return Current && Current != S().Window.Pin();
	}

	void Forget()
	{
		FState& St = S();
		St.Shown = EKind::None;
		St.Type = St.Context = 0;
		St.Prompt.Reset();
		St.PopupId = 0;
		St.Source = St.Target = 0;
		St.Window.Reset();
	}

	/** Closes our window without answering (the question went away, or a question of higher order takes its place). */
	void CloseOurs(const TCHAR* Why)
	{
		if (IsOursShown() && !S().TestAsk)
		{
			PersonalUIQuestion::Close();
			Log(FString::Printf(TEXT("closed (%s)"), Why));
		}
		Forget();
	}

	bool Ask(UACEUIGameplayBinder* Binder, const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
	{
		S().LastForm = Form;
		if (S().TestAsk)
		{
			return S().TestAsk(Form, MoveTemp(OnAnswer));
		}
		if (!PersonalUIQuestion::Ask(World(Binder), Form, MoveTemp(OnAnswer)))
		{
			return false;
		}
		S().Window = PersonalUIQuestion::Current();
		return true;
	}
}

FPersonalUIConfirmForm ConfirmationForm(const FString& Prompt)
{
	// Housing windows (plan 45, standards 3.9): the client's two house questions have a title and their own buttons.
	if (Prompt == HouseBuyText() || Prompt == HouseMaintenanceText())
	{
		return HouseForm(Prompt == HouseBuyText());
	}
	FPersonalUIConfirmForm F;
	F.Name = TEXT("ServerConfirmation");
	F.Text = Prompt;
	F.Buttons = {TEXT("Yes"), TEXT("No")};
	F.Cancel = TEXT("No");
	return F;
}

const TCHAR* HouseBuyText()
{
	// Retail's own words (ACEUIGameplayBinder_Housing.cpp HandleHouseControl).
	return TEXT("When you buy a landscape house like this one, you are restricted from buying another for 30 days. Are you sure you want to buy this house?");
}

const TCHAR* HouseMaintenanceText()
{
	return TEXT("You are paying maintenance on someone else's house. Are you sure you wish to continue?");
}

FPersonalUIConfirmForm HouseForm(bool bBuy)
{
	FPersonalUIConfirmForm F;
	F.Name = bBuy ? TEXT("HouseBuyQuestion") : TEXT("HouseMaintenanceQuestion");
	F.Title = bBuy ? TEXT("Buy House") : TEXT("Pay Maintenance");
	F.Text = bBuy ? HouseBuyText() : HouseMaintenanceText();
	F.Buttons = {F.Title, TEXT("Cancel")};
	F.Cancel = TEXT("Cancel");
	return F;
}

FString ManaStoneText(const FString& ItemName)
{
	return FString::Printf(TEXT("Are you sure you want to attempt to destroy your %s and drain its mana into this stone?"), *ItemName);
}

FPersonalUIConfirmForm ManaStoneForm(const FString& ItemName)
{
	FPersonalUIConfirmForm F;
	F.Name = TEXT("ManaStoneConfirmation");
	F.Text = ManaStoneText(ItemName);
	F.Buttons = {TEXT("Yes"), TEXT("No")};
	F.Cancel = TEXT("No");
	return F;
}

FPersonalUIConfirmForm PopupForm(const FString& Message)
{
	FPersonalUIConfirmForm F;
	F.Name = TEXT("ServerMessage");
	F.Text = Message;
	F.Buttons = {TEXT("OK")};
	F.Cancel = TEXT("OK");
	return F;
}

EKind Shown()
{
	return IsOursShown() ? S().Shown : EKind::None;
}

void Reset()
{
	CloseOurs(TEXT("reset"));
}

void SetAskForTests(TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> Ask)
{
	S().TestAsk = MoveTemp(Ask);
	Forget();
}

FPersonalUIConfirmForm LastFormForTests()
{
	return S().LastForm;
}

void SetWorldForTests(UWorld* InWorld)
{
	S().bTestWorld = InWorld != nullptr;
	S().TestWorld = InWorld;
}

void RefreshConfirmation(UACEUIGameplayBinder* Binder)
{
	FState& St = S();
	// Ours was closed or replaced by something else: it is asked again when it can be.
	if (St.Shown != EKind::None && !IsOursShown())
	{
		Forget();
	}
	uint32 Type = 0, Context = 0;
	FString Prompt;
	if (!FPersonalNewInterface::PendingServerConfirmation(Binder, Type, Context, Prompt))
	{
		if (St.Shown == EKind::Confirmation)
		{
			// Answered elsewhere (a plugin, AutoCraft) or withdrawn by the server.
			CloseOurs(TEXT("the confirmation is gone"));
		}
		return;
	}
	if (St.Shown == EKind::Confirmation && St.Type == Type && St.Context == Context && St.Prompt == Prompt)
	{
		return;
	}
	// The mana stone question is asked by the player's own use: it stays in front until answered.
	if (St.Shown == EKind::ManaStone || IsOtherQuestionOpen())
	{
		return;
	}
	if (St.Shown == EKind::Popup)
	{
		// Retail's order: a confirmation before a popup (the popup comes back after it).
		CloseOurs(TEXT("a confirmation first"));
	}
	TWeakObjectPtr<UACEUIGameplayBinder> WeakBinder = Binder;
	const FPersonalUIConfirmForm Form = ConfirmationForm(Prompt);
	const FString Accept = Form.Buttons.Num() ? Form.Buttons[0] : FString(TEXT("Yes"));
	if (!Ask(Binder, Form, [WeakBinder, Accept](const FString& Button)
		{
			// The accepting button: Yes, or a house question's own (Buy House, Pay Maintenance).
			const bool bAccept = Button == Accept;
			Forget();
			Log(FString::Printf(TEXT("confirmation answered %s"), bAccept ? TEXT("Yes") : TEXT("No")));
			if (UACEUIGameplayBinder* B = WeakBinder.Get())
			{
				FPersonalNewInterface::AnswerServerConfirmation(B, bAccept);
			}
		}))
	{
		return;
	}
	St.Shown = EKind::Confirmation;
	St.Type = Type;
	St.Context = Context;
	St.Prompt = Prompt;
	Log(FString::Printf(TEXT("confirmation shown: type %u, context 0x%08X, '%s'"), Type, Context, *Prompt));
}

void AskManaStone(UACEUIGameplayBinder* Binder, int32 Source, const FACEWorldObject& Target)
{
	FState& St = S();
	if (St.Shown != EKind::None && !IsOursShown())
	{
		Forget();
	}
	if (St.Shown == EKind::Popup || St.Shown == EKind::ManaStone)
	{
		CloseOurs(TEXT("the mana stone question"));
	}
	if (IsOtherQuestionOpen() || St.Shown == EKind::Confirmation)
	{
		// The player's use cannot wait: as retail, nothing happens unless the stone is used again.
		Log(TEXT("mana stone question not shown (another question is open)"));
		FPersonalNewInterface::AnswerManaStone(Binder, false);
		return;
	}
	const FString Name = ACERetailObjectNames::Name(Target);
	TWeakObjectPtr<UACEUIGameplayBinder> WeakBinder = Binder;
	if (!Ask(Binder, ManaStoneForm(Name), [WeakBinder](const FString& Button)
		{
			const bool bAccept = Button == TEXT("Yes");
			Forget();
			Log(FString::Printf(TEXT("mana stone answered %s"), bAccept ? TEXT("Yes") : TEXT("No")));
			if (UACEUIGameplayBinder* B = WeakBinder.Get())
			{
				FPersonalNewInterface::AnswerManaStone(B, bAccept);
			}
		}))
	{
		FPersonalNewInterface::AnswerManaStone(Binder, false);
		return;
	}
	St.Shown = EKind::ManaStone;
	St.Source = Source;
	St.Target = Target.Guid;
	Log(FString::Printf(TEXT("mana stone shown: 0x%08X on 0x%08X, '%s'"), uint32(Source), uint32(Target.Guid), *ManaStoneText(Name)));
}

void RefreshPopup(UACEUIGameplayBinder* Binder)
{
	FState& St = S();
	if (St.Shown != EKind::None && !IsOursShown())
	{
		Forget();
	}
	// A confirmation or the mana stone question first (retail's RefreshServerPopup waits on them too).
	uint32 Type = 0, Context = 0;
	FString Prompt;
	int32 Source = 0, Target = 0;
	FPersonalNewInterface::ManaStoneQuestion(Binder, Source, Target);
	if (St.Shown == EKind::Confirmation || St.Shown == EKind::ManaStone || Source != 0
		|| FPersonalNewInterface::PendingServerConfirmation(Binder, Type, Context, Prompt))
	{
		return;
	}
	const TSharedPtr<FACESession> Session = FPersonalNewInterface::SessionOf(Binder);
	if (!Session || Session->GetState() != EACESessionState::InWorld || Session->GetServerPopups().IsEmpty())
	{
		if (St.Shown == EKind::Popup)
		{
			CloseOurs(TEXT("the popup is gone"));
		}
		return;
	}
	const FACEServerPopup& Popup = Session->GetServerPopups()[0];
	if (St.Shown == EKind::Popup && St.PopupId == Popup.Id)
	{
		return;
	}
	if (IsOtherQuestionOpen())
	{
		return;
	}
	const uint64 Id = Popup.Id;
	TWeakObjectPtr<UACEUIGameplayBinder> WeakBinder = Binder;
	if (!Ask(Binder, PopupForm(Popup.Message), [WeakBinder, Id](const FString&)
		{
			Forget();
			Log(FString::Printf(TEXT("popup %llu answered OK"), Id));
			if (UACEUIGameplayBinder* B = WeakBinder.Get())
			{
				FPersonalNewInterface::AnswerServerPopup(B, Id);
			}
		}))
	{
		return;
	}
	St.Shown = EKind::Popup;
	St.PopupId = Id;
	Log(FString::Printf(TEXT("popup %llu shown: '%s'"), Id, *Popup.Message));
}
}
