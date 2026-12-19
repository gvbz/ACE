#include "Personal/PersonalTerrainShadow.h"
#include "ACERuntimeOptions.h"
#include "Async/Async.h"
#include "Components/DirectionalLightComponent.h"
#include "Dat/ACELandblockMeshBuilder.h"
#include "Engine/DirectionalLight.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Personal/PersonalOptionVariable.h"
#include "Personal/PersonalTerrainGround.h"
#include "Personal/PersonalWorldPackSubsystem.h"
#include "RHI.h"
#include "Tasks/Task.h"
#include "TextureResource.h"

namespace PersonalTerrainShadow
{
namespace
{
	FPersonalOptionVariable OptionVariable(TEXT("personal.TerrainShadow.Draw"), OptionKey, true,
		TEXT("1 hills shade the land, the far terrain and objects; 0 off. The same setting as the option Terrain Shadows."));
	TAutoConsoleVariable<float> CVarEdgeSoftness(TEXT("personal.TerrainShadow.EdgeSoftness"), .03f,
		TEXT("0 to 0.2: width of the terrain shadow's edge, as a tangent of the sun's height. One step of the stored angles is 0.008."));
	TAutoConsoleVariable<float> CVarStrength(TEXT("personal.TerrainShadow.Strength"), 1.f,
		TEXT("0 to 1: how much of the sun's light the terrain shadow takes away."));
	TAutoConsoleVariable<int32> CVarTallObjects(TEXT("personal.TerrainShadow.TallObjects"), 1,
		TEXT("1 a point above the ground gets the terrain shadow of its own height; 0 the shadow of the ground below it."));

