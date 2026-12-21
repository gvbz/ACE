#include "Personal/PersonalFarBuildings.h"
#include "Personal/PersonalWorldPack.h"
#include "ACETypes.h"

FPersonalFarBuildings::FPtr FPersonalFarBuildings::Make(TArray<PersonalWorldIndex::FBuilding>&& InBuildings, TArray<PersonalWorldIndex::FModel>&& InModels)
{
	for (const PersonalWorldIndex::FBuilding& Building : InBuildings)
	{
		if (!InModels.IsValidIndex(Building.Model)) return nullptr;
	}
	auto Made = MakeShared<FPersonalFarBuildings, ESPMode::ThreadSafe>();
	Made->Buildings = MoveTemp(InBuildings);
	Made->Models = MoveTemp(InModels);
	Made->Buildings.StableSort([](const PersonalWorldIndex::FBuilding& A, const PersonalWorldIndex::FBuilding& B) { return A.Landblock < B.Landblock; });
	Made->ByLandblock.Init(INDEX_NONE, 1 << 16);
	for (int32 I = 0; I < Made->Buildings.Num(); ++I)
	{
		const PersonalWorldIndex::FBuilding& Building = Made->Buildings[I];
		int32& At = Made->ByLandblock[Building.Landblock];
		if (At == INDEX_NONE)
		{
			At = Made->Blocks.Add({FIntPoint(Building.Landblock >> 8, Building.Landblock & 0xFF), I});
		}
		FBlock& Block = Made->Blocks[At];
		++Block.Count;
		Block.Tallest = FMath::Max(Block.Tallest, Made->BoundsHeight(Building));
	}
	return Made;
}

FPersonalFarBuildings::FPtr FPersonalFarBuildings::FromPack(const FPersonalWorldPack& Pack)
{
	TArray<PersonalWorldIndex::FBuilding> Buildings;
	TArray<PersonalWorldIndex::FModel> Models;
	return Pack.ReadAs(EPersonalWorldLayer::Buildings, 0, Buildings) && Pack.ReadAs(EPersonalWorldLayer::Buildings, 1, Models)
		? Make(MoveTemp(Buildings), MoveTemp(Models)) : nullptr;
}

TConstArrayView<PersonalWorldIndex::FBuilding> FPersonalFarBuildings::Of(FIntPoint Block) const
{
	const int32 At = Block.X >= 0 && Block.Y >= 0 && Block.X < 256 && Block.Y < 256 ? ByLandblock[(Block.X << 8) | Block.Y] : INDEX_NONE;
	return At != INDEX_NONE ? MakeArrayView(&Buildings[Blocks[At].First], Blocks[At].Count) : TConstArrayView<PersonalWorldIndex::FBuilding>();
}

FTransform PersonalFarBuildings::Place(const PersonalWorldIndex::FBuilding& Building, float WorldScale)
{
	const FQuat4f Rotation = FQuat4f(Building.Rotation[0], Building.Rotation[1], Building.Rotation[2], Building.Rotation[3]).GetNormalized();
	return FTransform(FACEPosition::AceQuatToUnreal(Rotation.W, FVector(Rotation.X, Rotation.Y, Rotation.Z)),
		FACEPosition::AceVectorToUnreal(FVector(Building.Place), WorldScale));
}
