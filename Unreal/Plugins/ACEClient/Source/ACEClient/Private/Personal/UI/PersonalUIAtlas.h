#pragma once

#include "CoreMinimal.h"
#include "Mods/ACEPluginSubsystem.h"

/**
 * New interface, map build 2 (2026-12-04): the atlas, the places the Map page marks and the Atlas page lists.
 *
 * The bundled places are a copy of Waypoint's GoArrow list (ClientMods/waypoint/locations.xml, 5,066 places) in the fork's own staged
 * data, Data/Personal/Atlas/locations.xml, with LICENSE_GOARROW.txt beside it. They are read with Waypoint's own parser
 * (ACEWaypointAtlas::ParseLocations), once, on a worker. Places the player imports are kept in an own file,
 * Saved/Personal/Atlas.json, and added to the bundled ones; a place with the same name, type and coordinates is not added twice.
 * Waypoint's own Saved/ClientPlugins/Waypoint/locations.json is neither read nor written.
 */
namespace PersonalUIAtlas
{
	/** Starts the load when it has not begun. Nothing waits on the game thread. */
	void EnsureLoaded();
	bool IsLoaded();
	/** Takes a finished load. Once a frame while the new interface is on; cheap when there is none. */
	void Tick();
	/** Goes up when the places change (the load, an import). */
	int32 Serial();
	/** Every place, by name (case ignored), then type, then coordinates. Empty until the load is done. */
	const TArray<FACEWaypointLandmark>& Places();
	/** Every type in the data, by name. */
	const TArray<FString>& Types();
	/** How many of the places are the bundled ones. */
	int32 BundledCount();
	int32 ImportedCount();

	/**
	 * Reads a GoArrow or Crossroads of Dereth file with ACEWaypointAtlas::ParseLocations and adds its places to the own file. False
	 * with the reason when the file cannot be read; OutAdded is how many places were new.
	 */
	bool ImportFile(const FString& Path, int32& OutAdded, FString& OutError);
	/** The same from the file's text. */
	bool ImportText(const FString& Xml, int32& OutAdded, FString& OutError);

	/** Waypoint's rule for the map (ACEWaypointPanel.cpp, RefreshMarkers): a portal is a type containing "Portal", or "Dungeon". */
	bool IsPortalType(const FString& Type);
	bool IsTownType(const FString& Type);

	FString BundledPath();
	FString SavedPath();
	/** Tests: other files (empty: the client's), everything read again at the next EnsureLoaded. */
	void SetPathsForTests(const FString& Bundled, const FString& Saved);
	/** Tests: waits for the load. */
	void WaitForTests();
	/** Milliseconds the last load took on its worker, and on the game thread to take it. */
	double LastLoadWorkerMs();
	double LastLoadGameThreadMs();
}
