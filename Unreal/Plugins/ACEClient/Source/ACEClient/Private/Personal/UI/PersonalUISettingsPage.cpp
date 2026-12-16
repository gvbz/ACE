#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUICompass.h"
#include "Personal/UI/PersonalUIWiki.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalCombatText.h"
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIChatFilters.h"
#include "Personal/UI/PersonalUIHeadTable.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalUISettingsSave.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITerrainOverlay.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUISettingsPageData
{
	int32 SpCss(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	FLinearColor SpSrgb(uint32 Rgb)
	{
		return FLinearColor::FromSRGBColor(FColor(uint8(Rgb >> 16), uint8(Rgb >> 8), uint8(Rgb)));
	}

	/** The value color of a slider (the palette's good, #79d279). */
	FLinearColor SpValue() { return SpSrgb(0x79D279); }

	PersonalUIFonts::FSpec SpBody(bool bBold)
	{
		PersonalUIFonts::FSpec S = PersonalUIFonts::Body();
		S.bBold = bBold;
		return S;
	}

	/** A text cut with an ellipsis to fit a width in pixels as it is drawn at the step (whole when it fits). */
	FString FitText(const FString& Text, const FSlateFontInfo& Font, int32 WidthPx, int32 Step)
	{
		if (Text.IsEmpty() || PersonalUIText::DrawnWidthPx(Text, Font, Step) <= WidthPx)
		{
			return Text;
		}
		const FString Dots = TEXT("...");
		int32 Lo = 0, Hi = Text.Len();
		while (Lo < Hi)
		{
			const int32 Mid = (Lo + Hi + 1) / 2;
			if (PersonalUIText::DrawnWidthPx(Text.Left(Mid).TrimEnd() + Dots, Font, Step) <= WidthPx) Lo = Mid; else Hi = Mid - 1;
		}
		return Text.Left(Lo).TrimEnd() + Dots;
	}

	/** A 1 css px line (the table head's thin line). */
	class SSpLine : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SSpLine) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, Size.Y, PersonalUIPaint::ThinLine());
			return Layer + 1;
		}
	};
}

// The helpers above are used inside each function (a file-wide using would reach the files a unity build puts after this one).

SPersonalUISettingsPage::~SPersonalUISettingsPage()
{
	// Settings fixes: an opacity being dragged when the page goes (a section or page change, the window closed) is saved.
	if (Page == EPersonalUISettingsPage::GamePlay)
	{
		PersonalUIInterfaceLook::SavePending();
	}
	// Run 2: the Keybinds page's lock ends with the last Keybinds page (another page, another section, the window closed).
	if (Page == EPersonalUISettingsPage::Keybinds)
	{
		PersonalUIKeybinds::ReleaseLock();
	}
	// UI fixes (2026-12-08): a change still waiting to be written is written when the page goes (its window closed).
	PersonalUISettingsSave::SaveNow(TEXT("Settings window closed"));
}

void SPersonalUISettingsPage::Construct(const FArguments& InArgs)
{
	WindowId = InArgs._WindowId;
	Page = InArgs._Page;
	SetVisibility(EVisibility::SelfHitTestInvisible);
	if (Page == EPersonalUISettingsPage::Keybinds)
	{
		// Run 2: while the page is shown (pinned too) the game takes no game keys and no world clicks.
		PersonalUIKeybinds::AcquireLock();
	}
	if (Page == EPersonalUISettingsPage::Config)
	{
		// Interface v179 fixes: his page's RefreshLegionsOptions when it loads its settings (the AC2 rows, his status messages).
		PersonalUISettingsConfig::RefreshArtwork();
	}
	// Settings scroll: the page this one replaces (its window built again for a new scale) was scrolled here, on this Keybinds group. Not
	// when the Shortcut Bars' Set Key... waits: the page scrolls to its command.
	const FPersonalUISettingsPlace* Place = Page == EPersonalUISettingsPage::Keybinds && PersonalUIKeybinds::HasFocusPending() ? nullptr
		: FPersonalUISettingsPlaceScope::Find(WindowId, Page);
	if (Place)
	{
		KeyGroup = Place->KeyGroup;
	}
	Build();
	if (Place)
	{
		PutPlace(*Place);
		HoldTicks = PlaceHoldTicks;
	}
}

// --- The scroll place (Config, Character, Keybinds) --------------------------------------------------------------------------

FPersonalUISettingsPlaceScope* FPersonalUISettingsPlaceScope::Current = nullptr;

FPersonalUISettingsPlaceScope::FPersonalUISettingsPlaceScope(const FString& WindowId)
	: Window(WindowId)
	, Outer(Current)
{
	for (const TSharedRef<SPersonalUISettingsPage>& P : PersonalUISettings::Pages())
	{
		if (P->GetWindowId() == WindowId)
		{
			Place = P->TakePlace();
		}
	}
	Current = this;
}

FPersonalUISettingsPlaceScope::~FPersonalUISettingsPlaceScope()
{
	Current = Outer;
}

const FPersonalUISettingsPlace* FPersonalUISettingsPlaceScope::Find(const FString& WindowId, EPersonalUISettingsPage Page)
{
	return Current && Current->Window == WindowId && Current->Place.IsSet() && Current->Place.Page == Page ? &Current->Place : nullptr;
}

TOptional<FIntRect> SPersonalUISettingsPage::RowRect(const FString& Row) const
{
	if (const FIntRect* R = Placed.Find(TEXT("content:") + Row))
	{
		return *R;
	}
	FString Label = Row;
	if (Label.RemoveFromStart(TEXT("slider ")))
	{
		const FIntRect* Top = Placed.Find(TEXT("content:slider label ") + Label);
		const FIntRect* Track = Placed.Find(TEXT("content:slider track ") + Label);
		if (Top && Track)
		{
			return FIntRect(Top->Min, Track->Max);
		}
	}
	return {};
}

TFunction<void()> SPersonalUISettingsPage::NoteUsed(const FString& Row)
{
	return [Row, Weak = TWeakPtr<SPersonalUISettingsPage>(SharedThis(this))]
	{
		if (const TSharedPtr<SPersonalUISettingsPage> P = Weak.Pin())
		{
			P->UsedRow = Row;
		}
	};
}

FString SPersonalUISettingsPage::LastUsedRow() const
{
	if (Page != EPersonalUISettingsPage::Keybinds)
	{
		return UsedRow;
	}
	const FKey Selected = PersonalUIKeybinds::SelectedCommand();
	const int32 Index = Selected.GetFName().IsNone() ? INDEX_NONE
		: PersonalUIKeybinds::CommandsOf(KeyGroup).IndexOfByPredicate([&Selected](const PersonalUIKeybinds::FCommand& C) { return C.Key == Selected; });
	return Index != INDEX_NONE ? FString::Printf(TEXT("row ground %d"), Index) : FString();
}

FPersonalUISettingsPlace SPersonalUISettingsPage::TakePlace() const
{
	FPersonalUISettingsPlace Place;
	const bool bKeeps = Page == EPersonalUISettingsPage::GamePlay || Page == EPersonalUISettingsPage::Config || Page == EPersonalUISettingsPage::Character
		|| Page == EPersonalUISettingsPage::Keybinds;
	if (!bKeeps || !ScrollBox)
	{
		return Place;
	}
	const FString Used = LastUsedRow();
	Place.Step = Step;
	Place.Page = Page;
	Place.KeyGroup = KeyGroup;
	Place.Used = Used;
	if (bKeyScrollTop)
	{
		// Another Keybinds group was picked and is not built yet: it starts at the top.
		return Place;
	}
	const float Offset = ScrollBox->GetOffsetPx();
	if (KeptPlace.IsSet() && KeptPlace.KeyGroup == KeyGroup && KeptPlace.Used == Used && Offset == KeptOffsetPx)
	{
		return KeptPlace;
	}
	const float View = float(ScrollBox->ViewPx()), Css = 100.f / float(Step);
	Place.OffsetCss = Offset * Css;
	TOptional<FIntRect> R = RowRect(Used);
	if (R && float(R->Max.Y) > Offset && float(R->Min.Y) < Offset + View)
	{
		Place.Row = Used;
	}
	else
	{
		// The first row that starts in view (not a line of the import's status, which comes and goes).
		R.Reset();
		for (const TPair<FString, FIntRect>& P : Placed)
		{
			FString Name = P.Key;
			if (Name.RemoveFromStart(TEXT("content:")) && !Name.StartsWith(TEXT("status")) && float(P.Value.Min.Y) >= Offset && (!R || P.Value.Min.Y < R->Min.Y))
			{
				R = P.Value;
				Place.Row = Name;
			}
		}
	}
	if (R)
	{
		Place.RowTopCss = (float(R->Min.Y) - Offset) * Css;
		Place.bWhole = float(R->Min.Y) >= Offset && float(R->Max.Y) <= Offset + View;
	}
	return Place;
}

void SPersonalUISettingsPage::PutPlace(const FPersonalUISettingsPlace& InPlace)
{
	using namespace PersonalUISettingsPageData;
	if (!ScrollBox || !InPlace.IsSet())
	{
		return;
	}
	const FPersonalUISettingsPlace Place = InPlace;
	float Offset = float(SpCss(Place.OffsetCss, Step));
	if (const TOptional<FIntRect> R = RowRect(Place.Row))
	{
		// At the top at another scale: at the top (a rounded pixel would scroll it).
		if (Place.OffsetCss > 0.f || Place.Step == Step)
		{
			Offset = float(R->Min.Y - SpCss(Place.RowTopCss, Step));
		}
		if (Place.bWhole)
		{
			// The view can be shorter (the window stops at the screen's height).
			Offset = FMath::Min(FMath::Max(Offset, float(R->Max.Y - ScrollBox->ViewPx())), float(R->Min.Y));
		}
	}
	// Past the end of the content: the box stops at its end.
	ScrollBox->SetOffsetPx(Offset);
	UsedRow = Place.Used;
	KeptPlace = Place;
	KeptOffsetPx = ScrollBox->GetOffsetPx();
}

