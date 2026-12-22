#include "Personal/PersonalFarLightsSubsystem.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEEffectLightSubsystem.h"
#include "ACEScriptComponent.h"
#include "ACETerrainPresenterComponent.h"
#include "Async/Async.h"
#include "Dat/ACEDatDatabase.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "Personal/PersonalFarLightsHandoff.h"
#include "Personal/PersonalFarLightsMaterial.h"
#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalFarLightsTable.h"
#include "Personal/PersonalFarRooms.h"
#include "Personal/PersonalFarScenery.h"
#include "Personal/PersonalFarTerrain.h"
#include "Personal/PersonalFarTerrainSubsystem.h"
#include "Personal/PersonalFog.h"
#include "Personal/PersonalLoadCenter.h"
#include "Personal/PersonalSkyVisibility.h"
#include "Personal/PersonalWorldPackSubsystem.h"
#include "ProceduralMeshComponent.h"
#include "RHI.h"
#include "Tasks/Task.h"
#include "UObject/UObjectIterator.h"

namespace PersonalFarLightsCommands
{
namespace
{
	// Not on the dashboard and not kept: for tests and measurements.
	TAutoConsoleVariable<int32> CVarOnly(TEXT("personal.FarLights.Only"), 0, TEXT("0 as the game shows them; near the character: 1 the client's own flames and lights alone, 2 the far lights alone, 3 neither. For comparing the two."));
	// The dashboard's buttons. The line each prints is the reply the dashboard shows.
	void Run(const TArray<FString>&, UWorld* World, FOutputDevice& Output, TFunctionRef<FString(UPersonalFarLightsSubsystem&)> Do)
	{
		UPersonalFarLightsSubsystem* Lights = World ? World->GetSubsystem<UPersonalFarLightsSubsystem>() : nullptr;
		Output.Log(Lights ? Do(*Lights) : FString(TEXT("No game world: log in first.")));
	}
	FAutoConsoleCommandWithWorldArgsAndOutputDevice Select(TEXT("personal.FarLights.Select"), TEXT("Tunes a kind by its number in personal.FarLights.Kinds, 1 the first."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [&](UPersonalFarLightsSubsystem& Lights) { return Lights.Select(Args.IsEmpty() ? 0 : FCString::Atoi(*Args[0])); }); }));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice SelectNearest(TEXT("personal.FarLights.SelectNearest"), TEXT("Tunes the kind of the light nearest the character, outdoors or in a room, near or far."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [](UPersonalFarLightsSubsystem& Lights) { return Lights.SelectNearest(); }); }));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice Previous(TEXT("personal.FarLights.Previous"), TEXT("Tunes the kind before the tuned one; the kinds are in the order of their light, largest first."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [](UPersonalFarLightsSubsystem& Lights) { return Lights.Step(-1); }); }));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice Next(TEXT("personal.FarLights.Next"), TEXT("Tunes the kind after the tuned one."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [](UPersonalFarLightsSubsystem& Lights) { return Lights.Step(1); }); }));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice Go(TEXT("personal.FarLights.Go"), TEXT("Prints the @teleloc line to the nearest light of the tuned kind, a few meters off and facing it."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [](UPersonalFarLightsSubsystem& Lights) { return Lights.Go(); }); }));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice NextPlace(TEXT("personal.FarLights.NextPlace"), TEXT("Prints the @teleloc line to the next light of the tuned kind, nearest first, and its number (Place 3 of 18)."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [](UPersonalFarLightsSubsystem& Lights) { return Lights.NextPlace(); }); }));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice Save(TEXT("personal.FarLights.Save"), TEXT("Writes the far lights' values and the kind table to the client's Data/Personal/FarLights.json: the defaults from the next start on."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [](UPersonalFarLightsSubsystem& Lights) { return Lights.Save(); }); }));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice Reload(TEXT("personal.FarLights.Reload"), TEXT("Sets the far lights' values and the kind table back to the file's."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [](UPersonalFarLightsSubsystem& Lights) { return Lights.Reload(); }); }));
	// Not on the dashboard: for tests and measurements.
	FAutoConsoleCommandWithWorldArgsAndOutputDevice LogHandoff(TEXT("personal.FarLights.LogHandoff"), TEXT("Logs each lit object within this many meters of the character (150): its share, its cut, and what the client draws of it."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [&](UPersonalFarLightsSubsystem& Lights) { return Lights.LogHandoff(Args.IsEmpty() ? 150.f : FCString::Atof(*Args[0])); }); }));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice ApplyToUntuned(TEXT("personal.FarLights.ApplyToUntuned"), TEXT("Copies the tuned kind's core and halo strength and size to every kind of its sort (outdoor or room) that was not tuned by hand."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World, FOutputDevice& Output) { Run(Args, World, Output, [](UPersonalFarLightsSubsystem& Lights) { return Lights.ApplyToUntuned(); }); }));
}
}

int32 UPersonalFarLightsSubsystem::TunedKind() const
{
	const PersonalFarLightsTable::FTuned& Tuned = PersonalFarLightsTable::Tuned();
	if (!Tuned.bSet || !Index) return INDEX_NONE;
	return Index->Kinds.IndexOfByPredicate([&](const PersonalFarLights::FKindInfo& Kind) { return Kind.Setup == Tuned.Setup && Kind.bRoom == Tuned.bRoom; });
}

