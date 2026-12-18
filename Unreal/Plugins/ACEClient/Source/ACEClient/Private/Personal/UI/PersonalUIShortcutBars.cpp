// New interface, the Shortcut Bars: the hub (the character's book and its file, the options, using a slot, the macro runner, the keys, the
// auxiliary bar on the server's shortcuts, the drops, the windows and the console). The widgets are in PersonalUIShortcutBarsWidgets.cpp,
// the macro window in PersonalUIShortcutMacro.cpp.
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIHide.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIShortcutMacro.h"
#include "Personal/UI/PersonalUIItemList.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalCreatureWatch.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEInventoryRules.h"
#include "ACEOpcodes.h"
#include "ACEPlayerController.h"
#include "ACESession.h"
#include "Engine/GameInstance.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "Misc/ConfigCacheIni.h"
#include "Mods/ACEActionDeckSubsystem.h"
#include "Mods/ACELedger.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIShortcutAuto.h"
#include "Personal/UI/PersonalUISummon.h"
#include "Personal/UI/PersonalUIShortcutElements.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Personal/UI/PersonalUIRecovery.h"
#include "Personal/UI/PersonalUIAuto.h"

namespace PersonalUIShortcutBarsData
{
	using PersonalUIShortcuts::FBook;
	using PersonalUIShortcuts::FSlot;
	using PersonalUIShortcuts::EKind;

	constexpr const TCHAR* OptionSection = TEXT("Personal.UI");

	struct FOptions
	{
		FString Ini;
		int32 Rows = PersonalUIShortcuts::DefaultRows;
		int32 Opacity = PersonalUIShortcutBars::DefaultOpacity;
		bool bAux = true;
		bool bTimers = false;
		bool bKeyLabels = true;
		/** After-merge build 3. */
		bool bHideBlank = false;
		bool bNoDrag = false;
		/** After-merge build 4a. */
		bool bCooldowns = true;
		/** The range shading build. */
		bool bRange = true;
		/** After-merge build 4b. */
		int32 FillBelow = PersonalUIShortcutBars::DefaultAutofillBelow;
	};

	struct FHub
	{
		FBook Book;
		FString Server;
		int32 Player = 0;
		FString TestFolder;
		/** After-merge build 4b: the character's file could not be read (another version, not JSON, too large): copied before the first write. */
		FString Unreadable;
		bool bTestCharacter = false;
		bool bTestClient = false;
		UACEClientSubsystem* TestClient = nullptr;
		UACEUIGameplayBinder* TestBinder = nullptr;
		const PersonalUIShortcutBars::FUseEnv* UseEnv = nullptr;
		const PersonalUIShortcutBars::FAuxEnv* AuxEnv = nullptr;
		FString Notice;
		FOptions Options;
		TOptional<int32> LiveOpacity;
		/** After-merge build 4b: Autofill Spirit Below while its slider moves. */
		TOptional<int32> LiveFillBelow;
		// The readiness cache (the Action Deck refreshes every 0.15 s).
		double NextWorld = 0.0;
		PersonalUIShortcutBars::FWorld World;
		/** After-merge build 4b: how many times the world was read (the waiting ammunition needs a read after its press). */
		int64 WorldSerial = 0;
		/** The read the pass last ran on. */
		int64 PassSerial = -1;
		// The macro runner (the Action Deck's).
		TArray<PersonalUIShortcutBars::FMacroStep> MacroSteps;
		int32 MacroStep = 0;
		double MacroDue = 0.0;
		int32 MacroSpacingMs = 0;
		FString MacroName;
		int32 MacroPlayer = 0;
		FString MacroServer;
		TWeakPtr<FACESession> MacroSession;
		/** Fixes after build 3: the page and place the running macro started from (its slot shows it). */
		int32 MacroPage = INDEX_NONE;
		int32 MacroPlace = INDEX_NONE;
		TOptional<int32> PulseHold;
		/** The red shade after the slot's key stopped the macro: until when (the runner's clock), on which page and place. */
		double StopFlashUntil = 0.0;
		int32 StopFlashPage = INDEX_NONE;
		int32 StopFlashPlace = INDEX_NONE;
		// The windows.
		bool bWasActive = false;
		int32 ShownRows = 0;
		TWeakPtr<SConstraintCanvas> Modal;
		TSharedPtr<SWidget> DragFloat;
		TArray<FKey> TestPressed;
		TOptional<PersonalUIShortcutBars::FWorld> TestWorld;
		/** After-merge build 4b: personal.UI.Shortcuts testessence: the marks drawn on slot 1 of row 1 of the page shown. */
		TOptional<PersonalUIShortcutBars::FEssenceMarks> TestMarks;
		/** Automation build 3 changes: the played clock when the file was last written for it. */
		double PlayedSaved = 0.0;
		/** Fixes after build 4b: personal.UI.Shortcuts testuses: the uses left drawn on places of the page shown. */
		TMap<int32, int32> TestUses;
		/** The character looked at once a frame (the slots read the book many times while they paint). */
		uint64 SyncedFrame = MAX_uint64;
		/** After-merge build 4a: the page's element for the changers' mark (worked out again after a redraw, or when the table grew). */
		int32 PageElement = INDEX_NONE;
		bool bPageElementDirty = true;
		int32 PageElementTable = -1;
		TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> TestAsk;
		/** After-merge build 4a: personal.UI.Shortcuts testcooldown: the place (page shown) and when its cover ends. */
		int32 TestCooldownPage = INDEX_NONE;
		int32 TestCooldownPlace = INDEX_NONE;
		double TestCooldownEnd = 0.0;
		/** The slots' key labels, made again after a change (Redraw) or half a second. */
		TMap<FKey, FString> KeyLabels;
		double KeyLabelsUntil = 0.0;
		/** The places of the page RangePage whose attack slot is out of range (one bit a place), and the pass's counters. */
		uint64 RangeOut = 0;
		int32 RangePage = INDEX_NONE;
		int32 RangeWork = 0;
		int32 RangeRepaints = 0;
	};

	FHub& Hub()
	{
		static FHub S;
		return S;
	}

	/** The macro runner's clock (tests set it). */
	TOptional<double>& TestNow()
	{
		static TOptional<double> T;
		return T;
	}

	double MacroNow()
	{
		return TestNow().IsSet() ? TestNow().GetValue() : FPlatformTime::Seconds();
	}

	const FOptions& Options()
	{
		FOptions& O = Hub().Options;
		if (O.Ini != GGameUserSettingsIni)
		{
			O = FOptions();
			O.Ini = GGameUserSettingsIni;
			// gvbz's default (2026-12-16): opacity 75 and the target's effect timers shown.
			if (PersonalUIDefaultLayout::IsEnabled())
			{
				O.Opacity = 75;
				O.bTimers = true;
			}
			GConfig->GetInt(OptionSection, TEXT("ShortcutBarRows"), O.Rows, GGameUserSettingsIni);
			GConfig->GetInt(OptionSection, TEXT("ShortcutBarsOpacity"), O.Opacity, GGameUserSettingsIni);
			GConfig->GetBool(OptionSection, TEXT("ShowAuxiliaryBar"), O.bAux, GGameUserSettingsIni);
			GConfig->GetBool(OptionSection, TEXT("ShowTargetEffectTimers"), O.bTimers, GGameUserSettingsIni);
			GConfig->GetBool(OptionSection, TEXT("ShowKeyLabels"), O.bKeyLabels, GGameUserSettingsIni);
			GConfig->GetBool(OptionSection, TEXT("HideBlankSlots"), O.bHideBlank, GGameUserSettingsIni);
			GConfig->GetBool(OptionSection, TEXT("DisableDragging"), O.bNoDrag, GGameUserSettingsIni);
			GConfig->GetBool(OptionSection, TEXT("CooldownTimers"), O.bCooldowns, GGameUserSettingsIni);
			GConfig->GetBool(OptionSection, TEXT("ShortcutRangeIndicator"), O.bRange, GGameUserSettingsIni);
			GConfig->GetInt(OptionSection, TEXT("AutofillSpiritBelow"), O.FillBelow, GGameUserSettingsIni);
			O.FillBelow = FMath::Clamp(O.FillBelow, PersonalUIShortcutBars::MinAutofillBelow, PersonalUIShortcutBars::MaxAutofillBelow);
			// The value set there is the starting value of a new Summon slot and of one made from an old essence slot.
			PersonalUIShortcuts::SetStartFillBelow(O.FillBelow);
			O.Rows = PersonalUIShortcuts::ClampRows(O.Rows);
			O.Opacity = FMath::Clamp(O.Opacity, PersonalUIShortcutBars::MinOpacity, PersonalUIShortcutBars::MaxOpacity);
		}
		return O;
	}

	void WriteInt(const TCHAR* Key, int32 Value)
	{
		GConfig->SetInt(OptionSection, Key, Value, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
		Hub().Options.Ini.Empty();
		PersonalUIInterfaceLook::BumpOptionsRevision();
	}

	void WriteBool(const TCHAR* Key, bool bValue)
	{
		GConfig->SetBool(OptionSection, Key, bValue, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
		Hub().Options.Ini.Empty();
		PersonalUIInterfaceLook::BumpOptionsRevision();
	}

	/** The server and player the bars are for now (the tests', or the client's in the world). */
	bool CurrentCharacter(FString& OutServer, int32& OutPlayer)
	{
		FHub& H = Hub();
		if (H.bTestCharacter)
		{
			OutServer = H.Server;
			OutPlayer = H.Player;
			return !OutServer.IsEmpty();
		}
		UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
		if (!C || C->GetSessionState() != EACESessionState::InWorld || C->GetPlayerGuid() == 0)
		{
			return false;
		}
		OutServer = C->GetServerName();
		OutPlayer = C->GetPlayerGuid();
		return !OutServer.IsEmpty();
	}

	/**
	 * After-merge build 4b: a file the client could not read is copied beside itself, with a dated name, before the client first writes over
	 * it: <name>.unreadable-<yyyymmdd-hhmmss>.json. One copy per unreadable file (the write after it makes the file readable).
	 */
	void KeepUnreadable(const FString& Path)
	{
		FHub& H = Hub();
		if (H.Unreadable.IsEmpty() || H.Unreadable != Path)
		{
			H.Unreadable.Empty();
			return;
		}
		H.Unreadable.Empty();
		const FString Base = FPaths::GetPath(Path) / FPaths::GetBaseFilename(Path) + TEXT(".unreadable-") + FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"));
		FString Copy = Base + TEXT(".json");
		for (int32 N = 2; IFileManager::Get().FileExists(*Copy); ++N)
		{
			Copy = FString::Printf(TEXT("%s-%d.json"), *Base, N);
		}
		const bool bCopied = IFileManager::Get().Copy(*Copy, *Path) == COPY_OK;
		PersonalUIShortcutBars::Log(bCopied ? FString::Printf(TEXT("the unreadable file was kept as %s"), *Copy) : FString::Printf(TEXT("could not keep the unreadable file %s"), *Path));
	}

	/** The most an item can be a stack of (1: it does not stack). */
	int32 LargestStack(const FACEWorldObject& Item)
	{
		return FMath::Max3(1, Item.MaxStackSize, Item.StackSize);
	}

	void Save()
	{
		const FString Path = PersonalUIShortcutBars::FilePath();
		if (Path.IsEmpty())
		{
			return;
		}
		KeepUnreadable(Path);
		if (!PersonalUIShortcuts::SaveFile(Hub().Book, Path))
		{
			PersonalUIShortcutBars::Log(FString::Printf(TEXT("could not write %s"), *Path));
		}
	}

	/** The character's book: read when the character changes (a new character starts empty). */
	void SyncCharacter()
	{
		FHub& H = Hub();
		if (H.bTestCharacter)
		{
			return;
		}
		FString Server;
		int32 Player = 0;
		if (!CurrentCharacter(Server, Player) || (Server == H.Server && Player == H.Player))
		{
			return;
		}
		H.Server = Server;
		H.Player = Player;
		FString Error;
		const FString Path = PersonalUIShortcutBars::FilePath();
		if (!PersonalUIShortcuts::LoadFile(Path, H.Book, Error))
		{
			H.Book = FBook();
		}
		H.Unreadable = Error.IsEmpty() ? FString() : Path;
		H.PlayedSaved = H.Book.Played;
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("character %s: %s (%d slots, page %d)"), *PersonalUIShortcutBars::CharacterLabel(),
			!Error.IsEmpty() ? *FString::Printf(TEXT("its file could not be read (%s): empty"), *Error) : H.Book.NumFilled() ? *Path : TEXT("no file yet: empty"),
			H.Book.NumFilled(), H.Book.Page + 1));
		PersonalUIShortcutBars::Redraw();
	}

