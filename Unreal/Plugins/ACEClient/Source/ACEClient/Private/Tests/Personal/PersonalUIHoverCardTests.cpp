#if WITH_DEV_AUTOMATION_TESTS
// New interface, Hover Descriptions (plan 56, 2026-12-14): the card of each kind of the mock-ups from fixed data (gvbz's examine pictures
// Personal/Logs/Check78/Check78_Examine_*.png), the colors, the cuts, the simple card and its one request, the store change, the option,
// and the pictures.
#include "Misc/AutomationTest.h"
#include "Tests/Personal/PersonalUITestSteps.h"
#include "Tests/Personal/PersonalUIWholePicture.h"
#include "ACETypes.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIHoverCard.h"
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "Personal/UI/PersonalUIHoverCardWidget.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUIItemDbStore.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUIShortcutModel.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"

// Inside the card's namespace: its names are seen with no using directive, which a unity build would carry into the next file.
namespace PersonalUIHoverCard::Tests
{
	using PersonalUIItemDb::FDetails;

	const TCHAR* const Dot = TEXT("  ·  ");
	// Decal's classes, and the skills and materials the fixed items name.
	constexpr int32 Melee = 1, Armor = 2, Jewelry = 4, Missile = 9, Gem = 11, Component = 12, ManaStone = 16, Kit = 29, Caster = 31, Salvage = 39;
	constexpr int32 SkSword = 11, SkLore = 14, SkVoid = 43, SkMissile = 47, SkSummoning = 54;
	constexpr int32 MatAquamarine = 10, MatPine = 73, MatSapphire = 39, MatRuby = 38, MatFireOpal = 21, MatWhiteJade = 47;
	constexpr uint32 KeyTime = 218103839u, KeyType = 218103841u, KeyDamage = 218103842u, KeyVariance = 167772171u, KeyOffense = 167772172u,
		KeyVelocity = 167772173u, KeyMod = 167772174u, KeyProtection = 167772160u;

	FNames Names()
	{
		FNames N;
		N.Skill = [](int32 Id)
		{
			return FString(Id == SkSword ? TEXT("Sword") : Id == SkLore ? TEXT("Arcane Lore") : Id == SkVoid ? TEXT("Void Magic") : Id == SkMissile ? TEXT("Missile Weapons")
				: Id == SkSummoning ? TEXT("Summoning") : TEXT(""));
		};
		N.Material = [](int32 Id)
		{
			return FString(Id == MatAquamarine ? TEXT("Aquamarine") : Id == MatPine ? TEXT("Pine") : Id == MatSapphire ? TEXT("Sapphire") : Id == MatRuby ? TEXT("Ruby")
				: Id == MatFireOpal ? TEXT("Fire Opal") : Id == MatWhiteJade ? TEXT("White Jade") : TEXT(""));
		};
		N.Slayer = [](int32 Type) { return FString(Type == 77 ? TEXT("Fae Slayer") : TEXT("")); };
		N.Heritage = [](int32) { return FString(TEXT("Aluvian")); };
		N.Set = [](int32) { return FString(); };
		return N;
	}

	/** A character that meets every need of the fixed items. */
	FViewer Viewer()
	{
		FViewer V;
		V.bValid = true;
		V.Name = TEXT("Gvbz");
		V.Level = 275;
		V.Skills.Add(SkSword, {250, 200, 2});
		V.Skills.Add(SkLore, {400, 350, 2});
		V.Skills.Add(SkVoid, {480, 400, 3});
		V.Skills.Add(SkMissile, {450, 300, 3});
		V.Skills.Add(SkSummoning, {700, 600, 3});
		return V;
	}

	void Spells(FDetails& D, std::initializer_list<TPair<int32, const TCHAR*>> List)
	{
		for (const TPair<int32, const TCHAR*>& S : List)
		{
			D.Spells.Add(S.Key);
			D.SpellNames.Add(S.Value);
		}
	}

	void Mana(FDetails& D, int32 Craft, int32 Now, int32 Most, int32 Seconds)
	{
		D.Ints.Add(106, Craft);
		D.Ints.Add(107, Now);
		D.Ints.Add(108, Most);
		D.Floats.Add(5, -1.0 / Seconds);
	}

	void Protections(FDetails& D, int32 ArmorLevel, float Slash, float Pierce, float Bludgeon, float Fire, float Cold, float Acid, float Electric, float Nether)
	{
		D.Ints.Add(28, ArmorLevel);
		// Decal's order: slash, pierce, bludgeon, acid, electric, fire, cold.
		const float Values[] = {Slash, Pierce, Bludgeon, Acid, Electric, Fire, Cold};
		for (int32 I = 0; I < 7; ++I)
		{
			D.Floats.Add(KeyProtection + uint32(I), Values[I]);
		}
		D.Nether = Nether;
	}

	void Weapon(FDetails& D, int32 Damage, double Variance, int32 Time, double Offense, int32 Type)
	{
		D.bWeapon = true;
		D.Ints.Add(KeyDamage, Damage);
		D.Ints.Add(KeyTime, Time);
		D.Ints.Add(KeyType, Type);
		D.Floats.Add(KeyVariance, Variance);
		D.Floats.Add(KeyOffense, Offense);
	}

	FItem Item(int32 Guid, const TCHAR* Name, int32 Class, int32 Value, int32 Burden, TSharedPtr<FDetails> D = nullptr)
	{
		FItem It;
		It.Guid = Guid;
		It.Name = Name;
		It.Class = Class;
		It.Value = Value;
		It.Burden = Burden;
		It.Icon.Icon = 0x06001000 + Guid;
		if (D)
		{
			D->Format = PersonalUIItemDb::DetailsFormat;
		}
		It.Details = D;
		return It;
	}

	FItem Leggings()
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		Protections(*D, 120, 1.3f, 1.f, 1.f, .405f, .405f, .6f, .405f, 1.f);
		D->Ints.Add(4, 0x300);
		D->Ints.Add(114, 1);
		D->Ints.Add(33, 1);
		D->Bools.Add(99, true);
		Spells(*D, {{1309, TEXT("Endurance Self II")}, {1482, TEXT("Impenetrability II")}});
		Mana(*D, 100, 1000, 1000, 30);
		return Item(1, TEXT("Pathwarden Plate Leggings"), Armor, 1, 2000, D);
	}

	FItem Tunic()
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		Protections(*D, 320, 2.f, 2.f, 2.f, 2.f, 2.f, 2.f, 2.f, 1.f);
		// The armor level and the seven banes' protections raised.
		D->Raised[0] = 0xFFu | (0xFFu << 16);
		D->Ints.Add(4, 0x3400);
		D->Ints.Add(370, 2);
		D->Ints.Add(371, 1);
		D->Ints.Add(374, 1);
		D->Ints.Add(375, 1);
		D->Ints.Add(379, 7);
		Spells(*D, {{2000, TEXT("Major Sprint")}, {2001, TEXT("Apprentice Messenger's Sprint Aptitude")}, {2002, TEXT("Legendary Invulnerability")}, {2003, TEXT("Legendary Coordination")},
			{3001, TEXT("Incantation of Acid Bane")}, {3002, TEXT("Incantation of Blade Bane")}, {3003, TEXT("Incantation of Bludgeon Bane")}, {3004, TEXT("Incantation of Flame Bane")},
			{3005, TEXT("Incantation of Frost Bane")}, {3006, TEXT("Incantation of Lightning Bane")}, {3007, TEXT("Incantation of Piercing Bane")}, {3008, TEXT("Incantation of Impenetrability")}});
		D->EnchantSpells = {3001, 3002, 3003, 3004, 3005, 3006, 3007, 3008};
		Mana(*D, 200, 3392, 3650, 30);
		D->Ints.Add(109, 50);
		return Item(2, TEXT("Dragon Lord's Tunic"), Armor, 1800, 650, D);
	}

	FItem Staff()
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		D->Ints.Add(105, 8);
		D->Floats.Add(152, 1.6549);
		D->Ints.Add(45, 1024);
		D->Floats.Add(29, 1.71);
		D->Floats.Add(144, .13);
		D->Raised[1] = 2u | (2u << 16);
		D->Raised[2] = 0x1000u | (0x1000u << 16);
		D->Ints.Add(166, 77);
		D->Floats.Add(138, 2.2);
		D->Ints.Add(179, 16384);
		D->Floats.Add(136, 2.25);
		D->Floats.Add(147, .33);
		D->Ints.Add(171, 17);
		D->Strings.Add(25, TEXT("Gvbz"));
		D->Ints.Add(177, 4);
		D->Ints.Add(178, MatRuby);
		D->Ints.Add(172, 5);
		D->Strings.Add(16, TEXT("Nether Staff of Nether Bolt"));
		// Its own Spirit Thirst is active on it: listed once more, with the mark.
		Spells(*D, {{4001, TEXT("Nether Bolt VII")}, {4002, TEXT("Aura of Mystic's Blessing")}, {4003, TEXT("Adja's Blessing")}, {4004, TEXT("Legendary Spirit Thirst")},
			{4004, TEXT("Legendary Spirit Thirst")}});
		D->EnchantSpells = {4004};
		Mana(*D, 290, 2998, 3423, 18);
		D->Ints.Add(158, 2);
		D->Ints.Add(159, SkVoid);
		D->Ints.Add(160, 385);
		D->Ints.Add(109, 300);
		FItem It = Item(3, TEXT("Aquamarine Nether Staff"), Caster, 28730, 50, D);
		It.Material = MatAquamarine;
		It.UseSpell = 4001;
		return It;
	}

	FItem Sword(bool bEnchanted)
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		Weapon(*D, bEnchanted ? 42 : 20, bEnchanted ? 10.0 / 42.0 : .5, bEnchanted ? 15 : 35, bEnchanted ? 1.27 : 1.07, 64);
		D->Floats.Add(29, bEnchanted ? 1.27 : 1.07);
		D->Ints.Add(353, 2);
		D->Ints.Add(33, 1);
		D->Bools.Add(69, false);
		Spells(*D, {{5001, TEXT("Lightning Protection Self III")}, {5002, TEXT("Endurance Self III")}, {5003, TEXT("Aura of Heart Seeker Self III")},
			{5004, TEXT("Aura of Defender Self III")}, {5005, TEXT("Aura of Blood Drinker Self III")}, {5006, TEXT("Aura of Swift Killer Self III")}});
		if (bEnchanted)
		{
			// Wielded and active: the server lists the four auras once more, with the mark, and the four values are raised.
			Spells(*D, {{5003, TEXT("Aura of Heart Seeker Self III")}, {5004, TEXT("Aura of Defender Self III")}, {5005, TEXT("Aura of Blood Drinker Self III")},
				{5006, TEXT("Aura of Swift Killer Self III")}});
			D->EnchantSpells = {5003, 5004, 5005, 5006};
			D->Raised[1] = 0xFu | (0xFu << 16);
		}
		Mana(*D, 100, 0, 500, 40);
		D->Ints.Add(115, 200);
		D->Ints.Add(176, SkSword);
		FItem It = Item(bEnchanted ? 41 : 4, TEXT("Peerless Sparking Atlan Sword"), Melee, 5000, 450, D);
		It.Icon.ItemType = 0x1;
		It.bWielded = bEnchanted;
		return It;
	}

	FItem Bow()
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		Weapon(*D, 0, 0.0, 45, 1.0, 2);
		D->Floats.Add(KeyMod, 2.15);
		D->Floats.Add(KeyVelocity, 27.1);
		D->Ints.Add(50, 1);
		D->Ints.Add(353, 8);
		D->Ints.Add(105, 6);
		D->Floats.Add(29, 1.04);
		D->Ints.Add(177, 1);
		D->Ints.Add(178, MatWhiteJade);
		D->Ints.Add(172, 5);
		D->Strings.Add(16, TEXT("War Bow of Blood Drinker"));
		Spells(*D, {{5005, TEXT("Aura of Blood Drinker Self III")}});
		Mana(*D, 103, 594, 700, 40);
		D->Ints.Add(158, 2);
		D->Ints.Add(159, SkMissile);
		D->Ints.Add(160, 250);
		D->Ints.Add(109, 41);
		D->Ints.Add(115, 123);
		D->Ints.Add(176, SkMissile);
		FItem It = Item(5, TEXT("Pine War Bow"), Missile, 2004, 939, D);
		It.Material = MatPine;
		It.Icon.ItemType = 0x100;
		return It;
	}

	FItem Bracelet()
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		D->Ints.Add(105, 8);
		D->Ints.Add(376, 1);
		D->Ints.Add(177, 3);
		D->Ints.Add(178, MatFireOpal);
		Spells(*D, {{6001, TEXT("Blessing of the Blade Turner")}, {6002, TEXT("Legendary Deception Prowess")}, {6003, TEXT("Legendary Piercing Ward")}});
		Mana(*D, 326, 1397, 1867, 18);
		D->Ints.Add(158, 7);
		D->Ints.Add(160, 180);
		D->Ints.Add(109, 358);
		FItem It = Item(6, TEXT("Sapphire Heavy Bracelet"), Jewelry, 37734, 150, D);
		It.Material = MatSapphire;
		return It;
	}

	FItem Essence()
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		D->Ints.Add(366, SkSummoning);
		D->Ints.Add(367, 615);
		D->Ints.Add(368, SkSummoning);
		D->Ints.Add(369, 100);
		D->Floats.Add(167, 45.0);
		for (int32& R : D->Ratings)
		{
			R = 20;
		}
		D->Strings.Add(14, TEXT("Use this essence to summon or dismiss your Legendary Hideslasher."));
		FItem It = Item(7, TEXT("Legendary Hideslasher Essence"), Gem, 2, 50, D);
		It.Structure = 119;
		It.MaxStructure = 250;
		return It;
	}

	FItem ManaKit()
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		D->Ints.Add(89, 6);
		D->Ints.Add(90, 200);
		D->Floats.Add(100, 1.1);
		D->Bools.Add(69, false);
		D->Strings.Add(14, TEXT("Use this item on a person to restore mana."));
		FItem It = Item(8, TEXT("Greater Mana Kit"), Kit, 2520, 200, D);
		It.Structure = 42;
		It.MaxStructure = 50;
		return It;
	}

	FItem Taper(bool bDetails)
	{
		return Item(9, TEXT("Prismatic Taper"), Component, 69652, 3166, bDetails ? MakeShared<FDetails>() : TSharedPtr<FDetails>());
	}

	FItem Stone()
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		D->Floats.Add(0x57, 3.0);
		D->Floats.Add(0x89, .25);
		D->Strings.Add(14, TEXT("Use on a magic item to destroy that item and drain its Mana."));
		return Item(10, TEXT("Major Mana Stone"), ManaStone, 7500, 50, D);
	}

	const TCHAR* const SalvageText = TEXT("Apply this material to treasure-generated armor to increase the armor's armor level by 20. This material cannot be used on Covenant Armor.");

	FItem SteelSalvage()
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		D->Ints.Add(105, 50);
		D->Ints.Add(170, 5);
		D->Ints.Add(33, 1);
		D->Strings.Add(15, SalvageText);
		FItem It = Item(11, TEXT("Steel Salvage"), Salvage, 75000, 100, D);
		It.Structure = 100;
		It.MaxStructure = 100;
		return It;
	}

	FSpell Deception()
	{
		return SpellFromExamination(2345, TEXT("Incantation of Deception Mastery Self"),
			TEXT("Creature Enchantment\nDifficulty: 400\nBase mana: 80\nTarget: Self\nBase duration: 5400 seconds\n\nIncreases the caster's Deception skill by 45 points.\n\nIngredients: Mana Scarab, Prismatic Taper (4)"));
	}

	FCard Card(const FItem& It)
	{
		return BuildItem(It, Viewer(), Names());
	}

	/** Half a font's size a letter: the cuts and the wraps without a renderer. */
	int32 FakeMeasure(const FString& Text, EFont Font)
	{
		return Text.Len() * FontCss(Font) / 2;
	}

	/** A card's text against what is expected; the lines that differ are reported one by one. */
	void Same(FAutomationTestBase& Test, const TCHAR* What, const FCard& Is, const FString& Expected)
	{
		TArray<FString> A, B;
		Is.Describe().ParseIntoArrayLines(A, false);
		Expected.ParseIntoArrayLines(B, false);
		while (A.Num() && A.Last().IsEmpty()) A.Pop();
		while (B.Num() && B.Last().IsEmpty()) B.Pop();
		Test.TestEqual(FString::Printf(TEXT("%s: the number of rows"), What), A.Num(), B.Num());
		for (int32 I = 0; I < FMath::Max(A.Num(), B.Num()); ++I)
		{
			const FString Left = A.IsValidIndex(I) ? A[I] : FString(TEXT("<none>")), Right = B.IsValidIndex(I) ? B[I] : FString(TEXT("<none>"));
			if (Left != Right)
			{
				Test.AddError(FString::Printf(TEXT("%s: row %d is '%s', expected '%s'"), What, I + 1, *Left, *Right));
			}
		}
	}

	/** A settings file of the test's own (never saved), the new interface as on, and stand-ins for the game. */
	struct FScope
	{
		FString Previous;
		FConfigFile File;
		TMap<int32, FItem> Items;
		TArray<int32> Requests;
		double Clock = 100.0;
		FSlateColorBrush IconBrush = FSlateColorBrush(FLinearColor(FColor(70, 110, 170)));
		FSlateColorBrush SpellBrush = FSlateColorBrush(FLinearColor(FColor(120, 80, 170)));
		FSlateColorBrush ProtectionBrush = FSlateColorBrush(FLinearColor(FColor(170, 150, 90)));

		FScope()
		{
			Previous = GGameUserSettingsIni;
			GGameUserSettingsIni = FPaths::ProjectSavedDir() / TEXT("Automation") / TEXT("HoverCardSettings.ini");
			File.NoSave = true;
			GConfig->SetFile(GGameUserSettingsIni, &File);
			ResetForTests();
			SetNewInterfaceForTests(true);
			FEnv Env;
			Env.Item = [this](int32 Guid, FItem& Out)
			{
				const FItem* Found = Items.Find(Guid);
				if (Found)
				{
					Out = *Found;
				}
				return Found != nullptr;
			};
			Env.Viewer = [] { return Viewer(); };
			Env.Names = Names();
			Env.Spell = [this](int32 Id, FSpell& Out)
			{
				Out = Deception();
				Out.Id = Id;
				if (const FSpell* More = MoreSpells.Find(Id))
				{
					Out = *More;
					Out.Id = Id;
					return true;
				}
				return Id == 2345;
			};
			Env.Effect = [this](int32 Id) { return Effects.FindRef(Id); };
			Env.OverSlot = [this](const TSharedPtr<const SWidget>&) { return bOverSlot; };
			Env.Request = [this](int32 Guid) { Requests.Add(Guid); };
			Env.Now = [this] { return Clock; };
			Env.Details = [this](const FACEAppraisalInfo& Info)
			{
				// The reply's details: the fixed item's of the same id.
				const FItem* Full = Full_.Find(Info.ObjectGuid);
				return Full ? Full->Details : TSharedPtr<const FDetails>(MakeShared<FDetails>());
			};
			SetEnvForTests(Env);
			PersonalUIHoverCardArt::FArt Art;
			Art.Item = [this](const FIcon&, const FSlateBrush*& Under) -> const FSlateBrush*
			{
				Under = nullptr;
				return &IconBrush;
			};
			Art.Spell = [this](int32) -> const FSlateBrush* { return &SpellBrush; };
			Art.Protection = [this](int32) -> const FSlateBrush* { return &ProtectionBrush; };
			PersonalUIHoverCardArt::SetForTests(Art);
			PersonalUITipPlace::SetCursorReachForTests(FVector2D(15.0, 28.0));
		}
		~FScope()
		{
			PersonalUITipPlace::SetCursorReachForTests(TOptional<FVector2D>());
			PersonalUIHoverCardArt::SetForTests(TOptional<PersonalUIHoverCardArt::FArt>());
			SetEnvForTests(TOptional<FEnv>());
			SetNewInterfaceForTests(TOptional<bool>());
			ResetForTests();
			GGameUserSettingsIni = Previous;
		}

		/** The items as they are once appraised (the reply's details), by id. */
		TMap<int32, FItem> Full_;
		/** Prompt 2: more spells the table has (their sentence), the short effect lines, and whether the pointer rests on the card's slot. */
		TMap<int32, FSpell> MoreSpells;
		TMap<int32, FString> Effects;
		bool bOverSlot = false;
	};

	struct FPicture
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Pixels;
		FColor At(int32 X, int32 Y) const { return Pixels[Y * W + X]; }
	};

	bool SavePng(const FString& Path, const FPicture& Picture)
	{
		TArray<FColor> Opaque = Picture.Pixels;
		for (FColor& P : Opaque)
		{
			P.A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Picture.W, Picture.H, Opaque, Png);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Png, *Path);
	}

	FString PictureDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUIPictures="), Dir) ? Dir : FPaths::ProjectSavedDir() / TEXT("Automation/PersonalUI");
	}

	FString ThemeDir()
	{
		FString Dir;
		return FParse::Value(FCommandLine::Get(), TEXT("PersonalUITheme="), Dir) ? Dir : FString();
	}

	FPicture Render(const TSharedRef<SWidget>& Content, FIntPoint Size)
	{
		FPicture Out;
		FWidgetRenderer Renderer(true, true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(FVector2D(Size), TF_Bilinear, false);
		const TSharedRef<SWidget> Root = SNew(SDPIScaler).DPIScale(1.f)[Content];
		for (int32 Pass = 0; Pass < 3; ++Pass)
		{
			Renderer.DrawWidget(Target, Root, FVector2D(Size), 0.f);
		}
		FlushRenderingCommands();
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Out.Pixels);
		Out.W = Size.X;
		Out.H = Size.Y;
		Target->ReleaseResource();
		return Out;
	}

	FString PopupType(const TSharedPtr<SPersonalUIPopupAnchor>& Anchor)
	{
		const TSharedPtr<SWidget> Popup = Anchor ? Anchor->GetPopup() : nullptr;
		return Popup ? Popup->GetTypeAsString() : FString(TEXT("none"));
	}
}

