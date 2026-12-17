#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/GameInstance.h"
#include "ACEDatSubsystem.h"
#include "ACETypes.h"
#include "Tests/ACETestDatDirectory.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIServerRow.h"
#include "Personal/UI/PersonalUIChess.h"
#include "Personal/UI/PersonalUIDatArt.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUILoot.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUISalvage.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Widgets/Layout/SBox.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUITrade.h"
#include "Personal/UI/PersonalUIVendor.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/** Layout dump: the windows the server opens (examine, loot and its right-click menu, vendor, salvage, trade, chess). */
namespace PersonalUILayoutDumpServer
{
	using FRetailVendor = FPersonalNewInterface::FRetailVendor;
	using EVendorAct = FPersonalNewInterface::EVendorAct;

	FACEAppraisalInfo PlayerInfo()
	{
		FACEAppraisalInfo I;
		I.ObjectGuid = 0x50000002;
		I.Name = TEXT("Test Name");
		I.bSuccess = true;
		I.bIsCreature = true;
		I.Level = 251;
		I.Strength = 375; I.Endurance = 447; I.Coordination = 375; I.Quickness = 405; I.Focus = 430; I.Self = 445;
		I.Health = 689; I.MaxHealth = 689; I.Stamina = 843; I.MaxStamina = 843; I.Mana = 776; I.MaxMana = 776;
		I.StringProperties.Add(5, TEXT("Adventurer"));
		I.IntProperties.Add(30, 1);
		I.StringProperties.Add(21, TEXT("Monarch Name"));
		I.StringProperties.Add(35, TEXT("Patron Name"));
		I.IntProperties.Add(281, 4);
		I.IntProperties.Add(289, 1200);
		I.ArmorLevels = {860, 1214, 1092, 1053, 1191, 826, 1153, 1079, 934};
		I.DamageRating = 41; I.CritDamageRating = 20; I.DamageResistRating = 17; I.CritDamageResistRating = 13;
		I.IntProperties.Add(125, 7976113);
		I.IntProperties.Add(390, 9);
		return I;
	}

	FACEAppraisalInfo CreatureInfo()
	{
		FACEAppraisalInfo I;
		I.ObjectGuid = 0x80002222;
		I.Name = TEXT("Young Mosswart");
		I.bSuccess = true;
		I.bIsCreature = true;
		I.Level = 12;
		I.Strength = 60; I.Endurance = 70; I.Coordination = 55; I.Quickness = 50; I.Focus = 40; I.Self = 40;
		I.Health = 64; I.MaxHealth = 64; I.Stamina = 120; I.MaxStamina = 120; I.Mana = 40; I.MaxMana = 40;
		return I;
	}

	const TCHAR* SpellDetails = TEXT("Life Magic\nDifficulty: 325\nBase mana: 70\nRange: 5.0 m + 0.250 m per skill point\nBase duration: 240 seconds\n\nIncreases damage the target takes from acid by 185%.\n\nIngredients: Platinum Scarab, Prismatic Taper (4)");

	/** A made-up chest: two side packs and five items; the character with a main pack and three side packs. */
	struct FLootWorld
	{
		int32 Container = 0x7A000001;
		int32 Shown = 0x7A000001;
		TArray<int32> Packs = {0x7A000101, 0x7A000102};
		TMap<int32, TArray<int32>> Items;
		TMap<int32, FACEWorldObject> Objects;
		FPersonalUIBackpackSnapshot Snapshot;

