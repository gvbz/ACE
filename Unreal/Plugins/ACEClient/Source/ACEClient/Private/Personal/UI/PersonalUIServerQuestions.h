#pragma once

#include "CoreMinimal.h"

class UACEUIGameplayBinder;
struct FACEWorldObject;
struct FPersonalUIConfirmForm;

/**
 * New interface, stage G (2026-11-30): the questions the server asks, in the new question window (ConfirmWindow on the modal
 * layer, as the client's own questions) in place of retail's boxes. One marked line each in the binder:
 * - server confirmations (RefreshServerConfirmation; the same box retail uses for its own local questions: swearing or breaking
 *   allegiance, the house payment, resigning a chess game, /die, abandoning a house): Yes and No;
 * - the mana stone question (ShowManaStoneConfirmation): Yes and No;
 * - server popups (RefreshServerPopup): OK.
 * The accepting button at the left, the cancelling one at the right (FPersonalUIConfirmForm::ShownButtons); Escape and the close
 * button answer No (or OK). Every answer goes through retail's own step, so the server gets exactly what retail sends.
 * Retail's order holds: a confirmation or the mana stone question first, a popup after them. A question of the client's own (the
 * Backpack's, a page's) that is open is never replaced: the server's waits until it is answered.
 */
namespace PersonalUIServerQuestions
{
	enum class EKind : uint8
	{
		None,
		Confirmation,
		ManaStone,
		Popup,
	};

	/** Called by the takeover each tick (retail calls its refresh every tick). */
	void RefreshConfirmation(UACEUIGameplayBinder* Binder);
	void AskManaStone(UACEUIGameplayBinder* Binder, int32 Source, const FACEWorldObject& Target);
	void RefreshPopup(UACEUIGameplayBinder* Binder);

	/** The forms (tests and the log). */
	FPersonalUIConfirmForm ConfirmationForm(const FString& Prompt);
	/**
	 * Housing windows (plan 45, standards 3.9): the client's house questions (retail's local confirmation, its own words) with a title and
	 * their own buttons: Buy House and Cancel; Pay Maintenance and Cancel. Escape and the close button answer Cancel.
	 */
	const TCHAR* HouseBuyText();
	const TCHAR* HouseMaintenanceText();
	FPersonalUIConfirmForm HouseForm(bool bBuy);
	FPersonalUIConfirmForm ManaStoneForm(const FString& ItemName);
	FPersonalUIConfirmForm PopupForm(const FString& Message);
	/** The mana stone question's text, as retail's (without its leading empty line). */
	FString ManaStoneText(const FString& ItemName);

	/** What the own question window shows now (None: no server question). */
	EKind Shown();
	/** Logging out or the new interface off: the server's question closes (unanswered; it is asked again next time). */
	void Reset();
	/** Tests: the question window as the server's question (World null: the window's layer is the test's). */
	void SetWorldForTests(UWorld* World);
	/** Tests: the question asked here in place of the window (null: the window); the last form asked. */
	void SetAskForTests(TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> Ask);
	FPersonalUIConfirmForm LastFormForTests();
}
