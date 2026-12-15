// New interface, Autopack: the Autopack window (PersonalUIAutopackWindow.h).
#include "Personal/UI/PersonalUIAutopackWindow.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "ACEClientSubsystem.h"
#include "ACEOpcodes.h"
#include "Framework/Application/SlateApplication.h"
#include "Async/Async.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIAutopackImport.h"
#include "Personal/UI/PersonalUIAutopackRun.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUITableHead.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <shobjidl.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

namespace PersonalUIAutopackWindowData
{
	using namespace PersonalUIAutopackWindow;
	using namespace PersonalUIAutopack;

	/**
	 * The layout in css px from the inside's top left (the mock-ups, 882 by 700 outside at 100% since plan 57): the content lines 16 inside the body
	 * (the body starts under the tab row), the left and right columns at 16 and 858, the top line at 52, the bottom line at 676.
	 */
	inline constexpr float Left = 16.f;
	inline constexpr float Right = InsideWidthCss - 16.f;
	inline constexpr float Width = Right - Left;
	inline constexpr float Top = TabRowCss + 16.f;
	inline constexpr float Bottom = InsideHeightCss - 16.f;
	inline constexpr float RowCss = 32.f;
	inline constexpr int32 RowsShown = 7;
	inline constexpr float ButtonH = 32.f;
	inline constexpr float ButtonGap = 10.f;
	/** The table: the head row, seven rows (plan 57), the box's two lines. */
	inline constexpr float TableY = Top;
	inline float TableH() { return PersonalUITableHead::HeightCss() + RowsShown * RowCss + 2.f; }
	inline constexpr float ButtonsY = 321.f;
	inline constexpr float HeadingY = 369.f;
	inline constexpr float NameRowY = 403.f;
	inline constexpr float NameW = 400.f;
	inline constexpr float PackW = 150.f;
	inline constexpr float PackLabelGap = 12.f;
	inline constexpr float CondY = 443.f;
	inline constexpr float BottomRowY = Bottom - ButtonH;
	inline constexpr float CondH = BottomRowY - 8.f - CondY;
	/** A condition line, from the box's inside left: field, test, value, Remove; 10 from the right edge. */
	inline constexpr float LineX = 7.f;
	inline constexpr float FieldW = 168.f;
	inline constexpr float TestX = 185.f;
	inline constexpr float TestW = 130.f;
	inline constexpr float ValueX = 323.f;
	inline constexpr float RemoveW = 94.f;
	inline constexpr float RemoveRight = 9.f;
	inline constexpr float LineFirst = 6.f;
	inline constexpr float LineGap = 8.f;
	inline constexpr float CheckX = ValueX + 8.f;
	inline constexpr float CheckPitchX = 136.f;
	inline constexpr float CheckPitchY = 26.f;
	inline constexpr float CheckTop = 5.f;
	inline constexpr int32 CheckColumns = 3;
	/** The table's columns from its left: the box, #, Rule, Matches, Backpack (its right end the table's). */
	inline constexpr float CheckColX = 10.f;
	// Long check fixes (plan 46): # fits three digits (the widest, 900, is 28 css px in the body text; 32 of room and the cells' 8 at each
	// side), so a number is never cut; the Rule column starts that much later.
	inline constexpr float NumL = 36.f, NumR = 36.f + 32.f + 16.f, RuleL = NumR + 8.f, RuleR = 262.f, MatchL = 262.f, MatchR = 720.f, PackL = 720.f;
	inline constexpr float CellPad = 8.f;
	/** The window's Close in the tab row, as Find Target's. */

	struct FWindowState
	{
		TSharedPtr<SPersonalUIAutopackWindow> Content;
		bool bClosingOwn = false;
		TOptional<FString> PickerAnswer;
		/** Plan 46: Clear All's question, for the tests. */
		TOptional<bool> QuestionAnswer;
		FString LastQuestion;
		/** The Clear All question while it is shown (the open mark: plan 46 after section 74). */
		TWeakPtr<SPersonalUIConfirm> Question;
		bool bPickerOpen = false;
		FString LastImport;
	};

	FWindowState& WindowState()
	{
		static FWindowState S;
		return S;
	}

	/** The options' green (rgb(121, 210, 121)), as Find Target's distances. */
	FLinearColor ValueGreen()
	{
		return FLinearColor::FromSRGBColor(FColor(121, 210, 121));
	}

	TSharedRef<SWidget> TextAt(TAttribute<FText> Text, const PersonalUIFonts::FSpec& Spec, TAttribute<FSlateColor> Color, int32 BoxH, int32 Step, EHorizontalAlignment Align = HAlign_Left)
	{
		const FSlateFontInfo Font = PersonalUIFonts::Font(Spec);
		const int32 TopPx = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(TopPx), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(Color).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			];
	}

	TArray<FString> FieldNames()
	{
		TArray<FString> Out;
		for (int32 I = 0; I < NumFields; ++I)
		{
			Out.Add(FieldName(EField(I)));
		}
		return Out;
	}

	TArray<FString> TestNames(EField Field)
	{
		TArray<FString> Out;
		for (const ETest T : TestsOf(Field))
		{
			Out.Add(TestName(T));
		}
		return Out;
	}

	TArray<FString> PackNames()
	{
		TArray<FString> Out;
		for (int32 P = 0; P < NumPacks; ++P)
		{
			Out.Add(PackName(P));
		}
		return Out;
	}

	TArray<FString> ClassNames()
	{
		TArray<FString> Out;
		for (const int32 C : ClassNumbers())
		{
			Out.Add(ClassName(C));
		}
		return Out;
	}

	TArray<FString> MaterialNames()
	{
		TArray<FString> Out;
		for (int32 M = 1; M <= NumMaterials; ++M)
		{
			Out.Add(MaterialName(M));
		}
		return Out;
	}

	bool UsesChecks(EField Field)
	{
		return Field == EField::Coverage || Field == EField::EquipSlot;
	}

	/** A line's height: one control, or its check boxes' rows. */
	float LineHeight(const FCondition& C)
	{
		if (!UsesChecks(C.Field))
		{
			return 32.f;
		}
		const int32 Count = C.Field == EField::Coverage ? NumBodyParts : NumEquipSlots;
		const int32 RowsOfChecks = (Count + CheckColumns - 1) / CheckColumns;
		return FMath::Max(32.f, CheckTop + RowsOfChecks * CheckPitchY + 1.f);
	}

	void Chat(const FString& Text)
	{
		Log(FString::Printf(TEXT("chat line: '%s'"), *Text));
		if (UACEClientSubsystem* Client = PersonalUITargetBar::Client())
		{
			Client->ReceiveChatMessage(Text, FString(), ACEChatMessageType::System);
		}
	}

	/** The item selected in the client when it is one of the character's items in a pack, and that pack's number. */
	bool SelectedPackItem(int32& OutGuid, int32& OutPack)
	{
		const auto& E = PersonalUIBackpack::Env();
		const int32 Guid = E.SelectedObject ? E.SelectedObject() : 0;
		const FPersonalUIBackpackSnapshot& S = PersonalUIBackpack::Current();
		const PersonalUIBackpack::FItemPlace Place = Guid != 0 ? PersonalUIBackpack::FindItem(S, Guid) : PersonalUIBackpack::FItemPlace();
		if (!Place.IsValid() || Place.IsWorn() || S.FindPack(Guid))
		{
			return false;
		}
		OutPack = PersonalUIAutopack::PackNumber(S, Place.Pack);
		OutGuid = Guid;
		return OutPack != INDEX_NONE;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

FIntRect SPersonalUIAutopackWindow::RectCss(float X, float Y, float W, float H) const
{
	return FIntRect(PersonalUISizes::CssPx(X, Step), PersonalUISizes::CssPx(Y, Step), PersonalUISizes::CssPx(X + W, Step), PersonalUISizes::CssPx(Y + H, Step));
}

FIntRect SPersonalUIAutopackWindow::BoxRectPx(float Y, float H) const
{
	// The list box draws its gold line one thin line outside its rectangle: inset by it, so the line lies on the content lines.
	using namespace PersonalUIAutopackWindowData;
	const int32 L = PersonalUITableHead::LinePx(Step);
	const FIntRect R = RectCss(Left, Y, Width, H);
	return FIntRect(R.Min.X + L, R.Min.Y + L, R.Max.X - L, R.Max.Y - L);
}

void SPersonalUIAutopackWindow::Place(const TSharedPtr<SPersonalUIPxCanvas>& On, const FString& Name, const TSharedRef<SWidget>& Widget, const FIntRect& R)
{
	On->Add(Widget, R);
	Placed.Add(Name, R);
	Pieces.Add(Name, Widget);
}

TSharedRef<SPersonalUIButton> SPersonalUIAutopackWindow::AddButton(const FString& Text, float X, float Y, float W, TFunction<bool()> Enabled, TFunction<void()> Do)
{
	const FIntRect R = RectCss(X, Y, W, PersonalUIAutopackWindowData::ButtonH);
	TSharedRef<SPersonalUIButton> B = SNew(SPersonalUIButton).Text(FText::FromString(Text)).FixedWidthPx(R.Width())
		.IsEnabled_Lambda([Enabled] { return !Enabled || Enabled(); })
		.OnClicked(FSimpleDelegate::CreateLambda([Do] { Do(); }));
	Buttons.Add(Text, B);
	Place(Body, TEXT("button ") + Text, B, FIntRect(R.Min, FIntPoint(R.Max.X, R.Min.Y + PersonalUISizes::Px(PersonalUISizes::ESize::ButtonHeight, Step))));
	return B;
}

void SPersonalUIAutopackWindow::Construct(const FArguments& InArgs)
{
	// The rule it opens on: the last one selected, else the first.
	const int32 Last = PersonalUIAutopack::SelectedRule();
	Selected = PersonalUIAutopack::Rules().IsValidIndex(Last) ? Last : (PersonalUIAutopack::Rules().Num() > 0 ? 0 : INDEX_NONE);
	PersonalUIAutopack::SetSelectedRule(Selected);
	Build();
	ScaleChanged = PersonalUIScale::OnChanged().AddLambda([Weak = TWeakPtr<SPersonalUIAutopackWindow>(SharedThis(this))]
	{
		if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin())
		{
			W->Build();
		}
	});
}

