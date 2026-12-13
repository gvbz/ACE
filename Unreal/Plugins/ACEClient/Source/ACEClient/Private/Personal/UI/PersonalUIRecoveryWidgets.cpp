// New interface, automation build C: a recovery function's Function Options (PersonalUIRecoveryWidgets.h).
#include "Personal/UI/PersonalUIRecoveryWidgets.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIItemList.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIRecovery.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIRecoveryWidgetsData
{
	/** The value color (the stat values' green, rgb(121, 210, 121)): a slider's value and On. */
	FLinearColor ValueGreen()
	{
		return FLinearColor::FromSRGBColor(FColor(121, 210, 121));
	}

	TSharedRef<SWidget> TextAt(TAttribute<FText> Text, const PersonalUIFonts::FSpec& Spec, const FLinearColor& Color, int32 BoxH, int32 Step, EHorizontalAlignment Align = HAlign_Left)
	{
		const FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(FSlateColor(Color))
			];
	}
}

FIntRect SPersonalUIRecoveryOptions::RectCss(float X, float Y, float W, float H) const
{
	return FIntRect(PersonalUISizes::CssPx(X, Step), PersonalUISizes::CssPx(Y, Step), PersonalUISizes::CssPx(X + W, Step), PersonalUISizes::CssPx(Y + H, Step));
}

void SPersonalUIRecoveryOptions::Place(const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R)
{
	Canvas->Add(Widget, R);
	Placed.Add(Name, R);
}

int32* SPersonalUIRecoveryOptions::ThresholdOf(const FString& Label)
{
	using namespace PersonalUIRecoveryLayout;
	return Label == CombatLabel ? &Options.Combat : Label == NonCombatLabel ? &Options.NonCombat : Label == EmergencyLabel ? &Options.Emergency : nullptr;
}

