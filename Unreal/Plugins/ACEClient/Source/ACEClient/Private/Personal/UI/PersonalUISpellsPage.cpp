#include "Personal/UI/PersonalUISpellsPage.h"
#include "Personal/UI/PersonalUITableHead.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Framework/Application/SlateApplication.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUIScale::Units;

namespace PersonalUISpellsPageData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FLinearColor Srgb(uint32 Rgb, float Alpha = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(uint8(Rgb >> 16), uint8(Rgb >> 8), uint8(Rgb)));
		C.A = Alpha;
		return C;
	}

	/** The palette's colors on these pages. */
	FLinearColor InkValue() { return Srgb(0x79D279); }
	FLinearColor Gold400() { return Srgb(0xCAB06D); }
	FLinearColor Gold800() { return Srgb(0x613610); }
	/** The table's ground (.ac-table: stone-950, as the reference draws it). */
	FLinearColor TableGround() { return Srgb(0x070708); }

	PersonalUIFonts::FSpec Body() { return PersonalUIFonts::Body(); }
	/** The table's head: bold, the text size (15/21), 0.04em (.ac-table th). */
	PersonalUIFonts::FSpec HeadSpec()
	{
		PersonalUIFonts::FSpec S = PersonalUIFonts::Body();
		S.bBold = true;
		S.SpacingEm = 0.04f;
		return S;
	}

	FText Txt(const FString& S) { return FText::FromString(S); }

	FString& LabelsForTests()
	{
		static FString Text;
		return Text;
	}

	/** A label, or the tests' text in its place. */
	FString LabelText(const FString& S) { return LabelsForTests().IsEmpty() ? S : LabelsForTests(); }
	FText Label(const FString& S) { return Txt(LabelText(S)); }

	/** One line of text in a box BoxH pixels high, centered on its capitals (the theme's text rule), aligned as asked. */
	TSharedRef<SBox> CenteredLine(const TAttribute<FText>& Text, const FSlateFontInfo& Font, const TAttribute<FSlateColor>& Color, int32 BoxH, int32 Step,
		EHorizontalAlignment Align = HAlign_Left)
	{
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(Color)
			];
	}

	/** One line in its CSS line box (the box is the line height; the glyphs half-leaded as CSS places them). */
	TSharedRef<SBox> CssLine(const TAttribute<FText>& Text, const PersonalUIFonts::FSpec& S, const TAttribute<FSlateColor>& Color, int32 Step)
	{
		const int32 H = PersonalUIFonts::LineHeightPx(S, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top).HeightOverride(Units(H))
			.Padding(0.f, Units(PersonalUIFonts::LineTopPx(H, S, Step)), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(PersonalUIFonts::Font(S)).ColorAndOpacity(Color)
			];
	}

	/** A text broken into lines at spaces, as the browser wraps a paragraph WidthPx wide (CSS widths). */
	TArray<FString> WrapLines(const FString& Text, const PersonalUIFonts::FSpec& S, int32 WidthPx, int32 Step)
	{
		TArray<FString> Lines;
		TArray<FString> Paragraphs;
		Text.ParseIntoArray(Paragraphs, TEXT("\n"), false);
		for (const FString& Paragraph : Paragraphs)
		{
			TArray<FString> Words;
			Paragraph.ParseIntoArray(Words, TEXT(" "), true);
			FString Line;
			for (const FString& Word : Words)
			{
				const FString Candidate = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
				if (!Line.IsEmpty() && PersonalUIFonts::WidthPx(Candidate, S, Step) > WidthPx)
				{
					Lines.Add(Line);
					Line = Word;
				}
				else
				{
					Line = Candidate;
				}
			}
			Lines.Add(Line);
		}
		return Lines;
	}

	/** A drawing over the widget's area (no hit test). */
	class SPainted : public SLeafWidget
	{
	public:
		using FPaint = TFunction<void(FSlateWindowElementList&, int32, const FGeometry&, FIntPoint)>;
		SLATE_BEGIN_ARGS(SPainted) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_END_ARGS()
		void Construct(const FArguments&, FPaint InPaint) { Paint = MoveTemp(InPaint); }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer,
			const FWidgetStyle&, bool) const override
		{
			if (Paint)
			{
				Paint(Out, Layer, G, PersonalUIPaint::SizePx(G));
			}
			return Layer + 2;
		}
	private:
		FPaint Paint;
	};


	/**
	 * Automation build 2 (2026-12-05): the Components page's toggle, Automatically Buy Spell Components: the palette's toggle piece
	 * for its state and look (hover, held), acting on release over it. The state is kept per character (PersonalUIAuto) and read
	 * when the piece is made, when it is clicked and twice a second, not on every frame.
	 */
	class SBuyToggle : public SPersonalUIPressable
	{
	public:
		SLATE_BEGIN_ARGS(SBuyToggle) {}
		SLATE_END_ARGS()
		void Construct(const FArguments&)
		{
			bOn = PersonalUIAuto::IsOn(PersonalUIBackpack::EAuto::BuyComponents);
			OnAct = FSimpleDelegate::CreateLambda([this]
			{
				PersonalUIAuto::SetOn(PersonalUIBackpack::EAuto::BuyComponents, !PersonalUIAuto::IsOn(PersonalUIBackpack::EAuto::BuyComponents));
				bOn = PersonalUIAuto::IsOn(PersonalUIBackpack::EAuto::BuyComponents);
			});
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual void Tick(const FGeometry& G, const double Now, const float Delta) override
		{
			SPersonalUIPressable::Tick(G, Now, Delta);
			if (Now >= NextRead)
			{
				NextRead = Now + 0.5;
				bOn = PersonalUIAuto::IsOn(PersonalUIBackpack::EAuto::BuyComponents);
			}
		}
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer,
			const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			PersonalUIControlsData::PaintImage(Out, Layer, G, SPersonalUICheck::PieceName(EPersonalUICheckKind::Toggle, bOn, GetLook(), true), 0, 0, Size.X, Size.Y);
			return Layer + 2;
		}

	private:
		bool bOn = false;
		double NextRead = 0.0;
	};

	void PaintBrush(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FSlateBrush* Brush, int32 X, int32 Y, int32 W, int32 H)
	{
		if (Brush)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), float(W), float(H)), Brush, ESlateDrawEffect::None, Brush->GetTint(FWidgetStyle()));
		}
	}
}

// The helpers above are used inside each function (a file-wide using would reach the files a unity build puts after this one).

// ---------------------------------------------------------------------------------------------------------------------------
// A spell's row