	/** Far beyond the fog end. The engine starts to fade a light function at 80% of this distance. */
	constexpr float FadeDistanceCm = 1.e8f;
}

FSun SunOf(const FVector& LightDirection)
{
	const FVector Toward = -LightDirection;
	const double Flat = FMath::Max(FMath::Sqrt(Toward.X * Toward.X + Toward.Y * Toward.Y), 1e-4);
	double Turn = FMath::Atan2(Toward.Y, -Toward.X) / UE_DOUBLE_TWO_PI;
	Turn -= FMath::FloorToDouble(Turn);
	FSun Sun;
	Sun.Step = float(Turn * Directions);
	if (Sun.Step >= Directions) Sun.Step = 0.f;
	Sun.Tangent = float(Toward.Z / Flat);
	return Sun;
}

FPair PairOf(float Step)
{
	const int32 Low = FMath::FloorToInt32(Step) & (Directions - 1);
	const int32 High = (Low + 1) & (Directions - 1);
	return (Low & 1) == 0 ? FPair{Low, High} : FPair{High, Low};
}

float BlendOf(const FPair& Pair, float Step)
{
	// Steps from a stored direction to the sun, the short way around.
	auto From = [Step](int32 Direction)
	{
		float Delta = FMath::Fmod(Step - Direction, float(Directions));
		if (Delta > Directions / 2) Delta -= Directions;
		if (Delta < -Directions / 2) Delta += Directions;
		return FMath::Abs(Delta);
	};
	const float Even = From(Pair.Even), Odd = From(Pair.Odd);
	if (Even <= 1.f && Odd <= 1.f) return Even;
	return Odd < Even ? 1.f : 0.f;
}

float GroundAt(const TArray<uint8>& Ground, const TArray<float>& Heights, double CornerX, double CornerY)
{
	const int32 X = FMath::Clamp(FMath::FloorToInt32(CornerX), 0, Dim - 2), Y = FMath::Clamp(FMath::FloorToInt32(CornerY), 0, Dim - 2);
	const float FX = FMath::Clamp(float(CornerX - X), 0.f, 1.f), FY = FMath::Clamp(float(CornerY - Y), 0.f, 1.f);
	auto At = [&](int32 East, int32 North) { return Heights[Ground[(Y + North) * Dim + X + East]]; };
	const float SW = At(0, 0), SE = At(1, 0), NW = At(0, 1), NE = At(1, 1);
	if (FACELandblockMeshBuilder::GetSplitDir((uint32(X / 8) << 24) | (uint32(Y / 8) << 16), X % 8, Y % 8))
	{
		// The diagonal from southeast to northwest.
		return FX + FY <= 1.f ? SW + FX * (SE - SW) + FY * (NW - SW) : NE + (1.f - FX) * (NW - NE) + (1.f - FY) * (SE - NE);
	}
	return FX >= FY ? SW + FX * (SE - SW) + FY * (NE - SE) : SW + FY * (NW - SW) + FX * (NE - NW);
}

float HorizonAbove(float Tangent, float InverseDistance, float Above)
{
	return Tangent - FMath::Max(Above, 0.f) * InverseDistance;
}

float Light(float EvenHorizon, float OddHorizon, float Blend, float SunTangent, float Softness, float ShadowStrength)
{
	const float Horizon = FMath::Lerp(EvenHorizon, OddHorizon, Blend);
	const float Lit = FMath::Clamp((SunTangent - Horizon) / FMath::Max(Softness, 1e-4f) + .5f, 0.f, 1.f);
	return FMath::Lerp(1.f - ShadowStrength, 1.f, Lit);
}

bool IsOn() { return OptionVariable.IsOn() && !ACERuntimeOptions::ClassicRendering(); }
float EdgeSoftness() { return FMath::Clamp(CVarEdgeSoftness.GetValueOnGameThread(), 0.f, .2f); }
float Strength() { return FMath::Clamp(CVarStrength.GetValueOnGameThread(), 0.f, 1.f); }
bool TallObjects() { return CVarTallObjects.GetValueOnGameThread() != 0; }

void Interleave(const TArray<uint8>& Even, const TArray<uint8>& Odd, TArray<uint8>& Out)
{
	check(Even.Num() == Odd.Num());
	Out.SetNumUninitialized(Even.Num() * 2);
	uint8* To = Out.GetData();
	for (int32 I = 0; I < Even.Num(); ++I)
	{
		To[2 * I] = Even[I];
		To[2 * I + 1] = Odd[I];
	}
}

UTexture2D* MakeTexture(int32 Width, int32 Height, EPixelFormat Format)
{
	UTexture2D* Made = UTexture2D::CreateTransient(Width, Height, Format);
	if (!Made) return nullptr;
	Made->SRGB = false;
	Made->Filter = TF_Bilinear;
	Made->AddressX = TA_Clamp;
	Made->AddressY = TA_Clamp;
	Made->NeverStream = true;
	Made->LODGroup = TEXTUREGROUP_Pixels2D;
	FByteBulkData& Bulk = Made->GetPlatformData()->Mips[0].BulkData;
	FMemory::Memzero(Bulk.Lock(LOCK_READ_WRITE), int64(Width) * Height * GPixelFormats[Format].BlockBytes);
	Bulk.Unlock();
	Made->UpdateResource();
	return Made;
}

void Upload(UTexture2D& Texture, const TSharedRef<TArray<uint8>, ESPMode::ThreadSafe>& Bytes)
{
	const int32 Width = Texture.GetSizeX(), Height = Texture.GetSizeY(), PixelBytes = GPixelFormats[Texture.GetPixelFormat()].BlockBytes;
	check(Bytes->Num() == Width * Height * PixelBytes);
	auto* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Width, Height);
	Texture.UpdateTextureRegions(0, 1, Region, Width * PixelBytes, PixelBytes, Bytes->GetData(),
		[Bytes](uint8*, const FUpdateTextureRegion2D* Done) { delete Done; });
}

