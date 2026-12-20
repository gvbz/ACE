#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "ACEClientSubsystem.h"
#include "ACEEquipmentRules.h"
#include "ACEInputBindings.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "ACESpellbookFilters.h"
#include "UI/ACEChatEntry.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Components/Border.h"
#include "Framework/Application/SlateApplication.h"

bool FPersonalNewInterface::bActive = false;
int32 FPersonalNewInterface::UsedPack = 0;
bool FPersonalNewInterface::bShowPanelPageCall = false;

// The registries in a named namespace: in a unity build they cannot clash with names of other files.
namespace PersonalNewInterfaceRegistry
{
	struct FSectionKey
	{
		FString Section;
		TFunction<void()> Open;
	};

	int32 NextId = 1;
	TMap<int32, FPersonalNewInterface::FPageTakeover> Pages;
	TMap<int32, FString> Windows;
	/** A replaced window hidden only while its rule holds (the target bar's prompt: the retail spell bar in magic mode). */
	TMap<int32, TFunction<bool()>> WindowRules;
	TMap<int32, FPersonalNewInterface::FEscapeWindow> EscapeWindows;
	TMap<int32, FSectionKey> SectionKeys;

	/** The takeover for this page and tab. A takeover with an empty tab takes every tab; one with the exact tab wins. */
	const FPersonalNewInterface::FPageTakeover* FindPage(const FString& Page, const FString& Tab)
	{
		const FPersonalNewInterface::FPageTakeover* AnyTab = nullptr;
		for (const auto& Pair : Pages)
		{
			if (Pair.Value.Page != Page)
			{
				continue;
			}
			if (!Tab.IsEmpty() && Pair.Value.Tab == Tab)
			{
				return &Pair.Value;
			}
			if (Pair.Value.Tab.IsEmpty() || (Tab.IsEmpty() && !AnyTab))
			{
				AnyTab = &Pair.Value;
			}
		}
		return AnyTab;
	}
}

int32 FPersonalNewInterface::RegisterPage(FPageTakeover Takeover)
{
	const int32 Id = PersonalNewInterfaceRegistry::NextId++;
	PersonalNewInterfaceRegistry::Pages.Add(Id, MoveTemp(Takeover));
	return Id;
}

int32 FPersonalNewInterface::RegisterReplacedWindow(const FString& ElementName)
{
	const int32 Id = PersonalNewInterfaceRegistry::NextId++;
	PersonalNewInterfaceRegistry::Windows.Add(Id, ElementName);
	return Id;
}

int32 FPersonalNewInterface::RegisterReplacedWindowWhen(const FString& ElementName, TFunction<bool()> When)
{
	const int32 Id = RegisterReplacedWindow(ElementName);
	PersonalNewInterfaceRegistry::WindowRules.Add(Id, MoveTemp(When));
	return Id;
}

bool FPersonalNewInterface::HasPageTakeover(const FString& Page)
{
	const FPageTakeover* Takeover = PersonalNewInterfaceRegistry::FindPage(Page, FString());
	return Takeover && Takeover->Open;
}

int32 FPersonalNewInterface::RegisterEscapeWindow(FEscapeWindow Window)
{
	const int32 Id = PersonalNewInterfaceRegistry::NextId++;
	PersonalNewInterfaceRegistry::EscapeWindows.Add(Id, MoveTemp(Window));
	return Id;
}

int32 FPersonalNewInterface::RegisterSectionKey(const FString& Section, TFunction<void()> Open)
{
	const int32 Id = PersonalNewInterfaceRegistry::NextId++;
	PersonalNewInterfaceRegistry::SectionKeys.Add(Id, {Section, MoveTemp(Open)});
	return Id;
}

void FPersonalNewInterface::Unregister(int32 Id)
{
	PersonalNewInterfaceRegistry::Pages.Remove(Id);
	PersonalNewInterfaceRegistry::Windows.Remove(Id);
	PersonalNewInterfaceRegistry::WindowRules.Remove(Id);
	PersonalNewInterfaceRegistry::EscapeWindows.Remove(Id);
	PersonalNewInterfaceRegistry::SectionKeys.Remove(Id);
}

int32 FPersonalNewInterface::NumTakeovers()
{
	return PersonalNewInterfaceRegistry::Pages.Num() + PersonalNewInterfaceRegistry::Windows.Num();
}

TArray<FString> FPersonalNewInterface::ReplacedWindows()
{
	TArray<FString> Result;
	PersonalNewInterfaceRegistry::Windows.GenerateValueArray(Result);
	return Result;
}

bool FPersonalNewInterface::ShowPanelPage(UACEUIGameplayBinder* Binder, const FString& Page)
{
	if (!bActive)
	{
		return false;
	}
	const FPageTakeover* Takeover = PersonalNewInterfaceRegistry::FindPage(Page, FString());
	if (!Takeover || !Takeover->Open)
	{
		return false;
	}
	// Stage D5 1b: the pack a use asked the inventory page for (see TakeUsedPack).
	if (Binder && Page == TEXT("InventoryPanel_Field"))
	{
		UsedPack = Binder->SelectedPackGuid;
		Binder->SelectedPackGuid = 0;
	}
	TGuardValue<bool> FromShowPanelPage(bShowPanelPageCall, true);
	Takeover->Open(FString());
	UsedPack = 0;
	return true;
}

int32 FPersonalNewInterface::TakeUsedPack()
{
	const int32 Out = UsedPack;
	UsedPack = 0;
	return Out;
}

void FPersonalNewInterface::SetUsedPackForTests(int32 Pack)
{
	UsedPack = Pack;
}

void FPersonalNewInterface::SetRetailPackForTests(UACEUIGameplayBinder* Binder, int32 Pack)
{
	if (Binder)
	{
		Binder->SelectedPackGuid = Pack;
	}
}

