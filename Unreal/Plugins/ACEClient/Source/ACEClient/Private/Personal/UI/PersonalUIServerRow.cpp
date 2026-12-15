// New interface, server windows run 2 (2026-11-30): the pieces the vendor, trade and salvage windows share (PersonalUIServerRow.h).
#include "Personal/UI/PersonalUIServerRow.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "ACEClientSubsystem.h"
#include "ACETypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIServerRowData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The row's box (list_box), behind the slots and the bar. */
	class SPersonalUIServerRowBox : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIServerRowBox)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			PersonalUIControlsData::PaintBox(Out, Layer, G, TEXT("list_box"), 0, 0, Size.X, Size.Y);
			return Layer + 1;
		}
	};

	/** The slots seen through the box: moved left by the scroll offset, clipped to the box. */
	class SPersonalUIServerRowClip : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIServerRowClip) {}
			SLATE_ATTRIBUTE(float, OffsetPx)
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		SPersonalUIServerRowClip() : Children(this) {}
		void Construct(const FArguments& InArgs)
		{
			OffsetPx = InArgs._OffsetPx;
			Children.Add(InArgs._Content.Widget);
			SetClipping(EWidgetClipping::ClipToBounds);
		}
		virtual void OnArrangeChildren(const FGeometry& G, FArrangedChildren& Arranged) const override
		{
			if (Children.Num() == 0)
			{
				return;
			}
			const TSharedRef<SWidget>& Child = Children[0];
			const FVector2D Desired = Child->GetDesiredSize();
			Arranged.AddWidget(G.MakeChild(Child, FVector2D(-PersonalUIScale::Units(FMath::RoundToInt(OffsetPx.Get(0.f))), 0.f),
				FVector2D(FMath::Max(Desired.X, double(G.GetLocalSize().X)), G.GetLocalSize().Y)));
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual FChildren* GetChildren() override { return &Children; }
	private:
		TSlotlessChildren<SWidget> Children;
		TAttribute<float> OffsetPx;
	};
}

