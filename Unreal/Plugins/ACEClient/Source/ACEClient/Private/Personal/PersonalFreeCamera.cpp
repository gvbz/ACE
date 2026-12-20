#include "Personal/PersonalFreeCamera.h"
#include "ACEClientSubsystem.h"
#include "ACEInputBindings.h"
#include "ACEPlayerController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Personal/PersonalCamera.h"
#include "Personal/PersonalDevServiceHide.h"
#include "Personal/UI/PersonalNewInterface.h"

namespace PersonalFreeCamera
{
namespace
{
	TAutoConsoleVariable<int32> CVarFly(TEXT("personal.FreeCamera"), 0,
		TEXT("1 flies a camera of its own while the character stays put, with the Development Dashboard only; 0 off. W A S D, E or the forward thumb button up, Q or the back one down, Shift faster, the wheel sets the speed, right button and mouse turn it. Off at a portal and at log off."));
	TAutoConsoleVariable<int32> CVarInvert(TEXT("personal.FreeCamera.InvertMouse"), 1,
		TEXT("1 the free camera's mouse turn is inverted up and down (the mouse moved down looks up); 0 not."));
	TAutoConsoleVariable<int32> CVarHide(TEXT("personal.FreeCamera.HideInterface"), 0,
		TEXT("1 the interface, the Development Dashboard with it, is hidden while the free camera flies; 0 shown. The Hide UI key works there too. When it ends the interface is as it was."));

	class FInput final : public IInputProcessor
	{
	public:
		explicit FInput(UPersonalFreeCameraSubsystem* InHost) : Host(InHost) {}
		virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override { return Host.IsValid() && Host->OnKey(Event.GetKey(), true, Event.GetModifierKeys()); }
		virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& Event) override { return Host.IsValid() && Host->OnKey(Event.GetKey(), false, Event.GetModifierKeys()); }
		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override { return Host.IsValid() && Host->OnMouseButton(Event.GetEffectingButton(), true, Event.GetScreenSpacePosition()); }
		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication&, const FPointerEvent& Event) override { return Host.IsValid() && Host->OnMouseButton(Event.GetEffectingButton(), true, Event.GetScreenSpacePosition()); }
		virtual bool HandleMouseButtonUpEvent(FSlateApplication&, const FPointerEvent& Event) override { return Host.IsValid() && Host->OnMouseButton(Event.GetEffectingButton(), false, Event.GetScreenSpacePosition()); }
		virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent& Event) override { return Host.IsValid() && Host->OnMouseMove(Event.GetScreenSpacePosition()); }
		virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent& Event, const FPointerEvent*) override { return Host.IsValid() && Host->OnWheel(Event.GetWheelDelta()); }
		virtual const TCHAR* GetDebugName() const override { return TEXT("PersonalFreeCamera"); }
	private:
		TWeakObjectPtr<UPersonalFreeCameraSubsystem> Host;
	};
}

UCameraComponent* Camera(const UWorld* World)
{
	const auto* Free = World ? World->GetSubsystem<UPersonalFreeCameraSubsystem>() : nullptr;
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	return Free && Free->IsFlying() && Player && Player->GetViewTarget() == Free->GetActor() ? Free->GetActor()->GetCameraComponent() : nullptr;
}

bool IsClientKey(const FKey& Key)
{
	static const TSet<FKey> Keys{EKeys::Escape, EKeys::Enter, EKeys::ScrollLock, EKeys::Tilde, EKeys::F1, EKeys::F2, EKeys::F3, EKeys::F4, EKeys::F5, EKeys::F6,
		EKeys::F7, EKeys::F8, EKeys::F9, EKeys::F10, EKeys::F11, EKeys::F12};
	return Key.IsModifierKey() || Keys.Contains(Key);
}

bool HasDashboard(const UGameInstance* Game)
{
	const auto* Plugins = Game ? Game->GetSubsystem<UACEPluginSubsystem>() : nullptr;
	return Plugins && Plugins->Plugins.ContainsByPredicate([](const TSharedPtr<FACEClientPlugin>& P) { return P && P->Id == PersonalDevServiceHide::PluginId && P->Enabled; });
}
}

bool UPersonalFreeCameraSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return PLATFORM_DESKTOP && World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UPersonalFreeCameraSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPersonalFreeCameraSubsystem, STATGROUP_Tickables);
}

void UPersonalFreeCameraSubsystem::Deinitialize()
{
	if (IsFlying()) PersonalFreeCamera::CVarFly->SetWithCurrentPriority(0);
	Stop();
	Super::Deinitialize();
}

