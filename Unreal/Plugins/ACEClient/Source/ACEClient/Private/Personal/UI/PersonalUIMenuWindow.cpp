#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUICharacterSummary.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUICommunity.h"
#include "Personal/UI/PersonalUICommunityPage.h"
#include "Personal/UI/PersonalUIQuests.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUISpellsPage.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

using PersonalUISizes::ESize;
using PersonalUIScale::Units;

SPersonalUIMenuWindow::~SPersonalUIMenuWindow()
{
	PersonalUIScale::OnChanged().Remove(ScaleChanged);
}

void SPersonalUIMenuWindow::Construct(const FArguments& InArgs)
{
	Id = InArgs._Id;
	TestLabel = InArgs._TestLabel;
	SetVisibility(EVisibility::SelfHitTestInvisible);
	Build();
	ScaleChanged = PersonalUIScale::OnChanged().AddSP(this, &SPersonalUIMenuWindow::Build);
}

float SPersonalUIMenuWindow::BandAlpha()
{
	// Settings fixes: Main Window Opacity holds for the band behind the section and page tab rows too.
	return PersonalUIInterfaceLook::Alpha(PersonalUIInterfaceLook::EOpacity::MainWindow);
}

bool SPersonalUIMenuWindow::AreRowsShown() const
{
	return PersonalUIWindows::Desk().IsChromeShown(Id);
}

TArray<FString> SPersonalUIMenuWindow::Labels(TConstArrayView<const TCHAR*> Names) const
{
	TArray<FString> Out;
	for (const TCHAR* Name : Names)
	{
		Out.Add(TestLabel.IsEmpty() ? FString(Name) : TestLabel);
	}
	return Out;
}

void SPersonalUIMenuWindow::Build()
{
	// Settings scroll: a new scale builds the window and its page again; Config, Character and Keybinds open where they were.
	const FPersonalUISettingsPlaceScope SettingsPlace(Id);
	Step = PersonalUIScale::Step();
	const int32 Section = FMath::Max(0, PersonalUIMenu::SectionOf(Id));
	TArray<const TCHAR*> SectionNames;
	for (const PersonalUIMenu::FSection& Each : PersonalUIMenu::Sections())
	{
		SectionNames.Add(Each.Name);
	}
	const FString WindowId = Id;

	// The section row: the tabs on black with the row's line, Pin and Close at its right end, centered between the row's top and
	// its line (.ac-tabs--sections .ac-tabs__end: 7 css px from the right, plus the row's 2).
	const int32 Button = PersonalUISizes::Px(ESize::WindowButton, Step);
	const int32 Gap = PersonalUISizes::Px(ESize::Space2, Step);
	const int32 RowH = PersonalUIMenu::SectionRowPx(Step);
	const int32 ButtonTop = PersonalUIMenu::ClosePx(PersonalUISizes::CssPx(PersonalUIMenu::InsideWidthCss, Step), Step).Min.Y;
	const int32 ButtonRight = PersonalUISizes::CssPx(PersonalUIMenu::CloseRightCss, Step);
	auto PinOn = TAttribute<bool>::CreateLambda([WindowId] { return PersonalUIMenu::IsPinned(WindowId); });
	auto OnPin = FSimpleDelegate::CreateLambda([WindowId] { PersonalUIMenu::SetPinned(WindowId, !PersonalUIMenu::IsPinned(WindowId)); });
	auto OnClose = FSimpleDelegate::CreateLambda([WindowId] { PersonalUIMenu::Close(WindowId, TEXT("close")); });
	SectionRow = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SAssignNew(SectionTabs, SPersonalUITabs)
			.bSection(true)
			.Tabs(Labels(SectionNames))
			.Selected(Section)
			.WidthCss(int32(PersonalUIMenu::InsideWidthCss))
			.GroundAlpha_Static(&SPersonalUIMenuWindow::BandAlpha)
			.OnTabClicked(FOnPersonalUIIndex::CreateLambda([WindowId](int32 Index)
			{
				PersonalUIMenu::OnSectionTab(WindowId, Index, PersonalUIMenu::IsShiftDown());
			}))
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0.f, Units(ButtonTop), Units(ButtonRight), 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SAssignNew(PinButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Pin).bOn(PinOn).OnClicked(OnPin)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(Units(Gap), 0.f, 0.f, 0.f)
			[
				SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close).OnClicked(OnClose)
			]
		];

	const TSharedRef<SBox> PageHolder = SAssignNew(PageBox, SBox);
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			// Pinned (and Quick-show not held): hidden, its room kept, so the page does not move. Pin and Close are only here,
			// never over the page.
			SNew(SVerticalBox)
			.Visibility_Lambda([this] { return AreRowsShown() ? EVisibility::SelfHitTestInvisible : EVisibility::Hidden; })
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).HeightOverride(Units(RowH))[SectionRow.ToSharedRef()]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(PageRowBox, SBox)
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			PersonalUIHit::Blocker(PageHolder)
		]
	];
	BuiltSection = Section;
	BuiltPageSection = INDEX_NONE;
	BuiltPage = INDEX_NONE;
	// The page is made again in the new page box (stage D2 check): Backpack has no pages, so its page index is INDEX_NONE as well,
	// and without this a build after a scale change kept the old page out of the window, which then showed an empty page.
	Page.Reset();
	Refresh();
}

