#include "Personal/UI/PersonalNewInterface.h"
#include "UI/ACEUIGameplayBinder.h"

// New interface, map build 2: what the World section reads from Thwargle's binder through the existing friend.

FString FPersonalNewInterface::DerethDateTime(const UACEUIGameplayBinder* Binder, double GameTicks)
{
	return Binder ? Binder->FormatDerethDateTime(GameTicks) : FString();
}
