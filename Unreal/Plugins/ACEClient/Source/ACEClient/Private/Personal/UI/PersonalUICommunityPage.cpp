#include "Personal/UI/PersonalUICommunityPage.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUICommunity.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITableHead.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUICommunityPageData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	float UnitsOf(int32 Px)
	{
		return PersonalUIScale::Units(Px);
	}

	FLinearColor Srgb(uint32 Rgb)
	{
		return FLinearColor::FromSRGBColor(FColor(uint8(Rgb >> 16), uint8(Rgb >> 8), uint8(Rgb)));
	}

	FLinearColor Good() { return Srgb(0x79D279); }
	FLinearColor Gold400() { return Srgb(0xCAB06D); }
	FLinearColor Gold800() { return Srgb(0x613610); }
	FLinearColor TableGround() { return Srgb(0x070708); }

	PersonalUIFonts::FSpec Body() { return PersonalUIFonts::Body(); }
	PersonalUIFonts::FSpec BodyBold()
	{
		PersonalUIFonts::FSpec S = PersonalUIFonts::Body();
		S.bBold = true;
		return S;
	}
	PersonalUIFonts::FSpec HeadSpec()
	{
		PersonalUIFonts::FSpec S = PersonalUIFonts::Body();
		S.bBold = true;
		S.SpacingEm = 0.04f;
		return S;
	}
	/** The name block's name: bold 17/22, 0.04em, gold-100 (as the Character page's name). */
	/** The text's line (21 css px since 2026-11-27), a value row (28), a table's head row and rows (the line and 8: 29). */
	float LineCss() { return float(PersonalUISizes::TextLineCss); }
	float ValueRowCss() { return float(PersonalUISizes::ValueRowCss); }
	float TableRowCss() { return float(PersonalUISizes::TextLineCss) + 8.f; }
	/**
	 * Allegiance and Fellowship (gvbz, 2026-11-27): the left column 330 css px; the Vassals and Fellows boxes the same rectangle,
	 * at 370,44 to the content area's right and bottom line (486 by 554 css px at the card's size; SPersonalUICommunityPage::ListW
	 * and ListH).
	 */
	constexpr float LeftColumnCss = 330.f;
	constexpr float ListXCss = 370.f, ListYCss = 44.f;
	/** Friends and Squelch: the right column, 300 css px at the content area's right (Friends' heading runs 4 further, as the card). */
	constexpr float RightColumnCss = 300.f;

	PersonalUIFonts::FSpec NameSpec()
	{
		PersonalUIFonts::FSpec S = PersonalUIFonts::Body();
		S.bBold = true;
		S.Css = 17.f;
		S.LineCss = 22.f;
		S.SpacingEm = 0.04f;
		return S;
	}

	FText Txt(const FString& S) { return FText::FromString(S); }

	FString& LabelsForTests()
	{
		static FString Text;
		return Text;
	}

	FString LabelText(const FString& S) { return LabelsForTests().IsEmpty() ? S : LabelsForTests(); }
	FText Label(const FString& S) { return Txt(LabelText(S)); }

	/** One line in a box BoxH pixels high, centered on its capitals (the theme's rule), aligned as asked. */
	TSharedRef<SBox> CenteredLine(const TAttribute<FText>& Text, const FSlateFontInfo& Font, const TAttribute<FSlateColor>& Color, int32 BoxH, int32 Step,
		EHorizontalAlignment Align = HAlign_Left)
	{
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, UnitsOf(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(Color).Clipping(EWidgetClipping::ClipToBounds)
			];
	}

	/** One line in its CSS line box (the glyphs half-leaded in it as CSS places them). */
	TSharedRef<SBox> CssLine(const TAttribute<FText>& Text, const PersonalUIFonts::FSpec& S, const TAttribute<FSlateColor>& Color, int32 Step)
	{
		const int32 H = PersonalUIFonts::LineHeightPx(S, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top).HeightOverride(UnitsOf(H))
			.Padding(0.f, UnitsOf(PersonalUIFonts::LineTopPx(H, S, Step)), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(PersonalUIFonts::Font(S)).ColorAndOpacity(Color)
			];
	}

	TArray<FString> WrapLines(const FString& Text, const PersonalUIFonts::FSpec& S, int32 WidthPx, int32 Step)
	{
		TArray<FString> Lines, Words;
		Text.ParseIntoArray(Words, TEXT(" "), true);
		FString Line;
		for (const FString& Word : Words)
		{
			const FString Candidate = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
			if (!Line.IsEmpty() && PersonalUIFonts::WidthPx(Candidate, S, Step) > WidthPx)
			{
				Lines.Add(Line);
				Line = Word;
			}
			else
			{
				Line = Candidate;
			}
		}
		Lines.Add(Line);
		return Lines;
	}

	class SPainted : public SLeafWidget
	{
	public:
		using FPaint = TFunction<void(FSlateWindowElementList&, int32, const FGeometry&, FIntPoint)>;
		SLATE_BEGIN_ARGS(SPainted) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_END_ARGS()
		void Construct(const FArguments&, FPaint InPaint) { Paint = MoveTemp(InPaint); }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer,
			const FWidgetStyle&, bool) const override
		{
			if (Paint)
			{
				Paint(Out, Layer, G, PersonalUIPaint::SizePx(G));
			}
			return Layer + 2;
		}
	private:
		FPaint Paint;
	};

}

// The helpers above are used inside each function (a file-wide using would reach the files a unity build puts after this one).

// ---------------------------------------------------------------------------------------------------------------------------
// A fellow's vitals bar

void SPersonalUIVitalBar::Construct(const FArguments& InArgs)
{
	using namespace PersonalUICommunityPageData;
	Kind = InArgs._Kind;
	Current = InArgs._Current;
	Maximum = InArgs._Maximum;
	SetVisibility(EVisibility::HitTestInvisible);
	const int32 Step = PersonalUIScale::Step();
	// The numbers: bold 10 px, ink, a black outline, centered on the bar's inside (2 css px border).
	FSlateFontInfo Font = PersonalUIFonts::Font(BodyBold());
	Font.Size = 10.f * 0.75f;
	Font.LetterSpacing = 0;
	Font.OutlineSettings.OutlineSize = FMath::Max(1, Css(1.f, Step));
	Font.OutlineSettings.OutlineColor = FLinearColor::Black;
	const int32 Inside = Css(20.f, Step) - 2 * Css(2.f, Step);
	TSharedRef<SBox> Text = CenteredLine(TAttribute<FText>::CreateSP(this, &SPersonalUIVitalBar::GetTextAttr), Font, FSlateColor(PersonalUIText::Ink()), Inside, Step, HAlign_Center);
	TextBox = Text;
	ChildSlot
	[
		SNew(SBox).Padding(0.f, UnitsOf(Css(2.f, Step)), 0.f, 0.f).HAlign(HAlign_Fill).VAlign(VAlign_Top)
		[
			SNew(SBox).HeightOverride(UnitsOf(Inside))[Text]
		]
	];
}

