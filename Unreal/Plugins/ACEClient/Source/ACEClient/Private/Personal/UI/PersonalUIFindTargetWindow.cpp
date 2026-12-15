// New interface, automation build 4: the Find Target window (PersonalUIFindTargetWindow.h).
#include "Personal/UI/PersonalUIFindTargetWindow.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIChatFeed.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "ACEClientSubsystem.h"
#include "Mods/ACEWaypoint.h"
#include "Engine/GameInstance.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUICompassWidget.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIFindTargetAlerts.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIMapDestination.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIFindTargetWindowData
{
	using namespace PersonalUIFindTargetWindow;

	/**
	 * The layout in css px from the inside's top left, measured in the mock-up (FindTarget_Window_3.png, 612 by 444 at 100%): the pieces
	 * 16 in from the sides, the first row under the tab row, the list boxes to 16 above the inside's end.
	 */
	inline constexpr float Left = 16.f;
	inline constexpr float Right = InsideWidthCss - 16.f;
	inline constexpr float FirstY = 54.f;
	inline constexpr float ListY = 96.f;
	inline constexpr float ListBottom = InsideHeightCss - 16.f;
	inline constexpr float RowCss = 32.f;
	/**
	 * Long check fixes (plan 46, item 23; FindTarget_Narrow_*.png): the gap between pieces on one row, and between the Watch List's list
	 * and its buttons. The narrower pieces are worked out in pixels from the content's edges (16 css px in from the frame) and this gap
	 * at every step: Name ends 12 before Exact Name, which ends at the right edge; the buttons are as wide as their text needs; the
	 * sound buttons share the row.
	 */
	inline constexpr float Gap = 12.f;
	/** Options: the rows' tops (the mock-up's middles less half their height). Mark Targets in the World has its own row under Watch for
	 *  Targets; every row under it is 32 css px lower (plan 46, item 23). */
	inline constexpr float DetectionHeadingY = 59.f;
	inline constexpr float WatchRowY = 94.f;
	inline constexpr float Lower = 32.f;
	inline constexpr float MarkRowY = WatchRowY + Lower;
	inline constexpr float RangeLabelY = 128.5f + Lower;
	inline constexpr float RangeTrackY = 148.f + Lower;
	inline constexpr float AlertsHeadingY = 195.f + Lower;
	inline constexpr float ChatRowY = 226.f + Lower;
	inline constexpr float SoundRowY = 275.f + Lower;
	inline constexpr float SoundButtonsY = 313.f + Lower;
	inline constexpr float VolumeLabelY = 356.5f + Lower;
	inline constexpr float VolumeTrackY = 376.f + Lower;
	inline constexpr float TrackW = 236.f;
	inline constexpr float ValueGap = 12.f;
	/** The chat list box as built (188), its right end on the content's right edge. */
	inline constexpr float SelectW = 188.f;
	/** The window's Close in the tab row, as the macro window's. */

	/**
	 * Plan 55, the Nearby page (Nearby_Tab_Sheet.png at 100%): Filter by Name as on Detected; the sort list under it (12 apart) with Expand
	 * All at its right; the three kind boxes; the list to the page's bottom. The boxes' columns as the mock-up places them.
	 */
	inline constexpr float SortY = FirstY + 32.f + 10.f;
	inline constexpr float BoxesY = SortY + 32.f + 10.f;
	inline constexpr float NearbyListY = BoxesY + 22.f + 12.f;
	inline constexpr float ExpandX = Left + 232.f;
	inline constexpr float BoxX[3] = {Left, Left + 130.f, Left + 270.f};
	/** The rows' icon (24), and the space a group's triangle takes before it. */
	inline constexpr int32 NearbyIconCss = 24;
	inline constexpr int32 NearbyLeadCss = 18;
	/** The triangle: 10 by 7 css px pointing down, 7 by 10 pointing right. */
	inline constexpr float TriangleLong = 10.f;
	inline constexpr float TriangleShort = 7.f;
	/** The palette's gold (gold-400). */
	FLinearColor TriangleGold()
	{
		return FLinearColor::FromSRGBColor(FColor(0xCA, 0xB0, 0x6D));
	}
	const TCHAR* const BoxNames[3] = {TEXT("Players"), TEXT("Monsters"), TEXT("Other")};

	const TCHAR* const ChooseSoundButton = TEXT("Choose Sound...");
	const TCHAR* const UseDefaultButton = TEXT("Use Default");
	const TCHAR* const TestButton = TEXT("Test");

	struct FWindowState
	{
		TSharedPtr<SPersonalUIFindTargetWindow> Content;
		ETab Tab = ETab::Nearby;
		bool bClosingOwn = false;
	};

	FWindowState& WindowState()
	{
		static FWindowState S;
		return S;
	}

	/** The options' green (the stat values' green, rgb(121, 210, 121)). */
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
				SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(FSlateColor(Color)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			];
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The row with a right click

void SPersonalUIFindTargetRow::Construct(const FArguments& InArgs)
{
	OnRightClicked = InArgs._OnRightClicked;
	SPersonalUIListRow::FArguments Row;
	Row._Text = InArgs._Text;
	Row._EndText = InArgs._EndText;
	Row._EndTextLive = InArgs._EndTextLive;
	Row._EndInk = InArgs._EndInk;
	Row._IconCss = InArgs._IconCss;
	Row._bSelected = InArgs._bSelected;
	Row._bAvailable = InArgs._bAvailable;
	Row._OnClicked = InArgs._OnClicked;
	SPersonalUIListRow::Construct(Row);
}

FReply SPersonalUIFindTargetRow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && OnRightClicked.IsBound())
	{
		bRightDown = true;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return SPersonalUIListRow::OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUIFindTargetRow::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && bRightDown)
	{
		bRightDown = false;
		// Acts on release, only with the pointer still on the row (standards 3.8).
		if (MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
		{
			OnRightClicked.ExecuteIfBound(FVector2D(MouseEvent.GetScreenSpacePosition()));
		}
		return FReply::Handled().ReleaseMouseCapture();
	}
	return SPersonalUIListRow::OnMouseButtonUp(MyGeometry, MouseEvent);
}

// ---------------------------------------------------------------------------------------------------------------------------
// A Nearby row (plan 55)

void SPersonalUINearbyRow::Construct(const FArguments& InArgs)
{
	bGroup = InArgs._bGroup;
	bOpen = InArgs._bOpen;
	OnToggle = InArgs._OnToggle;
	Step = PersonalUIScale::Step();
	LeadPx = InArgs._LeadCss > 0 ? PersonalUISizes::CssPx(float(InArgs._LeadCss), Step) : 0;
	SPersonalUIListRow::FArguments Row;
	Row._Text = InArgs._Text;
	Row._EndText = FText::FromString(TEXT("0 m"));
	Row._EndTextLive = InArgs._EndTextLive;
	Row._EndInk = InArgs._EndInk;
	Row._IconCss = InArgs._IconCss;
	Row._Icon = InArgs._Icon;
	Row._LeadCss = InArgs._LeadCss;
	Row._bSelected = InArgs._bSelected;
	Row._OnClicked = InArgs._OnClicked;
	SPersonalUIListRow::Construct(Row);
}

FIntRect SPersonalUINearbyRow::TrianglePx() const
{
	using namespace PersonalUIFindTargetWindowData;
	if (!bGroup)
	{
		return FIntRect();
	}
	// In the lead space after the row's padding, centered on the row's content box as the icon is.
	const int32 Pad = PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step);
	const int32 H = PersonalUISizes::Px(PersonalUISizes::ESize::ListRowHeight, Step);
	const float W = bOpen ? TriangleLong : TriangleShort, Tall = bOpen ? TriangleShort : TriangleLong;
	const int32 WPx = PersonalUISizes::CssPx(W, Step), HPx = PersonalUISizes::CssPx(Tall, Step);
	const int32 Middle = PersonalUISizes::CssPx(1.75f, Step) + (H - PersonalUISizes::CssPx(1.75f, Step)) / 2;
	const int32 Box = PersonalUISizes::CssPx(TriangleLong, Step);
	const int32 X = Pad + (Box - WPx) / 2;
	return FIntRect(X, Middle - HPx / 2, X + WPx, Middle - HPx / 2 + HPx);
}

FIntRect SPersonalUINearbyRow::TriangleHitPx() const
{
	if (!bGroup)
	{
		return FIntRect();
	}
	const int32 Pad = PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step);
	const int32 H = PersonalUISizes::Px(PersonalUISizes::ESize::ListRowHeight, Step);
	return FIntRect(0, 0, Pad + LeadPx, H);
}

bool SPersonalUINearbyRow::OnTriangle(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const
{
	if (!bGroup)
	{
		return false;
	}
	const FVector2D Local = FVector2D(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition())) * double(MyGeometry.Scale);
	const FIntRect Hit = TriangleHitPx();
	return Local.X >= Hit.Min.X && Local.X < Hit.Max.X && Local.Y >= 0.0 && Local.Y < double(PersonalUIPaint::SizePx(MyGeometry).Y);
}

FReply SPersonalUINearbyRow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && OnTriangle(MyGeometry, MouseEvent))
	{
		bTriangleDown = true;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return SPersonalUIListRow::OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUINearbyRow::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && bTriangleDown)
	{
		bTriangleDown = false;
		// Acts on release, only with the pointer still on the triangle's place (standards 3.8).
		if (OnTriangle(MyGeometry, MouseEvent))
		{
			OnToggle.ExecuteIfBound();
		}
		return FReply::Handled().ReleaseMouseCapture();
	}
	return SPersonalUIListRow::OnMouseButtonUp(MyGeometry, MouseEvent);
}

