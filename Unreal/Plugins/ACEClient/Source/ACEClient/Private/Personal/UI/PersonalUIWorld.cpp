#include "Personal/UI/PersonalUIWorld.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIHousePage.h"
#include "ACEClientSubsystem.h"
#include "ACEPlayerController.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapView.h"
#include "Personal/UI/PersonalUITargetBar.h"

namespace PersonalUIWorldData
{
	const TCHAR* const SettingsSection = TEXT("Personal.UI");
	const TCHAR* const ZoomKey = TEXT("MapZoomMeters");
	const TCHAR* const DungeonZoomKey = TEXT("MapDungeonZoomMeters");
	constexpr int32 NumShow = int32(PersonalUIWorld::EShow::Count);

	const TCHAR* ShowKey(PersonalUIWorld::EShow Which)
	{
		static const TCHAR* Keys[NumShow] = {TEXT("MapShowTowns"), TEXT("MapShowPortals"), TEXT("MapShowPointsOfInterest"), TEXT("MapShowLabels"),
			TEXT("MapShowActiveRoute"), TEXT("MapShowDungeonLayout"), TEXT("MapShowFillWalkableAreas")};
		return Keys[int32(Which)];
	}

	struct FState
	{
		bool bLoaded = false;
		bool bShow[NumShow] = {};
		FString Filter;
		int32 SettingsSerial = 0;
		double Zoom = PersonalUIDefaultLayout::IsEnabled() ? PersonalUIWorld::GvbzZoomMeters : PersonalUIWorld::DefaultZoomMeters;
		double DungeonZoom = PersonalUIDefaultLayout::IsEnabled() ? PersonalUIWorld::GvbzDungeonZoomMeters : PersonalUIWorld::DefaultDungeonZoomMeters;
		bool bFollow = true;
		FVector2D Center = FVector2D::ZeroVector;
		int32 ViewSerial = 0;
		TOptional<FACEPosition> TestPlayer;
		TOptional<FString> TestDateTime;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	/** The settings, read once. */
	FState& Loaded()
	{
		FState& S = State();
		if (!S.bLoaded)
		{
			S.bLoaded = true;
			for (int32 I = 0; I < NumShow; ++I)
			{
				const PersonalUIWorld::EShow Which = PersonalUIWorld::EShow(I);
				S.bShow[I] = PersonalUIWorld::ShowDefault(Which);
				if (GConfig)
				{
					GConfig->GetBool(SettingsSection, ShowKey(Which), S.bShow[I], GGameUserSettingsIni);
				}
			}
			if (GConfig)
			{
				GConfig->GetDouble(SettingsSection, ZoomKey, S.Zoom, GGameUserSettingsIni);
				GConfig->GetDouble(SettingsSection, DungeonZoomKey, S.DungeonZoom, GGameUserSettingsIni);
			}
			S.Zoom = FMath::Clamp(S.Zoom, PersonalUIWorld::MinZoomMeters, 4.0 * PersonalUIWorld::WorldMeters);
			S.DungeonZoom = FMath::Clamp(S.DungeonZoom, PersonalUIWorld::MinDungeonZoomMeters, PersonalUIWorld::MaxDungeonZoomMeters);
		}
		return S;
	}
}

namespace PersonalUIWorld
{
using namespace PersonalUIWorldData;

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Log, TEXT("PersonalUIMap: %s"), *Text);
}

FACEPosition Player()
{
	const FState& S = State();
	if (S.TestPlayer.IsSet())
	{
		return S.TestPlayer.GetValue();
	}
	FACEPosition P;
	UACEClientSubsystem* Client = PersonalUITargetBar::Client();
	if (!Client)
	{
		return P;
	}
	// As UACEPluginSubsystem::WaypointPlayerPosition.
	const UGameInstance* GI = Client->GetGameInstance();
	if (const AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr)
	{
		if (PC->TryGetLocallyPredictedPosition(P))
		{
			return P;
		}
	}
	return Client->GetPlayerPosition();
}

bool IsIndoors(const FACEPosition& Position)
{
	return Position.IsValid() && (uint32(Position.CellId) & 0xFFFFu) >= 0x100u;
}

