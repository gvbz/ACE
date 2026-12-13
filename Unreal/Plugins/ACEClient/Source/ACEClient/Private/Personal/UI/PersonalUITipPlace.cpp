#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/ICursor.h"
#include "HAL/IConsoleManager.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SWidget.h"

namespace PersonalUITipPlace
{
namespace
{
	struct FState
	{
		TOptional<FVector2D> TestReach;
		/** The cursor widget measured last, at this size and scale, and its reach. */
		TWeakPtr<SWidget> Widget;
		FVector2D Desired = FVector2D::ZeroVector;
		float Scale = 0.f;
		FVector2D Reach = FVector2D::ZeroVector;
		int32 Measures = 0;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	/** The first picture (SImage) with a size in a widget, in the root's space. */
	bool FindPicture(const FArrangedWidget& Arranged, FSlateRect& Out, int32 Depth)
	{
		static const FName Image(TEXT("SImage"));
		if (Arranged.Widget->GetType() == Image && Arranged.Geometry.GetLocalSize().X > 0.f && Arranged.Geometry.GetLocalSize().Y > 0.f)
		{
			Out = Arranged.Geometry.GetLayoutBoundingRect();
			return true;
		}
		if (Depth >= 12)
		{
			return false;
		}
		FArrangedChildren Children(EVisibility::All);
		Arranged.Widget->ArrangeChildren(Arranged.Geometry, Children);
		for (int32 I = 0; I < Children.Num(); ++I)
		{
			if (FindPicture(Children[I], Out, Depth + 1))
			{
				return true;
			}
		}
		return false;
	}

	float SoftwareCursorScale()
	{
		static const IConsoleVariable* Scale = IConsoleManager::Get().FindConsoleVariable(TEXT("Slate.SoftwareCursorScale"));
		return Scale ? FMath::Max(0.01f, Scale->GetFloat()) : 1.f;
	}
}

FVector2D OffsetFor(FVector2D ReachPx, int32 Step)
{
	const double Gap = double(PersonalUISizes::CssPx(GapCss, Step));
	return FVector2D(FMath::CeilToDouble(FMath::Max(0.0, ReachPx.X)) + Gap, FMath::CeilToDouble(FMath::Max(0.0, ReachPx.Y)) + Gap);
}

FVector2D ReachOf(const TSharedRef<SWidget>& CursorWidget, float SoftwareScale)
{
	// As FSlateUser::DrawCursor lays it out: the widget at its desired size, its middle on the pointer.
	CursorWidget->SlatePrepass(1.f);
	const FVector2D Desired = FVector2D(CursorWidget->GetDesiredSize());
	const FVector2D Middle = Desired * 0.5;
	FVector2D Reach = Middle;
	FSlateRect Picture;
	if (Desired.X > 0.0 && Desired.Y > 0.0
		&& FindPicture(FArrangedWidget(CursorWidget, FGeometry::MakeRoot(FVector2f(Desired), FSlateLayoutTransform())), Picture, 0))
	{
		Reach = FVector2D(double(Picture.Right) - Middle.X, double(Picture.Bottom) - Middle.Y);
	}
	return FVector2D(FMath::Max(0.0, Reach.X), FMath::Max(0.0, Reach.Y)) * double(SoftwareScale);
}

FVector2D CursorReachPx()
{
	FState& S = State();
	if (S.TestReach.IsSet())
	{
		return S.TestReach.GetValue();
	}
	if (!FSlateApplication::IsInitialized())
	{
		return FVector2D::ZeroVector;
	}
	const TSharedPtr<ICursor> Cursor = FSlateApplication::Get().GetPlatformCursor();
	UGameViewportClient* Viewport = GEngine ? GEngine->GameViewport.Get() : nullptr;
	if (Viewport && Viewport->GetIsUsingSoftwareCursorWidgets())
	{
		TSharedPtr<SWidget> Widget = Cursor ? Viewport->GetSoftwareCursorWidget(Cursor->GetType()) : nullptr;
		if (!Widget)
		{
			Widget = Viewport->GetSoftwareCursorWidget(EMouseCursor::Default);
		}
		if (Widget)
		{
			// Measured again only for another widget, size or scale (the Cursor size option, another cursor kind): a tooltip that follows
			// the pointer asks every frame.
			const float Scale = SoftwareCursorScale();
			const FVector2D Desired = FVector2D(Widget->GetDesiredSize());
			if (S.Widget.Pin() != Widget || S.Desired != Desired || S.Scale != Scale || Desired.IsZero())
			{
				S.Reach = ReachOf(Widget.ToSharedRef(), Scale);
				S.Widget = Widget;
				S.Desired = FVector2D(Widget->GetDesiredSize());
				S.Scale = Scale;
				++S.Measures;
			}
			return S.Reach;
		}
	}
	// No software cursor: the system's own, its hot spot at its top left.
	if (Cursor)
	{
		int32 W = 0, H = 0;
		Cursor->GetSize(W, H);
		return FVector2D(double(FMath::Max(0, W)), double(FMath::Max(0, H)));
	}
	return FVector2D::ZeroVector;
}

FVector2D OffsetPx(int32 Step)
{
	return OffsetFor(CursorReachPx(), Step);
}

void SetCursorReachForTests(TOptional<FVector2D> ReachPx)
{
	State().TestReach = ReachPx;
}

int32 MeasureCount()
{
	return State().Measures;
}

FString Describe()
{
	const int32 Step = PersonalUIScale::Step();
	const FVector2D Reach = CursorReachPx(), Offset = OffsetFor(Reach, Step);
	return FString::Printf(TEXT("cursor reach %.0f by %.0f px right of and below the pointer; tooltips open %.0f right and %.0f below it (gap %d px at %d%%)"),
		Reach.X, Reach.Y, Offset.X, Offset.Y, PersonalUISizes::CssPx(GapCss, Step), Step);
}

namespace
{
	FAutoConsoleCommand Command(TEXT("personal.UI.TipPlace"), TEXT("New interface: logs the cursor's size as drawn and where tooltips open from the pointer."),
		FConsoleCommandDelegate::CreateLambda([] { UE_LOG(LogTemp, Display, TEXT("PersonalUI: tip place: %s"), *Describe()); }));
}
}
