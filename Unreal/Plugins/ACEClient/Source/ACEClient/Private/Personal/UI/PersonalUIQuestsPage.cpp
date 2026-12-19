#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUICoordinateLink.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Personal/UI/PersonalUITableHead.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIQuests.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateBrush.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIQuestsPageData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	float UnitsOf(int32 Px)
	{
		return PersonalUIScale::Units(Px);
	}

	FLinearColor Srgb(uint32 Rgb, float Alpha = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(uint8(Rgb >> 16), uint8(Rgb >> 8), uint8(Rgb)));
		C.A = Alpha;
		return C;
	}

	/** The palette's colors on these pages. */
	FLinearColor Good() { return Srgb(0x79D279); }
	FLinearColor LinkYellow() { return Srgb(0xFFFF00); }
	FLinearColor Gold400() { return Srgb(0xCAB06D); }
	FLinearColor Gold800() { return Srgb(0x613610); }
	/** The table's ground (.ac-table: stone-950). */
	FLinearColor TableGround() { return Srgb(0x070708); }
	/** A selected and a hovered row: the mean colors of the pieces drop_row_selected and drop_row_hover. Grey on the World pages. */
	FLinearColor SelectedGround(bool bGrey) { return bGrey ? Srgb(0x1F1F22) : Srgb(0x41321A); }
	FLinearColor HoverGround(bool bGrey) { return bGrey ? Srgb(0x141416) : Srgb(0x261E13); }

	PersonalUIFonts::FSpec Body() { return PersonalUIFonts::Body(); }
	/** The table's head: bold, the text size (15/21), 0.04em (.ac-table th). */
	PersonalUIFonts::FSpec HeadSpec()
	{
		PersonalUIFonts::FSpec S = PersonalUIFonts::Body();
		S.bBold = true;
		S.SpacingEm = 0.04f;
		return S;
	}
	/** A table's head row and its rows: the text's line and 4 css px above and under it (29 since 2026-11-27, was 28). */
	float TableRowCss() { return float(PersonalUISizes::TextLineCss) + 8.f; }
	/** Books: the dropdowns' top, under their labels (16 css px in, the label's line, 6). */
	float BookRowTop() { return 16.f + float(PersonalUISizes::TextLineCss) + 6.f; }
	/** Contracts: the right column (the contract's card), 320 css px at the content area's right. */
	constexpr float ContractColumnCss = 320.f;
	/** Contracts: the name's width in its row (a longer one wraps); the label Contract is clear of it. */
	constexpr float ContractNameCss = 210.f;

	/** A book's text: 16 px with 26 px lines (on purpose larger than the regular text: the book's page, as Books_writable.png). */
	PersonalUIFonts::FSpec BookSpec()
	{
		PersonalUIFonts::FSpec S = PersonalUIFonts::Body();
		S.Css = 16.f;
		S.LineCss = 26.f;
		return S;
	}

	FText Txt(const FString& S) { return FText::FromString(S); }

	FString& LabelsForTests()
	{
		static FString Text;
		return Text;
	}

	FString LabelText(const FString& S) { return LabelsForTests().IsEmpty() ? S : LabelsForTests(); }
	FText Label(const FString& S) { return Txt(LabelText(S)); }

	/** One line of text in a box BoxH pixels high, centered on its capitals (the theme's text rule), aligned as asked. */
	TSharedRef<SBox> CenteredLine(const TAttribute<FText>& Text, const FSlateFontInfo& Font, const TAttribute<FSlateColor>& Color, int32 BoxH, int32 Step,
		EHorizontalAlignment Align = HAlign_Left)
	{
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, UnitsOf(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(Color).Clipping(EWidgetClipping::ClipToBounds)
			];
	}

	/** One line in its CSS line box (the box is the line height; the glyphs half-leaded in it as CSS places them). */
	TSharedRef<SBox> CssLine(const TAttribute<FText>& Text, const PersonalUIFonts::FSpec& S, const TAttribute<FSlateColor>& Color, int32 Step)
	{
		const int32 H = PersonalUIFonts::LineHeightPx(S, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top).HeightOverride(UnitsOf(H))
			.Padding(0.f, UnitsOf(PersonalUIFonts::LineTopPx(H, S, Step)), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(PersonalUIFonts::Font(S)).ColorAndOpacity(Color)
			];
	}

	/** A text broken into lines at spaces, as the browser wraps a paragraph WidthPx wide; a line break starts a line. */
	TArray<FString> WrapLines(const FString& Text, const PersonalUIFonts::FSpec& S, int32 WidthPx, int32 Step)
	{
		TArray<FString> Lines;
		TArray<FString> Paragraphs;
		Text.Replace(TEXT("\r\n"), TEXT("\n")).ParseIntoArray(Paragraphs, TEXT("\n"), false);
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

	/** WrapLines for a name: a word wider than the column is broken too; what is past MaxLines is cut off with three dots. */
	TArray<FString> WrapName(const FString& Name, const PersonalUIFonts::FSpec& S, int32 WidthPx, int32 MaxLines, int32 Step)
	{
		auto Fits = [&S, WidthPx, Step](const FString& Text) { return PersonalUIFonts::WidthPx(Text, S, Step) <= WidthPx; };
		TArray<FString> Lines;
		for (FString Line : WrapLines(Name, S, WidthPx, Step))
		{
			while (Line.Len() > 1 && !Fits(Line))
			{
				int32 Keep = Line.Len() - 1;
				while (Keep > 1 && !Fits(Line.Left(Keep)))
				{
					--Keep;
				}
				Lines.Add(Line.Left(Keep));
				Line.RightChopInline(Keep);
			}
			Lines.Add(Line);
		}
		if (Lines.IsEmpty())
		{
			Lines.AddDefaulted();
		}
		if (Lines.Num() > FMath::Max(1, MaxLines))
		{
			Lines.SetNum(FMath::Max(1, MaxLines));
			FString& Last = Lines.Last();
			while (!Last.IsEmpty() && !Fits(Last + TEXT("...")))
			{
				Last.LeftChopInline(1);
			}
			Last += TEXT("...");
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

	void PaintBrush(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FSlateBrush* Brush, int32 X, int32 Y, int32 W, int32 H)
	{
		if (Brush)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), float(W), float(H)), Brush, ESlateDrawEffect::None, Brush->GetTint(FWidgetStyle()));
		}
	}

	/** An icon slot (.ac-slot--icon): a 1 css px black ring at 60% around it, its 2 css px dark bevel, the item's pictures inside. */
	void PaintSlot(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size, const FPersonalUIBackpackIcons& Icons)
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
		PaintBrush(Out, Layer + 1, G, Icons.Under, B, B, Size.X - 2 * B, Size.Y - 2 * B);
		PaintBrush(Out, Layer + 1, G, Icons.Icon, B, B, Size.X - 2 * B, Size.Y - 2 * B);
	}

	/** Books: the Author name, bold (the label is the regular text). */
	PersonalUIFonts::FSpec AuthorSpec()
	{
		PersonalUIFonts::FSpec S = Body();
		S.bBold = true;
		return S;
	}

	/** A text as drawn in RoomPx: whole when it fits, else cut with an ellipsis. */
	FString FitWithEllipsis(const FString& Text, const FSlateFontInfo& Font, int32 RoomPx, int32 Step)
	{
		if (PersonalUIText::DrawnWidthPx(Text, Font, Step) <= RoomPx)
		{
			return Text;
		}
		const FString Ellipsis(TEXT("\x2026"));
		FString Cut = Text;
		while (Cut.Len() > 1 && PersonalUIText::DrawnWidthPx(Cut + Ellipsis, Font, Step) > RoomPx)
		{
			Cut.LeftChopInline(1);
		}
		Cut.TrimEndInline();
		return Cut + Ellipsis;
	}

	/** Books: the Author row; while the pointer is on it, the name's tooltip when the name is cut. */
	class SAuthorRow : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SAuthorRow) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, TFunction<bool(FVector2D)> InShow, TSharedPtr<SPersonalUIPopupAnchor>& OutAnchor)
		{
			Show = MoveTemp(InShow);
			SetVisibility(EVisibility::Visible);
			ChildSlot[SAssignNew(OutAnchor, SPersonalUIPopupAnchor)[InArgs._Content.Widget]];
			Anchor = OutAnchor;
		}
		virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override
		{
			SCompoundWidget::OnMouseEnter(MyGeometry, MouseEvent);
			if (Show)
			{
				Show(FVector2D(MouseEvent.GetScreenSpacePosition()) + PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()));
			}
		}
		virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override
		{
			SCompoundWidget::OnMouseLeave(MouseEvent);
			if (const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor.Pin(); A && A->IsOpen())
			{
				A->Close();
			}
		}

	private:
		TFunction<bool(FVector2D)> Show;
		TWeakPtr<SPersonalUIPopupAnchor> Anchor;
	};

	FLinearColor ToneColor(EPersonalUIContractTone Tone)
	{
		return Tone == EPersonalUIContractTone::Progress ? Good() : Tone == EPersonalUIContractTone::Muted ? PersonalUIText::InkMuted() : PersonalUIText::Ink();
	}

	struct FColumn
	{
		const TCHAR* Text;
		float Left;
		float Right;
	};
}

