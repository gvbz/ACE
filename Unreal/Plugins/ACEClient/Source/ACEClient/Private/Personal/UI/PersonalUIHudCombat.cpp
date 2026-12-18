// New interface, stage F run 2 (2026-11-29): the combat bar and the jump meter. The rules, the state and the hub's part; the
// widgets are in PersonalUIHudCombatWidgets.cpp, the friend-line helpers in PersonalUIHudRetail.cpp.
#include "Personal/UI/PersonalUIHudCombat.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "HAL/IConsoleManager.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Widgets/Layout/SBox.h"

namespace PersonalUIHudCombatData
{
	struct FCombatHub
	{
		TOptional<PersonalUIHudCombat::FCombatState> TestState;
		TArray<FString> Actions;
		/** The new interface was on at the last tick (retail's window is shown again when it goes off). */
		bool bWasActive = false;
		/** What the windows showed at the last tick (for the log). */
		bool bCombatShown = false;
		bool bJumpShown = false;
		SIZE_T JumpKind = 0;
		/** Run helper: the jump meter shown with this charge. */
		TOptional<float> RunJump;
	};

	FCombatHub& Hub()
	{
		static FCombatHub S;
		return S;
	}

	void Act(const FString& What, const TCHAR* Source)
	{
		Hub().Actions.Add(What);
		PersonalUIHud::Log(FString::Printf(TEXT("combat %s (%s)"), *What, Source));
	}

	/**
	 * Fixes after build 4b (snapping): the dark edge and the thin line the bars draw outside their ground (PaintGround in
	 * PersonalUIHudCombatWidgets.cpp: 2 lines of max(1, 1 css px)). The windows are this much larger on each side and their content is
	 * padded by it, so the window's rectangle (what snaps and attaches) is the drawn outer edge; the ground keeps its size.
	 */
	int32 EdgePx(int32 Step)
	{
		return 2 * FMath::Max(1, PersonalUISizes::CssPx(1.f, Step));
	}

	/** A bar's content in its window, padded by the drawn edge; a press there is the window's (its frame), as on the bar. */
	TSharedRef<SWidget> Padded(const TSharedRef<SWidget>& Bar)
	{
		return SNew(SBox).Visibility(EVisibility::Visible).Padding_Lambda([] { return FMargin(PersonalUIScale::Units(EdgePx(PersonalUIScale::Step()))); })[Bar];
	}

	FPersonalUIWindowSpec CombatSpec()
	{
		using namespace PersonalUIHudCombat;
		FPersonalUIWindowSpec Spec;
		Spec.Id = CombatId;
		Spec.bOwnLook = true;
		Spec.bHud = true;
		Spec.bClose = false;
		Spec.bPin = false;
		Spec.bSnaps = true;
		Spec.bOwnSave = true;
		// The ground is 560 by 82 css px at its narrowest. The frame for the bands: 3, and the drawn edge (fixes after build 4b: the window
		// ends at the drawn outer edge).
		Spec.FramePxAt = [](int32 Step) { return PersonalUISizes::CssPx(FrameCss, Step) + EdgePx(Step); };
		Spec.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(HeightCss, Step); };
		Spec.Resize = EPersonalUIResize::LeftRight;
		Spec.DefaultInsideCss = FVector2D(MinWidthCss - 2.f * FrameCss, HeightCss - 2.f * FrameCss);
		Spec.MinInsideCss = Spec.DefaultInsideCss;
		Spec.MaxInsideCss = FVector2D(MaxWidthCss - 2.f * FrameCss, HeightCss - 2.f * FrameCss);
		// Retail's combat window: at the bottom center.
		Spec.DefaultPlace = FVector2D(0.5, 1.0);
		return Spec;
	}

	FPersonalUIWindowSpec JumpSpec()
	{
		using namespace PersonalUIHudCombat;
		FPersonalUIWindowSpec Spec;
		Spec.Id = JumpId;
		Spec.bOwnLook = true;
		Spec.bHud = true;
		Spec.bClose = false;
		Spec.bPin = false;
		Spec.bSnaps = true;
		Spec.bOwnSave = true;
		Spec.FramePxAt = [](int32 Step) { return PersonalUISizes::CssPx(FrameCss, Step) + EdgePx(Step); };
		Spec.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(JumpHeightCss, Step); };
		// HUD sizes (2026-11-29): its width by its left or right edge, 560 to 1170, kept per character.
		Spec.Resize = EPersonalUIResize::LeftRight;
		Spec.DefaultInsideCss = FVector2D(JumpWidthCss - 2.f * FrameCss, JumpHeightCss - 2.f * FrameCss);
		Spec.MinInsideCss = Spec.DefaultInsideCss;
		Spec.MaxInsideCss = FVector2D(JumpMaxWidthCss - 2.f * FrameCss, JumpHeightCss - 2.f * FrameCss);
		// Retail's power bar window: its saved place, else the middle of the screen.
		Spec.DefaultPlace = FVector2D(0.5, 0.5);
		return Spec;
	}

	/** The words' font (700 12px/18px) for the right word's width. */
	PersonalUIFonts::FSpec WordSpec()
	{
		PersonalUIFonts::FSpec S;
		S.bBold = true;
		S.Css = 12.f;
		S.LineCss = 18.f;
		return S;
	}
}

