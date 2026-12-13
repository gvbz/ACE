// New interface, Autopack: the run (PersonalUIAutopackRun.h).
#include "Personal/UI/PersonalUIAutopackRun.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIFeatures.h"

namespace PersonalUIAutopackRunData
{
	struct FRunState
	{
		/** The queue's series is the run's (cleared when it ends). */
		bool bOwn = false;
		int32 Steps = 0;
		int32 Runs = 0;
	};

	FRunState& RunState()
	{
		static FRunState S;
		return S;
	}
}

namespace PersonalUIAutopackRun
{
using namespace PersonalUIAutopackRunData;

bool CanStart()
{
	return PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::Autopack) && !PersonalUIBackpack::IsBusy() && PersonalUIAutopack::AnyRuleOn()
		&& PersonalUIBackpack::Current().bValid;
}

PersonalUIAutopack::FRunPlan PlanNow()
{
	return PersonalUIAutopack::PlanRun(PersonalUIBackpack::Current(), PersonalUIBackpack::OpenPacks(), PersonalUIAutopack::Rules(),
		[](int32 Guid, PersonalUIAutopack::FItem& Out) { return PersonalUIAutopack::ItemOf(Guid, Out); });
}

bool Start(const TCHAR* Why)
{
	if (!CanStart())
	{
		PersonalUIAutopack::Log(FString::Printf(TEXT("run not started (%s): not available"), Why));
		return false;
	}
	const PersonalUIAutopack::FRunPlan Plan = PlanNow();
	PersonalUIAutopack::Log(FString::Printf(TEXT("run (%s): %d items looked at, %d to move, %d protected, %d with no such pack, %d with a full pack: %s"), Why, Plan.Items,
		Plan.Plan.Steps.Num(), Plan.Protected, Plan.NoPack, Plan.Full, *FString::Join(Plan.Lines, TEXT("; "))));
	// One series of the Backpack's queue, as Sort's: no question; the queue's progress text, Escape and chat line.
	if (Plan.Plan.Steps.IsEmpty() || !PersonalUIBackpack::RunPlan(Plan.Plan))
	{
		return false;
	}
	FRunState& S = RunState();
	S.bOwn = true;
	S.Steps = Plan.Plan.Steps.Num();
	++S.Runs;
	PersonalUIBackpack::FQueue& Q = PersonalUIBackpack::Queue();
	TFunction<void()> Before = Q.OnFinished;
	Q.OnFinished = [Before]
	{
		if (Before)
		{
			Before();
		}
		RunState().bOwn = false;
		PersonalUIAutopack::Log(TEXT("run ended"));
	};
	return true;
}

void Stop(const TCHAR* Why)
{
	if (IsRunning())
	{
		// As Escape: no more steps are sent; the series ends once the step in progress is answered.
		PersonalUIBackpack::Queue().Stop();
		PersonalUIAutopack::Log(FString::Printf(TEXT("run stopped (%s)"), Why));
	}
}

bool IsRunning()
{
	FRunState& S = RunState();
	if (S.bOwn && !PersonalUIBackpack::IsBusy())
	{
		S.bOwn = false;
	}
	return S.bOwn;
}

FString Describe()
{
	const FRunState& S = RunState();
	return IsRunning() ? FString::Printf(TEXT("a run of %d moves in the queue (%s)"), S.Steps, *PersonalUIBackpack::Queue().GetProgressText())
		: FString::Printf(TEXT("no run (%d run so far)"), S.Runs);
}
}
