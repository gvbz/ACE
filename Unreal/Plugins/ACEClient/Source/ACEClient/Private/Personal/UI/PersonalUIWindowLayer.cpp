#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPressMove.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Brushes/SlateColorBrush.h"
#include "Dom/JsonObject.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/WidgetPath.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SOverlay.h"

const FName SPersonalUIFrameWindow::WindowTag(TEXT("PersonalUIFrameWindow"));

namespace
{
	const FSlateBrush* WhiteBrush()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	const TCHAR* ZoneName(EPersonalUIZone Zone)
	{
		switch (Zone)
		{
		case EPersonalUIZone::Move: return TEXT("moved");
		case EPersonalUIZone::None: case EPersonalUIZone::Body: return TEXT("pressed");
		default: return TEXT("resized");
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Frame window

SPersonalUIFrameWindow::~SPersonalUIFrameWindow()
{
	PersonalUIScale::OnChanged().Remove(ScaleChanged);
}

void SPersonalUIFrameWindow::Construct(const FArguments& InArgs)
{
	Id = InArgs._Id;
	ForceButtonLook = InArgs._ForceButtonLook;
	Content = InArgs._Content.Widget;
	SetTag(WindowTag);
	SetVisibility(EVisibility::SelfHitTestInvisible);
	Build();
	ScaleChanged = PersonalUIScale::OnChanged().AddSP(this, &SPersonalUIFrameWindow::Build);
}

void SPersonalUIFrameWindow::Build()
{
	const FPersonalUIWindowSpec* Spec = PersonalUIWindows::Desk().FindSpec(Id);
	if (!Spec || !Content)
	{
		return;
	}
	const FString WindowId = Id;
	if (Spec->bOwnLook)
	{
		// Stage D4: a window that draws itself (a pack window): the content over the whole window, no stage C look.
		Window.Reset();
		TSharedRef<SWidget> Inside = Content.ToSharedRef();
		if (Spec->bKeyOnly)
		{
			// Fixes A: a window moved only with the key (the chat windows). While the key is held a catcher lies over the whole content:
			// it is what the pointer hits, so the content gets no press, hover or wheel, and the press and the cursor question come up to
			// this frame window, which moves or sizes by the desk's zone. Without the key it is collapsed and the content is as always.
			const TSharedRef<SWidget> Catcher = PersonalUIHit::Blocker(SNullWidget::NullWidget);
			Catcher->SetVisibility(TAttribute<EVisibility>::CreateLambda([WindowId]
			{
				return PersonalUIWindows::Desk().CanManipulate(WindowId) ? EVisibility::Visible : EVisibility::Collapsed;
			}));
			KeyCatcher = Catcher;
			Inside = SNew(SOverlay) + SOverlay::Slot()[Content.ToSharedRef()] + SOverlay::Slot()[Catcher];
		}
		ChildSlot
		[
			SNew(SBox)
			.WidthOverride_Lambda([WindowId] { return PersonalUIScale::Units(PersonalUIWindows::Desk().Rect(WindowId).Width()); })
			.HeightOverride_Lambda([WindowId] { return PersonalUIScale::Units(PersonalUIWindows::Desk().Rect(WindowId).Height()); })
			[
				Inside
			]
		];
		return;
	}
	// The main menu window (stage D1): its body starts under its tab rows, and the rows' lines run over the frame. It has no Pin,
	// so its chrome is never hidden, and its content has its own blockers.
	TFunction<int32(int32)> BodyTop = Spec->BodyTopPx;
	TFunction<TArray<int32>(int32)> BandLines = Spec->BandLinesPx;
	const TAttribute<bool> ChromeHidden = Spec->bMainMenu ? TAttribute<bool>()
		: TAttribute<bool>::CreateLambda([WindowId] { return !PersonalUIWindows::Desk().IsChromeShown(WindowId); });
	ChildSlot
	[
		SAssignNew(Window, SPersonalUIWindow)
		.bFullFrame(Spec->bFullFrame)
		.bMainWindowOpacity(Spec->bMainMenu)
		.BodyTopPx_Lambda([BodyTop] { return BodyTop ? BodyTop(PersonalUIScale::Step()) : 0; })
		.BandLinesPx_Lambda([BandLines]
		{
			return BandLines ? BandLines(PersonalUIScale::Step()) : TArray<int32>();
		})
		.Title(FText::FromString(Spec->Title))
		.bClose(Spec->bClose)
		.bPin(Spec->bPin)
		.bPinned_Lambda([WindowId] { return PersonalUIWindows::Desk().IsPinned(WindowId); })
		.bChromeHidden(ChromeHidden)
		.ForceButtonLook(ForceButtonLook)
		.OnClose_Lambda([WindowId] { PersonalUIWindows::Close(WindowId, TEXT("close")); })
		.OnPin_Lambda([WindowId] { PersonalUIWindows::SetPinned(WindowId, !PersonalUIWindows::Desk().IsPinned(WindowId)); })
		[
			// The content gets the inside's size and lays itself out again when it changes.
			SNew(SBox)
			.WidthOverride_Lambda([WindowId] { return PersonalUIScale::Units(PersonalUIWindows::Desk().InsidePx(WindowId).X); })
			.HeightOverride_Lambda([WindowId] { return PersonalUIScale::Units(PersonalUIWindows::Desk().InsidePx(WindowId).Y); })
			[
				Content.ToSharedRef()
			]
		]
	];
}

FIntPoint SPersonalUIFrameWindow::LocalPx(const FGeometry& Geometry, FVector2D Absolute)
{
	const FVector2D Local = Geometry.AbsoluteToLocal(Absolute) * Geometry.Scale;
	return FIntPoint(FMath::FloorToInt(Local.X), FMath::FloorToInt(Local.Y));
}

EMouseCursor::Type SPersonalUIFrameWindow::CursorFor(EPersonalUIZone Zone)
{
	switch (Zone)
	{
	case EPersonalUIZone::Move: return EMouseCursor::CardinalCross;
	case EPersonalUIZone::Left: case EPersonalUIZone::Right: return EMouseCursor::ResizeLeftRight;
	case EPersonalUIZone::Top: case EPersonalUIZone::Bottom: return EMouseCursor::ResizeUpDown;
	case EPersonalUIZone::TopLeft: case EPersonalUIZone::BottomRight: return EMouseCursor::ResizeSouthEast;
	case EPersonalUIZone::TopRight: case EPersonalUIZone::BottomLeft: return EMouseCursor::ResizeSouthWest;
	default: return EMouseCursor::Default;
	}
}

FReply SPersonalUIFrameWindow::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// A press anywhere on the window brings it to the front.
	PersonalUIWindows::Raise(Id);
	// 2026-11-29: unlocked, a drag that starts on a part of such a window moves it (PersonalUIPressMove.h); the part keeps the press.
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const EPersonalUIZone Zone = PersonalUIWindows::Desk().ZoneAt(Id, LocalPx(MyGeometry, MouseEvent.GetScreenSpacePosition()));
		PersonalUIPressMove::OnPreviewPress(Id, MouseEvent.GetScreenSpacePosition(), Zone != EPersonalUIZone::Body && Zone != EPersonalUIZone::Move && Zone != EPersonalUIZone::None);
	}
	return FReply::Unhandled();
}

FReply SPersonalUIFrameWindow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const EPersonalUIZone Zone = Desk.ZoneAt(Id, LocalPx(MyGeometry, MouseEvent.GetScreenSpacePosition()));
	if (Zone == EPersonalUIZone::Body)
	{
		// The content's own press (the blocker keeps it from the world).
		return FReply::Unhandled();
	}
	if (Zone == EPersonalUIZone::Move && IsOverOwnPiece(MouseEvent.GetScreenSpacePosition()))
	{
		// 2026-11-30: a piece the content keeps out of the move band (the trade window's arrows): no move starts on it.
		return FReply::Handled();
	}
	if (!Desk.BeginDrag(Id, Zone))
	{
		return FReply::Handled();
	}
	DownAt = MouseEvent.GetScreenSpacePosition();
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPersonalUIFrameWindow::OnMouseMove(const FGeometry&, const FPointerEvent& MouseEvent)
{
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (!HasMouseCapture() || Desk.GetDragging() != Id)
	{
		return FReply::Unhandled();
	}
	if (!Desk.CanManipulate(Id))
	{
		// Quick-show was let go, or the UI was locked, during the drag: it ends where it is.
		FinishDrag();
		return FReply::Handled().ReleaseMouseCapture();
	}
	const FVector2D Delta = MouseEvent.GetScreenSpacePosition() - DownAt;
	Desk.DragTo(FIntPoint(FMath::RoundToInt(Delta.X), FMath::RoundToInt(Delta.Y)), MouseEvent.IsShiftDown());
	return FReply::Handled();
}

FReply SPersonalUIFrameWindow::OnMouseButtonUp(const FGeometry&, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || PersonalUIWindows::Desk().GetDragging() != Id)
	{
		return FReply::Unhandled();
	}
	FinishDrag();
	return FReply::Handled().ReleaseMouseCapture();
}

