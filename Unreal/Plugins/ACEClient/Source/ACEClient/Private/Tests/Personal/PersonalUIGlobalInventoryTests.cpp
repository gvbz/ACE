#if WITH_DEV_AUTOMATION_TESTS
// New interface, Global Inventory (2026-12-09): the plugin's rules on made-up items of the store's format, the filter, the sort,
// the export, the store's new fields, the two options and the storage pace, with no client. The expected texts were worked out by reading
// the Global Inventory plugin 1.6.2's main.lua for the same items (line numbers in the comments).
#include "Misc/AutomationTest.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Personal/UI/PersonalUIGlobalInventoryRules.h"
#include "Personal/UI/PersonalUIItemDbQueue.h"
#include "Personal/UI/PersonalUIItemDbStore.h"
#include "ACETypes.h"

namespace PersonalUIGlobalInventoryTests
{
	using namespace PersonalUIGlobalInventoryRules;
	using PersonalUIItemDb::FDetails;
	using PersonalUIItemDb::EPlace;

	struct FMade
	{
		FItem Item;
		TSharedPtr<FDetails> D;
		FMade& Int(uint32 K, int32 V) { Need(); D->Ints.Add(K, V); return *this; }
		FMade& Float(uint32 K, double V) { Need(); D->Floats.Add(K, V); return *this; }
		FMade& Str(uint32 K, const TCHAR* V) { Need(); D->Strings.Add(K, V); return *this; }
		FMade& Spell(int32 Id, const TCHAR* Name) { Need(); D->Spells.Add(Id); D->SpellNames.Add(Name); return *this; }
		void Need() { if (!D) { D = MakeShared<FDetails>(); } }
		const FItem& Done() { Item.Details = D; return Item; }
	};

	FMade Make(int32 Guid, const TCHAR* Name, int32 Class)
	{
		FMade M;
		M.Item.Guid = Guid;
		M.Item.Name = Name;
		M.Item.Class = Class;
		M.Item.Icon = 0x06001234;
		return M;
	}

	FRow RowOf(const FItem& It, const TCHAR* Character = TEXT("+Gvbz"), const TCHAR* Storage = TEXT(""))
	{
		FRow R;
		BuildRow(It, Character, Storage, R);
		return R;
	}