// The helpers above are used inside each function (a file-wide using would reach the files a unity build puts after this one).

// ---------------------------------------------------------------------------------------------------------------------------
// A table's row

void SPersonalUIQuestsRow::Construct(const FArguments& InArgs)
{
	bSelectedAttribute = InArgs._bSelected;
	bGreyGrounds = InArgs._bGreyGrounds;
	OnAct = InArgs._OnClicked;
	SetVisibility(EVisibility::Visible);
	ChildSlot[InArgs._Content.Widget];
}

int32 SPersonalUIQuestsRow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIQuestsPageData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	if (IsSelected())
	{
		PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Size.X, Size.Y, SelectedGround(bGreyGrounds));
	}
	else if (GetLook() != EPersonalUIPressLook::Ready)
	{
		PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Size.X, Size.Y, HoverGround(bGreyGrounds));
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The page

void SPersonalUIQuestsPage::Construct(const FArguments& InArgs)
{
	WindowId = InArgs._WindowId;
	Page = InArgs._Page;
	SetVisibility(EVisibility::SelfHitTestInvisible);
	Shown = PersonalUIQuests::Current();
	Build();
}

FIntRect SPersonalUIQuestsPage::RectCss(float X, float Y, float W, float H) const
{
	using namespace PersonalUIQuestsPageData;
	// Each edge rounded from its own css place, as the browser places them.
	return FIntRect(Css(X, Step), Css(Y, Step), Css(X + W, Step), Css(Y + H, Step));
}

void SPersonalUIQuestsPage::SetLabelsForTests(const FString& Text)
{
	using namespace PersonalUIQuestsPageData;
	LabelsForTests() = Text;
}

void SPersonalUIQuestsPage::Build()
{
	using namespace PersonalUIQuestsPageData;
	Step = PersonalUIScale::Step();
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Quests"));
	const FIntPoint SizePx(Css(PersonalUIMenu::InsideWidthCss, Step), Css(PersonalUIMenu::InsideHeightCss, Step) - PersonalUIMenu::RowsPx(Section, Step));
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(SizePx);
	PageHeightCss = float(PersonalUIMenu::InsideHeightCss) - float(PersonalUIMenu::RowsPx(Section, Step)) * 100.f / float(Step);
	Area = FPersonalUIPageArea::ForSection(Section, Step);
	ScrollBox.Reset();
	Labels.Reset();
	LabelTexts.Reset();
	if (Page == EPersonalUIQuestsPage::Contracts)
	{
		BuildContracts();
	}
	else if (Page == EPersonalUIQuestsPage::Journal)
	{
		BuildJournal();
	}
	else
	{
		BuildBooks();
	}
	ChildSlot[Canvas.ToSharedRef()];
}

TSharedRef<SWidget> SPersonalUIQuestsPage::MakeLabel(const FString& Text, float X, float Y, float W)
{
	using namespace PersonalUIQuestsPageData;
	// A field's label (ink, the body's text size) over the field, centered on its capitals in its line's box (21 css px).
	// Its top where the card puts it, as high as the line in whole pixels (rounding both edges could make it a pixel shorter).
	const FIntRect Place = RectCss(X, Y, W, float(PersonalUISizes::TextLineCss));
	const FIntRect Rect(Place.Min, FIntPoint(Place.Max.X, Place.Min.Y + PersonalUIFonts::LineHeightPx(Body(), Step)));
	TSharedRef<SBox> Box = CenteredLine(Label(Text), PersonalUIFonts::Font(Body()), FSlateColor(PersonalUIText::Ink()), Rect.Height(), Step);
	Labels.Add(Box);
	LabelTexts.Add(Text);
	Canvas->Add(Box, Rect);
	return Box;
}

void SPersonalUIQuestsPage::Show(const FPersonalUIQuestsSnapshot& Snapshot)
{
	using namespace PersonalUIQuestsPageData;
	Shown = Snapshot;
	if (!Canvas)
	{
		return;
	}
	if (Page == EPersonalUIQuestsPage::Contracts)
	{
		if (ContractShape() != BuiltContractShape)
		{
			BuildContractList();
		}
		BuildContractDetails();
	}
	else if (Page == EPersonalUIQuestsPage::Books)
	{
		if (BookRowShape() != BuiltBookRow)
		{
			BuildBookRow();
		}
		if (BookBodyShape() != BuiltBookBody)
		{
			BuildBookBody();
		}
		SyncBookArea(false);
	}
	UpdateAvailability();
}

void SPersonalUIQuestsPage::UpdateAvailability()
{
	// Set on the pieces themselves (an enabled state bound to a function is read only when the piece is painted).
	if (Abandon)
	{
		Abandon->SetEnabled(GetSelectedContract() != 0);
	}
	if (UpGem)
	{
		UpGem->SetEnabled(PersonalUIQuests::CanMoveJournalPage(-1));
	}
	if (DownGem)
	{
		DownGem->SetEnabled(PersonalUIQuests::CanMoveJournalPage(1));
	}
	if (NewPageButton)
	{
		NewPageButton->SetEnabled(PersonalUIQuestsModel::CanAddPage(Shown.Book));
	}
	if (DeletePageButton)
	{
		DeletePageButton->SetEnabled(Shown.Book.bCanDelete);
	}
}

void SPersonalUIQuestsPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace PersonalUIQuestsPageData;
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (Step != PersonalUIScale::Step())
	{
		BuiltContractShape.Reset();
		BuiltJournalShape.Reset();
		BuiltBookRow.Reset();
		BuiltBookBody.Reset();
		BuiltDetailsId = -1;
		BuiltJournalVersion = -1;
		Build();
		return;
	}
	if (Page == EPersonalUIQuestsPage::Journal && PersonalUIQuests::JournalVersion() != BuiltJournalVersion)
	{
		const bool bOther = PersonalUIQuests::JournalSelected() != BuiltJournalSelected;
		BuildJournalList();
		SyncJournalFields(bOther);
	}
	UpdateAvailability();
}

// --- Contracts ---------------------------------------------------------------------------------------------------------------

TArray<FString> SPersonalUIQuestsPage::ContractShape() const
{
	using namespace PersonalUIQuestsPageData;
	TArray<FString> Shape;
	Shape.Add(FString::Printf(TEXT("#%d%d"), int32(PersonalUIQuests::SortColumn()), PersonalUIQuests::IsSortReversed() ? 1 : 0));
	for (const FPersonalUIContract& C : PersonalUIQuests::SortedContracts())
	{
		Shape.Add(FString::Printf(TEXT("%d|%s"), C.Id, *C.Name));
	}
	return Shape;
}

void SPersonalUIQuestsPage::BuildContracts()
{
	using namespace PersonalUIQuestsPageData;
	BuiltDetailsId = -1;
	BuildContractList();
	BuildContractDetails();
}

void SPersonalUIQuestsPage::OnSortChanged()
{
	if (Page == EPersonalUIQuestsPage::Contracts && Canvas)
	{
		BuildContractList();
		BuildContractDetails();
	}
}

