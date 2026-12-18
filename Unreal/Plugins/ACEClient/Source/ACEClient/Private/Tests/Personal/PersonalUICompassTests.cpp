#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUICompassWidget.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIRemoteArrow.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIMapSource.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "UI/ACERadarColors.h"
#include "UI/ACERadarVisuals.h"
#include "UI/ACERetailObjectNames.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Tests/Personal/PersonalUITerrainTestData.h"
#include "Widgets/Layout/SBorder.h"

/**
 * New interface, map build 3 (2026-12-04): the Compass. Its rules alone; the piece on the desk without a renderer (its frame work
 * called directly, the mouse through the desk's hit test); with the UIInteractions setup, retail's radar replaced and the session's
 * objects listed by his rule; and the pictures.
 */
namespace PersonalUICompassTests
{
	using namespace PersonalUIChatTests;
	namespace Compass = PersonalUICompass;
	namespace Dest = PersonalUIMapDestination;

	/** A position in Holtburg at 42.1N 33.6E (landblock A9B4), as the map tests', facing a compass heading. */
	FACEPosition Holtburg(double HeadingDeg = 0.0, FVector Meters = FVector::ZeroVector)
	{
		FACEPosition P;
		P.CellId = int32(0xA9B40000u);
		P.Location = FVector(84.0, 12.0, 0.0) + Meters;
		const double Half = FMath::DegreesToRadians(HeadingDeg) * 0.5;
		P.RotationW = float(FMath::Cos(Half));
		P.RotationXYZ = FVector(0.0, 0.0, -FMath::Sin(Half));
		return P;
	}

	FACEPosition Dungeon()
	{
		FACEPosition P;
		P.CellId = int32(0x01430171u);
		P.Location = FVector(30.0, -40.0, 0.0);
		return P;
	}

	/** A creature the radar shows, this many meters east and north of Holtburg's place and this high. */
	FACEWorldObject Creature(int32 Guid, double East, double North, double Up = 0.0)
	{
		FACEWorldObject O;
		O.Guid = Guid;
		O.Name = FString::Printf(TEXT("Creature %d"), Guid);
		O.ItemType = ACEItemType::Creature;
		O.ObjectDescriptionFlags = ACEObjectDescFlag::Attackable;
		O.RadarBehavior = ACERadarBehavior::ShowMovement;
		O.bHasPosition = true;
		O.Position = Holtburg(0.0, FVector(East, North, Up));
		return O;
	}

	constexpr int32 Self = 0x50000001;

	/** A test's surroundings: its own settings, windows and per-character files, the character in Holtburg, no destination. */
	struct FFixture
	{
		FString HudPath;
		FString PreviousIni;
		FConfigFile File;
		TArray<FString> Selected;
		bool bRegistered = false;

		explicit FFixture(const TCHAR* Name)
		{
			PersonalUIWindows::CloseAll();
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUICompass");
			PreviousIni = GGameUserSettingsIni;
			GGameUserSettingsIni = Dir / (FString(Name) + TEXT(".ini"));
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			PersonalUIWindows::SetSavePathForTests(Dir / (FString(Name) + TEXT(".windows.json")));
			HudPath = Dir / (FString(Name) + TEXT(".hud.json"));
			IFileManager::Get().Delete(*HudPath, false, true, true);
			PersonalUIHud::SetSavePathForTests(HudPath);
			PersonalUIHud::ReloadForTests();
			PersonalUIHud::SetCharacterForTests(TEXT("test/compass"));
			Dest::ResetForTests();
			PersonalUIWorld::ResetForTests();
			Compass::ResetForTests();
			PersonalUIWorld::SetPlayerForTests(Holtburg());
			Compass::SetUiLockForTests(true);
			Compass::SetSelectForTests([this](int32 Guid, bool bExamine) { Selected.Add(FString::Printf(TEXT("%s %d"), bExamine ? TEXT("examine") : TEXT("select"), Guid)); });
			SetObjects({});
			if (!Compass::IsRegistered())
			{
				Compass::Register();
				bRegistered = true;
			}
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
			PersonalUIWindows::Desk().SetScreen(FIntPoint(1600, 1200), 100);
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
		}

		~FFixture()
		{
			PersonalUIWindows::CloseAll();
			if (bRegistered)
			{
				Compass::Unregister();
			}
			FPersonalNewInterface::SetActive(false);
			Compass::ResetForTests();
			Dest::ResetForTests();
			PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
			PersonalUIWorld::ResetForTests();
			PersonalUIHud::SetCharacterForTests(FString());
			PersonalUIHud::SetSavePathForTests(FString());
			PersonalUIHud::ReloadForTests();
			IFileManager::Get().Delete(*HudPath, false, true, true);
			PersonalUIWindows::SetSavePathForTests(FString());
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
			GGameUserSettingsIni = PreviousIni;
			Compass::ResetForTests();
			FPersonalUIMapSource::Get().Shutdown();
		}

		void SetObjects(TArray<FACEWorldObject> Objects, int32 SelectedGuid = 0)
		{
			Compass::FTestWorld World;
			World.World.Self = Self;
			World.World.Selected = SelectedGuid;
			FACEWorldObject Me;
			Me.Guid = Self;
			Me.bIsPlayer = true;
			Me.bHasPosition = true;
			Me.Position = Holtburg();
			World.Objects.Add(Me);
			World.Objects.Append(MoveTemp(Objects));
			Compass::SetWorldForTests(World);
		}

		/** The piece on the desk, shown by its state. */
		TSharedPtr<SPersonalUICompass> Piece()
		{
			Compass::Sync();
			const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(Compass::WindowId);
			return Window ? SPersonalUICompass::FindIn(Window->GetContent()) : nullptr;
		}
	};

	/** The piece's frame, as its Tick, at the size its window gives it. */
	void Frame(const TSharedPtr<SPersonalUICompass>& Piece, double Now)
	{
		Piece->SetNowForTests(Now);
		Piece->Update(PersonalUIWindows::Desk().Rect(Compass::WindowId).Size());
	}

	FIntPoint Middle2(const FIntRect& R)
	{
		return R.Min + R.Size() / 2;
	}

	/** One frame of the scene: Slate's layout pass, the ticks and the paint into an element list, without the renderer. */
	void OnePass(FChatScene& Scene)
	{
		++GFrameCounter;
		Scene.Window->SlatePrepass(1.f);
		const FGeometry Geometry = FGeometry::MakeRoot(FVector2D(Scene.Size), FSlateLayoutTransform());
		Scene.Grid.SetHittestArea(FVector2D::ZeroVector, FVector2D(Scene.Size));
		Scene.Grid.Clear();
		FSlateWindowElementList Elements(Scene.Window);
		const FPaintArgs Args(nullptr, Scene.Grid, FVector2D::ZeroVector, FApp::GetCurrentTime(), 0.f);
		Scene.Window->Paint(Args, Geometry, Geometry.GetLayoutBoundingRect(), Elements, 0, FWidgetStyle(), true);
	}

