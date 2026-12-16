#include "Personal/UI/PersonalUISplitWindow.h"
#include "Personal/UI/PersonalUIDesktopSpace.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SPanel.h"

namespace PersonalUISplitWindow
{
FIntPoint SizePx(int32 Step)
{
	return PersonalUITargetBar::SizePx(PersonalUITargetBar::EForm::Split, Step);
}

FIntPoint PlacePx(const FIntRect& SlotPx, FIntPoint Size, FIntPoint Screen, int32 Step)
{
	const int32 Gap = PersonalUISizes::CssPx(4.f, Step);
	FIntPoint At(SlotPx.Min.X, SlotPx.Max.Y + Gap);
	// No room under the item: above it.
	if (At.Y + Size.Y > Screen.Y)
	{
		At.Y = SlotPx.Min.Y - Gap - Size.Y;
	}
	// Near a screen edge: shifted to stay whole on screen.
	At.X = FMath::Clamp(At.X, 0, FMath::Max(0, Screen.X - Size.X));
	At.Y = FMath::Clamp(At.Y, 0, FMath::Max(0, Screen.Y - Size.Y));
	return At;
}

namespace
{
	struct FState
	{
		int32 StackGuid = 0;
		int32 Quantity = 0;
		FSlateRect Slot;
		TWeakPtr<SWidget> SlotWidget;
		FString Window;
		bool bWindowPinnedAtOpen = false;
		FString LastClose;
		const void* MenuHost = nullptr;
		TSharedPtr<SPersonalUITargetBar> Widget;
		TSharedPtr<SWidget> HostRoot;
		TWeakPtr<SConstraintCanvas> Layer;
		bool bListening = false;
		/** The host's place on screen when it was last arranged (desktop pixels), and the screen's size. */
		FVector2D Origin = FVector2D::ZeroVector;
		FIntPoint Screen = FIntPoint::ZeroValue;
		bool bArranged = false;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: split window %s"), *Text);
	}

	void Refresh()
	{
		if (State().Widget)
		{
			State().Widget->Refresh();
		}
	}

	int32 StackCount()
	{
		const PersonalUIBackpack::FItemPlace Place = PersonalUIBackpack::FindItem(PersonalUIBackpack::Current(), State().StackGuid);
		return Place.IsValid() ? Place.Item->Count : 0;
	}

	/** The screen the window is placed on: the host's last arrangement, else the desk's. */
	void ScreenNow(FVector2D& Origin, FIntPoint& Screen)
	{
		const FState& S = State();
		if (S.bArranged && S.Screen.X > 0)
		{
			Origin = S.Origin;
			Screen = S.Screen;
			return;
		}
		Origin = FVector2D::ZeroVector;
		Screen = PersonalUIWindows::Desk().GetScreen();
	}

	FSlateRect AbsOf(const TSharedPtr<SWidget>& Widget)
	{
		const FGeometry& G = Widget->GetTickSpaceGeometry();
		return FSlateRect(FVector2D(G.GetAbsolutePosition()), FVector2D(G.GetAbsolutePosition() + G.GetAbsoluteSize()));
	}

	/** The front-most window of the desk whose frame holds the point (a Backpack window or a pack window), or empty. */
	FString WindowAt(FVector2D Absolute)
	{
		const TArray<FString>& Order = PersonalUIWindows::Desk().Order();
		for (int32 I = Order.Num() - 1; I >= 0; --I)
		{
			const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Order[I]);
			if (Frame && Frame->GetTickSpaceGeometry().GetLayoutBoundingRect().ContainsPoint(Absolute))
			{
				return Order[I];
			}
		}
		return FString();
	}

