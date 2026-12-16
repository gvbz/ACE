#pragma once

#include "CoreMinimal.h"

/**
 * New interface, stage E5 run 1: the Settings section's Config page: its rows, and reading and setting what is in effect.
 * - The rows are every row of the client's Config page (UACEVideoSettingsWidget) but its Interface group, in the client's order
 *   inside each group, in the README's two columns (left: Sound, Camera, Rendering Quality, Input; right: Graphics, User Interface,
 *   Screenshots), labels in title case.
 * - UI fixes (gvbz, 2026-12-08): no draft and no Apply. Each option takes effect when it is set (SetValue, SetText), through the same
 *   functions as the widget's ApplyVideo: the scalability groups, the frame limit and VSync with ApplyNonResolutionSettings;
 *   Resolution and Display through FACEDesktopDisplay::ApplyModeChange (its Keep/Revert prompt; a Revert sets them back, and the page
 *   shows it); the presentation options with ACERuntimeOptions::Apply; the camera, screenshot and mouse turning settings. The file is
 *   written by PersonalUISettingsSave, a second after the last change. A slider's drag sets its option at every step (only the cheap
 *   console variables of brightness, contrast and the light limit, without ACERuntimeOptions::Apply) and in full when it is let go;
 *   the sliders whose change builds the far terrain again (IsSlow) set their option only when let go.
 * - Defaults sets the widget's DefaultsVideo values at once, with Use Mouse Turning on. The rows of User Interface Options are on the
 *   Game Play page (OnGamePlay) and Defaults leaves them, and Shortcut Menu Options, as they are.
 */
namespace PersonalUISettingsConfig
{
	enum class EKind : uint8
	{
		Heading,
		Slider,
		Check,
		Select,
		/** The Legions folder field with Browse... and Import. */
		Legions,
		/** Interface v179 fixes: the import's status line under the field (his LegionsStatus), drawn only while it has a message. */
		Status,
		/** The screenshot folder field with Browse.... */
		Screenshots,
	};

	struct FRow
	{
		EKind Kind = EKind::Heading;
		/** The option's key (a presentation option's key, or the widget's control name). */
		FString Key;
		FString Label;
		/** 0 left, 1 right. */
		int32 Column = 0;
		float Min = 0.f;
		float Max = 1.f;
		float Step = 0.f;
		/** A select's choices (Resolution's come from the display). */
		TArray<FString> Options;
		/** The client's own label of the row (the row-list test reads the retail widget's labels). */
		FString RetailLabel;
	};

	const TArray<FRow>& Rows();
	const FRow* FindRow(const FString& Key);
	/** The rows of the group User Interface Options (its heading too): built on the Game Play page, not on Config. */
	bool OnGamePlay(const FRow& Row);

	/** What is in effect now, read from where each option is stored (numbers: sliders, check boxes 0/1, a select's index; texts:
	 *  Resolution, Frame Limit, the screenshot folder; the Legions path is the page's own field). */
	float Value(const FString& Key);
	FString Text(const FString& Key);
	/** Sets an option at once. bFinal false: a step of a slider's drag (only what is cheap: no ACERuntimeOptions::Apply). */
	void SetValue(const FString& Key, float V, bool bFinal = true);
	void SetText(const FString& Key, const FString& V);
	/** UI fixes: the sliders whose change builds or loads anything again (Far Terrain Radius, Far Terrain Objects Radius, Max Fog
	 *  Distance): set when let go, not during the drag. */
	bool IsSlow(const FRow& Row);
	/** A select's choices now (Resolution: the display's sizes for the Display in effect, plus the size in effect). */
	TArray<FString> OptionsOf(const FRow& Row);
	int32 SelectedIndex(const FRow& Row);
	void Select(const FRow& Row, int32 Index);
	/** A slider's value as the page shows it (100%, 1.00, 1.5, 90 degrees, 43 landblocks, 8). */
	FString ValueText(const FRow& Row, float V);
	/** Use Imported AC2 Sky needs the imported sky; the five AC2 artwork rows need their artwork in the import (IsArtworkAvailable);
	 *  Use AC1 Daytime Sky Colors needs the imported sky on. */
	bool IsEnabled(const FRow& Row);
	/** Lumen Indirect Lighting (Experimental) shows only where ACERuntimeOptions::SupportsDesktopLumenGI() (his page's rule). */
	bool IsShown(const FRow& Row);

	/**
	 * Interface v179 fixes (gvbz, 2026-12-10): the five AC2 artwork options of his Config page (LegionsGround, LegionsGrass,
	 * LegionsGroundCover, LegionsBoulders, LegionsTrees). A row is available by his RefreshLegionsOptions rule (ACELegionsSky::HasCache's
	 * flags: LegionsGroundCover needs the grass cards, LegionsBoulders the boulders, the other three the environment), read when the page
	 * is made and after an import. A box shows ticked only while available and on; ticking one sets its option and applies at once.
	 */
	bool IsArtworkKey(const FString& Key);
	bool IsArtworkAvailable(const FString& Key);
	/** His RefreshLegionsOptions: reads the import's flags again and sets his messages on the status line. */
	void RefreshArtwork();
	/** The import's status line (his LegionsStatus texts); empty: not drawn. */
	FString Status();
	/** Grows when the status line's text or a row's availability changes: the page lays its rows out again. */
	uint32 LayoutRevision();

	/** UI fixes: grows with every change made through the page (a value set, Defaults, a folder picked). */
	uint32 Revision();
	/**
	 * Fixes after build 1: grows when what is in effect may have changed outside the page (the console, retail's page, a display
	 * change kept or reverted). Listened to, not polled: the console variables those paths set (ACERuntimeOptions::Apply sets
	 * r.TonemapperGamma and the display, filtering and light ones every time; the engine's settings set the sg.* qualities, r.VSync,
	 * t.MaxFPS, r.SetRes, r.FullScreenMode), and NoteLiveChanged.
	 */
	uint32 LiveRevision();
	void NoteLiveChanged();
	/** The widget's DefaultsVideo values, set at once. */
	void Defaults(const TCHAR* Source);
	/** Browse... (a file or folder picker on its own thread; the box set when it closes) and Import (the Legions sky, in the background). */
	void BrowseLegions();
	void ImportLegions();
	void BrowseScreenshots();
	/** A Browse... picker is open now. */
	bool IsBrowsing();
	bool IsImporting();

	// --- Tests -----------------------------------------------------------------------------------------------------------------
	struct FEnv
	{
		/** Sets one of the engine's display settings (Display, Resolution, Frame Limit, VSync, the scalability groups). */
		TFunction<void(const FString& Key, float Value, const FString& Text)> SetEngine;
		TFunction<float(const FString& Key)> EngineValue;
		TFunction<FString(const FString& Key)> EngineText;
		TFunction<void(int32 Option, bool bOn)> SendOption;
		TFunction<void()> ResetRetail;
		/** ACELegionsSky::HasCache's flags (false: no sky). Unset in a test env: nothing imported. */
		TFunction<bool(bool& Environment, bool& Cards, bool& DerethTrees, bool& GroundDetail, bool& Boulders)> LegionsCache;
		/** Import's work (ACELegionsSky::Import), run where Import runs it. Unset: his. */
		TFunction<bool(const FString& Input, FString& Error)> Import;
		/** ACERuntimeOptions::SupportsDesktopLumenGI in a test env (unset: false). */
		TFunction<bool()> SupportsLumen;
	};
	void SetEnvForTests(const FEnv* Env);
	void ResetForTests();
}
