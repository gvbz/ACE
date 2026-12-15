#if WITH_DEV_AUTOMATION_TESTS
// New interface, Autopack (plan 41, 2026-12-08): the three Enable options, the rules, the .utl reader, the window and the run.
#include "Tests/Personal/PersonalUIChatTestSetup.h"
#include "Misc/AutomationTest.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "ACETypes.h"
#include "Personal/PersonalObjectClass.h"
#include "Misc/FileHelper.h"
#include "Personal/UI/PersonalUIAutopack.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIAutopackImport.h"
#include "Personal/UI/PersonalUIAutopackRun.h"
#include "Personal/UI/PersonalUIAutopackWindow.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIRemoteArrow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEInputBindings.h"
#include "Personal/UI/PersonalNewInterfaceKeys.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITableHead.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Widgets/Layout/SConstraintCanvas.h"

namespace PersonalUIAutopackTests
{
	/** A settings file of the test's own in place of the player's (nothing saved to disk); the switches read from it. */
	struct FSettingsScope
	{
		FString PreviousIni;
		FConfigFile File;

		explicit FSettingsScope(const TCHAR* Name)
		{
			PreviousIni = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / FString::Printf(TEXT("Automation/PersonalUIAutopack%s.ini"), Name);
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			PersonalUIFeatures::ResetForTests(false);
		}
		~FSettingsScope()
		{
			GConfig->Remove(GGameUserSettingsIni);
			GGameUserSettingsIni = PreviousIni;
			PersonalUIFeatures::ResetForTests(false);
		}
	};

	/** Find Target's hub in memory with a test world and its outputs; the desk drawn by the test. */
	struct FFindScope
	{
		TArray<FString> Out;
		PersonalUIFindTarget::FTestWorld World;
		FString WindowsPath;
		bool bWasActive = false;

		FFindScope()
		{
			using namespace PersonalUIFindTarget;
			ResetForTests();
			SetNowForTests(1000.0);
			SetOutputForTests([this](const FString& What) { Out.Add(What); });
			SetWorldForTests(World);
			PersonalUIWindows::CloseAll();
			WindowsPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIAutopackSwitches.windows.json");
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIWindows::SetSavePathForTests(WindowsPath);
			bWasActive = FPersonalNewInterface::IsActive();
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(100);
			PersonalUIWindows::Desk().SetScreen(FIntPoint(1600, 1200), 100);
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIFindTargetWindow::ResetForTests();
			PersonalUIRemoteArrow::ResetForTests();
		}
		~FFindScope()
		{
			using namespace PersonalUIFindTarget;
			PersonalUIFindTargetWindow::ResetForTests();
			PersonalUIRemoteArrow::ResetForTests();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
			FPersonalNewInterface::SetActive(bWasActive);
			SetWorldForTests({});
			SetOutputForTests(nullptr);
			SetNowForTests({});
			ResetForTests();
		}
		void Set(const TArray<PersonalUIFindTarget::FSeenObject>& Set)
		{
			World.Set = Set;
			PersonalUIFindTarget::SetWorldForTests(World);
		}
		int32 Take(const TCHAR* Prefix)
		{
			const int32 N = Out.FilterByPredicate([Prefix](const FString& S) { return S.StartsWith(Prefix); }).Num();
			Out.Reset();
			return N;
		}
	};

	/** A made-up item as the rules see it. */
	PersonalUIAutopack::FItem Item(int32 Guid, const TCHAR* Name, EPersonalObjectClass Class, uint32 Coverage = 0, int64 Locations = 0, int32 Material = 0, int32 Value = 0)
	{
		PersonalUIAutopack::FItem I;
		I.Guid = Guid;
		I.Name = Name;
		I.Class = PersonalObjectClass::Number(Class);
		I.Coverage = Coverage;
		I.ValidLocations = Locations;
		I.Material = Material;
		I.Value = Value;
		return I;
	}

	PersonalUIAutopack::FCondition Cond(PersonalUIAutopack::EField Field, PersonalUIAutopack::ETest Test, const FString& Text = FString(), int32 Number = 0, uint32 Bits = 0)
	{
		PersonalUIAutopack::FCondition C = PersonalUIAutopack::MakeCondition(Field);
		C.Test = Test;
		C.Text = Text;
		C.Number = Number;
		C.Bits = Bits;
		return C;
	}

	uint32 Parts(std::initializer_list<int32> List)
	{
		uint32 B = 0;
		for (const int32 P : List)
		{
			B |= 1u << P;
		}
		return B;
	}

	PersonalUIFindTarget::FSeenObject Seen(int32 Guid, const TCHAR* Name, double Meters)
	{
		PersonalUIFindTarget::FSeenObject O;
		O.Guid = Guid;
		O.Name = Name;
		O.Meters = Meters;
		O.ClassId = 1;
		O.Position.CellId = 0xA9B40001;
		O.Position.Location = FVector(84.0 + Meters, 12.0, 0.0);
		return O;
	}
}

// Step 5: the three Enable options: their names, on by default, kept per computer, each acting at once; Autopack's gem and Global
// Inventory's; Find Target's window, key command (its toggle), detection, alerts and marks stop, and start again as after a login;
// Remote Arrow is not touched.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackSwitchesTest, "ACE.Personal.UI.Autopack.Switches",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackSwitchesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutopackTests;
	using namespace PersonalUIFeatures;
	FSettingsScope Settings(TEXT("Switches"));
	TestEqual(TEXT("the names"), FString::Printf(TEXT("%s, %s, %s"), OptionLabel(EFeature::Autopack), OptionLabel(EFeature::GlobalInventory), OptionLabel(EFeature::FindTarget)),
		FString(TEXT("Enable Autopack, Enable Global Inventory, Enable Find Target")));
	TestTrue(TEXT("all three on with nothing saved"), IsOn(EFeature::Autopack) && IsOn(EFeature::GlobalInventory) && IsOn(EFeature::FindTarget));
	// Autopack.
	TestTrue(TEXT("Enable Autopack on: the gem and the key command can act"), PersonalUIAutopackWindow::IsAvailable());
	const int32 Serial = PersonalUIFeatures::Serial();
	SetOn(EFeature::Autopack, false, TEXT("test"));
	TestTrue(TEXT("a change is counted"), PersonalUIFeatures::Serial() > Serial);
	TestFalse(TEXT("Enable Autopack off: the gem drawn not available, the key command does nothing"), PersonalUIAutopackWindow::IsAvailable());
	bool bKept = true;
	GConfig->GetBool(TEXT("Personal.UI"), TEXT("EnableAutopack"), bKept, GGameUserSettingsIni);
	TestFalse(TEXT("kept per computer in the settings file ([Personal.UI] EnableAutopack)"), bKept);
	ResetForTests(false);
	TestFalse(TEXT("read back after a restart: off"), IsOn(EFeature::Autopack));
	SetOn(EFeature::Autopack, true, TEXT("test"));
	TestTrue(TEXT("on again"), IsOn(EFeature::Autopack) && PersonalUIAutopackWindow::IsAvailable());
	// Global Inventory: only the option and the gem's state in this build.
	TestTrue(TEXT("Global Inventory on: the gem available (plan 43)"), IsGlobalInventoryAvailable());
	SetOn(EFeature::GlobalInventory, false, TEXT("test"));
	TestTrue(TEXT("Global Inventory off: the option off, the gem not available"), !IsOn(EFeature::GlobalInventory) && !IsGlobalInventoryAvailable());
	SetOn(EFeature::GlobalInventory, true, TEXT("test"));

	// Find Target.
	{
		using namespace PersonalUIFindTarget;
		FFindScope Find;
		AddName(TEXT("Drudge"), false, TEXT("test"));
		Find.Set({Seen(1, TEXT("Drudge Skulker"), 38.0)});
		Tick();
		TestEqual(TEXT("on: the target detected"), LastLook().Targets.Num(), 1);
		TestEqual(TEXT("on: its chat line"), Find.Take(TEXT("chat")), 1);
		PersonalUIFindTargetWindow::Toggle(TEXT("test"));
		TestTrue(TEXT("on: the window opens"), PersonalUIFindTargetWindow::IsOpen());
		const int32 Targets = TargetsSerial();
		SetOn(EFeature::FindTarget, false, TEXT("test"));
		TestFalse(TEXT("off: the window closes"), PersonalUIFindTargetWindow::IsOpen());
		TestTrue(TEXT("off: no targets (the Compass's red x and the rows go), the change counted"), LastLook().Targets.Num() == 0 && TargetsSerial() != Targets);
		TestTrue(TEXT("off: the world marks dropped"), Find.Out.Contains(TEXT("marks 0")));
		Find.Out.Reset();
		PersonalUIFindTargetWindow::Toggle(TEXT("key"));
		TestFalse(TEXT("off: the key command (the toggle) opens nothing"), PersonalUIFindTargetWindow::IsOpen());
		PersonalUIFindTargetWindow::Open(TEXT("gem"));
		TestFalse(TEXT("off: the gem's open opens nothing"), PersonalUIFindTargetWindow::IsOpen());
		Find.Set({Seen(1, TEXT("Drudge Skulker"), 38.0), Seen(2, TEXT("Drudge Prowler"), 12.0)});
		SetNowForTests(1010.0);
		Tick();
		LookNow(TEXT("test"));
		TestEqual(TEXT("off: no look (Tick, LookNow)"), LastLook().Targets.Num(), 0);
		TestEqual(TEXT("off: no chat line, no sound, no marks"), Find.Take(TEXT("chat")) + Find.Take(TEXT("sound")) + Find.Take(TEXT("marks")), 0);
		// Remote Arrow is not part of it.
		PersonalUIRemoteArrow::SetOn(true, TEXT("test"));
		TestTrue(TEXT("off: Remote Arrow still turns on"), PersonalUIRemoteArrow::IsOn());
		PersonalUIRemoteArrow::SetOn(false, TEXT("test"));
		// On again: as after a login, both targets new.
		SetOn(EFeature::FindTarget, true, TEXT("test"));
		SetNowForTests(1011.0);
		Tick();
		TestEqual(TEXT("on again: both detected"), LastLook().Targets.Num(), 2);
		TestEqual(TEXT("on again: both new (one chat line queued for them)"), LastLook().New.Num(), 2);
		TestEqual(TEXT("on again: the chat line"), Find.Take(TEXT("chat")), 1);
		PersonalUIFindTargetWindow::Toggle(TEXT("key"));
		TestTrue(TEXT("on again: the key command opens the window"), PersonalUIFindTargetWindow::IsOpen());
	}
	return true;
}

