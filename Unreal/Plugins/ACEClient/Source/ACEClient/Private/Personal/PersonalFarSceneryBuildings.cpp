// The buildings of UPersonalFarScenerySubsystem: drawn from the world pack's building index, each on its own.
#include "Personal/PersonalFarScenerySubsystem.h"
#include "Personal/PersonalFarBuildings.h"
#include "Personal/PersonalFarTerrainSubsystem.h"
#include "Personal/PersonalWorldPackSubsystem.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACETerrainPresenterComponent.h"
#include "ACETypes.h"
#include "Components/StaticMeshComponent.h"
#include "Dat/ACESetupMeshBuilder.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/App.h"
#include "TimerManager.h"

namespace
{
	using PersonalFarSceneryPlacement::EKind;
	using PersonalFarSceneryPlacement::TypeId;
	using PersonalFarSceneryPlacement::TypeKey;

	/** Side of a landblock in AC units. */
	constexpr float BlockSide = 192.f;
	/** Game thread time per frame for the models of the place ahead, while the loading screen or the portal tunnel is up. */
	constexpr double ArrivalBudget = .004;
}

void UPersonalFarScenerySubsystem::TakeBuildingIndex()
{
	const UWorld* World = GetWorld();
	const UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	const UPersonalWorldPackSubsystem* Packs = Game ? Game->GetSubsystem<UPersonalWorldPackSubsystem>() : nullptr;
	const PersonalWorldPack::FPackPtr Pack = Packs ? Packs->GetPack() : nullptr;
	if (!Pack || Pack == BuildingPack)
	{
		return;
	}
	BuildingPack = Pack;
	UseBuildingIndex(FPersonalFarBuildings::FromPack(*Pack));
}

void UPersonalFarScenerySubsystem::UseBuildingIndex(const FPersonalFarBuildings::FPtr& Index)
{
	// The landblocks that have their buildings already keep them, whichever source they came from.
	BuildingIndex = Index;
	bBuildingsDirty = true;
	ArrivalCenter = FIntPoint(MIN_int32, MIN_int32);
	UE_LOG(LogTemp, Log, TEXT("PersonalFarScenery: buildings from the world pack: %d in %d landblocks"),
		Index ? Index->Buildings.Num() : 0, Index ? Index->Blocks.Num() : 0);
}

void UPersonalFarScenerySubsystem::AddPlacedBuildings(FIntPoint Block, const TArray<PersonalFarSceneryPlacement::FItem>& Items, float WorldScale)
{
	if (BuildingIndex || Items.Num() == 0 || BuildingBlocks.Contains(Block))
	{
		return;
	}
	FBuildingBlock& Entry = BuildingBlocks.Add(Block);
	for (const PersonalFarSceneryPlacement::FItem& Item : Items)
	{
		const FQuat4f Rotation(Item.Orientation);
		FFarBuilding& Building = Entry.Buildings.AddDefaulted_GetRef();
		Building.Key = Item.SetupId != 0 ? TypeKey(Item.SetupId, EKind::Building) : 0u;
		Building.Transform = FTransform(FACEPosition::AceQuatToUnreal(Rotation.W, FVector(Rotation.X, Rotation.Y, Rotation.Z)),
			FACEPosition::AceVectorToUnreal(Item.OriginAc, WorldScale));
	}
	bBuildingsDirty = true;
}

void UPersonalFarScenerySubsystem::RemoveBuilding(FBuildingBlock& Entry, FFarBuilding& Building)
{
	if (UStaticMeshComponent* Component = Building.Component.Get())
	{
		--Entry.Components;
		Entry.Triangles -= Component->GetStaticMesh() ? Component->GetStaticMesh()->GetNumTriangles(0) : 0;
		Component->DestroyComponent();
	}
	Building.Component.Reset();
	Building.bSeen = false;
}