FString SPersonalUISettingsPage::GetConfigStatusText() const
{
	TArray<FString> Lines;
	for (const TSharedPtr<STextBlock>& Line : StatusLines)
	{
		Lines.Add(Line ? Line->GetText().ToString() : FString());
	}
	return FString::Join(Lines, TEXT(" "));
}

FIntRect SPersonalUISettingsPage::RectCss(float X, float Y, float W, float H) const
{
	using namespace PersonalUISettingsPageData;
	return FIntRect(SpCss(X, Step), SpCss(Y, Step), SpCss(X + W, Step), SpCss(Y + H, Step));
}

void SPersonalUISettingsPage::Place(const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R, SPersonalUIPxCanvas* On)
{
	(On ? On : Canvas.Get())->Add(Widget, R);
	Placed.Add(On && On != Canvas.Get() ? TEXT("content:") + Name : Name, R);
}

TSharedRef<STextBlock> SPersonalUISettingsPage::AddText(const FString& Name, const FString& Text, const FIntRect& R, bool bBold, const FLinearColor& Color, EHorizontalAlignment Align, SPersonalUIPxCanvas* On)
{
	using namespace PersonalUISettingsPageData;
	const FSlateFontInfo Font = PersonalUIFonts::Font(SpBody(bBold));
	const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(R.Height()), Font, Step);
	TSharedRef<STextBlock> Block = SNew(STextBlock).Text(FText::FromString(Text)).Font(Font).ColorAndOpacity(FSlateColor(Color));
	Place(Name, SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(Top), 0.f, 0.f)
		[
			Block
		], R, On);
	return Block;
}

void SPersonalUISettingsPage::AddHeading(const FString& Text, float X, float Y, float W, SPersonalUIPxCanvas* On)
{
	TSharedRef<SPersonalUIHeading> H = SNew(SPersonalUIHeading).Text(FText::FromString(Text)).WidthCss(int32(W));
	Headings.Add(H);
	HeadingTexts.Add(Text);
	Place(TEXT("heading ") + Text, H, RectCss(X, Y, W, 20.f), On);
}

TSharedRef<SPersonalUIButton> SPersonalUISettingsPage::AddButton(const FString& Label, const FIntRect& R, bool bMenu, FSimpleDelegate Do, TAttribute<bool> bEnabled)
{
	TSharedRef<SPersonalUIButton> B = SNew(SPersonalUIButton).Text(FText::FromString(Label)).Color(bMenu ? EPersonalUIButtonColor::Menu : EPersonalUIButtonColor::Red)
		.FixedWidthPx(R.Width()).OnClicked(Do);
	B->SetEnabled(bEnabled);
	Buttons.Add(Label, B);
	ButtonLabels.Add(Label);
	Place(TEXT("button ") + Label, B, FIntRect(R.Min, FIntPoint(R.Max.X, R.Min.Y + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step))));
	return B;
}

void SPersonalUISettingsPage::AddFooter(float RightCss)
{
	// UI fixes (gvbz, 2026-12-08): Apply and Reset are gone; Defaults stays at the right, its label's CSS width (at least 96), on the
	// bottom line. It asks first (PersonalUISettings::AskDefaults); its answer Defaults sets the page's options at once.
	const float Width = FMath::Max(96.f, PersonalUIText::CssWidth(TEXT("Defaults"), FPersonalUIStyle::Get().Font(PersonalUISizes::EText::Button), 100) + 2.f * (16.f + 3.f));
	const float Y = Area.Bottom() - 32.f;
	const EPersonalUISettingsPage Which = Page;
	AddButton(TEXT("Defaults"), RectCss(RightCss - Width, Y, Width, 32.f), false, FSimpleDelegate::CreateLambda([Which] { PersonalUISettings::AskDefaults(Which, TEXT("click")); }));
}

namespace PersonalUISettingsPageData
{
	/**
	 * The slider that had the keyboard focus when it committed a value (Interface Scale), for the page that is built in its
	 * place when the scale changes. Good for a few frames: a commit that changes nothing builds nothing.
	 */
	struct FFocusedSlider
	{
		FString Window;
		FString Label;
		uint64 Frame = 0;
		bool Is(const FString& InWindow, const FString& InLabel) const
		{
			return !Label.IsEmpty() && Label == InLabel && Window == InWindow && GFrameCounter <= Frame + 10;
		}
	};
	FFocusedSlider FocusedSlider;
}

void SPersonalUISettingsPage::AddSlider(const FString& Label, float X, float Y, float W, float Min, float Max, float StepSize, TFunction<float()> Get,
	TFunction<void(float)> Set, TFunction<FString(float)> Text, SPersonalUIPxCanvas* On, TFunction<void(float)> Commit, bool bApplyOnRelease)
{
	using namespace PersonalUISettingsPageData;
	// The label at the left and the value (bold, the value color) at the right, both on a 21 css px line; the track under them.
	AddText(TEXT("slider label ") + Label, Label, RectCss(X, Y, W, 21.f), false, PersonalUIText::Ink(), HAlign_Left, On);
	// Fixes after build 1: a draft option's value (bFollowDraft) is set when the draft changes (UpdateDraftControls), not bound.
	// After-merge build 2: so is an interface option on Config (bFollowInterface, UpdateInterfaceControls).
	TSharedRef<STextBlock> ValueText = bFollowDraft || bFollowInterface
		? SNew(STextBlock).Text(FText::FromString(Text(Get()))).Font(PersonalUIFonts::Font(SpBody(true))).ColorAndOpacity(FSlateColor(SpValue()))
		: SNew(STextBlock).Text_Lambda([Get, Text] { return FText::FromString(Text(Get())); }).Font(PersonalUIFonts::Font(SpBody(true))).ColorAndOpacity(FSlateColor(SpValue()));
	if (bFollowDraft)
	{
		DraftSliders.Add({Label, ValueText, Get, Text});
	}
	else if (bFollowInterface)
	{
		InterfaceSliders.Add({Label, ValueText, Get, Text});
	}
	TSharedRef<SBox> Value = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Right).VAlign(VAlign_Top)
		.Padding(0.f, PersonalUIScale::Units(PersonalUITextCenter::TextTopPx(0.f, float(SpCss(21.f, Step)), PersonalUIFonts::Font(SpBody(true)), Step)), 0.f, 0.f)
		[
			ValueText
		];
	Place(TEXT("slider value ") + Label, Value, RectCss(X, Y, W, 21.f), On);
	// UI fixes: a Config slider's value text follows the drag (also a slow slider's, whose option is set when it is let go).
	const bool bTextFollowsDrag = bFollowDraft || bApplyOnRelease;
	TSharedRef<SPersonalUISlider> S = SNew(SPersonalUISlider).WidthCss(int32(W)).MinValue(Min).MaxValue(Max).StepSize(StepSize).Value(Get()).Keys(bApplyOnRelease)
		.OnValueChanged(FOnPersonalUIValue::CreateLambda([Set, bTextFollowsDrag, Weak = TWeakPtr<STextBlock>(ValueText), Text, Used = NoteUsed(TEXT("slider ") + Label)](float V)
		{
			Used();
			Set(V);
			const TSharedPtr<STextBlock> T = Weak.Pin();
			if (bTextFollowsDrag && T && T->GetText().ToString() != Text(V))
			{
				T->SetText(FText::FromString(Text(V)));
			}
		}))
		.OnValueCommitted(FOnPersonalUIValue::CreateLambda([Commit, bApplyOnRelease, Label, Weak = TWeakPtr<SPersonalUISettingsPage>(SharedThis(this))](float V)
		{
			if (const TSharedPtr<SPersonalUISettingsPage> P = bApplyOnRelease ? Weak.Pin() : nullptr)
			{
				const TSharedPtr<SPersonalUISlider> Own = P->GetSlider(Label);
				if (Own && Own->HasAnyUserFocus())
				{
					FocusedSlider = {P->WindowId, Label, GFrameCounter};
				}
			}
			if (Commit)
			{
				Commit(V);
			}
		}));
	if (bApplyOnRelease && FocusedSlider.Is(WindowId, Label))
	{
		SliderToFocus = S;
	}
	if (bFollowDraft)
	{
		DraftSliders.Last().Slider = S;
	}
	Sliders.Add(Label, S);
	Place(TEXT("slider track ") + Label, S, RectCss(X, Y + 25.f, W, 22.f), On);
}

