#include "Personal/UI/PersonalUIMapPage.h"
#include "Framework/Application/SlateApplication.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/PersonalAdminTeleport.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIGemHeading.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMapPerf.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIMapPageData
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

	/** The values' green (#79D279, as the Character page's values) and the plain ink. */
	FLinearColor Green() { return FLinearColor::FromSRGBColor(FColor(0x79, 0xD2, 0x79)); }

	/** One line in a box BoxH pixels high, centered on its capitals (the theme's rule). */
	TSharedRef<SBox> CenteredLine(const TAttribute<FText>& Text, const FSlateFontInfo& Font, const TAttribute<FSlateColor>& Color, int32 BoxH, int32 Step)
	{
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(0.f, UnitsOf(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(Color).Clipping(EWidgetClipping::ClipToBounds)
			];
	}

	/** A gem's sign name from its label: lower case with underscores (as the Backpack page's gems). */
	FString SymbolOf(const FString& Name)
	{
		return Name.ToLower().Replace(TEXT(" "), TEXT("_"));
	}
}

const TArray<FString>& SPersonalUIMapPage::GemNames()
{
	// Interim tooltips. The sign of Center on Character, Zoom In and Zoom Out are the client's own; Compass and Clear were made for
	// this page (Personal\UI_Theme\Mockups\Tools\Signs_2026-12-04_map_gems.py).
	static const TArray<FString> Names = {TEXT("Compass"), TEXT("Zoom In"), TEXT("Zoom Out"), TEXT("Center on Character"), TEXT("Clear"), TEXT("ACCPP Wiki")};
	return Names;
}

void SPersonalUIMapPage::Construct(const FArguments& InArgs)
{
	WindowId = InArgs._WindowId;
	Step = PersonalUIScale::Step();
	SetVisibility(EVisibility::SelfHitTestInvisible);
	Build();
}

FIntRect SPersonalUIMapPage::RectCss(float X, float Y, float W, float H) const
{
	using namespace PersonalUIMapPageData;
	return FIntRect(Css(X, Step), Css(Y, Step), Css(X + W, Step), Css(Y + H, Step));
}

FIntPoint SPersonalUIMapPage::BodyPx() const
{
	return FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("World")), Step) + ExtraPx;
}

FIntRect SPersonalUIMapPage::MapRectPx() const
{
	using namespace PersonalUIMapPageData;
	const FIntPoint Body = BodyPx();
	const int32 Pad = Css(FPersonalUIPageArea::PadCss, Step);
	return FIntRect(Pad, Css(MapTopCss, Step), Body.X - Pad - Css(ColumnCss + ColumnGapCss, Step), Body.Y - Pad);
}

FIntRect SPersonalUIMapPage::ColumnRectPx() const
{
	using namespace PersonalUIMapPageData;
	const FIntPoint Body = BodyPx();
	const int32 Pad = Css(FPersonalUIPageArea::PadCss, Step);
	return FIntRect(Body.X - Pad - Css(ColumnCss, Step), 0, Body.X - Pad, Body.Y);
}

FIntRect SPersonalUIMapPage::ListRectPx() const
{
	using namespace PersonalUIMapPageData;
	// In the column: from under the Waypoints heading to the content area's bottom line.
	return FIntRect(0, Css(ListTopCss, Step), Css(ColumnCss, Step), BodyPx().Y - Css(FPersonalUIPageArea::PadCss, Step));
}

