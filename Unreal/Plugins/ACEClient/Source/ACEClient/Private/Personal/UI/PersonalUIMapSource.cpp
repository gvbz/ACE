#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUIMapPerf.h"
#include "Personal/PersonalFarTerrainSubsystem.h"
#include "ACEDatSubsystem.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Misc/CoreDelegates.h"

namespace
{
	template <class F>
	void ForEachGameWorld(F&& Fn)
	{
		if (!GEngine)
		{
			return;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (World && World->IsGameWorld())
			{
				Fn(Context, *World);
			}
		}
	}
}

FPersonalUIMapSource::FEnvironment FPersonalUIMapSource::DefaultEnvironment()
{
	FEnvironment E;
	E.DatDirectory = []
	{
		FString Directory;
		ForEachGameWorld([&Directory](const FWorldContext& Context, UWorld&)
		{
			const UACEDatSubsystem* Dat = Context.OwningGameInstance ? Context.OwningGameInstance->GetSubsystem<UACEDatSubsystem>() : nullptr;
			if (Directory.IsEmpty() && Dat && Dat->IsCellReady())
			{
				Directory = Dat->GetDatDirectory();
			}
		});
		return Directory;
	};
	E.Dat = []
	{
		UACEDatSubsystem* Found = nullptr;
		ForEachGameWorld([&Found](const FWorldContext& Context, UWorld&)
		{
			if (!Found && Context.OwningGameInstance)
			{
				Found = Context.OwningGameInstance->GetSubsystem<UACEDatSubsystem>();
			}
		});
		return Found;
	};
	E.FarTerrainTexture = []
	{
		UTexture2D* Texture = nullptr;
		ForEachGameWorld([&Texture](const FWorldContext&, UWorld& World)
		{
			const UPersonalFarTerrainSubsystem* FarTerrain = World.GetSubsystem<UPersonalFarTerrainSubsystem>();
			if (!Texture && FarTerrain)
			{
				Texture = FarTerrain->GetColorTexture();
			}
		});
		return Texture;
	};
	E.LoadBake = [](const FString& Directory) { return PersonalFarTerrainBake::LoadOrBuildAsync(Directory); };
	E.Now = [] { return FPlatformTime::Seconds(); };
	return E;
}

FPersonalUIMapSource& FPersonalUIMapSource::Get()
{
	// Never deleted: it holds textures, which must go before the engine's objects do (Shutdown at exit), not at static teardown.
	static FPersonalUIMapSource* Source = nullptr;
	if (!Source)
	{
		Source = new FPersonalUIMapSource();
		FCoreDelegates::OnPreExit.AddLambda([] { Source->Shutdown(); });
	}
	return *Source;
}

FPersonalUIMapSource::FPersonalUIMapSource(FEnvironment InEnvironment)
	: Environment(MoveTemp(InEnvironment))
{
}

FPersonalUIMapSource::~FPersonalUIMapSource()
{
	Shutdown();
}

void FPersonalUIMapSource::Shutdown()
{
	if (Ticker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
		Ticker.Reset();
	}
	// A load still running finishes on its worker and its result is dropped.
	PendingFar = TFuture<PersonalFarTerrainBake::FBakePtr>();
	bFarWanted = false;
	SetFar(nullptr, false);
	Requests.Reset();
	if (Builder.IsValid())
	{
		Builder.Reset();
		++TilesVersionValue;
	}
	TileSignature.Reset();
	BuilderDirectory.Reset();
	DungeonValue.SetLandblock(0);
}

void FPersonalUIMapSource::StartTicker()
{
	if (!Ticker.IsValid())
	{
		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float)
		{
			// The ticker ends with the work and starts again with the next Ask.
			const bool bMore = Tick();
			if (!bMore)
			{
				Ticker.Reset();
			}
			return bMore;
		}));
	}
}

void FPersonalUIMapSource::EnsureFar()
{
	if (!bFarWanted)
	{
		bFarWanted = true;
		// The hold time counts from here, as from a view's Ask.
		LastAsk = Environment.Now ? Environment.Now() : FPlatformTime::Seconds();
		StartTicker();
		TickFar();
	}
}

