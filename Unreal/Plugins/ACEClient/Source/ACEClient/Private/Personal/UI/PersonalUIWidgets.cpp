#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUIPieceNames.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Brushes/SlateColorBrush.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Layout/WidgetPath.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/StyleDefaults.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUISizes::ESize;
using PersonalUISizes::EText;

namespace PersonalUIPaint
{
FPaintGeometry Px(const FGeometry& Geometry, float X, float Y, float W, float H)
{
	const float Scale = Geometry.Scale > KINDA_SMALL_NUMBER ? Geometry.Scale : 1.f;
	return Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(1.f / Scale, FVector2f(X, Y) / Scale));
}

FIntPoint SizePx(const FGeometry& Geometry)
{
	const FVector2f Size = FVector2f(Geometry.GetLocalSize()) * Geometry.Scale;
	return FIntPoint(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y));
}

FLinearColor ThinLine()
{
	return FLinearColor(FColor(0x90, 0x78, 0x54));
}
}

namespace PersonalUIHit
{
TSharedRef<SWidget> Blocker(const TSharedRef<SWidget>& Content)
{
	return SNew(SBorder)
		.Tag(BlockerTag)
		.Visibility(EVisibility::Visible)
		.BorderImage(FStyleDefaults::GetNoBrush())
		.Padding(0.f)
		[
			Content
		];
}

bool IsOverPiece(const FWidgetPath& Path)
{
	for (int32 I = 0; I < Path.Widgets.Num(); ++I)
	{
		const SWidget& Widget = *Path.Widgets[I].Widget;
		if (Widget.GetTag() == BlockerTag && Widget.GetVisibility() == EVisibility::Visible)
		{
			return true;
		}
	}
	return false;
}

bool IsCursorOverPiece(FVector2D Absolute)
{
	if (!FSlateApplication::IsInitialized())
	{
		return false;
	}
	FSlateApplication& Slate = FSlateApplication::Get();
	return IsOverPiece(Slate.LocateWindowUnderMouse(Absolute, Slate.GetInteractiveTopLevelWindows(), false));
}
}

namespace
{
	const FSlateBrush* White()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	/** Draws a piece's brush over a rectangle in pixels grown by the piece's pad. */
	void PaintPiece(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 W, int32 H)
	{
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		const float Pad = float(Style.PadPx(Piece));
		FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, X - Pad, Y - Pad, W + 2.f * Pad, H + 2.f * Pad), Style.GetBrush(Piece));
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Button

FName SPersonalUIButton::BrushName(EPersonalUIButtonColor Color, bool bLow, EPersonalUIButtonState State)
{
	using S = EPersonalUIButtonState;
	switch (Color)
	{
	case EPersonalUIButtonColor::Grey:
		// Black while clicked and while disabled or waiting. The bake has no low-profile disabled face: the low clicked one.
		if (bLow)
		{
			return State == S::Hover ? TEXT("button_grey_low_hover") : State == S::Ready ? TEXT("button_grey_low") : TEXT("button_grey_low_pressed");
		}
		return State == S::Hover ? TEXT("button_grey_hover") : State == S::Pressed ? TEXT("button_grey_pressed")
			: State == S::Ready ? TEXT("button_grey") : TEXT("button_grey_disabled");
	case EPersonalUIButtonColor::Menu:
		// No low-profile or disabled menu button in the bake: the standard face, and pressed for not available.
		return State == S::Hover ? TEXT("button_menu_hover") : State == S::Ready ? TEXT("button_menu") : TEXT("button_menu_pressed");
	default:
		if (bLow)
		{
			return State == S::Hover ? TEXT("button_red_low_hover") : State == S::Ready ? TEXT("button_red_low") : TEXT("button_red_low_pressed");
		}
		return State == S::Hover ? TEXT("button_red_hover") : State == S::Pressed ? TEXT("button_red_pressed")
			: State == S::Ready ? TEXT("button_red") : TEXT("button_red_disabled");
	}
}

PersonalUIFrame::FSpan SPersonalUIButton::InsidePx(EPersonalUIButtonColor InColor, bool bInLow, int32 InStep)
{
	// The frame: 3 css px, low-profile 2.
	return PersonalUIFrame::FramedInside(BrushName(InColor, bInLow, EPersonalUIButtonState::Ready), InStep, PersonalUISizes::Px(ESize::ButtonHeight, InStep),
		32.f, bInLow ? 2.f : 3.f);
}

int32 SPersonalUIButton::WidthPx(const FText& InText, bool bInLow)
{
	const int32 Step = PersonalUIScale::Step();
	const int32 Frame = PersonalUISizes::Px(bInLow ? ESize::ButtonFrameLow : ESize::ButtonFrame, Step);
	float TextPx = InText.ToString().Len() * 8.f * Step / 100.f; // Estimate when no renderer can measure.
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		TextPx = float(Measure->Measure(InText, FPersonalUIStyle::Get().Font(EText::Button), Step / 100.f).X);
	}
	const int32 Content = FMath::CeilToInt(TextPx - 0.01f) + 2 * (PersonalUISizes::Px(ESize::ButtonPadding, Step) + Frame);
	return FMath::Max(PersonalUISizes::Px(ESize::ButtonMinWidth, Step), Content);
}

