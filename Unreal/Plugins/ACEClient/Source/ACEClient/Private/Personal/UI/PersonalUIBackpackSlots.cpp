#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackSort.h"
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISplitWindow.h"
#include "Framework/Application/SlateApplication.h"

namespace PersonalUIBackpack
{
namespace
{
	TArray<TArray<int32>>& ClickLists()
	{
		static TArray<TArray<int32>> Lists;
		return Lists;
	}
}

FScopedClickList::FScopedClickList(TArray<int32> Order)
{
	ClickLists().Add(MoveTemp(Order));
}

FScopedClickList::~FScopedClickList()
{
	ClickLists().Pop();
}

const TArray<int32>* ClickList()
{
	return ClickLists().Num() ? &ClickLists().Last() : nullptr;
}
}

namespace
{
	bool Ctrl()
	{
		return FSlateApplication::IsInitialized() && FSlateApplication::Get().GetModifierKeys().IsControlDown();
	}

	bool Shift()
	{
		return FSlateApplication::IsInitialized() && FSlateApplication::Get().GetModifierKeys().IsShiftDown();
	}
}

TSharedRef<SPersonalUIItemSlot> FPersonalUIBackpackSlotHost::MakeSlot(EPersonalUISlotKind Kind, const FPersonalUIBackpackIcons& Icons, int32 Count, int32 Guid,
	const PersonalUIBackpack::FDropTarget& Target, bool bProtectOutline, bool bEmptyClears)
{
	using namespace PersonalUIBackpack;
	const TWeakPtr<FPersonalUIBackpackSlotHost> Weak = AsShared();
	TSharedPtr<SPersonalUIItemSlot> Out;
	if (Guid == 0)
	{
		SAssignNew(Out, SPersonalUIItemSlot).Kind(Kind).Icon(Icons.Icon).IconUnder(Icons.Under).Count(Count)
			.bDropTarget_Lambda([Target] { return DragTarget() == Target; })
			.OnClicked(FSimpleDelegate::CreateLambda([bEmptyClears] { if (bEmptyClears) EmptyClicked(); }));
		return Out.ToSharedRef();
	}
	// The host's list for the Shift range (a page's open blocks, a pack window's slots): a range does not cross into another list.
	auto Order = [Weak]
	{
		const TSharedPtr<FPersonalUIBackpackSlotHost> Host = Weak.Pin();
		return Host && Host->ListOrder ? Host->ListOrder() : CurrentListOrder();
	};
	SAssignNew(Out, SPersonalUIItemSlot).Kind(Kind).Icon(Icons.Icon).IconUnder(Icons.Under).Count(Count)
		.bSelected_Lambda([Guid] { return Selection().IsSelected(Guid); })
		.bProtected_Lambda([Guid, bProtectOutline] { return bProtectOutline && IsItemShownProtected(Guid); })
		.bDropTarget_Lambda([Target] { return DragTarget() == Target; })
		// A press on an item not selected selects it at once (so a drag carries it); the release does the click's rules.
		.OnPressed(FOnPersonalUIPoint::CreateLambda([Guid, Order](FVector2D) { FScopedClickList List(Order()); ItemPressed(Guid, Ctrl(), Shift()); }))
		.OnClicked(FSimpleDelegate::CreateLambda([Guid, Order] { FScopedClickList List(Order()); ItemClicked(Guid, Ctrl(), Shift()); }))
		.OnDoubleClicked(FSimpleDelegate::CreateLambda([Guid] { ItemDoubleClicked(Guid); }))
		.OnDragBegun(FOnPersonalUIPoint::CreateLambda([Guid, Order](FVector2D At) { FScopedClickList List(Order()); BeginDrag(Guid, At); }))
		// Fix round B: while a use is pending the press stays a press (a few pixels moved still end in the click that is the target).
		.bNoDrag_Lambda([] { return IsUsePending(); })
		.OnRightClicked(FOnPersonalUIPoint::CreateLambda([Weak, Guid](FVector2D At)
		{
			if (const TSharedPtr<FPersonalUIBackpackSlotHost> Host = Weak.Pin())
			{
				Host->OpenMenuFor(Guid, At);
			}
		}));
	// Fix round B: the pending use's cursor is shown for the item of the slot the pointer is on.
	const TWeakPtr<SWidget> WeakSlot = Out;
	Out->SetOnEntered(FSimpleDelegate::CreateLambda([WeakSlot, Guid]
	{
		NoteHover([WeakSlot, Guid](int32& OutItem)
		{
			const TSharedPtr<SWidget> Slot = WeakSlot.Pin();
			OutItem = Guid;
			return Slot.IsValid() && Slot->IsHovered();
		});
	}));
	return Out.ToSharedRef();
}