namespace PersonalUIServerRow
{
FPersonalUIRowSlot SlotFor(const FACEWorldObject& Obj, int32 Count)
{
	FPersonalUIRowSlot Out;
	Out.Guid = Obj.Guid;
	FACEWorldObject Shown = Obj;
	if (Count > 0)
	{
		Shown.StackSize = Count;
	}
	const FPersonalUIBackpackItem Item = PersonalUIBackpack::ItemFromObject(Shown);
	Out.Tip = Item.Tip;
	Out.Count = Item.Count;
	const FPersonalUIBackpackArt Art = PersonalUIBackpack::ArtNow();
	if (Art.Item)
	{
		const FPersonalUIBackpackIcons Icons = Art.Item(Item);
		Out.Icon = Icons.Icon;
		Out.Under = Icons.Under;
	}
	return Out;
}

TArray<FPersonalUIMenuItem> ExamineMenu(int32 Guid, TFunction<void(int32)> Examine)
{
	FPersonalUIMenuItem Row;
	Row.Text = TEXT("Examine");
	Row.OnPicked = FSimpleDelegate::CreateLambda([Guid, Examine]
	{
		if (Examine)
		{
			Examine(Guid);
		}
	});
	return {Row};
}

void ExamineInGame(int32 Guid)
{
	// As retail's right click on an item in these windows: selected, then the server asked for its appraisal.
	if (UACEClientSubsystem* C = PersonalUIServerWindows::Client(); C && Guid != 0)
	{
		C->SelectObject(Guid);
		C->SendIdentifyObject(Guid);
	}
}

void Modifiers(bool& bCtrl, bool& bShift)
{
	bCtrl = bShift = false;
	if (FSlateApplication::IsInitialized())
	{
		const FModifierKeysState Keys = FSlateApplication::Get().GetModifierKeys();
		bCtrl = Keys.IsControlDown();
		bShift = Keys.IsShiftDown();
	}
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The row

int32 SPersonalUIServerRow::HeightPx(bool bBar, int32 Step)
{
	using namespace PersonalUIServerRowData;
	return Css(bBar ? 62.f : 48.f, Step);
}

int32 SPersonalUIServerRow::WidthPxForSlots(int32 Slots, int32 Step)
{
	using namespace PersonalUIServerRowData;
	return Css(42.f, Step) * Slots - Css(2.f, Step) + 2 * Css(4.f, Step);
}

void SPersonalUIServerRow::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIServerRowData;
	const int32 Step = PersonalUIScale::Step();
	const int32 SlotPx = PersonalUISizes::Px(PersonalUISizes::ESize::ItemSlot, Step);
	PitchPx = Css(42.f, Step);
	SlotSizePx = SlotPx;
	const int32 W = InArgs._FitSlots > 0 ? WidthPxForSlots(InArgs._FitSlots, Step) : Css(float(InArgs._WidthCss), Step);
	const int32 H = HeightPx(InArgs._bBar, Step);
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(FIntPoint(W, H));
	Canvas->Add(SNew(SPersonalUIServerRowBox), FIntRect(0, 0, W, H));
	const TArray<FPersonalUIRowSlot>& Slots = InArgs._Slots;
	const int32 Count = FMath::Max(InArgs._MinSlots, Slots.Num());
	const TSharedRef<SPersonalUIPxCanvas> Row = SNew(SPersonalUIPxCanvas);
	ContentPx = FMath::Max(PitchPx * Count - Css(2.f, Step), 0);
	Row->SetSizePx(FIntPoint(ContentPx, SlotPx));
	const TFunction<bool(int32)> IsSelected = InArgs._IsSelected;
	for (int32 I = 0; I < Count; ++I)
	{
		const FPersonalUIRowSlot Item = Slots.IsValidIndex(I) ? Slots[I] : FPersonalUIRowSlot();
		const int32 Guid = Item.Guid;
		SPersonalUIItemSlot::FArguments Args;
		Args.Kind(Guid ? EPersonalUISlotKind::Filled : EPersonalUISlotKind::Empty).Icon(Item.Icon).IconUnder(Item.Under).ForceLook(InArgs._ForceLook)
			.Count(Item.Count > 1 ? Item.Count : 0);
		if (Guid)
		{
			const FOnPersonalUIGuid OnClicked = InArgs._OnClicked;
			const FOnPersonalUIGuid OnDouble = InArgs._OnDoubleClicked;
			const FOnPersonalUIGuidPoint OnRight = InArgs._OnRightClicked;
			const FOnPersonalUIGuidPoint OnDrag = InArgs._OnDragBegun;
			Args.TooltipTitle(FText::FromString(Item.Tip))
				.HoverItem(Guid)
				.bSelected_Lambda([IsSelected, Guid] { return IsSelected && IsSelected(Guid); })
				.OnClicked(FSimpleDelegate::CreateLambda([OnClicked, Guid] { OnClicked.ExecuteIfBound(Guid); }))
				.OnDoubleClicked(FSimpleDelegate::CreateLambda([OnDouble, Guid] { OnDouble.ExecuteIfBound(Guid); }))
				.OnRightClicked(FOnPersonalUIPoint::CreateLambda([OnRight, Guid](FVector2D At) { OnRight.ExecuteIfBound(Guid, At); }));
			if (OnDrag.IsBound())
			{
				Args.OnDragBegun(FOnPersonalUIPoint::CreateLambda([OnDrag, Guid](FVector2D At) { OnDrag.ExecuteIfBound(Guid, At); }));
			}
		}
		const TSharedRef<SPersonalUIItemSlot> Slot = SArgumentNew(Args, SPersonalUIItemSlot);
		Row->Add(Slot, FIntRect(PitchPx * I, 0, PitchPx * I + SlotPx, SlotPx));
		SlotWidgets.Add(Slot);
		SlotGuids.Add(Guid);
	}
	const FIntRect View(Css(4.f, Step), Css(4.f, Step), W - Css(4.f, Step), Css(4.f, Step) + SlotPx);
	ViewPx = View.Width();
	const TWeakPtr<SPersonalUIServerRow> Weak = SharedThis(this);
	Canvas->Add(SNew(SPersonalUIServerRowClip).OffsetPx_Lambda([Weak]
	{
		const TSharedPtr<SPersonalUIServerRow> R = Weak.Pin();
		return R ? R->GetOffsetPx() : 0.f;
	})[Row], View);
	if (InArgs._bBar)
	{
		const int32 BarH = SPersonalUIScrollbar::ThicknessPx();
		// Audit fixes 2 (gvbz, 2026-11-30): the chain bar (the vendor's, the trade window's and the salvage window's rows).
		SAssignNew(Bar, SPersonalUIScrollbar).bChain(true).bHorizontal(true).StepSize(float(PitchPx)).ForceLook(InArgs._ForceLook).ForceThumbCss(InArgs._ForceThumbCss)
			.Offset_Lambda([Weak] { const TSharedPtr<SPersonalUIServerRow> R = Weak.Pin(); return R ? R->GetOffsetPx() : 0.f; })
			.ViewSize_Lambda([Weak] { const TSharedPtr<SPersonalUIServerRow> R = Weak.Pin(); return R ? float(R->ViewPx) : 1.f; })
			.ContentSize_Lambda([Weak] { const TSharedPtr<SPersonalUIServerRow> R = Weak.Pin(); return R ? float(FMath::Max(R->ContentPx, R->ViewPx)) : 1.f; })
			.OnScrolled(FOnPersonalUIValue::CreateLambda([Weak](float Value)
			{
				if (const TSharedPtr<SPersonalUIServerRow> R = Weak.Pin())
				{
					R->SetOffsetPx(Value);
				}
			}));
		Canvas->Add(Bar.ToSharedRef(), FIntRect(0, H - BarH, W, H));
	}
	ChildSlot[Canvas.ToSharedRef()];
}

TSharedPtr<SPersonalUIItemSlot> SPersonalUIServerRow::FindSlot(int32 Guid) const
{
	const int32 Index = SlotGuids.IndexOfByKey(Guid);
	return Guid != 0 && SlotWidgets.IsValidIndex(Index) ? SlotWidgets[Index] : nullptr;
}

bool SPersonalUIServerRow::IsSlotInView(int32 Guid) const
{
	const int32 Index = SlotGuids.IndexOfByKey(Guid);
	if (Guid == 0 || Index == INDEX_NONE)
	{
		return false;
	}
	const float Middle = float(PitchPx * Index) + float(SlotSizePx) / 2.f - OffsetPx;
	return Middle >= 0.f && Middle <= float(ViewPx);
}

void SPersonalUIServerRow::SetOffsetPx(float Px)
{
	OffsetPx = FMath::Clamp(Px, 0.f, float(FMath::Max(0, ContentPx - ViewPx)));
	Invalidate(EInvalidateWidgetReason::Layout);
}

bool SPersonalUIServerRow::IsOver(FVector2D Absolute) const
{
	return GetPaintSpaceGeometry().IsUnderLocation(Absolute);
}

FReply SPersonalUIServerRow::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Three slots a notch, as the loot window's row.
	if (ContentPx > ViewPx)
	{
		SetOffsetPx(OffsetPx - MouseEvent.GetWheelDelta() * float(3 * PitchPx));
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

// ---------------------------------------------------------------------------------------------------------------------------
// The float layer

SPersonalUIServerFloat::SPersonalUIServerFloat()
	: Children(this)
{
}

void SPersonalUIServerFloat::Construct(const FArguments& InArgs)
{
	SetVisibility(InArgs._Visibility);
	Content = InArgs._Content.Widget;
	Children.Add(Content.ToSharedRef());
}

void SPersonalUIServerFloat::Show(const TSharedRef<SWidget>& InPiece, FVector2D InAt)
{
	Hide();
	Piece = InPiece;
	AbsoluteAt = InAt;
	LocalPos = FVector2D(GetPaintSpaceGeometry().AbsoluteToLocal(InAt));
	Children.Add(InPiece);
	Invalidate(EInvalidateWidgetReason::ChildOrder);
}

void SPersonalUIServerFloat::Hide()
{
	if (!Piece)
	{
		return;
	}
	Children.Remove(Piece.ToSharedRef());
	Piece.Reset();
	Invalidate(EInvalidateWidgetReason::ChildOrder);
}

void SPersonalUIServerFloat::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!Piece)
	{
		return;
	}
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const FVector2D Size = Piece->GetDesiredSize() * Scale;
	FSlateRect Bounds(-1e7f, -1e7f, 1e7f, 1e7f);
	if (FSlateApplication::IsInitialized())
	{
		if (const TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(AsShared()); Window && !Window->IsVirtualWindow())
		{
			Bounds = Window->GetClientRectInScreen();
		}
	}
	FVector2D Pos = AbsoluteAt;
	Pos.X = FMath::Max(Bounds.Left, FMath::Min(Pos.X, Bounds.Right - Size.X));
	Pos.Y = FMath::Max(Bounds.Top, FMath::Min(Pos.Y, Bounds.Bottom - Size.Y));
	const FVector2D Origin = FVector2D(AllottedGeometry.GetAbsolutePosition());
	LocalPos = FVector2D(FMath::RoundToDouble(Pos.X - Origin.X), FMath::RoundToDouble(Pos.Y - Origin.Y)) / Scale;
}

