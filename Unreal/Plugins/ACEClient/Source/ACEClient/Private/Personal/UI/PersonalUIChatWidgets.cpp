// New interface, own chat windows: the chat windows' widgets (PersonalUIChatWidgets.h).
#include "Personal/UI/PersonalUIChatWidgets.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIChatScroll.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIPieceNames.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIChatWidgetsData
{
	int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	const FSlateBrush* White()
	{
		return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	}

	void Fill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& R, const FLinearColor& Color)
	{
		if (R.Width() > 0 && R.Height() > 0)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(R.Min.X), float(R.Min.Y), float(R.Width()), float(R.Height())), White(), ESlateDrawEffect::None, Color);
		}
	}

	/** A child at a rectangle in pixels of its parent. */
	FArrangedWidget Place(const FGeometry& G, const TSharedRef<SWidget>& W, const FIntRect& R)
	{
		const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
		return G.MakeChild(W, FVector2D(R.Min) / Scale, FVector2D(R.Size()) / Scale);
	}

	/** A baked image piece at 1:1, its pad outside the box (as the window buttons are drawn). */
	void PaintPiece(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, FIntPoint Size)
	{
		const FPersonalUIStyle::FDrawn D = FPersonalUIStyle::Get().Drawn(Piece);
		if (D.Size.X > 0 && !D.bFallback)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(-D.Pad), float(-D.Pad), float(D.Size.X), float(D.Size.Y)), D.Brush);
		}
		else if (D.Brush)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), D.Brush);
		}
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Layout

