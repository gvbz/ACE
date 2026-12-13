#include "Personal/UI/PersonalUIGemHeading.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIGemHeadingData
{
	FGeometry ChildPx(const FGeometry& G, float X, float Y, float W, float H)
	{
		const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
		return G.MakeChild(FVector2D(W, H) / Scale, FSlateLayoutTransform(FVector2D(X, Y) / Scale));
	}
}

SPersonalUIGemHeading::SPersonalUIGemHeading()
	: Children(this)
{
}

void SPersonalUIGemHeading::Construct(const FArguments& InArgs)
{
	Step = PersonalUIScale::Step();
	const PersonalUIFonts::FSpec Spec = PersonalUIFonts::Section();
	HeightPx = PersonalUIFonts::LineHeightPx(Spec, Step);
	// As SPersonalUIHeading: the marker (7 css px), space-3, the name, space-3, the line.
	const int32 Gap = PersonalUIScale::Px(PersonalUISizes::ESize::Space3);
	NameLeft = PersonalUISizes::CssPx(7.f, Step) + Gap;
	NameWidth = PersonalUIFonts::WidthPx(InArgs._Text.ToString(), Spec, Step);
	LineLeft = NameLeft + NameWidth + Gap;
	TailPx = PersonalUISizes::CssPx(float(FMath::Max(0, InArgs._TailCss)), Step);
	LeadPx = InArgs._LeadCss >= 0 ? PersonalUISizes::CssPx(float(InArgs._LeadCss), Step) : -1;
	Name = SNew(SBox).Visibility(EVisibility::HitTestInvisible).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(PersonalUIFonts::LineTopPx(HeightPx, Spec, Step)), 0.f, 0.f)
		[
			SNew(STextBlock).Text(InArgs._Text).Font(PersonalUIFonts::Font(Spec)).ColorAndOpacity(FSlateColor(PersonalUIText::Gold100()))
		];
	Children.Add(Name.ToSharedRef());
	// The places: the given order when it names every gem once, else the list's own.
	Order = InArgs._Order;
	bool bOrderOk = Order.Num() == InArgs._Gems.Num();
	for (int32 I = 0; bOrderOk && I < InArgs._Gems.Num(); ++I)
	{
		bOrderOk = Order.Contains(I);
	}
	if (!bOrderOk)
	{
		Order.Reset();
		for (int32 I = 0; I < InArgs._Gems.Num(); ++I)
		{
			Order.Add(I);
		}
	}
	for (const FPersonalUIHeadingGemSpec& Gem : InArgs._Gems)
	{
		// The built small gem. A gem with a state is a toggle gem whose state is the spec's; its click does the change.
		TSharedPtr<SPersonalUIGem> G;
		SAssignNew(G, SPersonalUIGem).Symbol(Gem.Symbol).bSmall(true).bToggle(Gem.On.IsSet()).bOn(Gem.On).OnClicked(Gem.OnClicked).ForceLook(InArgs._ForceLook)
			.IsEnabled(Gem.Enabled.IsSet() ? Gem.Enabled : TAttribute<bool>(true));
		if (Gem.Shown.IsSet())
		{
			// A gem that is there only at times (the wiki gem): kept apart from the line's own gems, shown by its attribute.
			const TAttribute<bool> Shown = Gem.Shown;
			G->SetVisibility(TAttribute<EVisibility>::CreateLambda([Shown] { return Shown.Get() ? EVisibility::Visible : EVisibility::Collapsed; }));
			ExtraGems.Add(G);
		}
		else
		{
			GemWidgets.Add(G);
		}
		AllGems.Add(G);
		AllShown.Add(Gem.Shown);
		Children.Add(G.ToSharedRef());
	}
}

bool SPersonalUIGemHeading::IsShownAt(int32 Index) const
{
	// The attribute itself, not the widget's visibility (which Slate reads only at a layout pass).
	return AllShown.IsValidIndex(Index) && (!AllShown[Index].IsSet() || AllShown[Index].Get());
}

bool SPersonalUIGemHeading::IsExtraGemShown(int32 Index) const
{
	return ExtraGems.IsValidIndex(Index) && IsShownAt(AllGems.IndexOfByKey(ExtraGems[Index]));
}

TArray<int32> SPersonalUIGemHeading::GemLeftsPx(int32 WidthPx) const
{
	const TArray<int32> All = AllLeftsPx(WidthPx);
	TArray<int32> Lefts;
	for (const TSharedPtr<SPersonalUIGem>& Gem : GemWidgets)
	{
		Lefts.Add(All[AllGems.IndexOfByKey(Gem)]);
	}
	return Lefts;
}

