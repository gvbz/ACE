#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIControlsTest.h"
#include "Personal/UI/PersonalUIFrameTest.h"
#include "Personal/UI/PersonalUIWindowTest.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalUIModalCamera.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/SRichTextBlock.h"

using PersonalUISizes::ESize;
using PersonalUISizes::EText;

TConstArrayView<FPersonalUIConfirmForm> FPersonalUIConfirmForm::TestForms()
{
	static const TArray<FPersonalUIConfirmForm> Forms = []
	{
		TArray<FPersonalUIConfirmForm> F;
		F.Add({TEXT("ConfirmLogOff"), false, TEXT("Log Off"), TEXT("This will exit your character from the game world."), {TEXT("Cancel"), TEXT("Ok")}, TEXT("Cancel")});
		F.Add({TEXT("ConfirmServer"), false, FString(),
			TEXT("You are about to spend 14,891,400 banked luminance to increase your Item augmentation by +1. Are you sure?"), {TEXT("Yes"), TEXT("No")}, TEXT("No")});
		F.Add({TEXT("ConfirmMessage"), false, FString(), TEXT("The server is going down for maintenance in 5 minutes."), {TEXT("OK")}, TEXT("OK")});
		F.Add({TEXT("ConfirmDeletePage"), true, TEXT("Delete Page"), TEXT("Delete the page <Name>Notes</>? This cannot be undone."), {TEXT("Cancel"), TEXT("Delete")}, TEXT("Cancel")});
		return F;
	}();
	return Forms;
}

TArray<FString> FPersonalUIConfirmForm::ShownButtons() const
{
	TArray<FString> Out = Buttons;
	const int32 At = Out.IndexOfByKey(Cancel);
	if (Out.Num() > 1 && At != INDEX_NONE)
	{
		Out.RemoveAt(At);
		Out.Add(Cancel);
	}
	return Out;
}

const FPersonalUIConfirmForm* FPersonalUIConfirmForm::Find(const FString& Name)
{
	for (const FPersonalUIConfirmForm& Form : TestForms())
	{
		if (Form.Name.Equals(Name, ESearchCase::IgnoreCase))
		{
			return &Form;
		}
	}
	return nullptr;
}

SPersonalUIConfirm::~SPersonalUIConfirm()
{
	PersonalUIScale::OnChanged().Remove(ScaleChanged);
}

void SPersonalUIConfirm::Construct(const FArguments& InArgs)
{
	Form = InArgs._Form;
	OnAnswer = InArgs._OnAnswer;
	Build();
	ScaleChanged = PersonalUIScale::OnChanged().AddSP(this, &SPersonalUIConfirm::Build);
}

