// New interface, automation build 4: Remote Arrow (PersonalUIRemoteArrow.h).
#include "Personal/UI/PersonalUIRemoteArrow.h"
#include "HAL/IConsoleManager.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUICompassWidget.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Brushes/SlateColorBrush.h"
#include "Rendering/DrawElements.h"

namespace PersonalUIRemoteArrowData
{
	const TCHAR* const SectionName = TEXT("RemoteArrow");

	struct FArrowState
	{
		bool bOn = false;
		int32 ReadSerial = -1;
		bool bMemoryOnly = false;
	};

	FArrowState& State()
	{
		static FArrowState S;
		if (!S.bMemoryOnly)
		{
			const int32 Serial = PersonalUIHud::ChatStateSerial();
			if (S.ReadSerial != Serial)
			{
				S.ReadSerial = Serial;
				S.bOn = false;
				if (const TSharedPtr<FJsonObject> J = PersonalUIHud::CharacterSection(SectionName))
				{
					J->TryGetBoolField(TEXT("on"), S.bOn);
				}
			}
		}
		return S;
	}

	PersonalUIFonts::FSpec TextSpec()
	{
		PersonalUIFonts::FSpec S;
		S.bBold = true;
		S.Css = PersonalUIRemoteArrow::TextCss;
		S.LineCss = PersonalUIRemoteArrow::TextLineCss;
		return S;
	}
}

namespace PersonalUIRemoteArrow
{
using namespace PersonalUIRemoteArrowData;

const TCHAR* const WindowId = TEXT("HudRemoteArrow");

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Remote Arrow %s"), *Text);
}

bool IsOn()
{
	return State().bOn;
}

void SetOn(bool bOn, const TCHAR* Why)
{
	FArrowState& S = State();
	if (S.bOn == bOn)
	{
		return;
	}
	S.bOn = bOn;
	if (!S.bMemoryOnly)
	{
		TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
		J->SetBoolField(TEXT("on"), bOn);
		PersonalUIHud::SetCharacterSection(SectionName, J);
	}
	Log(FString::Printf(TEXT("%s (%s)"), bOn ? TEXT("on") : TEXT("off"), Why ? Why : TEXT("")));
	Sync();
}

FIntPoint SizePx(int32 Step)
{
	return FIntPoint(PersonalUISizes::CssPx(ArrowBoxCss, Step), PersonalUISizes::CssPx(ArrowBoxCss + TextLineCss, Step));
}

FIntPoint FirstPlace(FIntPoint ScreenPx, FIntPoint Size)
{
	return FIntPoint((ScreenPx.X - Size.X) / 2, FMath::RoundToInt32(double(ScreenPx.Y) * FirstTopShare));
}

FPersonalUIWindowSpec Spec()
{
	FPersonalUIWindowSpec S;
	S.Id = WindowId;
	S.bOwnLook = true;
	// An on-screen piece: behind the windows, never in the Escape order; its place is kept per character with the other pieces.
	S.bHud = true;
	S.bClose = false;
	S.bPin = false;
	S.bSnaps = false;
	S.bOwnSave = true;
	// Moved only with the Quick-show key held, locked or not (as the chat windows); a drag anywhere on its box.
	S.bKeyOnly = true;
	S.FramePxAt = [](int32) { return 0; };
	S.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(2000.f, Step); };
	S.Resize = EPersonalUIResize::None;
	S.InsidePxAt = [](int32 Step) { return SizePx(Step); };
	S.DefaultInsideCss = FVector2D(SizePx(100));
	S.DefaultPlace = FVector2D(0.5, 0.12);
	return S;
}