FText SPersonalUIVitalBar::GetTextAttr() const
{
	return FText::FromString(GetText());
}

float SPersonalUIVitalBar::GetShare() const
{
	const int32 Max = Maximum.Get(0);
	return Max > 0 ? FMath::Clamp(float(Current.Get(0)) / float(Max), 0.f, 1.f) : 0.f;
}

FString SPersonalUIVitalBar::GetText() const
{
	return FString::Printf(TEXT("%d/%d"), Current.Get(0), Maximum.Get(0));
}

FName SPersonalUIVitalBar::PieceName(int32 InKind, bool bFull)
{
	static const TCHAR* Kinds[] = {TEXT("health"), TEXT("stamina"), TEXT("mana")};
	return FName(*FString::Printf(TEXT("meter_vital_sm_%s_%s"), Kinds[FMath::Clamp(InKind, 0, 2)], bFull ? TEXT("full") : TEXT("empty")));
}

int32 SPersonalUIVitalBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUICommunityPageData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// Baked 146 css px wide; the three share the row (150 each when the list has no bar, 2026-11-27): the ends 1:1, the middle stretched.
	const int32 Cap = Css(5.f, PersonalUIScale::Step());
	PersonalUIControlsData::PaintImageStretched(OutDrawElements, LayerId, AllottedGeometry, PieceName(Kind, false), 0, 0, Size.X, Size.Y, Cap);
	const float Share = GetShare();
	if (Share > 0.f)
	{
		// The full piece over it, cut off at the share from the left (a full bar keeps its right border).
		const int32 End = Share >= 1.f ? Size.X : FMath::RoundToInt(Size.X * Share);
		const FSlateRect Clip(FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(-8.0, -8.0) / AllottedGeometry.Scale)),
			FVector2D(AllottedGeometry.LocalToAbsolute(FVector2D(double(End), double(Size.Y + 8)) / AllottedGeometry.Scale)));
		OutDrawElements.PushClip(FSlateClippingZone(Clip));
		PersonalUIControlsData::PaintImageStretched(OutDrawElements, LayerId + 1, AllottedGeometry, PieceName(Kind, true), 0, 0, Size.X, Size.Y, Cap);
		OutDrawElements.PopClip();
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The page

void SPersonalUICommunityPage::Construct(const FArguments& InArgs)
{
	WindowId = InArgs._WindowId;
	Page = InArgs._Page;
	SetVisibility(EVisibility::SelfHitTestInvisible);
	Shown = PersonalUICommunity::Current();
	Build();
}

void SPersonalUICommunityPage::SetLabelsForTests(const FString& Text)
{
	using namespace PersonalUICommunityPageData;
	LabelsForTests() = Text;
}

FIntRect SPersonalUICommunityPage::RectCss(float X, float Y, float W, float H) const
{
	using namespace PersonalUICommunityPageData;
	return FIntRect(Css(X, Step), Css(Y, Step), Css(X + W, Step), Css(Y + H, Step));
}

void SPersonalUICommunityPage::Clear()
{
	ScrollBox.Reset();
	Headings.Reset();
	HeadingTexts.Reset();
	Texts.Reset();
	TextStrings.Reset();
	Labels.Reset();
	LabelTexts.Reset();
	Rule.Reset();
	Buttons.Reset();
	ButtonOrder.Reset();
	Checks.Reset();
	CheckOptions.Reset();
	Field.Reset();
	MonarchRow.Reset();
	PatronRow.Reset();
	RowIds.Reset();
	RowNames.Reset();
	Rows.Reset();
	RowCells.Reset();
	RowBars.Reset();
	TableHead.Reset();
	HeadBoxes.Reset();
	HeadingEnd.Reset();
	SelectedHeading.Reset();
}

TArray<FString> SPersonalUICommunityPage::Shape() const
{
	TArray<FString> S;
	S.Add(FString::FromInt(int32(Page)));
	switch (Page)
	{
	case EPersonalUICommunityPage::Allegiance:
	{
		const FPersonalUIAllegiance& A = Shown.Allegiance;
		S.Add(FString::Printf(TEXT("%d%d%d"), A.bAny ? 1 : 0, A.bMonarchRow ? 1 : 0, A.bPatronRow ? 1 : 0));
		for (const FPersonalUIAllegianceMember& V : A.Vassals)
		{
			S.Add(FString::Printf(TEXT("%d|%s"), V.Guid, *V.Name));
		}
		break;
	}
	case EPersonalUICommunityPage::Fellowship:
		S.Add(Shown.Fellowship.bIn ? (Shown.Fellowship.bOpen ? TEXT("in open") : TEXT("in")) : TEXT("new"));
		for (const FPersonalUIFellow& F : Shown.Fellowship.Fellows)
		{
			S.Add(FString::Printf(TEXT("%d|%s"), F.Guid, *F.Name));
		}
		break;
	case EPersonalUICommunityPage::Friends:
		S.Add(FString::FromInt(PersonalUICommunity::SelectedFriend(WindowId)));
		for (const FPersonalUIFriend& F : Shown.Friends)
		{
			S.Add(FString::Printf(TEXT("%d|%s|%d"), F.Guid, *F.Name, F.bOnline ? 1 : 0));
		}
		break;
	default:
	{
		const TPair<int32, FString> Sel = PersonalUICommunity::SelectedSquelch(WindowId);
		S.Add(FString::Printf(TEXT("%d|%s"), Sel.Key, *Sel.Value));
		for (const FPersonalUISquelch& Q : Shown.Squelches)
		{
			S.Add(FString::Printf(TEXT("%d|%s|%d"), Q.Guid, *Q.Name, Q.bAccount ? 1 : 0));
		}
		break;
	}
	}
	return S;
}

void SPersonalUICommunityPage::Build()
{
	using namespace PersonalUICommunityPageData;
	// A name typed in the field stays across a rebuild (a list changed while typing).
	const FString Typed = Field ? Field->GetText().ToString() : FString();
	Step = PersonalUIScale::Step();
	Clear();
	BuiltShape = Shape();
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Community"));
	const FIntPoint SizePx(Css(PersonalUIMenu::InsideWidthCss, Step), Css(PersonalUIMenu::InsideHeightCss, Step) - PersonalUIMenu::RowsPx(Section, Step));
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(SizePx);
	Area = FPersonalUIPageArea::ForSection(Section, Step);
	switch (Page)
	{
	case EPersonalUICommunityPage::Allegiance: BuildAllegiance(); break;
	case EPersonalUICommunityPage::Fellowship: BuildFellowship(); break;
	case EPersonalUICommunityPage::Friends: BuildFriends(); break;
	default: BuildSquelch(); break;
	}
	if (Field && !Typed.IsEmpty())
	{
		Field->SetText(Txt(Typed));
	}
	ChildSlot[Canvas.ToSharedRef()];
	UpdateAvailability();
}