FReply SPersonalUINearbyRow::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (bGroup && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		// The first click selected the nearest member; the second only opens or closes the group (on the triangle the first click did).
		if (!OnTriangle(MyGeometry, MouseEvent))
		{
			OnToggle.ExecuteIfBound();
		}
		return FReply::Handled();
	}
	return SPersonalUIListRow::OnMouseButtonDoubleClick(MyGeometry, MouseEvent);
}

int32 SPersonalUINearbyRow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Max = SPersonalUIListRow::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (!bGroup)
	{
		return Max;
	}
	// Drawn in code, one pixel line at a time, the edges' part pixels as coverage; lowered 1 css px with the text when held.
	static const FSlateColorBrush White(FLinearColor::White);
	const FIntRect T = TrianglePx();
	const float Down = IsTextLowered() ? float(PersonalUISizes::CssPx(1.f, Step)) : 0.f;
	const FLinearColor Gold = PersonalUIFindTargetWindowData::TriangleGold();
	if (bOpen)
	{
		// Pointing down: full width at the top, a point at the bottom.
		const float W = float(T.Width()), H = float(T.Height());
		for (int32 Y = 0; Y < T.Height(); ++Y)
		{
			const float Span = W * (1.f - (float(Y) + .5f) / H);
			const float X0 = float(T.Min.X) + (W - Span) / 2.f;
			const float Whole = FMath::FloorToFloat(Span);
			FSlateDrawElement::MakeBox(OutDrawElements, Max + 1, PersonalUIPaint::Px(AllottedGeometry, X0, float(T.Min.Y + Y) + Down, Span, 1.f), &White, ESlateDrawEffect::None, Gold.CopyWithNewOpacity(Whole > 0.f ? 1.f : Span));
		}
	}
	else
	{
		// Pointing right: full height at the left, a point at the right.
		const float W = float(T.Width()), H = float(T.Height());
		for (int32 Y = 0; Y < T.Height(); ++Y)
		{
			const float Mid = FMath::Abs((float(Y) + .5f) - H / 2.f);
			const float Span = W * (1.f - Mid / (H / 2.f));
			if (Span > 0.f)
			{
				FSlateDrawElement::MakeBox(OutDrawElements, Max + 1, PersonalUIPaint::Px(AllottedGeometry, float(T.Min.X), float(T.Min.Y + Y) + Down, Span, 1.f), &White, ESlateDrawEffect::None, Gold.CopyWithNewOpacity(Span >= 1.f ? 1.f : Span));
			}
		}
	}
	return Max + 1;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

FIntRect SPersonalUIFindTargetWindow::RectCss(float X, float Y, float W, float H) const
{
	return FIntRect(PersonalUISizes::CssPx(X, Step), PersonalUISizes::CssPx(Y, Step), PersonalUISizes::CssPx(X + W, Step), PersonalUISizes::CssPx(Y + H, Step));
}

void SPersonalUIFindTargetWindow::Place(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R)
{
	On->Add(Widget, R);
	Placed.Add(Name, R);
	Pieces.Add(Name, Widget);
}

TSharedRef<SPersonalUIButton> SPersonalUIFindTargetWindow::AddButton(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Text, const FIntRect& R, TFunction<bool()> Enabled, TFunction<void()> Do)
{
	TSharedRef<SPersonalUIButton> B = SNew(SPersonalUIButton).Text(FText::FromString(Text)).FixedWidthPx(R.Width())
		.IsEnabled_Lambda([Enabled] { return !Enabled || Enabled(); })
		.OnClicked(FSimpleDelegate::CreateLambda([Do] { Do(); }));
	Buttons.Add(Text, B);
	Place(On, TEXT("button ") + Text, B, FIntRect(R.Min, FIntPoint(R.Max.X, R.Min.Y + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step))));
	return B;
}

void SPersonalUIFindTargetWindow::Construct(const FArguments& InArgs)
{
	Tab = PersonalUIFindTargetWindowData::WindowState().Tab;
	Build();
	ScaleChanged = PersonalUIScale::OnChanged().AddLambda([Weak = TWeakPtr<SPersonalUIFindTargetWindow>(SharedThis(this))]
	{
		if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin())
		{
			W->NameText = W->GetNameText();
			W->Build();
		}
	});
}

SPersonalUIFindTargetWindow::~SPersonalUIFindTargetWindow()
{
	PersonalUIScale::OnChanged().Remove(ScaleChanged);
}