void SPersonalUIRecoveryOptions::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIRecoveryLayout;
	using namespace PersonalUIRecoveryWidgetsData;
	using PersonalUIRecovery::EList;
	Vital = InArgs._Vital;
	Options = InArgs._Options;
	PersonalUIRecovery::Normalize(Options, Vital);
	ItemsAtStart = InArgs._Items;
	OnChanged = InArgs._OnChanged;
	Step = PersonalUIScale::Step();
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(FIntPoint(PersonalUISizes::CssPx(WidthCss, Step), PersonalUISizes::CssPx(HeightCss, Step)));
	const TWeakPtr<SPersonalUIRecoveryOptions> Weak = SharedThis(this);
	const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
	PersonalUIFonts::FSpec Bold = Body;
	Bold.bBold = true;
	// One row of sliders: the label, the track under it, the value in green at the track's right.
	TArray<const TCHAR*> SliderLabels = {CombatLabel, NonCombatLabel};
	if (PersonalUIRecovery::HasEmergency(Vital))
	{
		SliderLabels.Add(EmergencyLabel);
	}
	for (int32 I = 0; I < SliderLabels.Num(); ++I)
	{
		const FString Label = SliderLabels[I];
		const bool bEmergency = Label == EmergencyLabel;
		const float X = SliderPitch * I;
		const FIntRect LabelR = RectCss(X, 0.f, SliderWidth, 21.f);
		Place(TEXT("label ") + Label, TextAt(FText::FromString(Label), Body, PersonalUIText::Ink(), LabelR.Height(), Step), LabelR);
		const int32* Value = ThresholdOf(Label);
		TSharedRef<SPersonalUISlider> Slider = SNew(SPersonalUISlider).WidthCss(int32(TrackWidth))
			.MinValue(float(bEmergency ? PersonalUIRecovery::EmergencyMin : PersonalUIRecovery::ThresholdMin)).MaxValue(float(PersonalUIRecovery::ThresholdMax))
			.StepSize(float(PersonalUIRecovery::ThresholdStep)).Value(float(Value ? *Value : 0))
			.OnValueChanged(FOnPersonalUIValue::CreateLambda([Weak, Label](float V) { if (const TSharedPtr<SPersonalUIRecoveryOptions> O = Weak.Pin()) O->SetThreshold(Label, V); }));
		Sliders.Add(Label, Slider);
		Place(TEXT("slider ") + Label, Slider, RectCss(X, TrackY, TrackWidth, 22.f));
		const FIntRect ValueR = RectCss(X + TrackWidth, TrackY, SliderWidth - TrackWidth, 22.f);
		Place(TEXT("value ") + Label, TextAt(TAttribute<FText>::CreateLambda([Weak, Label]
		{
			const TSharedPtr<SPersonalUIRecoveryOptions> O = Weak.Pin();
			const int32* V = O ? O->ThresholdOf(Label) : nullptr;
			return FText::FromString(V ? FString::Printf(TEXT("%d%%"), *V) : FString());
		}), Bold, ValueGreen(), ValueR.Height(), Step, HAlign_Right), ValueR);
	}
	// Recovery Priority, and on Health Recovery Normal and Emergency beside it.
	{
		const FIntRect R = RectCss(0.f, PriorityY, RadiosX, 21.f);
		Place(TEXT("label Recovery Priority"), TextAt(FText::FromString(PriorityLabel), Body, PersonalUIText::Ink(), R.Height(), Step), R);
	}
	if (PersonalUIRecovery::HasEmergency(Vital))
	{
		float X = RadiosX;
		for (const EList List : {EList::Normal, EList::Emergency})
		{
			const FString Name = PersonalUIRecovery::ListName(List);
			const float W = 20.f + 12.f + float(PersonalUIText::CssWidthPx(Name, PersonalUISizes::EText::Body, 100));
			SAssignNew(Radios[int32(List)], SPersonalUICheck).Kind(EPersonalUICheckKind::Radio).Text(FText::FromString(Name))
				.bChecked_Lambda([Weak, List] { const TSharedPtr<SPersonalUIRecoveryOptions> O = Weak.Pin(); return O && O->GetShownList() == List; })
				.OnChanged(FOnPersonalUIBool::CreateLambda([Weak, List](bool) { if (const TSharedPtr<SPersonalUIRecoveryOptions> O = Weak.Pin()) O->ShowList(List); }));
			Place(TEXT("radio ") + Name, Radios[int32(List)].ToSharedRef(), RectCss(X, PriorityY - .5f, W, 22.f));
			X += W + RadioGap;
		}
	}
	// The list box: five rows of the standard 32, no bar (the lists have at most five methods).
	const float BoxW = WidthCss - ButtonW - ButtonGap;
	SAssignNew(RowsCanvas, SPersonalUIPxCanvas);
	RowsCanvas->SetFollowWidth(true);
	SAssignNew(Box, SPersonalUIScrollBox).WidthCss(int32(BoxW)).HeightCss(int32(BoxH)).StepCss(int32(RowCss))[RowsCanvas.ToSharedRef()];
	const FIntRect BoxR = RectCss(0.f, BoxY, BoxW, BoxH);
	Box->SetViewHeightPx(BoxR.Height());
	Place(TEXT("priority box"), Box.ToSharedRef(), BoxR);
	BuildRows();
	// Move Up, Move Down, Turn On or Off, one under the other at the box's right, 8 apart.
	const TCHAR* Labels[3] = {MoveUpButton, MoveDownButton, ToggleButton};
	for (int32 I = 0; I < 3; ++I)
	{
		const FIntRect R = RectCss(WidthCss - ButtonW, BoxY + 40.f * I, ButtonW, 32.f);
		TSharedRef<SPersonalUIButton> B = SNew(SPersonalUIButton).Text(FText::FromString(Labels[I])).FixedWidthPx(R.Width())
			.IsEnabled_Lambda([Weak, I]
			{
				const TSharedPtr<SPersonalUIRecoveryOptions> O = Weak.Pin();
				return O && (I == 0 ? O->CanMoveUp() : I == 1 ? O->CanMoveDown() : O->CanToggle());
			})
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I]
			{
				if (const TSharedPtr<SPersonalUIRecoveryOptions> O = Weak.Pin())
				{
					I == 0 ? O->MoveUp() : I == 1 ? O->MoveDown() : O->Toggle();
				}
			}));
		Buttons.Add(Labels[I], B);
		Place(FString(TEXT("button ")) + Labels[I], B, FIntRect(R.Min, FIntPoint(R.Max.X, R.Min.Y + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step))));
	}
	// Recovery Items: the standard item list with these settings.
	{
		const FIntRect R = RectCss(0.f, ItemsLabelY, BoxW, 21.f);
		Place(TEXT("label Recovery Items"), TextAt(FText::FromString(ItemsLabel), Body, PersonalUIText::Ink(), R.Height(), Step), R);
	}
	const PersonalUIRecovery::EVital V = Vital;
	SAssignNew(ItemList, SPersonalUIItemList).Items(ItemsAtStart).WidthCss(int32(WidthCss)).bButtonsRight(true).bDefault(false)
		.Rule([V](const FACEWorldObject& Item) { return PersonalUIRecovery::RoleFor(Item, V) != PersonalUIRecovery::ERole::None; })
		.MakeEntry([V](const FACEWorldObject& Item) { return PersonalUIRecovery::EntryFor(Item, V); })
		.Matches([](const PersonalUIShortcuts::FListItem& E, const FACEWorldObject& Item) { return PersonalUIRecovery::EntryMatches(E, Item); })
		.IsEntryCarried([](const PersonalUIShortcuts::FListItem& E) { return PersonalUIRecovery::IsEntryCarried(E, PersonalUIShortcutBars::CurrentWorld()); })
		.EndTextOf([](const PersonalUIShortcuts::FListItem& E) { return FString(PersonalUIRecovery::RoleName(PersonalUIRecovery::ERole(E.Role))); })
		.OnChanged(FSimpleDelegate::CreateLambda([Weak] { if (const TSharedPtr<SPersonalUIRecoveryOptions> O = Weak.Pin()) O->OnChanged.ExecuteIfBound(); }));
	Place(TEXT("recovery items"), ItemList.ToSharedRef(), RectCss(0.f, ItemsY, WidthCss, PersonalUIItemList::SideHeightCss));
	ChildSlot[Canvas.ToSharedRef()];
}

