#include "Personal/UI/PersonalUICompassWidget.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIRemoteArrow.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapPerf.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPressMove.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Rendering/DrawElements.h"

namespace PersonalUICompassWidgetData
{
	// The mock-up's colors (Compass_Sizes_3440x1440.png, measured in the first drawing Images/Compass.png).
	const FColor LetterGreen(121, 210, 121);
	const FColor LetterEdge(0, 0, 0);
	const FColor ArrowGold(255, 176, 32);
	const FColor ArrowEdge(40, 29, 14);
	const FColor PlateGround(2, 2, 3);
	const FColor PlateInk(249, 249, 243);
	const FColor PlateGreen(121, 210, 121);
	const FColor DistanceInk(190, 186, 172);
	const FColor DestinationGreen(90, 220, 120);
	const FColor PointerLight(226, 203, 136);
	const FColor PointerDark(150, 108, 48);
	const FColor PointerEdge(180, 137, 67);
	/** The view cone: white at this share over the map. */
	constexpr uint8 ConeAlpha = 36;
	constexpr double ConeHalfDeg = 24.0;
	constexpr double ConeReach = 0.93;

	/**
	 * The ring's band across: css px from the outer radius (inward is negative) and the color there (sRGB). Compass bezel (plan 44,
	 * 2026-12-09): a flat gold face, the inner half lighter and the outer half darker with a soft highlight along its middle, the same
	 * all around; a hairline dark line at the inner edge, a thin dark line at the outer edge and a short shadow outside (1 css px).
	 * Made by the mock-up script from the chosen profile (dome_br, edges version 3), its 4x samples averaged. Long check fixes (plan 46,
	 * 2026-12-10, option B): the first stops up to -12.50 give a 1 css px shadow inside the ring onto the map and a softer inner lip.
	 */
	using FStop = SPersonalUICompass::FRingStop;
	const FStop BandStops[] = {
		{-16.75f, FColor(20, 14, 8, 0)}, {-16.25f, FColor(28, 20, 11, 130)}, {-15.75f, FColor(34, 23, 13, 225)}, {-15.25f, FColor(37, 25, 14, 255)},
		{-15.00f, FColor(52, 38, 21, 255)}, {-14.50f, FColor(104, 83, 49, 255)}, {-14.00f, FColor(176, 148, 92, 255)}, {-13.50f, FColor(208, 175, 110, 255)},
		{-13.00f, FColor(204, 170, 105, 255)}, {-12.50f, FColor(198, 165, 102, 255)}, {-12.00f, FColor(195, 162, 100, 255)}, {-11.50f, FColor(192, 160, 99, 255)}, {-11.00f, FColor(190, 157, 97, 255)},
		{-10.50f, FColor(188, 156, 96, 255)}, {-10.00f, FColor(186, 154, 95, 255)}, {-9.50f, FColor(185, 153, 94, 255)}, {-9.00f, FColor(183, 151, 93, 255)},
		{-8.50f, FColor(180, 149, 91, 255)}, {-8.00f, FColor(177, 146, 90, 255)}, {-7.50f, FColor(173, 143, 87, 255)}, {-7.00f, FColor(169, 139, 85, 255)},
		{-6.50f, FColor(163, 135, 82, 255)}, {-6.00f, FColor(158, 130, 79, 255)}, {-5.50f, FColor(152, 125, 76, 255)}, {-5.00f, FColor(147, 121, 73, 255)},
		{-4.50f, FColor(142, 117, 71, 255)}, {-4.00f, FColor(137, 113, 68, 255)}, {-3.50f, FColor(133, 109, 66, 255)}, {-3.00f, FColor(129, 106, 64, 255)},
		{-2.75f, FColor(127, 104, 63, 255)}, {-2.50f, FColor(126, 103, 62, 255)}, {-2.25f, FColor(129, 107, 66, 255)}, {-2.00f, FColor(136, 116, 74, 255)},
		{-1.75f, FColor(143, 124, 81, 255)}, {-1.50f, FColor(142, 122, 79, 255)}, {-1.25f, FColor(168, 140, 86, 255)}, {-1.00f, FColor(150, 119, 67, 255)},
		{-0.75f, FColor(120, 92, 49, 255)}, {-0.50f, FColor(82, 61, 33, 255)}, {-0.25f, FColor(45, 32, 18, 255)}, {0.00f, FColor(36, 24, 14, 248)},
		{0.25f, FColor(32, 22, 13, 197)}, {0.50f, FColor(28, 19, 11, 136)}, {0.75f, FColor(23, 16, 9, 68)}, {1.00f, FColor(20, 14, 8, 9)}};
	constexpr int32 RingSides = 128;

	PersonalUIFonts::FSpec PlateSpec()
	{
		PersonalUIFonts::FSpec S;
		S.bBold = true;
		S.Css = float(PersonalUISizes::TextCss);
		S.LineCss = float(PersonalUISizes::TextLineCss);
		return S;
	}

	PersonalUIFonts::FSpec LetterSpec()
	{
		PersonalUIFonts::FSpec S;
		S.bBold = true;
		S.Css = 13.f;
		S.LineCss = 16.f;
		return S;
	}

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

		void Emit(FSlateWindowElementList& Out, int32 Layer) const
		{
			if (Vertices.Num() > 0)
			{
				FSlateDrawElement::MakeCustomVerts(Out, Layer, FSlateResourceHandle(), Vertices, Indices, nullptr, 0, 0);
			}
		}
	};

	/** What a paint keeps between frames. */
	struct FKept
	{
		/** The ring: made again only when the size, the step or the place on screen changed. */
		FSolid Ring;
		FIntPoint Size = FIntPoint::ZeroValue;
		FSlateRenderTransform ToScreen;
		float Scale = 0.f;
		int32 Step = 0;
		bool bValid = false;
		int32 RingBuilds = 0;
		/** Compass bezel (plan 44): the graduations, made again only when the view's angle, the size, the step or the place changed. */
		FSolid Graduations;
		double GraduationsAngle = 0.0;
		FIntPoint GraduationsSize = FIntPoint::ZeroValue;
		FSlateRenderTransform GraduationsToScreen;
		float GraduationsScale = 0.f;
		int32 GraduationsStep = 0;
		bool bGraduationsValid = false;
		int32 GraduationBuilds = 0;
		/** Made on every frame from a few numbers: the cone, the marks, the two arrows. */
		FSolid Cone;
		FSolid Marks;
		FSolid Arrows;
		/** Automation build 4: the red x over the detected targets. */
		FSolid Crosses;
		/** The plates' brushes, for the step. */
		TSharedPtr<FSlateRoundedBoxBrush> Plate;
		TSharedPtr<FSlateRoundedBoxBrush> DestinationRing;
		TSharedPtr<FSlateRoundedBoxBrush> DestinationDot;
		int32 BrushStep = 0;
	};

	FVector2D Along(double Deg)
	{
		const double Radians = FMath::DegreesToRadians(Deg);
		return FVector2D(FMath::Sin(Radians), -FMath::Cos(Radians));
	}

	FPaintGeometry Box(const FGeometry& G, float Scale, FVector2D At, FVector2D Size)
	{
		return G.ToPaintGeometry(FVector2f(Size) / Scale, FSlateLayoutTransform(FVector2f(At) / Scale));
	}

	void Lines(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float Scale, TConstArrayView<FVector2D> Points, FLinearColor Color, float Thickness)
	{
		TArray<FVector2f, TInlineAllocator<8>> Local;
		for (const FVector2D& P : Points)
		{
			Local.Add(FVector2f(P) / Scale);
		}
		FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), TArray<FVector2f>(Local), ESlateDrawEffect::None, Color, true, Thickness);
	}

	FText Txt(const TCHAR* Text)
	{
		return FText::FromString(Text);
	}
}

