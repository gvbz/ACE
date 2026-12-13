#include "Personal/UI/PersonalUIMapPage.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIHousePage.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapPerf.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUIPluginBar.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace PersonalUIMapSurfaceData
{
	FLinearColor Srgb(uint8 R, uint8 G, uint8 B, uint8 A = 255)
	{
		return FLinearColor::FromSRGBColor(FColor(R, G, B, A));
	}

	// The mock-up's colors (Mockups_2026-12-03_map_page.py).
	const FColor MarkGold(232, 196, 90);
	const FColor MarkPortal(170, 110, 230);
	const FColor MarkEdge(20, 16, 10);
	const FColor RouteGold(236, 196, 84);
	const FColor RouteCurrent(90, 220, 120);
	const FColor DestinationGreen(90, 220, 120);
	const FColor LabelInk(244, 238, 220);
	const FColor LabelEdge(10, 8, 6);
	const FColor DotFill(229, 206, 134);
	const FColor DotRing(102, 204, 255);
	// The border: a wooden band between two dark lines, with tick marks (after the mock-up's border; drawn in code).
	const FColor BorderWood(106, 74, 36);
	const FColor BorderDark(22, 20, 18);

	/** A mark's label: bold 12 on a 16 line, with a dark edge. */
	PersonalUIFonts::FSpec LabelSpec()
	{
		PersonalUIFonts::FSpec S;
		S.bBold = true;
		S.Css = 12.f;
		S.LineCss = 16.f;
		return S;
	}

	FSlateFontInfo LabelFont()
	{
		FSlateFontInfo Font = PersonalUIFonts::Font(LabelSpec());
		Font.OutlineSettings.OutlineSize = 1;
		Font.OutlineSettings.OutlineColor = FLinearColor::FromSRGBColor(LabelEdge);
		return Font;
	}

	/** Drawing in pixels from the widget's top left. */
	struct FDraw
	{
		FSlateWindowElementList& Out;
		const FGeometry& G;
		float Scale;

		FPaintGeometry Box(FVector2D At, FVector2D Size) const
		{
			return G.ToPaintGeometry(FVector2f(Size) / Scale, FSlateLayoutTransform(FVector2f(At) / Scale));
		}

		void Circle(int32 Layer, FVector2D Center, double Radius, const FSlateBrush& Brush) const
		{
			FSlateDrawElement::MakeBox(Out, Layer, Box(Center - FVector2D(Radius, Radius), FVector2D(2.0 * Radius, 2.0 * Radius)), &Brush, ESlateDrawEffect::None,
				Brush.TintColor.GetSpecifiedColor());
		}

		void Lines(int32 Layer, TConstArrayView<FVector2D> Points, FColor Color, float Thickness) const
		{
			TArray<FVector2f> Local;
			Local.Reserve(Points.Num());
			for (const FVector2D& P : Points)
			{
				Local.Add(FVector2f(P) / Scale);
			}
			FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Local, ESlateDrawEffect::None, FLinearColor::FromSRGBColor(Color), true, Thickness);
		}

		void Text(int32 Layer, FVector2D At, const FString& Text, const FSlateFontInfo& Font, FColor Color) const
		{
			FSlateDrawElement::MakeText(Out, Layer, Box(At, FVector2D(Scale, Scale)), Text, Font, ESlateDrawEffect::None, FLinearColor::FromSRGBColor(Color));
		}
	};

	/** Solid triangles in pixels from the widget's top left, as Slate's custom vertices on the screen. */
	struct FSolid
	{
		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		FSlateRenderTransform ToScreen;
		float Scale = 1.f;

		void Reset(const FGeometry& G)
		{
			Vertices.Reset();
			Indices.Reset();
			ToScreen = G.GetAccumulatedRenderTransform();
			Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
		}

		SlateIndex Add(FVector2D Px, FColor Color)
		{
			Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(FSlateRenderTransform(), ToScreen.TransformPoint(FVector2f(Px / double(Scale))), FVector2f(0.5f, 0.5f), Color));
			return SlateIndex(Vertices.Num() - 1);
		}

		void Triangle(FVector2D A, FVector2D B, FVector2D C, FColor Color)
		{
			const SlateIndex First = Add(A, Color);
			Add(B, Color);
			Add(C, Color);
			Indices.Append({First, SlateIndex(First + 1), SlateIndex(First + 2)});
		}

		void Quad(FVector2D Min, FVector2D Max, FColor Color)
		{
			const SlateIndex First = Add(Min, Color);
			Add(FVector2D(Max.X, Min.Y), Color);
			Add(Max, Color);
			Add(FVector2D(Min.X, Max.Y), Color);
			Indices.Append({First, SlateIndex(First + 1), SlateIndex(First + 2), First, SlateIndex(First + 2), SlateIndex(First + 3)});
		}

		void Diamond(FVector2D Center, double Reach, FColor Color)
		{
			const SlateIndex First = Add(Center + FVector2D(0.0, -Reach), Color);
			Add(Center + FVector2D(Reach, 0.0), Color);
			Add(Center + FVector2D(0.0, Reach), Color);
			Add(Center + FVector2D(-Reach, 0.0), Color);
			Indices.Append({First, SlateIndex(First + 1), SlateIndex(First + 2), First, SlateIndex(First + 2), SlateIndex(First + 3)});
		}

		void Emit(FSlateWindowElementList& Out, int32 Layer) const
		{
			if (Vertices.Num() > 0)
			{
				FSlateDrawElement::MakeCustomVerts(Out, Layer, FSlateResourceHandle(), Vertices, Indices, nullptr, 0, 0);
			}
		}
	};

	/**
	 * Housing windows (plan 45): the house mark, as the mock-up draws it (Mockups_2026-12-10_housing.py house_mark): in a 14 css px box
	 * around the place, a dark house 12 across, the gold one inside it and the dark door, at the marks' sizes (times the step).
	 */
	void HouseMark(FSolid& Solid, FVector2D At, double F)
	{
		const FColor Dark(20, 14, 6), Gold(236, 200, 110);
		const auto P = [At, F](double X, double Y) { return At + FVector2D(X - 7.0, Y - 7.0) * F; };
		Solid.Triangle(P(7.0, 1.0), P(13.0, 6.5), P(1.0, 6.5), Dark);
		Solid.Quad(P(2.5, 6.5), P(11.5, 13.0), Dark);
		Solid.Triangle(P(7.0, 2.6), P(11.2, 6.4), P(2.8, 6.4), Gold);
		Solid.Quad(P(3.7, 6.4), P(10.3, 11.9), Gold);
		Solid.Quad(P(6.0, 9.0), P(8.0, 11.9), Dark);
	}

	/** What a paint keeps between frames: the border and the diamonds, made again only when the layout or the place on screen changed. */
	struct FKept
	{
		FSolid Border;
		FSolid Diamonds;
		FSolid Triangle;
		FIntPoint Size = FIntPoint::ZeroValue;
		FSlateRenderTransform ToScreen;
		float Scale = 0.f;
		int32 Layout = -1;
		FVector2D Shift = FVector2D::ZeroVector;
		bool bValid = false;
	};

	uint32 HashOf(const FACEPosition& P)
	{
		return HashCombineFast(GetTypeHash(P.CellId), GetTypeHash(P.Location));
	}
}

