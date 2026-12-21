// New interface, item database: the interface for the Global Inventory build and the client's side (PersonalUIItemDb.h).
#include "Personal/UI/PersonalUIItemDb.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "HAL/IConsoleManager.h"
#include "Personal/PersonalObjectClass.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIFeatures.h"
#include "Personal/UI/PersonalUIGlobalInventory.h"
#include "Personal/UI/PersonalUIItemDbCollect.h"
#include "Personal/UI/PersonalUIItemDbQueue.h"
#include "Personal/UI/PersonalUIItemDbImport.h"
#include "Misc/FileHelper.h"
#include "Tasks/Task.h"
#include "Async/Async.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "ACEDatSubsystem.h"
#include "Engine/GameInstance.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "UI/ACERetailObjectNames.h"

namespace PersonalUIItemDbData
{
	using namespace PersonalUIItemDb;

	struct FState
	{
		FString Server;
		FString Character;
		/** The logged-in character, once read from its file (or new). */
		TOptional<FCharacter> Char;
		uint64 Revision = 0;
		bool bTestSession = false;

		/** Running: in the world with the new interface on and Enable Global Inventory on. */
		bool bRunning = false;
		/** Its file is being read. */
		bool bLoading = false;
		/** The session's inventory counter when the packs were read last; MAX: read at the next look. */
		uint64 SeenInventory = MAX_uint64;
		double NextLook = 0.0;
		/** A change not saved yet, and since when. */
		bool bDirty = false;
		double DirtySince = 0.0;
		double LastSave = -1.0e9;
		int32 Looks = 0;
		// The quiet appraisals.
		FQueue Queue;
		double NextQueueLook = 0.0;
		/** When another quiet appraisal was last out, and since when each of them is out (one out longer than OtherStaleSeconds is
		 *  taken as lost and no longer waited for). */
		double LastOtherQuiet = -1.0e9;
		TMap<int32, double> OtherSince;
		TWeakPtr<FACESession> Listened;
		FDelegateHandle AppraisalHandle;
		/** For the log and the run: replies taken into the store, the start of the current round, items wanted at its start. */
		int32 Replies = 0;
		double RoundStart = 0.0;
		int32 RoundWanted = 0;
		int32 RoundSent = 0;
		double LookMsMax = 0.0;
		double LookMsSum = 0.0;
		// Storage: the open chest or house storage (0: none), when it opened, whether this opening is saved, its contents' signature.
		int32 OpenStorage = 0;
		double StorageOpenedAt = 0.0;
		bool bStorageSaved = false;
		uint32 StorageSig = 0;
		double NextStorageLook = 0.0;
		// The Virindi import: running, its result (once read on the worker), the next character to name and save.
		bool bImporting = false;
		TSharedPtr<PersonalUIItemDbImport::FResult> Import;
		int32 ImportNext = 0;
		double ImportStart = 0.0;
		FString ImportLine;
	};

	FState& S()
	{
		static FState St;
		return St;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: ItemDb %s"), *Text);
	}

	/** The packs are read at most this often after an inventory change. */
	constexpr double LookSeconds = 0.5;
	/** A change is saved this long after it at most (the item database build: at most every 10 seconds). */
	constexpr double SaveSeconds = 10.0;

	UACEClientSubsystem* Client()
	{
		return PersonalUIServerWindows::Client();
	}

	FString MaterialName(int32 Material)
	{
		return Material >= 1 && Material <= 77 ? FString(ACERetailObjectNames::GetMaterialTypeName(uint32(Material))) : FString();
	}

	FLiveItem LiveOf(const FACEWorldObject& O, EPlace Place, int32 Container)
	{
		FLiveItem L;
		L.Guid = O.Guid;
		L.Name = Collect::FullName(O.Name, MaterialName(O.MaterialType));
		L.Class = int32(PersonalObjectClass::Classify(O));
		L.Wcid = O.WeenieClassId;
		L.Icon = O.IconId;
		L.Overlay = O.IconOverlayId;
		L.Underlay = O.IconUnderlayId;
		L.Material = O.MaterialType;
		L.Stack = FMath::Max(1, O.StackSize);
		L.MaxStack = O.MaxStackSize;
		L.ValidSlots = O.ValidLocations;
		L.Coverage = O.ClothingPriority;
		L.Effects = O.UiEffects;
		L.ItemType = int32(O.ItemType);
		L.Structure = O.Structure;
		L.MaxStructure = O.MaxStructure;
		L.Workmanship = O.SalvageWorkmanship >= 0 ? double(O.SalvageWorkmanship) : -1.0;
		L.Place = Place;
		L.Container = Container;
		L.WornSlot = Place == EPlace::Worn ? O.CurrentWieldedLocation : 0;
		return L;
	}