void SPersonalUIFrameWindow::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	if (PersonalUIWindows::Desk().GetDragging() == Id)
	{
		FinishDrag();
	}
	SCompoundWidget::OnMouseCaptureLost(CaptureLostEvent);
}

void SPersonalUIFrameWindow::FinishDrag()
{
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const EPersonalUIZone Zone = Desk.GetDragZone();
	Desk.EndDrag();
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s %s"), *PersonalUIWindows::Describe(Id), ZoneName(Zone));
}

bool SPersonalUIFrameWindow::IsOverOwnPiece(FVector2D Absolute) const
{
	for (const TWeakPtr<SWidget>& Weak : OwnPieces)
	{
		if (const TSharedPtr<SWidget> Piece = Weak.Pin(); Piece && Piece->GetVisibility() != EVisibility::Collapsed && Piece->GetVisibility() != EVisibility::Hidden
			&& Piece->GetTickSpaceGeometry().IsUnderLocation(Absolute))
		{
			return true;
		}
	}
	return false;
}

FCursorReply SPersonalUIFrameWindow::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	const FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (Desk.GetDragging() == Id)
	{
		return FCursorReply::Cursor(CursorFor(Desk.GetDragZone()));
	}
	if (Window)
	{
		for (const TSharedPtr<SPersonalUIWindowButton>& Button : {Window->GetCloseButton(), Window->GetPinButton()})
		{
			if (Button && Button->IsHovered())
			{
				return FCursorReply::Cursor(EMouseCursor::Default);
			}
		}
	}
	for (const TWeakPtr<SWidget>& Weak : OwnButtons)
	{
		if (const TSharedPtr<SWidget> Button = Weak.Pin(); Button && Button->IsHovered())
		{
			return FCursorReply::Cursor(EMouseCursor::Default);
		}
	}
	if (IsOverOwnPiece(CursorEvent.GetScreenSpacePosition()))
	{
		return FCursorReply::Cursor(EMouseCursor::Default);
	}
	const EPersonalUIZone Zone = Desk.ZoneAt(Id, LocalPx(MyGeometry, CursorEvent.GetScreenSpacePosition()));
	return Zone == EPersonalUIZone::Body || Zone == EPersonalUIZone::None ? FCursorReply::Unhandled() : FCursorReply::Cursor(CursorFor(Zone));
}

