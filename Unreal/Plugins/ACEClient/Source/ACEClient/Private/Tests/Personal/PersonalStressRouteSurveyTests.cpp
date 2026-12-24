#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Async/ParallelFor.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Personal/PersonalFarBuildings.h"
#include "Personal/PersonalFarSceneryPlacement.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalWorldPack.h"
#include "Tests/ACETestDatDirectory.h"

/**
 * What the stress route's script (Personal/Tools/StressRoute) reads, in Saved/Personal/StressRoute. Run by name.
 *   landblocks.tsv   x, y, buildings, lights, objects (trees, rocks and stabs) and their types
 *   heights.bin      a float a corner in meters, terrain.bin a byte a corner (32: road), both X (east) * Dim + Y (north)
 *   obstacles.bin    four floats each: east and north in the world, radius and height in meters. What has collision outdoors
 *   buildings.bin    six floats each: east and north of the footprint's middle, its half sizes, the cosine and sine of its turn
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalStressRouteSurveyTest, "ACE.Measure.StressRouteSurvey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::PerfFilter)
bool FPersonalStressRouteSurveyTest::RunTest(const FString&)
{
	constexpr int32 Blocks = FPersonalFarTerrainBake::LandblockDim, Dim = FPersonalFarTerrainBake::Dim;
	constexpr float BlockMeters = 192.f;
	const FString Directory = ACETestDatDirectory(), Folder = FPaths::ProjectSavedDir() / TEXT("Personal/StressRoute");
	FPersonalFarTerrainBake Bake;
	if (!TestTrue(TEXT("The far terrain's bake"), PersonalFarTerrainBake::LoadOrBuild(Directory, Bake))) return false;
	PersonalWorldPack::FSource PackSource;
	PackSource.DatDirectory = Directory;
	PackSource.Folder = PersonalDatKey::SavedFolder();
	PackSource.Artwork = ACELegionsSky::ActiveEnvironment();
	const auto Pack = PersonalWorldPack::LoadOrBuild(PackSource);
	const auto Placement = PersonalFarSceneryPlacement::Open(Directory);
	FACEDatDatabase Portal;
	if (!TestTrue(TEXT("The world pack, the placement data and the portal DAT"), Pack && Placement && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	const auto Buildings = FPersonalFarBuildings::FromPack(*Pack);
	TArray<PersonalWorldIndex::FLight> Lights;
	if (!TestTrue(TEXT("Buildings and lights"), Buildings && Pack->ReadAs(EPersonalWorldLayer::Lights, 0, Lights))) return false;

	TArray<TArray<PersonalFarSceneryPlacement::FItem>> Items;
	Items.SetNum(Blocks * Blocks);
	ParallelFor(Items.Num(), [&](int32 I)
	{
		PersonalFarSceneryPlacement::Place(Bake, *Placement, (uint32(I / Blocks) << 24) | (uint32(I % Blocks) << 16), Items[I]);
	});

	/** Collision of a type, in its own space at scale 1. */
	struct FBody { float Radius = 0.f, Height = 0.f; };
	TMap<uint32, FBody> Bodies;
	auto BodyOf = [&](uint32 Id) -> FBody
	{
		if (const FBody* Known = Bodies.Find(Id)) return *Known;
		FBody Body;
		FBox3f Box(ForceInit);
		auto AddPart = [&](uint32 PartId, const FTransform3f& Frame, const FVector3f& Scale)
		{
			TArray<uint8> Bytes;
			FACEDatGfxObj Part;
			if (!Portal.ReadFile(PartId, Bytes)) return;
			FACEDatCursor Cursor(Bytes);
			if (ACEDatUnpack::UnpackGfxObj(Cursor, Part)) for (const auto& Vertex : Part.Vertices) Box += Frame.TransformPosition(Vertex.Value.Origin * Scale);
		};
		bool bSolid = true;
		if ((Id >> 24) == 1) AddPart(Id, FTransform3f::Identity, FVector3f::OneVector);
		else
		{
			TArray<uint8> Bytes;
			FACEDatSetupModel Setup;
			if (Portal.ReadFile(Id, Bytes))
			{
				FACEDatCursor Cursor(Bytes);
				if (ACEDatUnpack::UnpackSetupModel(Cursor, Setup))
				{
					const auto& Shapes = Setup.CylSpheres.IsEmpty() ? Setup.Spheres : Setup.CylSpheres;
					for (const auto& Shape : Shapes)
					{
						Body.Radius = FMath::Max(Body.Radius, Shape.Radius + FVector2f(Shape.Origin).Size());
						Body.Height = FMath::Max(Body.Height, Shape.Origin.Z + FMath::Max(Shape.Height, Shape.Radius));
					}
					bSolid = Shapes.IsEmpty() && EnumHasAnyFlags(Setup.Flags, EACESetupFlags::HasPhysicsBSP);
					if (bSolid)
						for (int32 I = 0; I < Setup.Parts.Num(); ++I)
							AddPart(Setup.Parts[I], Setup.DefaultPlacementFrames.IsValidIndex(I) ? Setup.DefaultPlacementFrames[I] : FTransform3f::Identity,
								Setup.DefaultScale.IsValidIndex(I) ? Setup.DefaultScale[I] : FVector3f::OneVector);
				}
			}
		}
		if (bSolid && Box.IsValid)
		{
			Body.Radius = FMath::Max(FVector2f(FMath::Max(FMath::Abs(Box.Min.X), FMath::Abs(Box.Max.X)), FMath::Max(FMath::Abs(Box.Min.Y), FMath::Abs(Box.Max.Y))).Size(), .1f);
			Body.Height = Box.Max.Z;
		}
		return Bodies.Add(Id, Body);
	};

	TArray<int32> LightCount;
	LightCount.SetNumZeroed(65536);
	for (const auto& Light : Lights) ++LightCount[Light.Landblock];
	FString Table = TEXT("x\ty\tbuildings\tlights\tobjects\ttypes\n");
	TArray<float> Obstacles, Footprints;
	int64 Objects = 0;
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		const FIntPoint Block(I / Blocks, I % Blocks);
		TSet<uint32> Types;
		for (const auto& Item : Items[I])
		{
			Types.Add(PersonalFarSceneryPlacement::TypeKey(Item.SetupId, Item.Kind));
			const FBody Body = BodyOf(Item.SetupId);
			if (Body.Radius > 0.f)
				Obstacles.Append({Block.X * BlockMeters + float(Item.OriginAc.X), Block.Y * BlockMeters + float(Item.OriginAc.Y), Body.Radius * Item.Scale, Body.Height * Item.Scale});
		}
		Objects += Items[I].Num();
		for (const auto& Building : Buildings->Of(Block))
		{
			const auto& Model = Buildings->Models[Building.Model];
			const FQuat4f Turn = FQuat4f(Building.Rotation[0], Building.Rotation[1], Building.Rotation[2], Building.Rotation[3]).GetNormalized();
			const FVector3f Middle = Building.Place + Turn.RotateVector((Model.Low + Model.High) * .5f), Half = (Model.High - Model.Low) * .5f, East = Turn.RotateVector(FVector3f::UnitX());
			Footprints.Append({Block.X * BlockMeters + Middle.X, Block.Y * BlockMeters + Middle.Y, Half.X, Half.Y, East.X, East.Y});
		}
		Table += FString::Printf(TEXT("%d\t%d\t%d\t%d\t%d\t%d\n"), Block.X, Block.Y, Buildings->Of(Block).Num(), LightCount[(Block.X << 8) | Block.Y], Items[I].Num(), Types.Num());
	}
	TArray<float> Heights;
	Heights.SetNumUninitialized(Dim * Dim);
	for (int32 I = 0; I < Heights.Num(); ++I) Heights[I] = Bake.HeightTable[Bake.HeightIndex[I]];
	auto Bytes = [](const TArray<float>& Values) { return TArrayView64<const uint8>(reinterpret_cast<const uint8*>(Values.GetData()), int64(Values.Num()) * sizeof(float)); };
	TestTrue(TEXT("The files are written"), FFileHelper::SaveStringToFile(Table, *(Folder / TEXT("landblocks.tsv")))
		&& FFileHelper::SaveArrayToFile(Bytes(Heights), *(Folder / TEXT("heights.bin"))) && FFileHelper::SaveArrayToFile(Bake.TerrainCode, *(Folder / TEXT("terrain.bin")))
		&& FFileHelper::SaveArrayToFile(Bytes(Obstacles), *(Folder / TEXT("obstacles.bin"))) && FFileHelper::SaveArrayToFile(Bytes(Footprints), *(Folder / TEXT("buildings.bin"))));
	UE_LOG(LogTemp, Display, TEXT("STRESSROUTE survey: %lld objects of %d types, %d with collision, %d buildings, %d lights"), Objects, Bodies.Num(), Obstacles.Num() / 4, Footprints.Num() / 6, Lights.Num());
	return true;
}
#endif
