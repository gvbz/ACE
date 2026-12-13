// New interface, the Shortcut Bars' macro window (PersonalUIShortcutMacro.h), and its place on the desk (PersonalUIShortcutBars.h).
#include "Personal/UI/PersonalUIShortcutMacro.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "Dat/ACEDatCursor.h"
#include "Dat/ACEDatDatabase.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "Mods/ACEActionDeckSubsystem.h"
#include "ACESession.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIItemList.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIRecoveryWidgets.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISummon.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIShortcutMacroData
{
	struct FMacroState
	{
		TSharedPtr<SPersonalUIShortcutMacroWindow> Window;
		/** Automation build B tabs: it is on the desk (an own window), and the desk is being asked to close it by the window itself. */
		bool bOnDesk = false;
		bool bClosingOwn = false;
		TFunction<TArray<PersonalUIShortcutMacro::FIcon>(bool)> TestIcons;
		TFunction<TSharedPtr<SWidget>()> TestFocus;
	};

	FMacroState& MacroState()
	{
		static FMacroState S;
		return S;
	}

	/** The value color (the stat values' green, rgb(121, 210, 121)). */
	FLinearColor ValueGreen()
	{
		return FLinearColor::FromSRGBColor(FColor(121, 210, 121));
	}

	FLinearColor ErrorRed()
	{
		return FLinearColor::FromSRGBColor(FColor(230, 120, 100));
	}

	TSharedRef<SWidget> TextAt(const FString& Text, const PersonalUIFonts::FSpec& Spec, const FLinearColor& Color, int32 BoxH, int32 Step, EHorizontalAlignment Align = HAlign_Left)
	{
		const FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(Text)).Font(Font).ColorAndOpacity(FSlateColor(Color))
			];
	}

	PersonalUIFonts::FSpec Small()
	{
		PersonalUIFonts::FSpec S;
		S.Css = 13.f;
		S.LineCss = 21.f;
		return S;
	}

	const FSlateBrush* IconBrush(uint32 Id, int32 ItemType, bool bUnder)
	{
		const FPersonalUIBackpackArt Art = PersonalUIBackpack::ArtNow();
		if (!Art.Item || !Id)
		{
			return nullptr;
		}
		FPersonalUIBackpackItem Item;
		Item.Guid = 1;
		Item.IconId = int32(Id);
		Item.ItemType = ItemType;
		const FPersonalUIBackpackIcons I = Art.Item(Item);
		return bUnder ? I.Under : I.Icon;
	}
}

namespace PersonalUIShortcutMacroLayout
{
	/**
	 * Automation build B tabs: the macro part sits under the tab row, its pieces where they were under the old title bar (css px); no
	 * heading over it.
	 */
	inline constexpr float MacroTop = PersonalUIShortcutMacro::TabRowCss;
	/**
	 * The Function tab: the heading Function Type 14 under the tab row (where Macro Name is on the other tab), the selector's cells (the
	 * icon list's: 40, the grid's pitch) 30 under it, the chosen function's name.
	 */
	inline constexpr float FunctionHeadingY = PersonalUIShortcutMacro::TabRowCss + 14.f;
	inline constexpr float CellsY = FunctionHeadingY + 30.f;
	inline constexpr float NameY = CellsY + 44.f;
	inline constexpr float NameH = 21.f;
	/** Function Options (its heading) 10 under the name. */
	inline constexpr float OptionsY = NameY + NameH + 10.f;
	/** Save and Cancel, 32 high, 16 above the inside's end, on both tabs. */
	inline constexpr float ButtonsGap = 16.f;
	inline constexpr float ButtonsY = PersonalUIShortcutMacro::BodyHeightCss - ButtonsGap - 32.f;
	/** Save and Cancel each the buttons' least width (both labels are narrower). */
	inline constexpr float ButtonW = 96.f;
	/** The window's Close in the tab row: as the vendor window's, 26 css px from the inside's right edge and 5 from its top. */
	/** Function Options: the heading, Casting Items 8 under it, the item list 4 under that. */
	inline constexpr float OptionsLabelY = OptionsY + 20.f + 8.f;
	inline constexpr float OptionsListY = OptionsLabelY + 21.f + 4.f;
	/**
	 * Plan 51 (mock-up AutoBuff_Summon_Function_Tab_Sheet): Additional Spells and Items 16 under Casting Items' buttons, its list 4 under
	 * its label; Summon's Autofill Spirit 20 under the Essences' buttons, Autofill Spirit Below 40 under it, its track 23 under the label.
	 */
	inline constexpr float ListButtonsEndY = OptionsListY + PersonalUIItemList::BoxCss + PersonalUIItemList::GapCss + 32.f;
	inline constexpr float AddedLabelY = ListButtonsEndY + 16.f;
	inline constexpr float AddedListY = AddedLabelY + 21.f + 4.f;
	inline constexpr float AutofillY = ListButtonsEndY + 20.f;
	inline constexpr float FillLabelY = AutofillY + 40.f;
	inline constexpr float FillTrackY = FillLabelY + 23.f;
	inline constexpr float FillTrackW = 140.f;
	/** The selector's pitch: 40 wide cells, 14 across in 572 (the grid's). */
	inline constexpr float CellPitch = (572.f - 40.f) / float(PersonalUIShortcutMacro::GridColumns - 1);
}

