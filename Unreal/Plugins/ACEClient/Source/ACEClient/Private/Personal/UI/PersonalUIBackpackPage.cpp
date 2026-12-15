#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIBackpackSort.h"
#include "Personal/UI/PersonalUIPageArea.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "Personal/UI/PersonalUIBackpackModelBox.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISelfRatings.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Brushes/SlateColorBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/App.h"
#include "Personal/UI/PersonalUIAutopackWindow.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIGlobalInventoryWindow.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUISizes::ESize;
using PersonalUIScale::Units;

namespace PersonalUIBackpackPageData
{
	// The page in css px, from its top left (the palette's MenuWindow card; backpack_rects.json less the page's place 52,94).
	// 2026-11-28: the page is 872 wide (the thin frame). The left part keeps its place; Ratings, the target box and the pack list
	// take the 4 more; what is right of them keeps its distance from the page's right edge (PageW, the page's width).
	constexpr float PageW = SPersonalUIBackpackPage::WidthCss;
	constexpr float Pad = FPersonalUIPageArea::PadCss;
	constexpr float ModelW = 190.f, ModelH = 245.f;
	constexpr float EquipX = 222.f;
	// 2026-11-27 (gvbz): four ratings (Health removed) in value rows of 28 css px; the target row moves up by the row that went.
	constexpr float RatingsX = 508.f, RatingsW = PageW - 622.f, RatingsRowsY = 44.f, RatingRowH = float(PersonalUISizes::ValueRowCss), RatingsTail = 22.f;
	constexpr float TargetGemY = 164.f, TargetBoxX = 544.f, TargetBoxY = 165.f, TargetBoxW = PageW - 674.f, TargetBoxH = 26.f;
	// Autopack (2026-12-08): five large gems, right-justified as the four were (the first one pitch further left).
	constexpr float LargeGemX = PageW - 310.f, LargeGemY = 223.f, LargeGemStep = 48.f;
	constexpr float MeterX = PageW - 98.f, MeterY = 25.f, MeterW = 18.f, MeterH = 158.f, MeterValueGap = 5.f;
	// The packs column is 50 wide at the page's right edge; a slot, 3, and the 6 wide meter are centered in it.
	constexpr float ColumnX = PageW - 65.5f, ColumnStep = 46.f, PackMeterGap = 3.f, PackMeterW = 6.f;
	// The pack list fills its column: it ends on the page's bottom line (the spacing rule, FPersonalUIPageArea), at every height.
	constexpr float ListX = 16.f, ListY = 275.f, ListW = PageW - 96.f, ListH = SPersonalUIBackpackPage::HeightCss - Pad - ListY;
	constexpr float ListPadX = 10.f, ListPadTop = 12.f, BlockGap = 10.f, BlockW = ListW - 34.f, BlockTail = 110.f;

	/**
	 * The page's height in pixels at its normal size: the main menu window's body on Backpack (its inside less the section row, in
	 * whole pixels), not 650 css px rounded on its own, so the pack list ends on the bottom line at every step (2026-11-28).
	 */
	int32 PageHeightPx(int32 Step)
	{
		return FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Backpack")), Step).Y;
	}

	/** The pack list's height in pixels at the normal size: from its top down to the bottom line (16 css px above the page's foot). */
	int32 ListHeightPx(int32 Step)
	{
		return PageHeightPx(Step) - PersonalUISizes::CssPx(Pad, Step) - PersonalUISizes::CssPx(ListY, Step);
	}

	const FSlateBrush* White()
	{
		static const FSlateColorBrush Brush(FLinearColor::White);
		return &Brush;
	}

	FLinearColor Rgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor C(FColor(R, G, B));
		C.A = A;
		return C;
	}

	FLinearColor Black(float A)
	{
		return FLinearColor(0.f, 0.f, 0.f, A);
	}

	void Fill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float X, float Y, float W, float H, const FLinearColor& Color)
	{
		if (W > 0.f && H > 0.f)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, X, Y, W, H), White(), ESlateDrawEffect::None, Color);
		}
	}

	/** A ring T pixels wide just outside a box (a css box-shadow with no blur). */
	void Ring(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float X, float Y, float W, float H, float T, const FLinearColor& Color)
	{
		Fill(Out, Layer, G, X - T, Y - T, W + 2 * T, T, Color);
		Fill(Out, Layer, G, X - T, Y + H, W + 2 * T, T, Color);
		Fill(Out, Layer, G, X - T, Y, T, H, Color);
		Fill(Out, Layer, G, X + W, Y, T, H, Color);
	}

	/** The gold bevel of the palette's meters: lit at the top and left, dark at the right and bottom, T pixels wide, inside the box. */
	void Bevel(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, float W, float H, float T)
	{
		Fill(Out, Layer, G, 0.f, 0.f, W, T, Rgb(0xBA, 0x9C, 0x5D));
		Fill(Out, Layer, G, 0.f, H - T, W, T, Rgb(0x61, 0x36, 0x10));
		Fill(Out, Layer, G, 0.f, T, T, H - 2 * T, Rgb(0xAB, 0x8B, 0x51));
		Fill(Out, Layer, G, W - T, T, T, H - 2 * T, Rgb(0x81, 0x4C, 0x17));
	}

	using FPaint = TFunction<void(FSlateWindowElementList&, int32, const FGeometry&, FIntPoint)>;

	/** A piece drawn by code. It takes no press: the page under it does. */
	class SPainted : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPainted)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, FPaint InPaint)
		{
			Paint = MoveTemp(InPaint);
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
			FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			if (Paint)
			{
				Paint(OutDrawElements, LayerId, AllottedGeometry, PersonalUIPaint::SizePx(AllottedGeometry));
			}
			return LayerId + 3;
		}

	private:
		FPaint Paint;
	};

	/** One line of text in its CSS line box (the box is LineHeightPx high; the glyphs sit in it as CSS half-leads them). */
	TSharedRef<SBox> LineBox(const FString& Text, const PersonalUIFonts::FSpec& Spec, const FLinearColor& Color, int32 Step, EHorizontalAlignment Align = HAlign_Left)
	{
		const int32 H = PersonalUIFonts::LineHeightPx(Spec, Step);
		return SNew(SBox)
			.Visibility(EVisibility::HitTestInvisible)
			.HAlign(Align)
			.VAlign(VAlign_Top)
			.Padding(0.f, Units(PersonalUIFonts::LineTopPx(H, Spec, Step)), 0.f, 0.f)
			[
				SNew(STextBlock).Text(FText::FromString(Text)).Font(PersonalUIFonts::Font(Spec)).ColorAndOpacity(FSlateColor(Color))
			];
	}

	PersonalUIFonts::FSpec BodyBold()
	{
		return {true, float(PersonalUISizes::TextCss), float(PersonalUISizes::TextLineCss), 0.015f};
	}

	/**
	 * Stage D3: the pack list's ground. A left click there that no slot took (between the blocks, under the last one) clears the
	 * selection; the wheel goes on to the scroll box.
	 */
	class SListGround : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SListGround) {}
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			ChildSlot[InArgs._Content.Widget];
		}
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override
		{
			bDown = Event.GetEffectingButton() == EKeys::LeftMouseButton;
			return bDown ? FReply::Handled() : FReply::Unhandled();
		}
		virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !bDown)
			{
				return FReply::Unhandled();
			}
			bDown = false;
			if (Geometry.IsUnderLocation(Event.GetScreenSpacePosition()))
			{
				PersonalUIBackpack::EmptyClicked();
			}
			return FReply::Handled();
		}

	private:
		bool bDown = false;
	};

	bool Ctrl()
	{
		return FSlateApplication::IsInitialized() && FSlateApplication::Get().GetModifierKeys().IsControlDown();
	}

	bool Shift()
	{
		return FSlateApplication::IsInitialized() && FSlateApplication::Get().GetModifierKeys().IsShiftDown();
	}

	/** .ac-meter__value: bold 13/16. */
	PersonalUIFonts::FSpec MeterValue()
	{
		return {true, 13.f, 16.f, 0.f};
	}
}

// The helpers above are used inside each function (a file-wide using would reach the files a unity build puts after this one).

// ---------------------------------------------------------------------------------------------------------------------------
// Pixel canvas

void SPersonalUIPxCanvas::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIBackpackPageData;
	SetVisibility(InArgs._Visibility);
}

void SPersonalUIPxCanvas::SetSizePx(FIntPoint InSize)
{
	using namespace PersonalUIBackpackPageData;
	SizePx = InSize;
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIPxCanvas::Add(const TSharedRef<SWidget>& Widget, FIntRect RectPx)
{
	using namespace PersonalUIBackpackPageData;
	Children.Add(Widget);
	Rects.Add(RectPx);
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIPxCanvas::AddOnTop(const TSharedRef<SWidget>& Widget, FIntRect RectPx)
{
	using namespace PersonalUIBackpackPageData;
	Add(Widget, RectPx);
	OnTop.Add(&Widget.Get());
}

void SPersonalUIPxCanvas::AddUnder(const TSharedRef<SWidget>& Widget, FIntRect RectPx)
{
	Add(Widget, RectPx);
	Under.Add(&Widget.Get());
}

int32 SPersonalUIPxCanvas::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIBackpackPageData;
	if (OnTop.IsEmpty() && Under.IsEmpty())
	{
		return SPanel::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	}
	// As SPanel: every child from the same layer; the children under first, the others from above the highest layer the ones
	// under used, then the children on top from above the highest layer any of them used.
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	FArrangedChildren Low(EVisibility::Visible), Middle(EVisibility::Visible), Over(EVisibility::Visible);
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		const SWidget* W = &Arranged[I].Widget.Get();
		(OnTop.Contains(W) ? Over : Under.Contains(W) ? Low : Middle).AddWidget(Arranged[I]);
	}
	int32 Max = LayerId;
	int32 From = LayerId;
	for (FArrangedChildren* Group : {&Low, &Middle, &Over})
	{
		if (Group->Num())
		{
			Max = FMath::Max(Max, PaintArrangedChildren(Args, *Group, AllottedGeometry, MyCullingRect, OutDrawElements, From, InWidgetStyle, bParentEnabled));
			From = Max + 1;
		}
	}
	return Max;
}