namespace PersonalUIChatWidgets
{
int32 FramePx(int32 Step)
{
	// The standard's thin line with the dark edge outside it, as the pack windows and the Shortcut Menu.
	return PersonalUIShortcutBarsWidgets::FramePx(Step);
}

FLinearColor GroundColor()
{
	return FLinearColor::FromSRGBColor(FColor(11, 10, 9));
}

FLinearColor ArrowColor()
{
	return FLinearColor::FromSRGBColor(FColor(224, 199, 126));
}

FLinearColor LitColor()
{
	return FLinearColor::FromSRGBColor(FColor(0x3C, 0xC8, 0x50));
}

FText TitleOf(int32 Window)
{
	return FText::FromString(FString::Printf(TEXT("Chat Window: %d"), Window));
}

FSlateFontInfo TitleFont()
{
	// The pack window's name (PersonalUIPackWindow.cpp, NameSpec): bold, the names' size, .02em.
	return PersonalUIFonts::Font({true, float(PersonalUISizes::NameCss), float(PersonalUISizes::NameLineCss), 0.02f});
}

FLayoutPx Layout(int32 Step, FIntPoint SizePx, int32 TargetWidthPx, int32 SendWidthPx, bool bBar, int32 Window, bool bInput)
{
	using namespace PersonalUIChatWidgetsData;
	FLayoutPx L;
	const int32 F = FramePx(Step);
	const int32 Gap = Css(2.f, Step);
	const int32 RowH = PersonalUISizes::Px(PersonalUISizes::ESize::ControlHeight, Step);
	const int32 Button = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
	const bool bMain = Window == 0;
	L.Size = SizePx;
	L.Box = FIntRect(F, F, SizePx.X - F, SizePx.Y - F);
	int32 LogTop = L.Box.Min.Y;
	if (!bMain)
	{
		// A chat window's title bar across the top inside the frame, the frame's line under it from frame to frame, Close flush in the
		// top right corner against the frame. The title's capitals are centered on the bar's height.
		const int32 BarH = Css(TitleBarCss, Step);
		const int32 Line = FMath::Max(1, Css(1.f, Step));
		L.TitleBar = FIntRect(L.Box.Min.X, L.Box.Min.Y, L.Box.Max.X, FMath::Min(L.Box.Max.Y, L.Box.Min.Y + BarH));
		L.TitleLine = FIntRect(L.Box.Min.X, L.TitleBar.Max.Y, L.Box.Max.X, FMath::Min(L.Box.Max.Y, L.TitleBar.Max.Y + Line));
		L.Close = FIntRect(L.Box.Max.X - Button, L.Box.Min.Y, L.Box.Max.X, L.Box.Min.Y + Button);
		const int32 TextTop = PersonalUITextCenter::TextTopPx(0.f, float(BarH), TitleFont(), Step, 1.f);
		L.Title = FIntRect(L.TitleBar.Min.X, L.TitleBar.Min.Y + FMath::Max(0, TextTop), L.TitleBar.Max.X, L.TitleBar.Max.Y);
		LogTop = L.TitleLine.Max.Y;
	}
	// The input row: Chat (the main window), the input, Send; 2 css px between them and to the frame. Without it (Hide Chat Window
	// Inputs on a chat window) the log runs down to the frame's line.
	int32 LogBottom = L.Box.Max.Y;
	if (bInput)
	{
		const int32 RowTop = L.Box.Max.Y - Gap - RowH;
		int32 Left = L.Box.Min.X + Gap;
		if (bMain)
		{
			L.Target = FIntRect(Left, RowTop, Left + TargetWidthPx, RowTop + RowH);
			Left = L.Target.Max.X + Gap;
		}
		L.Send = FIntRect(L.Box.Max.X - Gap - SendWidthPx, RowTop, L.Box.Max.X - Gap, RowTop + RowH);
		L.Input = FIntRect(Left, RowTop, FMath::Max(Left, L.Send.Min.X - Gap), RowTop + RowH);
		LogBottom = RowTop - Gap;
	}
	// The log between them.
	L.Log = FIntRect(L.Box.Min.X, LogTop, L.Box.Max.X, FMath::Max(LogTop, LogBottom));
	int32 Right = L.Log.Max.X;
	if (bBar)
	{
		const int32 Thick = SPersonalUIScrollbar::ThicknessPx();
		const int32 Line = FMath::Max(1, Css(1.f, Step));
		L.Bar = FIntRect(Right - Thick, L.Log.Min.Y, Right, L.Log.Max.Y);
		L.BarLine = FIntRect(L.Bar.Min.X - Line, L.Log.Min.Y, L.Bar.Min.X, L.Log.Max.Y);
		Right = L.BarLine.Min.X;
	}
	const int32 Pad = Css(4.f, Step);
	L.Text = FIntRect(L.Log.Min.X + Pad, L.Log.Min.Y + Gap, FMath::Max(L.Log.Min.X + Pad + 1, Right - Pad), FMath::Max(L.Log.Min.Y + Gap, L.Log.Max.Y - Gap));
	// The window button at the log's top right (the main window), the jump button at its bottom right, both left of the scrollbar.
	if (bMain)
	{
		// Minimize at the expand button's left, with the gap the window buttons have in a title bar.
		const int32 Between = PersonalUISizes::Px(PersonalUISizes::ESize::Space2, Step);
		L.Expand = FIntRect(Right - Gap - Button, L.Log.Min.Y + Gap, Right - Gap, L.Log.Min.Y + Gap + Button);
		L.Minimize = FIntRect(L.Expand.Min.X - Between - Button, L.Expand.Min.Y, L.Expand.Min.X - Between, L.Expand.Max.Y);
	}
	L.Jump = FIntRect(Right - Gap - Button, L.Log.Max.Y - Gap - Button, Right - Gap, L.Log.Max.Y - Gap);
	return L;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The log

void SPersonalUIChatLog::Construct(const FArguments& InArgs)
{
	Window = InArgs._Window;
	// Visible, so the wheel reaches it over the log's empty part too; a press there goes on to the window (its move band).
	SetVisibility(EVisibility::Visible);
	SetClipping(EWidgetClipping::ClipToBounds);
	PersonalUIWheel::MarkUsesWheel(SharedThis(this));
}

void SPersonalUIChatLog::AddRow(const TSharedRef<SWidget>& Row)
{
	Children.Add(Row);
	++RowsGeneration;
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIChatLog::RemoveFirst(int32 Count)
{
	for (int32 I = 0; I < Count && Children.Num() > 0; ++I)
	{
		Children.RemoveAt(0);
	}
	++RowsGeneration;
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIChatLog::ClearRows()
{
	Children.Empty();
	++RowsGeneration;
	Invalidate(EInvalidateWidgetReason::Layout);
}

namespace PersonalUIChatWidgetsData
{
	bool& PaintAllRows()
	{
		static bool bOn = true;
		return bOn;
	}
}

void SPersonalUIChatLog::SetPaintAllRowsForTests(bool bOn)
{
	PersonalUIChatWidgetsData::PaintAllRows() = bOn;
}

int32 SPersonalUIChatLog::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// As SPanel::OnPaint, plus the rows outside the view in a frame with a change.
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	// The change: other rows, another place or size of a row (the offset, the heights, the width), or the log elsewhere on the screen.
	// Each row's place and size on the screen say all of it.
	uint32 Key = HashCombineFast(RowsGeneration, GetTypeHash(Arranged.Num()));
	Key = HashCombineFast(Key, GetTypeHash(FVector2f(AllottedGeometry.GetAbsolutePosition())));
	Key = HashCombineFast(Key, GetTypeHash(FVector2f(AllottedGeometry.GetAbsoluteSize())));
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FGeometry& G = Arranged[I].Geometry;
		Key = HashCombineFast(Key, GetTypeHash(FVector2f(G.GetAbsolutePosition())));
		Key = HashCombineFast(Key, GetTypeHash(FVector2f(G.GetAbsoluteSize())));
	}
	const bool bAll = Key != PaintedKey && PersonalUIChatWidgetsData::PaintAllRows();
	PaintedKey = Key;
	const FPaintArgs NewArgs = Args.WithNewParent(this);
	const bool bEnabled = ShouldBeEnabled(bParentEnabled);
	int32 MaxLayerId = LayerId;
	int32 Outside = 0;
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FArrangedWidget& Each = Arranged[I];
		const bool bCulled = IsChildWidgetCulled(MyCullingRect, Each);
		if (bCulled && !bAll)
		{
			continue;
		}
		// A row outside the view: its paint call stores its geometry; his row's paint then returns before it draws (its clip is empty).
		Outside += bCulled ? 1 : 0;
		MaxLayerId = FMath::Max(MaxLayerId, Each.Widget->Paint(NewArgs, Each.Geometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bEnabled));
	}
	if (bAll)
	{
		++AllRowsPaints;
		LastOutsideRows = Outside;
	}
	return MaxLayerId;
}

void SPersonalUIChatLog::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	const FPersonalUIChatScroll& Scroll = PersonalUIChat::Scroll(Window);
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// Whole pixels: a row's top is the sum of the rows above it less the offset.
	int32 Y = -FMath::RoundToInt(Scroll.OffsetPx);
	for (int32 I = 0; I < Children.Num() && Scroll.Heights.IsValidIndex(I); ++I)
	{
		const int32 H = Scroll.Heights[I];
		const TSharedRef<SWidget>& Child = Children[I];
		if (ArrangedChildren.Accepts(Child->GetVisibility()))
		{
			ArrangedChildren.AddWidget(PersonalUIChatWidgetsData::Place(AllottedGeometry, Child, FIntRect(0, Y, Size.X, Y + H)));
		}
		Y += H;
	}
}

