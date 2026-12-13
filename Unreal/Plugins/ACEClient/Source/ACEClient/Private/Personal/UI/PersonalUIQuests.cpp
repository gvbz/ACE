#include "Personal/UI/PersonalUIQuests.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIQuestsPage.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"

namespace PersonalUIQuests
{
namespace
{
	struct FJournalState
	{
		/** The file read (empty: none yet). */
		FString Path;
		TArray<FPersonalUIJournalPage> Pages;
		int32 Selected = 0;
		FString Search;
		/** The file's time when it was last read or written (a newer one was written elsewhere: read again). */
		FDateTime Stamp;
		int32 Version = 0;
	};

	struct FState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		FPersonalUIQuestsSnapshot Snapshot;
		bool bTestSnapshot = false;
		/** The test's contracts and books (the open book is read from the env's session). */
		FPersonalUIQuestsSnapshot TestBase;
		const FEnv* TestEnv = nullptr;
		TArray<TWeakPtr<SPersonalUIQuestsPage>> Pages;
		TMap<FString, int32> SelectedContract;
		EPersonalUIContractSort SortBy = EPersonalUIContractSort::Name;
		bool bReverse = false;
		double NextRead = 0.0;
		double NextJournalCheck = 0.0;
		TArray<int32> TakeoverIds;
		// The question.
		bool bQuestionOpen = false;
		TFunction<void(const FString&)> QuestionAnswer;
		FString QuestionAction;
		FJournalState Journal;
		// Books.
		/** The book last chosen (the dropdown, a book used). */
		int32 ChosenBook = 0;
		/** The book the page asked the server for, and when. */
		int32 RequestedBook = 0;
		double RequestedAt = 0.0;
		/** A Books page showed the open book (it is closed when no Books page is left). */
		bool bBookShown = false;
		int32 ShownBookGuid = 0;
		/**
		 * An action the player took while the shown page was being sent (a click right after typing: the text area lost the
		 * keyboard first): done when the server has answered. For the book it was taken on; dropped when that book closes.
		 */
		enum class EQueued : uint8 { None, Turn, Add, Delete };
		EQueued Queued = EQueued::None;
		int32 QueuedBook = 0;
		int32 QueuedPage = INDEX_NONE;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	UACEClientSubsystem* Client()
	{
		const FState& S = State();
		return S.ClientSource ? S.ClientSource() : nullptr;
	}

	UACEDatSubsystem* Dat()
	{
		UACEClientSubsystem* C = Client();
		UACEUIResourceResolver* R = C ? C->GetUIResourceResolver() : nullptr;
		return R ? R->GetDatSubsystem() : nullptr;
	}

	UGameInstance* GameInstance()
	{
		UACEClientSubsystem* C = Client();
		return C ? C->GetGameInstance() : nullptr;
	}

	UACEUIGameplayBinder* Binder()
	{
		UGameInstance* GI = GameInstance();
		AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
		return PC ? PC->GetActionDeckBinder() : nullptr;
	}

	void Log(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Quests %s"), *Line);
	}

	int32 QuestsSection()
	{
		return PersonalUIMenu::FindSection(TEXT("Quests"));
	}

	const FEnv& LiveEnv()
	{
		static FEnv E = []
		{
			FEnv Out;
			Out.Session = []() -> FACESession*
			{
				UACEClientSubsystem* C = Client();
				const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
				return Session.Get();
			};
			Out.OpenBook = [](int32 Guid)
			{
				UACEClientSubsystem* C = Client();
				if (const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr)
				{
					Session->SendBookData(Guid);
				}
			};
			Out.SendAbandon = [](int32 ContractId)
			{
				if (UACEClientSubsystem* C = Client())
				{
					C->SendAbandonContract(ContractId);
				}
			};
			Out.Chat = [](const FString& Text)
			{
				if (UACEClientSubsystem* C = Client())
				{
					C->ReceiveChatMessage(Text, FString(), ACEChatMessageType::System);
				}
			};
			Out.Ask = [](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
			{
				UGameInstance* GI = GameInstance();
				APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
				return PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, OnAnswer);
			};
			Out.Position = [](uint32& Cell, FVector3f& Location)
			{
				UACEClientSubsystem* C = Client();
				FACEWorldObject Self;
				if (!C || !C->GetWorldObject(C->GetPlayerGuid(), Self))
				{
					return false;
				}
				Cell = uint32(Self.Position.CellId);
				Location = FVector3f(Self.Position.Location);
				return true;
			};
			Out.JournalPath = []() -> FString
			{
				// Retail's journal's file (RefreshJournalOverlays): Saved/Journal/<md5 of "<server>:<character id>">.json.
				UACEClientSubsystem* C = Client();
				if (!C || C->GetSessionState() != EACESessionState::InWorld || C->GetPlayerGuid() == 0)
				{
					return FString();
				}
				return FPaths::ProjectSavedDir() / TEXT("Journal") / PersonalUIQuestsModel::JournalFileName(C->GetServerName(), C->GetPlayerGuid());
			};
			Out.JournalWritten = []
			{
				FPersonalNewInterface::ReloadRetailJournal(Binder());
			};
			Out.Icons = [](const FPersonalUIBookItem& Book)
			{
				const FPersonalUIBackpackArt Art = PersonalUIBackpack::ArtNow();
				FPersonalUIBackpackItem Item;
				Item.Guid = Book.Guid;
				Item.IconId = Book.IconId;
				Item.OverlayId = Book.OverlayId;
				Item.UnderlayId = Book.UnderlayId;
				Item.Effects = Book.Effects;
				Item.ItemType = Book.ItemType;
				Item.Structure = Book.Structure;
				Item.MaxStructure = Book.MaxStructure;
				return Art.Item ? Art.Item(Item) : FPersonalUIBackpackIcons();
			};
			return Out;
		}();
		return E;
	}

	const FEnv& Env()
	{
		const FState& S = State();
		return S.TestEnv ? *S.TestEnv : LiveEnv();
	}

	FACESession* Session()
	{
		return Env().Session ? Env().Session() : nullptr;
	}

	FPersonalUIBookItem BookItem(const FACEWorldObject& Obj, bool bCarried)
	{
		FPersonalUIBookItem B;
		B.Guid = Obj.Guid;
		B.Name = Obj.Name;
		B.bCarried = bCarried;
		const FPersonalUIBackpackItem Item = PersonalUIBackpack::ItemFromObject(Obj);
		B.IconId = Item.IconId;
		B.OverlayId = Item.OverlayId;
		B.UnderlayId = Item.UnderlayId;
		B.Effects = Item.Effects;
		B.ItemType = Item.ItemType;
		B.Structure = Item.Structure;
		B.MaxStructure = Item.MaxStructure;
		return B;
	}

	/** The open book from the session, and in the dropdown when it is not carried. */
	void ReadBook(FPersonalUIQuestsSnapshot& Out)
	{
		Out.Book = FPersonalUIOpenBook();
		FACESession* S = Session();
		if (!S || !S->GetBookInfo().bOpen)
		{
			return;
		}
		const FACEBookInfo& B = S->GetBookInfo();
		FPersonalUIOpenBook& Book = Out.Book;
		Book.bOpen = true;
		Book.Guid = B.BookGuid;
		Book.MaxPages = B.MaxPages;
		Book.NumPages = B.NumPages;
		Book.MaxChars = FMath::Min(B.MaxCharsPerPage, 65535);
		Book.CurrentPage = B.CurrentPage;
		Book.bTextKnown = B.HasPageText(B.CurrentPage);
		Book.Text = Book.bTextKnown ? S->GetBookPageText() : FString();
		Book.Author = B.PageAuthors.IsValidIndex(B.CurrentPage) ? B.PageAuthors[B.CurrentPage].Name : FString();
		Book.bCanChange = S->CanEditBookPage();
		Book.bCanDelete = FPersonalNewInterface::CanAskDeleteBookPage(*S);
		Book.bWritePending = S->IsBookWritePending();
		Book.bRefreshRequired = FPersonalNewInterface::IsBookRefreshRequired(*S);
		const FPersonalUIBookItem* Carried = Out.FindBook(B.BookGuid);
		Book.bWritable = Carried && Carried->bCarried && FPersonalNewInterface::CanWriteBook(*S);
		if (!Carried)
		{
			// A book that is not carried (one in the world): in the dropdown while it is open, read-only (the server lets no one write it).
			FPersonalUIBookItem Item;
			Item.Guid = B.BookGuid;
			Item.bCarried = false;
			FACEWorldObject Obj;
			UACEClientSubsystem* C = Client();
			if (C && C->GetWorldObject(B.BookGuid, Obj))
			{
				Item = BookItem(Obj, false);
			}
			if (Item.Name.IsEmpty())
			{
				Item.Name = TEXT("Book");
			}
			Out.Books.Add(Item);
		}
	}

