// New interface, Global Inventory: the window (PersonalUIGlobalInventoryWindow.h).
#include "Personal/UI/PersonalUIGlobalInventoryWindow.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "Personal/UI/PersonalUIHoverCardWidget.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITableHead.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"

namespace PersonalUIGlobalInventoryWindowData
{
	using namespace PersonalUIGlobalInventoryWindow;
	using namespace PersonalUIGlobalInventory;
	using PersonalUIGlobalInventoryRules::EColumn;

	/** The layout in css px from the inside's top left (mock-ups GlobalInventory_Window_*.png at 100%): every edge 16 inside the body. */
	inline constexpr float Left = 16.f;
	inline constexpr float FirstY = TabRowCss + 16.f;
	inline constexpr float RowH = 32.f;
	inline constexpr float FilterW = 300.f;
	inline constexpr float ResetX = 308.f + Left;
	inline constexpr float ResetW = 90.f;
	inline constexpr float ExportX = ResetX + ResetW + 8.f;
	inline constexpr float ExportW = 130.f;
	/** The boxes' rows: the categories, then the ticked category's sub-filter groups. */
	inline constexpr float BoxesY = FirstY + RowH + 12.f;
	inline constexpr float BoxH = 22.f;
	inline constexpr float BoxPitch = 30.f;
	inline constexpr float BoxGap = 16.f;
	inline constexpr float BoxTextGap = 8.f;
	inline constexpr float TableGap = 12.f;
	/** The Characters tab: Remove under the table. */
	inline constexpr float RemoveW = 104.f;
	/** The Settings tab. */
	inline constexpr float SettingsPitch = 34.f;
	inline constexpr float ImportW = 210.f;

	const TCHAR* const ResetButton = TEXT("Reset");
	const TCHAR* const ExportButton = TEXT("Export JSON");
	const TCHAR* const RemoveButton = TEXT("Remove");
	const TCHAR* const ImportButton = TEXT("Import VGI Database...");
	const TCHAR* const AppraiseCheck = TEXT("Appraise Items Automatically");
	const TCHAR* const SearchCheck = TEXT("Search Containers While Open");
	const TCHAR* const DoublesCheck = TEXT("Doubles");
	const TCHAR* const WornCheck = TEXT("Worn");

	struct FWindowState
	{
		TSharedPtr<SPersonalUIGlobalInventoryWindow> Content;
		bool bClosingOwn = false;
	};
	FWindowState& WindowState()
	{
		static FWindowState S;
		return S;
	}

	FLinearColor ValueGreen() { return FLinearColor::FromSRGBColor(FColor(121, 210, 121)); }

	TSharedPtr<FSlateFontMeasure> Measurer()
	{
		return FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer() ? FSlateApplication::Get().GetRenderer()->GetFontMeasureService() : TSharedPtr<FSlateFontMeasure>();
	}

	/** A text's width in pixels at a step (its font in css px; 0 without a renderer). */
	int32 TextPx(const FString& Text, const FSlateFontInfo& Font, int32 Step)
	{
		const TSharedPtr<FSlateFontMeasure> M = Measurer();
		return M ? FMath::CeilToInt(M->Measure(Text, Font, Step / 100.f).X) : int32(Text.Len() * Font.Size * Step / 100.f * 0.6f);
	}

	/** Doubles and Worn: their text in orange, to set them apart from the categories (plan 46). */
	const FLinearColor ToggleInk = FLinearColor::FromSRGBColor(FColor(240, 160, 70));

	/**
	 * Long check fixes (plan 46): the longest row of check boxes in pixels at a step, as Build lays the rows out: the categories with
	 * Doubles and Worn after them (the row's own gap), and each category's sub-filter rows. Each box: the box, 8, its label, 2; 16
	 * between boxes.
	 */
	int32 LongestBoxRowPx(int32 Step)
	{
		using namespace PersonalUIGlobalInventoryRules;
		const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Body());
		const int32 Box = PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step);
		const auto W = [&](const FString& Label) { return Box + PersonalUISizes::CssPx(8.f, Step) + TextPx(Label, Font, Step) + PersonalUISizes::CssPx(2.f, Step); };
		const int32 Gap = PersonalUISizes::CssPx(16.f, Step);
		int32 Row = 0;
		for (int32 I = 0; I < NumCategories; ++I)
		{
			Row += W(CategoryLabel(I)) + Gap;
		}
		Row += W(TEXT("Doubles")) + Gap + W(TEXT("Worn"));
		int32 Longest = Row;
		for (int32 I = 0; I < NumCategories; ++I)
		{
			for (const TArray<FSub>& Group : SubGroups(CategoryLetter(I)))
			{
				int32 X = 0;
				for (int32 K = 0; K < Group.Num(); ++K)
				{
					X += W(Group[K].Label) + (K + 1 < Group.Num() ? Gap : 0);
				}
				Longest = FMath::Max(Longest, X);
			}
		}
		return Longest;
	}

	void PaintText(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, int32 X, int32 Y, const FString& Text, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		// The list row's shadow: 1 css px down, black.
		FSlateDrawElement::MakeText(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y + 1), 1.f, 1.f), Text, Font, ESlateDrawEffect::None, FLinearColor::Black);
		FSlateDrawElement::MakeText(Out, Layer + 1, PersonalUIPaint::Px(G, float(X), float(Y), 1.f, 1.f), Text, Font, ESlateDrawEffect::None, Color);
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The table

SPersonalUIGlobalInventoryTable::SPersonalUIGlobalInventoryTable()
	: Children(this)
{
}

void SPersonalUIGlobalInventoryTable::Construct(const FArguments& InArgs, FSource InSource)
{
	Columns = InArgs._Columns;
	IconCss = InArgs._IconCss;
	Source = MoveTemp(InSource);
	Step = PersonalUIScale::Step();
	SetVisibility(EVisibility::Visible);
	const TWeakPtr<SPersonalUIGlobalInventoryTable> Weak = SharedThis(this);
	SAssignNew(Bar, SPersonalUIScrollbar)
		.Offset_Lambda([Weak] { const TSharedPtr<SPersonalUIGlobalInventoryTable> T = Weak.Pin(); return T ? T->Offset : 0.f; })
		.ViewSize_Lambda([Weak] { const TSharedPtr<SPersonalUIGlobalInventoryTable> T = Weak.Pin(); return T ? float(T->ViewPx()) : 1.f; })
		.ContentSize_Lambda([Weak] { const TSharedPtr<SPersonalUIGlobalInventoryTable> T = Weak.Pin(); return T && T->Source.NumRows ? float(T->Source.NumRows() * T->RowPx()) : 1.f; })
		.StepSize(float(RowPx()))
		.OnScrolled(FOnPersonalUIValue::CreateLambda([Weak](float V) { if (const TSharedPtr<SPersonalUIGlobalInventoryTable> T = Weak.Pin()) T->SetOffset(V); }));
	SAssignNew(Anchor, SPersonalUIPopupAnchor);
	Children.Add(Bar.ToSharedRef());
	Children.Add(Anchor.ToSharedRef());
}

int32 SPersonalUIGlobalInventoryTable::HeadPx() const { return PersonalUISizes::CssPx(PersonalUITableHead::HeightCss(), Step); }
int32 SPersonalUIGlobalInventoryTable::RowPx() const { return PersonalUISizes::CssPx(32.f, Step); }
int32 SPersonalUIGlobalInventoryTable::LinePx() const { return PersonalUITableHead::LinePx(Step); }
int32 SPersonalUIGlobalInventoryTable::ViewPx() const { return FMath::Max(0, LastSize.Y - 2 * LinePx() - HeadPx()); }

void SPersonalUIGlobalInventoryTable::SetOffset(float NewOffset)
{
	const int32 Rows = Source.NumRows ? Source.NumRows() : 0;
	Offset = FMath::Clamp(NewOffset, 0.f, float(FMath::Max(0, Rows * RowPx() - ViewPx())));
}

int32 SPersonalUIGlobalInventoryTable::FirstRow() const
{
	return FMath::FloorToInt(Offset / FMath::Max(1, RowPx()));
}

int32 SPersonalUIGlobalInventoryTable::RowsInView() const
{
	return FMath::CeilToInt(float(ViewPx()) / FMath::Max(1, RowPx()));
}

void SPersonalUIGlobalInventoryTable::ScrollToRow(int32 Row)
{
	SetOffset(float(Row * RowPx()));
}