void SPersonalUISpellRow::Construct(const FArguments& InArgs)
{
	using namespace PersonalUISpellsPageData;
	OnDoubleClicked = InArgs._OnDoubleClicked;
	OnRightClicked = InArgs._OnRightClicked;
	OnDragBegun = InArgs._OnDragBegun;
	// .ac-row with the spell's icon (28 css px) before the name (MenuSpells).
	SPersonalUIListRow::Construct(SPersonalUIListRow::FArguments()
		.Text(InArgs._Text)
		.IconCss(28)
		.Icon(InArgs._Icon)
		.bSelected(InArgs._bSelected)
		.OnClicked(InArgs._OnClicked));
}

FReply SPersonalUISpellRow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUISpellsPageData;
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		bRightDown = true;
		return FReply::Handled();
	}
	const FReply Reply = SPersonalUIListRow::OnMouseButtonDown(MyGeometry, MouseEvent);
	bDragging = false;
	PressAbs = MouseEvent.GetScreenSpacePosition();
	return Reply;
}

FReply SPersonalUISpellRow::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUISpellsPageData;
	// The second press of a double click puts the spell on the Action Deck; it starts no press (the first click selected it).
	if (OnDoubleClicked.IsBound() && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		OnDoubleClicked.Execute();
		return FReply::Handled();
	}
	return SPersonalUIListRow::OnMouseButtonDoubleClick(MyGeometry, MouseEvent);
}

FReply SPersonalUISpellRow::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUISpellsPageData;
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		const bool bWasDown = bRightDown;
		bRightDown = false;
		if (bWasDown && MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
		{
			OnRightClicked.ExecuteIfBound(MouseEvent.GetScreenSpacePosition());
		}
		return FReply::Handled();
	}
	return SPersonalUIListRow::OnMouseButtonUp(MyGeometry, MouseEvent);
}

FReply SPersonalUISpellRow::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUISpellsPageData;
	FReply Reply = SPersonalUIListRow::OnMouseMove(MyGeometry, MouseEvent);
	if (GetPress().IsHeld() && !bDragging && FVector2D::Distance(MouseEvent.GetScreenSpacePosition(), PressAbs) > SPersonalUIItemSlot::DragThresholdPx())
	{
		// The press becomes a drag of the spell (as an item slot's): it will not select on release.
		bDragging = true;
		CancelPress();
		OnDragBegun.ExecuteIfBound(MouseEvent.GetScreenSpacePosition());
		if (HasMouseCapture())
		{
			Reply = FReply::Handled().ReleaseMouseCapture();
		}
	}
	return Reply;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The page

void SPersonalUISpellsPage::Construct(const FArguments& InArgs)
{
	using namespace PersonalUISpellsPageData;
	WindowId = InArgs._WindowId;
	Page = InArgs._Page;
	SetVisibility(EVisibility::SelfHitTestInvisible);
	Shown = PersonalUISpells::Current();
	Build();
}

FIntRect SPersonalUISpellsPage::RectCss(float X, float Y, float W, float H) const
{
	using namespace PersonalUISpellsPageData;
	// Each edge rounded from its own css place, as the browser places them.
	return FIntRect(Css(X, Step), Css(Y, Step), Css(X + W, Step), Css(Y + H, Step));
}

void SPersonalUISpellsPage::Build()
{
	using namespace PersonalUISpellsPageData;
	Step = PersonalUIScale::Step();
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Spells"));
	const FIntPoint SizePx(Css(PersonalUIMenu::InsideWidthCss, Step), Css(PersonalUIMenu::InsideHeightCss, Step) - PersonalUIMenu::RowsPx(Section, Step));
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(SizePx);
	PageHeightCss = float(PersonalUIMenu::InsideHeightCss) - float(PersonalUIMenu::RowsPx(Section, Step)) * 100.f / float(Step);
	Area = FPersonalUIPageArea::ForSection(Section, Step);
	RightHeading.Reset();
	ScrollBox.Reset();
	Headings.Reset();
	HeadingTexts.Reset();
	BuiltSpells.Reset();
	BuiltInsetSpell = -1;
	BuiltTable.Reset();
	if (Page == EPersonalUISpellsPage::Spellbook)
	{
		BuildSpellbook();
	}
	else
	{
		BuildComponents();
	}
	ChildSlot
	[
		SAssignNew(MenuAnchor, SPersonalUIPopupAnchor)
		[
			Canvas.ToSharedRef()
		]
	];
}

void SPersonalUISpellsPage::Show(const FPersonalUISpellsSnapshot& Snapshot)
{
	using namespace PersonalUISpellsPageData;
	Shown = Snapshot;
	if (Page == EPersonalUISpellsPage::Spellbook)
	{
		TArray<FPersonalUISpell> Now;
		for (const FPersonalUISpell& Spell : Shown.Spells)
		{
			if (PersonalUISpellsModel::Passes(Spell, Shown.Filters, Shown.KindFilters))
			{
				Now.Add(Spell);
			}
		}
		if (Now != BuiltSpells)
		{
			BuildSpellList();
		}
		if (GetSelectedSpell() != BuiltInsetSpell || !(PersonalUISpells::Details(GetSelectedSpell()) == ShownDetails))
		{
			BuildInset();
		}
	}
	else
	{
		if (TableShape(Shown) != BuiltTable)
		{
			BuildComponentTable();
		}
		// A Keep field follows the server's value while it is not being edited.
		for (const TPair<int32, TSharedPtr<SPersonalUITextInput>>& Each : KeepFields)
		{
			const FPersonalUIComponent* C = Shown.FindComponent(Each.Key);
			if (C && Each.Value && !Each.Value->IsEditing() && Each.Value->GetText().ToString() != PersonalUISpellsModel::KeepText(C->Keep))
			{
				Each.Value->SetText(Txt(PersonalUISpellsModel::KeepText(C->Keep)));
			}
		}
	}
}

void SPersonalUISpellsPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace PersonalUISpellsPageData;
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (Step != PersonalUIScale::Step())
	{
		Build();
	}
	if (Page == EPersonalUISpellsPage::Components)
	{
		TickToggleTip(InCurrentTime);
	}
	// Stage E2 1b: a learned spell waiting for this window's list; the box follows a selection made from outside.
	if (Page == EPersonalUISpellsPage::Spellbook)
	{
		SyncSelection();
		if (const int32 Spell = PersonalUISpells::TakeReveal(WindowId))
		{
			RevealSpell(Spell);
		}
		// Plan 56 (Hover Descriptions): the pointer resting on a spell's row shows that spell's card (the rows have no tooltip of their own).
		// The row is looked for when the pointer has moved or the list has changed or scrolled, not at each tick.
		const uint32 Revision = HashCombine(RowsRevision, GetTypeHash(ScrollBox ? FMath::RoundToInt(ScrollBox->GetOffsetPx()) : 0));
		const FVector2D Pointer = FSlateApplication::IsInitialized() ? FVector2D(FSlateApplication::Get().GetCursorPos()) : FVector2D::ZeroVector;
		const int32 Over = RowUnder.Get(Pointer, Revision, [this]
		{
			if (ScrollBox && ScrollBox->IsHovered())
			{
				for (int32 I = 0; I < SpellRows.Num() && I < RowIds.Num(); ++I)
				{
					if (SpellRows[I] && SpellRows[I]->IsHovered())
					{
						return RowIds[I];
					}
				}
			}
			return 0;
		});
		RowRest.Tick(MenuAnchor, Over, InCurrentTime);
	}
}

void SPersonalUISpellsPage::SyncSelection()
{
	if (Page == EPersonalUISpellsPage::Spellbook && Canvas && GetSelectedSpell() != BuiltInsetSpell)
	{
		BuildInset();
	}
}

void SPersonalUISpellsPage::RevealSpell(int32 SpellId)
{
	using namespace PersonalUISpellsPageData;
	const int32 I = RowIds.IndexOfByKey(SpellId);
	if (I == INDEX_NONE || !ScrollBox)
	{
		return;
	}
	const float Top = float(Css(32.f * I, Step)), Bottom = float(Css(32.f * (I + 1), Step));
	const float Offset = ScrollBox->GetOffsetPx(), View = float(ScrollBox->ViewPx());
	if (Top < Offset)
	{
		ScrollBox->SetOffsetPx(Top);
	}
	else if (Bottom > Offset + View)
	{
		ScrollBox->SetOffsetPx(Bottom - View);
	}
}

// --- Spellbook -------------------------------------------------------------------------------------------------------------

void SPersonalUISpellsPage::BuildSpellbook()
{
	using namespace PersonalUISpellsPageData;
	// MenuSpells: two equal columns with a 24 gap (.ac-panel__body, 16 in; 408 css px at the card's size). Left: the heading, 8,
	// the list down to the bottom line. Right: Schools, 12, two columns of check boxes (padding 0 12, gaps 8 and 16), 20, Levels,
	// 12, four columns, 20, Spell Description, 12, the box down to the bottom line.
	const float W = HalfW(), X = RightX(), Inner = W - 24.f;
	auto AddHeading = [this, W](const TCHAR* Text, float HX, float Y)
	{
		TSharedRef<SPersonalUIHeading> H = SNew(SPersonalUIHeading).Text(Txt(Text)).WidthCss(FMath::RoundToInt(W));
		Headings.Add(H);
		HeadingTexts.Add(Text);
		Canvas->Add(H, RectCss(HX, Y, W, 20.f));
	};
	AddHeading(TEXT("Spells"), 16.f, 16.f);
	AddHeading(TEXT("Schools"), X, 16.f);
	// 2026-11-27: a check box row is the text's line (21 css px), 8 between rows.
	const float CheckH = float(PersonalUISizes::TextLineCss), CheckStep = CheckH + 8.f;
	const float LevelsTop = 48.f + 2.f * CheckStep + CheckH + 20.f;
	const float DescriptionTop = LevelsTop + 32.f + CheckStep + CheckH + 20.f;
	// A check box row: its top where the card puts it, as high as the label's line in whole pixels, so the label's line box is the
	// row at every step (rounding the row's two edges made it a pixel shorter than the line at 160%).
	auto CheckRect = [this](float X, float Y, float W)
	{
		const FIntRect R = RectCss(X, Y, W, float(PersonalUISizes::TextLineCss));
		return FIntRect(R.Min.X, R.Min.Y, R.Max.X, R.Min.Y + PersonalUIFonts::LineHeightPx(Body(), Step));
	};
	AddHeading(TEXT("Levels"), X, LevelsTop);
	AddHeading(TEXT("Spell Description"), X, DescriptionTop);
	// The check boxes' columns: two with a 16 gap, four with 16 gaps, across the column less its 12 css px at each side.
	const float LevelW = (Inner - 3.f * 16.f) / 4.f;
	// Plan 46: a box on the Levels grid is at least as wide as its label needs (Creature and Beneficial run past the column, as the
	// mock-up draws them), so no label is cut.
	const auto RoomCss = [this, LevelW](const FString& Text)
	{
		const float Need = float(PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step) + PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step)
			+ PersonalUIFonts::WidthPx(Text, PersonalUIFonts::Body(), Step) + 2) * 100.f / float(Step);
		return FMath::Max(LevelW, Need);
	};

	SchoolChecks.Reset();
	const TWeakPtr<SPersonalUISpellsPage> Weak = SharedThis(this);
	const TArray<int32>& Schools = PersonalUISpellsModel::SchoolsInPageOrder();
	for (int32 I = 0; I < Schools.Num(); ++I)
	{
		const int32 School = Schools[I];
		TSharedRef<SPersonalUICheck> Check = SNew(SPersonalUICheck).Text(Label(PersonalUISpellsModel::SchoolLabel(School)))
			.bChecked_Lambda([Weak, School] { const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin(); return P && PersonalUISpellsModel::IsSchoolOn(P->Shown.Filters, School); })
			.OnChanged(FOnPersonalUIBool::CreateLambda([School](bool bOn) { PersonalUISpells::SetSchool(School, bOn, TEXT("click")); }));
		SchoolChecks.Add(Check);
		// Long check fixes (plan 46): on the Levels grid's first two columns (Item and War on the second).
		Canvas->Add(Check, CheckRect(X + 12.f + float(I % 2) * (LevelW + 16.f), 48.f + float(I / 2) * CheckStep, RoomCss(PersonalUISpellsModel::SchoolLabel(School))));
	}
	// Plan 46: Self and Other on the third column, Harmful and Beneficial on the fourth.
	KindChecks.Reset();
	const TArray<uint8>& Kinds = PersonalUISpellsModel::KindsInPageOrder();
	for (int32 I = 0; I < Kinds.Num(); ++I)
	{
		const uint8 Kind = Kinds[I];
		TSharedRef<SPersonalUICheck> Check = SNew(SPersonalUICheck).Text(Label(PersonalUISpellsModel::KindLabel(Kind)))
			.bChecked_Lambda([Weak, Kind] { const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin(); return P && (P->Shown.KindFilters & Kind) != 0; })
			.OnChanged(FOnPersonalUIBool::CreateLambda([Kind](bool bOn) { PersonalUISpells::SetKind(Kind, bOn, TEXT("click")); }));
		KindChecks.Add(Check);
		Canvas->Add(Check, CheckRect(X + 12.f + float(2 + I / 2) * (LevelW + 16.f), 48.f + float(I % 2) * CheckStep, RoomCss(PersonalUISpellsModel::KindLabel(Kind))));
	}
	LevelChecks.Reset();
	for (int32 Level = 1; Level <= 8; ++Level)
	{
		TSharedRef<SPersonalUICheck> Check = SNew(SPersonalUICheck).Text(Label(FString::FromInt(Level)))
			.bChecked_Lambda([Weak, Level] { const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin(); return P && PersonalUISpellsModel::IsLevelOn(P->Shown.Filters, Level); })
			.OnChanged(FOnPersonalUIBool::CreateLambda([Level](bool bOn) { PersonalUISpells::SetLevel(Level, bOn, TEXT("click")); }));
		LevelChecks.Add(Check);
		const int32 I = Level - 1;
		Canvas->Add(Check, CheckRect(X + 12.f + float(I % 4) * (LevelW + 16.f), LevelsTop + 32.f + float(I / 4) * CheckStep, LevelW));
	}
	BuildSpellList();
	BuildInset();
}