// Each kind of the mock-ups: the sections present and their order, every row's label and value; a section with nothing is not there.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHoverCardKindsTest, "ACE.Personal.UI.HoverCard.Kinds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHoverCardKindsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCard::Tests;
	Same(*this, TEXT("leggings"), Card(Leggings()),
		TEXT("Pathwarden Plate Leggings\nCovers Upper Legs, Lower Legs\n[Main]\nArmor Level = 120\n[Protections]\n0 Above Average {green} = 156\n1 Average = 120\n2 Average = 120\n")
		TEXT("3 Below Average {red} = 48\n4 Below Average {red} = 48\n5 Below Average {red} = 72\n6 Below Average {red} = 48\n7 Average = 120\n[Tags]\nAttuned | Bonded | Ivoryable\n")
		TEXT("[Spells]\nSpells | Spellcraft 100\nEndurance Self II\nImpenetrability II\nMana = 1,000 / 1,000 (1 point per 30 seconds)\n[Foot]\nValue = 1 | Burden = 2,000\n"));
	TestEqual(TEXT("leggings: the order"), Card(Leggings()).Order(), FString(TEXT("Main,Protections,Tags,Spells,Foot")));

	Same(*this, TEXT("tunic"), Card(Tunic()),
		TEXT("Dragon Lord's Tunic\nCovers Chest, Upper Arms, Lower Arms\n[Main]\nArmor Level = 320 {green}\n[Protections]\n0 Unparalleled {green} = 640 {green}\n1 Unparalleled {green} = 640 {green}\n")
		TEXT("2 Unparalleled {green} = 640 {green}\n3 Unparalleled {green} = 640 {green}\n4 Unparalleled {green} = 640 {green}\n5 Unparalleled {green} = 640 {green}\n")
		TEXT("6 Unparalleled {green} = 640 {green}\n7 Average = 320\n[Ratings]\nRatings\nDmg = 2 | Dmg Res = 1 | Crit Dmg = 1 | CDR = 1\nVitality = 7\n")
		TEXT("[Spells]\nSpells | Spellcraft 200\nMajor Sprint\nApprentice Messenger's Sprint Aptitude\nLegendary Invulnerability\nLegendary Coordination\n")
		TEXT("Mana = 3,392 / 3,650 (1 point per 30 seconds)\n[Requires]\nRequires\nArcane Lore to activate = 50 {green}\n[Enchantments]\nEnchantments | 8 active\n")
		TEXT("Banes (7), Impenetrability {green}\n[Foot]\nValue = 1,800 | Burden = 650\n"));
	TestEqual(TEXT("tunic: the order"), Card(Tunic()).Order(), FString(TEXT("Main,Protections,Ratings,Spells,Requires,Enchantments,Foot")));

	Same(*this, TEXT("staff"), Card(Staff()),
		FString(TEXT("Aquamarine Nether Staff\nCaster")) + Dot + TEXT("Aquamarine") + Dot + TEXT("Utterly flawless (8)\n[Main]\nNether Spell Damage\nvs. Monsters = +65.5% | vs. Players = ")
		+ TEXT("+32.7%")
		+ TEXT("\nMelee Defense = +71.0% {green}\nMana Conversion = +13% {green}\n[Properties]\nProperties\nFae Slayer = 2.2x Damage\nNether Rending = up to +150% Void Damage\n")
		TEXT("Crushing Blow = 3.25x Critical Damage\nBiting Strike = 33% Critical Chance\n[Tags]\nImbued | Tinkered: 17 | Crafted by Gvbz | Rubies: 4\n[Spells]\nSpells | Spellcraft 290\n")
		TEXT("Nether Bolt VII (cast on use)\nAura of Mystic's Blessing\nAdja's Blessing\nLegendary Spirit Thirst\nMana = 2,998 / 3,423 (1 point per 18 seconds)\n")
		TEXT("[Requires]\nRequires\nBase Void Magic to wield = 385 {green}\nArcane Lore to activate = 300 {green}\n[Enchantments]\nEnchantments | 1 active\nLegendary Spirit Thirst {green}\n")
		TEXT("[Foot]\nValue = 28,730 | Burden = 50\n"));

	Same(*this, TEXT("sword"), Card(Sword(false)),
		FString(TEXT("Peerless Sparking Atlan Sword\nSword")) + Dot + TEXT("Electric\n[Main]\nDamage = 10 - 20\nSpeed = Average (35)\nAttack Skill = +7%\nMelee Defense = +7.0%\n[Tags]\n")
		TEXT("Bonded | Cannot Be Sold\n[Spells]\nSpells | Spellcraft 100\nLightning Protection Self III\nEndurance Self III\nAura of Heart Seeker Self III\nAura of Defender Self III\n")
		TEXT("Aura of Blood Drinker Self III\nAura of Swift Killer Self III\nMana = 0 / 500 (1 point per 40 seconds)\n[Requires]\nRequires\nSword to activate = 200 {green}\n")
		TEXT("[Foot]\nValue = 5,000 | Burden = 450\n"));
	TestFalse(TEXT("sword without enchantments: no Enchantments section"), Card(Sword(false)).Has(ESection::Enchantments));

	Same(*this, TEXT("sword with enchantments"), Card(Sword(true)),
		FString(TEXT("Peerless Sparking Atlan Sword\nSword")) + Dot + TEXT("Electric\n[Main]\nDamage = 32 - 42 {green}\nSpeed = Fast (15) {green}\nAttack Skill = +27% {green}\n")
		TEXT("Melee Defense = +27.0% {green}\n[Tags]\nBonded | Cannot Be Sold\n[Spells]\nSpells | Spellcraft 100\nLightning Protection Self III\nEndurance Self III\n")
		TEXT("Aura of Heart Seeker Self III\nAura of Defender Self III\nAura of Blood Drinker Self III\nAura of Swift Killer Self III\n")
		TEXT("Mana = 0 / 500 (1 point per 40 seconds)\n[Requires]\nRequires\nSword to activate = 200 {green}\n[Enchantments]\nEnchantments | 4 active\n")
		TEXT("Heart Seeker, Defender, Blood Drinker, Swift Killer {green}\n[Foot]\nValue = 5,000 | Burden = 450\n"));

	Same(*this, TEXT("bow"), Card(Bow()),
		FString(TEXT("Pine War Bow\nBow")) + Dot + TEXT("Pine") + Dot + TEXT("Nearly flawless (6)\n[Main]\nDamage Modifier = +115%\nDamage Bonus = 0\nSpeed = Average (45)\nRange = 80 yds.\n")
		TEXT("Ammunition = Arrows\nMelee Defense = +4.0%\n[Tags]\nWhite Jade: 1\n[Spells]\nSpells | Spellcraft 103\nAura of Blood Drinker Self III\nMana = 594 / 700 (1 point per 40 seconds)\n")
		TEXT("[Requires]\nRequires\nBase Missile Weapons to wield = 250 {green}\nArcane Lore to activate = 41 {green}\nMissile Weapons to activate = 123 {green}\n")
		TEXT("[Foot]\nValue = 2,004 | Burden = 939\n"));

	Same(*this, TEXT("bracelet"), Card(Bracelet()),
		FString(TEXT("Sapphire Heavy Bracelet\nJewelry")) + Dot + TEXT("Sapphire") + Dot + TEXT("Utterly flawless (8)\n[Ratings]\nRatings\nHeal Boost = 1\n[Tags]\nFire Opals: 3\n[Spells]\n")
		TEXT("Spells | Spellcraft 326\nBlessing of the Blade Turner\nLegendary Deception Prowess\nLegendary Piercing Ward\nMana = 1,397 / 1,867 (1 point per 18 seconds)\n[Requires]\nRequires\n")
		TEXT("Level to wield = 180 {green}\nArcane Lore to activate = 358 {green}\n[Foot]\nValue = 37,734 | Burden = 150\n"));

	Same(*this, TEXT("essence"), Card(Essence()),
		TEXT("Legendary Hideslasher Essence\nEssence\n[Main]\nUses = 119 / 250\nCooldown = 45.0 seconds\n[Ratings]\nRatings\nDmg = 20 | Dmg Res = 20 | Crit = 20 | Crit Dmg = 20\n")
		TEXT("Crit Resist = 20 | CDR = 20\n[Requires]\nRequires\nLevel to use = 100 {green}\nSummoning to use = 615 {green}\nSpecialized Summoning {green}\n")
		TEXT("[Text]\nUse this essence to summon or dismiss your Legendary Hideslasher.\n[Foot]\nValue = 2 | Burden = 50\n"));

	Same(*this, TEXT("kit"), Card(ManaKit()),
		TEXT("Greater Mana Kit\nMana Kit\n[Main]\nBonus to Healing Skill = 200\nRestoration Bonus = 110%\nUses = 42 / 50\n[Tags]\nCannot Be Sold\n[Text]\n")
		TEXT("Use this item on a person to restore mana.\n[Foot]\nValue = 2,520 | Burden = 200\n"));

	Same(*this, TEXT("mana stone"), Card(Stone()),
		TEXT("Major Mana Stone\nMana Stone\n[Main]\nEfficiency = 300%\nChance of Destruction = 25%\n[Text]\nUse on a magic item to destroy that item and drain its Mana.\n")
		TEXT("[Foot]\nValue = 7,500 | Burden = 50\n"));

	Same(*this, TEXT("salvage"), Card(SteelSalvage()),
		FString(TEXT("Steel Salvage (100)\nSalvage")) + Dot + TEXT("Priceless (10.00)\n[Main]\nSalvaged From = 5 items\n[Tags]\nBonded\n[Text]\n") + SalvageText
		+ TEXT("\n[Foot]\nValue = 75,000 | Burden = 100\n"));

	// The taper: nothing but its head and its foot, with details or without.
	Same(*this, TEXT("taper"), Card(Taper(true)), TEXT("Prismatic Taper\nSpell Component\n[Foot]\nValue = 69,652 | Burden = 3,166\n"));
	Same(*this, TEXT("taper, simple"), Card(Taper(false)), TEXT("Prismatic Taper\nSpell Component\n[Foot]\nValue = 69,652 | Burden = 3,166\n"));
	TestTrue(TEXT("no details: the simple card"), Card(Taper(false)).bSimple && !Card(Taper(true)).bSimple);

	Same(*this, TEXT("spell"), BuildSpell(Deception()),
		TEXT("Incantation of Deception Mastery Self\nCreature Enchantment\n[Main]\nDifficulty = 400\nBase Mana = 80\nTarget = Self\nBase Duration = 90 minutes\n[Text]\n")
		TEXT("Increases the caster's Deception skill by 45 points.\nIngredients: Mana Scarab, Prismatic Taper (4) {muted}\n"));
	TestFalse(TEXT("a spell has no foot"), BuildSpell(Deception()).Has(ESection::Foot));
	// A spell cast at a target: its range in place of Target.
	const FSpell Bolt = SpellFromExamination(27, TEXT("Flame Bolt I"), TEXT("War Magic\nDifficulty: 1\nBase mana: 10\nRange: 5.0 m + 0.100 m per skill point\n\nShoots a bolt of flame."));
	TestTrue(TEXT("a bolt: Range, no Target, no Base Duration"), BuildSpell(Bolt).Describe().Contains(TEXT("Range = 5.0 m + 0.100 m per skill point"))
		&& !BuildSpell(Bolt).Describe().Contains(TEXT("Target")) && !BuildSpell(Bolt).Describe().Contains(TEXT("Base Duration")));
	TestEqual(TEXT("45 seconds"), DurationText(45.0), FString(TEXT("45 seconds")));
	TestEqual(TEXT("an hour"), DurationText(3600.0), FString(TEXT("60 minutes")));
	TestEqual(TEXT("1,234,567"), Number(1234567), FString(TEXT("1,234,567")));
	// The Enchantments line.
	TestEqual(TEXT("one bane keeps its name"), EnchantmentLine({TEXT("Blade Bane VI"), TEXT("Impenetrability VI")}), FString(TEXT("Blade Bane, Impenetrability")));
	TestEqual(TEXT("an aura's short name"), ShortEnchantment(TEXT("Aura of Blood Drinker Self VIII")), FString(TEXT("Blood Drinker")));
	// The character's auras name the line of a wielded weapon with raised values and no marked spell.
	{
		FItem It = Sword(true);
		TSharedPtr<FDetails> D = MakeShared<FDetails>(*It.Details);
		D->EnchantSpells.Reset();
		D->Spells.SetNum(6);
		D->SpellNames.SetNum(6);
		It.Details = D;
		FViewer V = Viewer();
		V.WeaponAuras = {TEXT("Aura of Infected Caress"), TEXT("Aura of Elysa's Sight")};
		const FCard C = BuildItem(It, V, Names());
		TestTrue(TEXT("the auras on the character"), C.Describe().Contains(TEXT("Enchantments | 2 active\nInfected Caress, Elysa's Sight {green}")));
		It.bWielded = false;
		TestFalse(TEXT("not wielded: none"), BuildItem(It, V, Names()).Has(ESection::Enchantments));
	}
	// Details from before the store change: seven protections, the nether one with the next appraisal.
	{
		FItem It = Leggings();
		TSharedPtr<FDetails> D = MakeShared<FDetails>(*It.Details);
		D->Format = 0;
		D->Nether = -1.0;
		It.Details = D;
		TestEqual(TEXT("old details: seven protections"), Card(It).Find(ESection::Protections)->Rows.Num(), 7);
	}
	return true;
}