FString UPersonalFarLightsSubsystem::Tune(int32 Kind)
{
	const PersonalFarLights::FKindInfo& Info = Index->Kinds[Kind];
	const FString Text = PersonalFarLights::KindText(Info, PersonalFarLightsTable::Current()->Of(Info.Setup, Info.bRoom));
	// The dashboard turns Kind Height on for a kind with flames.
	PersonalFarLightsTable::Tune(Info.Setup, Info.bRoom, !Info.bFlame ? Text : Text + (Info.bEffect ? TEXT(", effect flame") : TEXT(", flame")));
	// Another kind: its places are counted from the start, and its drawn line is worked out at the next tick.
	Sequence.Reset();
	SequenceKind = INDEX_NONE;
	NextDrawn = 0.;
	return FString::Printf(TEXT("Tuned (%d of %d): %s"), Kind + 1, Index->Kinds.Num(), *Text);
}

void UPersonalFarLightsSubsystem::ShowKinds() const
{
	if (Index) PersonalFarLightsTable::ShowKinds(PersonalFarLights::KindList(*Index, *PersonalFarLightsTable::Current()));
}

bool UPersonalFarLightsSubsystem::PlayerPlace(FVector& Out, bool* bOutRoom) const
{
	const UGameInstance* Game = GetWorld()->GetGameInstance();
	const auto* Client = Game ? Game->GetSubsystem<UACEClientSubsystem>() : nullptr;
	const FACEPosition At = Client ? Client->GetPlayerPosition() : FACEPosition();
	const uint32 Cell = uint32(At.CellId);
	Out = FVector((Cell >> 24) * double(PersonalFarLights::BlockMeters) + At.Location.X, ((Cell >> 16) & 0xFFu) * double(PersonalFarLights::BlockMeters) + At.Location.Y, At.Location.Z);
	if (bOutRoom) *bOutRoom = (Cell & 0xFFFFu) >= 0x100u;
	return Cell != 0;
}

FString UPersonalFarLightsSubsystem::Select(int32 Number)
{
	if (!Index || Index->Kinds.IsEmpty()) return TEXT("No kinds yet: the far lights are not read.");
	if (!Index->Kinds.IsValidIndex(Number - 1)) return FString::Printf(TEXT("No such kind: give a number from 1 to %d."), Index->Kinds.Num());
	return Tune(Number - 1);
}

FString UPersonalFarLightsSubsystem::SelectNearest()
{
	FVector From;
	bool bRoom = false;
	if (!Index || Index->Kinds.IsEmpty() || !PlayerPlace(From, &bRoom)) return TEXT("No kinds yet: the far lights are not read.");
	double Far = 0.;
	const int32 Kind = PersonalFarLights::NearestKind(*Index, From, &Far, bRoom ? PersonalFarLights::ENearest::Room : PersonalFarLights::ENearest::Outdoor);
	return Kind == INDEX_NONE ? FString(bRoom ? TEXT("No room light to select.") : TEXT("No outdoor light to select.")) : FString::Printf(TEXT("%s, %.0f m away"), *Tune(Kind), Far);
}

FString UPersonalFarLightsSubsystem::Step(int32 By)
{
	if (!Index || Index->Kinds.IsEmpty()) return TEXT("No kinds yet: the far lights are not read.");
	const int32 Count = Index->Kinds.Num(), Now = TunedKind();
	return Tune(Now == INDEX_NONE ? (By > 0 ? 0 : Count - 1) : (Now + By + Count) % Count);
}

FString UPersonalFarLightsSubsystem::SequenceLine() const
{
	return FString::Printf(TEXT("%s\nPlace %d of %d"), *PersonalFarLights::PlaceLine(Sequence[SequenceAt], Index->Kinds[SequenceKind].bRoom, SequenceFrom), SequenceAt + 1, Sequence.Num());
}

FString UPersonalFarLightsSubsystem::Go()
{
	const int32 Kind = TunedKind();
	FVector From;
	if (Kind == INDEX_NONE || !PlayerPlace(From)) return TEXT("No kind is tuned: choose one first.");
	// The order is from here, and stays while Next Place goes through it.
	Sequence = PersonalFarLights::Places(*Index, Kind, From);
	SequenceFrom = From;
	SequenceKind = Kind;
	SequenceAt = 0;
	return Sequence.IsEmpty() ? FString(TEXT("The tuned kind has no light to go to.")) : SequenceLine();
}

FString UPersonalFarLightsSubsystem::NextPlace()
{
	const int32 Kind = TunedKind();
	if (Kind == INDEX_NONE || Kind != SequenceKind || Sequence.IsEmpty()) return Go();
	SequenceAt = (SequenceAt + 1) % Sequence.Num();
	return SequenceLine();
}