	FVector2D OnRing(const SPersonalUICompass& Piece, double Deg, double FromRing)
	{
		const double Radians = FMath::DegreesToRadians(Deg);
		return Piece.GetLayout().Center + FVector2D(FMath::Sin(Radians), -FMath::Cos(Radians)) * (Piece.GetLayout().RingRadius + FromRing);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassRulesTest, "ACE.Personal.UI.Compass.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	FFixture F(TEXT("Rules"));

	// --- Sizes ------------------------------------------------------------------------------------------------------------------------
	TestTrue(TEXT("the ring is kept between 248 and 500"), Compass::ClampRing(100.0) == 248.0 && Compass::ClampRing(900.0) == 500.0 && Compass::ClampRing(340.0) == 340.0);
	TestTrue(TEXT("the zoom is kept between 100 m and 1,000 m"), Compass::ClampMeters(10.0) == 100.0 && Compass::ClampMeters(5000.0) == 1000.0 && Compass::ClampMeters(300.0) == 300.0);
	for (const double Ring : {248.0, 340.0, 500.0})
	{
		const Compass::FLayout L = Compass::LayoutForRing(Ring, 100);
		AddInfo(FString::Printf(TEXT("Compass at 100%%, the ring %.0f across: the whole piece %d by %d, the round map %d across"), Ring, L.Size.X, L.Size.Y, L.Map.Width()));
		TestTrue(FString::Printf(TEXT("ring %.0f: the whole piece is the ring and 12 around it, and 112 under it"), Ring), L.Size == FIntPoint(int32(Ring) + 24, int32(Ring) + 112 + 0));
		TestTrue(TEXT("the round map ends under the band's inner edge"), L.Map.Width() == int32(Ring) - 30 && FMath::IsNearlyEqual(L.MapRadius, Ring * 0.5 - 15.0));
		// Only the map changes with the size: the plates, the gems and the arrow keep theirs and stay centered under the ring.
		TestTrue(TEXT("the plates are 132 by 28, centered under the ring"), L.Plate[0].Size() == FIntPoint(132, 28) && L.Plate[1].Size() == FIntPoint(132, 28)
			&& FMath::Abs((L.Plate[0].Min.X + L.Plate[0].Max.X) * 0.5 - L.Center.X) <= 0.5 && L.Plate[0].Min.Y == 12 + int32(Ring) + 15 && L.Plate[1].Min.Y == L.Plate[0].Max.Y + 3);
		TestTrue(TEXT("the gems are the small gem"), L.LockGem.Size() == FIntPoint(28, 28) && L.EnterGem.Size() == FIntPoint(28, 28));
		// Compass bezel: Remote Arrow at the upper left (NW), Lock Interface one pitch toward W, both on the band.
		TestTrue(TEXT("Remote Arrow sits on the band at the upper left"), FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(L.RemoteGem.Min + L.RemoteGem.Max) * 0.5, L.Center), Ring * 0.5 - 7.5, 1.0)
			&& L.RemoteGem.Min.X < L.Center.X - Ring * 0.25 && L.RemoteGem.Min.Y < L.Center.Y - Ring * 0.25);
		TestTrue(TEXT("Lock Interface sits on the band, left of Remote Arrow and lower"), FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(L.LockGem.Min + L.LockGem.Max) * 0.5, L.Center), Ring * 0.5 - 7.5, 1.0)
			&& L.LockGem.Min.X < L.RemoteGem.Min.X && L.LockGem.Min.Y > L.RemoteGem.Min.Y);
		TestTrue(TEXT("a size gives its layout back"), Compass::LayoutForSize(L.Size, 100).RingPx == L.RingPx);
		// Map fixes: the destination arrow's middle is level with the top plate's middle; its place sideways stays.
		TestTrue(TEXT("the arrow's middle is level with the top plate's middle, 29 right of the plates"), L.Arrow.Y == (L.Plate[0].Min.Y + L.Plate[0].Max.Y) * 0.5 && L.Arrow.X == L.Plate[0].Max.X + 8 + 21);
	}
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		const Compass::FLayout L = Compass::LayoutForRing(340.0, Step);
		TestTrue(FString::Printf(TEXT("%d%%: whole pixels by the step"), Step), L.RingPx == PersonalUISizes::CssPx(340.f, Step) && L.Plate[0].Height() == PersonalUISizes::CssPx(28.f, Step));
		TestTrue(FString::Printf(TEXT("%d%%: the arrow's middle is level with the top plate's middle"), Step), L.Arrow.Y == (L.Plate[0].Min.Y + L.Plate[0].Max.Y) * 0.5
			&& L.Arrow.X == L.Plate[0].Max.X + PersonalUISizes::CssPx(8.f, Step) + PersonalUISizes::CssPx(21.f, Step));
	}

	// --- The character ------------------------------------------------------------------------------------------------------------------
	for (const double Heading : {0.0, 90.0, 180.0, 270.0, 33.0})
	{
		TestTrue(FString::Printf(TEXT("the heading %.0f"), Heading), FMath::IsNearlyEqual(Compass::HeadingDeg(Holtburg(Heading)), Heading, 1e-3));
	}
	TestEqual(TEXT("the top plate: two decimals"), Compass::PlayerText(Holtburg()), ACEWaypoint::Format(ACEWaypoint::Coordinates(Holtburg())));
	TestTrue(TEXT("two decimals on both"), Compass::PlayerText(Holtburg()).Contains(TEXT("42.10N")) && Compass::PlayerText(Holtburg()).Contains(TEXT("33.60E")));
	TestEqual(TEXT("indoors: Dungeon"), Compass::PlayerText(Dungeon()), FString(TEXT("Dungeon")));
	TestTrue(TEXT("outside the world: nothing"), Compass::PlayerText(FACEPosition()).IsEmpty());

	// --- The arrow: four bearings, none, another dungeon ----------------------------------------------------------------------------------
	double Deg = 99.0;
	TestTrue(TEXT("no destination: no arrow"), Compass::Arrow(Holtburg(), Deg) == Compass::EArrow::None && Deg == 0.0);
	const FVector2D Here = ACEWaypoint::Coordinates(Holtburg());
	const TTuple<FVector2D, double, double> Bearings[] = {
		// The destination from the character, the character's heading, the arrow's turn.
		MakeTuple(FVector2D(0.0, 1.0), 0.0, 0.0), MakeTuple(FVector2D(1.0, 0.0), 0.0, 90.0), MakeTuple(FVector2D(0.0, -1.0), 0.0, 180.0), MakeTuple(FVector2D(-1.0, 0.0), 0.0, -90.0),
		MakeTuple(FVector2D(1.0, 0.0), 90.0, 0.0), MakeTuple(FVector2D(0.0, 1.0), 90.0, -90.0)};
	for (const auto& Each : Bearings)
	{
		Dest::Set(Here + Each.Get<0>(), FString(), 0, TEXT("test"));
		const Compass::EArrow Arrow = Compass::Arrow(Holtburg(Each.Get<1>()), Deg);
		const double Off = FMath::Abs(FMath::FindDeltaAngleDegrees(Deg, Each.Get<2>()));
		TestTrue(FString::Printf(TEXT("the destination %.0f east %.0f north, facing %.0f: the arrow turns %.0f (%.2f)"), Each.Get<0>().X, Each.Get<0>().Y, Each.Get<1>(), Each.Get<2>(), Deg),
			Arrow == Compass::EArrow::Points && Off < 0.01);
	}
	TestTrue(TEXT("240 m away is not arrival"), !Compass::HasArrived(Holtburg()) && Compass::ShowsDestination(Holtburg()));
	Dest::Set(Here + FVector2D(2.0, 0.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
	TestTrue(TEXT("2 m away is arrival, and the arrow stays"), Compass::HasArrived(Holtburg()) && Compass::Arrow(Holtburg(), Deg) == Compass::EArrow::Points);
	Dest::Set(Here + FVector2D(4.0, 0.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
	TestFalse(TEXT("4 m away is not"), Compass::HasArrived(Holtburg()));
	Dest::Set(Here, FString(), 0x01430000u, TEXT("test"));
	TestTrue(TEXT("a destination in another dungeon: the arrow not available, no mark, no arrival"), Compass::Arrow(Holtburg(), Deg) == Compass::EArrow::NotAvailable
		&& !Compass::ShowsDestination(Holtburg()) && !Compass::HasArrived(Holtburg()));
	TestTrue(TEXT("in that dungeon it points and is marked"), Compass::Arrow(Dungeon(), Deg) == Compass::EArrow::Points && Compass::ShowsDestination(Dungeon()));
	// Map fixes: a destination that cannot be pointed to from where the character is.
	TestTrue(TEXT("in that dungeon it has a distance"), Dest::CanPointFrom(Dungeon()) && Dest::DistanceMeters(Dungeon()).IsSet());
	Dest::Set(Here, FString(), 0x01440000u, TEXT("test"));
	TestTrue(TEXT("indoors, a destination in another dungeon: the arrow not available, no mark, no distance"), Compass::Arrow(Dungeon(), Deg) == Compass::EArrow::NotAvailable && Deg == 0.0
		&& !Compass::ShowsDestination(Dungeon()) && !Dest::CanPointFrom(Dungeon()) && !Dest::DistanceMeters(Dungeon()).IsSet());
	Dest::Set(Here, FString(), 0, TEXT("test"));
	TestTrue(TEXT("indoors, a destination outdoors: the arrow not available, no mark, no distance"), Compass::Arrow(Dungeon(), Deg) == Compass::EArrow::NotAvailable && Deg == 0.0
		&& !Compass::ShowsDestination(Dungeon()) && !Dest::CanPointFrom(Dungeon()) && !Dest::DistanceMeters(Dungeon()).IsSet() && Dest::DistanceText(Dungeon()).IsEmpty());
	TestTrue(TEXT("outdoors, the same destination: it points, is marked and has a distance"), Compass::Arrow(Holtburg(), Deg) == Compass::EArrow::Points && Compass::ShowsDestination(Holtburg())
		&& Dest::CanPointFrom(Holtburg()) && Dest::DistanceMeters(Holtburg()).IsSet());
	TestTrue(TEXT("its mark belongs on the outdoor map, not on a dungeon's outline"), Dest::IsOnMap(false, 0) && !Dest::IsOnMap(true, 0x01430000u));
	Dest::Clear(TEXT("test"));
	TestFalse(TEXT("no destination: nothing to point to"), Dest::CanPointFrom(Holtburg()) || Dest::IsOnMap(false, 0));

	// --- Retail's shapes and colors -------------------------------------------------------------------------------------------------------
	for (int32 Shape = 1; Shape <= 8; ++Shape)
	{
		for (const bool bSelected : {false, true})
		{
			// The runs cover exactly his mask.
			bool Mask[7][7] = {};
			for (const FIntVector& Run : Compass::ShapeRuns(Shape, bSelected))
			{
				for (int32 X = Run.X; X <= Run.Y; ++X)
				{
					Mask[Run.Z + 3][X + 3] = true;
				}
			}
			bool bSame = true;
			for (int32 Y = -3; Y <= 3; ++Y)
			{
				for (int32 X = -3; X <= 3; ++X)
				{
					bSame &= Mask[Y + 3][X + 3] == ACERadarVisuals::Pixel(Shape, bSelected, X, Y);
				}
			}
			TestTrue(FString::Printf(TEXT("shape %d%s is his pixel mask"), Shape, bSelected ? TEXT(" selected") : TEXT("")), bSame);
		}
	}
	const FColor Red(255, 64, 99);
	TestTrue(TEXT("4.9 m above: the color as it is"), Compass::DrawnColor(Red, 4.9, 0.0) == Red);
	TestTrue(TEXT("5 m above or below: 65% of each value"), Compass::DrawnColor(Red, 5.0, 0.0) == FColor(165, 41, 64) && Compass::DrawnColor(Red, -7.0, 0.0) == FColor(165, 41, 64));
	{
		FACEWorldObject Me;
		Me.Guid = Self;
		Me.bIsPlayer = true;
		Me.MonarchGuid = 77;
		Compass::FWorld World;
		World.Self = Self;
		FACEWorldObject Other = Creature(10, 5.0, 5.0);
		TestEqual(TEXT("a creature: the plain shape"), Compass::ShapeOf(Other, &Me, World.Fellowship), 4);
		TestTrue(TEXT("an attackable creature: retail's creature color"), Compass::Listed(Other, &Me, World).Color == ACERadarColors::Tint(ACERadarColor::Creature).ToFColorSRGB());
		Other.MonarchGuid = 77;
		TestEqual(TEXT("the same monarch"), Compass::ShapeOf(Other, &Me, World.Fellowship), 2);
		World.Fellowship.bValid = true;
		World.Fellowship.LeaderGuid = 11;
		FACEFellowshipMember A, B;
		A.Guid = 10;
		B.Guid = 11;
		World.Fellowship.Members = {A, B};
		TestEqual(TEXT("a fellow"), Compass::ShapeOf(Other, &Me, World.Fellowship), 6);
		Other.Guid = 11;
		TestEqual(TEXT("the fellowship's leader"), Compass::ShapeOf(Other, &Me, World.Fellowship), 5);
		World.Selected = 11;
		TestTrue(TEXT("the selected object is listed as selected"), Compass::Listed(Other, &Me, World).bSelected);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassPieceTest, "ACE.Personal.UI.Compass.Piece",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassPieceTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	FFixture F(TEXT("Piece"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FString Id = Compass::WindowId;
	double Clock = 1000.0;

	// --- Shown and hidden: the Map page's gem state and the key action ------------------------------------------------------------------
	TestTrue(TEXT("a character with no state: the Compass shows"), Compass::IsShown());
	TSharedPtr<SPersonalUICompass> Piece = F.Piece();
	if (!TestTrue(TEXT("the piece is on the desk"), Piece.IsValid() && D.IsOpen(Id)))
	{
		return false;
	}
	{
		const FPersonalUIWindowSpec* Spec = D.FindSpec(Id);
		TestTrue(TEXT("an on-screen piece: behind the windows, never closed by Escape, no frame or title"), Spec && Spec->bHud && Spec->bOwnLook && !Spec->bClose && Spec->Title.IsEmpty());
		TestTrue(TEXT("its size at 340: 364 by 452"), D.Rect(Id).Size() == FIntPoint(364, 452));
	}
	PersonalUIWorld::SetCompassShown(false, TEXT("gem"));
	Compass::Sync();
	TestFalse(TEXT("the gem off: hidden"), D.IsOpen(Id));
	PersonalUIWorld::SetCompassShown(true, TEXT("gem"));
	Compass::Sync();
	TestTrue(TEXT("the gem on: shown"), D.IsOpen(Id));
	FPersonalNewInterface::OpenSection(TEXT("Compass"));
	TestTrue(TEXT("the key action personal.Compass hides it, by the same state"), !D.IsOpen(Id) && !PersonalUIWorld::IsCompassShown());
	FPersonalNewInterface::OpenSection(TEXT("Compass"));
	TestTrue(TEXT("and shows it again"), D.IsOpen(Id) && PersonalUIWorld::IsCompassShown());
	TestTrue(TEXT("the key action is one of the own actions"), FString(PersonalNewInterfaceKeys::Labels[1]) == TEXT("Compass"));
	Piece = F.Piece();
	Frame(Piece, Clock);

	// --- The wheel's range -----------------------------------------------------------------------------------------------------------------
	const FVector2D Middle = Piece->GetLayout().Center;
	TestTrue(TEXT("300 m across at first"), Compass::ZoomMeters() == 300.0 && FMath::IsNearlyEqual(Piece->GetView().PixelsPerUnit, PersonalUIMap::PixelsPerUnitFor(300.0, 310), 1e-9));
	TestTrue(TEXT("a notch in zooms in by 1.25"), Piece->WheelAt(Middle + FVector2D(40.0, 30.0), 1.f) && FMath::IsNearlyEqual(Compass::ZoomMeters(), 240.0, 1e-9));
	Frame(Piece, Clock);
	TestTrue(TEXT("the map stays centered on the character"), Piece->GetView().Center.Equals(ACEWaypoint::Coordinates(Holtburg()), 1e-12));
	for (int32 I = 0; I < 30; ++I)
	{
		Piece->WheelAt(Middle, 1.f);
	}
	TestEqual(TEXT("in to 100 m and no further"), Compass::ZoomMeters(), 100.0);
	for (int32 I = 0; I < 30; ++I)
	{
		Piece->WheelAt(Middle, -1.f);
	}
	TestEqual(TEXT("out to 1,000 m and no further"), Compass::ZoomMeters(), 1000.0);
	TestFalse(TEXT("the wheel over the ring's band does not zoom"), Piece->WheelAt(OnRing(*Piece, 90.0, -7.0), 1.f));
	TestEqual(TEXT("nothing changed"), Compass::ZoomMeters(), 1000.0);
	Compass::SetZoomMeters(300.0, nullptr);
	Frame(Piece, Clock);

	// --- North up and turned: letters, cone, a known object's place ---------------------------------------------------------------------------
	F.SetObjects({Creature(10, 30.0, 0.0), Creature(11, 0.0, 60.0)});
	PersonalUIWorld::SetPlayerForTests(Holtburg(90.0));
	Frame(Piece, Clock += 1.0);
	const double PxPerMeter = Piece->GetView().PixelsPerUnit * PersonalUIMap::UnitsPerMeter();
	const double LetterReach = Piece->GetLayout().RingRadius - 7.5;
	const auto MarkOf = [&](int32 Guid) -> const SPersonalUICompass::FMark*
	{
		return Piece->GetMarks().FindByPredicate([Guid](const SPersonalUICompass::FMark& M) { return M.Object.Guid == Guid; });
	};
	{
		TestFalse(TEXT("off by default"), Compass::IsRotating());
		TestTrue(TEXT("north up: the view's angle is 0"), Piece->GetView().AngleDeg == 0.0);
		TestTrue(TEXT("north up: N at the top, E at the right, S at the bottom, W at the left"), Piece->LetterPx(0).Equals(Middle + FVector2D(0.0, -LetterReach), 0.01)
			&& Piece->LetterPx(1).Equals(Middle + FVector2D(LetterReach, 0.0), 0.01) && Piece->LetterPx(2).Equals(Middle + FVector2D(0.0, LetterReach), 0.01)
			&& Piece->LetterPx(3).Equals(Middle + FVector2D(-LetterReach, 0.0), 0.01));
		TestTrue(TEXT("north up: the cone and the character's arrow point along the facing (east: to the right)"), FMath::IsNearlyEqual(Piece->FacingOnScreenDeg(), 90.0, 1e-3));
		const SPersonalUICompass::FMark* East = MarkOf(10);
		const SPersonalUICompass::FMark* North = MarkOf(11);
		TestTrue(TEXT("north up: an object 30 m east is 30 m to the right"), East && (FVector2D(Piece->GetLayout().Map.Min) + East->Px).Equals(Middle + FVector2D(30.0 * PxPerMeter, 0.0), 0.01) && East->bInside);
		TestTrue(TEXT("north up: an object 60 m north is 60 m up"), North && (FVector2D(Piece->GetLayout().Map.Min) + North->Px).Equals(Middle + FVector2D(0.0, -60.0 * PxPerMeter), 0.01));
	}
	Compass::SetRotating(true, TEXT("test"));
	Frame(Piece, Clock);
	{
		TestTrue(TEXT("turned: it acts at once; the facing is up"), Piece->GetView().AngleDeg == Compass::HeadingDeg(Holtburg(90.0)) && FMath::IsNearlyZero(Piece->FacingOnScreenDeg(), 1e-9));
		TestTrue(TEXT("turned, facing east: E at the top, N at the left"), Piece->LetterPx(1).Equals(Middle + FVector2D(0.0, -LetterReach), 0.01) && Piece->LetterPx(0).Equals(Middle + FVector2D(-LetterReach, 0.0), 0.01));
		const SPersonalUICompass::FMark* East = MarkOf(10);
		const SPersonalUICompass::FMark* North = MarkOf(11);
		TestTrue(TEXT("turned: the object 30 m east is straight ahead, up"), East && (FVector2D(Piece->GetLayout().Map.Min) + East->Px).Equals(Middle + FVector2D(0.0, -30.0 * PxPerMeter), 0.01));
		TestTrue(TEXT("turned: the object 60 m north is at the left"), North && (FVector2D(Piece->GetLayout().Map.Min) + North->Px).Equals(Middle + FVector2D(-60.0 * PxPerMeter, 0.0), 0.01));
		bool bKept = false;
		TestTrue(TEXT("the option is kept"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("CompassRotate"), bKept, GGameUserSettingsIni) && bKept);
	}
	Compass::SetRotating(false, TEXT("test"));
	PersonalUIWorld::SetPlayerForTests(Holtburg());
	Frame(Piece, Clock += 1.0);

	// --- Which objects are listed: his ShouldShowOnRadar; none of the Map page's places -------------------------------------------------------
	{
		TArray<FACEWorldObject> Objects;
		Objects.Add(Creature(20, 10.0, 0.0));
		// Not shown by his rule: carried, wielded, dying, never shown, with no position, and a thing with no radar behavior.
		FACEWorldObject Carried = Creature(21, 12.0, 0.0);
		Carried.ContainerId = Self;
		Objects.Add(Carried);
		FACEWorldObject Dying = Creature(22, 14.0, 0.0);
		Dying.bDying = true;
		Objects.Add(Dying);
		FACEWorldObject Never = Creature(23, 16.0, 0.0);
		Never.RadarBehavior = ACERadarBehavior::ShowNever;
		Objects.Add(Never);
		FACEWorldObject Nowhere = Creature(24, 18.0, 0.0);
		Nowhere.bHasPosition = false;
		Objects.Add(Nowhere);
		FACEWorldObject Thing;
		Thing.Guid = 25;
		Thing.bHasPosition = true;
		Thing.Position = Holtburg(0.0, FVector(20.0, 0.0, 0.0));
		Objects.Add(Thing);
		// Shown: a player, a portal, a thing the server marks always shown; and creatures far outside retail's 75 m.
		FACEWorldObject Other = Creature(26, 0.0, 20.0);
		Other.bIsPlayer = true;
		Other.ItemType = 0;
		Objects.Add(Other);
		FACEWorldObject Portal;
		Portal.Guid = 27;
		Portal.ItemType = ACEItemType::Portal;
		Portal.RadarBehavior = ACERadarBehavior::ShowAlways;
		Portal.bHasPosition = true;
		Portal.Position = Holtburg(0.0, FVector(0.0, -20.0, 0.0));
		Objects.Add(Portal);
		FACEWorldObject Always = Thing;
		Always.Guid = 28;
		Always.RadarBehavior = ACERadarBehavior::ShowAlways;
		Objects.Add(Always);
		Objects.Add(Creature(29, 120.0, 0.0));
		Objects.Add(Creature(30, 400.0, 0.0));
		// 60 creatures more: past retail's cap of 48.
		for (int32 I = 0; I < 60; ++I)
		{
			Objects.Add(Creature(100 + I, -100.0 + 3.0 * I, 100.0));
		}
		int32 Wanted = 0, WantedInside = 0;
		const double Reach = (Piece->GetLayout().MapRadius - 4.0) / PxPerMeter;
		for (const FACEWorldObject& O : Objects)
		{
			if (Compass::ShowsOnRadar(O, Self))
			{
				++Wanted;
				const FVector Off = O.Position.Location - Holtburg().Location;
				WantedInside += FVector2D(Off.X, Off.Y).Size() <= Reach ? 1 : 0;
			}
		}
		F.SetObjects(Objects, 26);
		Frame(Piece, Clock += 1.0);
		TestEqual(TEXT("exactly the objects his ShouldShowOnRadar shows are listed (the character itself is not)"), Piece->GetMarks().Num(), Wanted);
		bool bRule = true;
		int32 Inside = 0;
		for (const SPersonalUICompass::FMark& Mark : Piece->GetMarks())
		{
			const FACEWorldObject* O = Objects.FindByPredicate([&](const FACEWorldObject& Each) { return Each.Guid == Mark.Object.Guid; });
			bRule &= O && Compass::ShowsOnRadar(*O, Self);
			Inside += Mark.bInside ? 1 : 0;
		}
		TestTrue(TEXT("each listed object is one his rule shows"), bRule);
		TestTrue(TEXT("no cap of 48 and no range of its own"), Wanted == 66 && MarkOf(29) && MarkOf(29)->bInside && MarkOf(159) != nullptr);
		TestEqual(TEXT("drawn: the ones inside the disc at this zoom"), Inside, WantedInside);
		TestTrue(TEXT("400 m east is outside the disc at 300 m across, and inside at 1,000 m"), MarkOf(30) && !MarkOf(30)->bInside);
		Compass::SetZoomMeters(1000.0, nullptr);
		Frame(Piece, Clock);
		TestTrue(TEXT("400 m east is inside the disc at 1,000 m across"), MarkOf(30) && MarkOf(30)->bInside);
		Compass::SetZoomMeters(300.0, nullptr);
		TestTrue(TEXT("the selected object's mark is in its selected look"), MarkOf(26) && MarkOf(26)->Object.bSelected && !MarkOf(20)->Object.bSelected);
		// The Map page's places (57 towns, the atlas's 5,066 places): none is a mark; Holtburg's own town mark lies inside this disc.
		PersonalUIAtlas::EnsureLoaded();
		PersonalUIAtlas::WaitForTests();
		Frame(Piece, Clock += 1.0);
		TestTrue(TEXT("with the atlas loaded the marks are still the objects alone"), PersonalUIAtlas::Places().Num() > 1000 && Piece->GetMarks().Num() == Wanted);

		// Darker when 5 m or more above or below.
		F.SetObjects({Creature(40, 10.0, 0.0, 4.0), Creature(41, 20.0, 0.0, 6.0)});
		Frame(Piece, Clock += 1.0);
		TestTrue(TEXT("4 m above: retail's color; 6 m above: 65% of it"), MarkOf(40) && MarkOf(41) && MarkOf(40)->Drawn == MarkOf(40)->Object.Color
			&& MarkOf(41)->Drawn == Compass::DrawnColor(MarkOf(41)->Object.Color, 6.0, 0.0) && MarkOf(41)->Drawn != MarkOf(41)->Object.Color);
	}

	// --- Places every frame, the list at most ten times a second -----------------------------------------------------------------------------
	{
		F.SetObjects({Creature(50, 10.0, 0.0)});
		Frame(Piece, Clock += 1.0);
		const int32 Lists = Piece->ListBuilds();
		for (int32 I = 1; I <= 120; ++I)
		{
			// Two seconds of frames; the object walks north and the character east.
			FACEWorldObject Walker = Creature(50, 10.0, 0.1 * I);
			F.SetObjects({Walker});
			PersonalUIWorld::SetPlayerForTests(Holtburg(0.0, FVector(0.05 * I, 0.0, 0.0)));
			Frame(Piece, Clock += 1.0 / 60.0);
			const SPersonalUICompass::FMark* Mark = MarkOf(50);
			if (!Mark || !(FVector2D(Piece->GetLayout().Map.Min) + Mark->Px).Equals(Middle + FVector2D((10.0 - 0.05 * I) * PxPerMeter, -0.1 * I * PxPerMeter), 0.05))
			{
				AddError(FString::Printf(TEXT("frame %d: the mark is not at its object's place"), I));
				break;
			}
		}
		const int32 Looked = Piece->ListBuilds() - Lists;
		AddInfo(FString::Printf(TEXT("Compass, 120 frames in 2 s: the list of objects looked at %d times; the marks' places followed on every frame"), Looked));
		TestTrue(FString::Printf(TEXT("which objects are listed is looked at no more than ten times a second (%d in 2 s)"), Looked), Looked <= 21 && Looked >= 15);
		PersonalUIWorld::SetPlayerForTests(Holtburg());
		Frame(Piece, Clock += 1.0);
	}

	// --- The destination's mark, inside and outside the disc --------------------------------------------------------------------------------
	{
		const FVector2D Here = ACEWaypoint::Coordinates(Holtburg());
		TestTrue(TEXT("no destination: no mark, no arrow, an empty lower plate, no distance"), !Piece->IsDestinationDrawn() && Piece->GetArrow() == Compass::EArrow::None
			&& Piece->PlateText(1).IsEmpty() && Piece->DistanceText().IsEmpty());
		TestEqual(TEXT("the top plate: the character's coordinates"), Piece->PlateText(0), ACEWaypoint::Format(Here));
		Dest::Set(Here + FVector2D(60.0, 80.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
		Frame(Piece, Clock);
		TestTrue(TEXT("100 m away at 300 m across: marked, at its place"), Piece->IsDestinationDrawn() && Piece->DestinationPx().Equals(Middle + FVector2D(60.0, -80.0) * PxPerMeter, 0.05));
		TestTrue(TEXT("the lower plate: its coordinates; the distance in meters"), Piece->PlateText(1) == ACEWaypoint::Format(Dest::Get().Coordinates) && Piece->DistanceText() == TEXT("100 m"));
		TestTrue(TEXT("the arrow points to it from the facing"), Piece->GetArrow() == Compass::EArrow::Points && FMath::IsNearlyEqual(Piece->ArrowDeg(), FMath::RadiansToDegrees(FMath::Atan2(60.0, 80.0)), 0.01));
		TestFalse(TEXT("not arrived: the top plate is not green"), Piece->IsTopGreen());
		Dest::Set(Here + FVector2D(412.0, 0.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
		Frame(Piece, Clock);
		TestTrue(TEXT("412 m away at 300 m across: outside the disc, not marked; the arrow and the distance stay"), !Piece->IsDestinationDrawn() && Piece->GetArrow() == Compass::EArrow::Points
			&& Piece->DistanceText() == TEXT("412 m"));
		Dest::Set(Here + FVector2D(20.0, 0.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0x01430000u, TEXT("test"));
		Frame(Piece, Clock);
		TestTrue(TEXT("in another dungeon: not marked, the arrow not available, no distance"), !Piece->IsDestinationDrawn() && Piece->GetArrow() == Compass::EArrow::NotAvailable
			&& Piece->DistanceText().IsEmpty());
		// Arrival.
		Dest::Set(Here + FVector2D(0.0, 2.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
		Frame(Piece, Clock);
		TestTrue(TEXT("on arrival (within 3 m) the top plate's text turns green and the arrow stays"), Piece->IsTopGreen() && Piece->GetArrow() == Compass::EArrow::Points);
		PersonalUIWorld::SetPlayerForTests(Dungeon());
		Frame(Piece, Clock);
		TestTrue(TEXT("indoors: the dungeon's outline, the top plate reads Dungeon"), Piece->IsDungeonMode() && Piece->PlateText(0) == TEXT("Dungeon"));
		PersonalUIWorld::SetPlayerForTests(Holtburg());
		Dest::Clear(TEXT("test"));
		Frame(Piece, Clock);
	}

	// --- Clicks on the round map, through the desk's hit test ---------------------------------------------------------------------------------
	{
		F.SetObjects({Creature(60, 30.0, 0.0), Creature(61, 34.0, 0.0), Creature(62, -50.0, 40.0)});
		Frame(Piece, Clock += 1.0);
		D.MoveTo(Id, FIntPoint(200, 150));
		FChatScene Scene(DeskRoot(), FIntPoint(1600, 1200), false);
		Scene.Paint();
		Piece = F.Piece();
		Frame(Piece, Clock += 1.0);
		const FIntPoint Origin = D.Rect(Id).Min;
		const auto Desk = [&](FVector2D WidgetPx) { return Origin + FIntPoint(FMath::FloorToInt32(WidgetPx.X), FMath::FloorToInt32(WidgetPx.Y)); };
		const auto OnMap = [&](double East, double North) { return Piece->GetLayout().Center + FVector2D(East, -North) * PxPerMeter; };
		const auto After = [&]
		{
			// The scene's paint ran the piece's own tick: the test's clock again, for the list.
			Frame(Piece, Clock += 1.0);
		};
		F.Selected.Reset();
		TestTrue(TEXT("a left click on a mark is the piece's"), Scene.Click(Desk(OnMap(30.0, 0.0))).IsValid());
		TestTrue(TEXT("it selects that object in the world"), F.Selected == TArray<FString>({TEXT("select 60")}));
		After();
		F.Selected.Reset();
		// 3 css px right of 60's middle and 1 px left of 61's: the nearest mark.
		Scene.Click(Desk(OnMap(34.0, 0.0) + FVector2D(-1.0, 0.0)));
		TestTrue(TEXT("the nearest mark is picked"), F.Selected == TArray<FString>({TEXT("select 61")}));
		After();
		F.Selected.Reset();
		Scene.Click(Desk(OnMap(-50.0, 40.0) + FVector2D(5.0, 0.0)));
		TestTrue(TEXT("within six pixels of a mark"), F.Selected == TArray<FString>({TEXT("select 62")}));
		After();
		F.Selected.Reset();
		Scene.Click(Desk(OnMap(-50.0, 40.0) + FVector2D(9.0, 0.0)));
		TestTrue(TEXT("nine pixels off is no mark"), F.Selected.IsEmpty());
		After();
		Scene.Click(Desk(OnMap(30.0, 0.0)), EKeys::RightMouseButton);
		TestTrue(TEXT("a right click on a mark selects and examines it"), F.Selected == TArray<FString>({TEXT("examine 60")}));
		After();
		F.Selected.Reset();
		const int32 Serial = Dest::Serial();
		TestTrue(TEXT("a click on no mark stays with the piece: it does not reach the world"), Scene.Click(Desk(OnMap(-20.0, -60.0))).IsValid());
		TestTrue(TEXT("and does nothing: no object, no destination"), F.Selected.IsEmpty() && Dest::Serial() == Serial && !Dest::Has());
		TestTrue(TEXT("a right click on no mark too"), Scene.Click(Desk(OnMap(-20.0, -60.0)), EKeys::RightMouseButton).IsValid() && F.Selected.IsEmpty());
		After();
		// The round shape: the ring's band is the piece's, the corner of its square outside the ring is the world's.
		TestTrue(TEXT("a press on the ring's band stays with the piece"), Scene.Click(Desk(OnRing(*Piece, 135.0, -7.0))).IsValid());
		TestFalse(TEXT("a press outside the ring, in the corner of its square, goes to the world"), Scene.Click(Desk(Piece->GetLayout().Center + FVector2D(1.0, -1.0) * (Piece->GetLayout().RingRadius - 3.0))).IsValid());
		TestTrue(TEXT("a press on a plate stays with the piece"), Scene.Click(Desk(FVector2D(Piece->GetLayout().Plate[0].Min) + FVector2D(10.0, 10.0))).IsValid());
		// The wheel through the hit test: over the round map it zooms the map.
		Compass::SetZoomMeters(300.0, nullptr);
		TestTrue(TEXT("the wheel over the round map is taken by the piece"), Scene.Wheel(Desk(OnMap(10.0, 10.0)), 1.f) && FMath::IsNearlyEqual(Compass::ZoomMeters(), 240.0, 1e-9));
		Compass::SetZoomMeters(300.0, nullptr);

		// Lock Interface: toggles the UI lock, lit while it is locked.
		TestTrue(TEXT("locked: the gem is lit"), Compass::IsUiLocked() && Piece->GetLockGem()->IsOn());
		const FIntRect Lock = Piece->GetLayout().LockGem;
		Scene.Click(Origin + Middle2(Lock));
		TestTrue(TEXT("a click on Lock Interface unlocks the UI; the gem is not lit"), !Compass::IsUiLocked() && !Piece->GetLockGem()->IsOn());
		Scene.Click(Origin + Middle2(Lock));
		TestTrue(TEXT("again: locked, lit"), Compass::IsUiLocked() && Piece->GetLockGem()->IsOn());
		After();

		// Enter Coordinates.
		const FIntRect Enter = Piece->GetLayout().EnterGem;
		TestFalse(TEXT("the input is closed at first"), Piece->IsInputOpen());
		Scene.Click(Origin + Middle2(Enter));
		TestTrue(TEXT("a click on Enter Coordinates opens the input in the lower plate's place; the gem is lit"), Piece->IsInputOpen() && Piece->GetEnterGem()->IsOn()
			&& Piece->GetInput()->GetVisibility() == EVisibility::Visible);
		Scene.Paint();
		const FGeometry& InputGeometry = Piece->GetInput()->GetPaintSpaceGeometry();
		TestTrue(TEXT("the standard input box, 132 by 32 (as wide as the plate), its top on the lower plate's"), FMath::RoundToInt32(InputGeometry.GetAbsoluteSize().X) == 132 && FMath::RoundToInt32(InputGeometry.GetAbsoluteSize().Y) == 32
			&& FMath::RoundToInt32(InputGeometry.GetAbsolutePosition().Y) == Origin.Y + Piece->GetLayout().Plate[1].Min.Y);
		TestFalse(TEXT("text his Parse does not take leaves the input open and sets nothing"), Piece->SubmitInput(TEXT("somewhere nice")));
		TestTrue(TEXT("still open, no destination"), Piece->IsInputOpen() && !Dest::Has());
		TestFalse(TEXT("an empty text too"), Piece->SubmitInput(TEXT("")));
		TestTrue(TEXT("Enter with a coordinate pair sets the destination and closes the input"), Piece->SubmitInput(TEXT("42.0N, 33.6E")) && !Piece->IsInputOpen() && Dest::Has()
			&& Dest::Get().Coordinates.Equals(FVector2D(33.6, 42.0), 1e-9) && Piece->GetInput()->GetVisibility() == EVisibility::Collapsed);
		Dest::Clear(TEXT("test"));
		Piece->OpenInput();
		Piece->CancelInput();
		TestTrue(TEXT("Escape, or a click elsewhere, closes it and sets nothing"), !Piece->IsInputOpen() && !Dest::Has() && !Piece->GetEnterGem()->IsOn());
		Piece->OpenInput();
		Scene.Click(Origin + Middle2(Enter));
		TestFalse(TEXT("the gem again closes it"), Piece->IsInputOpen());
		After();

		// --- Sizing by the ring's band, under the move rule -------------------------------------------------------------------------------
		const FIntPoint CenterBefore = D.Rect(Id).Min + FIntPoint(FMath::RoundToInt32(Middle.X), FMath::RoundToInt32(Middle.Y));
		D.Options.bUiLocked = true;
		D.Options.bQuickShow = false;
		TestFalse(TEXT("UI locked, no Quick-show: the ring cannot be sized"), Piece->SizeBy(OnRing(*Piece, 90.0, -7.0), OnRing(*Piece, 90.0, 40.0)));
		TestTrue(TEXT("nothing changed"), Compass::RingCss() == 340.0 && D.Rect(Id).Size() == FIntPoint(364, 452));
		TestTrue(TEXT("and it does not move"), D.ZoneAt(Id, FIntPoint(100, 100)) != EPersonalUIZone::Move && !D.CanManipulate(Id));
		D.Options.bQuickShow = true;
		TestTrue(TEXT("with Quick-show held the whole piece is the move band"), D.ZoneAt(Id, FIntPoint(100, 100)) == EPersonalUIZone::Move && D.ZoneAt(Id, FIntPoint(180, 400)) == EPersonalUIZone::Move);
		TestTrue(TEXT("with Quick-show held a drag on the band sizes it"), Piece->SizeBy(OnRing(*Piece, 90.0, -7.0), OnRing(*Piece, 90.0, 33.0)));
		TestTrue(FString::Printf(TEXT("40 px out: the ring is 420 across (%.0f), the piece 444 by 532"), Compass::RingCss()), Compass::RingCss() == 420.0 && D.Rect(Id).Size() == FIntPoint(444, 532));
		Frame(Piece, Clock);
		const FVector2D MiddleNow = Piece->GetLayout().Center;
		TestTrue(TEXT("the ring's middle stays where it was"), D.Rect(Id).Min + FIntPoint(FMath::RoundToInt32(MiddleNow.X), FMath::RoundToInt32(MiddleNow.Y)) == CenterBefore);
		TestTrue(TEXT("the plates stay centered under it"), FMath::Abs((Piece->GetLayout().Plate[0].Min.X + Piece->GetLayout().Plate[0].Max.X) * 0.5 - MiddleNow.X) <= 0.5);
		TestTrue(TEXT("only the map changed: 390 across now, at the same zoom"), Piece->GetView().Size == FIntPoint(390, 390) && Compass::ZoomMeters() == 300.0);
		Piece->SizeBy(OnRing(*Piece, 0.0, -7.0), OnRing(*Piece, 0.0, 400.0));
		TestEqual(TEXT("no larger than 500"), Compass::RingCss(), 500.0);
		Frame(Piece, Clock);
		Piece->SizeBy(OnRing(*Piece, 200.0, -7.0), Piece->GetLayout().Center + FVector2D(3.0, 3.0));
		TestEqual(TEXT("no smaller than 248"), Compass::RingCss(), 248.0);
		Frame(Piece, Clock);
		TestTrue(TEXT("at 248 the piece is 272 by 360"), D.Rect(Id).Size() == FIntPoint(272, 360));
		D.Options.bQuickShow = false;
		D.Options.bUiLocked = false;
		TestTrue(TEXT("UI unlocked: a plain drag on the band sizes it"), Piece->SizeBy(OnRing(*Piece, 45.0, -7.0), OnRing(*Piece, 45.0, 39.0)) && Compass::RingCss() == 340.0);
		Frame(Piece, Clock);
		TestTrue(TEXT("unlocked: a press on the round map is a click, and a drag from it moves the piece (the vitals' rule)"), D.FindSpec(Id)->bMoveFromAnywhere);
		// A real press on the band while it can be sized: the piece takes it itself (it is not the frame's move).
		Scene.Paint();
		const TSharedPtr<SWidget> Took = Scene.Press(D.Rect(Id).Min + FIntPoint(FMath::FloorToInt32(OnRing(*Piece, 90.0, -7.0).X), FMath::FloorToInt32(OnRing(*Piece, 90.0, -7.0).Y)));
		TestTrue(TEXT("a press on the band is taken by the Compass, not by the frame"), Took.IsValid() && Took->GetType() == FName(TEXT("SPersonalUICompass")) && D.GetDragging().IsEmpty());
		Scene.Release(D.Rect(Id).Min + FIntPoint(FMath::FloorToInt32(OnRing(*Piece, 90.0, -7.0).X), FMath::FloorToInt32(OnRing(*Piece, 90.0, -7.0).Y)));
		D.Options = FPersonalUIDeskOptions();
	}

	// --- The option on Settings, Game Play ---------------------------------------------------------------------------------------------------
	{
		const TSharedRef<SPersonalUISettingsPage> Config = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::GamePlay);
		const TSharedPtr<SPersonalUICheck> Rotate = Config->GetCheck(TEXT("Rotate Compass with Character"));
		if (TestTrue(TEXT("Rotate Compass with Character is on Settings, Game Play, off by default"), Rotate.IsValid() && !Rotate->IsChecked() && !Compass::IsRotating()))
		{
			const int32 Updates = Config->GetInterfaceControlUpdates();
			Rotate->Click();
			TestTrue(TEXT("a click turns it on at once"), Compass::IsRotating());
			Frame(Piece, Clock);
			TestTrue(TEXT("and the map turns: the facing is up"), FMath::IsNearlyZero(Piece->FacingOnScreenDeg(), 1e-9));
			Compass::SetRotating(false, TEXT("test"));
			Config->SlatePrepass(1.f);
			TestTrue(TEXT("a change made elsewhere reaches the page's control"), Config->GetInterfaceControlUpdates() >= Updates);
		}
	}

	// --- Place, size and zoom per character ------------------------------------------------------------------------------------------------
	{
		D.Options.bUiLocked = false;
		Compass::SetRingCss(300.0, TEXT("test"));
		Compass::SetZoomMeters(500.0, TEXT("test"));
		D.MoveTo(Id, FIntPoint(321, 123));
		PersonalUIWindows::Save();
		const FIntRect Mine = D.Rect(Id);
		TestTrue(TEXT("placed and sized"), Mine.Min == FIntPoint(321, 123) && Mine.Size() == Compass::SizePx(300.0, 100));
		PersonalUIHud::SetCharacterForTests(TEXT("test/other"));
		Compass::Sync();
		TestTrue(TEXT("another character: the default size and zoom, shown"), Compass::RingCss() == 340.0 && Compass::ZoomMeters() == 300.0 && Compass::IsShown() && D.IsOpen(Id));
		TestTrue(TEXT("another character: not the first one's place"), D.Rect(Id).Min != FIntPoint(321, 123) && D.Rect(Id).Size() == FIntPoint(364, 452));
		Compass::SetRingCss(480.0, TEXT("test"));
		PersonalUIWorld::SetCompassShown(false, TEXT("test"));
		Compass::Sync();
		PersonalUIHud::SetCharacterForTests(TEXT("test/compass"));
		Compass::Sync();
		TestTrue(TEXT("back: its own size, zoom, place and show state"), Compass::RingCss() == 300.0 && Compass::ZoomMeters() == 500.0 && Compass::IsShown() && D.IsOpen(Id) && D.Rect(Id) == Mine);
		// From the file, as at a start.
		PersonalUIWindows::CloseAll();
		D.SetSaved(Id, nullptr);
		PersonalUIHud::ReloadForTests();
		PersonalUIHud::SetCharacterForTests(TEXT("test/compass"));
		Compass::Sync();
		TestTrue(TEXT("read from UIHud.json again: the same size, zoom and place"), Compass::RingCss() == 300.0 && Compass::ZoomMeters() == 500.0 && D.IsOpen(Id) && D.Rect(Id) == Mine);
		FString Text;
		FFileHelper::LoadFileToString(Text, *F.HudPath);
		Text = Text.Replace(TEXT(" "), TEXT("")).Replace(TEXT("\t"), TEXT("")).Replace(TEXT("\r"), TEXT("")).Replace(TEXT("\n"), TEXT(""));
		TestTrue(TEXT("the file holds them per character"), Text.Contains(TEXT("\"compassSize\":300")) && Text.Contains(TEXT("\"compassZoom\":500")) && Text.Contains(TEXT("\"HudCompass\""))
			&& Text.Contains(TEXT("\"compassSize\":480")));
		PersonalUIHud::SetCharacterForTests(TEXT("test/other"));
		Compass::Sync();
		TestTrue(TEXT("the other character's: 480, hidden"), Compass::RingCss() == 480.0 && !Compass::IsShown() && !D.IsOpen(Id));
	}
	return true;
}

/**
 * The Compass costs what a standing one does while the character moves and turns: over 120 frames nothing of the ring is made again,
 * the round map's picture is made no more often than the Map page's rectangle for the same slide, and no widget is made.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassCostTest, "ACE.Personal.UI.Compass.Cost",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassCostTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	FFixture F(TEXT("Cost"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	TArray<FACEWorldObject> Objects;
	for (int32 I = 0; I < 100; ++I)
	{
		Objects.Add(Creature(200 + I, -140.0 + 2.8 * I, 60.0 * FMath::Sin(I * 0.7)));
	}
	F.SetObjects(Objects);
	TSharedPtr<SPersonalUICompass> Piece = F.Piece();
	if (!TestTrue(TEXT("the piece is on the desk"), Piece.IsValid()))
	{
		return false;
	}
	FChatScene Scene(DeskRoot(), FIntPoint(1600, 1200), false);
	for (const bool bRotate : {false, true})
	{
		Compass::SetRotating(bRotate, TEXT("test"));
		PersonalUIWorld::SetPlayerForTests(Holtburg());
		Scene.Paint();
		Scene.Paint();
		const int32 Rings = Piece->RingBuilds(), Pictures = Piece->GetPainter().Builds(), Graduations = Piece->GraduationBuilds();
		const int32 Kids = Piece->GetChildren()->Num();
		int32 Drawn = 0;
		double Seconds = 0.0;
		constexpr int32 Frames = 120;
		for (int32 I = 1; I <= Frames; ++I)
		{
			// A step a frame: 0.25 m, and a turn of 1.5 degrees.
			PersonalUIWorld::SetPlayerForTests(Holtburg(1.5 * I, FVector(-0.25 * I, 0.05 * I, 0.0)));
			const double Start = FPlatformTime::Seconds();
			OnePass(Scene);
			Seconds += FPlatformTime::Seconds() - Start;
		}
		for (const SPersonalUICompass::FMark& Mark : Piece->GetMarks())
		{
			Drawn += Mark.bInside ? 1 : 0;
		}
		const int32 NewPictures = Piece->GetPainter().Builds() - Pictures;
		// A frame is one pass of the whole desk: layout, ticks and paint, without the renderer.
		AddInfo(FString::Printf(TEXT("Compass %s, %d frames moving and turning with %d objects listed (%d drawn): the ring made %d times, the graduations %d times, the round map's picture %d times; a frame of the whole desk %.3f ms"),
			bRotate ? TEXT("turning with the character") : TEXT("north up"), Frames, Piece->GetMarks().Num(), Drawn, Piece->RingBuilds() - Rings, Piece->GraduationBuilds() - Graduations, NewPictures, Seconds * 1000.0 / Frames));
		TestEqual(TEXT("the ring is not made again while the character moves or turns"), Piece->RingBuilds(), Rings);
		// Compass bezel: the graduations made again on each turned frame while they turn, never north up.
		TestEqual(TEXT("the graduations: made again only when the view turns"), Piece->GraduationBuilds() - Graduations, bRotate ? Frames : 0);
		TestTrue(FString::Printf(TEXT("the round map's picture is kept (%d builds in %d frames)"), NewPictures, Frames), NewPictures <= 2);
		TestTrue(TEXT("no widget is made, and the kept disc is cut by its mask"), Piece->GetChildren()->Num() == Kids && Piece->GetPainter().IsKeptWide()
			&& Piece->GetPainter().Clips().Num() == FPersonalUIMapPainter::DiscMaskQuads);
		TestTrue(TEXT("the 100 objects are listed"), Piece->GetMarks().Num() == 100 && Drawn > 20);
	}
	Compass::SetRotating(false, TEXT("test"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassRadarTest, "ACE.Personal.UI.Compass.Radar",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassRadarTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	FChatWorld W(TEXT("PersonalUICompassRadar"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	const FString Radar = Compass::RetailRadarWindow;
	// The new interface's subsystem registered it at its start.
	TestTrue(TEXT("retail's radar is registered as a replaced window, with the key action"), Compass::IsRegistered() && FPersonalNewInterface::ReplacedWindows().Contains(Radar));
	TestTrue(TEXT("it is one of the windows the switch shows again"), FPersonalNewInterfaceSwitch::AlwaysShownWindows().Contains(Radar));
	TestTrue(TEXT("the new interface on: replaced"), FPersonalNewInterface::IsWindowReplaced(Radar));
	PersonalUIHud::SetCharacterForTests(TEXT("test/radar"));
	ON_SCOPE_EXIT
	{
		PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
		PersonalUIHud::SetCharacterForTests(FString());
		Compass::ResetForTests();
		FPersonalUIMapSource::Get().Shutdown();
	};
	PersonalUIWorld::SetCompassShown(false, TEXT("test"));
	TestTrue(TEXT("replaced also while the Compass is hidden"), FPersonalNewInterface::IsWindowReplaced(Radar));
	PersonalUIWorld::SetCompassShown(true, TEXT("test"));
	// His radar's marks, dot and coordinates are widgets of their own, placed while its picture element reads as shown: own code
	// hides that element while the new interface is on, and shows it again when it is off.
	PersonalUIHud::SetBinderForTests(W.Binder);
	const TSharedPtr<FACEUIElement> Image = W.Manager->FindElementByName(TEXT("RadarImage"));
	if (TestTrue(TEXT("his radar has its picture element"), Image.IsValid()))
	{
		Compass::SyncRetailRadar(true);
		TestFalse(TEXT("on: his radar's picture element is hidden"), Image->bVisible);
		TestEqual(TEXT("on: none of his radar's own widgets shows after his refresh"), FPersonalNewInterface::RetailRadarWidgetsShownForTests(W.Binder), 0);
		Image->bVisible = true;
		Compass::SyncRetailRadar(true);
		TestFalse(TEXT("on: shown again by his layout, it is hidden again"), Image->bVisible);
		FPersonalNewInterface::SetActive(false);
		Compass::SyncRetailRadar(true);
		TestTrue(TEXT("off: his radar's picture element shows again"), Image->bVisible);
		AddInfo(FString::Printf(TEXT("Retail's radar with the new interface off: %d of its own widgets show after his refresh"), FPersonalNewInterface::RetailRadarWidgetsShownForTests(W.Binder)));
		FPersonalNewInterface::SetActive(true);
		Compass::SyncRetailRadar(true);
	}
	PersonalUIHud::SetBinderForTests(nullptr);
	FPersonalNewInterface::SetActive(false);
	TestFalse(TEXT("the new interface off: not replaced"), FPersonalNewInterface::IsWindowReplaced(Radar));
	FPersonalNewInterface::SetActive(true);

	// The session's objects, through his rule, and a click through the client.
	PersonalUIScale::SetTestStep(100);
	PersonalUIWindows::Desk().SetScreen(FIntPoint(1600, 1200), 100);
	PersonalUIWorld::SetPlayerForTests(Holtburg());
	FACEWorldObject Shown = Creature(0x70000010, 20.0, 10.0);
	FACEWorldObject Hidden = Creature(0x70000011, 25.0, 10.0);
	Hidden.RadarBehavior = ACERadarBehavior::ShowNever;
	FPersonalNewInterface::AddWorldObjectForTests(*W.Session, Shown);
	FPersonalNewInterface::AddWorldObjectForTests(*W.Session, Hidden);
	Compass::Sync();
	const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(Compass::WindowId);
	const TSharedPtr<SPersonalUICompass> Piece = Window ? SPersonalUICompass::FindIn(Window->GetContent()) : nullptr;
	if (!TestTrue(TEXT("the Compass is on the desk"), Piece.IsValid()))
	{
		return false;
	}
	Frame(Piece, 10.0);
	TestTrue(TEXT("the session's object his rule shows is listed; the one it hides and the character are not"), Piece->GetMarks().Num() == 1 && Piece->GetMarks()[0].Object.Guid == Shown.Guid);
	const FVector2D At = FVector2D(Piece->GetLayout().Map.Min) + Piece->GetMarks()[0].Px;
	TestEqual(TEXT("a left click on its mark takes it"), Piece->ClickAt(At, false), Shown.Guid);
	TestEqual(TEXT("the object is selected in the world"), W.Client->GetSelectedObject().Guid, Shown.Guid);
	// Map fixes: the tooltip's text is the name the target window shows for the selected object.
	TestTrue(FString::Printf(TEXT("the mark's tooltip name is the target window's for the selected object ('%s')"), *Compass::NameOf(Shown.Guid)),
		!Compass::NameOf(Shown.Guid).IsEmpty() && Compass::NameOf(Shown.Guid) == PersonalUITargetBar::Selection().Name);
	TestTrue(TEXT("an object the session does not know has no name"), Compass::NameOf(0x7000FFFF).IsEmpty());
	Frame(Piece, 20.0);
	TestTrue(TEXT("its mark is in the selected look"), Piece->GetMarks().Num() == 1 && Piece->GetMarks()[0].Object.bSelected);
	TestEqual(TEXT("a click on no mark takes nothing"), Piece->ClickAt(At + FVector2D(40.0, 40.0), false), 0);
	TestEqual(TEXT("the selection stays"), W.Client->GetSelectedObject().Guid, Shown.Guid);

	// Lock Interface is the client's own UI lock.
	Compass::SetUiLockForTests(TOptional<bool>());
	UACEUIElementManager* Lock = W.Client->GetUIElementManager();
	if (TestNotNull(TEXT("the client's interface manager"), Lock))
	{
		const bool bWasLocked = Lock->IsUiLocked();
		Lock->SetQuickShowUi(false);
		Lock->SetUiLocked(true);
		TestTrue(TEXT("the client's lock is read"), Compass::IsUiLocked());
		Compass::ToggleUiLock(TEXT("test"));
		TestTrue(TEXT("Lock Interface unlocks the client's UI"), !Lock->IsUiLocked() && !Compass::IsUiLocked());
		Lock->SetUiLocked(true);
		TestTrue(TEXT("locked again by the client: read as locked"), Compass::IsUiLocked());
		Lock->SetQuickShowUi(true);
		TestTrue(TEXT("while Quick-show is held the gem still shows the lock as it is set"), Compass::IsUiLocked() && !Lock->IsUiLocked());
		Lock->SetQuickShowUi(false);
		Lock->SetUiLocked(bWasLocked);
	}
	return true;
}

/**
 * Map fixes (2026-12-04): a destination that cannot be pointed to, on the piece; and a mark's tooltip (on hover, after a click, gone
 * when the pointer leaves, none while the piece is moved or sized or its input is open, nothing looked for with the pointer off the map).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassFixesTest, "ACE.Personal.UI.Compass.Fixes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassFixesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	FFixture F(TEXT("Fixes"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const FString Id = Compass::WindowId;
	double Clock = 1000.0;
	TSharedPtr<SPersonalUICompass> Piece = F.Piece();
	if (!TestTrue(TEXT("the piece is on the desk"), Piece.IsValid()))
	{
		return false;
	}
	Frame(Piece, Clock);
	const double PxPerMeter = Piece->GetView().PixelsPerUnit * PersonalUIMap::UnitsPerMeter();

	// --- A destination that cannot be pointed to ---------------------------------------------------------------------------------------------
	{
		const FVector2D Here = ACEWaypoint::Coordinates(Holtburg()), Inside = ACEWaypoint::Coordinates(Dungeon());
		const auto IsNotPointedTo = [&]
		{
			return Piece->GetArrow() == Compass::EArrow::NotAvailable && Piece->ArrowDeg() == 0.0 && Piece->DistanceText().IsEmpty() && !Piece->IsDestinationDrawn()
				&& Piece->PlateText(1) == ACEWaypoint::Format(Dest::Get().Coordinates);
		};
		// Outdoors, a destination outdoors: as built.
		Dest::Set(Here + FVector2D(60.0, 80.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
		Frame(Piece, Clock);
		TestTrue(TEXT("outdoors, a destination outdoors: the arrow points, the distance shows, the mark is drawn"), Piece->GetArrow() == Compass::EArrow::Points && Piece->DistanceText() == TEXT("100 m")
			&& Piece->IsDestinationDrawn());
		// Indoors, the destination outdoors. Its coordinates lie inside the disc as the dungeon's own coordinates read: not drawn all the same.
		PersonalUIWorld::SetPlayerForTests(Dungeon());
		Dest::Set(Inside + FVector2D(20.0, 10.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
		Frame(Piece, Clock);
		TestTrue(TEXT("indoors, a destination outdoors: the arrow not available, no distance, no mark; the lower plate keeps its coordinates"), Piece->IsDungeonMode() && IsNotPointedTo());
		// Indoors, the destination in another dungeon.
		Dest::Set(Inside + FVector2D(20.0, 10.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0x01440000u, TEXT("test"));
		Frame(Piece, Clock);
		TestTrue(TEXT("indoors, a destination in another dungeon: the same"), IsNotPointedTo());
		// Indoors, the destination in this dungeon: as built.
		Dest::Set(Inside + FVector2D(20.0, 10.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0x01430000u, TEXT("test"));
		Frame(Piece, Clock);
		TestTrue(FString::Printf(TEXT("indoors, a destination in this dungeon: the arrow points, the distance shows (%s), the mark is drawn"), *Piece->DistanceText()),
			Piece->GetArrow() == Compass::EArrow::Points && Piece->DistanceText() == TEXT("22 m") && Piece->IsDestinationDrawn());
		PersonalUIWorld::SetPlayerForTests(Holtburg());
		Dest::Clear(TEXT("test"));
		Frame(Piece, Clock);
	}

	// --- A mark's tooltip ------------------------------------------------------------------------------------------------------------------
	{
		const FACEWorldObject First = Creature(70, 30.0, 0.0), Second = Creature(71, -40.0, 20.0);
		F.SetObjects({First, Second});
		Frame(Piece, Clock += 1.0);
		const auto OnMap = [&](double East, double North) { return Piece->GetLayout().Center + FVector2D(East, -North) * PxPerMeter; };
		const FVector2D OnFirst = OnMap(30.0, 0.0) + FVector2D(3.0, 0.0), OnSecond = OnMap(-40.0, 20.0);
		double Tip = 50.0;
		// The pointer elsewhere: nothing is looked for.
		const int32 Looks = Piece->HoverLooks();
		for (int32 I = 0; I < 30; ++I)
		{
			Frame(Piece, Clock);
			Piece->PointerAt(TOptional<FVector2D>(), Tip += 0.1);
		}
		TestTrue(TEXT("the pointer off the piece: no mark is looked for, no tooltip"), Piece->HoverLooks() == Looks && Piece->HoverMark() == 0 && Piece->GetOpenTip().IsEmpty());
		for (int32 I = 0; I < 30; ++I)
		{
			Frame(Piece, Clock);
			Piece->PointerAt(FVector2D(Piece->GetLayout().Plate[0].Min) + FVector2D(10.0, 10.0), Tip += 0.1);
			Piece->PointerAt(OnRing(*Piece, 90.0, -7.0), Tip += 0.1);
		}
		TestTrue(TEXT("the pointer on a plate or on the ring's band, off the round map: no mark is looked for"), Piece->HoverLooks() == Looks && Piece->HoverMark() == 0);

		// On a mark: looked for once, the tooltip after half a second of rest.
		Piece->PointerAt(OnFirst, Tip);
		TestTrue(TEXT("the pointer 3 px off a mark: that mark, looked for once; no tooltip yet"), Piece->HoverMark() == 70 && Piece->HoverLooks() == Looks + 1 && Piece->TipMark() == 0);
		Frame(Piece, Clock);
		Piece->PointerAt(OnFirst, Tip + 0.3);
		TestTrue(TEXT("resting, nothing moved: not looked for again; no tooltip before half a second"), Piece->HoverLooks() == Looks + 1 && Piece->TipMark() == 0 && Piece->GetOpenTip().IsEmpty());
		Frame(Piece, Clock);
		Piece->PointerAt(OnFirst, Tip + 0.6);
		TestTrue(FString::Printf(TEXT("after half a second: the tooltip with the object's name ('%s')"), *Piece->GetOpenTip()), Piece->TipMark() == 70 && Piece->GetOpenTip() == ACERetailObjectNames::Name(First)
			&& Piece->GetOpenTip() == TEXT("Creature 70") && Piece->HoverLooks() == Looks + 1);
		// The same text the target window shows for the object when it is selected.
		{
			FPersonalUITargetSelection Selection;
			Selection.bValid = true;
			Selection.Guid = 70;
			Selection.Name = ACERetailObjectNames::Name(First);
			PersonalUITargetBar::SetSelectionForTests(Selection);
			TestEqual(TEXT("the tooltip's text is the target window's name for it"), Piece->GetOpenTip(), PersonalUITargetBar::Selection().Name);
			PersonalUITargetBar::SetSelectionForTests(TOptional<FPersonalUITargetSelection>());
		}
		// The mark moves under the resting pointer and stays within six pixels: the tooltip stays.
		F.SetObjects({Creature(70, 32.0, 0.0), Second});
		Frame(Piece, Clock);
		Piece->PointerAt(OnFirst, Tip += 1.0);
		TestTrue(TEXT("the mark moved 2 m under the resting pointer: looked for again, the tooltip stays"), Piece->HoverLooks() == Looks + 2 && Piece->HoverMark() == 70 && Piece->TipMark() == 70);
		// It moves out from under the pointer: the tooltip goes away.
		F.SetObjects({Creature(70, 60.0, 0.0), Second});
		Frame(Piece, Clock);
		Piece->PointerAt(OnFirst, Tip += 0.1);
		TestTrue(TEXT("the mark moved out from under the pointer: no mark, the tooltip is gone"), Piece->HoverMark() == 0 && Piece->TipMark() == 0 && Piece->GetOpenTip().IsEmpty());

		// After a click that selects the object: at once, and it stays while the pointer is on the mark.
		Piece->PointerAt(OnSecond, Tip += 0.1);
		TestTrue(TEXT("on another mark: no tooltip at once"), Piece->HoverMark() == 71 && Piece->TipMark() == 0);
		F.Selected.Reset();
		TestEqual(TEXT("a click on the mark takes it"), Piece->ClickAt(OnSecond, false), 71);
		Piece->PointerAt(OnSecond, Tip += 0.01);
		TestTrue(TEXT("after the click that selects it the tooltip shows at once"), F.Selected == TArray<FString>({TEXT("select 71")}) && Piece->TipMark() == 71 && Piece->GetOpenTip() == TEXT("Creature 71"));
		for (int32 I = 0; I < 20; ++I)
		{
			Frame(Piece, Clock);
			Piece->PointerAt(OnSecond, Tip += 0.5);
		}
		TestTrue(TEXT("it stays while the pointer is on the mark"), Piece->TipMark() == 71);
		// The pointer leaves the mark, and the piece.
		Piece->PointerAt(OnSecond + FVector2D(20.0, 0.0), Tip += 0.1);
		TestTrue(TEXT("the pointer leaves the mark: the tooltip is gone"), Piece->HoverMark() == 0 && Piece->TipMark() == 0 && Piece->GetOpenTip().IsEmpty());
		Piece->PointerAt(OnSecond, Tip += 0.1);
		Piece->PointerAt(OnSecond, Tip += 0.6);
		TestTrue(TEXT("back on it: after half a second again (the click is past)"), Piece->TipMark() == 71);
		Piece->PointerAt(TOptional<FVector2D>(), Tip += 0.1);
		TestTrue(TEXT("the pointer leaves the piece: the tooltip is gone"), Piece->TipMark() == 0 && Piece->GetOpenTip().IsEmpty());

		// None while the piece is moved, while it is sized, or while its input is open.
		const auto Rest = [&]
		{
			Piece->PointerAt(OnSecond, Tip += 0.1);
			Piece->PointerAt(OnSecond, Tip += 0.6);
			return Piece->TipMark();
		};
		TestEqual(TEXT("resting on the mark again: its tooltip"), Rest(), 71);
		const int32 Before = Piece->HoverLooks();
		Piece->SetMovingForTests(true);
		Piece->PointerAt(OnSecond, Tip += 0.1);
		TestTrue(TEXT("while the piece is moved: the tooltip goes away"), Piece->TipMark() == 0 && Piece->HoverMark() == 0 && Piece->GetOpenTip().IsEmpty());
		TestTrue(TEXT("and none comes, and no mark is looked for"), Rest() == 0 && Piece->HoverLooks() == Before);
		Piece->SetMovingForTests(TOptional<bool>());
		TestEqual(TEXT("the move over: its tooltip again"), Rest(), 71);
		Piece->OpenInput();
		Piece->PointerAt(OnSecond, Tip += 0.1);
		TestTrue(TEXT("while the input is open: no tooltip"), Piece->TipMark() == 0 && Rest() == 0);
		Piece->CancelInput();
		TestEqual(TEXT("the input closed: its tooltip again"), Rest(), 71);
		{
			// A real press on the ring's band while it can be sized: the piece is being sized until the release.
			D.Options.bUiLocked = false;
			FChatScene Scene(DeskRoot(), FIntPoint(1600, 1200), false);
			Scene.Paint();
			Piece = F.Piece();
			Frame(Piece, Clock);
			const FIntPoint Band = D.Rect(Id).Min + FIntPoint(FMath::FloorToInt32(OnRing(*Piece, 90.0, -7.0).X), FMath::FloorToInt32(OnRing(*Piece, 90.0, -7.0).Y));
			Scene.Press(Band);
			TestTrue(TEXT("while the ring is sized: no tooltip"), Rest() == 0 && Piece->HoverMark() == 0);
			Scene.Release(Band);
			D.Options = FPersonalUIDeskOptions();
			Frame(Piece, Clock);
			TestEqual(TEXT("the sizing over: its tooltip again"), Rest(), 71);
			Piece->PointerAt(TOptional<FVector2D>(), Tip += 0.1);
		}

		// A mark of an object that is gone is not picked (its mark stays until the next look at the list).
		Piece->PointerAt(OnSecond, Tip += 0.1);
		TestEqual(TEXT("on the mark"), Piece->HoverMark(), 71);
		const int32 Lists = Piece->ListBuilds();
		F.SetObjects({Creature(70, 60.0, 0.0)});
		Frame(Piece, Clock);
		TestTrue(TEXT("the object is gone; its mark is still listed"), Piece->ListBuilds() == Lists && Piece->GetMarks().ContainsByPredicate([](const SPersonalUICompass::FMark& M) { return M.Object.Guid == 71 && M.bGone; }));
		Piece->PointerAt(OnSecond, Tip += 0.1);
		TestTrue(TEXT("the pointer on a gone object's mark: no mark, no tooltip"), Piece->HoverMark() == 0 && Piece->TipMark() == 0);
		F.Selected.Reset();
		TestTrue(TEXT("a click there picks nothing"), Piece->ClickAt(OnSecond, false) == 0 && F.Selected.IsEmpty());
		Piece->PointerAt(TOptional<FVector2D>(), Tip += 0.1);

		// The cost: a resting pointer over moving marks looks once a frame; elsewhere never.
		TArray<FACEWorldObject> Many;
		for (int32 I = 0; I < 100; ++I)
		{
			Many.Add(Creature(300 + I, -140.0 + 2.8 * I, 60.0 * FMath::Sin(I * 0.7)));
		}
		F.SetObjects(Many);
		Frame(Piece, Clock += 1.0);
		const int32 Start = Piece->HoverLooks();
		constexpr int32 Frames = 120;
		double OnSeconds = 0.0, OffSeconds = 0.0;
		for (int32 I = 1; I <= Frames; ++I)
		{
			PersonalUIWorld::SetPlayerForTests(Holtburg(0.0, FVector(-0.25 * I, 0.05 * I, 0.0)));
			Frame(Piece, Clock += 1.0 / 60.0);
			const double T = FPlatformTime::Seconds();
			Piece->PointerAt(OnMap(10.0, 10.0), Tip += 1.0 / 60.0);
			OnSeconds += FPlatformTime::Seconds() - T;
		}
		const int32 Resting = Piece->HoverLooks() - Start;
		for (int32 I = 1; I <= Frames; ++I)
		{
			PersonalUIWorld::SetPlayerForTests(Holtburg(0.0, FVector(-0.25 * (Frames + I), 0.05 * (Frames + I), 0.0)));
			Frame(Piece, Clock += 1.0 / 60.0);
			const double T = FPlatformTime::Seconds();
			Piece->PointerAt(TOptional<FVector2D>(), Tip += 1.0 / 60.0);
			OffSeconds += FPlatformTime::Seconds() - T;
		}
		AddInfo(FString::Printf(TEXT("Compass, %d frames running with 100 objects listed: the pointer resting on the round map, the mark under it looked for %d times, %.2f us a frame; the pointer elsewhere, %d times, %.2f us a frame"),
			Frames, Resting, OnSeconds * 1e6 / Frames, Piece->HoverLooks() - Start - Resting, OffSeconds * 1e6 / Frames));
		TestTrue(TEXT("a resting pointer over moving marks: looked for once a frame at most"), Resting > 0 && Resting <= Frames);
		TestEqual(TEXT("the pointer elsewhere while the marks move: never"), Piece->HoverLooks() - Start - Resting, 0);
		PersonalUIWorld::SetPlayerForTests(Holtburg());
	}
	return true;
}

/**
 * Map fixes (2026-12-04): with the Map page's Fill Walkable Areas on, the Compass's dungeon map shades the floors; off, outlines only.
 * With the UIInteractions setup (the DAT files), the piece painted into an element list without the renderer.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassFloorsTest, "ACE.Personal.UI.Compass.Floors",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassFloorsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	using PersonalUIWorld::EShow;
	FChatWorld W(TEXT("PersonalUICompassFloors"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	PersonalUIHud::SetCharacterForTests(TEXT("test/floors"));
	PersonalUIWorld::ResetForTests();
	Compass::ResetForTests();
	ON_SCOPE_EXIT
	{
		PersonalUIWorld::SetShow(EShow::FillWalkableAreas, false, TEXT("test"));
		PersonalUIWindows::CloseAll();
		PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
		PersonalUIWorld::ResetForTests();
		Compass::ResetForTests();
		PersonalUIHud::SetCharacterForTests(FString());
		FPersonalUIMapSource::Get().Shutdown();
	};
	PersonalUIScale::SetTestStep(100);
	PersonalUIWindows::Desk().SetScreen(FIntPoint(1600, 1200), 100);
	PersonalUIWorld::SetShow(EShow::FillWalkableAreas, false, TEXT("test"));
	PersonalUIWorld::SetPlayerForTests(Dungeon());
	Compass::SetZoomMeters(150.0, nullptr);
	Compass::Sync();
	const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(Compass::WindowId);
	const TSharedPtr<SPersonalUICompass> Piece = Window ? SPersonalUICompass::FindIn(Window->GetContent()) : nullptr;
	if (!TestTrue(TEXT("the Compass is on the desk"), Piece.IsValid()))
	{
		return false;
	}
	FChatScene Scene(DeskRoot(), FIntPoint(1600, 1200), false);
	FPersonalUIMapSource& Source = FPersonalUIMapSource::Get();
	bool bReady = false;
	for (const double Start = FPlatformTime::Seconds(); FPlatformTime::Seconds() - Start < 180.0 && !bReady;)
	{
		OnePass(Scene);
		Source.Tick();
		bReady = Source.Dungeon().IsComplete();
		if (!bReady)
		{
			FPlatformProcess::Sleep(0.002f);
		}
	}
	if (!TestTrue(TEXT("indoors: the dungeon's outline loads"), bReady && Piece->IsDungeonMode()))
	{
		return false;
	}
	const auto Triangles = [&](FPersonalUIMapPainter::EBatch Kind)
	{
		int32 N = 0;
		for (const FPersonalUIMapPainter::FBatch& Batch : Piece->GetPainter().Batches())
		{
			N += Batch.Kind == Kind ? Batch.Indices.Num() / 3 : 0;
		}
		return N;
	};
	OnePass(Scene);
	OnePass(Scene);
	TestTrue(TEXT("Fill Walkable Areas is off by default: outlines only"), !PersonalUIWorld::Show(EShow::FillWalkableAreas) && Triangles(FPersonalUIMapPainter::EBatch::Lines) > 0
		&& Triangles(FPersonalUIMapPainter::EBatch::Fill) == 0);
	const int32 Builds = Piece->GetPainter().Builds();
	PersonalUIWorld::SetShow(EShow::FillWalkableAreas, true, TEXT("test"));
	OnePass(Scene);
	const int32 Filled = Triangles(FPersonalUIMapPainter::EBatch::Fill);
	TestTrue(FString::Printf(TEXT("on: the floors are shaded on the next frame (%d floor triangles)"), Filled), Filled > 0 && Piece->GetPainter().Builds() > Builds);
	for (int32 I = 0; I < 10; ++I)
	{
		OnePass(Scene);
	}
	TestTrue(TEXT("and the picture is not made again on the frames after"), Piece->GetPainter().Builds() <= Builds + 2 && Triangles(FPersonalUIMapPainter::EBatch::Fill) == Filled);
	AddInfo(FString::Printf(TEXT("Compass in dungeon 0143 at 150 m across: %d outline triangles, %d floor triangles with Fill Walkable Areas on"), Triangles(FPersonalUIMapPainter::EBatch::Lines), Filled));
	PersonalUIWorld::SetShow(EShow::FillWalkableAreas, false, TEXT("test"));
	OnePass(Scene);
	TestTrue(TEXT("off again: outlines only, on the next frame"), Triangles(FPersonalUIMapPainter::EBatch::Fill) == 0 && Triangles(FPersonalUIMapPainter::EBatch::Lines) > 0);
	// Outdoors the option changes nothing.
	PersonalUIWorld::SetShow(EShow::FillWalkableAreas, true, TEXT("test"));
	PersonalUIWorld::SetPlayerForTests(Holtburg());
	OnePass(Scene);
	OnePass(Scene);
	TestTrue(TEXT("outdoors: no floors"), !Piece->IsDungeonMode() && Triangles(FPersonalUIMapPainter::EBatch::Fill) == 0);
	return true;
}

namespace PersonalUICompassTests
{
	const FSlateColorBrush& Ground()
	{
		static const FSlateColorBrush Brush(FLinearColor(FColor(0x30, 0x30, 0x34)));
		return Brush;
	}

	/** Renders until the round map is there: the far view and no tile on its way, or the dungeon complete. */
	FPicture RenderCompass(const TSharedRef<SWidget>& Root, FIntPoint Screen, bool bDungeon, bool& bOutReady)
	{
		FPersonalUIMapSource& Source = FPersonalUIMapSource::Get();
		const double Start = FPlatformTime::Seconds();
		bOutReady = false;
		while (FPlatformTime::Seconds() - Start < 180.0)
		{
			Render(Root, Screen);
			Source.Tick();
			bOutReady = bDungeon ? Source.Dungeon().IsComplete() : (Source.FarTexture() != nullptr && !Source.IsLoading(SPersonalUICompass::ViewName()));
			if (bOutReady)
			{
				break;
			}
			FPlatformProcess::Sleep(0.005f);
		}
		Render(Root, Screen);
		return Render(Root, Screen);
	}
}

/**
 * The pictures of map build 3, with the character at a fixed place (Holtburg), test objects and a destination. At every step: the
 * Compass at 340. At 100%: at 248 and 500, turned 45 degrees, indoors, with the input open, with no destination, and on arrival.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassPicturesTest, "ACE.Personal.UI.Compass.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FChatWorld W(TEXT("PersonalUICompassPictures"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	PersonalUIHud::SetCharacterForTests(TEXT("test/pictures"));
	Dest::ResetForTests();
	PersonalUIWorld::ResetForTests();
	Compass::ResetForTests();
	Compass::SetUiLockForTests(true);
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	ON_SCOPE_EXIT
	{
		PersonalUIWindows::CloseAll();
		Dest::ResetForTests();
		PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
		PersonalUIWorld::ResetForTests();
		Compass::ResetForTests();
		PersonalUIHud::SetCharacterForTests(FString());
		FPersonalUIMapSource::Get().Shutdown();
	};
	const FACEPosition Here = Holtburg(20.0);
	const FVector2D HereMap = ACEWaypoint::Coordinates(Here);
	// The test objects: creatures, a player, a portal, a fellow and the fellowship's leader, one high above, one selected.
	Compass::FTestWorld World;
	World.World.Self = Self;
	{
		FACEWorldObject Me;
		Me.Guid = Self;
		Me.bIsPlayer = true;
		Me.bHasPosition = true;
		Me.Position = Here;
		World.Objects.Add(Me);
		World.Objects.Add(Creature(10, 30.0, 20.0));
		World.Objects.Add(Creature(11, 38.0, 26.0));
		World.Objects.Add(Creature(12, -45.0, 60.0, 9.0));
		World.Objects.Add(Creature(13, -70.0, -30.0));
		FACEWorldObject Other = Creature(14, 15.0, -50.0);
		Other.bIsPlayer = true;
		Other.ItemType = 0;
		Other.ObjectDescriptionFlags = 0;
		World.Objects.Add(Other);
		FACEWorldObject Portal;
		Portal.Guid = 15;
		Portal.ItemType = ACEItemType::Portal;
		Portal.RadarBehavior = ACERadarBehavior::ShowAlways;
		Portal.ObjectDescriptionFlags = ACEObjectDescFlag::Portal;
		Portal.bHasPosition = true;
		Portal.Position = Holtburg(0.0, FVector(80.0, -60.0, 0.0));
		World.Objects.Add(Portal);
		FACEWorldObject Fellow = Other;
		Fellow.Guid = 16;
		Fellow.Position = Holtburg(0.0, FVector(-20.0, 15.0, 0.0));
		World.Objects.Add(Fellow);
		FACEWorldObject Leader = Other;
		Leader.Guid = 17;
		Leader.Position = Holtburg(0.0, FVector(-28.0, 22.0, 0.0));
		World.Objects.Add(Leader);
		World.World.Fellowship.bValid = true;
		World.World.Fellowship.LeaderGuid = 17;
		FACEFellowshipMember A, B;
		A.Guid = 16;
		B.Guid = 17;
		World.World.Fellowship.Members = {A, B};
		World.World.Selected = 11;
	}
	Compass::SetWorldForTests(World);
	const FString Out = PictureDir() / TEXT("Compass");
	TArray<FString> Made;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(700.f, Step), Css(760.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SBackdrop)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		PersonalUIWorld::SetPlayerForTests(Here);
		Compass::SetRotating(false, TEXT("test"));
		Compass::SetRingCss(340.0, nullptr);
		Compass::SetZoomMeters(300.0, nullptr);
		Dest::Set(HereMap + FVector2D(90.0, 70.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
		PersonalUIWindows::CloseAll();
		Compass::Sync();
		const FString Id = Compass::WindowId;
		const auto Shot = [&](const TCHAR* Name, bool bDungeon = false)
		{
			D.MoveTo(Id, FIntPoint(Css(40.f, Step), Css(40.f, Step)));
			bool bReady = false;
			const FPicture Picture = RenderCompass(Root, Screen, bDungeon, bReady);
			TestTrue(FString::Printf(TEXT("%s %s: the round map is loaded"), *At, Name), bReady);
			const FIntPoint Grow(Css(8.f, Step), Css(8.f, Step));
			const FIntRect Rect(D.Rect(Id).Min - Grow, D.Rect(Id).Max + Grow);
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, Rect));
			Made.Add(FString::Printf(TEXT("%d/%s"), Step, Name));
			return Picture;
		};
		const FPicture Picture = Shot(TEXT("Compass_340"));
		const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(Id);
		const TSharedPtr<SPersonalUICompass> Piece = Window ? SPersonalUICompass::FindIn(Window->GetContent()) : nullptr;
		if (!TestTrue(At + TEXT(": the Compass shows"), Piece.IsValid()))
		{
			continue;
		}
		TestTrue(At + TEXT(": its size is the ring's 340 and its plates"), D.Rect(Id).Size() == Compass::SizePx(340.0, Step));
		{
			// Drawn as the mock-up: the gold band, the map inside it and not outside it, the backdrop in the square's corner, the plates.
			const Compass::FLayout& L = Piece->GetLayout();
			const FIntPoint Origin = D.Rect(Id).Min;
			const auto AtPx = [&](FVector2D P) { return Picture.At(Origin.X + FMath::FloorToInt32(P.X), Origin.Y + FMath::FloorToInt32(P.Y)); };
			// Compass bezel: the face 8 in, between two graduations (its stop there 177 146 90).
			const FColor Band = AtPx(OnRing(*Piece, 62.5, -double(Css(8.f, Step))));
			TestTrue(FString::Printf(TEXT("%s: the ring's gold band (%d %d %d)"), *At, Band.R, Band.G, Band.B), FMath::Abs(int32(Band.R) - 177) <= 14 && FMath::Abs(int32(Band.G) - 146) <= 14 && FMath::Abs(int32(Band.B) - 90) <= 14);
			const FColor Corner = AtPx(L.Center + FVector2D(1.0, 1.0) * (L.RingRadius * 0.9));
			const FColor Backdrop = Picture.At(Screen.X - 4, Screen.Y - 4);
			const auto IsBackdrop = [](FColor C) { return C == FColor(0x4a, 0x6a, 0x5a, C.A) || C == FColor(0x8a, 0x9a, 0xa8, C.A) || C == FColor(0x6a, 0x50, 0x40, C.A); };
			TestTrue(At + TEXT(": outside the ring the piece draws nothing (no ground of its own; the round mask holds)"), IsBackdrop(Corner) && IsBackdrop(Backdrop));
			// The round map inside the band at eight directions: land or sea, not the backdrop.
			int32 Mapped = 0;
			for (int32 I = 0; I < 8; ++I)
			{
				Mapped += IsBackdrop(AtPx(OnRing(*Piece, 45.0 * I + 20.0, -double(Css(22.f, Step))))) ? 0 : 1;
			}
			TestEqual(At + TEXT(": the round map reaches the band all around"), Mapped, 8);
			const FColor Plate = AtPx(FVector2D(L.Plate[0].Min) + FVector2D(Css(5.f, Step), Css(5.f, Step)));
			TestTrue(At + TEXT(": the plates' dark ground"), Plate.R < 12 && Plate.G < 12 && Plate.B < 12);
			const FColor Line = AtPx(FVector2D(L.Plate[0].Min.X + L.Plate[0].Width() / 2, L.Plate[0].Min.Y));
			TestTrue(FString::Printf(TEXT("%s: the plates' thin line (%d %d %d)"), *At, Line.R, Line.G, Line.B), FMath::Abs(int32(Line.R) - 0x90) <= 22 && FMath::Abs(int32(Line.G) - 0x78) <= 22 && FMath::Abs(int32(Line.B) - 0x54) <= 22);
		}
		// Compass bezel: the graduations north up and turned 30 degrees with the character. The darkest red of the 3 by 3
		// pixels at a screen bearing, this many css px in from the ring's outer radius: a long mark's middle is 5.6 in.
		const auto Darkest = [&](const FPicture& P, double Deg, double InCss)
		{
			const FVector2D Px = FVector2D(D.Rect(Id).Min) + OnRing(*Piece, Deg, -InCss * Step / 100.0);
			int32 Min = 255;
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 X = -1; X <= 1; ++X)
				{
					Min = FMath::Min(Min, int32(P.At(FMath::FloorToInt32(Px.X) + X, FMath::FloorToInt32(Px.Y) + Y).R));
				}
			}
			return Min;
		};
		const auto CheckTurned = [&](const FString& Name, const FPicture& Up)
		{
			TestTrue(FString::Printf(TEXT("%s %s north up: the NE mark is dark (%d), the face beside it gold (%d)"), *At, *Name, Darkest(Up, 45.0, 5.6), Darkest(Up, 47.5, 5.6)),
				Darkest(Up, 45.0, 5.6) < 100 && Darkest(Up, 47.5, 5.6) > 120);
			PersonalUIWorld::SetPlayerForTests(Holtburg(30.0));
			Compass::SetRotating(true, TEXT("test"));
			const FPicture Turned = Shot(*(Name + TEXT("_Turned30")));
			TestTrue(FString::Printf(TEXT("%s %s turned 30: the NE mark turned to 15 on screen (%d), the face at 47.5 gold (%d)"), *At, *Name, Darkest(Turned, 15.0, 5.6), Darkest(Turned, 47.5, 5.6)),
				Darkest(Turned, 15.0, 5.6) < 100 && Darkest(Turned, 47.5, 5.6) > 120);
			Compass::SetRotating(false, TEXT("test"));
			PersonalUIWorld::SetPlayerForTests(Here);
		};
		CheckTurned(TEXT("Compass_340"), Picture);
		if (Step == 100)
		{
			for (const double Ring : {248.0, 500.0})
			{
				Compass::SetRingCss(Ring, nullptr);
				const FString Name = Ring < 300.0 ? TEXT("Compass_248") : TEXT("Compass_500");
				CheckTurned(Name, Shot(*Name));
				TestTrue(FString::Printf(TEXT("at %.0f the piece is %d by %d"), Ring, D.Rect(Id).Width(), D.Rect(Id).Height()), D.Rect(Id).Size() == FIntPoint(int32(Ring) + 24, int32(Ring) + 112));
			}
			Compass::SetRingCss(340.0, nullptr);
			// Turned 45 degrees.
			PersonalUIWorld::SetPlayerForTests(Holtburg(45.0));
			Compass::SetRotating(true, TEXT("test"));
			Shot(TEXT("Compass_340_Turned45"));
			Compass::SetRotating(false, TEXT("test"));
			PersonalUIWorld::SetPlayerForTests(Here);
			// With the input open.
			Piece->OpenInput();
			Shot(TEXT("Compass_340_Input"));
			Piece->CancelInput();
			// With no destination.
			Dest::Clear(TEXT("test"));
			Shot(TEXT("Compass_340_NoDestination"));
			// On arrival.
			Dest::Set(HereMap + FVector2D(1.0, 1.5) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
			Shot(TEXT("Compass_340_Arrival"));
			// Indoors: the dungeon the map tests use, its own objects around the character.
			Compass::FTestWorld Indoors = World;
			for (FACEWorldObject& O : Indoors.Objects)
			{
				const FVector Off = O.Position.Location - Holtburg().Location;
				O.Position = Dungeon();
				O.Position.Location += Off * 0.25;
			}
			Compass::SetWorldForTests(Indoors);
			FACEPosition Inside = Dungeon();
			PersonalUIWorld::SetPlayerForTests(Inside);
			Compass::SetZoomMeters(150.0, nullptr);
			Dest::Set(ACEWaypoint::Coordinates(Inside) + FVector2D(0.12, 0.08), FString(), 0x01430000u, TEXT("test"));
			const FPicture Dark = Shot(TEXT("Compass_340_Dungeon"), true);
			TestTrue(TEXT("indoors: the dungeon's outline"), Piece->IsDungeonMode() && Piece->PlateText(0) == TEXT("Dungeon"));
			// Map fixes: Fill Walkable Areas on, the floors shaded as the Map page's.
			const auto Shaded = [&](const FPicture& Picture)
			{
				const FColor Fill = FPersonalUIMapPainter::FillColor(true);
				const FIntRect Map(D.Rect(Id).Min + Piece->GetLayout().Map.Min, D.Rect(Id).Min + Piece->GetLayout().Map.Max);
				int32 N = 0;
				for (int32 Y = Map.Min.Y; Y < Map.Max.Y; ++Y)
				{
					for (int32 X = Map.Min.X; X < Map.Max.X; ++X)
					{
						const FColor C = Picture.At(X, Y);
						N += FMath::Abs(int32(C.R) - Fill.R) <= 3 && FMath::Abs(int32(C.G) - Fill.G) <= 3 && FMath::Abs(int32(C.B) - Fill.B) <= 3 ? 1 : 0;
					}
				}
				return N;
			};
			PersonalUIWorld::SetShow(PersonalUIWorld::EShow::FillWalkableAreas, true, TEXT("test"));
			const FPicture Filled = Shot(TEXT("Compass_340_Dungeon_Filled"), true);
			TestTrue(FString::Printf(TEXT("Fill Walkable Areas on: the floors are shaded (%d pixels; %d with it off)"), Shaded(Filled), Shaded(Dark)), Shaded(Filled) > 300 && Shaded(Dark) == 0);
			PersonalUIWorld::SetShow(PersonalUIWorld::EShow::FillWalkableAreas, false, TEXT("test"));
			// Map fixes: indoors with a destination outdoors, the arrow not available, no distance and no mark.
			Dest::Set(ACEWaypoint::Coordinates(Inside) + FVector2D(0.12, 0.08), FString(), 0, TEXT("test"));
			Shot(TEXT("Compass_340_Dungeon_OutdoorDestination"), true);
			TestTrue(TEXT("indoors, a destination outdoors: the arrow not available, no distance, no mark"), Piece->GetArrow() == Compass::EArrow::NotAvailable && Piece->DistanceText().IsEmpty()
				&& !Piece->IsDestinationDrawn() && !Piece->PlateText(1).IsEmpty());
			Compass::SetWorldForTests(World);
			Compass::SetZoomMeters(300.0, nullptr);
			// Map fixes: a mark's tooltip, the pointer resting on the creature northeast of the character.
			PersonalUIWorld::SetPlayerForTests(Here);
			Dest::Set(HereMap + FVector2D(90.0, 70.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
			{
				bool bOutdoors = false;
				RenderCompass(Root, Screen, false, bOutdoors);
				const SPersonalUICompass::FMark* Mark = Piece->GetMarks().FindByPredicate([](const SPersonalUICompass::FMark& M) { return M.Object.Guid == 10; });
				if (TestNotNull(TEXT("the creature's mark"), Mark))
				{
					const FVector2D On = FVector2D(Piece->GetLayout().Map.Min) + Mark->Px;
					PersonalUITipPlace::SetCursorReachForTests(FVector2D(15.0, 28.0));
					// The pointer for the piece's own tick (Slate has none here), and its place on the screen for the tooltip's.
					Piece->SetPointerForTests(On, FVector2D(D.Rect(Id).Min) + On);
					Piece->PointerAt(On, 100.0);
					Piece->PointerAt(On, 101.0);
					TestTrue(TEXT("the tooltip is open on the mark"), Piece->TipMark() == 10 && Piece->GetOpenTip() == TEXT("Creature 10"));
					Shot(TEXT("Compass_340_Tooltip"));
					TestTrue(TEXT("and stays through the frames drawn"), Piece->TipMark() == 10);
					Piece->SetPointerForTests(TOptional<FVector2D>());
					Piece->PointerAt(TOptional<FVector2D>(), 102.0);
					PersonalUITipPlace::SetCursorReachForTests(TOptional<FVector2D>());
				}
			}
			// The terrain layer, with the world's data from the bake and the Compass's options at first (both on), north up:
			// Holtburg at 300 m (lines, no red), the coast at 14.0N 82.8W at 150, 400 and 1,000 m (red and lines).
			if (const PersonalUITerrain::FDataPtr TerrainData = PersonalUITerrainTestData::World())
			{
				PersonalUITerrain::SetDataForTests(TerrainData);
				PersonalUITerrain::ResetOptionsForTests();
				const auto TerrainShot = [&](const TCHAR* Name, const FACEPosition& At, double Meters, int32 Step, bool bWantRed)
				{
					PersonalUIWorld::SetPlayerForTests(At);
					Dest::Clear(TEXT("test"));
					Compass::SetZoomMeters(Meters, nullptr);
					bool bOutdoors = false;
					RenderCompass(Root, Screen, false, bOutdoors);
					const_cast<FPersonalUITerrainLayer&>(Piece->GetTerrain()).WaitForTests();
					Shot(Name);
					const FPersonalUITerrainLayer& Layer = Piece->GetTerrain();
					// The layer's texels inside the disc: red (with or without a line over it) and lines alone.
					TArray<FColor> Pixels;
					PersonalUITerrain::MakePixels(*TerrainData, Layer.MadeFor(), Pixels);
					const FVector2D Middle = ACEWaypoint::Coordinates(At);
					const double Radius = 0.5 * Meters * PersonalUIMap::UnitsPerMeter();
					const FIntPoint Texels = Layer.MadeFor().Texels;
					const FBox2D Box = Layer.MadeFor().Box;
					int32 Red = 0, Lines = 0;
					for (int32 Y = 0; Y < Texels.Y; ++Y)
					{
						for (int32 X = 0; X < Texels.X; ++X)
						{
							const FColor C = Pixels[Y * Texels.X + X];
							const FVector2D Map(Box.Min.X + (X + .5) / Texels.X * Box.GetSize().X, Box.Max.Y - (Y + .5) / Texels.Y * Box.GetSize().Y);
							if (C.A == 0 || FVector2D::Distance(Map, Middle) > Radius)
							{
								continue;
							}
							(C.R > 150 && C.G < 110 ? Red : Lines) += 1;
						}
					}
					TestTrue(FString::Printf(TEXT("%s: the layer is drawn, %d m lines"), Name, Step), Layer.Texture() != nullptr && Layer.MadeFor().Step == Step && Piece->GetPainter().Batches().Last().Kind == FPersonalUIMapPainter::EBatch::Terrain);
					TestTrue(FString::Printf(TEXT("%s: %s red, lines (%d red, %d line texels in the disc)"), Name, bWantRed ? TEXT("some") : TEXT("no"), Red, Lines), (Red > 0) == bWantRed && Lines > 0);
					AddInfo(FString::Printf(TEXT("%s: %d red and %d line texels in the disc; layer %d x %d made in %.1f ms"), Name, Red, Lines, Texels.X, Texels.Y, Layer.LastBuildMs()));
				};
				TerrainShot(TEXT("Compass_Terrain_Holtburg"), PersonalUITerrainTestData::At(PersonalUITerrainTestData::HoltburgNorth, PersonalUITerrainTestData::HoltburgEast), 300.0, 10, false);
				const FACEPosition Coast = PersonalUITerrainTestData::At(PersonalUITerrainTestData::CoastNorth, PersonalUITerrainTestData::CoastEast);
				TerrainShot(TEXT("Compass_Terrain_Coast_150"), Coast, 150.0, 5, true);
				TerrainShot(TEXT("Compass_Terrain_Coast_400"), Coast, 400.0, 10, true);
				TerrainShot(TEXT("Compass_Terrain_Coast_1000"), Coast, 1000.0, 25, true);
				PersonalUITerrain::SetDataForTests(nullptr);
				Compass::SetZoomMeters(300.0, nullptr);
				PersonalUIWorld::SetPlayerForTests(Here);
				Render(Root, Screen);
			}
			else
			{
				AddInfo(TEXT("No terrain data (no DAT files): the terrain pictures are skipped."));
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Compass pictures (%d) in %s: %s"), Made.Num(), *Out, *FString::Join(Made, TEXT(", "))));
	return true;
}
// Automation build 4 (2026-12-07): the two gems on the ring at 248, 340 and 500 (one gem pitch apart, clockwise from Lock Interface
// toward N, on its circle) and their lit states; a press on a gem neither moves nor sizes the Compass.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassAutoGemsTest, "ACE.Personal.UI.Compass.Auto4Gems",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassAutoGemsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	for (const double Ring : {248.0, 340.0, 500.0})
	{
		const Compass::FLayout L = Compass::LayoutForRing(Ring, 100);
		const double Radius = L.RingRadius - double(PersonalUISizes::CssPx(Compass::BandCss, 100)) * 0.5;
		const auto Mid = [](const FIntRect& R) { return FVector2D(R.Min) + FVector2D(R.Size()) * 0.5; };
		const auto Deg = [&L](FVector2D P) { const FVector2D D = P - L.Center; const double A = FMath::RadiansToDegrees(FMath::Atan2(D.X, -D.Y)); return A < 0.0 ? A + 360.0 : A; };
		const FVector2D Lock = Mid(L.LockGem), Remote = Mid(L.RemoteGem), Find = Mid(L.FindGem);
		const FString At = FString::Printf(TEXT("ring %.0f"), Ring);
		TestTrue(At + TEXT(": both on the Lock Interface gem's circle (within 1 px)"), FMath::Abs(FVector2D::Distance(Remote, L.Center) - Radius) <= 1.0 && FMath::Abs(FVector2D::Distance(Find, L.Center) - Radius) <= 1.0
			&& FMath::Abs(FVector2D::Distance(Lock, L.Center) - Radius) <= 1.0);
		const double ArcA = FMath::DegreesToRadians(Deg(Remote) - Deg(Lock)) * Radius, ArcB = FMath::DegreesToRadians(Deg(Find) - Deg(Remote)) * Radius;
		TestTrue(FString::Printf(TEXT("%s: one gem pitch (38) apart along the ring (%.1f, %.1f)"), *At, ArcA, ArcB), FMath::Abs(ArcA - 38.0) <= 1.0 && FMath::Abs(ArcB - 38.0) <= 1.0);
		TestTrue(At + TEXT(": clockwise from Lock Interface toward N: Remote Arrow, then Find Target"), Deg(Lock) < Deg(Remote) && Deg(Remote) < Deg(Find) && Deg(Find) < 360.0);
		// Compass bezel: centered between W and N, Remote Arrow at 315 (within the half pixel a whole-pixel place moves it).
		const double HalfPxDeg = FMath::RadiansToDegrees(0.75 / Radius);
		TestTrue(FString::Printf(TEXT("%s: Remote Arrow at 315 (%.2f), Lock Interface and Find Target one pitch either side (%.2f, %.2f)"), *At, Deg(Remote), Deg(Lock), Deg(Find)),
			FMath::Abs(Deg(Remote) - 315.0) <= HalfPxDeg && FMath::Abs((Deg(Lock) + Deg(Find)) * 0.5 - 315.0) <= HalfPxDeg);
	}
	FFixture Fx(TEXT("Auto4Gems"));
	PersonalUIRemoteArrow::ResetForTests();
	PersonalUIFindTargetWindow::ResetForTests();
	PersonalUIFindTarget::ResetForTests();
	ON_SCOPE_EXIT { PersonalUIRemoteArrow::ResetForTests(); PersonalUIFindTargetWindow::ResetForTests(); PersonalUIFindTarget::ResetForTests(); };
	const TSharedPtr<SPersonalUICompass> Piece = Fx.Piece();
	if (!TestTrue(TEXT("the Compass"), Piece.IsValid()))
	{
		return false;
	}
	TestFalse(TEXT("Remote Arrow not lit (off at first)"), Piece->GetRemoteGem()->IsOn());
	TestFalse(TEXT("Find Target not lit (the window closed)"), Piece->GetFindGem()->IsOn());
	const FIntRect Before = PersonalUIWindows::Desk().Rect(Compass::WindowId);
	const double RingBefore = Compass::RingCss();
	Piece->GetRemoteGem()->Click();
	TestTrue(TEXT("a click: Remote Arrow on, its gem lit"), PersonalUIRemoteArrow::IsOn() && Piece->GetRemoteGem()->IsOn());
	Piece->GetFindGem()->Click();
	TestTrue(TEXT("a click: the window opens, its gem lit"), PersonalUIFindTargetWindow::IsOpen() && Piece->GetFindGem()->IsOn());
	Piece->GetFindGem()->Click();
	TestFalse(TEXT("a second click closes it"), PersonalUIFindTargetWindow::IsOpen());
	Piece->GetRemoteGem()->Click();
	TestFalse(TEXT("a second click: Remote Arrow off"), PersonalUIRemoteArrow::IsOn());
	TestTrue(TEXT("the gems neither move nor size the Compass"), PersonalUIWindows::Desk().Rect(Compass::WindowId) == Before && Compass::RingCss() == RingBefore);
	return true;
}

// Compass bezel (2026-12-09; the inner edge from the long check fixes, 2026-12-10): the band's stops as the plans give them; the graduations (every 5 degrees, longer every 15 and
// at NE, SE, SW and NW, none at N, E, S and W); the three gems centered between W and N at every step and ring size; the graduations
// made again when the view turns and the ring not.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassBezelTest, "ACE.Personal.UI.Compass.Bezel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassBezelTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	// The plan's table, as written there.
	const SPersonalUICompass::FRingStop Plan[] = {
		{-16.75f, FColor(20, 14, 8, 0)}, {-16.25f, FColor(28, 20, 11, 130)}, {-15.75f, FColor(34, 23, 13, 225)}, {-15.25f, FColor(37, 25, 14, 255)},
		{-15.00f, FColor(52, 38, 21, 255)}, {-14.50f, FColor(104, 83, 49, 255)}, {-14.00f, FColor(176, 148, 92, 255)}, {-13.50f, FColor(208, 175, 110, 255)},
		{-13.00f, FColor(204, 170, 105, 255)}, {-12.50f, FColor(198, 165, 102, 255)}, {-12.00f, FColor(195, 162, 100, 255)}, {-11.50f, FColor(192, 160, 99, 255)},
		{-11.00f, FColor(190, 157, 97, 255)}, {-10.50f, FColor(188, 156, 96, 255)}, {-10.00f, FColor(186, 154, 95, 255)}, {-9.50f, FColor(185, 153, 94, 255)}, {-9.00f, FColor(183, 151, 93, 255)},
		{-8.50f, FColor(180, 149, 91, 255)}, {-8.00f, FColor(177, 146, 90, 255)}, {-7.50f, FColor(173, 143, 87, 255)}, {-7.00f, FColor(169, 139, 85, 255)}, {-6.50f, FColor(163, 135, 82, 255)},
		{-6.00f, FColor(158, 130, 79, 255)}, {-5.50f, FColor(152, 125, 76, 255)}, {-5.00f, FColor(147, 121, 73, 255)}, {-4.50f, FColor(142, 117, 71, 255)}, {-4.00f, FColor(137, 113, 68, 255)},
		{-3.50f, FColor(133, 109, 66, 255)}, {-3.00f, FColor(129, 106, 64, 255)}, {-2.75f, FColor(127, 104, 63, 255)}, {-2.50f, FColor(126, 103, 62, 255)}, {-2.25f, FColor(129, 107, 66, 255)},
		{-2.00f, FColor(136, 116, 74, 255)}, {-1.75f, FColor(143, 124, 81, 255)}, {-1.50f, FColor(142, 122, 79, 255)}, {-1.25f, FColor(168, 140, 86, 255)}, {-1.00f, FColor(150, 119, 67, 255)},
		{-0.75f, FColor(120, 92, 49, 255)}, {-0.50f, FColor(82, 61, 33, 255)}, {-0.25f, FColor(45, 32, 18, 255)}, {0.00f, FColor(36, 24, 14, 248)}, {0.25f, FColor(32, 22, 13, 197)},
		{0.50f, FColor(28, 19, 11, 136)}, {0.75f, FColor(23, 16, 9, 68)}, {1.00f, FColor(20, 14, 8, 9)}};
	const TConstArrayView<SPersonalUICompass::FRingStop> Stops = SPersonalUICompass::RingStops();
	bool bSame = Stops.Num() == UE_ARRAY_COUNT(Plan);
	for (int32 I = 0; bSame && I < Stops.Num(); ++I)
	{
		bSame = Stops[I].Css == Plan[I].Css && Stops[I].Color == Plan[I].Color;
	}
	TestTrue(FString::Printf(TEXT("the band's stops are the plan's table (%d stops)"), Stops.Num()), bSame);

	const TConstArrayView<Compass::FGraduation> Marks = Compass::Graduations();
	TestEqual(TEXT("68 graduations: every 5 degrees, none at N, E, S and W"), Marks.Num(), 68);
	int32 Long = 0, Mid = 0, Short = 0;
	bool bRight = true;
	for (const Compass::FGraduation& G : Marks)
	{
		const int32 Deg = FMath::RoundToInt32(G.Deg);
		bRight &= Deg % 5 == 0 && Deg % 90 != 0;
		if (Deg % 45 == 0) { ++Long; bRight &= G.LengthCss == 8.0f && G.WidthCss == 1.8f; }
		else if (Deg % 15 == 0) { ++Mid; bRight &= G.LengthCss == 5.5f && G.WidthCss == 1.4f; }
		else { ++Short; bRight &= G.LengthCss == 3.2f && G.WidthCss == 1.1f; }
	}
	TestTrue(FString::Printf(TEXT("4 long (8.0 by 1.8), %d at every 15 (5.5 by 1.4), %d at every 5 (3.2 by 1.1)"), Mid, Short), bRight && Long == 4 && Mid == 16 && Short == 48);
	TestTrue(TEXT("from 1.6 inside the outer edge, dark #302110"), Compass::GraduationInsetCss == 1.6f && Compass::GraduationDark == FColor(48, 33, 16));

	// The gems at every step and ring size: Remote Arrow at 315, the others one pitch either side along the band's middle.
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		for (const double Ring : {248.0, 340.0, 500.0})
		{
			const Compass::FLayout L = Compass::LayoutForRing(Ring, Step);
			const double Radius = L.RingRadius - double(PersonalUISizes::CssPx(Compass::BandCss, Step)) * 0.5;
			const auto Mid2 = [](const FIntRect& R) { return FVector2D(R.Min) + FVector2D(R.Size()) * 0.5; };
			const auto Deg = [&L](FVector2D P) { const FVector2D D = P - L.Center; const double A = FMath::RadiansToDegrees(FMath::Atan2(D.X, -D.Y)); return A < 0.0 ? A + 360.0 : A; };
			const double Pitch = Compass::GemPitchCss * Step / 100.0;
			const double Tol = FMath::RadiansToDegrees(0.75 / Radius);
			const double Lock = Deg(Mid2(L.LockGem)), Remote = Deg(Mid2(L.RemoteGem)), Find = Deg(Mid2(L.FindGem));
			const double ArcA = FMath::DegreesToRadians(Remote - Lock) * Radius, ArcB = FMath::DegreesToRadians(Find - Remote) * Radius;
			TestTrue(FString::Printf(TEXT("%d%%, ring %.0f: Lock Interface %.2f, Remote Arrow %.2f, Find Target %.2f; %.1f and %.1f px apart (pitch %.1f)"), Step, Ring, Lock, Remote, Find, ArcA, ArcB, Pitch),
				FMath::Abs(Remote - 315.0) <= Tol && FMath::Abs(ArcA - Pitch) <= 1.0 && FMath::Abs(ArcB - Pitch) <= 1.0
				&& FMath::Abs(FVector2D::Distance(Mid2(L.LockGem), L.Center) - Radius) <= 1.0 && FMath::Abs(FVector2D::Distance(Mid2(L.FindGem), L.Center) - Radius) <= 1.0);
		}
	}

	// Turning: the graduations made again with the view, the ring not; north up, a move makes neither again. Their vertices: 8 a mark.
	FFixture F(TEXT("Bezel"));
	const TSharedPtr<SPersonalUICompass> Piece = F.Piece();
	if (!TestTrue(TEXT("the Compass"), Piece.IsValid()))
	{
		return false;
	}
	FChatScene Scene(DeskRoot(), FIntPoint(1600, 1200), false);
	Scene.Paint();
	Scene.Paint();
	TestEqual(TEXT("8 vertices a mark"), Piece->GraduationVertices(), 68 * 8);
	const int32 Rings = Piece->RingBuilds(), Builds = Piece->GraduationBuilds();
	PersonalUIWorld::SetPlayerForTests(Holtburg(30.0, FVector(5.0, 0.0, 0.0)));
	OnePass(Scene);
	TestTrue(TEXT("north up, the character moved and turned: neither made again"), Piece->RingBuilds() == Rings && Piece->GraduationBuilds() == Builds);
	Compass::SetRotating(true, TEXT("test"));
	OnePass(Scene);
	PersonalUIWorld::SetPlayerForTests(Holtburg(120.0, FVector(5.0, 0.0, 0.0)));
	OnePass(Scene);
	OnePass(Scene);
	TestTrue(FString::Printf(TEXT("turning with the character to 30 and 120: the graduations made twice (%d), the ring not (%d)"), Piece->GraduationBuilds() - Builds, Piece->RingBuilds() - Rings),
		Piece->GraduationBuilds() - Builds == 2 && Piece->RingBuilds() == Rings);
	Compass::SetRotating(false, TEXT("test"));
	return true;
}

// Autopack: with Enable Find Target off the Find Target gem is drawn not available and a click opens nothing; Remote Arrow's
// gem works as before. On again, the gem opens the window.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassFindTargetSwitchTest, "ACE.Personal.UI.Compass.FindTargetSwitch",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassFindTargetSwitchTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	FFixture Fx(TEXT("FindTargetSwitch"));
	PersonalUIFeatures::ResetForTests(true);
	PersonalUIRemoteArrow::ResetForTests();
	PersonalUIFindTargetWindow::ResetForTests();
	PersonalUIFindTarget::ResetForTests();
	ON_SCOPE_EXIT { PersonalUIRemoteArrow::ResetForTests(); PersonalUIFindTargetWindow::ResetForTests(); PersonalUIFindTarget::ResetForTests(); PersonalUIFeatures::ResetForTests(false); };
	const TSharedPtr<SPersonalUICompass> Piece = Fx.Piece();
	if (!TestTrue(TEXT("the Compass"), Piece.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("on: both gems available"), (Piece->GetFindGem()->UpdateAllAttributes(), Piece->GetFindGem()->IsEnabled()) && (Piece->GetRemoteGem()->UpdateAllAttributes(), Piece->GetRemoteGem()->IsEnabled()));
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::FindTarget, false, TEXT("test"));
	TestFalse(TEXT("off: the Find Target gem drawn not available"), (Piece->GetFindGem()->UpdateAllAttributes(), Piece->GetFindGem()->IsEnabled()));
	Piece->GetFindGem()->UpdateAllAttributes();
	Piece->GetFindGem()->Click();
	TestFalse(TEXT("off: a click opens nothing"), PersonalUIFindTargetWindow::IsOpen());
	TestTrue(TEXT("off: the Remote Arrow gem available"), (Piece->GetRemoteGem()->UpdateAllAttributes(), Piece->GetRemoteGem()->IsEnabled()));
	Piece->GetRemoteGem()->Click();
	TestTrue(TEXT("off: Remote Arrow turns on from its gem, lit"), PersonalUIRemoteArrow::IsOn() && Piece->GetRemoteGem()->IsOn());
	Piece->GetRemoteGem()->Click();
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::FindTarget, true, TEXT("test"));
	TestTrue(TEXT("on again: available"), (Piece->GetFindGem()->UpdateAllAttributes(), Piece->GetFindGem()->IsEnabled()));
	Piece->GetFindGem()->UpdateAllAttributes();
	Piece->GetFindGem()->Click();
	TestTrue(TEXT("on again: a click opens the window"), PersonalUIFindTargetWindow::IsOpen());
	return true;
}

// Automation build 4: the red x over a detected target's mark, alone where the radar shows no mark, held inside the disc's edge for a
// target outside it, the nearest 16 only; it takes no click.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassAutoCrossTest, "ACE.Personal.UI.Compass.Auto4Cross",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassAutoCrossTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	FFixture Fx(TEXT("Auto4Cross"));
	PersonalUIFindTarget::ResetForTests();
	ON_SCOPE_EXIT { PersonalUIFindTarget::SetWorldForTests({}); PersonalUIFindTarget::ResetForTests(); };
	// Creature 10 shows on the radar (a mark); 11 is an item on the ground (no mark); 12 is 400 m away (outside the disc at 300 m).
	FACEWorldObject Item;
	Item.Guid = 11;
	Item.Name = TEXT("Drudge Charm");
	Item.bHasPosition = true;
	Item.Position = Holtburg(0.0, FVector(-30.0, 20.0, 0.0));
	Fx.SetObjects({Creature(10, 30.0, 20.0), Item, Creature(12, 400.0, 0.0)});
	PersonalUIFindTarget::FTestWorld T;
	const auto Seen = [](int32 Guid, const TCHAR* Name, const FACEPosition& P, double M) { PersonalUIFindTarget::FSeenObject O; O.Guid = Guid; O.Name = Name; O.Position = P; O.Meters = M; return O; };
	T.Set = {Seen(10, TEXT("Drudge Skulker"), Holtburg(0.0, FVector(30.0, 20.0, 0.0)), 36.0), Seen(11, TEXT("Drudge Charm"), Item.Position, 36.1), Seen(12, TEXT("Drudge Prowler"), Holtburg(0.0, FVector(400.0, 0.0, 0.0)), 230.0)};
	PersonalUIFindTarget::SetWorldForTests(T);
	PersonalUIFindTarget::AddName(TEXT("Drudge"), false, TEXT("test"));
	PersonalUIFindTarget::LookNow(TEXT("test"));
	const TSharedPtr<SPersonalUICompass> Piece = Fx.Piece();
	if (!TestTrue(TEXT("the Compass"), Piece.IsValid()))
	{
		return false;
	}
	Frame(Piece, 10.0);
	const TArray<SPersonalUICompass::FCross>& X = Piece->GetCrosses();
	TestEqual(TEXT("three x"), X.Num(), 3);
	const SPersonalUICompass::FMark* Mark = Piece->GetMarks().FindByPredicate([](const SPersonalUICompass::FMark& M) { return M.Object.Guid == 10; });
	const SPersonalUICompass::FCross* Over = X.FindByPredicate([](const SPersonalUICompass::FCross& C) { return C.Guid == 10; });
	TestTrue(TEXT("the creature: over its own mark, centered on it"), Mark && Over && Over->Kind == SPersonalUICompass::ECross::OverMark
		&& Over->Px.Equals(FVector2D(Piece->GetLayout().Map.Min) + FVector2D(FMath::FloorToDouble(Mark->Px.X) + 0.5, FMath::FloorToDouble(Mark->Px.Y) + 0.5), 0.01));
	const SPersonalUICompass::FCross* Alone = X.FindByPredicate([](const SPersonalUICompass::FCross& C) { return C.Guid == 11; });
	TestFalse(TEXT("the item has no mark of its own"), Piece->GetMarks().ContainsByPredicate([](const SPersonalUICompass::FMark& M) { return M.Object.Guid == 11; }));
	TestTrue(TEXT("the item: the x alone at its place"), Alone && Alone->Kind == SPersonalUICompass::ECross::Alone
		&& Alone->Px.Equals(Piece->PixelOf(ACEWaypoint::Coordinates(Item.Position)), 0.01));
	const SPersonalUICompass::FCross* Edge = X.FindByPredicate([](const SPersonalUICompass::FCross& C) { return C.Guid == 12; });
	const double R = Piece->GetLayout().MapRadius - (Compass::CrossEdgeCss + Compass::CrossCss * 0.5);
	TestTrue(TEXT("outside the disc: held 5 css px inside its edge, east (its direction)"), Edge && Edge->Kind == SPersonalUICompass::ECross::AtEdge
		&& FMath::Abs(FVector2D::Distance(Edge->Px, Piece->GetLayout().Center) - R) <= 0.6 && Edge->Px.X > Piece->GetLayout().Center.X && FMath::Abs(Edge->Px.Y - Piece->GetLayout().Center.Y) <= 1.0);
	// The x takes no click: a click on the item's x (no mark there) selects nothing.
	TestEqual(TEXT("the x takes no click"), Piece->ClickAt(Alone ? Alone->Px : FVector2D::ZeroVector, false), 0);
	// The cap of 16.
	TArray<PersonalUIFindTarget::FSeenObject> Many;
	for (int32 I = 0; I < 20; ++I)
	{
		Many.Add(Seen(100 + I, TEXT("Drudge"), Holtburg(0.0, FVector(5.0 + I, 0.0, 0.0)), 5.0 + I));
	}
	T.Set = Many;
	PersonalUIFindTarget::SetWorldForTests(T);
	PersonalUIFindTarget::LookNow(TEXT("test"));
	Frame(Piece, 11.0);
	TestEqual(TEXT("the nearest 16 only"), Piece->GetCrosses().Num(), 16);
	TestTrue(TEXT("the nearest first"), Piece->GetCrosses().Num() == 16 && Piece->GetCrosses()[0].Guid == 100 && Piece->GetCrosses().Last().Guid == 115);
	// Indoors too.
	return true;
}

// Automation build 4: Remote Arrow on and off: what the Compass draws in each; the large arrow's states from the same rules; its first
// place, its place kept per character; the mouse only with the Quick-show key.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassAutoRemoteTest, "ACE.Personal.UI.Compass.Auto4RemoteArrow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassAutoRemoteTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	namespace RA = PersonalUIRemoteArrow;
	FFixture Fx(TEXT("Auto4Remote"));
	// The per-character state through UIHud.json (the fixture's file).
	RA::ResetForTests();
	ON_SCOPE_EXIT { RA::ResetForTests(); };
	// Read from the fixture's file (not memory only).
	RA::ReloadState();
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const TSharedPtr<SPersonalUICompass> Piece = Fx.Piece();
	Dest::Set(ACEWaypoint::Coordinates(Holtburg()) + FVector2D(90.0, 70.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
	Frame(Piece, 1.0);
	TestTrue(TEXT("off: the Compass draws its arrow and distance"), Piece->DrawsDestinationArrow() && !Piece->DistanceText().IsEmpty());
	TestFalse(TEXT("off: no piece"), PersonalUIWindows::IsOpen(RA::WindowId));
	RA::SetOn(true, TEXT("test"));
	TestTrue(TEXT("on: the piece shows"), PersonalUIWindows::IsOpen(RA::WindowId));
	TestFalse(TEXT("on: the Compass draws no arrow and no distance"), Piece->DrawsDestinationArrow());
	TestEqual(TEXT("its size at 100%: 144 by 170"), D.Rect(RA::WindowId).Size(), FIntPoint(144, 170));
	TestEqual(TEXT("its first place: centered across, its top at 12% of the screen"), D.Rect(RA::WindowId).Min, FIntPoint((1600 - 144) / 2, 144));
	const TSharedPtr<SPersonalUIFrameWindow> Frame1 = PersonalUIWindows::Find(RA::WindowId);
	const TSharedPtr<SPersonalUIRemoteArrow> Big = Frame1 ? StaticCastSharedPtr<SPersonalUIRemoteArrow>(Frame1->GetContent()) : nullptr;
	if (!TestTrue(TEXT("its content"), Big.IsValid()))
	{
		return false;
	}
	Big->Update();
	TestTrue(TEXT("the same state, turn and distance as the small arrow"), Big->GetArrow() == Piece->GetArrow() && FMath::IsNearlyEqual(Big->ArrowDeg(), Piece->ArrowDeg(), 1e-6)
		&& Big->DistanceText() == Piece->DistanceText());
	Dest::Clear(TEXT("test"));
	Big->Update();
	TestEqual(TEXT("no destination: nothing drawn"), Big->GetArrow(), Compass::EArrow::None);
	PersonalUIWorld::SetPlayerForTests(Dungeon());
	Dest::Set(ACEWaypoint::Coordinates(Dungeon()) + FVector2D(0.1, 0.1), FString(), 0, TEXT("test"));
	Big->Update();
	TestTrue(TEXT("indoors with an outdoor destination: not available, no distance"), Big->GetArrow() == Compass::EArrow::NotAvailable && Big->DistanceText().IsEmpty());
	PersonalUIWorld::SetPlayerForTests(Holtburg());
	Dest::Set(ACEWaypoint::Coordinates(Holtburg()) + FVector2D(1.0, 1.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
	Big->Update();
	TestEqual(TEXT("after arrival it stays"), Big->GetArrow(), Compass::EArrow::Points);
	// The mouse: never without the key (UI locked or not); with it the frame's catcher takes the press and a drag moves it.
	TestEqual(TEXT("the content never takes the mouse"), Big->GetVisibility(), EVisibility::HitTestInvisible);
	D.Options.bUiLocked = false;
	TestFalse(TEXT("unlocked, no key: not moved"), D.CanManipulate(RA::WindowId));
	D.Options.bUiLocked = true;
	TestFalse(TEXT("locked, no key: not moved"), D.CanManipulate(RA::WindowId));
	TestFalse(TEXT("no key: no thin line"), Big->IsLineShown());
	D.Options.bQuickShow = true;
	TestTrue(TEXT("with the key: it may be moved and shows the thin line"), D.CanManipulate(RA::WindowId) && Big->IsLineShown());
	const FPersonalUIWindowSpec* Spec = D.FindSpec(RA::WindowId);
	TestTrue(TEXT("not sizable, no snapping, an on-screen piece, key only"), Spec && Spec->Resize == EPersonalUIResize::None && !Spec->bSnaps && Spec->bHud && Spec->bKeyOnly);
	D.Options.bQuickShow = false;
	// The place per character.
	D.MoveTo(RA::WindowId, FIntPoint(300, 400));
	PersonalUIWindows::Save();
	PersonalUIHud::SetCharacterForTests(TEXT("test/other"));
	RA::Sync();
	TestFalse(TEXT("another character: off (its own state)"), RA::IsOn() || PersonalUIWindows::IsOpen(RA::WindowId));
	PersonalUIHud::SetCharacterForTests(TEXT("test/compass"));
	RA::Sync();
	TestTrue(TEXT("back: on, at its place"), RA::IsOn() && PersonalUIWindows::IsOpen(RA::WindowId) && FMath::Abs(D.Rect(RA::WindowId).Min.X - 300) <= 1 && FMath::Abs(D.Rect(RA::WindowId).Min.Y - 400) <= 1);
	// The Compass hidden: it stays.
	PersonalUIWorld::SetCompassShown(false, TEXT("test"));
	Compass::Sync();
	RA::Sync();
	TestTrue(TEXT("the Compass hidden: it stays"), PersonalUIWindows::IsOpen(RA::WindowId));
	PersonalUIWorld::SetCompassShown(true, TEXT("test"));
	// The new interface off: hidden.
	FPersonalNewInterface::SetActive(false);
	RA::Sync();
	TestFalse(TEXT("the new interface off: hidden"), PersonalUIWindows::IsOpen(RA::WindowId));
	FPersonalNewInterface::SetActive(true);
	RA::SetOn(false, TEXT("test"));
	TestTrue(TEXT("off: the piece gone, the Compass's arrow back"), !PersonalUIWindows::IsOpen(RA::WindowId) && Piece->DrawsDestinationArrow());
	return true;
}

/**
 * Automation build 4 pictures (AutoBuild4\<step>\): the Find Target window on its three tabs (Detected with rows and with its menu open, Watch
 * List with rows, Options); the Compass at 340 with both gems not lit, with both lit and a red x of each kind, and with Remote Arrow on; the
 * large arrow with its distance, not available, and with the Quick-show key held.
 */
// (gvbz, 2026-12-15) a click on Enter Coordinates with the input open closes it and clears the destination, by the Map page's
// clear gem's code: the lower plate empty, no arrow and no distance on the Compass and on Remote Arrow. With the input closed a click
// opens it; Enter sets what was typed; Escape closes it and keeps the destination.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassEnterClearsTest, "ACE.Personal.UI.Compass.EnterClears",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassEnterClearsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	namespace RA = PersonalUIRemoteArrow;
	FFixture Fx(TEXT("EnterClears"));
	RA::ResetForTests();
	ON_SCOPE_EXIT { RA::ResetForTests(); };
	const TSharedPtr<SPersonalUICompass> Piece = Fx.Piece();
	const FVector2D Where = ACEWaypoint::Coordinates(Holtburg()) + FVector2D(90.0, 70.0) * PersonalUIMap::UnitsPerMeter();
	Dest::Set(Where, FString(), 0, TEXT("test"));
	Frame(Piece, 1.0);
	TestTrue(TEXT("a destination: the arrow and the distance"), Piece->DrawsDestinationArrow() && !Piece->DistanceText().IsEmpty());
	// Escape keeps it.
	Piece->EnterGemClicked();
	TestTrue(TEXT("a click with the input closed opens it"), Piece->IsInputOpen());
	Piece->CancelInput();
	TestTrue(TEXT("Escape closes it and keeps the destination"), !Piece->IsInputOpen() && Dest::Has());
	// A second click clears it.
	Piece->EnterGemClicked();
	Piece->EnterGemClicked();
	Frame(Piece, 2.0);
	TestTrue(TEXT("a click with the input open: closed, the destination cleared"), !Piece->IsInputOpen() && !Dest::Has());
	TestTrue(TEXT("the Compass: no arrow, no distance"), Piece->GetArrow() == Compass::EArrow::None && Piece->DistanceText().IsEmpty());
	// Enter sets what was typed.
	Piece->EnterGemClicked();
	TestTrue(TEXT("Enter sets the destination"), Piece->SubmitInput(TEXT("42.0N, 33.6E")) && !Piece->IsInputOpen() && Dest::Has());
	// Remote Arrow on: cleared there too.
	RA::SetOn(true, TEXT("test"));
	const TSharedPtr<SPersonalUIFrameWindow> Frame1 = PersonalUIWindows::Find(RA::WindowId);
	const TSharedPtr<SPersonalUIRemoteArrow> Big = Frame1 ? StaticCastSharedPtr<SPersonalUIRemoteArrow>(Frame1->GetContent()) : nullptr;
	if (TestTrue(TEXT("Remote Arrow"), Big.IsValid()))
	{
		Dest::Set(Where, FString(), 0, TEXT("test"));
		Big->Update();
		TestTrue(TEXT("Remote Arrow: the arrow and its distance"), Big->GetArrow() != Compass::EArrow::None && !Big->DistanceText().IsEmpty());
		Piece->EnterGemClicked();
		Piece->EnterGemClicked();
		Big->Update();
		TestTrue(TEXT("cleared from the Compass: Remote Arrow shows no arrow and no distance"), Big->GetArrow() == Compass::EArrow::None && Big->DistanceText().IsEmpty());
	}
	RA::SetOn(false, TEXT("test"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassAuto4PicturesTest, "ACE.Personal.UI.Compass.Auto4Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassAuto4PicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	namespace FT = PersonalUIFindTarget;
	namespace FTW = PersonalUIFindTargetWindow;
	namespace RA = PersonalUIRemoteArrow;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	FChatWorld W(TEXT("PersonalUIAuto4Pictures"));
	if (!TestTrue(TEXT("the client, its session, the DAT files and the binder"), W.bOk))
	{
		return false;
	}
	PersonalUIHud::SetCharacterForTests(TEXT("test/pictures"));
	Dest::ResetForTests();
	PersonalUIWorld::ResetForTests();
	Compass::ResetForTests();
	Compass::SetUiLockForTests(true);
	FT::ResetForTests();
	FTW::ResetForTests();
	RA::ResetForTests();
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	ON_SCOPE_EXIT
	{
		FTW::ResetForTests();
		RA::ResetForTests();
		FT::SetWorldForTests({});
		FT::ResetForTests();
		PersonalUIWindows::CloseAll();
		Dest::ResetForTests();
		PersonalUIWorld::SetPlayerForTests(TOptional<FACEPosition>());
		PersonalUIWorld::ResetForTests();
		Compass::ResetForTests();
		PersonalUIHud::SetCharacterForTests(FString());
		FPersonalUIMapSource::Get().Shutdown();
	};
	const FACEPosition Here = Holtburg(20.0);
	const FVector2D HereMap = ACEWaypoint::Coordinates(Here);
	// The Compass's objects: creatures (two watched), an item on the ground (watched, no radar mark), one far east (watched, outside the disc).
	Compass::FTestWorld World;
	World.World.Self = Self;
	{
		FACEWorldObject Me;
		Me.Guid = Self;
		Me.bIsPlayer = true;
		Me.bHasPosition = true;
		Me.Position = Here;
		World.Objects.Add(Me);
		World.Objects.Add(Creature(10, 30.0, 20.0));
		World.Objects.Add(Creature(11, 38.0, 26.0));
		World.Objects.Add(Creature(12, -45.0, 60.0));
		World.Objects.Add(Creature(13, -70.0, -30.0));
		World.Objects.Add(Creature(14, 320.0, -40.0));
	}
	Compass::SetWorldForTests(World);
	FACEPosition ItemAt = Holtburg(0.0, FVector(-30.0, -45.0, 0.0));
	// Find Target's set: the watched ones (with the mock-up's names) and more for the window's list.
	FT::FTestWorld Set;
	const auto Seen = [](int32 Guid, const TCHAR* Name, const FACEPosition& P, double M) { FT::FSeenObject O; O.Guid = Guid; O.Name = Name; O.Position = P; O.Meters = M; return O; };
	Set.Set = {Seen(10, TEXT("Drudge Skulker"), Holtburg(0.0, FVector(30.0, 20.0, 0.0)), 38.0), Seen(11, TEXT("Drudge Skulker"), Holtburg(0.0, FVector(38.0, 26.0, 0.0)), 41.0),
		Seen(20, TEXT("Drudge Prowler"), ItemAt, 57.0), Seen(14, TEXT("Mosswart Shaman"), Holtburg(0.0, FVector(320.0, -40.0, 0.0)), 112.0),
		Seen(21, TEXT("Olthoi Legionary"), Holtburg(0.0, FVector(900.0, 0.0, 0.0)), 164.0), Seen(22, TEXT("Shadow Lieutenant"), Holtburg(0.0, FVector(0.0, 900.0, 0.0)), 203.0),
		Seen(23, TEXT("Drudge Slinker"), Holtburg(0.0, FVector(-900.0, 0.0, 0.0)), 211.0), Seen(24, TEXT("Tusker Guard"), Holtburg(0.0, FVector(0.0, -900.0, 0.0)), 226.0),
		Seen(25, TEXT("Tusker Guard"), Holtburg(0.0, FVector(-700.0, -700.0, 0.0)), 233.0)};
	FT::SetWorldForTests(Set);
	const FString Out = PictureDir() / TEXT("AutoBuild4");
	TArray<FString> Made;
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		PersonalUIScale::SetTestStep(Step);
		const FIntPoint Screen(Css(1100.f, Step), Css(760.f, Step));
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground()).Padding(0.f)]
			+ SOverlay::Slot()[SNew(SBackdrop)]
			+ SOverlay::Slot()[SNew(SPersonalUIScaler)[PersonalUIWindows::DeskWidget()]];
		PersonalUIWorld::SetPlayerForTests(Here);
		Compass::SetRotating(false, TEXT("test"));
		Compass::SetRingCss(340.0, nullptr);
		Compass::SetZoomMeters(300.0, nullptr);
		Dest::Set(HereMap + FVector2D(90.0, 70.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
		PersonalUIWindows::CloseAll();
		FT::ResetForTests();
		FT::SetOutputForTests([](const FString&) {});
		RA::ResetForTests();
		Compass::Sync();
		const FString CompassId = Compass::WindowId;
		D.MoveTo(CompassId, FIntPoint(Css(700.f, Step), Css(40.f, Step)));
		const auto Save = [&](const TCHAR* Name, const FPicture& Picture, const FIntRect& Rect)
		{
			SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Name), Crop(Picture, Rect));
			Made.Add(FString::Printf(TEXT("%d/%s"), Step, Name));
		};
		const auto Around = [&](const FString& Id) { const FIntPoint G(Css(8.f, Step), Css(8.f, Step)); return FIntRect(D.Rect(Id).Min - G, D.Rect(Id).Max + G); };
		// --- The Compass: both gems not lit ---
		bool bReady = false;
		Save(TEXT("Auto4_Compass_GemsOff"), RenderCompass(Root, Screen, false, bReady), Around(CompassId));
		TestTrue(At + TEXT(": the round map is loaded"), bReady);
		// Autopack: with Enable Find Target off the Find Target gem is drawn not available (Remote Arrow's gem as before).
		if (Step == 100)
		{
			PersonalUIFeatures::ResetForTests(true);
			PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::FindTarget, false, TEXT("picture"));
			Save(TEXT("Autopack_Compass_FindTargetOff"), RenderCompass(Root, Screen, false, bReady), Around(CompassId));
			PersonalUIFeatures::ResetForTests(false);
		}
		// --- The window ---
		FT::SetWorldForTests(Set);
		FT::AddName(TEXT("Drudge"), false, TEXT("picture"));
		FT::AddName(TEXT("Olthoi Legionary"), true, TEXT("picture"));
		FT::AddName(TEXT("Shadow"), false, TEXT("picture"));
		FT::AddName(TEXT("Mosswart"), false, TEXT("picture"));
		FT::AddName(TEXT("Tusker Guard"), true, TEXT("picture"));
		FT::AddName(TEXT("Lugian"), false, TEXT("picture"));
		FT::LookNow(TEXT("picture"));
		FTW::Open(TEXT("picture"));
		const FString WinId = FT::WindowId;
		D.MoveTo(WinId, FIntPoint(Css(40.f, Step), Css(40.f, Step)));
		const TSharedPtr<SPersonalUIFindTargetWindow> Win = FTW::Content();
		if (!TestTrue(At + TEXT(": the window"), Win.IsValid()))
		{
			continue;
		}
		// The inside (452 by 468 css px; the long check fixes, item 23) and the thin frame, each whole pixels at the step (460 by 476 at 100%).
		const int32 Frame = PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step);
		TestEqual(At + TEXT(": the window's size"), D.Rect(WinId).Size(), FIntPoint(Css(452.f, Step) + 2 * Frame, Css(468.f, Step) + 2 * Frame));
		Win->ShowTab(FTW::ETab::Detected, TEXT("picture"));
		Render(Root, Screen);
		Win->ClickRow(2);
		Save(TEXT("Auto4_Window_Detected"), Render(Root, Screen), Around(WinId));
		// Long check fixes: no row menu (a left click sets the destination); the picture of the menu is not taken any more.
		if (Win->GetDetectedRows().IsValidIndex(2))
		{
			const FIntRect Box = D.Rect(WinId);
			const FVector2D Where(Box.Min.X + Css(170.f, Step), Box.Min.Y + Css(4.f + 96.f + 32.f * 3.f + 6.f, Step));
			Win->RightClickRow(2, Where);
		}
		Render(Root, Screen);
		TestFalse(At + TEXT(": a right click opens no menu"), Win->IsMenuOpen());
		Win->ShowTab(FTW::ETab::WatchList, TEXT("picture"));
		FT::SetNameOn(3, false, TEXT("picture"));
		Render(Root, Screen);
		Win->SelectName(1);
		Save(TEXT("Auto4_Window_WatchList"), Render(Root, Screen), Around(WinId));
		Win->ShowTab(FTW::ETab::Options, TEXT("picture"));
		FT::SetSound(true, TEXT("picture"));
		Render(Root, Screen);
		Save(TEXT("Auto4_Window_Options"), Render(Root, Screen), Around(WinId));
		// --- The Compass: both gems lit, a red x of each kind (over the creatures' marks, alone over the item, at the edge east) ---
		D.MoveTo(WinId, FIntPoint(Css(40.f, Step), Css(300.f, Step)));
		RA::SetOn(true, TEXT("picture"));
		D.MoveTo(RA::WindowId, FIntPoint(Css(40.f, Step), Css(40.f, Step)));
		const FPicture CrossPicture = RenderCompass(Root, Screen, false, bReady);
		Save(TEXT("Auto4_Compass_GemsLit_Crosses"), CrossPicture, Around(CompassId));
		{
			// UI fixes (2026-12-08): each red x as drawn (its pixels found by color, one group of touching red pixels each): the "/"
			// stroke the mirror of the "\" stroke, pixel for pixel; the x's saved enlarged 3 times, side by side.
			const FIntRect Area = Around(CompassId);
			const FPicture C = Crop(CrossPicture, Area);
			const auto IsRed = [](FColor P) { return P.R >= 230 && P.G <= 90 && P.B <= 80; };
			TArray<bool> Done;
			Done.Init(false, C.W * C.H);
			TArray<FIntRect> Boxes;
			for (int32 Y = 0; Y < C.H; ++Y)
			{
				for (int32 X = 0; X < C.W; ++X)
				{
					if (Done[Y * C.W + X] || !IsRed(C.At(X, Y)))
					{
						continue;
					}
					FIntRect Box(X, Y, X + 1, Y + 1);
					TArray<FIntPoint> Open = {FIntPoint(X, Y)};
					Done[Y * C.W + X] = true;
					while (Open.Num())
					{
						const FIntPoint P = Open.Pop();
						Box.Include(P);
						Box.Max = Box.Max.ComponentMax(P + FIntPoint(1, 1));
						for (const FIntPoint D2 : {FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1), FIntPoint(1, 1), FIntPoint(-1, -1), FIntPoint(1, -1), FIntPoint(-1, 1)})
						{
							const FIntPoint Q = P + D2;
							if (Q.X >= 0 && Q.Y >= 0 && Q.X < C.W && Q.Y < C.H && !Done[Q.Y * C.W + Q.X] && IsRed(C.At(Q.X, Q.Y)))
							{
								Done[Q.Y * C.W + Q.X] = true;
								Open.Add(Q);
							}
						}
					}
					Boxes.Add(Box);
				}
			}
			const int32 N = Compass::CrossSizePx(Step);
			int32 Crosses = 0;
			FPicture Big;
			Big.H = (N + 4) * 3;
			for (const FIntRect& B : Boxes)
			{
				if (B.Width() != N || B.Height() != N)
				{
					continue;
				}
				++Crosses;
				bool bMirror = true;
				for (int32 Y = 0; Y < N; ++Y)
				{
					for (int32 X = 0; X < N; ++X)
					{
						bMirror &= IsRed(C.At(B.Min.X + X, B.Min.Y + Y)) == IsRed(C.At(B.Min.X + N - 1 - X, B.Min.Y + Y));
					}
				}
				TestTrue(At + FString::Printf(TEXT(": the x at %d,%d: the \"/\" stroke the mirror of the \"\\\" stroke"), B.Min.X, B.Min.Y), bMirror);
			}
			TestTrue(At + FString::Printf(TEXT(": the red x's found whole in the picture (%d)"), Crosses), Crosses >= 3);
			// Enlarged: each x with 2 px around it, 3 times, side by side.
			Big.W = FMath::Max(1, Crosses) * (N + 4) * 3;
			Big.Pixels.Init(FColor(0x30, 0x30, 0x34), Big.W * Big.H);
			int32 Slot = 0;
			for (const FIntRect& B : Boxes)
			{
				if (B.Width() != N || B.Height() != N)
				{
					continue;
				}
				for (int32 Y = 0; Y < Big.H; ++Y)
				{
					for (int32 X = 0; X < (N + 4) * 3; ++X)
					{
						Big.Pixels[Y * Big.W + Slot * (N + 4) * 3 + X] = C.At(B.Min.X - 2 + X / 3, B.Min.Y - 2 + Y / 3);
					}
				}
				++Slot;
			}
			Save(TEXT("Fixes_Compass_Crosses_x3"), Big, FIntRect(0, 0, Big.W, Big.H));
		}
		{
			const TSharedPtr<SPersonalUIFrameWindow> CW = PersonalUIWindows::Find(CompassId);
			const TSharedPtr<SPersonalUICompass> Piece = CW ? SPersonalUICompass::FindIn(CW->GetContent()) : nullptr;
			TSet<int32> Kinds;
			for (const SPersonalUICompass::FCross& C : Piece ? Piece->GetCrosses() : TArray<SPersonalUICompass::FCross>())
			{
				Kinds.Add(int32(C.Kind));
			}
			TestEqual(At + TEXT(": a red x of each of the three kinds"), Kinds.Num(), 3);
		}
		// --- The large arrow, with its distance, then with the Quick-show key held ---
		const FPicture Arrow = Render(Root, Screen);
		Save(TEXT("Auto4_RemoteArrow"), Arrow, Around(RA::WindowId));
		PersonalUIWindows::SetQuickShowForTests(true);
		D.Options.bQuickShow = true;
		Save(TEXT("Auto4_RemoteArrow_QuickShow"), Render(Root, Screen), Around(RA::WindowId));
		PersonalUIWindows::SetQuickShowForTests(false);
		D.Options = FPersonalUIDeskOptions();
		// --- The Compass with Remote Arrow on, the window closed, nothing watched: no small arrow, no distance ---
		FTW::Close(TEXT("picture"));
		FT::ResetForTests();
		FT::SetOutputForTests([](const FString&) {});
		Save(TEXT("Auto4_Compass_RemoteArrowOn"), RenderCompass(Root, Screen, false, bReady), Around(CompassId));
		// --- The large arrow not available (indoors, an outdoor destination) ---
		FACEPosition Inside = Dungeon();
		Compass::FTestWorld Indoors;
		Indoors.World.Self = Self;
		Compass::SetWorldForTests(Indoors);
		PersonalUIWorld::SetPlayerForTests(Inside);
		Dest::Set(ACEWaypoint::Coordinates(Inside) + FVector2D(0.12, 0.08), FString(), 0, TEXT("picture"));
		Save(TEXT("Auto4_RemoteArrow_NotAvailable"), RenderCompass(Root, Screen, true, bReady), Around(RA::WindowId));
		Compass::SetWorldForTests(World);
		RA::ResetForTests();
		PersonalUIWindows::CloseAll();
	}
	AddInfo(FString::Printf(TEXT("Automation build 4 pictures (%d) in %s: %s"), Made.Num(), *Out, *FString::Join(Made, TEXT(", "))));
	return true;
}

// UI fixes (2026-12-08, step 5): each x from whole-pixel squares around a middle on a whole pixel, its "/" stroke the mirror of its "\"
// stroke (the same length and thickness), at each kind of place (over a mark, alone, at the ring's edge), at every step and at a
// fractional place; size and line as before, in whole pixels.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassCrossPixelsTest, "ACE.Personal.UI.Fixes.CompassCross",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassCrossPixelsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	// The box's pixels, from the runs.
	const auto Mask = [](int32 N, const TArray<FIntVector>& Runs)
	{
		TArray<bool> M;
		M.Init(false, N * N);
		for (const FIntVector& R : Runs)
		{
			for (int32 X = R.X; X <= R.Y; ++X)
			{
				if (X >= 0 && X < N && R.Z >= 0 && R.Z < N)
				{
					M[R.Z * N + X] = true;
				}
			}
		}
		return M;
	};
	const auto CheckBox = [this, &Mask](const FString& At, int32 Step)
	{
		const int32 N = Compass::CrossSizePx(Step), W = Compass::CrossLinePx(Step);
		TestEqual(At + TEXT("the size in whole pixels (7 css px)"), N, PersonalUISizes::CssPx(7.f, Step));
		TestEqual(At + TEXT("the line in whole pixels (2 css px)"), W, FMath::Max(1, PersonalUISizes::CssPx(2.f, Step)));
		const TArray<bool> M = Mask(N, Compass::CrossRuns(N, W));
		int32 Back = 0, Forward = 0;
		bool bMirror = true, bFlip = true;
		for (int32 Y = 0; Y < N; ++Y)
		{
			for (int32 X = 0; X < N; ++X)
			{
				bMirror &= M[Y * N + X] == M[Y * N + (N - 1 - X)];
				bFlip &= M[Y * N + X] == M[(N - 1 - Y) * N + X];
				// Each stroke on its own: "\" pixels near X == Y, "/" pixels near X + Y == N - 1.
				Back += M[Y * N + X] && FMath::Abs(X - Y) <= FMath::Abs(X + Y - (N - 1)) ? 1 : 0;
				Forward += M[Y * N + X] && FMath::Abs(X + Y - (N - 1)) <= FMath::Abs(X - Y) ? 1 : 0;
			}
		}
		TestTrue(At + TEXT("the \"/\" stroke is the mirror of the \"\\\" stroke"), bMirror && bFlip);
		TestEqual(At + TEXT("both strokes the same pixels"), Forward, Back);
		TestTrue(At + TEXT("each stroke reaches both corners"), M[0] && M[N * N - 1] && M[N - 1] && M[(N - 1) * N]);
	};
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		CheckBox(FString::Printf(TEXT("%d%%: "), Step), Step);
		// A fractional middle: the box on whole pixels, the middle inside its middle pixel (or on its middle corner).
		const int32 N = Compass::CrossSizePx(Step);
		for (const FVector2D Middle : {FVector2D(100.5, 80.5), FVector2D(100.27, 80.81), FVector2D(100.73, 80.49), FVector2D(100.0, 80.0)})
		{
			const FIntPoint TL = Compass::CrossTopLeft(Middle, N);
			const FVector2D Centre = FVector2D(TL) + FVector2D(N, N) * 0.5;
			TestTrue(FString::Printf(TEXT("%d%%: a middle at %.2f,%.2f is drawn within half a pixel"), Step, Middle.X, Middle.Y),
				FMath::Abs(Centre.X - Middle.X) <= 0.5 && FMath::Abs(Centre.Y - Middle.Y) <= 0.5);
		}
	}
	// The three kinds of place on the Compass, at every step: each x's box on whole pixels at its middle.
	FFixture Fx(TEXT("FixesCross"));
	PersonalUIFindTarget::ResetForTests();
	ON_SCOPE_EXIT { PersonalUIFindTarget::SetWorldForTests({}); PersonalUIFindTarget::ResetForTests(); };
	FACEWorldObject Item;
	Item.Guid = 11;
	Item.Name = TEXT("Drudge Charm");
	Item.bHasPosition = true;
	Item.Position = Holtburg(0.0, FVector(-30.3, 20.7, 0.0));
	Fx.SetObjects({Creature(10, 30.0, 20.0), Item, Creature(12, 400.0, 33.0)});
	PersonalUIFindTarget::FTestWorld T;
	const auto Seen = [](int32 Guid, const TCHAR* Name, const FACEPosition& P, double M) { PersonalUIFindTarget::FSeenObject O; O.Guid = Guid; O.Name = Name; O.Position = P; O.Meters = M; return O; };
	T.Set = {Seen(10, TEXT("Drudge Skulker"), Holtburg(0.0, FVector(30.0, 20.0, 0.0)), 36.0), Seen(11, TEXT("Drudge Charm"), Item.Position, 36.1),
		Seen(12, TEXT("Drudge Prowler"), Holtburg(0.0, FVector(400.0, 33.0, 0.0)), 230.0)};
	PersonalUIFindTarget::SetWorldForTests(T);
	PersonalUIFindTarget::AddName(TEXT("Drudge"), false, TEXT("test"));
	PersonalUIFindTarget::LookNow(TEXT("test"));
	double Clock = 20.0;
	for (const int32 Step : PersonalUITestSteps::AllSteps)
	{
		PersonalUIScale::SetTestStep(Step);
		const TSharedPtr<SPersonalUICompass> Piece = Fx.Piece();
		if (!TestTrue(TEXT("the Compass"), Piece.IsValid()))
		{
			break;
		}
		Frame(Piece, Clock += 1.0);
		TSet<SPersonalUICompass::ECross> Kinds;
		for (const SPersonalUICompass::FCross& C : Piece->GetCrosses())
		{
			Kinds.Add(C.Kind);
			const int32 N = Compass::CrossSizePx(Step);
			const FVector2D Centre = FVector2D(Compass::CrossTopLeft(C.Px, N)) + FVector2D(N, N) * 0.5;
			TestTrue(FString::Printf(TEXT("%d%%: the x of %d drawn at its middle"), Step, C.Guid), FMath::Abs(Centre.X - C.Px.X) <= 0.5 && FMath::Abs(Centre.Y - C.Px.Y) <= 0.5);
			// A mark's middle is one pixel up to 140% (at 160% a square of 2, whose middle is a corner): an x of odd size shares it.
			if (C.Kind == SPersonalUICompass::ECross::OverMark && N % 2 == 1 && PersonalUISizes::CssPx(1.f, Step) == 1)
			{
				TestTrue(FString::Printf(TEXT("%d%%: over its mark, the middle pixel is the mark's"), Step), Centre.Equals(C.Px, 0.001));
			}
		}
		TestEqual(FString::Printf(TEXT("%d%%: an x over a mark, alone and at the edge"), Step), Kinds.Num(), 3);
	}
	return true;
}

// Long check fixes (2026-12-10): a left click on the character's coordinates plate copies its text as shown and shows the
// notice; indoors (`Dungeon`) nothing is copied; the destination plate copies nothing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUICompassCopyCoordinatesTest, "ACE.Personal.UI.Compass.CopyCoordinates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUICompassCopyCoordinatesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUICompassTests;
	FFixture F(TEXT("CopyCoordinates"));
	TArray<FString> Copied;
	Compass::SetClipboardForTests([&Copied](const FString& Text) { Copied.Add(Text); });
	ON_SCOPE_EXIT { Compass::SetClipboardForTests(nullptr); Dest::Clear(TEXT("test")); PersonalUIWorld::SetPlayerForTests(Holtburg()); };
	TSharedPtr<SPersonalUICompass> Piece = F.Piece();
	if (!TestTrue(TEXT("the Compass"), Piece.IsValid()))
	{
		return false;
	}
	double Clock = 1000.0;
	Frame(Piece, Clock);
	const Compass::FLayout& L = Piece->GetLayout();
	const FVector2D Top = FVector2D(L.Plate[0].Min + L.Plate[0].Max) * 0.5, Lower = FVector2D(L.Plate[1].Min + L.Plate[1].Max) * 0.5;
	const FString Shown = Piece->PlateText(0);
	TestTrue(TEXT("a click on the top plate copies its text as shown"), Piece->PlateClickAt(Top) && Copied.Num() == 1 && Copied[0] == Shown);
	TestEqual(TEXT("the text is the plate's (48.0N, 29.1E form)"), Shown, ACEWaypoint::Format(ACEWaypoint::Coordinates(Holtburg())));
	TestEqual(TEXT("the notice"), PersonalUIShortcutBars::LastNotice(), FString(TEXT("Coordinates copied.")));
	Dest::Set(ACEWaypoint::Coordinates(Holtburg()) + FVector2D(60.0, 80.0) * PersonalUIMap::UnitsPerMeter(), FString(), 0, TEXT("test"));
	Frame(Piece, Clock += 0.1);
	TestTrue(TEXT("the destination plate: nothing copied"), !Piece->PlateClickAt(Lower) && Copied.Num() == 1);
	PersonalUIWorld::SetPlayerForTests(Dungeon());
	Frame(Piece, Clock += 0.1);
	TestTrue(TEXT("indoors (Dungeon): nothing copied"), Piece->PlateText(0) == TEXT("Dungeon") && !Piece->PlateClickAt(Top) && Copied.Num() == 1);
	return true;
}

#endif