void UPersonalFarScenerySubsystem::StreamBuildings(UACEDatSubsystem& Dat, FIntPoint Center, float WorldScale, float FogEnd, int32 PlacedRing)
{
	const float BlockSize = BlockSide * WorldScale;
	// From the index as far as the ground is exact. Until there is one, as far as landblocks are placed.
	const int32 Ground = GroundRing(), Reach = BuildingIndex ? Ground : FMath::Min(PlacedRing, Ground);
	const int32 Ring = PersonalFarScenery::HideWithFog()
		? FMath::Min(PersonalFarScenery::FogRing(FogEnd, BlockSize, Dat.IsWorldDistanceFogEnabled(), PersonalFarBuildings::LastRing), Reach) : Reach;
	const float Factor = PersonalFarScenery::SizeFactor();
	if (Factor != BuildingFactor)
	{
		// Every building's draw distance is another one.
		BuildingFactor = Factor;
		for (auto& Pair : BuildingBlocks)
		{
			for (FFarBuilding& Building : Pair.Value.Buildings) RemoveBuilding(Pair.Value, Building);
		}
		bBuildingsDirty = true;
	}
	if (Center != BuildingCenter || Ring != BuildingRing || Ground != BuildingGround)
	{
		BuildingCenter = Center;
		BuildingGround = Ground;
		BuildingRing = Ring;
		bBuildingsDirty = true;
	}
	if (bBuildingsDirty)
	{
		PlanBuildings(Dat, WorldScale);
	}
}

int32 UPersonalFarScenerySubsystem::GroundRing() const
{
	const UPersonalFarTerrainSubsystem* Ground = GetWorld()->GetSubsystem<UPersonalFarTerrainSubsystem>();
	return Ground ? Ground->NativeRing() : 0;
}

float UPersonalFarScenerySubsystem::BuildingReach(uint32 Key, float BoundsHeight) const
{
	// The bounds are at least as tall as what is drawn, so nothing that can be seen is left out before its model is known.
	const FTypeInfo* Known = Types.Find(Key);
	return PersonalFarScenery::DrawDistance(Known ? Known->Height : BoundsHeight, 1.f, BuildingFactor);
}