void SPersonalUICommunityPage::Show(const FPersonalUICommunitySnapshot& Snapshot)
{
	Shown = Snapshot;
	if (Canvas && Shape() != BuiltShape)
	{
		Build();
	}
	UpdateAvailability();
}

void SPersonalUICommunityPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (Step != PersonalUIScale::Step() || Shape() != BuiltShape)
	{
		Build();
		return;
	}
	UpdateAvailability();
}

float SPersonalUICommunityPage::ListW() const
{
	using namespace PersonalUICommunityPageData;
	return Area.Right() - ListXCss;
}

float SPersonalUICommunityPage::ListH() const
{
	using namespace PersonalUICommunityPageData;
	return Area.FillTo(ListYCss);
}

float SPersonalUICommunityPage::RightColumnX() const
{
	using namespace PersonalUICommunityPageData;
	return Area.Right() - RightColumnCss;
}

// --- Pieces ------------------------------------------------------------------------------------------------------------------

void SPersonalUICommunityPage::AddText(const FString& Text, float X, float Y, float W, float H, const FSlateFontInfo& Font, const FLinearColor& Color, bool bCenter)
{
	using namespace PersonalUICommunityPageData;
	const FIntRect R = RectCss(X, Y, W, H);
	TSharedRef<SBox> Box = CenteredLine(Txt(Text), Font, FSlateColor(Color), R.Height(), Step, bCenter ? HAlign_Center : HAlign_Left);
	Texts.Add(Box);
	TextStrings.Add(Text);
	Canvas->Add(Box, R);
}

void SPersonalUICommunityPage::AddLabel(const FString& Text, float X, float Y, float W)
{
	using namespace PersonalUICommunityPageData;
	// A field's label (ink, the body) over the field, on its capitals in its line's box (21 css px).
	// Its top where the card puts it, as high as the line in whole pixels (rounding both edges could make it a pixel shorter).
	const FIntRect C = RectCss(X, Y, W, LineCss());
	const FIntRect R(C.Min, FIntPoint(C.Max.X, C.Min.Y + PersonalUIFonts::LineHeightPx(Body(), Step)));
	TSharedRef<SBox> Box = CenteredLine(Label(Text), PersonalUIFonts::Font(Body()), FSlateColor(PersonalUIText::Ink()), R.Height(), Step);
	Labels.Add(Box);
	LabelTexts.Add(Text);
	Canvas->Add(Box, R);
}

TSharedRef<SPersonalUIButton> SPersonalUICommunityPage::AddButton(const FString& Word, float X, float Y, float W, bool bLow, FSimpleDelegate Do,
	TAttribute<bool> bWaiting, const FString& Caption)
{
	using namespace PersonalUICommunityPageData;
	// W 0: the label's CSS width (at least 96); else the place's width, each edge rounded from its own css place.
	const FIntRect Place = RectCss(X, Y, W > 0.f ? W : 0.f, 32.f);
	TSharedPtr<SPersonalUIButton> B;
	SAssignNew(B, SPersonalUIButton).Text(Label(Caption.IsEmpty() ? Word : Caption)).bLow(bLow).bCssWidth(true).FixedWidthPx(W > 0.f ? Place.Width() : 0)
		.bWaiting(bWaiting).OnClicked(Do);
	Canvas->Add(B.ToSharedRef(), FIntRect(Place.Min, Place.Min + FIntPoint(B->GetWidthPx(), PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step))));
	Buttons.Add(Word, B);
	ButtonOrder.Add(Word);
	return B.ToSharedRef();
}

void SPersonalUICommunityPage::AddCheck(int32 Option, const TCHAR* Text, float X, float Y, float W)
{
	using namespace PersonalUICommunityPageData;
	// A check box for a character option: its value is the option's (followed live); a click sets the option as retail's panel does.
	const TWeakPtr<SPersonalUICommunityPage> Weak = SharedThis(this);
	TSharedRef<SPersonalUICheck> Check = SNew(SPersonalUICheck).Text(Label(Text)).WrapWidthCss(int32(W))
		.bChecked_Lambda([Weak, Option] { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return P && P->Shown.Option(Option); })
		.OnChanged(FOnPersonalUIBool::CreateLambda([Option](bool bOn) { PersonalUICommunity::SetOption(Option, bOn, TEXT("click")); }));
	Checks.Add(Option, Check);
	CheckOptions.Add(Option);
	// The row: its column's width (a label that does not fit wraps), else the control, space-3 and the label; a line per label line.
	const int32 Line = PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, Step);
	const int32 Box = PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step);
	const int32 Width = W > 0.f ? Css(W, Step) : Box + PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step)
		+ PersonalUIText::CssWidthPx(LabelText(Text), PersonalUISizes::EText::Body, Step);
	const FIntPoint Min(Css(X, Step), Css(Y, Step));
	Canvas->Add(Check, FIntRect(Min, Min + FIntPoint(Width, FMath::Max(Box, Line * FMath::Max(1, Check->GetLabelLines().Num())))));
}

void SPersonalUICommunityPage::AddOptions(float Y)
{
	// The four fellowship options (retail's panel: Ignore Fellowship Requests 0x02, Auto-accept 0x12, Share Experience 0x0F, Share
	// Loot 0x11), 8 css px apart; a label of two lines takes two lines (42 css px since 2026-11-27).
	using namespace PersonalUICommunityPageData;
	const float L = LineCss();
	AddCheck(PersonalUICommunityOption::IgnoreFellowshipRequests, TEXT("Ignore Fellowship Requests"), 28.f, Y, 306.f);
	AddCheck(PersonalUICommunityOption::AutoAcceptFellowshipRequests, TEXT("Automatically Accept Fellowship Requests"), 28.f, Y + L + 8.f, 306.f);
	AddCheck(PersonalUICommunityOption::ShareFellowshipXP, TEXT("Share Fellowship Experience and Luminance"), 28.f, Y + 3.f * L + 16.f, 306.f);
	AddCheck(PersonalUICommunityOption::ShareFellowshipLoot, TEXT("Share Fellowship Loot"), 28.f, Y + 5.f * L + 24.f, 306.f);
}

int32 SPersonalUICommunityPage::SelectedRow() const
{
	switch (Page)
	{
	case EPersonalUICommunityPage::Allegiance: return RowIds.IndexOfByKey(PersonalUICommunity::SelectedVassal(WindowId));
	case EPersonalUICommunityPage::Fellowship: return RowIds.IndexOfByKey(PersonalUICommunity::SelectedFellow(WindowId));
	case EPersonalUICommunityPage::Friends: return RowIds.IndexOfByKey(PersonalUICommunity::SelectedFriend(WindowId));
	default:
	{
		const TPair<int32, FString> Sel = PersonalUICommunity::SelectedSquelch(WindowId);
		for (int32 I = 0; I < RowIds.Num(); ++I)
		{
			if (RowIds[I] == Sel.Key && RowNames[I] == Sel.Value && !Sel.Value.IsEmpty())
			{
				return I;
			}
		}
		return INDEX_NONE;
	}
	}
}

