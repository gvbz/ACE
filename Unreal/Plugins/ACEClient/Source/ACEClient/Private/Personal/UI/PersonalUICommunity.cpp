#include "Personal/UI/PersonalUICommunity.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUICommunityPage.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUIRetailText.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "UI/ACERetailAllegianceTitle.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"

namespace PersonalUICommunity
{
namespace
{
	struct FState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		FPersonalUICommunitySnapshot Snapshot;
		bool bTestSnapshot = false;
		const FEnv* TestEnv = nullptr;
		TArray<TWeakPtr<SPersonalUICommunityPage>> Pages;
		TMap<FString, int32> Vassal;
		TMap<FString, int32> Fellow;
		TMap<FString, int32> Friend;
		TMap<FString, TPair<int32, FString>> Squelch;
		double NextRead = 0.0;
		TArray<int32> TakeoverIds;
		bool bQuestionOpen = false;
		TFunction<void(const FString&)> QuestionAnswer;
		FString QuestionAction;
		/** The open question's button that answers no (Cancel, or retail's No). */
		FString QuestionCancel;
		/** The server is asked for these updates while a page shows them (as retail's panel asks while its page shows). */
		bool bAllegianceUpdates = false;
		bool bFellowshipUpdates = false;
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
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Community %s"), *Line);
	}

	int32 CommunitySection()
	{
		return PersonalUIMenu::FindSection(TEXT("Community"));
	}