void SPersonalUIMapPage::Build()
{
	using namespace PersonalUIMapPageData;
	++BuildCount;
	const TWeakPtr<SPersonalUIMapPage> Weak = SharedThis(this);
	Canvas = SNew(SPersonalUIPxCanvas);
	Column = SNew(SPersonalUIPxCanvas);
	const float Pad = FPersonalUIPageArea::PadCss;

	// Dereth with its gems, toward the line's right end: Compass, Zoom In, Zoom Out, Center on Character.
	{
		TArray<FPersonalUIHeadingGemSpec> Gems;
		FPersonalUIHeadingGemSpec Compass;
		Compass.Symbol = SymbolOf(GemNames()[0]);
		Compass.On = TAttribute<bool>::CreateLambda([] { return PersonalUIWorld::IsCompassShown(); });
		// The show state only; the Compass itself is map build 3.
		Compass.OnClicked = FSimpleDelegate::CreateLambda([] { PersonalUIWorld::SetCompassShown(!PersonalUIWorld::IsCompassShown(), TEXT("gem")); });
		Gems.Add(Compass);
		FPersonalUIHeadingGemSpec In;
		In.Symbol = SymbolOf(GemNames()[1]);
		In.OnClicked = FSimpleDelegate::CreateLambda([Weak] { if (const TSharedPtr<SPersonalUIMapPage> P = Weak.Pin()) { P->Surface->ZoomBy(PersonalUIWorld::GemZoomFactor); } });
		Gems.Add(In);
		FPersonalUIHeadingGemSpec Out;
		Out.Symbol = SymbolOf(GemNames()[2]);
		Out.OnClicked = FSimpleDelegate::CreateLambda([Weak] { if (const TSharedPtr<SPersonalUIMapPage> P = Weak.Pin()) { P->Surface->ZoomBy(1.0 / PersonalUIWorld::GemZoomFactor); } });
		Gems.Add(Out);
		FPersonalUIHeadingGemSpec Center;
		Center.Symbol = SymbolOf(GemNames()[3]);
		// A toggle: on while the map follows the character. On: the map goes to the character; off: it stays where it is.
		Center.On = TAttribute<bool>::CreateLambda([] { return PersonalUIWorld::IsFollowing(); });
		Center.OnClicked = FSimpleDelegate::CreateLambda([]
		{
			if (PersonalUIWorld::IsFollowing())
			{
				PersonalUIWorld::StopFollowing(TEXT("gem"));
			}
			else
			{
				PersonalUIWorld::CenterOnCharacter(TEXT("gem"));
			}
		});
		Gems.Add(Center);
		// The wiki gem (2026-12-05), last in the list given and second on the line (between Compass and Zoom In), there only while Wiki Window is on (the heading keeps it apart from the line's four own gems): it opens the wiki window and
		// closes it again, lit while the window is open. Its face is the ACCPP symbol (a picture per look).
		FPersonalUIHeadingGemSpec Wiki;
		Wiki.Symbol = TEXT("wiki");
		Wiki.Shown = TAttribute<bool>::CreateLambda([] { return PersonalUIWiki::IsOn(); });
		Wiki.On = TAttribute<bool>::CreateLambda([] { return PersonalUIWiki::IsWindowOpenOrMinimized(); });
		Wiki.OnClicked = FSimpleDelegate::CreateLambda([] { PersonalUIWiki::ToggleWindow(TEXT("gem")); });
		Gems.Add(Wiki);
		SAssignNew(MapHeading, SPersonalUIGemHeading).Text(Txt(TEXT("Dereth"))).Gems(Gems).Order({0, WikiHeadingGem, 1, 2, 3}).TailCss(HeadingTailCss);
	}
	SAssignNew(Surface, SPersonalUIMapSurface);

	// The right column: Position, Destination, Show, Waypoints.
	const auto AddHeading = [this](const TCHAR* Name, float Y)
	{
		TSharedRef<SPersonalUIHeading> H = SNew(SPersonalUIHeading).Text(Txt(Name)).WidthCss(int32(ColumnCss));
		Headings.Add(H);
		Column->Add(H, RectCss(0.f, Y, ColumnCss, 20.f));
	};
	const auto AddValue = [this, Weak](const TCHAR* Name, int32 Which, float Y, bool bGreen)
	{
		TSharedRef<SPersonalUICharacterRow> Row = SNew(SPersonalUICharacterRow).Label(Txt(Name))
			.Value_Lambda([Weak, Which] { const TSharedPtr<SPersonalUIMapPage> P = Weak.Pin(); return P ? P->Values[Which] : FText(); })
			.ValueColor(FSlateColor(bGreen ? Green() : PersonalUIText::Ink())).Visibility(EVisibility::HitTestInvisible);
		ValueRows.Add(Row);
		Column->Add(Row, RectCss(0.f, Y, ColumnCss, float(PersonalUISizes::ValueRowCss)));
	};
	AddHeading(TEXT("Position"), Pad);
	AddValue(TEXT("Coordinates"), 0, 44.f, true);
	AddValue(TEXT("Date"), 1, 72.f, false);
	AddValue(TEXT("Time"), 2, 100.f, false);
	{
		// Destination: one gem toward the line's right end, with the same tail of line after it as the last gem on Dereth.
		TArray<FPersonalUIHeadingGemSpec> Gems;
		FPersonalUIHeadingGemSpec Clear;
		Clear.Symbol = SymbolOf(GemNames()[4]);
		Clear.Enabled = TAttribute<bool>::CreateLambda([] { return PersonalUIMapDestination::Has(); });
		Clear.OnClicked = FSimpleDelegate::CreateLambda([] { PersonalUIMapDestination::Clear(TEXT("gem")); });
		Gems.Add(Clear);
		SAssignNew(DestinationHeading, SPersonalUIGemHeading).Text(Txt(TEXT("Destination"))).Gems(Gems).TailCss(HeadingTailCss);
		Column->Add(DestinationHeading.ToSharedRef(), RectCss(0.f, 138.f, ColumnCss, 20.f));
	}
	AddValue(TEXT("Coordinates"), 3, 166.f, true);
	AddValue(TEXT("Distance"), 4, 194.f, false);
	AddHeading(TEXT("Show"), 232.f);
	SAssignNew(Filter, SPersonalUITextInput).WidthCss(int32(ColumnCss)).HintText(Txt(TEXT("Filter Map by Name"))).Text(Txt(PersonalUIWorld::Filter()))
		.OnTextChanged(FOnTextChanged::CreateLambda([](const FText& Text) { PersonalUIWorld::SetFilter(Text.ToString().TrimStartAndEnd()); }));
	Column->Add(Filter.ToSharedRef(), RectCss(0.f, 262.f, ColumnCss, 32.f));
	{
		// The check boxes in two columns, as drawn.
		using PersonalUIWorld::EShow;
		struct FPlace { EShow Which; float X; int32 Row; };
		const FPlace Places[] = {{EShow::Towns, 8.f, 0}, {EShow::Portals, 8.f, 1}, {EShow::PointsOfInterest, 8.f, 2},
			{EShow::Labels, 160.f, 0}, {EShow::ActiveRoute, 160.f, 1}, {EShow::DungeonLayout, 160.f, 2}, {EShow::FillWalkableAreas, 160.f, 3}};
		const int32 Line = PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, Step);
		const int32 Box = PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step);
		for (const FPlace& Place : Places)
		{
			const EShow Which = Place.Which;
			const FString Label = PersonalUIWorld::ShowLabel(Which);
			TSharedRef<SPersonalUICheck> Check = SNew(SPersonalUICheck).Text(Txt(Label))
				.bChecked_Lambda([Which] { return PersonalUIWorld::Show(Which); })
				.OnChanged(FOnPersonalUIBool::CreateLambda([Which](bool bOn) { PersonalUIWorld::SetShow(Which, bOn, TEXT("click")); }));
			Checks.Add(Check);
			const int32 Width = Box + PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step) + PersonalUIText::CssWidthPx(Label, PersonalUISizes::EText::Body, Step);
			const FIntPoint Min(Css(Place.X, Step), Css(306.f + 28.f * Place.Row, Step));
			Column->Add(Check, FIntRect(Min, Min + FIntPoint(Width, FMath::Max(Box, Line))));
		}
	}
	AddHeading(TEXT("Waypoints"), 426.f);
	{
		// The list: rows as a table's (29 css px), the standard scrollbar only when there is something to scroll.
		const FIntRect ListRect = ListRectPx();
		SAssignNew(ListContent, SPersonalUIPxCanvas);
		ListContent->SetFollowWidth(true);
		SAssignNew(ListBox, SPersonalUIScrollBox).WidthCss(int32(ColumnCss)).HeightCss(FMath::RoundToInt(float(ListRect.Height()) * 100.f / float(Step))).StepCss(int32(ListRowCss))
			[
				ListContent.ToSharedRef()
			];
		ListBox->SetViewHeightPx(ListRect.Height());
		Column->Add(ListBox.ToSharedRef(), ListRect);
	}

	Canvas->Add(MapHeading.ToSharedRef(), FIntRect());
	Canvas->Add(Surface.ToSharedRef(), FIntRect());
	Canvas->Add(Column.ToSharedRef(), FIntRect());
	ChildSlot
	[
		SAssignNew(TipAnchor, SPersonalUIPopupAnchor)
		[
			Canvas.ToSharedRef()
		]
	];
	for (int32 I = 0; I < 4; ++I)
	{
		Tips.Add({MapHeading->GetGems()[I], GemNames()[I]});
	}
	Tips.Add({MapHeading->GetExtraGems()[0], GemNames()[WikiGem]});
	Tips.Add({DestinationHeading->GetGems()[0], GemNames()[4]});
	LayOut();
	Refresh(FPlatformTime::Seconds());
}