void SPersonalUICommunityPage::ClickRow(int32 Index)
{
	if (!RowIds.IsValidIndex(Index))
	{
		return;
	}
	switch (Page)
	{
	case EPersonalUICommunityPage::Allegiance: PersonalUICommunity::SelectVassal(WindowId, RowIds[Index]); break;
	case EPersonalUICommunityPage::Fellowship: PersonalUICommunity::SelectFellow(WindowId, RowIds[Index]); break;
	case EPersonalUICommunityPage::Friends: PersonalUICommunity::SelectFriend(WindowId, RowIds[Index]); break;
	default: PersonalUICommunity::SelectSquelch(WindowId, RowIds[Index], RowNames[Index]); break;
	}
	if (Shape() != BuiltShape)
	{
		Build();
	}
	UpdateAvailability();
}

FString SPersonalUICommunityPage::FieldText() const
{
	return Field ? Field->GetText().ToString().TrimStartAndEnd() : FString();
}

TSharedPtr<SPersonalUIButton> SPersonalUICommunityPage::GetButton(const FString& Word) const
{
	return Buttons.FindRef(Word);
}

TArray<FString> SPersonalUICommunityPage::GetButtonWords() const
{
	return ButtonOrder;
}

TSharedPtr<SPersonalUICheck> SPersonalUICommunityPage::GetCheck(int32 Option) const
{
	return Checks.FindRef(Option);
}

void SPersonalUICommunityPage::UpdateAvailability()
{
	using namespace PersonalUICommunityModel;
	// Set on the pieces themselves (an enabled state bound to a function is read only when the piece is painted).
	auto Set = [this](const TCHAR* Word, bool bOn)
	{
		if (const TSharedPtr<SPersonalUIButton> B = Buttons.FindRef(Word))
		{
			B->SetEnabled(bOn);
		}
	};
	const FPersonalUICommunitySnapshot& S = Shown;
	switch (Page)
	{
	case EPersonalUICommunityPage::Allegiance:
		Set(TEXT("Swear"), CanSwear(S));
		Set(TEXT("Break"), CanBreak(S));
		Set(TEXT("Kick"), CanKick(S, PersonalUICommunity::SelectedVassal(WindowId)));
		break;
	case EPersonalUICommunityPage::Fellowship:
	{
		const int32 Sel = PersonalUICommunity::SelectedFellow(WindowId);
		Set(TEXT("Create Fellowship"), CanCreate(S));
		Set(TEXT("Leader"), CanLeader(S, Sel));
		Set(TEXT("Quit"), CanQuit(S));
		Set(TEXT("Open"), CanOpen(S));
		Set(TEXT("Recruit"), CanRecruit(S));
		Set(TEXT("Dismiss"), CanDismiss(S, Sel));
		Set(TEXT("Disband"), CanDisband(S));
		break;
	}
	case EPersonalUICommunityPage::Friends:
	{
		const int32 Sel = PersonalUICommunity::SelectedFriend(WindowId);
		Set(TEXT("Send Tell"), CanTell(S, Sel));
		Set(TEXT("Remove"), CanRemoveFriend(S, Sel));
		Set(TEXT("Add"), CanAddFriend(S));
		break;
	}
	default:
	{
		const TPair<int32, FString> Sel = PersonalUICommunity::SelectedSquelch(WindowId);
		Set(TEXT("Remove"), CanRemoveSquelch(S, Sel.Key, Sel.Value));
		Set(TEXT("Squelch Character"), CanSquelch(S));
		Set(TEXT("Squelch Account"), CanSquelch(S));
		break;
	}
	}
}

// --- Allegiance --------------------------------------------------------------------------------------------------------------

void SPersonalUICommunityPage::BuildAllegiance()
{
	using namespace PersonalUICommunityPageData;
	// MenuCommunity (Allegiance): the left column (330 css px at 16, as Fellowship's since 2026-11-27): the name and the rank line,
	// the gem rule, Monarch with its row, Patron with its row, Ignore Allegiance Requests, Swear, Break, Kick; the right column (at
	// 370 to the content area's right): Vassals over its list, the same rectangle as Fellowship's Fellows box, down to the bottom line.
	const float W = LeftColumnCss;
	const float RuleTop = 37.5f + LineCss() + 12.5f;
	const float MonarchTop = RuleTop + 18.f, PatronTop = MonarchTop + 32.f + ValueRowCss() + 12.f;
	const float CheckTop = PatronTop + 32.f + ValueRowCss() + 20.f, ButtonTop = CheckTop + LineCss() + 20.f;
	const FPersonalUIAllegiance& A = Shown.Allegiance;
	const TWeakPtr<SPersonalUICommunityPage> Weak = SharedThis(this);
	FSlateFontInfo NameFont = PersonalUIFonts::Font(NameSpec());
	AddText(A.bAny ? A.Name : FString(), 16.f, 16.f, W, 22.f, NameFont, PersonalUIText::Gold100(), true);
	AddText(PersonalUICommunityModel::RankLine(A), 16.f, 37.5f, W, LineCss(), PersonalUIFonts::Font(Body()), PersonalUIText::InkMuted(), true);
	TSharedRef<SPersonalUIRule> TheRule = SNew(SPersonalUIRule).WidthCss(int32(W)).bGem(true);
	Rule = TheRule;
	Canvas->Add(TheRule, RectCss(16.f, RuleTop, W, 6.f));
	auto AddHeading = [this](const FString& Text, float X, float Y, float W)
	{
		TSharedRef<SPersonalUIHeading> H = SNew(SPersonalUIHeading).Text(Label(Text)).WidthCss(int32(W));
		Headings.Add(H);
		HeadingTexts.Add(Text);
		Canvas->Add(H, RectCss(X, Y, W, 20.f));
		return H;
	};
	// Retail hides the monarch's field for the monarch and with no allegiance, and the patron's when the patron is the monarch (the
	// monarch's field then reads Patron / Monarch).
	if (A.bMonarchRow)
	{
		AddHeading(A.bPatronRow ? TEXT("Monarch") : TEXT("Patron / Monarch"), 16.f, MonarchTop, W);
		SAssignNew(MonarchRow, SPersonalUICharacterRow).PadCss(8).bBand(false).Label(Txt(A.Monarch.Name))
			.Value_Lambda([Weak] { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return Txt(P ? PersonalUICommunityModel::FollowersText(P->Shown.Allegiance.MonarchFollowers) : FString()); })
			.Visibility(EVisibility::HitTestInvisible);
		Canvas->Add(MonarchRow.ToSharedRef(), RectCss(16.f, MonarchTop + 32.f, W, ValueRowCss()));
	}
	if (A.bPatronRow)
	{
		AddHeading(TEXT("Patron"), 16.f, PatronTop, W);
		SAssignNew(PatronRow, SPersonalUICharacterRow).PadCss(8).bBand(false).Label(Txt(A.Patron.Name)).Value(Txt(A.Patron.Title))
			.ValueColor(FSlateColor(PersonalUIText::Ink())).Visibility(EVisibility::HitTestInvisible);
		Canvas->Add(PatronRow.ToSharedRef(), RectCss(16.f, PatronTop + 32.f, W, ValueRowCss()));
	}
	AddCheck(PersonalUICommunityOption::IgnoreAllegianceRequests, TEXT("Ignore Allegiance Requests"), 16.f, CheckTop, W);
	AddButton(TEXT("Swear"), 16.f, ButtonTop, 96.f, false, FSimpleDelegate::CreateLambda([] { PersonalUICommunity::Swear(TEXT("click")); }));
	AddButton(TEXT("Break"), 120.f, ButtonTop, 96.f, false, FSimpleDelegate::CreateLambda([] { PersonalUICommunity::AskBreak(TEXT("click")); }));
	AddButton(TEXT("Kick"), 224.f, ButtonTop, 96.f, false, FSimpleDelegate::CreateLambda([Weak]
	{
		if (const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin())
		{
			PersonalUICommunity::Kick(PersonalUICommunity::SelectedVassal(P->WindowId), TEXT("click"));
		}
	}));
	AddHeading(TEXT("Vassals"), ListXCss, 16.f, ListW());
	// The list: list rows of 32 css px, the vassal's titled name and XP Produced at the right (muted); to the box's edge while the bar
	// is hidden.
	const FIntRect BoxRect = RectCss(ListXCss, ListYCss, ListW(), ListH());
	const int32 ContentW = BoxRect.Width() - SPersonalUIScrollbar::ThicknessPx();
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	Content->SetFollowWidth(true);
	for (int32 I = 0; I < A.Vassals.Num(); ++I)
	{
		const int32 Guid = A.Vassals[I].Guid;
		TSharedRef<SPersonalUIListRow> Row = SNew(SPersonalUIListRow).Text(Txt(A.Vassals[I].Name))
			.EndText(Txt(PersonalUICommunityModel::XPText(A.Vassals[I].XP)))
			.bSelected_Lambda([Weak, Guid] { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return P && PersonalUICommunity::SelectedVassal(P->WindowId) == Guid; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I] { if (const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin()) P->ClickRow(I); }));
		Rows.Add(Row);
		RowIds.Add(Guid);
		RowNames.Add(A.Vassals[I].Name);
		RowCells.Add({Row->GetTextBox(), Row->GetEndBox()});
		Content->Add(Row, FIntRect(0, Css(32.f * I, Step), ContentW, Css(32.f * (I + 1), Step)));
	}
	Content->SetSizePx(FIntPoint(ContentW, Css(32.f * A.Vassals.Num(), Step)));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(ListW())).HeightCss(FMath::RoundToInt(ListH())).StepCss(32)[Content];
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	Canvas->Add(ScrollBox.ToSharedRef(), BoxRect);
}