	void ShowNotice(const FString& Line)
	{
		FHub& H = Hub();
		H.Notice = Line;
		if (Line.IsEmpty())
		{
			return;
		}
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("notice: %s"), *Line));
		if (H.UseEnv && H.UseEnv->Notice)
		{
			H.UseEnv->Notice(Line);
		}
		else if (FPersonalNewInterface::IsActive())
		{
			PersonalUIHud::Notices().Add(Line, FPlatformTime::Seconds());
		}
	}

	FString PlaceWords(int32 Place, int32 Page = INDEX_NONE)
	{
		return FString::Printf(TEXT("page %d, row %d, place %d"), (Page == INDEX_NONE ? Hub().Book.Page : Page) + 1, PersonalUIShortcuts::RowOf(Place) + 1, PersonalUIShortcuts::ColumnOf(Place) + 1);
	}

	/** The live calls of a slot's use (the Action Deck's Activate). */
	const PersonalUIShortcutBars::FUseEnv& LiveUseEnv()
	{
		static PersonalUIShortcutBars::FUseEnv E;
		static bool bMade = false;
		if (bMade)
		{
			return E;
		}
		bMade = true;
		E.CastSpell = [](int32 SpellId)
		{
			UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
			return C && C->SendCastSpell(SpellId);
		};
		E.CastOnSelf = [](int32 SpellId)
		{
			// Automation build 3 changes: as UACEClientSubsystem::SendCastSpell does for a spell cast on oneself, for a spell that is not
			// (a bane, Impenetrability): the target is the character, not the selection.
			UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
			const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
			const int32 Player = C ? C->GetPlayerGuid() : 0;
			if (!Session || !SpellId || !Player || C->IsInPortalSpace())
			{
				return false;
			}
			if (AACEPlayerController* PC = C->GetWorld() ? Cast<AACEPlayerController>(C->GetWorld()->GetFirstPlayerController()) : nullptr)
			{
				PC->PrepareManualCombat();
			}
			Session->SendCastSpell(SpellId, Player);
			return true;
		};
		E.CastWith = [](int32 SpellId, int32 Caster)
		{
			// After-merge build 4a, a wand slot: a use of the caster on the target (the client's own wand cast, report B1).
			UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
			return C && SpellId && Caster && C->SendCastSpell(SpellId, Caster);
		};
		E.UseItem = [](int32 Guid)
		{
			if (UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder())
			{
				B->UseActionDeckItem(Guid);
			}
		};
		E.UseKit = [](int32 Kit)
		{
			UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
			FACEWorldObject Item;
			if (!C || !C->GetSession() || !C->GetWorldObject(Kit, Item))
			{
				return false;
			}
			const int32 Target = UACEActionDeckSubsystem::HealingTarget(Item, C->GetSelectedObject().Guid, C->GetPlayerGuid(), C->GetSession()->GetWorldObjects());
			if (!Target)
			{
				return false;
			}
			if (UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder())
			{
				B->CancelPendingUseWith();
			}
			const UGameInstance* GI = C->GetGameInstance();
			if (AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr)
			{
				PC->PrepareManualCombat();
			}
			C->SendUseWithTarget(Kit, Target);
			return true;
		};
		E.UseOnSelf = [](int32 Guid)
		{
			// Automation build C: a recovery function's kit, on the character whatever is selected (UseKit heals a selected player).
			UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
			if (!C || !C->GetSession() || !Guid || !C->GetPlayerGuid())
			{
				return false;
			}
			if (UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder())
			{
				B->CancelPendingUseWith();
			}
			C->SendUseWithTarget(Guid, C->GetPlayerGuid());
			return true;
		};
		E.UseWithTarget = [](int32 Source, int32 Target)
		{
			// After-merge build 4b: Autofill Spirit, the spirit used on the essence.
			if (UACEClientSubsystem* C = PersonalUIShortcutBars::Client())
			{
				C->SendUseWithTarget(Source, Target);
			}
		};
		E.Wield = [](int32 Guid, int64 Location)
		{
			// After-merge build 4b: the ammunition after its weapon (the session stows ammunition of another kind first).
			if (UACEClientSubsystem* C = PersonalUIShortcutBars::Client())
			{
				C->SendGetAndWieldItem(Guid, Location);
			}
		};
		E.UseTarget = [](int32 Guid)
		{
			// Fix round B: his public calls, through the bridge.
			return FPersonalNewInterface::TakeUseTarget(PersonalUIShortcutBars::Binder(), nullptr, Guid, FPersonalNewInterface::EUseTargetAsk::Complete);
		};
		E.SetCombatMode = [](int32 Mode)
		{
			if (UACEClientSubsystem* C = PersonalUIShortcutBars::Client())
			{
				C->SendChangeCombatMode(Mode);
			}
		};
		E.PutInPack = [](int32 Guid)
		{
			// Automation build B: a caster a Buff Sequence wielded into an empty hand, back into the main pack.
			if (UACEClientSubsystem* C = PersonalUIShortcutBars::Client(); C && C->GetPlayerGuid())
			{
				C->SendPutItemInContainer(Guid, C->GetPlayerGuid(), 0);
			}
		};
		E.ExamineItem = [](int32 Guid)
		{
			// Second changes: as the item menu's Examine (the Backpack's): selected, then appraised; the reply opens the examine window.
			if (UACEClientSubsystem* C = PersonalUIShortcutBars::Client())
			{
				C->SelectInventoryObject(Guid);
				C->SendIdentifyObject(Guid);
			}
		};
		E.ExamineSpell = [](int32 SpellId) { return PersonalUIExamine::OpenSpell(SpellId, TEXT("a slot's menu")); };
		E.TargetSelf = []
		{
			if (UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder())
			{
				B->TargetActionDeckSelf();
			}
			else if (UACEClientSubsystem* C = PersonalUIShortcutBars::Client())
			{
				C->SelectObject(C->GetPlayerGuid());
			}
		};
		E.Attack = [](int32 Height)
		{
			if (UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder())
			{
				B->RequestActionDeckAttack(uint32(Height));
			}
		};
		E.Dispatch = [](const FString& Command)
		{
			UACEUIGameplayBinder* B = PersonalUIShortcutBars::Binder();
			return B && B->DispatchActionDeckCommand(Command);
		};
		return E;
	}

	const PersonalUIShortcutBars::FUseEnv& UseEnv()
	{
		return Hub().UseEnv ? *Hub().UseEnv : LiveUseEnv();
	}

	void AdvanceMacro(double Now)
	{
		using namespace PersonalUIShortcutBars;
		FHub& H = Hub();
		if (!IsMacroRunning())
		{
			return;
		}
		UACEClientSubsystem* C = Client();
		const bool bTestEnv = H.UseEnv != nullptr;
		if (!bTestEnv)
		{
			const EACESessionState State = C ? C->GetSessionState() : EACESessionState::Disconnected;
			if (!C || !FPersonalNewInterface::IsActive() || H.MacroSession.Pin() != C->GetSession() || C->GetPlayerGuid() != H.MacroPlayer
				|| C->GetServerName() != H.MacroServer || (State != EACESessionState::InWorld && State != EACESessionState::EnteringWorld))
			{
				StopMacro(TEXT("lost"));
				ShowNotice(TEXT("Macro stopped: character or connection changed."));
				return;
			}
		}
		if (Now < H.MacroDue)
		{
			return;
		}
		if (!bTestEnv)
		{
			const UGameInstance* GI = C->GetGameInstance();
			const AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
			// A recall may enter portal space during /wait: the next command waits until the character is ready again.
			if (C->GetSessionState() != EACESessionState::InWorld || C->IsInPortalSpace() || (PC && PC->IsWorldTransitionActive()))
			{
				return;
			}
		}
		bool bSent = false;
		while (H.MacroStep < H.MacroSteps.Num())
		{
			const FMacroStep Step = H.MacroSteps[H.MacroStep];
			if (!Step.Command.IsEmpty())
			{
				if (bSent)
				{
					return;
				}
				++H.MacroStep;
				const PersonalUIShortcutBars::FUseEnv& E = UseEnv();
				Log(FString::Printf(TEXT("macro '%s': %s"), *H.MacroName, *Step.Command));
				if (!E.Dispatch || !E.Dispatch(Step.Command))
				{
					StopMacro(TEXT("dispatch"));
					ShowNotice(TEXT("Macro stopped: command could not be dispatched."));
					return;
				}
				if (!IsMacroRunning())
				{
					return;
				}
				bSent = true;
				H.MacroDue = Now + double(H.MacroSpacingMs) / 1000.0;
			}
			else
			{
				++H.MacroStep;
				H.MacroDue = FMath::Max(Now, H.MacroDue) + double(Step.WaitMs) / 1000.0;
			}
			if (H.MacroDue > Now)
			{
				return;
			}
		}
		const FString Name = H.MacroName;
		StopMacro(TEXT("complete"));
		ShowNotice(TEXT("Macro complete."));
	}

	/** A spell's name and icon from the DAT ("Spell <id>" and no icon without one). */
	void SpellNameIcon(int32 SpellId, FString& OutName, int32& OutIcon)
	{
		UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
		UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
		uint32 Icon = 0;
		if (!Dat || !Dat->TryGetSpellInfo(uint32(SpellId), OutName, Icon))
		{
			OutName = FString::Printf(TEXT("Spell %d"), SpellId);
		}
		OutIcon = int32(Icon);
	}

	/** The bars' widgets (the ones on the desk now). */
	TSharedPtr<SPersonalUIShortcutBar> FindBar(const TCHAR* Id);

	/** An attack slot: a spell, a wand spell, a melee or a missile attack. */
	bool IsRangeKind(EKind Kind)
	{
		return Kind == EKind::Spell || Kind == EKind::Wand || Kind == EKind::Melee || Kind == EKind::Missile;
	}

	UACEDatSubsystem* Dat()
	{
		UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
		return C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
	}

	/** The places of the rows shown (the bar's layout: PersonalUIShortcuts::RowAtDisplay). */
	uint64 ShownPlaces()
	{
		uint64 Mask = 0;
		const int32 Rows = PersonalUIShortcutBars::Rows();
		for (int32 D = 0; D < Rows; ++D)
		{
			const int32 Row = PersonalUIShortcuts::RowAtDisplay(D, Rows);
			for (int32 C = 0; C < PersonalUIShortcuts::Columns; ++C)
			{
				Mask |= uint64(1) << PersonalUIShortcuts::PlaceOf(Row, C);
			}
		}
		return Mask;
	}

	/**
	 * The range flags after a read of the world. With the option on, the menu shown, in a combat mode and an enemy selected (the
	 * facts active): one judgment per showing attack slot of the page shown (PersonalUIRange::Judge), flagged when out of range and drawn
	 * available. Every other case clears them. Only a slot whose flag changed is repainted; nothing is built again.
	 */
	void SyncRange(const PersonalUIShortcutBars::FWorld& W)
	{
		FHub& H = Hub();
		const int32 Page = H.Book.Page;
		uint64 Out = 0;
		if (PersonalUIShortcutBars::RangeIndicator() && W.Range.bActive && PersonalUIShortcutBars::IsMenuShown())
		{
			++H.RangeWork;
			UACEDatSubsystem* D = Dat();
			const uint64 Shown = ShownPlaces();
			for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
			{
				const FSlot& S = H.Book.Shown(P);
				if ((Shown & (uint64(1) << P)) == 0 || !IsRangeKind(S.Kind))
				{
					continue;
				}
				if (PersonalUIRange::Judge(S, W.Range, D).bOut && PersonalUIShortcutBars::ReadyIn(S, W).bReady)
				{
					Out |= uint64(1) << P;
				}
			}
		}
		const uint64 Before = H.RangePage == Page ? H.RangeOut : 0;
		const uint64 Changed = Out ^ Before;
		H.RangeOut = Out;
		H.RangePage = Page;
		if (Changed == 0)
		{
			return;
		}
		const TSharedPtr<SPersonalUIShortcutBar> Bar = FindBar(PersonalUIShortcutBars::MainId);
		for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
		{
			if (Changed & (uint64(1) << P))
			{
				++H.RangeRepaints;
				if (const TSharedPtr<SPersonalUIShortcutSlot> Slot = Bar ? Bar->GetSlot(P) : nullptr)
				{
					Slot->Invalidate(EInvalidateWidgetReason::Paint);
				}
			}
		}
	}

	/** The readiness cache read again from the client when its 0.15 s are over (the wand slots follow it). */
	void RefreshWorldIfDue()
	{
		FHub& H = Hub();
		if (H.TestWorld.IsSet())
		{
			return;
		}
		const double Now = FPlatformTime::Seconds();
		if (Now >= H.NextWorld)
		{
			H.NextWorld = Now + .15;
			H.World = PersonalUIShortcutBars::WorldFrom(PersonalUIShortcutBars::Client());
			++H.WorldSerial;
			PersonalUIShortcutBars::SyncWandSlots(H.World);
			PersonalUIShortcutBars::SyncItemStacks(H.World);
			// A Summon slot's next essence when its default is gone or spent.
			PersonalUIShortcutBars::SyncSummonDefaults(H.World);
			// After-merge build 4b: the essence marks' facts (uses left, peace).
			PersonalUIShortcutAuto::ReadMarks(H.Book, H.World);
			// The attack slots' range flags.
			SyncRange(H.World);
		}
	}

	/** After-merge build 4a: the running macro stops when its slot (a page and place) is cleared or gets something else. */
	void StopMacroOnPlace(int32 Page, int32 Place, const TCHAR* Why)
	{
		const FHub& H = Hub();
		if (PersonalUIShortcutBars::IsMacroRunning() && H.MacroPage == Page && H.MacroPlace == Place)
		{
			PersonalUIShortcutBars::StopMacro(Why);
		}
		// Automation build 3: a running Buff Sequence stops the same way.
		if (PersonalUIBuffSequence::RunPage() == Page && PersonalUIBuffSequence::RunPlace() == Place)
		{
			PersonalUIBuffSequence::Stop(Why);
		}
	}

	/** After-merge build 4b: the world the rules read now (the test's, or the cached one read again when its 0.15 s are over). */
	const PersonalUIShortcutBars::FWorld& WorldNow()
	{
		FHub& H = Hub();
		if (H.TestWorld.IsSet())
		{
			return H.TestWorld.GetValue();
		}
		RefreshWorldIfDue();
		return H.World;
	}

	/**
	 * After-merge build 4b: the pass. While the Shortcut Menu is shown, the world is read again every 0.15 s (RefreshWorldIfDue) and each new
	 * read drives the waiting ammunition (PersonalUIShortcutAuto), on every page. Closed, nothing runs. bTestRead: tests count a read of
	 * their own world.
	 */
	void PassStep(bool bTestRead)
	{
		FHub& H = Hub();
		if (!PersonalUIShortcutBars::IsMenuShown())
		{
			return;
		}
		RefreshWorldIfDue();
		if (bTestRead && H.TestWorld.IsSet())
		{
			++H.WorldSerial;
			// A test's read is a new read for the range flags too.
			SyncRange(H.TestWorld.GetValue());
		}
		if (H.WorldSerial == H.PassSerial)
		{
			return;
		}
		H.PassSerial = H.WorldSerial;
		if (!H.UseEnv)
		{
			// Nothing acts in portal space or during a world change.
			UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
			const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
			const AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
			if (!C || C->IsInPortalSpace() || (PC && PC->IsWorldTransitionActive()))
			{
				return;
			}
		}
		const PersonalUIShortcutBars::FWorld& W = H.TestWorld.IsSet() ? H.TestWorld.GetValue() : H.World;
		if (!H.UseEnv)
		{
			// The server's refusals of an Autocast use are heard in the session's chat lines.
			PersonalUIShortcutAuto::Listen(PersonalUIShortcutBars::Client()->GetSession());
		}
		// Automation build C: the recovery functions first in the one queue (health, stamina, mana; at most a look in 0.5 s).
		PersonalUIRecovery::Look(H.Book, W, MacroNow());
		PersonalUIShortcutAuto::Pass(H.Book, W, H.WorldSerial, MacroNow());
		// Automation build 3: a Buff Sequence's Autocast (nothing without a slot that has it on; else one look a second).
		PersonalUIBuffSequence::AutoLook(H.Book, W, MacroNow());
	}

	/** The bars' widgets (the ones on the desk now). */
	TSharedPtr<SPersonalUIShortcutBar> FindBar(const TCHAR* Id)
	{
		const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(Id);
		return W ? SPersonalUIShortcutBar::FindIn(W->GetContent()) : nullptr;
	}
}

namespace PersonalUIShortcutBars
{
using PersonalUIShortcuts::FBook;
using PersonalUIShortcuts::FSlot;
using PersonalUIShortcuts::EKind;

const TCHAR* const MainId = TEXT("ShortcutBars");
const TCHAR* const AuxId = TEXT("AuxiliaryBar");

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Shortcut Bars %s"), *Text);
}

UACEClientSubsystem* Client()
{
	using namespace PersonalUIShortcutBarsData;
	return Hub().bTestClient ? Hub().TestClient : PersonalUIHud::Client();
}

UACEUIGameplayBinder* Binder()
{
	using namespace PersonalUIShortcutBarsData;
	return Hub().bTestClient ? Hub().TestBinder : PersonalUIHud::Binder();
}

void SetClientForTests(UACEClientSubsystem* InClient, UACEUIGameplayBinder* InBinder)
{
	using namespace PersonalUIShortcutBarsData;
	Hub().bTestClient = InClient != nullptr || InBinder != nullptr;
	Hub().TestClient = InClient;
	Hub().TestBinder = InBinder;
	Hub().NextWorld = 0.0;
}

void ResetForTests()
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	StopMacro(TEXT("test"));
	CloseMacroWindow(TEXT("test"));
	H.Book = FBook();
	H.Server.Empty();
	H.Player = 0;
	H.TestFolder.Empty();
	H.Unreadable.Empty();
	H.bTestCharacter = false;
	H.bTestClient = false;
	H.TestClient = nullptr;
	H.TestBinder = nullptr;
	H.UseEnv = nullptr;
	H.AuxEnv = nullptr;
	H.Notice.Empty();
	H.Options = FOptions();
	H.LiveOpacity.Reset();
	H.LiveFillBelow.Reset();
	H.NextWorld = 0.0;
	H.TestPressed.Reset();
	H.TestWorld.Reset();
	H.TestMarks.Reset();
	H.TestUses.Reset();
	H.ShownRows = 0;
	H.PulseHold.Reset();
	H.StopFlashUntil = 0.0;
	H.bPageElementDirty = true;
	H.TestAsk = nullptr;
	H.TestCooldownPlace = INDEX_NONE;
	H.TestCooldownEnd = 0.0;
	H.WorldSerial = 0;
	H.PassSerial = -1;
	H.RangeOut = 0;
	H.RangePage = INDEX_NONE;
	H.RangeWork = 0;
	H.RangeRepaints = 0;
	PersonalUIRange::ResetForTests();
	PersonalUIShortcutAuto::Reset();
	PersonalUIBuffSequence::Reset();
	PersonalUIRecovery::Reset();
}

// --- Options -----------------------------------------------------------------------------------------------------------------------

int32 Rows()
{
	return PersonalUIShortcutBarsData::Options().Rows;
}

void SetRows(int32 InRows)
{
	using namespace PersonalUIShortcutBarsData;
	const int32 R = PersonalUIShortcuts::ClampRows(InRows);
	WriteInt(TEXT("ShortcutBarRows"), R);
	Log(FString::Printf(TEXT("rows %d"), R));
	Redraw();
}

int32 Opacity()
{
	using namespace PersonalUIShortcutBarsData;
	return Hub().LiveOpacity.IsSet() ? Hub().LiveOpacity.GetValue() : Options().Opacity;
}

void SetOpacityLive(int32 Percent)
{
	using namespace PersonalUIShortcutBarsData;
	Hub().LiveOpacity = FMath::Clamp(Percent, MinOpacity, MaxOpacity);
	PersonalUIInterfaceLook::BumpOptionsRevision();
}

bool SaveOpacity()
{
	using namespace PersonalUIShortcutBarsData;
	const int32 V = Opacity();
	Hub().LiveOpacity.Reset();
	PersonalUIInterfaceLook::BumpOptionsRevision();
	if (V == Options().Opacity)
	{
		return false;
	}
	WriteInt(TEXT("ShortcutBarsOpacity"), V);
	Log(FString::Printf(TEXT("opacity %d%% (saved)"), V));
	return true;
}

float GroundAlpha()
{
	return float(Opacity()) / 100.f;
}

bool ShowAuxBar()
{
	return PersonalUIShortcutBarsData::Options().bAux;
}

void SetShowAuxBar(bool bShow)
{
	PersonalUIShortcutBarsData::WriteBool(TEXT("ShowAuxiliaryBar"), bShow);
	Log(FString::Printf(TEXT("Show Auxiliary Shortcut Menu %s"), bShow ? TEXT("on") : TEXT("off")));
}

// --- Shown or closed (after-merge build 3) ---------------------------------------------------------------------------------------

bool IsMenuShown()
{
	// Kept with the window's place (the desk's saved state for the character, UIHud.json); shown when none was set.
	const FPersonalUIWindowSaved* S = PersonalUIWindows::Desk().FindState(MainId);
	return !S || !S->bHidden;
}

void SetMenuShown(bool bShown, const TCHAR* Source)
{
	if (bShown == IsMenuShown())
	{
		Log(FString::Printf(TEXT("menu %s (%s): no change"), bShown ? TEXT("shown") : TEXT("closed"), Source));
		return;
	}
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	FPersonalUIWindowSaved S = D.FindState(MainId) ? *D.FindState(MainId) : FPersonalUIWindowSaved();
	S.bHidden = !bShown;
	D.SetSaved(MainId, &S);
	if (!bShown)
	{
		StopMacro(Source);
		PersonalUIBuffSequence::Stop(Source);
		PersonalUIWindows::Close(MainId, Source);
	}
	PersonalUIWindows::Save();
	// Shown: the next frame's tick opens it (SyncWindowsForTests) where it was.
	Log(FString::Printf(TEXT("menu %s (%s)"), bShown ? TEXT("shown") : TEXT("closed"), Source));
}

FKey ToggleCommand()
{
	return ACEInputBindings::Action(TEXT("personal.ShortcutBars.Toggle"));
}

// --- The Shortcut Menu's own scale ------------------------------------------------------------------------------------------------

int32 MenuScale()
{
	// Kept with the window's place (the desk's saved state for the character, UIHud.json); 100 when none was set.
	const FPersonalUIWindowSaved* S = PersonalUIWindows::Desk().FindState(MainId);
	const int32 V = S && S->Scale > 0 ? S->Scale : DefaultScale;
	return FMath::Clamp(V, MinScale, MaxScale);
}

int32 MenuPercentAt(int32 Step)
{
	return FMath::RoundToInt(float(Step) * float(MenuScale()) / 100.f);
}

int32 MenuPercent()
{
	return MenuPercentAt(PersonalUIScale::Step());
}

bool SetMenuScale(int32 Percent, const TCHAR* Source)
{
	const int32 V = FMath::Clamp(FMath::RoundToInt(float(Percent) / ScaleStep) * ScaleStep, MinScale, MaxScale);
	const int32 Before = MenuScale();
	if (V == Before)
	{
		Log(FString::Printf(TEXT("scale %d%% (%s): no change"), V, Source));
		return false;
	}
	FPersonalUIDesk& D = PersonalUIWindows::Desk();
	const bool bOpen = D.IsOpen(MainId);
	const FIntRect Old = bOpen ? D.Rect(MainId) : FIntRect();
	FPersonalUIWindowSaved S = D.FindState(MainId) ? *D.FindState(MainId) : FPersonalUIWindowSaved();
	S.Scale = V;
	D.SetSaved(MainId, &S);
	if (bOpen)
	{
		// The window keeps its bottom-left corner (and stays on screen: MoveTo keeps it there).
		const FIntPoint Size = D.Rect(MainId).Size();
		D.MoveTo(MainId, FIntPoint(Old.Min.X, Old.Max.Y - Size.Y));
	}
	PersonalUIWindows::Save();
	Redraw();
	Log(FString::Printf(TEXT("scale %d%% (was %d%%, %s): %s"), V, Before, Source, bOpen ? *PersonalUIWindows::Describe(MainId) : TEXT("not shown")));
	return true;
}

bool StepMenuScale(int32 Direction, const TCHAR* Source)
{
	return SetMenuScale(MenuScale() + (Direction < 0 ? -ScaleStep : ScaleStep), Source);
}

bool ShowTargetTimers()
{
	return PersonalUIShortcutBarsData::Options().bTimers;
}

void SetShowTargetTimers(bool bShow)
{
	PersonalUIShortcutBarsData::WriteBool(TEXT("ShowTargetEffectTimers"), bShow);
	Log(FString::Printf(TEXT("Show Target Effect Timers %s"), bShow ? TEXT("on") : TEXT("off")));
	Redraw();
}

bool ShowKeyLabels()
{
	return PersonalUIShortcutBarsData::Options().bKeyLabels;
}

void SetShowKeyLabels(bool bShow)
{
	PersonalUIShortcutBarsData::WriteBool(TEXT("ShowKeyLabels"), bShow);
	Log(FString::Printf(TEXT("Show Key Labels %s"), bShow ? TEXT("on") : TEXT("off")));
	Redraw();
}

bool HideBlankSlots()
{
	return PersonalUIShortcutBarsData::Options().bHideBlank;
}

void SetHideBlankSlots(bool bOn)
{
	PersonalUIShortcutBarsData::WriteBool(TEXT("HideBlankSlots"), bOn);
	Log(FString::Printf(TEXT("Hide Blank Slots %s"), bOn ? TEXT("on") : TEXT("off")));
	Redraw();
}

bool DisableDragging()
{
	return PersonalUIShortcutBarsData::Options().bNoDrag;
}

void SetDisableDragging(bool bOn)
{
	PersonalUIShortcutBarsData::WriteBool(TEXT("DisableDragging"), bOn);
	Log(FString::Printf(TEXT("Disable Dragging %s"), bOn ? TEXT("on") : TEXT("off")));
}

bool CooldownTimers()
{
	return PersonalUIShortcutBarsData::Options().bCooldowns;
}

void SetCooldownTimers(bool bOn)
{
	PersonalUIShortcutBarsData::WriteBool(TEXT("CooldownTimers"), bOn);
	Log(FString::Printf(TEXT("Cooldown Timers %s"), bOn ? TEXT("on") : TEXT("off")));
	Redraw();
}

bool RangeIndicator()
{
	return PersonalUIShortcutBarsData::Options().bRange;
}

void SetRangeIndicator(bool bOn)
{
	using namespace PersonalUIShortcutBarsData;
	WriteBool(TEXT("ShortcutRangeIndicator"), bOn);
	Log(FString::Printf(TEXT("Shortcut Range Indicator %s"), bOn ? TEXT("on") : TEXT("off")));
	if (!bOn)
	{
		// Off: every flag clears at once (the shaded slots repainted); on again, the next pass shades.
		SyncRange(FWorld());
	}
}

bool SetRangeDefault()
{
	if (RangeIndicator())
	{
		return false;
	}
	SetRangeIndicator(true);
	return true;
}

bool IsRangeOutAt(int32 Place)
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	return Place >= 0 && Place < PersonalUIShortcuts::Places && H.RangePage == H.Book.Page && (H.RangeOut & (uint64(1) << Place)) != 0
		&& RangeIndicator() && IsRangeKind(H.Book.Shown(Place).Kind);
}

int32 RangeWorkForTests()
{
	return PersonalUIShortcutBarsData::Hub().RangeWork;
}

int32 RangeRepaintsForTests()
{
	return PersonalUIShortcutBarsData::Hub().RangeRepaints;
}

