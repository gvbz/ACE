#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"

using PersonalUISizes::ESize;

namespace
{
	TAutoConsoleVariable<int32> CVarSnapWindows(TEXT("personal.UI.SnapWindows"), -1,
		TEXT("New interface: -1 follows the Snap Windows setting (on by default; [Personal.UI] SnapWindows), 0 off, 1 on. Not saved."));

	const TCHAR* SettingsSection = TEXT("Personal.UI");
	const TCHAR* SnapKey = TEXT("SnapWindows");

	/** a0..a1 and b0..b1 share more than a point. */
	bool Overlaps(int32 A0, int32 A1, int32 B0, int32 B1)
	{
		return A0 < B1 && B0 < A1;
	}

	int32 Axis(const FIntPoint& P, int32 A) { return A == 0 ? P.X : P.Y; }
	int32& Axis(FIntPoint& P, int32 A) { return A == 0 ? P.X : P.Y; }
	double Axis(const FVector2D& P, int32 A) { return A == 0 ? P.X : P.Y; }
	double& Axis(FVector2D& P, int32 A) { return A == 0 ? P.X : P.Y; }

	bool MovesLeft(EPersonalUIZone Z) { return Z == EPersonalUIZone::Left || Z == EPersonalUIZone::TopLeft || Z == EPersonalUIZone::BottomLeft; }
	bool MovesRight(EPersonalUIZone Z) { return Z == EPersonalUIZone::Right || Z == EPersonalUIZone::TopRight || Z == EPersonalUIZone::BottomRight; }
	bool MovesTop(EPersonalUIZone Z) { return Z == EPersonalUIZone::Top || Z == EPersonalUIZone::TopLeft || Z == EPersonalUIZone::TopRight; }
	bool MovesBottom(EPersonalUIZone Z) { return Z == EPersonalUIZone::Bottom || Z == EPersonalUIZone::BottomLeft || Z == EPersonalUIZone::BottomRight; }
}

