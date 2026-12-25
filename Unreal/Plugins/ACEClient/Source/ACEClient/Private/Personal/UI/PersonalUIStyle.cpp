#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIResample.h"
#include "Algo/Find.h"
#include "Async/ParallelFor.h"
#include "CoreGlobals.h"
#include "HAL/PlatformTime.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Rendering/SlateRenderer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateStyle.h"

namespace PersonalUIStyleData
{
	FString TestDir;

	const TCHAR* const Baked[] = {
		TEXT("frame_full"), TEXT("frame_thin"), TEXT("shadow_panel"), TEXT("titlebar"),
		TEXT("tile_stone"), TEXT("tile_grain"), TEXT("tile_cloud"),
		TEXT("button_red"), TEXT("button_red_pressed"), TEXT("button_red_hover"), TEXT("button_red_disabled"),
		TEXT("button_red_low"), TEXT("button_red_low_pressed"), TEXT("button_red_low_hover"), TEXT("button_red_low_disabled"),
		TEXT("button_grey"), TEXT("button_grey_pressed"), TEXT("button_grey_hover"), TEXT("button_grey_disabled"),
		TEXT("button_grey_low"), TEXT("button_grey_low_pressed"), TEXT("button_grey_low_hover"), TEXT("button_grey_low_disabled"),
		TEXT("button_menu"), TEXT("button_menu_pressed"), TEXT("button_menu_hover"),
		TEXT("winbtn"), TEXT("winbtn_hover"), TEXT("winbtn_held"),
		TEXT("winbtn_close"), TEXT("winbtn_close_hover"), TEXT("winbtn_close_held"),
		TEXT("winbtn_minimize"), TEXT("winbtn_minimize_hover"), TEXT("winbtn_minimize_held"),
		// Stage C and later; not drawn yet.
		TEXT("winbtn_expand"), TEXT("winbtn_expand_hover"), TEXT("winbtn_expand_held"),
		TEXT("winbtn_pin"), TEXT("winbtn_pin_hover"), TEXT("winbtn_pin_held"),
		TEXT("winbtn_pin_on"), TEXT("winbtn_pin_on_hover"), TEXT("winbtn_pin_on_held"),
	};

	/** Frame cost (2026-12-03): how many times a piece's look was asked for (tests). */
	int32 Lookups = 0;

	/** A PNG file's BGRA pixels. */
	bool ReadPng(const FString& Path, TArray64<uint8>& Raw, FIntPoint& Size)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
		{
			return false;
		}
		IImageWrapperModule& Module = FModuleManager::GetModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const TSharedPtr<IImageWrapper> Decoder = Module.CreateImageWrapper(EImageFormat::PNG);
		if (!Decoder || !Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) || Decoder->GetWidth() < 1 || Decoder->GetHeight() < 1
			|| Decoder->GetWidth() > 4096 || Decoder->GetHeight() > 4096 || !Decoder->GetRaw(ERGBFormat::BGRA, 8, Raw))
		{
			return false;
		}
		Size = FIntPoint(int32(Decoder->GetWidth()), int32(Decoder->GetHeight()));
		return true;
	}

	/**
	 * A picture of the source set resampled to Size, its own box there (SrcBox) landing on Box (on any thread; the ImageWrapper
	 * module loaded first).
	 */
	bool ReadResampled(const FString& Path, const FIntRect& SrcBox, FIntPoint Size, const FIntRect& Box, TArray<uint8>& Out)
	{
		TArray64<uint8> Raw;
		FIntPoint SrcSize;
		return Size.X > 0 && Size.Y > 0 && ReadPng(Path, Raw, SrcSize) && PersonalUIResample::Lanczos(Raw.GetData(), SrcSize.X, SrcSize.Y, SrcBox, Size.X, Size.Y, Box, Out);
	}

	/** The one picture of kind image that is a flat line, drawn from the matching made step rather than resampled. */
	const FName HeadingLine(TEXT("heading_line"));

	/** A texture from BGRA pixels, set up as every texture of the theme: drawn 1:1 on whole pixels, nearest filtering, one mip. */
	UTexture2D* MakeTexture(int32 W, int32 H, const uint8* Bgra, int64 Bytes)
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
		if (!Texture)
		{
			return nullptr;
		}
		void* Data = Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
		FMemory::Memcpy(Data, Bgra, Bytes);
		Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
		Texture->SRGB = true;
		// Drawn 1:1 on whole pixels; the stretched middles are constant along the stretch.
		Texture->Filter = TF_Nearest;
		Texture->LODGroup = TEXTUREGROUP_UI;
		Texture->NeverStream = true;
		Texture->UpdateResource();
		return Texture;
	}

	/** Frame cost (2026-12-03): whether a piece is baked, from the baked names made into names once (EnsurePiece asks on every paint). */
	bool IsBaked(FName Piece)
	{
		static const TSet<FName> Names = []
		{
			TSet<FName> Out;
			for (const TCHAR* Name : Baked)
			{
				Out.Add(FName(Name));
			}
			return Out;
		}();
		return Names.Contains(Piece);
	}

	/** The fallback when a file is missing: a plain color, a gold border for the frames, nothing for the shadow and tiles. */
	void Fallback(FName Piece, int32 PadPx, int32 Step, FSlateBrush& Brush)
	{
		const FString Name = Piece.ToString();
		Brush = FSlateColorBrush(FLinearColor::White);
		auto Color = [&Brush](uint8 R, uint8 G, uint8 B) { Brush.TintColor = FSlateColor(FLinearColor(FColor(R, G, B))); };
		if (Name.StartsWith(TEXT("frame_")))
		{
			const int32 Frame = PersonalUISizes::Px(Name == TEXT("frame_full") ? PersonalUISizes::ESize::FrameFull : PersonalUISizes::ESize::FrameThin, Step);
			// With no texture a border is measured in 1 pixel units: the margin is the thickness in pixels (pieces paint at 1:1).
			Brush.DrawAs = ESlateBrushDrawType::Border;
			Brush.Margin = FMargin(float(PadPx + Frame));
			Color(144, 120, 84);
		}
		else if (Name.StartsWith(TEXT("shadow")) || Name.StartsWith(TEXT("tile_")) || Name.StartsWith(TEXT("sym_")) || Name.StartsWith(TEXT("slot_selected"))
			|| Name.StartsWith(TEXT("slot_protected")) || Name.StartsWith(TEXT("mark_")) || Name.StartsWith(TEXT("slot_drop")) || Name.StartsWith(TEXT("scroll_thumb_ridges")) || Name.StartsWith(TEXT("hscroll_thumb_ridges")))
		{
			Brush.DrawAs = ESlateBrushDrawType::NoDrawType;
		}
		else if (Name == TEXT("titlebar"))
		{
			Color(11, 11, 12);
		}
		else if (Name.StartsWith(TEXT("button_red")))
		{
			Name.Contains(TEXT("pressed")) || Name.Contains(TEXT("disabled")) ? Color(80, 10, 10) : Name.Contains(TEXT("hover")) ? Color(170, 30, 30) : Color(138, 16, 16);
		}
		else if (Name.StartsWith(TEXT("button_grey")))
		{
			Name.Contains(TEXT("pressed")) || Name.Contains(TEXT("disabled")) ? Color(0, 0, 0) : Color(23, 23, 26);
		}
		else if (Name.StartsWith(TEXT("button_menu")))
		{
			Name.Contains(TEXT("pressed")) ? Color(30, 40, 120) : Color(40, 52, 160);
		}
		else
		{
			Color(23, 23, 26);
		}
	}

	FPersonalUIStyle::EKind KindOf(const FString& Kind)
	{
		return Kind == TEXT("nine-slice") ? FPersonalUIStyle::EKind::NineSlice : Kind == TEXT("tile") ? FPersonalUIStyle::EKind::Tile : FPersonalUIStyle::EKind::Image;
	}

	FMargin MarginOf(const TArray<TSharedPtr<FJsonValue>>* Values)
	{
		if (!Values || Values->Num() != 4)
		{
			return FMargin(0.f);
		}
		return FMargin(float((*Values)[0]->AsNumber()), float((*Values)[1]->AsNumber()), float((*Values)[2]->AsNumber()), float((*Values)[3]->AsNumber()));
	}
}

