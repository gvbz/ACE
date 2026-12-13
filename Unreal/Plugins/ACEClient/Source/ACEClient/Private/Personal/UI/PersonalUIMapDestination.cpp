#include "Personal/UI/PersonalUIMapDestination.h"
#include "ACETypes.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIPluginBar.h"

namespace PersonalUIMapDestinationData
{
	struct FState
	{
		bool bHas = false;
		FPersonalUIMapDestination Value;
		int32 Serial = 0;
		/** The character the destination was read for, and the hub's serial then. */
		FString Character;
		int32 HudSerial = -1;

		// The watch on the plugin host.
		bool bWatching = false;
		double NextLook = 0.0;
		/** What the host had when the watch began: not a plugin's. */
		bool bBaseHas = false;
		FVector2D BasePoint = FVector2D::ZeroVector;
		uint32 BaseDungeon = 0;
		/** What the host had at the last look. */
		bool bLastHas = false;
		FVector2D LastPoint = FVector2D::ZeroVector;
		uint32 LastDungeon = 0;

		TFunction<bool(FVector2D&, uint32&)> TestSource;
		TFunction<double()> TestNow;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Log, TEXT("PersonalUIMap: destination %s"), *Text);
	}

	bool ReadHost(FVector2D& Point, uint32& Dungeon)
	{
		FState& S = State();
		if (S.TestSource)
		{
			return S.TestSource(Point, Dungeon);
		}
		const UACEPluginSubsystem* Host = PersonalUIPluginBar::PluginHost();
		return Host && Host->GetWaypoint(Point, Dungeon);
	}

	void Save()
	{
		const FState& S = State();
		PersonalUIHud::FMapState Kept = PersonalUIHud::MapState();
		Kept.bHasDestination = S.bHas;
		Kept.East = S.bHas ? S.Value.Coordinates.X : 0.0;
		Kept.North = S.bHas ? S.Value.Coordinates.Y : 0.0;
		Kept.Name = S.bHas ? S.Value.Name : FString();
		Kept.DungeonLandblock = S.bHas ? S.Value.DungeonLandblock : 0;
		PersonalUIHud::SetMapState(Kept);
	}

	bool InWorld(FVector2D Point)
	{
		// Waypoint's own bound (UACEPluginSubsystem::SetWaypoint).
		return FMath::IsFinite(Point.X) && FMath::IsFinite(Point.Y) && FMath::Abs(Point.X) <= 102.0 && FMath::Abs(Point.Y) <= 102.0;
	}

	/** The current character's saved destination, when the character changed or the file was read again. */
	void SyncCharacter()
	{
		FState& S = State();
		const FString Key = PersonalUIHud::CharacterKey();
		const int32 HudSerial = PersonalUIHud::ChatStateSerial();
		if (Key.IsEmpty() || (Key == S.Character && HudSerial == S.HudSerial))
		{
			return;
		}
		S.Character = Key;
		S.HudSerial = HudSerial;
		const PersonalUIHud::FMapState Kept = PersonalUIHud::MapState();
		FPersonalUIMapDestination Read;
		Read.Coordinates = FVector2D(Kept.East, Kept.North);
		Read.Name = Kept.Name;
		Read.DungeonLandblock = Kept.DungeonLandblock;
		const bool bHas = Kept.bHasDestination && InWorld(Read.Coordinates);
		if (bHas != S.bHas || (bHas && !(Read == S.Value)))
		{
			S.bHas = bHas;
			S.Value = bHas ? Read : FPersonalUIMapDestination();
			++S.Serial;
		}
		Log(FString::Printf(TEXT("for '%s': %s"), *Key, bHas ? *ACEWaypoint::Format(S.Value.Coordinates) : TEXT("none")));
	}

	void Watch()
	{
		FState& S = State();
		const double Now = S.TestNow ? S.TestNow() : FPlatformTime::Seconds();
		if (S.bWatching && Now < S.NextLook)
		{
			return;
		}
		S.NextLook = Now + PersonalUIMapDestination::WatchSeconds;
		FVector2D Point = FVector2D::ZeroVector;
		uint32 Dungeon = 0;
		const bool bHas = ReadHost(Point, Dungeon);
		if (!S.bWatching)
		{
			S.bWatching = true;
			S.bBaseHas = S.bLastHas = bHas;
			S.BasePoint = S.LastPoint = Point;
			S.BaseDungeon = S.LastDungeon = Dungeon;
			return;
		}
		if (bHas == S.bLastHas && (!bHas || (Point == S.LastPoint && Dungeon == S.LastDungeon)))
		{
			return;
		}
		const auto IsBase = [&S](bool bHasIt, FVector2D P, uint32 D)
		{
			return bHasIt == S.bBaseHas && (!bHasIt || (P == S.BasePoint && D == S.BaseDungeon));
		};
		const bool bWasPlugins = !IsBase(S.bLastHas, S.LastPoint, S.LastDungeon);
		S.bLastHas = bHas;
		S.LastPoint = Point;
		S.LastDungeon = Dungeon;
		if (bHas && !IsBase(bHas, Point, Dungeon))
		{
			PersonalUIMapDestination::Set(Point, FString(), Dungeon, TEXT("taken over from a plugin"));
		}
		else if (bWasPlugins)
		{
			// The plugin's target is gone (its clear): the host shows nothing, or Waypoint's old profile target again.
			PersonalUIMapDestination::Clear(TEXT("a plugin cleared its destination"));
		}
	}
}

