#include "Personal/UI/PersonalUIWindowTest.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SPanel.h"

namespace PersonalUIWindowBoard
{
namespace
{
	/** Children at their top left in physical pixels, each at its desired size or a given one. */
	class SPlaceCanvas : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(SPlaceCanvas)
			{
				_Visibility = EVisibility::SelfHitTestInvisible;
			}
		SLATE_END_ARGS()

		SPlaceCanvas() : Children(this) {}
		void Construct(const FArguments& InArgs, FIntPoint InSizePx)
		{
			SizePx = InSizePx;
			SetVisibility(InArgs._Visibility);
		}
		void Add(const TSharedRef<SWidget>& Widget, FIntPoint At, FIntPoint Size = FIntPoint::ZeroValue)
		{
			Children.Add(Widget);
			Places.Add(At);
			Sizes.Add(Size);
		}
		virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override
		{
			const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
			for (int32 I = 0; I < Children.Num(); ++I)
			{
				const TSharedRef<SWidget>& Child = Children[I];
				if (!ArrangedChildren.Accepts(Child->GetVisibility()))
				{
					continue;
				}
				const FVector2D Size = Sizes[I].X > 0 ? FVector2D(Sizes[I]) / Scale : Child->GetDesiredSize();
				ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Child, FVector2D(Places[I]) / Scale, Size));
			}
		}
		virtual FVector2D ComputeDesiredSize(float) const override
		{
			return FVector2D(PersonalUIScale::Units(SizePx.X), PersonalUIScale::Units(SizePx.Y));
		}
		virtual FChildren* GetChildren() override { return &Children; }

	private:
		TSlotlessChildren<SWidget> Children;
		TArray<FIntPoint> Places;
		TArray<FIntPoint> Sizes;
		FIntPoint SizePx = FIntPoint::ZeroValue;
	};

	const TCHAR* const PieceNames[] = {
		TEXT("input"), TEXT("input_low"), TEXT("textarea"), TEXT("drop_open"), TEXT("drop_green_open"), TEXT("sections"), TEXT("tabs"),
		TEXT("scrollbox"), TEXT("scroll_chain"), TEXT("hscroll"), TEXT("hscroll_chain"), TEXT("slider"),
		TEXT("slot_empty"), TEXT("slot_filled"), TEXT("slot_equip"), TEXT("slot_selected"), TEXT("slot_protected"), TEXT("slot_drop"), TEXT("slot_stack"),
		TEXT("menu"), TEXT("menu_green"), TEXT("tooltip"), TEXT("heading"), TEXT("rule"), TEXT("rule_gem"), TEXT("hairline"), TEXT("heading_gems"),
	};

	// The palette's board at 100% (css px): 786 x 880 with 48 around the pieces.
	constexpr float BoardW = 786.f;
	constexpr float BoardH = 880.f;
	constexpr float BoardMargin = 48.f;

	void Log(const FString& What)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: test window 'Window': %s"), *What);
	}

	TArray<FPersonalUIMenuItem> MenuItems(const FString& Where)
	{
		auto Item = [Where](const FString& Text)
		{
			FPersonalUIMenuItem I;
			I.Text = Text;
			I.OnPicked = FSimpleDelegate::CreateLambda([Where, Text] { Log(FString::Printf(TEXT("%s menu: %s"), *Where, *Text)); });
			return I;
		};
		FPersonalUIMenuItem Move;
		Move.Text = TEXT("Move to Pack");
		Move.Sub = {Item(TEXT("Main Pack")), Item(TEXT("Pack 2")), Item(TEXT("Pack 3"))};
		return {Item(TEXT("Examine")), Move, Item(TEXT("Protect Items"))};
	}
}

TConstArrayView<const TCHAR*> Names()
{
	return MakeArrayView(PieceNames);
}