// ---------------------------------------------------------------------------------------------------------------------------
// Desk

void SPersonalUIWindowDesk::Construct(const FArguments& InArgs)
{
	SetVisibility(InArgs._Visibility);
}

void SPersonalUIWindowDesk::AddWindow(const TSharedRef<SPersonalUIFrameWindow>& Window)
{
	RemoveWindow(Window->GetId());
	Children.Add(Window);
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIWindowDesk::RemoveWindow(const FString& Id)
{
	for (int32 I = Children.Num() - 1; I >= 0; --I)
	{
		if (Children[I]->GetId() == Id)
		{
			Children.RemoveAt(I);
		}
	}
	Invalidate(EInvalidateWidgetReason::Layout);
}

TSharedPtr<SPersonalUIFrameWindow> SPersonalUIWindowDesk::FindWindow(const FString& Id) const
{
	for (int32 I = 0; I < Children.Num(); ++I)
	{
		if (Children[I]->GetId() == Id)
		{
			return Children[I];
		}
	}
	return nullptr;
}

FLinearColor SPersonalUIWindowDesk::GuideColor()
{
	return FLinearColor(FColor(0x6d, 0xd1, 0xff));
}

void SPersonalUIWindowDesk::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	PersonalUIWindows::UpdateOptions();
	// The cursor under a resting pointer follows Quick-show, the UI lock and the pin at once (PersonalUIWindows::WatchCursor).
	if (FSlateApplication::IsInitialized())
	{
		const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
		const FVector2D Local = AllottedGeometry.AbsoluteToLocal(FSlateApplication::Get().GetCursorPos()) * Scale;
		PersonalUIWindows::WatchCursor(FIntPoint(FMath::FloorToInt(Local.X), FMath::FloorToInt(Local.Y)));
	}
}