FString DescribeRange()
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	const FWorld& W = H.TestWorld.IsSet() ? H.TestWorld.GetValue() : H.World;
	const PersonalUIRange::FFacts& F = W.Range;
	auto Mode = [](int32 M)
	{
		return M == int32(ACECombatMode::Magic) ? TEXT("magic") : M == int32(ACECombatMode::Melee) ? TEXT("melee") : M == int32(ACECombatMode::Missile) ? TEXT("missile")
			: M == int32(ACECombatMode::NonCombat) ? TEXT("peace") : TEXT("none");
	};
	auto Meters = [](float V) { return V < 0.f ? FString(TEXT("-")) : FString::Printf(TEXT("%.2f m"), V); };
	FString Text = FString::Printf(TEXT("range indicator %s; mode %s; target 0x%08X (%s); flat %s, with height %s, cylinder %s; Use Charge Attack %s; caster 0x%08X spell %d (%s, spellcraft %d); launcher 0x%08X (%s, velocity %.2f); quiet appraisals asked %d"),
		RangeIndicator() ? TEXT("on") : TEXT("off"), Mode(W.ConfirmedMode), uint32(W.Selected), W.bSelectedEnemy ? TEXT("enemy") : W.Selected ? TEXT("not an enemy") : TEXT("none"),
		*Meters(F.Flat), *Meters(F.Full), *Meters(F.Cylinder), F.bCharge ? TEXT("on") : TEXT("off"),
		uint32(F.Caster), F.CasterSpell, F.CasterItem.bKnown ? TEXT("known") : TEXT("not known"), F.CasterItem.Spellcraft,
		uint32(F.Launcher), F.LauncherItem.bKnown ? TEXT("known") : TEXT("not known"), F.LauncherItem.Velocity, PersonalUIRange::AskedCount());
	if (!F.bActive)
	{
		Text += TEXT("; no range work (option off, not a combat mode, or no enemy selected)");
	}
	else
	{
		auto Loc = [](const FACEPosition& P) { return FString::Printf(TEXT("0x%08X [%.3f %.3f %.3f]"), uint32(P.CellId), P.Location.X, P.Location.Y, P.Location.Z); };
		Text += FString::Printf(TEXT("\nplayer %s; target %s; target's feet %+.2f m; heights %.3f m, %.3f m"), *Loc(F.SelfAt), *Loc(F.TargetAt), F.Rise,
			F.SelfHeight, F.TargetHeight);
	}
	const uint64 Shown = ShownPlaces();
	UACEDatSubsystem* D = Dat();
	for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
	{
		const FSlot& S = H.Book.Shown(P);
		if ((Shown & (uint64(1) << P)) == 0 || !IsRangeKind(S.Kind))
		{
			continue;
		}
		const PersonalUIRange::FJudge J = PersonalUIRange::Judge(S, F, D);
		Text += FString::Printf(TEXT("\n  row %d slot %d %s: %s; flag %s"), PersonalUIShortcuts::RowOf(P) + 1, PersonalUIShortcuts::ColumnOf(P) + 1, *S.Title(),
			!J.bJudged ? *FString::Printf(TEXT("not judged (%s)"), *J.Why) : !J.bLimit ? *FString::Printf(TEXT("no limit, distance %s"), *Meters(J.Distance))
				: *FString::Printf(TEXT("limit %.2f m, distance %.2f m%s, %s"), J.Limit, J.Distance,
					J.bArc ? *FString::Printf(TEXT("; arc reach %.2f m, flat %.2f m"), J.Reach, J.Flat) : TEXT(""), J.bOut ? TEXT("out") : TEXT("in")),
			IsRangeOutAt(P) ? TEXT("red") : TEXT("clear"));
	}
	return Text;
}

int32 AutofillBelow()
{
	using namespace PersonalUIShortcutBarsData;
	return Hub().LiveFillBelow.IsSet() ? Hub().LiveFillBelow.GetValue() : Options().FillBelow;
}

void SetAutofillBelowLive(int32 Uses)
{
	PersonalUIShortcutBarsData::Hub().LiveFillBelow = FMath::Clamp(Uses, MinAutofillBelow, MaxAutofillBelow);
}

bool SaveAutofillBelow()
{
	using namespace PersonalUIShortcutBarsData;
	const int32 V = AutofillBelow();
	Hub().LiveFillBelow.Reset();
	if (V == Options().FillBelow)
	{
		return false;
	}
	WriteInt(TEXT("AutofillSpiritBelow"), V);
	Log(FString::Printf(TEXT("Autofill Spirit Below %d (saved)"), V));
	return true;
}

double ClockNow()
{
	return PersonalUIShortcutBarsData::MacroNow();
}

int32 CooldownSecondsLeft(double EndAt, double Now)
{
	return EndAt > Now ? FMath::CeilToInt(EndAt - Now) : 0;
}

double CooldownEndAt(int32 Place)
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	if (!CooldownTimers())
	{
		return 0.0;
	}
	if (H.TestCooldownPlace == Place && H.TestCooldownPage == H.Book.Page && H.TestCooldownEnd > 0.0)
	{
		return H.TestCooldownEnd;
	}
	const FSlot& S = H.Book.Shown(Place);
	// Items only; the cooldown that belongs to the slot is found in the cached ready pass. The Auto Buff and Summon build: a Summon slot's default essence's.
	return S.Kind == EKind::Item ? Ready(S).CooldownEnd : S.Kind == EKind::Summon ? Ready(PersonalUISummon::ItemSlotOf(S)).CooldownEnd : 0.0;
}

void SetTestCooldown(int32 Place, double Seconds)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	H.TestCooldownPage = H.Book.Page;
	H.TestCooldownPlace = Seconds > 0.0 ? Place : INDEX_NONE;
	H.TestCooldownEnd = Seconds > 0.0 ? MacroNow() + Seconds : 0.0;
	Log(Seconds > 0.0 ? FString::Printf(TEXT("test cooldown on %s: %.0f s"), *PlaceWords(Place), Seconds) : FString(TEXT("test cooldown ended")));
	Redraw();
}

// --- The book ----------------------------------------------------------------------------------------------------------------------

const FBook& Book()
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	if (H.SyncedFrame != GFrameCounter)
	{
		H.SyncedFrame = GFrameCounter;
		SyncCharacter();
	}
	return H.Book;
}

FString CharacterLabel()
{
	using namespace PersonalUIShortcutBarsData;
	return Hub().Server.IsEmpty() ? FString(TEXT("none")) : FString::Printf(TEXT("'%s' 0x%08X"), *Hub().Server, uint32(Hub().Player));
}

FString FilePath()
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	if (H.Server.IsEmpty())
	{
		return FString();
	}
	return (H.TestFolder.IsEmpty() ? PersonalUIShortcuts::Folder() : H.TestFolder) / PersonalUIShortcuts::FileName(H.Server, H.Player);
}

void SetFolderForTests(const FString& InFolder)
{
	PersonalUIShortcutBarsData::Hub().TestFolder = InFolder;
}

void SetCharacterForTests(const FString& Server, int32 PlayerGuid)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	H.bTestCharacter = !Server.IsEmpty();
	H.Server = Server;
	H.Player = PlayerGuid;
	FString Error;
	if (Server.IsEmpty() || !PersonalUIShortcuts::LoadFile(FilePath(), H.Book, Error))
	{
		H.Book = FBook();
	}
	H.Unreadable = Error.IsEmpty() ? FString() : FilePath();
	H.PlayedSaved = H.Book.Played;
	Redraw();
}

bool Bind(int32 Place, const FSlot& Slot, const TCHAR* Source, int32 Page)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	// Page lock: a page named (the macro window's) is written whatever page shows.
	const int32 Pg = Page == INDEX_NONE ? H.Book.Page : Page;
	if (!FBook::IsValid(Pg, Place) || H.Book.At(Pg, Place) == Slot)
	{
		return false;
	}
	// After-merge build 4a: a running macro whose slot gets something else is stopped.
	StopMacroOnPlace(Pg, Place, *FString::Printf(TEXT("its slot bound over, %s"), Source));
	// Automation build 3 step A: a slot put in a place never brings Autocast on (a copy keeps no right to it); it is switched on in the menu.
	FSlot New = Slot;
	New.bAutocast = false;
	New.bIdle = false;
	PersonalUIShortcuts::Set(H.Book, Pg, Place, New);
	Save();
	H.Notice.Empty();
	Log(FString::Printf(TEXT("%s: %s '%s' (%s)"), *PlaceWords(Place, Pg), PersonalUIShortcuts::KindName(Slot.Kind), *Slot.Title(), Source));
	Redraw();
	return true;
}

bool BindInPlace(int32 Place, const FSlot& Slot, const TCHAR* Source, int32 Page)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	const int32 Pg = Page == INDEX_NONE ? H.Book.Page : Page;
	if (!FBook::IsValid(Pg, Place))
	{
		return false;
	}
	// Automation build B: the macro window's Save Macro on a slot that holds a function: a slot of the same Autocast kind keeps its
	// Autocast and Buff While Idle (its own right, not a copy's); anything else is a bind.
	const FSlot Old = H.Book.At(Pg, Place);
	if (Old.Kind != Slot.Kind || PersonalUIShortcuts::AutoKindOf(Old) == PersonalUIShortcuts::EAutoKind::None || (!Old.bAutocast && !Old.bIdle))
	{
		return Bind(Place, Slot, Source, Pg);
	}
	FSlot New = Slot;
	New.bAutocast = Old.bAutocast;
	New.bIdle = Old.bAutocast && Old.bIdle;
	if (Old == New)
	{
		return false;
	}
	StopMacroOnPlace(Pg, Place, *FString::Printf(TEXT("its slot changed in place, %s"), Source));
	PersonalUIShortcuts::Set(H.Book, Pg, Place, New);
	Save();
	H.Notice.Empty();
	Log(FString::Printf(TEXT("%s: %s '%s' changed in place, Autocast %s, Buff While Idle %s (%s)"), *PlaceWords(Place, Pg), PersonalUIShortcuts::KindName(Slot.Kind), *Slot.Title(),
		New.bAutocast ? TEXT("kept on") : TEXT("off"), New.bIdle ? TEXT("kept on") : TEXT("off"), Source));
	Redraw();
	return true;
}

/** Clear Slot's code: a running macro on the slot stopped, the slot emptied. The final testing fixes: Clear Page runs it for every slot. */
static bool ClearPlace(int32 Place, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	if (!FBook::IsValid(H.Book.Page, Place) || H.Book.Shown(Place).IsEmpty())
	{
		return false;
	}
	const FString Was = H.Book.Shown(Place).Title();
	// After-merge build 4a: a running macro whose slot is cleared (dragged out, Clear Slot) is stopped.
	StopMacroOnPlace(H.Book.Page, Place, *FString::Printf(TEXT("its slot cleared, %s"), Source));
	PersonalUIShortcuts::Clear(H.Book, H.Book.Page, Place);
	Log(FString::Printf(TEXT("%s cleared ('%s' was there) (%s)"), *PlaceWords(Place), *Was, Source));
	return true;
}

bool Clear(int32 Place, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	if (!ClearPlace(Place, Source))
	{
		return false;
	}
	Save();
	Redraw();
	return true;
}

bool IsPageEmpty()
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	const FHub& H = Hub();
	for (int32 Place = 0; Place < PersonalUIShortcuts::Places; ++Place)
	{
		if (!H.Book.Shown(Place).IsEmpty())
		{
			return false;
		}
	}
	return true;
}

int32 ClearPage(const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	int32 Cleared = 0;
	for (int32 Place = 0; Place < PersonalUIShortcuts::Places; ++Place)
	{
		Cleared += ClearPlace(Place, Source) ? 1 : 0;
	}
	if (Cleared > 0)
	{
		Save();
		Redraw();
	}
	Log(FString::Printf(TEXT("Clear Page: page %d, %d slots cleared (%s)"), Hub().Book.Page + 1, Cleared, Source));
	return Cleared;
}

FPersonalUIConfirmForm ClearPageQuestion()
{
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("ClearPage");
	Form.Text = TEXT("Clear All Shortcut Slots?");
	Form.Buttons = {TEXT("Clear Page"), TEXT("Cancel")};
	Form.Cancel = TEXT("Cancel");
	return Form;
}

bool AskClearPage(const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	if (IsPageEmpty())
	{
		return false;
	}
	const FPersonalUIConfirmForm Form = ClearPageQuestion();
	// The page asked about: the answer clears it only while it is still the page shown.
	const int32 Page = Hub().Book.Page;
	const FString Why = Source;
	auto Answer = [Page, Why](const FString& Button)
	{
		Log(FString::Printf(TEXT("Clear Page question: %s"), *Button));
		if (Button == TEXT("Clear Page") && Hub().Book.Page == Page)
		{
			ClearPage(*Why);
		}
	};
	if (Hub().TestAsk)
	{
		return Hub().TestAsk(Form, Answer);
	}
	UACEClientSubsystem* C = Client();
	UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
	APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
	const bool bAsked = PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, Answer);
	Log(bAsked ? TEXT("Clear Page question asked") : TEXT("Clear Page question: could not be shown"));
	return bAsked;
}

bool SwapPlaces(int32 From, int32 To, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	if (!FBook::IsValid(H.Book.Page, From) || !FBook::IsValid(H.Book.Page, To) || From == To || H.Book.Shown(From) == H.Book.Shown(To))
	{
		return false;
	}
	// After-merge build 4a: another slot dropped onto the running macro's slot stops the macro.
	StopMacroOnPlace(H.Book.Page, To, *FString::Printf(TEXT("another slot dropped onto it, %s"), Source));
	// Automation build 3: a Buff Sequence slot moved away stops its sequence.
	if (PersonalUIBuffSequence::RunPage() == H.Book.Page && PersonalUIBuffSequence::RunPlace() == From)
	{
		PersonalUIBuffSequence::Stop(*FString::Printf(TEXT("its slot moved, %s"), Source));
	}
	PersonalUIShortcuts::Swap(H.Book, H.Book.Page, From, To);
	Save();
	// Fixes after build 3: a running macro's slot moved on its page takes the macro's shade along.
	if (IsMacroRunning() && H.MacroPage == H.Book.Page && H.MacroPlace == From)
	{
		H.MacroPlace = To;
	}
	Log(FString::Printf(TEXT("%s and %s swapped (%s)"), *PlaceWords(From), *PlaceWords(To), Source));
	Redraw();
	return true;
}

bool IsPageLocked()
{
	return IsMacroWindowOpen();
}

bool TurnPage(int32 Delta, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	// Page lock (gvbz, 2026-12-06): while the macro window is open the page stays (its Save writes to the page it was opened on).
	if (IsPageLocked())
	{
		Log(FString::Printf(TEXT("page stays %d: the macro window is open (%s %s)"), H.Book.Page + 1, Delta > 0 ? TEXT("next") : TEXT("previous"), Source));
		return false;
	}
	if (!PersonalUIShortcuts::TurnPage(H.Book, Delta))
	{
		return false;
	}
	Save();
	Log(FString::Printf(TEXT("page %d (%s %s)"), H.Book.Page + 1, Delta > 0 ? TEXT("next") : TEXT("previous"), Source));
	Redraw();
	return true;
}

bool SetPage(int32 Page, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	if (IsPageLocked() && Page != H.Book.Page)
	{
		Log(FString::Printf(TEXT("page stays %d: the macro window is open (page %d, %s)"), H.Book.Page + 1, Page + 1, Source));
		return false;
	}
	if (!PersonalUIShortcuts::SetPage(H.Book, Page))
	{
		return false;
	}
	Save();
	Log(FString::Printf(TEXT("page %d (%s)"), H.Book.Page + 1, Source));
	Redraw();
	return true;
}

bool BindItem(int32 Place, int32 Guid, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	UACEClientSubsystem* C = Client();
	const TOptional<FWorld>& TestWorld = Hub().TestWorld;
	const int32 Player = TestWorld.IsSet() ? TestWorld->Player : C ? C->GetPlayerGuid() : 0;
	// The main pack is the player's id: target self (the Action Deck's rule).
	if (Player && Guid == Player)
	{
		return Bind(Place, FSlot::MakeSelf(), Source);
	}
	FACEWorldObject Item;
	const FACEWorldObject* TestItem = TestWorld.IsSet() ? TestWorld->Inventory.FindByPredicate([Guid](const FACEWorldObject& O) { return O.Guid == Guid; }) : nullptr;
	// Fixes after build 4b: a worn item too (dragged from its equipment slot); nothing is sent, it stays worn.
	if (TestItem && IsBindable(*TestItem, Player, TestItem->ContainerId != 0))
	{
		Item = *TestItem;
	}
	else if (TestWorld.IsSet() || !C || !C->GetWorldObject(Guid, Item) || !IsBindable(Item, Player, C->IsOwnedInventoryItem(Item)))
	{
		ShowNotice(TEXT("Drag an item from your own inventory."));
		return false;
	}
	FSlot S;
	S.Kind = EKind::Item;
	S.Guid = Guid;
	S.ClassId = Item.WeenieClassId;
	S.Name = Item.Name;
	S.Icon = Item.IconId;
	S.Overlay = Item.IconOverlayId;
	S.Underlay = Item.IconUnderlayId;
	S.Effects = Item.UiEffects;
	S.ItemType = Item.ItemType;
	S.MaxStack = LargestStack(Item);
	return Bind(Place, S, Source);
}

bool IsBindable(const FACEWorldObject& Item, int32 Player, bool bInPacks)
{
	const bool bWorn = Player != 0 && Item.CurrentWieldedLocation != 0 && (Item.WielderId == Player || Item.ParentGuid == Player);
	return bInPacks || bWorn;
}

bool BindSpell(int32 Place, int32 SpellId, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	UACEClientSubsystem* C = Client();
	const TOptional<FWorld>& TestWorld = Hub().TestWorld;
	if (TestWorld.IsSet() ? !TestWorld->KnownSpells.Contains(SpellId) : (!C || !C->GetKnownSpells().Contains(SpellId)))
	{
		Log(FString::Printf(TEXT("spell %d is not known: not bound (%s)"), SpellId, Source));
		return false;
	}
	FString Name;
	int32 Icon = 0;
	SpellNameIcon(SpellId, Name, Icon);
	return Bind(Place, FSlot::MakeSpell(SpellId, Name, Icon), Source);
}

bool BindWand(int32 Place, const TCHAR* Source, int32 Page)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	H.NextWorld = 0.0;
	RefreshWorldIfDue();
	const FWorld& W = H.TestWorld.IsSet() ? H.TestWorld.GetValue() : H.World;
	FString Name;
	int32 Icon = 0;
	if (W.HeldCasterSpell)
	{
		SpellNameIcon(W.HeldCasterSpell, Name, Icon);
	}
	return Bind(Place, FSlot::MakeWand(W.HeldCasterSpell, Name, Icon), Source, Page);
}

bool BindBuffs(int32 Place, const TCHAR* Source)
{
	PersonalUIShortcutBarsData::SyncCharacter();
	return Bind(Place, FSlot::MakeBuffs(), Source);
}

bool BindChangers(const TCHAR* Source, int32 Page)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	const int32 Pg = Page == INDEX_NONE || !FBook::IsValid(Page, 0) ? H.Book.Page : Page;
	// The highest row showing (rows are counted from the bottom).
	const int32 Row = Rows() - 1;
	int32 Changed = 0;
	for (int32 E = 0; E < PersonalUIShortcutElements::Count; ++E)
	{
		const int32 Place = PersonalUIShortcuts::PlaceOf(Row, E);
		if (H.Book.At(Pg, Place) != FSlot::MakeChanger(E))
		{
			StopMacroOnPlace(Pg, Place, *FString::Printf(TEXT("its slot replaced by a changer, %s"), Source));
		}
		Changed += PersonalUIShortcuts::Set(H.Book, Pg, Place, FSlot::MakeChanger(E)) ? 1 : 0;
	}
	if (Changed)
	{
		Save();
	}
	Log(FString::Printf(TEXT("element changers on page %d, row %d, slots 1 to 7: %d changed (%s)"), Pg + 1, Row + 1, Changed, Source));
	Redraw();
	return Changed > 0;
}

FPersonalUIConfirmForm ChangerQuestion()
{
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("ElementChanger");
	Form.Text = TEXT("Replace slots 1 to 7 of the top row on this page?");
	Form.Buttons = {TEXT("Yes"), TEXT("No")};
	Form.Cancel = TEXT("No");
	return Form;
}

bool AskChangers(TFunction<void(bool bYes)> OnAnswer)
{
	using namespace PersonalUIShortcutBarsData;
	const FPersonalUIConfirmForm Form = ChangerQuestion();
	auto Answer = [OnAnswer](const FString& Button)
	{
		Log(FString::Printf(TEXT("element changer question: %s"), *Button));
		if (OnAnswer)
		{
			OnAnswer(Button == TEXT("Yes"));
		}
	};
	if (Hub().TestAsk)
	{
		return Hub().TestAsk(Form, Answer);
	}
	UACEClientSubsystem* C = Client();
	UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
	APlayerController* PC = GI ? GI->GetFirstLocalPlayerController() : nullptr;
	const bool bAsked = PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, Answer);
	Log(bAsked ? TEXT("element changer question asked") : TEXT("element changer question: could not be shown"));
	return bAsked;
}