// Green for a raised value and red for a lowered one; red and green in Requires; the ... cut; a long name on two lines; the text's limits.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHoverCardRulesTest, "ACE.Personal.UI.HoverCard.Rules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHoverCardRulesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCard::Tests;
	// The colors are the tooltip's and the card's own.
	TestTrue(TEXT("white, muted and gold are the tooltip's text colors"), FLinearColor(InkColor(EInk::White)) == PersonalUIText::Ink()
		&& FLinearColor(InkColor(EInk::Muted)) == PersonalUIText::InkMuted() && FLinearColor(InkColor(EInk::Gold)) == PersonalUIText::Gold100());
	TestTrue(TEXT("the rule is the thin line"), FLinearColor(LineColor()) == PersonalUIPaint::ThinLine());
	// A lowered value is red.
	{
		FItem It = Sword(true);
		TSharedPtr<FDetails> D = MakeShared<FDetails>(*It.Details);
		D->Raised[1] = 0x8u;
		It.Details = D;
		const FString Text = Card(It).Describe();
		TestTrue(TEXT("damage lowered: red; the others as usual"), Text.Contains(TEXT("Damage = 32 - 42 {red}")) && Text.Contains(TEXT("Speed = Fast (15)\n")));
	}
	// Requires: not met is red; no character, nothing is judged.
	{
		FViewer Weak = Viewer();
		Weak.Level = 50;
		Weak.Skills[SkLore].Current = 100;
		Weak.Skills[SkSummoning].Training = 2;
		Weak.Skills[SkSummoning].Current = 615;
		const FString Bracelet_ = BuildItem(Bracelet(), Weak, Names()).Describe();
		TestTrue(TEXT("level and lore not met: red"), Bracelet_.Contains(TEXT("Level to wield = 180 {red}")) && Bracelet_.Contains(TEXT("Arcane Lore to activate = 358 {red}")));
		const FString Essence_ = BuildItem(Essence(), Weak, Names()).Describe();
		TestTrue(TEXT("level red, skill met exactly green, trained only red"), Essence_.Contains(TEXT("Level to use = 100 {red}")) && Essence_.Contains(TEXT("Summoning to use = 615 {green}"))
			&& Essence_.Contains(TEXT("Specialized Summoning {red}")));
		const FString Staff_ = BuildItem(Staff(), Weak, Names()).Describe();
		TestTrue(TEXT("a base skill is judged without buffs"), Staff_.Contains(TEXT("Base Void Magic to wield = 385 {green}")));
		Weak.Skills[SkVoid].Base = 300;
		TestTrue(TEXT("base 300 of 385: red, though buffed 480"), BuildItem(Staff(), Weak, Names()).Describe().Contains(TEXT("Base Void Magic to wield = 385 {red}")));
		const FString None = BuildItem(Bracelet(), FViewer(), Names()).Describe();
		TestTrue(TEXT("no character: white"), None.Contains(TEXT("Level to wield = 180\n")) && None.Contains(TEXT("Arcane Lore to activate = 358\n")));
	}
	// The layout: a long name on two lines, the sub-line under them; a text too wide is cut with ...
	{
		const FLayout Short = Lay(Card(Leggings()), 100, FakeMeasure);
		const FLayout Long = Lay(BuildSpell(Deception()), 100, FakeMeasure);
		TestTrue(TEXT("a short name on one line"), Short.FindText(TEXT("Pathwarden Plate Leggings")) != nullptr);
		const FOp* First = Long.FindText(TEXT("Incantation of Deception Mastery"));
		const FOp* Second = Long.FindText(TEXT("Self"));
		const FOp* Sub = Long.FindText(TEXT("Creature Enchantment"));
		TestTrue(TEXT("a long name on two lines, 22 apart, the sub-line under them"), First && Second && Sub && Second->Rect.Min.Y - First->Rect.Min.Y == 22
			&& Sub->Rect.Min.Y - Second->Rect.Min.Y == 23 && Sub->Rect.Min.Y - Short.FindText(TEXT("Covers Upper Legs, Lower Legs"))->Rect.Min.Y == 22);
		TestEqual(TEXT("the card is 351 wide"), Short.Size.X, 351);
		TestEqual(TEXT("at 120%: 421 wide"), Lay(Card(Leggings()), 120, FakeMeasure).Size.X, 421);
		FItem It = Staff();
		It.Name = TEXT("An Extraordinarily Long Name That Does Not Fit On Two Lines Of The Card At All");
		const FLayout Cut = Lay(Card(It), 100, FakeMeasure);
		const TArray<FString> Texts = Cut.Texts();
		TestTrue(TEXT("a name too long for two lines ends with ..."), Texts.Num() > 1 && Texts[1].EndsWith(TEXT("...")) && FakeMeasure(Texts[1], EFont::Bold17) <= 275);
		int32 Past = 0;
		for (const FOp& Op : Cut.Ops)
		{
			Past += Op.Rect.Max.X > 351 - 14 + 1 || Op.Rect.Min.X < 13 ? 1 : 0;
		}
		TestEqual(TEXT("nothing runs past the card's 14 px margin"), Past, 0);
		// A spell's name too wide for its row is cut; its note stays.
		TSharedPtr<FDetails> D = MakeShared<FDetails>(*It.Details);
		D->SpellNames[0] = TEXT("A Spell With A Name That Is Much Too Long For The Row It Is Shown On");
		It.Details = D;
		const FLayout Row = Lay(Card(It), 100, FakeMeasure);
		const FOp* Name = Row.Ops.FindByPredicate([](const FOp& Op) { return Op.Kind == EOp::Text && Op.Text.StartsWith(TEXT("A Spell With")); });
		const FOp* Note = Row.FindText(TEXT("cast on use"));
		TestTrue(TEXT("the spell's name cut before its note"), Name && Note && Name->Text.EndsWith(TEXT("...")) && Name->Rect.Max.X < Note->Rect.Min.X);
		TestEqual(TEXT("Fit: a text that fits is kept"), Fit(TEXT("Short"), EFont::Regular13, 100, FakeMeasure), FString(TEXT("Short")));
		TestEqual(TEXT("Fit: cut with ..."), Fit(TEXT("Much too long for it"), EFont::Regular13, 60, FakeMeasure), FString(TEXT("Much t...")));
	}
	// The text: three lines on a card with Spells or protections, six on a short card; the last line that shows ends with ...
	{
		const FString Long = TEXT("One two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty ")
			TEXT("one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty ")
			TEXT("one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen twenty.");
		auto ParaLines = [&Long](FItem It)
		{
			TSharedPtr<FDetails> D = MakeShared<FDetails>(*It.Details);
			D->Strings.Add(14, Long);
			It.Details = D;
			const FCard C = Card(It);
			const FLayout L = Lay(C, 100, FakeMeasure);
			TArray<FString> Lines;
			bool bText = false;
			for (const FString& T : L.Texts())
			{
				bText |= T.StartsWith(TEXT("One two"));
				if (bText && T != TEXT("Value") && T != TEXT("Burden") && !T.IsNumeric() && !T.Contains(TEXT(",")))
				{
					Lines.Add(T);
				}
			}
			return Lines;
		};
		const TArray<FString> OnLong = ParaLines(Leggings());
		TestTrue(TEXT("with Spells and protections: three lines, the third ends with ..."), OnLong.Num() == 3 && OnLong[2].EndsWith(TEXT("...")) && !OnLong[1].EndsWith(TEXT("...")));
		const TArray<FString> OnShort = ParaLines(Stone());
		TestTrue(TEXT("a short card: six lines, the sixth ends with ..."), OnShort.Num() == 6 && OnShort[5].EndsWith(TEXT("...")));
		TestEqual(TEXT("the limits"), Card(Leggings()).Has(ESection::Text) ? 0 : TextLinesLong * 10 + TextLinesShort, 36);
		// A text that fits its lines is whole.
		const FLayout Whole = Lay(Card(SteelSalvage()), 100, FakeMeasure);
		TestTrue(TEXT("the salvage's text whole"), Whole.Texts().ContainsByPredicate([](const FString& T) { return T.EndsWith(TEXT("Covenant Armor.")); }));
	}
	// The simple card: the head and the foot, nothing else, and one rule (the foot's).
	{
		const FLayout Simple = Lay(Card(Taper(false)), 100, FakeMeasure);
		int32 Rules = 0;
		for (const FOp& Op : Simple.Ops)
		{
			Rules += Op.Kind == EOp::FadeRule || (Op.Kind == EOp::Fill && Op.Rect.Height() == 1) ? 1 : 0;
		}
		TestEqual(TEXT("one rule"), Rules, 1);
		TestEqual(TEXT("the simple card is 103 high"), Simple.Size.Y, 103);
		TestEqual(TEXT("its texts"), FString::Join(Simple.Texts(), TEXT("|")), FString(TEXT("Prismatic Taper|Spell Component|Value|69,652|Burden|3,166")));
	}
	// Where it goes: past the cursor at the right and below; left of the pointer at the right edge; moved up at the bottom; never on the pointer.
	{
		const FSlateRect Screen(0.f, 0.f, 3440.f, 1440.f);
		const FVector2D Offset(17.0, 30.0), Size(304.0, 420.0);
		TestEqual(TEXT("room: at the pointer plus the offset"), Place(FVector2D(1000, 500), Offset, Size, Screen), FVector2D(1017, 530));
		const FVector2D AtRight = Place(FVector2D(3300, 500), Offset, Size, Screen);
		TestTrue(TEXT("no room at the right: left of the pointer"), AtRight.X + Size.X < 3300 && AtRight.X + Size.X >= 3300 - 17 && AtRight.Y == 530);
		const FVector2D AtBottom = Place(FVector2D(1000, 1300), Offset, Size, Screen);
		TestTrue(TEXT("no room below: moved up, still right of the pointer"), AtBottom.Y == 1440 - 420 && AtBottom.X == 1017);
		const FVector2D Corner = Place(FVector2D(3400, 1400), Offset, Size, Screen);
		TestTrue(TEXT("the corner: left of the pointer and moved up, the pointer not covered"), Corner.X + Size.X < 3400 && Corner.Y == 1440 - 420);
	}
	return true;
}

// The simple card, then the full card in place when the details arrive; one request only. The three tooltip paths and the rows: the card
// with the option on, the tooltip (or nothing) with it off; a slot with no item, a macro's and a function's slot keep their tooltips.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHoverCardOpenTest, "ACE.Personal.UI.HoverCard.Open",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHoverCardOpenTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCard::Tests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate: skipped"));
		return true;
	}
	FScope Scope;
	TestTrue(TEXT("on at first"), IsOn() && IsInEffect());
	bool bStored = true;
	TestFalse(TEXT("nothing stored at first"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("HoverDescriptions"), bStored, GGameUserSettingsIni));
	// An item the client has no details of: the simple card and one quiet appraisal.
	Scope.Full_.Add(2, Tunic());
	FItem Bare = Tunic();
	Bare.Details.Reset();
	Scope.Items.Add(2, Bare);
	const TSharedRef<SPersonalUIPopupAnchor> Anchor = SNew(SPersonalUIPopupAnchor)[SNullWidget::NullWidget];
	TestTrue(TEXT("the card opens"), OpenItem(Anchor, 2, FVector2D(400, 300)));
	TSharedPtr<SPersonalUIHoverCard> Card = CardOn(Anchor);
	TestTrue(TEXT("the simple card"), Card.IsValid() && Card->GetCard().bSimple && Card->GetCard().Order() == TEXT("Foot") && Card->ItemGuid == 2);
	TestTrue(TEXT("it takes no clicks"), Card.IsValid() && Card->GetVisibility() == EVisibility::HitTestInvisible);
	TestTrue(TEXT("one request"), Scope.Requests.Num() == 1 && Scope.Requests[0] == 2 && IsWaiting(2) && NumRequests() == 1);
	const FIntPoint SimpleSize = Card.IsValid() ? Card->GetSizePx() : FIntPoint::ZeroValue;
	// Hovered again while the request is out: no second request.
	Anchor->Close();
	Scope.Clock += 1.0;
	OpenItem(Anchor, 2, FVector2D(400, 300));
	TestEqual(TEXT("hovered again while waiting: still one request"), Scope.Requests.Num(), 1);
	Card = CardOn(Anchor);
	const int32 BuildsBefore = Card.IsValid() ? Card->GetBuildCount() : 0;
	// A reply for another item changes nothing.
	FACEAppraisalInfo Other;
	Other.ObjectGuid = 77;
	Other.bSuccess = true;
	TakeReply(Other);
	TestEqual(TEXT("another item's reply: the card as it was"), Card.IsValid() ? Card->GetBuildCount() : -1, BuildsBefore);
	// The details arrive: the same card, laid out again as the full card.
	Scope.Clock += 0.4;
	FACEAppraisalInfo Reply;
	Reply.ObjectGuid = 2;
	Reply.bSuccess = true;
	TakeReply(Reply);
	TestTrue(TEXT("the same widget, now the full card"), Card.IsValid() && CardOn(Anchor) == Card && !Card->GetCard().bSimple
		&& Card->GetCard().Order() == TEXT("Main,Protections,Ratings,Spells,Requires,Enchantments,Foot") && Card->GetBuildCount() == BuildsBefore + 1);
	TestTrue(TEXT("and taller"), Card.IsValid() && Card->GetSizePx().Y > SimpleSize.Y && Card->GetSizePx().X == SimpleSize.X);
	TestTrue(TEXT("no longer waited for; the wait is 1.4 s"), !IsWaiting(2) && FMath::IsNearlyEqual(LastWaitSeconds(), 1.4, 0.001));
	// Hovered once more: the full card at once, no request.
	Anchor->Close();
	OpenItem(Anchor, 2, FVector2D(400, 300));
	TestTrue(TEXT("hovered once more: full at once, still one request"), CardOn(Anchor).IsValid() && !CardOn(Anchor)->GetCard().bSimple && Scope.Requests.Num() == 1);
	Anchor->Close();
	// A refused appraisal: the card stays simple and the item is not asked again.
	Scope.Items.Add(9, Taper(false));
	OpenItem(Anchor, 9, FVector2D(400, 300));
	FACEAppraisalInfo Refused;
	Refused.ObjectGuid = 9;
	TakeReply(Refused);
	Anchor->Close();
	Scope.Clock += 60.0;
	OpenItem(Anchor, 9, FVector2D(400, 300));
	TestTrue(TEXT("refused: simple, asked once"), CardOn(Anchor).IsValid() && CardOn(Anchor)->GetCard().bSimple && Scope.Requests.Num() == 2);
	Anchor->Close();
	// An item the client does not know: no card and no request.
	TestFalse(TEXT("an item that left: no card"), OpenItem(Anchor, 555, FVector2D(400, 300)));
	TestTrue(TEXT("and no request"), Scope.Requests.Num() == 2 && !Anchor->IsOpen());
	// An item with details: no request at all.
	Scope.Items.Add(3, Staff());
	OpenItem(Anchor, 3, FVector2D(400, 300));
	TestTrue(TEXT("details known: the full card, no request"), CardOn(Anchor).IsValid() && !CardOn(Anchor)->GetCard().bSimple && Scope.Requests.Num() == 2);
	Anchor->Close();
	// A spell.
	TestTrue(TEXT("a spell's card"), OpenSpell(Anchor, 2345, FVector2D(400, 300)) && CardOn(Anchor).IsValid() && CardOn(Anchor)->SpellId == 2345
		&& CardOn(Anchor)->GetCard().Order() == TEXT("Main,Text"));
	Anchor->Close();
	TestFalse(TEXT("a spell the table does not have: none"), OpenSpell(Anchor, 1, FVector2D(400, 300)));

	// Path 1: an item slot (loot, vendor, trade, salvage, House).
	const TSharedRef<SPersonalUIItemSlot> Slot = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).TooltipTitle(FText::FromString(TEXT("Aquamarine Nether Staff"))).HoverItem(3);
	const TSharedRef<SPersonalUIItemSlot> Plain = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).TooltipTitle(FText::FromString(TEXT("Smaller")));
	Slot->ShowTooltip(FVector2D(500, 400));
	Plain->ShowTooltip(FVector2D(500, 400));
	TestTrue(TEXT("on: an item slot shows the card"), CardOn(Slot->GetAnchor()).IsValid() && CardOn(Slot->GetAnchor())->ItemGuid == 3);
	TestEqual(TEXT("on: a slot with no item (a macro's icon, a function's cell) keeps its tooltip"), PopupType(Plain->GetAnchor()), FString(TEXT("SPersonalUITooltip")));
	Slot->GetAnchor()->Close();
	Plain->GetAnchor()->Close();
	// Path 2: the Backpack's, the pack windows' and the equipment places' host.
	const TSharedRef<FPersonalUIBackpackSlotHost> Host = MakeShared<FPersonalUIBackpackSlotHost>();
	Host->TipAnchor = SNew(SPersonalUIPopupAnchor)[SNullWidget::NullWidget];
	const TSharedRef<SWidget> Piece = SNew(SBox);
	Host->AddTip(Piece, TEXT("Aquamarine Nether Staff"));
	Host->AddTipItem(Piece, 3);
	TestEqual(TEXT("the piece's item"), Host->TipItemFor(Piece), 3);
	Host->OpenTipOrCard(TEXT("Aquamarine Nether Staff"), Host->TipItemFor(Piece), FVector2D(500, 400));
	TestTrue(TEXT("on: the Backpack's host shows the card, and it counts as the open tooltip"), CardOn(Host->TipAnchor).IsValid() && Host->GetOpenTipText() == TEXT("Aquamarine Nether Staff"));
	Host->CloseTip();
	TestFalse(TEXT("closed as a tooltip"), Host->TipAnchor->IsOpen());
	Host->OpenTipOrCard(TEXT("Sort by: Type"), 0, FVector2D(500, 400));
	TestEqual(TEXT("on: a piece with no item keeps its tooltip"), PopupType(Host->TipAnchor), FString(TEXT("SPersonalUITooltip")));
	Host->CloseTip();
	// Path 3: the Shortcut Menu's and the Auxiliary Menu's slots: an item and a spell; a macro, a function and an item not carried keep theirs.
	{
		namespace SW = PersonalUIShortcutBarsWidgets;
		PersonalUIShortcuts::FSlot S;
		S.Kind = PersonalUIShortcuts::EKind::Item;
		TestTrue(TEXT("an item slot: its carried item"), SW::CardOf(S, 3).Item == 3 && SW::CardOf(S, 3).Spell == 0);
		TestTrue(TEXT("an item not carried: nothing"), SW::CardOf(S, 0).Item == 0);
		S.Kind = PersonalUIShortcuts::EKind::Spell;
		S.Spell = 2345;
		TestTrue(TEXT("a spell slot: its spell"), SW::CardOf(S, 0).Spell == 2345 && SW::CardOf(S, 0).Item == 0);
		for (const PersonalUIShortcuts::EKind Kind : {PersonalUIShortcuts::EKind::Macro, PersonalUIShortcuts::EKind::Melee, PersonalUIShortcuts::EKind::Missile,
			PersonalUIShortcuts::EKind::Self, PersonalUIShortcuts::EKind::Wand, PersonalUIShortcuts::EKind::Changer, PersonalUIShortcuts::EKind::Buffs,
			PersonalUIShortcuts::EKind::HealthRecovery, PersonalUIShortcuts::EKind::Summon, PersonalUIShortcuts::EKind::Empty})
		{
			S.Kind = Kind;
			TestTrue(FString::Printf(TEXT("%s: no card"), PersonalUIShortcuts::KindName(Kind)), SW::CardOf(S, 3).Item == 0 && SW::CardOf(S, 3).Spell == 0);
		}
	}
	// The Spellbook's and the effects window's rows: the spell's card after half a second on a row; gone when the pointer leaves.
	{
		const TSharedRef<SPersonalUIPopupAnchor> Rows = SNew(SPersonalUIPopupAnchor)[SNullWidget::NullWidget];
		FRowRest Rest;
		Rest.Tick(Rows, 2345, 10.0);
		Rest.Tick(Rows, 2345, 10.4);
		TestFalse(TEXT("0.4 s on a row: nothing yet"), Rows->IsOpen());
		Rest.Tick(Rows, 2345, 10.5);
		TestTrue(TEXT("half a second: the spell's card"), CardOn(Rows).IsValid() && CardOn(Rows)->SpellId == 2345 && Rest.IsOpen());
		Rest.Tick(Rows, 2345, 11.0);
		TestTrue(TEXT("it stays while the pointer rests"), CardOn(Rows).IsValid());
		Rest.Tick(Rows, 0, 11.1);
		TestTrue(TEXT("the pointer left: closed"), !Rows->IsOpen() && !Rest.IsOpen());
	}

	// The option off: every path shows today's tooltip, the rows nothing, and nothing is asked.
	SetOn(false, TEXT("test"));
	TestTrue(TEXT("stored under [Personal.UI] HoverDescriptions"), GConfig->GetBool(TEXT("Personal.UI"), TEXT("HoverDescriptions"), bStored, GGameUserSettingsIni) && !bStored);
	TestFalse(TEXT("off: not in effect"), IsInEffect());
	const int32 RequestsOff = Scope.Requests.Num();
	Scope.Items.Add(12, Taper(false));
	const TSharedRef<SPersonalUIItemSlot> OffSlot = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).TooltipTitle(FText::FromString(TEXT("Prismatic Taper"))).HoverItem(12);
	OffSlot->ShowTooltip(FVector2D(500, 400));
	TestEqual(TEXT("off: an item slot shows its tooltip"), PopupType(OffSlot->GetAnchor()), FString(TEXT("SPersonalUITooltip")));
	OffSlot->GetAnchor()->Close();
	Host->OpenTipOrCard(TEXT("Prismatic Taper"), 12, FVector2D(500, 400));
	TestEqual(TEXT("off: the Backpack's host shows its tooltip"), PopupType(Host->TipAnchor), FString(TEXT("SPersonalUITooltip")));
	Host->CloseTip();
	TestFalse(TEXT("off: no card for an item"), OpenItem(Anchor, 3, FVector2D(400, 300)));
	TestFalse(TEXT("off: no card for a spell (the Shortcut Menu's slot shows its tooltip)"), OpenSpell(Anchor, 2345, FVector2D(400, 300)));
	{
		const TSharedRef<SPersonalUIPopupAnchor> Rows = SNew(SPersonalUIPopupAnchor)[SNullWidget::NullWidget];
		FRowRest Rest;
		Rest.Tick(Rows, 2345, 20.0);
		Rest.Tick(Rows, 2345, 21.0);
		TestFalse(TEXT("off: a spell's row shows nothing"), Rows->IsOpen());
	}
	TestEqual(TEXT("off: nothing asked"), Scope.Requests.Num(), RequestsOff);
	// The new interface off: not in effect either.
	SetOn(true, TEXT("test"));
	SetNewInterfaceForTests(false);
	TestFalse(TEXT("the new interface off: not in effect"), IsInEffect());
	SetNewInterfaceForTests(true);
	// Config's Defaults: on.
	SetOn(false, TEXT("test"));
	TestTrue(TEXT("Defaults: on again"), SetDefault() && IsOn());
	TestFalse(TEXT("Defaults with it on: nothing to do"), SetDefault());
	// The option's row: in User Interface Options, directly after Scrolling Combat Text.
	{
		const TSharedRef<SPersonalUISettingsPage> Page = SNew(SPersonalUISettingsPage).Page(EPersonalUISettingsPage::Config);
		TestTrue(TEXT("Config: the check box Hover Descriptions"), Page->GetCheck(TEXT("Hover Descriptions")).IsValid());
	}
	// The cost: a card is laid out when it opens and when its details change, never when it is painted.
	{
		const TSharedRef<SPersonalUIHoverCard> Big = SNew(SPersonalUIHoverCard, PersonalUIHoverCard::Tests::Card(Tunic())).Step(100);
		double Sum = 0.0;
		for (int32 I = 0; I < 20; ++I)
		{
			Big->SetCard(PersonalUIHoverCard::Tests::Card(Tunic()));
			Sum += Big->GetLastBuildMs();
		}
		AddInfo(FString::Printf(TEXT("the tunic's card: %d by %d px, %d pieces, laid out in %.3f ms on average of 20"), Big->GetSizePx().X, Big->GetSizePx().Y,
			Big->GetLayout().Ops.Num(), Sum / 20.0));
		TestEqual(TEXT("laid out once at the start and once per new card"), Big->GetBuildCount(), 21);
		TestFalse(TEXT("the card does not tick"), Big->GetCanTick());
	}
	return true;
}