namespace PersonalUIWindowSettings
{
bool IsSnapSaved()
{
	bool bOn = true;
	if (GConfig)
	{
		GConfig->GetBool(SettingsSection, SnapKey, bOn, GGameUserSettingsIni);
	}
	return bOn;
}

void SetSnapSaved(bool bOn)
{
	if (GConfig)
	{
		GConfig->SetBool(SettingsSection, SnapKey, bOn, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	PersonalUIInterfaceLook::BumpOptionsRevision();
}

bool IsSnapOn()
{
	const int32 Override = CVarSnapWindows.GetValueOnGameThread();
	return Override >= 0 ? Override > 0 : IsSnapSaved();
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Windows

void FPersonalUIDesk::Open(const FPersonalUIWindowSpec& Spec)
{
	FWindow& Window = Windows.FindOrAdd(Spec.Id);
	Window.Spec = Spec;
	// The default layout (2026-12-16): gvbz's place and states for the windows of his layout, while nothing is saved for them.
	PersonalUIDefaultLayout::Apply(Window.Spec);
	Window.bOpen = true;
	ZOrder.Remove(Spec.Id);
	if (Spec.bHud)
	{
		// Stage F: a piece shown during play opens behind every other window (after the other pieces).
		int32 At = 0;
		while (At < ZOrder.Num() && Windows.Contains(ZOrder[At]) && Windows[ZOrder[At]].Spec.bHud)
		{
			++At;
		}
		ZOrder.Insert(Spec.Id, At);
		return;
	}
	ZOrder.Add(Spec.Id);
}

void FPersonalUIDesk::ApplyDefaultsAgain()
{
	for (TPair<FString, FWindow>& Each : Windows)
	{
		PersonalUIDefaultLayout::Apply(Each.Value.Spec);
	}
}

void FPersonalUIDesk::Close(const FString& Id)
{
	FWindow* Window = Windows.Find(Id);
	if (!Window || !Window->bOpen)
	{
		return;
	}
	if (Dragging == Id)
	{
		Dragging.Reset();
		GuideRects.Reset();
	}
	// Windows snapped to it stay where they are.
	FreezeDependents(Id);
	Window->bOpen = false;
	ZOrder.Remove(Id);
}

bool FPersonalUIDesk::IsOpen(const FString& Id) const
{
	const FWindow* Window = Windows.Find(Id);
	return Window && Window->bOpen;
}

const FPersonalUIWindowSpec* FPersonalUIDesk::FindSpec(const FString& Id) const
{
	const FWindow* Window = Windows.Find(Id);
	return Window ? &Window->Spec : nullptr;
}

bool FPersonalUIDesk::Raise(const FString& InId)
{
	// A copy: the caller's string may be an element of the order changed here.
	const FString Id = InId;
	if (!IsOpen(Id) || (ZOrder.Num() && ZOrder.Last() == Id))
	{
		return false;
	}
	if (const FPersonalUIWindowSpec* Spec = FindSpec(Id); Spec && Spec->bHud)
	{
		// Stage F: a piece shown during play stays behind the other windows.
		return false;
	}
	ZOrder.Remove(Id);
	ZOrder.Add(Id);
	return true;
}

bool FPersonalUIDesk::SetScreen(FIntPoint SizePx, int32 InStep)
{
	if (SizePx == Screen && InStep == Step)
	{
		return false;
	}
	Screen = SizePx;
	Step = InStep;
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Layout

int32 FPersonalUIDesk::Css(float Value) const
{
	return PersonalUISizes::CssPx(Value, Step);
}

const FPersonalUIWindowSaved* FPersonalUIDesk::FindState(const FString& Id) const
{
	if (const FPersonalUIWindowSaved* S = Saved.Find(Id))
	{
		return S;
	}
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	return Spec && Spec->bHasDefaultState ? &Spec->DefaultState : nullptr;
}

FPersonalUIWindowSaved& FPersonalUIDesk::SavedOf(const FString& Id)
{
	if (FPersonalUIWindowSaved* S = Saved.Find(Id))
	{
		return *S;
	}
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	FPersonalUIWindowSaved& S = Saved.Add(Id, Spec && Spec->bHasDefaultState ? Spec->DefaultState : FPersonalUIWindowSaved());
	S.bHasPlace = false;
	return S;
}

bool FPersonalUIDesk::DefaultRoom(const FPersonalUIWindowSpec& Spec, int32& OutLeft, int32& OutRight) const
{
	if (Spec.DefaultRoomLeft.IsEmpty() && Spec.DefaultRoomRight.IsEmpty())
	{
		return false;
	}
	OutLeft = 0;
	OutRight = Screen.X;
	for (const FString& Id : Spec.DefaultRoomLeft)
	{
		if (IsOpen(Id) && Id != Spec.Id)
		{
			OutLeft = FMath::Max(OutLeft, Rect(Id).Max.X);
		}
	}
	for (const FString& Id : Spec.DefaultRoomRight)
	{
		if (IsOpen(Id) && Id != Spec.Id)
		{
			OutRight = FMath::Min(OutRight, Rect(Id).Min.X);
		}
	}
	return true;
}

FIntPoint FPersonalUIDesk::DefaultAt(const FPersonalUIWindowSpec& Spec, FIntPoint Size) const
{
	FIntPoint At;
	for (int32 A = 0; A < 2; ++A)
	{
		const double Share = A == 0 ? Spec.DefaultPlace.X : Spec.DefaultPlace.Y;
		const int32 Room = Axis(Screen, A) - Axis(Size, A);
		if (!Spec.bDefaultFromEdges)
		{
			Axis(At, A) = FMath::RoundToInt(Share * Room);
			continue;
		}
		// From the nearest edge, or from the centered place: the offset in css px at the step (positive into the screen from an edge,
		// right or down from the center).
		const int32 Offset = Css(float(A == 0 ? Spec.DefaultOffsetCss.X : Spec.DefaultOffsetCss.Y));
		Axis(At, A) = Share < 0.25 ? Offset : Share > 0.75 ? Room - Offset : Room / 2 + Offset;
	}
	// A narrower screen: pushed across into the room between its neighbors; where the room is too narrow, in its middle.
	int32 Left = 0, Right = 0;
	if (DefaultRoom(Spec, Left, Right))
	{
		At.X = Right - Left < Size.X ? Left + (Right - Left - Size.X) / 2 : FMath::Clamp(At.X, Left, Right - Size.X);
	}
	return At;
}

int32 FPersonalUIDesk::SnapPx() const
{
	return Css(8.f);
}

int32 FPersonalUIDesk::FrameOf(const FPersonalUIWindowSpec& Spec) const
{
	if (Spec.FramePxAt)
	{
		return Spec.FramePxAt(Step);
	}
	return PersonalUISizes::Px(Spec.bFullFrame ? ESize::FrameFull : ESize::FrameThin, Step);
}

int32 FPersonalUIDesk::FramePx(const FString& Id) const
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	return Spec ? FrameOf(*Spec) : PersonalUISizes::Px(ESize::FrameThin, Step);
}

int32 FPersonalUIDesk::TitlePx(const FString& Id) const
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	return Spec && !Spec->Title.IsEmpty() ? PersonalUISizes::Px(ESize::TitleBarHeight, Step) : 0;
}

FIntPoint FPersonalUIDesk::ChromePx(const FPersonalUIWindowSpec& Spec) const
{
	const int32 F = FrameOf(Spec);
	const int32 T = Spec.Title.IsEmpty() ? 0 : PersonalUISizes::Px(ESize::TitleBarHeight, Step);
	return FIntPoint(2 * F, 2 * F + T);
}

FIntPoint FPersonalUIDesk::SizeFor(const FPersonalUIWindowSpec& Spec, FIntPoint Inside) const
{
	return Inside + ChromePx(Spec);
}

FIntPoint FPersonalUIDesk::FitInside(const FPersonalUIWindowSpec& Spec, FIntPoint Wanted, bool bScreenLimit) const
{
	const FIntPoint Chrome = ChromePx(Spec);
	if (Spec.InsidePxAt)
	{
		return Spec.InsidePxAt(Step);
	}
	if (Spec.HasOwnSteps())
	{
		// Stage D4: the window gives its own steps (a pack window: its scrollbar, and no more rows than the pack needs).
		const FIntPoint Max = bScreenLimit ? Screen - Chrome : FIntPoint(MAX_int32 / 4, MAX_int32 / 4);
		const FIntPoint Steps = Spec.ResizesX() || Spec.ResizesY() ? Spec.InsideToSteps(Step, Wanted, Max) : Spec.InsideToSteps(Step, Spec.StepsInsidePx(Step, Spec.DefaultSteps), Max);
		return Spec.StepsInsidePx(Step, Steps);
	}
	FIntPoint Out;
	for (int32 A = 0; A < 2; ++A)
	{
		const bool bResizes = A == 0 ? Spec.ResizesX() : Spec.ResizesY();
		if (Spec.IsStepped())
		{
			const int32 StepPx = FMath::Max(1, Css(Spec.StepCss));
			const int32 Base = Css(float(Axis(Spec.StepBaseCss, A)));
			int32 N = Axis(Spec.DefaultSteps, A);
			if (bResizes)
			{
				N = FMath::RoundToInt(float(Axis(Wanted, A) - Base) / StepPx);
				const int32 Min = FMath::Max(1, Axis(Spec.MinSteps, A));
				int32 Max = Axis(Spec.MaxSteps, A) > 0 ? Axis(Spec.MaxSteps, A) : MAX_int32 / 2;
				if (bScreenLimit)
				{
					Max = FMath::Min(Max, (Axis(Screen, A) - Axis(Chrome, A) - Base) / StepPx);
				}
				N = FMath::Clamp(N, Min, FMath::Max(Min, Max));
			}
			Axis(Out, A) = Base + N * StepPx;
		}
		else if (bResizes && A == 1 && Spec.RowStepPx)
		{
			// Stage D3: whole slot rows down from the default height, never less, at most to the screen's height.
			const int32 Base = Css(float(Spec.DefaultInsideCss.Y));
			const int32 Row = FMath::Max(1, Spec.RowStepPx(Step));
			int32 N = FMath::Max(0, FMath::RoundToInt(float(Wanted.Y - Base) / Row));
			if (bScreenLimit)
			{
				N = FMath::Min(N, FMath::Max(0, (Screen.Y - Chrome.Y - Base) / Row));
			}
			Out.Y = Base + N * Row;
		}
		else if (bResizes)
		{
			const int32 Min = FMath::Max(Css(float(Axis(Spec.MinInsideCss, A))), A == 0 && Spec.MinInsideWidthPx ? Spec.MinInsideWidthPx(Step) : 0);
			int32 Max = Axis(Spec.MaxInsideCss, A) > 0.0 ? Css(float(Axis(Spec.MaxInsideCss, A))) : MAX_int32 / 2;
			if (bScreenLimit)
			{
				Max = FMath::Min(Max, Axis(Screen, A) - Axis(Chrome, A));
			}
			Axis(Out, A) = FMath::Clamp(Axis(Wanted, A), Min, FMath::Max(Min, Max));
			if (Spec.SnapInsidePx)
			{
				// The window's own sizes (the vitals' heights, all within its minimum and maximum): the nearest one.
				Axis(Out, A) = Spec.SnapInsidePx(Step, A, Axis(Out, A));
			}
		}
		else
		{
			Axis(Out, A) = Css(float(Axis(Spec.DefaultInsideCss, A)));
		}
	}
	return Out;
}

FIntPoint FPersonalUIDesk::InsidePx(const FString& Id) const
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec)
	{
		return FIntPoint::ZeroValue;
	}
	if (Dragging == Id)
	{
		return DragRect.Size() - ChromePx(*Spec);
	}
	const FPersonalUIWindowSaved* S = FindState(Id);
	FIntPoint Wanted;
	if (Spec->HasOwnSteps())
	{
		Wanted = Spec->StepsInsidePx(Step, S && S->bHasSize ? S->Steps : Spec->DefaultSteps);
	}
	else if (Spec->IsStepped())
	{
		const FIntPoint N = S && S->bHasSize ? S->Steps : Spec->DefaultSteps;
		const int32 StepPx = FMath::Max(1, Css(Spec->StepCss));
		Wanted = FIntPoint(Css(float(Spec->StepBaseCss.X)) + N.X * StepPx, Css(float(Spec->StepBaseCss.Y)) + N.Y * StepPx);
	}
	else
	{
		FVector2D Inside = S && S->bHasSize ? S->InsideCss : Spec->DefaultInsideCss;
		if (Spec->HeldSize)
		{
			Spec->HeldSize(Inside);
		}
		Wanted = FIntPoint(Css(float(Inside.X)), Css(float(Inside.Y)));
	}
	// The default layout on a narrower screen: no wider than the room between its neighbors while its size is not its own.
	const FPersonalUIWindowSaved* Own = Saved.Find(Id);
	int32 Left = 0, Right = 0;
	if (Spec->bDefaultShrinkToRoom && !(Own && Own->bHasSize) && DefaultRoom(*Spec, Left, Right))
	{
		Wanted.X = FMath::Min(Wanted.X, FMath::Max(1, Right - Left - ChromePx(*Spec).X));
	}
	return FitInside(*Spec, Wanted, Options.bKeepOnScreen);
}

FIntRect FPersonalUIDesk::Clamp(const FPersonalUIWindowSpec& Spec, FIntRect R) const
{
	const FIntPoint Size = R.Size();
	FIntPoint At = R.Min;
	if (Options.bKeepOnScreen)
	{
		At.X = FMath::Clamp(At.X, 0, FMath::Max(0, Screen.X - Size.X));
		At.Y = FMath::Clamp(At.Y, 0, FMath::Max(0, Screen.Y - Size.Y));
	}
	else
	{
		// At least the title bar (or the move band of a window with no title bar) stays reachable: 48 css px of it across, and
		// its top on screen.
		const int32 Reach = FMath::Min(Size.X, Css(48.f));
		const int32 F = FrameOf(Spec);
		const int32 Grab = F + (Spec.Title.IsEmpty() ? Css(3.f) : 0) + PersonalUISizes::Px(ESize::TitleBarHeight, Step);
		At.X = FMath::Clamp(At.X, Reach - Size.X, FMath::Max(Reach - Size.X, Screen.X - Reach));
		At.Y = FMath::Clamp(At.Y, 0, FMath::Max(0, Screen.Y - Grab));
	}
	return FIntRect(At, At + Size);
}

FIntRect FPersonalUIDesk::Resolve(const FString& Id, TSet<FString>& Visiting) const
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec)
	{
		return FIntRect();
	}
	if (Dragging == Id)
	{
		return DragRect;
	}
	const FIntPoint Size = SizeFor(*Spec, InsidePx(Id));
	const FPersonalUIWindowSaved* S = FindState(Id);
	FIntPoint At = S && S->bHasPlace ? FIntPoint(FMath::RoundToInt(S->Place.X * (Screen.X - Size.X)), FMath::RoundToInt(S->Place.Y * (Screen.Y - Size.Y)))
		: DefaultAt(*Spec, Size);
	Visiting.Add(Id);
	for (int32 A = 0; S && A < 2; ++A)
	{
		const FString& To = S->AttachTo[A];
		if (S->Attach[A] == EPersonalUIAttach::None || To == Id || !IsOpen(To) || Visiting.Contains(To))
		{
			continue;
		}
		// The snapped place: follows the window it was snapped to, so they still meet after a change of step or screen.
		const FIntRect T = Resolve(To, Visiting);
		switch (S->Attach[A])
		{
		case EPersonalUIAttach::Before:
			Axis(At, A) = Axis(T.Min, A) - Axis(Size, A);
			break;
		case EPersonalUIAttach::After:
			Axis(At, A) = Axis(T.Max, A);
			break;
		case EPersonalUIAttach::AlignStart:
			Axis(At, A) = Axis(T.Min, A);
			break;
		case EPersonalUIAttach::AlignEnd:
			Axis(At, A) = Axis(T.Max, A) - Axis(Size, A);
			break;
		default:
			break;
		}
	}
	Visiting.Remove(Id);
	return Clamp(*Spec, FIntRect(At, At + Size));
}

