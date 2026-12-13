#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUICommunityModel.h"

class SPersonalUICommunityPage;
class UACEClientSubsystem;
struct FPersonalUIConfirmForm;
struct FACESquelchEntry;
enum class EPersonalUICommunityPage : uint8;

/**
 * New interface, stage E4: the Community section's pages in the game (decided by gvbz on the decision sheet, 2026-11-27).
 * - Reads the allegiance, the fellowship, the friends, the squelches, the world selection and the six character options from the
 *   client a few times a second while a page is open, and hands every page the snapshot when it changed.
 * - Each button acts on what retail's acts on (the player selected in the world, or the row selected in the page's list) and is
 *   available when retail's is. Break and Friends' Remove ask first; nothing else asks.
 * - While an Allegiance or Fellowship page is open the server is asked for its updates, as retail's panel asks while its page shows.
 * - Takes over retail's social panel (Allegiance, Fellowship, Friends, Squelch) while the new interface is on.
 * Console: personal.UI.Community (see the command's help).
 */
namespace PersonalUICommunity
{
	void SetClientSource(TFunction<UACEClientSubsystem*()> Source);
	void Tick(float DeltaTime);
	TSharedRef<SPersonalUICommunityPage> MakePage(const FString& WindowId, EPersonalUICommunityPage Page);
	TArray<TSharedRef<SPersonalUICommunityPage>> Pages();
	const FPersonalUICommunitySnapshot& Current();
	bool ReadNow();
	/** The squelch list as the page shows it, from the session's list (read from the server's SetSquelchDB). */
	TArray<FPersonalUISquelch> SquelchesFrom(const TArray<FACESquelchEntry>& Entries);

	// --- Allegiance ----------------------------------------------------------------------------------------------------------
	/**
	 * Swear: asks retail's question (Do you wish to swear to <name>?, from the DAT string table; No, Yes), then Yes sends retail's
	 * swear to the player selected in the world when it was clicked. 2026-11-28: it asked nothing before.
	 */
	bool Swear(const TCHAR* Source);
	FPersonalUIConfirmForm SwearForm(const FString& Target);
	/** Break allegiance with <patron>? (Cancel, Break); Break sends retail's break with the patron. */
	bool AskBreak(const TCHAR* Source);
	FPersonalUIConfirmForm BreakForm(const FString& Patron);
	/** Kick: asks retail's question (Are you sure you wish to kick <name> from your allegiance?; No, Yes), then Yes sends retail's break with the vassal. */
	bool Kick(int32 VassalGuid, const TCHAR* Source);
	FPersonalUIConfirmForm KickForm(const FString& Vassal);

	// --- Fellowship ----------------------------------------------------------------------------------------------------------
	bool Create(const FString& Typed, const TCHAR* Source);
	bool Quit(const TCHAR* Source);
	bool ToggleOpen(const TCHAR* Source);
	bool Recruit(const TCHAR* Source);
	bool Dismiss(int32 FellowGuid, const TCHAR* Source);
	bool MakeLeader(int32 FellowGuid, const TCHAR* Source);
	bool Disband(const TCHAR* Source);

	/** A check box: the character option set to this value, as retail's panel sets it. */
	void SetOption(int32 Option, bool bOn, const TCHAR* Source);

	// --- Friends and Squelch -------------------------------------------------------------------------------------------------
	/** Send Tell: /tell <name>, in the chat input, which gets the keyboard. */
	bool Tell(int32 FriendGuid, const TCHAR* Source);
	/** Remove <name> from your friends? (Cancel, Remove); Remove sends retail's remove. */
	bool AskRemoveFriend(int32 FriendGuid, const TCHAR* Source);
	FPersonalUIConfirmForm RemoveFriendForm(const FString& Name);
	bool AddFriend(const FString& Typed, const TCHAR* Source);
	bool RemoveSquelch(int32 Guid, const FString& Name, const TCHAR* Source);
	bool SquelchCharacter(const FString& Typed, const TCHAR* Source);
	bool SquelchAccount(const FString& Typed, const TCHAR* Source);

	// --- Selections, per window (nothing selected when a page opens; kept while it shows) ------------------------------------------
	int32 SelectedVassal(const FString& WindowId);
	int32 SelectedFellow(const FString& WindowId);
	int32 SelectedFriend(const FString& WindowId);
	/** A squelch entry: its id and name together (an account squelch has no character id). */
	TPair<int32, FString> SelectedSquelch(const FString& WindowId);
	void SelectVassal(const FString& WindowId, int32 Guid);
	void SelectFellow(const FString& WindowId, int32 Guid);
	void SelectFriend(const FString& WindowId, int32 Guid);
	void SelectSquelch(const FString& WindowId, int32 Guid, const FString& Name);
	/** A page of a window was built: its list's selection starts empty. */
	void ClearSelection(const FString& WindowId, EPersonalUICommunityPage Page);

	// --- The question --------------------------------------------------------------------------------------------------------
	bool IsQuestionOpen();
	bool AnswerQuestion(const FString& Answer);

	// --- The takeover --------------------------------------------------------------------------------------------------------
	/**
	 * Retail's social panel (SocialPanel_Field: AllegiancePage, FellowshipPage, FriendsPage, SquelchPage): a tab opens its page;
	 * none (the toolbar's button) brings a window on Community to the front, else opens it on its key page (Fellowship).
	 */
	void RegisterTakeover();
	void UnregisterTakeover();
	int32 PageForRetailTab(const FString& Tab);

	FString Describe();

	// --- Tests ---------------------------------------------------------------------------------------------------------------
	struct FEnv
	{
		TFunction<void(const FString&)> Chat;
		TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> Ask;
		TFunction<void(int32 Guid)> SendSwear;
		TFunction<void(int32 Guid)> SendBreak;
		TFunction<void(const FString& Name, bool bShareXP)> SendCreate;
		TFunction<void(bool bDisband)> SendQuit;
		TFunction<void(int32 Guid)> SendDismiss;
		TFunction<void(int32 Guid)> SendRecruit;
		TFunction<void(int32 Guid)> SendLeader;
		TFunction<void(bool bOpen)> SendOpenness;
		TFunction<void(int32 Option, bool bOn)> SendOption;
		TFunction<void(const FString& Name)> SendAddFriend;
		TFunction<void(int32 Guid)> SendRemoveFriend;
		/** A squelch on (bOn) or off: an account's by name, a character's by id and name (id 0: the server finds the name). */
		TFunction<void(bool bAccount, bool bOn, int32 Guid, const FString& Name)> SendSquelch;
		/** Puts the text in the chat input and gives it the keyboard. */
		TFunction<void(const FString& Text)> StartTell;
		/** Asks the server for the allegiance's (bAllegiance) or the fellowship's updates while a page shows them, or stops them. */
		TFunction<void(bool bAllegiance, bool bOpen)> SendUpdateRequest;
	};
	void SetEnvForTests(const FEnv* Env);
	void SetSnapshotForTests(const FPersonalUICommunitySnapshot* Snapshot);
	void ResetForTests();
}
