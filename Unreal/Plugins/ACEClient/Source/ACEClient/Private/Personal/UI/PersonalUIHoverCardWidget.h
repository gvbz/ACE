#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Personal/UI/PersonalUIHoverCard.h"
#include "Styling/SlateBrush.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SLeafWidget.h"

struct FSlateFontInfo;

/**
 * New interface, Hover Descriptions: the card's widget. One leaf widget on the tooltip's ground inside the standards' thin brown
 * border (PersonalUIThinBorder, UI_Standards 3.3: the 1 px thin-line with its black outline, corners rounded at 2 px; gvbz,
 * 2026-12-14, in place of the tooltip's frame): 351 css px wide, as tall as its content, at the Interface Scale step. It holds the
 * card laid out (PersonalUIHoverCard::Lay) and paints that; nothing of it is worked out while it shows. SetCard lays a new card out
 * in place (the details arrived). It takes no clicks and never the hover from the slot under it.
 * Holding Shift (SetHeld, from PersonalUIHoverCardLive): while held the card is under the pointer like a window, so the pointer can
 * move onto it. A pointer move finds the part under it (a spell row, the Enchantments line: FLayout::Hots); when that part changes
 * OnHot is called, the part gets its light band, and the second window its owner gives (SetSide) is painted beside the card by this
 * widget (it has the card's border and sizes, and is never under the pointer). Nothing runs per frame.
 */
class SPersonalUIHoverCard : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIHoverCard)
		{
			_Visibility = EVisibility::HitTestInvisible;
		}
		/** The step to draw at (unset: the Interface Scale step now). */
		SLATE_ARGUMENT(TOptional<int32>, Step)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, const PersonalUIHoverCard::FCard& InCard);
	void SetCard(const PersonalUIHoverCard::FCard& InCard);

	/** Held with Shift: under the pointer, its hot parts live. Not held: as a tooltip, no hot part and no second window. */
	void SetHeld(bool bInHeld);
	bool IsHeld() const { return bHeld; }
	/** The hot part under the pointer (an index of GetLayout().Hots; INDEX_NONE: none). Setting another calls OnHot. */
	int32 GetHot() const { return Hot; }
	void SetHot(int32 InHot);
	/** The pointer at a point of the card (pixels; tests and the pointer's moves). */
	void PointerAt(FIntPoint Px);
	TFunction<void(int32 Hot)> OnHot;
	/** The second window: a spell's card, or the Enchantments window laid out, with its top left OffsetPx from the card's. */
	void SetSide(const PersonalUIHoverCard::FLayout& InLayout, const PersonalUIHoverCard::FIcon& InIcon, FIntPoint OffsetPx);
	void ClearSide();
	bool HasSide() const { return bSide; }
	const PersonalUIHoverCard::FLayout& GetSideLayout() const { return Side.Layout; }
	FIntPoint GetSideOffsetPx() const { return SideOffset; }
	int32 GetStep() const { return Step; }

	const PersonalUIHoverCard::FCard& GetCard() const { return Card; }
	const PersonalUIHoverCard::FLayout& GetLayout() const { return Main.Layout; }
	FIntPoint GetSizePx() const { return Main.Layout.Size; }
	/** How often the card was laid out, and how long the last time took (ms). */
	int32 GetBuildCount() const { return Builds; }
	double GetLastBuildMs() const { return LastBuildMs; }
	/** How often it was painted (tests, the cost line). */
	int32 GetPaintCount() const { return Paints; }
	/** What the card is of (the hover's bookkeeping). */
	int32 ItemGuid = 0;
	int32 SpellId = 0;

	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;

	/** A text's width in pixels as the card draws it at a step, and the font it is drawn with there. */
	static int32 MeasurePx(const FString& Text, PersonalUIHoverCard::EFont Font, int32 Step);
	static FSlateFontInfo FontAt(PersonalUIHoverCard::EFont Font, int32 Step);
	/** The card of a step laid out with the widget's own measure (tests, the cost line). */
	static PersonalUIHoverCard::FLayout LayAt(const PersonalUIHoverCard::FCard& Card, int32 Step);
	static PersonalUIHoverCard::FLayout LayEnchantmentsAt(const TArray<PersonalUIHoverCard::FEnchantLine>& Lines, int32 Step);
	/** The border's line width at a step (1 px from 80 to 120%), and the ground's box inside the border (pixels in a card Size large). */
	static int32 BorderPx(int32 Step);
	static FIntRect GroundPx(FIntPoint Size, int32 Step);

private:
	/** A layout with its pictures. Per op: its picture (an icon; a plate's own brush), null: none. A head icon has its underlay too. */
	struct FDrawn
	{
		PersonalUIHoverCard::FLayout Layout;
		TArray<const FSlateBrush*> Pictures;
		const FSlateBrush* HeadUnder = nullptr;
		TArray<TSharedPtr<FSlateBrush>> Plates;
	};
	void Resolve(FDrawn& Drawn, const PersonalUIHoverCard::FIcon& Icon) const;
	int32 PaintDrawn(const FDrawn& Drawn, FIntPoint Offset, int32 Band, const FGeometry& G, FSlateWindowElementList& Out, int32 LayerId, const FWidgetStyle& Style) const;

	PersonalUIHoverCard::FCard Card;
	FDrawn Main;
	int32 Step = 100;
	bool bHeld = false;
	int32 Hot = INDEX_NONE;
	bool bSide = false;
	FDrawn Side;
	FIntPoint SideOffset = FIntPoint::ZeroValue;
	/** The fonts at the step, by EFont. */
	TArray<FSlateFontInfo> Fonts;
	int32 Builds = 0;
	double LastBuildMs = 0.0;
	mutable int32 Paints = 0;
};

/** Where the card's pictures come from: the game's icons, or a test's. */
namespace PersonalUIHoverCardArt
{
	struct FArt
	{
		/** An item's icon and its underlay (the second may be null). */
		TFunction<const FSlateBrush*(const PersonalUIHoverCard::FIcon& Icon, const FSlateBrush*& OutUnder)> Item;
		TFunction<const FSlateBrush*(int32 SpellId)> Spell;
		/** 0 slashing, piercing, bludgeoning, fire, cold, acid, electric, 7 nether. */
		TFunction<const FSlateBrush*(int32 Protection)> Protection;
	};
	/** The game's: the Backpack's item art, the Spellbook's spell icons, and the protection spells found once by name. */
	FArt Now();
	void SetForTests(TOptional<FArt> Art);
	/** The spell whose icon marks a protection (the seven life magic protection spells, Nether Bolt for nether), by its name. */
	const TCHAR* ProtectionSpellName(int32 Protection);
	/** Its id in the spell table (found once; 0: not there). How many table rows the search read is logged once. */
	int32 ProtectionSpell(int32 Protection);
	/** Tests: the lookup of a spell's name (unset: the game's table), and forget the ids found. */
	void SetSpellNamesForTests(TFunction<FString(int32 SpellId)> NameOf);
	int32 NumSearches();
}