	const FEnv& LiveEnv()
	{
		static FEnv E = []
		{
			FEnv Out;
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
			Out.SendSwear = [](int32 Guid) { if (UACEClientSubsystem* C = Client()) C->SendSwearAllegiance(Guid); };
			Out.SendBreak = [](int32 Guid) { if (UACEClientSubsystem* C = Client()) C->SendBreakAllegiance(Guid); };
			Out.SendCreate = [](const FString& Name, bool bShareXP) { if (UACEClientSubsystem* C = Client()) C->SendFellowshipCreate(Name, bShareXP); };
			Out.SendQuit = [](bool bDisband) { if (UACEClientSubsystem* C = Client()) C->SendFellowshipQuit(bDisband); };
			Out.SendDismiss = [](int32 Guid) { if (UACEClientSubsystem* C = Client()) C->SendFellowshipDismiss(Guid); };
			Out.SendRecruit = [](int32 Guid) { if (UACEClientSubsystem* C = Client()) C->SendFellowshipRecruit(Guid); };
			Out.SendLeader = [](int32 Guid) { if (UACEClientSubsystem* C = Client()) C->SendFellowshipAssignNewLeader(Guid); };
			Out.SendOpenness = [](bool bOpen) { if (UACEClientSubsystem* C = Client()) C->SendFellowshipChangeOpenness(bOpen); };
			Out.SendOption = [](int32 Option, bool bOn) { if (UACEClientSubsystem* C = Client()) C->SendSetSingleCharacterOption(Option, bOn); };
			Out.SendAddFriend = [](const FString& Name) { if (UACEClientSubsystem* C = Client()) C->SendAddFriend(Name); };
			Out.SendRemoveFriend = [](int32 Guid) { if (UACEClientSubsystem* C = Client()) C->SendRemoveFriend(Guid); };
			Out.SendSquelch = [](bool bAccount, bool bOn, int32 Guid, const FString& Name)
			{
				if (UACEClientSubsystem* C = Client())
				{
					if (bAccount)
					{
						C->SendModifyAccountSquelch(bOn, Name);
					}
					else
					{
						// Retail: the character's id (0: the server finds the name, also offline); 1 = every chat channel.
						C->SendModifyCharacterSquelch(bOn, Guid, Name, 1);
					}
				}
			};
			Out.StartTell = [](const FString& Text) { FPersonalNewInterface::StartTell(Binder(), Text); };
			Out.SendUpdateRequest = [](bool bAllegiance, bool bOpen)
			{
				if (UACEClientSubsystem* C = Client())
				{
					if (bAllegiance)
					{
						C->SendAllegianceUpdateRequest(bOpen);
					}
					else
					{
						C->SendFellowshipUpdateRequest(bOpen);
					}
				}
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

	FPersonalUIAllegianceMember Member(const FACEAllegianceMember& M, const FString& Name)
	{
		FPersonalUIAllegianceMember Out;
		Out.Guid = M.Guid;
		Out.Name = PersonalUICommunityModel::TitledName(Name, M.Rank, M.HeritageGroup, M.Gender);
		Out.Title = ACERetailAllegiance::Title(M.Rank, M.HeritageGroup, M.Gender);
		Out.bOnline = M.bOnline;
		Out.XP = M.CPTithed;
		return Out;
	}

	bool ReadClient(FPersonalUICommunitySnapshot& Out)
	{
		UACEClientSubsystem* C = Client();
		if (!C || C->GetSessionState() != EACESessionState::InWorld)
		{
			return false;
		}
		Out = FPersonalUICommunitySnapshot();
		Out.bValid = true;
		Out.PlayerGuid = C->GetPlayerGuid();
		// The allegiance (retail's RefreshAllegianceOverlays).
		const FACEAllegianceInfo Info = C->GetAllegiance();
		FPersonalUIAllegiance& A = Out.Allegiance;
		A.bAny = Info.MonarchGuid != 0 || Info.PatronGuid != 0 || !Info.Vassals.IsEmpty();
		A.Name = Info.AllegianceName;
		const auto& Vitals = C->GetPlayerVitals();
		const int32* QualityRank = Vitals.StatQualityInts.Find(30);
		A.Rank = Info.Rank;
		A.ShownRank = Vitals.EffectiveAllegianceRank >= 0 ? Vitals.EffectiveAllegianceRank : QualityRank && *QualityRank >= 0 ? *QualityRank : Info.Rank;
		A.Title = ACERetailAllegiance::Title(Info.Rank, Info.Self.HeritageGroup ? Info.Self.HeritageGroup : Vitals.HeritageGroup,
			Info.Self.Gender ? Info.Self.Gender : Vitals.Gender);
		A.Followers = Info.TotalVassals;
		A.MonarchGuid = Info.MonarchGuid;
		A.PatronGuid = Info.PatronGuid;
		A.bMonarchRow = Info.MonarchGuid != 0 && Info.MonarchGuid != Out.PlayerGuid;
		A.Monarch = Member(Info.Monarch, Info.MonarchName);
		A.Monarch.Guid = Info.MonarchGuid;
		A.MonarchFollowers = FMath::Max(0, Info.TotalMembers - 1);
		A.bPatronRow = Info.PatronGuid != 0 && Info.PatronGuid != Info.MonarchGuid;
		A.Patron = Member(Info.Patron, Info.PatronName);
		A.Patron.Guid = Info.PatronGuid;
		A.Patron.Name = Info.PatronName;
		for (const FACEAllegianceMember& V : Info.Vassals)
		{
			A.Vassals.Add(Member(V, V.Name));
		}
		// The fellowship (retail's RefreshFellowshipOverlays).
		const FACEFellowshipInfo F = C->GetFellowship();
		FPersonalUIFellowship& Fs = Out.Fellowship;
		Fs.bIn = F.bValid;
		Fs.Name = F.Name;
		Fs.LeaderGuid = F.LeaderGuid;
		Fs.bOpen = F.bOpen;
		Fs.bShareXP = F.bShareXP;
		TArray<int32> Levels;
		for (const FACEFellowshipMember& M : F.Members)
		{
			Levels.Add(M.Level);
		}
		UACEDatSubsystem* D = Dat();
		const TArray<int32> Shares = PersonalUICommunityModel::Shares(F.bShareXP, F.bEvenShare, Levels, [D](int32 Level, uint64& Cost)
		{
			return D && D->TryGetLevelExperienceCost(Level, Cost);
		});
		for (int32 I = 0; I < F.Members.Num(); ++I)
		{
			const FACEFellowshipMember& M = F.Members[I];
			FPersonalUIFellow Each;
			Each.Guid = M.Guid;
			Each.Name = M.Name;
			Each.Level = M.Level;
			Each.Share = Shares[I];
			Each.Health = M.HealthCur;
			Each.HealthMax = M.HealthMax;
			Each.Stamina = M.StaminaCur;
			Each.StaminaMax = M.StaminaMax;
			Each.Mana = M.ManaCur;
			Each.ManaMax = M.ManaMax;
			Fs.Fellows.Add(Each);
		}
		for (const FACEFriendInfo& Fr : C->GetFriends())
		{
			Out.Friends.Add({Fr.Guid, Fr.Name, Fr.bOnline});
		}
		PersonalUICommunityModel::SortFriends(Out.Friends);
		Out.Squelches = SquelchesFrom(C->GetSquelches());
		// The player selected in the world.
		const FACESelectedObject Sel = C->GetSelectedObject();
		FACEWorldObject Obj;
		if (Sel.Guid != 0 && C->GetWorldObject(Sel.Guid, Obj))
		{
			Out.Target.Guid = Sel.Guid;
			Out.Target.Name = Obj.Name;
			Out.Target.bPlayer = Obj.bIsPlayer;
		}
		for (const int32 Option : {PersonalUICommunityOption::IgnoreAllegianceRequests, PersonalUICommunityOption::IgnoreFellowshipRequests,
			PersonalUICommunityOption::ShareFellowshipXP, PersonalUICommunityOption::ShareFellowshipLoot, PersonalUICommunityOption::AutoAcceptFellowshipRequests,
			PersonalUICommunityOption::AppearOffline})
		{
			Out.Options.Add(Option, C->IsCharacterOptionSet(Option));
		}
		return true;
	}

	void FeedPages()
	{
		FState& S = State();
		S.Pages.RemoveAll([](const TWeakPtr<SPersonalUICommunityPage>& P) { return !P.IsValid(); });
		for (const TWeakPtr<SPersonalUICommunityPage>& Weak : S.Pages)
		{
			if (const TSharedPtr<SPersonalUICommunityPage> Page = Weak.Pin())
			{
				Page->Show(S.Snapshot);
			}
		}
	}

	bool AnyPage(EPersonalUICommunityPage Kind)
	{
		for (const TWeakPtr<SPersonalUICommunityPage>& Weak : State().Pages)
		{
			const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin();
			if (P && P->GetPage() == Kind)
			{
				return true;
			}
		}
		return false;
	}

	bool HasPage(const FString& WindowId)
	{
		return PersonalUIMenu::IsOpen(WindowId) || State().Pages.ContainsByPredicate([&WindowId](const TWeakPtr<SPersonalUICommunityPage>& W)
		{
			const TSharedPtr<SPersonalUICommunityPage> P = W.Pin();
			return P && P->GetWindowId() == WindowId;
		});
	}

	void ForgetClosedWindows()
	{
		FState& S = State();
		auto Forget = [](auto& Map)
		{
			for (auto It = Map.CreateIterator(); It; ++It)
			{
				if (!HasPage(It.Key()))
				{
					It.RemoveCurrent();
				}
			}
		};
		Forget(S.Vassal);
		Forget(S.Fellow);
		Forget(S.Friend);
		Forget(S.Squelch);
	}

	/** Retail's panel asks the server for the allegiance's and the fellowship's updates while their page shows, and stops after. */
	void KeepUpdatesInStep()
	{
		FState& S = State();
		const bool bAllegiance = AnyPage(EPersonalUICommunityPage::Allegiance);
		const bool bFellowship = AnyPage(EPersonalUICommunityPage::Fellowship);
		if (bAllegiance != S.bAllegianceUpdates)
		{
			S.bAllegianceUpdates = bAllegiance;
			if (Env().SendUpdateRequest)
			{
				Env().SendUpdateRequest(true, bAllegiance);
			}
			Log(FString::Printf(TEXT("allegiance updates %s (AllegianceUpdateRequest %d)"), bAllegiance ? TEXT("asked for") : TEXT("stopped"), bAllegiance ? 1 : 0));
		}
		if (bFellowship != S.bFellowshipUpdates)
		{
			S.bFellowshipUpdates = bFellowship;
			if (Env().SendUpdateRequest)
			{
				Env().SendUpdateRequest(false, bFellowship);
			}
			Log(FString::Printf(TEXT("fellowship updates %s (FellowshipUpdateRequest %d)"), bFellowship ? TEXT("asked for") : TEXT("stopped"), bFellowship ? 1 : 0));
		}
	}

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
				Log(FString::Printf(TEXT("%s: %s, nothing sent"), *What, *Button));
				return;
			}
			Log(FString::Printf(TEXT("%s: %s"), *What, *Action));
			Do();
		};
		S.bQuestionOpen = true;
		S.QuestionAnswer = OnAnswer;
		S.QuestionAction = Action;
		S.QuestionCancel = Form.Cancel.IsEmpty() ? FString(TEXT("Cancel")) : Form.Cancel;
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

	FPersonalUIConfirmForm Form(const TCHAR* Name, const TCHAR* Title, const FString& Text, const TCHAR* Action)
	{
		FPersonalUIConfirmForm F;
		F.Name = Name;
		F.Title = Title;
		F.Text = Text;
		F.Buttons = {TEXT("Cancel"), Action};
		F.Cancel = TEXT("Cancel");
		return F;
	}

	void NotAvailable(const TCHAR* What, const TCHAR* Source)
	{
		Log(FString::Printf(TEXT("%s (%s): not available"), What, Source));
	}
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
		return false;
	}
	FPersonalUICommunitySnapshot Fresh;
	if (!ReadClient(Fresh))
	{
		return false;
	}
	if (!(Fresh == S.Snapshot))
	{
		if (S.Snapshot.bValid && Fresh.Fellowship.bIn != S.Snapshot.Fellowship.bIn)
		{
			Log(FString::Printf(TEXT("fellowship: %s"), Fresh.Fellowship.bIn ? *FString::Printf(TEXT("in '%s'"), *Fresh.Fellowship.Name) : TEXT("not in one")));
		}
		S.Snapshot = MoveTemp(Fresh);
		FeedPages();
	}
	return true;
}