	/** The main pack, the side packs and the worn items, as the client has them now. */
	TArray<FLiveItem> ReadInventory(const FACESession& Session)
	{
		TArray<FLiveItem> Out;
		const TMap<int32, FACEWorldObject>& Objects = Session.GetWorldObjects();
		const int32 Player = Session.GetPlayerGuid();
		TArray<FACEWorldObject> Worn;
		Session.GetEquippedItems(Worn);
		for (const FACEWorldObject& O : Worn)
		{
			Out.Add(LiveOf(O, EPlace::Worn, 0));
		}
		TArray<int32> Packs;
		Packs.Add(Player);
		TArray<int32> Side;
		Session.GetPlayerPackGuids(Side);
		Packs.Append(Side);
		TArray<int32> Guids;
		for (const int32 Pack : Packs)
		{
			Guids.Reset();
			Session.GetPackItemGuids(Pack, Guids);
			for (const int32 Guid : Guids)
			{
				const FACEWorldObject* O = Objects.Find(Guid);
				// An item whose description has not come yet is read at the next change.
				if (O && !O->Name.IsEmpty())
				{
					Out.Add(LiveOf(*O, EPlace::Pack, Pack));
				}
			}
		}
		return Out;
	}

	void MarkChanged(double Now)
	{
		FState& St = S();
		++St.Revision;
		if (St.Char.IsSet())
		{
			St.Char->Updated = UnixNow();
		}
		if (!St.bDirty)
		{
			St.bDirty = true;
			St.DirtySince = Now;
		}
	}

	void SaveNow(const TCHAR* Why)
	{
		FState& St = S();
		if (!St.Char.IsSet())
		{
			return;
		}
		Store::SaveInBackground(*St.Char);
		St.bDirty = false;
		St.LastSave = FPlatformTime::Seconds();
		Log(FString::Printf(TEXT("save of %s (%s, %d items)"), *St.Character, Why, St.Char->ItemCount()));
	}

	/** Leaving the character: its changes saved at once, then nothing kept. */
	void Leave(const TCHAR* Why)
	{
		FState& St = S();
		if (St.Char.IsSet() && St.bDirty)
		{
			SaveNow(Why);
		}
		St.Char.Reset();
		St.bLoading = false;
		St.bDirty = false;
		St.SeenInventory = MAX_uint64;
		St.OpenStorage = 0;
		St.StorageSig = 0;
	}

	/** The packs and worn items compared with the store. */
	void Look(const FACESession& Session, double Now)
	{
		FState& St = S();
		const double Start = FPlatformTime::Seconds();
		const TArray<FLiveItem> Live = ReadInventory(Session);
		const Collect::FResult R = Collect::Reconcile(St.Char->Items, Live, UnixNow());
		const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
		++St.Looks;
		St.LookMsSum += Ms;
		St.LookMsMax = FMath::Max(St.LookMsMax, Ms);
		if (R.Stale > 0)
		{
			// A changed look: three new tries.
			for (const FItem& It : St.Char->Items)
			{
				if (It.bStale)
				{
					St.Queue.Forget(It.Guid);
				}
			}
		}
		if (R.Changed())
		{
			MarkChanged(Now);
			Log(FString::Printf(TEXT("%s: %d added, %d removed, %d moved, %d changed, %d split (%d items, %.2f ms)"), *St.Character, R.Added, R.Removed,
				R.Moved, R.Stale, R.Copied, St.Char->Items.Num(), Ms));
		}
	}

	/** Another quiet appraisal out longer than this is taken as lost (its reply never came) and no longer waited for. */
	constexpr double OtherStaleSeconds = 10.0;

	FString SpellName(int32 Id)
	{
		UACEClientSubsystem* C = Client();
		UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
		FString Name;
		uint32 Icon = 0;
		return Dat && Dat->TryGetSpellInfo(uint32(Id), Name, Icon) && !Name.IsEmpty() ? Name : FString::Printf(TEXT("Spell %d"), Id);
	}