TArray<FIntPoint> SPersonalUIGlobalInventoryTable::ColumnsPx(int32 WidthPx) const
{
	// Fixed columns at their widths; the one of width 0 takes the rest; under 100 css px for it the others shrink in proportion.
	TArray<FIntPoint> Out;
	const int32 IconPx = IconCss > 0.f ? PersonalUISizes::CssPx(IconCss, Step) : 0;
	int32 Fixed = 0;
	for (const FColumn& C : Columns)
	{
		Fixed += C.WidthCss > 0.f ? PersonalUISizes::CssPx(C.WidthCss, Step) : 0;
	}
	const int32 MinRest = PersonalUISizes::CssPx(100.f, Step);
	const int32 Room = FMath::Max(0, WidthPx - IconPx);
	const float Shrink = Fixed > 0 && Room - Fixed < MinRest ? FMath::Max(0.f, float(Room - MinRest)) / float(Fixed) : 1.f;
	int32 X = IconPx;
	for (int32 I = 0; I < Columns.Num(); ++I)
	{
		const FColumn& C = Columns[I];
		int32 W = C.WidthCss > 0.f ? FMath::FloorToInt(PersonalUISizes::CssPx(C.WidthCss, Step) * Shrink) : 0;
		if (C.WidthCss <= 0.f)
		{
			int32 Others = 0;
			for (int32 J = I + 1; J < Columns.Num(); ++J)
			{
				Others += Columns[J].WidthCss > 0.f ? FMath::FloorToInt(PersonalUISizes::CssPx(Columns[J].WidthCss, Step) * Shrink) : 0;
			}
			W = FMath::Max(0, WidthPx - X - Others);
		}
		Out.Add(FIntPoint(X, W));
		X += W;
	}
	return Out;
}

FString SPersonalUIGlobalInventoryTable::Fit(const FString& Text, int32 WidthPx) const
{
	using namespace PersonalUIGlobalInventoryWindowData;
	const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Body());
	if (Text.IsEmpty() || TextPx(Text, Font, Step) <= WidthPx)
	{
		return Text;
	}
	const FString Dots = TEXT("...");
	int32 Lo = 0, Hi = Text.Len();
	while (Lo < Hi)
	{
		const int32 Mid = (Lo + Hi + 1) / 2;
		if (TextPx(Text.Left(Mid).TrimEnd() + Dots, Font, Step) <= WidthPx) Lo = Mid; else Hi = Mid - 1;
	}
	return Text.Left(Lo).TrimEnd() + Dots;
}

void SPersonalUIGlobalInventoryTable::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	// The places from the size being drawn (standards 3.8).
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	LastSize = Size;
	const int32 Line = LinePx(), Thick = SPersonalUIScrollbar::ThicknessPx();
	const auto Child = [&AllottedGeometry](int32 X, int32 Y, int32 W, int32 H)
	{
		return AllottedGeometry.MakeChild(FVector2f(PersonalUIScale::Units(W), PersonalUIScale::Units(H)), FSlateLayoutTransform(FVector2f(PersonalUIScale::Units(X), PersonalUIScale::Units(Y))));
	};
	if (Bar->IsDrawn())
	{
		ArrangedChildren.AddWidget(FArrangedWidget(Bar.ToSharedRef(), Child(Size.X - Line - Thick, Line + HeadPx(), Thick, FMath::Max(0, Size.Y - 2 * Line - HeadPx()))));
	}
	ArrangedChildren.AddWidget(FArrangedWidget(Anchor.ToSharedRef(), Child(0, 0, Size.X, Size.Y)));
}

int32 SPersonalUIGlobalInventoryTable::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIGlobalInventoryWindowData;
	using PersonalUIControlsData::PaintBox;
	using PersonalUIControlsData::PaintLine;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	LastSize = Size;
	const int32 Line = LinePx(), Head = HeadPx(), Row = RowPx();
	const int32 Rows = Source.NumRows ? Source.NumRows() : 0;
	const bool bBar = Rows * Row > ViewPx();
	const int32 InnerW = Size.X - 2 * Line;
	const int32 RowsW = bBar ? InnerW - SPersonalUIScrollbar::ThicknessPx() : InnerW;
	// The table's ground and its thin-line box.
	PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Size.X, Size.Y, PersonalUITableHead::Ground());
	const FLinearColor Thin = PersonalUIPaint::ThinLine();
	PaintLine(OutDrawElements, LayerId + 1, AllottedGeometry, 0, 0, Size.X, Line, Thin);
	PaintLine(OutDrawElements, LayerId + 1, AllottedGeometry, 0, Size.Y - Line, Size.X, Line, Thin);
	PaintLine(OutDrawElements, LayerId + 1, AllottedGeometry, 0, 0, Line, Size.Y, Thin);
	PaintLine(OutDrawElements, LayerId + 1, AllottedGeometry, Size.X - Line, 0, Line, Size.Y, Thin);
	// The head: the line under it (the table's width), the texts bold gold, the sorted head's small mark.
	PaintLine(OutDrawElements, LayerId + 1, AllottedGeometry, Line, Line + Head - Line, InnerW, Line, Thin);
	const TArray<FIntPoint> Cols = ColumnsPx(RowsW);
	PersonalUIFonts::FSpec HeadSpec = PersonalUIFonts::Body();
	HeadSpec.bBold = true;
	HeadSpec.SpacingEm = 0.04f;
	const FSlateFontInfo HeadFont = PersonalUIFonts::Font(HeadSpec);
	const FSlateFontInfo BodyFont = PersonalUIFonts::Font(PersonalUIFonts::Body());
	const int32 Pad = PersonalUISizes::CssPx(8.f, Step);
	const int32 HeadTop = Line + PersonalUISizes::CssPx(4.f, Step) + PersonalUITextCenter::TextTopPx(0.f, float(Head - PersonalUISizes::CssPx(8.f, Step)), HeadFont, Step);
	bool bUp = true;
	const int32 SortedCol = Source.Sorted ? Source.Sorted(bUp) : INDEX_NONE;
	const int32 HeadLayer = LayerId + 20;
	for (int32 C = 0; C < Columns.Num() && C < Cols.Num(); ++C)
	{
		const int32 X = Line + Cols[C].X + Pad;
		FSlateDrawElement::MakeText(OutDrawElements, HeadLayer, PersonalUIPaint::Px(AllottedGeometry, float(X), float(HeadTop), 1.f, 1.f), Columns[C].Label, HeadFont,
			ESlateDrawEffect::None, PersonalUITableHead::TextColor());
		if (C == SortedCol)
		{
			// A small triangle 6 css px after the text, its point up for ascending.
			const int32 TW = TextPx(Columns[C].Label, HeadFont, Step);
			const int32 MarkW = PersonalUISizes::CssPx(9.f, Step) | 1, MarkH = (MarkW + 1) / 2;
			const int32 MX = X + TW + PersonalUISizes::CssPx(6.f, Step), MY = Line + (Head - MarkH) / 2;
			for (int32 K = 0; K < MarkH; ++K)
			{
				const int32 W = bUp ? 1 + 2 * K : MarkW - 2 * K;
				PaintLine(OutDrawElements, HeadLayer, AllottedGeometry, MX + (MarkW - W) / 2, MY + K, W, 1, PersonalUITableHead::TextColor());
			}
		}
	}
	// The rows in view, clipped to the rows' area.
	const int32 AreaTop = Line + Head;
	const FSlateRect Clip = FSlateRect(AllottedGeometry.LocalToAbsolute(FVector2f(PersonalUIScale::Units(Line), PersonalUIScale::Units(AreaTop))),
		AllottedGeometry.LocalToAbsolute(FVector2f(PersonalUIScale::Units(Line + RowsW), PersonalUIScale::Units(Size.Y - Line))));
	OutDrawElements.PushClip(FSlateClippingZone(Clip));
	const int32 First = FirstRow();
	const int32 Last = FMath::Min(Rows, First + RowsInView() + 1);
	const PersonalUIFrame::FSpan Span = SPersonalUIListRow::InsidePx(Step);
	const int32 TextTop = PersonalUITextCenter::TextTopPx(Span.Top, Span.Height(), BodyFont, Step);
	const int32 Serial = Source.Serial ? Source.Serial() : 0;
	if (Serial != FitSerial || FitWidths.Num() != Cols.Num() || [&] { for (int32 C = 0; C < Cols.Num(); ++C) if (FitWidths[C] != Cols[C].Y) return true; return false; }())
	{
		FitCache.Reset();
		FitSerial = Serial;
		FitWidths.Reset();
		for (const FIntPoint& C : Cols) FitWidths.Add(C.Y);
	}
	const FPersonalUIBackpackArt Art = Source.Icon ? PersonalUIBackpack::ArtNow() : FPersonalUIBackpackArt();
	const int32 IconPx = IconCss > 0.f ? PersonalUISizes::CssPx(28.f, Step) : 0;
	for (int32 R = First; R < Last; ++R)
	{
		const int32 Y = AreaTop + R * Row - FMath::RoundToInt(Offset);
		const bool bSel = Source.Selected && Source.Selected(R);
		const bool bHeld = Press.Row == R && !Press.bHead && Hover.Row == R;
		const FName Piece = bHeld ? FName(TEXT("row_held")) : bSel ? FName(TEXT("row_selected")) : Hover.Row == R && !Hover.bHead ? FName(TEXT("row_hover")) : FName(TEXT("row_ready"));
		PaintBox(OutDrawElements, LayerId + 2, AllottedGeometry, Piece, Line, Y, RowsW, Row);
		if (IconPx > 0 && Source.Icon)
		{
			FPersonalUIBackpackItem Item;
			if (Source.Icon(R, Item) && Art.Item)
			{
				const FPersonalUIBackpackIcons Icons = Art.Item(Item);
				const int32 IX = Line + (PersonalUISizes::CssPx(IconCss, Step) - IconPx) / 2, IY = Y + (Row - IconPx) / 2;
				const FLinearColor Tint(1.f, 1.f, 1.f, Source.Ink && Source.Ink(R, 0) == PersonalUIText::InkDisabled() ? .4f : 1.f);
				if (Icons.Under) FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, PersonalUIPaint::Px(AllottedGeometry, float(IX), float(IY), float(IconPx), float(IconPx)), Icons.Under, ESlateDrawEffect::None, Tint);
				if (Icons.Icon) FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 4, PersonalUIPaint::Px(AllottedGeometry, float(IX), float(IY), float(IconPx), float(IconPx)), Icons.Icon, ESlateDrawEffect::None, Tint);
				if (Item.Count > 1)
				{
					// The stack size at the icon's bottom right, as the slots' counts (bold 12).
					PersonalUIFonts::FSpec CountSpec = PersonalUIFonts::Body();
					CountSpec.bBold = true;
					CountSpec.Css = 12.f;
					const FSlateFontInfo CountFont = PersonalUIFonts::Font(CountSpec);
					const FString N = FString::FromInt(Item.Count);
					const int32 NW = TextPx(N, CountFont, Step), NH = PersonalUISizes::CssPx(15.f, Step);
					PaintText(OutDrawElements, LayerId + 5, AllottedGeometry, IX + IconPx - NW, IY + IconPx - NH, N, CountFont, PersonalUIText::Ink());
				}
			}
		}
		for (int32 C = 0; C < Columns.Num() && C < Cols.Num(); ++C)
		{
			const uint64 Key = (uint64(uint32(R)) << 8) | uint64(C);
			FString* Cut = FitCache.Find(Key);
			if (!Cut)
			{
				Cut = &FitCache.Add(Key, Fit(Source.Text(R, C), Cols[C].Y - 2 * Pad));
			}
			if (Cut->IsEmpty())
			{
				continue;
			}
			const FLinearColor Ink = bSel || bHeld ? PersonalUIText::Gold100() : Source.Ink ? Source.Ink(R, C) : PersonalUIText::Ink();
			PaintText(OutDrawElements, LayerId + 6, AllottedGeometry, Line + Cols[C].X + Pad, Y + TextTop + (bHeld ? PersonalUISizes::CssPx(1.f, Step) : 0), *Cut, BodyFont, Ink);
		}
	}
	OutDrawElements.PopClip();
	return SPanel::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 30, InWidgetStyle, bParentEnabled);
}

