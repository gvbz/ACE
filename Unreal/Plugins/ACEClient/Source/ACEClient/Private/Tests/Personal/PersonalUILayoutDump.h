#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Widgets/SWidget.h"
#include "Styling/SlateBrush.h"

/**
 * Layout dump (tests only): the shared part. Dump renders a scene twice (over black and over white) at its screen size, keeps the window's
 * own draw list from the paint and writes windows/<window>/<state>[_<scale>].json and <state>_<scale>.png under OutDir. The tests in
 * PersonalUILayoutDump*Tests.cpp build the scenes, one group of windows each; their group is PersonalDump.UILayouts.
 */
namespace PersonalUILayoutDump
{
	FString OutDir();
	/** 80, 100 and 120, or -PersonalLayoutDumpScales=<list>. */
	TArray<int32> Scales();
	/** False with -nullrhi (an info line). */
	bool CanDraw(FAutomationTestBase& Test);
	/** Plain colors the scenes give their stand-in game art (item and spell icons): written as game art, with what each stands for. */
	TMap<FColor, FString>& ArtTints();

	/** Writes one window's state at one scale. Content: what to render; FindWindow: the window's own widget in it (called after a first paint). */
	bool Dump(FAutomationTestBase& Test, const FString& Window, const FString& State, int32 Scale, const TSharedRef<SWidget>& Content,
		TFunction<const SWidget*()> FindWindow, FIntPoint Screen, TFunction<void()> Before = nullptr);
	/** A desk window: the desk at the screen's size (set by the caller with Desk().SetScreen), the window found by its id. */
	bool DumpDesk(FAutomationTestBase& Test, const FString& Window, const FString& State, int32 Scale, const FString& Id, FIntPoint Screen,
		TFunction<void()> Before = nullptr);
	/** The mouse over a widget, as Slate sends it (enter, then move, at its middle): its hover look. Call after a paint (from Dump's Before). */
	void Hover(const TSharedPtr<SWidget>& Widget);
	/** A small texture of one color standing in for game art (an item or spell icon): written as game art, what it stands for. */
	const FSlateBrush* ArtBrush(FColor Color, const TCHAR* What);
	/** Pop-ups of the next window dumped that paint after it (a drop-down's open list), found after its first paint. */
	void SetExtraRoots(TFunction<TArray<const SWidget*>()> Find);
	/** A widget alone: placed at the margin in a scaler (bScaler; false for a widget that draws at its own step), at its desired size, the screen around it. */
	bool DumpWidget(FAutomationTestBase& Test, const FString& Window, const FString& State, int32 Scale, const TSharedRef<SWidget>& Widget, int32 MarginPx, bool bScaler = true);

	/** One paint of a scene, nothing kept (a scene that loads things while it paints: the Compass's map). */
	void Paint(const TSharedRef<SWidget>& Content, FIntPoint Screen);
	/** The desk in a scaler, as DumpDesk draws it. */
	TSharedRef<SWidget> DeskScene();

	/** Sets the step and the desk's screen (css px at that step), and clears the desk's options. */
	FIntPoint SetStep(int32 Scale, FVector2D ScreenCss);

	/**
	 * A test's surroundings: a settings file and window files of its own, the new interface on, gvbz's defaults on (his layout, key set and
	 * options) and his key set active; all put back at the end.
	 */
	struct FFixture
	{
		FString PreviousIni;
		FConfigFile File;
		explicit FFixture(const TCHAR* Name);
		~FFixture();
	};
}