FName SPersonalUICompass::ViewName()
{
	static const FName Name(TEXT("Compass"));
	return Name;
}

SPersonalUICompass::SPersonalUICompass()
	: Children(this)
{
}

void SPersonalUICompass::Construct(const FArguments& InArgs)
{
	using namespace PersonalUICompassWidgetData;
	Step = PersonalUIScale::Step();
	SetVisibility(EVisibility::SelfHitTestInvisible);
	Kept = MakeShared<FKept>();
	// The round map follows the character: its picture is kept while it slides and turns.
	Painter.SetKeepWhileSliding(true);
	// The round shape for the mouse: rows as wide as the ring is there, each a blocker (the world takes no click or hover under them).
	// The wheel over them zooms the map and never the camera (standards 3.8).
	for (int32 I = 0; I < HitRows; ++I)
	{
		const TSharedRef<SWidget> Row = PersonalUIHit::Blocker(SNullWidget::NullWidget);
		PersonalUIWheel::MarkUsesWheel(Row);
		Rows.Add(Row);
		Children.Add(Row);
	}
	BlockHit = PersonalUIHit::Blocker(SNullWidget::NullWidget);
	Children.Add(BlockHit.ToSharedRef());
	const TWeakPtr<SPersonalUICompass> Weak = SharedThis(this);
	// Lock Interface: lit while the UI is locked.
	SAssignNew(LockGem, SPersonalUIGem).Symbol(TEXT("lock_interface")).bSmall(true).bToggle(true).ForceLook(InArgs._ForceLook)
		.bOn(TAttribute<bool>::CreateLambda([] { return PersonalUICompass::IsUiLocked(); }))
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUICompass::ToggleUiLock(TEXT("gem")); }));
	Children.Add(LockGem.ToSharedRef());
	// Enter Coordinates: lit while its input is open.
	SAssignNew(EnterGem, SPersonalUIGem).Symbol(TEXT("enter_coordinates")).bSmall(true).bToggle(true).ForceLook(InArgs._ForceLook)
		.bOn(TAttribute<bool>::CreateLambda([Weak] { const TSharedPtr<SPersonalUICompass> C = Weak.Pin(); return C && C->IsInputOpen(); }))
		.OnClicked(FSimpleDelegate::CreateLambda([Weak]
		{
			if (const TSharedPtr<SPersonalUICompass> C = Weak.Pin())
			{
				C->EnterGemClicked();
			}
		}));
	Children.Add(EnterGem.ToSharedRef());
	// Automation build 4: Remote Arrow (lit while it is on) and Find Target (lit while its window is open; a click opens and closes it).
	SAssignNew(RemoteGem, SPersonalUIGem).Symbol(TEXT("remote_arrow")).bSmall(true).bToggle(true).ForceLook(InArgs._ForceLook)
		.bOn(TAttribute<bool>::CreateLambda([] { return PersonalUIRemoteArrow::IsOn(); }))
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIRemoteArrow::SetOn(!PersonalUIRemoteArrow::IsOn(), TEXT("gem")); }));
	Children.Add(RemoteGem.ToSharedRef());
	// Autopack (plan 41): drawn not available while Enable Find Target is off (Remote Arrow's gem is not touched).
	SAssignNew(FindGem, SPersonalUIGem).Symbol(TEXT("find_target")).bSmall(true).bToggle(true).ForceLook(InArgs._ForceLook)
		.IsEnabled_Lambda([] { return PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::FindTarget); })
		.bOn(TAttribute<bool>::CreateLambda([] { return PersonalUIFindTargetWindow::IsOpen(); }))
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIFindTargetWindow::Toggle(TEXT("gem")); }));
	Children.Add(FindGem.ToSharedRef());
	SAssignNew(Input, SPersonalUITextInput).WidthCss(FMath::RoundToInt32(PersonalUICompass::InputWidthCss)).HintText(Txt(TEXT("42.0N, 33.6E")))
		.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak](const FText& Text, ETextCommit::Type Type)
		{
			if (const TSharedPtr<SPersonalUICompass> C = Weak.Pin(); C && Type == ETextCommit::OnEnter)
			{
				C->SubmitInput(Text.ToString());
			}
		}));
	Input->SetVisibility(EVisibility::Collapsed);
	Children.Add(Input.ToSharedRef());
	SAssignNew(Anchor, SPersonalUIPopupAnchor);
	Children.Add(Anchor.ToSharedRef());
}

TSharedPtr<SPersonalUICompass> SPersonalUICompass::FindIn(const TSharedPtr<SWidget>& Content)
{
	static const FName Type(TEXT("SPersonalUICompass"));
	if (!Content)
	{
		return nullptr;
	}
	if (Content->GetType() == Type)
	{
		return StaticCastSharedPtr<SPersonalUICompass>(Content);
	}
	FChildren* Kids = Content->GetChildren();
	for (int32 I = 0; Kids && I < Kids->Num(); ++I)
	{
		if (const TSharedPtr<SPersonalUICompass> Found = FindIn(Kids->GetChildAt(I)))
		{
			return Found;
		}
	}
	return nullptr;
}

int32 SPersonalUICompass::RingBuilds() const
{
	return Kept->RingBuilds;
}

TConstArrayView<SPersonalUICompass::FRingStop> SPersonalUICompass::RingStops()
{
	return PersonalUICompassWidgetData::BandStops;
}

int32 SPersonalUICompass::GraduationBuilds() const
{
	return Kept->GraduationBuilds;
}

int32 SPersonalUICompass::GraduationVertices() const
{
	return Kept->Graduations.Vertices.Num();
}

FVector2D SPersonalUICompass::PixelOf(FVector2D Map) const
{
	return FVector2D(Layout.Map.Min) + PersonalUIMap::ToPixel(View, Map);
}

double SPersonalUICompass::FacingOnScreenDeg() const
{
	return Heading - View.AngleDeg;
}

FVector2D SPersonalUICompass::LetterPx(int32 Which) const
{
	// On the band's middle; north at the top while the map is north up, and turned with the map.
	const double Reach = Layout.RingRadius - double(PersonalUISizes::CssPx(PersonalUICompass::BandCss, Step)) * 0.5;
	return Layout.Center + PersonalUICompassWidgetData::Along(90.0 * double(Which) - View.AngleDeg) * Reach;
}

SPersonalUICompass::EZone SPersonalUICompass::ZoneAt(FVector2D WidgetPx) const
{
	const double Distance = FVector2D::Distance(WidgetPx, Layout.Center);
	if (Distance <= Layout.MapRadius)
	{
		return EZone::Map;
	}
	if (Distance <= Layout.RingRadius + double(PersonalUISizes::CssPx(2.f, Step)))
	{
		return EZone::Band;
	}
	return FBox2D(FVector2D(Layout.Block.Min), FVector2D(Layout.Block.Max)).IsInside(WidgetPx) ? EZone::Block : EZone::None;
}

FVector2D SPersonalUICompass::WidgetPxOf(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	return FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) * double(Geometry.Scale > KINDA_SMALL_NUMBER ? Geometry.Scale : 1.f);
}

// --- The frame's work ---------------------------------------------------------------------------------------------------------------

