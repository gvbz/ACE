#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACERuntimeOptions.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalShadows.h"
#include "Personal/PersonalShadowsSubsystem.h"

namespace PersonalShadowsTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A settings file of its own, and the shadow quality put back at the end. */
	struct FSetup
	{
		TGuardValue<FString> Path{GGameUserSettingsIni, FPaths::ProjectSavedDir() / TEXT("Automation/PersonalShadowsFixture.ini")};
		IConsoleVariable* Quality = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ShadowQuality"));
		const int32 Before = Quality->GetInt();
		FSetup()
		{
			FConfigFile Settings;
			Settings.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &Settings);
		}
		~FSetup() { Quality->SetWithCurrentPriority(Before); }
		/** FloraShadowDistCm reads the settings once a frame: each setting gets a frame of its own. */
		void Set(bool bOn, int32 Level)
		{
			ACERuntimeOptions::Set(PersonalShadows::OptionKey, bOn ? 1.f : 0.f);
			Quality->SetWithCurrentPriority(Level);
			++GFrameCounter;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalShadowsSettingsTest, "ACE.Personal.Shadows.Settings", PersonalShadowsTests::Flags)
bool FPersonalShadowsSettingsTest::RunTest(const FString& Parameters)
{
	PersonalShadowsTests::FSetup Setup;
	const ACERuntimeOptions::FOption* Row = nullptr;
	for (const ACERuntimeOptions::FOption& O : ACERuntimeOptions::Values) if (FCString::Strcmp(O.Key, PersonalShadows::OptionKey) == 0) Row = &O;
	if (!TestNotNull(TEXT("The option row exists"), Row)) return false;
	TestEqual(TEXT("Its label"), FString(Row->Label), FString(TEXT("Fixed Shadows")));
	TestEqual(TEXT("It is on by default"), Row->Default, 1.f);
	TestTrue(TEXT("On with nothing saved"), PersonalShadows::IsOn());
	TestEqual(TEXT("Range 1050 m"), PersonalShadows::RangeCm(), 105000.f);
	TestEqual(TEXT("Exponent 3"), PersonalShadows::Exponent(), 3.f);
	for (int32 Level = 0; Level <= 4; ++Level)
	{
		Setup.Set(true, Level);
		TestEqual(FString::Printf(TEXT("On at Shadows level %d"), Level), PersonalShadows::IsActive(), Level >= 3);
		Setup.Set(false, Level);
		TestFalse(FString::Printf(TEXT("Off at Shadows level %d"), Level), PersonalShadows::IsActive());
	}
	// The dashboard's switch is the same setting.
	IConsoleVariable* Fixed = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.Shadows.Fixed"));
	if (!TestNotNull(TEXT("The dashboard's variable"), Fixed)) return false;
	TestEqual(TEXT("It followed the option"), Fixed->GetInt(), 0);
	Fixed->SetWithCurrentPriority(1);
	TestEqual(TEXT("The variable on turns the option on"), ACERuntimeOptions::Get(PersonalShadows::OptionKey), 1.f);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalShadowsRulesTest, "ACE.Personal.Shadows.Rules", PersonalShadowsTests::Flags)
bool FPersonalShadowsRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalShadows;
	PersonalShadowsTests::FSetup Setup;
	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };

	const FVector Camera(1000, 2000, 3000), Feet(-500, 700, 90);
	Setup.Set(true, 4);
	TestEqual(TEXT("No player: the camera"), ReferencePoint(World, Camera), Camera);
	auto* Player = World->SpawnActor<APawn>();
	auto* Root = NewObject<USceneComponent>(Player);
	Player->SetRootComponent(Root);
	Root->RegisterComponent();
	Player->SetActorLocation(Feet);
	auto* Controller = World->SpawnActor<APlayerController>();
	World->AddController(Controller);
	Controller->SetPawn(Player);
	if (!TestTrue(TEXT("The world has the player"), World->GetFirstPlayerController() == Controller)) return false;

	// The sun with the client's values at High (ACESkyDomeActor.cpp).
	auto* Sun = World->SpawnActor<ADirectionalLight>();
	auto* Light = Sun->FindComponentByClass<UDirectionalLightComponent>();
	Light->SetMobility(EComponentMobility::Movable);
	auto Client = [Light](float Range, float Split) { Light->DynamicShadowDistanceMovableLight = Range; Light->CascadeDistributionExponent = Split; };
	auto Has = [Light](float Range, float Split) { return Light->DynamicShadowDistanceMovableLight == Range && Light->CascadeDistributionExponent == Split; };
	Client(60000.f, 4.f);
	Light->DynamicShadowCascades = 4;
	auto* Shadows = World->GetSubsystem<UPersonalShadowsSubsystem>();
	if (!TestNotNull(TEXT("The subsystem is there"), Shadows)) return false;
	Shadows->Update();
	TestTrue(TEXT("Only the client's own sun is changed"), Has(60000.f, 4.f));
	Sun->Tags.Add(TEXT("ACERuntimeLight"));

	for (const int32 Level : {3, 4})
	{
		Setup.Set(true, Level);
		Shadows->Update();
		TestEqual(FString::Printf(TEXT("Level %d: from the player"), Level), ReferencePoint(World, Camera), Feet);
		TestTrue(FString::Printf(TEXT("Level %d: no limit for trees"), Level), FloraShadowDistCm(20000.f) > 1e9f);
		TestTrue(FString::Printf(TEXT("Level %d: 1050 m at exponent 3"), Level), Has(105000.f, 3.f));
	}
	Setup.Set(false, 4);
	Shadows->Update();
	TestEqual(TEXT("Off: from the camera"), ReferencePoint(World, Camera), Camera);
	TestEqual(TEXT("Off: trees within 200 m"), FloraShadowDistCm(20000.f), 20000.f);
	TestTrue(TEXT("Off: the client's values are back"), Has(60000.f, 4.f));
	Shadows->Update();
	TestTrue(TEXT("And stay"), Has(60000.f, 4.f));

	// The client sets its own values again while the option is on: they are the ones put back.
	Setup.Set(true, 3);
	Shadows->Update();
	Client(50000.f, 2.f);
	Shadows->Update();
	TestTrue(TEXT("On again after the client's write"), Has(105000.f, 3.f));
	Shadows->Update();
	Setup.Set(false, 3);
	Shadows->Update();
	TestTrue(TEXT("The newer client values are back"), Has(50000.f, 2.f));

	// Medium: the client writes its values there, and nothing of it is changed.
	Setup.Set(true, 3);
	Shadows->Update();
	Setup.Set(true, 2);
	Client(30000.f, 4.f);
	Shadows->Update();
	TestTrue(TEXT("Medium: the client's 300 m"), Has(30000.f, 4.f));
	TestEqual(TEXT("Medium: trees within 200 m"), FloraShadowDistCm(20000.f), 20000.f);
	TestEqual(TEXT("Medium: from the camera"), ReferencePoint(World, Camera), Camera);
	TestEqual(TEXT("The client's four cascades are not touched"), Light->DynamicShadowCascades, 4);
	return !HasAnyErrors();
}
#endif