	/** The slot that shows a stack: in the host where the menu opened first, else any page, else any pack window. */
	TSharedPtr<SWidget> FindSlot(int32 Guid, FString& OutWindow)
	{
		const void* MenuHost = State().MenuHost;
		TSharedPtr<SWidget> Any;
		FString AnyWindow;
		for (const TSharedRef<SPersonalUIBackpackPage>& Page : PersonalUIBackpack::Pages())
		{
			const TSharedPtr<SPersonalUIItemSlot> Slot = Page->FindItemSlot(Guid);
			if (!Slot)
			{
				continue;
			}
			const FString Window = WindowAt(AbsOf(Slot).GetCenter());
			if (Page->GetHost().Get() == MenuHost)
			{
				OutWindow = Window;
				return Slot;
			}
			if (!Any)
			{
				Any = Slot;
				AnyWindow = Window;
			}
		}
		for (const TSharedRef<SPersonalUIPackWindow>& Window : PersonalUIPackWindows::Windows())
		{
			const TSharedPtr<SPersonalUIItemSlot> Slot = Window->FindItemSlot(Guid);
			if (!Slot)
			{
				continue;
			}
			if (Window->GetHost().Get() == MenuHost)
			{
				OutWindow = Window->GetWindowId();
				return Slot;
			}
			if (!Any)
			{
				Any = Slot;
				AnyWindow = Window->GetWindowId();
			}
		}
		OutWindow = AnyWindow;
		return Any;
	}

	/** The window's piece over the whole screen: the window at its place, nothing else takes a press. */
	class SSplitHost : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(SSplitHost) {}
		SLATE_END_ARGS()

		SSplitHost() : Children(this) {}
		void Construct(const FArguments&, const TSharedRef<SPersonalUITargetBar>& InWindow)
		{
			SetVisibility(EVisibility::SelfHitTestInvisible);
			Window = InWindow;
			Children.Add(InWindow);
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
			FState& S = State();
			S.Origin = FVector2D(AllottedGeometry.GetAbsolutePosition());
			S.Screen = FIntPoint(FMath::RoundToInt(AllottedGeometry.GetAbsoluteSize().X), FMath::RoundToInt(AllottedGeometry.GetAbsoluteSize().Y));
			S.bArranged = true;
			// A closed window is not painted, so it does not tick: the host keeps it up to date.
			if (Window)
			{
				Window->Sync();
			}
		}

		virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override
		{
			if (!Window || !IsOpen() || !ArrangedChildren.Accepts(Window->GetVisibility()))
			{
				return;
			}
			const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
			// The host's top left on the desktop, as the rectangle (arranging runs in the window's space while painting).
			const FVector2D Origin = PersonalUIDesktopSpace::Origin(*this, AllottedGeometry);
			const FSlateRect R = RectAbsolute();
			ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Window.ToSharedRef(), (FVector2D(R.Left, R.Top) - Origin) / Scale, FVector2D(R.GetSize()) / Scale));
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual FChildren* GetChildren() override { return &Children; }
		virtual bool ComputeVolatility() const override { return SPanel::ComputeVolatility() || IsOpen(); }

	private:
		TSlotlessChildren<SWidget> Children;
		TSharedPtr<SPersonalUITargetBar> Window;
	};

	void EnsureListening()
	{
		FState& S = State();
		if (S.bListening || !S.HostRoot)
		{
			return;
		}
		S.bListening = true;
		// A press anywhere outside it closes it; on the stack's own slot only once it is a click (ItemClicked), so a drag carries
		// the quantity.
		PersonalUIControls::AddPressListener(S.HostRoot, [](FVector2D At)
		{
			const FState& St = State();
			if (St.StackGuid != 0 && !RectAbsolute().ContainsPoint(At) && !St.Slot.ContainsPoint(At))
			{
				Close(TEXT("a press outside it"));
			}
		});
	}
}

void NoteMenuHost(const void* Host)
{
	State().MenuHost = Host;
}

bool OpenAt(int32 InStack, const FSlateRect& SlotAbsolute, const FString& InWindow)
{
	const PersonalUIBackpack::FItemPlace Place = PersonalUIBackpack::FindItem(PersonalUIBackpack::Current(), InStack);
	if (!Place.IsValid() || Place.IsWorn() || Place.Item->Count < 2)
	{
		return false;
	}
	FState& S = State();
	S.StackGuid = InStack;
	S.Quantity = PersonalUITargetBar::StartQuantity(Place.Item->Count);
	S.Slot = SlotAbsolute;
	S.Window = InWindow;
	S.bWindowPinnedAtOpen = !InWindow.IsEmpty() && PersonalUIWindows::Desk().IsPinned(InWindow);
	S.LastClose.Reset();
	EnsureListening();
	Log(FString::Printf(TEXT("for '%s': %d of %d, under the slot at %.0f,%.0f (%s)"), *Place.Item->Tip, S.Quantity, Place.Item->Count, SlotAbsolute.Left, SlotAbsolute.Top,
		InWindow.IsEmpty() ? TEXT("no window") : *InWindow));
	Refresh();
	return true;
}

