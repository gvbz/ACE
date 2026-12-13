// New interface, server windows run 2 (2026-11-30): vendor, trade, salvage, chess and the barber. Retail's own state and steps, read
// and called through the binder's friend line (ACEUIGameplayBinder.h, marked new-interface); retail's state stays the source of truth.
#include "Personal/UI/PersonalNewInterface.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACERetailVendorCategories.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUICharGenBinder.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"

// ---------------------------------------------------------------------------------------------------------------------------
// Vendor

bool FPersonalNewInterface::ReadRetailVendor(const UACEUIGameplayBinder* Binder, FRetailVendor& Out)
{
	Out = FRetailVendor();
	if (!Binder || Binder->OpenVendorGuid == 0 || !Binder->Client)
	{
		return false;
	}
	UACEUIGameplayBinder* B = const_cast<UACEUIGameplayBinder*>(Binder);
	UACEClientSubsystem* C = B->Client;
	Out.Vendor = B->OpenVendorGuid;
	Out.Page = B->ActiveVendorPage;
	// Retail's own list of the categories in stock (it also moves the category to one in stock).
	B->RebuildVendorVisibleFilters();
	Out.Filter = B->VendorItemTypeFilter;
	Out.Filters = B->VendorVisibleFilterIndices;
	// The Items page as retail fills it (UACEUIGameplayBinder::RefreshVendorOverlays): the merchandise of the category.
	TArray<FACEWorldObject> Items = C->GetVendorMerchandise();
	if (Items.Num() == 0)
	{
		Items = C->GetPackItems(B->OpenVendorGuid);
	}
	for (const FACEWorldObject& O : Items)
	{
		if (B->VendorItemMatchesFilter(O, B->VendorItemTypeFilter))
		{
			Out.Stock.Add(O.Guid);
		}
	}
	Out.Buy = B->VendorBuyCart;
	Out.Sell = B->VendorSellCart;
	Out.Selected = B->VendorSelectedGuid;
	Out.SellSelected = B->VendorSellSelectedGuid;
	const int32 Focus = Out.Page == 2 ? Out.SellSelected : Out.Selected;
	if (Focus != 0 && B->LastSelection.Guid == Focus)
	{
		Out.Amount = B->SelectedStackAmount;
		Out.AmountMax = B->SelectedStackMax;
	}
	const TSharedPtr<FACESession> Session = C->GetSession();
	Out.bAlternateCurrency = Session && !Session->VendorUsesPyreals();
	Out.Currency = Session && !Session->GetVendorCurrencyName().IsEmpty() ? Session->GetVendorCurrencyName() : FString(TEXT("currency"));
	Out.Funds = Session ? Session->GetVendorPurchaseFunds() : 0;
	Out.Pyreals = B->CountPlayerPyreals();
	Out.SellRate = C->GetVendorSellRate();
	Out.BuyRate = C->GetVendorBuyRate();
	Out.bSplitting = B->VendorSellSplit.SourceGuid != 0 || B->TradeStackSplit.SourceGuid != 0;
	return true;
}

int32 FPersonalNewInterface::VendorRowAmount(const TArray<TPair<int32, int32>>& Buy, int32 Selected)
{
	if (Selected == 0)
	{
		return 0;
	}
	const TPair<int32, int32>* Row = Buy.FindByPredicate([Selected](const TPair<int32, int32>& P) { return P.Value == Selected; });
	return Row ? FMath::Max(0, Row->Key) : 0;
}