void SPersonalUIQuestsPage::BuildContractList()
{
	using namespace PersonalUIQuestsPageData;
	BuiltContractShape = ContractShape();
	const TSharedPtr<SPersonalUIScrollBox> Old = ScrollBox;
	const float OldOffset = Old ? Old->GetOffsetPx() : 0.f;
	Canvas->RemoveAll({Old, TableHead});
	ContractIds.Reset();
	ContractRows.Reset();
	ContractCells.Reset();
	EmptyLine.Reset();
	Heads.Reset();
	HeadBoxes.Reset();
	// MenuJournal (Contracts): the scroll box at 16,16, to 24 left of the right column and down to the bottom line (496 by 582 css
	// px at the card's size), holding the table: the shared head row (PersonalUITableHead, 29 css px), then one 29 css px row per
	// contract. The bar only while there is something to scroll; the table runs to the bar, or the box's inside without it.
	// Columns (gvbz, 2026-11-27): Status 175 css px (191 with its 8 css px each side) at the table's right edge; Contract the rest.
	const float RowCss = TableRowCss();
	const TArray<FPersonalUIContract> Sorted = PersonalUIQuests::SortedContracts();
	const int32 Rows = FMath::Max(1, Sorted.Num());
	const float TableW = Area.Right() - ContractColumnCss - 24.f - Area.Left(), TableH = Area.FillTo(16.f);
	const FIntRect BoxRect = RectCss(16.f, 16.f, TableW, TableH);
	const bool bBar = Css(RowCss + RowCss * Rows, Step) > BoxRect.Height();
	const int32 ContentW = BoxRect.Width() - (bBar ? SPersonalUIScrollbar::ThicknessPx() : 0);
	const float ContentWCss = float(ContentW) * 100.f / float(Step);
	const FColumn Columns[] = {{TEXT("Contract"), 0.f, ContentWCss - 191.f}, {TEXT("Status"), ContentWCss - 191.f, ContentWCss}};
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	const int32 ContentH = Css(RowCss + RowCss * Rows, Step);
	// The table's ground under its rows; the head row draws it behind itself.
	Content->Add(SNew(SPainted, [](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, Size.Y, TableGround());
	}), FIntRect(0, Css(RowCss, Step), ContentW, ContentH));
	const FSlateFontInfo Font = PersonalUIFonts::Font(Body());
	const TWeakPtr<SPersonalUIQuestsPage> Weak = SharedThis(this);
	for (int32 I = 0; I < Sorted.Num(); ++I)
	{
		const int32 Id = Sorted[I].Id;
		const FIntRect RowRect(0, Css(RowCss + RowCss * I, Step), ContentW, Css(2.f * RowCss + RowCss * I, Step));
		const int32 RowH = RowRect.Height();
		TSharedRef<SOverlay> Cells = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible);
		TArray<TSharedPtr<SWidget>> CellBoxes;
		for (int32 Col = 0; Col < 2; ++Col)
		{
			const bool bStatus = Col == 1;
			TAttribute<FText> Text = TAttribute<FText>::CreateLambda([Weak, Id, bStatus]
			{
				const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
				const FPersonalUIContract* C = P ? P->Shown.FindContract(Id) : nullptr;
				return Txt(C ? (bStatus ? C->Status : C->Name) : FString());
			});
			TAttribute<FSlateColor> Color = bStatus ? TAttribute<FSlateColor>::CreateLambda([Weak, Id]
			{
				const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
				const FPersonalUIContract* C = P ? P->Shown.FindContract(Id) : nullptr;
				return FSlateColor(ToneColor(C ? C->Tone : EPersonalUIContractTone::Ink));
			}) : TAttribute<FSlateColor>(FSlateColor(PersonalUIText::Ink()));
			TSharedRef<SBox> Box = CenteredLine(Text, Font, Color, RowH, Step);
			const int32 Left = Css(Columns[Col].Left + 8.f, Step);
			Box->SetWidthOverride(UnitsOf(Css(Columns[Col].Right - 8.f, Step) - Left));
			CellBoxes.Add(Box);
			Cells->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(UnitsOf(Left), 0.f, 0.f, 0.f)[SNew(SBox).HeightOverride(UnitsOf(RowH))[Box]];
		}
		TSharedRef<SPersonalUIQuestsRow> Row = SNew(SPersonalUIQuestsRow)
			.bSelected_Lambda([Weak, Id] { const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin(); return P && P->GetSelectedContract() == Id; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, Id] { if (const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin()) P->SelectContract(Id); }))
			[
				Cells
			];
		ContractRows.Add(Id, Row);
		ContractCells.Add(Id, CellBoxes);
		ContractIds.Add(Id);
		Content->Add(Row, RowRect);
		++RowsBuilt;
	}
	if (Sorted.IsEmpty())
	{
		// Retail's empty list: its first row says so.
		const FIntRect RowRect(0, Css(RowCss, Step), ContentW, Css(2.f * RowCss, Step));
		TSharedRef<SBox> Line = CenteredLine(Txt(TEXT("No active contracts.")), Font, FSlateColor(PersonalUIText::InkMuted()), RowRect.Height(), Step);
		EmptyLine = Line;
		Content->Add(SNew(SBox).Padding(UnitsOf(Css(8.f, Step)), 0.f, 0.f, 0.f)[Line], RowRect);
	}
	Content->SetSizePx(FIntPoint(ContentW, ContentH));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(TableW)).HeightCss(FMath::RoundToInt(TableH)).StepCss(int32(RowCss))[Content];
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	ScrollBox->SetOffsetPx(OldOffset);
	Canvas->Add(ScrollBox.ToSharedRef(), BoxRect);

	// The head row (shared by every table) stays in place over the list; each head is a click to sort by it.
	const int32 HeadH = Css(RowCss, Step);
	const FPersonalUITableColumn HeadColumns[] = {{LabelText(Columns[0].Text), Columns[0].Left, Columns[0].Right}, {LabelText(Columns[1].Text), Columns[1].Left, Columns[1].Right}};
	TSharedRef<SWidget> Head = PersonalUITableHead::Make(HeadColumns, ContentW, true, Step, HeadBoxes, [this](int32 Col, const TSharedRef<SWidget>& Cell) -> TSharedRef<SWidget>
	{
		const EPersonalUIContractSort Sort = Col == 0 ? EPersonalUIContractSort::Name : EPersonalUIContractSort::Status;
		TSharedRef<SPersonalUIQuestsRow> Click = SNew(SPersonalUIQuestsRow)
			.bSelected(false)
			.OnClicked(FSimpleDelegate::CreateLambda([Sort] { PersonalUIQuests::ClickHead(Sort, TEXT("click")); }))
			[
				Cell
			];
		Heads.Add(Click);
		return Click;
	});
	TableHead = Head;
	Canvas->AddOnTop(Head, FIntRect(BoxRect.Min.X, BoxRect.Min.Y, BoxRect.Min.X + ContentW, BoxRect.Min.Y + HeadH));
	// The first contract shown is selected when the page opens (and when the selected one is gone); kept while the window is open.
	if (!ContractIds.Contains(PersonalUIQuests::SelectedContract(WindowId)))
	{
		PersonalUIQuests::SetSelectedContract(WindowId, ContractIds.Num() ? ContractIds[0] : 0);
	}
}

int32 SPersonalUIQuestsPage::GetSelectedContract() const
{
	const int32 Stored = PersonalUIQuests::SelectedContract(WindowId);
	if (Stored != 0 && ContractIds.Contains(Stored))
	{
		return Stored;
	}
	return ContractIds.Num() ? ContractIds[0] : 0;
}

void SPersonalUIQuestsPage::SelectContract(int32 ContractId)
{
	PersonalUIQuests::SetSelectedContract(WindowId, ContractId);
	BuildContractDetails();
}

TSharedPtr<SPersonalUIQuestsRow> SPersonalUIQuestsPage::GetContractRow(int32 ContractId) const
{
	return ContractRows.FindRef(ContractId);
}

TArray<TSharedPtr<SWidget>> SPersonalUIQuestsPage::GetContractCells(int32 ContractId) const
{
	return ContractCells.FindRef(ContractId);
}