void SPersonalUIConfirm::Build()
{
	using PersonalUIScale::Units;
	const int32 Step = PersonalUIScale::Step();
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	const int32 Inside = PersonalUISizes::Px(Form.bFullFrame ? ESize::ConfirmWidthFull : ESize::ConfirmWidthThin, Step);
	const int32 PadX = PersonalUISizes::Px(ESize::ConfirmPaddingX, Step);
	const int32 PadY = PersonalUISizes::Px(ESize::ConfirmPaddingY, Step);
	const int32 Gap = PersonalUISizes::Px(ESize::GapButtons, Step);
	const int32 TextWidth = Inside - 2 * PadX;
	// The text's lines as the palette breaks them; the window grows with them. Each part's height is rounded on its own, so at
	// 16/21 the parts added up to 2.6 px more than the card's window at 160% (2026-11-27). The text box is its lines' css height
	// rounded once, and the bottom padding takes what makes the whole window the card's height rounded once.
	const FString Wrapped = Style.WrapLikePalette(Form.Text, EText::Body, TextWidth, Step);
	int32 NumLines = 1;
	for (const TCHAR C : Wrapped)
	{
		NumLines += C == TEXT('\n') ? 1 : 0;
	}
	const float LineCss = float(PersonalUISizes::Text(EText::Body).LineHeightCss);
	const int32 TextH = PersonalUISizes::CssPx(NumLines * LineCss, Step);
	const int32 FramePx = PersonalUISizes::Px(Form.bFullFrame ? ESize::FrameFull : ESize::FrameThin, Step);
	const int32 TitleH = Form.Title.IsEmpty() ? 0 : PersonalUISizes::Px(ESize::TitleBarHeight, Step);
	const int32 TextGap = PersonalUISizes::Px(ESize::GapTextButtons, Step);
	const int32 ButtonH = PersonalUISizes::Px(ESize::ButtonHeight, Step);
	auto CssOf = [](ESize Size) { return PersonalUISizes::Table()[int32(Size)].Css; };
	const float WholeCss = 2.f * CssOf(Form.bFullFrame ? ESize::FrameFull : ESize::FrameThin) + (Form.Title.IsEmpty() ? 0.f : CssOf(ESize::TitleBarHeight))
		+ 2.f * CssOf(ESize::ConfirmPaddingY) + NumLines * LineCss + CssOf(ESize::GapTextButtons) + CssOf(ESize::ButtonHeight);
	const int32 PadBottom = FMath::Max(0, PersonalUISizes::CssPx(WholeCss, Step) - 2 * FramePx - TitleH - PadY - TextH - TextGap - ButtonH);

	// Run 2: a drop-down or a field under the text, as wide as the text, the text's gap above it.
	Chosen = Form.Choice;
	ChoiceBox.Reset();
	InputBox.Reset();
	TSharedRef<SWidget> Extra = SNullWidget::NullWidget;
	if (Form.Choices.Num())
	{
		const int32 WidthCss = FMath::Max(120, FMath::RoundToInt(TextWidth * 100.f / Step));
		Extra = SAssignNew(ChoiceBox, SPersonalUISelect).WidthCss(WidthCss).Options(Form.Choices).Selected(FMath::Clamp(Form.Choice, 0, Form.Choices.Num() - 1)).MaxRows(8)
			.OnSelectionChanged(FOnPersonalUIIndex::CreateLambda([this](int32 Index) { Chosen = Index; }));
	}
	else if (Form.bInput)
	{
		const int32 WidthCss = FMath::Max(120, FMath::RoundToInt(TextWidth * 100.f / Step));
		Extra = SAssignNew(InputBox, SPersonalUITextInput).WidthCss(WidthCss).Text(FText::FromString(Form.Input));
	}

	// The buttons' row, centered on whole pixels: the accepting button at the left, the cancelling one at the right (stage E5).
	Buttons.Reset();
	const TArray<FString> Shown = Form.ShownButtons();
	int32 Row = 0;
	for (const FString& Label : Shown)
	{
		Row += (Row ? Gap : 0) + SPersonalUIButton::WidthPx(FText::FromString(Label), false);
	}
	TSharedRef<SHorizontalBox> ButtonRow = SNew(SHorizontalBox);
	for (const FString& Label : Shown)
	{
		TSharedPtr<SPersonalUIButton> Button;
		ButtonRow->AddSlot().AutoWidth().Padding(Buttons.Num() ? Units(Gap) : 0.f, 0.f, 0.f, 0.f)
		[
			SAssignNew(Button, SPersonalUIButton)
			.Text(FText::FromString(Label))
			.OnClicked(FSimpleDelegate::CreateLambda([Weak = TWeakPtr<SPersonalUIConfirm>(SharedThis(this)), Label]
			{
				if (const TSharedPtr<SPersonalUIConfirm> Self = Weak.Pin())
				{
					Self->Answer(Label);
				}
			}))
		];
		Buttons.Add(Button);
	}

	ChildSlot
	[
		SAssignNew(Window, SPersonalUIWindow)
		.bFullFrame(Form.bFullFrame)
		.Title(FText::FromString(Form.Title))
		.bClose(!Form.Title.IsEmpty())
		.InsideWidthPx(Inside)
		.OnClose(FSimpleDelegate::CreateSP(this, &SPersonalUIConfirm::AnswerClose))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(Units(PadX), Units(PadY), Units(PadX), 0.f)
			[
				SAssignNew(TextBox, SBox)
				.WidthOverride(Units(TextWidth))
				.HeightOverride(Units(TextH))
				[
					SNew(SRichTextBlock)
					.Text(FText::FromString(Wrapped))
					.RenderTransform(FSlateRenderTransform(FVector2f(0.f, Units(Style.HalfLeadingPx(EText::Body, Step)))))
					.TextStyle(&Style.TextStyle(EText::Body))
					.DecoratorStyleSet(&Style.StyleSet())
					.Justification(ETextJustify::Center)
					.WrapTextAt(Units(TextWidth))
					.LineHeightPercentage(Style.LineHeightPercentage(EText::Body, Step))
					.ApplyLineHeightToBottomLine(true)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(Units(PadX), Units(Extra == SNullWidget::NullWidget ? 0 : TextGap), 0.f, 0.f)
			[
				Extra
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
				.Padding(Units(FMath::Max(0, (Inside - Row) / 2)), Units(TextGap), 0.f, Units(PadBottom))
			[
				ButtonRow
			]
		]
	];
}

FString SPersonalUIConfirm::GetInput() const
{
	return InputBox ? InputBox->GetText().ToString() : Form.Input;
}

void SPersonalUIConfirm::Answer(const FString& Button, const TCHAR* Source)
{
	// Keep this widget alive while its owner removes it.
	const TSharedRef<SPersonalUIConfirm> Self = SharedThis(this);
	AnswerSource = Source;
	OnAnswer.ExecuteIfBound(Button);
}

FReply SPersonalUIConfirm::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		AnswerCancel(TEXT("escape"));
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

namespace PersonalUIModalCount
{
	int32 Open = 0;
}

SPersonalUIModal::~SPersonalUIModal()
{
	--PersonalUIModalCount::Open;
}

int32 SPersonalUIModal::NumOpen()
{
	return PersonalUIModalCount::Open;
}

bool SPersonalUIModal::IsOverWindow(FVector2D Absolute) const
{
	return Window && Window->GetPaintSpaceGeometry().IsUnderLocation(Absolute);
}

FReply SPersonalUIModal::OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event)
{
	// Unhandled goes on to the game viewport, which takes the press for the camera.
	return PersonalUIModalCamera::LetsPressThrough(Event, IsOverWindow(Event.GetScreenSpacePosition())) ? FReply::Unhandled() : FReply::Handled();
}

FReply SPersonalUIModal::OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event)
{
	return PersonalUIModalCamera::LetsReleaseThrough(Event) ? FReply::Unhandled() : FReply::Handled();
}