void FPersonalUIMapSource::SetFar(UTexture2D* Texture, bool bOwn)
{
	if (Far.Get() == Texture && bFarOwn == bOwn)
	{
		return;
	}
	Far.Reset(Texture);
	bFarOwn = Texture && bOwn;
	FarBrushValue = FSlateBrush();
	if (Texture)
	{
		FarBrushValue.SetResourceObject(Texture);
		FarBrushValue.ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
		FarBrushValue.DrawAs = ESlateBrushDrawType::Image;
	}
	++FarVersionValue;
}

void FPersonalUIMapSource::TickFar()
{
	if (!bFarWanted)
	{
		return;
	}
	// The far terrain's texture, whenever it is there: the map's own copy goes.
	if (UTexture2D* Shared = Environment.FarTerrainTexture ? Environment.FarTerrainTexture() : nullptr)
	{
		if (Far.Get() != Shared)
		{
			UE_LOG(LogTemp, Log, TEXT("PersonalUIMap: the far view draws the far terrain's texture%s"), bFarOwn ? TEXT(" (own copy let go)") : TEXT(""));
			SetFar(Shared, false);
		}
		if (PendingFar.IsValid() && PendingFar.IsReady())
		{
			PendingFar = TFuture<PersonalFarTerrainBake::FBakePtr>();
		}
		return;
	}
	if (Far.IsValid() || bFarFailed)
	{
		return;
	}
	if (!PendingFar.IsValid())
	{
		const FString Directory = Environment.DatDirectory ? Environment.DatDirectory() : FString();
		if (!Directory.IsEmpty() && Environment.LoadBake)
		{
			PendingFar = Environment.LoadBake(Directory);
		}
		return;
	}
	if (!PendingFar.IsReady())
	{
		return;
	}
	const PersonalFarTerrainBake::FBakePtr Bake = PendingFar.Get();
	PendingFar = TFuture<PersonalFarTerrainBake::FBakePtr>();
	constexpr int32 Size = FPersonalFarTerrainBake::ColorTextureSize;
	UTexture2D* Texture = nullptr;
	if (Bake.IsValid() && Bake->ColorPixels.Num() == Size * Size)
	{
		// The same texture the far terrain makes from these pixels (UPersonalFarTerrainSubsystem::EnsureMesh).
		const double Start = FPlatformTime::Seconds();
		Texture = FACEDatTextureResolver::CreateTransientRgbaWithMips(Size, Size, Bake->ColorPixels, false,
			TA_Clamp, TA_Clamp, false, false, 0, TF_Trilinear, false);
		UE_LOG(LogTemp, Log, TEXT("PersonalUIMap: the far view holds its own texture (made in %.1f ms)"), (FPlatformTime::Seconds() - Start) * 1000.0);
	}
	if (!Texture)
	{
		// As the far terrain: a failed bake is not tried again. The map keeps its plain ground.
		UE_LOG(LogTemp, Warning, TEXT("PersonalUIMap: no far view (the world bake failed)"));
		bFarFailed = true;
		return;
	}
	SetFar(Texture, true);
}

void FPersonalUIMapSource::Ask(FName ViewName, const FPersonalUIMapView& View, EPersonalUIMapShape Shape)
{
	FRequest* Request = Requests.FindByPredicate([ViewName](const FRequest& R) { return R.Name == ViewName; });
	if (!Request)
	{
		Request = &Requests.AddDefaulted_GetRef();
		Request->Name = ViewName;
	}
	Request->Box = SnapToTiles(Shape == EPersonalUIMapShape::Disc ? PersonalUIMap::VisibleDiscBox(View) : PersonalUIMap::VisibleBox(View), View.PixelsPerUnit);
	Request->Scale = View.PixelsPerUnit;
	Request->bWide = !WantsTiles(View);
	Request->bAsked = true;
	bFarWanted = true;
	StartTicker();
}