int32 SPersonalUIButton::CssWidthPx(const FText& InText, bool bInLow)
{
	const int32 Step = PersonalUIScale::Step();
	const float Frame = (bInLow ? 2.f : 3.f) * Step / 100.f;
	// The palette's button: 16 css px of side padding inside its frame (3 css px, low-profile 2), all fractional as CSS keeps them.
	const float Padding = 16.f * Step / 100.f;
	const float Text = PersonalUIText::CssWidth(InText.ToString(), FPersonalUIStyle::Get().Font(EText::Button), Step);
	return FMath::Max(PersonalUISizes::Px(ESize::ButtonMinWidth, Step), FMath::RoundToInt(Text + 2.f * (Padding + Frame)));
}

void SPersonalUIButton::Construct(const FArguments& InArgs)
{
	Text = InArgs._Text;
	Color = InArgs._Color;
	bLow = InArgs._bLow;
	bWaiting = InArgs._bWaiting;
	ForceState = InArgs._ForceState;
	OnAct = InArgs._OnClicked;
	Width = InArgs._FixedWidthPx > 0 ? InArgs._FixedWidthPx : InArgs._bCssWidth ? CssWidthPx(Text, bLow) : WidthPx(Text, bLow);
	const int32 Step = PersonalUIScale::Step();
	// Held moves the label down 1 css px, as on every control.
	const int32 Shift = PersonalUISizes::CssPx(1.f, Step);
	// The label's capitals centered inside the frame as the bake draws it.
	const PersonalUIFrame::FSpan Inside = InsidePx(Color, bLow, Step);
	const int32 Top = PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), FPersonalUIStyle::Get().Font(EText::Button), Step);
	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(PersonalUIScale::Units(Width))
		.HeightOverride(PersonalUIScale::Units(ESize::ButtonHeight))
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(Text)
			.TextStyle(&FPersonalUIStyle::Get().TextStyle(EText::Button))
			.RenderTransform_Lambda([this, Shift]
			{
				// The label moves down while the button is held.
				return FSlateRenderTransform(FVector2f(0.f, GetState() == EPersonalUIButtonState::Pressed ? PersonalUIScale::Units(Shift) : 0.f));
			})
		]
	];
}

EPersonalUIButtonState SPersonalUIButton::GetState() const
{
	if (ForceState.IsSet())
	{
		return ForceState.GetValue();
	}
	if (!IsEnabled())
	{
		return EPersonalUIButtonState::Disabled;
	}
	if (bWaiting.Get(false))
	{
		return EPersonalUIButtonState::Waiting;
	}
	switch (GetLook())
	{
	case EPersonalUIPressLook::Held:
		return EPersonalUIButtonState::Pressed;
	case EPersonalUIPressLook::Hover:
		return EPersonalUIButtonState::Hover;
	default:
		return EPersonalUIButtonState::Ready;
	}
}

int32 SPersonalUIButton::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PaintPiece(OutDrawElements, LayerId, AllottedGeometry, BrushName(Color, bLow, GetState()), 0, 0, Size.X, Size.Y);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// Window buttons

FName SPersonalUIWindowButton::BrushName(EPersonalUIWindowButton InKind, EPersonalUIPressLook Look, bool bOn)
{
	const TCHAR* Base = InKind == EPersonalUIWindowButton::Close ? TEXT("winbtn_close")
		: InKind == EPersonalUIWindowButton::Pin ? (bOn ? TEXT("winbtn_pin_on") : TEXT("winbtn_pin"))
		: TEXT("winbtn_minimize");
	switch (Look)
	{
	case EPersonalUIPressLook::Hover:
		return PersonalUIPieceNames::Join(Base, TEXT("_hover"));
	case EPersonalUIPressLook::Held:
		return PersonalUIPieceNames::Join(Base, TEXT("_held"));
	default:
		return FName(Base);
	}
}

void SPersonalUIWindowButton::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	bOn = InArgs._bOn;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	const float Size = PersonalUIScale::Units(ESize::WindowButton);
	ChildSlot[SNew(SBox).WidthOverride(Size).HeightOverride(Size)];
}

int32 SPersonalUIWindowButton::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const FName Piece = GetBrushName();
	const FIntPoint Texture = Style.SizePx(Piece);
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	if (Texture.X > 0 && !Style.IsFallback(Piece))
	{
		// The image at 1:1, its baked pad outside the button.
		const int32 Pad = Style.PadPx(Piece);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, float(-Pad), float(-Pad), float(Texture.X), float(Texture.Y)), Style.GetBrush(Piece));
	}
	else
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, 0.f, 0.f, float(Size.X), float(Size.Y)), Style.GetBrush(Piece));
	}
	return LayerId + 1;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Window