		FLootWorld()
		{
			Items.Add(Container, {0x7B000001, 0x7B000002, 0x7B000003, 0x7B000004, 0x7B000005});
			Items.Add(0x7A000101, {0x7B000011});
			Items.Add(0x7A000102, {});
			auto Add = [this](int32 Guid, const TCHAR* Name, int32 Stack, int32 Items2, int32 Packs2)
			{
				FACEWorldObject O;
				O.Guid = Guid;
				O.Name = Name;
				O.StackSize = Stack;
				O.ItemsCapacity = Items2;
				O.ContainersCapacity = Packs2;
				Objects.Add(Guid, O);
			};
			Add(Container, TEXT("Chest"), 1, 60, 10);
			Add(0x7A000101, TEXT("Sack"), 1, 24, 0);
			Add(0x7A000102, TEXT("Pouch"), 1, 24, 0);
			Add(0x7B000001, TEXT("Wand"), 1, 0, 0);
			Add(0x7B000002, TEXT("Armor"), 2, 0, 0);
			Add(0x7B000003, TEXT("Armor"), 4, 0, 0);
			Add(0x7B000004, TEXT("Wand"), 1, 0, 0);
			Add(0x7B000005, TEXT("Armor"), 1, 0, 0);
			Add(0x7B000011, TEXT("Gem"), 1, 0, 0);
			Snapshot.bValid = true;
			Snapshot.PlayerGuid = 0x50000001;
			FPersonalUIBackpackPack Main;
			Main.Guid = 0x50000001;
			Main.bMain = true;
			Main.Name = TEXT("Main pack");
			Main.Slots = 102;
			for (int32 I = 0; I < 3; ++I)
			{
				FPersonalUIBackpackItem It;
				It.Guid = 0x80000100 + I;
				Main.Items.Add(It);
			}
			FPersonalUIBackpackPack Salvage;
			Salvage.Guid = 0x80000200;
			Salvage.Name = TEXT("Salvage");
			Salvage.Slots = 24;
			FPersonalUIBackpackPack Junk;
			Junk.Guid = 0x80000300;
			Junk.Name = TEXT("Junk");
			Junk.Slots = 24;
			FPersonalUIBackpackPack Components;
			Components.Guid = 0x80000400;
			Components.Name = TEXT("Components");
			Components.Slots = 24;
			Snapshot.Packs = {Main, Salvage, Junk, Components};
			Snapshot.PackPlaces = 7;
		}

		PersonalUILoot::FSource Source()
		{
			PersonalUILoot::FSource S;
			S.Container = [this] { return Container; };
			S.Shown = [this] { return Container ? Shown : 0; };
			S.ShowPack = [this](int32 Pack) { Shown = Pack; };
			S.CloseRetail = [] {};
			S.Object = [this](int32 Guid, FACEWorldObject& Out) { const FACEWorldObject* O = Objects.Find(Guid); if (O) Out = *O; return O != nullptr; };
			S.Packs = [this](int32 C) { return C == Container ? Packs : TArray<int32>(); };
			S.Items = [this](int32 P) { const TArray<int32>* I = Items.Find(P); return I ? *I : TArray<int32>(); };
			S.Pickup = [](int32, int32& Into, int32& Merge) { Into = 0x50000001; Merge = 0; };
			S.Select = [](int32) {};
			S.Examine = [](int32) {};
			return S;
		}
	};