void SPersonalUIPxCanvas::SetRect(const TSharedRef<SWidget>& Widget, FIntRect RectPx)
{
	using namespace PersonalUIBackpackPageData;
	for (int32 I = 0; I < Children.Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		if (Children[I] == Widget)
		{
			using namespace PersonalUIBackpackPageData;
			Rects[I] = RectPx;
			Invalidate(EInvalidateWidgetReason::Layout);
			return;
		}
	}
}

void SPersonalUIPxCanvas::RemoveAll(const TArray<TSharedPtr<SWidget>>& Widgets)
{
	using namespace PersonalUIBackpackPageData;
	for (int32 I = Children.Num() - 1; I >= 0; --I)
	{
		using namespace PersonalUIBackpackPageData;
		if (Widgets.Contains(TSharedPtr<SWidget>(Children[I])))
		{
			using namespace PersonalUIBackpackPageData;
			OnTop.Remove(&Children[I].Get());
			Under.Remove(&Children[I].Get());
			Children.RemoveAt(I);
			Rects.RemoveAt(I);
		}
	}
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIPxCanvas::Clear()
{
	using namespace PersonalUIBackpackPageData;
	Children.Empty();
	Rects.Reset();
	OnTop.Reset();
	Under.Reset();
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIPxCanvas::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	using namespace PersonalUIBackpackPageData;
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	for (int32 I = 0; I < Children.Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		const TSharedRef<SWidget>& Child = Children[I];
		if (ArrangedChildren.Accepts(Child->GetVisibility()))
		{
			using namespace PersonalUIBackpackPageData;
			const FIntRect R = RectAtWidth(I, PersonalUIPaint::SizePx(AllottedGeometry).X);
			ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Child, FVector2D(R.Min) / Scale, FVector2D(R.Size()) / Scale));
		}
	}
}

FIntRect SPersonalUIPxCanvas::RectAtWidth(int32 Index, int32 WidthPx) const
{
	FIntRect R = Rects.IsValidIndex(Index) ? Rects[Index] : FIntRect();
	const int32 Delta = bFollowWidth && SizePx.X > 0 ? WidthPx - SizePx.X : 0;
	if (Delta != 0)
	{
		const int32 Half = SizePx.X / 2;
		if (R.Min.X >= Half)
		{
			R.Min.X += Delta;
		}
		if (R.Max.X > Half)
		{
			R.Max.X += Delta;
		}
	}
	return R;
}

FVector2D SPersonalUIPxCanvas::ComputeDesiredSize(float) const
{
	using namespace PersonalUIBackpackPageData;
	return FVector2D(Units(SizePx.X), Units(SizePx.Y));
}

// ---------------------------------------------------------------------------------------------------------------------------
// The page

TConstArrayView<const TCHAR*> SPersonalUIBackpackPage::RatingGemNames()
{
	using namespace PersonalUIBackpackPageData;
	static const TCHAR* Names[] = {TEXT("Auto Combine"), TEXT("Recharge Equipment")};
	return Names;
}

TConstArrayView<const TCHAR*> SPersonalUIBackpackPage::LargeGemNames()
{
	using namespace PersonalUIBackpackPageData;
	// Autopack (2026-12-08): Autopack, then Global Inventory (the pyreal gem that was Sell Selected), Give Selected, Give All, Show Protected Items.
	static const TCHAR* Names[] = {TEXT("Autopack"), TEXT("Global Inventory"), TEXT("Give Selected"), TEXT("Give All"), TEXT("Show Protected Items")};
	return Names;
}

TConstArrayView<const TCHAR*> SPersonalUIBackpackPage::BlockGemNames()
{
	using namespace PersonalUIBackpackPageData;
	// Inventory sort (2026-12-05): one Sort gem in place of Sort by Item Type and Sort by Weight.
	// Automation build 1 (2026-12-05): no Protect Pack gem; Sort sits where it was. Protect Pack stays on a pack's right click.
	static const TCHAR* Names[] = {TEXT("Sort"), TEXT("Pack Window")};
	return Names;
}

TConstArrayView<const TCHAR*> SPersonalUIBackpackPage::RatingNames()
{
	using namespace PersonalUIBackpackPageData;
	static const TCHAR* Names[] = {TEXT("Damage"), TEXT("Damage Resist"), TEXT("Critical Damage"), TEXT("Critical Damage Reduction")};
	return Names;
}

namespace
{
	FString& TargetTextForTests()
	{
		using namespace PersonalUIBackpackPageData;
		static FString Text;
		return Text;
	}

	/** A gem's symbol from its name: lower case with _ (sym_<name>_off). */
	FString SymbolOf(const TCHAR* Name)
	{
		using namespace PersonalUIBackpackPageData;
		return FString(Name).ToLower().Replace(TEXT(" "), TEXT("_"));
	}

	TArray<FPersonalUIHeadingGem> HeadingGems(TConstArrayView<const TCHAR*> Names)
	{
		using namespace PersonalUIBackpackPageData;
		TArray<FPersonalUIHeadingGem> Out;
		for (const TCHAR* Name : Names)
		{
			using namespace PersonalUIBackpackPageData;
			Out.Add({SymbolOf(Name), false});
		}
		return Out;
	}
}

namespace
{
	/**
	 * Automation build 2 (2026-12-05): the Ratings line's gems as toggles kept per character (PersonalUIAuto): green while on, off at
	 * first. A gem not built yet stays drawn not available.
	 */
	TArray<FPersonalUIHeadingGem> RatingGems()
	{
		using namespace PersonalUIBackpackPageData;
		TArray<FPersonalUIHeadingGem> Out = HeadingGems(SPersonalUIBackpackPage::RatingGemNames());
		const auto Toggle = [&Out](int32 Index, PersonalUIBackpack::EAuto Which)
		{
			Out[Index].On = TAttribute<bool>::CreateLambda([Which] { return PersonalUIAuto::IsOn(Which); });
			Out[Index].Enabled = TAttribute<bool>(true);
			Out[Index].OnToggled = FOnPersonalUIBool::CreateLambda([Which](bool bOn) { PersonalUIAuto::SetOn(Which, bOn); });
		};
		Toggle(0, PersonalUIBackpack::EAuto::Combine);
		Toggle(1, PersonalUIBackpack::EAuto::Recharge);
		return Out;
	}
}

void SPersonalUIBackpackPage::SetTargetTextForTests(const FString& Text)
{
	using namespace PersonalUIBackpackPageData;
	TargetTextForTests() = Text;
}

void SPersonalUIBackpackPage::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIBackpackPageData;
	Art = InArgs._Art;
	OnPackClicked = InArgs._OnPackClicked;
	SetVisibility(InArgs._Visibility);
	Step = PersonalUIScale::Step();
	Shown.Worn.SetNum(PersonalUIBackpack::Places().Num());
	// Stage D4: the slots, the menu and the tooltips are the host's (the pack windows have the same).
	Host = MakeShared<FPersonalUIBackpackSlotHost>();
	Host->Art = Art;
	Host->Step = Step;
	BuildFixed();
}