FPersonalUIStyle& FPersonalUIStyle::Get()
{
	// Never destroyed: the textures are let go before the engine exits (OnPreExit), not at static destruction.
	static FPersonalUIStyle* Instance = new FPersonalUIStyle();
	return *Instance;
}

FPersonalUIStyle::FPersonalUIStyle()
{
	Style = MakeShared<FSlateStyleSet>(TEXT("PersonalUIStyle"));
	FCoreDelegates::OnPreExit.AddLambda([this]
	{
		Textures.Reset();
		Retired.Reset();
		Resampled.Reset();
		RetiredResampled.Reset();
		Exact.Reset();
		RetiredExact.Reset();
		CompositeFont.Reset();
		Loaded = 0;
	});
}

void FPersonalUIStyle::SetDataDirForTests(const FString& Dir)
{
	PersonalUIStyleData::TestDir = Dir;
	Get().Reset();
}

FString FPersonalUIStyle::DataDir()
{
	if (!PersonalUIStyleData::TestDir.IsEmpty())
	{
		return PersonalUIStyleData::TestDir;
	}
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ACEClient"));
	return Plugin ? Plugin->GetBaseDir() / TEXT("Data/Personal/UI") : FPaths::ProjectPluginsDir() / TEXT("ACEClient/Data/Personal/UI");
}

TConstArrayView<const TCHAR*> FPersonalUIStyle::BakedPieces()
{
	return MakeArrayView(PersonalUIStyleData::Baked);
}

void FPersonalUIStyle::Reset()
{
	// Brushes stay (pieces may hold them this frame); they point at fallbacks until the next SyncStep.
	Pieces.Reset();
	bManifestRead = false;
	bManifestOk = false;
	Fallbacks.Reset();
	StepFallbacks.Reset();
	Loaded = 0;
	CompositeFont.Reset();
	bFontsTried = false;
	bFontOk = false;
	TextStyles.Reset();
	for (TPair<FName, FSlateBrush*>& Pair : Brushes)
	{
		*Pair.Value = FSlateColorBrush(FLinearColor::Transparent);
	}
	// Old textures are kept: a brush handed out earlier may still reference them until they are swapped.
	for (TPair<int32, TMap<FName, TStrongObjectPtr<UTexture2D>>>& Step : Textures)
	{
		for (TPair<FName, TStrongObjectPtr<UTexture2D>>& Texture : Step.Value)
		{
			Retired.Add(MoveTemp(Texture.Value));
		}
	}
	Textures.Reset();
	for (TPair<FName, TStrongObjectPtr<UTexture2D>>& Texture : Resampled)
	{
		Retired.Add(MoveTemp(Texture.Value));
	}
	Resampled.Reset();
	ResampleFailed.Reset();
	for (TPair<TPair<FName, FIntPoint>, TSharedPtr<FExact>>& Each : Exact)
	{
		RetiredExact.Add(MoveTemp(Each.Value));
	}
	Exact.Reset();
	for (TPair<int32, TMap<FName, TSharedPtr<FSlateBrush>>>& Step : StepBrushes)
	{
		for (TPair<FName, TSharedPtr<FSlateBrush>>& Brush : Step.Value)
		{
			RetiredBrushes.Add(Brush.Value);
		}
	}
	StepBrushes.Reset();
}

void FPersonalUIStyle::Error(const FString& Line)
{
	UE_LOG(LogTemp, Error, TEXT("PersonalUI: %s"), *Line);
	ErrorLines.Add(Line);
}