// --- Fellowship --------------------------------------------------------------------------------------------------------------

void SPersonalUICommunityPage::BuildFellowship()
{
	bBuiltIn = Shown.Fellowship.bIn;
	if (bBuiltIn)
	{
		BuildFellowshipIn();
	}
	else
	{
		BuildFellowshipNew();
	}
}

void SPersonalUICommunityPage::BuildFellowshipNew()
{
	using namespace PersonalUICommunityPageData;
	// MenuFellowshipNew: a column 306 css px wide at 28: retail's two texts, the gem rule (330 at 16), Fellowship Name over its field,
	// the four options, Create Fellowship across the column (waiting while the name is empty; Enter in the field creates).
	AddText(TEXT("You do not belong to a fellowship."), 28.f, 16.f, 306.f, LineCss(), PersonalUIFonts::Font(Body()), PersonalUIText::Ink(), false);
	const FString Help = TEXT("To create a fellowship, enter a name in the box below, then click Create Fellowship. Once you've created a fellowship, you can start recruiting members.");
	const TArray<FString> Lines = WrapLines(Help, Body(), Css(306.f, Step), Step);
	TSharedRef<SVerticalBox> Para = SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible);
	for (const FString& Line : Lines)
	{
		Para->AddSlot().AutoHeight()[CssLine(Txt(Line), Body(), FSlateColor(PersonalUIText::InkMuted()), Step)];
	}
	Texts.Add(Para);
	TextStrings.Add(Help);
	// The paragraph 12 css px under the first line; the rule 12 under it; the label 12 under the rule; the field 6 under the label;
	// the options 12 under the field; Create Fellowship 12 under them (2026-11-27: the lines are 21, so all of it moved down).
	const float ParaTop = 16.f + LineCss() + 12.f;
	const float RuleTop = ParaTop + LineCss() * Lines.Num() + 12.f;
	const float LabelTop = RuleTop + 6.f + 12.f, FieldTop = LabelTop + LineCss() + 6.f, OptionsTop = FieldTop + 32.f + 12.f;
	Canvas->Add(Para, RectCss(28.f, ParaTop, 306.f, LineCss() * Lines.Num()));
	TSharedRef<SPersonalUIRule> TheRule = SNew(SPersonalUIRule).WidthCss(330).bGem(true);
	Rule = TheRule;
	Canvas->Add(TheRule, RectCss(16.f, RuleTop, 330.f, 6.f));
	AddLabel(TEXT("Fellowship Name"), 28.f, LabelTop, 306.f);
	const TWeakPtr<SPersonalUICommunityPage> Weak = SharedThis(this);
	SAssignNew(Field, SPersonalUITextInput).WidthCss(306).MaxLength(32)
		.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak](const FText& Text, ETextCommit::Type Type)
		{
			if (Type == ETextCommit::OnEnter)
			{
				PersonalUICommunity::Create(Text.ToString(), TEXT("enter"));
			}
		}));
	Canvas->Add(Field.ToSharedRef(), RectCss(28.f, FieldTop, 306.f, 32.f));
	AddOptions(OptionsTop);
	AddButton(TEXT("Create Fellowship"), 28.f, OptionsTop + 6.f * LineCss() + 24.f + 12.f, 306.f, false, FSimpleDelegate::CreateLambda([Weak]
	{
		if (const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin())
		{
			PersonalUICommunity::Create(P->FieldText(), TEXT("click"));
		}
	}), TAttribute<bool>::CreateLambda([Weak] { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return P && P->FieldText().IsEmpty(); }));
}