void SPersonalUISettingsPage::AddToggle(const FString& Label, float X, float Y, TFunction<bool()> Get, TFunction<void(bool)> Set, bool bEnabled, SPersonalUIPxCanvas* On, EPersonalUICheckKind Kind)
{
	const FString Row = (Kind == EPersonalUICheckKind::Toggle ? TEXT("toggle ") : TEXT("check ")) + Label;
	const TFunction<void()> Used = NoteUsed(Row);
	// Fixes after build 1: a draft option (bFollowDraft) keeps its own value, set when the draft changes (UpdateDraftControls), not bound.
	TSharedRef<SPersonalUICheck> C = bFollowDraft || bFollowInterface
		? SNew(SPersonalUICheck).Kind(Kind).Text(FText::FromString(Label)).DisabledOpacity(.45f).bChecked(bEnabled && Get())
			.OnChanged(FOnPersonalUIBool::CreateLambda([Set, Used](bool bOn) { Used(); Set(bOn); }))
		: SNew(SPersonalUICheck).Kind(Kind).Text(FText::FromString(Label)).DisabledOpacity(.45f)
			.bChecked_Lambda([Get, bEnabled] { return bEnabled && Get(); })
			.OnChanged(FOnPersonalUIBool::CreateLambda([Set, Used](bool bOn) { Used(); Set(bOn); }));
	if (bFollowDraft)
	{
		DraftChecks.Add({C, Get, bEnabled});
	}
	else if (bFollowInterface)
	{
		InterfaceChecks.Add({C, Get, bEnabled});
	}
	C->SetEnabled(bEnabled);
	Checks.Add(Label, C);
	CheckKeys.Add(Label);
	const float ControlCss = Kind == EPersonalUICheckKind::Toggle ? 40.f : 20.f;
	Place(Row, C, RectCss(X, Y, ControlCss + 12.f + float(PersonalUIText::CssWidthPx(Label, PersonalUISizes::EText::Body, 100)),
		22.f), On);
}

float SPersonalUISettingsPage::SelectBoxCss(const TArray<FString>& Options, int32 Selected, float BoxW)
{
	// The box: BoxW, or the chosen text's CSS width and the face's room (its padding and the arrow: 42.17 css px, from the palette's 82 for 100%; at least 66).
	const FString Shown = Options.IsValidIndex(Selected) ? Options[Selected] : FString();
	return BoxW > 0.f ? BoxW : FMath::Max(66.f, FMath::RoundToFloat(PersonalUIText::CssWidth(Shown, PersonalUIFonts::Font(PersonalUIFonts::Body()), 100) + 42.17f));
}

void SPersonalUISettingsPage::AddSelect(const FString& Label, float X, float Y, float W, float BoxW, const TArray<FString>& Options, int32 Selected,
	TFunction<void(int32)> Set, SPersonalUIPxCanvas* On)
{
	const float Box = SelectBoxCss(Options, Selected, BoxW);
	SelectLabels.Add(Label, AddText(TEXT("select label ") + Label, Label, RectCss(X, Y, W - Box, 32.f), false, PersonalUIText::Ink(), HAlign_Left, On));
	TSharedRef<SPersonalUISelect> S = SNew(SPersonalUISelect).WidthCss(int32(Box)).Options(Options).Selected(Selected).MaxRows(8)
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([Set, Used = NoteUsed(TEXT("select ") + Label)](int32 Index) { Used(); Set(Index); }));
	Selects.Add(Label, S);
	Place(TEXT("select ") + Label, S, RectCss(X + W - Box, Y, Box, 32.f), On);
}

void SPersonalUISettingsPage::Build()
{
	using namespace PersonalUISettingsPageData;
	Step = PersonalUIScale::Step();
	++BuildCount;
	// UI fixes (test runs): every build of a page in the log (a change on a page builds nothing).
	UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: Settings page %s built (%d)"), *PersonalUISettings::PageName(Page), BuildCount);
	Buttons.Reset();
	ButtonLabels.Reset();
	Headings.Reset();
	HeadingTexts.Reset();
	Checks.Reset();
	CheckKeys.Reset();
	Sliders.Reset();
	DraftSliders.Reset();
	DraftChecks.Reset();
	DraftControlsRevision = MAX_uint32;
	InterfaceSliders.Reset();
	InterfaceChecks.Reset();
	// Built with the values now: set again only after a change.
	InterfaceControlsRevision = PersonalUIInterfaceLook::OptionsRevision();
	Selects.Reset();
	Fields.Reset();
	Placed.Reset();
	ScrollBox.Reset();
	HeadTable.Reset();
	RowTexts.Reset();
	ConfigSelects.Reset();
	SelectLabels.Reset();
	StatusLines.Reset();
	ConfigLayoutRevision = PersonalUISettingsConfig::LayoutRevision();
	DraftControlsLive = MAX_uint32;
	const int32 Section = PersonalUIMenu::FindSection(TEXT("Settings"));
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	// 2026-11-30 (gvbz, audit): the Config page takes the room of a window dragged taller (ExtraPx, from Tick): its scroll box grows and
	// the footer stays on the bottom line.
	const FIntPoint BodyPx = FPersonalUIPageArea::SectionBodyPx(Section, Step) + FIntPoint(0, Page == EPersonalUISettingsPage::Config ? ExtraPx : 0);
	Canvas->SetSizePx(BodyPx);
	Area = FPersonalUIPageArea::ForBodyPx(BodyPx, Step);
	switch (Page)
	{
	case EPersonalUISettingsPage::GamePlay: BuildGamePlay(); break;
	case EPersonalUISettingsPage::Character: BuildCharacter(); break;
	case EPersonalUISettingsPage::Chat: BuildChat(); break;
	case EPersonalUISettingsPage::Config: BuildConfig(); break;
	case EPersonalUISettingsPage::Keybinds: BuildKeybinds(); break;
	default: break;
	}
	ChildSlot[Canvas.ToSharedRef()];
	if (Page == EPersonalUISettingsPage::Config || Page == EPersonalUISettingsPage::GamePlay)
	{
		// Built with what is in effect now: set again only after a change.
		DraftControlsRevision = PersonalUISettingsConfig::Revision();
		DraftControlsLive = PersonalUISettingsConfig::LiveRevision();
	}
}

void SPersonalUISettingsPage::UpdateDraftControls()
{
	++DraftControlUpdates;
	for (const FDraftSlider& Each : DraftSliders)
	{
		// A slider being dragged keeps its own value and text (a slow one is set when it is let go).
		if (Each.Slider && Each.Slider->GetSliderLook() == EPersonalUIPressLook::Held)
		{
			continue;
		}
		const float V = Each.Get();
		const FString Shown = Each.Format(V);
		if (Each.Text && Each.Text->GetText().ToString() != Shown)
		{
			Each.Text->SetText(FText::FromString(Shown));
		}
		if (Each.Slider && !FMath::IsNearlyEqual(Each.Slider->GetValue(), V, 1e-4f))
		{
			Each.Slider->SetValue(V);
		}
	}
	for (FDraftCheck& Each : DraftChecks)
	{
		// A row whose availability follows another option (Use AC1 Daytime Sky Colors) is set available or not in place.
		if (Each.Enabled && Each.Check && Each.Enabled() != Each.bEnabled)
		{
			Each.bEnabled = !Each.bEnabled;
			Each.Check->SetEnabled(Each.bEnabled);
		}
		if (Each.Check && Each.Check->IsChecked() != (Each.bEnabled && Each.Get()))
		{
			Each.Check->SetChecked(Each.bEnabled && Each.Get());
		}
	}
	UpdateConfigSelects();
	// The folder fields show what is in effect while they are not being typed in.
	for (const TPair<FString, TSharedPtr<SPersonalUITextInput>>& F : Fields)
	{
		if (F.Key == WikiAddressField || !F.Value || F.Value->IsEditing())
		{
			continue;
		}
		const FString Shown = PersonalUISettingsConfig::Text(F.Key);
		if (F.Value->GetText().ToString() != Shown)
		{
			F.Value->SetText(FText::FromString(Shown));
		}
	}
}

void SPersonalUISettingsPage::UpdateConfigSelects()
{
	using namespace PersonalUISettingsPageData;
	for (const FConfigSelect& C : ConfigSelects)
	{
		const PersonalUISettingsConfig::FRow* Row = PersonalUISettingsConfig::FindRow(C.Key);
		const TSharedPtr<SPersonalUISelect> Select = GetSelect(C.Label);
		if (!Row || !Select || !C.On || Select->IsOpen())
		{
			continue;
		}
		const TArray<FString> Options = PersonalUISettingsConfig::OptionsOf(*Row);
		const int32 Chosen = PersonalUISettingsConfig::SelectedIndex(*Row);
		// The box follows the chosen text's width (also after a pick, which has already chosen the row): the select and its label move
		// in place.
		const float Box = SelectBoxCss(Options, Chosen, 0.f);
		if (Select->GetOptions() == Options && Select->GetSelected() == Chosen && Select->GetWidthPx() == PersonalUISizes::CssPx(Box, Step))
		{
			continue;
		}
		Select->SetChoices(Options, Chosen, int32(Box));
		const FIntRect SelectRect = RectCss(C.X + C.W - Box, C.Y, Box, 32.f);
		C.On->SetRect(Select.ToSharedRef(), SelectRect);
		Placed.Add(TEXT("content:select ") + C.Label, SelectRect);
		if (C.LabelText && C.LabelText->GetParentWidget())
		{
			const FIntRect LabelRect = RectCss(C.X, C.Y, C.W - Box, 32.f);
			C.On->SetRect(C.LabelText->GetParentWidget().ToSharedRef(), LabelRect);
			Placed.Add(TEXT("content:select label ") + C.Label, LabelRect);
		}
	}
}

void SPersonalUISettingsPage::UpdateInterfaceControls()
{
	++InterfaceControlUpdates;
	for (const FDraftSlider& Each : InterfaceSliders)
	{
		const FString Shown = Each.Format(Each.Get());
		if (Each.Text && Each.Text->GetText().ToString() != Shown)
		{
			Each.Text->SetText(FText::FromString(Shown));
		}
	}
	for (const FDraftCheck& Each : InterfaceChecks)
	{
		if (Each.Check && Each.Check->IsChecked() != (Each.bEnabled && Each.Get()))
		{
			Each.Check->SetChecked(Each.bEnabled && Each.Get());
		}
	}
	UpdateWikiField();
}

