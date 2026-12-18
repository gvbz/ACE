#include "Personal/PersonalShadows.h"
#include "ACERuntimeOptions.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Personal/PersonalOptionVariable.h"

namespace PersonalShadows
{
namespace
{
	FPersonalOptionVariable OptionVariable(TEXT("personal.Shadows.Fixed"), OptionKey, true,
		TEXT("1 shadows do not change with the camera, at Shadows High and Cinematic; 0 off. The same setting as the option Fixed Shadows."));
	TAutoConsoleVariable<float> CVarRange(TEXT("personal.Shadows.Range"), 1050.f,
		TEXT("300 to 3000: how far the sun's shadow maps reach from the camera with Fixed Shadows, in meters."));
	TAutoConsoleVariable<float> CVarExponent(TEXT("personal.Shadows.Exponent"), 3.f,
		TEXT("1 to 5: how the range is split into shadow maps with Fixed Shadows. Higher is sharper near the camera and coarser far away."));
	TAutoConsoleVariable<int32> CVarTreesAlways(TEXT("personal.Shadows.TreesAlways"), 1,
		TEXT("1 trees and rocks cast whenever they are loaded, with Fixed Shadows; 0 only within the client's 200 m."));
}

bool IsOn() { return OptionVariable.IsOn() && !ACERuntimeOptions::ClassicRendering(); }

bool IsActive()
{
	static const IConsoleVariable* Quality = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ShadowQuality"));
	return IsActiveAt(IsOn(), Quality ? Quality->GetInt() : 3);
}

float RangeCm() { return FMath::Clamp(CVarRange.GetValueOnGameThread(), 300.f, 3000.f) * 100.f; }
float Exponent() { return FMath::Clamp(CVarExponent.GetValueOnGameThread(), 1.f, 5.f); }

FVector ReferencePoint(const UWorld* World, const FVector& Camera)
{
	const APlayerController* Controller = World && IsActive() ? World->GetFirstPlayerController() : nullptr;
	const APawn* Player = Controller ? Controller->GetPawn() : nullptr;
	return Player ? Player->GetActorLocation() : Camera;
}

float FloraShadowDistCm(float ClientCm)
{
	// Every loaded landblock asks in the same frame: read the settings once.
	static uint64 Frame = MAX_uint64;
	static bool bAlways = false;
	if (Frame != GFrameCounter)
	{
		Frame = GFrameCounter;
		bAlways = CVarTreesAlways.GetValueOnGameThread() != 0 && IsActive();
	}
	return bAlways ? MAX_flt : ClientCm;
}

FLayout FLayoutKeeper::Next(const FLayout& Current, bool bActive, const FLayout& Own)
{
	// Other values than the ones written last are the client's: it sets them again with a new shadow quality or sky.
	const bool bOurs = bHolding && Current == Written;
	if (!bOurs) Client = Current;
	bHolding = bActive;
	Written = Own;
	return bActive ? Own : Client;
}
}
