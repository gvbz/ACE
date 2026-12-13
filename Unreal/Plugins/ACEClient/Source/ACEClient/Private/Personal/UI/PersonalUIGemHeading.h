#pragma once

#include "CoreMinimal.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SPanel.h"

/** A gem of a title line. */
struct FPersonalUIHeadingGemSpec
{
	FString Symbol;
	/** Set: a toggle gem; it shows the gems' on look while this is true. */
	TAttribute<bool> On;
	/** Set: whether the gem can be used. */
	TAttribute<bool> Enabled;
	FSimpleDelegate OnClicked;
	/** The wiki window (2026-12-05). Set: the gem is on the line only while this is true; while it is not, the line is as without it. */
	TAttribute<bool> Shown;
};

/**
 * New interface, map build 2 (2026-12-04; standards 3.10): a title line with gems, following the Backpack page as built
 * (SPersonalUIHeading with inset gems): the gold diamond, the name in gold-100, the line, the gems on it 10 css px apart (pitch 38),
 * and the line running on past the last gem and fading out. Unlike the Backpack's heading it takes its width from the frame being
 * drawn, so a page that is sized moves the gems in place.
 *
 * The gems are the built small gem (SPersonalUIGem) as everywhere else: the gold gem with its usual hover, held and on looks while
 * it can be used, the not-available body only when it cannot.
 *
 * TailCss: the line's length after the last gem (the gems sit toward the right end). LeadCss, when 0 or more, puts the gems that
 * far after the name instead, with the line running on to the heading's end (a short line with one gem: the Map page's Destination).
 */
class SPersonalUIGemHeading : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIGemHeading)
		: _TailCss(100)
		, _LeadCss(-1)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(FText, Text)
		SLATE_ARGUMENT(TArray<FPersonalUIHeadingGemSpec>, Gems)
		SLATE_ARGUMENT(int32, TailCss)
		SLATE_ARGUMENT(int32, LeadCss)
		/** The wiki window: the gems' places on the line, left to right, as indices into Gems (empty: the list's own order). */
		SLATE_ARGUMENT(TArray<int32>, Order)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	SPersonalUIGemHeading();
	void Construct(const FArguments& InArgs);
	const TArray<TSharedPtr<SPersonalUIGem>>& GetGems() const { return GemWidgets; }
	/** The wiki window: the gems that are on the line only at times (FPersonalUIHeadingGemSpec::Shown), in the list's order. GetGems holds the others. */
	const TArray<TSharedPtr<SPersonalUIGem>>& GetExtraGems() const { return ExtraGems; }
	bool IsExtraGemShown(int32 Index) const;
	/** Their left edges in pixels for a heading this wide (a gem that is not shown takes no place; its value is not used). */
	TArray<int32> ExtraGemLeftsPx(int32 WidthPx) const;
	/** The gems' left edges in pixels for a heading this wide (the line's own gems, as GetGems). */
	TArray<int32> GemLeftsPx(int32 WidthPx) const;
	int32 LineLeftPx() const { return LineLeft; }

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSlotlessChildren<SWidget> Children;
	TSharedPtr<SWidget> Name;
	TArray<TSharedPtr<SPersonalUIGem>> GemWidgets;
	/** The wiki window: the gems shown only at times; every gem in the order given, with its Shown attribute (unset: always). */
	TArray<TSharedPtr<SPersonalUIGem>> ExtraGems;
	TArray<TSharedPtr<SPersonalUIGem>> AllGems;
	TArray<TAttribute<bool>> AllShown;
	bool IsShownAt(int32 Index) const;
	TArray<int32> AllLeftsPx(int32 WidthPx) const;
	int32 Step = 100;
	int32 HeightPx = 0;
	int32 NameLeft = 0;
	int32 NameWidth = 0;
	int32 LineLeft = 0;
	int32 TailPx = 0;
	int32 LeadPx = -1;
	/** The gems' indices by place, left to right. */
	TArray<int32> Order;
};