namespace PersonalUIShortcutMacro
{
const TCHAR* FunctionName(EFunction F)
{
	switch (F)
	{
	case EFunction::MeleeHigh: return TEXT("Melee High");
	case EFunction::MeleeMedium: return TEXT("Melee Medium");
	case EFunction::MeleeLow: return TEXT("Melee Low");
	case EFunction::MissileHigh: return TEXT("Missile High");
	case EFunction::MissileMedium: return TEXT("Missile Medium");
	case EFunction::MissileLow: return TEXT("Missile Low");
	case EFunction::TargetSelf: return TEXT("Target Self");
	case EFunction::WandSpell: return TEXT("Wand Spell");
	case EFunction::ElementChanger: return TEXT("Element Changer");
	case EFunction::BuffSequence: return PersonalUIBuffSequence::Name;
	case EFunction::HealthRecovery:
	case EFunction::StaminaRecovery:
	case EFunction::ManaRecovery: return PersonalUIRecovery::FunctionName(RecoveryVital(F).GetValue());
	case EFunction::Summon: return PersonalUISummon::Name;
	default: return TEXT("");
	}
}

TOptional<EFunction> FunctionOf(const PersonalUIShortcuts::FSlot& S)
{
	using PersonalUIShortcuts::EKind;
	const int32 H = S.Height;
	switch (S.Kind)
	{
	case EKind::Melee:
		return H == PersonalUIShortcuts::HeightHigh ? EFunction::MeleeHigh : H == PersonalUIShortcuts::HeightLow ? EFunction::MeleeLow : EFunction::MeleeMedium;
	case EKind::Missile:
		return H == PersonalUIShortcuts::HeightHigh ? EFunction::MissileHigh : H == PersonalUIShortcuts::HeightLow ? EFunction::MissileLow : EFunction::MissileMedium;
	case EKind::Self: return EFunction::TargetSelf;
	case EKind::Wand: return EFunction::WandSpell;
	case EKind::Buffs: return EFunction::BuffSequence;
	case EKind::HealthRecovery: return EFunction::HealthRecovery;
	case EKind::StaminaRecovery: return EFunction::StaminaRecovery;
	case EKind::ManaRecovery: return EFunction::ManaRecovery;
	case EKind::Summon: return EFunction::Summon;
	default: return {};
	}
}

bool HasOptions(EFunction F)
{
	return F == EFunction::BuffSequence || F == EFunction::Summon || RecoveryVital(F).IsSet();
}

TOptional<PersonalUIRecovery::EVital> RecoveryVital(EFunction F)
{
	using PersonalUIRecovery::EVital;
	return F == EFunction::HealthRecovery ? EVital::Health : F == EFunction::StaminaRecovery ? EVital::Stamina : F == EFunction::ManaRecovery ? EVital::Mana : TOptional<EVital>();
}

const TCHAR* TabName(ETab T)
{
	return T == ETab::Function ? TEXT("Function") : TEXT("Macro");
}

ETab TabFor(const PersonalUIShortcuts::FSlot& Slot)
{
	return FunctionOf(Slot).IsSet() ? ETab::Function : ETab::Macro;
}

void SetIconSourceForTests(TFunction<TArray<FIcon>(bool bAll)> Source)
{
	PersonalUIShortcutMacroData::MacroState().TestIcons = MoveTemp(Source);
}

FString PagerText(int32 Page, int32 Pages, int32 Count)
{
	return FString::Printf(TEXT("%d / %d · %d Icons"), Page + 1, FMath::Max(1, Pages), Count);
}

TArray<FIcon> Filter(const TArray<FIcon>& All, const FString& InSearch)
{
	const FString Search = InSearch.TrimStartAndEnd();
	if (Search.IsEmpty())
	{
		return All;
	}
	return All.FilterByPredicate([&Search](const FIcon& I)
	{
		return FString::Printf(TEXT("%08X"), I.Id).Contains(Search, ESearchCase::IgnoreCase) || I.Names.Contains(Search, ESearchCase::IgnoreCase);
	});
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window

void SPersonalUIShortcutMacroWindow::Construct(const FArguments& InArgs)
{
	using PersonalUIShortcuts::EKind;
	using namespace PersonalUIShortcutMacro;
	Place = InArgs._Place;
	// Page lock: the slot's page is kept, so Save writes there whatever page shows.
	SlotPage = PersonalUIShortcuts::FBook::IsValid(InArgs._SlotPage, 0) ? InArgs._SlotPage : PersonalUIShortcutBars::Book().Page;
	const PersonalUIShortcuts::FSlot& S = PersonalUIShortcutBars::Book().At(SlotPage, Place);
	const bool bMacro = S.Kind == EKind::Macro;
	// Automation build B: Edit Macro for a slot that holds a macro or a function (not an element changer), with it chosen.
	const TOptional<EFunction> Held = FunctionOf(S);
	bEditing = bMacro || Held.IsSet();
	// The Action Deck's: the slot's own icon when it holds a macro, else the main pack's. A function's slot holds no macro: no icon.
	Icon = bMacro ? uint32(S.Icon) : Held.IsSet() ? 0u : uint32(PersonalUIShortcuts::MainPackIcon);
	IconItemType = bMacro ? S.ItemType : 0;
	InitialName = bMacro ? S.Name : FString();
	InitialCommands = bMacro ? S.MacroText : FString();
	InitialDelay = bMacro ? S.MacroDelayMs : 0;
	Choice = bMacro ? EChoice::Macro : Held.IsSet() ? EChoice::Function : EChoice::None;
	Function = Held.Get(EFunction::Count);
	// Automation build B tabs: Function for a function's slot, else Macro; not kept from an opening before.
	Tab = TabFor(S);
	// Automation build B: a Buff Sequence's Casting Items, filled in.
	CastingDraft = S.Kind == EKind::Buffs ? S.CastingItems : TArray<PersonalUIShortcuts::FListItem>();
	// Plan 51: Auto Buff's Additional Spells and Items; Summon's essences and fill settings (a new one: Autofill Spirit off, the starting value).
	AddedDraft = S.Kind == EKind::Buffs ? S.Added : TArray<PersonalUIShortcuts::FListItem>();
	EssenceDraft = S.Kind == EKind::Summon ? S.Essences : TArray<PersonalUIShortcuts::FListItem>();
	bAutofillDraft = S.Kind == EKind::Summon && S.bAutofill;
	FillBelowDraft = S.Kind == EKind::Summon ? S.FillBelow : PersonalUIShortcuts::StartFillBelow();
	// Automation build C: each recovery function's options and items: the slot's for its own function, the first values for the others.
	for (int32 V = 0; V < PersonalUIRecovery::NumVitals; ++V)
	{
		const bool bOwn = PersonalUIShortcuts::VitalOf(S.Kind) == PersonalUIRecovery::EVital(V);
		RecoveryDrafts[V] = bOwn ? S.Recovery : PersonalUIRecovery::Defaults(PersonalUIRecovery::EVital(V));
		RecoveryItemDrafts[V] = bOwn ? S.RecoveryItems : TArray<PersonalUIShortcuts::FListItem>();
	}
	LoadIcons();
	Build();
	ScaleChanged = PersonalUIScale::OnChanged().AddLambda([Weak = TWeakPtr<SPersonalUIShortcutMacroWindow>(SharedThis(this))]
	{
		if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin())
		{
			// The fields keep what was typed.
			W->InitialName = W->NameInput ? W->NameInput->GetText().ToString() : W->InitialName;
			W->InitialCommands = W->CommandsInput ? W->CommandsInput->GetText().ToString() : W->InitialCommands;
			W->InitialDelay = W->DelayInput ? FCString::Atoi(*W->DelayInput->GetText().ToString()) : W->InitialDelay;
			W->Build();
		}
	});
}

void SPersonalUIShortcutMacroWindow::LoadIcons()
{
	using PersonalUIShortcutMacro::FIcon;
	using namespace PersonalUIShortcutMacroData;
	AllIcons.Reset();
	YourIcons.Reset();
	Candidates.Reset();
	CandidateAt = 0;
	bTestIcons = (bool)MacroState().TestIcons;
	if (bTestIcons)
	{
		AllIcons = MacroState().TestIcons(true);
		YourIcons = MacroState().TestIcons(false);
		Refilter();
		return;
	}
	// Your Items and Spells: the owned items' icons and the known spells' (with their names, for the search), as the Action Deck's.
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
	TMap<uint32, int32> Index;
	auto AddYour = [this, &Index](uint32 Id, const FString& Name, int32 Type)
	{
		if ((Id >> 24) != 6)
		{
			return;
		}
		if (const int32* At = Index.Find(Id))
		{
			YourIcons[*At].Names += TEXT(", ") + Name;
			return;
		}
		Index.Add(Id, YourIcons.Num());
		YourIcons.Add({Id, Name, Type});
	};
	if (C && C->GetSession())
	{
		for (const TPair<int32, FACEWorldObject>& Pair : C->GetSession()->GetWorldObjects())
		{
			if (Pair.Value.IconId && C->IsOwnedInventoryItem(Pair.Value))
			{
				AddYour(uint32(Pair.Value.IconId), Pair.Value.Name, Pair.Value.ItemType);
			}
		}
		for (const int32 Spell : C->GetKnownSpells())
		{
			FString Name;
			uint32 Id = 0;
			if (Dat && Dat->TryGetSpellInfo(uint32(Spell), Name, Id))
			{
				AddYour(Id, Name, 0);
			}
		}
	}
	YourIcons.Sort([](const FIcon& A, const FIcon& B) { return A.Id < B.Id; });
	// All Icons: the portal's 32 by 32 icons, read a few at a time (Tick), as the Action Deck's editor reads them.
	if (Dat && Dat->GetPortalDat())
	{
		Candidates = Dat->GetPortalDat()->GetFileIds(6, 16384);
	}
	Refilter();
}

void SPersonalUIShortcutMacroWindow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Automation build B tabs: the window keeps no keyboard of its own (before: it took the keyboard back from the game); its fields have
	// the keyboard while they are typed in, as any own text field.
	if (bTestIcons || CandidateAt >= Candidates.Num())
	{
		return;
	}
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
	const FACEDatDatabase* Portal = Dat ? Dat->GetPortalDat() : nullptr;
	if (!Portal)
	{
		return;
	}
	const double End = FPlatformTime::Seconds() + .002;
	const int32 Before = AllIcons.Num();
	int32 Read = 0;
	do
	{
		const uint32 Id = Candidates[CandidateAt++];
		TArray<uint8> Bytes;
		if (Portal->ReadFile(Id, Bytes))
		{
			FACEDatCursor Cursor(Bytes);
			bool bOk = true;
			const uint32 FileId = Cursor.ReadU32(bOk);
			Cursor.ReadU32(bOk);
			const int32 W = Cursor.ReadI32(bOk), H = Cursor.ReadI32(bOk);
			if (bOk && FileId == Id && W == 32 && H == 32)
			{
				AllIcons.Add({Id, FString(), 0});
			}
		}
	} while (CandidateAt < Candidates.Num() && ++Read < 64 && FPlatformTime::Seconds() < End);
	if (AllIcons.Num() != Before && bAll)
	{
		// The page shown is built again only when its icons change.
		const int32 OldOnPage = FMath::Clamp(Filtered.Num() - Page * PersonalUIShortcutMacro::PerPage, 0, PersonalUIShortcutMacro::PerPage);
		Filtered = PersonalUIShortcutMacro::Filter(AllIcons, Search);
		const int32 NewOnPage = FMath::Clamp(Filtered.Num() - Page * PersonalUIShortcutMacro::PerPage, 0, PersonalUIShortcutMacro::PerPage);
		if (OldOnPage != NewOnPage)
		{
			BuildGrid();
		}
	}
}