void SetAskForTests(TFunction<bool(const FPersonalUIConfirmForm&, TFunction<void(const FString&)>)> Ask)
{
	PersonalUIShortcutBarsData::Hub().TestAsk = MoveTemp(Ask);
}

int32 UseChanger(int32 Element, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	const PersonalUIShortcutElements::FTable& T = PersonalUIShortcutElements::Table();
	int32 Switched = 0, Left = 0;
	for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
	{
		FSlot& S = H.Book.At(H.Book.Page, P);
		PersonalUIShortcutElements::FPlace Where;
		if (S.Kind != EKind::Spell || !PersonalUIShortcutElements::PlaceOf(T, S.Spell, Where))
		{
			continue;
		}
		const int32 To = PersonalUIShortcutElements::Counterpart(T, S.Spell, Element);
		if (!To)
		{
			// No spell of that form and level in this element: left as it is.
			++Left;
			continue;
		}
		if (To == S.Spell)
		{
			continue;
		}
		const PersonalUIShortcutElements::FSpellFacts* F = T.Facts.Find(To);
		S = FSlot::MakeSpell(To, F && !F->Name.IsEmpty() ? F->Name : FString::Printf(TEXT("Spell %d"), To), F ? int32(F->Icon) : 0);
		++Switched;
	}
	if (Switched)
	{
		Save();
	}
	Log(FString::Printf(TEXT("element changer %s on page %d (%s): %d switched, %d with none in that element%s"), PersonalUIShortcutElements::Name(Element),
		H.Book.Page + 1, Source, Switched, Left, T.IsEmpty() ? TEXT(" (no spell table yet)") : TEXT("")));
	Redraw();
	return Switched;
}

int32 PageElement()
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	const PersonalUIShortcutElements::FTable& T = PersonalUIShortcutElements::Table();
	if (H.bPageElementDirty || H.PageElementTable != T.Places.Num())
	{
		H.bPageElementDirty = false;
		H.PageElementTable = T.Places.Num();
		TArray<int32> Spells;
		for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
		{
			const FSlot& S = H.Book.Shown(P);
			if (S.Kind == EKind::Spell)
			{
				Spells.Add(S.Spell);
			}
		}
		H.PageElement = PersonalUIShortcutElements::CommonElement(T, Spells);
	}
	return H.PageElement;
}

bool SyncWandSlots(const FWorld& W)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	// With no caster held, or one with no spell, the slots keep the last spell they had (drawn not available).
	if (!W.HeldCaster || !W.HeldCasterSpell)
	{
		return false;
	}
	FString Name;
	int32 Icon = 0;
	bool bLooked = false;
	int32 Changed = 0;
	for (FSlot& S : H.Book.Slots)
	{
		if (S.Kind != EKind::Wand || S.Spell == W.HeldCasterSpell)
		{
			continue;
		}
		if (!bLooked)
		{
			SpellNameIcon(W.HeldCasterSpell, Name, Icon);
			bLooked = true;
		}
		S = FSlot::MakeWand(W.HeldCasterSpell, Name, Icon);
		++Changed;
	}
	if (!Changed)
	{
		return false;
	}
	Save();
	Log(FString::Printf(TEXT("wand slots: %d now cast '%s' (spell %d, caster 0x%08X)"), Changed, *Name, W.HeldCasterSpell, uint32(W.HeldCaster)));
	Redraw();
	return true;
}

bool SyncItemStacks(const FWorld& W)
{
	using namespace PersonalUIShortcutBarsData;
	int32 Changed = 0;
	for (FSlot& S : Hub().Book.Slots)
	{
		if (S.Kind != EKind::Item || S.MaxStack > 0)
		{
			continue;
		}
		if (const FACEWorldObject* Item = W.Inventory.FindByPredicate([&S](const FACEWorldObject& O) { return MatchesItem(S, O); }))
		{
			S.MaxStack = LargestStack(*Item);
			++Changed;
		}
	}
	if (!Changed)
	{
		return false;
	}
	Save();
	Log(FString::Printf(TEXT("item slots: the largest stack of %d now known"), Changed));
	Redraw();
	return true;
}

bool SyncSummonDefaults(const FWorld& W)
{
	using namespace PersonalUIShortcutBarsData;
	int32 Changed = 0;
	FHub& H = Hub();
	for (int32 I = 0; I < H.Book.Slots.Num(); ++I)
	{
		FSlot& S = H.Book.Slots[I];
		if (S.Kind != EKind::Summon)
		{
			continue;
		}
		// The default not carried or at 0 uses: the next carried essence with uses becomes the default (kept so).
		const int32 Next = PersonalUISummon::NextDefault(S.Essences, W);
		if (Next == INDEX_NONE)
		{
			continue;
		}
		const FString Before = S.Essences[0].Name;
		S.Essences = PersonalUISummon::Rotated(S.Essences, Next);
		++Changed;
		Log(FString::Printf(TEXT("Summon on page %d place %d: '%s' 0x%08X is the default now ('%s' not carried or at 0 uses)"), I / PersonalUIShortcuts::Places + 1,
			I % PersonalUIShortcuts::Places + 1, *S.Essences[0].Name, uint32(S.Essences[0].Guid), *Before));
	}
	if (!Changed)
	{
		return false;
	}
	Save();
	Redraw();
	return true;
}

int32 AddSpell(int32 SpellId, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	const int32 Place = PersonalUIShortcuts::FirstEmpty(Hub().Book, Hub().Book.Page, Rows());
	if (Place == INDEX_NONE)
	{
		ShowNotice(FullLine);
		return INDEX_NONE;
	}
	return BindSpell(Place, SpellId, Source) ? Place : INDEX_NONE;
}

// --- Readiness and use ---------------------------------------------------------------------------------------------------------------

const FWorld& CurrentWorld()
{
	return PersonalUIShortcutBarsData::WorldNow();
}

bool IsCarried(int32 Guid)
{
	return Guid != 0 && PersonalUIShortcutBarsData::WorldNow().Inventory.ContainsByPredicate([Guid](const FACEWorldObject& O) { return O.Guid == Guid; });
}

bool MatchesItem(const FSlot& S, const FACEWorldObject& I)
{
	return S.Kind == EKind::Item && (S.ClassId ? S.ClassId == I.WeenieClassId : S.Icon == I.IconId) && S.ItemType == I.ItemType
		&& S.Name.Equals(I.Name, ESearchCase::IgnoreCase);
}

FReady ReadyIn(const FSlot& S, const FWorld& W)
{
	// UACEActionDeckSubsystem::Refresh, slot by slot, in its words.
	FReady R;
	if (S.IsEmpty())
	{
		R.Reason = TEXT("Drag an inventory item or spell here.");
		return R;
	}
	if (!W.bInWorld)
	{
		return R;
	}
	if (S.Kind == EKind::Self)
	{
		R.Guid = W.Player;
		R.bReady = W.Player != 0;
		return R;
	}
	// A Summon slot as an item slot of its default essence.
	if (S.Kind == EKind::Summon)
	{
		if (S.Essences.IsEmpty())
		{
			R.Reason = TEXT("None available in your inventory.");
			return R;
		}
		return ReadyIn(PersonalUISummon::ItemSlotOf(S), W);
	}
	// Automation build C: a recovery slot is always available in the world (a press with its vital full does nothing).
	if (S.Kind == EKind::Macro || S.Kind == EKind::Changer || PersonalUIShortcuts::IsRecovery(S.Kind))
	{
		R.bReady = true;
		return R;
	}
	if (S.Kind == EKind::Wand)
	{
		// After-merge build 4a: the held caster's own spell; outside magic mode as a spell slot.
		if (!W.HeldCaster || !W.HeldCasterSpell)
		{
			R.Reason = W.HeldCaster ? NoCasterSpellLine : NoCasterLine;
			return R;
		}
		R.Guid = W.HeldCaster;
		R.Spell = W.HeldCasterSpell;
		if (W.ConfirmedMode != int32(ACECombatMode::Magic))
		{
			R.Reason = TEXT("Requires magic stance.");
			return R;
		}
	}
	else if (S.Kind == EKind::Item)
	{
		const FACEWorldObject* Best = nullptr;
		for (const FACEWorldObject& Item : W.Inventory)
		{
			if (!MatchesItem(S, Item))
			{
				continue;
			}
			const bool bKit = (Item.ObjectDescriptionFlags & 0x10000) != 0;
			if ((bKit || Item.MaxStructure > 0) && Item.Structure <= 0)
			{
				continue;
			}
			R.Count += FMath::Max(1, Item.StackSize);
			if (!Best || Item.Guid == S.Guid || (Best->Guid != S.Guid && uint32(Item.Guid) < uint32(Best->Guid)))
			{
				Best = &Item;
			}
		}
		if (!Best)
		{
			R.Reason = TEXT("None available in your inventory.");
			return R;
		}
		R.Guid = Best->Guid;
		// After-merge build 4a: the item's running cooldown (its shared cooldown id); it does not block the use.
		if (Best->CooldownId > 0)
		{
			if (const double* End = W.Cooldowns.Find(Best->CooldownId))
			{
				R.CooldownEnd = *End;
			}
		}
		if (W.Usable && !W.Usable(*Best))
		{
			R.Reason = TEXT("This item cannot be used.");
			return R;
		}
	}
	else if (S.Kind == EKind::Buffs)
	{
		// Automation build 3: a Buff Sequence, as a spell slot: not available outside magic mode. Automation build B: available in peace,
		// magic, melee and missile mode with a caster held or one of its Casting Items carried; with none, the notice of no casting item.
		const int32 Mode = PersonalUIBuffSequence::StartModeOf(W);
		if (!PersonalUIBuffSequence::IsCastMode(Mode))
		{
			R.Reason = Mode == 0 ? TEXT("Waiting for the current action.") : TEXT("Requires magic stance.");
			R.bBusy = Mode == 0;
			return R;
		}
		if (!PersonalUIBuffSequence::CasterFor(S, W))
		{
			R.Reason = PersonalUIBuffSequence::NoCasterLine;
			return R;
		}
	}
	else
	{
		const int32 Mode = S.Kind == EKind::Spell ? int32(ACECombatMode::Magic) : S.Kind == EKind::Melee ? int32(ACECombatMode::Melee) : int32(ACECombatMode::Missile);
		if (S.Kind == EKind::Spell && !W.KnownSpells.Contains(S.Spell))
		{
			R.Reason = TEXT("This spell is not known.");
			return R;
		}
		if (W.ConfirmedMode != Mode)
		{
			R.Reason = Mode == int32(ACECombatMode::Magic) ? TEXT("Requires magic stance.") : Mode == int32(ACECombatMode::Melee) ? TEXT("Requires melee stance.")
				: TEXT("Requires missile stance.");
			return R;
		}
	}
	if (W.bDead)
	{
		R.Reason = TEXT("Cannot act while dead.");
		return R;
	}
	if (W.bBusy)
	{
		R.Reason = TEXT("Waiting for the current action.");
		R.bBusy = true;
		return R;
	}
	R.bReady = true;
	return R;
}

FWorld WorldFrom(UACEClientSubsystem* C)
{
	FWorld W;
	const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
	if (!Session || C->GetSessionState() != EACESessionState::InWorld)
	{
		return W;
	}
	W.bInWorld = true;
	W.Player = C->GetPlayerGuid();
	const TMap<int32, FACEWorldObject>& Objects = Session->GetWorldObjects();
	const TArray<int32> Offered = C->GetTradeSelfItems();
	for (const TPair<int32, FACEWorldObject>& Pair : Objects)
	{
		if (ACELedger::IsOwned(Pair.Value, W.Player, Objects) && !Offered.Contains(Pair.Key))
		{
			W.Inventory.Add(Pair.Value);
		}
	}
	W.KnownSpells = C->GetKnownSpells();
	for (const int32 Mode : {int32(ACECombatMode::Magic), int32(ACECombatMode::Melee), int32(ACECombatMode::Missile), int32(ACECombatMode::NonCombat)})
	{
		if (Session->IsCombatModeConfirmed(Mode))
		{
			W.ConfirmedMode = Mode;
		}
	}
	// The swap's fix: the client's own mode and the server's last CombatMode property (PersonalUIShortcutAuto::InPeace).
	W.Mode = Session->GetPlayerVitals().CombatMode;
	W.ServerMode = Session->GetPlayerVitals().StatQualityInts.FindRef(40);
	// After-merge build 4a: the held caster, as retail's endowment icon finds it (the binder's rule), with or without a spell.
	for (const TPair<int32, FACEWorldObject>& Pair : Objects)
	{
		const FACEWorldObject& Obj = Pair.Value;
		if ((Obj.ItemType & ACEItemType::Caster) == 0)
		{
			continue;
		}
		const bool bOurs = Obj.WielderId == W.Player || Obj.ParentGuid == W.Player;
		const bool bHeldSlot = (Obj.CurrentWieldedLocation & ACEEquipMask::Held) != 0 || (Obj.ParentGuid == W.Player && (Obj.ValidLocations & ACEEquipMask::Held) != 0);
		if (bOurs && bHeldSlot)
		{
			W.HeldCaster = Obj.Guid;
			W.HeldCasterSpell = Obj.SpellDID;
			break;
		}
	}
	// After-merge build 4a: the running cooldowns (enchantments 0x8000 + the cooldown id), when each ends on the hub's clock.
	for (const FACEActiveEnchantment& E : C->GetActiveEnchantments(true))
	{
		if (!E.bCooldown || E.SpellId <= 0x8000)
		{
			continue;
		}
		// As the client's own cooldown display (FACESession::GetItemCooldownPhase): the server's start is an offset at receipt.
		const double End = E.ReceivedAt + double(E.Duration) + double(E.StartTime);
		if (FMath::IsFinite(End) && End > FPlatformTime::Seconds())
		{
			double& Kept = W.Cooldowns.FindOrAdd(E.SpellId - 0x8000);
			Kept = FMath::Max(Kept, End);
		}
	}
	W.bDead = C->GetPlayerVitalsView().Health <= 0;
	W.bSwapPending = Session->IsEquipmentSwapPending();
	// After-merge build 4b: the player's own pet (as Thwargle's automation finds it; a despawned one lingers until its delete).
	for (const TPair<int32, FACEWorldObject>& Pair : Objects)
	{
		const FACEWorldObject& Obj = Pair.Value;
		if (Obj.PetOwnerId == W.Player && (Obj.ItemType & ACEItemType::Creature) && !Obj.IsCorpse() && Obj.IsSelectableWorldObject())
		{
			W.bPetOut = true;
			break;
		}
	}
	W.bBusy = C->IsUseBusy() || W.bSwapPending;
	// Automation build 3: the selected object, for the essence's Autocast.
	if (const FACESelectedObject& Selected = Session->GetSelectedObject(); Selected.bValid && Selected.Guid != 0)
	{
		W.Selected = Selected.Guid;
		if (const FACEWorldObject* Object = Objects.Find(Selected.Guid))
		{
			W.bSelectedEnemy = PersonalCreatureWatch::IsMonster(*Object, W.Player);
		}
		if (const PersonalCreatureWatch::FMark* Mark = PersonalCreatureWatch::FindMark(Selected.Guid))
		{
			W.SelectedAttackAt = Mark->LastAttack;
		}
	}
	// The range facts, only with Shortcut Range Indicator on, in a combat mode and with an enemy selected.
	const bool bCombat = W.ConfirmedMode == int32(ACECombatMode::Magic) || W.ConfirmedMode == int32(ACECombatMode::Melee) || W.ConfirmedMode == int32(ACECombatMode::Missile);
	const FACEWorldObject* Target = W.bSelectedEnemy && bCombat && RangeIndicator() ? Objects.Find(W.Selected) : nullptr;
	const FACEPosition Self = C->GetPlayerPosition();
	if (Target && Target->bHasPosition && Self.IsValid())
	{
		PersonalUIRange::FFacts& F = W.Range;
		F.bActive = true;
		F.Mode = W.ConfirmedMode;
		F.Target = W.Selected;
		F.SelfAt = Self;
		F.TargetAt = Target->Position;
		// Center to center (the objects' origins, as the server's Location): without height for a spell, with it for a missile.
		const FVector From = Self.ToUnrealLocation(), To = Target->Position.ToUnrealLocation();
		F.Flat = float(FVector::Dist2D(From, To) / 100.0);
		F.Full = float(FVector::Dist(From, To) / 100.0);
		// The missile arc (fix 2026-12-13): the target's feet above the character's, and both setup heights x scale (as the server's PartArray).
		F.Rise = float((To.Z - From.Z) / 100.0);
		if (UACEDatSubsystem* D = PersonalUIShortcutBarsData::Dat())
		{
			auto HeightOf = [D](const FACEWorldObject* Obj)
			{
				float StepUp = 0.f, Height = 0.f, Radius = 0.f;
				uint32 Animation = 0;
				return Obj && Obj->SetupId && D->TryGetSetupPhysics(uint32(Obj->SetupId), StepUp, Height, Radius, Animation) ? Height * Obj->GetValidObjectScale() : -1.f;
			};
			F.SelfHeight = HeightOf(Objects.Find(W.Player));
			F.TargetHeight = HeightOf(Target);
		}
		F.bCharge = Session->IsCharacterOptionSet(PersonalUIRange::UseChargeAttackOption);
		if (F.Mode == int32(ACECombatMode::Melee))
		{
			// The retail cylinder distance (edge to edge), Thwargle's public GetUseCylinderDistanceCm.
			const UGameInstance* GI = C->GetGameInstance();
			if (const AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr)
			{
				const float Scale = PC->WorldScale > 0.f ? PC->WorldScale : 100.f;
				F.Cylinder = PC->GetUseCylinderDistanceCm(*Target, Self.ToUnrealLocation(Scale), Target->Position.ToUnrealLocation(Scale)) / Scale;
			}
		}
		for (const FACESkillInfo& Skill : Session->GetPlayerVitals().Skills)
		{
			if (Skill.SkillId == 31 || Skill.SkillId == 32 || Skill.SkillId == 33 || Skill.SkillId == 34 || Skill.SkillId == 43)
			{
				F.Spellbook.Add(Skill.SkillId, Skill.InitLevel + Skill.Ranks);
				F.Buffed.Add(Skill.SkillId, Skill.Current);
			}
		}
		// The held item's MaximumVelocity or ItemSpellcraft: the item database's details, or one quiet appraisal (as the Global Inventory window).
		auto Ask = [C](int32 Guid)
		{
			PersonalUIAuto::MarkQuiet(Guid, FPlatformTime::Seconds());
			C->RequestBackgroundAppraisal(Guid);
		};
		if (F.Mode == int32(ACECombatMode::Magic) && W.HeldCaster)
		{
			F.Caster = W.HeldCaster;
			F.CasterSpell = W.HeldCasterSpell;
			F.CasterItem = PersonalUIRange::HeldItem(F.Caster, Session, Ask);
		}
		if (F.Mode == int32(ACECombatMode::Missile))
		{
			for (const TPair<int32, FACEWorldObject>& Pair : Objects)
			{
				if (Pair.Value.WielderId == W.Player && (Pair.Value.CurrentWieldedLocation & ACEEquipMask::MissileWeapon) != 0)
				{
					F.Launcher = Pair.Key;
					F.LauncherItem = PersonalUIRange::HeldItem(F.Launcher, Session, Ask);
					break;
				}
			}
		}
	}
	const int32 Player = W.Player;
	W.Usable = [Player](const FACEWorldObject& Item) { return ACEInventoryRules::DetermineOwnedUse(Item, Player) != EACEOwnedItemUse::None; };
	return W;
}

FReady Ready(const FSlot& Slot)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	if (H.TestWorld.IsSet())
	{
		return ReadyIn(Slot, H.TestWorld.GetValue());
	}
	RefreshWorldIfDue();
	return ReadyIn(Slot, H.World);
}