void SPersonalUIBackpackPage::BuildFixed()
{
	using namespace PersonalUIBackpackPageData;
	auto Css = [this](float Value) { return PersonalUISizes::CssPx(Value, Step); };
	auto Rect = [&Css](float X, float Y, float W, float H) { return FIntRect(Css(X), Css(Y), Css(X) + Css(W), Css(Y) + Css(H)); };
	const int32 Slot = PersonalUISlotGrid::SlotPx(Step);
	const int32 Small = PersonalUISizes::Px(ESize::GemSmall, Step);
	const int32 Large = PersonalUISizes::Px(ESize::Gem, Step);
	const int32 Line = Css(1.f);
	const TWeakPtr<SPersonalUIBackpackPage> Weak = SharedThis(this);

	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(FIntPoint(Css(WidthCss), PageHeightPx(Step)));

	// The character model: a dark ground in a thin line (1 css px black outside it), the live character drawn inside.
	const TSharedRef<SWidget> ModelPaint = SNew(SPainted, [Weak, Line](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		using namespace PersonalUIBackpackPageData;
		Ring(Out, Layer, G, 0.f, 0.f, float(Size.X), float(Size.Y), float(2 * Line), Black(0.85f));
		Ring(Out, Layer, G, 0.f, 0.f, float(Size.X), float(Size.Y), float(Line), PersonalUIPaint::ThinLine());
		// radial-gradient(ellipse at 50% 40%, stone-800, #000 78%): black, lit around a point two fifths down.
		Fill(Out, Layer, G, 0.f, 0.f, float(Size.X), float(Size.Y), FLinearColor::Black);
		const FLinearColor Lit = Rgb(0x1F, 0x1F, 0x22);
		TArray<FSlateGradientStop> Down;
		Down.Add(FSlateGradientStop(FVector2D(0.f, 0.f), Lit.CopyWithNewOpacity(0.f)));
		Down.Add(FSlateGradientStop(FVector2D(0.f, Size.Y * 0.4f), Lit));
		Down.Add(FSlateGradientStop(FVector2D(0.f, Size.Y * 0.95f), Lit.CopyWithNewOpacity(0.f)));
		FSlateDrawElement::MakeGradient(Out, Layer + 1, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), MoveTemp(Down), Orient_Horizontal);
		TArray<FSlateGradientStop> Across;
		Across.Add(FSlateGradientStop(FVector2D(0.f, 0.f), Black(1.f)));
		Across.Add(FSlateGradientStop(FVector2D(Size.X * 0.5f, 0.f), Black(0.f)));
		Across.Add(FSlateGradientStop(FVector2D(float(Size.X), 0.f), Black(1.f)));
		FSlateDrawElement::MakeGradient(Out, Layer + 1, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), MoveTemp(Across), Orient_Vertical);
		const TSharedPtr<SPersonalUIBackpackPage> Page = Weak.Pin();
		if (const FSlateBrush* Model = Page && Page->Art.Model ? Page->Art.Model() : nullptr)
		{
			using namespace PersonalUIBackpackPageData;
			// A scene capture's picture: premultiplied color with the opacity inverted (as the client's own capture image draws it).
			FSlateDrawElement::MakeBox(Out, Layer + 2, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), float(Size.Y)), Model,
				ESlateDrawEffect::InvertAlpha | ESlateDrawEffect::PreMultipliedAlpha, FLinearColor::White);
		}
	});
	// Dragging on the model (2026-12-03): the box takes the mouse; a worn item picked on the model acts as on its equipment place.
	ModelBox = SAssignNew(ModelHit, SPersonalUIBackpackModelBox).Host(Host)[ModelPaint];
	// The pointer resting on a worn part of the model: the same tooltip as that item's equipment place.
	Host->AddTipSource(ModelBox, [Weak]
	{
		const TSharedPtr<SPersonalUIBackpackPage> Page = Weak.Pin();
		return Page ? Page->ModelTipText() : FString();
	});
	// Plan 56: and with Hover Descriptions on, that item's card.
	Host->AddTipItemSource(ModelBox, [Weak]
	{
		const TSharedPtr<SPersonalUIBackpackPage> Page = Weak.Pin();
		return Page && Page->ModelHit ? Page->ModelHit->HoverItem() : 0;
	});
	Canvas->Add(ModelBox.ToSharedRef(), Rect(Pad, Pad, ModelW, ModelH));

	// The equipment places, empty until Show.
	const TConstArrayView<PersonalUIBackpack::FPlace> Places = PersonalUIBackpack::Places();
	PlaceHolders.SetNum(Places.Num());
	PlaceSlots.SetNum(Places.Num());
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		SAssignNew(PlaceHolders[I], SBox).Visibility(EVisibility::SelfHitTestInvisible);
		const FIntPoint At(Css(EquipX + Places[I].LeftCss), Css(Pad + Places[I].TopCss));
		Canvas->Add(PlaceHolders[I].ToSharedRef(), FIntRect(At, At + FIntPoint(Slot, Slot)));
		BuildPlace(I);
	}
	Stats.Worn = 0;

	// Ratings: the heading with its two gems, then five rows, every other one on a darker band, each with an en dash as its value.
	SAssignNew(RatingsHeading, SPersonalUIHeading)
		.Text(FText::FromString(TEXT("Ratings")))
		.WidthCss(int32(RatingsW))
		.Gems(RatingGems())
		.TailCss(int32(RatingsTail))
		.bGemsEnabled(false);
	const int32 HeadingH = PersonalUIFonts::LineHeightPx(PersonalUIFonts::Section(), Step);
	Canvas->Add(RatingsHeading.ToSharedRef(), FIntRect(Css(RatingsX), Css(Pad), Css(RatingsX) + Css(RatingsW), Css(Pad) + HeadingH));
	for (int32 I = 0; I < RatingGemNames().Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		AddTip(RatingsHeading->GetGems()[I], RatingGemNames()[I]);
	}
	const TConstArrayView<const TCHAR*> Names = RatingNames();
	const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
	const int32 LineH = PersonalUIFonts::LineHeightPx(Body, Step);
	const FString Dash = FString::Chr(TCHAR(0x2013));
	for (int32 I = 0; I < Names.Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		const FIntRect Row = Rect(RatingsX, RatingsRowsY + I * RatingRowH, RatingsW, RatingRowH);
		const bool bBand = (I % 2) == 0;
		const TSharedRef<SWidget> RowWidget = SNew(SPainted, [bBand](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
		{
			using namespace PersonalUIBackpackPageData;
			if (bBand)
			{
				Fill(Out, Layer, G, 0.f, 0.f, float(Size.X), float(Size.Y), Black(0.28f));
			}
		});
		RatingRows.Add(RowWidget);
		Canvas->Add(RowWidget, Row);
		const int32 TextTop = Row.Min.Y + (Row.Height() - LineH) / 2;
		const int32 NameW = PersonalUIFonts::WidthPx(Names[I], Body, Step);
		const TSharedRef<SWidget> Name = LineBox(Names[I], Body, PersonalUIText::Ink(), Step);
		RatingNameTexts.Add(Name);
		Canvas->Add(Name, FIntRect(Row.Min.X + Css(8.f), TextTop, Row.Min.X + Css(8.f) + NameW + Css(4.f), TextTop + LineH));
		const int32 ValueW = PersonalUIFonts::WidthPx(Dash, BodyBold(), Step);
		const TSharedRef<SBox> Value = LineBox(Dash, BodyBold(), Rgb(0x79, 0xD2, 0x79), Step);
		RatingValueTexts.Add(Value);
		// After-merge build 1: the value is the server's total (PersonalUISelfRatings), set in place; the dash until the first answer.
		FChildren* ValueChildren = Value->GetChildren();
		RatingValueBlocks.Add(ValueChildren && ValueChildren->Num() > 0 ? StaticCastSharedRef<STextBlock>(ValueChildren->GetChildAt(0)) : TSharedPtr<STextBlock>());
		RatingRowRects.Add(Row);
		// .ac-stat__value: on the right, the row's 8 css px padding after it.
		Canvas->Add(Value, FIntRect(Row.Max.X - Css(8.f) - ValueW, TextTop, Row.Max.X - Css(8.f), TextTop + LineH));
	}
	// After-merge build 1: the totals known now, and an appraisal of oneself asked for (the page opened).
	UpdateRatings();
	PersonalUISelfRatings::Request(TEXT("the Backpack page opened"));

	// The target row: Select Target and the name box.
	// Stage D3: available with a player selected in the world; it writes that player's name into the box.
	SAssignNew(TargetGem, SPersonalUIGem).Symbol(SymbolOf(TargetGemName())).bSmall(true)
		.IsEnabled_Lambda([] { return PersonalUIBackpack::Gems().bSelectTarget; })
		.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIBackpack::SelectTarget(); }));
	Canvas->Add(TargetGem.ToSharedRef(), FIntRect(Css(RatingsX), Css(TargetGemY), Css(RatingsX) + Small, Css(TargetGemY) + Small));
	AddTip(TargetGem, TargetGemName());
	TargetBox = SNew(SPainted, [Line](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		using namespace PersonalUIBackpackPageData;
		// .ac-target: a see-through dark ground in a thin line, 1 css px black outside it.
		Ring(Out, Layer, G, 0.f, 0.f, float(Size.X), float(Size.Y), float(2 * Line), Black(0.85f));
		Ring(Out, Layer, G, 0.f, 0.f, float(Size.X), float(Size.Y), float(Line), PersonalUIPaint::ThinLine());
		Fill(Out, Layer, G, 0.f, 0.f, float(Size.X), float(Size.Y), Black(0.45f));
	});
	const FIntRect Box = Rect(TargetBoxX, TargetBoxY, TargetBoxW, TargetBoxH);
	Canvas->Add(TargetBox.ToSharedRef(), Box);
	{
		// One line in a box: centered on its capitals (the theme's text rule).
		const FSlateFontInfo Font = PersonalUIFonts::Font(Body);
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(Box.Height()), Font, Step);
		TargetText = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(0.f, Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text_Lambda([Weak] { const TSharedPtr<SPersonalUIBackpackPage> P = Weak.Pin(); return FText::FromString(P ? P->GetTargetBoxText() : FString()); })
				.Font(Font).ColorAndOpacity(FSlateColor(Rgb(0xFF, 0xFF, 0x00)))
			];
		Canvas->Add(TargetText.ToSharedRef(), FIntRect(Box.Min.X + Css(8.f), Box.Min.Y, Box.Max.X - Css(8.f), Box.Max.Y));
	}

	// Five large gems, right-justified under the target row.
	const TConstArrayView<const TCHAR*> LargeNames = LargeGemNames();
	for (int32 I = 0; I < LargeNames.Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		// Stage D3: Give Selected and Give All act when available (they wait while a series runs); Show Protected Items is a toggle,
		// on at first. Autopack (2026-12-08): Sell Selected is gone; its pyreal gem is Global Inventory, drawn not available until its
		// window (plan 43); the Autopack gem opens and closes the Autopack window and is lit while it is open.
		using namespace PersonalUIBackpack;
		TSharedPtr<SPersonalUIGem> Gem;
		if (I == 0)
		{
			SAssignNew(Gem, SPersonalUIGem).Symbol(SymbolOf(LargeNames[I])).bToggle(true)
				.bOn_Lambda([] { return PersonalUIAutopackWindow::IsOpen(); })
				.IsEnabled_Lambda([] { return PersonalUIAutopackWindow::IsAvailable(); })
				.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIAutopackWindow::Toggle(TEXT("gem")); }));
		}
		else if (I == 1)
		{
			// Plan 43: the pyreal gem opens and closes the Global Inventory window, lit while it is open.
			SAssignNew(Gem, SPersonalUIGem).Symbol(FString(TEXT("sell_all"))).bToggle(true)
				.bOn_Lambda([] { return PersonalUIGlobalInventoryWindow::IsOpen(); })
				.IsEnabled_Lambda([] { return PersonalUIFeatures::IsGlobalInventoryAvailable(); })
				.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIGlobalInventoryWindow::Toggle(TEXT("gem")); }));
		}
		else if (I == 4)
		{
			using namespace PersonalUIBackpackPageData;
			SAssignNew(Gem, SPersonalUIGem).Symbol(SymbolOf(LargeNames[I])).bToggle(true)
				.bOn_Lambda([] { return IsShowProtected(); })
				.OnToggled(FOnPersonalUIBool::CreateLambda([](bool bOn) { SetShowProtected(bOn); }));
		}
		else
		{
			TFunction<bool()> Available = I == 2 ? TFunction<bool()>([] { return Gems().bGiveSelected; }) : TFunction<bool()>([] { return Gems().bGiveAll; });
			TFunction<void()> Act = I == 2 ? TFunction<void()>([] { GiveSelected(); }) : TFunction<void()>([] { GiveAll(); });
			SAssignNew(Gem, SPersonalUIGem).Symbol(SymbolOf(LargeNames[I]))
				.IsEnabled_Lambda([Available] { return Available() && !IsBusy(); })
				.OnClicked(FSimpleDelegate::CreateLambda([Act] { Act(); }));
		}
		LargeGems.Add(Gem);
		const FIntPoint At(Css(LargeGemX + I * LargeGemStep), Css(LargeGemY));
		Canvas->Add(Gem.ToSharedRef(), FIntRect(At, At + FIntPoint(Large, Large)));
		AddTip(Gem, LargeNames[I]);
	}

	// The burden meter (.ac-meter--vertical.ac-meter--zones): its full height is 300%; green to 100%, yellow to 200%, red above.
	BurdenMeter = SNew(SPainted, [Weak, this](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		using namespace PersonalUIBackpackPageData;
		if (!Weak.IsValid())
		{
			using namespace PersonalUIBackpackPageData;
			return;
		}
		const float W = float(Size.X), H = float(Size.Y);
		const float B = float(PersonalUISizes::CssPx(2.f, Step));
		Ring(Out, Layer, G, 0.f, 0.f, W, H, float(PersonalUISizes::CssPx(1.f, Step)), Rgb(0x0A, 0x06, 0x03));
		Fill(Out, Layer, G, 0.f, 0.f, W, H, FLinearColor::Black);
		Bevel(Out, Layer + 1, G, W, H, B);
		// The fill has its own 2 css px black edge inside the bevel; it is cut from the top at the value.
		const float InX = 2 * B, InY = 2 * B, InW = W - 4 * B, InH = H - 4 * B;
		const float Shown = FMath::RoundToFloat((H - 2 * B) * BurdenFill);
		const float CutY = H - B - Shown;
		const FLinearColor Zones[3] = {Rgb(0x2E, 0x8B, 0x3D), Rgb(0xD9, 0xA5, 0x20), Rgb(0xBC, 0x1C, 0x03)};
		for (int32 Z = 0; Z < 3; ++Z)
		{
			using namespace PersonalUIBackpackPageData;
			const float Top = FMath::Max(InY + InH * (2 - Z) / 3.f, CutY);
			const float Bottom = InY + InH * (3 - Z) / 3.f;
			Fill(Out, Layer + 1, G, InX, Top, InW, Bottom - Top, Zones[Z]);
		}
		const float Top = FMath::Max(InY, CutY);
		if (InY + InH > Top)
		{
			using namespace PersonalUIBackpackPageData;
			// Dark along both long edges with one bright band between, and a line every 25% of burden.
			Fill(Out, Layer + 2, G, InX, Top, InW, InY + InH - Top, Black(0.15f));
			TArray<FSlateGradientStop> Stops;
			const TPair<float, float> Shade[] = {{0.f, .84f}, {.16f, .66f}, {.30f, .36f}, {.42f, .10f}, {.48f, 0.f}, {.52f, 0.f}, {.58f, .10f}, {.70f, .36f}, {.84f, .66f}, {1.f, .84f}};
			for (const TPair<float, float>& Each : Shade)
			{
				Stops.Add(FSlateGradientStop(FVector2D(Each.Key * InW, 0.f), Black(Each.Value)));
			}
			FSlateDrawElement::MakeGradient(Out, Layer + 2, PersonalUIPaint::Px(G, InX, Top, InW, InY + InH - Top), MoveTemp(Stops), Orient_Vertical);
			const float L = float(PersonalUISizes::CssPx(1.f, Step));
			for (int32 K = 1; K < 12; ++K)
			{
				const float Y = FMath::RoundToFloat(InY + InH - InH * K / 12.f);
				if (Y >= Top)
				{
					Fill(Out, Layer + 2, G, InX, Y, InW, L, Black(0.62f));
				}
			}
		}
	});
	Canvas->Add(BurdenMeter.ToSharedRef(), Rect(MeterX, MeterY, MeterW, MeterH));
	{
		// The percentage in white under the meter, its right end on the meter's right edge.
		const int32 ValueH = PersonalUIFonts::LineHeightPx(MeterValue(), Step);
		const int32 Right = Css(MeterX) + Css(MeterW);
		const int32 Top = Css(MeterY) + Css(MeterH) + Css(MeterValueGap);
		SAssignNew(BurdenValueBox, SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Right);
		Canvas->Add(BurdenValueBox.ToSharedRef(), FIntRect(Right - Css(80.f), Top, Right, Top + ValueH));
	}
	BuildBurden();
	Stats.Burden = 0;

	// The packs column.
	SAssignNew(ColumnCanvas, SPersonalUIPxCanvas);
	ColumnCanvas->SetSizePx(Canvas->GetSizePx());
	Canvas->Add(ColumnCanvas.ToSharedRef(), FIntRect(FIntPoint::ZeroValue, Canvas->GetSizePx()));

	// The pack list: stage B's scroll box; one wheel notch is a row of slots.
	SAssignNew(ListCanvas, SPersonalUIPxCanvas);
	SAssignNew(ScrollBox, SPersonalUIScrollBox)
		.WidthCss(int32(ListW))
		.HeightCss(int32(ListH))
		.StepCss(42)
		[
			ListCanvas.ToSharedRef()
		];
	// The wheel over the list is always the list's: it scrolls it and never zooms the camera (the scroll box marks itself only
	// while there is something to scroll).
	// Stage D3: a click on the list's ground clears the selection.
	ListWheel = SNew(SListGround)[ScrollBox.ToSharedRef()];
	PersonalUIWheel::MarkUsesWheel(ListWheel.ToSharedRef());
	ScrollBox->SetViewHeightPx(ListHeightPx(Step));
	Canvas->Add(ListWheel.ToSharedRef(), FIntRect(Css(ListX), Css(ListY), Css(ListX) + Css(ListW), Css(ListY) + ListHeightPx(Step)));
	LayoutList();
	Stats.Layouts = 0;

	ChildSlot
	[
		SAssignNew(TipAnchor, SPersonalUIPopupAnchor)
		[
			Canvas.ToSharedRef()
		]
	];
	Host->TipAnchor = TipAnchor;
}