void SPersonalUIMapPage::LayOut()
{
	using namespace PersonalUIMapPageData;
	++LayOutCount;
	// A new size moves the pieces in place (standards 3.8): the map takes the room, the column keeps its width and gets longer.
	const FIntPoint Body = BodyPx();
	const FIntRect Map = MapRectPx();
	Canvas->SetSizePx(Body);
	const int32 HeadingTop = Css(FPersonalUIPageArea::PadCss, Step);
	Canvas->SetRect(MapHeading.ToSharedRef(), FIntRect(Map.Min.X, HeadingTop, Map.Max.X, HeadingTop + PersonalUIFonts::LineHeightPx(PersonalUIFonts::Section(), Step)));
	Canvas->SetRect(Surface.ToSharedRef(), Map);
	const FIntRect ColumnRect = ColumnRectPx();
	Canvas->SetRect(Column.ToSharedRef(), ColumnRect);
	Column->SetSizePx(ColumnRect.Size());
	const FIntRect ListRect = ListRectPx();
	Column->SetRect(ListBox.ToSharedRef(), ListRect);
	ListBox->SetViewHeightPx(ListRect.Height());
}

void SPersonalUIMapPage::SetExtraPx(FIntPoint Extra)
{
	Extra = FIntPoint(FMath::Max(0, Extra.X), FMath::Max(0, Extra.Y));
	if (Extra != ExtraPx)
	{
		ExtraPx = Extra;
		LayOut();
	}
}