	bool ReadClient(FPersonalUIQuestsSnapshot& Out)
	{
		UACEClientSubsystem* C = Client();
		if (!C || C->GetSessionState() != EACESessionState::InWorld)
		{
			return false;
		}
		Out = FPersonalUIQuestsSnapshot();
		Out.bValid = true;
		UACEDatSubsystem* D = Dat();
		const double Now = FPlatformTime::Seconds();
		for (const FACEContractEntry& E : C->GetContracts())
		{
			FPersonalUIContractSource Src;
			Src.Id = E.ContractId;
			Src.Stage = E.Stage;
			Src.TimeWhenDone = E.TimeWhenDone;
			Src.TimeWhenRepeats = E.TimeWhenRepeats;
			Src.Elapsed = E.ReceivedAt > 0.0 ? FMath::Max(0.0, Now - E.ReceivedAt) : 0.0;
			if (const FACEDatContractInfo* Info = D ? D->GetContractInfo(uint32(E.ContractId)) : nullptr)
			{
				Src.bInfo = true;
				Src.Name = Info->Name;
				Src.Description = Info->Description;
				Src.DescriptionProgress = Info->DescriptionProgress;
				Src.NameNPCStart = Info->NameNPCStart;
				Src.QuestFlagRepeatTime = Info->QuestFlagRepeatTime;
				Src.CellNPCStart = Info->CellNPCStart;
				Src.OriginNPCStart = Info->OriginNPCStart;
				Src.CellQuestArea = Info->CellQuestArea;
				Src.OriginQuestArea = Info->OriginQuestArea;
			}
			Out.Contracts.Add(PersonalUIQuestsModel::MakeContract(Src));
		}
		PersonalUIQuestsModel::Sort(Out.Contracts, EPersonalUIContractSort::Name, false);
		// The carried books and notes: the main pack, then each side pack (as the Backpack shows them).
		TArray<TArray<FACEWorldObject>> Packs;
		Packs.Add(C->GetPackItems(C->GetPlayerGuid()));
		for (const FACEWorldObject& Pack : C->GetPlayerPacks())
		{
			Packs.Add(C->GetPackItems(Pack.Guid));
		}
		Out.Books = BooksFromPacks(Packs);
		ReadBook(Out);
		return true;
	}

	void FeedPages()
	{
		FState& S = State();
		S.Pages.RemoveAll([](const TWeakPtr<SPersonalUIQuestsPage>& P) { return !P.IsValid(); });
		for (const TWeakPtr<SPersonalUIQuestsPage>& Weak : S.Pages)
		{
			if (const TSharedPtr<SPersonalUIQuestsPage> Page = Weak.Pin())
			{
				Page->Show(S.Snapshot);
			}
		}
	}

	bool AnyPage(EPersonalUIQuestsPage Kind)
	{
		for (const TWeakPtr<SPersonalUIQuestsPage>& Weak : State().Pages)
		{
			const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin();
			if (P && P->GetPage() == Kind)
			{
				return true;
			}
		}
		return false;
	}

	void ForgetClosedWindows()
	{
		FState& S = State();
		for (auto It = S.SelectedContract.CreateIterator(); It; ++It)
		{
			if (!PersonalUIMenu::IsOpen(It.Key()) && !S.Pages.ContainsByPredicate([&It](const TWeakPtr<SPersonalUIQuestsPage>& W)
			{
				const TSharedPtr<SPersonalUIQuestsPage> P = W.Pin();
				return P && P->GetWindowId() == It.Key();
			}))
			{
				It.RemoveCurrent();
			}
		}
	}

	/** Done once the server has answered the page that was being sent (see FState::Queued). */
	void RunQueued()
	{
		FState& S = State();
		FACESession* Sess = Session();
		if (S.Queued == FState::EQueued::None)
		{
			return;
		}
		if (!Sess || !Sess->GetBookInfo().bOpen || Sess->GetBookInfo().BookGuid != S.QueuedBook)
		{
			Log(TEXT("books: the action waiting for the server's answer is dropped (the book closed)"));
			S.Queued = FState::EQueued::None;
			return;
		}
		if (Sess->IsBookWritePending() || FPersonalNewInterface::IsBookRefreshRequired(*Sess))
		{
			return;
		}
		const FState::EQueued What = S.Queued;
		S.Queued = FState::EQueued::None;
		bool bDone = false;
		if (What == FState::EQueued::Turn)
		{
			bDone = FPersonalNewInterface::TurnBookPage(*Sess, S.QueuedPage);
		}
		else if (What == FState::EQueued::Add)
		{
			bDone = FPersonalNewInterface::AddBookPage(*Sess);
		}
		else if (Sess->GetBookInfo().CurrentPage == S.QueuedPage)
		{
			bDone = FPersonalNewInterface::DeleteBookPage(*Sess);
		}
		Log(FString::Printf(TEXT("books: after the server's answer: %s %s"), What == FState::EQueued::Turn ? TEXT("page switch") : What == FState::EQueued::Add
			? TEXT("New Page") : TEXT("Delete Page"), bDone ? TEXT("done") : TEXT("not possible now")));
	}

	/** Waits for the server's answer to the page being sent; true when the action was queued. */
	bool Queue(FACESession& Sess, FState::EQueued What, int32 Page, const TCHAR* Name, const TCHAR* Source)
	{
		if (!(Sess.IsBookWritePending() || FPersonalNewInterface::IsBookRefreshRequired(Sess)) || !Sess.GetBookInfo().bOpen)
		{
			return false;
		}
		FState& S = State();
		S.Queued = What;
		S.QueuedBook = Sess.GetBookInfo().BookGuid;
		S.QueuedPage = Page;
		Log(FString::Printf(TEXT("books (%s): %s waits for the server's answer (%s)"), Source, Name,
			Sess.IsBookWritePending() ? TEXT("the page being sent") : TEXT("the book read again after a new page")));
		return true;
	}

	/**
	 * The open book follows the Books pages: when none is left (the page or section left, the window closed), the book closes on
	 * the client after its changed page is sent. While one shows and no book is open, the book chosen is asked for.
	 */
	void KeepBookInStep()
	{
		FState& S = State();
		FACESession* Sess = Session();
		const bool bPage = AnyPage(EPersonalUIQuestsPage::Books);
		const bool bOpen = Sess && Sess->GetBookInfo().bOpen;
		if (!bPage)
		{
			if (S.bBookShown && bOpen)
			{
				const bool bSent = FPersonalNewInterface::IsBookPageChanged(*Sess);
				FPersonalNewInterface::CloseBook(*Sess);
				Log(FString::Printf(TEXT("books: no Books page is left (the page or section left, the window closed): the book is closed%s"),
					bSent ? TEXT(", its changed page sent") : TEXT(" (nothing changed, nothing sent)")));
			}
			S.bBookShown = false;
			S.ShownBookGuid = 0;
			return;
		}
		if (bOpen)
		{
			S.bBookShown = true;
			S.ShownBookGuid = Sess->GetBookInfo().BookGuid;
			RunQueued();
			return;
		}
		S.bBookShown = false;
		const int32 Want = ShownBook();
		const double Now = FPlatformTime::Seconds();
		if (Want != 0 && Sess && Env().OpenBook && (S.RequestedBook != Want || Now - S.RequestedAt > 3.0))
		{
			S.RequestedBook = Want;
			S.RequestedAt = Now;
			Env().OpenBook(Want);
			const FPersonalUIBookItem* Item = S.Snapshot.FindBook(Want);
			Log(FString::Printf(TEXT("books: asked the server for '%s' (0x%08X)"), Item ? *Item->Name : TEXT("?"), uint32(Want)));
		}
	}

	// --- Journal internals ---------------------------------------------------------------------------------------------------

	FDateTime FileStamp(const FString& Path)
	{
		return Path.IsEmpty() ? FDateTime::MinValue() : IFileManager::Get().GetTimeStamp(*Path);
	}

