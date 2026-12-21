#include "Personal/PersonalFarGroundComponent.h"
#include "Personal/PersonalFarTerrainMesh.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "LocalVertexFactory.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialRenderProxy.h"
#include "PackedNormal.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveViewRelevance.h"
#include "RenderingThread.h"
#include "RHIResourceUtils.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "SceneView.h"

namespace
{
	/** One vertex stream. Its memory is freed once the graphics card has it. */
	template<typename T, EPixelFormat Format>
	class TGroundStream final : public FVertexBufferWithSRV
	{
	public:
		TArray<T> Data;
		virtual void InitRHI(FRHICommandListBase& RHICmdList) override
		{
			if (Data.IsEmpty()) return;
			VertexBufferRHI = UE::RHIResourceUtils::CreateVertexBufferFromArray(RHICmdList, TEXT("PersonalFarGround"),
				EBufferUsageFlags::Static | EBufferUsageFlags::ShaderResource, MakeConstArrayView(Data));
			ShaderResourceViewRHI = RHICmdList.CreateShaderResourceView(VertexBufferRHI, FRHIViewDesc::CreateBufferSRV().SetType(FRHIViewDesc::EBufferType::Typed).SetFormat(Format));
			Data.Empty();
		}
	};

	class FGroundIndices final : public FIndexBuffer
	{
	public:
		TArray<uint16> Data;
		virtual void InitRHI(FRHICommandListBase& RHICmdList) override
		{
			if (Data.IsEmpty()) return;
			IndexBufferRHI = UE::RHIResourceUtils::CreateIndexBufferFromArray(RHICmdList, TEXT("PersonalFarGroundIndices"), EBufferUsageFlags::Static, MakeConstArrayView(Data));
			Data.Empty();
		}
	};
}

/** Each vertex once: the two materials read the same places and normals, with a set of texture coordinates each. */
class FPersonalFarGroundPart
{
public:
	explicit FPersonalFarGroundPart(ERHIFeatureLevel::Type FeatureLevel)
		: Factories{FLocalVertexFactory(FeatureLevel, "PersonalFarGround"), FLocalVertexFactory(FeatureLevel, "PersonalFarGroundDetail")} {}

	void Reserve(int32 Most, bool bColor, bool bDetail)
	{
		Positions.Data.Reserve(Most);
		Tangents.Data.Reserve(Most * 2);
		bHasUVs[0] = bColor;
		bHasUVs[1] = bDetail;
		for (int32 Set = 0; Set < 2; ++Set) if (bHasUVs[Set]) UVs[Set].Data.Reserve(Most);
	}
	void Add(const FPersonalFarTerrainMesh& Mesh, int32 Vertex)
	{
		const FVector3f Position(Mesh.Vertices[Vertex]);
		Positions.Data.Add(Position);
		Box += FVector(Position);
		// The land material has no normal map: any tangent does.
		Tangents.Data.Add(FPackedNormal(FVector3f(1.f, 0.f, 0.f)));
		Tangents.Data.Add(FPackedNormal(FVector4f(FVector3f(Mesh.Normals[Vertex]), 1.f)));
		if (bHasUVs[0]) UVs[0].Data.Add(FVector2f(Mesh.UVs[Vertex]));
		if (bHasUVs[1]) UVs[1].Data.Add(FVector2f(Mesh.DetailUVs[Vertex]));
	}
	/** After the last vertex and index. */
	void Finish()
	{
		VertexCount = Positions.Data.Num();
		IndexCount = Indices.Data.Num();
		ByteCount = int64(VertexCount) * (sizeof(FVector3f) + 2 * sizeof(FPackedNormal) + (int32(bHasUVs[0]) + int32(bHasUVs[1])) * sizeof(FVector2f)) + int64(IndexCount) * sizeof(uint16);
	}