FIntRect SPersonalUIShortcutMacroWindow::RectCss(float X, float Y, float W, float H) const
{
	const int32 X0 = PersonalUISizes::CssPx(X, Step), Y0 = PersonalUISizes::CssPx(Y, Step);
	return FIntRect(X0, Y0, PersonalUISizes::CssPx(X + W, Step), PersonalUISizes::CssPx(Y + H, Step));
}

void SPersonalUIShortcutMacroWindow::Place_(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R)
{
	On->Add(Widget, R);
	Placed.Add(Name, R);
}

void SPersonalUIShortcutMacroWindow::ShowTab(PersonalUIShortcutMacro::ETab InTab, const TCHAR* Source)
{
	using PersonalUIShortcutMacro::ETab;
	const bool bChanged = Tab != InTab;
	Tab = InTab;
	// Nothing is built: the page of the other tab is collapsed (it keeps its pieces and what was typed).
	if (MacroPage)
	{
		MacroPage->SetVisibility(Tab == ETab::Macro ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	}
	if (FunctionPage)
	{
		FunctionPage->SetVisibility(Tab == ETab::Function ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	}
	if (TabRow && TabRow->GetSelected() != int32(Tab))
	{
		TabRow->SetSelected(int32(Tab));
	}
	if (bChanged)
	{
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("macro window: the %s tab (%s)"), PersonalUIShortcutMacro::TabName(Tab), Source));
	}
}

TSharedPtr<SPersonalUIButton> SPersonalUIShortcutMacroWindow::GetButton(const FString& Label) const
{
	const TSharedPtr<SPersonalUIButton>* B = Buttons.Find(Label);
	return B ? *B : nullptr;
}

FString SPersonalUIShortcutMacroWindow::GetHotkeyText() const
{
	const FKey Command = PersonalUIShortcutBars::SlotCommand(Place);
	for (const int32 Slot : {PersonalUIKeybinds::SlotKey1, PersonalUIKeybinds::SlotKey2, PersonalUIKeybinds::SlotThird})
	{
		const FInputChord Chord = ACEInputBindings::Get(Command, Slot);
		if (Chord.Key.IsValid())
		{
			return PersonalUIKeybinds::KeyText(Chord, ACEInputBindings::GetControllerModifiers(Command, Slot));
		}
	}
	return TEXT("None");
}

int32 SPersonalUIShortcutMacroWindow::NumPages() const
{
	return FMath::Max(1, FMath::DivideAndRoundUp(Filtered.Num(), PersonalUIShortcutMacro::PerPage));
}

FString SPersonalUIShortcutMacroWindow::GetPagerText() const
{
	return PersonalUIShortcutMacro::PagerText(Page, NumPages(), Filtered.Num());
}

TArray<uint32> SPersonalUIShortcutMacroWindow::PageIcons() const
{
	TArray<uint32> Out;
	for (int32 I = Page * PersonalUIShortcutMacro::PerPage; I < Filtered.Num() && I < (Page + 1) * PersonalUIShortcutMacro::PerPage; ++I)
	{
		Out.Add(Filtered[I].Id);
	}
	return Out;
}

void SPersonalUIShortcutMacroWindow::Refilter()
{
	Filtered = PersonalUIShortcutMacro::Filter(bAll ? AllIcons : YourIcons, Search);
	Page = FMath::Clamp(Page, 0, NumPages() - 1);
	BuildGrid();
}

void SPersonalUIShortcutMacroWindow::SetAll(bool bInAll)
{
	if (bAll == bInAll)
	{
		return;
	}
	bAll = bInAll;
	Page = 0;
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("macro window: %s"), bAll ? TEXT("All Icons") : TEXT("Your Items and Spells")));
	Refilter();
}

void SPersonalUIShortcutMacroWindow::SetSearch(const FString& Text)
{
	Search = Text;
	Page = 0;
	Refilter();
}

void SPersonalUIShortcutMacroWindow::TurnPage(int32 Delta)
{
	const int32 New = FMath::Clamp(Page + Delta, 0, NumPages() - 1);
	if (New != Page)
	{
		Page = New;
		BuildGrid();
	}
}

void SPersonalUIShortcutMacroWindow::PickIcon(uint32 Id)
{
	// Automation build B: a macro icon chosen clears the function.
	const bool bWasFunction = Choice == PersonalUIShortcutMacro::EChoice::Function;
	Choice = PersonalUIShortcutMacro::EChoice::Macro;
	Function = PersonalUIShortcutMacro::EFunction::Count;
	Icon = Id;
	IconItemType = 0;
	for (const PersonalUIShortcutMacro::FIcon& I : YourIcons)
	{
		if (I.Id == Id)
		{
			IconItemType = I.ItemType;
		}
	}
	Error.Empty();
	BuildGrid();
	if (bWasFunction)
	{
		BuildFunctionPart();
	}
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("macro window: icon %08X%s"), Id, bWasFunction ? TEXT(", the function cleared") : TEXT("")));
}

void SPersonalUIShortcutMacroWindow::ChooseMacro()
{
	if (Choice == PersonalUIShortcutMacro::EChoice::Macro)
	{
		return;
	}
	const bool bWasFunction = Choice == PersonalUIShortcutMacro::EChoice::Function;
	Choice = PersonalUIShortcutMacro::EChoice::Macro;
	Function = PersonalUIShortcutMacro::EFunction::Count;
	if (bWasFunction)
	{
		// The icon back to the default of a new macro (the main pack's), as the window opens for an empty slot.
		if (!Icon)
		{
			Icon = uint32(PersonalUIShortcuts::MainPackIcon);
			IconItemType = 0;
			BuildGrid();
		}
		BuildFunctionPart();
		PersonalUIShortcutBars::Log(TEXT("macro window: typing in the macro part, the function cleared"));
	}
}

void SPersonalUIShortcutMacroWindow::MacroTyped()
{
	Error.Empty();
	if (!bSettingFields)
	{
		ChooseMacro();
	}
}

void SPersonalUIShortcutMacroWindow::ChooseFunction(PersonalUIShortcutMacro::EFunction F)
{
	using namespace PersonalUIShortcutMacro;
	if (F == EFunction::Count)
	{
		return;
	}
	Choice = EChoice::Function;
	Function = F;
	Error.Empty();
	// The macro part emptied: no icon chosen, the name, the commands, the delay back to 0.
	Icon = 0;
	IconItemType = 0;
	InitialName.Empty();
	InitialCommands.Empty();
	InitialDelay = 0;
	{
		TGuardValue<bool> Guard(bSettingFields, true);
		if (NameInput)
		{
			NameInput->SetText(FText::GetEmpty());
		}
		if (CommandsInput)
		{
			CommandsInput->SetText(FText::GetEmpty());
		}
		if (DelayInput)
		{
			DelayInput->SetText(FText::AsCultureInvariant(TEXT("0")));
		}
	}
	BuildGrid();
	BuildFunctionPart();
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("macro window: function %s chosen, the macro part emptied"), FunctionName(F)));
}

TOptional<PersonalUIShortcutMacro::EFunction> SPersonalUIShortcutMacroWindow::GetFunction() const
{
	if (Choice != PersonalUIShortcutMacro::EChoice::Function || Function == PersonalUIShortcutMacro::EFunction::Count)
	{
		return {};
	}
	return Function;
}

FString SPersonalUIShortcutMacroWindow::GetFunctionText() const
{
	const TOptional<PersonalUIShortcutMacro::EFunction> F = GetFunction();
	return F.IsSet() ? FString(PersonalUIShortcutMacro::FunctionName(F.GetValue())) : FString();
}