void Tick(float DeltaTime)
{
	FState& S = State();
	S.Pages.RemoveAll([](const TWeakPtr<SPersonalUICommunityPage>& P) { return !P.IsValid(); });
	ForgetClosedWindows();
	KeepUpdatesInStep();
	const double Now = FPlatformTime::Seconds();
	if (S.Pages.Num() == 0 || Now < S.NextRead)
	{
		return;
	}
	S.NextRead = Now + 0.2;
	ReadNow();
}

TSharedRef<SPersonalUICommunityPage> MakePage(const FString& WindowId, EPersonalUICommunityPage Page)
{
	FState& S = State();
	if (S.Pages.Num() == 0)
	{
		ReadNow();
	}
	// Nothing is selected when a page opens (retail's lists select nothing).
	ClearSelection(WindowId, Page);
	TSharedRef<SPersonalUICommunityPage> NewPage = SNew(SPersonalUICommunityPage).WindowId(WindowId).Page(Page);
	S.Pages.Add(NewPage);
	return NewPage;
}

TArray<TSharedRef<SPersonalUICommunityPage>> Pages()
{
	TArray<TSharedRef<SPersonalUICommunityPage>> Out;
	for (const TWeakPtr<SPersonalUICommunityPage>& Weak : State().Pages)
	{
		if (const TSharedPtr<SPersonalUICommunityPage> P = Weak.Pin())
		{
			Out.Add(P.ToSharedRef());
		}
	}
	return Out;
}

TArray<FPersonalUISquelch> SquelchesFrom(const TArray<FACESquelchEntry>& Entries)
{
	TArray<FPersonalUISquelch> Out;
	for (const FACESquelchEntry& Q : Entries)
	{
		Out.Add({Q.Guid, Q.Name, Q.bAccount});
	}
	PersonalUICommunityModel::SortSquelches(Out);
	return Out;
}

const FPersonalUICommunitySnapshot& Current()
{
	return State().Snapshot;
}

// --- Allegiance --------------------------------------------------------------------------------------------------------------

namespace
{
	/** Retail's question for Swear or Kick: its own text from the string table (else the copy), its Yes and No. */
	FPersonalUIConfirmForm RetailForm(const TCHAR* Name, const TCHAR* Title, uint32 TextId, const FString& Who)
	{
		if (UACEDatSubsystem* D = Dat())
		{
			PersonalUIRetailText::Load(D->GetDatDirectory());
		}
		bool bDat = false;
		const FString Text = PersonalUIRetailText::Question(TextId, FString::Printf(TEXT("<Name>%s</>"), *Who), &bDat);
		// Retail's confirmation window answers Yes or No; No answers Escape and the close box, and comes first, as Cancel does.
		FPersonalUIConfirmForm F;
		F.Name = Name;
		F.Title = Title;
		F.Text = Text;
		F.Buttons = {TEXT("No"), TEXT("Yes")};
		F.Cancel = TEXT("No");
		Log(FString::Printf(TEXT("question text 0x%08X from %s"), TextId, bDat ? TEXT("the DAT string table") : TEXT("the copy (no DAT)")));
		return F;
	}
}

FPersonalUIConfirmForm SwearForm(const FString& Target)
{
	return RetailForm(TEXT("CommunitySwearAllegiance"), TEXT("Swear Allegiance"), PersonalUIRetailText::SwearQuestion, Target);
}

FPersonalUIConfirmForm KickForm(const FString& Vassal)
{
	return RetailForm(TEXT("CommunityKickVassal"), TEXT("Kick Vassal"), PersonalUIRetailText::KickQuestion, Vassal);
}

