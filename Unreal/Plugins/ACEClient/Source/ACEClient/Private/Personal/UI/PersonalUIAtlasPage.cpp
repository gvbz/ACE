#include "Personal/UI/PersonalUIAtlasPage.h"
#include "Mods/ACEWaypoint.h"
#include "Mods/ACEWaypointFilePicker.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAtlas.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITableHead.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIAtlasPageData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	float UnitsOf(int32 Px)
	{
		return PersonalUIScale::Units(Px);
	}

	FText Txt(const FString& S) { return FText::FromString(S); }

	FLinearColor Green() { return FLinearColor::FromSRGBColor(FColor(0x79, 0xD2, 0x79)); }
	/** The destination's name under the table, as drawn (236, 222, 120). */
	FLinearColor NameYellow() { return FLinearColor::FromSRGBColor(FColor(236, 222, 120)); }

	/** 5066 as 5,066. */
	FString Thousands(int32 Value)
	{
		FString Digits = FString::FromInt(FMath::Abs(Value));
		for (int32 At = Digits.Len() - 3; At > 0; At -= 3)
		{
			Digits.InsertAt(At, TEXT(","));
		}
		return Value < 0 ? TEXT("-") + Digits : Digits;
	}

	/** One line in a box BoxH pixels high, centered on its capitals (the theme's rule). */
	TSharedRef<SBox> CenteredLine(const TAttribute<FText>& Text, const FSlateFontInfo& Font, const TAttribute<FSlateColor>& Color, int32 BoxH, int32 Step,
		EHorizontalAlignment Align = HAlign_Left)
	{
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, UnitsOf(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(Color).Clipping(EWidgetClipping::ClipToBounds)
			];
	}

	/** The table's ground under its rows. */
	class SGround : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SGround) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, Size.Y, PersonalUITableHead::Ground());
			return Layer + 1;
		}
	};
}

void SPersonalUIAtlasPage::Construct(const FArguments& InArgs)
{
	WindowId = InArgs._WindowId;
	Step = PersonalUIScale::Step();
	SetVisibility(EVisibility::SelfHitTestInvisible);
	PersonalUIAtlas::EnsureLoaded();
	Build();
}

FIntRect SPersonalUIAtlasPage::RectCss(float X, float Y, float W, float H) const
{
	using namespace PersonalUIAtlasPageData;
	return FIntRect(Css(X, Step), Css(Y, Step), Css(X + W, Step), Css(Y + H, Step));
}

