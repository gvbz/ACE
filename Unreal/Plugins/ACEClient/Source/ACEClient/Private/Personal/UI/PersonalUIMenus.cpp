#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPieceNames.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIFadePieces.h"
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIDesktopSpace.h"
#include "Brushes/SlateColorBrush.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUISizes::ESize;
using PersonalUIScale::Units;

namespace PersonalUIMenusData
{
	int32 Css(float Value)
	{
		return PersonalUISizes::CssPx(Value, PersonalUIScale::Step());
	}

	FGeometry ChildPx(const FGeometry& G, float X, float Y, float W, float H)
	{
		const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
		return G.MakeChild(FVector2D(W, H) / Scale, FSlateLayoutTransform(FVector2D(X, Y) / Scale));
	}

	/**
	 * A piece over the row mirrored left to right (pixel i on W-1-i), then moved ShiftPx to the right: the submenu arrow of a
	 * list that opens left, mirrored in its own place.
	 */
	void PaintMirrored(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FPersonalUIStyle::FDrawn& D, FIntPoint Size, int32 ShiftPx)
	{
		const float Pad = float(D.Pad);
		const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
		const FVector2f PieceSize(float(Size.X) + 2.f * Pad, float(Size.Y) + 2.f * Pad);
		FSlateDrawElement::MakeBox(Out, Layer, G.ToPaintGeometry(PieceSize, FSlateLayoutTransform(1.f / Scale, FVector2f(float(ShiftPx) - Pad, -Pad) / Scale),
			FSlateRenderTransform(FScale2f(-1.f, 1.f)), FVector2f(0.5f, 0.5f)), D.Brush);
	}

	/**
	 * The columns the baked menu_arrow covers at a step (alpha above 0), counted from the row's right end: the arrow is in the
	 * nine-slice's right margin, drawn 1:1 there, so in a row W px wide it covers columns W - X to W - Y. Read once per step
	 * from the texture; the palette's place (9 css px from the right, 7 wide) when the file cannot be read.
	 */
	FIntPoint ArrowFromRightPx(int32 Step)
	{
		static TMap<FString, FIntPoint> Cache;
		// Menu_arrow is a nine-slice, drawn from the matching made step between the made steps.
		const int32 Set = PersonalUISizes::IsTextureSet(Step) ? Step : PersonalUISizes::MatchingMadeStep(Step);
		const FString Path = FPersonalUIStyle::DataDir() / FString::Printf(TEXT("Textures/%d/menu_arrow.png"), Set);
		if (const FIntPoint* Found = Cache.Find(Path))
		{
			return *Found;
		}
		FIntPoint Result(PersonalUISizes::CssPx(16.f, Step), PersonalUISizes::CssPx(10.f, Step));
		TArray<uint8> Bytes;
		if (FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
		{
			IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
			const TSharedPtr<IImageWrapper> Decoder = Module.CreateImageWrapper(EImageFormat::PNG);
			TArray64<uint8> Raw;
			if (Decoder && Decoder->SetCompressed(Bytes.GetData(), Bytes.Num()) && Decoder->GetRaw(ERGBFormat::BGRA, 8, Raw))
			{
				const int32 W = int32(Decoder->GetWidth()), H = int32(Decoder->GetHeight());
				int32 MinX = W, MaxX = -1;
				for (int32 Y = 0; Y < H; ++Y)
				{
					for (int32 X = 0; X < W; ++X)
					{
						if (Raw[(int64(Y) * W + X) * 4 + 3] > 0)
						{
							MinX = FMath::Min(MinX, X);
							MaxX = FMath::Max(MaxX, X);
						}
					}
				}
				if (MaxX >= MinX)
				{
					Result = FIntPoint(W - MinX, W - MaxX);
				}
			}
		}
		Cache.Add(Path, Result);
		return Result;
	}

	/** Stage E1: a tooltip's text in lines: its own line breaks, and each line wrapped by words to fit WidthPx in the small font. */
	TArray<FString> WrapTipLines(const FString& Text, int32 WidthPx, int32 Step)
	{
		TArray<FString> Out;
		TArray<FString> Paragraphs;
		Text.ParseIntoArray(Paragraphs, TEXT("\n"), false);
		const FSlateFontInfo SmallFont = PersonalUIFonts::Font(PersonalUIFonts::Small());
		auto Fits = [&](const FString& Line)
		{
			const PersonalUIText::FInk Ink = PersonalUIText::DrawnInk(Line, SmallFont, Step);
			return FMath::Max(Ink.Advance, Ink.Right) - FMath::Min(0, Ink.Left) <= WidthPx;
		};
		for (const FString& Paragraph : Paragraphs)
		{
			TArray<FString> Words;
			Paragraph.ParseIntoArray(Words, TEXT(" "), true);
			FString Line;
			for (const FString& Word : Words)
			{
				const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
				if (!Line.IsEmpty() && !Fits(Longer))
				{
					Out.Add(Line);
					Line = Word;
				}
				else
				{
					Line = Longer;
				}
			}
			Out.Add(Line);
		}
		while (Out.Num() > 1 && Out.Last().IsEmpty())
		{
			Out.Pop();
		}
		return Out;
	}

	const TCHAR* LookName(EPersonalUIPressLook Look)
	{
		return Look == EPersonalUIPressLook::Held ? TEXT("held") : Look == EPersonalUIPressLook::Hover ? TEXT("hover") : TEXT("ready");
	}

	/** A text in one of the B2 fonts, with the palette's 0 1px black shadow. */
	TSharedRef<STextBlock> Text(const FText& InText, const PersonalUIFonts::FSpec& Spec, const TAttribute<FSlateColor>& Color)
	{
		return SNew(STextBlock)
			.Text(InText)
			.Font(PersonalUIFonts::Font(Spec))
			.ColorAndOpacity(Color)
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor::Black);
	}

	/** Paints a popup child: in place for tests, else deferred over everything else in the window. */
	int32 PaintPopup(const FArrangedWidget& Child, const SWidget* Parent, const FPaintArgs& Args, FSlateWindowElementList& Out, int32 Layer,
		const FWidgetStyle& Style, bool bEnabled)
	{
		if (PersonalUIControls::IsListInPlaceForTests())
		{
			return Child.Widget->Paint(Args.WithNewParent(Parent), Child.Geometry, FSlateRect(-1e7f, -1e7f, 1e7f, 1e7f), Out, Layer + 100, Style, bEnabled);
		}
		Out.QueueDeferredPainting(FSlateWindowElementList::FDeferredPaint(Child.Widget, Args, Child.Geometry, Style, bEnabled));
		return Layer;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pop-up anchor

SPersonalUIPopupAnchor::SPersonalUIPopupAnchor()
	: Children(this)
{
}

SPersonalUIPopupAnchor::~SPersonalUIPopupAnchor()
{
	if (EscapeId != INDEX_NONE)
	{
		FPersonalNewInterface::Unregister(EscapeId);
	}
}

void SPersonalUIPopupAnchor::Construct(const FArguments& InArgs)
{
	SetVisibility(InArgs._Visibility);
	Content = InArgs._Content.Widget;
	Children.Add(Content.ToSharedRef());
}

void SPersonalUIPopupAnchor::Open(const TSharedRef<SWidget>& InPopup, FVector2D InAt, bool bInMenu, bool bInFlip)
{
	Close();
	Popup = InPopup;
	bMenu = bInMenu;
	bFlip = bInFlip;
	AbsoluteAt = InAt;
	PopupAbsolute = FSlateRect();
	// Until the first tick places it: at the point, from the content's last place.
	LocalPos = FVector2D(GetTickSpaceGeometry().AbsoluteToLocal(InAt));
	Children.Add(InPopup);
	if (!bListening)
	{
		bListening = true;
		PersonalUIControls::AddPressListener(SharedThis(this), [Weak = TWeakPtr<SPersonalUIPopupAnchor>(SharedThis(this))](FVector2D At)
		{
			const TSharedPtr<SPersonalUIPopupAnchor> Self = Weak.Pin();
			// A menu closes on a press outside it; a tooltip on any press.
			if (Self && Self->IsOpen() && (!Self->bMenu || !Self->IsOverPopup(At)))
			{
				Self->Close();
			}
		});
	}
	if (bMenu)
	{
		FPersonalNewInterface::FEscapeWindow Escape;
		Escape.Group = FPersonalNewInterface::EEscapeGroup::SmallPopup;
		Escape.IsOpen = [Weak = TWeakPtr<SPersonalUIPopupAnchor>(SharedThis(this))] { const TSharedPtr<SPersonalUIPopupAnchor> S = Weak.Pin(); return S && S->IsMenuOpen(); };
		Escape.Close = [Weak = TWeakPtr<SPersonalUIPopupAnchor>(SharedThis(this))] { if (const TSharedPtr<SPersonalUIPopupAnchor> S = Weak.Pin()) S->Close(); };
		Escape.ZOrder = [] { return 2000; };
		EscapeId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape));
	}
	Invalidate(EInvalidateWidgetReason::ChildOrder);
}