// Step 5: the three check boxes on Settings, Config, User Interface Options, after Self Hosted Wiki Page and its address field, in
// order, as its check box; a click acts at once; a change made elsewhere is followed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackConfigBoxesTest, "ACE.Personal.UI.Autopack.ConfigBoxes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackConfigBoxesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutopackTests;
	using namespace PersonalUIFeatures;
	FSettingsScope Settings(TEXT("ConfigBoxes"));
	PersonalUIScale::SetTestStep(100);
	ON_SCOPE_EXIT { PersonalUIScale::SetTestStep(0); };
	const TSharedRef<SPersonalUISettingsPage> Config = PersonalUISettings::MakePage(TEXT("Test"), EPersonalUISettingsPage::Config);
	const FIntRect* Field = Config->GetPlaced().Find(TEXT("content:field Wiki Address"));
	const FIntRect* Wiki = Config->GetPlaced().Find(*(FString(TEXT("content:check ")) + PersonalUIWiki::OptionLabel));
	if (!TestTrue(TEXT("the wiki's check box and address field"), Field && Wiki))
	{
		return false;
	}
	int32 Y = Field->Max.Y + 10;
	for (int32 I = 0; I < NumFeatures; ++I)
	{
		const EFeature F = EFeature(I);
		const FString Label = OptionLabel(F);
		const TSharedPtr<SPersonalUICheck> Check = Config->GetCheck(Label);
		const FIntRect* At = Config->GetPlaced().Find(*(TEXT("content:check ") + Label));
		if (!TestTrue(Label + TEXT(": on the page"), Check.IsValid() && At != nullptr))
		{
			continue;
		}
		TestTrue(Label + TEXT(": a check box as Self Hosted Wiki Page's, checked (on by default)"), Check->GetKind() == EPersonalUICheckKind::Checkbox && Check->IsChecked());
		TestTrue(FString::Printf(TEXT("%s: the next row in the column (x %d, y %d; expected x %d, y %d)"), *Label, At->Min.X, At->Min.Y, Wiki->Min.X, Y), At->Min.X == Wiki->Min.X && At->Min.Y == Y);
		Y = At->Min.Y + 32;
		Check->Click();
		Config->Tick(FGeometry(), 0.0, 0.f);
		TestTrue(Label + TEXT(": a click turns it off at once"), !IsOn(F) && !Check->IsChecked());
		SetOn(F, true, TEXT("test"));
		Config->Tick(FGeometry(), 0.0, 0.f);
		TestTrue(Label + TEXT(": turned on elsewhere, the box follows"), Check->IsChecked());
	}
	const FIntRect* Shortcut = Config->GetPlaced().Find(TEXT("content:heading Shortcut Menu Options"));
	TestTrue(TEXT("Shortcut Menu Options still follows, under the three"), Shortcut && Shortcut->Min.Y > Y - 32);
	return true;
}

// Step 6: patterns with | and case; each condition and test on made-up items; a rule's conditions all matching, none matching nothing;
// the order, the first match deciding; the Matches line; the 8 and 256 limits; the list's own changes; kept in JSON; Add Selected Item's rule.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackRulesTest, "ACE.Personal.UI.Autopack.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutopackTests;
	using namespace PersonalUIAutopack;
	using E = EPersonalObjectClass;
	// Patterns: anywhere, case kept, | between choices, ^ and $ to hold a choice.
	TestTrue(TEXT("Bow|bow: Long Bow"), PatternMatches(TEXT("Bow|bow"), TEXT("Long Bow")));
	TestTrue(TEXT("Bow|bow: Crossbow"), PatternMatches(TEXT("Bow|bow"), TEXT("Crossbow")));
	TestFalse(TEXT("Bow|bow: not BOW (case kept)"), PatternMatches(TEXT("Bow|bow"), TEXT("BOW")));
	TestTrue(TEXT("Potion|Tonic|Elixir: Mana Elixir"), PatternMatches(TEXT("Potion|Tonic|Elixir"), TEXT("Mana Elixir")));
	TestFalse(TEXT("shirt: not Shirt"), PatternMatches(TEXT("shirt"), TEXT("Shirt")));
	TestTrue(TEXT("^Shirt$: Shirt"), PatternMatches(TEXT("^Shirt$"), TEXT("Shirt")));
	TestFalse(TEXT("^Shirt$: not Leather Shirt"), PatternMatches(TEXT("^Shirt$"), TEXT("Leather Shirt")));
	TestTrue(TEXT("^Leather: Leather Shirt"), PatternMatches(TEXT("^Leather"), TEXT("Leather Shirt")) && !PatternMatches(TEXT("^Shirt"), TEXT("Leather Shirt")));
	TestTrue(TEXT("Shirt$: Leather Shirt"), PatternMatches(TEXT("Shirt$"), TEXT("Leather Shirt")) && !PatternMatches(TEXT("Leather$"), TEXT("Leather Shirt")));
	TestFalse(TEXT("an empty pattern matches nothing"), PatternMatches(TEXT(""), TEXT("Shirt")) || PatternMatches(TEXT("|"), TEXT("Shirt")));
	TestTrue(TEXT("an empty choice is passed over"), PatternMatches(TEXT("|Shirt|"), TEXT("Shirt")));

	const FItem Shirt = Item(1, TEXT("Shirt"), E::Clothing, 0x68, 0x1A, 3, 40);                 // under chest, upper and lower arms
	const FItem Breastplate = Item(2, TEXT("Iron Breastplate"), E::Armor, 0x400, 0x200, 61, 900); // outer chest
	const FItem Hauberk = Item(3, TEXT("Hauberk"), E::Armor, 0x400 | 0x800 | 0x1000 | 0x2000, 0, 64, 2500);
	const FItem Ring = Item(4, TEXT("Ring"), E::Jewelry, 0, 0xC0000, 60, 120);
	const FItem LeftRing = Item(5, TEXT("Left Ring"), E::Jewelry, 0, 0x40000, 0, 50);
	const FItem Sword = Item(6, TEXT("Long Sword"), E::MeleeWeapon, 0, 0x100000, 64, 300);
	FItem Shield = Item(7, TEXT("Kite Shield"), E::Armor, 0, 0x200000, 64, 500);

	// Name and Inscription.
	TestTrue(TEXT("Name matches"), ConditionMatches(Cond(EField::Name, ETest::Matches, TEXT("Sword|Axe")), Sword) && !ConditionMatches(Cond(EField::Name, ETest::Matches, TEXT("sword")), Sword));
	TestFalse(TEXT("Inscription: no appraisal this session, no match"), ConditionMatches(Cond(EField::Inscription, ETest::Matches, TEXT("Aegis")), Shield));
	Shield.Inscription = FString(TEXT("Aegis of Advis"));
	TestTrue(TEXT("Inscription: with an appraisal, matched"), ConditionMatches(Cond(EField::Inscription, ETest::Matches, TEXT("Advis|Greig")), Shield));
	Shield.Inscription = FString();
	TestFalse(TEXT("Inscription: appraised with none, no match"), ConditionMatches(Cond(EField::Inscription, ETest::Matches, TEXT("Advis")), Shield));
	// Object Class.
	TestTrue(TEXT("Object Class is Armor"), ConditionMatches(Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Armor)), Breastplate) && !ConditionMatches(Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Armor)), Shirt));
	// Coverage: the under and outer layers count as the part.
	const uint32 Chest = Parts({1}), ShirtParts = Parts({1, 3, 4});
	TestEqual(TEXT("a shirt covers Chest, Upper Arms, Lower Arms"), BodyPartsOf(Shirt.Coverage), ShirtParts);
	TestEqual(TEXT("a breastplate covers Chest"), BodyPartsOf(Breastplate.Coverage), Chest);
	TestTrue(TEXT("Coverage is Chest: the breastplate, not the shirt"), ConditionMatches(Cond(EField::Coverage, ETest::Is, FString(), 0, Chest), Breastplate) && !ConditionMatches(Cond(EField::Coverage, ETest::Is, FString(), 0, Chest), Shirt));
	TestTrue(TEXT("Coverage includes Chest: both, and the hauberk"), ConditionMatches(Cond(EField::Coverage, ETest::Includes, FString(), 0, Chest), Breastplate) && ConditionMatches(Cond(EField::Coverage, ETest::Includes, FString(), 0, Chest), Shirt)
		&& ConditionMatches(Cond(EField::Coverage, ETest::Includes, FString(), 0, Chest), Hauberk));
	TestTrue(TEXT("Coverage is the shirt's three parts: the shirt"), ConditionMatches(Cond(EField::Coverage, ETest::Is, FString(), 0, ShirtParts), Shirt));
	TestFalse(TEXT("Coverage with no part checked matches nothing"), ConditionMatches(Cond(EField::Coverage, ETest::Includes, FString(), 0, 0), Shirt));
	// Equip Slot: a pair's left and right are one.
	const uint32 RingSlot = 1u << 2;
	TestTrue(TEXT("Equip Slot is Ring: either finger, or one finger only"), ConditionMatches(Cond(EField::EquipSlot, ETest::Is, FString(), 0, RingSlot), Ring) && ConditionMatches(Cond(EField::EquipSlot, ETest::Is, FString(), 0, RingSlot), LeftRing));
	TestTrue(TEXT("Equip Slot is Melee Weapon: the sword, not the ring"), ConditionMatches(Cond(EField::EquipSlot, ETest::Is, FString(), 0, 1u << 5), Sword) && !ConditionMatches(Cond(EField::EquipSlot, ETest::Is, FString(), 0, 1u << 5), Ring));
	FItem TwoSlots = Item(8, TEXT("Spear"), E::MeleeWeapon, 0, 0x100000 | 0x2000000);
	TestTrue(TEXT("Equip Slot is Melee Weapon: not an item that also takes Two-Handed; includes: it does"), !ConditionMatches(Cond(EField::EquipSlot, ETest::Is, FString(), 0, 1u << 5), TwoSlots)
		&& ConditionMatches(Cond(EField::EquipSlot, ETest::Includes, FString(), 0, 1u << 5), TwoSlots));
	TestEqual(TEXT("the slots' names"), FString::Printf(TEXT("%s, %s, %s, %s"), EquipSlotName(0), EquipSlotName(1), EquipSlotName(10), EquipSlotName(13)), FString(TEXT("Necklace, Bracelet, Two-Handed, Red Aetheria")));
	// Material, Value.
	TestTrue(TEXT("Material is Iron (61)"), ConditionMatches(Cond(EField::Material, ETest::Is, FString(), 61), Breastplate) && !ConditionMatches(Cond(EField::Material, ETest::Is, FString(), 61), Sword));
	TestEqual(TEXT("material names from the client's table"), MaterialName(61) + TEXT(", ") + MaterialName(1) + TEXT(", ") + MaterialName(77), FString(TEXT("Iron, Ceramic, Teak")));
	TestTrue(TEXT("Value at least 900: 900 and 2500, not 300"), ConditionMatches(Cond(EField::Value, ETest::AtLeast, FString(), 900), Breastplate) && ConditionMatches(Cond(EField::Value, ETest::AtLeast, FString(), 900), Hauberk)
		&& !ConditionMatches(Cond(EField::Value, ETest::AtLeast, FString(), 900), Sword));
	TestTrue(TEXT("Value at most 300: 300 and 40, not 900"), ConditionMatches(Cond(EField::Value, ETest::AtMost, FString(), 300), Sword) && ConditionMatches(Cond(EField::Value, ETest::AtMost, FString(), 300), Shirt)
		&& !ConditionMatches(Cond(EField::Value, ETest::AtMost, FString(), 300), Breastplate));
	TestEqual(TEXT("the tests of each field"), FString::Printf(TEXT("%d %d %d %d %d %d %d"), TestsOf(EField::Name).Num(), TestsOf(EField::Inscription).Num(), TestsOf(EField::ObjectClass).Num(), TestsOf(EField::Coverage).Num(),
		TestsOf(EField::EquipSlot).Num(), TestsOf(EField::Material).Num(), TestsOf(EField::Value).Num()), FString(TEXT("1 1 1 2 2 1 2")));

	// A rule: all conditions, none matches nothing; the order.
	FRule ArmorChest;
	ArmorChest.Name = TEXT("Chest Armor");
	ArmorChest.Pack = 2;
	ArmorChest.Conditions = {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Armor)), Cond(EField::Coverage, ETest::Includes, FString(), 0, Chest)};
	TestTrue(TEXT("all conditions match: the breastplate"), RuleMatches(ArmorChest, Breastplate));
	TestFalse(TEXT("one does not: the shirt"), RuleMatches(ArmorChest, Shirt));
	FRule Empty;
	TestFalse(TEXT("a rule with no conditions matches nothing"), RuleMatches(Empty, Breastplate));
	FRule AllArmor;
	AllArmor.Name = TEXT("Armor");
	AllArmor.Pack = 1;
	AllArmor.Conditions = {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Armor))};
	TArray<FRule> List = {AllArmor, ArmorChest};
	TestEqual(TEXT("the first match decides: Armor before Chest Armor"), FirstMatch(List, Breastplate), 0);
	List[0].bOn = false;
	TestEqual(TEXT("a rule that is off is passed over"), FirstMatch(List, Breastplate), 1);
	TestEqual(TEXT("no rule matches the ring"), FirstMatch(List, Ring), int32(INDEX_NONE));
	// The Matches line.
	FRule ShirtRule;
	ShirtRule.Conditions = {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Clothing)), Cond(EField::Coverage, ETest::Is, FString(), 0, ShirtParts)};
	TestEqual(TEXT("the Matches line"), MatchesText(ShirtRule), FString(TEXT("Class: Clothing \u00B7 Coverage: Chest, Upper Arms, Lower Arms")));
	TestEqual(TEXT("the other conditions' text"), ConditionText(Cond(EField::Value, ETest::AtLeast, FString(), 100)) + TEXT(" | ") + ConditionText(Cond(EField::EquipSlot, ETest::Includes, FString(), 0, RingSlot))
		+ TEXT(" | ") + ConditionText(Cond(EField::Material, ETest::Is, FString(), 61)) + TEXT(" | ") + ConditionText(Cond(EField::Inscription, ETest::Matches, TEXT("Aegis"))),
		FString(TEXT("Value: at least 100 | Equip Slot: includes Ring | Material: Iron | Inscription: Aegis")));
	TestEqual(TEXT("the packs' names"), PackName(0) + TEXT(", ") + PackName(1) + TEXT(", ") + PackName(8), FString(TEXT("Main Pack, Pack 1, Pack 8")));

	// The list (in memory): New Rule after the selected one, the limits, the moves, kept in JSON.
	ResetForTests();
	ON_SCOPE_EXIT { ResetForTests(); };
	TestEqual(TEXT("New Rule into an empty list: the first"), NewRule(INDEX_NONE, TEXT("test")), 0);
	TestTrue(TEXT("New Rule: named New Rule, Main Pack, no conditions, on"), Rules()[0].Name == TEXT("New Rule") && Rules()[0].Pack == 0 && Rules()[0].Conditions.Num() == 0 && Rules()[0].bOn);
	AddRule(AllArmor, INDEX_NONE, TEXT("test"));
	TestEqual(TEXT("New Rule after the first: second"), NewRule(0, TEXT("test")), 1);
	TestEqual(TEXT("the order: New Rule, New Rule, Armor"), Rules().Last().Name, FString(TEXT("Armor")));
	TestEqual(TEXT("Move Up"), MoveRule(2, -1, TEXT("test")), 1);
	TestEqual(TEXT("Move Up at the top: no move"), MoveRule(0, -1, TEXT("test")), int32(INDEX_NONE));
	TestEqual(TEXT("Move Down at the end: no move"), MoveRule(2, 1, TEXT("test")), int32(INDEX_NONE));
	TestEqual(TEXT("moved: Armor second"), Rules()[1].Name, FString(TEXT("Armor")));
	for (int32 I = 0; I < MaxConditions; ++I)
	{
		AddCondition(0, TEXT("test"));
	}
	TestEqual(TEXT("8 conditions at most"), Rules()[0].Conditions.Num(), 8);
	TestFalse(TEXT("a ninth is not added"), AddCondition(0, TEXT("test")));
	TestTrue(TEXT("Remove"), RemoveCondition(0, 7, TEXT("test")) && Rules()[0].Conditions.Num() == 7);
	TestTrue(TEXT("a condition changed: Value at most 10"), SetCondition(0, 0, Cond(EField::Value, ETest::AtMost, FString(), 10), TEXT("test")) && Rules()[0].Conditions[0].Field == EField::Value);
	TestTrue(TEXT("a test the field does not have becomes its first"), SetCondition(0, 1, Cond(EField::Material, ETest::Includes, FString(), 61), TEXT("test")) && Rules()[0].Conditions[1].Test == ETest::Is);
	TestTrue(TEXT("on and off, name, pack"), SetRuleOn(0, false, TEXT("test")) && SetRuleName(0, TEXT("Kept"), TEXT("test")) && SetRulePack(0, 12, TEXT("test")) && Rules()[0].Pack == 8 && !Rules()[0].bOn);
	const TArray<FRule> Before = Rules();
	TestTrue(TEXT("kept in JSON: the same list read back"), FromJson(ToJson(Before)) == Before);
	TestTrue(TEXT("Delete Rule"), DeleteRule(0, TEXT("test")) && Rules().Num() == 2);
	while (Rules().Num() < MaxRules)
	{
		NewRule(INDEX_NONE, TEXT("test"));
	}
	TestEqual(TEXT("256 rules at most: a new one is refused"), NewRule(INDEX_NONE, TEXT("test")), int32(INDEX_NONE));
	TestEqual(TEXT("an import at the limit adds none"), AppendRules({AllArmor}, TEXT("test")), 0);
	DeleteRule(0, TEXT("test"));
	DeleteRule(0, TEXT("test"));
	TestEqual(TEXT("an import of 3 with room for 2 adds 2"), AppendRules({AllArmor, ArmorChest, ShirtRule}, TEXT("test")), 2);
	TestTrue(TEXT("added at the end"), Rules().Num() == MaxRules && Rules().Last() == ArmorChest);
	ClearRules(TEXT("test"));
	TestTrue(TEXT("cleared; no rule on"), Rules().IsEmpty() && !AnyRuleOn());

	// Add Selected Item's rule: the whole name, the class, and coverage, slot and material when the item has them; the pack it is in.
	const FRule FromShirt = RuleFromItem(Shirt, 3);
	TestEqual(TEXT("from an item: its name, Pack 3"), FromShirt.Name + TEXT(" ") + PackName(FromShirt.Pack), FString(TEXT("Shirt Pack 3")));
	TestEqual(TEXT("from an item: its conditions"), MatchesText(FromShirt), FString(TEXT("Name: ^Shirt$ \u00B7 Class: Clothing \u00B7 Coverage: Chest, Upper Arms, Lower Arms \u00B7 Material: Cloth")));
	const FItem LeatherShirt = Item(9, TEXT("Leather Shirt"), E::Clothing, 0x68, 0x1A, 3, 40);
	TestTrue(TEXT("from an item: it matches the item, not one with a longer name"), RuleMatches(FromShirt, Shirt) && !RuleMatches(FromShirt, LeatherShirt));
	const FRule FromRing = RuleFromItem(Ring, 0);
	TestEqual(TEXT("from a ring: name, class, slot, material"), MatchesText(FromRing), FString(TEXT("Name: ^Ring$ \u00B7 Class: Jewelry \u00B7 Equip Slot: Ring \u00B7 Material: Gold")));
	const FItem Plain = Item(10, TEXT("Pyreal"), E::Money);
	TestEqual(TEXT("from a plain item: name and class only"), RuleFromItem(Plain, 0).Conditions.Num(), 2);
	return true;
}

