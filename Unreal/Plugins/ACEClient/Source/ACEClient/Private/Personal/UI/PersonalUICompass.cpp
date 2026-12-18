#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalFarPick.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUICompassWidget.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "UI/ACERadarColors.h"
#include "UI/ACERadarVisuals.h"
#include "UI/ACERetailObjectNames.h"
#include "UI/ACEUIElement.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "UI/ACEUIElementManager.h"
#include "UI/ACEUIGameplayBinder.h"

// Through the friend line in UACEUIGameplayBinder: his rule for what the radar shows.
bool FPersonalNewInterface::ShowsOnRadar(const FACEWorldObject& Object, int32 SelfGuid)
{
	return UACEUIGameplayBinder::ShouldShowOnRadar(Object, SelfGuid);
}

bool FPersonalNewInterface::SetRetailRadarImageShown(UACEUIGameplayBinder* Binder, bool bShown)
{
	if (!Binder || !Binder->Manager)
	{
		return false;
	}
	const TSharedPtr<FACEUIElement> Image = Binder->Manager->FindElementByName(TEXT("RadarImage"));
	if (!Image.IsValid())
	{
		return false;
	}
	if (Image->bVisible != bShown)
	{
		Binder->Manager->SetElementVisibleByName(TEXT("RadarImage"), bShown);
	}
	return true;
}

int32 FPersonalNewInterface::RetailRadarWidgetsShownForTests(UACEUIGameplayBinder* Binder)
{
	if (!Binder)
	{
		return 0;
	}
	Binder->RefreshRadarOverlays();
	int32 Shown = 0;
	for (const auto& Blip : Binder->RadarBlips)
	{
		Shown += Blip && Blip->GetVisibility() != ESlateVisibility::Collapsed ? 1 : 0;
	}
	Shown += Binder->RadarPlayerDot && Binder->RadarPlayerDot->GetVisibility() != ESlateVisibility::Collapsed ? 1 : 0;
	Shown += Binder->RadarCoordsLabel && Binder->RadarCoordsLabel->GetVisibility() != ESlateVisibility::Collapsed ? 1 : 0;
	return Shown;
}

namespace PersonalUICompassData
{
	const TCHAR* const SettingsSection = TEXT("Personal.UI");
	const TCHAR* const RotateKey = TEXT("CompassRotate");

	struct FState
	{
		bool bRotateLoaded = false;
		bool bRotate = false;
		TOptional<double> LiveRing;
		TOptional<PersonalUICompass::FTestWorld> TestWorld;
		TFunction<void(int32, bool)> TestSelect;
		TFunction<void(const FString&)> TestClipboard;
		TOptional<bool> TestLocked;
		/** The lock as last read while Quick-show was not held. */
		bool bLocked = true;
		TArray<int32> Registered;
		/** His radar's picture element is hidden by the Compass (shown again when the new interface goes off). */
		bool bRadarImageHidden = false;
		double NextRadarLook = 0.0;
		/** The character's kept size and zoom, read from its state once (the desk asks for the size many times a frame). */
		int32 KeptSerial = -1;
		double KeptRing = 0.0;
		double KeptZoom = 0.0;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	/** The kept size and zoom: read again when the character changes or the file is read again (the HUD's serial). */
	FState& Kept()
	{
		FState& S = State();
		const int32 Serial = PersonalUIHud::ChatStateSerial();
		if (S.KeptSerial != Serial)
		{
			S.KeptSerial = Serial;
			const PersonalUIHud::FMapState Map = PersonalUIHud::MapState();
			S.KeptRing = Map.CompassRingCss;
			S.KeptZoom = Map.CompassZoomMeters;
		}
		return S;
	}

	UACEUIElementManager* Manager()
	{
		UACEClientSubsystem* Client = PersonalUITargetBar::Client();
		return Client ? Client->GetUIElementManager() : nullptr;
	}

	/** The runs of every shape, plain and selected, made once from his pixel masks. */
	const TArray<FIntVector>& Runs(int32 Shape, bool bSelected)
	{
		static TArray<FIntVector> Table[9][2];
		static bool bMade = false;
		if (!bMade)
		{
			bMade = true;
			for (int32 S = 0; S < 9; ++S)
			{
				for (int32 Sel = 0; Sel < 2; ++Sel)
				{
					for (int32 Y = -3; Y <= 3; ++Y)
					{
						for (int32 X = -3; X <= 3; ++X)
						{
							if (!ACERadarVisuals::Pixel(S, Sel != 0, X, Y))
							{
								continue;
							}
							int32 End = X;
							while (End < 3 && ACERadarVisuals::Pixel(S, Sel != 0, End + 1, Y))
							{
								++End;
							}
							Table[S][Sel].Add(FIntVector(X, End, Y));
							X = End;
						}
					}
				}
			}
		}
		return Table[FMath::Clamp(Shape, 0, 8)][bSelected ? 1 : 0];
	}
}

namespace PersonalUICompass
{
using namespace PersonalUICompassData;

const TCHAR* const WindowId = TEXT("HudCompass");
const TCHAR* const RetailRadarWindow = TEXT("RootGameplay_Radar_Field");

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Log, TEXT("PersonalUIMap: Compass %s"), *Text);
}