FPersonalUIBackpackIcons FPersonalUIBackpackSlotHost::IconsFor(const FPersonalUIBackpackItem& Item) const
{
	return Art.Item ? Art.Item(Item) : FPersonalUIBackpackIcons();
}

TSharedRef<SPersonalUIItemSlot> FPersonalUIBackpackSlotHost::MakePackPlace(const FPersonalUIBackpackPack& Pack, int32 Index, TAttribute<bool> bMarked, FSimpleDelegate OnClicked)
{
	using namespace PersonalUIBackpack;
	FPersonalUIBackpackIcons Icons;
	if (Pack.bMain)
	{
		// 2026-11-29 (gvbz): always the closed picture; selected, the blue marker as the other packs. The open picture belongs to the
		// target window's pack picture (the main pack's pack window).
		Icons = Art.MainPack ? Art.MainPack(false) : FPersonalUIBackpackIcons();
	}
	else if (Art.Item)
	{
		Icons = Art.Item(Pack.Icon);
	}
	// Stage D3: a pack is a drop target (into it); the column never shows the orange outline. Stage D5 1b: with its place (a pack
	// dragged from the column moves there).
	FDropTarget Target;
	Target.Kind = EDropKind::Pack;
	Target.Pack = Pack.Guid;
	Target.Slot = Index;
	const int32 Guid = Pack.Guid;
	const TWeakPtr<FPersonalUIBackpackSlotHost> Weak = AsShared();
	TSharedPtr<SPersonalUIItemSlot> Out;
	SAssignNew(Out, SPersonalUIItemSlot)
		.Kind(EPersonalUISlotKind::Filled)
		.Icon(Icons.Icon)
		.IconUnder(Icons.Under)
		.bSelected(bMarked)
		// After-merge build 1: a protected pack shows the protection mark on its icon (the blue square stays free).
		.bProtected_Lambda([Guid] { return IsPackShownProtected(Guid); })
		// After-merge build 1 (gvbz, 2026-12-01): a right click shows Protect Pack or Unprotect Pack (not for a focus, not while a series runs).
		.OnRightClicked(FOnPersonalUIPoint::CreateLambda([Weak, Guid](FVector2D At)
		{
			if (const TSharedPtr<FPersonalUIBackpackSlotHost> Host = Weak.Pin())
			{
				Host->OpenPackProtectMenu(Guid, At);
			}
		}))
		// The drop outline: on its place (a pack dragged from the column), or for its pack anywhere (a block's ground).
		.bDropTarget_Lambda([Target]
		{
			const FDropTarget Now = DragTarget();
			return Now.Kind == Target.Kind && Now.Pack == Target.Pack && (Now.Slot == Target.Slot || Now.Slot == INDEX_NONE);
		})
		.OnClicked(OnClicked)
		// Stage D4: a side pack dragged (a few pixels after the press) moves its contents. Stage D5 1b: or moves it in the column; a
		// focus moves only in the column.
		.OnDragBegun(FOnPersonalUIPoint::CreateLambda([Guid, bMain = Pack.bMain](FVector2D At)
		{
			if (!bMain)
			{
				BeginPackDrag(Guid, At);
			}
		}));
	// Retail's tooltip: Main Pack, or the pack's name with its items and slots.
	AddTip(Out, PackTip(Pack));
	return Out.ToSharedRef();
}

