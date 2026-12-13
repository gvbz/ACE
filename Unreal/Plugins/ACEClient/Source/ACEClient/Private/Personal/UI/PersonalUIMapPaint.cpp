#include "Personal/UI/PersonalUIMapPaint.h"
#include "Personal/UI/PersonalUIMapPerf.h"
#include "Personal/UI/PersonalUITerrainOverlay.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"

namespace
{
	/** The view's shape in view pixels: a convex polygon, with the inward side of each edge. */
	struct FMapClip
	{
		TArray<FVector2D> Points;
		TArray<FVector2D> Inward;
		FBox2D Box = FBox2D(ForceInit);
		bool bDisc = false;
		FVector2D Center = FVector2D::ZeroVector;
		/** A disc's polygon holds every point this near its center. */
		double InnerRadius = 0.0;

		void Close()
		{
			FVector2D Middle = FVector2D::ZeroVector;
			for (const FVector2D& P : Points)
			{
				Middle += P;
				Box += P;
			}
			Middle /= double(Points.Num());
			Inward.SetNum(Points.Num());
			for (int32 I = 0; I < Points.Num(); ++I)
			{
				const FVector2D Edge = Points[(I + 1) % Points.Num()] - Points[I];
				FVector2D Normal = FVector2D(-Edge.Y, Edge.X).GetSafeNormal();
				Inward[I] = FVector2D::DotProduct(Normal, Middle - Points[I]) >= 0.0 ? Normal : -Normal;
			}
		}
	};