FReply SPersonalUIModal::OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent& Event)
{
	// A quick second press arrives as a double click; the game counts it as a press.
	return PersonalUIModalCamera::LetsPressThrough(Event, IsOverWindow(Event.GetScreenSpacePosition())) ? FReply::Unhandled() : FReply::Handled();
}

void SPersonalUIModal::Construct(const FArguments& InArgs)
{
	++PersonalUIModalCount::Open;
	Window = InArgs._Content.Widget;
	SetVisibility(EVisibility::Visible);
	// The blocker covers the whole screen: no world hover tooltip or highlight anywhere while the window is open (PersonalUIHit).
	ChildSlot
	[
		PersonalUIHit::Blocker(
			SNew(SPersonalUIScaler)
			[
				SNew(SPersonalUISnapCenter)
				[
					InArgs._Content.Widget
				]
			])
	];
}

namespace PersonalUITest
{
namespace
{
	TSharedPtr<SPersonalUIModal> Host;
	TSharedPtr<SPersonalUIConfirm> Window;
	TWeakPtr<SConstraintCanvas> HostLayer;
	int32 EscapeId = INDEX_NONE;

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Test"),
		TEXT("Test windows of the new interface (needs the new interface on). ConfirmLogOff, ConfirmServer, ConfirmMessage, ConfirmDeletePage: ")
		TEXT("a ConfirmWindow in the middle of the screen. Controls, Window: the stage B2 boards. Frames: the four window frame test windows ")
		TEXT("(TestFixed, TestSlots, TestChat, TestFull). Pin <id> [0|1]: pins or unpins a window (toggles without 0 or 1). Front <id>: brings ")
		TEXT("a window to the front as a click does. Move <id> <x> <y>: brings a window to the front and puts its top left at x, y css px. Reset: clears the saved state of the four frame test windows. PluginManager: opens or ")
		TEXT("closes the Plugin Manager. close: closes every test window."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FString Name = Args.Num() ? Args[0] : FString();
			const FString Arg1 = Args.Num() > 1 ? Args[1] : FString();
			const FString Arg2 = Args.Num() > 2 ? Args[2] : FString();
			if (Name.Equals(TEXT("close"), ESearchCase::IgnoreCase))
			{
				Close();
				PersonalUIFrameTest::Close();
				return;
			}
			if (Name.Equals(TEXT("Frames"), ESearchCase::IgnoreCase))
			{
				PersonalUIFrameTest::Open(World);
				return;
			}
			if (Name.Equals(TEXT("Reset"), ESearchCase::IgnoreCase))
			{
				PersonalUIFrameTest::Reset();
				return;
			}
			if (Name.Equals(TEXT("Pin"), ESearchCase::IgnoreCase))
			{
				PersonalUIFrameTest::Pin(Arg1, Arg2.IsEmpty() ? -1 : (Arg2 == TEXT("0") ? 0 : 1));
				return;
			}
			if (Name.Equals(TEXT("Front"), ESearchCase::IgnoreCase))
			{
				PersonalUIFrameTest::Front(Arg1);
				return;
			}
			if (Name.Equals(TEXT("Move"), ESearchCase::IgnoreCase))
			{
				PersonalUIFrameTest::Move(Arg1, Arg2.IsEmpty() ? 0.f : FCString::Atof(*Arg2), Args.Num() > 3 ? FCString::Atof(*Args[3]) : 0.f);
				return;
			}
			if (Name.Equals(TEXT("PluginManager"), ESearchCase::IgnoreCase))
			{
				PersonalUIFrameTest::TogglePluginManager(World);
				return;
			}
			Open(World, Name);
		}));
}

