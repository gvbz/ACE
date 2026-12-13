#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Styling/SlateBrush.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUIPluginBarWidget;
class SPersonalUIPopupAnchor;
class SPersonalUIPxCanvas;
class SPersonalUIWindowButton;
class UTexture2D;

/**
 * New interface, the plugin bar's widgets (PersonalUIPluginBar.h).
 * Layout, in css px at 100% (every size a whole pixel at each step by the size table):
 * - The frame outside the box: the thin line and the dark edge, 1 css px each (the Shortcut Menu's).
 * - Horizontal: 8 left of the first slot, the slots (40, 2 apart), 4, the button column (Minimize above Pin, 24 each, 2 apart), 3 right
 *   of it. Across: the larger of 8 + 40 + 8 and 3 + 50 + 3 (56 at 100%); the slots and the column centered on it.
 * - Vertical: the same turned: the slots in a column, the buttons side by side under them (Minimize left of Pin).
 * - Minimized: only the frame and the two buttons, 3 around them. Fixes A: minimized and pinned, Minimize alone stays visible in its
 *   place (no frame, no Pin) and takes its press; the rest of the window's rectangle goes to the world.
 * The slots read the open state as they paint, so an open or a close builds nothing.
 */
namespace PersonalUIPluginBarWidgets
{
	/** The frame outside the box at a step. */
	int32 FramePx(int32 Step);
	/** The icon's box, 32 css px. */
	int32 IconPx(int32 Step);

	struct FLayoutPx
	{
		/** The whole window, the frame included. */
		FIntPoint Size = FIntPoint::ZeroValue;
		/** Inside the frame (the ground). */
		FIntRect Box;
		/** One per entry shown (none while minimized). */
		TArray<FIntRect> Slots;
		/** The slots and the gaps between them. */
		FIntRect SlotRun;
		FIntRect Minimize;
		FIntRect Pin;
	};
	FLayoutPx Layout(int32 Step, int32 Entries, bool bHorizontal, bool bMinimized);

	/** The open outline: gold-300 (#e0c77e), 2 css px, just inside the slot line. */
	FLinearColor OpenColor();
	int32 OpenWidthPx(int32 Step);
}

/**
 * One entry of the bar: the Shortcut Menu's slot look with the entry's icon, and the gold outline while its window is open. A click opens or
 * closes the entry's window (PersonalUIPluginBar::Click); a drag is his reorder drag, under his rule; a right click does nothing; the
 * tooltip (the entry's name in the own tooltip) after half a second.
 */
class SPersonalUIPluginSlot : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIPluginSlot) {}
		SLATE_ARGUMENT(FString, Id)
		SLATE_ARGUMENT(TWeakPtr<SPersonalUIPluginBarWidget>, Bar)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	const FString& GetId() const { return Id; }
	/** Tests: the tooltip as the hover wait shows it. */
	void ShowTipForTests();
	/** The entry's window is open now (the source's state as the slot paints). */
	bool IsOpenNow() const;
	FName GetPieceName() const;
	/** The entry's PNG, or null for the built-in emblem (a child widget). */
	UTexture2D* GetTexture() const { return Texture.Get(); }

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void ReadIcon();
	FString Id;
	TWeakPtr<SPersonalUIPluginBarWidget> Bar;
	double HoverSince = -1.0;
	FVector2D LastCursor = FVector2D::ZeroVector;
	TWeakObjectPtr<UTexture2D> Texture;
	FSlateBrush Brush;
	double NextIconRead = 0.0;
	TSharedPtr<SWidget> Emblem;
};

/** The bar's content: its look, the slots, the two window buttons and the tooltip anchor. Built again when the entries change. */
class SPersonalUIPluginBarWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIPluginBarWidget)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceButtonLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	static TSharedPtr<SPersonalUIPluginBarWidget> FindIn(const TSharedPtr<SWidget>& Content);

	bool IsChromeShown() const;
	const PersonalUIPluginBarWidgets::FLayoutPx& GetLayout() const { return L; }
	const TArray<TSharedPtr<SPersonalUIPluginSlot>>& GetSlots() const { return Slots; }
	TSharedPtr<SPersonalUIPluginSlot> FindSlot(const FString& Id) const;
	TSharedPtr<SPersonalUIWindowButton> GetMinimizeButton() const { return MinimizeButton; }
	TSharedPtr<SPersonalUIWindowButton> GetPinButton() const { return PinButton; }
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	/** The own tooltip with an entry's name (the name only), at the tooltips' place from a point (desktop pixels). */
	void ShowTip(const FString& Id, FVector2D Absolute);
	void CloseTip();
	/** The open tooltip's title (tests), empty when none. */
	FString GetOpenTipTitle() const { return OpenTip; }
	/** Fixes A: Minimize shows now: with the frame, and also without it (pinned) while the bar is minimized. */
	bool IsMinimizeShown() const;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Build();

	TOptional<EPersonalUIPressLook> ForceButtonLook;
	int32 BuiltStep = 0;
	int32 BuiltGeneration = -1;
	PersonalUIPluginBarWidgets::FLayoutPx L;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SWidget> Blocker;
	TSharedPtr<SWidget> RunBlocker;
	TSharedPtr<SPersonalUIWindowButton> MinimizeButton;
	TSharedPtr<SPersonalUIWindowButton> PinButton;
	TArray<TSharedPtr<SPersonalUIPluginSlot>> Slots;
	FString OpenTip;
};
