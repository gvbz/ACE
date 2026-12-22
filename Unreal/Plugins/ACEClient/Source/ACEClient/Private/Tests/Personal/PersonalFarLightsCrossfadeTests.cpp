#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "ACEDatSubsystem.h"
#include "ACEEffectLightSubsystem.h"
#include "Components/PointLightComponent.h"
#include "UObject/UObjectIterator.h"
#include "ACEParticleBatchComponent.h"
#include "ACERegionSceneryActor.h"
#include "ACEScriptComponent.h"
#include "ACETypes.h"
#include "Dat/ACEDatDatabase.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalFarLights.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatFileTypes.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/App.h"
#include "Personal/PersonalFarLightsFlames.h"
#include "Personal/PersonalFarLightsHandoff.h"
#include "Personal/PersonalFarLightsMaterial.h"
#include "Personal/PersonalSkyVisibility.h"
#include "RenderingThread.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalFarLightsSubsystem.h"
#include "Personal/PersonalFarLightsTable.h"
#include "Personal/PersonalWorldIndex.h"
#include "ProceduralMeshComponent.h"
#include "Tests/ACETestDatDirectory.h"

namespace PersonalFarLightsCrossfadeTests
{
	using namespace PersonalFarLights;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A game world with a game instance and its subsystems. */
	struct FGameWorld
	{
		UWorld* World;
		UGameInstance* Game;
		FGameWorld()
		{
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			Game = NewObject<UGameInstance>(GEngine);
			World->SetGameInstance(Game);
			Context.OwningGameInstance = Game;
			Game->OnWorldChanged(nullptr, World);
			Game->Init();
		}
		~FGameWorld()
		{
			Game->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};

	/** A landblock object as the client places it, with its default script started. Place in meters, the landblock at the world's origin. */
	AACERegionSceneryActor* SpawnObject(UWorld& World, UACEDatSubsystem& Dat, uint32 Setup, const FVector& PlaceMeters)
	{
		Dat.GetOrBuildSetupMesh(Setup, 100.f, UACEDatSubsystem::ACEPlacementResting);
		const FTransform Frame(FQuat::Identity, FACEPosition::AceVectorToUnreal(PlaceMeters, 100.f));
		auto* Actor = World.SpawnActor<AACERegionSceneryActor>(AACERegionSceneryActor::StaticClass(), Frame);
		if (!Actor || !Actor->InitializeFromSetup(int32(Setup), 1.f, 100.f, false, false)) return nullptr;
		Actor->SetActorTransform(Frame);
		return Actor;
	}

	void TickObject(AACERegionSceneryActor& Actor, int32 Ticks, float Seconds = 1.f / 30.f)
	{
		for (int32 I = 0; I < Ticks && Actor.ScriptComponent; ++I) Actor.ScriptComponent->TickComponent(Seconds, LEVELTICK_All, nullptr);
	}

	/** The opacity the client draws the object's still glow with: its pooled particle mesh's OpacityMul; -1 when none is shown. */
	float GlowOpacity(const AACERegionSceneryActor& Actor)
	{
		for (UActorComponent* Component : Actor.GetComponents())
		{
			auto* Mesh = Cast<UProceduralMeshComponent>(Component);
			if (!Mesh || Mesh->IsA<UACEParticleBatchComponent>() || !Mesh->IsVisible()) continue;
			if (!Mesh->ComponentTags.ContainsByPredicate([](const FName& Tag) { return Tag.ToString().StartsWith(TEXT("ACEParticleGfx")); })) continue;
			if (auto* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0))) return Material->K2_GetScalarParameterValue(TEXT("OpacityMul"));
		}
		return -1.f;
	}
}