PersonalUIFrame::FSpan SPersonalUIWindow::TitleInsidePx(bool bFullFrame, int32 InStep)
{
	const int32 Frame = PersonalUISizes::Px(bFullFrame ? ESize::FrameFull : ESize::FrameThin, InStep);
	const int32 Bar = PersonalUISizes::Px(ESize::TitleBarHeight, InStep);
	// The frame's top is drawn 1:1 on any window taller than its two corners (every real window): a tall one stands in.
	constexpr int32 TallWindow = 4096;
	const float FrameEnd = PersonalUIFrame::FrameInnerTop(bFullFrame ? TEXT("frame_full") : TEXT("frame_thin"), InStep, TallWindow);
	const float LineTop = PersonalUIFrame::FootLineTop(TEXT("titlebar"), InStep, Bar);
	// Without the bakes: the bar's top, and the 2 css px line at its foot.
	return PersonalUIFrame::FSpan{FrameEnd >= 0.f ? FrameEnd - float(Frame) : 0.f, LineTop >= 0.f ? LineTop : Bar - 2.f * InStep / 100.f};
}

float SPersonalUIWindow::BodyFadeTop(int32 InBodyTopPx, int32 InSectionRowPx)
{
	if (InSectionRowPx <= 0 || InBodyTopPx <= 0)
	{
		return RowFadeTop;
	}
	return InBodyTopPx > InSectionRowPx ? RowFadeFoot : RowFadeMid;
}

TArray<TPair<float, float>> SPersonalUIWindow::BodyFade(int32 BodyHeightPx, int32 InStep, float TopAlpha)
{
	// background: linear-gradient(180deg, #000 0, rgba(0,0,0,.78) 58px, transparent 170px, transparent 34%,
	//   rgba(0,0,0,.88) 74%, #000 96%). On a body under 500 css px high the two pixel stops are also multiplied by
	//   (body height / 500 css px), so none lands above the one before it and the fade has no hard edge (the README, 2026-11-25).
	//   A stop placed before the one above it would move down to it (CSS); with the scaling that no longer happens.
	const float H = float(BodyHeightPx);
	const float K = InStep / 100.f;
	const float Short = FMath::Min(1.f, H / (500.f * K));
	// Run 2: the first stop is where the fade over the tab rows ends (1 with no rows).
	TArray<TPair<float, float>> Css = {{0.f, TopAlpha}, {58.f * K * Short, .78f}, {170.f * K * Short, 0.f}, {.34f * H, 0.f}, {.74f * H, .88f}, {.96f * H, 1.f}};
	for (int32 I = 1; I < Css.Num(); ++I)
	{
		Css[I].Key = FMath::Max(Css[I].Key, Css[I - 1].Key);
	}
	auto At = [&Css](float Y)
	{
		if (Y <= Css[0].Key)
		{
			return Css[0].Value;
		}
		for (int32 I = 1; I < Css.Num(); ++I)
		{
			if (Y <= Css[I].Key)
			{
				const float Span = Css[I].Key - Css[I - 1].Key;
				return Span <= 0.f ? Css[I].Value : FMath::Lerp(Css[I - 1].Value, Css[I].Value, (Y - Css[I - 1].Key) / Span);
			}
		}
		return Css.Last().Value;
	};
	TArray<TPair<float, float>> Stops;
	Stops.Add({0.f, At(0.f)});
	for (const TPair<float, float>& Stop : Css)
	{
		if (Stop.Key > 0.f && Stop.Key < H)
		{
			Stops.Add(Stop);
		}
	}
	Stops.Add({H, At(H)});
	return Stops;
}