void FPersonalUIStyle::EnsureManifest()
{
	if (bManifestRead)
	{
		return;
	}
	bManifestRead = true;
	const FString Path = DataDir() / TEXT("Textures/manifest.json");
	FString Json;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Json, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		Error(FString::Printf(TEXT("cannot read the texture list %s; every piece uses a plain color"), *Path));
		return;
	}
	const TSharedPtr<FJsonObject>* PieceObjects = nullptr;
	if (!Root->TryGetObjectField(TEXT("pieces"), PieceObjects))
	{
		Error(FString::Printf(TEXT("the texture list %s has no pieces; every piece uses a plain color"), *Path));
		return;
	}
	bManifestOk = true;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*PieceObjects)->Values)
	{
		const TSharedPtr<FJsonObject> Object = Pair.Value->AsObject();
		if (!Object)
		{
			continue;
		}
		FPiece Piece;
		Piece.Name = FName(*Pair.Key);
		Piece.Kind = PersonalUIStyleData::KindOf(Object->GetStringField(TEXT("kind")));
		Piece.PadCss = float(Object->GetNumberField(TEXT("pad_css")));
		const TArray<TSharedPtr<FJsonValue>>* Margins = nullptr;
		Object->TryGetArrayField(TEXT("margins_css"), Margins);
		Piece.MarginsCss = PersonalUIStyleData::MarginOf(Margins);
		const TSharedPtr<FJsonObject>* Sizes = nullptr;
		if (Object->TryGetObjectField(TEXT("sizes"), Sizes))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Size : (*Sizes)->Values)
			{
				const TSharedPtr<FJsonObject> S = Size.Value->AsObject();
				if (!S)
				{
					continue;
				}
				FStepInfo Info;
				Info.Size = FIntPoint(int32(S->GetNumberField(TEXT("w"))), int32(S->GetNumberField(TEXT("h"))));
				const TArray<TSharedPtr<FJsonValue>>* Px = nullptr;
				S->TryGetArrayField(TEXT("margins_px"), Px);
				Info.MarginsPx = PersonalUIStyleData::MarginOf(Px);
				Piece.Steps.Add(FCString::Atoi(*Size.Key), Info);
			}
		}
		Pieces.Add(Piece.Name, MoveTemp(Piece));
	}
}

UTexture2D* FPersonalUIStyle::LoadTexture(const FString& Path)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
	{
		return nullptr;
	}
	IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const TSharedPtr<IImageWrapper> Decoder = Module.CreateImageWrapper(EImageFormat::PNG);
	TArray64<uint8> Raw;
	if (!Decoder || !Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) || Decoder->GetWidth() < 1 || Decoder->GetHeight() < 1
		|| Decoder->GetWidth() > 4096 || Decoder->GetHeight() > 4096 || !Decoder->GetRaw(ERGBFormat::BGRA, 8, Raw))
	{
		return nullptr;
	}
	const int32 W = int32(Decoder->GetWidth()), H = int32(Decoder->GetHeight());
	return PersonalUIStyleData::MakeTexture(W, H, Raw.GetData(), Raw.Num());
}

void FPersonalUIStyle::LoadOne(FName Name, int32 Step)
{
	LoadOneFrom(Name, Step, false, nullptr, FIntPoint::ZeroValue);
}

void FPersonalUIStyle::LoadOneFrom(FName Name, int32 Step, bool bPreread, const TArray64<uint8>* Raw, FIntPoint RawSize)
{
	TMap<FName, TStrongObjectPtr<UTexture2D>>& Loaded2 = Textures.FindOrAdd(Step);
	TSet<FName>& Missing = StepFallbacks.FindOrAdd(Step);
	if (Loaded2.Contains(Name) || Missing.Contains(Name))
	{
		return;
	}
	const FPiece* Piece = Pieces.Find(Name);
	const FString Path = DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Step, *Name.ToString());
	UTexture2D* Texture = nullptr;
	if (bManifestOk && Piece)
	{
		Texture = !bPreread ? LoadTexture(Path) : Raw ? PersonalUIStyleData::MakeTexture(RawSize.X, RawSize.Y, Raw->GetData(), Raw->Num()) : nullptr;
	}
	if (Texture && Piece->Steps.Contains(Step))
	{
		const FStepInfo& Info = Piece->Steps[Step];
		if (Info.Size != FIntPoint(Texture->GetSizeX(), Texture->GetSizeY()))
		{
			Error(FString::Printf(TEXT("%s is %dx%d, the texture list says %dx%d"), *Path, Texture->GetSizeX(), Texture->GetSizeY(), Info.Size.X, Info.Size.Y));
		}
		Loaded2.Add(Name, TStrongObjectPtr<UTexture2D>(Texture));
		return;
	}
	Missing.Add(Name);
	if (bManifestOk && Piece)
	{
		Error(FString::Printf(TEXT("cannot read %s; using a plain color"), *Path));
	}
	else if (bManifestOk && !Piece)
	{
		Error(FString::Printf(TEXT("the texture list has no piece '%s'; using a plain color"), *Name.ToString()));
	}
}

void FPersonalUIStyle::LoadStep(int32 Step)
{
	if (Textures.Contains(Step))
	{
		// Pieces asked for since this step was last loaded.
		for (const FName& Name : Extra)
		{
			LoadOne(Name, Step);
		}
		return;
	}
	Textures.Add(Step);
	StepFallbacks.Add(Step);
	TArray<FName> Names;
	for (const TCHAR* Name : PersonalUIStyleData::Baked)
	{
		Names.Add(Name);
	}
	for (const FName& Name : Extra)
	{
		Names.AddUnique(Name);
	}
	// A set's files are read and decoded on the task threads (a whole set at a change of step), the textures made here.
	struct FRead
	{
		FString Path;
		TArray64<uint8> Raw;
		FIntPoint Size = FIntPoint::ZeroValue;
		bool bOk = false;
	};
	TArray<FRead> Reads;
	Reads.SetNum(Names.Num());
	const FString Dir = DataDir();
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		Reads[I].Path = Dir / FString::Printf(TEXT("Textures/%d/%s.png"), Step, *Names[I].ToString());
	}
	FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	if (bManifestOk)
	{
		ParallelFor(Reads.Num(), [&Reads](int32 I)
		{
			Reads[I].bOk = PersonalUIStyleData::ReadPng(Reads[I].Path, Reads[I].Raw, Reads[I].Size);
		});
	}
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		LoadOneFrom(Names[I], Step, true, Reads[I].bOk ? &Reads[I].Raw : nullptr, Reads[I].Size);
	}
}

bool FPersonalUIStyle::IsResampledKind(const FPiece& Piece)
{
	return Piece.Kind == EKind::Image && Piece.Name != PersonalUIStyleData::HeadingLine;
}

int32 FPersonalUIStyle::SetAt(FName Piece, int32 Step)
{
	if (PersonalUISizes::IsTextureSet(Step))
	{
		return Step;
	}
	EnsureManifest();
	const FPiece* Found = Pieces.Find(Piece);
	if (Found && IsResampledKind(*Found))
	{
		return 0;
	}
	return PersonalUISizes::MatchingMadeStep(Step);
}