namespace PersonalUIMapDestination
{
using namespace PersonalUIMapDestinationData;

bool Has()
{
	return State().bHas;
}

const FPersonalUIMapDestination& Get()
{
	return State().Value;
}

bool Set(FVector2D Coordinates, const FString& Name, uint32 DungeonLandblock, const TCHAR* Why)
{
	if (!InWorld(Coordinates))
	{
		return false;
	}
	FState& S = State();
	FPersonalUIMapDestination Next;
	Next.Coordinates = Coordinates;
	Next.Name = Name;
	Next.DungeonLandblock = DungeonLandblock;
	if (S.bHas && S.Value == Next)
	{
		return true;
	}
	S.bHas = true;
	S.Value = MoveTemp(Next);
	++S.Serial;
	Save();
	Log(FString::Printf(TEXT("set to %s%s%s (%s)"), *ACEWaypoint::Format(Coordinates), Name.IsEmpty() ? TEXT("") : TEXT(" "), *Name, Why));
	return true;
}

bool SetFromText(const FString& Coordinates, const TCHAR* Why)
{
	FVector2D Point;
	return ACEWaypoint::Parse(Coordinates, Point) && Set(Point, FString(), 0, Why);
}

void Clear(const TCHAR* Why)
{
	FState& S = State();
	if (!S.bHas)
	{
		return;
	}
	S.bHas = false;
	S.Value = FPersonalUIMapDestination();
	++S.Serial;
	Save();
	Log(FString::Printf(TEXT("cleared (%s)"), Why));
}

int32 Serial()
{
	return State().Serial;
}

uint32 DungeonOf(const FACEPosition& Position)
{
	const uint32 Cell = uint32(Position.CellId);
	return (Cell & 0xFFFFu) >= 0x100u ? (Cell & 0xFFFF0000u) : 0u;
}

bool CanPointFrom(const FACEPosition& From)
{
	const FState& S = State();
	if (!S.bHas || !From.IsValid())
	{
		return false;
	}
	if (S.Value.DungeonLandblock != 0)
	{
		// SWaypointArrow (ACEWaypointPanel.cpp:371-372): a target tied to a dungeon, from that dungeon's landblock only.
		return S.Value.DungeonLandblock == (uint32(From.CellId) & 0xFFFF0000u);
	}
	// A destination outdoors, from indoors: a dungeon's own coordinates say nothing about the way there.
	return DungeonOf(From) == 0;
}

bool IsOnMap(bool bDungeonMap, uint32 DungeonLandblock)
{
	const FState& S = State();
	if (!S.bHas)
	{
		return false;
	}
	return S.Value.DungeonLandblock != 0 ? bDungeonMap && S.Value.DungeonLandblock == DungeonLandblock : !bDungeonMap;
}

TOptional<double> DistanceMeters(const FACEPosition& From)
{
	const FState& S = State();
	// No distance to a destination that cannot be pointed to; else the map distance times 240 (as Waypoint).
	if (!CanPointFrom(From))
	{
		return TOptional<double>();
	}
	return (S.Value.Coordinates - ACEWaypoint::Coordinates(From)).Size() * 240.0;
}

FString DistanceText(const FACEPosition& From)
{
	const TOptional<double> Meters = DistanceMeters(From);
	return Meters.IsSet() ? FString::Printf(TEXT("%s m"), *FText::AsNumber(FMath::RoundToInt(Meters.GetValue())).ToString()) : FString();
}

FString CoordinatesText()
{
	return State().bHas ? ACEWaypoint::Format(State().Value.Coordinates) : FString();
}

void Tick()
{
	SyncCharacter();
	Watch();
}

void SetWatchSourceForTests(TFunction<bool(FVector2D&, uint32&)> Source)
{
	FState& S = State();
	S.TestSource = MoveTemp(Source);
	S.bWatching = false;
}

void SetClockForTests(TFunction<double()> Now)
{
	State().TestNow = MoveTemp(Now);
}

void ResetForTests()
{
	State() = FState();
}
}