void SPersonalUIQuestsPage::BuildContractDetails()
{
	using namespace PersonalUIQuestsPageData;
	const int32 Id = GetSelectedContract();
	const FPersonalUIContract* C = Shown.FindContract(Id);
	const FString Name = C ? C->Name : FString();
	const FString Text = C ? C->Text : FString();
	if (Id == BuiltDetailsId && Name == BuiltDetailsName && Text == BuiltDetailsText)
	{
		return;
	}
	BuiltDetailsId = Id;
	BuiltDetailsName = Name;
	BuiltDetailsText = Text;
	Canvas->RemoveAll(DetailPieces);
	DetailPieces.Reset();
	StatRows.Reset();
	ContractLinks.Reset();
	ContractNameRow.Reset();
	ContractNameBox.Reset();
	ContractNameLines.Reset();
	ContractText.Reset();
	ContractTextLines.Reset();
	Abandon.Reset();
	if (!C)
	{
		// With no contract, the right side shows nothing.
		return;
	}
	// The card (320 css px at the content area's right): six rows of 28 from 18 (label left, the value bold at the right, 8 in), the text
	// (15/21, 12 in, wrapped at 296), the red button Abandon at the right under it. The first row is the contract's name (gvbz,
	// 2026-12-12, Contracts_Heading_Options.png 2), bold in the headings' gold: a long name wraps, each line right-aligned and a text line
	// high, and what is under it moves down.
	const float ValueRow = float(PersonalUISizes::ValueRowCss), LineCss = float(PersonalUISizes::TextLineCss);
	const float CX = Area.Right() - ContractColumnCss;
	PersonalUIFonts::FSpec NameSpec = Body();
	NameSpec.bBold = true;
	const int32 NameLineH = PersonalUIFonts::LineHeightPx(NameSpec, Step);
	const FIntRect NameRow = RectCss(CX, 18.f, ContractColumnCss, ValueRow);
	// At most so many lines that the five rows and Abandon stay on the page.
	const float RoomCss = Area.Bottom() - 32.f - 22.5f - 13.5f - 46.f - 5.f * ValueRow;
	ContractNameLines = WrapName(Name, NameSpec, Css(ContractNameCss, Step), 1 + FMath::FloorToInt(RoomCss / LineCss), Step);
	SAssignNew(ContractNameRow, SPersonalUICharacterRow).PadCss(8).bBand(false).Label(Label(TEXT("Contract"))).Visibility(EVisibility::HitTestInvisible);
	Canvas->Add(ContractNameRow.ToSharedRef(), NameRow);
	DetailPieces.Add(ContractNameRow);
	TSharedRef<SVerticalBox> NameBox = SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible);
	for (const FString& Line : ContractNameLines)
	{
		NameBox->AddSlot().AutoHeight().HAlign(HAlign_Right)[CssLine(Txt(Line), NameSpec, FSlateColor(PersonalUIText::Gold100()), Step)];
	}
	ContractNameBox = NameBox;
	const int32 NameTop = NameRow.Min.Y + (NameRow.Height() - NameLineH) / 2, NameRight = NameRow.Max.X - Css(8.f, Step);
	Canvas->Add(NameBox, FIntRect(NameRight - Css(ContractNameCss, Step), NameTop, NameRight, NameTop + NameLineH * ContractNameLines.Num()));
	DetailPieces.Add(NameBox);
	// Status and what follows: from 46, lower by the name's further lines.
	const float RowsTop = 46.f + float(NameLineH * (ContractNameLines.Num() - 1)) * 100.f / float(Step);
	const TWeakPtr<SPersonalUIQuestsPage> Weak = SharedThis(this);
	struct FRow { const TCHAR* Label; int32 Which; };
	const FRow Rows[] = {{TEXT("Status"), 0}, {TEXT("Contact"), 1}, {TEXT("Contact Location"), 2}, {TEXT("Quest Area"), 3}, {TEXT("Timing"), 4}};
	for (int32 I = 0; I < 5; ++I)
	{
		const int32 Which = Rows[I].Which;
		auto Value = [Weak, Id, Which]() -> FText
		{
			const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
			const FPersonalUIContract* Now = P ? P->Shown.FindContract(Id) : nullptr;
			if (!Now)
			{
				return FText();
			}
			// Map build 2: a place with a map point is drawn by its link (below), not by the row.
			if ((Which == 2 && Now->bContactPoint) || (Which == 3 && Now->bAreaPoint))
			{
				return FText();
			}
			return Txt(Which == 0 ? Now->Status : Which == 1 ? Now->Contact : Which == 2 ? Now->ContactLocation : Which == 3 ? Now->QuestArea : Now->Timing);
		};
		auto Color = [Weak, Id, Which]() -> FSlateColor
		{
			// Status in its tone; Contact and Timing in the card's link yellow; the two coordinates are links (a - is plain ink).
			if (Which == 1 || Which == 4)
			{
				return FSlateColor(LinkYellow());
			}
			if (Which == 0)
			{
				const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
				const FPersonalUIContract* Now = P ? P->Shown.FindContract(Id) : nullptr;
				return FSlateColor(ToneColor(Now ? Now->Tone : EPersonalUIContractTone::Ink));
			}
			return FSlateColor(PersonalUIText::Ink());
		};
		TSharedRef<SPersonalUICharacterRow> Row = SNew(SPersonalUICharacterRow).PadCss(8).bBand(false).Label(Label(Rows[I].Label))
			.Value_Lambda(Value).ValueColor_Lambda(Color).Visibility(EVisibility::HitTestInvisible);
		StatRows.Add(Row);
		DetailPieces.Add(Row);
		Canvas->Add(Row, RectCss(CX, RowsTop + ValueRow * I, ContractColumnCss, ValueRow));
		if (Which == 2 || Which == 3)
		{
			// Map build 2 (standards 5.7): Contact Location and Quest Area are links, drawn as the coordinate links in the chat rows.
			// A click sets the destination and centers the Map page's view on it; the Map page is not opened.
			const bool bContact = Which == 2;
			TSharedRef<SPersonalUICoordinateLink> Link = SNew(SPersonalUICoordinateLink)
				.Text_Lambda([Weak, Id, bContact]
				{
					const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
					const FPersonalUIContract* Now = P ? P->Shown.FindContract(Id) : nullptr;
					return Now ? Txt(bContact ? Now->ContactLocation : Now->QuestArea) : FText();
				})
				.Visibility_Lambda([Weak, Id, bContact]
				{
					const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
					const FPersonalUIContract* Now = P ? P->Shown.FindContract(Id) : nullptr;
					return Now && (bContact ? Now->bContactPoint : Now->bAreaPoint) ? EVisibility::Visible : EVisibility::Collapsed;
				})
				.OnClicked(FSimpleDelegate::CreateLambda([Weak, Id, bContact]
				{
					const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
					const FPersonalUIContract* Now = P ? P->Shown.FindContract(Id) : nullptr;
					if (Now && (bContact ? Now->bContactPoint : Now->bAreaPoint))
					{
						// The destination's name: the contact, or the contract for its quest area.
						const FString Name = bContact ? (Now->Contact == TEXT("-") ? FString() : Now->Contact) : Now->Name;
						PersonalUIWorld::GoTo(bContact ? Now->ContactPoint : Now->AreaPoint, Name, bContact ? Now->ContactDungeon : Now->AreaDungeon, TEXT("Contracts link"));
					}
				}));
			// Where the row draws its value: right, 8 css px in, on the row's text line.
			TSharedRef<SBox> Holder = SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible).HAlign(HAlign_Right)[Link];
			const FIntRect RowRect = RectCss(CX, RowsTop + ValueRow * I, ContractColumnCss, ValueRow);
			const int32 LineH = PersonalUIFonts::LineHeightPx(Body(), Step);
			const int32 Top = RowRect.Min.Y + (RowRect.Height() - LineH) / 2;
			Canvas->Add(Holder, FIntRect(RowRect.Min.X + Css(120.f, Step), Top, RowRect.Max.X - Css(8.f, Step), Top + LineH));
			DetailPieces.Add(Holder);
			ContractLinks.Add(Link);
		}
	}
	// The text: its line boxes from 13.5 css px under the rows (as the card places them).
	const float TextTop = RowsTop + 5.f * ValueRow + 13.5f;
	ContractTextLines = Text.IsEmpty() ? TArray<FString>() : WrapLines(Text, Body(), Css(296.f, Step), Step);
	if (ContractTextLines.Num())
	{
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible);
		for (const FString& Line : ContractTextLines)
		{
			Box->AddSlot().AutoHeight()[CssLine(Txt(Line), Body(), FSlateColor(PersonalUIText::Ink()), Step)];
		}
		ContractText = Box;
		DetailPieces.Add(Box);
		// Never past the page's foot (16 css px in, under Abandon): a longer text is cut off there.
		const float Lines = FMath::Min(float(ContractTextLines.Num()), FMath::Max(0.f, FMath::FloorToFloat((Area.Bottom() - 32.f - 22.5f - TextTop) / LineCss)));
		Canvas->Add(Box, RectCss(CX + 12.f, TextTop, 296.f, LineCss * Lines));
	}
	const float TextLines = ContractText ? FMath::Min(float(ContractTextLines.Num()), FMath::Max(0.f, FMath::FloorToFloat((Area.Bottom() - 32.f - 22.5f - TextTop) / LineCss))) : 0.f;
	const float ButtonTop = TextTop + LineCss * TextLines + 22.5f;
	SAssignNew(Abandon, SPersonalUIButton).Text(Label(TEXT("Abandon"))).bCssWidth(true)
		.OnClicked(FSimpleDelegate::CreateLambda([Weak]
		{
			if (const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin())
			{
				PersonalUIQuests::AskAbandon(P->GetSelectedContract(), TEXT("click"));
			}
		}));
	const int32 W = Abandon->GetWidthPx();
	const int32 Right = Css(Area.Right(), Step);
	const int32 Top = Css(ButtonTop, Step);
	Canvas->Add(Abandon.ToSharedRef(), FIntRect(Right - W, Top, Right, Top + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step)));
	DetailPieces.Add(Abandon);
	UpdateAvailability();
}

