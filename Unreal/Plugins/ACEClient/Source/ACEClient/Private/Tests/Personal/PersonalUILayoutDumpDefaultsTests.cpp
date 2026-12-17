#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * Layout dump: gvbz's four default layouts, each on its own screen at its own Interface Scale: the options the layout sets, and every window it
 * places (its rectangle in screen pixels, whether it shows from the start, pinned, its own scale, and how it is anchored: the screen edge or the
 * centre line and the distance, or the window it is snapped to). Written as defaults/default_<width>x<height>.json under the dump's folder.
 */
namespace PersonalUILayoutDumpDefaults
{
	using FEntry = PersonalUIDefaultLayout::FEntry;
	using ELayout = PersonalUIDefaultLayout::ELayout;

	/** The window's page name in the standards, by its id in the layout (empty: not known). */
	FString PageOf(const FString& Id)
	{
		static const TMap<FString, FString> Pages = {
			{TEXT("HudVitals"), TEXT("vitals")}, {TEXT("HudStatus"), TEXT("status_bar")}, {TEXT("ShortcutBars"), TEXT("shortcut_menu")},
			{TEXT("AuxiliaryBar"), TEXT("auxiliary_menu")}, {TEXT("HudCombat"), TEXT("combat_bar")}, {TEXT("HudJump"), TEXT("jump_meter")},
			{TEXT("HudEffects"), TEXT("effects")}, {TEXT("HudCompass"), TEXT("compass")}, {TEXT("Chat"), TEXT("chat")},
			{TEXT("Chat1"), TEXT("chat_window_1")}, {TEXT("Chat2"), TEXT("chat_window_2")}, {TEXT("Chat3"), TEXT("chat_window_3")}, {TEXT("Chat4"), TEXT("chat_window_4")},
			{TEXT("PluginBar"), TEXT("plugin_bar")}, {TEXT("FindTargetWindow"), TEXT("find_target")}, {TEXT("PackWindow_"), TEXT("main_pack_window")},
			{TEXT("Menu1"), TEXT("main_menu_window_1")}, {TEXT("Menu2"), TEXT("main_menu_window_2")}, {TEXT("Menu3"), TEXT("main_menu_window_3")},
			{TEXT("Menu4"), TEXT("main_menu_window_4")}, {TEXT("Menu5"), TEXT("main_menu_window_5")}, {TEXT("AutopackWindow"), TEXT("autopack")},
			{TEXT("GlobalInventoryWindow"), TEXT("global_inventory")}, {TEXT("MacroWindow"), TEXT("macro_window")}, {TEXT("Examine"), TEXT("examine")},
			{TEXT("Loot"), TEXT("loot")}, {TEXT("Vendor"), TEXT("vendor")}, {TEXT("Wiki"), TEXT("wiki")},
		};
		const FString* Found = Pages.Find(Id);
		return Found ? *Found : FString();
	}

	/** Shown from the start: the standing pieces and the four chat windows (the others when the player opens them). */
	bool IsShown(const FString& Id)
	{
		static const TCHAR* Ids[] = {TEXT("HudVitals"), TEXT("HudStatus"), TEXT("ShortcutBars"), TEXT("AuxiliaryBar"), TEXT("HudCombat"),
			TEXT("HudJump"), TEXT("HudCompass"), TEXT("Chat"), TEXT("PluginBar"), TEXT("PackWindow_"), TEXT("Chat1"), TEXT("Chat2"), TEXT("Chat3"), TEXT("Chat4")};
		for (const TCHAR* S : Ids)
		{
			if (Id == S)
			{
				return true;
			}
		}
		return false;
	}

	/** A window of the layout's size, as the default layout tests open it. */
	FPersonalUIWindowSpec SpecOf(const FEntry& E)
	{
		FPersonalUIWindowSpec Spec;
		const FString Id(E.Id);
		Spec.Id = Id.EndsWith(TEXT("_")) ? Id + TEXT("50001F98") : Id;
		Spec.bOwnLook = true;
		Spec.bPin = true;
		Spec.bSnaps = true;
		Spec.Resize = EPersonalUIResize::All;
		const FVector2D Inside = E.InsideCss.X > 0.0 ? E.InsideCss : E.SizeCss;
		const float Frame = float(E.SizeCss.X - Inside.X) / 2.f;
		Spec.FramePxAt = [Frame](int32 Step) { return PersonalUISizes::CssPx(Frame, Step); };
		if (E.SizeCss.Y - Inside.Y > E.SizeCss.X - Inside.X + 1.0)
		{
			Spec.Title = TEXT("Title");
		}
		Spec.DefaultInsideCss = Inside;
		Spec.MinInsideCss = FVector2D(1.0, 1.0);
		return Spec;
	}