void SPersonalUIPopupAnchor::Close()
{
	if (EscapeId != INDEX_NONE)
	{
		FPersonalNewInterface::Unregister(EscapeId);
		EscapeId = INDEX_NONE;
	}
	if (!Popup)
	{
		return;
	}
	Children.Remove(Popup.ToSharedRef());
	Popup.Reset();
	bMenu = false;
	PopupWindow.Reset();
	Invalidate(EInvalidateWidgetReason::ChildOrder);
}

bool SPersonalUIPopupAnchor::IsOverPopup(FVector2D Absolute) const
{
	if (!Popup)
	{
		return false;
	}
	static const FName MenuType(TEXT("SPersonalUIMenu"));
	if (Popup->GetType() == MenuType)
	{
		return StaticCastSharedPtr<SPersonalUIMenu>(Popup)->IsOverSelf(Absolute);
	}
	return PopupAbsolute.ContainsPoint(Absolute);
}

void SPersonalUIPopupAnchor::MoveTo(FVector2D Absolute)
{
	if (Popup)
	{
		AbsoluteAt = Absolute;
		LocalPos = FVector2D(GetTickSpaceGeometry().AbsoluteToLocal(Absolute));
		Invalidate(EInvalidateWidgetReason::Layout);
	}
}

FVector2D SPersonalUIPopupAnchor::Place(FVector2D At, FVector2D Size, const FSlateRect& Bounds, bool bInFlip)
{
	FVector2D Pos = At;
	if (bInFlip && Pos.X + Size.X > Bounds.Right && At.X - Size.X >= Bounds.Left)
	{
		Pos.X = At.X - Size.X;
	}
	if (bInFlip && Pos.Y + Size.Y > Bounds.Bottom && At.Y - Size.Y >= Bounds.Top)
	{
		Pos.Y = At.Y - Size.Y;
	}
	Pos.X = FMath::Max(Bounds.Left, FMath::Min(Pos.X, Bounds.Right - Size.X));
	Pos.Y = FMath::Max(Bounds.Top, FMath::Min(Pos.Y, Bounds.Bottom - Size.Y));
	return Pos;
}

void SPersonalUIPopupAnchor::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!Popup || !FSlateApplication::IsInitialized())
	{
		return;
	}
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const FVector2D Size = Popup->GetDesiredSize() * Scale;
	FSlateRect Bounds(-1e7f, -1e7f, 1e7f, 1e7f);
	if (!PopupWindow.IsValid())
	{
		PopupWindow = FSlateApplication::Get().FindWidgetWindow(AsShared());
	}
	if (const TSharedPtr<SWindow> Window = PopupWindow.Pin(); Window && !Window->IsVirtualWindow())
	{
		Bounds = Window->GetClientRectInScreen();
	}
	const FVector2D Pos = Place(AbsoluteAt, Size, Bounds, bFlip);
	const FVector2D Origin = FVector2D(AllottedGeometry.GetAbsolutePosition());
	LocalPos = FVector2D(FMath::RoundToDouble(Pos.X - Origin.X), FMath::RoundToDouble(Pos.Y - Origin.Y)) / Scale;
}

void SPersonalUIPopupAnchor::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	if (Content && ArrangedChildren.Accepts(Content->GetVisibility()))
	{
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Content.ToSharedRef(), FVector2D::ZeroVector, FVector2D(AllottedGeometry.GetLocalSize())));
	}
	if (Popup && ArrangedChildren.Accepts(Popup->GetVisibility()))
	{
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Popup.ToSharedRef(), LocalPos, Popup->GetDesiredSize()));
	}
}

FVector2D SPersonalUIPopupAnchor::ComputeDesiredSize(float) const
{
	return Content ? Content->GetDesiredSize() : FVector2D::ZeroVector;
}

int32 SPersonalUIPopupAnchor::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	int32 Max = LayerId;
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FArrangedWidget& Child = Arranged[I];
		if (Child.Widget == Content)
		{
			Max = FMath::Max(Max, Child.Widget->Paint(Args.WithNewParent(this), Child.Geometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
		}
		else
		{
			// In desktop space, as the presses it is compared with (painting is in the window's space).
			PopupAbsolute = PersonalUIDesktopSpace::Rect(Args, Child.Geometry);
			Max = FMath::Max(Max, PersonalUIMenusData::PaintPopup(Child, this, Args, OutDrawElements, Max, InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
		}
	}
	// A tooltip is never hit: it must not take the hover from the slot under it.
	return Max;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Tabs

float SPersonalUITab::Width(const FString& Text, bool bInSection)
{
	const int32 Step = PersonalUIScale::Step();
	return PersonalUIText::CssWidth(Text, PersonalUIFonts::Font(PersonalUIFonts::Section()), Step) + 2.f * (bInSection ? 12.f : 16.f) * Step / 100.f;
}

int32 SPersonalUITab::WidthPx(const FString& Text, bool bInSection)
{
	// The label's span: 4 css px margin and 12 (page) or 8 (section) css px padding on each side.
	const int32 Step = PersonalUIScale::Step();
	return PersonalUIFonts::WidthPx(Text, PersonalUIFonts::Section(), Step) + 2 * PersonalUISizes::CssPx(bInSection ? 12.f : 16.f, Step);
}

void SPersonalUITab::Construct(const FArguments& InArgs)
{
	bSection = InArgs._bSection;
	bSelectedAttribute = InArgs._bSelected;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	GroundAlpha = InArgs._GroundAlpha;
	const int32 Step = PersonalUIScale::Step();
	const int32 H = PersonalUIScale::Px(ESize::TabHeightB2);
	const PersonalUIFonts::FSpec Spec = PersonalUIFonts::Section();
	// The label's box: 4 css px below the tab's top (its frame), 4 above its foot (the row's line); the capitals centered in
	// it, 1 css px lower while held.
	const PersonalUIFrame::FSpan Inside = InsidePx(bSection, Step);
	const int32 Top = PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), PersonalUIFonts::Font(Spec), Step);
	const float Shift = Units(PersonalUISizes::CssPx(1.f, Step));
	const TSharedRef<STextBlock> Label = PersonalUIMenusData::Text(InArgs._Text, Spec, TAttribute<FSlateColor>::CreateLambda([this]
	{
		return FSlateColor(IsSelected() || GetLook() != EPersonalUIPressLook::Ready ? PersonalUIText::Gold100() : PersonalUIText::InkMuted());
	}));
	Label->SetRenderTransform(TAttribute<TOptional<FSlateRenderTransform>>::CreateLambda([this, Shift]
	{
		return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(0.f, IsTextLowered() ? Shift : 0.f)));
	}));
	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(Units(WidthPx(InArgs._Text.ToString(), bSection)))
		.HeightOverride(Units(H))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(0.f, Units(Top), 0.f, 0.f)
		[
			Label
		]
	];
}

PersonalUIFrame::FSpan SPersonalUITab::InsidePx(bool bInSection, int32 Step)
{
	// The tab as its bake draws it (its foot falls on part of a pixel at some steps), 4 css px in from its top and its foot.
	const float Inset = 4.f * Step / 100.f;
	const PersonalUIFrame::FSpan Tab = PersonalUIFrame::DrawnExtent(PieceName(bInSection, false, EPersonalUIPressLook::Ready), Step, PersonalUISizes::Px(ESize::TabHeightB2, Step));
	return PersonalUIFrame::FSpan{Tab.Top + Inset, Tab.Bottom - Inset};
}

FName SPersonalUITab::PieceName(bool bInSection, bool bSelected, EPersonalUIPressLook Look)
{
	const TCHAR* Prefix = bInSection ? TEXT("tab_section_") : TEXT("tab_");
	return PersonalUIPieceNames::Join(Prefix, bSelected ? TEXT("selected") : PersonalUIMenusData::LookName(Look));
}

FName SPersonalUITab::GetPieceName() const
{
	return PieceName(bSection, IsSelected(), IsSelected() ? EPersonalUIPressLook::Ready : GetLook());
}

int32 SPersonalUITab::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// The selected tab reaches 1 css px below its row.
	const int32 Extra = IsSelected() ? PersonalUISizes::CssPx(1.f, PersonalUIScale::Step()) : 0;
	const float A = FMath::Clamp(GroundAlpha.Get(1.f), 0.f, 1.f);
	const FName Piece = GetPieceName();
	// Run 2 (2026-11-29): a tab is its frame and its label. The selected tab's face is the window's ground as it is there; a tab
	// that is not selected has the ground with an even black at 35% (times Main Window Opacity) over it. The frame stays solid.
	const FSlateBrush* Mask = PersonalUIFadePieces::FaceMask(Piece);
	const FSlateBrush* Frame = PersonalUIFadePieces::Frame(Piece);
	if (Mask && Frame)
	{
		const float Pad = float(FPersonalUIStyle::Get().PadPx(Piece));
		const FPaintGeometry Box = PersonalUIPaint::Px(AllottedGeometry, -Pad, -Pad, Size.X + 2.f * Pad, Size.Y + Extra + 2.f * Pad);
		if (!IsSelected())
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId, Box, Mask, ESlateDrawEffect::None, FLinearColor(1.f, 1.f, 1.f, UnselectedTint * A));
		}
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, Box, Frame);
		return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
	}
	// Without the piece's picture (no theme folder): the whole piece, as before.
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, Piece, 0, 0, Size.X, Size.Y + Extra);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