void SPersonalUISpellsPage::BuildSpellList()
{
	using namespace PersonalUISpellsPageData;
	const TSharedPtr<SPersonalUIScrollBox> Old = ScrollBox;
	const float OldOffset = Old ? Old->GetOffsetPx() : 0.f;
	if (Old)
	{
		Canvas->RemoveAll({Old});
	}
	SpellRows.Reset();
	RowIds.Reset();
	++RowsRevision;
	BuiltSpells.Reset();
	for (const FPersonalUISpell& Spell : Shown.Spells)
	{
		if (PersonalUISpellsModel::Passes(Spell, Shown.Filters, Shown.KindFilters))
		{
			BuiltSpells.Add(Spell);
		}
	}
	// The scroll box: the left column at 16,44 down to the bottom line (408 by 554 css px at the card's size); rows of 32, as wide
	// as the box less the bar (the bar only while there is something to scroll; the rows follow the box's width without it).
	const FIntRect BoxRect = RectCss(16.f, 44.f, HalfW(), Area.FillTo(44.f));
	const int32 ContentW = BoxRect.Width() - SPersonalUIScrollbar::ThicknessPx();
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	Content->SetFollowWidth(true);
	const TWeakPtr<SPersonalUISpellsPage> Weak = SharedThis(this);
	for (int32 I = 0; I < BuiltSpells.Num(); ++I)
	{
		const int32 Id = BuiltSpells[I].Id;
		TSharedRef<SPersonalUISpellRow> Row = SNew(SPersonalUISpellRow)
			.Text(Txt(BuiltSpells[I].Name))
			.Icon_Lambda([Id] { return PersonalUISpells::SpellIcon(Id); })
			.bSelected_Lambda([Weak, Id] { const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin(); return P && P->GetSelectedSpell() == Id; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, Id] { if (const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin()) P->SelectSpell(Id); }))
			.OnDoubleClicked(FSimpleDelegate::CreateLambda([Weak, Id]
			{
				if (const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin())
				{
					P->SelectSpell(Id);
				}
				PersonalUISpells::AddToDeck(Id, TEXT("double click"));
			}))
			.OnRightClicked(FOnPersonalUIPoint::CreateLambda([Weak, Id](FVector2D At) { if (const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin()) P->OpenSpellMenu(Id, At); }))
			.OnDragBegun(FOnPersonalUIPoint::CreateLambda([Id](FVector2D At) { PersonalUISpells::BeginDrag(Id, At); }));
		SpellRows.Add(Row);
		RowIds.Add(Id);
		Content->Add(Row, FIntRect(0, Css(32.f * I, Step), ContentW, Css(32.f * (I + 1), Step)));
		++RowsBuilt;
	}
	Content->SetSizePx(FIntPoint(ContentW, Css(32.f * BuiltSpells.Num(), Step)));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(HalfW())).HeightCss(FMath::RoundToInt(Area.FillTo(44.f))).StepCss(32)[Content];
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	ScrollBox->SetOffsetPx(OldOffset);
	Canvas->Add(ScrollBox.ToSharedRef(), BoxRect);
	// The first spell shown is selected when the page opens (and when the selected one is no longer shown); none with an empty
	// list. Kept while the window stays open.
	const int32 Stored = PersonalUISpells::SelectedSpell(WindowId);
	if (!RowIds.Contains(Stored))
	{
		PersonalUISpells::SetSelectedSpell(WindowId, RowIds.Num() ? RowIds[0] : 0);
	}
}

int32 SPersonalUISpellsPage::GetSelectedSpell() const
{
	using namespace PersonalUISpellsPageData;
	const int32 Stored = PersonalUISpells::SelectedSpell(WindowId);
	if (Stored != 0 && RowIds.Contains(Stored))
	{
		return Stored;
	}
	return RowIds.Num() ? RowIds[0] : 0;
}

TSharedPtr<SPersonalUISpellRow> SPersonalUISpellsPage::GetSpellRow(int32 SpellId) const
{
	using namespace PersonalUISpellsPageData;
	const int32 I = RowIds.IndexOfByKey(SpellId);
	return SpellRows.IsValidIndex(I) ? SpellRows[I] : nullptr;
}

void SPersonalUISpellsPage::SelectSpell(int32 SpellId)
{
	using namespace PersonalUISpellsPageData;
	PersonalUISpells::SetSelectedSpell(WindowId, SpellId);
	if (GetSelectedSpell() != BuiltInsetSpell)
	{
		BuildInset();
	}
}

