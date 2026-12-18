#pragma once

#include "CoreMinimal.h"
#include "HAL/IConsoleManager.h"

/**
 * An option row (ACERuntimeOptions) and a console variable that are one setting, so the options pages and the
 * Development Dashboard switch the same thing. The option holds the value; a change of the variable is written to it.
 * For static objects.
 */
class FPersonalOptionVariable
{
public:
	FPersonalOptionVariable(const TCHAR* VariableName, const TCHAR* InOptionKey, bool bDefault, const TCHAR* Help);
	/** The option's value. Brings the variable in line with it. Game thread only. */
	bool IsOn();

private:
	void OnVariableChanged(IConsoleVariable* Changed);
	const TCHAR* OptionKey;
	TAutoConsoleVariable<int32> Variable;
};