void SPersonalUIWindow::Construct(const FArguments& InArgs)
{
	Step = PersonalUIScale::Step();
	bFull = InArgs._bFullFrame;
	bTitle = !InArgs._Title.IsEmpty();
	FramePx = PersonalUISizes::Px(bFull ? ESize::FrameFull : ESize::FrameThin, Step);
	TitlePx = bTitle ? PersonalUISizes::Px(ESize::TitleBarHeight, Step) : 0;
	const float F = PersonalUIScale::Units(FramePx);
	using PersonalUIScale::Units;

	bChromeHidden = InArgs._bChromeHidden;
	BodyTopPx = InArgs._BodyTopPx;
	BandLinesPx = InArgs._BandLinesPx;
	bPinnedLine = InArgs._bPinnedLine;
	bMainWindowOpacity = InArgs._bMainWindowOpacity;
	const bool bCanHide = bChromeHidden.IsBound() || bChromeHidden.Get(false);
	// A window that can hide its chrome keeps a blocker on its content of its own: hidden, the chrome takes no clicks. The main
	// menu window's content has its own blockers, and its pinned look has one over its whole area (below).
	TSharedRef<SWidget> Content = bCanHide && !bPinnedLine ? PersonalUIHit::Blocker(InArgs._Content.Widget) : InArgs._Content.Widget;
	Body = Content;
	TSharedRef<SVerticalBox> Column = SNew(SVerticalBox);
	if (bTitle)
	{
		const int32 Pad = PersonalUISizes::Px(ESize::TitleBarPadding, Step);
		const int32 Button = PersonalUISizes::Px(ESize::WindowButton, Step);
		const int32 Gap = PersonalUISizes::Px(ESize::Space2, Step);
		// Centered between the frame and the line under the title: (40 - 2 - 24) / 2 and (40 - 2 - 22) / 2 css px.
		const int32 ButtonTop = PersonalUISizes::CssPx(7.f, Step);
		const int32 TitleTop = PersonalUISizes::CssPx(8.f, Step);
		const int32 TitleHeight = PersonalUISizes::LineHeightPx(EText::Title, Step);
		// The title's capitals centered between the frame and the line under the title, both where their bakes draw them.
		const PersonalUIFrame::FSpan TitleInside = TitleInsidePx(bFull, Step);
		const int32 TitleTextTop = PersonalUITextCenter::TextTopPx(TitleInside.Top, TitleInside.Height(), FPersonalUIStyle::Get().Font(EText::Title), Step);
		const int32 Space = PersonalUISizes::Px(ESize::WindowButtonSpace, Step);
		TSharedRef<SHorizontalBox> Buttons = SNew(SHorizontalBox);
		// Minimize (stage B's look), Pin, Close, from left to right, with a gap between them.
		int32 NumButtons = 0;
		auto AddButton = [&](TSharedPtr<SPersonalUIWindowButton>& Out, EPersonalUIWindowButton Kind, const FSimpleDelegate& OnClicked)
		{
			Buttons->AddSlot().AutoWidth().Padding(NumButtons ? Units(Gap) : 0.f, 0.f, 0.f, 0.f)
				[SAssignNew(Out, SPersonalUIWindowButton).Kind(Kind).bOn(InArgs._bPinned).ForceLook(InArgs._ForceButtonLook).OnClicked(OnClicked)];
			++NumButtons;
		};
		if (InArgs._bMinimize)
		{
			// No action in stage B: the looks only.
			AddButton(MinimizeButton, EPersonalUIWindowButton::Minimize, InArgs._OnMinimize);
		}
		if (InArgs._bPin)
		{
			AddButton(PinButton, EPersonalUIWindowButton::Pin, InArgs._OnPin);
		}
		if (InArgs._bClose)
		{
			AddButton(CloseButton, EPersonalUIWindowButton::Close, InArgs._OnClose);
		}
		// The title's box is the room left of the window buttons (as the palette lays it out). The title line in it places the
		// text centered on the whole title bar, so on the window; a title too long for that moves left just enough to keep
		// the side padding clear of the buttons, and one still too long is cut with an ellipsis.
		const int32 ButtonsW = NumButtons * Button + FMath::Max(0, NumButtons - 1) * Gap;
		const int32 BoxRight = ButtonsW > 0 ? Space + ButtonsW + Gap : Pad;
		const int32 ClearRight = ButtonsW > 0 ? Space + ButtonsW + Pad : Pad;
		Column->AddSlot().AutoHeight().Padding(F, F, F, 0.f)
		[
			SAssignNew(TitleBar, SBox)
			.HeightOverride(Units(TitlePx))
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Top).Padding(Units(Pad), Units(TitleTop), Units(BoxRight), 0.f)
				[
					SAssignNew(TitleBox, SBox)
					.HeightOverride(Units(TitleHeight))
					.Padding(0.f, Units(FMath::Max(0, TitleTextTop - TitleTop)), 0.f, 0.f)
					[
						SNew(SPersonalUITitleLine).BarLeftPx(Pad).BarRightPx(BoxRight).ClearLeftPx(Pad).ClearRightPx(ClearRight)
						.Text(InArgs._Title.ToString()).Font(FPersonalUIStyle::Get().TextStyle(EText::Title).Font)
						[
							SAssignNew(TitleText, STextBlock)
							.Text(InArgs._Title)
							.TextStyle(&FPersonalUIStyle::Get().TextStyle(EText::Title))
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						]
					]
				]
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, Units(ButtonTop), Units(Space), 0.f)
				[
					Buttons
				]
			]
		];
		if (bCanHide)
		{
			// Hidden keeps its room, so the body stays where it is.
			TitleBar->SetVisibility(TAttribute<EVisibility>::CreateLambda([Hidden = bChromeHidden]
			{
				return Hidden.Get(false) ? EVisibility::Hidden : EVisibility::Visible;
			}));
		}
	}
	Column->AddSlot().AutoHeight().Padding(F, bTitle ? 0.f : F, F, F)[Content];

	// The blocker covers the whole window: no world hover or click through it (PersonalUIHit). With the chrome hidden only the
	// content's own blocker takes clicks.
	const TSharedRef<SWidget> Outer = InArgs._InsideWidthPx > 0
		? PersonalUIHit::Blocker(SNew(SBox).WidthOverride(Units(InArgs._InsideWidthPx + 2 * FramePx))[Column])
		: PersonalUIHit::Blocker(Column);
	if (bCanHide)
	{
		Outer->SetVisibility(TAttribute<EVisibility>::CreateLambda([Hidden = bChromeHidden]
		{
			return Hidden.Get(false) ? EVisibility::SelfHitTestInvisible : EVisibility::Visible;
		}));
		// The window itself takes no hit: shown, the blocker covers it whole; hidden, only the content is hit (stage D1: a pinned
		// window took presses over its hidden chrome).
		SetVisibility(EVisibility::SelfHitTestInvisible);
	}
	if (bCanHide && bPinnedLine)
	{
		// Pinned, what the window shows (its line, the ground out to it, the body) takes the hits, so nothing under it is hovered
		// or clicked through it; the room of the hidden rows above it takes none.
		ChildSlot
		[
			SNew(SOverlay)
			+ SOverlay::Slot()
			[
				SNew(SBox)
				.Visibility_Lambda([Hidden = bChromeHidden] { return Hidden.Get(false) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
				.Padding_Lambda([this] { return FMargin(0.f, PersonalUIScale::Units(FMath::Max(0, FramePx + TitlePx + BodyTopPx.Get(0) - PinnedLinePx(Step))), 0.f, 0.f); })
				[
					PersonalUIHit::Blocker(SNullWidget::NullWidget)
				]
			]
			+ SOverlay::Slot()
			[
				Outer
			]
		];
		return;
	}
	ChildSlot[Outer];
}

FLinearColor SPersonalUIWindow::GroundColor()
{
	// Stage E5: the Background Color setting (Umber #19140e by default).
	return PersonalUIInterfaceLook::GroundColor();
}

float SPersonalUIWindow::BackgroundAlpha() const
{
	return bMainWindowOpacity ? PersonalUIInterfaceLook::Alpha(PersonalUIInterfaceLook::EOpacity::MainWindow) : 1.f;
}

int32 SPersonalUIWindow::PaintUnder(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& AllottedGeometry, FIntPoint Size,
	bool bFullFrame, int32 InTitlePx, int32 InStep, int32 InBodyTopPx, float BackgroundAlpha, int32 InSectionRowPx)
{
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	// Stage E5: the background's share (Main Window Opacity); the shadow, the title bar and the frame stay solid. Run 2: it multiplies
	// every layer of the ground the same way from the window's top to its bottom, the tab rows included.
	const float A = FMath::Clamp(BackgroundAlpha, 0.f, 1.f);
	const FLinearColor TileTint(1.f, 1.f, 1.f, A);
	const int32 F = PersonalUISizes::Px(bFullFrame ? ESize::FrameFull : ESize::FrameThin, InStep);
	const int32 InnerW = Size.X - 2 * F, InnerH = Size.Y - 2 * F;
	const int32 RowsTop = F + InTitlePx;
	const int32 BodyY = RowsTop + FMath::Max(0, InBodyTopPx), BodyH = Size.Y - F - BodyY;
	auto Px = [&AllottedGeometry](int32 X, int32 Y, int32 W, int32 H) { return PersonalUIPaint::Px(AllottedGeometry, float(X), float(Y), float(W), float(H)); };
	auto Fade = [&](int32 Layer, int32 Y, int32 H, float From, float To)
	{
		if (H > 0 && InnerW > 0)
		{
			TArray<FSlateGradientStop> Stops;
			Stops.Add(FSlateGradientStop(FVector2D(0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, From * A)));
			Stops.Add(FSlateGradientStop(FVector2D(0.f, float(H)), FLinearColor(0.f, 0.f, 0.f, To * A)));
			FSlateDrawElement::MakeGradient(OutDrawElements, Layer, Px(F, Y, InnerW, H), MoveTemp(Stops), Orient_Horizontal);
		}
	};

	// 1. Shadow, 2. ground, 3. stone and grain from the inside top left, over the whole inside (run 2: the tab rows included).
	PaintPiece(OutDrawElements, LayerId, AllottedGeometry, TEXT("shadow_panel"), 0, 0, Size.X, Size.Y);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, Px(F, F, InnerW, InnerH), White(), ESlateDrawEffect::None, GroundColor().CopyWithNewOpacity(A));
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, Px(F, F, InnerW, InnerH), Style.GetBrush(TEXT("tile_stone")), ESlateDrawEffect::None, TileTint);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, Px(F, F, InnerW, InnerH), Style.GetBrush(TEXT("tile_grain")), ESlateDrawEffect::None, TileTint);
	// 4. The body: clouding, the even black (run 2), then the fade.
	if (BodyH > 0)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, Px(F, BodyY, InnerW, BodyH), Style.GetBrush(TEXT("tile_cloud")), ESlateDrawEffect::None, TileTint);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 4, Px(F, BodyY, InnerW, BodyH), White(), ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, BodyBlack * A));
		TArray<FSlateGradientStop> Stops;
		for (const TPair<float, float>& Stop : BodyFade(BodyH, InStep, BodyFadeTop(InBodyTopPx, InSectionRowPx)))
		{
			Stops.Add(FSlateGradientStop(FVector2D(0.f, Stop.Key), FLinearColor(0.f, 0.f, 0.f, Stop.Value * A)));
		}
		FSlateDrawElement::MakeGradient(OutDrawElements, LayerId + 5, Px(F, BodyY, InnerW, BodyH), MoveTemp(Stops), Orient_Horizontal);
	}
	// Run 2: the fade over the tab rows, from the inside's top (under the title bar, where there is one).
	if (InBodyTopPx > 0 && InSectionRowPx > 0)
	{
		const int32 Section = FMath::Min(InSectionRowPx, InBodyTopPx);
		Fade(LayerId + 5, RowsTop, Section, RowFadeTop, RowFadeMid);
		if (InBodyTopPx > Section)
		{
			Fade(LayerId + 5, RowsTop + Section, InBodyTopPx - Section, RowFadeMid, RowFadeFoot);
		}
	}
	// 5. The title bar.
	if (InTitlePx > 0)
	{
		PaintPiece(OutDrawElements, LayerId + 6, AllottedGeometry, TEXT("titlebar"), F, F, InnerW, InTitlePx);
	}
	return LayerId + 7;
}