namespace PersonalUIAutopackTests
{
	/** A .utl excerpt from its lines, with CR LF as the files have (the length lines count them). */
	FString Utl(std::initializer_list<const TCHAR*> Lines)
	{
		FString Out;
		for (const TCHAR* L : Lines)
		{
			Out += L;
			Out += TEXT("\r\n");
		}
		return Out;
	}
}

// Step 7: the reader on short excerpts of gvbz's example (Example.autopack.utl) and the G_Mule files: a header row, a Keep # rule of each
// requirement type, an off rule, a skipped key, the SalvageCombine block; the chat line; an import after the existing rules, to the limit.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackReaderTest, "ACE.Personal.UI.Autopack.Reader",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackReaderTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutopackTests;
	using namespace PersonalUIAutopack;
	using PersonalUIAutopackImport::Read;
	const FString Text = Utl({
		TEXT("UTL"), TEXT("1"), TEXT("12"),
		// A header row (Example.autopack.utl's first).
		TEXT("** Pack 1 **"), TEXT(""), TEXT("0;1;1;9999"), TEXT("16"), TEXT("do not edit"), TEXT("1"), TEXT("6"), TEXT("true"),
		// Type 7, object class.
		TEXT("Spell Comp"), TEXT(""), TEXT("0;10;7"), TEXT("1"), TEXT("4"), TEXT("12"),
		// Type 1 on the name.
		TEXT("Rations"), TEXT(""), TEXT("0;10;1"), TEXT("1"), TEXT("79"), TEXT("Field Health Rations|Field Stamina Rations|Field Mana Rations|Field Ration"), TEXT("1"),
		// Type 1 on the inscription, 9999 false, 7, 1 (Pack 2).
		TEXT("Inscribed Shield"), TEXT(""), TEXT("0;10;1;9999;7;1"), TEXT("2"), TEXT("58"), TEXT("Advis|Greig|Kae|Raine|Ares|Artemis|Apollo|Athena|Suit"), TEXT("7"), TEXT("7"), TEXT("false"),
		TEXT("3"), TEXT("2"), TEXT("17"), TEXT("Aegis|Shield"), TEXT("1"),
		// Type 2 on the value (at most), with an inscription.
		TEXT("Death Item"), TEXT(""), TEXT("0;10;1;9999;2"), TEXT("4"), TEXT("15"), TEXT("Death Item"), TEXT("7"), TEXT("7"), TEXT("false"), TEXT("11"), TEXT("99999"), TEXT("19"),
		// An off rule (9999 true).
		TEXT("Fishing Pole"), TEXT(""), TEXT("0;10;9999;1"), TEXT("1"), TEXT("6"), TEXT("true"), TEXT("17"), TEXT("Fishing Pole"), TEXT("1"),
		// A spacer row.
		TEXT(""), TEXT(""), TEXT("0;1;9999"), TEXT("6"), TEXT("true"),
		// Type 3 on the value (at least), Main Pack.
		TEXT("The Rest"), TEXT(""), TEXT("0;10;3"), TEXT("0"), TEXT("7"), TEXT("0"), TEXT("19"),
		// Type 12 on coverage (G_Mule Garmor), on the equip slots (Gjewelery), on the material with type 7 (Gsalvage).
		TEXT("Upper Leg"), TEXT(""), TEXT("0;10;12"), TEXT("1"), TEXT("16"), TEXT("256"), TEXT("218103821"),
		TEXT("Rings"), TEXT(""), TEXT("0;10;12"), TEXT("1"), TEXT("19"), TEXT("786432"), TEXT("218103822"),
		TEXT("(Salv) Pyreal"), TEXT(""), TEXT("0;10;12;7"), TEXT("8"), TEXT("9"), TEXT("62"), TEXT("131"), TEXT("4"), TEXT("39"),
		// A key the conditions do not have (Gcloths' Cloaks, 218103849).
		TEXT("Cloaks"), TEXT(""), TEXT("0;10;1;7;3"), TEXT("3"), TEXT("10"), TEXT("Cloak"), TEXT("1"), TEXT("3"), TEXT("3"), TEXT("18"), TEXT("27704"), TEXT("218103849"),
		// The SalvageCombine block: not read.
		TEXT("SalvageCombine"), TEXT("277"), TEXT("1"), TEXT("1-6, 7-8, 9, 10"), TEXT("25"), TEXT("10"), TEXT("1-10"), TEXT("0")});
	const PersonalUIAutopackImport::FResult R = Read(Text);
	TestTrue(TEXT("read to its last rule"), R.bRead && R.Error.IsEmpty());
	TestEqual(TEXT("two header and spacer rows passed over"), R.Headers, 2);
	TestEqual(TEXT("one rule skipped: Cloaks, for its key"), FString::Join(R.Skipped, TEXT("; ")), FString(TEXT("'Cloaks': requirement 3 on key 218103849")));
	TArray<FString> Lines;
	for (const FRule& Rule : R.Rules)
	{
		Lines.Add(FString::Printf(TEXT("%s%s | %s | %s"), Rule.bOn ? TEXT("") : TEXT("(off) "), *Rule.Name, *PackName(Rule.Pack), *MatchesText(Rule)));
	}
	const TArray<FString> Expected = {
		TEXT("Spell Comp | Pack 1 | Class: SpellComponent"),
		TEXT("Rations | Pack 1 | Name: Field Health Rations|Field Stamina Rations|Field Mana Rations|Field Ration"),
		TEXT("Inscribed Shield | Pack 2 | Inscription: Advis|Greig|Kae|Raine|Ares|Artemis|Apollo|Athena|Suit \u00B7 Class: Armor \u00B7 Name: Aegis|Shield"),
		TEXT("Death Item | Pack 4 | Inscription: Death Item \u00B7 Value: at most 99999"),
		TEXT("(off) Fishing Pole | Pack 1 | Name: Fishing Pole"),
		TEXT("The Rest | Main Pack | Value: at least 0"),
		TEXT("Upper Leg | Pack 1 | Coverage: Upper Legs"),
		TEXT("Rings | Pack 1 | Equip Slot: Ring"),
		TEXT("(Salv) Pyreal | Pack 8 | Material: Pyreal \u00B7 Class: Salvage")};
	TestEqual(TEXT("the rules taken, in order, with their packs and conditions"), Lines, Expected);
	// Type 12 on the value: at least and at most the number; a LF file reads the same.
	const PersonalUIAutopackImport::FResult Equal = Read(Utl({TEXT("UTL"), TEXT("1"), TEXT("1"), TEXT("Exactly 100"), TEXT(""), TEXT("0;10;12"), TEXT("2"), TEXT("9"), TEXT("100"), TEXT("19")}));
	TestEqual(TEXT("equals on the value: at least and at most"), Equal.Rules.Num() == 1 ? MatchesText(Equal.Rules[0]) : FString(), FString(TEXT("Value: at least 100 \u00B7 Value: at most 100")));
	const PersonalUIAutopackImport::FResult Lf = Read(TEXT("UTL\n1\n1\nSpell Comp\n\n0;10;7\n1\n3\n12\n"));
	TestTrue(TEXT("a file with LF only (its lengths counted with one break)"), Lf.bRead && Lf.Rules.Num() == 1 && Lf.Rules[0].Conditions.Num() == 1);
	// Coverage and slot values the conditions cannot hold, at least on a coverage key, a ninth pack, another action.
	const PersonalUIAutopackImport::FResult Odd = Read(Utl({TEXT("UTL"), TEXT("1"), TEXT("4"),
		TEXT("Odd Coverage"), TEXT(""), TEXT("0;10;12"), TEXT("1"), TEXT("14"), TEXT("129"), TEXT("218103821"),
		TEXT("At Least Coverage"), TEXT(""), TEXT("0;10;3"), TEXT("1"), TEXT("16"), TEXT("256"), TEXT("218103821"),
		TEXT("Ninth"), TEXT(""), TEXT("0;10;7"), TEXT("9"), TEXT("4"), TEXT("12"),
		TEXT("Sell"), TEXT(""), TEXT("0;3;7"), TEXT("4"), TEXT("12")}));
	TestTrue(TEXT("skipped: a coverage bit the client has not, at least on coverage, Keep # 9, a sell rule"), Odd.Skipped.Num() == 4 && Odd.Rules.Num() == 0);
	TestFalse(TEXT("not a .utl file"), Read(TEXT("hello")).bRead);
	TestFalse(TEXT("a file that ends inside a rule"), Read(Utl({TEXT("UTL"), TEXT("1"), TEXT("2"), TEXT("Spell Comp"), TEXT(""), TEXT("0;10;7"), TEXT("1"), TEXT("4"), TEXT("12")})).bRead);
	// The chat line.
	TestEqual(TEXT("the chat line"), PersonalUIAutopackImport::ChatLine(170, 0, 0), FString(TEXT("Autopack: 170 rules added, 0 skipped.")));
	TestEqual(TEXT("the chat line at the limit"), PersonalUIAutopackImport::ChatLine(86, 1, 84), FString(TEXT("Autopack: 86 rules added, 1 skipped, 84 did not fit (256 at most).")));
	// An import adds after the existing rules.
	ResetForTests();
	ON_SCOPE_EXIT { ResetForTests(); };
	NewRule(INDEX_NONE, TEXT("test"));
	TestEqual(TEXT("added after the existing one"), AppendRules(R.Rules, TEXT("test")), R.Rules.Num());
	TestTrue(TEXT("the first is still New Rule, the second Spell Comp"), Rules().Num() == R.Rules.Num() + 1 && Rules()[0].Name == TEXT("New Rule") && Rules()[1].Name == TEXT("Spell Comp"));
	return true;
}