	const TCHAR* EdgeName(double Anchor, bool bAcross)
	{
		return Anchor <= 0.0 ? (bAcross ? TEXT("left") : TEXT("top")) : Anchor >= 1.0 ? (bAcross ? TEXT("right") : TEXT("bottom")) : TEXT("center");
	}

	const TCHAR* AttachName(EPersonalUIAttach A, bool bAcross)
	{
		switch (A)
		{
		case EPersonalUIAttach::Before: return bAcross ? TEXT("left of") : TEXT("above");
		case EPersonalUIAttach::After: return bAcross ? TEXT("right of") : TEXT("below");
		case EPersonalUIAttach::AlignStart: return bAcross ? TEXT("left edges lined up") : TEXT("top edges lined up");
		case EPersonalUIAttach::AlignEnd: return bAcross ? TEXT("right edges lined up") : TEXT("bottom edges lined up");
		default: return TEXT("none");
		}
	}

	FString Num(double V)
	{
		const double R = FMath::RoundToDouble(V * 100.0) / 100.0;
		return FMath::IsNearlyEqual(R, FMath::RoundToDouble(R)) ? FString::Printf(TEXT("%d"), int32(FMath::RoundToDouble(R))) : FString::SanitizeFloat(R);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpDefaultsTest, "PersonalDump.UILayouts.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpDefaultsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDumpDefaults;
	PersonalUILayoutDump::FFixture Fixture(TEXT("Defaults"));
	static const TCHAR* SizeNames[] = {TEXT("Tiny"), TEXT("Small"), TEXT("Medium"), TEXT("Large"), TEXT("Extra Large")};
	for (const ELayout Layout : PersonalUIDefaultLayout::Layouts())
	{
		PersonalUIDefaultLayout::SetLayoutForTests(Layout);
		ON_SCOPE_EXIT { PersonalUIDefaultLayout::SetLayoutForTests(TOptional<ELayout>()); };
		const FIntPoint Screen = PersonalUIDefaultLayout::ScreenOf(Layout);
		const int32 Step = PersonalUIDefaultLayout::InterfaceScaleOf(Layout);
		FPersonalUIDesk D;
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		const TConstArrayView<FEntry> Entries = PersonalUIDefaultLayout::Entries(Layout);
		for (const FEntry& E : Entries)
		{
			D.Open(SpecOf(E));
		}
		int32 MenuScale = 0;
		for (const FEntry& E : Entries)
		{
			if (FString(E.Id) == TEXT("ShortcutBars"))
			{
				MenuScale = E.Scale;
			}
		}
		const int32 SizeIndex = FMath::Clamp(PersonalUIDefaultLayout::ChatFontSizeOf(Layout), 0, 4);
		FString Json = TEXT("{\n");
		Json += FString::Printf(TEXT("  \"layout\": \"%s\",\n  \"screen\": [%d, %d],\n"), *PersonalUIDefaultLayout::NameOf(Layout), Screen.X, Screen.Y);
		Json += TEXT("  \"options\": {\n");
		Json += FString::Printf(TEXT("    \"Interface Scale\": %d,\n"), Step);
		Json += FString::Printf(TEXT("    \"Shortcut Menu Scale\": %d,\n"), MenuScale);
		Json += FString::Printf(TEXT("    \"Shortcut Menu Rows\": %d,\n"), PersonalUIShortcutBars::Rows());
		Json += FString::Printf(TEXT("    \"Shortcut Menu Opacity\": %d,\n"), PersonalUIShortcutBars::Opacity());
		Json += FString::Printf(TEXT("    \"Main Window Opacity\": %d,\n"), PersonalUIInterfaceLook::DefaultOpacity(PersonalUIInterfaceLook::EOpacity::MainWindow));
		Json += FString::Printf(TEXT("    \"Pack Window Opacity\": %d,\n"), PersonalUIInterfaceLook::DefaultOpacity(PersonalUIInterfaceLook::EOpacity::PackWindow));
		Json += TEXT("    \"Chat Font\": \"Arial\",\n");
		Json += FString::Printf(TEXT("    \"Chat Font Size\": \"%s\",\n"), SizeNames[SizeIndex]);
		Json += FString::Printf(TEXT("    \"Compass Size\": %s\n"), *Num(PersonalUIDefaultLayout::CompassRingCssOf(Layout)));
		Json += TEXT("  },\n  \"windows\": [\n");
		TArray<FString> Lines;
		for (const FEntry& E : Entries)
		{
			const FString Id = E.Id;
			const FString Spec = Id.EndsWith(TEXT("_")) ? Id + TEXT("50001F98") : Id;
			const FString Page = PageOf(Id);
			if (Page.IsEmpty())
			{
				AddError(FString::Printf(TEXT("%s: no page for %s"), *PersonalUIDefaultLayout::NameOf(Layout), *Id));
				continue;
			}
			const FIntRect R = D.Rect(Spec);
			const FPersonalUIWindowSaved* S = D.FindState(Spec);
			FString Line = FString::Printf(TEXT("    {\"window\": \"%s\", \"rect\": [%d, %d, %d, %d], \"shown\": %s, \"pinned\": %s"), *Page, R.Min.X, R.Min.Y, R.Width(), R.Height(),
				IsShown(Id) ? TEXT("true") : TEXT("false"), D.IsPinned(Spec) ? TEXT("true") : TEXT("false"));
			if (E.Scale > 0)
			{
				Line += FString::Printf(TEXT(", \"own_scale\": %d"), E.Scale);
			}
			Line += FString::Printf(TEXT(", \"anchor\": {\"across\": \"%s\", \"down\": \"%s\", \"offset\": [%s, %s]}"), EdgeName(E.Anchor.X, true), EdgeName(E.Anchor.Y, false),
				*Num(E.OffsetCss.X), *Num(E.OffsetCss.Y));
			TArray<FString> Snaps;
			for (int32 A = 0; A < 2; ++A)
			{
				const EPersonalUIAttach How = S ? S->Attach[A] : E.Attach[A];
				const FString To = S ? S->AttachTo[A] : FString(E.AttachTo[A] ? E.AttachTo[A] : TEXT(""));
				if (How != EPersonalUIAttach::None && !To.IsEmpty())
				{
					const FString ToPage = PageOf(To.StartsWith(TEXT("PackWindow_")) ? FString(TEXT("PackWindow_")) : To);
					Snaps.Add(FString::Printf(TEXT("{\"axis\": \"%s\", \"to\": \"%s\", \"how\": \"%s\"}"), A == 0 ? TEXT("across") : TEXT("down"), *ToPage, AttachName(How, A == 0)));
				}
			}
			if (Snaps.Num())
			{
				Line += TEXT(", \"snapped\": [") + FString::Join(Snaps, TEXT(", ")) + TEXT("]");
			}
			if (E.bBetween)
			{
				Line += TEXT(", \"between\": true");
			}
			if (E.bShrink)
			{
				Line += TEXT(", \"shrink\": true");
			}
			Lines.Add(Line + TEXT("}"));
		}
		Json += FString::Join(Lines, TEXT(",\n")) + TEXT("\n  ],\n");
		// The target window: not one of the desk's windows; its own place rule.
		const FIntPoint Bar(PersonalUISizes::CssPx(354.f, Step), PersonalUISizes::CssPx(73.f, Step));
		const FIntPoint BarAt = PersonalUIDefaultLayout::TargetBarAt(Screen, Bar, Step);
		Json += FString::Printf(TEXT("  \"target_window\": {\"rect\": [%d, %d, %d, %d], \"shown\": true, \"anchor\": {\"across\": \"right\", \"down\": \"bottom\", \"offset\": [%s, %s]}}\n"),
			BarAt.X, BarAt.Y, Bar.X, Bar.Y, *Num(PersonalUIDefaultLayout::TargetBarRightCss), *Num(PersonalUIDefaultLayout::TargetBarBottomCss));
		Json += TEXT("}\n");
		const FString Path = PersonalUILayoutDump::OutDir() / TEXT("defaults") / FString::Printf(TEXT("default_%dx%d.json"), Screen.X, Screen.Y);
		FFileHelper::SaveStringToFile(Json, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		AddInfo(FString::Printf(TEXT("%s: %d windows written"), *PersonalUIDefaultLayout::NameOf(Layout), Lines.Num()));
	}
	PersonalUIScale::SetTestStep(0);
	return true;
}
#endif