SPersonalUITabs::SPersonalUITabs()
	: Children(this)
{
}

void SPersonalUITabs::Construct(const FArguments& InArgs)
{
	Selected = InArgs._Selected;
	OnSelectionChanged = InArgs._OnSelectionChanged;
	OnTabClicked = InArgs._OnTabClicked;
	GroundAlpha = InArgs._GroundAlpha;
	const int32 Step = PersonalUIScale::Step();
	TopPx = PersonalUISizes::CssPx(float(InArgs._TopCss >= 0 ? InArgs._TopCss : (InArgs._bSection ? 8 : 2)), Step);
	LeftPx = PersonalUISizes::CssPx(float(InArgs._LeftCss), Step);
	float Exact = 0.f;
	for (int32 I = 0; I < InArgs._Tabs.Num(); ++I)
	{
		TSharedPtr<SPersonalUITab> Tab;
		SAssignNew(Tab, SPersonalUITab)
			.Text(FText::FromString(InArgs._Tabs[I]))
			.bSection(InArgs._bSection)
			.bSelected_Lambda([this, I] { return Selected == I; })
			.GroundAlpha_Lambda([this] { return GroundAlpha.Get(1.f); })
			.ForceLook(InArgs._ForceLook)
			.OnClicked(FSimpleDelegate::CreateLambda([this, I]
			{
				if (OnTabClicked.IsBound())
				{
					OnTabClicked.Execute(I);
				}
				else
				{
					SetSelected(I);
				}
			}));
		TabWidgets.Add(Tab);
		Children.Add(Tab.ToSharedRef());
		// Each tab from the rounded sum of the widths before it to the rounded sum with it, as CSS lays a row of tabs out.
		const int32 Left = FMath::RoundToInt(Exact);
		Exact += SPersonalUITab::Width(InArgs._Tabs[I], InArgs._bSection);
		Lefts.Add(LeftPx + Left);
		Widths.Add(FMath::RoundToInt(Exact) - Left);
	}
	const int32 Sum = LeftPx + FMath::RoundToInt(Exact);
	WidthPx = InArgs._WidthPx > 0 ? InArgs._WidthPx : InArgs._WidthCss > 0 ? PersonalUISizes::CssPx(float(InArgs._WidthCss), Step) : Sum;
}

void SPersonalUITabs::SetSelected(int32 Index)
{
	if (Index == Selected || !TabWidgets.IsValidIndex(Index))
	{
		return;
	}
	Selected = Index;
	OnSelectionChanged.ExecuteIfBound(Index);
}

void SPersonalUITabs::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	const int32 H = PersonalUIScale::Px(ESize::TabHeightB2);
	for (int32 I = 0; I < TabWidgets.Num(); ++I)
	{
		const TSharedRef<SPersonalUITab> Tab = TabWidgets[I].ToSharedRef();
		if (ArrangedChildren.Accepts(Tab->GetVisibility()))
		{
			ArrangedChildren.AddWidget(FArrangedWidget(Tab, PersonalUIMenusData::ChildPx(AllottedGeometry, float(Lefts[I]), float(TopPx), float(Widths[I]), float(H))));
		}
	}
}

FVector2D SPersonalUITabs::ComputeDesiredSize(float) const
{
	return FVector2D(Units(WidthPx), Units(TopPx + PersonalUIScale::Px(ESize::TabHeightB2)));
}

int32 SPersonalUITabs::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// Run 2 (2026-11-29): no band behind the row; the window's ground shows there (the window fades it over the rows).
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	int32 Layer = LayerId + 1;
	const FArrangedWidget* SelectedChild = nullptr;
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FArrangedWidget& Child = Arranged[I];
		if (TabWidgets.IsValidIndex(Selected) && Child.Widget == TabWidgets[Selected])
		{
			SelectedChild = &Child;
			continue;
		}
		Layer = FMath::Max(Layer, Child.Widget->Paint(Args.WithNewParent(this), Child.Geometry, MyCullingRect, OutDrawElements, Layer, InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
	}
	// The row's line along the foot, solid, over the unselected tabs; never under the selected tab's face, which stays open to the
	// row below it at every opacity. 2026-11-29: it runs on under each of the selected tab's sides by its own height, as the tab
	// picture's foot corners expect (their outer columns are open there); cut at the tab's outer edges it left a gap at both
	// foot corners. The sides are at least as wide as the line at every step, so it never reaches the face.
	const int32 Line = PersonalUIScale::Px(ESize::TabLine);
	if (!SelectedChild || !TabWidgets.IsValidIndex(Selected))
	{
		PersonalUIControlsData::PaintBox(OutDrawElements, Layer + 1, AllottedGeometry, TEXT("tab_line"), 0, Size.Y - Line, Size.X, Line);
	}
	else
	{
		const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
		const int32 Cut[2][2] = {{-Size.X, Lefts[Selected] + Line}, {Lefts[Selected] + Widths[Selected] - Line, 2 * Size.X}};
		for (const auto& Span : Cut)
		{
			const FSlateRect Clip(FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(float(Span[0]), float(-Size.Y)) / Scale)),
				FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(float(Span[1]), float(2 * Size.Y)) / Scale)));
			OutDrawElements.PushClip(FSlateClippingZone(Clip));
			PersonalUIControlsData::PaintBox(OutDrawElements, Layer + 1, AllottedGeometry, TEXT("tab_line"), 0, Size.Y - Line, Size.X, Line);
			OutDrawElements.PopClip();
		}
	}
	Layer += 2;
	if (SelectedChild)
	{
		Layer = FMath::Max(Layer, SelectedChild->Widget->Paint(Args.WithNewParent(this), SelectedChild->Geometry, MyCullingRect, OutDrawElements, Layer, InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
	}
	return Layer;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Item slot

int32 SPersonalUIItemSlot::DragThresholdPx()
{
	return PersonalUIMenusData::Css(4.f);
}

void SPersonalUIItemSlot::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	Icon = InArgs._Icon;
	IconUnder = InArgs._IconUnder;
	bSelected = InArgs._bSelected;
	bProtected = InArgs._bProtected;
	bDropTarget = InArgs._bDropTarget;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	OnDragStarted = InArgs._OnDragStarted;
	OnRightClicked = InArgs._OnRightClicked;
	OnPressed = InArgs._OnPressed;
	OnDoubleClicked = InArgs._OnDoubleClicked;
	OnDragBegun = InArgs._OnDragBegun;
	bNoDrag = InArgs._bNoDrag;
	TooltipTitle = InArgs._TooltipTitle;
	TooltipLines = InArgs._TooltipLines;
	HoverItem = InArgs._HoverItem;
	const int32 Step = PersonalUIScale::Step();
	const int32 S = PersonalUIScale::Px(ESize::ItemSlot);
	const int32 Border = PersonalUISizes::CssPx(2.f, Step);
	TSharedRef<SWidget> Inside = SNullWidget::NullWidget;
	if (InArgs._Count > 0)
	{
		// The count: bold 12/13, its line box at the foot inside the border, 2 css px from the right; a thin dark outline for
		// the palette's glow.
		const PersonalUIFonts::FSpec Spec = PersonalUIFonts::Count();
		const int32 Line = PersonalUIFonts::LineHeightPx(Spec, Step);
		const int32 Top = S - Border - Line + PersonalUIFonts::LineTopPx(Line, Spec, Step);
		FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
		Font.OutlineSettings.OutlineSize = 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.6f);
		SAssignNew(CountText, STextBlock)
			.Text(FText::AsNumber(InArgs._Count))
			.Font(Font)
			.ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor::Black)
			.RenderTransform_Lambda([this] { return FSlateRenderTransform(FVector2f(0.f, Units(GetContentOffsetPx()))); });
		Inside = SNew(SBox).HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, Units(Top), Units(Border + PersonalUISizes::CssPx(2.f, Step)), 0.f)[CountText.ToSharedRef()];
	}
	ChildSlot
	[
		SAssignNew(Anchor, SPersonalUIPopupAnchor)
		[
			SNew(SBox).WidthOverride(Units(S)).HeightOverride(Units(S))[Inside]
		]
	];
}

FName SPersonalUIItemSlot::PieceName(EPersonalUISlotKind InKind, EPersonalUIPressLook Look)
{
	const TCHAR* K = InKind == EPersonalUISlotKind::Filled ? TEXT("filled") : InKind == EPersonalUISlotKind::Equip ? TEXT("equip") : TEXT("empty");
	return PersonalUIPieceNames::Join(TEXT("slot_"), K, TEXT("_"), PersonalUIMenusData::LookName(Look));
}

FName SPersonalUIItemSlot::GetPieceName() const
{
	return PieceName(Kind, GetLook());
}

FName SPersonalUIItemSlot::GetOutlineName() const
{
	// Stage D3: the drop outline wins while an item is dragged over the slot. After-merge build 1: protection is the mark, not an outline.
	static const FName Selected(TEXT("slot_selected")), Drop(TEXT("slot_drop"));
	return bDropTarget.Get() ? Drop : bSelected.Get() ? Selected : NAME_None;
}