void SPersonalUIFindTargetWindow::Build()
{
	using namespace PersonalUIFindTargetWindowData;
	using namespace PersonalUIFindTarget;
	Step = PersonalUIScale::Step();
	Placed.Reset();
	Pieces.Reset();
	Buttons.Reset();
	Checks.Reset();
	Sliders.Reset();
	DetectedRows.Reset();
	WatchRows.Reset();
	WatchChecks.Reset();
	DetectedSerialShown = -1;
	WatchSerialShown = -1;
	const FIntPoint SizePx(PersonalUISizes::CssPx(InsideWidthCss, Step), PersonalUISizes::CssPx(InsideHeightCss, Step));
	SAssignNew(Body, SPersonalUIPxCanvas);
	Body->SetSizePx(SizePx);
	for (int32 I = 0; I < NumTabs; ++I)
	{
		SAssignNew(Pages[I], SPersonalUIPxCanvas);
		Pages[I]->SetSizePx(SizePx);
		Body->Add(Pages[I].ToSharedRef(), FIntRect(FIntPoint::ZeroValue, SizePx));
	}
	const TSharedPtr<SPersonalUIPxCanvas>& DetectedPage = Pages[int32(ETab::Detected)];
	const TSharedPtr<SPersonalUIPxCanvas>& WatchPage = Pages[int32(ETab::WatchList)];
	const TSharedPtr<SPersonalUIPxCanvas>& OptionsPage = Pages[int32(ETab::Options)];
	const TWeakPtr<SPersonalUIFindTargetWindow> Weak = SharedThis(this);
	const PersonalUIFonts::FSpec BodySpec = PersonalUIFonts::Body();
	// The tab row, the window's head, and Close at its right.
	SAssignNew(TabRow, SPersonalUITabs).bSection(true).Tabs({TabName(ETab::Nearby), TabName(ETab::Detected), TabName(ETab::WatchList), TabName(ETab::Options)}).Selected(int32(Tab)).TopCss(PersonalUIMenu::TitleTabsTopCss).WidthPx(SizePx.X)
		.OnTabClicked(FOnPersonalUIIndex::CreateLambda([Weak](int32 Index) { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->ShowTab(ETab(FMath::Clamp(Index, 0, NumTabs - 1)), TEXT("click")); }));
	Place(Body, TEXT("tabs"), TabRow.ToSharedRef(), FIntRect(0, 0, SizePx.X, PersonalUIMenu::SectionRowPx(Step)));
	{
		SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close)
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIFindTargetWindow::Close(TEXT("close")); }));
		// Long check fixes (plan 46): the main menu window's place for Close.
		Place(Body, TEXT("close"), CloseButton.ToSharedRef(), PersonalUIMenu::ClosePx(SizePx.X, Step));
	}

	// --- Nearby (plan 55): the filter, the sort list and Expand All, the kind boxes, the list box to the page's bottom ---
	{
		const TSharedPtr<SPersonalUIPxCanvas>& NearbyPage = Pages[int32(ETab::Nearby)];
		SAssignNew(NearbyFilterInput, SPersonalUITextInput).WidthCss(int32(Right - Left)).Text(FText::FromString(NearbyFilter)).HintText(FText::FromString(TEXT("Filter by Name")))
			.MaxLength(MaxNameChars)
			.OnTextChanged(FOnTextChanged::CreateLambda([Weak](const FText& T) { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->SetNearbyFilter(T.ToString()); }));
		Place(NearbyPage, TEXT("input Nearby Filter by Name"), NearbyFilterInput.ToSharedRef(), RectCss(Left, FirstY, Right - Left, 32.f));
		TArray<FString> Sorts;
		for (int32 I = 0; I < PersonalUINearby::NumSorts; ++I)
		{
			Sorts.Add(PersonalUINearby::SortName(PersonalUINearby::ESort(I)));
		}
		SAssignNew(NearbySelect, SPersonalUISelect).WidthCss(int32(SelectW)).Options(Sorts).Selected(Options().NearbySort).MaxRows(PersonalUINearby::NumSorts)
			.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([Weak](int32 Index) { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->SetNearbySort(Index); }));
		Place(NearbyPage, TEXT("select Nearby Sort"), NearbySelect.ToSharedRef(), RectCss(Left, SortY, SelectW, 32.f));
		const auto NearbyCheck = [&](const TCHAR* Label, float X, float Y, TFunction<bool()> Get, TFunction<void(bool)> Set)
		{
			TSharedRef<SPersonalUICheck> C = SNew(SPersonalUICheck).Text(FText::FromString(Label))
				.bChecked_Lambda([Get] { return Get(); })
				.OnChanged(FOnPersonalUIBool::CreateLambda([Set](bool bOn) { Set(bOn); }));
			Checks.Add(Label, C);
			Place(NearbyPage, FString(TEXT("check ")) + Label, C, FIntRect(PersonalUISizes::CssPx(X, Step), PersonalUISizes::CssPx(Y, Step),
				PersonalUISizes::CssPx(X, Step) + PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step) + PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step)
				+ PersonalUIFonts::WidthPx(Label, PersonalUIFonts::Body(), Step) + 2, PersonalUISizes::CssPx(Y + 22.f, Step)));
		};
		NearbyCheck(TEXT("Expand All"), ExpandX, SortY + 5.f, [] { return Options().bNearbyExpand; },
			[Weak](bool bOn) { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->SetNearbyExpand(bOn); });
		for (int32 I = 0; I < 3; ++I)
		{
			NearbyCheck(BoxNames[I], BoxX[I], BoxesY, [I] { const FOptions& O = Options(); return I == 0 ? O.bNearbyPlayers : I == 1 ? O.bNearbyMonsters : O.bNearbyOther; },
				[Weak, I](bool bOn) { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->SetNearbyShow(I, bOn); });
		}
		SAssignNew(NearbyCanvas, SPersonalUIPxCanvas);
		NearbyCanvas->SetFollowWidth(true);
		SAssignNew(NearbyBox, SPersonalUIScrollBox).WidthCss(int32(Right - Left)).HeightCss(int32(ListBottom - NearbyListY)).StepCss(int32(RowCss))[NearbyCanvas.ToSharedRef()];
		const FIntRect R = RectCss(Left, NearbyListY, Right - Left, ListBottom - NearbyListY);
		NearbyBox->SetViewHeightPx(R.Height());
		Place(NearbyPage, TEXT("nearby list"), NearbyBox.ToSharedRef(), R);
		NearbyWidgets.Reset();
		NearbyShownKey.Reset();
	}

	// --- Detected: the filter, then the list box to the page's bottom ---
	SAssignNew(FilterInput, SPersonalUITextInput).WidthCss(int32(Right - Left)).Text(FText::FromString(Filter)).HintText(FText::FromString(TEXT("Filter by Name")))
		.MaxLength(MaxNameChars)
		.OnTextChanged(FOnTextChanged::CreateLambda([Weak](const FText& T) { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->SetFilter(T.ToString()); }));
	Place(DetectedPage, TEXT("input Filter by Name"), FilterInput.ToSharedRef(), RectCss(Left, FirstY, Right - Left, 32.f));
	SAssignNew(DetectedCanvas, SPersonalUIPxCanvas);
	DetectedCanvas->SetFollowWidth(true);
	SAssignNew(DetectedBox, SPersonalUIScrollBox).WidthCss(int32(Right - Left)).HeightCss(int32(ListBottom - ListY)).StepCss(int32(RowCss))[DetectedCanvas.ToSharedRef()];
	{
		const FIntRect R = RectCss(Left, ListY, Right - Left, ListBottom - ListY);
		DetectedBox->SetViewHeightPx(R.Height());
		Place(DetectedPage, TEXT("detected list"), DetectedBox.ToSharedRef(), R);
	}

	// --- Watch List: Name and Exact Name, the list box, the three buttons in a row under it ---
	// Long check fixes (plan 46, item 23): in pixels from the content's edges and the gap, at every step.
	const int32 ContentL = PersonalUISizes::CssPx(Left, Step), ContentR = SizePx.X - PersonalUISizes::CssPx(InsideWidthCss - Right, Step);
	const int32 GapPx = PersonalUISizes::CssPx(Gap, Step);
	const auto CheckNeedPx = [this](const TCHAR* Text)
	{
		// The box, its gap and the label (as the Spellbook's filter boxes are sized).
		return PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step) + PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step)
			+ PersonalUIFonts::WidthPx(Text, PersonalUIFonts::Body(), Step) + 2;
	};
	const auto CssOf = [this](int32 Px) { return FMath::RoundToInt(float(Px) * 100.f / float(Step)); };
	const FIntRect ExactRect(ContentR - CheckNeedPx(TEXT("Exact Name")), PersonalUISizes::CssPx(FirstY + 5.f, Step), ContentR, PersonalUISizes::CssPx(FirstY + 27.f, Step));
	const FIntRect NameRect(ContentL, PersonalUISizes::CssPx(FirstY, Step), ExactRect.Min.X - GapPx, PersonalUISizes::CssPx(FirstY + 32.f, Step));
	SAssignNew(NameInput, SPersonalUITextInput).WidthCss(CssOf(NameRect.Width())).Text(FText::FromString(NameText)).HintText(FText::FromString(TEXT("Name")))
		.MaxLength(MaxNameChars)
		.OnTextChanged(FOnTextChanged::CreateLambda([Weak](const FText& T) { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->NameText = T.ToString(); }))
		.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak](const FText& T, ETextCommit::Type Type)
		{
			// Enter adds the name, as Add Name.
			if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin(); W && Type == ETextCommit::OnEnter)
			{
				W->NameText = T.ToString();
				W->AddName(TEXT("Enter"));
			}
		}));
	Place(WatchPage, TEXT("input Name"), NameInput.ToSharedRef(), NameRect);
	{
		TSharedRef<SPersonalUICheck> Exact = SNew(SPersonalUICheck).Text(FText::FromString(TEXT("Exact Name")))
			.bChecked_Lambda([Weak] { const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin(); return W && W->IsExact(); })
			.OnChanged(FOnPersonalUIBool::CreateLambda([Weak](bool bOn) { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->SetExact(bOn); }));
		Checks.Add(TEXT("Exact Name"), Exact);
		Place(WatchPage, TEXT("check Exact Name"), Exact, ExactRect);
	}
	// The buttons: their bottom 16 css px above the inside's end (where the list box ended), from the content's left edge, each as wide as
	// its text needs, the gap between them; the list ends the gap above them.
	const int32 ButtonsTop = SizePx.Y - PersonalUISizes::CssPx(InsideHeightCss - ListBottom, Step) - PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step);
	{
		const FIntRect R(ContentL, PersonalUISizes::CssPx(ListY, Step), ContentR, ButtonsTop - GapPx);
		SAssignNew(WatchCanvas, SPersonalUIPxCanvas);
		WatchCanvas->SetFollowWidth(true);
		SAssignNew(WatchBox, SPersonalUIScrollBox).WidthCss(CssOf(R.Width())).HeightCss(CssOf(R.Height())).StepCss(int32(RowCss))[WatchCanvas.ToSharedRef()];
		WatchBox->SetViewHeightPx(R.Height());
		Place(WatchPage, TEXT("watch list"), WatchBox.ToSharedRef(), R);
	}
	{
		int32 X = ContentL;
		const auto Next = [&X, ButtonsTop, GapPx](const TCHAR* Text)
		{
			const int32 W = SPersonalUIButton::WidthPx(FText::FromString(Text), false);
			const FIntRect R(X, ButtonsTop, X + W, ButtonsTop + 1);
			X += W + GapPx;
			return R;
		};
		AddButton(WatchPage, TEXT("Add Name"), Next(TEXT("Add Name")), [Weak] { const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin(); return W && W->CanAddName(); },
			[Weak] { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->AddName(TEXT("Add Name")); });
		AddButton(WatchPage, TEXT("Add Selected Target"), Next(TEXT("Add Selected Target")), [Weak] { const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin(); return W && W->CanAddSelected(); },
			[Weak] { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->AddSelected(TEXT("Add Selected Target")); });
		AddButton(WatchPage, TEXT("Remove"), Next(TEXT("Remove")), [Weak] { const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin(); return W && W->CanRemove(); },
			[Weak] { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->RemoveSelected(TEXT("Remove")); });
	}

	// --- Options ---
	const auto Heading = [&](const TCHAR* Text, float Y)
	{
		Place(OptionsPage, FString(TEXT("heading ")) + Text, SNew(SPersonalUIHeading).Text(FText::FromString(Text)).WidthCss(int32(Right - Left)), RectCss(Left, Y, Right - Left, 20.f));
	};
	const auto Check = [&](const TCHAR* Label, float X, float Y, float W, TFunction<bool()> Get, TFunction<void(bool)> Set)
	{
		TSharedRef<SPersonalUICheck> C = SNew(SPersonalUICheck).Text(FText::FromString(Label))
			.bChecked_Lambda([Get] { return Get(); })
			.OnChanged(FOnPersonalUIBool::CreateLambda([Set](bool bOn) { Set(bOn); }));
		Checks.Add(Label, C);
		Place(OptionsPage, FString(TEXT("check ")) + Label, C, RectCss(X, Y, W, 22.f));
	};
	const auto Label = [&](const TCHAR* Text, float X, float Y, float W)
	{
		const FIntRect R = RectCss(X, Y, W, 21.f);
		Place(OptionsPage, FString(TEXT("label ")) + Text, TextAt(FText::FromString(Text), BodySpec, PersonalUIText::Ink(), R.Height(), Step), R);
	};
	const auto Slider = [&](const TCHAR* Text, float Y, float Min, float Max, float StepSize, float Value, TFunction<void(float)> Set, TFunction<FString()> ValueText)
	{
		TSharedRef<SPersonalUISlider> S = SNew(SPersonalUISlider).WidthCss(int32(TrackW)).MinValue(Min).MaxValue(Max).StepSize(StepSize).Value(Value)
			.OnValueChanged(FOnPersonalUIValue::CreateLambda([Set](float V) { Set(V); }));
		Sliders.Add(Text, S);
		Place(OptionsPage, FString(TEXT("slider ")) + Text, S, RectCss(Left, Y, TrackW, 22.f));
		const FIntRect R = RectCss(Left + TrackW + ValueGap, Y, 100.f, 22.f);
		Place(OptionsPage, FString(TEXT("value ")) + Text, TextAt(TAttribute<FText>::CreateLambda([ValueText] { return FText::FromString(ValueText()); }), BodySpec, ValueGreen(), R.Height(), Step), R);
	};
	Heading(TEXT("Detection"), DetectionHeadingY);
	Check(TEXT("Watch for Targets"), Left, WatchRowY, 280.f, [] { return Options().bWatch; }, [](bool bOn) { SetWatch(bOn, TEXT("check box")); });
	// Plan 46, item 23: on its own row under Watch for Targets, its box under the other box.
	Check(TEXT("Mark Targets in the World"), Left, MarkRowY, 280.f, [] { return Options().bMarkWorld; }, [](bool bOn) { SetMarkWorld(bOn, TEXT("check box")); });
	Label(TEXT("Detection Range"), Left, RangeLabelY, 280.f);
	Slider(TEXT("Detection Range"), RangeTrackY, float(RangeMin), float(RangeMax), float(RangeStep), float(Options().RangeMeters),
		[](float V) { SetRange(FMath::RoundToInt(V), TEXT("slider")); }, [] { return FString::Printf(TEXT("%d m"), Options().RangeMeters); });
	Heading(TEXT("Alerts"), AlertsHeadingY);
	Check(TEXT("Chat Alert"), Left, ChatRowY + 5.f, 280.f, [] { return Options().bChat; }, [](bool bOn) { SetChat(bOn, TEXT("check box")); });
	{
		TArray<FString> Chats;
		for (int32 I = 0; I < NumChats; ++I)
		{
			Chats.Add(ChatName(EChat(I)));
		}
		SAssignNew(ChatSelect, SPersonalUISelect).WidthCss(int32(SelectW)).Options(Chats).Selected(int32(Options().Chat)).MaxRows(NumChats)
			.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([](int32 Index) { SetChatWindow(EChat(FMath::Clamp(Index, 0, NumChats - 1)), TEXT("list box")); }));
		// Plan 46, item 23: its right end on the content's right edge.
		const int32 SelectPx = PersonalUISizes::CssPx(SelectW, Step);
		Place(OptionsPage, TEXT("select Chat Alert"), ChatSelect.ToSharedRef(), FIntRect(ContentR - SelectPx, PersonalUISizes::CssPx(ChatRowY, Step), ContentR, PersonalUISizes::CssPx(ChatRowY + 32.f, Step)));
	}
	Check(TEXT("Sound Alert"), Left, SoundRowY, 280.f, [] { return Options().bSound; }, [](bool bOn) { SetSound(bOn, TEXT("check box")); });
	{
		// The sound's name from past Sound Alert's label to the content's right edge, at its right.
		const FIntRect R(ContentL + CheckNeedPx(TEXT("Sound Alert")) + GapPx, PersonalUISizes::CssPx(SoundRowY, Step), ContentR, PersonalUISizes::CssPx(SoundRowY + 22.f, Step));
		Place(OptionsPage, TEXT("sound name"), TextAt(TAttribute<FText>::CreateLambda([] { return FText::FromString(Options().SoundLabel()); }), BodySpec, ValueGreen(), R.Height(), Step, HAlign_Right), R);
	}
	{
		// Plan 46, item 23: Choose Sound..., Use Default and Test on one row, the gap between them, sharing the content's width (the last
		// takes a pixel left over).
		const int32 Top = PersonalUISizes::CssPx(SoundButtonsY, Step);
		const int32 Each = (ContentR - ContentL - 2 * GapPx) / 3;
		const FIntRect A(ContentL, Top, ContentL + Each, Top + 1), B(A.Max.X + GapPx, Top, A.Max.X + GapPx + Each, Top + 1), C(B.Max.X + GapPx, Top, ContentR, Top + 1);
		AddButton(OptionsPage, ChooseSoundButton, A, [] { return !PersonalUIFindTargetAlerts::IsChoosingSound(); }, []
		{
			PersonalUIFindTargetAlerts::ChooseSound([](const FString& File, const FString& Name) { SetSoundFile(File, Name, TEXT("Choose Sound...")); });
		});
		AddButton(OptionsPage, UseDefaultButton, B, [] { return !Options().IsDefaultSound(); }, [] { UseDefaultSound(TEXT("Use Default")); });
		AddButton(OptionsPage, TestButton, C, nullptr, [] { TestSound(TEXT("Test")); });
	}
	Label(TEXT("Alert Volume"), Left, VolumeLabelY, 280.f);
	Slider(TEXT("Alert Volume"), VolumeTrackY, 0.f, 100.f, float(VolumeStep), float(Options().VolumePercent),
		[](float V) { SetVolume(FMath::RoundToInt(V), TEXT("slider")); }, [] { return FString::Printf(TEXT("%d%%"), Options().VolumePercent); });

	// The popup anchor for the row menu, over the whole body.
	SAssignNew(Anchor, SPersonalUIPopupAnchor);
	Body->AddOnTop(Anchor.ToSharedRef(), FIntRect(FIntPoint::ZeroValue, SizePx));

	BuildDetectedRows();
	BuildWatchRows();
	RefreshNearby();
	ShowTab(Tab, TEXT("open"));
	const int32 RowPx = PersonalUISizes::CssPx(TabRowCss, Step);
	const int32 LinePx = RowPx - PersonalUISizes::Px(PersonalUISizes::ESize::TabLine, Step);
	ChildSlot
	[
		// No title bar: the tab row is the window's head (as the macro window's).
		SAssignNew(Window, SPersonalUIWindow)
		.bFullFrame(false)
		.InsideWidthPx(SizePx.X)
		.BodyTopPx(RowPx)
		.BandLinesPx(TArray<int32>{LinePx})
		[
			Body.ToSharedRef()
		]
	];
}

