#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIWindowFrame.h"

/**
 * The default layout (gvbz, 2026-12-16): his places, sizes and states (pinned, snapped, own scale) are where a window starts while
 * nothing is saved for it, and where it goes back to when it is reset. Made on a 3440 by 1440 screen at 100%; every place is kept as
 * the window's distance in css px to its nearest screen edges, or to the centered place where it sits near the center line, so the
 * layout keeps its shape on other screens and at every Interface Scale step. A saved place always wins.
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
		/** From that edge into the screen, or from the centered place right and down (css px at 100%). */
		FVector2D OffsetCss;
		/** The whole window at 100% on gvbz's screen (css px): for the tests and the log only. */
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

	/** Every window of the layout. */
	TConstArrayView<FEntry> Entries();
	const FEntry* Find(const FString& Id);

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