	void SaveJournal(const TCHAR* What)
	{
		FJournalState& J = State().Journal;
		++J.Version;
		if (J.Path.IsEmpty())
		{
			return;
		}
		// As retail's SaveJournal: the whole file, through a temporary file moved over it.
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(J.Path), true);
		const FString Temporary = J.Path + TEXT(".tmp");
		const bool bOk = FFileHelper::SaveStringToFile(PersonalUIQuestsModel::WriteJournal(J.Pages), *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
			&& IFileManager::Get().Move(*J.Path, *Temporary, true, true);
		J.Stamp = FileStamp(J.Path);
		if (Env().JournalWritten)
		{
			Env().JournalWritten();
		}
		if (!bOk)
		{
			Log(FString::Printf(TEXT("journal: %s: the file could not be written (%s)"), What, *J.Path));
		}
	}

	void KeepJournalSelectionShown()
	{
		FJournalState& J = State().Journal;
		J.Selected = FMath::Clamp(J.Selected, 0, FMath::Max(0, J.Pages.Num() - 1));
		const TArray<int32> Shown = PersonalUIQuestsModel::Filter(J.Pages, J.Search);
		if (Shown.Num() && !Shown.Contains(J.Selected))
		{
			J.Selected = Shown[0];
		}
	}

	FString PageWords(int32 Index)
	{
		const TArray<FPersonalUIJournalPage>& P = State().Journal.Pages;
		return P.IsValidIndex(Index) ? FString::Printf(TEXT("%d '%s'"), Index + 1, *P[Index].Title) : FString(TEXT("none"));
	}
}

TArray<FPersonalUIBookItem> BooksFromPacks(const TArray<TArray<FACEWorldObject>>& Packs)
{
	TArray<FPersonalUIBookItem> Out;
	for (const TArray<FACEWorldObject>& Items : Packs)
	{
		for (const FACEWorldObject& Obj : Items)
		{
			if (PersonalUIQuestsModel::IsBook(Obj.ObjectDescriptionFlags))
			{
				Out.Add(BookItem(Obj, true));
			}
		}
	}
	return Out;
}

void SetClientSource(TFunction<UACEClientSubsystem*()> Source)
{
	State().ClientSource = MoveTemp(Source);
}

bool ReadNow()
{
	FState& S = State();
	if (S.bTestSnapshot)
	{
		FPersonalUIQuestsSnapshot Fresh = S.TestBase;
		ReadBook(Fresh);
		if (!(Fresh == S.Snapshot))
		{
			S.Snapshot = MoveTemp(Fresh);
			FeedPages();
		}
		return false;
	}
	FPersonalUIQuestsSnapshot Fresh;
	if (!ReadClient(Fresh))
	{
		return false;
	}
	if (!(Fresh == S.Snapshot))
	{
		if (S.Snapshot.bValid && Fresh.Contracts.Num() != S.Snapshot.Contracts.Num())
		{
			Log(FString::Printf(TEXT("contracts: %d to %d"), S.Snapshot.Contracts.Num(), Fresh.Contracts.Num()));
		}
		S.Snapshot = MoveTemp(Fresh);
		FeedPages();
	}
	return true;
}

void Tick(float DeltaTime)
{
	FState& S = State();
	S.Pages.RemoveAll([](const TWeakPtr<SPersonalUIQuestsPage>& P) { return !P.IsValid(); });
	ForgetClosedWindows();
	KeepBookInStep();
	const double Now = FPlatformTime::Seconds();
	if (S.Pages.Num() == 0 || Now < S.NextRead)
	{
		return;
	}
	// A few times a second while a page is open, as the other sections' pages; the journal's file every second.
	S.NextRead = Now + 0.2;
	ReadNow();
	if (AnyPage(EPersonalUIQuestsPage::Journal) && Now >= S.NextJournalCheck)
	{
		S.NextJournalCheck = Now + 1.0;
		if (LoadJournal())
		{
			FeedPages();
		}
	}
}

TSharedRef<SPersonalUIQuestsPage> MakePage(const FString& WindowId, EPersonalUIQuestsPage Page)
{
	FState& S = State();
	if (S.Pages.Num() == 0)
	{
		ReadNow();
	}
	if (Page == EPersonalUIQuestsPage::Journal)
	{
		LoadJournal();
	}
	TSharedRef<SPersonalUIQuestsPage> NewPage = SNew(SPersonalUIQuestsPage).WindowId(WindowId).Page(Page);
	S.Pages.Add(NewPage);
	return NewPage;
}

TArray<TSharedRef<SPersonalUIQuestsPage>> Pages()
{
	TArray<TSharedRef<SPersonalUIQuestsPage>> Out;
	for (const TWeakPtr<SPersonalUIQuestsPage>& Weak : State().Pages)
	{
		if (const TSharedPtr<SPersonalUIQuestsPage> P = Weak.Pin())
		{
			Out.Add(P.ToSharedRef());
		}
	}
	return Out;
}

const FPersonalUIQuestsSnapshot& Current()
{
	return State().Snapshot;
}

// --- Contracts -----------------------------------------------------------------------------------------------------------------

TArray<FPersonalUIContract> SortedContracts()
{
	const FState& S = State();
	TArray<FPersonalUIContract> Out = S.Snapshot.Contracts;
	PersonalUIQuestsModel::Sort(Out, S.SortBy, S.bReverse);
	return Out;
}

EPersonalUIContractSort SortColumn()
{
	return State().SortBy;
}

bool IsSortReversed()
{
	return State().bReverse;
}

void ClickHead(EPersonalUIContractSort Column, const TCHAR* Source)
{
	FState& S = State();
	PersonalUIQuestsModel::ClickHead(Column, S.SortBy, S.bReverse);
	Log(FString::Printf(TEXT("contracts (%s): sorted by %s%s"), Source, S.SortBy == EPersonalUIContractSort::Name ? TEXT("Contract") : TEXT("Status"),
		S.bReverse ? TEXT(", reversed") : TEXT("")));
	for (const TSharedRef<SPersonalUIQuestsPage>& P : Pages())
	{
		P->OnSortChanged();
	}
}

int32 SelectedContract(const FString& WindowId)
{
	return State().SelectedContract.FindRef(WindowId);
}

void SetSelectedContract(const FString& WindowId, int32 ContractId)
{
	State().SelectedContract.Add(WindowId, ContractId);
}

FPersonalUIConfirmForm AbandonForm(const FString& Name)
{
	// The decision's question (gvbz, 2026-11-27): a title with the action, Cancel first, then the action (ConfirmWindow card).
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("QuestsAbandonContract");
	Form.Title = TEXT("Abandon Contract");
	Form.Text = FString::Printf(TEXT("Abandon <Name>%s</>?"), *Name);
	Form.Buttons = {TEXT("Cancel"), TEXT("Abandon")};
	Form.Cancel = TEXT("Cancel");
	return Form;
}

namespace
{
	/** Opens a question; Do runs on the action's button (Action), nothing on Cancel, Escape or the close box. */
	bool Ask(const FPersonalUIConfirmForm& Form, const FString& Action, const FString& What, TFunction<void()> Do, const TCHAR* Source)
	{
		FState& S = State();
		if (S.bQuestionOpen)
		{
			Log(FString::Printf(TEXT("%s (%s): not asked (a question is open)"), *What, Source));
			return false;
		}
		auto OnAnswer = [Action, What, Do](const FString& Button)
		{
			FState& St = State();
			St.bQuestionOpen = false;
			St.QuestionAnswer = nullptr;
			if (Button != Action)
			{
				Log(FString::Printf(TEXT("%s: %s, nothing done"), *What, *Button));
				return;
			}
			Log(FString::Printf(TEXT("%s: %s"), *What, *Action));
			Do();
		};
		S.bQuestionOpen = true;
		S.QuestionAnswer = OnAnswer;
		S.QuestionAction = Action;
		if (!(Env().Ask && Env().Ask(Form, OnAnswer)))
		{
			S.bQuestionOpen = false;
			S.QuestionAnswer = nullptr;
			Log(FString::Printf(TEXT("%s (%s): the question cannot be shown"), *What, Source));
			return false;
		}
		Log(FString::Printf(TEXT("%s (%s): asked '%s' (%s)"), *What, Source, *Form.Title, *FString::Join(Form.Buttons, TEXT(", "))));
		return true;
	}
}

bool AskAbandon(int32 ContractId, const TCHAR* Source)
{
	const FPersonalUIContract* C = State().Snapshot.FindContract(ContractId);
	if (!C)
	{
		Log(FString::Printf(TEXT("abandon %d (%s): not available (nothing selected)"), ContractId, Source));
		return false;
	}
	const FString Name = C->Name;
	return Ask(AbandonForm(Name), TEXT("Abandon"), FString::Printf(TEXT("abandon '%s'"), *Name), [ContractId, Name]
	{
		// Retail's Abandon (ContractAbandonButton): game action AbandonContract (0x0316) with the contract's id; the server answers
		// with the contract's removal.
		Log(FString::Printf(TEXT("abandon '%s': game action 0x0316 with contract %d (retail's abandon)"), *Name, ContractId));
		if (Env().SendAbandon)
		{
			Env().SendAbandon(ContractId);
		}
	}, Source);
}

// --- Journal -------------------------------------------------------------------------------------------------------------------

bool LoadJournal()
{
	FJournalState& J = State().Journal;
	const FString Path = Env().JournalPath ? Env().JournalPath() : FString();
	const FDateTime Stamp = FileStamp(Path);
	if (Path == J.Path && Stamp == J.Stamp)
	{
		return false;
	}
	const bool bOther = Path != J.Path;
	J.Path = Path;
	J.Stamp = Stamp;
	FString Text;
	TArray<FPersonalUIJournalPage> Read;
	if (!Path.IsEmpty() && FFileHelper::LoadFileToString(Text, *Path))
	{
		PersonalUIQuestsModel::ParseJournal(Text, Read);
	}
	// As retail: an empty journal shows one blank page (not written until it changes).
	if (Read.IsEmpty() && !Path.IsEmpty())
	{
		Read.AddDefaulted();
	}
	J.Pages = MoveTemp(Read);
	if (bOther)
	{
		J.Selected = 0;
		J.Search.Reset();
	}
	KeepJournalSelectionShown();
	++J.Version;
	Log(FString::Printf(TEXT("journal: read %d pages from %s%s"), J.Pages.Num(), *FPaths::GetCleanFilename(Path), bOther ? TEXT("") : TEXT(" (it changed on disk)")));
	return true;
}

const TArray<FPersonalUIJournalPage>& JournalPages()
{
	return State().Journal.Pages;
}

int32 JournalVersion()
{
	return State().Journal.Version;
}

FString JournalPath()
{
	return State().Journal.Path;
}

int32 JournalSelected()
{
	return State().Journal.Selected;
}

void SelectJournalPage(int32 Index, const TCHAR* Source)
{
	FJournalState& J = State().Journal;
	if (!J.Pages.IsValidIndex(Index) || Index == J.Selected)
	{
		return;
	}
	J.Selected = Index;
	++J.Version;
	Log(FString::Printf(TEXT("journal (%s): page %s selected"), Source, *PageWords(Index)));
}

TArray<int32> JournalShown()
{
	const FJournalState& J = State().Journal;
	return PersonalUIQuestsModel::Filter(J.Pages, J.Search);
}

const FString& JournalSearch()
{
	return State().Journal.Search;
}

void SetJournalSearch(const FString& Text, const TCHAR* Source)
{
	FJournalState& J = State().Journal;
	if (J.Search == Text)
	{
		return;
	}
	J.Search = Text;
	KeepJournalSelectionShown();
	++J.Version;
	Log(FString::Printf(TEXT("journal (%s): search '%s': %d of %d pages shown"), Source, *Text, JournalShown().Num(), J.Pages.Num()));
}

void ResetJournalSearch(const TCHAR* Source)
{
	FJournalState& J = State().Journal;
	J.Search.Reset();
	KeepJournalSelectionShown();
	++J.Version;
	Log(FString::Printf(TEXT("journal (%s): Reset: the search is cleared, %d pages shown"), Source, J.Pages.Num()));
}

void EditJournal(EPersonalUIJournalField Field, const FString& Text, const TCHAR* Source)
{
	FJournalState& J = State().Journal;
	if (!J.Pages.IsValidIndex(J.Selected))
	{
		return;
	}
	FPersonalUIJournalPage& P = J.Pages[J.Selected];
	FString* Target = Field == EPersonalUIJournalField::Title ? &P.Title : Field == EPersonalUIJournalField::Label ? &P.Label
		: Field == EPersonalUIJournalField::Notes ? &P.Notes : &P.Location;
	const int32 Max = Field == EPersonalUIJournalField::Title ? PersonalUIQuestsModel::TitleMax : Field == EPersonalUIJournalField::Label ? PersonalUIQuestsModel::LabelMax
		: Field == EPersonalUIJournalField::Notes ? PersonalUIQuestsModel::NotesMax : PersonalUIQuestsModel::LocationMax;
	// A line break is kept as the text area gives it; the limit counts it as one character, as retail's field does.
	const FString Cut = PersonalUIQuestsModel::LimitText(Text, Max);
	if (*Target == Cut)
	{
		return;
	}
	*Target = Cut;
	SaveJournal(TEXT("typed"));
}

void NewJournalPage(const TCHAR* Source)
{
	FJournalState& J = State().Journal;
	if (J.Path.IsEmpty())
	{
		return;
	}
	J.Search.Reset();
	J.Selected = PersonalUIQuestsModel::AddPage(J.Pages);
	SaveJournal(TEXT("New"));
	Log(FString::Printf(TEXT("journal (%s): New: page %d added and selected (%d pages)"), Source, J.Selected + 1, J.Pages.Num()));
}

FPersonalUIConfirmForm DeleteJournalForm(const FPersonalUIJournalPage& Page, int32 Index)
{
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("QuestsDeleteJournalPage");
	Form.Title = TEXT("Delete Page");
	Form.Text = Page.Title.IsEmpty() ? FString::Printf(TEXT("Delete <Name>Page %d</>?"), Index + 1) : FString::Printf(TEXT("Delete <Name>%s</>?"), *Page.Title);
	Form.Buttons = {TEXT("Cancel"), TEXT("Delete")};
	Form.Cancel = TEXT("Cancel");
	return Form;
}

bool AskDeleteJournalPage(const TCHAR* Source)
{
	FJournalState& J = State().Journal;
	if (!J.Pages.IsValidIndex(J.Selected))
	{
		return false;
	}
	const int32 Index = J.Selected;
	return Ask(DeleteJournalForm(J.Pages[Index], Index), TEXT("Delete"), FString::Printf(TEXT("journal delete page %s"), *PageWords(Index)), [Index]
	{
		FJournalState& Jn = State().Journal;
		int32 At = Index;
		PersonalUIQuestsModel::DeletePage(Jn.Pages, At);
		Jn.Selected = At;
		KeepJournalSelectionShown();
		SaveJournal(TEXT("Delete"));
		Log(FString::Printf(TEXT("journal: page %d deleted (%d pages; page %s selected)"), Index + 1, Jn.Pages.Num(), *PageWords(Jn.Selected)));
	}, Source);
}

bool CanMoveJournalPage(int32 Delta)
{
	const FJournalState& J = State().Journal;
	return PersonalUIQuestsModel::CanMove(J.Pages, J.Selected, Delta);
}

bool MoveJournalPage(int32 Delta, const TCHAR* Source)
{
	FJournalState& J = State().Journal;
	const int32 From = J.Selected;
	if (!PersonalUIQuestsModel::MovePage(J.Pages, J.Selected, Delta))
	{
		Log(FString::Printf(TEXT("journal (%s): Move Page %s: not available (page %d is at the end)"), Source, Delta < 0 ? TEXT("Up") : TEXT("Down"), From + 1));
		return false;
	}
	SaveJournal(TEXT("Move"));
	Log(FString::Printf(TEXT("journal (%s): Move Page %s: page %d is now page %d"), Source, Delta < 0 ? TEXT("Up") : TEXT("Down"), From + 1, J.Selected + 1));
	return true;
}

bool RecordLocation(const TCHAR* Source)
{
	FJournalState& J = State().Journal;
	uint32 Cell = 0;
	FVector3f Location = FVector3f::ZeroVector;
	if (!J.Pages.IsValidIndex(J.Selected) || !Env().Position || !Env().Position(Cell, Location))
	{
		Log(FString::Printf(TEXT("journal (%s): Record: no position"), Source));
		return false;
	}
	J.Pages[J.Selected].Location = PersonalUIQuestsModel::LimitText(PersonalUIQuestsModel::RecordText(Cell, Location), PersonalUIQuestsModel::LocationMax);
	SaveJournal(TEXT("Record"));
	Log(FString::Printf(TEXT("journal (%s): Record: '%s' (cell 0x%08X)"), Source, *J.Pages[J.Selected].Location, Cell));
	return true;
}

// --- Books ---------------------------------------------------------------------------------------------------------------------

int32 ShownBook()
{
	const FState& S = State();
	// Long check fixes (plan 46): the session's open book as it is now, before the snapshot (read a few times a second). Right after
	// a choice the snapshot still had the book before it open, KeepBookInStep asked the server for that book again, and its reply,
	// coming after the chosen one's, put it back on the page.
	if (FACESession* Sess = Session())
	{
		if (Sess->GetBookInfo().bOpen)
		{
			return Sess->GetBookInfo().BookGuid;
		}
	}
	else if (S.Snapshot.Book.bOpen)
	{
		return S.Snapshot.Book.Guid;
	}
	const FPersonalUIBookItem* Chosen = S.Snapshot.FindBook(S.ChosenBook);
	if (Chosen && Chosen->bCarried)
	{
		return Chosen->Guid;
	}
	for (const FPersonalUIBookItem& B : S.Snapshot.Books)
	{
		if (B.bCarried)
		{
			return B.Guid;
		}
	}
	return 0;
}

void SelectBook(int32 Guid, const TCHAR* Source)
{
	FState& S = State();
	FACESession* Sess = Session();
	const FPersonalUIBookItem* Item = S.Snapshot.FindBook(Guid);
	if (!Item || !Sess)
	{
		return;
	}
	S.ChosenBook = Guid;
	if (Sess->GetBookInfo().bOpen && Sess->GetBookInfo().BookGuid == Guid)
	{
		return;
	}
	// The book switched: the shown book is closed first, its page sent when it changed (so the session's own save on a new book,
	// which deletes the player's blank page, finds no book open).
	const bool bSent = Sess->GetBookInfo().bOpen && FPersonalNewInterface::IsBookPageChanged(*Sess);
	if (Sess->GetBookInfo().bOpen)
	{
		FPersonalNewInterface::CloseBook(*Sess);
	}
	S.RequestedBook = Guid;
	S.RequestedAt = FPlatformTime::Seconds();
	if (Env().OpenBook)
	{
		Env().OpenBook(Guid);
	}
	Log(FString::Printf(TEXT("books (%s): '%s' (0x%08X) chosen%s; asked the server for it"), Source, *Item->Name, uint32(Guid), bSent ? TEXT(", the shown page sent first") : TEXT("")));
	// Plan 46: the pages follow the choice at once (the book before it is closed).
	ReadNow();
}

void SelectBookPage(int32 PageIndex, const TCHAR* Source)
{
	FACESession* Sess = Session();
	if (!Sess)
	{
		return;
	}
	if (Queue(*Sess, FState::EQueued::Turn, PageIndex, TEXT("the page switch"), Source))
	{
		return;
	}
	const bool bChanged = FPersonalNewInterface::IsBookPageChanged(*Sess);
	const bool bTurned = FPersonalNewInterface::TurnBookPage(*Sess, PageIndex);
	Log(FString::Printf(TEXT("books (%s): page %d %s%s"), Source, PageIndex + 1, bTurned ? TEXT("shown") : TEXT("not shown now (a write or a page waits)"),
		bTurned && bChanged ? TEXT(", the page before sent first") : TEXT("")));
	ReadNow();
}

bool TypeBookText(const FString& Text, const TCHAR* Source)
{
	FACESession* Sess = Session();
	if (!Sess || !Sess->CanEditBookPage())
	{
		return false;
	}
	// The session keeps the page's text with plain line breaks; typing stops at the page's limit (the server never checks it).
	const FString Plain = Text.Replace(TEXT("\r\n"), TEXT("\n"));
	const FString Cut = PersonalUIQuestsModel::LimitText(Plain, FMath::Min(Sess->GetBookInfo().MaxCharsPerPage, 65535));
	return Sess->SetBookPageText(Cut);
}

bool SaveBookText(const TCHAR* Source)
{
	FACESession* Sess = Session();
	if (!Sess || !Sess->GetBookInfo().bOpen)
	{
		return false;
	}
	const bool bSent = FPersonalNewInterface::SaveBookPage(*Sess, Sess->GetBookInfo().CurrentPage);
	Log(FString::Printf(TEXT("books (%s): page %d %s"), Source, Sess->GetBookInfo().CurrentPage + 1, bSent ? TEXT("sent (changed)") : TEXT("not sent (not changed, or it cannot be changed)")));
	ReadNow();
	return bSent;
}

bool AddBookPage(const TCHAR* Source)
{
	FACESession* Sess = Session();
	if (!Sess)
	{
		return false;
	}
	const FACEBookInfo& B = Sess->GetBookInfo();
	if (B.NumPages < B.MaxPages && Queue(*Sess, FState::EQueued::Add, B.NumPages, TEXT("New Page"), Source))
	{
		return true;
	}
	const bool bAdded = FPersonalNewInterface::AddBookPage(*Sess);
	Log(FString::Printf(TEXT("books (%s): New Page: %s (%d of %d pages)"), Source, bAdded ? TEXT("asked") : TEXT("not available"), B.NumPages, B.MaxPages));
	ReadNow();
	return bAdded;
}

FPersonalUIConfirmForm DeleteBookPageForm(int32 PageIndex)
{
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("QuestsDeleteBookPage");
	Form.Title = TEXT("Delete Page");
	Form.Text = FString::Printf(TEXT("Delete <Name>Page %d</>?"), PageIndex + 1);
	Form.Buttons = {TEXT("Cancel"), TEXT("Delete")};
	Form.Cancel = TEXT("Cancel");
	return Form;
}

bool AskDeleteBookPage(const TCHAR* Source)
{
	FACESession* Sess = Session();
	if (!Sess || !FPersonalNewInterface::CanAskDeleteBookPage(*Sess))
	{
		Log(FString::Printf(TEXT("books (%s): Delete Page: not available on this page"), Source));
		return false;
	}
	const int32 Page = Sess->GetBookInfo().CurrentPage;
	const int32 Guid = Sess->GetBookInfo().BookGuid;
	return Ask(DeleteBookPageForm(Page), TEXT("Delete"), FString::Printf(TEXT("books delete page %d"), Page + 1), [Page, Guid]
	{
		FACESession* S = Session();
		if (S && S->GetBookInfo().bOpen && S->GetBookInfo().BookGuid == Guid && S->GetBookInfo().CurrentPage == Page)
		{
			if (Queue(*S, FState::EQueued::Delete, Page, TEXT("Delete Page"), TEXT("the question")))
			{
				return;
			}
			const bool bSent = FPersonalNewInterface::DeleteBookPage(*S);
			Log(FString::Printf(TEXT("books: page %d %s"), Page + 1, bSent ? TEXT("delete sent") : TEXT("not deleted (it cannot be deleted now)")));
			ReadNow();
		}
	}, Source);
}

FPersonalUIBackpackIcons BookIcons(const FPersonalUIBookItem& Book)
{
	return Env().Icons ? Env().Icons(Book) : FPersonalUIBackpackIcons();
}

// --- The question --------------------------------------------------------------------------------------------------------------

bool IsQuestionOpen()
{
	return State().bQuestionOpen;
}

bool AnswerQuestion(const FString& Answer)
{
	FState& S = State();
	if (!S.bQuestionOpen)
	{
		return false;
	}
	const FString Action = S.QuestionAction;
	const bool bAction = Answer.Equals(Action, ESearchCase::IgnoreCase);
	// The real window answers through its own buttons, Escape and the close box (which answer Cancel).
	if (!S.TestEnv)
	{
		if (const TSharedPtr<SPersonalUIConfirm> Q = PersonalUIQuestion::Current())
		{
			if (Answer.Equals(TEXT("escape"), ESearchCase::IgnoreCase))
			{
				Q->AnswerCancel(TEXT("escape"));
			}
			else if (Answer.Equals(TEXT("close"), ESearchCase::IgnoreCase))
			{
				Q->AnswerClose();
			}
			else
			{
				Q->Answer(bAction ? Action : FString(TEXT("Cancel")));
			}
			return true;
		}
	}
	const TFunction<void(const FString&)> Do = S.QuestionAnswer;
	if (Do)
	{
		Do(bAction ? Action : FString(TEXT("Cancel")));
	}
	return true;
}

// --- The takeover --------------------------------------------------------------------------------------------------------------

int32 PageForRetailTab(const FString& Tab)
{
	if (Tab == TEXT("ContractsPage"))
	{
		return int32(EPersonalUIQuestsPage::Contracts);
	}
	if (Tab == TEXT("JournalPage") || Tab == TEXT("PageListPage"))
	{
		return int32(EPersonalUIQuestsPage::Journal);
	}
	return INDEX_NONE;
}

void RegisterTakeover()
{
	UnregisterTakeover();
	// Retail's Quests panel: a tab (the journal keys) opens its page; none (the Contract journal key, the toolbar's quill) brings a
	// window on the section to the front, else opens the section on its key page (Contracts).
	FPersonalNewInterface::FPageTakeover Panel;
	Panel.Page = TEXT("QuestManagementPanel_Field");
	Panel.Open = [](const FString& Tab)
	{
		const int32 Section = QuestsSection();
		const int32 Page = PageForRetailTab(Tab);
		if (Page == INDEX_NONE)
		{
			for (const FString& Id : PersonalUIMenu::OpenWindows())
			{
				if (PersonalUIMenu::SectionOf(Id) == Section)
				{
					PersonalUIWindows::Raise(Id);
					Log(FString::Printf(TEXT("retail quests panel: '%s' comes to the front"), *Id));
					return;
				}
			}
		}
		const FString Showing = PersonalUIMenu::FindShowing(Section, Page == INDEX_NONE ? PersonalUIMenu::KeyPage(Section) : Page);
		if (!Showing.IsEmpty())
		{
			PersonalUIWindows::Raise(Showing);
		}
		else
		{
			PersonalUIMenu::SectionKey(Section, Page, TEXT("retail quests panel"));
		}
		Log(FString::Printf(TEXT("retail quests panel (tab '%s'): the new page shows in '%s'"), *Tab, *PersonalUIMenu::FrontWindow()));
	};
	Panel.IsOpen = [](const FString& Tab)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		const int32 Page = PageForRetailTab(Tab);
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == QuestsSection() && (Page == INDEX_NONE || PersonalUIMenu::PageOf(Front) == Page);
	};
	Panel.Close = []
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		if (!Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == QuestsSection())
		{
			PersonalUIMenu::Close(Front, TEXT("retail quests panel"));
		}
	};
	State().TakeoverIds.Add(FPersonalNewInterface::RegisterPage(MoveTemp(Panel)));

	// Retail's book window (the server opened a book: one used from a pack, by the use key, or one in the world): Books shows it.
	// The binder asks for it again on every change of the open book; the page follows those itself.
	FPersonalNewInterface::FPageTakeover Book;
	Book.Page = TEXT("BookPanel_Field");
	Book.Open = [](const FString&)
	{
		FState& S = State();
		FACESession* Sess = Session();
		if (!Sess || !Sess->GetBookInfo().bOpen)
		{
			return;
		}
		const int32 Guid = Sess->GetBookInfo().BookGuid;
		const bool bPage = AnyPage(EPersonalUIQuestsPage::Books);
		if (bPage && (Guid == S.ShownBookGuid || Guid == S.RequestedBook))
		{
			return;
		}
		// Plan 46: the reply for a book chosen before the last choice (the server answers in order): the choice stays, and the
		// book asked for last replaces it when its reply comes.
		if (bPage && S.RequestedBook != 0 && S.RequestedBook == S.ChosenBook && FPlatformTime::Seconds() - S.RequestedAt < 3.0)
		{
			Log(FString::Printf(TEXT("retail book window: book 0x%08X came after 0x%08X was chosen; the choice stays"), uint32(Guid), uint32(S.RequestedBook)));
			return;
		}
		S.ChosenBook = Guid;
		S.ShownBookGuid = Guid;
		const int32 Section = QuestsSection();
		const int32 Books = int32(EPersonalUIQuestsPage::Books);
		const FString Showing = PersonalUIMenu::FindShowing(Section, Books);
		if (!Showing.IsEmpty())
		{
			PersonalUIWindows::Raise(Showing);
		}
		else
		{
			PersonalUIMenu::SectionKey(Section, Books, TEXT("retail book window"));
		}
		Log(FString::Printf(TEXT("retail book window: book 0x%08X shows on Books in '%s'"), uint32(Guid), *PersonalUIMenu::FrontWindow()));
	};
	Book.IsOpen = [](const FString&)
	{
		return !PersonalUIMenu::FindShowing(QuestsSection(), int32(EPersonalUIQuestsPage::Books)).IsEmpty();
	};
	Book.Close = []
	{
		const FString Showing = PersonalUIMenu::FindShowing(QuestsSection(), int32(EPersonalUIQuestsPage::Books));
		if (!Showing.IsEmpty())
		{
			PersonalUIMenu::Close(Showing, TEXT("retail book window"));
		}
	};
	State().TakeoverIds.Add(FPersonalNewInterface::RegisterPage(MoveTemp(Book)));
}

