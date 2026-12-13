// Interface v179 fixes (gvbz, 2026-12-10): Thwargle's v171 3D view resize is off while the new interface is applied. His
// UpdateDesktopWorldView passes its bGameplay through PersonalCamera::DesktopWorldView (the one marked line) to
// UACEUIElementManager::SetDesktopWorldViewEnabled; here that call is made as his tick makes it, on his gameplay layout with a stored
// inset (a retail layout's SBOX, as his UILayoutCommands test). Applied: the world view rect is the whole canvas, the SmartBox and its
// resize bars are not shown, an edge drag changes nothing, and his stored size is not written. Off: his stored inset applies.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Engine/GameInstance.h"
#include "ACEDatSubsystem.h"
#include "Tests/ACETestDatDirectory.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUILayoutResolver.h"
#include "Personal/PersonalCamera.h"
#include "Personal/UI/PersonalNewInterface.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIWorldViewResizeOffTest, "ACE.Personal.UI.WorldView.ResizeOff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIWorldViewResizeOffTest::RunTest(const FString& Parameters)
{
	TGuardValue<FString> SettingsPath(GGameUserSettingsIni, FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIWorldView.ini"));
	FConfigFile Preferences;
	Preferences.NoSave = true;
	GConfig->SetFile(GGameUserSettingsIni, &Preferences);
	auto* GI = NewObject<UGameInstance>();
	auto* Dat = NewObject<UACEDatSubsystem>(GI);
	if (!TestTrue(TEXT("Retail DAT files"), Dat->LoadDatDirectory(ACETestDatDirectory())))
	{
		return false;
	}
	auto* Manager = NewObject<UACEUIElementManager>();
	Manager->Initialize();
	auto* Layout = NewObject<UACEUILayoutResolver>();
	Layout->Initialize(Dat, Manager);
	if (!TestTrue(TEXT("his gameplay layout"), Layout->LoadLayout(ACEUI::LayoutId::ClassicGameplay)))
	{
		return false;
	}
	const bool bWasActive = FPersonalNewInterface::IsActive();
	ON_SCOPE_EXIT
	{
		FPersonalNewInterface::SetActive(bWasActive);
		Manager->Shutdown();
		Dat->Deinitialize();
	};
	const FIntPoint Display(1920, 1080);
	const FVector2D View(Display);
	const FIntRect Canvas(FIntPoint::ZeroValue, Display), Inset(300, 50, 1000, 550);
	Manager->ApplyEdgeAnchoredLayout(Display.X, Display.Y);
	const TSharedPtr<FACEUIElement> Box = Manager->FindElementByName(TEXT("RootGameplay_SmartBox_Field"));
	const TSharedPtr<FACEUIElement> Corner = Manager->FindElementUnder(TEXT("RootGameplay_SmartBox_Field"), TEXT("SmartBoxTopLeftCorner"));
	if (!TestTrue(TEXT("his world view element and its corner bar"), Box && Corner))
	{
		return false;
	}
	// His tick's call (UpdateDesktopWorldView), in play on a desktop.
	auto Tick = [Manager] { Manager->SetDesktopWorldViewEnabled(PersonalCamera::DesktopWorldView(true)); };

	// The new interface off: his feature as on his client, with a stored inset.
	FPersonalNewInterface::SetActive(false);
	Tick();
	FString Error;
	TestTrue(TEXT("a retail layout with the world view's rect imports"), Manager->ImportScreenLayout(TEXT("<SBOX> X:300 Y: 50 W: 700 H: 500\n"), Error));
	Manager->SetUiLocked(false);
	TestEqual(TEXT("off: the stored inset applies"), Manager->GetWorldViewRect(Display), Inset);
	TestTrue(TEXT("off and unlocked: the world view and its resize bars are shown"), Box->bVisible && Corner->bVisible);
	const FVector2D OnCorner = FVector2D(Inset.Min) + FVector2D(1, 1);
	TestEqual(TEXT("off: the corner offers its resize"), Manager->GetWindowCursor(OnCorner, View), EMouseCursor::ResizeSouthEast);
	const FIntPoint StoredDrag(Box->UserDragX, Box->UserDragY), StoredSize(Box->UserResizeW, Box->UserResizeH);
	Manager->SaveFloatyLayout();
	int32 SavedW = 0, SavedH = 0;
	GConfig->GetInt(TEXT("ACEClient.DatHUD"), TEXT("RootGameplay_SmartBox_Field_ResizeW"), SavedW, GGameUserSettingsIni);
	GConfig->GetInt(TEXT("ACEClient.DatHUD"), TEXT("RootGameplay_SmartBox_Field_ResizeH"), SavedH, GGameUserSettingsIni);

	// The new interface applied: the whole canvas, no bars, no edge drag.
	FPersonalNewInterface::SetActive(true);
	Tick();
	TestEqual(TEXT("applied: the world view is the whole canvas, though an inset is stored"), Manager->GetWorldViewRect(Display), Canvas);
	TestFalse(TEXT("applied: the world view element and its resize bars are not shown"), bool(Box->bVisible));
	TestNotEqual(TEXT("applied: no resize cursor at the stored corner"), Manager->GetWindowCursor(OnCorner, View), EMouseCursor::ResizeSouthEast);
	Manager->NotifyMouseDown(OnCorner, View, EKeys::LeftMouseButton);
	Manager->NotifyMouseMove(OnCorner + FVector2D(60, 40), View);
	Manager->NotifyMouseUp(OnCorner + FVector2D(60, 40), View, EKeys::LeftMouseButton);
	TestEqual(TEXT("applied: an edge drag changes nothing"), Manager->GetWorldViewRect(Display), Canvas);
	TestFalse(TEXT("applied: the margin of the stored inset is not over the interface"), Manager->IsCanvasOverUI(1200, 400));
	TestTrue(TEXT("applied: his stored view size is not changed"), FIntPoint(Box->UserDragX, Box->UserDragY) == StoredDrag && FIntPoint(Box->UserResizeW, Box->UserResizeH) == StoredSize);
	Manager->SaveFloatyLayout();
	int32 SavedWOn = 0, SavedHOn = 0;
	GConfig->GetInt(TEXT("ACEClient.DatHUD"), TEXT("RootGameplay_SmartBox_Field_ResizeW"), SavedWOn, GGameUserSettingsIni);
	GConfig->GetInt(TEXT("ACEClient.DatHUD"), TEXT("RootGameplay_SmartBox_Field_ResizeH"), SavedHOn, GGameUserSettingsIni);
	TestTrue(FString::Printf(TEXT("applied: a save keeps his stored size (%d x %d)"), SavedW, SavedH), SavedWOn == SavedW && SavedHOn == SavedH && (SavedW != 0 || SavedH != 0));

	// Off again: his stored inset applies again.
	FPersonalNewInterface::SetActive(false);
	Tick();
	TestEqual(TEXT("off again: the stored inset applies"), Manager->GetWorldViewRect(Display), Inset);
	TestTrue(TEXT("off again and unlocked: the resize bars are shown"), Box->bVisible && Corner->bVisible);
	return true;
}
#endif