TSharedRef<SPersonalUIItemSlot> FPersonalUIBackpackSlotHost::MakeEmptyPackPlace(int32 Index, const FSlateBrush* Icon)
{
	using namespace PersonalUIBackpack;
	// No tooltip, nothing on a press. Stage D5 1b: a pack dragged from the column onto it goes last (the drop outline).
	FDropTarget Target;
	Target.Kind = EDropKind::Pack;
	Target.Slot = Index;
	return SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Empty).Icon(Icon)
		.bDropTarget_Lambda([Target] { return DragTarget() == Target; });
}

bool FPersonalUIBackpackSlotHost::OpenMenuFor(int32 Guid, FVector2D Absolute)
{
	using namespace PersonalUIBackpack;
	TArray<FMenuRowSpec> Rows;
	{
		const FScopedClickList List(ListOrder ? ListOrder() : CurrentListOrder());
		Rows = RightClicked(Guid);
	}
	if (Rows.Num() == 0 || !TipAnchor)
	{
		return false;
	}
	// Stage D5 1b: Split Stack opens the split window under the item's slot in this host.
	PersonalUISplitWindow::NoteMenuHost(this);
	TArray<FPersonalUIMenuItem> Items;
	for (const FMenuRowSpec& Row : Rows)
	{
		FPersonalUIMenuItem& Item = Items.AddDefaulted_GetRef();
		Item.Text = Row.Text;
		Item.bEnabled = Row.bEnabled;
		const EMenuRow Kind = Row.Row;
		if (Kind == EMenuRow::MoveToPack)
		{
			// The main backpack first, then every side pack by name.
			for (const TPair<int32, FString>& Pack : Row.Packs)
			{
				FPersonalUIMenuItem& Sub = Item.Sub.AddDefaulted_GetRef();
				Sub.Text = Pack.Value;
				const int32 PackGuid = Pack.Key;
				Sub.OnPicked = FSimpleDelegate::CreateLambda([PackGuid] { PickRow(EMenuRow::MoveToPack, PackGuid); });
			}
		}
		else if (Kind == EMenuRow::SortPack)
		{
			// Sort Pack (gvbz, 2026-12-17): a list built as Move to Pack's, Item Type, Weight, Value, no marks (nothing is remembered); a row
			// sorts the right-clicked item's pack at once. Not available: no list, a click does nothing.
			if (Row.bEnabled)
			{
				const int32 PackGuid = Row.SortPack;
				for (int32 T = 0; T < PersonalUISort::NumTypes; ++T)
				{
					const PersonalUISort::EType Type = PersonalUISort::EType(T);
					FPersonalUIMenuItem& Sub = Item.Sub.AddDefaulted_GetRef();
					Sub.Text = PersonalUISort::TypeName(Type);
					Sub.OnPicked = FSimpleDelegate::CreateLambda([PackGuid, Type] { SortPack(PackGuid, Type); });
				}
			}
		}
		else if (Row.bEnabled)
		{
			Item.OnPicked = FSimpleDelegate::CreateLambda([Kind] { PickRow(Kind); });
		}
	}
	TArray<FString> Texts;
	for (const FMenuRowSpec& Row : Rows)
	{
		Texts.Add(Row.bEnabled ? Row.Text : Row.Text + TEXT(" (not available)"));
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack menu: %s"), *FString::Join(Texts, TEXT(", ")));
	return OpenMenu(MoveTemp(Items), Absolute);
}

bool FPersonalUIBackpackSlotHost::OpenPackProtectMenu(int32 Pack, FVector2D Absolute)
{
	using namespace PersonalUIBackpack;
	// Protect Pack or Unprotect Pack (the pack heading had a gem for it until automation build 1). Automation build 3 second changes:
	// Examine before it; a focus has Examine alone; the main pack's own icon has no Examine (PackMenuRows).
	const TArray<FString> Rows = PackMenuRows(Pack);
	if (Rows.IsEmpty())
	{
		return false;
	}
	TArray<FPersonalUIMenuItem> Items;
	for (const FString& Row : Rows)
	{
		FPersonalUIMenuItem& Item = Items.AddDefaulted_GetRef();
		Item.Text = Row;
		Item.OnPicked = FSimpleDelegate::CreateLambda([Pack, Row] { PickPackMenuRow(Pack, Row); });
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack menu: %s"), *FString::Join(Rows, TEXT(", ")));
	return OpenMenu(MoveTemp(Items), Absolute);
}

bool FPersonalUIBackpackSlotHost::OpenMenu(TArray<FPersonalUIMenuItem> Items, FVector2D Absolute, int32 MinWidthCss)
{
	if (Items.Num() == 0 || !TipAnchor)
	{
		return false;
	}
	CloseTip();
	const TWeakPtr<SPersonalUIPopupAnchor> Anchor = TipAnchor;
	TSharedPtr<SPersonalUIMenu> NewMenu;
	SAssignNew(NewMenu, SPersonalUIMenu)
		.Items(Items)
		.MinWidthCss(MinWidthCss)
		.OnClose(FSimpleDelegate::CreateLambda([Anchor] { if (const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor.Pin()) A->Close(); }));
	TipAnchor->Open(NewMenu.ToSharedRef(), Absolute, true);
	Menu = NewMenu;
	return true;
}

TSharedPtr<SPersonalUIMenu> FPersonalUIBackpackSlotHost::GetMenu() const
{
	const TSharedPtr<SPersonalUIMenu> MenuNow = Menu.Pin();
	return MenuNow && TipAnchor && TipAnchor->IsMenuOpen() && TipAnchor->GetPopup() == MenuNow ? MenuNow : nullptr;
}

void FPersonalUIBackpackSlotHost::AddTip(const TSharedPtr<SWidget>& Widget, const FString& Text)
{
	if (!Widget || Text.IsEmpty())
	{
		return;
	}
	if (Tips.Num() >= 256 && (Tips.Num() % 64) == 0)
	{
		Tips.RemoveAll([](const TPair<TWeakPtr<SWidget>, FString>& Each) { return !Each.Key.IsValid(); });
	}
	Tips.Add(TPair<TWeakPtr<SWidget>, FString>(Widget, Text));
}

void FPersonalUIBackpackSlotHost::AddTipSource(const TSharedPtr<SWidget>& Widget, TFunction<FString()> Text)
{
	if (Widget && Text)
	{
		TipSources.Add(TPair<TWeakPtr<SWidget>, TFunction<FString()>>(Widget, MoveTemp(Text)));
	}
}

FString FPersonalUIBackpackSlotHost::TipFor(const TSharedPtr<SWidget>& Widget) const
{
	// The last one added for a widget (a piece built again keeps its newest text).
	for (int32 I = Tips.Num() - 1; I >= 0; --I)
	{
		if (Widget && Tips[I].Key.Pin() == Widget)
		{
			return Tips[I].Value;
		}
	}
	return FString();
}

void FPersonalUIBackpackSlotHost::AddTipItem(const TSharedPtr<SWidget>& Widget, int32 Guid)
{
	if (!Widget || Guid == 0)
	{
		return;
	}
	if (TipItems.Num() >= 256 && (TipItems.Num() % 64) == 0)
	{
		TipItems.RemoveAll([](const TPair<TWeakPtr<SWidget>, int32>& Each) { return !Each.Key.IsValid(); });
	}
	TipItems.Add(TPair<TWeakPtr<SWidget>, int32>(Widget, Guid));
}

void FPersonalUIBackpackSlotHost::AddTipItemSource(const TSharedPtr<SWidget>& Widget, TFunction<int32()> Guid)
{
	if (Widget && Guid)
	{
		TipItemSources.Add(TPair<TWeakPtr<SWidget>, TFunction<int32()>>(Widget, MoveTemp(Guid)));
	}
}

int32 FPersonalUIBackpackSlotHost::TipItemFor(const TSharedPtr<SWidget>& Widget) const
{
	for (const TPair<TWeakPtr<SWidget>, TFunction<int32()>>& Source : TipItemSources)
	{
		if (Widget && Source.Key.Pin() == Widget)
		{
			return Source.Value();
		}
	}
	// The last one added for a widget, as its text.
	for (int32 I = TipItems.Num() - 1; I >= 0; --I)
	{
		if (Widget && TipItems[I].Key.Pin() == Widget)
		{
			return TipItems[I].Value;
		}
	}
	return 0;
}

void FPersonalUIBackpackSlotHost::OpenTipOrCard(const FString& Text, int32 Guid, FVector2D Pointer)
{
	if (TipAnchor && !Text.IsEmpty() && Guid != 0 && PersonalUIHoverCard::OpenItem(TipAnchor, Guid, Pointer, TipWidget.Pin()))
	{
		// The card is the piece's tooltip now: it closes as one.
		OpenTipText = Text;
		return;
	}
	OpenTip(Text, Pointer + PersonalUITipPlace::OffsetPx(Step));
}

void FPersonalUIBackpackSlotHost::OpenTip(const FString& Text, FVector2D AbsoluteAt)
{
	if (TipAnchor && !Text.IsEmpty())
	{
		TipAnchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Text)), AbsoluteAt, false);
		OpenTipText = Text;
	}
}