FReply SPersonalUIChatLog::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	PersonalUIChat::Scroll(Window).ScrollBy(-MouseEvent.GetWheelDelta() * PersonalUIChatWidgets::WheelPx);
	Invalidate(EInvalidateWidgetReason::Layout);
	return FReply::Handled();
}

FReply SPersonalUIChatLog::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Fixes A: his row's click carries no place. The press's place is kept here, on its way down to the row, so the click starts a tell
	// only on the sender's name; the press itself stays the row's.
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const float Scale = MyGeometry.Scale > KINDA_SMALL_NUMBER ? MyGeometry.Scale : 1.f;
		const FVector2D Local = FVector2D(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition())) * Scale;
		PersonalUIChat::LogPressed(FIntPoint(FMath::FloorToInt(Local.X), FMath::FloorToInt(Local.Y)), Window);
	}
	else if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		// Build 2: a right press on a row opens the copy menu in the own menu look; the press goes no further, so his row's engine
		// menu does not open. Off the rows the press goes on as before.
		const float Scale = MyGeometry.Scale > KINDA_SMALL_NUMBER ? MyGeometry.Scale : 1.f;
		const FVector2D Local = FVector2D(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition())) * Scale;
		if (PersonalUIChat::OpenRowMenu(Window, FIntPoint(FMath::FloorToInt(Local.X), FMath::FloorToInt(Local.Y)), FVector2D(MouseEvent.GetScreenSpacePosition())))
		{
			return FReply::Handled();
		}
	}
	return FReply::Unhandled();
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window button and the jump button

