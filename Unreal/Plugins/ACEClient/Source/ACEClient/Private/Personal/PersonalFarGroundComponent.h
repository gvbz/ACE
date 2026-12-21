#pragma once

#include "CoreMinimal.h"
#include "Components/MeshComponent.h"
#include "PersonalFarGroundComponent.generated.h"

class FPersonalFarGroundPart;
struct FPersonalFarTerrainMesh;

/** Shared by the component, its scene proxies and the workers. The last one to let go frees the graphics card's memory. */
using FPersonalFarGroundPartRef = TSharedPtr<FPersonalFarGroundPart, ESPMode::ThreadSafe>;

/** Vertices and triangles of the far terrain as the graphics card takes them. Any thread, but for Submit and what draws. */
namespace PersonalFarGround
{
	/** Most vertices of one part, so its indices have 16 bits and no frame uploads much. */
	constexpr int32 PartVertices = 16000;

	/** One part with both texture coordinates and the mesh's Triangles as they are: a piece, of which any run can have either material. */
	FPersonalFarGroundPartRef MakePiece(const FPersonalFarTerrainMesh& Mesh, ERHIFeatureLevel::Type FeatureLevel);
	/** The whole mesh cut into parts of one material each. */
	TArray<FPersonalFarGroundPartRef> MakeParts(const FPersonalFarTerrainMesh& Mesh, ERHIFeatureLevel::Type FeatureLevel, int32 MostVertices = PartVertices);

	/** Game thread, once, before it is drawn: the render thread makes its buffers and frees the memory they came from. */
	void Submit(const FPersonalFarGroundPartRef& Part);
	/** Bytes of its buffers. */
	int64 Bytes(const FPersonalFarGroundPart& Part);
	int32 IndexCount(const FPersonalFarGroundPart& Part);
	/** The part has the detail texture's coordinates; the shell's parts have one kind or the other. */
	bool HasDetail(const FPersonalFarGroundPart& Part);
	FBox Bounds(const FPersonalFarGroundPart& Part);
}

/** Triangles drawn with one material: 0 the color map, 1 the detail texture. */
struct FPersonalFarGroundRun
{
	int32 Part = 0;
	int32 FirstIndex = 0;
	int32 Indices = 0;
	int32 Material = 0;
	bool operator==(const FPersonalFarGroundRun&) const = default;
};

/**
 * Personal far terrain: draws parts whose buffers are already made. What it shows of them changes with one render command,
 * without a new scene proxy. No collision, no shadows, and never occlusion culled: a piece behind a hill must not come a frame late.
 */
UCLASS()
class UPersonalFarGroundComponent : public UMeshComponent
{
	GENERATED_BODY()
public:
	UPersonalFarGroundComponent();

	/** Other parts, all of them submitted. */
	void SetParts(TArray<FPersonalFarGroundPartRef>&& InParts);
	void SetRuns(TArray<FPersonalFarGroundRun>&& InRuns);
	/** Draw nothing, or the runs again. */
	void SetDrawn(bool bInDrawn);

	const TArray<FPersonalFarGroundPartRef>& GetParts() const { return Parts; }
	const TArray<FPersonalFarGroundRun>& GetRuns() const { return Runs; }

	virtual int32 GetNumMaterials() const override { return 2; }
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:
	friend class FPersonalFarGroundSceneProxy;
	void SendRuns();

	TArray<FPersonalFarGroundPartRef> Parts;
	TArray<FPersonalFarGroundRun> Runs;
	FBox LocalBox = FBox(ForceInit);
	bool bDrawn = true;
};