const TArray<PersonalUIShortcuts::FListItem>& SPersonalUIRecoveryOptions::GetItems() const
{
	return ItemList ? ItemList->GetItems() : ItemsAtStart;
}

void SPersonalUIRecoveryOptions::BuildRows()
{
	using namespace PersonalUIRecoveryLayout;
	if (!RowsCanvas)
	{
		return;
	}
	// Built again only when a button or a radio button changes the rows (never per frame).
	RowsCanvas->Clear();
	Rows.Reset();
	const TWeakPtr<SPersonalUIRecoveryOptions> Weak = SharedThis(this);
	const int32 RowPx = PersonalUISizes::CssPx(RowCss, Step);
	const int32 ContentW = PersonalUISizes::CssPx(WidthCss - ButtonW - ButtonGap, Step) - SPersonalUIScrollbar::ThicknessPx();
	const TArray<PersonalUIRecovery::FMethodState>& List = Options.ListOf(Shown);
	for (int32 I = 0; I < List.Num(); ++I)
	{
		const PersonalUIRecovery::FMethodState M = List[I];
		TSharedRef<SPersonalUIListRow> Row = SNew(SPersonalUIListRow).Text(FText::FromString(PersonalUIRecovery::MethodName(M.Method, Vital)))
			.EndText(FText::FromString(M.bOn ? TEXT("On") : TEXT("Off")))
			.EndInk(M.bOn ? TOptional<FLinearColor>(PersonalUIRecoveryWidgetsData::ValueGreen()) : TOptional<FLinearColor>())
			.bSelected_Lambda([Weak, I] { const TSharedPtr<SPersonalUIRecoveryOptions> O = Weak.Pin(); return O && O->GetSelectedRow() == I; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I] { if (const TSharedPtr<SPersonalUIRecoveryOptions> O = Weak.Pin()) O->SelectRow(I); }));
		Rows.Add(Row);
		RowsCanvas->Add(Row, FIntRect(0, RowPx * I, ContentW, RowPx * (I + 1)));
	}
	RowsCanvas->SetSizePx(FIntPoint(ContentW, RowPx * List.Num()));
}

void SPersonalUIRecoveryOptions::ShowList(PersonalUIRecovery::EList List)
{
	if (!PersonalUIRecovery::HasEmergency(Vital))
	{
		List = PersonalUIRecovery::EList::Normal;
	}
	if (Shown == List)
	{
		return;
	}
	Shown = List;
	BuildRows();
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("recovery options: the %s list shown"), PersonalUIRecovery::ListName(List)));
}

int32 SPersonalUIRecoveryOptions::GetSelectedRow() const
{
	const int32 I = Selected[int32(Shown)];
	return Options.ListOf(Shown).IsValidIndex(I) ? I : INDEX_NONE;
}

