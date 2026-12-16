#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIDesktopSpace.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpellsPage.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Layout/WidgetPath.h"
#include "Mods/ACEActionDeckSubsystem.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Styling/SlateBrush.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SPanel.h"


namespace PersonalUISpellsExamineData
{
	/** Automation build B: the source of the Examine under way (ExamineSpell's), for the examine window's log line. */
	const TCHAR* Source = TEXT("the Spellbook's menu");
}
namespace PersonalUISpells
{
namespace
{
	/** Retail's spellbook remove (CM_Magic Event_RemoveSpell; the server answers with the event MagicRemoveSpell, 0x01A8). */
	constexpr uint32 RemoveSpellAction = 0x01A8u;

	struct FBrushEntry
	{
		TStrongObjectPtr<UTexture2D> Texture;
		FSlateBrush Brush;
	};

	/** The Self, Other, Harmful and Beneficial boxes, kept per character in UIHud.json ("Spellbook": "groups"). */
	uint8 KindFiltersKept()
	{
		const TSharedPtr<FJsonObject> Section = PersonalUIHud::CharacterSection(TEXT("Spellbook"));
		double Value = 0.0;
		return Section && Section->TryGetNumberField(TEXT("groups"), Value) ? uint8(int32(Value) & 0x0F) : uint8(0);
	}

	struct FSpellInfo
	{
		bool bFound = false;
		FString Name;
		int32 School = 0;
		int32 Level = 0;
		uint32 Order = 0;
		/** The groups (PersonalUISpellsModel::EKind bits). */
		uint8 Kinds = 0;
	};

	struct FState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		FPersonalUISpellsSnapshot Snapshot;
		bool bTestSnapshot = false;
		const FEnv* TestEnv = nullptr;
		TArray<TWeakPtr<SPersonalUISpellsPage>> Pages;
		TMap<FString, int32> Selected;
		double NextRead = 0.0;
		double DetailsAt = 0.0;
		TMap<int32, FPersonalUISpellDetails> Details;
		TMap<int32, FSpellInfo> SpellInfos;
		TArray<PersonalUISpellsModel::FComponentInfo> ComponentInfos;
		TArray<int32> TakeoverIds;
		TMap<FString, TSharedPtr<FBrushEntry>> Brushes;
		// The question.
		bool bQuestionOpen = false;
		TFunction<void(const FString&)> QuestionAnswer;
		// The drag.
		bool bDragging = false;
		int32 DragSpell = 0;
		FVector2D DragPoint = FVector2D::ZeroVector;
		/** The Action Deck slot the last double click or drop bound (the console's deck clear last). */
		int32 LastBoundSlot = INDEX_NONE;
		/** The console's keep back: each component's Keep before the console first changed it. */
		TMap<int32, int32> KeepBefore;
		/** Stage E2 1b: the session whose learned spells are taken, and a learned spell waiting for its window's list. */
		TWeakPtr<FACESession> BoundSession;
		FDelegateHandle LearnedHandle;
		TMap<FString, int32> Reveal;
		/** The spell the last retail add put on the spell bar, and its tab (the console's bar remove last). */
		int32 LastBarSpell = 0;
		int32 LastBarTab = INDEX_NONE;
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

	UACEActionDeckSubsystem* Deck()
	{
		UGameInstance* GI = GameInstance();
		return GI ? GI->GetSubsystem<UACEActionDeckSubsystem>() : nullptr;
	}

	void Log(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Spells %s"), *Line);
	}

	int32 SpellsSection()
	{
		return PersonalUIMenu::FindSection(TEXT("Spells"));
	}

	FString SpellName(int32 SpellId)
	{
		const FPersonalUISpell* Spell = State().Snapshot.FindSpell(SpellId);
		return Spell ? Spell->Name : FString::Printf(TEXT("spell %d"), SpellId);
	}

	// --- The world: the client, or the tests' ----------------------------------------------------------------------------

	/** The client's world (the live functions). */
	const FEnv& LiveEnv()
	{
		static FEnv E;
		static bool bMade = false;
		if (bMade)
		{
			return E;
		}
		bMade = true;
		// The Shortcut Bars (2026-11-29) in place of the Action Deck: the deck's slot numbers (its data rows 2, 1, 0, then 3) are the bars'
		// places of the page shown (rows 1, 2, 3, then 4, from the bottom); a row not shown has no room.
		auto PlaceOf = [](int32 Index)
		{
			const int32 DataRow = Index / PersonalUIShortcuts::Columns;
			const int32 Row = DataRow == 2 ? 0 : DataRow == 1 ? 1 : DataRow == 0 ? 2 : 3;
			return PersonalUIShortcuts::PlaceOf(Row, Index % PersonalUIShortcuts::Columns);
		};
		E.DeckOn = [] { return FPersonalNewInterface::IsActive(); };
		E.DeckFourthRow = [] { return PersonalUIShortcutBars::Rows() >= 4; };
		E.DeckSlotEmpty = [PlaceOf](int32 Index)
		{
			const int32 Place = PlaceOf(Index);
			return Index >= 0 && Index < PersonalUIShortcuts::Places && PersonalUIShortcuts::RowOf(Place) < PersonalUIShortcutBars::Rows()
				&& PersonalUIShortcutBars::Book().Shown(Place).IsEmpty();
		};
		E.DeckBind = [PlaceOf](int32 Index, int32 SpellId) { return PersonalUIShortcutBars::BindSpell(PlaceOf(Index), SpellId, TEXT("Spellbook double click")); };
		// Stage G: the notice at the top of the screen, and the examine window for a spell.
		E.Notice = [](const FString& Text) { PersonalUIHud::TakeNotice(Text); };
		// Automation build B: the examine window logs the source the Examine came from (ExamineSpell's), not the Spellbook's menu always.
		E.Examine = [](int32 SpellId) { return PersonalUIExamine::OpenSpell(SpellId, PersonalUISpellsExamineData::Source); };
		E.DeckDrop = [](FVector2D At, int32 SpellId, int32& OutSlot)
		{
			OutSlot = INDEX_NONE;
			int32 Place = INDEX_NONE;
			if (!PersonalUIShortcutBars::DropSpell(At, SpellId, Place))
			{
				return false;
			}
			if (Place != INDEX_NONE)
			{
				// Back to the deck's numbering for the log's words.
				const int32 Row = PersonalUIShortcuts::RowOf(Place);
				const int32 DataRow = Row == 0 ? 2 : Row == 1 ? 1 : Row == 2 ? 0 : 3;
				OutSlot = DataRow * PersonalUIShortcuts::Columns + PersonalUIShortcuts::ColumnOf(Place);
			}
			return true;
		};
		E.RetailDrop = [](FVector2D At, int32 SpellId)
		{
			UACEClientSubsystem* C = Client();
			UACEUIGameplayBinder* B = Binder();
			if (!C || !B)
			{
				return FString();
			}
			TArray<TArray<int32>> Before;
			for (int32 Bar = 0; Bar < 8; ++Bar)
			{
				Before.Add(C->GetSpellBar(Bar));
			}
			FPersonalNewInterface::DropSpellOnRetail(B, SpellId, At);
			for (int32 Bar = 0; Bar < 8; ++Bar)
			{
				const TArray<int32> Now = C->GetSpellBar(Bar);
				if (Now != Before[Bar])
				{
					return FString::Printf(TEXT("the spell bar (tab %d, position %d)"), Bar + 1, Now.IndexOfByKey(SpellId) + 1);
				}
			}
			return FString();
		};
		E.RetailBarAdd = [](int32 SpellId)
		{
			UACEClientSubsystem* C = Client();
			UACEUIGameplayBinder* B = Binder();
			if (!C || !B)
			{
				return FString();
			}
			const int32 Tab = C->GetActiveSpellBar();
			const TArray<int32> Before = C->GetSpellBar(Tab);
			FPersonalNewInterface::AddSpellToRetailBar(B, SpellId);
			const TArray<int32> After = C->GetSpellBar(Tab);
			if (After == Before)
			{
				return FString();
			}
			State().LastBarSpell = SpellId;
			State().LastBarTab = Tab;
			return FString::Printf(TEXT("the spell bar's open tab %d, position %d"), Tab + 1, After.IndexOfByKey(SpellId) + 1);
		};
		E.OverNewWindow = [](FVector2D At)
		{
			if (!FSlateApplication::IsInitialized())
			{
				return false;
			}
			TArray<TSharedRef<SWindow>> Windows = FSlateApplication::Get().GetInteractiveTopLevelWindows();
			const FWidgetPath Path = FSlateApplication::Get().LocateWindowUnderMouse(At, Windows, true);
			for (int32 I = 0; I < Path.Widgets.Num(); ++I)
			{
				if (Path.Widgets[I].Widget->GetTag() == SPersonalUIFrameWindow::WindowTag)
				{
					return true;
				}
			}
			return false;
		};
		E.Chat = [](const FString& Text)
		{
			// A local line in the chat log, as the Backpack page's lines; nothing is sent.
			if (UACEClientSubsystem* C = Client())
			{
				C->ReceiveChatMessage(Text, FString(), ACEChatMessageType::System);
			}
		};
		E.SendFilters = [](uint32 Filters)
		{
			UACEClientSubsystem* C = Client();
			if (const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr)
			{
				// As retail's ToggleSpellbookFilter: the server keeps them (game action 0x0286); retail's spellbook follows.
				Session->SendSpellbookFilters(Filters);
			}
			FPersonalNewInterface::SyncRetailSpellbookFilters(Binder(), Filters);
		};
		E.SendRemove = [](int32 SpellId)
		{
			UACEClientSubsystem* C = Client();
			if (const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr)
			{
				Session->SendGameActionU32(RemoveSpellAction, uint32(SpellId));
			}
		};
		E.SendKeep = [](int32 Wcid, int32 Amount)
		{
			UACEClientSubsystem* C = Client();
			if (const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr)
			{
				FPersonalNewInterface::SendDesiredComponent(*Session, Wcid, Amount);
			}
		};
		E.Ask = [](const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
		{
			UGameInstance* GI = GameInstance();
			APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
			return PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, OnAnswer);
		};
		E.Details = [](int32 SpellId)
		{
			FString Exam, Desc;
			if (UACEDatSubsystem* D = Dat())
			{
				D->TryGetSpellExamination(uint32(SpellId), Exam);
				D->TryGetSpellDescription(uint32(SpellId), Desc);
			}
			return PersonalUISpellsModel::ParseExamination(Exam, Desc);
		};
		return E;
	}