void FPersonalNewInterface::RetailVendorAct(UACEUIGameplayBinder* Binder, EVendorAct Act, int32 A)
{
	if (!Binder || Binder->OpenVendorGuid == 0)
	{
		return;
	}
	UACEUIGameplayBinder* B = Binder;
	switch (Act)
	{
	case EVendorAct::Page:
		B->SetVendorPage(A);
		break;
	case EVendorAct::Filter:
		B->SetVendorItemTypeFilter(A);
		break;
	case EVendorAct::Select:
		// As retail's click on the slot (the vendor slot press): the item selected on the page shown, and as the game's selection.
		if (A != 0)
		{
			if (B->ActiveVendorPage == 2)
			{
				B->VendorSellSelectedGuid = A;
			}
			else
			{
				B->VendorSelectedGuid = A;
			}
			B->SelectInventoryGuid(A);
			B->RefreshVendorOverlays();
		}
		break;
	case EVendorAct::Amount:
		// The selection's amount (retail's selection toolbar), within its limit.
		B->SelectedStackAmount = B->SelectedStackMax > 0 ? FMath::Clamp(A, 1, B->SelectedStackMax) : 0;
		B->RefreshVendorOverlays();
		break;
	case EVendorAct::Buy:
		B->BuySelectedVendorItem();
		break;
	case EVendorAct::AddToList:
		B->AddSelectedVendorItemToBuyCart();
		break;
	case EVendorAct::BuyRow:
	{
		// After-merge build 1 (gvbz, 2026-12-01): with a row selected, Buy buys the row's whole amount. Retail's step buys the selection's
		// amount when the row is the game's selection; that amount is the row's for this one step. No row selected: retail's step as is.
		const int32 Whole = VendorRowAmount(B->VendorBuyCart, B->VendorSelectedGuid);
		if (Whole > 0 && B->LastSelection.Guid == B->VendorSelectedGuid)
		{
			const int32 Kept = B->SelectedStackAmount;
			B->SelectedStackAmount = Whole;
			B->BuyVendorCartItem();
			B->SelectedStackAmount = Kept;
		}
		else
		{
			B->BuyVendorCartItem();
		}
		break;
	}
	case EVendorAct::BuyAll:
		B->BuyVendorCart();
		break;
	case EVendorAct::ClearItem:
		// As retail's Clear (the VendorBuyClearItem_Button and VendorSellClearItem_Button click).
		if (B->ActiveVendorPage == 1)
		{
			if (B->VendorSelectedGuid != 0)
			{
				const int32 Guid = B->VendorSelectedGuid;
				B->VendorBuyCart.RemoveAll([Guid](const TPair<int32, int32>& P) { return P.Value == Guid; });
				B->VendorSelectedGuid = 0;
				B->RefreshVendorOverlays();
			}
		}
		else if (B->VendorSellSelectedGuid != 0)
		{
			const int32 Guid = B->VendorSellSelectedGuid;
			if (Guid == B->VendorSellSplit.SourceGuid)
			{
				B->VendorSellSplit = {};
			}
			B->VendorSellCart.RemoveAll([Guid](const TPair<int32, int32>& P) { return P.Value == Guid; });
			B->VendorSellSelectedGuid = 0;
			B->RefreshVendorOverlays();
		}
		break;
	case EVendorAct::ClearList:
		// As retail's Clear All.
		if (B->ActiveVendorPage == 1)
		{
			B->VendorBuyCart.Reset();
		}
		else if (B->ActiveVendorPage == 2)
		{
			B->VendorSellSplit = {};
			B->VendorSellCart.Reset();
			B->VendorSellSelectedGuid = 0;
		}
		B->RefreshVendorOverlays();
		break;
	case EVendorAct::Sell:
		B->SellVendorCart(true);
		break;
	case EVendorAct::SellAll:
		B->SellVendorCart(false);
		break;
	case EVendorAct::DoubleClick:
		// Retail's double click (the vendor slot press and the sell list's release): Items buys, Buying buys the row, Selling takes it out.
		if (B->ActiveVendorPage == 2)
		{
			B->VendorSellCart.RemoveAll([A](const TPair<int32, int32>& Entry) { return Entry.Value == A; });
			if (B->VendorSellSelectedGuid == A)
			{
				B->VendorSellSelectedGuid = 0;
			}
			B->RefreshVendorOverlays();
			B->RefreshInventoryOverlays();
		}
		else
		{
			B->VendorSelectedGuid = A;
			B->SelectInventoryGuid(A);
			if (B->ActiveVendorPage == 1)
			{
				B->BuyVendorCartItem();
			}
			else
			{
				B->BuySelectedVendorItem();
			}
		}
		break;
	case EVendorAct::RemoveSell:
		// Retail's drag of a sell row out of its window.
		B->VendorSellCart.RemoveAll([A](const TPair<int32, int32>& Entry) { return Entry.Value == A; });
		if (B->VendorSellSelectedGuid == A)
		{
			B->VendorSellSelectedGuid = 0;
		}
		B->RefreshVendorOverlays();
		B->RefreshInventoryOverlays();
		break;
	case EVendorAct::AddSell:
		B->AddInventoryGuidToVendorSellCart(A, INDEX_NONE);
		break;
	case EVendorAct::Close:
		B->HideVendorPanel();
		break;
	}
}