FIntRect FPersonalUIDesk::Rect(const FString& Id) const
{
	TSet<FString> Visiting;
	return Resolve(Id, Visiting);
}

FIntRect FPersonalUIDesk::BodyRect(const FString& Id) const
{
	const FIntRect R = Rect(Id);
	const int32 F = FramePx(Id);
	return FIntRect(R.Min.X + F, R.Min.Y + F + TitlePx(Id), R.Max.X - F, R.Max.Y - F);
}

bool FPersonalUIDesk::IsPinned(const FString& Id) const
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	const FPersonalUIWindowSaved* S = FindState(Id);
	return Spec && Spec->bPin && S && S->bPinned;
}

bool FPersonalUIDesk::SetPinned(const FString& Id, bool bPinned)
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec || !Spec->bPin || IsPinned(Id) == bPinned)
	{
		return false;
	}
	if (Dragging == Id)
	{
		EndDrag();
	}
	FPersonalUIWindowSaved& S = SavedOf(Id);
	// The body stays where it is: the place is the one drawn now.
	if (IsOpen(Id) && !S.bHasPlace)
	{
		Store(Id, Rect(Id), false);
	}
	S.bPinned = bPinned;
	if (OnSavedChanged)
	{
		OnSavedChanged();
	}
	return true;
}