SPersonalUIAutopackWindow::~SPersonalUIAutopackWindow()
{
	PersonalUIScale::OnChanged().Remove(ScaleChanged);
}

void SPersonalUIAutopackWindow::Build()
{
	using namespace PersonalUIAutopackWindowData;
	++BuildCount;
	Step = PersonalUIScale::Step();
	Placed.Reset();
	Pieces.Reset();
	Buttons.Reset();
	Rows.Reset();
	for (FLinePieces& L : Lines)
	{
		L = FLinePieces();
	}
	SerialShown = -1;
	SelectedShown = -2;
	bTipOpen = false;
	OpenTipText.Reset();
	const FIntPoint SizePx(PersonalUISizes::CssPx(InsideWidthCss, Step), PersonalUISizes::CssPx(InsideHeightCss, Step));
	SAssignNew(Body, SPersonalUIPxCanvas);
	Body->SetSizePx(SizePx);
	const TWeakPtr<SPersonalUIAutopackWindow> Weak = SharedThis(this);
	const PersonalUIFonts::FSpec BodySpec = PersonalUIFonts::Body();

	// The tab row (Find Target's, as built), the window's head, and Close at its right.
	SAssignNew(TabRow, SPersonalUITabs).bSection(true).Tabs({TabName}).Selected(0).TopCss(PersonalUIMenu::TitleTabsTopCss).WidthPx(SizePx.X);
	Place(Body, TEXT("tabs"), TabRow.ToSharedRef(), FIntRect(0, 0, SizePx.X, PersonalUIMenu::SectionRowPx(Step)));
	{
		SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close)
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIAutopackWindow::Close(TEXT("close")); }));
		// Long check fixes (plan 46): the main menu window's place for Close.
		Place(Body, TEXT("close"), CloseButton.ToSharedRef(), PersonalUIMenu::ClosePx(SizePx.X, Step));
	}

	// --- The table: the box with its rows, the head over it (the rows scroll under it) ---
	SAssignNew(TableCanvas, SPersonalUIPxCanvas);
	TableCanvas->SetFollowWidth(true);
	SAssignNew(TableBox, SPersonalUIScrollBox).WidthCss(int32(Width)).HeightCss(FMath::RoundToInt(TableH())).StepCss(int32(RowCss))[TableCanvas.ToSharedRef()];
	{
		const FIntRect R = BoxRectPx(TableY, TableH());
		TableBox->SetViewHeightPx(R.Height());
		Place(Body, TEXT("table"), TableBox.ToSharedRef(), R);
		const float W = Width;
		const FPersonalUITableColumn Columns[] = {{FString(), 0.f, NumL}, {TEXT("#"), NumL, NumR, HAlign_Right}, {TEXT("Rule"), RuleL, RuleR}, {TEXT("Matches"), MatchL, MatchR}, {TEXT("Backpack"), PackL, W}};
		TArray<TSharedPtr<SWidget>> HeadTexts;
		const int32 HeadH = PersonalUISizes::CssPx(PersonalUITableHead::HeightCss(), Step);
		const FIntRect HeadRect(R.Min.X, R.Min.Y, R.Max.X, R.Min.Y + HeadH);
		TSharedRef<SWidget> Head = PersonalUITableHead::Make(Columns, HeadRect.Width(), true, Step, HeadTexts);
		TableHead = Head;
		bTableBarShown = false;
		Body->AddOnTop(Head, HeadRect);
		Placed.Add(TEXT("table head"), HeadRect);
		Pieces.Add(TEXT("table head"), Head);
	}

	// --- The buttons under the table, Import at the right end ---
	{
		float X = Left;
		const auto Next = [&X](float W) { const float At = X; X += W + ButtonGap; return At; };
		AddButton(TEXT("New Rule"), Next(112.f), ButtonsY, 112.f, [Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->CanNewRule(); },
			[Weak] { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->NewRule(TEXT("New Rule")); });
		AddButton(TEXT("Delete Rule"), Next(118.f), ButtonsY, 118.f, [Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->CanDeleteRule(); },
			[Weak] { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->DeleteRule(TEXT("Delete Rule")); });
		AddButton(TEXT("Add Selected Item"), Next(168.f), ButtonsY, 168.f, [Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->CanAddSelectedItem(); },
			[Weak] { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->AddSelectedItem(TEXT("Add Selected Item")); });
		AddButton(TEXT("Move Up"), Next(102.f), ButtonsY, 102.f, [Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->CanMoveUp(); },
			[Weak] { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->MoveRule(-1, TEXT("Move Up")); });
		AddButton(TEXT("Move Down"), Next(118.f), ButtonsY, 118.f, [Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->CanMoveDown(); },
			[Weak] { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->MoveRule(1, TEXT("Move Down")); });
		AddButton(TEXT("Import"), Right - 100.f, ButtonsY, 100.f, [Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->CanImport(); },
			[] { PersonalUIAutopackWindow::Import(TEXT("Import")); });
	}

	// --- The editor: Rule, the name, Backpack ---
	SAssignNew(RuleHeading, SPersonalUIHeading).Text(FText::FromString(TEXT("Rule"))).WidthCss(int32(Width));
	Place(Body, TEXT("heading Rule"), RuleHeading.ToSharedRef(), RectCss(Left, HeadingY, Width, 20.f));
	SAssignNew(NameInput, SPersonalUITextInput).WidthCss(int32(NameW)).MaxLength(64)
		.IsEnabled_Lambda([Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->SelectedRule() != nullptr; })
		.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak](const FText& T, ETextCommit::Type)
		{
			if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin())
			{
				W->SetRuleName(T.ToString(), TEXT("name"));
			}
		}));
	Place(Body, TEXT("input Name"), NameInput.ToSharedRef(), RectCss(Left, NameRowY, NameW, 32.f));
	{
		const float LabelR = Right - PackW - PackLabelGap;
		const FIntRect R = RectCss(LabelR - 150.f, NameRowY, 150.f, 32.f);
		Place(Body, TEXT("label Backpack"), TextAt(FText::FromString(TEXT("Backpack")), BodySpec, FSlateColor(PersonalUIText::Ink()), R.Height(), Step, HAlign_Right), R);
	}
	SAssignNew(PackSelect, SPersonalUISelect).WidthCss(int32(PackW)).Options(PackNames()).Selected(0).MaxRows(NumPacks)
		.IsEnabled_Lambda([Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->SelectedRule() != nullptr; })
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([Weak](int32 Index) { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->SetRulePack(Index, TEXT("list box")); }));
	Place(Body, TEXT("select Backpack"), PackSelect.ToSharedRef(), RectCss(Right - PackW, NameRowY, PackW, 32.f));

	// --- The conditions box: eight lines made once, laid out for the selected rule ---
	SAssignNew(CondCanvas, SPersonalUIPxCanvas);
	SAssignNew(CondBox, SPersonalUIScrollBox).WidthCss(int32(Width)).HeightCss(int32(CondH)).StepCss(40)[CondCanvas.ToSharedRef()];
	{
		const FIntRect R = BoxRectPx(CondY, CondH);
		CondBox->SetViewHeightPx(R.Height());
		Place(Body, TEXT("conditions"), CondBox.ToSharedRef(), R);
	}
	for (int32 L = 0; L < MaxConditions; ++L)
	{
		BuildLine(L);
	}

	// --- The bottom row: Add Condition at the left, Autopack at the right ---
	AddButton(TEXT("Add Condition"), Left, BottomRowY, 148.f, [Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->CanAddCondition(); },
		[Weak] { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->AddCondition(TEXT("Add Condition")); });
	AddButton(TEXT("Autopack"), Right - 118.f, BottomRowY, 118.f, [Weak] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->CanRun(); },
		[] { PersonalUIAutopackRun::Start(TEXT("Autopack button")); });
	// Long check fixes (plan 46, Autopack_ClearAll_Sheet): Clear All, the same red button, 12 css px to Autopack's left.
	AddButton(TEXT("Clear All"), Right - 118.f - 12.f - 118.f, BottomRowY, 118.f, [] { return PersonalUIAutopackWindow::CanClearAll(); },
		[] { PersonalUIAutopackWindow::AskClearAll(TEXT("Clear All")); });

	// The popup anchor for the Matches tooltip, over the whole body.
	SAssignNew(Anchor, SPersonalUIPopupAnchor);
	Body->AddOnTop(Anchor.ToSharedRef(), FIntRect(FIntPoint::ZeroValue, SizePx));

	Refresh();
	const int32 RowPx = PersonalUISizes::CssPx(TabRowCss, Step);
	const int32 LinePx = RowPx - PersonalUISizes::Px(PersonalUISizes::ESize::TabLine, Step);
	ChildSlot
	[
		// No title bar: the tab row is the window's head (as Find Target's).
		SAssignNew(Window, SPersonalUIWindow)
		.bFullFrame(false)
		.InsideWidthPx(SizePx.X)
		.BodyTopPx(RowPx)
		.BandLinesPx(TArray<int32>{LinePx})
		[
			Body.ToSharedRef()
		]
	];
}

