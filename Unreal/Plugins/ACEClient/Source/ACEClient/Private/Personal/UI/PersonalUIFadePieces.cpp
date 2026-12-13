#include "Personal/UI/PersonalUIFadePieces.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Brushes/SlateNoResource.h"
#include "Engine/Texture2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "UObject/StrongObjectPtr.h"

namespace PersonalUIFadePieces
{
namespace
{
	struct FParts
	{
		bool bOk = false;
		TStrongObjectPtr<UTexture2D> FaceTexture;
		TStrongObjectPtr<UTexture2D> FrameTexture;
		TStrongObjectPtr<UTexture2D> MaskTexture;
		FSlateBrush FaceBrush;
		FSlateBrush FrameBrush;
		FSlateBrush MaskBrush;
	};

	/** By the theme folder, the step and the piece. */
	TMap<FString, TUniquePtr<FParts>>& Cache()
	{
		static TMap<FString, TUniquePtr<FParts>> C;
		return C;
	}

	UTexture2D* MakeTexture(int32 W, int32 H, const TArray<uint8>& Bgra)
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		if (!Texture)
		{
			return nullptr;
		}
		void* Data = Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bgra.GetData(), Bgra.Num());
		Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
		// As the style's own textures (FPersonalUIStyle::LoadTexture).
		Texture->SRGB = true;
		Texture->Filter = TF_Nearest;
		Texture->LODGroup = TEXTUREGROUP_UI;
		Texture->NeverStream = true;
		Texture->UpdateResource();
		return Texture;
	}

	const FParts& PartsOf(FName Piece)
	{
		// The style's brush first: it loads the step's pictures and has the piece's size and margins.
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		const FSlateBrush* Whole = Style.GetBrush(Piece);
		// Plan 48: the baked set the piece is drawn from at the active step (the tabs are nine-slices: the matching made step).
		const int32 Step = Style.SetAt(Piece, PersonalUIScale::Step());
		const FString Path = FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Step, *Piece.ToString());
		TUniquePtr<FParts>& Slot = Cache().FindOrAdd(Path);
		if (Slot)
		{
			return *Slot;
		}
		Slot = MakeUnique<FParts>();
		FParts& P = *Slot;
		TArray<uint8> Bytes;
		if (!Whole || Style.IsFallback(Piece) || !FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
		{
			return P;
		}
		IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Decoder = Module.CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Raw;
		if (!Decoder || !Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) || Decoder->GetWidth() < 1 || Decoder->GetHeight() < 1
			|| Decoder->GetWidth() > 4096 || Decoder->GetHeight() > 4096 || !Decoder->GetRaw(ERGBFormat::BGRA, 8, Raw))
		{
			return P;
		}
		const int32 W = int32(Decoder->GetWidth()), H = int32(Decoder->GetHeight());
		TArray<uint8> Face, Frame, Mask;
		Face.SetNumUninitialized(W * H * 4);
		Frame.SetNumZeroed(W * H * 4);
		Mask.SetNumZeroed(W * H * 4);
		for (int32 I = 0; I < W * H; ++I)
		{
			const uint8 B = Raw[I * 4], G = Raw[I * 4 + 1], R = Raw[I * 4 + 2], A = Raw[I * 4 + 3];
			const bool bFrame = A > 0 && int32(R) - int32(B) > 4;
			const bool bFace = A > 0 && !bFrame;
			// The face: its own pixels; black and opaque elsewhere (the frame's place and the cut corners).
			Face[I * 4] = bFace ? B : 0;
			Face[I * 4 + 1] = bFace ? G : 0;
			Face[I * 4 + 2] = bFace ? R : 0;
			Face[I * 4 + 3] = 255;
			// The mask: black at the face pixel's own alpha.
			Mask[I * 4 + 3] = bFace ? A : 0;
			if (bFrame)
			{
				Frame[I * 4] = B;
				Frame[I * 4 + 1] = G;
				Frame[I * 4 + 2] = R;
				Frame[I * 4 + 3] = A;
			}
		}
		UTexture2D* FaceTexture = MakeTexture(W, H, Face);
		UTexture2D* FrameTexture = MakeTexture(W, H, Frame);
		UTexture2D* MaskTexture = MakeTexture(W, H, Mask);
		if (!FaceTexture || !FrameTexture || !MaskTexture)
		{
			return P;
		}
		P.FaceTexture.Reset(FaceTexture);
		P.FrameTexture.Reset(FrameTexture);
		P.FaceBrush = *Whole;
		P.FaceBrush.SetResourceObject(FaceTexture);
		P.FrameBrush = *Whole;
		P.FrameBrush.SetResourceObject(FrameTexture);
		P.MaskTexture.Reset(MaskTexture);
		P.MaskBrush = *Whole;
		P.MaskBrush.SetResourceObject(MaskTexture);
		P.bOk = true;
		return P;
	}
}

const FSlateBrush* Face(FName Piece)
{
	const FParts& P = PartsOf(Piece);
	return P.bOk ? &P.FaceBrush : nullptr;
}

const FSlateBrush* Frame(FName Piece)
{
	const FParts& P = PartsOf(Piece);
	return P.bOk ? &P.FrameBrush : nullptr;
}

const FSlateBrush* FaceMask(FName Piece)
{
	const FParts& P = PartsOf(Piece);
	return P.bOk ? &P.MaskBrush : nullptr;
}

void ResetForTests()
{
	Cache().Reset();
}
}