	const FEnv& Env()
	{
		const FState& S = State();
		return S.TestEnv ? *S.TestEnv : LiveEnv();
	}

	void FeedPages()
	{
		FState& S = State();
		S.Pages.RemoveAll([](const TWeakPtr<SPersonalUISpellsPage>& P) { return !P.IsValid(); });
		for (const TWeakPtr<SPersonalUISpellsPage>& Weak : S.Pages)
		{
			const TSharedPtr<SPersonalUISpellsPage> Page = Weak.Pin();
			if (Page && !(Page->GetShown() == S.Snapshot))
			{
				Page->Show(S.Snapshot);
			}
		}
	}

	bool ReadClient(FPersonalUISpellsSnapshot& Out)
	{
		FState& S = State();
		UACEClientSubsystem* C = Client();
		if (!C || C->GetSessionState() != EACESessionState::InWorld)
		{
			return false;
		}
		const TSharedPtr<FACESession> Session = C->GetSession();
		PersonalUISpellsModel::FSource Source;
		Source.Known = C->GetKnownSpells();
		Source.Filters = Session ? Session->GetSpellbookFilters() : 0x3FFFu;
		Source.KindFilters = KindFiltersKept();
		UACEDatSubsystem* D = Dat();
		if (D && D->IsDatReady())
		{
			TWeakObjectPtr<UACEDatSubsystem> W(D);
			Source.SpellInfo = [W](int32 Id, FString& Name, int32& School, int32& Level, uint32& Order)
			{
				// The DAT's spell table, kept per spell (it does not change while the client runs).
				FSpellInfo* Info = State().SpellInfos.Find(Id);
				if (!Info && W.IsValid())
				{
					FSpellInfo Fresh;
					uint32 Icon = 0, Sch = 0, Lev = 0;
					Fresh.bFound = W->TryGetSpellInfo(uint32(Id), Fresh.Name, Icon);
					W->TryGetSpellSchoolAndLevel(uint32(Id), Sch, Lev);
					W->TryGetSpellDisplayOrder(uint32(Id), Fresh.Order);
					// The groups, from the table's flags, target type and duration.
					uint32 Power = 0, Category = 0, Flags = 0, TargetFlags = 0, TargetType = 0;
					double Duration = 0.0;
					uint32 PluginSchool = 0;
					W->TryGetPluginSpellInfo(uint32(Id), PluginSchool, Power, Category, Flags, Duration);
					W->TryGetSpellTargeting(uint32(Id), TargetFlags, TargetType);
					Fresh.Kinds = PersonalUISpellsModel::KindsOf(Flags, TargetType, Duration, Sch);
					Fresh.School = int32(Sch);
					Fresh.Level = int32(Lev);
					Info = &State().SpellInfos.Add(Id, Fresh);
				}
				if (!Info)
				{
					return false;
				}
				Name = Info->Name;
				School = Info->School;
				Level = Info->Level;
				Order = Info->Order;
				return Info->bFound;
			};
			Source.SpellKinds = [](int32 Id)
			{
				// Filled by SpellInfo, which Read asks first.
				const FSpellInfo* Info = State().SpellInfos.Find(Id);
				return Info ? Info->Kinds : uint8(0);
			};
			if (S.ComponentInfos.Num() == 0)
			{
				for (const FACESpellComponentInfo& Info : D->GetSpellComponents())
				{
					PersonalUISpellsModel::FComponentInfo Each;
					Each.Wcid = int32(Info.Wcid);
					Each.Name = Info.Name;
					Each.Type = int32(Info.Type);
					Each.IconDid = int32(Info.IconDid);
					S.ComponentInfos.Add(Each);
				}
			}
			Source.Components = S.ComponentInfos;
		}
		// Held: every item of the component's weenie class in the main pack and every side pack (as retail's component panel).
		PersonalUISpellsModel::AddCarried(Source.Carried, C->GetPackItems(C->GetPlayerGuid()));
		for (const FACEWorldObject& Pack : C->GetPlayerPacks())
		{
			PersonalUISpellsModel::AddCarried(Source.Carried, C->GetPackItems(Pack.Guid));
		}
		Source.Desired = C->GetDesiredComponents();
		PersonalUISpellsModel::Read(Source, Out);
		return true;
	}

	const FSlateBrush* BrushFor(const FString& Key, TFunctionRef<UTexture2D*()> Make)
	{
		FState& S = State();
		if (const TSharedPtr<FBrushEntry>* Found = S.Brushes.Find(Key))
		{
			return (*Found)->Texture ? &(*Found)->Brush : nullptr;
		}
		const TSharedPtr<FBrushEntry> Entry = MakeShared<FBrushEntry>();
		if (UTexture2D* Texture = Make())
		{
			Entry->Texture.Reset(Texture);
			Entry->Brush.SetResourceObject(Texture);
			Entry->Brush.DrawAs = ESlateBrushDrawType::Image;
			Entry->Brush.Tiling = ESlateBrushTileType::NoTile;
			Entry->Brush.ImageSize = FVector2D(32.f, 32.f);
		}
		S.Brushes.Add(Key, Entry);
		return Entry->Texture ? &Entry->Brush : nullptr;
	}