void SPersonalUIAutopackWindow::BuildLine(int32 L)
{
	using namespace PersonalUIAutopackWindowData;
	FLinePieces& P = Lines[L];
	const TWeakPtr<SPersonalUIAutopackWindow> Weak = SharedThis(this);
	const FIntRect None(0, 0, 1, 1);
	SAssignNew(P.Field, SPersonalUISelect).WidthCss(int32(FieldW)).Options(FieldNames()).Selected(0).MaxRows(NumFields)
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([Weak, L](int32 Index) { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->SetLineField(L, EField(FMath::Clamp(Index, 0, NumFields - 1)), TEXT("list box")); }));
	SAssignNew(P.Test, SPersonalUISelect).WidthCss(int32(TestW)).Options(TestNames(EField::Name)).Selected(0).MaxRows(2)
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([Weak, L](int32 Index) { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->SetLineTest(L, Index, TEXT("list box")); }));
	SAssignNew(P.Text, SPersonalUITextInput).WidthCss(300).MaxLength(512)
		.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak, L](const FText& T, ETextCommit::Type) { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->SetLineText(L, T.ToString(), TEXT("input")); }));
	SAssignNew(P.Class, SPersonalUISelect).WidthCss(300).Options(ClassNames()).Selected(0).MaxRows(12)
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([Weak, L](int32 Index) { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->SetLineChoice(L, Index, TEXT("list box")); }));
	SAssignNew(P.Material, SPersonalUISelect).WidthCss(300).Options(MaterialNames()).Selected(0).MaxRows(12)
		.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([Weak, L](int32 Index) { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->SetLineChoice(L, Index, TEXT("list box")); }));
	SAssignNew(P.Number, SPersonalUITextInput).WidthCss(300).MaxLength(10)
		.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak, L](const FText& T, ETextCommit::Type)
		{
			const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin();
			const FString S = T.ToString().TrimStartAndEnd();
			if (W && !S.IsEmpty() && S.IsNumeric())
			{
				W->SetLineNumber(L, FCString::Atoi(*S), TEXT("input"));
			}
			if (W)
			{
				// The number kept shows again (a text that is not a number is dropped).
				W->SerialShown = -1;
			}
		}));
	SAssignNew(P.Remove, SPersonalUIButton).Text(FText::FromString(TEXT("Remove"))).FixedWidthPx(PersonalUISizes::CssPx(RemoveW, Step))
		.OnClicked(FSimpleDelegate::CreateLambda([Weak, L] { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->RemoveCondition(L, TEXT("Remove")); }));
	const auto Bits = [](int32 Line)
	{
		const TArray<FRule>& Rs = PersonalUIAutopack::Rules();
		const int32 S = PersonalUIAutopack::SelectedRule();
		return Rs.IsValidIndex(S) && Rs[S].Conditions.IsValidIndex(Line) ? Rs[S].Conditions[Line].Bits : 0u;
	};
	for (int32 B = 0; B < NumBodyParts; ++B)
	{
		P.PartChecks.Add(SNew(SPersonalUICheck).Text(FText::FromString(BodyPartName(B)))
			.bChecked_Lambda([Bits, L, B] { return (Bits(L) & (1u << B)) != 0; })
			.OnChanged(FOnPersonalUIBool::CreateLambda([Weak, L, B](bool bOn) { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->SetLineBit(L, B, bOn, TEXT("check box")); })));
	}
	for (int32 B = 0; B < NumEquipSlots; ++B)
	{
		P.SlotChecks.Add(SNew(SPersonalUICheck).Text(FText::FromString(EquipSlotName(B)))
			.bChecked_Lambda([Bits, L, B] { return (Bits(L) & (1u << B)) != 0; })
			.OnChanged(FOnPersonalUIBool::CreateLambda([Weak, L, B](bool bOn) { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->SetLineBit(L, B, bOn, TEXT("check box")); })));
	}
	TArray<TSharedPtr<SWidget>> All = {P.Field, P.Test, P.Text, P.Class, P.Material, P.Number, P.Remove};
	for (const TSharedPtr<SPersonalUICheck>& C : P.PartChecks) All.Add(C);
	for (const TSharedPtr<SPersonalUICheck>& C : P.SlotChecks) All.Add(C);
	for (const TSharedPtr<SWidget>& W : All)
	{
		W->SetVisibility(EVisibility::Collapsed);
		CondCanvas->Add(W.ToSharedRef(), None);
	}
}

void SPersonalUIAutopackWindow::EnsureRows(int32 Count)
{
	using namespace PersonalUIAutopackWindowData;
	const TWeakPtr<SPersonalUIAutopackWindow> Weak = SharedThis(this);
	const int32 RowPx = PersonalUISizes::CssPx(RowCss, Step);
	const int32 HeadPx = PersonalUISizes::CssPx(PersonalUITableHead::HeightCss(), Step);
	const int32 ViewW = BoxRectPx(TableY, TableH()).Width();
	const int32 Box = PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step);
	const PersonalUIFonts::FSpec BodySpec = PersonalUIFonts::Body();
	while (Rows.Num() < Count)
	{
		const int32 I = Rows.Num();
		FRowPieces P;
		const int32 RowTop = HeadPx + RowPx * I;
		SAssignNew(P.Row, SPersonalUIListRow)
			.bSelected_Lambda([Weak, I] { const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin(); return W && W->GetSelected() == I; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, I] { if (const TSharedPtr<SPersonalUIAutopackWindow> W = Weak.Pin()) W->SelectRule(I, TEXT("click")); }));
		TableCanvas->Add(P.Row.ToSharedRef(), FIntRect(0, RowTop, ViewW, RowTop + RowPx));
		SAssignNew(P.Check, SPersonalUICheck)
			.bChecked_Lambda([I] { const TArray<FRule>& L = PersonalUIAutopack::Rules(); return L.IsValidIndex(I) && L[I].bOn; })
			.OnChanged(FOnPersonalUIBool::CreateLambda([I](bool bOn) { PersonalUIAutopack::SetRuleOn(I, bOn, TEXT("check box")); }));
		// Centered on the row's content box, as the Watch List's boxes (below its 1.75 css px top padding).
		const int32 BoxTop = RowTop + PersonalUISizes::CssPx(1.75f, Step) + (RowPx - PersonalUISizes::CssPx(1.75f, Step) - Box) / 2;
		const int32 BoxX = PersonalUISizes::CssPx(CheckColX, Step);
		TableCanvas->AddOnTop(P.Check.ToSharedRef(), FIntRect(BoxX, BoxTop, BoxX + Box, BoxTop + Box));
		const auto Cell = [&](int32 Column, float L, float R, TArray<FText> SPersonalUIAutopackWindow::*Texts, TAttribute<FSlateColor> Color, EHorizontalAlignment Align)
		{
			TSharedRef<SWidget> W = TextAt(TAttribute<FText>::CreateLambda([Weak, I, Texts]
			{
				const TSharedPtr<SPersonalUIAutopackWindow> Win = Weak.Pin();
				return Win && ((*Win).*Texts).IsValidIndex(I) ? ((*Win).*Texts)[I] : FText::GetEmpty();
			}), BodySpec, Color, RowPx, Step, Align);
			P.Cells[Column] = W;
			const int32 X0 = PersonalUISizes::CssPx(L + CellPad, Step);
			const int32 X1 = R < 0.f ? ViewW - PersonalUISizes::CssPx(CellPad, Step) : PersonalUISizes::CssPx(R - CellPad, Step);
			TableCanvas->AddOnTop(W, FIntRect(X0, RowTop, X1, RowTop + RowPx));
		};
		Cell(0, NumL, NumR, &SPersonalUIAutopackWindow::RowNumber, FSlateColor(PersonalUIText::InkMuted()), HAlign_Right);
		Cell(1, RuleL, RuleR, &SPersonalUIAutopackWindow::RowName, TAttribute<FSlateColor>::CreateLambda([I]
		{
			// A rule that is off is written in the disabled ink.
			const TArray<FRule>& L = PersonalUIAutopack::Rules();
			return FSlateColor(L.IsValidIndex(I) && !L[I].bOn ? PersonalUIText::InkDisabled() : PersonalUIText::Ink());
		}), HAlign_Left);
		Cell(2, MatchL, MatchR, &SPersonalUIAutopackWindow::RowMatches, FSlateColor(PersonalUIText::InkMuted()), HAlign_Left);
		Cell(3, PackL, -1.f, &SPersonalUIAutopackWindow::RowPack, FSlateColor(ValueGreen()), HAlign_Left);
		Rows.Add(P);
		++RowsMadeCount;
	}
}

const PersonalUIAutopack::FRule* SPersonalUIAutopackWindow::SelectedRule() const
{
	const TArray<PersonalUIAutopack::FRule>& L = PersonalUIAutopack::Rules();
	return L.IsValidIndex(Selected) ? &L[Selected] : nullptr;
}

void SPersonalUIAutopackWindow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Two numbers compared on a frame with no change.
	if (PersonalUIAutopack::Serial() != SerialShown || Selected != SelectedShown)
	{
		Refresh();
	}
	TickTip(FPlatformTime::Seconds());
}

void SPersonalUIAutopackWindow::Refresh()
{
	const TArray<PersonalUIAutopack::FRule>& L = PersonalUIAutopack::Rules();
	if (!L.IsValidIndex(Selected))
	{
		Selected = L.Num() > 0 ? FMath::Clamp(Selected, 0, L.Num() - 1) : INDEX_NONE;
		PersonalUIAutopack::SetSelectedRule(Selected);
	}
	SerialShown = PersonalUIAutopack::Serial();
	SelectedShown = Selected;
	RefreshRows();
	RefreshEditor();
}