FName SPersonalUIMapSurface::ViewName()
{
	static const FName Name(TEXT("Page"));
	return Name;
}

void SPersonalUIMapSurface::Construct(const FArguments& InArgs)
{
	Step = PersonalUIScale::Step();
	SetVisibility(EVisibility::Visible);
	// The wheel over the map zooms the map and never the camera (standards 3.8).
	PersonalUIWheel::MarkUsesWheel(SharedThis(this));
	KeptPaint = MakeShared<PersonalUIMapSurfaceData::FKept>();
	// The page's map follows the character: its picture is kept and moved while the view only slides.
	Painter.SetKeepWhileSliding(true);
	PersonalUIAtlas::EnsureLoaded();
}

FIntRect SPersonalUIMapSurface::MapRectPx() const
{
	const int32 Border = PersonalUISizes::CssPx(BorderCss, Step);
	return FIntRect(Border, Border, FMath::Max(Border, WidgetSize.X - Border), FMath::Max(Border, WidgetSize.Y - Border));
}

FVector2D SPersonalUIMapSurface::PixelOf(FVector2D Map) const
{
	return PersonalUIMap::ToPixel(View, Map) + FVector2D(MapRectPx().Min);
}

FVector2D SPersonalUIMapSurface::MapAt(FVector2D WidgetPx) const
{
	return PersonalUIMap::ToMap(View, WidgetPx - FVector2D(MapRectPx().Min));
}

double SPersonalUIMapSurface::MinMeters() const
{
	return bDungeonMode ? PersonalUIWorld::MinDungeonZoomMeters : PersonalUIWorld::MinZoomMeters;
}

double SPersonalUIMapSurface::MaxMeters() const
{
	if (bDungeonMode)
	{
		return PersonalUIWorld::MaxDungeonZoomMeters;
	}
	// The whole world in the area: across its smaller side.
	return PersonalUIWorld::WorldMeters * (View.Size.Y > 0 ? FMath::Max(1.0, double(View.Size.X) / double(View.Size.Y)) : 1.0);
}

double SPersonalUIMapSurface::Meters() const
{
	return View.PixelsPerUnit > 0.0 ? double(View.Size.X) / View.PixelsPerUnit / PersonalUIMap::UnitsPerMeter() : 0.0;
}

void SPersonalUIMapSurface::SetMeters(double InMeters, const TCHAR* Why)
{
	const double Clamped = FMath::Clamp(InMeters, MinMeters(), MaxMeters());
	PersonalUIWorld::SetZoomMeters(bDungeonMode, Clamped, Why);
	if (View.Size.X > 0)
	{
		View.PixelsPerUnit = PersonalUIMap::PixelsPerUnitFor(Clamped, View.Size.X);
	}
}

void SPersonalUIMapSurface::SetLiveForTests(TOptional<TArray<FPersonalUIMapLivePortal>> Portals, TOptional<TArray<ACEWaypoint::FRoutePoint>> InRoute,
	TOptional<TArray<FPluginMark>> InPluginMarks)
{
	TestPortals = MoveTemp(Portals);
	TestRoute = MoveTemp(InRoute);
	TestPluginMarks = MoveTemp(InPluginMarks);
	NextLive = 0.0;
}

