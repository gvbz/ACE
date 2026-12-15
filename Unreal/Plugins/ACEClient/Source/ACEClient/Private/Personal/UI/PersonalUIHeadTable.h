#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SPanel.h"

class SPersonalUIScrollArea;

/**
 * Plan 54 (Settings, Chat): a table whose head stays in place while its rows scroll, inside an SPersonalUIScrollBox as it is built. It is
 * the box's content, as tall as the head and the rows together; the box scrolls it by its offset. The head is put down by that offset,
 * so it stays at the box's top, and the rows are drawn only under the head (a clip from the head's bottom line), so a row scrolled up
 * goes under the head and is gone. The box's scrollbar runs the box's whole height, the head's too.
 * - Head: a widget HeadPx high, at the content's top.
 * - Rows: a widget as tall as the whole content, its rows from HeadPx down (one place for every piece: content pixels).
 * - OffsetPx: the scroll box's offset (GetOffsetPx).
 */
class SPersonalUIHeadTable : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIHeadTable) : _HeadPx(0) {}
		SLATE_ARGUMENT(int32, HeadPx)
		SLATE_ARGUMENT(TSharedPtr<SWidget>, Head)
		SLATE_ARGUMENT(TSharedPtr<SWidget>, Rows)
		SLATE_ATTRIBUTE(float, OffsetPx)
	SLATE_END_ARGS()

	SPersonalUIHeadTable();
	void Construct(const FArguments& InArgs);
	int32 GetHeadPx() const { return HeadPx; }

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }

private:
	float Offset() const;
	TSlotlessChildren<SWidget> Children;
	TSharedPtr<SPersonalUIScrollArea> RowsArea;
	TSharedPtr<SWidget> Head;
	TSharedPtr<SWidget> Rows;
	TAttribute<float> OffsetPx;
	int32 HeadPx = 0;
};