void SPersonalUIAtlasPage::Build()
{
	using namespace PersonalUIAtlasPageData;
	const TWeakPtr<SPersonalUIAtlasPage> Weak = SharedThis(this);
	const FPersonalUIPageArea Area = FPersonalUIPageArea::ForSection(PersonalUIMenu::FindSection(TEXT("World")), Step);
	Canvas = SNew(SPersonalUIPxCanvas);
	Canvas->SetSizePx(FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("World")), Step));
	const float Left = Area.Left(), Top = Area.Top(), Width = Area.Width();

	// The top row, 32 css px high: Search by Name, the type list, Import Atlas...
	const float ImportW = 152.f, TypesW = 172.f, Between = 8.f;
	const float SearchW = Width - ImportW - TypesW - 2.f * Between;
	SAssignNew(Search, SPersonalUITextInput).WidthCss(FMath::RoundToInt(SearchW)).HintText(Txt(TEXT("Search by Name")))
		.OnTextChanged(FOnTextChanged::CreateLambda([Weak](const FText& Text) { if (const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin()) { P->SetSearch(Text.ToString()); } }));
	Canvas->Add(Search.ToSharedRef(), RectCss(Left, Top, SearchW, 32.f));
	BuildTypes();
	{
		const FIntRect Place = RectCss(Left + Width - ImportW, Top, ImportW, 32.f);
		SAssignNew(Import, SPersonalUIButton).Text(Txt(TEXT("Import Atlas..."))).bCssWidth(true).FixedWidthPx(Place.Width())
			.OnClicked(FSimpleDelegate::CreateLambda([Weak] { if (const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin()) { P->PressImport(); } }));
		Canvas->Add(Import.ToSharedRef(), FIntRect(Place.Min, Place.Min + FIntPoint(Place.Width(), PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step))));
	}

	// Under it, in the small text: the count at the left, the hint at the right.
	{
		const PersonalUIFonts::FSpec Small = PersonalUIFonts::Small();
		const int32 LineH = PersonalUIFonts::LineHeightPx(Small, Step);
		const FSlateColor Muted(PersonalUIText::InkMuted());
		TSharedRef<SWidget> Count = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left)
			[
				SNew(STextBlock).Font(PersonalUIFonts::Font(Small)).ColorAndOpacity(Muted)
				.Text_Lambda([Weak] { const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin(); return P ? P->CountTextValue : FText(); })
			];
		TSharedRef<SWidget> Hint = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Font(PersonalUIFonts::Font(Small)).ColorAndOpacity(Muted).Text(Txt(TEXT("Click a Location to Set It as the Destination")))
			];
		const int32 Y = Css(Top + 43.f, Step);
		Canvas->Add(Count, FIntRect(Css(Left + 2.f, Step), Y, Css(Left + Width * 0.5f, Step), Y + LineH));
		Canvas->Add(Hint, FIntRect(Css(Left + Width * 0.5f, Step), Y, Css(Left + Width - 2.f, Step), Y + LineH));
	}

	// The table in its scroll box, with the standard scrollbar (standards 3.8); the head row stays in place over it.
	{
		const float TableH = Area.Bottom() - TableBottomRoomCss - TableTopCss;
		TableRect = RectCss(Left, TableTopCss, Width, TableH);
		SAssignNew(Content, SPersonalUIPxCanvas);
		Content->SetFollowWidth(true);
		Ground = SNew(SGround);
		Content->Add(Ground.ToSharedRef(), FIntRect());
		SAssignNew(Table, SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(Width)).HeightCss(FMath::RoundToInt(TableH)).StepCss(int32(RowCss))
			[
				Content.ToSharedRef()
			];
		Table->SetViewHeightPx(TableRect.Height());
		Canvas->Add(Table.ToSharedRef(), TableRect);
	}

	// Under the table: Destination, then the place's name and its coordinates.
	{
		const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
		const FSlateFontInfo Font = PersonalUIFonts::Font(Body);
		const int32 LineH = PersonalUIFonts::LineHeightPx(Body, Step);
		TSharedRef<SWidget> Line = SNew(SHorizontalBox).Visibility(EVisibility::HitTestInvisible)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Font(Font).ColorAndOpacity(FSlateColor(PersonalUIText::InkMuted())).Text(Txt(TEXT("Destination")))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(UnitsOf(Css(12.f, Step)), 0.f, 0.f, 0.f)
			[
				SNew(STextBlock).Font(Font).ColorAndOpacity(FSlateColor(NameYellow()))
				.Visibility_Lambda([Weak] { const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin(); return P && !P->DestinationNameValue.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				.Text_Lambda([Weak] { const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin(); return P ? P->DestinationNameValue : FText(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(UnitsOf(Css(14.f, Step)), 0.f, 0.f, 0.f)
			[
				SNew(STextBlock).Font(Font).ColorAndOpacity(FSlateColor(Green()))
				.Text_Lambda([Weak] { const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin(); return P ? P->DestinationCoordinatesValue : FText(); })
			];
		const int32 Y = Css(Area.Bottom() - 24.f, Step);
		Canvas->Add(Line, FIntRect(Css(Left + 2.f, Step), Y, Css(Left + Width, Step), Y + LineH));
	}
	ChildSlot[Canvas.ToSharedRef()];
	Refresh();
}

void SPersonalUIAtlasPage::BuildTypes()
{
	using namespace PersonalUIAtlasPageData;
	// The type list: All Types, then every type in the data by name. The list is made again only when the data's types change.
	const TWeakPtr<SPersonalUIAtlasPage> Weak = SharedThis(this);
	const FPersonalUIPageArea Area = FPersonalUIPageArea::ForSection(PersonalUIMenu::FindSection(TEXT("World")), Step);
	TArray<FString> Options = {TEXT("All Types")};
	Options.Append(PersonalUIAtlas::Types());
	if (Types && Options == TypeNames)
	{
		return;
	}
	if (Types)
	{
		Canvas->RemoveAll({TSharedPtr<SWidget>(Types)});
	}
	TypeNames = Options;
	TypeOption = FMath::Max(0, TypeNames.IndexOfByKey(TypeFilter));
	if (TypeOption == 0)
	{
		TypeFilter.Reset();
	}
	const float ImportW = 152.f, TypesW = 172.f, Between = 8.f;
	SAssignNew(Types, SPersonalUISelect).WidthCss(int32(TypesW)).Options(TypeNames).Selected(TypeOption).MaxRows(12)
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([Weak](int32 Index) { if (const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin()) { P->SetType(Index); } }));
	Canvas->AddOnTop(Types.ToSharedRef(), RectCss(Area.Left() + Area.Width() - ImportW - Between - TypesW, Area.Top(), TypesW, 32.f));
}

void SPersonalUIAtlasPage::BuildHead()
{
	using namespace PersonalUIAtlasPageData;
	if (Head)
	{
		Canvas->RemoveAll({Head});
		Head.Reset();
	}
	HeadTexts.Reset();
	// Name, Type, Location (right, 13 css px before the table's end); the heads do not sort.
	const float W = float(ContentW) * 100.f / float(Step);
	const FPersonalUITableColumn Columns[] = {{TEXT("Name"), 2.f, 462.f}, {TEXT("Type"), 462.f, 640.f}, {TEXT("Location"), 640.f, W - 5.f, HAlign_Right}};
	TSharedRef<SWidget> NewHead = PersonalUITableHead::Make(Columns, ContentW, Filtered.Num() > 0, Step, HeadTexts);
	Head = NewHead;
	Canvas->AddOnTop(NewHead, FIntRect(TableRect.Min.X, TableRect.Min.Y, TableRect.Min.X + ContentW, TableRect.Min.Y + Css(RowCss, Step)));
}

void SPersonalUIAtlasPage::SetSearch(const FString& Text)
{
	const FString Trimmed = Text.TrimStartAndEnd();
	if (Trimmed != SearchText)
	{
		SearchText = Trimmed;
		AtlasSeen = -1;
	}
}

void SPersonalUIAtlasPage::SetType(int32 Option)
{
	Option = TypeNames.IsValidIndex(Option) ? Option : 0;
	if (Option != TypeOption)
	{
		TypeOption = Option;
		TypeFilter = Option > 0 ? TypeNames[Option] : FString();
		AtlasSeen = -1;
	}
}

void SPersonalUIAtlasPage::Filter()
{
	using namespace PersonalUIAtlasPageData;
	const TArray<FACEWaypointLandmark>& Places = PersonalUIAtlas::Places();
	Filtered.Reset(Places.Num());
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		if ((TypeFilter.IsEmpty() || Places[I].Type == TypeFilter) && (SearchText.IsEmpty() || Places[I].Name.Contains(SearchText, ESearchCase::IgnoreCase)))
		{
			Filtered.Add(I);
		}
	}
	CountTextValue = Txt(FString::Printf(TEXT("%s of %s Locations"), *Thousands(Filtered.Num()), *Thousands(Places.Num())));
	// The table: the head's row, then a row for each place; the bar's room only while there is something to scroll.
	const int32 RowH = Css(RowCss, Step);
	const int32 ContentH = RowH * (Filtered.Num() + 1);
	const bool bNewBar = ContentH > TableRect.Height();
	const int32 NewContentW = TableRect.Width() - (bNewBar ? SPersonalUIScrollbar::ThicknessPx() : 0);
	const bool bHeadChange = !Head || bNewBar != bBar || NewContentW != ContentW;
	bBar = bNewBar;
	ContentW = NewContentW;
	Content->SetSizePx(FIntPoint(ContentW, ContentH));
	Content->SetRect(Ground.ToSharedRef(), FIntRect(0, RowH, ContentW, ContentH));
	if (Table->GetOffsetPx() > FMath::Max(0, ContentH - TableRect.Height()))
	{
		Table->SetOffsetPx(float(FMath::Max(0, ContentH - TableRect.Height())));
	}
	if (bHeadChange || (Filtered.Num() > 0) != bHeadRows)
	{
		// The head row draws the table's ground behind itself only while there are rows.
		bHeadRows = Filtered.Num() > 0;
		BuildHead();
	}
	Ground->SetVisibility(Filtered.Num() > 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	PlaceRows(true);
}

void SPersonalUIAtlasPage::PlaceRows(bool bForce)
{
	using namespace PersonalUIAtlasPageData;
	const int32 RowH = Css(RowCss, Step);
	// As many row widgets as can show at once, and two more.
	const int32 Wanted = TableRect.Height() / FMath::Max(1, RowH) + 2;
	const TWeakPtr<SPersonalUIAtlasPage> Weak = SharedThis(this);
	const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Body());
	const FSlateColor Ink(PersonalUIText::Ink());
	while (Rows.Num() < Wanted)
	{
		const int32 Slot = Rows.Num();
		Cells.AddDefaulted();
		const auto Cell = [Weak, Slot](int32 Column)
		{
			return TAttribute<FText>::CreateLambda([Weak, Slot, Column] { const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin(); return P && P->Cells.IsValidIndex(Slot) ? P->Cells[Slot][Column] : FText(); });
		};
		TSharedRef<SBox> Name = CenteredLine(Cell(0), Font, Ink, RowH, Step);
		Name->SetWidthOverride(UnitsOf(Css(452.f, Step)));
		TSharedRef<SBox> Type = CenteredLine(Cell(1), Font, Ink, RowH, Step);
		Type->SetWidthOverride(UnitsOf(Css(170.f, Step)));
		TSharedRef<SBox> Location = CenteredLine(Cell(2), Font, Ink, RowH, Step, HAlign_Right);
		TSharedRef<SPersonalUIQuestsRow> Row = SNew(SPersonalUIQuestsRow)
			.bGreyGrounds(true)
			.bSelected_Lambda([Weak, Slot] { const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin(); return P && P->Selected != INDEX_NONE && P->Selected == P->First + Slot; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, Slot] { if (const TSharedPtr<SPersonalUIAtlasPage> P = Weak.Pin()) { P->ClickPlace(P->First + Slot); } }))
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(UnitsOf(Css(10.f, Step)), 0.f, 0.f, 0.f)[SNew(SBox).HeightOverride(UnitsOf(RowH))[Name]]
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(UnitsOf(Css(470.f, Step)), 0.f, 0.f, 0.f)[SNew(SBox).HeightOverride(UnitsOf(RowH))[Type]]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, 0.f, UnitsOf(Css(13.f, Step)), 0.f)[SNew(SBox).HeightOverride(UnitsOf(RowH))[Location]]
			];
		Rows.Add(Row);
		Content->Add(Row, FIntRect());
		++RowsMadeCount;
		bForce = true;
	}
	// The first place in view: the rows scrolled under the head row are not shown.
	const int32 NewFirst = FMath::Clamp(FMath::FloorToInt(Table->GetOffsetPx() / float(FMath::Max(1, RowH))), 0, FMath::Max(0, Filtered.Num() - 1));
	if (!bForce && NewFirst == First)
	{
		return;
	}
	First = NewFirst;
	++RowUpdateCount;
	const TArray<FACEWaypointLandmark>& Places = PersonalUIAtlas::Places();
	for (int32 Slot = 0; Slot < Rows.Num(); ++Slot)
	{
		const int32 Index = First + Slot;
		const bool bShown = Filtered.IsValidIndex(Index) && Places.IsValidIndex(Filtered[Index]);
		const EVisibility Wanted2 = bShown ? EVisibility::Visible : EVisibility::Collapsed;
		if (Rows[Slot]->GetVisibility() != Wanted2)
		{
			Rows[Slot]->SetVisibility(Wanted2);
		}
		if (!bShown)
		{
			continue;
		}
		const FACEWaypointLandmark& Place = Places[Filtered[Index]];
		Cells[Slot][0] = Txt(Place.Name);
		Cells[Slot][1] = Txt(Place.Type);
		Cells[Slot][2] = Txt(ACEWaypoint::Format(Place.Coordinates));
		Content->SetRect(Rows[Slot].ToSharedRef(), FIntRect(0, RowH * (Index + 1), ContentW, RowH * (Index + 2)));
	}
}