void SPersonalUICommunityPage::BuildFellowshipIn()
{
	using namespace PersonalUICommunityPageData;
	// MenuFellowship: the left column (330 css px at 16): the name and the member count, the gem rule, the four options, the six
	// buttons in two rows of three (each a third with 8 between); right (at 370 to the content area's right): Fellows (Level / XP Share at its end) over the
	// list of fellows (blocks of 58 css px: the name and level/share on a 22 line, then the three vitals bars).
	const FPersonalUIFellowship& F = Shown.Fellowship;
	const TWeakPtr<SPersonalUICommunityPage> Weak = SharedThis(this);
	AddText(F.Name, 16.f, 16.f, 330.f, 22.f, PersonalUIFonts::Font(NameSpec()), PersonalUIText::Gold100(), true);
	Texts.Last()->SetVisibility(EVisibility::HitTestInvisible);
	{
		const FIntRect R = RectCss(16.f, 37.5f, 330.f, LineCss());
		TSharedRef<SBox> Members = CenteredLine(TAttribute<FText>::CreateLambda([Weak]
		{
			const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin();
			return Txt(P ? PersonalUICommunityModel::MembersText(P->Shown.Fellowship.Fellows.Num()) : FString());
		}), PersonalUIFonts::Font(Body()), FSlateColor(PersonalUIText::InkMuted()), R.Height(), Step, HAlign_Center);
		Texts.Add(Members);
		TextStrings.Add(PersonalUICommunityModel::MembersText(F.Fellows.Num()));
		Canvas->Add(Members, R);
	}
	TSharedRef<SPersonalUIRule> TheRule = SNew(SPersonalUIRule).WidthCss(330).bGem(true);
	Rule = TheRule;
	const float RuleTop = 37.5f + LineCss() + 12.5f;
	Canvas->Add(TheRule, RectCss(16.f, RuleTop, 330.f, 6.f));
	AddOptions(RuleTop + 18.f);
	// The buttons 20 css px under the options (four of them: two of one line, two of two).
	const float ButtonTop = RuleTop + 18.f + 6.f * LineCss() + 24.f + 20.f;
	const float Third = (330.f - 16.f) / 3.f;
	auto Selected = [Weak]() { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return P ? PersonalUICommunity::SelectedFellow(P->WindowId) : 0; };
	AddButton(TEXT("Leader"), 16.f, ButtonTop, Third, false, FSimpleDelegate::CreateLambda([Selected] { PersonalUICommunity::MakeLeader(Selected(), TEXT("click")); }));
	AddButton(TEXT("Quit"), 16.f + Third + 8.f, ButtonTop, Third, false, FSimpleDelegate::CreateLambda([] { PersonalUICommunity::Quit(TEXT("click")); }));
	// Retail's word: Close while the fellowship is open (the openness is part of the shape, so the page builds again when it changes).
	AddButton(TEXT("Open"), 16.f + 2.f * (Third + 8.f), ButtonTop, Third, false, FSimpleDelegate::CreateLambda([] { PersonalUICommunity::ToggleOpen(TEXT("click")); }),
		false, PersonalUICommunityModel::OpenWord(Shown));
	AddButton(TEXT("Recruit"), 16.f, ButtonTop + 40.f, Third, false, FSimpleDelegate::CreateLambda([] { PersonalUICommunity::Recruit(TEXT("click")); }));
	AddButton(TEXT("Dismiss"), 16.f + Third + 8.f, ButtonTop + 40.f, Third, false, FSimpleDelegate::CreateLambda([Selected] { PersonalUICommunity::Dismiss(Selected(), TEXT("click")); }));
	AddButton(TEXT("Disband"), 16.f + 2.f * (Third + 8.f), ButtonTop + 40.f, Third, false, FSimpleDelegate::CreateLambda([] { PersonalUICommunity::Disband(TEXT("click")); }));

	// Fellows, with Level / XP Share at the heading's end (muted): the heading's line stops before it.
	const FString End = TEXT("Level / XP Share");
	const float EndW = float(PersonalUIFonts::WidthPx(LabelText(End), Body(), Step)) * 100.f / float(Step);
	TSharedRef<SPersonalUIHeading> H = SNew(SPersonalUIHeading).Text(Label(TEXT("Fellows"))).WidthCss(int32(ListW() - EndW - 14.f));
	Headings.Add(H);
	HeadingTexts.Add(TEXT("Fellows"));
	Canvas->Add(H, RectCss(ListXCss, 16.f, ListW() - EndW - 14.f, 20.f));
	{
		const FIntRect R = RectCss(ListXCss, 16.f, ListW(), 20.f);
		TSharedRef<SBox> Box = CenteredLine(Label(End), PersonalUIFonts::Font(Body()), FSlateColor(PersonalUIText::InkMuted()), R.Height(), Step, HAlign_Right);
		HeadingEnd = Box;
		Canvas->Add(Box, R);
	}
	// The blocks run to the bar, or the box's inside without it; the three vitals bars share that width.
	const FIntRect BoxRect = RectCss(ListXCss, ListYCss, ListW(), ListH());
	const bool bBar = Css(58.f * F.Fellows.Num(), Step) > BoxRect.Height();
	const int32 ContentW = BoxRect.Width() - (bBar ? SPersonalUIScrollbar::ThicknessPx() : 0);
	const float ContentWCss = float(ContentW) * 100.f / float(Step);
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	const FSlateFontInfo BodyFont = PersonalUIFonts::Font(Body());
	const float BarW = (ContentWCss - 20.f - 12.f) / 3.f;
	for (int32 I = 0; I < F.Fellows.Num(); ++I)
	{
		const int32 Guid = F.Fellows[I].Guid;
		const float Y = 58.f * I;
		auto Fellow = [Weak, Guid]() -> const FPersonalUIFellow* { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return P ? P->Shown.Fellowship.FindFellow(Guid) : nullptr; };
		TSharedRef<SOverlay> Cells = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible);
		TSharedRef<SPersonalUIQuestsRow> Row = SNew(SPersonalUIQuestsRow)
			.bSelected_Lambda([Weak, Guid] { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return P && PersonalUICommunity::SelectedFellow(P->WindowId) == Guid; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I] { if (const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin()) P->ClickRow(I); }))
			[
				SNew(SBox)
			];
		// Under the block's texts and bars, so a hovered or selected row's ground is never over the empty part of a bar.
		Content->AddUnder(Row, FIntRect(0, Css(Y, Step), ContentW, Css(Y + 58.f, Step)));
		const int32 LineH = Css(Y + 28.f, Step) - Css(Y + 6.f, Step);
		TSharedRef<SBox> Name = CenteredLine(Txt(F.Fellows[I].Name), BodyFont, FSlateColor(PersonalUIText::Ink()), LineH, Step);
		TSharedRef<SBox> Stats = CenteredLine(TAttribute<FText>::CreateLambda([Fellow] { const FPersonalUIFellow* Fl = Fellow(); return Txt(Fl ? PersonalUICommunityModel::FellowStats(*Fl) : FString()); }),
			BodyFont, FSlateColor(Good()), LineH, Step, HAlign_Right);
		Content->Add(Name, FIntRect(Css(10.f, Step), Css(Y + 6.f, Step), Css(310.f, Step), Css(Y + 28.f, Step)));
		Content->Add(Stats, FIntRect(Css(ContentWCss - 158.f, Step), Css(Y + 6.f, Step), Css(ContentWCss - 10.f, Step), Css(Y + 28.f, Step)));
		TArray<TSharedPtr<SPersonalUIVitalBar>> Bars;
		for (int32 K = 0; K < 3; ++K)
		{
			TSharedRef<SPersonalUIVitalBar> Bar = SNew(SPersonalUIVitalBar).Kind(K)
				.Current_Lambda([Fellow, K] { const FPersonalUIFellow* Fl = Fellow(); return Fl ? (K == 0 ? Fl->Health : K == 1 ? Fl->Stamina : Fl->Mana) : 0; })
				.Maximum_Lambda([Fellow, K] { const FPersonalUIFellow* Fl = Fellow(); return Fl ? (K == 0 ? Fl->HealthMax : K == 1 ? Fl->StaminaMax : Fl->ManaMax) : 0; });
			Bars.Add(Bar);
			Content->Add(Bar, FIntRect(Css(10.f + K * (BarW + 6.f), Step), Css(Y + 32.f, Step), Css(10.f + K * (BarW + 6.f) + BarW, Step), Css(Y + 52.f, Step)));
		}
		Rows.Add(Row);
		RowIds.Add(Guid);
		RowNames.Add(F.Fellows[I].Name);
		RowCells.Add({Name, Stats});
		RowBars.Add(Bars);
	}
	Content->SetSizePx(FIntPoint(ContentW, Css(58.f * F.Fellows.Num(), Step)));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(ListW())).HeightCss(FMath::RoundToInt(ListH())).StepCss(58)[Content];
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	Canvas->Add(ScrollBox.ToSharedRef(), BoxRect);
}