void SPersonalUIWindow::PaintFrame(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& AllottedGeometry, FIntPoint Size, bool bFullFrame)
{
	PaintPiece(OutDrawElements, LayerId, AllottedGeometry, bFullFrame ? TEXT("frame_full") : TEXT("frame_thin"), 0, 0, Size.X, Size.Y);
}

int32 SPersonalUIWindow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	TArray<int32> Lines = BandLinesPx.Get(TArray<int32>());
	// Run 2: the section row ends at its line's foot (the first line); the fade over the rows needs it.
	const int32 SectionRow = Lines.Num() ? Lines[0] + PersonalUISizes::Px(ESize::TabLine, Step) : 0;
	if (bChromeHidden.Get(false))
	{
		// Pinned: the content alone, or (the main menu window) in its thin line with the ground out to it. 2026-11-30: the body's fade
		// as when not pinned (its start under the tab rows), so the ground does not change when Quick-show shows the whole window.
		const int32 First = bPinnedLine ? PaintPinned(OutDrawElements, LayerId, AllottedGeometry, Size, bFull, TitlePx, Step, BodyTopPx.Get(0), BackgroundAlpha(), SectionRow) : LayerId;
		return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, First, InWidgetStyle, bParentEnabled);
	}
	const int32 Next = PaintUnder(OutDrawElements, LayerId, AllottedGeometry, Size, bFull, TitlePx, Step, BodyTopPx.Get(0), BackgroundAlpha(), SectionRow);
	const int32 Max = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Next, InWidgetStyle, bParentEnabled);
	// 6. The frame over everything.
	PaintFrame(OutDrawElements, Max + 1, AllottedGeometry, Size, bFull);
	if (Lines.Num())
	{
		for (int32& Y : Lines)
		{
			Y += FramePx + TitlePx;
		}
		PaintBandCaps(OutDrawElements, Max + 2, AllottedGeometry, Size, bFull, Lines, Step);
		return Max + 3;
	}
	return Max + 1;
}