SPersonalUIGlobalInventoryTable::FHit SPersonalUIGlobalInventoryTable::HitAt(const FGeometry& G, FVector2D Screen) const
{
	FHit H;
	const FVector2f Local = G.AbsoluteToLocal(FVector2f(Screen));
	const float Unit = FMath::Max(0.0001f, PersonalUIScale::Units(1));
	const int32 X = FMath::FloorToInt(Local.X / Unit), Y = FMath::FloorToInt(Local.Y / Unit);
	const int32 Line = LinePx(), Head = HeadPx();
	const int32 Rows = Source.NumRows ? Source.NumRows() : 0;
	const int32 RowsW = Rows * RowPx() > ViewPx() ? LastSize.X - 2 * Line - SPersonalUIScrollbar::ThicknessPx() : LastSize.X - 2 * Line;
	if (X < Line || X >= Line + RowsW || Y < Line || Y >= LastSize.Y - Line)
	{
		return H;
	}
	const TArray<FIntPoint> Cols = ColumnsPx(RowsW);
	for (int32 C = 0; C < Cols.Num(); ++C)
	{
		if (X - Line >= Cols[C].X && X - Line < Cols[C].X + Cols[C].Y) H.Column = C;
	}
	if (Y < Line + Head)
	{
		H.bHead = true;
		return H;
	}
	const int32 R = (Y - Line - Head + FMath::RoundToInt(Offset)) / FMath::Max(1, RowPx());
	if (R >= 0 && R < Rows)
	{
		H.Row = R;
	}
	return H;
}

FReply SPersonalUIGlobalInventoryTable::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	Press = HitAt(MyGeometry, FVector2D(MouseEvent.GetScreenSpacePosition()));
	if (Press.Row == INDEX_NONE && !(Press.bHead && Press.Column != INDEX_NONE && Source.HeadClicked))
	{
		Press = FHit();
		return FReply::Handled();
	}
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SPersonalUIGlobalInventoryTable::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture())
	{
		return FReply::Unhandled();
	}
	const FHit Now = HitAt(MyGeometry, FVector2D(MouseEvent.GetScreenSpacePosition()));
	const FHit Was = Press;
	Press = FHit();
	// Acts on release, only with the pointer still on the piece pressed (standards 3.8).
	if (Was.bHead && Now.bHead && Was.Column == Now.Column && Source.HeadClicked)
	{
		Source.HeadClicked(Was.Column);
	}
	else if (!Was.bHead && Was.Row != INDEX_NONE && Now.Row == Was.Row && Source.Clicked)
	{
		Source.Clicked(Was.Row);
	}
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SPersonalUIGlobalInventoryTable::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	LastMouse = FVector2D(MouseEvent.GetScreenSpacePosition());
	Hover = HitAt(MyGeometry, LastMouse);
	return FReply::Unhandled();
}

void SPersonalUIGlobalInventoryTable::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	Hover = FHit();
}

FReply SPersonalUIGlobalInventoryTable::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const int32 Rows = Source.NumRows ? Source.NumRows() : 0;
	if (Rows * RowPx() <= ViewPx())
	{
		return FReply::Unhandled();
	}
	SetOffset(Offset - MouseEvent.GetWheelDelta() * 3.f * RowPx());
	return FReply::Handled();
}

bool SPersonalUIGlobalInventoryTable::ShowTipFor(int32 Row, int32 Column)
{
	using namespace PersonalUIGlobalInventoryWindowData;
	if (!Anchor || !Source.Text || Row < 0 || !Columns.IsValidIndex(Column))
	{
		return false;
	}
	const TArray<FIntPoint> Cols = ColumnsPx(LastSize.X - 2 * LinePx() - (Bar->IsDrawn() ? SPersonalUIScrollbar::ThicknessPx() : 0));
	const FString Whole = Source.Text(Row, Column);
	if (!Cols.IsValidIndex(Column) || Fit(Whole, Cols[Column].Y - 2 * PersonalUISizes::CssPx(8.f, Step)) == Whole)
	{
		return false;
	}
	TipText = Whole;
	const FVector2D At = FSlateApplication::IsInitialized() ? FVector2D(FSlateApplication::Get().GetCursorPos()) : LastMouse;
	Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(FText::FromString(Whole)), At + PersonalUITipPlace::OffsetPx(Step), false);
	return true;
}

bool SPersonalUIGlobalInventoryTable::ShowsCards() const
{
	return Source.OpenCard && PersonalUIHoverCard::IsInEffect();
}

bool SPersonalUIGlobalInventoryTable::ShowCardFor(int32 Row)
{
	if (!Anchor || !ShowsCards() || Row < 0 || !Source.NumRows || Row >= Source.NumRows())
	{
		return false;
	}
	const FVector2D At = FSlateApplication::IsInitialized() ? FVector2D(FSlateApplication::Get().GetCursorPos()) : LastMouse;
	// As after the rest on the row: leaving it closes the card.
	CardRow = Row;
	CardSince = TNumericLimits<double>::Max();
	return Source.OpenCard(Row, Anchor, At);
}

void SPersonalUIGlobalInventoryTable::RestForTests(int32 Row, bool bPressed, double Now)
{
	Rest(Row, bPressed, Now, LastMouse);
}

void SPersonalUIGlobalInventoryTable::Rest(int32 Row, bool bPressed, double Now, FVector2D Pointer)
{
	// Plan 57: the pointer resting half a second on a row opens its hover card (as on a slot). Leaving the row or a press closes it; a
	// card held with Shift stays when the pointer leaves (PersonalUIHoverCardLive.h), and closes when its row goes.
	const TSharedPtr<SPersonalUIHoverCard> Card = PersonalUIHoverCard::CardOn(Anchor);
	if (Row != CardRow || bPressed)
	{
		CardRow = Row;
		CardSince = bPressed ? TNumericLimits<double>::Max() : Now;
		if (Card)
		{
			if (bPressed || !PersonalUIHoverCard::KeepOnLeave(Anchor, nullptr))
			{
				Anchor->Close();
			}
		}
		return;
	}
	if (Row != INDEX_NONE && !Card && Now - CardSince >= 0.5)
	{
		CardSince = TNumericLimits<double>::Max();
		Source.OpenCard(Row, Anchor, Pointer);
	}
}