void SPersonalUIChatPieceButton::Construct(const FArguments& InArgs)
{
	Names[0] = FName(*InArgs._Piece);
	Names[1] = PersonalUIPieceNames::Join(*InArgs._Piece, TEXT("_hover"));
	Names[2] = PersonalUIPieceNames::Join(*InArgs._Piece, TEXT("_held"));
	bDownArrow = InArgs._bDownArrow;
	bTopBar = InArgs._bTopBar;
	SignColor = InArgs._SignColor;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	const float Size = PersonalUIScale::Units(PersonalUISizes::ESize::WindowButton);
	ChildSlot[SNew(SBox).WidthOverride(Size).HeightOverride(Size)];
}

FName SPersonalUIChatPieceButton::GetPieceName() const
{
	const EPersonalUIPressLook Look = GetLook();
	return Names[Look == EPersonalUIPressLook::Hover ? 1 : Look == EPersonalUIPressLook::Held ? 2 : 0];
}

FIntRect SPersonalUIChatPieceButton::TopBarPx(int32 Step, FIntPoint ButtonPx)
{
	// The baked minimize sign's bar (8 by 2 css px, centered across), in the button's upper half: 6 css px from the top (mock-up D).
	const int32 Wide = PersonalUIChatWidgetsData::Css(8.f, Step), High = FMath::Max(1, PersonalUIChatWidgetsData::Css(2.f, Step));
	const int32 X = (ButtonPx.X - Wide) / 2, Y = PersonalUIChatWidgetsData::Css(6.f, Step);
	return FIntRect(X, Y, X + Wide, Y + High);
}

FLinearColor SPersonalUIChatPieceButton::GetSignColor() const
{
	return SignColor.IsSet() ? SignColor.Get() : PersonalUIChatWidgets::ArrowColor();
}

int32 SPersonalUIChatPieceButton::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIChatWidgetsData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PaintPiece(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), Size);
	if (bTopBar)
	{
		const int32 Step = PersonalUIScale::Step();
		const int32 Down = GetLook() == EPersonalUIPressLook::Held ? Css(1.f, Step) : 0;
		const FIntRect Bar = TopBarPx(Step, Size);
		Fill(OutDrawElements, LayerId + 1, AllottedGeometry, FIntRect(Bar.Min.X, Bar.Min.Y + Down, Bar.Max.X, Bar.Max.Y + Down), GetSignColor());
	}
	if (bDownArrow)
	{
		// A gold arrow pointing down, drawn in rows on whole pixels: 9 by 5 at 100%; 1 css px lower while held.
		const int32 Step = PersonalUIScale::Step();
		const int32 Rows = FMath::Max(2, Css(5.f, Step));
		const int32 Wide = 2 * Rows - 1;
		const int32 X = (Size.X - Wide) / 2;
		const int32 Y = (Size.Y - Rows) / 2 + (GetLook() == EPersonalUIPressLook::Held ? Css(1.f, Step) : 0);
		for (int32 R = 0; R < Rows; ++R)
		{
			Fill(OutDrawElements, LayerId + 1, AllottedGeometry, FIntRect(X + R, Y + R, X + Wide - R, Y + R + 1), PersonalUIChatWidgets::ArrowColor());
		}
	}
	return LayerId + 2;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The Chat box