// Run only where gvbz's local files are (Personal\Autopack, never committed): the whole example and the G_Mule files read once, their
// counts written to the log (the report takes them from there).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackLocalFilesTest, "ACE.Personal.UI.Autopack.LocalFiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackLocalFilesTest::RunTest(const FString& Parameters)
{
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../Personal/Autopack"));
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Dir, TEXT("*.utl"), true, false);
	Files.Sort();
	if (Files.IsEmpty())
	{
		AddInfo(FString::Printf(TEXT("no local .utl files in %s: nothing read"), *Dir));
		return true;
	}
	for (const FString& File : Files)
	{
		FString Text;
		if (!TestTrue(File + TEXT(": read"), FFileHelper::LoadFileToString(Text, *File)))
		{
			continue;
		}
		const PersonalUIAutopackImport::FResult R = PersonalUIAutopackImport::Read(Text);
		const FString Line = FString::Printf(TEXT("Autopack local file %s: read %s, %d added, %d skipped (%s), %d header rows"), *FPaths::GetCleanFilename(File), R.bRead ? TEXT("yes") : *R.Error,
			R.Rules.Num(), R.Skipped.Num(), *FString::Join(R.Skipped, TEXT("; ")), R.Headers);
		AddInfo(Line);
		UE_LOG(LogTemp, Display, TEXT("%s"), *Line);
		TestTrue(File + TEXT(": read to its end"), R.bRead);
	}
	return true;
}

namespace PersonalUIAutopackTests
{
	/** The desk drawn by the test (its own windows' file), the new interface on, the rules in memory; everything put back at the end. */
	struct FWindowScope
	{
		FString WindowsPath;
		bool bWasActive = false;

		explicit FWindowScope(int32 Step = 100)
		{
			PersonalUIWindows::CloseAll();
			WindowsPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIAutopackWindow.windows.json");
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIWindows::SetSavePathForTests(WindowsPath);
			bWasActive = FPersonalNewInterface::IsActive();
			FPersonalNewInterface::SetActive(true);
			PersonalUIScale::SetTestStep(Step);
			PersonalUIWindows::Desk().SetScreen(FIntPoint(PersonalUISizes::CssPx(1200.f, Step), PersonalUISizes::CssPx(900.f, Step)), Step);
			PersonalUIWindows::Desk().Options = FPersonalUIDeskOptions();
			PersonalUIFeatures::ResetForTests(true);
			PersonalUIAutopack::ResetForTests();
			PersonalUIAutopackWindow::ResetForTests();
		}
		~FWindowScope()
		{
			PersonalUIAutopackWindow::ResetForTests();
			PersonalUIAutopack::SetItemSourceForTests(nullptr);
			PersonalUIAutopack::ResetForTests();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::SetSavePathForTests(FString());
			IFileManager::Get().Delete(*WindowsPath, false, true, true);
			PersonalUIScale::SetTestStep(0);
			PersonalUIScale::ResetForTests();
			FPersonalNewInterface::SetActive(bWasActive);
			PersonalUIFeatures::ResetForTests(false);
		}
		TSharedPtr<SPersonalUIAutopackWindow> Window()
		{
			const TSharedPtr<SPersonalUIAutopackWindow> W = PersonalUIAutopackWindow::Content();
			if (W)
			{
				W->Tick(FGeometry(), 0.0, 0.f);
			}
			return W;
		}
	};

	/** The mock-ups' rules (Autopack_Window_A, _B, _C): eight rules, so the table scrolls. */
	void MockRules()
	{
		using namespace PersonalUIAutopack;
		using E = EPersonalObjectClass;
		const auto Rule = [](const TCHAR* Name, int32 Pack, TArray<FCondition> Conditions)
		{
			FRule R;
			R.Name = Name;
			R.Pack = Pack;
			R.Conditions = MoveTemp(Conditions);
			AddRule(R, INDEX_NONE, TEXT("test"));
		};
		Rule(TEXT("Spell Comp"), 1, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::SpellComponent))});
		Rule(TEXT("Scroll"), 1, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Scroll))});
		Rule(TEXT("Trade Note"), 1, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::TradeNote))});
		Rule(TEXT("Rations"), 1, {Cond(EField::Name, ETest::Matches, TEXT("Field Health Rations|Field Stamina Rations|Field Mana Rations|Field Ration"))});
		Rule(TEXT("Inscribed Shield"), 2, {Cond(EField::Inscription, ETest::Matches, TEXT("Advis|Greig|Kae|Raine|Ares|Artemis|Apollo|Athena|Suit")),
			Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Armor)), Cond(EField::Name, ETest::Matches, TEXT("Aegis|Shield"))});
		Rule(TEXT("Shirt"), 1, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Clothing)), Cond(EField::Coverage, ETest::Is, FString(), 0, Parts({1, 3, 4}))});
		Rule(TEXT("Leggings"), 1, {Cond(EField::Name, ETest::Matches, TEXT("Leggings")), Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Armor)),
			Cond(EField::Coverage, ETest::Is, FString(), 0, Parts({6, 7})), Cond(EField::Material, ETest::Is, FString(), 52), Cond(EField::Value, ETest::AtLeast, FString(), 500)});
		Rule(TEXT("Rings"), 3, {Cond(EField::EquipSlot, ETest::Is, FString(), 0, 1u << 2)});
	}
}