bool FPersonalUIDesk::IsChromeShown(const FString& Id) const
{
	// Quick-show shows every pinned window whole, the main menu window too (2026-11-26).
	return !IsPinned(Id) || Options.bQuickShow;
}

int32 FPersonalUIDesk::BodyTopPx(const FString& Id) const
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	return Spec && Spec->BodyTopPx ? Spec->BodyTopPx(Step) : 0;
}

int32 FPersonalUIDesk::PinnedLinePx() const
{
	// The pinned main menu window's line: 1 css px in thin-line. The 1 css px black outside it is outside the window.
	return PersonalUISizes::Px(ESize::Outline, Step);
}

FIntRect FPersonalUIDesk::PinnedRect(const FString& Id) const
{
	FIntRect R = Rect(Id);
	R.Min.Y += FramePx(Id) + TitlePx(Id) + BodyTopPx(Id) - PinnedLinePx();
	return R;
}

bool FPersonalUIDesk::CanManipulate(const FString& Id) const
{
	// As the plugin windows (2026-11-26): with the UI locked (the default) only while Quick-show is held; unlocked, a plain drag.
	// A pinned window always needs Quick-show: its chrome is hidden, so there is nothing to grab until Quick-show shows it.
	// Fixes A: so does a window moved only with the key (the chat windows), whether the UI is locked or not.
	// Build 2 of the own chat windows: a window its owner places (the minimized chat frame) is never moved or sized by the pointer.
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	return IsOpen(Id) && !(Spec && Spec->bFixed) && (Options.bQuickShow || (!Options.bUiLocked && !IsPinned(Id) && !(Spec && Spec->bKeyOnly)));
}

int32 FPersonalUIDesk::KeyBandPx() const
{
	return Css(16.f);
}

EPersonalUIZone FPersonalUIDesk::ZoneAt(const FString& Id, FIntPoint P) const
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec || !IsOpen(Id))
	{
		return EPersonalUIZone::None;
	}
	const FIntPoint Size = Rect(Id).Size();
	const int32 F = FramePx(Id), T = TitlePx(Id);
	const bool bInBody = FIntRect(F, F + T, Size.X - F, Size.Y - F).Contains(P);
	if (P.X < 0 || P.Y < 0 || P.X >= Size.X || P.Y >= Size.Y)
	{
		return EPersonalUIZone::None;
	}
	if (!CanManipulate(Id))
	{
		// The UI is locked or the window is pinned, and Quick-show is not held: nothing moves or resizes (and a pinned window's
		// chrome is hidden). A pinned main menu window shows only from the row above its body down, so its hidden rows are not
		// its content's.
		const bool bHiddenRows = Spec->bMainMenu && IsPinned(Id) && P.Y < F + T + BodyTopPx(Id);
		return bInBody && !bHiddenRows ? EPersonalUIZone::Body : EPersonalUIZone::None;
	}
	// The resize band: the frame and 3 css px inside it; the corners reach 16 css px along each edge. Over a title bar the top
	// edge resizes on the frame line itself; a window with no title bar has the same band on its top as on its other edges.
	// Fixes A: a window moved only with the key has 16 css px on every edge (a corner where two of them meet).
	const int32 Band = Spec->bKeyOnly ? KeyBandPx() : F + Css(3.f), Corner = Css(16.f);
	const int32 TopBand = T > 0 ? F : Band;
	const bool bAllowL = Spec->ResizesLeft();
	const bool bAllowT = Spec->ResizesTop();
	const bool bAllowR = Spec->ResizesX();
	const bool bAllowB = Spec->ResizesBottom();
	const bool bLeft = P.X < Band, bRight = P.X >= Size.X - Band, bTop = P.Y < TopBand, bBottom = P.Y >= Size.Y - Band;
	const bool bNearL = P.X < Corner, bNearR = P.X >= Size.X - Corner, bNearT = P.Y < Corner, bNearB = P.Y >= Size.Y - Corner;
	if (Spec->bNoCorners)
	{
		// One axis at a time (the vitals, 2026-12-02): each edge over its whole band; where two bands meet, the short side's edge.
		// Every corner below needs an allowed edge's band, so none is reached from here.
		const EPersonalUIZone Across = bAllowL && bLeft ? EPersonalUIZone::Left : bAllowR && bRight ? EPersonalUIZone::Right : EPersonalUIZone::None;
		const EPersonalUIZone Down = bAllowT && bTop ? EPersonalUIZone::Top : bAllowB && bBottom ? EPersonalUIZone::Bottom : EPersonalUIZone::None;
		const bool bAcrossShort = Size.X >= Size.Y;
		const EPersonalUIZone First = bAcrossShort ? Across : Down, Second = bAcrossShort ? Down : Across;
		if (First != EPersonalUIZone::None || Second != EPersonalUIZone::None)
		{
			return First != EPersonalUIZone::None ? First : Second;
		}
	}
	if (bAllowL && bAllowT && ((bLeft && bNearT) || (bTop && bNearL)))
	{
		return EPersonalUIZone::TopLeft;
	}
	if (bAllowR && bAllowT && ((bRight && bNearT) || (bTop && bNearR)))
	{
		return EPersonalUIZone::TopRight;
	}
	if (bAllowL && bAllowB && ((bLeft && bNearB) || (bBottom && bNearL)))
	{
		return EPersonalUIZone::BottomLeft;
	}
	if (bAllowR && bAllowB && ((bRight && bNearB) || (bBottom && bNearR)))
	{
		return EPersonalUIZone::BottomRight;
	}
	if (bAllowT && bTop)
	{
		return EPersonalUIZone::Top;
	}
	if (bAllowB && bBottom)
	{
		return EPersonalUIZone::Bottom;
	}
	if (bAllowL && bLeft)
	{
		return EPersonalUIZone::Left;
	}
	if (bAllowR && bRight)
	{
		return EPersonalUIZone::Right;
	}
	// Fixes A: with the key held, anywhere else in a window moved only with the key moves it.
	if (Spec->bKeyOnly)
	{
		return EPersonalUIZone::Move;
	}
	// The title bar with the frame above it, or (no title bar) the move band under the top resize band.
	if (P.Y < MoveBottomPx(Id))
	{
		return EPersonalUIZone::Move;
	}
	return bInBody ? EPersonalUIZone::Body : EPersonalUIZone::None;
}

