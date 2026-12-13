#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackModel.h"

class SPersonalUIBackpackPage;
struct FPersonalUIBackpackArt;
class SWidget;
class UACEClientSubsystem;
class UACEUIResourceResolver;

/**
 * New interface, stage D2: the Backpack page in the game. Keeps every Backpack page (one per main menu window on Backpack) fed
 * with the same snapshot and the same open packs:
 * - reads the character's inventory from the client a few times a second while a page is open, and hands a page only what
 *   changed (the client's retail panel finds changes the same way: it compares the session's objects every frame; nothing in
 *   the client announces an inventory change, so no line in the client's files is needed);
 * - builds the item icons with the client's own icon builder (UACEUIResourceResolver), as the retail panel draws them;
 * - draws the character in a scene capture, facing front, lit as the retail paper doll and filling the model box
 *   (PersonalUIBackpackRig), again when what the character wears changes;
 * - reads the inventory when a page is made, so a page shows it from its first frame whatever opened it;
 * - keeps which packs are open per character and server in Saved/Personal/UIBackpack.json.
 * Console: personal.UI.Backpack pack <n> [0|1] (opens, closes or toggles the nth pack of the column, 1 is the main backpack),
 * personal.UI.Backpack retail (opens the retail inventory panel, for side-by-side checks), personal.UI.Backpack log, and the
 * stage D3 test commands that do on the page what the mouse does (select, use, menu, menupick, menuclose, drag, protectpack,
 * showprotected, rows, clear, escape, inventory; see the command's help). The actions are in PersonalUIBackpackControl.h.
 */
namespace PersonalUIBackpack
{
	/** Where the client comes from (the new interface's subsystem sets it). */
	void SetClientSource(TFunction<UACEClientSubsystem*()> Source);
	/** Once a frame from the new interface's subsystem: reads the inventory while a page is open, keeps the model drawn. */
	void Tick(float DeltaTime);
	/** A new page for a main menu window on Backpack, showing what the others show. */
	TSharedRef<SPersonalUIBackpackPage> MakePage();

	/** A click on a pack of the column: opens or closes its block on every page, and saves. */
	void TogglePack(int32 PackGuid);
	void SetPackOpen(int32 PackGuid, bool bOpen);
	/**
	 * Stage D5 1b: a side pack was used (a double click, the use key, its shortcut) and the Backpack window opened or came to the
	 * front: its block opens (an open one stays open; the others stay as they were), is saved as a click on the column would, and
	 * is scrolled into view on every page. A focus or the main backpack opens nothing more.
	 */
	void OpenUsedPack(int32 PackGuid);
	/** The snapshot the pages show. */
	const FPersonalUIBackpackSnapshot& Current();
	/** After-merge build 1: grows with every new snapshot. */
	uint64 SnapshotRevision();
	/**
	 * 2026-11-29: reads the inventory now when it can. The snapshot is read only while a page or a pack window is open, so a pack
	 * window opened with neither (the target window's pack picture) reads it first.
	 */
	void ReadIfPossible();
	FOpenPacks& OpenPacks();

	FString SavePath();
	/** Tests: another file (empty: the real one); the open packs are read from it again. */
	void SetSavePathForTests(const FString& Path);
	/** Tests: shows a made-up snapshot on every page as if it was read from the client (and stops reading the client until null). */
	void SetSnapshotForTests(const FPersonalUIBackpackSnapshot* Snapshot);
	/** Tests: the inventory is read from here instead of the client, by the same steps (false: no character in the world); null: the client again. */
	void SetLiveSourceForTests(TFunction<bool(FPersonalUIBackpackSnapshot&)> Source);
	/** The game's pictures (item icons as the retail panel builds them, empty-slot symbols, the main backpack) from a resolver. */
	FPersonalUIBackpackArt MakeArt(TFunction<UACEUIResourceResolver*()> Source);
	/** Tests: the pictures pages made from now on draw while a made-up snapshot shows (flat icons); null: none. */
	void SetArtForTests(const FPersonalUIBackpackArt* Art);
	/** Tests of the window shell (stage D1's pictures): Backpack windows opened from now on show an empty page. */
	void SetEmptyPagesForTests(bool bEmpty);
	bool AreEmptyPagesForTests();
	/** The pages open now. */
	TArray<TSharedRef<SPersonalUIBackpackPage>> Pages();

	// Stage D4: pack windows and pack names (PersonalUIPackWindow.h).
	/** The pictures pages and pack windows draw with now (the game's, or a test's). */
	FPersonalUIBackpackArt ArtNow();
	/** Every page and pack window draws again (outlines, gems). */
	void RedrawPagesAndWindows();
	/** Every page builds its blocks' headings again (Rename Pack's field on and off). */
	void RebuildHeadings();
	/** Names a pack (empty: its default name), saves, and shows the name everywhere. */
	void RenamePack(int32 PackGuid, const FString& Name);
	/** '<character>': n packs, open ..., burden ...% (the log line). */
	FString Describe();
	/** Dragging on the model (2026-12-03): the Setup part of the drawn figure under a point of its picture (UV 0 to 1); INDEX_NONE: none. */
	int32 ModelPartAt(FVector2D UV);
}