bool FPersonalNewInterface::HideVendorOverlays(UACEUIGameplayBinder* Binder)
{
	if (!Binder || !bActive || Binder->OpenVendorGuid == 0 || !IsWindowReplaced(TEXT("RootGameplay_FloatyEnvPanel_Field")))
	{
		return false;
	}
	// The same collapse retail's refresh does with no vendor open, and its page and button captions (SyncEnvPanelMode shows them).
	for (UBorder* W : Binder->VendorItemSlots) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	for (UBorder* W : Binder->VendorItemSlotBgs) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	for (UBorder* W : Binder->VendorItemSelections) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	for (UTextBlock* W : Binder->VendorButtonLabels) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	Binder->HideVendorTextOverlays();
	Binder->bVendorOverlaysCollapsed = true;
	Binder->LastVendorOverlayHash = ~uint64(0);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Trade

bool FPersonalNewInterface::ReadRetailTrade(const UACEUIGameplayBinder* Binder, FRetailTrade& Out)
{
	Out = FRetailTrade();
	if (!Binder || !Binder->bTradeOpen || !Binder->Client)
	{
		return false;
	}
	UACEClientSubsystem* C = Binder->Client;
	Out.bOpen = true;
	Out.Partner = Binder->TradePartnerGuid;
	FACEWorldObject Partner;
	if (C->GetWorldObject(Binder->TradePartnerGuid, Partner))
	{
		Out.PartnerName = Partner.Name;
	}
	Out.Self = C->GetTradeSelfItems();
	Out.Other = C->GetTradePartnerItems();
	Out.bSelfAccepted = C->HasAcceptedTrade();
	Out.bOtherAccepted = C->HasPartnerAcceptedTrade();
	Out.bSplitting = Binder->TradeStackSplit.SourceGuid != 0;
	return true;
}

void FPersonalNewInterface::RetailTradeAct(UACEUIGameplayBinder* Binder, ETradeAct Act, int32 A)
{
	if (!Binder || !Binder->bTradeOpen)
	{
		return;
	}
	switch (Act)
	{
	case ETradeAct::Trade:
		Binder->HandleNamedClick(TEXT("TradeSelfTradeButton"));
		break;
	case ETradeAct::ClearAll:
		Binder->HandleNamedClick(TEXT("Trade_ClearAllButon"));
		break;
	case ETradeAct::Select:
		if (A != 0)
		{
			Binder->SelectInventoryGuid(A);
			Binder->RefreshTradeOverlays();
		}
		break;
	case ETradeAct::Close:
		Binder->HideTradePanel(true);
		break;
	}
}

bool FPersonalNewInterface::HideTradeOverlays(UACEUIGameplayBinder* Binder)
{
	if (!Binder || !bActive || !Binder->bTradeOpen || !IsWindowReplaced(TEXT("RootGameplay_FloatyEnvPanel_Field")))
	{
		return false;
	}
	for (auto* Array : {&Binder->TradeSelfSlots, &Binder->TradeOtherSlots, &Binder->TradeSelfBackgrounds, &Binder->TradeOtherBackgrounds, &Binder->TradeSelfSelections, &Binder->TradeOtherSelections})
	{
		for (const auto& W : *Array) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	}
	for (auto* Array : {&Binder->TradeLabels, &Binder->TradeSelfCounts, &Binder->TradeOtherCounts})
	{
		for (const auto& W : *Array) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	}
	if (Binder->Manager)
	{
		if (const TSharedPtr<FACEUIElement> Indicator = Binder->Manager->FindElementByName(TEXT("TradeOtherTradeIndicator")))
		{
			Indicator->bVisible = false;
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Salvage

bool FPersonalNewInterface::ReadRetailSalvage(const UACEUIGameplayBinder* Binder, FRetailSalvage& Out)
{
	Out = FRetailSalvage();
	if (!Binder || Binder->OpenSalvageToolGuid == 0)
	{
		return false;
	}
	Out.Tool = Binder->OpenSalvageToolGuid;
	Out.Queue = Binder->SalvageQueueGuids;
	return true;
}

bool FPersonalNewInterface::RetailSalvageAct(UACEUIGameplayBinder* Binder, ESalvageAct Act, int32 A)
{
	if (!Binder || Binder->OpenSalvageToolGuid == 0)
	{
		return false;
	}
	switch (Act)
	{
	case ESalvageAct::Add:
		return Binder->AddItemToSalvageQueue(A);
	case ESalvageAct::Remove:
		Binder->RemoveItemFromSalvageQueue(A);
		return true;
	case ESalvageAct::Select:
		Binder->SelectInventoryGuid(A);
		return true;
	case ESalvageAct::Salvage:
		if (Binder->SalvageQueueGuids.IsEmpty())
		{
			return false;
		}
		Binder->SubmitSalvageQueue();
		return true;
	case ESalvageAct::Close:
		Binder->HideSalvagePanel();
		return true;
	}
	return false;
}

bool FPersonalNewInterface::CanAddRetailSalvage(const UACEUIGameplayBinder* Binder, int32 Guid)
{
	return Binder && Binder->OpenSalvageToolGuid != 0 && Binder->CanAddItemToSalvageQueue(Guid);
}

bool FPersonalNewInterface::HideSalvageOverlays(UACEUIGameplayBinder* Binder)
{
	if (!Binder || !bActive || Binder->OpenSalvageToolGuid == 0 || !IsWindowReplaced(TEXT("RootGameplay_FloatyEnvPanel_Field")))
	{
		return false;
	}
	for (UBorder* W : Binder->SalvageItemSlots) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	for (UBorder* W : Binder->SalvageItemBackgrounds) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	for (UBorder* W : Binder->SalvageItemSelections) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	for (UTextBlock* W : Binder->SalvageLabels) { if (W) W->SetVisibility(ESlateVisibility::Collapsed); }
	if (Binder->SalvageWarningLabel)
	{
		Binder->SalvageWarningLabel->SetVisibility(ESlateVisibility::Collapsed);
	}
	return true;
}

bool FPersonalNewInterface::IsRetailOffered(const UACEUIGameplayBinder* Binder, int32 Guid)
{
	// As retail's SetItemSlotForeground: the salvage queue, the own side of the trade, the open vendor's sell list.
	if (!Binder || Guid == 0)
	{
		return false;
	}
	return Binder->SalvageQueueGuids.Contains(Guid)
		|| (Binder->Client && Binder->bTradeOpen && Binder->Client->GetTradeSelfItems().Contains(Guid))
		|| (Binder->OpenVendorGuid != 0 && Binder->VendorSellCart.ContainsByPredicate([Guid](const TPair<int32, int32>& Entry) { return Entry.Value == Guid; }));
}

void FPersonalNewInterface::PostRetailMessage(UACEUIGameplayBinder* Binder, const FString& Text)
{
	if (Binder)
	{
		Binder->PostInventorySystemMessage(Text);
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Chess

bool FPersonalNewInterface::ReadRetailChess(const UACEUIGameplayBinder* Binder, FRetailChess& Out)
{
	Out = FRetailChess();
	if (!Binder)
	{
		return false;
	}
	Out.bActive = Binder->bChessActive;
	Out.bStarted = Binder->bChessStarted;
	Out.bStalemateOffered = Binder->bChessStalemateOffered;
	Out.bQuitRequested = Binder->bChessQuitRequested;
	Out.Board = Binder->ChessBoardGuid;
	Out.MyColor = Binder->ChessMyColor;
	Out.TurnColor = Binder->ChessTurnColor;
	Out.SelX = Binder->ChessSelX;
	Out.SelY = Binder->ChessSelY;
	Out.bPending = Binder->ChessPendingFromX >= 0;
	Out.Squares.SetNumUninitialized(64);
	FMemory::Memcpy(Out.Squares.GetData(), Binder->ChessBoard, 64);
	return true;
}

void FPersonalNewInterface::RetailChessAct(UACEUIGameplayBinder* Binder, EChessAct Act, int32 A, int32 B)
{
	if (!Binder)
	{
		return;
	}
	switch (Act)
	{
	case EChessAct::Square:
	{
		// Retail's board click (UACEUIGameplayBinder::TryHandleChessBoardClick) for a square: the same rules, from the square.
		if (!Binder->bChessActive || !Binder->bChessStarted || Binder->bChessQuitRequested || Binder->ChessTurnColor != Binder->ChessMyColor
			|| Binder->ChessPendingFromX >= 0 || A < 0 || A > 7 || B < 0 || B > 7)
		{
			return;
		}
		const int8 Piece = Binder->ChessBoard[B * 8 + A];
		const bool bMine = Piece != 0 && ((Piece > 0) == (Binder->ChessMyColor == 0));
		if (Binder->ChessSelX < 0)
		{
			if (bMine)
			{
				Binder->ChessSelX = A;
				Binder->ChessSelY = B;
			}
			return;
		}
		if (A == Binder->ChessSelX && B == Binder->ChessSelY)
		{
			Binder->ChessSelX = Binder->ChessSelY = -1;
			return;
		}
		if (bMine)
		{
			Binder->ChessSelX = A;
			Binder->ChessSelY = B;
			return;
		}
		Binder->SubmitChessMove(Binder->ChessSelX, Binder->ChessSelY, A, B);
		Binder->ChessSelX = Binder->ChessSelY = -1;
		return;
	}
	case EChessAct::Resign:
		Binder->HandleDialogNamedClick(TEXT("MiniGame_Resign"));
		return;
	case EChessAct::Stalemate:
		Binder->HandleDialogNamedClick(TEXT("MiniGame_Stalemate"));
		return;
	}
}

void FPersonalNewInterface::SetRetailChessForTests(UACEUIGameplayBinder* Binder, const FRetailChess& State)
{
	if (!Binder)
	{
		return;
	}
	Binder->bChessActive = State.bActive;
	Binder->bChessStarted = State.bStarted;
	Binder->bChessStalemateOffered = State.bStalemateOffered;
	Binder->bChessQuitRequested = State.bQuitRequested;
	Binder->ChessBoardGuid = State.Board;
	Binder->ChessMyColor = State.MyColor;
	Binder->ChessTurnColor = State.TurnColor;
	Binder->ChessSelX = State.SelX;
	Binder->ChessSelY = State.SelY;
	if (State.Squares.Num() == 64)
	{
		FMemory::Memcpy(Binder->ChessBoard, State.Squares.GetData(), 64);
	}
	else
	{
		Binder->ResetChessBoard();
	}
}

void FPersonalNewInterface::HandleRetailChessEventForTests(UACEUIGameplayBinder* Binder, const FACEChessEvent& Event)
{
	if (Binder)
	{
		Binder->HandleChessEvent(Event);
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Barber

bool FPersonalNewInterface::TakeBarber(UACEUIGameplayBinder* Binder)
{
	if (!Binder || !bActive)
	{
		return false;
	}
	// Retail's editor goes (its window hidden with it); the new barber window reads the session's barber (PersonalUIBarber).
	if (Binder->Barber)
	{
		Binder->Barber->Shutdown();
		Binder->Barber = nullptr;
		if (Binder->Canvas)
		{
			Binder->Canvas->SetBarberBinder(nullptr);
		}
	}
	if (Binder->Manager)
	{
		if (const TSharedPtr<FACEUIElement> Root = Binder->Manager->FindElementByName(TEXT("RootGameplay_FloatyBarber_Field")))
		{
			Root->bVisible = false;
		}
	}
	// Retail builds its editor again for the same barber after the switch back.
	Binder->SeenBarberRevision = 0;
	return true;
}

/** The marked line in ACEUIGameplayBinder_Social.cpp (that file has no include of the new interface): RefreshSalvageOverlays. */
bool PersonalHideSalvageOverlays(UACEUIGameplayBinder* Binder)
{
	return FPersonalNewInterface::HideSalvageOverlays(Binder);
}

/** The marked line in ACEUIBarberBinder.cpp (that file has no include of the new interface): RefreshBarber. */
bool PersonalTakeBarber(UACEUIGameplayBinder* Binder)
{
	return FPersonalNewInterface::TakeBarber(Binder);
}

bool FPersonalNewInterface::IsRetailChessPageOpen(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->ActivePanelPage == TEXT("MiniGamePanel_Field");
}

void FPersonalNewInterface::CloseRetailChessPage(UACEUIGameplayBinder* Binder)
{
	if (IsRetailChessPageOpen(Binder))
	{
		Binder->HidePanel();
	}
}