void SPersonalUISpellsPage::BuildInset()
{
	using namespace PersonalUISpellsPageData;
	if (Canvas)
	{
		Canvas->RemoveAll(InsetPieces);
	}
	InsetPieces.Reset();
	InsetRows.Reset();
	Inset.Reset();
	InsetIcon.Reset();
	InsetName.Reset();
	DescriptionBox.Reset();
	IngredientsBox.Reset();
	DescriptionScroll.Reset();
	const int32 SpellId = GetSelectedSpell();
	BuiltInsetSpell = SpellId;
	ShownDetails = SpellId != 0 ? PersonalUISpells::Details(SpellId) : FPersonalUISpellDetails();
	const FPersonalUISpell* Spell = Shown.FindSpell(SpellId);
	// .ac-inset (padding 10 12, gaps 8): the icon and the name (32 high), the five rows (28 each since 2026-11-27), the
	// description, the ingredients (21 css px lines). 2026-11-28 (gvbz): the box runs from under its heading to the bottom line at
	// every text length; all of it scrolls inside the box (a bare scroll box over the inset: the wheel, and the bar at its right
	// only when the text is longer than the box). With no spell shown it is empty.
	const float CheckStep = float(PersonalUISizes::TextLineCss) + 8.f;
	const float X = RightX(), Top = 48.f + 2.f * CheckStep + 2.f * (float(PersonalUISizes::TextLineCss) + 20.f) + 32.f + CheckStep + 20.f + 12.f;
	const float BoxW = HalfW(), BoxH = Area.FillTo(Top);
	const float RowH = float(PersonalUISizes::ValueRowCss), LineCss = float(PersonalUISizes::TextLineCss);
	const PersonalUIFonts::FSpec Spec = Body();
	const FIntRect InsetRect = RectCss(X, Top, BoxW, BoxH);
	Inset = SNew(SPainted, [](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		PersonalUIControlsData::PaintBox(Out, Layer, G, TEXT("inset"), 0, 0, Size.X, Size.Y);
	});
	Canvas->Add(Inset.ToSharedRef(), InsetRect);
	InsetPieces.Add(Inset);
	if (!Spell)
	{
		return;
	}
	// The text's lines at the inside's width (the box less 12 css px at each side); when they do not fit, again at that width less
	// the bar, which then takes its room at the box's right.
	const float BarCss = float(SPersonalUIScrollbar::ThicknessPx()) * 100.f / float(Step);
	TArray<FString> DescLines, IngLines;
	auto Wrap = [&](float InnerCss)
	{
		const int32 WrapPx = Css(InnerCss, Step);
		DescLines = !ShownDetails.Description.IsEmpty() ? WrapLines(ShownDetails.Description, Spec, WrapPx, Step) : TArray<FString>();
		IngLines = !ShownDetails.Ingredients.IsEmpty() ? WrapLines(ShownDetails.Ingredients, Spec, WrapPx, Step) : TArray<FString>();
		float H = 10.f + 32.f + 8.f + 5.f * RowH + 10.f;
		H += DescLines.Num() ? 8.f + LineCss * DescLines.Num() : 0.f;
		H += IngLines.Num() ? 8.f + LineCss * IngLines.Num() : 0.f;
		return H;
	};
	float Inner = BoxW - 24.f;
	float ContentHCss = Wrap(Inner);
	const bool bBar = Css(Top + ContentHCss, Step) - Css(Top, Step) > InsetRect.Height();
	if (bBar)
	{
		Inner = BoxW - 24.f - BarCss;
		ContentHCss = Wrap(Inner);
	}
	// The content: laid out in the page's css places, moved to the inset's top left.
	const FIntPoint Origin = InsetRect.Min;
	auto Local = [this, Origin](float RX, float RY, float RW, float RH)
	{
		const FIntRect R = RectCss(RX, RY, RW, RH);
		return FIntRect(R.Min - Origin, R.Max - Origin);
	};
	const int32 ContentW = InsetRect.Width() - (bBar ? SPersonalUIScrollbar::ThicknessPx() : 0);
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	const int32 Id = SpellId;
	InsetIcon = SNew(SBox).Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SImage).Image_Lambda([Id] { return PersonalUISpells::SpellIcon(Id); })
		];
	Content->Add(InsetIcon.ToSharedRef(), Local(X + 12.f, Top + 10.f, 32.f, 32.f));
	// The name (.ac-gold, the page's text), centered on the icon's row, 10 css px after it.
	const FIntRect NameRect = Local(X + 12.f + 32.f + 10.f, Top + 10.f, Inner - 42.f, 32.f);
	InsetName = CenteredLine(Txt(Spell->Name), PersonalUIFonts::Font(Spec), FSlateColor(PersonalUIText::Gold100()), NameRect.Height(), Step);
	Content->Add(InsetName.ToSharedRef(), NameRect);
	// The five rows (.ac-stat, padding 0: label left, the value bold green at the right; every second one banded).
	const FPersonalUISpellDetails D = ShownDetails;
	auto Or = [](const FString& Value) { return Value.IsEmpty() ? PersonalUISpellsModel::Dash() : Value; };
	const TPair<const TCHAR*, FString> Rows[] = {
		{TEXT("School"), Or(D.School)},
		{TEXT("Difficulty"), Or(D.Difficulty)},
		{TEXT("Base Mana"), Or(D.BaseMana)},
		{TEXT("Range"), Or(D.Range)},
		{TEXT("Base Duration"), Or(D.Duration)},
	};
	for (int32 I = 0; I < 5; ++I)
	{
		TSharedRef<SPersonalUICharacterRow> Row = SNew(SPersonalUICharacterRow).PadCss(0).bBand(I % 2 == 0)
			.Label(Txt(Rows[I].Key)).Value(Txt(Rows[I].Value)).Visibility(EVisibility::HitTestInvisible);
		InsetRows.Add(Row);
		Content->Add(Row, Local(X + 12.f, Top + 50.f + RowH * I, Inner, RowH));
	}
	float Y = Top + 50.f + 5.f * RowH;
	auto AddParagraph = [&](const TArray<FString>& Lines, const FLinearColor& Color, TSharedPtr<SWidget>& OutBox)
	{
		if (Lines.Num() == 0)
		{
			return;
		}
		Y += 8.f;
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible);
		for (const FString& Line : Lines)
		{
			Box->AddSlot().AutoHeight()[CssLine(Txt(Line), Spec, FSlateColor(Color), Step)];
		}
		OutBox = Box;
		Content->Add(Box, Local(X + 12.f, Y, Inner, LineCss * Lines.Num()));
		Y += LineCss * Lines.Num();
	};
	AddParagraph(DescLines, PersonalUIText::Ink(), DescriptionBox);
	AddParagraph(IngLines, PersonalUIText::InkMuted(), IngredientsBox);
	// The content ends 10 css px under the last line (the inset's padding), so the last line is reached by scrolling.
	Content->SetSizePx(FIntPoint(ContentW, Css(Top + ContentHCss, Step) - Origin.Y));
	SAssignNew(DescriptionScroll, SPersonalUIScrollBox).bBare(true).WidthCss(FMath::RoundToInt(BoxW)).HeightCss(FMath::RoundToInt(BoxH)).StepCss(int32(LineCss))[Content];
	DescriptionScroll->SetViewHeightPx(InsetRect.Height());
	Canvas->Add(DescriptionScroll.ToSharedRef(), InsetRect);
	InsetPieces.Add(DescriptionScroll);
}

