// The target bar in the retail toolbar's layout: the retail toolbar's own steps, called through the binder's friend line
// (FPersonalNewInterface). Nothing here copies retail's logic; each helper calls the binder's function or reads its state.
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "ACETypes.h"
#include "ACESession.h"
#include "UI/ACEUIGameplayBinder.h"

int32 FPersonalNewInterface::CombatModeOf(const UACEUIGameplayBinder* Binder)
{
	return Binder ? Binder->CombatMode : int32(ACECombatMode::NonCombat);
}

bool FPersonalNewInterface::ClickStance(UACEUIGameplayBinder* Binder)
{
	if (!Binder)
	{
		return false;
	}
	// The four stance buttons are stacked on the retail toolbar and only the current mode's shows (SyncCombatModeButtons); a click
	// on it is retail's own (HandleNamedClick: peace to the held weapon's mode, a combat mode back to peace).
	const int32 Mode = Binder->CombatMode;
	const TCHAR* Button = Mode == int32(ACECombatMode::Melee) ? TEXT("MeleeModeButton")
		: Mode == int32(ACECombatMode::Missile) ? TEXT("MissileModeButton")
		: Mode == int32(ACECombatMode::Magic) ? TEXT("MagicModeButton")
		: TEXT("PeaceModeButton");
	return ClickRetailElement(Binder, Button);
}

void FPersonalNewInterface::UseSelected(UACEUIGameplayBinder* Binder)
{
	if (Binder)
	{
		Binder->UseSelectedObject();
	}
}

void FPersonalNewInterface::ExamineSelected(UACEUIGameplayBinder* Binder)
{
	if (Binder)
	{
		// Stage G: the new examine window toggles as retail's (retail's own reads its hidden window as closed and asks again).
		const bool bWasShowing = PersonalUIExamine::IsShowingSelection();
		Binder->ExamineSelectedObject();
		if (bActive)
		{
			PersonalUIExamine::OnExamineCommand(bWasShowing, TEXT("the target window's glass"));
		}
	}
}

int32 FPersonalNewInterface::AmmoCount(UACEUIGameplayBinder* Binder)
{
	const TSharedPtr<FACESession> Session = Binder && Binder->Client ? Binder->Client->GetSession() : nullptr;
	if (!Session || Binder->CombatMode != int32(ACECombatMode::Missile))
	{
		return 0;
	}
	// Retail writes the count on its missile button every tick (SyncCombatAmmoCount), but only while its toolbar is shown (its text
	// is collapsed with the window), so it cannot be read back from there. The same two lookups as that function
	// (gmToolbarUI::UpdateAmmoID): a stack of thrown weapons, else the readied ammo.
	const FACEWorldObject* Ammo = Session->FindEquippedItem(ACEEquipMask::MissileWeapon);
	if (!Ammo || Ammo->MaxStackSize <= 1)
	{
		Ammo = Session->FindEquippedItem(ACEEquipMask::MissileAmmo);
	}
	return Ammo ? FMath::Max(1, Ammo->StackSize) : 0;
}

void FPersonalNewInterface::PutInMainPack(UACEUIGameplayBinder* Binder, int32 Guid, int32 Amount)
{
	if (!Binder || !Binder->Client || Guid == 0)
	{
		return;
	}
	// As TryFinishInventoryDrag on the retail toolbar's bag (gmToolbarUI::HandleDrop): retail's trade check, then the main pack at
	// place 0.
	if (Binder->Client->GetTradeSelfItems().Contains(Guid))
	{
		Binder->PostInventorySystemMessage(TEXT("Remove that item from the trade before moving it."));
		return;
	}
	if (Guid != Binder->Client->GetPlayerGuid())
	{
		Binder->MoveInventoryAmount(Guid, Binder->Client->GetPlayerGuid(), 0, FMath::Max(1, Amount));
	}
}