void SPersonalUIGlobalInventoryTable::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	SetOffset(Offset);
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}
	// The pointer resting half a second on a cut cell shows its whole text; it goes when the pointer leaves the cell or a button goes down.
	const double Now = FPlatformTime::Seconds();
	const bool bPressed = FSlateApplication::Get().GetPressedMouseButtons().Num() > 0;
	const FHit Over = IsHovered() ? HitAt(AllottedGeometry, FVector2D(FSlateApplication::Get().GetCursorPos())) : FHit();
	// Plan 57: with Hover Descriptions on, a row shows its hover card in place of the cut cells' tooltips.
	if (ShowsCards())
	{
		if (!TipText.IsEmpty())
		{
			TipText.Reset();
			if (Anchor->IsOpen() && !PersonalUIHoverCard::CardOn(Anchor))
			{
				Anchor->Close();
			}
		}
		Rest(Over.bHead ? INDEX_NONE : Over.Row, bPressed, Now, FVector2D(FSlateApplication::Get().GetCursorPos()));
		return;
	}
	if (CardRow != INDEX_NONE)
	{
		// The option went off while a card was open.
		CardRow = INDEX_NONE;
		if (PersonalUIHoverCard::CardOn(Anchor))
		{
			Anchor->Close();
		}
	}
	if (Over.Row != TipOver.Row || Over.Column != TipOver.Column || bPressed)
	{
		TipOver = Over;
		TipSince = bPressed ? TNumericLimits<double>::Max() : Now;
		if (!TipText.IsEmpty())
		{
			TipText.Reset();
			if (Anchor->IsOpen())
			{
				Anchor->Close();
			}
		}
		return;
	}
	if (Over.Row != INDEX_NONE && Over.Column != INDEX_NONE && TipText.IsEmpty() && Now - TipSince >= 0.5)
	{
		TipSince = TNumericLimits<double>::Max();
		ShowTipFor(Over.Row, Over.Column);
	}
}