// The store change: an old file loads, the new pass asks its items again and the reply fills the three things; another character's old
// file stays readable; a new file is version 2 and reads back the same.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHoverCardStoreTest, "ACE.Personal.UI.HoverCard.Store",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHoverCardStoreTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIItemDb;
	const FString Folder = FPaths::ProjectSavedDir() / TEXT("Automation/ItemDb") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Store::SetRootForTests(Folder);
	SetUnixNowForTests(1765700000);
	ResetForTests();
	PersonalUIFeatures::ResetForTests(true);
	ON_SCOPE_EXIT
	{
		SetSessionForTests(FString(), FString());
		PersonalUIFeatures::ResetForTests(false);
		Store::WaitForSaves();
		ResetForTests();
		SetUnixNowForTests({});
		Store::SetRootForTests(FString());
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
	};
	TestEqual(TEXT("the file's version is 2"), FileVersion, 2);
	// A file as written before the change: version 1, an armor piece with its details and one item without.
	auto OldFile = [](const TCHAR* Character)
	{
		return FString::Printf(TEXT("{\"version\":1,\"server\":\"ace-test\",\"character\":\"%s\",\"updated\":5,\"imported\":false,\"count\":2,\"items\":[")
			TEXT("{\"id\":513,\"name\":\"Steel Breastplate\",\"class\":2,\"wcid\":1,\"icon\":100,\"stack\":1,\"place\":\"worn\",\"slot\":512,\"seen\":5,\"wantsDetails\":true,\"appraised\":5,")
			TEXT("\"details\":{\"int\":{\"28\":450},\"float\":{\"167772160\":1.5},\"spells\":[1483],\"spellNames\":[\"Impenetrability VI\"]}},")
			TEXT("{\"id\":514,\"name\":\"Pyreal\",\"class\":7,\"wcid\":273,\"icon\":101,\"stack\":50,\"place\":\"pack\",\"container\":1,\"seen\":5}],\"storages\":[]}"), Character);
	};
	FCharacter Old;
	FString Error;
	TestTrue(TEXT("a version 1 file is read"), Store::FromJson(OldFile(TEXT("Gvbz")), Old, Error) && Old.Items.Num() == 2);
	if (Old.Items.Num() == 2)
	{
		const FItem& Plate = Old.Items[0];
		TestTrue(TEXT("its details are kept"), Plate.HasDetails() && Plate.Details->Ints.FindRef(28) == 450 && Plate.Details->Spells.Num() == 1);
		TestTrue(TEXT("they are from before: no nether, no words, no marks"), !Plate.Details->HasHoverData() && Plate.Details->Nether < 0.0 && Plate.Details->EnchantSpells.IsEmpty());
		TestTrue(TEXT("so the item is appraised once more"), Plate.bStale && Plate.NeedsAppraisal());
		TestFalse(TEXT("an item that wants no details is not"), Old.Items[1].NeedsAppraisal());
	}
	FCharacter Bad;
	TestFalse(TEXT("a version 3 file is refused"), Store::FromJson(OldFile(TEXT("Gvbz")).Replace(TEXT("\"version\":1"), TEXT("\"version\":3")), Bad, Error));
	// Both characters' files as old files on disk.
	for (const TCHAR* Name : {TEXT("Gvbz"), TEXT("Testgoon")})
	{
		const FString Path = Store::PathOf(TEXT("ace-test"), Name);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		FFileHelper::SaveStringToFile(OldFile(Name), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	SetSessionForTests(TEXT("ace-test"), TEXT("Gvbz"));
	FCharacter* C = CurrentForTests();
	TestTrue(TEXT("the logged-in character's old file loads"), C && C->Items.Num() == 2);
	FCharacter Other;
	TestTrue(TEXT("another character's old file stays readable"), GetCharacter(TEXT("Testgoon"), Other) && Other.Items.Num() == 2 && Other.Items[0].HasDetails());
	if (!C || C->Items.Num() != 2)
	{
		return true;
	}
	// The new pass: the queue asks the stored item again, at its usual pace.
	TArray<int32> Sent;
	auto Send = [&Sent](int32 Guid) { Sent.Add(Guid); };
	StepForTests(1000.0, {}, Send);
	TestTrue(TEXT("the new pass asks the old item"), Sent.Num() == 1 && Sent[0] == 513);
	StepForTests(1000.5, {}, Send);
	TestEqual(TEXT("one a second"), Sent.Num(), 1);
	FACEAppraisalInfo Info;
	Info.ObjectGuid = 513;
	Info.bSuccess = true;
	Info.IntProperties.Add(28, 450);
	// The wire's order: slash, pierce, bludgeon, cold, fire, acid, nether, electric.
	Info.ArmorResistances = {1.5f, 1.f, 1.f, .5f, .5f, .5f, 1.25f, .5f};
	Info.ArmorEnchantments = int32(0x00030003);
	Info.WeaponEnchantments = 0x8;
	Info.ResistanceEnchantments = int32(0x10001000);
	Info.SpellBookEntries = {1483, int32(0x80000000u | 1486u)};
	Info.SpellIds = {1483, 1486};
	TakeReplyForTests(Info);
	const FItem* Plate = C->FindItem(513);
	TestTrue(TEXT("the reply fills the three things"), Plate && Plate->Details.IsValid() && Plate->Details->HasHoverData() && FMath::IsNearlyEqual(Plate->Details->Nether, 1.25)
		&& Plate->Details->Raised[0] == 0x00030003u && Plate->Details->Raised[1] == 0x8u && Plate->Details->Raised[2] == 0x10001000u
		&& Plate->Details->EnchantSpells.Num() == 1 && Plate->Details->EnchantSpells[0] == 1486 && Plate->Details->Spells.Num() == 2);
	TestTrue(TEXT("and it is not asked again"), Plate && !Plate->bStale && !Plate->NeedsAppraisal());
	StepForTests(1010.0, {}, Send);
	TestEqual(TEXT("the pass is done"), Sent.Num(), 1);
	// Written as version 2, and read back the same.
	const FString Text = Store::ToJson(*C);
	TestTrue(TEXT("written as version 2 with the three things"), Text.Contains(TEXT("\"version\":2")) && Text.Contains(TEXT("\"nether\":1.25")) && Text.Contains(TEXT("\"raised\":[196611,8,268439552]"))
		&& Text.Contains(TEXT("\"enchantSpells\":[1486]")) && Text.Contains(TEXT("\"format\":2")));
	FCharacter Back;
	TestTrue(TEXT("read back"), Store::FromJson(Text, Back, Error) && Back.Items.Num() == 2);
	if (Back.Items.Num() == 2 && Plate)
	{
		TestTrue(TEXT("the same details, and not asked again"), Back.Items[0].Details.IsValid() && *Back.Items[0].Details == *Plate->Details && !Back.Items[0].NeedsAppraisal());
	}
	return true;
}

// --- Prompt 2 (2026-12-14): the fixes to the card, holding Shift, the short effect lines ----------------------------------------

namespace PersonalUIHoverCard::Tests
{
	constexpr int32 SkMeleeDefense = 6;

	/** The names gvbz's two items need beside Names(): Melee Defense, the Fae slayer of creature type 18, the Adept's set. */
	FNames GvbzNames()
	{
		FNames N = Names();
		N.Skill = [](int32 Id)
		{
			return FString(Id == SkMeleeDefense ? TEXT("Melee Defense") : Id == SkLore ? TEXT("Arcane Lore") : Id == SkVoid ? TEXT("Void Magic") : TEXT(""));
		};
		N.Material = [](int32 Id) { return FString(Id == 13 ? TEXT("Aquamarine") : Id == MatRuby ? TEXT("Ruby") : TEXT("")); };
		N.Slayer = [](int32 Type) { return FString(Type == 18 ? TEXT("Fae Slayer") : TEXT("")); };
		N.Set = [](int32 Set) { return FString(Set == 14 ? TEXT("Adept's") : TEXT("")); };
		return N;
	}

	FViewer GvbzViewer()
	{
		FViewer V = Viewer();
		V.Skills.Add(SkMeleeDefense, {500, 400, 3});
		// His own auras, active on the character (Conquest marks only the staff's own spell on the staff).
		V.WeaponAuras = {TEXT("Aura of Incantation of Spirit Drinker Self"), TEXT("Aura of Incantation of Defender Self")};
		V.WeaponAuraIds = {7001, 7002};
		return V;
	}

	const TCHAR* const BootsText = TEXT("PVE Ratings: - PvE Crit Damage Rating: +1");
	const TCHAR* const StaffText = TEXT("Property Details: - Fae Slayer: 2.2x Dmg - Biting Strike (Secondary): 33% Crit Chance - Crushing Blow (Secondary): 3.25x Crit Dmg")
		TEXT(" - Void Rending: Up to +150% Void Dmg (vuln, skill based) (life augs: +153%)");

	/** gvbz's Gromnie Hide Alduressa Boots (Conquest, his item database of 2026-12-14; the mock-up script's boots). */
	FItem GvbzBoots(const TCHAR* Text = BootsText)
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		Protections(*D, 934, 2.f, 2.f, 2.f, 2.f, 2.f, 2.f, 2.f, 1.f);
		D->Raised[0] = 0x00FF00FFu;
		D->Ints.Add(4, 65536);
		D->Ints.Add(105, 6);
		D->Ints.Add(109, 202);
		D->Ints.Add(115, 390);
		D->Ints.Add(176, SkMeleeDefense);
		D->Ints.Add(158, 7);
		D->Ints.Add(159, 1);
		D->Ints.Add(160, 180);
		D->Ints.Add(171, 19);
		D->Ints.Add(172, 7);
		D->Ints.Add(177, 2);
		D->Ints.Add(178, MatRuby);
		D->Ints.Add(179, 4096);
		D->Ints.Add(265, 14);
		D->Ints.Add(375, 1);
		D->Ints.Add(379, 5);
		D->Ints.Add(9364, 1);
		D->Bools.Add(100, true);
		D->Strings.Add(14, Text);
		D->Strings.Add(16, TEXT("Alduressa Boots of Coordination"));
		Spells(*D, {{2092, TEXT("Olthoi's Bane")}, {2110, TEXT("Astyrrian's Bane")}, {4297, TEXT("Incantation of Coordination Self")}, {4401, TEXT("Incantation of Flame Bane")},
			{4407, TEXT("Incantation of Impenetrability")}, {4412, TEXT("Incantation of Piercing Bane")}, {6060, TEXT("Legendary Life Magic Aptitude")}, {6105, TEXT("Legendary Focus")},
			{4391, TEXT("Incantation of Acid Bane")}, {4409, TEXT("Incantation of Lightning Bane")}, {4393, TEXT("Incantation of Blade Bane")}, {4397, TEXT("Incantation of Bludgeon Bane")},
			{4401, TEXT("Incantation of Flame Bane")}, {4403, TEXT("Incantation of Frost Bane")}, {4407, TEXT("Incantation of Impenetrability")}, {4412, TEXT("Incantation of Piercing Bane")}});
		D->EnchantSpells = {4391, 4409, 4393, 4397, 4401, 4403, 4407, 4412};
		Mana(*D, 370, 173, 747, 15);
		return Item(20, TEXT("Gromnie Hide Alduressa Boots"), Armor, 29424, 228, D);
	}

	/** gvbz's Aquamarine Nether Staff as Conquest sends it: the slayer without its bonus, the properties in its text, his auras not marked. */
	FItem GvbzStaff(const TCHAR* Text = StaffText)
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		D->Ints.Add(45, 1024);
		D->Ints.Add(105, 8);
		D->Ints.Add(109, 300);
		D->Ints.Add(158, 2);
		D->Ints.Add(159, SkVoid);
		D->Ints.Add(160, 385);
		D->Ints.Add(166, 18);
		D->Ints.Add(171, 17);
		D->Ints.Add(172, 7);
		D->Ints.Add(177, 4);
		D->Ints.Add(178, MatRuby);
		D->Ints.Add(179, 16384);
		D->Floats.Add(29, 1.7100000119209289);
		D->Floats.Add(136, 2.25);
		D->Floats.Add(144, 0.1290000057220459);
		D->Floats.Add(147, 0.33);
		D->Floats.Add(152, 1.6549999880790711);
		D->Raised[1] = 131074u;
		D->Raised[2] = 805318751u;
		D->Strings.Add(14, Text);
		D->Strings.Add(16, TEXT("Nether Staff of Nether Bolt"));
		D->Strings.Add(25, TEXT("Gvbz"));
		Spells(*D, {{5355, TEXT("Nether Bolt VII")}, {2117, TEXT("Aura of Mystic's Blessing")}, {2215, TEXT("Adja's Blessing")}, {6098, TEXT("Legendary Spirit Thirst")},
			{6098, TEXT("Legendary Spirit Thirst")}});
		D->EnchantSpells = {6098};
		Mana(*D, 290, 2965, 3423, 18);
		FItem It = Item(21, TEXT("Aquamarine Nether Staff"), Caster, 28730, 50, D);
		It.Material = 13;
		It.UseSpell = 5355;
		It.bWielded = true;
		return It;
	}

	FCard GvbzCard(const FItem& It)
	{
		return BuildItem(It, GvbzViewer(), GvbzNames());
	}

	/** A copy of an item with its details changed. */
	FItem With(FItem It, TFunctionRef<void(FDetails&)> Change)
	{
		TSharedPtr<FDetails> D = MakeShared<FDetails>(*It.Details);
		Change(*D);
		It.Details = D;
		return It;
	}

	/** The cells' plates of a layout at 100% (42 px high). */
	TArray<FIntRect> CellPlates(const FLayout& L)
	{
		TArray<FIntRect> Cells;
		for (const FOp& Op : L.Ops)
		{
			if (Op.Kind == EOp::Plate && Op.Rect.Height() == 42)
			{
				Cells.Add(Op.Rect);
			}
		}
		return Cells;
	}
}