	FMapClip MakeClip(const FPersonalUIMapView& View, EPersonalUIMapShape Shape)
	{
		FMapClip Clip;
		const FVector2D Size(View.Size);
		if (Shape == EPersonalUIMapShape::Disc)
		{
			constexpr int32 Sides = FPersonalUIMapPainter::DiscSides;
			const double Radius = 0.5 * FMath::Min(Size.X, Size.Y);
			Clip.bDisc = true;
			Clip.Center = Size * 0.5;
			Clip.InnerRadius = Radius * FMath::Cos(UE_DOUBLE_PI / Sides);
			Clip.Points.Reserve(Sides);
			for (int32 I = 0; I < Sides; ++I)
			{
				const double Angle = 2.0 * UE_DOUBLE_PI * I / Sides;
				Clip.Points.Add(Clip.Center + FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)) * Radius);
			}
		}
		else
		{
			Clip.Points = {FVector2D::ZeroVector, FVector2D(Size.X, 0.0), Size, FVector2D(0.0, Size.Y)};
		}
		Clip.Close();
		return Clip;
	}

	/**
	 * Where an edge crosses a cut line. Two pictures that share the edge walk it in opposite directions: the ends are put in one
	 * order first, so both get the very same point and no seam opens along the cut.
	 */
	FVector2D Crossing(FVector2D A, FVector2D B, double DistanceA, double DistanceB)
	{
		if (B.X < A.X || (B.X == A.X && B.Y < A.Y))
		{
			Swap(A, B);
			Swap(DistanceA, DistanceB);
		}
		return A + (B - A) * (DistanceA / (DistanceA - DistanceB));
	}

	/** Cuts a convex polygon to the shape. False when nothing of it is left. */
	bool Cut(const FMapClip& Clip, TArray<FVector2D>& Polygon, TArray<FVector2D>& Scratch)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& P : Polygon)
		{
			Box += P;
		}
		if (!Box.Intersect(Clip.Box))
		{
			return false;
		}
		if (Clip.bDisc)
		{
			bool bInside = true;
			for (const FVector2D& P : Polygon)
			{
				bInside &= FVector2D::DistSquared(P, Clip.Center) <= FMath::Square(Clip.InnerRadius);
			}
			if (bInside)
			{
				return true;
			}
		}
		else if (Box.Min.X >= Clip.Box.Min.X && Box.Min.Y >= Clip.Box.Min.Y && Box.Max.X <= Clip.Box.Max.X && Box.Max.Y <= Clip.Box.Max.Y)
		{
			return true;
		}
		for (int32 Edge = 0; Edge < Clip.Points.Num(); ++Edge)
		{
			const FVector2D& On = Clip.Points[Edge];
			const FVector2D& Normal = Clip.Inward[Edge];
			Scratch.Reset();
			for (int32 I = 0; I < Polygon.Num(); ++I)
			{
				const FVector2D& A = Polygon[I];
				const FVector2D& B = Polygon[(I + 1) % Polygon.Num()];
				const double DistanceA = FVector2D::DotProduct(A - On, Normal);
				const double DistanceB = FVector2D::DotProduct(B - On, Normal);
				if (DistanceA >= 0.0)
				{
					Scratch.Add(A);
				}
				if ((DistanceA >= 0.0) != (DistanceB >= 0.0))
				{
					Scratch.Add(Crossing(A, B, DistanceA, DistanceB));
				}
			}
			Swap(Polygon, Scratch);
			if (Polygon.Num() < 3)
			{
				return false;
			}
		}
		return true;
	}

	/** Cuts a line to the shape drawn in by Inset pixels. False when nothing of it is left. */
	bool CutLine(const FMapClip& Clip, FVector2D& A, FVector2D& B, double Inset)
	{
		if (Clip.bDisc)
		{
			const double Inner = FMath::Max(Clip.InnerRadius - Inset, 0.0);
			if (FVector2D::DistSquared(A, Clip.Center) <= Inner * Inner && FVector2D::DistSquared(B, Clip.Center) <= Inner * Inner)
			{
				return true;
			}
		}
		if (FMath::Max(A.X, B.X) < Clip.Box.Min.X || FMath::Min(A.X, B.X) > Clip.Box.Max.X || FMath::Max(A.Y, B.Y) < Clip.Box.Min.Y || FMath::Min(A.Y, B.Y) > Clip.Box.Max.Y)
		{
			return false;
		}
		double From = 0.0, To = 1.0;
		for (int32 Edge = 0; Edge < Clip.Points.Num(); ++Edge)
		{
			const double DistanceA = FVector2D::DotProduct(A - Clip.Points[Edge], Clip.Inward[Edge]) - Inset;
			const double DistanceB = FVector2D::DotProduct(B - Clip.Points[Edge], Clip.Inward[Edge]) - Inset;
			if (DistanceA < 0.0 && DistanceB < 0.0)
			{
				return false;
			}
			if (DistanceA < 0.0)
			{
				From = FMath::Max(From, DistanceA / (DistanceA - DistanceB));
			}
			else if (DistanceB < 0.0)
			{
				To = FMath::Min(To, DistanceA / (DistanceA - DistanceB));
			}
		}
		if (To <= From)
		{
			return false;
		}
		const FVector2D Start = A, Along = B - A;
		A = Start + Along * From;
		B = Start + Along * To;
		return true;
	}

	/** Makes the vertices of one build: view pixels to the screen, polygons to triangles. */
	struct FMapGeometry
	{
		const FMapClip& Clip;
		const FSlateRenderTransform& ToScreen;
		FVector2D Origin;
		float Scale;
		TArray<FVector2D> Polygon, Scratch;

		FVector2f Screen(FVector2D ViewPixel) const
		{
			return ToScreen.TransformPoint(FVector2f((Origin + ViewPixel) / double(Scale)));
		}

		static void Add(FPersonalUIMapPainter::FBatch& Batch, FVector2f At, FVector2f Uv, FColor Color)
		{
			Batch.Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(FSlateRenderTransform(), At, Uv, Color));
		}

		/** The polygon as a fan. Uv gives a view pixel's texture point. */
		template <class FUv>
		void AddPolygon(FPersonalUIMapPainter::FBatch& Batch, FColor Color, FUv&& Uv)
		{
			const SlateIndex First = SlateIndex(Batch.Vertices.Num());
			for (const FVector2D& P : Polygon)
			{
				Add(Batch, Screen(P), Uv(P), Color);
			}
			for (int32 I = 2; I < Polygon.Num(); ++I)
			{
				Batch.Indices.Add(First);
				Batch.Indices.Add(First + SlateIndex(I - 1));
				Batch.Indices.Add(First + SlateIndex(I));
			}
		}

		/**
		 * A picture over a turned rectangle, cut to the shape. The rectangle's four corners are in view pixels, each worked out from
		 * its own map point so that neighbors get the very same corners; the texture points are those of the north-west, north-east
		 * and south-west corners.
		 */
		void AddPicture(FPersonalUIMapPainter::FBatch& Batch, FVector2D NW, FVector2D NE, FVector2D SE, FVector2D SW, FVector2f UvNW, FVector2f UvNE, FVector2f UvSW)
		{
			const FVector2D Across = NE - NW, Down = SW - NW;
			const double AcrossSquared = Across.SizeSquared(), DownSquared = Down.SizeSquared();
			if (AcrossSquared < 1e-12 || DownSquared < 1e-12)
			{
				return;
			}
			Polygon.Reset();
			Polygon.Append({NW, NE, SE, SW});
			if (!Cut(Clip, Polygon, Scratch))
			{
				return;
			}
			AddPolygon(Batch, FColor::White, [&](const FVector2D& P)
			{
				const float S = float(FVector2D::DotProduct(P - NW, Across) / AcrossSquared);
				const float T = float(FVector2D::DotProduct(P - NW, Down) / DownSquared);
				return UvNW + (UvNE - UvNW) * S + (UvSW - UvNW) * T;
			});
		}

		/** A one-color rectangle over a turned map box, cut to the shape. */
		void AddQuad(FPersonalUIMapPainter::FBatch& Batch, FVector2D NW, FVector2D NE, FVector2D SE, FVector2D SW, FColor Color)
		{
			Polygon.Reset();
			Polygon.Append({NW, NE, SE, SW});
			if (Cut(Clip, Polygon, Scratch))
			{
				AddPolygon(Batch, Color, [](const FVector2D&) { return FVector2f(0.5f, 0.5f); });
			}
		}

		/** A one-color triangle, cut to the shape. */
		void AddTriangle(FPersonalUIMapPainter::FBatch& Batch, FVector2D A, FVector2D B, FVector2D C, FColor Color)
		{
			Polygon.Reset();
			Polygon.Append({A, B, C});
			if (Cut(Clip, Polygon, Scratch))
			{
				AddPolygon(Batch, Color, [](const FVector2D&) { return FVector2f(0.5f, 0.5f); });
			}
		}

		/**
		 * A line of a width in pixels, cut to the shape: a quad with a soft edge of one pixel on each side (the color fades to
		 * nothing), as Slate's antialiased lines look.
		 */
		void AddLine(FPersonalUIMapPainter::FBatch& Batch, FVector2D A, FVector2D B, double Width, FColor Color)
		{
			const double Core = FMath::Max(Width * 0.5 - 0.5, 0.0), Outer = Width * 0.5 + 0.5;
			// Nothing of the quad may pass the shape's edge: the line ends its own half width and half a pixel before it.
			if (!CutLine(Clip, A, B, Outer + 0.5))
			{
				return;
			}
			const double Length = FVector2D::Distance(A, B);
			if (Length < 1e-6)
			{
				return;
			}
			const FVector2D Along = (B - A) / Length, Side(-Along.Y, Along.X);
			const FVector2D Ends[2] = {A - Along * 0.5, B + Along * 0.5};
			const double Offsets[4] = {-Outer, -Core, Core, Outer};
			const FColor Clear(Color.R, Color.G, Color.B, 0);
			const SlateIndex First = SlateIndex(Batch.Vertices.Num());
			for (const FVector2D& End : Ends)
			{
				for (int32 I = 0; I < 4; ++I)
				{
					Add(Batch, Screen(End + Side * Offsets[I]), FVector2f(0.5f, 0.5f), I == 0 || I == 3 ? Clear : Color);
				}
			}
			for (SlateIndex I = 0; I < 3; ++I)
			{
				Batch.Indices.Append({First + I, First + I + 1, First + I + 5, First + I, First + I + 5, First + I + 4});
			}
		}
	};

	/** Which floors are bright at a height: changes only when a floor crosses the band. */
	uint32 NearFloors(const FPersonalUIMapDungeon& Dungeon, double Height, bool bFills)
	{
		uint32 Hash = 0;
		const TArray<FPersonalUIMapDungeon::FLine>& Lines = Dungeon.Lines();
		for (int32 I = 0; I < Lines.Num(); ++I)
		{
			if (FMath::Abs(Lines[I].Z - Height) < FPersonalUIMapDungeon::FloorBand)
			{
				Hash = HashCombineFast(Hash, uint32(I));
			}
		}
		if (bFills)
		{
			const TArray<FPersonalUIMapDungeon::FFill>& Fills = Dungeon.Fills();
			for (int32 I = 0; I < Fills.Num(); ++I)
			{
				if (FMath::Abs(Fills[I].Z - Height) < FPersonalUIMapDungeon::FloorBand)
				{
					Hash = HashCombineFast(Hash, uint32(I) | 0x80000000u);
				}
			}
		}
		return Hash;
	}

	/** A batch of a kind on a layer; a new one when the last is near the 16-bit index limit. */
	FPersonalUIMapPainter::FBatch& BatchFor(TArray<FPersonalUIMapPainter::FBatch>& Batches, FPersonalUIMapPainter::EBatch Kind, int32 Layer)
	{
		if (Batches.Num() > 0 && Batches.Last().Kind == Kind && Batches.Last().Layer == Layer && Batches.Last().Vertices.Num() < 60000)
		{
			return Batches.Last();
		}
		FPersonalUIMapPainter::FBatch& Batch = Batches.AddDefaulted_GetRef();
		Batch.Kind = Kind;
		Batch.Layer = Layer;
		return Batch;
	}
}

