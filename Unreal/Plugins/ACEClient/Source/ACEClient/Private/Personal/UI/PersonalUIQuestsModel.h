#pragma once

#include "CoreMinimal.h"

/** How a contract's status is drawn (the card): green for In Progress, ink for a count, muted for Available and Done. */
enum class EPersonalUIContractTone : uint8
{
	Ink,
	Progress,
	Muted,
};

/** One contract as the client has it (its tracker entry and the DAT's contract table), for the model. */
struct FPersonalUIContractSource
{
	int32 Id = 0;
	int32 Stage = 0;
	/** Seconds left when the entry was received (0: no timer). */
	double TimeWhenDone = 0.0;
	double TimeWhenRepeats = 0.0;
	/** Seconds since the entry was received (the timers count down from then). */
	double Elapsed = 0.0;
	/** The DAT has the contract. */
	bool bInfo = false;
	FString Name;
	FString Description;
	FString DescriptionProgress;
	FString NameNPCStart;
	FString QuestFlagRepeatTime;
	uint32 CellNPCStart = 0;
	FVector3f OriginNPCStart = FVector3f::ZeroVector;
	uint32 CellQuestArea = 0;
	FVector3f OriginQuestArea = FVector3f::ZeroVector;
};

/** One contract as the Contracts page shows it. */
struct FPersonalUIContract
{
	int32 Id = 0;
	FString Name;
	FString Status;
	EPersonalUIContractTone Tone = EPersonalUIContractTone::Ink;
	FString Contact;
	FString ContactLocation;
	FString QuestArea;
	/**
	 * Map build 2: the two places as map points (Waypoint's coordinates), with the dungeon's landblock when the place lies indoors;
	 * the texts above are Waypoint's text of these points. Not set (the text is -) when the contract has no such place.
	 */
	bool bContactPoint = false;
	FVector2D ContactPoint = FVector2D::ZeroVector;
	uint32 ContactDungeon = 0;
	bool bAreaPoint = false;
	FVector2D AreaPoint = FVector2D::ZeroVector;
	uint32 AreaDungeon = 0;
	FString Timing;
	FString Text;
	/** Retail's status sort: the shown text, with a running repeat timer sorted as Done and then by the time left. */
	FString SortStatus;
	double RepeatLeft = 0.0;

	bool operator==(const FPersonalUIContract& Other) const = default;
};

/** The column the contract list is sorted by. */
enum class EPersonalUIContractSort : uint8
{
	Name,
	Status,
};

/** A book or note in the Book dropdown: a carried one, or the open one that is not carried (a book in the world). */
struct FPersonalUIBookItem
{
	int32 Guid = 0;
	FString Name;
	bool bCarried = true;
	/** The icon as the Backpack draws the item. */
	int32 IconId = 0;
	int32 OverlayId = 0;
	int32 UnderlayId = 0;
	int32 Effects = 0;
	int32 ItemType = 0;
	int32 Structure = 0;
	int32 MaxStructure = 0;

	bool operator==(const FPersonalUIBookItem& Other) const = default;
};

/** The open book (the client keeps one at a time), as the Books page shows it. */
struct FPersonalUIOpenBook
{
	bool bOpen = false;
	int32 Guid = 0;
	int32 MaxPages = 0;
	int32 NumPages = 0;
	int32 MaxChars = 0;
	int32 CurrentPage = 0;
	/** The shown page's text (the text being typed, else the server's); empty while it has not arrived. */
	FString Text;
	bool bTextKnown = false;
	/** The page's author as the server names it (empty for most books from the world). */
	FString Author;
	/** The client's own rule (FACESession::CanEditBookPage): the player wrote the page, or the book ignores authors. */
	bool bCanChange = false;
	/** The server's delete rule as the client knows it: the player wrote the page, or the book ignores authors. */
	bool bCanDelete = false;
	/** A change, an add or a delete waits for the server's answer. */
	bool bWritePending = false;
	/** The book must be closed and opened again (an unconfirmed write). */
	bool bRefreshRequired = false;
	/**
	 * The writing form shows (Quests_BooksWritable): the book is carried (the server writes only books in the player's packs) and
	 * the player can add a page or may change one of its pages. Any other book shows the reading form.
	 */
	bool bWritable = false;

	bool operator==(const FPersonalUIOpenBook& Other) const = default;
};

/** What the Quests pages show from the client (the journal is the client's own file: see PersonalUIQuests::Journal). */
struct FPersonalUIQuestsSnapshot
{
	bool bValid = false;
	/** In retail's first order (by name, then id). */
	TArray<FPersonalUIContract> Contracts;
	/** The carried books and notes (the main pack, then each side pack, in pack order), then the open book if it is not carried. */
	TArray<FPersonalUIBookItem> Books;
	FPersonalUIOpenBook Book;

	bool operator==(const FPersonalUIQuestsSnapshot& Other) const = default;
	const FPersonalUIContract* FindContract(int32 Id) const;
	const FPersonalUIBookItem* FindBook(int32 Guid) const;
};

/** One page of the client's journal (retail's FJournalPage). The timer is kept as read and is not shown. */
struct FPersonalUIJournalPage
{
	FString Label;
	FString Title;
	FString Notes;
	FString Location;
	double Days = 0.0;
	double Hours = 0.0;
	double Minutes = 0.0;
	double TimerEnd = 0.0;

	bool operator==(const FPersonalUIJournalPage& Other) const = default;
};