FIntRect FPersonalUIStyle::BoxAt(FIntPoint Size100, float PadCss, int32 Step)
{
	const int32 Pad100 = FMath::RoundToInt(PadCss);
	// As ActivePad.
	const int32 Pad = FMath::RoundToInt(PadCss * Step / 100.f);
	const FIntPoint Own(FMath::Max(1, Size100.X - 2 * Pad100), FMath::Max(1, Size100.Y - 2 * Pad100));
	const FIntPoint Size(FMath::Max(1, PersonalUISizes::RoundPx(double(Own.X) * Step / 100.0)), FMath::Max(1, PersonalUISizes::RoundPx(double(Own.Y) * Step / 100.0)));
	return FIntRect(FIntPoint(Pad, Pad), FIntPoint(Pad, Pad) + Size);
}

FIntPoint FPersonalUIStyle::ManifestSizeAt(FName Piece, int32 Step)
{
	EnsureManifest();
	const FPiece* Found = Pieces.Find(Piece);
	if (!Found)
	{
		return FIntPoint::ZeroValue;
	}
	if (const int32 Set = SetAt(Piece, Step))
	{
		const FStepInfo* Info = Found->Steps.Find(Set);
		return Info ? Info->Size : FIntPoint::ZeroValue;
	}
	const FStepInfo* Info100 = Found->Steps.Find(100);
	if (!Info100)
	{
		return FIntPoint::ZeroValue;
	}
	const FIntRect Box = BoxAt(Info100->Size, Found->PadCss, Step);
	return Box.Max + Box.Min;
}

UTexture2D* FPersonalUIStyle::ActiveTexture(FName Name)
{
	const int32 Set = SetAt(Name, Loaded);
	const TStrongObjectPtr<UTexture2D>* Texture = nullptr;
	if (Set == 0)
	{
		Texture = Resampled.Find(Name);
	}
	else if (const TMap<FName, TStrongObjectPtr<UTexture2D>>* SetTextures = Textures.Find(Set))
	{
		Texture = SetTextures->Find(Name);
	}
	return Texture && Texture->IsValid() ? Texture->Get() : nullptr;
}

int32 FPersonalUIStyle::ActivePad(const FPiece& Piece)
{
	const int32 Set = SetAt(Piece.Name, Loaded);
	return FMath::RoundToInt(Piece.PadCss * (Set ? Set : Loaded) / 100.f);
}

void FPersonalUIStyle::LoadActive(FName Name)
{
	if (const int32 Set = SetAt(Name, Loaded))
	{
		LoadOne(Name, Set);
		return;
	}
	Resample({Name});
}

void FPersonalUIStyle::Resample(const TArray<FName>& Names)
{
	const int32 Source = PersonalUISizes::ResampleSourceStep(Loaded);
	struct FJob
	{
		FName Name;
		FString Path;
		FIntPoint Size = FIntPoint::ZeroValue;
		FIntRect SrcBox;
		FIntRect Box;
		TArray<uint8> Pixels;
		bool bOk = false;
	};
	TArray<FJob> Jobs;
	for (const FName& Name : Names)
	{
		if (Resampled.Contains(Name) || ResampleFailed.Contains(Name))
		{
			continue;
		}
		FJob& Job = Jobs.AddDefaulted_GetRef();
		Job.Name = Name;
		Job.Path = DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Source, *Name.ToString());
		Job.Size = ManifestSizeAt(Name, Loaded);
		const FPiece* Piece = Pieces.Find(Name);
		if (const FStepInfo* Info100 = Piece ? Piece->Steps.Find(100) : nullptr)
		{
			Job.SrcBox = BoxAt(Info100->Size, Piece->PadCss, Source);
			Job.Box = BoxAt(Info100->Size, Piece->PadCss, Loaded);
		}
	}
	if (Jobs.IsEmpty())
	{
		return;
	}
	FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	const double Start = FPlatformTime::Seconds();
	// Read, decode and resample on the task threads; each job is its own picture.
	ParallelFor(Jobs.Num(), [&Jobs](int32 Index)
	{
		FJob& Job = Jobs[Index];
		Job.bOk = PersonalUIStyleData::ReadResampled(Job.Path, Job.SrcBox, Job.Size, Job.Box, Job.Pixels);
	});
	const double Resampled1 = FPlatformTime::Seconds();
	int32 Made = 0;
	for (FJob& Job : Jobs)
	{
		UTexture2D* Texture = Job.bOk ? PersonalUIStyleData::MakeTexture(Job.Size.X, Job.Size.Y, Job.Pixels.GetData(), Job.Pixels.Num()) : nullptr;
		if (Texture)
		{
			Resampled.Add(Job.Name, TStrongObjectPtr<UTexture2D>(Texture));
			++Made;
		}
		else
		{
			ResampleFailed.Add(Job.Name);
			Error(FString::Printf(TEXT("cannot read %s; using a plain color"), *Job.Path));
		}
	}
	const double End = FPlatformTime::Seconds();
	LastChange.Resampled += Made;
	LastChange.Source = Source;
	LastChange.ResampleMs += (Resampled1 - Start) * 1000.0;
	LastChange.UploadMs += (End - Resampled1) * 1000.0;
}

bool FPersonalUIStyle::DrawnPixels(FName Piece, int32 Step, TArray<uint8>& OutBgra, FIntPoint& OutSize)
{
	EnsureManifest();
	if (!Pieces.Contains(Piece))
	{
		return false;
	}
	FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
	if (const int32 Set = SetAt(Piece, Step))
	{
		TArray64<uint8> Raw;
		if (!PersonalUIStyleData::ReadPng(DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Set, *Piece.ToString()), Raw, OutSize))
		{
			return false;
		}
		OutBgra = TArray<uint8>(Raw.GetData(), int32(Raw.Num()));
		return true;
	}
	OutSize = ManifestSizeAt(Piece, Step);
	const FStepInfo* Info100 = Pieces[Piece].Steps.Find(100);
	if (!Info100)
	{
		return false;
	}
	const int32 Source = PersonalUISizes::ResampleSourceStep(Step);
	const float Pad = Pieces[Piece].PadCss;
	return PersonalUIStyleData::ReadResampled(DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Source, *Piece.ToString()), BoxAt(Info100->Size, Pad, Source), OutSize,
		BoxAt(Info100->Size, Pad, Step), OutBgra);
}