TSharedPtr<SPersonalUIConfirm> Current()
{
	return Window;
}

void Close()
{
	if (EscapeId != INDEX_NONE)
	{
		FPersonalNewInterface::Unregister(EscapeId);
		EscapeId = INDEX_NONE;
	}
	if (const TSharedPtr<SConstraintCanvas> Layer = HostLayer.Pin(); Layer && Host)
	{
		Layer->RemoveSlot(Host.ToSharedRef());
	}
	Host.Reset();
	Window.Reset();
	HostLayer.Reset();
}

namespace
{
	/** The modal layer (above every other window, plugin windows included), with the new interface on in the world. */
	TSharedPtr<SConstraintCanvas> TestLayer(UWorld* World)
	{
		const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		const UPersonalNewInterfaceSubsystem* NewInterface = GI ? GI->GetSubsystem<UPersonalNewInterfaceSubsystem>() : nullptr;
		const TSharedPtr<SConstraintCanvas> Layer = NewInterface ? StaticCastSharedPtr<SConstraintCanvas>(NewInterface->GetModalLayer()) : nullptr;
		if (!FPersonalNewInterface::IsActive() || !Layer)
		{
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: the test windows need the new interface on in the world (personal.NewInterface 1)"));
			return nullptr;
		}
		return Layer;
	}

	/** A board window of stage B2 (Controls or Window): × and Escape close it. */
	bool OpenBoard(UWorld* World, const FString& BoardName, TFunction<TSharedRef<SWidget>(FSimpleDelegate)> MakeWindow)
	{
		const TSharedPtr<SConstraintCanvas> Layer = TestLayer(World);
		if (!Layer)
		{
			return false;
		}
		Close();
		auto CloseControls = [BoardName]
		{
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: test window '%s' closed"), *BoardName);
			Close();
		};
		Host = SNew(SPersonalUIModal)[MakeWindow(FSimpleDelegate::CreateLambda(CloseControls))];
		Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(1000)[Host.ToSharedRef()];
		HostLayer = Layer;
		FPersonalNewInterface::FEscapeWindow Escape;
		Escape.Group = FPersonalNewInterface::EEscapeGroup::PopupWindow;
		Escape.IsOpen = [] { return Host.IsValid(); };
		Escape.Close = CloseControls;
		Escape.ZOrder = [] { return 1000; };
		EscapeId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape));
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: test window '%s' open at %d%%"), *BoardName, PersonalUIScale::Step());
		return true;
	}
}

bool Open(UWorld* World, const FString& Name)
{
	if (Name.Equals(TEXT("Controls"), ESearchCase::IgnoreCase))
	{
		return OpenBoard(World, TEXT("Controls"), [](FSimpleDelegate OnClose) { return PersonalUIControlsTest::MakeWindow(OnClose); });
	}
	if (Name.Equals(TEXT("Window"), ESearchCase::IgnoreCase))
	{
		return OpenBoard(World, TEXT("Window"), [](FSimpleDelegate OnClose) { return PersonalUIWindowTest::MakeWindow(OnClose); });
	}
	const FPersonalUIConfirmForm* Form = FPersonalUIConfirmForm::Find(Name);
	if (!Form)
	{
		UE_LOG(LogTemp, Warning, TEXT("PersonalUI: no test window '%s' (ConfirmLogOff, ConfirmServer, ConfirmMessage, ConfirmDeletePage, Controls, Window, Frames, Pin, Front, Reset, PluginManager, or close)"), *Name);
		return false;
	}
	const TSharedPtr<SConstraintCanvas> Layer = TestLayer(World);
	if (!Layer)
	{
		return false;
	}
	Close();
	const FString FormName = Form->Name;
	Window = SNew(SPersonalUIConfirm)
		.Form(*Form)
		.OnAnswer(FOnPersonalUIConfirmAnswer::CreateLambda([FormName](const FString& Button)
		{
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: test window '%s' answered '%s' (%s)"), *FormName, *Button,
				Window ? *Window->GetAnswerSource() : TEXT("button"));
			Close();
		}));
	Host = SNew(SPersonalUIModal)[Window.ToSharedRef()];
	Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(1000)[Host.ToSharedRef()];
	HostLayer = Layer;
	FPersonalNewInterface::FEscapeWindow Escape;
	Escape.Group = FPersonalNewInterface::EEscapeGroup::PopupWindow;
	Escape.IsOpen = [] { return Window.IsValid(); };
	Escape.Close = [] { if (Window) Window->AnswerCancel(TEXT("escape")); };
	Escape.ZOrder = [] { return 1000; };
	EscapeId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape));
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: test window '%s' open at %d%%"), *FormName, PersonalUIScale::Step());
	return true;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Stage D3: a question from the client