void UnregisterTakeover()
{
	for (const int32 Id : State().TakeoverIds)
	{
		FPersonalNewInterface::Unregister(Id);
	}
	State().TakeoverIds.Reset();
}

FString Describe()
{
	const FState& S = State();
	const FPersonalUIQuestsSnapshot& Snap = S.Snapshot;
	if (!Snap.bValid && !S.bTestSnapshot)
	{
		return TEXT("no character");
	}
	TArray<FString> Contracts;
	for (const FPersonalUIContract& C : SortedContracts())
	{
		Contracts.Add(FString::Printf(TEXT("%d '%s' [%s]"), C.Id, *C.Name, *C.Status));
	}
	TArray<FString> Books;
	for (const FPersonalUIBookItem& B : Snap.Books)
	{
		Books.Add(FString::Printf(TEXT("0x%08X '%s'%s"), uint32(B.Guid), *B.Name, B.bCarried ? TEXT("") : TEXT(" (not carried)")));
	}
	const FPersonalUIOpenBook& Bk = Snap.Book;
	const FString BookLine = Bk.bOpen
		? FString::Printf(TEXT("open book 0x%08X: page %d of %d (limit %d pages, %d characters a page), author '%s', %s%s%s, text %d characters"), uint32(Bk.Guid),
			Bk.CurrentPage + 1, Bk.NumPages, Bk.MaxPages, Bk.MaxChars, *PersonalUIQuestsModel::AuthorText(Bk.Author),
			Bk.bCanChange ? TEXT("can change") : TEXT("read-only"), Bk.bCanDelete ? TEXT(", can delete") : TEXT(""),
			Bk.bWritePending ? TEXT(", a write waits") : TEXT(""), PersonalUIQuestsModel::TextLength(Bk.Text))
		: FString(TEXT("no book open"));
	const FJournalState& J = S.Journal;
	return FString::Printf(TEXT("%d contracts, sorted by %s%s: %s; journal %s: %d pages, page %s selected, search '%s'; books: %s; %s"),
		Snap.Contracts.Num(), S.SortBy == EPersonalUIContractSort::Name ? TEXT("Contract") : TEXT("Status"), S.bReverse ? TEXT(" reversed") : TEXT(""),
		Contracts.Num() ? *FString::Join(Contracts, TEXT(", ")) : TEXT("none"), J.Path.IsEmpty() ? TEXT("(none)") : *FPaths::GetCleanFilename(J.Path),
		J.Pages.Num(), *PageWords(J.Selected), *J.Search, Books.Num() ? *FString::Join(Books, TEXT(", ")) : TEXT("none"), *BookLine);
}