int32 FPersonalNewInterface::GetRetailPackForTests(const UACEUIGameplayBinder* Binder)
{
	return Binder ? Binder->SelectedPackGuid : 0;
}

bool FPersonalNewInterface::ToggleKeyboardMappingUI()
{
	return IsActive() && PersonalUISettings::OpenKeybinds(TEXT("keyboard settings"));
}

void FPersonalNewInterface::RefreshRetailKeyboardForTests(UACEUIGameplayBinder* Binder)
{
	if (Binder)
	{
		Binder->RefreshKeyboardOverlays();
	}
}

bool FPersonalNewInterface::ToggleGameplayPanel(UACEUIGameplayBinder* Binder, const FString& Page, const FString& Tab)
{
	if (!bActive)
	{
		return false;
	}
	const FPageTakeover* Takeover = PersonalNewInterfaceRegistry::FindPage(Page, Tab);
	if (!Takeover || !Takeover->Open)
	{
		return false;
	}
	// The same page and tab already open closes it, as the retail panel does.
	if (Takeover->IsOpen && Takeover->Close && Takeover->IsOpen(Tab))
	{
		Takeover->Close();
	}
	else
	{
		Takeover->Open(Tab);
	}
	return true;
}

bool FPersonalNewInterface::IsWindowReplaced(const FString& ElementName)
{
	if (!bActive)
	{
		return false;
	}
	for (const auto& Pair : PersonalNewInterfaceRegistry::Windows)
	{
		const TFunction<bool()>* Rule = PersonalNewInterfaceRegistry::WindowRules.Find(Pair.Key);
		if (Pair.Value == ElementName && (!Rule || !*Rule || (*Rule)()))
		{
			return true;
		}
	}
	return false;
}

bool FPersonalNewInterface::IsCursorOverPiece(FVector2D Absolute)
{
	return bActive && PersonalUIHit::IsCursorOverPiece(Absolute);
}

bool FPersonalNewInterface::HandleEscapeFor(AACEPlayerController* PC, bool bUseWithActive)
{
	if (bActive && PC && SPersonalUIModal::NumOpen() == 0 && PC->CloseClientHelp())
	{
		return true;
	}
	return HandleEscape(bUseWithActive);
}

bool FPersonalNewInterface::HandleEscape(bool bUseWithActive)
{
	if (!bActive || bUseWithActive)
	{
		return false;
	}
	// Ids grow with registration: a window registers when it opens, so the highest id is the one opened last.
	TArray<int32> Ids;
	PersonalNewInterfaceRegistry::EscapeWindows.GetKeys(Ids);
	Ids.Sort();
	// Small popups first (a menu, a list, a slot area's selection, a text being written): the front one, the last registered of equal order.
	const FEscapeWindow* Front = nullptr;
	int32 FrontOrder = MIN_int32;
	for (const int32 Id : Ids)
	{
		const FEscapeWindow& Window = PersonalNewInterfaceRegistry::EscapeWindows[Id];
		if (Window.Group != EEscapeGroup::SmallPopup || !Window.IsOpen || !Window.Close || !Window.IsOpen())
		{
			continue;
		}
		const int32 Order = Window.ZOrder ? Window.ZOrder() : 0;
		if (!Front || Order >= FrontOrder)
		{
			Front = &Window;
			FrontOrder = Order;
		}
	}
	if (!Front)
	{
		// 2026-11-30 (gvbz): then the window that was opened last, then the one before it; the main menu window and the examine
		// window as every other window (before: by group, and by which was in front).
		for (int32 I = Ids.Num() - 1; I >= 0 && !Front; --I)
		{
			const FEscapeWindow& Window = PersonalNewInterfaceRegistry::EscapeWindows[Ids[I]];
			if (Window.Group != EEscapeGroup::SmallPopup && Window.IsOpen && Window.Close && Window.IsOpen())
			{
				Front = &Window;
			}
		}
	}
	if (Front)
	{
		Front->Close();
		return true;
	}
	return false;
}

int32 FPersonalNewInterface::ClosePopupsOfOrder(int32 Order)
{
	TArray<int32> Ids;
	PersonalNewInterfaceRegistry::EscapeWindows.GetKeys(Ids);
	int32 Closed = 0;
	for (const int32 Id : Ids)
	{
		// Closing unregisters the entry: each is looked up again.
		const FEscapeWindow* Window = PersonalNewInterfaceRegistry::EscapeWindows.Find(Id);
		if (Window && Window->Group == EEscapeGroup::SmallPopup && Window->ZOrder && Window->ZOrder() == Order && Window->IsOpen && Window->Close
			&& Window->IsOpen())
		{
			const TFunction<void()> Close = Window->Close;
			Close();
			++Closed;
		}
	}
	return Closed;
}

void FPersonalNewInterface::OpenSection(const FString& Section)
{
	for (const auto& Pair : PersonalNewInterfaceRegistry::SectionKeys)
	{
		if (Pair.Value.Section == Section && Pair.Value.Open)
		{
			Pair.Value.Open();
			return;
		}
	}
	UE_LOG(LogTemp, Log, TEXT("NewInterface: %s key (no window yet)"), *Section);
}

FString FPersonalNewInterface::BlockingWindowName(bool bVendor, bool bTrade, bool bLoot, bool bSalvage, bool bKeyboard)
{
	return bVendor ? TEXT("vendor window")
		: bTrade ? TEXT("trade window")
		: bLoot ? TEXT("loot window")
		: bSalvage ? TEXT("salvage window")
		: bKeyboard ? TEXT("keyboard layout window")
		: TEXT("");
}