bool Swear(const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	if (!PersonalUICommunityModel::CanSwear(S))
	{
		NotAvailable(TEXT("Swear"), Source);
		return false;
	}
	// Retail's Swear Allegiance (to the player selected in the world), after retail's question (2026-11-28, gvbz).
	const int32 Target = S.Target.Guid;
	const FString Name = S.Target.Name;
	return Ask(SwearForm(Name), TEXT("Yes"), FString::Printf(TEXT("Swear to '%s'"), *Name), [Target, Name]
	{
		Log(FString::Printf(TEXT("Swear: SwearAllegiance to '%s' (0x%08X)"), *Name, uint32(Target)));
		if (Env().SendSwear)
		{
			Env().SendSwear(Target);
		}
	}, Source);
}

FPersonalUIConfirmForm BreakForm(const FString& Patron)
{
	return Form(TEXT("CommunityBreakAllegiance"), TEXT("Break Allegiance"), FString::Printf(TEXT("Break allegiance with <Name>%s</>?"), *Patron), TEXT("Break"));
}

bool AskBreak(const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	if (!PersonalUICommunityModel::CanBreak(S))
	{
		NotAvailable(TEXT("Break"), Source);
		return false;
	}
	const int32 Patron = S.Allegiance.PatronGuid;
	const FString Name = S.Allegiance.Patron.Name;
	return Ask(BreakForm(Name), TEXT("Break"), FString::Printf(TEXT("Break with '%s'"), *Name), [Patron, Name]
	{
		Log(FString::Printf(TEXT("Break: BreakAllegiance with '%s' (0x%08X), retail's break"), *Name, uint32(Patron)));
		if (Env().SendBreak)
		{
			Env().SendBreak(Patron);
		}
	}, Source);
}

bool Kick(int32 VassalGuid, const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	const FPersonalUIAllegianceMember* V = S.Allegiance.FindVassal(VassalGuid);
	if (!V)
	{
		NotAvailable(TEXT("Kick"), Source);
		return false;
	}
	// Retail's Boot Vassal: a break with the vassal, after retail's question (2026-11-28, gvbz).
	const FString Name = V->Name;
	return Ask(KickForm(Name), TEXT("Yes"), FString::Printf(TEXT("Kick '%s'"), *Name), [VassalGuid, Name]
	{
		Log(FString::Printf(TEXT("Kick: BreakAllegiance with vassal '%s' (0x%08X)"), *Name, uint32(VassalGuid)));
		if (Env().SendBreak)
		{
			Env().SendBreak(VassalGuid);
		}
	}, Source);
}

// --- Fellowship --------------------------------------------------------------------------------------------------------------

bool Create(const FString& TypedName, const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	const FString Name = PersonalUICommunityModel::FellowshipName(TypedName);
	if (!PersonalUICommunityModel::CanCreate(S) || Name.IsEmpty())
	{
		NotAvailable(TEXT("Create Fellowship"), Source);
		return false;
	}
	// Retail: the name (at most 32 characters) and the character's Share Experience option.
	const bool bShare = S.Option(PersonalUICommunityOption::ShareFellowshipXP);
	Log(FString::Printf(TEXT("Create Fellowship (%s): '%s', share XP %d"), Source, *Name, bShare ? 1 : 0));
	if (Env().SendCreate)
	{
		Env().SendCreate(Name, bShare);
	}
	return true;
}

bool Quit(const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	if (!PersonalUICommunityModel::CanQuit(S))
	{
		NotAvailable(TEXT("Quit"), Source);
		return false;
	}
	// Retail: a leader hands the lead to the first other fellow, then quits.
	if (const int32 Next = PersonalUICommunityModel::QuitHandOver(S))
	{
		Log(FString::Printf(TEXT("Quit (%s): the lead first to 0x%08X"), Source, uint32(Next)));
		if (Env().SendLeader)
		{
			Env().SendLeader(Next);
		}
	}
	Log(FString::Printf(TEXT("Quit (%s): FellowshipQuit"), Source));
	if (Env().SendQuit)
	{
		Env().SendQuit(false);
	}
	return true;
}

bool ToggleOpen(const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	if (!PersonalUICommunityModel::CanOpen(S))
	{
		NotAvailable(TEXT("Open"), Source);
		return false;
	}
	Log(FString::Printf(TEXT("%s (%s): FellowshipChangeOpenness %d"), *PersonalUICommunityModel::OpenWord(S), Source, S.Fellowship.bOpen ? 0 : 1));
	if (Env().SendOpenness)
	{
		Env().SendOpenness(!S.Fellowship.bOpen);
	}
	return true;
}

bool Recruit(const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	if (!PersonalUICommunityModel::CanRecruit(S))
	{
		NotAvailable(TEXT("Recruit"), Source);
		return false;
	}
	Log(FString::Printf(TEXT("Recruit (%s): '%s' (0x%08X)"), Source, *S.Target.Name, uint32(S.Target.Guid)));
	if (Env().SendRecruit)
	{
		Env().SendRecruit(S.Target.Guid);
	}
	return true;
}

bool Dismiss(int32 FellowGuid, const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	if (!PersonalUICommunityModel::CanDismiss(S, FellowGuid))
	{
		NotAvailable(TEXT("Dismiss"), Source);
		return false;
	}
	Log(FString::Printf(TEXT("Dismiss (%s): 0x%08X"), Source, uint32(FellowGuid)));
	if (Env().SendDismiss)
	{
		Env().SendDismiss(FellowGuid);
	}
	return true;
}

bool MakeLeader(int32 FellowGuid, const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	if (!PersonalUICommunityModel::CanLeader(S, FellowGuid))
	{
		NotAvailable(TEXT("Leader"), Source);
		return false;
	}
	Log(FString::Printf(TEXT("Leader (%s): FellowshipAssignNewLeader 0x%08X"), Source, uint32(FellowGuid)));
	if (Env().SendLeader)
	{
		Env().SendLeader(FellowGuid);
	}
	return true;
}

bool Disband(const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	if (!PersonalUICommunityModel::CanDisband(S))
	{
		NotAvailable(TEXT("Disband"), Source);
		return false;
	}
	Log(FString::Printf(TEXT("Disband (%s): FellowshipQuit with disband"), Source));
	if (Env().SendQuit)
	{
		Env().SendQuit(true);
	}
	return true;
}