void SetTextures(UMaterialInstanceDynamic& Material, const FTextures& Textures)
{
	Material.SetTextureParameterValue(TEXT("Angles"), Textures.Angles);
	Material.SetTextureParameterValue(TEXT("Distances"), Textures.Distances);
	Material.SetTextureParameterValue(TEXT("Ground"), Textures.Ground);
	Material.SetTextureParameterValue(TEXT("Heights"), Textures.Heights);
}

void SetParameters(UMaterialInstanceDynamic& Material, float Blend, float SunTangent, float WorldScale)
{
	Material.SetScalarParameterValue(TEXT("CellsPerUnit"), 1.f / (PersonalHorizon::CellMeters * FMath::Max(WorldScale, 1.f)));
	Material.SetScalarParameterValue(TEXT("Blend"), Blend);
	Material.SetScalarParameterValue(TEXT("SunTangent"), SunTangent);
	Material.SetScalarParameterValue(TEXT("EdgeSoftness"), EdgeSoftness());
	Material.SetScalarParameterValue(TEXT("Strength"), Strength());
	Material.SetScalarParameterValue(TEXT("TallObjects"), TallObjects() ? 1.f : 0.f);
}

void SetFunction(UDirectionalLightComponent& Light, UMaterialInstanceDynamic* Material)
{
	if (Light.LightFunctionMaterial == Material) return;
	if (Material)
	{
		Light.SetLightFunctionFadeDistance(FadeDistanceCm);
		// What the function fades to: full light, not the engine's half.
		Light.SetLightFunctionDisabledBrightness(1.f);
	}
	Light.SetLightFunctionMaterial(Material);
}

void UpdateSun(ADirectionalLight& Sun, const FVector& LightDirection, float WorldScale)
{
	const UWorld* World = Sun.GetWorld();
	auto* Shadow = World ? World->GetSubsystem<UPersonalTerrainShadowSubsystem>() : nullptr;
	auto* Component = Sun.FindComponentByClass<UDirectionalLightComponent>();
	if (Shadow && Component) Shadow->UpdateSun(*Component, LightDirection, WorldScale);
}
}

bool UPersonalTerrainShadowSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return PLATFORM_DESKTOP && World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

void UPersonalTerrainShadowSubsystem::Deinitialize()
{
	Pack.Reset();
	Super::Deinitialize();
}

bool UPersonalTerrainShadowSubsystem::Prepare()
{
	using namespace PersonalTerrainShadow;
	if (bFailed) return false;
	if (Material) return true;
	Material = LoadObject<UMaterial>(nullptr, MaterialPath);
	Angles = MakeTexture(Dim, Dim, PF_R8G8);
	Distances = MakeTexture(Dim, Dim, PF_R8G8);
	bFailed = !Material || !Angles || !Distances;
	if (bFailed) UE_LOG(LogTemp, Warning, TEXT("PersonalTerrainShadow: no terrain shadow, %s cannot be made"), Material ? TEXT("a texture") : MaterialPath);
	return !bFailed;
}

void UPersonalTerrainShadowSubsystem::UsePack(const PersonalWorldPack::FPackPtr& NewPack)
{
	Pack = NewPack;
	Shown = {};
	bSwapBusy = false;
}

