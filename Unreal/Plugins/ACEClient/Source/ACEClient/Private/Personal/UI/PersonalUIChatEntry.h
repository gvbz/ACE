#pragma once

#include "CoreMinimal.h"
#include "UI/ACEChatEntry.h"
#include "PersonalUIChatEntry.generated.h"

/**
 * New interface, own chat windows: the own chat input. A subclass of Thwargle's chat entry, so it keeps his history (Up and Down, 100
 * lines) and his reply expansion while typing (/r, /rp, /reply, /mr and /pr become @tell Name, after a space). What differs:
 * - Toggle Chat Entry pressed in it leaves the own input (his toggle only knows his own entries, which are hidden);
 * - Escape leaves the own input and keeps what was typed, as the other own inputs (fixes A);
 * - Enter sends through the own window (PersonalUIChat::SendFromInput), which keeps or gives up the keyboard by his stay-in-chat option;
 * - no frame of its own (the standard input's box is drawn around it) and the chat text's height, as his.
 * Build 2: one per chat window (0 the main window, 1 to 4 the chat windows), each with its own history; it sends with its window as the
 * source.
 */
UCLASS()
class UPersonalChatEntry : public UACEChatEntry
{
	GENERATED_BODY()

public:
	void Setup(UACEUIGameplayBinder* InBinder, int32 InWindow = 0);
	int32 GetWindow() const { return Window; }
	/** The text's height: the chat font's line height in screen pixels at an Interface Scale step. */
	void SetLineHeightPx(int32 LineHeightPx, int32 Step);
	/** The editable text box (null before the widget is made). */
	TSharedPtr<SWidget> Editable() const;
	bool IsFocused() const;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	/** The chat window the input is in. */
	int32 Window = 0;
	FReply HandleOwnKey(const FGeometry& Geometry, const FKeyEvent& Event);
	UFUNCTION()
	void HandleCommitted(const FText& Value, ETextCommit::Type Method);
};
