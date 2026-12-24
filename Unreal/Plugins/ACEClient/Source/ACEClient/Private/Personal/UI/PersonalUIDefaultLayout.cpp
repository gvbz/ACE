#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACERuntimeOptions.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"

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

	const FVector2D TopLeft(0.0, 0.0), Top(0.5, 0.0), TopRight(1.0, 0.0), Left(0.0, 0.5), Middle(0.5, 0.5), Right(1.0, 0.5),
		BottomLeft(0.0, 1.0), Bottom(0.5, 1.0), BottomRight(1.0, 1.0);

	TArray<FEntry> Make3440x1440()
	{
		using A = EPersonalUIAttach;
		TArray<FEntry> L;
		// Read from gvbz's saved places on Conquest (UIHud.json, UIWindows.json, UIBackpack.json; 2026-12-16), 3440 by 1440 at 100%.
		// The standing layout along the bottom: the main chat at the left with the plugin bar beside it, the vitals in one row along
		// the bottom edge with the status bar on them, the Shortcut Menu above, the combat bar on it, the Auxiliary Menu at the
		// right, the target window and the main pack's window above it at the right edge, the Compass at the top left.
		// On a narrower screen the vitals, the status bar and the Shortcut Menu stay between the chat group and the Auxiliary Menu, and
		// the vitals are no longer than that room.
		L.Add(Between(Make(TEXT("HudVitals"), Bottom, {13.0, 0.0}, {1204.0, 32.0}, {1200.0, 28.0}), true));
		// The status bar free on the vitals by its place, as his 3440x1440 folder saved it (2026-12-16 evening; the same place).
		L.Add(Between(Make(TEXT("HudStatus"), Bottom, {13.0, 32.0}, {242.0, 38.0})));
		L.Add(Between(Pinned(Make(TEXT("ShortcutBars"), Bottom, {-5.0, 88.0}, {764.0, 239.0}), 140)));
		L.Add(Make(TEXT("AuxiliaryBar"), BottomRight, {0.0, 0.0}, {354.0, 102.0}));
		// The combat bar, the jump meter and the Compass: his 3440x1440 folder (Personal/Layouts/3440x1440, 'local test/gvbz',
		// 2026-12-16): the jump meter snapped on the combat bar, as wide; the Compass at the top edge, its ring 367.
		L.Add(Snapped(Make(TEXT("HudCombat"), Bottom, {-5.0, 327.0}, {764.0, 86.0}, {754.0, 76.0}),
			TEXT("ShortcutBars"), A::AlignStart, TEXT("ShortcutBars"), A::Before));
		L.Add(Snapped(Make(TEXT("HudJump"), Bottom, {-5.0, 413.0}, {764.0, 36.0}, {754.0, 26.0}), TEXT("HudCombat"), A::AlignStart, TEXT("HudCombat"), A::Before));
		L.Add(Make(TEXT("HudEffects"), Top, {372.0, 105.0}, {368.0, 741.0}, {360.0, 693.0}));
		L.Add(Make(TEXT("HudCompass"), TopLeft, {9.0, 1.0}, {391.0, 479.0}));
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

	/** A layout made from the 3440x1440 one: the windows he arranged on its screen replace that layout's. */
	struct FFrom3440
	{
		TArray<FEntry> L = Make3440x1440();
		/** His saved file's pixels at the layout's own Interface Scale, in css px. */
		int32 Step = 100;
		FVector2D Css(double X, double Y) const { return FVector2D(X, Y) * 100.0 / Step; }
		void Set(const FEntry& E)
		{
			const int32 At = L.IndexOfByPredicate([&E](const FEntry& Each) { return FCString::Strcmp(Each.Id, E.Id) == 0; });
			check(At != INDEX_NONE);
			L[At] = E;
		}
	};

	TArray<FEntry> Make1920x1080()
	{
		using A = EPersonalUIAttach;
		// gvbz's arrangement (Personal/Layouts/1920x1080, 'local test/gvbz', 2026-12-16), 1920 by 1080 at 80%: the place each saved file
		// gives, in pixels from the edge or the centered place (snapped axes: where it would be without the window it follows). The
		// others as on 3440 by 1440. The vitals hang under the status bar; chat windows 3 and 4 at the right of the vitals.
		FFrom3440 F;
		F.Step = 80;
		F.Set(Make(TEXT("HudCompass"), TopLeft, F.Css(9, 4), F.Css(252, 320)));
		F.Set(Between(Make(TEXT("HudStatus"), Bottom, F.Css(-1, 28), F.Css(194, 30))));
		F.Set(Between(Snapped(Make(TEXT("HudVitals"), Bottom, F.Css(5, 0), F.Css(628, 26), {780.0, 28.235294117647058}), nullptr, A::None, TEXT("HudStatus"), A::After), true));
		F.Set(Between(Pinned(Make(TEXT("ShortcutBars"), Bottom, F.Css(-11, 58), F.Css(569, 179)), 130)));
		F.Set(Make(TEXT("Chat"), BottomLeft, F.Css(0, 0), F.Css(518, 220), {642.35294117647061, 270.58823529411762}));
		F.Set(Pinned(Snapped(Make(TEXT("PluginBar"), BottomLeft, F.Css(518, 120), {60.0, 167.0}), TEXT("Chat"), A::After, TEXT("Chat"), A::AlignStart)));
		F.Set(Snapped(Make(TEXT("Chat1"), BottomLeft, F.Css(0, 220), F.Css(518, 148), {642.5, 180.0}), TEXT("Chat"), A::AlignStart, TEXT("Chat"), A::Before));
		F.Set(Snapped(Make(TEXT("Chat2"), BottomLeft, F.Css(0, 368), F.Css(518, 148), {642.5, 180.0}), TEXT("Chat1"), A::AlignStart, TEXT("Chat1"), A::Before));
		F.Set(Snapped(Make(TEXT("Chat4"), BottomRight, F.Css(283, 0), F.Css(358, 221), {442.5, 271.25}), TEXT("HudVitals"), A::After, nullptr, A::None));
		F.Set(Snapped(Make(TEXT("Chat3"), BottomRight, F.Css(283, 221), F.Css(358, 148), {442.5, 180.0}), TEXT("Chat4"), A::AlignStart, TEXT("Chat4"), A::Before));
		F.Set(Make(TEXT("Menu1"), Middle, F.Css(4, -87), F.Css(704, 560)));
		F.Set(Make(TEXT("Menu2"), Right, F.Css(107, -47), F.Css(704, 560)));
		F.Set(Make(TEXT("AutopackWindow"), Right, F.Css(369, -85), {882.0, 700.0}));
		// The combat bar on the Shortcut Menu and the jump meter on it, both as wide as the menu (his folder, 2026-12-16).
		F.Set(Snapped(Make(TEXT("HudCombat"), Bottom, F.Css(-11, 237), F.Css(569, 69), {701.25, 76.0}), TEXT("ShortcutBars"), A::AlignStart, TEXT("ShortcutBars"), A::Before));
		F.Set(Snapped(Make(TEXT("HudJump"), Bottom, F.Css(-11, 306), F.Css(569, 29), {701.25, 26.0}), TEXT("HudCombat"), A::AlignStart, TEXT("HudCombat"), A::Before));
		return F.L;
	}

	TArray<FEntry> Make2560x1440()
	{
		using A = EPersonalUIAttach;
		// gvbz's arrangement (Personal/Layouts/2560x1440, 'local test/gvbz', 2026-12-16), 2560 by 1440 at 90%, as for 1920 by 1080.
		// The Shortcut Menu as on 3440 by 1440 (140%); chat windows 3 and 4 at the right of it.
		FFrom3440 F;
		F.Step = 90;
		F.Set(Make(TEXT("HudCompass"), TopLeft, F.Css(14, 4), F.Css(324, 404)));
		F.Set(Between(Make(TEXT("HudStatus"), Bottom, F.Css(13, 29), F.Css(218, 35))));
		F.Set(Between(Snapped(Make(TEXT("HudVitals"), Bottom, F.Css(15, 0), F.Css(1006, 29), {1113.3333333333333, 27.777777777777779}), nullptr, A::None, TEXT("HudStatus"), A::After), true));
		F.Set(Make(TEXT("Chat"), BottomLeft, F.Css(0, 0), F.Css(712, 248), {786.66666666666663, 271.11111111111109}));
		F.Set(Pinned(Snapped(Make(TEXT("PluginBar"), BottomLeft, F.Css(712, 134), {60.0, 167.0}), TEXT("Chat"), A::After, TEXT("Chat"), A::AlignStart)));
		F.Set(Snapped(Make(TEXT("Chat1"), BottomLeft, F.Css(0, 248), F.Css(712, 166), {786.66666666666663, 180.0}), TEXT("Chat"), A::AlignStart, TEXT("Chat"), A::Before));
		F.Set(Snapped(Make(TEXT("Chat2"), BottomLeft, F.Css(0, 414), F.Css(712, 166), {786.66666666666663, 180.0}), TEXT("Chat1"), A::AlignStart, TEXT("Chat1"), A::Before));
		// Chat windows 3 and 4 from the Shortcut Menu's right edge (1620) to the left edge of the Auxiliary Menu and the main pack's window
		// (2241, their 354 css px at 90% snapped to 319): 621 wide, one less than he saved, so they meet both without an overlap.
		const double ChatW = 621, ChatInsideCss = F.Css(ChatW - 2 * 2, 0).X;
		F.Set(Snapped(Make(TEXT("Chat4"), BottomRight, F.Css(319, 0), F.Css(ChatW, 248), {ChatInsideCss, 271.11111111111109}), TEXT("ShortcutBars"), A::After, nullptr, A::None));
		F.Set(Snapped(Make(TEXT("Chat3"), BottomRight, F.Css(319, 248), F.Css(ChatW, 166), {ChatInsideCss, 180.0}), TEXT("ShortcutBars"), A::After, TEXT("Chat4"), A::Before));
		F.Set(Snapped(Make(TEXT("HudCombat"), Bottom, F.Css(-4.5, 295), F.Css(687, 78), {752.22222222222217, 76.0}), TEXT("ShortcutBars"), A::AlignStart, TEXT("ShortcutBars"), A::Before));
		F.Set(Snapped(Make(TEXT("HudJump"), Bottom, F.Css(-4.5, 373), F.Css(687, 33), {752.22222222222217, 26.0}), TEXT("HudCombat"), A::AlignStart, TEXT("HudCombat"), A::Before));
		return F.L;
	}

	TArray<FEntry> Make3840x2160()
	{
		using A = EPersonalUIAttach;
		// gvbz's arrangement (Personal/Layouts/3840x2160, 'local test/gvbz', 2026-12-16), 3840 by 2160 at 120%, as for 1920 by 1080.
		// The vitals and chat windows 3 and 4 as on 3440 by 1440; the status bar on the vitals by its place; the Compass where the 3440 by
		// 1440 layout had it when he arranged this one (he left it there).
		FFrom3440 F;
		F.Step = 120;
		F.Set(Make(TEXT("HudCompass"), TopLeft, {9.0, 7.0}, {420.0, 508.0}));
		F.Set(Snapped(Make(TEXT("HudCombat"), Bottom, F.Css(-1, 443), F.Css(1050, 103), {865.0, 76.0}), TEXT("ShortcutBars"), A::AlignStart, TEXT("ShortcutBars"), A::Before));
		F.Set(Snapped(Make(TEXT("HudJump"), Bottom, F.Css(-1, 546), F.Css(1050, 43), {865.0, 26.0}), TEXT("HudCombat"), A::AlignStart, TEXT("HudCombat"), A::Before));
		F.Set(Between(Make(TEXT("HudStatus"), Bottom, F.Css(16, 38), F.Css(290, 46))));
		F.Set(Between(Pinned(Make(TEXT("ShortcutBars"), Bottom, F.Css(-1, 111), F.Css(1050, 332)), 160)));
		F.Set(Make(TEXT("Chat"), BottomLeft, F.Css(0, 0), F.Css(915, 442), {759.16666666666663, 365.0}));
		F.Set(Pinned(Snapped(Make(TEXT("PluginBar"), BottomLeft, F.Css(915, 292), {60.0, 167.0}), TEXT("Chat"), A::After, TEXT("Chat"), A::AlignStart)));
		F.Set(Snapped(Make(TEXT("Chat1"), BottomLeft, F.Css(0, 442), F.Css(915, 220), {759.16666666666663, 180.0}), TEXT("Chat"), A::AlignStart, TEXT("Chat"), A::Before));
		F.Set(Snapped(Make(TEXT("Chat2"), BottomLeft, F.Css(0, 662), F.Css(915, 220), {759.16666666666663, 180.0}), TEXT("Chat1"), A::AlignStart, TEXT("Chat1"), A::Before));
		return F.L;
	}

	struct FLayoutInfo
	{
		ELayout Layout;
		FIntPoint Screen;
		/** Interface Scale and Compass ring (gvbz's, 2026-12-16; the Shortcut Menu's scale is its entry's). */
		int32 InterfaceScale;
		double CompassRingCss;
		/** Chat Font Size (gvbz's, 2026-12-16): 2 Medium, 3 Large, 4 Extra Large. */
		int32 ChatFontSize;
	};
	const FLayoutInfo Infos[] = {
		{ELayout::S1920x1080, FIntPoint(1920, 1080), 80, 290.0, 2},
		{ELayout::S2560x1440, FIntPoint(2560, 1440), 90, 335.55555555555554, 3},
		{ELayout::S3440x1440, FIntPoint(3440, 1440), 100, 367.0, 3},
		{ELayout::S3840x2160, FIntPoint(3840, 2160), 120, PersonalUICompass::GvbzRingCss, 4},
	};

	const FLayoutInfo& InfoOf(ELayout Layout)
	{
		return Infos[FMath::Clamp(int32(Layout), 0, int32(UE_ARRAY_COUNT(Infos)) - 1)];
	}

	const TCHAR* const SettingsSection = TEXT("Personal.UI");
	const TCHAR* const LayoutKey = TEXT("DefaultLayout");

	struct FChoiceState
	{
		bool bRead = false;
		TOptional<ELayout> Saved;
		TOptional<ELayout> TestLayout;
		bool bSavedInTests = false;
	};

	FChoiceState& ChoiceState()
	{
		static FChoiceState S;
		return S;
	}
}