void SPersonalUIServerFloat::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	if (Content && ArrangedChildren.Accepts(Content->GetVisibility()))
	{
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Content.ToSharedRef(), FVector2D::ZeroVector, FVector2D(AllottedGeometry.GetLocalSize())));
	}
	if (Piece && ArrangedChildren.Accepts(Piece->GetVisibility()))
	{
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Piece.ToSharedRef(), LocalPos, Piece->GetDesiredSize()));
	}
}

FVector2D SPersonalUIServerFloat::ComputeDesiredSize(float) const
{
	return Content ? Content->GetDesiredSize() : FVector2D::ZeroVector;
}

int32 SPersonalUIServerFloat::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// The content first; the piece over it and outside the window's own bounds (as a menu is).
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	int32 Max = LayerId;
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FArrangedWidget& Child = Arranged[I];
		const bool bPiece = Child.Widget == Piece;
		const FSlateRect Culling = bPiece ? FSlateRect(-1e7f, -1e7f, 1e7f, 1e7f) : MyCullingRect;
		Max = FMath::Max(Max, Child.Widget->Paint(Args.WithNewParent(this), Child.Geometry, Culling, OutDrawElements, bPiece ? Max + 1 : LayerId,
			InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
	}
	return Max;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The amount box

FIntPoint SPersonalUIAmountBox::SizePx(int32 Step)
{
	using namespace PersonalUIServerRowData;
	return FIntPoint(Css(294.f, Step), Css(63.f, Step));
}

int32 SPersonalUIAmountBox::ParseAmount(const FString& Text, int32 Max, int32 Last)
{
	const FString Trimmed = Text.TrimStartAndEnd().Replace(TEXT(","), TEXT(""));
	const int32 Limit = FMath::Max(1, Max);
	if (Trimmed.IsEmpty() || !Trimmed.IsNumeric() || Trimmed.Contains(TEXT(".")))
	{
		return FMath::Clamp(Last, 1, Limit);
	}
	const int64 Value = FCString::Atoi64(*Trimmed);
	return int32(FMath::Clamp<int64>(Value, 1, Limit));
}

void SPersonalUIAmountBox::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIServerRowData;
	const int32 Step = PersonalUIScale::Step();
	Value = FMath::Max(1, InArgs._Value);
	MaxValue = FMath::Max(1, InArgs._MaxValue);
	OnChanged = InArgs._OnChanged;
	const FIntPoint Size = SizePx(Step);
	// The split box's places (PersonalUITargetBar.cpp TbLayoutFor, its Split form) without Split: the name runs to the close box.
	const int32 F = Css(2.f, Step), Pad = Css(1.5f, Step);
	const int32 Row0 = F + Pad, Row1 = Row0 + Css(28.f, Step);
	const int32 Box = Css(20.f, Step);
	const int32 Right = Size.X - F - Css(4.f, Step);
	const FIntRect Close(Right - Box, Row0 + Css(4.f, Step), Right, Row0 + Css(4.f, Step) + Box);
	const int32 Line = Css(17.f, Step);
	const int32 NameTop = Row0 + (Css(28.f, Step) - Line) / 2;
	const FIntRect Name(F + Css(8.f, Step), NameTop, Close.Min.X - Css(4.f, Step), NameTop + Line);
	const int32 FieldTop = Row1 + (Css(28.f, Step) - Css(22.f, Step)) / 2;
	const int32 NumberRight = Size.X - F - Css(8.f, Step);
	NumberRect = FIntRect(NumberRight - Css(54.f, Step), FieldTop, NumberRight, FieldTop + Css(22.f, Step));
	const FIntRect SliderRect(F + Css(8.f, Step), FieldTop, NumberRect.Min.X - Css(8.f, Step), FieldTop + Css(22.f, Step));

	const TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	Canvas->SetSizePx(Size);
	const PersonalUIFonts::FSpec NameSpec = {true, 13.f, 17.f, 0.f};
	const FSlateFontInfo NameFont = PersonalUIFonts::Font(NameSpec);
	const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(Name.Height()), NameFont, Step, 1.f);
	Canvas->Add(SNew(SBox).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(FMath::Max(0, Top)), 0.f, 0.f).Visibility(EVisibility::HitTestInvisible)
		[
			SNew(STextBlock).Text(FText::FromString(InArgs._Name)).Font(NameFont).ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))
			.ShadowOffset(FVector2D(0.f, 1.f)).ShadowColorAndOpacity(FLinearColor::Black).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		], Name);
	const FSimpleDelegate OnClose = InArgs._OnClose;
	TSharedRef<SPersonalUICloseBox> CloseWidget = SNew(SPersonalUICloseBox).ForceLook(InArgs._ForceLook)
		.OnClicked(FSimpleDelegate::CreateLambda([OnClose] { OnClose.ExecuteIfBound(); }));
	CloseBox = CloseWidget;
	Canvas->Add(CloseWidget, Close);
	const TWeakPtr<SPersonalUIAmountBox> Weak = SharedThis(this);
	SAssignNew(Slider, SPersonalUISlider)
		.WidthCss(FMath::RoundToInt(SliderRect.Width() * 100.f / Step))
		.MinValue(1.f)
		.MaxValue(float(FMath::Max(2, MaxValue)))
		.StepSize(1.f)
		.Value(float(Value))
		.ForceLook(InArgs._ForceLook)
		.OnValueChanged(FOnPersonalUIValue::CreateLambda([Weak](float V)
		{
			if (const TSharedPtr<SPersonalUIAmountBox> Self = Weak.Pin())
			{
				Self->Apply(FMath::RoundToInt(V));
			}
		}));
	Canvas->Add(Slider.ToSharedRef(), SliderRect);
	static FEditableTextStyle Style;
	Style = FCoreStyle::Get().GetWidgetStyle<FEditableTextStyle>("NormalEditableText");
	const PersonalUIFonts::FSpec NumberSpec = {false, 13.f, 17.f, 0.f};
	const FSlateFontInfo NumberFont = PersonalUIFonts::Font(NumberSpec);
	Style.SetFont(NumberFont);
	Style.SetColorAndOpacity(FSlateColor(PersonalUIText::Ink()));
	const int32 NumberTop = PersonalUITextCenter::TextTopPx(0.f, float(NumberRect.Height()), NumberFont, Step);
	SAssignNew(Number, SEditableText)
		.Text(FText::AsNumber(Value, &FNumberFormattingOptions::DefaultNoGrouping()))
		.Style(&Style)
		.Justification(ETextJustify::Right)
		.SelectAllTextWhenFocused(true)
		.ClearKeyboardFocusOnCommit(false)
		.OnTextCommitted_Lambda([Weak](const FText& Text, ETextCommit::Type)
		{
			if (const TSharedPtr<SPersonalUIAmountBox> Self = Weak.Pin())
			{
				Self->Apply(ParseAmount(Text.ToString(), Self->MaxValue, Self->Value));
			}
		});
	Canvas->Add(SNew(SBox).Padding(PersonalUIScale::Units(Css(6.f, Step)), PersonalUIScale::Units(FMath::Max(0, NumberTop)), PersonalUIScale::Units(Css(6.f, Step)), 0.f)
		.VAlign(VAlign_Top)[Number.ToSharedRef()], NumberRect);
	ChildSlot[PersonalUIHit::Blocker(Canvas)];
}