void SPersonalUICompass::LookAtObjects(double Now)
{
	if (Now < NextList)
	{
		return;
	}
	NextList = Now + PersonalUICompass::ListSeconds;
	++ListBuildCount;
	PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::CompassLists);
	PersonalUICompass::FWorld World;
	TArray<PersonalUICompass::FObject> Listed;
	PersonalUICompass::Collect(World, Listed);
	Marks.SetNum(Listed.Num(), EAllowShrinking::No);
	for (int32 I = 0; I < Listed.Num(); ++I)
	{
		Marks[I].Object = MoveTemp(Listed[I]);
	}
	// Other marks may lie under a resting pointer now.
	bMarksMoved = true;
}

void SPersonalUICompass::PlaceMarks()
{
	// A few numbers for each mark: where its object is now, in the view as it is now.
	const FVector2D Middle = FVector2D(View.Size) * 0.5;
	const double Inside = FMath::Max(0.0, Layout.MapRadius - 4.0 * double(Step) / 100.0);
	const bool bPlayer = Player.IsValid();
	for (FMark& Mark : Marks)
	{
		const FVector2D Before = Mark.Px;
		// A mark of an object that is gone stays until the next look at the list, and is not picked.
		Mark.bGone = !PersonalUICompass::PositionOf(Mark.Object.Guid, Mark.Object.Position);
		Mark.Px = PersonalUIMap::ToPixel(View, ACEWaypoint::Coordinates(Mark.Object.Position));
		// Only while the pointer is over the round map: whether a mark moved, for the mark under the pointer.
		if (bPointerOnMap && !bMarksMoved && (Mark.bGone || !Mark.Px.Equals(Before, 1e-6)))
		{
			bMarksMoved = true;
		}
		Mark.bInside = bPlayer && Mark.Object.Position.IsValid() && FVector2D::DistSquared(Mark.Px, Middle) <= Inside * Inside;
		Mark.Drawn = PersonalUICompass::DrawnColor(Mark.Object.Color, Mark.Object.Position.Location.Z, Player.Location.Z);
	}
}

void SPersonalUICompass::UpdateTexts()
{
	using namespace PersonalUICompassWidgetData;
	const PersonalUIFonts::FSpec Spec = PlateSpec();
	const bool bNewStep = TextStep != Step;
	TextStep = Step;
	// The character's coordinates: made again only when the shown hundredths change.
	const FVector2D At = Player.IsValid() ? ACEWaypoint::Coordinates(Player) : FVector2D(1e6, 1e6);
	const FIntPoint Shown = Player.IsValid() ? FIntPoint(FMath::RoundToInt32(At.X * 100.0), FMath::RoundToInt32(At.Y * 100.0)) : FIntPoint(MAX_int32, MAX_int32);
	if (Shown != PlayerShown || bDungeon != bPlayerDungeonShown || bNewStep)
	{
		PlayerShown = Shown;
		bPlayerDungeonShown = bDungeon;
		Texts[0] = PersonalUICompass::PlayerText(Player);
		TextWidths[0] = PersonalUIFonts::WidthPx(Texts[0], Spec, Step);
	}
	const int32 Serial = PersonalUIMapDestination::Serial();
	if (Serial != DestinationShown || bNewStep)
	{
		DestinationShown = Serial;
		Texts[1] = PersonalUIMapDestination::CoordinatesText();
		TextWidths[1] = PersonalUIFonts::WidthPx(Texts[1], Spec, Step);
		DistanceShown = MIN_int32;
	}
	const TOptional<double> Meters = PersonalUIMapDestination::DistanceMeters(Player);
	const int32 Whole = Meters.IsSet() ? FMath::RoundToInt32(Meters.GetValue()) : -1;
	if (Whole != DistanceShown || bNewStep)
	{
		DistanceShown = Whole;
		Texts[2] = PersonalUIMapDestination::DistanceText(Player);
		TextWidths[2] = PersonalUIFonts::WidthPx(Texts[2], PersonalUIFonts::Small(), Step);
	}
	bArrived = Meters.IsSet() && Meters.GetValue() <= PersonalUICompass::ArriveMeters;
	ArrowState = PersonalUICompass::Arrow(Player, ArrowTurn);
	// The destination's mark: when it lies inside the disc and not in another dungeon.
	bDestinationDrawn = false;
	if (PersonalUICompass::ShowsDestination(Player) && Player.IsValid())
	{
		const FVector2D Px = PersonalUIMap::ToPixel(View, PersonalUIMapDestination::Get().Coordinates);
		const double Inside = FMath::Max(0.0, Layout.MapRadius - 8.0 * double(Step) / 100.0);
		bDestinationDrawn = FVector2D::DistSquared(Px, FVector2D(View.Size) * 0.5) <= Inside * Inside;
		DestinationAt = FVector2D(Layout.Map.Min) + Px;
	}
}

void SPersonalUICompass::Update(FIntPoint WidgetSizePx)
{
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::CompassUpdate);
	Step = PersonalUIScale::Step();
	Layout = PersonalUICompass::LayoutForSize(WidgetSizePx, Step);
	const FACEPosition Now = PersonalUIWorld::Player();
	if (Now.IsValid())
	{
		Player = Now;
	}
	bDungeon = PersonalUIWorld::IsIndoors(Player);
	Heading = PersonalUICompass::HeadingDeg(Player);
	// Centered on the character, always. North up, or the facing up.
	View.Size = Layout.Map.Size();
	View.AngleDeg = PersonalUICompass::IsRotating() ? Heading : 0.0;
	if (Player.IsValid())
	{
		View.Center = ACEWaypoint::Coordinates(Player);
	}
	View.PixelsPerUnit = View.Size.X > 0 ? PersonalUIMap::PixelsPerUnitFor(PersonalUICompass::ZoomMeters(), View.Size.X) : 1.0;
	if (Player.IsValid() && View.Size.X > 0)
	{
		// From Tick every frame, never only from the paint (the source's rule).
		FPersonalUIMapSource& Source = FPersonalUIMapSource::Get();
		if (bDungeon)
		{
			Source.AskDungeon(uint32(Player.CellId));
		}
		else
		{
			Source.Ask(ViewName(), View, EPersonalUIMapShape::Disc);
		}
		// Plan 47: the terrain layer, outdoors only, with the Compass's two options.
		using PersonalUITerrain::EOption;
		Terrain.Ask(View, EPersonalUIMapShape::Disc, !bDungeon && PersonalUITerrain::IsOn(EOption::CompassRed), !bDungeon && PersonalUITerrain::IsOn(EOption::CompassLines),
			PersonalUICompass::ZoomMeters());
	}
	LookAtObjects(TestNow.IsSet() ? TestNow.GetValue() : FPlatformTime::Seconds());
	PlaceMarks();
	PlaceCrosses();
	UpdateTexts();
}

void SPersonalUICompass::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	Update(PersonalUIPaint::SizePx(AllottedGeometry));
	TickInput();
	// The pointer, for a mark's tooltip: read only while it is on the piece (Slate's own hover state; one flag otherwise).
	TOptional<FVector2D> Pointer = TestPointer;
	if (!TestPointer.IsSet() && IsHovered() && FSlateApplication::IsInitialized())
	{
		if (!SeenPointer.IsSet())
		{
			// On the piece with no move seen yet (it came up under a resting pointer): where the cursor is.
			SeenPointerAbsolute = FVector2D(FSlateApplication::Get().GetCursorPos());
			SeenPointer = FVector2D(AllottedGeometry.AbsoluteToLocal(SeenPointerAbsolute)) * double(AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f);
		}
		Pointer = SeenPointer;
	}
	else
	{
		SeenPointer.Reset();
	}
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::CompassUpdate);
	PointerAt(Pointer, InCurrentTime);
}