void SPersonalUIMapSurface::LookAtLive(double Now)
{
	using namespace PersonalUIMapSurfaceData;
	if (Now < NextLive)
	{
		return;
	}
	NextLive = Now + LiveSeconds;
	UACEClientSubsystem* Client = PersonalUITargetBar::Client();
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	UACEPluginSubsystem* Host = PersonalUIPluginBar::PluginHost();

	LivePortals.Reset();
	if (TestPortals.IsSet())
	{
		LivePortals = TestPortals.GetValue();
	}
	else if (Session.IsValid() && PersonalUIWorld::Show(PersonalUIWorld::EShow::Portals))
	{
		for (const TPair<int32, FACEWorldObject>& Pair : Session->GetWorldObjects())
		{
			const FACEWorldObject& Object = Pair.Value;
			if (Object.Position.IsValid() && (Object.ItemType & ACEItemType::Portal))
			{
				LivePortals.Add({Object.Position, Object.Name});
			}
		}
	}

	Route.Reset();
	if (PersonalUIWorld::Show(PersonalUIWorld::EShow::ActiveRoute))
	{
		if (TestRoute.IsSet())
		{
			Route = TestRoute.GetValue();
		}
		else if (Host)
		{
			Route = Host->GetWaypointMapRoute(bDungeonMode);
		}
	}

	PluginMarks.Reset();
	if (TestPluginMarks.IsSet())
	{
		PluginMarks = TestPluginMarks.GetValue();
	}
	else if (Host && Client)
	{
		// As his map draws them (ACEWaypointPanel.cpp:637): the marker's object, outdoors or in this dungeon.
		for (const FACEPluginMarker& Marker : Host->GetPluginMarkers())
		{
			FACEWorldObject Object;
			if (!Marker.Map || !Client->GetWorldObject(Marker.Id, Object))
			{
				continue;
			}
			const uint32 Cell = uint32(Object.Position.CellId);
			const bool bIndoor = (Cell & 0xFFFFu) >= 0x100u;
			if (bIndoor != bDungeonMode || (bDungeonMode && (Cell & 0xFFFF0000u) != Landblock))
			{
				continue;
			}
			PluginMarks.Add({ACEWaypoint::Coordinates(Object.Position), Marker.Shape, Marker.Color});
		}
	}

	uint32 Hash = 0;
	for (const FPersonalUIMapLivePortal& Portal : LivePortals)
	{
		Hash = HashCombineFast(Hash, HashCombineFast(HashOf(Portal.Position), GetTypeHash(Portal.Name)));
	}
	for (const ACEWaypoint::FRoutePoint& Point : Route)
	{
		Hash = HashCombineFast(Hash, HashCombineFast(HashOf(Point.Position), uint32(Point.Index * 4 + (Point.Connect ? 2 : 0) + (Point.Current ? 1 : 0))));
	}
	for (const FPluginMark& Mark : PluginMarks)
	{
		Hash = HashCombineFast(Hash, HashCombineFast(GetTypeHash(Mark.Map), HashCombineFast(GetTypeHash(Mark.Shape), GetTypeHash(Mark.Color))));
	}
	Hash = HashCombineFast(Hash, uint32(LivePortals.Num() * 73856093 + Route.Num() * 19349663 + PluginMarks.Num()));
	if (Hash != LiveHash)
	{
		LiveHash = Hash;
		++LiveSerial;
	}
}

void SPersonalUIMapSurface::BuildMarks()
{
	const double SmallerSideMeters = View.PixelsPerUnit > 0.0 ? double(FMath::Min(View.Size.X, View.Size.Y)) / View.PixelsPerUnit / PersonalUIMap::UnitsPerMeter() : 0.0;
	FMarksKey Key;
	Key.Settings = PersonalUIWorld::SettingsSerial();
	Key.Atlas = PersonalUIAtlas::Serial();
	Key.Live = LiveSerial;
	Key.bDungeon = bDungeonMode;
	Key.Landblock = Landblock;
	Key.bPoisAtZoom = PersonalUIMapMarks::PoisAtZoom(SmallerSideMeters, PersonalUIWorld::Filter());
	Key.House = PersonalUIHousing::Serial();
	Key.bValid = true;
	if (!MarksKey.bValid || MarksKey.Settings != Key.Settings || MarksKey.Atlas != Key.Atlas || MarksKey.Live != Key.Live || MarksKey.bDungeon != Key.bDungeon
		|| MarksKey.Landblock != Key.Landblock || MarksKey.bPoisAtZoom != Key.bPoisAtZoom || MarksKey.House != Key.House)
	{
		MarksKey = Key;
		FPersonalUIMapMarkOptions Options;
		Options.bTowns = PersonalUIWorld::Show(PersonalUIWorld::EShow::Towns);
		Options.bPortals = PersonalUIWorld::Show(PersonalUIWorld::EShow::Portals);
		Options.bPointsOfInterest = PersonalUIWorld::Show(PersonalUIWorld::EShow::PointsOfInterest);
		Options.bPointsAtZoom = Key.bPoisAtZoom;
		Options.bDungeon = bDungeonMode;
		Options.Landblock = Landblock;
		Options.Filter = PersonalUIWorld::Filter();
		FVector2D House;
		if (PersonalUIHousing::MapMark(House))
		{
			Options.House = House;
		}
		PersonalUIMapMarks::Collect(Options, PersonalUIAtlas::Places(), LivePortals, Marks);
		PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::MarkBuilds);
		LabelWidths.Init(-1, Marks.Num());
		++MarksSerial;
		++MarkBuildCount;
	}
	// The groups: in css px, so they are the same at every Interface Scale step.
	const double Scale = View.PixelsPerUnit * 100.0 / double(Step);
	if (ClustersOfMarks != MarksSerial || ClustersScale != Scale)
	{
		ClustersOfMarks = MarksSerial;
		ClustersScale = Scale;
		Clusters = PersonalUIMapMarks::Cluster(Marks, Scale);
		PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::GroupBuilds);
		++ClustersSerial;
		++ClusterBuildCount;
	}
}