FString UPersonalFarLightsSubsystem::DrawnNow(const FVector& From) const
{
	using namespace PersonalFarLights;
	const int32 Kind = TunedKind();
	if (Kind == INDEX_NONE) return FString();
	const FKindInfo& Info = Index->Kinds[Kind];
	auto CornerOf = [](uint16 Landblock) { return FVector((Landblock >> 8) * double(BlockMeters), (Landblock & 0xFF) * double(BlockMeters), 0.); };
	double Nearest = MAX_dbl;
	int32 Light = INDEX_NONE;
	if (Info.bRoom)
	{
		for (int32 I = 0; I < Index->Openings.Num(); ++I)
			if (Index->OpeningKind[1][I] == Kind || Index->OpeningKind[0][I] == Kind)
				Nearest = FMath::Min(Nearest, FVector::DistSquared(CornerOf(Index->Openings[I].Landblock) + FVector(Index->Openings[I].Place), From));
	}
	else
		for (int32 I = 0; I < Index->Lights.Num(); ++I)
		{
			if (Index->Kind[I] != Kind) continue;
			const double Away = FVector::DistSquared(CornerOf(Index->Lights[I].Landblock) + FVector(Index->FlameOf[I] != INDEX_NONE ? Index->Flames[Index->FlameOf[I]].Core : Index->Lights[I].Place), From);
			if (Away >= Nearest) continue;
			Nearest = Away;
			Light = I;
		}
	if (Nearest == MAX_dbl) return FString();
	const float Away = float(FMath::Sqrt(Nearest));
	const TCHAR* How = TEXT("far light");
	// Where a far light with no flame of the client's fades in, and what the client has nearer than that.
	auto ByDistance = [&](float Start, float End, const TCHAR* Near) { How = Away >= End ? TEXT("far light") : Away <= Start ? Near : TEXT("both (handoff)"); };
	if (Info.bRoom) ByDistance(Built.Rules.RoomsEnd * PersonalFarScenery::RoomsFadeStartFraction, Built.Rules.RoomsEnd, TEXT("client's room"));
	else if (Index->FlameOf[Light] == INDEX_NONE)
	{
		const float End = FMath::Max(PersonalFarLightsFlames::DefaultReach - Built.Rules.Handoff, 0.f);
		ByDistance(FMath::Max(End - Built.Rules.HandoffBand, 0.f), End, TEXT("client's object (it has no flame)"));
	}
	else if (!bReleased)
	{
		// The shares of its object, as the mesh has them.
		const FVector PlaceUnits = FACEPosition::AceVectorToUnreal(CornerOf(Index->Lights[Light].Landblock) + FVector(Index->Object[Light]), Built.WorldScale);
		const FNearObject* Object = NearObjects.FindByPredicate([&](const FNearObject& Near) { return Near.Setup == Info.Setup && FVector::DistSquared(Near.PlaceUnits, PlaceUnits) < 1.; });
		if (Object && Object->Drawn == 0 && Object->DrawnCore == 0) How = TEXT("client's flame");
		else if (Object && (Object->Drawn < 255 || Object->DrawnCore < 255)) How = TEXT("both (handoff)");
	}
	return FString::Printf(TEXT("%s, %.0f m away%s"), How, Away, IsDrawn(Info.bFlame, LastNight, Settings(), Info.bRoom) ? TEXT("") : TEXT(" (by day its far light is not drawn)"));
}

FString UPersonalFarLightsSubsystem::Save() const
{
	const FString Path = PersonalFarLightsTable::FilePath();
	const bool bSaved = PersonalFarLightsTable::Save(Path, [&](uint32 Setup, bool bRoom)
	{
		const PersonalFarLights::FKindInfo* Kind = Index ? Index->Kinds.FindByPredicate([&](const PersonalFarLights::FKindInfo& K) { return K.Setup == Setup && K.bRoom == bRoom; }) : nullptr;
		return Kind ? Kind->Name : FString();
	});
	return bSaved ? FString::Printf(TEXT("Saved the far lights' values and %d kinds to %s"), PersonalFarLightsTable::Current()->Kinds.Num(), *Path) : TEXT("Not saved: cannot write ") + Path;
}

FString UPersonalFarLightsSubsystem::Reload()
{
	const FString Path = PersonalFarLightsTable::FilePath();
	if (!PersonalFarLightsTable::Load(Path)) return TEXT("Not reloaded: cannot read ") + Path;
	if (Index) PersonalFarLights::Fill(*Index);
	ShowKinds();
	return TEXT("The far lights' values are the file's again.");
}

FString UPersonalFarLightsSubsystem::ApplyToUntuned()
{
	const int32 Changed = PersonalFarLightsTable::ApplyToUntuned();
	return Changed < 0 ? FString(TEXT("No kind is tuned: choose one first.")) : FString::Printf(TEXT("The tuned kind's core and halo values are now those of %d kinds not tuned by hand."), Changed);
}