void SPersonalUIAutopackWindow::RefreshRows()
{
	using namespace PersonalUIAutopackWindowData;
	const TArray<FRule>& L = PersonalUIAutopack::Rules();
	EnsureRows(L.Num());
	RowNumber.SetNum(L.Num());
	RowName.SetNum(L.Num());
	RowMatches.SetNum(L.Num());
	RowPack.SetNum(L.Num());
	for (int32 I = 0; I < L.Num(); ++I)
	{
		RowNumber[I] = FText::AsNumber(I + 1);
		RowName[I] = FText::FromString(L[I].Name);
		RowMatches[I] = FText::FromString(MatchesText(L[I]));
		RowPack[I] = FText::FromString(PackName(L[I].Pack));
	}
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const EVisibility V = I < L.Num() ? EVisibility::Visible : EVisibility::Collapsed;
		const EVisibility Text = I < L.Num() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		if (Rows[I].Row->GetVisibility() != V)
		{
			Rows[I].Row->SetVisibility(V);
			Rows[I].Check->SetVisibility(V);
			for (const TSharedPtr<SWidget>& C : Rows[I].Cells)
			{
				C->SetVisibility(Text);
			}
		}
	}
	const int32 RowPx = PersonalUISizes::CssPx(RowCss, Step);
	const int32 HeadPx = PersonalUISizes::CssPx(PersonalUITableHead::HeightCss(), Step);
	const int32 ViewW = BoxRectPx(TableY, TableH()).Width();
	TableCanvas->SetSizePx(FIntPoint(ViewW, HeadPx + RowPx * L.Num()));
	// The head row as wide as the table up to the bar while the bar shows (the rows follow the width by themselves).
	const bool bBar = HeadPx + RowPx * L.Num() > (TableBox ? TableBox->ViewPx() : 0);
	if (bBar != bTableBarShown && TableHead && Placed.Contains(TEXT("table head")))
	{
		bTableBarShown = bBar;
		FIntRect HeadRect = Placed[TEXT("table head")];
		HeadRect.Max.X = BoxRectPx(TableY, TableH()).Max.X - (bBar ? SPersonalUIScrollbar::ThicknessPx() : 0);
		Body->SetRect(TableHead.ToSharedRef(), HeadRect);
	}
	// The selected row in view.
	if (L.IsValidIndex(Selected) && TableBox && TableBox->IsMeasured())
	{
		const float RowTop = float(HeadPx + RowPx * Selected), View = float(TableBox->ViewPx());
		const float Offset = TableBox->GetOffsetPx();
		if (RowTop - float(HeadPx) < Offset)
		{
			TableBox->SetOffsetPx(RowTop - float(HeadPx));
		}
		else if (RowTop + RowPx > Offset + View)
		{
			TableBox->SetOffsetPx(RowTop + RowPx - View);
		}
	}
}

void SPersonalUIAutopackWindow::RefreshEditor()
{
	using namespace PersonalUIAutopackWindowData;
	const FRule* R = SelectedRule();
	const FString Name = R ? R->Name : FString();
	if (NameInput && !NameInput->IsEditing() && NameInput->GetText().ToString() != Name)
	{
		NameInput->SetText(FText::FromString(Name));
	}
	const int32 Pack = R ? R->Pack : 0;
	if (PackSelect && PackSelect->GetSelected() != Pack)
	{
		PackSelect->SetChoices(PackNames(), Pack);
	}
	LayoutLines();
}

void SPersonalUIAutopackWindow::LayoutLines()
{
	using namespace PersonalUIAutopackWindowData;
	const FRule* R = SelectedRule();
	const int32 Count = R ? R->Conditions.Num() : 0;
	// The box's content: the lines one under the other; the bar only when they do not fit (its room then taken from the lines' right).
	float TotalCss = LineFirst;
	for (int32 L = 0; L < Count; ++L)
	{
		TotalCss += LineHeight(R->Conditions[L]) + (L + 1 < Count ? LineGap : 0.f);
	}
	TotalCss += LineFirst;
	const int32 ViewPx = CondBox ? CondBox->ViewPx() : PersonalUISizes::CssPx(CondH, Step);
	const int32 ContentPx = PersonalUISizes::CssPx(TotalCss, Step);
	const int32 InsideW = BoxRectPx(CondY, CondH).Width();
	const int32 ContentW = ContentPx > ViewPx ? InsideW - SPersonalUIScrollbar::ThicknessPx() : InsideW;
	const float ContentWCss = float(ContentW) * 100.f / float(Step);
	const float RemoveX = ContentWCss - RemoveRight - RemoveW;
	const float ValueW = RemoveX - 10.f - ValueX;
	float Y = LineFirst;
	for (int32 L = 0; L < MaxConditions; ++L)
	{
		FLinePieces& P = Lines[L];
		TArray<TSharedPtr<SWidget>> All = {P.Field, P.Test, P.Text, P.Class, P.Material, P.Number, P.Remove};
		for (const TSharedPtr<SPersonalUICheck>& C : P.PartChecks) All.Add(C);
		for (const TSharedPtr<SPersonalUICheck>& C : P.SlotChecks) All.Add(C);
		if (L >= Count)
		{
			if (P.bShown)
			{
				for (const TSharedPtr<SWidget>& W : All)
				{
					W->SetVisibility(EVisibility::Collapsed);
				}
				P.bShown = false;
				P.ShownField = -1;
			}
			continue;
		}
		const FCondition& C = R->Conditions[L];
		const bool bText = C.Field == EField::Name || C.Field == EField::Inscription;
		const bool bClass = C.Field == EField::ObjectClass, bMaterial = C.Field == EField::Material, bNumber = C.Field == EField::Value;
		const bool bParts = C.Field == EField::Coverage, bSlots = C.Field == EField::EquipSlot;
		const auto Show = [](const TSharedPtr<SWidget>& W, bool bOn) { const EVisibility V = bOn ? EVisibility::Visible : EVisibility::Collapsed; if (W->GetVisibility() != V) W->SetVisibility(V); };
		Show(P.Field, true);
		Show(P.Test, true);
		Show(P.Remove, true);
		Show(P.Text, bText);
		Show(P.Class, bClass);
		Show(P.Material, bMaterial);
		Show(P.Number, bNumber);
		for (const TSharedPtr<SPersonalUICheck>& Check : P.PartChecks) Show(Check, bParts);
		for (const TSharedPtr<SPersonalUICheck>& Check : P.SlotChecks) Show(Check, bSlots);
		P.bShown = true;
		// The values, set in place (an input being typed in keeps its text).
		if (P.Field->GetSelected() != int32(C.Field))
		{
			P.Field->SetChoices(FieldNames(), int32(C.Field));
		}
		const TArray<ETest> Tests = TestsOf(C.Field);
		const int32 TestIndex = FMath::Max(0, Tests.IndexOfByKey(C.Test));
		if (P.ShownField != int32(C.Field) || P.Test->GetSelected() != TestIndex)
		{
			P.Test->SetChoices(TestNames(C.Field), TestIndex);
		}
		P.ShownField = int32(C.Field);
		if (bText && !P.Text->IsEditing() && P.Text->GetText().ToString() != C.Text)
		{
			P.Text->SetText(FText::FromString(C.Text));
		}
		if (bNumber && !P.Number->IsEditing() && P.Number->GetText().ToString() != FString::FromInt(C.Number))
		{
			P.Number->SetText(FText::FromString(FString::FromInt(C.Number)));
		}
		const int32 ClassIndex = FMath::Max(0, ClassNumbers().IndexOfByKey(C.Number));
		const int32 MaterialIndex = FMath::Clamp(C.Number - 1, 0, NumMaterials - 1);
		const int32 ValueWInt = FMath::RoundToInt(ValueW);
		if (bClass && (P.Class->GetSelected() != ClassIndex || P.Class->GetWidthPx() != PersonalUISizes::CssPx(float(ValueWInt), Step)))
		{
			P.Class->SetChoices(ClassNames(), ClassIndex, ValueWInt);
		}
		if (bMaterial && (P.Material->GetSelected() != MaterialIndex || P.Material->GetWidthPx() != PersonalUISizes::CssPx(float(ValueWInt), Step)))
		{
			P.Material->SetChoices(MaterialNames(), MaterialIndex, ValueWInt);
		}
		// Places.
		const float H = LineHeight(C);
		CondCanvas->SetRect(P.Field.ToSharedRef(), RectCss(LineX, Y, FieldW, 32.f));
		CondCanvas->SetRect(P.Test.ToSharedRef(), RectCss(TestX, Y, TestW, 32.f));
		CondCanvas->SetRect(P.Remove.ToSharedRef(), RectCss(RemoveX, Y, RemoveW, 32.f));
		CondCanvas->SetRect(P.Text.ToSharedRef(), RectCss(ValueX, Y, ValueW, 32.f));
		CondCanvas->SetRect(P.Class.ToSharedRef(), RectCss(ValueX, Y, ValueW, 32.f));
		CondCanvas->SetRect(P.Material.ToSharedRef(), RectCss(ValueX, Y, ValueW, 32.f));
		CondCanvas->SetRect(P.Number.ToSharedRef(), RectCss(ValueX, Y, ValueW, 32.f));
		const TArray<TSharedPtr<SPersonalUICheck>>& Checks = bSlots ? P.SlotChecks : P.PartChecks;
		for (int32 K = 0; K < Checks.Num(); ++K)
		{
			const float CX = CheckX + (K % CheckColumns) * CheckPitchX, CY = Y + CheckTop + (K / CheckColumns) * CheckPitchY - 1.f;
			CondCanvas->SetRect(Checks[K].ToSharedRef(), RectCss(CX, CY, CheckPitchX - 6.f, 22.f));
		}
		Y += H + LineGap;
	}
	CondCanvas->SetSizePx(FIntPoint(ContentW, ContentPx));
}