FColor FPersonalUIMapPainter::FillColor(bool bNear)
{
	// His fill is custom vertices with these numbers as the bytes.
	return (bNear ? FLinearColor(.055f, .24f, .34f) : FLinearColor(.025f, .065f, .095f)).ToFColor(false);
}

FColor FPersonalUIMapPainter::LineColor(bool bNear)
{
	// His lines are Slate lines, whose tint Slate turns into sRGB bytes.
	return (bNear ? FLinearColor(.25f, .72f, .82f) : FLinearColor(.12f, .2f, .27f)).ToFColor(true);
}

FColor FPersonalUIMapPainter::SeaColor()
{
	// The bake's color for the sea's terrain type (20), as the far picture shows it.
	return FColor(31, 36, 62);
}

FLinearColor FPersonalUIMapPainter::GroundColor()
{
	return FLinearColor(FColor(0x0D, 0x11, 0x18));
}

int32 FPersonalUIMapPainter::Paint(FPersonalUIMapSource& Source, const FPersonalUIMapPaintArgs& Args, const FGeometry& Geometry, FSlateWindowElementList& Out, int32 LayerId)
{
	Build(Source, Args, Geometry.GetAccumulatedRenderTransform(), Geometry.Scale > KINDA_SMALL_NUMBER ? Geometry.Scale : 1.f);
	return Emit(Out, LayerId);
}