void SetOption(int32 Option, bool bOn, const TCHAR* Source)
{
	Log(FString::Printf(TEXT("option 0x%02X (%s): %s (SetSingleCharacterOption)"), Option, Source, bOn ? TEXT("on") : TEXT("off")));
	if (Env().SendOption)
	{
		Env().SendOption(Option, bOn);
	}
	// The pages follow at once (the client keeps the option as it sends it).
	ReadNow();
}

// --- Friends and Squelch -----------------------------------------------------------------------------------------------------

bool Tell(int32 FriendGuid, const TCHAR* Source)
{
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	const FPersonalUIFriend* F = S.FindFriend(FriendGuid);
	if (!PersonalUICommunityModel::CanTell(S, FriendGuid) || !F)
	{
		NotAvailable(TEXT("Send Tell"), Source);
		return false;
	}
	const FString Text = PersonalUICommunityModel::TellText(F->Name);
	Log(FString::Printf(TEXT("Send Tell (%s): the chat input '%s', with the keyboard"), Source, *Text));
	if (Env().StartTell)
	{
		Env().StartTell(Text);
	}
	return true;
}

FPersonalUIConfirmForm RemoveFriendForm(const FString& Name)
{
	return Form(TEXT("CommunityRemoveFriend"), TEXT("Remove Friend"), FString::Printf(TEXT("Remove <Name>%s</> from your friends?"), *Name), TEXT("Remove"));
}

bool AskRemoveFriend(int32 FriendGuid, const TCHAR* Source)
{
	const FPersonalUIFriend* F = State().Snapshot.FindFriend(FriendGuid);
	if (!F)
	{
		NotAvailable(TEXT("Remove (friend)"), Source);
		return false;
	}
	const FString Name = F->Name;
	return Ask(RemoveFriendForm(Name), TEXT("Remove"), FString::Printf(TEXT("Remove friend '%s'"), *Name), [FriendGuid, Name]
	{
		Log(FString::Printf(TEXT("Remove friend: RemoveFriend '%s' (0x%08X), retail's remove"), *Name, uint32(FriendGuid)));
		if (Env().SendRemoveFriend)
		{
			Env().SendRemoveFriend(FriendGuid);
		}
	}, Source);
}

bool AddFriend(const FString& TypedName, const TCHAR* Source)
{
	const FString Name = PersonalUICommunityModel::Typed(TypedName);
	if (Name.IsEmpty() || !PersonalUICommunityModel::CanAddFriend(State().Snapshot))
	{
		NotAvailable(TEXT("Add (friend)"), Source);
		return false;
	}
	Log(FString::Printf(TEXT("Add friend (%s): AddFriend '%s'"), Source, *Name));
	if (Env().SendAddFriend)
	{
		Env().SendAddFriend(Name);
	}
	return true;
}

bool RemoveSquelch(int32 Guid, const FString& Name, const TCHAR* Source)
{
	const FPersonalUISquelch* E = State().Snapshot.FindSquelch(Guid, Name);
	if (!E)
	{
		NotAvailable(TEXT("Remove (squelch)"), Source);
		return false;
	}
	Log(FString::Printf(TEXT("Remove squelch (%s): '%s' (%s)"), Source, *Name, E->bAccount ? TEXT("account") : TEXT("character")));
	if (Env().SendSquelch)
	{
		Env().SendSquelch(E->bAccount, false, E->Guid, E->Name);
	}
	return true;
}

namespace
{
	bool SquelchName(const FString& TypedName, bool bAccount, const TCHAR* Source)
	{
		const FString Name = PersonalUICommunityModel::Typed(TypedName);
		if (Name.IsEmpty() || !PersonalUICommunityModel::CanSquelch(State().Snapshot))
		{
			NotAvailable(bAccount ? TEXT("Squelch Account") : TEXT("Squelch Character"), Source);
			return false;
		}
		Log(FString::Printf(TEXT("%s (%s): '%s'"), bAccount ? TEXT("Squelch Account") : TEXT("Squelch Character"), Source, *Name));
		if (Env().SendSquelch)
		{
			Env().SendSquelch(bAccount, true, 0, Name);
		}
		return true;
	}
}

bool SquelchCharacter(const FString& TypedName, const TCHAR* Source)
{
	return SquelchName(TypedName, false, Source);
}

bool SquelchAccount(const FString& TypedName, const TCHAR* Source)
{
	return SquelchName(TypedName, true, Source);
}

// --- Selections --------------------------------------------------------------------------------------------------------------

int32 SelectedVassal(const FString& WindowId) { return State().Vassal.FindRef(WindowId); }
int32 SelectedFellow(const FString& WindowId) { return State().Fellow.FindRef(WindowId); }
int32 SelectedFriend(const FString& WindowId) { return State().Friend.FindRef(WindowId); }
TPair<int32, FString> SelectedSquelch(const FString& WindowId) { return State().Squelch.FindRef(WindowId); }
void SelectVassal(const FString& WindowId, int32 Guid) { State().Vassal.Add(WindowId, Guid); }
void SelectFellow(const FString& WindowId, int32 Guid) { State().Fellow.Add(WindowId, Guid); }
void SelectFriend(const FString& WindowId, int32 Guid) { State().Friend.Add(WindowId, Guid); }
void SelectSquelch(const FString& WindowId, int32 Guid, const FString& Name) { State().Squelch.Add(WindowId, TPair<int32, FString>(Guid, Name)); }

void ClearSelection(const FString& WindowId, EPersonalUICommunityPage Page)
{
	FState& S = State();
	switch (Page)
	{
	case EPersonalUICommunityPage::Allegiance: S.Vassal.Remove(WindowId); break;
	case EPersonalUICommunityPage::Fellowship: S.Fellow.Remove(WindowId); break;
	case EPersonalUICommunityPage::Friends: S.Friend.Remove(WindowId); break;
	default: S.Squelch.Remove(WindowId); break;
	}
}

