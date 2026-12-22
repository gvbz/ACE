#include "Personal/PersonalLightRangeRow.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACERegionSceneryActor.h"
#include "ACEScriptComponent.h"
#include "ACETerrainPresenterComponent.h"
#include "ACETypes.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Personal/PersonalFarLightsSubsystem.h"

namespace PersonalLightRangeRow
{
TArray<FGroup> Layout(TConstArrayView<float> Cuts)
{
	TMap<int32, TArray<int32>> ByCut;
	for (int32 Kind = 0; Kind < Cuts.Num(); ++Kind)
		if (Cuts[Kind] > 0.f) ByCut.FindOrAdd(FMath::RoundToInt32(Cuts[Kind])).Add(Kind);
	ByCut.KeySort(TLess<int32>());
	TArray<FGroup> Groups;
	for (const auto& Pair : ByCut)
	{
		const int32 Arcs = FMath::DivideAndRoundUp(Pair.Value.Num(), MostOnArc), Each = FMath::DivideAndRoundUp(Pair.Value.Num(), Arcs);
		for (int32 Arc = 0; Arc < Arcs; ++Arc)
		{
			FGroup& Group = Groups.AddDefaulted_GetRef();
			Group.Cut = float(Pair.Key);
			Group.Name = Arcs > 1 ? FString::Printf(TEXT("%d m, %c"), Pair.Key, TEXT('A') + Arc) : FString::Printf(TEXT("%d m"), Pair.Key);
			for (int32 I = Arc * Each; I < FMath::Min((Arc + 1) * Each, Pair.Value.Num()); ++I) Group.Lights.Add({Pair.Value[I], FVector::ZeroVector});
		}
	}
	// Each line from the west: a group is as wide as its arc.
	const FVector2D Corner(BlockX * double(PersonalFarLights::BlockMeters), BlockY * double(PersonalFarLights::BlockMeters));
	for (const bool bNear : {true, false})
	{
		constexpr float Between = 25.f;
		float Wide = 0.f;
		auto Half = [](const FGroup& Group)
		{
			// As wide as it may be, no wider than its lights need twice over.
			const float Most = FMath::DegreesToRadians(HalfArc), Need = Group.Lights.Num() * FMath::Max(LeastRoom, Group.Cut * .045f) / Group.Cut * .5f;
			return FMath::Min(Most, Need);
		};
		for (const FGroup& Group : Groups)
			if ((Group.Cut <= NearGroups) == bNear) Wide += 2.f * Group.Cut * FMath::Sin(Half(Group)) + Between;
		float East = .5f * (4.f * PersonalFarLights::BlockMeters - Wide);
		for (FGroup& Group : Groups)
		{
			if ((Group.Cut <= NearGroups) != bNear) continue;
			const float Angle = Half(Group), Reach = Group.Cut * FMath::Sin(Angle);
			East += Reach + .5f * Between;
			Group.Middle = Corner + FVector2D(East, (bNear ? NearLine : FarLine) - Group.Cut);
			Group.Inside = Group.Middle + FVector2D(0., InsideStep);
			Group.Past = Group.Middle - FVector2D(0., PastStep);
			for (int32 I = 0; I < Group.Lights.Num(); ++I)
			{
				const float At = Group.Lights.Num() > 1 ? FMath::Lerp(-Angle, Angle, float(I) / (Group.Lights.Num() - 1)) : 0.f;
				Group.Lights[I].Place = FVector(Group.Middle + FVector2D(FMath::Sin(At), FMath::Cos(At)) * Group.Cut, 0.);
			}
			East += Reach + .5f * Between;
		}
	}
	return Groups;
}

FVector2D Viewpoint(float Away)
{
	return FVector2D(BlockX * double(PersonalFarLights::BlockMeters) + 2. * PersonalFarLights::BlockMeters, BlockY * double(PersonalFarLights::BlockMeters) + (Away < 500.f ? NearLine : FarLine) - Away);
}

FString Line(const FVector2D& Point)
{
	const int32 X = FMath::FloorToInt32(Point.X / PersonalFarLights::BlockMeters), Y = FMath::FloorToInt32(Point.Y / PersonalFarLights::BlockMeters);
	const double East = Point.X - X * double(PersonalFarLights::BlockMeters), North = Point.Y - Y * double(PersonalFarLights::BlockMeters);
	const uint32 Cell = uint32(FMath::Clamp(int32(East / 24.), 0, 7) * 8 + FMath::Clamp(int32(North / 24.), 0, 7) + 1);
	return FString::Printf(TEXT("@teleloc 0x%02X%02X%04X %.2f %.2f 0.005 1 0 0 0"), X, Y, Cell, East, North);
}

namespace
{
	FAutoConsoleCommandWithWorldArgsAndOutputDevice Place(TEXT("personal.LightRange.Place"),
		TEXT("Development only: puts every outdoor kind of far light on the sand of the test grounds (landblocks E4EE to E7F4), placed by this client alone, with its far light; 0 takes them away. A group (128A) and two numbers place that group alone, and of it every nth light from one on (128A 3 0), each at its own place; a fourth number: its lights at least this many meters up, against the sky. The lines to stand at go into the log."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output)
		{
			UPersonalFarLightsSubsystem* Lights = World ? World->GetSubsystem<UPersonalFarLightsSubsystem>() : nullptr;
			const bool bGroup = Args.Num() >= 3;
			Output.Log(Lights ? Lights->PlaceRow(Args.IsEmpty() || FCString::Atoi(*Args[0]) != 0, bGroup ? Args[0] : FString(), bGroup ? FCString::Atoi(*Args[1]) : 1, bGroup ? FCString::Atoi(*Args[2]) : 0, Args.Num() > 3 ? FCString::Atof(*Args[3]) : PersonalLightRangeRow::LowestLight) : FString(TEXT("No game world: log in first.")));
		}));
}
}

