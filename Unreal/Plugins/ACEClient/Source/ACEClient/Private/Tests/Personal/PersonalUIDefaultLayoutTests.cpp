#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalNewInterfacePlugin.h"
#include "ACERuntimeOptions.h"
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

	/**
	 * His saved places (shares of the room left) on the 3440 by 1440 screen at 100%, per axis; a negative share: snapped on that axis.
	 * The jump meter, the Compass and the status bar (free) from his 3440x1440 folder (Personal/Layouts/3440x1440, 2026-12-16 evening),
	 * the others from Conquest.
	 */
	struct FHis
	{
		const TCHAR* Id;
		double X;
		double Y;
	};
	const FHis HisPlaces[] = {
		{TEXT("HudVitals"), 0.5058139534883721, 1.0}, {TEXT("HudStatus"), 0.50406504065040647, 0.97717546362339514},
		{TEXT("ShortcutBars"), 0.49813153961136025, 0.92672772689425476}, {TEXT("AuxiliaryBar"), 1.0, 1.0},
		{TEXT("HudCombat"), -1.0, -1.0}, {TEXT("HudJump"), -1.0, -1.0},
		{TEXT("HudEffects"), 0.62095730918499348, 0.15021459227467812}, {TEXT("HudCompass"), 0.0029517874713020664, 0.0010405827263267431},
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
		const FIntRect Jump = D.Rect(TEXT("HudJump"));
		TestEqual(TEXT("the jump meter on the combat bar"), Jump.Max.Y, Combat.Min.Y);
		TestEqual(TEXT("the jump meter lined up with it, as wide"), FIntPoint(Jump.Min.X, Jump.Width()), FIntPoint(Combat.Min.X, Combat.Width()));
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
	{
		// The start sort: by character, A to Z, also after Reset; a sort the player chose is loaded as saved.
		const auto StartsByCharacter = []
		{
			bool bAscending = false;
			return PersonalUIGlobalInventoryRules::SortedColumn(PersonalUIGlobalInventory::Sort(), bAscending) == PersonalUIGlobalInventoryRules::EColumn::Character && bAscending;
		};
		TestEqual(TEXT("Global Inventory sort: by character, A to Z"), FString(PersonalUIGlobalInventory::Sort()), FString(TEXT("ch+")));
		TestTrue(TEXT("Global Inventory: the Character head is marked, going up"), StartsByCharacter());
		PersonalUIGlobalInventory::SetSort(TEXT("n-"), TEXT("test"));
		PersonalUIGlobalInventory::ResetForTests(false);
		TestEqual(TEXT("Global Inventory: a chosen sort stays as saved"), FString(PersonalUIGlobalInventory::Sort()), FString(TEXT("n-")));
		PersonalUIGlobalInventory::Reset(TEXT("test"));
		TestTrue(TEXT("Global Inventory: by character after Reset"), StartsByCharacter());
	}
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

// Layouts per screen size (gvbz, 2026-12-16): 1920x1080, 2560x1440, 3440x1440 and 3840x2160, each arranged by him on its screen.
namespace PersonalUIDefaultLayoutTests
{
	using ELayout = PersonalUIDefaultLayout::ELayout;

	/** Opens every window of a layout (its places and states), each of the size the entries of Sizes give it (unset: the layout's own). */
	void OpenLayout(FPersonalUIDesk& D, ELayout Layout, FIntPoint Screen, int32 Step, TOptional<ELayout> Sizes = TOptional<ELayout>())
	{
		PersonalUIDefaultLayout::SetEnabledForTests(true);
		PersonalUIDefaultLayout::SetLayoutForTests(Layout);
		ON_SCOPE_EXIT
		{
			PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>());
			PersonalUIDefaultLayout::SetLayoutForTests(TOptional<ELayout>());
		};
		D.SetScreen(Screen, Step);
		D.Options = FPersonalUIDeskOptions();
		for (const FEntry& E : PersonalUIDefaultLayout::Entries(Sizes.Get(Layout)))
		{
			D.Open(SpecOf(E));
		}
	}

	/** One window as his saved file has it (shares of the room left, inside in css px, pinned, own scale, snapped places). */
	struct FHisSaved
	{
		const TCHAR* Id;
		double X;
		double Y;
		double W = 0.0;
		double H = 0.0;
		bool bPinned = false;
		int32 Scale = 0;
		const TCHAR* AcrossTo = nullptr;
		EPersonalUIAttach Across = EPersonalUIAttach::None;
		const TCHAR* DownTo = nullptr;
		EPersonalUIAttach Down = EPersonalUIAttach::None;
	};

	FPersonalUIWindowSaved SavedOf(const FHisSaved& H)
	{
		FPersonalUIWindowSaved S;
		S.bHasPlace = true;
		S.Place = FVector2D(H.X, H.Y);
		S.bHasSize = H.W > 0.0;
		S.InsideCss = FVector2D(H.W, H.H);
		S.bPinned = H.bPinned;
		S.Scale = H.Scale;
		S.AttachTo[0] = H.AcrossTo ? H.AcrossTo : TEXT("");
		S.Attach[0] = H.AcrossTo ? H.Across : EPersonalUIAttach::None;
		S.AttachTo[1] = H.DownTo ? H.DownTo : TEXT("");
		S.Attach[1] = H.DownTo ? H.Down : EPersonalUIAttach::None;
		return S;
	}

	using A = EPersonalUIAttach;
	// His four folders (Personal/Layouts/<size>, 'local test/gvbz': UIHud.json, UIWindows.json; 2026-12-16), the windows he saved. The
	// combat bar and the jump meter as he saved them in the evening (17:48 to 17:55).
	const FHisSaved His1920[] = {
		{TEXT("HudCombat"), 0.49148778682457439, 0.76557863501483681, 701.25, 76.0, false, 0, TEXT("ShortcutBars"), A::AlignStart, TEXT("ShortcutBars"), A::Before},
		{TEXT("HudJump"), 0.49148778682457439, 0.70884871550903905, 701.25, 26.0, false, 0, TEXT("HudCombat"), A::AlignStart, TEXT("HudCombat"), A::Before},
		{TEXT("HudCompass"), 0.0054413542926239422, 0.0054200542005420054},
		{TEXT("ShortcutBars"), 0.49148778682457439, 0.93562708102108771, 0.0, 0.0, true, 130},
		{TEXT("HudVitals"), 0.50359138068635279, 1.0, 780.0, 28.235294117647058, false, 0, nullptr, A::None, TEXT("HudStatus"), A::After},
		{TEXT("HudStatus"), 0.49941656942823803, 0.97325692454632284},
		{TEXT("PluginBar"), 0.27670940170940173, 0.87755102040816324, 0.0, 0.0, true, 0, TEXT("Chat"), A::After, TEXT("Chat"), A::AlignStart},
		{TEXT("Chat"), 0.0, 1.0, 642.35294117647061, 270.58823529411762},
		{TEXT("Menu2"), 0.91219096334185845, 0.40946502057613171},
		{TEXT("Menu1"), 0.50328947368421051, 0.33269230769230768},
		{TEXT("AutopackWindow"), 0.6962962962962963, 0.33653846153846156},
		{TEXT("Chat2"), 0.0, 0.60515021459227469, 642.5, 180.0, false, 0, TEXT("Chat1"), A::AlignStart, TEXT("Chat1"), A::Before},
		{TEXT("Chat1"), 0.0, 0.76394849785407726, 642.5, 180.0, false, 0, TEXT("Chat"), A::AlignStart, TEXT("Chat"), A::Before},
		{TEXT("Chat3"), 0.81882202304737517, 0.76287553648068673, 442.5, 180.0, false, 0, TEXT("Chat4"), A::AlignStart, TEXT("Chat4"), A::Before},
		{TEXT("Chat4"), 0.81882202304737517, 1.0, 442.5, 271.25, false, 0, TEXT("HudVitals"), A::After},
	};
	const FHisSaved His2560[] = {
		{TEXT("HudCombat"), 0.49759743726641753, 0.78340675477239352, 752.22222222222217, 76.0, false, 0, TEXT("ShortcutBars"), A::AlignStart, TEXT("ShortcutBars"), A::Before},
		{TEXT("HudJump"), 0.49759743726641753, 0.73489694385216775, 752.22222222222217, 26.0, false, 0, TEXT("HudCombat"), A::AlignStart, TEXT("HudCombat"), A::Before},
		{TEXT("HudCompass"), 0.0062611806797853312, 0.0038610038610038611},
		{TEXT("HudVitals"), 0.50965250965250963, 1.0, 1113.3333333333333, 27.777777777777779, false, 0, nullptr, A::None, TEXT("HudStatus"), A::After},
		{TEXT("HudStatus"), 0.50555081127241674, 0.97935943060498221},
		{TEXT("PluginBar"), 0.28434504792332266, 0.89894419306184015, 0.0, 0.0, true, 0, TEXT("Chat"), A::After, TEXT("Chat"), A::AlignStart},
		{TEXT("Chat"), 0.0, 1.0, 786.66666666666663, 271.11111111111109},
		// 621 px wide, not his 622 (2026-12-23): they meet the main pack's window and the Auxiliary Menu without their 1 px overlap.
		{TEXT("Chat3"), 1620.0 / (2560.0 - 621.0), 0.80533751962323386, 617.0 / 0.9, 180.0, false, 0, TEXT("ShortcutBars"), A::After, TEXT("Chat4"), A::Before},
		{TEXT("Chat4"), 1620.0 / (2560.0 - 621.0), 1.0, 617.0 / 0.9, 271.11111111111109, false, 0, TEXT("ShortcutBars"), A::After},
		{TEXT("Chat2"), 0.0, 0.67503924646781788, 786.66666666666663, 180.0, false, 0, TEXT("Chat1"), A::AlignStart, TEXT("Chat1"), A::Before},
		{TEXT("Chat1"), 0.0, 0.80533751962323386, 786.66666666666663, 180.0, false, 0, TEXT("Chat"), A::AlignStart, TEXT("Chat"), A::Before},
	};
	const FHisSaved His3840[] = {
		{TEXT("HudCombat"), 0.49964157706093187, 0.7846378220709771, 865.0, 76.0, false, 0, TEXT("ShortcutBars"), A::AlignStart, TEXT("ShortcutBars"), A::Before},
		{TEXT("HudJump"), 0.49964157706093187, 0.74208786017949924, 865.0, 26.0, false, 0, TEXT("HudCombat"), A::AlignStart, TEXT("HudCombat"), A::Before},
		// Not saved: the Compass where the 3440x1440 layout had it when he arranged this one (11,8, 503 by 611 px in his folder's log).
		{TEXT("HudCompass"), 11.0 / (3840.0 - 503.0), 8.0 / (2160.0 - 611.0)},
		{TEXT("ShortcutBars"), 0.49964157706093187, 0.93927789934354489, 0.0, 0.0, true, 160},
		{TEXT("HudStatus"), 0.50450704225352117, 0.98202459791863761},
		{TEXT("PluginBar"), 0.2428343949044586, 0.854726368159204, 0.0, 0.0, true, 0, TEXT("Chat"), A::After, TEXT("Chat"), A::AlignStart},
		{TEXT("Chat"), 0.0, 1.0, 759.16666666666663, 365.0},
		{TEXT("Chat2"), 0.0, 0.65876288659793814, 759.16666666666663, 180.0, false, 0, TEXT("Chat1"), A::AlignStart, TEXT("Chat1"), A::Before},
		{TEXT("Chat1"), 0.0, 0.77216494845360828, 759.16666666666663, 180.0, false, 0, TEXT("Chat"), A::AlignStart, TEXT("Chat"), A::Before},
	};
	// His 3440x1440 folder (an empty one at first: the layout as built): the Compass, the status bar (where it was) and the jump meter.
	const FHisSaved His3440[] = {
		{TEXT("HudCompass"), 0.0029517874713020664, 0.0010405827263267431},
		{TEXT("HudJump"), 0.49813153961136025, 0.70584045584045585, 754.0, 26.0, false, 0, TEXT("HudCombat"), A::AlignStart, TEXT("HudCombat"), A::Before},
		{TEXT("HudStatus"), 0.50406504065040647, 0.97717546362339514},
	};

	struct FArranged
	{
		ELayout Layout;
		TConstArrayView<FHisSaved> Saved;
		/** His Interface Scale, Shortcut Menu scale and Compass ring there (unsaved: the 3440x1440 layout's). */
		int32 Scale;
		int32 MenuScale;
		double Ring;
	};

	TArray<FArranged> Arranged()
	{
		return {
			{ELayout::S1920x1080, His1920, 80, 130, 290.0},
			{ELayout::S2560x1440, His2560, 90, 140, 335.55555555555554},
			{ELayout::S3440x1440, His3440, 100, 140, 367.0},
			{ELayout::S3840x2160, His3840, 120, 160, PersonalUICompass::GvbzRingCss},
		};
	}

	/** The windows he could see while arranging: the standing ones and the four chat windows. */
	bool IsShown(const FString& Id)
	{
		return IsStanding(Id) || Id == TEXT("Chat1") || Id == TEXT("Chat2") || Id == TEXT("Chat3") || Id == TEXT("Chat4");
	}

	/** The pairs of the given windows that overlap: " a/b WxH;" each. */
	FString OverlapsOf(const FPersonalUIDesk& D, const TArray<FString>& Ids)
	{
		FString Out;
		for (int32 I = 0; I < Ids.Num(); ++I)
		{
			for (int32 J = I + 1; J < Ids.Num(); ++J)
			{
				const FIntRect P = D.Rect(Ids[I]), Q = D.Rect(Ids[J]);
				const int32 W = FMath::Min(P.Max.X, Q.Max.X) - FMath::Max(P.Min.X, Q.Min.X), H = FMath::Min(P.Max.Y, Q.Max.Y) - FMath::Max(P.Min.Y, Q.Min.Y);
				if (W > 0 && H > 0)
				{
					Out += FString::Printf(TEXT(" %s/%s %dx%d;"), *Ids[I], *Ids[J], W, H);
				}
			}
		}
		return Out.IsEmpty() ? FString(TEXT(" none")) : Out;
	}

	bool Inside(const FIntRect& R, FIntPoint Screen)
	{
		return R.Min.X >= 0 && R.Min.Y >= 0 && R.Max.X <= Screen.X && R.Max.Y <= Screen.Y;
	}

	/**
	 * A layout at a screen and step: every window kept on screen (checked); the standing ones whole at their default places and the target
	 * window whole (checked when bWhole, else logged); the overlaps of the standing ones and the windows moved to stay on screen logged.
	 */
	void CheckOnScreen(FAutomationTestBase& T, ELayout Layout, FIntPoint Screen, int32 Step, bool bWhole)
	{
		const FString At = FString::Printf(TEXT("layout %s on %dx%d at %d%%"), *PersonalUIDefaultLayout::NameOf(Layout), Screen.X, Screen.Y, Step);
		FPersonalUIDesk D;
		OpenLayout(D, Layout, Screen, Step);
		TArray<FString> Standing, Moved;
		for (const FEntry& E : PersonalUIDefaultLayout::Entries(Layout))
		{
			const FString Id = IdOf(E);
			T.TestTrue(FString::Printf(TEXT("%s: %s on screen"), *At, *Id), Inside(D.Rect(Id), Screen));
			const bool bAtPlace = Inside(Unclamped(D, Id), Screen);
			if (IsStanding(Id))
			{
				Standing.Add(Id);
				if (bWhole)
				{
					T.TestTrue(FString::Printf(TEXT("%s: %s whole at its default place"), *At, *Id), bAtPlace);
				}
			}
			if (!bAtPlace)
			{
				Moved.Add(Id);
			}
		}
		const FIntPoint Bar(PersonalUISizes::CssPx(354.f, Step), PersonalUISizes::CssPx(73.f, Step));
		const FIntPoint BarAt = PersonalUIDefaultLayout::TargetBarAt(Screen, Bar, Step);
		const bool bBar = Inside(FIntRect(BarAt, BarAt + Bar), Screen);
		if (bWhole)
		{
			T.TestTrue(FString::Printf(TEXT("%s: the target window whole at its default place"), *At), bBar);
		}
		T.AddInfo(FString::Printf(TEXT("%s: overlaps:%s kept on screen by moving:%s%s"), *At, *OverlapsOf(D, Standing),
			Moved.IsEmpty() ? TEXT(" none") : *(TEXT(" ") + FString::Join(Moved, TEXT(", "))), bBar ? TEXT("") : TEXT("; the target window moved")));
	}

	/** A settings file of the test's own, with nothing in it (as the Options test). */
	struct FEmptySettings
	{
		FString Previous = GGameUserSettingsIni;
		FConfigFile File;
		explicit FEmptySettings(const TCHAR* Name)
		{
			File.NoSave = true;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / Name;
			GConfig->SetFile(GGameUserSettingsIni, &File);
		}
		~FEmptySettings()
		{
			GConfig->Remove(GGameUserSettingsIni);
			GGameUserSettingsIni = Previous;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDefaultLayoutsArrangedTest, "ACE.Personal.DefaultLayout.Sizes.Arranged",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDefaultLayoutsArrangedTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIDefaultLayoutTests;
	// Each layout at its own size and its own Interface Scale, nothing saved, against his arrangement: the 3440x1440 layout (what he saw
	// for the windows he left) with his saved windows, every window of the same size. Every window at his place to the pixel; the same
	// overlaps as his; the windows he saw whole on screen. (The 3440x1440 layout against his Conquest file: ACE.Personal.DefaultLayout.Places.)
	for (const FArranged& L : Arranged())
	{
		const FIntPoint Screen = PersonalUIDefaultLayout::ScreenOf(L.Layout);
		const FString Name = PersonalUIDefaultLayout::NameOf(L.Layout);
		TestEqual(FString::Printf(TEXT("%s: Interface Scale his %d%%"), *Name, L.Scale), PersonalUIDefaultLayout::InterfaceScaleOf(L.Layout), L.Scale);
		TestEqual(FString::Printf(TEXT("%s: Compass ring his"), *Name), PersonalUIDefaultLayout::CompassRingCssOf(L.Layout), L.Ring);
		FPersonalUIDesk New, His;
		OpenLayout(New, L.Layout, Screen, L.Scale);
		OpenLayout(His, ELayout::S3440x1440, Screen, L.Scale, L.Layout);
		for (const FHisSaved& H : L.Saved)
		{
			const FPersonalUIWindowSaved S = SavedOf(H);
			His.SetSaved(H.Id, &S);
		}
		TestEqual(FString::Printf(TEXT("%s: Shortcut Menu at his %d%%"), *Name, L.MenuScale), New.FindState(TEXT("ShortcutBars"))->Scale, L.MenuScale);
		TestTrue(FString::Printf(TEXT("%s: Shortcut Menu pinned"), *Name), New.IsPinned(TEXT("ShortcutBars")));
		TArray<FString> Shown;
		int32 Same = 0;
		for (const FEntry& E : PersonalUIDefaultLayout::Entries(L.Layout))
		{
			const FString Id = IdOf(E);
			const FIntRect N = New.Rect(Id), R = His.Rect(Id);
			if (TestTrue(FString::Printf(TEXT("%s: %s at his place %d,%d %dx%d (default %d,%d %dx%d)"), *Name, *Id, R.Min.X, R.Min.Y, R.Width(), R.Height(),
				N.Min.X, N.Min.Y, N.Width(), N.Height()), N == R))
			{
				++Same;
			}
			const FPersonalUIWindowSaved* NS = New.FindState(Id);
			const FPersonalUIWindowSaved* RS = His.FindState(Id);
			TestTrue(FString::Printf(TEXT("%s: %s pinned as his"), *Name, *Id), New.IsPinned(Id) == His.IsPinned(Id));
			TestTrue(FString::Printf(TEXT("%s: %s snapped as his"), *Name, *Id), NS && RS && NS->AttachTo[0] == RS->AttachTo[0] && NS->Attach[0] == RS->Attach[0]
				&& NS->AttachTo[1] == RS->AttachTo[1] && NS->Attach[1] == RS->Attach[1]);
			TestNull(FString::Printf(TEXT("%s: %s nothing saved"), *Name, *Id), New.FindSaved(Id));
			if (IsShown(Id))
			{
				Shown.Add(Id);
				TestTrue(FString::Printf(TEXT("%s: %s whole on screen"), *Name, *Id), Inside(N, Screen) && Inside(Unclamped(New, Id), Screen));
			}
		}
		const FString Overlaps = OverlapsOf(New, Shown);
		TestEqual(FString::Printf(TEXT("%s: the overlaps are his"), *Name), Overlaps, OverlapsOf(His, Shown));
		// The combat bar and the jump meter (2026-12-16): over nothing he could see, the jump meter on the combat bar.
		for (const TCHAR* Piece : {TEXT("HudCombat"), TEXT("HudJump")})
		{
			for (const FString& Other : Shown)
			{
				if (Other != Piece)
				{
					const FIntRect P = New.Rect(Piece), Q = New.Rect(Other);
					const bool bOver = FMath::Min(P.Max.X, Q.Max.X) > FMath::Max(P.Min.X, Q.Min.X) && FMath::Min(P.Max.Y, Q.Max.Y) > FMath::Max(P.Min.Y, Q.Min.Y);
					TestFalse(FString::Printf(TEXT("%s: %s over %s"), *Name, Piece, *Other), bOver);
				}
			}
		}
		TestEqual(FString::Printf(TEXT("%s: the jump meter on the combat bar"), *Name), New.Rect(TEXT("HudJump")).Max.Y, New.Rect(TEXT("HudCombat")).Min.Y);
		if (L.Layout == ELayout::S2560x1440)
		{
			// Chat windows 3 and 4 fill the room between the Shortcut Menu and the Auxiliary Menu, under the main pack's window's left edge.
			const FString Pack = *Shown.FindByPredicate([](const FString& Id) { return Id.StartsWith(TEXT("PackWindow_")); });
			for (const TCHAR* Chat : {TEXT("Chat3"), TEXT("Chat4")})
			{
				TestEqual(FString::Printf(TEXT("%s: %s starts at the Shortcut Menu's right edge"), *Name, Chat), New.Rect(Chat).Min.X, New.Rect(TEXT("ShortcutBars")).Max.X);
				TestEqual(FString::Printf(TEXT("%s: %s ends at the Auxiliary Menu's left edge"), *Name, Chat), New.Rect(Chat).Max.X, New.Rect(TEXT("AuxiliaryBar")).Min.X);
				TestEqual(FString::Printf(TEXT("%s: %s ends at the main pack's window's left edge"), *Name, Chat), New.Rect(Chat).Max.X, New.Rect(Pack).Min.X);
			}
		}
		AddInfo(FString::Printf(TEXT("%s at %d%%: %d of %d windows at his place; overlaps:%s"), *Name, L.Scale, Same, PersonalUIDefaultLayout::Entries(L.Layout).Num(), *Overlaps));
	}
	// Every layout lists the same windows, in the same order.
	const TConstArrayView<FEntry> Base = PersonalUIDefaultLayout::Entries(ELayout::S3440x1440);
	for (const ELayout L : PersonalUIDefaultLayout::Layouts())
	{
		const TConstArrayView<FEntry> Each = PersonalUIDefaultLayout::Entries(L);
		bool bSame = Each.Num() == Base.Num();
		for (int32 I = 0; bSame && I < Each.Num(); ++I)
		{
			bSame = FCString::Strcmp(Each[I].Id, Base[I].Id) == 0;
		}
		TestTrue(FString::Printf(TEXT("%s: the same windows as 3440x1440"), *PersonalUIDefaultLayout::NameOf(L)), bSame);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDefaultLayoutsStepsTest, "ACE.Personal.DefaultLayout.Sizes.Steps",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDefaultLayoutsStepsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIDefaultLayoutTests;
	// Each layout at its size and every Interface Scale step: every window on screen, the standing ones whole; overlaps logged.
	for (const ELayout L : PersonalUIDefaultLayout::Layouts())
	{
		for (const int32 Step : PersonalUITestSteps::AllSteps)
		{
			CheckOnScreen(*this, L, PersonalUIDefaultLayout::ScreenOf(L), Step, true);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDefaultLayoutsChoiceTest, "ACE.Personal.DefaultLayout.Sizes.Choice",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDefaultLayoutsChoiceTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIDefaultLayoutTests;
	// The exact size, else 2.1 wide or more: 3440x1440; else by height: to 1200, 1920x1080; to 1600, 2560x1440; above, 3840x2160.
	const TPair<FIntPoint, ELayout> Sizes[] = {
		{FIntPoint(1920, 1080), ELayout::S1920x1080}, {FIntPoint(2560, 1440), ELayout::S2560x1440}, {FIntPoint(3440, 1440), ELayout::S3440x1440},
		{FIntPoint(3840, 2160), ELayout::S3840x2160}, {FIntPoint(1366, 768), ELayout::S1920x1080}, {FIntPoint(1600, 900), ELayout::S1920x1080},
		{FIntPoint(1920, 1200), ELayout::S1920x1080}, {FIntPoint(2560, 1080), ELayout::S3440x1440}, {FIntPoint(3840, 1600), ELayout::S3440x1440},
		{FIntPoint(5120, 1440), ELayout::S3440x1440},
	};
	for (const TPair<FIntPoint, ELayout>& S : Sizes)
	{
		const ELayout Got = PersonalUIDefaultLayout::ForScreen(S.Key);
		TestEqual(FString::Printf(TEXT("%dx%d gets %s"), S.Key.X, S.Key.Y, *PersonalUIDefaultLayout::NameOf(S.Value)), PersonalUIDefaultLayout::NameOf(Got), PersonalUIDefaultLayout::NameOf(S.Value));
		// At the layout's own Interface Scale (a first start): on screen checked; the rest is information.
		CheckOnScreen(*this, Got, S.Key, PersonalUIDefaultLayout::InterfaceScaleOf(Got), false);
	}
	// The borders of the rule.
	const TPair<FIntPoint, ELayout> Borders[] = {
		{FIntPoint(2100, 1000), ELayout::S3440x1440}, {FIntPoint(2099, 1000), ELayout::S1920x1080}, {FIntPoint(1600, 1200), ELayout::S1920x1080},
		{FIntPoint(1600, 1201), ELayout::S2560x1440}, {FIntPoint(2560, 1600), ELayout::S2560x1440}, {FIntPoint(2560, 1601), ELayout::S3840x2160},
		{FIntPoint(3440, 1441), ELayout::S3440x1440}, {FIntPoint(2400, 1441), ELayout::S2560x1440}, {FIntPoint(1920, 1081), ELayout::S1920x1080},
	};
	for (const TPair<FIntPoint, ELayout>& S : Borders)
	{
		TestEqual(FString::Printf(TEXT("border %dx%d"), S.Key.X, S.Key.Y), PersonalUIDefaultLayout::NameOf(PersonalUIDefaultLayout::ForScreen(S.Key)), PersonalUIDefaultLayout::NameOf(S.Value));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDefaultLayoutsProfilesTest, "ACE.Personal.DefaultLayout.Sizes.Profiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDefaultLayoutsProfilesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIDefaultLayoutTests;
	const FIntPoint Screens[] = {FIntPoint(1920, 1080), FIntPoint(2560, 1440), FIntPoint(3440, 1440), FIntPoint(3840, 2160), FIntPoint(1366, 768),
		FIntPoint(1600, 900), FIntPoint(1920, 1200), FIntPoint(2560, 1080), FIntPoint(3840, 1600), FIntPoint(5120, 1440)};

	// A profile with saved places keeps them at every size: a saved window by its own share, its pin and scale; the others by the layout
	// the profile has (here 1920x1080), which a change of screen does not replace.
	{
		FPersonalUIDesk D;
		OpenLayout(D, ELayout::S1920x1080, FIntPoint(1920, 1080), 80);
		FPersonalUIWindowSaved Bars;
		Bars.bHasPlace = true;
		Bars.Place = FVector2D(0.25, 0.4);
		Bars.Scale = 100;
		D.SetSaved(TEXT("ShortcutBars"), &Bars);
		FPersonalUIWindowSaved Chat;
		Chat.bHasPlace = true;
		Chat.Place = FVector2D(0.6, 0.2);
		Chat.bHasSize = true;
		Chat.InsideCss = FVector2D(500.0, 200.0);
		D.SetSaved(TEXT("Chat"), &Chat);
		const FVector2D StatusOffset = D.FindSpec(TEXT("HudStatus"))->DefaultOffsetCss;
		for (const FIntPoint& Screen : Screens)
		{
			for (const int32 Step : {80, 100, 120})
			{
				D.SetScreen(Screen, Step);
				const FString At = FString::Printf(TEXT("%dx%d at %d%%"), Screen.X, Screen.Y, Step);
				for (const TCHAR* Id : {TEXT("ShortcutBars"), TEXT("Chat")})
				{
					const FPersonalUIWindowSaved* S = D.FindSaved(Id);
					const FIntRect R = D.Rect(Id);
					const FIntPoint Want(FMath::RoundToInt(S->Place.X * (Screen.X - R.Width())), FMath::RoundToInt(S->Place.Y * (Screen.Y - R.Height())));
					TestEqual(FString::Printf(TEXT("%s: %s at its saved place"), *At, Id), R.Min, Want);
				}
				TestFalse(FString::Printf(TEXT("%s: the saved Shortcut Menu not pinned (its own)"), *At), D.IsPinned(TEXT("ShortcutBars")));
				TestEqual(FString::Printf(TEXT("%s: the saved Shortcut Menu at its own 100%%"), *At), D.FindState(TEXT("ShortcutBars"))->Scale, 100);
				TestTrue(FString::Printf(TEXT("%s: the chat's own size"), *At), D.FindState(TEXT("Chat"))->InsideCss.Equals(FVector2D(500.0, 200.0)));
				TestTrue(FString::Printf(TEXT("%s: the status bar still from the profile's layout"), *At), D.FindSpec(TEXT("HudStatus"))->DefaultOffsetCss.Equals(StatusOffset));
			}
		}
	}

	// The choice: saved at the first start for the client's picture, with its Interface Scale; kept when the screen changes; made again
	// by a reset. With no layout saved yet, the first-start Interface Scale waits for it.
	{
		// After the settings file is gone: the Interface Scale read from the real one again (as the Theme.Scale test).
		ON_SCOPE_EXIT
		{
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
		};
		FEmptySettings Settings(TEXT("DefaultLayoutSizes.ini"));
		PersonalUIDefaultLayout::SetEnabledForTests(true);
		PersonalUIDefaultLayout::ForgetSavedForTests(true);
		PersonalUIScale::ResetForTests();
		ON_SCOPE_EXIT
		{
			PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>());
			PersonalUIDefaultLayout::ForgetSavedForTests(false);
		};
		TestFalse(TEXT("nothing saved: no layout chosen"), PersonalUIDefaultLayout::IsChosen());
		PersonalUIScale::Update(1440);
		TestFalse(TEXT("the first-start Interface Scale waits for the layout"), PersonalUIScale::HasSavedValue());
		PersonalUIDefaultLayout::ChooseAtFirstStart(FIntPoint(0, 0));
		TestFalse(TEXT("no size known: nothing chosen"), PersonalUIDefaultLayout::IsChosen());
		PersonalUIDefaultLayout::ChooseAtFirstStart(FIntPoint(1920, 1080));
		TestTrue(TEXT("first start on 1920x1080: its layout"), PersonalUIDefaultLayout::Current() == ELayout::S1920x1080);
		FString Text;
		GConfig->GetString(TEXT("Personal.UI"), TEXT("DefaultLayout"), Text, GGameUserSettingsIni);
		TestEqual(TEXT("saved as [Personal.UI] DefaultLayout"), Text, FString(TEXT("1920x1080")));
		PersonalUIScale::Update(1440);
		TestEqual(TEXT("first start: the layout's Interface Scale, 80%"), PersonalUIScale::SavedStep(), 80);
		TestEqual(TEXT("first start: the layout's Compass ring"), PersonalUIDefaultLayout::CompassRingCss(), 290.0);
		TestEqual(TEXT("Defaults' Interface Scale: the layout's"), PersonalUIScale::DefaultStep(), 80);
		PersonalUIDefaultLayout::ChooseAtFirstStart(FIntPoint(3840, 2160));
		TestTrue(TEXT("a later screen: the layout kept"), PersonalUIDefaultLayout::Current() == ELayout::S1920x1080);
		PersonalUIDefaultLayout::ForgetSavedForTests(true);
		TestTrue(TEXT("read again from the file: kept"), PersonalUIDefaultLayout::Current() == ELayout::S1920x1080);
		PersonalUIDefaultLayout::Choose(FIntPoint(3840, 2160), TEXT("test reset"));
		TestTrue(TEXT("a reset on 3840x2160: its layout"), PersonalUIDefaultLayout::Current() == ELayout::S3840x2160);
		TestEqual(TEXT("a reset keeps the player's Interface Scale"), PersonalUIScale::SavedStep(), 80);
		GConfig->SetString(TEXT("Personal.UI"), TEXT("DefaultLayout"), TEXT("1234x567"), GGameUserSettingsIni);
		PersonalUIDefaultLayout::ForgetSavedForTests(true);
		TestFalse(TEXT("a value that is no layout: none chosen"), PersonalUIDefaultLayout::IsChosen());
		TestTrue(TEXT("none chosen: the 3440x1440 layout"), PersonalUIDefaultLayout::Current() == ELayout::S3440x1440);
	}

	// New Interface: on for a profile with nothing saved for it; a saved choice kept; off in tests without gvbz's defaults.
	{
		FEmptySettings Settings(TEXT("DefaultLayoutNewInterface.ini"));
		PersonalUIDefaultLayout::SetEnabledForTests(true);
		ON_SCOPE_EXIT { PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>()); };
		TestTrue(TEXT("nothing saved: New Interface on"), PersonalNewInterfacePlugin::SavedOptionOrDefault());
		ACERuntimeOptions::Set(TEXT("PersonalNewInterface"), 0.f);
		TestFalse(TEXT("saved off: kept off"), PersonalNewInterfacePlugin::SavedOptionOrDefault());
		ACERuntimeOptions::Set(TEXT("PersonalNewInterface"), 1.f);
		TestTrue(TEXT("saved on: on"), PersonalNewInterfacePlugin::SavedOptionOrDefault());
		GConfig->RemoveKey(TEXT("ACE.Presentation"), TEXT("PersonalNewInterface"), GGameUserSettingsIni);
		PersonalUIDefaultLayout::SetEnabledForTests(false);
		TestFalse(TEXT("without gvbz's defaults (tests): off, as before"), PersonalNewInterfacePlugin::SavedOptionOrDefault());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIDefaultLayoutsChatFontTest, "ACE.Personal.DefaultLayout.Sizes.ChatFont",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIDefaultLayoutsChatFontTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIDefaultLayoutTests;
	// The chat font per layout (gvbz, 2026-12-16): Arial at every size; Medium, Large, Large, Extra Large. The client's own defaults
	// (Palatino, Small) are not changed; the layout's values are set where nothing is saved.
	const auto Saved = [](const TCHAR* Key, int32& Out)
	{
		float V = 0.f;
		const bool bSaved = GConfig->GetFloat(TEXT("ACE.Presentation"), Key, V, GGameUserSettingsIni);
		Out = FMath::RoundToInt(V);
		return bSaved;
	};
	const TPair<ELayout, int32> Sizes[] = {{ELayout::S1920x1080, 2}, {ELayout::S2560x1440, 3}, {ELayout::S3440x1440, 3}, {ELayout::S3840x2160, 4}};
	for (const ACERuntimeOptions::FOption& O : ACERuntimeOptions::Values)
	{
		if (FCString::Strcmp(O.Key, TEXT("ChatFontFace")) == 0)
		{
			TestEqual(TEXT("the client's Chat Font default as it was: Palatino"), FMath::RoundToInt(O.Default), 2);
		}
		if (FCString::Strcmp(O.Key, TEXT("ChatFontSize")) == 0)
		{
			TestEqual(TEXT("the client's Chat Font Size default as it was: Small"), FMath::RoundToInt(O.Default), 1);
		}
	}
	PersonalUIDefaultLayout::SetEnabledForTests(true);
	ON_SCOPE_EXIT
	{
		PersonalUIDefaultLayout::SetEnabledForTests(TOptional<bool>());
		PersonalUIDefaultLayout::SetLayoutForTests(TOptional<ELayout>());
		PersonalUIDefaultLayout::ForgetSavedForTests(false);
	};
	for (const TPair<ELayout, int32>& S : Sizes)
	{
		const FString Name = PersonalUIDefaultLayout::NameOf(S.Key);
		TestEqual(FString::Printf(TEXT("%s: Chat Font Size %d"), *Name, S.Value), PersonalUIDefaultLayout::ChatFontSizeOf(S.Key), S.Value);
		PersonalUIDefaultLayout::SetLayoutForTests(S.Key);
		TestEqual(FString::Printf(TEXT("%s: Main Window Opacity 100"), *Name), PersonalUIInterfaceLook::DefaultOpacity(PersonalUIInterfaceLook::EOpacity::MainWindow), 100);
		PersonalUIDefaultLayout::SetLayoutForTests(TOptional<ELayout>());
		// An empty profile, its first start on the layout's screen: Arial and the layout's size.
		{
			FEmptySettings Settings(TEXT("DefaultLayoutChatFont.ini"));
			PersonalUIDefaultLayout::ForgetSavedForTests(true);
			PersonalUIDefaultLayout::ChooseAtFirstStart(PersonalUIDefaultLayout::ScreenOf(S.Key));
			int32 Face = -1, Size = -1;
			TestTrue(FString::Printf(TEXT("%s: an empty profile gets Arial"), *Name), Saved(TEXT("ChatFontFace"), Face) && Face == 0);
			TestTrue(FString::Printf(TEXT("%s: an empty profile gets size %d"), *Name, S.Value), Saved(TEXT("ChatFontSize"), Size) && Size == S.Value);
			TestEqual(FString::Printf(TEXT("%s: the font the chat uses"), *Name), FMath::RoundToInt(ACERuntimeOptions::Get(TEXT("ChatFontSize"))), S.Value);
		}
		// A profile with its own font and size: both kept, at the first start and at world entry.
		{
			FEmptySettings Settings(TEXT("DefaultLayoutChatFontOwn.ini"));
			PersonalUIDefaultLayout::ForgetSavedForTests(true);
			ACERuntimeOptions::Set(TEXT("ChatFontFace"), 3.f);
			ACERuntimeOptions::Set(TEXT("ChatFontSize"), 0.f);
			PersonalUIDefaultLayout::ChooseAtFirstStart(PersonalUIDefaultLayout::ScreenOf(S.Key));
			PersonalUIDefaultLayout::GiveChatFont();
			int32 Face = -1, Size = -1;
			TestTrue(FString::Printf(TEXT("%s: a saved font kept"), *Name), Saved(TEXT("ChatFontFace"), Face) && Face == 3);
			TestTrue(FString::Printf(TEXT("%s: a saved size kept"), *Name), Saved(TEXT("ChatFontSize"), Size) && Size == 0);
		}
		// Only a size saved: the font is given, the size kept.
		{
			FEmptySettings Settings(TEXT("DefaultLayoutChatFontSize.ini"));
			PersonalUIDefaultLayout::ForgetSavedForTests(true);
			ACERuntimeOptions::Set(TEXT("ChatFontSize"), 1.f);
			PersonalUIDefaultLayout::ChooseAtFirstStart(PersonalUIDefaultLayout::ScreenOf(S.Key));
			int32 Face = -1, Size = -1;
			TestTrue(FString::Printf(TEXT("%s: only a size saved: Arial given"), *Name), Saved(TEXT("ChatFontFace"), Face) && Face == 0);
			TestTrue(FString::Printf(TEXT("%s: only a size saved: kept"), *Name), Saved(TEXT("ChatFontSize"), Size) && Size == 1);
		}
	}
	// A layout chosen earlier (a profile from before the chat font was part of it): given at world entry.
	{
		FEmptySettings Settings(TEXT("DefaultLayoutChatFontEarlier.ini"));
		GConfig->SetString(TEXT("Personal.UI"), TEXT("DefaultLayout"), TEXT("3840x2160"), GGameUserSettingsIni);
		PersonalUIDefaultLayout::ForgetSavedForTests(true);
		PersonalUIDefaultLayout::ChooseAtFirstStart(FIntPoint(1920, 1080));
		int32 Size = -1;
		TestFalse(TEXT("chosen earlier: nothing at the first-start check"), Saved(TEXT("ChatFontSize"), Size));
		PersonalUIDefaultLayout::GiveChatFont();
		TestTrue(TEXT("chosen earlier: world entry gives its size"), Saved(TEXT("ChatFontSize"), Size) && Size == 4);
	}
	// A window reset that chooses another layout: the size the earlier layout gave follows; a size of the player's own is kept.
	{
		FEmptySettings Settings(TEXT("DefaultLayoutChatFontReset.ini"));
		PersonalUIDefaultLayout::ForgetSavedForTests(true);
		PersonalUIDefaultLayout::ChooseAtFirstStart(FIntPoint(1920, 1080));
		PersonalUIDefaultLayout::Choose(FIntPoint(3840, 2160), TEXT("test reset"));
		int32 Face = -1, Size = -1;
		TestTrue(TEXT("a reset on 3840x2160: its size"), Saved(TEXT("ChatFontSize"), Size) && Size == 4);
		TestTrue(TEXT("a reset: Arial kept"), Saved(TEXT("ChatFontFace"), Face) && Face == 0);
		ACERuntimeOptions::Set(TEXT("ChatFontSize"), 1.f);
		PersonalUIDefaultLayout::Choose(FIntPoint(2560, 1440), TEXT("test reset"));
		TestTrue(TEXT("a reset: the player's own size kept"), Saved(TEXT("ChatFontSize"), Size) && Size == 1);
		ACERuntimeOptions::Set(TEXT("ChatFontFace"), 4.f);
		PersonalUIDefaultLayout::Choose(FIntPoint(1920, 1080), TEXT("test reset"));
		TestTrue(TEXT("a reset: the player's own font kept"), Saved(TEXT("ChatFontFace"), Face) && Face == 4);
		// Chat's Defaults: Arial and the size of the layout in use.
		PersonalUIDefaultLayout::ChatFontDefaults();
		TestTrue(TEXT("Chat Defaults: Arial"), Saved(TEXT("ChatFontFace"), Face) && Face == 0);
		TestTrue(TEXT("Chat Defaults: the size of the layout in use (1920x1080)"), Saved(TEXT("ChatFontSize"), Size) && Size == 2);
	}
	// Without gvbz's defaults (tests): nothing set.
	{
		FEmptySettings Settings(TEXT("DefaultLayoutChatFontOff.ini"));
		PersonalUIDefaultLayout::SetEnabledForTests(false);
		PersonalUIDefaultLayout::GiveChatFont();
		PersonalUIDefaultLayout::ChatFontDefaults();
		int32 Size = -1;
		TestFalse(TEXT("defaults off: nothing saved"), Saved(TEXT("ChatFontSize"), Size));
		TestEqual(TEXT("defaults off: the client's Small"), FMath::RoundToInt(ACERuntimeOptions::Get(TEXT("ChatFontSize"))), 1);
	}
	return true;
}
#endif
