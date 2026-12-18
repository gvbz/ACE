// New interface, Global Inventory: what the window shows (PersonalUIGlobalInventory.h).
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "ACEClientSubsystem.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIFilePicker.h"
#include "Personal/UI/PersonalUIFindTarget.h"
#include "Personal/UI/PersonalUIItemDb.h"
#include "Personal/UI/PersonalUITargetBar.h"

namespace PersonalUIGlobalInventoryModelData
{
	/** By character, A to Z: gvbz's default (2026-12-16); before it the current character first. */
	const TCHAR* StartSort()
	{
		return PersonalUIDefaultLayout::IsEnabled() ? TEXT("ch+") : TEXT("cur");
	}
	using namespace PersonalUIGlobalInventory;
	using namespace PersonalUIGlobalInventoryRules;
	const TCHAR* const IniSection = TEXT("Personal.UI");

	/** Another character's rows, built from its file once per time stamp. */
	struct FOther
	{
		FDateTime Stamp;
		bool bLoading = false;
		bool bLoaded = false;
		int32 Items = 0;
		int64 Updated = 0;
		bool bImported = false;
		TArray<FRow> Rows;
		/** The file as read, for a row's hover card. */
		PersonalUIItemDb::FCharacter Data;
	};

	/** A character's record of a row: its packs and worn items, or the storage of the row's name ("Storage" when unnamed). */
	const PersonalUIItemDb::FItem* FindRecord(const PersonalUIItemDb::FCharacter& C, const FString& Storage, int32 Guid)
	{
		if (Storage.IsEmpty())
		{
			return C.FindItem(Guid);
		}
		for (const PersonalUIItemDb::FStorage& Box : C.Storages)
		{
			if ((Box.Name.IsEmpty() ? FString(TEXT("Storage")) : Box.Name) == Storage)
			{
				if (const PersonalUIItemDb::FItem* It = Box.Items.FindByPredicate([Guid](const PersonalUIItemDb::FItem& Each) { return Each.Guid == Guid; }))
				{
					return It;
				}
			}
		}
		return nullptr;
	}

	struct FState
	{
		bool bLoaded = false;
		bool bMemoryOnly = false;
		FString LoadedFrom;
		bool bAppraise = true;
		bool bSearchContainers = true;
		ETab Tab = ETab::Inventory;
		FFilter Filter;
		FSort Sort = TEXT("cur");

		// The rows.
		FString Server;
		FString Me;
		uint64 SeenRevision = MAX_uint64;
		double NextLook = 0.0;
		TArray<FRow> MyRows;
		TMap<FString, FOther> Others;
		int32 DataSerial = 0;
		int32 RowBuilds = 0;

		// The result.
		FResult Result;
		int32 ResultData = -1;
		FFilter ResultFilter;
		FSort ResultSort;
		/** The sorted order of all rows, kept while the rows and the sort stay. */
		TArray<int32> Order;
		int32 OrderData = -1;
		FSort OrderSort;
		int32 Searches = 0;

		// The selection: character, storage, id.
		FString SelChar, SelStorage;
		int32 SelGuid = 0;

		// The picker and the tests.
		bool bPickerOpen = false;
		TOptional<FString> PickerAnswer;
		TArray<FString> TestChat;
		int32 TestSelected = 0;
		TOptional<bool> QuestionAnswer;
		FString LastQuestion;
		bool bQuestionOpen = false;
	};

