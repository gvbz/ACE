#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"

/**
 * New interface, map build 2 (2026-12-04): coordinates as a link outside the chat (the Contracts page's Contact Location and Quest
 * Area). Drawn as the coordinate links in the chat rows, so a link looks the same in both places: his link blue (UACERetailTextBlock:
 * 0.18, 0.72, 1.0) with a line 1 px high under the text. Hover: lighter. Held: 1 css px lower and darker. It acts on release over it.
 * The text is the page's value text (bold, the text size).
 */
class SPersonalUICoordinateLink : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICoordinateLink) {}
		SLATE_ATTRIBUTE(FText, Text)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The link's colors: the chat rows' blue, lighter under the pointer, darker while held. */
	static FLinearColor Color(EPersonalUIPressLook Look);
	FLinearColor GetColor() const { return Color(GetLook()); }
	bool IsLowered() const { return GetLook() == EPersonalUIPressLook::Held; }
	FString GetText() const { return Text.Get(FText()).ToString(); }

	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override
	{
		// As over a link in a chat row.
		return FCursorReply::Cursor(EMouseCursor::Hand);
	}
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TAttribute<FText> Text;
	int32 Step = 100;
};