	/** The store's item with this id: in the packs or worn, or in an open storage. */
	FItem* FindStoreItem(int32 Guid)
	{
		FState& St = S();
		if (!St.Char.IsSet())
		{
			return nullptr;
		}
		if (FItem* It = St.Char->FindItem(Guid))
		{
			return It;
		}
		if (FStorage* Open = St.OpenStorage ? St.Char->FindStorage(St.OpenStorage) : nullptr)
		{
			return Open->Items.FindByPredicate([Guid](const FItem& It) { return It.Guid == Guid; });
		}
		return nullptr;
	}

	/** Every appraisal reply of the session: one for an item of the store fills its details (a hand examine's too). */
	void OnReply(const FACEAppraisalInfo& Info)
	{
		FState& St = S();
		if (!St.bRunning || !St.Char.IsSet() || Info.ObjectGuid == 0)
		{
			return;
		}
		const bool bAsked = St.Queue.IsPending(Info.ObjectGuid);
		// A storage item's refusal or late reply slows that opening to one a second.
		if (!Info.bSuccess)
		{
			St.Queue.Refused(Info.ObjectGuid);
		}
		St.Queue.Replied(Info.ObjectGuid, FPlatformTime::Seconds());
		FItem* It = FindStoreItem(Info.ObjectGuid);
		if (!It || !Info.bSuccess || Info.bIsCreature)
		{
			return;
		}
		TSharedRef<const FDetails> D = DetailsOf(Info, SpellName);
		const bool bSame = It->Details.IsValid() && !It->bStale && *It->Details == *D;
		It->Details = D;
		It->Appraised = UnixNow();
		It->bStale = false;
		++St.Replies;
		if (!bSame)
		{
			MarkChanged(FPlatformTime::Seconds());
		}
		if (!bAsked)
		{
			Log(FString::Printf(TEXT("details of '%s' 0x%08X from an appraisal not asked by the store"), *It->Name, uint32(It->Guid)));
		}
	}

	void Listen(const TSharedPtr<FACESession>& Session)
	{
		FState& St = S();
		if (St.Listened == Session)
		{
			return;
		}
		if (const TSharedPtr<FACESession> Old = St.Listened.Pin())
		{
			Old->OnAppraisal.Remove(St.AppraisalHandle);
		}
		St.Listened = Session;
		St.AppraisalHandle = Session ? Session->OnAppraisal.AddLambda([](const FACEAppraisalInfo& Info) { OnReply(Info); }) : FDelegateHandle();
	}

	/** The other quiet appraisals out now (the client's set of background requests, the store's own left out). */
	void WatchOthers(const TSet<int32>& Background, double Now)
	{
		FState& St = S();
		bool bOut = false;
		for (const int32 Guid : Background)
		{
			if (Guid == St.Queue.Pending())
			{
				continue;
			}
			const double Since = St.OtherSince.FindOrAdd(Guid, Now);
			bOut |= Now - Since < OtherStaleSeconds;
		}
		for (auto It = St.OtherSince.CreateIterator(); It; ++It)
		{
			if (!Background.Contains(It.Key()))
			{
				It.RemoveCurrent();
			}
		}
		if (bOut)
		{
			St.LastOtherQuiet = Now;
		}
	}