FString SPersonalUIMapPage::ValueText(int32 Which) const
{
	return Which >= 0 && Which < 5 ? Values[Which].ToString() : FString();
}

FString SPersonalUIMapPage::RowText(int32 Row) const
{
	return RowTexts.IsValidIndex(Row) && Row < RowsShown ? RowTexts[Row].ToString() : FString();
}

void SPersonalUIMapPage::ClickRow(int32 Row)
{
	const TArray<SPersonalUIMapSurface::FPlace>& Listed = Surface->GetListed();
	if (Listed.IsValidIndex(Row))
	{
		// The place becomes the destination; the map is not moved (the place is in view, or one of the group just clicked).
		const SPersonalUIMapSurface::FPlace Place = Listed[Row];
		PersonalUIMapDestination::Set(Place.Map, Place.Name, Place.DungeonLandblock, TEXT("Waypoints row"));
	}
}

void SPersonalUIMapPage::UpdateList()
{
	using namespace PersonalUIMapPageData;
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::UpdateList);
	PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::RowUpdates);
	const TArray<SPersonalUIMapSurface::FPlace>& Listed = Surface->GetListed();
	const TWeakPtr<SPersonalUIMapPage> Weak = SharedThis(this);
	const int32 RowH = Css(ListRowCss, Step);
	const int32 ContentW = Css(ColumnCss, Step) - SPersonalUIScrollbar::ThicknessPx();
	// The rows are kept: a list of the same length only gets new texts. More rows are made only for a list longer than any before.
	while (Rows.Num() < Listed.Num())
	{
		const int32 Index = Rows.Num();
		RowTexts.AddDefaulted();
		TSharedRef<SBox> Line = CenteredLine(TAttribute<FText>::CreateLambda([Weak, Index] { const TSharedPtr<SPersonalUIMapPage> P = Weak.Pin(); return P && P->RowTexts.IsValidIndex(Index) ? P->RowTexts[Index] : FText(); }),
			PersonalUIFonts::Font(PersonalUIFonts::Body()), FSlateColor(PersonalUIText::Ink()), RowH, Step);
		TSharedRef<SPersonalUIQuestsRow> Row = SNew(SPersonalUIQuestsRow)
			.bGreyGrounds(true)
			.bSelected_Lambda([Weak, Index] { const TSharedPtr<SPersonalUIMapPage> P = Weak.Pin(); return P && P->SelectedRowIndex == Index; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, Index] { if (const TSharedPtr<SPersonalUIMapPage> P = Weak.Pin()) { P->ClickRow(Index); } }))
			[
				SNew(SBox).Padding(UnitsOf(Css(10.f, Step)), 0.f, UnitsOf(Css(8.f, Step)), 0.f)[Line]
			];
		Rows.Add(Row);
		PersonalUIMapPerf::Count(PersonalUIMapPerf::ECounter::RowsMade);
		ListContent->Add(Row, FIntRect(0, RowH * Index, ContentW, RowH * (Index + 1)));
	}
	RowsShown = Listed.Num();
	const FPersonalUIMapDestination& Destination = PersonalUIMapDestination::Get();
	SelectedRowIndex = INDEX_NONE;
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const bool bShown = I < RowsShown;
		const EVisibility Wanted = bShown ? EVisibility::Visible : EVisibility::Collapsed;
		if (Rows[I]->GetVisibility() != Wanted)
		{
			Rows[I]->SetVisibility(Wanted);
		}
		if (bShown)
		{
			if (RowTexts[I].ToString() != Listed[I].Name)
			{
				RowTexts[I] = Txt(Listed[I].Name);
			}
			if (SelectedRowIndex == INDEX_NONE && PersonalUIMapDestination::Has() && Destination.Coordinates.Equals(Listed[I].Map, 1e-9)
				&& Destination.DungeonLandblock == Listed[I].DungeonLandblock && (Destination.Name.IsEmpty() || Destination.Name == Listed[I].Name))
			{
				SelectedRowIndex = I;
			}
		}
	}
	const FIntPoint ContentSize(ContentW, RowH * RowsShown);
	if (ListContent->GetSizePx() != ContentSize)
	{
		ListContent->SetSizePx(ContentSize);
	}
	// A shorter list: the scroll box brings its own offset back in range once the content is measured (its tick).
}