FIntRect SPersonalUIItemSlot::MarkRectPx(FIntPoint SlotPx, int32 Step, int32 Down)
{
	const int32 Border = PersonalUISizes::CssPx(2.f, Step);
	const int32 Mark = PersonalUISizes::CssPx(12.f, Step);
	return FIntRect(Border, SlotPx.Y - Border - Mark + Down, Border + Mark, SlotPx.Y - Border + Down);
}

int32 SPersonalUIItemSlot::GetContentOffsetPx() const
{
	return GetLook() == EPersonalUIPressLook::Held ? PersonalUIMenusData::Css(1.f) : 0;
}

void SPersonalUIItemSlot::ShowTooltip(FVector2D AbsoluteAt)
{
	if (TooltipTitle.IsEmpty() || !Anchor || Anchor->IsMenuOpen())
	{
		return;
	}
	// Hover Descriptions on, the item's card in place of the tooltip (AbsoluteAt is the pointer and the tooltip's offset).
	if (HoverItem != 0 && PersonalUIHoverCard::OpenItem(Anchor, HoverItem, AbsoluteAt - PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()), AsShared()))
	{
		return;
	}
	Anchor->Open(SNew(SPersonalUITooltip).Title(TooltipTitle).Lines(TooltipLines), AbsoluteAt, false);
}

void SPersonalUIItemSlot::CloseTooltip()
{
	HoverSince = -1.0;
	if (Anchor && Anchor->IsOpen() && !Anchor->IsMenuOpen())
	{
		Anchor->Close();
	}
}

void SPersonalUIItemSlot::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPersonalUIPressable::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The tooltip after half a second of hover, beside the cursor.
	if (HoverSince >= 0.0 && !GetPress().IsHeld() && Anchor && !Anchor->IsOpen() && InCurrentTime - HoverSince > 0.5)
	{
		const FVector2D At = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCursorPos() : LastCursor;
		// The one tooltip place: just past the cursor picture's lower right corner (PersonalUITipPlace).
		ShowTooltip(At + PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()));
		HoverSince = -2.0;
	}
}

void SPersonalUIItemSlot::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SPersonalUIPressable::OnMouseEnter(MyGeometry, MouseEvent);
	LastCursor = MouseEvent.GetScreenSpacePosition();
	OnEntered.ExecuteIfBound();
	if (HoverSince == -1.0)
	{
		HoverSince = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCurrentTime() : 0.0;
	}
}

void SPersonalUIItemSlot::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SPersonalUIPressable::OnMouseLeave(MouseEvent);
	// A card held with Shift stays when the pointer leaves its slot.
	if (PersonalUIHoverCard::KeepOnLeave(Anchor, AsShared()))
	{
		HoverSince = -1.0;
		return;
	}
	CloseTooltip();
}

FReply SPersonalUIItemSlot::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	CloseTooltip();
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		bRightDown = true;
		return FReply::Handled();
	}
	const FReply Reply = SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
	bDragging = false;
	PressAbs = MouseEvent.GetScreenSpacePosition();
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && GetPress().IsHeld())
	{
		OnPressed.ExecuteIfBound(PressAbs);
	}
	return Reply;
}

FReply SPersonalUIItemSlot::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Stage D3: the second press of a double click uses the item; it starts no press, so it neither acts again nor drags.
	if (OnDoubleClicked.IsBound() && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		CloseTooltip();
		OnDoubleClicked.Execute();
		return FReply::Handled();
	}
	return SPersonalUIPressable::OnMouseButtonDoubleClick(MyGeometry, MouseEvent);
}

FReply SPersonalUIItemSlot::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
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
	return SPersonalUIPressable::OnMouseButtonUp(MyGeometry, MouseEvent);
}

FReply SPersonalUIItemSlot::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	FReply Reply = SPersonalUIPressable::OnMouseMove(MyGeometry, MouseEvent);
	LastCursor = MouseEvent.GetScreenSpacePosition();
	if (GetPress().IsHeld() && !bDragging && FVector2D::Distance(MouseEvent.GetScreenSpacePosition(), PressAbs) > DragThresholdPx()
		&& !bNoDrag.Get(false))
	{
		// The press becomes a drag: it will not act on release.
		bDragging = true;
		CancelPress();
		OnDragStarted.ExecuteIfBound();
		OnDragBegun.ExecuteIfBound(MouseEvent.GetScreenSpacePosition());
		if (HasMouseCapture())
		{
			Reply = FReply::Handled().ReleaseMouseCapture();
		}
	}
	return Reply;
}

int32 SPersonalUIItemSlot::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using PersonalUIControlsData::PaintImage;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// The selected, protected and drop-target pieces are whole slots (their ground included, opaque inside the outline), so
	// they are the slot's ground and the icon is drawn on them (stage D2: drawn over the icon they hid it).
	const FName Outline = GetOutlineName();
	PaintImage(OutDrawElements, LayerId, AllottedGeometry, !Outline.IsNone() ? Outline : GetPieceName(), 0, 0, Size.X, Size.Y);
	// The icon fills the inside of the 2 css px border; an item's underlay lies under it.
	const int32 Border = PersonalUIMenusData::Css(2.f);
	for (const FSlateBrush* Each : {IconUnder, Icon})
	{
		if (Each)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, PersonalUIPaint::Px(AllottedGeometry, float(Border), float(Border + GetContentOffsetPx()),
				float(Size.X - 2 * Border), float(Size.Y - 2 * Border)), Each, ESlateDrawEffect::None, Each->GetTint(InWidgetStyle));
		}
	}
	// After-merge build 1 (gvbz, 2026-12-01): the protection mark at the icon's bottom left, over the icon and under the count.
	if (bProtected.Get())
	{
		const FIntRect M = MarkRectPx(Size, PersonalUIScale::Step(), GetContentOffsetPx());
		PaintImage(OutDrawElements, LayerId + 2, AllottedGeometry, TEXT("mark_protected"), M.Min.X, M.Min.Y, M.Width(), M.Height());
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 3, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// Right-click menu

bool PersonalUIMenuCheck::AnyCheckable(const TArray<FPersonalUIMenuItem>& Items)
{
	return Items.ContainsByPredicate([](const FPersonalUIMenuItem& I) { return I.bCheckable; });
}

bool PersonalUIMenuCheck::AnyRadio(const TArray<FPersonalUIMenuItem>& Items)
{
	return Items.ContainsByPredicate([](const FPersonalUIMenuItem& I) { return I.bRadio; });
}

float PersonalUIMenuCheck::TextLeftCss(const TArray<FPersonalUIMenuItem>& Items)
{
	if (AnyRadio(Items))
	{
		return RadioLeftCss + RadioCss + RadioGapCss;
	}
	return 8.f + (AnyCheckable(Items) ? CheckCss : 0.f);
}

void SPersonalUIMenuRow::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	Index = InArgs._Index;
	ForceLook = InArgs._ForceLook;
	OnAct = FSimpleDelegate::CreateLambda([Weak = Owner, I = Index] { if (const TSharedPtr<SPersonalUIMenu> Menu = Weak.Pin()) Menu->Pick(I); });
	const TSharedPtr<SPersonalUIMenu> Menu = Owner.Pin();
	const bool bGreen = Menu && Menu->IsGreen();
	const FString Label = Menu && Menu->GetItems().IsValidIndex(Index) ? Menu->GetItems()[Index].Text : FString();
	const int32 Step = PersonalUIScale::Step();
	const int32 H = PersonalUIScale::Px(ESize::MenuRowHeight);
	// The capitals centered on the row as drawn: stone rows below their black line (rows after the first: the palette's
	// border-top, drawn here; the row pieces are baked alone, without it) and inside the menu frame's lines (the first and last
	// rows); green rows on the row their piece covers.
	const PersonalUIFrame::FSpan Inside = InsidePx(bGreen, Index, Menu ? Menu->GetItems().Num() : 1, Step);
	const int32 Top = PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), PersonalUIFonts::Font(PersonalUIFonts::Body()), Step);
	const float Shift = Units(PersonalUISizes::CssPx(1.f, Step));
	TSharedRef<STextBlock> Text = PersonalUIMenusData::Text(FText::FromString(Label), PersonalUIFonts::Body(), TAttribute<FSlateColor>::CreateLambda([this, bGreen]
	{
		// Stage D3: a row not available is drawn in ink-disabled with no hover or held look.
		if (!IsRowEnabled())
		{
			return FSlateColor(PersonalUIText::InkDisabled());
		}
		return FSlateColor(!bGreen && GetRowLook() != EPersonalUIPressLook::Ready ? PersonalUIText::Gold100() : PersonalUIText::Ink());
	}));
	Text->SetRenderTransform(TAttribute<TOptional<FSlateRenderTransform>>::CreateLambda([this, Shift]
	{
		return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(0.f, GetRowLook() == EPersonalUIPressLook::Held ? Shift : 0.f)));
	}));
	ChildSlot
	[
		SNew(SBox)
		.HeightOverride(Units(H))
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		// The text 8 css px in and 28 at the right (the arrow's margin), whichever way the row's list opens (gvbz, 2026-11-27).
		// After-merge build 4b: in a menu with a row switched on and off, after the check mark's room.
		.Padding(Units(PersonalUISizes::CssPx(Menu ? PersonalUIMenuCheck::TextLeftCss(Menu->GetItems()) : 8.f, Step)), Units(Top),
			Units(PersonalUISizes::CssPx(28.f, Step)), 0.f)
		[
			Text
		]
	];
}