	/** The store's next quiet appraisal, if one may go now. */
	void Appraise(double Now, bool bOn, TFunctionRef<void(int32 Guid)> Send, TFunctionRef<void(int32 Guid)> Lost)
	{
		FState& St = S();
		const int32 Before = St.Queue.Pending();
		St.Queue.SetOpening(St.OpenStorage);
		TArray<FQueue::FWanted> Wanted;
		for (const FItem& It : St.Char->Items)
		{
			if (It.NeedsAppraisal() && !St.Queue.GaveUp(It.Guid))
			{
				Wanted.Add({It.Guid, It.Place == EPlace::Worn});
			}
		}
		// An open storage's items, after the character's own, while it stays open.
		if (const FStorage* Open = St.OpenStorage ? St.Char->FindStorage(St.OpenStorage) : nullptr)
		{
			for (const FItem& It : Open->Items)
			{
				if (It.NeedsAppraisal() && !St.Queue.GaveUp(It.Guid))
				{
					Wanted.Add({It.Guid, false, true});
				}
			}
		}
		if (Wanted.IsEmpty())
		{
			if (St.RoundWanted > 0)
			{
				Log(FString::Printf(TEXT("appraisals done: %d wanted, %d sent, in %.1f s"), St.RoundWanted, St.RoundSent, Now - St.RoundStart));
				St.RoundWanted = 0;
			}
			return;
		}
		if (St.RoundWanted == 0)
		{
			St.RoundWanted = Wanted.Num();
			St.RoundSent = 0;
			St.RoundStart = Now;
			Log(FString::Printf(TEXT("appraisals: %d items want details"), Wanted.Num()));
		}
		const int32 Guid = St.Queue.Next(Wanted, Now, St.LastOtherQuiet, bOn);
		if (Before != 0 && St.Queue.Pending() != Before)
		{
			// The one before had no reply: no longer kept from the client's examine windows.
			Lost(Before);
		}
		if (Guid != 0)
		{
			++St.RoundSent;
			// No examine window opens for its reply (the own examine window asks PersonalUIAuto first; the client's own windows
			// skip a background reply) and nothing is printed.
			PersonalUIAuto::MarkQuiet(Guid, Now);
			Send(Guid);
			if (const FItem* It = St.Char->FindItem(Guid))
			{
				UE_LOG(LogTemp, Verbose, TEXT("PersonalUI: ItemDb quiet appraisal of '%s' 0x%08X (try %d)"), *It->Name, uint32(Guid), St.Queue.Tries(Guid));
			}
		}
	}

	/** An opened storage's contents may come after its list: saved when complete, or with what is known this long after opening. */
	constexpr double StorageWaitSeconds = 3.0;

	/** What WatchStorage reads of the session: the open outside container, the character, the objects and the contents (tests: stand-ins). */
	struct FStorageView
	{
		int32 OpenGuid = 0;
		int32 PlayerGuid = 0;
		const TMap<int32, FACEWorldObject>* Objects = nullptr;
		const FACESession* Session = nullptr;
		const TMap<int32, TArray<FACEContainerItemRef>>* Contents = nullptr;

		const TArray<FACEContainerItemRef>* ContentsOf(int32 Guid) const
		{
			return Session ? Session->GetContainerContents(Guid) : Contents ? Contents->Find(Guid) : nullptr;
		}
	};