void SetWorldForTests(TOptional<FWorld> World)
{
	using namespace PersonalUIShortcutBarsData;
	Hub().TestWorld = MoveTemp(World);
	++Hub().WorldSerial;
	if (Hub().TestWorld.IsSet())
	{
		SyncWandSlots(Hub().TestWorld.GetValue());
		SyncItemStacks(Hub().TestWorld.GetValue());
		SyncSummonDefaults(Hub().TestWorld.GetValue());
		PersonalUIShortcutAuto::ReadMarks(Hub().Book, Hub().TestWorld.GetValue());
	}
	// The range flags follow the test's world (none: cleared).
	SyncRange(Hub().TestWorld.IsSet() ? Hub().TestWorld.GetValue() : FWorld());
	Redraw();
}

void RunPassForTests()
{
	PersonalUIShortcutBarsData::PassStep(true);
}

void SetUseEnvForTests(const FUseEnv* Env)
{
	PersonalUIShortcutBarsData::Hub().UseEnv = Env;
}

const FUseEnv& UseCalls()
{
	return PersonalUIShortcutBarsData::UseEnv();
}

void Notice(const FString& Line)
{
	PersonalUIShortcutBarsData::ShowNotice(Line);
}

FString LastNotice()
{
	return PersonalUIShortcutBarsData::Hub().Notice;
}

bool Use(int32 Place, const TCHAR* Source)
{
	return UseAt(PersonalUIShortcutBarsData::Hub().Book.Page, Place, Source);
}

bool UseAt(int32 Page, int32 Place, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	SyncCharacter();
	// Automation build B tabs: used also while the macro window is open (it blocks nothing).
	if (!FBook::IsValid(Page, Place))
	{
		return false;
	}
	const FSlot S = H.Book.At(Page, Place);
	if (S.IsEmpty())
	{
		// An empty slot's key does nothing.
		return false;
	}
	// Automation build 3: while a Buff Sequence runs, the character does nothing else from the Shortcut Menu: no slot press is taken.
	// Its own slot stops it, as a running macro's does (its key with the red flash; a click's press in the slot widget). Automation build
	// B: the way to the run (peace mode, the casting item's wield, magic mode) as the run.
	// Automation build C: a recovery slot's press is taken (recovery acts between the run's spells).
	if (PersonalUIBuffSequence::IsBusy() && !PersonalUIShortcuts::IsRecovery(S.Kind))
	{
		if (S.Kind == EKind::Buffs && Page == PersonalUIBuffSequence::RunPage() && Place == PersonalUIBuffSequence::RunPlace())
		{
			PersonalUIBuffSequence::Stop(*FString::Printf(TEXT("its slot, %s"), Source), true);
			if (FCString::Strcmp(Source, TEXT("click")) != 0)
			{
				H.StopFlashPage = Page;
				H.StopFlashPlace = Place;
				H.StopFlashUntil = MacroNow() + StopFlashSeconds;
			}
			return true;
		}
		Log(FString::Printf(TEXT("use %s '%s' (%s): not taken, an Auto Buff run is under way"), *PlaceWords(Place), *S.Title(), Source));
		return false;
	}
	// Fixes after build 3: the running macro's own slot stops it (its key; a click's press since after-merge build 4a, in the slot widget); it
	// does not start again.
	if (S.Kind == EKind::Macro && Page == H.Book.Page && RunningMacroPlace() == Place)
	{
		StopMacro(*FString::Printf(TEXT("its slot, %s"), Source));
		if (FCString::Strcmp(Source, TEXT("click")) != 0)
		{
			H.StopFlashPage = H.Book.Page;
			H.StopFlashPlace = Place;
			H.StopFlashUntil = MacroNow() + StopFlashSeconds;
		}
		return true;
	}
	UACEClientSubsystem* C = Client();
	if (!H.UseEnv)
	{
		if (!C || C->GetSessionState() != EACESessionState::InWorld)
		{
			return false;
		}
		const UGameInstance* GI = C->GetGameInstance();
		const AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
		if (PC && (PC->IsWorldTransitionActive() || PC->IsVRActive()))
		{
			return false;
		}
	}
	H.NextWorld = 0.0;
	const FReady R = Ready(S);
	Log(FString::Printf(TEXT("use %s '%s' (%s): %s"), *PlaceWords(Place), *S.Title(), Source, R.bReady ? TEXT("ready") : *FString::Printf(TEXT("not ready (%s)"), *R.Reason)));
	// Fix round B (gvbz, 2026-12-03): while a use is pending, a slot that holds an item, clicked or used by its key, is that use's target
	// (asked before the readiness rules: a target need not be usable itself). A slot of another kind is as before.
	if (S.Kind == EKind::Item && R.Guid != 0 && UseEnv().UseTarget && UseEnv().UseTarget(R.Guid))
	{
		Log(FString::Printf(TEXT("%s: the pending use's target 0x%08X"), *PlaceWords(Place), uint32(R.Guid)));
		H.Notice.Empty();
		return true;
	}
	// The swap's fix: while the peace-first sequence runs (a mode request of its own not yet answered included), a weapon slot's press
	// does not take the old path: it is kept and run after the sequence, or dropped when it is for the launcher coming in. Also while
	// the sequence's own swap is pending (the busy refusal). Any other slot is used as always.
	if (S.Kind == EKind::Item && R.Guid != 0 && (R.bReady || R.bBusy))
	{
		const FACEWorldObject* Pressed = PersonalUIShortcutAuto::Find(H.TestWorld.IsSet() ? H.TestWorld.GetValue() : H.World, R.Guid);
		if (Pressed && PersonalUIShortcutAuto::KeepPress(Page, Place, *Pressed))
		{
			H.Notice.Empty();
			return true;
		}
	}
	if (!R.bReady)
	{
		ShowNotice(R.Reason);
		return false;
	}
	const FUseEnv& E = UseEnv();
	switch (S.Kind)
	{
	case EKind::Macro:
	{
		if (IsMacroRunning())
		{
			ShowNotice(TEXT("A macro is already running. Stop it before starting another."));
			return false;
		}
		FString Error;
		TArray<FMacroStep> Steps;
		if (!ParseMacro(S.MacroText, Steps, Error))
		{
			ShowNotice(Error);
			return false;
		}
		H.MacroSteps = Steps;
		H.MacroStep = 0;
		H.MacroPlayer = C ? C->GetPlayerGuid() : 0;
		H.MacroServer = C ? C->GetServerName() : FString();
		H.MacroSession = C ? C->GetSession() : nullptr;
		H.MacroSpacingMs = S.MacroDelayMs;
		H.MacroName = S.Name;
		H.MacroPage = Page;
		H.MacroPlace = Place;
		H.MacroDue = MacroNow();
		Log(FString::Printf(TEXT("macro '%s' started (%d steps, %d ms between commands)"), *S.Name, Steps.Num(), S.MacroDelayMs));
		// Fixes after build 3: the start shows in the notices at the top of the screen, where "Macro complete." shows. LastNotice stays
		// the reason a use could not be done, so it is empty again after it.
		ShowNotice(FString::Printf(TEXT("Macro: %s · running"), *S.Name));
		H.Notice.Empty();
		AdvanceMacro(H.MacroDue);
		Redraw();
		return true;
	}
	case EKind::Self:
		if (E.TargetSelf)
		{
			E.TargetSelf();
		}
		break;
	case EKind::Spell:
		if (!E.CastSpell || !E.CastSpell(S.Spell))
		{
			ShowNotice(TEXT("Select a valid target for this spell."));
			return false;
		}
		break;
	case EKind::Wand:
		// After-merge build 4a: the held caster's spell, through the caster.
		if (!E.CastWith || !E.CastWith(R.Spell, R.Guid))
		{
			ShowNotice(TEXT("Select a valid target for this spell."));
			return false;
		}
		break;
	case EKind::Item:
	{
		FACEWorldObject Item;
		const FACEWorldObject* TestItem = H.TestWorld.IsSet() ? H.TestWorld->Inventory.FindByPredicate([&R](const FACEWorldObject& O) { return O.Guid == R.Guid; }) : nullptr;
		const bool bFound = TestItem ? (Item = *TestItem, true) : C && C->GetWorldObject(R.Guid, Item);
		if (bFound && (Item.ObjectDescriptionFlags & 0x10000))
		{
			if (!E.UseKit || !E.UseKit(R.Guid))
			{
				ShowNotice(TEXT("No valid healing target."));
				return false;
			}
		}
		else if (bFound && PersonalUIShortcutAuto::TakeItemUse(H.Book, Page, Place, Rows(), Item, H.TestWorld.IsSet() ? H.TestWorld.GetValue() : H.World, H.WorldSerial,
			MacroNow()))
		{
			// Fix round B and the swap's fix: a launcher in a combat mode while another launcher is held or ammunition of another kind
			// is worn: the peace-first sequence has the use (PersonalUIShortcutAuto, driven by the pass); nothing else is sent for this press.
		}
		else if (E.UseItem)
		{
			E.UseItem(R.Guid);
			// After-merge build 4b: a missile weapon wielded from here takes the ammunition above it once its swap has ended (the pass).
			if (bFound)
			{
				PersonalUIShortcutAuto::ItemUsed(H.Book, Page, Place, Rows(), Item, H.TestWorld.IsSet() ? H.TestWorld.GetValue() : H.World,
					H.WorldSerial, MacroNow());
			}
		}
		break;
	}
	case EKind::Changer:
		UseChanger(S.Element, Source);
		break;
	case EKind::Summon:
		// The default essence, as its item slot's use.
		if (E.UseItem)
		{
			E.UseItem(R.Guid);
		}
		break;
	case EKind::Buffs:
	{
		// Auto Buff: its run (the planner's, then Additional Spells and Items); Auto Buff fixes: all of it, due or not; with
		// nothing to cast it does nothing and shows nothing. Automation build B: from any mode a run can start from, with a caster held or one of its Casting Items wielded for it.
		const FWorld& World = H.TestWorld.IsSet() ? H.TestWorld.GetValue() : H.World;
		const TArray<int32> Spells = PersonalUIBuffSequence::PressList(H.Book, Page, Place, World, MacroNow());
		H.Notice.Empty();
		const PersonalUIBuffSequence::EBegin Began = PersonalUIBuffSequence::Begin(H.Book, Page, Place, Spells, World, false, MacroNow());
		if (Began == PersonalUIBuffSequence::EBegin::NoCaster)
		{
			ShowNotice(PersonalUIBuffSequence::NoCasterLine);
			return false;
		}
		return Began == PersonalUIBuffSequence::EBegin::Started || Began == PersonalUIBuffSequence::EBegin::Preparing;
	}
	case EKind::Melee:
	case EKind::Missile:
		if (E.Attack)
		{
			E.Attack(S.Height);
		}
		break;
	case EKind::HealthRecovery:
	case EKind::StaminaRecovery:
	case EKind::ManaRecovery:
	{
		// Automation build C: one action for its vital whatever the thresholds, unless the vital is full (PersonalUIRecovery::Press).
		const FWorld& World = H.TestWorld.IsSet() ? H.TestWorld.GetValue() : H.World;
		H.Notice.Empty();
		return PersonalUIRecovery::Press(H.Book, Page, Place, World, MacroNow());
	}
	default:
		return false;
	}
	H.Notice.Empty();
	return true;
}

// --- After-merge build 4b: a summoning essence's slot ---------------------------------------------------------------------------------

FEssenceMarks EssenceMarksAt(int32 Place)
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	FEssenceMarks M;
	if (!FBook::IsValid(H.Book.Page, Place))
	{
		return M;
	}
	if (H.TestMarks.IsSet() && Place == PersonalUIShortcuts::PlaceOf(0, 0))
	{
		return H.TestMarks.GetValue();
	}
	const FSlot& S = H.Book.Shown(Place);
	if (PersonalUIShortcuts::IsRecovery(S.Kind))
	{
		// Automation build C: a recovery slot's Autocast: the turning arrow, always green.
		M.bCast = S.bAutocast;
		return M;
	}
	if (S.Kind == EKind::Buffs)
	{
		// Automation build 3: a Buff Sequence's Autocast: the same arrow, green in magic mode with a caster held, red otherwise.
		// Second changes: green in peace mode with a caster held too (the slot can cast by itself there); step A: Buff While Idle or not.
		M.bCast = S.bAutocast && PersonalUIBuffSequence::IsGreenNow();
		M.bPaused = S.bAutocast && !M.bCast;
		// Automation build 3 changes: Buff While Idle's figure, whatever the mode.
		M.bIdle = S.bAutocast && S.bIdle;
		return M;
	}
	// Summon's marks (a plain essence slot has none).
	if (S.Kind != EKind::Summon)
	{
		return M;
	}
	const bool bPeace = PersonalUIShortcutAuto::IsPeace();
	M.bCast = S.bAutocast && !bPeace;
	M.bPaused = S.bAutocast && bPeace;
	M.bFill = S.bAutofill;
	return M;
}

void SetTestEssenceMarks(TOptional<FEssenceMarks> Marks)
{
	using namespace PersonalUIShortcutBarsData;
	Hub().TestMarks = Marks;
	Log(Marks.IsSet() ? FString::Printf(TEXT("test essence marks on slot 1 of row 1:%s%s%s%s"), Marks->bCast ? TEXT(" cast") : TEXT(""), Marks->bPaused ? TEXT(" paused") : TEXT(""),
		Marks->bFill ? TEXT(" fill") : TEXT(""), Marks->bIdle ? TEXT(" idle") : TEXT("")) : FString(TEXT("test essence marks ended")));
	Redraw();
}

bool IsEssenceAt(int32 Place)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	const FHub& H = Hub();
	return FBook::IsValid(H.Book.Page, Place) && PersonalUIShortcutAuto::IsEssenceSlot(H.Book.Shown(Place), WorldNow());
}

int32 UsesShownAt(int32 Place)
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	if (const int32* Test = H.TestUses.Find(Place))
	{
		return *Test;
	}
	return FBook::IsValid(H.Book.Page, Place) ? PersonalUIShortcutAuto::UsesShown(H.Book.Page, Place) : -1;
}

FLinearColor UsesInk(int32 Uses)
{
	if (Uses >= 5)
	{
		return PersonalUIText::Ink();
	}
	// The burden bar's yellow and red (PersonalUIBackpackPage.cpp, the burden meter's zones).
	return Uses >= 2 ? FLinearColor::FromSRGBColor(FColor(0xD9, 0xA5, 0x20)) : FLinearColor::FromSRGBColor(FColor(0xBC, 0x1C, 0x03));
}

void SetTestUses(const TMap<int32, int32>& Uses)
{
	using namespace PersonalUIShortcutBarsData;
	Hub().TestUses = Uses;
	Log(Uses.IsEmpty() ? FString(TEXT("test uses ended")) : FString::Printf(TEXT("test uses on %d place(s)"), Uses.Num()));
	Redraw();
}

bool IsEssenceShownAt(int32 Place)
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	return FBook::IsValid(H.Book.Page, Place) && PersonalUIShortcutAuto::IsEssenceShown(H.Book.Page, Place);
}

bool SetEssenceRow(int32 Page, int32 Place, bool bAutocastRow, bool bOn, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	// A Summon slot's Autocast and Autofill Spirit.
	if (!FBook::IsValid(Page, Place) || H.Book.At(Page, Place).Kind != EKind::Summon)
	{
		return false;
	}
	FSlot& S = H.Book.At(Page, Place);
	bool& Flag = bAutocastRow ? S.bAutocast : S.bAutofill;
	if (Flag == bOn)
	{
		return false;
	}
	if (bAutocastRow && bOn && IsAutocastTaken(Page, Place))
	{
		// Automation build 3 step A (gvbz, 2026-12-06): one Summon slot with Autocast; it no longer moves here from the one that has it.
		Log(FString::Printf(TEXT("Autocast not available on page %d, row %d, place %d: another Summon slot has it (%s)"), Page + 1,
			PersonalUIShortcuts::RowOf(Place) + 1, PersonalUIShortcuts::ColumnOf(Place) + 1, Source));
		return false;
	}
	Flag = bOn;
	if (!bAutocastRow)
	{
		// Switched off and on, the notice of no spirit may show again.
		PersonalUIShortcutAuto::RowSwitched(Page, Place);
	}
	Save();
	Log(FString::Printf(TEXT("%s %s on page %d, row %d, place %d '%s' (%s)"), bAutocastRow ? PersonalUIShortcutAuto::AutocastRow : PersonalUIShortcutAuto::AutofillRow,
		bOn ? TEXT("on") : TEXT("off"), Page + 1, PersonalUIShortcuts::RowOf(Place) + 1, PersonalUIShortcuts::ColumnOf(Place) + 1, *S.Title(), Source));
	Redraw();
	return true;
}

bool SetBuffsAutocast(int32 Page, int32 Place, bool bOn, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	// Automation build C: a recovery slot's Autocast too (one per recovery function and character).
	if (!FBook::IsValid(Page, Place) || (H.Book.At(Page, Place).Kind != EKind::Buffs && !PersonalUIShortcuts::IsRecovery(H.Book.At(Page, Place).Kind))
		|| H.Book.At(Page, Place).bAutocast == bOn)
	{
		return false;
	}
	const FString Title = H.Book.At(Page, Place).Title();
	if (bOn && IsAutocastTaken(Page, Place))
	{
		// Automation build 3 step A (gvbz, 2026-12-06): one Buff Sequence slot with Autocast per character (two would fight each other).
		Log(FString::Printf(TEXT("%s not available on page %d, row %d, place %d '%s': another %s slot has it (%s)"), PersonalUIBuffSequence::AutocastRow,
			Page + 1, PersonalUIShortcuts::RowOf(Place) + 1, PersonalUIShortcuts::ColumnOf(Place) + 1, *Title, *Title, Source));
		return false;
	}
	H.Book.At(Page, Place).bAutocast = bOn;
	if (!bOn)
	{
		// Automation build 3 changes: Buff While Idle goes off with it.
		H.Book.At(Page, Place).bIdle = false;
	}
	Save();
	Log(FString::Printf(TEXT("%s %s on page %d, row %d, place %d '%s' (%s)"), PersonalUIBuffSequence::AutocastRow, bOn ? TEXT("on") : TEXT("off"), Page + 1,
		PersonalUIShortcuts::RowOf(Place) + 1, PersonalUIShortcuts::ColumnOf(Place) + 1, *Title, Source));
	Redraw();
	return true;
}

bool SetBuffsIdle(int32 Page, int32 Place, bool bOn, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	SyncCharacter();
	FHub& H = Hub();
	if (!FBook::IsValid(Page, Place) || H.Book.At(Page, Place).Kind != EKind::Buffs || H.Book.At(Page, Place).bIdle == bOn || (bOn && !H.Book.At(Page, Place).bAutocast))
	{
		return false;
	}
	H.Book.At(Page, Place).bIdle = bOn;
	Save();
	Log(FString::Printf(TEXT("%s %s on page %d, row %d, place %d 'Auto Buff' (%s)"), PersonalUIBuffSequence::IdleRow, bOn ? TEXT("on") : TEXT("off"), Page + 1,
		PersonalUIShortcuts::RowOf(Place) + 1, PersonalUIShortcuts::ColumnOf(Place) + 1, Source));
	Redraw();
	return true;
}

double PlayedSeconds()
{
	return PersonalUIShortcutBarsData::Hub().Book.Played;
}

void AdvancePlayed(double Seconds)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	H.Book.Played += FMath::Max(0.0, Seconds);
	if (H.Book.Played - H.PlayedSaved < 60.0)
	{
		return;
	}
	// Once in 60 played seconds: written again only while an item spell that has not ended is tracked.
	H.PlayedSaved = H.Book.Played;
	bool bTracked = false;
	for (const TPair<int32, double>& Pair : H.Book.ItemEnds)
	{
		bTracked |= Pair.Value > H.Book.Played;
	}
	if (bTracked)
	{
		Save();
	}
}

void NoteItemCast(int32 Spell, double Duration)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	if (Spell <= 0)
	{
		return;
	}
	H.Book.ItemEnds.Add(Spell, FMath::RoundToDouble(H.Book.Played + FMath::Max(0.0, Duration)));
	H.PlayedSaved = H.Book.Played;
	Save();
}

bool IsAutocastTaken(int32 Page, int32 Place)
{
	using namespace PersonalUIShortcutBarsData;
	const FBook& B = Hub().Book;
	if (!FBook::IsValid(Page, Place) || B.At(Page, Place).bAutocast)
	{
		return false;
	}
	return PersonalUIShortcuts::AutocastHolder(B, PersonalUIShortcuts::AutoKindOf(B.At(Page, Place)), Page * PersonalUIShortcuts::Places + Place) != INDEX_NONE;
}