	UACEUIResourceResolver* Resolver()
	{
		UACEClientSubsystem* C = Client();
		return C ? C->GetUIResourceResolver() : nullptr;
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
	FPersonalUISpellsSnapshot Fresh;
	if (!ReadClient(Fresh))
	{
		return false;
	}
	if (!(Fresh == S.Snapshot))
	{
		// The spellbook's changes, for the log (a spell learned or removed: the server's answer).
		if (S.Snapshot.bValid && Fresh.Spells.Num() != S.Snapshot.Spells.Num())
		{
			TArray<FString> Changes;
			for (const FPersonalUISpell& Spell : Fresh.Spells)
			{
				if (!S.Snapshot.FindSpell(Spell.Id) && Changes.Num() < 20)
				{
					Changes.Add(FString::Printf(TEXT("%d '%s' added"), Spell.Id, *Spell.Name));
				}
			}
			for (const FPersonalUISpell& Spell : S.Snapshot.Spells)
			{
				if (!Fresh.FindSpell(Spell.Id) && Changes.Num() < 20)
				{
					Changes.Add(FString::Printf(TEXT("%d '%s' removed"), Spell.Id, *Spell.Name));
				}
			}
			Log(FString::Printf(TEXT("spellbook: %d to %d spells (%s)"), S.Snapshot.Spells.Num(), Fresh.Spells.Num(), *FString::Join(Changes, TEXT("; "))));
		}
		S.Snapshot = MoveTemp(Fresh);
		S.Details.Reset();
		FeedPages();
	}
	return true;
}

namespace
{
	/** Stage E2 1b: the session's learned spells come to OnSpellLearned (after the client's own handlers: retail's page opens first). */
	void BindSession()
	{
		FState& S = State();
		UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Now = C ? C->GetSession() : nullptr;
		const TSharedPtr<FACESession> Was = S.BoundSession.Pin();
		if (Now == Was)
		{
			return;
		}
		if (Was && S.LearnedHandle.IsValid())
		{
			Was->OnSpellLearned.Remove(S.LearnedHandle);
		}
		S.LearnedHandle.Reset();
		S.BoundSession = Now;
		if (Now)
		{
			S.LearnedHandle = Now->OnSpellLearned.AddLambda([](int32 SpellId) { OnSpellLearned(SpellId, TEXT("server")); });
		}
	}
}

void Tick(float DeltaTime)
{
	FState& S = State();
	if (!S.TestEnv)
	{
		BindSession();
	}
	S.Pages.RemoveAll([](const TWeakPtr<SPersonalUISpellsPage>& P) { return !P.IsValid(); });
	ForgetClosedWindows();
	const double Now = FPlatformTime::Seconds();
	if (S.Pages.Num() == 0 || S.bTestSnapshot || Now < S.NextRead)
	{
		return;
	}
	// A few times a second while a page is open, as the Character pages; the description lines (they follow a focus carried)
	// every two seconds.
	S.NextRead = Now + 0.2;
	if (Now >= S.DetailsAt)
	{
		S.DetailsAt = Now + 2.0;
		S.Details.Reset();
	}
	ReadNow();
	FeedPages();
}

TSharedRef<SPersonalUISpellsPage> MakePage(const FString& WindowId, EPersonalUISpellsPage Page)
{
	FState& S = State();
	if (S.Pages.Num() == 0)
	{
		ReadNow();
	}
	TSharedRef<SPersonalUISpellsPage> NewPage = SNew(SPersonalUISpellsPage).WindowId(WindowId).Page(Page);
	S.Pages.Add(NewPage);
	return NewPage;
}

TArray<TSharedRef<SPersonalUISpellsPage>> Pages()
{
	TArray<TSharedRef<SPersonalUISpellsPage>> Out;
	for (const TWeakPtr<SPersonalUISpellsPage>& Weak : State().Pages)
	{
		if (const TSharedPtr<SPersonalUISpellsPage> P = Weak.Pin())
		{
			Out.Add(P.ToSharedRef());
		}
	}
	return Out;
}

const FPersonalUISpellsSnapshot& Current()
{
	return State().Snapshot;
}

int32 SelectedSpell(const FString& WindowId)
{
	return State().Selected.FindRef(WindowId);
}

void SetSelectedSpell(const FString& WindowId, int32 SpellId)
{
	State().Selected.Add(WindowId, SpellId);
}

void ForgetClosedWindows()
{
	FState& S = State();
	for (auto It = S.Selected.CreateIterator(); It; ++It)
	{
		if (!PersonalUIMenu::IsOpen(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

FPersonalUISpellDetails Details(int32 SpellId)
{
	FState& S = State();
	if (SpellId == 0)
	{
		return FPersonalUISpellDetails();
	}
	if (const FPersonalUISpellDetails* Found = S.Details.Find(SpellId))
	{
		return *Found;
	}
	const FPersonalUISpellDetails D = Env().Details ? Env().Details(SpellId) : FPersonalUISpellDetails();
	S.Details.Add(SpellId, D);
	return D;
}

// --- Actions -----------------------------------------------------------------------------------------------------------------

namespace
{
	void SetFilters(uint32 Filters, const FString& What, const TCHAR* Source)
	{
		FState& S = State();
		const uint32 Before = S.Snapshot.Filters;
		if (Filters == Before)
		{
			return;
		}
		Log(FString::Printf(TEXT("filter %s (%s): 0x%04X to 0x%04X, sent to the server"), *What, Source, Before, Filters));
		if (Env().SendFilters)
		{
			Env().SendFilters(Filters);
		}
		// The pages follow at once (the server keeps the value; the client's copy is set as it is sent).
		S.Snapshot.Filters = Filters;
		FeedPages();
	}
}

void SetSchool(int32 School, bool bOn, const TCHAR* Source)
{
	SetFilters(PersonalUISpellsModel::WithSchool(State().Snapshot.Filters, School, bOn),
		FString::Printf(TEXT("%s %s"), *PersonalUISpellsModel::SchoolLabel(School), bOn ? TEXT("on") : TEXT("off")), Source);
}

void SetKind(uint8 Kind, bool bOn, const TCHAR* Source)
{
	FState& S = State();
	const uint8 Before = S.Snapshot.KindFilters;
	const uint8 After = bOn ? uint8(Before | Kind) : uint8(Before & ~Kind);
	if (After == Before)
	{
		return;
	}
	TSharedPtr<FJsonObject> Section = PersonalUIHud::CharacterSection(TEXT("Spellbook"));
	Section = Section ? Section : MakeShared<FJsonObject>();
	Section->SetNumberField(TEXT("groups"), After);
	PersonalUIHud::SetCharacterSection(TEXT("Spellbook"), Section);
	Log(FString::Printf(TEXT("filter %s %s (%s): groups 0x%X to 0x%X, kept for the character"), *PersonalUISpellsModel::KindLabel(Kind), bOn ? TEXT("on") : TEXT("off"), Source, Before, After));
	S.Snapshot.KindFilters = After;
	FeedPages();
}

void SetLevel(int32 Level, bool bOn, const TCHAR* Source)
{
	SetFilters(PersonalUISpellsModel::WithLevel(State().Snapshot.Filters, Level, bOn), FString::Printf(TEXT("level %d %s"), Level, bOn ? TEXT("on") : TEXT("off")), Source);
}

int32 AddToDeck(int32 SpellId, const TCHAR* Source)
{
	const FEnv& E = Env();
	const FString Name = SpellName(SpellId);
	if (!E.DeckOn || !E.DeckOn())
	{
		// Stage E2 1b (gvbz, 2026-11-27): the Action Deck is the new interface's action bar; turned off, the retail bars are used as
		// they are: retail's spellbook double click (the spell bar's open tab; a spell already there stays where it is). No chat line.
		const FString Where = E.RetailBarAdd ? E.RetailBarAdd(SpellId) : FString();
		Log(FString::Printf(TEXT("add %s (%d) (%s): the Action Deck is off, retail's double click: %s"), *Name, SpellId, Source,
			Where.IsEmpty() ? TEXT("already on the spell bar's open tab, nothing (as retail)") : *Where));
		return INDEX_NONE;
	}
	const bool bFourth = E.DeckFourthRow && E.DeckFourthRow();
	const int32 Slot = PersonalUISpellsModel::FirstEmptySlot(bFourth, [&E](int32 Index) { return E.DeckSlotEmpty && E.DeckSlotEmpty(Index); });
	if (Slot == INDEX_NONE)
	{
		// Stage G (gvbz, 2026-11-30): with no empty slot on the page shown, a notice (it was a chat line, 2026-11-27).
		Log(FString::Printf(TEXT("add %s to the Shortcut Menu (%s): no empty slot on the page shown, nothing added"), *Name, Source));
		if (E.Notice)
		{
			E.Notice(PageFullNotice);
		}
		return INDEX_NONE;
	}
	const bool bBound = E.DeckBind && E.DeckBind(Slot, SpellId);
	State().LastBoundSlot = bBound ? Slot : State().LastBoundSlot;
	Log(FString::Printf(TEXT("add %s (%d) to the Shortcut Menu (%s): %s %s"), *Name, SpellId, Source, *PersonalUISpellsModel::DeckSlotWords(Slot, bFourth),
		bBound ? TEXT("bound") : TEXT("refused by the deck")));
	return bBound ? Slot : INDEX_NONE;
}

TArray<FString> MenuRowTexts()
{
	// Automation build 3 second changes (gvbz, 2026-12-05): Examine first (it opens the spell's examine window).
	return {TEXT("Examine"), TEXT("Add to Shortcut Menu"), TEXT("Remove from Spellbook")};
}

const TCHAR* ExamineSource()
{
	return PersonalUISpellsExamineData::Source;
}

bool ExamineSpell(int32 SpellId, const TCHAR* Source)
{
	const FEnv& E = Env();
	TGuardValue<const TCHAR*> Guard(PersonalUISpellsExamineData::Source, Source ? Source : TEXT("unknown"));
	const bool bShown = E.Examine && E.Examine(SpellId);
	Log(FString::Printf(TEXT("examine %s (%d) (%s): %s"), *SpellName(SpellId), SpellId, Source, bShown ? TEXT("shown") : TEXT("not shown")));
	return bShown;
}

FString DropSpell(int32 SpellId, FVector2D Absolute, const TCHAR* Source)
{
	const FEnv& E = Env();
	const FString Name = SpellName(SpellId);
	// As retail's spell drag ends: the Action Deck first, then the retail spell bar; on a window of the new interface, nothing.
	int32 Slot = INDEX_NONE;
	if (E.DeckDrop && E.DeckDrop(Absolute, SpellId, Slot))
	{
		const bool bFourth = E.DeckFourthRow && E.DeckFourthRow();
		const FString Where = Slot != INDEX_NONE ? TEXT("the Shortcut Menu, ") + PersonalUISpellsModel::DeckSlotWords(Slot, bFourth) : FString(TEXT("the Shortcut Menu (not bound)"));
		State().LastBoundSlot = Slot != INDEX_NONE ? Slot : State().LastBoundSlot;
		Log(FString::Printf(TEXT("drop %s (%d) at %.0f,%.0f (%s): %s"), *Name, SpellId, Absolute.X, Absolute.Y, Source, *Where));
		return Where;
	}
	if (E.OverNewWindow && E.OverNewWindow(Absolute))
	{
		Log(FString::Printf(TEXT("drop %s at %.0f,%.0f (%s): on a window of the new interface, nothing"), *Name, Absolute.X, Absolute.Y, Source));
		return FString();
	}
	const FString Where = E.RetailDrop ? E.RetailDrop(Absolute, SpellId) : FString();
	Log(FString::Printf(TEXT("drop %s (%d) at %.0f,%.0f (%s): %s"), *Name, SpellId, Absolute.X, Absolute.Y, Source, Where.IsEmpty() ? TEXT("nothing takes it") : *Where));
	return Where;
}

void OnSpellLearned(int32 SpellId, const TCHAR* Source)
{
	if (!FPersonalNewInterface::IsActive())
	{
		return;
	}
	ReadNow();
	FState& S = State();
	const FPersonalUISpell* Spell = S.Snapshot.FindSpell(SpellId);
	// As retail's HandleSpellLearned (gmSpellbookUI::RecvNotice_SpellAdded): only a spell the filters admit, with a school and a
	// level, is revealed; learning never changes the filters. Any other: nothing opens and nothing is selected.
	if (!Spell || Spell->School < 1 || Spell->School > 5 || Spell->Level < 1 || Spell->Level > 8
		|| !PersonalUISpellsModel::IsSchoolOn(S.Snapshot.Filters, Spell->School) || !PersonalUISpellsModel::IsLevelOn(S.Snapshot.Filters, Spell->Level))
	{
		Log(FString::Printf(TEXT("learned %d '%s' (%s): the filters hide it, nothing opens (as retail)"), SpellId, Spell ? *Spell->Name : TEXT("?"), Source));
		return;
	}
	// The Spellbook page shows: a window on it comes to the front; else a window on the section shows Spellbook; else the section
	// opens on Spellbook (retail's page opens on its Spellbook tab).
	const int32 Section = SpellsSection();
	const int32 Page = int32(EPersonalUISpellsPage::Spellbook);
	FString Id = PersonalUIMenu::FindShowing(Section, Page);
	if (Id.IsEmpty())
	{
		for (const FString& Each : PersonalUIMenu::OpenWindows())
		{
			if (PersonalUIMenu::SectionOf(Each) == Section)
			{
				Id = Each;
				PersonalUIMenu::Show(Id, Section, Page, TEXT("spell learned"));
				break;
			}
		}
	}
	if (Id.IsEmpty())
	{
		PersonalUIMenu::SectionKey(Section, Page, TEXT("spell learned"));
		Id = PersonalUIMenu::FindShowing(Section, Page);
	}
	if (Id.IsEmpty())
	{
		Log(FString::Printf(TEXT("learned %d '%s' (%s): no window could show Spellbook"), SpellId, *Spell->Name, Source));
		return;
	}
	PersonalUIWindows::Raise(Id);
	const FString Name = Spell->Name;
	SetSelectedSpell(Id, SpellId);
	S.Reveal.Add(Id, SpellId);
	FeedPages();
	// The window's box shows the spell now (the page took this snapshot before the spell was selected).
	for (const TSharedRef<SPersonalUISpellsPage>& P : Pages())
	{
		if (P->GetWindowId() == Id)
		{
			P->SyncSelection();
		}
	}
	Log(FString::Printf(TEXT("learned %d '%s' (%s): selected on Spellbook in '%s'"), SpellId, *Name, Source, *Id));
}

int32 TakeReveal(const FString& WindowId)
{
	int32 Spell = 0;
	State().Reveal.RemoveAndCopyValue(WindowId, Spell);
	return Spell;
}

FPersonalUIConfirmForm RemoveForm(const FString& SpellName)
{
	// The decision's question (gvbz, 2026-11-27): a title with the action, Cancel first, then the action (ConfirmWindow card).
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("SpellsRemoveSpell");
	Form.Title = TEXT("Remove Spell");
	Form.Text = FString::Printf(TEXT("Remove <Name>%s</> from the Spellbook?"), *SpellName);
	Form.Buttons = {TEXT("Cancel"), TEXT("Remove")};
	Form.Cancel = TEXT("Cancel");
	return Form;
}

bool AskRemove(int32 SpellId, const TCHAR* Source)
{
	FState& S = State();
	const FPersonalUISpell* Spell = S.Snapshot.FindSpell(SpellId);
	if (!Spell || S.bQuestionOpen)
	{
		Log(FString::Printf(TEXT("remove %d (%s): not available (%s)"), SpellId, Source, !Spell ? TEXT("not in the spellbook") : TEXT("a question is open")));
		return false;
	}
	const FString Name = Spell->Name;
	const FPersonalUIConfirmForm Form = RemoveForm(Name);
	auto OnAnswer = [SpellId, Name](const FString& Button)
	{
		FState& St = State();
		St.bQuestionOpen = false;
		St.QuestionAnswer = nullptr;
		if (Button != TEXT("Remove"))
		{
			Log(FString::Printf(TEXT("remove %s: %s, nothing sent"), *Name, *Button));
			return;
		}
		Log(FString::Printf(TEXT("remove %s: Remove, game action 0x%04X with spell %d (retail's spellbook remove)"), *Name, RemoveSpellAction, SpellId));
		if (Env().SendRemove)
		{
			Env().SendRemove(SpellId);
		}
	};
	S.bQuestionOpen = true;
	S.QuestionAnswer = OnAnswer;
	const bool bAsked = Env().Ask && Env().Ask(Form, OnAnswer);
	if (!bAsked)
	{
		S.bQuestionOpen = false;
		S.QuestionAnswer = nullptr;
		Log(FString::Printf(TEXT("remove %s (%s): the question cannot be shown"), *Name, Source));
		return false;
	}
	Log(FString::Printf(TEXT("remove %s (%s): asked 'Remove %s from the Spellbook?'"), *Name, Source, *Name));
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
				Q->Answer(Answer.Equals(TEXT("remove"), ESearchCase::IgnoreCase) ? TEXT("Remove") : TEXT("Cancel"));
			}
			return true;
		}
	}
	const TFunction<void(const FString&)> Do = S.QuestionAnswer;
	if (Do)
	{
		Do(Answer.Equals(TEXT("remove"), ESearchCase::IgnoreCase) ? FString(TEXT("Remove")) : FString(TEXT("Cancel")));
	}
	return true;
}

bool CommitKeep(int32 Wcid, const FString& Text, const TCHAR* Source)
{
	FState& S = State();
	FPersonalUIComponent* C = S.Snapshot.Components.FindByPredicate([Wcid](const FPersonalUIComponent& Each) { return Each.Wcid == Wcid; });
	if (!C)
	{
		Log(FString::Printf(TEXT("keep %d (%s): no such component"), Wcid, Source));
		return false;
	}
	const PersonalUISpellsModel::FKeep Plan = PersonalUISpellsModel::PlanKeep(Text, C->Keep, PersonalUISpellsModel::KeepLimit(C->Type));
	if (!Plan.bSend)
	{
		Log(FString::Printf(TEXT("keep %s (%s): '%s' is %d, unchanged, nothing sent"), *C->Name, Source, *Text, Plan.Amount));
		return false;
	}
	Log(FString::Printf(TEXT("keep %s (%s): '%s', SetDesiredComponentLevel %d to %d (was %d)"), *C->Name, Source, *Text, Wcid, Plan.Amount, C->Keep));
	if (Env().SendKeep)
	{
		Env().SendKeep(Wcid, Plan.Amount);
	}
	// The client's own table changes as it is sent (FPersonalNewInterface::SendDesiredComponent); the pages follow at once.
	C->Keep = Plan.Amount;
	FeedPages();
	return true;
}

// --- The drag ----------------------------------------------------------------------------------------------------------------

void BeginDrag(int32 SpellId, FVector2D Absolute)
{
	FState& S = State();
	S.bDragging = SpellId != 0;
	S.DragSpell = SpellId;
	S.DragPoint = Absolute;
	Log(FString::Printf(TEXT("drag %s (%d) begun at %.0f,%.0f"), *SpellName(SpellId), SpellId, Absolute.X, Absolute.Y));
}

bool IsDragging()
{
	return State().bDragging;
}

int32 DraggedSpell()
{
	return State().bDragging ? State().DragSpell : 0;
}

void DragTo(FVector2D Absolute)
{
	State().DragPoint = Absolute;
}

void DropAt(FVector2D Absolute)
{
	FState& S = State();
	if (!S.bDragging)
	{
		return;
	}
	const int32 Spell = S.DragSpell;
	CancelDrag();
	DropSpell(Spell, Absolute, TEXT("drag"));
}

void CancelDrag()
{
	FState& S = State();
	S.bDragging = false;
	S.DragSpell = 0;
}

namespace
{
	/** The dragged spell's icon (32 css px) centered on the pointer, over everything; it takes no press. */
	class SPersonalUISpellDragFloat : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUISpellDragFloat) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_END_ARGS()

		SPersonalUISpellDragFloat() : Children(this) {}
		void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
			const int32 Spell = DraggedSpell();
			const int32 Step = PersonalUIScale::Step();
			if (Spell != ShownSpell || Step != ShownStep)
			{
				ShownSpell = Spell;
				ShownStep = Step;
				Children.Empty();
				Ghost.Reset();
				if (Spell != 0)
				{
					const int32 Size = PersonalUISizes::CssPx(32.f, Step);
					Ghost = SNew(SBox).WidthOverride(PersonalUIScale::Units(Size)).HeightOverride(PersonalUIScale::Units(Size)).Visibility(EVisibility::HitTestInvisible)
						[
							SNew(SImage).Image(SpellIcon(Spell))
						];
					Children.Add(Ghost.ToSharedRef());
				}
				Invalidate(EInvalidateWidgetReason::ChildOrder);
			}
			if (Ghost)
			{
				Invalidate(EInvalidateWidgetReason::Layout);
			}
		}

		virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override
		{
			if (!Ghost)
			{
				return;
			}
			// The point is on the desktop; arranging runs in the window's space while painting.
			const FVector2D Local = PersonalUIDesktopSpace::ToLocal(*this, AllottedGeometry, State().DragPoint);
			const FVector2D Size = Ghost->GetDesiredSize();
			ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Ghost.ToSharedRef(), FVector2D(FMath::RoundToFloat(Local.X - Size.X / 2.f), FMath::RoundToFloat(Local.Y - Size.Y / 2.f)), Size));
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual FChildren* GetChildren() override { return &Children; }

	private:
		TSlotlessChildren<SWidget> Children;
		TSharedPtr<SWidget> Ghost;
		int32 ShownSpell = 0;
		int32 ShownStep = 0;
	};
}

TSharedRef<SWidget> MakeDragFloat()
{
	return SNew(SPersonalUIScaler)[SNew(SPersonalUISpellDragFloat)];
}

// --- Icons -------------------------------------------------------------------------------------------------------------------

const FSlateBrush* SpellIcon(int32 SpellId)
{
	if (SpellId == 0)
	{
		return nullptr;
	}
	if (State().TestEnv)
	{
		return Env().Icon ? Env().Icon(SpellId) : nullptr;
	}
	UACEUIResourceResolver* R = Resolver();
	if (!R)
	{
		return nullptr;
	}
	// As retail's spellbook rows (SetSpellIcon): the client's composite spell icon.
	return BrushFor(FString::Printf(TEXT("s%d"), SpellId), [R, SpellId] { return R->ResolveSpellIcon(uint32(SpellId)); });
}

