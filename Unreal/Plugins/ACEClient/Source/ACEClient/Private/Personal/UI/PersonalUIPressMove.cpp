#include "Personal/UI/PersonalUIPressMove.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Framework/Application/SlateApplication.h"

namespace PersonalUIPressMove
{
namespace
{
	struct FPending
	{
		FString Id;
		FVector2D DownAt = FVector2D::ZeroVector;
		bool bMoving = false;
		TFunction<void()> ReleaseCaptureForTests;
	};

	FPending& Pending()
	{
		static FPending P;
		return P;
	}

	void Reset()
	{
		FPending& P = Pending();
		P.Id.Reset();
		P.bMoving = false;
	}
}

int32 ThresholdPx()
{
	return FMath::Max(1, PersonalUISizes::CssPx(4.f, PersonalUIScale::Step()));
}

void OnPreviewPress(const FString& WindowId, FVector2D At, bool bInResizeZone)
{
	Reset();
	const FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const FPersonalUIWindowSpec* Spec = Desk.FindSpec(WindowId);
	// Quick-show: the parts let the press through and the frame moves at once. A resize edge is the frame's own.
	if (!Spec || !Spec->bMoveFromAnywhere || bInResizeZone || Desk.Options.bQuickShow || !Desk.CanManipulate(WindowId) || !Desk.GetDragging().IsEmpty())
	{
		return;
	}
	FPending& P = Pending();
	P.Id = WindowId;
	P.DownAt = At;
}

bool Move(FVector2D At, bool bShift)
{
	FPending& P = Pending();
	if (P.Id.IsEmpty())
	{
		return false;
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (!P.bMoving)
	{
		// The frame took the press itself (nothing under it did) and moves the window as before.
		if (!Desk.GetDragging().IsEmpty() || !Desk.CanManipulate(P.Id) || !PersonalUIWindows::IsOpen(P.Id))
		{
			Reset();
			return false;
		}
		if (FVector2D::Distance(At, P.DownAt) < float(ThresholdPx()))
		{
			return false;
		}
		// Past the threshold: the part lets go of the press (its capture lost: no click), and the window moves.
		if (P.ReleaseCaptureForTests)
		{
			P.ReleaseCaptureForTests();
		}
		else if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().ReleaseAllPointerCapture();
		}
		if (!Desk.BeginDrag(P.Id, EPersonalUIZone::Move))
		{
			Reset();
			return false;
		}
		P.bMoving = true;
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s: a drag on its content moves it"), *P.Id);
	}
	if (!Desk.CanManipulate(P.Id))
	{
		// The UI was locked during the drag: it ends where it is.
		Release();
		return true;
	}
	const FVector2D Delta = At - P.DownAt;
	Desk.DragTo(FIntPoint(FMath::RoundToInt(Delta.X), FMath::RoundToInt(Delta.Y)), bShift);
	return true;
}

bool Release()
{
	FPending& P = Pending();
	const bool bMoved = P.bMoving;
	if (bMoved)
	{
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		const FString Id = P.Id;
		Desk.EndDrag();
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s moved (a drag on its content)"), *PersonalUIWindows::Describe(Id));
	}
	Reset();
	return bMoved;
}

void Cancel()
{
	if (Pending().bMoving)
	{
		PersonalUIWindows::Desk().EndDrag();
	}
	Reset();
}

bool IsArmed()
{
	return !Pending().Id.IsEmpty();
}

void SetReleaseCaptureForTests(TFunction<void()> Release)
{
	Pending().ReleaseCaptureForTests = MoveTemp(Release);
}
}
