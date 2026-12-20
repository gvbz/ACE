#include "Personal/PersonalSkyVisibility.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACERuntimeOptions.h"
#include "ACETerrainPresenterComponent.h"
#include "Async/Async.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Personal/PersonalFreeCamera.h"
#include "Personal/PersonalOptionVariable.h"
#include "Personal/PersonalTerrainGround.h"
#include "Personal/PersonalWorldPackSubsystem.h"
#include "RHI.h"
#include "Tasks/Task.h"
#include "UObject/UObjectIterator.h"

namespace PersonalSkyVisibility
{
namespace
{
	FPersonalOptionVariable OptionVariable(TEXT("personal.SkyVisibility.Draw"), OptionKey, true,
		TEXT("1 places that see little open sky are darker; 0 off. The same setting as the option Sky Visibility."));
	TAutoConsoleVariable<float> CVarStrength(TEXT("personal.SkyVisibility.Strength"), .85f,
		TEXT("0 to 1: how much light a place without any open sky loses inside a terrain shadow."));
	TAutoConsoleVariable<float> CVarStrengthInSun(TEXT("personal.SkyVisibility.StrengthInSun"), 1.f,
		TEXT("0 to 1: the same where no hill shades the place."));
	TAutoConsoleVariable<float> CVarContrast(TEXT("personal.SkyVisibility.Contrast"), 1.f,
		TEXT("0.5 to 4: higher values leave places that see most of the sky alone."));
}

bool IsOn() { return OptionVariable.IsOn() && !ACERuntimeOptions::ClassicRendering(); }

FSettings Settings()
{
	FSettings Now;
	Now.Strength = FMath::Clamp(CVarStrength.GetValueOnGameThread(), 0.f, 1.f);
	Now.StrengthInSun = FMath::Clamp(CVarStrengthInSun.GetValueOnGameThread(), 0.f, 1.f);
	Now.Contrast = FMath::Clamp(CVarContrast.GetValueOnGameThread(), .5f, 4.f);
	return Now;
}

bool IsShownAt(const UACETerrainPresenterComponent& Terrain, uint32 Cell)
{
	return (Cell & 0xFFFFu) != 0 && Terrain.NeedsExteriorTerrain(Cell);
}

float Fog(float Distance, float FogStart, float FogEnd, float FogAmount)
{
	return FMath::Clamp((Distance - FogStart) / FMath::Max(FogEnd - FogStart, 1.f) * FogAmount, 0.f, 1.f);
}

float Darkening(float Visible, float Shadow, float Above, float FogShare, const FSettings& With)
{
	const float K = FMath::Lerp(With.StrengthInSun, With.Strength, Shadow);
	const float Near = (1.f - FMath::Clamp(Above / FadeHeight, 0.f, 1.f)) * (1.f - FogShare);
	return 1.f - K * FMath::Pow(FMath::Clamp(1.f - Visible, 0.f, 1.f), With.Contrast) * Near;
}

void SetTextures(UMaterialInstanceDynamic& Material, const FTextures& Textures)
{
	Material.SetTextureParameterValue(TEXT("Sky"), Textures.Sky);
	Material.SetTextureParameterValue(TEXT("Ground"), Textures.Ground);
	Material.SetTextureParameterValue(TEXT("Heights"), Textures.Heights);
}

void SetParameters(UMaterialInstanceDynamic& Material, const FSettings& With, const PersonalTerrainShadow::FCurrent* Shadow, float WorldScale)
{
	Material.SetScalarParameterValue(TEXT("CellsPerUnit"), 1.f / (PersonalHorizon::CellMeters * FMath::Max(WorldScale, 1.f)));
	Material.SetScalarParameterValue(TEXT("Strength"), With.Strength);
	Material.SetScalarParameterValue(TEXT("StrengthInSun"), With.StrengthInSun);
	Material.SetScalarParameterValue(TEXT("Contrast"), With.Contrast);
	Material.SetScalarParameterValue(TEXT("HasShadow"), Shadow ? 1.f : 0.f);
	if (!Shadow) return;
	Material.SetTextureParameterValue(TEXT("Angles"), Shadow->Angles);
	Material.SetTextureParameterValue(TEXT("Distances"), Shadow->Distances);
	Material.SetScalarParameterValue(TEXT("Blend"), Shadow->Blend);
	Material.SetScalarParameterValue(TEXT("SunTangent"), Shadow->SunTangent);
	Material.SetScalarParameterValue(TEXT("EdgeSoftness"), Shadow->EdgeSoftness);
	Material.SetScalarParameterValue(TEXT("ShadowStrength"), Shadow->Strength);
	Material.SetScalarParameterValue(TEXT("TallObjects"), Shadow->bTallObjects ? 1.f : 0.f);
}
}

bool UPersonalSkyVisibilitySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return PLATFORM_DESKTOP && World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UPersonalSkyVisibilitySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPersonalSkyVisibilitySubsystem, STATGROUP_Tickables);
}

void UPersonalSkyVisibilitySubsystem::Deinitialize()
{
	Attach(nullptr);
	Pack.Reset();
	Super::Deinitialize();
}