int32 FPersonalUIDesk::MoveBottomPx(const FString& Id) const
{
	const int32 F = FramePx(Id), T = TitlePx(Id);
	// No title bar (TestChat, the chat windows): a band as tall as the thin frame's title bar along the top of the body, under
	// the top resize band. Nothing is drawn for it; content that takes a press there keeps the press (it is the content's first).
	// The main menu window gives its own band: its section row.
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (T == 0 && Spec && Spec->MoveBandPx)
	{
		return F + Spec->MoveBandPx(Step);
	}
	return T > 0 ? F + T : F + Css(3.f) + PersonalUISizes::Px(ESize::TitleBarHeight, Step);
}

bool FPersonalUIDesk::MoveTo(const FString& Id, FIntPoint At)
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec || !IsOpen(Id))
	{
		return false;
	}
	if (Dragging == Id)
	{
		EndDrag();
	}
	FreezeDependents(Id);
	FPersonalUIWindowSaved& S = SavedOf(Id);
	for (int32 A = 0; A < 2; ++A)
	{
		S.Attach[A] = EPersonalUIAttach::None;
		S.AttachTo[A].Reset();
	}
	const FIntPoint Size = Rect(Id).Size();
	Store(Id, Clamp(*Spec, FIntRect(At, At + Size)), false);
	if (OnSavedChanged)
	{
		OnSavedChanged();
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Moving and resizing

TArray<FIntRect> FPersonalUIDesk::SnapTargets(const FString& Except, TArray<FString>* OutIds, bool bExtra) const
{
	TArray<FIntRect> Out;
	for (const FString& Id : ZOrder)
	{
		const FPersonalUIWindowSpec* Spec = FindSpec(Id);
		if (Id != Except && Spec && Spec->Snaps())
		{
			Out.Add(Rect(Id));
			if (OutIds)
			{
				OutIds->Add(Id);
			}
		}
	}
	if (bExtra && ExtraSnapTargets)
	{
		TArray<FIntRect> Rects;
		TArray<FString> Ids;
		ExtraSnapTargets(Except, Rects, Ids);
		for (int32 I = 0; I < Rects.Num(); ++I)
		{
			Out.Add(Rects[I]);
			if (OutIds)
			{
				OutIds->Add(Ids.IsValidIndex(I) ? Ids[I] : FString());
			}
		}
	}
	return Out;
}

FIntRect FPersonalUIDesk::SnapMoved(FIntRect P, const TArray<FIntRect>& Targets) const
{
	const int32 Thr = SnapPx();
	auto Consider = [Thr](int32 D, int32& Best)
	{
		if (FMath::Abs(D) <= Thr && FMath::Abs(D) < FMath::Abs(Best))
		{
			Best = D;
			return true;
		}
		return false;
	};
	constexpr int32 NoSnap = MAX_int32 / 4;
	int32 BestX = NoSnap, BestY = NoSnap, TouchX = INDEX_NONE, TouchY = INDEX_NONE;
	Consider(-P.Min.X, BestX);
	Consider(Screen.X - P.Max.X, BestX);
	Consider(-P.Min.Y, BestY);
	Consider(Screen.Y - P.Max.Y, BestY);
	for (int32 I = 0; I < Targets.Num(); ++I)
	{
		const FIntRect& T = Targets[I];
		if (Overlaps(P.Min.Y, P.Max.Y, T.Min.Y, T.Max.Y))
		{
			if (Consider(T.Max.X - P.Min.X, BestX) | Consider(T.Min.X - P.Max.X, BestX))
			{
				TouchX = I;
			}
		}
		if (Overlaps(P.Min.X, P.Max.X, T.Min.X, T.Max.X))
		{
			if (Consider(T.Max.Y - P.Min.Y, BestY) | Consider(T.Min.Y - P.Max.Y, BestY))
			{
				TouchY = I;
			}
		}
	}
	// Beside a window: its other edges line up with that window's within the same distance.
	if (TouchX != INDEX_NONE)
	{
		Consider(Targets[TouchX].Min.Y - P.Min.Y, BestY);
		Consider(Targets[TouchX].Max.Y - P.Max.Y, BestY);
	}
	if (TouchY != INDEX_NONE)
	{
		Consider(Targets[TouchY].Min.X - P.Min.X, BestX);
		Consider(Targets[TouchY].Max.X - P.Max.X, BestX);
	}
	const FIntPoint Shift(BestX == NoSnap ? 0 : BestX, BestY == NoSnap ? 0 : BestY);
	return FIntRect(P.Min + Shift, P.Max + Shift);
}

FIntRect FPersonalUIDesk::SnapMove(const FString& Id, const FIntRect& Moving, bool bShift)
{
	GuideRects.Reset();
	if (!Options.bSnap || bShift)
	{
		return Moving;
	}
	const TArray<FIntRect> Targets = SnapTargets(Id);
	const FIntRect P = SnapMoved(Moving, Targets);
	const bool bEdge[4] = {true, true, true, true};
	AddGuides(P, Targets, bEdge);
	return P;
}

void FPersonalUIDesk::FreezeDependents(const FString& Id)
{
	// The default layout: a window snapped by its default state counts too (its state is made its saved one here).
	TArray<FString> Ids;
	Windows.GetKeys(Ids);
	for (const FString& Other : Ids)
	{
		if (Other == Id || !IsOpen(Other))
		{
			continue;
		}
		const FPersonalUIWindowSaved* State = FindState(Other);
		const bool bAttached = State && ((State->Attach[0] != EPersonalUIAttach::None && State->AttachTo[0] == Id)
			|| (State->Attach[1] != EPersonalUIAttach::None && State->AttachTo[1] == Id));
		if (!bAttached)
		{
			continue;
		}
		// Snapped windows do not move together (not decided): it keeps the place it has now.
		const FIntRect Now = Rect(Other);
		Store(Other, Now, false);
		FPersonalUIWindowSaved& S = SavedOf(Other);
		for (int32 A = 0; A < 2; ++A)
		{
			if (S.AttachTo[A] == Id)
			{
				S.Attach[A] = EPersonalUIAttach::None;
				S.AttachTo[A].Reset();
			}
		}
	}
}

bool FPersonalUIDesk::BeginDrag(const FString& Id, EPersonalUIZone Zone)
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec || Zone == EPersonalUIZone::None || Zone == EPersonalUIZone::Body || !CanManipulate(Id))
	{
		return false;
	}
	// Only the edges the window allows.
	if ((MovesLeft(Zone) && !Spec->ResizesLeft()) || (MovesTop(Zone) && !Spec->ResizesTop()) || (MovesRight(Zone) && !Spec->ResizesX()) || (MovesBottom(Zone) && !Spec->ResizesBottom()))
	{
		return false;
	}
	if (IsDragging())
	{
		EndDrag();
	}
	// The window dragged is in front of every window it is dragged over (a press raises it already; this holds without one).
	Raise(Id);
	FreezeDependents(Id);
	DragStart = Rect(Id);
	DragRect = DragStart;
	DragZone = Zone;
	Dragging = Id;
	GuideRects.Reset();
	return true;
}