void SPersonalUISettingsPage::UpdateWikiField()
{
	// The wiki's address: drawn not available (as the pages' disabled rows, at 45%) and not usable while Wiki Window is off.
	if (const TSharedPtr<SPersonalUITextInput> Field = GetField(WikiAddressField))
	{
		const bool bOn = PersonalUIWiki::IsOn();
		if (Field->IsEnabled() != bOn)
		{
			if (!bOn)
			{
				Field->EndEditing();
			}
			Field->SetEnabled(bOn);
			Field->SetRenderOpacity(bOn ? 1.f : .45f);
		}
	}
}

FString SPersonalUISettingsPage::GetSliderValueText(const FString& Label) const
{
	for (const FDraftSlider& Each : InterfaceSliders)
	{
		if (Each.Label == Label && Each.Text)
		{
			return Each.Text->GetText().ToString();
		}
	}
	for (const FDraftSlider& Each : DraftSliders)
	{
		if (Each.Label == Label && Each.Text)
		{
			return Each.Text->GetText().ToString();
		}
	}
	return FString();
}

void SPersonalUISettingsPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Settings scroll: the place put back is held over the first ticks, while the content is measured and the window gets its size at the
	// new scale (the desk takes the step a frame later); a scroll of one's own ends it.
	const bool bHold = HoldTicks > 0 && ScrollBox && ScrollBox->GetOffsetPx() == KeptOffsetPx;
	HoldTicks = bHold ? HoldTicks - 1 : 0;
	if (Page == EPersonalUISettingsPage::Config && Step == PersonalUIScale::Step())
	{
		// The window's bottom frame gives the page more room (or takes it back).
		const int32 Base = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), Step).Y;
		const int32 Extra = FMath::Max(0, PersonalUIPaint::SizePx(AllottedGeometry).Y - Base);
		if (Extra != ExtraPx)
		{
			// Audit fixes 2 (gvbz, 2026-11-30): the page is not built again for a new height (it was, every frame of a drag: every row's
			// widgets made again and painted before their first layout pass). The pieces that depend on the height are moved in place.
			ExtraPx = Extra;
			LayOutConfigHeight();
		}
	}
	if (bHold)
	{
		PutPlace(KeptPlace);
	}
	// Interface v179 fixes: Config's import status line came or went (the rows below it move) or an AC2 row's availability changed.
	if (Page == EPersonalUISettingsPage::Config && ConfigLayoutRevision != PersonalUISettingsConfig::LayoutRevision())
	{
		bRebuild = true;
	}
	if (Step != PersonalUIScale::Step() || bRebuild)
	{
		// Settings scroll: built again at a new step, for Config's import status line (it moves the rows) or for another Keybinds group
		// (from its top): the place is kept by the content. The Shortcut Bars' Set Key...: the page scrolls to the command itself.
		const bool bToCommand = Page == EPersonalUISettingsPage::Keybinds && PersonalUIKeybinds::HasFocusPending();
		const FPersonalUISettingsPlace Place = bToCommand ? FPersonalUISettingsPlace() : TakePlace();
		bRebuild = false;
		bKeyScrollTop = false;
		HoldTicks = 0;
		Build();
		if (Place.IsSet())
		{
			PutPlace(Place);
			HoldTicks = PlaceHoldTicks;
		}
		return;
	}
	// The slider built in place of the one with the keyboard focus takes it, once it is in its window.
	if (const TSharedPtr<SPersonalUISlider> S = SliderToFocus.Pin())
	{
		if (FSlateApplication::Get().SetKeyboardFocus(S, EFocusCause::SetDirectly) || !PersonalUISettingsPageData::FocusedSlider.Is(WindowId, PersonalUISettingsPageData::FocusedSlider.Label))
		{
			SliderToFocus.Reset();
		}
	}
	// UI fixes (2026-12-08): on Config, the controls are set in place from what is in effect when it changed, through the page
	// (Revision) or outside it (LiveRevision, an event; a display change kept or reverted). After-merge build 2: the interface options'
	// controls, once per change of an option (a number compared on a frame with none).
	if ((InterfaceSliders.Num() || InterfaceChecks.Num()) && InterfaceControlsRevision != PersonalUIInterfaceLook::OptionsRevision())
	{
		InterfaceControlsRevision = PersonalUIInterfaceLook::OptionsRevision();
		UpdateInterfaceControls();
	}
	if (Page == EPersonalUISettingsPage::Config || Page == EPersonalUISettingsPage::GamePlay)
	{
		const uint32 Revision = PersonalUISettingsConfig::Revision();
		const uint32 Live = PersonalUISettingsConfig::LiveRevision();
		if (Revision != DraftControlsRevision || Live != DraftControlsLive)
		{
			DraftControlsRevision = Revision;
			DraftControlsLive = Live;
			UpdateDraftControls();
		}
	}
	// UI fixes (2026-12-08): a change of the set (a key set, a file loaded, Defaults) updates the page in place: the key cells and the
	// selected row's band read what they show when they paint, the file name line is set here. Nothing is built again, and the scroll
	// box keeps its place. Only the Shortcut Bars' Set Key... (another group, a row scrolled into view) builds the page.
	if (Page == EPersonalUISettingsPage::Keybinds)
	{
		if (PersonalUIKeybinds::HasFocusPending())
		{
			bRebuild = true;
		}
		else if (KeybindsRevision != PersonalUIKeybinds::Revision())
		{
			KeybindsRevision = PersonalUIKeybinds::Revision();
			++KeybindsUpdates;
			const FString Name = PersonalUIKeybinds::FileName();
			if (KeyFileText && KeyFileText->GetText().ToString() != Name)
			{
				KeyFileText->SetText(FText::FromString(Name));
			}
		}
	}
	// The chat sliders follow what is in effect (the other one of the linked pair, Defaults, the console) unless one is being dragged.
	if (Page == EPersonalUISettingsPage::Chat)
	{
		const FVector2D O = PersonalUISettings::ChatOpacity();
		for (const TPair<FString, float>& P : {TPair<FString, float>(TEXT("Inactive Opacity"), O.X), TPair<FString, float>(TEXT("Active Opacity"), O.Y)})
		{
			const TSharedPtr<SPersonalUISlider>* S = Sliders.Find(P.Key);
			if (S && *S && (*S)->GetSliderLook() != EPersonalUIPressLook::Held && !FMath::IsNearlyEqual((*S)->GetValue(), P.Value * 100.f, 0.01f))
			{
				(*S)->SetValue(P.Value * 100.f);
			}
		}
	}
}

void SPersonalUISettingsPage::RebuildNow()
{
	// HUD sizes side item (2026-11-29): the place kept, as the tick's rebuild keeps it.
	const float Offset = ScrollBox ? ScrollBox->GetOffsetPx() : 0.f;
	Build();
	if (ScrollBox)
	{
		ScrollBox->SetOffsetPx(Offset);
	}
}

void SPersonalUISettingsPage::SetExtraHeightPx(int32 Extra)
{
	Extra = FMath::Max(0, Extra);
	if (Page == EPersonalUISettingsPage::Config && Extra != ExtraPx)
	{
		ExtraPx = Extra;
		LayOutConfigHeight();
	}
}

void SPersonalUISettingsPage::LayOutConfigHeight()
{
	using namespace PersonalUISettingsPageData;
	if (Page != EPersonalUISettingsPage::Config || !Canvas || !ScrollBox)
	{
		return;
	}
	// The same places Build gives at this height: the canvas, the scroll box down to 12 above the footer, the footer on the bottom line.
	const FIntPoint BodyPx = FPersonalUIPageArea::SectionBodyPx(PersonalUIMenu::FindSection(TEXT("Settings")), Step) + FIntPoint(0, ExtraPx);
	Canvas->SetSizePx(BodyPx);
	Area = FPersonalUIPageArea::ForBodyPx(BodyPx, Step);
	const FIntRect Box = RectCss(Area.Left(), Area.Top(), Area.Width(), ConfigBoxHeightCss());
	ScrollBox->SetViewHeightPx(Box.Height());
	Canvas->SetRect(ScrollBox.ToSharedRef(), Box);
	Placed.Add(TEXT("scroll box"), Box);
	const int32 FooterTop = SpCss(Area.Bottom() - 32.f, Step);
	for (const TCHAR* Label : {TEXT("Defaults")})
	{
		const FString Name = FString(TEXT("button ")) + Label;
		const TSharedPtr<SPersonalUIButton> B = GetButton(Label);
		if (FIntRect* R = Placed.Find(Name); R && B)
		{
			*R = FIntRect(R->Min.X, FooterTop, R->Max.X, FooterTop + R->Height());
			Canvas->SetRect(B.ToSharedRef(), *R);
		}
	}
	++HeightLayouts;
}

float SPersonalUISettingsPage::ConfigBoxHeightCss() const
{
	return Area.FillTo(Area.Top()) - 32.f - 12.f;
}

TSharedPtr<SPersonalUIButton> SPersonalUISettingsPage::GetButton(const FString& Label) const
{
	const TSharedPtr<SPersonalUIButton>* B = Buttons.Find(Label);
	return B ? *B : nullptr;
}

TSharedPtr<SPersonalUICheck> SPersonalUISettingsPage::GetCheck(const FString& Key) const
{
	const TSharedPtr<SPersonalUICheck>* C = Checks.Find(Key);
	return C ? *C : nullptr;
}

TSharedPtr<SPersonalUISlider> SPersonalUISettingsPage::GetSlider(const FString& Label) const
{
	const TSharedPtr<SPersonalUISlider>* S = Sliders.Find(Label);
	return S ? *S : nullptr;
}