void UPersonalFarScenerySubsystem::PlanBuildings(UACEDatSubsystem& Dat, float WorldScale)
{
	const float BlockSize = BlockSide * WorldScale;
	bBuildingsDirty = false;
	BuildingOrder.Reset();
	if (BuildingIndex)
	{
		for (const FPersonalFarBuildings::FBlock& From : BuildingIndex->Blocks)
		{
			const int32 Ring = PersonalFarScenery::Ring(From.Block, BuildingCenter);
			if (!PersonalFarBuildings::IsWanted(From.Block, BuildingCenter, BuildingRing) || BuildingBlocks.Contains(From.Block)
				|| !PersonalFarBuildings::InGround(From.Block, BuildingCenter, BuildingGround)
				|| !PersonalFarScenery::InReach(PersonalFarScenery::DrawDistance(From.Tallest * WorldScale, 1.f, BuildingFactor), Ring, BlockSize))
			{
				continue;
			}
			FBuildingBlock& Entry = BuildingBlocks.Add(From.Block);
			for (const PersonalWorldIndex::FBuilding& One : BuildingIndex->Of(From.Block))
			{
				const uint32 Id = BuildingIndex->Models[One.Model].Id;
				FFarBuilding& Building = Entry.Buildings.AddDefaulted_GetRef();
				Building.Key = Id != 0 ? TypeKey(Id, EKind::Building) : 0u;
				Building.BoundsHeight = BuildingIndex->BoundsHeight(One) * WorldScale;
				Building.Transform = PersonalFarBuildings::Place(One, WorldScale);
			}
		}
	}
	TSet<uint32> Used;
	for (auto It = BuildingBlocks.CreateIterator(); It; ++It)
	{
		FBuildingBlock& Entry = It.Value();
		const int32 Ring = PersonalFarScenery::Ring(It.Key(), BuildingCenter);
		bool bKeep = false, bMissing = false;
		// What exists is kept one ring further than it is made, so it does not come and go at the edge.
		if (PersonalFarBuildings::IsWanted(It.Key(), BuildingCenter, BuildingRing + 1))
		{
			// A list from a landblock's placement is not made again while the landblock is in the set.
			bKeep = !BuildingIndex;
			const bool bInGround = PersonalFarBuildings::InGround(It.Key(), BuildingCenter, BuildingGround);
			const bool bStays = PersonalFarBuildings::InGround(It.Key(), BuildingCenter, BuildingGround + 1);
			for (FFarBuilding& Building : Entry.Buildings)
			{
				const float Distance = Building.Key != 0 ? BuildingReach(Building.Key, Building.BoundsHeight) : -1.f;
				Building.bWanted = Ring <= BuildingRing && bInGround && PersonalFarScenery::InReach(Distance, Ring, BlockSize);
				if (Building.Component.IsValid() && !(bStays && PersonalFarScenery::InReach(Distance, Ring - 1, BlockSize)))
				{
					RemoveBuilding(Entry, Building);
				}
				const bool bDrawn = Building.Component.IsValid();
				bMissing |= Building.bWanted && !bDrawn;
				bKeep |= Building.bWanted || bDrawn;
				if (Building.bWanted || bDrawn) Used.Add(Building.Key);
			}
		}
		if (!bKeep)
		{
			if (AActor* Actor = Entry.Actor.Get())
			{
				Actor->SetActorHiddenInGame(true);
				Releasing.Add(Actor);
			}
			It.RemoveCurrent();
			continue;
		}
		if (bMissing) BuildingOrder.Add(It.Key());
	}
	const FIntPoint Center = BuildingCenter;
	BuildingOrder.Sort([Center](const FIntPoint& A, const FIntPoint& B) { return (A - Center).SizeSquared() < (B - Center).SizeSquared(); });
	// The nearest models first into the client's queue, and before this update asks for trees and rocks.
	for (const FIntPoint Block : BuildingOrder)
	{
		for (const FFarBuilding& Building : BuildingBlocks.FindChecked(Block).Buildings)
		{
			if (Building.bWanted && !Types.Contains(Building.Key)) Dat.RequestSetupMesh(TypeId(Building.Key), WorldScale, 0);
		}
	}
	for (auto It = BuildingModels.CreateIterator(); It; ++It)
	{
		if (!Used.Contains(It.Key())) It.RemoveCurrent();
	}
}

UPersonalFarScenerySubsystem::EModel UPersonalFarScenerySubsystem::KnowBuilding(UACEDatSubsystem& Dat, uint32 Key, float WorldScale)
{
	if (!Types.Contains(Key))
	{
		const UACEDatSubsystem::EACESetupMeshStatus Status = Dat.RequestSetupMesh(TypeId(Key), WorldScale, 0);
		if (Status == UACEDatSubsystem::EACESetupMeshStatus::Pending || Status == UACEDatSubsystem::EACESetupMeshStatus::NotReady)
		{
			return EModel::Waits;
		}
		if (Status != UACEDatSubsystem::EACESetupMeshStatus::Ready)
		{
			return EModel::None;
		}
	}
	return GetTypeInfo(Dat, Key, WorldScale).Height > 0.f ? EModel::Ready : EModel::None;
}