// --- The question ------------------------------------------------------------------------------------------------------------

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
				Q->Answer(bAction ? Action : S.QuestionCancel);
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

// --- The takeover ------------------------------------------------------------------------------------------------------------

int32 PageForRetailTab(const FString& Tab)
{
	if (Tab == TEXT("AllegiancePage"))
	{
		return int32(EPersonalUICommunityPage::Allegiance);
	}
	if (Tab == TEXT("FellowshipPage"))
	{
		return int32(EPersonalUICommunityPage::Fellowship);
	}
	if (Tab == TEXT("FriendsPage"))
	{
		return int32(EPersonalUICommunityPage::Friends);
	}
	if (Tab == TEXT("SquelchPage"))
	{
		return int32(EPersonalUICommunityPage::Squelch);
	}
	return INDEX_NONE;
}

void RegisterTakeover()
{
	UnregisterTakeover();
	// Retail's social panel: a tab (the Allegiance, Fellowship and Friends keys) opens its page; none (the toolbar's button) brings a
	// window on the section to the front, else opens the section on its key page (Fellowship), as the Community key does.
	FPersonalNewInterface::FPageTakeover Panel;
	Panel.Page = TEXT("SocialPanel_Field");
	Panel.Open = [](const FString& Tab)
	{
		const int32 Section = CommunitySection();
		const int32 Page = PageForRetailTab(Tab);
		if (Page == INDEX_NONE)
		{
			for (const FString& Id : PersonalUIMenu::OpenWindows())
			{
				if (PersonalUIMenu::SectionOf(Id) == Section)
				{
					PersonalUIWindows::Raise(Id);
					Log(FString::Printf(TEXT("retail social panel: '%s' comes to the front"), *Id));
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
			PersonalUIMenu::SectionKey(Section, Page, TEXT("retail social panel"));
		}
		Log(FString::Printf(TEXT("retail social panel (tab '%s'): the new page shows in '%s'"), *Tab, *PersonalUIMenu::FrontWindow()));
	};
	Panel.IsOpen = [](const FString& Tab)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		const int32 Page = PageForRetailTab(Tab);
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == CommunitySection() && (Page == INDEX_NONE || PersonalUIMenu::PageOf(Front) == Page);
	};
	Panel.Close = []
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		if (!Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == CommunitySection())
		{
			PersonalUIMenu::Close(Front, TEXT("retail social panel"));
		}
	};
	State().TakeoverIds.Add(FPersonalNewInterface::RegisterPage(MoveTemp(Panel)));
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
	const FPersonalUICommunitySnapshot& S = State().Snapshot;
	if (!S.bValid)
	{
		return TEXT("no character");
	}
	const FPersonalUIAllegiance& A = S.Allegiance;
	TArray<FString> Vassals, Fellows, Friends, Squelches, Options;
	for (const FPersonalUIAllegianceMember& V : A.Vassals)
	{
		Vassals.Add(FString::Printf(TEXT("'%s' %lld"), *V.Name, V.XP));
	}
	for (const FPersonalUIFellow& F : S.Fellowship.Fellows)
	{
		Fellows.Add(FString::Printf(TEXT("'%s' %s %d/%d %d/%d %d/%d"), *F.Name, *PersonalUICommunityModel::FellowStats(F), F.Health, F.HealthMax, F.Stamina, F.StaminaMax, F.Mana, F.ManaMax));
	}
	for (const FPersonalUIFriend& F : S.Friends)
	{
		Friends.Add(FString::Printf(TEXT("'%s' %s"), *F.Name, F.bOnline ? TEXT("online") : TEXT("offline")));
	}
	for (const FPersonalUISquelch& Q : S.Squelches)
	{
		Squelches.Add(FString::Printf(TEXT("'%s' %s"), *Q.Name, Q.bAccount ? TEXT("account") : TEXT("character")));
	}
	for (const TPair<int32, bool>& O : S.Options)
	{
		Options.Add(FString::Printf(TEXT("0x%02X %d"), O.Key, O.Value ? 1 : 0));
	}
	return FString::Printf(TEXT("allegiance %s: '%s', %s, monarch %s, patron %s, vassals [%s]; fellowship %s; friends [%s]; squelch [%s]; target %s; options [%s]"),
		A.bAny ? TEXT("yes") : TEXT("none"), *A.Name, *PersonalUICommunityModel::RankLine(A), A.bMonarchRow ? *A.Monarch.Name : TEXT("-"), A.bPatronRow ? *A.Patron.Name : TEXT("-"),
		*FString::Join(Vassals, TEXT(", ")), S.Fellowship.bIn ? *FString::Printf(TEXT("'%s' %s, leader 0x%08X, %s, fellows [%s]"), *S.Fellowship.Name,
			*PersonalUICommunityModel::MembersText(S.Fellowship.Fellows.Num()), uint32(S.Fellowship.LeaderGuid), S.Fellowship.bOpen ? TEXT("open") : TEXT("closed"),
			*FString::Join(Fellows, TEXT(", "))) : TEXT("none"),
		*FString::Join(Friends, TEXT(", ")), *FString::Join(Squelches, TEXT(", ")), S.Target.Guid ? *FString::Printf(TEXT("'%s'%s"), *S.Target.Name, S.Target.bPlayer ? TEXT(" (player)") : TEXT("")) : TEXT("none"),
		*FString::Join(Options, TEXT(", ")));
}

void SetEnvForTests(const FEnv* InEnv)
{
	FState& S = State();
	S.TestEnv = InEnv;
	S.bQuestionOpen = false;
	S.QuestionAnswer = nullptr;
}

void SetSnapshotForTests(const FPersonalUICommunitySnapshot* Snapshot)
{
	FState& S = State();
	S.bTestSnapshot = Snapshot != nullptr;
	S.Snapshot = Snapshot ? *Snapshot : FPersonalUICommunitySnapshot();
	FeedPages();
}

void ResetForTests()
{
	FState& S = State();
	S.Vassal.Reset();
	S.Fellow.Reset();
	S.Friend.Reset();
	S.Squelch.Reset();
	S.bAllegianceUpdates = false;
	S.bFellowshipUpdates = false;
	S.NextRead = 0.0;
}

