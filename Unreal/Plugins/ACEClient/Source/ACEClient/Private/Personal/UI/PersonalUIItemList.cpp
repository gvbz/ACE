// New interface, automation build B: the standard item list (PersonalUIItemList.h).
#include "Personal/UI/PersonalUIItemList.h"
#include "ACEClientSubsystem.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUISpellsPage.h"
#include "ACEDatSubsystem.h"
#include "Engine/GameInstance.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIItemListData
{
	TFunction<bool(FACEWorldObject&)>& TestSelection()
	{
		static TFunction<bool(FACEWorldObject&)> S;
		return S;
	}

	TFunction<int32()>& TestSpellSelection()
	{
		static TFunction<int32()> S;
		return S;
	}

	/** The value color (the stat values' green, rgb(121, 210, 121)): the Default word. */
	FLinearColor ValueGreen()
	{
		return FLinearColor::FromSRGBColor(FColor(121, 210, 121));
	}

	/** An entry's icon as the item art draws it (null without the art). */
	const FSlateBrush* IconOf(const PersonalUIShortcuts::FListItem& I)
	{
		// Plan 51: a spell row: the spell's icon as the Spellbook draws it.
		if (I.IsSpell())
		{
			return PersonalUISpells::SpellIcon(I.Spell);
		}
		const FPersonalUIBackpackArt Art = PersonalUIBackpack::ArtNow();
		if (!Art.Item || !I.Icon)
		{
			return nullptr;
		}
		FPersonalUIBackpackItem Item;
		Item.Guid = I.Guid ? I.Guid : 1;
		Item.IconId = I.Icon;
		Item.OverlayId = I.Overlay;
		Item.UnderlayId = I.Underlay;
		Item.Effects = I.Effects;
		Item.ItemType = I.ItemType;
		return Art.Item(Item).Icon;
	}
}