	/**
	 * The house storage of the character's own house open (Collect::IsOwnHouseStorage): its contents saved under its name and
	 * id, again when they change, while it stays open. Any other container is not saved and its items not appraised.
	 */
	void WatchStorage(const FStorageView& View, double Now)
	{
		FState& St = S();
		// Search Containers While Open off: nothing of a storage is saved or appraised (storages saved earlier stay).
		const int32 Guid = PersonalUIGlobalInventory::SearchContainers() ? View.OpenGuid : 0;
		const TMap<int32, FACEWorldObject>& Objects = *View.Objects;
		const FACEWorldObject* Box = Guid ? Objects.Find(Guid) : nullptr;
		const int32 BoxClass = Box ? int32(PersonalObjectClass::Classify(*Box)) : 0;
		if (!Box || !Collect::IsOwnHouseStorage(BoxClass, Box->IsVendor(), Box->WeenieClassId, Box->HouseOwnerId, View.PlayerGuid))
		{
			if (St.OpenStorage)
			{
				Log(FString::Printf(TEXT("storage 0x%08X closed"), uint32(St.OpenStorage)));
				St.OpenStorage = 0;
			}
			if (Box && Guid != St.StorageSig)
			{
				// Once per opening: a corpse, a chest in the world, another house's storage: not saved.
				St.StorageSig = uint32(Guid);
				Log(FString::Printf(TEXT("'%s' 0x%08X open, class %d, class id %d, house owner 0x%08X: not saved (not the character's own house storage)"),
					*Box->Name, uint32(Guid), BoxClass, Box->WeenieClassId, uint32(Box->HouseOwnerId)));
			}
			return;
		}
		if (Guid != St.OpenStorage)
		{
			St.OpenStorage = Guid;
			St.StorageOpenedAt = Now;
			St.bStorageSaved = false;
			St.StorageSig = 0;
			St.NextStorageLook = 0.0;
			Log(FString::Printf(TEXT("storage '%s' 0x%08X open"), *Box->Name, uint32(Guid)));
		}
		if (Now < St.NextStorageLook)
		{
			return;
		}
		St.NextStorageLook = Now + LookSeconds;
		const TArray<FACEContainerItemRef>* Refs = View.ContentsOf(Guid);
		if (!Refs)
		{
			return;
		}
		TArray<FLiveItem> Live;
		bool bComplete = true;
		uint32 Sig = GetTypeHash(Refs->Num()) + 1;
		TFunction<void(const TArray<FACEContainerItemRef>&, int32)> Add = [&](const TArray<FACEContainerItemRef>& List, int32 Depth)
		{
			for (const FACEContainerItemRef& Ref : List)
			{
				const FACEWorldObject* O = Objects.Find(Ref.ItemGuid);
				if (!O || O->Name.IsEmpty())
				{
					bComplete = false;
					continue;
				}
				Sig = HashCombine(Sig, HashCombine(GetTypeHash(O->Guid), GetTypeHash(O->StackSize)));
				Live.Add(LiveOf(*O, EPlace::Storage, 0));
				// A pack inside it: its items too, when the client has them.
				const TArray<FACEContainerItemRef>* Inner = Ref.ContainerType != 0 && Depth == 0 ? View.ContentsOf(Ref.ItemGuid) : nullptr;
				if (Inner)
				{
					Add(*Inner, Depth + 1);
				}
			}
		};
		Add(*Refs, 0);
		if (!bComplete && Now - St.StorageOpenedAt < StorageWaitSeconds)
		{
			return;
		}
		if (St.bStorageSaved && Sig == St.StorageSig)
		{
			return;
		}
		const bool bOpening = !St.bStorageSaved;
		const Collect::FResult R = Collect::SaveStorage(*St.Char, Guid, Box->Name, Live, UnixNow(), bOpening);
		St.bStorageSaved = true;
		St.StorageSig = Sig;
		if (R.Changed())
		{
			MarkChanged(Now);
		}
		Log(FString::Printf(TEXT("storage '%s' 0x%08X %s: %d items (%d added, %d removed)%s"), *Box->Name, uint32(Guid), bOpening ? TEXT("saved") : TEXT("updated"),
			Live.Num(), R.Added, R.Removed, bComplete ? TEXT("") : TEXT(", some descriptions not come")));
	}

	void WatchStorage(const FACESession& Session, double Now)
	{
		FStorageView View;
		View.OpenGuid = Session.GetOpenExternalContainerGuid();
		View.PlayerGuid = Session.GetPlayerGuid();
		View.Objects = &Session.GetWorldObjects();
		View.Session = &Session;
		WatchStorage(View, Now);
	}

	void Chat(const FString& Text)
	{
		Log(FString::Printf(TEXT("chat line: '%s'"), *Text));
		S().ImportLine = Text;
		if (UACEClientSubsystem* C = Client())
		{
			C->ReceiveChatMessage(Text, FString(), ACEChatMessageType::System);
		}
	}

	/** The import read: one character a tick is given its spell names and saved; then the chat line. */
	void StepImport()
	{
		FState& St = S();
		if (!St.bImporting || !St.Import.IsValid())
		{
			return;
		}
		PersonalUIItemDbImport::FResult& R = *St.Import;
		if (!R.bOk)
		{
			Chat(PersonalUIItemDbImport::FailedLine(R.Error));
			St.bImporting = false;
			St.Import.Reset();
			return;
		}
		if (St.ImportNext < R.Characters.Num())
		{
			FCharacter& C = R.Characters[St.ImportNext++];
			// Saved since the import began (it logged in): skipped then too.
			if (Store::Exists(C.Server, C.Name) || C.Name == St.Character)
			{
				R.Skipped.Add(C.Name);
				R.Items -= C.Items.Num();
				C.Items.Reset();
				return;
			}
			PersonalUIItemDbImport::NameSpells(C, SpellName);
			Store::SaveInBackground(C);
			++St.Revision;
			return;
		}
		int32 Saved = 0;
		for (const FCharacter& C : R.Characters)
		{
			Saved += !C.Items.IsEmpty();
		}
		TArray<FString> Servers;
		for (const TPair<FString, int32>& P : R.ServerCharacters)
		{
			Servers.Add(FString::Printf(TEXT("%s %d"), *P.Key, P.Value));
		}
		Log(FString::Printf(TEXT("import done in %.1f s: servers in the file: %s; rows not read %d; skipped: %s"), FPlatformTime::Seconds() - St.ImportStart,
			*FString::Join(Servers, TEXT(", ")), R.Failed, *FString::Join(R.Skipped, TEXT(", "))));
		Chat(PersonalUIItemDbImport::ChatLine(Saved, R.Items, R.Skipped.Num()));
		St.bImporting = false;
		St.Import.Reset();
	}