void FPersonalUIDesk::DragTo(FIntPoint Delta, bool bShift)
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Dragging);
	if (!Spec)
	{
		return;
	}
	GuideRects.Reset();
	const int32 Thr = SnapPx();
	const bool bSnap = Options.bSnap && Spec->Snaps() && !bShift;
	TArray<FString> TargetIds;
	const TArray<FIntRect> Targets = bSnap ? SnapTargets(Dragging, &TargetIds) : TArray<FIntRect>();
	const FIntRect S = DragStart;
	auto Consider = [Thr](int32 D, int32& Best)
	{
		if (FMath::Abs(D) <= Thr && FMath::Abs(D) < FMath::Abs(Best))
		{
			Best = D;
			return true;
		}
		return false;
	};
	constexpr int32 NoSnap = MAX_int32 / 4;

	if (DragZone == EPersonalUIZone::Move)
	{
		FIntRect P(S.Min + Delta, S.Max + Delta);
		if (bSnap)
		{
			P = SnapMoved(P, Targets);
		}
		DragRect = Clamp(*Spec, P);
	}
	else
	{
		const bool bL = MovesLeft(DragZone), bR = MovesRight(DragZone), bT = MovesTop(DragZone), bB = MovesBottom(DragZone);
		int32 L = S.Min.X + (bL ? Delta.X : 0), R = S.Max.X + (bR ? Delta.X : 0);
		int32 T = S.Min.Y + (bT ? Delta.Y : 0), B = S.Max.Y + (bB ? Delta.Y : 0);
		if (Options.bKeepOnScreen)
		{
			L = bL ? FMath::Max(L, 0) : L;
			R = bR ? FMath::Min(R, Screen.X) : R;
			B = bB ? FMath::Min(B, Screen.Y) : B;
		}
		T = bT ? FMath::Max(T, 0) : T;
		if (bSnap && !Spec->IsStepped())
		{
			// The moving edge: onto a screen edge, onto the near edge of a window beside it (the frames meet), or in line with
			// the edge of a window above or below it.
			auto SnapEdge = [&](int32& Edge, int32 A, bool bFar)
			{
				int32 Best = NoSnap;
				Consider((bFar ? Axis(Screen, A) : 0) - Edge, Best);
				const int32 O0 = A == 0 ? T : L, O1 = A == 0 ? B : R;
				for (const FIntRect& Tg : Targets)
				{
					const int32 TO0 = A == 0 ? Tg.Min.Y : Tg.Min.X, TO1 = A == 0 ? Tg.Max.Y : Tg.Max.X;
					if (Overlaps(O0, O1, TO0, TO1))
					{
						Consider((bFar ? Axis(Tg.Min, A) : Axis(Tg.Max, A)) - Edge, Best);
					}
					if (FMath::Abs(O0 - TO1) <= Thr || FMath::Abs(O1 - TO0) <= Thr)
					{
						Consider((bFar ? Axis(Tg.Max, A) : Axis(Tg.Min, A)) - Edge, Best);
					}
				}
				if (Best != NoSnap)
				{
					Edge += Best;
				}
			};
			if (bL) SnapEdge(L, 0, false);
			if (bR) SnapEdge(R, 0, true);
			if (bT) SnapEdge(T, 1, false);
			if (bB) SnapEdge(B, 1, true);
		}
		const FIntPoint Chrome = ChromePx(*Spec);
		FIntPoint Inside = FitInside(*Spec, FIntPoint(R - L, B - T) - Chrome, Options.bKeepOnScreen);
		if (Spec->RowStepPx && bB && Options.bKeepOnScreen)
		{
			// Rows down to the bottom of the screen, no further (a rounded row past it is taken back).
			const int32 Row = FMath::Max(1, Spec->RowStepPx(Step));
			while (T + Inside.Y + Chrome.Y > Screen.Y && Inside.Y - Row >= Css(float(Spec->DefaultInsideCss.Y)))
			{
				Inside.Y -= Row;
			}
		}
		const FIntPoint Size = Inside + Chrome;
		if (bL) L = R - Size.X; else R = L + Size.X;
		if (bT) T = B - Size.Y; else B = T + Size.Y;
		DragRect = FIntRect(L, T, R, B);
	}

	// Guides on each edge that meets a screen edge or another window's edge.
	if (!bSnap)
	{
		return;
	}
	const bool bMove = DragZone == EPersonalUIZone::Move;
	const bool bEdge[4] = {bMove || MovesLeft(DragZone), bMove || MovesTop(DragZone), bMove || MovesRight(DragZone), bMove || MovesBottom(DragZone)};
	AddGuides(DragRect, Targets, bEdge);
}