	FState& S()
	{
		static FState St;
		// Read once, and again when the settings file is another one (the tests put their own in place of the player's).
		if (!St.bLoaded || (!St.bMemoryOnly && St.LoadedFrom != GGameUserSettingsIni))
		{
			St.bLoaded = true;
			St.LoadedFrom = GGameUserSettingsIni;
			St.bAppraise = true;
			St.bSearchContainers = true;
			St.Tab = ETab::Inventory;
			St.Filter = FFilter();
			St.Sort = StartSort();
			if (GConfig && !St.bMemoryOnly)
			{
				GConfig->GetBool(IniSection, TEXT("GlobalInventoryAppraise"), St.bAppraise, GGameUserSettingsIni);
				GConfig->GetBool(IniSection, TEXT("GlobalInventorySearchContainers"), St.bSearchContainers, GGameUserSettingsIni);
				int32 Tab = 0;
				GConfig->GetInt(IniSection, TEXT("GlobalInventoryTab"), Tab, GGameUserSettingsIni);
				St.Tab = ETab(FMath::Clamp(Tab, 0, NumTabs - 1));
				GConfig->GetString(IniSection, TEXT("GlobalInventoryFilter"), St.Filter.Text, GGameUserSettingsIni);
				int32 Cat = INDEX_NONE;
				GConfig->GetInt(IniSection, TEXT("GlobalInventoryCategory"), Cat, GGameUserSettingsIni);
				St.Filter.Category = Cat >= 0 && Cat < NumCategories ? Cat : INDEX_NONE;
				FString Subs;
				GConfig->GetString(IniSection, TEXT("GlobalInventorySubs"), Subs, GGameUserSettingsIni);
				TArray<FString> List;
				Subs.ParseIntoArray(List, TEXT(","));
				St.Filter.Subs = TSet<FString>(List);
				GConfig->GetBool(IniSection, TEXT("GlobalInventoryDoubles"), St.Filter.bDoubles, GGameUserSettingsIni);
				GConfig->GetBool(IniSection, TEXT("GlobalInventoryWorn"), St.Filter.bWorn, GGameUserSettingsIni);
				GConfig->GetString(IniSection, TEXT("GlobalInventorySort"), St.Sort, GGameUserSettingsIni);
				if (St.Sort.IsEmpty())
				{
					St.Sort = StartSort();
				}
			}
		}
		return St;
	}

