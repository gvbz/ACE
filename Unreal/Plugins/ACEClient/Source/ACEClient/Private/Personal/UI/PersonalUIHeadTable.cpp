// New interface, plan 54: a table head that stays in place over scrolled rows (PersonalUIHeadTable.h).
#include "Personal/UI/PersonalUIHeadTable.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Widgets/SNullWidget.h"

namespace PersonalUIHeadTableData
{
	FGeometry HeadChildPx(const FGeometry& G, float X, float Y, float W, float H)
	{
		const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
		return G.MakeChild(FVector2D(W, H) / Scale, FSlateLayoutTransform(FVector2D(X, Y) / Scale));
	}
}

SPersonalUIHeadTable::SPersonalUIHeadTable()
	: Children(this)
{
}

void SPersonalUIHeadTable::Construct(const FArguments& InArgs)
{
	HeadPx = FMath::Max(0, InArgs._HeadPx);
	OffsetPx = InArgs._OffsetPx;
	Head = InArgs._Head ? InArgs._Head : SNullWidget::NullWidget;
	Rows = InArgs._Rows ? InArgs._Rows : SNullWidget::NullWidget;
	// The rows' own area: it clips them to its bounds (the room under the head) and moves them up by the scroll and the head.
	TWeakPtr<SPersonalUIHeadTable> Weak = SharedThis(this);
	RowsArea = SNew(SPersonalUIScrollArea).OffsetPx_Lambda([Weak]
		{
			const TSharedPtr<SPersonalUIHeadTable> T = Weak.Pin();
			return T ? T->Offset() + float(T->HeadPx) : 0.f;
		})
		[
			Rows.ToSharedRef()
		];
	// The rows first, the head over them.
	Children.Add(RowsArea.ToSharedRef());
	Children.Add(Head.ToSharedRef());
}

float SPersonalUIHeadTable::Offset() const
{
	// As the box's area moves the content (a whole pixel).
	return FMath::Max(0.f, FMath::RoundToFloat(OffsetPx.Get(0.f)));
}

void SPersonalUIHeadTable::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	using PersonalUIHeadTableData::HeadChildPx;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const float Top = Offset();
	const float Under = Top + float(HeadPx);
	if (ArrangedChildren.Accepts(RowsArea->GetVisibility()))
	{
		ArrangedChildren.AddWidget(FArrangedWidget(RowsArea.ToSharedRef(), HeadChildPx(AllottedGeometry, 0.f, Under, float(Size.X), FMath::Max(0.f, float(Size.Y) - Under))));
	}
	if (ArrangedChildren.Accepts(Head->GetVisibility()))
	{
		ArrangedChildren.AddWidget(FArrangedWidget(Head.ToSharedRef(), HeadChildPx(AllottedGeometry, 0.f, Top, float(Size.X), float(HeadPx))));
	}
}

FVector2D SPersonalUIHeadTable::ComputeDesiredSize(float) const
{
	// The whole content: the rows' widget has the head's room at its top.
	return Rows ? Rows->GetDesiredSize() : FVector2D::ZeroVector;
}
