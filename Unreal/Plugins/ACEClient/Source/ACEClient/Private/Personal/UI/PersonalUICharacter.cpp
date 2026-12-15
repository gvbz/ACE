#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUICharacterPage.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "UI/ACEUIGameplayBinder.h"
#include "ACETypes.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Texture2D.h"
#include "HAL/IConsoleManager.h"
#include "Styling/SlateBrush.h"
#include "UI/ACEUIResourceResolver.h"
#include "UObject/StrongObjectPtr.h"

namespace PersonalUICharacter
{
namespace
{
	struct FBrushEntry
	{
		TStrongObjectPtr<UTexture2D> Texture;
		FSlateBrush Brush;
	};

	struct FState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		FPersonalUICharacterSnapshot Snapshot;
		bool bTestSnapshot = false;
		TArray<TWeakPtr<SPersonalUICharacterPage>> Pages;
		/** "<window>|<page>" to the selected row's key; "<window>" to the selected title. */
		TMap<FString, FString> Selected;
		TMap<FString, int32> SelectedTitles;
		double NextRead = 0.0;
		/** A raise, training or title sent: its key, when, and what the stat looked like then. */
		struct FPending
		{
			double At = 0.0;
			FString Before;
		};
		TMap<FString, FPending> Pending;
		bool bNoPending = false;
		TFunction<void(const FSent&)> SentSink;
		TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> AskOverride;
		/** The training question that is open: its skill and what answering it does. */
		bool bQuestionOpen = false;
		FString QuestionKey;
		TFunction<void(const FString&)> QuestionAnswer;
		TArray<int32> TakeoverIds;
		TMap<int32, TSharedPtr<FBrushEntry>> Brushes;
		TFunction<const FSlateBrush*(int32)> IconSource;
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

	void Log(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Character %s"), *Line);
	}

	int32 CharacterSection()
	{
		return PersonalUIMenu::FindSection(TEXT("Character"));
	}

	const TCHAR* PageName(EPersonalUICharacterPage Page)
	{
		switch (Page)
		{
		case EPersonalUICharacterPage::Attributes: return TEXT("Attributes");
		case EPersonalUICharacterPage::Skills: return TEXT("Skills");
		case EPersonalUICharacterPage::Titles: return TEXT("Titles");
		default: return TEXT("Information");
		}
	}

	/** What a stat looks like now, to see that an answer came (its spent experience, value and the credits). */
	FString Signature(const FPersonalUICharacterSnapshot& S, const FString& Key)
	{
		if (Key.StartsWith(TEXT("title:")))
		{
			return FString::FromInt(S.DisplayTitle);
		}
		const FPersonalUICharacterStat* Stat = S.FindStat(Key);
		return Stat ? FString::Printf(TEXT("%d %d %d %d %lld %d"), Stat->XpSpent, Stat->Unbuffed, Stat->Buffed, int32(Stat->Group), S.Unassigned, S.SkillCredits) : FString();
	}

	void FeedPages()
	{
		FState& S = State();
		S.Pages.RemoveAll([](const TWeakPtr<SPersonalUICharacterPage>& P) { return !P.IsValid(); });
		for (const TWeakPtr<SPersonalUICharacterPage>& Weak : S.Pages)
		{
			const TSharedPtr<SPersonalUICharacterPage> Page = Weak.Pin();
			if (Page && !(Page->GetShown() == S.Snapshot))
			{
				Page->Show(S.Snapshot);
			}
		}
	}

	void Send(const FSent& Sent)
	{
		FState& S = State();
		if (S.SentSink)
		{
			S.SentSink(Sent);
			return;
		}
		UACEClientSubsystem* C = Client();
		if (!C)
		{
			Log(FString::Printf(TEXT("%s: no client"), *Sent.What));
			return;
		}
		// As retail's RaiseSelectedStat: the subsystem's calls, the amount at most MAX_int32 (attributes and vitals take an int64, v176).
		const int32 Amount = int32(FMath::Clamp<int64>(Sent.Amount, 0, MAX_int32));
		if (Sent.What == TEXT("RaiseAttribute"))
		{
			C->SendRaiseAttribute(Sent.Id, int64(Amount));
		}
		else if (Sent.What == TEXT("RaiseVital"))
		{
			C->SendRaiseVital(Sent.Id, int64(Amount));
		}
		else if (Sent.What == TEXT("RaiseSkill"))
		{
			C->SendRaiseSkill(Sent.Id, Amount);
		}
		else if (Sent.What == TEXT("TrainSkill"))
		{
			C->SendTrainSkill(Sent.Id, Amount);
		}
		else if (Sent.What == TEXT("SetTitle"))
		{
			C->SendSetTitle(Sent.Id);
		}
	}