void SPersonalUIWindow::PaintBandCaps(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& AllottedGeometry, FIntPoint Size,
	bool bFullFrame, TConstArrayView<int32> LinesY, int32 InStep)
{
	// .ac-panel .ac-tabs::before: the row's line, 2 css px at each end inside the window's inside edge, over the frame's inner line,
	// under rgba(0,0,0,.213), the darkening the window's edge shading gives the line beside them.
	const int32 F = PersonalUISizes::Px(bFullFrame ? ESize::FrameFull : ESize::FrameThin, InStep);
	const int32 Line = PersonalUISizes::Px(ESize::TabLine, InStep);
	const int32 Cap = PersonalUISizes::CssPx(2.f, InStep);
	const int32 InnerW = Size.X - 2 * F;
	for (const int32 Y : LinesY)
	{
		for (const int32 X : {F, Size.X - F - Cap})
		{
			const FPaintGeometry CapGeometry = PersonalUIPaint::Px(AllottedGeometry, float(X), float(Y), float(Cap), float(Line));
			OutDrawElements.PushClip(FSlateClippingZone(CapGeometry));
			PaintPiece(OutDrawElements, LayerId, AllottedGeometry, TEXT("tab_line"), F, Y, InnerW, Line);
			OutDrawElements.PopClip();
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, CapGeometry, White(), ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, .213f));
		}
	}
}

int32 SPersonalUIWindow::PinnedLinePx(int32 InStep)
{
	return PersonalUISizes::Px(ESize::Outline, InStep);
}