// --- Actions ----------------------------------------------------------------------------------------------------------------------

void SPersonalUIAutopackWindow::SelectRule(int32 Index, const TCHAR* Source)
{
	if (!PersonalUIAutopack::Rules().IsValidIndex(Index) || Index == Selected)
	{
		return;
	}
	Selected = Index;
	PersonalUIAutopack::SetSelectedRule(Index);
	PersonalUIAutopack::Log(FString::Printf(TEXT("window: rule %d selected (%s)"), Index + 1, Source));
}

bool SPersonalUIAutopackWindow::CanNewRule() const
{
	return PersonalUIAutopack::Rules().Num() < PersonalUIAutopack::MaxRules;
}

bool SPersonalUIAutopackWindow::CanDeleteRule() const
{
	return SelectedRule() != nullptr;
}

bool SPersonalUIAutopackWindow::CanAddSelectedItem() const
{
	int32 Guid = 0, Pack = 0;
	return CanNewRule() && PersonalUIAutopackWindowData::SelectedPackItem(Guid, Pack);
}

bool SPersonalUIAutopackWindow::CanMoveUp() const
{
	return SelectedRule() != nullptr && Selected > 0;
}

bool SPersonalUIAutopackWindow::CanMoveDown() const
{
	return SelectedRule() != nullptr && Selected + 1 < PersonalUIAutopack::Rules().Num();
}

bool SPersonalUIAutopackWindow::CanImport() const
{
	return CanNewRule() && !PersonalUIAutopackWindowData::WindowState().bPickerOpen;
}

bool SPersonalUIAutopackWindow::CanAddCondition() const
{
	const PersonalUIAutopack::FRule* R = SelectedRule();
	return R && R->Conditions.Num() < PersonalUIAutopack::MaxConditions;
}

bool SPersonalUIAutopackWindow::CanRun() const
{
	return PersonalUIAutopackRun::CanStart();
}

void SPersonalUIAutopackWindow::NewRule(const TCHAR* Source)
{
	const int32 At = PersonalUIAutopack::NewRule(Selected, Source);
	if (At != INDEX_NONE)
	{
		Selected = At;
		PersonalUIAutopack::SetSelectedRule(At);
	}
}

void SPersonalUIAutopackWindow::DeleteRule(const TCHAR* Source)
{
	// No question (the plan's interim choice); the next rule is selected, or the one before at the end.
	if (PersonalUIAutopack::DeleteRule(Selected, Source))
	{
		const int32 N = PersonalUIAutopack::Rules().Num();
		Selected = N > 0 ? FMath::Min(Selected, N - 1) : INDEX_NONE;
		PersonalUIAutopack::SetSelectedRule(Selected);
	}
}

void SPersonalUIAutopackWindow::AddSelectedItem(const TCHAR* Source)
{
	int32 Guid = 0, Pack = 0;
	PersonalUIAutopack::FItem Item;
	if (!CanNewRule() || !PersonalUIAutopackWindowData::SelectedPackItem(Guid, Pack) || !PersonalUIAutopack::ItemOf(Guid, Item))
	{
		return;
	}
	const int32 At = PersonalUIAutopack::AddRule(PersonalUIAutopack::RuleFromItem(Item, Pack), Selected, Source);
	if (At != INDEX_NONE)
	{
		Selected = At;
		PersonalUIAutopack::SetSelectedRule(At);
	}
}

void SPersonalUIAutopackWindow::MoveRule(int32 By, const TCHAR* Source)
{
	const int32 To = PersonalUIAutopack::MoveRule(Selected, By, Source);
	if (To != INDEX_NONE)
	{
		Selected = To;
		PersonalUIAutopack::SetSelectedRule(To);
	}
}

void SPersonalUIAutopackWindow::AddCondition(const TCHAR* Source)
{
	if (PersonalUIAutopack::AddCondition(Selected, Source))
	{
		// The new line in view.
		Refresh();
		if (CondBox)
		{
			CondBox->SetOffsetPx(1.0e9f);
		}
	}
}

void SPersonalUIAutopackWindow::RemoveCondition(int32 Line, const TCHAR* Source)
{
	PersonalUIAutopack::RemoveCondition(Selected, Line, Source);
}

void SPersonalUIAutopackWindow::SetLineField(int32 Line, PersonalUIAutopack::EField Field, const TCHAR* Source)
{
	const PersonalUIAutopack::FRule* R = SelectedRule();
	if (R && R->Conditions.IsValidIndex(Line) && R->Conditions[Line].Field != Field)
	{
		PersonalUIAutopack::SetCondition(Selected, Line, PersonalUIAutopack::MakeCondition(Field), Source);
	}
}

void SPersonalUIAutopackWindow::SetLineTest(int32 Line, int32 TestIndex, const TCHAR* Source)
{
	const PersonalUIAutopack::FRule* R = SelectedRule();
	if (R && R->Conditions.IsValidIndex(Line))
	{
		PersonalUIAutopack::FCondition C = R->Conditions[Line];
		const TArray<PersonalUIAutopack::ETest> Tests = PersonalUIAutopack::TestsOf(C.Field);
		C.Test = Tests[FMath::Clamp(TestIndex, 0, Tests.Num() - 1)];
		PersonalUIAutopack::SetCondition(Selected, Line, C, Source);
	}
}

void SPersonalUIAutopackWindow::SetLineText(int32 Line, const FString& Text, const TCHAR* Source)
{
	const PersonalUIAutopack::FRule* R = SelectedRule();
	if (R && R->Conditions.IsValidIndex(Line))
	{
		PersonalUIAutopack::FCondition C = R->Conditions[Line];
		C.Text = Text;
		PersonalUIAutopack::SetCondition(Selected, Line, C, Source);
	}
}

void SPersonalUIAutopackWindow::SetLineNumber(int32 Line, int32 Number, const TCHAR* Source)
{
	const PersonalUIAutopack::FRule* R = SelectedRule();
	if (R && R->Conditions.IsValidIndex(Line))
	{
		PersonalUIAutopack::FCondition C = R->Conditions[Line];
		C.Number = Number;
		PersonalUIAutopack::SetCondition(Selected, Line, C, Source);
	}
}

void SPersonalUIAutopackWindow::SetLineChoice(int32 Line, int32 Index, const TCHAR* Source)
{
	const PersonalUIAutopack::FRule* R = SelectedRule();
	if (R && R->Conditions.IsValidIndex(Line))
	{
		PersonalUIAutopack::FCondition C = R->Conditions[Line];
		if (C.Field == PersonalUIAutopack::EField::ObjectClass)
		{
			const TArray<int32> Classes = PersonalUIAutopack::ClassNumbers();
			C.Number = Classes[FMath::Clamp(Index, 0, Classes.Num() - 1)];
		}
		else if (C.Field == PersonalUIAutopack::EField::Material)
		{
			C.Number = FMath::Clamp(Index + 1, 1, PersonalUIAutopack::NumMaterials);
		}
		PersonalUIAutopack::SetCondition(Selected, Line, C, Source);
	}
}

void SPersonalUIAutopackWindow::SetLineBit(int32 Line, int32 Bit, bool bOn, const TCHAR* Source)
{
	const PersonalUIAutopack::FRule* R = SelectedRule();
	if (R && R->Conditions.IsValidIndex(Line))
	{
		PersonalUIAutopack::FCondition C = R->Conditions[Line];
		C.Bits = bOn ? (C.Bits | (1u << Bit)) : (C.Bits & ~(1u << Bit));
		PersonalUIAutopack::SetCondition(Selected, Line, C, Source);
	}
}

void SPersonalUIAutopackWindow::SetRuleName(const FString& Name, const TCHAR* Source)
{
	PersonalUIAutopack::SetRuleName(Selected, Name.TrimStartAndEnd(), Source);
}

void SPersonalUIAutopackWindow::SetRulePack(int32 Pack, const TCHAR* Source)
{
	PersonalUIAutopack::SetRulePack(Selected, Pack, Source);
}

// --- The Matches tooltip -----------------------------------------------------------------------------------------------------------

void SPersonalUIAutopackWindow::TickTip(double Now)
{
	if (!Anchor || !FSlateApplication::IsInitialized())
	{
		return;
	}
	const FVector2D Cursor = FSlateApplication::Get().GetCursorPos();
	TSharedPtr<SWidget> Over;
	int32 OverRow = INDEX_NONE;
	for (int32 I = 0; I < Rows.Num() && I < RowMatches.Num(); ++I)
	{
		if (Rows[I].Row->IsHovered() && Rows[I].Cells[2]->GetPaintSpaceGeometry().IsUnderLocation(Cursor))
		{
			Over = Rows[I].Cells[2];
			OverRow = I;
			break;
		}
	}
	const bool bPressed = FSlateApplication::Get().GetPressedMouseButtons().Num() > 0;
	if (Over != TipOver.Pin() || bPressed)
	{
		TipOver = Over;
		TipSince = bPressed ? TNumericLimits<double>::Max() : Now;
		if (bTipOpen)
		{
			bTipOpen = false;
			OpenTipText.Reset();
			if (Anchor->IsOpen())
			{
				Anchor->Close();
			}
		}
		return;
	}
	if (Over && !bTipOpen && Now - TipSince >= 0.5 && !RowMatches[OverRow].IsEmpty())
	{
		bTipOpen = true;
		OpenTipText = RowMatches[OverRow].ToString();
		Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(RowMatches[OverRow]), Cursor + PersonalUITipPlace::OffsetPx(Step), false);
	}
}