void SPersonalUIMapPage::Refresh(double Now)
{
	using namespace PersonalUIMapPageData;
	const PersonalUIMapPerf::FScope Timed(PersonalUIMapPerf::ETimer::PageRefresh);
	// The character's coordinates and the distance: when the character moved (or the destination changed).
	const FACEPosition Player = PersonalUIWorld::Player();
	const bool bMoved = !bPlayerSeen || Player.CellId != PlayerSeen.CellId || !Player.Location.Equals(PlayerSeen.Location, 0.0);
	const int32 Destination = PersonalUIMapDestination::Serial();
	if (bMoved)
	{
		bPlayerSeen = true;
		PlayerSeen = Player;
		const FString Text = Player.IsValid() ? ACEWaypoint::Format(ACEWaypoint::Coordinates(Player)) : FString();
		if (Values[0].ToString() != Text)
		{
			Values[0] = Txt(Text);
		}
	}
	if (bMoved || Destination != DistanceOfDestination)
	{
		DistanceOfDestination = Destination;
		const FString Coordinates = PersonalUIMapDestination::CoordinatesText();
		if (Values[3].ToString() != Coordinates)
		{
			Values[3] = Txt(Coordinates);
		}
		const FString Distance = PersonalUIMapDestination::DistanceText(Player);
		if (Values[4].ToString() != Distance)
		{
			Values[4] = Txt(Distance);
		}
	}
	// The date and the hour: looked at once a second.
	if (Now >= NextDate)
	{
		NextDate = Now + 1.0;
		FString Date, Time;
		PersonalUIWorld::DerethDateTime(Date, Time);
		if (Values[1].ToString() != Date)
		{
			Values[1] = Txt(Date);
		}
		if (Values[2].ToString() != Time)
		{
			Values[2] = Txt(Time);
		}
	}
	if (Surface->ListSerial() != ListSerialSeen || Destination != DestinationSeen)
	{
		ListSerialSeen = Surface->ListSerial();
		DestinationSeen = Destination;
		UpdateList();
	}
	TickTips(Now);
}