FString FPersonalNewInterface::BlockingWindow(const UACEUIGameplayBinder* Binder)
{
	bool bKeyboard = ACEInputBindings::IsEditing();
	if (Binder && Binder->Manager)
	{
		for (const TCHAR* Name : {TEXT("RootGameplay_Keyboard_Field"), TEXT("RootKeyboard_Field")})
		{
			const TSharedPtr<FACEUIElement> Keyboard = Binder->Manager->FindElementByName(Name);
			bKeyboard |= Keyboard.IsValid() && Keyboard->bVisible;
		}
	}
	if (!Binder)
	{
		return BlockingWindowName(false, false, false, false, bKeyboard);
	}
	const FString Name = BlockingWindowName(Binder->OpenVendorGuid != 0, Binder->bTradeOpen, Binder->OpenLootContainerGuid != 0,
		Binder->OpenSalvageToolGuid != 0, bKeyboard);
	// Housing windows: the House window (the crystal's panel) waits the switch too, as the vendor's.
	return Name.IsEmpty() && Binder->OpenHouseLord != 0 ? FString(TEXT("house window")) : Name;
}

bool FPersonalNewInterface::IsUseWithActive(const UACEUIGameplayBinder* Binder, const APlayerController* PC)
{
	// The same test as UACEUIGameplayBinder::HandleEscape.
	const AACEPlayerController* Controller = Cast<AACEPlayerController>(PC);
	return (Binder && Binder->PendingUseWithSourceGuid != 0) || (Controller && Controller->GetObjectCursorTargeting() != 0);
}

bool FPersonalNewInterface::TakeUseTarget(UACEUIGameplayBinder* Binder, const APlayerController* PC, int32 Guid, EUseTargetAsk Ask)
{
	// Without a controller given: the binder's own (his use and examine cursors are the controller's).
	if (!Binder || !IsUseWithActive(Binder, PC ? PC : Binder->PlayerController.Get()))
	{
		return false;
	}
	switch (Ask)
	{
	case EUseTargetAsk::Complete:
		// His own steps: busy, the fit (a target that does not fit keeps the use pending with his message), the empty mana stone's
		// question, then the use. A click on the source itself does nothing.
		Binder->TryCompletePendingUseWithTarget(Guid);
		break;
	case EUseTargetAsk::CompleteOnCharacter:
		if (Binder->Client)
		{
			Binder->TryCompletePendingUseWithTarget(Binder->Client->GetPlayerGuid());
		}
		break;
	case EUseTargetAsk::Cancel:
		Binder->CancelPendingUseWith();
		break;
	default:
		break;
	}
	return true;
}

void FPersonalNewInterface::ShowUseTargetCursor(const UACEUIGameplayBinder* Binder, APlayerController* PC, int32 Guid, bool bCharacter)
{
	AACEPlayerController* Controller = Cast<AACEPlayerController>(PC);
	if (!Binder || !Controller || !Controller->bRetailCursorInstalled)
	{
		return;
	}
	const int32 Target = bCharacter && Binder->Client ? Binder->Client->GetPlayerGuid() : Guid;
	// As his hover pass over his own inventory (AACEPlayerController::PollObjectHover).
	Controller->ApplyRetailMouseCursor(Target != 0, Binder->IsPendingUseTargetCompatible(Target));
}

void FPersonalNewInterface::SetPendingUseForTests(UACEUIGameplayBinder* Binder, int32 Source)
{
	if (Binder)
	{
		Binder->PendingUseWithSourceGuid = Source;
	}
}

bool FPersonalNewInterface::IsRangeRuleLookingForTests(UACEUIGameplayBinder* Binder, int32 Selected)
{
	Binder->LastSelection.Guid = Selected;
	Binder->SelectionRange.Register(Selected, 75.f);
	const double Due = Binder->SelectionRange.NextCheck;
	Binder->TickSelectionRange(Due + .01);
	return Binder->SelectionRange.NextCheck > Due;
}

bool FPersonalNewInterface::IsRetailWindowAt(const UACEUIGameplayBinder* Binder, FVector2D Absolute)
{
	// The same test as the DAT part of AACEPlayerController::IsMouseOverBlockingUI: the canvas's element tree at the point.
	const UACEUICanvasWidget* Canvas = Binder ? Binder->Canvas.Get() : nullptr;
	const UACEUIElementManager* Manager = Binder ? Binder->Manager.Get() : nullptr;
	if (!Canvas || !Manager || Canvas->GetVisibility() == ESlateVisibility::Collapsed || Canvas->GetVisibility() == ESlateVisibility::Hidden)
	{
		return false;
	}
	const FGeometry& Geometry = Canvas->GetCachedGeometry();
	int32 X = 0, Y = 0;
	return Manager->ViewportToCanvas(Geometry.AbsoluteToLocal(Absolute), Geometry.GetLocalSize(), X, Y) && Manager->IsCanvasOverUI(X, Y);
}

bool FPersonalNewInterface::IsMouseOverUI(const AACEPlayerController* Controller)
{
	return Controller && Controller->IsMouseOverBlockingUI();
}