TSharedPtr<SPersonalUIMenu> SPersonalUISpellsPage::GetMenu() const
{
	using namespace PersonalUISpellsPageData;
	const TSharedPtr<SPersonalUIMenu> Now = Menu.Pin();
	return Now && MenuAnchor && MenuAnchor->IsMenuOpen() && MenuAnchor->GetPopup() == Now ? Now : nullptr;
}

void SPersonalUISpellsPage::OpenSpellMenu(int32 SpellId, FVector2D At)
{
	using namespace PersonalUISpellsPageData;
	if (!MenuAnchor || !RowIds.Contains(SpellId))
	{
		return;
	}
	SelectSpell(SpellId);
	// 2026-11-30 (gvbz, audit): Add to Shortcut Menu, Remove from Spellbook. Automation build 3 second changes (gvbz, 2026-12-05):
	// Examine first: the spell's examine window, as a right click on an object in the world opens its own.
	const TArray<FString> Texts = PersonalUISpells::MenuRowTexts();
	FPersonalUIMenuItem Examine;
	Examine.Text = Texts[0];
	Examine.OnPicked = FSimpleDelegate::CreateLambda([SpellId] { PersonalUISpells::ExamineSpell(SpellId, TEXT("the Spellbook's menu")); });
	FPersonalUIMenuItem Add;
	Add.Text = Texts[1];
	Add.OnPicked = FSimpleDelegate::CreateLambda([SpellId] { PersonalUISpells::AddToDeck(SpellId, TEXT("menu")); });
	FPersonalUIMenuItem Remove;
	Remove.Text = Texts[2];
	Remove.OnPicked = FSimpleDelegate::CreateLambda([SpellId] { PersonalUISpells::AskRemove(SpellId, TEXT("menu")); });
	const TWeakPtr<SPersonalUIPopupAnchor> Anchor = MenuAnchor;
	TSharedPtr<SPersonalUIMenu> NewMenu;
	SAssignNew(NewMenu, SPersonalUIMenu)
		.Items({Examine, Add, Remove})
		.OnClose(FSimpleDelegate::CreateLambda([Anchor] { if (const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor.Pin()) A->Close(); }));
	MenuAnchor->Open(NewMenu.ToSharedRef(), At, true);
	Menu = NewMenu;
}

// --- Components ------------------------------------------------------------------------------------------------------------

void SPersonalUISpellsPage::BuildComponents()
{
	using namespace PersonalUISpellsPageData;
	// MenuComponents (2026-11-27): equal halves with a 24 gap (408 css px at the card's size). Left: the table's scroll box at 16,16;
	// right: the heading, 12, the toggle row (padding 0 12) on one line.
	SAssignNew(RightHeading, SPersonalUIHeading).Text(Txt(TEXT("Components"))).WidthCss(FMath::RoundToInt(HalfW()));
	Canvas->Add(RightHeading.ToSharedRef(), RectCss(RightX(), 16.f, HalfW(), 20.f));
	BuildComponentTable();
	// The toggle (automation build 2: available, the palette's toggle by its state and look, kept per character), its label wrapped
	// in the row's width; the toggle centered on the label's lines.
	const int32 ToggleW = PersonalUISizes::Px(PersonalUISizes::ESize::ToggleWidth, Step);
	const int32 ToggleH = PersonalUISizes::Px(PersonalUISizes::ESize::ToggleHeight, Step);
	const int32 Gap = PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step);
	const FIntRect Row = RectCss(RightX() + 12.f, 48.f, HalfW() - 24.f, 22.f);
	const TArray<FString> Lines = WrapLines(TEXT("Automatically Buy Spell Components"), Body(), Row.Width() - ToggleW - Gap, Step);
	const int32 LineH = PersonalUIFonts::LineHeightPx(Body(), Step);
	const int32 LabelH = LineH * Lines.Num();
	Toggle = SNew(SBuyToggle);
	bToggleHovered = false;
	bToggleTipOpen = false;
	// The row is as high as the taller of the toggle and the label's lines; each is centered on it.
	const int32 RowH = FMath::Max(LabelH, ToggleH);
	const int32 ToggleTop = Row.Min.Y + (RowH - ToggleH) / 2;
	const int32 LabelTop = Row.Min.Y + (RowH - LabelH) / 2;
	Canvas->Add(Toggle.ToSharedRef(), FIntRect(Row.Min.X, ToggleTop, Row.Min.X + ToggleW, ToggleTop + ToggleH));
	TSharedRef<SVerticalBox> Label = SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible);
	for (const FString& Line : Lines)
	{
		Label->AddSlot().AutoHeight()[CssLine(Txt(Line), Body(), FSlateColor(PersonalUIText::Ink()), Step)];
	}
	ToggleLabel = Label;
	Canvas->Add(Label, FIntRect(Row.Min.X + ToggleW + Gap, LabelTop, Row.Max.X, LabelTop + LabelH));
}

bool SPersonalUISpellsPage::IsToggleOn() const
{
	return PersonalUIAuto::IsOn(PersonalUIBackpack::EAuto::BuyComponents);
}

void SPersonalUISpellsPage::ClickToggleForTests()
{
	using namespace PersonalUISpellsPageData;
	if (Toggle)
	{
		StaticCastSharedPtr<SBuyToggle>(Toggle)->Click();
	}
}

const TCHAR* SPersonalUISpellsPage::ToggleTipText()
{
	return TEXT("Automatically Buy Spell Components");
}