FIntPoint SPersonalUIChatTarget::ArrowPx(int32 Step)
{
	const int32 Wide = FMath::Max(3, PersonalUIChatWidgetsData::Css(6.f, Step));
	return FIntPoint(Wide, 2 * Wide - 1);
}

int32 SPersonalUIChatTarget::WidthPx(const FString& InCaption, int32 Step)
{
	using namespace PersonalUIChatWidgetsData;
	const int32 Text = PersonalUIText::DrawnWidthPx(InCaption, FPersonalUIStyle::Get().Font(PersonalUISizes::EText::Button), Step);
	return Css(10.f, Step) + Text + Css(8.f, Step) + ArrowPx(Step).X + Css(10.f, Step);
}

void SPersonalUIChatTarget::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIChatWidgetsData;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	OnRightClicked = InArgs._OnRightClicked;
	// The caption on the line Send's text is on: the button text's style, its capitals centered inside the red button's frame.
	ChildSlot
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Top)
	.Padding(TAttribute<FMargin>::CreateLambda([]
	{
		const int32 Step = PersonalUIScale::Step();
		const PersonalUIFrame::FSpan Inside = SPersonalUIButton::InsidePx(EPersonalUIButtonColor::Red, false, Step);
		const int32 Top = PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), FPersonalUIStyle::Get().Font(PersonalUISizes::EText::Button), Step);
		return FMargin(PersonalUIScale::Units(Css(10.f, Step)), PersonalUIScale::Units(Top), 0.f, 0.f);
	}))
	[
		SAssignNew(Caption, STextBlock)
		.Text_Lambda([] { return PersonalUIChat::TargetCaption(); })
		.TextStyle(&FPersonalUIStyle::Get().TextStyle(PersonalUISizes::EText::Button))
		.ColorAndOpacity_Lambda([this] { return FSlateColor(GetLook() == EPersonalUIPressLook::Ready ? PersonalUIText::Ink() : PersonalUIText::Gold100()); })
		.RenderTransform_Lambda([this]
		{
			return FSlateRenderTransform(FVector2f(0.f, GetLook() == EPersonalUIPressLook::Held ? PersonalUIScale::Units(Css(1.f, PersonalUIScale::Step())) : 0.f));
		})
	];
}

FReply SPersonalUIChatTarget::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		bRightDown = true;
		return FReply::Handled();
	}
	return SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUIChatTarget::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		// As every clickable piece: it acts on the release, and only with the pointer still on it.
		const bool bAct = bRightDown && MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition());
		bRightDown = false;
		if (bAct)
		{
			OnRightClicked.ExecuteIfBound();
		}
		return FReply::Handled();
	}
	return SPersonalUIPressable::OnMouseButtonUp(MyGeometry, MouseEvent);
}

int32 SPersonalUIChatTarget::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIChatWidgetsData;
	const int32 Step = PersonalUIScale::Step();
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("input"), 0, 0, Size.X, Size.Y);
	const int32 Next = SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
	// The arrow, pointing right: columns on whole pixels, each 2 shorter than the one before.
	const FIntPoint Arrow = ArrowPx(Step);
	const int32 X = Size.X - Css(10.f, Step) - Arrow.X;
	const int32 Y = (Size.Y - Arrow.Y) / 2 + (GetLook() == EPersonalUIPressLook::Held ? Css(1.f, Step) : 0);
	for (int32 C = 0; C < Arrow.X; ++C)
	{
		Fill(OutDrawElements, Next + 1, AllottedGeometry, FIntRect(X + C, Y + C, X + C + 1, Y + Arrow.Y - C), PersonalUIChatWidgets::ArrowColor());
	}
	return Next + 2;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The input's box

void SPersonalUIChatInputBox::Construct(const FArguments& InArgs)
{
	OnPressed = InArgs._OnPressed;
	SetVisibility(EVisibility::Visible);
	SetEntry(nullptr);
}