TOptional<FVector2D> SPersonalUIGlobalInventoryTable::CellMiddle(int32 Row, int32 Column) const
{
	const FGeometry& G = GetPaintSpaceGeometry();
	const int32 Line = LinePx();
	const TArray<FIntPoint> Cols = ColumnsPx(LastSize.X - 2 * Line - (Bar->IsDrawn() ? SPersonalUIScrollbar::ThicknessPx() : 0));
	if (!Cols.IsValidIndex(Column))
	{
		return {};
	}
	int32 Y = 0;
	if (Row < 0)
	{
		Y = Line + HeadPx() / 2;
	}
	else
	{
		Y = Line + HeadPx() + Row * RowPx() - FMath::RoundToInt(Offset) + RowPx() / 2;
		if (Y < Line + HeadPx() || Y > LastSize.Y - Line)
		{
			return {};
		}
	}
	const int32 X = Line + Cols[Column].X + FMath::Min(Cols[Column].Y / 2, PersonalUISizes::CssPx(30.f, Step));
	return FVector2D(G.LocalToAbsolute(FVector2f(PersonalUIScale::Units(X), PersonalUIScale::Units(Y))));
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

SPersonalUIGlobalInventoryWindow::SPersonalUIGlobalInventoryWindow()
	: Children(this)
{
}

SPersonalUIGlobalInventoryWindow::~SPersonalUIGlobalInventoryWindow()
{
	PersonalUIScale::OnChanged().Remove(ScaleChanged);
}

FIntRect SPersonalUIGlobalInventoryWindow::Css(float X, float Y, float W, float H) const
{
	return FIntRect(PersonalUISizes::CssPx(X, Step), PersonalUISizes::CssPx(Y, Step), PersonalUISizes::CssPx(X + W, Step), PersonalUISizes::CssPx(Y + H, Step));
}

int32 SPersonalUIGlobalInventoryWindow::Px(float CssValue) const
{
	return PersonalUISizes::CssPx(CssValue, Step);
}

FIntPoint SPersonalUIGlobalInventoryWindow::InsidePx() const
{
	if (TestSize.IsSet())
	{
		return TestSize.GetValue();
	}
	return PersonalUIWindows::HasLayer() && PersonalUIWindows::IsOpen(PersonalUIGlobalInventoryWindow::WindowId) ? PersonalUIWindows::Desk().InsidePx(PersonalUIGlobalInventoryWindow::WindowId)
		: FIntPoint(PersonalUISizes::CssPx(PersonalUIGlobalInventoryWindow::DefaultWidthCss - 8.f, Step), PersonalUISizes::CssPx(PersonalUIGlobalInventoryWindow::DefaultHeightCss - 8.f, Step));
}

void SPersonalUIGlobalInventoryWindow::SetSizeForTests(TOptional<FIntPoint> InInsidePx)
{
	TestSize = InInsidePx;
	Invalidate(EInvalidateWidgetReason::Layout);
}

FVector2D SPersonalUIGlobalInventoryWindow::ComputeDesiredSize(float) const
{
	const FIntPoint S = InsidePx();
	return FVector2D(PersonalUIScale::Units(S.X), PersonalUIScale::Units(S.Y));
}

void SPersonalUIGlobalInventoryWindow::Add(const FString& Name, const TSharedRef<SWidget>& Widget, TFunction<FIntRect(FIntPoint Size)> Rect)
{
	Pieces.Add({Name, Widget, MoveTemp(Rect)});
	Children.Add(Widget);
}

int32 SPersonalUIGlobalInventoryWindow::ItemsTopPx() const
{
	using namespace PersonalUIGlobalInventory;
	using namespace PersonalUIGlobalInventoryWindowData;
	const int32 Cat = Filter().Category;
	const int32 Groups = Cat == INDEX_NONE ? 0 : PersonalUIGlobalInventoryRules::SubGroups(PersonalUIGlobalInventoryRules::CategoryLetter(Cat)).Num();
	return Px(BoxesY + Groups * BoxPitch + BoxH + TableGap);
}

void SPersonalUIGlobalInventoryWindow::SetCategory(int32 Index, bool bOn)
{
	using namespace PersonalUIGlobalInventory;
	FFilter F = Filter();
	F.Category = bOn ? Index : INDEX_NONE;
	F.Subs.Reset();
	SetFilter(F, TEXT("category box"));
	if (Items)
	{
		Items->ScrollToRow(0);
	}
}

void SPersonalUIGlobalInventoryWindow::SetSub(const FString& Key, bool bOn)
{
	using namespace PersonalUIGlobalInventory;
	FFilter F = Filter();
	if (bOn) F.Subs.Add(Key); else F.Subs.Remove(Key);
	SetFilter(F, TEXT("sub-filter box"));
}

void SPersonalUIGlobalInventoryWindow::Construct(const FArguments& InArgs)
{
	Tab = PersonalUIGlobalInventory::LastTab();
	Build();
	ScaleChanged = PersonalUIScale::OnChanged().AddLambda([Weak = TWeakPtr<SPersonalUIGlobalInventoryWindow>(SharedThis(this))]
	{
		if (const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin())
		{
			W->Build();
		}
	});
}

void SPersonalUIGlobalInventoryWindow::Build()
{
	using namespace PersonalUIGlobalInventoryWindowData;
	using namespace PersonalUIGlobalInventoryRules;
	Step = PersonalUIScale::Step();
	++BuildCount;
	Children.Empty();
	Pieces.Reset();
	Checks.Reset();
	Buttons.Reset();
	const TWeakPtr<SPersonalUIGlobalInventoryWindow> Weak = SharedThis(this);
	const auto Shown = [Weak](ETab On) { return TAttribute<EVisibility>::CreateLambda([Weak, On] { const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin(); return W && W->Tab == On ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; }); };
	const auto ShownVisible = [Weak](ETab On) { return TAttribute<EVisibility>::CreateLambda([Weak, On] { const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin(); return W && W->Tab == On ? EVisibility::Visible : EVisibility::Collapsed; }); };
	const PersonalUIFonts::FSpec BodySpec = PersonalUIFonts::Body();
	const FSlateFontInfo BodyFont = PersonalUIFonts::Font(BodySpec);
	const int32 ButtonH = PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step);
	const int32 BoxPx = PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step);

	// The tab row (the window's head) and Close at its right.
	SAssignNew(TabRow, SPersonalUITabs).bSection(true).Tabs({TabName(ETab::Inventory), TabName(ETab::Characters), TabName(ETab::Settings)}).Selected(int32(Tab)).TopCss(PersonalUIMenu::TitleTabsTopCss)
		.WidthPx(PersonalUISizes::CssPx(DefaultWidthCss, Step))
		.OnTabClicked(FOnPersonalUIIndex::CreateLambda([Weak](int32 Index) { if (const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin()) W->ShowTab(ETab(FMath::Clamp(Index, 0, NumTabs - 1)), TEXT("click")); }));
	Add(TEXT("tabs"), TabRow.ToSharedRef(), [this](FIntPoint S) { return FIntRect(0, 0, S.X, PersonalUIMenu::SectionRowPx(Step)); });
	SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close)
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIGlobalInventoryWindow::Close(TEXT("close")); }));
	Add(TEXT("close"), CloseButton.ToSharedRef(), [this](FIntPoint S)
	{
		// Long check fixes (plan 46): the main menu window's place for Close.
		return PersonalUIMenu::ClosePx(S.X, Step);
	});

	const auto AddButton = [&](const TCHAR* Text, ETab On, TFunction<FIntRect(FIntPoint)> Rect, TFunction<bool()> Enabled, TFunction<void()> Do)
	{
		const FIntRect R0 = Rect(FIntPoint(10000, 10000));
		TSharedRef<SPersonalUIButton> B = SNew(SPersonalUIButton).Text(FText::FromString(Text)).FixedWidthPx(R0.Width())
			.IsEnabled_Lambda([Enabled] { return !Enabled || Enabled(); })
			.OnClicked(FSimpleDelegate::CreateLambda([Do] { Do(); }));
		B->SetVisibility(Shown(On));
		Buttons.Add(Text, B);
		Add(FString(TEXT("button ")) + Text, B, [Rect, ButtonH](FIntPoint S) { const FIntRect R = Rect(S); return FIntRect(R.Min, FIntPoint(R.Max.X, R.Min.Y + ButtonH)); });
	};
	const auto AddCheck = [&](const FString& Name, const FString& Label, TAttribute<EVisibility> Visible, TFunction<FIntRect(FIntPoint)> Rect, TFunction<bool()> Get, TFunction<void(bool)> Set,
		TOptional<FLinearColor> Ink = TOptional<FLinearColor>())
	{
		TSharedRef<SPersonalUICheck> C = SNew(SPersonalUICheck).Text(FText::FromString(Label)).LabelInk(Ink)
			.bChecked_Lambda([Get] { return Get(); })
			.OnChanged(FOnPersonalUIBool::CreateLambda([Set](bool bOn) { Set(bOn); }));
		// Long check fixes (plan 46): the check box takes the click on its box as on its text. With the window's SelfHitTestInvisible only
		// its text took a hit (the click bubbled up from it); shown, it is Visible.
		C->SetVisibility(TAttribute<EVisibility>::CreateLambda([Visible] { const EVisibility V = Visible.Get(); return V == EVisibility::SelfHitTestInvisible ? EVisibility::Visible : V; }));
		Checks.Add(Name, C);
		Add(TEXT("check ") + Name, C, MoveTemp(Rect));
	};
	/** A check's width: its box, the gap and its label. */
	const auto CheckW = [&](const FString& Label) { return BoxPx + Px(BoxTextGap) + TextPx(Label, BodyFont, Step) + Px(2.f); };

	// --- Global Inventory: the filter row ---
	SAssignNew(FilterInput, SPersonalUITextInput).WidthCss(int32(FilterW)).Text(FText::FromString(Filter().Text)).HintText(FText::FromString(TEXT("Filter"))).MaxLength(200)
		.OnTextChanged(FOnTextChanged::CreateLambda([](const FText& T)
		{
			FFilter F = Filter();
			F.Text = T.ToString();
			SetFilter(F, TEXT("typed"));
		}));
	FilterInput->SetVisibility(Shown(ETab::Inventory));
	Add(TEXT("input Filter"), FilterInput.ToSharedRef(), [this](FIntPoint) { return Css(Left, FirstY, FilterW, RowH); });
	AddButton(ResetButton, ETab::Inventory, [this](FIntPoint) { return Css(ResetX, FirstY, ResetW, RowH); }, nullptr, [Weak]
	{
		Reset(TEXT("Reset"));
		if (const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin())
		{
			W->FilterInput->SetText(FText::GetEmpty());
			W->Items->ScrollToRow(0);
		}
	});
	AddButton(ExportButton, ETab::Inventory, [this](FIntPoint) { return Css(ExportX, FirstY, ExportW, RowH); }, [] { return Result().Shown.Num() > 0; }, [] { ExportShown(TEXT("Export JSON")); });
	{
		// The count in grey at the right, centered on the row.
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(Px(RowH)), BodyFont, Step);
		TSharedRef<SWidget> Count = SNew(SBox).HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text_Lambda([] { return FText::FromString(CountText()); }).Font(BodyFont).ColorAndOpacity(FSlateColor(PersonalUIText::InkMuted()))
			];
		Count->SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak] { const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin(); return W && W->Tab == ETab::Inventory ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }));
		Add(TEXT("count"), Count, [this](FIntPoint S) { const int32 X0 = Px(ExportX + ExportW + 16.f); return FIntRect(X0, Px(FirstY), S.X - Px(Left), Px(FirstY + RowH)); });
	}

	// --- The categories, then Doubles and Worn after a wider gap ---
	{
		int32 X = Px(Left);
		for (int32 I = 0; I < NumCategories; ++I)
		{
			const FString Label = CategoryLabel(I);
			const int32 W = CheckW(Label), AtX = X;
			AddCheck(Label, Label, Shown(ETab::Inventory), [this, AtX, W](FIntPoint) { return FIntRect(AtX, Px(BoxesY), AtX + W, Px(BoxesY + BoxH)); },
				[I] { return Filter().Category == I; }, [Weak, I](bool bOn) { if (const TSharedPtr<SPersonalUIGlobalInventoryWindow> P = Weak.Pin()) P->SetCategory(I, bOn); });
			X += W + Px(BoxGap);
		}
		// Long check fixes (plan 46): Doubles and Worn follow Others with the row's own gap, their text orange.
		{
			const int32 W = CheckW(DoublesCheck), AtX = X;
			AddCheck(DoublesCheck, DoublesCheck, Shown(ETab::Inventory), [this, AtX, W](FIntPoint) { return FIntRect(AtX, Px(BoxesY), AtX + W, Px(BoxesY + BoxH)); },
				[] { return Filter().bDoubles; }, [](bool bOn) { FFilter F = Filter(); F.bDoubles = bOn; SetFilter(F, TEXT("Doubles")); }, ToggleInk);
			X += W + Px(BoxGap);
		}
		{
			const int32 W = CheckW(WornCheck), AtX = X;
			AddCheck(WornCheck, WornCheck, Shown(ETab::Inventory), [this, AtX, W](FIntPoint) { return FIntRect(AtX, Px(BoxesY), AtX + W, Px(BoxesY + BoxH)); },
				[] { return Filter().bWorn; }, [](bool bOn) { FFilter F = Filter(); F.bWorn = bOn; SetFilter(F, TEXT("Worn")); }, ToggleInk);
		}
	}
	// --- Every category's sub-filters, made once; only the ticked category's show (one row per group) ---
	for (int32 I = 0; I < NumCategories; ++I)
	{
		const TArray<TArray<FSub>>& Groups = SubGroups(CategoryLetter(I));
		for (int32 G = 0; G < Groups.Num(); ++G)
		{
			int32 X = Px(Left);
			const float Y = BoxesY + (G + 1) * BoxPitch;
			for (const FSub& Sub : Groups[G])
			{
				const FString Key = SubKey(Sub);
				const int32 W = CheckW(Sub.Label), AtX = X;
				const TAttribute<EVisibility> Visible = TAttribute<EVisibility>::CreateLambda([Weak, I]
				{
					const TSharedPtr<SPersonalUIGlobalInventoryWindow> P = Weak.Pin();
					return P && P->Tab == ETab::Inventory && Filter().Category == I ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed;
				});
				AddCheck(FString::Printf(TEXT("%s %s"), CategoryLabel(I), Sub.Label), Sub.Label, Visible, [this, AtX, W, Y](FIntPoint) { return FIntRect(AtX, Px(Y), AtX + W, Px(Y + BoxH)); },
					[Key] { return Filter().Subs.Contains(Key); }, [Weak, Key](bool bOn) { if (const TSharedPtr<SPersonalUIGlobalInventoryWindow> P = Weak.Pin()) P->SetSub(Key, bOn); });
				X += W + Px(BoxGap);
			}
		}
	}

	// --- The item table ---
	{
		SPersonalUIGlobalInventoryTable::FSource Src;
		Src.NumRows = [] { return Result().Shown.Num(); };
		Src.Serial = [] { return Result().Serial; };
		Src.Text = [](int32 R, int32 C) -> FString
		{
			const FResult& Res = Result();
			if (!Res.Shown.IsValidIndex(R)) return FString();
			const FRow& Row = Res.Rows[Res.Shown[R]];
			switch (C)
			{
			case 0: return Row.CharacterText();
			case 1: return Row.Name;
			case 2: return Row.Type;
			case 3: return Row.Effect;
			case 4: return Row.Info;
			default: return Row.Details;
			}
		};
		Src.Ink = [](int32 R, int32) -> FLinearColor
		{
			const FResult& Res = Result();
			return Res.Shown.IsValidIndex(R) && Res.Rows[Res.Shown[R]].bStub ? PersonalUIText::InkDisabled() : PersonalUIText::Ink();
		};
		Src.Icon = [](int32 R, FPersonalUIBackpackItem& Out)
		{
			const FResult& Res = Result();
			if (!Res.Shown.IsValidIndex(R)) return false;
			const FRow& Row = Res.Rows[Res.Shown[R]];
			Out.Guid = Row.Guid ? Row.Guid : 1;
			Out.IconId = Row.Icon;
			Out.OverlayId = Row.Overlay;
			Out.UnderlayId = Row.Underlay;
			Out.Effects = Row.Effects;
			Out.ItemType = Row.ItemType;
			Out.Count = Row.Stack;
			return Row.Icon != 0;
		};
		Src.Selected = [](int32 R) { const FResult& Res = Result(); return Res.Shown.IsValidIndex(R) && IsSelected(Res.Rows[Res.Shown[R]]); };
		Src.Clicked = [](int32 R) { ClickRow(R); };
		// Plan 57: a row's hover card, from the item database's record; held, it closes when its row is no longer shown.
		Src.OpenCard = [](int32 R, const TSharedPtr<SPersonalUIPopupAnchor>& Anchor, FVector2D Pointer)
		{
			const FResult& Res = Result();
			PersonalUIItemDb::FItem Record;
			bool bLive = false;
			if (!Res.Shown.IsValidIndex(R) || !RecordOf(R, Record, bLive))
			{
				return false;
			}
			const FRow& Row = Res.Rows[Res.Shown[R]];
			const FString Character = Row.Character, Storage = Row.Storage;
			const int32 Guid = Row.Guid;
			return PersonalUIHoverCard::OpenRecord(Anchor, Record, bLive, Pointer, [Character, Storage, Guid] { return IsShown(Character, Storage, Guid); });
		};
		Src.HeadClicked = [](int32 C) { ClickHead(EColumn(FMath::Clamp(C, 0, NumColumns - 1))); };
		Src.Sorted = [](bool& bUp) { return int32(SortedColumn(Sort(), bUp)); };
		TArray<SPersonalUIGlobalInventoryTable::FColumn> Cols;
		// Long check fixes (plan 46, item 21, gvbz 2026-12-10): Character 150, Item Name 230, Type 130, Effect 110, Info 100 css px; Details
		// takes the rest and grows with the window (was 160, 270, 180, 150, 170; Type 120 before gvbz's answer to prompt 1). The 40 css px
		// before Character are the item icons' column (kept as built).
		static const float Widths[NumColumns] = {150.f, 230.f, 130.f, 110.f, 100.f, 0.f};
		for (int32 C = 0; C < NumColumns; ++C)
		{
			Cols.Add({ColumnLabel(EColumn(C)), Widths[C]});
		}
		SAssignNew(Items, SPersonalUIGlobalInventoryTable, MoveTemp(Src)).Columns(Cols).IconCss(40.f);
		Items->SetVisibility(ShownVisible(ETab::Inventory));
		Add(TEXT("items"), Items.ToSharedRef(), [this](FIntPoint S) { return FIntRect(Px(Left), ItemsTopPx(), S.X - Px(Left), S.Y - Px(16.f)); });
	}

	// --- Characters: the table, Remove under it at the left ---
	{
		SPersonalUIGlobalInventoryTable::FSource Src;
		Src.NumRows = [Weak] { const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin(); return W ? W->Lines.Num() : 0; };
		Src.Serial = [Weak] { const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin(); return W ? W->LinesSerial : 0; };
		Src.Text = [Weak](int32 R, int32 C) -> FString
		{
			const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin();
			if (!W || !W->Lines.IsValidIndex(R)) return FString();
			const FCharacterLine& L = W->Lines[R];
			return C == 0 ? L.Name : C == 1 ? PersonalUIGlobalInventoryRules::Commas(L.Items) : L.Updated;
		};
		Src.Ink = [](int32, int32 C) { return C == 1 ? ValueGreen() : C == 2 ? PersonalUIText::InkMuted() : PersonalUIText::Ink(); };
		Src.Selected = [Weak](int32 R) { const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin(); return W && W->Lines.IsValidIndex(R) && W->Lines[R].Name == W->SelectedCharacter; };
		Src.Clicked = [Weak](int32 R) { if (const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin()) W->SelectCharacter(R); };
		SAssignNew(CharactersTable, SPersonalUIGlobalInventoryTable, MoveTemp(Src)).Columns({{TEXT("Character"), 300.f}, {TEXT("Items"), 140.f}, {TEXT("Updated"), 0.f}});
		CharactersTable->SetVisibility(ShownVisible(ETab::Characters));
		Add(TEXT("characters"), CharactersTable.ToSharedRef(), [this, ButtonH](FIntPoint S) { return FIntRect(Px(Left), Px(FirstY), S.X - Px(Left), S.Y - Px(16.f) - ButtonH - Px(16.f)); });
		AddButton(RemoveButton, ETab::Characters, [this, ButtonH](FIntPoint S) { const int32 Y = S.Y - Px(16.f) - ButtonH; return FIntRect(Px(Left), Y, Px(Left + RemoveW), Y + ButtonH); },
			[Weak] { const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin(); return W && CanRemove(W->SelectedCharacter); },
			[Weak] { if (const TSharedPtr<SPersonalUIGlobalInventoryWindow> W = Weak.Pin()) AskRemove(W->SelectedCharacter); });
	}

	// --- Settings ---
	AddCheck(AppraiseCheck, AppraiseCheck, Shown(ETab::Settings), [this](FIntPoint) { return Css(Left, FirstY + 5.f, 400.f, BoxH); },
		[] { return AppraiseAutomatically(); }, [](bool bOn) { SetAppraiseAutomatically(bOn, TEXT("check box")); });
	AddCheck(SearchCheck, SearchCheck, Shown(ETab::Settings), [this](FIntPoint) { return Css(Left, FirstY + 5.f + SettingsPitch, 400.f, BoxH); },
		[] { return SearchContainers(); }, [](bool bOn) { SetSearchContainers(bOn, TEXT("check box")); });
	AddButton(ImportButton, ETab::Settings, [this](FIntPoint) { return Css(Left, FirstY + 2.f * SettingsPitch + 8.f, ImportW, RowH); }, [] { return CanImport(); },
		[] { ImportWithPicker(TEXT("Import VGI Database...")); });

	ShowTab(Tab, TEXT("open"));
	Invalidate(EInvalidateWidgetReason::ChildOrder);
}