// --- Journal -----------------------------------------------------------------------------------------------------------------

void SPersonalUIQuestsPage::BuildJournal()
{
	using namespace PersonalUIQuestsPageData;
	// MenuJournalPage: the left column (300 css px at 16): Search over its field and Reset, Pages over the table, New, Delete and
	// the two gems; the right column (at 340 to the content area's right): Title and Label (180 at the right) over their fields,
	// Notes over the text area, Location over its field and Record.
	// 2026-11-28: the bottom row (New, Delete, the gems, Location's field and Record) ends on the bottom line; the table and the
	// notes end 6 above Location's label.
	const float LabelH = float(PersonalUISizes::TextLineCss);
	const float FieldTop = 16.f + LabelH + 6.f, PagesTop = FieldTop + 32.f + 6.f, BoxTop = PagesTop + LabelH + 6.f;
	const float BottomRowTop = Area.Bottom() - 32.f, LocationTop = BottomRowTop - 6.f - LabelH;
	const float RightW = Area.Right() - 340.f, LabelX = Area.Right() - 180.f, TitleW = LabelX - 12.f - 340.f;
	MakeLabel(TEXT("Search"), 16.f, 16.f, 300.f);
	MakeLabel(TEXT("Title"), 340.f, 16.f, TitleW);
	MakeLabel(TEXT("Label"), LabelX, 16.f, 180.f);
	MakeLabel(TEXT("Pages"), 16.f, PagesTop, 300.f);
	MakeLabel(TEXT("Notes"), 340.f, PagesTop, RightW);
	MakeLabel(TEXT("Location"), 340.f, LocationTop, RightW);
	const TWeakPtr<SPersonalUIQuestsPage> Weak = SharedThis(this);
	auto OnField = [Weak](EPersonalUIJournalField Field)
	{
		return FOnTextChanged::CreateLambda([Weak, Field](const FText& Text)
		{
			const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
			if (P && !P->bSettingFields)
			{
				PersonalUIQuests::EditJournal(Field, Text.ToString(), TEXT("typed"));
			}
		});
	};
	SAssignNew(SearchField, SPersonalUITextInput).WidthCss(196).MaxLength(1000).Text(Txt(PersonalUIQuests::JournalSearch()))
		.OnTextChanged(FOnTextChanged::CreateLambda([Weak](const FText& Text)
		{
			const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
			if (P && !P->bSettingFields)
			{
				PersonalUIQuests::SetJournalSearch(Text.ToString(), TEXT("typed"));
			}
		}));
	Canvas->Add(SearchField.ToSharedRef(), RectCss(16.f, FieldTop, 196.f, 32.f));
	// Y below 0: the button's foot on the bottom line (its top the line less its whole-pixel height).
	auto AddButton = [this](TSharedPtr<SPersonalUIButton>& Out, const TCHAR* Text, bool bLow, float X, float Y, bool bRight, FSimpleDelegate Do)
	{
		SAssignNew(Out, SPersonalUIButton).Text(Label(Text)).bLow(bLow).bCssWidth(true).OnClicked(Do);
		const int32 W = Out->GetWidthPx();
		const int32 Edge = PersonalUIQuestsPageData::Css(X, Step);
		const int32 Top = Y < 0.f ? PersonalUIQuestsPageData::Css(Area.Bottom(), Step) - PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step)
			: PersonalUIQuestsPageData::Css(Y, Step);
		const int32 Left = bRight ? Edge - W : Edge;
		Canvas->Add(Out.ToSharedRef(), FIntRect(Left, Top, Left + W, Top + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step)));
	};
	AddButton(ResetButton, TEXT("Reset"), true, 316.f, FieldTop, true, FSimpleDelegate::CreateLambda([Weak]
	{
		PersonalUIQuests::ResetJournalSearch(TEXT("click"));
		if (const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin(); P && P->SearchField)
		{
			TGuardValue<bool> Guard(P->bSettingFields, true);
			P->SearchField->SetText(FText::GetEmpty());
		}
	}));
	AddButton(NewButton, TEXT("New"), false, 16.f, -1.f, false, FSimpleDelegate::CreateLambda([] { PersonalUIQuests::NewJournalPage(TEXT("click")); }));
	AddButton(DeleteButton, TEXT("Delete"), false, 16.f + float(NewButton->GetWidthPx()) * 100.f / float(Step) + 8.f, -1.f, false,
		FSimpleDelegate::CreateLambda([] { PersonalUIQuests::AskDeleteJournalPage(TEXT("click")); }));
	// The gems (small): not available at the ends of the list.
	SAssignNew(UpGem, SPersonalUIGem).Symbol(TEXT("move_page_up")).bSmall(true)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIQuests::MoveJournalPage(-1, TEXT("click")); }));
	Canvas->Add(UpGem.ToSharedRef(), RectCss(252.f, BottomRowTop + 2.f, 28.f, 28.f));
	SAssignNew(DownGem, SPersonalUIGem).Symbol(TEXT("move_page_down")).bSmall(true)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIQuests::MoveJournalPage(1, TEXT("click")); }));
	Canvas->Add(DownGem.ToSharedRef(), RectCss(288.f, BottomRowTop + 2.f, 28.f, 28.f));

	SAssignNew(TitleField, SPersonalUITextInput).WidthCss(FMath::RoundToInt(TitleW)).MaxLength(PersonalUIQuestsModel::TitleMax).OnTextChanged(OnField(EPersonalUIJournalField::Title));
	Canvas->Add(TitleField.ToSharedRef(), RectCss(340.f, FieldTop, TitleW, 32.f));
	SAssignNew(LabelField, SPersonalUITextInput).WidthCss(180).MaxLength(PersonalUIQuestsModel::LabelMax).OnTextChanged(OnField(EPersonalUIJournalField::Label));
	Canvas->Add(LabelField.ToSharedRef(), RectCss(LabelX, FieldTop, 180.f, 32.f));
	// Notes: the input frame, the column's width down to 6 above Location's label (516 by 425 at the card's size), padding 10 by 12,
	// the body's lines.
	const float BoxH = LocationTop - 6.f - BoxTop;
	SAssignNew(NotesField, SPersonalUITextInput).Kind(EPersonalUIInputKind::Area).WidthCss(FMath::RoundToInt(RightW)).HeightCss(FMath::RoundToInt(BoxH)).AreaFontCss(float(PersonalUISizes::TextCss)).AreaLineCss(float(PersonalUISizes::TextLineCss))
		.AreaPaddingCss(FMargin(12.f, 10.f, 12.f, 10.f)).MaxLength(PersonalUIQuestsModel::NotesMax).OnTextChanged(OnField(EPersonalUIJournalField::Notes));
	Canvas->Add(NotesField.ToSharedRef(), RectCss(340.f, BoxTop, RightW, BoxH));
	// Location's field takes the row less Record (96) and 8.
	const float LocationW = RightW - 96.f - 8.f;
	SAssignNew(LocationField, SPersonalUITextInput).WidthCss(FMath::RoundToInt(LocationW)).MaxLength(PersonalUIQuestsModel::LocationMax).OnTextChanged(OnField(EPersonalUIJournalField::Location));
	Canvas->Add(LocationField.ToSharedRef(), RectCss(340.f, BottomRowTop, LocationW, 32.f));
	AddButton(RecordButton, TEXT("Record"), true, Area.Right(), -1.f, true, FSimpleDelegate::CreateLambda([] { PersonalUIQuests::RecordLocation(TEXT("click")); }));
	BuiltJournalShape.Reset();
	BuildJournalList();
	SyncJournalFields(true);
	UpdateAvailability();
}