bool Open(int32 InStack)
{
	FString Window;
	const TSharedPtr<SWidget> Slot = FindSlot(InStack, Window);
	if (!Slot)
	{
		Log(FString::Printf(TEXT("not opened: no slot shows 0x%08X"), uint32(InStack)));
		return false;
	}
	if (!OpenAt(InStack, AbsOf(Slot), Window))
	{
		return false;
	}
	State().SlotWidget = Slot;
	return true;
}

void Close(const TCHAR* Why)
{
	FState& S = State();
	if (S.StackGuid == 0)
	{
		return;
	}
	S.StackGuid = 0;
	S.Quantity = 0;
	S.SlotWidget.Reset();
	S.Window.Reset();
	S.LastClose = Why;
	Log(FString::Printf(TEXT("closed (%s)"), Why));
	Refresh();
}

bool IsOpen()
{
	return State().StackGuid != 0;
}

int32 Stack()
{
	return State().StackGuid;
}

int32 AmountFor(int32 Guid)
{
	return Guid != 0 && Guid == State().StackGuid ? State().Quantity : 0;
}

int32 Quantity()
{
	return State().Quantity;
}

void SetQuantity(int32 InQuantity)
{
	FState& S = State();
	if (S.StackGuid == 0)
	{
		return;
	}
	// Stage D5 1b: the slider and the field follow it in the window's Sync; nothing is built again (a rebuild took the slider's
	// mouse capture away, so its thumb could not be dragged).
	S.Quantity = PersonalUITargetBar::ClampQuantity(InQuantity, StackCount());
}

int32 SetQuantityText(const FString& Text)
{
	FState& S = State();
	if (S.StackGuid != 0)
	{
		S.Quantity = PersonalUITargetBar::ParseQuantity(Text, StackCount(), S.Quantity);
		// The field shows the number the text came to (a number outside the range at its end, anything else the last one).
		if (S.Widget && S.Widget->GetNumber())
		{
			S.Widget->GetNumber()->SetText(FText::AsNumber(S.Quantity, &FNumberFormattingOptions::DefaultNoGrouping()));
		}
	}
	return S.Quantity;
}

bool CanSplit()
{
	const FState& S = State();
	return S.StackGuid != 0 && !PersonalUIBackpack::IsBusy() && PersonalUITargetBar::SplitPlace(PersonalUIBackpack::Current(), S.StackGuid).IsValid();
}

bool DoSplit()
{
	FState& S = State();
	if (!CanSplit())
	{
		return false;
	}
	const PersonalUITargetBar::FSplitPlace Place = PersonalUITargetBar::SplitPlace(PersonalUIBackpack::Current(), S.StackGuid);
	PersonalUIBackpack::FDropPlan Plan;
	PersonalUIBackpack::FStep Step;
	Step.Kind = PersonalUIBackpack::EStepKind::Split;
	Step.Item = S.StackGuid;
	Step.Target = Place.Pack;
	Step.Placement = Place.Placement;
	Step.Amount = S.Quantity;
	Plan.Steps.Add(Step);
	Log(FString::Printf(TEXT("split: %s"), *Step.Describe()));
	if (!PersonalUIBackpack::RunPlan(Plan))
	{
		return false;
	}
	Close(TEXT("split"));
	return true;
}

FString LastCloseReason()
{
	return State().LastClose;
}

FSlateRect RectAbsolute()
{
	const FState& S = State();
	if (S.StackGuid == 0)
	{
		return FSlateRect();
	}
	FVector2D Origin;
	FIntPoint Screen;
	ScreenNow(Origin, Screen);
	const int32 Step = PersonalUIScale::Step();
	const FIntPoint Size = SizePx(Step);
	const FIntRect SlotPx(FMath::RoundToInt(S.Slot.Left - Origin.X), FMath::RoundToInt(S.Slot.Top - Origin.Y), FMath::RoundToInt(S.Slot.Right - Origin.X),
		FMath::RoundToInt(S.Slot.Bottom - Origin.Y));
	const FIntPoint At = PlacePx(SlotPx, Size, Screen, Step);
	return FSlateRect(Origin.X + At.X, Origin.Y + At.Y, Origin.X + At.X + Size.X, Origin.Y + At.Y + Size.Y);
}

