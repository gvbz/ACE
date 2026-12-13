#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIQuestsModel.h"

class FACESession;
struct FACEWorldObject;
class SPersonalUIQuestsPage;
class UACEClientSubsystem;
class UACEUIGameplayBinder;
struct FPersonalUIConfirmForm;
enum class EPersonalUIQuestsPage : uint8;

/** A field of a journal page. */
enum class EPersonalUIJournalField : uint8
{
	Title,
	Label,
	Notes,
	Location,
};

/**
 * New interface, stage E3: the Quests section's pages in the game (decided by gvbz on the decision sheet and in prompt E3 1b,
 * 2026-11-27).
 * - Reads the contracts, the carried books and the open book from the client a few times a second while a page is open, and hands
 *   every page the snapshot when it changed.
 * - Contracts: the selection per window (the first contract when the page opens; kept while the window is open); the order is
 *   retail's (a click on a column head sorts by it, a second click reverses); Abandon asks first and then sends retail's abandon.
 * - Journal: the client's own journal file, the same one retail's journal reads and writes (Saved/Journal); saved as the player
 *   types; retail's journal reads the file again after every write. Search filters as typed; Record writes the position as
 *   retail's Add; Move Page Up and Down move the selected page in the file's order; Delete asks first.
 * - Books: the carried books and notes, and the open book when it is not carried (a book in the world); the shown page is sent
 *   only when it changed, at the decided moments (the text area loses the keyboard, the page or book is switched, the page or
 *   section is left, the window closes); New Page and Delete Page (which asks first) within the book's and the server's rules.
 * - Takes over retail's Quests panel (Contracts, Journal, Page List) and its book window while the new interface is on.
 * Console: personal.UI.Quests (see the command's help).
 */
namespace PersonalUIQuests
{
	/** Where the client comes from (the new interface's subsystem sets it). */
	void SetClientSource(TFunction<UACEClientSubsystem*()> Source);
	/** Once a frame: reads the client while a page is open, feeds the pages, keeps the journal's file and the open book in step. */
	void Tick(float DeltaTime);
	TSharedRef<SPersonalUIQuestsPage> MakePage(const FString& WindowId, EPersonalUIQuestsPage Page);
	TArray<TSharedRef<SPersonalUIQuestsPage>> Pages();
	const FPersonalUIQuestsSnapshot& Current();
	/** Reads the client now (false: not in the world, or a made-up snapshot shows). */
	bool ReadNow();
	/** The books and notes in packs (the main pack first, then each side pack in order), as the Book dropdown lists them. */
	TArray<FPersonalUIBookItem> BooksFromPacks(const TArray<TArray<FACEWorldObject>>& Packs);

	// --- Contracts ---------------------------------------------------------------------------------------------------------------
	/** The contracts in the list's order (retail's order, or the column clicked). */
	TArray<FPersonalUIContract> SortedContracts();
	EPersonalUIContractSort SortColumn();
	bool IsSortReversed();
	/** A click on a column head. */
	void ClickHead(EPersonalUIContractSort Column, const TCHAR* Source);
	/** The selection, per window, kept while the window is open (0: none yet). */
	int32 SelectedContract(const FString& WindowId);
	void SetSelectedContract(const FString& WindowId, int32 ContractId);
	/** Abandon <contract>? (Cancel, Abandon); Abandon sends retail's abandon. False when it cannot be asked. */
	bool AskAbandon(int32 ContractId, const TCHAR* Source);
	FPersonalUIConfirmForm AbandonForm(const FString& Name);

	// --- Journal -----------------------------------------------------------------------------------------------------------------
	/** Reads the journal's file when it is another character's, or when it changed on disk. True when the pages changed. */
	bool LoadJournal();
	const TArray<FPersonalUIJournalPage>& JournalPages();
	/** Every change counts up (the pages rebuild what differs). */
	int32 JournalVersion();
	/** The file read and written (empty: no character). */
	FString JournalPath();
	/** The selected page's place in the file. */
	int32 JournalSelected();
	void SelectJournalPage(int32 Index, const TCHAR* Source);
	/** The pages the list shows (their places in the file). */
	TArray<int32> JournalShown();
	const FString& JournalSearch();
	/** The search as typed: the list shows the matching pages; the selection moves to the first shown when it is not shown. */
	void SetJournalSearch(const FString& Text, const TCHAR* Source);
	/** Reset: clears the field and the filter. */
	void ResetJournalSearch(const TCHAR* Source);
	/** A field of the selected page as typed (cut to retail's limit); saved at once. */
	void EditJournal(EPersonalUIJournalField Field, const FString& Text, const TCHAR* Source);
	/** New: an empty page at the end, selected (the search is cleared so it shows); saved. */
	void NewJournalPage(const TCHAR* Source);
	/** Delete <page title>? (Cancel, Delete); Delete removes the selected page (the last one leaves one blank page). */
	bool AskDeleteJournalPage(const TCHAR* Source);
	FPersonalUIConfirmForm DeleteJournalForm(const FPersonalUIJournalPage& Page, int32 Index);
	/** Move Page Up (-1) or Down (1): the selected page one place in the file's order; false at the ends. */
	bool MoveJournalPage(int32 Delta, const TCHAR* Source);
	bool CanMoveJournalPage(int32 Delta);
	/** Record: the character's position in Location, as retail's Add writes it. */
	bool RecordLocation(const TCHAR* Source);