	/** The first widget of a type under a window's frame (the window's own widget inside it). */
	const SWidget* FindOfType(const SWidget* W, const FName& Type)
	{
		if (!W)
		{
			return nullptr;
		}
		if (W->GetType() == Type)
		{
			return W;
		}
		FChildren* Children = const_cast<SWidget*>(W)->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (const SWidget* Found = FindOfType(&Children->GetChildAt(I).Get(), Type))
			{
				return Found;
			}
		}
		return nullptr;
	}

	template <typename T>
	T* WindowWidget(const FString& Id, const TCHAR* Type)
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Id);
		return const_cast<T*>(static_cast<const T*>(FindOfType(Frame.Get(), FName(Type))));
	}

	struct FObjects
	{
		TMap<int32, FACEWorldObject> Map;
		void Add(int32 Guid, const TCHAR* Name, int32 Stack = 1, int32 Value = 100, uint32 ItemType = 0x2000)
		{
			FACEWorldObject O;
			O.Guid = Guid;
			O.Name = Name;
			O.StackSize = Stack;
			O.Value = Value;
			O.ItemType = ItemType;
			Map.Add(Guid, O);
		}
		TFunction<bool(int32, FACEWorldObject&)> Fn()
		{
			return [this](int32 Guid, FACEWorldObject& Out) { const FACEWorldObject* O = Map.Find(Guid); if (O) Out = *O; return O != nullptr; };
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpServerTest, "PersonalDump.UILayouts.Server",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpServerTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	using namespace PersonalUILayoutDumpServer;
	if (!CanDraw(*this))
	{
		return true;
	}
	FFixture Fixture(TEXT("Server"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	// The chess pieces are the game's pictures, read from the DAT files.
	UACEDatSubsystem* ArtDat = NewObject<UACEDatSubsystem>(NewObject<UGameInstance>());
	if (ArtDat->LoadDatDirectory(ACETestDatDirectory()) && ArtDat->GetTextureResolver())
	{
		PersonalUIDatArt::SetResolverForTests(ArtDat->GetTextureResolver());
	}
	else
	{
		AddInfo(TEXT("The DAT files are not on this computer: the chess pieces are not drawn."));
	}

	// Examine: an item, a spell, a player, a creature.
	using namespace PersonalUIExamine;
	FModel Item;
	Item.Kind = EKind::Item;
	Item.Title = TEXT("Item Name");
	Item.TopRows = {{TEXT("Value"), TEXT("20,360"), FLinearColor::White}, {TEXT("Burden"), TEXT("50"), FLinearColor::White}, {TEXT("Workmanship"), TEXT("Flawless (7)"), FLinearColor::White}};
	for (FRow& R : Item.TopRows) R.Color = FLinearColor::FromSRGBColor(FColor(0x79, 0xD2, 0x79));
	Item.Lines = {{TEXT("This item has been tinkered 13 times."), PersonalUIText::Ink()}, {FString(), FLinearColor::White},
		{TEXT("Bonus to Melee Defense: +19.0%."), PersonalUIText::Ink()}, {TEXT("Bonus to Magic Defense: +0.5%."), PersonalUIText::Ink()}, {FString(), FLinearColor::White},
		{TEXT("Spells: Nether Bolt VII, Aura of Incantation of Defender Self"), PersonalUIText::Ink()}, {FString(), FLinearColor::White},
		{TEXT("A long description that runs past the box so it scrolls: the rest of the item's text follows under it."), PersonalUIText::Ink()}};
	Item.bInscription = true;
	Item.bCanEdit = true;
	const FModel Spell = SpellModel(5345, TEXT("Olthoi's Gift"), 0, SpellDetails);
	FModel Player = CharacterModel(PlayerInfo(), {TEXT("Male Umbraen"), TEXT("Adventurer"), TEXT("Non-Player Killer")}, TEXT("Allegiance Name"), true);
	FModel Creature = CharacterModel(CreatureInfo(), {TEXT("Mosswart")}, FString(), false);
	for (FModel* M : {&Player, &Creature})
	{
		for (FRow& R : M->Stats) R.Color = FLinearColor::FromSRGBColor(FColor(0x79, 0xD2, 0x79));
	}
	const TPair<const TCHAR*, const FModel*> Models[] = {{TEXT("item"), &Item}, {TEXT("spell"), &Spell}, {TEXT("player"), &Player}, {TEXT("creature"), &Creature}};

	FLootWorld LW;
	const PersonalUILoot::FSource LootSource = LW.Source();

	// Vendor, salvage, trade, chess.
	FRetailVendor V;
	V.Vendor = 0x7C000001;
	V.Filter = 1;
	V.Filters = {1, 10};
	V.Stock = {0x7D000001, 0x7D000002, 0x7D000003};
	V.SellRate = 1.f;
	V.BuyRate = 1.f;
	V.Funds = 2147483647;
	FObjects Objects;
	Objects.Add(0x7D000001, TEXT("Book"), 1, 608);
	Objects.Add(0x7D000002, TEXT("Prismatic Taper"), 1, 10, 0x1000);
	Objects.Add(0x7D000003, TEXT("Parchment"), 1, 5);
	Objects.Add(0x80000101, TEXT("Wand"), 1, 200, 0x8000);
	for (int32 I = 0; I < 4; ++I)
	{
		Objects.Add(0x80000500 + I, TEXT("Thing"));
	}
	PersonalUIVendor::FSource VS;
	VS.Read = [&V](FRetailVendor& Out) { Out = V; return V.Vendor != 0; };
	VS.Act = [](EVendorAct, int32) {};
	VS.Object = Objects.Fn();
	VS.Examine = [](int32) {};
	FPersonalNewInterface::FRetailSalvage Salvage;
	Salvage.Tool = 1;
	PersonalUISalvage::FSource SS;
	SS.Read = [&Salvage](FPersonalNewInterface::FRetailSalvage& Out) { Out = Salvage; return Salvage.Tool != 0; };
	SS.Act = [](FPersonalNewInterface::ESalvageAct, int32) { return true; };
	SS.Object = Objects.Fn();
	FPersonalNewInterface::FRetailTrade Trade;
	Trade.bOpen = true;
	Trade.PartnerName = TEXT("Test Name");
	PersonalUITrade::FSource TS;
	TS.Read = [&Trade](FPersonalNewInterface::FRetailTrade& Out) { Out = Trade; return Trade.bOpen; };
	TS.Act = [](FPersonalNewInterface::ETradeAct, int32) {};
	TS.Object = Objects.Fn();
	FPersonalNewInterface::FRetailChess Chess;
	PersonalUIChess::FSource CS;
	CS.Read = [&Chess](FPersonalNewInterface::FRetailChess& Out) { Out = Chess; return true; };
	PersonalUIVendor::SetSourceForTests(&VS);
	PersonalUISalvage::SetSourceForTests(&SS);
	PersonalUITrade::SetSourceForTests(&TS);
	PersonalUIChess::SetSourceForTests(&CS);
	ON_SCOPE_EXIT
	{
		PersonalUIVendor::SetSourceForTests(nullptr);
		PersonalUISalvage::SetSourceForTests(nullptr);
		PersonalUITrade::SetSourceForTests(nullptr);
		PersonalUIChess::SetSourceForTests(nullptr);
		PersonalUIVendor::Reset();
		PersonalUISalvage::Reset();
		PersonalUITrade::Reset();
		PersonalUIChess::Reset();
		PersonalUILoot::SetSourceForTests(nullptr);
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUILoot::Reset();
		PersonalUIDatArt::SetResolverForTests(nullptr);
		ArtDat->Deinitialize();
	};
	struct FShot
	{
		const TCHAR* Window;
		const TCHAR* State;
		FString Id;
		TFunction<void()> Setup;
	};
	TArray<FShot> Shots;
	Shots.Add({TEXT("vendor"), TEXT("items"), PersonalUIVendor::WindowId, [&] { V.Page = 0; V.Selected = 0x7D000001; V.Amount = 0; V.AmountMax = 1; PersonalUIVendor::Reset(); PersonalUIVendor::Tick(0.f); }});
	Shots.Add({TEXT("vendor"), TEXT("buying"), PersonalUIVendor::WindowId, [&] { V.Page = 1; V.Buy = {{1, 0x7D000001}, {1, 0x7D000002}, {1, 0x7D000003}}; V.Selected = 0x7D000002; PersonalUIVendor::Reset(); PersonalUIVendor::Tick(0.f); }});
	Shots.Add({TEXT("vendor"), TEXT("selling"), PersonalUIVendor::WindowId, [&] { V.Page = 2; V.Sell.Reset(); V.SellSelected = 0; PersonalUIVendor::Reset(); PersonalUIVendor::Tick(0.f); }});
	Shots.Add({TEXT("salvage"), TEXT("empty"), PersonalUISalvage::WindowId, [&] { Salvage.Queue.Reset(); PersonalUISalvage::Reset(); PersonalUISalvage::Tick(0.f); }});
	Shots.Add({TEXT("salvage"), TEXT("items"), PersonalUISalvage::WindowId, [&] { Salvage.Queue = {int32(0x80000500), int32(0x80000501), int32(0x80000502)}; PersonalUISalvage::Reset(); PersonalUISalvage::Tick(0.f); }});
	Shots.Add({TEXT("trade"), TEXT("you_accepted"), PersonalUITrade::WindowId, [&] { Trade.Other = {int32(0x80000500), int32(0x80000501), int32(0x80000502), int32(0x80000503)}; Trade.Self = {int32(0x80000500), int32(0x80000501), int32(0x80000502)}; Trade.bSelfAccepted = true; Trade.bOtherAccepted = false; PersonalUITrade::Reset(); PersonalUITrade::Tick(0.f); }});
	Shots.Add({TEXT("trade"), TEXT("other_accepted"), PersonalUITrade::WindowId, [&] { Trade.bSelfAccepted = false; Trade.bOtherAccepted = true; PersonalUITrade::Reset(); PersonalUITrade::Tick(0.f); }});
	Shots.Add({TEXT("chess"), TEXT("not_in_game"), PersonalUIChess::WindowId, [&] { Chess = FPersonalNewInterface::FRetailChess(); PersonalUIChess::Reset(); PersonalUIChess::Open(TEXT("test")); }});
	Shots.Add({TEXT("chess"), TEXT("new_game"), PersonalUIChess::WindowId, [&]
	{
		Chess.bActive = Chess.bStarted = true;
		Chess.MyColor = 0;
		Chess.TurnColor = 0;
		Chess.Squares.Init(0, 64);
		static const int8 Back[8] = {4, 2, 3, 5, 6, 3, 2, 4};
		for (int32 X = 0; X < 8; ++X) { Chess.Squares[X] = Back[X]; Chess.Squares[8 + X] = 1; Chess.Squares[48 + X] = -1; Chess.Squares[56 + X] = -Back[X]; }
		PersonalUIChess::Reset();
		PersonalUIChess::Open(TEXT("test"));
	}});

	for (const int32 Scale : Scales())
	{
		// Tall enough for the examine window as the default layout opens it (1107 css px high).
		const FIntPoint Screen = SetStep(Scale, FVector2D(1300.0, 1200.0));
		const FIntPoint At(PersonalUISizes::CssPx(48.f, Scale), PersonalUISizes::CssPx(48.f, Scale));
		for (const TPair<const TCHAR*, const FModel*>& M : Models)
		{
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Forget(WindowId);
			PersonalUIWindows::Open(MakeSpec(*M.Value), SNew(SPersonalUIExamine).Model(*M.Value), EPersonalUIPressLook::Ready);
			D.MoveTo(WindowId, At);
			DumpDesk(*this, TEXT("examine"), M.Key, Scale, WindowId, Screen);
		}
		PersonalUIWindows::CloseAll();

		// Loot, then its item menu with the Move to Pack submenu open.
		PersonalUILoot::SetSourceForTests(&LootSource);
		PersonalUIBackpack::SetSnapshotForTests(&LW.Snapshot);
		PersonalUILoot::Reset();
		PersonalUIWindows::Forget(PersonalUILoot::WindowId);
		PersonalUILoot::Tick(0.f);
		D.MoveTo(PersonalUILoot::WindowId, At);
		PersonalUILoot::Selection().Clear();
		PersonalUILoot::ItemClicked(0x7B000002, false, false);
		DumpDesk(*this, TEXT("loot"), TEXT("chest"), Scale, PersonalUILoot::WindowId, Screen);
		{
			// The loot window's item menu, alone, with its Move to Pack list open (the screen wide enough for it on the right).
			TArray<FPersonalUIMenuItem> Items;
			for (const TCHAR* Text : {TEXT("Examine"), TEXT("Loot Selected"), TEXT("Loot All"), TEXT("Move to Pack")})
			{
				Items.AddDefaulted_GetRef().Text = Text;
			}
			for (const TCHAR* Pack : {TEXT("Main pack"), TEXT("Salvage"), TEXT("Junk"), TEXT("Components")})
			{
				Items[3].Sub.AddDefaulted_GetRef().Text = Pack;
			}
			const TSharedRef<SPersonalUIMenu> Menu = SNew(SPersonalUIMenu).Items(Items);
			const FIntPoint Size = Menu->SizePx();
			const FIntPoint SubSize = SPersonalUIMenu::MeasurePx(Items[3].Sub, false, 150, Scale);
			const int32 M = PersonalUISizes::CssPx(32.f, Scale);
			const FIntPoint Room(M + Size.X + SubSize.X + 2 * M, M + Size.Y + SubSize.Y + M);
			SPersonalUIMenu::SetScreenForTests(FSlateRect(0.f, 0.f, float(Room.X + 4000), float(Room.Y + 4000)));
			const TSharedRef<SWidget> Content = SNew(SBox).Padding(float(M), float(M), 0.f, 0.f).HAlign(HAlign_Left).VAlign(VAlign_Top)
				[SNew(SPersonalUIScaler)[SNew(SBox).WidthOverride(PersonalUIScale::Units(Size.X)).HeightOverride(PersonalUIScale::Units(Size.Y))[Menu]]];
			Paint(Content, Room);
			Menu->OpenSub(3);
			const SWidget* Own = &Menu.Get();
			Dump(*this, TEXT("menus"), TEXT("item_menu_with_submenu"), Scale, Content, [Own]() { return Own; }, Room);
			SPersonalUIMenu::SetScreenForTests(TOptional<FSlateRect>());
		}		PersonalUILoot::SetSourceForTests(nullptr);
		PersonalUIBackpack::SetSnapshotForTests(nullptr);
		PersonalUILoot::Reset();

		for (const FShot& Shot : Shots)
		{
			PersonalUIVendor::Reset();
			PersonalUISalvage::Reset();
			PersonalUITrade::Reset();
			PersonalUIChess::Reset();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Forget(Shot.Id);
			Shot.Setup();
			D.MoveTo(Shot.Id, At);
			DumpDesk(*this, Shot.Window, Shot.State, Scale, Shot.Id, Screen);
		}

		// Filled: the loot window with a chest of more items than fit (stacks, one selected, one hovered) and empty pack places; the vendor's
		// stock, buying and selling lists longer than the row; the salvage queue and both sides of a trade longer than their rows. Item icons
		// are plain colors (the art needs a pack's state).
		{
			const FColor IconColor(0x8a, 0x5a, 0x2a);
			ArtTints().Add(IconColor, TEXT("item icon"));
			const FSlateBrush* IconBrush = ArtBrush(IconColor, TEXT("item icon"));
			FPersonalUIBackpackArt Art;
			Art.Item = [IconBrush](const FPersonalUIBackpackItem&) { FPersonalUIBackpackIcons I; I.Icon = IconBrush; return I; };
			FLootWorld Full;
			Full.Objects[Full.Container].ItemsCapacity = 60;
			const TCHAR* Names[] = {TEXT("Wand"), TEXT("Armor"), TEXT("Gem"), TEXT("Scroll"), TEXT("Potion"), TEXT("Ring"), TEXT("Necklace"), TEXT("Bracelet")};
			TArray<int32>& InChest = Full.Items[Full.Container];
			InChest.Reset();
			for (int32 I = 0; I < 26; ++I)
			{
				const int32 Guid = 0x7B000100 + I;
				FACEWorldObject O;
				O.Guid = Guid;
				O.Name = Names[I % UE_ARRAY_COUNT(Names)];
				O.StackSize = I % 4 == 2 ? 5 + I : 1;
				Full.Objects.Add(Guid, O);
				InChest.Add(Guid);
			}
			const PersonalUILoot::FSource FullSource = Full.Source();
			PersonalUILoot::SetSourceForTests(&FullSource);
			PersonalUIBackpack::SetSnapshotForTests(&Full.Snapshot);
			PersonalUIBackpack::SetArtForTests(&Art);
			PersonalUIWindows::CloseAll();
			PersonalUILoot::Reset();
			PersonalUIWindows::Forget(PersonalUILoot::WindowId);
			PersonalUILoot::Tick(0.f);
			D.MoveTo(PersonalUILoot::WindowId, At);
			PersonalUILoot::Selection().Clear();
			PersonalUILoot::ItemClicked(0x7B000102, false, false);
			PersonalUILoot::Tick(0.f);
			Paint(DeskScene(), Screen);
			DumpDesk(*this, TEXT("loot"), TEXT("chest_filled"), Scale, PersonalUILoot::WindowId, Screen, []()
			{
				if (const SPersonalUILoot* L = WindowWidget<SPersonalUILoot>(PersonalUILoot::WindowId, TEXT("SPersonalUILoot")))
				{
					Hover(L->FindItemSlot(0x7B000104));
				}
			});
			PersonalUILoot::SetSourceForTests(nullptr);
			PersonalUILoot::Reset();
			PersonalUIWindows::CloseAll();

			// Twenty-six things for the vendor, the salvage and the trade: some stacks.
			const TCHAR* Goods[] = {TEXT("Book"), TEXT("Prismatic Taper"), TEXT("Parchment"), TEXT("Ink"), TEXT("Quill"), TEXT("Scarab"), TEXT("Lantern"), TEXT("Rope")};
			TArray<int32> Many;
			for (int32 I = 0; I < 26; ++I)
			{
				const int32 Guid = 0x7D000100 + I;
				Objects.Add(Guid, Goods[I % UE_ARRAY_COUNT(Goods)], I % 3 == 1 ? 10 * (I + 1) : 1, 50 + 37 * I, I % 2 ? 0x1000 : 0x2000);
				Many.Add(Guid);
			}
			struct FFilledShot
			{
				const TCHAR* Window;
				const TCHAR* State;
				FString Id;
				TFunction<void()> Setup;
				TFunction<void()> HoverIt;
			};
			const FRetailVendor KeptVendor = V;
			const FPersonalNewInterface::FRetailSalvage KeptSalvage = Salvage;
			const FPersonalNewInterface::FRetailTrade KeptTrade = Trade;
			auto HoverRowSlot = [](const FString& Id, const TCHAR* Type, int32 Index, bool bSelfRow)
			{
				const SWidget* W = FindOfType(PersonalUIWindows::Find(Id).Get(), FName(Type));
				const SPersonalUIServerRow* Row = static_cast<const SPersonalUIServerRow*>(FindOfType(W, FName(TEXT("SPersonalUIServerRow"))));
				if (bSelfRow && W)
				{
					Row = static_cast<const SPersonalUIServerRow*>(static_cast<const SPersonalUITrade*>(W)->GetRow(true).Get());
				}
				if (Row)
				{
					Hover(Row->GetSlot(Index));
				}
			};
			const FFilledShot Filled[] = {
				{TEXT("vendor"), TEXT("items_filled"), PersonalUIVendor::WindowId, [&] { V.Page = 0; V.Stock = Many; V.Selected = Many[1]; V.Amount = 0; V.AmountMax = 1; PersonalUIVendor::Reset(); PersonalUIVendor::Tick(0.f); },
					[&] { HoverRowSlot(PersonalUIVendor::WindowId, TEXT("SPersonalUIVendor"), 3, false); }},
				{TEXT("vendor"), TEXT("buying_filled"), PersonalUIVendor::WindowId, [&] { V.Page = 1; V.Stock = Many; V.Buy.Reset(); for (int32 I = 0; I < 24; ++I) V.Buy.Add({1 + I % 3, Many[I]}); V.Selected = Many[2]; PersonalUIVendor::Reset(); PersonalUIVendor::Tick(0.f); },
					[&] { HoverRowSlot(PersonalUIVendor::WindowId, TEXT("SPersonalUIVendor"), 4, false); }},
				{TEXT("vendor"), TEXT("selling_filled"), PersonalUIVendor::WindowId, [&] { V.Page = 2; V.Sell.Reset(); for (int32 I = 0; I < 23; ++I) V.Sell.Add({1, Many[I]}); V.SellSelected = Many[0]; V.Pyreals = 125000; PersonalUIVendor::Reset(); PersonalUIVendor::Tick(0.f); },
					[&] { HoverRowSlot(PersonalUIVendor::WindowId, TEXT("SPersonalUIVendor"), 2, false); }},
				{TEXT("salvage"), TEXT("items_filled"), PersonalUISalvage::WindowId, [&] { Salvage.Queue = Many; Salvage.Queue.SetNum(21); PersonalUISalvage::Reset(); PersonalUISalvage::Tick(0.f); },
					[&] { HoverRowSlot(PersonalUISalvage::WindowId, TEXT("SPersonalUISalvage"), 2, false); }},
				{TEXT("trade"), TEXT("items_filled"), PersonalUITrade::WindowId, [&] { Trade.Other = Many; Trade.Other.SetNum(14); Trade.Self = Many; Trade.Self.RemoveAt(0, 12); Trade.Self.SetNum(12);
					Trade.bSelfAccepted = false; Trade.bOtherAccepted = true; PersonalUITrade::Reset(); PersonalUITrade::Tick(0.f); },
					[&] { HoverRowSlot(PersonalUITrade::WindowId, TEXT("SPersonalUITrade"), 3, true); }},
			};
			for (const FFilledShot& Shot : Filled)
			{
				PersonalUIVendor::Reset();
				PersonalUISalvage::Reset();
				PersonalUITrade::Reset();
				PersonalUIWindows::CloseAll();
				PersonalUIWindows::Forget(Shot.Id);
				Shot.Setup();
				D.MoveTo(Shot.Id, At);
				Paint(DeskScene(), Screen);
				DumpDesk(*this, Shot.Window, Shot.State, Scale, Shot.Id, Screen, Shot.HoverIt);
			}
			V = KeptVendor;
			Salvage = KeptSalvage;
			Trade = KeptTrade;
			PersonalUIVendor::Reset();
			PersonalUISalvage::Reset();
			PersonalUITrade::Reset();
			PersonalUIWindows::CloseAll();
			PersonalUIBackpack::SetArtForTests(nullptr);
			PersonalUIBackpack::SetSnapshotForTests(nullptr);
		}
	}
	PersonalUIWindows::CloseAll();
	return true;
}
#endif