void SPersonalUIFindTargetWindow::ShowTab(PersonalUIFindTargetWindow::ETab InTab, const TCHAR* Source)
{
	using namespace PersonalUIFindTargetWindow;
	const bool bChanged = Tab != InTab;
	Tab = InTab;
	PersonalUIFindTargetWindowData::WindowState().Tab = Tab;
	for (int32 I = 0; I < NumTabs; ++I)
	{
		if (Pages[I])
		{
			Pages[I]->SetVisibility(I == int32(Tab) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
		}
	}
	if (TabRow && TabRow->GetSelected() != int32(Tab))
	{
		TabRow->SetSelected(int32(Tab));
	}
	if (Anchor && Anchor->IsOpen())
	{
		Anchor->Close();
	}
	if (bChanged)
	{
		PersonalUIFindTarget::Log(FString::Printf(TEXT("window: the %s tab (%s)"), TabName(Tab), Source));
	}
	// Plan 55: Nearby in front builds at once when a build is due (none runs while another tab is in front).
	if (Tab == ETab::Nearby && NearbyCanvas && PersonalUINearby::Due())
	{
		BuildNearbyNow(Source);
	}
}

void SPersonalUIFindTargetWindow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The rows are built again only when the targets or the list change (two numbers compared on a frame with no change).
	if (PersonalUIFindTarget::TargetsSerial() != DetectedSerialShown || Filter != FilterShown)
	{
		BuildDetectedRows();
	}
	else
	{
		// The distances follow by their binding: the numbers they read, kept here.
		for (const PersonalUIFindTarget::FTarget& T : PersonalUIFindTarget::LastLook().Targets)
		{
			if (double* D = Distances.Find(T.Guid))
			{
				*D = T.Meters;
			}
		}
	}
	if (PersonalUIFindTarget::ListSerial() != WatchSerialShown)
	{
		BuildWatchRows();
	}
	// Plan 55: about once a second, only with Nearby in front (the window's content ticks only while it is open).
	if (Tab == PersonalUIFindTargetWindow::ETab::Nearby)
	{
		if (PersonalUINearby::Due())
		{
			BuildNearbyNow(TEXT("tick"));
		}
		else if (bNearbyPending)
		{
			BuildNearbyWidgets();
		}
	}
}

// --- Nearby (plan 55) ----------------------------------------------------------------------------------------------------------------

void SPersonalUIFindTargetWindow::BuildNearbyNow(const TCHAR* Why)
{
	PersonalUINearby::Build(Why);
	RefreshNearby();
	PersonalUIFindTarget::Log(FString::Printf(TEXT("Nearby build %d (%s): %d objects, %d rows, %.3f ms"), PersonalUINearby::BuildCount(), Why,
		PersonalUINearby::Objects().Num(), NearbyRows.Num(), PersonalUINearby::LastBuildSeconds() * 1000.0));
}

void SPersonalUIFindTargetWindow::RefreshNearby()
{
	const PersonalUIFindTarget::FOptions& O = PersonalUIFindTarget::Options();
	PersonalUINearby::FFilter F;
	F.Sort = PersonalUINearby::ESort(FMath::Clamp(O.NearbySort, 0, PersonalUINearby::NumSorts - 1));
	F.bExpandAll = O.bNearbyExpand;
	F.bShow[0] = O.bNearbyPlayers;
	F.bShow[1] = O.bNearbyMonsters;
	F.bShow[2] = O.bNearbyOther;
	F.Name = NearbyFilter;
	NearbyRows = PersonalUINearby::Rows(PersonalUINearby::Objects(), F, NearbyOpen);
	// What the rows show but their distances: the widgets are made again only when it changes.
	FString Key = F.bExpandAll ? TEXT("e") : TEXT("g");
	for (const PersonalUINearby::FRow& R : NearbyRows)
	{
		Key += FString::Printf(TEXT("|%d%d%d%d:%s"), R.bGroup, R.bMember, R.bOpen, R.Guid, *R.Text);
	}
	if (Key != NearbyShownKey || NearbyWidgets.Num() != NearbyRows.Num())
	{
		NearbyShownKey = Key;
		bNearbyPending = true;
		BuildNearbyWidgets();
	}
	else
	{
		for (int32 I = 0; I < NearbyRows.Num() && I < NearbyMeters.Num(); ++I)
		{
			NearbyMeters[I] = NearbyRows[I].Meters;
		}
	}
}