	/** A heavy weapon (main.lua 713 to 870 and 873). */
	FItem Weapon()
	{
		FMade M = Make(0x101, TEXT("Iron Tachi"), OC::MeleeWeapon);
		M.Item.Material = 61;
		M.Int(159, 44).Int(160, 400).Int(158, 2).Int(353, 2).Int(179, 1).Int(105, 8).Int(171, 3).Int(166, 3).Int(47, 1)
			.Int(218103841u, 1).Int(218103842u, 75).Int(131, 61).Int(19, 12000).Int(5, 400)
			.Float(167772172u, 1.18).Float(29, 1.20).Float(167772171u, 0.5)
			.Spell(6089, TEXT("Legendary Blood Thirst")).Spell(4666, TEXT("Epic Heart Seeker"));
		return M.Done();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventoryRulesTest, "ACE.Personal.UI.GlobalInventory.Rules",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventoryRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIGlobalInventoryTests;

	// A weapon: Heavy Slash, CS, OD +14 (75 and Legendary Blood Thirst's 10 over the table's 71), attack 18% and Epic Heart Seeker's 7%.
	{
		const FRow R = RowOf(Weapon());
		TestEqual(TEXT("weapon: category"), R.Cat, TCHAR('W'));
		TestEqual(TEXT("weapon: name"), R.Name, FString(TEXT("Iron Tachi")));
		TestEqual(TEXT("weapon: Type"), R.Type, FString(TEXT("Heavy Slash")));
		TestEqual(TEXT("weapon: Effect"), R.Effect, FString(TEXT("CS")));
		TestEqual(TEXT("weapon: Info"), R.Info, FString(TEXT("OD +14 | 25% | 20% | w8")));
		TestEqual(TEXT("weapon: Details"), R.Details, FString(TEXT("Drudge Slayer, Legendary Blood Thirst, Epic Heart Seeker, Heavy Weapons 400, Tinks 3")));
		TestEqual(TEXT("weapon: description"), R.DescriptionText,
			FString(TEXT("Iron Tachi, Sword, CS, Tinks 3, 37.50-75, +18%a, 20%md, Legendary Blood Thirst, Epic Heart Seeker, Heavy Weapons 400, Craft 8, Value 12,000, BU 400")));
		TestEqual(TEXT("weapon: tags"), R.Tags, FString(TEXT("|wt:HW|el:Slash|")));
		TestFalse(TEXT("weapon: one legendary of the four is not a double"), R.bDouble);
		TestTrue(TEXT("weapon: Info's numbers"), R.OD == 14 && R.Attack == 25 && R.Melee == 20 && R.Work == 8);
		FItem Worn = Weapon();
		Worn.Place = EPlace::Worn;
		TestEqual(TEXT("worn weapon: no OD (its values carry the buffs)"), RowOf(Worn).Info, FString(TEXT("25% | 20% | w8")));
		FMade Two = Make(0x102, TEXT("Iron Tachi"), OC::MeleeWeapon);
		Two.Int(218103842u, 70).Int(159, 44).Int(353, 2).Spell(6089, TEXT("Legendary Blood Thirst")).Spell(6091, TEXT("Legendary Defender"));
		TestTrue(TEXT("weapon: two legendaries of the four is a double"), RowOf(Two.Done()).bDouble);
	}
	// An armor piece (Adept, CD 2, CDR 1).
	{
		FMade M = Make(0x201, TEXT("Celdon Breastplate"), OC::Armor);
		M.Item.ValidSlots = 0x200;
		M.Int(265, 14).Int(28, 600).Int(374, 2).Int(375, 1).Int(19, 5000).Int(5, 700)
			.Spell(6107, TEXT("Legendary Strength")).Spell(4696, TEXT("Epic Invulnerability")).Spell(2571, TEXT("Major Armor"));
		const FRow R = RowOf(M.Done());
		TestEqual(TEXT("armor: category"), R.Cat, TCHAR('A'));
		TestEqual(TEXT("armor: Type"), R.Type, FString(TEXT("Chest")));
		TestEqual(TEXT("armor: Effect"), R.Effect, FString(TEXT("Adept")));
		TestEqual(TEXT("armor: Info"), R.Info, FString(TEXT("CD2 CDR1")));
		TestEqual(TEXT("armor: Details"), R.Details, FString(TEXT("Legendary Strength, Epic Invulnerability, Major Armor")));
		TestEqual(TEXT("armor: description"), R.DescriptionText,
			FString(TEXT("Celdon Breastplate, Adept's Set, [CD2 CDR1], AL 600, Legendary Strength, Epic Invulnerability, Major Armor, Value 5,000, BU 700")));
		TestEqual(TEXT("armor: tags"), R.Tags, FString(TEXT("|as:Chest|st:Adept|")));
		TestFalse(TEXT("armor: one legendary is not a double"), R.bDouble);
	}
	// Jewelry.
	{
		FMade M = Make(0x301, TEXT("Gold Ring"), OC::Jewelry);
		M.Item.Material = 60;
		M.Item.ValidSlots = 0xC0000;
		M.Int(131, 60).Int(370, 2).Spell(6105, TEXT("Legendary Focus"));
		const FRow R = RowOf(M.Done());
		TestTrue(TEXT("jewelry: J, Ring, no set, D2, Legendary Focus"), R.Cat == 'J' && R.Type == TEXT("Ring") && R.Effect.IsEmpty() && R.Info == TEXT("D2") && R.Details == TEXT("Legendary Focus"));
		TestEqual(TEXT("jewelry: tags"), R.Tags, FString(TEXT("|ji:Not Imbued|js:Ring|")));
	}
	// A cloak (level 3, Hearty, Cloaked in Skill).
	{
		FMade M = Make(0x401, TEXT("Cloak"), OC::Clothing);
		M.Item.ValidSlots = 0x8000000;
		M.Item.Overlay = 0x06000000 + 27702;
		M.Int(265, 19).Int(374, 1).Int(369, 180).Spell(5753, TEXT("Cloaked in Skill"));
		const FRow R = RowOf(M.Done());
		TestTrue(TEXT("cloak: K, Cloak, CiS, CD1"), R.Cat == 'K' && R.Type == TEXT("Cloak") && R.Effect == TEXT("CiS") && R.Info == TEXT("CD1"));
		TestEqual(TEXT("cloak: Details (Wield Lvl left off)"), R.Details, FString(TEXT("Level 3, Hearty Set")));
		TestEqual(TEXT("cloak: tags"), R.Tags, FString(TEXT("|kl:3|kp:CiS|")));
	}
	// Aetheria.
	{
		FMade M = Make(0x501, TEXT("Aetheria"), OC::Misc);
		M.Item.ValidSlots = 0x20000000;
		M.Item.Overlay = 0x06000000 + 27704;
		M.Int(265, 36).Int(370, 3).Spell(5900, TEXT("Surge of Festering"));
		const FRow R = RowOf(M.Done());
		TestTrue(TEXT("aetheria: E, Aetheria Yellow, D3"), R.Cat == 'E' && R.Type == TEXT("Aetheria Yellow") && R.Effect.IsEmpty() && R.Info == TEXT("D3"));
		TestEqual(TEXT("aetheria: Details"), R.Details, FString(TEXT("Level 5, Destruction, Festering")));
		TestEqual(TEXT("aetheria: tags"), R.Tags, FString(TEXT("|al:5|ac:Yellow|ag:Destruction|au:Festering|")));
	}
	// Salvage: listed with no appraisal (main.lua 310).
	{
		FMade M = Make(0x601, TEXT("Steel Salvage"), OC::Salvage);
		M.Item.Material = 64;
		M.Item.Stack = 100;
		M.Item.Workmanship = 8.5;
		const FRow R = RowOf(M.Item);
		TestFalse(TEXT("salvage: not a stub"), R.bStub);
		TestTrue(TEXT("salvage: V, Salvage, Armor Tink, Work 8.50"), R.Cat == 'V' && R.Type == TEXT("Salvage") && R.Effect == TEXT("Armor Tink") && R.Info == TEXT("Work 8.50"));
		TestEqual(TEXT("salvage: name with the stack"), R.Name, FString(TEXT("Steel Salvage (100)")));
		TestEqual(TEXT("salvage: Details"), R.Details, FString(TEXT("Increases Armor's Armor Level by +20")));
		TestEqual(TEXT("salvage: description"), R.DescriptionText, FString(TEXT("Steel Salvage, Work 8.50")));
		TestEqual(TEXT("salvage: tags"), R.Tags, FString(TEXT("|sv:Steel|")));
		TestTrue(TEXT("salvage: Info sorts by work x 100"), R.Work == 850 && R.OD == 850);
	}
	// A summon.
	{
		FMade M = Make(0x701, TEXT("Moar Essence"), OC::Misc);
		M.Item.MaxStructure = 50;
		M.Int(370, 10).Int(372, 5).Int(374, 10).Int(371, 5).Int(369, 180);
		const FRow R = RowOf(M.Done());
		TestTrue(TEXT("summon: S, Naturalist"), R.Cat == 'S' && R.Type == TEXT("Naturalist"));
		TestEqual(TEXT("summon: Info"), R.Info, FString(TEXT("DMG 30% | DEF 18%")));
		TestEqual(TEXT("summon: Details"), R.Details, FString(TEXT("Wield Lvl 180")));
		TestEqual(TEXT("summon: tags"), R.Tags, FString(TEXT("|sm:Naturalist|")));
	}
	// Clothing: a shirt of full coverage.
	{
		FMade M = Make(0x801, TEXT("Shirt"), OC::Clothing);
		M.Item.ValidSlots = 0x02;
		M.Item.Coverage = 0x08 | 0x20 | 0x40;
		const FRow R = RowOf(M.Done());
		TestTrue(TEXT("clothing: C, Shirt"), R.Cat == 'C' && R.Type == TEXT("Shirt"));
		TestEqual(TEXT("clothing: tags"), R.Tags, FString(TEXT("|cl:Shirt|cv:Full coverage|")));
	}
	// An item without details: a stub in the not-available ink.
	{
		FMade M = Make(0x901, TEXT("Scalemail Hauberk"), OC::Armor);
		M.Item.ValidSlots = 0x600;
		const FRow R = RowOf(M.Item);
		TestTrue(TEXT("no details: a stub"), R.bStub);
		TestTrue(TEXT("no details: name and Type only"), R.Name == TEXT("Scalemail Hauberk") && R.Type == TEXT("Chest Abdomen") && R.Effect.IsEmpty() && R.Info.IsEmpty() && R.Details.IsEmpty());
		TestEqual(TEXT("no details: description"), R.DescriptionText, FString(TEXT("Scalemail Hauberk (details unavailable)")));
		TestEqual(TEXT("no details: tags (no set without details)"), R.Tags, FString(TEXT("|as:Chest|as:Abdomen|")));
	}
	// Not listed: a pack, stackable ammunition, a Misc item without details.
	{
		FRow R;
		TestFalse(TEXT("a pack is not listed"), BuildRow(Make(0xA01, TEXT("Pack"), OC::Container).Item, TEXT("x"), TEXT(""), R));
		FMade Ammo = Make(0xA02, TEXT("Arrow"), OC::MissileWeapon);
		Ammo.Item.MaxStack = 250;
		TestFalse(TEXT("ammunition is not listed"), BuildRow(Ammo.Item, TEXT("x"), TEXT(""), R));
		TestFalse(TEXT("a Misc item without details is not listed"), BuildRow(Make(0xA03, TEXT("Stone Tablet"), OC::Misc).Item, TEXT("x"), TEXT(""), R));
	}
	// The Character column.
	{
		FRow R = RowOf(Weapon(), TEXT("+Gvbz"), TEXT("Chest"));
		TestEqual(TEXT("a storage's item"), R.CharacterText(), FString(TEXT("+Gvbz (Chest)")));
		FItem W = Weapon();
		W.Place = EPlace::Worn;
		TestEqual(TEXT("a worn item"), RowOf(W).CharacterText(), FString(TEXT("+Gvbz (worn)")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventoryFilterTest, "ACE.Personal.UI.GlobalInventory.Filter",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventoryFilterTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIGlobalInventoryTests;

	// parse_text (main.lua 1148).
	{
		const FQuery A = ParseText(TEXT("Legendary Strength chest"));
		TestTrue(TEXT("Legendary X is a phrase"), A.Phrases.Num() == 1 && A.Phrases[0] == TEXT("legendary strength") && A.Terms.Num() == 1 && A.Terms[0].Key == TEXT("chest"));
		const FQuery B = ParseText(TEXT("\"Epic Invuln\" legendary*2"));
		TestTrue(TEXT("a quoted phrase and word*2"), B.Phrases.Num() == 1 && B.Phrases[0] == TEXT("epic invuln") && B.Terms.Num() == 1 && B.Terms[0].Key == TEXT("legendary") && B.Terms[0].Value == 2);
		TestEqual(TEXT("an open quote"), ParseText(TEXT("\"open")).Error, FString(TEXT("Close the quoted search phrase.")));
	}
	FMade Armor = Make(0x201, TEXT("Celdon Breastplate"), OC::Armor);
	Armor.Item.ValidSlots = 0x200;
	Armor.Int(265, 14).Spell(6107, TEXT("Legendary Strength")).Spell(4696, TEXT("Epic Invulnerability"));
	const FRow A = RowOf(Armor.Done());
	FMade Two = Make(0x202, TEXT("Lorica Breastplate"), OC::Armor);
	Two.Item.ValidSlots = 0x200;
	Two.Int(265, 16).Spell(6107, TEXT("Legendary Strength")).Spell(6102, TEXT("Legendary Armor"));
	const FRow B = RowOf(Two.Done());
	FFilter F;
	const auto Pass = [&](const FRow& R, const TCHAR* Text) { return Matches(R, F, ParseText(Text)); };
	TestTrue(TEXT("every word"), Pass(A, TEXT("celdon strength")));
	TestFalse(TEXT("a word missing"), Pass(A, TEXT("celdon lorica")));
	TestTrue(TEXT("a phrase"), Pass(A, TEXT("\"epic invulnerability\"")));
	TestFalse(TEXT("a phrase not there"), Pass(A, TEXT("\"invulnerability epic\"")));
	TestFalse(TEXT("legendary*2: once"), Pass(A, TEXT("legendary*2")));
	TestTrue(TEXT("legendary*2: twice"), Pass(B, TEXT("legendary*2")));
	TestTrue(TEXT("the character is searched"), Pass(A, TEXT("gvbz")));
	// Doubles: two legendaries.
	TestTrue(TEXT("Doubles: two legendaries"), B.bDouble);
	TestFalse(TEXT("Doubles: one"), A.bDouble);
	F.bDoubles = true;
	TestTrue(TEXT("Doubles ticked: only doubles"), Pass(B, TEXT("")) && !Pass(A, TEXT("")));
	F.bDoubles = false;
	// A category and its sub-filters.
	F.Category = CategoryIndex('A');
	F.Subs.Add(TEXT("st:Adept"));
	TestTrue(TEXT("Armor and Adept: the Adept piece"), Pass(A, TEXT("")) && !Pass(B, TEXT("")));
	F.Subs.Add(TEXT("st:Defender"));
	TestTrue(TEXT("two boxes of one group: either"), Pass(A, TEXT("")) && Pass(B, TEXT("")));
	F.Subs.Add(TEXT("as:Head"));
	TestFalse(TEXT("another group's box: must match too"), Pass(A, TEXT("")));
	F = FFilter();
	F.Category = CategoryIndex('W');
	TestFalse(TEXT("another category"), Pass(A, TEXT("")));
	// Worn: listed only while it is ticked.
	F = FFilter();
	FItem W = Weapon();
	W.Place = EPlace::Worn;
	const FRow Worn = RowOf(W);
	TestFalse(TEXT("worn: not listed"), Pass(Worn, TEXT("")));
	F.bWorn = true;
	TestTrue(TEXT("worn: listed with Worn"), Pass(Worn, TEXT("")));
	// The labels.
	TestEqual(TEXT("Armor's set box reads Dexterous"), FString(SubGroups('A')[1][3].Label), FString(TEXT("Dexterous")));
	TestEqual(TEXT("Others' sub-filters"), SubGroups('O')[0].Num(), 12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventorySortTest, "ACE.Personal.UI.GlobalInventory.Sort",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventorySortTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIGlobalInventoryTests;
	// Info's cycle (main.lua 3214) and the other heads.
	TestEqual(TEXT("Info with weapons: OD first"), NextSort(TEXT("cur"), EColumn::Info, true), FSort(TEXT("co-")));
	TestEqual(TEXT("then attack"), NextSort(TEXT("co-"), EColumn::Info, true), FSort(TEXT("ca-")));
	TestEqual(TEXT("then melee defense"), NextSort(TEXT("ca-"), EColumn::Info, true), FSort(TEXT("cm-")));
	TestEqual(TEXT("then workmanship"), NextSort(TEXT("cm-"), EColumn::Info, true), FSort(TEXT("cw-")));
	TestEqual(TEXT("then OD again"), NextSort(TEXT("cw-"), EColumn::Info, true), FSort(TEXT("co-")));
	TestEqual(TEXT("Info without weapons: A-Z"), NextSort(TEXT("cur"), EColumn::Info, false), FSort(TEXT("c+")));
	TestEqual(TEXT("again: Z-A"), NextSort(TEXT("c+"), EColumn::Info, false), FSort(TEXT("c-")));
	TestEqual(TEXT("Item Name"), NextSort(TEXT("cur"), EColumn::Name, false), FSort(TEXT("n+")));
	TestEqual(TEXT("Item Name again"), NextSort(TEXT("n+"), EColumn::Name, false), FSort(TEXT("n-")));
	TestEqual(TEXT("Character"), NextSort(TEXT("cur"), EColumn::Character, false), FSort(TEXT("ch+")));
	bool bUp = false;
	TestTrue(TEXT("the first sort marks Character going up"), SortedColumn(TEXT("cur"), bUp) == EColumn::Character && bUp);
	TestTrue(TEXT("co- marks Info going down"), SortedColumn(TEXT("co-"), bUp) == EColumn::Info && !bUp);

	// Rows: weapons with OD 14 and 2, a stub without Info, and another character's.
	TArray<FRow> Rows;
	FItem W1 = Weapon();
	Rows.Add(RowOf(W1, TEXT("Mule")));
	FMade M2 = Make(0x111, TEXT("Bronze Tachi"), OC::MeleeWeapon);
	M2.Int(159, 44).Int(353, 2).Int(218103842u, 73).Float(167772172u, 1.05);
	Rows.Add(RowOf(M2.Done(), TEXT("+Gvbz")));
	FMade Stub = Make(0x112, TEXT("Axe"), OC::MeleeWeapon);
	Rows.Add(RowOf(Stub.Item, TEXT("+Gvbz")));
	const auto Names = [&Rows](const TArray<int32>& O) { TArray<FString> N; for (const int32 I : O) N.Add(Rows[I].Name); return FString::Join(N, TEXT(",")); };
	TestEqual(TEXT("cur: this character first, then by character and name"), Names(Order(Rows, TEXT("cur"), TEXT("+Gvbz"))), FString(TEXT("Axe,Bronze Tachi,Iron Tachi")));
	TestEqual(TEXT("n+"), Names(Order(Rows, TEXT("n+"), TEXT("+Gvbz"))), FString(TEXT("Axe,Bronze Tachi,Iron Tachi")));
	TestEqual(TEXT("n-"), Names(Order(Rows, TEXT("n-"), TEXT("+Gvbz"))), FString(TEXT("Iron Tachi,Bronze Tachi,Axe")));
	TestEqual(TEXT("co-: OD high to low, an empty Info last"), Names(Order(Rows, TEXT("co-"), TEXT("+Gvbz"))), FString(TEXT("Iron Tachi,Bronze Tachi,Axe")));
	TestEqual(TEXT("ca-: attack high to low"), Names(Order(Rows, TEXT("ca-"), TEXT("+Gvbz"))), FString(TEXT("Iron Tachi,Bronze Tachi,Axe")));

	// The count, the export, the chat lines.
	TestEqual(TEXT("count: all"), CountText(1284, 1284, 4), FString(TEXT("1,284 items on 4 characters")));
	TestEqual(TEXT("count: filtered"), CountText(7, 1284, 4), FString(TEXT("7 of 1,284 items")));
	{
		const TArray<const FRow*> List = {&Rows[0], &Rows[2]};
		TSharedPtr<FJsonObject> J;
		TestTrue(TEXT("the export is JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ExportJson(TEXT("ace-test"), 1765000000, List)), J) && J.IsValid());
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		TestTrue(TEXT("the export's items"), J && J->TryGetArrayField(TEXT("items"), Items) && Items->Num() == 2 && J->GetIntegerField(TEXT("count")) == 2);
		if (Items && Items->Num() == 2)
		{
			const TSharedPtr<FJsonObject> First = (*Items)[0]->AsObject();
			TestTrue(TEXT("the plugin's fields"), First->GetStringField(TEXT("character")) == TEXT("Mule") && First->GetStringField(TEXT("name")) == TEXT("Iron Tachi")
				&& First->GetStringField(TEXT("info")) == TEXT("OD +14 | 25% | 20% | w8") && !First->GetBoolField(TEXT("worn")) && First->HasField(TEXT("description")));
		}
	}
	{
		FRow Long = Rows[0];
		TArray<FString> Parts;
		for (int32 I = 0; I < 60; ++I) Parts.Add(FString::Printf(TEXT("Part number %02d"), I));
		Long.DescriptionText = FString::Join(Parts, TEXT(", "));
		const TArray<FString> Lines = ChatLines(Long, TEXT("+Gvbz"));
		TestTrue(TEXT("a long description: lines of 480 at most, cut at ', '"), Lines.Num() == 3 && Lines[0].Len() <= 480 && Lines[0].EndsWith(TEXT("Part number 29")) && Lines[1].StartsWith(TEXT("Part number 30"))
			&& Lines[1].EndsWith(TEXT("Part number 58")) && Lines[2] == TEXT("Part number 59 (Last on Mule)"));
		TestTrue(TEXT("another character's: (Last on <name>)"), ChatLines(Rows[0], TEXT("+Gvbz"))[0].EndsWith(TEXT(" (Last on Mule)")));
	}
	TestEqual(TEXT("ages"), FString::Join(TArray<FString>{PersonalUIGlobalInventory::AgeText(30), PersonalUIGlobalInventory::AgeText(720), PersonalUIGlobalInventory::AgeText(3 * 3600 + 5),
		PersonalUIGlobalInventory::AgeText(2 * 86400 + 9)}, TEXT("|")), FString(TEXT("Now|12 min ago|3 h ago|2 days ago")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIGlobalInventoryStorePaceTest, "ACE.Personal.UI.GlobalInventory.StorePace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FPersonalUIGlobalInventoryStorePaceTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIGlobalInventoryTests;
	using PersonalUIItemDb::FQueue;
	// The store's new fields go to the file and back.
	{
		PersonalUIItemDb::FCharacter C;
		C.Server = TEXT("ace-test");
		C.Name = TEXT("+Gvbz");
		FItem It = Make(0x601, TEXT("Steel Salvage"), OC::Salvage).Item;
		It.MaxStack = 100;
		It.ValidSlots = 0x8000000;
		It.Coverage = 0x68;
		It.Effects = 4;
		It.ItemType = 0x40000000;
		It.Structure = 75;
		It.MaxStructure = 100;
		It.Workmanship = 8.5;
		C.Items.Add(It);
		PersonalUIItemDb::FCharacter Back;
		FString Error;
		TestTrue(TEXT("read back"), PersonalUIItemDb::Store::FromJson(PersonalUIItemDb::Store::ToJson(C), Back, Error) && Back.Items.Num() == 1);
		if (Back.Items.Num() == 1)
		{
			const FItem& B = Back.Items[0];
			TestTrue(TEXT("the Global Inventory fields kept"), B.MaxStack == 100 && B.ValidSlots == 0x8000000 && B.Coverage == 0x68 && B.Effects == 4 && B.ItemType == 0x40000000
				&& B.Structure == 75 && B.MaxStructure == 100 && B.Workmanship == 8.5);
		}
	}
	// An appraisal's weapon profile under Decal's keys.
	{
		FACEAppraisalInfo Info;
		Info.bHasWeaponProfile = true;
		Info.Damage = 75;
		Info.DamageType = 1;
		Info.DamageVariance = 0.5f;
		Info.WeaponOffense = 1.25f;
		const TSharedRef<const FDetails> D = PersonalUIItemDb::DetailsOf(Info, [](int32) { return FString(); });
		TestTrue(TEXT("max damage, damage type, variance, attack"), D->Ints.FindRef(218103842u) == 75 && D->Ints.FindRef(218103841u) == 1 && FMath::IsNearlyEqual(D->Floats.FindRef(167772171u), 0.5)
			&& FMath::IsNearlyEqual(D->Floats.FindRef(167772172u), 1.25));
	}
	// The pace: the packs one a second, an open storage four a second, back to one a second after a refusal or a late reply.
	{
		FQueue Q;
		Q.SetOpening(0x7000);
		TestEqual(TEXT("a pack's item first"), Q.Next({{0x10, false, false}, {0x20, false, true}}, 100.0, -1000.0, true), 0x10);
		Q.Replied(0x10, 100.2);
		TestEqual(TEXT("the packs: one a second (the storage waits for them)"), Q.Next({{0x11, false, false}, {0x20, false, true}}, 100.5, -1000.0, true), 0);
		TestEqual(TEXT("the pack's next a second after"), Q.Next({{0x11, false, false}, {0x20, false, true}}, 101.0, -1000.0, true), 0x11);
		Q.Replied(0x11, 101.1);
		TestEqual(TEXT("then the storage's"), Q.Next({{0x20, false, true}, {0x21, false, true}}, 102.0, -1000.0, true), 0x20);
		Q.Replied(0x20, 102.1);
		TestEqual(TEXT("four a second: 250 ms after"), Q.Next({{0x21, false, true}, {0x22, false, true}}, 102.25, -1000.0, true), 0x21);
		Q.Replied(0x21, 102.35);
		TestEqual(TEXT("not before 250 ms"), Q.Next({{0x22, false, true}}, 102.45, -1000.0, true), 0);
		TestEqual(TEXT("another quiet appraisal still goes first"), Q.Next({{0x22, false, true}}, 102.6, 102.5, true), 0);
		TestEqual(TEXT("the next at 250 ms"), Q.Next({{0x22, false, true}}, 103.5, -1000.0, true), 0x22);
		TestTrue(TEXT("the reply times are kept"), Q.FastReplyTimes().Num() == 2 && FMath::IsNearlyEqual(Q.FastReplyTimes()[0], 0.1, 1e-6));
		Q.Refused(0x22);
		Q.Replied(0x22, 103.6);
		TestTrue(TEXT("a refusal: one a second"), Q.IsSlowed() && Q.SlowedWhy() == TEXT("a refusal"));
		TestEqual(TEXT("slowed: not at 250 ms"), Q.Next({{0x23, false, true}}, 103.85, -1000.0, true), 0);
		TestEqual(TEXT("slowed: a second after"), Q.Next({{0x23, false, true}}, 104.5, -1000.0, true), 0x23);
		Q.SetOpening(0x7001);
		TestFalse(TEXT("another opening: four a second again"), Q.IsSlowed());
		Q.Replied(0x23, 105.0);
		TestEqual(TEXT("the new opening's first"), Q.Next({{0x24, false, true}}, 105.5, -1000.0, true), 0x24);
		TestEqual(TEXT("waits for its reply"), Q.Next({{0x25, false, true}}, 106.0, -1000.0, true), 0);
		TestEqual(TEXT("a reply later than 2 s: slowed while waiting"), Q.Next({{0x25, false, true}}, 107.6, -1000.0, true), 0);
		TestTrue(TEXT("late: one a second"), Q.IsSlowed() && Q.SlowedWhy() == TEXT("a reply later than 2 s"));
	}
	// The two options, in memory, on at first.
	{
		PersonalUIGlobalInventory::ResetForTests(true);
		TestTrue(TEXT("both options on at first"), PersonalUIGlobalInventory::AppraiseAutomatically() && PersonalUIGlobalInventory::SearchContainers());
		PersonalUIGlobalInventory::SetAppraiseAutomatically(false, TEXT("test"));
		PersonalUIGlobalInventory::SetSearchContainers(false, TEXT("test"));
		TestTrue(TEXT("both off"), !PersonalUIGlobalInventory::AppraiseAutomatically() && !PersonalUIGlobalInventory::SearchContainers());
		PersonalUIGlobalInventory::ResetForTests(false);
	}
	return true;
}
#endif