void SPersonalUIWindowDesk::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const FVector2D Size = AllottedGeometry.GetLocalSize() * Scale;
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (Desk.SetScreen(FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y)), PersonalUIScale::Step()) && Desk.Order().Num())
	{
		// Every place is checked again (kept on screen, snapped places followed) for the new screen or step.
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: windows laid out again on %dx%d at %d%%"), Desk.GetScreen().X, Desk.GetScreen().Y, Desk.GetStep());
	}
	// Back to front, so the window in front is painted last and takes the press.
	for (const FString& Id : Desk.Order())
	{
		const TSharedPtr<SPersonalUIFrameWindow> Window = FindWindow(Id);
		if (!Window || !ArrangedChildren.Accepts(Window->GetVisibility()))
		{
			continue;
		}
		const FIntRect R = Desk.Rect(Id);
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Window.ToSharedRef(), FVector2D(R.Min) / Scale, FVector2D(R.Size()) / Scale));
	}
}

int32 SPersonalUIWindowDesk::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// A stack of windows: back to front (the arranged order), each window starting on a layer above everything the window under
	// it used. SPanel would start every child on the same layer, so Slate would draw the same kind of piece of every window
	// together (all grounds, then all frames) and the hit test, which sorts by layer first, could pick a window behind.
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	const FPaintArgs ChildArgs = Args.WithNewParent(this);
	const bool bEnabled = ShouldBeEnabled(bParentEnabled);
	int32 Max = LayerId;
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FArrangedWidget& Child = Arranged[I];
		if (!IsChildWidgetCulled(MyCullingRect, Child))
		{
			Max = FMath::Max(Max, Child.Widget->Paint(ChildArgs, Child.Geometry, MyCullingRect, OutDrawElements, Max + 1, InWidgetStyle, bEnabled));
		}
	}
	const FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (Desk.Guides().Num() == 0)
	{
		return Max;
	}
	// .ac-snapline: background focus, box-shadow 0 0 6px focus. The glow as three soft steps out to 6 css px.
	const FLinearColor Color = GuideColor();
	const int32 Glow[3] = {PersonalUISizes::CssPx(6.f, Desk.GetStep()), PersonalUISizes::CssPx(4.f, Desk.GetStep()), PersonalUISizes::CssPx(2.f, Desk.GetStep())};
	const float GlowAlpha[3] = {.10f, .18f, .30f};
	for (const FIntRect& G : Desk.Guides())
	{
		for (int32 I = 0; I < 3; ++I)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, Max + 1,
				PersonalUIPaint::Px(AllottedGeometry, float(G.Min.X - Glow[I]), float(G.Min.Y - Glow[I]), float(G.Width() + 2 * Glow[I]), float(G.Height() + 2 * Glow[I])),
				WhiteBrush(), ESlateDrawEffect::None, Color.CopyWithNewOpacity(GlowAlpha[I]));
		}
		FSlateDrawElement::MakeBox(OutDrawElements, Max + 2, PersonalUIPaint::Px(AllottedGeometry, float(G.Min.X), float(G.Min.Y), float(G.Width()), float(G.Height())),
			WhiteBrush(), ESlateDrawEffect::None, Color);
	}
	return Max + 2;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Windows