TSharedPtr<SPersonalUISelect> SPersonalUISettingsPage::GetSelect(const FString& Label) const
{
	const TSharedPtr<SPersonalUISelect>* S = Selects.Find(Label);
	return S ? *S : nullptr;
}

// --- Game Play ---------------------------------------------------------------------------------------------------------------

void SPersonalUISettingsPage::BuildGamePlay()
{
	using namespace PersonalUISettingsPageData;
	// The body split at its center, 16 between the halves; each half 16 from its edge of the page (the page area's margins).
	const float Half = (Area.Width() - 16.f) / 2.f;
	// Left: the five menu buttons, 276 by 32, 42 apart, centered across the left half, at the top.
	const float ButtonW = 276.f;
	const TConstArrayView<const TCHAR*> Labels = PersonalUISettings::GamePlayButtons();
	for (int32 I = 0; I < Labels.Num(); ++I)
	{
		const FString Label = Labels[I];
		AddButton(Label, RectCss(Area.Left() + (Half - ButtonW) / 2.f, Area.Top() + 42.f * I, ButtonW, 32.f), true,
			FSimpleDelegate::CreateLambda([Label] { PersonalUISettings::ClickGamePlay(Label, TEXT("click")); }));
	}
	// Right: User Interface Options and Shortcut Menu Options in a scroll box as Config's (its thin line and the standard scrollbar), the
	// rows, headings and spacing Config's, in one column; the box from the page area's top to its bottom.
	const float BoxX = Area.Left() + Half + 16.f, BoxW = Area.Right() - BoxX, BoxH = Area.Height();
	const float ContentW = BoxW - 14.f;
	const float ColX[2] = {10.f, 10.f};
	const float ColW[2] = {ContentW - 20.f, ContentW - 20.f};
	float ColY[2] = {0.f, 12.f};
	bool bFirst[2] = {true, true};
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	BuildConfigRows(&Content.Get(), ColX, ColW, ColY, bFirst, true);
	BuildInterfaceGroups(&Content.Get(), ColX, ColW, ColY, bFirst);
	ContentCss = ColY[1] + 2.f;
	Content->SetSizePx(FIntPoint(SpCss(ContentW, Step), SpCss(ContentCss, Step)));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(int32(BoxW)).HeightCss(int32(BoxH)).StepCss(31)[Content];
	Place(TEXT("scroll box"), ScrollBox.ToSharedRef(), RectCss(BoxX, Area.Top(), BoxW, BoxH));
}

// --- Interface and Shortcut Menu (on Game Play) -------------------------------------------------------------------------------