	// --- Books -------------------------------------------------------------------------------------------------------------------
	/** The book the page shows: the open one, else the one last chosen if it is carried, else the first carried; 0: none. */
	int32 ShownBook();
	/** The Book dropdown: the shown page is sent first when it changed; the other book is asked for. */
	void SelectBook(int32 Guid, const TCHAR* Source);
	/** The Page dropdown: the shown page is sent first when it changed. */
	void SelectBookPage(int32 PageIndex, const TCHAR* Source);
	/** The text area as typed: the session keeps it (cut at the page's limit); nothing is sent yet. False on a page that cannot be changed. */
	bool TypeBookText(const FString& Text, const TCHAR* Source);
	/** A save moment: the shown page is sent when it changed; false when nothing was sent. */
	bool SaveBookText(const TCHAR* Source);
	/** New Page: below the book's limit only. */
	bool AddBookPage(const TCHAR* Source);
	/** Delete Page <n>? (Cancel, Delete); Delete deletes the shown page. False on a page the player may not delete. */
	bool AskDeleteBookPage(const TCHAR* Source);
	FPersonalUIConfirmForm DeleteBookPageForm(int32 PageIndex);
	/** The icons of a book in the dropdown's slot (the Backpack's pictures). */
	FPersonalUIBackpackIcons BookIcons(const FPersonalUIBookItem& Book);

	// --- The question --------------------------------------------------------------------------------------------------------------
	bool IsQuestionOpen();
	/** The open question's answer (its button: Abandon, Delete, Cancel; or escape, close); false when none is open. */
	bool AnswerQuestion(const FString& Answer);

	// --- The takeover ------------------------------------------------------------------------------------------------------------
	/**
	 * Retail's Quests panel (QuestManagementPanel_Field: Contracts, Journal, Page List) opens the new pages: a tab opens its page
	 * (Page List: Journal); none (the toolbar's quill) brings a window on the section to the front, else opens it on Contracts.
	 * Retail's book window (BookPanel_Field: a book used, opened by the server) opens Books with that book. Once; tests may call
	 * it again.
	 */
	void RegisterTakeover();
	void UnregisterTakeover();
	int32 PageForRetailTab(const FString& Tab);

	/** The log line. */
	FString Describe();

	// --- Tests -------------------------------------------------------------------------------------------------------------------
	/** What the pages and the actions do with the world, instead of the client. */
	struct FEnv
	{
		/** The session whose open book the Books page shows and writes (null: none). */
		TFunction<FACESession*()> Session;
		/** Asks the server for a book (BookData). */
		TFunction<void(int32 Guid)> OpenBook;
		TFunction<void(int32 ContractId)> SendAbandon;
		TFunction<void(const FString&)> Chat;
		TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> Ask;
		/** The character's cell and place (false: none). */
		TFunction<bool(uint32& Cell, FVector3f& Location)> Position;
		/** The journal's file (empty: no character). */
		TFunction<FString()> JournalPath;
		/** After the journal's file was written: retail's journal reads it again. */
		TFunction<void()> JournalWritten;
		TFunction<FPersonalUIBackpackIcons(const FPersonalUIBookItem&)> Icons;
	};
	/** Tests: the world from here (null: the client). */
	void SetEnvForTests(const FEnv* Env);
	/** Tests: shows a made-up snapshot on every page and stops reading the client until null (the open book is still read from the env's session). */
	void SetSnapshotForTests(const FPersonalUIQuestsSnapshot* Snapshot);
	/** Tests: forget the journal read, the sort, the selections and the books chosen. */
	void ResetForTests();
}