bool SPersonalUICompass::IsBeingMoved() const
{
	return TestMoving.IsSet() ? TestMoving.GetValue() : PersonalUIWindows::Desk().GetDragging() == PersonalUICompass::WindowId;
}

void SPersonalUICompass::PointerAt(TOptional<FVector2D> WidgetPx, double Now)
{
	// Over the round map, the piece neither moved nor sized, its input closed. Elsewhere nothing is looked for.
	const bool bOnMap = WidgetPx.IsSet() && !bSizing && !bInputOpen && ZoneAt(WidgetPx.GetValue()) == EZone::Map && !IsBeingMoved();
	if (!bOnMap)
	{
		bPointerOnMap = false;
		HoverGuid = 0;
		ClickedGuid = 0;
	}
	else
	{
		const FVector2D At = WidgetPx.GetValue();
		// Looked for when the pointer came onto the map, when it moved, and when a mark moved under it.
		if (!bPointerOnMap || bMarksMoved || !At.Equals(PointerPx, 0.0))
		{
			++HoverLookCount;
			HoverGuid = PickMark(At);
		}
		bPointerOnMap = true;
		PointerPx = At;
		if (HoverGuid != ClickedGuid)
		{
			ClickedGuid = 0;
		}
	}
	bMarksMoved = false;
	TickTips(Now);
}

void SPersonalUICompass::CloseTip()
{
	if (!OpenTip.IsEmpty())
	{
		OpenTip.Reset();
		OpenTipGuid = 0;
		if (Anchor && Anchor->IsOpen() && !Anchor->IsMenuOpen())
		{
			Anchor->Close();
		}
	}
}

void SPersonalUICompass::TickTips(double Now)
{
	using namespace PersonalUICompassWidgetData;
	if (!Anchor || !FSlateApplication::IsInitialized())
	{
		return;
	}
	// A gem's tooltip after half a second over it; gone when the pointer leaves or a button goes down (as the Map page's). A mark's
	// the same way, and at once after a click on the mark; it stays while that mark is the one under the pointer.
	TSharedPtr<SWidget> Over;
	const TCHAR* Text = nullptr;
	if (LockGem->IsHovered())
	{
		Over = LockGem;
		Text = TEXT("Lock Interface");
	}
	else if (EnterGem->IsHovered())
	{
		Over = EnterGem;
		Text = TEXT("Enter Coordinates");
	}
	else if (RemoteGem->IsHovered())
	{
		Over = RemoteGem;
		Text = TEXT("Remote Arrow");
	}
	else if (FindGem->IsHovered())
	{
		Over = FindGem;
		Text = TEXT("Find Target");
	}
	const int32 Mark = Over ? 0 : HoverGuid;
	const bool bDown = FSlateApplication::Get().GetPressedMouseButtons().Num() > 0;
	if (Over != TipOver.Pin() || Mark != TipOverGuid || bDown)
	{
		TipOver = Over;
		TipOverGuid = Mark;
		TipSince = bDown ? TNumericLimits<double>::Max() : Now;
		CloseTip();
		return;
	}
	if (!OpenTip.IsEmpty() && !Anchor->IsOpen())
	{
		// The anchor closed it itself (a press no tick saw): as after a press.
		OpenTip.Reset();
		OpenTipGuid = 0;
		TipSince = TNumericLimits<double>::Max();
	}
	if (!OpenTip.IsEmpty() || (!Over && Mark == 0))
	{
		return;
	}
	const bool bRested = Now - TipSince >= 0.5;
	if (Over && Text && bRested)
	{
		OpenTip = Text;
		Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(Txt(Text)), FSlateApplication::Get().GetCursorPos() + PersonalUITipPlace::OffsetPx(Step), false);
	}
	else if (Mark != 0 && (bRested || Mark == ClickedGuid))
	{
		// The object's name, as the target window shows it for the selected object.
		const FString Name = PersonalUICompass::NameOf(Mark);
		if (Name.IsEmpty())
		{
			// Nothing to show for it: not asked again until the pointer is on another mark.
			TipSince = TNumericLimits<double>::Max();
			ClickedGuid = 0;
			return;
		}
		OpenTip = Name;
		OpenTipGuid = Mark;
		const FVector2D Cursor = TestPointer.IsSet() ? TestPointerAbsolute : SeenPointer.IsSet() ? SeenPointerAbsolute : FVector2D(FSlateApplication::Get().GetCursorPos());
		Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Name)), Cursor + PersonalUITipPlace::OffsetPx(Step), false);
		PersonalUICompass::Log(FString::Printf(TEXT("tooltip '%s' on the mark of %08X"), *Name, uint32(Mark)));
	}
}

// --- The input --------------------------------------------------------------------------------------------------------------------

void SPersonalUICompass::OpenInput()
{
	if (bInputOpen)
	{
		return;
	}
	bInputOpen = true;
	bRefocus = true;
	bInputFocused = false;
	Input->SetText(FText::GetEmpty());
	Input->SetVisibility(EVisibility::Visible);
	PersonalUICompass::Log(TEXT("Enter Coordinates: the input is open"));
}

void SPersonalUICompass::CancelInput()
{
	if (!bInputOpen)
	{
		return;
	}
	bInputOpen = false;
	bRefocus = false;
	bInputFocused = false;
	Input->EndEditing();
	Input->SetVisibility(EVisibility::Collapsed);
	PersonalUICompass::Log(TEXT("Enter Coordinates: the input is closed"));
}

bool SPersonalUICompass::SubmitInput(const FString& Text)
{
	if (!bInputOpen)
	{
		return false;
	}
	if (!PersonalUIMapDestination::SetFromText(Text.TrimStartAndEnd(), TEXT("Enter Coordinates")))
	{
		// Text his Parse does not take: the input stays open, with the keyboard.
		bRefocus = true;
		PersonalUICompass::Log(FString::Printf(TEXT("Enter Coordinates: '%s' is no coordinate pair; the input stays open"), *Text));
		return false;
	}
	CancelInput();
	return true;
}

void SPersonalUICompass::EnterGemClicked()
{
	const bool bWasOpen = bInputOpen || bOpenAtGemPress;
	bOpenAtGemPress = false;
	if (!bWasOpen)
	{
		OpenInput();
		return;
	}
	CancelInput();
	PersonalUIMapDestination::Clear(TEXT("Enter Coordinates"));
	PersonalUICompass::Log(TEXT("Enter Coordinates: clicked with the input open: the destination is cleared"));
}

void SPersonalUICompass::TickInput()
{
	// Plan 57: the gem's press is over (its click came, or it was let go elsewhere): the mark of a press on an open input goes.
	if (bOpenAtGemPress && !(EnterGem && EnterGem->GetLook() == EPersonalUIPressLook::Held))
	{
		bOpenAtGemPress = false;
	}
	if (!bInputOpen)
	{
		return;
	}
	if (bRefocus)
	{
		bRefocus = false;
		Input->BeginEditing();
		return;
	}
	if (Input->IsEditing())
	{
		bInputFocused = true;
	}
	else if (bInputFocused)
	{
		// Escape, or a click elsewhere: the keyboard left the input. Plan 57: a press on Enter Coordinates takes it too; its click
		// then clears the destination.
		bOpenAtGemPress = EnterGem && EnterGem->GetLook() == EPersonalUIPressLook::Held;
		CancelInput();
	}
}