void SPersonalUIGlobalInventoryWindow::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	// The places from the size being drawn (standards 3.8): a new size moves the pieces in place.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	Placed.Reset();
	for (const FPiece& P : Pieces)
	{
		if (!P.Widget || !ArrangedChildren.Accepts(P.Widget->GetVisibility()))
		{
			continue;
		}
		const FIntRect R = P.Rect(Size);
		Placed.Add(P.Name, R);
		ArrangedChildren.AddWidget(FArrangedWidget(P.Widget.ToSharedRef(), AllottedGeometry.MakeChild(FVector2f(PersonalUIScale::Units(R.Width()), PersonalUIScale::Units(R.Height())),
			FSlateLayoutTransform(FVector2f(PersonalUIScale::Units(R.Min.X), PersonalUIScale::Units(R.Min.Y))))));
	}
}

void SPersonalUIGlobalInventoryWindow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The store's changes (a revision compare on a frame with none) and the result when they or the filter changed.
	PersonalUIGlobalInventory::Update();
	// Characters: the lines read again twice a second while the tab shows (from what is loaded: nothing is read from disk here).
	const double Now = FPlatformTime::Seconds();
	if (Tab == PersonalUIGlobalInventory::ETab::Characters && Now >= NextLinesRead)
	{
		NextLinesRead = Now + 0.5;
		TArray<PersonalUIGlobalInventory::FCharacterLine> New = PersonalUIGlobalInventory::CharacterLines();
		bool bSame = New.Num() == Lines.Num();
		for (int32 I = 0; bSame && I < New.Num(); ++I)
		{
			bSame = New[I].Name == Lines[I].Name && New[I].Items == Lines[I].Items && New[I].Updated == Lines[I].Updated;
		}
		if (!bSame)
		{
			Lines = MoveTemp(New);
			++LinesSerial;
		}
	}
}

void SPersonalUIGlobalInventoryWindow::ShowTab(PersonalUIGlobalInventory::ETab InTab, const TCHAR* Source)
{
	const bool bChanged = Tab != InTab;
	Tab = InTab;
	PersonalUIGlobalInventory::SetLastTab(Tab);
	if (TabRow && TabRow->GetSelected() != int32(Tab))
	{
		TabRow->SetSelected(int32(Tab));
	}
	NextLinesRead = 0.0;
	if (bChanged)
	{
		PersonalUIGlobalInventory::Log(FString::Printf(TEXT("window: the %s tab (%s)"), PersonalUIGlobalInventory::TabName(Tab), Source));
	}
}

void SPersonalUIGlobalInventoryWindow::SelectCharacter(int32 Line)
{
	if (Lines.IsValidIndex(Line))
	{
		SelectedCharacter = Lines[Line].Name;
	}
}

TSharedPtr<SWidget> SPersonalUIGlobalInventoryWindow::GetPiece(const FString& Name) const
{
	for (const FPiece& P : Pieces)
	{
		if (P.Name == Name) return P.Widget;
	}
	return nullptr;
}

int32 SPersonalUIGlobalInventoryWindow::MinInsideWidthPx(int32 Step)
{
	return 2 * PersonalUISizes::CssPx(PersonalUIGlobalInventoryWindowData::Left, Step) + PersonalUIGlobalInventoryWindowData::LongestBoxRowPx(Step);
}

TSharedPtr<SPersonalUICheck> SPersonalUIGlobalInventoryWindow::GetCheck(const FString& Label) const
{
	const TSharedPtr<SPersonalUICheck>* C = Checks.Find(Label);
	return C ? *C : nullptr;
}

TSharedPtr<SPersonalUIButton> SPersonalUIGlobalInventoryWindow::GetButton(const FString& Label) const
{
	const TSharedPtr<SPersonalUIButton>* B = Buttons.Find(Label);
	return B ? *B : nullptr;
}

