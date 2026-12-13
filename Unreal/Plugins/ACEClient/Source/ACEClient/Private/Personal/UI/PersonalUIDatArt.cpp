#include "Personal/UI/PersonalUIDatArt.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Engine/Texture2D.h"
#include "Styling/SlateBrush.h"
#include "UI/ACEUIResourceResolver.h"

namespace PersonalUIDatArt
{
namespace
{
	struct FArtState
	{
		/** By picture, and by picture and color. A brush stays where it is once made (widgets keep its pointer). */
		TMap<uint64, TSharedPtr<FSlateBrush>> Brushes;
		FACEDatTextureResolver* TestResolver = nullptr;
	};

	FArtState& ArtState()
	{
		static FArtState S;
		return S;
	}

	FACEDatTextureResolver* Resolver()
	{
		if (ArtState().TestResolver)
		{
			return ArtState().TestResolver;
		}
		UACEClientSubsystem* C = PersonalUIServerWindows::Client();
		UACEUIResourceResolver* R = C ? C->GetUIResourceResolver() : nullptr;
		UACEDatSubsystem* Dat = R ? R->GetDatSubsystem() : nullptr;
		return Dat && Dat->IsDatReady() ? Dat->GetTextureResolver() : nullptr;
	}

	const FSlateBrush* Keep(uint64 Key, UTexture2D* Texture)
	{
		if (!Texture)
		{
			return nullptr;
		}
		TSharedPtr<FSlateBrush> B = MakeShared<FSlateBrush>();
		B->SetResourceObject(Texture);
		B->DrawAs = ESlateBrushDrawType::Image;
		B->ImageSize = FVector2D(double(Texture->GetSizeX()), double(Texture->GetSizeY()));
		ArtState().Brushes.Add(Key, B);
		return B.Get();
	}
}

const FSlateBrush* Brush(uint32 PictureId)
{
	if (PictureId == 0)
	{
		return nullptr;
	}
	const uint64 Key = uint64(PictureId) << 32;
	if (const TSharedPtr<FSlateBrush>* Found = ArtState().Brushes.Find(Key))
	{
		return Found->Get();
	}
	FACEDatTextureResolver* R = Resolver();
	if (!R)
	{
		return nullptr;
	}
	UTexture2D* Texture = R->GetOrCreateUiIconTexture(PictureId);
	if (Texture && !Texture->IsRooted())
	{
		// Kept for the run: the brush outlives the frame's drawing.
		Texture->AddToRoot();
	}
	return Keep(Key, Texture);
}

const FSlateBrush* BrushWithBlackAs(uint32 PictureId, FColor Color)
{
	if (PictureId == 0)
	{
		return nullptr;
	}
	Color.A = 255;
	const uint64 Key = (uint64(PictureId) << 32) | uint64(Color.ToPackedARGB());
	if (const TSharedPtr<FSlateBrush>* Found = ArtState().Brushes.Find(Key))
	{
		return Found->Get();
	}
	FACEDatTextureResolver* R = Resolver();
	FACEDatTexture Data;
	FACEDatDecodedSurface Surface;
	if (!R || !R->LoadTextureForUi(PictureId, Data) || !R->DecodeTextureForUi(Data, Surface) || Surface.Width <= 0 || Surface.Height <= 0)
	{
		return nullptr;
	}
	for (FColor& P : Surface.Pixels)
	{
		if (P.R == 0 && P.G == 0 && P.B == 0)
		{
			const uint8 A = P.A;
			P = Color;
			P.A = A;
		}
	}
	UTexture2D* Texture = FACEDatTextureResolver::CreateTransientRgbaUi(Surface.Width, Surface.Height, Surface.Pixels);
	if (Texture)
	{
		Texture->AddToRoot();
	}
	return Keep(Key, Texture);
}

FIntPoint SizeOf(uint32 PictureId)
{
	const FSlateBrush* B = Brush(PictureId);
	return B ? FIntPoint(FMath::RoundToInt(B->ImageSize.X), FMath::RoundToInt(B->ImageSize.Y)) : FIntPoint::ZeroValue;
}

void SetResolverForTests(FACEDatTextureResolver* InResolver)
{
	ArtState().TestResolver = InResolver;
	ArtState().Brushes.Reset();
}

TArray<uint32> Loaded()
{
	TSet<uint32> Ids;
	for (const TPair<uint64, TSharedPtr<FSlateBrush>>& Pair : ArtState().Brushes)
	{
		Ids.Add(uint32(Pair.Key >> 32));
	}
	TArray<uint32> Out = Ids.Array();
	Out.Sort();
	return Out;
}
}