void SPersonalUIBackpackPage::BuildPlace(int32 Place)
{
	using namespace PersonalUIBackpackPageData;
	if (!PlaceHolders.IsValidIndex(Place))
	{
		using namespace PersonalUIBackpackPageData;
		return;
	}
	const FPersonalUIBackpackItem Item = Shown.Worn.IsValidIndex(Place) ? Shown.Worn[Place] : FPersonalUIBackpackItem();
	FPersonalUIBackpackIcons Icons;
	if (Item.Guid != 0)
	{
		using namespace PersonalUIBackpackPageData;
		Icons = Art.Item ? Art.Item(Item) : FPersonalUIBackpackIcons();
	}
	else if (Art.EmptyPlace)
	{
		using namespace PersonalUIBackpackPageData;
		Icons.Icon = Art.EmptyPlace(Place);
	}
	// Stage D3: a worn item is selected, used, dragged and has its menu as a pack item; worn items are always protected, without
	// an outline. A place is a drop target for an item that can be worn there.
	PersonalUIBackpack::FDropTarget Target;
	Target.Kind = PersonalUIBackpack::EDropKind::Equip;
	Target.Place = Place;
	// Stage D3 1b: a click on an empty place clears the selection, as one on an empty pack slot.
	PlaceSlots[Place] = MakeSlot(EPersonalUISlotKind::Equip, Icons, Item.Count, Item.Guid, Target, false, true);
	PlaceHolders[Place]->SetContent(PlaceSlots[Place].ToSharedRef());
	// A sigil place is hidden until its Aetheria is unlocked (retail: the slot element's visibility).
	PlaceHolders[Place]->SetVisibility(IsPlaceShown(Place) ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed);
	if (Item.Guid != 0)
	{
		using namespace PersonalUIBackpackPageData;
		AddTip(PlaceSlots[Place], Item.Tip);
		Host->AddTipItem(PlaceSlots[Place], Item.Guid);
	}
	++Stats.Worn;
}

