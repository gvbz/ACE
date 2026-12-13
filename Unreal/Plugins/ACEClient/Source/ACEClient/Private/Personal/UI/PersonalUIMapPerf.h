#pragma once

#include "CoreMinimal.h"

/**
 * New interface, the map's cost (2026-12-04): timers and counters in the map's own code, for measuring in the running client. Off
 * by default; on with the console variable personal.UI.MapPerf 1. While on, one line a second goes to the log and to
 * Saved/Personal/MapPerf/seconds.csv: the frames' times (the frame, the game thread, the render thread, the GPU, from the engine),
 * each timer's time a frame and its calls, and the counters. personal.UI.MapPerf.Case <name> starts a case and
 * personal.UI.MapPerf.Case end closes it with one line for the whole case (the median and the worst frame among them) in
 * Saved/Personal/MapPerf/cases.csv. Both commands do nothing while the variable is off.
 *
 * Off, a timer is one test of a flag.
 */
namespace PersonalUIMapPerf
{
	enum class ETimer : uint8
	{
		/** SPersonalUIMapSurface::Update, with its parts below. */
		SurfaceUpdate,
		LookAtLive,
		BuildMarks,
		/** With BuildList, which it calls. */
		BuildLayout,
		BuildList,
		/** SPersonalUIMapPage::Refresh, with UpdateList. */
		PageRefresh,
		UpdateList,
		/** FPersonalUIMapSource::TickTiles, with the builder's Update. */
		TickTiles,
		BuilderUpdate,
		/** SPersonalUIMapSurface::OnPaint, with the painter's build. */
		Paint,
		PainterBuild,
		/** Map build 3, the Compass: SPersonalUICompass::Update (with its look at the objects) and its OnPaint (with the painter's build). */
		CompassUpdate,
		CompassPaint,
		/** Plan 47: the terrain layers' Ask on the game thread (with taking a made picture and its texture). */
		TerrainAsk,
		Count,
	};

	enum class ECounter : uint8
	{
		MarkBuilds,
		GroupBuilds,
		Layouts,
		/** The Waypoints list's places changed. */
		Lists,
		/** The page went through its rows again. */
		RowUpdates,
		RowsMade,
		BuilderCalls,
		/** Tiles new in the builder's set: each is one texture made and uploaded. */
		TilesArrived,
		PainterBuilds,
		/** Map build 3, the Compass: looks at which objects are listed, and marks drawn (summed over the frames). */
		CompassLists,
		CompassMarks,
		/** Plan 47: terrain layer pictures started on a worker. */
		TerrainBuilds,
		Count,
	};

	extern int32 GOn;
	inline bool IsOn() { return GOn != 0; }
	void Add(ETimer Timer, double Seconds);
	void Count(ECounter Counter, int32 N = 1);

	struct FScope
	{
		explicit FScope(ETimer InTimer)
			: Timer(InTimer)
			, Start(GOn != 0 ? FPlatformTime::Seconds() : 0.0)
		{
		}
		~FScope()
		{
			if (Start > 0.0)
			{
				Add(Timer, FPlatformTime::Seconds() - Start);
			}
		}
		ETimer Timer;
		double Start;
	};
}
