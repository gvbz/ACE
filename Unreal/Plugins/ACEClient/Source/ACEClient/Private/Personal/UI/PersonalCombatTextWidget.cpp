#include "Personal/UI/PersonalCombatTextWidget.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "ACEClientSubsystem.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "ACEWorldEntityActor.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/GameInstance.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Layout/SConstraintCanvas.h"

namespace PersonalCombatTextViewData
{
	struct FState
	{
		TSharedPtr<SPersonalCombatText> Widget;
		TWeakPtr<SConstraintCanvas> Layer;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	AACEPlayerController* PlayerController()
	{
		UACEClientSubsystem* C = PersonalCreatureWatch::Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		return GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
	}

	/** A colour of the run, from the top (0) to the foot (1). */
	FLinearColor Mix(FColor Top, FColor Bottom, float T)
	{
		return FLinearColor(FColor(uint8(FMath::RoundToInt(FMath::Lerp(float(Top.R), float(Bottom.R), T))),
			uint8(FMath::RoundToInt(FMath::Lerp(float(Top.G), float(Bottom.G), T))), uint8(FMath::RoundToInt(FMath::Lerp(float(Top.B), float(Bottom.B), T)))));
	}

	FLinearColor Faded(FLinearColor Color, float Alpha)
	{
		Color.A *= Alpha;
		return Color;
	}
}

namespace PersonalCombatTextView
{
FLook LookOf(PersonalCombatText::EStyle Style)
{
	using namespace PersonalCombatTextViewData;
	using PersonalCombatText::EStyle;
	// Mockups_2026-12-13_combat_text_gradient.py, option 1 (Smooth): the face an even run from the top colour to the foot's. Edge (20, 14, 8).
	FLook L;
	L.Edge = FLinearColor(FColor(20, 14, 8));
	FColor Top(255, 236, 170), Bottom(176, 128, 52);
	switch (Style)
	{
	case EStyle::Critical:
		Top = FColor(255, 214, 110);
		Bottom = FColor(214, 62, 30);
		L.StrokeCss = 3.f;
		L.bGlow = true;
		L.Glow = FLinearColor(FColor(255, 120, 30));
		break;
	case EStyle::Player:
		Top = FColor(255, 130, 110);
		Bottom = FColor(170, 30, 26);
		break;
	case EStyle::Word:
		// Small capitals with 2 px between the letters at 15 px (133 thousandths of an em).
		L.LetterSpacing = 133;
		L.bCapitals = true;
		break;
	default:
		break;
	}
	L.Top = Top;
	L.Bottom = Bottom;
	return L;
}

float StartBottomPx(float AnchorY, bool bPlayer, TOptional<int32> BarTopPx, float BracketPx, int32 Step)
{
	const float Gap = GapCss * Step / 100.f;
	if (bPlayer)
	{
		return AnchorY - Gap;
	}
	return BarTopPx.IsSet() ? float(BarTopPx.GetValue()) - Gap : AnchorY - BracketPx - Gap;
}

TSharedRef<SPersonalCombatText> Widget()
{
	using namespace PersonalCombatTextViewData;
	if (!State().Widget)
	{
		SAssignNew(State().Widget, SPersonalCombatText);
		PersonalCombatText::SetAddedHook([]
		{
			if (State().Widget)
			{
				State().Widget->Wake();
			}
		});
		// The place above a monster when the client knows it was hit (kill fix).
		PersonalCombatText::SetPlaceHook([](int32 Guid)
		{
			FVector Top;
			AACEPlayerController* PC = PlayerController();
			return PC && PersonalCreatureWatch::WorldTop(PC, Guid, Top) ? TOptional<FVector>(Top) : TOptional<FVector>();
		});
	}
	return State().Widget.ToSharedRef();
}

void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer)
{
	using namespace PersonalCombatTextViewData;
	auto& S = State();
	if (const TSharedPtr<SConstraintCanvas> Old = S.Layer.Pin(); Old && S.Widget && Old != Layer)
	{
		Old->RemoveSlot(S.Widget.ToSharedRef());
	}
	if (!Layer)
	{
		S.Layer.Reset();
		return;
	}
	if (S.Layer.Pin() == Layer)
	{
		return;
	}
	// Beside the health bars (-2): under the target bar and the windows, over the world; added after the bars, so drawn over them.
	Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(-2)[Widget()];
	S.Layer = Layer;
}

void Reset()
{
	using namespace PersonalCombatTextViewData;
	if (State().Widget)
	{
		State().Widget->SetShownForTests(TOptional<TArray<SPersonalCombatText::FShown>>());
		State().Widget->ForgetPainted();
	}
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The widget

void SPersonalCombatText::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(false);
}

void SPersonalCombatText::Wake()
{
	if (!bAwake)
	{
		bAwake = true;
		SetCanTick(true);
		Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void SPersonalCombatText::Sleep()
{
	if (bAwake)
	{
		bAwake = false;
		SetCanTick(false);
		Shown.Reset();
		Painted.Reset();
		PersonalCombatText::PrunePlaces();
		Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void SPersonalCombatText::SetShownForTests(TOptional<TArray<FShown>> Items)
{
	TestShown = MoveTemp(Items);
	Shown = TestShown.IsSet() ? TestShown.GetValue() : TArray<FShown>();
}

void SPersonalCombatText::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	if (TestShown.IsSet())
	{
		Shown = TestShown.GetValue();
		return;
	}
	PersonalCombatText::Expire(PersonalCreatureWatch::Now());
	if (!PersonalCombatText::HasEntries())
	{
		Sleep();
		return;
	}
	Collect();
}

void SPersonalCombatText::Collect()
{
	using namespace PersonalCombatTextViewData;
	using namespace PersonalCombatText;
	Shown.Reset();
	AACEPlayerController* PC = PlayerController();
	UACEClientSubsystem* C = PersonalCreatureWatch::Client();
	const TSharedPtr<FACESession> Live = C ? C->GetSession() : nullptr;
	if (!IsInEffect() || !PC || !C || !Live || Live->GetState() != EACESessionState::InWorld || PC->IsWorldTransitionActive())
	{
		return;
	}
	const double Now = PersonalCreatureWatch::Now();
	const int32 Step = PersonalCombatTextView::DrawStep;
	const float Bracket = FPersonalNewInterface::SelectionCornerPx(PC->GetActionDeckBinder(), UWidgetLayoutLibrary::GetViewportScale(PC));
	const TArray<SPersonalHealthBars::FShown>& Bars = PersonalHealthBars::Widget()->GetShown();
	UWorld* World = PC->GetWorld();
	const int32 PlayerGuid = C->GetPlayerGuid();
	const AACEWorldEntityActor* PlayerActor = PersonalCreatureWatch::FindActor(World, PlayerGuid);
	FVector ViewLoc;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	const FVector From = PlayerActor ? PlayerActor->GetActorLocation() : ViewLoc;
	const float Metre = FMath::Max(PC->WorldScale, 1.f);
	TArray<int32> Targets;
	for (const FEntry& E : Entries())
	{
		Targets.AddUnique(E.Target);
	}
	PrunePlaces();
	for (const int32 Target : Targets)
	{
		const bool bPlayer = Target == PlayerTarget;
		FVector Top;
		if (bPlayer)
		{
			if (!PersonalCreatureWatch::WorldTop(PC, PlayerGuid, Top))
			{
				continue;
			}
		}
		else
		{
			// Follows the monster while it lives; from its death the place kept since it was hit, else the place the client still has for it.
			FACEWorldObject Object;
			const bool bAlive = PersonalCreatureWatch::FindObject(Target, Object) && !Object.bDying && !Object.IsCorpse();
			const bool bPlaced = PlaceOf(Target, bAlive, [PC, Target]
			{
				FVector Seen;
				return PersonalCreatureWatch::WorldTop(PC, Target, Seen) ? TOptional<FVector>(Seen) : TOptional<FVector>();
			}, Top);
			if (!bPlaced)
			{
				continue;
			}
			if (FVector::Dist(Top, From) / Metre > MaxDistanceM)
			{
				continue;
			}
		}
		FVector2D Anchor;
		if (!PersonalCreatureWatch::ProjectPx(PC, Top, Anchor))
		{
			continue;
		}
		TOptional<int32> BarTop;
		if (!bPlayer)
		{
			if (const SPersonalHealthBars::FShown* Bar = Bars.FindByPredicate([Target](const SPersonalHealthBars::FShown& B) { return B.Guid == Target; }))
			{
				BarTop = Bar->TopLeft.Y;
			}
		}
		const float Start = PersonalCombatTextView::StartBottomPx(float(Anchor.Y), bPlayer, BarTop, Bracket, Step);
		for (const FPlaced& P : Layout(Target, Now, Step))
		{
			const FEntry& E = Entries()[P.Index];
			FShown& S = Shown.AddDefaulted_GetRef();
			S.Text = E.Text;
			S.Style = E.Style;
			S.X = float(Anchor.X);
			S.Bottom = Start - P.OffsetPx;
			S.Alpha = P.Alpha;
			S.Target = Target;
			S.Serial = E.Serial;
		}
	}
}

int32 SPersonalCombatText::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalCombatTextViewData;
	if (Shown.IsEmpty() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return LayerId;
	}
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const int32 Step = PersonalCombatTextView::DrawStep;
	const float Px = Step / 100.f;
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	auto Absolute = [&AllottedGeometry, Scale](float X, float Y)
	{
		return FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(X, Y) / Scale));
	};
	const FLinearColor Clear(0.f, 0.f, 0.f, 0.f);
	const int32 Layer = LayerId + 1;
	for (const FShown& S : Shown)
	{
		// The run's check (kill fix): one log line per entry when it is first painted, while the test log is on.
		if (S.Serial > 0 && PersonalCombatText::IsTestLog() && !Painted.Contains(S.Serial))
		{
			if (Painted.Num() >= 256)
			{
				Painted.Reset();
			}
			Painted.Add(S.Serial);
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: combat text: painted entry %lld '%s' on 0x%08X at %.0f, %.0f px"), S.Serial, *S.Text, uint32(S.Target), S.X, S.Bottom);
		}
		const PersonalCombatTextView::FLook Look = PersonalCombatTextView::LookOf(S.Style);
		const int32 SizePx = PersonalCombatText::SizePx(S.Style, Step);
		const FString Text = Look.bCapitals ? S.Text.ToUpper() : S.Text;
		// Painted at scale 1 (PersonalUIPaint::Px): a font of size F is F / 0.75 pixels high.
		FSlateFontInfo Font = Style.Font(PersonalUISizes::EText::Title);
		Font.Size = SizePx * .75f;
		Font.LetterSpacing = Look.LetterSpacing;
		const int32 Stroke = FMath::Max(1, FMath::RoundToInt(Look.StrokeCss * Px));
		FSlateFontInfo Plain = Font;
		Plain.OutlineSettings = FFontOutlineSettings::NoOutline;
		Font.OutlineSettings.OutlineSize = Stroke;
		const FVector2D Size = Measure->Measure(Text, Font, 1.f);
		const float X0 = FMath::RoundToFloat(S.X - float(Size.X) * .5f);
		const float Y0 = FMath::RoundToFloat(S.Bottom - float(Size.Y));
		const float A = FMath::Clamp(S.Alpha, 0.f, 1.f);
		auto Draw = [&](const FSlateFontInfo& Info, float X, float Y, const FLinearColor& Fill, int32 At)
		{
			FSlateDrawElement::MakeText(OutDrawElements, At, PersonalUIPaint::Px(AllottedGeometry, X, Y, float(Size.X) + 2.f * Stroke + 16.f * Px, float(Size.Y)),
				Text, Info, ESlateDrawEffect::None, Fill);
		};
		// A critical hit's glow: three wide, faint edges (a wider outline moves the glyphs right by its extra width).
		if (Look.bGlow)
		{
			const TPair<float, float> Rings[] = {{9.f, .12f}, {6.f, .2f}, {3.f, .32f}};
			for (const TPair<float, float>& Ring : Rings)
			{
				const int32 Extra = FMath::Max(1, FMath::RoundToInt(Ring.Key * Px));
				FSlateFontInfo Glow = Font;
				Glow.OutlineSettings.OutlineSize = Stroke + Extra;
				Glow.OutlineSettings.OutlineColor = Faded(Look.Glow, Ring.Value * A);
				Draw(Glow, X0 - float(Extra), Y0, Clear, Layer);
			}
		}
		// Each pass takes two layers (an outlined text draws its edge, then its face one layer up).
		// The shadow: the edge's shape in black, 1 by 2 css px down and to the right.
		{
			const float Off = FMath::Max(1.f, FMath::RoundToFloat(Px));
			FSlateFontInfo Shadow = Font;
			const FLinearColor Black(0.f, 0.f, 0.f, .45f * A);
			Shadow.OutlineSettings.OutlineColor = Black;
			Draw(Shadow, X0 + Off, Y0 + 2.f * Off, Black, Layer + 2);
		}
		// The edge, with the foot's colour as its face; then the face's even run over it: one band per pixel row from the top of the glyphs to
		// their foot, each the face clipped to its row (no texture, no font material); above the top the top's colour, below the foot the foot's.
		Font.OutlineSettings.OutlineColor = Faded(Look.Edge, A);
		Draw(Font, X0, Y0, Faded(FLinearColor(Look.Bottom), A), Layer + 4);
		// The baseline of the outlined text: an outline moves the glyphs down by its width.
		const float Baseline = Y0 + float(Stroke) + float(Measure->GetMaxCharacterHeight(Plain, 1.f)) + float(Measure->GetBaseline(Plain, 1.f));
		const float Foot = FMath::RoundToFloat(Baseline);
		const float Top = FMath::Min(Foot - 1.f, FMath::RoundToFloat(Baseline - PersonalCombatTextView::GlyphTopShare * SizePx));
		FSlateFontInfo Face = Font;
		Face.OutlineSettings.OutlineColor = Clear;
		const float Left = X0 - 4.f * Stroke, Right = X0 + float(Size.X) + 4.f * Stroke;
		auto Band = [&](float From, float To, const FLinearColor& Fill)
		{
			if (To <= From)
			{
				return;
			}
			OutDrawElements.PushClip(FSlateClippingZone(FSlateRect(Absolute(Left, From), Absolute(Right, To))));
			Draw(Face, X0, Y0, Faded(Fill, A), Layer + 6);
			OutDrawElements.PopClip();
		};
		Band(FMath::Min(Y0, Top) - 4.f * Stroke, Top, FLinearColor(Look.Top));
		const float Rows = Foot - Top;
		for (float Y = Top; Y < Foot; Y += 1.f)
		{
			Band(Y, Y + 1.f, Mix(Look.Top, Look.Bottom, (Y + .5f - Top) / Rows));
		}
		Band(Foot, FMath::Max(Y0 + float(Size.Y), Foot) + 4.f * Stroke, FLinearColor(Look.Bottom));
	}
	return Layer + 8;
}