bool SPersonalUIGlobalInventoryWindow::HasKeyboardInside() const
{
	return FilterInput && FilterInput->IsEditing();
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window on the desk

namespace PersonalUIGlobalInventoryWindow
{
using namespace PersonalUIGlobalInventoryWindowData;

FPersonalUIWindowSpec Spec()
{
	FPersonalUIWindowSpec S;
	S.Id = WindowId;
	S.Title.Reset();
	S.bClose = false;
	S.bPin = false;
	S.bSnaps = true;
	S.Resize = EPersonalUIResize::All;
	S.bOwnLook = true;
	S.FramePxAt = [](int32 Step) { return PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step); };
	const double Frame = 2.0 * PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, 100);
	S.DefaultInsideCss = FVector2D(DefaultWidthCss - Frame, DefaultHeightCss - Frame);
	S.MinInsideCss = FVector2D(MinWidthCss - Frame, MinHeightCss - Frame);
	// Plan 57: at most 1720 wide (no limit down); the desk cuts a saved wider size to it, and to the screen, when the window opens.
	S.MaxInsideCss = FVector2D(MaxWidthCss - Frame, 0.0);
	// Long check fixes (plan 46): never narrower than the longest row of check boxes needs: it ends as far from the right frame as the
	// row starts from the left (16 css px), worked out at each step.
	S.MinInsideWidthPx = [](int32 Step) { return SPersonalUIGlobalInventoryWindow::MinInsideWidthPx(Step); };
	S.DefaultPlace = FVector2D(0.5, 0.5);
	// The tab row moves it (4.1); a tab or Close keeps its press.
	S.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(TabRowCss, Step); };
	S.OnClosed = [](const FString& Source)
	{
		FWindowState& W = WindowState();
		if (!W.bClosingOwn && W.Content)
		{
			Close(*Source);
		}
	};
	return S;
}

bool IsOpen()
{
	return WindowState().Content.IsValid() && PersonalUIWindows::IsOpen(WindowId);
}

bool IsAvailable()
{
	return PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::GlobalInventory);
}

TSharedPtr<SPersonalUIGlobalInventoryWindow> Content()
{
	return WindowState().Content;
}

void Open(const TCHAR* Why)
{
	FWindowState& W = WindowState();
	if (!PersonalUIWindows::HasLayer() || !FPersonalNewInterface::IsActive() || !IsAvailable())
	{
		return;
	}
	if (IsOpen())
	{
		PersonalUIWindows::Desk().Raise(WindowId);
		return;
	}
	W.Content = SNew(SPersonalUIGlobalInventoryWindow);
	// No title bar: the tab row is the window's head (as Find Target's); the line under the tabs runs over the frame.
	const TSharedRef<SWidget> Framed = SNew(SPersonalUIWindow)
		.bFullFrame(false)
		.BodyTopPx_Lambda([] { return PersonalUISizes::CssPx(TabRowCss, PersonalUIScale::Step()); })
		.BandLinesPx_Lambda([]
		{
			const int32 Step = PersonalUIScale::Step();
			return TArray<int32>{PersonalUISizes::CssPx(TabRowCss, Step) - PersonalUISizes::Px(PersonalUISizes::ESize::TabLine, Step)};
		})
		[
			W.Content.ToSharedRef()
		];
	PersonalUIWindows::Open(Spec(), Framed);
	Log(FString::Printf(TEXT("window open on the %s tab (%s): %s"), TabName(LastTab()), Why, *PersonalUIWindows::Describe(WindowId)));
}