void FPersonalUIStyle::RetireResampled()
{
	for (TPair<FName, TStrongObjectPtr<UTexture2D>>& Texture : Resampled)
	{
		RetiredResampled.Add(MoveTemp(Texture.Value));
	}
	Resampled.Reset();
	ResampleFailed.Reset();
	for (TPair<TPair<FName, FIntPoint>, TSharedPtr<FExact>>& Each : Exact)
	{
		RetiredExact.Add(MoveTemp(Each.Value));
	}
	Exact.Reset();
	RetiredFrame = GFrameCounter;
}

TMap<int32, int64> FPersonalUIStyle::TextureBytes() const
{
	TMap<int32, int64> Out;
	auto Bytes = [](const TMap<FName, TStrongObjectPtr<UTexture2D>>& Set)
	{
		int64 Sum = 0;
		for (const TPair<FName, TStrongObjectPtr<UTexture2D>>& Texture : Set)
		{
			if (Texture.Value.IsValid())
			{
				Sum += int64(Texture.Value->GetSizeX()) * Texture.Value->GetSizeY() * 4;
			}
		}
		return Sum;
	};
	for (const TPair<int32, TMap<FName, TStrongObjectPtr<UTexture2D>>>& Set : Textures)
	{
		Out.Add(Set.Key, Bytes(Set.Value));
	}
	Out.Add(0, Bytes(Resampled));
	return Out;
}

void FPersonalUIStyle::Apply(FName Name)
{
	const int32 Step = Loaded;
	FSlateBrush& Brush = *BrushFor(Name);
	const FPiece* Piece = Pieces.Find(Name);
	UTexture2D* Texture = ActiveTexture(Name);
	if (!Piece || !Texture)
	{
		PersonalUIStyleData::Fallback(Name, Piece ? FMath::RoundToInt(Piece->PadCss * Step / 100.f) : 0, Step, Brush);
		return;
	}
	const FIntPoint Size(Texture->GetSizeX(), Texture->GetSizeY());
	Brush = FSlateBrush();
	Brush.SetResourceObject(Texture);
	// Pieces paint their brushes in physical pixels (scale 1), where Slate maps one texture pixel to one pixel.
	Brush.ImageSize = FVector2D(Size);
	Brush.TintColor = FSlateColor(FLinearColor::White);
	if (Piece->Kind == EKind::NineSlice)
	{
		// The margins of the set it is drawn from.
		const FStepInfo* Info = Piece->Steps.Find(SetAt(Name, Step));
		const FMargin Px = Info ? Info->MarginsPx : FMargin(0.f);
		Brush.DrawAs = ESlateBrushDrawType::Box;
		Brush.Margin = FMargin(Px.Left / Size.X, Px.Top / Size.Y, Px.Right / Size.X, Px.Bottom / Size.Y);
	}
	else
	{
		Brush.DrawAs = ESlateBrushDrawType::Image;
		Brush.Tiling = Piece->Kind == EKind::Tile ? ESlateBrushTileType::Both : ESlateBrushTileType::NoTile;
	}
}

void FPersonalUIStyle::EnsurePiece(FName Piece)
{
	if (Loaded == 0 || Extra.Contains(Piece) || PersonalUIStyleData::IsBaked(Piece))
	{
		return;
	}
	Extra.Add(Piece);
	EnsureManifest();
	LoadActive(Piece);
	if (!ActiveTexture(Piece))
	{
		Fallbacks.Add(Piece);
	}
	Apply(Piece);
}

TArray<FString> FPersonalUIStyle::SymbolNames(bool bSmall)
{
	EnsureManifest();
	TArray<FString> Names;
	for (const TPair<FName, FPiece>& Pair : Pieces)
	{
		FString Name = Pair.Key.ToString();
		if (!Name.StartsWith(TEXT("sym_")) || !Name.EndsWith(TEXT("_off")))
		{
			continue;
		}
		Name = Name.Mid(4, Name.Len() - 8);
		// 2026-11-28: the target bar's own gem symbols (sym_<name>_xs_*) belong to neither size.
		if (Name.EndsWith(TEXT("_xs")))
		{
			continue;
		}
		const bool bIsSmall = Name.EndsWith(TEXT("_sm"));
		if (bIsSmall == bSmall)
		{
			Names.Add(bIsSmall ? Name.LeftChop(3) : Name);
		}
	}
	Names.Sort();
	return Names;
}

FSlateBrush* FPersonalUIStyle::BrushFor(FName Piece)
{
	if (FSlateBrush** Found = Brushes.Find(Piece))
	{
		return *Found;
	}
	FSlateBrush* Brush = new FSlateBrush(FSlateColorBrush(FLinearColor::Transparent));
	Style->Set(Piece, Brush); // The style set owns it.
	Brushes.Add(Piece, Brush);
	return Brush;
}

void FPersonalUIStyle::SyncStep()
{
	if ((RetiredResampled.Num() || RetiredExact.Num()) && GFrameCounter > RetiredFrame + 3)
	{
		RetiredResampled.Reset();
		RetiredExact.Reset();
	}
	const int32 Step = PersonalUIScale::Step();
	if (Step == Loaded)
	{
		return;
	}
	const double Start = FPlatformTime::Seconds();
	EnsureManifest();
	// The baked set the nine-slices, tiles and flat lines are drawn from (the step's own at a made step).
	LoadStep(PersonalUISizes::IsTextureSet(Step) ? Step : PersonalUISizes::MatchingMadeStep(Step));
	RetireResampled();
	Loaded = Step;
	LastChange = FStepChange();
	LastChange.Step = Step;
	if (!PersonalUISizes::IsTextureSet(Step) && bManifestOk)
	{
		TArray<FName> Names;
		auto Add = [this, &Names](FName Name)
		{
			const FPiece* Piece = Pieces.Find(Name);
			if (Piece && IsResampledKind(*Piece))
			{
				Names.Add(Name);
			}
		};
		for (const TCHAR* Name : PersonalUIStyleData::Baked)
		{
			Add(Name);
		}
		for (const FName& Name : Extra)
		{
			Add(Name);
		}
		Resample(Names);
	}
	Fallbacks.Reset();
	auto Use = [this](FName Name)
	{
		if (!ActiveTexture(Name))
		{
			Fallbacks.Add(Name);
		}
		Apply(Name);
	};
	for (const TCHAR* Name : PersonalUIStyleData::Baked)
	{
		Use(Name);
	}
	for (const FName& Name : Extra)
	{
		Use(Name);
	}
	LastChange.TotalMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	FString Kept;
	for (const TPair<int32, int64>& Set : TextureBytes())
	{
		Kept += FString::Printf(TEXT("%s%s %.1f MB"), Kept.IsEmpty() ? TEXT("") : TEXT(", "), Set.Key ? *FString::FromInt(Set.Key) : TEXT("resampled"), Set.Value / 1048576.0);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUIStyle: textures at %d%%: %d resampled from %d in %.1f ms (read and resample %.1f ms, textures %.1f ms), change %.1f ms; kept: %s"),
		Step, LastChange.Resampled, LastChange.Source, LastChange.ResampleMs + LastChange.UploadMs, LastChange.ResampleMs, LastChange.UploadMs, LastChange.TotalMs, *Kept);
}