// --- The mouse --------------------------------------------------------------------------------------------------------------------

bool SPersonalUICompass::WheelAt(FVector2D WidgetPx, float Notches)
{
	if (ZoneAt(WidgetPx) != EZone::Map || FMath::IsNearlyZero(Notches))
	{
		return false;
	}
	// Around the character, which is the map's middle.
	PersonalUICompass::SetZoomMeters(PersonalUICompass::ZoomMeters() / FMath::Pow(PersonalUICompass::WheelFactor, double(Notches)), nullptr);
	return true;
}

int32 SPersonalUICompass::PickMark(FVector2D WidgetPx) const
{
	if (ZoneAt(WidgetPx) != EZone::Map)
	{
		return 0;
	}
	// The nearest mark within six pixels, as retail's radar.
	const FVector2D At = WidgetPx - FVector2D(Layout.Map.Min);
	const double Reach = PersonalUICompass::PickCss * double(Step) / 100.0;
	double Best = Reach * Reach + 0.01;
	int32 Guid = 0;
	for (const FMark& Mark : Marks)
	{
		const double Distance = FVector2D::DistSquared(Mark.Px, At);
		if (Mark.bInside && !Mark.bGone && Distance < Best)
		{
			Best = Distance;
			Guid = Mark.Object.Guid;
		}
	}
	return Guid;
}

int32 SPersonalUICompass::ClickAt(FVector2D WidgetPx, bool bRight)
{
	const int32 Guid = PickMark(WidgetPx);
	if (Guid != 0)
	{
		PersonalUICompass::Select(Guid, bRight);
		// Its tooltip shows at once, and stays while the pointer is on the mark.
		ClickedGuid = Guid;
		// The selected look at once, not at the next look at the objects.
		for (FMark& Mark : Marks)
		{
			Mark.Object.bSelected = Mark.Object.Guid == Guid;
		}
	}
	// A click on no mark does nothing: it never sets the destination.
	return Guid;
}

bool SPersonalUICompass::PlateClickAt(FVector2D WidgetPx)
{
	if (!FBox2D(FVector2D(Layout.Plate[0].Min), FVector2D(Layout.Plate[0].Max)).IsInside(WidgetPx))
	{
		return false;
	}
	return PersonalUICompass::CopyCoordinates(Texts[0]);
}

void SPersonalUICompass::SizeTo(double DistancePx)
{
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	// Whole pixels.
	const double RingPx = FMath::RoundToDouble(2.0 * (DistancePx - SizeGrab));
	PersonalUICompass::SetRingLive(RingPx * 100.0 / double(Step));
	// The ring's middle stays where it is: the piece's top left follows its new size. Nothing is saved until the drag ends.
	const PersonalUICompass::FLayout Next = PersonalUICompass::LayoutForRing(PersonalUICompass::RingCss(), Step);
	TFunction<void()> OnSaved = MoveTemp(Desk.OnSavedChanged);
	Desk.OnSavedChanged = nullptr;
	Desk.MoveTo(PersonalUICompass::WindowId, SizeCenterDesk - FIntPoint(FMath::RoundToInt32(Next.Center.X), FMath::RoundToInt32(Next.Center.Y)));
	Desk.OnSavedChanged = MoveTemp(OnSaved);
}

void SPersonalUICompass::FinishSizing()
{
	if (!bSizing)
	{
		return;
	}
	bSizing = false;
	PersonalUICompass::SetRingCss(PersonalUICompass::RingCss(), TEXT("a drag on the ring"));
	PersonalUIWindows::Save();
}

bool SPersonalUICompass::SizeBy(FVector2D FromWidgetPx, FVector2D ToWidgetPx)
{
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (ZoneAt(FromWidgetPx) != EZone::Band || !Desk.CanManipulate(PersonalUICompass::WindowId))
	{
		return false;
	}
	bSizing = true;
	SizeGrab = FVector2D::Distance(FromWidgetPx, Layout.Center) - Layout.RingRadius;
	SizeCenterDesk = Desk.Rect(PersonalUICompass::WindowId).Min + FIntPoint(FMath::RoundToInt32(Layout.Center.X), FMath::RoundToInt32(Layout.Center.Y));
	SizeTo(FVector2D::Distance(ToWidgetPx, Layout.Center));
	FinishSizing();
	return true;
}

FReply SPersonalUICompass::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2D At = WidgetPxOf(MyGeometry, MouseEvent);
	const EZone Zone = ZoneAt(At);
	if (Zone == EZone::None)
	{
		return FReply::Unhandled();
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		// A right click on a mark selects and examines; anywhere else on the piece it does nothing and stays with the piece.
		if (Zone == EZone::Map)
		{
			bRightPressed = true;
			PressAt = At;
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		return FReply::Handled();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Handled();
	}
	if (Zone == EZone::Band && Desk.CanManipulate(PersonalUICompass::WindowId))
	{
		// A drag on the ring's band sizes the piece (under the move rule); it is not a move.
		PersonalUIPressMove::Cancel();
		bSizing = true;
		SizeGrab = FVector2D::Distance(At, Layout.Center) - Layout.RingRadius;
		const float Scale = MyGeometry.Scale > KINDA_SMALL_NUMBER ? MyGeometry.Scale : 1.f;
		SizeCenterAbsolute = FVector2D(MyGeometry.LocalToAbsolute(FVector2f(Layout.Center) / Scale));
		SizeCenterDesk = Desk.Rect(PersonalUICompass::WindowId).Min + FIntPoint(FMath::RoundToInt32(Layout.Center.X), FMath::RoundToInt32(Layout.Center.Y));
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	if (Desk.Options.bQuickShow)
	{
		// Quick-show held: the frame moves the piece from anywhere on it.
		return FReply::Unhandled();
	}
	if (Zone == EZone::Map)
	{
		// A click, unless it becomes a drag (unlocked: PersonalUIPressMove takes the press and moves the piece).
		bPressed = true;
		PressAt = At;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	if (Zone == EZone::Block && FBox2D(FVector2D(Layout.Plate[0].Min), FVector2D(Layout.Plate[0].Max)).IsInside(At))
	{
		// Long check fixes (plan 46): the character's coordinates plate copies its text on release (a drag moves the piece instead).
		bPlatePressed = true;
		PressAt = At;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	// The ring where it cannot be sized now, and the other plate: the press stays with the piece and does not reach the world.
	return FReply::Handled();
}

FReply SPersonalUICompass::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUICompass::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// The pointer's place, for a mark's tooltip (the tick reads it while the piece is hovered).
	SeenPointer = WidgetPxOf(MyGeometry, MouseEvent);
	SeenPointerAbsolute = FVector2D(MouseEvent.GetScreenSpacePosition());
	if (!bSizing || !HasMouseCapture())
	{
		return FReply::Unhandled();
	}
	if (!PersonalUIWindows::Desk().CanManipulate(PersonalUICompass::WindowId))
	{
		// Quick-show was let go, or the UI was locked, during the drag: it ends where it is.
		FinishSizing();
		return FReply::Handled().ReleaseMouseCapture();
	}
	SizeTo(FVector2D::Distance(MouseEvent.GetScreenSpacePosition(), SizeCenterAbsolute));
	return FReply::Handled();
}

FReply SPersonalUICompass::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2D At = WidgetPxOf(MyGeometry, MouseEvent);
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && bRightPressed)
	{
		bRightPressed = false;
		ClickAt(At, true);
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	if (bSizing)
	{
		FinishSizing();
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (bPressed)
	{
		bPressed = false;
		ClickAt(At, false);
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (bPlatePressed)
	{
		bPlatePressed = false;
		PlateClickAt(At);
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Unhandled();
}

void SPersonalUICompass::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bPressed = false;
	bRightPressed = false;
	bPlatePressed = false;
	FinishSizing();
}

FReply SPersonalUICompass::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Over the round map the wheel is the map's; over the ring it does nothing (and does not zoom the camera under the piece).
	WheelAt(WidgetPxOf(MyGeometry, MouseEvent), MouseEvent.GetWheelDelta());
	return FReply::Handled();
}

FCursorReply SPersonalUICompass::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	const FVector2D At = WidgetPxOf(MyGeometry, CursorEvent);
	if (bSizing || (ZoneAt(At) == EZone::Band && PersonalUIWindows::Desk().CanManipulate(PersonalUICompass::WindowId)))
	{
		// The size cursor along the ring's radius there.
		const FVector2D From = At - Layout.Center;
		const double Deg = FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(From.Y, From.X)) + 360.0, 180.0);
		return FCursorReply::Cursor(Deg < 22.5 || Deg >= 157.5 ? EMouseCursor::ResizeLeftRight : Deg < 67.5 ? EMouseCursor::ResizeSouthEast
			: Deg < 112.5 ? EMouseCursor::ResizeUpDown : EMouseCursor::ResizeSouthWest);
	}
	return FCursorReply::Unhandled();
}