// Step 2's fixes, one each: the text that repeats the name, Requires, the protection colors, Item Level, the hovered row, the sizes, the
// Ratings cells, the ratings and properties of the text, no enchantment note, the auras of a wielded caster.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHoverCardFixesTest, "ACE.Personal.UI.HoverCard.Fixes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHoverCardFixesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCard::Tests;
	// gvbz's two items whole, as the mock-up of the scaled card has them.
	Same(*this, TEXT("gvbz's boots"), GvbzCard(GvbzBoots()),
		TEXT("Gromnie Hide Alduressa Boots\nCovers Feet\n[Main]\nArmor Level = 934 {green}\n[Protections]\n0 Unparalleled {green} = 1,868 {green}\n1 Unparalleled {green} = 1,868 {green}\n")
		TEXT("2 Unparalleled {green} = 1,868 {green}\n3 Unparalleled {green} = 1,868 {green}\n4 Unparalleled {green} = 1,868 {green}\n5 Unparalleled {green} = 1,868 {green}\n")
		TEXT("6 Unparalleled {green} = 1,868 {green}\n7 Average = 934\n[Ratings]\nRatings\nCrit Dmg = 1 | CDR = 1 | Vitality = 5\n[Properties]\nProperties\nMagic Defense = +1\n")
		TEXT("[Tags]\nDyeable | Imbued | Tinkered: 19 | Rubies: 2 | Set: Adept's\n[Spells]\nSpells | Spellcraft 370\nOlthoi's Bane\nAstyrrian's Bane\nIncantation of Coordination Self\n")
		TEXT("Incantation of Flame Bane\nIncantation of Impenetrability\nIncantation of Piercing Bane\nLegendary Life Magic Aptitude\nLegendary Focus\n")
		TEXT("Mana = 173 / 747 (1 point per 15 seconds)\n[Requires]\nRequires\nLevel to wield = 180 {green}\nArcane Lore to activate = 202 {green}\nMelee Defense to activate = 390 {green}\n")
		TEXT("[Enchantments]\nEnchantments | 8 active\nBanes (7), Impenetrability {green}\n[Foot]\nValue = 29,424 | Burden = 228\n"));
	Same(*this, TEXT("gvbz's staff"), GvbzCard(GvbzStaff()),
		FString(TEXT("Aquamarine Nether Staff\nCaster")) + Dot + TEXT("Aquamarine") + Dot + TEXT("Utterly flawless (8)\n[Main]\nNether Spell Damage\n")
		+ TEXT("vs. Monsters = +65.5% {green} | vs. Players = +32.7% {green}\nMelee Defense = +71.0% {green}\nMana Conversion = +13% {green}\n[Properties]\nProperties\n")
		TEXT("Fae Slayer = 2.2x Damage\nNether Rending = up to +150% Void Damage\nCrushing Blow = 3.25x Critical Damage\nBiting Strike = 33% Critical Chance\n")
		TEXT("[Tags]\nImbued | Tinkered: 17 | Crafted by Gvbz | Rubies: 4\n[Spells]\nSpells | Spellcraft 290\nNether Bolt VII (cast on use)\nAura of Mystic's Blessing\nAdja's Blessing\n")
		TEXT("Legendary Spirit Thirst\nMana = 2,965 / 3,423 (1 point per 18 seconds)\n[Requires]\nRequires\nBase Void Magic to wield = 385 {green}\nArcane Lore to activate = 300 {green}\n")
		TEXT("[Enchantments]\nEnchantments | 3 active\nLegendary Spirit Thirst, Spirit Drinker, Defender {green}\n[Foot]\nValue = 28,730 | Burden = 50\n"));

	// No text that repeats the card: the Sword of Lost Light's long description is its name with The and a period.
	{
		FItem Lost = With(Sword(false), [](FDetails& D) { D.Strings.Add(16, TEXT("The Sword of Lost Light.")); });
		Lost.Name = TEXT("Sword of Lost Light");
		const FCard C = Card(Lost);
		TestFalse(TEXT("a text that is only the name: no Text section"), C.Has(ESection::Text));
		TestTrue(TEXT("the card ends with Requires, then the foot"), C.Order().EndsWith(TEXT("Requires,Foot")));
		TestTrue(TEXT("RepeatsName: case, The, A and the period do not count"), RepeatsName(TEXT("The Sword of Lost Light."), TEXT("Sword of Lost Light"))
			&& RepeatsName(TEXT("a sword of lost light"), TEXT("Sword of Lost Light")) && RepeatsName(TEXT("Sword of Lost Light"), TEXT("The Sword of Lost Light")));
		TestFalse(TEXT("RepeatsName: a text that says more"), RepeatsName(TEXT("The Sword of Lost Light, forged in Ayan Baqur."), TEXT("Sword of Lost Light")));
		TestFalse(TEXT("RepeatsName: an empty text"), RepeatsName(TEXT(""), TEXT("")));
		Lost = With(Lost, [](FDetails& D) { D.Strings.Add(16, TEXT("A magnificent blade, infused with light.")); });
		TestTrue(TEXT("a text that says more stays"), Card(Lost).Describe().Contains(TEXT("[Text]\nA magnificent blade, infused with light.\n")));
	}
	// Requires: no need for a skill without a name, no skill limit without a skill, one Level to wield row with the higher level.
	{
		const FItem Nameless = With(Bow(), [](FDetails& D)
		{
			// Skills 2 and 11: the client's table has no name for them.
			D.Ints.Add(159, 2);
			D.Ints.Add(176, 11);
		});
		FNames NoSword = Names();
		NoSword.Skill = [](int32 Id) { return FString(Id == SkLore ? TEXT("Arcane Lore") : TEXT("")); };
		const FString Text = BuildItem(Nameless, Viewer(), NoSword).Describe();
		TestTrue(TEXT("skills without a name: only the lore need is left"), Text.Contains(TEXT("[Requires]\nRequires\nArcane Lore to activate = 41 {green}\n[Foot]")));
		TestFalse(TEXT("no Skill <n> label"), Text.Contains(TEXT("Skill ")));
		const FItem NoSkill = With(Bow(), [](FDetails& D) { D.Ints.Remove(176); });
		TestFalse(TEXT("a skill limit with no skill: not shown"), Card(NoSkill).Describe().Contains(TEXT("to activate = 123")));
		TestTrue(TEXT("with its skill: shown"), Card(Bow()).Describe().Contains(TEXT("Missile Weapons to activate = 123 {green}")));
		const FItem TwoLevels = With(Bracelet(), [](FDetails& D) { D.Ints.Add(86, 150); });
		const FString Levels = Card(TwoLevels).Describe();
		TestTrue(TEXT("a level limit of 150 and a wield requirement of 180: one row, 180"), Levels.Contains(TEXT("Level to wield = 180 {green}\n"))
			&& Levels.Find(TEXT("Level to wield")) == Levels.Find(TEXT("Level to wield"), ESearchCase::CaseSensitive, ESearchDir::FromEnd));
		const FItem Higher = With(Bracelet(), [](FDetails& D) { D.Ints.Add(86, 200); });
		TestTrue(TEXT("the limit higher: 200"), Card(Higher).Describe().Contains(TEXT("Level to wield = 200 {green}\n")) && !Card(Higher).Describe().Contains(TEXT("= 180")));
	}
	// Protection colors: the word by its rating; the number green only when an enchantment raised that protection.
	{
		// The Nexus Celdon Breastplate from /ci: good protections, nothing cast on it.
		TSharedPtr<FDetails> D = MakeShared<FDetails>();
		Protections(*D, 260, 1.3f, 1.f, .6f, 1.3f, 1.3f, 1.f, 1.f, 1.f);
		const FItem Plate = Item(30, TEXT("Nexus Celdon Breastplate"), Armor, 4000, 2200, D);
		const FString Plain = Card(Plate).Describe();
		TestTrue(TEXT("no enchantment: a green word with a white number"), Plain.Contains(TEXT("0 Above Average {green} = 338\n")) && Plain.Contains(TEXT("3 Above Average {green} = 338\n")));
		TestTrue(TEXT("Average white, Below Average red, their numbers white"), Plain.Contains(TEXT("1 Average = 260\n")) && Plain.Contains(TEXT("2 Below Average {red} = 156\n")));
		TestFalse(TEXT("no green number without an enchantment"), Plain.Contains(TEXT("= 338 {green}")));
		// Blade Bane on it: slashing raised (its bit, and for the better); a lowered one (a lure) stays white.
		const FItem Baned = With(Plate, [](FDetails& X) { X.Raised[0] = 0x2u | (0x2u << 16) | 0x4u; });
		const FString Raised_ = Card(Baned).Describe();
		TestTrue(TEXT("raised by an enchantment: the number green"), Raised_.Contains(TEXT("0 Above Average {green} = 338 {green}\n")));
		TestTrue(TEXT("lowered by one: white; untouched: white"), Raised_.Contains(TEXT("1 Average = 260\n")) && Raised_.Contains(TEXT("3 Above Average {green} = 338\n")));
	}
	// Item Level: the level and its maximum as the examine window gives them, the last of the main figures; no Item XP.
	{
		const FItem Wand = With(Staff(), [](FDetails& D)
		{
			D.Ints.Add(319, 5);
			D.Ints.Add(320, 2);
			D.Int64s.Add(5, 1000);
			D.Int64s.Add(4, 3500);
		});
		const FCard C = Card(Wand);
		const FSection* Main = C.Find(ESection::Main);
		TestTrue(TEXT("the doubling scheme, 3,500 of base 1,000: Item Level 2 / 5, the last row of the main figures"), Main && Main->Rows.Num() > 0
			&& Main->Rows.Last().Label == TEXT("Item Level") && Main->Rows.Last().Value == TEXT("2 / 5"));
		TestFalse(TEXT("no Item XP row"), C.Describe().Contains(TEXT("Item XP")));
		FDetails L;
		L.Ints.Add(319, 5);
		L.Int64s.Add(5, 1000);
		L.Int64s.Add(4, 3500);
		L.Ints.Add(320, 1);
		TestEqual(TEXT("the same for every level: 3 / 5"), ItemLevelText(L), FString(TEXT("3 / 5")));
		L.Ints.Add(320, 3);
		TestEqual(TEXT("a level more each time: 2 / 5"), ItemLevelText(L), FString(TEXT("2 / 5")));
		L.Int64s.Add(4, 99999999);
		TestEqual(TEXT("past the maximum: 5 / 5"), ItemLevelText(L), FString(TEXT("5 / 5")));
		L.Int64s.Add(4, 0);
		TestEqual(TEXT("no experience yet: 0 / 5"), ItemLevelText(L), FString(TEXT("0 / 5")));
		TestTrue(TEXT("an item that gains no levels: no row"), ItemLevelText(*Staff().Details).IsEmpty() && !Card(Staff()).Describe().Contains(TEXT("Item Level")));
	}
	// The hovered row: looked for when the pointer moved or the list changed, not at each tick.
	{
		FRowUnder Under;
		int32 Row = 7;
		auto Find = [&Row] { return Row; };
		TestEqual(TEXT("the first tick finds the row"), Under.Get(FVector2D(100, 100), 1, Find), 7);
		Row = 8;
		for (int32 I = 0; I < 50; ++I)
		{
			Under.Get(FVector2D(100, 100), 1, Find);
		}
		TestEqual(TEXT("50 more ticks with the pointer at rest: not looked for again"), Under.Finds, 1);
		TestEqual(TEXT("the pointer moved: looked for"), Under.Get(FVector2D(101, 100), 1, Find), 8);
		Row = 9;
		TestEqual(TEXT("the list changed or scrolled under a resting pointer: looked for"), Under.Get(FVector2D(101, 100), 2, Find), 9);
		TestEqual(TEXT("three finds in all"), Under.Finds, 3);
	}
	// Sizes: the whole card scaled by 15/13.
	{
		TestEqual(TEXT("the card is 351 css px wide"), WidthCss, 351);
		TestTrue(TEXT("the text sizes: 12, 13, 14, 15, 17 and 21"), FontCss(EFont::Regular12) == 12 && FontCss(EFont::Regular13) == 13 && FontCss(EFont::Regular14) == 14
			&& FontCss(EFont::Regular15) == 15 && FontCss(EFont::Bold14) == 14 && FontCss(EFont::Bold15) == 15 && FontCss(EFont::Bold17) == 17 && FontCss(EFont::Bold21) == 21);
		TestTrue(TEXT("a distance times 351/304, a whole css px: 20 is 23, 32 is 37, 16 is 18, 12 is 14"), Scaled(20.f) == 23.f && Scaled(32.f) == 37.f && Scaled(16.f) == 18.f
			&& Scaled(12.f) == 14.f);
		const FLayout Boots = Lay(GvbzCard(GvbzBoots()), 100, FakeMeasure), Staff_ = Lay(GvbzCard(GvbzStaff()), 100, FakeMeasure);
		auto FontOf = [](const FLayout& L, const TCHAR* Text) { const FOp* Op = L.FindText(Text); return Op ? int32(Op->Font) : -1; };
		TestEqual(TEXT("boots: 351 px wide at 100%"), Boots.Size.X, 351);
		TestEqual(TEXT("the item name 17 bold"), FontOf(Boots, TEXT("Gromnie Hide Alduressa Boots")), int32(EFont::Bold17));
		TestEqual(TEXT("the line under the name 14"), FontOf(Boots, TEXT("Covers Feet")), int32(EFont::Regular14));
		TestEqual(TEXT("the main figure's value 21 bold"), FontOf(Boots, TEXT("934")), int32(EFont::Bold21));
		TestEqual(TEXT("its label 15"), FontOf(Boots, TEXT("Armor Level")), int32(EFont::Regular15));
		TestEqual(TEXT("a section title 14 bold"), FontOf(Boots, TEXT("Ratings")), int32(EFont::Bold14));
		TestEqual(TEXT("the text at its right 14"), FontOf(Boots, TEXT("Spellcraft 370")), int32(EFont::Regular14));
		TestEqual(TEXT("a tag 14 bold"), FontOf(Boots, TEXT("Dyeable")), int32(EFont::Bold14));
		TestEqual(TEXT("a protection's word 14"), FontOf(Boots, TEXT("Average")), int32(EFont::Regular14));
		// Plan 57: Vitality is a Ratings cell (its label 12, its value 17 bold); a Properties row stands for a row.
		TestEqual(TEXT("a row's label 15"), FontOf(Boots, TEXT("Magic Defense")), int32(EFont::Regular15));
		TestEqual(TEXT("a row's value 15 bold"), FontOf(Boots, TEXT("+1")), int32(EFont::Bold15));
		TestEqual(TEXT("Vitality's cell: its label 12"), FontOf(Boots, TEXT("Vitality")), int32(EFont::Regular12));
		TestEqual(TEXT("Vitality's cell: its value 17 bold"), FontOf(Boots, TEXT("5")), int32(EFont::Bold17));
		TestEqual(TEXT("a spell name 15"), FontOf(Boots, TEXT("Olthoi's Bane")), int32(EFont::Regular15));
		TestEqual(TEXT("the line under the mana bar 13"), FontOf(Boots, TEXT("1 point per 15 seconds")), int32(EFont::Regular13));
		TestEqual(TEXT("the Enchantments line 14"), FontOf(Boots, TEXT("Banes (7), Impenetrability")), int32(EFont::Regular14));
		TestEqual(TEXT("the foot 15"), FontOf(Boots, TEXT("Value")), int32(EFont::Regular15));
		TestEqual(TEXT("a Ratings cell's label 12"), FontOf(Boots, TEXT("CDR")), int32(EFont::Regular12));
		TestEqual(TEXT("the note beside a spell 13"), FontOf(Staff_, TEXT("cast on use")), int32(EFont::Regular13));
		TestEqual(TEXT("a caster's cell value 17 bold"), FontOf(Staff_, TEXT("+65.5%")), int32(EFont::Bold17));
		// The Ratings cells' value: the boots' "1" twice, 17 bold.
		int32 Ones = 0;
		for (const FOp& Op : Boots.Ops)
		{
			Ones += Op.Kind == EOp::Text && Op.Text == TEXT("1") && Op.Font == EFont::Bold17 ? 1 : 0;
		}
		TestEqual(TEXT("the two Ratings cells' values 17 bold"), Ones, 2);
		// Rows 23 apart; the item icon 37, the spell and protection icons 18.
		const FOp* Lore = Boots.FindText(TEXT("Arcane Lore to activate"));
		const FOp* Level = Boots.FindText(TEXT("Level to wield"));
		const FOp* Bane1 = Boots.FindText(TEXT("Olthoi's Bane"));
		const FOp* Bane2 = Boots.FindText(TEXT("Astyrrian's Bane"));
		TestTrue(TEXT("rows 23 px apart"), Lore && Level && Lore->Rect.Min.Y - Level->Rect.Min.Y == 23);
		TestTrue(TEXT("spell rows 23 px apart"), Bane1 && Bane2 && Bane2->Rect.Min.Y - Bane1->Rect.Min.Y == 23);
		int32 Head = 0, SpellIcons = 0, ProtectionIcons = 0, Wrong = 0;
		for (const FOp& Op : Boots.Ops)
		{
			if (Op.Kind == EOp::HeadIcon)
			{
				++Head;
				Wrong += Op.Rect.Width() == 37 && Op.Rect.Height() == 37 ? 0 : 1;
			}
			else if (Op.Kind == EOp::SpellIcon || Op.Kind == EOp::ProtectionIcon)
			{
				++(Op.Kind == EOp::SpellIcon ? SpellIcons : ProtectionIcons);
				Wrong += Op.Rect.Width() == 18 && Op.Rect.Height() == 18 ? 0 : 1;
			}
		}
		TestTrue(TEXT("the item icon 37 px, the 8 spell and 8 protection icons 18 px"), Head == 1 && SpellIcons == 8 && ProtectionIcons == 8 && Wrong == 0);
		TestEqual(TEXT("at 120%: 421 px wide"), Lay(GvbzCard(GvbzBoots()), 120, FakeMeasure).Size.X, PersonalUISizes::CssPx(351.f, 120));
	}
	// Ratings cells: a cell is a quarter of the row however few there are; more than four go on a further row; the labels.
	{
		const FCard Boots = GvbzCard(GvbzBoots());
		const FSection* Ratings = Boots.Find(ESection::Ratings);
		// Plan 57: Vitality is the third cell, after the other ratings; no row under them.
		TestTrue(TEXT("three ratings in one row of four, Vitality the last; no row under them"), Ratings && Ratings->Rows.Num() == 2 && Ratings->Rows[1].Kind == ERow::Cells
			&& Ratings->Rows[1].Items.Num() == 3 && Ratings->Rows[1].Across == 4 && Ratings->Rows[1].Items2.Last() == TEXT("Vitality") && Ratings->Rows[1].Items.Last() == TEXT("5"));
		// The row's inside is 351 - 2 * 14 = 323: a quarter is 80.75, less 2 design px at each side.
		const TArray<FIntRect> Cells = CellPlates(Lay(Boots, 100, FakeMeasure));
		TestTrue(TEXT("three cells, each a quarter of the row wide"), Cells.Num() == 3 && Cells[0].Width() >= 75 && Cells[0].Width() <= 78 && Cells[2].Width() >= 75
			&& Cells[2].Width() <= 78);
		TestTrue(TEXT("side by side from the left; the last quarter of the row stays empty"), Cells.Num() == 3 && Cells[0].Min.X == 16 && Cells[1].Min.X > Cells[0].Max.X
			&& Cells[2].Min.X > Cells[1].Max.X && Cells[2].Max.X < 351 * 3 / 4 + 4);
		// A caster's two damage cells still share the row.
		int32 Halves = 0;
		for (const FIntRect& Cell : CellPlates(Lay(GvbzCard(GvbzStaff()), 100, FakeMeasure)))
		{
			Halves += Cell.Width() > 150 ? 1 : 0;
		}
		TestEqual(TEXT("the caster's two damage cells are half the row each"), Halves, 2);
		// Six ratings: four and two.
		TestTrue(TEXT("six ratings: four in the first row, two in the second"), Card(Essence()).Describe().Contains(TEXT("Dmg = 20 | Dmg Res = 20 | Crit = 20 | Crit Dmg = 20\nCrit Resist = 20 | CDR = 20\n")));
		const TArray<FIntRect> Six = CellPlates(Lay(Card(Essence()), 100, FakeMeasure));
		TestTrue(TEXT("all six cells the same width, the fifth under the first"), Six.Num() == 6 && Six[4].Min.X == Six[0].Min.X && Six[4].Min.Y > Six[0].Min.Y
			&& FMath::Abs(Six[5].Width() - Six[0].Width()) <= 1);
		TestTrue(TEXT("the labels, exactly"), RatingLabel(TEXT("Damage")) == TEXT("Dmg") && RatingLabel(TEXT("Damage Resist Rating")) == TEXT("Dmg Res")
			&& RatingLabel(TEXT("PvE Crit Damage Rating")) == TEXT("Crit Dmg") && RatingLabel(TEXT("Crit Damage Resist")) == TEXT("CDR"));
		// Prompt 3: Nether Resist is Nether Res, the data's cell label, so a text's rating and the data's are one cell.
		TestTrue(TEXT("Nether Resist is Nether Res"), RatingLabel(TEXT("Nether Resist Rating")) == TEXT("Nether Res") && RatingLabel(TEXT("PvE Nether Damage Resistance Rating")) == TEXT("Nether Res"));
	}
	// Ratings and properties found only in the item's text.
	{
		// The boots: the text's crit damage rating is a second rating beside the data's crit damage resist (int 375), not the same one.
		const FString Boots = GvbzCard(GvbzBoots()).Describe();
		TestTrue(TEXT("boots: the text's rating as a cell beside the data's"), Boots.Contains(TEXT("[Ratings]\nRatings\nCrit Dmg = 1 | CDR = 1 | Vitality = 5\n")));
		TestFalse(TEXT("boots: the text itself is not shown"), Boots.Contains(TEXT("PVE Ratings")) || Boots.Contains(TEXT("[Text]")));
		TestTrue(TEXT("boots without the text: the data's rating alone"), GvbzCard(GvbzBoots(TEXT(""))).Describe().Contains(TEXT("[Ratings]\nRatings\nCDR = 1 | Vitality = 5\n")));
		// The same with the text on lines of its own, as the server sends it.
		TestTrue(TEXT("boots, the text on lines: the same card"), GvbzCard(GvbzBoots(TEXT("PVE Ratings:\n\n- PvE Crit Damage Rating: +1\n"))).Describe() == Boots);
		// A rating the data has already is not shown twice.
		TestTrue(TEXT("a rating the data has: once"), GvbzCard(GvbzBoots(TEXT("PVE Ratings: - PvE Crit Damage Resist Rating: +1"))).Describe().Contains(TEXT("[Ratings]\nRatings\nCDR = 1 | Vitality = 5\n")));
		// The staff: the slayer's value from the text; the three the data has already stay as they are; the text is not shown.
		const FString Staff_ = GvbzCard(GvbzStaff()).Describe();
		TestTrue(TEXT("staff: Fae Slayer with its value at the right"), Staff_.Contains(TEXT("Fae Slayer = 2.2x Damage\n")));
		TestTrue(TEXT("staff: four properties, none twice"), Staff_.Contains(TEXT("[Properties]\nProperties\nFae Slayer = 2.2x Damage\nNether Rending = up to +150% Void Damage\n")
			TEXT("Crushing Blow = 3.25x Critical Damage\nBiting Strike = 33% Critical Chance\n[Tags]")));
		TestFalse(TEXT("staff: the text itself is not shown"), Staff_.Contains(TEXT("Property Details")) || Staff_.Contains(TEXT("[Text]")) || Staff_.Contains(TEXT("Void Rending")));
		TestTrue(TEXT("staff without the text: the slayer has no value"), GvbzCard(GvbzStaff(TEXT(""))).Describe().Contains(TEXT("Properties\nFae Slayer\nNether Rending")));
		const FString StaffLines = GvbzCard(GvbzStaff(TEXT("Property Details:\n- Fae Slayer: 2.2x Dmg\n- Biting Strike (Secondary): 33% Crit Chance\n- Crushing Blow (Secondary): 3.25x Crit Dmg\n")
			TEXT("- Void Rending: Up to +150% Void Dmg (vuln, skill based) (life augs: +153%)\n"))).Describe();
		TestTrue(TEXT("staff, the text on lines: the same card"), StaffLines == Staff_);
		// A slayer's value from the data, on any server.
		TestTrue(TEXT("a slayer's value from the data"), GvbzCard(With(GvbzStaff(TEXT("")), [](FDetails& D) { D.Floats.Add(138, 1.75); })).Describe().Contains(TEXT("Fae Slayer = 1.75x Damage\n")));
		// A property only the text has gets its own row; both blocks in one text.
		const FTextExtras Both = ParseTextExtras(TEXT("PVE Ratings: - PvE Damage Rating: +3 Property Details: - Shadow Slayer: 1.75x Dmg - Hollow: Ignores Armor"));
		TestTrue(TEXT("both blocks in one text"), Both.bAny && Both.Ratings.Num() == 1 && Both.Ratings[0].Key == TEXT("Dmg") && Both.Ratings[0].Value == TEXT("3")
			&& Both.Properties.Num() == 2 && Both.Properties[0].Key == TEXT("Shadow Slayer") && Both.Properties[0].Value == TEXT("1.75x Damage")
			&& Both.Properties[1].Key == TEXT("Hollow") && Both.Properties[1].Value == TEXT("Ignores Armor") && Both.Rest.IsEmpty());
		TestTrue(TEXT("a property only the text has: a row of its own, after the data's"), GvbzCard(GvbzStaff(TEXT("Property Details: - Hollow: Ignores Armor"))).Describe()
			.Contains(TEXT("Biting Strike = 33% Critical Chance\nHollow = Ignores Armor\n[Tags]")));
		// An ordinary text is left as it is.
		const FTextExtras Plain = ParseTextExtras(TEXT("Use this item on a person - or on yourself - to restore mana."));
		TestTrue(TEXT("an ordinary text has no blocks"), !Plain.bAny && Plain.Ratings.IsEmpty() && Plain.Properties.IsEmpty());
		TestTrue(TEXT("and stays on the card"), Card(ManaKit()).Describe().Contains(TEXT("[Text]\nUse this item on a person to restore mana.\n")));
	}
	// No enchantment note beside a spell; cast on use stays; the spell stays in Spells and in the Enchantments line.
	{
		const FString Staff_ = GvbzCard(GvbzStaff()).Describe();
		TestFalse(TEXT("no enchantment note"), Staff_.Contains(TEXT("(enchantment)")));
		TestTrue(TEXT("cast on use stays"), Staff_.Contains(TEXT("Nether Bolt VII (cast on use)\n")));
		TestTrue(TEXT("the spell is in Spells and in the Enchantments line"), Staff_.Contains(TEXT("Adja's Blessing\nLegendary Spirit Thirst\nMana")) && Staff_.Contains(TEXT("Spirit Thirst, ")));
		const FLayout L = Lay(GvbzCard(GvbzStaff()), 100, FakeMeasure);
		TestTrue(TEXT("drawn: no enchantment text"), L.FindText(TEXT("enchantment")) == nullptr && L.FindText(TEXT("cast on use")) != nullptr);
	}
	// A wielded weapon or caster: the marked spells and the character's active beneficial auras, each once.
	{
		const FCard Wielded = GvbzCard(GvbzStaff());
		TestTrue(TEXT("the staff's own active spell and the two auras: 3 active"), Wielded.Describe().Contains(TEXT("Enchantments | 3 active\nLegendary Spirit Thirst, Spirit Drinker, Defender {green}\n")));
		TestTrue(TEXT("their spells for the second window"), Wielded.EnchantIds == TArray<int32>({6098, 7001, 7002}) && Wielded.EnchantNames.Num() == 3
			&& Wielded.EnchantNames[1] == TEXT("Aura of Incantation of Spirit Drinker Self"));
		FItem Packed = GvbzStaff();
		Packed.bWielded = false;
		TestTrue(TEXT("not wielded: the staff's own spell only"), GvbzCard(Packed).Describe().Contains(TEXT("Enchantments | 1 active\nLegendary Spirit Thirst {green}\n")));
		// A server that marks the auras on the weapon too (ace-test): each once.
		FViewer Both = GvbzViewer();
		Both.WeaponAuras.Add(TEXT("Legendary Spirit Thirst"));
		Both.WeaponAuraIds.Add(6098);
		TestTrue(TEXT("marked on the item and active on the character: once"), BuildItem(GvbzStaff(), Both, GvbzNames()).Describe().Contains(TEXT("Enchantments | 3 active\n")));
		// Worn armor does not take the character's auras.
		FItem Boots = GvbzBoots();
		Boots.bWielded = true;
		TestTrue(TEXT("worn armor: its own enchantments only"), GvbzCard(Boots).Describe().Contains(TEXT("Enchantments | 8 active\nBanes (7), Impenetrability {green}\n")));
		TestEqual(TEXT("both prefixes of an aura's name"), ShortEnchantment(TEXT("Aura of Incantation of Spirit Drinker Self")), FString(TEXT("Spirit Drinker")));
	}
	return true;
}