PersonalUIFrame::FSpan SPersonalUIMenuRow::InsidePx(bool bGreen, int32 Row, int32 Rows, int32 Step)
{
	const int32 H = PersonalUISizes::Px(ESize::MenuRowHeight, Step);
	return bGreen ? PersonalUIFrame::DrawnExtent(PieceName(true, EPersonalUIPressLook::Ready), Step, H)
		: PersonalUIFrame::StoneRowInside(TEXT("menu_frame"), Step, PersonalUISizes::CssPx(2.f, Step), H, FMath::Max(1, Rows), Row);
}

bool SPersonalUIMenuRow::HasLine() const
{
	const TSharedPtr<SPersonalUIMenu> Menu = Owner.Pin();
	return Menu && !Menu->IsGreen() && Index > 0;
}

bool SPersonalUIMenuRow::IsRowEnabled() const
{
	const TSharedPtr<SPersonalUIMenu> Menu = Owner.Pin();
	return !Menu || !Menu->GetItems().IsValidIndex(Index) || Menu->GetItems()[Index].bEnabled;
}

FIntPoint SPersonalUIMenuRow::ArrowColumnsFromRightPx(int32 Step)
{
	return PersonalUIMenusData::ArrowFromRightPx(Step);
}

FPersonalUIStyle::FDrawn SPersonalUIMenuRow::ArrowDrawn(int32 RowH)
{
	// Check 78 fixes 2 (gvbz, 2026-12-12): as the drop-down's: the arrow is in the art's stretched middle.
	return FPersonalUIStyle::Get().DrawnWhole(TEXT("menu_arrow"), RowH);
}

bool SPersonalUIMenuRow::OpensLeft() const
{
	const TSharedPtr<SPersonalUIMenu> Menu = Owner.Pin();
	return HasSub() && Menu && Menu->SubOpensLeft(Index);
}

bool SPersonalUIMenuRow::HasSub() const
{
	const TSharedPtr<SPersonalUIMenu> Menu = Owner.Pin();
	return Menu && Menu->GetItems().IsValidIndex(Index) && Menu->GetItems()[Index].Sub.Num() > 0;
}

EPersonalUIPressLook SPersonalUIMenuRow::GetRowLook() const
{
	const EPersonalUIPressLook Look = GetLook();
	const TSharedPtr<SPersonalUIMenu> Menu = Owner.Pin();
	if (Look == EPersonalUIPressLook::Ready && Menu && Menu->GetSubIndex() == Index && !ForceLook.IsSet())
	{
		return EPersonalUIPressLook::Hover;
	}
	return Look;
}

FName SPersonalUIMenuRow::PieceName(bool bGreen, EPersonalUIPressLook Look)
{
	return PersonalUIPieceNames::Join(TEXT("menu_"), bGreen ? TEXT("green_") : TEXT(""), TEXT("row_"), PersonalUIMenusData::LookName(Look));
}

FName SPersonalUIMenuRow::GetPieceName() const
{
	const TSharedPtr<SPersonalUIMenu> Menu = Owner.Pin();
	return PieceName(Menu && Menu->IsGreen(), GetRowLook());
}

void SPersonalUIMenuRow::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SPersonalUIPressable::OnMouseEnter(MyGeometry, MouseEvent);
	if (const TSharedPtr<SPersonalUIMenu> Menu = Owner.Pin())
	{
		HasSub() ? Menu->OpenSub(Index) : Menu->CloseSub();
	}
}

int32 SPersonalUIMenuRow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// One line between stone rows: 1 css px of black at the top of every row after the first, the row piece below it.
	const int32 Line = HasLine() ? PersonalUIFrame::RowLinePx(PersonalUIScale::Step()) : 0;
	if (Line > 0)
	{
		PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Size.X, Line, FLinearColor::Black);
	}
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), 0, Line, Size.X, Size.Y - Line);
	// After-merge build 4b: a row that is on: a check mark, MarkCss wide, 8 css px in, on the row's text middle, in the text's color.
	const TSharedPtr<SPersonalUIMenu> Menu = Owner.Pin();
	if (Menu && Menu->GetItems().IsValidIndex(Index) && Menu->GetItems()[Index].bRadio)
	{
		// Inventory sort: the palette's radio in front of the text, RadioCss wide (the piece is baked larger: drawn smaller, its baked
		// room with it), on the row's middle; filled for the chosen row. It moves down with the text while the row is held.
		const int32 Step = PersonalUIScale::Step();
		const FPersonalUIStyle::FDrawn D = FPersonalUIStyle::Get().Drawn(SPersonalUICheck::PieceName(EPersonalUICheckKind::Radio, Menu->GetItems()[Index].bChecked, EPersonalUIPressLook::Ready, IsRowEnabled()));
		const int32 Want = PersonalUISizes::CssPx(PersonalUIMenuCheck::RadioCss, Step);
		const int32 Baked = D.Size.X - 2 * D.Pad;
		if (D.Brush && Baked > 0 && !D.bFallback)
		{
			const float F = float(Want) / float(Baked);
			const float X0 = float(PersonalUISizes::CssPx(PersonalUIMenuCheck::RadioLeftCss, Step));
			const float Y0 = float(Line) + float(Size.Y - Line - Want) / 2.f + (GetRowLook() == EPersonalUIPressLook::Held ? float(PersonalUISizes::CssPx(1.f, Step)) : 0.f);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, PersonalUIPaint::Px(AllottedGeometry, X0 - float(D.Pad) * F, FMath::RoundToFloat(Y0) - float(D.Pad) * F, float(D.Size.X) * F, float(D.Size.Y) * F), D.Brush);
		}
	}
	else if (Menu && Menu->GetItems().IsValidIndex(Index) && Menu->GetItems()[Index].bChecked)
	{
		const int32 Step = PersonalUIScale::Step();
		const bool bGreen = Menu->IsGreen();
		const FLinearColor Ink = !IsRowEnabled() ? PersonalUIText::InkDisabled()
			: (!bGreen && GetRowLook() != EPersonalUIPressLook::Ready ? PersonalUIText::Gold100() : PersonalUIText::Ink());
		const PersonalUIFrame::FSpan Inside = InsidePx(bGreen, Index, Menu->GetItems().Num(), Step);
		const float U = float(PersonalUISizes::CssPx(PersonalUIMenuCheck::MarkCss, Step)) / 10.f;
		const float X0 = float(PersonalUISizes::CssPx(8.f, Step));
		const float Y0 = float(Inside.Top) + (float(Inside.Height()) - 8.f * U) / 2.f + (GetRowLook() == EPersonalUIPressLook::Held ? float(PersonalUISizes::CssPx(1.f, Step)) : 0.f);
		const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
		// A short stroke down to the bottom, a long one up to the right, in a 10 by 8 box.
		TArray<FVector2D> Points;
		for (const FVector2D& P : {FVector2D(1.f, 4.f), FVector2D(4.f, 7.f), FVector2D(9.5f, 1.f)})
		{
			Points.Add((FVector2D(X0, Y0) + P * U) / Scale);
		}
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(), Points, ESlateDrawEffect::None, Ink, true, FMath::Max(1.f, 2.f * U));
	}
	if (HasSub())
	{
		// The baked submenu arrow (menu_arrow: the arrow alone on a clear ground, in the row's right margin, on the middle of
		// the whole row), at 1:1 over the row. A list that opens to the left gets it mirrored in its own place, so it points
		// left at the row's right end (gvbz, 2026-11-27).
		const FPersonalUIStyle::FDrawn Arrow = ArrowDrawn(Size.Y);
		if (OpensLeft())
		{
			const FIntPoint FromRight = ArrowColumnsFromRightPx(PersonalUIScale::Step());
			// Mirrored on the row it covers W-1-(W-B) to W-1-(W-A); moved back onto W-A to W-B.
			PersonalUIMenusData::PaintMirrored(OutDrawElements, LayerId + 1, AllottedGeometry, Arrow, Size,
				Size.X + 1 - FromRight.X - FromRight.Y);
		}
		else
		{
			const float Pad = float(Arrow.Pad);
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, PersonalUIPaint::Px(AllottedGeometry, -Pad, -Pad, Size.X + 2.f * Pad, Size.Y + 2.f * Pad), Arrow.Brush);
		}
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

SPersonalUIMenu::SPersonalUIMenu()
	: Children(this)
{
}

void SPersonalUIMenu::Construct(const FArguments& InArgs)
{
	bGreen = InArgs._bGreen;
	Items = InArgs._Items;
	RowForceLook = InArgs._ForceLook;
	OnClose = InArgs._OnClose;
	Parent = InArgs._Parent;
	const int32 Step = PersonalUIScale::Step();
	BorderPx = PersonalUISizes::CssPx(2.f, Step);
	PadPx = bGreen ? PersonalUISizes::CssPx(2.f, Step) : 0;
	GapPx = bGreen ? PersonalUISizes::CssPx(2.f, Step) : 0;
	RowPx = PersonalUIScale::Px(ESize::MenuRowHeight);
	MinWidthCss = InArgs._MinWidthCss;
	Size = MeasurePx(Items, bGreen, MinWidthCss, Step);
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		TSharedPtr<SPersonalUIMenuRow> Row;
		SAssignNew(Row, SPersonalUIMenuRow).Owner(SharedThis(this)).Index(I).ForceLook(RowForceLook);
		Rows.Add(Row);
		Children.Add(Row.ToSharedRef());
	}
}