void SPersonalUIMapSurface::BuildLayout()
{
	using namespace PersonalUIMapSurfaceData;
	FLayoutKey Key;
	Key.View = View;
	Key.Clusters = ClustersSerial;
	Key.Destination = PersonalUIMapDestination::Serial();
	Key.Settings = PersonalUIWorld::SettingsSerial();
	const FVector2D PlayerAt = Player.IsValid() ? PersonalUIMap::ToPixel(View, ACEWaypoint::Coordinates(Player)) : FVector2D(-1e6, -1e6);
	Key.PlayerPx = FVector2D(FMath::Clamp(PlayerAt.X, -1e6, 1e6), FMath::Clamp(PlayerAt.Y, -1e6, 1e6));
	Key.bValid = true;
	const double F = double(Step) / 100.0;
	if (LayoutKey.bValid && LayoutKey.View.Size == Key.View.Size && LayoutKey.View.PixelsPerUnit == Key.View.PixelsPerUnit && LayoutKey.View.AngleDeg == Key.View.AngleDeg
		&& LayoutKey.Clusters == Key.Clusters && LayoutKey.Destination == Key.Destination && LayoutKey.Settings == Key.Settings)
	{
		// Only the view slid or the character moved: the layout is kept and moved with the map, until either has gone further than
		// the slack, or has come to rest away from where it was laid out (the same place on two frames).
		const FVector2D Shift = PersonalUIMap::ToPixel(View, LayoutKey.View.Center) - FVector2D(View.Size) * 0.5;
		// The character's place in the laid-out view.
		const FVector2D PlayerLaid = Key.PlayerPx - Shift;
		const FVector2D PlayerDrift = Player.IsValid() ? PlayerLaid - LayoutKey.PlayerPx : FVector2D::ZeroVector;
		const double Slack = double(LayoutSlackCss) * F;
		const bool bFar = FMath::Abs(Shift.X) > Slack || FMath::Abs(Shift.Y) > Slack || FMath::Abs(PlayerDrift.X) > Slack || FMath::Abs(PlayerDrift.Y) > Slack;
		const bool bAway = !Shift.IsNearlyZero(1e-6) || !PlayerDrift.IsNearlyZero(1e-6);
		const bool bAtRest = Shift.Equals(LastShift, 1e-6) && PlayerLaid.Equals(LastPlayerPx, 1e-6);
		LastShift = Shift;
		LastPlayerPx = PlayerLaid;
		if (!bFar && !(bAway && bAtRest))
		{
			LaidShift = Shift;
			return;
		}
	}
	LayoutKey = Key;
	LaidShift = LastShift = FVector2D::ZeroVector;
	LastPlayerPx = Key.PlayerPx;
	++LayoutBuildCount;
	PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::Layouts);
	Singles.Reset();
	Dots.Reset();
	Labels.Reset();
	if (View.Size.X <= 0 || View.Size.Y <= 0)
	{
		return;
	}
	// Waypoint's layout works in its own pixels (16 from a mark to its label, 28 between groups): css px here, times the step.
	const double Scale = View.PixelsPerUnit / F;
	const FVector2D SizeL = FVector2D(View.Size) / F;
	const FVector2D Offset = PersonalUIMapMarks::ToClusterSpace(View.Center, Scale) - SizeL * 0.5;
	const bool bLabels = PersonalUIWorld::Show(PersonalUIWorld::EShow::Labels);
	const PersonalUIFonts::FSpec Spec = LabelSpec();
	const double LabelHeight = double(PersonalUIFonts::LineHeightPx(Spec, Step)) / F;
	TArray<ACEWaypoint::FMapLabelCandidate> Candidates;
	TArray<FString> Texts;
	TArray<int32> MarkOfText;
	TArray<FBox2D> Reserved;
	for (int32 I = 0; I < Clusters.Num(); ++I)
	{
		const ACEWaypoint::FMapCluster& Cluster = Clusters[I];
		const FVector2D At = Cluster.Point - Offset;
		// With the slack around the view: a mark is there when the sliding view reaches it (the paint cuts at the map's edge).
		const double Around = double(LayoutSlackCss);
		if (At.X < -Around || At.Y < -Around || At.X > SizeL.X + Around || At.Y > SizeL.Y + Around || Cluster.Indices.IsEmpty())
		{
			continue;
		}
		if (Cluster.Indices.Num() > 1)
		{
			Dots.Add({I, At * F, FString::FromInt(Cluster.Indices.Num())});
			Reserved.Add(FBox2D(At - FVector2D(16.0, 16.0), At + FVector2D(16.0, 16.0)));
			continue;
		}
		const int32 Index = Cluster.Indices[0];
		if (!Marks.IsValidIndex(Index))
		{
			continue;
		}
		Singles.Add({Index, At * F});
		if (bLabels)
		{
			const FString Text = ACEWaypoint::MarkerLabel(Marks[Index].Name);
			if (Text.IsEmpty())
			{
				continue;
			}
			if (LabelWidths[Index] < 0)
			{
				LabelWidths[Index] = PersonalUIFonts::WidthPx(Text, Spec, Step);
			}
			const EPersonalUIMapMark Kind = Marks[Index].Kind;
			// His order: towns before portals before the other places.
			Candidates.Add({Texts.Num(), At, FVector2D(double(LabelWidths[Index]) / F + 4.0, LabelHeight + 2.0), Marks[Index].Name,
				Kind == EPersonalUIMapMark::House ? 3 : Kind == EPersonalUIMapMark::Town ? 2 : Kind == EPersonalUIMapMark::Portal ? 1 : 0});
			// The candidate's index is the text's place (LayoutLabels gives it back).
			Texts.Add(Text);
			MarkOfText.Add(Index);
		}
	}
	if (Player.IsValid())
	{
		const FVector2D P = PlayerAt / F;
		Reserved.Add(FBox2D(P - FVector2D(12.0, 12.0), P + FVector2D(12.0, 12.0)));
	}
	if (PersonalUIMapDestination::Has())
	{
		const FPersonalUIMapDestination& Destination = PersonalUIMapDestination::Get();
		if (IsDestinationShown())
		{
			const FVector2D P = PersonalUIMap::ToPixel(View, Destination.Coordinates) / F;
			Reserved.Add(FBox2D(P - FVector2D(10.0, 10.0), P + FVector2D(10.0, 10.0)));
		}
	}
	if (Candidates.Num() > 0)
	{
		for (const ACEWaypoint::FMapLabel& Label : ACEWaypoint::LayoutLabels(Candidates, SizeL, Reserved))
		{
			if (Texts.IsValidIndex(Label.Index))
			{
				Labels.Add({MarkOfText[Label.Index], (Label.Origin + FVector2D(2.0, 1.0)) * F, Texts[Label.Index]});
			}
		}
	}
}

bool SPersonalUIMapSurface::IsDestinationShown() const
{
	return PersonalUIMapDestination::IsOnMap(bDungeonMode, Landblock);
}

