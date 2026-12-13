#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SBox;
class SConstraintCanvas;
class SPersonalUIButton;
class SPersonalUIWindow;

/** New interface: a ConfirmWindow form from the palette's ConfirmWindow card. */
struct FPersonalUIConfirmForm
{
	FString Name;
	bool bFullFrame = false;
	/** Empty: no title bar (questions and messages from the server). */
	FString Title;
	/** Rich text: <Name>...</> is a name (ink-name). */
	FString Text;
	TArray<FString> Buttons;
	/** What Escape and the close button answer. */
	FString Cancel;
	/** Run 2 (Keybinds, 2026-11-29): a drop-down under the text (Choices, the one chosen at first), or a text field (bInput, Input). */
	TArray<FString> Choices;
	int32 Choice = 0;
	bool bInput = false;
	FString Input;

	/**
	 * Stage E5 (gvbz, 2026-11-28): the buttons as the window shows them, left to right. The accepting button is at the left and the
	 * cancelling one (Cancel) at the right, whatever order Buttons gives. What each button answers does not change.
	 */
	TArray<FString> ShownButtons() const;

	/** The four test forms: ConfirmLogOff, ConfirmServer, ConfirmMessage, ConfirmDeletePage. */
	static TConstArrayView<FPersonalUIConfirmForm> TestForms();
	static const FPersonalUIConfirmForm* Find(const FString& Name);
};

DECLARE_DELEGATE_OneParam(FOnPersonalUIConfirmAnswer, const FString& /*Button*/);

/**
 * ConfirmWindow: a window (thin or full frame, with or without a title bar) with text centered and wrapped inside the body and
 * the buttons centered at the bottom. Escape and the close button answer Cancel (or No, or OK). Built at the active Interface
 * Scale step; rebuilt when the step changes.
 */
class SPersonalUIConfirm : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIConfirm) {}
		SLATE_ARGUMENT(FPersonalUIConfirmForm, Form)
		SLATE_EVENT(FOnPersonalUIConfirmAnswer, OnAnswer)
	SLATE_END_ARGS()

	virtual ~SPersonalUIConfirm() override;
	void Construct(const FArguments& InArgs);

	const FPersonalUIConfirmForm& GetForm() const { return Form; }
	/** Source: which input answered, for the log line: button, escape or close. */
	void Answer(const FString& Button, const TCHAR* Source = TEXT("button"));
	/** Escape (the key on the window, or the Escape order) and the close button answer Cancel (or No, or OK). */
	void AnswerCancel(const TCHAR* Source = TEXT("escape")) { Answer(Form.Cancel, Source); }
	void AnswerClose() { AnswerCancel(TEXT("close")); }
	/** Which input gave the last answer: button, escape or close (empty before the first). */
	const FString& GetAnswerSource() const { return AnswerSource; }

	// Pieces, for the layout check.
	TSharedPtr<SPersonalUIWindow> GetWindow() const { return Window; }
	TSharedPtr<SWidget> GetTextBox() const { return TextBox; }
	const TArray<TSharedPtr<SPersonalUIButton>>& GetButtons() const { return Buttons; }
	/** Run 2: the drop-down's choice and the field's text (the form's own when there is none). */
	int32 GetChoice() const { return Chosen; }
	FString GetInput() const;
	TSharedPtr<class SPersonalUISelect> GetChoiceBox() const { return ChoiceBox; }
	TSharedPtr<class SPersonalUITextInput> GetInputBox() const { return InputBox; }

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void Build();

	FPersonalUIConfirmForm Form;
	FString AnswerSource;
	FOnPersonalUIConfirmAnswer OnAnswer;
	FDelegateHandle ScaleChanged;
	TSharedPtr<SPersonalUIWindow> Window;
	TSharedPtr<SWidget> TextBox;
	TArray<TSharedPtr<SPersonalUIButton>> Buttons;
	TSharedPtr<class SPersonalUISelect> ChoiceBox;
	TSharedPtr<class SPersonalUITextInput> InputBox;
	int32 Chosen = 0;
};

/**
 * A modal layer: covers the whole screen, takes every click so nothing behind it can be clicked, stops the world's hover
 * tooltip and highlight everywhere (PersonalUIHit), and shows its window in the middle at the Interface Scale step
 * (SPersonalUIScaler), on whole pixels. Outside the window the camera buttons go on to the game (PersonalUIModalCamera).
 */
class SPersonalUIModal : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIModal) {}
		SLATE_DEFAULT_SLOT(FArguments, Content)
	SLATE_END_ARGS()

	virtual ~SPersonalUIModal() override;
	void Construct(const FArguments& InArgs);

	/** Modal layers that exist now. */
	static int32 NumOpen();
	/** The point (desktop pixels) is on the window, as last painted. */
	bool IsOverWindow(FVector2D Absolute) const;

	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent& Event) override;
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) override { return FReply::Unhandled(); }
	virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(EMouseCursor::Default); }

private:
	TSharedPtr<SWidget> Window;
};

/**
 * Stage D3: a question from the client in a ConfirmWindow on the modal layer (the Backpack's Drop Multiple Items? and Give All):
 * the window in the middle of the screen, Escape and the close button answer the form's Cancel. One question at a time.
 */
namespace PersonalUIQuestion
{
	/** Opens it; false (and OnAnswer never called) when the new interface's modal layer is not there. */
	bool Ask(UWorld* World, const FPersonalUIConfirmForm& Form, TFunction<void(const FString& Button)> OnAnswer);
	void Close();
	TSharedPtr<SPersonalUIConfirm> Current();
	/** A question is shown now: its window and its layer still there (a logout removes the layer without answering). */
	bool IsOpen();
	/** Tests: the layer questions open on in place of the new interface's modal layer; null: the modal layer. */
	void SetLayerForTests(TSharedPtr<SConstraintCanvas> Layer);
	/** Run 2: in an answer, the drop-down's choice and the field's text the window had when it was answered. */
	int32 AnsweredChoice();
	FString AnsweredInput();
}

/** personal.UI.Test: the test windows on the new interface's layer (not connected to the game until stage G). */
namespace PersonalUITest
{
	/** Opens a test form in the middle of the screen; false with a log line when it cannot. */
	bool Open(UWorld* World, const FString& Name);
	void Close();
	/** The open test window, if any. */
	TSharedPtr<SPersonalUIConfirm> Current();
}