TConstArrayView<ELayout> Layouts()
{
	static const ELayout All[] = {ELayout::S1920x1080, ELayout::S2560x1440, ELayout::S3440x1440, ELayout::S3840x2160};
	return All;
}

FIntPoint ScreenOf(ELayout Layout)
{
	return InfoOf(Layout).Screen;
}

FString NameOf(ELayout Layout)
{
	const FIntPoint S = ScreenOf(Layout);
	return FString::Printf(TEXT("%dx%d"), S.X, S.Y);
}

bool FromName(const FString& Name, ELayout& Out)
{
	for (const ELayout L : Layouts())
	{
		if (Name.TrimStartAndEnd() == NameOf(L))
		{
			Out = L;
			return true;
		}
	}
	return false;
}

ELayout ForScreen(FIntPoint Screen)
{
	for (const ELayout L : Layouts())
	{
		if (ScreenOf(L) == Screen)
		{
			return L;
		}
	}
	if (Screen.Y > 0 && double(Screen.X) / double(Screen.Y) >= 2.1)
	{
		return ELayout::S3440x1440;
	}
	return Screen.Y <= 1200 ? ELayout::S1920x1080 : Screen.Y <= 1600 ? ELayout::S2560x1440 : ELayout::S3840x2160;
}

int32 InterfaceScaleOf(ELayout Layout)
{
	return InfoOf(Layout).InterfaceScale;
}

