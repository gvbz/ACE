#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Personal/UI/PersonalNewInterfaceSwitch.h"
#include "PersonalNewInterfaceSubsystem.generated.h"

class AACEPlayerController;
class IInputProcessor;
class SWidget;
class UACEUIGameplayBinder;

/**
 * New interface (option New Interface, console variable personal.NewInterface): reads the wanted state once per tick and
 * runs the switch (PersonalNewInterfaceSwitch.h) with the live client. Owns the layers for the new windows (only in the world on
 * desktop, hidden with Show / hide interface) and the Escape handler:
 * - the window layer (Slate canvas) with the desk of frame windows (PersonalUIWindowLayer.h), sharing one order with the plugin
 *   windows: at viewport order 1499 behind them, or 1600 in front of them and the Plugin Manager (PersonalUILayerOrder);
 * - the modal layer for ConfirmWindows, at 5000, above everything, plugin windows included (stage C).
 */
UCLASS()
class UPersonalNewInterfaceSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** personal.NewInterface -1 follows the option, 0 off, 1 on. */
	static bool IsWanted();
	/** One or two lines: wanted and applied state, what it waits for, the key set, Waypoint, takeovers. */
	FString Describe() const;
	const FPersonalNewInterfaceSwitch& GetSwitch() const { return *Switch; }
	TSharedPtr<SWidget> GetLayer() const { return Layer; }
	TSharedPtr<SWidget> GetModalLayer() const { return ModalLayer; }
	/** The new interface's input pre-processor (tests: its place among Slate's pre-processors). */
	TSharedPtr<IInputProcessor> GetInputProcessor() const { return Input; }

	/** The Escape key with the new interface on: true consumes it. */
	bool HandleEscapeKey(const FKeyEvent& Event);

private:
	bool Tick(float DeltaTime);
	AACEPlayerController* PlayerController() const;
	void SetLayer(bool bShown);

	TUniquePtr<FPersonalNewInterfaceSwitch> Switch;
	FTSTicker::FDelegateHandle Ticker;
	TSharedPtr<IInputProcessor> Input;
	TSharedPtr<SWidget> Layer;
	TSharedPtr<SWidget> ModalLayer;
	TWeakObjectPtr<UGameViewportClient> LayerViewport;
	int32 ReadyTicks = 0;
	double NextCurrent = 0;
};