// --- Layout and paint -----------------------------------------------------------------------------------------------------------------

void SPersonalUICompass::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	// Every place from the frame being drawn (standards 3.8), not from a kept size.
	const int32 NowStep = PersonalUIScale::Step();
	const PersonalUICompass::FLayout L = PersonalUICompass::LayoutForSize(PersonalUIPaint::SizePx(AllottedGeometry), NowStep);
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const auto Place = [&](const TSharedPtr<SWidget>& Widget, double X, double Y, double W, double H)
	{
		if (Widget && W > 0.0 && H > 0.0 && ArrangedChildren.Accepts(Widget->GetVisibility()))
		{
			ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Widget.ToSharedRef(), FVector2f(float(X), float(Y)) / Scale, FVector2f(float(W), float(H)) / Scale));
		}
	};
	const auto PlaceRect = [&](const TSharedPtr<SWidget>& Widget, const FIntRect& R) { Place(Widget, R.Min.X, R.Min.Y, R.Width(), R.Height()); };
	// The round shape for the mouse: each row as wide as the ring (and 2 css px around it) at the row's widest height.
	const double Reach = L.RingRadius + double(PersonalUISizes::CssPx(2.f, NowStep));
	const double RowHeight = 2.0 * Reach / double(HitRows);
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const double Top = -Reach + RowHeight * I, Bottom = Top + RowHeight;
		const double Nearest = Top > 0.0 ? Top : Bottom < 0.0 ? -Bottom : 0.0;
		const double Half = FMath::Sqrt(FMath::Max(0.0, Reach * Reach - Nearest * Nearest));
		Place(Rows[I], L.Center.X - Half, L.Center.Y + Top, 2.0 * Half, RowHeight);
	}
	PlaceRect(BlockHit, L.Block);
	PlaceRect(LockGem, L.LockGem);
	PlaceRect(RemoteGem, L.RemoteGem);
	PlaceRect(FindGem, L.FindGem);
	PlaceRect(EnterGem, L.EnterGem);
	PlaceRect(Input, L.Input);
	Place(Anchor, 0.0, 0.0, L.Size.X, L.Size.Y);
}