// --- Friends and Squelch -----------------------------------------------------------------------------------------------------

void SPersonalUICommunityPage::BuildTable(const TCHAR* Left, const TCHAR* Right)
{
	using namespace PersonalUICommunityPageData;
	// The table (.ac-table) in its scroll box (at 16,16 to 24 left of the right column, down to the bottom line: 516 by 582 css px
	// at the card's size): the shared head row (PersonalUITableHead) staying in place, rows of 29; the selected row on the list's
	// selected ground. The bar only while there is something to scroll; the table runs to the bar, or the box's inside without it.
	// The second column (Status, Type) is 165 css px wide at the table's right edge on both pages (gvbz, 2026-11-27), so both
	// start at the same place.
	const float RowCss = TableRowCss();
	const bool bFriends = Page == EPersonalUICommunityPage::Friends;
	const int32 Count = bFriends ? Shown.Friends.Num() : Shown.Squelches.Num();
	const float TableW = RightColumnX() - 24.f - Area.Left(), TableH = Area.FillTo(16.f);
	const FIntRect BoxRect = RectCss(16.f, 16.f, TableW, TableH);
	const bool bBar = Css(RowCss + RowCss * Count, Step) > BoxRect.Height();
	const int32 ContentW = BoxRect.Width() - (bBar ? SPersonalUIScrollbar::ThicknessPx() : 0);
	const float ContentWCss = float(ContentW) * 100.f / float(Step);
	const float Split = ContentWCss - 165.f;
	const int32 ContentH = Css(RowCss + RowCss * Count, Step);
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	// The table's ground under its rows; the head row draws it behind itself while there are rows.
	Content->Add(SNew(SPainted, [](FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FIntPoint Size)
	{
		PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, Size.Y, TableGround());
	}), FIntRect(0, Css(RowCss, Step), ContentW, ContentH));
	const TWeakPtr<SPersonalUICommunityPage> Weak = SharedThis(this);
	const FSlateFontInfo Font = PersonalUIFonts::Font(Body());
	for (int32 I = 0; I < Count; ++I)
	{
		FString A, B;
		FLinearColor ColorA = PersonalUIText::Ink(), ColorB = PersonalUIText::Ink();
		int32 Guid = 0;
		FString Name;
		if (bFriends)
		{
			const FPersonalUIFriend& F = Shown.Friends[I];
			Guid = F.Guid;
			Name = F.Name;
			A = F.Name;
			B = F.bOnline ? TEXT("Online") : TEXT("Offline");
			// Online in green; an offline friend's name and status muted.
			ColorA = F.bOnline ? PersonalUIText::Ink() : PersonalUIText::InkMuted();
			ColorB = F.bOnline ? Good() : PersonalUIText::InkMuted();
		}
		else
		{
			const FPersonalUISquelch& Q = Shown.Squelches[I];
			Guid = Q.Guid;
			Name = Q.Name;
			A = Q.Name;
			B = Q.bAccount ? TEXT("Account") : TEXT("Character");
		}
		const FIntRect RowRect(0, Css(RowCss + RowCss * I, Step), ContentW, Css(2.f * RowCss + RowCss * I, Step));
		TSharedRef<SOverlay> Cells = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible);
		TArray<TSharedPtr<SWidget>> CellBoxes;
		const float Lefts[] = {8.f, Split + 8.f}, Rights[] = {Split - 8.f, ContentWCss - 8.f};
		const FString Values[] = {A, B};
		const FLinearColor Colors[] = {ColorA, ColorB};
		for (int32 Col = 0; Col < 2; ++Col)
		{
			TSharedRef<SBox> Box = CenteredLine(Txt(Values[Col]), Font, FSlateColor(Colors[Col]), RowRect.Height(), Step);
			const int32 L = Css(Lefts[Col], Step);
			Box->SetWidthOverride(UnitsOf(Css(Rights[Col], Step) - L));
			CellBoxes.Add(Box);
			Cells->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(UnitsOf(L), 0.f, 0.f, 0.f)[SNew(SBox).HeightOverride(UnitsOf(RowRect.Height()))[Box]];
		}
		const int32 Index = I;
		TSharedRef<SPersonalUIQuestsRow> Row = SNew(SPersonalUIQuestsRow)
			.bSelected_Lambda([Weak, Index] { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return P && P->SelectedRow() == Index; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, Index] { if (const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin()) P->ClickRow(Index); }))
			[
				Cells
			];
		Rows.Add(Row);
		RowIds.Add(Guid);
		RowNames.Add(Name);
		RowCells.Add(CellBoxes);
		Content->Add(Row, RowRect);
	}
	Content->SetSizePx(FIntPoint(ContentW, ContentH));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(FMath::RoundToInt(TableW)).HeightCss(FMath::RoundToInt(TableH)).StepCss(int32(RowCss))[Content];
	ScrollBox->SetViewHeightPx(BoxRect.Height());
	Canvas->Add(ScrollBox.ToSharedRef(), BoxRect);
	// The head row (shared by every table): over the list, the rows scrolling under it.
	const int32 HeadH = Css(RowCss, Step);
	const FPersonalUITableColumn Columns[] = {{LabelText(Left), 0.f, Split}, {LabelText(Right), Split, ContentWCss}};
	TSharedRef<SWidget> Head = PersonalUITableHead::Make(Columns, ContentW, Count > 0, Step, HeadBoxes);
	TableHead = Head;
	Canvas->AddOnTop(Head, FIntRect(BoxRect.Min.X, BoxRect.Min.Y, BoxRect.Min.X + ContentW, BoxRect.Min.Y + HeadH));
}