FString UPersonalFreeCameraSubsystem::WhyNot() const
{
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	if (!PersonalFreeCamera::HasDashboard(Game)) return TEXT("it needs the Development Dashboard");
	const auto* Client = Game->GetSubsystem<UACEClientSubsystem>();
	const auto* Player = Cast<AACEPlayerController>(GetWorld()->GetFirstPlayerController());
	if (!Client || Client->GetSessionState() != EACESessionState::InWorld || !Player || !Player->GetPawn()) return TEXT("no character in the world");
	if (Player->IsWorldTransitionActive()) return TEXT("in portal space");
	return Player->IsVRActive() ? TEXT("not in VR") : FString();
}

bool UPersonalFreeCameraSubsystem::Start()
{
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (Actor || !Pawn) return Actor != nullptr;
	FVector Eye;
	FRotator Turn;
	Player->GetPlayerViewPoint(Eye, Turn);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Actor = GetWorld()->SpawnActor<ACameraActor>(Eye, FRotator(Turn.Pitch, Turn.Yaw, 0.), Params);
	if (!Actor) return false;
	UCameraComponent* Camera = Actor->GetCameraComponent();
	Camera->SetConstraintAspectRatio(false);
	// The picture as the character's camera has it.
	TInlineComponentArray<UCameraComponent*> Cameras(Pawn);
	for (const UCameraComponent* Own : Cameras)
	{
		if (!Own->IsActive()) continue;
		Camera->SetFieldOfView(Own->FieldOfView);
		Camera->PostProcessSettings = Own->PostProcessSettings;
		Camera->PostProcessBlendWeight = Own->PostProcessBlendWeight;
		break;
	}
	// The keys that are down now would keep the character going: their release would not reach it.
	Player->FlushPressedKeys();
	FPersonalNewInterface::StopAutoRun(Cast<AACEPlayerController>(Player));
	Player->SetViewTarget(Actor);
	Speed = PersonalFreeCamera::SpeedStart;
	const auto* Client = Cast<AACEPlayerController>(Player);
	bInterfaceWasHidden = Client && Client->IsDesktopInterfaceHidden();
	HideSeen = -1;
	if (FSlateApplication::IsInitialized())
	{
		Input = MakeShared<PersonalFreeCamera::FInput>(this);
		// After the client's keyboard router, which keeps a list of the keys it saw, and before everything else.
		FSlateApplication::Get().RegisterInputPreProcessor(Input, 1);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalFreeCamera: on; W A S D, E up, Q down, Shift faster, the wheel sets the speed, right button and mouse turn it"));
	return true;
}

void UPersonalFreeCameraSubsystem::Stop()
{
	if (Input && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Input);
	Input.Reset();
	Held.Reset();
	bLooking = false;
	if (!Actor) return;
	APlayerController* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (Player && Player->GetViewTarget() == Actor && Player->GetPawn()) Player->SetViewTarget(Player->GetPawn());
	// The interface as it was before, whatever the switch or the Hide UI key did meanwhile.
	if (auto* Client = Cast<AACEPlayerController>(Player); Client && Client->IsDesktopInterfaceHidden() != bInterfaceWasHidden) Client->SetDesktopInterfaceHidden(bInterfaceWasHidden);
	HideSeen = -1;
	Actor->Destroy();
	Actor = nullptr;
	UE_LOG(LogTemp, Display, TEXT("PersonalFreeCamera: off"));
}

void UPersonalFreeCameraSubsystem::Tick(float DeltaTime)
{
	const bool bWanted = PersonalFreeCamera::CVarFly.GetValueOnGameThread() != 0;
	if (!bWanted)
	{
		if (Actor) Stop();
		return;
	}
	if (const FString Why = WhyNot(); !Why.IsEmpty())
	{
		// The variable goes back too, so the dashboard's switch shows it, and it does not come on again after the portal.
		UE_LOG(LogTemp, Display, TEXT("PersonalFreeCamera: switched off, %s"), *Why);
		PersonalFreeCamera::CVarFly->SetWithCurrentPriority(0);
		Stop();
		return;
	}
	if (!Actor && !Start()) return;
	// The switch, when it changes: hidden, or as it was at the start. The Hide UI key goes on working in between.
	const int32 Hide = PersonalFreeCamera::CVarHide.GetValueOnGameThread() != 0 ? 1 : 0;
	if (Hide != HideSeen)
	{
		HideSeen = Hide;
		auto* Client = Cast<AACEPlayerController>(GetWorld()->GetFirstPlayerController());
		const bool bHidden = Hide ? true : bInterfaceWasHidden;
		if (Client && Client->IsDesktopInterfaceHidden() != bHidden) Client->SetDesktopInterfaceHidden(bHidden);
	}
	Fly(DeltaTime);
}

bool UPersonalFreeCameraSubsystem::IsOverUI() const
{
	const auto* Player = Cast<AACEPlayerController>(GetWorld()->GetFirstPlayerController());
	return Player && PersonalCamera::OverUIForMouseLook(FPersonalNewInterface::IsMouseOverUI(Player), Player);
}

bool UPersonalFreeCameraSubsystem::OnKey(const FKey& Key, bool bDown, const FModifierKeysState& Modifiers)
{
	if (!bDown) return Held.Remove(Key) > 0;
	if (PersonalFreeCamera::IsClientKey(Key) || ACEInputBindings::IsEditing() || ACEInputBindings::IsTextEntryFocused()) return false;
	// The client's Hide UI key (Alt+Z unless rebound) goes on to it.
	const FInputChord Chord(Key, Modifiers.IsShiftDown(), Modifiers.IsControlDown(), Modifiers.IsAltDown(), Modifiers.IsCommandDown());
	if (ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("ToggleInterface")), Chord, GetWorld()->GetFirstPlayerController())) return false;
	Held.Add(Key);
	return true;
}