const FPersonalUIMapSource::FRequest* FPersonalUIMapSource::FindRequest(FName ViewName) const
{
	return Requests.FindByPredicate([ViewName](const FRequest& R) { return R.Name == ViewName; });
}

bool FPersonalUIMapSource::IsLoading(FName ViewName) const
{
	const FRequest* Request = FindRequest(ViewName);
	return Request && !Request->bWide && !Request->bOverLimits && (Request->bLoading || !Request->bSent);
}

bool FPersonalUIMapSource::WantsTiles(const FPersonalUIMapView& View)
{
	if (View.PixelsPerUnit <= 0.0)
	{
		return false;
	}
	const double Meters = double(FMath::Max(View.Size.X, View.Size.Y)) / View.PixelsPerUnit / PersonalUIMap::UnitsPerMeter();
	// A view set to the limit itself (PixelsPerUnitFor) must still get its tiles.
	return Meters <= LiveTilesMaxMeters * (1.0 + 1e-9);
}

bool FPersonalUIMapSource::IsFarAlone(FName ViewName) const
{
	const FRequest* Request = FindRequest(ViewName);
	return Request && (Request->bWide || Request->bOverLimits);
}

double FPersonalUIMapSource::AskedScale(FName ViewName) const
{
	const FRequest* Request = FindRequest(ViewName);
	return Request && Request->bSent ? Request->SentScale : 0.0;
}

int64 FPersonalUIMapSource::TileBytes() const
{
	int64 Pixels = 0;
	if (Builder.IsValid())
	{
		for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : Builder->GetTiles())
		{
			for (int64 Side = Tile->Resolution; Side >= 1; Side /= 2)
			{
				Pixels += Side * Side;
			}
		}
	}
	return Pixels * int64(sizeof(FColor));
}

FBox2D FPersonalUIMapSource::SnapToTiles(const FBox2D& Box, double Scale)
{
	if (Scale < MinTileScale || !Box.bIsValid)
	{
		return Box;
	}
	// The builder's grid (ACEWaypointTiles.cpp:105): tiles of Span landblocks from the world's south-west corner.
	const FBox2D First = FACEWaypointTiles::Bounds(FIntVector(0, 0, FACEWaypointTiles::Detail(Scale).X));
	const double Side = First.GetSize().X;
	const double Margin = Side * TileMargin;
	// A hair inside the tiles' edges, so the builder's own rounding finds the same tiles and not a neighbor.
	const double Hair = Side * 1e-6;
	const auto Low = [&](double Value, double Origin) { return FMath::FloorToDouble((Value - Margin - Origin) / Side) * Side + Origin + Hair; };
	const auto High = [&](double Value, double Origin) { return (FMath::FloorToDouble((Value + Margin - Origin) / Side) + 1.0) * Side + Origin - Hair; };
	return FBox2D(FVector2D(Low(Box.Min.X, First.Min.X), Low(Box.Min.Y, First.Min.Y)), FVector2D(High(Box.Max.X, First.Min.X), High(Box.Max.Y, First.Min.Y)));
}

void FPersonalUIMapSource::TileNeed(const FBox2D& Box, double Scale, int32& OutTiles, int64& OutPixels)
{
	OutTiles = 0;
	OutPixels = 0;
	// The builder's own rules: no tiles under its lowest scale or outside the world; one detail step for the whole box.
	if (Scale < MinTileScale || !Box.bIsValid || !Box.Intersect(FACEWaypointTiles::Bounds(FIntVector(0, 0, 256))))
	{
		return;
	}
	const FIntPoint Detail = FACEWaypointTiles::Detail(Scale);
	const int32 Span = Detail.X;
	const FBox2D First = FACEWaypointTiles::Bounds(FIntVector(0, 0, Span));
	const double Side = First.GetSize().X;
	const auto Column = [Span, Side](double Value, double Low)
	{
		return FMath::Clamp(FMath::FloorToInt((Value - Low) / Side) * Span, 0, 256 - Span) / Span;
	};
	const int32 CountX = Column(Box.Max.X, First.Min.X) - Column(Box.Min.X, First.Min.X) + 1;
	const int32 CountY = Column(Box.Max.Y, First.Min.Y) - Column(Box.Min.Y, First.Min.Y) + 1;
	OutTiles = CountX * CountY;
	OutPixels = int64(OutTiles) * Detail.Y * Detail.Y;
}