bool SPersonalUIAutopackWindow::ShowMatchesTip(int32 Row)
{
	if (!Anchor || !RowMatches.IsValidIndex(Row) || RowMatches[Row].IsEmpty() || !GetMatchesCell(Row))
	{
		return false;
	}
	bTipOpen = true;
	OpenTipText = RowMatches[Row].ToString();
	Anchor->Open(SNew(SPersonalUITooltip).bOneLine(true).Title(RowMatches[Row]), FVector2D(GetMatchesCell(Row)->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.f, 1.f))), false);
	return true;
}

// --- What is shown -------------------------------------------------------------------------------------------------------------------

TArray<FString> SPersonalUIAutopackWindow::RowTexts() const
{
	TArray<FString> Out;
	const TArray<PersonalUIAutopack::FRule>& L = PersonalUIAutopack::Rules();
	for (int32 I = 0; I < L.Num() && I < RowName.Num(); ++I)
	{
		Out.Add(FString::Printf(TEXT("%s %s %s | %s | %s"), L[I].bOn ? TEXT("[x]") : TEXT("[ ]"), *RowNumber[I].ToString(), *RowName[I].ToString(), *RowMatches[I].ToString(), *RowPack[I].ToString()));
	}
	return Out;
}

TArray<FString> SPersonalUIAutopackWindow::LineTexts() const
{
	TArray<FString> Out;
	const PersonalUIAutopack::FRule* R = SelectedRule();
	for (int32 I = 0; R && I < R->Conditions.Num(); ++I)
	{
		const PersonalUIAutopack::FCondition& C = R->Conditions[I];
		Out.Add(FString::Printf(TEXT("%s %s: %s"), PersonalUIAutopack::FieldName(C.Field), PersonalUIAutopack::TestName(C.Test), *PersonalUIAutopack::ConditionText(C)));
	}
	return Out;
}

TSharedPtr<SWidget> SPersonalUIAutopackWindow::GetPiece(const FString& Name) const
{
	const TSharedPtr<SWidget>* P = Pieces.Find(Name);
	return P ? *P : nullptr;
}

TSharedPtr<SPersonalUIButton> SPersonalUIAutopackWindow::GetButton(const FString& Label) const
{
	const TSharedPtr<SPersonalUIButton>* B = Buttons.Find(Label);
	return B ? *B : nullptr;
}

TSharedPtr<SWidget> SPersonalUIAutopackWindow::GetRow(int32 Index) const
{
	return Rows.IsValidIndex(Index) ? Rows[Index].Row : nullptr;
}

TSharedPtr<SPersonalUICheck> SPersonalUIAutopackWindow::GetRowCheck(int32 Index) const
{
	return Rows.IsValidIndex(Index) ? Rows[Index].Check : nullptr;
}

TSharedPtr<SWidget> SPersonalUIAutopackWindow::GetMatchesCell(int32 Index) const
{
	return Rows.IsValidIndex(Index) ? Rows[Index].Cells[2] : nullptr;
}

TSharedPtr<SWidget> SPersonalUIAutopackWindow::GetLinePiece(int32 Line, const FString& Name) const
{
	if (Line < 0 || Line >= PersonalUIAutopack::MaxConditions)
	{
		return nullptr;
	}
	const FLinePieces& P = Lines[Line];
	if (Name == TEXT("field")) return P.Field;
	if (Name == TEXT("test")) return P.Test;
	if (Name == TEXT("text")) return P.Text;
	if (Name == TEXT("class")) return P.Class;
	if (Name == TEXT("material")) return P.Material;
	if (Name == TEXT("number")) return P.Number;
	if (Name == TEXT("remove")) return P.Remove;
	FString Kind, Index;
	if (Name.Split(TEXT(" "), &Kind, &Index))
	{
		const int32 N = FCString::Atoi(*Index);
		const TArray<TSharedPtr<SPersonalUICheck>>& Checks = Kind == TEXT("slot") ? P.SlotChecks : P.PartChecks;
		return Checks.IsValidIndex(N) ? Checks[N] : nullptr;
	}
	return nullptr;
}

TSharedPtr<SPersonalUISelect> SPersonalUIAutopackWindow::OpenSelect() const
{
	if (PackSelect && PackSelect->IsOpen())
	{
		return PackSelect;
	}
	for (const FLinePieces& P : Lines)
	{
		for (const TSharedPtr<SPersonalUISelect>& S : {P.Field, P.Test, P.Class, P.Material})
		{
			if (S && S->IsOpen())
			{
				return S;
			}
		}
	}
	return nullptr;
}