FString UPersonalFarLightsSubsystem::LogHandoff(float Meters) const
{
	const FVector From = PersonalLoadCenter::Location(GetWorld());
	const float Scale = FMath::Max(Built.WorldScale, 1.f);
	const auto* Points = GetWorld()->GetSubsystem<UACEEffectLightSubsystem>();
	int32 Count = 0;
	for (const FNearObject& Object : NearObjects)
	{
		const float Away = float(FVector::Dist(From, Object.FlameUnits)) / Scale;
		if (Away > Meters) continue;
		++Count;
		const UACEScriptComponent* Component = Object.Component.Get();
		bool bDrawable = false, bDrawing = false;
		int32 Emitters = 0, Degraded = 0, Particles = 0, Lights = 0;
		if (Component)
		{
			PersonalFarLightsHandoff::State(*Component, bDrawable, bDrawing);
			Component->AccumulateParticleAudit(Emitters, Degraded, Particles, Lights);
		}
		UE_LOG(LogTemp, Display, TEXT("FARLIGHTSHANDOFF %08X %.1f m, cut %.0f: component %d, drawable %d, drawing %d, emitters %d, not drawn %d, particles %d; scene light expected %d, on %d; share %.3f, core %.3f; far halo %d, far core %d of 255"),
			Object.Setup, Away, Object.Cut, Component != nullptr, bDrawable, bDrawing, Emitters, Degraded, Particles, Object.bPoint, Component && Points ? Points->GetVisibleLightCount(Component) : 0, Object.Share, Object.Core, Object.Drawn, Object.DrawnCore);
	}
	return FString::Printf(TEXT("%d lit objects within %.0f m, %d near ones in all; in the log."), Count, Meters, NearObjects.Num());
}

void UPersonalFarLightsSubsystem::Hear(UACEScriptComponent& Component, const FVector& PlaceUnits)
{
	if (bReleased || Component.GetWorld() != GetWorld()) return;
	for (FNearObject& Object : NearObjects)
	{
		if (Object.Setup != Component.GetSetupId() || FVector::DistSquared(Object.PlaceUnits, PlaceUnits) > FMath::Square(PersonalFarLightsHandoff::SamePlace)) continue;
		Object.Component = &Component;
		PersonalFarLightsHandoff::SetShare(Component, Object.Share);
		return;
	}
}

void UPersonalFarLightsSubsystem::SendShares()
{
	if (!Mesh || NearVertices.IsEmpty() || NearColors.Num() != NearVertices.Num()) return;
	TArray<FVector2D> Core, Halo;
	TArray<FColor> Colors;
	LeftOver(Core, Halo, Colors);
	Mesh->UpdateMeshSection(1, NearVertices, TArray<FVector>(), TArray<FVector2D>(), Core, Halo, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>());
}

void UPersonalFarLightsSubsystem::LeftOver(TArray<FVector2D>& Core, TArray<FVector2D>& Halo, TArray<FColor>& Colors) const
{
	// The sprite's share, which the material takes as the display shows it (HandoffLight), is the larger of its two parts'; the other part has the rest in its brightness.
	Core = NearCoreWhole;
	Halo = NearHaloWhole;
	Colors = NearColors;
	for (int32 I = 0; I < NearSpriteObject.Num(); ++I)
	{
		const FNearObject& Object = NearObjects[NearSpriteObject[I]];
		const uint8 Most = FMath::Max(Object.DrawnCore, Object.Drawn);
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			Core[I * 4 + Corner].Y *= Object.DrawnCore / FMath::Max(double(Most), 1.);
			Halo[I * 4 + Corner].Y *= Object.Drawn / FMath::Max(double(Most), 1.);
			Colors[I * 4 + Corner].A = Most;
		}
	}
}

bool UPersonalFarLightsSubsystem::SeesOutside(const UACEDatSubsystem& Dat, uint32 Cell) const
{
	if ((Cell & 0xFFFFu) == 0) return false;
	if ((Cell & 0xFFFFu) < 0x100u) return true;
	// As UACEEffectLightSubsystem decides by the player's room: one with no view outside keeps the client's values.
	const FACEBuiltEnvCellMesh* Room = Dat.FindEnvCellMesh(Cell, Presenter->WorldScale);
	return Room && Room->CanSeeOutside();
}

void UPersonalFarLightsSubsystem::ReleaseShares()
{
	if (bReleased) return;
	bReleased = true;
	bool bChanged = false;
	for (FNearObject& Object : NearObjects)
	{
		if (UACEScriptComponent* Component = Object.Component.Get()) PersonalFarLightsHandoff::Release(*Component);
		Object.Component = nullptr;
		Object.Share = Object.Core = 0.f;
		bChanged |= Object.Drawn != 255 || Object.DrawnCore != 255;
		Object.Drawn = Object.DrawnCore = 255;
	}
	if (bChanged) SendShares();
}