void SPersonalUIFindTargetWindow::BuildNearbyWidgets()
{
	using namespace PersonalUIFindTargetWindowData;
	if (!NearbyCanvas)
	{
		return;
	}
	// A press held on a row: the rows stay as they are until its release, so the row under the pointer does not move away.
	for (const TSharedPtr<SPersonalUINearbyRow>& R : NearbyWidgets)
	{
		if (R && R->IsBusy())
		{
			bNearbyPending = true;
			return;
		}
	}
	bNearbyPending = false;
	NearbyShown = NearbyRows;
	++NearbyWidgetBuildCount;
	const float Offset = NearbyBox ? NearbyBox->GetOffsetPx() : 0.f;
	NearbyCanvas->Clear();
	NearbyWidgets.Reset();
	NearbyMeters.Reset();
	const TWeakPtr<SPersonalUIFindTargetWindow> Weak = SharedThis(this);
	const bool bGroups = !PersonalUIFindTarget::Options().bNearbyExpand;
	const FPersonalUIBackpackArt Art = PersonalUIBackpack::ArtNow();
	const int32 RowPx = PersonalUISizes::CssPx(RowCss, Step);
	const int32 ViewW = PersonalUISizes::CssPx(Right - Left, Step);
	const int32 ViewH = NearbyBox ? NearbyBox->ViewPx() : PersonalUISizes::CssPx(ListBottom - NearbyListY, Step);
	const int32 ContentW = RowPx * NearbyRows.Num() > ViewH ? ViewW - SPersonalUIScrollbar::ThicknessPx() : ViewW;
	for (int32 I = 0; I < NearbyRows.Num(); ++I)
	{
		const PersonalUINearby::FRow& R = NearbyRows[I];
		NearbyMeters.Add(R.Meters);
		const FSlateBrush* Icon = nullptr;
		if (const PersonalUINearby::FObject* O = PersonalUINearby::Find(R.Guid); O && Art.Item && O->IconId)
		{
			FPersonalUIBackpackItem Item;
			Item.Guid = O->Guid;
			Item.IconId = O->IconId;
			Item.OverlayId = O->OverlayId;
			Item.UnderlayId = O->UnderlayId;
			Item.Effects = O->UiEffects;
			Item.ItemType = O->ItemType;
			Icon = Art.Item(Item).Icon;
		}
		const int32 Guid = R.Guid;
		const FString GroupKey = R.bGroup ? R.Key : FString();
		TSharedRef<SPersonalUINearbyRow> Row = SNew(SPersonalUINearbyRow).Text(FText::FromString(R.Text))
			.EndTextLive(TAttribute<FText>::CreateLambda([Weak, I]
			{
				const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin();
				return FText::FromString(W && W->NearbyMeters.IsValidIndex(I) ? PersonalUIFindTarget::MetersText(W->NearbyMeters[I]) : FString());
			}))
			.EndInk(ValueGreen())
			.IconCss(NearbyIconCss)
			.Icon(Icon)
			.LeadCss(bGroups ? NearbyLeadCss : 0)
			.bGroup(R.bGroup)
			.bOpen(R.bOpen)
			.bSelected_Lambda([Weak, Guid, GroupKey]
			{
				const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin();
				return W && (GroupKey.IsEmpty() ? W->NearbySelectedGroup.IsEmpty() && W->NearbySelectedGuid == Guid : W->NearbySelectedGroup == GroupKey);
			})
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I] { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->ClickNearbyRow(I); }))
			.OnToggle(FSimpleDelegate::CreateLambda([Weak, I] { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->ToggleNearbyGroup(I); }));
		NearbyWidgets.Add(Row);
		NearbyCanvas->Add(Row, FIntRect(0, RowPx * I, ContentW, RowPx * (I + 1)));
	}
	NearbyCanvas->SetSizePx(FIntPoint(ContentW, RowPx * NearbyRows.Num()));
	// The scroll place is kept (moved in when the list got shorter).
	if (NearbyBox)
	{
		NearbyBox->SetOffsetPx(FMath::Clamp(Offset, 0.f, FMath::Max(0.f, float(RowPx * NearbyRows.Num() - ViewH))));
	}
}

void SPersonalUIFindTargetWindow::ClickNearbyRow(int32 Index)
{
	if (!NearbyShown.IsValidIndex(Index))
	{
		return;
	}
	const PersonalUINearby::FRow& R = NearbyShown[Index];
	NearbySelectedGuid = R.Guid;
	NearbySelectedGroup = R.bGroup ? R.Key : FString();
	PersonalUINearby::SelectAndSetDestination(R.Guid, R.bGroup ? TEXT("Nearby group row") : TEXT("Nearby row"));
}

void SPersonalUIFindTargetWindow::ToggleNearbyGroup(int32 Index)
{
	if (!NearbyShown.IsValidIndex(Index) || !NearbyShown[Index].bGroup)
	{
		return;
	}
	const FString Key = NearbyShown[Index].Key;
	if (NearbyOpen.Contains(Key))
	{
		NearbyOpen.Remove(Key);
	}
	else
	{
		NearbyOpen.Add(Key);
	}
	PersonalUIFindTarget::Log(FString::Printf(TEXT("Nearby group '%s' %s"), *Key, NearbyOpen.Contains(Key) ? TEXT("opened") : TEXT("closed")));
	RefreshNearby();
}

void SPersonalUIFindTargetWindow::SetNearbyFilter(const FString& Text)
{
	NearbyFilter = Text;
	if (NearbyFilterInput && NearbyFilterInput->GetText().ToString() != Text)
	{
		NearbyFilterInput->SetText(FText::FromString(Text));
	}
	RefreshNearby();
}

void SPersonalUIFindTargetWindow::SetNearbySort(int32 Sort)
{
	PersonalUIFindTarget::SetNearbySort(Sort, TEXT("list box"));
	if (NearbySelect && NearbySelect->GetSelected() != PersonalUIFindTarget::Options().NearbySort)
	{
		NearbySelect->SetChoices(NearbySelect->GetOptions(), PersonalUIFindTarget::Options().NearbySort);
	}
	PersonalUINearby::Resort();
	RefreshNearby();
}

void SPersonalUIFindTargetWindow::SetNearbyExpand(bool bOn)
{
	PersonalUIFindTarget::SetNearbyExpand(bOn, TEXT("check box"));
	// The lead space for the triangles comes and goes: every row is made again.
	NearbyShownKey.Reset();
	RefreshNearby();
}

void SPersonalUIFindTargetWindow::SetNearbyShow(int32 Which, bool bOn)
{
	PersonalUIFindTarget::SetNearbyShow(Which, bOn, TEXT("check box"));
	RefreshNearby();
}

TArray<FString> SPersonalUIFindTargetWindow::NearbyTexts() const
{
	TArray<FString> Out;
	for (const PersonalUINearby::FRow& R : NearbyShown)
	{
		Out.Add(FString::Printf(TEXT("%s%s %s"), R.bGroup ? (R.bOpen ? TEXT("v ") : TEXT("> ")) : R.bMember ? TEXT("  ") : TEXT(""), *R.Text, *PersonalUIFindTarget::MetersText(R.Meters)));
	}
	return Out;
}

// --- Detected ------------------------------------------------------------------------------------------------------------------------

void SPersonalUIFindTargetWindow::BuildDetectedRows()
{
	using namespace PersonalUIFindTargetWindowData;
	if (!DetectedCanvas)
	{
		return;
	}
	DetectedSerialShown = PersonalUIFindTarget::TargetsSerial();
	FilterShown = Filter;
	++DetectedBuildCount;
	DetectedCanvas->Clear();
	DetectedRows.Reset();
	RowGuids.Reset();
	Distances.Reset();
	const TWeakPtr<SPersonalUIFindTargetWindow> Weak = SharedThis(this);
	const FString Needle = Filter.TrimStartAndEnd();
	for (const PersonalUIFindTarget::FTarget& T : PersonalUIFindTarget::LastLook().Targets)
	{
		if (Needle.IsEmpty() || T.Name.Contains(Needle, ESearchCase::IgnoreCase))
		{
			RowGuids.Add(T.Guid);
			Distances.Add(T.Guid, T.Meters);
		}
	}
	const int32 RowPx = PersonalUISizes::CssPx(RowCss, Step);
	const int32 ViewW = PersonalUISizes::CssPx(Right - Left, Step);
	const int32 ViewH = DetectedBox ? DetectedBox->ViewPx() : PersonalUISizes::CssPx(ListBottom - ListY, Step);
	// The scrollbar only when the rows do not fit; without it the rows use the box's full width (standards 3.8).
	const int32 ContentW = RowPx * RowGuids.Num() > ViewH ? ViewW - SPersonalUIScrollbar::ThicknessPx() : ViewW;
	for (int32 I = 0; I < RowGuids.Num(); ++I)
	{
		const int32 Guid = RowGuids[I];
		FString Name;
		for (const PersonalUIFindTarget::FTarget& T : PersonalUIFindTarget::LastLook().Targets)
		{
			if (T.Guid == Guid)
			{
				Name = T.Name;
				break;
			}
		}
		TSharedRef<SPersonalUIFindTargetRow> Row = SNew(SPersonalUIFindTargetRow).Text(FText::FromString(Name)).EndText(FText::FromString(TEXT("0 m")))
			.EndTextLive(TAttribute<FText>::CreateLambda([Weak, Guid]
			{
				const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin();
				const double* D = W ? W->Distances.Find(Guid) : nullptr;
				return FText::FromString(D ? PersonalUIFindTarget::MetersText(*D) : FString());
			}))
			.EndInk(ValueGreen())
			.bSelected_Lambda([Weak, Guid] { const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin(); return W && W->GetSelectedGuid() == Guid; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I] { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->ClickRow(I); }));
		DetectedRows.Add(Row);
		DetectedCanvas->Add(Row, FIntRect(0, RowPx * I, ContentW, RowPx * (I + 1)));
	}
	DetectedCanvas->SetSizePx(FIntPoint(ContentW, RowPx * RowGuids.Num()));
	if (Anchor && Anchor->IsMenuOpen() && !RowGuids.Contains(SelectedGuid))
	{
		Anchor->Close();
	}
}