bool SPersonalUIBackpackPage::IsPlaceShown(int32 Place) const
{
	using namespace PersonalUIBackpackPageData;
	return PersonalUIBackpack::IsPlaceShown(Place, Shown.SigilsUnlocked);
}

int32 SPersonalUIBackpackPage::MaxColumnPlaces()
{
	using namespace PersonalUIBackpackPageData;
	// Down the page from its top padding, one place every ColumnStep, each a 40 css px slot.
	return 1 + FMath::FloorToInt((HeightCss - Pad - 40.f) / ColumnStep);
}

void SPersonalUIBackpackPage::BuildBurden()
{
	using namespace PersonalUIBackpackPageData;
	const float Ratio = Shown.bValid ? PersonalUIBackpack::BurdenRatio(Shown.Burden, Shown.Capacity) : 0.f;
	BurdenFill = PersonalUIBackpack::BurdenFill(Ratio);
	BurdenText = PersonalUIBackpack::BurdenText(Ratio);
	const TSharedRef<SBox> Value = LineBox(BurdenText, MeterValue(), PersonalUIText::Ink(), Step);
	BurdenValue = Value;
	if (BurdenValueBox)
	{
		using namespace PersonalUIBackpackPageData;
		BurdenValueBox->SetContent(Value);
	}
	++Stats.Burden;
}