	void MarkPending(const FString& Key)
	{
		FState& S = State();
		if (!S.bNoPending)
		{
			S.Pending.Add(Key, {FPlatformTime::Seconds(), Signature(S.Snapshot, Key)});
		}
	}

	bool ReadClient(FPersonalUICharacterSnapshot& Out)
	{
		UACEClientSubsystem* C = Client();
		if (!C || C->GetSessionState() != EACESessionState::InWorld)
		{
			return false;
		}
		const FACEPlayerVitals& V = C->GetPlayerVitalsView();
		PersonalUICharacterModel::FSource Source;
		FACEWorldObject Me;
		if (C->GetWorldObject(C->GetPlayerGuid(), Me))
		{
			Source.Name = Me.Name;
		}
		if (Source.Name.IsEmpty() && C->GetSession())
		{
			Source.Name = C->GetSession()->GetPlayerName();
		}
		Source.DisplayTitle = C->GetDisplayTitleId();
		Source.TitleIds = C->GetCharacterTitleIds();
		Source.bBurdenKnown = C->TryGetPlayerEncumbrance(Source.Burden);
		if (UACEUIResourceResolver* R = C->GetUIResourceResolver())
		{
			// The retail title names from the DAT (his Titles panel since v180).
			TWeakObjectPtr<UACEUIResourceResolver> WR(R);
			Source.TitleName = [WR](int32 Id)
			{
				const FString Name = WR.IsValid() ? WR->ResolveCharacterTitleName(uint32(Id)) : FString();
				return Name.IsEmpty() ? PersonalUICharacterModel::UnknownTitleName(Id) : Name;
			};
		}
		if (UACEDatSubsystem* D = Dat())
		{
			TWeakObjectPtr<UACEDatSubsystem> W(D);
			Source.SkillInfo = [W](int32 Id, FString& Name, int32& Icon)
			{
				uint32 Did = 0;
				const bool bOk = W.IsValid() && W->TryGetSkillInfo(uint32(Id), Name, Did);
				Icon = int32(Did);
				return bOk;
			};
			Source.TrainedCost = [W](int32 Id, int32& Cost) { return W.IsValid() && W->TryGetSkillTrainedCost(uint32(Id), Cost); };
			Source.MinLevel = [W](int32 Id, int32& Level)
			{
				uint32 L = 0;
				const bool bOk = W.IsValid() && W->TryGetSkillMinLevel(uint32(Id), L);
				Level = int32(L);
				return bOk;
			};
			Source.SkillTip = [W](int32 Id) { FString Text; if (W.IsValid()) { W->TryGetSkillTooltip(uint32(Id), Text); } return Text; };
			// V lives through Read (the source is not kept).
			Source.XpToNext = [W, &V](const FPersonalUICharacterStat& Stat, int32 Sac, int32 RankCount, int64& Needed, int64& Max)
			{
				return W.IsValid() && XpToNext(W.Get(), V, Stat, Sac, RankCount, Needed, Max);
			};
			Source.XpToLevel = [W](int64 Total, int32 Level, int64& Needed, float& Share) { return W.IsValid() && W->TryGetXpToNextLevel(Total, Level, Needed, &Share); };
		}
		PersonalUICharacterModel::Read(V, Source, Out);
		return true;
	}
}

bool XpToNext(UACEDatSubsystem* Dat, const FACEPlayerVitals& V, const FPersonalUICharacterStat& Stat, int32 AdvancementClass, int32 RankCount,
	int64& OutNeeded, int64& OutMax)
{
	OutNeeded = OutMax = 0;
	if (!Dat)
	{
		return false;
	}
	switch (Stat.Kind)
	{
	case EPersonalUIStatKind::Attribute: return Dat->TryGetStatRaiseCost(V, Stat.Id, 0, OutNeeded, &OutMax, RankCount);
	case EPersonalUIStatKind::Vital: return Dat->TryGetStatRaiseCost(V, 0, Stat.Id, OutNeeded, &OutMax, RankCount);
	default: return Dat->TryGetSkillXpToNextRank(AdvancementClass, Stat.XpSpent, OutNeeded, &OutMax, RankCount);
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
	FPersonalUICharacterSnapshot Fresh;
	if (!ReadClient(Fresh))
	{
		return false;
	}
	if (!(Fresh == S.Snapshot))
	{
		S.Snapshot = MoveTemp(Fresh);
		FeedPages();
	}
	return true;
}

void Tick(float DeltaTime)
{
	FState& S = State();
	S.Pages.RemoveAll([](const TWeakPtr<SPersonalUICharacterPage>& P) { return !P.IsValid(); });
	ForgetClosedWindows();
	const double Now = FPlatformTime::Seconds();
	// A raise or training waits until its stat changes (the server's answer), at most 3 s.
	for (auto It = S.Pending.CreateIterator(); It; ++It)
	{
		if (Now - It.Value().At > 3.0 || Signature(S.Snapshot, It.Key()) != It.Value().Before)
		{
			It.RemoveCurrent();
		}
	}
	if (S.Pages.Num() == 0 || S.bTestSnapshot || Now < S.NextRead)
	{
		return;
	}
	// A few times a second while a page is open, as the Backpack page reads the inventory.
	S.NextRead = Now + 0.2;
	ReadNow();
}

TSharedRef<SPersonalUICharacterPage> MakePage(const FString& WindowId, EPersonalUICharacterPage Page)
{
	FState& S = State();
	// The page shows the character from its first frame, whatever opened it.
	if (S.Pages.Num() == 0)
	{
		ReadNow();
	}
	TSharedRef<SPersonalUICharacterPage> NewPage = SNew(SPersonalUICharacterPage).WindowId(WindowId).Page(Page);
	S.Pages.Add(NewPage);
	return NewPage;
}

TArray<TSharedRef<SPersonalUICharacterPage>> Pages()
{
	TArray<TSharedRef<SPersonalUICharacterPage>> Out;
	for (const TWeakPtr<SPersonalUICharacterPage>& Weak : State().Pages)
	{
		if (const TSharedPtr<SPersonalUICharacterPage> P = Weak.Pin())
		{
			Out.Add(P.ToSharedRef());
		}
	}
	return Out;
}

const FPersonalUICharacterSnapshot& Current()
{
	return State().Snapshot;
}

FString SelectedKey(const FString& WindowId, EPersonalUICharacterPage Page)
{
	return State().Selected.FindRef(FString::Printf(TEXT("%s|%d"), *WindowId, int32(Page)));
}

namespace
{
	uint32 GSelectionRevision = 0;
}

void SetSelectedKey(const FString& WindowId, EPersonalUICharacterPage Page, const FString& Key)
{
	State().Selected.Add(FString::Printf(TEXT("%s|%d"), *WindowId, int32(Page)), Key);
	++GSelectionRevision;
}

uint32 SelectionRevision()
{
	return GSelectionRevision;
}

int32 SelectedTitle(const FString& WindowId)
{
	return State().SelectedTitles.FindRef(WindowId);
}

void SetSelectedTitle(const FString& WindowId, int32 TitleId)
{
	State().SelectedTitles.Add(WindowId, TitleId);
}

void ForgetClosedWindows()
{
	FState& S = State();
	for (auto It = S.Selected.CreateIterator(); It; ++It)
	{
		FString Window, Page;
		It.Key().Split(TEXT("|"), &Window, &Page);
		if (!PersonalUIMenu::IsOpen(Window))
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = S.SelectedTitles.CreateIterator(); It; ++It)
	{
		if (!PersonalUIMenu::IsOpen(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

bool IsPending(const FString& Key)
{
	// After-merge build 1 (P8): nothing waiting, nothing looked up (the train arrow asks every frame).
	const FState& S = State();
	return S.Pending.Num() > 0 && S.Pending.Contains(Key);
}

bool Raise(const FString& Key, int32 Times, const TCHAR* Source)
{
	FState& S = State();
	const FPersonalUICharacterStat* Stat = S.Snapshot.FindStat(Key);
	if (!Stat)
	{
		Log(FString::Printf(TEXT("raise %s by %d (%s): no such row"), *Key, Times, Source));
		return false;
	}
	// From the character's state at this moment, as retail's RaiseSelectedStat: no wait for the server's answer, so fast clicks
	// each send (gvbz, 2026-11-27).
	const PersonalUICharacterModel::FRaise Plan = PersonalUICharacterModel::PlanRaise(*Stat, S.Snapshot.Unassigned, Times);
	if (!Plan.bCan)
	{
		Log(FString::Printf(TEXT("raise %s by %d (%s): not available (%s)"), *Stat->Name, Times, Source, *Plan.Why));
		return false;
	}
	FSent Sent;
	Sent.What = Stat->Kind == EPersonalUIStatKind::Attribute ? TEXT("RaiseAttribute") : Stat->Kind == EPersonalUIStatKind::Vital ? TEXT("RaiseVital") : TEXT("RaiseSkill");
	Sent.Id = Stat->Id;
	Sent.Amount = Plan.Xp;
	Log(FString::Printf(TEXT("raise %s by %d (%s): %s %d with %s experience (%d points; unassigned %s, value %d)"), *Stat->Name, Times, Source, *Sent.What, Sent.Id,
		*PersonalUICharacterModel::Number(Plan.Xp), Plan.Points, *PersonalUICharacterModel::Number(S.Snapshot.Unassigned), Stat->Buffed));
	Send(Sent);
	return true;
}

FPersonalUIConfirmForm TrainForm(const FPersonalUICharacterStat& Skill)
{
	// A question from the client: a title with the action, Cancel first, then the action's own name (ConfirmWindow card).
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("CharacterTrainSkill");
	Form.Title = TEXT("Train Skill");
	Form.Text = FString::Printf(TEXT("Train <Name>%s</> for %d Skill %s?"), *Skill.Name, Skill.TrainCost, Skill.TrainCost == 1 ? TEXT("Credit") : TEXT("Credits"));
	Form.Buttons = {TEXT("Cancel"), TEXT("Train")};
	Form.Cancel = TEXT("Cancel");
	return Form;
}

bool AskTrain(const FString& Key, const TCHAR* Source)
{
	FState& S = State();
	const FPersonalUICharacterStat* Stat = S.Snapshot.FindStat(Key);
	if (!Stat || !PersonalUICharacterModel::CanTrain(*Stat, S.Snapshot.SkillCredits) || IsPending(Key) || S.bQuestionOpen)
	{
		Log(FString::Printf(TEXT("train %s (%s): not available (%s)"), Stat ? *Stat->Name : *Key, Source,
			!Stat ? TEXT("no such row") : S.bQuestionOpen ? TEXT("a question is open") : IsPending(Key) ? TEXT("waiting for the last one")
			: Stat->Group != EPersonalUISkillGroup::Untrained && Stat->Group != EPersonalUISkillGroup::Unusable ? TEXT("not untrained")
			: Stat->TrainCost <= 0 ? TEXT("no training cost") : TEXT("not enough skill credits")));
		return false;
	}
	const FPersonalUICharacterStat Skill = *Stat;
	const FPersonalUIConfirmForm Form = TrainForm(Skill);
	auto OnAnswer = [Skill, Key](const FString& Button)
	{
		FState& St = State();
		St.bQuestionOpen = false;
		St.QuestionAnswer = nullptr;
		St.QuestionKey.Reset();
		if (Button != TEXT("Train"))
		{
			Log(FString::Printf(TEXT("train %s: %s, nothing sent"), *Skill.Name, *Button));
			return;
		}
		FSent Sent;
		Sent.What = TEXT("TrainSkill");
		Sent.Id = Skill.Id;
		Sent.Amount = Skill.TrainCost;
		Log(FString::Printf(TEXT("train %s: Train, TrainSkill %d with %d skill credits (available %d)"), *Skill.Name, Skill.Id, Skill.TrainCost, St.Snapshot.SkillCredits));
		MarkPending(Key);
		Send(Sent);
	};
	S.bQuestionOpen = true;
	S.QuestionKey = Key;
	S.QuestionAnswer = OnAnswer;
	bool bAsked = false;
	if (S.AskOverride)
	{
		bAsked = S.AskOverride(Form, OnAnswer);
	}
	else
	{
		UACEClientSubsystem* C = Client();
		UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
		bAsked = PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, OnAnswer);
	}
	if (!bAsked)
	{
		S.bQuestionOpen = false;
		S.QuestionAnswer = nullptr;
		Log(FString::Printf(TEXT("train %s (%s): the question cannot be shown"), *Skill.Name, Source));
		return false;
	}
	Log(FString::Printf(TEXT("train %s (%s): asked '%s'"), *Skill.Name, Source, *Form.Text.Replace(TEXT("<Name>"), TEXT("")).Replace(TEXT("</>"), TEXT(""))));
	return true;
}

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
	// The real window answers through its own buttons, Escape and the close box (which answer Cancel).
	if (!S.AskOverride)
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
				Q->Answer(Answer.Equals(TEXT("train"), ESearchCase::IgnoreCase) ? TEXT("Train") : TEXT("Cancel"));
			}
			return true;
		}
	}
	const TFunction<void(const FString&)> Do = S.QuestionAnswer;
	if (Do)
	{
		Do(Answer.Equals(TEXT("train"), ESearchCase::IgnoreCase) ? FString(TEXT("Train")) : FString(TEXT("Cancel")));
	}
	return true;
}

bool SetDisplayTitle(int32 TitleId, const TCHAR* Source)
{
	FState& S = State();
	const FString Key = FString::Printf(TEXT("title:%d"), TitleId);
	if (TitleId == 0 || TitleId == S.Snapshot.DisplayTitle || IsPending(Key))
	{
		Log(FString::Printf(TEXT("set display title %d (%s): not available (%s)"), TitleId, Source, TitleId == 0 ? TEXT("none selected") : IsPending(Key) ? TEXT("waiting") : TEXT("already the display title")));
		return false;
	}
	FSent Sent;
	Sent.What = TEXT("SetTitle");
	Sent.Id = TitleId;
	Log(FString::Printf(TEXT("set display title (%s): SetTitle %d '%s' (was %d '%s')"), Source, TitleId, *S.Snapshot.TitleName(TitleId),
		S.Snapshot.DisplayTitle, *S.Snapshot.DisplayTitleName()));
	MarkPending(Key);
	Send(Sent);
	return true;
}

void SetSentForTests(TFunction<void(const FSent&)> Sink)
{
	State().SentSink = MoveTemp(Sink);
}

void SetAskForTests(TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> Ask)
{
	FState& S = State();
	S.AskOverride = MoveTemp(Ask);
	S.bQuestionOpen = false;
	S.QuestionAnswer = nullptr;
}

void SetSnapshotForTests(const FPersonalUICharacterSnapshot* Snapshot)
{
	FState& S = State();
	S.bTestSnapshot = Snapshot != nullptr;
	S.Snapshot = Snapshot ? *Snapshot : FPersonalUICharacterSnapshot();
	S.Pending.Reset();
	FeedPages();
}

void SetNoPendingForTests(bool bNoPending)
{
	State().bNoPending = bNoPending;
	State().Pending.Reset();
}

const FSlateBrush* IconBrush(int32 Did)
{
	FState& S = State();
	if (Did == 0)
	{
		return nullptr;
	}
	if (S.IconSource)
	{
		return S.IconSource(Did);
	}
	if (const TSharedPtr<FBrushEntry>* Found = S.Brushes.Find(Did))
	{
		return (*Found)->Texture ? &(*Found)->Brush : nullptr;
	}
	UACEClientSubsystem* C = Client();
	UACEUIResourceResolver* R = C ? C->GetUIResourceResolver() : nullptr;
	if (!R)
	{
		return nullptr;
	}
	// The game's icons, as the retail panel draws them (ResolveIconTexture).
	const TSharedPtr<FBrushEntry> Entry = MakeShared<FBrushEntry>();
	if (UTexture2D* Texture = R->ResolveIconTexture(uint32(Did)))
	{
		Entry->Texture.Reset(Texture);
		Entry->Brush.SetResourceObject(Texture);
		Entry->Brush.DrawAs = ESlateBrushDrawType::Image;
		Entry->Brush.Tiling = ESlateBrushTileType::NoTile;
		Entry->Brush.ImageSize = FVector2D(32.f, 32.f);
	}
	S.Brushes.Add(Did, Entry);
	return Entry->Texture ? &Entry->Brush : nullptr;
}

void SetIconsForTests(TFunction<const FSlateBrush*(int32)> Icons)
{
	State().IconSource = MoveTemp(Icons);
}

int32 PageForRetailTab(const FString& Tab)
{
	if (Tab == TEXT("AttributePage"))
	{
		return int32(EPersonalUICharacterPage::Attributes);
	}
	if (Tab == TEXT("SkillPage"))
	{
		return int32(EPersonalUICharacterPage::Skills);
	}
	if (Tab == TEXT("CharacterTitlePage"))
	{
		return int32(EPersonalUICharacterPage::Titles);
	}
	return INDEX_NONE;
}

void RegisterTakeover()
{
	UnregisterTakeover();
	// Retail's skill panel (its Attributes, Skills and Titles tabs): whatever opens it opens the new page instead. With a tab (the
	// Attributes and Skills keys), that page; without (the toolbar's button), a window on the section comes to the front, else the
	// section opens on its key page as the Character key does.
	FPersonalNewInterface::FPageTakeover Takeover;
	Takeover.Page = TEXT("SkillManagementPanel_Field");
	Takeover.Open = [](const FString& Tab)
	{
		const int32 Section = CharacterSection();
		const int32 Page = PageForRetailTab(Tab);
		const FString Showing = PersonalUIMenu::FindShowing(Section, Page);
		if (Page == INDEX_NONE)
		{
			for (const FString& Id : PersonalUIMenu::OpenWindows())
			{
				if (PersonalUIMenu::SectionOf(Id) == Section)
				{
					PersonalUIWindows::Raise(Id);
					Log(FString::Printf(TEXT("retail skill panel: '%s' comes to the front"), *Id));
					return;
				}
			}
		}
		if (!Showing.IsEmpty())
		{
			PersonalUIWindows::Raise(Showing);
		}
		else
		{
			PersonalUIMenu::SectionKey(Section, Page, TEXT("retail skill panel"));
		}
		Log(FString::Printf(TEXT("retail skill panel (tab '%s'): the new page shows in '%s'"), *Tab, *PersonalUIMenu::FrontWindow()));
	};
	Takeover.IsOpen = [](const FString& Tab)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		const int32 Page = PageForRetailTab(Tab);
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == CharacterSection() && (Page == INDEX_NONE || PersonalUIMenu::PageOf(Front) == Page);
	};
	Takeover.Close = []
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		if (!Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == CharacterSection())
		{
			PersonalUIMenu::Close(Front, TEXT("retail skill panel"));
		}
	};
	State().TakeoverIds.Add(FPersonalNewInterface::RegisterPage(MoveTemp(Takeover)));
	// Retail's Character Information page (the burden indicator's click): nothing opens while the new interface is on
	// (gvbz, 2026-11-27). With it off the registry is not asked, so the retail page opens as before.
	FPersonalNewInterface::FPageTakeover Info;
	Info.Page = TEXT("CharacterInfoPanel_Field");
	Info.Open = [](const FString&) { Log(TEXT("retail Character Information: nothing opens while the new interface is on")); };
	Info.IsOpen = [](const FString&) { return false; };
	Info.Close = [] {};
	State().TakeoverIds.Add(FPersonalNewInterface::RegisterPage(MoveTemp(Info)));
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
	const FPersonalUICharacterSnapshot& S = State().Snapshot;
	if (!S.bValid)
	{
		return TEXT("no character");
	}
	return FString::Printf(TEXT("'%s' (%s; %s) level %d, total %s, to next level %s (%d%%), unassigned %s, credits %d, luminance %s/%s; %d attributes, %d vitals, %d skills, %d titles (display %d '%s')"),
		*S.Name, *S.HeaderLine(), *S.PkStatus, S.Level, *PersonalUICharacterModel::Number(S.TotalXp), *PersonalUICharacterModel::Number(S.XpToNextLevel),
		FMath::FloorToInt(S.LevelShare * 100.f), *PersonalUICharacterModel::Number(S.Unassigned), S.SkillCredits, *PersonalUICharacterModel::Number(S.Luminance),
		*PersonalUICharacterModel::Number(S.MaxLuminance), S.Attributes.Num(), S.Vitals.Num(), S.Skills.Num(), S.Titles.Num(), S.DisplayTitle, *S.DisplayTitleName());
}