void Sync()
{
	if (!PersonalUIWindows::HasLayer())
	{
		return;
	}
	const bool bWanted = FPersonalNewInterface::IsActive() && IsOn() && !PersonalUIHud::CharacterKey().IsEmpty();
	if (bWanted == PersonalUIWindows::IsOpen(WindowId))
	{
		return;
	}
	if (!bWanted)
	{
		PersonalUIWindows::Close(WindowId, TEXT("remote arrow"));
		return;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FPersonalUIWindowSaved* Saved = Desk.FindSaved(WindowId);
	const bool bPlaced = Saved && Saved->bHasPlace;
	PersonalUIWindows::Open(Spec(), SNew(SPersonalUIRemoteArrow));
	if (!bPlaced)
	{
		// First place: centered across, the top at 12% of the screen's height.
		Desk.MoveTo(WindowId, FirstPlace(Desk.GetScreen(), Desk.Rect(WindowId).Size()));
		PersonalUIWindows::Save();
	}
	Log(FString::Printf(TEXT("shown: %s"), *PersonalUIWindows::Describe(WindowId)));
}

void Tick()
{
	Sync();
}

FString Describe()
{
	// The arrow by the Compass's rule (the same the small arrow and the large one draw): its state, its turn, the distance.
	const FACEPosition Player = PersonalUIWorld::Player();
	double Turn = 0.0;
	const PersonalUICompass::EArrow Arrow = PersonalUICompass::Arrow(Player, Turn);
	const TCHAR* State = Arrow == PersonalUICompass::EArrow::None ? TEXT("no destination") : Arrow == PersonalUICompass::EArrow::NotAvailable ? TEXT("not available") : TEXT("points");
	return FString::Printf(TEXT("%s; arrow %s, turned %.1f degrees, distance '%s'; %s"), IsOn() ? TEXT("on") : TEXT("off"), State, Turn, *PersonalUIMapDestination::DistanceText(Player),
		PersonalUIWindows::IsOpen(WindowId) ? *PersonalUIWindows::Describe(WindowId) : TEXT("not on screen"));
}

void ReloadState()
{
	FArrowState& S = State();
	S.bMemoryOnly = false;
	S.ReadSerial = -1;
	State();
}

void ResetForTests()
{
	FArrowState& S = State();
	S = FArrowState();
	S.bMemoryOnly = true;
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.RemoteArrow"),
		TEXT("New interface, Remote Arrow: on <0|1>, place (its box on the screen), nodestination (the destination cleared), describe."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("describe"));
			if (Verb == TEXT("on") && Args.Num() > 1)
			{
				SetOn(FCString::Atoi(*Args[1]) != 0, TEXT("console"));
			}
			else if (Verb == TEXT("nodestination"))
			{
				PersonalUIMapDestination::Clear(TEXT("console"));
			}
			else if (Verb == TEXT("place") || Verb == TEXT("box"))
			{
				const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(WindowId);
				if (W && PersonalUIWindows::IsOpen(WindowId))
				{
					const FGeometry& G = W->GetPaintSpaceGeometry();
					const FVector2D Min = FVector2D(G.GetAbsolutePositionAtCoordinates(FVector2f(0.f, 0.f)));
					const FVector2D Max = FVector2D(G.GetAbsolutePositionAtCoordinates(FVector2f(1.f, 1.f)));
					const FVector2D Arrow = Min + SPersonalUIRemoteArrow::ArrowMiddlePx(PersonalUIScale::Step()) * (Max - Min) / FVector2D(SizePx(PersonalUIScale::Step()));
					Log(FString::Printf(TEXT("(console) box on the screen %.0f %.0f to %.0f %.0f; the arrow's middle %.0f %.0f"), Min.X, Min.Y, Max.X, Max.Y, Arrow.X, Arrow.Y));
				}
				else
				{
					Log(TEXT("(console) box: not on screen"));
				}
			}
			Log(TEXT("(console) ") + Describe());
		}));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The piece

void SPersonalUIRemoteArrow::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
	Update();
}

FVector2D SPersonalUIRemoteArrow::ArrowMiddlePx(int32 Step)
{
	const double Half = double(PersonalUISizes::CssPx(PersonalUIRemoteArrow::ArrowBoxCss, Step)) * 0.5;
	return FVector2D(Half, Half);
}