void SPersonalUISettingsPage::BuildInterfaceGroups(SPersonalUIPxCanvas* On, const float ColX[2], const float ColW[2], float ColY[2], bool bFirst[2])
{
	using namespace PersonalUISettingsPageData;
	using PersonalUIInterfaceLook::EOpacity;
	// Each takes effect at once. In column 1: the interface options as rows of User Interface Options (after the client's rows of that
	// group, no heading of their own), then the category Shortcut Menu Options; a slider row 47, a select row 32, a toggle row 22, 10
	// between rows, 20 between groups.
	auto Heading = [&](int32 C, const TCHAR* Text)
	{
		ColY[C] += bFirst[C] ? 0.f : 10.f;
		AddHeading(Text, ColX[C], ColY[C], ColW[C], On);
		ColY[C] += 30.f;
		bFirst[C] = false;
	};
	auto PercentText = [](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V)); };
	// After-merge build 2: the interface options' controls follow PersonalUIInterfaceLook::OptionsRevision (UpdateInterfaceControls).
	TGuardValue<bool> FollowInterface(bFollowInterface, true);
	{
		const int32 C = 1;
		const float X = ColX[C] + 12.f, W = ColW[C] - 24.f;
		float& Y = ColY[C];
		// A slider from 80 to 120% by 1, as the opacity sliders, in the drop-down's place. The value shows while
		// dragging; the scale changes when the handle is let go, or when an arrow key moves it.
		AddSlider(TEXT("Interface Scale"), X, Y, W, float(PersonalUISizes::MinStep), float(PersonalUISizes::MaxStep), 1.f,
			[] { return float(PersonalUIScale::SavedStep()); },
			[](float) {},
			PercentText, On,
			[](float V)
			{
				const int32 S = PersonalUIScale::NearestStep(V);
				if (S != PersonalUIScale::SavedStep())
				{
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings Interface Scale %d%% (saved)"), S);
					PersonalUIScale::Save(S);
				}
			}, true);
		Y += 47.f + 10.f;
		TArray<FString> Colors;
		for (const TCHAR* Name : PersonalUIInterfaceLook::BackgroundNames())
		{
			Colors.Add(Name);
		}
		// The drop-down as wide as its longest text (123 at 15 px text, settings_rects.json).
		AddSelect(TEXT("Background Color"), X, Y, W, 123.f, Colors, PersonalUIInterfaceLook::GetBackground(), [](int32 Index)
		{
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings Background Color %s (click)"), PersonalUIInterfaceLook::BackgroundNames()[Index]);
			PersonalUIInterfaceLook::SetBackground(Index);
		}, On);
		Y += 32.f + 10.f;
		// 2026-11-30 (gvbz, audit): no Target Bar Opacity; the target window is always drawn at 100%.
		const TPair<const TCHAR*, EOpacity> Opacities[] = {{TEXT("Main Window Opacity"), EOpacity::MainWindow}, {TEXT("Pack Window Opacity"), EOpacity::PackWindow}};
		for (const TPair<const TCHAR*, EOpacity>& Each : Opacities)
		{
			const EOpacity Which = Each.Value;
			const FString Label = Each.Key;
			AddSlider(Label, X, Y, W, float(PersonalUIInterfaceLook::MinOpacity), float(PersonalUIInterfaceLook::MaxOpacity), 1.f,
				[Which] { return float(PersonalUIInterfaceLook::GetOpacity(Which)); },
				// Settings fixes: a step of the drag is in effect at once and writes nothing; the press's end saves the value once.
				[Which](float V) { PersonalUIInterfaceLook::SetOpacityLive(Which, FMath::RoundToInt(V)); },
				PercentText, On,
				[Which, Label](float V)
				{
					PersonalUIInterfaceLook::SetOpacityLive(Which, FMath::RoundToInt(V));
					if (PersonalUIInterfaceLook::SaveOpacity(Which))
					{
						UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings %s %d%% (saved)"), *Label, PersonalUIInterfaceLook::GetOpacity(Which));
					}
				});
			Y += 47.f + 10.f;
		}
		AddToggle(TEXT("Snap Windows"), X, Y, [] { return PersonalUIWindowSettings::IsSnapSaved(); },
			[](bool bOn) { PersonalUIWindowSettings::SetSnapSaved(bOn); UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings Snap Windows %d"), bOn ? 1 : 0); }, true, On);
		Y += 22.f + 10.f;
		AddToggle(TEXT("Health Bars Above Mobs"), X, Y, [] { return PersonalHealthBars::IsOn(); },
			[](bool bOn) { PersonalHealthBars::SetOn(bOn); UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings Health Bars Above Mobs %d"), bOn ? 1 : 0); }, true, On);
		Y += 22.f + 10.f;
		// (gvbz, 2026-12-13) Scrolling Combat Text, directly after Health Bars Above Mobs; off at first, at once, per computer.
		AddToggle(TEXT("Scrolling Combat Text"), X, Y, [] { return PersonalCombatText::IsOn(); },
			[](bool bOn) { PersonalCombatText::SetOn(bOn, TEXT("Settings")); }, true, On);
		Y += 22.f + 10.f;
		// (gvbz, 2026-12-14) Hover Descriptions, directly after Scrolling Combat Text; on at first, at once, per computer.
		AddToggle(PersonalUIHoverCard::OptionLabel, X, Y, [] { return PersonalUIHoverCard::IsOn(); },
			[](bool bOn) { PersonalUIHoverCard::SetOn(bOn, TEXT("Settings")); }, true, On);
		Y += 22.f + 10.f;
		// Map build 3: the Compass's map and letters turn so the character's facing is up. Off by default; it acts at once.
		AddToggle(TEXT("Rotate Compass with Character"), X, Y, [] { return PersonalUICompass::IsRotating(); },
			[](bool bOn) { PersonalUICompass::SetRotating(bOn, TEXT("Settings")); }, true, On);
		Y += 22.f + 10.f;
		// (gvbz, 2026-12-10) impassable terrain and contour lines on the Compass and the Map page; per computer, at once.
		for (int32 I = 0; I < PersonalUITerrain::NumOptions; ++I)
		{
			const PersonalUITerrain::EOption Option = PersonalUITerrain::EOption(I);
			AddToggle(PersonalUITerrain::OptionLabel(Option), X, Y, [Option] { return PersonalUITerrain::IsOn(Option); },
				[Option](bool bOn) { PersonalUITerrain::SetOn(Option, bOn, TEXT("Settings")); }, true, On, EPersonalUICheckKind::Checkbox);
			Y += 22.f + 10.f;
		}
		// The wiki window (2026-12-05): the check box, and under it the wiki's address, not available while the check box is off. Both
		// act at once; the address is taken when the box is left or Enter is pressed (PersonalUIWiki::SetAddressText).
		// The label is Self Hosted Wiki Page (gvbz, 2026-12-05); the setting kept is the same ([Personal.UI] WikiWindow).
		AddToggle(PersonalUIWiki::OptionLabel, X, Y, [] { return PersonalUIWiki::IsOn(); },
			[](bool bOn) { PersonalUIWiki::SetOn(bOn, TEXT("Settings")); }, true, On, EPersonalUICheckKind::Checkbox);
		Y += 22.f + 10.f;
		{
			TSharedRef<SPersonalUITextInput> Field = SNew(SPersonalUITextInput).WidthCss(int32(W)).HintText(FText::FromString(PersonalUIWiki::AddressHint))
				.Text(FText::FromString(PersonalUIWiki::Address()))
				.OnTextCommitted(FOnTextCommitted::CreateLambda([](const FText& T, ETextCommit::Type) { PersonalUIWiki::SetAddressText(T.ToString(), TEXT("Settings")); }));
			Fields.Add(WikiAddressField, Field);
			Place(TEXT("field Wiki Address"), Field, RectCss(X, Y, W, 32.f), On);
			UpdateWikiField();
		}
		Y += 32.f + 10.f;
		// Autopack (gvbz 2026-12-08): the three switches of whole features, check boxes as Self Hosted Wiki Page's, on by
		// default, acting at once, kept per computer (PersonalUIFeatures).
		for (int32 I = 0; I < PersonalUIFeatures::NumFeatures; ++I)
		{
			const PersonalUIFeatures::EFeature Feature = PersonalUIFeatures::EFeature(I);
			AddToggle(PersonalUIFeatures::OptionLabel(Feature), X, Y, [Feature] { return PersonalUIFeatures::IsOn(Feature); },
				[Feature](bool bOn) { PersonalUIFeatures::SetOn(Feature, bOn, TEXT("Settings")); }, true, On, EPersonalUICheckKind::Checkbox);
			Y += 22.f + 10.f;
		}
		// After-merge build 2 (gvbz, 2026-12-01): Vertical Vitals Bars left Config; the vitals' two buttons switch their form.
	}
	{
		const int32 C = 1;
		const float X = ColX[C] + 12.f, W = ColW[C] - 24.f;
		float& Y = ColY[C];
		Heading(C, TEXT("Shortcut Menu Options"));
		AddSelect(TEXT("Shortcut Menu Rows"), X, Y, W, 51.f, {TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4")}, PersonalUIShortcutBars::Rows() - 1,
			[](int32 Index)
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings Shortcut Menu Rows %d (click)"), Index + 1);
				PersonalUIShortcutBars::SetRows(Index + 1);
			}, On);
		Y += 32.f + 10.f;
		AddSlider(TEXT("Shortcut Menu Opacity"), X, Y, W, float(PersonalUIShortcutBars::MinOpacity), float(PersonalUIShortcutBars::MaxOpacity), 1.f,
			[] { return float(PersonalUIShortcutBars::Opacity()); },
			[](float V) { PersonalUIShortcutBars::SetOpacityLive(FMath::RoundToInt(V)); PersonalUIShortcutBars::Redraw(); },
			PercentText, On,
			[](float V)
			{
				PersonalUIShortcutBars::SetOpacityLive(FMath::RoundToInt(V));
				if (PersonalUIShortcutBars::SaveOpacity())
				{
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings Shortcut Menu Opacity %d%% (saved)"), PersonalUIShortcutBars::Opacity());
				}
				PersonalUIShortcutBars::Redraw();
			});
		Y += 47.f + 10.f;
		AddToggle(TEXT("Show Auxiliary Shortcut Menu"), X, Y, [] { return PersonalUIShortcutBars::ShowAuxBar(); },
			[](bool bOn) { PersonalUIShortcutBars::SetShowAuxBar(bOn); }, true, On);
		Y += 22.f + 10.f;
		AddToggle(TEXT("Show Target Effect Timers"), X, Y, [] { return PersonalUIShortcutBars::ShowTargetTimers(); },
			[](bool bOn) { PersonalUIShortcutBars::SetShowTargetTimers(bOn); }, true, On);
		Y += 22.f + 10.f;
		AddToggle(TEXT("Show Key Labels"), X, Y, [] { return PersonalUIShortcutBars::ShowKeyLabels(); },
			[](bool bOn) { PersonalUIShortcutBars::SetShowKeyLabels(bOn); }, true, On);
		Y += 22.f + 10.f;
		// After-merge build 3 (gvbz, 2026-12-02): the Shortcut Menu's blank slots hidden while pinned.
		AddToggle(TEXT("Hide Blank Slots"), X, Y, [] { return PersonalUIShortcutBars::HideBlankSlots(); },
			[](bool bOn) { PersonalUIShortcutBars::SetHideBlankSlots(bOn); }, true, On);
		Y += 22.f + 10.f;
		AddToggle(TEXT("Disable Dragging"), X, Y, [] { return PersonalUIShortcutBars::DisableDragging(); },
			[](bool bOn) { PersonalUIShortcutBars::SetDisableDragging(bOn); }, true, On);
		Y += 22.f + 10.f;
		// After-merge build 4a (gvbz, 2026-12-02): the cooldown cover on the Shortcut Menu's slots.
		AddToggle(TEXT("Cooldown Timers"), X, Y, [] { return PersonalUIShortcutBars::CooldownTimers(); },
			[](bool bOn) { PersonalUIShortcutBars::SetCooldownTimers(bOn); }, true, On);
		Y += 22.f + 10.f;
		// (gvbz, 2026-12-13) Autofill Spirit Below is a setting of each Summon slot since; its row here is gone.
		// (gvbz, 2026-12-12) the attack slots' range shade, last in the group.
		AddToggle(TEXT("Shortcut Range Indicator"), X, Y, [] { return PersonalUIShortcutBars::RangeIndicator(); },
			[](bool bOn) { PersonalUIShortcutBars::SetRangeIndicator(bOn); }, true, On);
		Y += 22.f + 10.f;
	}
}

// --- Character ---------------------------------------------------------------------------------------------------------------

void SPersonalUISettingsPage::BuildCharacter()
{
	using namespace PersonalUISettingsPageData;
	// One scroll box over the content area down to 8 above the footer (840 by 538 at the card's size), the footer on the bottom line.
	const float BoxW = Area.Width(), BoxH = Area.FillTo(Area.Top()) - 32.f - 12.f;
	// The groups: a heading (20) and its rows (21 high, 28 apart from 27 below the heading), 16 between groups.
	struct FGroup
	{
		FString Title;
		TArray<PersonalUISettings::FCharacterRow> Rows;
		float Height() const { return 20.f + 28.f * Rows.Num(); }
	};
	TArray<FGroup> Groups;
	for (const PersonalUISettings::FCharacterRow& R : PersonalUISettings::CharacterRows())
	{
		if (R.Option == INDEX_NONE)
		{
			Groups.Add({R.Label, {}});
		}
		else if (Groups.Num())
		{
			Groups.Last().Rows.Add(R);
		}
	}
	// The first column holds UI Behavior, UI Display and Grouping, the second the other three (README, second delivery: fixed).
	auto ColumnH = [&Groups](int32 From, int32 To)
	{
		float H = 0.f;
		for (int32 G = From; G < To; ++G)
		{
			H += Groups[G].Height() + (G > From ? 16.f : 0.f);
		}
		return H;
	};
	const int32 Split = FMath::Min(3, Groups.Num());
	const float Best = FMath::Max(ColumnH(0, Split), ColumnH(Split, Groups.Num()));
	// 12 above the columns and 16 under the taller one (the reference's content, 876 at the card's size).
	ContentCss = 12.f + Best + 16.f;
	const float ColW = (BoxW - 14.f - 2.f * 10.f - 24.f) / 2.f;
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	Content->SetSizePx(FIntPoint(SpCss(BoxW - 14.f, Step), SpCss(ContentCss, Step)));
	for (int32 G = 0; G < Groups.Num(); ++G)
	{
		const bool bSecond = G >= Split;
		const float X = bSecond ? 10.f + ColW + 24.f : 10.f;
		const float Y = 12.f + (bSecond ? ColumnH(Split, G) + (G > Split ? 16.f : 0.f) : ColumnH(0, G) + (G > 0 ? 16.f : 0.f));
		AddHeading(Groups[G].Title, X, Y, ColW, &Content.Get());
		for (int32 I = 0; I < Groups[G].Rows.Num(); ++I)
		{
			const int32 Option = Groups[G].Rows[I].Option;
			const FString& Label = Groups[G].Rows[I].Label;
			// UI fixes: the box shows the client's option and a click sends it at once.
			TSharedRef<SPersonalUICheck> C = SNew(SPersonalUICheck).Text(FText::FromString(Label))
				.bChecked_Lambda([Option] { return PersonalUISettings::IsOptionSet(Option); })
				.OnChanged(FOnPersonalUIBool::CreateLambda([Option, Used = NoteUsed(TEXT("check ") + Label)](bool bOn)
				{
					Used();
					PersonalUISettings::SetCharacterOption(Option, bOn, TEXT("click"));
				}));
			Checks.Add(Label, C);
			CheckKeys.Add(Label);
			// 22 high: the 20 css px box lands 1 lower, where the palette's box at its row's .5 is drawn.
			Place(TEXT("check ") + Label, C, RectCss(X + 12.f, Y + 27.f + 28.f * I, ColW - 12.f, 22.f), &Content.Get());
		}
	}
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(int32(BoxW)).HeightCss(int32(BoxH)).StepCss(28)[Content];
	Place(TEXT("scroll box"), ScrollBox.ToSharedRef(), RectCss(Area.Left(), Area.Top(), BoxW, BoxH));
	AddFooter(Area.Right());
}

// --- Chat ---------------------------------------------------------------------------------------------------------------------

FString SPersonalUISettingsPage::FitRowName(const FString& Text, int32 WidthPx, int32 Step)
{
	using namespace PersonalUISettingsPageData;
	return FitText(Text, PersonalUIFonts::Font(SpBody(false)), WidthPx, Step);
}

void SPersonalUISettingsPage::BuildChat()
{
	using namespace PersonalUISettingsPageData;
	// The table box (516 wide, filling the content area's height): the head's two rows of 29 with the thin line, then the rows of 29:
	// the 15 channels, and the chat filters build's chat filters, each heading a row of its own and its filters under it. The head stays in place and
	// the rows under it scroll (SPersonalUIHeadTable), with the box's scrollbar; the five box columns move left by the bar's width.
	const float TableW = 516.f, Row = 29.f;
	// The columns follow their text (settings_rects.json at 15 px text, 2026-11-29): Channel 219, Main 92.73, each window 51.05.
	const float ColChannel = 219.f, ColMain = 92.73f, ColWindow = 51.05f;
	const int32 BarPx = SPersonalUIScrollbar::ThicknessPx();
	const int32 WidthPx = SpCss(TableW, Step) - BarPx;
	const int32 HeadPx = SpCss(2.f * Row, Step);
	const int32 NumRows = PersonalUISettings::ChatGroups().Num() + PersonalUIChatFilters::Headings().Num() + PersonalUIChatFilters::Filters().Num();
	// A box column's rectangle: as the palette places it, moved left by the bar.
	auto Moved = [BarPx](FIntRect R) { R.Min.X -= BarPx; R.Max.X -= BarPx; return R; };
	TSharedRef<SPersonalUIPxCanvas> Head = SNew(SPersonalUIPxCanvas);
	Head->SetSizePx(FIntPoint(WidthPx, HeadPx));
	TSharedRef<SPersonalUIPxCanvas> Table = SNew(SPersonalUIPxCanvas);
	Table->SetSizePx(FIntPoint(WidthPx, SpCss(2.f * Row + Row * NumRows, Step)));
	const FLinearColor HeadColor = SpSrgb(0xCAB06D);
	AddText(TEXT("head Channel"), TEXT("Channel"), RectCss(8.f, Row, ColChannel - 8.f, Row), true, HeadColor, HAlign_Left, &Head.Get());
	AddText(TEXT("head Main"), TEXT("Main"), Moved(RectCss(ColChannel, Row, ColMain, Row)), true, HeadColor, HAlign_Center, &Head.Get());
	AddText(TEXT("head Chat Window"), TEXT("Chat Window"), Moved(RectCss(ColChannel + ColMain, 0.f, 4.f * ColWindow, Row)), true, HeadColor, HAlign_Center, &Head.Get());
	for (int32 W = 1; W <= 4; ++W)
	{
		AddText(FString::Printf(TEXT("head %d"), W), FString::FromInt(W), Moved(RectCss(ColChannel + ColMain + ColWindow * (W - 1), Row, ColWindow, Row)), true, HeadColor,
			HAlign_Center, &Head.Get());
	}
	Place(TEXT("head line"), SNew(SSpLine), FIntRect(0, HeadPx - 1, WidthPx, HeadPx), &Head.Get());
	Place(TEXT("head line top"), SNew(SSpLine), FIntRect(SpCss(ColChannel + ColMain, Step) - BarPx, SpCss(Row, Step) - 1, WidthPx, SpCss(Row, Step)), &Head.Get());
	// A row's name: cut with an ellipsis when it is wider than its place (it never runs into the Main box).
	const FSlateFontInfo NameFont = PersonalUIFonts::Font(SpBody(false));
	auto Name = [&](const FString& Key, const FString& Text, float Y, const FLinearColor& Color)
	{
		FIntRect R = RectCss(8.f, Y, ColChannel - 8.f, Row);
		R.Max.X -= BarPx;
		const FString Shown = PersonalUISettingsPageData::FitText(Text, NameFont, R.Width(), Step);
		RowTexts.Add(Key, Shown);
		AddText(Key, Shown, R, false, Color, HAlign_Left, &Table.Get());
	};
	// One check box of a row in window W (0 the main window).
	auto Box = [&](const FString& Key, int32 W, float Y, TSharedRef<SPersonalUICheck> C)
	{
		const float CellX = W == 0 ? ColChannel : ColChannel + ColMain + ColWindow * (W - 1);
		const float CellW = W == 0 ? ColMain : ColWindow;
		Checks.Add(Key, C);
		CheckKeys.Add(Key);
		Place(TEXT("check ") + Key, C, Moved(RectCss(CellX + (CellW - 20.f) / 2.f, Y + 4.5f, 20.f, 20.f)), &Table.Get());
	};
	for (int32 G = 0; G < PersonalUISettings::ChatGroups().Num(); ++G)
	{
		const float Y = 2.f * Row + Row * G;
		Name(FString::Printf(TEXT("row %d"), G), PersonalUISettings::ChatGroups()[G].Label, Y, PersonalUIText::Ink());
		for (int32 W = 0; W < PersonalUISettings::NumChatWindows; ++W)
		{
			if (W == 0 && G == 0)
			{
				// The main window always shows Gameplay.
				AddText(TEXT("Always"), TEXT("Always"), Moved(RectCss(ColChannel, Y, ColMain, Row)), false, PersonalUIText::InkMuted(), HAlign_Center, &Table.Get());
				continue;
			}
			Box(FString::Printf(TEXT("%d:%d"), W, G), W, Y, SNew(SPersonalUICheck)
				.bChecked_Lambda([W, G] { return PersonalUISettings::HasGroup(PersonalUISettings::ChatFilter(W), G); })
				.OnChanged(FOnPersonalUIBool::CreateLambda([W, G](bool bOn) { PersonalUISettings::SetChatGroup(W, G, bOn, TEXT("click")); })));
		}
	}
	// The filters, under their headings (a heading: its name in the head's gold and the thin line under it, no boxes).
	int32 Line = PersonalUISettings::ChatGroups().Num();
	int32 Heading = INDEX_NONE;
	for (int32 I = 0; I < PersonalUIChatFilters::Filters().Num(); ++I)
	{
		const PersonalUIChatFilters::FFilter& F = PersonalUIChatFilters::Filters()[I];
		if (F.Heading != Heading)
		{
			Heading = F.Heading;
			const float Y = 2.f * Row + Row * Line++;
			Name(FString::Printf(TEXT("heading row %d"), Heading), PersonalUIChatFilters::Headings()[Heading], Y, HeadColor);
			const int32 Bottom = SpCss(Y + Row, Step);
			Place(FString::Printf(TEXT("heading line %d"), Heading), SNew(SSpLine), FIntRect(0, Bottom - 1, WidthPx, Bottom), &Table.Get());
		}
		const float Y = 2.f * Row + Row * Line++;
		Name(FString::Printf(TEXT("filter row %d"), I), F.Name, Y, PersonalUIText::Ink());
		for (int32 W = 0; W < PersonalUIChatFilters::NumWindows; ++W)
		{
			Box(FString::Printf(TEXT("f%d-%d"), W, I), W, Y, SNew(SPersonalUICheck)
				.bChecked_Lambda([W, I] { return PersonalUIChatFilters::IsShown(W, I); })
				.OnChanged(FOnPersonalUIBool::CreateLambda([W, I](bool bOn) { PersonalUIChatFilters::SetShown(W, I, bOn, TEXT("click")); })));
		}
	}
	// The box's offset, for the head (the box is made after its content).
	const TSharedRef<TWeakPtr<SPersonalUIScrollBox>> BoxRef = MakeShared<TWeakPtr<SPersonalUIScrollBox>>();
	SAssignNew(HeadTable, SPersonalUIHeadTable).HeadPx(HeadPx).Head(Head).Rows(Table)
		.OffsetPx_Lambda([BoxRef] { const TSharedPtr<SPersonalUIScrollBox> B = BoxRef->Pin(); return B ? B->GetOffsetPx() : 0.f; });
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(int32(TableW)).HeightCss(int32(Area.Height())).StepCss(29)[HeadTable.ToSharedRef()];
	*BoxRef = ScrollBox;
	Place(TEXT("table box"), ScrollBox.ToSharedRef(), RectCss(Area.Left(), Area.Top(), TableW, Area.Height()));
	// Right, from 556 to the content area's right: General Options, the two sliders, the footer. Own chat windows, build 2: the row
	// Hide Chat Window Inputs that stood under the sliders (drawn not available) is gone; the setting is only in the Chat box's
	// right-click list (PersonalUIChatTarget.h). Nothing stood under it but the footer, which stays on the bottom line.
	const float X = Area.Left() + TableW + 24.f, W = Area.Right() - X, In = 12.f;
	AddHeading(TEXT("General Options"), X, Area.Top(), W);
	// UI fixes: the chat windows follow the drag.
	AddSlider(TEXT("Inactive Opacity"), X + In, 50.f, W - 2.f * In, 0.f, 100.f, 1.f, [] { return PersonalUISettings::ChatOpacity().X * 100.f; },
		[](float V) { PersonalUISettings::SetChatOpacity(false, V / 100.f); }, [](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V)); });
	AddSlider(TEXT("Active Opacity"), X + In, 111.f, W - 2.f * In, 0.f, 100.f, 1.f, [] { return PersonalUISettings::ChatOpacity().Y * 100.f; },
		[](float V) { PersonalUISettings::SetChatOpacity(true, V / 100.f); }, [](float V) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(V)); });
	AddFooter(Area.Right());
}