namespace PersonalUIWindows
{
namespace
{
	struct FState
	{
		FPersonalUIDesk Desk;
		TSharedPtr<SPersonalUIWindowDesk> DeskWidget;
		TSharedPtr<SWidget> DeskRoot;
		TWeakPtr<SConstraintCanvas> Layer;
		TMap<FString, int32> EscapeIds;
		TFunction<FPersonalUIDeskOptions()> OptionsSource;
		FString TestSavePath;
		bool bLoaded = false;
		// The cursor under a resting pointer: the one the desk's rules gave at the last frame, the frames still to ask for, and
		// how often it has asked.
		EMouseCursor::Type WatchedCursor = EMouseCursor::Default;
		int32 CursorQueriesPending = 0;
		int32 CursorQueriesAsked = 0;
		TOptional<FIntPoint> TestPointer;
		// Stage D4: owners that keep windows' state themselves (the pack windows).
		TArray<TFunction<void()>> OnSavedHooks;
		bool bForceQuickShow = false;
		/** 2026-11-29: what the windows' file last had written, by path; it is written again only when it changes. */
		TMap<FString, FString> Written;
		int32 Writes = 0;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	void Load()
	{
		FState& S = State();
		S.bLoaded = true;
		FString Text;
		TSharedPtr<FJsonObject> Json;
		if (FFileHelper::LoadFileToString(Text, *SavePath(), FFileHelper::EHashOptions::None, FILEREAD_Silent)
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) && Json)
		{
			const TSharedPtr<FJsonObject>* Windows = nullptr;
			S.Desk.FromJson(Json->TryGetObjectField(TEXT("windows"), Windows) ? *Windows : nullptr);
			// The main menu windows have no Pin (gvbz, 2026-12-22): one an older build saved is dropped, also for a window not opened again.
			TArray<FString> Ids;
			if (Windows)
			{
				for (const auto& Pair : (*Windows)->Values)
				{
					Ids.Add(FString(Pair.Key));
				}
			}
			for (const FString& Id : Ids)
			{
				const FPersonalUIWindowSaved* Old = Id.StartsWith(PersonalUIMenu::IdPrefix) && Id.RightChop(FCString::Strlen(PersonalUIMenu::IdPrefix)).IsNumeric() ? S.Desk.FindSaved(Id) : nullptr;
				if (Old && Old->bPinned)
				{
					FPersonalUIWindowSaved Kept = *Old;
					Kept.bPinned = false;
					S.Desk.SetSaved(Id, &Kept);
				}
			}
		}
		else
		{
			S.Desk.FromJson(nullptr);
		}
		S.Desk.OnSavedChanged = [] { Save(); };
	}

	void Unregister(const FString& Id)
	{
		if (int32* EscapeId = State().EscapeIds.Find(Id))
		{
			FPersonalNewInterface::Unregister(*EscapeId);
			State().EscapeIds.Remove(Id);
		}
	}
}

FPersonalUIDesk& Desk()
{
	if (!State().bLoaded)
	{
		Load();
	}
	return State().Desk;
}

TSharedRef<SPersonalUIWindowDesk> DeskWidget()
{
	FState& S = State();
	if (!S.DeskWidget)
	{
		S.DeskWidget = SNew(SPersonalUIWindowDesk);
	}
	return S.DeskWidget.ToSharedRef();
}

void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer)
{
	FState& S = State();
	if (const TSharedPtr<SConstraintCanvas> Old = S.Layer.Pin(); Old && S.DeskRoot && Old != Layer)
	{
		Old->RemoveSlot(S.DeskRoot.ToSharedRef());
	}
	if (!Layer)
	{
		CloseAll();
		S.Layer.Reset();
		S.DeskRoot.Reset();
		return;
	}
	if (S.Layer.Pin() == Layer)
	{
		return;
	}
	// One scaler for the whole desk: a desk pixel is a screen pixel at the step.
	S.DeskRoot = SNew(SPersonalUIScaler)[DeskWidget()];
	Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(0)[S.DeskRoot.ToSharedRef()];
	S.Layer = Layer;
}

FString Describe(const FString& Id)
{
	const FPersonalUIDesk& D = Desk();
	const FPersonalUIWindowSpec* Spec = D.FindSpec(Id);
	if (!Spec)
	{
		return FString::Printf(TEXT("'%s' (unknown)"), *Id);
	}
	const FIntRect R = D.Rect(Id);
	const FIntPoint Inside = D.InsidePx(Id);
	const int32 Step = D.GetStep();
	FString Snapped;
	if (const FPersonalUIWindowSaved* S = D.FindSaved(Id))
	{
		for (int32 A = 0; A < 2; ++A)
		{
			if (S->Attach[A] != EPersonalUIAttach::None)
			{
				Snapped += FString::Printf(TEXT(", snapped %s %s '%s'"), A == 0 ? TEXT("across") : TEXT("down"), FPersonalUIDesk::AttachName(S->Attach[A]), *S->AttachTo[A]);
			}
		}
	}
	return FString::Printf(TEXT("'%s' at %d,%d, %dx%d px (inside %.0fx%.0f css px)%s%s"), *Id, R.Min.X, R.Min.Y, R.Width(), R.Height(),
		Inside.X * 100.0 / Step, Inside.Y * 100.0 / Step, D.IsPinned(Id) ? TEXT(", pinned") : TEXT(""), *Snapped);
}