FIntPoint SPersonalUIMenu::MeasurePx(const TArray<FPersonalUIMenuItem>& InItems, bool bInGreen, int32 InMinWidthCss, int32 Step)
{
	const int32 Border = PersonalUISizes::CssPx(2.f, Step);
	const int32 Pad = bInGreen ? PersonalUISizes::CssPx(2.f, Step) : 0;
	const int32 Gap = bInGreen ? PersonalUISizes::CssPx(2.f, Step) : 0;
	const int32 Row = PersonalUISizes::Px(ESize::MenuRowHeight, Step);
	// The content: at least MinWidth, else the longest text with its 8 css px left and 28 right (the arrow's margin).
	int32 Inner = PersonalUISizes::CssPx(float(InMinWidthCss), Step);
	// After-merge build 4b: a menu with a row switched on and off has the check mark's room before every text.
	// Inventory sort: or the radio's room.
	const float Check = PersonalUIMenuCheck::TextLeftCss(InItems) - 8.f;
	for (const FPersonalUIMenuItem& Item : InItems)
	{
		Inner = FMath::Max(Inner, PersonalUIFonts::WidthPx(Item.Text, PersonalUIFonts::Body(), Step) + PersonalUISizes::CssPx(36.f + Check, Step));
	}
	return FIntPoint(Inner + 2 * (Border + Pad), 2 * (Border + Pad) + InItems.Num() * Row + FMath::Max(0, InItems.Num() - 1) * Gap);
}

bool SPersonalUIMenu::SubOpensLeft(int32 Index) const
{
	return RowOpensLeft.IsValidIndex(Index) && RowOpensLeft[Index];
}

int32 SPersonalUIMenu::RowTopPx(int32 Index) const
{
	return BorderPx + PadPx + Index * (RowPx + GapPx);
}

TSharedPtr<SPersonalUIMenu> SPersonalUIMenu::Root()
{
	TSharedPtr<SPersonalUIMenu> Menu = SharedThis(this);
	while (const TSharedPtr<SPersonalUIMenu> Up = Menu->Parent.Pin())
	{
		Menu = Up;
	}
	return Menu;
}

void SPersonalUIMenu::OpenSub(int32 Index)
{
	if (SubIndex == Index || !Items.IsValidIndex(Index) || Items[Index].Sub.Num() == 0)
	{
		return;
	}
	CloseSub();
	SubIndex = Index;
	Sub = SNew(SPersonalUIMenu).bGreen(bGreen).Items(Items[Index].Sub).Parent(SharedThis(this));
	Children.Add(Sub.ToSharedRef());
	Invalidate(EInvalidateWidgetReason::ChildOrder);
}

void SPersonalUIMenu::CloseSub()
{
	if (!Sub)
	{
		return;
	}
	Children.Remove(Sub.ToSharedRef());
	Sub.Reset();
	SubIndex = INDEX_NONE;
	Invalidate(EInvalidateWidgetReason::ChildOrder);
}

void SPersonalUIMenu::Pick(int32 Index)
{
	if (!Items.IsValidIndex(Index))
	{
		return;
	}
	if (Items[Index].Sub.Num() > 0)
	{
		OpenSub(Index);
		return;
	}
	const FSimpleDelegate Picked = Items[Index].OnPicked;
	const TSharedPtr<SPersonalUIMenu> Top = Root();
	Picked.ExecuteIfBound();
	if (Top)
	{
		Top->OnClose.ExecuteIfBound();
	}
}

bool SPersonalUIMenu::IsOverSelf(FVector2D Absolute) const
{
	return MenuAbsolute.ContainsPoint(Absolute) || (Sub && Sub->IsOverSelf(Absolute));
}

void SPersonalUIMenu::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	using PersonalUIMenusData::ChildPx;
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const TSharedRef<SPersonalUIMenuRow> Row = Rows[I].ToSharedRef();
		if (ArrangedChildren.Accepts(Row->GetVisibility()))
		{
			ArrangedChildren.AddWidget(FArrangedWidget(Row, ChildPx(AllottedGeometry, float(BorderPx + PadPx), float(RowTopPx(I)), float(Size.X - 2 * (BorderPx + PadPx)), float(RowPx))));
		}
	}
	// The menu's place on the desktop, as the screen it is kept on: arranging happens in the window's space when painting.
	const FVector2D At = PersonalUIDesktopSpace::Origin(*this, AllottedGeometry);
	const FIntPoint AtPx(FMath::RoundToInt(At.X), FMath::RoundToInt(At.Y));
	// Stage D5 1d: where each row's list opens (its arrow points that way), also before it is open: its size is measured.
	RowOpensLeft.SetNum(Items.Num());
	const FSlateRect Screen = ScreenBounds();
	for (int32 I = 0; I < Items.Num(); ++I)
	{
		RowOpensLeft[I] = false;
		if (Items[I].Sub.Num() > 0)
		{
			const FIntPoint SubSize = Sub && SubIndex == I ? Sub->SizePx() : MeasurePx(Items[I].Sub, bGreen, 150, PersonalUIScale::Step());
			RowOpensLeft[I] = SubPlacePx(AtPx, Size, SubSize, RowTopPx(I) - BorderPx - PadPx, Screen, bPlacedLeft).X < 0;
		}
	}
	if (Sub && ArrangedChildren.Accepts(Sub->GetVisibility()))
	{
		// To the right, its first row level with the row that opened it; stage D5 1c: kept on screen (to the left with no room).
		const FIntPoint SubSize = Sub->SizePx();
		SubPlace = SubPlacePx(AtPx, Size, SubSize, RowTopPx(SubIndex) - BorderPx - PadPx, Screen, bPlacedLeft);
		Sub->bPlacedLeft = SubPlace.X < 0;
		ArrangedChildren.AddWidget(FArrangedWidget(Sub.ToSharedRef(), ChildPx(AllottedGeometry, float(SubPlace.X), float(SubPlace.Y), float(SubSize.X), float(SubSize.Y))));
	}
}

namespace PersonalUIMenusData
{
	TOptional<FSlateRect>& ScreenForTests()
	{
		static TOptional<FSlateRect> S;
		return S;
	}
}

FIntPoint SPersonalUIMenu::SubPlacePx(FIntPoint MenuAt, FIntPoint MenuSize, FIntPoint SubSize, int32 SubTop, const FSlateRect& Screen, bool bPreferLeft)
{
	const int32 Left = FMath::CeilToInt(Screen.Left), Top = FMath::CeilToInt(Screen.Top);
	const int32 Right = FMath::FloorToInt(Screen.Right), Bottom = FMath::FloorToInt(Screen.Bottom);
	const bool bRightFits = MenuAt.X + MenuSize.X + SubSize.X <= Right;
	const bool bLeftFits = MenuAt.X - SubSize.X >= Left;
	// To the right; with no room there, to the left of the menu when it fits there. A menu that went left keeps going left.
	const bool bLeft = bPreferLeft ? (bLeftFits || !bRightFits) : (!bRightFits && bLeftFits);
	FIntPoint Pos(bLeft ? -SubSize.X : MenuSize.X, SubTop);
	// Then inside the screen (a screen narrower or lower than the submenu: its left or top edge shows).
	Pos.X = FMath::Max(Left - MenuAt.X, FMath::Min(Pos.X, Right - SubSize.X - MenuAt.X));
	Pos.Y = FMath::Max(Top - MenuAt.Y, FMath::Min(Pos.Y, Bottom - SubSize.Y - MenuAt.Y));
	return Pos;
}

FSlateRect SPersonalUIMenu::ScreenBounds() const
{
	if (PersonalUIMenusData::ScreenForTests().IsSet())
	{
		return PersonalUIMenusData::ScreenForTests().GetValue();
	}
	if (FSlateApplication::IsInitialized())
	{
		if (!ScreenWindow.IsValid())
		{
			ScreenWindow = FSlateApplication::Get().FindWidgetWindow(ConstCastSharedRef<SWidget>(AsShared()));
		}
		if (const TSharedPtr<SWindow> Window = ScreenWindow.Pin(); Window && !Window->IsVirtualWindow())
		{
			return Window->GetClientRectInScreen();
		}
	}
	return FSlateRect(-1e7f, -1e7f, 1e7f, 1e7f);
}

void SPersonalUIMenu::SetScreenForTests(TOptional<FSlateRect> Screen)
{
	PersonalUIMenusData::ScreenForTests() = Screen;
}

FVector2D SPersonalUIMenu::ComputeDesiredSize(float) const
{
	return FVector2D(Units(Size.X), Units(Size.Y));
}