bool MenuRowEnabled(int32 Place, const FString& Item)
{
	// Automation build 3 step A: Autocast is not available while another slot of the same kind has it on (any page).
	if (Item == PersonalUIShortcutAuto::AutocastRow)
	{
		return !IsAutocastTaken(Book().Page, Place);
	}
	return Item != PersonalUIBuffSequence::IdleRow || Book().Shown(Place).bAutocast;
}

bool MenuRowSwitch(int32 Place, const FString& Item, bool& bOn)
{
	if (Item == PersonalUIBuffSequence::IdleRow)
	{
		// Automation build 3 changes: a Buff Sequence slot's second row.
		bOn = Book().Shown(Place).bIdle;
		return Book().Shown(Place).Kind == EKind::Buffs;
	}
	const bool bCast = Item == PersonalUIShortcutAuto::AutocastRow;
	if (!bCast && Item != PersonalUIShortcutAuto::AutofillRow)
	{
		return false;
	}
	const FSlot& S = Book().Shown(Place);
	bOn = bCast ? S.bAutocast : S.bAutofill;
	// Summon's Autocast (its Autofill Spirit is a check box of its options); an item slot has no rows.
	return bCast && (S.Kind == EKind::Buffs || S.Kind == EKind::Summon || PersonalUIShortcuts::IsRecovery(S.Kind));
}

// --- Macros ------------------------------------------------------------------------------------------------------------------------

bool ParseMacro(const FString& Text, TArray<FMacroStep>& Steps, FString& Error)
{
	// UACEActionDeckSubsystem::ParseMacro, its limits and lines.
	TArray<FACEDeckMacroStep> Deck;
	const bool bOk = UACEActionDeckSubsystem::ParseMacro(Text, Deck, Error);
	Steps.Reset();
	for (const FACEDeckMacroStep& D : Deck)
	{
		Steps.Add({D.Command, D.WaitMilliseconds});
	}
	return bOk;
}

FString CheckMacro(const FString& Name, int32 Icon, const FString& Commands, int32 DelayMs)
{
	// UACEActionDeckSubsystem::BindMacro's checks (the key is set on the Keybinds page).
	const FString Title = Name.TrimStartAndEnd();
	if (Title.IsEmpty() || Title.Len() > PersonalUIShortcuts::MaxMacroName)
	{
		return TEXT("Enter a macro name of 1 to 80 characters.");
	}
	if ((uint32(Icon) >> 24) != 6)
	{
		return TEXT("Choose an icon from the icon picker.");
	}
	TArray<FMacroStep> Steps;
	FString Error;
	if (!ParseMacro(Commands, Steps, Error))
	{
		return Error;
	}
	if (DelayMs < 0 || DelayMs > PersonalUIShortcuts::MaxMacroDelayMs)
	{
		return TEXT("Command spacing must be 0 to 3,600,000 milliseconds.");
	}
	return FString();
}

bool IsMacroRunning()
{
	return !PersonalUIShortcutBarsData::Hub().MacroSteps.IsEmpty();
}

FString MacroStatus()
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	if (!IsMacroRunning())
	{
		return FString();
	}
	const int32 Seconds = FMath::CeilToInt(FMath::Max(0.0, H.MacroDue - MacroNow()));
	return H.MacroName + (Seconds > 0 ? FString::Printf(TEXT(" · waiting %ds"), Seconds) : FString(TEXT(" · running")));
}

void StopMacro(const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	if (IsMacroRunning())
	{
		Log(FString::Printf(TEXT("macro '%s' stopped (%s) at step %d of %d"), *H.MacroName, Source, H.MacroStep, H.MacroSteps.Num()));
	}
	H.MacroSteps.Reset();
	H.MacroStep = 0;
	H.MacroDue = 0.0;
	H.MacroSession.Reset();
	H.MacroName.Empty();
	H.MacroPage = INDEX_NONE;
	H.MacroPlace = INDEX_NONE;
	Redraw();
}

void SetMacroClockForTests(TOptional<double> Now)
{
	PersonalUIShortcutBarsData::TestNow() = Now;
}

void TickMacro(double Now)
{
	PersonalUIShortcutBarsData::AdvanceMacro(Now);
}

int32 RunningMacroPlace()
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	if (!IsMacroRunning() || H.MacroPage != H.Book.Page || !FBook::IsValid(H.MacroPage, H.MacroPlace))
	{
		return INDEX_NONE;
	}
	// Its slot still holds it (not cleared or bound over while it runs).
	const FSlot& S = H.Book.Shown(H.MacroPlace);
	return S.Kind == EKind::Macro && S.Name == H.MacroName ? H.MacroPlace : INDEX_NONE;
}

int32 RunningSlotPlace()
{
	using namespace PersonalUIShortcutBarsData;
	if (const int32 Macro = RunningMacroPlace(); Macro != INDEX_NONE)
	{
		return Macro;
	}
	const FHub& H = Hub();
	const int32 Place = PersonalUIBuffSequence::RunPlace();
	// The sequence's page is shown and its slot still holds it.
	return Place != INDEX_NONE && PersonalUIBuffSequence::RunPage() == H.Book.Page && H.Book.Shown(Place).Kind == EKind::Buffs ? Place : INDEX_NONE;
}

bool IsSlotRunning()
{
	return IsMacroRunning() || PersonalUIBuffSequence::IsBusy();
}

void StopRunningSlot(const TCHAR* Source)
{
	if (RunningMacroPlace() != INDEX_NONE)
	{
		StopMacro(Source);
	}
	else
	{
		PersonalUIBuffSequence::Stop(Source, true);
	}
}

float MacroShadeAlpha(double Now)
{
	using namespace PersonalUIShortcutBarsData;
	// 0 at the weak end, 1 at the strong end: a cosine, so it eases at both ends; one pulse every MacroPulseSeconds.
	const float Phase = Hub().PulseHold.IsSet() ? FMath::Clamp(Hub().PulseHold.GetValue(), 0, 100) / 100.f
		: float(.5 - .5 * FMath::Cos(2.0 * PI * FMath::Fmod(Now, MacroPulseSeconds) / MacroPulseSeconds));
	return FMath::Lerp(MacroShadeMin, MacroShadeMax, Phase);
}

void SetMacroPulseHold(TOptional<int32> Percent)
{
	PersonalUIShortcutBarsData::Hub().PulseHold = Percent;
	Log(Percent.IsSet() ? FString::Printf(TEXT("macro shade held at %d%% of its pulse"), Percent.GetValue()) : FString(TEXT("macro shade pulses")));
}

TOptional<int32> MacroPulseHold()
{
	return PersonalUIShortcutBarsData::Hub().PulseHold;
}

void KeepMacroWaitsOnly()
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	if (!IsMacroRunning())
	{
		return;
	}
	// The steps not yet run lose their commands; the waits stay (a macro with no step left runs on until its wait is over).
	for (int32 I = H.MacroSteps.Num() - 1; I >= H.MacroStep; --I)
	{
		if (!H.MacroSteps[I].Command.IsEmpty())
		{
			H.MacroSteps.RemoveAt(I);
		}
	}
	if (H.MacroSteps.IsEmpty())
	{
		H.MacroSteps.Add({FString(), 0});
		H.MacroStep = 0;
	}
	Log(FString::Printf(TEXT("macro '%s': waits only (%d steps)"), *H.MacroName, H.MacroSteps.Num()));
}

int32 StopFlashPlace()
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	if (H.StopFlashUntil <= 0.0 || H.StopFlashPage != H.Book.Page || MacroNow() >= H.StopFlashUntil)
	{
		return INDEX_NONE;
	}
	return H.StopFlashPlace;
}

// --- Keys ----------------------------------------------------------------------------------------------------------------------------

FKey SlotCommand(int32 Place)
{
	static TArray<FKey> Keys = []
	{
		TArray<FKey> Out;
		for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
		{
			Out.Add(ACEInputBindings::Action(*FString::Printf(TEXT("personal.ShortcutBars.Slot%d"), P + 1)));
		}
		return Out;
	}();
	return Keys.IsValidIndex(Place) ? Keys[Place] : FKey();
}

FKey PageCommand(bool bNext)
{
	return ACEInputBindings::Action(bNext ? TEXT("personal.ShortcutBars.NextPage") : TEXT("personal.ShortcutBars.PreviousPage"));
}

int32 PlaceOfCommand(FKey Command)
{
	for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
	{
		if (SlotCommand(P) == Command)
		{
			return P;
		}
	}
	return INDEX_NONE;
}

FKey AuxCommand(int32 Slot)
{
	return Slot >= 0 && Slot < PersonalUIShortcuts::AuxSlots ? ACEInputBindings::Shortcut(Slot) : FKey();
}

int32 AuxCommandIndex(FKey Command)
{
	for (int32 S = 0; S < PersonalUIShortcuts::AuxSlots; ++S)
	{
		if (ACEInputBindings::Shortcut(S) == Command)
		{
			return S;
		}
	}
	return INDEX_NONE;
}

TArray<ACEInputBindings::FAction> Actions()
{
	// FAction keeps its label and page as pointers: the strings live as long as the program.
	static TArray<FString> Labels;
	static const TArray<ACEInputBindings::FAction> List = []
	{
		TArray<ACEInputBindings::FAction> Out;
		Labels.Reserve(PersonalUIShortcuts::Places + 3);
		for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
		{
			Labels.Add(PersonalUIShortcuts::PlaceLabel(P));
		}
		Labels.Add(TEXT("Next Page"));
		Labels.Add(TEXT("Previous Page"));
		Labels.Add(TEXT("Toggle Shortcut Menu"));
		for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
		{
			// Page "Shortcut Bars": retail's keyboard window shows only its own pages, so these stay out of it. No default keys here.
			Out.Emplace(SlotCommand(P), *Labels[P], KeyPage, TArray<FInputChord>());
		}
		Out.Emplace(PageCommand(true), *Labels[PersonalUIShortcuts::Places], KeyPage, TArray<FInputChord>());
		Out.Emplace(PageCommand(false), *Labels[PersonalUIShortcuts::Places + 1], KeyPage, TArray<FInputChord>());
		// After-merge build 3: shows and hides the Shortcut Menu; no default key (not in the new set's table either).
		Out.Emplace(ToggleCommand(), *Labels[PersonalUIShortcuts::Places + 2], KeyPage, TArray<FInputChord>());
		return Out;
	}();
	return List;
}

FString KeyLabelFor(FKey Command)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	const double Now = FPlatformTime::Seconds();
	if (Now >= H.KeyLabelsUntil)
	{
		H.KeyLabels.Reset();
		H.KeyLabelsUntil = Now + .5;
	}
	if (const FString* Cached = H.KeyLabels.Find(Command))
	{
		return *Cached;
	}
	FString Label;
	for (const int32 Slot : {PersonalUIKeybinds::SlotKey1, PersonalUIKeybinds::SlotKey2, PersonalUIKeybinds::SlotThird})
	{
		const FInputChord Chord = ACEInputBindings::Get(Command, Slot);
		if (Chord.Key.IsValid())
		{
			Label = PersonalUIShortcuts::KeyLabel(Chord, ACEInputBindings::GetControllerModifiers(Command, Slot));
			break;
		}
	}
	H.KeyLabels.Add(Command, Label);
	return Label;
}

void PressCommandForTests(FKey Command)
{
	PersonalUIShortcutBarsData::Hub().TestPressed.Add(Command);
	Poll(nullptr);
}

void Poll(APlayerController* PC)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	const TArray<FKey> Test = MoveTemp(H.TestPressed);
	H.TestPressed.Reset();
	auto Pressed = [PC, &Test](FKey Command) { return Test.Contains(Command) || (PC && ACEInputBindings::Pressed(PC, Command)); };
	if (!PC && Test.IsEmpty())
	{
		return;
	}
	// Automation build B tabs: the macro window blocks nothing (before: the bars' keys waited while it was open). While an own text field has
	// the keyboard (one of its fields among them) the keys wait: the key types into the field.
	if (TextFieldHasKeyboard())
	{
		return;
	}
	// After-merge build 3: Toggle Shortcut Menu; while the menu is closed its slot and page keys do nothing.
	if (Pressed(ToggleCommand()))
	{
		// Hide UI: while the interface is hidden the menu is neither closed nor shown by its key.
		if (!PersonalUIHide::IsHidden())
		{
			SetMenuShown(!IsMenuShown(), TEXT("key"));
		}
		return;
	}
	if (!IsMenuShown())
	{
		return;
	}
	if (Pressed(PageCommand(true)))
	{
		TurnPage(1, TEXT("key"));
	}
	if (Pressed(PageCommand(false)))
	{
		TurnPage(-1, TEXT("key"));
	}
	for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
	{
		// A slot of a row that is not shown still takes its key; it acts on the page shown.
		if (Pressed(SlotCommand(P)))
		{
			Use(P, TEXT("key"));
			break;
		}
	}
}

// --- The auxiliary bar ---------------------------------------------------------------------------------------------------------------

void SetAuxEnvForTests(const FAuxEnv* Env)
{
	PersonalUIShortcutBarsData::Hub().AuxEnv = Env;
	Redraw();
}

int32 AuxStackForTests(int32 Guid)
{
	using namespace PersonalUIShortcutBarsData;
	return Hub().AuxEnv && Hub().AuxEnv->Stack ? Hub().AuxEnv->Stack(Guid) : -1;
}

int32 AuxItem(int32 Slot)
{
	using namespace PersonalUIShortcutBarsData;
	if (Slot < 0 || Slot >= PersonalUIShortcuts::AuxSlots)
	{
		return 0;
	}
	if (Hub().AuxEnv && Hub().AuxEnv->Get)
	{
		return Hub().AuxEnv->Get(Slot);
	}
	const UACEClientSubsystem* C = Client();
	return C ? C->GetShortcutObject(Slot) : 0;
}

bool AuxAdd(int32 Slot, int32 Guid, int32 FromSlot, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	if (Slot < 0 || Slot >= PersonalUIShortcuts::AuxSlots || Guid == 0)
	{
		return false;
	}
	if (Hub().AuxEnv && Hub().AuxEnv->Add)
	{
		Hub().AuxEnv->Add(Slot, Guid, FromSlot);
	}
	else
	{
		UACEClientSubsystem* C = Client();
		UACEUIGameplayBinder* B = Binder();
		FACEWorldObject Item;
		// Items only, the player's own (the main pack is not an item).
		if (!C || !B || !C->GetWorldObject(Guid, Item) || !C->IsOwnedInventoryItem(Item))
		{
			ShowNotice(TEXT("Drag an item from your own inventory."));
			return false;
		}
		// Retail's toolbar drop (gmToolbarUI): the slot's item moves on, the item leaves its other slot.
		B->AssignInventoryShortcut(Guid, Slot, FromSlot);
	}
	Log(FString::Printf(TEXT("auxiliary slot %d: 0x%08X added%s (%s)"), Slot + 1, uint32(Guid),
		FromSlot != INDEX_NONE ? *FString::Printf(TEXT(" from slot %d"), FromSlot + 1) : TEXT(""), Source));
	Redraw();
	return true;
}

bool AuxRemove(int32 Slot, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	const int32 Was = AuxItem(Slot);
	if (Was == 0)
	{
		return false;
	}
	if (Hub().AuxEnv && Hub().AuxEnv->Remove)
	{
		Hub().AuxEnv->Remove(Slot);
	}
	else
	{
		FPersonalNewInterface::RemoveShortcut(Binder(), Slot);
	}
	Log(FString::Printf(TEXT("auxiliary slot %d: 0x%08X removed (%s)"), Slot + 1, uint32(Was), Source));
	Redraw();
	return true;
}

bool AuxUse(int32 Slot, const TCHAR* Source)
{
	using namespace PersonalUIShortcutBarsData;
	const int32 Item = AuxItem(Slot);
	if (Item == 0)
	{
		return false;
	}
	Log(FString::Printf(TEXT("auxiliary slot %d used: 0x%08X (%s)"), Slot + 1, uint32(Item), Source));
	if (Hub().AuxEnv && Hub().AuxEnv->Use)
	{
		Hub().AuxEnv->Use(Slot);
	}
	else
	{
		// Retail's own use of a shortcut (the binder's UseShortcutSlot: as an inventory double click).
		FPersonalNewInterface::UseShortcut(Binder(), Slot);
	}
	return true;
}

// --- Drops ---------------------------------------------------------------------------------------------------------------------------

FString BarAt(FVector2D Absolute, int32& OutPlace)
{
	using namespace PersonalUIShortcutBarsData;
	OutPlace = INDEX_NONE;
	for (const TCHAR* Id : {MainId, AuxId})
	{
		const TSharedPtr<SPersonalUIShortcutBar> Bar = FindBar(Id);
		if (Bar && Bar->IsOver(Absolute))
		{
			OutPlace = Bar->SlotAt(Absolute);
			return Id;
		}
	}
	return FString();
}

bool DropItem(FVector2D Absolute, int32 Guid)
{
	int32 Place = INDEX_NONE;
	const FString Bar = BarAt(Absolute, Place);
	if (Bar.IsEmpty())
	{
		return false;
	}
	if (Place != INDEX_NONE)
	{
		if (Bar == MainId)
		{
			BindItem(Place, Guid, TEXT("drop"));
		}
		else
		{
			AuxAdd(Place, Guid, INDEX_NONE, TEXT("drop"));
		}
	}
	return true;
}

bool DropSpell(FVector2D Absolute, int32 SpellId, int32& OutPlace)
{
	OutPlace = INDEX_NONE;
	int32 Place = INDEX_NONE;
	const FString Bar = BarAt(Absolute, Place);
	if (Bar.IsEmpty())
	{
		return false;
	}
	if (Bar == AuxId)
	{
		// The auxiliary bar holds items only.
		Log(FString::Printf(TEXT("spell %d on the auxiliary bar: items only, nothing"), SpellId));
		return true;
	}
	if (Place != INDEX_NONE && BindSpell(Place, SpellId, TEXT("drop")))
	{
		OutPlace = Place;
	}
	return true;
}

// --- The windows ---------------------------------------------------------------------------------------------------------------------

void SetLayer(const TSharedPtr<SConstraintCanvas>& Modal)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	if (const TSharedPtr<SConstraintCanvas> Old = H.Modal.Pin(); Old && H.DragFloat && Old != Modal)
	{
		Old->RemoveSlot(H.DragFloat.ToSharedRef());
		H.DragFloat.Reset();
	}
	if (Modal && H.Modal.Pin() != Modal)
	{
		// The dragged slot at the pointer, over every window (it takes no press).
		H.DragFloat = PersonalUIShortcutBarsWidgets::MakeDragFloat();
		Modal->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(2002)[H.DragFloat.ToSharedRef()];
	}
	H.Modal = Modal;
	if (!Modal)
	{
		CloseMacroWindow(TEXT("layer"));
	}
}

FPersonalUIWindowSpec MainSpec(int32 InRows)
{
	using namespace PersonalUIShortcutBarsData;
	FPersonalUIWindowSpec Spec;
	Spec.Id = MainId;
	Spec.bOwnLook = true;
	Spec.bHud = true;
	Spec.bPin = true;
	Spec.bClose = false;
	Spec.bSnaps = true;
	Spec.bOwnSave = true;
	Spec.Resize = EPersonalUIResize::None;
	// At its own scale (MenuPercentAt): the frame, the move band and the inside in its pixels, so snapping uses the scaled box.
	Spec.FramePxAt = [](int32 Step) { return PersonalUIShortcutBarsWidgets::FramePx(MenuPercentAt(Step)); };
	// The head row (its 6 css px above and the 24 of the row) moves it, as a pack window.
	Spec.MoveBandPx = [](int32 Step)
	{
		const int32 P = MenuPercentAt(Step);
		return PersonalUISizes::CssPxHalfUp(6.f, P) + PersonalUISizes::CssPxHalfUp(24.f, P);
	};
	// Its size follows the rows: the layout at its own scale, less the frame (fixes after build 3: not a running macro).
	const int32 R = PersonalUIShortcuts::ClampRows(InRows);
	Spec.InsidePxAt = [R](int32 Step)
	{
		const int32 P = MenuPercentAt(Step);
		return PersonalUIShortcutBarsWidgets::Layout(P, false, R).Size - FIntPoint(2, 2) * PersonalUIShortcutBarsWidgets::FramePx(P);
	};
	const FVector2D Size = MainSizeCss(InRows);
	Spec.DefaultInsideCss = Size;
	Spec.MinInsideCss = Spec.DefaultInsideCss;
	Spec.MaxInsideCss = Spec.DefaultInsideCss;
	// The first time: at the bottom, a little left of the middle.
	Spec.DefaultPlace = FVector2D(0.42, 0.97);
	return Spec;
}