void DerethDateTime(FString& OutDate, FString& OutTime)
{
	OutDate.Reset();
	OutTime.Reset();
	const FState& S = State();
	FString Text;
	if (S.TestDateTime.IsSet())
	{
		Text = S.TestDateTime.GetValue();
	}
	else if (const UACEClientSubsystem* Client = PersonalUITargetBar::Client())
	{
		Text = FPersonalNewInterface::DerethDateTime(PersonalUIHud::Binder(), Client->GetGameTimeTicks());
	}
	// "<Month> <day>, <year> P.Y.  <hour>": the hour's name comes after the two spaces.
	if (!Text.Split(TEXT("  "), &OutDate, &OutTime))
	{
		OutDate = Text;
	}
	OutDate.TrimStartAndEndInline();
	OutTime.TrimStartAndEndInline();
}

void SetPlayerForTests(TOptional<FACEPosition> Position)
{
	State().TestPlayer = Position;
}

void SetDateTimeForTests(TOptional<FString> Text)
{
	State().TestDateTime = Text;
}

const TCHAR* ShowLabel(EShow Which)
{
	static const TCHAR* Labels[NumShow] = {TEXT("Towns"), TEXT("Portals"), TEXT("Points of Interest"), TEXT("Labels"), TEXT("Active Route"), TEXT("Dungeon Layout"),
		TEXT("Fill Walkable Areas")};
	return Labels[int32(Which)];
}

bool ShowDefault(EShow Which)
{
	// Every one on, Points of Interest and Fill Walkable Areas too: gvbz's default (2026-12-16).
	return PersonalUIDefaultLayout::IsEnabled() || (Which != EShow::PointsOfInterest && Which != EShow::FillWalkableAreas);
}

bool Show(EShow Which)
{
	return Loaded().bShow[int32(Which)];
}