// --- Config -------------------------------------------------------------------------------------------------------------------

void SPersonalUISettingsPage::BuildConfigRows(SPersonalUIPxCanvas* On, const float ColX[2], const float ColW[2], float ColY[2], bool bFirst[2], bool bGamePlay)
{
	using namespace PersonalUISettingsPageData;
	using PersonalUISettingsConfig::EKind;
	using PersonalUISettingsConfig::FRow;
	// A slider row 47, a select or field row 32, a check row 21, 10 between rows, 20 between groups, a heading 20 and 10 under it; a row 12
	// in from its column at each side.
	for (const FRow& R : PersonalUISettingsConfig::Rows())
	{
		if (PersonalUISettingsConfig::OnGamePlay(R) != bGamePlay || !PersonalUISettingsConfig::IsShown(R))
		{
			continue;
		}
		// Game Play has one column (column 1 of the arrays).
		const int32 C = bGamePlay ? 1 : R.Column;
		float& Y = ColY[C];
		const float X = ColX[C] + 12.f, W = ColW[C] - 24.f;
		const FString Key = R.Key;
		switch (R.Kind)
		{
		case EKind::Heading:
			Y += bFirst[C] ? 0.f : 10.f;
			AddHeading(R.Label, ColX[C], Y, ColW[C], On);
			Y += 30.f;
			bFirst[C] = false;
			continue;
		case EKind::Slider:
		{
			const FRow Row = R;
			TGuardValue<bool> FollowDraft(bFollowDraft, true);
			// UI fixes: a slider follows the drag (only what is cheap at each step) and is set in full when let go; a slow one (its change
			// builds the far terrain again) is set only when let go.
			const bool bSlow = PersonalUISettingsConfig::IsSlow(R);
			AddSlider(R.Label, X, Y, W, R.Min, R.Max, R.Step, [Key] { return PersonalUISettingsConfig::Value(Key); },
				[Key, bSlow](float V) { if (!bSlow) { PersonalUISettingsConfig::SetValue(Key, V, false); } },
				[Row](float V) { return PersonalUISettingsConfig::ValueText(Row, V); }, On,
				[Key](float V) { PersonalUISettingsConfig::SetValue(Key, V, true); });
			Y += 47.f;
			break;
		}
		case EKind::Check:
		{
			TGuardValue<bool> FollowDraft(bFollowDraft, true);
			AddToggle(R.Label, X, Y, [Key] { return PersonalUISettingsConfig::Value(Key) > .5f; },
				[Key](bool bOn) { PersonalUISettingsConfig::SetValue(Key, bOn ? 1.f : 0.f); }, PersonalUISettingsConfig::IsEnabled(R), On, EPersonalUICheckKind::Checkbox);
			const FRow Row = R;
			DraftChecks.Last().Enabled = [Row] { return PersonalUISettingsConfig::IsEnabled(Row); };
			Y += 21.f;
			break;
		}
		case EKind::Select:
		{
			const FRow Row = R;
			// A choice takes effect at once. UI fixes: it can change the box's width (the chosen text) and Resolution's list (Display):
			// the select is set in place (UpdateConfigSelects), nothing is built again.
			AddSelect(R.Label, X, Y, W, 0.f, PersonalUISettingsConfig::OptionsOf(R), PersonalUISettingsConfig::SelectedIndex(R),
				[Row](int32 Index) { PersonalUISettingsConfig::Select(Row, Index); }, On);
			FConfigSelect Record;
			Record.Key = R.Key;
			Record.Label = R.Label;
			Record.X = X;
			Record.Y = Y;
			Record.W = W;
			Record.On = StaticCastSharedRef<SPersonalUIPxCanvas>(On->AsShared());
			Record.LabelText = SelectLabels.FindRef(R.Label);
			ConfigSelects.Add(Record);
			Y += 32.f;
			break;
		}
		case EKind::Status:
		{
			// Interface v179 fixes: his import status line under the field, in the page's text color, wrapped to the column; drawn only
			// while it has a message (the rows below move down).
			const FString Message = PersonalUISettingsConfig::Status();
			if (Message.IsEmpty())
			{
				continue;
			}
			const FSlateFontInfo Font = PersonalUIFonts::Font(PersonalUIFonts::Body());
			TArray<FString> Words, Lines;
			Message.ParseIntoArrayWS(Words);
			for (const FString& Word : Words)
			{
				const FString Longer = Lines.IsEmpty() ? Word : Lines.Last() + TEXT(" ") + Word;
				if (!Lines.IsEmpty() && PersonalUIText::CssWidth(Longer, Font, 100) <= W)
				{
					Lines.Last() = Longer;
				}
				else
				{
					Lines.Add(Word);
				}
			}
			for (int32 I = 0; I < Lines.Num(); ++I)
			{
				StatusLines.Add(AddText(I == 0 ? FString(TEXT("status")) : FString::Printf(TEXT("status %d"), I + 1), Lines[I], RectCss(X, Y + 21.f * I, W, 21.f), false,
					PersonalUIText::Ink(), HAlign_Left, On));
			}
			Y += 21.f * Lines.Num();
			break;
		}
		default:
		{
			// The field and its buttons on one line, ending 12 in from the column's right: Browse... (and Import for the Legions sky).
			const bool bLegions = R.Kind == EKind::Legions;
			// The palette's widths (settings_rects.json at 15 px text): Browse... 97.86, Import 96.
			const float BrowseW = 97.86f, ImportW = bLegions ? 96.f : 0.f;
			const float FieldW = W - BrowseW - 8.f - (bLegions ? ImportW + 8.f : 0.f);
				// UI fixes: the screenshot folder takes effect when the field is left or Enter is pressed; the Legions path is the field's own.
			TSharedRef<SPersonalUITextInput> Field = bLegions
				? SNew(SPersonalUITextInput).WidthCss(int32(FieldW)).HintText(FText::FromString(R.Label))
					.Text(FText::FromString(PersonalUISettingsConfig::Text(Key)))
					.OnTextChanged(FOnTextChanged::CreateLambda([Key](const FText& T) { PersonalUISettingsConfig::SetText(Key, T.ToString()); }))
				: SNew(SPersonalUITextInput).WidthCss(int32(FieldW)).HintText(FText::FromString(R.Label))
					.Text(FText::FromString(PersonalUISettingsConfig::Text(Key)))
					.OnTextCommitted(FOnTextCommitted::CreateLambda([Key](const FText& T, ETextCommit::Type) { PersonalUISettingsConfig::SetText(Key, T.ToString()); }));
			Field->SetEnabled(PersonalUISettingsConfig::IsEnabled(R));
			Fields.Add(Key, Field);
			Place(TEXT("field ") + R.Label, Field, RectCss(X, Y, FieldW, 32.f), On);
			auto AddRowButton = [&](const TCHAR* Label, float BX, float BW, TFunction<void()> Do)
			{
				const FString Name = FString(Label) + (bLegions ? TEXT("") : TEXT(" (Screenshots)"));
				TSharedRef<SPersonalUIButton> B = SNew(SPersonalUIButton).Text(FText::FromString(Label)).FixedWidthPx(RectCss(BX, Y, BW, 32.f).Width())
					.OnClicked(FSimpleDelegate::CreateLambda([Do, Used = NoteUsed(TEXT("button ") + Name)] { Used(); Do(); }));
				Buttons.Add(Name, B);
				ButtonLabels.Add(Name);
				const FIntRect Place32 = RectCss(BX, Y, BW, 32.f);
				Place(TEXT("button ") + Name, B, FIntRect(Place32.Min, FIntPoint(Place32.Max.X, Place32.Min.Y + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step))), On);
			};
			AddRowButton(TEXT("Browse..."), X + FieldW + 8.f, BrowseW, [bLegions]
			{
				// The field shows the folder picked in place (UpdateDraftControls).
				bLegions ? PersonalUISettingsConfig::BrowseLegions() : PersonalUISettingsConfig::BrowseScreenshots();
			});
			if (bLegions)
			{
				AddRowButton(TEXT("Import"), X + FieldW + 8.f + BrowseW + 8.f, ImportW, [] { PersonalUISettingsConfig::ImportLegions(); });
			}
			Y += 32.f;
			break;
		}
		}
		Y += 10.f;
	}
}

