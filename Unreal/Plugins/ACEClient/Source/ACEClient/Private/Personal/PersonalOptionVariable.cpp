#include "Personal/PersonalOptionVariable.h"
#include "ACERuntimeOptions.h"

FPersonalOptionVariable::FPersonalOptionVariable(const TCHAR* VariableName, const TCHAR* InOptionKey, bool bDefault, const TCHAR* Help)
	: OptionKey(InOptionKey), Variable(VariableName, bDefault ? 1 : 0, Help)
{
	Variable->SetOnChangedCallback(FConsoleVariableDelegate::CreateRaw(this, &FPersonalOptionVariable::OnVariableChanged));
}

bool FPersonalOptionVariable::IsOn()
{
	const bool bOn = ACERuntimeOptions::Get(OptionKey) > .5f;
	// The variable's callback finds the option as it is and writes nothing.
	if ((Variable.GetValueOnGameThread() != 0) != bOn) Variable->SetWithCurrentPriority(bOn ? 1 : 0);
	return bOn;
}

void FPersonalOptionVariable::OnVariableChanged(IConsoleVariable* Changed)
{
	const bool bOn = Changed->GetInt() != 0;
	if ((ACERuntimeOptions::Get(OptionKey) > .5f) != bOn) ACERuntimeOptions::Set(OptionKey, bOn ? 1.f : 0.f);
}