	/** Starts as after a login: the character's file read on a worker, then a full look. */
	void Start(const FString& Server, const FString& Character)
	{
		FState& St = S();
		St.Server = Server;
		St.Character = Character;
		St.Char.Reset();
		St.bLoading = true;
		St.SeenInventory = MAX_uint64;
		St.Queue.Reset();
		St.RoundWanted = 0;
		Log(FString::Printf(TEXT("start: %s of %s, reading its file"), *Character, *Server));
		Store::LoadInBackground(Server, Character, [Server, Character](bool bLoaded, FCharacter&& Loaded)
		{
			FState& St = S();
			if (!St.bLoading || St.Server != Server || St.Character != Character)
			{
				return;
			}
			St.bLoading = false;
			if (!bLoaded)
			{
				Loaded = FCharacter();
			}
			const bool bWasImported = Loaded.bImported;
			Loaded.Server = Server;
			Loaded.Name = Character;
			Loaded.bImported = false;
			St.Char = MoveTemp(Loaded);
			++St.Revision;
			if (bWasImported)
			{
				MarkChanged(FPlatformTime::Seconds());
			}
			Log(FString::Printf(TEXT("%s: %s (%d items)%s"), *Character, bLoaded ? TEXT("read") : TEXT("new"), St.Char->ItemCount(),
				bWasImported ? TEXT(", imported until now") : TEXT("")));
		});
	}
}

namespace PersonalUIItemDb
{
using namespace PersonalUIItemDbData;

FString CurrentServer()
{
	return S().Server;
}

FString CurrentCharacter()
{
	return S().Character;
}

TArray<FString> SavedCharacters()
{
	if (S().Server.IsEmpty())
	{
		return {};
	}
	TArray<FString> Out = Store::Characters(S().Server);
	if (S().Char.IsSet() && !Out.Contains(S().Character))
	{
		Out.Add(S().Character);
		Out.Sort();
	}
	return Out;
}

bool GetCharacter(const FString& Name, FCharacter& Out)
{
	if (S().Server.IsEmpty())
	{
		return false;
	}
	if (S().Char.IsSet() && Name == S().Character)
	{
		Out = *S().Char;
		return true;
	}
	FString Error;
	return Store::Load(S().Server, Name, Out, Error);
}

uint64 Revision()
{
	return S().Revision;
}

bool RemoveCharacter(const FString& Name, FString& OutWhy)
{
	if (S().Server.IsEmpty())
	{
		OutWhy = TEXT("no server");
		return false;
	}
	if (Name == S().Character)
	{
		OutWhy = TEXT("the character logged in");
		return false;
	}
	if (!Store::Exists(S().Server, Name))
	{
		OutWhy = TEXT("not saved");
		return false;
	}
	if (!Store::Remove(S().Server, Name))
	{
		OutWhy = TEXT("the file could not be removed");
		return false;
	}
	++S().Revision;
	Log(FString::Printf(TEXT("removed %s of %s"), *Name, *S().Server));
	return true;
}

void SetSessionForTests(const FString& Server, const FString& Character)
{
	FState& St = S();
	St.bTestSession = !Server.IsEmpty();
	St.Server = Server;
	St.Character = Character;
	St.Char.Reset();
	St.bRunning = St.bTestSession;
	St.Queue.Reset();
	St.RoundWanted = 0;
	if (!Server.IsEmpty() && !Character.IsEmpty())
	{
		FCharacter C;
		FString Error;
		if (!Store::Load(Server, Character, C, Error))
		{
			C = FCharacter();
			C.Server = Server;
			C.Name = Character;
		}
		C.bImported = false;
		St.Char = MoveTemp(C);
	}
	++St.Revision;
}

const FCharacter* Current()
{
	return S().Char.IsSet() ? &*S().Char : nullptr;
}

void ResetForTests()
{
	S() = FState();
}

void StepForTests(double Now, const TSet<int32>& OtherQuiet, TFunctionRef<void(int32 Guid)> Send)
{
	if (S().bTestSession && S().Char.IsSet())
	{
		WatchOthers(OtherQuiet, Now);
		Appraise(Now, PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::GlobalInventory) && PersonalUIGlobalInventory::AppraiseAutomatically(), Send, [](int32) {});
	}
}