	void Init(FRHICommandListBase& RHICmdList)
	{
		Positions.InitResource(RHICmdList);
		Tangents.InitResource(RHICmdList);
		Indices.InitResource(RHICmdList);
		for (int32 Set = 0; Set < 2; ++Set)
		{
			if (!bHasUVs[Set]) continue;
			UVs[Set].InitResource(RHICmdList);
			FLocalVertexFactory::FDataType Streams;
			Streams.PositionComponent = FVertexStreamComponent(&Positions, 0, sizeof(FVector3f), VET_Float3);
			Streams.PositionComponentSRV = Positions.ShaderResourceViewRHI;
			for (int32 Axis = 0; Axis < 2; ++Axis)
			{
				Streams.TangentBasisComponents[Axis] = FVertexStreamComponent(&Tangents, Axis * sizeof(FPackedNormal), 2 * sizeof(FPackedNormal), VET_PackedNormal, EVertexStreamUsage::ManualFetch);
			}
			Streams.TangentsSRV = Tangents.ShaderResourceViewRHI;
			Streams.TextureCoordinates.Add(FVertexStreamComponent(&UVs[Set], 0, sizeof(FVector2f), VET_Float2, EVertexStreamUsage::ManualFetch));
			Streams.LightMapCoordinateComponent = Streams.TextureCoordinates[0];
			Streams.TextureCoordinatesSRV = UVs[Set].ShaderResourceViewRHI;
			Streams.LightMapCoordinateIndex = 0;
			Streams.NumTexCoords = 1;
			Factories[Set].SetData(RHICmdList, Streams);
			Factories[Set].InitResource(RHICmdList);
		}
	}
	void Release()
	{
		for (int32 Set = 0; Set < 2; ++Set)
		{
			Factories[Set].ReleaseResource();
			UVs[Set].ReleaseResource();
		}
		Positions.ReleaseResource();
		Tangents.ReleaseResource();
		Indices.ReleaseResource();
	}

	TGroundStream<FVector3f, PF_R32_FLOAT> Positions;
	/** Tangent X and normal of each vertex. */
	TGroundStream<FPackedNormal, PF_R8G8B8A8_SNORM> Tangents;
	TGroundStream<FVector2f, PF_G32R32F> UVs[2];
	FGroundIndices Indices;
	FLocalVertexFactory Factories[2];
	FBox Box = FBox(ForceInit);
	int64 ByteCount = 0;
	int32 VertexCount = 0;
	int32 IndexCount = 0;
	bool bHasUVs[2] = {};
	/** Game thread: the render thread has it, so only that may free it. */
	bool bSubmitted = false;
};

namespace
{
	FPersonalFarGroundPartRef NewPart(ERHIFeatureLevel::Type FeatureLevel)
	{
		return FPersonalFarGroundPartRef(new FPersonalFarGroundPart(FeatureLevel), [](FPersonalFarGroundPart* Part)
		{
			if (!Part->bSubmitted)
			{
				delete Part;
				return;
			}
			// A submitted part is only held by the game thread and the render thread.
			ENQUEUE_RENDER_COMMAND(PersonalFarGroundRelease)([Part](FRHICommandListImmediate&)
			{
				Part->Release();
				delete Part;
			});
		});
	}
}

FPersonalFarGroundPartRef PersonalFarGround::MakePiece(const FPersonalFarTerrainMesh& Mesh, ERHIFeatureLevel::Type FeatureLevel)
{
	check(Mesh.Vertices.Num() <= MAX_uint16);
	FPersonalFarGroundPartRef Part = NewPart(FeatureLevel);
	Part->Reserve(Mesh.Vertices.Num(), true, true);
	for (int32 I = 0; I < Mesh.Vertices.Num(); ++I) Part->Add(Mesh, I);
	Part->Indices.Data.Reserve(Mesh.Triangles.Num());
	for (const int32 Index : Mesh.Triangles) Part->Indices.Data.Add(uint16(Index));
	Part->Finish();
	return Part;
}