void SPersonalUIQuestsPage::BuildJournalList()
{
	using namespace PersonalUIQuestsPageData;
	BuiltJournalVersion = PersonalUIQuests::JournalVersion();
	const TArray<int32> Shown_ = PersonalUIQuests::JournalShown();
	const TArray<FPersonalUIJournalPage>& Pages = PersonalUIQuests::JournalPages();
	TArray<FString> Shape;
	for (const int32 I : Shown_)
	{
		Shape.Add(FString::Printf(TEXT("%d|%s|%s"), I, *Pages[I].Title, *Pages[I].Label));
	}
	if (Shape == BuiltJournalShape && ScrollBox)
	{
		return;
	}
	BuiltJournalShape = Shape;
	const TSharedPtr<SPersonalUIScrollBox> Old = ScrollBox;
	const float OldOffset = Old ? Old->GetOffsetPx() : 0.f;
	Canvas->RemoveAll({Old, TableHead});
	JournalRowIndexes.Reset();
	JournalRows.Reset();
	JournalCells.Reset();
	HeadBoxes.Reset();
	// The scroll box: 300 css px at 16 under Pages, down to 6 above Location's label (425 high at the card's size), holding the
	// table (#, Title, Label; the shared head row and the rows 29 css px). The bar only while there is something to scroll; the
	// table runs to the bar, or the box's inside without it (Title takes the room).
	const float RowCss = TableRowCss();
	const float BoxTop = 16.f + 2.f * (float(PersonalUISizes::TextLineCss) + 6.f) + 32.f + 6.f;
	const float BoxH = Area.Bottom() - 32.f - 6.f - float(PersonalUISizes::TextLineCss) - 6.f - BoxTop;
	const FIntRect BoxRect = RectCss(16.f, BoxTop, 300.f, BoxH);
	const bool bBar = Css(RowCss + RowCss * Shown_.Num(), Step) > BoxRect.Height();
	const int32 ContentW = BoxRect.Width() - (bBar ? SPersonalUIScrollbar::ThicknessPx() : 0);
	const float ContentWCss = float(ContentW) * 100.f / float(Step);
	// Label keeps its width at the table's right edge (89.97 css px, as the card); Title takes the room.
	const FColumn Columns[] = {{TEXT("#"), 0.f, 40.78f}, {TEXT("Title"), 40.78f, ContentWCss - 89.97f}, {TEXT("Label"), ContentWCss - 89.97f, ContentWCss}};
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	const int32 ContentH = Css(RowCss + RowCss * Shown_.Num(), Step);
	// The table's ground under its rows; the head row draws it behind itself while there are rows.
	Content->Add(SNew(SPainted, [](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, Size.Y, TableGround());
	}), FIntRect(0, Css(RowCss, Step), ContentW, ContentH));
	const FSlateFontInfo Font = PersonalUIFonts::Font(Body());
	for (int32 R = 0; R < Shown_.Num(); ++R)
	{
		const int32 Index = Shown_[R];
		const FIntRect RowRect(0, Css(RowCss + RowCss * R, Step), ContentW, Css(2.f * RowCss + RowCss * R, Step));
		TSharedRef<SOverlay> Cells = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible);
		TArray<TSharedPtr<SWidget>> CellBoxes;
		const FString Values[] = {FString::FromInt(Index + 1), Pages[Index].Title, Pages[Index].Label};
		for (int32 Col = 0; Col < 3; ++Col)
		{
			TSharedRef<SBox> Box = CenteredLine(Txt(Values[Col]), Font, FSlateColor(PersonalUIText::Ink()), RowRect.Height(), Step);
			const int32 Left = Css(Columns[Col].Left + 8.f, Step);
			Box->SetWidthOverride(UnitsOf(FMath::Max(0, Css(Columns[Col].Right - 8.f, Step) - Left)));
			CellBoxes.Add(Box);
			Cells->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(UnitsOf(Left), 0.f, 0.f, 0.f)[SNew(SBox).HeightOverride(UnitsOf(RowRect.Height()))[Box]];
		}
		TSharedRef<SPersonalUIQuestsRow> Row = SNew(SPersonalUIQuestsRow)
			.bSelected_Lambda([Index] { return PersonalUIQuests::JournalSelected() == Index; })
			.OnClicked(FSimpleDelegate::CreateLambda([Index] { PersonalUIQuests::SelectJournalPage(Index, TEXT("click")); }))
			[
				Cells
			];
		JournalRows.Add(Index, Row);
		JournalCells.Add(Index, CellBoxes);
		JournalRowIndexes.Add(Index);
		Content->Add(Row, RowRect);
		++RowsBuilt;
	}
	Content->SetSizePx(FIntPoint(ContentW, ContentH));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(300).HeightCss(FMath::RoundToInt(BoxH)).StepCss(int32(RowCss))[Content];
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	ScrollBox->SetOffsetPx(OldOffset);
	Canvas->Add(ScrollBox.ToSharedRef(), BoxRect);
	// The head row (shared by every table) stays in place (not a sort: the list is the file's order, which the move gems change).
	const int32 HeadH = Css(RowCss, Step);
	TArray<FPersonalUITableColumn> HeadColumns;
	for (const FColumn& C : Columns)
	{
		HeadColumns.Add({LabelText(C.Text), C.Left, C.Right});
	}
	TSharedRef<SWidget> Head = PersonalUITableHead::Make(HeadColumns, ContentW, Shown_.Num() > 0, Step, HeadBoxes);
	TableHead = Head;
	Canvas->AddOnTop(Head, FIntRect(BoxRect.Min.X, BoxRect.Min.Y, BoxRect.Min.X + ContentW, BoxRect.Min.Y + HeadH));
}

void SPersonalUIQuestsPage::SyncJournalFields(bool bAll)
{
	using namespace PersonalUIQuestsPageData;
	BuiltJournalSelected = PersonalUIQuests::JournalSelected();
	const TArray<FPersonalUIJournalPage>& Pages = PersonalUIQuests::JournalPages();
	const FPersonalUIJournalPage Empty;
	const FPersonalUIJournalPage& P = Pages.IsValidIndex(BuiltJournalSelected) ? Pages[BuiltJournalSelected] : Empty;
	TGuardValue<bool> Guard(bSettingFields, true);
	auto Set = [bAll](const TSharedPtr<SPersonalUITextInput>& Field, const FString& Value)
	{
		// A field being typed in keeps its text (it is the page's already), unless another page is shown.
		if (Field && (bAll || !Field->IsEditing()) && Field->GetText().ToString().Replace(TEXT("\r\n"), TEXT("\n")) != Value.Replace(TEXT("\r\n"), TEXT("\n")))
		{
			Field->SetText(FText::FromString(Value));
		}
	};
	Set(TitleField, P.Title);
	Set(LabelField, P.Label);
	Set(NotesField, P.Notes);
	Set(LocationField, P.Location);
	Set(SearchField, PersonalUIQuests::JournalSearch());
}