// Step 8: the window: 882 by 700 at 100% (plan 57; 658 before), the spec (not sizable, snaps, no Pin, kept per computer, Escape), opened and closed by the gem's
// call and the key command's, nothing with Enable Autopack off; the table's rows and texts, selection, each button and when it is not
// available, the editor and the condition lines set in place (nothing built again), Add Selected Item, Import through the picker's
// answer, the key command in the group UI after Hide UI with no key, and the Matches tooltip.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackWindowTest, "ACE.Personal.UI.Autopack.Window",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackWindowTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutopackTests;
	using namespace PersonalUIAutopack;
	namespace Win = PersonalUIAutopackWindow;
	FWindowScope Scope;
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	Win::Toggle(TEXT("test"));
	TestTrue(TEXT("Toggle opens it"), Win::IsOpen());
	TestEqual(TEXT("882 by 700 outside at 100% (plan 57)"), D.Rect(Win::WindowId).Size(), FIntPoint(882, 700));
	const FPersonalUIWindowSpec* S = D.FindSpec(Win::WindowId);
	TestTrue(TEXT("not sizable, snaps, no Pin, kept per computer, in the Escape order"), S && S->Resize == EPersonalUIResize::None && S->bSnaps && !S->bPin && !S->bOwnSave && !S->bHud && !S->bNoEscape);
	TSharedPtr<SPersonalUIAutopackWindow> W = Scope.Window();
	if (!TestTrue(TEXT("its content"), W.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("one tab Autopack and Close"), W->GetTabRow().IsValid() && W->GetTabRow()->GetTabs().Num() == 1 && W->GetCloseButton().IsValid());
	TestTrue(TEXT("an empty list: nothing selected; only New Rule and Import available"), W->GetSelected() == INDEX_NONE && W->CanNewRule() && W->CanImport() && !W->CanDeleteRule()
		&& !W->CanMoveUp() && !W->CanMoveDown() && !W->CanAddCondition() && !W->CanAddSelectedItem());
	D.MoveTo(Win::WindowId, FIntPoint(123, 45));
	Win::Toggle(TEXT("test"));
	TestFalse(TEXT("Toggle closes it"), Win::IsOpen());
	Win::Open(TEXT("test"));
	TestEqual(TEXT("its place kept"), D.Rect(Win::WindowId).Min, FIntPoint(123, 45));
	TestTrue(TEXT("Escape closes it"), FPersonalNewInterface::HandleEscape(false) && !Win::IsOpen());

	// The rules: the rows and their texts; the window opens on the first, then on the last selected.
	MockRules();
	Win::Open(TEXT("test"));
	W = Scope.Window();
	const int32 Builds = W->Builds();
	// Plan 57: the 42 px went to a seventh rule row and a conditions box 10 px taller (193 css px); the box's top 32 lower. Each box is
	// placed 1 px inside its gold line (BoxRectPx), so its view is 2 px less than its css height.
	TestEqual(TEXT("seven rule rows show: the table's view is the head, 7 rows of 32"), W->GetTableBox()->ViewPx(),
		PersonalUISizes::CssPx(PersonalUITableHead::HeightCss(), 100) + 7 * 32);
	TestEqual(TEXT("the conditions box 193 high (183 before)"), W->GetConditionsBox()->ViewPx(), 191);
	TestTrue(TEXT("the conditions box 443 from the inside's top (411 before)"), W->GetPlaced().Contains(TEXT("conditions"))
		&& W->GetPlaced()[TEXT("conditions")].Min.Y == 444);
	TestEqual(TEXT("opened with rules: the first selected"), W->GetSelected(), 0);
	const TArray<FString> Texts = W->RowTexts();
	TestEqual(TEXT("eight rows"), Texts.Num(), 8);
	TestEqual(TEXT("a row's texts"), Texts.IsValidIndex(5) ? Texts[5] : FString(), FString(TEXT("[x] 6 Shirt | Class: Clothing · Coverage: Chest, Upper Arms, Lower Arms | Pack 1")));
	W->SelectRule(4, TEXT("test"));
	W = Scope.Window();
	TestEqual(TEXT("Inscribed Shield: its three condition lines"), W->LineTexts(), TArray<FString>{TEXT("Inscription matches: Inscription: Advis|Greig|Kae|Raine|Ares|Artemis|Apollo|Athena|Suit"),
		TEXT("Object Class is: Class: Armor"), TEXT("Name matches: Name: Aegis|Shield")});
	TestTrue(TEXT("its lines' pieces: the inscription in a text input, the class in a drop-down"), W->GetLinePiece(0, TEXT("text"))->GetVisibility().IsVisible()
		&& W->GetLinePiece(1, TEXT("class"))->GetVisibility().IsVisible() && !W->GetLinePiece(1, TEXT("text"))->GetVisibility().IsVisible() && !W->GetLinePiece(3, TEXT("field"))->GetVisibility().IsVisible());
	TestEqual(TEXT("the name input shows its name"), W->GetNameInput()->GetText().ToString(), FString(TEXT("Inscribed Shield")));
	TestEqual(TEXT("Backpack shows Pack 2"), W->GetPackSelect()->GetSelectedText(), FString(TEXT("Pack 2")));
	Win::Close(TEXT("test"));
	Win::Open(TEXT("test"));
	W = Scope.Window();
	TestEqual(TEXT("it opens on the rule last selected"), W->GetSelected(), 4);

	// Editing in place: a pack, a name, a field, a test, a value, a check box, Add Condition, Remove; nothing is built again.
	const int32 Rows = W->RowsMade();
	W->SetRulePack(4, TEXT("test"));
	W->SetRuleName(TEXT("Aegis"), TEXT("test"));
	W = Scope.Window();
	TestTrue(TEXT("pack and name: in the list and in the row"), Rules()[4].Pack == 4 && Rules()[4].Name == TEXT("Aegis") && W->RowTexts()[4].Contains(TEXT("Aegis")) && W->RowTexts()[4].EndsWith(TEXT("Pack 4")));
	W->SetLineField(2, EField::Coverage, TEXT("test"));
	W = Scope.Window();
	TestTrue(TEXT("a field changed: Coverage with no part checked, its boxes shown"), Rules()[4].Conditions[2].Field == EField::Coverage && Rules()[4].Conditions[2].Bits == 0
		&& W->GetLinePiece(2, TEXT("part 0"))->GetVisibility().IsVisible() && !W->GetLinePiece(2, TEXT("text"))->GetVisibility().IsVisible());
	W->SetLineBit(2, 1, true, TEXT("test"));
	W->SetLineTest(2, 1, TEXT("test"));
	TestTrue(TEXT("a box checked and the test includes"), Rules()[4].Conditions[2].Bits == 2u && Rules()[4].Conditions[2].Test == ETest::Includes);
	W->SetLineField(2, EField::Value, TEXT("test"));
	W->SetLineNumber(2, 750, TEXT("test"));
	W->SetLineTest(2, 1, TEXT("test"));
	TestTrue(TEXT("Value at most 750"), Rules()[4].Conditions[2].Number == 750 && Rules()[4].Conditions[2].Test == ETest::AtMost);
	W->SetLineField(2, EField::Material, TEXT("test"));
	W->SetLineChoice(2, 60, TEXT("test"));
	TestEqual(TEXT("Material: the 61st (Iron)"), MaterialName(Rules()[4].Conditions[2].Number), FString(TEXT("Iron")));
	W->SetLineChoice(1, 4, TEXT("test"));
	TestEqual(TEXT("Object Class: the fifth of the sort's order (Clothing)"), ClassName(Rules()[4].Conditions[1].Number), FString(TEXT("Clothing")));
	for (int32 I = 0; I < MaxConditions; ++I)
	{
		W->AddCondition(TEXT("test"));
	}
	W = Scope.Window();
	TestTrue(TEXT("Add Condition up to 8; then not available"), Rules()[4].Conditions.Num() == 8 && !W->CanAddCondition() && W->GetLinePiece(7, TEXT("field"))->GetVisibility().IsVisible());
	TestTrue(TEXT("eight lines scroll in the box: its bar"), W->GetConditionsBox()->IsNeeded() || !W->GetConditionsBox()->IsMeasured());
	W->RemoveCondition(7, TEXT("test"));
	W = Scope.Window();
	TestTrue(TEXT("Remove: seven, the eighth line hidden"), Rules()[4].Conditions.Num() == 7 && !W->GetLinePiece(7, TEXT("field"))->GetVisibility().IsVisible());
	TestTrue(TEXT("nothing built again: one build, no new rows"), W->Builds() == Builds && W->RowsMade() == Rows);

	// The buttons: New Rule after the selected one, Move Up and Move Down, Delete Rule; on and off.
	W->SelectRule(0, TEXT("test"));
	TestTrue(TEXT("the first: Move Up not available, Move Down available"), !W->CanMoveUp() && W->CanMoveDown());
	W->NewRule(TEXT("test"));
	TestTrue(TEXT("New Rule goes after the selected one and is selected"), W->GetSelected() == 1 && Rules()[1].Name == TEXT("New Rule") && Rules()[1].Pack == 0);
	W->MoveRule(-1, TEXT("test"));
	TestTrue(TEXT("Move Up: first, still selected"), W->GetSelected() == 0 && Rules()[0].Name == TEXT("New Rule"));
	W->MoveRule(1, TEXT("test"));
	W->MoveRule(1, TEXT("test"));
	TestTrue(TEXT("Move Down twice: third"), W->GetSelected() == 2 && Rules()[2].Name == TEXT("New Rule"));
	W = Scope.Window();
	TestTrue(TEXT("a new row made for the ninth rule"), W->RowsMade() == Rows + 1);
	W->GetRowCheck(2)->UpdateAllAttributes();
	W->GetRowCheck(2)->Click();
	TestFalse(TEXT("its row's box turns it off"), Rules()[2].bOn);
	W->GetRowCheck(2)->Click();
	TestTrue(TEXT("and on"), Rules()[2].bOn);
	W->DeleteRule(TEXT("test"));
	W = Scope.Window();
	TestTrue(TEXT("Delete Rule: no question, gone, the next selected"), Rules().Num() == 8 && W->GetSelected() == 2 && Rules()[2].Name == TEXT("Trade Note"));
	W->SelectRule(7, TEXT("test"));
	TestTrue(TEXT("the last: Move Down not available"), !W->CanMoveDown() && W->CanMoveUp());

	// Add Selected Item: a pack item of the character's selected in the client; its pack.
	FPersonalUIBackpackSnapshot Snap;
	Snap.bValid = true;
	Snap.PlayerGuid = 0x50000001;
	FPersonalUIBackpackPack Main;
	Main.Guid = Snap.PlayerGuid;
	Main.bMain = true;
	Main.Slots = 102;
	FPersonalUIBackpackPack Side;
	Side.Guid = 0x40000010;
	Side.Slots = 24;
	FPersonalUIBackpackItem ShirtItem;
	ShirtItem.Guid = 0x80000101;
	ShirtItem.Tip = TEXT("Shirt");
	Side.Items.Add(ShirtItem);
	Snap.Packs = {Main, Side};
	Snap.Worn.Init(FPersonalUIBackpackItem(), PersonalUIBackpack::Places().Num());
	PersonalUIBackpack::SetSnapshotForTests(&Snap);
	int32 SelectedObject = 0;
	FPersonalUIBackpackEnv Env;
	Env.SelectedObject = [&SelectedObject] { return SelectedObject; };
	PersonalUIBackpack::SetEnvForTests(&Env);
	ON_SCOPE_EXIT { PersonalUIBackpack::SetEnvForTests(nullptr); PersonalUIBackpack::SetSnapshotForTests(nullptr); };
	SetItemSourceForTests([](int32 Guid, FItem& Out) { Out = Item(Guid, TEXT("Shirt"), EPersonalObjectClass::Clothing, 0x68, 0x1A, 3, 40); return true; });
	TestFalse(TEXT("nothing selected: Add Selected Item not available"), W->CanAddSelectedItem());
	SelectedObject = 0x12345678;
	TestFalse(TEXT("an object not of the character's: not available"), W->CanAddSelectedItem());
	SelectedObject = ShirtItem.Guid;
	TestTrue(TEXT("a pack item selected: available"), W->CanAddSelectedItem());
	W->SelectRule(0, TEXT("test"));
	W->AddSelectedItem(TEXT("test"));
	TestTrue(TEXT("a new rule after the selected one, from the item, its pack Pack 1"), Rules().Num() == 9 && W->GetSelected() == 1 && Rules()[1].Name == TEXT("Shirt") && Rules()[1].Pack == 1
		&& MatchesText(Rules()[1]) == TEXT("Name: ^Shirt$ · Class: Clothing · Coverage: Chest, Upper Arms, Lower Arms · Material: Cloth"));

	// Import through the picker (the test's answer): added after the existing rules, one chat line; closed without a file: nothing.
	const FString UtlPath = FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUIAutopackImport.utl");
	FFileHelper::SaveStringToFile(Utl({TEXT("UTL"), TEXT("1"), TEXT("2"), TEXT("Spell Comp 2"), TEXT(""), TEXT("0;10;7"), TEXT("5"), TEXT("4"), TEXT("12"),
		TEXT("Cloaks"), TEXT(""), TEXT("0;10;1;7;3"), TEXT("3"), TEXT("10"), TEXT("Cloak"), TEXT("1"), TEXT("3"), TEXT("3"), TEXT("18"), TEXT("27704"), TEXT("218103849")}), *UtlPath);
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*UtlPath, false, true, true); };
	Win::SetPickerAnswerForTests(FString());
	TestTrue(TEXT("the picker closed without a file: nothing added"), Win::Import(TEXT("test")) && Rules().Num() == 9);
	Win::SetPickerAnswerForTests(UtlPath);
	TestTrue(TEXT("Import: the picker's file read"), Win::Import(TEXT("test")));
	TestTrue(TEXT("one rule added at the end, Pack 5"), Rules().Num() == 10 && Rules().Last().Name == TEXT("Spell Comp 2") && Rules().Last().Pack == 5);
	TestEqual(TEXT("the chat line"), Win::LastImportLine(), FString(TEXT("Autopack: 1 rule added, 1 skipped.")));

	// The Matches tooltip: the whole text.
	W = Scope.Window();
	TestTrue(TEXT("the Matches tooltip opens with the whole text"), W->ShowMatchesTip(6) && W->GetOpenTip() == MatchesText(Rules()[6]));

	// Enable Autopack off: the window closes; opening does nothing; on: it stays closed until opened.
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::Autopack, false, TEXT("test"));
	TestFalse(TEXT("Enable Autopack off: the window closes"), Win::IsOpen());
	Win::Toggle(TEXT("key"));
	TestFalse(TEXT("off: the key command opens nothing"), Win::IsOpen());
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::Autopack, true, TEXT("test"));
	TestFalse(TEXT("on again: still closed"), Win::IsOpen());
	Win::Toggle(TEXT("key"));
	TestTrue(TEXT("on again: the key command opens it"), Win::IsOpen());

	// The key command: in the group UI, right after Hide UI, no key in either set.
	const TArray<ACEInputBindings::FAction> Actions = PersonalNewInterfaceKeys::Actions();
	int32 HideAt = INDEX_NONE, PackAt = INDEX_NONE;
	for (int32 I = 0; I < Actions.Num(); ++I)
	{
		if (FString(Actions[I].Label) == TEXT("Hide UI")) HideAt = I;
		if (FString(Actions[I].Label) == TEXT("Autopack")) PackAt = I;
	}
	TestTrue(TEXT("Autopack follows Hide UI"), HideAt != INDEX_NONE && PackAt == HideAt + 1);
	TestTrue(TEXT("in the group UI, no key"), Actions.IsValidIndex(PackAt) && FString(Actions[PackAt].Page) == TEXT("UI") && Actions[PackAt].DefaultBindings.Num() == 0);
	return true;
}