double ClampRing(double InRingCss)
{
	return FMath::Clamp(FMath::IsFinite(InRingCss) ? InRingCss : DefaultRingCss, MinRingCss, MaxRingCss);
}

double ClampMeters(double Meters)
{
	return FMath::Clamp(FMath::IsFinite(Meters) ? Meters : DefaultMeters, MinMeters, MaxMeters);
}

TConstArrayView<FGraduation> Graduations()
{
	static const TArray<FGraduation> All = []
	{
		TArray<FGraduation> Out;
		for (int32 Deg = 5; Deg < 360; Deg += 5)
		{
			if (Deg % 90 == 0)
			{
				continue;
			}
			FGraduation G;
			G.Deg = double(Deg);
			if (Deg % 45 == 0)
			{
				G.LengthCss = 8.0f;
				G.WidthCss = 1.8f;
			}
			else if (Deg % 15 == 0)
			{
				G.LengthCss = 5.5f;
				G.WidthCss = 1.4f;
			}
			else
			{
				G.LengthCss = 3.2f;
				G.WidthCss = 1.1f;
			}
			Out.Add(G);
		}
		return Out;
	}();
	return All;
}

FLayout LayoutForRingPx(int32 RingPx, int32 Step)
{
	const auto Px = [Step](float Css) { return PersonalUISizes::CssPx(Css, Step); };
	FLayout L;
	L.Step = Step;
	L.RingPx = RingPx;
	const int32 Pad = Px(PadCss);
	L.Center = FVector2D(Pad + RingPx * 0.5, Pad + RingPx * 0.5);
	L.RingRadius = RingPx * 0.5;
	const int32 Band = Px(BandCss);
	const int32 MapSide = FMath::Max(2, RingPx - 2 * Band);
	L.MapRadius = MapSide * 0.5;
	L.Map = FIntRect(Pad + Band, Pad + Band, Pad + Band + MapSide, Pad + Band + MapSide);
	L.Size.X = RingPx + 2 * Pad;
	// The three gems on the band's middle, one gem pitch apart along it. Compass bezel: centered between W and N, Remote
	// Arrow at NW, Lock Interface one pitch toward W, Find Target one pitch toward N (Lock Interface was at NW).
	const int32 Gem = PersonalUISizes::Px(PersonalUISizes::ESize::GemSmall, Step);
	{
		const double Radius = L.RingRadius - double(Px(BandCss)) * 0.5;
		const double StepDeg = FMath::RadiansToDegrees(GemPitchCss * double(Step) / 100.0 / FMath::Max(1.0, Radius));
		const auto OnCircle = [&](double Deg)
		{
			const double R = FMath::DegreesToRadians(Deg);
			const FVector2D Middle = L.Center + FVector2D(FMath::Sin(R), -FMath::Cos(R)) * Radius;
			const FIntPoint Min(FMath::RoundToInt32(Middle.X - Gem * 0.5), FMath::RoundToInt32(Middle.Y - Gem * 0.5));
			return FIntRect(Min, Min + FIntPoint(Gem, Gem));
		};
		L.LockGem = OnCircle(RemoteGemDeg - StepDeg);
		L.RemoteGem = OnCircle(RemoteGemDeg);
		L.FindGem = OnCircle(RemoteGemDeg + StepDeg);
	}
	// Under the ring, centered: the two plates one under the other, the gem at their left, the arrow at their right, the distance.
	const int32 PlateW = Px(PlateWidthCss), PlateH = Px(PlateHeightCss);
	const int32 Left = FMath::RoundToInt32(L.Center.X - PlateW * 0.5);
	const int32 Top = Pad + RingPx + Px(PlatesTopCss);
	L.Plate[0] = FIntRect(Left, Top, Left + PlateW, Top + PlateH);
	const int32 Second = Top + PlateH + Px(PlateGapCss);
	L.Plate[1] = FIntRect(Left, Second, Left + PlateW, Second + PlateH);
	const int32 GemLeft = Left - Px(8.f) - Gem, GemTop = Top + (PlateH - Gem) / 2;
	L.EnterGem = FIntRect(GemLeft, GemTop, GemLeft + Gem, GemTop + Gem);
	// The arrow's middle level with the top plate's middle.
	L.Arrow = FVector2D(Left + PlateW + Px(8.f) + Px(21.f), Top + PlateH * 0.5);
	const int32 InputW = Px(InputWidthCss);
	const int32 InputLeft = FMath::RoundToInt32(L.Center.X - InputW * 0.5);
	L.Input = FIntRect(InputLeft, Second, InputLeft + InputW, Second + Px(InputHeightCss));
	const int32 DistanceTop = Second + PlateH + Px(DistanceGapCss);
	L.Distance = FIntRect(Left, DistanceTop, Left + PlateW, DistanceTop + Px(DistanceLineCss));
	L.Size.Y = L.Distance.Max.Y + Px(3.f);
	L.Block = FIntRect(FMath::Min(GemLeft, InputLeft) - Px(2.f), Top - Px(2.f), FMath::Max(FMath::RoundToInt32(L.Arrow.X) + Px(23.f), L.Input.Max.X + Px(2.f)), L.Size.Y);
	return L;
}