	void Save()
	{
		FState& St = S();
		if (!GConfig || St.bMemoryOnly)
		{
			return;
		}
		GConfig->SetBool(IniSection, TEXT("GlobalInventoryAppraise"), St.bAppraise, GGameUserSettingsIni);
		GConfig->SetBool(IniSection, TEXT("GlobalInventorySearchContainers"), St.bSearchContainers, GGameUserSettingsIni);
		GConfig->SetInt(IniSection, TEXT("GlobalInventoryTab"), int32(St.Tab), GGameUserSettingsIni);
		GConfig->SetString(IniSection, TEXT("GlobalInventoryFilter"), *St.Filter.Text, GGameUserSettingsIni);
		GConfig->SetInt(IniSection, TEXT("GlobalInventoryCategory"), St.Filter.Category, GGameUserSettingsIni);
		TArray<FString> Subs = St.Filter.Subs.Array();
		Subs.Sort();
		GConfig->SetString(IniSection, TEXT("GlobalInventorySubs"), *FString::Join(Subs, TEXT(",")), GGameUserSettingsIni);
		GConfig->SetBool(IniSection, TEXT("GlobalInventoryDoubles"), St.Filter.bDoubles, GGameUserSettingsIni);
		GConfig->SetBool(IniSection, TEXT("GlobalInventoryWorn"), St.Filter.bWorn, GGameUserSettingsIni);
		GConfig->SetString(IniSection, TEXT("GlobalInventorySort"), *St.Sort, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	/** A character's rows: its items in packs and worn, then each storage's under the storage's name. */
	void RowsOf(const PersonalUIItemDb::FCharacter& C, TArray<FRow>& Out)
	{
		Out.Reset();
		Out.Reserve(C.ItemCount());
		FRow Row;
		for (const PersonalUIItemDb::FItem& It : C.Items)
		{
			if (BuildRow(It, C.Name, FString(), Row))
			{
				Out.Add(MoveTemp(Row));
			}
		}
		for (const PersonalUIItemDb::FStorage& Box : C.Storages)
		{
			for (const PersonalUIItemDb::FItem& It : Box.Items)
			{
				if (BuildRow(It, C.Name, Box.Name.IsEmpty() ? FString(TEXT("Storage")) : Box.Name, Row))
				{
					Out.Add(MoveTemp(Row));
				}
			}
		}
	}

	UACEClientSubsystem* Client()
	{
		return PersonalUITargetBar::Client();
	}

	void Chat(const FString& Text)
	{
		Log(FString::Printf(TEXT("chat line: '%s'"), *Text));
		S().TestChat.Add(Text);
		if (UACEClientSubsystem* C = Client())
		{
			C->ReceiveChatMessage(Text, FString(), ACEChatMessageType::System);
		}
	}

	/** The result again, when the rows, the filter or the sort changed. */
	void Search()
	{
		FState& St = S();
		if (St.ResultData == St.DataSerial && St.ResultFilter == St.Filter && St.ResultSort == St.Sort)
		{
			return;
		}
		const double Start = FPlatformTime::Seconds();
		FResult& R = St.Result;
		const int32 Serial = R.Serial + 1;
		if (St.ResultData != St.DataSerial)
		{
			// All rows: this character's, then the others' (by name).
			R.Rows.Reset();
			R.Rows.Append(St.MyRows);
			TArray<FString> Names;
			St.Others.GetKeys(Names);
			Names.Sort();
			TSet<FString> With;
			if (St.MyRows.Num() > 0) With.Add(St.Me);
			for (const FString& N : Names)
			{
				const FOther& O = St.Others[N];
				R.Rows.Append(O.Rows);
				if (O.Rows.Num() > 0) With.Add(N);
			}
			R.Characters = With.Num();
		}
		if (St.OrderData != St.DataSerial || St.OrderSort != St.Sort)
		{
			St.Order = Order(R.Rows, St.Sort, St.Me);
			St.OrderData = St.DataSerial;
			St.OrderSort = St.Sort;
		}
		const FQuery Q = ParseText(St.Filter.Text);
		R.Error = Q.Error;
		R.Shown.Reset();
		R.Matches = 0;
		R.bWeaponsListed = false;
		for (const int32 I : St.Order)
		{
			if (Matches(R.Rows[I], St.Filter, Q))
			{
				if (++R.Matches <= ResultLimit)
				{
					R.Shown.Add(I);
					R.bWeaponsListed |= R.Rows[I].Cat == 'W';
				}
			}
		}
		R.Serial = Serial;
		St.ResultData = St.DataSerial;
		St.ResultFilter = St.Filter;
		St.ResultSort = St.Sort;
		++St.Searches;
		Log(FString::Printf(TEXT("search: %d of %d rows, %d shown, in %.2f ms"), R.Matches, R.Rows.Num(), R.Shown.Num(), (FPlatformTime::Seconds() - Start) * 1000.0));
	}

	void PickFile(TFunction<void(const FString&)> Done)
	{
		FState& St = S();
		if (St.PickerAnswer.IsSet())
		{
			Log(TEXT("Import VGI Database...: the file picker (the test's answer)"));
			Done(St.PickerAnswer.GetValue());
			return;
		}
		// Long check fixes: the picker ran on the game thread, so the client stood still while it was open and
		// the session ended after 75 s (the connection's receive timeout), as Autopack's Import did. Now it has its own thread; the file
		// chosen is imported on the game thread when it closes. Import is not available meanwhile.
		PersonalUIFilePicker::FOptions Options;
		Options.Title = TEXT("Import a Virindi Global Inventory database");
		Options.FilterName = TEXT("Virindi Global Inventory (.db)");
		Options.FilterSpec = TEXT("*.db");
		St.bPickerOpen = true;
		const bool bOpened = PersonalUIFilePicker::Open(Options, [Done = MoveTemp(Done)](bool bOk, const FString& Selected)
		{
			S().bPickerOpen = false;
			if (!bOk)
			{
				Log(TEXT("Import VGI Database...: the file picker could not open"));
				return;
			}
			if (Selected.IsEmpty())
			{
				Log(TEXT("Import VGI Database...: closed without a file"));
				return;
			}
			Done(Selected);
		});
		if (!bOpened)
		{
			St.bPickerOpen = false;
			Log(TEXT("Import VGI Database...: no file picker on this platform"));
			return;
		}
		Log(TEXT("Import VGI Database...: the file picker opens (on its own thread)"));
	}
}

namespace PersonalUIGlobalInventory
{

using namespace PersonalUIGlobalInventoryModelData;

void Log(const FString& Line)
{
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: GlobalInventory %s"), *Line);
}

bool AppraiseAutomatically()
{
	return S().bAppraise;
}

void SetAppraiseAutomatically(bool bOn, const TCHAR* Why)
{
	if (S().bAppraise != bOn)
	{
		S().bAppraise = bOn;
		Save();
		Log(FString::Printf(TEXT("Appraise Items Automatically %s (%s)"), bOn ? TEXT("on") : TEXT("off"), Why));
	}
}

bool SearchContainers()
{
	return S().bSearchContainers;
}

void SetSearchContainers(bool bOn, const TCHAR* Why)
{
	if (S().bSearchContainers != bOn)
	{
		S().bSearchContainers = bOn;
		Save();
		Log(FString::Printf(TEXT("Search Containers While Open %s (%s)"), bOn ? TEXT("on") : TEXT("off"), Why));
	}
}

const TCHAR* TabName(ETab Tab)
{
	static const TCHAR* const Names[NumTabs] = {TEXT("Global Inventory"), TEXT("Characters"), TEXT("Settings")};
	return Names[FMath::Clamp(int32(Tab), 0, NumTabs - 1)];
}

ETab LastTab()
{
	return S().Tab;
}

void SetLastTab(ETab Tab)
{
	if (S().Tab != Tab)
	{
		S().Tab = Tab;
		Save();
	}
}

const FFilter& Filter()
{
	return S().Filter;
}

void SetFilter(const FFilter& InFilter, const TCHAR* Why)
{
	FState& St = S();
	if (St.Filter == InFilter)
	{
		return;
	}
	FFilter F = InFilter;
	// One category at a time; its sub-filters only.
	if (F.Category == INDEX_NONE)
	{
		F.Subs.Reset();
	}
	St.Filter = F;
	Save();
	Search();
	Log(FString::Printf(TEXT("filter '%s', category %s, %d sub-filters, Doubles %d, Worn %d (%s): %d matches"), *F.Text,
		F.Category == INDEX_NONE ? TEXT("none") : CategoryLabel(F.Category), F.Subs.Num(), F.bDoubles, F.bWorn, Why, St.Result.Matches));
}

const FSort& Sort()
{
	return S().Sort;
}

void SetSort(const FSort& InSort, const TCHAR* Why)
{
	FState& St = S();
	if (St.Sort == InSort)
	{
		return;
	}
	St.Sort = InSort;
	Save();
	Search();
	Log(FString::Printf(TEXT("sort %s (%s)"), *InSort, Why));
}

void Reset(const TCHAR* Why)
{
	FState& St = S();
	St.Filter = FFilter();
	St.Sort = StartSort();
	Save();
	Search();
	Log(FString::Printf(TEXT("Reset (%s)"), Why));
}

void ClickHead(EColumn Column)
{
	SetSort(NextSort(S().Sort, Column, S().Result.bWeaponsListed), *FString::Printf(TEXT("head %s"), ColumnLabel(Column)));
}

void Update()
{
	FState& St = S();
	const double Now = FPlatformTime::Seconds();
	const FString Server = PersonalUIItemDb::CurrentServer();
	const FString Me = PersonalUIItemDb::CurrentCharacter();
	if (Server != St.Server || Me != St.Me)
	{
		St.Server = Server;
		St.Me = Me;
		St.Others.Reset();
		St.MyRows.Reset();
		St.SeenRevision = MAX_uint64;
		St.NextLook = 0.0;
		St.SelGuid = 0;
		++St.DataSerial;
	}
	// The store's changes, at most twice a second.
	const uint64 Revision = PersonalUIItemDb::Revision();
	if (Revision != St.SeenRevision && Now >= St.NextLook)
	{
		St.SeenRevision = Revision;
		St.NextLook = Now + 0.5;
		const double Start = FPlatformTime::Seconds();
		if (const PersonalUIItemDb::FCharacter* Mine = PersonalUIItemDb::Current())
		{
			RowsOf(*Mine, St.MyRows);
		}
		else
		{
			St.MyRows.Reset();
		}
		++St.RowBuilds;
		// Other characters: their files' time stamps (a stat of each file, no read); a changed one is read on a worker.
		TSet<FString> Seen;
		if (!Server.IsEmpty())
		{
			for (const FString& Name : PersonalUIItemDb::SavedCharacters())
			{
				if (Name == Me)
				{
					continue;
				}
				Seen.Add(Name);
				FOther& O = St.Others.FindOrAdd(Name);
				const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*PersonalUIItemDb::Store::PathOf(Server, Name));
				if (!O.bLoading && (!O.bLoaded || Stamp != O.Stamp))
				{
					O.bLoading = true;
					O.Stamp = Stamp;
					PersonalUIItemDb::Store::LoadInBackground(Server, Name, [Name, Server](bool bLoaded, PersonalUIItemDb::FCharacter&& C)
					{
						FState& S2 = S();
						FOther* Other = S2.Others.Find(Name);
						if (!Other || S2.Server != Server)
						{
							return;
						}
						const double T0 = FPlatformTime::Seconds();
						Other->bLoading = false;
						Other->bLoaded = true;
						Other->Items = bLoaded ? C.ItemCount() : 0;
						Other->Updated = bLoaded ? C.Updated : 0;
						Other->bImported = bLoaded && C.bImported;
						if (bLoaded)
						{
							RowsOf(C, Other->Rows);
							Other->Data = MoveTemp(C);
						}
						else
						{
							Other->Rows.Reset();
							Other->Data = PersonalUIItemDb::FCharacter();
						}
						++S2.DataSerial;
						Log(FString::Printf(TEXT("'%s' read: %d items, %d rows built in %.2f ms"), *Name, Other->Items, Other->Rows.Num(), (FPlatformTime::Seconds() - T0) * 1000.0));
					});
				}
			}
		}
		// Removed characters go.
		for (auto It = St.Others.CreateIterator(); It; ++It)
		{
			if (!Seen.Contains(It.Key()))
			{
				It.RemoveCurrent();
			}
		}
		++St.DataSerial;
		Log(FString::Printf(TEXT("rows of '%s' built: %d in %.2f ms (revision %llu)"), *Me, St.MyRows.Num(), (FPlatformTime::Seconds() - Start) * 1000.0, Revision));
	}
	Search();
}

const FResult& Result()
{
	return S().Result;
}

FString CountText()
{
	const FResult& R = S().Result;
	if (!R.Error.IsEmpty())
	{
		return R.Error;
	}
	return PersonalUIGlobalInventoryRules::CountText(R.Matches, R.Rows.Num(), R.Characters);
}

int32 NumRowBuilds()
{
	return S().RowBuilds;
}

int32 NumSearches()
{
	return S().Searches;
}

void ClickRow(int32 ShownIndex)
{
	FState& St = S();
	if (!St.Result.Shown.IsValidIndex(ShownIndex))
	{
		return;
	}
	const FRow& Row = St.Result.Rows[St.Result.Shown[ShownIndex]];
	St.SelChar = Row.Character;
	St.SelStorage = Row.Storage;
	St.SelGuid = Row.Guid;
	for (const FString& Line : ChatLines(Row, St.Me))
	{
		Chat(Line);
	}
	// This character's item (not one in a storage): selected in the world.
	if (Row.Character == St.Me && Row.Storage.IsEmpty() && Row.Guid != 0)
	{
		St.TestSelected = Row.Guid;
		// The Backpack's own selection too (standards 4.6), first, so the client's selected object agrees with it. Before, only
		// the client's selected object was set (the target window followed), and the slots draw the Backpack's selection, which nothing set.
		PersonalUIBackpack::SelectCarried(Row.Guid, TEXT("a Global Inventory row"));
		PersonalUIFindTarget::SelectInWorld(Row.Guid, TEXT("Global Inventory row"));
	}
	Log(FString::Printf(TEXT("row %d: '%s' of %s 0x%08X"), ShownIndex, *Row.Name, *Row.CharacterText(), uint32(Row.Guid)));
}

bool IsSelected(const FRow& Row)
{
	const FState& St = S();
	return St.SelGuid != 0 && Row.Guid == St.SelGuid && Row.Character == St.SelChar && Row.Storage == St.SelStorage;
}

bool RecordOf(int32 ShownIndex, PersonalUIItemDb::FItem& Out, bool& bLive)
{
	const FState& St = S();
	if (!St.Result.Shown.IsValidIndex(ShownIndex))
	{
		return false;
	}
	const FRow& Row = St.Result.Rows[St.Result.Shown[ShownIndex]];
	const PersonalUIItemDb::FItem* Found = nullptr;
	if (Row.Character == St.Me)
	{
		const PersonalUIItemDb::FCharacter* Mine = PersonalUIItemDb::Current();
		Found = Mine ? FindRecord(*Mine, Row.Storage, Row.Guid) : nullptr;
	}
	else if (const FOther* O = St.Others.Find(Row.Character))
	{
		Found = FindRecord(O->Data, Row.Storage, Row.Guid);
	}
	if (!Found)
	{
		return false;
	}
	Out = *Found;
	bLive = Row.Character == St.Me && Row.Storage.IsEmpty();
	return true;
}

bool IsShown(const FString& Character, const FString& Storage, int32 Guid)
{
	const FState& St = S();
	for (const int32 I : St.Result.Shown)
	{
		const FRow& Row = St.Result.Rows[I];
		if (Row.Guid == Guid && Row.Character == Character && Row.Storage == Storage)
		{
			return true;
		}
	}
	return false;
}

FString ExportShown(const TCHAR* Why)
{
	FState& St = S();
	TArray<const FRow*> Rows;
	for (const int32 I : St.Result.Shown)
	{
		Rows.Add(&St.Result.Rows[I]);
	}
	const FString Folder = FPaths::Combine(PersonalUIItemDb::Store::Root(), TEXT("Export"));
	const FString Name = FString::Printf(TEXT("%s %s.json"), *PersonalUIItemDb::Store::Encode(St.Server.IsEmpty() ? FString(TEXT("Server")) : St.Server), *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H-%M-%S")));
	const FString Path = FPaths::Combine(Folder, Name);
	IFileManager::Get().MakeDirectory(*Folder, true);
	if (!FFileHelper::SaveStringToFile(ExportJson(St.Server, PersonalUIItemDb::UnixNow(), Rows), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Chat(TEXT("Global Inventory: the export could not be written."));
		return FString();
	}
	Chat(FString::Printf(TEXT("Global Inventory: %s items exported to %s"), *Commas(Rows.Num()), *FPaths::ConvertRelativePathToFull(Path)));
	Log(FString::Printf(TEXT("Export JSON (%s): %d rows to '%s'"), Why, Rows.Num(), *Path));
	return Path;
}

FString AgeText(int64 D)
{
	D = FMath::Max<int64>(0, D);
	if (D < 120) return TEXT("Now");
	if (D < 7200) return FString::Printf(TEXT("%lld min ago"), D / 60);
	if (D < 172800) return FString::Printf(TEXT("%lld h ago"), D / 3600);
	return FString::Printf(TEXT("%lld days ago"), D / 86400);
}

TArray<FCharacterLine> CharacterLines()
{
	FState& St = S();
	TArray<FCharacterLine> Out;
	const int64 Now = PersonalUIItemDb::UnixNow();
	TArray<FString> Names;
	St.Others.GetKeys(Names);
	if (PersonalUIItemDb::Current())
	{
		Names.Add(St.Me);
	}
	Names.Sort();
	for (const FString& N : Names)
	{
		FCharacterLine L;
		L.Name = N;
		if (N == St.Me && PersonalUIItemDb::Current())
		{
			L.Items = PersonalUIItemDb::Current()->ItemCount();
			L.Updated = TEXT("Now");
			L.bLoggedIn = true;
		}
		else if (const FOther* O = St.Others.Find(N))
		{
			L.Items = O->Items;
			L.Updated = !O->bLoaded ? FString() : O->bImported ? FString(TEXT("Imported")) : AgeText(Now - O->Updated);
		}
		Out.Add(L);
	}
	return Out;
}

bool CanRemove(const FString& Name)
{
	return !Name.IsEmpty() && Name != S().Me && S().Others.Contains(Name) && !S().bQuestionOpen;
}

void AskRemove(const FString& Name)
{
	FState& St = S();
	if (!CanRemove(Name))
	{
		return;
	}
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("GlobalInventoryRemove");
	Form.Text = FString::Printf(TEXT("Remove <Name>%s</>'s Saved Items?"), *Name);
	Form.Buttons = {TEXT("Cancel"), TEXT("Remove")};
	Form.Cancel = TEXT("Cancel");
	St.LastQuestion = FString::Printf(TEXT("Remove %s's Saved Items?"), *Name);
	const auto OnAnswer = [Name](const FString& Button)
	{
		S().bQuestionOpen = false;
		Log(FString::Printf(TEXT("Remove '%s': %s"), *Name, *Button));
		if (Button == TEXT("Remove"))
		{
			Remove(Name, TEXT("Remove"));
		}
	};
	if (St.QuestionAnswer.IsSet())
	{
		const bool bAccept = St.QuestionAnswer.GetValue();
		St.QuestionAnswer.Reset();
		OnAnswer(bAccept ? TEXT("Remove") : TEXT("Cancel"));
		return;
	}
	UACEClientSubsystem* C = Client();
	UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
	APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
	St.bQuestionOpen = PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, OnAnswer);
	Log(FString::Printf(TEXT("Remove '%s': asked '%s'%s"), *Name, *St.LastQuestion, St.bQuestionOpen ? TEXT("") : TEXT(" (the question cannot be shown)")));
}

bool Remove(const FString& Name, const TCHAR* Why)
{
	FString Reason;
	if (!PersonalUIItemDb::RemoveCharacter(Name, Reason))
	{
		Log(FString::Printf(TEXT("Remove '%s' (%s): not removed, %s"), *Name, Why, *Reason));
		return false;
	}
	S().Others.Remove(Name);
	++S().DataSerial;
	Search();
	Log(FString::Printf(TEXT("Remove '%s' (%s): removed"), *Name, Why));
	return true;
}

bool CanImport()
{
	return !PersonalUIItemDb::IsImporting() && !S().bPickerOpen && !PersonalUIItemDb::CurrentCharacter().IsEmpty();
}

void ImportWithPicker(const TCHAR* Why)
{
	if (!CanImport())
	{
		return;
	}
	PickFile([Why = FString(Why)](const FString& Path) { ImportFile(Path, *Why); });
}

bool ImportFile(const FString& Path, const TCHAR* Why)
{
	FString Reason;
	const bool bStarted = PersonalUIItemDb::StartImport(Path, Reason);
	Log(FString::Printf(TEXT("Import VGI Database... (%s): '%s' %s"), Why, *Path, bStarted ? TEXT("started") : *(TEXT("not started: ") + Reason)));
	return bStarted;
}

void ResetForTests(bool bMemoryOnly)
{
	FState& St = S();
	St = FState();
	St.bMemoryOnly = bMemoryOnly;
	S();
}

void SetPickerAnswerForTests(TOptional<FString> Path)
{
	S().PickerAnswer = MoveTemp(Path);
}

const TArray<FString>& ChatForTests()
{
	return S().TestChat;
}

int32 SelectedInWorldForTests()
{
	return S().TestSelected;
}

void SetQuestionAnswerForTests(TOptional<bool> bAccept)
{
	S().QuestionAnswer = bAccept;
}

const FString& LastQuestionForTests()
{
	return S().LastQuestion;
}

FString Describe()
{
	const FState& St = S();
	return FString::Printf(TEXT("%s of %s: %d rows (%d mine, %d other characters), %d shown of %d matches, sort %s, filter '%s', category %s, %d sub-filters, Doubles %d, Worn %d; row builds %d, searches %d; Appraise Items Automatically %s, Search Containers While Open %s"),
		*St.Me, *St.Server, St.Result.Rows.Num(), St.MyRows.Num(), St.Others.Num(), St.Result.Shown.Num(), St.Result.Matches, *St.Sort, *St.Filter.Text,
		St.Filter.Category == INDEX_NONE ? TEXT("none") : CategoryLabel(St.Filter.Category), St.Filter.Subs.Num(), St.Filter.bDoubles, St.Filter.bWorn, St.RowBuilds, St.Searches,
		St.bAppraise ? TEXT("on") : TEXT("off"), St.bSearchContainers ? TEXT("on") : TEXT("off"));
}
}