double CompassRingCssOf(ELayout Layout)
{
	return InfoOf(Layout).CompassRingCss;
}

int32 ChatFontSizeOf(ELayout Layout)
{
	return InfoOf(Layout).ChatFontSize;
}

TConstArrayView<FEntry> Entries(ELayout Layout)
{
	static const TArray<FEntry> Lists[] = {Make1920x1080(), Make2560x1440(), Make3440x1440(), Make3840x2160()};
	return Lists[FMath::Clamp(int32(Layout), 0, int32(UE_ARRAY_COUNT(Lists)) - 1)];
}

TConstArrayView<FEntry> Entries()
{
	return Entries(Current());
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

TOptional<ELayout> Saved()
{
	FChoiceState& S = ChoiceState();
	if (!S.bRead)
	{
		S.bRead = true;
		S.Saved.Reset();
		FString Name;
		ELayout L;
		if (GConfig && GConfig->GetString(SettingsSection, LayoutKey, Name, GGameUserSettingsIni) && FromName(Name, L))
		{
			S.Saved = L;
		}
	}
	return S.Saved;
}

ELayout Current()
{
	const FChoiceState& S = ChoiceState();
	if (S.TestLayout.IsSet())
	{
		return S.TestLayout.GetValue();
	}
	if (GIsAutomationTesting && !S.bSavedInTests)
	{
		return ELayout::S3440x1440;
	}
	const TOptional<ELayout> Chosen = Saved();
	return Chosen.IsSet() ? Chosen.GetValue() : ELayout::S3440x1440;
}

int32 InterfaceScale()
{
	return InterfaceScaleOf(Current());
}

double CompassRingCss()
{
	return CompassRingCssOf(Current());
}

int32 ChatFontSize()
{
	return ChatFontSizeOf(Current());
}

namespace
{
	// The client's chat font options (ACERuntimeOptions, [ACE.Presentation]); their own defaults (Palatino, Small) stay as they are.
	const TCHAR* const ChatFontFaceKey = TEXT("ChatFontFace");
	const TCHAR* const ChatFontSizeKey = TEXT("ChatFontSize");

	/** The option's value saved in the settings file, if any. */
	TOptional<int32> SavedOption(const TCHAR* Key)
	{
		float V = 0.f;
		if (GConfig && GConfig->GetFloat(TEXT("ACE.Presentation"), Key, V, GGameUserSettingsIni) && FMath::IsFinite(V))
		{
			return FMath::RoundToInt(V);
		}
		return TOptional<int32>();
	}

	void SetChatFont(bool bFace, bool bSize, const TCHAR* Why)
	{
		if (bFace)
		{
			ACERuntimeOptions::Set(ChatFontFaceKey, float(ChatFontFace));
		}
		if (bSize)
		{
			ACERuntimeOptions::Set(ChatFontSizeKey, float(ChatFontSize()));
		}
		if ((bFace || bSize) && GConfig)
		{
			GConfig->Flush(false, GGameUserSettingsIni);
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: chat font of the default layout %s:%s%s (%s)"), *NameOf(Current()), bFace ? TEXT(" Arial") : TEXT(""),
				bSize ? *FString::Printf(TEXT(" size %d"), ChatFontSize()) : TEXT(""), Why);
		}
	}
}

