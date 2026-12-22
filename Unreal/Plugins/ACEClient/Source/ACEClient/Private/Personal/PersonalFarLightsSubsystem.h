#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Personal/PersonalFarLights.h"
#include "Personal/PersonalFarLightsNear.h"
#include "Personal/PersonalWorldPack.h"
#include "Subsystems/WorldSubsystem.h"
#include "PersonalFarLightsSubsystem.generated.h"

class UACEDatSubsystem;
class UACEScriptComponent;
class UACETerrainPresenterComponent;
class UMaterial;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

/**
 * Far lights: reads the pack's light index and runs the DAT pass (room lights, flames, kinds) once, on a worker; makes the
 * sprite mesh for the area around the player on a worker each time the player enters another landblock; and keeps the
 * material's values current. It reads the kept values (FarLights.json) at start and serves the dashboard's tuning commands:
 * personal.FarLights.Select, SelectNearest, Previous, Next, Go, NextPlace, Save, Reload and ApplyToUntuned; and it says how the
 * nearest light of the tuned kind is drawn now (personal.FarLights.TunedDrawn). For the lit objects near the
 * player it works out each frame the share by which the far light and the client's own flame change over, and the core's by the
 * client's point light (PersonalFarLightsHandoff), gives the flame's to the client's script component and puts what is left into
 * the sprites. Outdoors it gives the client's near lights their reach and count and its door lights their distance; with the far lights off
 * too it keeps the engine's limits for them measured from the character (PersonalFarLightsNear).
 */
UCLASS()
class UPersonalFarLightsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Makes a kind the tuned one, by its number in the list, 1 the first. Each returns a line for the dashboard. */
	FString Select(int32 Number);
	/** The kind of the light nearest the character: outdoors of the outdoor lights, in a room of the room lights. */
	FString SelectNearest();
	/** The next kind (1) or the one before (-1), largest light first. */
	FString Step(int32 By);
	/** The @teleloc line to the nearest light of the tuned kind and, in a second line, its number (Place 1 of 18); or why there is none (not starting with @). */
	FString Go();
	/** The same to the next light of the tuned kind, nearest first from where Go or the first press was; after the last, the first again. */
	FString NextPlace();
	FString Save() const;
	FString Reload();
	FString ApplyToUntuned();
	/** Every lit object within Meters of the character into the log: its share, and what the client draws of it. */
	FString LogHandoff(float Meters) const;
	/** The light range in the world (PersonalLightRangeRow): every outdoor kind on the test grounds' sand, or none; or of one group (128A) every nth light from one on. A development command only. */
	FString PlaceRow(bool bPlace, const FString& OnlyGroup = FString(), int32 Every = 1, int32 From = 0, float Lowest = 1.5f);
	/** Of the placed row only these lights of a group, by their number in it: the others stay where they are, hidden. For pictures without neighbors. */
	void ShowRow(const FString& Group, const TSet<int32>& Numbers);
	/** A placed group: its name (128A), the point at its cut, and how many lights it has. */
	struct FRowGroup { FString Name; FVector2D Middle = FVector2D::ZeroVector; TArray<uint32> Setups; };
	const TArray<FRowGroup>& GetRowGroups() const { return RowGroups; }