int32 SPersonalUIShortcutMacroWindow::BodyHeightPx() const
{
	return Body ? Body->GetSizePx().Y : 0;
}

void SPersonalUIShortcutMacroWindow::BuildGrid()
{
	using namespace PersonalUIShortcutMacroData;
	if (!MacroPage)
	{
		return;
	}
	TArray<TSharedPtr<SWidget>> Old;
	for (const TSharedPtr<SPersonalUIItemSlot>& S : GridSlots)
	{
		Old.Add(S);
	}
	Old.Add(IconSlot);
	MacroPage->RemoveAll(Old);
	GridSlots.Reset();
	// The chosen icon beside "Icon" (automation build B: none while a function is chosen; the attack picture is the selector's now).
	// Automation build B tabs: on the Macro tab's page.
	const float D = PersonalUIShortcutMacroLayout::MacroTop;
	SAssignNew(IconSlot, SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).Icon(IconBrush(Icon, IconItemType, false)).IconUnder(IconBrush(Icon, IconItemType, true));
	IconSlot->SetVisibility(EVisibility::HitTestInvisible);
	Place_(MacroPage, TEXT("icon"), IconSlot.ToSharedRef(), RectCss(54.98f, 79.f + D, 40.f, 40.f));
	// The grid: 14 across in 572 css px (40 wide, the rest shared between them), rows 42 apart.
	const TArray<uint32> Ids = PageIcons();
	const float Pitch = (572.f - 40.f) / float(PersonalUIShortcutMacro::GridColumns - 1);
	for (int32 I = 0; I < Ids.Num(); ++I)
	{
		const uint32 Id = Ids[I];
		const TWeakPtr<SPersonalUIShortcutMacroWindow> Weak = SharedThis(this);
		FString Names;
		for (const PersonalUIShortcutMacro::FIcon& Each : bAll ? AllIcons : YourIcons)
		{
			if (Each.Id == Id)
			{
				Names = Each.Names;
				break;
			}
		}
		TSharedRef<SPersonalUIItemSlot> S = SNew(SPersonalUIItemSlot)
			.Kind(EPersonalUISlotKind::Filled)
			.Icon(IconBrush(Id, 0, false))
			.bSelected_Lambda([Weak, Id] { const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); return W && W->GetIcon() == Id; })
			.TooltipTitle(FText::FromString(Names.IsEmpty() ? FString::Printf(TEXT("%08X"), Id) : Names))
			.TooltipLines({{FString::Printf(TEXT("%08X"), Id), FString()}})
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, Id] { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->PickIcon(Id); }));
		GridSlots.Add(S);
		const int32 Col = I % PersonalUIShortcutMacro::GridColumns, Row = I / PersonalUIShortcutMacro::GridColumns;
		Place_(MacroPage, FString::Printf(TEXT("grid %d"), I), S, RectCss(16.f + Pitch * Col, 171.f + D + 42.f * Row, 40.f, 40.f));
	}
}