bool Open(const FPersonalUIWindowSpec& Spec, const TSharedRef<SWidget>& Content, TOptional<EPersonalUIPressLook> ForceButtonLook)
{
	FState& S = State();
	// 2026-11-30 (gvbz): Escape closes the window opened last first. A window shown again while it is open keeps its place in that order.
	const bool bKeepEscape = Desk().IsOpen(Spec.Id) && S.EscapeIds.Contains(Spec.Id) && !Spec.bHud && !Spec.bNoEscape;
	Desk().Open(Spec);
	UpdateOptions();
	TSharedPtr<SPersonalUIFrameWindow> Window = DeskWidget()->FindWindow(Spec.Id);
	if (!Window || Window->GetContent().Get() != &Content.Get())
	{
		Window = SNew(SPersonalUIFrameWindow).Id(Spec.Id).ForceButtonLook(ForceButtonLook)[Content];
		DeskWidget()->AddWindow(Window.ToSharedRef());
	}
	if (Spec.bHud)
	{
		// Stage F: a piece shown during play: not in the Escape order, the layer's order left as it is.
		Unregister(Spec.Id);
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s open at %d%%"), *Describe(Spec.Id), Desk().GetStep());
		return true;
	}
	if (Spec.bNoEscape)
	{
		// A pack window or the main pack's window: Escape never closes it.
		Unregister(Spec.Id);
	}
	else if (!bKeepEscape)
	{
		Unregister(Spec.Id);
		// Escape: after the small popups, the window opened last that is not pinned closes first (registered now, so last in that
		// order); the main menu window as every other window (2026-11-30; before: in its own group, last).
		FPersonalNewInterface::FEscapeWindow Escape;
		Escape.Group = Spec.bMainMenu ? FPersonalNewInterface::EEscapeGroup::MainMenu : FPersonalNewInterface::EEscapeGroup::PopupWindow;
		const FString Id = Spec.Id;
		Escape.IsOpen = [Id] { return Desk().IsOpen(Id) && !Desk().IsPinned(Id); };
		// Closing unregisters this entry while it runs: nothing of it is used after.
		Escape.Close = [Id] { const FString Copy = Id; Close(Copy, TEXT("escape")); };
		Escape.ZOrder = [Id] { return Desk().ZOf(Id); };
		S.EscapeIds.Add(Id, FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape)));
	}
	PersonalUILayerOrder::BringNewWindowsToFront();
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s open at %d%%"), *Describe(Spec.Id), Desk().GetStep());
	return true;
}

void Close(const FString& InId, const TCHAR* Source)
{
	// A copy: the caller's string may belong to what closing removes.
	const FString Id = InId;
	if (!Desk().IsOpen(Id))
	{
		return;
	}
	Desk().Close(Id);
	Unregister(Id);
	if (State().DeskWidget)
	{
		State().DeskWidget->RemoveWindow(Id);
	}
	Save();
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: window '%s' closed (%s)"), *Id, Source);
	if (const FPersonalUIWindowSpec* Spec = Desk().FindSpec(Id); Spec && Spec->OnClosed)
	{
		// A copy: the callback may open the window again.
		const TFunction<void(const FString&)> OnClosed = Spec->OnClosed;
		OnClosed(Source);
	}
}

void CloseAll()
{
	const TArray<FString> Open = Desk().Order();
	for (const FString& Id : Open)
	{
		Close(Id, TEXT("console"));
	}
}

bool HasLayer()
{
	// Tests draw the desk on their own (with their own save file).
	return State().Layer.IsValid() || !State().TestSavePath.IsEmpty();
}

bool IsOpen(const FString& Id)
{
	return Desk().IsOpen(Id);
}

TSharedPtr<SPersonalUIFrameWindow> Find(const FString& Id)
{
	return State().DeskWidget ? State().DeskWidget->FindWindow(Id) : nullptr;
}

void Raise(const FString& Id)
{
	if (Desk().Raise(Id) && State().DeskWidget)
	{
		State().DeskWidget->Invalidate(EInvalidateWidgetReason::Layout);
	}
	PersonalUILayerOrder::BringNewWindowsToFront();
}

void Repaint()
{
	if (State().DeskWidget)
	{
		State().DeskWidget->Invalidate(EInvalidateWidgetReason::Paint);
	}
}

void SetPinned(const FString& Id, bool bPinned)
{
	if (Desk().SetPinned(Id, bPinned))
	{
		// Describe already ends in ", pinned" for a pinned window.
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s%s"), *Describe(Id), bPinned ? TEXT("") : TEXT(", unpinned"));
	}
}

void Forget(const FString& Id)
{
	Desk().Forget(Id);
	// A window reset: the default layout chosen again for the screen of this moment (layouts per screen size, 2026-12-16).
	PersonalUIDefaultLayout::ChooseAgain(TEXT("window reset"));
	Save();
}

