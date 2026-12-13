// New interface, own chat windows: the own chat input (PersonalUIChatEntry.h).
#include "Personal/UI/PersonalUIChatEntry.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIControls.h"
#include "ACEInputBindings.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableTextBox.h"

void UPersonalChatEntry::Setup(UACEUIGameplayBinder* InBinder, int32 InWindow)
{
	Window = InWindow;
	InitializeChat(InBinder);
	SetHintText(FText::GetEmpty());
	// No frame of its own: the standard input's box is drawn around it. The style stays on the widget (Slate keeps its address).
	FSlateBrush Clear;
	Clear.DrawAs = ESlateBrushDrawType::NoDrawType;
	WidgetStyle.BackgroundImageNormal = Clear;
	WidgetStyle.BackgroundImageHovered = Clear;
	WidgetStyle.BackgroundImageFocused = Clear;
	WidgetStyle.BackgroundImageReadOnly = Clear;
	WidgetStyle.Padding = FMargin(0.f);
	WidgetStyle.TextStyle.SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 9));
	WidgetStyle.TextStyle.ColorAndOpacity = FSlateColor(PersonalUIText::Ink());
	SetWidgetStyle(WidgetStyle);
	// The own window keeps or gives up the keyboard after a send, by his stay-in-chat option.
	SetClearKeyboardFocusOnCommit(false);
	OnTextCommitted.AddUniqueDynamic(this, &UPersonalChatEntry::HandleCommitted);
}

void UPersonalChatEntry::SetLineHeightPx(int32 LineHeightPx, int32 Step)
{
	// As his entries (RefreshChatEntryLayouts): the engine font at the chat font's line height. Inside the window's scaler a font of
	// S units is S / 0.75 * step / 100 pixels high.
	const float Points = FMath::Max(1.f, float(LineHeightPx) * .75f * 100.f / float(FMath::Max(1, Step)));
	if (!FMath::IsNearlyEqual(float(WidgetStyle.TextStyle.Font.Size), Points))
	{
		WidgetStyle.TextStyle.Font.Size = Points;
		SetWidgetStyle(WidgetStyle);
	}
}

TSharedPtr<SWidget> UPersonalChatEntry::Editable() const
{
	return MyEditableTextBlock;
}

bool UPersonalChatEntry::IsFocused() const
{
	return MyEditableTextBlock && (MyEditableTextBlock->HasKeyboardFocus() || MyEditableTextBlock->HasFocusedDescendants());
}

TSharedRef<SWidget> UPersonalChatEntry::RebuildWidget()
{
	const TSharedRef<SWidget> Widget = Super::RebuildWidget();
	MyEditableTextBlock->SetOnKeyDownHandler(FOnKeyDown::CreateUObject(this, &UPersonalChatEntry::HandleOwnKey));
	return Widget;
}

FReply UPersonalChatEntry::HandleOwnKey(const FGeometry& Geometry, const FKeyEvent& Event)
{
	const PersonalUIChat::FSource& S = PersonalUIChat::Source();
	const FInputChord Chord(Event.GetKey(), Event.IsShiftDown(), Event.IsControlDown(), Event.IsAltDown(), Event.IsCommandDown());
	if (!ACEInputBindings::IsEditing() && ACEInputBindings::Matches(ACEInputBindings::Action(TEXT("ToggleChat")), Chord, S.Player ? S.Player() : nullptr))
	{
		// Toggle Chat Entry in the own input: back to the game, the draft and the caret kept.
		if (!Event.IsRepeat())
		{
			PersonalUIChat::LeaveInput(TEXT("Toggle Chat Entry"), Window);
		}
		return FReply::Handled();
	}
	if (Event.GetKey() == EKeys::Escape)
	{
		// Fixes A (gvbz, 2026-12-03): Escape leaves the input and keeps what was typed, as the other own inputs (SPersonalUITextInput).
		if (!Event.IsRepeat())
		{
			PersonalUIChat::LeaveInput(TEXT("Escape"), Window);
		}
		return FReply::Handled();
	}
	// His history keys.
	return HandleChatKey(Geometry, Event);
}

void UPersonalChatEntry::HandleCommitted(const FText& Value, ETextCommit::Type Method)
{
	if (Method == ETextCommit::OnEnter)
	{
		PersonalUIChat::SendFromInput(TEXT("Enter"), Window);
	}
}