const FSlateBrush* FPersonalUIStyle::GetBrush(FName Piece)
{
	++PersonalUIStyleData::Lookups;
	SyncStep();
	EnsurePiece(Piece);
	return BrushFor(Piece);
}

bool FPersonalUIStyle::IsFallbackAt(FName Piece, int32 Step)
{
	SyncStep();
	if (Step == Loaded || !PersonalUISizes::IsTextureSet(Step))
	{
		return IsFallback(Piece);
	}
	EnsurePiece(Piece);
	// The whole step (as SyncStep would load it), so a later switch to it finds every piece.
	LoadStep(Step);
	LoadOne(Piece, Step);
	const TMap<FName, TStrongObjectPtr<UTexture2D>>* StepTextures = Textures.Find(Step);
	const TStrongObjectPtr<UTexture2D>* Texture = StepTextures ? StepTextures->Find(Piece) : nullptr;
	return !Pieces.Contains(Piece) || !Texture || !Texture->IsValid();
}

const FSlateBrush* FPersonalUIStyle::GetBrushAt(FName Piece, int32 Step)
{
	SyncStep();
	if (Step == Loaded || !PersonalUISizes::IsTextureSet(Step) || IsFallbackAt(Piece, Step))
	{
		return GetBrush(Piece);
	}
	TSharedPtr<FSlateBrush>& Brush = StepBrushes.FindOrAdd(Step).FindOrAdd(Piece);
	if (Brush)
	{
		return Brush.Get();
	}
	// As Apply makes the active step's brush, from that step's texture.
	const FPiece& Info = Pieces[Piece];
	UTexture2D* Texture = Textures[Step][Piece].Get();
	const FIntPoint Size(Texture->GetSizeX(), Texture->GetSizeY());
	Brush = MakeShared<FSlateBrush>();
	Brush->SetResourceObject(Texture);
	Brush->ImageSize = FVector2D(Size);
	Brush->TintColor = FSlateColor(FLinearColor::White);
	if (Info.Kind == EKind::NineSlice)
	{
		const FStepInfo* StepInfo = Info.Steps.Find(Step);
		const FMargin Px = StepInfo ? StepInfo->MarginsPx : FMargin(0.f);
		Brush->DrawAs = ESlateBrushDrawType::Box;
		Brush->Margin = FMargin(Px.Left / Size.X, Px.Top / Size.Y, Px.Right / Size.X, Px.Bottom / Size.Y);
	}
	else
	{
		Brush->DrawAs = ESlateBrushDrawType::Image;
		Brush->Tiling = Info.Kind == EKind::Tile ? ESlateBrushTileType::Both : ESlateBrushTileType::NoTile;
	}
	return Brush.Get();
}

int32 FPersonalUIStyle::PadPxAt(FName Piece, int32 Step)
{
	SyncStep();
	if (Step == Loaded || !PersonalUISizes::IsTextureSet(Step))
	{
		return PadPx(Piece);
	}
	const FPiece* Found = Pieces.Find(Piece);
	return Found ? FMath::RoundToInt(Found->PadCss * Step / 100.f) : 0;
}

FIntPoint FPersonalUIStyle::SizePxAt(FName Piece, int32 Step)
{
	SyncStep();
	if (Step == Loaded || !PersonalUISizes::IsTextureSet(Step))
	{
		return SizePx(Piece);
	}
	if (IsFallbackAt(Piece, Step))
	{
		return FIntPoint::ZeroValue;
	}
	UTexture2D* Texture = Textures[Step][Piece].Get();
	return FIntPoint(Texture->GetSizeX(), Texture->GetSizeY());
}

bool FPersonalUIStyle::IsFallback(FName Piece)
{
	++PersonalUIStyleData::Lookups;
	SyncStep();
	EnsurePiece(Piece);
	return Fallbacks.Contains(Piece) || !Brushes.Contains(Piece);
}

TArray<FName> FPersonalUIStyle::PieceNames()
{
	EnsureManifest();
	TArray<FName> Out;
	Pieces.GetKeys(Out);
	return Out;
}

const FPersonalUIStyle::FPiece* FPersonalUIStyle::FindPiece(FName Piece)
{
	EnsureManifest();
	return Pieces.Find(Piece);
}

int32 FPersonalUIStyle::PadPx(FName Piece)
{
	++PersonalUIStyleData::Lookups;
	SyncStep();
	const FPiece* Found = Pieces.Find(Piece);
	return Found ? ActivePad(*Found) : 0;
}

FIntPoint FPersonalUIStyle::SizePx(FName Piece)
{
	++PersonalUIStyleData::Lookups;
	SyncStep();
	EnsurePiece(Piece);
	const UTexture2D* Texture = ActiveTexture(Piece);
	return Texture ? FIntPoint(Texture->GetSizeX(), Texture->GetSizeY()) : FIntPoint::ZeroValue;
}

