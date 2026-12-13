#include "Personal/UI/PersonalUIBackpackRig.h"
#include "Personal/UI/PersonalUIBackpackPick.h"
#include "ACECharacterAppearanceComponent.h"
#include "ACERetailPaperDoll.h"
#include "ACETypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/TextRenderComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"

namespace PersonalUIBackpackRig
{
namespace
{
	/** Far from the playfield (and from the retail paper doll's rig at -50000, -46000, -50000), so neither light reaches the other. */
	const FVector RigPlace(-62000.f, -58000.f, -60000.f);

	UACECharacterAppearanceComponent* AppearanceOf(AActor* Actor)
	{
		return Actor ? Actor->FindComponentByClass<UACECharacterAppearanceComponent>() : nullptr;
	}

	/**
	 * A part of the figure: a mesh under the appearance's mesh root (not the capsule, a collision piece or a label). As the retail
	 * paper doll (RefreshPaperDollPreview), every such part is shown, whatever visibility the appearance left on it.
	 */
	bool IsFigurePart(const UPrimitiveComponent* Prim, const UACECharacterAppearanceComponent* Appearance)
	{
		return Prim && Appearance && Prim->IsA<UMeshComponent>() && Appearance->GetMeshRoot() && Prim->IsAttachedTo(Appearance->GetMeshRoot())
			&& !Prim->ComponentHasTag(TEXT("ACECollisionOnly")) && !Prim->IsA<UCapsuleComponent>() && !Prim->IsA<UTextRenderComponent>();
	}
}

FFit FitCamera(TConstArrayView<FVector> InPoints, float Aspect, float MarginShare)
{
	FFit Out;
	if (InPoints.Num() == 0 || Aspect <= 0.f)
	{
		return Out;
	}
	// At most a few thousand points: the fit is worked out by halving, over every point each time.
	TArray<FVector, TInlineAllocator<1>> Few;
	TConstArrayView<FVector> Points = InPoints;
	constexpr int32 MaxPoints = 6000;
	if (InPoints.Num() > MaxPoints)
	{
		const int32 Stride = FMath::DivideAndRoundUp(InPoints.Num(), MaxPoints);
		for (int32 I = 0; I < InPoints.Num(); I += Stride)
		{
			Few.Add(InPoints[I]);
		}
		Points = Few;
	}
	FBox Box(ForceInit);
	for (const FVector& P : Points)
	{
		Box += P;
	}
	const double TanV = FMath::Tan(FMath::DegreesToRadians(double(VerticalFovDegrees) * 0.5));
	const double TanH = TanV * Aspect;
	// The figure's top and bottom MarginShare of the height inside the picture's edges; its sides the same margin in pixels.
	const double WantV = 2.0 * (1.0 - 2.0 * MarginShare) * TanV;
	const double WantH = 2.0 * (1.0 - 2.0 * MarginShare / Aspect) * TanH;

	// Seen from a camera at depth Yc, an axis's spread: the highest and lowest (A - Mid) / (Y - Yc).
	auto Spread = [&Points](double Yc, int32 Axis, double Mid, double& Hi, double& Lo)
	{
		Hi = -DBL_MAX;
		Lo = DBL_MAX;
		for (const FVector& P : Points)
		{
			const double S = (P[Axis] - Mid) / (P.Y - Yc);
			Hi = FMath::Max(Hi, S);
			Lo = FMath::Min(Lo, S);
		}
	};
	// The camera's place on an axis that centers the figure, and the figure's span seen from there.
	auto Center = [&](double Yc, int32 Axis, double& Mid)
	{
		double A = Box.Min[Axis], B = Box.Max[Axis], Hi = 0.0, Lo = 0.0;
		for (int32 I = 0; I < 50; ++I)
		{
			Mid = 0.5 * (A + B);
			Spread(Yc, Axis, Mid, Hi, Lo);
			(Hi + Lo > 0.0 ? A : B) = Mid;
		}
		Mid = 0.5 * (A + B);
		Spread(Yc, Axis, Mid, Hi, Lo);
		return Hi - Lo;
	};
	// How far in front of the nearest point the camera must be for a span (the span shrinks as it moves back).
	auto DistanceFor = [&](int32 Axis, double Want)
	{
		double Near = 0.01, Far = 1.0e6, Mid = 0.0;
		for (int32 I = 0; I < 60; ++I)
		{
			const double D = 0.5 * (Near + Far);
			(Center(Box.Min.Y - D, Axis, Mid) > Want ? Near : Far) = D;
		}
		return Far;
	};
	double Distance = DistanceFor(2, WantV);
	double MidX = 0.0, MidZ = 0.0;
	if (Center(Box.Min.Y - Distance, 0, MidX) > WantH)
	{
		Distance = DistanceFor(0, WantH);
		Out.bWidthLimited = true;
	}
	const double Yc = Box.Min.Y - Distance;
	Center(Yc, 0, MidX);
	Center(Yc, 2, MidZ);
	Out.Camera = FVector(MidX, Yc, MidZ);
	Out.bValid = true;
	return Out;
}

void FigurePoints(AActor* Actor, TArray<FVector>& Out)
{
	Out.Reset();
	const UACECharacterAppearanceComponent* Appearance = AppearanceOf(Actor);
	if (!Appearance)
	{
		return;
	}
	TArray<UPrimitiveComponent*> Prims;
	Actor->GetComponents(Prims);
	for (UPrimitiveComponent* Prim : Prims)
	{
		if (!IsFigurePart(Prim, Appearance))
		{
			continue;
		}
		const FTransform& T = Prim->GetComponentTransform();
		int32 Added = 0;
		if (const UProceduralMeshComponent* Proc = Cast<UProceduralMeshComponent>(Prim))
		{
			// A part's vertices; a pooled part with no geometry adds none.
			for (int32 S = 0; S < Proc->GetNumSections(); ++S)
			{
				const FProcMeshSection* Section = const_cast<UProceduralMeshComponent*>(Proc)->GetProcMeshSection(S);
				if (!Section || !Section->bSectionVisible)
				{
					continue;
				}
				for (const FProcMeshVertex& V : Section->ProcVertexBuffer)
				{
					Out.Add(T.TransformPosition(V.Position));
					++Added;
				}
			}
		}
		if (Added == 0 && !Prim->IsA<UProceduralMeshComponent>())
		{
			Prim->UpdateBounds();
			const FBox B = Prim->Bounds.GetBox();
			for (int32 C = 0; C < 8; ++C)
			{
				Out.Add(FVector((C & 1) ? B.Max.X : B.Min.X, (C & 2) ? B.Max.Y : B.Min.Y, (C & 4) ? B.Max.Z : B.Min.Z));
			}
		}
	}
}

bool FRig::IsIn(UWorld* World) const
{
	return World && Actor.IsValid() && Actor->GetWorld() == World && CaptureComponent.IsValid() && Target;
}

bool FRig::Ensure(UWorld* World)
{
	if (IsIn(World))
	{
		return true;
	}
	Release();
	if (!World)
	{
		return false;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* NewActor = World->SpawnActor<AActor>(AActor::StaticClass(), RigPlace, FRotator::ZeroRotator, Params);
	if (!NewActor)
	{
		return false;
	}
	// As the retail paper doll's rig (UACEUIGameplayBinder::EnsurePaperDollPreviewRig): the actor stays visible in game (hiding it
	// hides it from the capture too); its parts are shown to the capture only.
	USceneComponent* Root = NewObject<USceneComponent>(NewActor, TEXT("PersonalBackpackRoot"));
	NewActor->SetRootComponent(Root);
	Root->RegisterComponent();
	NewActor->SetActorLocation(RigPlace);
	UACECharacterAppearanceComponent* Appearance = NewObject<UACECharacterAppearanceComponent>(NewActor, TEXT("PersonalBackpackAppearance"));
	Appearance->RegisterComponent();
	// The retail rig's light: a point light above, in front and to the side of the character, no shadows.
	UPointLightComponent* Light = NewObject<UPointLightComponent>(NewActor, TEXT("PersonalBackpackLight"));
	Light->SetupAttachment(Root);
	Light->RegisterComponent();
	Light->SetIntensity(3000.f);
	Light->SetAttenuationRadius(1200.f);
	Light->SetCastShadows(false);
	Light->SetRelativeLocation(FVector(-150.f, -80.f, 150.f));
	UTextureRenderTarget2D* NewTarget = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
	NewTarget->ClearColor = FLinearColor(0.f, 0.f, 0.f, 1.f);
	NewTarget->InitCustomFormat(TargetW, TargetH, PF_FloatRGBA, true);
	NewTarget->UpdateResourceImmediate(true);
	// The retail rig's capture settings.
	USceneCaptureComponent2D* Capture = NewObject<USceneCaptureComponent2D>(NewActor, TEXT("PersonalBackpackCapture"));
	Capture->SetupAttachment(Root);
	Capture->RegisterComponent();
	Capture->SetAbsolute(true, true, true);
	Capture->TextureTarget = NewTarget;
	Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetMotionBlur(false);
	Capture->ShowFlags.SetAntiAliasing(false);
	Capture->ShowFlags.SetEyeAdaptation(false);
	Capture->ShowFlags.SetBloom(false);
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->FOVAngle = ACERetailPaperDoll::HorizontalFov(float(TargetW) / float(TargetH));
	Actor = NewActor;
	CaptureComponent = Capture;
	Target.Reset(NewTarget);
	Fit = FFit();
	return true;
}

bool FRig::Apply(const FACEWorldObject& Object, uint32 PoseAnimation)
{
	AActor* Rig = Actor.Get();
	UACECharacterAppearanceComponent* Appearance = AppearanceOf(Rig);
	USceneCaptureComponent2D* Capture = CaptureComponent.Get();
	if (!Rig || !Appearance || !Capture)
	{
		return false;
	}
	// As the retail paper doll: the character as it is (its own size and materials), never treated as the hidden local player.
	FACEWorldObject Preview = Object;
	Preview.bIsSelf = false;
	Appearance->ClearAppearance();
	if (!Appearance->ApplyWorldObject(Preview, 100.f, false))
	{
		return false;
	}
	// Standing still in the inventory's pose (posed at once), facing front.
	Appearance->SetPreviewAnimation(PoseAnimation, false, 1);
	Appearance->SetComponentTickEnabled(false);
	if (USceneComponent* MeshRoot = Appearance->GetMeshRoot())
	{
		MeshRoot->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	}
	Capture->ClearShowOnlyComponents();
	TArray<UPrimitiveComponent*> Prims;
	Rig->GetComponents(Prims);
	// The appearance reuses its part components for the next character: the rig's own hidden flag from an earlier character is
	// cleared first (as the client's examine rig, ApplyPreviewCaptureAppearance).
	for (UPrimitiveComponent* Prim : Prims)
	{
		if (Prim && Prim->IsA<UMeshComponent>() && Appearance->GetMeshRoot() && Prim->IsAttachedTo(Appearance->GetMeshRoot()))
		{
			Prim->SetHiddenInGame(false);
		}
	}
	for (UPrimitiveComponent* Prim : Prims)
	{
		if (!IsFigurePart(Prim, Appearance))
		{
			if (Prim && (Prim->IsA<UMeshComponent>() || Prim->IsA<UCapsuleComponent>() || Prim->IsA<UTextRenderComponent>()))
			{
				Prim->SetHiddenInGame(true);
			}
			continue;
		}
		Prim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Prim->SetHiddenInGame(false);
		Prim->SetVisibility(true, false);
		Prim->SetVisibleInSceneCaptureOnly(true);
		Capture->ShowOnlyComponent(Prim);
	}
	// The camera fitted to the posed figure.
	TArray<FVector> Points;
	FigurePoints(Rig, Points);
	Fit = FitCamera(Points, float(TargetW) / float(TargetH), MarginCss / BoxHeightCss);
	if (!Fit.bValid)
	{
		return false;
	}
	Capture->FOVAngle = ACERetailPaperDoll::HorizontalFov(float(TargetW) / float(TargetH));
	Capture->SetWorldLocation(Fit.Camera);
	Capture->SetWorldRotation(FRotator(0.f, 90.f, 0.f));
	Capture->CaptureScene();
	return true;
}

bool FRig::RayAt(FVector2D UV, FVector& OutOrigin, FVector& OutDir) const
{
	const USceneCaptureComponent2D* Capture = CaptureComponent.Get();
	if (!Capture || !Fit.bValid)
	{
		return false;
	}
	// The capture's horizontal field of view; the vertical one follows from the picture's aspect (as it draws).
	const double Aspect = double(TargetW) / double(TargetH);
	const double TanH = FMath::Tan(FMath::DegreesToRadians(double(Capture->FOVAngle) * 0.5));
	const double TanV = TanH / Aspect;
	const double X = 2.0 * UV.X - 1.0;
	const double Y = 1.0 - 2.0 * UV.Y;
	const FTransform& T = Capture->GetComponentTransform();
	OutOrigin = T.GetLocation();
	OutDir = (T.GetUnitAxis(EAxis::X) + T.GetUnitAxis(EAxis::Y) * (X * TanH) + T.GetUnitAxis(EAxis::Z) * (Y * TanV)).GetSafeNormal();
	return !OutDir.IsNearlyZero();
}

int32 FRig::PartAt(FVector2D UV) const
{
	FVector Origin, Dir;
	if (!RayAt(UV, Origin, Dir))
	{
		return INDEX_NONE;
	}
	const double Start = FPlatformTime::Seconds();
	const PersonalUIBackpackPick::FTrace Trace = PersonalUIBackpackPick::TraceFigure(Actor.Get(), Origin, Dir);
	PersonalUIBackpackPick::NoteCost(FPlatformTime::Seconds() - Start, Trace);
	return Trace.Part;
}

void FRig::CaptureAgain()
{
	if (USceneCaptureComponent2D* Capture = CaptureComponent.Get())
	{
		Capture->CaptureScene();
	}
}

void FRig::Release()
{
	if (AActor* Old = Actor.Get())
	{
		Old->Destroy();
	}
	Actor.Reset();
	CaptureComponent.Reset();
	Target.Reset();
	Fit = FFit();
}
}