void FPersonalUIDesk::AddGuides(const FIntRect& P, const TArray<FIntRect>& Targets, const bool bEdge[4])
{
	const int32 W = Css(2.f);
	auto AddGuide = [this](const FIntRect& G)
	{
		if (!GuideRects.Contains(G))
		{
			GuideRects.Add(G);
		}
	};
	// Screen edges: the line on the screen's side.
	if (bEdge[0] && P.Min.X == 0) AddGuide(FIntRect(0, P.Min.Y, W, P.Max.Y));
	if (bEdge[2] && P.Max.X == Screen.X) AddGuide(FIntRect(Screen.X - W, P.Min.Y, Screen.X, P.Max.Y));
	if (bEdge[1] && P.Min.Y == 0) AddGuide(FIntRect(P.Min.X, 0, P.Max.X, W));
	if (bEdge[3] && P.Max.Y == Screen.Y) AddGuide(FIntRect(P.Min.X, Screen.Y - W, P.Max.X, Screen.Y));
	for (const FIntRect& T : Targets)
	{
		const bool bBesideX = Overlaps(P.Min.Y, P.Max.Y, T.Min.Y, T.Max.Y);
		const bool bBesideY = Overlaps(P.Min.X, P.Max.X, T.Min.X, T.Max.X);
		const bool bStackedY = P.Min.Y == T.Max.Y || P.Max.Y == T.Min.Y;
		const bool bStackedX = P.Min.X == T.Max.X || P.Max.X == T.Min.X;
		const int32 Y0 = FMath::Min(P.Min.Y, T.Min.Y), Y1 = FMath::Max(P.Max.Y, T.Max.Y);
		const int32 X0 = FMath::Min(P.Min.X, T.Min.X), X1 = FMath::Max(P.Max.X, T.Max.X);
		auto Vertical = [&](int32 X) { AddGuide(FIntRect(X - W / 2, Y0, X - W / 2 + W, Y1)); };
		auto Horizontal = [&](int32 Y) { AddGuide(FIntRect(X0, Y - W / 2, X1, Y - W / 2 + W)); };
		if (bEdge[0] && ((bBesideX && P.Min.X == T.Max.X) || (bStackedY && P.Min.X == T.Min.X))) Vertical(P.Min.X);
		if (bEdge[2] && ((bBesideX && P.Max.X == T.Min.X) || (bStackedY && P.Max.X == T.Max.X))) Vertical(P.Max.X);
		if (bEdge[1] && ((bBesideY && P.Min.Y == T.Max.Y) || (bStackedX && P.Min.Y == T.Min.Y))) Horizontal(P.Min.Y);
		if (bEdge[3] && ((bBesideY && P.Max.Y == T.Min.Y) || (bStackedX && P.Max.Y == T.Max.Y))) Horizontal(P.Max.Y);
	}
}

void FPersonalUIDesk::Store(const FString& Id, const FIntRect& R, bool bSize)
{
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec)
	{
		return;
	}
	const FIntPoint Inside = R.Size() - ChromePx(*Spec);
	// After-merge build 1: the owner takes a size it holds before this window's entry is looked up, as holding it may add another
	// entry to the saved state (a main menu page's height under its own id).
	FVector2D Now = FVector2D::ZeroVector;
	bool bHeld = false;
	if (bSize && !Spec->HasOwnSteps() && !Spec->IsStepped())
	{
		const FPersonalUIWindowSaved* Prev = FindState(Id);
		// css px, so the window keeps its size in the palette's units at every step.
		const FVector2D Before = Prev && Prev->bHasSize ? Prev->InsideCss : Spec->DefaultInsideCss;
		Now = FVector2D(Spec->ResizesX() ? Inside.X * 100.0 / Step : Before.X, Spec->ResizesY() ? Inside.Y * 100.0 / Step : Before.Y);
		bHeld = Spec->HoldSize && Spec->HoldSize(Now);
	}
	FPersonalUIWindowSaved& S = SavedOf(Id);
	if (bSize)
	{
		bool bKeep = true;
		if (Spec->HasOwnSteps())
		{
			S.Steps = Spec->InsideToSteps(Step, Inside, FIntPoint(MAX_int32 / 4, MAX_int32 / 4));
		}
		else if (Spec->IsStepped())
		{
			const int32 StepPx = FMath::Max(1, Css(Spec->StepCss));
			S.Steps = FIntPoint(FMath::RoundToInt(float(Inside.X - Css(float(Spec->StepBaseCss.X))) / StepPx),
				FMath::RoundToInt(float(Inside.Y - Css(float(Spec->StepBaseCss.Y))) / StepPx));
		}
		else
		{
			// A size the owner holds (a main menu page's height) is not saved with the window: its saved size stays as it was.
			bKeep = !bHeld;
			if (bKeep)
			{
				S.InsideCss = Now;
			}
		}
		S.bHasSize |= bKeep;
	}
	const FIntPoint Room = Screen - R.Size();
	S.Place = FVector2D(Room.X > 0 ? double(R.Min.X) / Room.X : 0.0, Room.Y > 0 ? double(R.Min.Y) / Room.Y : 0.0);
	S.bHasPlace = true;
}

void FPersonalUIDesk::DetectAttach(const FString& Id, const FIntRect& R)
{
	FPersonalUIWindowSaved& S = SavedOf(Id);
	for (int32 A = 0; A < 2; ++A)
	{
		S.Attach[A] = EPersonalUIAttach::None;
		S.AttachTo[A].Reset();
	}
	const FPersonalUIWindowSpec* Spec = FindSpec(Id);
	if (!Spec || !Spec->Snaps())
	{
		return;
	}
	TArray<FString> Ids;
	const TArray<FIntRect> Targets = SnapTargets(Id, &Ids, false);
	// Meeting a window's edge first, then lining up with a window above, below or beside it.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 I = 0; I < Targets.Num(); ++I)
		{
			const FIntRect& T = Targets[I];
			for (int32 A = 0; A < 2; ++A)
			{
				if (S.Attach[A] != EPersonalUIAttach::None)
				{
					continue;
				}
				const int32 B = 1 - A;
				const int32 Min = Axis(R.Min, A), Max = Axis(R.Max, A), TMin = Axis(T.Min, A), TMax = Axis(T.Max, A);
				EPersonalUIAttach Found = EPersonalUIAttach::None;
				if (Pass == 0 && Overlaps(Axis(R.Min, B), Axis(R.Max, B), Axis(T.Min, B), Axis(T.Max, B)))
				{
					Found = Min == TMax ? EPersonalUIAttach::After : Max == TMin ? EPersonalUIAttach::Before : EPersonalUIAttach::None;
				}
				else if (Pass == 1 && (Axis(R.Min, B) == Axis(T.Max, B) || Axis(R.Max, B) == Axis(T.Min, B)))
				{
					Found = Min == TMin ? EPersonalUIAttach::AlignStart : Max == TMax ? EPersonalUIAttach::AlignEnd : EPersonalUIAttach::None;
				}
				if (Found != EPersonalUIAttach::None)
				{
					S.Attach[A] = Found;
					S.AttachTo[A] = Ids[I];
				}
			}
		}
	}
}

