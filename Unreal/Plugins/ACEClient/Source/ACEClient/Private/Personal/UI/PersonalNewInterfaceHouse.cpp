// Housing windows (plan 45, 2026-12-09): the covenant crystal's panel. Retail's own state and steps (ACEUIGameplayBinder_Housing.cpp,
// ACESession_Housing.cpp), read and called through the binder's and the session's friend line (marked new-interface). Retail's house
// offer, staging, questions and payment stay the source of truth: nothing of their rules is changed here.
#include "Personal/UI/PersonalNewInterface.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"

bool FPersonalNewInterface::ReadRetailHouse(const UACEUIGameplayBinder* Binder, FRetailHouse& Out)
{
	Out = FRetailHouse();
	const TSharedPtr<FACESession> S = Binder && Binder->Client ? Binder->Client->GetSession() : nullptr;
	if (!Binder || Binder->OpenHouseLord == 0 || !S)
	{
		return false;
	}
	const FACEHouseProfile& P = S->GetHouseProfile();
	const bool bRent = Binder->bHouseRentTab;
	Out.Lord = Binder->OpenHouseLord;
	Out.OwnerGuid = P.OwnerGuid;
	Out.OwnerName = P.OwnerName;
	Out.Type = P.Type;
	Out.bRentTab = bRent;
	for (const FACEHousePayment& Pay : bRent ? P.Rent : P.Buy)
	{
		// The name as retail's panel writes it (RefreshHouseOffer): singular for one, else the plural (or the name with an s).
		FRetailHouseLine Line;
		Line.Name = Pay.Required == 1 ? Pay.Name : Pay.PluralName.IsEmpty() ? Pay.Name + TEXT("s") : Pay.PluralName;
		Line.Required = Pay.Required;
		Line.Given = FMath::Min<int64>(Pay.Required, int64(Pay.Paid) + S->GetHousePaymentAmount(Pay.Wcid, bRent));
		Out.Lines.Add(MoveTemp(Line));
	}
	Out.Items = S->GetHousePaymentItems(bRent);
	Out.Selected = Binder->SelectedHouseItem;
	Out.bCanPay = S->CanPayHouse(bRent);
	Out.bSplitting = Binder->HousePaymentSplit.SourceGuid != 0;
	Out.bQuestion = Binder->bHousePaymentConfirm;
	Out.PlayerGuid = Binder->Client->GetPlayerGuid();
	return true;
}

void FPersonalNewInterface::RetailHouseAct(UACEUIGameplayBinder* Binder, EHouseAct Act, int32 A, int32 Amount)
{
	const TSharedPtr<FACESession> S = Binder && Binder->Client ? Binder->Client->GetSession() : nullptr;
	if (!Binder || Binder->OpenHouseLord == 0 || !S)
	{
		return;
	}
	const bool bRent = Binder->bHouseRentTab;
	// Retail's own control step (HandleHouseControl) for one of the crystal panel's elements, by its name.
	const auto Control = [](UACEUIGameplayBinder* B, const TCHAR* ElementName)
	{
		const TSharedPtr<FACEUIElement> Element = MakeShared<FACEUIElement>();
		Element->ElementName = ElementName;
		B->HandleHouseControl(Element);
	};
	switch (Act)
	{
	case EHouseAct::Tab:
		// Retail's tab click: not taken while a split waits or its question is open.
		Control(Binder, A == 1 ? TEXT("HouseMaintenanceTab") : TEXT("HouseBuyTab"));
		break;
	case EHouseAct::Select:
		// As retail's click on a slot of the row (TryHouseItemClick): the row's selection and the inventory's.
		if (A != 0 && S->GetHousePaymentItems(bRent).Contains(A))
		{
			Binder->SelectedHouseItem = A;
			Binder->SelectInventoryGuid(A);
		}
		break;
	case EHouseAct::ClearItem:
		if (Binder->SelectedHouseItem != 0 && S->GetHousePaymentItems(bRent).Contains(Binder->SelectedHouseItem))
		{
			S->RemoveHousePayment(Binder->SelectedHouseItem, bRent);
			Binder->SelectedHouseItem = 0;
		}
		break;
	case EHouseAct::ClearList:
	{
		const TArray<int32> Items = S->GetHousePaymentItems(bRent);
		for (const int32 Guid : Items)
		{
			S->RemoveHousePayment(Guid, bRent);
		}
		Binder->SelectedHouseItem = 0;
		break;
	}
	case EHouseAct::Pay:
		// Retail's button: CanPayHouse, its question for a landscape house or another's maintenance, then the payment.
		Control(Binder, bRent ? TEXT("HouseMaintenance_Button") : TEXT("HouseBuy_Button"));
		break;
	case EHouseAct::Close:
		Control(Binder, TEXT("CloseSlumlordButton"));
		break;
	case EHouseAct::Remove:
		// As retail's drag of a slot out of the row (the item never left its pack).
		S->RemoveHousePayment(A, bRent);
		if (Binder->SelectedHouseItem == A)
		{
			Binder->SelectedHouseItem = 0;
		}
		break;
	case EHouseAct::Stage:
		// Retail's drop on the row (StageHouseItem): a pack's items expanded, part of a stack split first by the server.
		Binder->StageHouseItem(A, Amount);
		break;
	}
}

bool FPersonalNewInterface::CanStageHouseItem(const UACEUIGameplayBinder* Binder, int32 Guid)
{
	const TSharedPtr<FACESession> S = Binder && Binder->Client ? Binder->Client->GetSession() : nullptr;
	return Binder && Binder->OpenHouseLord != 0 && S && Binder->HousePaymentSplit.SourceGuid == 0 && S->CanStageHousePayment(Guid, Binder->bHouseRentTab);
}

bool FPersonalNewInterface::IsRetailHouseOpen(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->OpenHouseLord != 0;
}

bool FPersonalNewInterface::HideHouseOverlays(UACEUIGameplayBinder* Binder)
{
	if (!Binder || !bActive || Binder->OpenHouseLord == 0 || !IsWindowReplaced(TEXT("RootGameplay_FloatyEnvPanel_Field")))
	{
		return false;
	}
	// The same collapse CloseHouseOffer does (retail's slots, icons, selections and texts); the new window shows the offer.
	for (auto* Array : {&Binder->HouseOfferSlots, &Binder->HouseOfferBackgrounds, &Binder->HouseOfferSelections})
	{
		for (const auto& W : *Array) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	}
	for (const auto& W : Binder->HouseOfferLabels) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	return true;
}

/** The marked line in RefreshHouseOffer calls this (declared on that line, so the binder's file needs no include). */
bool PersonalHideHouseOverlays(UACEUIGameplayBinder* Binder)
{
	return FPersonalNewInterface::HideHouseOverlays(Binder);
}