namespace PersonalUIItemList
{
FListItem FromObject(const FACEWorldObject& O)
{
	FListItem I;
	I.Guid = O.Guid;
	I.ClassId = O.WeenieClassId;
	I.Name = O.Name;
	I.Icon = O.IconId;
	I.Overlay = O.IconOverlayId;
	I.Underlay = O.IconUnderlayId;
	I.Effects = O.UiEffects;
	I.ItemType = O.ItemType;
	return I;
}

int32 IndexOf(const TArray<FListItem>& List, int32 Guid)
{
	return List.IndexOfByPredicate([Guid](const FListItem& I) { return I.Guid == Guid; });
}

bool Add(TArray<FListItem>& List, const FListItem& Item)
{
	if (Item.Guid == 0 || IndexOf(List, Item.Guid) != INDEX_NONE)
	{
		return false;
	}
	List.Add(Item);
	return true;
}

bool SetDefault(TArray<FListItem>& List, int32 Index)
{
	if (Index <= 0 || Index >= List.Num())
	{
		return false;
	}
	const FListItem Item = List[Index];
	List.RemoveAt(Index);
	List.Insert(Item, 0);
	return true;
}

bool Remove(TArray<FListItem>& List, int32 Index)
{
	if (!List.IsValidIndex(Index))
	{
		return false;
	}
	List.RemoveAt(Index);
	return true;
}

int32 FirstCarried(const TArray<FListItem>& List, TFunctionRef<bool(int32 Guid)> IsCarried)
{
	for (int32 I = 0; I < List.Num(); ++I)
	{
		if (List[I].Guid && IsCarried(List[I].Guid))
		{
			return I;
		}
	}
	return INDEX_NONE;
}

bool IsCaster(const FACEWorldObject& Item)
{
	return (Item.ItemType & ACEItemType::Caster) != 0;
}

bool SelectedItem(FACEWorldObject& Out)
{
	if (PersonalUIItemListData::TestSelection())
	{
		return PersonalUIItemListData::TestSelection()(Out);
	}
	// The Backpack's selection, one item only, and a carried one (the client's own inventory).
	const PersonalUIBackpack::FSelection& S = PersonalUIBackpack::Selection();
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	if (S.Num() != 1 || !C)
	{
		return false;
	}
	FACEWorldObject Item;
	if (!C->GetWorldObject(S.Get()[0], Item) || !PersonalUIShortcutBars::IsCarried(Item.Guid))
	{
		return false;
	}
	Out = Item;
	return true;
}

void SetSelectionForTests(TFunction<bool(FACEWorldObject& Out)> Source)
{
	PersonalUIItemListData::TestSelection() = MoveTemp(Source);
}

int32 SelectedSpell()
{
	if (PersonalUIItemListData::TestSpellSelection())
	{
		return PersonalUIItemListData::TestSpellSelection()();
	}
	// The front main menu window's Spellbook selection first, then any open Spellbook's.
	const FString Front = PersonalUIMenu::FrontWindow();
	if (const int32 Spell = Front.IsEmpty() ? 0 : PersonalUISpells::SelectedSpell(Front))
	{
		return Spell;
	}
	for (const TSharedRef<SPersonalUISpellsPage>& Page : PersonalUISpells::Pages())
	{
		if (Page->GetPage() == EPersonalUISpellsPage::Spellbook && PersonalUIMenu::IsOpen(Page->GetWindowId()))
		{
			if (const int32 Spell = PersonalUISpells::SelectedSpell(Page->GetWindowId()))
			{
				return Spell;
			}
		}
	}
	return 0;
}

void SetSpellSelectionForTests(TFunction<int32()> Source)
{
	PersonalUIItemListData::TestSpellSelection() = MoveTemp(Source);
}

int32 BoxPx(int32 Step)
{
	return FMath::Max(PersonalUISizes::CssPx(BoxCss, Step), PersonalUISizes::CssPx(RowCss, Step) * RowsShown);
}

FString AddedWordOf(const FListItem& Entry)
{
	return Entry.IsSpell() ? SpellWord : PersonalUIShortcutBars::IsCarried(Entry.Guid) ? ItemWord : NotCarriedWord;
}

FListItem FromSpell(int32 Spell)
{
	FListItem I;
	I.Spell = Spell;
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	UACEDatSubsystem* D = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
	uint32 Icon = 0;
	if (!D || !D->TryGetSpellInfo(uint32(Spell), I.Name, Icon) || I.Name.IsEmpty())
	{
		I.Name = FString::Printf(TEXT("Spell %d"), Spell);
	}
	return I;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The widget

void SPersonalUIItemList::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIItemList;
	Items = InArgs._Items;
	Rule = InArgs._Rule;
	Carried = InArgs._IsCarried;
	EntryCarried = InArgs._IsEntryCarried;
	EndTextOf = InArgs._EndTextOf;
	MakeEntry = InArgs._MakeEntry;
	Matches = InArgs._Matches;
	SpellRule = InArgs._SpellRule;
	bButtonsRight = InArgs._bButtonsRight;
	bDefault = InArgs._bDefault;
	OnChanged = InArgs._OnChanged;
	WidthCss = InArgs._WidthCss;
	Step = PersonalUIScale::Step();
	auto Css = [this](float V) { return PersonalUISizes::CssPx(V, Step); };
	auto RectCss = [this](float X, float Y, float W, float H)
	{
		return FIntRect(PersonalUISizes::CssPx(X, Step), PersonalUISizes::CssPx(Y, Step), PersonalUISizes::CssPx(X + W, Step), PersonalUISizes::CssPx(Y + H, Step));
	};
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(FIntPoint(Css(float(WidthCss)), bButtonsRight ? BoxPx(Step) : Css(HeightCss)));
	const TWeakPtr<SPersonalUIItemList> Weak = SharedThis(this);
	// The list box: rows of 32 under the box's line, the standard bar while they do not fit. Automation build C: with the buttons at the
	// right, the box is narrower by them.
	const int32 BoxWidthCss = bButtonsRight ? FMath::RoundToInt(float(WidthCss) - SideButtonCss - SideGapCss) : WidthCss;
	// Auto Buff fixes: as high as its rows when they are taller than the box's css height rounds to (BoxPx); nothing under it moves.
	FIntRect BoxRect = RectCss(0.f, 0.f, float(BoxWidthCss), BoxCss);
	BoxRect.Max.Y = BoxRect.Min.Y + BoxPx(Step);
	SAssignNew(Content, SPersonalUIPxCanvas);
	Content->SetFollowWidth(true);
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(BoxWidthCss).HeightCss(FMath::RoundToInt(BoxCss)).StepCss(FMath::RoundToInt(RowCss))[Content.ToSharedRef()];
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	Canvas->Add(ScrollBox.ToSharedRef(), BoxRect);
	Placed.Add(TEXT("list box"), BoxRect);
	BuildRows();
	// Add Selected Item, Set as Default, Remove: three equal columns, 6 apart, 8 under the box; not available when they cannot act.
	// Automation build C: with the buttons at the right, Add Selected Item and Remove one under the other, 8 apart, at the box's top.
	const float ColW = (float(WidthCss) - 12.f) / 3.f;
	// Plan 51: with spells taken, the middle button is Add Selected Spell.
	const TCHAR* Labels[3] = {AddButton, SpellRule ? TEXT("Add Selected Spell") : DefaultButton, RemoveButton};
	for (int32 I = 0; I < 3; ++I)
	{
		if (!bDefault && !SpellRule && I == 1)
		{
			continue;
		}
		const int32 Row = I == 2 && !bDefault ? 1 : I;
		const FIntRect R = bButtonsRight ? RectCss(float(WidthCss) - SideButtonCss, (32.f + GapCss) * Row, SideButtonCss, 32.f)
			: RectCss((ColW + 6.f) * I, BoxCss + GapCss, ColW, 32.f);
		TSharedRef<SPersonalUIButton> B = SNew(SPersonalUIButton).Text(FText::FromString(Labels[I])).FixedWidthPx(R.Width())
			.IsEnabled_Lambda([Weak, I]
			{
				const TSharedPtr<SPersonalUIItemList> L = Weak.Pin();
				return L && (I == 0 ? L->CanAdd() : I == 1 ? (L->SpellRule ? L->CanAddSpell() : L->CanSetDefault()) : L->CanRemove());
			})
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I]
			{
				if (const TSharedPtr<SPersonalUIItemList> L = Weak.Pin())
				{
					I == 0 ? L->AddSelected() : I == 1 ? (L->SpellRule ? L->AddSelectedSpell() : L->SetDefaultSelected()) : L->RemoveSelected();
				}
			}));
		Buttons.Add(Labels[I], B);
		const FIntRect Placed1(R.Min, FIntPoint(R.Max.X, R.Min.Y + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step)));
		Canvas->Add(B, Placed1);
		Placed.Add(FString(TEXT("button ")) + Labels[I], Placed1);
	}
	// The hint under the buttons, muted, wrapped to the list's width; with none (Casting Items since automation build C) its place stays empty.
	if (!bButtonsRight && !InArgs._Hint.IsEmpty())
	{
		PersonalUIFonts::FSpec Small;
		Small.Css = 13.f;
		Small.LineCss = 21.f;
		const FIntRect R = RectCss(0.f, BoxCss + GapCss + 32.f + GapCss, float(WidthCss), HintLinesCss);
		Canvas->Add(SNew(SBox).Visibility(EVisibility::HitTestInvisible)
			[
				SNew(STextBlock).Text(FText::FromString(InArgs._Hint)).Font(PersonalUIFonts::Font(Small)).ColorAndOpacity(FSlateColor(PersonalUIText::InkMuted()))
				.AutoWrapText(true)
			], R);
		Placed.Add(TEXT("hint"), R);
	}
	ChildSlot[Canvas.ToSharedRef()];
}