namespace PersonalUIHudCombat
{
const TCHAR* const CombatId = TEXT("HudCombat");
const TCHAR* const JumpId = TEXT("HudJump");
const TCHAR* const RetailCombatWindow = TEXT("RootGameplay_FloatyCombatPanel_Field");
const TCHAR* const RetailPowerBarWindow = TEXT("RootGameplay_PowerBar_Field");

const TCHAR* HeightLabel(uint32 Height)
{
	return Height == High ? TEXT("High") : Height == Low ? TEXT("Low") : TEXT("Medium");
}

bool IsMeleeOrMissile(int32 Mode)
{
	return Mode == int32(ACECombatMode::Melee) || Mode == int32(ACECombatMode::Missile);
}

bool IsMissile(int32 Mode)
{
	return Mode == int32(ACECombatMode::Missile);
}

bool ShowsCombatBar(const FCombatState& S)
{
	// ApplyCombatModeInternal and RefreshCombatPanelOverlays: the window in melee and missile unless Advanced (magic is the spell bar,
	// which the new interface does not show). 2026-11-29 (gvbz): the Action Deck's "Hide native melee / missile bar" no longer applies
	// (the Action Deck is off while the new interface is on); bDeckHides is only logged.
	return S.bValid && IsMeleeOrMissile(S.Mode) && !S.bAdvanced;
}

bool ShowsCharge(const FCombatState& S)
{
	return S.bCharging || S.bRequestSent || S.bRepeating;
}

bool ShowsAdvancedPower(const FCombatState& S)
{
	// RefreshPowerbarOverlay: bAttack.
	return S.bValid && IsMeleeOrMissile(S.Mode) && S.bAdvanced && ShowsCharge(S);
}

bool ShowsJumpMeter(const FCombatState& S)
{
	return S.bValid && (S.Jump > .01f || ShowsAdvancedPower(S));
}

float JumpMeterFill(const FCombatState& S)
{
	return S.Jump > .01f ? FMath::Clamp(S.Jump, 0.f, 1.f) : FMath::Clamp(S.Charge, 0.f, 1.f);
}

float BarValue(const FCombatState& S)
{
	return ShowsCharge(S) ? FMath::Clamp(S.Charge, 0.f, 1.f) : FMath::Clamp(S.Mark, 0.f, 1.f);
}

const TCHAR* EndWord(int32 Mode)
{
	return IsMissile(Mode) ? TEXT("Accuracy") : TEXT("Power");
}

FSlateFontInfo WordFont()
{
	return PersonalUIFonts::Font(PersonalUIHudCombatData::WordSpec());
}

float RightWordCss(int32 Mode)
{
	return PersonalUIText::CssWidth(EndWord(Mode), WordFont(), 100);
}

float ChargeAt(double Elapsed, bool bDualWield)
{
	return FMath::Clamp(float(Elapsed) / FMath::Max(.05f, bDualWield ? .8f : 1.f), 0.f, 1.f);
}

float ReleasePower(float Mark, float Charged, bool bAdvanced)
{
	return bAdvanced ? Charged : FMath::Max(Mark, Charged);
}

float StepMark(float Mark, int32 Delta)
{
	const int32 Step = FMath::FloorToInt(Mark * 6.f + .5f);
	return float(FMath::Clamp(Step + Delta, 0, 6)) / 6.f;
}

FLayout Layout(float WidthCss, float RightWordCss)
{
	FLayout L;
	const float W = ClampWidth(WidthCss);
	// The heights' column at the right, as wide as its buttons' words take (98 at 15 px text, 2026-11-29; it was 100.34 at 16 px); the main
	// part's bar 10 in from its left, 12 from its right.
	const float Column = 98.f;
	const float Main = W - Column;
	// The bar grows with the window up to its pictures' width (754: the README's widest bar; the reference's rects give 437.66 at 560).
	L.Bar = {10.f, 13.f, FMath::Min(Main - 22.f, MaxBarCss), 18.f};
	// 2026-11-30 (gvbz, audit): the slider runs the whole bar (before: between the two words, so the green could reach neither end), and
	// the words sit a mark's width further in, so the mark at either end covers no text.
	L.LeftWord = {L.Bar.X + MarkCss, L.Bar.Y, 56.f, L.Bar.H};
	const float RightW = FMath::Max(56.f, RightWordCss + 16.f);
	L.RightWord = {L.Bar.Right() - MarkCss - RightW, L.Bar.Y, RightW, L.Bar.H};
	L.Slider = L.Bar;
	for (int32 I = 0; I < 3; ++I)
	{
		L.Gems[I] = {10.f + 38.f * float(I), 44.f, 28.f, 28.f};
		L.Heights[I] = {Main + 1.f, 1.f + 27.f * float(I), Column - 2.f, 26.f};
	}
	return L;
}

float MarkLeft(const FLayout& L, float Value)
{
	return L.Slider.X + FMath::Clamp(Value, 0.f, 1.f) * FMath::Max(0.f, L.Slider.W - MarkCss);
}

float BrightEnd(const FLayout& L, float Value)
{
	// 2026-11-30: the green ends at the value's share of the bar: at its left end at 0, at its right end at 1 (always under the mark).
	return L.Slider.X + FMath::Clamp(Value, 0.f, 1.f) * L.Slider.W;
}

float ValueAt(const FLayout& L, float X, float GrabCss)
{
	return FMath::Clamp((X - L.Slider.X - GrabCss) / FMath::Max(1.f, L.Slider.W - MarkCss), 0.f, 1.f);
}

float ClampWidth(float WidthCss)
{
	return FMath::Clamp(WidthCss, MinWidthCss, MaxWidthCss);
}

float ClampJumpWidth(float WidthCss)
{
	return FMath::Clamp(WidthCss, JumpWidthCss, JumpMaxWidthCss);
}

FBarSpans BarSpans(int32 BarPx, int32 TexturePx, int32 PadPx, int32 EndPx)
{
	// The picture's pad left of the bar, its left part, then its right edge with the pad after it.
	FBarSpans S;
	const int32 Left = FMath::Clamp(BarPx - EndPx, 0, FMath::Max(0, TexturePx - 2 * PadPx - EndPx));
	S.LeftSrc = 0;
	S.LeftW = PadPx + Left;
	S.EndW = FMath::Min(EndPx + PadPx, TexturePx);
	S.EndSrc = TexturePx - S.EndW;
	return S;
}

FCombatState State()
{
	using namespace PersonalUIHudCombatData;
	if (Hub().TestState)
	{
		return *Hub().TestState;
	}
	FCombatState S;
	FPersonalNewInterface::ReadCombat(PersonalUIHud::Binder(), S);
	if (Hub().RunJump)
	{
		S.Jump = FMath::Max(S.Jump, *Hub().RunJump);
	}
	return S;
}

void SetStateForTests(TOptional<FCombatState> InState)
{
	PersonalUIHudCombatData::Hub().TestState = InState;
}

float WidthCss()
{
	const FPersonalUIDesk& D = PersonalUIWindows::Desk();
	if (D.IsOpen(CombatId))
	{
		return ClampWidth(float(D.InsidePx(CombatId).X) * 100.f / float(D.GetStep()) + 2.f * FrameCss);
	}
	if (const FPersonalUIWindowSaved* S = D.FindState(CombatId); S && S->bHasSize)
	{
		return ClampWidth(float(S->InsideCss.X) + 2.f * FrameCss);
	}
	return MinWidthCss;
}

void SetWidthCss(float InWidthCss)
{
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIWindowSaved S = D.FindState(CombatId) ? *D.FindState(CombatId) : FPersonalUIWindowSaved();
	S.InsideCss = FVector2D(ClampWidth(InWidthCss) - 2.f * FrameCss, HeightCss - 2.f * FrameCss);
	S.bHasSize = true;
	D.SetSaved(CombatId, &S);
	PersonalUIWindows::Save();
	PersonalUIHud::Log(FString::Printf(TEXT("combat bar width %.0f css px"), ClampWidth(InWidthCss)));
}

float JumpWidthNowCss()
{
	const FPersonalUIDesk& D = PersonalUIWindows::Desk();
	if (D.IsOpen(JumpId))
	{
		return ClampJumpWidth(float(D.InsidePx(JumpId).X) * 100.f / float(D.GetStep()) + 2.f * FrameCss);
	}
	if (const FPersonalUIWindowSaved* S = D.FindState(JumpId); S && S->bHasSize)
	{
		return ClampJumpWidth(float(S->InsideCss.X) + 2.f * FrameCss);
	}
	return JumpWidthCss;
}

void SetJumpWidthCss(float InWidthCss)
{
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIWindowSaved S = D.FindState(JumpId) ? *D.FindState(JumpId) : FPersonalUIWindowSaved();
	S.InsideCss = FVector2D(ClampJumpWidth(InWidthCss) - 2.f * FrameCss, JumpHeightCss - 2.f * FrameCss);
	S.bHasSize = true;
	D.SetSaved(JumpId, &S);
	PersonalUIWindows::Save();
	PersonalUIHud::Log(FString::Printf(TEXT("jump meter width %.0f css px"), ClampJumpWidth(InWidthCss)));
}

void SetJumpShownForRun(TOptional<float> Charge)
{
	PersonalUIHudCombatData::Hub().RunJump = Charge;
	PersonalUIHud::Log(Charge ? FString::Printf(TEXT("jump meter shown for the run (charge %.2f)"), *Charge) : FString(TEXT("jump meter as the game says")));
}

void PressHeight(uint32 Height, const TCHAR* Source)
{
	using namespace PersonalUIHudCombatData;
	if (Hub().TestState)
	{
		Hub().TestState->Height = Height;
		Hub().TestState->bCharging = true;
	}
	else if (!FPersonalNewInterface::PressCombatHeight(PersonalUIHud::Binder(), Height))
	{
		Act(FString::Printf(TEXT("press %s: no attack (not in melee or missile combat)"), HeightLabel(Height)), Source);
		return;
	}
	Act(FString::Printf(TEXT("press %s"), HeightLabel(Height)), Source);
}

void ReleaseHeight(const TCHAR* Source)
{
	using namespace PersonalUIHudCombatData;
	if (Hub().TestState)
	{
		Hub().TestState->bCharging = false;
	}
	else
	{
		FPersonalNewInterface::ReleaseCombatHeight(PersonalUIHud::Binder());
	}
	Act(TEXT("release"), Source);
}

void SetMark(float Value, const TCHAR* Source)
{
	using namespace PersonalUIHudCombatData;
	const float V = FMath::Clamp(Value, 0.f, 1.f);
	if (Hub().TestState)
	{
		Hub().TestState->Mark = V;
	}
	else
	{
		FPersonalNewInterface::SetCombatMark(PersonalUIHud::Binder(), V);
	}
	// The drag's moves are not logged one by one; its press and release are (the widget logs those).
	Hub().Actions.Add(FString::Printf(TEXT("mark %.3f"), V));
}

const TCHAR* ToggleLabel(int32 Index)
{
	return Index == 0 ? TEXT("Auto Repeat") : Index == 1 ? TEXT("Auto Target") : TEXT("View Combat");
}

bool IsToggleOn(const FCombatState& S, int32 Index)
{
	return Index == 0 ? S.bAutoRepeat : Index == 1 ? S.bAutoTarget : S.bViewCombat;
}

void ClickToggle(int32 Index, const TCHAR* Source)
{
	using namespace PersonalUIHudCombatData;
	static const TCHAR* Retail[3] = {TEXT("AutoRepeatAttack"), TEXT("AutoTarget"), TEXT("ViewCombatTarget")};
	const int32 I = FMath::Clamp(Index, 0, 2);
	if (Hub().TestState)
	{
		bool& B = I == 0 ? Hub().TestState->bAutoRepeat : I == 1 ? Hub().TestState->bAutoTarget : Hub().TestState->bViewCombat;
		B = !B;
	}
	else
	{
		// Retail's own click on its check box (HandleNamedClick): the binder's copy and the character option, sent to the server.
		FPersonalNewInterface::ClickRetailElement(PersonalUIHud::Binder(), Retail[I]);
	}
	Act(FString::Printf(TEXT("toggle %s: %s"), Retail[I], IsToggleOn(State(), I) ? TEXT("on") : TEXT("off")), Source);
}

TArray<FString> ActionsForTests()
{
	return PersonalUIHudCombatData::Hub().Actions;
}

void ClearActionsForTests()
{
	PersonalUIHudCombatData::Hub().Actions.Reset();
}

const TCHAR* RetailWindowFor(const FString& Id)
{
	return Id == JumpId ? RetailPowerBarWindow : RetailCombatWindow;
}

void SyncWindowsForTests()
{
	using namespace PersonalUIHudCombatData;
	FCombatHub& H = Hub();
	const FCombatState S = State();
	const bool bCombat = ShowsCombatBar(S);
	if (bCombat != PersonalUIWindows::IsOpen(CombatId))
	{
		if (bCombat)
		{
			PersonalUIWindows::Open(CombatSpec(), Padded(SNew(SPersonalUICombatBar)));
		}
		else
		{
			PersonalUIWindows::Close(CombatId, TEXT("combat"));
		}
	}
	const bool bJump = ShowsJumpMeter(S);
	if (bJump != PersonalUIWindows::IsOpen(JumpId))
	{
		if (bJump)
		{
			PersonalUIWindows::Open(JumpSpec(), Padded(SNew(SPersonalUIJumpMeter)));
		}
		else
		{
			PersonalUIWindows::Close(JumpId, S.Jump > .01f ? TEXT("jump") : TEXT("combat"));
		}
	}
	if (bCombat != H.bCombatShown)
	{
		H.bCombatShown = bCombat;
		PersonalUIHud::Log(FString::Printf(TEXT("combat bar %s (mode %d%s%s)"), bCombat ? TEXT("shown") : TEXT("hidden"), S.Mode,
			S.bAdvanced ? TEXT(", Advanced Combat Interface") : TEXT(""), S.bDeckHides ? TEXT(", the Action Deck hides the native bar") : TEXT("")));
	}
	if (bJump != H.bJumpShown)
	{
		H.bJumpShown = bJump;
		PersonalUIHud::Log(FString::Printf(TEXT("jump meter %s%s"), bJump ? TEXT("shown") : TEXT("hidden"),
			bJump ? (S.Jump > .01f ? TEXT(" (jump)") : TEXT(" (the Advanced power bar)")) : TEXT("")));
	}
}

void Tick()
{
	using namespace PersonalUIHudCombatData;
	FCombatHub& H = Hub();
	const bool bActive = FPersonalNewInterface::IsActive();
	if (!bActive)
	{
		if (H.bWasActive)
		{
			// The new interface went off: retail's combat window as the binder shows it for its mode (it was hidden in every mode).
			H.bWasActive = false;
			H.bCombatShown = H.bJumpShown = false;
			FPersonalNewInterface::ShowRetailCombatWindow(PersonalUIHud::Binder());
			PersonalUIHud::Log(TEXT("combat: retail's combat window back (the new interface off)"));
		}
		return;
	}
	H.bWasActive = true;
	if (!PersonalUIWindows::HasLayer())
	{
		return;
	}
	SyncWindowsForTests();
}

FString Describe()
{
	const FCombatState S = State();
	const FLayout L = Layout(WidthCss(), RightWordCss(S.Mode));
	return FString::Printf(TEXT("combat: mode %d%s%s; mark %.3f, charge %.3f%s; height %s; Auto Repeat %s, Auto Target %s, View Combat %s; jump %.2f; ")
		TEXT("bar %s, width %.0f css px (power bar %.2f); jump meter %s, width %.0f css px; retail's combat window %s"),
		S.Mode, S.bAdvanced ? TEXT(", Advanced") : TEXT(""), S.bDeckHides ? TEXT(", the deck hides the native bar") : TEXT(""), S.Mark, S.Charge,
		S.bCharging ? TEXT(" (charging)") : S.bRequestSent ? TEXT(" (sent)") : S.bRepeating ? TEXT(" (repeating)") : TEXT(""), HeightLabel(S.Height),
		S.bAutoRepeat ? TEXT("on") : TEXT("off"), S.bAutoTarget ? TEXT("on") : TEXT("off"), S.bViewCombat ? TEXT("on") : TEXT("off"), S.Jump,
		PersonalUIWindows::IsOpen(CombatId) ? *PersonalUIWindows::Describe(CombatId) : TEXT("hidden"), WidthCss(), L.Bar.W,
		PersonalUIWindows::IsOpen(JumpId) ? *PersonalUIWindows::Describe(JumpId) : TEXT("hidden"), JumpWidthNowCss(),
		FPersonalNewInterface::IsWindowReplaced(RetailCombatWindow) ? TEXT("replaced") : TEXT("not replaced"));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// personal.UI.Combat

namespace PersonalUIHudCombatConsole
{
	static FAutoConsoleCommand Command(
		TEXT("personal.UI.Combat"),
		TEXT("New interface, stage F run 2: the combat bar and the jump meter. No argument: their state in the log. width <css px>; ")
		TEXT("jumpwidth <css px> (the jump meter, 560 to 1170); jumpshow <0..1> (run helper: the jump meter shown with that charge; 0 as the game says); ")
		TEXT("where jumpedge left|right (a point on the jump meter's sizing band, for a real drag); ")
		TEXT("mark <0..1>; toggle repeat|target|view (retail's check box click); where height high|medium|low | where bar <0..1> (the point ")
		TEXT("on the power bar for that mark) | where mark | where toggle repeat|target|view | where edge left|right (a point on that sizing ")
		TEXT("band, for a real drag): desktop pixels, for a real click."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			using namespace PersonalUIHudCombat;
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			auto ToggleIndex = [](const FString& Name)
			{
				const FString N = Name.ToLower();
				return N == TEXT("repeat") ? 0 : N == TEXT("target") ? 1 : N == TEXT("view") ? 2 : INDEX_NONE;
			};
			auto HeightOf = [](const FString& Name)
			{
				const FString N = Name.ToLower();
				return N == TEXT("high") ? High : N == TEXT("low") ? Low : Medium;
			};
			if (Verb == TEXT("width") && Args.Num() > 1)
			{
				SetWidthCss(FCString::Atof(*Args[1]));
			}
			else if (Verb == TEXT("jumpwidth") && Args.Num() > 1)
			{
				SetJumpWidthCss(FCString::Atof(*Args[1]));
			}
			else if (Verb == TEXT("jumpshow") && Args.Num() > 1)
			{
				const float Charge = FCString::Atof(*Args[1]);
				SetJumpShownForRun(Charge > 0.f ? TOptional<float>(FMath::Clamp(Charge, 0.02f, 1.f)) : TOptional<float>());
			}
			else if (Verb == TEXT("mark") && Args.Num() > 1)
			{
				SetMark(FCString::Atof(*Args[1]), TEXT("console"));
				PersonalUIHud::Log(FString::Printf(TEXT("combat mark %.3f (console)"), State().Mark));
			}
			else if (Verb == TEXT("toggle") && Args.Num() > 1 && ToggleIndex(Args[1]) != INDEX_NONE)
			{
				ClickToggle(ToggleIndex(Args[1]), TEXT("console"));
			}
			else if (Verb == TEXT("where") && Args.Num() > 1)
			{
				const FString What = FString::Join(TArrayView<const FString>(Args), TEXT(" "));
				const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(CombatId);
				const TSharedPtr<SPersonalUICombatBar> Bar = W ? SPersonalUICombatBar::FindIn(W->GetContent()) : nullptr;
				FVector2D At = FVector2D::ZeroVector;
				bool bFound = false;
				auto Point = [&](const TSharedPtr<SWidget>& Widget, FVector2D LocalShare)
				{
					if (!Widget || Widget->GetCachedGeometry().GetLocalSize().X <= 0.f)
					{
						return false;
					}
					const FGeometry& G = Widget->GetCachedGeometry();
					At = FVector2D(G.LocalToAbsolute(FVector2D(G.GetLocalSize()) * LocalShare));
					return true;
				};
				const FString P = Args[1].ToLower();
				if (P == TEXT("height") && Args.Num() > 2 && Bar)
				{
					bFound = Point(Bar->GetHeightButton(HeightOf(Args[2])), FVector2D(.5, .5));
				}
				else if (P == TEXT("toggle") && Args.Num() > 2 && Bar && ToggleIndex(Args[2]) != INDEX_NONE)
				{
					bFound = Point(Bar->GetToggle(ToggleIndex(Args[2])), FVector2D(.5, .5));
				}
				else if ((P == TEXT("bar") || P == TEXT("mark")) && Bar && Bar->GetPowerBar())
				{
					// The mark's middle for that value (the mark now for "mark").
					const float V = P == TEXT("mark") ? State().Mark : FCString::Atof(Args.Num() > 2 ? *Args[2] : TEXT("0.5"));
					const TSharedPtr<SPersonalUICombatPowerBar> PB = Bar->GetPowerBar();
					const FGeometry& G = PB->GetCachedGeometry();
					const int32 Step = PersonalUIScale::Step();
					const FLayout L = Layout(WidthCss(), RightWordCss(State().Mode));
					const float Px = float(PersonalUISizes::CssPx(BrightEnd(L, V) - L.Bar.X, Step));
					const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
					if (G.GetLocalSize().X > 0.f)
					{
						At = FVector2D(G.LocalToAbsolute(FVector2D(Px / Scale, G.GetLocalSize().Y * .5f)));
						bFound = true;
					}
				}
				else if (P == TEXT("jumpedge") && Args.Num() > 2)
				{
					// The jump meter's sizing band (2 css px in), for a real drag.
					const TSharedPtr<SPersonalUIFrameWindow> J = PersonalUIWindows::Find(JumpId);
					const FGeometry G = J ? J->GetCachedGeometry() : FGeometry();
					const FVector2D Size = FVector2D(G.GetLocalSize());
					const float In = 2.f * float(PersonalUIScale::Step()) / 100.f / (G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f);
					if (J && Size.X > 0.f)
					{
						At = FVector2D(G.LocalToAbsolute(Args[2].ToLower() == TEXT("left") ? FVector2D(In, Size.Y / 2.0) : FVector2D(Size.X - In, Size.Y / 2.0)));
						bFound = true;
					}
				}
				else if (P == TEXT("edge") && Args.Num() > 2 && W)
				{
					// A point on the sizing band (2 css px in), for a real drag.
					const FGeometry& G = W->GetCachedGeometry();
					const FVector2D Size = FVector2D(G.GetLocalSize());
					const float In = 2.f * float(PersonalUIScale::Step()) / 100.f / (G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f);
					if (Size.X > 0.f)
					{
						At = FVector2D(G.LocalToAbsolute(Args[2].ToLower() == TEXT("left") ? FVector2D(In, Size.Y / 2.0) : FVector2D(Size.X - In, Size.Y / 2.0)));
						bFound = true;
					}
				}
				PersonalUIHud::Log(bFound ? FString::Printf(TEXT("%s = %d %d"), *What, FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y)) : FString::Printf(TEXT("%s = none"), *What));
				return;
			}
			PersonalUIHud::Log(Describe());
		}));
}