UPersonalFarScenerySubsystem::EModel UPersonalFarScenerySubsystem::MakeBuildingModel(UACEDatSubsystem& Dat, uint32 Key, float WorldScale, double Start, double Budget)
{
	FPersonalFarBuildingModel& Model = BuildingModels.FindOrAdd(Key);
	if (Model.bMade)
	{
		return Model.Mesh ? EModel::Ready : EModel::None;
	}
	const uint32 Id = TypeId(Key);
	const FACEBuiltSetupMesh* Built = Dat.FindSetupMesh(Id, WorldScale, 0);
	if (!Built)
	{
		// The client's cache let go of it after its height was read.
		return Dat.RequestSetupMesh(Id, WorldScale, 0) == UACEDatSubsystem::EACESetupMeshStatus::Failed ? EModel::None : EModel::Waits;
	}
	if (Model.MaterialsFrame == 0)
	{
		// The materials with their textures first, one at a time, as GetOrCreateSetupStaticMesh asks for them.
		TArray<TPair<uint32, bool>, TInlineAllocator<32>> Surfaces;
		for (const FACEBuiltSetupPart& Part : Built->Parts)
		{
			for (const FACEBuiltMeshSection& Section : Part.Sections)
			{
				if (!Section.IsEmpty() && !Section.bCollisionOnly && !Section.bFullyTransparent) Surfaces.AddUnique({Section.SurfaceId, Section.bWrapTexture});
			}
		}
		while (Model.Materials.Num() < Surfaces.Num())
		{
			if (FPlatformTime::Seconds() - Start >= Budget) return EModel::Waits;
			const TPair<uint32, bool>& Surface = Surfaces[Model.Materials.Num()];
			UMaterialInterface* Material = Dat.GetOrCreateBuildingShellMaterial(Surface.Key, Surface.Value);
			UMaterialInterface* Far = Dat.GetFarSceneryMaterial(Material);
			Model.Materials.Add(Far ? Far : Material);
		}
		Model.MaterialsFrame = GFrameCounter;
		return EModel::Waits;
	}
	// The mesh in a later frame than its materials.
	if (Model.MaterialsFrame == GFrameCounter || FPlatformTime::Seconds() - Start >= Budget)
	{
		return EModel::Waits;
	}
	// The same mesh as the client's shell (AACELandblockActor::TrySpawnOneScenery), by its cache key: nothing is built twice.
	const double Before = FPlatformTime::Seconds();
	Model.Mesh = Dat.GetOrCreateSetupStaticMesh(Id, WorldScale, /*bEnableCollision*/ true, 0, /*bParticleGfx*/ false, /*bStencilHoleClip*/ true);
	Model.bMade = true;
	const double Seconds = FPlatformTime::Seconds() - Before;
	if (Seconds > 0.005)
	{
		UE_LOG(LogTemp, Log, TEXT("PersonalFarScenery: slow building mesh, 0x%08X: %.1f ms, %d triangles"), Id, Seconds * 1000., Model.Mesh ? Model.Mesh->GetNumTriangles(0) : 0);
	}
	return Model.Mesh ? EModel::Ready : EModel::None;
}

void UPersonalFarScenerySubsystem::AddBuilding(UACEDatSubsystem& Dat, FIntPoint Block, FBuildingBlock& Entry, FFarBuilding& Building, float WorldScale)
{
	AActor* Actor = Entry.Actor.Get();
	if (!Actor)
	{
		Actor = AcquireActor(Block, WorldScale);
		if (!Actor) return;
		Entry.Actor = Actor;
		Actor->SetActorHiddenInGame(Entry.bHidden);
	}
	UStaticMesh* Mesh = BuildingModels.FindChecked(Building.Key).Mesh;
	const float Distance = BuildingReach(Building.Key, 0.f);
	// A building is a plain component with the client's shell material, as in the client: that material is not made for instances.
	// Its openings stay open, as in the client; far windows (Far Terrain Rooms) fills them.
	UStaticMeshComponent* Shell = NewObject<UStaticMeshComponent>(Actor);
	Shell->SetupAttachment(Actor->GetRootComponent());
	Shell->SetStaticMesh(Mesh);
	Dat.BindSetupStaticMeshMaterials(Shell, TypeId(Building.Key), WorldScale, /*bEnableCollision*/ true, 0, /*bParticleGfx*/ false, /*bStencilHoleClip*/ true);
	for (int32 Slot = 0; Slot < Shell->GetNumMaterials(); ++Slot)
	{
		if (UMaterialInterface* Material = Dat.GetFarSceneryMaterial(Shell->GetMaterial(Slot))) Shell->SetMaterial(Slot, Material);
	}
	Shell->SetCustomPrimitiveDataFloat(PersonalFarScenery::SizeFadePrimitiveDataIndex, PersonalFarScenery::SizeFadeBuilding(Distance));
	Shell->SetMobility(EComponentMobility::Movable);
	Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shell->SetGenerateOverlapEvents(false);
	Shell->SetCanEverAffectNavigation(false);
	Shell->SetCastShadow(false);
	Shell->bCastDynamicShadow = false;
	Shell->bUseAsOccluder = false;
	Shell->SetReceivesDecals(false);
	Shell->SetRelativeTransform(Building.Transform);
	const float Edge = (PersonalFarBuildings::LastRing + 2) * BlockSide * WorldScale * UE_SQRT_2;
	Shell->bNeverDistanceCull = Distance >= Edge;
	if (Distance < Edge)
	{
		Shell->SetCullDistance(PersonalFarScenery::CullDistance(Distance, Mesh->GetBounds().Origin.Size() + Mesh->GetBounds().SphereRadius));
	}
	Shell->RegisterComponent();
	Building.Component = Shell;
	Building.bSeen = false;
	++Entry.Components;
	Entry.Triangles += Mesh->GetNumTriangles(0);
}