void FPersonalUIDesk::EndDrag()
{
	if (!IsDragging())
	{
		return;
	}
	const FString Id = Dragging;
	const FIntRect R = DragRect;
	const bool bSize = DragZone != EPersonalUIZone::Move;
	Dragging.Reset();
	DragZone = EPersonalUIZone::None;
	GuideRects.Reset();
	Store(Id, R, bSize);
	DetectAttach(Id, R);
	if (OnSavedChanged)
	{
		OnSavedChanged();
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Saving

const TCHAR* FPersonalUIDesk::AttachName(EPersonalUIAttach Attach)
{
	switch (Attach)
	{
	case EPersonalUIAttach::Before: return TEXT("before");
	case EPersonalUIAttach::After: return TEXT("after");
	case EPersonalUIAttach::AlignStart: return TEXT("align_start");
	case EPersonalUIAttach::AlignEnd: return TEXT("align_end");
	default: return TEXT("none");
	}
}

EPersonalUIAttach FPersonalUIDesk::AttachFromName(const FString& Name)
{
	for (EPersonalUIAttach A : {EPersonalUIAttach::Before, EPersonalUIAttach::After, EPersonalUIAttach::AlignStart, EPersonalUIAttach::AlignEnd})
	{
		if (Name == AttachName(A))
		{
			return A;
		}
	}
	return EPersonalUIAttach::None;
}

TSharedRef<FJsonObject> FPersonalUIDesk::ToJson() const
{
	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	for (const TPair<FString, FPersonalUIWindowSaved>& Pair : Saved)
	{
		const FPersonalUIWindowSpec* Spec = FindSpec(Pair.Key);
		// Stage D4: a window whose owner keeps its state (a pack window, per character) is not in the windows' file.
		if (Spec && Spec->bOwnSave)
		{
			continue;
		}
		Root->SetObjectField(Pair.Key, SavedToJson(Pair.Value, Spec && Spec->IsStepped()));
	}
	return Root;
}

TSharedRef<FJsonObject> FPersonalUIDesk::SavedToJson(const FPersonalUIWindowSaved& S, bool bStepped)
{
	{
		TSharedRef<FJsonObject> W = MakeShared<FJsonObject>();
		if (S.bHasSize)
		{
			if (bStepped)
			{
				W->SetNumberField(TEXT("cols"), S.Steps.X);
				W->SetNumberField(TEXT("rows"), S.Steps.Y);
			}
			else
			{
				W->SetNumberField(TEXT("w"), S.InsideCss.X);
				W->SetNumberField(TEXT("h"), S.InsideCss.Y);
			}
		}
		if (S.bHasPlace)
		{
			W->SetNumberField(TEXT("x"), S.Place.X);
			W->SetNumberField(TEXT("y"), S.Place.Y);
		}
		W->SetBoolField(TEXT("pinned"), S.bPinned);
		if (S.Scale > 0)
		{
			W->SetNumberField(TEXT("scale"), S.Scale);
		}
		if (S.bHidden)
		{
			W->SetBoolField(TEXT("shown"), false);
		}
		if (S.bMinimized)
		{
			W->SetBoolField(TEXT("minimized"), true);
		}
		const TCHAR* Keys[2] = {TEXT("attach_x"), TEXT("attach_y")};
		for (int32 A = 0; A < 2; ++A)
		{
			if (S.Attach[A] != EPersonalUIAttach::None)
			{
				TSharedRef<FJsonObject> At = MakeShared<FJsonObject>();
				At->SetStringField(TEXT("to"), S.AttachTo[A]);
				At->SetStringField(TEXT("edge"), AttachName(S.Attach[A]));
				W->SetObjectField(Keys[A], At);
			}
		}
		return W;
	}
}

void FPersonalUIDesk::FromJson(const TSharedPtr<FJsonObject>& Json)
{
	Saved.Reset();
	if (!Json)
	{
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Json->Values)
	{
		const TSharedPtr<FJsonObject> W = Pair.Value ? Pair.Value->AsObject() : nullptr;
		if (W)
		{
			Saved.Add(Pair.Key, SavedFromJson(W));
		}
	}
}

void FPersonalUIDesk::SetSaved(const FString& Id, const FPersonalUIWindowSaved* State)
{
	if (Dragging == Id)
	{
		Dragging.Reset();
		GuideRects.Reset();
	}
	if (State)
	{
		Saved.Add(Id, *State);
	}
	else
	{
		Saved.Remove(Id);
	}
}

FPersonalUIWindowSaved FPersonalUIDesk::SavedFromJson(const TSharedPtr<FJsonObject>& W)
{
	FPersonalUIWindowSaved S;
	if (!W)
	{
		return S;
	}
	{
		double X = 0, Y = 0;
		int32 Cols = 0, Rows = 0;
		if (W->TryGetNumberField(TEXT("cols"), Cols) && W->TryGetNumberField(TEXT("rows"), Rows))
		{
			S.Steps = FIntPoint(Cols, Rows);
			S.bHasSize = true;
		}
		else if (W->TryGetNumberField(TEXT("w"), X) && W->TryGetNumberField(TEXT("h"), Y) && FMath::IsFinite(X) && FMath::IsFinite(Y))
		{
			S.InsideCss = FVector2D(X, Y);
			S.bHasSize = true;
		}
		if (W->TryGetNumberField(TEXT("x"), X) && W->TryGetNumberField(TEXT("y"), Y) && FMath::IsFinite(X) && FMath::IsFinite(Y))
		{
			S.Place = FVector2D(X, Y);
			S.bHasPlace = true;
		}
		W->TryGetBoolField(TEXT("pinned"), S.bPinned);
		W->TryGetNumberField(TEXT("scale"), S.Scale);
		bool bShown = true;
		S.bHidden = W->TryGetBoolField(TEXT("shown"), bShown) && !bShown;
		W->TryGetBoolField(TEXT("minimized"), S.bMinimized);
		const TCHAR* Keys[2] = {TEXT("attach_x"), TEXT("attach_y")};
		for (int32 A = 0; A < 2; ++A)
		{
			const TSharedPtr<FJsonObject>* At = nullptr;
			if (W->TryGetObjectField(Keys[A], At) && At && At->IsValid())
			{
				S.AttachTo[A] = (*At)->GetStringField(TEXT("to"));
				S.Attach[A] = AttachFromName((*At)->GetStringField(TEXT("edge")));
			}
		}
	}
	return S;
}

void FPersonalUIDesk::Forget(const FString& Id)
{
	if (Dragging == Id)
	{
		Dragging.Reset();
		GuideRects.Reset();
	}
	FreezeDependents(Id);
	Saved.Remove(Id);
}