int32 SPersonalUICompass::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUICompassWidgetData;
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::CompassPaint);
	FKept& K = *Kept;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const FSlateRenderTransform& ToScreen = AllottedGeometry.GetAccumulatedRenderTransform();
	const PersonalUICompass::FLayout L = PersonalUICompass::LayoutForSize(Size, Step);
	const double F = double(Step) / 100.0;
	const FVector2D MapOrigin(L.Map.Min);

	// The round map.
	int32 Layer = LayerId;
	if (View.Size.X > 0 && View.Size == L.Map.Size())
	{
		FPersonalUIMapPaintArgs MapArgs;
		MapArgs.View = View;
		MapArgs.Shape = EPersonalUIMapShape::Disc;
		MapArgs.Origin = MapOrigin;
		MapArgs.bDungeon = bDungeon;
		MapArgs.FloorHeight = Player.Location.Z;
		// The Map page's Fill Walkable Areas: the floors shaded as the page's (the painter makes its picture again when it changes).
		MapArgs.bFillFloors = bDungeon && PersonalUIWorld::Show(PersonalUIWorld::EShow::FillWalkableAreas);
		MapArgs.Terrain = &Terrain;
		Layer = Painter.Paint(FPersonalUIMapSource::Get(), MapArgs, AllottedGeometry, OutDrawElements, Layer);
	}

	// The view cone from the middle, along the facing.
	const double Facing = FacingOnScreenDeg();
	K.Cone.Reset(AllottedGeometry);
	{
		constexpr int32 Steps = 8;
		const FColor White(255, 255, 255, ConeAlpha);
		const SlateIndex Middle = K.Cone.Add(L.Center, White);
		for (int32 I = 0; I <= Steps; ++I)
		{
			K.Cone.Add(L.Center + Along(Facing - ConeHalfDeg + 2.0 * ConeHalfDeg * I / Steps) * L.MapRadius * ConeReach, White);
		}
		for (int32 I = 0; I < Steps; ++I)
		{
			K.Cone.Indices.Append({Middle, SlateIndex(Middle + 1 + I), SlateIndex(Middle + 2 + I)});
		}
	}
	K.Cone.Emit(OutDrawElements, Layer);

	// The live objects in retail's shapes: each shape's pixels as rows of one css px.
	K.Marks.Reset(AllottedGeometry);
	const int32 Dot = FMath::Max(1, PersonalUISizes::CssPx(1.f, Step));
	int32 Drawn = 0;
	for (const FMark& Mark : Marks)
	{
		if (!Mark.bInside)
		{
			continue;
		}
		++Drawn;
		// The shape's middle pixel on a whole pixel.
		const FVector2D At = MapOrigin + FVector2D(FMath::FloorToDouble(Mark.Px.X), FMath::FloorToDouble(Mark.Px.Y));
		for (const FIntVector& Run : PersonalUICompass::ShapeRuns(Mark.Object.Shape, Mark.Object.bSelected))
		{
			K.Marks.Quad(At + FVector2D(Run.X * Dot, Run.Z * Dot), At + FVector2D((Run.Y + 1) * Dot, (Run.Z + 1) * Dot), Mark.Drawn);
		}
	}
	PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::CompassMarks, Drawn);
	K.Marks.Emit(OutDrawElements, Layer + 1);

	if (K.BrushStep != Step || !K.Plate)
	{
		K.BrushStep = Step;
		K.Plate = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::FromSRGBColor(PlateGround), float(4.0 * F), PersonalUIPaint::ThinLine(), float(FMath::Max(1, PersonalUISizes::CssPx(1.f, Step))));
		K.DestinationRing = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::Transparent, FLinearColor::FromSRGBColor(DestinationGreen), float(2.0 * F));
		K.DestinationDot = MakeShared<FSlateRoundedBoxBrush>(FLinearColor::FromSRGBColor(DestinationGreen), FLinearColor::FromSRGBColor(DestinationGreen), 0.f);
	}
	// The destination: the Map page's green ring with its dot.
	if (bDestinationDrawn)
	{
		const FVector2D At = DestinationAt;
		FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1, Box(AllottedGeometry, Scale, At - FVector2D(7.0, 7.0) * F, FVector2D(14.0, 14.0) * F), K.DestinationRing.Get(),
			ESlateDrawEffect::None, K.DestinationRing->TintColor.GetSpecifiedColor());
		FSlateDrawElement::MakeBox(OutDrawElements, Layer + 1, Box(AllottedGeometry, Scale, At - FVector2D(2.0, 2.0) * F, FVector2D(4.0, 4.0) * F), K.DestinationDot.Get(),
			ESlateDrawEffect::None, K.DestinationDot->TintColor.GetSpecifiedColor());
	}

	// The two arrows: the character's in the middle along its facing, and the destination's at the plates' right.
	K.Arrows.Reset(AllottedGeometry);
	{
		const FVector2D Forward = Along(Facing), Right(-Forward.Y, Forward.X);
		const FVector2D Tip = L.Center + Forward * 16.3 * F, Notch = L.Center - Forward * 6.2 * F;
		const FVector2D Left = L.Center - Forward * 14.5 * F - Right * 11.4 * F, Other = L.Center - Forward * 14.5 * F + Right * 11.4 * F;
		K.Arrows.Triangle(Tip, Other, Notch, ArrowGold);
		K.Arrows.Triangle(Tip, Notch, Left, ArrowGold);
		const FVector2D Outline[] = {Tip, Other, Notch, Left, Tip};
		Lines(OutDrawElements, Layer + 3, AllottedGeometry, Scale, Outline, FLinearColor::FromSRGBColor(ArrowEdge), FMath::Max(1.f, float(1.5 * F)));
	}
	K.Arrows.Emit(OutDrawElements, Layer + 2);
	if (ArrowState != PersonalUICompass::EArrow::None && DrawsDestinationArrow())
	{
		// The destination's arrow (automation build 4: the same code draws Remote Arrow's).
		PaintDestinationArrow(OutDrawElements, Layer + 2, AllottedGeometry, L.Arrow, ArrowTurn, ArrowState == PersonalUICompass::EArrow::Points, F);
	}
	// Automation build 4: a red x over each detected target (the nearest 16), plain, axis-aligned on the screen, above the marks.
	// UI fixes (2026-12-08): from whole-pixel squares around a middle on a whole pixel, the "/" stroke the mirror of the "\" one, so
	// both are the same at every place (over a mark, alone, at the edge) and step (it was two hard-edged bars, and one could lose an end
	// pixel at a fractional place).
	K.Crosses.Reset(AllottedGeometry);
	{
		const int32 N = PersonalUICompass::CrossSizePx(Step);
		const TArray<FIntVector> Runs = PersonalUICompass::CrossRuns(N, PersonalUICompass::CrossLinePx(Step));
		for (const FCross& C : Crosses)
		{
			const FVector2D At(PersonalUICompass::CrossTopLeft(C.Px, N));
			for (const FIntVector& Run : Runs)
			{
				K.Crosses.Quad(At + FVector2D(Run.X, Run.Z), At + FVector2D(Run.Y + 1, Run.Z + 1), PersonalUICompass::CrossRed);
			}
		}
	}
	K.Crosses.Emit(OutDrawElements, Layer + 2);

	// The ring: kept until the size, the step or the place on screen changes.
	if (!K.bValid || K.Size != Size || K.Step != Step || K.Scale != Scale || !(K.ToScreen == ToScreen))
	{
		K.bValid = true;
		K.Size = Size;
		K.Step = Step;
		K.Scale = Scale;
		K.ToScreen = ToScreen;
		++K.RingBuilds;
		K.Ring.Reset(AllottedGeometry);
		constexpr int32 NumStops = UE_ARRAY_COUNT(BandStops);
		for (int32 Side = 0; Side <= RingSides; ++Side)
		{
			const FVector2D Out = Along(360.0 * Side / RingSides);
			for (const FStop& Stop : BandStops)
			{
				K.Ring.Add(L.Center + Out * (L.RingRadius + double(Stop.Css) * F), Stop.Color);
			}
		}
		for (int32 Side = 0; Side < RingSides; ++Side)
		{
			for (int32 I = 0; I + 1 < NumStops; ++I)
			{
				const SlateIndex A = SlateIndex(Side * NumStops + I), B = SlateIndex(A + 1), C = SlateIndex(A + NumStops), D = SlateIndex(C + 1);
				K.Ring.Indices.Append({A, B, D, A, D, C});
			}
		}
	}
	K.Ring.Emit(OutDrawElements, Layer + 4);

	// Compass bezel (plan 44): the graduations, just above the ring and under the letters and the gems, turned with the letters. Their
	// own vertices, made again only when the view's angle, the size, the step or the place on screen changed (the ring's are not made
	// again by a turn). Each mark is a strip across its width: its long sides fade from opaque to clear over GraduationSoftPx.
	if (!K.bGraduationsValid || K.GraduationsAngle != View.AngleDeg || K.GraduationsSize != Size || K.GraduationsStep != Step || K.GraduationsScale != Scale
		|| !(K.GraduationsToScreen == ToScreen))
	{
		K.bGraduationsValid = true;
		K.GraduationsAngle = View.AngleDeg;
		K.GraduationsSize = Size;
		K.GraduationsStep = Step;
		K.GraduationsScale = Scale;
		K.GraduationsToScreen = ToScreen;
		++K.GraduationBuilds;
		K.Graduations.Reset(AllottedGeometry);
		const FColor Solid = PersonalUICompass::GraduationDark;
		const FColor Clear(Solid.R, Solid.G, Solid.B, 0);
		const double Soft = PersonalUICompass::GraduationSoftPx * 0.5;
		const double Outer = L.RingRadius - double(PersonalUICompass::GraduationInsetCss) * F;
		for (const PersonalUICompass::FGraduation& G : PersonalUICompass::Graduations())
		{
			const FVector2D Out = Along(G.Deg - View.AngleDeg), Across(-Out.Y, Out.X);
			const double Half = double(G.WidthCss) * F * 0.5;
			const double Offsets[4] = {-(Half + Soft), -FMath::Max(0.0, Half - Soft), FMath::Max(0.0, Half - Soft), Half + Soft};
			const FColor Colors[4] = {Clear, Solid, Solid, Clear};
			const SlateIndex First = SlateIndex(K.Graduations.Vertices.Num());
			for (const double Radius : {Outer, Outer - double(G.LengthCss) * F})
			{
				for (int32 I = 0; I < 4; ++I)
				{
					K.Graduations.Add(L.Center + Out * Radius + Across * Offsets[I], Colors[I]);
				}
			}
			for (int32 I = 0; I < 3; ++I)
			{
				const SlateIndex A = SlateIndex(First + I), B = SlateIndex(A + 1), C = SlateIndex(A + 4), D = SlateIndex(C + 1);
				K.Graduations.Indices.Append({A, B, D, A, D, C});
			}
		}
	}
	K.Graduations.Emit(OutDrawElements, Layer + 5);

	// The letters on the ring, green with a dark edge (above the graduations).
	{
		const PersonalUIFonts::FSpec Spec = LetterSpec();
		FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
		Font.OutlineSettings.OutlineSize = 1;
		Font.OutlineSettings.OutlineColor = FLinearColor::FromSRGBColor(LetterEdge);
		const int32 LineH = PersonalUIFonts::LineHeightPx(Spec, Step);
		const int32 Top = PersonalUIFonts::LineTopPx(LineH, Spec, Step);
		static const TCHAR* const Letters[4] = {TEXT("N"), TEXT("E"), TEXT("S"), TEXT("W")};
		static int32 Widths[4] = {0, 0, 0, 0};
		static int32 WidthsStep = 0;
		if (WidthsStep != Step)
		{
			WidthsStep = Step;
			for (int32 I = 0; I < 4; ++I)
			{
				Widths[I] = PersonalUIFonts::WidthPx(Letters[I], Spec, Step);
			}
		}
		for (int32 I = 0; I < 4; ++I)
		{
			const FVector2D At = LetterPx(I) - FVector2D(Widths[I] * 0.5, LineH * 0.5 - Top);
			FSlateDrawElement::MakeText(OutDrawElements, Layer + 6, Box(AllottedGeometry, Scale, FVector2D(FMath::RoundToDouble(At.X), FMath::RoundToDouble(At.Y)), FVector2D(Scale, Scale)),
				FString(Letters[I]), Font, ESlateDrawEffect::None, FLinearColor::FromSRGBColor(LetterGreen));
		}
	}

	// The plates: a dark ground in the thin line; the character's coordinates, the destination's in green; the distance under them.
	{
		const PersonalUIFonts::FSpec Spec = PlateSpec();
		const FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
		for (int32 I = 0; I < 2; ++I)
		{
			if (I == 1 && bInputOpen)
			{
				// The input is in the lower plate's place.
				continue;
			}
			const FIntRect& R = L.Plate[I];
			FSlateDrawElement::MakeBox(OutDrawElements, Layer + 5, Box(AllottedGeometry, Scale, FVector2D(R.Min), FVector2D(R.Size())), K.Plate.Get(), ESlateDrawEffect::None,
				K.Plate->TintColor.GetSpecifiedColor());
			if (!Texts[I].IsEmpty())
			{
				const FVector2D At(R.Min.X + (R.Width() - TextWidths[I]) / 2, R.Min.Y + PersonalUIFonts::LineTopPx(R.Height(), Spec, Step));
				const FColor Ink = I == 1 || bArrived ? PlateGreen : PlateInk;
				FSlateDrawElement::MakeText(OutDrawElements, Layer + 6, Box(AllottedGeometry, Scale, At, FVector2D(Scale, Scale)), Texts[I], Font, ESlateDrawEffect::None,
					FLinearColor::FromSRGBColor(Ink));
			}
		}
		if (!Texts[2].IsEmpty() && !bInputOpen && DrawsDestinationArrow())
		{
			const PersonalUIFonts::FSpec Small = PersonalUIFonts::Small();
			const FIntRect& R = L.Distance;
			const FVector2D At(R.Min.X + (R.Width() - TextWidths[2]) / 2, R.Min.Y + PersonalUIFonts::LineTopPx(R.Height(), Small, Step));
			FSlateDrawElement::MakeText(OutDrawElements, Layer + 6, Box(AllottedGeometry, Scale, At, FVector2D(Scale, Scale)), Texts[2], PersonalUIFonts::Font(Small), ESlateDrawEffect::None,
				FLinearColor::FromSRGBColor(DistanceInk));
		}
	}
	// The gems, the input and a tooltip, above everything drawn here.
	return SPanel::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Layer + 7, InWidgetStyle, bParentEnabled);
}

