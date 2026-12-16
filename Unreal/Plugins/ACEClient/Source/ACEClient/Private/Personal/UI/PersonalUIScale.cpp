#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "ACERuntimeOptions.h"
#include "HAL/IConsoleManager.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/ConfigCacheIni.h"

namespace PersonalUIScale
{
namespace
{
	TAutoConsoleVariable<int32> CVarInterfaceScale(TEXT("personal.InterfaceScale"), 0,
		TEXT("Interface Scale of the new interface for this run, not saved: a whole percent from 80 to 120. 0 follows the Interface Scale option."));

	int32 TestStep = 0;
	int32 LastStep = 0;
	/** Set when this run saved the first-start step, for the log line. */
	FString FirstStartNote;
	int32 WarnedConsoleValue = 0;
	/**
	 * Frame cost (2026-12-03): the option's step as read last, and the frame it was read in. Step() is asked hundreds of times a frame
	 * (every piece's paint, every size); the option is read from the settings file once a frame, and again at once after Save, Update,
	 * SetTestStep and ResetForTests. 0: not read.
	 */
	int32 CachedSavedStep = 0;
	uint64 CachedFrame = 0;
	int32 OptionReads = 0;
	/** The screen height Update last saw (0: not known), for Defaults. */
	int32 LastScreenHeight = 0;

	void ForgetSavedStep()
	{
		CachedSavedStep = 0;
	}

	int32 SavedStepThisFrame()
	{
		if (CachedSavedStep == 0 || CachedFrame != GFrameCounter)
		{
			CachedSavedStep = SavedStep();
			CachedFrame = GFrameCounter;
		}
		return CachedSavedStep;
	}

	FSimpleMulticastDelegate& ChangedDelegate()
	{
		static FSimpleMulticastDelegate Delegate;
		return Delegate;
	}

