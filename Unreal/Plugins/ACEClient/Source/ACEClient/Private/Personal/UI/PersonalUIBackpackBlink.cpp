#include "Personal/UI/PersonalUIBackpackBlink.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPick.h"
#include "ACECharacterAppearanceComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace PersonalUIBackpackBlink
{
namespace
{
	struct FBlink
	{
		int32 Item = 0;
		TArray<int32> Parts;
		double StartedAt = 0.0;
		EPhase Phase = EPhase::None;
	};

	FBlink& Blink()
	{
		static FBlink B;
		return B;
	}

	FShow& Shower()
	{
		static FShow S;
		return S;
	}

	int32& Shown()
	{
		static int32 N = 0;
		return N;
	}

	double Now()
	{
		const FPersonalUIBackpackEnv& E = PersonalUIBackpack::Env();
		return E.Now ? E.Now() : FPlatformTime::Seconds();
	}

	void ShowNow(const FBlink& B, EPhase Phase)
	{
		++Shown();
		if (Shower())
		{
			Shower()(B.Parts, Phase);
		}
	}
}

EPhase PhaseAt(double Elapsed)
{
	return Elapsed < 0.0 || Elapsed >= Seconds ? EPhase::None : Elapsed < BrightSeconds ? EPhase::Bright : EPhase::Dark;
}

float StrengthIn(EPhase Phase, float Base)
{
	return Phase == EPhase::Bright ? Base + BrightAdd : Phase == EPhase::Dark ? Base * DarkFactor : Base;
}

TArray<int32> PartsOf(int32 Item, const TFunction<int32(int64 Mask)>& UpperWorn)
{
	TArray<int32> Out;
	if (Item == 0 || !UpperWorn)
	{
		return Out;
	}
	for (const PersonalUIBackpackPick::FRegion& Region : PersonalUIBackpackPick::Regions())
	{
		if (UpperWorn(Region.Mask) != Item)
		{
			continue;
		}
		for (const int32 Part : Region.Parts)
		{
			if (Part >= 0)
			{
				Out.AddUnique(Part);
			}
		}
	}
	return Out;
}

void FPartShade::Show(AActor* Actor, TConstArrayView<int32> Parts, EPhase Phase)
{
	if (Phase == EPhase::None)
	{
		Restore();
		return;
	}
	if (Slots.Num() == 0)
	{
		// As Thwargle's blink: every material of each part is replaced by a copy made from the same parent with the same values.
		const UACECharacterAppearanceComponent* Appearance = Actor ? Actor->FindComponentByClass<UACECharacterAppearanceComponent>() : nullptr;
		for (const int32 Part : Parts)
		{
			UPrimitiveComponent* Mesh = Appearance ? Cast<UPrimitiveComponent>(Appearance->GetPartMesh(Part)) : nullptr;
			for (int32 Index = 0; Mesh && Index < Mesh->GetNumMaterials(); ++Index)
			{
				UMaterialInterface* Original = Mesh->GetMaterial(Index);
				if (!Original)
				{
					continue;
				}
				const UMaterialInstanceDynamic* Source = Cast<UMaterialInstanceDynamic>(Original);
				UMaterialInstanceDynamic* Copy = UMaterialInstanceDynamic::Create(Source ? Source->Parent.Get() : Original, GetTransientPackage());
				if (!Copy)
				{
					continue;
				}
				Copy->CopyMaterialUniformParameters(Original);
				FSlot& Slot = Slots.AddDefaulted_GetRef();
				Slot.Mesh = Mesh;
				Slot.Index = Index;
				Slot.Original.Reset(Original);
				Slot.Copy.Reset(Copy);
				Original->GetScalarParameterValue(TEXT("EmissiveStrength"), Slot.Base);
				Mesh->SetMaterial(Index, Copy);
			}
		}
	}
	for (const FSlot& Slot : Slots)
	{
		// A part that got other materials since (the character was put on the rig again) is no longer the blink's.
		if (const UPrimitiveComponent* Mesh = Slot.Mesh.Get(); Mesh && Mesh->GetMaterial(Slot.Index) == Slot.Copy.Get())
		{
			Slot.Copy->SetScalarParameterValue(TEXT("EmissiveStrength"), StrengthIn(Phase, Slot.Base));
		}
	}
}

void FPartShade::Restore()
{
	for (const FSlot& Slot : Slots)
	{
		if (UPrimitiveComponent* Mesh = Slot.Mesh.Get(); Mesh && Mesh->GetMaterial(Slot.Index) == Slot.Copy.Get())
		{
			Mesh->SetMaterial(Slot.Index, Slot.Original.Get());
		}
	}
	Slots.Reset();
}

void SetShow(FShow Show)
{
	Stop();
	Shower() = MoveTemp(Show);
}

void Start(int32 InItem)
{
	FBlink& B = Blink();
	TArray<int32> Parts = PartsOf(InItem, PersonalUIBackpack::Env().UpperWorn);
	if (Parts.Num() == 0)
	{
		return;
	}
	// A blink that runs ends first: its parts as before, then the new one from its start.
	Stop();
	B.Item = InItem;
	B.Parts = MoveTemp(Parts);
	B.StartedAt = Now();
	B.Phase = EPhase::Bright;
	ShowNow(B, B.Phase);
}

void Tick()
{
	FBlink& B = Blink();
	if (B.Item == 0)
	{
		return;
	}
	const EPhase Next = PhaseAt(Now() - B.StartedAt);
	if (Next == B.Phase)
	{
		return;
	}
	B.Phase = Next;
	ShowNow(B, Next);
	if (Next == EPhase::None)
	{
		B = FBlink();
	}
}

void Stop()
{
	FBlink& B = Blink();
	if (B.Item != 0)
	{
		ShowNow(B, EPhase::None);
		B = FBlink();
	}
}

bool IsRunning()
{
	return Blink().Item != 0;
}

int32 Item()
{
	return Blink().Item;
}

EPhase Phase()
{
	return Blink().Phase;
}

int32 NumShown()
{
	return Shown();
}
}
