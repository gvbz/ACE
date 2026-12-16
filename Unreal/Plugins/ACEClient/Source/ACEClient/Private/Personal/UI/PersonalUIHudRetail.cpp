// New interface, stage F (2026-11-29): what the pieces during play read and call in the retail interface, through the binder's
// friend line (FPersonalNewInterface), and the hooks of the two marked lines (notices, the world hover name). Run 2: the combat
// bar's and the jump meter's reads and actions on the binder's combat state.
#include "Personal/UI/PersonalNewInterface.h"
#include "ACEClientSubsystem.h"
#include "ACEGameEngine.h"
#include "ACEPlayerController.h"
#include "ACEOpcodes.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformTime.h"
#include "Mods/ACEActionDeckSubsystem.h"
#include "Personal/PersonalCamera.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIHudCombat.h"
#include "UI/ACEUICanvasWidget.h"
#include "UI/ACEUIElement.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"

bool FPersonalNewInterface::ShowVitalNumbers(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->bShowVitalNumbers;
}

bool FPersonalNewInterface::IsChessActive(const UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->bChessActive;
}

bool FPersonalNewInterface::RetailElementRect(const UACEUIGameplayBinder* Binder, const FString& Name, FSlateRect& OutAbsolute)
{
	const UACEUICanvasWidget* Canvas = Binder ? Binder->Canvas.Get() : nullptr;
	const UACEUIElementManager* Manager = Binder ? Binder->Manager.Get() : nullptr;
	const TSharedPtr<FACEUIElement> Element = Manager ? Manager->FindElementByName(Name) : nullptr;
	if (!Canvas || !Element || Canvas->GetCachedGeometry().GetLocalSize().X <= 0.f)
	{
		return false;
	}
	// The element's box in the canvas's own units (as RetailElementCenter), whether it is shown or not (a replaced window is hidden).
	const FVector2D Min = FVector2D(Element->GetScreenOrigin());
	const FVector2D Max = Min + FVector2D(Element->Width, Element->Height);
	const FGeometry& G = Canvas->GetCachedGeometry();
	OutAbsolute = FSlateRect(FVector2D(G.LocalToAbsolute(Min)), FVector2D(G.LocalToAbsolute(Max)));
	return Element->Width > 0 && Element->Height > 0;
}

void FPersonalNewInterface::ShowRetailNotice(UACEUIGameplayBinder* Binder, const FString& Text)
{
	if (Binder)
	{
		Binder->ShowTransientInfo(Text);
	}
	else
	{
		TakeNotice(Text);
	}
}

void FPersonalNewInterface::ToggleKeyForTests(UACEUIGameplayBinder* Binder, const FString& Page)
{
	if (Binder)
	{
		Binder->ToggleGameplayPanel(Page, FString());
	}
}

// --- Stage F run 2: the combat bar and the jump meter --------------------------------------------------------------------------

void FPersonalNewInterface::ReadCombat(const UACEUIGameplayBinder* Binder, PersonalUIHudCombat::FCombatState& Out)
{
	Out = PersonalUIHudCombat::FCombatState();
	if (!Binder)
	{
		return;
	}
	Out.bValid = true;
	Out.Mode = Binder->CombatMode;
	UACEClientSubsystem* C = Binder->Client.Get();
	// Retail reads the options from the client in the world (RefreshCombatPanelOverlays), and keeps its own copies otherwise.
	const bool bInWorld = C && C->GetSessionState() == EACESessionState::InWorld;
	Out.bAdvanced = C && C->IsCharacterOptionSet(0x0C);
	Out.bAutoRepeat = bInWorld ? C->IsCharacterOptionSet(0x00) : Binder->bCombatAutoRepeat;
	Out.bAutoTarget = bInWorld ? C->IsCharacterOptionSet(0x0D) : Binder->bCombatAutoTarget;
	Out.bViewCombat = bInWorld ? C->IsCharacterOptionSet(0x07) : Binder->bCombatViewTarget;
	UACEActionDeckSubsystem* Deck = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEActionDeckSubsystem>() : nullptr;
	Out.bDeckHides = Deck && Deck->HidesNativeBar(Binder->CombatMode);
	Out.Mark = FMath::Clamp(Binder->RequestedAttackPower, 0.f, 1.f);
	Out.Charge = FMath::Clamp(Binder->CombatPowerOrAccuracy, 0.f, 1.f);
	Out.bCharging = Binder->bCombatPowerCharging;
	Out.bRequestSent = Binder->bCombatRequestSent;
	Out.bRepeating = Binder->bCombatRepeatActive;
	Out.Height = Binder->CombatAttackHeight;
	Out.Jump = Binder->JumpChargeDisplayFraction;
}

bool FPersonalNewInterface::PressCombatHeight(UACEUIGameplayBinder* Binder, uint32 Height)
{
	// Retail's TryBeginCombatButton, after its hit test on its own (hidden) button: melee or missile, not in VR.
	if (!Binder || (Binder->PlayerController && Binder->PlayerController->IsVRActive())
		|| (Binder->CombatMode != int32(ACECombatMode::Melee) && Binder->CombatMode != int32(ACECombatMode::Missile)))
	{
		return false;
	}
	Binder->BeginCombatPowerCharge(Height, true);
	Binder->bCombatPointerHeld = true;
	return true;
}

bool FPersonalNewInterface::ReleaseCombatHeight(UACEUIGameplayBinder* Binder)
{
	return Binder && Binder->TryReleaseCombatButton();
}

void FPersonalNewInterface::SetCombatMark(UACEUIGameplayBinder* Binder, float Power)
{
	if (Binder)
	{
		Binder->RequestedAttackPower = FMath::Clamp(Power, 0.f, 1.f);
	}
}

void FPersonalNewInterface::ShowRetailCombatWindow(UACEUIGameplayBinder* Binder)
{
	if (!Binder)
	{
		return;
	}
	// As ApplyCombatModeInternal shows it for the mode (SetFloatyVisible adds the Action Deck's rule).
	const int32 Mode = Binder->CombatMode;
	const bool bAdvanced = Binder->Client && Binder->Client->IsCharacterOptionSet(0x0C);
	Binder->SetFloatyVisible(PersonalUIHudCombat::RetailCombatWindow, Mode != int32(ACECombatMode::NonCombat) && (Mode == int32(ACECombatMode::Magic) || !bAdvanced));
}

void FPersonalNewInterface::SetCombatChargeStartForTests(UACEUIGameplayBinder* Binder, double SecondsAgo)
{
	if (Binder)
	{
		Binder->CombatPowerBuildStartTime = FPlatformTime::Seconds() - SecondsAgo;
	}
}

void FPersonalNewInterface::SetPlayerControllerForTests(UACEUIGameplayBinder* Binder, AACEPlayerController* PC)
{
	if (Binder)
	{
		Binder->PlayerController = PC;
	}
}

void FPersonalNewInterface::TickCombatForTests(UACEUIGameplayBinder* Binder)
{
	if (Binder)
	{
		Binder->TickCombatAutoAttack(0.f);
		Binder->RefreshCombatPanelOverlays();
	}
}

bool FPersonalNewInterface::TakeNotice(const FString& Message)
{
	return PersonalUIHud::TakeNotice(Message);
}

bool PersonalCamera::HoverName(const AACEPlayerController* PC, const FString& Name, FVector2D CursorPixels)
{
	return PC && PersonalUIHud::TakeHoverName(Name, CursorPixels, ACEBackgroundActivity::IsWorldViewHidden(PC->GetWorld()));
}