FIntPoint SizePx(float MarginCss)
{
	const int32 Step = PersonalUIScale::Step();
	return FIntPoint(PersonalUISizes::CssPx(BoardW - 2.f * BoardMargin + 2.f * MarginCss, Step), PersonalUISizes::CssPx(BoardH - 2.f * BoardMargin + 2.f * MarginCss, Step));
}

TSharedRef<SWidget> Make(float MarginCss, bool bForce, TArray<PersonalUIControlBoard::FPiece>* OutPieces)
{
	const int32 Step = PersonalUIScale::Step();
	const TOptional<EPersonalUIPressLook> Look = bForce ? TOptional<EPersonalUIPressLook>(EPersonalUIPressLook::Ready) : TOptional<EPersonalUIPressLook>();
	const TSharedRef<SPlaceCanvas> Canvas = SNew(SPlaceCanvas, SizePx(MarginCss));
	// A place on the palette's board (css px with its 48 margin) in pixels on this board.
	auto Px = [Step, MarginCss](float Css) { return PersonalUISizes::CssPx(Css - BoardMargin + MarginCss, Step); };
	auto Size = [Step](float W, float H) { return FIntPoint(PersonalUISizes::CssPx(W, Step), PersonalUISizes::CssPx(H, Step)); };
	auto Add = [&](const FString& Name, const TSharedRef<SWidget>& Widget, float X, float Y, FIntPoint WH = FIntPoint::ZeroValue)
	{
		Canvas->Add(Widget, FIntPoint(Px(X), Px(Y)), WH);
		if (OutPieces)
		{
			OutPieces->Add({Name, Widget});
		}
	};

	// Text inputs.
	Add(TEXT("input"), SNew(SPersonalUITextInput).Kind(EPersonalUIInputKind::Single).WidthCss(220).Text(FText::FromString(TEXT("Caustic Boon"))), 48, 48);
	Add(TEXT("input_low"), SNew(SPersonalUITextInput).Kind(EPersonalUIInputKind::Low).WidthCss(160).Text(FText::FromString(TEXT("Pack 2"))), 48, 90);
	Add(TEXT("textarea"), SNew(SPersonalUITextInput).Kind(EPersonalUIInputKind::Area).WidthCss(300).HeightCss(64).Text(FText::FromString(TEXT("Notes on the page."))), 48, 124);

	// Dropdowns, open on the board.
	const TSharedRef<SPersonalUISelect> Stone = SNew(SPersonalUISelect).WidthCss(150).ForceLook(Look)
		.Options({TEXT("Sort by Type"), TEXT("Sort by Name"), TEXT("Sort by Burden")})
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([](int32 I) { Log(FString::Printf(TEXT("dropdown picked row %d"), I)); }));
	const TSharedRef<SPersonalUISelect> Green = SNew(SPersonalUISelect).bGreen(true).WidthCss(150).ForceLook(Look)
		.Options({TEXT("Weenies"), TEXT("Landblocks"), TEXT("Quests")})
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([](int32 I) { Log(FString::Printf(TEXT("green dropdown picked row %d"), I)); }));
	Add(TEXT("drop_open"), Stone, 408, 48);
	Add(TEXT("drop_green_open"), Green, 572, 48);
	if (bForce)
	{
		Stone->Open();
		Green->Open();
	}

	// A section row over a page tab row.
	Add(TEXT("sections"), SNew(SPersonalUITabs).bSection(true).WidthCss(640).Selected(1).ForceLook(Look)
		.Tabs({TEXT("Backpack"), TEXT("Community"), TEXT("Spells"), TEXT("Character")})
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([](int32 I) { Log(FString::Printf(TEXT("section tab %d"), I)); })), 48, 220);
	Add(TEXT("tabs"), SNew(SPersonalUITabs).WidthCss(640).Selected(0).ForceLook(Look)
		.Tabs({TEXT("Allegiance"), TEXT("Fellowship"), TEXT("Friends")})
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([](int32 I) { Log(FString::Printf(TEXT("page tab %d"), I)); })), 48, 262);

	// A list in a scroll box: ten rows, five in view.
	const TArray<FPersonalUIListItem> Items = {{TEXT("Caustic Boon")}, {TEXT("Caustic Blessing")}, {TEXT("Olthoi's Gift")}, {TEXT("Executor's Boon")},
		{TEXT("Icy Boon")}, {TEXT("Fiery Boon")}, {TEXT("Acid Boon")}, {TEXT("Lightning Boon")}, {TEXT("Blade Boon")}, {TEXT("Bludgeon Boon")}};
	Add(TEXT("scrollbox"), SNew(SPersonalUIScrollBox).WidthCss(300).HeightCss(150).ForceLook(Look)
		.ForceThumbCss(bForce ? TOptional<FVector2D>(FVector2D(8.0, 56.0)) : TOptional<FVector2D>())
		[
			SNew(SPersonalUIList).Items(Items).Selected(1).ForceLook(Look)
			.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([Items](int32 I) { Log(FString::Printf(TEXT("list row %s"), *Items[I].Text)); }))
		], 48, 320);

	// The chain scrollbar standing, both scrollbars lying down: each with its own content, the handle where the palette has it.
	auto Bar = [&](bool bChain, bool bHorizontal, float View, float Offset, const TCHAR* Name)
	{
		return SNew(SPersonalUIScrollbar).bChain(bChain).bHorizontal(bHorizontal).ContentSize(bHorizontal ? 272.f : 122.f).ViewSize(View).Offset(Offset)
			.StepSize(8.f).ForceLook(Look)
			.OnScrolled(FOnPersonalUIValue::CreateLambda([Name](float Value) { Log(FString::Printf(TEXT("%s at %.0f"), Name, Value)); }));
	};
	Add(TEXT("scroll_chain"), Bar(true, false, 40.f, 46.f, TEXT("chain scrollbar")), 408, 320, Size(14, 150));
	Add(TEXT("hscroll"), Bar(false, true, 142.f, 4.f, TEXT("scrollbar lying down")), 48, 492, Size(300, 14));
	Add(TEXT("hscroll_chain"), Bar(true, true, 120.f, 106.f, TEXT("chain scrollbar lying down")), 48, 518, Size(300, 14));
	Add(TEXT("slider"), SNew(SPersonalUISlider).WidthCss(300).MinValue(0.f).MaxValue(100.f).Value(40.f).ForceLook(Look), 48, 544);

	// Item slots: empty, filled, equipment, selected, protected, drop target, a stack of 100. Live, the filled ones hold a
	// stand-in icon (a gem symbol), a right click opens the menu and hovering shows the tooltip.
	struct FSlotSpec { const TCHAR* Name; EPersonalUISlotKind Kind; bool bSelected; bool bProtected; bool bDrop; int32 Count; };
	const FSlotSpec Slots[] = {
		{TEXT("slot_empty"), EPersonalUISlotKind::Empty, false, false, false, 0},
		{TEXT("slot_filled"), EPersonalUISlotKind::Filled, false, false, false, 0},
		{TEXT("slot_equip"), EPersonalUISlotKind::Equip, false, false, false, 0},
		{TEXT("slot_selected"), EPersonalUISlotKind::Filled, true, false, false, 0},
		{TEXT("slot_protected"), EPersonalUISlotKind::Filled, false, true, false, 0},
		{TEXT("slot_drop"), EPersonalUISlotKind::Empty, false, false, true, 0},
		{TEXT("slot_stack"), EPersonalUISlotKind::Filled, false, false, false, 100},
	};
	const FSlateBrush* Icon = bForce ? nullptr : FPersonalUIStyle::Get().GetBrush(TEXT("sym_sort_by_item_type_on"));
	for (int32 I = 0; I < UE_ARRAY_COUNT(Slots); ++I)
	{
		const FSlotSpec& S = Slots[I];
		const FString Name = S.Name;
		TSharedPtr<SPersonalUIItemSlot> ItemSlot;
		SAssignNew(ItemSlot, SPersonalUIItemSlot)
			.Kind(S.Kind)
			.Icon(S.Kind == EPersonalUISlotKind::Filled ? Icon : nullptr)
			.Count(S.Count)
			.bSelected(S.bSelected)
			.bProtected(S.bProtected)
			.bDropTarget(S.bDrop)
			.ForceLook(Look)
			.TooltipTitle(FText::FromString(Name.RightChop(5).Replace(TEXT("_"), TEXT(" "))))
			.TooltipLines({{TEXT("Value"), TEXT("1,000")}, FPersonalUITipLine::Hairline(), {TEXT("Burden"), TEXT("50")}})
			.OnClicked(FSimpleDelegate::CreateLambda([Name] { Log(FString::Printf(TEXT("%s clicked"), *Name)); }))
			.OnDragStarted(FSimpleDelegate::CreateLambda([Name] { Log(FString::Printf(TEXT("drag started from %s"), *Name)); }));
		const TWeakPtr<SPersonalUIItemSlot> Weak = ItemSlot;
		ItemSlot->SetOnRightClicked(FOnPersonalUIPoint::CreateLambda([Weak, Name](FVector2D At)
		{
			const TSharedPtr<SPersonalUIItemSlot> Self = Weak.Pin();
			if (!Self)
			{
				return;
			}
			const TWeakPtr<SPersonalUIPopupAnchor> Anchor = Self->GetAnchor();
			Self->GetAnchor()->Open(SNew(SPersonalUIMenu).Items(MenuItems(Name))
				.OnClose(FSimpleDelegate::CreateLambda([Anchor] { if (const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor.Pin()) A->Close(); })), At, true);
			Log(FString::Printf(TEXT("menu open on %s"), *Name));
		}));
		Add(Name, ItemSlot.ToSharedRef(), 408.f + 44.f * I, 492);
	}

	// Both right-click menus, open on the board; the tooltip.
	Add(TEXT("menu"), SNew(SPersonalUIMenu).Items(MenuItems(TEXT("stone"))).ForceLook(Look), 48, 588);
	Add(TEXT("menu_green"), SNew(SPersonalUIMenu).bGreen(true).Items(MenuItems(TEXT("green"))).ForceLook(Look), 218, 588);
	Add(TEXT("tooltip"), SNew(SPersonalUITooltip).Title(FText::FromString(TEXT("Strength")))
		.Lines({{TEXT("Base"), TEXT("100")}, FPersonalUITipLine::Hairline(), {TEXT("Buffed"), TEXT("170")}}), 408, 588);

	// A heading, the rules, a heading with gems.
	Add(TEXT("heading"), SNew(SPersonalUIHeading).Text(FText::FromString(TEXT("Ratings"))).WidthCss(300), 48, 706);
	Add(TEXT("rule"), SNew(SPersonalUIRule).WidthCss(300), 48, 744);
	Add(TEXT("rule_gem"), SNew(SPersonalUIRule).bGem(true).WidthCss(300), 48, 768);
	Add(TEXT("hairline"), SNew(SPersonalUIHairline).WidthCss(300), 48, 792);
	Add(TEXT("heading_gems"), SNew(SPersonalUIHeading).Text(FText::FromString(TEXT("Pack"))).WidthCss(300).ForceLook(Look)
		.Gems({{TEXT("zoom_in"), false}, {TEXT("zoom_in"), true}}), 48, 812);
	return Canvas;
}
}

namespace PersonalUIWindowTest
{
TSharedRef<SWidget> MakeWindow(FSimpleDelegate OnClose)
{
	// The board with space-6 around it instead of the palette's 48 css px, so it fits the screen.
	constexpr float Margin = 24.f;
	return SNew(SPersonalUIWindow)
		.Title(FText::FromString(TEXT("Window")))
		.bClose(true)
		.InsideWidthPx(PersonalUIWindowBoard::SizePx(Margin).X)
		.OnClose(OnClose)
		[
			PersonalUIWindowBoard::Make(Margin, false)
		];
}
}