FLayout LayoutForRing(double InRingCss, int32 Step)
{
	return LayoutForRingPx(PersonalUISizes::CssPx(float(ClampRing(InRingCss)), Step), Step);
}

FLayout LayoutForSize(FIntPoint InSizePx, int32 Step)
{
	return LayoutForRingPx(FMath::Max(2, InSizePx.X - 2 * PersonalUISizes::CssPx(PadCss, Step)), Step);
}

FIntPoint SizePx(double InRingCss, int32 Step)
{
	return LayoutForRing(InRingCss, Step).Size;
}

// --- What is kept ---------------------------------------------------------------------------------------------------------------

double RingCss()
{
	const FState& S = State();
	if (S.LiveRing.IsSet())
	{
		return S.LiveRing.GetValue();
	}
	const double Ring = Kept().KeptRing;
	return Ring > 0.0 ? ClampRing(Ring) : (PersonalUIDefaultLayout::IsEnabled() ? PersonalUIDefaultLayout::CompassRingCss() : DefaultRingCss);
}

void SetRingLive(TOptional<double> InRingCss)
{
	State().LiveRing = InRingCss.IsSet() ? TOptional<double>(ClampRing(InRingCss.GetValue())) : TOptional<double>();
}

void SetRingCss(double InRingCss, const TCHAR* Why)
{
	State().LiveRing.Reset();
	const double Clamped = ClampRing(InRingCss);
	PersonalUIHud::FMapState Map = PersonalUIHud::MapState();
	Kept().KeptRing = Clamped;
	if (Map.CompassRingCss != Clamped)
	{
		Map.CompassRingCss = Clamped;
		PersonalUIHud::SetMapState(Map);
		if (Why)
		{
			Log(FString::Printf(TEXT("the ring is %.0f css px across (%s)"), Clamped, Why));
		}
	}
}

double ZoomMeters()
{
	const double Zoom = Kept().KeptZoom;
	return Zoom > 0.0 ? ClampMeters(Zoom) : (PersonalUIDefaultLayout::IsEnabled() ? GvbzMeters : DefaultMeters);
}

void SetZoomMeters(double Meters, const TCHAR* Why)
{
	const double Clamped = ClampMeters(Meters);
	PersonalUIHud::FMapState Map = PersonalUIHud::MapState();
	Kept().KeptZoom = Clamped;
	if (Map.CompassZoomMeters != Clamped)
	{
		Map.CompassZoomMeters = Clamped;
		PersonalUIHud::SetMapState(Map);
		if (Why)
		{
			Log(FString::Printf(TEXT("the round map is %.0f m across (%s)"), Clamped, Why));
		}
	}
}

bool IsRotating()
{
	FState& S = State();
	if (!S.bRotateLoaded)
	{
		S.bRotateLoaded = true;
		S.bRotate = false;
		if (GConfig)
		{
			GConfig->GetBool(SettingsSection, RotateKey, S.bRotate, GGameUserSettingsIni);
		}
	}
	return S.bRotate;
}