void SPersonalUIMapSurface::PaceList(double Now)
{
	// At once: other marks, a zoom, a new size, and whatever the player did to the view (a drag, a wheel turn, the Center gem, a link).
	FListKey Key;
	Key.Marks = MarksSerial;
	Key.ViewSerial = PersonalUIWorld::ViewSerial();
	Key.Size = View.Size;
	Key.PixelsPerUnit = View.PixelsPerUnit;
	Key.bValid = true;
	const FVector2D From = Player.IsValid() ? ACEWaypoint::Coordinates(Player) : View.Center;
	const bool bNew = !ListKey.bValid || ListKey.Marks != Key.Marks || ListKey.ViewSerial != Key.ViewSerial || ListKey.Size != Key.Size || ListKey.PixelsPerUnit != Key.PixelsPerUnit;
	// The view sliding after the character, or the character moving: the list's order changes slowly; twice a second is enough.
	const bool bMoved = View.Center != ListCenter || From != ListFrom;
	if (!bNew && !(bMoved && Now - ListAt >= ListSeconds))
	{
		return;
	}
	ListKey = Key;
	ListCenter = View.Center;
	ListFrom = From;
	ListAt = Now;
	BuildList();
}

void SPersonalUIMapSurface::BuildList()
{
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::BuildList);
	++ListBuildCount;
	if (bGroupListed && (GroupView != View || GroupOfMarks != MarksSerial))
	{
		// The map was moved or zoomed, or the marks changed: back to the view's places.
		bGroupListed = false;
	}
	if (bGroupListed)
	{
		return;
	}
	const FBox2D Visible = PersonalUIMap::VisibleBox(View);
	const FVector2D From = Player.IsValid() ? ACEWaypoint::Coordinates(Player) : View.Center;
	TArray<TPair<double, int32>> Near;
	for (int32 I = 0; I < Marks.Num(); ++I)
	{
		if (Visible.IsInside(Marks[I].Map))
		{
			Near.Add({FVector2D::DistSquared(Marks[I].Map, From), I});
		}
	}
	Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
	Near.SetNum(FMath::Min(Near.Num(), MaxListed), EAllowShrinking::No);
	bool bSame = Near.Num() == Listed.Num();
	for (int32 I = 0; bSame && I < Near.Num(); ++I)
	{
		const FPersonalUIMapMark& Mark = Marks[Near[I].Value];
		bSame = Listed[I].Map == Mark.Map && Listed[I].Name == Mark.Name;
	}
	if (bSame)
	{
		return;
	}
	Listed.Reset(Near.Num());
	for (const TPair<double, int32>& Each : Near)
	{
		const FPersonalUIMapMark& Mark = Marks[Each.Value];
		Listed.Add({Mark.Map, Mark.Name, Mark.Kind, Mark.DungeonLandblock});
	}
	++ListSerialValue;
	PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::Lists);
}

void SPersonalUIMapSurface::Update(FIntPoint WidgetSizePx)
{
	using namespace PersonalUIMapPerf;
	const FScope Timed(ETimer::SurfaceUpdate);
	WidgetSize = WidgetSizePx;
	Player = PersonalUIWorld::Player();
	bDungeonMode = PersonalUIWorld::IsIndoors(Player) && PersonalUIWorld::Show(PersonalUIWorld::EShow::DungeonLayout);
	Landblock = bDungeonMode ? (uint32(Player.CellId) & 0xFFFF0000u) : 0u;
	const FIntRect Area = MapRectPx();
	View.Size = Area.Size();
	View.AngleDeg = 0.0;
	View.Center = PersonalUIWorld::Center();
	const double Kept = PersonalUIWorld::ZoomMeters(bDungeonMode);
	const double Wanted = FMath::Clamp(Kept, MinMeters(), MaxMeters());
	View.PixelsPerUnit = View.Size.X > 0 ? PersonalUIMap::PixelsPerUnitFor(Wanted, View.Size.X) : 1.0;
	if (View.Size.X > 0 && View.Size.Y > 0)
	{
		// From Tick every frame, never only from the paint (the source's rule).
		FPersonalUIMapSource& Source = FPersonalUIMapSource::Get();
		if (bDungeonMode)
		{
			Source.AskDungeon(uint32(Player.CellId));
		}
		else
		{
			Source.Ask(ViewName(), View, EPersonalUIMapShape::Rectangle);
		}
		// Plan 47: the terrain layer, outdoors only, with the Map page's two options, while the view is at most the limit across (its
		// longer side); the contour step by its width.
		using PersonalUITerrain::EOption;
		const bool bTerrain = PersonalUITerrain::MapShows(View, PersonalUIWorld::IsIndoors(Player));
		Terrain.Ask(View, EPersonalUIMapShape::Rectangle, bTerrain && PersonalUITerrain::IsOn(EOption::MapRed), bTerrain && PersonalUITerrain::IsOn(EOption::MapLines),
			PersonalUITerrain::WidthMeters(View));
	}
	// A Show option acts at once: the live objects are looked at again.
	if (MarksKey.bValid && MarksKey.Settings != PersonalUIWorld::SettingsSerial())
	{
		NextLive = 0.0;
	}
	{
		const FScope TimedLive(ETimer::LookAtLive);
		LookAtLive(FPlatformTime::Seconds());
	}
	{
		const FScope TimedMarks(ETimer::BuildMarks);
		BuildMarks();
	}
	{
		const FScope TimedLayout(ETimer::BuildLayout);
		BuildLayout();
	}
	PaceList(TestNow.IsSet() ? TestNow.GetValue() : FPlatformTime::Seconds());
}

void SPersonalUIMapSurface::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	Update(PersonalUIPaint::SizePx(AllottedGeometry));
}