void SPersonalUISpellsPage::TickToggleTip(double Now)
{
	using namespace PersonalUISpellsPageData;
	if (!Toggle || !MenuAnchor || !FSlateApplication::IsInitialized())
	{
		return;
	}
	// The tooltip after half a second over the toggle; gone when the pointer leaves or a button goes down (as the Backpack's gems).
	const bool bPressed = FSlateApplication::Get().GetPressedMouseButtons().Num() > 0;
	const bool bOver = Toggle->IsHovered() && !bPressed;
	if (bOver != bToggleHovered)
	{
		bToggleHovered = bOver;
		ToggleTipSince = Now;
		if (bToggleTipOpen)
		{
			bToggleTipOpen = false;
			if (MenuAnchor->IsOpen() && !MenuAnchor->IsMenuOpen())
			{
				MenuAnchor->Close();
			}
		}
		return;
	}
	if (bOver && !bToggleTipOpen && Now - ToggleTipSince >= 0.5 && !MenuAnchor->IsOpen())
	{
		bToggleTipOpen = true;
		MenuAnchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(Txt(ToggleTipText())), FSlateApplication::Get().GetCursorPos() + PersonalUITipPlace::OffsetPx(Step), false);
	}
}

TArray<FString> SPersonalUISpellsPage::TableShape(const FPersonalUISpellsSnapshot& S) const
{
	using namespace PersonalUISpellsPageData;
	TArray<FString> Shape;
	for (const TPair<FString, TArray<int32>>& Group : PersonalUISpellsModel::ComponentGroups(S))
	{
		Shape.Add(TEXT("#") + Group.Key);
		for (const int32 I : Group.Value)
		{
			Shape.Add(FString::Printf(TEXT("%d|%s|%d"), S.Components[I].Wcid, *S.Components[I].Name, S.Components[I].IconDid));
		}
	}
	return Shape;
}

void SPersonalUISpellsPage::BuildComponentTable()
{
	using namespace PersonalUISpellsPageData;
	BuiltTable = TableShape(Shown);
	const TSharedPtr<SPersonalUIScrollBox> Old = ScrollBox;
	const float OldOffset = Old ? Old->GetOffsetPx() : 0.f;
	TArray<TSharedPtr<SWidget>> OldPieces = {Old, TableHead};
	Canvas->RemoveAll(OldPieces);
	// The headings: Components (the right column's) first, then the groups'.
	Headings.Reset();
	HeadingTexts.Reset();
	if (RightHeading)
	{
		Headings.Add(RightHeading);
		HeadingTexts.Add(TEXT("Components"));
	}
	ComponentIds.Reset();
	ComponentRows.Reset();
	ComponentSlots.Reset();
	ComponentNames.Reset();
	ComponentHeld.Reset();
	KeepFields.Reset();
	HeadBoxes.Reset();

	// Stage F side item 5 (2026-11-29): the left half; the box follows the spacing rule and ends on the bottom line (408 by 582 css
	// px at the card's size), whatever the rows; the bar shows only when the rows are taller than it.
	const float HeadCss = PersonalUITableHead::HeightCss();
	const float BoxHCss = Area.FillTo(16.f);
	const bool bBar = HeadCss + 46.f * float(Shown.Components.Num()) > BoxHCss;
	const FIntRect BoxRect = RectCss(16.f, 16.f, HalfW(), BoxHCss);
	const int32 ContentW = BoxRect.Width() - (bBar ? SPersonalUIScrollbar::ThicknessPx() : 0);
	const float ContentWCss = float(ContentW) * 100.f / float(Step);
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	// .ac-table: the head row (29 css px: padding 4 8 around the 21 css px line, the 2 css px rule at its foot), then the rows
	// (46 css px: the slot 4 down, the Keep field 10 down), right under the head's rule. Stage E3 1b (gvbz, 2026-11-27): no group
	// headings, one list of the eleven. Columns as the card lays them out, shares of the table's width (at 15 px text, 2026-11-29, at
	// 408 css px: Component to 214.19, Held to 289.75): Held right-justified, 8 in; Keep to the end (the field right-justified, 8 in).
	const float HeldLeft = HalfW() * (214.19f / 408.f), KeepLeft = HalfW() * (289.75f / 408.f);
	TSharedRef<SPainted> Ground = SNew(SPainted, [](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, Size.Y, TableGround());
	});
	float Y = HeadCss;
	const TWeakPtr<SPersonalUISpellsPage> Weak = SharedThis(this);
	const PersonalUIFonts::FSpec Spec = Body();
	const FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
	TArray<TPair<TSharedRef<SWidget>, FIntRect>> Pieces;
	{
		for (int32 I = 0; I < Shown.Components.Num(); ++I)
		{
			const FPersonalUIComponent& C = Shown.Components[I];
			const int32 Wcid = C.Wcid;
			const int32 IconDid = C.IconDid;
			ComponentIds.Add(Wcid);
			// The row's area (for the tests and the console).
			TSharedRef<SBox> RowBox = SNew(SBox).Visibility(EVisibility::HitTestInvisible);
			ComponentRows.Add(Wcid, RowBox);
			Pieces.Add({RowBox, FIntRect(0, Css(Y, Step), ContentW, Css(Y + 46.f, Step))});
			// The slot (.ac-slot--icon, 32 css px): a 1 css px black ring at 60% around it, its 2 css px dark bevel, and inside it
			// the components' ground with the game's icon (as the Backpack draws a component).
			TSharedRef<SPainted> Slot = SNew(SPainted, [IconDid](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
			{
				const int32 S = PersonalUIScale::Step();
				const int32 B = FMath::Max(1, Css(2.f, S));
				const int32 R = FMath::Max(1, Css(1.f, S));
				const FLinearColor Ring(0.f, 0.f, 0.f, 0.6f);
				PersonalUIControlsData::PaintLine(Out, Layer, G, -R, -R, Size.X + 2 * R, R, Ring);
				PersonalUIControlsData::PaintLine(Out, Layer, G, -R, Size.Y, Size.X + 2 * R, R, Ring);
				PersonalUIControlsData::PaintLine(Out, Layer, G, -R, 0, R, Size.Y, Ring);
				PersonalUIControlsData::PaintLine(Out, Layer, G, Size.X, 0, R, Size.Y, Ring);
				PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, B, Srgb(0x000000));
				PersonalUIControlsData::PaintLine(Out, Layer, G, 0, Size.Y - B, Size.X, B, Srgb(0x222226));
				PersonalUIControlsData::PaintLine(Out, Layer, G, 0, B, B, Size.Y - 2 * B, Srgb(0x020202));
				PersonalUIControlsData::PaintLine(Out, Layer, G, Size.X - B, B, B, Size.Y - 2 * B, Srgb(0x1C1C1E));
				PaintBrush(Out, Layer + 1, G, PersonalUISpells::ComponentGround(), B, B, Size.X - 2 * B, Size.Y - 2 * B);
				PaintBrush(Out, Layer + 1, G, PersonalUISpells::ComponentIcon(IconDid), B, B, Size.X - 2 * B, Size.Y - 2 * B);
			});
			ComponentSlots.Add(Wcid, Slot);
			Pieces.Add({Slot, FIntRect(Css(8.f, Step), Css(Y + 4.f, Step), Css(40.f, Step), Css(Y + 36.f, Step))});
			// The name, 10 css px after the slot, centered on it.
			const FIntRect NameRect(Css(50.f, Step), Css(Y + 4.f, Step), Css(HeldLeft - 8.f, Step), Css(Y + 36.f, Step));
			TSharedRef<SBox> Name = CenteredLine(Txt(C.Name), Font, FSlateColor(PersonalUIText::Ink()), NameRect.Height(), Step);
			ComponentNames.Add(Wcid, Name);
			Pieces.Add({Name, NameRect});
			// Held, in green, right-justified in its column, centered on the row.
			const FIntRect HeldRect(Css(HeldLeft + 8.f, Step), Css(Y, Step), Css(KeepLeft - 8.f, Step), Css(Y + 46.f, Step));
			TSharedRef<SBox> Held = CenteredLine(TAttribute<FText>::CreateLambda([Weak, Wcid]
			{
				const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin();
				const FPersonalUIComponent* Now = P ? P->Shown.FindComponent(Wcid) : nullptr;
				return Txt(Now ? PersonalUISpellsModel::Number(Now->Held) : FString());
			}), Font, FSlateColor(InkValue()), HeldRect.Height(), Step, HAlign_Right);
			ComponentHeld.Add(Wcid, Held);
			Pieces.Add({Held, HeldRect});
			// Keep: a number field (input, 80 by 26 css px, right-justified), sent as retail's field sends it.
			TSharedPtr<SPersonalUITextInput> Field;
			SAssignNew(Field, SPersonalUITextInput).WidthCss(80).FieldHeightCss(26).Justification(ETextJustify::Right)
				.Text(Txt(PersonalUISpellsModel::KeepText(C.Keep)))
				.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak, Wcid](const FText& Text, ETextCommit::Type Type)
				{
					if (const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin())
					{
						P->OnKeepCommitted(Wcid, Text.ToString(), Type);
					}
				}));
			KeepFields.Add(Wcid, Field);
			// At the field's own size (80 by 26 css px rounded once), so its frame and its text agree wherever the row falls.
			const FIntPoint FieldMin(Css(ContentWCss - 88.f, Step), Css(Y + 10.f, Step));
			Pieces.Add({Field.ToSharedRef(), FIntRect(FieldMin, FieldMin + FIntPoint(Css(80.f, Step), Css(26.f, Step)))});
			Y += 46.f;
			++RowsBuilt;
		}
	}
	const int32 ContentH = Css(Y, Step);
	// The table's ground under its rows; the head row draws it behind itself.
	Content->Add(Ground, FIntRect(0, Css(HeadCss, Step), ContentW, ContentH));
	for (const TPair<TSharedRef<SWidget>, FIntRect>& Piece : Pieces)
	{
		Content->Add(Piece.Key, Piece.Value);
	}
	Content->SetSizePx(FIntPoint(ContentW, ContentH));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(HalfW())).HeightCss(FMath::RoundToInt(BoxHCss)).StepCss(46)[Content];
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	ScrollBox->SetOffsetPx(OldOffset);
	Canvas->Add(ScrollBox.ToSharedRef(), BoxRect);

	// The head row (shared by every table) stays in place over the list (the rows pass under it): Held and Keep right-justified.
	const int32 HeadH = Css(HeadCss, Step);
	const FPersonalUITableColumn Columns[] = {
		{LabelText(TEXT("Component")), 0.f, HeldLeft},
		{LabelText(TEXT("Held")), HeldLeft, KeepLeft, HAlign_Right},
		{LabelText(TEXT("Keep")), KeepLeft, ContentWCss, HAlign_Right}};
	TSharedRef<SWidget> Head = PersonalUITableHead::Make(Columns, ContentW, Shown.Components.Num() > 0, Step, HeadBoxes);
	TableHead = Head;
	Canvas->AddOnTop(Head, FIntRect(BoxRect.Min.X, BoxRect.Min.Y, BoxRect.Min.X + ContentW, BoxRect.Min.Y + HeadH));
}

