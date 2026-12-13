#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SPanel.h"
#include "Personal/UI/PersonalUIControls.h"

class SPersonalUIItemSlot;
class SPersonalUIPxCanvas;
class SPersonalUIScrollbar;
class SPersonalUISlider;
class SPersonalUICloseBox;
class SEditableText;
struct FPersonalUIMenuItem;
struct FACEWorldObject;

/**
 * New interface, server windows run 2 (2026-11-30): pieces the vendor, trade and salvage windows share.
 * - SPersonalUIServerRow: one row of item slots in a list box (list_box), 42 css px apart from 4,4 in it, the horizontal scrollbar
 *   along its foot (bBar), the wheel scrolling three slots a notch; as the loot window's item row.
 * - SPersonalUIServerFloat: a content and one piece floating over it at a point on screen (the vendor's amount box); unlike a
 *   menu, a press does not close it.
 * - SPersonalUIAmountBox: the amount box (gvbz's sheet Vendor_amount.png, A): the Backpack's split box without Split (the item's
 *   name, the close box, the slider, the number field), 294 by 63 css px.
 * - ExamineMenu: the one-row menu (Examine) a right click on an item in these windows opens (Item_ExamineMenu.png).
 */
struct FPersonalUIRowSlot
{
	int32 Guid = 0;
	FString Tip;
	int32 Count = 0;
	const FSlateBrush* Icon = nullptr;
	const FSlateBrush* Under = nullptr;
};

namespace PersonalUIServerRow
{
	/** An item's slot content as the Backpack draws it (icon, underlay, stack count, tooltip), from the client's object. */
	FPersonalUIRowSlot SlotFor(const FACEWorldObject& Obj, int32 Count = -1);
	/** The one-row Examine menu: Examine asks the server for the item's appraisal (the examine window shows it). */
	TArray<FPersonalUIMenuItem> ExamineMenu(int32 Guid, TFunction<void(int32)> Examine);
	/** The examine request in the game (the item selected and identified, as retail's right click). */
	void ExamineInGame(int32 Guid);
	/** Ctrl and Shift held now (the press of a slot). */
	void Modifiers(bool& bCtrl, bool& bShift);
}

DECLARE_DELEGATE_OneParam(FOnPersonalUIGuid, int32);
DECLARE_DELEGATE_TwoParams(FOnPersonalUIGuidPoint, int32, FVector2D);