// Holding Shift: the card held after the pointer leaves; a spell row's card at the right, at the left when there is no room; the
// Enchantments line's window; nothing else opens one; releasing closes; Shift and a click still select a range; off, nothing acts.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHoverCardShiftTest, "ACE.Personal.UI.HoverCard.Shift",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHoverCardShiftTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCard::Tests;
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate: skipped"));
		return true;
	}
	FScope Scope;
	Scope.Items.Add(2, Tunic());
	FSpell Invulnerability;
	Invulnerability.Name = TEXT("Legendary Invulnerability");
	Invulnerability.School = TEXT("Creature Enchantment");
	Invulnerability.Effect = TEXT("Increases the target's Melee Defense skill by 35 points.");
	Scope.MoreSpells.Add(2002, Invulnerability);
	FSpell Coordination = Invulnerability;
	Coordination.Name = TEXT("Legendary Coordination");
	Scope.MoreSpells.Add(2003, Coordination);
	// The banes have a short line; Impenetrability (3008) has none here, so the game's sentence shows.
	for (int32 Id = 3001; Id <= 3007; ++Id)
	{
		Scope.Effects.Add(Id, FString::Printf(TEXT("Resistance %d +200%%"), Id));
	}
	FSpell Impenetrability;
	Impenetrability.Name = TEXT("Incantation of Impenetrability");
	Impenetrability.Effect = TEXT("Improves the armor value of the target by 240 points, and this is a long sentence that runs over more than two lines of the window so that it is cut short there.");
	Scope.MoreSpells.Add(3008, Impenetrability);

	// The item slot's path: the card opens as a tooltip; without Shift it closes when the pointer leaves.
	const TSharedRef<SPersonalUIItemSlot> Slot = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).TooltipTitle(FText::FromString(TEXT("Dragon Lord's Tunic"))).HoverItem(2);
	const TSharedPtr<SPersonalUIPopupAnchor> Anchor = Slot->GetAnchor();
	Slot->ShowTooltip(FVector2D(500, 400));
	TSharedPtr<SPersonalUIHoverCard> Card = CardOn(Anchor);
	TestTrue(TEXT("the card is open, not held"), Card.IsValid() && !Card->IsHeld() && !IsHeld() && Card->GetVisibility() == EVisibility::HitTestInvisible);
	TestFalse(TEXT("not held: the slot does not keep it"), KeepOnLeave(Anchor, Slot));
	Slot->OnMouseLeave(FPointerEvent());
	TestFalse(TEXT("not held: the pointer leaves, the card closes"), Anchor->IsOpen());

	// Shift down with the card open: held. It stays when the pointer leaves its slot, and the pointer can be on it.
	Slot->ShowTooltip(FVector2D(500, 400));
	Card = CardOn(Anchor);
	SetShift(true, true);
	TestTrue(TEXT("Shift down: the card is held"), Card.IsValid() && Card->IsHeld() && IsHeld() && IsHeldOn(Anchor) && IsShiftDown());
	TestTrue(TEXT("held: under the pointer like a window"), Card.IsValid() && Card->GetVisibility() == EVisibility::Visible);
	Slot->OnMouseLeave(FPointerEvent());
	TestTrue(TEXT("held: the pointer leaves the slot, the card stays"), Anchor->IsOpen() && CardOn(Anchor) == Card);
	TestFalse(TEXT("the card still does not tick"), Card.IsValid() && Card->GetCanTick());
	if (!Card.IsValid())
	{
		return false;
	}
	const FLayout L = Card->GetLayout();
	// The hot parts: the four spell rows and the Enchantments line, nothing else.
	TArray<int32> HotSpells;
	for (const FHot& H : L.Hots)
	{
		HotSpells.Add(H.Spell);
	}
	TestEqual(TEXT("the hot parts: the four spell rows, then the Enchantments line"), HotSpells, TArray<int32>({2000, 2001, 2002, 2003, 0}));
	if (L.Hots.Num() != 5)
	{
		return false;
	}
	auto Middle = [&L](int32 Hot) { return (L.Hots[Hot].Rect.Min + L.Hots[Hot].Rect.Max) / 2; };
	const int32 Step = Card->GetStep();
	// A spell row: its band, and the spell's card at the card's right, beside the row.
	Card->PointerAt(Middle(2));
	TestTrue(TEXT("the pointer on a spell row: the row is hot and its spell's card is beside the card"), Card->GetHot() == 2 && Card->HasSide()
		&& Card->GetSideLayout().FindText(TEXT("Legendary Invulnerability")) != nullptr && Card->GetSideLayout().FindText(TEXT("Creature Enchantment")) != nullptr);
	TestEqual(TEXT("at the right of the card, 2 css px from it"), Card->GetSideOffsetPx().X, Card->GetSizePx().X + PersonalUISizes::CssPx(2.f, Step));
	TestEqual(TEXT("its top 11 design px above the row's band"), Card->GetSideOffsetPx().Y, L.Hots[2].Rect.Min.Y - PersonalUISizes::CssPx(Scaled(11.f), Step));
	TestTrue(TEXT("the band is the row: the card's width less 4 design px a side, a row high"), L.Hots[2].Rect.Min.X == PersonalUISizes::CssPx(Scaled(4.f), Step)
		&& L.Hots[2].Rect.Height() == PersonalUISizes::CssPx(Scaled(20.f), Step) && L.Hots[3].Rect.Min.Y >= L.Hots[2].Rect.Max.Y - 1);
	// Another row swaps the second window.
	Card->PointerAt(Middle(3));
	TestTrue(TEXT("another row: its spell's card in place of the first"), Card->GetHot() == 3 && Card->HasSide() && Card->GetSideLayout().FindText(TEXT("Legendary Coordination")) != nullptr
		&& Card->GetSideLayout().FindText(TEXT("Legendary Invulnerability")) == nullptr);
	// A spell the table does not have: the row is hot, no window.
	Card->PointerAt(Middle(0));
	TestTrue(TEXT("a spell the table does not have: no second window"), Card->GetHot() == 0 && !Card->HasSide());
	// The Enchantments line: one window titled Enchantments with <n> active, every enchantment and its line.
	Card->PointerAt(Middle(4));
	const FLayout E = Card->GetSideLayout();
	TestTrue(TEXT("the Enchantments line: its window"), Card->GetHot() == 4 && Card->HasSide() && E.FindText(TEXT("Enchantments")) != nullptr && E.FindText(TEXT("8 active")) != nullptr);
	int32 Names_ = 0, Short = 0;
	for (const FOp& Op : E.Ops)
	{
		Names_ += Op.Kind == EOp::Text && Op.Color == InkColor(EInk::Spell) ? 1 : 0;
		Short += Op.Kind == EOp::Text && Op.Text.StartsWith(TEXT("Resistance 30")) && Op.Text.EndsWith(TEXT("+200%")) ? 1 : 0;
	}
	TestEqual(TEXT("every enchantment's name in the spell color"), Names_, 8);
	TestEqual(TEXT("seven short effect lines"), Short, 7);
	const FOp* AcidName = E.FindText(TEXT("Incantation of Acid Bane"));
	const FOp* AcidLine = E.FindText(TEXT("Resistance 3001 +200%"));
	TestTrue(TEXT("each name with its line under it"), AcidName && AcidLine && AcidLine->Rect.Min.Y > AcidName->Rect.Min.Y && AcidLine->Rect.Min.X == AcidName->Rect.Min.X);
	// The spell with no short line: the game's sentence, on two lines, the second cut with ...
	{
		const TArray<FString> Texts = E.Texts();
		const int32 At = Texts.IndexOfByKey(FString(TEXT("Incantation of Impenetrability")));
		TestTrue(TEXT("no short line: the game's sentence on two lines, cut with ..."), At != INDEX_NONE && Texts.Num() == At + 3 && Texts[At + 1].StartsWith(TEXT("Improves the armor value"))
			&& Texts[At + 2].EndsWith(TEXT("...")));
	}
	const FOp* Title = E.FindText(TEXT("Enchantments"));
	const FOp* Count = E.FindText(TEXT("8 active"));
	TestTrue(TEXT("the title is the name's size, the lines the notes' size"), Title && Count && AcidName && AcidLine && Title->Font == EFont::Bold17 && Count->Font == EFont::Regular14
		&& AcidName->Font == EFont::Regular15 && AcidLine->Font == EFont::Regular14);
	TestTrue(TEXT("the window is the card's width, its foot on the card's foot"), E.Size.X == Card->GetSizePx().X
		&& Card->GetSideOffsetPx().Y == FMath::Max(0, Card->GetSizePx().Y - E.Size.Y));
	// Another part of the card opens nothing.
	for (const TCHAR* Text : {TEXT("Dragon Lord's Tunic"), TEXT("Armor Level"), TEXT("Ratings"), TEXT("Vitality"), TEXT("Mana"), TEXT("Arcane Lore to activate"), TEXT("Value")})
	{
		Card->PointerAt(Middle(2));
		const FOp* Op = L.FindText(Text);
		Card->PointerAt(Op ? Op->Rect.Min + FIntPoint(2, 2) : FIntPoint(-5, -5));
		TestTrue(FString::Printf(TEXT("'%s' opens nothing, and closes the row's window"), Text), Op && Card->GetHot() == INDEX_NONE && !Card->HasSide());
	}
	// Leaving the card closes the window; the card stays.
	Card->PointerAt(Middle(2));
	Card->OnMouseLeave(FPointerEvent());
	TestTrue(TEXT("the pointer leaves the card: the second window closes, the card stays"), !Card->HasSide() && Card->GetHot() == INDEX_NONE && CardOn(Anchor) == Card);
	// Where the second window goes.
	{
		const FSlateRect Screen(0.f, 0.f, 3440.f, 1440.f);
		const FIntRect Row(4, 300, 347, 323);
		const FVector2D Size(351.0, 150.0);
		TestEqual(TEXT("room at the right: 2 px right of the card, 13 px above the row"), PlaceSide(FSlateRect(1000.f, 200.f, 1351.f, 900.f), Row, Size, Screen, false, 100),
			FVector2D(1353.0, 487.0));
		TestEqual(TEXT("no room at the right: at the left of the card"), PlaceSide(FSlateRect(3000.f, 200.f, 3351.f, 900.f), Row, Size, Screen, false, 100),
			FVector2D(3000.0 - 2.0 - 351.0, 487.0));
		TestEqual(TEXT("kept on the screen at the foot"), PlaceSide(FSlateRect(1000.f, 700.f, 1351.f, 1440.f), FIntRect(4, 700, 347, 723), Size, Screen, false, 100).Y, 1440.0 - 150.0);
		TestEqual(TEXT("the Enchantments window: its foot on the card's foot"), PlaceSide(FSlateRect(1000.f, 200.f, 1351.f, 900.f), Row, Size, Screen, true, 100), FVector2D(1353.0, 750.0));
		TestEqual(TEXT("taller than the card: from the card's top"), PlaceSide(FSlateRect(1000.f, 200.f, 1351.f, 300.f), Row, Size, Screen, true, 100).Y, 200.0);
		TestEqual(TEXT("no room at either side: inside the screen"), PlaceSide(FSlateRect(100.f, 200.f, 451.f, 900.f), Row, Size, FSlateRect(0.f, 0.f, 600.f, 1440.f), false, 100).X, 0.0);
	}
	// Releasing Shift: the second window closes; the card too, as the pointer has left its slot.
	Card->PointerAt(Middle(2));
	Scope.bOverSlot = false;
	SetShift(true, false);
	TestTrue(TEXT("Shift released with the pointer off the slot: both closed"), !Anchor->IsOpen() && !IsHeld() && !IsShiftDown());
	// Released with the pointer back on the card's own slot: the second window closes, the card stays, as a tooltip again.
	Slot->ShowTooltip(FVector2D(500, 400));
	Card = CardOn(Anchor);
	SetShift(false, true);
	Slot->OnMouseLeave(FPointerEvent());
	if (Card.IsValid())
	{
		Card->PointerAt(Middle(2));
	}
	TestTrue(TEXT("the right Shift holds as well"), Card.IsValid() && Card->IsHeld() && Card->HasSide());
	Scope.bOverSlot = true;
	SetShift(false, false);
	TestTrue(TEXT("Shift released with the pointer on the slot: the card stays, not held, no second window"), Card.IsValid() && CardOn(Anchor) == Card && !Card->IsHeld() && !Card->HasSide()
		&& Card->GetVisibility() == EVisibility::HitTestInvisible);
	Slot->OnMouseLeave(FPointerEvent());
	TestFalse(TEXT("then it closes on leaving, as a tooltip"), Anchor->IsOpen());
	// Released when the pointer never left the slot: the card stays.
	Slot->ShowTooltip(FVector2D(500, 400));
	SetShift(true, true);
	Scope.bOverSlot = false;
	SetShift(true, false);
	TestTrue(TEXT("pressed and released on the slot: the card stays"), CardOn(Anchor).IsValid());
	Anchor->Close();
	// Shift pressed before the card opens holds it once it opens.
	SetShift(true, true);
	TestFalse(TEXT("Shift down with no card: nothing held"), IsHeld());
	Slot->ShowTooltip(FVector2D(500, 400));
	Card = CardOn(Anchor);
	TestTrue(TEXT("Shift pressed before the card opened: held once it opens"), Card.IsValid() && Card->IsHeld());
	// Both Shift keys: held until both are up.
	SetShift(false, true);
	SetShift(true, false);
	TestTrue(TEXT("one of two Shift keys released: still held"), Card.IsValid() && Card->IsHeld());
	SetShift(false, false);
	TestFalse(TEXT("both released: not held"), Card.IsValid() && Card->IsHeld());
	Anchor->Close();
	// A spell's card is not held.
	SetShift(true, true);
	TestTrue(TEXT("a spell's card with Shift down: not held, no hot parts"), OpenSpell(Anchor, 2345, FVector2D(400, 300)) && CardOn(Anchor).IsValid() && !CardOn(Anchor)->IsHeld()
		&& CardOn(Anchor)->GetLayout().Hots.IsEmpty() && !KeepOnLeave(Anchor, nullptr));
	Anchor->Close();
	// A press closes the held card as before, and Shift with a click still selects a range.
	{
		Slot->ShowTooltip(FVector2D(500, 400));
		Card = CardOn(Anchor);
		TestTrue(TEXT("held again"), Card.IsValid() && Card->IsHeld());
		PersonalUIControls::HandlePressAt(FVector2D(500, 400));
		TestFalse(TEXT("a press closes the held card"), Anchor->IsOpen());
		TestTrue(TEXT("Shift is still down for the click"), IsShiftDown());
		PersonalUIBackpack::FSelection Sel;
		const TArray<int32> Order = {11, 12, 13, 14, 15};
		Sel.Click(12, false, false, Order);
		Sel.Click(14, false, IsShiftDown(), Order);
		TestEqual(TEXT("Shift and a click: the range from the anchor"), Sel.Get(), TArray<int32>({12, 13, 14}));
	}
	// The Backpack's host: held, its tick keeps the card though the pointer is on no piece; Shift released closes it.
	{
		const TSharedRef<FPersonalUIBackpackSlotHost> Host = MakeShared<FPersonalUIBackpackSlotHost>();
		Host->TipAnchor = SNew(SPersonalUIPopupAnchor)[SNullWidget::NullWidget];
		Host->OpenTipOrCard(TEXT("Dragon Lord's Tunic"), 2, FVector2D(500, 400));
		TestTrue(TEXT("the host's card is held (Shift is down)"), CardOn(Host->TipAnchor).IsValid() && CardOn(Host->TipAnchor)->IsHeld() && IsHeldOn(Host->TipAnchor));
		TestTrue(TEXT("the host is asked on a leave and keeps the held card"), KeepOnLeave(Host->TipAnchor, nullptr) && CardOn(Host->TipAnchor).IsValid());
		Scope.bOverSlot = false;
		SetShift(true, false);
		TestFalse(TEXT("Shift released: the host's card closes"), Host->TipAnchor->IsOpen());
		Host->CloseTip();
		TestTrue(TEXT("and the host knows no open tooltip"), Host->GetOpenTipText().IsEmpty());
	}
	// Prompt 3: the game losing focus closes a held card and its second window; Shift then counts as up (its release is not seen).
	{
		Scope.bOverSlot = true;
		Slot->ShowTooltip(FVector2D(500, 400));
		SetShift(true, true);
		Card = CardOn(Anchor);
		Slot->OnMouseLeave(FPointerEvent());
		if (Card.IsValid())
		{
			Card->PointerAt(Middle(2));
		}
		TestTrue(TEXT("focus: held, with a spell's card beside it"), Card.IsValid() && Card->IsHeld() && Card->HasSide());
		SetActive(true);
		TestTrue(TEXT("focus: the game in front again changes nothing"), CardOn(Anchor) == Card && IsHeld() && IsShiftDown());
		SetActive(false);
		TestTrue(TEXT("focus lost: the held card and its second window close, Shift counts as up"), !Anchor->IsOpen() && !IsHeld() && !IsShiftDown());
		Slot->ShowTooltip(FVector2D(500, 400));
		TestTrue(TEXT("focus lost: the next card opens as a tooltip, not held"), CardOn(Anchor).IsValid() && !CardOn(Anchor)->IsHeld());
		Anchor->Close();
	}
	// Prompt 3: a held card closes when its slot goes away (the item moved or used up, its window closed), or its item does.
	{
		TSharedPtr<SPersonalUIItemSlot> Gone = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).TooltipTitle(FText::FromString(TEXT("Dragon Lord's Tunic"))).HoverItem(2);
		const TSharedPtr<SPersonalUIPopupAnchor> GoneAnchor = Gone->GetAnchor();
		Gone->ShowTooltip(FVector2D(500, 400));
		SetShift(true, true);
		Gone->OnMouseLeave(FPointerEvent());
		TestTrue(TEXT("slot: held, the pointer off its slot"), IsHeldOn(GoneAnchor));
		TestTrue(TEXT("slot: its slot and item still there, the check leaves it"), !CheckHeld() && IsHeldOn(GoneAnchor));
		const TWeakPtr<SPersonalUIItemSlot> WeakGone = Gone;
		Gone.Reset();
		TestFalse(TEXT("slot: the slot's widget is gone"), WeakGone.IsValid());
		TestTrue(TEXT("slot gone: the check closes the held card"), CheckHeld() && !GoneAnchor->IsOpen() && !IsHeld());
		SetShift(true, false);
	}
	{
		Slot->ShowTooltip(FVector2D(500, 400));
		SetShift(true, true);
		Slot->OnMouseLeave(FPointerEvent());
		Card = CardOn(Anchor);
		if (Card.IsValid())
		{
			Card->PointerAt(Middle(4));
		}
		TestTrue(TEXT("item: held, with the Enchantments window"), Card.IsValid() && Card->IsHeld() && Card->HasSide());
		const FItem Kept = Scope.Items.FindRef(2);
		Scope.Items.Remove(2);
		TestTrue(TEXT("item gone (used up): the check closes the held card and its second window"), CheckHeld() && !Anchor->IsOpen() && !IsHeld());
		Scope.Items.Add(2, Kept);
		SetShift(true, false);
	}
	// The option off: nothing of this acts.
	SetOn(false, TEXT("test"));
	SetShift(true, true);
	Slot->ShowTooltip(FVector2D(500, 400));
	TestEqual(TEXT("off: the slot shows its tooltip"), PopupType(Anchor), FString(TEXT("SPersonalUITooltip")));
	TestTrue(TEXT("off: nothing is held and the slot keeps nothing"), !IsHeld() && !IsHeldOn(Anchor) && !KeepOnLeave(Anchor, Slot));
	Slot->OnMouseLeave(FPointerEvent());
	TestFalse(TEXT("off: the tooltip closes on leaving, Shift down or not"), Anchor->IsOpen());
	SetShift(true, false);
	SetOn(true, TEXT("test"));
	return true;
}