void SPersonalUIShortcutMacroWindow::Build()
{
	using namespace PersonalUIShortcutMacroData;
	using namespace PersonalUIShortcutMacro;
	using namespace PersonalUIShortcutMacroLayout;
	const float D = MacroTop;
	Step = PersonalUIScale::Step();
	Placed.Reset();
	Buttons.Reset();
	GridSlots.Reset();
	FunctionCells.Reset();
	FunctionPart.Reset();
	FunctionPartNames.Reset();
	IconSlot.Reset();
	const FIntPoint SizePx(PersonalUISizes::CssPx(BodyWidthCss, Step), PersonalUISizes::CssPx(BodyHeightCss, Step));
	SAssignNew(Body, SPersonalUIPxCanvas);
	Body->SetSizePx(SizePx);
	// Automation build B tabs: each tab's pieces on a page of its own over the whole inside (the same pixels from the body's top left);
	// the page of the tab not showing is collapsed. The tab row, Close, Save and Cancel are the body's own.
	SAssignNew(MacroPage, SPersonalUIPxCanvas);
	MacroPage->SetSizePx(SizePx);
	Body->Add(MacroPage.ToSharedRef(), FIntRect(FIntPoint::ZeroValue, SizePx));
	SAssignNew(FunctionPage, SPersonalUIPxCanvas);
	FunctionPage->SetSizePx(SizePx);
	Body->Add(FunctionPage.ToSharedRef(), FIntRect(FIntPoint::ZeroValue, SizePx));
	const TWeakPtr<SPersonalUIShortcutMacroWindow> Weak = SharedThis(this);
	const PersonalUIFonts::FSpec BodySpec = PersonalUIFonts::Body();
	PersonalUIFonts::FSpec Bold = BodySpec;
	Bold.bBold = true;
	auto Label = [&](const FString& Name, const FString& Text, float X, float Y, float W, float H)
	{
		const FIntRect R = RectCss(X, Y, W, H);
		Place_(MacroPage, Name, TextAt(Text, BodySpec, PersonalUIText::Ink(), R.Height(), Step), R);
	};
	// The tab row: the main menu window's section tabs, 2 css px from the top, across the inside (as the vendor window's); Close at its
	// right. The row is the window's head.
	SAssignNew(TabRow, SPersonalUITabs).bSection(true).Tabs({TabName(ETab::Macro), TabName(ETab::Function)}).Selected(int32(Tab)).TopCss(PersonalUIMenu::TitleTabsTopCss).WidthPx(SizePx.X)
		.OnTabClicked(FOnPersonalUIIndex::CreateLambda([Weak](int32 Index) { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->ShowTab(ETab(FMath::Clamp(Index, 0, 1))); }));
	Place_(Body, TEXT("tabs"), TabRow.ToSharedRef(), FIntRect(0, 0, SizePx.X, PersonalUIMenu::SectionRowPx(Step)));
	{
		SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close)
			.OnClicked(FSimpleDelegate::CreateLambda([Weak] { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->Cancel(TEXT("close")); }));
		// Long check fixes (plan 46): the main menu window's place for Close.
		Place_(Body, TEXT("close"), CloseButton.ToSharedRef(), PersonalUIMenu::ClosePx(SizePx.X, Step));
	}
	// Typing in the name, the commands or the delay chooses the macro (automation build B: the function is cleared).
	const FOnTextChanged Typed = FOnTextChanged::CreateLambda([Weak](const FText&) { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->MacroTyped(); });
	// --- The Macro tab ---
	// Macro Name and Hotkey.
	Label(TEXT("label Macro Name"), TEXT("Macro Name"), 16.f, 14.5f + D, 410.f, 21.f);
	SAssignNew(NameInput, SPersonalUITextInput).WidthCss(410).Text(FText::FromString(InitialName)).MaxLength(PersonalUIShortcuts::MaxMacroName).OnTextChanged(Typed);
	Place_(MacroPage, TEXT("input Macro Name"), NameInput.ToSharedRef(), RectCss(16.f, 37.f + D, 410.f, 32.f));
	Label(TEXT("label Hotkey"), TEXT("Hotkey"), 438.f, 14.5f + D, 150.f, 21.f);
	{
		const FIntRect R = RectCss(438.f, 37.f + D, 150.f, 32.f);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(R.Height()), PersonalUIFonts::Font(Bold), Step);
		Place_(MacroPage, TEXT("hotkey"), SNew(SBox).Visibility(EVisibility::HitTestInvisible).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text_Lambda([Weak] { const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); return FText::FromString(W ? W->GetHotkeyText() : FString()); })
				.Font(PersonalUIFonts::Font(Bold)).ColorAndOpacity(FSlateColor(ValueGreen()))
			], R);
	}
	// Icon, the chosen one, All Icons and Your Items and Spells.
	Label(TEXT("label Icon"), TEXT("Icon"), 16.f, 88.5f + D, 30.98f, 21.f);
	SAssignNew(AllRadio, SPersonalUICheck).Kind(EPersonalUICheckKind::Radio).Text(FText::FromString(TEXT("All Icons")))
		.bChecked_Lambda([Weak] { const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); return W && W->IsAll(); })
		.OnChanged(FOnPersonalUIBool::CreateLambda([Weak](bool) { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->SetAll(true); }));
	Place_(MacroPage, TEXT("radio All Icons"), AllRadio.ToSharedRef(), RectCss(102.98f, 88.f + D, 88.52f, 22.f));
	SAssignNew(YoursRadio, SPersonalUICheck).Kind(EPersonalUICheckKind::Radio).Text(FText::FromString(TEXT("Your Items and Spells")))
		.bChecked_Lambda([Weak] { const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); return W && !W->IsAll(); })
		.OnChanged(FOnPersonalUIBool::CreateLambda([Weak](bool) { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->SetAll(false); }));
	Place_(MacroPage, TEXT("radio Your Items and Spells"), YoursRadio.ToSharedRef(), RectCss(213.5f, 88.f + D, 178.23f, 22.f));
	// The search (browsing the icons chooses nothing).
	SAssignNew(SearchInput, SPersonalUITextInput).WidthCss(572).Text(FText::FromString(Search)).HintText(FText::FromString(TEXT("Find an Item, a Known Spell or an Icon ID")))
		.OnTextChanged(FOnTextChanged::CreateLambda([Weak](const FText& T) { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->SetSearch(T.ToString()); }));
	Place_(MacroPage, TEXT("input search"), SearchInput.ToSharedRef(), RectCss(16.f, 129.f + D, 572.f, 32.f));
	// The pager.
	AddButton(MacroPage, TEXT("<"), RectCss(16.f, 305.f + D, 36.f, 32.f), true, [Weak] { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->TurnPage(-1); }, TEXT("Previous"));
	AddButton(MacroPage, TEXT(">"), RectCss(552.f, 305.f + D, 36.f, 32.f), true, [Weak] { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->TurnPage(1); }, TEXT("Next"));
	{
		const FIntRect R = RectCss(60.f, 310.5f + D, 484.f, 21.f);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(R.Height()), PersonalUIFonts::Font(BodySpec), Step);
		Place_(MacroPage, TEXT("pager"), SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text_Lambda([Weak] { const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); return FText::FromString(W ? W->GetPagerText() : FString()); })
				.Font(PersonalUIFonts::Font(BodySpec)).ColorAndOpacity(FSlateColor(PersonalUIText::InkMuted()))
			], R);
	}
	// The commands: a text area 104 high, 8 css px above and below and 10 at the sides inside, lines 21 apart.
	Label(TEXT("label Commands"), TEXT("Commands, One per Line"), 16.f, 345.5f + D, 572.f, 21.f);
	SAssignNew(CommandsInput, SPersonalUITextInput).Kind(EPersonalUIInputKind::Area).WidthCss(572).HeightCss(104).Text(FText::FromString(InitialCommands))
		.MaxLength(UACEActionDeckSubsystem::MaxMacroLength).AreaFontCss(float(PersonalUISizes::TextCss)).AreaLineCss(float(PersonalUISizes::TextLineCss)).AreaPaddingCss(FMargin(10.f, 8.f))
		.OnTextChanged(Typed);
	Place_(MacroPage, TEXT("input Commands"), CommandsInput.ToSharedRef(), RectCss(16.f, 368.f + D, 572.f, 104.f));
	{
		// The line why the macro cannot be saved (automation build C, gvbz 2026-12-07: no hint in its place; no help text on window pages).
		const FIntRect R = RectCss(16.f, 476.f + D, 572.f, 21.f);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(R.Height()), PersonalUIFonts::Font(Small()), Step);
		Place_(MacroPage, TEXT("hint"), SNew(SBox).Visibility(EVisibility::HitTestInvisible).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([Weak] { const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); return FText::FromString(W ? W->GetError() : FString()); })
				.ColorAndOpacity(FSlateColor(ErrorRed()))
				.Font(PersonalUIFonts::Font(Small()))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			], R);
	}
	// The extra delay: the label at the left, a 110 wide input at the right.
	Label(TEXT("label Delay"), TEXT("Extra Delay Between Commands (ms)"), 16.f, 512.5f + D, 440.f, 21.f);
	SAssignNew(DelayInput, SPersonalUITextInput).WidthCss(110).Text(FText::AsCultureInvariant(FString::FromInt(InitialDelay))).MaxLength(7).OnTextChanged(Typed);
	Place_(MacroPage, TEXT("input Delay"), DelayInput.ToSharedRef(), RectCss(478.f, 507.f + D, 110.f, 32.f));
	// --- The Function tab ---
	// Function Type (automation build B tabs; was Assign Function to Slot): one row of the icon list's cells, one per function.
	Place_(FunctionPage, TEXT("heading Function Type"), SNew(SPersonalUIHeading).Text(FText::FromString(TEXT("Function Type"))).WidthCss(572), RectCss(16.f, FunctionHeadingY, 572.f, 20.f));
	for (int32 I = 0; I < NumFunctions; ++I)
	{
		const EFunction F = EFunction(I);
		const FIntRect R = RectCss(16.f + CellPitch * I, CellsY, 40.f, 40.f);
		// Target Self: the Assess Person skill's icon; Wand Spell: the plain Wand item's (build B changes); Buff Sequence: as its slot (the
		// Creature Enchantment skill's). The others are drawn over the cell.
		// Automation build C: the recovery functions: their vital's icon as the Character section draws it.
		const TOptional<PersonalUIRecovery::EVital> Vital = RecoveryVital(F);
		const PersonalUIShortcutBarsWidgets::FIcons Icons = F == EFunction::TargetSelf ? PersonalUIShortcutBarsWidgets::IconsForGameIcon(PersonalUIShortcutBarsWidgets::SelfIconId())
			: F == EFunction::WandSpell ? PersonalUIShortcutBarsWidgets::IconsForGameIcon(PersonalUIShortcutBarsWidgets::WandItemIconId)
			: F == EFunction::BuffSequence ? PersonalUIShortcutBarsWidgets::IconsForGameIcon(PersonalUIBuffSequence::IconId())
			// Plan 51: Summon: the essences' own ground, with no creature on it.
			: F == EFunction::Summon ? PersonalUIShortcutBarsWidgets::IconsForGameIcon(PersonalUISummon::GroundIcon)
			: Vital.IsSet() ? PersonalUIShortcutBarsWidgets::IconsForGameIcon(PersonalUIShortcutBarsWidgets::RecoveryIconId(Vital.GetValue())) : PersonalUIShortcutBarsWidgets::FIcons();
		TSharedRef<SPersonalUIItemSlot> Cell = SNew(SPersonalUIItemSlot)
			.Kind(EPersonalUISlotKind::Filled)
			.Icon(Icons.Icon)
			.IconUnder(Icons.Under)
			.bSelected_Lambda([Weak, F] { const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); return W && W->GetFunction().Get(EFunction::Count) == F; })
			.TooltipTitle(FText::FromString(FunctionName(F)))
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, F] { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->ChooseFunction(F); }));
		FunctionCells.Add(Cell);
		Place_(FunctionPage, FString::Printf(TEXT("function %s"), FunctionName(F)), Cell, R);
		TSharedPtr<SWidget> Over;
		if (I <= int32(EFunction::MissileLow))
		{
			// The attacks as their slots draw them: the picture with H, M or L.
			static const int32 Heights[3] = {PersonalUIShortcuts::HeightHigh, PersonalUIShortcuts::HeightMedium, PersonalUIShortcuts::HeightLow};
			Over = PersonalUIShortcutBarsWidgets::MakeAttackPicture(PersonalUIShortcuts::FSlot::MakeAttack(I >= 3, Heights[I % 3]), Step);
		}
		else if (F == EFunction::ElementChanger)
		{
			Over = PersonalUIShortcutBarsWidgets::MakeElementsPicture();
		}
		if (Over)
		{
			FunctionPage->AddOnTop(Over.ToSharedRef(), R);
		}
	}
	// --- Both tabs: Save at the left, Cancel at the right, at the bottom right, 16 above the inside's end ---
	AddButton(Body, TEXT("Save"), RectCss(588.f - ButtonW - 8.f - ButtonW, ButtonsY, ButtonW, 32.f), false, [Weak] { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->Save(); });
	AddButton(Body, TEXT("Cancel"), RectCss(588.f - ButtonW, ButtonsY, ButtonW, 32.f), false, [Weak] { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->Cancel(TEXT("Cancel")); });
	BuildGrid();
	BuildFunctionPart();
	ShowTab(Tab, TEXT("open"));
	const int32 Inside = SizePx.X;
	const int32 RowPx = PersonalUISizes::CssPx(TabRowCss, Step);
	const int32 LinePx = RowPx - PersonalUISizes::Px(PersonalUISizes::ESize::TabLine, Step);
	ChildSlot
	[
		// No title bar (automation build B tabs): the tab row is the window's head; the body's clouding starts under it, and the row's line
		// is drawn over the frame at both ends, as the vendor window's.
		SAssignNew(Window, SPersonalUIWindow)
		.bFullFrame(false)
		.InsideWidthPx(Inside)
		.BodyTopPx(RowPx)
		.BandLinesPx(TArray<int32>{LinePx})
		[
			Body.ToSharedRef()
		]
	];
}