namespace PersonalUIAutopackTests
{
	/** A pixel of a gold line (the thin line #907854, a button's or an input's gold frame and its darker lower bevel): warm, with red
	 *  over green over blue. */
	bool IsGold(FColor P)
	{
		return P.R >= 80 && P.G >= 45 && int32(P.R) - int32(P.B) >= 35 && int32(P.G) - int32(P.B) >= 10 && P.R >= P.G;
	}

	/** The scan: in the window's body, the first and last columns holding a vertical gold run of MinRun pixels, and the first and last rows
	 *  holding a horizontal one. */
	struct FScan
	{
		int32 Left = -1, Right = -1, Top = -1, Bottom = -1;
	};
	FScan ScanGold(const PersonalUIChatTests::FPicture& P, const FIntRect& Body, int32 MinRunV, int32 MinRunH)
	{
		FScan S;
		for (int32 X = Body.Min.X; X < Body.Max.X; ++X)
		{
			int32 Run = 0, Best = 0;
			for (int32 Y = Body.Min.Y; Y < Body.Max.Y; ++Y)
			{
				Run = IsGold(P.At(X, Y)) ? Run + 1 : 0;
				Best = FMath::Max(Best, Run);
			}
			if (Best >= MinRunV)
			{
				S.Left = S.Left < 0 ? X : S.Left;
				S.Right = X;
			}
		}
		for (int32 Y = Body.Min.Y; Y < Body.Max.Y; ++Y)
		{
			int32 Run = 0, Best = 0;
			for (int32 X = Body.Min.X; X < Body.Max.X; ++X)
			{
				Run = IsGold(P.At(X, Y)) ? Run + 1 : 0;
				Best = FMath::Max(Best, Run);
			}
			if (Best >= MinRunH)
			{
				S.Top = S.Top < 0 ? Y : S.Top;
				S.Bottom = Y;
			}
		}
		return S;
	}
}

// Step 10: pictures of the window as the mock-ups (A: three conditions; B: a class and body parts; C: five conditions scrolling) at
// 100%, and A at every other step; each with the alignment scan (the gold lines' first and last column and row in the body on the
// content lines, 16 inside it). The pictures go to Saved/Automation/PersonalUI/Autopack/<step>/.
// Long check fixes (plan 46, 2026-12-10): gvbz's profile (Advis Eveldan.autopack.utl, a VTank loot profile) imported in full through the
// picker (the session ended because the picker stood the game still for 75 s, not because of the file); the # column fits every number up
// to the limit at every step; Clear All asks first and clears the list, not available when it is empty.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackLongCheckTest, "ACE.Personal.UI.Autopack.LongCheck",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackLongCheckTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutopackTests;
	using namespace PersonalUIAutopack;
	namespace Win = PersonalUIAutopackWindow;
	FWindowScope Scope;
	Win::Open(TEXT("test"));
	const TSharedPtr<SPersonalUIAutopackWindow> W = Scope.Window();
	if (!TestTrue(TEXT("the window"), W.IsValid()))
	{
		return false;
	}
	// Clear All: the same button as Autopack, 12 css px to its left; not available with no rule.
	const TSharedPtr<SPersonalUIButton> Clear = W->GetButton(TEXT("Clear All")), Run = W->GetButton(TEXT("Autopack"));
	if (TestTrue(TEXT("Clear All and Autopack"), Clear.IsValid() && Run.IsValid()))
	{
		const FIntRect A = W->GetPlaced().FindRef(TEXT("button Clear All")), B = W->GetPlaced().FindRef(TEXT("button Autopack"));
		TestTrue(FString::Printf(TEXT("Clear All as wide as Autopack (%d, %d), on its row, %d px to its left (12)"), A.Width(), B.Width(), B.Min.X - A.Max.X),
			A.Width() == B.Width() && A.Min.Y == B.Min.Y && B.Min.X - A.Max.X == 12);
	}
	TestFalse(TEXT("an empty list: Clear All not available"), Win::CanClearAll());
	// The profile, through the picker.
	const FString Profile = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../Personal/Logs/LongCheckFixes/Advis Eveldan.autopack.utl"));
	if (FPaths::FileExists(Profile))
	{
		Win::SetPickerAnswerForTests(Profile);
		TestTrue(TEXT("Import: the profile read"), Win::Import(TEXT("test")));
		TestEqual(TEXT("its 170 rules added (its 27 header rows are not rules)"), Rules().Num(), 170);
		TestEqual(TEXT("the chat line"), Win::LastImportLine(), FString(TEXT("Autopack: 170 rules added, 0 skipped.")));
		TestTrue(TEXT("the picker is closed again (Import available)"), W->CanImport());
	}
	else
	{
		AddWarning(FString::Printf(TEXT("the profile is not on this computer (%s): its import not checked"), *Profile));
		for (int32 I = 0; I < 120; ++I)
		{
			NewRule(INDEX_NONE, TEXT("test"));
		}
	}
	// The # column: every number up to the limit fits at every step.
	const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Body());
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		int32 Widest = 0;
		for (int32 N = 1; N <= MaxRules; ++N)
		{
			Widest = FMath::Max(Widest, PersonalUIFonts::WidthPx(FString::FromInt(N), PersonalUIFonts::Body(), Step));
		}
		TestTrue(FString::Printf(TEXT("%d%%: the # cell (%d px) fits every number to %d (widest %d px)"), Step, Win::NumberRoomPx(Step), MaxRules, Widest), Widest <= Win::NumberRoomPx(Step));
	}
	// Clear All: Cancel keeps every rule; Clear All removes them.
	TestTrue(TEXT("rules: Clear All available"), Win::CanClearAll());
	const int32 Before = Rules().Num();
	Win::SetQuestionAnswerForTests(false);
	Win::AskClearAll(TEXT("test"));
	TestTrue(TEXT("the question: Clear all rules?"), Win::LastQuestionForTests() == TEXT("Clear all rules?"));
	TestEqual(TEXT("Cancel: every rule kept"), Rules().Num(), Before);
	Win::SetQuestionAnswerForTests(true);
	Win::AskClearAll(TEXT("test"));
	TestEqual(TEXT("Clear All: the list empty"), Rules().Num(), 0);
	TestFalse(TEXT("then not available"), Win::CanClearAll());
	return true;
}