void SPersonalUIChatInputBox::SetEntry(const TSharedPtr<SWidget>& Entry)
{
	// The text starts 10 css px in, as in the standard input; the entry is centered on the box's height.
	ChildSlot
	.VAlign(VAlign_Center)
	.Padding(TAttribute<FMargin>::CreateLambda([]
	{
		const float Side = PersonalUIScale::Units(PersonalUIChatWidgetsData::Css(10.f, PersonalUIScale::Step()));
		return FMargin(Side, 0.f, Side, 0.f);
	}))
	[
		Entry ? Entry.ToSharedRef() : SNullWidget::NullWidget
	];
}

FReply SPersonalUIChatInputBox::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	OnPressed.ExecuteIfBound();
	return FReply::Handled();
}

int32 SPersonalUIChatInputBox::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("input"), 0, 0, Size.X, Size.Y);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The body

void SPersonalUIChatBody::Construct(const FArguments& InArgs)
{
	SetVisibility(InArgs._Visibility);
	Window = InArgs._Window;
	const int32 W = Window;
	const bool bMain = W == 0;
	const TOptional<EPersonalUIPressLook> Force = InArgs._ForceLook;
	// The pieces every chat window has: the log, the chain scrollbar, the jump button, the input box and Send.
	SAssignNew(Log, SPersonalUIChatLog).Window(W);
	SAssignNew(Bar, SPersonalUIScrollbar)
		.bChain(true)
		.ForceLook(Force)
		.StepSize(PersonalUIChatWidgets::WheelPx)
		.Offset_Lambda([W] { return PersonalUIChat::Scroll(W).OffsetPx; })
		.ViewSize_Lambda([W] { return float(PersonalUIChat::Scroll(W).ViewPx); })
		.ContentSize_Lambda([W] { return float(PersonalUIChat::Scroll(W).ContentPx); })
		.OnScrolled(FOnPersonalUIValue::CreateLambda([W](float Offset) { PersonalUIChat::Scroll(W).ScrollTo(Offset); }));
	SAssignNew(Jump, SPersonalUIChatPieceButton).Piece(TEXT("winbtn")).bDownArrow(true).ForceLook(Force)
		.OnClicked(FSimpleDelegate::CreateLambda([W] { PersonalUIChat::Scroll(W).ToEnd(); }));
	// The jump button only while lines arrived off the bottom.
	Jump->SetVisibility(TAttribute<EVisibility>::CreateLambda([W] { return PersonalUIChat::Scroll(W).bUnread ? EVisibility::Visible : EVisibility::Collapsed; }));
	SAssignNew(InputBox, SPersonalUIChatInputBox)
		.OnPressed(FSimpleDelegate::CreateLambda([W] { PersonalUIChat::InputBoxPressed(W); }));
	SAssignNew(Send, SPersonalUIButton).Text(FText::FromString(TEXT("Send")))
		.ForceState(Force.IsSet() ? TOptional<EPersonalUIButtonState>(Force.GetValue() == EPersonalUIPressLook::Hover ? EPersonalUIButtonState::Hover
			: Force.GetValue() == EPersonalUIPressLook::Held ? EPersonalUIButtonState::Pressed : EPersonalUIButtonState::Ready) : TOptional<EPersonalUIButtonState>())
		.OnClicked(FSimpleDelegate::CreateLambda([W] { PersonalUIChat::SendClicked(W); }));
	// Painted in this order, each over the ones before it.
	Children.Add(Log.ToSharedRef());
	Children.Add(Bar.ToSharedRef());
	if (bMain)
	{
		// The main window: the expand button and the Chat box.
		SAssignNew(Expand, SPersonalUIChatPieceButton).Piece(TEXT("winbtn_expand")).ForceLook(Force)
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIChat::ToggleExpanded(TEXT("button")); }));
		SAssignNew(Minimize, SPersonalUIChatPieceButton).Piece(TEXT("winbtn_minimize")).ForceLook(Force)
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIChat::SetMinimized(true, TEXT("Minimize")); }));
		SAssignNew(Target, SPersonalUIChatTarget).ForceLook(Force)
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIChat::TargetClicked(); }))
			.OnRightClicked(FSimpleDelegate::CreateLambda([] { PersonalUIChat::TargetRightClicked(); }));
		Children.Add(Expand.ToSharedRef());
		Children.Add(Minimize.ToSharedRef());
	}
	else
	{
		// A chat window: the title, centered across the bar (it takes no press), and Close.
		SAssignNew(TitleBox, SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Visibility(EVisibility::HitTestInvisible)
		[
			SAssignNew(Title, STextBlock)
			.Text(PersonalUIChatWidgets::TitleOf(W))
			.Font(PersonalUIChatWidgets::TitleFont())
			.ColorAndOpacity(FSlateColor(PersonalUIText::Gold100()))
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor::Black)
		];
		SAssignNew(Close, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close).ForceLook(Force)
			.OnClicked(FSimpleDelegate::CreateLambda([W] { PersonalUIChat::SetWindowOpen(W, false, TEXT("Close")); }));
		Children.Add(TitleBox.ToSharedRef());
		Children.Add(Close.ToSharedRef());
	}
	Children.Add(Jump.ToSharedRef());
	if (Target)
	{
		Children.Add(Target.ToSharedRef());
	}
	Children.Add(InputBox.ToSharedRef());
	Children.Add(Send.ToSharedRef());
	PersonalUIChat::RegisterBody(SharedThis(this));
}

