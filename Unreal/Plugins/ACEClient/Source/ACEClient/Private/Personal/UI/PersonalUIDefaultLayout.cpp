#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "HAL/IConsoleManager.h"

namespace PersonalUIDefaultLayout
{
namespace
{
	FEntry Make(const TCHAR* Id, FVector2D Anchor, FVector2D OffsetCss, FVector2D SizeCss, FVector2D InsideCss = FVector2D::ZeroVector)
	{
		FEntry E;
		E.Id = Id;
		E.Anchor = Anchor;
		E.OffsetCss = OffsetCss;
		E.SizeCss = SizeCss;
		E.InsideCss = InsideCss;
		return E;
	}

	FEntry Snapped(FEntry E, const TCHAR* AcrossTo, EPersonalUIAttach Across, const TCHAR* DownTo, EPersonalUIAttach Down)
	{
		E.AttachTo[0] = AcrossTo;
		E.Attach[0] = AcrossTo ? Across : EPersonalUIAttach::None;
		E.AttachTo[1] = DownTo;
		E.Attach[1] = DownTo ? Down : EPersonalUIAttach::None;
		return E;
	}

	FEntry Between(FEntry E, bool bShrink = false)
	{
		E.bBetween = true;
		E.bShrink = bShrink;
		return E;
	}

	FEntry Pinned(FEntry E, int32 Scale = 0)
	{
		E.bPinned = true;
		E.Scale = Scale;
		return E;
	}