private:
	friend class FPersonalFarLightsPassTest;
	friend class FPersonalFarLightsHandoffTest;
	friend class FPersonalFarLightsNearTest;
	friend class FPersonalFarLightsCoreTest;
	friend class FPersonalFarLightsDoorsTest;
	friend class FPersonalFarLightsEffectsTest;
	friend class FPersonalLoadCenterLampsTest;
	/** A lit object near the player with a flame: its share, and the client's script component once it is found. */
	struct FNearObject
	{
		/** The object's own place and where its flame is, in Unreal units. The distance to the character is measured to the flame. */
		FVector PlaceUnits = FVector::ZeroVector, FlameUnits = FVector::ZeroVector;
		uint32 Setup = 0;
		/** Meters from the character where its share reaches 0. */
		float Cut = 0.f;
		/** The client lights it with its setup's light in place of its glow card. */
		bool bPoint = false;
		/** The near shares, the flame's and the core's: PersonalFarLightsHandoff. */
		float Share = 0.f, Core = 0.f;
		TWeakObjectPtr<UACEScriptComponent> Component;
		/** What is left for the far light's halo and for its core, as the mesh has it. */
		uint8 Drawn = 255, DrawnCore = 255;
	};
	/** The shares after DeltaTime, into the components and, where one changed, into the sprites. From: the character (PersonalLoadCenter), in Unreal units. */
	void UpdateShares(float DeltaTime, const PersonalFarLights::FSettings& With, const FVector& From, float WorldScale);
	/** Every flame back to the client, and every far light whole again. */
	void ReleaseShares();
	/** What is left of each near sprite, into copies of its core's and its halo's brightness and of its colors. */
	void LeftOver(TArray<FVector2D>& Core, TArray<FVector2D>& Halo, TArray<FColor>& Colors) const;
	/** The shares in the mesh's second section. */
	void SendShares();
	/** Whether the camera's place is one whose near lights get the far lights' reach: outdoors, or a building's room with a view outside. */
	bool SeesOutside(const UACEDatSubsystem& Dat, uint32 Cell) const;
	/** A component that just made itself known: its object's share, before its first flame is drawn. */
	void Hear(UACEScriptComponent& Component, const FVector& PlaceUnits);
	using FIndexPtr = TSharedPtr<const PersonalFarLights::FIndex, ESPMode::ThreadSafe>;
	struct FBuilt
	{
		FIntPoint Center = FIntPoint(-1, -1);
		PersonalFarLights::FRules Rules;
		float WorldScale = 0.f;
		/** The light range's row as it was then. */
		int32 Row = 0;
		bool operator==(const FBuilt&) const = default;
	};
	void StartIndex(const FString& DatDirectory);
	void StartMesh(const FBuilt& Wanted);
	/** The material file's instance (or, in an editor build with personal.FarLights.Pass 1, the one made in code), once it is compiled; else null. */
	UMaterialInstanceDynamic* Prepare();
	void Show(bool bShow);
	FString Tune(int32 Kind);
	/** The dashboard's list of kinds, with the table's names. */
	void ShowKinds() const;
	/** The character's place in the world's meters; false before it has one. bOutRoom: it is in a room, not outdoors. */
	bool PlayerPlace(FVector& Out, bool* bOutRoom = nullptr) const;
	/** The line of the place the sequence is at. */
	FString SequenceLine() const;
	/** How the light of the tuned kind nearest From (the world's meters) is drawn now; empty with no tuned kind or no light of it. */
	FString DrawnNow(const FVector& From) const;
	/** The tuned kind's place in the index, or -1. */
	int32 TunedKind() const;

	UPROPERTY()
	TObjectPtr<UMaterial> Materials[2];
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> Instances[2];
	UPROPERTY()
	TObjectPtr<AActor> Actor;
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Mesh;
	TWeakObjectPtr<UACETerrainPresenterComponent> Presenter;

	PersonalWorldPack::FPackPtr Pack;
	FIndexPtr Index;
	FBuilt Built;
	bool bBuilding = false;
	bool bFailed = false;
	int32 Serial = 0;
	/** The light range's row: its objects and their far lights; empty unless personal.LightRange.Place was called. */
	TArray<TWeakObjectPtr<AActor>> RowActors;
	TArray<PersonalFarLights::FSprite> RowSprites, RowAll;
	/** Each actor's and each sprite's group and number in it. */
	TArray<TPair<FString, int32>> RowActorAt, RowSpriteAt;
	TArray<FRowGroup> RowGroups;
	int32 RowSerial = 0;

	TArray<FNearObject> NearObjects;
	/** For each sprite of the mesh's second section (the flames near the player), its object; that section's corners; and its sprites' cores and halos (FMesh), whole. */
	TArray<int32> NearSpriteObject;
	TArray<FVector> NearVertices;
	TArray<FColor> NearColors;
	TArray<FVector2D> NearCoreWhole, NearHaloWhole;
	PersonalFarLightsNear::FReach NearReach;
	bool bListening = false, bReleased = true;
	int32 SinceSearch = 0;
	/** Next Place: the tuned kind's places, nearest first from SequenceFrom, the one gone to last, and the kind they are of. */
	TArray<PersonalFarLights::FPlace> Sequence;
	FVector SequenceFrom = FVector::ZeroVector;
	int32 SequenceAt = 0, SequenceKind = INDEX_NONE;
	/** Night as the last tick had it, and when the drawn line is next worked out. */
	float LastNight = 0.f;
	double NextDrawn = 0.;
};
