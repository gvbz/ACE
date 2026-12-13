#pragma once

#include "CoreMinimal.h"

/**
 * New interface, stage E5 (Settings, Game Play, the Interface group; gvbz, 2026-11-28): the background color and the three
 * opacities. Saved in GameUserSettings.ini [Personal.UI] (a slider's drag once, at its end); the paint functions read them every
 * frame.
 * - Background Color: the ground under the stone and grain tiles of the main menu window and the question windows (the tiles, the
 *   clouding and the fade stay over it). Pack windows and table grounds do not change.
 * - Background Color is also the ground under the stone of the pack windows, the Shortcut Menu and the Auxiliary Menu (2026-11-29,
 *   PersonalUIStoneGround.h).
 * - Opacity: the share of the background only (ground, tiles, clouding, fade; a pack window's stone ground; the target bar's black
 *   middle). Frames, lines, text, icons, slots, gems, meters and pictures stay solid. Question windows stay solid.
 */
namespace PersonalUIInterfaceLook
{
	/** The six colors in the drop-down's order: Umber (default), Grey, Slate Blue, Oxblood, Moss, Violet Dusk. */
	TConstArrayView<const TCHAR*> BackgroundNames();
	FColor BackgroundSrgb(int32 Index);
	int32 GetBackground();
	void SetBackground(int32 Index);
	/** The chosen ground color (Umber #19140E when nothing is saved). */
	FLinearColor GroundColor();

	enum class EOpacity : uint8
	{
		MainWindow,
		PackWindow,
		TargetBar,
	};
	inline constexpr int32 MinOpacity = 20;
	inline constexpr int32 MaxOpacity = 100;
	/** Whole percent, 20 to 100. Defaults: main window 100, pack windows 60 (today's look), target bar 100. */
	int32 DefaultOpacity(EOpacity Which);
	/** The value in effect: the one a dragged slider shows (not saved yet), else the saved one. */
	int32 GetOpacity(EOpacity Which);
	/**
	 * After-merge build 2: grows with every change of an interface option shown on Config (the opacities, Snap Windows, Health Bars Above
	 * Mobs, the Shortcut Menu's options). Config sets those controls when it changed, instead of reading the options on every frame.
	 */
	uint32 OptionsRevision();
	void BumpOptionsRevision();
	/** Sets and saves at once (one write of the settings file). */
	void SetOpacity(EOpacity Which, int32 Percent);
	/**
	 * Settings fixes (2026-11-28): while a slider is dragged, the value is in effect at once and nothing is written; the drag's end
	 * saves it (SaveOpacity). Before, every step of a drag wrote and flushed GameUserSettings.ini.
	 */
	void SetOpacityLive(EOpacity Which, int32 Percent);
	/** Saves the value set live, if any (one write); false when there was none. */
	bool SaveOpacity(EOpacity Which);
	/** Saves every value set live (a page closed during a drag). */
	void SavePending();
	bool HasUnsaved(EOpacity Which);
	/** Tests: how many times these settings were written to the file. */
	int32 SaveCountForTests();
	/** The share as an alpha factor (0.2 to 1). */
	float Alpha(EOpacity Which);
	const TCHAR* OpacityKey(EOpacity Which);
}