void FPersonalUIMapSource::FitScales(TConstArrayView<FBox2D> Boxes, TArrayView<double> Scales)
{
	check(Boxes.Num() == Scales.Num());
	// Each halving takes a view at least one detail step down; 64 rounds are more than any view has.
	for (int32 Round = 0; Round < 64; ++Round)
	{
		int32 Tiles = 0, Largest = INDEX_NONE;
		int64 Pixels = 0, LargestPixels = 0;
		for (int32 I = 0; I < Boxes.Num(); ++I)
		{
			int32 NeedTiles = 0;
			int64 NeedPixels = 0;
			TileNeed(Boxes[I], Scales[I], NeedTiles, NeedPixels);
			Tiles += NeedTiles;
			Pixels += NeedPixels;
			if (NeedPixels > LargestPixels)
			{
				LargestPixels = NeedPixels;
				Largest = I;
			}
		}
		if ((Tiles <= MaxTiles && Pixels <= MaxTilePixels) || Largest == INDEX_NONE)
		{
			return;
		}
		Scales[Largest] *= 0.5;
	}
}

void FPersonalUIMapSource::LetTilesGo()
{
	if (Builder.IsValid())
	{
		UE_LOG(LogTemp, Log, TEXT("PersonalUIMap: %d tiles let go (no view asked for %.0f s)"), Builder->GetTiles().Num(), TileHoldSeconds);
		// The builder's worker ends with its last tile; its DAT readers and blend cache go with it.
		Builder.Reset();
		++TilesVersionValue;
	}
	TileSignature.Reset();
	BuilderDirectory.Reset();
}

void FPersonalUIMapSource::LetFarGo()
{
	if (Far.IsValid() || PendingFar.IsValid() || bFarWanted)
	{
		if (Far.IsValid())
		{
			UE_LOG(LogTemp, Log, TEXT("PersonalUIMap: the far view's texture let go (no view asked for %.0f s)"), TileHoldSeconds);
		}
		// A load still running finishes on its worker and its result is dropped. The next Ask starts again: the far terrain's
		// texture at once when it holds one, else the bake from the disk cache.
		PendingFar = TFuture<PersonalFarTerrainBake::FBakePtr>();
		bFarWanted = false;
		SetFar(nullptr, false);
	}
}