namespace PersonalUIQuestion
{
namespace
{
	TSharedPtr<SPersonalUIConfirm> QuestionWindow;
	/** Run 2: the answered window's drop-down choice and field text, for its answer (the window is closed before the answer runs). */
	int32 AnsweredChoiceValue = 0;
	FString AnsweredInputValue;
	TSharedPtr<SWidget> QuestionHost;
	TWeakPtr<SConstraintCanvas> QuestionLayer;
	int32 QuestionEscapeId = INDEX_NONE;
	TWeakPtr<SConstraintCanvas> TestQuestionLayer;
}

void Close()
{
	if (QuestionEscapeId != INDEX_NONE)
	{
		FPersonalNewInterface::Unregister(QuestionEscapeId);
		QuestionEscapeId = INDEX_NONE;
	}
	if (const TSharedPtr<SConstraintCanvas> Layer = QuestionLayer.Pin(); Layer && QuestionHost)
	{
		Layer->RemoveSlot(QuestionHost.ToSharedRef());
	}
	QuestionHost.Reset();
	QuestionWindow.Reset();
	QuestionLayer.Reset();
}

TSharedPtr<SPersonalUIConfirm> Current()
{
	return QuestionWindow;
}

bool IsOpen()
{
	return QuestionWindow.IsValid() && QuestionLayer.IsValid();
}

void SetLayerForTests(TSharedPtr<SConstraintCanvas> Layer)
{
	TestQuestionLayer = Layer;
}

int32 AnsweredChoice()
{
	return AnsweredChoiceValue;
}

FString AnsweredInput()
{
	return AnsweredInputValue;
}

bool Ask(UWorld* World, const FPersonalUIConfirmForm& Form, TFunction<void(const FString& Button)> OnAnswer)
{
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	const UPersonalNewInterfaceSubsystem* NewInterface = GI ? GI->GetSubsystem<UPersonalNewInterfaceSubsystem>() : nullptr;
	TSharedPtr<SConstraintCanvas> Layer = NewInterface ? StaticCastSharedPtr<SConstraintCanvas>(NewInterface->GetModalLayer()) : nullptr;
	const bool bTestLayer = TestQuestionLayer.IsValid();
	if (bTestLayer)
	{
		Layer = TestQuestionLayer.Pin();
	}
	if ((!FPersonalNewInterface::IsActive() && !bTestLayer) || !Layer)
	{
		return false;
	}
	Close();
	const FString FormName = Form.Name;
	QuestionWindow = SNew(SPersonalUIConfirm)
		.Form(Form)
		.OnAnswer(FOnPersonalUIConfirmAnswer::CreateLambda([FormName, OnAnswer](const FString& Button)
		{
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: question '%s' answered '%s' (%s)"), *FormName, *Button,
				QuestionWindow ? *QuestionWindow->GetAnswerSource() : TEXT("button"));
			AnsweredChoiceValue = QuestionWindow ? QuestionWindow->GetChoice() : 0;
			AnsweredInputValue = QuestionWindow ? QuestionWindow->GetInput() : FString();
			Close();
			if (OnAnswer)
			{
				OnAnswer(Button);
			}
		}));
	QuestionHost = SNew(SPersonalUIModal)[QuestionWindow.ToSharedRef()];
	Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(1000)[QuestionHost.ToSharedRef()];
	QuestionLayer = Layer;
	FPersonalNewInterface::FEscapeWindow Escape;
	Escape.Group = FPersonalNewInterface::EEscapeGroup::PopupWindow;
	Escape.IsOpen = [] { return QuestionWindow.IsValid(); };
	Escape.Close = [] { if (QuestionWindow) QuestionWindow->AnswerCancel(TEXT("escape")); };
	Escape.ZOrder = [] { return 1000; };
	QuestionEscapeId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape));
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: question '%s' open at %d%%"), *FormName, PersonalUIScale::Step());
	return true;
}
}