void SPersonalUIItemList::BuildRows()
{
	using namespace PersonalUIItemList;
	if (!Content || !ScrollBox)
	{
		return;
	}
	Content->Clear();
	Rows.Reset();
	const TWeakPtr<SPersonalUIItemList> Weak = SharedThis(this);
	const int32 RowPx = PersonalUISizes::CssPx(RowCss, Step);
	const int32 BoxWidthCss = bButtonsRight ? FMath::RoundToInt(float(WidthCss) - SideButtonCss - SideGapCss) : WidthCss;
	const int32 ContentW = PersonalUISizes::CssPx(float(BoxWidthCss), Step) - SPersonalUIScrollbar::ThicknessPx();
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		const FListItem Item = Items[I];
		const FSlateBrush* Icon = PersonalUIItemListData::IconOf(Item);
		// The top row is the default: Default in green at its right. Automation build C: with no default, the row's word in grey (ink-muted).
		const bool bDefaultRow = bDefault && I == 0;
		TSharedRef<SPersonalUIListRow> Row = SNew(SPersonalUIListRow).Text(FText::FromString(Item.Name))
			.EndText(bDefaultRow ? FText::FromString(DefaultWord) : EndTextOf ? FText::FromString(EndTextOf(Item)) : FText::GetEmpty())
			.EndInk(bDefaultRow ? TOptional<FLinearColor>(PersonalUIItemListData::ValueGreen()) : TOptional<FLinearColor>())
			.IconCss(FMath::RoundToInt(IconCss))
			.Icon(Icon)
			.bAvailable_Lambda([Weak, Item] { const TSharedPtr<SPersonalUIItemList> L = Weak.Pin(); return !L || L->IsEntryCarried(Item); })
			.bSelected_Lambda([Weak, I] { const TSharedPtr<SPersonalUIItemList> L = Weak.Pin(); return L && L->GetSelected() == I; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I] { if (const TSharedPtr<SPersonalUIItemList> L = Weak.Pin()) L->Select(I); }));
		Rows.Add(Row);
		Content->Add(Row, FIntRect(0, RowPx * I, ContentW, RowPx * (I + 1)));
	}
	Content->SetSizePx(FIntPoint(ContentW, RowPx * Items.Num()));
}