void SPersonalUIMapSurface::WheelAt(FVector2D WidgetPx, float Notches)
{
	if (View.Size.X <= 0 || FMath::IsNearlyZero(Notches))
	{
		return;
	}
	FPersonalUIMapView Zoomed = View;
	// Following (the Center gem on): around the character, which is the view's middle, and the follow stays on. Else at the pointer.
	const bool bFollowing = PersonalUIWorld::IsFollowing();
	const FVector2D At = bFollowing ? FVector2D(View.Size) * 0.5 : WidgetPx - FVector2D(MapRectPx().Min);
	PersonalUIMap::ZoomAt(Zoomed, At, FMath::Pow(PersonalUIWorld::WheelZoomFactor, double(Notches)),
		PersonalUIMap::PixelsPerUnitFor(MaxMeters(), View.Size.X), PersonalUIMap::PixelsPerUnitFor(MinMeters(), View.Size.X));
	const bool bMoved = !bFollowing && !Zoomed.Center.Equals(View.Center, 1e-9);
	if (bFollowing)
	{
		Zoomed.Center = View.Center;
	}
	View = Zoomed;
	PersonalUIWorld::SetZoomMeters(bDungeonMode, Meters(), nullptr);
	if (bMoved)
	{
		// The point under the pointer stays: the middle moves.
		PersonalUIWorld::SetCenter(View.Center);
	}
}

void SPersonalUIMapSurface::DragBy(FVector2D DeltaPx)
{
	if (DeltaPx.IsNearlyZero())
	{
		return;
	}
	PersonalUIMap::Pan(View, DeltaPx);
	PersonalUIWorld::SetCenter(View.Center);
}

void SPersonalUIMapSurface::ZoomBy(double Factor)
{
	if (Factor > 0.0)
	{
		SetMeters(Meters() / Factor, TEXT("zoom gem"));
	}
}

void SPersonalUIMapSurface::ClickAt(FVector2D WidgetPx)
{
	const FIntRect Area = MapRectPx();
	const FVector2D At = WidgetPx - FVector2D(Area.Min);
	if (At.X < 0.0 || At.Y < 0.0 || At.X > View.Size.X || At.Y > View.Size.Y)
	{
		return;
	}
	const double F = double(Step) / 100.0;
	// A numbered dot: its places in the Waypoints list.
	for (const FDot& Dot : Dots)
	{
		if (FVector2D::Distance(Dot.At + LaidShift, At) <= 16.0 * F && Clusters.IsValidIndex(Dot.Cluster))
		{
			Listed.Reset();
			for (const int32 Index : Clusters[Dot.Cluster].Indices)
			{
				if (Marks.IsValidIndex(Index))
				{
					Listed.Add({Marks[Index].Map, Marks[Index].Name, Marks[Index].Kind, Marks[Index].DungeonLandblock});
				}
			}
			const FVector2D From = Player.IsValid() ? ACEWaypoint::Coordinates(Player) : View.Center;
			Listed.StableSort([From](const FPlace& A, const FPlace& B) { return FVector2D::DistSquared(A.Map, From) < FVector2D::DistSquared(B.Map, From); });
			bGroupListed = true;
			GroupView = View;
			GroupOfMarks = MarksSerial;
			++ListSerialValue;
			PersonalUIWorld::Log(FString::Printf(TEXT("a group of %d places is listed (map click)"), Listed.Num()));
			return;
		}
	}
	// A mark: that place.
	int32 Best = INDEX_NONE;
	double BestDistance = 9.0 * F;
	for (const FSingle& Single : Singles)
	{
		const double Distance = FVector2D::Distance(Single.At + LaidShift, At);
		if (Distance <= BestDistance)
		{
			BestDistance = Distance;
			Best = Single.Mark;
		}
	}
	if (Marks.IsValidIndex(Best))
	{
		PersonalUIMapDestination::Set(Marks[Best].Map, Marks[Best].Name, Marks[Best].DungeonLandblock, TEXT("map mark"));
		return;
	}
	// An empty spot: the spot itself; indoors it carries the dungeon's landblock.
	PersonalUIMapDestination::Set(PersonalUIMap::ToMap(View, At), FString(), bDungeonMode ? Landblock : 0u, TEXT("map click"));
}

FVector2D SPersonalUIMapSurface::WidgetPxOf(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	return FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) * double(Geometry.Scale > KINDA_SMALL_NUMBER ? Geometry.Scale : 1.f);
}

FReply SPersonalUIMapSurface::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	const FVector2D At = WidgetPxOf(MyGeometry, MouseEvent);
	const FIntRect Area = MapRectPx();
	if (At.X < Area.Min.X || At.Y < Area.Min.Y || At.X > Area.Max.X || At.Y > Area.Max.Y)
	{
		return FReply::Handled();
	}
	bPressed = true;
	bDragging = false;
	PressAt = LastAt = At;
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPersonalUIMapSurface::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bPressed || !HasMouseCapture())
	{
		return FReply::Unhandled();
	}
	const FVector2D At = WidgetPxOf(MyGeometry, MouseEvent);
	if (!bDragging && FVector2D::Distance(At, PressAt) > double(PersonalUISizes::CssPx(DragStartCss, Step)))
	{
		bDragging = true;
	}
	if (bDragging)
	{
		DragBy(At - LastAt);
	}
	LastAt = At;
	return FReply::Handled();
}

FReply SPersonalUIMapSurface::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !bPressed)
	{
		return FReply::Unhandled();
	}
	const bool bClick = !bDragging;
	bPressed = false;
	bDragging = false;
	if (bClick)
	{
		// A press and release without a drag; it acts where it is released.
		ClickAt(WidgetPxOf(MyGeometry, MouseEvent));
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void SPersonalUIMapSurface::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bPressed = false;
	bDragging = false;
}

FReply SPersonalUIMapSurface::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	WheelAt(WidgetPxOf(MyGeometry, MouseEvent), MouseEvent.GetWheelDelta());
	return FReply::Handled();
}

FCursorReply SPersonalUIMapSurface::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return FCursorReply::Cursor(bDragging ? EMouseCursor::GrabHandClosed : EMouseCursor::Default);
}

