#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/Personal/PersonalUILayoutDump.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Layout/SBox.h"
#include "ACETypes.h"
#include "Personal/PersonalObjectClass.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Personal/UI/PersonalCombatTextWidget.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAutopack.h"
#include "Personal/UI/PersonalUIAutopackWindow.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Personal/UI/PersonalUIGlobalInventoryWindow.h"
#include "Personal/UI/PersonalUIHouse.h"
#include "Personal/UI/PersonalUIHoverCard.h"
#include "Personal/UI/PersonalUIHoverCardWidget.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPluginBar.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIServerQuestions.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"

/**
 * Layout dump: Autopack, Global Inventory and Find Target (each tab), the House window (each tab) and its question, the plugin bar, the
 * hover card (an item, a spell, held with Shift), a drop-down open, a tooltip, and the health bars.
 */
namespace PersonalUILayoutDumpTools
{
	using FRetailHouse = FPersonalNewInterface::FRetailHouse;
	using FRetailHouseLine = FPersonalNewInterface::FRetailHouseLine;
	using EHouseAct = FPersonalNewInterface::EHouseAct;

	PersonalUIAutopack::FCondition Cond(PersonalUIAutopack::EField Field, PersonalUIAutopack::ETest Test, const FString& Text = FString(), int32 Number = 0, uint32 Bits = 0)
	{
		PersonalUIAutopack::FCondition C = PersonalUIAutopack::MakeCondition(Field);
		C.Test = Test;
		C.Text = Text;
		C.Number = Number;
		C.Bits = Bits;
		return C;
	}