TSharedPtr<SPersonalUIQuestsRow> SPersonalUIQuestsPage::GetJournalRow(int32 Index) const
{
	return JournalRows.FindRef(Index);
}

TArray<TSharedPtr<SWidget>> SPersonalUIQuestsPage::GetJournalCells(int32 Index) const
{
	return JournalCells.FindRef(Index);
}

// --- Books -------------------------------------------------------------------------------------------------------------------

void SPersonalUIQuestsPage::BuildBooks()
{
	using namespace PersonalUIQuestsPageData;
	// MenuBooks: one row (the book's icon slot, 40 css px at 16,34; Book over its dropdown, the room left; Page over its dropdown,
	// 200; Author at the right, 200), then the page: the reading box (the content area's width, down to the bottom line: 840 by 509
	// at the card's size) or the text area (840 by 460) with its two buttons.
	MakeLabel(TEXT("Book"), 70.f, 16.f, BookSelectW());
	MakeLabel(TEXT("Page"), PageSelectX(), 16.f, 200.f);
	const TWeakPtr<SPersonalUIQuestsPage> Weak = SharedThis(this);
	// Author (.ac-stat, 200 by 26 css px, 8 in): the label at the left, the page's author bold (ink) at the right; both on their
	// capitals in the row.
	// 2026-11-27: the labels are 21 css px, so the row is 1 lower; Author's row (28) ends with the dropdowns.
	// 2026-12-17: the name takes only the room right of the label (8 css px apart); a longer name is cut with an ellipsis and shows
	// whole in a tooltip (it ran over the label and was cut off at the row's end).
	const FIntRect AuthorRect = RectCss(Area.Right() - 200.f, BookRowTop() + 32.f - float(PersonalUISizes::ValueRowCss), 200.f, float(PersonalUISizes::ValueRowCss));
	const int32 Pad = Css(8.f, Step);
	AuthorRoomPx = FMath::Max(0, AuthorRect.Width() - 3 * Pad - PersonalUIText::DrawnWidthPx(LabelText(TEXT("Author")), PersonalUIFonts::Font(Body()), Step));
	AuthorLabel = CenteredLine(Label(TEXT("Author")), PersonalUIFonts::Font(Body()), FSlateColor(PersonalUIText::Ink()), AuthorRect.Height(), Step);
	AuthorValue = CenteredLine(TAttribute<FText>::CreateLambda([Weak]
		{
			const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
			return Txt(P ? P->GetAuthorShown() : FString());
		}), PersonalUIFonts::Font(AuthorSpec()), FSlateColor(PersonalUIText::Ink()), AuthorRect.Height(), Step, HAlign_Right);
	AuthorRow = SNew(SAuthorRow, [Weak](FVector2D At) { const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin(); return P && P->ShowAuthorTip(At); }, AuthorTipAnchor)
		[
			SNew(SHorizontalBox).Visibility(EVisibility::HitTestInvisible)
			+ SHorizontalBox::Slot().AutoWidth().Padding(UnitsOf(Pad), 0.f, 0.f, 0.f)[AuthorLabel.ToSharedRef()]
			+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Right).Padding(UnitsOf(Pad), 0.f, UnitsOf(Pad), 0.f)[AuthorValue.ToSharedRef()]
		];
	Canvas->Add(AuthorRow.ToSharedRef(), AuthorRect);
	BuiltBookRow.Reset();
	BuiltBookBody.Reset();
	BuildBookRow();
	BuildBookBody();
	SyncBookArea(true);
}

FString SPersonalUIQuestsPage::GetAuthorShown() const
{
	using namespace PersonalUIQuestsPageData;
	if (!Shown.Book.bOpen)
	{
		return FString();
	}
	const FString Whole = PersonalUIQuestsModel::AuthorText(Shown.Book.Author);
	if (Whole != AuthorCacheWhole || AuthorRoomPx != AuthorCacheRoom)
	{
		AuthorCacheWhole = Whole;
		AuthorCacheRoom = AuthorRoomPx;
		AuthorCacheShown = FitWithEllipsis(Whole, PersonalUIFonts::Font(AuthorSpec()), AuthorRoomPx, Step);
	}
	return AuthorCacheShown;
}

FString SPersonalUIQuestsPage::GetAuthorTip() const
{
	const FString Drawn = GetAuthorShown();
	return Drawn.IsEmpty() || Drawn == AuthorCacheWhole ? FString() : AuthorCacheWhole;
}

bool SPersonalUIQuestsPage::ShowAuthorTip(FVector2D AbsoluteAt)
{
	const FString Tip = GetAuthorTip();
	if (!AuthorTipAnchor || Tip.IsEmpty())
	{
		return false;
	}
	AuthorTipAnchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Tip)), AbsoluteAt, false);
	return true;
}

TArray<FString> SPersonalUIQuestsPage::BookRowShape() const
{
	using namespace PersonalUIQuestsPageData;
	TArray<FString> Shape;
	Shape.Add(FString::Printf(TEXT("%d|%d|%d|%d"), PersonalUIQuests::ShownBook(), Shown.Book.bOpen ? Shown.Book.NumPages : -1, Shown.Book.CurrentPage, Shown.Book.Guid));
	for (const FPersonalUIBookItem& B : Shown.Books)
	{
		Shape.Add(FString::Printf(TEXT("%d|%s|%d|%d|%d"), B.Guid, *B.Name, B.IconId, B.UnderlayId, B.OverlayId));
	}
	return Shape;
}

void SPersonalUIQuestsPage::BuildBookRow()
{
	using namespace PersonalUIQuestsPageData;
	BuiltBookRow = BookRowShape();
	Canvas->RemoveAll(BookRowPieces);
	BookRowPieces.Reset();
	BookIds.Reset();
	TArray<FString> Names;
	for (const FPersonalUIBookItem& B : Shown.Books)
	{
		BookIds.Add(B.Guid);
		Names.Add(B.Name);
	}
	const int32 ShownGuid = PersonalUIQuests::ShownBook();
	const int32 BookIndex = BookIds.IndexOfByKey(ShownGuid);
	const FPersonalUIBookItem* Item = Shown.FindBook(ShownGuid);
	const FPersonalUIBookItem SlotItem = Item ? *Item : FPersonalUIBookItem();
	BookSlot = SNew(SPainted, [SlotItem](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		PaintSlot(Out, Layer, G, Size, SlotItem.Guid ? PersonalUIQuests::BookIcons(SlotItem) : FPersonalUIBackpackIcons());
	});
	Canvas->Add(BookSlot.ToSharedRef(), RectCss(16.f, BookRowTop() - 8.f, 40.f, 40.f));
	BookRowPieces.Add(BookSlot);
	// The dropdowns: rebuilt when what they list changes. With no book they are empty and not available.
	SAssignNew(BookSelect, SPersonalUISelect).bGreen(true).WidthCss(FMath::RoundToInt(BookSelectW())).Options(Names).Selected(FMath::Max(0, BookIndex)).MaxRows(8)
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([this](int32 Index)
		{
			if (BookIds.IsValidIndex(Index))
			{
				PersonalUIQuests::SelectBook(BookIds[Index], TEXT("dropdown"));
			}
		}));
	BookSelect->SetEnabled(Names.Num() > 0);
	Canvas->Add(BookSelect.ToSharedRef(), RectCss(70.f, BookRowTop(), BookSelectW(), 32.f));
	BookRowPieces.Add(BookSelect);
	const TArray<FString> PageOptions = PersonalUIQuestsModel::PageOptions(Shown.Book);
	SAssignNew(PageSelect, SPersonalUISelect).bGreen(true).WidthCss(200).Options(PageOptions).Selected(FMath::Clamp(Shown.Book.CurrentPage, 0, FMath::Max(0, PageOptions.Num() - 1)))
		.MaxRows(8)
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([](int32 Index) { PersonalUIQuests::SelectBookPage(Index, TEXT("dropdown")); }));
	PageSelect->SetEnabled(PageOptions.Num() > 0);
	Canvas->Add(PageSelect.ToSharedRef(), RectCss(PageSelectX(), BookRowTop(), 200.f, 32.f));
	BookRowPieces.Add(PageSelect);
}