TArray<int32> SPersonalUIGemHeading::ExtraGemLeftsPx(int32 WidthPx) const
{
	const TArray<int32> All = AllLeftsPx(WidthPx);
	TArray<int32> Lefts;
	for (const TSharedPtr<SPersonalUIGem>& Gem : ExtraGems)
	{
		Lefts.Add(All[AllGems.IndexOfByKey(Gem)]);
	}
	return Lefts;
}

TArray<int32> SPersonalUIGemHeading::AllLeftsPx(int32 WidthPx) const
{
	// By place (Order), the answer by the gem's index in the list given.
	const int32 GemPx = PersonalUIScale::Px(PersonalUISizes::ESize::GemSmall);
	const int32 Between = PersonalUISizes::CssPx(10.f, Step);
	TArray<int32> Lefts;
	Lefts.Init(0, AllGems.Num());
	if (LeadPx >= 0)
	{
		int32 Left = LineLeft + LeadPx;
		for (int32 Place = 0; Place < Order.Num(); ++Place)
		{
			const int32 I = Order[Place];
			Lefts[I] = Left;
			Left += IsShownAt(I) ? GemPx + Between : 0;
		}
		return Lefts;
	}
	int32 Right = WidthPx - TailPx;
	for (int32 Place = Order.Num() - 1; Place >= 0; --Place)
	{
		const int32 I = Order[Place];
		Lefts[I] = Right - GemPx;
		Right -= IsShownAt(I) ? GemPx + Between : 0;
	}
	return Lefts;
}

void SPersonalUIGemHeading::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	using PersonalUIGemHeadingData::ChildPx;
	// Places from the frame being drawn (standards 3.8), not from a kept size.
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	if (ArrangedChildren.Accepts(Name->GetVisibility()))
	{
		ArrangedChildren.AddWidget(FArrangedWidget(Name.ToSharedRef(), ChildPx(AllottedGeometry, float(NameLeft), 0.f, float(NameWidth + PersonalUISizes::CssPx(4.f, Step)), float(HeightPx))));
	}
	const int32 GemPx = PersonalUIScale::Px(PersonalUISizes::ESize::GemSmall);
	const TArray<int32> Lefts = AllLeftsPx(Size.X);
	for (int32 I = 0; I < AllGems.Num(); ++I)
	{
		if (IsShownAt(I) && ArrangedChildren.Accepts(AllGems[I]->GetVisibility()))
		{
			ArrangedChildren.AddWidget(FArrangedWidget(AllGems[I].ToSharedRef(), ChildPx(AllottedGeometry, float(Lefts[I]), float((HeightPx - GemPx) / 2), float(GemPx), float(GemPx))));
		}
	}
}

FVector2D SPersonalUIGemHeading::ComputeDesiredSize(float) const
{
	return FVector2D(PersonalUIScale::Units(LineLeft + TailPx), PersonalUIScale::Units(HeightPx));
}

int32 SPersonalUIGemHeading::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const FIntPoint Px = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId, AllottedGeometry, TEXT("heading_marker"), 0, 0, PersonalUISizes::CssPx(7.f, Step), Px.Y);
	const int32 Line = PersonalUISizes::CssPx(2.f, Step);
	const int32 Y = (Px.Y - Line) / 2;
	const int32 GemPx = PersonalUIScale::Px(PersonalUISizes::ESize::GemSmall);
	const TArray<int32> Lefts = AllLeftsPx(Px.X);
	// The plain line under the gems to the last gem's end, then the tail that fades out to the heading's end (as the Backpack's).
	int32 LastShown = INDEX_NONE;
	for (int32 Place = Order.Num() - 1; Place >= 0 && LastShown == INDEX_NONE; --Place)
	{
		LastShown = IsShownAt(Order[Place]) ? Order[Place] : INDEX_NONE;
	}
	const int32 TailLeft = LastShown != INDEX_NONE ? FMath::Clamp(Lefts[LastShown] + GemPx, LineLeft, Px.X) : LineLeft;
	if (TailLeft > LineLeft)
	{
		PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("hairline"), LineLeft, Y, TailLeft - LineLeft, Line);
	}
	if (Px.X > TailLeft)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, float(TailLeft), float(Y), float(Px.X - TailLeft), float(Line)), Style.GetBrush(TEXT("heading_line")));
	}
	return SPanel::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}