void SPersonalUIFindTargetWindow::SetFilter(const FString& Text)
{
	Filter = Text;
	if (FilterInput && FilterInput->GetText().ToString() != Text)
	{
		FilterInput->SetText(FText::FromString(Text));
	}
}

void SPersonalUIFindTargetWindow::ClickRow(int32 Index)
{
	if (!RowGuids.IsValidIndex(Index))
	{
		return;
	}
	SelectedGuid = RowGuids[Index];
	PersonalUIFindTarget::SelectInWorld(SelectedGuid, TEXT("Detected row"));
	// Long check fixes (plan 46): the click also sets the destination, at the object's place then (it does not follow it).
	PersonalUIFindTarget::SetAsDestination(SelectedGuid, TEXT("Find Target"));
}

void SPersonalUIFindTargetWindow::RightClickRow(int32 Index, FVector2D AbsoluteAt)
{
	// Long check fixes (plan 46): no right-click menu (a left click sets the destination).
	PersonalUIFindTarget::Log(FString::Printf(TEXT("window: a right click on row %d: no menu"), Index));
}

bool SPersonalUIFindTargetWindow::PickSetAsDestination()
{
	if (Anchor && Anchor->IsOpen())
	{
		Anchor->Close();
	}
	return SelectedGuid != 0 && PersonalUIFindTarget::SetAsDestination(SelectedGuid, TEXT("Find Target"));
}

bool SPersonalUIFindTargetWindow::IsMenuOpen() const
{
	return Anchor && Anchor->IsMenuOpen();
}

TArray<FString> SPersonalUIFindTargetWindow::DetectedTexts() const
{
	TArray<FString> Out;
	for (const int32 Guid : RowGuids)
	{
		for (const PersonalUIFindTarget::FTarget& T : PersonalUIFindTarget::LastLook().Targets)
		{
			if (T.Guid == Guid)
			{
				Out.Add(FString::Printf(TEXT("%s %s"), *T.Name, *PersonalUIFindTarget::MetersText(T.Meters)));
			}
		}
	}
	return Out;
}

// --- Watch List ------------------------------------------------------------------------------------------------------------------------

void SPersonalUIFindTargetWindow::BuildWatchRows()
{
	using namespace PersonalUIFindTargetWindowData;
	if (!WatchCanvas)
	{
		return;
	}
	WatchSerialShown = PersonalUIFindTarget::ListSerial();
	WatchCanvas->Clear();
	WatchRows.Reset();
	WatchChecks.Reset();
	const TArray<PersonalUIFindTarget::FWatchName>& Names = PersonalUIFindTarget::Names();
	if (!Names.IsValidIndex(SelectedName))
	{
		SelectedName = INDEX_NONE;
	}
	const TWeakPtr<SPersonalUIFindTargetWindow> Weak = SharedThis(this);
	const int32 RowPx = PersonalUISizes::CssPx(RowCss, Step);
	// Plan 46, item 23: the list box's width as placed (the content's width).
	const int32 ViewW = Placed.Contains(TEXT("watch list")) ? Placed[TEXT("watch list")].Width() : PersonalUISizes::CssPx(Right - Left, Step);
	const int32 ViewH = WatchBox ? WatchBox->ViewPx() : PersonalUISizes::CssPx(ListBottom - ListY, Step);
	const int32 ContentW = RowPx * Names.Num() > ViewH ? ViewW - SPersonalUIScrollbar::ThicknessPx() : ViewW;
	const int32 Box = PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step);
	const int32 Pad = PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step);
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		const PersonalUIFindTarget::FWatchName& N = Names[I];
		// The row's icon place holds its check box (the row's text starts after it, as after an icon).
		TSharedRef<SPersonalUIFindTargetRow> Row = SNew(SPersonalUIFindTargetRow).Text(FText::FromString(N.Text)).EndText(FText::FromString(PersonalUIFindTarget::KindName(N.bExact)))
			.IconCss(20)
			.bAvailable_Lambda([I] { const TArray<PersonalUIFindTarget::FWatchName>& L = PersonalUIFindTarget::Names(); return L.IsValidIndex(I) && L[I].bOn; })
			.bSelected_Lambda([Weak, I] { const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin(); return W && W->GetSelectedName() == I; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I] { if (const TSharedPtr<SPersonalUIFindTargetWindow> W = Weak.Pin()) W->SelectName(I); }));
		WatchRows.Add(Row);
		WatchCanvas->Add(Row, FIntRect(0, RowPx * I, ContentW, RowPx * (I + 1)));
		TSharedRef<SPersonalUICheck> On = SNew(SPersonalUICheck)
			.bChecked_Lambda([I] { const TArray<PersonalUIFindTarget::FWatchName>& L = PersonalUIFindTarget::Names(); return L.IsValidIndex(I) && L[I].bOn; })
			.OnChanged(FOnPersonalUIBool::CreateLambda([I](bool bOn) { PersonalUIFindTarget::SetNameOn(I, bOn, TEXT("check box")); }));
		WatchChecks.Add(On);
		// Centered on the row's content box, as an icon (below its 1.75 css px top padding).
		const int32 Top = RowPx * I + PersonalUISizes::CssPx(1.75f, Step) + (RowPx - PersonalUISizes::CssPx(1.75f, Step) - Box) / 2;
		WatchCanvas->AddOnTop(On, FIntRect(Pad, Top, Pad + Box, Top + Box));
	}
	WatchCanvas->SetSizePx(FIntPoint(ContentW, RowPx * Names.Num()));
}

void SPersonalUIFindTargetWindow::SelectName(int32 Index)
{
	SelectedName = PersonalUIFindTarget::Names().IsValidIndex(Index) ? Index : INDEX_NONE;
}

void SPersonalUIFindTargetWindow::SetExact(bool bOn)
{
	bExact = bOn;
}

FString SPersonalUIFindTargetWindow::GetNameText() const
{
	return NameInput ? NameInput->GetText().ToString() : NameText;
}

void SPersonalUIFindTargetWindow::SetNameText(const FString& Text)
{
	NameText = Text;
	if (NameInput)
	{
		NameInput->SetText(FText::FromString(Text));
	}
}

bool SPersonalUIFindTargetWindow::CanAddName() const
{
	return PersonalUIFindTarget::CanAddName(GetNameText(), bExact) == PersonalUIFindTarget::EAddRefusal::None;
}

bool SPersonalUIFindTargetWindow::CanAddSelected() const
{
	const FString Name = PersonalUIFindTarget::SelectedName();
	return !Name.IsEmpty() && PersonalUIFindTarget::CanAddName(Name, bExact) == PersonalUIFindTarget::EAddRefusal::None;
}

bool SPersonalUIFindTargetWindow::CanRemove() const
{
	return PersonalUIFindTarget::Names().IsValidIndex(SelectedName);
}

bool SPersonalUIFindTargetWindow::AddName(const TCHAR* Source)
{
	if (!PersonalUIFindTarget::AddName(GetNameText(), bExact, Source))
	{
		return false;
	}
	// The input is emptied.
	SetNameText(FString());
	BuildWatchRows();
	return true;
}

bool SPersonalUIFindTargetWindow::AddSelected(const TCHAR* Source)
{
	if (!CanAddSelected())
	{
		return false;
	}
	const bool bAdded = PersonalUIFindTarget::AddName(PersonalUIFindTarget::SelectedName(), bExact, Source);
	BuildWatchRows();
	return bAdded;
}

bool SPersonalUIFindTargetWindow::RemoveSelected(const TCHAR* Source)
{
	if (!PersonalUIFindTarget::RemoveName(SelectedName, Source))
	{
		return false;
	}
	SelectedName = INDEX_NONE;
	BuildWatchRows();
	return true;
}

TArray<FString> SPersonalUIFindTargetWindow::WatchTexts() const
{
	TArray<FString> Out;
	for (const PersonalUIFindTarget::FWatchName& N : PersonalUIFindTarget::Names())
	{
		Out.Add(FString::Printf(TEXT("%s %s %s"), N.bOn ? TEXT("[x]") : TEXT("[ ]"), *N.Text, PersonalUIFindTarget::KindName(N.bExact)));
	}
	return Out;
}

// --- Pieces ------------------------------------------------------------------------------------------------------------------------------

TSharedPtr<SWidget> SPersonalUIFindTargetWindow::GetPiece(const FString& Name) const
{
	const TSharedPtr<SWidget>* P = Pieces.Find(Name);
	return P ? *P : nullptr;
}

TSharedPtr<SPersonalUIButton> SPersonalUIFindTargetWindow::GetButton(const FString& Label) const
{
	const TSharedPtr<SPersonalUIButton>* B = Buttons.Find(Label);
	return B ? *B : nullptr;
}

