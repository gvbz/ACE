#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UObject/UObjectIterator.h"
#include "Components/PointLightComponent.h"
#include "ACEEffectLightSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEParticleBatchComponent.h"
#include "ACERegionSceneryActor.h"
#include "ACERuntimeOptions.h"
#include "ACEScriptComponent.h"
#include "ACETerrainPresenterComponent.h"
#include "ACETypes.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CheckBox.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Dat/ACEDatFileTypes.h"
#include "Dat/ACEDatTextureResolver.h"
#include "Dat/ACESetupMeshBuilder.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarLightsMaterial.h"
#include "Personal/PersonalFarLightsReach.h"
#include "Personal/PersonalFarScenery.h"
#include "Personal/PersonalFarLightsTable.h"
#include "Personal/PersonalFarTerrainBake.h"
#include "Personal/PersonalSkyVisibility.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "Tests/ACETestDatDirectory.h"
#include "TextureResource.h"
#include "UI/ACEVideoSettingsWidget.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_EDITOR
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "ShaderCompiler.h"
#endif

namespace PersonalFarLightsTests
{
	using namespace PersonalFarLights;
	using PersonalFarLightsFlames::FFlame;
	using PersonalWorldIndex::ESource;
	using PersonalWorldIndex::FLight;
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	FLight Light(int32 X, int32 Y, ESource Source, FVector3f Place, uint32 Color = 0xFFFFFFFF, float Intensity = 100.f, float Falloff = 6.f)
	{
		FLight Made;
		Made.Landblock = uint16((X << 8) | Y);
		Made.Source = Source;
		Made.Place = Place;
		Made.Color = Color;
		Made.Intensity = Intensity;
		Made.Falloff = Falloff;
		return Made;
	}

	template <typename T> T Share(TArray<T>& Sorted, double At) { return Sorted.IsEmpty() ? T() : Sorted[FMath::Clamp(int32(At * (Sorted.Num() - 1) + .5), 0, Sorted.Num() - 1)]; }

	template <typename T, typename F> bool ReadDat(const FACEDatDatabase& Database, uint32 Id, T& Out, F&& Unpack)
	{
		TArray<uint8> Bytes;
		if (!Database.ReadFile(Id, Bytes)) return false;
		FACEDatCursor Cursor(Bytes);
		return Unpack(Cursor, Out);
	}

	/** The values the hand-worked cases of the trial use. */
	FSettings TrialSettings()
	{
		FSettings With;
		With.Strength = 1.f;
		With.FogDimming = .7f;
		With.FogHalo = 1.f;
		With.LowestPixels = 1.f;
		With.Twinkle = 0.f;
		With.FarDimming = 0.f;
		return With;
	}

	/** A settings file of the test's own: nothing saved, and the player's stays as it is. */
	struct FOwnSettings
	{
		TGuardValue<FString> Path;
		FConfigFile File;
		explicit FOwnSettings(const TCHAR* Name) : Path(GGameUserSettingsIni, FPaths::ProjectSavedDir() / TEXT("Automation") / Name)
		{
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
		}
	};