bool UPersonalFarScenerySubsystem::BuildBuildings(UACEDatSubsystem& Dat, float WorldScale, double Start, double Budget)
{
	const float BlockSize = BlockSide * WorldScale;
	for (int32 Index = 0; Index < BuildingOrder.Num();)
	{
		const FIntPoint Block = BuildingOrder[Index];
		FBuildingBlock& Entry = BuildingBlocks.FindChecked(Block);
		const int32 Ring = PersonalFarScenery::Ring(Block, BuildingCenter);
		bool bWaits = false;
		for (FFarBuilding& Building : Entry.Buildings)
		{
			if (!Building.bWanted || Building.Component.IsValid())
			{
				continue;
			}
			if (FPlatformTime::Seconds() - Start >= Budget)
			{
				return true;
			}
			// Each building on its own: one whose model is still on a worker holds up no other.
			EModel Status = KnowBuilding(Dat, Building.Key, WorldScale);
			if (Status == EModel::Ready && !PersonalFarScenery::InReach(BuildingReach(Building.Key, 0.f), Ring, BlockSize))
			{
				Status = EModel::None;
			}
			if (Status == EModel::Ready)
			{
				Status = MakeBuildingModel(Dat, Building.Key, WorldScale, Start, Budget);
			}
			if (Status == EModel::Ready)
			{
				AddBuilding(Dat, Block, Entry, Building, WorldScale);
			}
			Building.bWanted = Status != EModel::None;
			bWaits |= Status == EModel::Waits;
		}
		if (bWaits)
		{
			++Index;
		}
		else
		{
			BuildingOrder.RemoveAt(Index, EAllowShrinking::No);
		}
	}
	return false;
}

bool UPersonalFarScenerySubsystem::IsShellDrawn(FIntPoint Block, int32 Building)
{
	if (NearShownNow.Contains(Block))
	{
		return true;
	}
	FBuildingBlock* Entry = BuildingBlocks.Find(Block);
	if (!Entry || Entry->bHidden || !Entry->Buildings.IsValidIndex(Building))
	{
		return false;
	}
	FFarBuilding& One = Entry->Buildings[Building];
	const UStaticMeshComponent* Component = One.Component.Get();
	if (!Component)
	{
		return false;
	}
	// The renderer can have it a few frames later than it was made (its shaders). Once seen it counts, also while its state is made anew.
	One.bSeen = One.bSeen || Component->SceneProxy || !FApp::CanEverRender();
	return One.bSeen;
}