// ---------------------------------------------------------------------------------------------------------------------------
// Console

namespace
{
	/** The page in the front main menu window on Character, else the first open page. */
	TSharedPtr<SPersonalUICharacterPage> FrontPage()
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		TSharedPtr<SPersonalUICharacterPage> First;
		for (const TSharedRef<SPersonalUICharacterPage>& P : Pages())
		{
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

	/** A row by key (attribute:2), by number (1 is the first) or by name. */
	FString FindKey(const SPersonalUICharacterPage& Page, const FString& Word)
	{
		const TArray<FString>& Keys = Page.GetRowKeys();
		if (Keys.Contains(Word))
		{
			return Word;
		}
		if (Word.IsNumeric())
		{
			const int32 N = FCString::Atoi(*Word) - 1;
			return Keys.IsValidIndex(N) ? Keys[N] : FString();
		}
		for (const FString& Key : Keys)
		{
			if (const FPersonalUICharacterStat* S = Page.GetShown().FindStat(Key))
			{
				if (S->Name.Equals(Word, ESearchCase::IgnoreCase))
				{
					return Key;
				}
			}
		}
		return FString();
	}

	int32 FindTitle(const SPersonalUICharacterPage& Page, const FString& Word)
	{
		const TArray<int32>& Ids = Page.GetTitleIds();
		if (Word.IsNumeric())
		{
			// A number up to the list's length is the nth title; a larger one a title's id.
			const int32 N = FCString::Atoi(*Word);
			return N >= 1 && N <= Ids.Num() ? Ids[N - 1] : Ids.Contains(N) ? N : 0;
		}
		for (const FPersonalUICharacterTitle& T : Page.GetShown().Titles)
		{
			if (T.Name.Equals(Word, ESearchCase::IgnoreCase))
			{
				return T.Id;
			}
		}
		return 0;
	}

	FString DescribePage(const SPersonalUICharacterPage& Page)
	{
		FString Line = FString::Printf(TEXT("page %s in '%s'"), PageName(Page.GetPage()), *Page.GetWindowId());
		if (Page.GetPage() == EPersonalUICharacterPage::Attributes || Page.GetPage() == EPersonalUICharacterPage::Skills)
		{
			const FPersonalUICharacterStat* S = Page.GetSelectedStat();
			Line += FString::Printf(TEXT("; groups [%s]; %d rows; selected %s"), *FString::Join(Page.GetHeadingTexts(), TEXT(", ")), Page.GetListRows().Num(), S ? *S->Key() : TEXT("none"));
			if (S)
			{
				Line += FString::Printf(TEXT(" '%s' (%d) %d, box %s"), *S->Name, S->Unbuffed, S->Buffed, *Page.GetInsetForm());
				if (Page.GetInsetForm() == TEXT("trained"))
				{
					Line += FString::Printf(TEXT(", next point %s, +10 %s for %d, at max %s; +1 %s, +10 %s"), *PersonalUICharacterModel::Number(S->NextCost),
						*PersonalUICharacterModel::Number(S->TenCost), S->TenPoints, S->bAtMax ? TEXT("yes") : TEXT("no"),
						Page.GetRaiseOne() && Page.GetRaiseOne()->IsAvailable() ? TEXT("available") : TEXT("not available"),
						Page.GetRaiseTen() && Page.GetRaiseTen()->IsAvailable() ? TEXT("available") : TEXT("not available"));
				}
				else if (Page.GetInsetForm() == TEXT("untrained"))
				{
					Line += FString::Printf(TEXT(", %d credits to train, train %s"), S->TrainCost, Page.GetTrain() && Page.GetTrain()->IsAvailable() ? TEXT("available") : TEXT("not available"));
				}
			}
		}
		else if (Page.GetPage() == EPersonalUICharacterPage::Titles)
		{
			Line += FString::Printf(TEXT("; %d titles; selected %d; display %d '%s'; Set as Display Title %s"), Page.GetTitleIds().Num(), Page.GetSelectedTitle(),
				Page.GetShown().DisplayTitle, *Page.GetCurrentTitleText(), Page.IsSetAvailable() ? TEXT("available") : TEXT("not available"));
		}
		else
		{
			Line += FString::Printf(TEXT("; groups [%s]; %d rows"), *FString::Join(Page.GetHeadingTexts(), TEXT(", ")), Page.GetListRows().Num());
		}
		return Line;
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Character"),
		TEXT("New interface, stage E1: the Character section. <Attributes|Skills|Titles|Information> [new] (shows the page in the front main menu window, or opens one); ")
		TEXT("select <key|n|name> (a row of the front page: attribute:2, skill:6, the nth row, or its name); raise [1|10] [key|n|name] (the plain or the +10 arrow, on the ")
		TEXT("selected row); train [key|n|name] (the train arrow: asks first); answer <Train|Cancel|escape|close> (the training question); title <n|id|name> (a title ")
		TEXT("clicked); settitle (Set as Display Title); doubletitle <n|id|name> (a double click on a title); tip <key|n|name> (the row's tooltip); tipclose; log. ")
		TEXT("Stage E1 1b: burden [where|state] (a click on the burden indicator, as the binder handles one, then what is open; where: its place; state: what is open)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FString Verb = Args.Num() ? Args[0] : FString(TEXT("log"));
			const FString Rest = Args.Num() > 1 ? FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")) : FString();
			ReadNow();
			for (const EPersonalUICharacterPage P : {EPersonalUICharacterPage::Attributes, EPersonalUICharacterPage::Skills, EPersonalUICharacterPage::Titles, EPersonalUICharacterPage::Information})
			{
				if (Verb.Equals(PageName(P), ESearchCase::IgnoreCase))
				{
					const int32 Section = CharacterSection();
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
			const TSharedPtr<SPersonalUICharacterPage> Page = FrontPage();
			const FString V = Verb.ToLower();
			if (V == TEXT("log"))
			{
				Log(FString::Printf(TEXT("(console): %s"), *Describe()));
				if (Page)
				{
					Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
				}
				return;
			}
			if (V == TEXT("burden"))
			{
				// Stage E1 1b: the burden indicator. where: its place on screen; state: what is open now; else a click on it, handled
				// as the binder handles a click on it (OnElementActivated), then what is open.
				UACEClientSubsystem* C = Client();
				UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
				AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
				UACEUIGameplayBinder* Binder = PC ? PC->GetActionDeckBinder() : nullptr;
				FVector2D At;
				const bool bShown = FPersonalNewInterface::RetailElementCenter(Binder, TEXT("BurdenIndicator"), At);
				if (!Rest.Equals(TEXT("where"), ESearchCase::IgnoreCase) && !Rest.Equals(TEXT("state"), ESearchCase::IgnoreCase))
				{
					Log(FString::Printf(TEXT("(console): burden indicator clicked: %s"), FPersonalNewInterface::ClickRetailElement(Binder, TEXT("BurdenIndicator")) ? TEXT("yes") : TEXT("no such element")));
				}
				const bool bInfo = FPersonalNewInterface::IsRetailElementShown(Binder, TEXT("RootGameplay_FloatyPanel_Field"))
					&& FPersonalNewInterface::IsRetailElementShown(Binder, TEXT("CharacterInfoPanel_Field"));
				Log(FString::Printf(TEXT("(console): burden indicator %s; retail Character Information %s; new interface %s; main menu windows open: %d"),
					bShown ? *FString::Printf(TEXT("at %.0f,%.0f"), At.X, At.Y) : TEXT("not shown"), bInfo ? TEXT("open") : TEXT("not open"),
					FPersonalNewInterface::IsActive() ? TEXT("on") : TEXT("off"), PersonalUIMenu::OpenWindows().Num()));
				return;
			}
			if (V == TEXT("answer"))
			{
				Log(FString::Printf(TEXT("(console): answer %s: %s"), *Rest, AnswerQuestion(Rest) ? TEXT("given") : TEXT("no question is open")));
				return;
			}
			if (!Page)
			{
				Log(TEXT("(console): no Character page is open"));
				return;
			}
			if (V == TEXT("select"))
			{
				const FString Key = FindKey(*Page, Rest);
				if (Key.IsEmpty())
				{
					Log(FString::Printf(TEXT("(console): select '%s': no such row"), *Rest));
					return;
				}
				if (const TSharedPtr<SPersonalUICharacterRow> Row = Page->GetRow(Key))
				{
					Row->Click();
				}
				Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
			}
			else if (V == TEXT("raise"))
			{
				const int32 Times = Args.Num() > 1 && Args[1] == TEXT("10") ? 10 : 1;
				const FString Which = Args.Num() > 2 ? FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")) : FString();
				const FString Key = Which.IsEmpty() ? Page->GetSelectedKey() : FindKey(*Page, Which);
				if (!Which.IsEmpty() && !Key.IsEmpty())
				{
					if (const TSharedPtr<SPersonalUICharacterRow> Row = Page->GetRow(Key))
					{
						Row->Click();
					}
				}
				// The arrow itself, as a click on it does (it does nothing when not available).
				const TSharedPtr<SPersonalUIRaise> Arrow = Times == 10 ? Page->GetRaiseTen() : Page->GetRaiseOne();
				if (Arrow && Arrow->IsAvailable())
				{
					Arrow->Click();
				}
				else
				{
					Raise(Key, Times, TEXT("console, arrow not available"));
				}
			}
			else if (V == TEXT("train"))
			{
				const FString Key = Rest.IsEmpty() ? Page->GetSelectedKey() : FindKey(*Page, Rest);
				if (!Rest.IsEmpty() && !Key.IsEmpty())
				{
					if (const TSharedPtr<SPersonalUICharacterRow> Row = Page->GetRow(Key))
					{
						Row->Click();
					}
				}
				if (Page->GetTrain() && Page->GetTrain()->IsAvailable())
				{
					Page->GetTrain()->Click();
				}
				else
				{
					AskTrain(Key, TEXT("console, arrow not available"));
				}
			}
			else if (V == TEXT("title") || V == TEXT("doubletitle"))
			{
				const int32 Id = FindTitle(*Page, Rest);
				const int32 I = Page->GetTitleIds().IndexOfByKey(Id);
				if (!Page->GetTitleRows().IsValidIndex(I))
				{
					Log(FString::Printf(TEXT("(console): title '%s': no such title on this page"), *Rest));
					return;
				}
				Page->GetTitleRows()[I]->Click();
				if (V == TEXT("doubletitle"))
				{
					Page->GetTitleRows()[I]->Click();
				}
				Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
			}
			else if (V == TEXT("settitle"))
			{
				if (Page->GetSetButton() && Page->IsSetAvailable())
				{
					Page->GetSetButton()->Click();
				}
				else
				{
					Log(FString::Printf(TEXT("(console): Set as Display Title is not available (%s)"), *DescribePage(*Page)));
				}
			}
			else if (V == TEXT("tip"))
			{
				const FString Key = FindKey(*Page, Rest);
				const TSharedPtr<SPersonalUICharacterRow> Row = Page->GetRow(Key);
				Log(FString::Printf(TEXT("(console): tooltip of %s: %s"), *Key, Row && Page->ShowTipFor(Row) ? *Page->TipFor(Row).Replace(TEXT("\n"), TEXT(" | ")) : TEXT("none")));
			}
			else if (V == TEXT("tipclose"))
			{
				if (Page->GetTipAnchor() && Page->GetTipAnchor()->IsOpen())
				{
					Page->GetTipAnchor()->Close();
				}
			}
			else
			{
				Log(FString::Printf(TEXT("(console): unknown '%s'"), *Verb));
			}
		}));
}
}