void SPersonalUIChatBody::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	using namespace PersonalUIChatWidgetsData;
	// The places for the size being drawn (the rows wrapped again when the width, the font or the step changed).
	const PersonalUIChatWidgets::FLayoutPx& L = PersonalUIChat::LayOut(PersonalUIPaint::SizePx(AllottedGeometry), Window);
	auto Add = [&](const TSharedPtr<SWidget>& W, const FIntRect& R)
	{
		if (W && R.Width() > 0 && R.Height() > 0 && ArrangedChildren.Accepts(W->GetVisibility()))
		{
			ArrangedChildren.AddWidget(Place(AllottedGeometry, W.ToSharedRef(), R));
		}
	};
	// In the children's order (the paint order). A piece the window does not have, or has no room for now (the input row while the
	// inputs are hidden), is not arranged: it is not drawn and takes no press.
	Add(Log, L.Text);
	Add(Bar, L.Bar);
	Add(Expand, L.Expand);
	Add(Minimize, L.Minimize);
	Add(TitleBox, L.Title);
	Add(Close, L.Close);
	Add(Jump, L.Jump);
	Add(Target, L.Target);
	Add(InputBox, L.Input);
	Add(Send, L.Send);
}

int32 SPersonalUIChatBody::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIChatWidgetsData;
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	const PersonalUIChatWidgets::FLayoutPx& L = PersonalUIChat::LastLayout(Window);
	// The frame: 1 css px of black at 85% outside, the thin line inside it. The plain ground alone fades with his chat opacity.
	const int32 One = FMath::Max(1, L.Box.Min.X / 2);
	const FIntRect Whole(0, 0, L.Size.X, L.Size.Y);
	auto PaintFrame = [&](int32 Layer)
	{
		// Plan 48: the shared thin border with rounded corners.
		PersonalUIThinBorder::Paint(OutDrawElements, Layer, AllottedGeometry, Whole, One, true);
	};
	// A chat window's frame and the line under its title bar are drawn over its pieces (below): Close sits flush in the corner, and the
	// dark edge baked around the window button would lie over the lines.
	const bool bFrameOnTop = Window != 0;
	if (!bFrameOnTop)
	{
		PaintFrame(LayerId);
	}
	const bool bOver = FSlateApplication::IsInitialized() && GetTickSpaceGeometry().IsUnderLocation(FSlateApplication::Get().GetCursorPos());
	Fill(OutDrawElements, LayerId, AllottedGeometry, L.Box, PersonalUIChatWidgets::GroundColor().CopyWithNewOpacity(PersonalUIChat::GroundAlpha(bOver, Window)));
	// The thin line beside the scrollbar.
	Fill(OutDrawElements, LayerId + 1, AllottedGeometry, L.BarLine, PersonalUIPaint::ThinLine());
	int32 Max = LayerId + 1;
	const FPaintArgs NewArgs = Args.WithNewParent(this);
	const bool bEnabled = ShouldBeEnabled(bParentEnabled);
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FArrangedWidget& Child = Arranged[I];
		Max = Child.Widget->Paint(NewArgs, Child.Geometry, MyCullingRect, OutDrawElements, Max + 1, InWidgetStyle, bEnabled);
	}
	if (bFrameOnTop)
	{
		// The frame, and the line under the title bar: the frame's line, from frame to frame; no second line and no band.
		PaintFrame(Max + 1);
		Fill(OutDrawElements, Max + 1, AllottedGeometry, L.TitleLine, PersonalUIPaint::ThinLine());
		Max += 1;
	}
	return Max;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The minimized frame

