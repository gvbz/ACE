#pragma once

#include "CoreMinimal.h"
#include "ACETypes.h"

class SWidget;

/** The World section's pages, in the tab row's order (the page index of PersonalUIMenu). */
enum class EPersonalUIWorldPage : uint8
{
	Map,
	Atlas,
	House,
};

/**
 * New interface, map build 2 (2026-12-04): the World section. What its pages share: where the character is, the Map page's view
 * (one for every window that shows the page), the Show options, the name filter, the Compass's show state, and the way a link or a
 * row sets the destination. The destination itself is PersonalUIMapDestination, the places PersonalUIAtlas, the map
 * FPersonalUIMapSource.
 *
 * Kept per computer (GameUserSettings.ini, [Personal.UI]): the zoom (MapZoomMeters, MapDungeonZoomMeters) and the Show options
 * (MapShowTowns and so on). Kept per character (UIHud.json, "Map"): the destination and the Compass's show state.
 */
namespace PersonalUIWorld
{
	// --- The character -----------------------------------------------------------------------------------------------------------
	/** The character's position as Waypoint reads it (the locally predicted one, else the client's); not valid outside the world. */
	FACEPosition Player();
	/** The character is indoors (a dungeon or a building's inside). */
	bool IsIndoors(const FACEPosition& Position);
	/** His calendar text, split: "Frostfell 29, 122 P.Y." and "Midsong". Empty outside the world. */
	void DerethDateTime(FString& OutDate, FString& OutTime);
	/** Tests: a position and a calendar text in place of the client's (unset: the client's). */
	void SetPlayerForTests(TOptional<FACEPosition> Position);
	void SetDateTimeForTests(TOptional<FString> Text);

	// --- The Show options --------------------------------------------------------------------------------------------------------
	enum class EShow : uint8
	{
		Towns,
		Portals,
		PointsOfInterest,
		Labels,
		ActiveRoute,
		DungeonLayout,
		FillWalkableAreas,
		Count,
	};
	/** The check box's text. */
	const TCHAR* ShowLabel(EShow Which);
	/** Points of Interest and Fill Walkable Areas are off by default, the others on. */
	bool ShowDefault(EShow Which);
	bool Show(EShow Which);
	void SetShow(EShow Which, bool bOn, const TCHAR* Why);
	/** Filter Map by Name: marks whose name contains it stay. Not saved. */
	const FString& Filter();
	void SetFilter(const FString& Text);
	/** Goes up when a Show option or the filter changes. */
	int32 SettingsSerial();

	// --- The Map page's view -----------------------------------------------------------------------------------------------------
	/** The zoom's ends in meters across the map area's width; the page clamps the wide end to the whole world in its area. */
	inline constexpr double MinZoomMeters = 100.0;
	inline constexpr double DefaultZoomMeters = 2000.0;
	/** gvbz's default (2026-12-16): 2000 m zoomed in ten steps of 1.25. */
	inline constexpr double GvbzZoomMeters = 214.7483648;
	/** The whole world across (204 map units of 240 m). */
	inline constexpr double WorldMeters = 204.0 * 240.0;
	/** Indoors with Dungeon Layout the page has a zoom of its own (a dungeon is a few hundred meters). */
	inline constexpr double MinDungeonZoomMeters = 30.0;
	inline constexpr double MaxDungeonZoomMeters = 2000.0;
	inline constexpr double DefaultDungeonZoomMeters = 300.0;
	/** gvbz's default (2026-12-16): 300 m zoomed in two steps of 1.25. */
	inline constexpr double GvbzDungeonZoomMeters = 192.0;
	/** One step of the zoom gems, and one notch of the wheel (Waypoint's 1.25). */
	inline constexpr double GemZoomFactor = 1.5;
	inline constexpr double WheelZoomFactor = 1.25;

	/** Meters across the map area's width. */
	double ZoomMeters(bool bDungeon);
	/** Kept between the ends above and saved. */
	void SetZoomMeters(bool bDungeon, double Meters, const TCHAR* Why);
	/** The view follows the character (it does until the Center gem turns it off, the map is dragged or a link centers it elsewhere). */
	bool IsFollowing();
	/** The map point at the view's middle: the character's while following and in the world, else the kept one. */
	FVector2D Center();
	/** A drag, or a zoom at the pointer while not following: the middle moves there and the view stops following. */
	void SetCenter(FVector2D Map);
	/** A link or an Atlas row: the view's middle goes to the place; the zoom is kept. */
	void CenterOn(FVector2D Map, const TCHAR* Why);
	/** The Center gem turned on: back to the character, following again. */
	void CenterOnCharacter(const TCHAR* Why);
	/** The Center gem turned off: the view stops following and stays where it is. */
	void StopFollowing(const TCHAR* Why);
	/** Goes up when the kept middle, the follow state or a zoom changes. */
	int32 ViewSerial();

	// --- The Compass's show state (the Compass itself is map build 3) -----------------------------------------------------------------
	bool IsCompassShown();
	void SetCompassShown(bool bShown, const TCHAR* Why);

	// --- Links -------------------------------------------------------------------------------------------------------------------
	/**
	 * What a click on an Atlas row, a Contracts link or a chat coordinate link does: the place becomes the destination and the Map
	 * page's view is centered on it. The Map page is not opened.
	 */
	void GoTo(FVector2D Coordinates, const FString& Name, uint32 DungeonLandblock, const TCHAR* Why);

	// --- The section ---------------------------------------------------------------------------------------------------------------
	TSharedRef<SWidget> MakePage(const FString& WindowId, EPersonalUIWorldPage Page);
	/** Tests: the page made last (SPersonalUIMapPage, SPersonalUIAtlasPage), while it lives. */
	TSharedPtr<SWidget> PageForTests(EPersonalUIWorldPage Page);
	/** Retail's World panel (the World key, Toggle House Panel, the toolbar's World button, the target window's gem) opens the section. */
	void RegisterTakeover();
	void UnregisterTakeover();
	/** Once a frame while the new interface is on. */
	void Tick(float DeltaTime);
	FString Describe();
	/**
	 * The console's where verb: a piece's middle in desktop pixels, for a real click, written to the log. Pieces: map (the map area's
	 * middle), map <coordinates> (that place on the map), gem <compass|in|out|center|clear>, row <n> (a Waypoints row), check <n>,
	 * filter; on the Atlas page: atlas row <n>, atlas search, atlas types, atlas import.
	 */
	void Where(const FString& What);
	void Log(const FString& Text);
	/** Tests: the settings read again from the file, the view as at a start. */
	void ResetForTests();
}