void SPersonalUIRecoveryOptions::SelectRow(int32 Index)
{
	Selected[int32(Shown)] = Options.ListOf(Shown).IsValidIndex(Index) ? Index : INDEX_NONE;
}

bool SPersonalUIRecoveryOptions::CanMoveUp() const
{
	return PersonalUIRecovery::CanMoveUp(Options.ListOf(Shown), GetSelectedRow());
}

bool SPersonalUIRecoveryOptions::CanMoveDown() const
{
	return PersonalUIRecovery::CanMoveDown(Options.ListOf(Shown), GetSelectedRow());
}

bool SPersonalUIRecoveryOptions::CanToggle() const
{
	return GetSelectedRow() != INDEX_NONE;
}

bool SPersonalUIRecoveryOptions::MoveUp()
{
	const int32 I = GetSelectedRow();
	if (!PersonalUIRecovery::MoveUp(Options.ListOf(Shown), I))
	{
		return false;
	}
	Selected[int32(Shown)] = I - 1;
	Changed(FString::Printf(TEXT("%s moved up"), PersonalUIRecovery::MethodName(Options.ListOf(Shown)[I - 1].Method, Vital)));
	return true;
}

bool SPersonalUIRecoveryOptions::MoveDown()
{
	const int32 I = GetSelectedRow();
	if (!PersonalUIRecovery::MoveDown(Options.ListOf(Shown), I))
	{
		return false;
	}
	Selected[int32(Shown)] = I + 1;
	Changed(FString::Printf(TEXT("%s moved down"), PersonalUIRecovery::MethodName(Options.ListOf(Shown)[I + 1].Method, Vital)));
	return true;
}

bool SPersonalUIRecoveryOptions::Toggle()
{
	const int32 I = GetSelectedRow();
	if (!PersonalUIRecovery::Toggle(Options.ListOf(Shown), I))
	{
		return false;
	}
	const PersonalUIRecovery::FMethodState& M = Options.ListOf(Shown)[I];
	Changed(FString::Printf(TEXT("%s turned %s"), PersonalUIRecovery::MethodName(M.Method, Vital), M.bOn ? TEXT("on") : TEXT("off")));
	return true;
}

void SPersonalUIRecoveryOptions::SetThreshold(const FString& Label, float Value)
{
	int32* T = ThresholdOf(Label);
	if (!T || (Label == PersonalUIRecoveryLayout::EmergencyLabel && !PersonalUIRecovery::HasEmergency(Vital)))
	{
		return;
	}
	const int32 New = PersonalUIRecovery::SnapThreshold(FMath::RoundToInt(Value), Label == PersonalUIRecoveryLayout::EmergencyLabel);
	if (const TSharedPtr<SPersonalUISlider>* S = Sliders.Find(Label); S && (*S)->GetValue() != float(New))
	{
		(*S)->SetValue(float(New));
	}
	if (*T == New)
	{
		return;
	}
	*T = New;
	// The value text follows by its binding; nothing is built.
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("recovery options: %s %d%%"), *Label, New));
	OnChanged.ExecuteIfBound();
}

void SPersonalUIRecoveryOptions::Changed(const FString& What)
{
	BuildRows();
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("recovery options (%s list): %s"), PersonalUIRecovery::ListName(Shown), *What));
	OnChanged.ExecuteIfBound();
}

TSharedPtr<SPersonalUIButton> SPersonalUIRecoveryOptions::GetButton(const FString& Label) const
{
	const TSharedPtr<SPersonalUIButton>* B = Buttons.Find(Label);
	return B ? *B : nullptr;
}

TSharedPtr<SPersonalUISlider> SPersonalUIRecoveryOptions::GetSlider(const FString& Label) const
{
	const TSharedPtr<SPersonalUISlider>* S = Sliders.Find(Label);
	return S ? *S : nullptr;
}

TSharedPtr<SPersonalUICheck> SPersonalUIRecoveryOptions::GetRadio(PersonalUIRecovery::EList List) const
{
	return Radios[int32(List)];
}

TArray<FString> SPersonalUIRecoveryOptions::RowTexts() const
{
	TArray<FString> Out;
	for (const PersonalUIRecovery::FMethodState& M : Options.ListOf(Shown))
	{
		Out.Add(FString::Printf(TEXT("%s %s"), PersonalUIRecovery::MethodName(M.Method, Vital), M.bOn ? TEXT("On") : TEXT("Off")));
	}
	return Out;
}