bool StartImport(const FString& Path, FString& OutWhy)
{
	FState& St = S();
	if (St.bImporting)
	{
		OutWhy = TEXT("an import is running");
		return false;
	}
	if (St.Server.IsEmpty() || St.Character.IsEmpty())
	{
		OutWhy = TEXT("no character logged in");
		return false;
	}
	if (!PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::GlobalInventory))
	{
		OutWhy = TEXT("Enable Global Inventory is off");
		return false;
	}
	PersonalUIItemDbImport::FOptions Options;
	Options.Server = St.Server;
	Options.LoggedIn = St.Character;
	Options.Saved = Store::Characters(St.Server);
	Options.MaterialName = [](int32 M) { return MaterialName(M); };
	Options.Now = UnixNow();
	St.bImporting = true;
	St.Import.Reset();
	St.ImportNext = 0;
	St.ImportStart = FPlatformTime::Seconds();
	Log(FString::Printf(TEXT("import of %s for %s started"), *Path, *St.Server));
	// The file is read and converted on a worker; the game thread only names spells and starts the saves, a character a tick.
	UE::Tasks::Launch(UE_SOURCE_LOCATION, [Path, Options = MoveTemp(Options)]
	{
		const double Start = FPlatformTime::Seconds();
		TSharedRef<PersonalUIItemDbImport::FResult> R = MakeShared<PersonalUIItemDbImport::FResult>();
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			R->Error = TEXT("The file cannot be read.");
		}
		else
		{
			const int32 Size = Bytes.Num();
			*R = PersonalUIItemDbImport::Read(MoveTemp(Bytes), Options);
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: ItemDb import read %d bytes in %.1f ms on a worker: %d characters, %d items"), Size,
				(FPlatformTime::Seconds() - Start) * 1000.0, R->Characters.Num(), R->Items);
		}
		AsyncTask(ENamedThreads::GameThread, [R]
		{
			if (S().bImporting)
			{
				S().Import = R;
			}
		});
	});
	return true;
}

bool IsImporting()
{
	return S().bImporting;
}

FString LastImportLine()
{
	return S().ImportLine;
}

void SetOpenStorageForTests(int32 Guid)
{
	S().OpenStorage = Guid;
}

void WatchStorageForTests(int32 OpenGuid, int32 PlayerGuid, const TMap<int32, FACEWorldObject>& Objects, const TMap<int32, TArray<FACEContainerItemRef>>& Contents,
	double Now)
{
	if (!S().bTestSession || !S().Char.IsSet())
	{
		return;
	}
	FStorageView View;
	View.OpenGuid = OpenGuid;
	View.PlayerGuid = PlayerGuid;
	View.Objects = &Objects;
	View.Contents = &Contents;
	WatchStorage(View, Now);
}

void TakeReplyForTests(const FACEAppraisalInfo& Info)
{
	OnReply(Info);
}

FCharacter* CurrentForTests()
{
	return S().Char.IsSet() ? &*S().Char : nullptr;
}

bool IsRunning()
{
	return S().bRunning;
}