	/** Eight rules, as the Autopack tests' mock-up: the table scrolls. */
	void Rules()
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
		Rule(TEXT("Shirt"), 1, {Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Clothing))});
		Rule(TEXT("Leggings"), 1, {Cond(EField::Name, ETest::Matches, TEXT("Leggings")), Cond(EField::ObjectClass, ETest::Is, FString(), int32(E::Armor)),
			Cond(EField::Material, ETest::Is, FString(), 52), Cond(EField::Value, ETest::AtLeast, FString(), 500)});
		Rule(TEXT("Rings"), 3, {Cond(EField::EquipSlot, ETest::Is, FString(), 0, 1u << 2)});
	}

	/** A made-up crystal: the offer, the items given (as the housing tests'). */
	struct FHouseWorld
	{
		FRetailHouse H;
		TMap<int32, FACEWorldObject> Objects;

		FHouseWorld()
		{
			H.Lord = 0x7A000001;
			H.Type = 1;
			H.PlayerGuid = 0x50000001;
			AddObject(int32(0x80000301), TEXT("Trade Note (250,000)"), 1);
			AddObject(int32(0x80000302), TEXT("Trade Note (50,000)"), 1);
			AddObject(int32(0x80000303), TEXT("Writ of Refuge"), 1);
			AddObject(int32(0x80000304), TEXT("Littoral Siraluun Claw"), 1);
		}
		void AddObject(int32 Guid, const TCHAR* Name, int32 Stack)
		{
			FACEWorldObject O;
			O.Guid = Guid;
			O.Name = Name;
			O.StackSize = Stack;
			Objects.Add(Guid, O);
		}
		void Buy(int64 Given)
		{
			H.bRentTab = false;
			H.OwnerGuid = 0;
			H.OwnerName.Reset();
			H.Lines.Reset();
			const TCHAR* Names[] = {TEXT("Pyreals"), TEXT("Writ of Refuge"), TEXT("Littoral Siraluun Claw")};
			for (int32 I = 0; I < 3; ++I)
			{
				FRetailHouseLine L;
				L.Name = Names[I];
				L.Required = I == 0 ? 300000 : 1;
				L.Given = I == 0 ? FMath::Min<int64>(Given, 300000) : (Given >= 300000 ? 1 : 0);
				H.Lines.Add(L);
			}
			H.bCanPay = Given >= 300000;
		}
		void Maintenance(int64 Given, bool bCanPay)
		{
			H.bRentTab = true;
			H.OwnerGuid = 0x50000002;
			H.OwnerName = TEXT("Test Name");
			FRetailHouseLine L;
			L.Name = TEXT("Pyreals");
			L.Required = 30000;
			L.Given = Given;
			H.Lines = {L};
			H.bCanPay = bCanPay;
		}
		PersonalUIHouse::FSource Source()
		{
			PersonalUIHouse::FSource S;
			S.Read = [this](FRetailHouse& Out) { Out = H; return H.Lord != 0; };
			S.Act = [](EHouseAct, int32, int32) {};
			S.Object = [this](int32 Guid, FACEWorldObject& Out) { const FACEWorldObject* O = Objects.Find(Guid); if (O) Out = *O; return O != nullptr; };
			S.Examine = [](int32) {};
			return S;
		}
	};

	/** The plugin bar's source: the Plugin Manager and five plugins (their own emblems), one open. */
	struct FPlugins
	{
		PersonalUIPluginBar::FSource Source;
		TArray<FString> Ids = {TEXT("__manager"), TEXT("ucm"), TEXT("waypoint"), TEXT("waypoint.map"), TEXT("looteditor"), TEXT("newinterface")};
		bool bHorizontal = true;
		int32 Revision = 1;
		FPlugins()
		{
			Source.Entries = [this] { return Ids; };
			Source.Signature = [this] { return FString::Printf(TEXT("%s|%d"), bHorizontal ? TEXT("horizontal") : TEXT("vertical"), Revision); };
			Source.IsOpen = [](const FString& Id) { return Id == TEXT("waypoint"); };
			Source.Visible = [] { return true; };
			Source.Horizontal = [this] { return bHorizontal; };
			Source.Minimized = [] { return false; };
			Source.Texture = [](const FString&) -> UTexture2D* { return nullptr; };
			Source.Toggle = [](const FString&) {};
			Source.SetMinimized = [](bool) {};
			Source.Title = [](const FString& Id) { return Id == PersonalUIPluginBar::ManagerId ? FString(TEXT("Plugin Manager")) : Id; };
			Source.BeginReorder = [](const FString&) { return FReply::Unhandled(); };
			Source.SendNewWindowsBack = [] {};
			Source.HisPlace = [] { return FVector2D(8, 80); };
			Source.SlateScale = [] { return 1.f; };
			PersonalUIPluginBar::SetSourceForTests(&Source);
			PersonalUIPluginBar::ResetForTests();
		}
		~FPlugins()
		{
			PersonalUIPluginBar::ResetForTests();
			PersonalUIPluginBar::SetSourceForTests(nullptr);
		}
	};

	FString TabFile(const FString& Name)
	{
		FString Out;
		for (const TCHAR C : Name.ToLower())
		{
			Out.AppendChar(FChar::IsAlnum(C) ? C : TEXT('_'));
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPersonalLayoutDumpToolsTest, "PersonalDump.UILayouts.Tools",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPersonalLayoutDumpToolsTest::RunTest(const FString& Parameters)
{
	using namespace PersonalUILayoutDump;
	using namespace PersonalUILayoutDumpTools;
	if (!CanDraw(*this))
	{
		return true;
	}
	FFixture Fixture(TEXT("Tools"));
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	PersonalUIFeatures::ResetForTests(true);
	FHouseWorld HW;
	const PersonalUIHouse::FSource HouseSource = HW.Source();
	PersonalUIHouse::SetSourceForTests(&HouseSource);
	ON_SCOPE_EXIT
	{
		PersonalUIHouse::SetSourceForTests(nullptr);
		PersonalUIHouse::Reset();
		PersonalUIAutopackWindow::ResetForTests();
		PersonalUIAutopack::ResetForTests();
		PersonalUIGlobalInventoryWindow::ResetForTests();
		PersonalUIGlobalInventory::ResetForTests(false);
		PersonalUIFindTargetWindow::ResetForTests();
		PersonalUIWindows::CloseAll();
		PersonalUIFeatures::ResetForTests(false);
	};
	for (const int32 Scale : Scales())
	{
		auto Css = [Scale](float V) { return PersonalUISizes::CssPx(V, Scale); };
		const FIntPoint Screen = SetStep(Scale, FVector2D(1400.0, 1000.0));
		const FIntPoint At(Css(40.f), Css(40.f));

		// Autopack: the mock-up's rules, a rule with three conditions selected.
		PersonalUIWindows::CloseAll();
		PersonalUIAutopack::ResetForTests();
		PersonalUIAutopackWindow::ResetForTests();
		Rules();
		PersonalUIAutopackWindow::Open(TEXT("test"));
		D.MoveTo(PersonalUIAutopackWindow::WindowId, At);
		if (const TSharedPtr<SPersonalUIAutopackWindow> W = PersonalUIAutopackWindow::Content())
		{
			W->Tick(FGeometry(), 0.0, 0.f);
			W->SelectRule(4, TEXT("test"));
			W->Tick(FGeometry(), 0.0, 0.f);
		}
		DumpDesk(*this, TEXT("autopack"), TEXT("rule_selected"), Scale, PersonalUIAutopackWindow::WindowId, Screen);
		PersonalUIAutopackWindow::Close(TEXT("test"));

		// Global Inventory: each tab (no characters saved).
		PersonalUIWindows::CloseAll();
		PersonalUIGlobalInventory::ResetForTests(true);
		PersonalUIGlobalInventoryWindow::ResetForTests();
		PersonalUIGlobalInventoryWindow::Open(TEXT("test"));
		D.MoveTo(PersonalUIGlobalInventoryWindow::WindowId, At);
		for (const TPair<PersonalUIGlobalInventory::ETab, const TCHAR*> Tab : {TPair<PersonalUIGlobalInventory::ETab, const TCHAR*>{PersonalUIGlobalInventory::ETab::Inventory, TEXT("inventory")},
			{PersonalUIGlobalInventory::ETab::Characters, TEXT("characters")}, {PersonalUIGlobalInventory::ETab::Settings, TEXT("settings")}})
		{
			PersonalUIGlobalInventoryWindow::ShowTab(Tab.Key, TEXT("test"));
			if (const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = PersonalUIGlobalInventoryWindow::Content())
			{
				W->Tick(FGeometry(), 0.0, 0.f);
				W->Tick(FGeometry(), 0.0, 0.f);
			}
			DumpDesk(*this, TEXT("global_inventory"), Tab.Value, Scale, PersonalUIGlobalInventoryWindow::WindowId, Screen);
		}
		PersonalUIGlobalInventoryWindow::Close(TEXT("test"));

		// Find Target: each tab (nothing nearby).
		PersonalUIWindows::CloseAll();
		PersonalUIFindTargetWindow::ResetForTests();
		PersonalUIFindTargetWindow::Open(TEXT("test"));
		D.MoveTo(PersonalUIFindTarget::WindowId, At);
		for (int32 T = 0; T < PersonalUIFindTargetWindow::NumTabs; ++T)
		{
			const PersonalUIFindTargetWindow::ETab Tab = PersonalUIFindTargetWindow::ETab(T);
			PersonalUIFindTargetWindow::ShowTab(Tab, TEXT("test"));
			DumpDesk(*this, TEXT("find_target"), TabFile(PersonalUIFindTargetWindow::TabName(Tab)), Scale, PersonalUIFindTarget::WindowId, Screen);
		}
		PersonalUIFindTargetWindow::Close(TEXT("test"));

		// The House window: buying (nothing given, everything given), maintenance (to pay, paid).
		struct FHouseState
		{
			const TCHAR* State;
			TFunction<void()> Set;
		};
		const FHouseState States[] = {
			{TEXT("buy"), [&] { HW.Buy(0); HW.H.Items.Reset(); HW.H.Selected = 0; }},
			{TEXT("buy_ready"), [&] { HW.Buy(300000); HW.H.Items = {int32(0x80000301), int32(0x80000302), int32(0x80000303), int32(0x80000304)}; HW.H.Selected = 0; }},
			{TEXT("maintenance"), [&] { HW.Maintenance(30000, true); HW.H.Items = {int32(0x80000302)}; HW.H.Selected = 0; }},
			{TEXT("maintenance_paid"), [&] { HW.Maintenance(30000, false); HW.H.Items.Reset(); HW.H.Selected = 0; }},
		};
		for (const FHouseState& St : States)
		{
			PersonalUIHouse::Reset();
			PersonalUIWindows::CloseAll();
			PersonalUIWindows::Forget(PersonalUIHouse::WindowId);
			HW.H.Lord = 0x7A000001;
			St.Set();
			PersonalUIHouse::Tick(0.f);
			D.MoveTo(PersonalUIHouse::WindowId, At);
			DumpDesk(*this, TEXT("house"), St.State, Scale, PersonalUIHouse::WindowId, Screen);
		}
		PersonalUIHouse::Reset();
		PersonalUIWindows::CloseAll();

		// A question window: the House window's question before buying.
		DumpWidget(*this, TEXT("question"), TEXT("buy_house"), Scale, SNew(SPersonalUIConfirm).Form(PersonalUIServerQuestions::HouseForm(true)), Css(48.f));

		// The plugin bar: horizontal and vertical.
		{
			FPlugins Plugins;
			for (const bool bHorizontal : {true, false})
			{
				PersonalUIWindows::CloseAll();
				Plugins.bHorizontal = bHorizontal;
				Plugins.Revision++;
				PersonalUIPluginBar::SyncForTests();
				D.MoveTo(PersonalUIPluginBar::WindowId, At);
				DumpDesk(*this, TEXT("plugin_bar"), bHorizontal ? TEXT("horizontal") : TEXT("vertical"), Scale, PersonalUIPluginBar::WindowId, Screen);
			}
			PersonalUIWindows::CloseAll();
		}

		// The hover card: an item (its name and nothing known of it), a spell, the spell held with Shift.
		{
			using namespace PersonalUIHoverCard;
			FItem Item;
			Item.Name = TEXT("Item Name");
			DumpWidget(*this, TEXT("hover_card"), TEXT("item"), Scale, SNew(SPersonalUIHoverCard, BuildItem(Item, FViewer(), FNames())).Step(Scale), Css(12.f), false);
			const FSpell Spell = SpellFromExamination(2345, TEXT("Incantation of Deception Mastery Self"),
				TEXT("Creature Enchantment\nDifficulty: 400\nBase mana: 80\nTarget: Self\nBase duration: 5400 seconds\n\nIncreases the caster's Deception skill by 45 points.\n\nIngredients: Mana Scarab, Prismatic Taper (4)"));
			DumpWidget(*this, TEXT("hover_card"), TEXT("spell"), Scale, SNew(SPersonalUIHoverCard, BuildSpell(Spell)).Step(Scale), Css(12.f), false);
			const TSharedRef<SPersonalUIHoverCard> Held = SNew(SPersonalUIHoverCard, BuildSpell(Spell)).Step(Scale);
			Held->SetHeld(true);
			DumpWidget(*this, TEXT("hover_card"), TEXT("spell_held"), Scale, Held, Css(12.f), false);
		}

		// A drop-down, open; a tooltip.
		{
			TSharedPtr<SPersonalUISelect> Select;
			const TSharedRef<SWidget> Box = SNew(SBox).WidthOverride(PersonalUIScale::Units(Css(260.f))).HeightOverride(PersonalUIScale::Units(Css(200.f))).HAlign(HAlign_Left).VAlign(VAlign_Top)
				[SAssignNew(Select, SPersonalUISelect).WidthCss(150).Options({TEXT("Sort by Type"), TEXT("Sort by Name"), TEXT("Sort by Burden")})];
			Select->Open();
			// The face is the window; the open list paints after it, as a pop-up.
			SetExtraRoots([Select]() { TArray<const SWidget*> R; if (Select->GetList()) { R.Add(Select->GetList().Get()); } return R; });
			const int32 M = Css(24.f);
			const FIntPoint Room(Css(260.f) + 2 * M, Css(200.f) + 2 * M);
			const TSharedRef<SWidget> Content = SNew(SBox).Padding(float(M)).HAlign(HAlign_Left).VAlign(VAlign_Top)[SNew(SPersonalUIScaler)[Box]];
			const SWidget* Face = Select.Get();
			Dump(*this, TEXT("menus"), TEXT("drop_down_open"), Scale, Content, [Face]() { return Face; }, Room);
			DumpWidget(*this, TEXT("tooltip"), TEXT("title"), Scale, SNew(SPersonalUITooltip).Title(FText::FromString(TEXT("Main Pack Window"))), Css(12.f));
		}

		// The health bars over the world: three bars at three shares.
		{
			const TSharedRef<SPersonalHealthBars> Bars = SNew(SPersonalHealthBars);
			TArray<SPersonalHealthBars::FShown> Shown;
			const float Shares[] = {1.f, 0.62f, 0.2f};
			for (int32 I = 0; I < 3; ++I)
			{
				SPersonalHealthBars::FShown B;
				B.Guid = I + 1;
				B.Share = Shares[I];
				B.Anchor = FVector2D(60.0 + 100.0 * I, 40.0);
				B.TopLeft = PersonalHealthBars::ImageTopLeftPx(B.Anchor, PersonalHealthBars::DrawStep, 12);
				Shown.Add(B);
			}
			Bars->SetBarsForTests(Shown);
			DumpWidget(*this, TEXT("combat_text"), TEXT("health_bars"), Scale, SNew(SBox).WidthOverride(PersonalUIScale::Units(320)).HeightOverride(PersonalUIScale::Units(80))[Bars], 0);
		}

		// Scrolling Combat Text: every kind of number it shows, at a moment 0.7 s into a fight. Over a creature with its health bar: hits,
		// a critical hit, an evade; over a creature without a bar: a resist and a hit; over the character: damage taken. The creatures and the
		// character stand in as plain boxes under their anchors (the top of each one's selection sphere). Drawn at the feature's own step.
		{
			using namespace PersonalCombatText;
			double Clock = 100.0;
			PersonalCreatureWatch::SetClockForTests([&Clock] { return Clock; });
			Reset();
			const double T0 = Clock;
			Add(1, TEXT("98"), EStyle::Damage);
			Clock = T0 + .2;
			Add(1, TEXT("412"), EStyle::Critical);
			Clock = T0 + .4;
			Add(1, TEXT("Evade"), EStyle::Word);
			Add(2, TEXT("Resist"), EStyle::Word);
			Clock = T0 + .5;
			Add(PlayerTarget, TEXT("36"), EStyle::Player);
			Clock = T0 + .55;
			Add(2, TEXT("56"), EStyle::Damage);
			Clock = T0 + .6;
			Add(1, TEXT("127"), EStyle::Damage);
			Clock = T0 + .65;
			Add(PlayerTarget, TEXT("112"), EStyle::Player);
			const double Now = T0 + .7;
			const int32 Draw = PersonalCombatTextView::DrawStep;
			const int32 Bracket = 12;
			const FVector2D Anchor1(110.0, 300.0), Anchor2(250.0, 300.0), AnchorMe(380.0, 320.0);
			SPersonalHealthBars::FShown Bar;
			Bar.Guid = 1;
			Bar.Share = .62f;
			Bar.Anchor = Anchor1;
			Bar.TopLeft = PersonalHealthBars::ImageTopLeftPx(Anchor1, PersonalHealthBars::DrawStep, Bracket);
			TArray<SPersonalCombatText::FShown> Items;
			auto Put = [&](int32 Target, FVector2D Anchor, bool bPlayer, TOptional<int32> BarTop)
			{
				const float Start = PersonalCombatTextView::StartBottomPx(float(Anchor.Y), bPlayer, BarTop, float(Bracket), Draw);
				for (const FPlaced& P : Layout(Target, Now, Draw))
				{
					const FEntry& E = Entries()[P.Index];
					SPersonalCombatText::FShown& Item = Items.AddDefaulted_GetRef();
					Item.Text = E.Text;
					Item.Style = E.Style;
					Item.X = float(Anchor.X);
					Item.Bottom = Start - P.OffsetPx;
					Item.Alpha = P.Alpha;
					Item.Target = Target;
				}
			};
			Put(1, Anchor1, false, TOptional<int32>(Bar.TopLeft.Y));
			Put(2, Anchor2, false, TOptional<int32>());
			Put(PlayerTarget, AnchorMe, true, TOptional<int32>());
			Reset();
			PersonalCreatureWatch::SetClockForTests(nullptr);
			const FSlateBrush* CreatureArt = ArtBrush(FColor(0x5a, 0x6a, 0x4a), TEXT("creature"));
			const FSlateBrush* CharacterArt = ArtBrush(FColor(0x4a, 0x5a, 0x7a), TEXT("character"));
			const TSharedRef<SPersonalHealthBars> NumberBars = SNew(SPersonalHealthBars);
			NumberBars->SetBarsForTests(TArray<SPersonalHealthBars::FShown>{Bar});
			const TSharedRef<SPersonalCombatText> Text = SNew(SPersonalCombatText);
			Text->SetShownForTests(Items);
			const TSharedRef<SWidget> Scene = SNew(SBox).WidthOverride(440.f).HeightOverride(430.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[
					SNew(SCanvas)
					+ SCanvas::Slot().Position(FVector2D(Anchor1.X - 25.0, Anchor1.Y)).Size(FVector2D(50.0, 100.0))[SNew(SImage).Image(CreatureArt)]
					+ SCanvas::Slot().Position(FVector2D(Anchor2.X - 25.0, Anchor2.Y)).Size(FVector2D(50.0, 100.0))[SNew(SImage).Image(CreatureArt)]
					+ SCanvas::Slot().Position(FVector2D(AnchorMe.X - 25.0, AnchorMe.Y)).Size(FVector2D(50.0, 100.0))[SNew(SImage).Image(CharacterArt)]
				]
				+ SOverlay::Slot()[NumberBars]
				+ SOverlay::Slot()[Text]
			];
			DumpWidget(*this, TEXT("combat_text"), TEXT("numbers"), Scale, Scene, 0, false);
		}
	}
	return true;
}
#endif