TSharedRef<SPersonalUIButton> SPersonalUIShortcutMacroWindow::AddButton(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Text, const FIntRect& R, bool bLow, TFunction<void()> Do, const FString& Name)
{
	TSharedRef<SPersonalUIButton> B = SNew(SPersonalUIButton).Text(FText::FromString(Text)).bLow(bLow).FixedWidthPx(R.Width())
		.OnClicked(FSimpleDelegate::CreateLambda([Do] { Do(); }));
	const FString Key = Name.IsEmpty() ? Text : Name;
	Buttons.Add(Key, B);
	Place_(On, TEXT("button ") + Key, B, FIntRect(R.Min, FIntPoint(R.Max.X, R.Min.Y + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step))));
	return B;
}

void SPersonalUIShortcutMacroWindow::BuildFunctionPart()
{
	using namespace PersonalUIShortcutMacroData;
	using namespace PersonalUIShortcutMacro;
	using namespace PersonalUIShortcutMacroLayout;
	if (!FunctionPage)
	{
		return;
	}
	// The part under the selector, built again when the choice changes (never per frame). Automation build B tabs: on the Function tab's
	// page; the window keeps its height, and Save and Cancel are not part of it.
	FunctionPage->RemoveAll(FunctionPart);
	FunctionPart.Reset();
	for (const FString& Name : FunctionPartNames)
	{
		Placed.Remove(Name);
	}
	FunctionPartNames.Reset();
	const TOptional<EFunction> F = GetFunction();
	const TWeakPtr<SPersonalUIShortcutMacroWindow> Weak = SharedThis(this);
	auto Part = [this](const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R)
	{
		Place_(FunctionPage, Name, Widget, R);
		FunctionPart.Add(Widget);
		FunctionPartNames.Add(Name);
	};
	// The chosen function's name under the row (empty with none chosen).
	{
		const FIntRect R = RectCss(16.f, NameY, 572.f, NameH);
		Part(TEXT("function name"), TextAt(GetFunctionText(), PersonalUIFonts::Body(), PersonalUIText::Ink(), R.Height(), Step), R);
	}
	// Function Options, only for a function that has options: Buff Sequence's Casting Items (the standard item list, only casters).
	CastingList.Reset();
	RecoveryOptions.Reset();
	AddedList.Reset();
	EssenceList.Reset();
	AutofillCheck.Reset();
	FillBelowSlider.Reset();
	FillBelowValue.Reset();
	if (F.IsSet() && RecoveryVital(F.GetValue()).IsSet())
	{
		// Automation build C: a recovery function's options (PersonalUIRecoveryWidgets.h), on its draft.
		const PersonalUIRecovery::EVital Vital = RecoveryVital(F.GetValue()).GetValue();
		Part(TEXT("heading options"), SNew(SPersonalUIHeading).Text(FText::FromString(TEXT("Function Options"))).WidthCss(572), RectCss(16.f, OptionsY, 572.f, 20.f));
		SAssignNew(RecoveryOptions, SPersonalUIRecoveryOptions).Vital(Vital).Options(RecoveryDrafts[int32(Vital)]).Items(RecoveryItemDrafts[int32(Vital)])
			.OnChanged(FSimpleDelegate::CreateLambda([Weak, Vital]
			{
				if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); W && W->RecoveryOptions)
				{
					W->RecoveryDrafts[int32(Vital)] = W->RecoveryOptions->GetOptions();
					W->RecoveryItemDrafts[int32(Vital)] = W->RecoveryOptions->GetItems();
				}
			}));
		Part(TEXT("recovery options"), RecoveryOptions.ToSharedRef(), RectCss(16.f, OptionsLabelY, PersonalUIRecoveryLayout::WidthCss, PersonalUIRecoveryLayout::HeightCss));
	}
	else if (F.IsSet() && F.GetValue() == EFunction::BuffSequence)
	{
		Part(TEXT("heading options"), SNew(SPersonalUIHeading).Text(FText::FromString(TEXT("Function Options"))).WidthCss(572), RectCss(16.f, OptionsY, 572.f, 20.f));
		const FIntRect LabelR = RectCss(16.f, OptionsLabelY, 572.f, 21.f);
		Part(TEXT("label Casting Items"), TextAt(PersonalUIItemList::CastingItemsLabel, PersonalUIFonts::Body(), PersonalUIText::Ink(), LabelR.Height(), Step), LabelR);
		SAssignNew(CastingList, SPersonalUIItemList).Items(CastingDraft).Rule(&PersonalUIItemList::IsCaster).IsCarried(&PersonalUIShortcutBars::IsCarried)
			.WidthCss(572)
			.OnChanged(FSimpleDelegate::CreateLambda([Weak]
			{
				if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); W && W->CastingList)
				{
					W->CastingDraft = W->CastingList->GetItems();
				}
			}));
		Part(TEXT("casting items"), CastingList.ToSharedRef(), RectCss(16.f, OptionsListY, 572.f, PersonalUIItemList::HeightCss));
		// Plan 51: Additional Spells and Items: spells and items, Spell or Item (Not Carried) at a row's right, no default.
		const FIntRect AddedR = RectCss(16.f, AddedLabelY, 572.f, 21.f);
		Part(TEXT("label Additional Spells and Items"), TextAt(PersonalUIBuffSequence::AddedLabel, PersonalUIFonts::Body(), PersonalUIText::Ink(), AddedR.Height(), Step), AddedR);
		SAssignNew(AddedList, SPersonalUIItemList).Items(AddedDraft).WidthCss(572).bDefault(false)
			.Rule([](const FACEWorldObject& Item) { return PersonalUIBuffSequence::CanAddItem(Item); })
			.SpellRule([](int32 Spell) { return PersonalUIBuffSequence::CanAddSpell(Spell, PersonalUIShortcutBars::CurrentWorld().KnownSpells); })
			.IsCarried(&PersonalUIShortcutBars::IsCarried)
			.EndTextOf(&PersonalUIItemList::AddedWordOf)
			.OnChanged(FSimpleDelegate::CreateLambda([Weak]
			{
				if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); W && W->AddedList)
				{
					W->AddedDraft = W->AddedList->GetItems();
				}
			}));
		Part(TEXT("added spells and items"), AddedList.ToSharedRef(), RectCss(16.f, AddedListY, 572.f, PersonalUIItemList::BoxCss + PersonalUIItemList::GapCss + 32.f));
	}
	if (F.IsSet() && F.GetValue() == EFunction::Summon)
	{
		// Plan 51: Summon: Essences (essences only; the top row the default; Not Carried at the right of one not carried), Autofill
		// Spirit, Autofill Spirit Below (1 to 49, its value in green at the track's right).
		Part(TEXT("heading options"), SNew(SPersonalUIHeading).Text(FText::FromString(TEXT("Function Options"))).WidthCss(572), RectCss(16.f, OptionsY, 572.f, 20.f));
		const FIntRect LabelR = RectCss(16.f, OptionsLabelY, 572.f, 21.f);
		Part(TEXT("label Essences"), TextAt(PersonalUISummon::EssencesLabel, PersonalUIFonts::Body(), PersonalUIText::Ink(), LabelR.Height(), Step), LabelR);
		SAssignNew(EssenceList, SPersonalUIItemList).Items(EssenceDraft).WidthCss(572)
			.Rule([](const FACEWorldObject& Item) { return PersonalUISummon::IsEssence(Item); })
			.IsCarried(&PersonalUIShortcutBars::IsCarried)
			.EndTextOf([](const PersonalUIShortcuts::FListItem& E) { return PersonalUIShortcutBars::IsCarried(E.Guid) ? FString() : FString(PersonalUIItemList::NotCarriedWord); })
			.OnChanged(FSimpleDelegate::CreateLambda([Weak]
			{
				if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); W && W->EssenceList)
				{
					W->EssenceDraft = W->EssenceList->GetItems();
				}
			}));
		Part(TEXT("essences"), EssenceList.ToSharedRef(), RectCss(16.f, OptionsListY, 572.f, PersonalUIItemList::BoxCss + PersonalUIItemList::GapCss + 32.f));
		SAssignNew(AutofillCheck, SPersonalUICheck).Text(FText::FromString(PersonalUISummon::AutofillLabel))
			.bChecked_Lambda([Weak] { const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin(); return W && W->bAutofillDraft; })
			.OnChanged(FOnPersonalUIBool::CreateLambda([Weak](bool bOn) { if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin()) W->bAutofillDraft = bOn; }));
		Part(TEXT("check Autofill Spirit"), AutofillCheck.ToSharedRef(),
			RectCss(16.f, AutofillY, 32.f + float(PersonalUIText::CssWidthPx(PersonalUISummon::AutofillLabel, PersonalUISizes::EText::Body, 100)), 22.f));
		const FIntRect FillR = RectCss(16.f, FillLabelY, 572.f, 21.f);
		Part(TEXT("label Autofill Spirit Below"), TextAt(PersonalUISummon::FillBelowLabel, PersonalUIFonts::Body(), PersonalUIText::Ink(), FillR.Height(), Step), FillR);
		SAssignNew(FillBelowSlider, SPersonalUISlider).WidthCss(int32(FillTrackW)).MinValue(float(PersonalUIShortcuts::MinFillBelow))
			.MaxValue(float(PersonalUIShortcuts::MaxFillBelow)).StepSize(1.f).Value(float(FillBelowDraft))
			.OnValueChanged(FOnPersonalUIValue::CreateLambda([Weak](float V)
			{
				if (const TSharedPtr<SPersonalUIShortcutMacroWindow> W = Weak.Pin())
				{
					W->FillBelowDraft = FMath::Clamp(FMath::RoundToInt(V), PersonalUIShortcuts::MinFillBelow, PersonalUIShortcuts::MaxFillBelow);
					if (W->FillBelowValue)
					{
						W->FillBelowValue->SetText(FText::AsNumber(W->FillBelowDraft));
					}
				}
			}));
		Part(TEXT("slider Autofill Spirit Below"), FillBelowSlider.ToSharedRef(), RectCss(16.f, FillTrackY, FillTrackW, 22.f));
		PersonalUIFonts::FSpec Bold = PersonalUIFonts::Body();
		Bold.bBold = true;
		const FSlateFontInfo Font = PersonalUIFonts::Font(Bold);
		const FIntRect ValueR = RectCss(16.f + FillTrackW + 10.f, FillTrackY, 40.f, 22.f);
		Part(TEXT("value Autofill Spirit Below"), SNew(SBox).Visibility(EVisibility::HitTestInvisible).VAlign(VAlign_Top)
			.Padding(0.f, PersonalUIScale::Units(PersonalUITextCenter::TextTopPx(0.f, float(ValueR.Height()), Font, Step)), 0.f, 0.f)
			[
				SAssignNew(FillBelowValue, STextBlock).Text(FText::AsNumber(FillBelowDraft)).Font(Font).ColorAndOpacity(FSlateColor(FLinearColor::FromSRGBColor(FColor(121, 210, 121))))
			], ValueR);
	}
}