void SPersonalUIAtlasPage::UpdateDestination()
{
	using namespace PersonalUIAtlasPageData;
	Selected = INDEX_NONE;
	FString Name;
	if (PersonalUIMapDestination::Has())
	{
		// The place's name only when the destination is a place of the atlas (same name and coordinates).
		const FPersonalUIMapDestination& Destination = PersonalUIMapDestination::Get();
		const TArray<FACEWaypointLandmark>& Places = PersonalUIAtlas::Places();
		if (!Destination.Name.IsEmpty())
		{
			for (int32 I = 0; I < Filtered.Num(); ++I)
			{
				const FACEWaypointLandmark& Place = Places[Filtered[I]];
				if (Place.Name == Destination.Name && Place.Coordinates.Equals(Destination.Coordinates, 1e-9))
				{
					Selected = I;
					Name = Place.Name;
					break;
				}
			}
			if (Selected == INDEX_NONE && Places.ContainsByPredicate([&Destination](const FACEWaypointLandmark& Place) { return Place.Name == Destination.Name && Place.Coordinates.Equals(Destination.Coordinates, 1e-9); }))
			{
				Name = Destination.Name;
			}
		}
	}
	DestinationNameValue = Txt(Name);
	DestinationCoordinatesValue = Txt(PersonalUIMapDestination::CoordinatesText());
}

