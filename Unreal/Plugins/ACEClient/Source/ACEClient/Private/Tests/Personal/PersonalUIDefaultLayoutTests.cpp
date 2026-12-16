#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIChatFilters.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUITerrainOverlay.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Tests/Personal/PersonalUITestSteps.h"

// The default layout (gvbz, 2026-12-16): his keys, places and options are the defaults.
namespace PersonalUIDefaultLayoutTests
{
#include "Tests/Personal/PersonalUIDefaultKeys.inl"

	using FKeySet = PersonalNewInterfaceKeys::FKeySet;
	using FEntry = PersonalUIDefaultLayout::FEntry;

	bool ParseSlotText(const FString& Text, FKeySet::FSlot& Slot)
	{
		TArray<FString> F;
		Text.ParseIntoArray(F, TEXT("|"), false);
		if (F.Num() != 5 && F.Num() != 6)
		{
			return false;
		}
		Slot.Chord = FInputChord(FKey(*F[0]), F[1] == TEXT("1"), F[2] == TEXT("1"), F[3] == TEXT("1"), F[4] == TEXT("1"));
		Slot.ControllerModifiers.Reset();
		if (F.Num() == 6)
		{
			TArray<FString> Names;
			F[5].ParseIntoArray(Names, TEXT(","), true);
			for (const FString& N : Names)
			{
				Slot.ControllerModifiers.Add(FKey(*N));
			}
		}
		return true;
	}

	FString SlotText(const FKeySet::FSlot& S)
	{
		FString T = S.Chord.Key.IsValid() ? FString::Printf(TEXT("%s|%d|%d|%d|%d"), *S.Chord.Key.ToString(), S.Chord.bShift, S.Chord.bCtrl, S.Chord.bAlt, S.Chord.bCmd) : FString(TEXT("None"));
		for (const FKey& K : S.ControllerModifiers)
		{
			T += TEXT("|") + K.ToString();
		}
		return T;
	}

	/** His set as his file has it: every command of the client, four slots each, with his keys. */
	TMap<FString, FString> HisSet()
	{
		TMap<FString, FString> Out;
		for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
		{
			for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
			{
				Out.Add(FString::Printf(TEXT("%s.%d"), *A.Key.ToString(), S), TEXT("None"));
			}
		}
		for (const TCHAR* Line : GvbzKeyLines)
		{
			FString Name, Value;
			FString(Line).Split(TEXT("="), &Name, &Value);
			if (Name == TEXT("Blocked"))
			{
				continue;
			}
			FKeySet::FSlot Slot;
			ParseSlotText(Value, Slot);
			Out.Add(Name, SlotText(Slot));
		}
		return Out;
	}

	TMap<FString, FString> SetText(const FKeySet& Set)
	{
		TMap<FString, FString> Out;
		for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
		{
			const TArray<FKeySet::FSlot>* Slots = Set.Bindings.Find(A.Key);
			for (int32 S = 0; S < ACEInputBindings::BindingSlots; ++S)
			{
				Out.Add(FString::Printf(TEXT("%s.%d"), *A.Key.ToString(), S), Slots && Slots->IsValidIndex(S) ? SlotText((*Slots)[S]) : FString(TEXT("None")));
			}
		}
		return Out;
	}

	FKeySet RetailDefaults()
	{
		FKeySet Set;
		for (const ACEInputBindings::FAction& A : ACEInputBindings::Actions())
		{
			TArray<FKeySet::FSlot>& Slots = Set.Bindings.Add(A.Key);
			Slots.SetNum(ACEInputBindings::BindingSlots);
			for (int32 S = 0; S < ACEInputBindings::BindingSlots && S < A.DefaultBindings.Num(); ++S)
			{
				Slots[S].Chord = A.DefaultBindings[S];
			}
		}
		return Set;
	}