FPersonalUIWindowSpec AuxSpec()
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = AuxId;
	Spec.bOwnLook = true;
	Spec.bHud = true;
	// No head, no Pin and no pinned state (2026-11-29); it moves by the windows' rule from anywhere on it, as the vitals.
	Spec.bPin = false;
	Spec.bClose = false;
	Spec.bSnaps = true;
	Spec.bOwnSave = true;
	Spec.Resize = EPersonalUIResize::None;
	Spec.FramePxAt = [](int32 Step) { return PersonalUIShortcutBarsWidgets::FramePx(Step); };
	Spec.MoveBandPx = [](int32 Step) { return PersonalUIShortcutBarsWidgets::Layout(Step, true, 2).Size.Y; };
	Spec.InsidePxAt = [](int32 Step)
	{
		return PersonalUIShortcutBarsWidgets::Layout(Step, true, 2).Size - FIntPoint(2, 2) * PersonalUIShortcutBarsWidgets::FramePx(Step);
	};
	const FVector2D Size = AuxSizeCss();
	Spec.DefaultInsideCss = Size;
	Spec.MinInsideCss = Spec.DefaultInsideCss;
	Spec.MaxInsideCss = Spec.DefaultInsideCss;
	Spec.DefaultPlace = FVector2D(0.80, 0.97);
	return Spec;
}

FVector2D MainSizeCss(int32 InRows)
{
	return PersonalUIShortcutBarsWidgets::MainSizeCss(PersonalUIShortcuts::ClampRows(InRows));
}

FVector2D AuxSizeCss()
{
	return PersonalUIShortcutBarsWidgets::AuxSizeCss();
}

void Redraw()
{
	using namespace PersonalUIShortcutBarsData;
	// The key labels are made again (a key may have changed); the changers' mark is worked out again.
	Hub().KeyLabelsUntil = 0.0;
	Hub().bPageElementDirty = true;
	// Automation build 3: the Autocast slots are counted again at the next look.
	PersonalUIBuffSequence::BookChanged();
	PersonalUIRecovery::BookChanged();
	// After-merge build 4b: the essence marks follow a slot moved, cleared or switched (on the world already read).
	PersonalUIShortcutAuto::ReadMarks(Hub().Book, Hub().TestWorld.IsSet() ? Hub().TestWorld.GetValue() : Hub().World);
	for (const TCHAR* Id : {MainId, AuxId})
	{
		if (const TSharedPtr<SPersonalUIShortcutBar> Bar = FindBar(Id))
		{
			Bar->Refresh();
		}
	}
}

void SyncWindowsForTests()
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	const int32 R = Rows();
	if (!IsMenuShown())
	{
		// After-merge build 3: closed by the player: not opened again until shown (its saved place, pin and scale kept).
		if (PersonalUIWindows::IsOpen(MainId))
		{
			PersonalUIWindows::Close(MainId, TEXT("closed"));
		}
		H.ShownRows = 0;
	}
	else if (!PersonalUIWindows::IsOpen(MainId) || R != H.ShownRows)
	{
		// The same widget on a new size (the rows).
		const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(MainId);
		const TSharedRef<SWidget> Content = W && W->GetContent() ? W->GetContent().ToSharedRef() : StaticCastSharedRef<SWidget>(SNew(SPersonalUIShortcutBar).bAux(false));
		PersonalUIWindows::Open(MainSpec(R), Content);
		if (H.ShownRows != R)
		{
			Log(FString::Printf(TEXT("main bar: %d %s (%s)"), R, R == 1 ? TEXT("row") : TEXT("rows"), *PersonalUIWindows::Describe(MainId)));
		}
		H.ShownRows = R;
		Redraw();
	}
	const bool bAux = ShowAuxBar();
	if (bAux != PersonalUIWindows::IsOpen(AuxId))
	{
		if (bAux)
		{
			PersonalUIWindows::Open(AuxSpec(), SNew(SPersonalUIShortcutBar).bAux(true));
		}
		else
		{
			PersonalUIWindows::Close(AuxId, TEXT("option"));
		}
		Log(FString::Printf(TEXT("auxiliary menu %s"), bAux ? TEXT("shown") : TEXT("hidden (Show Auxiliary Shortcut Menu off)")));
	}
	// The Auxiliary Menu has no pinned state (2026-11-29): one saved from the bar before is dropped.
	if (const FPersonalUIWindowSaved* Saved = PersonalUIWindows::Desk().FindState(AuxId); Saved && Saved->bPinned)
	{
		FPersonalUIWindowSaved Unpinned = *Saved;
		Unpinned.bPinned = false;
		PersonalUIWindows::Desk().SetSaved(AuxId, &Unpinned);
		PersonalUIWindows::Save();
		Log(TEXT("auxiliary menu: the saved pinned state is dropped (it has none)"));
	}
}

void Tick(float DeltaTime)
{
	using namespace PersonalUIShortcutBarsData;
	FHub& H = Hub();
	if (!FPersonalNewInterface::IsActive())
	{
		if (H.bWasActive)
		{
			H.bWasActive = false;
			H.ShownRows = 0;
			StopMacro(TEXT("the new interface off"));
			PersonalUIBuffSequence::Stop(TEXT("the new interface off"));
			CloseMacroWindow(TEXT("the new interface off"));
		}
		return;
	}
	H.bWasActive = true;
	SyncCharacter();
	// Automation build 3 changes: the played clock runs while the character is in the world (one test per frame).
	if (const UACEClientSubsystem* C = Client(); C && !H.bTestCharacter && C->GetSessionState() == EACESessionState::InWorld)
	{
		AdvancePlayed(FMath::Min(double(DeltaTime), 5.0));
	}
	// After-merge build 4a: the 0.15 s pass also runs when no slot paints (the wand slots follow the held caster). After-merge build 4b: it
	// also drives the waiting ammunition, Autocast and Autofill Spirit, and does not run while the menu is closed.
	PassStep(false);
	TickMacro(MacroNow());
	// Automation build C: a recovery function's action or caster's way (one test while there is none), before the buffs.
	if (PersonalUIRecovery::IsBusy())
	{
		PersonalUIRecovery::Advance(WorldNow(), MacroNow());
	}
	// Automation build 3: a running Buff Sequence sends its next cast (one test while none runs).
	if (PersonalUIBuffSequence::IsRunning())
	{
		PersonalUIBuffSequence::Advance(WorldNow(), MacroNow());
	}
	// Second changes: a run started from peace mode: the answers to its two changes of mode (one test while there is none).
	if (PersonalUIBuffSequence::HasModeWork())
	{
		PersonalUIBuffSequence::AdvanceMode(WorldNow(), MacroNow());
	}
	if (!PersonalUIWindows::HasLayer())
	{
		return;
	}
	SyncWindowsForTests();
}

FString Describe()
{
	using namespace PersonalUIShortcutBarsData;
	const FHub& H = Hub();
	FString Slots;
	for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
	{
		const FSlot& S = H.Book.Shown(P);
		if (!S.IsEmpty())
		{
			Slots += FString::Printf(TEXT("%s%d '%s'"), Slots.IsEmpty() ? TEXT("") : TEXT(", "), P + 1, *S.Title());
		}
	}
	FString Aux;
	for (int32 S = 0; S < PersonalUIShortcuts::AuxSlots; ++S)
	{
		if (const int32 Item = AuxItem(S))
		{
			Aux += FString::Printf(TEXT("%s%d 0x%08X"), Aux.IsEmpty() ? TEXT("") : TEXT(", "), S + 1, uint32(Item));
		}
	}
	return FString::Printf(TEXT("character %s; menu %s; page %d; rows %d; opacity %d%%; aux %s; timers %s; key labels %s; hide blank slots %s; disable dragging %s; cooldown timers %s; range indicator %s; %d slots in all; page shown: %s; macro %s; aux bar: %s; main %s; aux %s"),
		*CharacterLabel(), IsMenuShown() ? TEXT("shown") : TEXT("closed"), H.Book.Page + 1, Rows(), Opacity(), ShowAuxBar() ? TEXT("shown") : TEXT("hidden"), ShowTargetTimers() ? TEXT("on") : TEXT("off"),
		ShowKeyLabels() ? TEXT("on") : TEXT("off"), HideBlankSlots() ? TEXT("on") : TEXT("off"), DisableDragging() ? TEXT("on") : TEXT("off"), CooldownTimers() ? TEXT("on") : TEXT("off"),
		RangeIndicator() ? TEXT("on") : TEXT("off"), H.Book.NumFilled(), Slots.IsEmpty() ? TEXT("empty") : *Slots,
		IsMacroRunning() ? *MacroStatus() : TEXT("none"), Aux.IsEmpty() ? TEXT("empty") : *Aux,
		PersonalUIWindows::IsOpen(MainId) ? *PersonalUIWindows::Describe(MainId) : TEXT("closed"), PersonalUIWindows::IsOpen(AuxId) ? *PersonalUIWindows::Describe(AuxId) : TEXT("closed"));
}

// --- Menus ---------------------------------------------------------------------------------------------------------------------------

int32 ExamineSpellOf(bool bAux, int32 Place)
{
	if (bAux || !FBook::IsValid(Book().Page, Place))
	{
		return 0;
	}
	const FSlot& S = Book().Shown(Place);
	return (S.Kind == EKind::Spell || S.Kind == EKind::Wand) && S.Spell > 0 ? S.Spell : 0;
}

int32 ExamineItemOf(bool bAux, int32 Place)
{
	if (bAux)
	{
		return Place >= 0 && Place < PersonalUIShortcuts::AuxSlots ? AuxItem(Place) : 0;
	}
	if (!FBook::IsValid(Book().Page, Place) || Book().Shown(Place).Kind != EKind::Item)
	{
		return 0;
	}
	// The carried item the slot would use (0: none is carried).
	return Ready(Book().Shown(Place)).Guid;
}

TArray<FString> MenuItems(bool bAux, int32 Place)
{
	// Second changes: Examine first, for a slot that holds a spell or a carried item.
	const bool bExamine = ExamineSpellOf(bAux, Place) != 0 || ExamineItemOf(bAux, Place) != 0;
	if (bAux)
	{
		return bExamine ? TArray<FString>({ExamineRow, TEXT("Set Key..."), TEXT("Clear Slot")}) : TArray<FString>({TEXT("Set Key..."), TEXT("Clear Slot")});
	}
	const FSlot& S = Book().Shown(Place);
	// Automation build B (gvbz, 2026-12-06): a function's slot (an attack, Target Self, a wand spell, a Buff Sequence; not an element
	// changer, which a function makes) has Edit Macro... as its first row; a macro's slot keeps it in the middle, as before. Build B
	// changes: Examine stays the first row where the slot has it (a wand spell slot with a spell), Edit Macro... right after it.
	const bool bFunction = S.Kind == EKind::Melee || S.Kind == EKind::Missile || S.Kind == EKind::Self || S.Kind == EKind::Wand || S.Kind == EKind::Buffs
		|| PersonalUIShortcuts::IsRecovery(S.Kind) || S.Kind == EKind::Summon;
	const bool bEdit = S.Kind == EKind::Macro || bFunction;
	TArray<FString> Items = {TEXT("Set Key..."), bEdit ? TEXT("Edit Macro...") : TEXT("Add Macro..."), TEXT("Clear Slot")};
	if (bExamine)
	{
		Items.Insert(ExamineRow, 0);
	}
	if (bFunction)
	{
		Items.Remove(TEXT("Edit Macro..."));
		Items.Insert(TEXT("Edit Macro..."), bExamine ? 1 : 0);
	}
	// Summon has Autocast after these, as Auto Buff; a plain essence's slot has no automation rows since.
	if (S.Kind == EKind::Summon)
	{
		Items.Add(PersonalUIShortcutAuto::AutocastRow);
	}
	// Automation build C: a recovery slot: Edit Macro..., Autocast, then the usual rows; no Examine.
	if (PersonalUIShortcuts::IsRecovery(S.Kind))
	{
		return {TEXT("Edit Macro..."), PersonalUIBuffSequence::AutocastRow, TEXT("Set Key..."), TEXT("Clear Slot")};
	}
	// Automation build 3: a Buff Sequence slot has Autocast.
	if (S.Kind == EKind::Buffs)
	{
		Items.Add(PersonalUIBuffSequence::AutocastRow);
		// Automation build 3 changes: Buff While Idle under it.
		Items.Add(PersonalUIBuffSequence::IdleRow);
	}
	return Items;
}

void PickMenu(bool bAux, int32 Place, const FString& Item, const TCHAR* Source)
{
	Log(FString::Printf(TEXT("%s menu of %s: '%s' (%s)"), bAux ? TEXT("auxiliary bar") : TEXT("main bar"),
		bAux ? *FString::Printf(TEXT("slot %d"), Place + 1) : *PersonalUIShortcutBarsData::PlaceWords(Place), *Item, Source));
	if (Item == ExamineRow)
	{
		// Second changes: the examine window of the slot's spell or carried item.
		const FUseEnv& E = UseCalls();
		if (const int32 Spell = ExamineSpellOf(bAux, Place); Spell != 0)
		{
			if (E.ExamineSpell)
			{
				E.ExamineSpell(Spell);
			}
		}
		else if (const int32 Guid = ExamineItemOf(bAux, Place); Guid != 0 && E.ExamineItem)
		{
			E.ExamineItem(Guid);
		}
	}
	else if (Item == TEXT("Set Key..."))
	{
		SetKey(bAux ? AuxCommand(Place) : SlotCommand(Place), Source);
	}
	else if (Item == TEXT("Add Macro...") || Item == TEXT("Edit Macro..."))
	{
		OpenMacroWindow(Place, Source);
	}
	else if (!bAux && (Item == PersonalUIShortcutAuto::AutocastRow || Item == PersonalUIShortcutAuto::AutofillRow))
	{
		// After-merge build 4b: a click switches the row.
		const bool bCast = Item == PersonalUIShortcutAuto::AutocastRow;
		const FSlot& S = Book().Shown(Place);
		if (S.Kind == EKind::Buffs || PersonalUIShortcuts::IsRecovery(S.Kind))
		{
			// Automation build 3: a Buff Sequence slot's Autocast (automation build C: and a recovery slot's).
			if (bCast)
			{
				SetBuffsAutocast(Book().Page, Place, !S.bAutocast, Source);
			}
			return;
		}
		SetEssenceRow(Book().Page, Place, bCast, !(bCast ? S.bAutocast : S.bAutofill), Source);
	}
	else if (!bAux && Item == PersonalUIBuffSequence::IdleRow)
	{
		// Automation build 3 changes: Buff While Idle, only while Autocast is on (the row is not available otherwise).
		const FSlot& S = Book().Shown(Place);
		if (S.Kind == EKind::Buffs && S.bAutocast)
		{
			SetBuffsIdle(Book().Page, Place, !S.bIdle, Source);
		}
	}
	else if (Item == TEXT("Clear Slot"))
	{
		if (bAux)
		{
			AuxRemove(Place, Source);
		}
		else
		{
			Clear(Place, Source);
		}
	}
}

void SetKey(FKey Command, const TCHAR* Source)
{
	PersonalUIKeybinds::FocusCommand(Command, Source);
}
}