void FPersonalNewInterface::StopAutoRun(AACEPlayerController* Controller)
{
	if (Controller)
	{
		Controller->bAutoRun = false;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Stage D3: the retail inventory's steps for the Backpack page

bool FPersonalNewInterface::IsVendorOpen(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->OpenVendorGuid != 0;
}

bool FPersonalNewInterface::CanAddToSellList(const UACEUIGameplayBinder* Binder, int32 Guid)
{
	return Binder && Binder->OpenVendorGuid != 0 && Binder->CanStageVendorSellItem(Guid);
}

void FPersonalNewInterface::AddToSellList(UACEUIGameplayBinder* Binder, int32 Guid)
{
	if (Binder)
	{
		Binder->AddInventoryGuidToVendorSellCart(Guid, INDEX_NONE);
	}
}

bool FPersonalNewInterface::IsInSellList(const UACEUIGameplayBinder* Binder, int32 Guid)
{
	return Binder && Binder->VendorSellCart.ContainsByPredicate([Guid](const TPair<int32, int32>& Entry) { return Entry.Value == Guid; });
}

void FPersonalNewInterface::DropOnGround(UACEUIGameplayBinder* Binder, int32 Guid)
{
	FACEWorldObject Item;
	if (Binder && Binder->Client && Binder->Client->GetWorldObject(Guid, Item))
	{
		Binder->DropInventoryAmount(Guid, FMath::Max(1, Item.StackSize));
	}
}

int64 FPersonalNewInterface::WieldLocation(const UACEUIGameplayBinder* Binder, int32 Guid, int64 PreferredMask)
{
	FACEWorldObject Item;
	if (!Binder || !Binder->Client || !Binder->Client->GetWorldObject(Guid, Item))
	{
		return 0;
	}
	return ACEEquipmentRules::ResolveWieldLocation(*Binder->Client, Item, PreferredMask);
}

int32 FPersonalNewInterface::UpperWornItem(const UACEUIGameplayBinder* Binder, int64 Mask)
{
	return Binder ? Binder->FindUpperEquippedItem(Mask) : 0;
}

void FPersonalNewInterface::UseOnCharacter(UACEUIGameplayBinder* Binder, int32 Guid)
{
	if (!Binder || !Binder->Client || Guid == 0)
	{
		return;
	}
	// His doll's target on the model with its slots hidden (ResolvePaperDollUseTarget): the character.
	if (!Binder->PendingUseWithSourceGuid)
	{
		Binder->PendingUseWithSourceGuid = Guid;
	}
	Binder->TryCompletePendingUseWithTarget(Binder->Client->GetPlayerGuid());
}

// ---------------------------------------------------------------------------------------------------------------------------
// Stage D3 1b: retail's windows and drags

void FPersonalNewInterface::DropInWorld(UACEUIGameplayBinder* Binder, int32 Guid, int32 Amount, FVector2D Absolute)
{
	if (Binder)
	{
		Binder->DropInventoryInWorld(Guid, FMath::Max(1, Amount), Absolute);
	}
}

uint8 FPersonalNewInterface::RetailTargetAt(const UACEUIGameplayBinder* Binder, FVector2D Absolute, int32& OutContainer)
{
	using PersonalUIBackpack::ERetailKind;
	OutContainer = 0;
	const UACEUICanvasWidget* Canvas = Binder ? Binder->Canvas.Get() : nullptr;
	const UACEUIElementManager* Manager = Binder ? Binder->Manager.Get() : nullptr;
	if (!Canvas || !Manager || !IsRetailWindowAt(Binder, Absolute))
	{
		return uint8(ERetailKind::None);
	}
	const FVector2D Local = Canvas->GetCachedGeometry().AbsoluteToLocal(Absolute);
	auto Exposed = [&](const TCHAR* Name) { return Canvas->IsElementExposedAt(Manager->FindElementByName(Name), Local); };
	// In retail's own order (UACEUIGameplayBinder::TryFinishInventoryDrag).
	if (Binder->HitTestShortcutSlot(Local) != INDEX_NONE)
	{
		return uint8(ERetailKind::Shortcut);
	}
	if (Exposed(TEXT("InventoryButton")))
	{
		return uint8(ERetailKind::Inventory);
	}
	if (Binder->OpenVendorGuid != 0 && (Exposed(TEXT("Vendor")) || Exposed(TEXT("VendorPanel")) || Exposed(TEXT("RootGameplay_FloatyEnvPanel_Field"))))
	{
		return uint8(ERetailKind::VendorSell);
	}
	FString DollName;
	int64 DollMask = 0;
	if (Binder->HitTestDollSlot(Absolute, DollName, DollMask))
	{
		return uint8(ERetailKind::Doll);
	}
	if (Binder->bTradeOpen && (Exposed(TEXT("SecureTrade")) || Exposed(TEXT("TradePanel")) || Exposed(TEXT("TradeSelfItemsList"))
		|| Exposed(TEXT("TradeOtherItemsList")) || Exposed(TEXT("RootGameplay_FloatyEnvPanel_Field"))))
	{
		return uint8(ERetailKind::Trade);
	}
	if (Binder->IsPointerOverInventoryPanel(Local))
	{
		return uint8(ERetailKind::Inventory);
	}
	// The loot and chest window: only its item list and its pack places take an item (elsewhere on it retail would drop the
	// item on the ground).
	if (Binder->OpenLootContainerGuid != 0)
	{
		bool bOnPack = false;
		for (int32 I = 0; I < Binder->ExtPackSlots.Num(); ++I)
		{
			bOnPack |= Binder->ExtPackSlots[I] && Binder->ExtPackSlots[I]->IsVisible() && Canvas->IsWidgetExposedAt(Binder->ExtPackSlots[I], Absolute);
		}
		const TSharedPtr<FACEUIElement> List = Manager->FindElementUnder(TEXT("ExternalContainer"), TEXT("Ext_Container_ItemList"));
		if (bOnPack || (List && Canvas->IsElementExposedAt(List, Local)))
		{
			OutContainer = Binder->OpenLootSelectedPackGuid ? Binder->OpenLootSelectedPackGuid : Binder->OpenLootContainerGuid;
			return uint8(ERetailKind::Container);
		}
	}
	return uint8(ERetailKind::None);
}

void FPersonalNewInterface::DropOnRetail(UACEUIGameplayBinder* Binder, int32 Guid, int32 Amount, int32 IconDid, FVector2D Absolute)
{
	FACEWorldObject Item;
	if (!Binder || !Binder->Canvas || !Binder->Client || !Binder->Client->GetWorldObject(Guid, Item))
	{
		return;
	}
	// The state of retail's own drag of this item, past its threshold, then retail's release at the point.
	Binder->InvDragGuid = Guid;
	Binder->InvDragAmount = FMath::Clamp(Amount, 1, FMath::Max(1, Item.StackSize));
	Binder->InvDragShortcutSlot = INDEX_NONE;
	Binder->bInvDragFromVendorSell = Binder->bInvDragFromSalvage = Binder->bInvDragFromHouse = false;
	Binder->InvDragIconDid = IconDid ? IconDid : Item.IconId;
	Binder->InvDragSourcePack = Item.ContainerId;
	Binder->InvDragSourceSlot = INDEX_NONE;
	Binder->InvDragPackSlotIndex = INDEX_NONE;
	const FVector2D Local = Binder->Canvas->GetCachedGeometry().AbsoluteToLocal(Absolute);
	Binder->InvDragStartLocal = Local;
	Binder->bInvDragPending = true;
	Binder->bInvDragActive = true;
	Binder->bInvDoubleClickPending = false;
	Binder->TryFinishInventoryDrag(Local);
}

bool FPersonalNewInterface::DropSpellOnRetail(UACEUIGameplayBinder* Binder, int32 SpellId, FVector2D Absolute)
{
	if (!Binder || !Binder->Canvas || !Binder->Client || SpellId == 0)
	{
		return false;
	}
	// Stage E2: the state of retail's own drag of this spell from its spellbook (no bar slot to give back), past its threshold,
	// then retail's release at the point.
	const FVector2D Local = Binder->Canvas->GetCachedGeometry().AbsoluteToLocal(Absolute);
	Binder->SpellDragId = SpellId;
	Binder->SpellDragIconDid = 0;
	Binder->SpellDragSourceBarSlot = INDEX_NONE;
	Binder->SpellDragSourceBar = Binder->Client->GetActiveSpellBar();
	Binder->SpellDragStartLocal = Local;
	Binder->bSpellDragPending = true;
	Binder->bSpellDragActive = true;
	return Binder->TryFinishSpellDrag(Local);
}

void FPersonalNewInterface::SyncRetailSpellbookFilters(UACEUIGameplayBinder* Binder, uint32 Filters)
{
	if (!Binder)
	{
		return;
	}
	Binder->SpellbookSchoolFilterMask = ACESpellbookFilters::Schools(Filters);
	Binder->SpellbookLevelFilterMask = ACESpellbookFilters::Levels(Filters);
	Binder->SpellbookScrollOffset = 0;
}

bool FPersonalNewInterface::AddSpellToRetailBar(UACEUIGameplayBinder* Binder, int32 SpellId)
{
	if (!Binder || !Binder->Client || SpellId == 0)
	{
		return false;
	}
	// Two clicks on the spell at one place, as retail's spellbook row gets them; the second is retail's double click.
	Binder->LastSpellbookClickId = 0;
	const FVector2D Local(-1.0, -1.0);
	for (int32 Click = 0; Click < 2; ++Click)
	{
		Binder->SpellDragId = SpellId;
		Binder->SpellDragIconDid = 0;
		Binder->SpellDragSourceBarSlot = INDEX_NONE;
		Binder->SpellDragSourceBar = Binder->Client->GetActiveSpellBar();
		Binder->SpellDragStartLocal = Local;
		Binder->bSpellDragPending = true;
		Binder->bSpellDragActive = false;
		Binder->TryFinishSpellDrag(Local);
	}
	return true;
}

bool FPersonalNewInterface::SpellBarSlotCenter(const UACEUIGameplayBinder* Binder, int32 Slot, FVector2D& OutAbsolute)
{
	if (!Binder || !Binder->SpellBarSlotBgs.IsValidIndex(Slot))
	{
		return false;
	}
	const UBorder* Border = Binder->SpellBarSlotBgs[Slot];
	if (!Border || Border->GetVisibility() == ESlateVisibility::Collapsed || Border->GetVisibility() == ESlateVisibility::Hidden)
	{
		return false;
	}
	const FGeometry& G = Border->GetCachedGeometry();
	if (G.GetLocalSize().X <= 0.f)
	{
		return false;
	}
	OutAbsolute = FVector2D(G.LocalToAbsolute(G.GetLocalSize() / 2.f));
	return true;
}

void FPersonalNewInterface::AddToTrade(UACEUIGameplayBinder* Binder, int32 Guid, int32 Amount)
{
	if (Binder && Binder->bTradeOpen)
	{
		Binder->AddInventoryGuidToTrade(Guid, FMath::Max(1, Amount));
	}
}

bool FPersonalNewInterface::IsInTrade(const UACEUIGameplayBinder* Binder, int32 Guid)
{
	return Binder && Binder->Client && Binder->Client->GetTradeSelfItems().Contains(Guid);
}

bool FPersonalNewInterface::GetRetailDrag(const UACEUIGameplayBinder* Binder, int32& OutItem, int32& OutAmount, int32& OutShortcutSlot, int32& OutFromList)
{
	if (!Binder || !Binder->bInvDragPending || !Binder->bInvDragActive || Binder->InvDragGuid == 0)
	{
		return false;
	}
	OutItem = Binder->InvDragGuid;
	OutAmount = Binder->InvDragAmount;
	OutShortcutSlot = Binder->InvDragShortcutSlot;
	OutFromList = Binder->bInvDragFromVendorSell ? 1
		: (Binder->bInvDragFromSalvage || Binder->bInvDragFromHouse || Binder->InvDragPackSlotIndex != INDEX_NONE) ? 2 : 0;
	return true;
}

void FPersonalNewInterface::CancelRetailDrag(UACEUIGameplayBinder* Binder)
{
	if (Binder)
	{
		Binder->CancelInventoryDrag();
	}
	// The canvas captured the mouse on the press; its capture ends here (its handler cancels its drag too).
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().ReleaseAllPointerCapture();
	}
}

void FPersonalNewInterface::RemoveFromSellList(UACEUIGameplayBinder* Binder, int32 Guid)
{
	if (!Binder)
	{
		return;
	}
	Binder->VendorSellCart.RemoveAll([Guid](const TPair<int32, int32>& Entry) { return Entry.Value == Guid; });
	if (Binder->VendorSellSelectedGuid == Guid)
	{
		Binder->VendorSellSelectedGuid = 0;
	}
	Binder->RefreshVendorOverlays();
	Binder->RefreshInventoryOverlays();
}

void FPersonalNewInterface::RemoveShortcut(UACEUIGameplayBinder* Binder, int32 Slot)
{
	if (Binder && Binder->Client && Slot != INDEX_NONE)
	{
		Binder->Client->SendRemoveShortcut(Slot);
		Binder->RefreshShortcutOverlays();
		Binder->RefreshInventoryOverlays();
	}
}

bool FPersonalNewInterface::RetailElementCenter(const UACEUIGameplayBinder* Binder, const FString& Name, FVector2D& OutAbsolute)
{
	const UACEUICanvasWidget* Canvas = Binder ? Binder->Canvas.Get() : nullptr;
	const UACEUIElementManager* Manager = Binder ? Binder->Manager.Get() : nullptr;
	const TSharedPtr<FACEUIElement> Element = Manager ? Manager->FindElementByName(Name) : nullptr;
	if (!Canvas || !Element || !Element->bVisible)
	{
		return false;
	}
	// The element's box in the canvas's own units (as TryFinishInventoryDrag compares it with the pointer).
	const FVector2D Middle = FVector2D(Element->GetScreenOrigin()) + FVector2D(Element->Width, Element->Height) * 0.5;
	OutAbsolute = FVector2D(Canvas->GetCachedGeometry().LocalToAbsolute(Middle));
	return true;
}

bool FPersonalNewInterface::ClickRetailElement(UACEUIGameplayBinder* Binder, const FString& Name)
{
	UACEUIElementManager* Manager = Binder ? Binder->Manager.Get() : nullptr;
	const TSharedPtr<FACEUIElement> Element = Manager ? Manager->FindElementByName(Name) : nullptr;
	if (!Element)
	{
		return false;
	}
	Binder->OnElementActivated(Element);
	return true;
}

bool FPersonalNewInterface::IsRetailElementShown(const UACEUIGameplayBinder* Binder, const FString& Name)
{
	const UACEUIElementManager* Manager = Binder ? Binder->Manager.Get() : nullptr;
	const TSharedPtr<FACEUIElement> Element = Manager ? Manager->FindElementByName(Name) : nullptr;
	return Element.IsValid() && Element->bVisible;
}

bool FPersonalNewInterface::BeginRetailDrag(UACEUIGameplayBinder* Binder, int32 Guid, FVector2D Absolute)
{
	FACEWorldObject Item;
	if (!Binder || !Binder->Canvas || !Binder->Client || !Binder->Client->GetWorldObject(Guid, Item))
	{
		return false;
	}
	const FVector2D Local = Binder->Canvas->GetCachedGeometry().AbsoluteToLocal(Absolute);
	Binder->InvDragGuid = Guid;
	Binder->InvDragAmount = FMath::Max(1, Item.StackSize);
	Binder->InvDragShortcutSlot = INDEX_NONE;
	Binder->bInvDragFromVendorSell = Binder->bInvDragFromSalvage = Binder->bInvDragFromHouse = false;
	Binder->InvDragIconDid = Item.IconId;
	Binder->InvDragSourcePack = Item.ContainerId;
	Binder->InvDragSourceSlot = INDEX_NONE;
	Binder->InvDragPackSlotIndex = INDEX_NONE;
	Binder->InvDragStartLocal = Local;
	Binder->bInvDragPending = true;
	Binder->bInvDragActive = true;
	Binder->bInvDoubleClickPending = false;
	Binder->UpdateInventoryDrag(Local);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Stage E3 1b: the open book through the session's own steps (the friend line in FACESession), and retail's journal

namespace PersonalNewInterfaceBooks
{
	int32& WritesSent()
	{
		static int32 N = 0;
		return N;
	}

	FString& LastWrite()
	{
		static FString Text;
		return Text;
	}

	void Count(const FACESession& Session)
	{
		++WritesSent();
		LastWrite() = FPersonalNewInterface::PendingBookWriteForTests(Session);
	}
}

int32 FPersonalNewInterface::BookWritesSentForTests()
{
	return PersonalNewInterfaceBooks::WritesSent();
}

FString FPersonalNewInterface::LastBookWriteForTests()
{
	return PersonalNewInterfaceBooks::LastWrite();
}

void FPersonalNewInterface::SendDesiredComponent(FACESession& Session, int32 Wcid, int32 Amount)
{
	if (Session.State != EACESessionState::InWorld || Wcid == 0)
	{
		return;
	}
	const int32 Keep = FMath::Max(0, Amount);
	if (Keep > 0)
	{
		Session.DesiredComponents.Add(Wcid, Keep);
	}
	else
	{
		Session.DesiredComponents.Remove(Wcid);
	}
	FACEBinaryWriter W;
	W.WriteUInt32(uint32(Wcid));
	W.WriteUInt32(uint32(Keep));
	Session.SendGameAction(ACEGameAction::SetDesiredComponentLevel, W.GetData(), ACEQueue::WeenieQueue);
}

bool FPersonalNewInterface::SaveBookPage(FACESession& Session, int32 NextPage)
{
	// As FACESession::SaveBookPage, without its delete of the player's blank page: only a change is sent.
	if (!Session.CanEditBookPage())
	{
		return false;
	}
	const FString Text = Session.GetBookPageText();
	if (Text == Session.Book.Pages[Session.Book.CurrentPage])
	{
		return false;
	}
	Session.BookWriteAction = ACEGameAction::BookModifyPage;
	Session.BookWritePage = Session.Book.CurrentPage;
	Session.BookNextPage = NextPage;
	Session.BookWriteText = Text;
	Session.BookWriteRequestedAt = FPlatformTime::Seconds();
	FACEBinaryWriter W;
	W.WriteInt32(Session.Book.BookGuid);
	W.WriteInt32(Session.BookWritePage);
	W.WriteString16L(Text);
	Session.SendGameAction(Session.BookWriteAction, W.GetData(), ACEQueue::WeenieQueue);
	PersonalNewInterfaceBooks::Count(Session);
	return true;
}

bool FPersonalNewInterface::TurnBookPage(FACESession& Session, int32 PageIndex)
{
	// As FACESession::TurnBookPage within the pages the book has; the shown page is sent first when it changed.
	Session.CheckBookWriteTimeout();
	const FACEBookInfo& Book = Session.Book;
	if (Session.State != EACESessionState::InWorld || !Book.bOpen || Session.BookWriteAction || Session.bBookRefreshRequired
		|| !Book.Pages.IsValidIndex(PageIndex) || PageIndex == Book.CurrentPage)
	{
		return false;
	}
	if (Session.PendingBookPage != INDEX_NONE && FPlatformTime::Seconds() - Session.BookPageRequestedAt < 5.0)
	{
		return false;
	}
	if (!SaveBookPage(Session, PageIndex))
	{
		Session.OpenBookPage(PageIndex);
	}
	Session.OnBookChanged.Broadcast();
	return true;
}

bool FPersonalNewInterface::AddBookPage(FACESession& Session)
{
	// The page after the last, as retail's Next from the last page adds one; never at the book's limit (the server would not answer).
	Session.CheckBookWriteTimeout();
	const FACEBookInfo& Book = Session.Book;
	if (Session.State != EACESessionState::InWorld || !Book.bOpen || Session.BookWriteAction || Session.bBookRefreshRequired
		|| Book.NumPages >= Book.MaxPages)
	{
		return false;
	}
	if (!SaveBookPage(Session, Book.NumPages))
	{
		Session.OpenBookPage(Book.NumPages);
		PersonalNewInterfaceBooks::Count(Session);
	}
	Session.OnBookChanged.Broadcast();
	return true;
}

bool FPersonalNewInterface::CanDeleteBookPage(const FACESession& Session)
{
	const FACEBookInfo& Book = Session.Book;
	if (Session.State != EACESessionState::InWorld || !Session.PlayerGuid || !Book.bOpen || Session.BookWriteAction || Session.bBookRefreshRequired
		|| !Book.Pages.IsValidIndex(Book.CurrentPage) || !Book.PageAuthors.IsValidIndex(Book.CurrentPage))
	{
		return false;
	}
	const FACEBookPageAuthor& Author = Book.PageAuthors[Book.CurrentPage];
	return Author.Guid == Session.PlayerGuid || Author.bIgnoreAuthor;
}

bool FPersonalNewInterface::CanAskDeleteBookPage(const FACESession& Session)
{
	// As CanDeleteBookPage, but a write or the book's read-again does not make it unavailable: the press on Delete Page sends the typed
	// page, so the button must not go grey between press and release (the delete waits for the answer). A delete of the page itself
	// waiting: the shown page is going away, so not again.
	const FACEBookInfo& Book = Session.Book;
	if (Session.State != EACESessionState::InWorld || !Session.PlayerGuid || !Book.bOpen || Session.BookWriteAction == ACEGameAction::BookDeletePage
		|| !Book.Pages.IsValidIndex(Book.CurrentPage) || !Book.PageAuthors.IsValidIndex(Book.CurrentPage))
	{
		return false;
	}
	const FACEBookPageAuthor& Author = Book.PageAuthors[Book.CurrentPage];
	return Author.Guid == Session.PlayerGuid || Author.bIgnoreAuthor;
}

bool FPersonalNewInterface::DeleteBookPage(FACESession& Session)
{
	Session.CheckBookWriteTimeout();
	if (!CanDeleteBookPage(Session))
	{
		return false;
	}
	// The session's own delete (its answer removes the page and shows BookNextPage, moved back by one when it came after it).
	const FACEBookInfo& Book = Session.Book;
	const int32 Page = Book.CurrentPage;
	const int32 Next = Page + 1 < Book.NumPages ? Page + 1 : FMath::Max(0, Page - 1);
	Session.bBookDraft = false;
	Session.BookDraft.Reset();
	Session.BookWriteAction = ACEGameAction::BookDeletePage;
	Session.BookWritePage = Page;
	Session.BookNextPage = Next;
	Session.BookWriteText.Reset();
	Session.BookWriteRequestedAt = FPlatformTime::Seconds();
	FACEBinaryWriter W;
	W.WriteInt32(Book.BookGuid);
	W.WriteInt32(Page);
	Session.SendGameAction(Session.BookWriteAction, W.GetData(), ACEQueue::WeenieQueue);
	PersonalNewInterfaceBooks::Count(Session);
	Session.OnBookChanged.Broadcast();
	return true;
}

bool FPersonalNewInterface::IsBookPageChanged(const FACESession& Session)
{
	const FACEBookInfo& Book = Session.Book;
	return Session.bBookDraft && Book.Pages.IsValidIndex(Book.CurrentPage) && Session.BookDraft != Book.Pages[Book.CurrentPage];
}

bool FPersonalNewInterface::IsBookRefreshRequired(const FACESession& Session)
{
	return Session.bBookRefreshRequired;
}

bool FPersonalNewInterface::CanWriteBook(const FACESession& Session)
{
	const FACEBookInfo& Book = Session.Book;
	if (!Book.bOpen || !Session.PlayerGuid)
	{
		return false;
	}
	if (Book.NumPages < Book.MaxPages)
	{
		return true;
	}
	return Book.PageAuthors.ContainsByPredicate([&Session](const FACEBookPageAuthor& A) { return A.Guid == Session.PlayerGuid || A.bIgnoreAuthor; });
}

void FPersonalNewInterface::CloseBook(FACESession& Session)
{
	// As FACESession::ClearBook, with the page sent only when it changed.
	SaveBookPage(Session, INDEX_NONE);
	Session.ResetBookEditing();
	Session.Book = FACEBookInfo();
	Session.PendingBookPage = INDEX_NONE;
	Session.BookPageRequestedAt = 0.0;
	Session.OnBookChanged.Broadcast();
}

void FPersonalNewInterface::ReloadRetailJournal(UACEUIGameplayBinder* Binder)
{
	// Retail's journal reads its file when its path differs from the one it read (RefreshJournalOverlays).
	if (Binder)
	{
		Binder->JournalFile.Reset();
	}
}

bool FPersonalNewInterface::WillRetailJournalReload(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->JournalFile.IsEmpty();
}

void FPersonalNewInterface::SetRetailJournalRootForTests(UACEUIGameplayBinder* Binder, const FString& Root)
{
	if (Binder)
	{
		Binder->JournalStorageRoot = Root;
		Binder->JournalFile.Reset();
	}
}

TArray<FString> FPersonalNewInterface::RetailJournalTitlesForTests(const UACEUIGameplayBinder* Binder)
{
	TArray<FString> Out;
	if (Binder)
	{
		for (const auto& Page : Binder->JournalPages)
		{
			Out.Add(Page.Title);
		}
	}
	return Out;
}

void FPersonalNewInterface::SetBookForTests(FACESession& Session, int32 PlayerGuid, const FACEBookInfo& Book)
{
	Session.State = EACESessionState::InWorld;
	Session.PlayerGuid = PlayerGuid;
	Session.ResetBookEditing();
	Session.Book = Book;
	Session.PendingBookPage = INDEX_NONE;
	Session.BookPageRequestedAt = 0.0;
}

FString FPersonalNewInterface::PendingBookWriteForTests(const FACESession& Session)
{
	switch (Session.BookWriteAction)
	{
	case ACEGameAction::BookModifyPage:
		return FString::Printf(TEXT("modify %d '%s' then %d"), Session.BookWritePage, *Session.BookWriteText, Session.BookNextPage);
	case ACEGameAction::BookAddPage:
		return FString::Printf(TEXT("add %d"), Session.BookWritePage);
	case ACEGameAction::BookDeletePage:
		return FString::Printf(TEXT("delete %d then %d"), Session.BookWritePage, Session.BookNextPage);
	default:
		return FString();
	}
}

void FPersonalNewInterface::AnswerBookWriteForTests(FACESession& Session, bool bSuccess)
{
	const uint32 Action = Session.BookWriteAction;
	if (!Action)
	{
		return;
	}
	const uint32 Event = Action == ACEGameAction::BookAddPage ? ACEGameEvent::BookAddPageResponse
		: Action == ACEGameAction::BookDeletePage ? ACEGameEvent::BookDeletePageResponse : ACEGameEvent::BookModifyPageResponse;
	FACEBinaryWriter W;
	W.WriteInt32(Session.Book.BookGuid);
	W.WriteInt32(Session.BookWritePage);
	W.WriteUInt32(bSuccess ? 1u : 0u);
	FACEBinaryReader R(W.GetData());
	Session.HandleBookWriteResponse(Event, R);
	if (Action == ACEGameAction::BookAddPage && bSuccess)
	{
		// The book data the session asks for after an add (with the page's permissions): taken as the session has it.
		Session.bBookRefreshRequired = false;
	}
}

void FPersonalNewInterface::SetBookRefreshForTests(FACESession& Session, bool bRequired)
{
	Session.bBookRefreshRequired = bRequired;
}

void FPersonalNewInterface::HandleSquelchDBForTests(FACESession& Session, const TArray<uint8>& Payload)
{
	FACEBinaryReader R(Payload);
	Session.HandleSetSquelchDB(R);
}

void FPersonalNewInterface::HandleGameMessageForTests(FACESession& Session, const TArray<uint8>& MessageBytes)
{
	Session.HandleGameMessage(MessageBytes);
}

void FPersonalNewInterface::SetInWorldForTests(FACESession& Session, int32 PlayerGuid)
{
	Session.State = EACESessionState::InWorld;
	Session.PlayerGuid = PlayerGuid;
}

void FPersonalNewInterface::AddWorldObjectForTests(FACESession& Session, const FACEWorldObject& Object)
{
	Session.WorldObjects.Add(Object.Guid, Object);
}

const FACEPlayerVitals& FPersonalNewInterface::PlayerVitalsForTests(const FACESession& Session)
{
	return Session.PlayerVitals;
}

FACEPlayerVitals& FPersonalNewInterface::MutablePlayerVitalsForTests(FACESession& Session)
{
	return Session.PlayerVitals;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Stage E4: Send Tell

bool FPersonalNewInterface::StartTell(UACEUIGameplayBinder* Binder, const FString& Text)
{
	// Own chat windows: while the own main chat window shows, the text goes into its input (his entry is hidden).
	if (PersonalUIChat::IsShown())
	{
		PersonalUIChat::StartTell(Text);
		return true;
	}
	// As retail's TellButton: the text in the chat input (the chat entry's own setter when it is the client's), then the keyboard.
	if (!Binder || !Binder->ChatEntry)
	{
		return false;
	}
	if (UACEChatEntry* Chat = Cast<UACEChatEntry>(Binder->ChatEntry))
	{
		Chat->SetChatText(Text);
	}
	else
	{
		Binder->ChatEntry->SetText(FText::FromString(Text));
	}
	Binder->FocusChatEntry();
	return true;
}

FString FPersonalNewInterface::ChatInputForTests(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->ChatEntry ? Binder->ChatEntry->GetText().ToString() : FString();
}

void FPersonalNewInterface::SetChatEntryForTests(UACEUIGameplayBinder* Binder, UEditableTextBox* Entry)
{
	if (Binder)
	{
		Binder->ChatEntry = Entry;
	}
}
