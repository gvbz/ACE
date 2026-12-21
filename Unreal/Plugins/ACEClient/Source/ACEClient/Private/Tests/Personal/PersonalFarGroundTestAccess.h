#pragma once

#include "CoreMinimal.h"
#include "ACEDatSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Personal/PersonalFarGroundComponent.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalFarTerrainMesh.h"
#include "Personal/PersonalFarTerrainSubsystem.h"

/** The far terrain's ground as its subsystem draws it, without a client: the tests say where the player is and when a frame passes. */
struct FPersonalFarGroundTestAccess
{
	using FGround = UPersonalFarTerrainSubsystem;
	static constexpr float WorldScale = 100.f;
	static constexpr int32 HoleRadius = 7;

	UWorld* World = nullptr;
	UGameInstance* Game = nullptr;
	FGround* Ground = nullptr;
	UACEDatSubsystem* Dat = nullptr;

	explicit FPersonalFarGroundTestAccess(const PersonalFarTerrainBake::FBakePtr& Bake)
	{
		const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
		World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
		Game = NewObject<UGameInstance>(GEngine);
		World->SetGameInstance(Game);
		Context.OwningGameInstance = Game;
		Context.SetCurrentWorld(World);
		Game->OnWorldChanged(nullptr, World);
		Game->Init();
		World->Tick(LEVELTICK_TimeOnly, .01f);
		Dat = Game->GetSubsystem<UACEDatSubsystem>();
		Ground = World->GetSubsystem<FGround>();
		Ground->Bake = Bake;
		if (!Ground->EnsureMesh(*Dat) || !Ground->EnsureDetailTexture()) Ground = nullptr;
	}
	~FPersonalFarGroundTestAccess()
	{
		Game->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}

	void Follow(FIntPoint Center, int32 Rings, const TSet<FIntPoint>& Holes = {}, int32 Radius = 96, int32 Fog = 14)
	{
		Ground->Follow(Center, Radius, Rings, HoleRadius, TSet<FIntPoint>(Holes), WorldScale, Fog);
		Ground->SetShown(true);
	}
	void Step() { Ground->Step(); }
	bool IsMaking() const { return Ground->IsMaking(); }
	/** Frames until all is there. */
	int32 Finish()
	{
		int32 Steps = 0;
		for (const double Start = FPlatformTime::Seconds(); IsMaking() && FPlatformTime::Seconds() - Start < 60.; ++Steps)
		{
			Step();
			if (IsMaking()) FPlatformProcess::Sleep(.0005f);
		}
		return Steps;
	}
	void SetDetail(TOptional<FIntPoint> Center) { Ground->DetailCenter = Center; }
	void SetShown(bool bShown) { Ground->SetShown(bShown); }
	FIntPoint Center() const { return Ground->Built.Center; }
	const FIntRect& Native() const { return Ground->Built.Native; }
	int32 Radius() const { return Ground->Built.Radius; }
	int32 Shells() const { return Ground->ShellsMade; }
	int32 PiecesMade() const { return Ground->PiecesMade; }
	const TMap<FIntPoint, TObjectPtr<UPersonalFarGroundComponent>>& Pieces() const { return Ground->Pieces; }
	UPersonalFarGroundComponent* Shell() const { return Ground->ShellMesh; }
	UMaterialInstanceDynamic* Material(int32 I) const { return I == 0 ? Ground->ShellMaterial : Ground->DetailMaterial; }

	/** The material a landblock of the exact ground is drawn with, from the runs its piece draws; none when it is not drawn. */
	TOptional<int32> Drawn(FIntPoint Block) const
	{
		using namespace PersonalFarTerrainMesh;
		const FIntPoint Piece = PieceOf(Block), In = Block - Piece * PieceBlocks;
		const auto* Found = Ground->Pieces.Find(Piece);
		if (!Found || !Ground->bShown) return {};
		const int32 First = (In.X * PieceBlocks + In.Y) * PieceBlockIndices;
		for (const FPersonalFarGroundRun& Run : (*Found)->GetRuns())
		{
			if (First >= Run.FirstIndex && First + PieceBlockIndices <= Run.FirstIndex + Run.Indices) return Run.Material;
		}
		return {};
	}
	/** A mesh in one piece, through the same component. */
	void Draw(const FPersonalFarTerrainMesh& Whole, int32 Radius)
	{
		Ground->ApplyMesh(MakeShared<FPersonalFarTerrainMesh, ESPMode::ThreadSafe>(Whole), Radius, {}, WorldScale, {});
		Ground->SetShown(true);
	}
	/** Landblocks drawn, by material. */
	FIntPoint CountDrawn() const
	{
		FIntPoint Out(0, 0);
		for (const auto& Pair : Ground->Pieces)
			for (const FPersonalFarGroundRun& Run : Pair.Value->GetRuns()) (Run.Material == 0 ? Out.X : Out.Y) += Run.Indices / PersonalFarTerrainMesh::PieceBlockIndices;
		return Out;
	}
};