void UPersonalFarLightsSubsystem::UpdateShares(float DeltaTime, const PersonalFarLights::FSettings& With, const FVector& From, float WorldScale)
{
	using namespace PersonalFarLightsHandoff;
	bReleased = false;
	// A component that was there before the far lights knew its object is looked for now and then.
	const bool bSearch = ++SinceSearch >= 15;
	if (bSearch) SinceSearch = 0;
	const auto* Points = GetWorld()->GetSubsystem<UACEEffectLightSubsystem>();
	const float PointEnd = PersonalFarLightsNear::PointEnd();
	const int32 Only = PersonalFarLightsCommands::CVarOnly.GetValueOnGameThread();
	const float Forced = Only <= 0 ? -1.f : Only == 1 ? 1.f : 0.f;
	bool bChanged = false;
	for (FNearObject& Object : NearObjects)
	{
		UACEScriptComponent* Component = Object.Component.Get();
		if (!Component && bSearch)
		{
			Component = Find(Object.PlaceUnits, Object.Setup);
			Object.Component = Component;
			// From here on the client cuts its flame by the share.
			if (Component) SetShare(*Component, Object.Share);
		}
		bool bDrawable = false, bDrawing = false;
		if (Component) State(*Component, bDrawable, bDrawing);
		const float Units = float(FVector::Dist(From, Object.FlameUnits)), Distance = Units / FMath::Max(WorldScale, 1.e-3f);
		Object.Share = Forced < 0.f ? Advance(Object.Share, bDrawable, bDrawing, Distance, Object.Cut, With.HandoffBand, DeltaTime, With.HandoffTime)
			: !bDrawable ? 0.f : Forced > 0.f && !bDrawing ? FMath::Max(Object.Share, Waking) : FMath::Min(Forced, 1.f);
		if (Component) SetShare(*Component, Object.Share);
		// The scene light the client has for it in place of its card, chosen in the last frame. Where it draws the card after all (Dynamic
		// lights off), the core goes with that.
		const bool bPoint = Object.bPoint && Component && Component->PersonalUsesFixtureLight();
		const bool bLit = bPoint && Component && Object.Share > 0.f && Units < PointEnd && Points && Points->GetVisibleLightCount(Component) > 0;
		Object.Core = NearCore(Object.Core, Object.Share, bPoint, bLit, PersonalFarLightsNear::Fade(Units, PointEnd), DeltaTime, With.HandoffTime);
		// A lamp that has no scene light yet, or none at all (Near Light Count), has no glow of the client's: all of its far light waits.
		const uint8 Left = PersonalFarLights::ShareByte(FarLight(bPoint ? FMath::Min(Object.Share, Object.Core) : Object.Share)), LeftCore = PersonalFarLights::ShareByte(FarLight(Object.Core));
		bChanged |= Left != Object.Drawn || LeftCore != Object.DrawnCore;
		Object.Drawn = Left;
		Object.DrawnCore = LeftCore;
	}
	if (bChanged) SendShares();
}

bool UPersonalFarLightsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return PLATFORM_DESKTOP && World && World->IsGameWorld() && !IsRunningDedicatedServer() && Super::ShouldCreateSubsystem(Outer);
}

TStatId UPersonalFarLightsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPersonalFarLightsSubsystem, STATGROUP_Tickables);
}

void UPersonalFarLightsSubsystem::Deinitialize()
{
	++Serial;
	PersonalFarLightsHandoff::StopListening(this);
	ReleaseShares();
	NearReach.Release();
	NearObjects.Reset();
	RowActors.Reset();
	if (Actor) Actor->Destroy();
	Actor = nullptr;
	Mesh = nullptr;
	Pack.Reset();
	Index.Reset();
	PersonalFarLightsTable::Untune();
	PersonalFarLightsTable::ShowKinds(FString());
	Super::Deinitialize();
}

void UPersonalFarLightsSubsystem::StartIndex(const FString& DatDirectory)
{
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Weak = TWeakObjectPtr<UPersonalFarLightsSubsystem>(this), Source = Pack, DatDirectory]()
	{
		const double Start = FPlatformTime::Seconds();
		TArray<PersonalWorldIndex::FLight> Lights;
		const bool bRead = Source->ReadAs(EPersonalWorldLayer::Lights, 0, Lights);
		const int32 InPack = Lights.Num();
		// What the pack does not hold: the openings room lights reach, each outdoor light's flame and its setup. From the DAT, in memory.
		FACEDatDatabase Cell, Portal;
		TArray<PersonalFarLightsReach::FLightWay> Ways;
		TArray<PersonalFarLightsReach::FOpening> Openings;
		const bool bWays = bRead && Cell.Open(DatDirectory / TEXT("client_cell_1.dat")) && Portal.Open(DatDirectory / TEXT("client_portal.dat"))
			&& PersonalFarLightsReach::Run(Cell, Portal, Ways, nullptr, nullptr, &Openings);
		if (!bWays) Openings.Reset();
		const TMap<uint64, PersonalFarLights::FFact> Facts = PersonalFarLights::FactsOf(Ways);
		const TSharedRef<PersonalFarLights::FIndex, ESPMode::ThreadSafe> Made = MakeShared<PersonalFarLights::FIndex, ESPMode::ThreadSafe>();
		const int32 Found = PersonalFarLights::MakeIndex(MoveTemp(Lights), bWays ? &Facts : nullptr, *Made, MoveTemp(Openings), Ways);
		const int32 Flames = Made->Flames.Num(), Lit = Made->Openings.Num(), Kinds = Made->Kinds.Num(), Effects = Made->Effects;
		const double Seconds = FPlatformTime::Seconds() - Start;
		AsyncTask(ENamedThreads::GameThread, [=]()
		{
			UPersonalFarLightsSubsystem* Self = Weak.Get();
			if (!Self || Self->Pack != Source) return;
			if (!bRead)
			{
				UE_LOG(LogTemp, Warning, TEXT("PersonalFarLights: the world pack has no light index; no far lights"));
				return;
			}
			Self->Index = Made;
			Self->NearReach.SetLeastFixture(Made->LeastFixture);
			const int32 Started = PersonalFarLights::Fill(*Made);
			Self->ShowKinds();
			UE_LOG(LogTemp, Log, TEXT("PersonalFarLights: %d lights from the pack; the DAT pass %s: %d lights in reach of an opening, %d lit openings, %d flames, %d of them of objects with no light, %d kinds, %d of them with start values; %.2f s on a worker"),
				InPack, bWays ? TEXT("ran") : TEXT("failed: no flames, no room lights and no kinds"), Found, Lit, Flames, Effects, Kinds, Started, Seconds);
		});
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}