void SPersonalUIAmountBox::Apply(int32 InValue)
{
	const int32 Clamped = FMath::Clamp(InValue, 1, FMath::Max(1, MaxValue));
	Value = Clamped;
	if (Slider && FMath::RoundToInt(Slider->GetValue()) != Clamped)
	{
		Slider->SetValue(float(Clamped));
	}
	if (Number && !Number->HasKeyboardFocus())
	{
		Number->SetText(FText::AsNumber(Clamped, &FNumberFormattingOptions::DefaultNoGrouping()));
	}
	OnChanged.ExecuteIfBound(Clamped);
}

void SPersonalUIAmountBox::SetValue(int32 InValue, int32 InMax)
{
	MaxValue = FMath::Max(1, InMax);
	Value = FMath::Clamp(InValue, 1, MaxValue);
	if (Slider && FMath::RoundToInt(Slider->GetValue()) != Value)
	{
		Slider->SetValue(float(Value));
	}
	if (Number && !Number->HasKeyboardFocus())
	{
		Number->SetText(FText::AsNumber(Value, &FNumberFormattingOptions::DefaultNoGrouping()));
	}
}

int32 SPersonalUIAmountBox::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// The split box's frame and the number field's low-profile input, as SPersonalUITargetBar draws them.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("targetbar_frame"), 0, 0, Size.X, Size.Y);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId + 1, AllottedGeometry, TEXT("input_low"), NumberRect.Min.X, NumberRect.Min.Y, NumberRect.Width(), NumberRect.Height());
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}