void SPersonalUICommunityPage::BuildFriends()
{
	using namespace PersonalUICommunityPageData;
	// MenuFriends: the table (Friend, Status); right (the column 300 css px from the content area's right, its pieces 12 in): the
	// selected friend as a heading with Send Tell and Remove, Add a Friend, Friend Name over its field with the low button Add,
	// Appear Offline. At 15 css px text (2026-11-29) the field (172) and Add take 276: the card's column is 300 wide (its heading lines
	// with it), as Squelch's.
	BuildTable(TEXT("Friend"), TEXT("Status"));
	const float L = LineCss();
	const float CX = RightColumnX(), PX = CX + 12.f;
	const TWeakPtr<SPersonalUICommunityPage> Weak = SharedThis(this);
	if (const FPersonalUIFriend* Sel = Shown.FindFriend(PersonalUICommunity::SelectedFriend(WindowId)))
	{
		SAssignNew(SelectedHeading, SPersonalUIHeading).Text(Txt(Sel->Name)).WidthCss(300);
		Headings.Add(SelectedHeading);
		HeadingTexts.Add(Sel->Name);
		Canvas->Add(SelectedHeading.ToSharedRef(), RectCss(CX, 16.f, 300.f, 20.f));
	}
	TSharedRef<SPersonalUIButton> Tell = AddButton(TEXT("Send Tell"), PX, 48.f, 0.f, false, FSimpleDelegate::CreateLambda([Weak]
	{
		if (const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin())
		{
			PersonalUICommunity::Tell(PersonalUICommunity::SelectedFriend(P->WindowId), TEXT("click"));
		}
	}));
	AddButton(TEXT("Remove"), PX + float(Tell->GetWidthPx()) * 100.f / float(Step) + 8.f, 48.f, 0.f, false, FSimpleDelegate::CreateLambda([Weak]
	{
		if (const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin())
		{
			PersonalUICommunity::AskRemoveFriend(PersonalUICommunity::SelectedFriend(P->WindowId), TEXT("click"));
		}
	}));
	TSharedRef<SPersonalUIHeading> Add = SNew(SPersonalUIHeading).Text(Label(TEXT("Add a Friend"))).WidthCss(300);
	Headings.Add(Add);
	HeadingTexts.Add(TEXT("Add a Friend"));
	Canvas->Add(Add, RectCss(CX, 100.f, 300.f, 20.f));
	AddLabel(TEXT("Friend Name"), PX, 132.f, 276.f);
	SAssignNew(Field, SPersonalUITextInput).WidthCss(172).MaxLength(64)
		.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak](const FText& Text, ETextCommit::Type Type)
		{
			const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin();
			if (P && Type == ETextCommit::OnEnter && PersonalUICommunity::AddFriend(Text.ToString(), TEXT("enter")) && P->Field)
			{
				P->Field->SetText(FText::GetEmpty());
			}
		}));
	Canvas->Add(Field.ToSharedRef(), RectCss(PX, 132.f + L + 6.f, 172.f, 32.f));
	AddButton(TEXT("Add"), PX + 172.f + 8.f, 132.f + L + 6.f, 96.f, true, FSimpleDelegate::CreateLambda([Weak]
	{
		const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin();
		if (P && PersonalUICommunity::AddFriend(P->FieldText(), TEXT("click")) && P->Field)
		{
			P->Field->SetText(FText::GetEmpty());
		}
	}), TAttribute<bool>::CreateLambda([Weak] { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return P && P->FieldText().IsEmpty(); }));
	AddCheck(PersonalUICommunityOption::AppearOffline, TEXT("Appear Offline"), PX, 132.f + L + 6.f + 32.f + 20.f, 0.f);
}

void SPersonalUICommunityPage::BuildSquelch()
{
	using namespace PersonalUICommunityPageData;
	// MenuSquelch: the table (Squelch, Type); right: the selected entry as a heading with Remove, Squelch, Character over its field,
	// Squelch Character and Squelch Account across the column (waiting while the field is empty).
	BuildTable(TEXT("Squelch"), TEXT("Type"));
	const float FieldTop = 132.f + LineCss() + 6.f;
	const float CX = RightColumnX(), PX = CX + 12.f;
	const TWeakPtr<SPersonalUICommunityPage> Weak = SharedThis(this);
	const TPair<int32, FString> Sel = PersonalUICommunity::SelectedSquelch(WindowId);
	if (const FPersonalUISquelch* E = Shown.FindSquelch(Sel.Key, Sel.Value))
	{
		SAssignNew(SelectedHeading, SPersonalUIHeading).Text(Txt(E->Name)).WidthCss(300);
		Headings.Add(SelectedHeading);
		HeadingTexts.Add(E->Name);
		Canvas->Add(SelectedHeading.ToSharedRef(), RectCss(CX, 16.f, 300.f, 20.f));
	}
	AddButton(TEXT("Remove"), PX, 48.f, 0.f, false, FSimpleDelegate::CreateLambda([Weak]
	{
		if (const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin())
		{
			const TPair<int32, FString> S = PersonalUICommunity::SelectedSquelch(P->WindowId);
			PersonalUICommunity::RemoveSquelch(S.Key, S.Value, TEXT("click"));
		}
	}));
	TSharedRef<SPersonalUIHeading> H = SNew(SPersonalUIHeading).Text(Label(TEXT("Squelch"))).WidthCss(300);
	Headings.Add(H);
	HeadingTexts.Add(TEXT("Squelch"));
	Canvas->Add(H, RectCss(CX, 100.f, 300.f, 20.f));
	AddLabel(TEXT("Character"), PX, 132.f, 276.f);
	SAssignNew(Field, SPersonalUITextInput).WidthCss(276).MaxLength(64)
		.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak](const FText& Text, ETextCommit::Type Type)
		{
			// Retail: Enter in the field squelches the character.
			const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin();
			if (P && Type == ETextCommit::OnEnter && PersonalUICommunity::SquelchCharacter(Text.ToString(), TEXT("enter")) && P->Field)
			{
				P->Field->SetText(FText::GetEmpty());
			}
		}));
	Canvas->Add(Field.ToSharedRef(), RectCss(PX, FieldTop, 276.f, 32.f));
	for (const bool bAccount : {false, true})
	{
		AddButton(bAccount ? TEXT("Squelch Account") : TEXT("Squelch Character"), PX, FieldTop + 32.f + 12.f + (bAccount ? 40.f : 0.f), 276.f, false,
			FSimpleDelegate::CreateLambda([Weak, bAccount]
			{
				const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin();
				if (P && (bAccount ? PersonalUICommunity::SquelchAccount(P->FieldText(), TEXT("click")) : PersonalUICommunity::SquelchCharacter(P->FieldText(), TEXT("click"))) && P->Field)
				{
					P->Field->SetText(FText::GetEmpty());
				}
			}), TAttribute<bool>::CreateLambda([Weak] { const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin(); return P && P->FieldText().IsEmpty(); }));
	}
}