	/** A game world with a game instance and its subsystems. */
	struct FGameWorld
	{
		UWorld* World;
		UGameInstance* Game;
		FGameWorld()
		{
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			Game = NewObject<UGameInstance>(GEngine);
			World->SetGameInstance(Game);
			Context.OwningGameInstance = Game;
			Game->OnWorldChanged(nullptr, World);
			Game->Init();
		}
		~FGameWorld()
		{
			Game->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
	};
}

/** A small made-up index: which lights get a sprite, of which shape, with which fades; room lights at their openings; the kinds and their table. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsRulesTest, "ACE.Personal.FarLights.Rules", PersonalFarLightsTests::Flags)
bool FPersonalFarLightsRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsTests;
	const FIntPoint Center(100, 100);
	TArray<FLight> Lights;
	// Outdoors: in the player's landblock and five away. Rooms: two and nine away; they show at their openings, below. One past the reach.
	Lights.Add(Light(100, 100, ESource::StaticObject, {10, 20, 3}));
	Lights.Add(Light(105, 100, ESource::StaticObject, {30, 40, 5}, 0xFFFF8000, 200.f, 12.f));
	Lights.Add(Light(102, 100, ESource::OpenRoom, {50, 50, 2}));
	Lights.Add(Light(109, 100, ESource::OpenRoom, {60, 60, 2}));
	Lights.Add(Light(109, 100, ESource::FlaggedRoom, {61, 60, 2}));
	Lights.Add(Light(109, 100, ESource::InnerRoom, {62, 60, 2}));
	Lights.Add(Light(109, 100, ESource::FlaggedRoom, {63, 60, 2}));
	Lights.Add(Light(121, 100, ESource::StaticObject, {1, 1, 1}));
	// A lamp of the first kind with a flame 2.8 m beside its light, and a tall purple column of no kind.
	Lights.Add(Light(101, 100, ESource::StaticObject, {98, 98, 2}, 0xFFFF9650, 100.f, 6.f));
	Lights.Add(Light(101, 101, ESource::StaticObject, {50, 50, 30}, 0xFFC800FF, 100.f, 8.f));
	// Room lights that reach no opening, 50 in one landblock and 10 in another: no sprite of any sort.
	for (int32 I = 0; I < 50; ++I) Lights.Add(Light(100, 104, ESource::InnerRoom, {float(I), 100.f, 10.f}, I % 2 ? 0xFFFF0000 : 0xFF0000FF));
	for (int32 I = 0; I < 10; ++I) Lights.Add(Light(100, 96, ESource::InnerRoom, {float(I), 100.f, 10.f}));
	auto KeyOf = [&](int32 I) { return PersonalFarLightsReach::Key(Lights[I].Landblock, Lights[I].Place, Lights[I].Color); };
	TMap<uint64, FFact> Facts;
	Facts.Add(KeyOf(4)).bInReach = true;
	Facts.Add(KeyOf(5)).bInReach = true;
	FFact& Lamp = Facts.Add(KeyOf(8));
	Lamp.Setup = Named[0].Setup;
	Lamp.Object = FVector3f(99.f, 99.f, 1.f);
	Lamp.bFlame = true;
	Lamp.Flame.Base = FVector3f(100.f, 100.f, 1.7f);
	Lamp.Flame.Core = FVector3f(100.f, 100.f, 2.1f);
	// Its post: 0.6 m to the east, 0.1 m to the west, 0.42 m to the north.
	Lamp.Sides = FVector4f(.6f, .1f, .42f, 0.f);
	Lamp.Flame.Height = .8f;
	Lamp.Flame.Width = .9f;
	Lamp.Flame.Color = FLinearColor(1.f, .75f, .33f);
	Lamp.Flame.Reach = 128.f;
	FFact& Column = Facts.Add(KeyOf(9));
	Column.Setup = 0x02000593;
	Column.bFlame = true;
	Column.Flame.Base = FVector3f(50.f, 50.f, 29.9f);
	Column.Flame.Core = FVector3f(50.f, 50.f, 34.f);
	Column.Flame.Height = 24.f;
	Column.Flame.Width = 10.f;
	Column.Flame.Color = FLinearColor(.58f, .09f, 1.f);
	Column.Flame.Reach = 392.f;
	// Openings: one inside the far rooms' reach; nine away a window lit from its own room and, more, from next door, facing
	// east, and a door lit from next door only, facing south.
	using PersonalFarLightsReach::FOpening;
	TArray<FOpening> Openings;
	auto AddOpening = [&](int32 X, int32 Y, FVector3f Place, FVector3f Normal, float Own, float All, uint32 Setup)
	{
		FOpening& Opening = Openings.AddDefaulted_GetRef();
		Opening.Landblock = uint16((X << 8) | Y);
		Opening.Place = Place;
		Opening.Normal = Normal;
		for (int32 Set = 0; Set < 2; ++Set)
		{
			Opening.Lit[Set].Brightness = Set ? All : Own;
			Opening.Lit[Set].Color = FLinearColor(1.f, .6f, .2f);
			Opening.Lit[Set].Setup = Setup;
			Opening.Lit[Set].Falloff = 6.f;
			Opening.Lit[Set].Lights = Set ? 2 : 1;
		}
	};
	AddOpening(109, 100, {58, 60, 4}, {1, 0, 0}, .8f, 1.5f, 0x02000AAA);
	AddOpening(102, 100, {50, 48, 2}, {0, -1, 0}, .5f, .5f, 0x02000AAA);
	AddOpening(109, 100, {61, 57, 2}, {0, -1, 0}, 0.f, 9.f, 0x02000BBB);
	// The room lights at 61 60 2 and 62 60 2 are those setups'; a lantern the landblock has outdoors stands in the room too, 1 m
	// behind the window.
	Facts[KeyOf(4)].Setup = 0x02000AAA;
	Facts[KeyOf(5)].Setup = 0x02000BBB;
	Lights.Add(Light(109, 100, ESource::StaticObject, {57, 60, 4}));
	FFact& Lantern = Facts.Add(KeyOf(Lights.Num() - 1));
	Lantern.bInside = Lantern.bInReach = true;
	Lantern.Setup = 0x02000AAA;
	FIndex Index;
	TestEqual(TEXT("Lights in reach found by their key"), MakeIndex(TArray<FLight>(Lights), &Facts, Index, TArray<FOpening>(Openings)), 3);
	TestEqual(TEXT("Lights in the index"), Index.Lights.Num(), Lights.Num());
	TestEqual(TEXT("Flames in the index"), Index.Flames.Num(), 2);
	TestEqual(TEXT("Openings in the index, by landblock"), Index.Openings.Num(), 3);
	// The kinds: the two outdoor objects with a setup, and the two room lights. Largest first.
	auto KindOf = [&](uint32 Setup, bool bRoom) { return Index.Kinds.IndexOfByPredicate([&](const FKindInfo& K) { return K.Setup == Setup && K.bRoom == bRoom; }); };
	const int32 LampKind = KindOf(Named[0].Setup, false), ColumnKind = KindOf(0x02000593, false), WindowKind = KindOf(0x02000AAA, true), DoorKind = KindOf(0x02000BBB, true);
	TestEqual(TEXT("Four kinds"), Index.Kinds.Num(), 4);
	if (!TestTrue(TEXT("Each is in the index"), LampKind != INDEX_NONE && ColumnKind != INDEX_NONE && WindowKind != INDEX_NONE && DoorKind != INDEX_NONE)) return false;
	TestEqual(TEXT("A named kind keeps its name"), Index.Kinds[LampKind].Name, FString(TEXT("Yellow Lamp")));
	TestEqual(TEXT("A tall purple flame's name is read from the data"), Index.Kinds[ColumnKind].Name, FString(TEXT("Purple Fire")));
	TestEqual(TEXT("A room kind's name"), Index.Kinds[WindowKind].Name, FString(TEXT("Yellow Room Light")));
	TestTrue(TEXT("A room kind counts the openings it is brightest at"), Index.Kinds[WindowKind].bRoom && Index.Kinds[WindowKind].Count == 2 && Index.Kinds[DoorKind].Count == 1);
	TestTrue(TEXT("An outdoor kind counts its lights and knows its flame"), Index.Kinds[LampKind].Count == 1 && Index.Kinds[LampKind].bFlame && !Index.Kinds[LampKind].bRoom);
	// The door's 9 counts as the most an opening adds up to, 4, times its falloff 6: the largest.
	TestEqual(TEXT("Largest light first"), DoorKind, 0);
	for (int32 I = 1; I < Index.Kinds.Num(); ++I) TestTrue(TEXT("In the order of their light"), Index.Kinds[I - 1].Amount >= Index.Kinds[I].Amount);
	{
		FKindInfo Mixed;
		Mixed.Setup = 0x02000CCC;
		Mixed.bMixed = true;
		TestEqual(TEXT("Where no name can be told: Light and the setup"), KindName(Mixed), FString(TEXT("Light 02000CCC")));
		TestEqual(TEXT("The dashboard's line"), KindText(Index.Kinds[LampKind], PersonalFarLightsTable::FKindValues()), FString(TEXT("Yellow Lamp 020005D8 (outdoor, 1)")));
		TestEqual(TEXT("A room kind's line"), KindText(Index.Kinds[DoorKind], PersonalFarLightsTable::FKindValues()), FString::Printf(TEXT("%s 02000BBB (room, 1)"), *Index.Kinds[DoorKind].Name));
		FKindInfo Many = Index.Kinds[WindowKind];
		Many.Setup = 0x020005D9;
		Many.Count = 2363;
		TestEqual(TEXT("The entry of the prompt's example"), KindText(Many, PersonalFarLightsTable::FKindValues()), FString(TEXT("Yellow Room Light 020005D9 (room, 2,363)")));
		// The list: the table's order, the file's name where it has one.
		PersonalFarLightsTable::FTable Named2;
		Named2.Kinds.Add(PersonalFarLightsTable::Key(Named[0].Setup, false)).Name = TEXT("Street Lamp");
		TArray<FString> Lines;
		KindList(Index, Named2).ParseIntoArray(Lines, TEXT("\n"));
		if (TestEqual(TEXT("The list has a line for every kind"), Lines.Num(), Index.Kinds.Num()))
			for (int32 I = 0; I < Lines.Num(); ++I)
				TestEqual(TEXT("in the index's order"), Lines[I], I == LampKind ? FString(TEXT("Street Lamp 020005D8 (outdoor, 1)")) : KindText(Index.Kinds[I], PersonalFarLightsTable::FKindValues()));
		// Select Nearest, from a character's place: the lamp by its flame, not its light 2.8 m beside it; the window's lantern inside
		// the room and the window itself; a room light in the room; the column from far away.
		auto NearestAt = [&](int32 X, int32 Y, FVector Place) { return NearestKind(Index, FVector(X * 192., Y * 192., 0.) + Place); };
		double Far = 0.;
		TestEqual(TEXT("Nearest: the lamp"), NearestKind(Index, FVector(101 * 192. + 100., 100 * 192. + 103., 2.1), &Far), LampKind);
		TestEqual(TEXT("by its flame's brightest point, 3 m away"), Far, 3., 1e-3);
		TestEqual(TEXT("Nearest, outside the window"), NearestAt(109, 100, {60., 63., 5.}), WindowKind);
		TestEqual(TEXT("Nearest, in the room beside the lantern"), NearestAt(109, 100, {56.5, 60., 4.}), WindowKind);
		TestEqual(TEXT("Nearest, in the room beside the other light"), NearestAt(109, 100, {62., 60.2, 2.}), DoorKind);
		TestEqual(TEXT("Nearest, from the far end of the world"), NearestAt(101, 140, {50., 50., 0.}), ColumnKind);
		TestEqual(TEXT("No lights: none"), NearestKind(FIndex(), FVector::ZeroVector), int32(INDEX_NONE));
	}

	FRules Rules;
	Rules.Reach = 20;
	Rules.RoomsEnd = 1500.f;
	TestTrue(TEXT("The rules start with the sprite full at the cut and a 10 m band"), Rules.Handoff == 0.f && Rules.HandoffBand == 10.f);
	TestTrue(TEXT("and with no table, the room lights and the flames at 1"), !Rules.Table && Rules.RoomStrength == 1.f && Rules.FlameHeight == 1.f);
	TArray<FSprite> Sprites;
	FCounts Counts;
	auto Run = [&](int32 RoomLights, bool bDungeon = false)
	{
		Rules.RoomLights = RoomLights;
		Rules.bDungeon = bDungeon;
		Build(Index, Center, Rules, Sprites, &Counts);
	};
	auto At = [&](int32 X, int32 Y, const FVector3f& Place) -> const FSprite*
	{
		const FVector Where(X * 192. + Place.X, Y * 192. + Place.Y, Place.Z);
		return Sprites.FindByPredicate([&](const FSprite& S) { return S.Place.Equals(Where, .01); });
	};
	Run(1);
	TestEqual(TEXT("Room Lights 1: outdoor sprites (the one past the reach is left out)"), Counts.Outdoor, 4);
	TestEqual(TEXT("Two of them are flames"), Counts.Flames, 2);
	TestEqual(TEXT("Room Lights 1: the window lit from its own room, past the far rooms"), Counts.Room, 1);
	TestNull(TEXT("An outdoor object's light inside a building has no sprite at its place"), At(109, 100, {57, 60, 4}));
	TestEqual(TEXT("The sprites are the outdoor lights' and the openings', nothing for a landblock with many lights"), Sprites.Num(), Counts.Outdoor + Counts.Room);
	if (const FSprite* Near = At(100, 100, {10, 20, 3}); TestNotNull(TEXT("The near outdoor light has a sprite"), Near))
	{
		// No flame: the client's default cut at 100 m.
		TestEqual(TEXT("A light with no flame is round"), int32(Near->Kind), int32(EKind::Light));
		TestEqual(TEXT("It is full at the cut"), Near->FadeEnd, 100.f);
		TestEqual(TEXT("and fades in from 90 m"), Near->FadeStart, 90.f);
		TestEqual(TEXT("Radius is the falloff"), Near->Radius, 6.f);
		TestEqual(TEXT("Brightness 1 at the reference"), Near->Brightness, 1.f, 1e-5f);
		TestTrue(TEXT("No flame size"), Near->Height == 0.f && Near->Width == 0.f);
		TestTrue(TEXT("The client draws no light for it: no handoff, by distance as before"), !Near->bHandoff && !Near->bNear);
	}
	if (const FSprite* Far = At(105, 100, {30, 40, 5}); TestNotNull(TEXT("The far outdoor light has a sprite"), Far))
	{
		// Intensity 200, falloff 12: 2 x sqrt(12 / 6).
		TestEqual(TEXT("Brightness from intensity and falloff"), Far->Brightness, 2.f * FMath::Sqrt(2.f), 1e-4f);
		TestTrue(TEXT("Its color"), Far->Color.Equals(FLinearColor(FColor(0xFFFF8000)), 1e-4f));
	}
	TestNull(TEXT("A lamp's sprite is not at its light"), At(101, 100, {98, 98, 2}));
	TestNull(TEXT("nor at its flame's base"), At(101, 100, {100, 100, 1.7f}));
	if (const FSprite* Flame = At(101, 100, {100, 100, 2.1f}); TestNotNull(TEXT("It is where its flame is brightest"), Flame))
	{
		TestEqual(TEXT("A flame"), int32(Flame->Kind), int32(EKind::Flame));
		TestTrue(TEXT("The flame's size"), Flame->Height == .8f && Flame->Width == .9f);
		TestEqual(TEXT("The flame's width is the sprite's core"), Flame->Radius, .45f / CoreShare, 1e-5f);
		TestTrue(TEXT("The flame's color, not the light's"), Flame->Color.Equals(FLinearColor(1.f, .75f, .33f), 1e-4f));
		// The client cuts this flame at 128 m. The sprite hands off by its share, not by a distance of its own.
		TestTrue(TEXT("It hands off to the client's flame"), Flame->bHandoff && Flame->FadeStart == 0.f && Flame->FadeEnd == 0.f);
		TestEqual(TEXT("at the flame's own cut"), Flame->Cut, 128.f);
		TestEqual(TEXT("It is whole until the client draws its flame"), Flame->Far, 1.f);
		TestTrue(TEXT("Its object: the setup and the object's place"), Flame->Setup == 0x020005D8 && Flame->Object.Equals(FVector(101 * 192. + 99., 100 * 192. + 99., 1.), 1e-3));
		TestTrue(TEXT("One landblock from the player: near enough to change"), Flame->bNear);
		TestTrue(TEXT("Its own model's reach"), Flame->Sides == FVector4f(.6f, .1f, .42f, 0.f));
		TestTrue(TEXT("No table: core and halo at 1"), Flame->CoreStrength == 1.f && Flame->CoreSize == 1.f && Flame->HaloStrength == 1.f && Flame->HaloSize == 1.f);
		TestEqual(TEXT("Brightness from the intensity and the flame's size"), Flame->Brightness, FlameGain * FMath::Pow(.72f, .125f), 1e-4f);
	}
	const FSprite* Tall = At(101, 101, {50, 50, 34.f});
	if (TestNotNull(TEXT("The column has a sprite"), Tall))
	{
		TestTrue(TEXT("It hands off too"), Tall->bHandoff && Tall->bNear && Tall->Setup == 0x02000593);
		TestTrue(TEXT("Upright: taller than wide"), Tall->Kind == EKind::Flame && Tall->Height == 24.f && Tall->Width == 10.f);
		TestEqual(TEXT("Its cut at 392 m"), Tall->Cut, 392.f);
		TestEqual(TEXT("A large flame's size adds no more than the limit"), Tall->Brightness, FlameGain * FlameSizeHigh, 1e-4f);
	}
	// Room lights: none at its place inside; a point of light at the opening, seen from the outside.
	for (int32 I = 2; I <= 6; ++I) TestNull(TEXT("No room light has a sprite at its place inside"), At(Lights[I].Landblock >> 8, Lights[I].Landblock & 0xFF, Lights[I].Place));
	TestNull(TEXT("An opening inside the far rooms' reach has none"), At(102, 100, {50, 48, 2}));
	if (const FSprite* Window = At(109, 100, {58, 60, 4}); TestNotNull(TEXT("The window past it has one, at the opening"), Window))
	{
		TestEqual(TEXT("It fades in as the far rooms fade out"), Window->FadeStart, 1500.f * PersonalFarScenery::RoomsFadeStartFraction, .1f);
		TestEqual(TEXT("to their end"), Window->FadeEnd, 1500.f);
		TestTrue(TEXT("It is an opening's room light"), Window->bRoom && Window->Kind == EKind::Opening);
		TestTrue(TEXT("with the opening's way out"), Window->Normal.Equals(FVector3f(1.f, 0.f, 0.f)));
		TestEqual(TEXT("Room Lights 1: its brightness from its own room's lights"), Window->Brightness, .8f, 1e-5f);
		TestEqual(TEXT("Its radius is its brightest light's falloff"), Window->Radius, 6.f);
		TestTrue(TEXT("Its color is its lights'"), Window->Color.Equals(FLinearColor(1.f, .6f, .2f), 1e-4f));
	}
	TestNull(TEXT("Room Lights 1: a door lit only from next door has none"), At(109, 100, {61, 57, 2}));

	// The handoff's variables.
	Rules.Handoff = 10.f;
	Rules.HandoffBand = 40.f;
	Run(1);
	if (const FSprite* Flame = At(101, 100, {100, 100, 2.1f}); TestNotNull(TEXT("The lamp again"), Flame)) TestTrue(TEXT("Handoff 10: its cut 10 m nearer, the band is the subsystem's"), Flame->Cut == 118.f && Flame->FadeEnd == 0.f);
	Rules.Handoff = 0.f;
	Rules.HandoffBand = 10.f;

	// The kind table: a strength of 0 removes only that kind; a kind not in the table takes 1 and on.
	{
		using namespace PersonalFarLightsTable;
		const TSharedRef<FTable, ESPMode::ThreadSafe> Table = MakeShared<FTable, ESPMode::ThreadSafe>();
		FKindValues& LampValues = Table->Kinds.Add(Key(Named[0].Setup, false));
		Rules.Table = Table;
		LampValues.Strength = 0.f;
		Run(1);
		TestEqual(TEXT("The lamp's kind at 0: one outdoor sprite less"), Counts.Outdoor, 3);
		TestNull(TEXT("The lamp is gone"), At(101, 100, {100, 100, 2.1f}));
		TestNotNull(TEXT("The column stays"), At(101, 101, {50, 50, 34.f}));
		TestNotNull(TEXT("The plain light stays"), At(100, 100, {10, 20, 3}));
		LampValues.Strength = .5f;
		LampValues.Size = 2.f;
		LampValues.Height = .5f;
		LampValues.bTwinkle = false;
		LampValues.CoreStrength = 2.f;
		LampValues.CoreSize = .25f;
		LampValues.HaloStrength = .5f;
		LampValues.HaloSize = 1.5f;
		Rules.FlameHeight = .5f;
		Run(1);
		if (const FSprite* Flame = At(101, 100, {100, 100, 2.1f}); TestNotNull(TEXT("Kind Strength 0.5: the lamp is back, its middle at the same place at Kind Size 2"), Flame))
		{
			// In the mesh: each part by its own two values, under the kind's strength and size.
			FMesh Parts;
			MakeMesh(MakeArrayView(Flame, 1), Center, 100.f, Parts);
			const double Bright = .5 * FlameGain * FMath::Pow(.72, .125);
			TestEqual(TEXT("The core: half of 1.8 m, a quarter of it"), Parts.Core[0].X, 22.5, 1e-3);
			TestEqual(TEXT("at twice the brightness"), Parts.Core[0].Y, 2. * Bright, 1e-3);
			TestEqual(TEXT("The halo: five times the core's half, one and a half of it"), Parts.Halo[0].X, 675., 1e-2);
			TestEqual(TEXT("at half the brightness"), Parts.Halo[0].Y, .5 * Bright, 1e-3);
			TestEqual(TEXT("at half its brightness"), Flame->Brightness, .5f * FlameGain * FMath::Pow(.72f, .125f), 1e-4f);
			TestEqual(TEXT("Kind Size 2: twice as wide"), Flame->Width, 1.8f, 1e-5f);
			TestEqual(TEXT("and its core with it"), Flame->Radius, .9f / CoreShare, 1e-5f);
			// 0.8 m x Kind Size 2 x Kind Height 0.5 x Flame Height 0.5.
			TestEqual(TEXT("Kind Height 0.5 under Flame Height 0.5: a quarter of the height the size gives"), Flame->Height, .4f, 1e-5f);
			TestFalse(TEXT("Kind Twinkle off"), Flame->bTwinkle);
		}
		if (const FSprite* Pillar = At(101, 101, {50, 50, 34.f}); TestNotNull(TEXT("The column, a kind not in the table"), Pillar))
			TestTrue(TEXT("takes 1 and on: only Flame Height acts on it"), Pillar->CoreSize == 1.f && Pillar->HaloStrength == 1.f && Pillar->Width == 10.f && Pillar->Height == 12.f && Pillar->bTwinkle && Pillar->Brightness == FlameGain * FlameSizeHigh);
		TestEqual(TEXT("Nothing else changed"), Counts.Outdoor, 4);
		// A room kind, and Room Light Strength on top of it.
		Table->Kinds.Add(Key(0x02000AAA, true)).Strength = .5f;
		Table->Kinds[Key(0x02000AAA, true)].HaloStrength = 3.f;
		Rules.RoomStrength = .5f;
		Run(1);
		if (const FSprite* Window = At(109, 100, {58, 60, 4}); TestNotNull(TEXT("The window again"), Window))
		{
			TestEqual(TEXT("Kind Strength 0.5 under Room Light Strength 0.5: a quarter"), Window->Brightness, .2f, 1e-5f);
			TestTrue(TEXT("A room kind has its core and halo values too"), Window->HaloStrength == 3.f && Window->CoreStrength == 1.f);
		}
		Rules.RoomStrength = 0.f;
		Run(2);
		TestEqual(TEXT("Room Light Strength 0: no room sprites"), Counts.Room, 0);
		Rules = FRules();
		Rules.Reach = 20;
		Rules.RoomsEnd = 1500.f;
	}
	// Go: 4 m south of the lamp's flame for a player who comes from the south, facing north, in the cell there.
	TestEqual(TEXT("Go to the nearest light of a kind"), GoLine(Index, LampKind, FVector(101 * 192. + 100., 100 * 192. + 50., 0.)),
		FString(TEXT("@teleloc 0x65640025 100.000000 96.000000 1.700000 1.000000 0.000000 0.000000 0.000000")));
	// 6 m outside the door, which faces south: at y 57 - 6, less the 0 the test's opening stands outside its wall.
	TestTrue(TEXT("Go to an opening: outside it, facing it"), GoLine(Index, DoorKind, FVector::ZeroVector).StartsWith(TEXT("@teleloc 0x6D640013 61.000000 51.000000 2.000000 1.000000 ")));
	TestTrue(TEXT("No such kind: no line"), GoLine(Index, 99, FVector::ZeroVector).IsEmpty());

	Run(2);
	TestEqual(TEXT("Room Lights 2: the window and the door"), Counts.Room, 2);
	if (const FSprite* Window = At(109, 100, {58, 60, 4}); TestNotNull(TEXT("Room Lights 2: the window"), Window))
		TestEqual(TEXT("with the light from next door too"), Window->Brightness, 1.5f, 1e-5f);
	if (const FSprite* Door = At(109, 100, {61, 57, 2}); TestNotNull(TEXT("Room Lights 2: the door lit from next door"), Door))
		TestEqual(TEXT("An opening's lights add up to no more than the limit"), Door->Brightness, OpeningMost, 1e-5f);
	Run(0);
	TestEqual(TEXT("Room Lights 0: no room sprites"), Counts.Room, 0);

	Run(1, true);
	TestEqual(TEXT("In a dungeon: nothing"), Sprites.Num(), 0);

	Run(1);
	FMesh Mesh;
	MakeMesh(Sprites, Center, 100.f, Mesh);
	TestEqual(TEXT("One quad a sprite: four corners"), Mesh.Vertices.Num(), Sprites.Num() * 4);
	TestEqual(TEXT("Two triangles a sprite"), Mesh.Triangles.Num(), Sprites.Num() * 6);
	if (const int32 I = Sprites.IndexOfByPredicate([](const FSprite& S) { return S.Place.Z == 3.; }); TestTrue(TEXT("The near light is in the mesh"), I != INDEX_NONE))
	{
		// East is -X: 10 m east and 20 m north of the landblock's corner, 3 m up, in centimeters.
		for (int32 C = 0; C < 4; ++C) TestTrue(TEXT("Every corner at the light's place"), Mesh.Vertices[I * 4 + C].Equals(FVector(-1000., 2000., 300.), .01));
		TestEqual(TEXT("The halo's radius in units"), Mesh.Halo[I * 4].X, 600.);
		TestEqual(TEXT("The core's, a fifth of it"), Mesh.Core[I * 4].X, 120., 1e-4);
		TestEqual(TEXT("The fade's end in meters"), Mesh.Fade[I * 4].X, 100.);
		TestEqual(TEXT("its start as a share, 90 of 100 in 255 steps"), int32(Mesh.Colors[I * 4].A), 229);
		TestEqual(TEXT("A round light"), Mesh.Fade[I * 4].Y, FMesh::KindLight);
		TestTrue(TEXT("The corners differ"), Mesh.Corner[I * 4] != Mesh.Corner[I * 4 + 2]);
		TestTrue(TEXT("Its normal is up"), Mesh.Normals[I * 4].Equals(FVector::UpVector));
	}
	if (const int32 I = Sprites.IndexOfByPredicate([](const FSprite& S) { return S.Kind == EKind::Opening; }); TestTrue(TEXT("The window is in the mesh"), I != INDEX_NONE))
	{
		TestEqual(TEXT("An opening"), Mesh.Fade[I * 4].Y, FMesh::KindOpening);
		// East is -X.
		TestTrue(TEXT("Its normal is its way out"), Mesh.Normals[I * 4].Equals(FVector(-1., 0., 0.)));
		TestTrue(TEXT("with a tangent across it"), FMath::Abs(FVector::DotProduct(Mesh.Tangents[I * 4].TangentX, Mesh.Normals[I * 4])) < 1e-6);
	}
	{
		TArray<FSprite> One;
		One.AddDefaulted_GetRef().Kind = EKind::Flame;
		One[0].Width = One[0].Height = 1.f;
		One[0].bTwinkle = false;
		FMesh Steady;
		MakeMesh(One, Center, 100.f, Steady);
		TestEqual(TEXT("A flame whose kind never twinkles: its height is negative"), Steady.Fade[0].Y, -1., 1e-6);
	}
	if (const int32 I = Tall ? Sprites.IndexOfByPredicate([](const FSprite& S) { return S.Height == 24.f; }) : INDEX_NONE; TestTrue(TEXT("The column is in the mesh"), I != INDEX_NONE))
	{
		TestEqual(TEXT("A flame, 2.4 times as high as wide"), Mesh.Fade[I * 4].Y, 2.4, 1e-5);
		// Purple at full level: blue is 255.
		TestTrue(TEXT("Its color in the vertex"), Mesh.Colors[I * 4].B == 255 && Mesh.Colors[I * 4].R > Mesh.Colors[I * 4].G);
	}
	// The lamp's own model in the corners: 5 cm steps, east (-X) 12, west (+X) 2, north (+Y) 9, south (-Y) none.
	if (const int32 I = Sprites.IndexOfByPredicate([](const FSprite& S) { return S.Sides.X > 0.f; }); TestTrue(TEXT("The lamp is in the mesh"), I != INDEX_NONE))
		for (int32 C = 0; C < 4; ++C) TestTrue(TEXT("Its model's reach on each side, whatever the corner"), Mesh.Corner[I * 4 + C].GetAbs().Equals(FVector2D(1. + 32. * 2. + 12., 1. + 32. * 9.), 1e-9));
	// The mesh component keeps the pairs as 16 bit floats: the reach and the fades have to survive that, the far rooms' end too.
	{
		TArray<FSprite> One;
		FSprite& Far = One.AddDefaulted_GetRef();
		Far.Radius = 6.f;
		Far.FadeEnd = 1536.f;
		Far.FadeStart = .8f * Far.FadeEnd;
		Far.Sides = FVector4f(9.f, 9.f, 9.f, 9.f);
		FMesh Kept;
		MakeMesh(One, Center, 100.f, Kept);
		TestTrue(TEXT("The largest reach is exact in 16 bits"), FFloat16(float(Kept.Corner[2].X)).GetFloat() == float(Kept.Corner[2].X) && Kept.Corner[2].X == 1. + 33. * 30.);
		TestEqual(TEXT("The far rooms' end is, too"), FFloat16(float(Kept.Fade[0].X)).GetFloat(), 1536.f);
	}
	return !HasAnyErrors();
}

/** Hand-worked cases. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsMathTest, "ACE.Personal.FarLights.Math", PersonalFarLightsTests::Flags)
bool FPersonalFarLightsMathTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsTests;
	const FSettings With = TrialSettings();
	// Lowest size. A 6 m light has a 1.2 m core. At 1,000 pixels a unit of distance it covers 2.4 pixels at 500 m and 0.6 at 2 km.
	TestEqual(TEXT("Near: not enlarged"), Grow(6.f, 500.f, 1000.f, 1.f), 1.f);
	TestEqual(TEXT("At 2 km: enlarged to a pixel"), Grow(6.f, 2000.f, 1000.f, 1.f), 1.f / .6f, 1e-4f);
	TestEqual(TEXT("and dimmed by the square"), Dimming(Grow(6.f, 2000.f, 1000.f, 1.f)), .36f, 1e-4f);
	TestEqual(TEXT("Twice as far: a quarter of the light"), Dimming(Grow(6.f, 4000.f, 1000.f, 1.f)), .09f, 1e-4f);
	TestEqual(TEXT("Lowest Size 2: enlarged twice as much"), Grow(6.f, 2000.f, 1000.f, 2.f), 2.f / .6f, 1e-4f);
	// Fog: half of it between light and camera, Fog Dimming 0.7, Fog Halo 1.
	TestEqual(TEXT("Core in half fog"), CoreGain(.5f, .7f), .65f, 1e-5f);
	TestEqual(TEXT("Core past the fog end"), CoreGain(1.f, .7f), .3f, 1e-5f);
	TestEqual(TEXT("Fog Dimming 0: the fog takes nothing"), CoreGain(1.f, 0.f), 1.f);
	TestEqual(TEXT("Halo width in half fog"), HaloWidth(.5f, 1.f), 1.5f);
	TestEqual(TEXT("Halo width past the fog end, Fog Halo 2"), HaloWidth(1.f, 2.f), 3.f);
	TestEqual(TEXT("Halo in clear air"), HaloGain(0.f, .7f, 1.f), .15f, 1e-5f);
	// 0.15 x (1 - 0.35) / 2.
	TestEqual(TEXT("Halo past the fog end: wider and softer"), HaloGain(1.f, .7f, 1.f), .04875f, 1e-5f);
	// The whole sprite: center, clear air; then half fog at half the radius: 0.65 x exp(-(0.5 x 1.5 / 0.2)^2) + 0.0825 x 0.25.
	TestEqual(TEXT("Center in clear air"), LightAmount(0.f, 0.f, 1.f, With), 1.15f, 1e-5f);
	TestEqual(TEXT("Half way out in half fog"), LightAmount(.5f, .5f, 1.f, With), .65f * FMath::Exp(-14.0625f) + .020625f, 1e-5f);
	TestEqual(TEXT("At the edge"), LightAmount(1.f, 0.f, 1.f, With), 0.f);
	TestEqual(TEXT("Enlarged twice: a quarter"), LightAmount(0.f, 0.f, 2.f, With), 1.15f / 4.f, 1e-5f);
	// Room Light Halo 2: the sprite is twice as wide, so half as far out is the same place; the core there is the same.
	TestEqual(TEXT("Room Light Halo 2: the middle is as bright"), LightAmount(0.f, 0.f, 1.f, With, 2.f), LightAmount(0.f, 0.f, 1.f, With), 1e-6f);
	TestEqual(TEXT("the core as wide"), LightAmount(.1f, 0.f, 1.f, With, 2.f) - HaloBase * .81f, LightAmount(.2f, 0.f, 1.f, With) - HaloBase * .64f, 1e-5f);
	TestEqual(TEXT("and the halo reaches twice as far"), LightAmount(.45f, 0.f, 1.f, With, 2.f), HaloBase * FMath::Square(.55f), 1e-5f);
	// The fades: the sprite of a flame the client cuts at 100 m.
	TestEqual(TEXT("Before the band"), FadeIn(89.f, 90.f, 100.f), 0.f);
	TestEqual(TEXT("In the middle of the band"), FadeIn(95.f, 90.f, 100.f), .5f, 1e-5f);
	TestEqual(TEXT("Full at the cut"), FadeIn(100.f, 90.f, 100.f), 1.f);
	TestEqual(TEXT("No band: always shown"), FadeIn(5.f, 0.f, 0.f), 1.f);
	TestEqual(TEXT("Depth band near"), DepthSoft(50.f), .75f);
	TestEqual(TEXT("Depth band at 2 km"), DepthSoft(2000.f), 8.f, 1e-4f);
	TestEqual(TEXT("Nothing in front"), DepthFade(500.f, 100.f, .75f), 1.f);
	TestEqual(TEXT("A wall well in front"), DepthFade(90.f, 100.f, .75f), 0.f);
	TestEqual(TEXT("A surface 0.375 m in front: half"), DepthFade(99.625f, 100.f, .75f), .5f, 1e-4f);
	// A wall in front of the light's middle, at any distance: nothing for a lantern's own glass, all of it from 0.28 m.
	for (const float Far : {50.f, 5000.f})
	{
		TestEqual(TEXT("A wall 0.3 m in front hides the light"), WallFade(Far - .3f, Far), 0.f);
		TestEqual(TEXT("A lantern's own frame, 0.18 m in front, does not"), WallFade(Far - .18f, Far), 1.f);
		TestEqual(TEXT("A wall behind it does not"), WallFade(Far + .3f, Far), 1.f);
	}
	TestEqual(TEXT("Half way: half"), WallFade(99.76f, 100.f), .5f, 1e-3f);
	// Its own model: a post that reaches 0.6 m to the east of the light, 0.1 m to the west, 0.42 m to the north, not to the south.
	{
		const FVector4f Post(.6f, .1f, .42f, 0.f);
		struct FSide { const TCHAR* Name; FVector3f To; float Model, Own; };
		for (const FSide& Side : {FSide{TEXT("east"), {1, 0, 0}, .6f, .62f}, FSide{TEXT("west"), {-1, 0, 0}, .1f, .12f}, FSide{TEXT("north"), {0, 1, 0}, .42f, .47f}, FSide{TEXT("south"), {0, -1, 0}, 0.f, .02f}})
		{
			const float Own = Ahead(Post, Side.To);
			TestEqual(FString::Printf(TEXT("Allowed for from the %s, in 5 cm steps and 2 cm over"), Side.Name), Own, Side.Own, 1e-4f);
			TestEqual(FString::Printf(TEXT("From the %s its own model does not hide it"), Side.Name), WallFade(100.f - Side.Model, 100.f, Own), 1.f);
			TestEqual(FString::Printf(TEXT("From the %s a wall 0.1 m past the model does"), Side.Name), WallFade(100.f - FMath::Max(Side.Own, .2f) - .11f, 100.f, Own), 0.f);
		}
		TestEqual(TEXT("A wall 0.3 m to the south of the light hides it"), WallFade(99.7f, 100.f, Ahead(Post, {0, -1, 0})), 0.f);
		TestEqual(TEXT("and one 0.3 m to the west"), WallFade(99.7f, 100.f, Ahead(Post, {-1, 0, 0})), 0.f);
		TestEqual(TEXT("From the north-east: where the way leaves the box, 0.47 m north"), Ahead(Post, {1, 1, 0}), .47f * UE_SQRT_2, 1e-4f);
		TestEqual(TEXT("From 45 degrees above: the same end of the box, a longer way"), Ahead(Post, {1, 0, 1}), .62f * UE_SQRT_2, 1e-4f);
		TestEqual(TEXT("No more than the most"), Ahead(FVector4f(9.f, 9.f, 9.f, 9.f), {1, 0, 0}), AheadMost);
		TestEqual(TEXT("the most is level, too"), Ahead(FVector4f(9.f, 9.f, 9.f, 9.f), {1, 0, 1}), AheadMost * UE_SQRT_2, 1e-4f);
		TestTrue(TEXT("No model: next to nothing"), Ahead(FVector4f(0.f, 0.f, 0.f, 0.f), {.3f, -.5f, .2f}) < .03f);
	}
	// Core and halo: a round light of 6 m at a quarter of its radius, where both still show, and at the middle.
	{
		FSettings Parts = With;
		const float Halo = HaloBase * FMath::Square(.75f), Core = FMath::Exp(-FMath::Square(.25f / CoreShare));
		TestEqual(TEXT("Both at 1"), LightAmount(.25f, 0.f, 1.f, Parts), Core + Halo, 1e-5f);
		Parts.CoreStrength = 2.f;
		TestEqual(TEXT("Core Strength 2: the core only"), LightAmount(.25f, 0.f, 1.f, Parts), 2.f * Core + Halo, 1e-5f);
		Parts.CoreStrength = 0.f;
		Parts.HaloStrength = 3.f;
		TestEqual(TEXT("Core Strength 0, Halo Strength 3: the halo only"), LightAmount(.25f, 0.f, 1.f, Parts), 3.f * Halo, 1e-5f);
		Parts = With;
		Parts.CoreSize = .5f;
		TestEqual(TEXT("Core Size 0.5: half as wide, the halo as it was"), LightAmount(.125f, 0.f, 1.f, Parts), Core + HaloBase * FMath::Square(.875f), 1e-5f);
		TestEqual(TEXT("and as bright in the middle"), LightAmount(0.f, 0.f, 1.f, Parts), LightAmount(0.f, 0.f, 1.f, With), 1e-6f);
		Parts = With;
		Parts.HaloSize = 2.f;
		TestEqual(TEXT("Halo Size 2: the core as wide, at half the share of a halo twice as wide"), LightAmount(.125f, 0.f, 1.f, Parts), Core + HaloBase * FMath::Square(.875f), 1e-5f);
	}
	TestEqual(TEXT("Objects out to ring 24 end 6.8 km away"), WallsEnd(24), 25.f * 192.f * UE_SQRT_2, .1f);
	TestEqual(TEXT("Night"), Darkness(0.f), 1.f);
	TestEqual(TEXT("Noon"), Darkness(.5f), 0.f);
	TestTrue(TEXT("A flame's level: the day's, the night's, and a straight line between"), DayGain(0.f, .4f) == .4f && DayGain(1.f, .4f) == 1.f && FMath::IsNearlyEqual(DayGain(.5f, .4f), .7f, 1e-6f));
	{
		FSettings ByDay;
		TestTrue(TEXT("By day a flame is drawn, another light not; at night both"), IsDrawn(true, 0.f, ByDay) && !IsDrawn(false, 0.f, ByDay) && IsDrawn(true, 1.f, ByDay) && IsDrawn(false, 1.f, ByDay));
		ByDay.DayStrength = 0.f;
		TestTrue(TEXT("Day Strength 0: no flame by day either"), !IsDrawn(true, 0.f, ByDay) && IsDrawn(true, .1f, ByDay));
	}

	// Distance dimming: from 2,000 m down to half at Far Dimming End, 8,000 m, and no further; a smooth step.
	TestEqual(TEXT("Before the start: nothing taken"), FarDim(1500.f, 2000.f, 8000.f, .5f), 1.f);
	TestEqual(TEXT("At the start"), FarDim(2000.f, 2000.f, 8000.f, .5f), 1.f);
	TestEqual(TEXT("A quarter of the way: a smooth step, 0.15625 of it"), FarDim(3500.f, 2000.f, 8000.f, .5f), 1.f - .5f * .15625f, 1e-5f);
	TestEqual(TEXT("Half way"), FarDim(5000.f, 2000.f, 8000.f, .5f), .75f, 1e-5f);
	TestEqual(TEXT("At the end: 1 - Far Dimming"), FarDim(8000.f, 2000.f, 8000.f, .5f), .5f, 1e-5f);
	TestEqual(TEXT("Past the end: it stays full"), FarDim(20000.f, 2000.f, 8000.f, .5f), .5f, 1e-5f);
	TestEqual(TEXT("Far Dimming 0: nothing taken"), FarDim(8000.f, 2000.f, 8000.f, 0.f), 1.f);
	TestEqual(TEXT("Far Dimming 1: gone at the end"), FarDim(8000.f, 2000.f, 8000.f, 1.f), 0.f, 1e-6f);
	TestEqual(TEXT("and past it"), FarDim(9000.f, 2000.f, 8000.f, 1.f), 0.f, 1e-6f);
	TestEqual(TEXT("Far Dimming 1 with the start at 0: nothing taken at the camera"), FarDim(0.f, 0.f, 8000.f, 1.f), 1.f);

	// An opening: full from in front, fading as the view turns edge-on, nothing from inside.
	TestEqual(TEXT("An opening from in front"), Facing(1.f), 1.f);
	TestEqual(TEXT("From the angle where it is full"), Facing(FaceFull), 1.f);
	TestEqual(TEXT("Half way to edge-on"), Facing(.5f * FaceFull), .5f, 1e-5f);
	TestEqual(TEXT("Edge-on"), Facing(0.f), 0.f);
	TestEqual(TEXT("From inside"), Facing(-.8f), 0.f);

	// Twinkle. Two flames 30 m apart, in Unreal units. With Twinkle Share 1 every flame twinkles, each by its own amount.
	const FVector One(-2034500., 3458200., 6600.), Two(-2037500., 3458900., 6650.);
	const FTwinkle Own = TwinkleOf(One, 1.f);
	float Low = MAX_flt, High = -MAX_flt, Apart = 0.f, Step = 0.f;
	for (int32 I = 0; I < 2000; ++I)
	{
		const float Seconds = I * .05f;
		TestEqual(TEXT("Twinkle 0: a flame's brightness does not change over time"), Flicker(One, Seconds, 0.f, 1.f), 0.f);
		TestEqual(TEXT("Twinkle Share 0: no flame twinkles"), Flicker(One, Seconds, .15f, 1.f, 0.f), 0.f);
		const float A = Flicker(One, Seconds, .15f, 1.f), B = Flicker(Two, Seconds, .15f, 1.f);
		Low = FMath::Min(Low, A);
		High = FMath::Max(High, A);
		Apart = FMath::Max(Apart, FMath::Abs(A - B));
		Step = FMath::Max(Step, FMath::Abs(A - Flicker(One, Seconds + 1.f / 60.f, .15f, 1.f)));
	}
	TestTrue(TEXT("Twinkle 0.15: a flame stays within its own share of 15% of its brightness"), Own.bOn && Low >= -.15f * Own.Amount - 1e-6f && High <= .15f * Own.Amount + 1e-6f);
	TestTrue(TEXT("and uses most of that range"), Low < -.1f * Own.Amount && High > .1f * Own.Amount);
	TestTrue(TEXT("No flame goes dark, even at the highest Twinkle"), 1.f + Flicker(One, 3.3f, -.5f, 1.f) > 0.f && 1.f - .5f > 0.f);
	TestTrue(TEXT("Two flames are out of step"), Apart > .05f);
	TestTrue(TEXT("It is slow: under a sixtieth of the brightness a frame"), Step < .016f);
	TestEqual(TEXT("Twinkle Speed 2 is the same curve twice as fast"), Flicker(One, 7.f, .15f, 2.f), Flicker(One, 14.f, .15f, 1.f), 1e-5f);
	// The spread, over 4,000 flames 7 to 9 m apart: which twinkle, how much and how fast is each one's own.
	{
		int32 On = 0, Total = 0, SameAsNext = 0;
		float LeastAmount = MAX_flt, MostAmount = 0.f, Slowest = MAX_flt, Fastest = 0.f;
		FTwinkle Before;
		for (int32 X = 0; X < 80; ++X)
			for (int32 Y = 0; Y < 50; ++Y)
			{
				const FVector Place(-2000000. - X * 730., 3400000. + Y * 910., 5000. + ((X * 7 + Y * 3) % 11) * 40.);
				const FTwinkle Each = TwinkleOf(Place, .4f);
				TestEqual(TEXT("Twinkle Share 1 takes every flame, 0 none"), TwinkleOf(Place, 1.f).bOn && !TwinkleOf(Place, 0.f).bOn, true);
				++Total;
				On += Each.bOn;
				LeastAmount = FMath::Min(LeastAmount, Each.Amount);
				MostAmount = FMath::Max(MostAmount, Each.Amount);
				Slowest = FMath::Min(Slowest, Each.Speed);
				Fastest = FMath::Max(Fastest, Each.Speed);
				SameAsNext += Y > 0 && FMath::Abs(Each.Speed - Before.Speed) < .02f && FMath::Abs(Each.Amount - Before.Amount) < .01f;
				Before = Each;
			}
		UE_LOG(LogTemp, Display, TEXT("FARLIGHTS twinkle: %d of %d flames at Twinkle Share 0.4; amount %.2f to %.2f, speed %.2f to %.2f; %d neighbors alike"), On, Total, LeastAmount, MostAmount, Slowest, Fastest, SameAsNext);
		TestTrue(TEXT("Twinkle Share 0.4: about four flames of ten twinkle"), On > .34 * Total && On < .46 * Total);
		TestTrue(TEXT("Each by 0.5 to 1 times Twinkle"), LeastAmount >= TwinkleLow && MostAmount <= 1.f && LeastAmount < .55f && MostAmount > .95f);
		TestTrue(TEXT("and at 0.6 to 1.6 times Twinkle Speed"), Slowest >= TwinkleSlow && Fastest <= TwinkleFast && Slowest < .7f && Fastest > 1.5f);
		TestTrue(TEXT("Neighbors are not in step: under one pair in a hundred has the same amount and speed"), SameAsNext < Total / 100);
	}

	// The twinkle comes in from the cut: the client's own flame, which the far light takes over from there, does not twinkle.
	TestTrue(TEXT("At its cut and nearer a flame does not twinkle"), TwinkleIn(100.f, 128.f, 2.f) == 0.f && TwinkleIn(128.f, 128.f, 2.f) == 0.f);
	TestTrue(TEXT("From twice the cut all of it; half way half"), TwinkleIn(256.f, 128.f, 2.f) == 1.f && TwinkleIn(5000.f, 128.f, 2.f) == 1.f && FMath::IsNearlyEqual(TwinkleIn(192.f, 128.f, 2.f), .5f, 1e-4f));
	// A light under Lowest Size is a pinpoint that only gets fainter. 960 pixels at a distance of the same length, half a pixel the least radius.
	auto Point = [](float Middle, float Across, float Away) { return Pin(Middle, Across, Away, 960.f, .5f, 1.f, .13f); };
	TestEqual(TEXT("A fire of 0.3 m is larger than that to 576 m: no more than the least"), Point(3.f, .3f, 570.f), Point(0.f, 0.f, 570.f));
	TestEqual(TEXT("four times as far it has a quarter of its brightness"), Point(3.f, .3f, 4.f * 576.f), .75f, 1e-3f);
	TestTrue(TEXT("and far out no less than the least"), Point(3.f, .3f, 18432.f) > .09f && Point(3.f, .3f, 18432.f) < .2f);
	for (const float Middle : {0.f, .02f, 3.f})
		for (const float Across : {0.f, .3f, 6.f})
		{
			bool bFalls = true;
			// Not before it is a pinpoint: a fire 6 m wide is one from 11.5 km on, as bright as in its middle.
			for (float D = Middle > .3f && Across > 1.f ? 12000.f : 600.f; D < 18432.f / 1.1f; D *= 1.1f) bFalls &= Point(Middle, Across, D * 1.1f) < Point(Middle, Across, D);
			TestTrue(FString::Printf(TEXT("A light %.2f bright and %.1f m wide gets fainter all the way to the far terrain's reach, and is not gone there"), Middle, Across), bFalls && Point(Middle, Across, 18432.f) > .09f);
		}
	TestTrue(TEXT("A street lamp has its pinpoint at its cut, 256 m"), Point(.02f, .1f, 256.f) > .12f);
	TestEqual(TEXT("No light counts for less than a lantern's glass"), Point(.02f, .001f, 3000.f), Point(.02f, PinSmall, 3000.f));
	// A pinpoint never starts brighter than the near light at its cut, and only gets fainter from there.
	auto From = [](float Middle, float Across, float Away, float Cut) { return Pin(Middle, Across, Away, 960.f, .5f, 1.f, .13f, Cut); };
	TestTrue(TEXT("A lamp dimmer than the least pinpoint starts at its own brightness at its cut"), From(.05f, .1f, 256.f, 256.f) <= .05f * 1.0001f && From(.05f, .1f, 256.f, 256.f) > .025f);
	{
		bool bFalls = true;
		for (float D = 256.f; D < 18432.f / 1.1f; D *= 1.1f) bFalls &= From(.05f, .1f, D * 1.1f, 256.f) < From(.05f, .1f, D, 256.f);
		TestTrue(TEXT("and gets fainter all the way, without going out"), bFalls && From(.05f, .1f, 18432.f, 256.f) > .02f);
	}
	TestEqual(TEXT("In a window with half the pixels a light under one has a quarter of its brightness at its cut, as the client's own"), Pin(3.f, .08f, 256.f, 720.f, .5f, 1.f, .13f, 256.f) * 4.f, Pin(3.f, .08f, 256.f, 1440.f, .5f, 1.f, .13f, 256.f), .02f);
	TestEqual(TEXT("A light brighter than that keeps the least far out"), From(3.f, .3f, 18432.f, 256.f), Point(3.f, .3f, 18432.f));
	TestEqual(TEXT("A wide faint glow is no pinpoint at its cut: it keeps the least too"), From(.05f, 1.4f, 9000.f, 128.f), Point(.05f, 1.4f, 9000.f));
	TestEqual(TEXT("and a light the client does not draw at its cut, so that it is seen"), From(.001f, .1f, 256.f, 256.f), Point(.001f, .1f, 256.f));

	// A flame's shape.
	TestTrue(TEXT("A flame is widest low down and slim at its tip"), FlameSlim(-1.f) == FlameLow && FlameSlim(1.f) == FlameTip && FlameSlim(-.5f) > FlameSlim(.5f));
	{
		// No edge: from its middle outward it never falls by more than a smooth hill of its size does.
		float Steepest = 0.f;
		for (const float Tall : {.3f, 1.f, 3.f})
			for (float Y = -4.f * FlameHalf(Tall); Y < 4.f * FlameHalf(Tall); Y += .01f * FlameHalf(Tall)) Steepest = FMath::Max(Steepest, FMath::Abs(FlameShape(.5f, Y + .01f * FlameHalf(Tall), Tall) - FlameShape(.5f, Y, Tall)) / .01f);
		TestTrue(FString::Printf(TEXT("A flame's core has no edge (%.2f)"), Steepest), Steepest < 1.f);
	}
	TestEqual(TEXT("A flame's core is 1 in its middle"), FlameShape(0.f, 0.f, 3.f), 1.f, 1e-6f);
	TestTrue(TEXT("A flame three times as high as wide: its core is still there two widths up, and gone as far to the side"), FlameShape(0.f, 2.f, 3.f) > .5f && FlameShape(2.f, 0.f, 3.f) < .05f);
	TestEqual(TEXT("A 1 m flame of intensity 100"), FlameBrightness(100.f, 1.f, 1.f), FlameGain, 1e-5f);
	TestEqual(TEXT("A small flame is dimmer, to a limit"), FlameBrightness(100.f, .1f, .1f), FlameGain * FlameSizeLow, 1e-5f);
	TestTrue(TEXT("A larger flame is brighter"), FlameBrightness(100.f, 2.f, 1.5f) > FlameBrightness(100.f, 1.f, 1.f));

	// The DAT pass's distance: a 2 x 2 square in the plane z = 0.
	const TArray<FVector3f> Square = {{0, 0, 0}, {2, 0, 0}, {2, 2, 0}, {0, 2, 0}};
	FVector3f Closest;
	TestEqual(TEXT("Over the square"), PersonalFarLightsReach::Distance({1, 1, 3}, Square, &Closest), 3.f, 1e-5f);
	TestTrue(TEXT("The closest point"), Closest.Equals({1, 1, 0}, 1e-4f));
	TestEqual(TEXT("Beside the square"), PersonalFarLightsReach::Distance({5, 1, 4}, Square), 5.f, 1e-5f);

	// The flame's rule on made-up emitters: a flame 2.8 m from its light, a spark that ends, smoke, and a second flame 5 m away.
	{
		using namespace PersonalFarLightsFlames;
		TArray<FEmitter> Emitters;
		FEmitter Fire;
		Fire.Birth = FVector3f(0.f, 0.f, 2.f);
		Fire.GlobalTravel = FVector3f(0.f, 0.f, 1.f);
		Fire.StartWidth = Fire.StartHeight = .4f;
		Fire.EndWidth = Fire.EndHeight = .2f;
		Fire.Color = FLinearColor(1.f, .5f, 0.f);
		Fire.bBright = Fire.bLasting = true;
		Fire.Reach = 128.f;
		Emitters.Add(Fire);
		FEmitter Smoke = Fire;
		Smoke.bBright = false;
		Smoke.GlobalTravel = FVector3f(0.f, 0.f, 9.f);
		Emitters.Add(Smoke);
		FEmitter Spark = Fire;
		Spark.bLasting = false;
		Spark.GlobalTravel = FVector3f(0.f, 0.f, 20.f);
		Emitters.Add(Spark);
		FEmitter Other = Fire;
		Other.Birth = FVector3f(5.f, 0.f, 2.f);
		Other.Reach = 64.f;
		Emitters.Add(Other);
		FFlame Flame;
		// The object stands at 10, 20, 30, turned a quarter about the vertical; its light is at -2, -2, 2.
		const FQuat4f Quarter(FVector3f::UpVector, UE_HALF_PI);
		if (TestTrue(TEXT("The object has a flame"), Place(Emitters, FVector3f(-2.f, -2.f, 2.f), FVector3f(10.f, 20.f, 30.f), Quarter, Flame)))
		{
			TestEqual(TEXT("One emitter: not the smoke, the spark or the far flame"), Flame.Emitters, 1);
			// Half the picture below the birth place: 30 + 2 - 0.2.
			TestTrue(TEXT("Its base is where the flame is born, not at the light"), Flame.Base.Equals(FVector3f(10.f, 20.f, 31.8f), 1e-4f));
			// 0.2 below, 1 m of travel, 0.1 above.
			TestEqual(TEXT("Its height: the travel and the picture"), Flame.Height, 1.3f, 1e-4f);
			TestEqual(TEXT("Its width: the picture's"), Flame.Width, .4f, 1e-4f);
			TestTrue(TEXT("Its color"), Flame.Color.Equals(FLinearColor(1.f, .5f, 0.f), 1e-4f));
			// Born at 32 m, gone at 33.
			TestTrue(TEXT("Its brightest point is over its birth place, inside its travel"), FMath::IsNearlyEqual(Flame.Core.X, 10.f, 1e-3f) && FMath::IsNearlyEqual(Flame.Core.Y, 20.f, 1e-3f) && Flame.Core.Z > 32.1f && Flame.Core.Z < 32.5f);
			auto CoreOf = [&](const FEmitter& Only)
			{
				FFlame Alone;
				Place(MakeArrayView(&Only, 1), FVector3f::ZeroVector, FVector3f::ZeroVector, FQuat4f::Identity, Alone);
				return Alone.Core;
			};
			FEmitter Even = Fire;
			Even.EndWidth = Even.EndHeight = .4f;
			TestEqual(TEXT("A picture of one size that moves 1 m: the emitter's middle"), CoreOf(Even).Z, 2.5f, .02f);
			Even.EndOpacity = .1f;
			TestTrue(TEXT("One that fades on its way: lower"), CoreOf(Even).Z < 2.4f && CoreOf(Even).Z > 2.f);
			Even.GlobalTravel = FVector3f::ZeroVector;
			TestTrue(TEXT("One that stays: the emitter's own place"), CoreOf(Even).Equals(FVector3f(0.f, 0.f, 2.f), 2e-3f));
			TestEqual(TEXT("Its cut distance"), Flame.Reach, 128.f);
		}
		Emitters[3].Birth = FVector3f(.5f, 0.f, 2.5f);
		if (TestTrue(TEXT("With the second flame half a meter away"), Place(Emitters, FVector3f(-2.f, -2.f, 2.f), FVector3f(10.f, 20.f, 30.f), Quarter, Flame)))
		{
			TestEqual(TEXT("Both are joined"), Flame.Emitters, 2);
			TestEqual(TEXT("The lowest base to the highest tip"), Flame.Height, 1.8f, 1e-4f);
		}
		TestFalse(TEXT("No emitters: no flame"), Place(TConstArrayView<FEmitter>(), FVector3f::ZeroVector, FVector3f::ZeroVector, FQuat4f::Identity, Flame));
	}
#if WITH_EDITOR
	const FString Pixel = PersonalFarLightsMaterial::PixelCode(), Vertex = PersonalFarLightsMaterial::VertexCode();
	TestTrue(TEXT("The shader has the numbers"), Pixel.Contains(TEXT("0.2000")) && !Pixel.Contains(TEXT("CORESHARE")) && !Vertex.Contains(TEXT("CORESHARE")) && !Pixel.Contains(TEXT("FLAMEENDS")) && !Vertex.Contains(TEXT("TWINKLESIZE")));
	TestTrue(TEXT("Only flames twinkle, and none of a kind with Kind Twinkle off: a lamp, a window and a room light stay steady"),
		Pixel.Contains(TEXT("TwinkleShare) * Flame * (1.0 - Steady)")) && Pixel.Contains(TEXT("float Flicker = Twinkle * TwinkleIn * Much * Picked *")) && Pixel.Contains(TEXT("(1.0 + Flicker)")));
	TestTrue(TEXT("The twinkle is the material's own, from the time, at each flame's speed"), Pixel.Contains(TEXT("Time * TwinkleSpeed * lerp(0.6000, 1.6000,")) && Vertex.Contains(TEXT("lerp(0.5000, 1.0,")));
	TestTrue(TEXT("The far dimming is a smooth step to Far Dimming End"), Pixel.Contains(TEXT("smoothstep(FarStart, max(FarEnd, FarStart + 1.0), Dist)")));
	TestTrue(TEXT("Room Light Halo widens an opening's halo only"), Vertex.Contains(TEXT("float Spread = Width * lerp(1.0, RoomHalo, Opening);")) && Vertex.Contains(TEXT("float HaloDrawn = max(HaloRadius * HaloGrow * Spread, 1.0e-4);")) && Vertex.Contains(TEXT("float CoreDrawn = CoreRadius * CoreGrow;")));
	const FString Carried = PersonalFarLightsMaterial::CarriedCode();
	TestTrue(TEXT("An opening shows by how it faces the camera"), Pixel.Contains(TEXT("LightAmount * Shown * Carried.w")) && Carried.Contains(TEXT("smoothstep(0.0, 0.2500, ")));
	for (const FString* Code : {&Pixel, &Vertex, &Carried})
		for (const TCHAR* Name : {TEXT("COREEDGE"), TEXT("FLAMEBODY"), TEXT("AHEAD"), TEXT("DEPTHSOFTMETERS"), TEXT("WALLFULL"), TEXT("WALLHIDDEN"), TEXT("FACEFULL")})
			TestFalse(FString::Printf(TEXT("No name left for %s"), Name), Code->Contains(Name, ESearchCase::CaseSensitive));
#endif
	return !HasAnyErrors();
}

/**
 * Rendered: a sprite behind a wall is hidden, one in front shows, one just behind the wall's plane fades, fog dims as the math
 * says; a flame is upright, brightest at its core's point at every size, and its core and halo change apart; the handoff is full
 * at the cut and nothing a band before; an opening shows from in front, not from inside or edge-on, with a halo as wide as Room
 * Light Halo; a light is not hidden by its own model, and is by a wall 0.3 m away, straight or at a slant, at 50 m and at 5 km.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsDrawnTest, "ACE.Personal.FarLights.Drawn", PersonalFarLightsTests::Flags)
bool FPersonalFarLightsDrawnTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsTests;
#if WITH_EDITOR
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer: the material itself is not checked"));
		return true;
	}
	constexpr int32 Size = 128;
	constexpr float FOV = 60.f;
	const TStrongObjectPtr<UMaterial> Material(PersonalFarLightsMaterial::Make(GetTransientPackage(), NAME_None));
	if (!TestNotNull(TEXT("The material is made"), Material.Get())) return false;
	if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
	if (!TestFalse(TEXT("It compiles"), Material->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform))) return false;

	const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).RequiresHitProxies(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
	auto* Actor = World->SpawnActor<AActor>();

	// A wall 50 m ahead that covers the left half of the picture. Opaque, so it writes the depth the sprites read.
	auto* Wall = NewObject<UProceduralMeshComponent>(Actor);
	Actor->SetRootComponent(Wall);
	Wall->RegisterComponent();
	const TArray<FVector> Corners = {{5000, -4000, -3000}, {5000, 0, -3000}, {5000, 0, 3000}, {5000, -4000, 3000}};
	Wall->CreateMeshSection(0, Corners, {0, 1, 2, 0, 2, 3, 2, 1, 0, 3, 2, 0}, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	auto* Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!TestTrue(TEXT("The wall's material is opaque"), Surface && Surface->GetBlendMode() == BLEND_Opaque)) return false;
	Wall->SetMaterial(0, Surface);

	// In meters, as the sprite list has them; the camera looks along +X, which is west.
	// Three openings low in the picture, 40 m ahead; their way out in the world's axes (east is -X here): toward the camera,
	// away from it, and across the view.
	struct FCase { const TCHAR* Name; FVector Place; float Shown; bool bOpening = false; FVector3f WayOut = FVector3f::UpVector; };
	const FCase Cases[] = {{TEXT("beside the wall"), {4000, 800, 0}, 1.f}, {TEXT("in front of the wall"), {4000, -900, -600}, 1.f},
		{TEXT("10 m behind the wall"), {6000, -1500, 900}, 0.f}, {TEXT("0.24 m behind the wall's plane"), {5024, -300, 800}, .5f}, {TEXT("0.3 m behind it"), {5030, -300, -700}, 0.f},
		{TEXT("an opening seen from outside"), {4000, -1800, -1800}, 1.f, true, {1, 0, 0}}, {TEXT("an opening seen from inside"), {4000, -600, -1800}, 0.f, true, {-1, 0, 0}},
		{TEXT("an opening seen edge-on"), {4000, 600, -1800}, 0.f, true, {0, 1, 0}}};
	TArray<FSprite> Sprites;
	for (const FCase& Case : Cases)
	{
		FSprite& Sprite = Sprites.AddDefaulted_GetRef();
		Sprite.Place = FVector(-Case.Place.X, Case.Place.Y, Case.Place.Z) / 100.;
		Sprite.Radius = 6.f;
		Sprite.Brightness = 1.f;
		if (Case.bOpening)
		{
			Sprite.Kind = EKind::Opening;
			Sprite.Normal = Case.WayOut;
		}
	}
	// A flame 4 m wide and 16 m high on the right, its base 9 m under the camera's height, 40 m ahead; its brightest point in the middle.
	const FVector FlameBase(4000., 1700., -900.), FlameCore = FlameBase + FVector(0., 0., 800.);
	{
		FSprite& Flame = Sprites.AddDefaulted_GetRef();
		Flame.Kind = EKind::Flame;
		Flame.Place = FVector(-FlameCore.X, FlameCore.Y, FlameCore.Z) / 100.;
		Flame.Width = 4.f;
		Flame.Height = 16.f;
		Flame.Radius = .5f * Flame.Width / CoreShare;
		Flame.Brightness = 1.f;
	}
	FMesh Made;
	MakeMesh(Sprites, FIntPoint(0, 0), 100.f, Made);
	auto* Lights = NewObject<UProceduralMeshComponent>(Actor);
	Lights->SetBoundsScale(8.f);
	Lights->RegisterComponent();
	Lights->CreateMeshSection(0, Made.Vertices, Made.Triangles, Made.Normals, Made.Corner, Made.Core, Made.Halo, Made.Fade, Made.Colors, Made.Tangents, false);
	auto* Instance = UMaterialInstanceDynamic::Create(Material.Get(), Actor);
	Lights->SetMaterial(0, Instance);
	FSettings With = TrialSettings();
	// No enlarging: the sprites are 600 units wide on purpose.
	With.LowestPixels = .01f;
	const float ObjectsEnd = WallsEnd(24);
	SetParameters(*Instance, With, 1.f, 100.f, ObjectsEnd);

	auto* Target = NewObject<UTextureRenderTarget2D>(Actor);
	Target->InitCustomFormat(Size, Size, PF_FloatRGBA, true);
	auto* Capture = NewObject<USceneCaptureComponent2D>(Actor);
	Capture->TextureTarget = Target;
	Capture->FOVAngle = FOV;
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->CaptureSource = SCS_SceneColorHDR;
	for (auto Off : {&FEngineShowFlags::SetEyeAdaptation, &FEngineShowFlags::SetAtmosphere, &FEngineShowFlags::SetFog, &FEngineShowFlags::SetAmbientOcclusion,
		&FEngineShowFlags::SetBloom, &FEngineShowFlags::SetAntiAliasing, &FEngineShowFlags::SetTemporalAA, &FEngineShowFlags::SetMotionBlur, &FEngineShowFlags::SetDepthOfField})
		(Capture->ShowFlags.*Off)(false);
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->ShowOnlyComponents.Add(Wall);
	Capture->ShowOnlyComponents.Add(Lights);
	Capture->RegisterComponent();
	Capture->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	auto* Collection = LoadObject<UMaterialParameterCollection>(nullptr, PersonalSkyVisibility::FogValuesPath);
	auto* FogValues = Collection ? World->GetParameterCollectionInstance(Collection) : nullptr;
	if (!TestNotNull(TEXT("The client's fog values"), FogValues)) return false;
	auto SetFog = [&](float Start, float End)
	{
		FogValues->SetScalarParameterValue(TEXT("FogStart"), Start);
		FogValues->SetScalarParameterValue(TEXT("FogEnd"), End);
		FogValues->SetScalarParameterValue(TEXT("FogAmount"), 1.f);
	};
	auto Shot = [&]()
	{
		TArray<FLinearColor> Colors;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
			World->SendAllEndOfFrameUpdates();
			Capture->CaptureScene();
			FlushRenderingCommands();
			Target->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Colors, FReadSurfaceDataFlags(RCM_MinMax));
		}
		return Colors;
	};
	const double Tangent = FMath::Tan(FMath::DegreesToRadians(FOV / 2.));
	auto Column = [&](const FVector& Place) { return (.5 + .5 * Place.Y / Place.X / Tangent) * Size; };
	auto Row = [&](const FVector& Place) { return (.5 - .5 * Place.Z / Place.X / Tangent) * Size; };
	// The brightest pixel within 3 of where the light is in the picture.
	auto Peak = [&](const TArray<FLinearColor>& Picture, const FVector& Place)
	{
		const int32 PX = FMath::FloorToInt32(Column(Place)), PY = FMath::FloorToInt32(Row(Place));
		float Most = 0.f;
		for (int32 Y = FMath::Max(PY - 3, 0); Y <= FMath::Min(PY + 3, Size - 1); ++Y)
			for (int32 X = FMath::Max(PX - 3, 0); X <= FMath::Min(PX + 3, Size - 1); ++X) Most = FMath::Max(Most, Picture[Y * Size + X].G);
		return Most;
	};
	struct FFog { const TCHAR* Name; float Start, End; };
	for (const FFog& Fog : {FFog{TEXT("clear"), 9.e6f, 1.e7f}, FFog{TEXT("fog"), 0.f, 8000.f}})
	{
		SetFog(Fog.Start, Fog.End);
		const TArray<FLinearColor> Picture = Shot();
		// Asked again here: a compile error is only known once the material is drawn.
		if (!TestFalse(TEXT("The material has no compile error"), Material->IsCompilingOrHadCompileError(GMaxRHIShaderPlatform))) return false;
		if (!TestEqual(TEXT("The picture has every pixel"), Picture.Num(), Size * Size)) return false;
		for (const FCase& Case : Cases)
		{
			const float FogShare = PersonalSkyVisibility::Fog(float(Case.Place.Size()), Fog.Start, Fog.End, 1.f);
			const float Right = LightAmount(0.f, FogShare, 1.f, With) * Case.Shown, Seen = Peak(Picture, Case.Place);
			UE_LOG(LogTemp, Display, TEXT("FARLIGHTS DRAWN %s, %s: brightest pixel %.3f, the math %.3f"), Fog.Name, Case.Name, Seen, Right);
			// The brightest pixel's middle is up to 0.7 pixels from the light's: 5% under the peak at this core size.
			TestEqual(FString::Printf(TEXT("%s, %s"), Fog.Name, Case.Name), Seen, Right, FMath::Max(.12f * LightAmount(0.f, FogShare, 1.f, With), .02f));
		}
	}
	// The flame, in clear air: the pixels over a third of its brightest, right of the round lights.
	SetFog(9.e6f, 1.e7f);
	{
		const TArray<FLinearColor> Picture = Shot();
		const int32 From = FMath::FloorToInt32(Column(FVector(4000., 1250., 0.)));
		float Most = 0.f;
		for (int32 Y = 0; Y < Size; ++Y)
			for (int32 X = From; X < Size; ++X) Most = FMath::Max(Most, Picture[Y * Size + X].G);
		int32 Left = Size, Right = -1, Top = Size, Bottom = -1;
		for (int32 Y = 0; Y < Size; ++Y)
			for (int32 X = From; X < Size; ++X)
				if (Picture[Y * Size + X].G > Most / 3.f)
				{
					Left = FMath::Min(Left, X);
					Right = FMath::Max(Right, X);
					Top = FMath::Min(Top, Y);
					Bottom = FMath::Max(Bottom, Y);
				}
		const double BaseRow = Row(FlameBase), TipRow = Row(FlameBase + FVector(0., 0., 1600.)), Middle = Column(FlameBase);
		UE_LOG(LogTemp, Display, TEXT("FARLIGHTS DRAWN flame: brightest %.3f; lit columns %d to %d (middle %.1f), rows %d to %d (tip %.1f, base %.1f)"), Most, Left, Right, Middle, Top, Bottom, TipRow, BaseRow);
		// Its core is 1 with the halo's 0.15 on top, as a round light's.
		TestEqual(TEXT("The flame's brightest pixel"), Most, 1.15f, .15f);
		if (TestTrue(TEXT("The flame is drawn"), Right >= Left && Bottom >= Top))
		{
			const int32 Wide = Right - Left + 1, High = Bottom - Top + 1;
			// It fades evenly toward both ends, with no edge: a third of its brightest is a good way inside them.
			TestTrue(TEXT("The flame is upright: clearly higher than wide"), High > 1.4 * Wide);
			// A row is 36 cm here; the soft ends reach under a meter past the base and the tip of this 16 m flame.
			TestTrue(TEXT("It ends at its base: nothing bright below it"), Bottom <= BaseRow + 2.5);
			TestTrue(TEXT("and ends at its tip"), Top >= TipRow - 2.5);
			TestTrue(TEXT("It fills the middle of its height"), High > .4 * (BaseRow - TipRow));
			TestTrue(TEXT("Its middle is over its base"), FMath::Abs(.5 * (Left + Right + 1) - Middle) < 2.);
		}
		// The core and the halo, each by its own strength and size. The brightest pixel stays on the flame's brightest point.
		const int32 CoreX = FMath::FloorToInt32(Column(FlameCore)), CoreY = FMath::FloorToInt32(Row(FlameCore));
		struct FPart { const TCHAR* Name; float Size, CoreStrength, CoreSize, HaloStrength, HaloSize, Middle; };
		// In the middle the core gives 0.4, the halo the flame's shape 0.6 and the glow 0.15.
		for (const FPart& Part : {FPart{TEXT("all at 1"), 1.f, 1.f, 1.f, 1.f, 1.f, 1.15f}, FPart{TEXT("Light Size 0.5"), .5f, 1.f, 1.f, 1.f, 1.f, 1.15f}, FPart{TEXT("Light Size 1.5"), 1.5f, 1.f, 1.f, 1.f, 1.f, 1.15f},
			FPart{TEXT("Core Size 0.5"), 1.f, 1.f, .5f, 1.f, 1.f, 1.15f}, FPart{TEXT("Halo Size 0.5"), 1.f, 1.f, 1.f, 1.f, .5f, 1.15f}, FPart{TEXT("Core Strength 3"), 1.f, 3.f, 1.f, 1.f, 1.f, 1.95f},
			FPart{TEXT("Halo Strength 0"), 1.f, 1.f, 1.f, 0.f, 1.f, .4f}, FPart{TEXT("Core Strength 0"), 1.f, 0.f, 1.f, 1.f, 1.f, .75f}})
		{
			FSettings Own = With;
			Own.Size = Part.Size;
			Own.CoreStrength = Part.CoreStrength;
			Own.CoreSize = Part.CoreSize;
			Own.HaloStrength = Part.HaloStrength;
			Own.HaloSize = Part.HaloSize;
			SetParameters(*Instance, Own, 1.f, 100.f, ObjectsEnd);
			const TArray<FLinearColor> Drawn = Shot();
			FIntPoint Where(0, 0);
			float Brightest = -1.f;
			for (int32 Y = 0; Y < Size; ++Y)
				for (int32 X = From; X < Size; ++X)
					if (Drawn[Y * Size + X].G > Brightest)
					{
						Brightest = Drawn[Y * Size + X].G;
						Where = FIntPoint(X, Y);
					}
			const float Center = Drawn[CoreY * Size + CoreX].G, Above = Drawn[(CoreY - 14) * Size + CoreX].G;
			UE_LOG(LogTemp, Display, TEXT("FARLIGHTS DRAWN flame, %s: %.3f in the middle, %.3f 5 m above; brightest %.3f at %d %d, the point at %d %d"), Part.Name, Center, Above, Brightest, Where.X, Where.Y, CoreX, CoreY);
			TestEqual(FString::Printf(TEXT("%s: the flame's middle"), Part.Name), Center, Part.Middle, .08f * Part.Middle);
			// Without the core the flame's shape is as bright all along its height.
			if (Part.CoreStrength > 0.f) TestTrue(FString::Printf(TEXT("%s: the brightest pixel is the flame's brightest point"), Part.Name), FMath::Abs(Where.X - CoreX) <= 1 && FMath::Abs(Where.Y - CoreY) <= 1);
			// 5 m above the middle: the core has the flame's shape, 2 m to the side and 8 m up and down, so it is still there unless
			// it is half as large; the halo is round, and only its soft part reaches this far.
			if (Part.HaloSize == 1.f && Part.Size == 1.f)
				TestEqual(FString::Printf(TEXT("%s: above it the core's flame and the soft halo"), Part.Name), Above, Amount(0.f, 5.f, 2.f * Part.CoreSize, 10.f, Part.CoreStrength, Part.HaloStrength, 4.f), .05f);
			// The halo alone is round: as bright 4 m to the side as 4 m above.
			if (Part.CoreStrength == 0.f)
			{
				// Where a pixel's middle is on the flame's upright sheet, in meters from its brightest point: the sheet faces the camera about the vertical only.
				auto OnFlame = [&](int32 X, int32 Y)
				{
					const FVector Ray(1., ((X + .5) / Size - .5) * 2. * Tangent, -((Y + .5) / Size - .5) * 2. * Tangent);
					const FVector Facing = FVector(FlameCore.X, FlameCore.Y, 0.).GetSafeNormal(), Across(-Facing.Y, Facing.X, 0.);
					const FVector Hit = Ray * (FVector::DotProduct(FlameCore, Facing) / FVector::DotProduct(Ray, Facing)) - FlameCore;
					return FVector2f(float(FVector::DotProduct(Hit, Across)), float(Hit.Z)) / 100.f;
				};
				const FVector2f Beside = OnFlame(CoreX + 11, CoreY), Up = OnFlame(CoreX, CoreY - 11);
				const float Side = Drawn[CoreY * Size + CoreX + 11].G, Over = Drawn[(CoreY - 11) * Size + CoreX].G;
				// A round halo is one function of the distance from the middle: the same math to the side and above.
				const float SideMath = Amount(Beside.Size(), 0.f, 2.f, 10.f, 0.f, 1.f, 4.f), OverMath = Amount(Up.Size(), 0.f, 2.f, 10.f, 0.f, 1.f, 4.f);
				UE_LOG(LogTemp, Display, TEXT("FARLIGHTS DRAWN flame's halo alone: %.3f at %.2f m to the side (round math %.3f), %.3f at %.2f m above (round math %.3f)"), Side, Beside.Size(), SideMath, Over, Up.Size(), OverMath);
				TestEqual(TEXT("A flame's halo is round: to the side as bright as a round halo at that distance"), Side, SideMath, .012f);
				TestEqual(TEXT("and above it too"), Over, OverMath, .012f);
				TestTrue(TEXT("Both well inside the halo"), SideMath > .04f && OverMath > .04f);
			}
		}
		SetParameters(*Instance, With, 1.f, 100.f, ObjectsEnd);
		// A round light for the same measure.
		const int32 PX = FMath::FloorToInt32(Column(Cases[0].Place)), PY = FMath::FloorToInt32(Row(Cases[0].Place));
		int32 RoundWide = 0, RoundHigh = 0;
		const float RoundPeak = Peak(Picture, Cases[0].Place);
		for (int32 D = -12; D <= 12; ++D)
		{
			RoundWide += Picture[PY * Size + PX + D].G > RoundPeak / 3.f;
			RoundHigh += Picture[(PY + D) * Size + PX].G > RoundPeak / 3.f;
		}
		TestTrue(TEXT("A light with no flame is round"), RoundWide > 2 && FMath::Abs(RoundWide - RoundHigh) <= 1);
	}
	// Distance dimming, with its end just before the lights: all of it there, and with Far Dimming 1 the light is gone.
	With.FarDimming = .5f;
	With.FarDimmingStart = 0.f;
	With.FarDimmingEnd = 40.f;
	SetParameters(*Instance, With, 1.f, 100.f, ObjectsEnd);
	{
		const TArray<FLinearColor> Picture = Shot();
		TestEqual(TEXT("Far Dimming 0.5 past Far Dimming End: half the light"), Peak(Picture, Cases[0].Place), .5f * 1.15f, .07f);
	}
	With.FarDimming = 1.f;
	SetParameters(*Instance, With, 1.f, 100.f, ObjectsEnd);
	{
		const TArray<FLinearColor> Picture = Shot();
		TestEqual(TEXT("Far Dimming 1 past Far Dimming End: gone"), Peak(Picture, Cases[0].Place), 0.f, .005f);
	}
	With.FarDimmingEnd = 81.6f;
	SetParameters(*Instance, With, 1.f, 100.f, ObjectsEnd);
	{
		// The light is 40.8 m away: half way, where a smooth step takes half.
		const TArray<FLinearColor> Picture = Shot();
		TestEqual(TEXT("Far Dimming 1 half way to its end: half the light"), Peak(Picture, Cases[0].Place), .5f * 1.15f, .07f);
	}
	With.FarDimming = 0.f;
	// Room Light Halo: the opening's halo is wider, its middle as bright.
	{
		const FVector& Seen = Cases[5].Place;
		auto Beside = [&](const TArray<FLinearColor>& Picture) { return Picture[FMath::FloorToInt32(Row(Seen)) * Size + FMath::FloorToInt32(Column(Seen)) - 11].G; };
		SetParameters(*Instance, With, 1.f, 100.f, ObjectsEnd);
		const TArray<FLinearColor> Plain = Shot();
		With.RoomHalo = 2.f;
		SetParameters(*Instance, With, 1.f, 100.f, ObjectsEnd);
		const TArray<FLinearColor> Wide = Shot();
		With.RoomHalo = 1.f;
		UE_LOG(LogTemp, Display, TEXT("FARLIGHTS DRAWN halo: middle %.3f and %.3f, 11 pixels beside it %.4f and %.4f"), Peak(Plain, Seen), Peak(Wide, Seen), Beside(Plain), Beside(Wide));
		TestEqual(TEXT("Room Light Halo 2: the middle is as bright"), Peak(Wide, Seen), Peak(Plain, Seen), .05f);
		TestTrue(TEXT("and the halo is wider"), Beside(Wide) > Beside(Plain) + .02f);
		TestEqual(TEXT("A round light outdoors is as it was"), Peak(Wide, Cases[0].Place), Peak(Plain, Cases[0].Place), .01f);
	}
	// The fades and the light's own model, each on a light of its own in the picture's middle.
	{
		auto* Only = NewObject<UProceduralMeshComponent>(Actor);
		Only->SetBoundsScale(8.f);
		Only->RegisterComponent();
		Capture->ShowOnlyComponents.Remove(Lights);
		Capture->ShowOnlyComponents.Add(Only);
		Wall->ClearAllMeshSections();
		auto Draw = [&](const FSprite& Sprite)
		{
			TArray<FSprite> Some = {Sprite};
			// Two unlit ones beside it: a mesh of one point has no size and is not drawn.
			for (const double Side : {-10., 10.}) Some.AddDefaulted_GetRef().Place = Sprite.Place + FVector(Side, Side, Side);
			FMesh Quad;
			MakeMesh(Some, FIntPoint(0, 0), 100.f, Quad);
			Only->CreateMeshSection(0, Quad.Vertices, Quad.Triangles, Quad.Normals, Quad.Corner, Quad.Core, Quad.Halo, Quad.Fade, Quad.Colors, Quad.Tangents, false);
			Only->SetMaterial(0, Instance);
			float Most = 0.f;
			for (const FLinearColor& Pixel : Shot()) Most = FMath::Max(Most, Pixel.G);
			return Most;
		};
		FSprite One;
		One.Radius = 6.f;
		One.Brightness = 1.f;
		// The camera looks along +X, which is west. A flame cut at 50 m; and a room light 1,000 m away, inside the far rooms' end.
		struct FFade { const TCHAR* Name; float Away, Start, End, Shown; };
		for (const FFade& Fade : {FFade{TEXT("at the cut"), 50.f, 40.f, 50.f, 1.f}, FFade{TEXT("half a band before it"), 45.f, 40.f, 50.f, .5f}, FFade{TEXT("a band before it"), 40.f, 40.f, 50.f, 0.f},
			FFade{TEXT("a room light in the far rooms' reach"), 1000.f, 1228.8f, 1536.f, 0.f}, FFade{TEXT("a room light past it"), 1536.f, 1228.8f, 1536.f, 1.f}})
		{
			Capture->FOVAngle = float(FMath::RadiansToDegrees(2. * FMath::Atan(10. / Fade.Away)));
			One.Place = FVector(-Fade.Away, 0., 0.);
			One.FadeStart = Fade.Start;
			One.FadeEnd = Fade.End;
			const float Seen = Draw(One);
			UE_LOG(LogTemp, Display, TEXT("FARLIGHTS DRAWN fade, %s: %.3f"), Fade.Name, Seen);
			TestEqual(FString::Printf(TEXT("Handoff, %s"), Fade.Name), Seen, 1.15f * Fade.Shown, .06f);
		}
		// Its own model: a block that reaches 0.6 m to the east, 0.1 m to the west, 0.42 m to the north and 0.15 m to the south of
		// the light; seen from each side at 50 m. East is -X.
		One.Place = FVector::ZeroVector;
		One.FadeStart = One.FadeEnd = 0.f;
		const FVector4f Reach(.6f, .1f, .42f, .15f), NoModel(0.f, 0.f, 0.f, 0.f);
		const FVector Low(-60., -15., -60.), High(10., 42., 60.);
		TArray<FVector> Block;
		for (int32 I = 0; I < 8; ++I) Block.Add(FVector(I & 1 ? High.X : Low.X, I & 2 ? High.Y : Low.Y, I & 4 ? High.Z : Low.Z));
		TArray<int32> Faces;
		for (const FIntVector4& Face : {FIntVector4(0, 1, 3, 2), FIntVector4(4, 5, 7, 6), FIntVector4(0, 1, 5, 4), FIntVector4(2, 3, 7, 6), FIntVector4(0, 2, 6, 4), FIntVector4(1, 3, 7, 5)})
			Faces.Append({Face.X, Face.Y, Face.Z, Face.X, Face.Z, Face.W, Face.Z, Face.Y, Face.X, Face.W, Face.Z, Face.X});
		Capture->FOVAngle = float(FMath::RadiansToDegrees(2. * FMath::Atan(5. / 50.)));
		struct FSide { const TCHAR* Name; FVector Out; bool bWall, bDarkBefore; };
		for (const FSide& Side : {FSide{TEXT("east"), {-1, 0, 0}, false, true}, FSide{TEXT("west"), {1, 0, 0}, true, false}, FSide{TEXT("north"), {0, 1, 0}, false, true}, FSide{TEXT("south"), {0, -1, 0}, true, false}})
		{
			Capture->SetWorldLocationAndRotation(Side.Out * 5000., (-Side.Out).Rotation());
			Wall->CreateMeshSection(0, Block, Faces, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			Wall->SetMaterial(0, Surface);
			One.Sides = Reach;
			const float Seen = Draw(One);
			One.Sides = NoModel;
			const float Before = Draw(One);
			// A wall 0.3 m from the light on that side, in front of the block.
			const FVector Across = FVector::CrossProduct(Side.Out, FVector::UpVector) * 4000., Up(0., 0., 4000.), At = Side.Out * 30.;
			Wall->CreateMeshSection(1, {At - Across - Up, At + Across - Up, At + Across + Up, At - Across + Up}, {0, 1, 2, 0, 2, 3, 2, 1, 0, 3, 2, 0}, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			Wall->SetMaterial(1, Surface);
			One.Sides = Reach;
			const float Walled = Draw(One);
			Wall->ClearMeshSection(1);
			UE_LOG(LogTemp, Display, TEXT("FARLIGHTS DRAWN own model from the %s: %.3f (%.3f without the allowance), behind a wall 0.3 m away %.4f"), Side.Name, Seen, Before, Walled);
			TestEqual(FString::Printf(TEXT("From the %s its own model does not hide the light"), Side.Name), Seen, 1.15f, .08f);
			if (Side.bDarkBefore) TestEqual(FString::Printf(TEXT("From the %s it would without the allowance"), Side.Name), Before, 0.f, .005f);
			if (Side.bWall) TestEqual(FString::Printf(TEXT("From the %s a wall 0.3 m away hides it"), Side.Name), Walled, 0.f, .005f);
		}
		Wall->ClearAllMeshSections();
		Capture->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		Capture->FOVAngle = FOV;
		Capture->ShowOnlyComponents.Remove(Only);
		Capture->ShowOnlyComponents.Add(Lights);
	}
	// A wall at 50 m and at 5 km, straight and at 45 degrees; the light 0.3 m behind it and 0.3 m before it, in the picture's middle.
	{
		auto* Only = NewObject<UProceduralMeshComponent>(Actor);
		Only->SetBoundsScale(8.f);
		Only->RegisterComponent();
		Capture->ShowOnlyComponents.Remove(Lights);
		Capture->ShowOnlyComponents.Add(Only);
		for (const float Far : {5000.f, 500000.f})
			for (const bool bSlant : {false, true})
			{
				// 40 m to each side of the middle; the view is 40 m wide there.
				const double Back = bSlant ? 4000. : 0.;
				Wall->CreateMeshSection(0, {{Far - Back, -4000, -4000}, {Far + Back, 4000, -4000}, {Far + Back, 4000, 4000}, {Far - Back, -4000, 4000}}, {0, 1, 2, 0, 2, 3, 2, 1, 0, 3, 2, 0}, TArray<FVector>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
				Wall->SetMaterial(0, Surface);
				Capture->FOVAngle = float(FMath::RadiansToDegrees(2. * FMath::Atan(2000. / Far)));
				const FVector Out = bSlant ? FVector(-1., 1., 0.).GetSafeNormal() : FVector(-1., 0., 0.);
				float Seen[2];
				for (const bool bBehind : {true, false})
				{
					TArray<FSprite> One;
					One.AddDefaulted_GetRef().Place = (FVector(Far, 0., 0.) + Out * (bBehind ? -30. : 30.)) * FVector(-.01, .01, .01);
					One[0].Radius = 6.f;
					One[0].Brightness = 1.f;
					// Two unlit ones beside it: a mesh of one point has no size and is not drawn.
					for (const double Side : {-10., 10.}) One.AddDefaulted_GetRef().Place = One[0].Place + FVector(0., Side, Side);
					FMesh Quad;
					MakeMesh(One, FIntPoint(0, 0), 100.f, Quad);
					Only->CreateMeshSection(0, Quad.Vertices, Quad.Triangles, Quad.Normals, Quad.Corner, Quad.Core, Quad.Halo, Quad.Fade, Quad.Colors, Quad.Tangents, false);
					Only->SetMaterial(0, Instance);
					const TArray<FLinearColor> Picture = Shot();
					Seen[bBehind] = 0.f;
					for (const FLinearColor& Pixel : Picture) Seen[bBehind] = FMath::Max(Seen[bBehind], Pixel.G);
				}
				const FString What = FString::Printf(TEXT("%s wall at %.0f m"), bSlant ? TEXT("a slanted") : TEXT("a straight"), Far / 100.f);
				UE_LOG(LogTemp, Display, TEXT("FARLIGHTS DRAWN %s: 0.3 m behind %.4f, 0.3 m before %.3f"), *What, Seen[1], Seen[0]);
				TestEqual(TEXT("A light 0.3 m behind ") + What + TEXT(" is hidden"), Seen[1], 0.f, .005f);
				TestTrue(TEXT("and one 0.3 m before it shows"), Seen[0] > .4f);
			}
		Capture->ShowOnlyComponents.Remove(Only);
		Capture->ShowOnlyComponents.Add(Lights);
		Capture->FOVAngle = FOV;
	}
	// By day (night 0): a flame at Day Strength, its halo at Day Halo under that; a round light and an opening not at all.
	{
		SetFog(9.e6f, 1.e7f);
		const FVector Lamp = Cases[0].Place, Opening = Cases[5].Place;
		// The core's and the halo's share of the flame's middle are seen apart: one with the other's strength at 0.
		auto Flame = [&](float Night, float DayStrength, float DayHalo, bool bCore, bool bHalo, float* OutLamp = nullptr, float* OutOpening = nullptr, float* OutMost = nullptr)
		{
			FSettings Own = With;
			Own.Twinkle = 0.f;
			Own.DayStrength = DayStrength;
			Own.DayHalo = DayHalo;
			// A room light has a day level of its own; none in the pictures with no flame by day.
			Own.RoomDay = DayStrength > 0.f ? .3f : 0.f;
			Own.CoreStrength = bCore ? 1.f : 0.f;
			Own.HaloStrength = bHalo ? 1.f : 0.f;
			SetParameters(*Instance, Own, Night, 100.f, ObjectsEnd);
			const TArray<FLinearColor> Picture = Shot();
			if (OutLamp) *OutLamp = Peak(Picture, Lamp);
			if (OutOpening) *OutOpening = Peak(Picture, Opening);
			if (OutMost)
			{
				*OutMost = 0.f;
				for (const FLinearColor& Pixel : Picture) *OutMost = FMath::Max(*OutMost, Pixel.G);
			}
			return Peak(Picture, FlameCore);
		};
		float LampNight = 0.f, OpeningNight = 0.f, LampDay = 0.f, OpeningDay = 0.f, Most = 0.f;
		const float Core = Flame(1.f, 1.f, .5f, true, false, &LampNight, &OpeningNight), Halo = Flame(1.f, 1.f, .5f, false, true);
		TestTrue(TEXT("At night all three show"), Core > .05f && Halo > .05f && LampNight > .05f && OpeningNight > .05f);
		TestEqual(TEXT("By day at Day Strength 1 a flame's core is the night's"), Flame(0.f, 1.f, .5f, true, false, &LampDay, &OpeningDay), Core, .01f * Core);
		TestEqual(TEXT("A light with no flame is off by day"), LampDay, 0.f, .005f);
		TestEqual(TEXT("and a room light at its opening is at Room Light Day"), OpeningDay, .3f * OpeningNight, .01f * OpeningNight + .002f);
		TestEqual(TEXT("Its halo is at Day Halo"), Flame(0.f, 1.f, .5f, false, true), .5f * Halo, .01f * Halo);
		TestEqual(TEXT("Day Strength 0.6: the core at 0.6"), Flame(0.f, .6f, .5f, true, false), .6f * Core, .01f * Core);
		TestEqual(TEXT("and the halo at 0.6 times Day Halo"), Flame(0.f, .6f, .5f, false, true), .3f * Halo, .01f * Halo);
		TestEqual(TEXT("Half way at dusk: the core between the two"), Flame(.5f, .6f, .5f, true, false, &LampDay), .8f * Core, .01f * Core);
		TestEqual(TEXT("and a light with no flame at half"), LampDay, .5f * LampNight, .01f * LampNight + .002f);
		TestEqual(TEXT("At 1 and 1 day is as night"), Flame(0.f, 1.f, 1.f, true, true), Flame(1.f, 1.f, 1.f, true, true), .01f * (Core + Halo));
		Flame(0.f, 0.f, .5f, true, true, nullptr, nullptr, &Most);
		TestEqual(TEXT("Day Strength 0: by day the picture is black"), Most, 0.f, .005f);
	}
#else
	AddInfo(TEXT("Not an editor build: the material is not made here"));
#endif
	return !HasAnyErrors();
}

/**
 * The flames against the client's own: each lit object outdoors is made as the landblock actor makes it
 * (AACERegionSceneryActor::InitializeFromSetup at the stab's frame) and the places of the particle components its script
 * component creates are read. The sprite the far lights make for it has to stand there.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsFlameTest, "ACE.Personal.FarLights.Flame", PersonalFarLightsTests::Flags)
bool FPersonalFarLightsFlameTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsTests;
	auto Note = [&](const FString& Text) { UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;
	TArray<PersonalFarLightsReach::FLightWay> Ways;
	if (!TestTrue(TEXT("The DAT pass runs"), PersonalFarLightsReach::Run(Cell, Portal, Ways))) return false;
	PersonalWorldIndex::FIndex Pack;
	if (!TestTrue(TEXT("The pack's index is made"), PersonalWorldIndex::Build(Cell, Portal, Pack))) return false;
	const TMap<uint64, FFact> Facts = FactsOf(Ways);
	FIndex Index;
	MakeIndex(TArray<FLight>(Pack.Lights), &Facts, Index);
	// Every outdoor light of the world, by its key.
	TMap<uint64, const PersonalFarLightsReach::FLightWay*> Mine;
	for (const auto& Way : Ways) if (Way.Way == PersonalFarLightsReach::EWay::Outdoor || Way.bInside) Mine.Add(PersonalFarLightsReach::Key(Way.Landblock, Way.Place, Way.Color), &Way);

	auto* Batched = IConsoleManager::Get().FindConsoleVariable(TEXT("ace.Particles.Batched"));
	const int32 SavedBatched = Batched->GetInt();
	Batched->Set(1, ECVF_SetByCode);
	ON_SCOPE_EXIT { Batched->Set(SavedBatched, ECVF_SetByCode); };
	FGameWorld F;
	auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
	if (!TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(Directory))) return false;

	TMap<uint32, TPair<bool, TArray<FACEDatLightInfo>>> Setups;
	auto* Pool = F.World->GetSubsystem<UACEEffectLightSubsystem>();
	int32 Fixtures = 0, FixturesLit = 0, FixturesMine = 0, FixturesWrong = 0;
	TSet<uint32> CoreNoted;
	TArray<float> ToLight, Level, CoreLevel, CoreOver;
	int32 Objects = 0, Missing = 0, Outside = 0, Near = 0, Inside = 0;
	float LampLevel = -1.f, BrazierLevel = -1.f, BrazierToLight = -1.f;
	for (int32 Block = 0; Block < 255 * 255; ++Block)
	{
		const uint16 Landblock = uint16(((Block / 255) << 8) | (Block % 255));
		FACEDatLandblockInfo Info;
		if (!ReadDat(Cell, (uint32(Landblock) << 16) | 0xFFFEu, Info, &ACEDatUnpack::UnpackLandblockInfo)) continue;
		for (const FACEDatLandblockStab& Stab : Info.Objects)
		{
			if ((Stab.Id >> 24) != 2) continue;
			auto* Setup = Setups.Find(Stab.Id);
			if (!Setup)
			{
				Setup = &Setups.Add(Stab.Id);
				Setup->Key = false;
				FACEDatSetupModel Model;
				if (ReadDat(Portal, Stab.Id, Model, &ACEDatUnpack::UnpackSetupModel))
				{
					for (const auto& Pair : Model.Lights)
						if (Pair.Value.Intensity > 0.f && Pair.Value.Falloff > 0.f && (Pair.Value.Color & 0xFFFFFFu) != 0) Setup->Value.Add(Pair.Value);
					Setup->Key = (Model.DefaultScript >> 24) == 0x33;
				}
			}
			if (!Setup->Key || Setup->Value.IsEmpty()) continue;
			// As AACELandblockActor::TrySpawnOneScenery, with the landblock at the world's origin.
			Dat->GetOrBuildSetupMesh(Stab.Id, 100.f, UACEDatSubsystem::ACEPlacementResting);
			const FTransform Frame(FACEPosition::AceQuatToUnreal(Stab.Orientation.W, FVector(Stab.Orientation.X, Stab.Orientation.Y, Stab.Orientation.Z)),
				FACEPosition::AceVectorToUnreal(FVector(Stab.Origin), 100.f));
			auto* Actor = F.World->SpawnActor<AACERegionSceneryActor>(AACERegionSceneryActor::StaticClass(), Frame);
			if (!Actor) continue;
			TArray<FVector> Flames;
			bool bFixture = false;
			if (Actor->InitializeFromSetup(int32(Stab.Id), 1.f, 100.f, false, false))
			{
				Actor->SetActorTransform(Frame);
				for (int32 Tick = 0; Tick < 30 && Actor->ScriptComponent; ++Tick) Actor->ScriptComponent->TickComponent(1.f / 30.f, LEVELTICK_All, nullptr);
				// A batch stands at its emitter's place; an emitter of one particle is a mesh at the particle.
				for (UActorComponent* Component : Actor->GetComponents())
				{
					auto* Mesh = Cast<UProceduralMeshComponent>(Component);
					if (!Mesh) continue;
					const bool bBatch = Mesh->IsA<UACEParticleBatchComponent>();
					if (!bBatch && !(Mesh->IsVisible() && Mesh->ComponentTags.ContainsByPredicate([](const FName& Tag) { return Tag.ToString().StartsWith(TEXT("ACEParticleGfx")); }))) continue;
					const FVector At = Mesh->GetComponentLocation();
					Flames.Add(FVector(-At.X, At.Y, At.Z) / 100.);
				}
				// A glow card the client replaces with a scene light (client v187): that light, at the card's place.
				if (Actor->ScriptComponent && Actor->ScriptComponent->PersonalUsesFixtureLight())
				{
					bFixture = true;
					++Fixtures;
					Pool->RefreshLights(1.f / 30.f);
					for (TObjectIterator<UPointLightComponent> It; It; ++It)
						if (It->GetWorld() == F.World && It->IsVisible() && It->Intensity > 0.f)
						{
							const FVector At = It->GetComponentLocation();
							Flames.Add(FVector(-At.X, At.Y, At.Z) / 100.);
							++FixturesLit;
						}
				}
				if (Actor->ScriptComponent) Actor->ScriptComponent->StopAllEffects();
			}
			Actor->Destroy();
			if (Flames.IsEmpty()) continue;
			++Objects;
			for (const FACEDatLightInfo& Light : Setup->Value)
			{
				const FVector3f InPack = Stab.Origin + Stab.Orientation.RotateVector(Light.Origin);
				float Nearest = MAX_flt;
				for (const FVector& At : Flames) Nearest = FMath::Min(Nearest, float(FVector::Dist(At, FVector(InPack))));
				ToLight.Add(Nearest);
				const auto* const* Way = Mine.Find(PersonalFarLightsReach::Key(Landblock, InPack, Light.Color));
				if (!Way || !(*Way)->bFlame)
				{
					++Missing;
					continue;
				}
				Inside += (*Way)->bInside;
				const FFlame& Flame = (*Way)->Flame;
				FixturesWrong += Flame.bFixture != bFixture;
				FixturesMine += Flame.bFixture;
				float Beside = MAX_flt;
				bool bInside = false;
				for (const FVector& At : Flames)
					if (const float D = float(FVector2D::Distance(FVector2D(At), FVector2D(Flame.Base.X, Flame.Base.Y))); D < Beside)
					{
						Beside = D;
						bInside = At.Z >= Flame.Base.Z - .1 && At.Z <= Flame.Base.Z + Flame.Height + .1;
					}
				Level.Add(Beside);
				// The core against the client's emitter nearest to it: beside it, and over it.
				float CoreAway = MAX_flt, CoreBeside = 0.f, Over = 0.f;
				for (const FVector& At : Flames)
					if (const float D = float(FVector::Dist(At, FVector(Flame.Core))); D < CoreAway)
					{
						CoreAway = D;
						CoreBeside = float(FVector2D::Distance(FVector2D(At), FVector2D(Flame.Core.X, Flame.Core.Y)));
						Over = Flame.Core.Z - float(At.Z);
					}
				CoreLevel.Add(CoreBeside);
				CoreOver.Add(Over);
				TestTrue(TEXT("A flame's core is between its base and its tip"), Flame.Core.Z >= Flame.Base.Z - 1e-3f && Flame.Core.Z <= Flame.Base.Z + Flame.Height + 1e-3f);
				for (const uint32 Known : {0x02000705u, 0x02000624u, 0x020005AEu, 0x020005D8u, 0x02000593u, 0x020005C1u, 0x02001239u})
					if (Stab.Id == Known && !CoreNoted.Contains(Known))
					{
						CoreNoted.Add(Known);
						Note(FString::Printf(TEXT("Core of %08X at %04X %.2f %.2f %.2f: %.2f m over the client's emitter, %.2f m over the flame's base; flame %.2f x %.2f m, cut at %.0f m"),
							Stab.Id, Landblock, Flame.Core.X, Flame.Core.Y, Flame.Core.Z, Over, Flame.Core.Z - Flame.Base.Z, Flame.Height, Flame.Width, Flame.Reach));
					}
				Near += Beside <= .1f;
				Outside += !bInside;
				// The known ones: a street lamp in Holtburg, and the brazier near 0xAAB10027.
				if (Landblock == 0xA9B4 && Stab.Id == 0x020005D8 && LampLevel < 0.f) LampLevel = Beside;
				if (Landblock == 0xAAB1 && Stab.Id == 0x02000624)
				{
					BrazierLevel = Beside;
					BrazierToLight = Nearest;
					Note(FString::Printf(TEXT("Holtburg brazier, setup 02000624 at AAB1 %.2f %.2f %.2f: the pack's light at %.2f %.2f %.2f is %.2f m from the client's flame; the sprite's base at %.2f %.2f %.2f is %.3f m beside it; flame %.2f x %.2f m, cut at %.0f m"),
						Stab.Origin.X, Stab.Origin.Y, Stab.Origin.Z, InPack.X, InPack.Y, InPack.Z, Nearest, Flame.Base.X, Flame.Base.Y, Flame.Base.Z, Beside, Flame.Height, Flame.Width, Flame.Reach));
				}
			}
		}
	}
	ToLight.Sort();
	Level.Sort();
	Note(FString::Printf(TEXT("Place: %d lit outdoor objects with a flame drawn; the pack's light to the client's nearest flame: median %.3f m, 90th %.3f, largest %.3f"),
		Objects, Share(ToLight, .5), Share(ToLight, .9), Share(ToLight, 1.)));
	Note(FString::Printf(TEXT("Sprites: %d on a flame, %d with none; beside the client's nearest emitter: median %.3f m, largest %.3f; within 0.1 m: %d; the emitter outside base to tip: %d"),
		Level.Num(), Missing, Share(Level, .5), Share(Level, 1.), Near, Outside));
	CoreLevel.Sort();
	CoreOver.Sort();
	Note(FString::Printf(TEXT("Cores: beside the client's nearest emitter, level: median %.3f m, nine tenths %.3f, 97th %.3f, largest %.3f; over it: lowest %.2f m, a tenth %.2f, median %.2f, nine tenths %.2f, most %.2f"),
		Share(CoreLevel, .5), Share(CoreLevel, .9), Share(CoreLevel, .97), Share(CoreLevel, 1.), Share(CoreOver, 0.), Share(CoreOver, .1), Share(CoreOver, .5), Share(CoreOver, .9), Share(CoreOver, 1.)));
	TestTrue(TEXT("At least 9 of 10 cores stand within 0.15 m beside the client's emitter"), Share(CoreLevel, .9) <= .15f);
	TestTrue(TEXT("The client draws flames for over a thousand lit objects"), Objects > 1000);
	TestEqual(TEXT("Every one has a flame of its own"), Missing, 0);
	TestEqual(TEXT("The Holtburg street lamp's sprite stands on the client's flame within 0.1 m"), LampLevel, 0.f, .1f);
	TestEqual(TEXT("The Holtburg brazier's too"), BrazierLevel, 0.f, .1f);
	TestTrue(TEXT("where the pack's light is 3 m off"), BrazierToLight > 3.f);
	// The rest: all but the objects with a part their default animation turns (the client's emitter moves on a circle).
	TestTrue(TEXT("At least 97 of 100 sprites stand within 0.1 m of the client's flame"), Near >= .97 * Level.Num());
	TestEqual(TEXT("The client's flame is between the sprite's base and tip"), Outside, 0);
	Note(FString::Printf(TEXT("Lamps lit by their setup's light in place of a card: %d objects, %d lights; %d far lights know it, %d wrongly"), Fixtures, FixturesLit, FixturesMine, FixturesWrong));
	TestTrue(TEXT("The client lights hundreds of lamps and torches with their setup's light"), Fixtures > 500 && FixturesLit == Fixtures);
	TestEqual(TEXT("The far lights know exactly those"), FixturesWrong, 0);

	// The built sprites: every flame is full at its own cut; the castle's columns are upright, tall and purple.
	FRules Rules;
	Rules.Reach = 255;
	TArray<FSprite> Sprites;
	FCounts Counts;
	Build(Index, FIntPoint(127, 127), Rules, Sprites, &Counts);
	Note(FString::Printf(TEXT("Flames inside a building's room, with no sprite of their own: %d"), Inside));
	TestEqual(TEXT("A flame for each of those lights that is not inside a building"), Counts.Flames, Level.Num() - Inside);
	int32 Late = 0, Columns = 0;
	for (const FSprite& Sprite : Sprites)
	{
		if (Sprite.Kind != EKind::Flame) continue;
		Late += !(Sprite.bHandoff && Sprite.FadeEnd == 0.f && Sprite.Far == 1.f && Sprite.Cut >= 64.f && Sprite.Setup != 0);
		// Asheron's Castle, landblock D599: the two columns on its towers, 405 and 464 m up.
		if (FMath::FloorToInt32(Sprite.Place.X / 192.) != 0xD5 || FMath::FloorToInt32(Sprite.Place.Y / 192.) != 0x99 || Sprite.Height < 10.f) continue;
		++Columns;
		Note(FString::Printf(TEXT("Castle column at D599 %.1f %.1f %.1f: height %.2f m, width %.2f m, color %.2f %.2f %.2f, brightness %.2f, fades in from %.0f to %.0f m"),
			Sprite.Place.X - 0xD5 * 192., Sprite.Place.Y - 0x99 * 192., Sprite.Place.Z, Sprite.Height, Sprite.Width, Sprite.Color.R, Sprite.Color.G, Sprite.Color.B, Sprite.Brightness, Sprite.FadeStart, Sprite.FadeEnd));
		TestTrue(TEXT("A castle column is upright: over twice as high as wide"), Sprite.Height > 2.f * Sprite.Width);
		TestTrue(TEXT("and purple"), Sprite.Color.B > .9f && Sprite.Color.R > 2.f * Sprite.Color.G && Sprite.Color.B > Sprite.Color.R);
	}
	TestEqual(TEXT("Two columns on Asheron's Castle"), Columns, 2);
	TestEqual(TEXT("Every flame's sprite hands off by its share, whole at first, with the client's own cut and its object"), Late, 0);
	for (const auto& Way : Ways)
		if (Way.bFlame && Way.Flame.Reach < 64.f) AddError(FString::Printf(TEXT("A flame with a cut under 64 m: setup %08X, %.0f m"), Way.Setup, Way.Flame.Reach));
	return !HasAnyErrors();
}

/** The numbers for the report, from the real files: the pass, the kinds, the counts and the cost. Nothing written. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsWorldTest, "ACE.Personal.FarLights.World", PersonalFarLightsTests::Flags)
bool FPersonalFarLightsWorldTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsTests;
	using namespace PersonalFarLightsReach;
	auto Note = [&](const FString& Text) { AddInfo(TEXT("FARLIGHTS ") + Text); UE_LOG(LogTemp, Display, TEXT("FARLIGHTS %s"), *Text); };
	const FString Directory = ACETestDatDirectory();
	FACEDatDatabase Cell, Portal;
	if (!TestTrue(TEXT("DAT files open"), Cell.Open(Directory / TEXT("client_cell_1.dat")) && Portal.Open(Directory / TEXT("client_portal.dat")))) return false;

	TArray<FLightWay> Ways;
	TArray<FOpening> Openings;
	PersonalFarLightsReach::FCounts Found;
	if (!TestTrue(TEXT("The DAT pass runs"), Run(Cell, Portal, Ways, &Found, nullptr, &Openings))) return false;
	// The DAT lights only: the flames of objects with no light are not in the pack, and have a test of their own (Effects).
	Ways.RemoveAll([](const FLightWay& Way) { return Way.bEffect; });
	Note(FString::Printf(TEXT("DAT pass: %d lights in %.2f s"), Ways.Num(), Found.Seconds));
	for (int32 W = 0; W < int32(EWay::Count); ++W) Note(FString::Printf(TEXT("Way, %s: %d"), Name(EWay(W)), Found.Ways[W]));
	Found.EmitterReach.Sort();
	Note(FString::Printf(TEXT("Lit outdoor objects with a flame: %d; the client cuts the flame at %.0f m (lowest), %.0f (a tenth), %.0f (median), %.0f (nine tenths), %.0f (most)"),
		Found.EmitterReach.Num(), Share(Found.EmitterReach, 0.), Share(Found.EmitterReach, .1), Share(Found.EmitterReach, .5), Share(Found.EmitterReach, .9), Share(Found.EmitterReach, 1.)));

	// The pack's light layer is made by this call; the pack file is not opened.
	PersonalWorldIndex::FIndex World;
	if (!TestTrue(TEXT("The pack's index is made"), PersonalWorldIndex::Build(Cell, Portal, World))) return false;
	TestEqual(TEXT("The DAT pass finds the pack's lights"), Ways.Num(), World.Lights.Num());
	const TMap<uint64, FFact> Facts = FactsOf(Ways);
	FIndex Index;
	const double IndexStart = FPlatformTime::Seconds();
	const int32 InReach = MakeIndex(TArray<FLight>(World.Lights), &Facts, Index, TArray<FOpening>(Openings));
	Note(FString::Printf(TEXT("Index: %d lights, %d in reach of an opening, %d flames, %d lit openings, %d kinds, %.1f ms; %.1f KB kept beside the pack's lights"),
		Index.Lights.Num(), InReach, Index.Flames.Num(), Index.Openings.Num(), Index.Kinds.Num(), (FPlatformTime::Seconds() - IndexStart) * 1000.,
		(Index.Flames.Num() * sizeof(FFlame) + (Index.Kind.Num() + Index.FlameOf.Num() + 2 * Index.Openings.Num()) * sizeof(int32) + Index.Openings.Num() * sizeof(FOpening)) / 1024.));
	TestTrue(TEXT("Over a thousand outdoor lights have a flame"), Index.Flames.Num() > 1000);

	// Outdoor objects' lights inside buildings: at their openings, or gone.
	{
		TMap<uint32, FIntVector> Kinds;
		TMap<uint32, FString> Place;
		int32 All = 0, Moved = 0, Gone = 0, InBounds = 0;
		const FLightWay* Lantern = nullptr;
		TMap<uint16, TArray<const PersonalWorldIndex::FBuilding*>> Buildings;
		for (const auto& Building : World.Buildings) Buildings.FindOrAdd(Building.Landblock).Add(&Building);
		for (const FLightWay& Way : Ways)
		{
			if (!Way.bInside) continue;
			const bool bMoved = Way.Way == EWay::OwnInReach || Way.Way == EWay::NextInReach;
			++All;
			++(bMoved ? Moved : Gone);
			Kinds.FindOrAdd(Way.Setup) += FIntVector(1, bMoved, !bMoved);
			if (!Place.Contains(Way.Setup)) Place.Add(Way.Setup, FString::Printf(TEXT("%04X %.2f %.2f %.2f"), Way.Landblock, Way.Place.X, Way.Place.Y, Way.Place.Z));
			if (Way.Setup == 0x02000338 && bMoved && !Lantern) Lantern = &Way;
			// The building index agrees: the light is in the turned bounds of one of the landblock's buildings.
			for (const auto* Building : Buildings.FindOrAdd(Way.Landblock))
			{
				const FQuat4f Turn = FQuat4f(Building->Rotation[0], Building->Rotation[1], Building->Rotation[2], Building->Rotation[3]).GetNormalized();
				const FVector3f Own = Turn.UnrotateVector(Way.Drawn() - Building->Place);
				if (FBox3f(World.Models[Building->Model].Low - FVector3f(.1f), World.Models[Building->Model].High + FVector3f(.1f)).IsInsideOrOn(Own))
				{
					++InBounds;
					break;
				}
			}
		}
		Note(FString::Printf(TEXT("Outdoor objects' lights inside a building's room: %d; %d reach an opening, %d none; %d in a building's bounds"), All, Moved, Gone, InBounds));
		for (const auto& Pair : Kinds) Note(FString::Printf(TEXT("Inside: setup %08X %d, moved %d, gone %d; one at %s"), Pair.Key, Pair.Value.X, Pair.Value.Y, Pair.Value.Z, *Place[Pair.Key]));
		TestTrue(TEXT("Over a hundred of them"), All > 100);
		TestEqual(TEXT("Each is in a building's bounds"), InBounds, All);
		if (TestNotNull(TEXT("A hanging lantern that moved"), Lantern))
		{
			FRules Rules;
			Rules.Reach = 2;
			Rules.RoomsEnd = 0.f;
			TArray<FSprite> Sprites;
			const FIntPoint Block(Lantern->Landblock >> 8, Lantern->Landblock & 0xFF);
			Build(Index, Block, Rules, Sprites);
			const FVector Own = FVector(Block.X * 192., Block.Y * 192., 0.) + FVector(Lantern->Place);
			TestFalse(TEXT("It has no sprite at its place"), Sprites.ContainsByPredicate([&](const FSprite& S) { return S.Kind != EKind::Opening && S.Place.Equals(Own, .05); }));
			const FSprite* Opening = Sprites.FindByPredicate([&](const FSprite& S) { return S.Kind == EKind::Opening && FVector::Dist(S.Place, Own) <= Lantern->Falloff + .1; });
			if (TestNotNull(TEXT("An opening in its reach has one"), Opening))
			{
				const int32 Kind = NearestKind(Index, Own);
				Note(FString::Printf(TEXT("Lantern 02000338 at %04X %.2f %.2f %.2f: its opening at %.2f %.2f %.2f; from outside: %s"), Lantern->Landblock, Lantern->Place.X, Lantern->Place.Y, Lantern->Place.Z,
					Opening->Place.X - Block.X * 192., Opening->Place.Y - Block.Y * 192., Opening->Place.Z, *GoLine(Index, Kind, Opening->Place)));
				TestTrue(TEXT("Select Nearest beside it: its own kind"), Index.Kinds.IsValidIndex(Kind) && Index.Kinds[Kind].Setup == Lantern->Setup && Index.Kinds[Kind].bRoom);
			}
		}
	}

	// Every outdoor light against its own object's model, as the client places it: the model's outermost surface toward a camera on
	// 16 sides, level and from 20 and 45 degrees above, and what is left of the light behind it.
	{
		FACEDatTextureResolver Textures(&Portal, nullptr);
		FACESetupMeshBuilder Meshes(&Portal, nullptr, &Textures);
		TMap<uint32, TArray<FVector3f>> Models;
		auto TrianglesOf = [&](uint32 Id, const FACEDatSetupModel& Setup) -> const TArray<FVector3f>&
		{
			if (const auto* Known = Models.Find(Id)) return *Known;
			TArray<FVector3f>& Triangles = Models.Add(Id);
			const TArray<FTransform3f>* Frames = Setup.PlacementFrames.Find(UACEDatSubsystem::ACEPlacementResting);
			if (!Frames || Frames->IsEmpty()) Frames = &Setup.DefaultPlacementFrames;
			for (int32 I = 0; I < Setup.Parts.Num(); ++I)
			{
				FACEDatGfxObj Model;
				if (Setup.Parts[I] == 0 || Setup.Parts[I] == 0x010001ECu || Setup.Parts[I] == 0x0100168Bu || !Meshes.LoadGfxObj(Setup.Parts[I], Model)) continue;
				const FTransform3f Frame = Frames->IsValidIndex(I) ? (*Frames)[I] : FTransform3f::Identity;
				const FVector3f Scale = Setup.DefaultScale.IsValidIndex(I) ? Setup.DefaultScale[I] : FVector3f::OneVector;
				for (const auto& Pair : Model.Polygons)
				{
					if (!Model.DrawingPolygonIds.IsEmpty() && !Model.DrawingPolygonIds.Contains(Pair.Key)) continue;
					TArray<FVector3f> Ring;
					for (const int16 Id2 : Pair.Value.VertexIds)
						if (const FACEDatSWVertex* Vertex = Model.Vertices.Find(uint16(Id2))) Ring.Add(Frame.TransformPosition(Vertex->Origin * Scale));
					for (int32 V = 2; V < Ring.Num(); ++V) Triangles.Append({Ring[0], Ring[V - 1], Ring[V]});
				}
			}
			return Triangles;
		};
		struct FOwn
		{
			int32 Lights = 0, DarkBefore = 0, Dark = 0;
			// Deepest: along the way to the camera; Level: the same, level.
			float Deepest = 0.f, Level = 0.f, Largest = 0.f, Least = 1.f;
			FVector4f Sides = FVector4f(0.f, 0.f, 0.f, 0.f);
			FString Place;
		};
		TMap<uint32, FOwn> Kinds;
		int32 Views = 0, Hidden = 0, HiddenInReach = 0;
		TMap<uint64, const FLightWay*> ByKey;
		for (const FLightWay& Way : Ways) ByKey.Add(PersonalFarLightsReach::Key(Way.Landblock, Way.Place, Way.Color), &Way);
		for (int32 Block = 0; Block < 255 * 255; ++Block)
		{
			const uint16 Landblock = uint16(((Block / 255) << 8) | (Block % 255));
			FACEDatLandblockInfo Info;
			if (Index.First[Block] == Index.First[Block + 1] || !ReadDat(Cell, (uint32(Landblock) << 16) | 0xFFFEu, Info, &ACEDatUnpack::UnpackLandblockInfo)) continue;
			for (const FACEDatLandblockStab& Stab : Info.Objects)
			{
				FACEDatSetupModel Setup;
				if ((Stab.Id >> 24) != 2 || !ReadDat(Portal, Stab.Id, Setup, &ACEDatUnpack::UnpackSetupModel)) continue;
				for (const auto& Pair : Setup.Lights)
				{
					const FLightWay* const* Match = ByKey.Find(PersonalFarLightsReach::Key(Landblock, Stab.Origin + Stab.Orientation.RotateVector(Pair.Value.Origin), Pair.Value.Color));
					if (!Match || (*Match)->bInside || (*Match)->Way != EWay::Outdoor) continue;
					const FLightWay& Way = **Match;
					const TArray<FVector3f>& Triangles = TrianglesOf(Stab.Id, Setup);
					const FQuat4f Turn = Stab.Orientation.GetNormalized();
					const FVector From(Turn.UnrotateVector(Way.Drawn() - Stab.Origin));
					FOwn& Kind = Kinds.FindOrAdd(Stab.Id);
					++Kind.Lights;
					float Least = 1.f, LeastBefore = 1.f;
					for (int32 Side = 0; Side < 48; ++Side)
					{
						const float Round = (Side % 16) * UE_TWO_PI / 16.f, Rise = FMath::DegreesToRadians(Side < 16 ? 0.f : Side < 32 ? 20.f : 45.f);
						const FVector3f To(FMath::Cos(Round) * FMath::Cos(Rise), FMath::Sin(Round) * FMath::Cos(Rise), FMath::Sin(Rise));
						const FVector End = From + FVector(Turn.UnrotateVector(To)) * 60.;
						float Front = 0.f;
						for (int32 V = 0; V + 2 < Triangles.Num(); V += 3)
						{
							FVector Hit, Normal;
							if (FMath::SegmentTriangleIntersection(From, End, FVector(Triangles[V]), FVector(Triangles[V + 1]), FVector(Triangles[V + 2]), Hit, Normal)) Front = FMath::Max(Front, float(FVector::Dist(Hit, From)));
						}
						const float Allowed = Ahead(Way.Sides, To);
						const float Left = FMath::Min(WallFade(500.f - Front, 500.f, Allowed), DepthFade(500.f - Front, 500.f - Allowed, DepthSoft(50.f)));
						++Views;
						Hidden += Left < .99f;
						// Where the model stands no more than the most that is allowed for in front, nothing is taken.
						HiddenInReach += Left < .99f && Front * FMath::Cos(Rise) <= AheadMost;
						Kind.Deepest = FMath::Max(Kind.Deepest, Front);
						Kind.Level = FMath::Max(Kind.Level, Front * FMath::Cos(Rise));
						Kind.Largest = FMath::Max(Kind.Largest, Allowed);
						Least = FMath::Min(Least, Left);
						LeastBefore = FMath::Min(LeastBefore, WallFade(500.f - Front, 500.f));
					}
					Kind.Least = FMath::Min(Kind.Least, Least);
					Kind.DarkBefore += LeastBefore < .5f;
					Kind.Dark += Least < .5f;
					if (Kind.Lights > 1) continue;
					Kind.Sides = Way.Sides;
					const int32 At = Index.Kinds.IndexOfByPredicate([&](const FKindInfo& K) { return K.Setup == Stab.Id && !K.bRoom; });
					Kind.Place = GoLine(Index, At, FVector((Landblock >> 8) * 192., (Landblock & 0xFF) * 192., 0.) + FVector(Way.Drawn()) - FVector(0., 1., 0.));
				}
			}
		}
		int32 All = 0, DarkBefore = 0, Dark = 0, KindsDark = 0;
		for (const auto& Pair : Kinds)
		{
			All += Pair.Value.Lights;
			DarkBefore += Pair.Value.DarkBefore;
			Dark += Pair.Value.Dark;
			KindsDark += Pair.Value.Dark > 0;
			if (Pair.Value.Dark > 0) Note(FString::Printf(TEXT("Own model still hides: %08X, %d of %d lights; its model up to %.2f m in front, %.2f m level"), Pair.Key, Pair.Value.Dark, Pair.Value.Lights, Pair.Value.Deepest, Pair.Value.Level));
		}
		Note(FString::Printf(TEXT("Own models: %d outdoor lights of %d setups; dark behind their own model from some side without the allowance: %d; with it: %d (%d setups)"), All, Kinds.Num(), DarkBefore, Dark, KindsDark));
		Note(FString::Printf(TEXT("Own models: of %d views, %d with light taken by the light's own model, %d of them by a model within %.1f m"), Views, Hidden, HiddenInReach, AheadMost));
		TestTrue(TEXT("Nearly every outdoor light was checked"), All > 1900);
		TestEqual(TEXT("No light of any kind loses anything to its own model within the most that is allowed for"), HiddenInReach, 0);
		for (const uint32 Id : {0x02000705u, 0x0200039Cu, 0x02000840u, 0x020003F4u, 0x02001239u, 0x02000707u, 0x02000706u, 0x0200010Bu})
		{
			const FOwn* Kind = Kinds.Find(Id);
			if (!TestNotNull(FString::Printf(TEXT("%08X has outdoor lights"), Id), Kind)) continue;
			Note(FString::Printf(TEXT("Own model %08X: %d lights; model up to %.2f m in front, allowed up to %.2f m; its first: east %.2f, west %.2f, north %.2f, south %.2f m; dark from some side before %d, now %d, least left %.2f; %s"),
				Id, Kind->Lights, Kind->Deepest, Kind->Largest, Kind->Sides.X, Kind->Sides.Y, Kind->Sides.Z, Kind->Sides.W, Kind->DarkBefore, Kind->Dark, Kind->Least, *Kind->Place));
			// 02000840's model stands up to 6 m in front of its light.
			TestTrue(FString::Printf(TEXT("%08X: no light is dark or dimmed behind its own model from any side"), Id), Kind->Dark == 0 && Kind->Least > .99f);
		}
	}

	// Room lights at their openings.
	{
		int32 Own = 0, All = 0, Roofs = 0, Most = 0;
		for (const FOpening& Opening : Index.Openings)
		{
			Own += Opening.Lit[0].Brightness > 0.f;
			All += Opening.Lit[1].Brightness > 0.f;
			Roofs += FMath::Abs(Opening.Normal.Z) > .7f;
			Most = FMath::Max(Most, Opening.Lit[1].Lights);
			TestTrue(TEXT("An opening's way out is a direction"), FMath::IsNearlyEqual(Opening.Normal.Size(), 1.f, 1e-3f));
		}
		Note(FString::Printf(TEXT("Openings: %d to the outside in the rooms read; with room light: %d for Room Lights 1, %d for Room Lights 2 (%d of them face up or down); most lights at one opening: %d"),
			Found.Openings, Own, All, Roofs, Most));
		Note(FString::Printf(TEXT("Room lights that reach one opening: %d; more than one: %d (each opening takes the light by its own distance)"), Found.LightsToOne, Found.LightsToMore));
		TestTrue(TEXT("Room Lights 2 lights more openings than 1"), All > Own && Own > 100);
		TestEqual(TEXT("Every opening kept has light"), All, Index.Openings.Num());
	}

	// Kinds: every setup with a light, outdoors and in rooms, by how much light it puts into the world.
	{
		int32 Outdoor = 0, Room = 0;
		for (const FKindInfo& Kind : Index.Kinds) ++(Kind.bRoom ? Room : Outdoor);
		Note(FString::Printf(TEXT("Kinds: %d (%d outdoor, %d room)"), Index.Kinds.Num(), Outdoor, Room));
		const FString List = KindList(Index, PersonalFarLightsTable::FTable());
		Note(FString::Printf(TEXT("The dashboard's list: %d characters"), List.Len()));
		TestTrue(TEXT("The dashboard's drop-down holds every kind (256 at most)"), Index.Kinds.Num() <= 256);
		const FVector Holtburg(0xA9 * 192. + 96., 0xB4 * 192. + 96., 0.);
		for (int32 I = 0; I < FMath::Min(Index.Kinds.Num(), 10); ++I)
		{
			const FKindInfo& Kind = Index.Kinds[I];
			Note(FString::Printf(TEXT("Kind %d: %s, setup %08X, %s, count %d, amount %.0f, color %.2f %.2f %.2f, flame %s; nearest Holtburg: %s"), I + 1, *Kind.Name, Kind.Setup,
				Kind.bRoom ? TEXT("room") : TEXT("outdoor"), Kind.Count, Kind.Amount, Kind.Color.R, Kind.Color.G, Kind.Color.B, Kind.bFlame ? *FString::Printf(TEXT("%.2f m high"), Kind.Height) : TEXT("none"), *GoLine(Index, I, Holtburg)));
		}
		for (const FNamed& Known : Named)
		{
			const FKindInfo* Kind = Index.Kinds.FindByPredicate([&](const FKindInfo& K) { return K.Setup == Known.Setup && !K.bRoom; });
			if (TestNotNull(FString::Printf(TEXT("%s is a kind"), Known.Name), Kind))
			{
				TestEqual(TEXT("with its name"), Kind->Name, FString(Known.Name));
				Note(FString::Printf(TEXT("Named kind %s, setup %08X: place %d of the kinds, count %d; nearest Holtburg: %s"), Known.Name, Known.Setup, int32(Kind - Index.Kinds.GetData()) + 1, Kind->Count,
					*GoLine(Index, int32(Kind - Index.Kinds.GetData()), Holtburg)));
			}
		}
		const FKindInfo* Lamp = Index.Kinds.FindByPredicate([](const FKindInfo& K) { return K.Setup == Named[0].Setup && !K.bRoom; });
		TestTrue(TEXT("The yellow lamp has over 400 lights and a flame"), Lamp && Lamp->Count > 400 && Lamp->bFlame);
		TestTrue(TEXT("There are room kinds and outdoor kinds"), Outdoor > 5 && Room > 0);
		TSet<uint64> Seen;
		for (const FKindInfo& Kind : Index.Kinds)
		{
			TestFalse(TEXT("A kind is in the list once"), Seen.Contains(PersonalFarLightsTable::Key(Kind.Setup, Kind.bRoom)));
			Seen.Add(PersonalFarLightsTable::Key(Kind.Setup, Kind.bRoom));
			TestFalse(TEXT("Every kind has a name"), Kind.Name.IsEmpty());
		}
		// What stands in the places gvbz named: the kinds of a landblock, each with the way to its nearest light there.
		struct FTown { const TCHAR* Name; int32 X, Y; };
		for (const FTown& Town : {FTown{TEXT("Asheron's Castle (D599)"), 0xD5, 0x99}, FTown{TEXT("Yaraq (7D64)"), 0x7D, 0x64}, FTown{TEXT("Shoushi (DA55)"), 0xDA, 0x55}})
		{
			const int32 Block = Town.X * 255 + Town.Y;
			const FVector Middle(Town.X * 192. + 96., Town.Y * 192. + 96., 0.);
			TMap<int32, int32> Here;
			for (int32 I = Index.First[Block]; I < Index.First[Block + 1]; ++I) if (Index.Kind[I] != INDEX_NONE && !Index.Kinds[Index.Kind[I]].bRoom) ++Here.FindOrAdd(Index.Kind[I]);
			for (int32 I = Index.FirstOpening[Block]; I < Index.FirstOpening[Block + 1]; ++I) if (Index.OpeningKind[1][I] != INDEX_NONE) ++Here.FindOrAdd(Index.OpeningKind[1][I]);
			Here.KeySort(TLess<int32>());
			for (const auto& Pair : Here)
				Note(FString::Printf(TEXT("%s: %d of kind %d, %s (setup %08X, %s, color %.2f %.2f %.2f); nearest its middle: %s"), Town.Name, Pair.Value, Pair.Key + 1, *Index.Kinds[Pair.Key].Name, Index.Kinds[Pair.Key].Setup,
					Index.Kinds[Pair.Key].bRoom ? TEXT("room") : TEXT("outdoor"), Index.Kinds[Pair.Key].Color.R, Index.Kinds[Pair.Key].Color.G, Index.Kinds[Pair.Key].Color.B, *GoLine(Index, Pair.Key, Middle)));
		}
		// Shoushi's upper floors: the openings 3 m or more above the landblock's lowest lit opening. One in a roof is a hatch:
		// it shows from above only.
		{
			const int32 Block = 0xDA * 255 + 0x55;
			float Lowest = MAX_flt;
			for (int32 I = Index.FirstOpening[Block]; I < Index.FirstOpening[Block + 1]; ++I) Lowest = FMath::Min(Lowest, Index.Openings[I].Place.Z);
			int32 Upper = 0, Up = 0;
			for (int32 I = Index.FirstOpening[Block]; I < Index.FirstOpening[Block + 1]; ++I)
			{
				const FOpening& Opening = Index.Openings[I];
				if (Opening.Place.Z < Lowest + 3.f) continue;
				++Upper;
				Up += FMath::Abs(Opening.Normal.Z) > .7f;
				const int32 Kind = Index.OpeningKind[1][I];
				Note(FString::Printf(TEXT("Shoushi upper opening at DA55 %.1f %.1f %.1f, way out %.2f %.2f %.2f: %d lights, brightness %.2f, brightest %s (setup %08X); from outside: %s"),
					Opening.Place.X, Opening.Place.Y, Opening.Place.Z, Opening.Normal.X, Opening.Normal.Y, Opening.Normal.Z, Opening.Lit[1].Lights, Opening.Lit[1].Brightness,
					*Index.Kinds[Kind].Name, Index.Kinds[Kind].Setup, *GoLine(Index, Kind, FVector(0xDA * 192. + Opening.Place.X, 0x55 * 192. + Opening.Place.Y, Opening.Place.Z))));
			}
			Note(FString::Printf(TEXT("Shoushi (DA55): %d lit openings, %d of them on an upper floor, %d of those in a roof or floor"), Index.FirstOpening[Block + 1] - Index.FirstOpening[Block], Upper, Up));
			TestTrue(TEXT("Shoushi has lit openings in the walls of an upper floor"), Upper - Up > 0);
		}
	}

	FRules Rules;
	struct FArea { const TCHAR* Name; FIntPoint Center; int32 Reach; };
	for (const FArea& Area : {FArea{TEXT("Holtburg (A9B4), 8 rings"), {0xA9, 0xB4}, 8}, FArea{TEXT("Holtburg (A9B4), 43 rings"), {0xA9, 0xB4}, 43}, FArea{TEXT("the whole world"), {127, 127}, 255}})
	{
		Rules.Reach = Area.Reach;
		TArray<FSprite> Sprites;
		PersonalFarLights::FCounts Counts;
		FMesh Mesh;
		const double Start = FPlatformTime::Seconds();
		Build(Index, Area.Center, Rules, Sprites, &Counts);
		MakeMesh(Sprites, Area.Center, 100.f, Mesh);
		Note(FString::Printf(TEXT("Sprites, %s: %d (%d outdoor lights, %d of them flames, %d openings with room light), %.2f ms on a worker, %.1f KB of vertices and indexes"),
			Area.Name, Counts.Sprites(), Counts.Outdoor, Counts.Flames, Counts.Room, (FPlatformTime::Seconds() - Start) * 1000., Mesh.Bytes() / 1024.));
	}
	// Places to look from: the highest ground near a target, as a @teleloc line.
	auto Bake = MakeShared<FPersonalFarTerrainBake, ESPMode::ThreadSafe>();
	if (!TestTrue(TEXT("The world's heights"), PersonalFarTerrainBake::LoadOrBuild(Directory, *Bake))) return false;
	constexpr int32 Dim = FPersonalFarTerrainBake::LandblockDim * 8 + 1;
	auto Height = [&](int32 CX, int32 CY) { return Bake->HeightTable[Bake->HeightIndex[CX * Dim + CY]]; };
	auto LightsIn = [&](int32 X, int32 Y) { return X < 0 || Y < 0 || X >= 255 || Y >= 255 ? 0 : Index.First[X * 255 + Y + 1] - Index.First[X * 255 + Y]; };
	// The highest corner of the landblocks FromRing to ToRing away from Target; corners on a landblock's edge are left out.
	auto Lookout = [&](const FString& What, FIntPoint Target, int32 FromRing, int32 ToRing)
	{
		float Best = -MAX_flt;
		int32 BX = 0, BY = 0;
		for (int32 X = FMath::Max(Target.X - ToRing, 0); X <= FMath::Min(Target.X + ToRing, 254); ++X)
			for (int32 Y = FMath::Max(Target.Y - ToRing, 0); Y <= FMath::Min(Target.Y + ToRing, 254); ++Y)
			{
				if (FMath::Max(FMath::Abs(X - Target.X), FMath::Abs(Y - Target.Y)) < FromRing || !Cell.Contains((uint32(X) << 24) | (uint32(Y) << 16) | 0xFFFFu)) continue;
				for (int32 VX = 1; VX < 8; ++VX)
					for (int32 VY = 1; VY < 8; ++VY)
						if (const float H = Height(X * 8 + VX, Y * 8 + VY); H > Best)
						{
							Best = H;
							BX = X * 8 + VX;
							BY = Y * 8 + VY;
						}
			}
		// A meter inside the cell north-east of the corner, two meters over it.
		const uint32 CellId = (uint32(BX / 8) << 24) | (uint32(BY / 8) << 16) | uint32((BX % 8) * 8 + (BY % 8) + 1);
		Note(FString::Printf(TEXT("Place, %s (target %02X%02X, %d lights): @teleloc 0x%08X %.6f %.6f %.6f"),
			*What, Target.X, Target.Y, LightsIn(Target.X, Target.Y), CellId, (BX % 8) * 24.f + 1.f, (BY % 8) * 24.f + 1.f, Best + 2.f));
	};
	Lookout(TEXT("a hill one to two landblocks from Asheron's Castle"), FIntPoint(0xD5, 0x99), 1, 2);
	Lookout(TEXT("a hill five to six landblocks from Asheron's Castle"), FIntPoint(0xD5, 0x99), 5, 6);
	// A view toward the far terrain's end: the high ground with the most lit landblocks 30 to 43 away.
	FIntPoint FarView(0, 0);
	int32 MostFar = -1;
	for (int32 X = 43; X < 212; X += 2)
		for (int32 Y = 43; Y < 212; Y += 2)
		{
			if (!Cell.Contains((uint32(X) << 24) | (uint32(Y) << 16) | 0xFFFFu) || Height(X * 8 + 4, Y * 8 + 4) < 150.f) continue;
			int32 Far = 0;
			for (int32 DX = -43; DX <= 43; ++DX)
				for (int32 DY = -43; DY <= 43; ++DY)
					if (FMath::Max(FMath::Abs(DX), FMath::Abs(DY)) >= 30) Far += LightsIn(X + DX, Y + DY) > 0;
			if (Far > MostFar)
			{
				MostFar = Far;
				FarView = FIntPoint(X, Y);
			}
		}
	Lookout(FString::Printf(TEXT("high ground with %d lit landblocks 30 to 43 away"), MostFar), FarView, 0, 0);
	return !HasAnyErrors();
}

/** The option row, the pages, Classic rendering, the dashboard's variables and their defaults, and where it runs. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsOptionsTest, "ACE.Personal.FarLights.Options", PersonalFarLightsTests::Flags)
bool FPersonalFarLightsOptionsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsTests;
	const FOwnSettings Own(TEXT("PersonalFarLightsFixture.ini"));
	const ACERuntimeOptions::FOption* Row = nullptr;
	for (const ACERuntimeOptions::FOption& O : ACERuntimeOptions::Values) if (FCString::Strcmp(O.Key, OptionKey) == 0) Row = &O;
	if (!TestNotNull(TEXT("The option row exists"), Row)) return false;
	TestEqual(TEXT("Its label"), FString(Row->Label), FString(TEXT("Far Lights")));
	TestEqual(TEXT("It is on by default"), Row->Default, 1.f);
	TestTrue(TEXT("On with nothing saved"), IsOn());

	// The values gvbz chose in game (2026-12-19), and the new ones' start values: what the variables have without the client's FarLights.json.
	struct FDefault { const TCHAR* Name; float Value; };
	for (const FDefault& D : {FDefault{TEXT("Strength"), .6f}, FDefault{TEXT("Size"), 1.f}, FDefault{TEXT("CoreStrength"), 1.f}, FDefault{TEXT("CoreSize"), 1.f}, FDefault{TEXT("HaloStrength"), 1.f}, FDefault{TEXT("HaloSize"), 1.f},
		FDefault{TEXT("KindCoreStrength"), 1.f}, FDefault{TEXT("KindCoreSize"), 1.f}, FDefault{TEXT("KindHaloStrength"), 1.f}, FDefault{TEXT("KindHaloSize"), 1.f}, FDefault{TEXT("LowestSize"), .5f}, FDefault{TEXT("FogDimming"), .85f}, FDefault{TEXT("FogHalo"), .25f},
		FDefault{TEXT("FarDimming"), 1.f}, FDefault{TEXT("FarDimmingStart"), 2000.f}, FDefault{TEXT("FarDimmingEnd"), 8000.f}, FDefault{TEXT("Twinkle"), .2f}, FDefault{TEXT("TwinkleSpeed"), .8f},
		FDefault{TEXT("TwinkleShare"), .4f}, FDefault{TEXT("FlameHeight"), .85f}, FDefault{TEXT("RoomLights"), 2.f}, FDefault{TEXT("RoomLightStrength"), .5f}, FDefault{TEXT("RoomLightHalo"), 1.f},
		FDefault{TEXT("KindStrength"), 1.f}, FDefault{TEXT("KindSize"), 1.f}, FDefault{TEXT("KindHeight"), 1.f}, FDefault{TEXT("KindTwinkle"), 1.f},
		FDefault{TEXT("Handoff"), 0.f}, FDefault{TEXT("HandoffBand"), 10.f}, FDefault{TEXT("HandoffTime"), .5f}, FDefault{TEXT("NearLightDistance"), 100.f}, FDefault{TEXT("NearLightCount"), 32.f}, FDefault{TEXT("DoorLightDistance"), 80.f}, FDefault{TEXT("DayStrength"), 1.f}, FDefault{TEXT("DayHalo"), .5f}, FDefault{TEXT("Pass"), 0.f}, FDefault{TEXT("RoomLightDay"), .3f}, FDefault{TEXT("TwinkleFull"), 2.f}, FDefault{TEXT("PinFade"), 1.f}, FDefault{TEXT("PinStrength"), .13f}, FDefault{TEXT("Only"), 0.f}})
	{
		IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*(FString(TEXT("personal.FarLights.")) + D.Name));
		if (TestNotNull(FString::Printf(TEXT("personal.FarLights.%s"), D.Name), Variable)) TestEqual(FString::Printf(TEXT("%s starts at its default"), D.Name), FCString::Atof(*Variable->GetDefaultValue()), D.Value, 1e-6f);
	}
	const FSettings Fresh;
	TestTrue(TEXT("The same defaults in the code"), Fresh.Strength == .6f && Fresh.Size == 1.f && Fresh.LowestPixels == .5f && Fresh.FogDimming == .85f && Fresh.FogHalo == .25f
		&& Fresh.RoomLights == 2 && Fresh.FarDimming == 1.f && Fresh.FarDimmingStart == 2000.f && Fresh.FarDimmingEnd == 8000.f && Fresh.Twinkle == .2f && Fresh.TwinkleSpeed == .8f
		&& Fresh.TwinkleShare == .4f && Fresh.RoomStrength == .5f && Fresh.RoomHalo == 1.f && Fresh.FlameHeight == .85f
		&& Fresh.CoreStrength == 1.f && Fresh.CoreSize == 1.f && Fresh.HaloStrength == 1.f && Fresh.HaloSize == 1.f && Fresh.Handoff == 0.f && Fresh.HandoffBand == 10.f && Fresh.DoorDistance == 80.f && Fresh.DayStrength == 1.f && Fresh.DayHalo == .5f);
	for (const TCHAR* Gone : {TEXT("Kind1"), TEXT("Kind2"), TEXT("Kind3"), TEXT("Kind4"), TEXT("Kind5"), TEXT("Pick"), TEXT("DoorShadowDistance"), TEXT("DoorLightByDay"),
		TEXT("Glow"), TEXT("GlowStrength"), TEXT("GlowSize"), TEXT("GlowLowest"), TEXT("GlowHeight")})
		TestNull(FString::Printf(TEXT("personal.FarLights.%s is gone"), Gone), IConsoleManager::Get().FindConsoleObject(*(FString(TEXT("personal.FarLights.")) + Gone), false));
	{
		IConsoleVariable* Room = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.RoomLightStrength"));
		IConsoleVariable* Height = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.FlameHeight"));
		const float RoomBefore = Room->GetFloat(), HeightBefore = Height->GetFloat();
		ON_SCOPE_EXIT { Room->SetWithCurrentPriority(RoomBefore); Height->SetWithCurrentPriority(HeightBefore); };
		Room->SetWithCurrentPriority(.25f);
		Height->SetWithCurrentPriority(1.5f);
		TestTrue(TEXT("Room Light Strength and Flame Height reach the rules"), Rules(Settings()).RoomStrength == .25f && Rules(Settings()).FlameHeight == 1.5f);
		TestTrue(TEXT("The rules carry the live kind table"), Rules(Settings()).Table == PersonalFarLightsTable::Current());
		IConsoleVariable* Handoff = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.Handoff"));
		IConsoleVariable* Band = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.HandoffBand"));
		const float HandoffBefore = Handoff->GetFloat(), BandBefore = Band->GetFloat();
		ON_SCOPE_EXIT { Handoff->SetWithCurrentPriority(HandoffBefore); Band->SetWithCurrentPriority(BandBefore); };
		Handoff->SetWithCurrentPriority(99.f);
		Band->SetWithCurrentPriority(0.f);
		TestTrue(TEXT("Handoff and Handoff Band reach the rules, within 0 to 30 and 2 to 50 m"), Rules(Settings()).Handoff == 30.f && Rules(Settings()).HandoffBand == 2.f);
	}

	// The town glow's keys in a file from before: read past, and not written again.
	{
		using namespace PersonalFarLightsTable;
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalFarLightsOldKeys.json");
		FFile Old;
		FString Written;
		TestTrue(TEXT("A file with the town glow's keys reads"), FFileHelper::SaveStringToFile(FString(TEXT("{\"version\": 2, \"global\": {\"Strength\": 0.7, \"Glow\": 1, \"GlowStrength\": 2, \"GlowSize\": 0.5}, \"kinds\": []}")), *Path) && Read(Path, Old));
		TestTrue(TEXT("without them"), Old.Global.Num() == 1 && Old.Global.FindRef(TEXT("Strength")) == .7);
		TestTrue(TEXT("and is written without them"), Write(Path, Old) && FFileHelper::LoadFileToString(Written, *Path) && Written.Contains(TEXT("Strength")) && !Written.Contains(TEXT("Glow")));
	}

	// AC++ Settings, Config: right after Sky Visibility, at once, and Defaults turns it on again.
	{
		using namespace PersonalUISettingsConfig;
		const int32 At = Rows().IndexOfByPredicate([](const FRow& R) { return R.Key == TEXT("PersonalSkyVisibility"); });
		if (TestTrue(TEXT("Config has a row after Sky Visibility"), At != INDEX_NONE && Rows().IsValidIndex(At + 1)))
		{
			TestEqual(TEXT("It is Far Lights"), Rows()[At + 1].Label, FString(TEXT("Far Lights")));
			TestEqual(TEXT("with its key"), Rows()[At + 1].Key, FString(OptionKey));
		}
		FEnv Env;
		Env.SetEngine = [](const FString&, float, const FString&) {};
		Env.SendOption = [](int32, bool) {};
		Env.ResetRetail = [] {};
		SetEnvForTests(&Env);
		ON_SCOPE_EXIT { SetEnvForTests(nullptr); };
		SetValue(OptionKey, 0.f, true);
		TestFalse(TEXT("Off from the page, at once"), IsOn());
		Defaults(TEXT("test"));
		TestTrue(TEXT("Defaults turns it on"), IsOn());
	}
	// The old options window: its check box, after Sky Visibility. And where it runs, by the far terrain's rule.
	{
		FGameWorld F;
		auto* Window = CreateWidget<UACEVideoSettingsWidget>(F.Game);
		Window->TakeWidget();
		const auto* Check = Cast<UCheckBox>(Window->WidgetTree->FindWidget(OptionKey));
		const auto* Sky = Cast<UCheckBox>(Window->WidgetTree->FindWidget(TEXT("PersonalSkyVisibility")));
		if (TestTrue(TEXT("The options window has both check boxes"), Check && Sky))
		{
			TestTrue(TEXT("Ticked"), Check->IsChecked());
			TArray<UWidget*> All;
			Window->WidgetTree->GetAllWidgets(All);
			TArray<FName> Checks;
			for (const UWidget* Widget : All) if (Widget->IsA<UCheckBox>()) Checks.Add(Widget->GetFName());
			TestEqual(TEXT("Right after Sky Visibility"), Checks.IndexOfByKey(Check->GetFName()), Checks.IndexOfByKey(Sky->GetFName()) + 1);
		}
		auto* Dat = F.Game->GetSubsystem<UACEDatSubsystem>();
		if (TestTrue(TEXT("The client's DAT subsystem loads"), Dat && Dat->LoadDatDirectory(ACETestDatDirectory())))
		{
			auto* Player = F.World->SpawnActor<APlayerController>();
			auto* Terrain = NewObject<UACETerrainPresenterComponent>(Player);
			struct FPlace { const TCHAR* Name; uint32 Cell; bool bShown; };
			for (const FPlace& Place : {FPlace{TEXT("no cell (login screen)"), 0, false}, FPlace{TEXT("outdoors"), 0xA9B40019, true},
				FPlace{TEXT("a building's inside"), 0x7D630112, true}, FPlace{TEXT("a dungeon"), 0x0179010D, false}})
				TestEqual(FString::Printf(TEXT("On with the option on, at %s"), Place.Name), IsOn() && PersonalSkyVisibility::IsShownAt(*Terrain, Place.Cell), Place.bShown);
		}
	}
	// The dashboard's switch is the same setting, both ways.
	IConsoleVariable* Draw = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.Draw"));
	if (!TestNotNull(TEXT("The dashboard's variable"), Draw)) return false;
	TestTrue(TEXT("On"), IsOn() && Draw->GetInt() == 1);
	Draw->SetWithCurrentPriority(0);
	TestEqual(TEXT("The variable off turns the option off"), ACERuntimeOptions::Get(OptionKey), 0.f);
	ACERuntimeOptions::Set(OptionKey, 1.f);
	TestTrue(TEXT("The option on turns the variable on"), IsOn() && Draw->GetInt() == 1);
	const bool bClassic = ACERuntimeOptions::ClassicRendering();
	if (!bClassic) ACERuntimeOptions::ToggleClassicRendering();
	TestFalse(TEXT("Off with Classic rendering"), IsOn());
	if (!bClassic) ACERuntimeOptions::ToggleClassicRendering();
	TestTrue(TEXT("On again without it"), bClassic || IsOn());
	return !HasAnyErrors();
}

/** The kept values: the file read, saved and read again; a kind missing from it; the variables and the tuned kind; the client's own file. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsTableTest, "ACE.Personal.FarLights.Table", PersonalFarLightsTests::Flags)
bool FPersonalFarLightsTableTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsTests;
	using namespace PersonalFarLightsTable;
	const FString Folder = FPaths::ProjectSavedDir() / TEXT("Automation"), First = Folder / TEXT("PersonalFarLightsTable1.json"), Second = Folder / TEXT("PersonalFarLightsTable2.json");
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*First); IFileManager::Get().Delete(*Second); };

	// Written, read, written again and read again: the same.
	FFile File;
	File.Global.Add(TEXT("Strength"), 1.25);
	File.Global.Add(TEXT("FarDimmingEnd"), 6000.);
	File.Global.Add(TEXT("RoomLights"), 1.);
	File.Global.Add(TEXT("CoreSize"), .4);
	File.Global.Add(TEXT("HandoffBand"), 20.);
	File.Global.Add(TEXT("NotAValue"), 3.);
	FKindValues Lamp;
	Lamp.Strength = .05f;
	Lamp.Height = .8f;
	Lamp.bTwinkle = false;
	Lamp.CoreStrength = 2.5f;
	Lamp.CoreSize = .3f;
	Lamp.HaloStrength = .5f;
	Lamp.HaloSize = 1.75f;
	Lamp.Name = TEXT("Yellow Lamp");
	File.Table.Kinds.Add(Key(0x020005D8, false), Lamp);
	FKindValues Lantern;
	Lantern.Size = 9.f;
	Lantern.CoreSize = .01f;
	Lantern.HaloStrength = 9.f;
	File.Table.Kinds.Add(Key(0x020005D8, true), Lantern);
	if (!TestTrue(TEXT("The file is written"), Write(First, File))) return false;
	FFile Back, Again;
	if (!TestTrue(TEXT("and read"), Read(First, Back))) return false;
	TestEqual(TEXT("The global values, without what is no variable"), Back.Global.Num(), 5);
	TestTrue(TEXT("with their numbers"), Back.Global.FindRef(TEXT("Strength")) == 1.25 && Back.Global.FindRef(TEXT("FarDimmingEnd")) == 6000. && Back.Global.FindRef(TEXT("RoomLights")) == 1.);
	TestEqual(TEXT("Two kinds: a setup outdoors and the same setup in a room"), Back.Table.Kinds.Num(), 2);
	const FKindValues Read1 = Back.Table.Of(0x020005D8, false);
	TestTrue(TEXT("A kind's values"), Read1.Strength == .05f && Read1.Size == 1.f && Read1.Height == .8f && !Read1.bTwinkle && Read1.Name == TEXT("Yellow Lamp"));
	TestTrue(TEXT("its core's and its halo's"), Read1.CoreStrength == 2.5f && Read1.CoreSize == .3f && Read1.HaloStrength == .5f && Read1.HaloSize == 1.75f);
	TestEqual(TEXT("A value past its range is brought into it"), Back.Table.Of(0x020005D8, true).Size, SizeHigh);
	TestTrue(TEXT("a core's and a halo's too"), Back.Table.Of(0x020005D8, true).CoreSize == CoreSizeLow && Back.Table.Of(0x020005D8, true).HaloStrength == PartStrengthHigh);
	TestTrue(TEXT("A core's strength goes to 10, a halo's to 4"), CoreStrengthHigh == 10.f && PartStrengthHigh == 4.f);
	TestTrue(TEXT("A written file is of this version, and its kinds are tuned unless they say not"), Back.Version == FileVersion && Read1.bTuned);
	const FKindValues Missing = Back.Table.Of(0x02000624, false);
	TestTrue(TEXT("A kind missing from the file takes 1 and on"), Missing.SameValues(FKindValues()) && Missing.Strength == 1.f && Missing.Size == 1.f && Missing.Height == 1.f && Missing.bTwinkle && Missing.Name.IsEmpty());
	TestTrue(TEXT("Saved again"), Write(Second, Back) && Read(Second, Again));
	TestTrue(TEXT("and read again: the same"), Again.Global.OrderIndependentCompareEqual(Back.Global) && Again.Table.Kinds.Num() == 2 && Again.Table.Of(0x020005D8, false).SameValues(Read1)
		&& Again.Table.Of(0x020005D8, true).SameValues(Back.Table.Of(0x020005D8, true)));
	FFile None;
	TestFalse(TEXT("A file that is not there is not read"), Read(Folder / TEXT("PersonalFarLightsNoSuchFile.json"), None));

	// The client's own file: in Data/Personal, where the package check counts every file, with every global value.
	const FString Shipped = FilePath();
	TestTrue(TEXT("The client's file is Data/Personal/FarLights.json"), Shipped.EndsWith(TEXT("Data/Personal/FarLights.json")) && IFileManager::Get().FileExists(*Shipped));
	FFile Ours;
	if (TestTrue(TEXT("It reads"), Read(Shipped, Ours)))
		for (const TCHAR* Name : GlobalNames())
			// These came after the file was saved: they take the code's defaults until the next Save.
			if (const FString Value = Name; Value != TEXT("DoorLightDistance") && Value != TEXT("DayStrength") && Value != TEXT("DayHalo"))
				TestTrue(FString::Printf(TEXT("It has %s"), Name), Ours.Global.Contains(Name));
	TestEqual(TEXT("Thirty-three global values"), GlobalNames().Num(), 33);
	TestEqual(TEXT("The client's file has every kind's core and halo: version 2"), Ours.Version, FileVersion);

	// Load and Save with the live values; everything is put back at the end.
	struct FSaved { IConsoleVariable* Variable; FString Value; };
	TArray<FSaved> Saved;
	TArray<FString> VariableNames = {TEXT("KindStrength"), TEXT("KindSize"), TEXT("KindHeight"), TEXT("KindTwinkle"), TEXT("KindCoreStrength"), TEXT("KindCoreSize"), TEXT("KindHaloStrength"), TEXT("KindHaloSize")};
	for (const TCHAR* Name : GlobalNames()) VariableNames.Add(Name);
	for (const FString& Name : VariableNames)
	{
		IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*(TEXT("personal.FarLights.") + Name));
		if (!TestNotNull(*Name, Variable)) return false;
		Saved.Add({Variable, Variable->GetString()});
	}
	const FTable TableBefore = *Current();
	const FTuned TunedBefore = Tuned();
	IConsoleVariable* TunedText = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.Tuned"));
	const FString TextBefore = TunedText->GetString();
	ON_SCOPE_EXIT
	{
		Untune();
		Replace(FTable(TableBefore));
		if (TunedBefore.bSet) Tune(TunedBefore.Setup, TunedBefore.bRoom, TextBefore);
		for (const FSaved& S : Saved) S.Variable->Set(*S.Value, ECVF_SetByConsole);
	};
	Untune();
	TestFalse(TEXT("A file that cannot be read changes nothing"), Load(Folder / TEXT("PersonalFarLightsNoSuchFile.json")));
	// An old file, from before the core's, the halo's and the handoff's values: all of them at the code's defaults, whatever they were.
	{
		const FString Old = TEXT("{\"version\": 1, \"global\": {\"Strength\": 0.7}, \"kinds\": [{\"setup\": \"02000705\", \"room\": false, \"name\": \"Yellow Flame\", \"strength\": 0.1, \"size\": 1, \"height\": 1, \"twinkle\": true}]}");
		for (const TCHAR* Name : {TEXT("CoreStrength"), TEXT("CoreSize"), TEXT("HaloStrength"), TEXT("HaloSize"), TEXT("Handoff"), TEXT("HandoffBand"), TEXT("HandoffTime"), TEXT("NearLightDistance"), TEXT("NearLightCount")})
			IConsoleManager::Get().FindConsoleVariable(*(FString(TEXT("personal.FarLights.")) + Name))->Set(TEXT("3"), ECVF_SetByConsole);
		if (!TestTrue(TEXT("An old file loads"), FFileHelper::SaveStringToFile(Old, *Second) && Load(Second))) return false;
		const FSettings Then = Settings();
		TestTrue(TEXT("with its own values"), Then.Strength == .7f && Current()->Of(0x02000705, false).Strength == .1f);
		TestTrue(TEXT("and the defaults for the new ones"), Then.CoreStrength == 1.f && Then.CoreSize == 1.f && Then.HaloStrength == 1.f && Then.HaloSize == 1.f && Then.Handoff == 0.f && Then.HandoffBand == 10.f && Then.HandoffTime == .5f && Then.NearDistance == 100.f && Then.NearCount == 32);
		TestEqual(TEXT("The live table knows it came from a version 1 file"), LoadedVersion(), 1);
		const FKindValues Kind = Current()->Of(0x02000705, false);
		TestTrue(TEXT("its kinds' too"), Kind.CoreStrength == 1.f && Kind.CoreSize == 1.f && Kind.HaloStrength == 1.f && Kind.HaloSize == 1.f);
	}
	IConsoleVariable* Halo = IConsoleManager::Get().FindConsoleVariable(TEXT("personal.FarLights.RoomLightHalo"));
	Halo->Set(TEXT("3"), ECVF_SetByConsole);
	if (!TestTrue(TEXT("Load"), Load(First))) return false;
	TestEqual(TEXT("A value the file does not have is at the code's default"), Halo->GetFloat(), 1.f);
	const FSettings Loaded = Settings();
	TestTrue(TEXT("The file's global values are the variables' values"), Loaded.Strength == 1.25f && Loaded.FarDimmingEnd == 6000.f && Loaded.RoomLights == 1);
	TestTrue(TEXT("and its kinds the live table"), Current()->Kinds.Num() == 2 && Current()->Of(0x020005D8, false).Strength == .05f);
	TestTrue(TEXT("The rules take the table"), Rules(Loaded).Table == Current());

	// Tuning: the kind's values in the kind variables; a change of them is the kind's.
	IConsoleVariable* KindStrength = Saved[0].Variable;
	IConsoleVariable* KindTwinkle = Saved[3].Variable;
	TestTrue(TEXT("No kind is tuned at first"), !Tuned().bSet && TunedText->GetString().StartsWith(TEXT("None")));
	Tune(0x020005D8, false, TEXT("Yellow Lamp 020005D8 (outdoor, 451), flame"));
	TestTrue(TEXT("Tuned: the kind's line"), Tuned().bSet && Tuned().Setup == 0x020005D8 && !Tuned().bRoom && TunedText->GetString() == TEXT("Yellow Lamp 020005D8 (outdoor, 451), flame"));
	TestTrue(TEXT("and its values in the kind variables"), KindStrength->GetFloat() == .05f && KindTwinkle->GetInt() == 0 && Saved[2].Variable->GetFloat() == .8f
		&& Saved[4].Variable->GetFloat() == 2.5f && Saved[5].Variable->GetFloat() == .3f && Saved[6].Variable->GetFloat() == .5f && Saved[7].Variable->GetFloat() == 1.75f);
	const FTablePtr BeforeChange = Current();
	Sync();
	TestTrue(TEXT("Nothing changed: the same table"), Current() == BeforeChange);
	KindStrength->Set(TEXT("0.4"), ECVF_SetByConsole);
	KindTwinkle->Set(TEXT("1"), ECVF_SetByConsole);
	Saved[7].Variable->Set(TEXT("2.5"), ECVF_SetByConsole);
	Sync();
	TestEqual(TEXT("Kind Halo Size is the kind's, too"), Current()->Of(0x020005D8, false).HaloSize, 2.5f);
	TestTrue(TEXT("A slider moved: a new table with the kind's new values, at once"), Current() != BeforeChange && Current()->Of(0x020005D8, false).Strength == .4f && Current()->Of(0x020005D8, false).bTwinkle);
	TestEqual(TEXT("The old table is as it was"), BeforeChange->Of(0x020005D8, false).Strength, .05f);
	TestEqual(TEXT("The kind keeps its name"), Current()->Of(0x020005D8, false).Name, FString(TEXT("Yellow Lamp")));
	// A kind that was not in the file: tuned at 1 and on, and in the table once it is changed.
	Tune(0x02000624, false, TEXT("Brazier 02000624 (outdoor, 69), flame"));
	TestTrue(TEXT("A kind not in the file starts at 1"), KindStrength->GetFloat() == 1.f && Current()->Kinds.Num() == 2);
	KindStrength->Set(TEXT("7"), ECVF_SetByConsole);
	Sync();
	TestEqual(TEXT("Changed: it is in the table, within its range"), Current()->Of(0x02000624, false).Strength, StrengthHigh);
	TestEqual(TEXT("Three kinds now"), Current()->Kinds.Num(), 3);
	// Apply to Untuned Kinds: the tuned kind's core and halo to the kinds of its sort that were not tuned by hand.
	{
		FKindValues Worked;
		Worked.bTuned = false;
		Worked.Strength = .2f;
		SetKind(0x02000705, false, Worked);
		SetKind(0x0200027E, true, Worked);
		Tune(0x020005D8, false, TEXT("Yellow Lamp 020005D8 (outdoor, 451), flame"));
		TestEqual(TEXT("Apply to Untuned Kinds: one kind outdoors is not tuned"), ApplyToUntuned(), 1);
		const FKindValues Taken = Current()->Of(0x02000705, false), Brazier = Current()->Of(0x02000624, false);
		TestTrue(TEXT("It has the tuned kind's core and halo"), Taken.CoreStrength == 2.5f && Taken.CoreSize == .3f && Taken.HaloStrength == .5f && Taken.HaloSize == 2.5f);
		TestTrue(TEXT("its own strength, and it is still not tuned"), Taken.Strength == .2f && !Taken.bTuned);
		TestTrue(TEXT("A tuned kind is left alone"), Brazier.CoreStrength == 1.f && Brazier.HaloSize == 1.f && Brazier.bTuned);
		TestTrue(TEXT("and a room kind, from an outdoor one"), Current()->Of(0x0200027E, true).CoreStrength == 1.f);
		Tune(0x02000624, false, TEXT("Brazier 02000624 (outdoor, 69), flame"));
		Untune();
		TestEqual(TEXT("With no kind tuned it does nothing"), ApplyToUntuned(), -1);
		FTable Without = *Current();
		Without.Kinds.Remove(Key(0x02000705, false));
		Without.Kinds.Remove(Key(0x0200027E, true));
		Replace(MoveTemp(Without));
		Tune(0x02000624, false, TEXT("Brazier 02000624 (outdoor, 69), flame"));
	}

	// Save: the variables and the table; a kind with no name gets the one read from the data.
	Saved[8].Variable->Set(TEXT("0.75"), ECVF_SetByConsole);
	if (!TestTrue(TEXT("Save"), Save(Second, [](uint32 Setup, bool) { return Setup == 0x02000624 ? FString(TEXT("Brazier")) : FString(); }))) return false;
	FFile Kept;
	if (!TestTrue(TEXT("The saved file reads"), Read(Second, Kept))) return false;
	TestEqual(TEXT("It has every global value"), Kept.Global.Num(), GlobalNames().Num());
	TestTrue(TEXT("as the variables have them"), Kept.Global.FindRef(TEXT("Strength")) == .75 && Kept.Global.FindRef(TEXT("FarDimmingEnd")) == 6000. && Kept.Global.FindRef(TEXT("RoomLights")) == 1.);
	TestTrue(TEXT("It is of this version"), Kept.Version == FileVersion && Kept.Table.Of(0x02000624, false).bTuned);
	TestTrue(TEXT("and the tuned kinds"), Kept.Table.Kinds.Num() == 3 && Kept.Table.Of(0x020005D8, false).Strength == .4f && Kept.Table.Of(0x02000624, false).Strength == StrengthHigh);
	TestEqual(TEXT("The new kind's name is the data's"), Kept.Table.Of(0x02000624, false).Name, FString(TEXT("Brazier")));
	// Reset tab: back to the file's values, the tuned kind's sliders with them.
	Saved[8].Variable->Set(TEXT("3"), ECVF_SetByConsole);
	KindStrength->Set(TEXT("0.1"), ECVF_SetByConsole);
	Sync();
	TestTrue(TEXT("Reload"), Load(Second));
	TestTrue(TEXT("The variables are the file's again"), Settings().Strength == .75f && KindStrength->GetFloat() == StrengthHigh && Current()->Of(0x02000624, false).Strength == StrengthHigh);
	return !HasAnyErrors();
}

/** The material file loads by its path and has this code, the defaults and the client's fog values. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalFarLightsMaterialTest, "ACE.Personal.FarLights.Material", PersonalFarLightsTests::Flags)
bool FPersonalFarLightsMaterialTest::RunTest(const FString& Parameters)
{
	using namespace PersonalFarLightsTests;
	UMaterial* Material = LoadObject<UMaterial>(nullptr, MaterialPath);
	if (!TestNotNull(TEXT("The material file loads"), Material)) return false;
	TestEqual(TEXT("A surface material"), int32(Material->MaterialDomain), int32(MD_Surface));
	TestEqual(TEXT("Additive"), int32(Material->GetBlendMode()), int32(BLEND_Additive));
	TestTrue(TEXT("Drawn with the world, before the tonemapper; the depth is tested in its code"), Material->TranslucencyPass == MTP_BeforeDOF && Material->bDisableDepthTest);
	const FSettings Default;
	const TPair<const TCHAR*, float> Scalars[] = {{TEXT("SizeScale"), Default.Size}, {TEXT("LowestPixels"), Default.LowestPixels},
		{TEXT("FogHalo"), Default.FogHalo}, {TEXT("Twinkle"), Default.Twinkle}, {TEXT("TwinkleSpeed"), Default.TwinkleSpeed}, {TEXT("TwinkleShare"), Default.TwinkleShare}, {TEXT("FogDimming"), Default.FogDimming},
		{TEXT("FarDimming"), Default.FarDimming}, {TEXT("FarStart"), Default.FarDimmingStart * 100.f}, {TEXT("FarEnd"), Default.FarDimmingEnd * 100.f}, {TEXT("LightGain"), Default.Strength}, {TEXT("FlameCoreGain"), Default.Strength}, {TEXT("FlameHaloGain"), Default.Strength},
		{TEXT("CoreStrength"), Default.CoreStrength}, {TEXT("CoreSize"), Default.CoreSize}, {TEXT("HaloStrength"), Default.HaloStrength}, {TEXT("HaloSize"), Default.HaloSize},
		{TEXT("DepthSoft"), DepthSoftMeters * 100.f}, {TEXT("RoomHalo"), Default.RoomHalo}, {TEXT("WallsEnd"), WallsEnd(8) * 100.f}};
	for (const auto& Scalar : Scalars)
	{
		float Value = -1.f;
		if (TestTrue(FString::Printf(TEXT("It has %s"), Scalar.Key), Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Scalar.Key), Value)))
			TestEqual(FString::Printf(TEXT("%s has its default"), Scalar.Key), Value, Scalar.Value, 1e-4f);
	}
	float Reach = 0.f;
	TestFalse(TEXT("The far dimming no longer ends at the far terrain's reach"), Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("FarReach")), Reach));
#if WITH_EDITOR
	TArray<FString> Codes;
	int32 FogValues = 0;
	for (const UMaterialExpression* Expression : Material->GetExpressions())
	{
		if (const auto* Found = Cast<UMaterialExpressionCustom>(Expression)) Codes.Add(Found->Code);
		if (const auto* Value = Cast<UMaterialExpressionCollectionParameter>(Expression))
		{
			const bool bRight = Value->Collection && Value->Collection->GetPathName() == PersonalSkyVisibility::FogValuesPath && Value->ParameterId.IsValid() && Value->Collection->GetParameterId(Value->ParameterName) == Value->ParameterId;
			TestTrue(FString::Printf(TEXT("%s is the client's fog value"), *Value->ParameterName.ToString()), bRight);
			++FogValues;
		}
	}
	TestEqual(TEXT("Fog values: three for each of the three nodes"), FogValues, 9);
	TestEqual(TEXT("Three custom nodes"), Codes.Num(), 3);
	TestTrue(TEXT("The file is made from this code (else run the PersonalFarLightsMaterial commandlet)"),
		Codes.Contains(PersonalFarLightsMaterial::VertexCode()) && Codes.Contains(PersonalFarLightsMaterial::PixelCode()) && Codes.Contains(PersonalFarLightsMaterial::CarriedCode()));
#endif
	return !HasAnyErrors();
}
#endif