bool SPersonalUIAutopackWindow::HasKeyboardInside() const
{
	if (NameInput && NameInput->IsEditing())
	{
		return true;
	}
	for (const FLinePieces& P : Lines)
	{
		if ((P.Text && P.Text->IsEditing()) || (P.Number && P.Number->IsEditing()))
		{
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window on the desk

namespace PersonalUIAutopackWindow
{
using namespace PersonalUIAutopackWindowData;

FPersonalUIWindowSpec Spec()
{
	FPersonalUIWindowSpec S;
	S.Id = WindowId;
	S.Title.Reset();
	S.bClose = false;
	S.bPin = false;
	S.bSnaps = true;
	S.Resize = EPersonalUIResize::None;
	S.bOwnLook = true;
	S.FramePxAt = [](int32 Step) { return PersonalUISizes::Px(PersonalUISizes::ESize::FrameThin, Step); };
	S.DefaultInsideCss = FVector2D(InsideWidthCss, InsideHeightCss);
	S.InsidePxAt = [](int32 Step) { return FIntPoint(PersonalUISizes::CssPx(InsideWidthCss, Step), PersonalUISizes::CssPx(InsideHeightCss, Step)); };
	S.DefaultPlace = FVector2D(0.5, 0.5);
	// The tab row moves it (4.1); the tab or Close keeps its press.
	S.MoveBandPx = [](int32 Step) { return PersonalUISizes::CssPx(TabRowCss, Step); };
	S.OnClosed = [](const FString& Source)
	{
		// Closed by the desk (Escape, the new interface off).
		FWindowState& W = WindowState();
		if (!W.bClosingOwn && W.Content)
		{
			Close(*Source);
		}
	};
	return S;
}

bool IsOpen()
{
	return WindowState().Content.IsValid() && PersonalUIWindows::IsOpen(WindowId);
}

bool IsAvailable()
{
	return PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::Autopack);
}

TSharedPtr<SPersonalUIAutopackWindow> Content()
{
	return WindowState().Content;
}

void Open(const TCHAR* Why)
{
	FWindowState& W = WindowState();
	if (!PersonalUIWindows::HasLayer() || !FPersonalNewInterface::IsActive() || !IsAvailable())
	{
		return;
	}
	if (IsOpen())
	{
		PersonalUIWindows::Desk().Raise(WindowId);
		return;
	}
	W.Content = SNew(SPersonalUIAutopackWindow);
	PersonalUIWindows::Open(Spec(), W.Content.ToSharedRef());
	PersonalUIAutopack::Log(FString::Printf(TEXT("window open (%s): %s"), Why, *PersonalUIWindows::Describe(WindowId)));
}

void Close(const TCHAR* Why)
{
	FWindowState& W = WindowState();
	if (!W.Content)
	{
		return;
	}
	const bool bHadKeyboard = W.Content->HasKeyboardInside();
	CloseClearAllQuestion(Why);
	W.Content.Reset();
	{
		TGuardValue<bool> Guard(W.bClosingOwn, true);
		if (PersonalUIWindows::IsOpen(WindowId))
		{
			PersonalUIWindows::Close(WindowId, Why);
		}
	}
	PersonalUIAutopack::Log(FString::Printf(TEXT("window closed (%s)"), Why));
	if (bHadKeyboard && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

void Toggle(const TCHAR* Why)
{
	if (IsOpen())
	{
		Close(Why);
	}
	else
	{
		Open(Why);
	}
}

void NoteSwitched(bool bOn)
{
	if (!bOn)
	{
		Close(TEXT("Enable Autopack off"));
		PersonalUIAutopackRun::Stop(TEXT("Enable Autopack off"));
	}
}

void SetPickerAnswerForTests(TOptional<FString> Path)
{
	WindowState().PickerAnswer = MoveTemp(Path);
}

const FString& LastImportLine()
{
	return WindowState().LastImport;
}

FString ImportFile(const FString& Path, const TCHAR* Why)
{
	FWindowState& W = WindowState();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		W.LastImport = FString::Printf(TEXT("Autopack: %s could not be read."), *FPaths::GetCleanFilename(Path));
		Chat(W.LastImport);
		return W.LastImport;
	}
	const PersonalUIAutopackImport::FResult R = PersonalUIAutopackImport::Read(Text);
	if (!R.bRead)
	{
		W.LastImport = FString::Printf(TEXT("Autopack: %s is not a profile that can be read (%s)."), *FPaths::GetCleanFilename(Path), *R.Error);
		Chat(W.LastImport);
		return W.LastImport;
	}
	const int32 Added = PersonalUIAutopack::AppendRules(R.Rules, Why);
	W.LastImport = PersonalUIAutopackImport::ChatLine(Added, R.Skipped.Num(), R.Rules.Num() - Added);
	PersonalUIAutopack::Log(FString::Printf(TEXT("import of '%s' (%s): %d added, %d skipped (%s), %d did not fit, %d header rows"), *Path, Why, Added, R.Skipped.Num(),
		*FString::Join(R.Skipped, TEXT("; ")), R.Rules.Num() - Added, R.Headers));
	Chat(W.LastImport);
	// Long check fixes (plan 46): what could not be read is reported (the count of rules left out), the rest is imported.
	if (R.Skipped.Num() > 0 || R.Rules.Num() > Added)
	{
		PersonalUIShortcutBars::Notice(W.LastImport);
	}
	return W.LastImport;
}

namespace
{
#if PLATFORM_WINDOWS
	/** The Windows file picker, on the calling thread (a worker thread: plan 46). Empty when closed without a file; false when it failed. */
	bool PickProfile(void* Parent, FString& OutPath)
	{
		const HRESULT Init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
		IFileOpenDialog* Dialog = nullptr;
		HRESULT Result = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Dialog));
		if (SUCCEEDED(Result))
		{
			DWORD Flags = 0;
			Dialog->GetOptions(&Flags);
			Dialog->SetOptions(Flags | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR);
			const COMDLG_FILTERSPEC Filter{L"Loot profiles (.utl)", L"*.utl"};
			Dialog->SetFileTypes(1, &Filter);
			Dialog->SetTitle(L"Import an autopack profile");
			Result = Dialog->Show(static_cast<HWND>(Parent));
			IShellItem* Item = nullptr;
			if (SUCCEEDED(Result))
			{
				Result = Dialog->GetResult(&Item);
			}
			if (Item)
			{
				PWSTR Path = nullptr;
				if (SUCCEEDED(Item->GetDisplayName(SIGDN_FILESYSPATH, &Path)))
				{
					OutPath = Path;
				}
				CoTaskMemFree(Path);
				Item->Release();
			}
			Dialog->Release();
		}
		if (SUCCEEDED(Init))
		{
			CoUninitialize();
		}
		return SUCCEEDED(Result) || Result == HRESULT_FROM_WIN32(ERROR_CANCELLED);
	}
#endif

	/** On the game thread: the picker's answer. */
	void PickerClosed(bool bOk, const FString& Selected, const FString& Why)
	{
		FWindowState& W = WindowState();
		W.bPickerOpen = false;
		if (!bOk)
		{
			PersonalUIAutopack::Log(TEXT("Import: the file picker could not open"));
			return;
		}
		if (Selected.IsEmpty())
		{
			PersonalUIAutopack::Log(TEXT("Import: closed without a file"));
			return;
		}
		ImportFile(Selected, *Why);
	}
}

bool Import(const TCHAR* Why)
{
	FWindowState& W = WindowState();
	if (W.bPickerOpen || PersonalUIAutopack::Rules().Num() >= PersonalUIAutopack::MaxRules)
	{
		return false;
	}
	if (W.PickerAnswer.IsSet())
	{
		PersonalUIAutopack::Log(TEXT("Import: the file picker (the test's answer)"));
		W.bPickerOpen = true;
		PickerClosed(true, W.PickerAnswer.GetValue(), Why);
		return true;
	}
#if PLATFORM_WINDOWS
	// Long check fixes (plan 46): the picker used to run on the game thread, so the client stood still while it was open; after 75 s
	// (gvbz, 2026-12-10) the connection's receive timeout ended the session, which dropped to the character screen (the file was read
	// whole: 170 rules, 27 header rows). Now the picker has its own thread, owned by the game's window; the game keeps running (and the
	// connection alive), and the file chosen is imported on the game thread when it closes. Import is not available meanwhile.
	W.bPickerOpen = true;
	PersonalUIAutopack::Log(TEXT("Import: the file picker opens (on its own thread)"));
	void* Parent = FSlateApplication::IsInitialized() ? const_cast<void*>(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr)) : nullptr;
	const FString WhyText = Why;
	Async(EAsyncExecution::Thread, [Parent, WhyText]
	{
		FString Selected;
		const bool bOk = PickProfile(Parent, Selected);
		AsyncTask(ENamedThreads::GameThread, [bOk, Selected, WhyText] { PickerClosed(bOk, Selected, WhyText); });
	});
	return true;
#else
	PersonalUIAutopack::Log(TEXT("Import: no file picker on this platform"));
	return false;
#endif
}

bool IsClearAllAsked()
{
	// Long check fixes (plan 46, after section 74): the open mark was a flag cleared only by the answer (Clear All, Cancel, Escape), so a
	// question closed another way (the Autopack window closed, another question in its place, a logout) left Clear All unavailable for
	// good. Now it is the question window itself: open while it is the one shown, on a layer that is still there.
	FWindowState& W = WindowState();
	const TSharedPtr<SPersonalUIConfirm> Mine = W.Question.Pin();
	if (!Mine)
	{
		return false;
	}
	if (PersonalUIQuestion::Current() == Mine && PersonalUIQuestion::IsOpen())
	{
		return true;
	}
	if (PersonalUIQuestion::Current() == Mine)
	{
		// Its layer went away unanswered (a logout): the question closed.
		PersonalUIQuestion::Close();
	}
	W.Question.Reset();
	PersonalUIAutopack::Log(TEXT("Clear All: the question closed without an answer"));
	return false;
}

void CloseClearAllQuestion(const TCHAR* Why)
{
	FWindowState& W = WindowState();
	const TSharedPtr<SPersonalUIConfirm> Mine = W.Question.Pin();
	if (Mine && PersonalUIQuestion::Current() == Mine)
	{
		PersonalUIQuestion::Close();
		PersonalUIAutopack::Log(FString::Printf(TEXT("Clear All: the question closed (%s)"), Why));
	}
	W.Question.Reset();
}

bool CanClearAll()
{
	return PersonalUIAutopack::Rules().Num() > 0 && !IsClearAllAsked();
}

bool AskClearAll(const TCHAR* Why)
{
	FWindowState& W = WindowState();
	if (!CanClearAll())
	{
		return false;
	}
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("AutopackClearAll");
	Form.Text = ClearAllQuestion;
	Form.Buttons = {TEXT("Cancel"), TEXT("Clear All")};
	Form.Cancel = TEXT("Cancel");
	W.LastQuestion = ClearAllQuestion;
	const FString Source = Why;
	const auto OnAnswer = [Source](const FString& Button)
	{
		WindowState().Question.Reset();
		PersonalUIAutopack::Log(FString::Printf(TEXT("Clear All (%s): %s"), *Source, *Button));
		if (Button == TEXT("Clear All"))
		{
			PersonalUIAutopack::ClearRules(*Source);
		}
	};
	if (W.QuestionAnswer.IsSet())
	{
		const bool bClear = W.QuestionAnswer.GetValue();
		W.QuestionAnswer.Reset();
		OnAnswer(bClear ? TEXT("Clear All") : TEXT("Cancel"));
		return true;
	}
	UACEClientSubsystem* Client = PersonalUITargetBar::Client();
	UGameInstance* GI = Client ? Client->GetGameInstance() : nullptr;
	APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
	const bool bAsked = PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, OnAnswer);
	W.Question = bAsked ? PersonalUIQuestion::Current() : nullptr;
	PersonalUIAutopack::Log(FString::Printf(TEXT("Clear All (%s): asked '%s'%s"), Why, ClearAllQuestion, bAsked ? TEXT("") : TEXT(" (the question cannot be shown)")));
	return bAsked;
}

void SetQuestionAnswerForTests(TOptional<bool> bClear)
{
	WindowState().QuestionAnswer = bClear;
}

const FString& LastQuestionForTests()
{
	return WindowState().LastQuestion;
}

int32 NumberRoomPx(int32 Step)
{
	using namespace PersonalUIAutopackWindowData;
	return PersonalUISizes::CssPx(NumR - CellPad, Step) - PersonalUISizes::CssPx(NumL + CellPad, Step);
}

