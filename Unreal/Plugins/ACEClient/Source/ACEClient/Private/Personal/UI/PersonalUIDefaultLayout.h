#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIWindowFrame.h"

/**
 * The default layout (gvbz, 2026-12-16): his places, sizes and states (pinned, snapped, own scale) are where a window starts while
 * nothing is saved for it, and where it goes back to when it is reset. Every place is kept as the window's distance in css px to its
 * nearest screen edges, or to the centered place where it sits near the center line, so the layout keeps its shape on other screens
 * and at every Interface Scale step. A saved place always wins.
 *
 * Layouts per screen size (gvbz, 2026-12-16): four layouts, each arranged by him on a screen of its size at its own Interface Scale
 * (1920x1080 at 80%, 2560x1440 at 90%, 3440x1440 at 100%, 3840x2160 at 120%), each with its own Shortcut Menu scale and Compass ring,
 * and its own Chat Font Size (Arial at every size).
 * A profile gets the layout of its screen's size the first time (ForScreen), kept in [Personal.UI] DefaultLayout so a later change of
 * screen does not move what it has; a window reset chooses again for the screen of that moment. Options that are not part of the
 * layout (keys, chat filters, toggles, opacity) are one set for all four.
 */
namespace PersonalUIDefaultLayout
{
	/** One window of the layout. */
	struct FEntry
	{
		/** The window id, or a prefix ending in '_' (the main pack's window, PackWindow_<id>). */
		const TCHAR* Id;
		/** Per axis: 0 the left or top edge, 0.5 the centered place, 1 the right or bottom edge. */
		FVector2D Anchor;
		/** From that edge into the screen, or from the centered place right and down (css px). */
		FVector2D OffsetCss;
		/** The whole window at the layout's own Interface Scale on gvbz's screen (css px): for the tests and the log only. */
		FVector2D SizeCss;
		/** The inside to start with (css px), 0 for the window's own default. */
		FVector2D InsideCss = FVector2D::ZeroVector;
		bool bPinned = false;
		/** The window's own scale (percent), 0 for none. */
		int32 Scale = 0;
		/** The snapped place, per axis (0 across, 1 down): the window it follows, empty for none. */
		const TCHAR* AttachTo[2] = {nullptr, nullptr};
		EPersonalUIAttach Attach[2] = {EPersonalUIAttach::None, EPersonalUIAttach::None};
		/** A bottom-center piece: kept across between the main chat with the plugin bar and the Auxiliary Menu (a narrower screen). */
		bool bBetween = false;
		/** And no wider than that room (the vitals). */
		bool bShrink = false;
	};

	/** The four layouts, each named by the screen it was arranged on. */
	enum class ELayout : uint8
	{
		S1920x1080,
		S2560x1440,
		S3440x1440,
		S3840x2160,
	};
	TConstArrayView<ELayout> Layouts();
	FIntPoint ScreenOf(ELayout Layout);
	/** "1920x1080". */
	FString NameOf(ELayout Layout);
	bool FromName(const FString& Name, ELayout& Out);
	/**
	 * Which layout a screen gets (gvbz, 2026-12-16): the exact size when it is one of the four; else an aspect ratio of 2.1 or more the
	 * 3440x1440 layout, else by height: up to 1200 the 1920x1080 one, up to 1600 the 2560x1440 one, above that the 3840x2160 one.
	 */
	ELayout ForScreen(FIntPoint Screen);
	/** The layout's Interface Scale (percent), given to a profile at its first start. */
	int32 InterfaceScaleOf(ELayout Layout);
	/** The layout's Compass ring (css px), while the character has none of its own. */
	double CompassRingCssOf(ELayout Layout);
	/** The layout's Chat Font Size (the client's option ChatFontSize: 0 Tiny to 4 Extra Large). */
	int32 ChatFontSizeOf(ELayout Layout);
	/** The chat font of every layout (gvbz, 2026-12-16): Arial (the client's option ChatFontFace: 0 Arial). */
	inline constexpr int32 ChatFontFace = 0;

	/** Every window of a layout. */
	TConstArrayView<FEntry> Entries(ELayout Layout);
	/** Of the profile's layout (Current). */
	TConstArrayView<FEntry> Entries();
	const FEntry* Find(const FString& Id);

	/**
	 * The profile's layout: the one chosen for it and saved; before a choice, and in automation tests unless a test sets one, the
	 * 3440x1440 layout (the one from before the layouts per screen size).
	 */
	ELayout Current();
	int32 InterfaceScale();
	double CompassRingCss();
	int32 ChatFontSize();
	/**
	 * The chat font (gvbz, 2026-12-16): Arial and the size of the profile's layout, for each of the two options (the client's ChatFontFace
	 * and ChatFontSize, [ACE.Presentation]) with nothing saved; a size the layout Before gave (nothing of the player's) becomes the size of
	 * the layout now (a window reset that chose another one). A saved font or size of the player's is kept. Nothing while the defaults
	 * are off. Called when a layout is chosen and at world entry.
	 */
	void GiveChatFont(TOptional<ELayout> Before = TOptional<ELayout>());
	/** Chat's Defaults: Arial and the size of the layout in use, in place of what is saved. Nothing while the defaults are off. */
	void ChatFontDefaults();
	/** A layout is saved for the profile. */
	bool IsChosen();
	/** The saved choice, if any (read once from [Personal.UI] DefaultLayout). */
	TOptional<ELayout> Saved();
	/** Chooses the layout for a screen and saves it; the open windows take its defaults (their saved places stay). */
	void Choose(FIntPoint Screen, const TCHAR* Why);
	/** The first start (no layout saved yet): chooses for the client's picture. Nothing while the defaults are off or the size unknown. */
	void ChooseAtFirstStart(FIntPoint Screen);
	/** A window reset: chooses again, for the screen of that moment. */
	void ChooseAgain(const TCHAR* Why);
	/**
	 * Tests: the layout Current gives (unset: as without a test). ForgetSavedForTests: the saved choice is read again from the settings
	 * file; bUseSaved: Current follows it in automation tests too (a test with a settings file of its own).
	 */
	void SetLayoutForTests(TOptional<ELayout> Layout);
	void ForgetSavedForTests(bool bUseSaved);

	/** Gives a window its default place and state when it is in the layout (FPersonalUIDesk::Open calls it). */
	void Apply(FPersonalUIWindowSpec& Spec);
	/**
	 * gvbz's defaults as a whole (2026-12-16): this layout, his key set (PersonalUIKeybinds::DefaultSet) and his option values (each
	 * marked "gvbz's default (2026-12-16)" where it is read). Automation tests: off unless a test turns them on, as the earlier tests were
	 * written for the defaults before them, which stay as the other side at each place. Unset: on in the game, off in automation tests.
	 */
	void SetEnabledForTests(TOptional<bool> bOn);
	bool IsEnabled();

	/** The target window (not a desk window): its top left the first time, for its size in pixels at the step. */
	FIntPoint TargetBarAt(FIntPoint Screen, FIntPoint SizePx, int32 Step);
	/** The target window's place: from the right edge and from the bottom edge (css px at 100%). */
	inline constexpr float TargetBarRightCss = 0.f;
	inline constexpr float TargetBarBottomCss = 102.f;
}