FString SavePath()
{
	const FString& Test = State().TestSavePath;
	return Test.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("Personal/UIWindows.json") : Test;
}

void SetSavePathForTests(const FString& Path)
{
	CloseAll();
	State().TestSavePath = Path;
	Load();
}

void Save()
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetNumberField(TEXT("version"), 1);
	Root->SetStringField(TEXT("units"), TEXT("w, h: inside in css px (cols, rows: slots); x, y: share of the room left on the screen, 0 left or top, 1 right or bottom"));
	Root->SetObjectField(TEXT("windows"), Desk().ToJson());
	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Root, Writer);
	// 2026-11-29 (gvbz): a window that only closes or opens (the jump meter at every jump) changes nothing: the file is written only
	// when a window's place, size or state changed.
	const FString Path = SavePath();
	const FString* Before = State().Written.Find(Path);
	if (!Before || *Before != Text || !IFileManager::Get().FileExists(*Path))
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		FFileHelper::SaveStringToFile(Text, *Path);
		State().Written.Add(Path, Text);
		++State().Writes;
	}
	for (const TFunction<void()>& Hook : State().OnSavedHooks)
	{
		Hook();
	}
}

int32 NumFileWritesForTests()
{
	return State().Writes;
}

void AddOnSaved(TFunction<void()> Hook)
{
	State().OnSavedHooks.Add(MoveTemp(Hook));
}

void SetOptionsSource(TFunction<FPersonalUIDeskOptions()> Source)
{
	State().OptionsSource = MoveTemp(Source);
}

void UpdateOptions()
{
	if (State().OptionsSource)
	{
		Desk().Options = State().OptionsSource();
	}
	// Stage D4: test commands hold Quick-show for screenshots.
	Desk().Options.bQuickShow |= State().bForceQuickShow;
}

void SetQuickShowForTests(bool bHeld)
{
	State().bForceQuickShow = bHeld;
	UpdateOptions();
}

EMouseCursor::Type CursorAt(FIntPoint DeskPx)
{
	const FPersonalUIDesk& D = Desk();
	if (D.IsDragging())
	{
		return SPersonalUIFrameWindow::CursorFor(D.GetDragZone());
	}
	// Front to back: the first window shown at the point gives the cursor, and covers the windows behind it.
	const TArray<FString>& Order = D.Order();
	for (int32 I = Order.Num() - 1; I >= 0; --I)
	{
		const FString& Id = Order[I];
		const FIntRect Whole = D.Rect(Id);
		// A pinned window with its chrome hidden shows only its body.
		const FIntRect Shown = D.IsChromeShown(Id) ? Whole : D.BodyRect(Id);
		if (Shown.Contains(DeskPx))
		{
			return SPersonalUIFrameWindow::CursorFor(D.ZoneAt(Id, DeskPx - Whole.Min));
		}
	}
	return EMouseCursor::Default;
}

bool WatchCursor(FIntPoint DeskPx)
{
	FState& S = State();
	const EMouseCursor::Type Now = CursorAt(S.TestPointer.Get(DeskPx));
	if (Now != S.WatchedCursor)
	{
		S.WatchedCursor = Now;
		// After this frame and after the next: the hit-test grid Slate queries against is the frame painted last.
		S.CursorQueriesPending = 2;
	}
	if (S.CursorQueriesPending <= 0)
	{
		return false;
	}
	--S.CursorQueriesPending;
	++S.CursorQueriesAsked;
	if (FSlateApplication::IsInitialized())
	{
		// As the system's own cursor message: Slate queries the widgets under the pointer at the start of its next tick.
		FSlateApplication::Get().OnCursorSet();
	}
	return true;
}

int32 NumCursorQueriesAsked()
{
	return State().CursorQueriesAsked;
}