void UPersonalTerrainShadowSubsystem::StartSwap(const PersonalTerrainShadow::FPair& Pair)
{
	using namespace PersonalTerrainShadow;
	using FBytes = TSharedRef<TArray<uint8>, ESPMode::ThreadSafe>;
	bSwapBusy = true;
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Weak = TWeakObjectPtr<UPersonalTerrainShadowSubsystem>(this), Source = Pack, Pair]()
	{
		const double Start = FPlatformTime::Seconds();
		const FBytes AnglePixels = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>(), DistancePixels = MakeShared<TArray<uint8>, ESPMode::ThreadSafe>();
		auto Two = [&](EPersonalWorldLayer Layer, const FBytes& Out)
		{
			TArray<uint8> Even, Odd;
			if (!Source->Read(Layer, Pair.Even, Even) || !Source->Read(Layer, Pair.Odd, Odd) || Even.Num() != PersonalHorizon::PlaneBytes || Odd.Num() != Even.Num()) return false;
			Interleave(Even, Odd, *Out);
			return true;
		};
		const bool bRead = Two(EPersonalWorldLayer::Horizon, AnglePixels) && Two(EPersonalWorldLayer::HorizonDistance, DistancePixels);
		const double Worker = FPlatformTime::Seconds() - Start;
		AsyncTask(ENamedThreads::GameThread, [=]()
		{
			UPersonalTerrainShadowSubsystem* Self = Weak.Get();
			if (!Self || Self->Pack != Source || !Self->Angles) return;
			if (!bRead)
			{
				// Stays busy: the same pack would give the same again.
				UE_LOG(LogTemp, Warning, TEXT("PersonalTerrainShadow: the world pack has no directions %d and %d; the shadow stays as it is"), Pair.Even, Pair.Odd);
				return;
			}
			const double Begin = FPlatformTime::Seconds();
			// The render thread copies the pixels before it draws a frame with the parameters set after this.
			Upload(*Self->Angles, AnglePixels);
			Upload(*Self->Distances, DistancePixels);
			Self->Shown = Pair;
			Self->bSwapBusy = false;
			UE_LOG(LogTemp, Log, TEXT("PersonalTerrainShadow: directions %d and %d (worker %.1f ms, game thread %.3f ms)"),
				Pair.Even, Pair.Odd, Worker * 1000., (FPlatformTime::Seconds() - Begin) * 1000.);
		});
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}

void UPersonalTerrainShadowSubsystem::UpdateSun(UDirectionalLightComponent& Light, const FVector& LightDirection, float WorldScale)
{
	using namespace PersonalTerrainShadow;
	Drawn.Reset();
	auto Off = [&] { if (Instance && Light.LightFunctionMaterial == Instance) SetFunction(Light, nullptr); };
	if (!IsOn()) return Off();

	// Asked every time rather than through OnReady: that also finds a pack that was ready before this world, and a pack of other DAT files.
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	const auto* Packs = Game ? Game->GetSubsystem<UPersonalWorldPackSubsystem>() : nullptr;
	const PersonalWorldPack::FPackPtr Ready = Packs ? Packs->GetPack() : nullptr;
	if (Ready != Pack) UsePack(Ready);
	if (!Pack || !Prepare()) return Off();

	const FSun Sun = SunOf(LightDirection);
	const FPair Wanted = PairOf(Sun.Step);
	if (!bSwapBusy && !(Wanted == Shown)) StartSwap(Wanted);
	auto* Land = GetWorld()->GetSubsystem<UPersonalTerrainGroundSubsystem>();
	const bool bGround = Land && Land->Ask(Pack);
	// Until the shaders are compiled (editor builds) the engine would draw its default light function instead.
	if (!Shown.IsSet() || !bGround || Material->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform)) return Off();

	if (!Instance)
	{
		Instance = UMaterialInstanceDynamic::Create(Material, this);
		SetTextures(*Instance, {Angles, Distances, Land->GetGround(), Land->GetHeights()});
	}
	SetParameters(*Instance, BlendOf(Shown, Sun.Step), Sun.Tangent, WorldScale);
	SetFunction(Light, Instance);
	Drawn = Sun;
}

TOptional<PersonalTerrainShadow::FCurrent> UPersonalTerrainShadowSubsystem::GetCurrent() const
{
	using namespace PersonalTerrainShadow;
	// The option is asked here too: the sun may not have been updated since it changed.
	static const IConsoleVariable* Quality = IConsoleManager::Get().FindConsoleVariable(TEXT("r.LightFunctionQuality"));
	if (!Drawn || !IsOn() || (Quality && Quality->GetInt() <= 0)) return {};
	return FCurrent{Angles, Distances, BlendOf(Shown, Drawn->Step), Drawn->Tangent, EdgeSoftness(), Strength(), TallObjects()};
}