FIntRect SPersonalUIChatMinimized::ButtonPx(int32 Step)
{
	const int32 Pad = PersonalUIChatWidgetsData::Css(4.f, Step);
	const int32 Side = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
	return FIntRect(Pad, Pad, Pad + Side, Pad + Side);
}

void SPersonalUIChatMinimized::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::Visible);
	const bool bOther = InArgs._OnClicked.IsBound();
	SAssignNew(Button, SPersonalUIChatPieceButton).Piece(TEXT("winbtn")).bTopBar(true).ForceLook(InArgs._ForceLook)
		.SignColor_Lambda([bOther] { return !bOther && PersonalUIChat::IsMinimizedLit() ? PersonalUIChatWidgets::LitColor() : PersonalUIChatWidgets::ArrowColor(); })
		.OnClicked(bOther ? InArgs._OnClicked : FSimpleDelegate::CreateLambda([] { PersonalUIChat::SetMinimized(false, TEXT("the minimized frame's button")); }));
	Children.Add(Button.ToSharedRef());
}

void SPersonalUIChatMinimized::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	if (Button && ArrangedChildren.Accepts(Button->GetVisibility()))
	{
		ArrangedChildren.AddWidget(PersonalUIChatWidgetsData::Place(AllottedGeometry, Button.ToSharedRef(), ButtonPx(PersonalUIScale::Step())));
	}
}

int32 SPersonalUIChatMinimized::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIChatWidgetsData;
	// The chat windows' frame (1 css px of black at 85% outside, the thin line inside it) around the plain ground at full opacity.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const int32 F = PersonalUIChatWidgets::FramePx(PersonalUIScale::Step());
	const int32 One = FMath::Max(1, F / 2);
	const FIntRect Whole(0, 0, Size.X, Size.Y);
	// Plan 48: the shared thin border with rounded corners.
	PersonalUIThinBorder::Paint(OutDrawElements, LayerId, AllottedGeometry, Whole, One, true);
	Fill(OutDrawElements, LayerId, AllottedGeometry, FIntRect(F, F, Size.X - F, Size.Y - F), PersonalUIChatWidgets::GroundColor());
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	int32 Max = LayerId + 1;
	const FPaintArgs NewArgs = Args.WithNewParent(this);
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		Max = Arranged[I].Widget->Paint(NewArgs, Arranged[I].Geometry, MyCullingRect, OutDrawElements, Max + 1, InWidgetStyle, ShouldBeEnabled(bParentEnabled));
	}
	return Max;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

void SPersonalUIChatWindow::Construct(const FArguments& InArgs)
{
	SetVisibility(InArgs._Visibility);
	ChildSlot
	[
		SAssignNew(Anchor, SPersonalUIPopupAnchor)
		[
			PersonalUIHit::Blocker(SAssignNew(Body, SPersonalUIChatBody).Window(InArgs._Window).ForceLook(InArgs._ForceLook))
		]
	];
}

TSharedPtr<SPersonalUIChatWindow> SPersonalUIChatWindow::FindIn(const TSharedPtr<SWidget>& Content)
{
	static const FName Type(TEXT("SPersonalUIChatWindow"));
	return Content && Content->GetType() == Type ? StaticCastSharedPtr<SPersonalUIChatWindow>(Content) : nullptr;
}