void Close(const TCHAR* Why)
{
	FWindowState& W = WindowState();
	if (!W.Content)
	{
		return;
	}
	const bool bHadKeyboard = W.Content->HasKeyboardInside();
	W.Content.Reset();
	{
		TGuardValue<bool> Guard(W.bClosingOwn, true);
		if (PersonalUIWindows::IsOpen(WindowId))
		{
			PersonalUIWindows::Close(WindowId, Why);
		}
	}
	Log(FString::Printf(TEXT("window closed (%s)"), Why));
	if (bHadKeyboard && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

void Toggle(const TCHAR* Why)
{
	if (IsOpen()) Close(Why); else Open(Why);
}

void NoteSwitched(bool bOn)
{
	if (!bOn)
	{
		Close(TEXT("Enable Global Inventory off"));
	}
}

void ShowTab(ETab InTab, const TCHAR* Why)
{
	SetLastTab(InTab);
	if (const TSharedPtr<SPersonalUIGlobalInventoryWindow> C = WindowState().Content)
	{
		C->ShowTab(InTab, Why);
	}
}

void ResetForTests()
{
	Close(TEXT("tests"));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// personal.UI.GlobalInventory (the run and the tests)

namespace PersonalUIGlobalInventoryConsole
{
	using namespace PersonalUIGlobalInventory;
	using namespace PersonalUIGlobalInventoryWindow;

	void Say(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: GlobalInventory (console) %s"), *Text);
	}

	FString Middle(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget || !Widget->GetVisibility().IsVisible())
		{
			return TEXT("not shown");
		}
		const FVector2D At = FVector2D(Widget->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
		return FString::Printf(TEXT("%.0f %.0f"), At.X, At.Y);
	}

	FString Where(const TArray<FString>& Args)
	{
		const FString What = Args.Num() > 1 ? Args[1].ToLower() : FString();
		const FString Rest = Args.Num() > 2 ? FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")) : FString();
		const TSharedPtr<SPersonalUIGlobalInventoryWindow> C = Content();
		if (!C)
		{
			return TEXT("the window is closed");
		}
		if (What == TEXT("tab"))
		{
			for (int32 I = 0; I < NumTabs; ++I)
			{
				if (Rest.Replace(TEXT(" "), TEXT("")).Equals(FString(TabName(ETab(I))).Replace(TEXT(" "), TEXT("")), ESearchCase::IgnoreCase) && C->GetTabRow() && C->GetTabRow()->GetTabs().IsValidIndex(I))
				{
					return Middle(C->GetTabRow()->GetTabs()[I]);
				}
			}
			return TEXT("no such tab");
		}
		if (What == TEXT("close"))
		{
			return Middle(C->GetCloseButton());
		}
		if (What == TEXT("row") || What == TEXT("head") || What == TEXT("line") || What == TEXT("cell"))
		{
			// row <n> [column], head <column>, line <n> (Characters).
			TArray<FString> P;
			Rest.ParseIntoArrayWS(P);
			const int32 A = P.Num() > 0 ? FCString::Atoi(*P[0]) : 0, B = P.Num() > 1 ? FCString::Atoi(*P[1]) : 1;
			const TSharedPtr<SPersonalUIGlobalInventoryTable> T = What == TEXT("line") ? C->GetCharacters() : C->GetItems();
			const TOptional<FVector2D> At = T ? (What == TEXT("head") ? T->CellMiddle(-1, A) : T->CellMiddle(A, What == TEXT("line") ? 0 : B)) : TOptional<FVector2D>();
			return At.IsSet() ? FString::Printf(TEXT("%.0f %.0f"), At->X, At->Y) : FString(TEXT("not in view"));
		}
		if (What == TEXT("window"))
		{
			return PersonalUIWindows::Describe(WindowId);
		}
		if (What == TEXT("drag"))
		{
			// drag band|left|right|top|bottom|topleft|topright|bottomleft|bottomright <dx> <dy>: a point on the tab row's free part or on
			// the frame's edge or corner, and that point moved by dx, dy (desktop pixels): "x1 y1 x2 y2" for the run's drag.
			TArray<FString> P;
			Rest.ParseIntoArrayWS(P);
			if (P.Num() < 3) return TEXT("drag <where> <dx> <dy>");
			const FGeometry& G = C->GetPaintSpaceGeometry();
			const FVector2D A = FVector2D(G.GetAbsolutePositionAtCoordinates(FVector2f(0.f, 0.f))), B = FVector2D(G.GetAbsolutePositionAtCoordinates(FVector2f(1.f, 1.f)));
			const double F = PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, PersonalUIScale::Step()) / 2.0;
			const FString E = P[0].ToLower();
			FVector2D At((A.X + B.X) / 2, (A.Y + B.Y) / 2);
			if (E == TEXT("band")) At = FVector2D(A.X + (B.X - A.X) * 0.6, A.Y + PersonalUISizes::CssPx(TabRowCss, PersonalUIScale::Step()) / 2.0);
			if (E.Contains(TEXT("left"))) At.X = A.X - F;
			if (E.Contains(TEXT("right"))) At.X = B.X + F;
			if (E.Contains(TEXT("top"))) At.Y = A.Y - F;
			if (E.Contains(TEXT("bottom"))) At.Y = B.Y + F;
			return FString::Printf(TEXT("%.0f %.0f %.0f %.0f"), At.X, At.Y, At.X + FCString::Atod(*P[1]), At.Y + FCString::Atod(*P[2]));
		}
		if (What == TEXT("pagetab"))
		{
			// The front main menu window's page tab by name (Cantrips, Luminance).
			const TSharedPtr<SPersonalUIMenuWindow> M = PersonalUIMenu::FindWidget(PersonalUIMenu::FrontWindow());
			const TSharedPtr<SPersonalUITabs> Tabs = M ? M->GetPageTabs() : nullptr;
			const int32 CharSection = PersonalUIMenu::FindSection(TEXT("Character"));
			const TArray<const TCHAR*>& Pages = PersonalUIMenu::Sections()[CharSection].Pages;
			for (int32 I = 0; Tabs && I < Pages.Num(); ++I)
			{
				if (Rest.Equals(Pages[I], ESearchCase::IgnoreCase) && Tabs->GetTabs().IsValidIndex(I)) return Middle(Tabs->GetTabs()[I]);
			}
			return TEXT("no such page tab");
		}
		if (What == TEXT("question"))
		{
			// The open question window's button by its text.
			const TSharedPtr<SPersonalUIConfirm> Q = PersonalUIQuestion::Current();
			for (const TSharedPtr<SPersonalUIButton>& B : Q ? Q->GetButtons() : TArray<TSharedPtr<SPersonalUIButton>>())
			{
				if (B && B->GetText().ToString().Equals(Rest, ESearchCase::IgnoreCase)) return Middle(B);
			}
			return TEXT("no question");
		}
		if (What == TEXT("box"))
		{
			// Plan 46 (a client run): a check box's box itself (not its text), its middle: box Others.
			const TSharedPtr<SWidget> Piece = C->GetPiece(TEXT("check ") + Rest);
			if (!Piece || !Piece->GetVisibility().IsVisible())
			{
				return TEXT("not shown");
			}
			const FGeometry& G = Piece->GetPaintSpaceGeometry();
			const FVector2D At = FVector2D(G.GetAbsolutePositionAtCoordinates(FVector2f(0.f, 0.5f)));
			return FString::Printf(TEXT("%.0f %.0f"), At.X + PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, PersonalUIScale::Step()) / 2.0, At.Y);
		}
		// A placed piece by its name: "button Reset", "check Armor", "check Armor Adept", "input Filter".
		return Middle(C->GetPiece(What + TEXT(" ") + Rest));
	}

	FString Rows(int32 Count)
	{
		const FResult& R = Result();
		TArray<FString> Out;
		for (int32 I = 0; I < R.Shown.Num() && I < Count; ++I)
		{
			const FRow& Row = R.Rows[R.Shown[I]];
			Out.Add(FString::Printf(TEXT("%s | %s | %s | %s | %s | %s%s"), *Row.CharacterText(), *Row.Name, *Row.Type, *Row.Effect, *Row.Info, *Row.Details, Row.bStub ? TEXT(" (stub)") : TEXT("")));
		}
		return FString::Printf(TEXT("%s; %d rows: %s"), *CountText(), Out.Num(), *FString::Join(Out, TEXT(" || ")));
	}

	FAutoConsoleCommand Command(TEXT("personal.UI.GlobalInventory"),
		TEXT("New interface, Global Inventory: open, close, toggle, tab <name>; filter <text>, category <n|-1>, sub <group:tag> <0|1>, doubles|worn <0|1>, head <column>, reset, ")
		TEXT("click <row>, export, rows [n], appraise|containers <0|1>, import <path>, remove <name>, lines; where tab <name>|close|row <n> [col]|head <col>|line <n>|window|box <check name>|<piece name>; describe."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("describe"));
			const auto Arg = [&Args](int32 I) { return Args.IsValidIndex(I) ? FCString::Atoi(*Args[I]) : 0; };
			const auto Tail = [&Args](int32 From) { return Args.Num() > From ? FString::Join(TArrayView<const FString>(Args).RightChop(From), TEXT(" ")) : FString(); };
			FFilter F = Filter();
			if (Verb == TEXT("open")) Open(TEXT("console"));
			else if (Verb == TEXT("close")) Close(TEXT("console"));
			else if (Verb == TEXT("toggle")) Toggle(TEXT("console"));
			else if (Verb == TEXT("tab"))
			{
				for (int32 I = 0; I < NumTabs; ++I)
				{
					if (Tail(1).Replace(TEXT(" "), TEXT("")).Equals(FString(TabName(ETab(I))).Replace(TEXT(" "), TEXT("")), ESearchCase::IgnoreCase) || Tail(1) == FString::FromInt(I)) ShowTab(ETab(I), TEXT("console"));
				}
			}
			else if (Verb == TEXT("filter")) { F.Text = Tail(1); SetFilter(F, TEXT("console")); }
			else if (Verb == TEXT("category")) { F.Category = Arg(1) >= 0 && Arg(1) < PersonalUIGlobalInventoryRules::NumCategories ? Arg(1) : INDEX_NONE; F.Subs.Reset(); SetFilter(F, TEXT("console")); }
			else if (Verb == TEXT("sub")) { if (Arg(2)) F.Subs.Add(Tail(1).LeftChop(2).TrimEnd()); else F.Subs.Remove(Tail(1).LeftChop(2).TrimEnd()); SetFilter(F, TEXT("console")); }
			else if (Verb == TEXT("doubles")) { F.bDoubles = Arg(1) != 0; SetFilter(F, TEXT("console")); }
			else if (Verb == TEXT("worn")) { F.bWorn = Arg(1) != 0; SetFilter(F, TEXT("console")); }
			else if (Verb == TEXT("head")) ClickHead(PersonalUIGlobalInventoryRules::EColumn(FMath::Clamp(Arg(1), 0, PersonalUIGlobalInventoryRules::NumColumns - 1)));
			else if (Verb == TEXT("reset")) Reset(TEXT("console"));
			else if (Verb == TEXT("click")) ClickRow(Arg(1));
			else if (Verb == TEXT("export")) Say(TEXT("exported to ") + ExportShown(TEXT("console")));
			else if (Verb == TEXT("rows")) Say(Rows(Args.Num() > 1 ? Arg(1) : 10));
			else if (Verb == TEXT("appraise")) SetAppraiseAutomatically(Arg(1) != 0, TEXT("console"));
			else if (Verb == TEXT("containers")) SetSearchContainers(Arg(1) != 0, TEXT("console"));
			else if (Verb == TEXT("import")) ImportFile(Tail(1), TEXT("console"));
			else if (Verb == TEXT("remove")) Say(Remove(Tail(1), TEXT("console")) ? TEXT("removed") : TEXT("not removed"));
			else if (Verb == TEXT("lines"))
			{
				TArray<FString> L;
				for (const FCharacterLine& C : CharacterLines()) L.Add(FString::Printf(TEXT("%s %d %s"), *C.Name, C.Items, *C.Updated));
				Say(FString::Printf(TEXT("lines (%d): %s"), L.Num(), *FString::Join(L, TEXT("; "))));
			}
			else if (Verb == TEXT("where")) Say(FString::Printf(TEXT("where %s: %s"), *Tail(1), *Where(Args)));
			else if (Verb == TEXT("marknew") || Verb == TEXT("listnew") || Verb == TEXT("putnew") || Verb == TEXT("appraise1"))
			{
				// For the client run: marknew keeps the carried items' ids; listnew logs those carried now and not then (new item <n>: <id>);
				// putnew <chest> <n> puts the n-th new one in a container; appraise1 <id> appraises one object quietly (the server's
				// appraisal target, for /delete). Nothing acts on a class or a name.
				static TArray<int32> Marked;
				UACEClientSubsystem* Client = PersonalUITargetBar::Client();
				const TSharedPtr<FACESession> S = Client ? Client->GetSession() : nullptr;
				if (!S) { Say(TEXT("not in the world")); return; }
				const auto Carried = [&S]
				{
					TArray<int32> Out;
					const int32 Player = S->GetPlayerGuid();
					TArray<int32> Side;
					S->GetPlayerPackGuids(Side);
					TArray<int32> Packs = {Player};
					Packs.Append(Side);
					for (const int32 Pack : Packs) { TArray<int32> G; S->GetPackItemGuids(Pack, G); Out.Append(G); }
					return Out;
				};
				if (Verb == TEXT("marknew")) { Marked = Carried(); Say(FString::Printf(TEXT("marked %d carried items"), Marked.Num())); }
				else if (Verb == TEXT("appraise1"))
				{
					const int32 Guid = int32(FParse::HexNumber(*Tail(1)));
					PersonalUIAuto::MarkQuiet(Guid, FPlatformTime::Seconds());
					Client->RequestBackgroundAppraisal(Guid);
					Say(FString::Printf(TEXT("appraise1 %08X"), uint32(Guid)));
				}
				else
				{
					TArray<int32> New;
					for (const int32 G : Carried()) if (!Marked.Contains(G)) New.Add(G);
					if (Verb == TEXT("listnew"))
					{
						for (int32 I = 0; I < New.Num(); ++I) Say(FString::Printf(TEXT("new item %d: %08X"), I + 1, uint32(New[I])));
						Say(FString::Printf(TEXT("new items: %d"), New.Num()));
					}
					else if (Args.Num() > 2)
					{
						const int32 Into = int32(FParse::HexNumber(*Args[1])), N = Arg(2);
						if (New.IsValidIndex(N - 1)) { Client->SendPutItemInContainer(New[N - 1], Into, 0, false); Say(FString::Printf(TEXT("putnew %08X into %08X"), uint32(New[N - 1]), uint32(Into))); }
						else Say(TEXT("putnew: no such new item"));
					}
				}
			}
			Say(FString::Printf(TEXT("%s; window %s on the %s tab"), *Describe(), IsOpen() ? *PersonalUIWindows::Describe(WindowId) : TEXT("closed"), TabName(LastTab())));
		}));
}