// --- The console -------------------------------------------------------------------------------------------------------------

namespace
{
	/** The front main menu window's Community page (of that kind, when asked). */
	TSharedPtr<SPersonalUICommunityPage> FrontPage(TOptional<EPersonalUICommunityPage> Kind = {})
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		for (const TSharedRef<SPersonalUICommunityPage>& P : Pages())
		{
			if (P->GetWindowId() == Front && (!Kind || P->GetPage() == *Kind))
			{
				return P;
			}
		}
		return nullptr;
	}

	const TCHAR* PageWord(EPersonalUICommunityPage Page)
	{
		switch (Page)
		{
		case EPersonalUICommunityPage::Allegiance: return TEXT("Allegiance");
		case EPersonalUICommunityPage::Fellowship: return TEXT("Fellowship");
		case EPersonalUICommunityPage::Friends: return TEXT("Friends");
		default: return TEXT("Squelch");
		}
	}

	FString DescribePage(const SPersonalUICommunityPage& Page)
	{
		TArray<FString> Buttons, Checks, Rows;
		for (const FString& Word : Page.GetButtonWords())
		{
			const TSharedPtr<SPersonalUIButton> B = Page.GetButton(Word);
			Buttons.Add(FString::Printf(TEXT("%s%s %s"), *Word, B && Word == TEXT("Open") ? *FString::Printf(TEXT(" ('%s')"), *B->GetText().ToString()) : TEXT(""),
				B && B->CanAct() ? TEXT("available") : B && B->IsEnabled() ? TEXT("waiting") : TEXT("not available")));
		}
		for (const int32 Option : Page.GetCheckOptions())
		{
			const TSharedPtr<SPersonalUICheck> C = Page.GetCheck(Option);
			Checks.Add(FString::Printf(TEXT("0x%02X %s"), Option, C && C->IsChecked() ? TEXT("on") : TEXT("off")));
		}
		const TArray<FString>& Names = Page.GetRowNames();
		for (int32 I = 0; I < Names.Num(); ++I)
		{
			Rows.Add(FString::Printf(TEXT("%d '%s'"), I + 1, *Names[I]));
		}
		const TSharedPtr<SPersonalUITextInput> Field = Page.GetField();
		return FString::Printf(TEXT("%s%s in '%s': rows [%s]; buttons [%s]; checks [%s]%s"), PageWord(Page.GetPage()),
			Page.GetPage() == EPersonalUICommunityPage::Fellowship ? (Page.IsInFellowshipForm() ? TEXT(" (in one)") : TEXT(" (not in one)")) : TEXT(""),
			*Page.GetWindowId(), *FString::Join(Rows, TEXT(", ")), *FString::Join(Buttons, TEXT(", ")), *FString::Join(Checks, TEXT(", ")),
			Field ? *FString::Printf(TEXT("; field '%s'%s"), *Field->GetText().ToString(), Field->IsEditing() ? TEXT(" (editing)") : TEXT("")) : TEXT(""));
	}

	void Press(const TSharedPtr<SPersonalUIPressable>& Piece, const FString& Name)
	{
		if (Piece && Piece->CanAct())
		{
			Piece->Click();
		}
		else
		{
			Log(FString::Printf(TEXT("(console): %s: not available"), *Name));
		}
	}

	int32 OptionByName(const FString& Name)
	{
		const FString N = Name.ToLower().Replace(TEXT(" "), TEXT("")).Replace(TEXT("-"), TEXT(""));
		if (N == TEXT("ignoreallegiance")) return PersonalUICommunityOption::IgnoreAllegianceRequests;
		if (N == TEXT("ignorefellowship")) return PersonalUICommunityOption::IgnoreFellowshipRequests;
		if (N == TEXT("autoaccept")) return PersonalUICommunityOption::AutoAcceptFellowshipRequests;
		if (N == TEXT("sharexp")) return PersonalUICommunityOption::ShareFellowshipXP;
		if (N == TEXT("shareloot")) return PersonalUICommunityOption::ShareFellowshipLoot;
		if (N == TEXT("appearoffline")) return PersonalUICommunityOption::AppearOffline;
		return 0;
	}

	/** Keys as the keyboard gives them to the focused piece (a field being edited gets them; the game gets none). */
	void SlateKey(const FKey& Key)
	{
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
			FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
		}
	}

	void SlateType(const FString& Text)
	{
		if (!FSlateApplication::IsInitialized())
		{
			return;
		}
		for (const TCHAR C : Text)
		{
			const FKey Key(*FString::Printf(TEXT("%c"), FChar::ToUpper(C)));
			FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
			FSlateApplication::Get().ProcessKeyCharEvent(FCharacterEvent(C, FModifierKeysState(), 0, false));
			FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
		}
	}

	void RunPage(SPersonalUICommunityPage& Page, const FString& V, const FString& Rest)
	{
		const FString Word = V == TEXT("swear") ? TEXT("Swear") : V == TEXT("break") ? TEXT("Break") : V == TEXT("kick") ? TEXT("Kick")
			: V == TEXT("create") ? TEXT("Create Fellowship") : V == TEXT("leader") ? TEXT("Leader") : V == TEXT("quit") ? TEXT("Quit")
			: V == TEXT("open") ? TEXT("Open") : V == TEXT("recruit") ? TEXT("Recruit") : V == TEXT("dismiss") ? TEXT("Dismiss")
			: V == TEXT("disband") ? TEXT("Disband") : V == TEXT("tell") ? TEXT("Send Tell") : V == TEXT("remove") ? TEXT("Remove")
			: V == TEXT("add") ? TEXT("Add") : FString();
		if (V == TEXT("select"))
		{
			// A click on a row: its place (1 the first) or its name.
			int32 Index = Rest.IsNumeric() ? FCString::Atoi(*Rest) - 1 : Page.GetRowNames().IndexOfByPredicate([&Rest](const FString& N) { return N.Equals(Rest, ESearchCase::IgnoreCase); });
			if (Page.GetRowIds().IsValidIndex(Index))
			{
				Page.ClickRow(Index);
			}
			else
			{
				Log(FString::Printf(TEXT("(console): select '%s': not in the list"), *Rest));
			}
		}
		else if (V == TEXT("squelch"))
		{
			// squelch <character|account> [name]: the name typed in the field (when given), then the button.
			FString Kind, Name;
			if (!Rest.Split(TEXT(" "), &Kind, &Name))
			{
				Kind = Rest;
			}
			if (Page.GetField() && !Name.IsEmpty())
			{
				Page.GetField()->SetText(FText::FromString(Name));
			}
			Press(Page.GetButton(Kind.Equals(TEXT("account"), ESearchCase::IgnoreCase) ? TEXT("Squelch Account") : TEXT("Squelch Character")), TEXT("squelch ") + Kind);
		}
		else if (V == TEXT("type") || V == TEXT("enter"))
		{
			// type <text>: the field gets the keyboard and the text is typed key by key; enter [text]: the same, then Enter.
			const TSharedPtr<SPersonalUITextInput> Field = Page.GetField();
			if (!Field)
			{
				Log(TEXT("(console): this page has no field"));
				return;
			}
			Field->BeginEditing();
			SlateType(Rest);
			if (V == TEXT("enter"))
			{
				SlateKey(EKeys::Enter);
			}
		}
		else if (V == TEXT("option"))
		{
			// option <name> [on|off]: a click on its check box (only when it is not that already).
			FString Name = Rest, Value;
			Rest.Split(TEXT(" "), &Name, &Value, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
			if (Value.IsEmpty() || (!Value.Equals(TEXT("on"), ESearchCase::IgnoreCase) && !Value.Equals(TEXT("off"), ESearchCase::IgnoreCase)))
			{
				Name = Rest;
				Value.Reset();
			}
			const int32 Option = OptionByName(Name);
			const TSharedPtr<SPersonalUICheck> Check = Option ? Page.GetCheck(Option) : nullptr;
			if (!Check)
			{
				Log(FString::Printf(TEXT("(console): option '%s': not on this page"), *Name));
				return;
			}
			if (Value.IsEmpty() || Check->IsChecked() != Value.Equals(TEXT("on"), ESearchCase::IgnoreCase))
			{
				Press(Check, TEXT("option ") + Name);
			}
			else
			{
				Log(FString::Printf(TEXT("(console): option '%s' is %s already"), *Name, *Value));
			}
		}
		else if (!Word.IsEmpty())
		{
			if (V == TEXT("create") || V == TEXT("add"))
			{
				// create <name>, add <name>: the name typed in the field (when given), then the button.
				if (Page.GetField() && !Rest.IsEmpty())
				{
					Page.GetField()->SetText(FText::FromString(Rest));
				}
			}
			Press(Page.GetButton(Word), V);
		}
		else
		{
			Log(FString::Printf(TEXT("(console): unknown '%s'"), *V));
			return;
		}
		ReadNow();
		Log(FString::Printf(TEXT("(console): %s"), *DescribePage(Page)));
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Community"),
		TEXT("New interface, stage E4: the Community section. <Allegiance|Fellowship|Friends|Squelch> [new] (shows the page in the front main menu window, or opens one); ")
		TEXT("select <n|name> (a click on a row of the page's list); swear; break (the question); kick; create [name]; leader; quit; open; recruit; dismiss; disband; ")
		TEXT("tell (Send Tell); remove (Friends: the question; Squelch: removes); add [name]; squelch <character|account> [name]; ")
		TEXT("type <text> (the field gets the keyboard, the text typed key by key); enter [text] (the same, then Enter); option <ignoreallegiance|ignorefellowship|autoaccept|sharexp|shareloot|appearoffline> [on|off] ")
		TEXT("(a click on its check box); answer <Break|Remove|Yes|No|Cancel|escape|close> (the open question; Swear and Kick: Yes or No); chat (the chat input's text); selfselect (selects one's own character); ")
		TEXT("server <command> (sends '@<command>', ace-test); log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FString Verb = Args.Num() ? Args[0] : FString(TEXT("log"));
			const FString Rest = Args.Num() > 1 ? FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")) : FString();
			ReadNow();
			const int32 Section = CommunitySection();
			for (const EPersonalUICommunityPage P : {EPersonalUICommunityPage::Allegiance, EPersonalUICommunityPage::Fellowship, EPersonalUICommunityPage::Friends, EPersonalUICommunityPage::Squelch})
			{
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
					if (const TSharedPtr<SPersonalUICommunityPage> Page = FrontPage())
					{
						Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
					}
					return;
				}
			}
			const FString V = Verb.ToLower();
			if (V == TEXT("log"))
			{
				Log(FString::Printf(TEXT("(console): %s"), *Describe()));
				if (const TSharedPtr<SPersonalUICommunityPage> Page = FrontPage())
				{
					Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
				}
				return;
			}
			if (V == TEXT("answer"))
			{
				Log(FString::Printf(TEXT("(console): answer %s: %s"), *Rest, AnswerQuestion(Rest) ? TEXT("given") : TEXT("no question is open")));
				ReadNow();
				return;
			}
			if (V == TEXT("chat"))
			{
				Log(FString::Printf(TEXT("(console): chat input '%s'"), *FPersonalNewInterface::ChatInputForTests(Binder())));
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
				// Test runs on ace-test: the server's admin commands.
				if (UACEClientSubsystem* C = Client(); C && !Rest.IsEmpty())
				{
					C->SendChatMessage(TEXT("@") + Rest);
					Log(FString::Printf(TEXT("(console): sent '@%s'"), *Rest));
				}
				return;
			}
			const TSharedPtr<SPersonalUICommunityPage> Page = FrontPage();
			if (!Page)
			{
				Log(TEXT("(console): no Community page is in the front window"));
				return;
			}
			RunPage(*Page, V, Rest);
		}));
}
}