void FPersonalUIMapSource::TickTiles(double Now)
{
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::TickTiles);
	// A view that did not ask since the last tick is not shown any more.
	bool bChanged = Requests.RemoveAll([](const FRequest& R) { return !R.bAsked; }) > 0;
	if (Requests.IsEmpty())
	{
		if (Now - LastAsk >= TileHoldSeconds)
		{
			LetTilesGo();
			LetFarGo();
		}
		return;
	}
	LastAsk = Now;
	bool bLoading = false;
	int32 Wanting = 0;
	for (FRequest& Request : Requests)
	{
		Request.bAsked = false;
		if (Request.bWide)
		{
			// The far view alone: the builder is asked nothing for this view, and what it was asked before is forgotten.
			Request.bSent = false;
			Request.bLoading = false;
			Request.bOverLimits = false;
			continue;
		}
		++Wanting;
		bChanged |= !Request.bSent || !(Request.Box == Request.SentBox) || Request.Scale != Request.RawScale;
		bLoading |= Request.bLoading;
	}
	if (Wanting == 0)
	{
		return;
	}
	const FString Directory = Environment.DatDirectory ? Environment.DatDirectory() : FString();
	if (Directory.IsEmpty())
	{
		return;
	}
	bChanged |= Directory != BuilderDirectory;
	if (!bChanged && !bLoading)
	{
		// Nothing moved and no tile is on its way: the builder is not asked.
		return;
	}
	if (!Builder.IsValid())
	{
		Builder = MakeUnique<FACEWaypointTiles>();
	}
	BuilderDirectory = Directory;
	TArray<int32, TInlineAllocator<4>> Asking;
	TArray<FBox2D, TInlineAllocator<4>> Boxes;
	TArray<double, TInlineAllocator<4>> Scales;
	for (int32 I = 0; I < Requests.Num(); ++I)
	{
		if (!Requests[I].bWide)
		{
			Asking.Add(I);
			Boxes.Add(Requests[I].Box);
			Scales.Add(Requests[I].Scale);
		}
	}
	FitScales(Boxes, Scales);
	// The builder makes one tile at a time, and the call that takes a finished tile starts the next one. So the view asked first gets
	// the next tile; the first place moves on with every tile that arrives, and the views take turns.
	for (int32 I = 0; I < Asking.Num(); ++I)
	{
		const int32 Index = (I + Turn) % Asking.Num();
		FRequest& Request = Requests[Asking[Index]];
		// The fit halved this view under the builder's lowest scale: it would get no tiles and wait for nothing. It draws the far
		// view alone, and says so once.
		const bool bOverLimits = Scales[Index] < MinTileScale && Request.Scale >= MinTileScale;
		if (bOverLimits)
		{
			if (!Request.bOverLimits)
			{
				UE_LOG(LogTemp, Warning, TEXT("PersonalUIMap: the view '%s' is larger than the tile builder's limits (%.1f px per map unit); it draws the far view alone"),
					*Request.Name.ToString(), Request.Scale);
			}
			Request.bOverLimits = true;
			Request.bLoading = false;
			Request.SentBox = Request.Box;
			Request.RawScale = Request.Scale;
			Request.SentScale = 0.0;
			Request.bSent = true;
			continue;
		}
		Request.bOverLimits = false;
		{
			const PersonalUIMapPerf::FScope TimedBuilder(PersonalUIMapPerf::ETimer::BuilderUpdate);
			Builder->Update(Directory, Request.Box, Scales[Index]);
		}
		++BuilderCallsValue;
		PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::BuilderCalls);
		Request.bLoading = Builder->IsLoading();
		Request.SentBox = Request.Box;
		Request.RawScale = Request.Scale;
		Request.SentScale = Scales[Index];
		Request.bSent = true;
	}
	TArray<const void*> Signature;
	Signature.Reserve(Builder->GetTiles().Num());
	for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : Builder->GetTiles())
	{
		Signature.Add(Tile.Get());
	}
	bool bLoadingNow = false;
	for (const FRequest& Request : Requests)
	{
		bLoadingNow |= Request.bLoading;
	}
	if (Signature != TileSignature)
	{
		if (PersonalUIMapPerf::IsOn())
		{
			for (const void* Tile : Signature)
			{
				PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::TilesArrived, TileSignature.Contains(Tile) ? 0 : 1);
			}
		}
		TileSignature = MoveTemp(Signature);
		++TilesVersionValue;
		++Turn;
	}
	else if (!bLoading && bLoadingNow)
	{
		// The builder was free and the first view in line started a tile without one arriving: the next tile is the other view's.
		++Turn;
	}
}

void FPersonalUIMapSource::AskDungeon(uint32 CellId)
{
	DungeonValue.SetLandblock(CellId);
	if (DungeonValue.IsLoading())
	{
		StartTicker();
	}
}

bool FPersonalUIMapSource::Tick()
{
	const double Now = Environment.Now ? Environment.Now() : FPlatformTime::Seconds();
	TickFar();
	TickTiles(Now);
	if (DungeonValue.IsLoading())
	{
		DungeonValue.Tick(Environment.Dat ? Environment.Dat() : nullptr, Now);
	}
	const bool bFarOnItsWay = bFarWanted && !Far.IsValid() && !bFarFailed;
	// While the far view's texture or the tiles are held, the ticker goes on: it lets them go when the hold time is up.
	return bFarOnItsWay || Requests.Num() > 0 || Builder.IsValid() || Far.IsValid() || DungeonValue.IsLoading();
}