void SetShow(EShow Which, bool bOn, const TCHAR* Why)
{
	FState& S = Loaded();
	if (S.bShow[int32(Which)] == bOn)
	{
		return;
	}
	S.bShow[int32(Which)] = bOn;
	++S.SettingsSerial;
	if (GConfig)
	{
		GConfig->SetBool(PersonalUIWorldData::SettingsSection, ShowKey(Which), bOn, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	Log(FString::Printf(TEXT("show '%s' %s (%s)"), ShowLabel(Which), bOn ? TEXT("on") : TEXT("off"), Why));
}

const FString& Filter()
{
	return State().Filter;
}

void SetFilter(const FString& Text)
{
	FState& S = State();
	if (S.Filter != Text)
	{
		S.Filter = Text;
		++S.SettingsSerial;
	}
}

int32 SettingsSerial()
{
	return State().SettingsSerial;
}

double ZoomMeters(bool bDungeon)
{
	const FState& S = Loaded();
	return bDungeon ? S.DungeonZoom : S.Zoom;
}

void SetZoomMeters(bool bDungeon, double Meters, const TCHAR* Why)
{
	FState& S = Loaded();
	if (!FMath::IsFinite(Meters))
	{
		return;
	}
	double& Kept = bDungeon ? S.DungeonZoom : S.Zoom;
	// The wide end of the world's zoom depends on the page's area (the whole world in it); the page asks for no more than that.
	const double Clamped = bDungeon ? FMath::Clamp(Meters, MinDungeonZoomMeters, MaxDungeonZoomMeters) : FMath::Clamp(Meters, MinZoomMeters, 4.0 * WorldMeters);
	if (Kept == Clamped)
	{
		return;
	}
	Kept = Clamped;
	++S.ViewSerial;
	if (GConfig)
	{
		GConfig->SetDouble(PersonalUIWorldData::SettingsSection, bDungeon ? DungeonZoomKey : ZoomKey, Clamped, GGameUserSettingsIni);
		// Written with the next flush of the settings (a wheel turn is many steps); Why is for the log of a deliberate change.
	}
	if (Why && *Why)
	{
		Log(FString::Printf(TEXT("zoom %.0f m across%s (%s)"), Clamped, bDungeon ? TEXT(" (dungeon)") : TEXT(""), Why));
	}
}

bool IsFollowing()
{
	return State().bFollow;
}

FVector2D Center()
{
	FState& S = State();
	if (S.bFollow)
	{
		const FACEPosition P = Player();
		if (P.IsValid())
		{
			// Kept, so the view stays where the character was when it leaves the world or the follow ends.
			S.Center = ACEWaypoint::Coordinates(P);
		}
	}
	return S.Center;
}

void SetCenter(FVector2D Map)
{
	FState& S = State();
	const FBox2D World = PersonalUIMap::World();
	Map = FVector2D(FMath::Clamp(Map.X, World.Min.X, World.Max.X), FMath::Clamp(Map.Y, World.Min.Y, World.Max.Y));
	if (S.bFollow || S.Center != Map)
	{
		S.bFollow = false;
		S.Center = Map;
		++S.ViewSerial;
	}
}

void CenterOn(FVector2D Map, const TCHAR* Why)
{
	SetCenter(Map);
	Log(FString::Printf(TEXT("the view is centered on %s (%s)"), *ACEWaypoint::Format(Map), Why));
}

void CenterOnCharacter(const TCHAR* Why)
{
	FState& S = State();
	if (!S.bFollow)
	{
		S.bFollow = true;
		++S.ViewSerial;
		Log(FString::Printf(TEXT("the view follows the character again (%s)"), Why));
	}
}

void StopFollowing(const TCHAR* Why)
{
	FState& S = State();
	if (S.bFollow)
	{
		// The middle stays where the character is now.
		SetCenter(Center());
		Log(FString::Printf(TEXT("the view no longer follows the character (%s)"), Why));
	}
}

int32 ViewSerial()
{
	return State().ViewSerial;
}

bool IsCompassShown()
{
	return PersonalUIHud::MapState().bCompassShown;
}

void SetCompassShown(bool bShown, const TCHAR* Why)
{
	PersonalUIHud::FMapState Kept = PersonalUIHud::MapState();
	if (Kept.bCompassShown != bShown)
	{
		Kept.bCompassShown = bShown;
		PersonalUIHud::SetMapState(Kept);
		Log(FString::Printf(TEXT("the Compass's show state is %s (%s)"), bShown ? TEXT("on") : TEXT("off"), Why));
	}
}

void GoTo(FVector2D Coordinates, const FString& Name, uint32 DungeonLandblock, const TCHAR* Why)
{
	if (PersonalUIMapDestination::Set(Coordinates, Name, DungeonLandblock, Why))
	{
		CenterOn(Coordinates, Why);
	}
}

void Tick(float DeltaTime)
{
	PersonalUIMapDestination::Tick();
	PersonalUIAtlas::Tick();
	// Housing windows: the house's facts (the one query on entering the world, the map's house mark).
	PersonalUIHousing::Tick();
}

FString Describe()
{
	const FState& S = Loaded();
	const FACEPosition P = Player();
	FString Shown;
	for (int32 I = 0; I < NumShow; ++I)
	{
		Shown += FString::Printf(TEXT("%s%s"), I ? TEXT(", ") : TEXT(""), S.bShow[I] ? ShowLabel(EShow(I)) : *FString::Printf(TEXT("(%s)"), ShowLabel(EShow(I))));
	}
	return FString::Printf(TEXT("character %s; destination %s%s%s, %s; view %s at %s, %.0f m across (dungeon %.0f m); compass %s; filter '%s'; show: %s; atlas %d places"),
		P.IsValid() ? *ACEWaypoint::Format(ACEWaypoint::Coordinates(P)) : TEXT("not in the world"),
		PersonalUIMapDestination::Has() ? *PersonalUIMapDestination::CoordinatesText() : TEXT("none"),
		PersonalUIMapDestination::Get().Name.IsEmpty() ? TEXT("") : TEXT(" "), *PersonalUIMapDestination::Get().Name,
		PersonalUIMapDestination::Has() ? *PersonalUIMapDestination::DistanceText(P) : TEXT("no distance"),
		S.bFollow ? TEXT("follows") : TEXT("kept"), *ACEWaypoint::Format(Center()), S.Zoom, S.DungeonZoom, IsCompassShown() ? TEXT("on") : TEXT("off"), *S.Filter, *Shown,
		PersonalUIAtlas::Places().Num());
}

void ResetForTests()
{
	State() = FState();
}
}