/**
 * New interface, stage E3: the Quests section's rules, as retail applies them in this client (v166), with gvbz's decisions of
 * 2026-11-27 (prompt E3 1b). No Slate here, so the tests can run every rule on made-up data.
 */
namespace PersonalUIQuestsModel
{
	// --- Contracts (retail: ACEUIGameplayBinder_Social.cpp) --------------------------------------------------------------------

	/** Retail's DeltaTimeToString: 30-day months, zero units left out, seconds always (1mo 1d 5s). */
	FString RepeatTime(double Seconds);
	/** A countdown as retail's timing line writes it: 0d 00:59:00. */
	FString Countdown(double Seconds);
	/**
	 * A cell and origin as coordinates with two decimals (22.25S, 6.28E); - with no cell. Map build 2: Waypoint's math and text
	 * (ACEWaypoint::Coordinates and Format), as everywhere; retail's contract page formula was 0.05 (12 m) off it.
	 */
	FString Coordinates(uint32 Cell, const FVector3f& Origin);
	/** The same place as a map point, and the dungeon's landblock when the cell is indoors. False with no cell. */
	bool Place(uint32 Cell, const FVector3f& Origin, FVector2D& OutPoint, uint32& OutDungeon);
	/** Retail's status words and the count form (the DAT's progress text with stage - 4 put in). */
	FString StatusText(const FPersonalUIContractSource& S);
	EPersonalUIContractTone Tone(const FString& Status, int32 Stage);
	/** The card's timing: Not Timed, else retail's Time left: and Available in:. */
	FString TimingText(const FPersonalUIContractSource& S);
	FPersonalUIContract MakeContract(const FPersonalUIContractSource& S);
	/** Retail's order: by name (or by status, then name), then id; reversed as asked. */
	void Sort(TArray<FPersonalUIContract>& Contracts, EPersonalUIContractSort By, bool bReverse);
	/** A click on a column head, as retail's: the same column reverses the order; another sorts by it, not reversed. */
	void ClickHead(EPersonalUIContractSort Column, EPersonalUIContractSort& By, bool& bReverse);
	/** The question's text: Abandon <contract>? */
	FString AbandonText(const FString& Name);

	// --- Journal (retail: ACEUIGameplayBinder_Journal.cpp) --------------------------------------------------------------------

	/** Retail's limits: label 16, title 32, location 16, notes 2048 characters. */
	inline constexpr int32 LabelMax = 16;
	inline constexpr int32 TitleMax = 32;
	inline constexpr int32 LocationMax = 16;
	inline constexpr int32 NotesMax = 2048;
	/** The file's name: the lower-case MD5 of "<server name>:<character id as 8 hex digits>", .json. */
	FString JournalFileName(const FString& ServerName, int32 PlayerGuid);
	/** Retail's file: {"pages":[{"label","title","notes","location","days","hours","minutes","timerEnd"}]}. False when it cannot be read. */
	bool ParseJournal(const FString& Json, TArray<FPersonalUIJournalPage>& Out);
	/** The file as retail writes it (the same writer, the same fields in the same order). */
	FString WriteJournal(const TArray<FPersonalUIJournalPage>& Pages);
	/** Retail's search: the title, the notes or the label contain the text, ignoring case; an empty text matches every page. */
	bool Matches(const FPersonalUIJournalPage& Page, const FString& Search);
	/** The pages the list shows (their places in the file), in the file's order. */
	TArray<int32> Filter(const TArray<FPersonalUIJournalPage>& Pages, const FString& Search);
	/** Retail's Add: the position as 12.3N 45.6E (one decimal, a space, no comma). */
	FString RecordText(uint32 Cell, const FVector3f& Location);
	/** Retail's New: an empty page (its timer empty) at the end; returns its place. */
	int32 AddPage(TArray<FPersonalUIJournalPage>& Pages);
	/** Retail's Delete: removes the page; an empty journal gets one blank page. Index stays in range. */
	void DeletePage(TArray<FPersonalUIJournalPage>& Pages, int32& Index);
	/** Moves the page one place (Delta -1 or 1) in the file's order; false at the ends. Index follows the page. */
	bool MovePage(TArray<FPersonalUIJournalPage>& Pages, int32& Index, int32 Delta);
	bool CanMove(const TArray<FPersonalUIJournalPage>& Pages, int32 Index, int32 Delta);
	/** The question's text: Delete <page title>?, or Delete Page <n>? for a page with no title. */
	FString DeletePageText(const FPersonalUIJournalPage& Page, int32 Index);

	// --- Books ----------------------------------------------------------------------------------------------------------------

	/** A book or note: ObjectDescriptionFlags bit 0x100 (the server's ObjectDescriptionFlag.Book). */
	bool IsBook(int32 ObjectDescriptionFlags);
	/** The Page dropdown: Page 1 of 3, ... */
	TArray<FString> PageOptions(const FPersonalUIOpenBook& Book);
	/** New Page: below the book's page limit (the server gives no answer to an add when the book is full), no write waiting. */
	bool CanAddPage(const FPersonalUIOpenBook& Book);
	/** The text's length as the page limit counts it (a line break is one character). */
	int32 TextLength(const FString& Text);
	/** The text cut to the page's limit (as typing stops there); a line break counts one. */
	FString LimitText(const FString& Text, int32 MaxChars);
	/** The Author row: the page's author, Unknown when the server names none. */
	FString AuthorText(const FString& Author);
	/** The question's text: Delete Page <n>? (n from 1). */
	FString DeleteBookPageText(int32 PageIndex);
}