int32 SPersonalUIMenu::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// In desktop space, as the presses it is compared with (painting is in the window's space).
	MenuAbsolute = PersonalUIDesktopSpace::Rect(Args, AllottedGeometry);
	const FIntPoint Px = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, bGreen ? TEXT("menu_green_frame") : TEXT("menu_frame"), 0, 0, Px.X, Px.Y);
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	int32 Layer = LayerId + 1;
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FArrangedWidget& Child = Arranged[I];
		// The submenu over the rows (and over anything beside the menu: the menu is painted over the window).
		const FSlateRect Cull = Child.Widget == Sub ? FSlateRect(-1e7f, -1e7f, 1e7f, 1e7f) : MyCullingRect;
		Layer = FMath::Max(Layer, Child.Widget->Paint(Args.WithNewParent(this), Child.Geometry, Cull, OutDrawElements, Child.Widget == Sub ? Layer + 10 : LayerId + 1, InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
	}
	return Layer;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Tooltip

void SPersonalUITooltip::Construct(const FArguments& InArgs)
{
	SetVisibility(InArgs._Visibility);
	bAtPointer = InArgs._bAtPointer;
	const int32 Step = PersonalUIScale::Step();
	const int32 Border = PersonalUISizes::CssPx(2.f, Step);
	using namespace PersonalUIFonts;
	auto Line = [Step](const FText& InText, const FSpec& Spec, FLinearColor Color, bool bShadow)
	{
		const int32 H = LineHeightPx(Spec, Step);
		TSharedRef<STextBlock> T = SNew(STextBlock).Text(InText).Font(Font(Spec)).ColorAndOpacity(FSlateColor(Color));
		if (bShadow)
		{
			T->SetShadowOffset(FVector2D(0.f, 1.f));
			T->SetShadowColorAndOpacity(FLinearColor::Black);
		}
		return SNew(SBox).HeightOverride(Units(H)).VAlign(VAlign_Top).Padding(0.f, Units(LineTopPx(H, Spec, Step)), 0.f, 0.f)[T];
	};
	// Fixes before the merge (gvbz, 2026-12-01): one tooltip for every hover tooltip. The reference is the pack window's item tooltip
	// (the one-line form): the tooltip lines' text (13/19), 3 css px above and below and 9 at the sides inside the frame, and a frame
	// that wraps the text. A tooltip with only a title is that one-line tooltip (the vendor's, trade's, salvage's and loot's items and
	// the Shortcut Menu's head buttons were a 16 px gold title in a box 250 css px wide).
	if (InArgs._bOneLine || InArgs._Lines.Num() == 0)
	{
		// A short plate as wide as its text: 3 css px above and below, 9 at the sides.
		// Stage D3 1b: sized and placed from the text as Slate draws it at this step (the palette's CSS width came out a few pixels
		// narrower than Slate's layout, and the text block clipped the last letter), with the 9 css px from the plate's inside to
		// the ink on both sides (a letter's ink can reach past its advance, as an f's hook, or start before the pen, as a J).
		const int32 Pad = PersonalUISizes::CssPx(9.f, Step);
		// Stage E1: a stat's description can have several lines or be longer than the plate's widest (320 css px): each line is
		// wrapped there by words and the plate is as wide as its widest line. One short line is laid out as before.
		const TArray<FString> TipLines = PersonalUIMenusData::WrapTipLines(InArgs._Title.ToString(), PersonalUISizes::CssPx(320.f, Step) - 2 * Pad, Step);
		if (TipLines.Num() > 1)
		{
			int32 Shift = 0, Box = 0;
			TArray<PersonalUIText::FInk> Inks;
			for (const FString& Each : TipLines)
			{
				Inks.Add(PersonalUIText::DrawnInk(Each, Font(Small()), Step));
				Shift = FMath::Max(Shift, -Inks.Last().Left);
			}
			for (const PersonalUIText::FInk& Each : Inks)
			{
				Box = FMath::Max(Box, FMath::Max(Each.Advance, Each.Right) + Shift);
			}
			Box = FMath::Min(Box, PersonalUISizes::CssPx(320.f, Step) - 2 * Pad);
			const TSharedRef<SVerticalBox> Lines = SNew(SVerticalBox);
			for (const FString& Each : TipLines)
			{
				Lines->AddSlot().AutoHeight()[Line(FText::FromString(Each), Small(), PersonalUIText::Ink(), false)];
			}
			const float Vertical = Units(Border + PersonalUISizes::CssPx(3.f, Step));
			ChildSlot
			[
				SNew(SBox)
				.Padding(Units(Border + FMath::Max(0, Pad - Shift)), Vertical, Units(Border + Pad), Vertical)
				[
					SNew(SBox).WidthOverride(Units(Box)).Padding(Units(Shift), 0.f, 0.f, 0.f)[Lines]
				]
			];
			return;
		}
		const PersonalUIText::FInk Ink = PersonalUIText::DrawnInk(InArgs._Title.ToString(), Font(Small()), Step);
		const int32 Shift = FMath::Max(0, -Ink.Left);
		const int32 Box = FMath::Min(FMath::Max(Ink.Advance, Ink.Right) + Shift, PersonalUISizes::CssPx(320.f, Step) - 2 * Pad);
		// Interface Scale fixes (gvbz, 2026-12-11): the same room left and right at every step, to the ink that shows: the 9 css px to the glyphs'
		// bitmaps, and what those have of columns that do not show shared out evenly (the plate a pixel narrower when they are an odd number).
		const PersonalUIText::FInk Seen = PersonalUIText::VisibleInk(InArgs._Title.ToString(), Font(Small()), Step);
		const int32 Side = (2 * Pad + (Ink.Right - Ink.Left) - (Seen.Right - Seen.Left)) / 2;
		const int32 PadLeft = FMath::Max(0, Side - (Shift + Seen.Left));
		const int32 PadRight = FMath::Max(0, Side - (Box - Shift - Seen.Right));
		const float Vertical = Units(Border + PersonalUISizes::CssPx(3.f, Step));
		ChildSlot
		[
			SNew(SBox)
			.Padding(Units(Border + PadLeft), Vertical, Units(Border + PadRight), Vertical)
			[
				SNew(SBox).WidthOverride(Units(Box)).Padding(Units(Shift), 0.f, 0.f, 0.f)[Line(InArgs._Title, Small(), PersonalUIText::Ink(), false)]
			]
		];
		return;
	}
	// A title with lines: the lines and their content as before, every line in the tooltip lines' size (the title too; its face, bold,
	// and its gold are left as they were), the one-line tooltip's padding, and the frame wrapped to the widest line (no width of its own).
	const int32 Pad = PersonalUISizes::CssPx(9.f, Step);
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight()[Line(InArgs._Title, TipTitle(), PersonalUIText::Gold100(), false)];
	const int32 Margin = PersonalUIScale::Px(ESize::Space2);
	for (const FPersonalUITipLine& L : InArgs._Lines)
	{
		if (L.IsHairline())
		{
			Box->AddSlot().AutoHeight().Padding(0.f, Units(Margin))[SNew(SPersonalUIHairline)];
			continue;
		}
		// A value at the right keeps clear of its label by the side padding.
		const float Between = L.Label.IsEmpty() || L.Value.IsEmpty() ? 0.f : Units(Pad);
		Box->AddSlot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)[Line(FText::FromString(L.Label), Small(), PersonalUIText::Ink(), false)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(Between, 0.f, 0.f, 0.f)[Line(FText::FromString(L.Value), Small(), PersonalUIText::Ink(), false)]
		];
	}
	ChildSlot
	[
		SNew(SBox)
		.Padding(Units(Border + Pad), Units(Border + PersonalUISizes::CssPx(3.f, Step)))
		[
			Box
		]
	];
}

int32 SPersonalUITooltip::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!IsDrawn())
	{
		return LayerId;
	}
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("tooltip"), 0, 0, Size.X, Size.Y);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

bool SPersonalUITooltip::IsDrawn() const
{
	return bAtPointer || !PersonalUITooltips::IsHoverHidden();
}

namespace PersonalUITooltips
{
	namespace
	{
		bool& HoverHidden()
		{
			static bool bHidden = false;
			return bHidden;
		}
	}

	void SetHoverHidden(bool bHidden)
	{
		HoverHidden() = bHidden;
	}

	bool IsHoverHidden()
	{
		return HoverHidden();
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Rules and headings

void SPersonalUIRule::Construct(const FArguments& InArgs)
{
	bGem = InArgs._bGem;
	WidthPx = PersonalUIMenusData::Css(float(InArgs._WidthCss));
}

FVector2D SPersonalUIRule::ComputeDesiredSize(float) const
{
	return FVector2D(Units(WidthPx), Units(PersonalUIMenusData::Css(6.f)));
}

int32 SPersonalUIRule::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBoxArtHigh(OutDrawElements, LayerId, AllottedGeometry, TEXT("rule"), 0, 0, Size.X, Size.Y);
	if (bGem)
	{
		// The gem's box (its texture less the pad) centered on the rule.
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		const int32 Pad = Style.PadPx(TEXT("rule_gem"));
		const FIntPoint G = Style.SizePx(TEXT("rule_gem")) - FIntPoint(2 * Pad, 2 * Pad);
		PersonalUIControlsData::PaintImage(OutDrawElements, LayerId + 1, AllottedGeometry, TEXT("rule_gem"), (Size.X - G.X) / 2, (Size.Y - G.Y) / 2, G.X, G.Y);
	}
	return LayerId + 1;
}

void SPersonalUIHairline::Construct(const FArguments& InArgs)
{
	WidthPx = InArgs._WidthCss > 0 ? PersonalUIMenusData::Css(float(InArgs._WidthCss)) : 0;
}

FVector2D SPersonalUIHairline::ComputeDesiredSize(float) const
{
	return FVector2D(Units(WidthPx), Units(PersonalUIMenusData::Css(2.f)));
}

int32 SPersonalUIHairline::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("hairline"), 0, 0, Size.X, Size.Y);
	return LayerId;
}