FString SPersonalUIQuestsPage::BookBodyShape() const
{
	using namespace PersonalUIQuestsPageData;
	const FPersonalUIOpenBook& B = Shown.Book;
	if (B.bOpen && B.bWritable)
	{
		// The writing form: kept while the book stays; its text follows in SyncBookArea.
		return FString::Printf(TEXT("w|%d"), B.Guid);
	}
	return FString::Printf(TEXT("r|%d|%d|%s"), B.bOpen ? B.Guid : 0, B.CurrentPage, B.bOpen ? *B.Text : TEXT(""));
}

void SPersonalUIQuestsPage::BuildBookBody()
{
	using namespace PersonalUIQuestsPageData;
	BuiltBookBody = BookBodyShape();
	Canvas->RemoveAll(BookBodyPieces);
	BookBodyPieces.Reset();
	ReadBox.Reset();
	ReadText.Reset();
	ReadLines.Reset();
	BookArea.Reset();
	NewPageButton.Reset();
	DeletePageButton.Reset();
	ScrollBox.Reset();
	AreaGuid = 0;
	AreaPage = INDEX_NONE;
	const FPersonalUIOpenBook& B = Shown.Book;
	const PersonalUIFonts::FSpec Spec = BookSpec();
	const TWeakPtr<SPersonalUIQuestsPage> Weak = SharedThis(this);
	if (B.bOpen && B.bWritable)
	{
		// The text area (the input frame, the content area's width; 16/26, padding 14 by 18): read-only on a page the player may not
		// change; typing stops at the page's limit. The page is sent when it loses the keyboard (only when it changed).
		// 2026-11-28 (gvbz): New Page and Delete Page end on the bottom line like everything else; the text area takes the room above
		// them less 14 css px (463 at the card's size, was 460), from the spacing rule.
		const float AreaTop = BookRowTop() + 46.f;
		const float ButtonCss = float(PersonalUISizes::Table()[int32(PersonalUISizes::ESize::ButtonHeight)].Css);
		const float AreaH = Area.FillTo(AreaTop) - ButtonCss - 14.f;
		SAssignNew(BookArea, SPersonalUITextInput).Kind(EPersonalUIInputKind::Area).WidthCss(FMath::RoundToInt(Area.Width())).HeightCss(FMath::RoundToInt(AreaH))
			.AreaFontCss(Spec.Css).AreaLineCss(Spec.LineCss).AreaPaddingCss(FMargin(18.f, 14.f, 18.f, 14.f))
			.MaxLength_Lambda([Weak] { const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin(); return P ? FMath::Max(1, P->Shown.Book.MaxChars) : 1; })
			.bReadOnly_Lambda([Weak] { const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin(); return !P || !P->Shown.Book.bCanChange || !P->Shown.Book.bTextKnown; })
			.OnTextChanged(FOnTextChanged::CreateLambda([Weak](const FText& Text)
			{
				const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
				if (P && !P->bSettingArea)
				{
					PersonalUIQuests::TypeBookText(Text.ToString(), TEXT("typed"));
				}
			}))
			.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak](const FText&, ETextCommit::Type Type)
			{
				const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
				if (P && !P->bSettingArea && (Type == ETextCommit::OnUserMovedFocus || Type == ETextCommit::OnCleared))
				{
					PersonalUIQuests::SaveBookText(TEXT("the text area lost the keyboard"));
				}
			}));
		Canvas->Add(BookArea.ToSharedRef(), RectCss(16.f, AreaTop, Area.Width(), AreaH));
		BookBodyPieces.Add(BookArea);
		auto AddButton = [this](TSharedPtr<SPersonalUIButton>& Out, const TCHAR* Text, float X, FSimpleDelegate Do)
		{
			SAssignNew(Out, SPersonalUIButton).Text(PersonalUIQuestsPageData::Label(Text)).bCssWidth(true).OnClicked(Do);
			const int32 Left = PersonalUIQuestsPageData::Css(X, Step);
			// The button's bottom on the content area's bottom line, at every step.
			const int32 Top = PersonalUIQuestsPageData::Css(Area.Bottom(), Step) - PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step);
			Canvas->Add(Out.ToSharedRef(), FIntRect(Left, Top, Left + Out->GetWidthPx(), Top + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step)));
			BookBodyPieces.Add(Out);
		};
		AddButton(NewPageButton, TEXT("New Page"), 16.f, FSimpleDelegate::CreateLambda([] { PersonalUIQuests::AddBookPage(TEXT("click")); }));
		AddButton(DeletePageButton, TEXT("Delete Page"), 16.f + float(NewPageButton->GetWidthPx()) * 100.f / float(Step) + 8.f,
			FSimpleDelegate::CreateLambda([] { PersonalUIQuests::AskDeleteBookPage(TEXT("click")); }));
		UpdateAvailability();
		return;
	}
	// The reading form: the page's text in a scroll box (to the bottom line), 16/26, 18 in and 14 down; with no book it is empty.
	const float ReadH = Area.FillTo(BookRowTop() + 46.f);
	const FIntRect BoxRect = RectCss(16.f, BookRowTop() + 46.f, Area.Width(), ReadH);
	const FString Text = B.bOpen ? B.Text : FString();
	const int32 LineH = PersonalUIFonts::LineHeightPx(Spec, Step);
	const int32 Full = BoxRect.Width() - 2 * Css(18.f, Step);
	ReadLines = Text.IsEmpty() ? TArray<FString>() : WrapLines(Text, Spec, Full, Step);
	if (Css(14.f, Step) * 2 + LineH * ReadLines.Num() > BoxRect.Height())
	{
		// It scrolls: the bar takes its width from the text.
		ReadLines = WrapLines(Text, Spec, Full - SPersonalUIScrollbar::ThicknessPx(), Step);
	}
	const int32 ContentW = BoxRect.Width() - SPersonalUIScrollbar::ThicknessPx();
	const int32 ContentH = Css(14.f, Step) * 2 + LineH * ReadLines.Num();
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible);
	for (const FString& Line : ReadLines)
	{
		Lines->AddSlot().AutoHeight()[CssLine(Txt(Line), Spec, FSlateColor(PersonalUIText::Ink()), Step)];
	}
	ReadText = Lines;
	Content->Add(Lines, FIntRect(Css(18.f, Step), Css(14.f, Step), ContentW, Css(14.f, Step) + LineH * ReadLines.Num()));
	Content->SetSizePx(FIntPoint(ContentW, ContentH));
	SAssignNew(ReadBox, SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(Area.Width())).HeightCss(FMath::RoundToInt(ReadH)).StepCss(26)[Content];
	ReadBox->SetViewHeightPx(BoxRect.Height());
	ScrollBox = ReadBox;
	Canvas->Add(ReadBox.ToSharedRef(), BoxRect);
	BookBodyPieces.Add(ReadBox);
}

void SPersonalUIQuestsPage::SyncBookArea(bool bForce)
{
	using namespace PersonalUIQuestsPageData;
	if (!BookArea)
	{
		return;
	}
	const FPersonalUIOpenBook& B = Shown.Book;
	const bool bOther = AreaGuid != B.Guid || AreaPage != B.CurrentPage;
	const FString Now = BookArea->GetText().ToString().Replace(TEXT("\r\n"), TEXT("\n"));
	if ((bForce || bOther || !BookArea->IsEditing()) && Now != B.Text)
	{
		TGuardValue<bool> Guard(bSettingArea, true);
		BookArea->SetText(Txt(B.Text));
	}
	AreaGuid = B.Guid;
	AreaPage = B.CurrentPage;
}