void UPersonalFarLightsSubsystem::StartMesh(const FBuilt& Wanted)
{
	bBuilding = true;
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Weak = TWeakObjectPtr<UPersonalFarLightsSubsystem>(this), Source = Index, Wanted, Row = RowSprites, Run = Serial]()
	{
		const double Start = FPlatformTime::Seconds();
		TArray<PersonalFarLights::FSprite> Sprites;
		PersonalFarLights::FCounts Counts;
		PersonalFarLights::Build(*Source, Wanted.Center, Wanted.Rules, Sprites, &Counts);
		for (PersonalFarLights::FSprite Sprite : Row)
		{
			const FIntPoint Block(FMath::FloorToInt32(Sprite.Place.X / PersonalFarLights::BlockMeters), FMath::FloorToInt32(Sprite.Place.Y / PersonalFarLights::BlockMeters));
			Sprite.bNear = FMath::Max(FMath::Abs(Block.X - Wanted.Center.X), FMath::Abs(Block.Y - Wanted.Center.Y)) <= PersonalFarLights::NearRing;
			Sprites.Add(Sprite);
		}
		// The flames near the player are a section of their own: their shares change from frame to frame.
		const TSharedRef<TArray<PersonalFarLights::FSprite>, ESPMode::ThreadSafe> Close = MakeShared<TArray<PersonalFarLights::FSprite>, ESPMode::ThreadSafe>();
		for (int32 I = Sprites.Num() - 1; I >= 0; --I)
		{
			if (!Sprites[I].bHandoff || !Sprites[I].bNear) continue;
			Close->Add(Sprites[I]);
			Sprites.RemoveAtSwap(I, 1, EAllowShrinking::No);
		}
		// A mesh of one sprite has bounds of no size and is not drawn (seen in the offscreen pictures): a dark sprite beside it gives it some.
		if (Sprites.Num() + Close->Num() == 1)
		{
			PersonalFarLights::FSprite Dark = Sprites.IsEmpty() ? (*Close)[0] : Sprites[0];
			Dark.Place += FVector(0., 0., 100.);
			Dark.Brightness = 0.f;
			Dark.bHandoff = Dark.bNear = false;
			Sprites.Add(Dark);
		}
		const TSharedRef<PersonalFarLights::FMesh, ESPMode::ThreadSafe> Made = MakeShared<PersonalFarLights::FMesh, ESPMode::ThreadSafe>();
		const TSharedRef<PersonalFarLights::FMesh, ESPMode::ThreadSafe> MadeClose = MakeShared<PersonalFarLights::FMesh, ESPMode::ThreadSafe>();
		PersonalFarLights::MakeMesh(Sprites, Wanted.Center, Wanted.WorldScale, *Made);
		PersonalFarLights::MakeMesh(*Close, Wanted.Center, Wanted.WorldScale, *MadeClose);
		const double Seconds = FPlatformTime::Seconds() - Start;
		AsyncTask(ENamedThreads::GameThread, [=]()
		{
			UPersonalFarLightsSubsystem* Self = Weak.Get();
			if (!Self || Self->Serial != Run) return;
			Self->bBuilding = false;
			if (Self->Index != Source) return;
			UWorld* World = Self->GetWorld();
			if (!Self->Actor)
			{
				Self->Actor = World->SpawnActor<AActor>();
				Self->Mesh = NewObject<UProceduralMeshComponent>(Self->Actor);
				Self->Actor->SetRootComponent(Self->Mesh);
				Self->Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Self->Mesh->SetCastShadow(false);
				Self->Mesh->bNeverDistanceCull = true;
				// The material moves the corners apart: up to a halo's radius.
				Self->Mesh->SetBoundsScale(1.5f);
				Self->Mesh->SetVisibility(false);
				Self->Mesh->RegisterComponent();
			}
			Self->Actor->SetActorLocation(PersonalFarLights::Origin(Wanted.Center, Wanted.WorldScale));
			Self->Mesh->ClearAllMeshSections();
			if (!Made->Vertices.IsEmpty())
				Self->Mesh->CreateMeshSection(0, Made->Vertices, Made->Triangles, Made->Normals, Made->Corner, Made->Core, Made->Halo, Made->Fade, Made->Colors, Made->Tangents, false);
			// The objects of the near flames: one that was there before keeps its share and its component.
			TArray<FNearObject> Objects;
			Self->NearSpriteObject.Reset(Close->Num());
			for (const PersonalFarLights::FSprite& Sprite : *Close)
			{
				const FVector PlaceUnits = FACEPosition::AceVectorToUnreal(Sprite.Object, Wanted.WorldScale);
				auto Same = [&](const FNearObject& Object) { return Object.Setup == Sprite.Setup && FVector::DistSquared(Object.PlaceUnits, PlaceUnits) < 1.; };
				int32 At = Objects.IndexOfByPredicate(Same);
				if (At == INDEX_NONE)
				{
					const FNearObject* Before = Self->NearObjects.FindByPredicate(Same);
					At = Objects.Add(Before ? *Before : FNearObject());
					Objects[At].PlaceUnits = PlaceUnits;
					Objects[At].FlameUnits = FACEPosition::AceVectorToUnreal(Sprite.Place, Wanted.WorldScale);
					Objects[At].Setup = Sprite.Setup;
					Objects[At].Cut = Sprite.Cut;
					Objects[At].bPoint = Sprite.bPoint;
				}
				// An object with several flames: one share, to its furthest cut.
				Objects[At].Cut = FMath::Max(Objects[At].Cut, Sprite.Cut);
				Self->NearSpriteObject.Add(At);
			}
			// An object that is no longer near goes back to the client.
			for (const FNearObject& Old : Self->NearObjects)
				if (UACEScriptComponent* Component = Old.Component.Get(); Component && !Objects.ContainsByPredicate([&](const FNearObject& Object) { return Object.Component == Old.Component; }))
					PersonalFarLightsHandoff::Release(*Component);
			Self->NearObjects = MoveTemp(Objects);
			// The components of the objects that are new here are looked for at the next tick, not some ticks later: until then both would show.
			Self->SinceSearch = 14;
			Self->NearVertices = MadeClose->Vertices;
			Self->NearColors = MadeClose->Colors;
			Self->NearCoreWhole = MadeClose->Core;
			Self->NearHaloWhole = MadeClose->Halo;
			TArray<FVector2D> Core, Halo;
			TArray<FColor> Colors;
			Self->LeftOver(Core, Halo, Colors);
			if (!MadeClose->Vertices.IsEmpty())
				Self->Mesh->CreateMeshSection(1, MadeClose->Vertices, MadeClose->Triangles, MadeClose->Normals, MadeClose->Corner, Core, Halo, MadeClose->Fade, Colors, MadeClose->Tangents, false);
			Self->Built = Wanted;
			UE_LOG(LogTemp, Log, TEXT("PersonalFarLights: around %02X%02X, %d rings: %d sprites (%d outdoor lights, %d of them flames, %d openings with room light), %d flames of %d objects near enough to hand off, %.1f KB of vertices and indexes, %.3f s on a worker"),
				Wanted.Center.X, Wanted.Center.Y, Wanted.Rules.Reach, Counts.Sprites(), Counts.Outdoor, Counts.Flames, Counts.Room, Self->NearSpriteObject.Num(), Self->NearObjects.Num(),
				(Made->Bytes() + MadeClose->Bytes()) / 1024., Seconds);
		});
	}, UE::Tasks::ETaskPriority::BackgroundNormal);
}