	/** His saved places (shares of the room left) on the 3440 by 1440 screen at 100%, per axis; a negative share: snapped on that axis. */
	struct FHis
	{
		const TCHAR* Id;
		double X;
		double Y;
	};
	const FHis HisPlaces[] = {
		{TEXT("HudVitals"), 0.5058139534883721, 1.0}, {TEXT("HudStatus"), 0.50406504065040647, -1.0},
		{TEXT("ShortcutBars"), 0.49813153961136025, 0.92672772689425476}, {TEXT("AuxiliaryBar"), 1.0, 1.0},
		{TEXT("HudCombat"), -1.0, -1.0}, {TEXT("HudJump"), 0.50381944444444449, 0.70525568181818177},
		{TEXT("HudEffects"), 0.62095730918499348, 0.15021459227467812}, {TEXT("HudCompass"), 0.002980132450331126, 0.0075107296137339056},
		{TEXT("Chat"), 0.0, 1.0}, {TEXT("PluginBar"), -1.0, 1.0}, {TEXT("Chat1"), -1.0, -1.0}, {TEXT("Chat2"), -1.0, -1.0},
		{TEXT("Chat4"), 0.87009174311926607, 1.0}, {TEXT("Chat3"), -1.0, -1.0}, {TEXT("FindTargetWindow"), -1.0, -1.0},
		{TEXT("PackWindow_50001F98"), 1.0, 0.77987421383647804}, {TEXT("Menu1"), 0.49960937500000002, 0.3418918918918919},
		{TEXT("Menu2"), 0.51875, 0.20675675675675675}, {TEXT("Menu3"), 0.619140625, 0.31621621621621621},
		{TEXT("Menu4"), 0.093540268456375836, 0.16166666666666665}, {TEXT("Menu5"), 0.70050335570469802, 0.29833333333333334},
		{TEXT("AutopackWindow"), 0.84401876465989056, 0.3418918918918919}, {TEXT("GlobalInventoryWindow"), 0.52037037037037037, 0.35267857142857145},
		{TEXT("MacroWindow"), 0.21746817538896746, 0.35056746532156369}, {TEXT("Examine"), 0.79720052083333337, 0.0},
		{TEXT("Loot"), 0.51303317535545023, 0.72256568778979913}, {TEXT("Vendor"), 0.49324324324324326, -1.0},
		{TEXT("Wiki"), 0.51109215017064846, -1.0},
	};

	/** The standing layout: shown from the start; its places must be whole on every screen without being moved there. */
	bool IsStanding(const FString& Id)
	{
		static const TCHAR* Ids[] = {TEXT("HudVitals"), TEXT("HudStatus"), TEXT("ShortcutBars"), TEXT("AuxiliaryBar"), TEXT("HudCombat"),
			TEXT("HudJump"), TEXT("HudCompass"), TEXT("Chat"), TEXT("PluginBar"), TEXT("PackWindow_50001F98")};
		for (const TCHAR* S : Ids)
		{
			if (Id == S)
			{
				return true;
			}
		}
		return false;
	}

	FString IdOf(const FEntry& E)
	{
		const FString Id(E.Id);
		return Id.EndsWith(TEXT("_")) ? Id + TEXT("50001F98") : Id;
	}

	/** A window of the layout's size (css px: its whole size at 100%, frame included). */
	FPersonalUIWindowSpec SpecOf(const FEntry& E)
	{
		FPersonalUIWindowSpec Spec;
		Spec.Id = IdOf(E);
		Spec.bOwnLook = true;
		Spec.bPin = true;
		Spec.bSnaps = true;
		Spec.Resize = EPersonalUIResize::All;
		const FVector2D Inside = E.InsideCss.X > 0.0 ? E.InsideCss : E.SizeCss;
		const float Frame = float(E.SizeCss.X - Inside.X) / 2.f;
		Spec.FramePxAt = [Frame](int32 Step) { return PersonalUISizes::CssPx(Frame, Step); };
		// A window with a title bar: more around it down than across.
		if (E.SizeCss.Y - Inside.Y > E.SizeCss.X - Inside.X + 1.0)
		{
			Spec.Title = TEXT("Title");
		}
		Spec.DefaultInsideCss = Inside;
		Spec.MinInsideCss = FVector2D(1.0, 1.0);
		return Spec;
	}