// Long check fixes (plan 46, after section 74): the Clear All question's open mark is cleared however its window closes (Clear All,
// Cancel, Escape, Close, without an answer, the Autopack window closed, a logout); after each, Clear All asks again. The question is the
// real window, on a layer of the test's own.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackClearAllCloseTest, "ACE.Personal.UI.Autopack.ClearAllClose",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackClearAllCloseTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutopackTests;
	using namespace PersonalUIAutopack;
	namespace Win = PersonalUIAutopackWindow;
	FWindowScope Scope;
	TSharedPtr<SConstraintCanvas> Layer = SNew(SConstraintCanvas);
	PersonalUIQuestion::SetLayerForTests(Layer);
	ON_SCOPE_EXIT
	{
		PersonalUIQuestion::Close();
		PersonalUIQuestion::SetLayerForTests(nullptr);
	};
	Win::Open(TEXT("test"));
	Win::SetQuestionAnswerForTests(TOptional<bool>());
	auto Fill = [] { while (Rules().Num() < 3) { NewRule(INDEX_NONE, TEXT("test")); } };
	// Opens the question; true when it is the one shown and Clear All is not available meanwhile.
	auto Ask = [this](const FString& Way)
	{
		const bool bAsked = Win::AskClearAll(TEXT("test"));
		const TSharedPtr<SPersonalUIConfirm> Q = PersonalUIQuestion::Current();
		return TestTrue(FString::Printf(TEXT("%s: Clear All asks (Clear all rules?), not available while it is open"), *Way),
			bAsked && Q && Q->GetForm().Text == Win::ClearAllQuestion && Win::IsClearAllAsked() && !Win::CanClearAll());
	};
	auto Closed = [this, &Fill](const FString& Way, int32 RulesAfter)
	{
		TestFalse(FString::Printf(TEXT("%s: the question's open mark cleared"), *Way), Win::IsClearAllAsked());
		TestEqual(FString::Printf(TEXT("%s: rules after"), *Way), Rules().Num(), RulesAfter);
		Fill();
		TestTrue(FString::Printf(TEXT("%s: Clear All available again"), *Way), Win::CanClearAll());
	};
	Fill();
	struct FWay
	{
		const TCHAR* Name;
		TFunction<void()> Close;
		bool bClears;
	};
	const TArray<FWay> Ways = {
		{TEXT("Clear All"), [] { PersonalUIQuestion::Current()->Answer(TEXT("Clear All")); }, true},
		{TEXT("Cancel"), [] { PersonalUIQuestion::Current()->Answer(TEXT("Cancel")); }, false},
		{TEXT("Escape"), [] { FPersonalNewInterface::HandleEscape(false); }, false},
		{TEXT("Close"), [] { PersonalUIQuestion::Current()->AnswerClose(); }, false},
		{TEXT("closed without an answer (another question in its place)"), [] { PersonalUIQuestion::Close(); }, false},
		{TEXT("the Autopack window closed"), [] { Win::Close(TEXT("Close")); }, false},
	};
	for (const FWay& Way : Ways)
	{
		if (!Win::IsOpen())
		{
			Win::Open(TEXT("test"));
		}
		if (!Ask(Way.Name))
		{
			return false;
		}
		Way.Close();
		Closed(Way.Name, Way.bClears ? 0 : 3);
		TestTrue(FString::Printf(TEXT("%s: then the question asks again"), Way.Name), Ask(FString(Way.Name) + TEXT(" (again)")));
		PersonalUIQuestion::Current()->Answer(TEXT("Cancel"));
		Closed(FString(Way.Name) + TEXT(" (again, Cancel)"), 3);
	}
	// A logout: the layer goes away with the question unanswered.
	if (Ask(TEXT("logout")))
	{
		Layer.Reset();
		TestFalse(TEXT("logout: the question's layer gone"), PersonalUIQuestion::IsOpen());
		Closed(TEXT("logout"), 3);
		Layer = SNew(SConstraintCanvas);
		PersonalUIQuestion::SetLayerForTests(Layer);
		TestTrue(TEXT("after a logout the question asks again"), Ask(TEXT("logout (again)")));
		PersonalUIQuestion::Current()->Answer(TEXT("Cancel"));
		Closed(TEXT("logout (again, Cancel)"), 3);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackPicturesTest, "ACE.Personal.UI.Autopack.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutopackTests;
	namespace Win = PersonalUIAutopackWindow;
	namespace Pic = PersonalUIChatTests;
	if (GUsingNullRHI || !FApp::CanEverRender())
	{
		AddInfo(TEXT("No renderer (-nullrhi): pictures skipped."));
		return true;
	}
	const FString Out = Pic::PictureDir() / TEXT("Autopack");
	TArray<FString> Summary;
	Summary.Add(TEXT("Picture | step | the gold lines' first and last column and row in the body (expected) | what it shows"));
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		const FString At = FString::Printf(TEXT("%d%%"), Step);
		FWindowScope Scope(Step);
		FPersonalUIDesk& D = PersonalUIWindows::Desk();
		const FIntPoint Screen(Pic::Css(1000.f, Step), Pic::Css(760.f, Step));
		D.SetScreen(Screen, Step);
		MockRules();
		const TSharedRef<SWidget> Root = SNew(SOverlay)
			+ SOverlay::Slot()[SNew(Pic::SBackdrop)]
			+ SOverlay::Slot()[Pic::DeskRoot()];
		Win::Open(TEXT("picture"));
		D.MoveTo(Win::WindowId, FIntPoint(Pic::Css(40.f, Step), Pic::Css(40.f, Step)));
		const TSharedPtr<SPersonalUIAutopackWindow> W = Scope.Window();
		if (!TestTrue(At + TEXT(": the window"), W.IsValid()))
		{
			continue;
		}
		const int32 Frame = PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step);
		TestEqual(At + TEXT(": its size, the inside and the thin frame in whole pixels"), D.Rect(Win::WindowId).Size(),
			FIntPoint(Pic::Css(874.f, Step) + 2 * Frame, Pic::Css(692.f, Step) + 2 * Frame));
		struct FShot
		{
			const TCHAR* Name;
			int32 Rule;
			const TCHAR* What;
		};
		TArray<FShot> Shots = {{TEXT("Autopack_Window_A"), 4, TEXT("three conditions (Inscribed Shield), the table scrolled to it")}};
		if (Step == 100)
		{
			Shots.Add({TEXT("Autopack_Window_B"), 5, TEXT("a class and body parts (Shirt)")});
			Shots.Add({TEXT("Autopack_Window_C"), 6, TEXT("five conditions scrolling (Leggings)")});
		}
		for (const FShot& Shot : Shots)
		{
			W->SelectRule(Shot.Rule, TEXT("picture"));
			Scope.Window();
			Pic::Render(Root, Screen);
			const FIntRect R = D.Rect(Win::WindowId);
			const Pic::FPicture Picture = Pic::Crop(Pic::Render(Root, Screen), R);
			Pic::SavePng(Out / FString::Printf(TEXT("%d/%s.png"), Step, Shot.Name), Picture);
			// The body: inside the frame, under the tab row.
			// The body: inside the frame (and its inner edge, 4 css px), under the tab row.
			const int32 In = Frame + Pic::Css(4.f, Step);
			// Plan 46: the tab row as the main menu window's (its tabs 8 css px down, the row SectionRowPx high).
			const FIntRect Body(In, Frame + PersonalUIMenu::SectionRowPx(Step) + 2, R.Width() - In, R.Height() - In);
			const FScan S = ScanGold(Picture, Body, Pic::Css(24.f, Step), Pic::Css(60.f, Step));
			const int32 EL = Frame + Pic::Css(16.f, Step), ER = Frame + Pic::Css(858.f, Step) - 1, ET = Frame + Pic::Css(52.f, Step), EB = Frame + Pic::Css(676.f, Step) - 1;
			const FString Scan = FString::Printf(TEXT("columns %d and %d (%d and %d), rows %d and %d (%d and %d)"), S.Left, S.Right, EL, ER, S.Top, S.Bottom, ET, EB);
			// Exact at 100%; at the other steps the numbers are reported (the buttons' and drop-downs' own art rounds by a pixel there).
			const bool bOn = S.Left == EL && S.Right == ER && S.Top == ET && S.Bottom == EB;
			if (Step == 100)
			{
				TestTrue(FString::Printf(TEXT("%s %s: every edge on the content lines: %s"), *At, Shot.Name, *Scan), bOn);
			}
			else
			{
				AddInfo(FString::Printf(TEXT("%s %s: %s%s"), *At, Shot.Name, *Scan, bOn ? TEXT(", on the lines") : TEXT(", off by the numbers shown")));
				TestTrue(FString::Printf(TEXT("%s %s: within 2 px of the content lines: %s"), *At, Shot.Name, *Scan), FMath::Abs(S.Left - EL) <= 2 && FMath::Abs(S.Right - ER) <= 2
					&& FMath::Abs(S.Top - ET) <= 2 && FMath::Abs(S.Bottom - EB) <= 2);
			}
			Summary.Add(FString::Printf(TEXT("%s | %d | %s | %s"), Shot.Name, Step, *Scan, Shot.What));
		}
	}
	FFileHelper::SaveStringArrayToFile(Summary, *(Out / TEXT("Summary.txt")));
	AddInfo(FString::Printf(TEXT("Autopack pictures in %s: %s"), *Out, *FString::Join(Summary, TEXT(" || "))));
	return true;
}

namespace PersonalUIAutopackTests
{
	/** A made-up inventory: the main pack (5 items), Pack 1 (3 slots, 2 items), a focus, Pack 2 (1 item), Pack 3 (empty). */
	struct FRunWorld
	{
		static constexpr int32 Player = 0x50000001;
		static constexpr int32 Side1 = 0x40000011, Focus = 0x40000012, Side2 = 0x40000013, Side3 = 0x40000014;
		FPersonalUIBackpackSnapshot Snap;
		TMap<int32, PersonalUIAutopack::FItem> Items;