// --- Automation build 4 -------------------------------------------------------------------------------------------------------------

bool SPersonalUICompass::DrawsDestinationArrow() const
{
	// Remote Arrow on: the Compass draws no destination arrow and no distance; nothing else moves.
	return !PersonalUIRemoteArrow::IsOn();
}

void SPersonalUICompass::PaintDestinationArrow(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Geometry, FVector2D Middle, double TurnDeg, bool bAvailable, double Factor)
{
	using namespace PersonalUICompassWidgetData;
	// The gold pointer, its left half light and its right half dark; not available: grey and faint, pointing up.
	FSolid Solid;
	Solid.Reset(Geometry);
	const float Scale = Solid.Scale;
	const FVector2D Forward = Along(bAvailable ? TurnDeg : 0.0), Right(-Forward.Y, Forward.X);
	const FVector2D Tip = Middle + Forward * 21.0 * Factor, Notch = Middle - Forward * 6.0 * Factor;
	const FVector2D Left = Middle - Forward * 17.0 * Factor - Right * 15.0 * Factor, Other = Middle - Forward * 17.0 * Factor + Right * 15.0 * Factor;
	const auto Shade = [bAvailable](FColor Color)
	{
		if (bAvailable)
		{
			return Color;
		}
		const uint8 Grey = uint8((int32(Color.R) + Color.G + Color.B) / 3);
		return FColor(Grey, Grey, Grey, 128);
	};
	Solid.Triangle(Tip, Notch, Left, Shade(PointerLight));
	Solid.Triangle(Tip, Other, Notch, Shade(PointerDark));
	Solid.Emit(Out, Layer);
	const FVector2D Outline[] = {Tip, Other, Notch, Left, Tip};
	Lines(Out, Layer + 1, Geometry, Scale, Outline, FLinearColor::FromSRGBColor(Shade(PointerEdge)), FMath::Max(1.f, float(Factor)));
}

void SPersonalUICompass::PlaceCrosses()
{
	// A few numbers for each of the nearest 16 detected targets, every frame: where its x is drawn.
	Crosses.Reset();
	const TArray<PersonalUIFindTarget::FTarget>& Targets = PersonalUIFindTarget::LastLook().Targets;
	if (Targets.IsEmpty() || !Player.IsValid() || View.Size.X <= 0)
	{
		return;
	}
	const double F = double(Step) / 100.0;
	const FVector2D Middle = FVector2D(View.Size) * 0.5;
	const double Edge = FMath::Max(0.0, Layout.MapRadius - (PersonalUICompass::CrossEdgeCss + PersonalUICompass::CrossCss * 0.5) * F);
	const double Dot = double(FMath::Max(1, PersonalUISizes::CssPx(1.f, Step)));
	for (int32 I = 0; I < Targets.Num() && Crosses.Num() < PersonalUIFindTarget::MarkCap; ++I)
	{
		FCross C;
		C.Guid = Targets[I].Guid;
		FACEPosition At;
		if (!PersonalUIFindTarget::PositionOf(C.Guid, At) || !At.IsValid())
		{
			continue;
		}
		const FMark* Mark = Marks.FindByPredicate([&C](const FMark& M) { return M.Object.Guid == C.Guid && M.bInside && !M.bGone; });
		if (Mark)
		{
			// Centered on its mark as drawn (the shape's middle pixel at whole pixels).
			C.Kind = ECross::OverMark;
			C.Px = FVector2D(Layout.Map.Min) + FVector2D(FMath::FloorToDouble(Mark->Px.X), FMath::FloorToDouble(Mark->Px.Y)) + FVector2D(Dot, Dot) * 0.5;
		}
		else
		{
			FVector2D Local = PersonalUIMap::ToPixel(View, ACEWaypoint::Coordinates(At));
			const FVector2D From = Local - Middle;
			C.Kind = ECross::Alone;
			if (From.Size() > Edge)
			{
				C.Kind = ECross::AtEdge;
				Local = Middle + From.GetSafeNormal() * Edge;
			}
			C.Px = FVector2D(Layout.Map.Min) + Local;
		}
		Crosses.Add(C);
	}
}