const FSlateBrush* ComponentIcon(int32 IconDid)
{
	if (IconDid == 0)
	{
		return nullptr;
	}
	if (State().TestEnv)
	{
		return Env().Icon ? Env().Icon(-IconDid) : nullptr;
	}
	UACEUIResourceResolver* R = Resolver();
	return R ? BrushFor(FString::Printf(TEXT("d%d"), IconDid), [R, IconDid] { return R->ResolveIconTexture(uint32(IconDid)); }) : nullptr;
}

const FSlateBrush* ComponentGround()
{
	if (State().TestEnv)
	{
		return Env().Icon ? Env().Icon(0) : nullptr;
	}
	UACEUIResourceResolver* R = Resolver();
	// As the Backpack draws a component: the ground for its item type.
	return R ? BrushFor(TEXT("u_components"), [R] { return R->ResolveItemBackground(uint32(ACEItemType::SpellComponents), 0); }) : nullptr;
}

// --- The takeover ------------------------------------------------------------------------------------------------------------

int32 PageForRetailTab(const FString& Tab)
{
	if (Tab == TEXT("SpellbookPage"))
	{
		return int32(EPersonalUISpellsPage::Spellbook);
	}
	if (Tab == TEXT("SpellComponentPage"))
	{
		return int32(EPersonalUISpellsPage::Components);
	}
	return INDEX_NONE;
}

void RegisterTakeover()
{
	UnregisterTakeover();
	// Retail's spell panel (its Spellbook and Components tabs): whatever opens it opens the new page instead. With a tab (the
	// Spellbook and Components keys), that page; without (the toolbar's button, a spell learned), a window on the section comes to
	// the front, else the section opens on its key page (Spellbook), as the Spells key does.
	FPersonalNewInterface::FPageTakeover Takeover;
	Takeover.Page = TEXT("SpellManagementPanel_Field");
	Takeover.Open = [](const FString& Tab)
	{
		const int32 Section = SpellsSection();
		const int32 Page = PageForRetailTab(Tab);
		if (Page == INDEX_NONE)
		{
			for (const FString& Id : PersonalUIMenu::OpenWindows())
			{
				if (PersonalUIMenu::SectionOf(Id) == Section)
				{
					PersonalUIWindows::Raise(Id);
					Log(FString::Printf(TEXT("retail spell panel: '%s' comes to the front"), *Id));
					return;
				}
			}
		}
		const FString Showing = PersonalUIMenu::FindShowing(Section, Page);
		if (!Showing.IsEmpty())
		{
			PersonalUIWindows::Raise(Showing);
		}
		else
		{
			PersonalUIMenu::SectionKey(Section, Page, TEXT("retail spell panel"));
		}
		Log(FString::Printf(TEXT("retail spell panel (tab '%s'): the new page shows in '%s'"), *Tab, *PersonalUIMenu::FrontWindow()));
	};
	Takeover.IsOpen = [](const FString& Tab)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		const int32 Page = PageForRetailTab(Tab);
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == SpellsSection() && (Page == INDEX_NONE || PersonalUIMenu::PageOf(Front) == Page);
	};
	Takeover.Close = []
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		if (!Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == SpellsSection())
		{
			PersonalUIMenu::Close(Front, TEXT("retail spell panel"));
		}
	};
	State().TakeoverIds.Add(FPersonalNewInterface::RegisterPage(MoveTemp(Takeover)));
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
	const FPersonalUISpellsSnapshot& S = State().Snapshot;
	if (!S.bValid)
	{
		return TEXT("no character");
	}
	TArray<FString> Schools, Levels;
	for (const int32 School : PersonalUISpellsModel::SchoolsInPageOrder())
	{
		if (PersonalUISpellsModel::IsSchoolOn(S.Filters, School))
		{
			Schools.Add(PersonalUISpellsModel::SchoolLabel(School));
		}
	}
	for (int32 Level = 1; Level <= 8; ++Level)
	{
		if (PersonalUISpellsModel::IsLevelOn(S.Filters, Level))
		{
			Levels.Add(FString::FromInt(Level));
		}
	}
	int32 Carried = 0, Kept = 0;
	for (const FPersonalUIComponent& C : S.Components)
	{
		Carried += C.Held > 0 ? 1 : 0;
		Kept += C.Keep > 0 ? 1 : 0;
	}
	return FString::Printf(TEXT("%d spells known, %d shown; filters 0x%04X (schools [%s], levels [%s]); %d components (%d carried, %d with Keep)"),
		S.Spells.Num(), PersonalUISpellsModel::Shown(S).Num(), S.Filters, *FString::Join(Schools, TEXT(", ")), *FString::Join(Levels, TEXT(", ")),
		S.Components.Num(), Carried, Kept);
}