	/** Where the window is without being kept on screen: its default place, or its snapped place from the window it follows. */
	FIntRect Unclamped(const FPersonalUIDesk& D, const FString& Id)
	{
		const FPersonalUIWindowSpec* Spec = D.FindSpec(Id);
		const FIntPoint Size = D.Rect(Id).Size();
		FIntPoint At = D.DefaultAt(*Spec, Size);
		const FPersonalUIWindowSaved* S = D.FindState(Id);
		for (int32 A = 0; S && A < 2; ++A)
		{
			if (S->Attach[A] == EPersonalUIAttach::None || !D.IsOpen(S->AttachTo[A]))
			{
				continue;
			}
			const FIntRect T = Unclamped(D, S->AttachTo[A]);
			int32& V = A == 0 ? At.X : At.Y;
			const int32 TMin = A == 0 ? T.Min.X : T.Min.Y, TMax = A == 0 ? T.Max.X : T.Max.Y, L = A == 0 ? Size.X : Size.Y;
			V = S->Attach[A] == EPersonalUIAttach::Before ? TMin - L : S->Attach[A] == EPersonalUIAttach::After ? TMax
				: S->Attach[A] == EPersonalUIAttach::AlignStart ? TMin : TMax - L;
		}
		return FIntRect(At, At + Size);
	}

