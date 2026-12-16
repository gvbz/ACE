#include "Personal/UI/PersonalUIAmountWindow.h"
#include "Personal/UI/PersonalUIDesktopSpace.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISplitWindow.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SPanel.h"

namespace PersonalUIAmountWindow
{
namespace
{
	struct FState
	{
		TSharedPtr<SWidget> Piece;
		FIntPoint Size = FIntPoint::ZeroValue;
		FSlateRect Slot;
		const void* Owner = nullptr;
		TSharedPtr<SWidget> HostRoot;
		TSharedPtr<class SAmountHost> HostPanel;
		TWeakPtr<SConstraintCanvas> Layer;
		/** The host's place on screen when it was last arranged (desktop pixels), and the screen's size. */
		FVector2D Origin = FVector2D::ZeroVector;
		FIntPoint Screen = FIntPoint::ZeroValue;
		bool bArranged = false;
		TOptional<FIntPoint> TestScreen;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void ScreenNow(FVector2D& Origin, FIntPoint& Screen)
	{
		const FState& S = State();
		if (S.TestScreen.IsSet())
		{
			Origin = FVector2D::ZeroVector;
			Screen = S.TestScreen.GetValue();
			return;
		}
		if (S.bArranged && S.Screen.X > 0)
		{
			Origin = S.Origin;
			Screen = S.Screen;
			return;
		}
		Origin = FVector2D::ZeroVector;
		Screen = PersonalUIWindows::Desk().GetScreen();
	}

	/** The box's piece over the whole screen: the box at its place, nothing else takes a press. */
	class SAmountHost : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(SAmountHost) {}
		SLATE_END_ARGS()

		SAmountHost() : Children(this) {}
		void Construct(const FArguments&)
		{
			SetVisibility(EVisibility::SelfHitTestInvisible);
		}

		/** The piece shown (null: none). Only here are the host's children changed. */
		void SetPiece(const TSharedPtr<SWidget>& InPiece)
		{
			if (Shown == InPiece)
			{
				return;
			}
			Children.Empty();
			Shown = InPiece;
			if (Shown)
			{
				Children.Add(Shown.ToSharedRef());
			}
			Invalidate(EInvalidateWidgetReason::ChildOrder);
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
			FState& S = State();
			S.Origin = FVector2D(AllottedGeometry.GetAbsolutePosition());
			S.Screen = FIntPoint(FMath::RoundToInt(AllottedGeometry.GetAbsoluteSize().X), FMath::RoundToInt(AllottedGeometry.GetAbsoluteSize().Y));
			S.bArranged = true;
		}

		virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override
		{
			if (!Shown || !ArrangedChildren.Accepts(Shown->GetVisibility()))
			{
				return;
			}
			const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
			// The host's top left on the desktop, as the rectangle (arranging runs in the window's space while painting).
			const FVector2D Origin = PersonalUIDesktopSpace::Origin(*this, AllottedGeometry);
			const FSlateRect R = RectAbsolute();
			ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Shown.ToSharedRef(), (FVector2D(R.Left, R.Top) - Origin) / Scale, FVector2D(R.GetSize()) / Scale));
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual FChildren* GetChildren() override { return &Children; }
		virtual bool ComputeVolatility() const override { return SPanel::ComputeVolatility() || Shown.IsValid(); }

	private:
		TSlotlessChildren<SWidget> Children;
		TSharedPtr<SWidget> Shown;
	};
}

void Show(const TSharedRef<SWidget>& InPiece, FIntPoint SizePx, const FSlateRect& InSlot, const void* InOwner)
{
	FState& S = State();
	S.Piece = InPiece;
	S.Size = SizePx;
	S.Slot = InSlot;
	S.Owner = InOwner;
	if (S.HostPanel)
	{
		S.HostPanel->SetPiece(S.Piece);
	}
}

void SetSlot(const FSlateRect& InSlot, const void* InOwner)
{
	FState& S = State();
	if (!S.Piece || S.Owner != InOwner || S.Slot == InSlot)
	{
		return;
	}
	S.Slot = InSlot;
	if (S.HostPanel)
	{
		S.HostPanel->Invalidate(EInvalidateWidgetReason::Layout);
	}
}

void Hide(const void* InOwner)
{
	FState& S = State();
	if (!S.Piece || (InOwner && S.Owner != InOwner))
	{
		return;
	}
	S.Piece.Reset();
	S.Owner = nullptr;
	if (S.HostPanel)
	{
		S.HostPanel->SetPiece(nullptr);
	}
}

bool IsShown()
{
	return State().Piece.IsValid();
}

TSharedPtr<SWidget> Piece()
{
	return State().Piece;
}

const void* Owner()
{
	return State().Owner;
}

FSlateRect RectAbsolute()
{
	const FState& S = State();
	if (!S.Piece)
	{
		return FSlateRect();
	}
	FVector2D Origin;
	FIntPoint Screen;
	ScreenNow(Origin, Screen);
	const FIntRect SlotPx(FMath::RoundToInt(S.Slot.Left - Origin.X), FMath::RoundToInt(S.Slot.Top - Origin.Y), FMath::RoundToInt(S.Slot.Right - Origin.X),
		FMath::RoundToInt(S.Slot.Bottom - Origin.Y));
	const FIntPoint At = PersonalUISplitWindow::PlacePx(SlotPx, S.Size, Screen, PersonalUIScale::Step());
	return FSlateRect(Origin.X + At.X, Origin.Y + At.Y, Origin.X + At.X + S.Size.X, Origin.Y + At.Y + S.Size.Y);
}

FSlateRect SlotAbsolute()
{
	return State().Slot;
}

TSharedRef<SWidget> Host()
{
	FState& S = State();
	if (!S.HostRoot)
	{
		S.HostRoot = SNew(SPersonalUIScaler)[SAssignNew(S.HostPanel, SAmountHost)];
		S.HostPanel->SetPiece(S.Piece);
	}
	return S.HostRoot.ToSharedRef();
}

void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer)
{
	FState& S = State();
	if (const TSharedPtr<SConstraintCanvas> Old = S.Layer.Pin(); Old && S.HostRoot && Old != Layer)
	{
		Old->RemoveSlot(S.HostRoot.ToSharedRef());
	}
	if (!Layer)
	{
		S.Layer.Reset();
		S.bArranged = false;
		Hide(nullptr);
		return;
	}
	if (S.Layer.Pin() == Layer)
	{
		return;
	}
	// Over every window, as the split window (the question windows are at 1000, the dragged item at 2000).
	Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(500)[Host()];
	S.Layer = Layer;
}

void SetScreenForTests(TOptional<FIntPoint> Screen)
{
	State().TestScreen = Screen;
}

void Reset()
{
	Hide(nullptr);
	State().TestScreen.Reset();
}
}