void SPersonalUISettingsPage::BuildConfig()
{
	using namespace PersonalUISettingsPageData;
	// One scroll box as on Character, the footer on the bottom line. Two columns (settings_rects.json at 15 px text, 2026-11-29: the
	// columns follow their text): left 378.14 css px from 10, right 403.86 from 412.14 at the card's size; a row 12 in from its column at
	// each side. A slider row 47, a select or field row 32, a check row 21, 10 between rows, 20 between groups, a heading 20 and 10 under it.
	const float BoxW = Area.Width(), BoxH = ConfigBoxHeightCss();
	const float ContentW = BoxW - 14.f;
	const float ColX[2] = {10.f, 10.f + 378.14f + 24.f};
	const float ColW[2] = {378.14f, ContentW - ColX[1] - 10.f};
	float ColY[2] = {12.f, 12.f};
	bool bFirst[2] = {true, true};
	TSharedRef<SPersonalUIPxCanvas> Content = SNew(SPersonalUIPxCanvas);
	// The groups User Interface Options and Shortcut Menu Options are on Game Play: whatever followed them closes up.
	BuildConfigRows(&Content.Get(), ColX, ColW, ColY, bFirst, false);
	ContentCss = FMath::Max(ColY[0], ColY[1]) + 2.f;
	Content->SetSizePx(FIntPoint(SpCss(ContentW, Step), SpCss(ContentCss, Step)));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(int32(BoxW)).HeightCss(int32(BoxH)).StepCss(31)[Content];
	Place(TEXT("scroll box"), ScrollBox.ToSharedRef(), RectCss(Area.Left(), Area.Top(), BoxW, BoxH));
	AddFooter(Area.Right());
}