FString UPersonalFarLightsSubsystem::PlaceRow(bool bPlace, const FString& OnlyGroup, int32 Every, int32 From, float Lowest)
{
	using namespace PersonalFarLights;
	for (const TWeakObjectPtr<AActor>& Old : RowActors)
		if (Old.IsValid()) Old->Destroy();
	RowActors.Reset();
	RowSprites.Reset();
	RowAll.Reset();
	RowActorAt.Reset();
	RowSpriteAt.Reset();
	RowGroups.Reset();
	++RowSerial;
	if (!bPlace) return TEXT("The light range is taken away.");
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	auto* Dat = Game ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
	if (!Index || !Dat || !Presenter.IsValid()) return TEXT("No kinds yet: the far lights are not read.");
	const float Scale = Presenter->WorldScale;

	// Of each kind its first light outdoors whose object the landblock's file has: how it is turned there, and its far light as the game makes it.
	struct FOne { FQuat4f Turn = FQuat4f::Identity; TArray<FSprite> Sprites; FVector Object = FVector::ZeroVector; };
	TArray<FOne> Ones;
	Ones.SetNum(Index->Kinds.Num());
	TArray<float> Cuts;
	Cuts.Init(0.f, Index->Kinds.Num());
	FRules Rules_ = Rules(Settings());
	Rules_.Reach = 0;
	for (int32 I = 0; I < Index->Lights.Num(); ++I)
	{
		const int32 Kind = Index->Kind[I];
		if (!Index->Kinds.IsValidIndex(Kind) || Index->Kinds[Kind].bRoom || Cuts[Kind] > 0.f || Index->Inside[I]) continue;
		const uint16 Landblock = Index->Lights[I].Landblock;
		const FIntPoint Block(Landblock >> 8, Landblock & 0xFF);
		const auto Info = Dat->GetLandblockInfo(uint32(Landblock) << 16);
		const FACEDatLandblockStab* Stab = Info ? Info->Objects.FindByPredicate([&](const FACEDatLandblockStab& S) { return S.Id == Index->Kinds[Kind].Setup && FVector3f::Dist(S.Origin, Index->Object[I]) < .05f; }) : nullptr;
		if (!Stab) continue;
		TArray<FSprite> Around;
		Build(*Index, Block, Rules_, Around);
		const FVector Corner(Block.X * double(BlockMeters), Block.Y * double(BlockMeters), 0.), Object = Corner + FVector(Index->Object[I]);
		const FVector At = Corner + FVector(Index->FlameOf[I] != INDEX_NONE ? Index->Flames[Index->FlameOf[I]].Core : Index->Lights[I].Place);
		for (const FSprite& Sprite : Around)
			if (Sprite.Kind == EKind::Flame ? Sprite.Setup == Index->Kinds[Kind].Setup && FVector::Dist(Sprite.Object, Object) < .05 : Sprite.Kind == EKind::Light && FVector::Dist(Sprite.Place, At) < .01) Ones[Kind].Sprites.Add(Sprite);
		if (Ones[Kind].Sprites.IsEmpty()) continue;
		Ones[Kind].Turn = Stab->Orientation;
		Ones[Kind].Object = Object;
		Cuts[Kind] = Ones[Kind].Sprites[0].bHandoff ? Ones[Kind].Sprites[0].Cut : Ones[Kind].Sprites[0].FadeEnd;
	}

	int32 Placed = 0;
	const TArray<PersonalLightRangeRow::FGroup> Groups = PersonalLightRangeRow::Layout(Cuts);
	for (const PersonalLightRangeRow::FGroup& Group : Groups)
	{
		const FString Short = Group.Name.Replace(TEXT(" m"), TEXT("")).Replace(TEXT(", "), TEXT(""));
		if (!OnlyGroup.IsEmpty() && Short != OnlyGroup) continue;
		FRowGroup& Row = RowGroups.Add_GetRef({Short, Group.Middle});
		for (const PersonalLightRangeRow::FPlaced& Light : Group.Lights) Row.Setups.Add(Index->Kinds[Light.Kind].Setup);
		UE_LOG(LogTemp, Display, TEXT("LIGHTRANGEROW group %s: %d kinds; inside %s; past %s"), *Group.Name, Group.Lights.Num(), *PersonalLightRangeRow::Line(Group.Inside), *PersonalLightRangeRow::Line(Group.Past));
		for (int32 N = 0; N < Group.Lights.Num(); ++N)
		{
			if (N % FMath::Max(Every, 1) != From) continue;
			const PersonalLightRangeRow::FPlaced& Where = Group.Lights[N];
			const FKindInfo& Kind = Index->Kinds[Where.Kind];
			const FOne& One = Ones[Where.Kind];
			// Its foot on the sand, or higher for a light that would lie on it.
			FVector Place = Where.Place;
			Place.Z += FMath::Max(Lowest - (One.Sprites[0].Place.Z - One.Object.Z), 0.);
			Dat->GetOrBuildSetupMesh(Kind.Setup, Scale, UACEDatSubsystem::ACEPlacementResting);
			const FTransform Frame(FACEPosition::AceQuatToUnreal(One.Turn.W, FVector(One.Turn.X, One.Turn.Y, One.Turn.Z)), FACEPosition::AceVectorToUnreal(Place, Scale));
			// The far light first, so its share is known when the object's flame starts.
			for (FSprite Sprite : One.Sprites)
			{
				Sprite.Place += Place - One.Object;
				Sprite.Object = Place;
				RowSprites.Add(Sprite);
				RowSpriteAt.Emplace(Short, N);
			}
			auto* Made = GetWorld()->SpawnActor<AACERegionSceneryActor>(AACERegionSceneryActor::StaticClass(), Frame);
			if (!Made) continue;
			RowActors.Add(Made);
			RowActorAt.Emplace(Short, N);
			if (!Made->InitializeFromSetup(int32(Kind.Setup), 1.f, Scale, false, false)) continue;
			Made->SetActorTransform(Frame);
			++Placed;
			UE_LOG(LogTemp, Display, TEXT("LIGHTRANGEROW %s, %d from the west: %08X %s"), *Group.Name, N + 1, Kind.Setup, *PersonalFarLightsTable::Current()->Of(Kind.Setup, false).Name);
			// Where its light is on the world's map: for finding it in a picture.
			UE_LOG(LogTemp, Display, TEXT("LIGHTRANGEAT %08X %.3f %.3f %.3f cut %.0f"), Kind.Setup, One.Sprites[0].Place.X + Place.X - One.Object.X, One.Sprites[0].Place.Y + Place.Y - One.Object.Y, One.Sprites[0].Place.Z + Place.Z - One.Object.Z, Group.Cut);
		}
	}
	RowAll = RowSprites;
	UE_LOG(LogTemp, Display, TEXT("LIGHTRANGEROW all of it: 300 m %s; 1 km %s"), *PersonalLightRangeRow::Line(PersonalLightRangeRow::Viewpoint(300.f)), *PersonalLightRangeRow::Line(PersonalLightRangeRow::Viewpoint(1000.f)));
	return FString::Printf(TEXT("%d kinds of light in %d groups are on the sand; the lines to stand at are in the log."), Placed, Groups.Num());
}

void UPersonalFarLightsSubsystem::ShowRow(const FString& Group, const TSet<int32>& Numbers)
{
	auto Shown = [&](const TPair<FString, int32>& At) { return At.Key == Group && Numbers.Contains(At.Value); };
	for (int32 I = 0; I < RowActors.Num(); ++I)
		if (AActor* One = RowActors[I].Get()) One->SetActorHiddenInGame(!Shown(RowActorAt[I]));
	RowSprites.Reset();
	for (int32 I = 0; I < RowAll.Num(); ++I)
		if (Shown(RowSpriteAt[I])) RowSprites.Add(RowAll[I]);
	++RowSerial;
}