bool UPersonalSkyVisibilitySubsystem::Prepare()
{
	using namespace PersonalSkyVisibility;
	if (bFailed) return false;
	if (Material) return true;
	Material = LoadObject<UMaterial>(nullptr, MaterialPath);
	Sky = PersonalTerrainShadow::MakeTexture(Dim, Dim, PF_G8);
	bFailed = !Material || !Sky;
	if (bFailed) UE_LOG(LogTemp, Warning, TEXT("PersonalSkyVisibility: no sky visibility, %s cannot be made"), Material ? TEXT("a texture") : MaterialPath);
	return !bFailed;
}

void UPersonalSkyVisibilitySubsystem::StartLayer()
{
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Weak = TWeakObjectPtr<UPersonalSkyVisibilitySubsystem>(this), Source = Pack]()
	{
		const TSharedRef<TArray<uint8>, ESPMode::ThreadSafe> Pixels = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>();
		const bool bRead = Source->Read(EPersonalWorldLayer::Sky, 0, *Pixels) && Pixels->Num() == PersonalHorizon::PlaneBytes;
		AsyncTask(ENamedThreads::GameThread, [=]()
		{
			UPersonalSkyVisibilitySubsystem* Self = Weak.Get();
			if (!Self || Self->Pack != Source) return;
			if (!bRead)
			{
				UE_LOG(LogTemp, Warning, TEXT("PersonalSkyVisibility: the world pack has no sky layer; no sky visibility"));
				return;
			}
			PersonalTerrainShadow::Upload(*Self->Sky, Pixels);
			Self->bReady = true;
			UE_LOG(LogTemp, Log, TEXT("PersonalSkyVisibility: ready"));
		});
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}

bool UPersonalSkyVisibilitySubsystem::Follow(const PersonalWorldPack::FPackPtr& Current)
{
	if (!Current || !Prepare()) return false;
	if (Current != Pack)
	{
		Pack = Current;
		bReady = false;
		StartLayer();
	}
	auto* Land = GetWorld()->GetSubsystem<UPersonalTerrainGroundSubsystem>();
	// Until the shaders are compiled (editor builds) the engine would draw its default material over the picture.
	if (!Land || !Land->Ask(Pack) || !bReady || Material->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform)) return false;
	if (!Instance)
	{
		Instance = UMaterialInstanceDynamic::Create(Material, this);
		PersonalSkyVisibility::SetTextures(*Instance, {Sky, Land->GetGround(), Land->GetHeights()});
	}
	return true;
}

UCameraComponent* UPersonalSkyVisibilitySubsystem::WantedCamera()
{
	const UWorld* World = GetWorld();
	const APlayerController* Player = World->GetFirstPlayerController();
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	// The free camera is a view of the world as the character's is.
	UCameraComponent* Free = PersonalFreeCamera::Camera(World);
	if (!Pawn || (Player->GetViewTarget() != Pawn && !Free)) return nullptr;
	if (!Presenter.IsValid())
	{
		for (TObjectIterator<UACETerrainPresenterComponent> It; It; ++It)
		{
			if (IsValid(*It) && It->GetWorld() == World)
			{
				Presenter = *It;
				break;
			}
		}
	}
	const UGameInstance* Game = World->GetGameInstance();
	const auto* Client = Game ? Game->GetSubsystem<UACEClientSubsystem>() : nullptr;
	const auto* Dat = Game ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
	if (!Presenter.IsValid() || !Client || !Dat || Dat->IsInPortalSpace()
		|| !PersonalSkyVisibility::IsShownAt(*Presenter, uint32(Client->GetPlayerPosition().CellId))) return nullptr;
	if (Free) return Free;
	// The one AActor::CalcCamera uses.
	TInlineComponentArray<UCameraComponent*> Cameras(Pawn);
	for (UCameraComponent* Camera : Cameras) if (Camera->IsActive()) return Camera;
	return nullptr;
}

void UPersonalSkyVisibilitySubsystem::Attach(UCameraComponent* Camera)
{
	UCameraComponent* Old = AttachedTo.Get();
	if (Old == Camera) return;
	if (Old && Instance) Old->RemoveBlendable(Instance.Get());
	if (Camera) Camera->AddOrUpdateBlendable(Instance.Get());
	AttachedTo = Camera;
}

void UPersonalSkyVisibilitySubsystem::Tick(float DeltaTime)
{
	using namespace PersonalSkyVisibility;
	UCameraComponent* Camera = nullptr;
	if (IsOn())
	{
		const UGameInstance* Game = GetWorld()->GetGameInstance();
		const auto* Packs = Game ? Game->GetSubsystem<UPersonalWorldPackSubsystem>() : nullptr;
		if (Follow(Packs ? Packs->GetPack() : nullptr)) Camera = WantedCamera();
	}
	if (Camera)
	{
		const auto* Shadows = GetWorld()->GetSubsystem<UPersonalTerrainShadowSubsystem>();
		const TOptional<PersonalTerrainShadow::FCurrent> Shadow = Shadows ? Shadows->GetCurrent() : TOptional<PersonalTerrainShadow::FCurrent>();
		SetParameters(*Instance, Settings(), Shadow.GetPtrOrNull(), Presenter->WorldScale);
	}
	Attach(Camera);
}