bool SPersonalUIRemoteArrow::IsLineShown() const
{
	return PersonalUIWindows::Desk().Options.bQuickShow;
}

void SPersonalUIRemoteArrow::Update()
{
	// What the Compass shows for its small arrow, from the same rules.
	const FACEPosition Player = PersonalUIWorld::Player();
	ArrowState = PersonalUICompass::Arrow(Player, ArrowTurn);
	const TOptional<double> Meters = PersonalUIMapDestination::DistanceMeters(Player);
	const int32 Whole = Meters.IsSet() ? FMath::RoundToInt32(Meters.GetValue()) : -1;
	const int32 Step = PersonalUIScale::Step();
	if (Whole != DistanceShown || Step != TextStep)
	{
		// Made again only when the shown whole meters or the step change.
		DistanceShown = Whole;
		TextStep = Step;
		Distance = PersonalUIMapDestination::DistanceText(Player);
		TextWidth = PersonalUIFonts::WidthPx(Distance, PersonalUIRemoteArrowData::TextSpec(), Step);
	}
}

void SPersonalUIRemoteArrow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	Update();
}

int32 SPersonalUIRemoteArrow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Step = PersonalUIScale::Step();
	const double F = double(Step) / 100.0;
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const FIntPoint Size = PersonalUIRemoteArrow::SizePx(Step);
	if (IsLineShown())
	{
		// Quick-show held: the box's thin line, so it can be found, also with nothing drawn in it.
		static const FSlateColorBrush White(FLinearColor::White);
		const float L = float(FMath::Max(1, PersonalUISizes::CssPx(1.f, Step)));
		const FLinearColor Line = PersonalUIPaint::ThinLine();
		const auto Bar = [&](float X, float Y, float W, float H)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(W, H) / Scale, FSlateLayoutTransform(FVector2f(X, Y) / Scale)), &White,
				ESlateDrawEffect::None, Line);
		};
		Bar(0.f, 0.f, float(Size.X), L);
		Bar(0.f, float(Size.Y) - L, float(Size.X), L);
		Bar(0.f, 0.f, L, float(Size.Y));
		Bar(float(Size.X) - L, 0.f, L, float(Size.Y));
	}
	if (ArrowState == PersonalUICompass::EArrow::None)
	{
		return LayerId + 1;
	}
	// The destination arrow at 3 times its size, from the Compass's code.
	SPersonalUICompass::PaintDestinationArrow(OutDrawElements, LayerId + 1, AllottedGeometry, ArrowMiddlePx(Step), ArrowTurn, ArrowState == PersonalUICompass::EArrow::Points,
		PersonalUIRemoteArrow::Factor * F);
	// The distance under it, centered, bold 18 with a dark edge (none where the destination cannot be pointed to).
	if (!Distance.IsEmpty())
	{
		const PersonalUIFonts::FSpec Spec = PersonalUIRemoteArrowData::TextSpec();
		FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
		Font.OutlineSettings.OutlineSize = FMath::Max(1, FMath::RoundToInt32(F));
		Font.OutlineSettings.OutlineColor = FLinearColor::Black;
		const int32 LineTop = PersonalUISizes::CssPx(PersonalUIRemoteArrow::ArrowBoxCss, Step);
		const int32 LineH = Size.Y - LineTop;
		const FVector2D At(FMath::RoundToDouble((Size.X - TextWidth) * 0.5), double(LineTop + PersonalUIFonts::LineTopPx(LineH, Spec, Step)));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 3, AllottedGeometry.ToPaintGeometry(FVector2f(Scale, Scale) / Scale, FSlateLayoutTransform(FVector2f(At) / Scale)),
			Distance, Font, ESlateDrawEffect::None, FLinearColor::FromSRGBColor(PersonalUIRemoteArrow::TextInk));
	}
	return LayerId + 4;
}