void SetEnvForTests(const FEnv* InEnv)
{
	FState& S = State();
	S.TestEnv = InEnv;
	S.bQuestionOpen = false;
	S.QuestionAnswer = nullptr;
}

void SetSnapshotForTests(const FPersonalUIQuestsSnapshot* Snapshot)
{
	FState& S = State();
	S.bTestSnapshot = Snapshot != nullptr;
	S.TestBase = Snapshot ? *Snapshot : FPersonalUIQuestsSnapshot();
	S.Snapshot = FPersonalUIQuestsSnapshot();
	if (S.bTestSnapshot)
	{
		S.Snapshot = S.TestBase;
		ReadBook(S.Snapshot);
	}
	FeedPages();
}

void ResetForTests()
{
	FState& S = State();
	S.Journal = FJournalState();
	S.SortBy = EPersonalUIContractSort::Name;
	S.bReverse = false;
	S.SelectedContract.Reset();
	S.ChosenBook = 0;
	S.RequestedBook = 0;
	S.RequestedAt = 0.0;
	S.bBookShown = false;
	S.ShownBookGuid = 0;
	S.Queued = FState::EQueued::None;
	S.NextRead = 0.0;
	S.NextJournalCheck = 0.0;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Console

namespace PersonalUIQuests
{
namespace
{
	/** The page of a kind in the front main menu window, else the first open one of that kind (any kind: Kind unset). */
	TSharedPtr<SPersonalUIQuestsPage> FrontPage(TOptional<EPersonalUIQuestsPage> Kind = TOptional<EPersonalUIQuestsPage>())
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		TSharedPtr<SPersonalUIQuestsPage> First;
		for (const TSharedRef<SPersonalUIQuestsPage>& P : Pages())
		{
			if (Kind.IsSet() && P->GetPage() != Kind.GetValue())
			{
				continue;
			}
			if (P->GetWindowId() == Front)
			{
				return P;
			}
			if (!First)
			{
				First = P;
			}
		}
		return First;
	}

	/** A contract by its place in the list (1 is the first), its id (a larger number) or its name. */
	int32 FindContract(const SPersonalUIQuestsPage& Page, const FString& Word)
	{
		const TArray<int32>& Ids = Page.GetContractIds();
		if (Word.IsNumeric())
		{
			const int32 N = FCString::Atoi(*Word);
			return N >= 1 && N <= Ids.Num() ? Ids[N - 1] : Ids.Contains(N) ? N : 0;
		}
		for (const FPersonalUIContract& C : Current().Contracts)
		{
			if (C.Name.Equals(Word, ESearchCase::IgnoreCase))
			{
				return C.Id;
			}
		}
		return 0;
	}

	/** A book by its place in the Book dropdown (1 is the first; -1 the last), its id or its name. */
	int32 FindBook(const FString& Word)
	{
		const TArray<FPersonalUIBookItem>& Books = Current().Books;
		if (Word.StartsWith(TEXT("-")) && Word.RightChop(1).IsNumeric())
		{
			const int32 N = FCString::Atoi(*Word.RightChop(1));
			return N >= 1 && N <= Books.Num() ? Books[Books.Num() - N].Guid : 0;
		}
		if (Word.IsNumeric())
		{
			const int32 N = FCString::Atoi(*Word);
			return N >= 1 && N <= Books.Num() ? Books[N - 1].Guid : Current().FindBook(N) ? N : 0;
		}
		for (const FPersonalUIBookItem& B : Books)
		{
			if (B.Name.Equals(Word, ESearchCase::IgnoreCase))
			{
				return B.Guid;
			}
		}
		// Else the first whose name contains the words.
		for (const FPersonalUIBookItem& B : Books)
		{
			if (!Word.IsEmpty() && B.Name.Contains(Word, ESearchCase::IgnoreCase))
			{
				return B.Guid;
			}
		}
		return 0;
	}

	FString Unescape(const FString& Text)
	{
		return Text.Replace(TEXT("\\n"), TEXT("\n"));
	}

	FString DescribePage(const SPersonalUIQuestsPage& Page)
	{
		if (Page.GetPage() == EPersonalUIQuestsPage::Contracts)
		{
			const FPersonalUIContract* C = Page.GetShown().FindContract(Page.GetSelectedContract());
			const FString Selected = C ? FString::Printf(TEXT("%d '%s': Status '%s', Contact '%s', Contact Location '%s', Quest Area '%s', Timing '%s', text %d lines"),
				C->Id, *C->Name, *C->Status, *C->Contact, *C->ContactLocation, *C->QuestArea, *C->Timing, Page.GetContractTextLines().Num()) : FString(TEXT("none"));
			return FString::Printf(TEXT("Contracts in '%s': %d listed; selected %s; Abandon %s"), *Page.GetWindowId(), Page.GetContractIds().Num(), *Selected,
				Page.GetAbandon() && Page.GetAbandon()->IsEnabled() ? TEXT("available") : TEXT("not shown or not available"));
		}
		if (Page.GetPage() == EPersonalUIQuestsPage::Journal)
		{
			const TArray<FPersonalUIJournalPage>& P = JournalPages();
			const int32 Sel = JournalSelected();
			TArray<FString> Rows;
			for (const int32 I : Page.GetJournalRowIndexes())
			{
				Rows.Add(FString::Printf(TEXT("%d '%s' [%s]"), I + 1, *P[I].Title, *P[I].Label));
			}
			const FPersonalUIJournalPage Empty;
			const FPersonalUIJournalPage& S = P.IsValidIndex(Sel) ? P[Sel] : Empty;
			return FString::Printf(TEXT("Journal in '%s': list %s; selected %d: Title '%s', Label '%s', Location '%s', Notes %d characters; Up %s, Down %s"),
				*Page.GetWindowId(), *FString::Join(Rows, TEXT(", ")), Sel + 1, *S.Title, *S.Label, *S.Location, S.Notes.Len(),
				CanMoveJournalPage(-1) ? TEXT("available") : TEXT("not available"), CanMoveJournalPage(1) ? TEXT("available") : TEXT("not available"));
		}
		return FString::Printf(TEXT("Books in '%s': %d in the dropdown, shown 0x%08X; %s form; Page '%s'; New Page %s, Delete Page %s"), *Page.GetWindowId(),
			Page.GetBookIds().Num(), uint32(ShownBook()), Page.IsWritingForm() ? TEXT("writing") : TEXT("reading"),
			Page.GetPageSelect() ? *Page.GetPageSelect()->GetSelectedText() : TEXT(""),
			Page.GetNewPageButton() && Page.GetNewPageButton()->IsEnabled() ? TEXT("available") : TEXT("not available"),
			Page.GetDeletePageButton() && Page.GetDeletePageButton()->IsEnabled() ? TEXT("available") : TEXT("not available"));
	}

	void Press(const TSharedPtr<SPersonalUIPressable>& Piece, const TCHAR* Name)
	{
		if (Piece && Piece->CanAct())
		{
			Piece->Click();
		}
		else
		{
			Log(FString::Printf(TEXT("(console): %s: not available"), Name));
		}
	}

	void RunJournal(const TArray<FString>& Args)
	{
		const FString What = Args.Num() > 1 ? Args[1].ToLower() : FString();
		const FString Text = Unescape(Args.Num() > 2 ? FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")) : FString());
		LoadJournal();
		if (What == TEXT("file"))
		{
			Log(FString::Printf(TEXT("(console): journal file %s: %d pages"), *JournalPath(), JournalPages().Num()));
			return;
		}
		const TSharedPtr<SPersonalUIQuestsPage> Page = FrontPage(EPersonalUIQuestsPage::Journal);
		if (!Page)
		{
			Log(TEXT("(console): no Journal page is open"));
			return;
		}
		if (What == TEXT("select"))
		{
			if (const TSharedPtr<SPersonalUIQuestsRow> Row = Page->GetJournalRow(FCString::Atoi(*Text) - 1))
			{
				Row->Click();
			}
			else
			{
				Log(FString::Printf(TEXT("(console): journal select '%s': not in the list"), *Text));
			}
		}
		else if (What == TEXT("add"))
		{
			Press(Page->GetNewButton(), TEXT("journal add"));
		}
		else if (What == TEXT("delete"))
		{
			Press(Page->GetDeleteButton(), TEXT("journal delete"));
		}
		else if (What == TEXT("up"))
		{
			Press(Page->GetUpGem(), TEXT("journal up"));
		}
		else if (What == TEXT("down"))
		{
			Press(Page->GetDownGem(), TEXT("journal down"));
		}
		else if (What == TEXT("record"))
		{
			Press(Page->GetRecordButton(), TEXT("journal record"));
		}
		else if (What == TEXT("reset"))
		{
			Press(Page->GetResetButton(), TEXT("journal reset"));
		}
		else if (What == TEXT("search"))
		{
			SetJournalSearch(Text, TEXT("console"));
		}
		else if (What == TEXT("title") || What == TEXT("label") || What == TEXT("notes") || What == TEXT("location"))
		{
			const EPersonalUIJournalField Field = What == TEXT("title") ? EPersonalUIJournalField::Title : What == TEXT("label") ? EPersonalUIJournalField::Label
				: What == TEXT("notes") ? EPersonalUIJournalField::Notes : EPersonalUIJournalField::Location;
			EditJournal(Field, Text, TEXT("console"));
		}
		else
		{
			Log(FString::Printf(TEXT("(console): journal '%s': unknown"), *What));
			return;
		}
		Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
	}

	void RunBooks(const FString& V, const FString& Rest)
	{
		const TSharedPtr<SPersonalUIQuestsPage> Page = FrontPage(EPersonalUIQuestsPage::Books);
		if (!Page)
		{
			Log(TEXT("(console): no Books page is open"));
			return;
		}
		if (V == TEXT("book"))
		{
			const int32 Index = Page->GetBookIds().IndexOfByKey(FindBook(Rest));
			if (Page->GetBookSelect() && Index != INDEX_NONE)
			{
				Page->GetBookSelect()->Pick(Index);
			}
			else
			{
				Log(FString::Printf(TEXT("(console): book '%s': not in the dropdown"), *Rest));
			}
		}
		else if (V == TEXT("page"))
		{
			const int32 Index = FCString::Atoi(*Rest) - 1;
			if (Page->GetPageSelect() && Page->GetPageSelect()->GetOptions().IsValidIndex(Index))
			{
				Page->GetPageSelect()->Pick(Index);
			}
			else
			{
				Log(FString::Printf(TEXT("(console): page '%s': not in the dropdown"), *Rest));
			}
		}
		else if (V == TEXT("write"))
		{
			const TSharedPtr<SPersonalUITextInput> Area = Page->GetBookArea();
			if (!Area || Area->IsReadOnly())
			{
				Log(TEXT("(console): write: this page cannot be written in"));
			}
			else
			{
				// As typing: the text (cut at the page's limit), kept by the session; nothing is sent.
				const FString Typed = SPersonalUITextInput::CutToLength(Unescape(Rest), Area->GetMaxLength());
				TypeBookText(Typed, TEXT("console"));
				Log(FString::Printf(TEXT("(console): write: %d characters typed (the page's limit %d), not sent"), PersonalUIQuestsModel::TextLength(Typed), Area->GetMaxLength()));
			}
		}
		else if (V == TEXT("save"))
		{
			SaveBookText(TEXT("console: the text area lost the keyboard"));
		}
		else if (V == TEXT("newpage"))
		{
			Press(Page->GetNewPageButton(), TEXT("newpage"));
		}
		else if (V == TEXT("deletepage"))
		{
			Press(Page->GetDeletePageButton(), TEXT("deletepage"));
		}
		else
		{
			Log(FString::Printf(TEXT("(console): unknown '%s'"), *V));
			return;
		}
		ReadNow();
		Log(FString::Printf(TEXT("(console): %s; %s"), *DescribePage(*Page), *Describe()));
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Quests"),
		TEXT("New interface, stage E3: the Quests section. <Contracts|Journal|Books> [new] (shows the page in the front main menu window, or opens one); ")
		TEXT("select <n|id|name> (a click on a contract); sort <contract|status> (a click on a column head); abandon (Abandon: the question); ")
		TEXT("answer <Abandon|Delete|Cancel|escape|close> (the open question); ")
		TEXT("journal <select <n>|add|delete|up|down|record|reset|title <text>|label <text>|notes <text>|location <text>|search <text>|file> ")
		TEXT("(the Journal's controls, add is New; a field's text as typed, \\n a line break); book <n|-n|id|name> (the Book dropdown; -1 the last); page <n> (the Page dropdown); ")
		TEXT("write <text> (typed in the text area, \\n a line break; not sent); save (the text area loses the keyboard: sent when changed); newpage; ")
		TEXT("deletepage (the question); use <n|-n|name> (a carried book used, as a double click in the Backpack); selfselect (selects one's own character, for the server's admin commands); server <command> (sends '@<command>', ")
		TEXT("ace-test); log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FString Verb = Args.Num() ? Args[0] : FString(TEXT("log"));
			const FString Rest = Args.Num() > 1 ? FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")) : FString();
			ReadNow();
			const int32 Section = QuestsSection();
			for (const EPersonalUIQuestsPage P : {EPersonalUIQuestsPage::Contracts, EPersonalUIQuestsPage::Journal, EPersonalUIQuestsPage::Books})
			{
				// The page alone, or with new (journal <action> is the Journal's own controls).
				if (Verb.Equals(PersonalUIMenu::PageName(Section, int32(P)), ESearchCase::IgnoreCase) && (Args.Num() == 1 || (Args.Num() == 2 && Rest.Equals(TEXT("new"), ESearchCase::IgnoreCase))))
				{
					const FString Front = PersonalUIMenu::FrontWindow();
					if (Rest.Equals(TEXT("new"), ESearchCase::IgnoreCase) || Front.IsEmpty())
					{
						PersonalUIMenu::OpenNew(Section, int32(P), Front, TEXT("console"));
					}
					else
					{
						PersonalUIMenu::Show(Front, Section, int32(P), TEXT("console"));
					}
					Log(FString::Printf(TEXT("(console): %s"), *PersonalUIMenu::Describe(PersonalUIMenu::FrontWindow())));
					return;
				}
			}
			const FString V = Verb.ToLower();
			if (V == TEXT("log"))
			{
				Log(FString::Printf(TEXT("(console): %s"), *Describe()));
				if (const TSharedPtr<SPersonalUIQuestsPage> Page = FrontPage())
				{
					Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
				}
				return;
			}
			if (V == TEXT("answer"))
			{
				Log(FString::Printf(TEXT("(console): answer %s: %s"), *Rest, AnswerQuestion(Rest) ? TEXT("given") : TEXT("no question is open")));
				return;
			}
			if (V == TEXT("selfselect"))
			{
				if (UACEClientSubsystem* C = Client())
				{
					C->SelectObject(C->GetPlayerGuid());
					Log(TEXT("(console): selfselect: one's own character is selected"));
				}
				return;
			}
			if (V == TEXT("server"))
			{
				// Test runs on ace-test: the server's admin commands (@contract bestow <id>, @ci <wcid>, ...).
				if (UACEClientSubsystem* C = Client(); C && !Rest.IsEmpty())
				{
					C->SendChatMessage(TEXT("@") + Rest);
					Log(FString::Printf(TEXT("(console): sent '@%s'"), *Rest));
				}
				return;
			}
			if (V == TEXT("sort"))
			{
				ClickHead(Rest.Equals(TEXT("status"), ESearchCase::IgnoreCase) ? EPersonalUIContractSort::Status : EPersonalUIContractSort::Name, TEXT("console"));
				Log(FString::Printf(TEXT("(console): %s"), *Describe()));
				return;
			}
			if (V == TEXT("select") || V == TEXT("abandon"))
			{
				const TSharedPtr<SPersonalUIQuestsPage> Page = FrontPage(EPersonalUIQuestsPage::Contracts);
				if (!Page)
				{
					Log(TEXT("(console): no Contracts page is open"));
					return;
				}
				if (V == TEXT("select"))
				{
					if (const TSharedPtr<SPersonalUIQuestsRow> Row = Page->GetContractRow(FindContract(*Page, Rest)))
					{
						Row->Click();
					}
					else
					{
						Log(FString::Printf(TEXT("(console): select '%s': no such contract in the list"), *Rest));
					}
				}
				else
				{
					Press(Page->GetAbandon(), TEXT("abandon"));
				}
				Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
				return;
			}
			if (V == TEXT("journal"))
			{
				RunJournal(Args);
				return;
			}
			if (V == TEXT("use"))
			{
				// Test runs: a carried book used as a double click in the Backpack does it (the server opens the book; Books shows it).
				const int32 Guid = FindBook(Rest);
				const FPersonalUIBookItem* Book = Current().FindBook(Guid);
				if (Book && Book->bCarried)
				{
					PersonalUIBackpack::ItemDoubleClicked(Guid);
					Log(FString::Printf(TEXT("(console): use '%s' (0x%08X): used as a double click in the Backpack does"), *Book->Name, uint32(Guid)));
				}
				else
				{
					Log(FString::Printf(TEXT("(console): use '%s': no such carried book"), *Rest));
				}
				return;
			}
			RunBooks(V, Rest);
		}));
}
}