int32 SPersonalUIMapSurface::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIMapSurfaceData;
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::Paint);
	FKept& Kept = *KeptPaint;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const FSlateRenderTransform& ToScreen = AllottedGeometry.GetAccumulatedRenderTransform();
	const double F = double(Step) / 100.0;
	const int32 Border = PersonalUISizes::CssPx(BorderCss, Step);
	const FIntRect Area(Border, Border, FMath::Max(Border, Size.X - Border), FMath::Max(Border, Size.Y - Border));
	const FVector2D Origin(Area.Min);
	// The laid-out places, moved with the map since their layout.
	const FVector2D Laid = Origin + LaidShift;
	const bool bPlaced = Kept.bValid && Kept.Size == Size && Kept.ToScreen == ToScreen && Kept.Scale == Scale;
	if (!bPlaced)
	{
		// The border: the wooden band between two dark lines, a tick every 12 css px from its inner line.
		Kept.Border.Reset(AllottedGeometry);
		const int32 Line = FMath::Max(1, PersonalUISizes::CssPx(1.f, Step));
		const FVector2D Full(Size);
		Kept.Border.Quad(FVector2D::ZeroVector, FVector2D(Full.X, Border), BorderWood);
		Kept.Border.Quad(FVector2D(0.0, Full.Y - Border), Full, BorderWood);
		Kept.Border.Quad(FVector2D(0.0, Border), FVector2D(Border, Full.Y - Border), BorderWood);
		Kept.Border.Quad(FVector2D(Full.X - Border, Border), FVector2D(Full.X, Full.Y - Border), BorderWood);
		for (const int32 Inset : {0, Border - Line})
		{
			const FVector2D A(Inset, Inset), B(Full.X - Inset, Full.Y - Inset);
			Kept.Border.Quad(A, FVector2D(B.X, A.Y + Line), BorderDark);
			Kept.Border.Quad(FVector2D(A.X, B.Y - Line), B, BorderDark);
			Kept.Border.Quad(A, FVector2D(A.X + Line, B.Y), BorderDark);
			Kept.Border.Quad(FVector2D(B.X - Line, A.Y), B, BorderDark);
		}
		const int32 Pitch = FMath::Max(2, PersonalUISizes::CssPx(12.f, Step));
		const int32 Tick = PersonalUISizes::CssPx(3.f, Step);
		for (int32 X = Area.Min.X + Pitch; X < Area.Max.X; X += Pitch)
		{
			Kept.Border.Quad(FVector2D(X, Border - Line - Tick), FVector2D(X + Line, Border - Line), BorderDark);
			Kept.Border.Quad(FVector2D(X, Full.Y - Border + Line), FVector2D(X + Line, Full.Y - Border + Line + Tick), BorderDark);
		}
		for (int32 Y = Area.Min.Y + Pitch; Y < Area.Max.Y; Y += Pitch)
		{
			Kept.Border.Quad(FVector2D(Border - Line - Tick, Y), FVector2D(Border - Line, Y + Line), BorderDark);
			Kept.Border.Quad(FVector2D(Full.X - Border + Line, Y), FVector2D(Full.X - Border + Line + Tick, Y + Line), BorderDark);
		}
	}
	if (!bPlaced || Kept.Layout != LayoutBuildCount || Kept.Shift != LaidShift)
	{
		// The marks: a gold diamond (a portal's purple) on a dark one.
		Kept.Diamonds.Reset(AllottedGeometry);
		for (const FSingle& Single : Singles)
		{
			const FVector2D At = Laid + Single.At;
			if (Marks.IsValidIndex(Single.Mark) && Marks[Single.Mark].Kind == EPersonalUIMapMark::House)
			{
				// Housing windows (plan 45): a small gold house with a dark edge (12 css px), its door dark (the mock-up's shape).
				PersonalUIMapSurfaceData::HouseMark(Kept.Diamonds, At, F);
				continue;
			}
			Kept.Diamonds.Diamond(At, 6.5 * F, MarkEdge);
			Kept.Diamonds.Diamond(At, 5.0 * F, Marks.IsValidIndex(Single.Mark) && Marks[Single.Mark].Kind == EPersonalUIMapMark::Portal ? MarkPortal : MarkGold);
		}
		Kept.Size = Size;
		Kept.ToScreen = ToScreen;
		Kept.Scale = Scale;
		Kept.Layout = LayoutBuildCount;
		Kept.Shift = LaidShift;
		Kept.bValid = true;
	}
	Kept.Border.Emit(OutDrawElements, LayerId);

	// The map itself.
	FPersonalUIMapPaintArgs MapArgs;
	MapArgs.View = View;
	MapArgs.Shape = EPersonalUIMapShape::Rectangle;
	MapArgs.Origin = Origin;
	MapArgs.bDungeon = bDungeonMode;
	MapArgs.FloorHeight = Player.Location.Z;
	MapArgs.bFillFloors = PersonalUIWorld::Show(PersonalUIWorld::EShow::FillWalkableAreas);
	MapArgs.Terrain = &Terrain;
	int32 Layer = LayerId + 1;
	if (View.Size.X > 0 && View.Size.Y > 0)
	{
		Layer = Painter.Paint(FPersonalUIMapSource::Get(), MapArgs, AllottedGeometry, OutDrawElements, Layer);
	}

	// Everything on the map is cut at the map's edge.
	const FDraw Draw{OutDrawElements, AllottedGeometry, Scale};
	const FSlateRect Clip(FVector2D(AllottedGeometry.LocalToAbsolute(FVector2f(Area.Min) / Scale)), FVector2D(AllottedGeometry.LocalToAbsolute(FVector2f(Area.Max) / Scale)));
	OutDrawElements.PushClip(FSlateClippingZone(Clip));
	const auto OnMap = [&](FVector2D Map) { return Origin + PersonalUIMap::ToPixel(View, Map); };

	// The route UCM runs: gold, the leg to its current point green (his PaintRoute).
	if (Route.Num() > 0)
	{
		static const FSlateRoundedBoxBrush Node(FLinearColor::FromSRGBColor(RouteGold), FLinearColor::FromSRGBColor(FColor(30, 22, 8)), 1.f);
		static const FSlateRoundedBoxBrush NodeCurrent(FLinearColor::FromSRGBColor(RouteCurrent), FLinearColor::FromSRGBColor(FColor(30, 22, 8)), 1.f);
		TArray<FVector2D, TInlineAllocator<64>> Path;
		const auto Flush = [&]
		{
			if (Path.Num() > 1)
			{
				Draw.Lines(Layer, Path, RouteGold, float(2.0 * F));
			}
			Path.Reset();
		};
		for (const ACEWaypoint::FRoutePoint& Point : Route)
		{
			if (!Point.Connect)
			{
				Flush();
			}
			Path.Add(OnMap(ACEWaypoint::Coordinates(Point.Position)));
		}
		Flush();
		for (int32 I = 0; I < Route.Num(); ++I)
		{
			const FVector2D At = OnMap(ACEWaypoint::Coordinates(Route[I].Position));
			if (Route[I].Current && I > 0 && Route[I].Connect)
			{
				const FVector2D Leg[] = {OnMap(ACEWaypoint::Coordinates(Route[I - 1].Position)), At};
				Draw.Lines(Layer + 1, Leg, RouteCurrent, float(2.0 * F));
			}
			Draw.Circle(Layer + 2, At, 3.0 * F, Route[I].Current ? NodeCurrent : Node);
		}
	}
	Layer += 3;

	Kept.Diamonds.Emit(OutDrawElements, Layer);
	const FSlateFontInfo Font = LabelFont();
	for (const FLabel& Label : Labels)
	{
		Draw.Text(Layer + 1, Laid + Label.At, Label.Text, Font, LabelInk);
	}
	if (Dots.Num() > 0)
	{
		// A numbered dot: 32 css px across; the light blue ring, the black one, the cream face with the count.
		static const FSlateRoundedBoxBrush Ring(FLinearColor::FromSRGBColor(MarkEdge), FLinearColor::FromSRGBColor(DotRing), 2.5f);
		static const FSlateRoundedBoxBrush Face(FLinearColor::FromSRGBColor(DotFill), FLinearColor::FromSRGBColor(DotFill), 0.f);
		PersonalUIFonts::FSpec CountSpec = LabelSpec();
		CountSpec.Css = 13.f;
		const FSlateFontInfo CountFont = PersonalUIFonts::Font(CountSpec);
		const int32 LineH = PersonalUIFonts::LineHeightPx(CountSpec, Step);
		for (const FDot& Dot : Dots)
		{
			const FVector2D At = Laid + Dot.At;
			Draw.Circle(Layer + 2, At, 16.0 * F, Ring);
			Draw.Circle(Layer + 3, At, 11.5 * F, Face);
			const int32 Width = PersonalUIFonts::WidthPx(Dot.Count, CountSpec, Step);
			Draw.Text(Layer + 4, At - FVector2D(Width * 0.5, LineH * 0.5), Dot.Count, CountFont, MarkEdge);
		}
	}
	Layer += 5;

	// A plugin's map markers, in his three shapes.
	for (const FPluginMark& Mark : PluginMarks)
	{
		const FVector2D At = OnMap(Mark.Map);
		const FColor Color = Mark.Color.ToFColor(true);
		if (Mark.Shape == TEXT("!"))
		{
			PersonalUIFonts::FSpec Spec = LabelSpec();
			Spec.Css = 18.f;
			Draw.Text(Layer, At - FVector2D(3.0 * F, 12.0 * F), TEXT("!"), PersonalUIFonts::Font(Spec), Color);
		}
		else if (Mark.Shape == TEXT("arrow"))
		{
			const FVector2D Outline[] = {At + FVector2D(-6, -7) * F, At + FVector2D(6, -7) * F, At + FVector2D(0, 5) * F, At + FVector2D(-6, -7) * F};
			Draw.Lines(Layer, Outline, Color, float(2.0 * F));
		}
		else
		{
			const FVector2D Outline[] = {At + FVector2D(0, -6) * F, At + FVector2D(6, 0) * F, At + FVector2D(0, 6) * F, At + FVector2D(-6, 0) * F, At + FVector2D(0, -6) * F};
			Draw.Lines(Layer, Outline, Color, float(2.0 * F));
		}
	}

	// The destination: the green ring with its dot. One tied to another dungeon is not drawn (as his), nor one outdoors on a dungeon's outline.
	if (PersonalUIMapDestination::Has())
	{
		const FPersonalUIMapDestination& Destination = PersonalUIMapDestination::Get();
		if (IsDestinationShown())
		{
			static const FSlateRoundedBoxBrush RingBrush(FLinearColor::Transparent, FLinearColor::FromSRGBColor(DestinationGreen), 2.f);
			static const FSlateRoundedBoxBrush DotBrush(FLinearColor::FromSRGBColor(DestinationGreen), FLinearColor::FromSRGBColor(DestinationGreen), 0.f);
			const FVector2D At = OnMap(Destination.Coordinates);
			Draw.Circle(Layer + 1, At, 7.0 * F, RingBrush);
			Draw.Circle(Layer + 1, At, 2.0 * F, DotBrush);
		}
	}

	// The character: a gold triangle along its facing.
	if (Player.IsValid())
	{
		FSolid& Triangle = Kept.Triangle;
		const FVector2D At = OnMap(ACEWaypoint::Coordinates(Player));
		const FVector Facing = Player.GetAceForwardInAcSpace();
		FVector2D Forward(Facing.X, -Facing.Y);
		Forward = Forward.IsNearlyZero() ? FVector2D(0.0, -1.0) : Forward.GetSafeNormal();
		const FVector2D Right(-Forward.Y, Forward.X);
		const FVector2D Tip = At + Forward * 10.0 * F, Left = At - Forward * 7.0 * F - Right * 6.0 * F, Other = At - Forward * 7.0 * F + Right * 6.0 * F;
		Triangle.Reset(AllottedGeometry);
		Triangle.Triangle(Tip, Other, Left, MarkGold);
		Triangle.Emit(OutDrawElements, Layer + 2);
		const FVector2D Outline[] = {Tip, Other, Left, Tip};
		Draw.Lines(Layer + 3, Outline, FColor(30, 22, 8), FMath::Max(1.f, float(F)));
	}
	OutDrawElements.PopClip();
	return Layer + 4;
}