int32 FPersonalUIMapPainter::SlideMarginPx(const FPersonalUIMapView& View)
{
	return FMath::Max(MinSlideMarginPx, FMath::RoundToInt32(SlideMarginShare * double(FMath::Min(View.Size.X, View.Size.Y))));
}

double FPersonalUIMapPainter::MaskReach()
{
	return 1.0 / FMath::Cos(UE_DOUBLE_PI / double(4 * DiscMaskQuads)) - 1.0;
}

FVector2f FPersonalUIMapPainter::OnScreenNow(FVector2f Kept) const
{
	if (!bTurned)
	{
		return Kept + SlideOnScreen;
	}
	const FVector2f From = Kept - MiddleOnScreen;
	return MiddleOnScreen + TurnX * From.X + TurnY * From.Y + SlideOnScreen;
}

namespace
{
	/** Plan 47: what the terrain layer's picture is now, for the key (0 with no layer). */
	uint32 TerrainVersionOf(const FPersonalUIMapPaintArgs& Args)
	{
		return Args.Terrain ? Args.Terrain->Version() + 1u : 0u;
	}
}

bool FPersonalUIMapPainter::Build(FPersonalUIMapSource& Source, const FPersonalUIMapPaintArgs& Args, const FSlateRenderTransform& ToScreen, float Scale)
{
	const FPersonalUIMapDungeon& Dungeon = Source.Dungeon();
	const bool bKeep = bKeepWhileSliding;
	const bool bDisc = Args.Shape == EPersonalUIMapShape::Disc;
	bool bCurrent = Key.bValid && Key.Args.Shape == Args.Shape && Key.Args.Origin == Args.Origin && Key.ToScreen == ToScreen
		&& Key.Scale == Scale && Key.Args.bDungeon == Args.bDungeon && bWide == bKeep;
	FVector2D NewSlide = FVector2D::ZeroVector;
	double NewTurn = 0.0;
	if (bCurrent && bKeep)
	{
		// The same view but for its middle (and a disc's angle): the geometry is kept and moved, while the slide stays inside the
		// margin and goes on.
		bCurrent = Key.Args.View.Size == Args.View.Size && Key.Args.View.PixelsPerUnit == Args.View.PixelsPerUnit && (bDisc || Key.Args.View.AngleDeg == Args.View.AngleDeg);
		if (bCurrent)
		{
			NewSlide = PersonalUIMap::ToPixel(Args.View, Key.Args.View.Center) - FVector2D(Args.View.Size) * 0.5;
			NewTurn = Args.View.AngleDeg - Key.Args.View.AngleDeg;
			const double Margin = double(SlideMarginPx(Args.View));
			const bool bAway = !NewSlide.IsNearlyZero(1e-6) || !FMath::IsNearlyZero(NewTurn, 1e-9);
			const bool bAtRest = bAway && NewSlide.Equals(LastSlide, 1e-6) && FMath::IsNearlyEqual(NewTurn, LastTurn, 1e-9);
			bCurrent = FMath::Abs(NewSlide.X) <= Margin && FMath::Abs(NewSlide.Y) <= Margin && !bAtRest;
			LastSlide = NewSlide;
			LastTurn = NewTurn;
		}
	}
	else if (bCurrent)
	{
		bCurrent = Key.Args.View == Args.View;
	}
	uint32 NearHash = 0;
	bool bHashed = false;
	if (bCurrent && !Args.bDungeon)
	{
		bCurrent = Key.FarVersion == Source.FarVersion() && Key.TilesVersion == Source.TilesVersion() && Key.TerrainVersion == TerrainVersionOf(Args)
			&& Key.Args.Terrain == Args.Terrain;
	}
	else if (bCurrent)
	{
		bCurrent = Key.DungeonVersion == Dungeon.Version() && Key.Args.bFillFloors == Args.bFillFloors;
		if (bCurrent && Key.Args.FloorHeight != Args.FloorHeight)
		{
			// The height moved: the geometry stays unless a floor crossed into or out of the bright band.
			NearHash = NearFloors(Dungeon, Args.FloorHeight, Args.bFillFloors);
			bHashed = true;
			bCurrent = NearHash == Key.NearHash;
			if (bCurrent)
			{
				Key.Args.FloorHeight = Args.FloorHeight;
			}
		}
	}
	if (bCurrent)
	{
		SlideValue = NewSlide;
		SlideOnScreen = ToScreen.TransformVector(FVector2f(NewSlide) / Scale);
		TurnValue = NewTurn;
		bTurned = bDisc && !FMath::IsNearlyZero(NewTurn, 1e-9);
		if (bTurned)
		{
			// The turn in view pixels, read from the two views themselves: where the kept view's two axes point in the view now.
			const FVector2D Middle = FVector2D(Args.View.Size) * 0.5;
			const double Unit = 1.0 / Args.View.PixelsPerUnit;
			const FVector2D KeptX = PersonalUIMap::ToPixel(Key.Args.View, Key.Args.View.Center + FVector2D(Unit, 0.0)) - Middle;
			const FVector2D KeptY = PersonalUIMap::ToPixel(Key.Args.View, Key.Args.View.Center + FVector2D(0.0, Unit)) - Middle;
			const FVector2D NowX = PersonalUIMap::ToPixel(Args.View, Key.Args.View.Center + FVector2D(Unit, 0.0)) - (Middle + NewSlide);
			const FVector2D NowY = PersonalUIMap::ToPixel(Args.View, Key.Args.View.Center + FVector2D(0.0, Unit)) - (Middle + NewSlide);
			// A view pixel offset V = a KeptX + b KeptY (the two are at right angles and one pixel long) goes to a NowX + b NowY.
			const FVector2D PixelX = NowX * KeptX.X + NowY * KeptY.X, PixelY = NowX * KeptX.Y + NowY * KeptY.Y;
			// The same on the screen: the layout transform's own matrix around it.
			const FVector2f ScreenX = ToScreen.TransformVector(FVector2f(1.f, 0.f)), ScreenY = ToScreen.TransformVector(FVector2f(0.f, 1.f));
			const float Det = ScreenX.X * ScreenY.Y - ScreenY.X * ScreenX.Y;
			if (FMath::Abs(Det) > 1e-12f)
			{
				const auto Turned = [&](FVector2f OnScreen)
				{
					// Back to a view pixel offset, turned, and to the screen again.
					const FVector2f Local((OnScreen.X * ScreenY.Y - OnScreen.Y * ScreenY.X) / Det, (OnScreen.Y * ScreenX.X - OnScreen.X * ScreenX.Y) / Det);
					const FVector2D To = PixelX * double(Local.X) + PixelY * double(Local.Y);
					return ScreenX * float(To.X) + ScreenY * float(To.Y);
				};
				TurnX = Turned(FVector2f(1.f, 0.f));
				TurnY = Turned(FVector2f(0.f, 1.f));
			}
			else
			{
				bTurned = false;
			}
		}
		return false;
	}
	if (Args.bDungeon && !bHashed)
	{
		NearHash = NearFloors(Dungeon, Args.FloorHeight, Args.bFillFloors);
	}
	bWide = bKeep;
	SlideValue = LastSlide = FVector2D::ZeroVector;
	SlideOnScreen = FVector2f::ZeroVector;
	TurnValue = LastTurn = 0.0;
	bTurned = false;
	ViewClips.Reset();
	// What is made: the view itself, or (kept while sliding) the view grown by the margin, which the clip cuts back to the view.
	FPersonalUIMapPaintArgs Made = Args;
	if (bWide)
	{
		const int32 Margin = SlideMarginPx(Args.View);
		const auto OnScreen = [&](FVector2D ViewPixel) { return FVector2D(ToScreen.TransformPoint(FVector2f((Args.Origin + ViewPixel) / double(Scale)))); };
		if (bDisc)
		{
			// A square around the disc's mask, grown so that the mask stays inside it at every turn while the slide is inside the
			// margin on both axes. It is made as a rectangle: nothing is cut to the round shape.
			const FVector2D Middle = FVector2D(Args.View.Size) * 0.5;
			const double Radius = 0.5 * double(FMath::Min(Args.View.Size.X, Args.View.Size.Y));
			const double Reach = Radius * (1.0 + MaskReach());
			const int32 Side = 2 * FMath::CeilToInt32(Reach + UE_DOUBLE_SQRT_2 * double(Margin) + 1.0);
			Made.Shape = EPersonalUIMapShape::Rectangle;
			Made.View.Size = FIntPoint(Side, Side);
			Made.Origin = Args.Origin + Middle - FVector2D(Side, Side) * 0.5;
			MiddleOnScreen = FVector2f(OnScreen(Middle));
			for (int32 I = 0; I < DiscMaskQuads; ++I)
			{
				const double Angle = 0.5 * UE_DOUBLE_PI * double(I) / double(DiscMaskQuads);
				const FVector2D Across = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius, Down(-Across.Y, Across.X);
				ViewClips.Emplace(OnScreen(Middle - Across - Down), OnScreen(Middle + Across - Down), OnScreen(Middle - Across + Down), OnScreen(Middle + Across + Down));
			}
		}
		else
		{
			Made.View.Size += FIntPoint(2 * Margin, 2 * Margin);
			Made.Origin -= FVector2D(Margin, Margin);
			ViewClips.Emplace(OnScreen(FVector2D::ZeroVector), OnScreen(FVector2D(Args.View.Size.X, 0.0)), OnScreen(FVector2D(0.0, Args.View.Size.Y)), OnScreen(FVector2D(Args.View.Size)));
		}
	}
	Key.Args = Args;
	Key.ToScreen = ToScreen;
	Key.Scale = Scale;
	Key.FarVersion = Source.FarVersion();
	Key.TilesVersion = Source.TilesVersion();
	Key.TerrainVersion = TerrainVersionOf(Args);
	Key.DungeonVersion = Dungeon.Version();
	Key.NearHash = NearHash;
	Key.bValid = true;
	++BuildCount;
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::PainterBuild);
	PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::PainterBuilds);
	BatchList.Reset();
	LayerCount = 1;
	if (Args.View.Size.X > 0 && Args.View.Size.Y > 0 && Args.View.PixelsPerUnit > 0.0)
	{
		if (Args.bDungeon)
		{
			BuildDungeon(Dungeon, Made, ToScreen, Scale);
		}
		else
		{
			BuildOutdoors(Source, Made, ToScreen, Scale);
		}
	}
	return true;
}

