#include "Personal/UI/PersonalUIBusyCursor.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SWidget.h"

namespace PersonalUIBusyCursor
{
namespace
{
	struct FState
	{
		bool bOn = false;
		TWeakObjectPtr<UGameViewportClient> Viewport;
		TMap<EMouseCursor::Type, TSharedPtr<SWidget>> Kept;
	};

	FState& State()
	{
		static FState S;
		return S;
	}
}

const TArray<EMouseCursor::Type>& Kinds()
{
	static const TArray<EMouseCursor::Type> K = {
		EMouseCursor::Default, EMouseCursor::CardinalCross, EMouseCursor::ResizeUpDown, EMouseCursor::ResizeLeftRight,
		EMouseCursor::ResizeSouthEast, EMouseCursor::ResizeSouthWest, EMouseCursor::Hand, EMouseCursor::GrabHand,
		EMouseCursor::GrabHandClosed, EMouseCursor::TextEditBeam, EMouseCursor::Crosshairs, EMouseCursor::SlashedCircle};
	return K;
}

bool Apply(UGameViewportClient* Viewport, const TSharedPtr<SWidget>& Busy, bool bOn)
{
	FState& S = State();
	if (bOn == S.bOn)
	{
		return false;
	}
	if (bOn)
	{
		if (!Viewport || !Busy)
		{
			return false;
		}
		S.Kept.Reset();
		S.Viewport = Viewport;
		for (const EMouseCursor::Type Kind : Kinds())
		{
			if (const TSharedPtr<SWidget> Own = Viewport->GetSoftwareCursorWidget(Kind))
			{
				S.Kept.Add(Kind, Own);
				Viewport->SetSoftwareCursorWidget(Kind, Busy);
			}
		}
		S.bOn = true;
		return true;
	}
	// Back to each kind's own widget (on the viewport the hourglass was put on).
	if (UGameViewportClient* On = S.Viewport.Get())
	{
		for (const TPair<EMouseCursor::Type, TSharedPtr<SWidget>>& Pair : S.Kept)
		{
			On->SetSoftwareCursorWidget(Pair.Key, Pair.Value);
		}
	}
	S.Kept.Reset();
	S.Viewport.Reset();
	S.bOn = false;
	return true;
}

bool IsOn()
{
	return State().bOn;
}

void ResetForTests()
{
	FState& S = State();
	S.Kept.Reset();
	S.Viewport.Reset();
	S.bOn = false;
}
}