void SPersonalUIMapPage::TickTips(double Now)
{
	using namespace PersonalUIMapPageData;
	if (!TipAnchor || !FSlateApplication::IsInitialized())
	{
		return;
	}
	// A gem's tooltip after half a second over it; gone when the pointer leaves or a button goes down (as the Backpack's).
	TSharedPtr<SWidget> Over;
	const FString* Text = nullptr;
	for (const TPair<TWeakPtr<SWidget>, FString>& Tip : Tips)
	{
		const TSharedPtr<SWidget> Widget = Tip.Key.Pin();
		if (Widget && Widget->IsHovered())
		{
			Over = Widget;
			Text = &Tip.Value;
			break;
		}
	}
	const bool bPressed = FSlateApplication::Get().GetPressedMouseButtons().Num() > 0;
	if (Over != TipOver.Pin() || bPressed)
	{
		TipOver = Over;
		TipSince = bPressed ? TNumericLimits<double>::Max() : Now;
		if (bTipOpen)
		{
			bTipOpen = false;
			if (TipAnchor->IsOpen() && !TipAnchor->IsMenuOpen())
			{
				TipAnchor->Close();
			}
		}
		return;
	}
	if (Over && Text && !bTipOpen && Now - TipSince >= 0.5)
	{
		bTipOpen = true;
		TipAnchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(Txt(*Text)), FSlateApplication::Get().GetCursorPos() + PersonalUITipPlace::OffsetPx(Step), false);
	}
}

TSharedPtr<SWidget> SPersonalUIMapPage::Piece(const FString& What, int32 N) const
{
	if (What == TEXT("map"))
	{
		return Surface;
	}
	if (What == TEXT("gem"))
	{
		return N >= 0 && N < 4 ? TSharedPtr<SWidget>(MapHeading->GetGems()[N]) : N == 4 ? TSharedPtr<SWidget>(DestinationHeading->GetGems()[0])
			: N == WikiGem ? TSharedPtr<SWidget>(MapHeading->GetExtraGems()[0]) : nullptr;
	}
	if (What == TEXT("row"))
	{
		return Rows.IsValidIndex(N - 1) && N - 1 < RowsShown ? TSharedPtr<SWidget>(Rows[N - 1]) : nullptr;
	}
	if (What == TEXT("check"))
	{
		return Checks.IsValidIndex(N - 1) ? TSharedPtr<SWidget>(Checks[N - 1]) : nullptr;
	}
	if (What == TEXT("filter"))
	{
		return Filter;
	}
	return nullptr;
}

void SPersonalUIMapPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	if (Step == PersonalUIScale::Step())
	{
		// The page's size beyond the normal one, from the frame being laid out.
		const FIntPoint Base = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("World")), Step);
		const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
		SetExtraPx(FIntPoint(Size.X - Base.X, Size.Y - Base.Y));
	}
	Refresh(FPlatformTime::Seconds());
}

FReply SPersonalUIMapPage::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// The page has no click there; for admin use the Development Dashboard may take it (its switch, off at the start).
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && ValueRows.IsValidIndex(3)
		&& ValueRows[3]->GetTickSpaceGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition()) && PersonalAdminTeleport::TakeDestinationClick())
		return FReply::Handled();
	return SCompoundWidget::OnMouseButtonDown(MyGeometry, MouseEvent);
}