// The friend line's helper: retail's own use of a shortcut slot.
void FPersonalNewInterface::UseShortcut(UACEUIGameplayBinder* InBinder, int32 Slot)
{
	if (InBinder && Slot >= 0 && Slot < PersonalUIShortcuts::AuxSlots)
	{
		InBinder->UseShortcutSlot(Slot + 1);
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// personal.UI.Shortcuts

namespace PersonalUIShortcutBarsConsole
{
	static FAutoConsoleCommand Command(
		TEXT("personal.UI.Shortcuts"),
		TEXT("New interface: the Shortcut Menu and the Auxiliary Menu. No argument: their state in the log. use <place 1-48> | page <1-8>|next|previous | ")
		TEXT("rows <1-4> | scale <80-200> (the Shortcut Menu's own scale, whole 10s) | ")
		TEXT("opacity <20-100> | aux 0|1 | timers 0|1 | labels 0|1 | clear <place> | spell <place> <spell id> | item <place> <hex id> | ")
		TEXT("attack <place> melee|missile low|medium|high | self <place> | stop (the macro) | macro <place> (the macro window) | ")
		TEXT("auxuse <slot 1-16> | auxclear <slot> | setkey <place> | menu <place> <item> | macrofield name|commands|delay|search <text> | ")
		TEXT("where slot <place> | where aux <slot> | where arrow up|down|left|right | where smaller|larger|clearpage | where close | where head main|aux | where macro tab macro|function, macro head, macro close (automation build B tabs) | where mainmenu tab <section>|head (the front main menu window) | where macro recovery slider <label> <percent>|radio normal|emergency|row <n>|button <label>|items row <n>|items button <label> (automation build C) | where macro list casting|added|essences row <n>|button <label>, macro autofill, macro fillbelow <value>: desktop pixels, for a real click. ")
		TEXT("After-merge build 3: pin 0|1 (the Shortcut Menu; pin main|aux 0|1 too) | show 0|1 (shown or closed) | hideblank 0|1 | nodrag 0|1 (the two options) | ")
		TEXT("testfill (the page shown cleared, Target Self on slots 1 and 3 of row 1). ")
		TEXT("Fixes after build 3: testmacro 1 (a macro named Test on slot 1 of row 1 of the page shown, started; it only waits, an hour) | testmacro 0 (stopped) | ")
		TEXT("pulse <0-100> (the running macro's shade held at that point of its pulse; no number: it pulses again). ")
		TEXT("After-merge build 4a: macrowindow 1|0 (the macro window for slot 1 of row 1 of the page shown; 0 closes it without saving) | ")
		TEXT("changers (the seven element changers on slots 1 to 7 of the top row, as Yes) | testwar (five fire war spells on slots 8 to 12 of row 1: ")
		TEXT("a bolt, an arc and a streak of level 1, a volley and a blast of level 3) | changer fire|frost|acid|lightning|pierce|bludgeon|slash ")
		TEXT("(that changer used on the page shown) | testcooldown <seconds> (a cooldown cover on slot 1 of row 1 counting down; 0 ends it). ")
		TEXT("range (the mode, the target, the three distances and each showing attack slot's limit and range flag, in the log) | range 0|1 (Shortcut Range Indicator, then the same). ")
		TEXT("After-merge build 4b: testessence cast|paused|fill ... (slot 1 of row 1 of the page shown drawn with those essence marks, pictures only; ")
		TEXT("0 ends it) | essence <row 1-4> <slot 1-12> autocast|autofill 0|1 (an essence's row switched as its menu would). ")
		TEXT("Fixes after build 4b: testuses <n> (slot 1 of row 1 of the page shown drawn with n uses left, pictures only) | testuses off. ")
		TEXT("Automation build B: macrofunction <1-10|name> (a function chosen in the open macro window) | macrobutton <label> (a button of the open macro window or its ")
		TEXT("Casting Items: Save, Cancel, Add Selected Item, Set as Default, Remove) | macrotab macro|function (a tab of the open macro window shown, as a click; automation build B tabs) | castrow <n> (a row of its Casting Items selected) | macroicon <n> (the n-th icon of the page shown chosen, as a click) | ")
		TEXT("castselect <wcid> (the first carried item of that class selected in the Backpack, alone) | castdrop <wcid>|0x<id> (the first carried item of that class, or that item, dropped) | castuse <hex id> (a carried item used: a worn one put away, another wielded)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			using namespace PersonalUIShortcutBars;
			using PersonalUIShortcuts::FSlot;
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			auto PlaceArg = [&Args](int32 I) { return Args.IsValidIndex(I) ? FCString::Atoi(*Args[I]) - 1 : INDEX_NONE; };
			auto HeightOf = [](const FString& W)
			{
				const FString L = W.ToLower();
				return L == TEXT("low") ? PersonalUIShortcuts::HeightLow : L == TEXT("high") ? PersonalUIShortcuts::HeightHigh : PersonalUIShortcuts::HeightMedium;
			};
			if (Verb == TEXT("use") && Args.Num() > 1)
			{
				Use(PlaceArg(1), TEXT("console"));
			}
			else if (Verb == TEXT("page") && Args.Num() > 1)
			{
				const FString P = Args[1].ToLower();
				if (P == TEXT("next")) TurnPage(1, TEXT("console"));
				else if (P == TEXT("previous")) TurnPage(-1, TEXT("console"));
				else SetPage(FCString::Atoi(*P) - 1, TEXT("console"));
			}
			else if (Verb == TEXT("rows") && Args.Num() > 1)
			{
				SetRows(FCString::Atoi(*Args[1]));
			}
			else if (Verb == TEXT("scale") && Args.Num() > 1)
			{
				SetMenuScale(FCString::Atoi(*Args[1]), TEXT("console"));
			}
			else if (Verb == TEXT("opacity") && Args.Num() > 1)
			{
				SetOpacityLive(FCString::Atoi(*Args[1]));
				SaveOpacity();
				Redraw();
			}
			else if (Verb == TEXT("aux") && Args.Num() > 1)
			{
				SetShowAuxBar(FCString::Atoi(*Args[1]) != 0);
			}
			else if (Verb == TEXT("timers") && Args.Num() > 1)
			{
				SetShowTargetTimers(FCString::Atoi(*Args[1]) != 0);
			}
			else if (Verb == TEXT("labels") && Args.Num() > 1)
			{
				SetShowKeyLabels(FCString::Atoi(*Args[1]) != 0);
			}
			else if (Verb == TEXT("clear") && Args.Num() > 1)
			{
				Clear(PlaceArg(1), TEXT("console"));
			}
			else if (Verb == TEXT("spell") && Args.Num() > 2)
			{
				BindSpell(PlaceArg(1), FCString::Atoi(*Args[2]), TEXT("console"));
			}
			else if (Verb == TEXT("item") && Args.Num() > 2)
			{
				BindItem(PlaceArg(1), int32(FParse::HexNumber(*Args[2])), TEXT("console"));
			}
			else if (Verb == TEXT("attack") && Args.Num() > 3)
			{
				Bind(PlaceArg(1), FSlot::MakeAttack(Args[2].ToLower() == TEXT("missile"), HeightOf(Args[3])), TEXT("console"));
			}
			else if (Verb == TEXT("self") && Args.Num() > 1)
			{
				Bind(PlaceArg(1), FSlot::MakeSelf(), TEXT("console"));
			}
			else if (Verb == TEXT("stop"))
			{
				StopMacro(TEXT("console"));
			}
			else if (Verb == TEXT("macro") && Args.Num() > 1)
			{
				OpenMacroWindow(PlaceArg(1), TEXT("console"));
			}
			else if (Verb == TEXT("auxuse") && Args.Num() > 1)
			{
				AuxUse(PlaceArg(1), TEXT("console"));
			}
			else if (Verb == TEXT("auxclear") && Args.Num() > 1)
			{
				AuxRemove(PlaceArg(1), TEXT("console"));
			}
			else if (Verb == TEXT("setkey") && Args.Num() > 1)
			{
				SetKey(SlotCommand(PlaceArg(1)), TEXT("console"));
			}
			else if (Verb == TEXT("menu") && Args.Num() > 2)
			{
				FString Item;
				for (int32 I = 2; I < Args.Num(); ++I)
				{
					Item += (I > 2 ? TEXT(" ") : TEXT("")) + Args[I];
				}
				PickMenu(false, PlaceArg(1), Item, TEXT("console"));
			}
			else if (Verb == TEXT("menurows") && Args.Num() > 1)
			{
				// Automation build 3 second changes, for a test run: menurows <place> | menurows aux <slot>: the rows of a slot's menu.
				const bool bAuxRows = Args[1].ToLower() == TEXT("aux");
				const int32 At = PlaceArg(bAuxRows ? 2 : 1);
				// Automation build 3 step A: a switched row with its state, and a row that is not available, marked.
				TArray<FString> Rows = MenuItems(bAuxRows, At);
				for (FString& R : Rows)
				{
					bool bOn = false;
					if (!bAuxRows && MenuRowSwitch(At, R, bOn))
					{
						R += FString::Printf(TEXT(" [%s%s]"), bOn ? TEXT("on") : TEXT("off"), MenuRowEnabled(At, R) ? TEXT("") : TEXT(", not available"));
					}
				}
				Log(FString::Printf(TEXT("menu rows of %s %d: %s"), bAuxRows ? TEXT("auxiliary slot") : TEXT("place"), At + 1, *FString::Join(Rows, TEXT(", "))));
			}
			else if (Verb == TEXT("auxmenu") && Args.Num() > 2)
			{
				// auxmenu <slot> <row>: a row of an Auxiliary Menu slot's menu picked.
				FString Item;
				for (int32 I = 2; I < Args.Num(); ++I)
				{
					Item += (I > 2 ? TEXT(" ") : TEXT("")) + Args[I];
				}
				PickMenu(true, PlaceArg(1), Item, TEXT("console"));
			}
			else if (Verb == TEXT("auxadd") && Args.Num() > 2)
			{
				// auxadd <slot> <hex id>: an owned item on a slot of the Auxiliary Menu.
				AuxAdd(PlaceArg(1), int32(FParse::HexNumber(*Args[2])), INDEX_NONE, TEXT("console"));
			}
			else if (Verb == TEXT("move") && Args.Num() > 3)
			{
				// A bar's top left (desk pixels), kept on screen as a move.
				const TCHAR* Id = Args[1].ToLower() == TEXT("aux") ? AuxId : MainId;
				PersonalUIWindows::Desk().MoveTo(Id, FIntPoint(FCString::Atoi(*Args[2]), FCString::Atoi(*Args[3])));
				PersonalUIWindows::Save();
				Log(FString::Printf(TEXT("moved (console): %s"), *PersonalUIWindows::Describe(Id)));
			}
			else if (Verb == TEXT("pin") && Args.Num() > 2)
			{
				PersonalUIWindows::SetPinned(Args[1].ToLower() == TEXT("aux") ? AuxId : MainId, FCString::Atoi(*Args[2]) != 0);
			}
			else if (Verb == TEXT("pin") && Args.Num() == 2)
			{
				// After-merge build 3, the check screening: the Shortcut Menu's pin (pin main|aux 0|1 above does the same with the menu named).
				PersonalUIWindows::SetPinned(MainId, FCString::Atoi(*Args[1]) != 0);
			}
			else if (Verb == TEXT("show") && Args.Num() > 1)
			{
				SetMenuShown(FCString::Atoi(*Args[1]) != 0, TEXT("console"));
			}
			else if (Verb == TEXT("hideblank") && Args.Num() > 1)
			{
				SetHideBlankSlots(FCString::Atoi(*Args[1]) != 0);
			}
			else if (Verb == TEXT("nodrag") && Args.Num() > 1)
			{
				SetDisableDragging(FCString::Atoi(*Args[1]) != 0);
			}
			else if (Verb == TEXT("testfill"))
			{
				// After-merge build 3, the check screening: the page shown cleared, then Target Self on slots 1 and 3 of row 1 (the bottom row).
				for (int32 P = 0; P < PersonalUIShortcuts::Places; ++P)
				{
					if (!Book().Shown(P).IsEmpty())
					{
						Clear(P, TEXT("testfill"));
					}
				}
				Bind(PersonalUIShortcuts::PlaceOf(0, 0), FSlot::MakeSelf(), TEXT("testfill"));
				Bind(PersonalUIShortcuts::PlaceOf(0, 2), FSlot::MakeSelf(), TEXT("testfill"));
			}
			else if (Verb == TEXT("testmacro") && Args.Num() > 1)
			{
				// Fixes after build 3, the check screening: a macro named Test on slot 1 of row 1 (the bottom row) of the page shown, started as a
				// click would. The macro model needs one chat command, so its text is a wait of an hour and /loc; the runner is then left with
				// its wait only, so nothing is ever sent (after the hour it completes). 0: stopped.
				if (FCString::Atoi(*Args[1]) != 0)
				{
					StopMacro(TEXT("testmacro"));
					const int32 Place = PersonalUIShortcuts::PlaceOf(0, 0);
					Bind(Place, FSlot::MakeMacro(TEXT("Test"), PersonalUIShortcuts::MainPackIcon, TEXT("/wait 3600000\n/loc"), 0), TEXT("testmacro"));
					if (Use(Place, TEXT("testmacro")))
					{
						KeepMacroWaitsOnly();
					}
				}
				else
				{
					StopMacro(TEXT("testmacro"));
				}
			}
			else if (Verb == TEXT("macrowindow") && Args.Num() > 1)
			{
				// After-merge build 4a, the check screening (macro <place> above does the same for any place): slot 1 of row 1; 0 closes it.
				if (FCString::Atoi(*Args[1]) != 0)
				{
					OpenMacroWindow(PersonalUIShortcuts::PlaceOf(0, 0), TEXT("console"));
				}
				else
				{
					CloseMacroWindow(TEXT("console"));
				}
			}
			else if (Verb == TEXT("changers"))
			{
				BindChangers(TEXT("console"));
			}
			else if (Verb == TEXT("testwar"))
			{
				// After-merge build 4a, the check screening: five fire war spells on slots 8 to 12 of row 1, known or not. A volley and a blast
				// of level 1 do not exist in every element (the DAT's war spells, ACE.Personal.UI.ShortcutElements.Dat): those two are of level 3.
				namespace EL = PersonalUIShortcutElements;
				const EL::FTable& T = EL::Table();
				const FIntPoint Forms[] = {{EL::Bolt, 1}, {EL::Arc, 1}, {EL::Streak, 1}, {EL::Volley, 3}, {EL::Blast, 3}};
				for (int32 I = 0; I < UE_ARRAY_COUNT(Forms); ++I)
				{
					const int32 Spell = EL::SpellAt(T, Forms[I].X, Forms[I].Y, EL::Fire);
					const EL::FSpellFacts* Facts = T.Facts.Find(Spell);
					if (Spell && Facts)
					{
						Bind(PersonalUIShortcuts::PlaceOf(0, 7 + I), FSlot::MakeSpell(Spell, Facts->Name, int32(Facts->Icon)), TEXT("testwar"));
					}
					else
					{
						Log(FString::Printf(TEXT("testwar: no fire %s of level %d (no spell table yet?)"), EL::FormName(Forms[I].X), Forms[I].Y));
					}
				}
			}
			else if (Verb == TEXT("changer") && Args.Num() > 1)
			{
				const int32 Element = PersonalUIShortcutElements::FromName(Args[1]);
				if (Element == INDEX_NONE)
				{
					Log(FString::Printf(TEXT("changer: '%s' is not an element (fire, frost, acid, lightning, pierce, bludgeon, slash)"), *Args[1]));
				}
				else
				{
					UseChanger(Element, TEXT("console"));
				}
			}
			else if (Verb == TEXT("testessence") && Args.Num() > 1)
			{
				// After-merge build 4b, the check screening: the marks named, any of cast, paused, fill; 0 ends it. Fixes after build 4b: empty
				// (the blocked symbol) is no longer drawn; the word is passed over.
				if (Args[1] == TEXT("0"))
				{
					SetTestEssenceMarks({});
				}
				else
				{
					FEssenceMarks Marks;
					for (int32 I = 1; I < Args.Num(); ++I)
					{
						const FString W = Args[I].ToLower();
						Marks.bCast |= W == TEXT("cast");
						Marks.bPaused |= W == TEXT("paused");
						Marks.bFill |= W == TEXT("fill");
						Marks.bIdle |= W == TEXT("idle");
					}
					SetTestEssenceMarks(Marks);
				}
			}
			else if (Verb == TEXT("testuses") && Args.Num() > 1)
			{
				// Fixes after build 4b, the check screening: the uses left drawn on slot 1 of row 1 of the page shown; off ends it.
				if (Args[1].Equals(TEXT("off"), ESearchCase::IgnoreCase))
				{
					SetTestUses({});
				}
				else if (Args[1].IsNumeric())
				{
					SetTestUses({{PersonalUIShortcuts::PlaceOf(0, 0), FMath::Max(0, FCString::Atoi(*Args[1]))}});
				}
				else
				{
					Log(FString::Printf(TEXT("testuses: '%s' is not a number or off"), *Args[1]));
				}
			}
			else if (Verb == TEXT("essence") && Args.Num() > 4)
			{
				// After-merge build 4b: a real essence's row in a slot of the page shown, as its menu switches it.
				const int32 Row = FCString::Atoi(*Args[1]) - 1, Column = FCString::Atoi(*Args[2]) - 1;
				const FString Which = Args[3].ToLower();
				const int32 Place = Row >= 0 && Row < PersonalUIShortcuts::MaxRows && Column >= 0 && Column < PersonalUIShortcuts::Columns ? PersonalUIShortcuts::PlaceOf(Row, Column) : INDEX_NONE;
				if (Place == INDEX_NONE || (Which != TEXT("autocast") && Which != TEXT("autofill")))
				{
					Log(TEXT("essence: <row 1-4> <slot 1-12> autocast|autofill 0|1"));
				}
				else if (!IsEssenceAt(Place))
				{
					Log(FString::Printf(TEXT("essence: row %d, slot %d holds no summoning essence"), Row + 1, Column + 1));
				}
				else
				{
					SetEssenceRow(Book().Page, Place, Which == TEXT("autocast"), FCString::Atoi(*Args[4]) != 0, TEXT("console"));
				}
			}
			else if (Verb == TEXT("range"))
			{
				// Range (the mode, the target, the distances and each showing attack slot's limit and flag) | range 0|1 (the option).
				if (Args.Num() > 1)
				{
					SetRangeIndicator(FCString::Atoi(*Args[1]) != 0);
				}
				const FString Text = DescribeRange();
				TArray<FString> Lines;
				Text.ParseIntoArrayLines(Lines);
				for (const FString& Line : Lines)
				{
					Log(TEXT("range: ") + Line.TrimStart());
				}
			}
			else if (Verb == TEXT("testcooldown") && Args.Num() > 1)
			{
				SetTestCooldown(PersonalUIShortcuts::PlaceOf(0, 0), FMath::Max(0.0, FCString::Atod(*Args[1])));
			}
			else if (Verb == TEXT("pulse"))
			{
				SetMacroPulseHold(Args.Num() > 1 ? TOptional<int32>(FMath::Clamp(FCString::Atoi(*Args[1]), 0, 100)) : TOptional<int32>());
			}
			else if ((Verb == TEXT("macrofunction") || Verb == TEXT("macrobutton") || Verb == TEXT("castrow") || Verb == TEXT("macroicon") || Verb == TEXT("macrotab")) && Args.Num() > 1)
			{
				// Automation build B, for a test run: the macro window's function selector, its buttons and its Casting Items' rows.
				const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(MacroWindow());
				FString Rest;
				for (int32 I = 1; I < Args.Num(); ++I)
				{
					Rest += (I > 1 ? TEXT(" ") : TEXT("")) + Args[I];
				}
				if (!W)
				{
					Log(FString::Printf(TEXT("%s: no macro window"), *Verb));
				}
				else if (Verb == TEXT("macrofunction"))
				{
					int32 N = FCString::Atoi(*Rest) - 1;
					for (int32 I = 0; N < 0 && I < PersonalUIShortcutMacro::NumFunctions; ++I)
					{
						N = Rest.Equals(PersonalUIShortcutMacro::FunctionName(PersonalUIShortcutMacro::EFunction(I)), ESearchCase::IgnoreCase) ? I : N;
					}
					if (N >= 0 && N < PersonalUIShortcutMacro::NumFunctions)
					{
						W->ChooseFunction(PersonalUIShortcutMacro::EFunction(N));
					}
				}
				else if (Verb == TEXT("macrotab"))
				{
					// Automation build B tabs, for a test run: a tab shown as its click shows it.
					W->ShowTab(Rest.Equals(TEXT("function"), ESearchCase::IgnoreCase) ? PersonalUIShortcutMacro::ETab::Function : PersonalUIShortcutMacro::ETab::Macro, TEXT("console"));
				}
				else if (Verb == TEXT("macroicon"))
				{
					const TArray<uint32> Icons = W->PageIcons();
					const int32 N = FCString::Atoi(*Rest) - 1;
					if (Icons.IsValidIndex(N))
					{
						W->PickIcon(Icons[N]);
					}
				}
				else if (Verb == TEXT("castrow"))
				{
					if (const TSharedPtr<SPersonalUIItemList> L = W->GetCastingList())
					{
						L->Select(FCString::Atoi(*Rest) - 1);
						Log(FString::Printf(TEXT("castrow: row %d selected"), L->GetSelected() + 1));
					}
				}
				else
				{
					TSharedPtr<SPersonalUIButton> B = W->GetButton(Rest);
					if (!B && W->GetCastingList())
					{
						B = W->GetCastingList()->GetButton(Rest);
					}
					const bool bAvailable = B && B->IsEnabled();
					Log(FString::Printf(TEXT("macrobutton '%s': %s"), *Rest, !B ? TEXT("no such button") : bAvailable ? TEXT("clicked") : TEXT("not available")));
					if (bAvailable)
					{
						B->Click();
					}
				}
			}
			else if ((Verb == TEXT("castselect") || Verb == TEXT("castdrop")) && Args.Num() > 1)
			{
				// Automation build B, for a test run: the first carried item of a class selected alone in the Backpack, or dropped. The Auto Buff and Summon build: or
				// the carried item of an id given in hex with 0x.
				const bool bId = Args[1].StartsWith(TEXT("0x"));
				const int32 Wcid = bId ? int32(uint32(FCString::Strtoui64(*Args[1].RightChop(2), nullptr, 16))) : FCString::Atoi(*Args[1]);
				const FWorld& W = PersonalUIShortcutBarsData::WorldNow();
				const FACEWorldObject* Item = W.Inventory.FindByPredicate([Wcid, bId](const FACEWorldObject& O) { return bId ? O.Guid == Wcid : O.WeenieClassId == Wcid; });
				if (Item && Verb == TEXT("castselect"))
				{
					PersonalUIBackpack::Selection().Set({Item->Guid});
				}
				else if (Item && Client())
				{
					Client()->SendDropItem(Item->Guid);
				}
				Log(FString::Printf(TEXT("%s %d: 0x%08X '%s'"), *Verb, Wcid, uint32(Item ? Item->Guid : 0), Item ? *Item->Name : TEXT("none carried")));
			}
			else if (Verb == TEXT("castpick") && Args.Num() > 1)
			{
				// Automation build B, for a test run: an item on the ground near the character, by its id, picked up into the main pack.
				const int32 Guid = int32(uint32(FCString::Strtoui64(*Args[1], nullptr, 16)));
				UACEClientSubsystem* C = Client();
				FACEWorldObject Item;
				const bool bKnown = C && C->GetWorldObject(Guid, Item);
				if (bKnown && C->GetPlayerGuid())
				{
					C->SendPutItemInContainer(Guid, C->GetPlayerGuid(), 0);
				}
				Log(FString::Printf(TEXT("castpick 0x%08X: %s"), uint32(Guid), bKnown ? *FString::Printf(TEXT("'%s' asked into the pack"), *Item.Name) : TEXT("not known to the client")));
			}
			else if (Verb == TEXT("castuse") && Args.Num() > 1)
			{
				// Automation build B, for a test run: a carried item used by its id (an item put back as it was).
				const int32 Guid = int32(uint32(FCString::Strtoui64(*Args[1], nullptr, 16)));
				const bool bCarried = IsCarried(Guid);
				if (bCarried && UseCalls().UseItem)
				{
					UseCalls().UseItem(Guid);
				}
				Log(FString::Printf(TEXT("castuse 0x%08X: %s"), uint32(Guid), bCarried ? TEXT("used") : TEXT("not carried")));
			}
			else if (Verb == TEXT("macrofield") && Args.Num() > 2)
			{
				// The macro window's fields as typed (a backslash and n: a new line): name, commands, delay, search.
				FString Text;
				for (int32 I = 2; I < Args.Num(); ++I)
				{
					Text += (I > 2 ? TEXT(" ") : TEXT("")) + Args[I];
				}
				Text.ReplaceInline(TEXT("\\n"), TEXT("\n"));
				PersonalUIShortcutBarsWidgets::SetMacroField(Args[1], Text);
			}
			else if (Verb == TEXT("where") && Args.Num() > 1)
			{
				const FString What = FString::Join(TArrayView<const FString>(Args), TEXT(" "));
				FVector2D At = FVector2D::ZeroVector;
				const bool bFound = PersonalUIShortcutBarsWidgets::WherePoint(Args, At);
				Log(bFound ? FString::Printf(TEXT("%s = %d %d"), *What, FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y)) : FString::Printf(TEXT("%s = none"), *What));
				return;
			}
			Log(Describe());
		}));
}