FPersonalUIStyle::FDrawn FPersonalUIStyle::DrawnTo(FName Piece, FIntPoint Layout)
{
	FDrawn Out = Drawn(Piece);
	const FIntPoint Off = Layout - (Out.Size - FIntPoint(2 * Out.Pad, 2 * Out.Pad));
	if (Out.bFallback || Off == FIntPoint::ZeroValue || FMath::Abs(Off.X) > 1 || FMath::Abs(Off.Y) > 1 || Layout.X <= 0 || Layout.Y <= 0 || SetAt(Piece, Loaded) != 0)
	{
		return Out;
	}
	TSharedPtr<FExact>* Found = Exact.Find({Piece, Layout});
	if (!Found)
	{
		Found = &Exact.Add({Piece, Layout});
		const FPiece* Info = Pieces.Find(Piece);
		const FStepInfo* Info100 = Info ? Info->Steps.Find(100) : nullptr;
		const int32 Source = PersonalUISizes::ResampleSourceStep(Loaded);
		const FIntPoint Pad(Out.Pad, Out.Pad), Size = Layout + Pad + Pad;
		TArray<uint8> Pixels;
		UTexture2D* Texture = Info100 && PersonalUIStyleData::ReadResampled(DataDir() / FString::Printf(TEXT("Textures/%d/%s.png"), Source, *Piece.ToString()),
			BoxAt(Info100->Size, Info->PadCss, Source), Size, FIntRect(Pad, Pad + Layout), Pixels) ? PersonalUIStyleData::MakeTexture(Size.X, Size.Y, Pixels.GetData(), Pixels.Num()) : nullptr;
		if (Texture)
		{
			*Found = MakeShared<FExact>();
			(*Found)->Texture.Reset(Texture);
			(*Found)->Brush = *Out.Brush;
			(*Found)->Brush.SetResourceObject(Texture);
			(*Found)->Brush.ImageSize = FVector2D(Size);
		}
	}
	if (*Found)
	{
		Out.Brush = &(*Found)->Brush;
		Out.Size = Layout + FIntPoint(2 * Out.Pad, 2 * Out.Pad);
	}
	return Out;
}

TArray<int32> FPersonalUIStyle::WholeRows(const TArray<uint8>& Bgra, FIntPoint Size, const FMargin& MarginsPx, int32 PadPx, int32 DestH)
{
	const int32 Top = FMath::RoundToInt(MarginsPx.Top), Bottom = Size.Y - FMath::RoundToInt(MarginsPx.Bottom), Right = FMath::RoundToInt(MarginsPx.Right);
	if (Bgra.Num() < Size.X * Size.Y * 4 || Top < 1 || Bottom <= Top || Bottom >= Size.Y)
	{
		return {};
	}
	// The sign's rows: where the right margin (without the frame's quarter of it) differs from the plain ground at the art's middle column.
	const int32 From = Size.X - Right, To = Size.X - PadPx - (Right - PadPx) / 4;
	int32 First = INDEX_NONE, Last = INDEX_NONE;
	for (int32 Y = Top; Y < Bottom; ++Y)
	{
		const uint8* Ground = &Bgra[(Y * Size.X + Size.X / 2) * 4];
		for (int32 X = From; X < To; ++X)
		{
			const uint8* P = &Bgra[(Y * Size.X + X) * 4];
			if (FMath::Max3(FMath::Abs(P[0] - Ground[0]), FMath::Abs(P[1] - Ground[1]), FMath::Abs(P[2] - Ground[2])) > 8)
			{
				First = First == INDEX_NONE ? Y : First;
				Last = Y;
				break;
			}
		}
	}
	if (First == INDEX_NONE)
	{
		return {};
	}
	// Half above the sign, the rest under it; what one side has no plain rows for goes to the other.
	const int32 Extra = DestH - Size.Y, RoomAbove = First - Top, RoomBelow = Bottom - 1 - Last;
	int32 Above = FMath::Max(Extra / 2, -RoomAbove);
	int32 Below = Extra - Above;
	if (Below < -RoomBelow)
	{
		Below = -RoomBelow;
		Above = Extra - Below;
	}
	if (Above < -RoomAbove)
	{
		return {};
	}
	TArray<int32> Rows;
	for (int32 Y = 0; Y < First + FMath::Min(0, Above); ++Y)
	{
		Rows.Add(Y);
	}
	for (int32 I = 0; I < Above; ++I)
	{
		Rows.Add(First - 1);
	}
	for (int32 Y = First; Y <= Last; ++Y)
	{
		Rows.Add(Y);
	}
	for (int32 I = 0; I < Below; ++I)
	{
		Rows.Add(Last + 1);
	}
	for (int32 Y = Last + 1 - FMath::Min(0, Below); Y < Size.Y; ++Y)
	{
		Rows.Add(Y);
	}
	return Rows;
}

FPersonalUIStyle::FDrawn FPersonalUIStyle::DrawnWhole(FName Piece, int32 BoxH)
{
	FDrawn Out = Drawn(Piece);
	const int32 DestH = BoxH + 2 * Out.Pad;
	const int32 Set = SetAt(Piece, Loaded);
	const FPiece* Info = Pieces.Find(Piece);
	const FStepInfo* StepInfo = Info ? Info->Steps.Find(Set) : nullptr;
	if (Out.bFallback || BoxH <= 0 || DestH == Out.Size.Y || !StepInfo || Info->Kind != EKind::NineSlice)
	{
		return Out;
	}
	// DrawnTo's keys have a width.
	TSharedPtr<FExact>* Found = Exact.Find({Piece, FIntPoint(0, BoxH)});
	if (!Found)
	{
		Found = &Exact.Add({Piece, FIntPoint(0, BoxH)});
		TArray<uint8> Art, Pixels;
		FIntPoint Size = FIntPoint::ZeroValue;
		const FMargin Px = StepInfo->MarginsPx;
		const TArray<int32> Rows = DrawnPixels(Piece, Loaded, Art, Size) ? WholeRows(Art, Size, Px, Out.Pad, DestH) : TArray<int32>();
		for (const int32 Y : Rows)
		{
			Pixels.Append(Art.GetData() + Y * Size.X * 4, Size.X * 4);
		}
		if (UTexture2D* Texture = Rows.Num() == DestH ? PersonalUIStyleData::MakeTexture(Size.X, DestH, Pixels.GetData(), Pixels.Num()) : nullptr)
		{
			*Found = MakeShared<FExact>();
			(*Found)->Texture.Reset(Texture);
			(*Found)->Brush = *Out.Brush;
			(*Found)->Brush.SetResourceObject(Texture);
			(*Found)->Brush.ImageSize = FVector2D(Size.X, DestH);
			(*Found)->Brush.Margin = FMargin(Px.Left / Size.X, Px.Top / DestH, Px.Right / Size.X, Px.Bottom / DestH);
		}
	}
	if (*Found)
	{
		Out.Brush = &(*Found)->Brush;
		Out.Size.Y = DestH;
	}
	return Out;
}