void SPersonalUIAtlasPage::Refresh()
{
	// The data changed (the load, an import), or the search or the type: the list again.
	const int32 Atlas = PersonalUIAtlas::Serial();
	const bool bListed = Atlas != AtlasSeen;
	if (bListed)
	{
		if (TypesOfAtlas != Atlas)
		{
			TypesOfAtlas = Atlas;
			BuildTypes();
		}
		AtlasSeen = Atlas;
		Filter();
		OffsetSeen = Table->GetOffsetPx();
	}
	else if (Table->GetOffsetPx() != OffsetSeen)
	{
		OffsetSeen = Table->GetOffsetPx();
		PlaceRows(false);
	}
	const int32 Destination = PersonalUIMapDestination::Serial();
	if (bListed || Destination != DestinationSeen)
	{
		DestinationSeen = Destination;
		UpdateDestination();
	}
}

FString SPersonalUIAtlasPage::CellText(int32 Slot, int32 Column) const
{
	return Cells.IsValidIndex(Slot) && Column >= 0 && Column < 3 && Rows[Slot]->GetVisibility() == EVisibility::Visible ? Cells[Slot][Column].ToString() : FString();
}

void SPersonalUIAtlasPage::ClickPlace(int32 FilteredIndex)
{
	const TArray<FACEWaypointLandmark>& Places = PersonalUIAtlas::Places();
	if (Filtered.IsValidIndex(FilteredIndex) && Places.IsValidIndex(Filtered[FilteredIndex]))
	{
		// The place is the destination and the Map page's view is centered on it; the Map page is not opened, its zoom is kept.
		const FACEWaypointLandmark Place = Places[Filtered[FilteredIndex]];
		PersonalUIWorld::GoTo(Place.Coordinates, Place.Name, 0, TEXT("Atlas row"));
	}
}