void SPersonalUIMenuWindow::BuildPageRow()
{
	const int32 Section = FMath::Max(0, PersonalUIMenu::SectionOf(Id));
	const PersonalUIMenu::FSection& Spec = PersonalUIMenu::Sections()[Section];
	BuiltPageSection = Section;
	PageTabs.Reset();
	if (Spec.Pages.Num() == 0)
	{
		PageRowBox->SetContent(SNullWidget::NullWidget);
		PageRowBox->SetHeightOverride(0.f);
		return;
	}
	const FString WindowId = Id;
	PageRowBox->SetHeightOverride(Units(PersonalUIMenu::PageRowPx(Step)));
	PageRowBox->SetContent(
		SAssignNew(PageTabs, SPersonalUITabs)
		.Tabs(Labels(Spec.Pages))
		.Selected(FMath::Max(0, PersonalUIMenu::PageOf(Id)))
		.WidthCss(int32(PersonalUIMenu::InsideWidthCss))
		.GroundAlpha_Static(&SPersonalUIMenuWindow::BandAlpha)
		.OnTabClicked(FOnPersonalUIIndex::CreateLambda([WindowId](int32 Index)
		{
			PersonalUIMenu::OnPageTab(WindowId, Index, PersonalUIMenu::IsShiftDown());
		})));
}

void SPersonalUIMenuWindow::Refresh()
{
	if (!SectionTabs || !PageRowBox || !PageBox)
	{
		return;
	}
	const int32 Section = FMath::Max(0, PersonalUIMenu::SectionOf(Id));
	const int32 PageIndex = PersonalUIMenu::PageOf(Id);
	SectionTabs->SetSelected(Section);
	if (BuiltPageSection != Section)
	{
		BuildPageRow();
	}
	if (PageTabs && PageIndex != INDEX_NONE)
	{
		PageTabs->SetSelected(PageIndex);
	}
	if (BuiltSection != Section || BuiltPage != PageIndex || !Page)
	{
		// The page at the page's whole size: the Backpack page (stage D2); the other sections are empty until their stage.
		const FName PageTag(*FString::Printf(TEXT("PersonalUIMenuPage.%s.%s"), *PersonalUIMenu::SectionName(Section), *PersonalUIMenu::PageName(Section, PageIndex)));
		if (Section == 0 && !PersonalUIBackpack::AreEmptyPagesForTests())
		{
			Page = SNew(SBox).Tag(PageTag)[PersonalUIBackpack::MakePage()];
		}
		else if (Section == PersonalUIMenu::FindSection(TEXT("Character")) && PageIndex >= PersonalUICharacterSummary::CantripsPage && !PersonalUIBackpack::AreEmptyPagesForTests())
		{
			// Plan 43: Cantrips and Luminance.
			Page = SNew(SBox).Tag(PageTag)[PersonalUICharacterSummary::MakePage(Id, PageIndex)];
		}
		else if (Section == PersonalUIMenu::FindSection(TEXT("Character")) && PageIndex != INDEX_NONE && !PersonalUIBackpack::AreEmptyPagesForTests())
		{
			// Stage E1: the Character section's four pages.
			Page = SNew(SBox).Tag(PageTag)[PersonalUICharacter::MakePage(Id, EPersonalUICharacterPage(PageIndex))];
		}
		else if (Section == PersonalUIMenu::FindSection(TEXT("Spells")) && PageIndex != INDEX_NONE && !PersonalUIBackpack::AreEmptyPagesForTests())
		{
			// Stage E2: the Spells section's two pages.
			Page = SNew(SBox).Tag(PageTag)[PersonalUISpells::MakePage(Id, EPersonalUISpellsPage(PageIndex))];
		}
		else if (Section == PersonalUIMenu::FindSection(TEXT("Quests")) && PageIndex != INDEX_NONE && !PersonalUIBackpack::AreEmptyPagesForTests())
		{
			// Stage E3: the Quests section's three pages.
			Page = SNew(SBox).Tag(PageTag)[PersonalUIQuests::MakePage(Id, EPersonalUIQuestsPage(PageIndex))];
		}
		else if (Section == PersonalUIMenu::FindSection(TEXT("Community")) && PageIndex != INDEX_NONE && !PersonalUIBackpack::AreEmptyPagesForTests())
		{
			// Stage E4: the Community section's four pages.
			Page = SNew(SBox).Tag(PageTag)[PersonalUICommunity::MakePage(Id, EPersonalUICommunityPage(PageIndex))];
		}
		else if (Section == PersonalUIMenu::FindSection(TEXT("Settings")) && PageIndex != INDEX_NONE && !PersonalUIBackpack::AreEmptyPagesForTests())
		{
			// Stage E5: the Settings section's pages (run 2: Keybinds too).
			Page = SNew(SBox).Tag(PageTag)[PersonalUISettings::MakePage(Id, EPersonalUISettingsPage(PageIndex))];
		}
		else if (Section == PersonalUIMenu::FindSection(TEXT("World")) && PageIndex != INDEX_NONE && !PersonalUIBackpack::AreEmptyPagesForTests())
		{
			// Map build 2: the World section's Map and Atlas pages (House stays empty).
			Page = SNew(SBox).Tag(PageTag)[PersonalUIWorld::MakePage(Id, EPersonalUIWorldPage(PageIndex))];
		}
		else
		{
			Page = SNew(SBox).Tag(PageTag);
		}
		PageBox->SetContent(Page.ToSharedRef());
		BuiltSection = Section;
		BuiltPage = PageIndex;
	}
	Invalidate(EInvalidateWidgetReason::Layout);
}