	TArray<FEntry> MakeEntries()
	{
		const FVector2D TopLeft(0.0, 0.0), Top(0.5, 0.0), TopRight(1.0, 0.0), Left(0.0, 0.5), Middle(0.5, 0.5), Right(1.0, 0.5),
			BottomLeft(0.0, 1.0), Bottom(0.5, 1.0), BottomRight(1.0, 1.0);
		using A = EPersonalUIAttach;
		TArray<FEntry> L;
		// Read from gvbz's saved places on Conquest (UIHud.json, UIWindows.json, UIBackpack.json; 2026-12-16), 3440 by 1440 at 100%.
		// The standing layout along the bottom: the main chat at the left with the plugin bar beside it, the vitals in one row along
		// the bottom edge with the status bar on them, the Shortcut Menu above, the combat bar on it, the Auxiliary Menu at the
		// right, the target window and the main pack's window above it at the right edge, the Compass at the top left.
		// On a narrower screen the vitals, the status bar and the Shortcut Menu stay between the chat group and the Auxiliary Menu, and
		// the vitals are no longer than that room.
		L.Add(Between(Make(TEXT("HudVitals"), Bottom, {13.0, 0.0}, {1204.0, 32.0}, {1200.0, 28.0}), true));
		L.Add(Between(Snapped(Make(TEXT("HudStatus"), Bottom, {13.0, 32.0}, {242.0, 38.0}), nullptr, A::None, TEXT("HudVitals"), A::Before)));
		L.Add(Between(Pinned(Make(TEXT("ShortcutBars"), Bottom, {-5.0, 88.0}, {764.0, 239.0}), 140)));
		L.Add(Make(TEXT("AuxiliaryBar"), BottomRight, {0.0, 0.0}, {354.0, 102.0}));
		L.Add(Snapped(Make(TEXT("HudCombat"), Bottom, {-5.0, 327.0}, {760.0, 82.0}, {754.0, 76.0}),
			TEXT("ShortcutBars"), A::AlignStart, TEXT("ShortcutBars"), A::Before));
		L.Add(Make(TEXT("HudJump"), Bottom, {11.0, 415.0}, {560.0, 32.0}));
		L.Add(Make(TEXT("HudEffects"), Top, {372.0, 105.0}, {368.0, 741.0}, {360.0, 693.0}));
		L.Add(Make(TEXT("HudCompass"), TopLeft, {9.0, 7.0}, {420.0, 508.0}));
		L.Add(Make(TEXT("Chat"), BottomLeft, {0.0, 0.0}, {919.0, 275.0}, {915.0, 271.0}));
		L.Add(Pinned(Snapped(Make(TEXT("PluginBar"), BottomLeft, {919.0, 0.0}, {60.0, 167.0}), TEXT("Chat"), A::After, nullptr, A::None)));
		L.Add(Snapped(Make(TEXT("Chat1"), BottomLeft, {0.0, 275.0}, {919.0, 184.0}, {915.0, 180.0}), TEXT("Chat"), A::AlignStart, TEXT("Chat"), A::Before));
		L.Add(Snapped(Make(TEXT("Chat2"), BottomLeft, {0.0, 459.0}, {919.0, 184.0}, {915.0, 180.0}), TEXT("Chat1"), A::AlignStart, TEXT("Chat1"), A::Before));
		L.Add(Make(TEXT("Chat4"), BottomRight, {354.0, 0.0}, {715.0, 275.0}, {711.0, 271.0}));
		L.Add(Snapped(Make(TEXT("Chat3"), BottomRight, {354.0, 275.0}, {715.0, 184.0}, {711.0, 180.0}), TEXT("Chat4"), A::AlignStart, TEXT("Chat4"), A::Before));
		L.Add(Snapped(Make(TEXT("FindTargetWindow"), Left, {0.0, 23.0}, {460.0, 476.0}), TEXT("Chat1"), A::AlignStart, TEXT("Chat1"), A::Before));
		L.Add(Make(TEXT("PackWindow_"), BottomRight, {0.0, 175.0}, {354.0, 645.0}));
		// The windows opened from them.
		L.Add(Make(TEXT("Menu1"), Middle, {-1.0, -117.0}, {880.0, 700.0}));
		L.Add(Make(TEXT("Menu2"), Middle, {48.0, -217.0}, {880.0, 700.0}));
		L.Add(Make(TEXT("Menu3"), Middle, {305.0, -136.0}, {880.0, 700.0}));
		L.Add(Make(TEXT("Menu4"), TopLeft, {239.0, 120.0}, {880.0, 700.0}));
		L.Add(Make(TEXT("Menu5"), Middle, {513.0, -149.0}, {880.0, 700.0}));
		L.Add(Make(TEXT("AutopackWindow"), Right, {399.0, -117.0}, {882.0, 700.0}));
		L.Add(Make(TEXT("GlobalInventoryWindow"), Middle, {44.0, -99.0}, {1280.0, 768.0}));
		L.Add(Make(TEXT("MacroWindow"), Left, {615.0, -119.0}, {612.0, 647.0}));
		L.Add(Make(TEXT("Examine"), TopRight, {623.0, 0.0}, {368.0, 1107.0}, {360.0, 1059.0}));
		L.Add(Make(TEXT("Loot"), Bottom, {33.0, 359.0}, {908.0, 146.0}));
		L.Add(Snapped(Make(TEXT("Vendor"), Bottom, {-17.0, 329.0}, {924.0, 212.0}), nullptr, A::None, TEXT("ShortcutBars"), A::Before));
		L.Add(Snapped(Make(TEXT("Wiki"), Bottom, {26.0, 327.0}, {1096.0, 768.0}, {1088.0, 760.0}), nullptr, A::None, TEXT("ShortcutBars"), A::Before));
		return L;
	}
}

TConstArrayView<FEntry> Entries()
{
	static const TArray<FEntry> List = MakeEntries();
	return List;
}

const FEntry* Find(const FString& Id)
{
	for (const FEntry& E : Entries())
	{
		const FString Name(E.Id);
		if (Name.EndsWith(TEXT("_")) ? Id.StartsWith(Name) : Id == Name)
		{
			return &E;
		}
	}
	return nullptr;
}

namespace
{
	TOptional<bool>& EnabledForTests()
	{
		static TOptional<bool> V;
		return V;
	}
}

void SetEnabledForTests(TOptional<bool> bOn)
{
	EnabledForTests() = bOn;
}

bool IsEnabled()
{
	return EnabledForTests().IsSet() ? EnabledForTests().GetValue() : !GIsAutomationTesting;
}

void Apply(FPersonalUIWindowSpec& Spec)
{
	const FEntry* E = IsEnabled() ? Find(Spec.Id) : nullptr;
	if (!E)
	{
		return;
	}
	Spec.DefaultPlace = E->Anchor;
	Spec.DefaultOffsetCss = E->OffsetCss;
	Spec.bDefaultFromEdges = true;
	FPersonalUIWindowSaved& S = Spec.DefaultState;
	S = FPersonalUIWindowSaved();
	// The vitals' size is his in their one-row form only (a size is kept in the form it was set in).
	const bool bVitalsOtherForm = Spec.Id == TEXT("HudVitals") && !(Spec.DefaultInsideCss.X > Spec.DefaultInsideCss.Y && Spec.DefaultInsideCss.Y < 40.0);
	if (E->InsideCss.X > 0.0 && !bVitalsOtherForm && !Spec.IsStepped())
	{
		S.bHasSize = true;
		S.InsideCss = E->InsideCss;
	}
	S.bPinned = E->bPinned;
	S.Scale = E->Scale;
	for (int32 A = 0; A < 2; ++A)
	{
		S.AttachTo[A] = E->AttachTo[A] ? FString(E->AttachTo[A]) : FString();
		S.Attach[A] = E->Attach[A];
	}
	Spec.bHasDefaultState = true;
	if (E->bBetween)
	{
		Spec.DefaultRoomLeft = {TEXT("Chat"), TEXT("PluginBar")};
		Spec.DefaultRoomRight = {TEXT("AuxiliaryBar")};
		Spec.bDefaultShrinkToRoom = E->bShrink && !bVitalsOtherForm;
	}
}

FIntPoint TargetBarAt(FIntPoint Screen, FIntPoint SizePx, int32 Step)
{
	return FIntPoint(Screen.X - SizePx.X - PersonalUISizes::CssPx(TargetBarRightCss, Step), Screen.Y - SizePx.Y - PersonalUISizes::CssPx(TargetBarBottomCss, Step));
}

namespace
{
	FAutoConsoleCommand GWindowsCommand(TEXT("personal.UI.Windows"),
		TEXT("New interface, the default layout: every open window's place and size in the log, with the screen and the Interface Scale step."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			const FPersonalUIDesk& D = PersonalUIWindows::Desk();
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: windows on a %dx%d screen at %d%%:"), D.GetScreen().X, D.GetScreen().Y, D.GetStep());
			for (const FString& Id : D.Order())
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s%s"), *PersonalUIWindows::Describe(Id), D.FindSaved(Id) ? TEXT(", saved") : TEXT(""));
			}
		}));
}
}