FSlateRect SlotAbsolute()
{
	return State().Slot;
}

FString WindowId()
{
	return State().Window;
}

TSharedPtr<SPersonalUITargetBar> Widget()
{
	return State().Widget;
}

TSharedRef<SWidget> Host()
{
	FState& S = State();
	if (!S.HostRoot)
	{
		SAssignNew(S.Widget, SPersonalUITargetBar).bSplitWindow(true);
		S.HostRoot = SNew(SPersonalUIScaler)[SNew(SSplitHost, S.Widget.ToSharedRef())];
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
		Close(TEXT("the new interface's layer went"));
		return;
	}
	if (S.Layer.Pin() == Layer)
	{
		return;
	}
	// Over every window (the ConfirmWindows are at 1000, the dragged item at 2000).
	Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(500)[Host()];
	S.Layer = Layer;
}

void Tick()
{
	FState& S = State();
	if (S.StackGuid == 0)
	{
		return;
	}
	// The stack left the inventory (or is no stack any more), or something else is selected.
	const PersonalUIBackpack::FItemPlace Place = PersonalUIBackpack::FindItem(PersonalUIBackpack::Current(), S.StackGuid);
	if (!Place.IsValid() || Place.Item->Count < 2)
	{
		Close(TEXT("the stack left"));
		return;
	}
	const FPersonalUITargetSelection Sel = PersonalUITargetBar::Selection();
	if (!Sel.bValid || Sel.Guid != S.StackGuid)
	{
		Close(TEXT("another selection"));
		return;
	}
	// The window under it closed or was pinned.
	if (!S.Window.IsEmpty())
	{
		const FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		if (!Desk.IsOpen(S.Window))
		{
			Close(TEXT("the window under it closed"));
			return;
		}
		if (Desk.IsPinned(S.Window) && !S.bWindowPinnedAtOpen)
		{
			Close(TEXT("the window under it was pinned"));
			return;
		}
	}
	// The slot it was opened under: gone (its window closed, a new page) or moved (the window moved or scrolled).
	if (S.SlotWidget.IsValid() || !S.Window.IsEmpty())
	{
		TSharedPtr<SWidget> Slot = S.SlotWidget.Pin();
		if (!Slot)
		{
			// Built again (another slot of its pack changed): the stack's slot now, in the same window.
			FString Window;
			Slot = FindSlot(S.StackGuid, Window);
			if (!Slot || Window != S.Window)
			{
				Close(TEXT("the window under it closed"));
				return;
			}
			S.SlotWidget = Slot;
		}
		const FSlateRect Now = AbsOf(Slot);
		if (FMath::Abs(Now.Left - S.Slot.Left) > 0.5f || FMath::Abs(Now.Top - S.Slot.Top) > 0.5f)
		{
			Close(TEXT("the window under it moved or scrolled"));
			return;
		}
	}
}

void Reset()
{
	FState& S = State();
	S.StackGuid = 0;
	S.Quantity = 0;
	S.SlotWidget.Reset();
	S.Window.Reset();
	S.LastClose.Reset();
	S.MenuHost = nullptr;
	Refresh();
}

FString Describe()
{
	const FState& S = State();
	if (S.StackGuid == 0)
	{
		return FString::Printf(TEXT("closed%s"), S.LastClose.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *S.LastClose));
	}
	const PersonalUIBackpack::FItemPlace Place = PersonalUIBackpack::FindItem(PersonalUIBackpack::Current(), S.StackGuid);
	const FSlateRect R = RectAbsolute();
	return FString::Printf(TEXT("open for '%s': %d of %d, Split %s; at %.0f,%.0f, %.0fx%.0f px; the slot at %.0f,%.0f to %.0f,%.0f; over '%s'"),
		Place.IsValid() ? *Place.Item->Tip : TEXT("?"), S.Quantity, StackCount(), CanSplit() ? TEXT("available") : TEXT("not available"),
		R.Left, R.Top, R.GetSize().X, R.GetSize().Y, S.Slot.Left, S.Slot.Top, S.Slot.Right, S.Slot.Bottom, *S.Window);
}
}