void SetPointerForTests(TOptional<FIntPoint> DeskPx)
{
	State().TestPointer = DeskPx;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Layer order

namespace PersonalUILayerOrder
{
namespace
{
	TWeakPtr<SWidget> WindowLayer;
	const FName PluginDesktopType(TEXT("SACEPluginDesktop"));

	SOverlay::FOverlaySlot* FindSlot(const TSharedRef<SWidget>& Child, int32* OutIndex = nullptr)
	{
		const TSharedPtr<SWidget> Parent = Child->GetParentWidget();
		if (!Parent || Parent->GetType() != FName(TEXT("SOverlay")))
		{
			return nullptr;
		}
		FChildren* Children = Parent->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (&Children->GetChildAt(I).Get() == &Child.Get())
			{
				if (OutIndex)
				{
					*OutIndex = I;
				}
				return const_cast<SOverlay::FOverlaySlot*>(static_cast<const SOverlay::FOverlaySlot*>(&Children->GetSlotAt(I)));
			}
		}
		return nullptr;
	}
}

EFront ClassifyNames(TConstArrayView<TPair<FName, FName>> TagsAndTypes)
{
	for (const TPair<FName, FName>& Each : TagsAndTypes)
	{
		if (Each.Key == SPersonalUIFrameWindow::WindowTag)
		{
			return EFront::NewWindows;
		}
		if (Each.Value == PluginDesktopType)
		{
			return EFront::PluginWindows;
		}
	}
	return EFront::None;
}

EFront ClassifyWidgets(TConstArrayView<const SWidget*> Widgets)
{
	TArray<TPair<FName, FName>> Names;
	for (const SWidget* Widget : Widgets)
	{
		if (Widget)
		{
			Names.Add(TPair<FName, FName>(Widget->GetTag(), Widget->GetType()));
		}
	}
	return ClassifyNames(Names);
}

EFront Classify(const FWidgetPath& Path)
{
	TArray<const SWidget*> Widgets;
	for (int32 I = 0; I < Path.Widgets.Num(); ++I)
	{
		Widgets.Add(&Path.Widgets[I].Widget.Get());
	}
	return ClassifyWidgets(Widgets);
}

bool MoveToZOrder(const TSharedRef<SWidget>& Child, int32 ZOrder)
{
	SOverlay::FOverlaySlot* Slot = FindSlot(Child);
	if (!Slot)
	{
		return false;
	}
	// SetZOrder puts a slot after every slot with the same order, but does nothing when the order is the same already.
	if (Slot->GetZOrder() == ZOrder)
	{
		Slot->SetZOrder(ZOrder - 1);
	}
	Slot->SetZOrder(ZOrder);
	return true;
}

int32 GetZOrder(const TSharedRef<SWidget>& Child)
{
	const SOverlay::FOverlaySlot* Slot = FindSlot(Child);
	return Slot ? Slot->GetZOrder() : INDEX_NONE;
}

int32 GetPaintIndex(const TSharedRef<SWidget>& Child)
{
	int32 Index = INDEX_NONE;
	FindSlot(Child, &Index);
	return Index;
}

void SetWindowLayer(const TSharedPtr<SWidget>& Layer)
{
	WindowLayer = Layer;
}

bool AreNewWindowsInFront()
{
	const TSharedPtr<SWidget> Layer = WindowLayer.Pin();
	int32 Index = INDEX_NONE;
	const SOverlay::FOverlaySlot* Slot = Layer ? FindSlot(Layer.ToSharedRef(), &Index) : nullptr;
	if (!Slot || Slot->GetZOrder() != FrontZOrder)
	{
		return false;
	}
	// Nothing at the same order or lower is painted after it (the plugin desktop at 1500, the Plugin Manager at 1600).
	FChildren* Children = Layer->GetParentWidget()->GetChildren();
	for (int32 I = Index + 1; I < Children->Num(); ++I)
	{
		if (static_cast<const SOverlay::FOverlaySlot&>(Children->GetSlotAt(I)).GetZOrder() <= FrontZOrder)
		{
			return false;
		}
	}
	return true;
}

void BringNewWindowsToFront()
{
	if (const TSharedPtr<SWidget> Layer = WindowLayer.Pin())
	{
		MoveToZOrder(Layer.ToSharedRef(), FrontZOrder);
	}
}

void SendNewWindowsBack()
{
	if (const TSharedPtr<SWidget> Layer = WindowLayer.Pin(); Layer && GetZOrder(Layer.ToSharedRef()) != BackZOrder)
	{
		MoveToZOrder(Layer.ToSharedRef(), BackZOrder);
	}
}

void OnPress(FVector2D Absolute)
{
	if (!WindowLayer.IsValid() || !FSlateApplication::IsInitialized())
	{
		return;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	switch (Classify(Slate.LocateWindowUnderMouse(Absolute, Slate.GetInteractiveTopLevelWindows(), false)))
	{
	case EFront::NewWindows:
		BringNewWindowsToFront();
		break;
	case EFront::PluginWindows:
		SendNewWindowsBack();
		break;
	default:
		break;
	}
}
}