// The short effect lines: the bundled file loads once; the short form for a bane and for Impenetrability; the game's sentence for a
// spell with no entry.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHoverCardEffectsTest, "ACE.Personal.UI.HoverCard.Effects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHoverCardEffectsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCard::Tests;
	// The file's form.
	{
		TMap<int32, FString> Table;
		const int32 Taken = ParseEffects(TEXT("# a note\n4391\tAcid resistance +200%\n4407\tArmor value +240\n\nno tab here\n0\tnothing\n12\t\n"), Table);
		TestTrue(TEXT("two lines taken; notes, lines without a tab, id 0 and empty lines left out"), Taken == 2 && Table.Num() == 2 && Table.FindRef(4391) == TEXT("Acid resistance +200%")
			&& Table.FindRef(4407) == TEXT("Armor value +240"));
	}
	FScope Scope;
	// The bundled file: read once, at the first use.
	SetEffectsFileForTests(TOptional<FString>());
	TestEqual(TEXT("nothing read before the first use"), NumEffectLoads(), 0);
	TestEqual(TEXT("a bane: Incantation of Acid Bane"), EffectLine(4391), FString(TEXT("Acid resistance +200%")));
	TestEqual(TEXT("read at the first use"), NumEffectLoads(), 1);
	TestEqual(TEXT("Incantation of Blade Bane"), EffectLine(4393), FString(TEXT("Slashing resistance +200%")));
	TestEqual(TEXT("Incantation of Impenetrability"), EffectLine(4407), FString(TEXT("Armor value +240")));
	TestEqual(TEXT("Incantation of Coordination Self"), EffectLine(4297), FString(TEXT("Coordination +45")));
	TestEqual(TEXT("Legendary Spirit Thirst"), EffectLine(6098), FString(TEXT("Elemental damage +7%")));
	TestTrue(TEXT("a spell that is not one stat and amount (Nether Bolt VII): no line"), EffectLine(5355).IsEmpty());
	TestTrue(TEXT("a spell the table does not have: no line"), EffectLine(999999).IsEmpty());
	for (int32 I = 0; I < 20; ++I)
	{
		EffectLine(4391 + I);
	}
	TestEqual(TEXT("still read once"), NumEffectLoads(), 1);
	TestTrue(TEXT("the file has thousands of lines"), NumEffects() > 4000);
	AddInfo(FString::Printf(TEXT("the bundled file: %d effect lines"), NumEffects()));
	// The Enchantments window's lines: the short form from the file; the game's sentence for a spell with no entry.
	{
		FEnv Env;
		Env.Spell = [](int32 Id, FSpell& Out)
		{
			Out = FSpell();
			Out.Id = Id;
			Out.Effect = TEXT("Shoots a bolt of nether at the target. The bolt does 142-204 points of nether damage to the first thing it hits, and more words follow here to fill a third line.");
			return Id == 5355;
		};
		SetEnvForTests(Env);
		FCard C;
		C.EnchantIds = {4391, 4407, 5355, 0};
		C.EnchantNames = {TEXT("Incantation of Acid Bane"), TEXT("Incantation of Impenetrability"), TEXT("Nether Bolt VII"), TEXT("An Aura")};
		const TArray<FEnchantLine> Lines = EnchantLines(C);
		TestTrue(TEXT("a bane and Impenetrability: the short form"), Lines.Num() == 4 && Lines[0].Effect == TEXT("Acid resistance +200%") && !Lines[0].bSentence
			&& Lines[1].Effect == TEXT("Armor value +240") && !Lines[1].bSentence);
		TestTrue(TEXT("no entry: the game's sentence"), Lines.Num() == 4 && Lines[2].bSentence && Lines[2].Effect.StartsWith(TEXT("Shoots a bolt of nether")));
		TestTrue(TEXT("a spell not known: its name alone"), Lines.Num() == 4 && Lines[3].Effect.IsEmpty());
		// Laid out: the sentence on two lines, the second cut with ...
		const FLayout L = LayEnchantments(Lines, 100, FakeMeasure);
		const TArray<FString> Texts = L.Texts();
		const int32 At = Texts.IndexOfByKey(FString(TEXT("Nether Bolt VII")));
		TestTrue(TEXT("the sentence: two lines, the second cut with ..."), At != INDEX_NONE && Texts.IsValidIndex(At + 3) && Texts[At + 1].StartsWith(TEXT("Shoots a bolt")) && Texts[At + 2].EndsWith(TEXT("..."))
			&& Texts[At + 3] == TEXT("An Aura"));
		TestTrue(TEXT("the window's head"), L.FindText(TEXT("Enchantments")) != nullptr && L.FindText(TEXT("4 active")) != nullptr && L.Size.X == 351);
		TestEqual(TEXT("still read once"), NumEffectLoads(), 1);
	}
	// A missing file: no lines.
	SetEffectsFileForTests(FPaths::ProjectSavedDir() / TEXT("Automation") / TEXT("NoSuchSpellEffects.txt"));
	TestTrue(TEXT("a missing file: no line"), EffectLine(4391).IsEmpty() && EffectLine(4407).IsEmpty());
	SetEffectsFileForTests(TOptional<FString>());
	return true;
}