TArray<FPersonalFarGroundPartRef> PersonalFarGround::MakeParts(const FPersonalFarTerrainMesh& Mesh, ERHIFeatureLevel::Type FeatureLevel, int32 MostVertices)
{
	TArray<FPersonalFarGroundPartRef> Parts;
	MostVertices = FMath::Clamp(MostVertices, 3, int32(MAX_uint16));
	// Where a vertex of the mesh is in the part being filled: the high half says which part.
	TArray<uint64> Slots;
	Slots.Init(MAX_uint64, Mesh.Vertices.Num());
	for (const bool bDetail : {false, true})
	{
		const TArray<int32>& Triangles = bDetail ? Mesh.DetailTriangles : Mesh.Triangles;
		FPersonalFarGroundPart* Part = nullptr;
		for (int32 T = 0; T + 2 < Triangles.Num(); T += 3)
		{
			if (!Part || Part->Positions.Data.Num() + 3 > MostVertices)
			{
				if (Part) Part->Finish();
				Part = Parts.Add_GetRef(NewPart(FeatureLevel)).Get();
				Part->Reserve(FMath::Min(MostVertices, Mesh.Vertices.Num()), !bDetail, bDetail);
				Part->Indices.Data.Reserve(FMath::Min(MostVertices * 6, Triangles.Num() - T));
			}
			const uint64 Mine = uint64(Parts.Num() - 1) << 32;
			for (int32 K = 0; K < 3; ++K)
			{
				uint64& Slot = Slots[Triangles[T + K]];
				if ((Slot & 0xFFFFFFFF00000000ull) != Mine)
				{
					Slot = Mine | uint64(Part->Positions.Data.Num());
					Part->Add(Mesh, Triangles[T + K]);
				}
				Part->Indices.Data.Add(uint16(Slot));
			}
		}
		if (Part) Part->Finish();
	}
	return Parts;
}

void PersonalFarGround::Submit(const FPersonalFarGroundPartRef& Part)
{
	check(IsInGameThread() && Part && !Part->bSubmitted);
	Part->bSubmitted = true;
	ENQUEUE_RENDER_COMMAND(PersonalFarGroundInit)([Raw = Part.Get()](FRHICommandListImmediate& RHICmdList) { Raw->Init(RHICmdList); });
}

int64 PersonalFarGround::Bytes(const FPersonalFarGroundPart& Part) { return Part.ByteCount; }
int32 PersonalFarGround::IndexCount(const FPersonalFarGroundPart& Part) { return Part.IndexCount; }
bool PersonalFarGround::HasDetail(const FPersonalFarGroundPart& Part) { return Part.bHasUVs[1]; }
FBox PersonalFarGround::Bounds(const FPersonalFarGroundPart& Part) { return Part.Box; }

class FPersonalFarGroundSceneProxy final : public FPrimitiveSceneProxy
{
public:
	explicit FPersonalFarGroundSceneProxy(const UPersonalFarGroundComponent* Component)
		: FPrimitiveSceneProxy(Component)
		, Parts(Component->Parts)
		, Runs(Component->Runs)
		, Relevance(Component->GetMaterialRelevance(GetScene().GetShaderPlatform()))
		, bDrawn(Component->bDrawn)
	{
		for (int32 I = 0; I < 2; ++I)
		{
			const UMaterialInterface* Material = Component->GetMaterial(I);
			Materials[I] = (Material ? Material : UMaterial::GetDefaultMaterial(MD_Surface))->GetRenderProxy();
		}
	}

	virtual SIZE_T GetTypeHash() const override
	{
		static size_t UniquePointer;
		return reinterpret_cast<size_t>(&UniquePointer);
	}

	void SetRuns_RenderThread(TArray<FPersonalFarGroundRun>&& InRuns, bool bInDrawn)
	{
		Runs = MoveTemp(InRuns);
		bDrawn = bInDrawn;
	}

	virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& ViewFamily, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
	{
		for (int32 View = 0; View < Views.Num(); ++View)
		{
			if (!(VisibilityMap & (1 << View))) continue;
			for (const FPersonalFarGroundRun& Run : Runs)
			{
				const FPersonalFarGroundPart& Part = *Parts[Run.Part];
				FMeshBatch& Mesh = Collector.AllocateMesh();
				Mesh.VertexFactory = &Part.Factories[Run.Material];
				Mesh.MaterialRenderProxy = Materials[Run.Material];
				Mesh.ReverseCulling = IsLocalToWorldDeterminantNegative();
				Mesh.Type = PT_TriangleList;
				Mesh.DepthPriorityGroup = SDPG_World;
				Mesh.bCanApplyViewModeOverrides = true;
				FMeshBatchElement& Element = Mesh.Elements[0];
				Element.IndexBuffer = &Part.Indices;
				Element.PrimitiveUniformBuffer = GetUniformBuffer();
				Element.FirstIndex = Run.FirstIndex;
				Element.NumPrimitives = Run.Indices / 3;
				Element.MinVertexIndex = 0;
				Element.MaxVertexIndex = Part.VertexCount - 1;
				Collector.AddMesh(View, Mesh);
			}
		}
	}

	virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
	{
		FPrimitiveViewRelevance Result;
		Result.bDrawRelevance = bDrawn && !Runs.IsEmpty() && IsShown(View);
		Result.bShadowRelevance = IsShadowCast(View);
		Result.bDynamicRelevance = true;
		Result.bRenderInMainPass = ShouldRenderInMainPass();
		Result.bUsesLightingChannels = GetLightingChannelMask() != GetDefaultLightingChannelMask();
		Result.bRenderCustomDepth = ShouldRenderCustomDepth();
		Relevance.SetPrimitiveViewRelevance(Result);
		// The ground does not move. The shell's component does, when it follows the player: that is not motion.
		Result.bVelocityRelevance = false;
		return Result;
	}
	virtual bool CanBeOccluded() const override { return false; }
	virtual uint32 GetMemoryFootprint() const override { return uint32(sizeof(*this) + Runs.GetAllocatedSize() + Parts.GetAllocatedSize()); }

private:
	TArray<FPersonalFarGroundPartRef> Parts;
	TArray<FPersonalFarGroundRun> Runs;
	const FMaterialRenderProxy* Materials[2] = {};
	FMaterialRelevance Relevance;
	bool bDrawn = true;
};

UPersonalFarGroundComponent::UPersonalFarGroundComponent()
{
	SetMobility(EComponentMobility::Movable);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	CastShadow = false;
	bCastDynamicShadow = false;
	bUseAsOccluder = false;
	bNeverDistanceCull = true;
	bReceivesDecals = false;
}

void UPersonalFarGroundComponent::SetParts(TArray<FPersonalFarGroundPartRef>&& InParts)
{
	Parts = MoveTemp(InParts);
	Runs.Reset();
	LocalBox = FBox(ForceInit);
	for (const FPersonalFarGroundPartRef& Part : Parts) LocalBox += PersonalFarGround::Bounds(*Part);
	UpdateBounds();
	MarkRenderStateDirty();
}

void UPersonalFarGroundComponent::SetRuns(TArray<FPersonalFarGroundRun>&& InRuns)
{
	if (Runs == InRuns) return;
	Runs = MoveTemp(InRuns);
	SendRuns();
}

void UPersonalFarGroundComponent::SetDrawn(bool bInDrawn)
{
	if (bDrawn == bInDrawn) return;
	bDrawn = bInDrawn;
	SendRuns();
}

void UPersonalFarGroundComponent::SendRuns()
{
	// A proxy that is about to be made again takes the runs from here.
	if (!SceneProxy || IsRenderStateDirty()) return;
	ENQUEUE_RENDER_COMMAND(PersonalFarGroundRuns)([Proxy = static_cast<FPersonalFarGroundSceneProxy*>(SceneProxy), Now = Runs, bNow = bDrawn](FRHICommandListImmediate&) mutable
	{
		Proxy->SetRuns_RenderThread(MoveTemp(Now), bNow);
	});
}

FPrimitiveSceneProxy* UPersonalFarGroundComponent::CreateSceneProxy()
{
	return Parts.IsEmpty() ? nullptr : ::new FPersonalFarGroundSceneProxy(this);
}

FBoxSphereBounds UPersonalFarGroundComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	return LocalBox.IsValid ? FBoxSphereBounds(LocalBox).TransformBy(LocalToWorld) : FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.);
}