void FPersonalUIMapPainter::BuildDungeon(const FPersonalUIMapDungeon& Dungeon, const FPersonalUIMapPaintArgs& Args, const FSlateRenderTransform& ToScreen, float Scale)
{
	const FPersonalUIMapView& View = Args.View;
	const FMapClip Clip = MakeClip(View, Args.Shape);
	FMapGeometry Geometry{Clip, ToScreen, Args.Origin, Scale};

	// The black ground: the shape itself.
	{
		FBatch& Ground = BatchList.AddDefaulted_GetRef();
		Ground.Kind = EBatch::Ground;
		Geometry.Polygon = Clip.Points;
		Geometry.AddPolygon(Ground, FColor::Black, [](const FVector2D&) { return FVector2f(0.5f, 0.5f); });
	}
	const auto IsNear = [&Args](double Z) { return FMath::Abs(Z - Args.FloorHeight) < FPersonalUIMapDungeon::FloorBand; };
	// The other floors first: the floor the character is on stays readable where rooms lie over each other.
	LayerCount = 5;
	for (const bool bNear : {false, true})
	{
		if (Args.bFillFloors)
		{
			const FColor Color = FillColor(bNear);
			for (const FPersonalUIMapDungeon::FFill& Fill : Dungeon.Fills())
			{
				if (IsNear(Fill.Z) == bNear)
				{
					Geometry.AddTriangle(BatchFor(BatchList, EBatch::Fill, bNear ? 2 : 1), PersonalUIMap::ToPixel(View, Fill.A), PersonalUIMap::ToPixel(View, Fill.B),
						PersonalUIMap::ToPixel(View, Fill.C), Color);
				}
			}
		}
	}
	for (const bool bNear : {false, true})
	{
		const FColor Color = LineColor(bNear);
		const double Width = FMath::Max(1.0, double(LineWidth(bNear)) * Scale);
		for (const FPersonalUIMapDungeon::FLine& Line : Dungeon.Lines())
		{
			if (IsNear(Line.Z) == bNear)
			{
				Geometry.AddLine(BatchFor(BatchList, EBatch::Lines, bNear ? 4 : 3), PersonalUIMap::ToPixel(View, Line.A), PersonalUIMap::ToPixel(View, Line.B), Width, Color);
			}
		}
	}
}