bool SPersonalUIShortcutMacroWindow::Save()
{
	// Automation build B: the one chosen. A function with its options, or (a macro, or nothing chosen) the macro as before. Automation build B tabs:
	// whatever tab shows.
	if (GetFunction().IsSet())
	{
		return SaveFunction();
	}
	const FString Name = NameInput ? NameInput->GetText().ToString() : FString();
	const FString Commands = CommandsInput ? CommandsInput->GetText().ToString() : FString();
	const FString DelayText = DelayInput ? DelayInput->GetText().ToString().TrimStartAndEnd() : FString(TEXT("0"));
	int64 Delay = 0;
	bool bNumber = !DelayText.IsEmpty() && DelayText.Len() <= 7;
	for (const TCHAR Ch : DelayText)
	{
		bNumber &= Ch >= TEXT('0') && Ch <= TEXT('9');
		Delay = Delay * 10 + (Ch - TEXT('0'));
	}
	Error = bNumber ? PersonalUIShortcutBars::CheckMacro(Name, int32(Icon), Commands, int32(FMath::Min<int64>(Delay, MAX_int32))) : FString(TEXT("Command spacing must be 0 to 3,600,000 milliseconds."));
	if (!Error.IsEmpty())
	{
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("macro window: not saved: %s"), *Error));
		// Automation build B tabs: the line why shows on the Macro tab (the hint's place), so that tab is shown.
		ShowTab(PersonalUIShortcutMacro::ETab::Macro, TEXT("not saved"));
		return false;
	}
	PersonalUIShortcutBars::Bind(Place, PersonalUIShortcuts::FSlot::MakeMacro(Name, int32(Icon), Commands, int32(Delay), IconItemType), TEXT("Save"), SlotPage);
	PersonalUIShortcutBars::CloseMacroWindow(TEXT("Save"));
	return true;
}

bool SPersonalUIShortcutMacroWindow::SaveFunction()
{
	using namespace PersonalUIShortcutMacro;
	using PersonalUIShortcuts::FSlot;
	const EFunction F = Function;
	switch (F)
	{
	case EFunction::ElementChanger:
		// Its question first; Yes binds the seven changers and closes the window, No changes nothing.
		AskElementChanger();
		return true;
	case EFunction::WandSpell:
		// A wand slot saved as a wand slot keeps its last spell.
		if (PersonalUIShortcutBars::Book().At(SlotPage, Place).Kind != PersonalUIShortcuts::EKind::Wand)
		{
			PersonalUIShortcutBars::BindWand(Place, TEXT("Save"), SlotPage);
		}
		break;
	case EFunction::BuffSequence:
	{
		// Automation build B: saved in place: an Auto Buff slot keeps its Autocast and Buff While Idle; with its Casting Items. Plan 51:
		// and its Additional Spells and Items.
		FSlot Buffs = FSlot::MakeBuffs();
		Buffs.CastingItems = CastingDraft;
		Buffs.Added = AddedDraft;
		PersonalUIShortcutBars::BindInPlace(Place, Buffs, TEXT("Save"), SlotPage);
		break;
	}
	case EFunction::Summon:
	{
		// Plan 51: saved in place (a Summon slot keeps its Autocast), with its essences, Autofill Spirit and Autofill Spirit Below.
		FSlot Slot = FSlot::MakeSummon();
		Slot.Essences = EssenceDraft;
		Slot.bAutofill = bAutofillDraft;
		Slot.FillBelow = FillBelowDraft;
		PersonalUIShortcutBars::BindInPlace(Place, Slot, TEXT("Save"), SlotPage);
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("macro window: Summon saved: %d essence(s), Autofill Spirit %s below %d"), Slot.Essences.Num(),
			Slot.bAutofill ? TEXT("on") : TEXT("off"), Slot.FillBelow));
		break;
	}
	case EFunction::TargetSelf:
		PersonalUIShortcutBars::BindInPlace(Place, FSlot::MakeSelf(), TEXT("Save"), SlotPage);
		break;
	case EFunction::HealthRecovery:
	case EFunction::StaminaRecovery:
	case EFunction::ManaRecovery:
	{
		// Automation build C: saved in place (a recovery slot of the same function keeps its Autocast), with its options and items.
		const PersonalUIRecovery::EVital Vital = RecoveryVital(F).GetValue();
		FSlot Slot = FSlot::MakeRecovery(Vital);
		Slot.Recovery = RecoveryDrafts[int32(Vital)];
		Slot.RecoveryItems = RecoveryItemDrafts[int32(Vital)];
		PersonalUIShortcutBars::BindInPlace(Place, Slot, TEXT("Save"), SlotPage);
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("macro window: %s saved: %s, %d item(s)"), FunctionName(F), *PersonalUIRecovery::Describe(Slot.Recovery, Vital),
			Slot.RecoveryItems.Num()));
		break;
	}
	default:
	{
		static const int32 Heights[3] = {PersonalUIShortcuts::HeightHigh, PersonalUIShortcuts::HeightMedium, PersonalUIShortcuts::HeightLow};
		PersonalUIShortcutBars::BindInPlace(Place, FSlot::MakeAttack(int32(F) >= int32(EFunction::MissileHigh), Heights[int32(F) % 3]), TEXT("Save"), SlotPage);
		break;
	}
	}
	PersonalUIShortcutBars::CloseMacroWindow(FunctionName(F));
	return true;
}