void SPersonalUIAtlasPage::ScrollToPlace(int32 FilteredIndex)
{
	Table->SetOffsetPx(float(PersonalUISizes::CssPx(RowCss, Step) * FMath::Max(0, FilteredIndex)));
}

void SPersonalUIAtlasPage::PressImport()
{
	// His file picker (one at a time, shared with Waypoint); the file is read with his parser and its places go to the own file.
	const bool bOpened = ACEWaypointFilePicker::Open(FString(), [](const FString& Path, const FString& Error, bool bCancelled)
	{
		if (bCancelled)
		{
			return;
		}
		int32 Added = 0;
		FString Problem = Error;
		const bool bRead = Problem.IsEmpty() && PersonalUIAtlas::ImportFile(Path, Added, Problem);
		const FString Text = bRead ? FString::Printf(TEXT("Atlas: %d new locations imported."), Added) : FString::Printf(TEXT("Atlas: the file could not be imported. %s"), *Problem);
		PersonalUIWorld::Log(FString::Printf(TEXT("import '%s': %s"), *Path, *Text));
		FPersonalNewInterface::ShowRetailNotice(PersonalUIHud::Binder(), Text);
	});
	if (!bOpened)
	{
		PersonalUIWorld::Log(TEXT("import: a file picker is already open"));
	}
}

TSharedPtr<SWidget> SPersonalUIAtlasPage::Piece(const FString& What, int32 N) const
{
	if (What == TEXT("row"))
	{
		const int32 Slot = N - 1 - First;
		return Rows.IsValidIndex(Slot) && Rows[Slot]->GetVisibility() == EVisibility::Visible ? TSharedPtr<SWidget>(Rows[Slot]) : nullptr;
	}
	if (What == TEXT("search"))
	{
		return Search;
	}
	if (What == TEXT("types"))
	{
		return Types;
	}
	if (What == TEXT("import"))
	{
		return Import;
	}
	return nullptr;
}

void SPersonalUIAtlasPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	Refresh();
}