void FPersonalUIMapPainter::BuildOutdoors(FPersonalUIMapSource& Source, const FPersonalUIMapPaintArgs& Args, const FSlateRenderTransform& ToScreen, float Scale)
{
	const FPersonalUIMapView& View = Args.View;
	const FMapClip Clip = MakeClip(View, Args.Shape);
	FMapGeometry Geometry{Clip, ToScreen, Args.Origin, Scale};

	// A picture's edges on whole screen pixels, where the view's pixels are the screen's and the map is not turned off the axes.
	float A = 0.f, B = 0.f, C = 0.f, D = 0.f;
	ToScreen.GetMatrix().GetMatrix(A, B, C, D);
	const bool bPixels = FMath::IsNearlyEqual(A, Scale, 1e-4f) && FMath::IsNearlyEqual(D, Scale, 1e-4f) && FMath::IsNearlyZero(B, 1e-4f) && FMath::IsNearlyZero(C, 1e-4f);
	const double Quarter = FMath::Fmod(FMath::Abs(View.AngleDeg), 90.0);
	const bool bSnap = bPixels && (Quarter < 1e-9 || 90.0 - Quarter < 1e-9);
	const auto Corner = [&](FVector2D Map)
	{
		const FVector2D Pixel = PersonalUIMap::ToPixel(View, Map);
		if (!bSnap)
		{
			return Pixel;
		}
		const FVector2f On = Geometry.Screen(Pixel);
		return Pixel + FVector2D(FMath::RoundToFloat(On.X) - On.X, FMath::RoundToFloat(On.Y) - On.Y);
	};

	// The ground: the shape itself.
	{
		FBatch& Ground = BatchList.AddDefaulted_GetRef();
		Ground.Kind = EBatch::Ground;
		Geometry.Polygon = Clip.Points;
		// Slate's vertex colors are sRGB bytes (FSlateElementBatcher::PackVertexColor).
		Geometry.AddPolygon(Ground, GroundColor().ToFColor(true), [](const FVector2D&) { return FVector2f(0.5f, 0.5f); });
	}

	// The far view over the whole world. A texel's middle is a cell corner (as the far terrain's mesh reads it), row 0 the south edge.
	if (UTexture2D* FarTexture = Source.FarTexture())
	{
		const FBox2D World = PersonalUIMap::World();
		constexpr float Texels = float(FPersonalFarTerrainBake::ColorTextureSize);
		constexpr float Low = 0.5f / Texels, High = (float(FPersonalFarTerrainBake::Dim - 1) + 0.5f) / Texels;
		FBatch& Far = BatchList.AddDefaulted_GetRef();
		Far.Kind = EBatch::Far;
		Far.Layer = LayerCount++;
		Far.Brush = Source.FarBrush();
		Far.Texture = FarTexture;
		Geometry.AddPicture(Far, Corner(FVector2D(World.Min.X, World.Max.Y)), Corner(World.Max), Corner(FVector2D(World.Max.X, World.Min.Y)), Corner(World.Min),
			FVector2f(Low, High), FVector2f(High, High), FVector2f(Low, Low));

		// The DAT's edge is not sea in the bake: a block of holes at the world's north-west corner (cell corners 0 to 50 east, 1997
		// to 2040 north), a block of land types at its south-west corner, and the first corner column and row on the west and south edges. The map draws them in the sea's color; the
		// far terrain's picture itself is not changed. Each cover reaches one cell further in, where the picture blends.
		const double Cell = World.GetSize().X / double(FPersonalFarTerrainBake::Dim - 1);
		const FColor Sea = SeaColor();
		const auto Cover = [&](FBatch& Batch, double West, double South, double East, double North)
		{
			const FVector2D Min = World.Min + FVector2D(West, South) * Cell, Max = World.Min + FVector2D(East, North) * Cell;
			Geometry.AddQuad(Batch, Corner(FVector2D(Min.X, Max.Y)), Corner(Max), Corner(FVector2D(Max.X, Min.Y)), Corner(Min), Sea);
		};
		constexpr double Last = double(FPersonalFarTerrainBake::Dim - 1);
		FBatch Covers;
		Covers.Kind = EBatch::Sea;
		Cover(Covers, 0.0, 1996.0, 51.0, Last);
		// The same at the south-west corner: a block of 16 by 16 cells of land types (cell corners 0 to 16 both ways).
		Cover(Covers, 0.0, 0.0, 17.0, 17.0);
		// Zoomed out, the texture's smaller mips spread the strips over two screen pixels: the strips' covers are at least 2.5 px wide.
		const double Strip = FMath::Max(1.0, 2.5 / (View.PixelsPerUnit * Cell));
		Cover(Covers, 0.0, 0.0, Strip, Last);
		Cover(Covers, 0.0, 0.0, Last, Strip);
		if (Covers.Vertices.Num() > 0)
		{
			Covers.Layer = LayerCount++;
			BatchList.Add(MoveTemp(Covers));
		}
	}

	// The tiles that reach into the view, coarse first (the builder's order), each detail step a layer above the last.
	// A view wider than the source's limit for live tiles draws the far view alone, whatever tiles another view holds.
	if (const TArray<TSharedPtr<FACEWaypointTiles::FTile>>* Tiles = FPersonalUIMapSource::WantsTiles(View) ? Source.Tiles() : nullptr)
	{
		const FBox2D Visible = Args.Shape == EPersonalUIMapShape::Disc ? PersonalUIMap::VisibleDiscBox(View) : PersonalUIMap::VisibleBox(View);
		FIntPoint Step(-1, -1);
		for (const TSharedPtr<FACEWaypointTiles::FTile>& Tile : *Tiles)
		{
			const FBox2D Bounds = FACEWaypointTiles::Bounds(Tile->Key);
			if (!Tile->Texture.IsValid() || !Bounds.Intersect(Visible))
			{
				continue;
			}
			FBatch Batch;
			Batch.Kind = EBatch::Tile;
			Batch.Tile = Tile;
			Batch.Texture = Tile->Texture.Get();
			Geometry.AddPicture(Batch, Corner(FVector2D(Bounds.Min.X, Bounds.Max.Y)), Corner(Bounds.Max), Corner(FVector2D(Bounds.Max.X, Bounds.Min.Y)), Corner(Bounds.Min),
				FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(0.f, 1.f));
			if (Batch.Vertices.IsEmpty())
			{
				continue;
			}
			if (Step != FIntPoint(Tile->Key.Z, Tile->Resolution))
			{
				Step = FIntPoint(Tile->Key.Z, Tile->Resolution);
				++LayerCount;
			}
			Batch.Layer = LayerCount - 1;
			BatchList.Add(MoveTemp(Batch));
		}
	}

	// Plan 47: the terrain layer over the map picture, at the map box it was made for; it slides and turns with the rest.
	if (UTexture2D* TerrainTexture = Args.Terrain ? Args.Terrain->Texture() : nullptr)
	{
		const FBox2D Box = Args.Terrain->Box();
		FBatch Batch;
		Batch.Kind = EBatch::Terrain;
		Batch.Brush = Args.Terrain->Brush();
		Batch.Texture = TerrainTexture;
		Geometry.AddPicture(Batch, Corner(FVector2D(Box.Min.X, Box.Max.Y)), Corner(Box.Max), Corner(FVector2D(Box.Max.X, Box.Min.Y)), Corner(Box.Min),
			FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(0.f, 1.f));
		if (!Batch.Vertices.IsEmpty())
		{
			Batch.Layer = LayerCount++;
			BatchList.Add(MoveTemp(Batch));
		}
	}
}