class SPersonalUIServerRow : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIServerRow)
		: _WidthCss(872)
		, _MinSlots(1)
		, _bBar(true)
		, _FitSlots(0)
		{}
		/** The box's width in css px; its height: 62 with the bar, 48 without. */
		SLATE_ARGUMENT(int32, WidthCss)
		SLATE_ARGUMENT(TArray<FPersonalUIRowSlot>, Slots)
		/** At least this many slots are drawn (the rest empty). */
		SLATE_ARGUMENT(int32, MinSlots)
		SLATE_ARGUMENT(bool, bBar)
		/** Audit fixes 2: above 0, the box is exactly as wide as this many whole slots need (WidthPxForSlots) and WidthCss is not used. */
		SLATE_ARGUMENT(int32, FitSlots)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_ARGUMENT(TOptional<FVector2D>, ForceThumbCss)
		/** The item drawn selected (its blue marker). */
		SLATE_ARGUMENT(TFunction<bool(int32)>, IsSelected)
		SLATE_EVENT(FOnPersonalUIGuid, OnClicked)
		SLATE_EVENT(FOnPersonalUIGuid, OnDoubleClicked)
		SLATE_EVENT(FOnPersonalUIGuidPoint, OnRightClicked)
		SLATE_EVENT(FOnPersonalUIGuidPoint, OnDragBegun)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The pieces (tests and pictures). */
	int32 NumSlots() const { return SlotWidgets.Num(); }
	TSharedPtr<SPersonalUIItemSlot> GetSlot(int32 Index) const { return SlotWidgets.IsValidIndex(Index) ? SlotWidgets[Index] : nullptr; }
	TSharedPtr<SPersonalUIItemSlot> FindSlot(int32 Guid) const;
	/** The item's slot has its middle inside the row's view (not scrolled out of it). */
	bool IsSlotInView(int32 Guid) const;
	TSharedPtr<SPersonalUIScrollbar> GetBar() const { return Bar; }
	float GetOffsetPx() const { return OffsetPx; }
	void SetOffsetPx(float Px);
	/** The point (desktop pixels) is on the box. */
	bool IsOver(FVector2D Absolute) const;
	/** Its height in pixels at a step. */
	static int32 HeightPx(bool bBar, int32 Step);
	/** The box's width in pixels at a step that shows this many whole slots and nothing more (the slots, 2 between them, 4 at each side). */
	static int32 WidthPxForSlots(int32 Slots, int32 Step);
	/** The slots' view and the slots' whole length, in pixels (the row scrolls when the length is more). */
	int32 GetViewPx() const { return ViewPx; }
	int32 GetContentPx() const { return ContentPx; }

	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TArray<TSharedPtr<SPersonalUIItemSlot>> SlotWidgets;
	TArray<int32> SlotGuids;
	TSharedPtr<SPersonalUIScrollbar> Bar;
	float OffsetPx = 0.f;
	int32 ContentPx = 0;
	int32 ViewPx = 0;
	int32 PitchPx = 42;
	int32 SlotSizePx = 40;
};

class SPersonalUIServerFloat : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIServerFloat)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	SPersonalUIServerFloat();
	void Construct(const FArguments& InArgs);
	/** Shows the piece with its top left at a point (desktop pixels), kept on screen. */
	void Show(const TSharedRef<SWidget>& Piece, FVector2D AbsoluteAt);
	void Hide();
	bool IsShown() const { return Piece.IsValid(); }
	TSharedPtr<SWidget> GetPiece() const { return Piece; }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual bool ComputeVolatility() const override { return SPanel::ComputeVolatility() || IsShown(); }

private:
	TSlotlessChildren<SWidget> Children;
	TSharedPtr<SWidget> Content;
	TSharedPtr<SWidget> Piece;
	FVector2D AbsoluteAt = FVector2D::ZeroVector;
	FVector2D LocalPos = FVector2D::ZeroVector;
};

class SPersonalUIAmountBox : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIAmountBox) : _Value(1), _MaxValue(1) {}
		SLATE_ARGUMENT(FString, Name)
		SLATE_ARGUMENT(int32, Value)
		SLATE_ARGUMENT(int32, MaxValue)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** The amount changed (the slider, or the number field with Enter or when left). */
		SLATE_EVENT(FOnPersonalUIIndex, OnChanged)
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	int32 GetValue() const { return Value; }
	/** Follows the amount from outside (the slider and the field; the field not while it is typed in). */
	void SetValue(int32 InValue, int32 InMax);
	TSharedPtr<SPersonalUISlider> GetSlider() const { return Slider; }
	TSharedPtr<SEditableText> GetNumber() const { return Number; }
	TSharedPtr<SWidget> GetCloseBox() const { return CloseBox; }
	/** Its size in pixels at a step (the split box's: 294 by 63 css px). */
	static FIntPoint SizePx(int32 Step);
	/** The number field's text applied: the amount within 1 and the limit (a wrong text keeps the last amount). */
	static int32 ParseAmount(const FString& Text, int32 Max, int32 Last);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Apply(int32 InValue);
	int32 Value = 1;
	int32 MaxValue = 1;
	FIntRect NumberRect;
	FOnPersonalUIIndex OnChanged;
	TSharedPtr<SPersonalUISlider> Slider;
	TSharedPtr<SEditableText> Number;
	TSharedPtr<SWidget> CloseBox;
};