UMaterialInstanceDynamic* UPersonalFarLightsSubsystem::Prepare()
{
	if (bFailed) return nullptr;
	const int32 Which = PersonalFarLights::AfterDOF() ? 1 : 0;
	if (!Materials[Which])
	{
#if WITH_EDITOR
		if (Which == 1) Materials[1] = PersonalFarLightsMaterial::Make(this, NAME_None, true);
#endif
		if (Which == 0) Materials[0] = LoadObject<UMaterial>(nullptr, PersonalFarLights::MaterialPath);
		if (!Materials[Which])
		{
			bFailed = true;
			UE_LOG(LogTemp, Warning, TEXT("PersonalFarLights: no far lights, %s cannot be made"), PersonalFarLights::MaterialPath);
			return nullptr;
		}
	}
	// Until the shaders are compiled (editor builds) the engine would draw its default material.
	if (Materials[Which]->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform)) return nullptr;
	if (!Instances[Which]) Instances[Which] = UMaterialInstanceDynamic::Create(Materials[Which], this);
	return Instances[Which];
}

void UPersonalFarLightsSubsystem::Show(bool bShow)
{
	if (Mesh && Mesh->IsVisible() != bShow) Mesh->SetVisibility(bShow);
}

void UPersonalFarLightsSubsystem::Tick(float DeltaTime)
{
	using namespace PersonalFarLights;
	const UWorld* World = GetWorld();
	const UGameInstance* Game = World->GetGameInstance();
	const auto* Packs = Game ? Game->GetSubsystem<UPersonalWorldPackSubsystem>() : nullptr;
	const auto* Client = Game ? Game->GetSubsystem<UACEClientSubsystem>() : nullptr;
	const auto* Dat = Game ? Game->GetSubsystem<UACEDatSubsystem>() : nullptr;
	const PersonalWorldPack::FPackPtr Current = Packs ? Packs->GetPack() : nullptr;
	// The kept values, once; then the dashboard's kind sliders into the tuned kind.
	PersonalFarLightsTable::EnsureLoaded();
	PersonalFarLightsTable::Sync();
	if (!bListening)
	{
		bListening = true;
		PersonalFarLightsHandoff::Listen(this, [this](UACEScriptComponent& Component, const FVector& PlaceUnits) { Hear(Component, PlaceUnits); });
	}
	if (!Presenter.IsValid())
	{
		for (TObjectIterator<UACETerrainPresenterComponent> It; It; ++It)
		{
			if (IsValid(*It) && It->GetWorld() == World)
			{
				Presenter = *It;
				break;
			}
		}
	}
	// As sky visibility: outdoors and inside buildings, not in a dungeon, in portal space or at the login screen.
	const uint32 Cell = Client ? uint32(Client->GetPlayerPosition().CellId) : 0;
	const bool bShown = Dat && Presenter.IsValid() && !Dat->IsInPortalSpace() && PersonalSkyVisibility::IsShownAt(*Presenter, Cell);
	const APlayerController* Player = World->GetFirstPlayerController();
	const bool bOutdoors = bShown && Player && SeesOutside(*Dat, Cell);
	const float Scale = Presenter.IsValid() ? Presenter->WorldScale : 100.f;
	if (!IsOn() || !Current || !Client || !Dat)
	{
		Show(false);
		ReleaseShares();
		NearReach.ApplyClient(*World, Settings().DoorDistance, Scale);
		return;
	}
	if (Current != Pack)
	{
		Pack = Current;
		Index.Reset();
		Built = FBuilt();
		Sequence.Reset();
		SequenceKind = INDEX_NONE;
		ReleaseShares();
		StartIndex(Dat->GetDatDirectory());
	}
	FSettings With = Settings();
	if (const int32 Only = PersonalFarLightsCommands::CVarOnly.GetValueOnGameThread(); Only == 1 || Only >= 3) With.Strength = 0.f;
	const float Night = Darkness(Client->GetGameDayFraction(0.5f));
	LastNight = Night;
	// The client's own near lights, which it works out after this tick.
	if (bOutdoors) NearReach.Apply(*World, With.NearDistance, With.NearCount, With.DoorDistance, Scale);
	else NearReach.ApplyClient(*World, With.DoorDistance, Scale);
	if (!Index || !bShown)
	{
		Show(false);
		ReleaseShares();
		PersonalFarLightsTable::ShowDrawn(FString());
		return;
	}
	FBuilt Wanted;
	Wanted.Center = FIntPoint(int32(Cell >> 24), int32((Cell >> 16) & 0xFFu));
	Wanted.WorldScale = Presenter->WorldScale;
	Wanted.Row = RowSerial;
	Wanted.Rules = Rules(With);
	// To the far terrain's reach, or the loaded land's without it.
	const auto* Far = World->GetSubsystem<UPersonalFarTerrainSubsystem>();
	Wanted.Rules.Reach = FMath::Max(Far ? Far->VisibleRadius() : 0, Presenter->LoadRadius);
	// Where the far rooms end; without them, where the client's own rooms do.
	const int32 RoomRing = PersonalFarRooms::IsOn()
		? PersonalFarWindows::OuterRing(PersonalFog::RingEndCm(*World, *Dat, Presenter->WorldScale), Presenter->WorldScale, Dat->IsWorldDistanceFogEnabled()) : PersonalFarRooms::ClientRoomRing;
	Wanted.Rules.RoomsEnd = PersonalFarScenery::FadeRadius(FMath::Min(RoomRing, PersonalFarScenery::InteriorRings), BlockMeters);
	if (!bBuilding && Wanted != Built) StartMesh(Wanted);
	// By day too, also with Day Strength 0: the client's flame comes in over the band whether or not a far light goes out with it.
	if (Player && Built.Center.X >= 0) UpdateShares(DeltaTime, With, PersonalLoadCenter::Location(World), Presenter->WorldScale);
	// The dashboard's line for the tuned kind, twice a second.
	if (const double Now = FPlatformTime::Seconds(); Now >= NextDrawn)
	{
		NextDrawn = Now + .5;
		FVector From;
		PersonalFarLightsTable::ShowDrawn(PlayerPlace(From) ? DrawnNow(From) : FString());
	}

	UMaterialInstanceDynamic* Material = IsDrawn(true, Night, With, true) && Built.Center.X >= 0 ? Prepare() : nullptr;
	if (!Material || !Mesh)
	{
		Show(false);
		return;
	}
	// Objects, and so walls, are drawn out to the client's own rings, and buildings as far as the far terrain's ground is exact.
	const float BuildingsEnd = Far && PersonalFarScenery::IsOn() ? Far->NativeReachCm(PersonalLoadCenter::Location(World)) / Scale : 0.f;
	SetParameters(*Material, With, Night, Scale, WallsEnd(Presenter->LoadRadius + 2, BuildingsEnd, PersonalLoadCenter::CameraDistance(World) / Scale));
	for (int32 Section = 0; Section < 2; ++Section)
		if (Mesh->GetMaterial(Section) != Material) Mesh->SetMaterial(Section, Material);
	Show(true);
}