int32 SPersonalUIWindow::PaintPinned(FSlateWindowElementList& OutDrawElements, int32 LayerId, const FGeometry& AllottedGeometry, FIntPoint Size,
	bool bFullFrame, int32 InTitlePx, int32 InStep, int32 InBodyTopPx, float BackgroundAlpha, int32 InSectionRowPx)
{
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	// Stage E5: the background's share (Main Window Opacity, also while pinned); the line stays solid.
	const float A = FMath::Clamp(BackgroundAlpha, 0.f, 1.f);
	const FLinearColor TileTint(1.f, 1.f, 1.f, A);
	const int32 F = PersonalUISizes::Px(bFullFrame ? ESize::FrameFull : ESize::FrameThin, InStep);
	const int32 O = PinnedLinePx(InStep);
	const int32 BodyY = F + InTitlePx + FMath::Max(0, InBodyTopPx), BodyH = Size.Y - F - BodyY;
	// The line's top: the row just above the body. Its left, right and bottom: the window's outermost pixels.
	const int32 Top = BodyY - O;
	auto Px = [&AllottedGeometry](int32 X, int32 Y, int32 W, int32 H) { return PersonalUIPaint::Px(AllottedGeometry, float(X), float(Y), float(W), float(H)); };
	auto Fill = [&](int32 Layer, int32 X, int32 Y, int32 W, int32 H, const FLinearColor& Color)
	{
		if (W > 0 && H > 0)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, Layer, Px(X, Y, W, H), White(), ESlateDrawEffect::None, Color);
		}
	};
	// 1. and 2. box-shadow 0 0 0 1px rgba(0,0,0,.85) outside the window, and the border 1px solid thin-line on its outer pixels.
	// Plan 48: the shared thin border with rounded corners (it was the panel's own corner: dark with 20% line).
	PersonalUIThinBorder::Paint(OutDrawElements, LayerId, AllottedGeometry, FIntRect(-O, Top - O, Size.X + O, Size.Y + O), O, true);
	// 3. Inside the line: the ground, stone and grain. They are where the unpinned window draws them (gvbz, 2026-11-27): tiled from
	//    the window's inside top left (F, F), not from the pinned box, and only cut off at the line. Before, they were tiled from the
	//    pinned box's top left, so they jumped whenever Quick-show (held to move or resize a pinned window) showed the whole window.
	const int32 InW = Size.X - 2 * O, InH = Size.Y - O - BodyY;
	if (InW > 0 && InH > 0)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, Px(O, BodyY, InW, InH), White(), ESlateDrawEffect::None, GroundColor().CopyWithNewOpacity(A));
		OutDrawElements.PushClip(FSlateClippingZone(Px(O, BodyY, InW, InH)));
		for (const TCHAR* Tile : {TEXT("tile_stone"), TEXT("tile_grain")})
		{
			const FSlateBrush* Brush = Style.GetBrush(Tile);
			// Whole tiles left of the inside's left edge, so the tiling still starts at F and reaches the line.
			const int32 TileW = FMath::Max(1, FMath::RoundToInt(Brush->ImageSize.X));
			const int32 Back = FMath::DivideAndRoundUp(FMath::Max(0, F - O), TileW) * TileW;
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, Px(F - Back, F, Size.X - O - (F - Back), Size.Y - O - F), Brush, ESlateDrawEffect::None, TileTint);
		}
		OutDrawElements.PopClip();
	}
	// 4. The body's clouding and fade, out to the line (2026-11-26). Over the body they are where they are when not pinned: the
	//    tile from the body's top left, the fade's stops over the body's height. In the room between the body and the line: at
	//    the left and right the clouding tile continues and each row has the fade of the body's row beside it; under the body
	//    the fade's end, black.
	if (BodyH > 0 && InW > 0 && InH > 0)
	{
		const int32 InnerW = Size.X - 2 * F;
		const int32 Side = FMath::Max(0, F - O);
		const FSlateBrush* Cloud = Style.GetBrush(TEXT("tile_cloud"));
		// The tile's origin stays the body's top left: the box starts a whole number of tiles left of it, cut at the line.
		const int32 TileW = FMath::Max(1, FMath::RoundToInt(Cloud->ImageSize.X));
		const int32 Back = FMath::DivideAndRoundUp(Side, TileW) * TileW;
		OutDrawElements.PushClip(FSlateClippingZone(Px(O, BodyY, InW, BodyH)));
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 3, Px(F - Back, BodyY, Back + InnerW + Side, BodyH), Cloud, ESlateDrawEffect::None, TileTint);
		OutDrawElements.PopClip();
		// Run 2: the even black over the clouding, out to the line (under the body the fade's end is black anyway).
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 4, Px(O, BodyY, InW, InH), White(), ESlateDrawEffect::None, FLinearColor(0.f, 0.f, 0.f, BodyBlack * A));
		TArray<FSlateGradientStop> Stops;
		// 2026-11-30: from the share the body's fade starts at when not pinned (under the tab rows: 90%), not from 100%.
		for (const TPair<float, float>& Stop : BodyFade(BodyH, InStep, BodyFadeTop(InBodyTopPx, InSectionRowPx)))
		{
			Stops.Add(FSlateGradientStop(FVector2D(0.f, Stop.Key), FLinearColor(0.f, 0.f, 0.f, Stop.Value * A)));
		}
		if (InH > BodyH)
		{
			Stops.Add(FSlateGradientStop(FVector2D(0.f, float(InH)), FLinearColor(0.f, 0.f, 0.f, A)));
		}
		FSlateDrawElement::MakeGradient(OutDrawElements, LayerId + 5, Px(O, BodyY, InW, InH), MoveTemp(Stops), Orient_Horizontal);
	}
	return LayerId + 6;
}