// The pictures: every kind of the mock-ups at each step, against its reference.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalUIHoverCardPicturesTest, "ACE.Personal.UI.HoverCard.Pictures",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalUIHoverCardPicturesTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUIHoverCard;
	using namespace PersonalUIHoverCard::Tests;
	if (!FApp::CanEverRender() || !FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No renderer: the pictures are not drawn"));
		return true;
	}
	FScope Scope;
	static const FSlateColorBrush Ground(FLinearColor(FColor(52, 60, 44)));
	const TArray<TPair<FString, FCard>> Cards = {
		{TEXT("Leggings"), Card(Leggings())}, {TEXT("Tunic"), Card(Tunic())}, {TEXT("Staff"), Card(Staff())}, {TEXT("Sword_Enchanted"), Card(Sword(true))},
		{TEXT("Bow"), Card(Bow())}, {TEXT("Bracelet"), Card(Bracelet())}, {TEXT("Essence"), Card(Essence())}, {TEXT("Kit"), Card(ManaKit())},
		{TEXT("Taper"), Card(Taper(true))}, {TEXT("Taper_Simple"), Card(Taper(false))}, {TEXT("Mana_Stone"), Card(Stone())}, {TEXT("Salvage"), Card(SteelSalvage())},
		{TEXT("Spell"), BuildSpell(Deception())},
		// Prompt 2: gvbz's staff and boots, as the mock-up of the scaled card draws them (Hover_Scaled_Standard_OnScreen_3440x1440.png).
		{TEXT("Scaled_Staff"), GvbzCard(GvbzStaff())}, {TEXT("Scaled_Boots"), GvbzCard(GvbzBoots())}};
	for (const int32 Step : PersonalUITestSteps::Steps())
	{
		PersonalUIScale::SetTestStep(Step);
		FPersonalUIStyle::Get().SyncStep();
		// The thin border is drawn inside the card's box: nothing is drawn outside it.
		const int32 Margin = 12, Edge = 0;
		for (const TPair<FString, FCard>& Each : Cards)
		{
			const FString Name = TEXT("HoverCard_") + Each.Key;
			const FString At = FString::Printf(TEXT("%d%%: %s"), Step, *Name);
			const TSharedRef<SPersonalUIHoverCard> Widget = SNew(SPersonalUIHoverCard, Each.Value).Step(Step);
			const FIntPoint Size = Widget->GetSizePx();
			TestEqual(At + TEXT(": the card's width"), Size.X, PersonalUISizes::CssPx(351.f, Step));
			const FIntPoint Canvas = Size + FIntPoint(2 * Margin, 2 * Margin);
			const TSharedRef<SWidget> Scene = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground).Padding(0.f)]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(float(Margin))[Widget];
			Render(Scene, Canvas);
			const FPicture Pic = Render(Scene, Canvas);
			const FString Base = PictureDir() / TEXT("HoverCard") / FString::Printf(TEXT("%d/%s"), Step, *Name);
			TestTrue(At + TEXT(": the picture saved"), SavePng(Base + TEXT(".png"), Pic));
			// Nothing drawn past the card; the card's inside is the tooltip's dark ground with light text on it.
			int32 Outside = 0, Light = 0;
			for (int32 Y = 0; Y < Pic.H; ++Y)
			{
				for (int32 X = 0; X < Pic.W; ++X)
				{
					const bool bIn = X >= Margin - Edge && Y >= Margin - Edge && X < Margin + Size.X + Edge && Y < Margin + Size.Y + Edge;
					const FColor P = Pic.At(X, Y);
					Outside += !bIn && (FMath::Abs(P.R - 52) > 6 || FMath::Abs(P.G - 60) > 6 || FMath::Abs(P.B - 44) > 6) ? 1 : 0;
					Light += bIn && P.R > 200 && P.G > 190 ? 1 : 0;
				}
			}
			TestEqual(At + TEXT(": nothing drawn outside the card"), Outside, 0);
			TestTrue(At + FString::Printf(TEXT(": the name and the values drew (%d light pixels)"), Light), Light > 150);
			TestEqual(At + TEXT(": painted, not laid out again"), Widget->GetBuildCount(), 1);
			// The frame: the standards' thin brown border (black at 85% outermost, the thin-line inside it), not the tooltip's gold frame.
			{
				const int32 MidY = Margin + Size.Y / 2, MidX = Margin + Size.X / 2;
				const FColor Line = PersonalUIPaint::ThinLine().ToFColor(true);
				auto Near = [](FColor A, FColor B, int32 By) { return FMath::Abs(A.R - B.R) <= By && FMath::Abs(A.G - B.G) <= By && FMath::Abs(A.B - B.B) <= By; };
				const bool bLine = Near(Pic.At(Margin + 1, MidY), Line, 4) && Near(Pic.At(Margin + Size.X - 2, MidY), Line, 4) && Near(Pic.At(MidX, Margin + 1), Line, 4)
					&& Near(Pic.At(MidX, Margin + Size.Y - 2), Line, 4);
				const bool bOutline = Pic.At(Margin, MidY).R < 20 && Pic.At(Margin + Size.X - 1, MidY).R < 20 && Pic.At(MidX, Margin).R < 20 && Pic.At(MidX, Margin + Size.Y - 1).R < 20;
				TestTrue(At + TEXT(": the thin-line 1 px inside the card's edge on all four sides"), bLine);
				TestTrue(At + TEXT(": its black outline outermost"), bOutline);
				// The tooltip's frame has a 2 px gold line (#BA9C5D): none of it in the card.
				int32 Gold = 0;
				for (int32 Y = Margin; Y < Margin + Size.Y; ++Y)
				{
					Gold += Near(Pic.At(Margin + 2, Y), FColor(186, 156, 93), 6) ? 1 : 0;
				}
				TestEqual(At + TEXT(": no gold frame line"), Gold, 0);
				// The outer corner pixel is rounded away: mostly the ground behind the card.
				const FColor Corner = Pic.At(Margin, Margin);
				TestTrue(At + TEXT(": the outer corners are rounded"), Corner.G > 30);
				TestTrue(At + TEXT(": inside the border, the tooltip's dark ground"), Pic.At(Margin + 3, MidY).R < 30 && Pic.At(Margin + 3, MidY).G < 30);
			}
			PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Name, Pic, Base);
		}
		// The Ratings cells' labels as drawn: which fit a cell (a quarter of the row) uncut at this step.
		{
			const int32 Inner = PersonalUISizes::CssPx(351.f - 2.f * Scaled(12.f), Step);
			const int32 Room = Inner / 4 - 2 * PersonalUISizes::CssPx(Scaled(2.f), Step) - PersonalUISizes::CssPx(Scaled(4.f), Step) - 1;
			TArray<FString> Said;
			static const TCHAR* const Labels[] = {TEXT("Dmg"), TEXT("Dmg Res"), TEXT("Crit"), TEXT("Crit Dmg"), TEXT("Crit Resist"), TEXT("CDR"), TEXT("Heal Boost"),
				TEXT("Nether Res"), TEXT("Life Resist")};
			for (const TCHAR* Label : Labels)
			{
				const int32 Wide = SPersonalUIHoverCard::MeasurePx(Label, EFont::Regular12, Step);
				Said.Add(FString::Printf(TEXT("%s %d%s"), Label, Wide, Wide <= Room ? TEXT("") : TEXT(" (cut)")));
			}
			AddInfo(FString::Printf(TEXT("%d%%: Ratings cell labels, px of %d: %s"), Step, Room, *FString::Join(Said, TEXT(", "))));
			// Prompt 3: an item with all nine ratings, laid out at this step: every label drawn whole in its cell (Nether Res, not Nether Resist).
			TSharedPtr<FDetails> D = MakeShared<FDetails>();
			for (uint32 Key = 370; Key <= 378; ++Key)
			{
				D->Ints.Add(Key, 20);
			}
			const FLayout Nine = SPersonalUIHoverCard::LayAt(Card(Item(40, TEXT("Nine Ratings Amulet"), Jewelry, 1, 100, D)), Step);
			for (const TCHAR* Label : Labels)
			{
				TestTrue(FString::Printf(TEXT("%d%%: '%s' fits its cell uncut"), Step, Label), Nine.FindText(Label) != nullptr);
			}
		}
		// Holding Shift: the tunic's card with a spell's card beside the hovered spell row, and with the Enchantments window.
		{
			FSpell Invulnerability;
			Invulnerability.Name = TEXT("Legendary Invulnerability");
			Invulnerability.School = TEXT("Creature Enchantment");
			Invulnerability.Difficulty = 400;
			Invulnerability.BaseMana = 70;
			Invulnerability.Duration = 5400.0;
			Invulnerability.Effect = TEXT("Increases the target's Melee Defense skill by 35 points. Additional spells can be layered over this.");
			Scope.MoreSpells.Add(2002, Invulnerability);
			static const TCHAR* Banes[] = {TEXT("Acid"), TEXT("Slashing"), TEXT("Bludgeoning"), TEXT("Fire"), TEXT("Cold"), TEXT("Electric"), TEXT("Piercing")};
			for (int32 I = 0; I < 7; ++I)
			{
				Scope.Effects.Add(3001 + I, FString::Printf(TEXT("%s resistance +200%%"), Banes[I]));
			}
			Scope.Effects.Add(3008, TEXT("Armor value +240"));
			for (const bool bEnchantments : {false, true})
			{
				const FString Name = bEnchantments ? TEXT("HoverCard_Tunic_Enchantments") : TEXT("HoverCard_Tunic_Spell");
				const FString At = FString::Printf(TEXT("%d%%: %s"), Step, *Name);
				const TSharedRef<SPersonalUIHoverCard> Widget = SNew(SPersonalUIHoverCard, Card(Tunic())).Step(Step);
				Widget->SetHeld(true);
				const int32 Hot = Widget->GetLayout().Hots.IndexOfByPredicate([bEnchantments](const FHot& H) { return bEnchantments ? H.Spell == 0 : H.Spell == 2002; });
				Widget->OnHot = [&Widget, Margin](int32 Part) { OpenSide(Widget, Part, FVector2D(Margin, Margin), FSlateRect(0.f, 0.f, 4000.f, 4000.f)); };
				Widget->SetHot(Hot);
				TestTrue(At + TEXT(": the second window is there"), Hot != INDEX_NONE && Widget->HasSide() && Widget->GetHot() == Hot);
				const FIntPoint Size = Widget->GetSizePx(), Side = Widget->GetSideLayout().Size, Offset = Widget->GetSideOffsetPx();
				TestTrue(At + TEXT(": at the card's right, 2 css px from it"), Offset.X == Size.X + PersonalUISizes::CssPx(2.f, Step) && Side.X == Size.X);
				const FIntPoint Canvas(Margin + Offset.X + Side.X + Margin, Margin + FMath::Max(Size.Y, Offset.Y + Side.Y) + Margin);
				const TSharedRef<SWidget> Scene = SNew(SOverlay)
					+ SOverlay::Slot()[SNew(SBorder).BorderImage(&Ground).Padding(0.f)]
					+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(float(Margin))[Widget];
				Render(Scene, Canvas);
				const FPicture Pic = Render(Scene, Canvas);
				const FString Base = PictureDir() / TEXT("HoverCard") / FString::Printf(TEXT("%d/%s"), Step, *Name);
				TestTrue(At + TEXT(": the picture saved"), SavePng(Base + TEXT(".png"), Pic));
				// The hovered row's band is lighter than the card's ground; the second window has the card's border and drew its text.
				const FIntRect Band = Widget->GetLayout().Hots[Hot].Rect;
				const FColor InBand = Pic.At(Margin + Band.Min.X + 2, Margin + Band.Min.Y + 1), OffBand = Pic.At(Margin + Band.Min.X - 2, Margin + Band.Min.Y + 1);
				TestTrue(At + FString::Printf(TEXT(": the row's light band (%d against %d)"), InBand.R, OffBand.R), InBand.R > OffBand.R + 15);
				const FColor Line = PersonalUIPaint::ThinLine().ToFColor(true);
				const FColor SideEdge = Pic.At(Margin + Offset.X + 1, Margin + Offset.Y + Side.Y / 2);
				TestTrue(At + TEXT(": the second window has the thin brown border"), FMath::Abs(SideEdge.R - Line.R) <= 4 && FMath::Abs(SideEdge.G - Line.G) <= 4);
				int32 Light = 0;
				for (int32 Y = Margin + Offset.Y; Y < Margin + Offset.Y + Side.Y; ++Y)
				{
					for (int32 X = Margin + Offset.X; X < Margin + Offset.X + Side.X; ++X)
					{
						Light += Pic.At(X, Y).R > 200 && Pic.At(X, Y).G > 190 ? 1 : 0;
					}
				}
				TestTrue(At + FString::Printf(TEXT(": the second window's title drew (%d light pixels)"), Light), Light > 40);
				PersonalUIWholePicture::Compare(*this, ThemeDir(), Step, Name, Pic, Base);
			}
			Scope.MoreSpells.Reset();
			Scope.Effects.Reset();
		}
	}
	PersonalUIScale::SetTestStep(0);
	FPersonalUIStyle::Get().SyncStep();
	return true;
}
#endif