void SPersonalUIShortcutMacroWindow::Cancel(const TCHAR* Source)
{
	PersonalUIShortcutBars::CloseMacroWindow(Source);
}

void SPersonalUIShortcutMacroWindow::AskElementChanger()
{
	// Yes: the seven changers on the top row of the window's page (not this window's slot), and the window closes. No: nothing changes.
	PersonalUIShortcutBars::AskChangers([Pg = SlotPage](bool bYes)
	{
		if (bYes)
		{
			PersonalUIShortcutBars::BindChangers(TEXT("macro window"), Pg);
			PersonalUIShortcutBars::CloseMacroWindow(TEXT("Element Changer"));
		}
	});
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window on the desk (automation build B tabs; before: on the modal layer)

namespace PersonalUIShortcutMacroData
{
	/**
	 * Automation build B tabs: an ordinary own window (as the vendor window: no title bar, the tab row its head and its own Close). It draws
	 * its own look (the thin frame, the ground, the tab row's line), so the desk shows it whole; the inside is one size at a step and is
	 * never sized. Its place is saved under its id in UIWindows.json; Escape closes it in the stack's order.
	 */
	FPersonalUIWindowSpec MacroSpec()
	{
		using namespace PersonalUIShortcutMacro;
		FPersonalUIWindowSpec Spec;
		Spec.Id = PersonalUIShortcutBars::MacroWindowId;
		Spec.Title.Reset();
		Spec.bClose = false;
		Spec.bPin = false;
		Spec.bSnaps = true;
		Spec.Resize = EPersonalUIResize::None;
		Spec.bOwnLook = true;
		Spec.FramePxAt = [](int32 Step) { return PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step); };
		Spec.DefaultInsideCss = FVector2D(BodyWidthCss, BodyHeightCss);
		Spec.InsidePxAt = [](int32 Step) { return FIntPoint(PersonalUISizes::CssPx(BodyWidthCss, Step), PersonalUISizes::CssPx(BodyHeightCss, Step)); };
		Spec.DefaultPlace = FVector2D(0.5, 0.5);
		// The tab row moves it (4.1); a tab or Close keeps its press.
		Spec.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(TabRowCss, Step); };
		Spec.OnClosed = [](const FString& Source)
		{
			// Closed by the desk (Escape, the new interface off): as Cancel, nothing saved.
			FMacroState& S = MacroState();
			if (!S.bClosingOwn && S.Window)
			{
				PersonalUIShortcutBars::CloseMacroWindow(*Source);
			}
		};
		return Spec;
	}

	/** The widget with the keyboard is inside the window (one of its fields). */
	bool HasKeyboardInside(const TSharedPtr<SWidget>& Window)
	{
		if (!Window || !FSlateApplication::IsInitialized())
		{
			return false;
		}
		for (TSharedPtr<SWidget> At = FSlateApplication::Get().GetKeyboardFocusedWidget(); At; At = At->GetParentWidget())
		{
			if (At == Window)
			{
				return true;
			}
		}
		return false;
	}
}

namespace PersonalUIShortcutBars
{
bool OpenMacroWindow(int32 Place, const TCHAR* Source)
{
	using namespace PersonalUIShortcutMacroData;
	FMacroState& S = MacroState();
	if (!PersonalUIShortcuts::FBook::IsValid(0, Place))
	{
		return false;
	}
	// Automation build B tabs: open again while it is open, the one window shows the new place where it is (its content made again).
	const int32 Before = S.Window ? S.Window->GetPlace() : INDEX_NONE;
	const bool bWasOnDesk = S.bOnDesk && PersonalUIWindows::IsOpen(MacroWindowId);
	// Page lock: the window is for the page shown; while it is open that page cannot change.
	S.Window = SNew(SPersonalUIShortcutMacroWindow).Place(Place).SlotPage(Book().Page);
	S.bOnDesk = false;
	Log(FString::Printf(TEXT("macro window '%s' open for page %d, place %d (%s) at %d%%, on the %s tab%s"), S.Window->IsEditing() ? TEXT("Edit Macro") : TEXT("New Macro"), S.Window->GetSlotPage() + 1, Place + 1, Source,
		PersonalUIScale::Step(), PersonalUIShortcutMacro::TabName(S.Window->GetTab()), Before != INDEX_NONE ? *FString::Printf(TEXT(" (moved from place %d)"), Before + 1) : TEXT("")));
	// On the desk when there is one (the new interface on in the world, or tests that draw it); else made alone, as for tests before.
	if (PersonalUIWindows::HasLayer() && FPersonalNewInterface::IsActive())
	{
		PersonalUIWindows::Open(MacroSpec(), S.Window.ToSharedRef());
		S.bOnDesk = true;
		if (!bWasOnDesk)
		{
			Log(FString::Printf(TEXT("macro window placed: %s"), *PersonalUIWindows::Describe(MacroWindowId)));
		}
	}
	// Page lock: the page arrows are drawn not available while it is open.
	if (Before == INDEX_NONE)
	{
		Redraw();
	}
	return true;
}

void CloseMacroWindow(const TCHAR* Source)
{
	using namespace PersonalUIShortcutMacroData;
	FMacroState& S = MacroState();
	if (!S.Window)
	{
		return;
	}
	// A field of the window had the keyboard: the keyboard goes back to the game.
	const bool bHadKeyboard = HasKeyboardInside(S.Window);
	const TSharedPtr<SPersonalUIShortcutMacroWindow> Window = S.Window;
	S.Window.Reset();
	if (S.bOnDesk)
	{
		S.bOnDesk = false;
		TGuardValue<bool> Guard(S.bClosingOwn, true);
		PersonalUIWindows::Close(MacroWindowId, Source);
	}
	Log(FString::Printf(TEXT("macro window closed (%s)"), Source));
	// Page lock: the page arrows are available again.
	Redraw();
	if (bHadKeyboard && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

bool IsMacroWindowOpen()
{
	return PersonalUIShortcutMacroData::MacroState().Window.IsValid();
}

int32 MacroWindowPlace()
{
	const TSharedPtr<SPersonalUIShortcutMacroWindow>& W = PersonalUIShortcutMacroData::MacroState().Window;
	return W ? W->GetPlace() : INDEX_NONE;
}

int32 MacroWindowPage()
{
	const TSharedPtr<SPersonalUIShortcutMacroWindow>& W = PersonalUIShortcutMacroData::MacroState().Window;
	return W ? W->GetSlotPage() : INDEX_NONE;
}

TSharedPtr<SWidget> MacroWindow()
{
	return PersonalUIShortcutMacroData::MacroState().Window;
}

bool TextFieldHasKeyboard()
{
	const PersonalUIShortcutMacroData::FMacroState& S = PersonalUIShortcutMacroData::MacroState();
	const TSharedPtr<SWidget> Focus = S.TestFocus ? S.TestFocus() : FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetKeyboardFocusedWidget() : nullptr;
	// As ACEInputBindings::IsTextEntryFocused: an editable text, shown and enabled all the way up.
	if (!Focus || !Focus->GetTypeAsString().Contains(TEXT("EditableText")))
	{
		return false;
	}
	for (TSharedPtr<SWidget> At = Focus; At; At = At->GetParentWidget())
	{
		if (!At->GetVisibility().IsVisible() || !At->IsEnabled())
		{
			return false;
		}
	}
	return true;
}

void SetKeyboardFocusForTests(TFunction<TSharedPtr<SWidget>()> Focus)
{
	PersonalUIShortcutMacroData::MacroState().TestFocus = MoveTemp(Focus);
}
}