void SPersonalUISpellsPage::OnKeepCommitted(int32 Wcid, const FString& Text, ETextCommit::Type Type)
{
	using namespace PersonalUISpellsPageData;
	// As retail's field (HandleComponentCommitted): Enter and losing the keyboard send a changed amount; Escape (OnCleared) sends
	// nothing. Typing sends nothing (the field has no OnTextChanged). The field then shows the amount kept.
	if (Type != ETextCommit::OnCleared)
	{
		PersonalUISpells::CommitKeep(Wcid, Text, Type == ETextCommit::OnEnter ? TEXT("enter") : TEXT("focus lost"));
	}
	const FPersonalUIComponent* Now = PersonalUISpells::Current().FindComponent(Wcid);
	if (!Now)
	{
		Now = Shown.FindComponent(Wcid);
	}
	if (const TSharedPtr<SPersonalUITextInput> F = GetKeepField(Wcid))
	{
		F->SetText(Txt(PersonalUISpellsModel::KeepText(Now ? Now->Keep : 0)));
	}
}

void SPersonalUISpellsPage::SetLabelsForTests(const FString& Text)
{
	using namespace PersonalUISpellsPageData;
	LabelsForTests() = Text;
}

TSharedPtr<SWidget> SPersonalUISpellsPage::GetComponentRow(int32 Wcid) const
{
	using namespace PersonalUISpellsPageData;
	return ComponentRows.FindRef(Wcid);
}

TSharedPtr<SWidget> SPersonalUISpellsPage::GetComponentSlot(int32 Wcid) const
{
	using namespace PersonalUISpellsPageData;
	return ComponentSlots.FindRef(Wcid);
}

TSharedPtr<SWidget> SPersonalUISpellsPage::GetComponentName(int32 Wcid) const
{
	using namespace PersonalUISpellsPageData;
	return ComponentNames.FindRef(Wcid);
}

TSharedPtr<SWidget> SPersonalUISpellsPage::GetComponentHeld(int32 Wcid) const
{
	using namespace PersonalUISpellsPageData;
	return ComponentHeld.FindRef(Wcid);
}

TSharedPtr<SPersonalUITextInput> SPersonalUISpellsPage::GetKeepField(int32 Wcid) const
{
	using namespace PersonalUISpellsPageData;
	return KeepFields.FindRef(Wcid);
}