int32 FPersonalUIMapPainter::Emit(FSlateWindowElementList& Out, int32 LayerId) const
{
	FSlateRenderer* Renderer = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetRenderer() : nullptr;
	// A kept view's cut: the rectangle's one zone, or the disc's mask (Slate cuts to all of its zones together).
	for (const FSlateClippingZone& Clip : ViewClips)
	{
		Out.PushClip(Clip);
	}
	const bool bMove = bWide && (bTurned || !SlideOnScreen.IsNearlyZero(1e-6f));
	for (const FBatch& Batch : BatchList)
	{
		if (Batch.Vertices.IsEmpty())
		{
			continue;
		}
		FSlateResourceHandle Handle;
		if (Batch.Kind == EBatch::Far || Batch.Kind == EBatch::Tile || Batch.Kind == EBatch::Terrain)
		{
			// A picture whose texture is gone, or that the renderer cannot draw, is left out; the ground shows.
			const TSharedPtr<FACEWaypointTiles::FTile> Tile = Batch.Tile.Pin();
			if (!Renderer || !Batch.Texture.IsValid() || (Batch.Kind == EBatch::Tile && !Tile.IsValid()))
			{
				continue;
			}
			Handle = Renderer->GetResourceHandle(Tile.IsValid() ? Tile->Brush : Batch.Brush);
			if (!Handle.IsValid())
			{
				continue;
			}
		}
		if (bMove)
		{
			// The kept vertices, moved (and a disc's turned) with the map.
			Moved = Batch.Vertices;
			if (bTurned)
			{
				for (FSlateVertex& Vertex : Moved)
				{
					Vertex.Position = OnScreenNow(Vertex.Position);
				}
			}
			else
			{
				for (FSlateVertex& Vertex : Moved)
				{
					Vertex.Position += SlideOnScreen;
				}
			}
			FSlateDrawElement::MakeCustomVerts(Out, LayerId + Batch.Layer, Handle, Moved, Batch.Indices, nullptr, 0, 0);
		}
		else
		{
			FSlateDrawElement::MakeCustomVerts(Out, LayerId + Batch.Layer, Handle, Batch.Vertices, Batch.Indices, nullptr, 0, 0);
		}
	}
	for (int32 I = 0; I < ViewClips.Num(); ++I)
	{
		Out.PopClip();
	}
	return LayerId + LayerCount;
}