void SPersonalUIBackpackPage::BuildColumn()
{
	using namespace PersonalUIBackpackPageData;
	auto Css = [this](float Value) { return PersonalUISizes::CssPx(Value, Step); };
	const int32 Slot = PersonalUISlotGrid::SlotPx(Step);
	const TWeakPtr<SPersonalUIBackpackPage> Weak = SharedThis(this);
	ColumnCanvas->Clear();
	PackSlots.Reset();
	EmptyPackPlaces.Reset();
	PackFills.Reset();
	// The main backpack, then one place per side pack the character can carry (as retail), as many as the page has room for.
	const int32 Places = FMath::Min(Shown.bValid || Shown.Packs.Num() ? 1 + FMath::Max(Shown.PackPlaces, Shown.Packs.Num() - 1) : 0, MaxColumnPlaces());
	for (int32 I = Shown.Packs.Num(); I < Places; ++I)
	{
		using namespace PersonalUIBackpackPageData;
		// An empty place: retail's empty pack symbol; no tooltip, nothing on a press. Stage D5 1b: a pack dragged from the column
		// onto it goes last (the drop outline). 2026-11-30: the slot host's piece, shared with the main pack window's packs row.
		const TSharedRef<SPersonalUIItemSlot> Empty = Host->MakeEmptyPackPlace(I, Art.EmptyPack ? Art.EmptyPack() : nullptr);
		EmptyPackPlaces.Add(Empty);
		const FIntPoint At(Css(ColumnX), Css(Pad + I * ColumnStep));
		ColumnCanvas->Add(Empty, FIntRect(At, At + FIntPoint(Slot, Slot)));
	}
	for (int32 I = 0; I < FMath::Min(Shown.Packs.Num(), MaxColumnPlaces()); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		const FPersonalUIBackpackPack& Pack = Shown.Packs[I];
		const int32 Guid = Pack.Guid;
		// The pack's piece (its icon, tooltip, drop target and drag) is the slot host's, shared with the main pack window's packs row
		// (2026-11-30). An open pack is outlined (the blue marker).
		const TSharedRef<SPersonalUIItemSlot> Widget = Host->MakePackPlace(Pack, I, Open.Contains(Guid), FSimpleDelegate::CreateLambda([Weak, Guid]
		{
			if (const TSharedPtr<SPersonalUIBackpackPage> Page = Weak.Pin())
			{
				// Stage D5 1b: a click on a pack clears the selection (and opens or closes its block as before; a focus has none).
				PersonalUIBackpack::ClearSelection(TEXT("a click on the packs column"));
				Page->OnPackClicked.ExecuteIfBound(Guid);
			}
		}));
		PackSlots.Add(Widget);
		const FIntPoint At(Css(ColumnX), Css(Pad + I * ColumnStep));
		ColumnCanvas->Add(Widget, FIntRect(At, At + FIntPoint(Slot, Slot)));
		// The thin meter beside it: how full the pack is.
		const float Share = Pack.Slots > 0 ? FMath::Clamp(float(Pack.Items.Num()) / float(Pack.Slots), 0.f, 1.f) : 0.f;
		PackFills.Add(Share);
		const int32 StepNow = Step;
		const TSharedRef<SWidget> Meter = SNew(SPainted, [Share, StepNow](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
		{
			using namespace PersonalUIBackpackPageData;
			const float W = float(Size.X), H = float(Size.Y);
			const float B = float(PersonalUISizes::CssPx(1.f, StepNow));
			Ring(Out, Layer, G, 0.f, 0.f, W, H, B, Rgb(0x0A, 0x06, 0x03));
			Fill(Out, Layer, G, 0.f, 0.f, W, H, Rgb(0x07, 0x07, 0x08));
			Bevel(Out, Layer + 1, G, W, H, B);
			const float InH = H - 2 * B, FillH = FMath::RoundToFloat(InH * Share);
			if (FillH > 0.f)
			{
				Fill(Out, Layer + 1, G, B, H - B - FillH, W - 2 * B, FillH, Rgb(0xD9, 0xA5, 0x20));
				TArray<FSlateGradientStop> Gloss;
				Gloss.Add(FSlateGradientStop(FVector2D(0.f, 0.f), FLinearColor(1.f, 1.f, 1.f, 0.45f)));
				Gloss.Add(FSlateGradientStop(FVector2D((W - 2 * B) * 0.45f, 0.f), FLinearColor(1.f, 1.f, 1.f, 0.05f)));
				Gloss.Add(FSlateGradientStop(FVector2D(W - 2 * B, 0.f), Black(0.45f)));
				FSlateDrawElement::MakeGradient(Out, Layer + 2, PersonalUIPaint::Px(G, B, H - B - FillH, W - 2 * B, FillH), MoveTemp(Gloss), Orient_Vertical);
			}
		});
		const int32 MeterLeft = At.X + Slot + Css(PackMeterGap);
		ColumnCanvas->Add(Meter, FIntRect(MeterLeft, At.Y, MeterLeft + Css(PackMeterW), At.Y + Slot));
	}
	++Stats.Column;
}

void SPersonalUIBackpackPage::BuildBlockHeading(FBlock& Block, const FPersonalUIBackpackPack& Pack)
{
	using namespace PersonalUIBackpackPageData;
	Block.Name = Pack.Name;
	TArray<FPersonalUIHeadingGem> Gems = HeadingGems(BlockGemNames());
	{
		const int32 Guid = Pack.Guid;
		// Inventory sort (2026-12-05): Sort, the built small gem with the Sort by Item Type symbol. A click sorts this pack by the chosen
		// type; a right click opens the menu of the types, also while the gem is not available (a protected pack, a series running,
		// fewer than two items that may move).
		FPersonalUIHeadingGem& Sort = Gems[0];
		Sort.Symbol = TEXT("sort_by_item_type");
		Sort.Enabled = TAttribute<bool>::CreateLambda([Guid] { return PersonalUIBackpack::CanSortPack(Guid); });
		Sort.OnClicked = FSimpleDelegate::CreateLambda([Guid] { PersonalUIBackpack::SortPack(Guid); });
		Sort.OnRightClicked = FOnPersonalUIPoint::CreateLambda([WeakPage = TWeakPtr<SPersonalUIBackpackPage>(SharedThis(this))](FVector2D At)
		{
			using namespace PersonalUIBackpackPageData;
			if (const TSharedPtr<SPersonalUIBackpackPage> Page = WeakPage.Pin())
			{
				Page->OpenSortMenu(At);
			}
		});
		// Stage D4: Pack Window is a toggle, on while the pack's window is open.
		FPersonalUIHeadingGem& Window = Gems[1];
		Window.On = TAttribute<bool>::CreateLambda([Guid] { return PersonalUIPackWindows::IsOpen(Guid); });
		Window.Enabled = TAttribute<bool>(true);
		Window.OnToggled = FOnPersonalUIBool::CreateLambda([Guid](bool bOn)
		{
			using namespace PersonalUIBackpackPageData;
			if (bOn)
			{
				PersonalUIPackWindows::Open(Guid);
			}
			else
			{
				PersonalUIPackWindows::Close(Guid, TEXT("gem"));
			}
		});
	}
	// Stage D4: Rename Pack: a right click on the name opens it; the field in place of the name, with the name selected.
	const bool bRenaming = PersonalUIPackNames::IsRenamingIn(Pack.Guid, false);
	const TWeakPtr<SPersonalUIBackpackPage> Weak = SharedThis(this);
	const int32 PackGuid = Pack.Guid;
	SAssignNew(Block.Heading, SPersonalUIHeading)
		.Text(FText::FromString(Pack.Name))
		.WidthCss(int32(BlockW))
		.Gems(Gems)
		.TailCss(int32(BlockTail))
		.bGemsEnabled(false)
		.NameWidget(bRenaming ? TSharedPtr<SWidget>(PersonalUIPackNames::MakeField(Pack.Guid, Pack.Name)) : nullptr)
		.NameWidthCss(PersonalUIPackNames::FieldWidthCss)
		.OnNameRightClicked(FOnPersonalUIPoint::CreateLambda([Weak, PackGuid](FVector2D At)
		{
			using namespace PersonalUIBackpackPageData;
			if (const TSharedPtr<SPersonalUIBackpackPage> Page = Weak.Pin())
			{
				Page->OpenPackMenu(PackGuid, At);
			}
		}));
	Block.bRenaming = bRenaming;
	for (int32 I = 0; I < BlockGemNames().Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		// Inventory sort: Sort's tooltip is Sort by: <type>, by the type chosen now (the headings are built again when it changes).
		AddTip(Block.Heading->GetGems()[I], I == 0 ? PersonalUIBackpack::SortTip() : FString(BlockGemNames()[I]));
	}
}

void SPersonalUIBackpackPage::BuildBlockSlot(FBlock& Block, const FPersonalUIBackpackPack& Pack, int32 Slot)
{
	using namespace PersonalUIBackpackPageData;
	if (!Block.Holders.IsValidIndex(Slot))
	{
		using namespace PersonalUIBackpackPageData;
		return;
	}
	TSharedPtr<SPersonalUIItemSlot> Widget;
	PersonalUIBackpack::FDropTarget Target;
	Target.Kind = PersonalUIBackpack::EDropKind::PackSlot;
	Target.Pack = Pack.Guid;
	Target.Slot = Slot;
	if (Pack.Items.IsValidIndex(Slot))
	{
		using namespace PersonalUIBackpackPageData;
		const FPersonalUIBackpackItem& Item = Pack.Items[Slot];
		const FPersonalUIBackpackIcons Icons = Art.Item ? Art.Item(Item) : FPersonalUIBackpackIcons();
		Widget = MakeSlot(EPersonalUISlotKind::Filled, Icons, Item.Count, Item.Guid, Target, true, false);
		AddTip(Widget, Item.Tip);
		Host->AddTipItem(Widget, Item.Guid);
		Block.Counts[Slot] = Item.Count;
	}
	else
	{
		Widget = MakeSlot(EPersonalUISlotKind::Empty, FPersonalUIBackpackIcons(), 0, 0, Target, false, true);
		Block.Counts[Slot] = 0;
	}
	Block.Slots[Slot] = Widget;
	Block.Holders[Slot]->SetContent(Widget.ToSharedRef());
	++Stats.Slots;
}

TSharedPtr<SPersonalUIBackpackPage::FBlock> SPersonalUIBackpackPage::BuildBlock(const FPersonalUIBackpackPack& Pack)
{
	using namespace PersonalUIBackpackPageData;
	const TSharedPtr<FBlock> Block = MakeShared<FBlock>();
	Block->Guid = Pack.Guid;
	BuildBlockHeading(*Block, Pack);
	// Every slot of the pack, 17 in a row with space-1 between them.
	// The slot grid (PersonalUISlotGrid.h), as the pack windows and the Shortcut Menu.
	const int32 Slot = PersonalUISlotGrid::SlotPx(Step);
	const int32 Gap = PersonalUISlotGrid::GapPx(Step);
	const int32 Rows = PersonalUIBackpack::RowsFor(Pack.Slots);
	SAssignNew(Block->Grid, SPersonalUIPxCanvas);
	Block->Grid->SetSizePx(FIntPoint(PersonalUISizes::CssPx(BlockW, Step), Rows > 0 ? Rows * Slot + (Rows - 1) * Gap : 0));
	Block->Holders.SetNum(Pack.Slots);
	Block->Slots.SetNum(Pack.Slots);
	Block->Counts.SetNumZeroed(Pack.Slots);
	for (int32 I = 0; I < Pack.Slots; ++I)
	{
		using namespace PersonalUIBackpackPageData;
		SAssignNew(Block->Holders[I], SBox).Visibility(EVisibility::SelfHitTestInvisible);
		const FIntPoint At((I % PersonalUIBackpack::Columns) * (Slot + Gap), (I / PersonalUIBackpack::Columns) * (Slot + Gap));
		Block->Grid->Add(Block->Holders[I].ToSharedRef(), FIntRect(At, At + FIntPoint(Slot, Slot)));
		BuildBlockSlot(*Block, Pack, I);
	}
	++Stats.Blocks;
	return Block;
}

void SPersonalUIBackpackPage::LayoutList()
{
	using namespace PersonalUIBackpackPageData;
	auto Css = [this](float Value) { return PersonalUISizes::CssPx(Value, Step); };
	const int32 Left = Css(ListPadX);
	const int32 Width = Css(BlockW);
	const int32 HeadingH = PersonalUIFonts::LineHeightPx(PersonalUIFonts::Section(), Step);
	const int32 Gap = Css(BlockGap);
	ListCanvas->Clear();
	int32 Y = Css(ListPadTop);
	for (int32 I = 0; I < Blocks.Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		const FBlock& Block = *Blocks[I];
		Y += I > 0 ? Gap : 0;
		// Stage D4: a heading with Rename Pack's field is taller; it stays on the row's middle, so nothing under it moves.
		const int32 Tall = FMath::Max(HeadingH, FMath::RoundToInt(Block.Heading->ComputeDesiredSize(1.f).Y * Step / 100.f));
		ListCanvas->Add(Block.Heading.ToSharedRef(), FIntRect(Left, Y - (Tall - HeadingH) / 2, Left + Width, Y - (Tall - HeadingH) / 2 + Tall));
		Blocks[I]->TopPx = Y;
		Y += HeadingH + Gap;
		const int32 GridH = Block.Grid->GetSizePx().Y;
		ListCanvas->Add(Block.Grid.ToSharedRef(), FIntRect(Left, Y, Left + Width, Y + GridH));
		Y += GridH;
		Blocks[I]->BottomPx = Y;
	}
	// With no block the list is empty: nothing to scroll.
	ListCanvas->SetSizePx(FIntPoint(Css(ListW) - PersonalUISizes::Px(ESize::ScrollbarWidth, Step), Blocks.Num() ? Y : 0));
	++Stats.Layouts;
}

void SPersonalUIBackpackPage::Show(const FPersonalUIBackpackSnapshot& Snapshot, const TArray<int32>& OpenPacks)
{
	using namespace PersonalUIBackpackPageData;
	FPersonalUIBackpackSnapshot New = Snapshot;
	New.Worn.SetNum(PersonalUIBackpack::Places().Num());
	const PersonalUIBackpack::FChange Change = PersonalUIBackpack::Diff(Shown, New);
	// The open packs that are there, in the column's order.
	TArray<int32> NewOpen;
	for (const FPersonalUIBackpackPack& Pack : New.Packs)
	{
		using namespace PersonalUIBackpackPageData;
		if (OpenPacks.Contains(Pack.Guid))
		{
			using namespace PersonalUIBackpackPageData;
			NewOpen.Add(Pack.Guid);
		}
	}
	const bool bOpenChanged = NewOpen != Open;
	const bool bHadInventory = Shown.bValid;
	Shown = MoveTemp(New);
	Open = MoveTemp(NewOpen);
	for (int32 Place : Change.Worn)
	{
		using namespace PersonalUIBackpackPageData;
		BuildPlace(Place);
	}
	// After-merge build 1: worn items changed (not the page's first fill, which the page's opening asked for): the totals again.
	if (Change.Worn.Num() > 0 && bHadInventory)
	{
		PersonalUISelfRatings::OnWornChanged();
	}
	if (Change.bBurden)
	{
		using namespace PersonalUIBackpackPageData;
		BuildBurden();
	}
	if (Change.bModel)
	{
		using namespace PersonalUIBackpackPageData;
		++Stats.Model;
	}
	if (Change.bColumn || bOpenChanged)
	{
		using namespace PersonalUIBackpackPageData;
		BuildColumn();
	}
	bool bLayout = bOpenChanged;
	TArray<TSharedPtr<FBlock>> NewBlocks;
	for (int32 Guid : Open)
	{
		using namespace PersonalUIBackpackPageData;
		const FPersonalUIBackpackPack* Pack = Shown.FindPack(Guid);
		const TSharedPtr<FBlock>* Found = Blocks.FindByPredicate([Guid](const TSharedPtr<FBlock>& Each) { return Each->Guid == Guid; });
		TSharedPtr<FBlock> Block = Found ? *Found : nullptr;
		if (!Block || Block->Holders.Num() != Pack->Slots)
		{
			using namespace PersonalUIBackpackPageData;
			// A pack just opened, or its number of slots changed: its block is built whole.
			Block = BuildBlock(*Pack);
			bLayout = true;
		}
		else
		{
			if (const TArray<int32>* Slots = Change.Slots.Find(Guid))
			{
				for (int32 Slot : *Slots)
				{
					BuildBlockSlot(*Block, *Pack, Slot);
				}
			}
			if (Block->Name != Pack->Name || Block->bRenaming != PersonalUIPackNames::IsRenamingIn(Guid, false))
			{
				BuildBlockHeading(*Block, *Pack);
				bLayout = true;
			}
		}
		NewBlocks.Add(Block);
	}
	Blocks = MoveTemp(NewBlocks);
	if (bLayout)
	{
		using namespace PersonalUIBackpackPageData;
		LayoutList();
	}
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUIBackpackPage::NoteModelChanged()
{
	using namespace PersonalUIBackpackPageData;
	++Stats.Model;
	Invalidate(EInvalidateWidgetReason::Paint);
}

// ---------------------------------------------------------------------------------------------------------------------------
// Stage D3: the actions

TSharedRef<SPersonalUIItemSlot> SPersonalUIBackpackPage::MakeSlot(EPersonalUISlotKind Kind, const FPersonalUIBackpackIcons& Icons, int32 Count, int32 Guid,
	const PersonalUIBackpack::FDropTarget& Target, bool bProtectOutline, bool bEmptyClears)
{
	using namespace PersonalUIBackpackPageData;
	return Host->MakeSlot(Kind, Icons, Count, Guid, Target, bProtectOutline, bEmptyClears);
}

FPersonalUIBackpackIcons SPersonalUIBackpackPage::IconsFor(const FPersonalUIBackpackItem& Item) const
{
	using namespace PersonalUIBackpackPageData;
	return Host->IconsFor(Item);
}

FString SPersonalUIBackpackPage::GetTargetBoxText() const
{
	using namespace PersonalUIBackpackPageData;
	return TargetTextForTests().IsEmpty() ? PersonalUIBackpack::TargetText() : TargetTextForTests();
}

bool SPersonalUIBackpackPage::OpenMenuFor(int32 Guid, FVector2D Absolute)
{
	using namespace PersonalUIBackpackPageData;
	return Host->OpenMenuFor(Guid, Absolute);
}

TSharedPtr<SPersonalUIMenu> SPersonalUIBackpackPage::GetMenu() const
{
	using namespace PersonalUIBackpackPageData;
	return Host ? Host->GetMenu() : nullptr;
}

void SPersonalUIBackpackPage::SetExtraRows(int32 Rows)
{
	SetExtraPx(FMath::Max(0, Rows) * PersonalUIBackpack::RowStepPx(Step));
}

void SPersonalUIBackpackPage::SetExtraPx(int32 Px)
{
	using namespace PersonalUIBackpackPageData;
	Px = FMath::Max(0, Px);
	if (Px == ExtraPx || !Canvas || !ScrollBox || !ListWheel)
	{
		using namespace PersonalUIBackpackPageData;
		return;
	}
	ExtraPx = Px;
	// The pack list takes the room (after-merge build 1: any number of pixels; the list's box can end inside a slot row).
	const int32 Extra = Px;
	auto Css = [this](float Value) { return PersonalUISizes::CssPx(Value, Step); };
	Canvas->SetSizePx(FIntPoint(Css(WidthCss), PageHeightPx(Step) + Extra));
	ColumnCanvas->SetSizePx(Canvas->GetSizePx());
	Canvas->SetRect(ListWheel.ToSharedRef(), FIntRect(Css(ListX), Css(ListY), Css(ListX) + Css(ListW), Css(ListY) + ListHeightPx(Step) + Extra));
	ScrollBox->SetViewHeightPx(ListHeightPx(Step) + Extra);
	Invalidate(EInvalidateWidgetReason::Layout);
}

TSharedPtr<SPersonalUIItemSlot> SPersonalUIBackpackPage::FindItemSlot(int32 Guid) const
{
	using namespace PersonalUIBackpackPageData;
	if (Guid == 0)
	{
		using namespace PersonalUIBackpackPageData;
		return nullptr;
	}
	for (const TSharedPtr<FBlock>& Block : Blocks)
	{
		using namespace PersonalUIBackpackPageData;
		const FPersonalUIBackpackPack* Pack = Shown.FindPack(Block->Guid);
		for (int32 S = 0; Pack && S < Pack->Items.Num() && S < Block->Slots.Num(); ++S)
		{
			using namespace PersonalUIBackpackPageData;
			if (Pack->Items[S].Guid == Guid)
			{
				return Block->Slots[S];
			}
		}
	}
	for (int32 P = 0; P < Shown.Worn.Num(); ++P)
	{
		using namespace PersonalUIBackpackPageData;
		if (Shown.Worn[P].Guid == Guid)
		{
			using namespace PersonalUIBackpackPageData;
			return GetPlaceSlot(P);
		}
	}
	return nullptr;
}

void SPersonalUIBackpackPage::RebuildHeadings()
{
	using namespace PersonalUIBackpackPageData;
	bool bAny = false;
	for (const TSharedPtr<FBlock>& Block : Blocks)
	{
		using namespace PersonalUIBackpackPageData;
		if (const FPersonalUIBackpackPack* Pack = Shown.FindPack(Block->Guid))
		{
			using namespace PersonalUIBackpackPageData;
			BuildBlockHeading(*Block, *Pack);
			bAny = true;
		}
	}
	if (bAny)
	{
		using namespace PersonalUIBackpackPageData;
		LayoutList();
		Invalidate(EInvalidateWidgetReason::Layout);
	}
}

bool SPersonalUIBackpackPage::OpenPackMenu(int32 PackGuid, FVector2D Absolute)
{
	using namespace PersonalUIBackpackPageData;
	if (!Shown.FindPack(PackGuid) || !Host)
	{
		using namespace PersonalUIBackpackPageData;
		return false;
	}
	TArray<FPersonalUIMenuItem> Items;
	FPersonalUIMenuItem& Rename = Items.AddDefaulted_GetRef();
	Rename.Text = TEXT("Rename Pack");
	Rename.OnPicked = FSimpleDelegate::CreateLambda([PackGuid] { PersonalUIPackNames::BeginRename(PackGuid, false); });
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack pack menu: Rename Pack"));
	return Host->OpenMenu(MoveTemp(Items), Absolute);
}

bool SPersonalUIBackpackPage::OpenSortMenu(FVector2D Absolute)
{
	using namespace PersonalUIBackpackPageData;
	if (!Host)
	{
		using namespace PersonalUIBackpackPageData;
		return false;
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack sort menu: %s chosen"), PersonalUISort::TypeName(PersonalUIBackpack::SortType()));
	return Host->OpenMenu(PersonalUIBackpack::SortMenuRows(), Absolute, PersonalUIBackpack::SortMenuMinWidthCss);
}

void SPersonalUIBackpackPage::PressItemForTests(int32 Guid, bool bCtrl, bool bShift)
{
	using namespace PersonalUIBackpackPageData;
	PersonalUIBackpack::ItemPressed(Guid, bCtrl, bShift);
	PersonalUIBackpack::ItemClicked(Guid, bCtrl, bShift);
}

bool SPersonalUIBackpackPage::TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out, bool bBlockGround) const
{
	using namespace PersonalUIBackpackPageData;
	using namespace PersonalUIBackpack;
	Out = FDropTarget();
	// Painted in the last second, and the point on the page.
	if (!Canvas || FApp::GetCurrentTime() - LastPaintTime > 1.0 || !Canvas->GetPaintSpaceGeometry().IsUnderLocation(Absolute))
	{
		using namespace PersonalUIBackpackPageData;
		return false;
	}
	auto Under = [&Absolute](const TSharedPtr<SWidget>& Widget)
	{
		using namespace PersonalUIBackpackPageData;
		return Widget && Widget->GetVisibility().IsVisible() && Widget->GetPaintSpaceGeometry().IsUnderLocation(Absolute);
	};
	for (int32 P = 0; P < PlaceHolders.Num(); ++P)
	{
		using namespace PersonalUIBackpackPageData;
		if (IsPlaceShown(P) && Under(PlaceHolders[P]))
		{
			using namespace PersonalUIBackpackPageData;
			Out.Kind = EDropKind::Equip;
			Out.Place = P;
			return true;
		}
	}
	if (Under(ModelBox))
	{
		using namespace PersonalUIBackpackPageData;
		Out.Kind = EDropKind::Equip;
		Out.Place = INDEX_NONE;
		return true;
	}
	for (int32 I = 0; I < PackSlots.Num() && I < Shown.Packs.Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		if (Under(PackSlots[I]))
		{
			using namespace PersonalUIBackpackPageData;
			Out.Kind = EDropKind::Pack;
			Out.Pack = Shown.Packs[I].Guid;
			// Stage D5 1b: with its place in the column.
			Out.Slot = I;
			return true;
		}
	}
	// Stage D5 1b: an empty place of the column (a pack dragged there goes last).
	for (int32 E = 0; E < EmptyPackPlaces.Num(); ++E)
	{
		using namespace PersonalUIBackpackPageData;
		if (Under(EmptyPackPlaces[E]))
		{
			using namespace PersonalUIBackpackPageData;
			Out.Kind = EDropKind::Pack;
			Out.Slot = Shown.Packs.Num() + E;
			return true;
		}
	}
	// A pack slot only where the list shows it.
	if (Under(ScrollBox))
	{
		using namespace PersonalUIBackpackPageData;
		for (const TSharedPtr<FBlock>& Block : Blocks)
		{
			using namespace PersonalUIBackpackPageData;
			for (int32 S = 0; S < Block->Holders.Num(); ++S)
			{
				if (Under(Block->Holders[S]))
				{
					Out.Kind = EDropKind::PackSlot;
					Out.Pack = Block->Guid;
					Out.Slot = S;
					return true;
				}
			}
		}
		// A block's ground (its heading, its grid between the slots): that block's pack.
		for (const TSharedPtr<FBlock>& Block : Blocks)
		{
			using namespace PersonalUIBackpackPageData;
			if (bBlockGround && (Under(Block->Grid) || Under(Block->Heading)))
			{
				Out.Kind = EDropKind::Pack;
				Out.Pack = Block->Guid;
				return true;
			}
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pieces

const SPersonalUIBackpackPage::FBlock* SPersonalUIBackpackPage::FindBlock(int32 PackGuid) const
{
	using namespace PersonalUIBackpackPageData;
	const TSharedPtr<FBlock>* Found = Blocks.FindByPredicate([PackGuid](const TSharedPtr<FBlock>& Each) { return Each->Guid == PackGuid; });
	return Found ? Found->Get() : nullptr;
}

TArray<int32> SPersonalUIBackpackPage::GetBlocks() const
{
	using namespace PersonalUIBackpackPageData;
	TArray<int32> Out;
	for (const TSharedPtr<FBlock>& Block : Blocks)
	{
		using namespace PersonalUIBackpackPageData;
		Out.Add(Block->Guid);
	}
	return Out;
}

TSharedPtr<SPersonalUIHeading> SPersonalUIBackpackPage::GetBlockHeading(int32 PackGuid) const
{
	using namespace PersonalUIBackpackPageData;
	const FBlock* Block = FindBlock(PackGuid);
	return Block ? Block->Heading : nullptr;
}

FString SPersonalUIBackpackPage::GetBlockName(int32 PackGuid) const
{
	using namespace PersonalUIBackpackPageData;
	const FBlock* Block = FindBlock(PackGuid);
	return Block ? Block->Name : FString();
}

TSharedPtr<SWidget> SPersonalUIBackpackPage::GetBlockGrid(int32 PackGuid) const
{
	using namespace PersonalUIBackpackPageData;
	const FBlock* Block = FindBlock(PackGuid);
	return Block ? TSharedPtr<SWidget>(Block->Grid) : nullptr;
}

int32 SPersonalUIBackpackPage::NumBlockSlots(int32 PackGuid) const
{
	using namespace PersonalUIBackpackPageData;
	const FBlock* Block = FindBlock(PackGuid);
	return Block ? Block->Slots.Num() : 0;
}

TSharedPtr<SPersonalUIItemSlot> SPersonalUIBackpackPage::GetBlockSlot(int32 PackGuid, int32 Slot) const
{
	using namespace PersonalUIBackpackPageData;
	const FBlock* Block = FindBlock(PackGuid);
	return Block && Block->Slots.IsValidIndex(Slot) ? Block->Slots[Slot] : nullptr;
}

int32 SPersonalUIBackpackPage::GetBlockSlotCount(int32 PackGuid, int32 Slot) const
{
	using namespace PersonalUIBackpackPageData;
	const FBlock* Block = FindBlock(PackGuid);
	return Block && Block->Counts.IsValidIndex(Slot) ? Block->Counts[Slot] : 0;
}

FString SPersonalUIBackpackPage::GetRatingValueText(int32 Row) const
{
	using namespace PersonalUIBackpackPageData;
	return RatingValueBlocks.IsValidIndex(Row) && RatingValueBlocks[Row] ? RatingValueBlocks[Row]->GetText().ToString() : FString();
}

void SPersonalUIBackpackPage::UpdateRatings()
{
	using namespace PersonalUIBackpackPageData;
	RatingsShown = PersonalUISelfRatings::Revision();
	const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
	const int32 LineH = PersonalUIFonts::LineHeightPx(Body, Step);
	for (int32 I = 0; I < RatingValueBlocks.Num() && I < RatingRowRects.Num(); ++I)
	{
		using namespace PersonalUIBackpackPageData;
		const FString Text = PersonalUISelfRatings::RowText(I);
		if (!RatingValueBlocks[I] || RatingValueBlocks[I]->GetText().ToString() == Text)
		{
			continue;
		}
		RatingValueBlocks[I]->SetText(FText::FromString(Text));
		// Right-aligned on the row, its 8 css px padding after it, as wide as the new text.
		const FIntRect& Row = RatingRowRects[I];
		const int32 Pad8 = PersonalUISizes::CssPx(8.f, Step);
		const int32 W = PersonalUIFonts::WidthPx(Text, BodyBold(), Step);
		const int32 TextTop = Row.Min.Y + (Row.Height() - LineH) / 2;
		Canvas->SetRect(RatingValueTexts[I].ToSharedRef(), FIntRect(Row.Max.X - Pad8 - W, TextTop, Row.Max.X - Pad8, TextTop + LineH));
	}
}

TArray<TSharedPtr<SPersonalUIGem>> SPersonalUIBackpackPage::GetAllGems() const
{
	using namespace PersonalUIBackpackPageData;
	TArray<TSharedPtr<SPersonalUIGem>> Out;
	if (RatingsHeading)
	{
		using namespace PersonalUIBackpackPageData;
		Out.Append(RatingsHeading->GetGems());
	}
	Out.Add(TargetGem);
	Out.Append(LargeGems);
	for (const TSharedPtr<FBlock>& Block : Blocks)
	{
		using namespace PersonalUIBackpackPageData;
		Out.Append(Block->Heading->GetGems());
	}
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Tooltips

void SPersonalUIBackpackPage::AddTip(const TSharedPtr<SWidget>& Widget, const FString& Text)
{
	using namespace PersonalUIBackpackPageData;
	Host->AddTip(Widget, Text);
}

FString SPersonalUIBackpackPage::ModelTipText() const
{
	using namespace PersonalUIBackpackPageData;
	const int32 Guid = ModelHit ? ModelHit->HoverItem() : 0;
	for (int32 P = 0; Guid != 0 && P < Shown.Worn.Num(); ++P)
	{
		using namespace PersonalUIBackpackPageData;
		if (Shown.Worn[P].Guid == Guid)
		{
			return Shown.Worn[P].Tip;
		}
	}
	return FString();
}

FString SPersonalUIBackpackPage::TipFor(const TSharedPtr<SWidget>& Widget) const
{
	using namespace PersonalUIBackpackPageData;
	return Host->TipFor(Widget);
}

void SPersonalUIBackpackPage::OpenTip(const FString& Text, FVector2D AbsoluteAt)
{
	using namespace PersonalUIBackpackPageData;
	Host->OpenTip(Text, AbsoluteAt);
}

FString SPersonalUIBackpackPage::GetOpenTipText() const
{
	using namespace PersonalUIBackpackPageData;
	return Host ? Host->GetOpenTipText() : FString();
}

bool SPersonalUIBackpackPage::ShowTipFor(const TSharedPtr<SWidget>& Widget)
{
	using namespace PersonalUIBackpackPageData;
	return Host->ShowTipFor(Widget);
}

void SPersonalUIBackpackPage::CloseTip()
{
	using namespace PersonalUIBackpackPageData;
	if (Host)
	{
		using namespace PersonalUIBackpackPageData;
		Host->CloseTip();
	}
}

SPersonalUIBackpackPage::~SPersonalUIBackpackPage()
{
	// This page is already gone from the live pages (its weak pointer has expired): none left means the last one closed.
	if (PersonalUIBackpack::Pages().Num() == 0)
	{
		PersonalUISelfRatings::OnLastPageClosed();
	}
}

void SPersonalUIBackpackPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace PersonalUIBackpackPageData;
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Stage D3: the window's bottom edge gives the page more room; the pack list takes it. After-merge build 1: by the pixel, from the
	// same base the page is laid out from (PageHeightPx, the window's body in whole pixels, not 650 css px rounded on its own).
	SetExtraPx(PersonalUIPaint::SizePx(AllottedGeometry).Y - PageHeightPx(Step));
	// After-merge build 1: the Ratings rows follow the answers about oneself (a number compared; texts set only on a new answer).
	PersonalUISelfRatings::Tick();
	if (PersonalUISelfRatings::Revision() != RatingsShown)
	{
		UpdateRatings();
	}
	ApplyPendingScroll();
	Host->TickTips(InCurrentTime);
}

void SPersonalUIBackpackPage::ScrollToBlock(int32 PackGuid)
{
	using namespace PersonalUIBackpackPageData;
	PendingScrollBlock = PackGuid;
	PendingScrollTries = 0;
	ApplyPendingScroll();
}

int32 SPersonalUIBackpackPage::GetBlockTopPx(int32 PackGuid) const
{
	using namespace PersonalUIBackpackPageData;
	const FBlock* Block = FindBlock(PackGuid);
	return Block ? Block->TopPx : INDEX_NONE;
}

void SPersonalUIBackpackPage::ApplyPendingScroll()
{
	using namespace PersonalUIBackpackPageData;
	if (PendingScrollBlock == 0 || !ScrollBox || !ListCanvas)
	{
		using namespace PersonalUIBackpackPageData;
		return;
	}
	const FBlock* Block = FindBlock(PendingScrollBlock);
	// The list's size is known once Slate measured it again after the block was laid out (a frame later); a few frames at most.
	const bool bMeasured = FMath::Abs(ScrollBox->MaxOffsetPx() - float(FMath::Max(0, ListCanvas->GetSizePx().Y - ScrollBox->ViewPx()))) < 1.5f;
	if (!Block || (!bMeasured && ++PendingScrollTries < 10))
	{
		using namespace PersonalUIBackpackPageData;
		if (!Block && ++PendingScrollTries >= 10)
		{
			using namespace PersonalUIBackpackPageData;
			PendingScrollBlock = 0;
		}
		return;
	}
	const float View = float(ScrollBox->ViewPx());
	const float Offset = ScrollBox->GetOffsetPx();
	const float Top = float(FMath::Max(0, Block->TopPx - PersonalUISizes::CssPx(ListPadTop, Step)));
	// Already whole in view: it stays; else its heading at the top.
	if (Top < Offset || float(Block->BottomPx) > Offset + View)
	{
		using namespace PersonalUIBackpackPageData;
		ScrollBox->SetOffsetPx(Top);
	}
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack block of 0x%08X scrolled into view (offset %.0f px)"), uint32(PendingScrollBlock), ScrollBox->GetOffsetPx());
	PendingScrollBlock = 0;
	Invalidate(EInvalidateWidgetReason::Layout);
}

int32 SPersonalUIBackpackPage::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIBackpackPageData;
	LastPaintTime = Args.GetCurrentTime();
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
}