void SPersonalUIItemList::Select(int32 Index)
{
	Selected = Items.IsValidIndex(Index) ? Index : INDEX_NONE;
}

bool SPersonalUIItemList::IsCarried(int32 Guid) const
{
	return !Carried || Carried(Guid);
}

bool SPersonalUIItemList::IsEntryCarried(const PersonalUIShortcuts::FListItem& Entry) const
{
	// Plan 51: a spell row is never "not carried".
	if (Entry.IsSpell())
	{
		return true;
	}
	return EntryCarried ? EntryCarried(Entry) : IsCarried(Entry.Guid);
}

bool SPersonalUIItemList::CanAddSpell() const
{
	const int32 Spell = PersonalUIItemList::SelectedSpell();
	return SpellRule && Spell > 0 && SpellRule(Spell) && !Items.ContainsByPredicate([Spell](const PersonalUIShortcuts::FListItem& E) { return E.IsSpell() && E.Spell == Spell; });
}

bool SPersonalUIItemList::AddSelectedSpell()
{
	if (!CanAddSpell())
	{
		return false;
	}
	const PersonalUIShortcuts::FListItem Entry = PersonalUIItemList::FromSpell(PersonalUIItemList::SelectedSpell());
	Items.Add(Entry);
	Selected = Items.Num() - 1;
	Changed(*FString::Printf(TEXT("spell '%s' %d added"), *Entry.Name, Entry.Spell));
	return true;
}

int32 SPersonalUIItemList::IndexOfItem(const FACEWorldObject& Item) const
{
	if (!Matches)
	{
		return PersonalUIItemList::IndexOf(Items, Item.Guid);
	}
	return Items.IndexOfByPredicate([this, &Item](const PersonalUIShortcuts::FListItem& E) { return Matches(E, Item); });
}

bool SPersonalUIItemList::CanAdd() const
{
	FACEWorldObject Item;
	return PersonalUIItemList::SelectedItem(Item) && (!Rule || Rule(Item)) && IndexOfItem(Item) == INDEX_NONE;
}

bool SPersonalUIItemList::AddSelected()
{
	FACEWorldObject Item;
	if (!CanAdd() || !PersonalUIItemList::SelectedItem(Item) || !PersonalUIItemList::Add(Items, MakeEntry ? MakeEntry(Item) : PersonalUIItemList::FromObject(Item)))
	{
		return false;
	}
	Selected = Items.Num() - 1;
	Changed(*FString::Printf(TEXT("'%s' 0x%08X added"), *Item.Name, uint32(Item.Guid)));
	return true;
}

bool SPersonalUIItemList::SetDefaultSelected()
{
	if (!CanSetDefault())
	{
		return false;
	}
	const FString Name = Items[Selected].Name;
	PersonalUIItemList::SetDefault(Items, Selected);
	Selected = 0;
	Changed(*FString::Printf(TEXT("'%s' set as the default"), *Name));
	return true;
}

bool SPersonalUIItemList::RemoveSelected()
{
	if (!CanRemove())
	{
		return false;
	}
	const FString Name = Items[Selected].Name;
	PersonalUIItemList::Remove(Items, Selected);
	Selected = Items.IsValidIndex(Selected) ? Selected : Items.Num() - 1;
	Changed(*FString::Printf(TEXT("'%s' removed"), *Name));
	return true;
}

void SPersonalUIItemList::Changed(const TCHAR* What)
{
	BuildRows();
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("item list: %s (%d listed)"), What, Items.Num()));
	OnChanged.ExecuteIfBound();
}

TSharedPtr<SPersonalUIButton> SPersonalUIItemList::GetButton(const FString& Label) const
{
	const TSharedPtr<SPersonalUIButton>* B = Buttons.Find(Label);
	return B ? *B : nullptr;
}