void SPersonalUIRightClickBox::Construct(const FArguments& InArgs)
{
	OnRightClicked = InArgs._OnRightClicked;
	SetVisibility(EVisibility::Visible);
	ChildSlot[InArgs._Content.Widget];
}

FReply SPersonalUIRightClickBox::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && OnRightClicked.IsBound())
	{
		bRightDown = true;
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FReply SPersonalUIRightClickBox::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && bRightDown)
	{
		bRightDown = false;
		if (MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
		{
			OnRightClicked.ExecuteIfBound(MouseEvent.GetScreenSpacePosition());
		}
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SPersonalUIRightClickBox::RightClickForTests()
{
	OnRightClicked.ExecuteIfBound(FVector2D(GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f))));
}

void SPersonalUIGemRightClick::Construct(const FArguments& InArgs)
{
	OnRightClicked = InArgs._OnRightClicked;
	SetVisibility(EVisibility::Visible);
	ChildSlot[InArgs._Content.Widget];
}

FReply SPersonalUIGemRightClick::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && OnRightClicked.IsBound())
	{
		bRightDown = true;
		return FReply::Handled().CaptureMouse(SharedThis(this));
	}
	return FReply::Unhandled();
}

FReply SPersonalUIGemRightClick::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && bRightDown)
	{
		bRightDown = false;
		if (MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
		{
			OnRightClicked.ExecuteIfBound(MouseEvent.GetScreenSpacePosition());
		}
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Unhandled();
}

void SPersonalUIGemRightClick::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bRightDown = false;
}

void SPersonalUIGemRightClick::RightClickForTests()
{
	OnRightClicked.ExecuteIfBound(FVector2D(GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f))));
}

SPersonalUIHeading::SPersonalUIHeading()
	: Children(this)
{
}

void SPersonalUIHeading::Construct(const FArguments& InArgs)
{
	const int32 Step = PersonalUIScale::Step();
	const PersonalUIFonts::FSpec Spec = PersonalUIFonts::Section();
	Size = FIntPoint(PersonalUISizes::CssPx(float(InArgs._WidthCss), Step), PersonalUIFonts::LineHeightPx(Spec, Step));
	// The marker (7 css px), space-3, the name, space-3, the line.
	const int32 Gap = PersonalUIScale::Px(ESize::Space3);
	NameLeftPx = PersonalUISizes::CssPx(7.f, Step) + Gap;
	bNameWidget = InArgs._NameWidget.IsValid();
	LinePx = Size.Y;
	if (bNameWidget)
	{
		// Stage D4: Rename Pack's field is 24 css px high: the heading is as high, its line and gems on its middle.
		Size.Y = FMath::Max(Size.Y, PersonalUISizes::CssPx(24.f, Step));
	}
	NameWidthPx = bNameWidget ? PersonalUISizes::CssPx(float(InArgs._NameWidthCss), Step) : PersonalUIFonts::WidthPx(InArgs._Text.ToString(), Spec, Step);
	LineLeftPx = NameLeftPx + NameWidthPx + Gap;
	if (bNameWidget)
	{
		Name = InArgs._NameWidget;
	}
	else
	{
		Name = SNew(SBox).VAlign(VAlign_Top).Padding(0.f, Units(PersonalUIFonts::LineTopPx(Size.Y, Spec, Step)), 0.f, 0.f)
			[
				PersonalUIMenusData::Text(InArgs._Text, Spec, FSlateColor(PersonalUIText::Gold100()))
			];
		if (InArgs._OnNameRightClicked.IsBound())
		{
			Name = SNew(SPersonalUIRightClickBox).OnRightClicked(InArgs._OnNameRightClicked)[Name.ToSharedRef()];
		}
	}
	Children.Add(Name.ToSharedRef());
	// Gems from the right: 14 css px of line after the last (or, inset, the tail), 10 between them.
	const int32 GemPx = PersonalUIScale::Px(ESize::GemSmall);
	const bool bInset = InArgs._TailCss >= 0 && InArgs._Gems.Num() > 0;
	TailLeftPx = bInset ? Size.X - PersonalUISizes::CssPx(float(InArgs._TailCss), Step) : 0;
	int32 Right = bInset ? TailLeftPx : Size.X - PersonalUISizes::CssPx(14.f, Step);
	TArray<int32> Lefts;
	for (int32 I = InArgs._Gems.Num() - 1; I >= 0; --I)
	{
		Lefts.Insert(Right - GemPx, 0);
		Right -= GemPx + PersonalUISizes::CssPx(10.f, Step);
	}
	GemLeftPx = Lefts;
	for (const FPersonalUIHeadingGem& Gem : InArgs._Gems)
	{
		TSharedPtr<SPersonalUIGem> G;
		// Inventory sort: a gem with OnClicked is a one-action gem; the others are toggles as before.
		SAssignNew(G, SPersonalUIGem).Symbol(Gem.Symbol).bSmall(true).bToggle(!Gem.OnClicked.IsBound())
			.bOn(Gem.On.IsSet() ? Gem.On : TAttribute<bool>(Gem.bOn)).OnToggled(Gem.OnToggled).OnClicked(Gem.OnClicked).ForceLook(InArgs._ForceLook)
			.IsEnabled(Gem.Enabled.IsSet() ? Gem.Enabled : TAttribute<bool>(InArgs._bGemsEnabled));
		GemWidgets.Add(G);
		// Inventory sort: a gem that takes a right click sits in the piece that takes it.
		TSharedPtr<SPersonalUIGemRightClick> Click;
		if (Gem.OnRightClicked.IsBound())
		{
			SAssignNew(Click, SPersonalUIGemRightClick).OnRightClicked(Gem.OnRightClicked)[G.ToSharedRef()];
		}
		GemRightClicks.Add(Click);
		const TSharedRef<SWidget> Piece = Click ? StaticCastSharedRef<SWidget>(Click.ToSharedRef()) : StaticCastSharedRef<SWidget>(G.ToSharedRef());
		GemPieces.Add(Piece);
		Children.Add(Piece);
	}
}

void SPersonalUIHeading::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	using PersonalUIMenusData::ChildPx;
	if (ArrangedChildren.Accepts(Name->GetVisibility()))
	{
		ArrangedChildren.AddWidget(FArrangedWidget(Name.ToSharedRef(), ChildPx(AllottedGeometry, float(NameLeftPx), 0.f, float(NameWidthPx + (bNameWidget ? 0 : PersonalUIMenusData::Css(4.f))), float(Size.Y))));
	}
	const int32 GemPx = PersonalUIScale::Px(ESize::GemSmall);
	for (int32 I = 0; I < GemWidgets.Num(); ++I)
	{
		if (ArrangedChildren.Accepts(GemPieces[I]->GetVisibility()))
		{
			ArrangedChildren.AddWidget(FArrangedWidget(GemPieces[I].ToSharedRef(), ChildPx(AllottedGeometry, float(GemLeftPx[I]), float((Size.Y - GemPx) / 2), float(GemPx), float(GemPx))));
		}
	}
}

FVector2D SPersonalUIHeading::ComputeDesiredSize(float) const
{
	return FVector2D(Units(Size.X), Units(Size.Y));
}

int32 SPersonalUIHeading::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const FIntPoint Px = PersonalUIPaint::SizePx(AllottedGeometry);
	// The marker on the line's band (stage D4: a taller heading, with Rename Pack's field, keeps it on its middle).
	const int32 Band = LinePx > 0 ? FMath::Min(LinePx, Px.Y) : Px.Y;
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId, AllottedGeometry, TEXT("heading_marker"), 0, (Px.Y - Band) / 2, PersonalUIMenusData::Css(7.f), Band);
	const int32 Line = PersonalUIMenusData::Css(2.f);
	const int32 Y = (Px.Y - Line) / 2;
	if (GemWidgets.Num() && TailLeftPx > 0)
	{
		// Inset gems: the plain line under them to the last gem's end, then the tail that fades out to the heading's end.
		PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("hairline"), LineLeftPx, Y, TailLeftPx - LineLeftPx, Line);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, float(TailLeftPx), float(Y), float(Px.X - TailLeftPx), float(Line)), Style.GetBrush(TEXT("heading_line")));
	}
	else if (GemWidgets.Num())
	{
		// Under the gems the line is the plain hairline, to the end.
		PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("hairline"), LineLeftPx, Y, Px.X - LineLeftPx, Line);
	}
	else
	{
		// The line that fades out, stretched over the room left.
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, float(LineLeftPx), float(Y), float(Px.X - LineLeftPx), float(Line)), Style.GetBrush(TEXT("heading_line")));
	}
	return SPanel::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}