		FRunWorld()
		{
			using E = EPersonalObjectClass;
			Snap.bValid = true;
			Snap.PlayerGuid = Player;
			Snap.Worn.Init(FPersonalUIBackpackItem(), PersonalUIBackpack::Places().Num());
			const auto Pack = [this](int32 Guid, bool bMain, bool bFocus, int32 Slots)
			{
				FPersonalUIBackpackPack P;
				P.Guid = Guid;
				P.bMain = bMain;
				P.bFocus = bFocus;
				P.Slots = Slots;
				Snap.Packs.Add(P);
			};
			Pack(Player, true, false, 102);
			Pack(Side1, false, false, 3);
			Pack(Focus, false, true, 0);
			Pack(Side2, false, false, 24);
			Pack(Side3, false, false, 24);
			Put(0, Item(1, TEXT("Shirt"), E::Clothing, 0x68));
			Put(0, Item(2, TEXT("Ring"), E::Jewelry, 0, 0xC0000));
			Put(0, Item(3, TEXT("Long Sword"), E::MeleeWeapon, 0, 0x100000));
			Put(0, Item(4, TEXT("Prismatic Taper"), E::SpellComponent));
			Put(0, Item(5, TEXT("Scroll of Blades"), E::Scroll));
			Put(1, Item(11, TEXT("Agate"), E::Gem));
			Put(1, Item(12, TEXT("Tunic"), E::Clothing, 0x68));
			Put(3, Item(21, TEXT("Gold Ring"), E::Jewelry, 0, 0xC0000));
		}
		void Put(int32 PackIndex, const PersonalUIAutopack::FItem& I)
		{
			FPersonalUIBackpackItem B;
			B.Guid = I.Guid;
			B.Tip = I.Name;
			Snap.Packs[PackIndex].Items.Add(B);
			Items.Add(I.Guid, I);
		}
		/** Every step as the server would do it: the item leaves its pack and goes to the end of the other. */
		void Apply(const TArray<PersonalUIBackpack::FStep>& Steps)
		{
			for (const PersonalUIBackpack::FStep& S : Steps)
			{
				FPersonalUIBackpackItem Moved;
				for (FPersonalUIBackpackPack& P : Snap.Packs)
				{
					const int32 At = P.Items.IndexOfByPredicate([&S](const FPersonalUIBackpackItem& X) { return X.Guid == S.Item; });
					if (At != INDEX_NONE)
					{
						Moved = P.Items[At];
						P.Items.RemoveAt(At);
					}
				}
				for (FPersonalUIBackpackPack& P : Snap.Packs)
				{
					if (P.Guid == S.Target)
					{
						P.Items.Add(Moved);
					}
				}
			}
		}
		TFunction<bool(int32, PersonalUIAutopack::FItem&)> Source() const
		{
			const TMap<int32, PersonalUIAutopack::FItem> Copy = Items;
			return [Copy](int32 Guid, PersonalUIAutopack::FItem& Out) { const PersonalUIAutopack::FItem* I = Copy.Find(Guid); if (I) Out = *I; return I != nullptr; };
		}
	};

	TArray<PersonalUIAutopack::FRule> RunRules()
	{
		using namespace PersonalUIAutopack;
		using E = EPersonalObjectClass;
		const auto Rule = [](const TCHAR* Name, int32 Pack, E Class, bool bOn = true)
		{
			FRule R;
			R.Name = Name;
			R.Pack = Pack;
			R.bOn = bOn;
			R.Conditions = {Cond(EField::ObjectClass, ETest::Is, FString(), int32(Class))};
			return R;
		};
		return {Rule(TEXT("Clothing"), 1, E::Clothing), Rule(TEXT("Jewelry"), 3, E::Jewelry), Rule(TEXT("Weapons"), 3, E::MeleeWeapon), Rule(TEXT("Comps"), 5, E::SpellComponent),
			Rule(TEXT("Scrolls"), 3, E::Scroll, false), Rule(TEXT("Gems"), 0, E::Gem)};
	}

	FString StepText(const TArray<PersonalUIBackpack::FStep>& Steps)
	{
		TArray<FString> Out;
		for (const PersonalUIBackpack::FStep& S : Steps)
		{
			Out.Add(FString::Printf(TEXT("%d>%08X@%d"), S.Item, uint32(S.Target), S.Placement));
		}
		return FString::Join(Out, TEXT(" "));
	}
}

// Step 9: the run's plan: each item to the first matching rule's pack when that is another; protected items and a protected pack's items
// stay; a pack that does not exist or is full leaves the item; a rule that is off is passed over; foci are not counted as packs and not
// looked into; worn items stay; a second run moves nothing. Then a real start through the Backpack's queue (one series, Moving Items),
// not available while it runs or with no rule on, Escape (Stop) during a run, and Enable Autopack off ending a run.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIAutopackRunTest, "ACE.Personal.UI.Autopack.Run",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIAutopackRunTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIAutopackTests;
	using namespace PersonalUIAutopack;
	using PersonalUIBackpack::FStep;
	FRunWorld World;
	PersonalUIBackpack::FOpenPacks State;
	State.SetCharacter(PersonalUIBackpack::FOpenPacks::Key(TEXT("test"), TEXT("autopack")));
	State.SetItemProtected(3, true);
	State.SetPackProtected(FRunWorld::Side2, true);
	const TArray<FRule> Rules = RunRules();
	TestEqual(TEXT("Pack 1, 2, 3: the side packs in the column, the focus not counted; Pack 4: none"), FString::Printf(TEXT("%08X %08X %08X %d"), uint32(PackGuid(World.Snap, 1)),
		uint32(PackGuid(World.Snap, 2)), uint32(PackGuid(World.Snap, 3)), PackGuid(World.Snap, 4)), FString::Printf(TEXT("%08X %08X %08X 0"), uint32(FRunWorld::Side1), uint32(FRunWorld::Side2), uint32(FRunWorld::Side3)));
	const TFunction<bool(int32, FItem&)> Source = World.Source();
	FRunPlan P = PlanRun(World.Snap, State, Rules, [&Source](int32 G, FItem& O) { return Source(G, O); });
	TestEqual(TEXT("the moves: the shirt to Pack 1 (its last room), the ring to Pack 3, the agate to the main pack"), StepText(P.Plan.Steps),
		FString::Printf(TEXT("1>%08X@2 2>%08X@0 11>%08X@3"), uint32(FRunWorld::Side1), uint32(FRunWorld::Side3), uint32(FRunWorld::Player)));
	TestTrue(TEXT("left: the protected sword and the protected pack's ring (2), the spell component (Pack 5 does not exist), the scroll (its rule off)"),
		P.Protected == 2 && P.NoPack == 1 && P.Full == 0);
	TestEqual(TEXT("the items looked at: the main pack's and the side packs' (8), no worn item, the focus not looked into"), P.Items, 8);
	TestEqual(TEXT("one series of moves"), P.Plan.Series, PersonalUIBackpack::ESeries::Move);
	// A full pack.
	FRunWorld Full;
	Full.Snap.Packs[1].Slots = 2;
	P = PlanRun(Full.Snap, State, Rules, [&Source](int32 G, FItem& O) { return Source(G, O); });
	TestTrue(TEXT("Pack 1 full: the shirt stays; the others move"), P.Full == 1 && StepText(P.Plan.Steps) == FString::Printf(TEXT("2>%08X@0 11>%08X@4"), uint32(FRunWorld::Side3), uint32(FRunWorld::Player)));
	// A second run after the first moves nothing.
	P = PlanRun(World.Snap, State, Rules, [&Source](int32 G, FItem& O) { return Source(G, O); });
	World.Apply(P.Plan.Steps);
	const FRunPlan Second = PlanRun(World.Snap, State, Rules, [&Source](int32 G, FItem& O) { return Source(G, O); });
	TestEqual(TEXT("a second run: nothing to move"), Second.Plan.Steps.Num(), 0);
	// No rule on: nothing.
	TArray<FRule> Off = Rules;
	for (FRule& R : Off)
	{
		R.bOn = false;
	}
	TestEqual(TEXT("no rule on: nothing"), PlanRun(FRunWorld().Snap, State, Off, [&Source](int32 G, FItem& O) { return Source(G, O); }).Plan.Steps.Num(), 0);

	// The real start, through the Backpack's queue with a made-up server (no protection in the game's own state here).
	FRunWorld Live;
	PersonalUIFeatures::ResetForTests(true);
	ResetForTests();
	SetItemSourceForTests(Live.Source());
	AppendRules(Rules, TEXT("test"));
	TArray<FStep> Sent;
	bool bHold = false;
	double Now = 100.0;
	FPersonalUIBackpackEnv Env;
	Env.Now = [&Now] { return Now; };
	Env.Sink.CanSend = [](const FStep&) { return true; };
	Env.Sink.Send = [&Sent](const FStep& S) { Sent.Add(S); };
	Env.Sink.Poll = [&bHold](const FStep&) { return bHold ? PersonalUIBackpack::EStepState::Pending : PersonalUIBackpack::EStepState::Done; };
	Env.Sink.Chat = [](const FString&) {};
	PersonalUIBackpack::SetSnapshotForTests(&Live.Snap);
	PersonalUIBackpack::SetEnvForTests(&Env);
	ON_SCOPE_EXIT
	{
		PersonalUIBackpack::SetEnvForTests(nullptr);
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		SetItemSourceForTests(nullptr);
		ResetForTests();
		PersonalUIFeatures::ResetForTests(false);
	};
	const auto RunOut = [&]
	{
		for (int32 I = 0; I < 40 && PersonalUIBackpack::IsBusy(); ++I)
		{
			Now += 0.1;
			PersonalUIBackpack::TickActions();
		}
	};
	TestTrue(TEXT("available: rules on, no series"), PersonalUIAutopackRun::CanStart());
	bHold = true;
	TestTrue(TEXT("Autopack starts one series"), PersonalUIAutopackRun::Start(TEXT("test")) && PersonalUIAutopackRun::IsRunning());
	PersonalUIBackpack::TickActions();
	TestFalse(TEXT("not available while it runs"), PersonalUIAutopackRun::CanStart());
	TestEqual(TEXT("its progress text (no protection in the game's own state here: five moves)"), PersonalUIBackpack::Queue().GetProgressText(), FString(TEXT("Moving Items: 1 of 5")));
	PersonalUIAutopackRun::Stop(TEXT("Escape"));
	TestTrue(TEXT("Escape: it ends after the step in progress"), PersonalUIBackpack::Queue().IsStopping());
	bHold = false;
	RunOut();
	TestTrue(TEXT("stopped after the first step"), !PersonalUIAutopackRun::IsRunning() && Sent.Num() == 1);
	// A whole run, then Enable Autopack off during a run.
	Sent.Reset();
	TestTrue(TEXT("a second start"), PersonalUIAutopackRun::Start(TEXT("test")));
	RunOut();
	TestEqual(TEXT("the whole run: five moves (the made-up server moves nothing, so the plan is the same)"), Sent.Num(), 5);
	Sent.Reset();
	bHold = true;
	PersonalUIAutopackRun::Start(TEXT("test"));
	PersonalUIBackpack::TickActions();
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::Autopack, false, TEXT("test"));
	TestTrue(TEXT("Enable Autopack off: the run ends as by Escape"), PersonalUIBackpack::Queue().IsStopping());
	bHold = false;
	RunOut();
	TestTrue(TEXT("ended after the step in progress; no start while off"), Sent.Num() == 1 && !PersonalUIAutopackRun::CanStart() && !PersonalUIAutopackRun::Start(TEXT("test")));
	PersonalUIFeatures::SetOn(PersonalUIFeatures::EFeature::Autopack, true, TEXT("test"));
	for (int32 I = 0; I < Rules.Num(); ++I)
	{
		SetRuleOn(I, false, TEXT("test"));
	}
	TestFalse(TEXT("no rule on: not available"), PersonalUIAutopackRun::CanStart());
	return true;
}
#endif