TSharedPtr<SPersonalUICheck> SPersonalUIFindTargetWindow::GetCheck(const FString& Label) const
{
	const TSharedPtr<SPersonalUICheck>* C = Checks.Find(Label);
	return C ? *C : nullptr;
}

TSharedPtr<SPersonalUISlider> SPersonalUIFindTargetWindow::GetSlider(const FString& Label) const
{
	const TSharedPtr<SPersonalUISlider>* S = Sliders.Find(Label);
	return S ? *S : nullptr;
}

bool SPersonalUIFindTargetWindow::HasKeyboardInside() const
{
	return (FilterInput && FilterInput->IsEditing()) || (NameInput && NameInput->IsEditing()) || (NearbyFilterInput && NearbyFilterInput->IsEditing());
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window on the desk

namespace PersonalUIFindTargetWindow
{
using namespace PersonalUIFindTargetWindowData;

const TCHAR* TabName(ETab InTab)
{
	static const TCHAR* const Names[NumTabs] = {TEXT("Nearby"), TEXT("Detected"), TEXT("Watch List"), TEXT("Options")};
	return Names[FMath::Clamp(int32(InTab), 0, NumTabs - 1)];
}

FPersonalUIWindowSpec Spec()
{
	FPersonalUIWindowSpec S;
	S.Id = PersonalUIFindTarget::WindowId;
	S.Title.Reset();
	S.bClose = false;
	S.bPin = false;
	S.bSnaps = true;
	S.Resize = EPersonalUIResize::None;
	S.bOwnLook = true;
	S.FramePxAt = [](int32 Step) { return PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step); };
	S.DefaultInsideCss = FVector2D(InsideWidthCss, InsideHeightCss);
	S.InsidePxAt = [](int32 Step) { return FIntPoint(PersonalUISizes::CssPx(InsideWidthCss, Step), PersonalUISizes::CssPx(InsideHeightCss, Step)); };
	S.DefaultPlace = FVector2D(0.5, 0.5);
	// The tab row moves it (4.1); a tab or Close keeps its press.
	S.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(TabRowCss, Step); };
	S.OnClosed = [](const FString& Source)
	{
		// Closed by the desk (Escape, the new interface off).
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
	return WindowState().Content.IsValid() && PersonalUIWindows::IsOpen(PersonalUIFindTarget::WindowId);
}

TSharedPtr<SPersonalUIFindTargetWindow> Content()
{
	return WindowState().Content;
}

void Open(const TCHAR* Why)
{
	FWindowState& W = WindowState();
	// Autopack (plan 41): with Enable Find Target off the gem and the key command open nothing.
	if (!PersonalUIWindows::HasLayer() || !FPersonalNewInterface::IsActive() || !PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::FindTarget))
	{
		return;
	}
	if (IsOpen())
	{
		PersonalUIWindows::Desk().Raise(PersonalUIFindTarget::WindowId);
		return;
	}
	// Plan 55: it opens on Nearby every time.
	W.Tab = ETab::Nearby;
	W.Content = SNew(SPersonalUIFindTargetWindow);
	PersonalUIWindows::Open(Spec(), W.Content.ToSharedRef());
	PersonalUIFindTarget::Log(FString::Printf(TEXT("window open on the %s tab (%s): %s"), TabName(W.Tab), Why, *PersonalUIWindows::Describe(PersonalUIFindTarget::WindowId)));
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
	// Plan 55: the Nearby objects and their first-seen times are kept only while the window is open.
	PersonalUINearby::Forget();
	{
		TGuardValue<bool> Guard(W.bClosingOwn, true);
		if (PersonalUIWindows::IsOpen(PersonalUIFindTarget::WindowId))
		{
			PersonalUIWindows::Close(PersonalUIFindTarget::WindowId, Why);
		}
	}
	PersonalUIFindTarget::Log(FString::Printf(TEXT("window closed (%s)"), Why));
	if (bHadKeyboard && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

void Toggle(const TCHAR* Why)
{
	if (IsOpen())
	{
		Close(Why);
	}
	else
	{
		Open(Why);
	}
}

ETab Tab()
{
	return WindowState().Tab;
}

void ShowTab(ETab InTab, const TCHAR* Why)
{
	WindowState().Tab = InTab;
	if (const TSharedPtr<SPersonalUIFindTargetWindow> C = WindowState().Content)
	{
		C->ShowTab(InTab, Why);
	}
}

void ResetForTests()
{
	Close(TEXT("tests"));
	WindowState().Tab = ETab::Nearby;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// personal.UI.FindTarget (step 10: for the run and the tests)

namespace PersonalUIFindTargetConsole
{
	using namespace PersonalUIFindTarget;
	using namespace PersonalUIFindTargetWindow;

	void Say(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Find Target (console) %s"), *Text);
	}

	/** A widget's middle on the screen (desktop pixels), as the run clicks it. */
	FString Middle(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget || !Widget->GetVisibility().IsVisible())
		{
			return TEXT("not shown");
		}
		const FVector2D At = FVector2D(Widget->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
		return FString::Printf(TEXT("%.0f %.0f"), At.X, At.Y);
	}

	TSharedPtr<SWidget> Gem(bool bFind)
	{
		const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(PersonalUICompass::WindowId);
		const TSharedPtr<SPersonalUICompass> C = W ? SPersonalUICompass::FindIn(W->GetContent()) : nullptr;
		return C ? (bFind ? StaticCastSharedPtr<SWidget>(C->GetFindGem()) : StaticCastSharedPtr<SWidget>(C->GetRemoteGem())) : nullptr;
	}

	FString Where(const TArray<FString>& Args)
	{
		const FString What = Args.Num() > 1 ? Args[1].ToLower() : FString();
		const FString Rest = Args.Num() > 2 ? FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")) : FString();
		if (What == TEXT("gem"))
		{
			return Middle(Gem(Rest.ToLower() != TEXT("remote")));
		}
		const TSharedPtr<SPersonalUIFindTargetWindow> C = Content();
		if (!C)
		{
			return TEXT("the window is closed");
		}
		const int32 N = FCString::Atoi(*Rest);
		if (What == TEXT("row"))
		{
			return C->GetDetectedRows().IsValidIndex(N) ? Middle(C->GetDetectedRows()[N]) : TEXT("no such row");
		}
		if (What == TEXT("nearbyrow"))
		{
			return C->GetNearbyWidgets().IsValidIndex(N) ? Middle(C->GetNearbyWidgets()[N]) : TEXT("no such row");
		}
		if (What == TEXT("grouptriangle") || What == TEXT("groupmember"))
		{
			// A group row by its name ("drudge skulker"): its triangle, or the row after it (its first member while it is open).
			const int32 G = C->GetNearbyRows().IndexOfByPredicate([&Rest](const PersonalUINearby::FRow& R) { return R.bGroup && R.Key == Rest.ToLower(); });
			if (G == INDEX_NONE)
			{
				return TEXT("no such group");
			}
			TArray<FString> Inner = {TEXT("where"), What == TEXT("grouptriangle") ? TEXT("triangle") : TEXT("nearbyrow"), FString::FromInt(What == TEXT("grouptriangle") ? G : G + 1)};
			return Where(Inner);
		}
		if (What == TEXT("triangle"))
		{
			if (!C->GetNearbyWidgets().IsValidIndex(N) || !C->GetNearbyWidgets()[N]->IsGroup())
			{
				return TEXT("no such group row");
			}
			// The triangle's middle in desktop pixels (its place is in pixels from the row's top left).
			const TSharedPtr<SPersonalUINearbyRow> Row = C->GetNearbyWidgets()[N];
			const FIntRect T = Row->TrianglePx();
			const FGeometry G = Row->GetPaintSpaceGeometry();
			const FVector2D Size = FVector2D(G.GetLocalSize());
			const FIntPoint Px = PersonalUIPaint::SizePx(G);
			const FVector2D Local((T.Min.X + T.Max.X) * .5 * Size.X / FMath::Max(1, Px.X), (T.Min.Y + T.Max.Y) * .5 * Size.Y / FMath::Max(1, Px.Y));
			const FVector2D At = FVector2D(G.LocalToAbsolute(FVector2f(Local)));
			return FString::Printf(TEXT("%.0f %.0f"), At.X, At.Y);
		}
		if (What == TEXT("name"))
		{
			return C->GetWatchRows().IsValidIndex(N) ? Middle(C->GetWatchRows()[N]) : TEXT("no such row");
		}
		if (What == TEXT("namecheck"))
		{
			return C->GetWatchChecks().IsValidIndex(N) ? Middle(C->GetWatchChecks()[N]) : TEXT("no such row");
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
		if (What == TEXT("menu"))
		{
			return C->IsMenuOpen() ? Middle(C->GetAnchor()->GetPopup()) : TEXT("no menu");
		}
		// A placed piece by its name: "button Add Name", "check Exact Name", "input Name", "select Chat Alert", "slider Alert Volume".
		return Middle(C->GetPiece(What + TEXT(" ") + Rest));
	}

	/** Thwargle's Third Eye in the plugin registry: on, off, or not there. */
	FString ThirdEye()
	{
		UACEClientSubsystem* C = PersonalUITargetBar::Client();
		const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		const UACEPluginSubsystem* Plugins = GI ? GI->GetSubsystem<UACEPluginSubsystem>() : nullptr;
		const TSharedPtr<FACEClientPlugin>* P = Plugins ? Plugins->Plugins.FindByPredicate([](const TSharedPtr<FACEClientPlugin>& X) { return X && X->Id == TEXT("thirdeye"); }) : nullptr;
		return !P ? FString(TEXT("not there")) : (*P)->Enabled ? FString(TEXT("on")) : FString(TEXT("off"));
	}

	/** A chat window's last lines in his store (0 the main chat), for the run. */
	FString ChatLast(int32 Window, int32 Count)
	{
		PersonalUIChatFeed::FFeed Feed;
		PersonalUIChatFeed::Read(Feed, PersonalUIHud::Binder(), Window);
		TArray<FString> Lines;
		for (int32 I = FMath::Max(0, Feed.Lines.Num() - Count); I < Feed.Lines.Num(); ++I)
		{
			const FColor C = Feed.Lines[I].Color.ToFColorSRGB();
			Lines.Add(FString::Printf(TEXT("'%s' #%02X%02X%02X"), *Feed.Lines[I].Text, C.R, C.G, C.B));
		}
		return FString::Printf(TEXT("chat window %d (%s), its last %d lines: %s"), Window, Window == 0 || PersonalUIChat::IsWindowOpen(Window) ? TEXT("open") : TEXT("closed"), Lines.Num(),
			*FString::Join(Lines, TEXT(" | ")));
	}

	FAutoConsoleCommand Command(TEXT("personal.UI.FindTarget"),
		TEXT("New interface, Find Target: open, close, toggle, tab <name>; add <exact 0|1> <text>, remove <n>, on <n> <0|1>; watch|mark|chat|sound <0|1>, range <m>, ")
		TEXT("chatwindow <0-4>, volume <%>, default, test, choose; look, detected, new, names; filter <text>, click <row>, rightclick <row>, destination; ")
		TEXT("nearbyfilter <text>, nearbysort <0-3>, nearbyexpand <0|1>, nearbyshow <0-2> <0|1>, nearbyclick <row>, nearbytoggle <row>, nearbyrows, nearbybuilds; ")
		TEXT("where row|name|namecheck|nearbyrow|triangle <n>, where tab <name>, where gem remote|find, where close|menu, where <piece name>; chatopen <1-4> <0|1>, chatlast <window> [n], thirdeye, rows; describe."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("describe"));
			const auto Arg = [&Args](int32 I) { return Args.IsValidIndex(I) ? FCString::Atoi(*Args[I]) : 0; };
			const auto Tail = [&Args](int32 From) { return Args.Num() > From ? FString::Join(TArrayView<const FString>(Args).RightChop(From), TEXT(" ")) : FString(); };
			const TSharedPtr<SPersonalUIFindTargetWindow> C = Content();
			if (Verb == TEXT("open")) Open(TEXT("console"));
			else if (Verb == TEXT("close")) Close(TEXT("console"));
			else if (Verb == TEXT("toggle")) Toggle(TEXT("console"));
			else if (Verb == TEXT("tab"))
			{
				for (int32 I = 0; I < NumTabs; ++I)
				{
					if (Tail(1).Replace(TEXT(" "), TEXT("")).Equals(FString(TabName(ETab(I))).Replace(TEXT(" "), TEXT("")), ESearchCase::IgnoreCase) || Tail(1) == FString::FromInt(I))
					{
						ShowTab(ETab(I), TEXT("console"));
					}
				}
			}
			else if (Verb == TEXT("add")) Say(AddName(Tail(2), Arg(1) != 0, TEXT("console")) ? TEXT("added") : TEXT("not added"));
			else if (Verb == TEXT("remove")) Say(RemoveName(Arg(1), TEXT("console")) ? TEXT("removed") : TEXT("not removed"));
			else if (Verb == TEXT("on")) SetNameOn(Arg(1), Arg(2) != 0, TEXT("console"));
			else if (Verb == TEXT("watch")) SetWatch(Arg(1) != 0, TEXT("console"));
			else if (Verb == TEXT("mark")) SetMarkWorld(Arg(1) != 0, TEXT("console"));
			else if (Verb == TEXT("range")) SetRange(Arg(1), TEXT("console"));
			else if (Verb == TEXT("chat")) SetChat(Arg(1) != 0, TEXT("console"));
			else if (Verb == TEXT("chatwindow")) SetChatWindow(EChat(FMath::Clamp(Arg(1), 0, NumChats - 1)), TEXT("console"));
			else if (Verb == TEXT("sound")) SetSound(Arg(1) != 0, TEXT("console"));
			else if (Verb == TEXT("volume")) SetVolume(Arg(1), TEXT("console"));
			else if (Verb == TEXT("default")) UseDefaultSound(TEXT("console"));
			else if (Verb == TEXT("test")) TestSound(TEXT("console"));
			else if (Verb == TEXT("choose")) PersonalUIFindTargetAlerts::ChooseSound([](const FString& File, const FString& Name) { SetSoundFile(File, Name, TEXT("console")); });
			else if (Verb == TEXT("look")) LookNow(TEXT("console"));
			else if (Verb == TEXT("detected") || Verb == TEXT("new"))
			{
				const TArray<FTarget>& List = Verb == TEXT("new") ? LastLook().New : LastLook().Targets;
				TArray<FString> Lines;
				for (const FTarget& T : List)
				{
					FACEPosition P;
					const FString Where = PositionOf(T.Guid, P) && P.IsValid() ? ACEWaypoint::Format(ACEWaypoint::Coordinates(P)) : FString(TEXT("?"));
					Lines.Add(FString::Printf(TEXT("%08X '%s' %s at %s"), uint32(T.Guid), *T.Name, *MetersText(T.Meters), *Where));
				}
				Say(FString::Printf(TEXT("%s (%d): %s"), *Verb, Lines.Num(), *FString::Join(Lines, TEXT("; "))));
			}
			else if (Verb == TEXT("names"))
			{
				TArray<FString> Lines;
				for (const FWatchName& N : Names())
				{
					Lines.Add(FString::Printf(TEXT("'%s' %s %s"), *N.Text, KindName(N.bExact), N.bOn ? TEXT("on") : TEXT("off")));
				}
				Say(FString::Printf(TEXT("names (%d): %s"), Lines.Num(), *FString::Join(Lines, TEXT("; "))));
			}
			else if (Verb == TEXT("filter") && C) C->SetFilter(Tail(1));
			else if (Verb == TEXT("nearbyfilter") && C) C->SetNearbyFilter(Tail(1));
			else if (Verb == TEXT("nearbysort") && C) C->SetNearbySort(Arg(1));
			else if (Verb == TEXT("nearbyexpand") && C) C->SetNearbyExpand(Arg(1) != 0);
			else if (Verb == TEXT("nearbyshow") && C) C->SetNearbyShow(Arg(1), Arg(2) != 0);
			else if (Verb == TEXT("nearbyclick") && C) C->ClickNearbyRow(Arg(1));
			else if (Verb == TEXT("nearbytoggle") && C) C->ToggleNearbyGroup(Arg(1));
			else if (Verb == TEXT("nearbyrows") && C) Say(FString::Printf(TEXT("nearby rows (%d; builds %d, last %.3f ms; selected %08X): %s"), C->NearbyTexts().Num(),
				PersonalUINearby::BuildCount(), PersonalUINearby::LastBuildSeconds() * 1000.0, uint32(C->GetNearbySelected()), *FString::Join(C->NearbyTexts(), TEXT("; "))));
			else if (Verb == TEXT("nearbystate"))
			{
				// What the client holds: the object selected in the world, and the destination.
				UACEClientSubsystem* Client = PersonalUITargetBar::Client();
				const int32 Sel = Client ? Client->GetSelectedObject().Guid : 0;
				Say(FString::Printf(TEXT("world selection %08X '%s'; destination %s"), uint32(Sel), *PersonalUIFindTarget::SelectedName(),
					PersonalUIMapDestination::Has() ? *FString::Printf(TEXT("'%s' at %s"), *PersonalUIMapDestination::Get().Name, *ACEWaypoint::Format(PersonalUIMapDestination::Get().Coordinates)) : TEXT("none")));
			}
			else if (Verb == TEXT("nearbybuilds")) Say(FString::Printf(TEXT("nearby builds %d"), PersonalUINearby::BuildCount()));
			else if (Verb == TEXT("click") && C) C->ClickRow(Arg(1));
			else if (Verb == TEXT("rightclick") && C) C->RightClickRow(Arg(1), FVector2D(FSlateApplication::Get().GetCursorPos()));
			else if (Verb == TEXT("destination") && C) Say(C->PickSetAsDestination() ? TEXT("destination set") : TEXT("no destination set"));
			else if (Verb == TEXT("where")) Say(FString::Printf(TEXT("where %s: %s"), *Tail(1), *Where(Args)));
			else if (Verb == TEXT("chatopen")) PersonalUIChat::SetWindowOpen(Arg(1), Arg(2) != 0, TEXT("console"));
			else if (Verb == TEXT("chatlast")) Say(ChatLast(Arg(1), FMath::Max(1, Args.Num() > 2 ? Arg(2) : 3)));
			else if (Verb == TEXT("thirdeye")) Say(TEXT("Third Eye ") + ThirdEye());
			else if (Verb == TEXT("rows") && C) Say(FString::Printf(TEXT("rows: Detected (%d) %s; Watch List (%d) %s"), C->DetectedTexts().Num(), *FString::Join(C->DetectedTexts(), TEXT("; ")),
				C->WatchTexts().Num(), *FString::Join(C->WatchTexts(), TEXT("; "))));
			Say(FString::Printf(TEXT("%s; window %s on the %s tab; marks in the world %d"), *Describe(), IsOpen() ? *PersonalUIWindows::Describe(PersonalUIFindTarget::WindowId) : TEXT("closed"),
				TabName(Tab()), PersonalUIFindTargetAlerts::WorldMarks().Num()));
		}));
}