bool UPersonalFreeCameraSubsystem::OnMouseButton(const FKey& Button, bool bDown, const FVector2D& Cursor)
{
	if (!bDown)
	{
		if (Button == EKeys::RightMouseButton) bLooking = false;
		return Held.Remove(Button) > 0;
	}
	// The thumb buttons rise and lower, also over a window, and do nothing else (Shortcut Menu pages bound to them do not turn).
	const bool bThumb = Button == EKeys::ThumbMouseButton || Button == EKeys::ThumbMouseButton2;
	// A press on the world is taken too: a click there could send the character off.
	if (!bThumb && IsOverUI()) return false;
	Held.Add(Button);
	if (Button == EKeys::RightMouseButton)
	{
		bLooking = true;
		Anchor = Cursor;
	}
	return true;
}

bool UPersonalFreeCameraSubsystem::OnMouseMove(const FVector2D& Cursor)
{
	if (!bLooking || !Actor) return false;
	const FVector2D Moved = Cursor - Anchor;
	if (Moved.IsNearlyZero(.5)) return true;
	FRotator Turn = Actor->GetActorRotation();
	Turn.Yaw += Moved.X * PersonalFreeCamera::DegreesPerPixel;
	Turn.Pitch = PersonalFreeCamera::Pitch(Turn.Pitch, Moved.Y, PersonalFreeCamera::CVarInvert.GetValueOnGameThread() != 0);
	Turn.Roll = 0.;
	Actor->SetActorRotation(Turn);
	// The pointer stays where it was pressed, so the turn has no end at the edge of the screen.
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetCursorPos(Anchor);
	return true;
}

bool UPersonalFreeCameraSubsystem::OnWheel(float Steps)
{
	if (IsOverUI()) return false;
	Speed = FMath::Clamp(Speed * FMath::Pow(PersonalFreeCamera::WheelFactor, Steps), PersonalFreeCamera::SpeedLow, PersonalFreeCamera::SpeedHigh);
	return true;
}

void UPersonalFreeCameraSubsystem::Fly(float DeltaTime)
{
	const bool bSlate = FSlateApplication::IsInitialized();
	// Away from the client's window the releases are not seen.
	if (bSlate && !FSlateApplication::Get().IsActive())
	{
		Held.Reset();
		bLooking = false;
	}
	auto Axis = [this](const FKey& Plus, const FKey& Minus) { return double(Held.Contains(Plus)) - double(Held.Contains(Minus)); };
	const FRotationMatrix Turn(Actor->GetActorRotation());
	const FVector Way = Turn.GetUnitAxis(EAxis::X) * Axis(EKeys::W, EKeys::S) + Turn.GetUnitAxis(EAxis::Y) * Axis(EKeys::D, EKeys::A) + FVector::UpVector * PersonalFreeCamera::UpAxis(Held);
	if (Way.IsNearlyZero()) return;
	const bool bFast = bSlate && FSlateApplication::Get().GetModifierKeys().IsShiftDown();
	Actor->AddActorWorldOffset(Way.GetSafeNormal() * Speed * 100. * (bFast ? PersonalFreeCamera::FastFactor : 1.f) * DeltaTime);
}