void Tick()
{
	FState& St = S();
	if (St.bTestSession)
	{
		return;
	}
	StepImport();
	UACEClientSubsystem* C = Client();
	const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
	const bool bInWorld = Session && Session->GetState() == EACESessionState::InWorld && Session->GetPlayerGuid() != 0
		&& !Session->GetPlayerName().IsEmpty();
	const bool bRun = bInWorld && FPersonalNewInterface::IsActive() && PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::GlobalInventory);
	if (!bRun)
	{
		if (St.bRunning)
		{
			St.bRunning = false;
			Leave(bInWorld ? TEXT("stopped") : TEXT("logout"));
			Log(bInWorld ? TEXT("stopped (the new interface or Enable Global Inventory off)") : TEXT("stopped (out of the world)"));
		}
		return;
	}
	const FString Server = Session->GetServerName();
	const FString Character = Session->GetPlayerName();
	if (!St.bRunning || Server != St.Server || Character != St.Character)
	{
		if (St.bRunning)
		{
			Leave(TEXT("another character"));
		}
		St.bRunning = true;
		Start(Server, Character);
	}
	if (St.bLoading || !St.Char.IsSet())
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	// The packs and worn items, when the session's inventory counter moved (added, removed, moved, worn, a stack size changed).
	const uint64 Inventory = Session->GetInventoryDataRevision();
	if (Inventory != St.SeenInventory && Now >= St.NextLook)
	{
		St.SeenInventory = Inventory;
		St.NextLook = Now + LookSeconds;
		Look(*Session, Now);
	}
	WatchStorage(*Session, Now);
	// The quiet appraisals: the others watched every tick, the store's own looked at four times a second.
	Listen(Session);
	TSet<int32> Pending; // his map also counts the replies due for each item
	C->BackgroundAppraisals.GetKeys(Pending);
	WatchOthers(Pending, Now);
	if (Now >= St.NextQueueLook)
	{
		// Every tick while a storage is open (its four a second keep their pace), else four times a second.
		St.NextQueueLook = St.OpenStorage ? Now : Now + 0.25;
		// Appraise Items Automatically off: the queue sends nothing (the store still follows the inventory).
		Appraise(Now, PersonalUIFeatures::IsOn(PersonalUIFeatures::EFeature::GlobalInventory) && PersonalUIGlobalInventory::AppraiseAutomatically(), [C](int32 Guid) { C->RequestBackgroundAppraisal(Guid); }, [C](int32 Guid) { C->BackgroundAppraisals.Remove(Guid); });
	}
	if (St.bDirty && Now - St.DirtySince >= SaveSeconds && Now - St.LastSave >= SaveSeconds)
	{
		SaveNow(TEXT("10 s after a change"));
	}
}

void Shutdown()
{
	FState& St = S();
	if (St.Char.IsSet() && St.bDirty && !St.bTestSession)
	{
		// The client quits: written at once.
		Store::Save(*St.Char);
		St.bDirty = false;
		Log(FString::Printf(TEXT("saved %s at quit"), *St.Character));
	}
	Store::WaitForSaves();
}

FString Describe()
{
	const FState& St = S();
	int32 Wanted = 0, Have = 0;
	if (St.Char.IsSet())
	{
		for (const FItem& It : St.Char->Items)
		{
			Wanted += It.bWantsDetails;
			Have += It.bWantsDetails && It.HasDetails() && !It.bStale;
		}
	}
	// The open storage's pace (its appraisals sent, the reply times, slowed or not).
	const TArray<double>& Times = St.Queue.FastReplyTimes();
	double Sum = 0.0, Most = 0.0;
	for (const double T : Times)
	{
		Sum += T;
		Most = FMath::Max(Most, T);
	}
	const FString Pace = FString::Printf(TEXT("storage 0x%08X: %d sent, %d replies (%.0f ms on average, %.0f most), %s"), uint32(St.Queue.Opening()), St.Queue.NumFastSent(),
		Times.Num(), Times.Num() ? Sum * 1000.0 / Times.Num() : 0.0, Most * 1000.0, St.Queue.IsSlowed() ? *(TEXT("one a second (") + St.Queue.SlowedWhy() + TEXT(")")) : TEXT("four a second"));
	return FString::Printf(TEXT("%s: %s of %s, %s, %d items (%d want details, %d have them), revision %llu, %s, looks %d (%.2f ms on average, %.2f most), appraisals sent %d, replies taken %d, pending 0x%08X; %s; Appraise Items Automatically %s, Search Containers While Open %s"),
		St.bRunning ? TEXT("running") : TEXT("stopped"), *St.Character, *St.Server, St.bLoading ? TEXT("reading") : TEXT("read"),
		St.Char.IsSet() ? St.Char->ItemCount() : 0, Wanted, Have, St.Revision, St.bDirty ? TEXT("not saved") : TEXT("saved"), St.Looks,
		St.Looks ? St.LookMsSum / St.Looks : 0.0, St.LookMsMax, St.Queue.NumSent(), St.Replies, uint32(St.Queue.Pending()), *Pace,
		PersonalUIGlobalInventory::AppraiseAutomatically() ? TEXT("on") : TEXT("off"), PersonalUIGlobalInventory::SearchContainers() ? TEXT("on") : TEXT("off"));
}
}