FPersonalUITitlePlace SPersonalUIWindow::PlaceTitle(int32 BarW, int32 TextW, int32 LeftPx, int32 RightPx, float MiddlePx)
{
	FPersonalUITitlePlace Place;
	const int32 Room = FMath::Max(0, BarW - LeftPx - RightPx);
	if (TextW > Room)
	{
		Place.X = LeftPx;
		Place.W = Room;
		Place.bCut = true;
		return Place;
	}
	Place.W = FMath::Max(0, TextW);
	// The middle on the bar's middle, left just enough to clear the right, never past the left.
	const float Middle = MiddlePx >= 0.f ? MiddlePx : Place.W / 2.f;
	const int32 Centered = FMath::RoundToInt(BarW / 2.f - Middle);
	Place.X = FMath::Max(LeftPx, FMath::Min(Centered, BarW - RightPx - Place.W));
	return Place;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Title line

void SPersonalUITitleLine::Construct(const FArguments& InArgs)
{
	BarLeftPx = InArgs._BarLeftPx;
	BarRightPx = InArgs._BarRightPx;
	ClearLeftPx = InArgs._ClearLeftPx;
	ClearRightPx = InArgs._ClearRightPx;
	Text = InArgs._Text;
	Font = InArgs._Font;
	ChildSlot[InArgs._Content.Widget];
	SetVisibility(InArgs._Visibility);
}

float SPersonalUITitleLine::GlyphMiddlePx(const FString& InText, const FSlateFontInfo& InFont, float Scale)
{
	FSlateRenderer* Renderer = FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetRenderer() : nullptr;
	if (InText.IsEmpty() || !Renderer)
	{
		return -1.f;
	}
	FCharacterList& Characters = Renderer->GetFontCache()->GetCharacterList(InFont, Scale);
	const FCharacterEntry& First = Characters.GetCharacter(InText[0], InFont.FontFallback);
	const FCharacterEntry& Last = Characters.GetCharacter(InText[InText.Len() - 1], InFont.FontFallback);
	if (!First.Valid || !Last.Valid)
	{
		return -1.f;
	}
	// Letter spacing is added between glyphs only, so the advance ends with the last glyph's own advance.
	const float Advance = float(Renderer->GetFontMeasureService()->Measure(InText, InFont, Scale).X);
	const float InkLeft = First.HorizontalOffset;
	const float InkRight = Advance - (Last.XAdvance - Last.HorizontalOffset - Last.USize);
	return InkRight > InkLeft ? (InkLeft + InkRight) / 2.f : -1.f;
}

void SPersonalUITitleLine::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	const TSharedRef<SWidget>& Child = ChildSlot.GetWidget();
	if (!ArrangedChildren.Accepts(Child->GetVisibility()))
	{
		return;
	}
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const FVector2D Desired = Child->GetDesiredSize();
	const FVector2D Local = AllottedGeometry.GetLocalSize();
	const int32 OwnW = FMath::RoundToInt(Local.X * Scale);
	const int32 TextW = FMath::CeilToInt(Desired.X * Scale - 0.01);
	const FPersonalUITitlePlace Place = SPersonalUIWindow::PlaceTitle(BarLeftPx + OwnW + BarRightPx, TextW, ClearLeftPx, ClearRightPx, GlyphMiddlePx(Text, Font, Scale));
	const int32 X = FMath::Clamp(Place.X - BarLeftPx, 0, OwnW);
	const int32 W = FMath::Clamp(Place.W, 0, OwnW - X);
	ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Child, FVector2D(X / Scale, 0.0), FVector2D(W / Scale, FMath::Min(Desired.Y, Local.Y))));
}

// ---------------------------------------------------------------------------------------------------------------------------
// Snapped centering

void SPersonalUISnapCenter::Construct(const FArguments& InArgs)
{
	ChildSlot[InArgs._Content.Widget];
	SetVisibility(InArgs._Visibility);
}

void SPersonalUISnapCenter::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	const TSharedRef<SWidget>& Child = ChildSlot.GetWidget();
	if (!ArrangedChildren.Accepts(Child->GetVisibility()))
	{
		return;
	}
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const FVector2D Desired = Child->GetDesiredSize();
	const FVector2D Local = AllottedGeometry.GetLocalSize();
	const FVector2D Offset(FMath::FloorToDouble((Local.X - Desired.X) * Scale / 2.0 + 0.01) / Scale,
		FMath::FloorToDouble((Local.Y - Desired.Y) * Scale / 2.0 + 0.01) / Scale);
	ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Child, Offset, Desired));
}