void SetEnvForTests(const FEnv* InEnv)
{
	FState& S = State();
	S.TestEnv = InEnv;
	S.Details.Reset();
	S.bQuestionOpen = false;
	S.QuestionAnswer = nullptr;
	CancelDrag();
}

void SetSnapshotForTests(const FPersonalUISpellsSnapshot* Snapshot)
{
	FState& S = State();
	S.bTestSnapshot = Snapshot != nullptr;
	S.Snapshot = Snapshot ? *Snapshot : FPersonalUISpellsSnapshot();
	S.Details.Reset();
	FeedPages();
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Console

namespace PersonalUISpells
{
namespace
{
	/** The page in the front main menu window on Spells, else the first open page. */
	TSharedPtr<SPersonalUISpellsPage> FrontPage()
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		TSharedPtr<SPersonalUISpellsPage> First;
		for (const TSharedRef<SPersonalUISpellsPage>& P : Pages())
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

	/** A spell of the list by number (1 is the first shown), by id (a larger number) or by name. */
	int32 FindSpell(const SPersonalUISpellsPage& Page, const FString& Word)
	{
		const TArray<int32>& Ids = Page.GetShownIds();
		if (Word.IsNumeric())
		{
			const int32 N = FCString::Atoi(*Word);
			return N >= 1 && N <= Ids.Num() ? Ids[N - 1] : Page.GetShown().FindSpell(N) ? N : 0;
		}
		for (const FPersonalUISpell& S : Page.GetShown().Spells)
		{
			if (S.Name.Equals(Word, ESearchCase::IgnoreCase))
			{
				return S.Id;
			}
		}
		return 0;
	}

	int32 FindComponent(const FString& Word)
	{
		for (const FPersonalUIComponent& C : Current().Components)
		{
			if (C.Name.Equals(Word, ESearchCase::IgnoreCase) || (Word.IsNumeric() && C.Wcid == FCString::Atoi(*Word)))
			{
				return C.Wcid;
			}
		}
		return 0;
	}

	TSharedPtr<SWidget> FindTagged(const TSharedRef<SWidget>& Widget, FName Tag)
	{
		if (Widget->GetTag() == Tag)
		{
			return Widget;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			if (const TSharedPtr<SWidget> Found = FindTagged(Children->GetChildAt(I), Tag))
			{
				return Found;
			}
		}
		return nullptr;
	}

	/** The middle of an Action Deck slot on screen (its grid, as the deck's own tests find it); false when the deck is not shown. */
	bool DeckSlotCenter(int32 Index, FVector2D& Out)
	{
		UACEActionDeckSubsystem* D = Deck();
		if (!D || !FSlateApplication::IsInitialized() || Index < 0 || Index >= D->VisibleSlots())
		{
			return false;
		}
		for (const TSharedRef<SWindow>& Window : FSlateApplication::Get().GetInteractiveTopLevelWindows())
		{
			if (const TSharedPtr<SWidget> Grid = FindTagged(Window, TEXT("ActionDeck.Grid")))
			{
				const FGeometry& G = Grid->GetCachedGeometry();
				if (G.GetLocalSize().X <= 0.f)
				{
					return false;
				}
				Out = FVector2D(G.LocalToAbsolute(FVector2D((Index % UACEActionDeckSubsystem::Columns + 0.5) * G.GetLocalSize().X / UACEActionDeckSubsystem::Columns,
					(D->DisplayRow(Index) + 0.5) * G.GetLocalSize().Y / D->VisibleRows())));
				return true;
			}
		}
		return false;
	}

	FString DescribePage(const SPersonalUISpellsPage& Page)
	{
		FString Line = FString::Printf(TEXT("page %s in '%s'"), Page.GetPage() == EPersonalUISpellsPage::Spellbook ? TEXT("Spellbook") : TEXT("Components"), *Page.GetWindowId());
		if (Page.GetPage() == EPersonalUISpellsPage::Spellbook)
		{
			const int32 Sel = Page.GetSelectedSpell();
			const FPersonalUISpellDetails& D = Page.GetShownDetails();
			Line += FString::Printf(TEXT("; %d spells shown (filters 0x%04X, groups 0x%X); selected %d '%s'"), Page.GetShownIds().Num(), Page.GetShown().Filters,
				Page.GetShown().KindFilters, Sel, Sel ? *SpellName(Sel) : TEXT("none"));
			if (Sel)
			{
				Line += FString::Printf(TEXT(" (School %s | Difficulty %s | Base Mana %s | Range %s | Base Duration %s | %s | %s)"), *D.School, *D.Difficulty, *D.BaseMana,
					*D.Range, *D.Duration, *D.Description, *D.Ingredients);
			}
			TArray<FString> First;
			for (int32 I = 0; I < FMath::Min(5, Page.GetShownIds().Num()); ++I)
			{
				First.Add(SpellName(Page.GetShownIds()[I]));
			}
			Line += FString::Printf(TEXT("; first [%s]"), *FString::Join(First, TEXT(", ")));
		}
		else
		{
			TArray<FString> Rows;
			for (const int32 Wcid : Page.GetComponentIds())
			{
				if (const FPersonalUIComponent* C = Page.GetShown().FindComponent(Wcid))
				{
					if (C->Held > 0 || C->Keep > 0)
					{
						Rows.Add(FString::Printf(TEXT("%s %s/%d"), *C->Name, *PersonalUISpellsModel::Number(C->Held), C->Keep));
					}
				}
			}
			Line += FString::Printf(TEXT("; groups [%s]; %d components; held or kept: %s"), *FString::Join(Page.GetHeadingTexts(), TEXT(", ")), Page.GetComponentIds().Num(),
				Rows.Num() ? *FString::Join(Rows, TEXT(", ")) : TEXT("none"));
		}
		return Line;
	}

	FString DescribeDeck()
	{
		UACEActionDeckSubsystem* D = Deck();
		if (!D)
		{
			return TEXT("no Action Deck");
		}
		D->Refresh(false);
		TArray<FString> Filled;
		int32 Empty = 0;
		for (int32 I = 0; I < D->VisibleSlots(); ++I)
		{
			const FACEDeckSlot& S = D->Slot(I);
			if (S.Action == EACEDeckAction::Empty)
			{
				++Empty;
				continue;
			}
			static const TCHAR* Kinds[] = {TEXT("empty"), TEXT("item"), TEXT("spell"), TEXT("melee"), TEXT("missile"), TEXT("self"), TEXT("macro")};
			const FString What = S.Action == EACEDeckAction::Spell ? FString::Printf(TEXT("%d '%s'"), S.Spell, *S.Item.Name) : S.Item.Name;
			Filled.Add(FString::Printf(TEXT("%d %s %s"), I, Kinds[FMath::Clamp(int32(S.Action), 0, 6)], *What));
		}
		const bool bFourth = D->IsFourthRowEnabled();
		const int32 First = PersonalUISpellsModel::FirstEmptySlot(bFourth, [D](int32 I) { return D->Slot(I).Action == EACEDeckAction::Empty; });
		FVector2D At = FVector2D::ZeroVector;
		const bool bShown = DeckSlotCenter(24, At);
		const FString Window = bShown ? FString::Printf(TEXT("shown (bottom-left slot at %.0f,%.0f)"), At.X, At.Y) : FString(TEXT("not shown"));
		const FString FirstWords = First != INDEX_NONE ? PersonalUISpellsModel::DeckSlotWords(First, bFourth) : FString(TEXT("none"));
		return FString::Printf(TEXT("Action Deck %s, window %s, %d rows, %d empty; first empty: %s; filled: %s"), D->IsEnabled() ? TEXT("on") : TEXT("off"),
			*Window, D->VisibleRows(), Empty, *FirstWords, Filled.Num() ? *FString::Join(Filled, TEXT("; ")) : TEXT("none"));
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Spells"),
		TEXT("New interface, stage E2: the Spells section. <Spellbook|Components> [new] (shows the page in the front main menu window, or opens one); ")
		TEXT("select <n|id|name> (a click on a spell: the nth shown, its id, or its name); school <Creature|Item|Life|War|Void> [on|off], level <1-8> [on|off] and group <Self|Other|Harmful|Beneficial> [on|off] ")
		TEXT("(a click on the check box, or set it); double <n|id|name> (a double click: the Action Deck's first empty slot); drag <n|id|name> <deck <slot>|bar <n>|x y> ")
		TEXT("(a drag let go over an Action Deck slot, a retail spell bar slot, or a point); menu <n|id|name> (the right-click menu); pick (its row, Remove from ")
		TEXT("Spellbook); answer <Remove|Cancel|escape|close> (the question); keep <component> <n> [enter|focus|type|escape] (the Keep field: committed with ")
		TEXT("Enter, by losing the keyboard, only typed, or Escape; back: the amount before the console changed it); deck [clear <slot|last>] (the Action Deck's ")
		TEXT("slots; clear a spell slot, or the one last bound); description <top|bottom> (scrolls the Spell Description box); where <n|id|name> (a row's middle and the deck's first empty slot on screen); log. ")
		TEXT("Stage E2 1b: deckplugin <on|off> (the Action Deck plugin); bar [remove last] (the retail spell bar's open tab; take off what the last retail add ")
		TEXT("put there); addspell <id> (sends the server's admin command @addspell, ace-test)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const FString Verb = Args.Num() ? Args[0] : FString(TEXT("log"));
			const FString Rest = Args.Num() > 1 ? FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" ")) : FString();
			ReadNow();
			for (const EPersonalUISpellsPage P : {EPersonalUISpellsPage::Spellbook, EPersonalUISpellsPage::Components})
			{
				if (Verb.Equals(P == EPersonalUISpellsPage::Spellbook ? TEXT("Spellbook") : TEXT("Components"), ESearchCase::IgnoreCase))
				{
					const FString Front = PersonalUIMenu::FrontWindow();
					if (Rest.Equals(TEXT("new"), ESearchCase::IgnoreCase) || Front.IsEmpty())
					{
						PersonalUIMenu::OpenNew(SpellsSection(), int32(P), Front, TEXT("console"));
					}
					else
					{
						PersonalUIMenu::Show(Front, SpellsSection(), int32(P), TEXT("console"));
					}
					Log(FString::Printf(TEXT("(console): %s"), *PersonalUIMenu::Describe(PersonalUIMenu::FrontWindow())));
					return;
				}
			}
			const FString V = Verb.ToLower();
			const TSharedPtr<SPersonalUISpellsPage> Page = FrontPage();
			// Automation build 3 second changes, for a test run: examine <spell id>: the menu's rows, and what its Examine row does.
			if (V == TEXT("examine") && Args.Num() > 1)
			{
				Log(FString::Printf(TEXT("(console): the spell menu's rows: %s"), *FString::Join(MenuRowTexts(), TEXT(", "))));
				ExamineSpell(FCString::Atoi(*Args[1]), TEXT("console, the menu's Examine"));
				return;
			}
			if (V == TEXT("log"))
			{
				Log(FString::Printf(TEXT("(console): %s"), *Describe()));
				if (Page)
				{
					Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
				}
				return;
			}
			if (V == TEXT("description"))
			{
				// 2026-11-28: description <top|bottom>: scrolls the Spell Description box (as the wheel or its bar), then its place.
				const TSharedPtr<SPersonalUIScrollBox> Box = Page ? Page->GetDescriptionScroll() : nullptr;
				if (!Box)
				{
					Log(TEXT("(console): description: no Spell Description box with a spell shown"));
					return;
				}
				Box->SetOffsetPx(Rest.Equals(TEXT("bottom"), ESearchCase::IgnoreCase) ? Box->MaxOffsetPx() : 0.f);
				Log(FString::Printf(TEXT("(console): description: the box %d px high, scrolled %.0f of %.0f px, bar %s"), Box->ViewPx(), Box->GetOffsetPx(), Box->MaxOffsetPx(),
					Box->IsNeeded() ? TEXT("shown") : TEXT("hidden")));
				return;
			}
			if (V == TEXT("deck"))
			{
				if (Args.Num() > 2 && Args[1].Equals(TEXT("clear"), ESearchCase::IgnoreCase))
				{
					// deck clear last: the slot the last double click or drop bound.
					const int32 Index = Args[2].Equals(TEXT("last"), ESearchCase::IgnoreCase) ? State().LastBoundSlot : FCString::Atoi(*Args[2]);
					UACEActionDeckSubsystem* D = Deck();
					const bool bSpell = D && Index >= 0 && Index < UACEActionDeckSubsystem::SlotCount && D->Slot(Index).Action == EACEDeckAction::Spell;
					if (bSpell)
					{
						D->ClearSlot(Index);
					}
					Log(FString::Printf(TEXT("(console): deck clear %d: %s"), Index, bSpell ? TEXT("cleared") : TEXT("not a spell slot, left as it is")));
				}
				Log(FString::Printf(TEXT("(console): %s"), *DescribeDeck()));
				return;
			}
			if (V == TEXT("answer"))
			{
				Log(FString::Printf(TEXT("(console): answer %s: %s"), *Rest, AnswerQuestion(Rest) ? TEXT("given") : TEXT("no question is open")));
				return;
			}
			if (V == TEXT("deckplugin"))
			{
				// Stage E2 1b, test runs: the Action Deck plugin on or off (its plugin setting; the deck's own file is not written).
				UGameInstance* GI = GameInstance();
				UACEPluginSubsystem* Plugins = GI ? GI->GetSubsystem<UACEPluginSubsystem>() : nullptr;
				if (Plugins && (Rest.Equals(TEXT("on"), ESearchCase::IgnoreCase) || Rest.Equals(TEXT("off"), ESearchCase::IgnoreCase)))
				{
					Plugins->SetEnabled(TEXT("actiondeck"), Rest.Equals(TEXT("on"), ESearchCase::IgnoreCase));
				}
				const UACEActionDeckSubsystem* D = Deck();
				Log(FString::Printf(TEXT("(console): deckplugin %s: the Action Deck is %s"), *Rest, D && D->IsEnabled() ? TEXT("on") : TEXT("off")));
				return;
			}
			if (V == TEXT("bar"))
			{
				// Stage E2 1b, test runs: the retail spell bar's open tab; bar remove last: takes off the spell the last retail add put there.
				UACEClientSubsystem* C = Client();
				if (!C)
				{
					return;
				}
				if (Rest.Equals(TEXT("remove last"), ESearchCase::IgnoreCase))
				{
					FState& St = State();
					if (St.LastBarSpell != 0)
					{
						C->SendRemoveSpellFromBar(St.LastBarSpell, St.LastBarTab);
						Log(FString::Printf(TEXT("(console): bar remove last: %d '%s' taken off tab %d"), St.LastBarSpell, *SpellName(St.LastBarSpell), St.LastBarTab + 1));
						St.LastBarSpell = 0;
					}
					else
					{
						Log(TEXT("(console): bar remove last: nothing was added"));
					}
				}
				const int32 Tab = C->GetActiveSpellBar();
				TArray<FString> Names;
				for (const int32 Id : C->GetSpellBar(Tab))
				{
					if (Id != 0)
					{
						Names.Add(FString::Printf(TEXT("%d '%s'"), Id, *SpellName(Id)));
					}
				}
				Log(FString::Printf(TEXT("(console): spell bar tab %d: %d spells: %s"), Tab + 1, Names.Num(), Names.Num() ? *FString::Join(Names, TEXT(", ")) : TEXT("none")));
				return;
			}
			if (V == TEXT("addspell"))
			{
				// Stage E2 1b, test runs on ace-test: the server's admin command that teaches a spell (gives a removed spell back).
				const int32 Id = FCString::Atoi(*Rest);
				if (UACEClientSubsystem* C = Client(); C && Id > 0)
				{
					C->SendChatMessage(FString::Printf(TEXT("@addspell %d"), Id));
					Log(FString::Printf(TEXT("(console): sent '@addspell %d' (the server's admin command)"), Id));
				}
				return;
			}
			if (V == TEXT("keep"))
			{
				// keep <component> <n> [enter|focus|type|escape]; the component's name may have spaces.
				FString How = TEXT("enter");
				TArray<FString> Words(Args);
				Words.RemoveAt(0);
				if (Words.Num() && (Words.Last().Equals(TEXT("enter"), ESearchCase::IgnoreCase) || Words.Last().Equals(TEXT("focus"), ESearchCase::IgnoreCase)
					|| Words.Last().Equals(TEXT("type"), ESearchCase::IgnoreCase) || Words.Last().Equals(TEXT("escape"), ESearchCase::IgnoreCase)))
				{
					How = Words.Pop().ToLower();
				}
				const FString Amount = Words.Num() ? Words.Pop() : FString();
				const int32 Wcid = FindComponent(FString::Join(Words, TEXT(" ")));
				const TSharedPtr<SPersonalUITextInput> Field = Page ? Page->GetKeepField(Wcid) : nullptr;
				if (!Wcid || !Field)
				{
					Log(FString::Printf(TEXT("(console): keep '%s': no such component on the open Components page"), *FString::Join(Words, TEXT(" "))));
					return;
				}
				const FPersonalUIComponent* C = Current().FindComponent(Wcid);
				const FString Name = C ? C->Name : FString(TEXT("?"));
				const int32 Before = C ? C->Keep : 0;
				if (!State().KeepBefore.Contains(Wcid))
				{
					State().KeepBefore.Add(Wcid, Before);
				}
				// keep <component> back: the amount before the console first changed it.
				const FString Typed = Amount.Equals(TEXT("back"), ESearchCase::IgnoreCase) ? PersonalUISpellsModel::KeepText(State().KeepBefore.FindRef(Wcid)) : Amount;
				Field->SetText(FText::FromString(Typed));
				if (How == TEXT("type"))
				{
					Log(FString::Printf(TEXT("(console): keep %s: '%s' typed, not committed (nothing sent)"), *Name, *Amount));
					return;
				}
				if (How == TEXT("escape"))
				{
					Field->SetText(FText::FromString(PersonalUISpellsModel::KeepText(Before)));
					Log(FString::Printf(TEXT("(console): keep %s: Escape, the field shows %d again (nothing sent)"), *Name, Before));
					return;
				}
				CommitKeep(Wcid, Typed, How == TEXT("focus") ? TEXT("console, focus lost") : TEXT("console, enter"));
				const FPersonalUIComponent* After = Current().FindComponent(Wcid);
				Field->SetText(FText::FromString(PersonalUISpellsModel::KeepText(After ? After->Keep : 0)));
				return;
			}
			if (!Page)
			{
				Log(TEXT("(console): no Spells page is open"));
				return;
			}
			if (V == TEXT("school") || V == TEXT("level") || V == TEXT("group"))
			{
				const FString Which = Args.Num() > 1 ? Args[1] : FString();
				const FString Wanted = Args.Num() > 2 ? Args[2].ToLower() : FString();
				int32 Index = INDEX_NONE;
				const TArray<TSharedPtr<SPersonalUICheck>>& Checks = V == TEXT("school") ? Page->GetSchoolChecks() : V == TEXT("group") ? Page->GetKindChecks() : Page->GetLevelChecks();
				if (V == TEXT("group"))
				{
					// Self, Other, Harmful, Beneficial.
					const TArray<uint8>& Order = PersonalUISpellsModel::KindsInPageOrder();
					for (int32 I = 0; I < Order.Num(); ++I)
					{
						if (PersonalUISpellsModel::KindLabel(Order[I]).Equals(Which, ESearchCase::IgnoreCase))
						{
							Index = I;
						}
					}
				}
				else if (V == TEXT("school"))
				{
					const TArray<int32>& Order = PersonalUISpellsModel::SchoolsInPageOrder();
					for (int32 I = 0; I < Order.Num(); ++I)
					{
						if (PersonalUISpellsModel::SchoolLabel(Order[I]).Equals(Which, ESearchCase::IgnoreCase))
						{
							Index = I;
						}
					}
				}
				else
				{
					Index = FCString::Atoi(*Which) - 1;
				}
				if (!Checks.IsValidIndex(Index))
				{
					Log(FString::Printf(TEXT("(console): %s '%s': no such check box"), *V, *Which));
					return;
				}
				const bool bOn = Checks[Index]->IsChecked();
				if (Wanted.IsEmpty() || (Wanted == TEXT("on")) != bOn)
				{
					Checks[Index]->Click();
				}
				Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
				return;
			}
			const FString Which = Args.Num() > 1 ? Args[1] : FString();
			const int32 Spell = FindSpell(*Page, Which);
			const TSharedPtr<SPersonalUISpellRow> Row = Page->GetSpellRow(Spell);
			if ((V == TEXT("select") || V == TEXT("double") || V == TEXT("menu") || V == TEXT("drag") || V == TEXT("where")) && !Row)
			{
				Log(FString::Printf(TEXT("(console): %s '%s': no such spell in the list"), *V, *Which));
				return;
			}
			if (V == TEXT("select"))
			{
				Row->Click();
				Log(FString::Printf(TEXT("(console): %s"), *DescribePage(*Page)));
			}
			else if (V == TEXT("double"))
			{
				// As a double click: the first click selects, the second press puts the spell on the Action Deck.
				Row->Click();
				Row->DoubleClick();
				Log(FString::Printf(TEXT("(console): %s"), *DescribeDeck()));
			}
			else if (V == TEXT("menu"))
			{
				const FGeometry& G = Row->GetCachedGeometry();
				Page->OpenSpellMenu(Spell, FVector2D(G.LocalToAbsolute(G.GetLocalSize() / 2.f)));
				Log(FString::Printf(TEXT("(console): menu of '%s' %s"), *SpellName(Spell), Page->GetMenu() ? TEXT("open: Remove from Spellbook") : TEXT("not open")));
			}
			else if (V == TEXT("drag"))
			{
				FVector2D At = FVector2D::ZeroVector;
				bool bAt = false;
				const FString Target = Args.Num() > 2 ? Args[2].ToLower() : FString();
				if (Target == TEXT("deck") && Args.Num() > 3)
				{
					// deck first: the Action Deck's first empty slot (as a double click would take).
					int32 Index = FCString::Atoi(*Args[3]);
					if (Args[3].Equals(TEXT("first"), ESearchCase::IgnoreCase))
					{
						UACEActionDeckSubsystem* Dk = Deck();
						Index = Dk ? PersonalUISpellsModel::FirstEmptySlot(Dk->IsFourthRowEnabled(), [Dk](int32 I) { return Dk->Slot(I).Action == EACEDeckAction::Empty; }) : INDEX_NONE;
					}
					bAt = DeckSlotCenter(Index, At);
				}
				else if (Target == TEXT("bar") && Args.Num() > 3)
				{
					bAt = FPersonalNewInterface::SpellBarSlotCenter(Binder(), FCString::Atoi(*Args[3]) - 1, At);
				}
				else if (Args.Num() > 3)
				{
					At = FVector2D(FCString::Atof(*Args[2]), FCString::Atof(*Args[3]));
					bAt = true;
				}
				if (!bAt)
				{
					Log(FString::Printf(TEXT("(console): drag %s: the target is not shown"), *Rest));
					return;
				}
				const FGeometry& G = Row->GetCachedGeometry();
				BeginDrag(Spell, FVector2D(G.LocalToAbsolute(G.GetLocalSize() / 2.f)));
				DragTo(At);
				DropAt(At);
				Log(FString::Printf(TEXT("(console): %s"), *DescribeDeck()));
			}
			else if (V == TEXT("where"))
			{
				// For a real drag: the row's middle and the Action Deck's first empty slot's middle on screen.
				const FGeometry& G = Row->GetCachedGeometry();
				const FVector2D RowAt(G.LocalToAbsolute(G.GetLocalSize() / 2.f));
				UACEActionDeckSubsystem* Dk = Deck();
				const int32 First = Dk ? PersonalUISpellsModel::FirstEmptySlot(Dk->IsFourthRowEnabled(), [Dk](int32 I) { return Dk->Slot(I).Action == EACEDeckAction::Empty; }) : INDEX_NONE;
				FVector2D SlotAt = FVector2D::ZeroVector;
				const bool bSlot = DeckSlotCenter(First, SlotAt);
				Log(FString::Printf(TEXT("(console): where: '%s' row at %.0f,%.0f; the Action Deck's first empty slot %d %s"), *SpellName(Spell), RowAt.X, RowAt.Y, First,
					bSlot ? *FString::Printf(TEXT("at %.0f,%.0f"), SlotAt.X, SlotAt.Y) : TEXT("not shown")));
			}
			else if (V == TEXT("pick"))
			{
				if (const TSharedPtr<SPersonalUIMenu> Menu = Page->GetMenu())
				{
					// Stage G: pick [row text] (Examine, Add to Shortcut Menu, Remove from Spellbook); without one, Remove from Spellbook.
					const TArray<FString> Texts = MenuRowTexts();
					const FString Wanted = Rest.IsEmpty() ? Texts.Last() : Rest;
					const int32 PickIndex = Texts.IndexOfByPredicate([&Wanted](const FString& T) { return T.Equals(Wanted, ESearchCase::IgnoreCase); });
					Menu->Pick(PickIndex == INDEX_NONE ? Texts.Num() - 1 : PickIndex);
				}
				else
				{
					Log(TEXT("(console): pick: no menu is open"));
				}
			}
			else
			{
				Log(FString::Printf(TEXT("(console): unknown '%s'"), *Verb));
			}
		}));
}
}