void ResetForTests()
{
	Close(TEXT("tests"));
	WindowState().QuestionAnswer.Reset();
	WindowState().LastQuestion.Reset();
	CloseClearAllQuestion(TEXT("tests"));
	WindowState().PickerAnswer.Reset();
	WindowState().LastImport.Reset();
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// personal.UI.Autopack (the run and the tests)

namespace PersonalUIAutopackConsole
{
	using namespace PersonalUIAutopackWindow;

	void Say(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Autopack (console) %s"), *Text);
	}

	FString Middle(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget || !Widget->GetVisibility().IsVisible())
		{
			return TEXT("not shown");
		}
		const FVector2D At = FVector2D(Widget->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
		return FString::Printf(TEXT("%.0f %.0f"), At.X, At.Y);
	}

	FString Where(const TArray<FString>& Args)
	{
		const FString What = Args.Num() > 1 ? Args[1].ToLower() : FString();
		const FString Rest = Args.Num() > 2 ? FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")) : FString();
		if (What == TEXT("gem"))
		{
			const auto Pages = PersonalUIBackpack::Pages();
			return Pages.Num() > 0 ? Middle(Pages.Last()->GetLargeGem(FCString::Atoi(*Rest))) : FString(TEXT("no Backpack page"));
		}
		const TSharedPtr<SPersonalUIAutopackWindow> C = Content();
		if (!C)
		{
			return TEXT("the window is closed");
		}
		const int32 N = FCString::Atoi(*Rest);
		if (What == TEXT("row")) return Middle(C->GetRow(N));
		if (What == TEXT("rowcheck")) return Middle(C->GetRowCheck(N));
		if (What == TEXT("matches")) return Middle(C->GetMatchesCell(N));
		if (What == TEXT("tab")) return C->GetTabRow() && C->GetTabRow()->GetTabs().Num() > 0 ? Middle(C->GetTabRow()->GetTabs()[0]) : FString(TEXT("no tab"));
		if (What == TEXT("close")) return Middle(C->GetCloseButton());
		if (What == TEXT("snapleft"))
		{
			// A drag on the tab row that leaves the window's left edge 5 px from the screen's left (within the 8 px it snaps by).
			const TSharedPtr<SPersonalUITabs> Row = C->GetTabRow();
			if (!Row || Row->GetTabs().IsEmpty())
			{
				return TEXT("no tab");
			}
			// The tab row's empty part right of the tab (the tab keeps its press; the row's free part moves the window).
			const FVector2D TabRight = FVector2D(Row->GetTabs()[0]->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(1.f, 0.5f)));
			const FVector2D At = TabRight + FVector2D(120.0, 0.0);
			const int32 LeftNow = PersonalUIWindows::Desk().Rect(WindowId).Min.X;
			return FString::Printf(TEXT("%.0f %.0f %.0f %.0f"), At.X, At.Y, At.X - double(LeftNow) + 5.0, At.Y);
		}
		if (What == TEXT("list"))
		{
			// where list <n>: the nth choice of the open drop-down's list (scrolled into view first).
			const TSharedPtr<SPersonalUISelect> S = C->OpenSelect();
			const TSharedPtr<SPersonalUISelectList> L = S ? S->GetList() : nullptr;
			if (!L)
			{
				return TEXT("no list open");
			}
			const int32 First = L->GetFirstRow(), Shown = L->GetRows().Num();
			if (N < First || N >= First + Shown)
			{
				L->ScrollRows(N < First ? N - First : N - (First + Shown - 1));
			}
			const int32 At = N - L->GetFirstRow();
			return L->GetRows().IsValidIndex(At) ? Middle(L->GetRows()[At]) : FString(TEXT("no such choice"));
		}
		if (What == TEXT("line"))
		{
			// where line <n> <piece>: "field", "test", "text", "class", "material", "number", "remove", "part <k>", "slot <k>".
			TArray<FString> Parts;
			Rest.ParseIntoArray(Parts, TEXT(" "), true);
			return Parts.Num() >= 2 ? Middle(C->GetLinePiece(FCString::Atoi(*Parts[0]), FString::Join(TArrayView<const FString>(Parts).RightChop(1), TEXT(" ")))) : FString(TEXT("no such piece"));
		}
		// A placed piece by its name: "button New Rule", "input Name", "select Backpack", "table", "conditions".
		return Middle(C->GetPiece(Rest.IsEmpty() ? What : What + TEXT(" ") + Rest));
	}

	FAutoConsoleCommand Command(TEXT("personal.UI.Autopack"),
		TEXT("New interface, Autopack: open, close, toggle; select <n>, new, delete, additem, up, down, on <n> <0|1>, name <text>, pack <0-8>, addcondition, removecondition <line>; ")
		TEXT("import [path] (no path: the file picker), read <path> (counts only); run, stop, plan; rules, lines, clear; where gem <n>|row <n>|rowcheck <n>|matches <n>|tab|close|snapleft|list <n>|line <n> <piece>|<piece name>; ")
		TEXT("for a test run: protect <hex id> <0|1>, putback <hex id> <pack 0-8> <slot>; describe."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Verb = Args.Num() > 0 ? Args[0].ToLower() : FString(TEXT("describe"));
			const auto Arg = [&Args](int32 I) { return Args.IsValidIndex(I) ? FCString::Atoi(*Args[I]) : 0; };
			const auto Tail = [&Args](int32 From) { return Args.Num() > From ? FString::Join(TArrayView<const FString>(Args).RightChop(From), TEXT(" ")) : FString(); };
			const TSharedPtr<SPersonalUIAutopackWindow> C = Content();
			if (Verb == TEXT("open")) Open(TEXT("console"));
			else if (Verb == TEXT("close")) Close(TEXT("console"));
			else if (Verb == TEXT("toggle")) Toggle(TEXT("console"));
			else if (Verb == TEXT("select") && C) C->SelectRule(Arg(1) - 1, TEXT("console"));
			else if (Verb == TEXT("new") && C) C->NewRule(TEXT("console"));
			else if (Verb == TEXT("delete") && C) C->DeleteRule(TEXT("console"));
			else if (Verb == TEXT("additem") && C) C->AddSelectedItem(TEXT("console"));
			else if (Verb == TEXT("up") && C) C->MoveRule(-1, TEXT("console"));
			else if (Verb == TEXT("down") && C) C->MoveRule(1, TEXT("console"));
			else if (Verb == TEXT("on")) PersonalUIAutopack::SetRuleOn(Arg(1) - 1, Arg(2) != 0, TEXT("console"));
			else if (Verb == TEXT("name") && C) C->SetRuleName(Tail(1), TEXT("console"));
			else if (Verb == TEXT("pack") && C) C->SetRulePack(Arg(1), TEXT("console"));
			else if (Verb == TEXT("addcondition") && C) C->AddCondition(TEXT("console"));
			else if (Verb == TEXT("removecondition") && C) C->RemoveCondition(Arg(1) - 1, TEXT("console"));
			else if (Verb == TEXT("import")) { if (Tail(1).IsEmpty()) Import(TEXT("console")); else Say(ImportFile(Tail(1).TrimQuotes(), TEXT("console"))); }
			else if (Verb == TEXT("clearall")) { Say(AskClearAll(TEXT("console")) ? TEXT("Clear All: asked") : TEXT("Clear All: not available")); }
			else if (Verb == TEXT("count")) { Say(FString::Printf(TEXT("rules: %d"), PersonalUIAutopack::Rules().Num())); }
			else if (Verb == TEXT("read"))
			{
				FString Text;
				const FString Path = Tail(1).TrimQuotes();
				if (FFileHelper::LoadFileToString(Text, *Path))
				{
					const PersonalUIAutopackImport::FResult R = PersonalUIAutopackImport::Read(Text);
					Say(FString::Printf(TEXT("read %s: %s, %d rules, %d skipped (%s), %d header rows"), *Path, R.bRead ? TEXT("read") : *R.Error, R.Rules.Num(), R.Skipped.Num(),
						*FString::Join(R.Skipped, TEXT("; ")), R.Headers));
				}
				else
				{
					Say(TEXT("read: no such file ") + Path);
				}
			}
			else if (Verb == TEXT("run")) Say(PersonalUIAutopackRun::Start(TEXT("console")) ? TEXT("run started") : TEXT("no run started"));
			else if (Verb == TEXT("stop")) PersonalUIAutopackRun::Stop(TEXT("console"));
			else if (Verb == TEXT("plan")) Say(FString::Printf(TEXT("plan: %s"), *FString::Join(PersonalUIAutopackRun::PlanNow().Lines, TEXT("; "))));
			else if (Verb == TEXT("clear")) PersonalUIAutopack::ClearRules(TEXT("console"));
			else if (Verb == TEXT("protect") && Args.Num() > 2)
			{
				// For a test run: an item marked protected or not, as Protect Items and Unprotect Items do.
				const int32 Guid = int32(FParse::HexNumber(*Args[1]));
				PersonalUIBackpack::OpenPacks().SetItemProtected(Guid, Arg(2) != 0);
				Say(FString::Printf(TEXT("%08X protected %d"), uint32(Guid), PersonalUIBackpack::OpenPacks().IsItemProtected(Guid) ? 1 : 0));
			}
			else if (Verb == TEXT("putback") && Args.Num() > 3)
			{
				// For a test run: one item moved into a pack (0 the main pack, 1 to 8 the side packs) at a slot (0 first), as one series.
				PersonalUIBackpack::FDropPlan Plan;
				PersonalUIBackpack::FStep Step;
				Step.Kind = PersonalUIBackpack::EStepKind::Move;
				Step.Item = int32(FParse::HexNumber(*Args[1]));
				Step.Target = PersonalUIAutopack::PackGuid(PersonalUIBackpack::Current(), Arg(2));
				Step.Placement = Arg(3);
				Plan.Steps.Add(Step);
				Say(FString::Printf(TEXT("putback %08X to %s at %d: %s"), uint32(Step.Item), *PersonalUIAutopack::PackName(Arg(2)), Step.Placement,
					Step.Target != 0 && PersonalUIBackpack::RunPlan(Plan) ? TEXT("sent") : TEXT("not sent")));
			}
			else if (Verb == TEXT("rules"))
			{
				TArray<FString> Lines;
				const TArray<PersonalUIAutopack::FRule>& L = PersonalUIAutopack::Rules();
				for (int32 I = 0; I < L.Num(); ++I)
				{
					Lines.Add(FString::Printf(TEXT("%d %s '%s' %s: %s"), I + 1, L[I].bOn ? TEXT("on") : TEXT("off"), *L[I].Name, *PersonalUIAutopack::PackName(L[I].Pack), *PersonalUIAutopack::MatchesText(L[I])));
				}
				Say(FString::Printf(TEXT("rules (%d): %s"), Lines.Num(), *FString::Join(Lines, TEXT(" | "))));
			}
			else if (Verb == TEXT("lines") && C) Say(FString::Printf(TEXT("lines: %s"), *FString::Join(C->LineTexts(), TEXT(" | "))));
			else if (Verb == TEXT("where")) Say(FString::Printf(TEXT("where %s: %s"), *Tail(1), *Where(Args)));
			Say(FString::Printf(TEXT("%s; window %s, rule %d selected; %s; %s"), *PersonalUIAutopack::Describe(), IsOpen() ? *PersonalUIWindows::Describe(WindowId) : TEXT("closed"),
				C ? C->GetSelected() + 1 : 0, *PersonalUIAutopackRun::Describe(), *PersonalUIFeatures::Describe()));
		}));
}