void SetRotating(bool bOn, const TCHAR* Why)
{
	if (IsRotating() == bOn)
	{
		return;
	}
	State().bRotate = bOn;
	if (GConfig)
	{
		GConfig->SetBool(SettingsSection, RotateKey, bOn, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	PersonalUIInterfaceLook::BumpOptionsRevision();
	Log(FString::Printf(TEXT("Rotate Compass with Character %s (%s)"), bOn ? TEXT("on") : TEXT("off"), Why ? Why : TEXT("")));
}

bool IsShown()
{
	return PersonalUIWorld::IsCompassShown();
}

void ToggleShown(const TCHAR* Why)
{
	PersonalUIWorld::SetCompassShown(!PersonalUIWorld::IsCompassShown(), Why);
	Sync();
}

// --- The character and the destination ------------------------------------------------------------------------------------------

double HeadingDeg(const FACEPosition& Player)
{
	if (!Player.IsValid())
	{
		return 0.0;
	}
	const FVector Forward = Player.GetAceForwardInAcSpace();
	if (FMath::IsNearlyZero(Forward.X) && FMath::IsNearlyZero(Forward.Y))
	{
		return 0.0;
	}
	const double Degrees = FMath::RadiansToDegrees(FMath::Atan2(Forward.X, Forward.Y));
	return Degrees < 0.0 ? Degrees + 360.0 : Degrees;
}

FString PlayerText(const FACEPosition& Player)
{
	if (!Player.IsValid())
	{
		return FString();
	}
	return PersonalUIWorld::IsIndoors(Player) ? FString(TEXT("Dungeon")) : ACEWaypoint::Format(ACEWaypoint::Coordinates(Player));
}

EArrow Arrow(const FACEPosition& Player, double& OutDeg)
{
	OutDeg = 0.0;
	if (!PersonalUIMapDestination::Has() || !Player.IsValid())
	{
		return EArrow::None;
	}
	const FPersonalUIMapDestination& Destination = PersonalUIMapDestination::Get();
	if (!PersonalUIMapDestination::CanPointFrom(Player))
	{
		return EArrow::NotAvailable;
	}
	const FVector Facing = Player.GetAceForwardInAcSpace();
	FVector2D Forward(Facing.X, Facing.Y);
	Forward = Forward.IsNearlyZero() ? FVector2D(0.0, 1.0) : Forward.GetSafeNormal();
	const FVector2D From = ACEWaypoint::Coordinates(Player);
	if (From.Equals(Destination.Coordinates, 1e-9))
	{
		return EArrow::Points;
	}
	OutDeg = FMath::RadiansToDegrees(ACEWaypoint::RelativeBearing(From, Destination.Coordinates, Forward));
	return EArrow::Points;
}

bool HasArrived(const FACEPosition& Player)
{
	const TOptional<double> Meters = PersonalUIMapDestination::DistanceMeters(Player);
	return Meters.IsSet() && Meters.GetValue() <= ArriveMeters;
}

bool ShowsDestination(const FACEPosition& Player)
{
	if (!PersonalUIMapDestination::Has())
	{
		return false;
	}
	if (PersonalUIMapDestination::Get().DungeonLandblock == 0 && !Player.IsValid())
	{
		// As built: one outdoors, before the character's place is known.
		return true;
	}
	return PersonalUIMapDestination::CanPointFrom(Player);
}

// --- Live objects ---------------------------------------------------------------------------------------------------------------

bool ShowsOnRadar(const FACEWorldObject& Object, int32 SelfGuid)
{
	return FPersonalNewInterface::ShowsOnRadar(Object, SelfGuid);
}

int32 ShapeOf(const FACEWorldObject& Object, const FACEWorldObject* Self, const FACEFellowshipInfo& Fellowship)
{
	// As his RefreshRadarOverlays (ACEUIGameplayBinder.cpp:11235-11241).
	if (Fellowship.bValid && Fellowship.Members.ContainsByPredicate([&Object](const FACEFellowshipMember& Member) { return Member.Guid == Object.Guid; }))
	{
		return Fellowship.LeaderGuid == Object.Guid ? 5 : 6;
	}
	if (Self && Object.MonarchGuid != 0 && Object.MonarchGuid == Self->MonarchGuid)
	{
		return 2;
	}
	if (Object.bIsPlayer && Self && (Object.ObjectDescriptionFlags & Self->ObjectDescriptionFlags & (ACEObjectDescFlag::PlayerKiller | ACEObjectDescFlag::PkLiteStatus)))
	{
		return 3;
	}
	return 4;
}

FObject Listed(const FACEWorldObject& Object, const FACEWorldObject* Self, const FWorld& World)
{
	FObject Out;
	Out.Guid = Object.Guid;
	Out.Shape = ShapeOf(Object, Self, World.Fellowship);
	Out.Color = ACERadarColors::Tint(ACERadarColors::Resolve(Object, &World.Fellowship)).ToFColorSRGB();
	Out.bSelected = Object.Guid == World.Selected;
	Out.Position = Object.Position;
	return Out;
}

FColor DrawnColor(FColor Color, double ObjectZ, double PlayerZ)
{
	if (FMath::Abs(ObjectZ - PlayerZ) < DimMeters)
	{
		return Color;
	}
	return FColor(uint8(Color.R * .65f), uint8(Color.G * .65f), uint8(Color.B * .65f), Color.A);
}

TConstArrayView<FIntVector> ShapeRuns(int32 Shape, bool bSelected)
{
	return Runs(Shape, bSelected);
}

int32 CrossSizePx(int32 Step)
{
	return FMath::Max(1, FMath::RoundToInt(float(CrossCss) * float(Step) / 100.f));
}

int32 CrossLinePx(int32 Step)
{
	return FMath::Max(1, FMath::RoundToInt(float(CrossLineCss) * float(Step) / 100.f));
}

TArray<FIntVector> CrossRuns(int32 SizePx, int32 LinePx)
{
	// A pixel's middle is |X - Y| / sqrt(2) from the "\" diagonal (and |X + Y - (N - 1)| / sqrt(2) from the "/" one): it is in the
	// stroke when that is under half the line. The numbers compared are whole, so no pixel lies on the limit and the "/" stroke is
	// the "\" stroke's mirror pixel for pixel.
	TArray<FIntVector> Out;
	const double Limit = double(LinePx) / UE_DOUBLE_SQRT_2;
	for (int32 Y = 0; Y < SizePx; ++Y)
	{
		int32 From = INDEX_NONE;
		for (int32 X = 0; X <= SizePx; ++X)
		{
			const bool bIn = X < SizePx && (FMath::Abs(X - Y) < Limit || FMath::Abs(X + Y - (SizePx - 1)) < Limit);
			if (bIn && From == INDEX_NONE)
			{
				From = X;
			}
			else if (!bIn && From != INDEX_NONE)
			{
				Out.Add(FIntVector(From, X - 1, Y));
				From = INDEX_NONE;
			}
		}
	}
	return Out;
}

FIntPoint CrossTopLeft(FVector2D Middle, int32 SizePx)
{
	return FIntPoint(FMath::FloorToInt(Middle.X - double(SizePx) * 0.5 + 0.5), FMath::FloorToInt(Middle.Y - double(SizePx) * 0.5 + 0.5));
}

void Collect(FWorld& OutWorld, TArray<FObject>& Out)
{
	Out.Reset();
	OutWorld = FWorld();
	const FState& S = State();
	if (S.TestWorld.IsSet())
	{
		OutWorld = S.TestWorld->World;
		const FACEWorldObject* Self = S.TestWorld->Objects.FindByPredicate([&](const FACEWorldObject& O) { return O.Guid == OutWorld.Self; });
		for (const FACEWorldObject& Object : S.TestWorld->Objects)
		{
			if (ShowsOnRadar(Object, OutWorld.Self))
			{
				Out.Add(Listed(Object, Self, OutWorld));
			}
		}
		return;
	}
	UACEClientSubsystem* Client = PersonalUITargetBar::Client();
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	if (!Session.IsValid())
	{
		return;
	}
	OutWorld.Self = Client->GetPlayerGuid();
	OutWorld.Selected = Client->GetSelectedObject().Guid;
	OutWorld.Fellowship = Session->GetFellowship();
	const TMap<int32, FACEWorldObject>& Objects = Session->GetWorldObjects();
	const FACEWorldObject* Self = Objects.Find(OutWorld.Self);
	for (const TPair<int32, FACEWorldObject>& Pair : Objects)
	{
		if (ShowsOnRadar(Pair.Value, OutWorld.Self))
		{
			Out.Add(Listed(Pair.Value, Self, OutWorld));
		}
	}
}

bool PositionOf(int32 Guid, FACEPosition& Out)
{
	const FState& S = State();
	if (S.TestWorld.IsSet())
	{
		const FACEWorldObject* Object = S.TestWorld->Objects.FindByPredicate([Guid](const FACEWorldObject& O) { return O.Guid == Guid; });
		if (Object)
		{
			Out = Object->Position;
		}
		return Object != nullptr;
	}
	UACEClientSubsystem* Client = PersonalUITargetBar::Client();
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	const FACEWorldObject* Object = Session.IsValid() ? Session->GetWorldObjects().Find(Guid) : nullptr;
	if (Object)
	{
		Out = Object->Position;
	}
	return Object != nullptr;
}

FString NameOf(int32 Guid)
{
	const FState& S = State();
	if (S.TestWorld.IsSet())
	{
		const FACEWorldObject* Object = S.TestWorld->Objects.FindByPredicate([Guid](const FACEWorldObject& O) { return O.Guid == Guid; });
		return Object ? ACERetailObjectNames::Name(*Object) : FString();
	}
	UACEClientSubsystem* Client = PersonalUITargetBar::Client();
	const TSharedPtr<FACESession> Session = Client ? Client->GetSession() : nullptr;
	const FACEWorldObject* Object = Session.IsValid() ? Session->GetWorldObjects().Find(Guid) : nullptr;
	return Object ? ACERetailObjectNames::Name(*Object) : FString();
}

void Select(int32 Guid, bool bExamine)
{
	const FState& S = State();
	Log(FString::Printf(TEXT("a %s click on the mark of %08X"), bExamine ? TEXT("right") : TEXT("left"), uint32(Guid)));
	if (S.TestSelect)
	{
		S.TestSelect(Guid, bExamine);
		return;
	}
	// As his radar's click (ACEUIGameplayBinder.cpp:6116).
	if (UACEClientSubsystem* Client = PersonalUITargetBar::Client())
	{
		Client->SelectObject(Guid);
		PersonalFarPick::Pick(Guid);
		if (bExamine)
		{
			Client->SendIdentifyObject(Guid);
		}
	}
}

void SetWorldForTests(TOptional<FTestWorld> World)
{
	State().TestWorld = MoveTemp(World);
}

void SetSelectForTests(TFunction<void(int32 Guid, bool bExamine)> InSelect)
{
	State().TestSelect = MoveTemp(InSelect);
}

bool CopyCoordinates(const FString& Shown)
{
	if (Shown.IsEmpty() || Shown == TEXT("Dungeon"))
	{
		Log(FString::Printf(TEXT("coordinates plate clicked: '%s', nothing copied"), *Shown));
		return false;
	}
	FState& S = State();
	if (S.TestClipboard)
	{
		S.TestClipboard(Shown);
	}
	else
	{
		FPlatformApplicationMisc::ClipboardCopy(*Shown);
	}
	PersonalUIShortcutBars::Notice(CopiedNotice);
	Log(FString::Printf(TEXT("coordinates plate clicked: '%s' copied"), *Shown));
	return true;
}

void SetClipboardForTests(TFunction<void(const FString&)> Copy)
{
	State().TestClipboard = MoveTemp(Copy);
}

// --- Lock Interface -------------------------------------------------------------------------------------------------------------

bool IsUiLocked()
{
	FState& S = State();
	if (S.TestLocked.IsSet())
	{
		return S.TestLocked.GetValue();
	}
	// The client's IsUiLocked reads as off while Quick-show is held: the lock as it is set is what it read before the key.
	if (const UACEUIElementManager* M = Manager(); M && !M->IsQuickShowUi())
	{
		S.bLocked = M->IsUiLocked();
	}
	return S.bLocked;
}

void ToggleUiLock(const TCHAR* Why)
{
	FState& S = State();
	const bool bNow = !IsUiLocked();
	if (S.TestLocked.IsSet())
	{
		S.TestLocked = bNow;
	}
	else if (UACEUIElementManager* M = Manager())
	{
		M->SetUiLocked(bNow);
		S.bLocked = bNow;
	}
	Log(FString::Printf(TEXT("the UI is %s (%s)"), bNow ? TEXT("locked") : TEXT("unlocked"), Why ? Why : TEXT("")));
}

void SetUiLockForTests(TOptional<bool> bLocked)
{
	State().TestLocked = bLocked;
}

// --- The hub --------------------------------------------------------------------------------------------------------------------

FPersonalUIWindowSpec Spec()
{
	FPersonalUIWindowSpec S;
	S.Id = WindowId;
	S.bOwnLook = true;
	// An on-screen piece: behind the windows, never in the Escape order.
	S.bHud = true;
	S.bClose = false;
	S.bPin = false;
	S.bSnaps = false;
	S.bOwnSave = true;
	S.FramePxAt = [](int32) { return 0; };
	// The whole piece is the move band, and (unlocked) a drag that starts on any part of it moves it.
	S.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(2000.f, Step); };
	S.bMoveFromAnywhere = true;
	// Its size is the ring's, which the piece itself changes (a drag on the ring's band).
	S.Resize = EPersonalUIResize::None;
	S.InsidePxAt = [](int32 Step) { return SizePx(RingCss(), Step); };
	const FIntPoint Default = SizePx(PersonalUIDefaultLayout::IsEnabled() ? PersonalUIDefaultLayout::CompassRingCss() : DefaultRingCss, 100);
	S.DefaultInsideCss = FVector2D(Default);
	// Retail's radar: at the top right.
	S.DefaultPlace = FVector2D(1.0, 0.0);
	return S;
}

void Register()
{
	FState& S = State();
	if (S.Registered.Num())
	{
		return;
	}
	// Retail's radar is gone once the Compass exists: hidden while the new interface is on, whether the Compass shows or not.
	S.Registered.Add(FPersonalNewInterface::RegisterReplacedWindow(RetailRadarWindow));
	// The key action personal.Compass (Keybinds, no default key).
	S.Registered.Add(FPersonalNewInterface::RegisterSectionKey(TEXT("Compass"), [] { ToggleShown(TEXT("key")); }));
}

void Unregister()
{
	FState& S = State();
	for (const int32 Id : S.Registered)
	{
		FPersonalNewInterface::Unregister(Id);
	}
	S.Registered.Reset();
}

bool IsRegistered()
{
	return State().Registered.Num() == 2;
}

void Sync()
{
	if (!PersonalUIWindows::HasLayer())
	{
		return;
	}
	const bool bWanted = IsShown() && !PersonalUIHud::CharacterKey().IsEmpty();
	if (bWanted == PersonalUIWindows::IsOpen(WindowId))
	{
		return;
	}
	if (bWanted)
	{
		PersonalUIWindows::Open(Spec(), SNew(SPersonalUICompass));
	}
	else
	{
		PersonalUIWindows::Close(WindowId, TEXT("compass"));
	}
}

void SyncRetailRadar(bool bForce)
{
	// His radar's marks, dot and coordinates are placed while its picture element reads as shown: hidden with the radar's window
	// while the new interface is on, shown again when it goes off. Looked at once a second (his layout may show it again).
	FState& S = State();
	const bool bHide = FPersonalNewInterface::IsActive();
	const double Now = FPlatformTime::Seconds();
	if (!bForce && bHide == S.bRadarImageHidden && Now < S.NextRadarLook)
	{
		return;
	}
	S.NextRadarLook = Now + 1.0;
	if (!bHide && !S.bRadarImageHidden)
	{
		return;
	}
	if (FPersonalNewInterface::SetRetailRadarImageShown(PersonalUIHud::Binder(), !bHide))
	{
		S.bRadarImageHidden = bHide;
	}
}

void Tick()
{
	SyncRetailRadar(false);
	if (!FPersonalNewInterface::IsActive())
	{
		return;
	}
	Sync();
}

FString Describe()
{
	// The objects listed and drawn now, and the map's picture builds so far.
	FString Objects = TEXT("no piece");
	if (const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(WindowId))
	{
		if (const TSharedPtr<SPersonalUICompass> Piece = SPersonalUICompass::FindIn(Window->GetContent()))
		{
			int32 Inside = 0;
			for (const SPersonalUICompass::FMark& Mark : Piece->GetMarks())
			{
				Inside += Mark.bInside ? 1 : 0;
			}
			Objects = FString::Printf(TEXT("%d objects listed, %d drawn, %d looks at them, %d picture builds, %d ring builds, %d graduation builds, %d looks for the mark under the pointer"), Piece->GetMarks().Num(),
				Inside, Piece->ListBuilds(), Piece->GetPainter().Builds(), Piece->RingBuilds(), Piece->GraduationBuilds(), Piece->HoverLooks());
		}
	}
	return FString::Printf(TEXT("Compass %s, ring %.0f css px, %.0f m across, %s, heading %.0f, UI %s, %s; %s"), IsShown() ? TEXT("shown") : TEXT("hidden"), RingCss(), ZoomMeters(),
		IsRotating() ? TEXT("turns with the character") : TEXT("north up"), HeadingDeg(PersonalUIWorld::Player()), IsUiLocked() ? TEXT("locked") : TEXT("unlocked"),
		PersonalUIWindows::IsOpen(WindowId) ? *PersonalUIWindows::Describe(WindowId) : TEXT("not on screen"), *Objects);
}

namespace
{
	// For test runs and measurements: the Compass's states from the console.
	FAutoConsoleCommand CompassCommand(TEXT("personal.UI.Compass"),
		TEXT("New interface, the Compass: show <0|1>, rotate <0|1>, zoom <meters across>, size <ring css px>, marks (where the drawn marks are), crosses (where the red x's are), where plate (the coordinates plate's middle), where enter (the Enter Coordinates gem's middle), describe."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("describe"));
			const double Value = Args.Num() > 1 ? FCString::Atod(*Args[1]) : 0.0;
			if (Verb == TEXT("show") && Args.Num() > 1)
			{
				PersonalUIWorld::SetCompassShown(Value != 0.0, TEXT("console"));
				Sync();
			}
			else if (Verb == TEXT("rotate") && Args.Num() > 1)
			{
				SetRotating(Value != 0.0, TEXT("console"));
			}
			else if (Verb == TEXT("zoom") && Args.Num() > 1)
			{
				SetZoomMeters(Value, TEXT("console"));
			}
			else if (Verb == TEXT("size") && Args.Num() > 1)
			{
				SetRingCss(Value, TEXT("console"));
				PersonalUIWindows::Save();
			}
			else if (Verb == TEXT("crosses"))
			{
				// UI fixes (test runs): each red x as drawn: its kind, its box's top left on the desk (desk pixels, as the marks) and size.
				const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(WindowId);
				const TSharedPtr<SPersonalUICompass> Piece = Window ? SPersonalUICompass::FindIn(Window->GetContent()) : nullptr;
				const int32 N = CrossSizePx(PersonalUIScale::Step());
				for (int32 I = 0; Piece && I < Piece->GetCrosses().Num(); ++I)
				{
					const SPersonalUICompass::FCross& C = Piece->GetCrosses()[I];
					const FIntPoint At = PersonalUIWindows::Desk().Rect(WindowId).Min + CrossTopLeft(C.Px, N);
					const TCHAR* Kind = C.Kind == SPersonalUICompass::ECross::OverMark ? TEXT("overmark") : C.Kind == SPersonalUICompass::ECross::AtEdge ? TEXT("atedge") : TEXT("alone");
					UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: compass cross %s at %d %d size %d line %d"), Kind, At.X, At.Y, N, CrossLinePx(PersonalUIScale::Step()));
				}
			}
			else if (Verb == TEXT("where") && Args.Num() > 1 && Args[1].ToLower() == TEXT("plate"))
			{
				// The character's coordinates plate's middle on the desk (desk pixels, as the marks), for a real click.
				const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(WindowId);
				const TSharedPtr<SPersonalUICompass> Piece = Window ? SPersonalUICompass::FindIn(Window->GetContent()) : nullptr;
				if (Piece)
				{
					const FIntRect& R = Piece->GetLayout().Plate[0];
					const FIntPoint At = PersonalUIWindows::Desk().Rect(WindowId).Min + (R.Min + R.Max) / 2;
					UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: compass plate at %d %d '%s'"), At.X, At.Y, *Piece->PlateText(0));
				}
			}
			else if (Verb == TEXT("where") && Args.Num() > 1 && Args[1].ToLower() == TEXT("enter"))
			{
				// The Enter Coordinates gem's middle on the desk, for a real click.
				const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(WindowId);
				const TSharedPtr<SPersonalUICompass> Piece = Window ? SPersonalUICompass::FindIn(Window->GetContent()) : nullptr;
				if (Piece)
				{
					const FIntRect& R = Piece->GetLayout().EnterGem;
					const FIntPoint At = PersonalUIWindows::Desk().Rect(WindowId).Min + (R.Min + R.Max) / 2;
					UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: compass enter at %d %d, input %s"), At.X, At.Y, Piece->IsInputOpen() ? TEXT("open") : TEXT("closed"));
				}
			}
			else if (Verb == TEXT("marks"))
			{
				// For runs: where the first drawn marks are on the desk, so a run can put the pointer on one.
				const TSharedPtr<SPersonalUIFrameWindow> Window = PersonalUIWindows::Find(WindowId);
				const TSharedPtr<SPersonalUICompass> Piece = Window ? SPersonalUICompass::FindIn(Window->GetContent()) : nullptr;
				int32 Logged = 0;
				for (int32 I = 0; Piece && I < Piece->GetMarks().Num() && Logged < 16; ++I)
				{
					const SPersonalUICompass::FMark& Mark = Piece->GetMarks()[I];
					if (Mark.bInside)
					{
						const FVector2D At = FVector2D(PersonalUIWindows::Desk().Rect(WindowId).Min + Piece->GetLayout().Map.Min) + Mark.Px;
						UE_LOG(LogTemp, Display, TEXT("PersonalUIMap: Compass (console) mark %08X at %d,%d '%s'"), uint32(Mark.Object.Guid), FMath::FloorToInt32(At.X), FMath::FloorToInt32(At.Y), *NameOf(Mark.Object.Guid));
						++Logged;
					}
				}
			}
			UE_LOG(LogTemp, Display, TEXT("PersonalUIMap: Compass (console) %s"), *Describe());
		}));
}

void ResetForTests()
{
	FState& S = State();
	S.LiveRing.Reset();
	S.TestWorld.Reset();
	S.TestSelect = nullptr;
	S.TestClipboard = nullptr;
	S.TestLocked.Reset();
	S.bRotateLoaded = false;
	S.KeptSerial = -1;
}
}