bool FPersonalUIBackpackSlotHost::ShowTipFor(const TSharedPtr<SWidget>& Widget)
{
	const FString Text = TipFor(Widget);
	if (Text.IsEmpty())
	{
		return false;
	}
	const FGeometry& G = Widget->GetTickSpaceGeometry();
	OpenTip(Text, FVector2D(G.GetAbsolutePosition()) + FVector2D(0.0, G.GetAbsoluteSize().Y + PersonalUISizes::CssPx(4.f, Step)));
	return true;
}

void FPersonalUIBackpackSlotHost::CloseTip()
{
	if (TipAnchor && TipAnchor->IsOpen())
	{
		TipAnchor->Close();
	}
	OpenTipText.Reset();
}

void FPersonalUIBackpackSlotHost::TickTips(double Now)
{
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	// No tooltip while an item is dragged or the menu is open.
	if (PersonalUIBackpack::IsDragging() || GetMenu())
	{
		if (!OpenTipText.IsEmpty())
		{
			CloseTip();
		}
		TipWidget.Reset();
		bTipDone = true;
		return;
	}
	// The piece with a tooltip the pointer rests on: its one-line tooltip shows after half a second, beside the pointer, and
	// goes when the pointer leaves the piece or a button is pressed.
	TSharedPtr<SWidget> Hovered;
	FString Text;
	// Dragging on the model (2026-12-03): a tip source's text where the pointer is on it (the worn item under it on the model).
	bool bSource = false;
	for (const TPair<TWeakPtr<SWidget>, TFunction<FString()>>& Source : TipSources)
	{
		const TSharedPtr<SWidget> Widget = Source.Key.Pin();
		if (Widget && Widget->IsHovered())
		{
			Text = Source.Value();
			if (!Text.IsEmpty())
			{
				Hovered = Widget;
				bSource = true;
			}
			break;
		}
	}
	for (int32 I = Tips.Num() - 1; !Hovered && I >= 0; --I)
	{
		const TSharedPtr<SWidget> Widget = Tips[I].Key.Pin();
		if (Widget && Widget->IsHovered())
		{
			Hovered = Widget;
			Text = Tips[I].Value;
			break;
		}
	}
	const bool bPressed = FSlateApplication::Get().GetPressedMouseButtons().Num() > 0;
	// A card held with Shift stays when the pointer leaves its piece (a press closes it as before); nothing else opens meanwhile.
	if (!bPressed && !OpenTipText.IsEmpty() && Hovered != TipWidget.Pin() && PersonalUIHoverCard::KeepOnLeave(TipAnchor, TipWidget.Pin()))
	{
		return;
	}
	if (Hovered != TipWidget.Pin() || bPressed || (bSource && Text != TipText))
	{
		if (!OpenTipText.IsEmpty() && TipWidget.IsValid())
		{
			CloseTip();
		}
		TipWidget = Hovered;
		TipText = Text;
		TipSince = Now;
		bTipDone = bPressed;
	}
	else if (Hovered && !bTipDone && Now - TipSince > 0.5)
	{
		// An item's card in place of its tooltip while Hover Descriptions is on.
		OpenTipOrCard(Text, TipItemFor(Hovered), FVector2D(FSlateApplication::Get().GetCursorPos()));
		bTipDone = true;
	}
}