FPersonalUIStyle::FDrawn FPersonalUIStyle::Drawn(FName Piece)
{
	++PersonalUIStyleData::Lookups;
	SyncStep();
	EnsurePiece(Piece);
	FDrawn Out;
	Out.Brush = BrushFor(Piece);
	const UTexture2D* Texture = ActiveTexture(Piece);
	Out.Size = Texture ? FIntPoint(Texture->GetSizeX(), Texture->GetSizeY()) : FIntPoint::ZeroValue;
	const FPiece* Found = Pieces.Find(Piece);
	Out.Pad = Found ? ActivePad(*Found) : 0;
	// As IsFallback: BrushFor has just made sure the piece has a brush.
	Out.bFallback = Fallbacks.Contains(Piece);
	return Out;
}

int32 FPersonalUIStyle::LookupsForTests()
{
	return PersonalUIStyleData::Lookups;
}

void FPersonalUIStyle::EnsureFonts()
{
	if (bFontsTried)
	{
		return;
	}
	bFontsTried = true;
	const FString Regular = FPaths::ConvertRelativePathToFull(DataDir() / TEXT("Font/Quattrocento-Regular.ttf"));
	const FString Bold = FPaths::ConvertRelativePathToFull(DataDir() / TEXT("Font/Quattrocento-Bold.ttf"));
	bool bOk = true;
	for (const FString& Path : {Regular, Bold})
	{
		if (IFileManager::Get().FileSize(*Path) <= 0)
		{
			Error(FString::Printf(TEXT("cannot read the font %s; using the engine's font"), *Path));
			bOk = false;
		}
	}
	bFontOk = bOk;
	if (bOk)
	{
		TSharedRef<FStandaloneCompositeFont> Font = MakeShared<FStandaloneCompositeFont>();
		Font->DefaultTypeface.AppendFont(TEXT("Regular"), Regular, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
		Font->DefaultTypeface.AppendFont(TEXT("Bold"), Bold, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
		CompositeFont = Font;
	}
	TextStyles.Reset();
	for (const PersonalUISizes::FTextRow& Row : PersonalUISizes::Texts())
	{
		FTextBlockStyle Text;
		Text.SetFont(Font(Row.Text));
		Text.SetColorAndOpacity(FSlateColor(FLinearColor(Row.Color)));
		if (Row.bShadow)
		{
			Text.SetShadowOffset(FVector2D(0.f, 1.f));
			Text.SetShadowColorAndOpacity(FLinearColor::Black);
		}
		TextStyles.Add(int32(Row.Text), Text);
		Style->Set(FName(Row.Text == PersonalUISizes::EText::Title ? TEXT("Title") : Row.Text == PersonalUISizes::EText::Body ? TEXT("Body")
			: Row.Text == PersonalUISizes::EText::Button ? TEXT("Button") : Row.Text == PersonalUISizes::EText::Caption ? TEXT("Caption") : TEXT("Name")), Text);
	}
}

FSlateFontInfo FPersonalUIStyle::Font(PersonalUISizes::EText Text)
{
	EnsureFonts();
	const PersonalUISizes::FTextRow& Row = PersonalUISizes::Text(Text);
	FSlateFontInfo Info = bFontOk && CompositeFont
		? FSlateFontInfo(CompositeFont, PersonalUISizes::FontSize(Text), Row.bBold ? TEXT("Bold") : TEXT("Regular"))
		: FCoreStyle::GetDefaultFontStyle(Row.bBold ? TEXT("Bold") : TEXT("Regular"), PersonalUISizes::FontSize(Text));
	Info.LetterSpacing = Row.LetterSpacing;
	return Info;
}

const FTextBlockStyle& FPersonalUIStyle::TextStyle(PersonalUISizes::EText Text)
{
	EnsureFonts();
	return TextStyles.FindChecked(int32(Text));
}

const ISlateStyle& FPersonalUIStyle::StyleSet()
{
	EnsureFonts();
	return *Style;
}

bool FPersonalUIStyle::IsFontLoaded()
{
	EnsureFonts();
	return bFontOk;
}

int32 FPersonalUIStyle::NaturalHeightPx(PersonalUISizes::EText Text, int32 Step)
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return 0;
	}
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	return Measure->GetMaxCharacterHeight(Font(Text), Step / 100.f);
}

float FPersonalUIStyle::LineHeightPercentage(PersonalUISizes::EText Text, int32 Step)
{
	const int32 Natural = NaturalHeightPx(Text, Step);
	return Natural > 0 ? float(PersonalUISizes::LineHeightPx(Text, Step)) / Natural : 1.f;
}

int32 FPersonalUIStyle::HalfLeadingPx(PersonalUISizes::EText Text, int32 Step)
{
	const int32 Natural = NaturalHeightPx(Text, Step);
	return Natural > 0 ? FMath::FloorToInt((PersonalUISizes::LineHeightPx(Text, Step) - Natural) / 2.f) : 0;
}

FString FPersonalUIStyle::WrapLikePalette(const FString& Markup, PersonalUISizes::EText Text, int32 WidthPx, int32 Step)
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return Markup;
	}
	const FSlateFontInfo Info = Font(Text);
	auto Plain = [](const FString& S)
	{
		FString Out;
		bool bTag = false;
		for (const TCHAR C : S)
		{
			if (C == TEXT('<'))
			{
				bTag = true;
			}
			else if (C == TEXT('>'))
			{
				bTag = false;
			}
			else if (!bTag)
			{
				Out.AppendChar(C);
			}
		}
		return Out;
	};
	auto Width = [&](const FString& Line)
	{
		// As CSS lays the line out (shaped, fractional advances), so a line breaks where the palette breaks it at every step: the
		// font measure's whole-pixel advances came out narrower at 140% and kept ConfirmLogOff on one line at 16 css px (2026-11-27).
		const FString P = Plain(Line);
		return PersonalUIText::CssWidth(P, Info, Step);
	};
	TArray<FString> Words;
	Markup.ParseIntoArray(Words, TEXT(" "), true);
	FString Result, Line;
	for (const FString& Word : Words)
	{
		const FString Candidate = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
		if (!Line.IsEmpty() && Width(Candidate) > WidthPx)
		{
			Result += Line + TEXT("\n");
			Line = Word;
		}
		else
		{
			Line = Candidate;
		}
	}
	return Result + Line;
}