void UPersonalFarScenerySubsystem::PrepareArrival(UACEDatSubsystem& Dat, FIntPoint Center, float WorldScale)
{
	TakeBuildingIndex();
	if (!BuildingIndex || !Dat.IsCellReady())
	{
		return;
	}
	if (BuildingFactor <= 0.f) BuildingFactor = PersonalFarScenery::SizeFactor();
	if (Center != ArrivalCenter)
	{
		ArrivalCenter = Center;
		ArrivalScale = WorldScale;
		Arrival.Reset();
		// The models a player there sees, nearest first. The client draws rings 0 and 1 itself, with the same meshes.
		TArray<TPair<int32, uint32>> Wanted;
		const float BlockSize = BlockSide * WorldScale;
		const int32 Reach = GroundRing();
		for (const FPersonalFarBuildings::FBlock& From : BuildingIndex->Blocks)
		{
			const int32 Ring = PersonalFarScenery::Ring(From.Block, Center);
			if (Ring > Reach || !PersonalFarBuildings::InGround(From.Block, Center, Reach) || !PersonalFarScenery::InReach(PersonalFarScenery::DrawDistance(From.Tallest * WorldScale, 1.f, BuildingFactor), Ring, BlockSize)) continue;
			for (const PersonalWorldIndex::FBuilding& One : BuildingIndex->Of(From.Block))
			{
				const uint32 Id = BuildingIndex->Models[One.Model].Id;
				if (Id == 0) continue;
				const uint32 Key = TypeKey(Id, EKind::Building);
				if (PersonalFarScenery::InReach(BuildingReach(Key, BuildingIndex->BoundsHeight(One) * WorldScale), Ring, BlockSize)) Wanted.Emplace(Ring, Key);
			}
		}
		Wanted.StableSort([](const TPair<int32, uint32>& A, const TPair<int32, uint32>& B) { return A.Key < B.Key; });
		TSet<uint32> Seen;
		for (const TPair<int32, uint32>& One : Wanted)
		{
			bool bThere = false;
			Seen.Add(One.Value, &bThere);
			if (!bThere) Arrival.Add(One);
		}
		for (const TPair<int32, uint32>& One : Arrival) Dat.RequestSetupMesh(TypeId(One.Value), WorldScale, 0);
		UE_LOG(LogTemp, Log, TEXT("PersonalFarScenery: %d building models to make before the world at %02X%02X is shown"), Arrival.Num(), Center.X, Center.Y);
	}
	if (Arrival.Num() > 0 && !ArrivalTimer.IsValid())
	{
		ArrivalTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UPersonalFarScenerySubsystem::ContinueArrival);
	}
}

bool UPersonalFarScenerySubsystem::MakeArrival(UACEDatSubsystem& Dat, double Start, double Budget)
{
	const float BlockSize = BlockSide * ArrivalScale;
	for (int32 Index = 0; Index < Arrival.Num();)
	{
		if (FPlatformTime::Seconds() - Start >= Budget)
		{
			return true;
		}
		const uint32 Key = Arrival[Index].Value;
		EModel Status = KnowBuilding(Dat, Key, ArrivalScale);
		if (Status == EModel::Ready && PersonalFarScenery::InReach(BuildingReach(Key, 0.f), Arrival[Index].Key, BlockSize))
		{
			Status = MakeBuildingModel(Dat, Key, ArrivalScale, Start, Budget);
		}
		if (Status == EModel::Waits)
		{
			++Index;
		}
		else
		{
			Arrival.RemoveAt(Index, EAllowShrinking::No);
		}
	}
	return Arrival.Num() > 0;
}

void UPersonalFarScenerySubsystem::ContinueArrival()
{
	ArrivalTimer.Invalidate();
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	UACEDatSubsystem* Dat = Game ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
	// Once the world is shown the buildings are made by BuildBuildings, in its smaller slices.
	if (!Dat || !bAllHidden || bSwitchedOff || !PersonalFarScenery::IsOn())
	{
		return;
	}
	if (MakeArrival(*Dat, FPlatformTime::Seconds(), ArrivalBudget))
	{
		ArrivalTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UPersonalFarScenerySubsystem::ContinueArrival);
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("PersonalFarScenery: the building models for %02X%02X are made"), ArrivalCenter.X, ArrivalCenter.Y);
	}
}

void UPersonalFarScenerySubsystem::ClearBuildings()
{
	for (auto& Pair : BuildingBlocks)
	{
		if (AActor* Actor = Pair.Value.Actor.Get()) Actor->Destroy();
	}
	BuildingBlocks.Reset();
	BuildingOrder.Reset();
	BuildingCenter = FIntPoint(MIN_int32, MIN_int32);
	bBuildingsDirty = true;
}