	void OpenAll(FPersonalUIDesk& D, FIntPoint Screen, int32 Step)
	{
		PersonalUIDefaultLayout::SetEnabledForTests(true);
		ON_SCOPE_EXIT { PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>()); };
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		for (const FEntry& E : PersonalUIDefaultLayout::Entries())
		{
			D.Open(SpecOf(E));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDefaultKeysTest, "ACE.Personal.DefaultLayout.Keys",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDefaultKeysTest::RunTest(const FString& Parameters)
{
	PersonalUIDefaultLayout::SetEnabledForTests(true);
	ON_SCOPE_EXIT { PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>()); };
	using namespace PersonalUIDefaultLayoutTests;
	const FKeySet Defaults = PersonalUIKeybinds::DefaultSet();
	const TMap<FString, FString> His = HisSet();
	const TMap<FString, FString> Mine = SetText(Defaults);
	int32 Same = 0;
	for (const TPair<FString, FString>& P : His)
	{
		const FString* M = Mine.Find(P.Key);
		if (TestTrue(FString::Printf(TEXT("%s: %s"), *P.Key, *P.Value), M && *M == P.Value))
		{
			++Same;
		}
	}
	AddInfo(FString::Printf(TEXT("%d of %d command slots equal his file"), Same, His.Num()));
	// His key file's lines that name a command are all commands of the client.
	for (const TCHAR* Line : GvbzKeyLines)
	{
		FString Name, Value;
		FString(Line).Split(TEXT("="), &Name, &Value);
		if (Name != TEXT("Blocked"))
		{
			TestTrue(FString::Printf(TEXT("%s is a command"), *Name), Mine.Contains(Name));
		}
	}
	// The slot keys with a held letter: Row 2 C+1 to C+=, Row 3 V+1 to V+=.
	const TArray<FKeySet::FSlot>* Slot13 = Defaults.Bindings.Find(FKey(TEXT("ACE.personal.ShortcutBars.Slot13")));
	TestTrue(TEXT("Slot 13: 1 with C held"), Slot13 && (*Slot13)[0].Chord.Key == EKeys::One && (*Slot13)[0].ControllerModifiers == TArray<FKey>{EKeys::C});
	const TArray<FKeySet::FSlot>* Slot36 = Defaults.Bindings.Find(FKey(TEXT("ACE.personal.ShortcutBars.Slot36")));
	TestTrue(TEXT("Slot 36: = with V held"), Slot36 && (*Slot36)[0].Chord.Key == EKeys::Equals && (*Slot36)[0].ControllerModifiers == TArray<FKey>{EKeys::V});
	// His blocked line: Alt+Z, Movement commands.
	bool bBlocked = false;
	for (const ACEInputBindings::FBlockedBinding& B : Defaults.Blocked)
	{
		bBlocked |= B.Group == TEXT("MovementCommands") && B.Chord == FInputChord(EKeys::Z, false, false, true, false) && B.Context == 0;
	}
	TestTrue(TEXT("Alt+Z blocked, as in his file"), bBlocked);
	TestEqual(TEXT("one blocked key, as in his file"), Defaults.Blocked.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDefaultProfilesTest, "ACE.Personal.DefaultLayout.Profiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDefaultProfilesTest::RunTest(const FString& Parameters)
{
	PersonalUIDefaultLayout::SetEnabledForTests(true);
	ON_SCOPE_EXIT { PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>()); };
	using namespace PersonalUIDefaultLayoutTests;
	// Keys: a player with retail's keys (nothing of their own) starts with his set; a player with a key of their own keeps it.
	const TMap<FString, FString> His = SetText(PersonalUIKeybinds::DefaultSet());
	TestTrue(TEXT("nothing saved: the first new set is his"), SetText(PersonalNewInterfaceKeys::MakeFirstNewSet(RetailDefaults())).OrderIndependentCompareEqual(His));
	FKeySet Own = RetailDefaults();
	Own.Bindings.FindOrAdd(FKey(TEXT("ACE.Laugh"))).SetNum(ACEInputBindings::BindingSlots);
	Own.Bindings[FKey(TEXT("ACE.Laugh"))][1].Chord = FInputChord(EKeys::F9);
	const FKeySet First = PersonalNewInterfaceKeys::MakeFirstNewSet(Own);
	TestFalse(TEXT("keys of their own: not replaced by his set"), SetText(First).OrderIndependentCompareEqual(His));
	TestTrue(TEXT("keys of their own: kept"), First.Bindings[FKey(TEXT("ACE.Laugh"))][1].Chord == FInputChord(EKeys::F9));

	// Places: nothing saved, his place and states; a saved place and state win.
	FPersonalUIDesk D;
	OpenAll(D, FIntPoint(3440, 1440), 100);
	TestTrue(TEXT("nothing saved: the Shortcut Menu pinned"), D.IsPinned(TEXT("ShortcutBars")));
	TestEqual(TEXT("nothing saved: the Shortcut Menu at 140%"), D.FindState(TEXT("ShortcutBars"))->Scale, 140);
	TestNull(TEXT("nothing saved: nothing written"), D.FindSaved(TEXT("ShortcutBars")));
	FPersonalUIWindowSaved Mine;
	Mine.bHasPlace = true;
	Mine.Place = FVector2D(0.25, 0.5);
	Mine.Scale = 100;
	D.SetSaved(TEXT("ShortcutBars"), &Mine);
	const FIntPoint Size = D.Rect(TEXT("ShortcutBars")).Size();
	TestEqual(TEXT("saved: its own place"), D.Rect(TEXT("ShortcutBars")).Min, FIntPoint(FMath::RoundToInt(0.25 * (3440 - Size.X)), FMath::RoundToInt(0.5 * (1440 - Size.Y))));
	TestFalse(TEXT("saved: its own pin"), D.IsPinned(TEXT("ShortcutBars")));
	TestEqual(TEXT("saved: its own scale"), D.FindState(TEXT("ShortcutBars"))->Scale, 100);
	// A window snapped by default that is moved keeps the rest of its default state.
	D.SetSaved(TEXT("ShortcutBars"), nullptr);
	TestTrue(TEXT("forgotten: his place again"), D.IsPinned(TEXT("ShortcutBars")));
	D.Options.bUiLocked = false;
	D.MoveTo(TEXT("PluginBar"), FIntPoint(1000, 600));
	TestTrue(TEXT("moved: still pinned"), D.IsPinned(TEXT("PluginBar")));
	TestEqual(TEXT("moved: where it was put"), D.Rect(TEXT("PluginBar")).Min, FIntPoint(1000, 600));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDefaultPlacesTest, "ACE.Personal.DefaultLayout.Places",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDefaultPlacesTest::RunTest(const FString& Parameters)
{
	PersonalUIDefaultLayout::SetEnabledForTests(true);
	ON_SCOPE_EXIT { PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>()); };
	using namespace PersonalUIDefaultLayoutTests;
	// His screen at 100%: every default place is his saved place, to the pixel (a snapped axis: by the window it follows).
	{
		FPersonalUIDesk D;
		OpenAll(D, FIntPoint(3440, 1440), 100);
		for (const FHis& H : HisPlaces)
		{
			const FIntRect R = D.Rect(H.Id);
			for (int32 A = 0; A < 2; ++A)
			{
				const double Share = A == 0 ? H.X : H.Y;
				if (Share < 0.0)
				{
					continue;
				}
				const int32 Want = FMath::RoundToInt(Share * ((A == 0 ? 3440 : 1440) - (A == 0 ? R.Width() : R.Height())));
				const int32 Got = A == 0 ? R.Min.X : R.Min.Y;
				TestTrue(FString::Printf(TEXT("%s %s: %d, his %d"), H.Id, A == 0 ? TEXT("across") : TEXT("down"), Got, Want), FMath::Abs(Got - Want) <= 1);
			}
		}
		// The target window: his place (354 by 73 px; his share across 1, down 0.9253840526700805).
		const FIntPoint BarAt = PersonalUIDefaultLayout::TargetBarAt(FIntPoint(3440, 1440), FIntPoint(354, 73), 100);
		TestEqual(TEXT("the target window at the right edge, as his"), BarAt.X, 3440 - 354);
		TestTrue(TEXT("the target window down, as his"), FMath::Abs(BarAt.Y - FMath::RoundToInt(0.9253840526700805 * (1440 - 73))) <= 1);
		// The snapped ones: as he snapped them.
		const FIntRect Vitals = D.Rect(TEXT("HudVitals")), Status = D.Rect(TEXT("HudStatus")), Bars = D.Rect(TEXT("ShortcutBars")),
			Combat = D.Rect(TEXT("HudCombat")), Chat = D.Rect(TEXT("Chat")), Plugin = D.Rect(TEXT("PluginBar"));
		TestEqual(TEXT("the status bar on the vitals"), Status.Max.Y, Vitals.Min.Y);
		TestEqual(TEXT("the combat bar on the Shortcut Menu"), Combat.Max.Y, Bars.Min.Y);
		TestEqual(TEXT("the combat bar lined up with it"), Combat.Min.X, Bars.Min.X);
		TestEqual(TEXT("the plugin bar beside the chat"), Plugin.Min.X, Chat.Max.X);
	}
	// Every screen and step: the standing layout whole on the screen where it is placed; the others kept on it. Overlaps logged.
	const FIntPoint Screens[] = {FIntPoint(1920, 1080), FIntPoint(2560, 1440), FIntPoint(3440, 1440)};
	for (const FIntPoint& Screen : Screens)
	{
		for (const int32 Step : PersonalUITestSteps::Steps())
		{
			const FString At = FString::Printf(TEXT("%dx%d at %d%%"), Screen.X, Screen.Y, Step);
			FPersonalUIDesk D;
			OpenAll(D, Screen, Step);
			const FIntRect ScreenRect(FIntPoint::ZeroValue, Screen);
			TArray<FString> Standing;
			TArray<FString> Moved;
			for (const FEntry& E : PersonalUIDefaultLayout::Entries())
			{
				const FString Id = IdOf(E);
				const FIntRect R = Unclamped(D, Id);
				const bool bWhole = R.Min.X >= 0 && R.Min.Y >= 0 && R.Max.X <= Screen.X && R.Max.Y <= Screen.Y;
				const FIntRect Kept = D.Rect(Id);
				TestTrue(FString::Printf(TEXT("%s: %s kept on screen"), *At, *Id), Kept.Min.X >= 0 && Kept.Min.Y >= 0 && Kept.Max.X <= Screen.X && Kept.Max.Y <= Screen.Y);
				if (IsStanding(Id))
				{
					Standing.Add(Id);
					TestTrue(FString::Printf(TEXT("%s: %s whole at its default place"), *At, *Id), bWhole);
				}
				else if (!bWhole)
				{
					Moved.Add(Id);
				}
			}
			// The target window (not a desk window): 354 by 73 css px at 100%, from the right and bottom edges.
			const FIntPoint Bar(PersonalUISizes::CssPx(354.f, Step), PersonalUISizes::CssPx(73.f, Step));
			const FIntPoint BarAt = PersonalUIDefaultLayout::TargetBarAt(Screen, Bar, Step);
			TestTrue(FString::Printf(TEXT("%s: the target window whole at its default place"), *At), BarAt.X >= 0 && BarAt.Y >= 0 && BarAt.X + Bar.X <= Screen.X && BarAt.Y + Bar.Y <= Screen.Y);
			FString Overlaps;
			for (int32 I = 0; I < Standing.Num(); ++I)
			{
				for (int32 J = I + 1; J < Standing.Num(); ++J)
				{
					const FIntRect A = D.Rect(Standing[I]), B = D.Rect(Standing[J]);
					const int32 W = FMath::Min(A.Max.X, B.Max.X) - FMath::Max(A.Min.X, B.Min.X), H = FMath::Min(A.Max.Y, B.Max.Y) - FMath::Max(A.Min.Y, B.Min.Y);
					if (W > 0 && H > 0)
					{
						Overlaps += FString::Printf(TEXT(" %s/%s %dx%d;"), *Standing[I], *Standing[J], W, H);
					}
				}
			}
			AddInfo(FString::Printf(TEXT("%s: overlaps:%s kept on screen by moving:%s"), *At, Overlaps.IsEmpty() ? TEXT(" none") : *Overlaps,
				Moved.IsEmpty() ? TEXT(" none") : *(TEXT(" ") + FString::Join(Moved, TEXT(", ")))));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDefaultOptionsTest, "ACE.Personal.DefaultLayout.Options",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDefaultOptionsTest::RunTest(const FString& Parameters)
{
	PersonalUIDefaultLayout::SetEnabledForTests(true);
	ON_SCOPE_EXIT { PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>()); };
	// A settings file with nothing in it: every option at its default, his value.
	const FString Previous = GGameUserSettingsIni;
	FConfigFile File;
	File.NoSave = true;
	GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / TEXT("DefaultLayoutOptions.ini");
	GConfig->SetFile(GGameUserSettingsIni, &File);
	ON_SCOPE_EXIT
	{
		GConfig->Remove(GGameUserSettingsIni);
		GGameUserSettingsIni = Previous;
	};
	TestEqual(TEXT("Interface Scale 100 at the first start (his), also on a 1440 tall screen"), PersonalUIScale::DefaultStep(), 100);
	TestTrue(TEXT("Health Bars Above Mobs on"), PersonalHealthBars::IsOn());
	TestTrue(TEXT("Scrolling Combat Text on"), PersonalCombatText::IsOn());
	TestEqual(TEXT("Background Color Oxblood"), FString(PersonalUIInterfaceLook::BackgroundNames()[PersonalUIInterfaceLook::GetBackground()]), FString(TEXT("Oxblood")));
	TestEqual(TEXT("Main Window Opacity 100"), PersonalUIInterfaceLook::DefaultOpacity(PersonalUIInterfaceLook::EOpacity::MainWindow), 100);
	TestEqual(TEXT("Pack Window Opacity 75"), PersonalUIInterfaceLook::DefaultOpacity(PersonalUIInterfaceLook::EOpacity::PackWindow), 75);
	TestEqual(TEXT("Shortcut Menu Opacity 75"), PersonalUIShortcutBars::Opacity(), 75);
	TestEqual(TEXT("Shortcut Menu Rows 3"), PersonalUIShortcutBars::Rows(), 3);
	TestTrue(TEXT("Show Auxiliary Menu on"), PersonalUIShortcutBars::ShowAuxBar());
	TestTrue(TEXT("Show Target Effect Timers on"), PersonalUIShortcutBars::ShowTargetTimers());
	TestTrue(TEXT("Show Key Labels on"), PersonalUIShortcutBars::ShowKeyLabels());
	TestTrue(TEXT("Wiki Window on"), PersonalUIWiki::IsOn());
	TestTrue(TEXT("Map Contour Lines on"), PersonalUITerrain::DefaultOn(PersonalUITerrain::EOption::MapLines));
	TestFalse(TEXT("Map Impassable Terrain off"), PersonalUITerrain::DefaultOn(PersonalUITerrain::EOption::MapRed));
	TestTrue(TEXT("Map: Points of Interest on"), PersonalUIWorld::ShowDefault(PersonalUIWorld::EShow::PointsOfInterest));
	TestTrue(TEXT("Map: Fill Walkable Areas on"), PersonalUIWorld::ShowDefault(PersonalUIWorld::EShow::FillWalkableAreas));
	TestTrue(TEXT("Map zoom his 214.75 m"), FMath::IsNearlyEqual(PersonalUIWorld::GvbzZoomMeters, 214.74836479999979, 1e-6));
	TestTrue(TEXT("Map dungeon zoom his 192 m"), FMath::IsNearlyEqual(PersonalUIWorld::GvbzDungeonZoomMeters, 191.99999999999994, 1e-6));
	TestEqual(TEXT("Global Inventory sort: by character, A to Z"), FString(PersonalUIGlobalInventory::Sort()), FString(TEXT("c+")));
	TestEqual(TEXT("Compass size 396"), PersonalUICompass::GvbzRingCss, 396.0);
	TestEqual(TEXT("Compass zoom 195.3125 m"), PersonalUICompass::GvbzMeters, 195.3125);
	const PersonalUIFindTarget::FOptions Find;
	TestTrue(TEXT("Find Target: as his (watch, chat, range 240, volume 70, Relevance)"), Find.bWatch && !Find.bMarkWorld && Find.RangeMeters == 240 && Find.bChat
		&& Find.Chat == PersonalUIFindTarget::EChat::Main && !Find.bSound && Find.VolumePercent == 70 && Find.NearbySort == 3 && !Find.bNearbyExpand);
	TestTrue(TEXT("Find Target Nearby: players and monsters off, other on"), !Find.bNearbyPlayers && !Find.bNearbyMonsters && Find.bNearbyOther);
	PersonalUIBackpack::FOpenPacks Packs;
	// gvbz (2026-12-16): Auto Combine and Recharge Equipment stay off by default (left on by mistake in his settings).
	TestFalse(TEXT("Auto Combine off"), Packs.IsAuto(PersonalUIBackpack::EAuto::Combine));
	TestFalse(TEXT("Recharge Equipment off"), Packs.IsAuto(PersonalUIBackpack::EAuto::Recharge));
	TestFalse(TEXT("Buy Spell Components off"), Packs.IsAuto(PersonalUIBackpack::EAuto::BuyComponents));
	// The chat filter boxes: his, filter by filter (a filter's mask: the windows it is hidden in, main window 0).
	const FString His = TEXT("spell_dmg_you:15,melee_dmg_you:15,you_evaded:15,you_resist:15,fails_you:15,periodic_dmg:15,dmg_target:14,resisted:15,evaded_you:15,deaths:15,all_casts:15,spell_words:31,comps:15,aetheria:15,cloak:15,dirty:15,salvage:30,expired:15,you_cast:30,you_fail:30,fizzle:30,self_buffs:30,heal_self:30,you_dmg_spell:30,drain_you:15,regen:30,stam_regen:30,heal_kit:30,periodic_heal:30,consumable:30,npc_tells:29,vendor_tells:29");
	TArray<FString> Parts;
	His.ParseIntoArray(Parts, TEXT(","));
	for (const FString& Part : Parts)
	{
		FString Key, Mask;
		Part.Split(TEXT(":"), &Key, &Mask);
		const int32 Filter = PersonalUIChatFilters::FindFilter(Key);
		if (!TestTrue(FString::Printf(TEXT("chat filter %s known"), *Key), Filter != INDEX_NONE))
		{
			continue;
		}
		const int32 Bits = FCString::Atoi(*Mask);
		for (int32 W = 0; W < 5; ++W)
		{
			TestEqual(FString::Printf(TEXT("chat filter %s window %d"), *Key, W), PersonalUIChatFilters::IsShown(W, Filter), (Bits & (1 << W)) == 0);
		}
	}
	return true;
}
#endif