void GiveChatFont(TOptional<ELayout> Before)
{
	if (!IsEnabled() || !GConfig)
	{
		return;
	}
	const TOptional<int32> Face = SavedOption(ChatFontFaceKey);
	const TOptional<int32> Size = SavedOption(ChatFontSizeKey);
	const bool bOtherLayout = Before.IsSet() && Before.GetValue() != Current();
	SetChatFont(!Face.IsSet(), !Size.IsSet() || (bOtherLayout && Size.GetValue() == ChatFontSizeOf(Before.GetValue())),
		bOtherLayout ? TEXT("the layout chosen again") : TEXT("nothing saved"));
}

void ChatFontDefaults()
{
	if (IsEnabled())
	{
		const TOptional<int32> Face = SavedOption(ChatFontFaceKey);
		const TOptional<int32> Size = SavedOption(ChatFontSizeKey);
		SetChatFont(!Face.IsSet() || Face.GetValue() != ChatFontFace, !Size.IsSet() || Size.GetValue() != ChatFontSize(), TEXT("Chat Defaults"));
	}
}

bool IsChosen()
{
	return Saved().IsSet();
}

void Choose(FIntPoint Screen, const TCHAR* Why)
{
	const ELayout L = ForScreen(Screen);
	const TOptional<ELayout> Before = Saved();
	FChoiceState& S = ChoiceState();
	S.Saved = L;
	S.bRead = true;
	if (GConfig)
	{
		GConfig->SetString(SettingsSection, LayoutKey, *NameOf(L), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: default layout %s (%s, screen %dx%d)"), *NameOf(L), Why, Screen.X, Screen.Y);
	// Its chat font where the profile has none of its own.
	GiveChatFont(Before);
	// The open windows take the layout's defaults; what is saved for them stays.
	if (!GIsAutomationTesting && (!Before.IsSet() || Before.GetValue() != L))
	{
		PersonalUIWindows::Desk().ApplyDefaultsAgain();
		PersonalUIWindows::Repaint();
	}
}

void ChooseAtFirstStart(FIntPoint Screen)
{
	if (!IsEnabled() || IsChosen() || Screen.X <= 0 || Screen.Y <= 0)
	{
		return;
	}
	Choose(Screen, TEXT("first start"));
}

void ChooseAgain(const TCHAR* Why)
{
	if (!IsEnabled())
	{
		return;
	}
	const FIntPoint Screen = PersonalUIWindows::Desk().GetScreen();
	if (Screen.X > 0 && Screen.Y > 0)
	{
		Choose(Screen, Why);
	}
}

void SetLayoutForTests(TOptional<ELayout> Layout)
{
	ChoiceState().TestLayout = Layout;
}

void ForgetSavedForTests(bool bUseSaved)
{
	ChoiceState().bRead = false;
	ChoiceState().Saved.Reset();
	ChoiceState().bSavedInTests = bUseSaved;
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
	Spec.DefaultRoomLeft.Reset();
	Spec.DefaultRoomRight.Reset();
	Spec.bDefaultShrinkToRoom = false;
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
		TEXT("New interface, the default layout: every open window's place and size in the log, with the screen, the Interface Scale step and the default layout."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			const FPersonalUIDesk& D = PersonalUIWindows::Desk();
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: windows on a %dx%d screen at %d%% (default layout %s%s):"), D.GetScreen().X, D.GetScreen().Y, D.GetStep(),
				*NameOf(Current()), IsChosen() ? TEXT("") : TEXT(", none chosen yet"));
			for (const FString& Id : D.Order())
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s%s"), *PersonalUIWindows::Describe(Id), D.FindSaved(Id) ? TEXT(", saved") : TEXT(""));
			}
		}));
}
}