/**
 * The handoff between a far light and the client's flame: the share by distance and by time, what is left for the far light, the
 * mesh's byte for it, and the client's own script component under the share (the marked lines of ACEScriptComponent).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsHandoffTest, "ACE.Personal.FarLights.Handoff", PersonalFarLightsCrossfadeTests::Flags)
bool FPersonalFarLightsHandoffTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsCrossfadeTests;
	using namespace PersonalFarLightsHandoff;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	constexpr float Cut = 128.f, Band = 10.f, Time = .5f, Dt = 1.f / 60.f;
	// What the two draw together: the client's flame at the share, the far light at the byte the mesh carries.
	auto Sum = [](float Share) { return Share + ShareByte(Far(Share)) / 255.f; };

	TestEqual(TEXT("A band before the cut the client's flame is whole"), Near(118.f, Cut, Band), 1.f);
	TestEqual(TEXT("At the cut it is gone"), Near(128.f, Cut, Band), 0.f);
	TestEqual(TEXT("Half way: half"), Near(123.f, Cut, Band), .5f, 1e-5f);
	TestTrue(TEXT("Whole nearer, gone further"), Near(20.f, Cut, Band) == 1.f && Near(400.f, Cut, Band) == 0.f);
	TestEqual(TEXT("What is left for the far light"), Far(.3f), .7f, 1e-6f);
	TestEqual(TEXT("As much for the mesh, once the client's flame is drawn"), FarLight(.3f), .7f, 1e-6f);
	TestTrue(TEXT("Whole and gone at the ends"), FarLight(0.f) == 1.f && FarLight(Waking) == 1.f && FarLight(1.f) == 0.f);
	// A flame's picture is added in the display's values: the far light's share is one of what the display shows.
	for (const float Light : {.01f, .1f, 1.f, 5.f})
	{
		const float Night = DisplayValue(DisplayNight), Whole = DisplayValue(Light + DisplayNight) - Night;
		float Off = 0.f;
		for (float Share = 0.f; Share <= 1.f; Share += .1f) Off = FMath::Max(Off, FMath::Abs(DisplayValue(HandoffLight(Light, Share) + DisplayNight) - Night - Share * Whole) / Whole);
		TestTrue(FString::Printf(TEXT("A light of %.2f shows its share all the way (off by %.4f)"), Light, Off), Off < .01f);
	}
	TestTrue(TEXT("A bright one has less than its share as light, a faint one about its share"), HandoffLight(5.f, .5f) < .3f * 5.f && FMath::IsNearlyEqual(HandoffLight(.01f, .5f), .005f, .001f));
	TestEqual(TEXT("A share moves no more than a step's part of the time"), Toward(0.f, 1.f, .1f, .5f), .2f, 1e-6f);
	TestEqual(TEXT("and stops at its target"), Toward(.95f, 1.f, .1f, .5f), 1.f);

	// By distance: running in at 6 m/s from past the cut to before the band.
	TArray<float> Distances, In;
	for (float D = 135.f; D >= 110.f; D -= 6.f * Dt) Distances.Add(D);
	{
		float Share = 0.f, Uneven = 0.f, Apart = 0.f;
		for (const float D : Distances)
		{
			Share = Advance(Share, true, true, D, Cut, Band, Dt, Time);
			Uneven = FMath::Max(Uneven, FMath::Abs(Sum(Share) - 1.f));
			Apart = FMath::Max(Apart, FMath::Abs(Share - Near(D, Cut, Band)));
			In.Add(Share);
		}
		Note(FString::Printf(TEXT("Handoff by distance, 6 m/s: the two together are off by %.4f at most; the share is %.4f from the distance's at most"), Uneven, Apart));
		TestEqual(TEXT("Past the cut the far light is whole"), In[0], 0.f);
		TestEqual(TEXT("Before the band the client's flame is whole"), In.Last(), 1.f);
		TestTrue(TEXT("By distance: the two together stay the same within 2%"), Uneven <= .02f);
		TestTrue(TEXT("The share follows the distance over the band"), Apart <= 1.e-4f);
		// Moving away: the reverse.
		float Back = 1.f, Other = 0.f;
		Uneven = 0.f;
		for (int32 I = Distances.Num() - 1; I >= 0; --I)
		{
			Back = Advance(Back, true, true, Distances[I], Cut, Band, Dt, Time);
			Uneven = FMath::Max(Uneven, FMath::Abs(Sum(Back) - 1.f));
			Other = FMath::Max(Other, FMath::Abs(Back - In[I]));
		}
		TestTrue(TEXT("Moving away is the reverse: the same share at the same distance"), Other <= 1.e-4f);
		TestTrue(TEXT("and the two together stay the same within 2%"), Uneven <= .02f);
		TestEqual(TEXT("Past the cut again: the far light is whole"), Back, 0.f);
	}
	// By time: the object comes in 100 m away, inside the band (a late load, a teleport).
	{
		float Share = 0.f;
		for (int32 I = 0; I < 30; ++I) Share = Advance(Share, false, false, 100.f, Cut, Band, Dt, Time);
		TestTrue(TEXT("While the client does not have the object the far light is whole"), Share == 0.f && ShareByte(Far(Share)) == 255);
		for (int32 I = 0; I < 5; ++I) Share = Advance(Share, true, false, 100.f, Cut, Band, Dt, Time);
		TestTrue(TEXT("The object is there and its flame not yet drawn: the flame is asked for, the far light still whole"), Share == Waking && ShareByte(Far(Share)) == 255);
		float Uneven = 0.f, Before = Share;
		int32 Frames = 0;
		bool bRising = true;
		while (Share < 1.f && Frames < 600)
		{
			Share = Advance(Share, true, true, 100.f, Cut, Band, Dt, Time);
			bRising &= Share > Before;
			Before = Share;
			Uneven = FMath::Max(Uneven, FMath::Abs(Sum(Share) - 1.f));
			++Frames;
		}
		Note(FString::Printf(TEXT("Handoff by time: whole after %d frames of 1/60 s (%.3f s) at Handoff Time %.2f; the two together off by %.4f at most"), Frames, Frames * Dt, Time, Uneven));
		TestEqual(TEXT("By time: the client's flame is whole after Handoff Time"), Frames * Dt, Time, 2.f * Dt);
		TestTrue(TEXT("rising all the way"), bRising);
		TestTrue(TEXT("By time: the two together stay the same within 2%"), Uneven <= .02f);
		TestEqual(TEXT("The far light is gone then"), int32(ShareByte(Far(Share))), 0);
		// The reverse: the client takes the object away while it is inside the band.
		Frames = 0;
		Uneven = 0.f;
		while (Share > 0.f && Frames < 600)
		{
			Share = Advance(Share, false, false, 100.f, Cut, Band, Dt, Time);
			Uneven = FMath::Max(Uneven, FMath::Abs(Sum(Share) - 1.f));
			++Frames;
		}
		TestEqual(TEXT("The reverse by time: the far light is whole again after Handoff Time"), Frames * Dt, Time, 2.f * Dt);
		TestTrue(TEXT("with the shares together the same within 2%"), Uneven <= .02f);
		// A light whose object is never drawn stays a far light, however near.
		float Never = 0.f;
		for (int32 I = 0; I < 600; ++I) Never = Advance(Never, false, false, 5.f, Cut, Band, Dt, Time);
		TestTrue(TEXT("A light whose object is never drawn stays a far light"), Never == 0.f && ShareByte(Far(Never)) == 255);
	}
	// The mesh: a flame carries its share where the others carry their fade's start.
	{
		FSprite Flame, Part, Lamp;
		Flame.Kind = Part.Kind = EKind::Flame;
		Flame.Width = Part.Width = 1.f;
		Flame.Height = Part.Height = 1.f;
		Flame.bHandoff = Part.bHandoff = true;
		Part.Far = .25f;
		Lamp.FadeStart = 90.f;
		Lamp.FadeEnd = 100.f;
		FMesh Mesh;
		MakeMesh({Flame, Part, Lamp}, FIntPoint(0, 0), 100.f, Mesh);
		TestTrue(TEXT("A whole far light: 255, with no distance of its own"), Mesh.Colors[0].A == 255 && Mesh.Fade[0].X == 0.);
		TestTrue(TEXT("A quarter left: 64"), Mesh.Colors[4].A == 64 && Mesh.Fade[4].X == 0.);
		TestTrue(TEXT("A light with no flame keeps its fade by distance"), Mesh.Colors[8].A == 229 && Mesh.Fade[8].X == 100.);
	}

	// The client's own object under the share.
	const FString Directory = ACETestDatDirectory();
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(Directory))) return false;
	// The camera is the player controller's place, at the world's origin.
	auto* Player = F.World->SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("A player controller for the camera"), Player)) return false;
	// The test's world has not begun play: what the controller would do for itself then.
	if (F.World->GetFirstPlayerController() != Player) F.World->AddController(Player);
	if (!Player->PlayerCameraManager) Player->SpawnPlayerCameraManager();
	TestTrue(TEXT("It is the world's first, with a camera manager"), F.World->GetFirstPlayerController() == Player && Player->PlayerCameraManager != nullptr);
	{
		FVector At;
		FRotator Turn;
		Player->GetPlayerViewPoint(At, Turn);
		Note(FString::Printf(TEXT("Test camera at %s; first controller %d, camera manager %d"), *At.ToString(), F.World->GetFirstPlayerController() == Player, Player->PlayerCameraManager != nullptr));
	}
	constexpr uint32 Lamp = 0x020005D8;
	// A street lamp 300 m away: past its flame's cut at 128 m.
	const FVector Place(300., 20., 0.), PlaceUnits = FACEPosition::AceVectorToUnreal(Place, 100.f);
	AACERegionSceneryActor* Actor = SpawnObject(*F.World, *Dat, Lamp, Place);
	if (!TestTrue(TEXT("The lamp is made with its script"), Actor && Actor->ScriptComponent)) return false;
	UACEScriptComponent* Scripts = Actor->ScriptComponent;
	TestTrue(TEXT("Its script component made itself known by its place and setup"), Find(PlaceUnits, Lamp) == Scripts);
	TestTrue(TEXT("Not at another place, not as another setup"), !Find(PlaceUnits + FVector(200., 0., 0.), Lamp) && !Find(PlaceUnits, 0x02000624));
	TestTrue(TEXT("Without far lights it is the client's own: share 1"), !Scripts->bPersonalFarLight && Scripts->PersonalFlameShare == 1.f);
	bool bDrawable = false, bDrawing = false;
	TickObject(*Actor, 10);
	State(*Scripts, bDrawable, bDrawing);
	{
		int32 Emitters = 0, Degraded = 0, Particles = 0, Pool = 0;
		Scripts->AccumulateParticleAudit(Emitters, Degraded, Particles, Pool);
		Note(FString::Printf(TEXT("Test lamp at %s: %d emitters, %d degraded, %d particles; tick enabled %d, hidden %d"), *Actor->GetActorLocation().ToString(), Emitters, Degraded, Particles, Scripts->IsComponentTickEnabled(), Actor->IsHidden()));
	}
	TestTrue(TEXT("Past its cut the client has the flame and does not draw it"), bDrawable && !bDrawing);
	SetShare(*Scripts, .5f);
	TickObject(*Actor, 3);
	State(*Scripts, bDrawable, bDrawing);
	TestTrue(TEXT("With a share the share decides, not the client's distance: it is drawn"), bDrawing);
	// Client v187 draws no glow card for a lamp: its light is the scene light from its setup, at the share.
	auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
	IConsoleVariable* Furthest = IConsoleManager::Get().FindConsoleVariable(TEXT("ace.FXLightMaxDistance"));
	const float FurthestBefore = Furthest->GetFloat();
	Furthest->SetWithCurrentPriority(1.e6f);
	ON_SCOPE_EXIT { Furthest->SetWithCurrentPriority(FurthestBefore); };
	auto LampLight = [&](const UACEScriptComponent* Of)
	{
		Pool->RefreshLights(1.f / 30.f);
		float Sum = 0.f;
		for (TObjectIterator<UPointLightComponent> It; It; ++It)
			if (It->GetWorld() == F.World && It->IsVisible() && Pool->GetVisibleLightCount(Of) > 0) Sum += It->Intensity;
		return Sum;
	};
	TestTrue(TEXT("The lamp is one of those"), Scripts->PersonalUsesFixtureLight());
	const float Half = LampLight(Scripts);
	SetShare(*Scripts, 1.f);
	TickObject(*Actor, 2);
	const float Whole = LampLight(Scripts);
	Note(FString::Printf(TEXT("The lamp's scene light: strength %.3f at share 1, %.3f at share 0.5"), Whole, Half));
	TestTrue(TEXT("The client lights it"), Whole > 0.f);
	TestEqual(TEXT("At share 0.5 its light is half as strong"), Half, .5f * Whole, .01f * Whole);
	// A lamp whose only emitter is the card (Blue Lamp 02000719): drawn all the same, so its far light can go.
	{
		const FVector Beside(320., 60., 0.);
		AACERegionSceneryActor* Card = SpawnObject(*F.World, *Dat, 0x02000719, Beside);
		if (TestTrue(TEXT("The Blue Lamp is made"), Card && Card->ScriptComponent))
		{
			SetShare(*Card->ScriptComponent, 1.f);
			TickObject(*Card, 5);
			State(*Card->ScriptComponent, bDrawable, bDrawing);
			TestTrue(TEXT("A lamp with only the replaced card counts as drawn"), bDrawable && bDrawing && Card->ScriptComponent->PersonalUsesFixtureLight());
			Card->ScriptComponent->StopAllEffects();
			Card->Destroy();
		}
	}
	// A flame with a glow of its own (Yellow Fire 020005B2): its picture at the share.
	{
		AACERegionSceneryActor* Fire = SpawnObject(*F.World, *Dat, 0x020005B2, FVector(320., 90., 0.));
		if (TestTrue(TEXT("The Yellow Fire is made"), Fire && Fire->ScriptComponent))
		{
			SetShare(*Fire->ScriptComponent, 1.f);
			TickObject(*Fire, 5);
			const float FireWhole = GlowOpacity(*Fire);
			SetShare(*Fire->ScriptComponent, .5f);
			TickObject(*Fire, 3);
			const float FireHalf = GlowOpacity(*Fire);
			Note(FString::Printf(TEXT("The Yellow Fire's glow as the client draws it: opacity %.3f at share 1, %.3f at share 0.5"), FireWhole, FireHalf));
			TestTrue(TEXT("The client draws its glow"), FireWhole > 0.f);
			TestEqual(TEXT("At share 0.5 the client draws it half as opaque"), FireHalf, .5f * FireWhole, .01f);
			TestFalse(TEXT("Its core goes with it: it is no lamp"), Fire->ScriptComponent->PersonalUsesFixtureLight());
			Fire->ScriptComponent->StopAllEffects();
			Fire->Destroy();
		}
	}
	SetShare(*Scripts, 1.f);
	TickObject(*Actor, 2);
	SetShare(*Scripts, 0.f);
	TickObject(*Actor, 3);
	State(*Scripts, bDrawable, bDrawing);
	TestTrue(TEXT("At share 0 the client does not draw it"), bDrawable && !bDrawing);
	Release(*Scripts);
	TestTrue(TEXT("Given back: the client's own again"), !Scripts->bPersonalFarLight && Scripts->PersonalFlameShare == 1.f);

	// The subsystem: the object's share each frame, into the component and into what is left for the sprite.
	auto* Lights = F.World->GetSubsystem<UPersonalFarLightsSubsystem>();
	if (!TestNotNull(TEXT("The far lights subsystem"), Lights)) return false;
	FSettings With;
	With.HandoffBand = Band;
	With.HandoffTime = Time;
	{
		UPersonalFarLightsSubsystem::FNearObject& Object = Lights->NearObjects.AddDefaulted_GetRef();
		Object.PlaceUnits = Object.FlameUnits = PlaceUnits;
		Object.Setup = Lamp;
		Object.Cut = Cut;
	}
	// The camera 100 m from the lamp: inside the band's near end, so the lamp comes in by time.
	FVector Eye = PlaceUnits + FVector(10000., 0., 0.);
	Lights->SinceSearch = 14;
	Lights->UpdateShares(Dt, With, Eye, 100.f);
	{
		const auto& Object = Lights->NearObjects[0];
		TestTrue(TEXT("The object's component is found"), Object.Component.Get() == Scripts && Scripts->bPersonalFarLight);
		TestTrue(TEXT("Its flame is asked for; the far light is still whole"), Object.Share == Waking && Object.Drawn == 255 && Scripts->PersonalFlameShare == Waking);
	}
	TickObject(*Actor, 1);
	float Uneven = 0.f;
	int32 Frames = 0;
	for (; Frames < 120 && Lights->NearObjects[0].Share < 1.f; ++Frames)
	{
		Lights->UpdateShares(Dt, With, Eye, 100.f);
		TickObject(*Actor, 1, Dt);
		const auto& Object = Lights->NearObjects[0];
		Uneven = FMath::Max(Uneven, FMath::Abs(FarLight(Scripts->PersonalFlameShare) - Object.Drawn / 255.f));
	}
	Note(FString::Printf(TEXT("The subsystem and the client's lamp, by time: whole after %d frames (%.3f s); together off by %.4f at most"), Frames, Frames * Dt, Uneven));
	TestEqual(TEXT("The lamp's flame is whole after Handoff Time"), Frames * Dt, Time, 3.f * Dt);
	TestTrue(TEXT("The client's share and the sprite's together stay the same within 2%"), Uneven <= .02f);
	TestTrue(TEXT("The far light is gone, the client draws its flame whole"), Lights->NearObjects[0].Drawn == 0 && Scripts->PersonalFlameShare == 1.f && FMath::IsNearlyEqual(LampLight(Scripts), Whole, .01f * Whole));
	// Moving away through the band.
	Uneven = 0.f;
	float Apart = 0.f;
	for (float D = 110.f; D <= 135.f; D += 6.f * Dt)
	{
		Eye = PlaceUnits + FVector(D * 100., 0., 0.);
		Lights->UpdateShares(Dt, With, Eye, 100.f);
		TickObject(*Actor, 1, Dt);
		const auto& Object = Lights->NearObjects[0];
		Uneven = FMath::Max(Uneven, FMath::Abs(FarLight(Scripts->PersonalFlameShare) - Object.Drawn / 255.f));
		Apart = FMath::Max(Apart, FMath::Abs(Object.Share - Near(D, Cut, Band)));
	}
	TestTrue(TEXT("Moving away: the share follows the distance"), Apart <= 1.e-3f);
	TestTrue(TEXT("and the two together stay the same within 2%"), Uneven <= .02f);
	TickObject(*Actor, 3);
	State(*Scripts, bDrawable, bDrawing);
	TestTrue(TEXT("Past the cut the far light is whole and the client's flame is not drawn"), Lights->NearObjects[0].Drawn == 255 && !bDrawing);

	// A component that comes after the far lights know its object takes its share before its first flame is drawn.
	Listen(Lights, [Lights](UACEScriptComponent& Component, const FVector& At) { Lights->Hear(Component, At); });
	const FVector Second(40., 60., 0.), SecondUnits = FACEPosition::AceVectorToUnreal(Second, 100.f);
	{
		UPersonalFarLightsSubsystem::FNearObject& Object = Lights->NearObjects.AddDefaulted_GetRef();
		Object.PlaceUnits = Object.FlameUnits = SecondUnits;
		Object.Setup = Lamp;
		Object.Cut = Cut;
	}
	AACERegionSceneryActor* Late = SpawnObject(*F.World, *Dat, Lamp, Second);
	if (TestTrue(TEXT("A second lamp, 72 m from the camera"), Late && Late->ScriptComponent))
	{
		TestTrue(TEXT("It has its object's share from the start: 0"), Late->ScriptComponent->bPersonalFarLight && Late->ScriptComponent->PersonalFlameShare == 0.f
			&& Lights->NearObjects[1].Component.Get() == Late->ScriptComponent);
		State(*Late->ScriptComponent, bDrawable, bDrawing);
		TestTrue(TEXT("Its flame is not drawn at once, though it is inside the client's cut"), bDrawable && !bDrawing);
		TickObject(*Late, 3);
		State(*Late->ScriptComponent, bDrawable, bDrawing);
		TestFalse(TEXT("nor on its first ticks"), bDrawing);
	}
	Lights->ReleaseShares();
	TestTrue(TEXT("Far lights off: every flame is the client's own again and every sprite whole"), !Scripts->bPersonalFarLight && Scripts->PersonalFlameShare == 1.f
		&& Lights->NearObjects[0].Drawn == 255 && !Lights->NearObjects[0].Component.IsValid() && (!Late || !Late->ScriptComponent->bPersonalFarLight));
	StopListening(Lights);
	Lights->NearObjects.Reset();
	return !HasAnyErrors();
}

/**
 * The start values from the real files: every kind's, the tuned kinds' against what gvbz set by hand, what Fill does to the
 * client's own FarLights.json (tuned kinds kept, kinds tuned before core and halo split, the rest worked out), and Apply to
 * Untuned Kinds. Writes Saved/Automation/FarLights_Crossfade_Start.csv. The live table is put back at the end; the file is not written.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsStartTest, "ACE.Personal.FarLights.Start", PersonalFarLightsCrossfadeTests::Flags)
bool FPersonalFarLightsStartTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsCrossfadeTests;
	using namespace PersonalFarLightsTable;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	TArray<PersonalFarLightsReach::FLightWay> Ways;
	TArray<PersonalFarLightsReach::FOpening> Openings;
	if (!TestTrue(TEXT("The DAT pass runs"), PersonalFarLightsReach::Run(Cell, Portal, Ways, nullptr, nullptr, &Openings))) return false;
	PersonalWorldIndex::FIndex Pack;
	if (!TestTrue(TEXT("The pack's index is made"), PersonalWorldIndex::Build(Cell, Portal, Pack))) return false;
	const TMap<uint64, FFact> Facts = FactsOf(Ways);
	FIndex Index;
	// With the effect flames: the client's file has their kinds too, since gvbz's Save of 2026-12-19.
	MakeIndex(TArray<PersonalWorldIndex::FLight>(Pack.Lights), &Facts, Index, MoveTemp(Openings), Ways);
	auto KindOf = [&](uint32 Setup, bool bRoom = false) { return Index.Kinds.FindByPredicate([&](const FKindInfo& Kind) { return Kind.Setup == Setup && Kind.bRoom == bRoom; }); };

	// What a kind's values come to: the core's and the halo's radius in meters and their strength under Kind Strength.
	struct FLook { float Core, Halo, CoreLevel, HaloLevel; };
	auto LookOf = [](const FKindInfo& Kind, const FKindValues& V)
	{
		const float Radius = Kind.bFlame ? .5f * FMath::Max(Kind.Width, FlameLowest) / CoreShare : 6.f;
		return FLook{Radius * CoreShare * V.Size * V.CoreSize, Radius * V.Size * V.HaloSize, V.Strength * V.CoreStrength, V.Strength * V.HaloStrength};
	};
	// Every kind's start values.
	FString Csv = TEXT("setup,name,room,flame,lights,flame_width_m,flame_height_m,glow_m,glow_opacity,strength,size,height,core_strength,core_size,halo_strength,halo_size,core_radius_m,halo_radius_m\n");
	int32 Outdoor = 0, Flames = 0, Effects = 0;
	for (const FKindInfo& Kind : Index.Kinds)
	{
		const FKindValues& V = Kind.Start;
		const FLook Look = LookOf(Kind, V);
		Csv += FString::Printf(TEXT("%08X,%s,%s,%s,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.3f,%.2f\n"), Kind.Setup, *Kind.Name, Kind.bRoom ? TEXT("yes") : TEXT("no"), Kind.bFlame ? TEXT("yes") : TEXT("no"),
			Kind.Count, Kind.Width, Kind.Height, Kind.Glow, Kind.GlowOpacity, V.Strength, V.Size, V.Height, V.CoreStrength, V.CoreSize, V.HaloStrength, V.HaloSize, Kind.bRoom ? 0.f : Look.Core, Kind.bRoom ? 0.f : Look.Halo);
		TestFalse(TEXT("Start values are not tuned"), V.bTuned);
		if (Kind.bRoom)
		{
			TestTrue(TEXT("A room kind starts at 1 for all: room lights are unchanged"), V.SameValues(FKindValues()));
			continue;
		}
		++Outdoor;
		Flames += Kind.bFlame;
		Effects += Kind.bEffect;
		TestTrue(TEXT("An outdoor kind starts with a core 4 times its halo, the halo at 1"), V.CoreStrength == StartCore && V.HaloStrength == 1.f && V.HaloSize == 1.f && V.Height == 1.f);
		TestTrue(TEXT("within the sliders"), V.Strength >= .01f && V.Strength <= StrengthHigh && V.Size >= SizeLow && V.Size <= SizeHigh && V.CoreSize >= CoreSizeLow && V.CoreSize <= CoreSizeHigh);
		// On the sliders' steps, so showing a kind on the dashboard does not change it.
		TestTrue(TEXT("on the sliders' steps"), FMath::IsNearlyEqual(V.Strength * 100.f, FMath::RoundToFloat(V.Strength * 100.f), 1e-3f) && FMath::IsNearlyEqual(V.Size * 20.f, FMath::RoundToFloat(V.Size * 20.f), 1e-3f));
	}
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/FarLights_Crossfade_Start.csv");
	TestTrue(TEXT("The table is written"), FFileHelper::SaveStringToFile(Csv, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	Note(FString::Printf(TEXT("Start values: %d kinds, %d outdoor, %d of them with a flame; table %s"), Index.Kinds.Num(), Outdoor, Flames, *Path));
	TestEqual(TEXT("75 outdoor kinds with a light"), Outdoor - Effects, 75);
	TestEqual(TEXT("and 77 effect flames"), Effects, 77);
	// Places to look, nearest Holtburg.
	for (const uint32 Setup : {0x02000719u, 0x020005D8u, 0x020005AEu, 0x02000624u})
		if (const FKindInfo* Kind = KindOf(Setup))
			Note(FString::Printf(TEXT("Place %08X %s: %s"), Setup, *Kind->Name, *GoLine(Index, int32(Kind - Index.Kinds.GetData()), FVector(0xA9 * 192. + 96., 0xB4 * 192. + 96., 60.))));

	// The kinds gvbz tuned by hand, as the client's file has them: the worked-out values against his.
	FFile Ours;
	if (!TestTrue(TEXT("The client's file reads"), Read(FilePath(), Ours))) return false;
	TArray<uint8> FileBefore;
	FFileHelper::LoadFileToArray(FileBefore, *FilePath());
	int32 References = 0;
	for (const uint32 Setup : {0x02000624u, 0x020001E5u, 0x02000364u, 0x020005D8u, 0x02000706u, 0x02000707u, 0x020009A3u})
	{
		const FKindInfo* Kind = KindOf(Setup);
		if (!TestNotNull(TEXT("A tuned kind is in the index"), Kind)) continue;
		// The brazier as the rule was fitted to it (2026-12-19); the others as the file has them now, which go on being tuned.
		FKindValues His = Ours.Table.Of(Setup, false);
		if (Setup == 0x02000624)
		{
			His = FKindValues();
			His.Strength = .05f;
			His.Size = .9f;
			His.CoreStrength = 4.f;
			His.CoreSize = .25f;
			His.HaloSize = 1.3f;
		}
		const FKindValues Mine = Kind->Start;
		const FLook A = LookOf(*Kind, His), B = LookOf(*Kind, Mine);
		++References;
		Note(FString::Printf(TEXT("Reference %08X %s (flame %.2f m, glow %.2f): his %.2f %.2f %.2f %.2f %.2f %.2f; worked out %.2f %.2f %.2f %.2f %.2f %.2f; core radius %.2f m his, %.2f worked out (%+.0f%%); halo radius %.2f, %.2f (%+.0f%%); core level %.3f, %.3f (%+.0f%%); halo level %.3f, %.3f (%+.0f%%)"),
			Setup, *Kind->Name, Kind->Width, Kind->Glow, His.Strength, His.Size, His.CoreStrength, His.CoreSize, His.HaloStrength, His.HaloSize,
			Mine.Strength, Mine.Size, Mine.CoreStrength, Mine.CoreSize, Mine.HaloStrength, Mine.HaloSize,
			A.Core, B.Core, 100.f * (B.Core / A.Core - 1.f), A.Halo, B.Halo, 100.f * (B.Halo / A.Halo - 1.f), A.CoreLevel, B.CoreLevel, 100.f * (B.CoreLevel / A.CoreLevel - 1.f), A.HaloLevel, B.HaloLevel, 100.f * (B.HaloLevel / A.HaloLevel - 1.f)));
		if (Kind->bFlame)
		{
			const float Tall = FMath::Clamp(FMath::Max(Kind->Height, FlameLowest), FMath::Max(Kind->Width, FlameLowest) * FlameTallLow, FMath::Max(Kind->Width, FlameLowest) * FlameTallHigh) / FMath::Max(Kind->Width, FlameLowest) * His.Height;
			const float Light = His.Strength * FlameBrightness(100.f, Kind->Height, Kind->Width) * Flux(A.Core, A.Halo, His.CoreStrength, His.HaloStrength, Tall);
			const float Area = Kind->Glow > 0.f ? Kind->Glow * Kind->Glow * Kind->GlowOpacity : Kind->Width * Kind->Height;
			Note(FString::Printf(TEXT("Light %08X %s tuned with core and halo: all its light %.3f over a lit area of %.2f m2: %.2f a m2"), Setup, *Kind->Name, Light, Area, Light / FMath::Max(Area, 1.e-3f)));
		}
		if (Setup != 0x02000624) continue;
		// The check of the prompt: the brazier's come out near his (Kind Strength 0.05, Size 0.9, Core 4 and 0.25, Halo 1 and 1.3).
		TestEqual(TEXT("The brazier's core: its radius near his 0.58 m"), B.Core, A.Core, .25f * A.Core);
		TestEqual(TEXT("The brazier's halo: its radius near his 15.2 m"), B.Halo, A.Halo, .25f * A.Halo);
		TestEqual(TEXT("The brazier's core is 4 times its halo, as his"), Mine.CoreStrength / Mine.HaloStrength, His.CoreStrength / His.HaloStrength);
		TestTrue(TEXT("The brazier's strength within a half of his"), B.HaloLevel > .5f * A.HaloLevel && B.HaloLevel < 1.5f * A.HaloLevel);
		TestTrue(TEXT("The brazier's worked-out values"), Mine.Strength == .07f && Mine.Size == 1.1f && Mine.CoreStrength == 4.f && Mine.CoreSize == .2f && Mine.HaloStrength == 1.f && Mine.HaloSize == 1.f);
	}
	TestEqual(TEXT("Seven kinds to compare"), References, 7);

	// Fill, with the client's own file loaded: the live table and the variables are put back at the end.
	TArray<TPair<IConsoleVariable*, FString>> Saved;
	TArray<FString> VariableNames = {TEXT("KindStrength"), TEXT("KindSize"), TEXT("KindHeight"), TEXT("KindTwinkle"), TEXT("KindCoreStrength"), TEXT("KindCoreSize"), TEXT("KindHaloStrength"), TEXT("KindHaloSize")};
	for (const TCHAR* Name : GlobalNames()) VariableNames.Add(Name);
	for (const FString& Name : VariableNames)
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*(TEXT("personal.FarLights.") + Name))) Saved.Emplace(Variable, Variable->GetString());
	const FTable TableBefore = *Current();
	const FTuned TunedBefore = Tuned();
	IConsoleVariable* TunedText = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.Tuned"));
	const FString TextBefore = TunedText->GetString();
	ON_SCOPE_EXIT
	{
		Untune();
		Replace(FTable(TableBefore));
		if (TunedBefore.bSet) Tune(TunedBefore.Setup, TunedBefore.bRoom, TextBefore);
		for (const auto& S : Saved) S.Key->Set(*S.Value, ECVF_SetByConsole);
	};
	Untune();
	if (!TestTrue(TEXT("The client's file loads"), Load(FilePath()))) return false;
	const int32 InFile = Current()->Kinds.Num();
	const int32 Started = Fill(Index);
	Note(FString::Printf(TEXT("Fill: the file has %d kinds (version %d); %d kinds took start values; the table has %d"), InFile, Ours.Version, Started, Current()->Kinds.Num()));
	TestEqual(TEXT("Every kind of the index is in the table"), Current()->Kinds.Num(), Index.Kinds.Num());
	TestEqual(TEXT("The kinds not in the file took start values"), Started, Index.Kinds.Num() - InFile);
	int32 Kept = 0, Parted = 0, Off = 0;
	for (const auto& Pair : Ours.Table.Kinds)
	{
		const uint32 Setup = uint32(Pair.Key);
		const bool bRoom = (Pair.Key >> 32) != 0;
		const FKindValues& His = Pair.Value;
		const FKindValues Now = Current()->Of(Setup, bRoom);
		const FKindInfo* Kind = KindOf(Setup, bRoom);
		if (!TestNotNull(TEXT("A kind of the file is in the index"), Kind)) continue;
		TestTrue(TEXT("A kind of the file stays tuned, or not, as the file has it"), Now.bTuned == His.bTuned);
		const bool bParts = His.CoreStrength != 1.f || His.CoreSize != 1.f || His.HaloStrength != 1.f || His.HaloSize != 1.f;
		if (bParts || bRoom || His.Strength <= 0.f)
		{
			// Tuned with core and halo, a room kind, or turned off: all its values as they are.
			TestTrue(FString::Printf(TEXT("%08X keeps all its values"), Setup), Now.SameValues(His));
			++(His.Strength <= 0.f ? Off : Kept);
			continue;
		}
		// Tuned before core and halo: as large, as high and, all its light together, as bright; only split.
		++Parted;
		const float Radius = Kind->bFlame ? .5f * FMath::Max(Kind->Width, FlameLowest) * His.Size / CoreShare : 1.f;
		const float Tall = Kind->bFlame ? FMath::Clamp(FMath::Max(Kind->Height, FlameLowest), FMath::Max(Kind->Width, FlameLowest) * FlameTallLow, FMath::Max(Kind->Width, FlameLowest) * FlameTallHigh) / FMath::Max(Kind->Width, FlameLowest) * His.Height : 0.f;
		Note(FString::Printf(TEXT("Light %08X %s tuned before: all its light %.3f over a lit area of %.2f m2 (glow %.2f m, flame %.2f x %.2f): %.2f a m2"), Setup, *Kind->Name,
			His.Strength * FlameBrightness(100.f, Kind->Height, Kind->Width) * Flux(Radius * CoreShare, Radius, 1.f, 1.f, Tall, true), Kind->Glow > 0.f ? Kind->Glow * Kind->Glow * Kind->GlowOpacity : Kind->Width * Kind->Height,
			Kind->Glow, Kind->Width, Kind->Height, His.Strength * FlameBrightness(100.f, Kind->Height, Kind->Width) * Flux(Radius * CoreShare, Radius, 1.f, 1.f, Tall, true) / FMath::Max(Kind->Glow > 0.f ? Kind->Glow * Kind->Glow * Kind->GlowOpacity : Kind->Width * Kind->Height, 1.e-3f)));
		const float Before = His.Strength * Flux(Radius * CoreShare, Radius, 1.f, 1.f, Tall, true), After = Now.Strength * Flux(Radius * CoreShare * Now.CoreSize, Radius, Now.CoreStrength, Now.HaloStrength, Tall);
		Note(FString::Printf(TEXT("Split %08X %s: was %.2f %.2f height %.2f; now %.2f %.2f core %.2f %.2f halo %.2f %.2f; all its light %.3f before, %.3f now (%+.1f%%)"), Setup, *Kind->Name, His.Strength, His.Size, His.Height,
			Now.Strength, Now.Size, Now.CoreStrength, Now.CoreSize, Now.HaloStrength, Now.HaloSize, Before, After, 100.f * (After / Before - 1.f)));
		TestTrue(FString::Printf(TEXT("%08X is as large and as high as it was"), Setup), Now.Size == His.Size && Now.Height == His.Height && Now.HaloSize == 1.f && Now.bTwinkle == His.bTwinkle);
		TestTrue(FString::Printf(TEXT("%08X is split: a core 4 times its halo"), Setup), Now.CoreStrength == StartCore && Now.HaloStrength == 1.f);
		// Kind Strength moves in steps of 0.01 and ends at 2.
		if (Now.Strength < StrengthHigh) TestEqual(FString::Printf(TEXT("%08X sends as much light as it did"), Setup), After, Before, FMath::Max(.05f * Before, .006f / FMath::Max(Now.Strength, .01f) * After));
	}
	Note(FString::Printf(TEXT("Fill: of the file's %d kinds %d keep all their values, %d are split, %d stay off"), InFile, Kept, Parted, Off));
	TestTrue(TEXT("02000362 stays off"), Current()->Of(0x02000362, false).Strength == 0.f);
	TestTrue(TEXT("The room kind 0200027E is as it was"), Current()->Of(0x0200027E, true).SameValues(Ours.Table.Of(0x0200027E, true)));
	if (const FKindInfo* Blue = KindOf(0x020005C0); Blue && !Ours.Table.Kinds.Contains(Key(0x020005C0, false))) TestTrue(TEXT("A kind not in the file has its start values, not tuned"), Current()->Of(0x020005C0, false).SameValues(Blue->Start) && !Current()->Of(0x020005C0, false).bTuned);
	// A second Fill changes nothing: a split kind is not split again.
	const FTable Once = *Current();
	TestEqual(TEXT("Filled again: no kind is new"), Fill(Index), 0);
	bool bSame = Current()->Kinds.Num() == Once.Kinds.Num();
	for (const auto& Pair : Once.Kinds) bSame &= Current()->Kinds.Contains(Pair.Key) && Current()->Kinds[Pair.Key].SameValues(Pair.Value);
	TestTrue(TEXT("and no value changed"), bSame);

	// The untuned halo values: which kinds they are on, by sort, and that the others stay as they are.
	{
		const FUntuned With{.5f, .8f};
		int32 OnEffects = 0, OnFlames = 0, OnLamps = 0, OnRooms = 0, ByHand = 0, EffectsByHand = 0;
		bool bScaled = true, bOwn = true;
		for (const FKindInfo& Kind : Index.Kinds)
		{
			const FKindValues Own = Once.Of(Kind.Setup, Kind.bRoom), Look = Drawn(Own, With);
			if (Own.bTuned)
			{
				++ByHand;
				EffectsByHand += Kind.bEffect;
				bOwn &= Look.SameValues(Own);
				continue;
			}
			++(Kind.bRoom ? OnRooms : Kind.bEffect ? OnEffects : Kind.bFlame ? OnFlames : OnLamps);
			bScaled &= Look.HaloStrength == .5f * Own.HaloStrength && Look.HaloSize == .8f * Own.HaloSize && Look.Strength == Own.Strength && Look.Size == Own.Size
				&& Look.CoreStrength == Own.CoreStrength && Look.CoreSize == Own.CoreSize && Look.Height == Own.Height && Look.bTwinkle == Own.bTwinkle;
		}
		Note(FString::Printf(TEXT("Untuned halo: on %d of %d kinds: %d effect flames, %d outdoor flames with a light, %d outdoor lights with no flame, %d room lights; not on %d tuned kinds, %d of them effect flames"),
			OnEffects + OnFlames + OnLamps + OnRooms, Index.Kinds.Num(), OnEffects, OnFlames, OnLamps, OnRooms, ByHand, EffectsByHand));
		TestTrue(TEXT("Every kind not tuned: its halo by the untuned values, and nothing else"), bScaled && OnEffects + OnFlames + OnLamps + OnRooms > 0);
		TestTrue(TEXT("Every tuned kind is drawn as it was"), bOwn && ByHand > 0);
	}

	// Apply to Untuned Kinds, from the brazier: every outdoor kind not tuned takes its core and halo; tuned and room kinds stay.
	Tune(0x02000624, false, TEXT("Brazier 02000624 (outdoor, 69), flame"));
	const FKindValues Brazier = Current()->Of(0x02000624, false);
	const int32 Applied = ApplyToUntuned();
	int32 Untuned = 0;
	bool bTook = true, bStayed = true;
	for (const FKindInfo& Kind : Index.Kinds)
	{
		const FKindValues Now = Current()->Of(Kind.Setup, Kind.bRoom), Was = Once.Of(Kind.Setup, Kind.bRoom);
		if (!Kind.bRoom && !Was.bTuned)
		{
			++Untuned;
			bTook &= Now.CoreStrength == Brazier.CoreStrength && Now.CoreSize == Brazier.CoreSize && Now.HaloStrength == Brazier.HaloStrength && Now.HaloSize == Brazier.HaloSize
				&& Now.Strength == Was.Strength && Now.Size == Was.Size && !Now.bTuned;
		}
		else bStayed &= Now.SameValues(Was);
	}
	Note(FString::Printf(TEXT("Apply to Untuned Kinds from the brazier: %d kinds changed, %d outdoor kinds are not tuned"), Applied, Untuned));
	TestEqual(TEXT("Apply to Untuned Kinds changes every outdoor kind that is not tuned"), Applied, Untuned);
	TestTrue(TEXT("They have the brazier's core and halo, and their own strength and size"), bTook);
	TestTrue(TEXT("Tuned kinds and room kinds are left alone"), bStayed);

	TArray<uint8> FileAfter;
	FFileHelper::LoadFileToArray(FileAfter, *FilePath());
	TestTrue(TEXT("The client's FarLights.json is unchanged"), FileBefore.Num() > 0 && FileBefore == FileAfter);
	return !HasAnyErrors();
}

/**
 * Every outdoor kind with a flame: the client's near light (the object with its flame, at share 1) and the far light with the
 * kind's values, each drawn offscreen from the same place at the handoff distance, and the two compared: the core's size and
 * brightness, the halo's size and brightness. Writes Saved/Automation/FarLights_Crossfade_Match.csv. The pictures are linear
 * light through a long lens, with no bloom, exposure or enlarging of small sprites, and the client's particles and the sprites are
 * not drawn in one scale of brightness: so each of the four is compared to the middle one of the kinds gvbz tuned with core and
 * halo, which he says look right. 1 in a column: far to near as for those kinds.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsMatchTest, "ACE.Personal.FarLights.Match", PersonalFarLightsCrossfadeTests::Flags)
bool FPersonalFarLightsMatchTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsCrossfadeTests;
	using namespace PersonalFarLightsTable;
#if WITH_EDITOR
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: nothing is drawn"));
		return true;
	}
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	TArray<PersonalFarLightsReach::FLightWay> Ways;
	if (!TestTrue(TEXT("The DAT pass runs"), PersonalFarLightsReach::Run(Cell, Portal, Ways))) return false;
	PersonalWorldIndex::FIndex Pack;
	if (!TestTrue(TEXT("The pack's index is made"), PersonalWorldIndex::Build(Cell, Portal, Pack))) return false;
	const TMap<uint64, FFact> Facts = FactsOf(Ways);
	FIndex Index;
	MakeIndex(TArray<PersonalWorldIndex::FLight>(Pack.Lights), &Facts, Index);
	FFile Ours;
	if (!TestTrue(TEXT("The client's file reads"), Read(FilePath(), Ours))) return false;

	const TStrongObjectPtr<UMaterial> Material(PersonalFarLightsMaterial::Make(GetTransientPackage(), NAME_None));
	if (!TestNotNull(TEXT("The material is made"), Material.Get())) return false;
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(Directory))) return false;
	auto* Player = F.World->SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("A player controller for the camera"), Player)) return false;
	if (F.World->GetFirstPlayerController() != Player) F.World->AddController(Player);
	if (!Player->PlayerCameraManager) Player->SpawnPlayerCameraManager();
	if (auto* Collection = LoadObject<UMaterialParameterCollection>(nullptr, PersonalSkyVisibility::FogValuesPath))
		if (auto* FogValues = F.World->GetParameterCollectionInstance(Collection))
		{
			FogValues->SetScalarParameterValue(TEXT("FogStart"), 9.e6f);
			FogValues->SetScalarParameterValue(TEXT("FogEnd"), 1.e7f);
			FogValues->SetScalarParameterValue(TEXT("FogAmount"), 1.f);
		}

	constexpr int32 Size = 192;
	auto* Holder = F.World->SpawnActor<AActor>();
	auto* Target = NewObject<UTextureRenderTarget2D>(Holder);
	Target->InitCustomFormat(Size, Size, PF_FloatRGBA, true);
	auto* Capture = NewObject<USceneCaptureComponent2D>(Holder);
	Capture->TextureTarget = Target;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->CaptureSource = SCS_SceneColorHDR;
	for (auto Off : {&FEngineShowFlags::SetEyeAdaptation, &FEngineShowFlags::SetAtmosphere, &FEngineShowFlags::SetFog, &FEngineShowFlags::SetAmbientOcclusion,
		&FEngineShowFlags::SetBloom, &FEngineShowFlags::SetAntiAliasing, &FEngineShowFlags::SetTemporalAA, &FEngineShowFlags::SetMotionBlur, &FEngineShowFlags::SetDepthOfField})
		(Capture->ShowFlags.*Off)(false);
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->RegisterComponent();
	auto* Lights = NewObject<UProceduralMeshComponent>(Holder);
	Lights->SetBoundsScale(64.f);
	Lights->RegisterComponent();
	auto* Instance = UMaterialInstanceDynamic::Create(Material.Get(), Holder);
	FSettings With;
	With.Strength = float(Ours.Global.FindRef(TEXT("Strength")));
	With.Twinkle = 0.f;
	With.FarDimming = 0.f;
	// The picture is taken through a long lens: no sprite is enlarged.
	With.LowestPixels = .01f;
	SetParameters(*Instance, With, 1.f, 100.f, 0.f);

	auto Shot = [&]()
	{
		TArray<FLinearColor> Colors;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
			F.World->SendAllEndOfFrameUpdates();
			Capture->CaptureScene();
			FlushRenderingCommands();
			Target->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Colors, FReadSurfaceDataFlags(RCM_MinMax));
		}
		return Colors;
	};
	// A picture's light: its brightest level, the radius of what is over half of that (the core) and over a thirtieth (the halo),
	// as circles of the same area, and the mean level of the halo outside the core. MetersAPixel: at the light's distance.
	struct FSeen { float Peak = 0.f, Core = 0.f, Halo = 0.f, HaloLevel = 0.f; FLinearColor Color = FLinearColor(0.f, 0.f, 0.f, 0.f); };
	auto Measure = [&](const TArray<FLinearColor>& Picture, float MetersAPixel)
	{
		FSeen Seen;
		if (Picture.Num() != Size * Size) return Seen;
		auto Level = [](const FLinearColor& C) { return FMath::Max3(C.R, C.G, C.B); };
		// The brightest, as the mean of the five brightest pixels: one hot pixel of a particle's picture is not the core.
		TArray<float> Levels;
		for (const FLinearColor& C : Picture) Levels.Add(Level(C));
		TArray<float> Sorted = Levels;
		Sorted.Sort([](float A, float B) { return A > B; });
		for (int32 I = 0; I < 5; ++I) Seen.Peak += Sorted[I] / 5.f;
		if (Seen.Peak <= 1.e-5f) return Seen;
		// The color of all its light together.
		for (const FLinearColor& C : Picture) Seen.Color += C * (1.f / Picture.Num());
		int32 InCore = 0, InHalo = 0;
		double Sum = 0.;
		for (const float L : Levels)
		{
			if (L >= .5f * Seen.Peak) ++InCore;
			else if (L >= Seen.Peak / 30.f)
			{
				++InHalo;
				Sum += L;
			}
		}
		Seen.Core = FMath::Sqrt(InCore / UE_PI) * MetersAPixel;
		Seen.Halo = FMath::Sqrt((InCore + InHalo) / UE_PI) * MetersAPixel;
		Seen.HaloLevel = InHalo > 0 ? float(Sum / InHalo) : 0.f;
		return Seen;
	};

	FACEDatTextureResolver Textures(&Portal, nullptr);
	struct FRow { const FKindInfo* Kind; FString How; FKindValues Values; float Cut; FSeen Near, Far; };
	TArray<FRow> Rows;
	for (const FKindInfo& Kind : Index.Kinds)
	{
		if (Kind.bRoom || !Kind.bFlame) continue;
		// The kind's values as the client draws it after Fill.
		FRow Row;
		Row.Kind = &Kind;
		Row.Values = Kind.Start;
		Row.How = TEXT("start");
		if (const FKindValues* His = Ours.Table.Kinds.Find(Key(Kind.Setup, false)))
		{
			const bool bParts = His->CoreStrength != 1.f || His->CoreSize != 1.f || His->HaloStrength != 1.f || His->HaloSize != 1.f;
			Row.Values = bParts ? *His : Split(*His, Kind);
			Row.How = bParts ? TEXT("tuned") : TEXT("split");
		}
		if (Row.Values.Strength <= 0.f) continue;
		// The flame of the object standing at the landblock's corner, unturned.
		FACEDatSetupModel Setup;
		{
			TArray<uint8> Bytes;
			if (!Portal.ReadFile(Kind.Setup, Bytes)) continue;
			FACEDatCursor Cursor(Bytes);
			if (!ACEDatUnpack::UnpackSetupModel(Cursor, Setup)) continue;
		}
		TArray<PersonalFarLightsFlames::FEmitter> Emitters;
		PersonalFarLightsFlames::ReadEmitters(Portal, Textures, Setup, Emitters);
		FVector3f LightOrigin = FVector3f::ZeroVector;
		for (const auto& Pair : Setup.Lights)
			if (Pair.Value.Intensity > 0.f && Pair.Value.Falloff > 0.f)
			{
				LightOrigin = Pair.Value.Origin;
				break;
			}
		PersonalFarLightsFlames::FFlame Flame;
		if (!PersonalFarLightsFlames::Place(Emitters, LightOrigin, FVector3f::ZeroVector, FQuat4f::Identity, Flame)) continue;
		Row.Cut = Flame.Reach;

		// The far light, as Build makes it.
		FSprite Sprite;
		const float Width = FMath::Max(Flame.Width, FlameLowest), Height = FMath::Clamp(FMath::Max(Flame.Height, FlameLowest), Width * FlameTallLow, Width * FlameTallHigh);
		Sprite.Kind = EKind::Flame;
		Sprite.Place = FVector(Flame.Core);
		Sprite.Color = Flame.Color;
		Sprite.Width = Width * Row.Values.Size;
		Sprite.Height = Height * Row.Values.Size * Row.Values.Height * float(Ours.Global.FindRef(TEXT("FlameHeight")));
		Sprite.Radius = .5f * Sprite.Width / CoreShare;
		Sprite.Brightness = FlameBrightness(100.f, Height, Width) * Row.Values.Strength;
		Sprite.CoreStrength = Row.Values.CoreStrength;
		Sprite.CoreSize = Row.Values.CoreSize;
		Sprite.HaloStrength = Row.Values.HaloStrength;
		Sprite.HaloSize = Row.Values.HaloSize;
		Sprite.bHandoff = true;

		// The camera at the cut, level with the flame's brightest point, looking at it; the picture holds the halo and the flame.
		const FVector CoreUnits = FACEPosition::AceVectorToUnreal(FVector(Flame.Core), 100.f);
		const float Half = 1.25f * FMath::Max3(Sprite.Radius * Sprite.HaloSize, Flame.Width, Flame.Height);
		const FVector Eye = CoreUnits - FVector(Row.Cut * 100., 0., 0.);
		Capture->FOVAngle = FMath::RadiansToDegrees(2.f * FMath::Atan(Half / Row.Cut));
		Capture->SetWorldLocationAndRotation(Eye, FRotator::ZeroRotator);
		static_cast<AActor*>(Player)->SetActorLocation(Eye);
		FMinimalViewInfo View;
		View.Location = Eye;
		View.Rotation = FRotator::ZeroRotator;
		Player->PlayerCameraManager->SetCameraCachePOV(View);
		const float MetersAPixel = 2.f * Half / Size;

		// Near: the client's object with its flame drawn whole.
		AACERegionSceneryActor* Actor = SpawnObject(*F.World, *Dat, Kind.Setup, FVector::ZeroVector);
		if (!Actor || !Actor->ScriptComponent)
		{
			if (Actor) Actor->Destroy();
			continue;
		}
		PersonalFarLightsHandoff::SetShare(*Actor->ScriptComponent, 1.f);
		TickObject(*Actor, 90);
		Capture->ShowOnlyComponents.Reset();
		for (UActorComponent* Component : Actor->GetComponents())
			if (auto* Primitive = Cast<UPrimitiveComponent>(Component)) Capture->ShowOnlyComponents.Add(Primitive);
		// A flame moves: the mean of a few pictures, a few ticks apart.
		constexpr int32 Shots = 4;
		for (int32 I = 0; I < Shots; ++I)
		{
			TickObject(*Actor, 5);
			Capture->ShowOnlyComponents.Reset();
			for (UActorComponent* Component : Actor->GetComponents())
				if (auto* Primitive = Cast<UPrimitiveComponent>(Component)) Capture->ShowOnlyComponents.Add(Primitive);
			const FSeen One = Measure(Shot(), MetersAPixel);
			Row.Near.Peak += One.Peak / Shots;
			Row.Near.Core += One.Core / Shots;
			Row.Near.Halo += One.Halo / Shots;
			Row.Near.HaloLevel += One.HaloLevel / Shots;
			Row.Near.Color += One.Color * (1.f / Shots);
		}
		Actor->ScriptComponent->StopAllEffects();
		Actor->Destroy();

		// Far: the sprite alone.
		FMesh Made;
		FSprite Dark = Sprite;
		Dark.Place += FVector(0., 300., 300.);
		Dark.Brightness = 0.f;
		MakeMesh({Sprite, Dark}, FIntPoint(0, 0), 100.f, Made);
		Lights->ClearAllMeshSections();
		Lights->CreateMeshSection(0, Made.Vertices, Made.Triangles, Made.Normals, Made.Corner, Made.Core, Made.Halo, Made.Fade, Made.Colors, Made.Tangents, false);
		Lights->SetMaterial(0, Instance);
		Capture->ShowOnlyComponents.Reset();
		Capture->ShowOnlyComponents.Add(Lights);
		Row.Far = Measure(Shot(), MetersAPixel);
		Lights->ClearAllMeshSections();
		Rows.Add(Row);
	}
	if (!TestFalse(TEXT("The material has no compile error"), Material->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform))) return false;

	// The four scales: the middle ratio of far to near among the kinds tuned with core and halo.
	auto Middle = [](TArray<float> Values) { Values.Sort(); return Values.IsEmpty() ? 1.f : Values.Num() % 2 ? Values[Values.Num() / 2] : FMath::Sqrt(Values[Values.Num() / 2 - 1] * Values[Values.Num() / 2]); };
	auto RawOf = [](const FRow& Row, float Out[4])
	{
		Out[0] = Row.Far.Core / FMath::Max(Row.Near.Core, 1.e-4f);
		Out[1] = Row.Far.Peak / FMath::Max(Row.Near.Peak, 1.e-6f);
		Out[2] = Row.Far.Halo / FMath::Max(Row.Near.Halo, 1.e-4f);
		Out[3] = Row.Far.HaloLevel / FMath::Max(Row.Near.HaloLevel, 1.e-6f);
	};
	TArray<float> Tuned[4];
	for (const FRow& Row : Rows)
		if (Row.How == TEXT("tuned") && Row.Near.Peak > 1.e-5f && Row.Near.HaloLevel > 0.f)
		{
			float Raw[4];
			RawOf(Row, Raw);
			for (int32 I = 0; I < 4; ++I) Tuned[I].Add(Raw[I]);
		}
	float Scale[4], Spread[4];
	for (int32 I = 0; I < 4; ++I)
	{
		Scale[I] = Middle(Tuned[I]);
		// How far his own kinds are from their middle, as a factor: the largest of them, the outlier 02000706 left out by taking the second largest.
		TArray<float> Off;
		for (const float Value : Tuned[I]) Off.Add(FMath::Max(Value / Scale[I], Scale[I] / Value));
		Off.Sort();
		Spread[I] = Off.Num() >= 2 ? Off[Off.Num() - 2] : 1.f;
	}
	const TArray<float>& PeakRatios = Tuned[1];
	const float PeakScale = Scale[1], HaloScale = Scale[3];
	// The colors of the two pictures, at full level, as displayed.
	auto Shown = [](const FLinearColor& Color) { return PersonalFarLightsFlames::FullLevel(Color).ToFColor(true); };
	int32 ColorsFar = 0;
	for (const FRow& Row : Rows)
	{
		if (Row.Near.Peak <= 1.e-5f) continue;
		const FColor A = Shown(Row.Near.Color), B = Shown(Row.Far.Color);
		const int32 Apart = FMath::Max3(FMath::Abs(int32(A.R) - B.R), FMath::Abs(int32(A.G) - B.G), FMath::Abs(int32(A.B) - B.B));
		ColorsFar += Apart > 51;
		Note(FString::Printf(TEXT("Match color %08X %s (%d): near as drawn %02X%02X%02X, far %02X%02X%02X, apart %d"), Row.Kind->Setup, *Row.Kind->Name, Row.Kind->Count, A.R, A.G, A.B, B.R, B.G, B.B, Apart));
	}
	Note(FString::Printf(TEXT("Match colors: %d kinds whose far light and near flame, as drawn, differ by more than a fifth"), ColorsFar));
	FString Csv = TEXT("setup,name,lights,values,cut_m,near_peak,far_peak,near_core_m,far_core_m,near_halo_m,far_halo_m,near_halo_level,far_halo_level,core_size_far_to_near,core_brightness_far_to_near,halo_size_far_to_near,halo_brightness_far_to_near,within_20_percent\n");
	int32 Within = 0, NoNear = 0, WithinTwo = 0;
	int32 WithinBy[4] = {};
	TMap<FString, TArray<float>> Groups[4];
	for (const FRow& Row : Rows)
	{
		if (Row.Near.Peak <= 1.e-5f)
		{
			++NoNear;
			Csv += FString::Printf(TEXT("%08X,%s,%d,%s,%.0f,0,%.4f,,,,,,,,,,,no near light drawn\n"), Row.Kind->Setup, *Row.Kind->Name, Row.Kind->Count, *Row.How, Row.Cut, Row.Far.Peak);
			continue;
		}
		float Ratios[4];
		RawOf(Row, Ratios);
		bool bAll = true, bTwo = true;
		const FString Group = Row.How + (Row.Kind->Glow > 0.f ? TEXT(" glow") : TEXT(" tongue"));
		for (int32 I = 0; I < 4; ++I)
		{
			Ratios[I] /= Scale[I];
			const bool bIn = Ratios[I] >= .8f && Ratios[I] <= 1.2f;
			WithinBy[I] += bIn;
			bAll &= bIn;
			bTwo &= Ratios[I] >= .5f && Ratios[I] <= 2.f;
			Groups[I].FindOrAdd(Group).Add(Ratios[I]);
		}
		Within += bAll;
		WithinTwo += bTwo;
		Csv += FString::Printf(TEXT("%08X,%s,%d,%s,%.0f,%.4f,%.4f,%.3f,%.3f,%.2f,%.2f,%.4f,%.4f,%.2f,%.2f,%.2f,%.2f,%s\n"), Row.Kind->Setup, *Row.Kind->Name, Row.Kind->Count, *Row.How, Row.Cut,
			Row.Near.Peak, Row.Far.Peak, Row.Near.Core, Row.Far.Core, Row.Near.Halo, Row.Far.Halo, Row.Near.HaloLevel, Row.Far.HaloLevel, Ratios[0], Ratios[1], Ratios[2], Ratios[3], bAll ? TEXT("yes") : TEXT("no"));
	}
	const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/FarLights_Crossfade_Match.csv");
	TestTrue(TEXT("The table is written"), FFileHelper::SaveStringToFile(Csv, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	Note(FString::Printf(TEXT("Match: %d kinds with a flame drawn both ways, %d with no near light in the picture; far to near among the %d tuned kinds, middle: core size %.2f, core brightness %.3f, halo size %.2f, halo brightness %.3f; his own kinds are within a factor of %.2f, %.2f, %.2f, %.2f of that; within 20%% on all four: %d, within a factor of 2 on all four: %d; within 20%% by column: core size %d, core brightness %d, halo size %d, halo brightness %d; table %s"),
		Rows.Num() - NoNear, NoNear, PeakRatios.Num(), Scale[0], PeakScale, Scale[2], HaloScale, Spread[0], Spread[1], Spread[2], Spread[3], Within, WithinTwo, WithinBy[0], WithinBy[1], WithinBy[2], WithinBy[3], *Path));
	for (const auto& Pair : Groups[0])
		Note(FString::Printf(TEXT("Match group %s (%d kinds), middle against the tuned kinds: core size %.2f, core brightness %.2f, halo size %.2f, halo brightness %.2f"), *Pair.Key, Pair.Value.Num(),
			Middle(Pair.Value), Middle(Groups[1][Pair.Key]), Middle(Groups[2][Pair.Key]), Middle(Groups[3][Pair.Key])));
	TestTrue(TEXT("Most kinds with a flame are drawn both ways"), Rows.Num() - NoNear >= 40);
	return !HasAnyErrors();
#else
	return true;
#endif
}
#endif