	int32 ConsoleStep()
	{
		const int32 Value = CVarInterfaceScale.GetValueOnGameThread();
		return IsStep(Value) ? Value : 0;
	}
}

int32 StepForScreenHeight(int32 Height)
{
	if (Height <= 900)
	{
		return 80;
	}
	if (Height <= 1200)
	{
		return 100;
	}
	return 120;
}

int32 NearestStep(float Percent)
{
	if (!FMath::IsFinite(Percent))
	{
		return 100;
	}
	return FMath::Clamp(FMath::RoundToInt(Percent), PersonalUISizes::MinStep, PersonalUISizes::MaxStep);
}

bool IsStep(int32 Value)
{
	return PersonalUISizes::IsStep(Value);
}

int32 NearestTextureSet(float Percent)
{
	if (!FMath::IsFinite(Percent))
	{
		return 100;
	}
	return FMath::Clamp(FMath::RoundToInt(Percent / 20.f) * 20, 80, 160);
}

bool HasSavedValue()
{
	float Value = 0.f;
	return GConfig && GConfig->GetFloat(TEXT("ACE.Presentation"), OptionKey, Value, GGameUserSettingsIni);
}

int32 SavedStep()
{
	++OptionReads;
	return NearestStep(ACERuntimeOptions::Get(OptionKey));
}

void Save(int32 InStep)
{
	ACERuntimeOptions::Set(OptionKey, float(NearestStep(float(InStep))));
	ForgetSavedStep();
	if (GConfig)
	{
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

int32 DefaultStep()
{
	// gvbz's default (2026-12-16): the Interface Scale of the profile's default layout (layouts per screen size).
	if (PersonalUIDefaultLayout::IsEnabled())
	{
		return PersonalUIDefaultLayout::InterfaceScale();
	}
	return LastScreenHeight > 0 ? StepForScreenHeight(LastScreenHeight) : 100;
}

bool SetDefault()
{
	const int32 Wanted = DefaultStep();
	if (HasSavedValue() && SavedStep() == Wanted && FMath::IsNearlyEqual(ACERuntimeOptions::Get(OptionKey), float(Wanted)))
	{
		return false;
	}
	Save(Wanted);
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Interface Scale %d%% (Defaults, screen height %d)"), Wanted, LastScreenHeight);
	return true;
}

int32 Step()
{
	if (TestStep)
	{
		return TestStep;
	}
	if (const int32 Console = ConsoleStep())
	{
		return Console;
	}
	return SavedStepThisFrame();
}

int32 OptionReadsForTests()
{
	return OptionReads;
}

FString Source()
{
	if (TestStep)
	{
		return TEXT("test");
	}
	if (ConsoleStep())
	{
		return TEXT("console");
	}
	return FirstStartNote.IsEmpty() ? FString(TEXT("option")) : FirstStartNote;
}

void Update(int32 ScreenHeight)
{
	// The option as it is now (it may have been changed outside Save, by the options' Defaults or a test).
	ForgetSavedStep();
	if (ScreenHeight > 0)
	{
		LastScreenHeight = ScreenHeight;
	}
	if (!HasSavedValue())
	{
		if (ScreenHeight <= 0)
		{
			return; // Not known yet: no step to report.
		}
		// gvbz's default (2026-12-16): the Interface Scale of the default layout chosen for the screen's size (it is chosen first, from
		// the client's picture); without his defaults (automation tests), by the height.
		const bool bLayout = PersonalUIDefaultLayout::IsEnabled();
		if (bLayout && !PersonalUIDefaultLayout::IsChosen())
		{
			return;
		}
		Save(bLayout ? PersonalUIDefaultLayout::InterfaceScale() : StepForScreenHeight(ScreenHeight));
		FirstStartNote = bLayout ? FString::Printf(TEXT("first start, default layout %s"), *PersonalUIDefaultLayout::NameOf(PersonalUIDefaultLayout::Current()))
			: FString::Printf(TEXT("first start, screen height %d"), ScreenHeight);
	}
	const int32 Console = CVarInterfaceScale.GetValueOnGameThread();
	if (Console != 0 && !IsStep(Console) && Console != WarnedConsoleValue)
	{
		UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.InterfaceScale %d is not a step (80 to 120); following the option"), Console);
	}
	WarnedConsoleValue = Console;
	const int32 Now = Step();
	if (Now != LastStep)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Interface Scale %d%% (%s)"), Now, *Source());
		LastStep = Now;
		FPersonalUIStyle::Get().SyncStep();
		ChangedDelegate().Broadcast();
	}
	// The first-start note is for the first line only; later lines say option.
	FirstStartNote.Reset();
}

FSimpleMulticastDelegate& OnChanged()
{
	return ChangedDelegate();
}

void SetTestStep(int32 InStep)
{
	TestStep = IsStep(InStep) ? InStep : 0;
	ForgetSavedStep();
	FPersonalUIStyle::Get().SyncStep();
	ChangedDelegate().Broadcast();
}

void ResetForTests()
{
	LastStep = 0;
	FirstStartNote.Reset();
	WarnedConsoleValue = 0;
	ForgetSavedStep();
}
}

void SPersonalUIScaler::Construct(const FArguments& InArgs)
{
	SDPIScaler::Construct(SDPIScaler::FArguments().DPIScale(1.f)[InArgs._Content.Widget]);
	SetVisibility(InArgs._Visibility);
}

float SPersonalUIScaler::FactorFor(float OuterScale)
{
	return PersonalUIScale::Factor() / (OuterScale > KINDA_SMALL_NUMBER && FMath::IsFinite(OuterScale) ? OuterScale : 1.f);
}

void SPersonalUIScaler::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	if (ArrangedChildren.Accepts(GetVisibility()))
	{
		const float Factor = FactorFor(AllottedGeometry.Scale);
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(ChildSlot.GetWidget(), FVector2D::ZeroVector,
			AllottedGeometry.GetLocalSize() / Factor, Factor));
	}
}

FVector2D SPersonalUIScaler::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FactorFor(LayoutScaleMultiplier) * ChildSlot.GetWidget()->GetDesiredSize();
}

float SPersonalUIScaler::GetRelativeLayoutScale(int32 ChildIndex, float LayoutScaleMultiplier) const
{
	return FactorFor(LayoutScaleMultiplier);
}
