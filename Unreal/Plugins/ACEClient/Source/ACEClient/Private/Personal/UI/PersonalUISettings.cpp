#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIInterfaceLook.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUISettingsConfig.h"
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUISettingsSave.h"
#include "Personal/UI/PersonalUIChatFilters.h"
#include "Personal/UI/PersonalUIHeadTable.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Misc/App.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <windows.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACECharacterOptions.h"
#include "ACEClientSubsystem.h"
#include "ACEPlayerController.h"
#include "ACERetailChat.h"
#include "ACEDesktopDisplay.h"
#include "UI/ACEUIGameplayBinder.h"
#include "Personal/UI/PersonalHealthBars.h"
#include "Personal/UI/PersonalUILists.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"

namespace PersonalUISettings
{
namespace
{
	struct FState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		const FEnv* TestEnv = nullptr;
		TArray<TWeakPtr<SPersonalUISettingsPage>> Pages;
		TArray<int32> TakeoverIds;
		EPersonalUISettingsPage Last = EPersonalUISettingsPage::GamePlay;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	/** UI fixes, test runs (frames start|stop): the frame times recorded between the two. */
	struct FFrames
	{
		bool bOn = false;
		TArray<float> Ms;
	};

	FFrames& Frames()
	{
		static FFrames F;
		return F;
	}

	/**
	 * Test runs: what to add to a widget's Slate position for a point on the desktop. Borderless and fullscreen: nothing. A window with
	 * the system's frame: its client area's top left less the window's own place (the frame's title bar and border).
	 */
	FVector2f DesktopOffset(const TSharedPtr<SWidget>& Widget)
	{
		FVector2f Out = FVector2f::ZeroVector;
#if PLATFORM_WINDOWS
		const TSharedPtr<SWindow> Window = Widget && FSlateApplication::IsInitialized() ? FSlateApplication::Get().FindWidgetWindow(Widget.ToSharedRef()) : nullptr;
		if (Window && Window->GetNativeWindow())
		{
			POINT Client = {0, 0};
			if (::ClientToScreen(static_cast<HWND>(Window->GetNativeWindow()->GetOSWindowHandle()), &Client))
			{
				Out = FVector2f(float(Client.x), float(Client.y)) - FVector2f(Window->GetPositionInScreen());
			}
		}
#endif
		return Out;
	}

	UACEUIGameplayBinder* Binder()
	{
		return RetailBinder();
	}

	void Log(const FString& Line)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Settings %s"), *Line);
	}

	int32 SettingsSection()
	{
		return PersonalUIMenu::FindSection(TEXT("Settings"));
	}

	const FEnv& LiveEnv()
	{
		static FEnv E = []
		{
			FEnv Out;
			Out.Options1 = [] { UACEClientSubsystem* C = Client(); return C ? C->GetCharacterOptions1() : 0u; };
			Out.Options2 = [] { UACEClientSubsystem* C = Client(); return C ? C->GetCharacterOptions2() : 0u; };
			Out.SendOption = [](int32 Option, bool bOn) { if (UACEClientSubsystem* C = Client()) C->SendSetSingleCharacterOption(Option, bOn); };
			Out.SyncRetailOption = [](int32 Option, bool bOn) { FPersonalNewInterface::SyncRetailCharacterOption(Binder(), Option, bOn); };
			Out.ChatFilter = [](int32 Window) { return FPersonalNewInterface::RetailChatFilter(Binder(), Window); };
			Out.SetChatFilters = [](const TArray<uint64>& Masks) { FPersonalNewInterface::SetRetailChatFilters(Binder(), Masks); };
			Out.ChatOpacity = [] { return FPersonalNewInterface::RetailChatOpacity(Binder()); };
			Out.SetChatOpacity = [](float Inactive, float Active) { FPersonalNewInterface::SetRetailChatOpacity(Binder(), Inactive, Active); };
			Out.ClickRetail = [](const FString& Name) { return FPersonalNewInterface::ClickRetailOption(Binder(), Name); };
			return Out;
		}();
		return E;
	}

	const FEnv& Env()
	{
		const FState& S = State();
		return S.TestEnv ? *S.TestEnv : LiveEnv();
	}

	uint32 Live1() { return Env().Options1 ? Env().Options1() : 0u; }
	uint32 Live2() { return Env().Options2 ? Env().Options2() : 0u; }

	bool BitOf(const FACECharacterOptionDesc& D, uint32 W1, uint32 W2)
	{
		return ((D.bInOptions2 ? W2 : W1) & D.Flag) != 0;
	}

	TArray<uint64> LiveChat()
	{
		TArray<uint64> Out;
		for (int32 W = 0; W < NumChatWindows; ++W)
		{
			Out.Add(Env().ChatFilter ? Env().ChatFilter(W) : 0);
		}
		return Out;
	}

	FVector2D LiveOpacity()
	{
		return Env().ChatOpacity ? Env().ChatOpacity() : FVector2D(.5f, 1.f);
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Settings"),
		TEXT("New interface, the Settings pages (stage E5; UI fixes: every option in effect at once). No argument: the state. option <hex> <0|1>: a Character ")
		TEXT("option; defaults: Character's Defaults (no question). chat <window 0-4> <group 0-14> <0|1>: a Chat check box; opacity <inactive|active> <0-1>; ")
		TEXT("chatdefaults. button <label>: a Game Play button. look background <0-5>; look <main|pack|target> <20-100>; ")
		TEXT("snap <0|1>. cfg <key> <value>: a Config option; cfgdefaults. askdefaults <character|chat|config|keybinds>: the Defaults question. save: writes a waiting change now. retail <character|chat|config|configend>: retail's options panel (new interface off). scroll <top|end>; health <0|1>; optionskey (the Options action as its key sends it); selectmana."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			const FString A0 = Args.Num() ? Args[0].ToLower() : FString();
			auto Num = [&Args](int32 I) { return Args.IsValidIndex(I) ? FCString::Atof(*Args[I]) : 0.f; };
			if (A0 == TEXT("option") && Args.Num() >= 3)
			{
				SetCharacterOption(FParse::HexNumber(*Args[1]), Args[2] != TEXT("0"), TEXT("console"));
			}
			else if (A0 == TEXT("defaults")) { DefaultsCharacter(TEXT("console")); }
			else if (A0 == TEXT("chat") && Args.Num() >= 4) { SetChatGroup(int32(Num(1)), int32(Num(2)), Args[3] != TEXT("0"), TEXT("console")); }
			else if (A0 == TEXT("opacity") && Args.Num() >= 3) { SetChatOpacity(Args[1].Equals(TEXT("active"), ESearchCase::IgnoreCase), Num(2)); }
			else if (A0 == TEXT("chatdefaults")) { DefaultsChat(TEXT("console")); }
			else if (A0 == TEXT("save")) { PersonalUISettingsSave::SaveNow(TEXT("console")); }
			else if (A0 == TEXT("frames") && Args.Num() >= 2)
			{
				// Test runs: the frame times between start and stop <label> (a slider's drag), as PersonalTestRun lines.
				FFrames& F = Frames();
				if (Args[1].Equals(TEXT("start"), ESearchCase::IgnoreCase))
				{
					F.bOn = true;
					F.Ms.Reset();
				}
				else
				{
					F.bOn = false;
					float Sum = 0.f, Max = 0.f;
					for (const float M : F.Ms)
					{
						Sum += M;
						Max = FMath::Max(Max, M);
					}
					TArray<float> Sorted = F.Ms;
					Sorted.Sort();
					UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: frames %s: %d frames, average %.2f ms, median %.2f ms, max %.2f ms"), Args.Num() > 2 ? *Args[2] : TEXT("-"),
						F.Ms.Num(), F.Ms.Num() ? Sum / F.Ms.Num() : 0.f, Sorted.Num() ? Sorted[Sorted.Num() / 2] : 0.f, Max);
				}
			}
			else if (A0 == TEXT("where") && Args.Num() >= 3)
			{
				// Test runs: a control's middle on the front window's Settings page in desktop pixels (check, slider, select, button,
				// row <command label>); a slider also gives its track's left and right. A control outside its scroll box's view is
				// scrolled to and answered "scrolled" (the next where finds it in view).
				const FString Kind = Args[1].ToLower();
				FString Label;
				for (int32 I = 2; I < Args.Num(); ++I)
				{
					Label += (I > 2 ? TEXT(" ") : TEXT("")) + Args[I];
				}
				TSharedPtr<SPersonalUISettingsPage> Page;
				for (const TSharedRef<SPersonalUISettingsPage>& P : Pages())
				{
					if (P->GetWindowId() == PersonalUIMenu::FrontWindow())
					{
						Page = P;
					}
				}
				TSharedPtr<SWidget> Found;
				FString PlacedName;
				if (Page)
				{
					if (Kind == TEXT("check")) { Found = Page->GetCheck(Label); PlacedName = Page->GetPlaced().Contains(TEXT("content:check ") + Label) ? TEXT("content:check ") + Label : TEXT("content:toggle ") + Label; }
					else if (Kind == TEXT("slider")) { Found = Page->GetSlider(Label); PlacedName = TEXT("content:slider track ") + Label; }
					else if (Kind == TEXT("select")) { Found = Page->GetSelect(Label); PlacedName = TEXT("content:select ") + Label; }
					else if (Kind == TEXT("button")) { Found = Page->GetButton(Label); }
					else if (Kind == TEXT("rowat"))
					{
						// The nth command (0 the first) of the Keybinds group shown.
						const TArray<PersonalUIKeybinds::FCommand> Shown = PersonalUIKeybinds::CommandsOf(Page->GetKeyGroup());
						const int32 N = FCString::Atoi(*Label);
						if (Shown.IsValidIndex(N))
						{
							Found = Page->GetKeyRow(Shown[N].Key);
							PlacedName = FString::Printf(TEXT("content:row ground %d"), N);
							UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: rowat %d is %s"), N, *Shown[N].Label);
						}
					}
					else if (Kind == TEXT("option"))
					{
						// A row of an open select's list: option <select label>|<index>.
						FString SelectLabel, Index;
						Label.Split(TEXT("|"), &SelectLabel, &Index, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
						const TSharedPtr<SPersonalUISelect> Select = Page->GetSelect(SelectLabel);
						const TSharedPtr<SPersonalUISelectList> List = Select ? Select->GetList() : nullptr;
						if (List)
						{
							const FGeometry& G = List->GetTickSpaceGeometry();
							const int32 Step = PersonalUIScale::Step();
							const float RowH = float(PersonalUISizes::Px(PersonalUISizes::ESize::MenuRowHeight, Step));
							const float Border = float(PersonalUISizes::CssPx(2.f, Step));
							const int32 Row = FCString::Atoi(*Index) - List->GetFirstRow();
							const FVector2f Min = G.GetAbsolutePosition() + DesktopOffset(List);
							UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: where option %s = %d %d | %d %d | %d %d"), *Label, FMath::RoundToInt(Min.X + G.GetAbsoluteSize().X / 2.f),
								FMath::RoundToInt(Min.Y + Border + RowH * (float(Row) + .5f)), 0, 0, 0, 0);
						}
						else
						{
							UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: where option %s = none"), *Label);
						}
						return;
					}
					else if (Kind == TEXT("row"))
					{
						for (const PersonalUIKeybinds::FCommand& C : PersonalUIKeybinds::Commands())
						{
							if (C.Label.Equals(Label, ESearchCase::IgnoreCase))
							{
								Found = Page->GetKeyRow(C.Key);
							}
						}
					}
				}
				const TSharedPtr<SPersonalUIScrollBox> Box = Page ? Page->GetScrollBox() : nullptr;
				const FIntRect* Placed = Page && !PlacedName.IsEmpty() ? Page->GetPlaced().Find(PlacedName) : nullptr;
				// A control in the scroll box: its place from where it is in the content and the box's offset (a control out of view is not
				// painted, so its painted place is old). Scrolled first when it is not wholly in view; answered once in view.
				TOptional<float> ContentY;
				if (Found && Box && Placed)
				{
					// On Chat the table's head stays over the box's top; a row under it is out of view.
					const float Head = Page->GetHeadTable() ? float(Page->GetHeadTable()->GetHeadPx()) : 0.f;
					const float View = float(Box->ViewPx()), Offset = Box->GetOffsetPx();
					if (float(Placed->Min.Y) < Offset + Head || float(Placed->Max.Y) > Offset + View)
					{
						Box->SetOffsetPx(FMath::Clamp(float(Placed->Min.Y) - View / 3.f, 0.f, Box->MaxOffsetPx()));
						UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: where %s %s = scrolled"), *Kind, *Label);
						return;
					}
					ContentY = Box->GetTickSpaceGeometry().GetAbsolutePosition().Y + float(Placed->Min.Y + Placed->Max.Y) / 2.f - Offset;
				}
				if (Found)
				{
					const FGeometry& G = Found->GetTickSpaceGeometry();
					const FVector2f Shift = DesktopOffset(Found);
					const FVector2f Min = G.GetAbsolutePosition() + Shift, Size = G.GetAbsoluteSize();
					if (ContentY.IsSet())
					{
						ContentY = ContentY.GetValue() + Shift.Y;
					}
					UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: where offset %.0f %.0f"), Shift.X, Shift.Y);
					// Middle | left end | right end, each "x y" (a run's mark takes one pair; a slider's drag goes from one end to the other).
					const int32 Y = FMath::RoundToInt(ContentY.IsSet() ? ContentY.GetValue() : Min.Y + Size.Y / 2.f);
					UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: where %s %s = %d %d | %d %d | %d %d"), *Kind, *Label, FMath::RoundToInt(Min.X + Size.X / 2.f), Y,
						FMath::RoundToInt(Min.X + 2.f), Y, FMath::RoundToInt(Min.X + Size.X - 3.f), Y);
				}
				else
				{
					UE_LOG(LogTemp, Display, TEXT("PersonalTestRun: where %s %s = none"), *Kind, *Label);
				}
				return;
			}
			else if (A0 == TEXT("askdefaults") && Args.Num() >= 2)
			{
				const FString What = Args[1].ToLower();
				AskDefaults(What == TEXT("chat") ? EPersonalUISettingsPage::Chat : What == TEXT("config") ? EPersonalUISettingsPage::Config
					: What == TEXT("keybinds") ? EPersonalUISettingsPage::Keybinds : EPersonalUISettingsPage::Character, TEXT("console"));
			}
			else if (A0 == TEXT("button") && Args.Num() >= 2)
			{
				FString Label;
				for (int32 I = 1; I < Args.Num(); ++I)
				{
					Label += (I > 1 ? TEXT(" ") : TEXT("")) + Args[I];
				}
				ClickGamePlay(Label, TEXT("console"));
			}
			else if (A0 == TEXT("look") && Args.Num() >= 3)
			{
				const FString What = Args[1].ToLower();
				if (What == TEXT("background")) { PersonalUIInterfaceLook::SetBackground(int32(Num(2))); }
				else
				{
					using PersonalUIInterfaceLook::EOpacity;
					PersonalUIInterfaceLook::SetOpacity(What == TEXT("pack") ? EOpacity::PackWindow : What == TEXT("target") ? EOpacity::TargetBar : EOpacity::MainWindow, int32(Num(2)));
				}
			}
			else if (A0 == TEXT("snap") && Args.Num() >= 2) { PersonalUIWindowSettings::SetSnapSaved(Args[1] != TEXT("0")); }
			else if (A0 == TEXT("cfg") && Args.Num() >= 3)
			{
				// A number for sliders, check boxes (0/1) and a select's index; a text for Resolution and Frame Limit.
				if (Args[1] == TEXT("Resolution") || Args[1] == TEXT("FrameLimit"))
				{
					PersonalUISettingsConfig::SetText(Args[1], FString::Join(TArrayView<const FString>(Args).RightChop(2), TEXT(" ")));
				}
				else
				{
					PersonalUISettingsConfig::SetValue(Args[1], Num(2));
				}
			}
			else if (A0 == TEXT("scroll") && Args.Num() >= 2)
			{
				// The front window's Settings page scrolled to its top or end (screenshots of Character and Config).
				for (const TSharedRef<SPersonalUISettingsPage>& P : Pages())
				{
					if (P->GetWindowId() == PersonalUIMenu::FrontWindow() && P->GetScrollBox())
					{
						P->GetScrollBox()->SetOffsetPx(Args[1].Equals(TEXT("end"), ESearchCase::IgnoreCase) ? P->GetScrollBox()->MaxOffsetPx() : 0.f);
					}
				}
			}
			else if (A0 == TEXT("health") && Args.Num() >= 2) { PersonalHealthBars::SetOn(Args[1] != TEXT("0")); }
			else if (A0 == TEXT("optionskey"))
			{
				// Test runs: the Options action (O, F11) as its key sends it: retail's ToggleGameplayPanel with no tab.
				if (UACEUIGameplayBinder* B = RetailBinder())
				{
					B->ToggleGameplayPanel(TEXT("OptionsPanel_Field"), FString());
				}
			}
			else if (A0 == TEXT("selectmana"))
			{
				// Test runs: selects an own item with mana (one known to have mana first, else the first wielded item), for the target
				// bar's mana meter.
				if (UACEClientSubsystem* C = Client())
				{
					const int32 Me = C->GetPlayerGuid();
					int32 Pick = 0;
					for (const FACEWorldObject& O : C->GetWorldObjects())
					{
						const bool bOwn = O.WielderId == Me || O.ContainerId == Me;
						if (bOwn && O.ItemMaximumMana > 0)
						{
							Pick = O.Guid;
							break;
						}
						if (bOwn && O.WielderId == Me && Pick == 0)
						{
							Pick = O.Guid;
						}
					}
					if (Pick)
					{
						C->SelectObject(Pick);
					}
					Log(FString::Printf(TEXT("selectmana: 0x%08X"), uint32(Pick)));
				}
			}
			else if (A0 == TEXT("retail") && Args.Num() >= 2)
			{
				// Test runs with the new interface off: retail's options panel on a tab (Character, Chat, Config; configend: Config
				// scrolled to its end), as its keys open it.
				UACEUIGameplayBinder* B = RetailBinder();
				const FString Tab = Args[1].ToLower();
				if (Tab == TEXT("configend"))
				{
					FPersonalNewInterface::OpenRetailConfigPage(B, true);
				}
				else if (B)
				{
					B->ToggleGameplayPanel(TEXT("OptionsPanel_Field"), Tab == TEXT("character") ? TEXT("CharacterSettingsPage") : Tab == TEXT("chat") ? TEXT("ChatPage") : TEXT("ConfigPage"));
				}
				Log(FString::Printf(TEXT("retail options panel, tab %s (console)"), *Args[1]));
			}
			else if (A0 == TEXT("cfgdefaults")) { PersonalUISettingsConfig::Defaults(TEXT("console")); }
			Log(Describe());
		}));
}

void SetClientSource(TFunction<UACEClientSubsystem*()> Source)
{
	State().ClientSource = MoveTemp(Source);
}

UACEClientSubsystem* Client()
{
	const FState& S = State();
	return S.ClientSource ? S.ClientSource() : nullptr;
}

APlayerController* PlayerController()
{
	UACEClientSubsystem* C = Client();
	UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
	return GI ? GI->GetFirstLocalPlayerController() : nullptr;
}

UACEUIGameplayBinder* RetailBinder()
{
	AACEPlayerController* PC = Cast<AACEPlayerController>(PlayerController());
	return PC ? PC->GetActionDeckBinder() : nullptr;
}

void Tick(float)
{
	FState& S = State();
	if (Frames().bOn)
	{
		Frames().Ms.Add(float(FApp::GetDeltaTime() * 1000.0));
	}
	S.Pages.RemoveAll([](const TWeakPtr<SPersonalUISettingsPage>& P) { return !P.IsValid(); });
	// A display change waits for Keep or Revert: when it ends, the Config pages show what is in effect (after a Revert the old
	// display and size: the selects go back), set in place.
	static bool bWasPending = false;
	const bool bPending = FACEDesktopDisplay::IsModeChangePending();
	if (bWasPending && !bPending)
	{
		PersonalUISettingsConfig::NoteLiveChanged();
	}
	bWasPending = bPending;
	// UI fixes: a change waiting to be written is written a second after the last one, and at once at a logout.
	const UACEClientSubsystem* C = Client();
	PersonalUISettingsSave::NoteWorld(C && C->GetSessionState() == EACESessionState::InWorld);
	PersonalUISettingsSave::Tick();
}

TSharedRef<SPersonalUISettingsPage> MakePage(const FString& WindowId, EPersonalUISettingsPage Page)
{
	FState& S = State();
	S.Last = Page;
	TSharedRef<SPersonalUISettingsPage> NewPage = SNew(SPersonalUISettingsPage).WindowId(WindowId).Page(Page);
	S.Pages.Add(NewPage);
	return NewPage;
}

TArray<TSharedRef<SPersonalUISettingsPage>> Pages()
{
	TArray<TSharedRef<SPersonalUISettingsPage>> Out;
	for (const TWeakPtr<SPersonalUISettingsPage>& Weak : State().Pages)
	{
		if (const TSharedPtr<SPersonalUISettingsPage> P = Weak.Pin())
		{
			Out.Add(P.ToSharedRef());
		}
	}
	return Out;
}

EPersonalUISettingsPage LastPage()
{
	return State().Last;
}

FString PageName(EPersonalUISettingsPage Page)
{
	return PersonalUIMenu::PageName(SettingsSection(), int32(Page));
}

// --- Lists -------------------------------------------------------------------------------------------------------------------

FString TitleCase(const FString& Text)
{
	static const TSet<FString> Small = {TEXT("a"), TEXT("an"), TEXT("the"), TEXT("and"), TEXT("or"), TEXT("nor"), TEXT("but"), TEXT("as"), TEXT("at"),
		TEXT("by"), TEXT("for"), TEXT("in"), TEXT("of"), TEXT("on"), TEXT("to"), TEXT("with")};
	TArray<FString> Words;
	Text.ParseIntoArray(Words, TEXT(" "), true);
	for (int32 W = 0; W < Words.Num(); ++W)
	{
		// Each part of a hyphenated word (Auto-Target, Right-Click).
		TArray<FString> Parts;
		Words[W].ParseIntoArray(Parts, TEXT("-"), false);
		for (int32 P = 0; P < Parts.Num(); ++P)
		{
			FString& Part = Parts[P];
			// Stage F side item 3 (gvbz, 2026-11-29): the last word is always capitalized (Zoom Camera In).
			const bool bSmall = W > 0 && W < Words.Num() - 1 && P == 0 && Small.Contains(Part.ToLower());
			if (!Part.IsEmpty() && !bSmall)
			{
				Part[0] = FChar::ToUpper(Part[0]);
			}
		}
		Words[W] = FString::Join(Parts, TEXT("-"));
	}
	return FString::Join(Words, TEXT(" "));
}

const TArray<FCharacterRow>& CharacterRows()
{
	static const TArray<FCharacterRow> Rows = []
	{
		// The binder's OptionsRows (retail's gmCharacterSettingsUI::InitOptions), in its order and under its headings.
		TArray<FCharacterRow> Out;
		auto Section = [&Out](const TCHAR* Title, std::initializer_list<int32> Ids)
		{
			Out.Add({INDEX_NONE, Title});
			for (const int32 Id : Ids)
			{
				if (const FACECharacterOptionDesc* O = ACECharacterOptions::Find(Id))
				{
					Out.Add({Id, TitleCase(O->Label)});
				}
			}
		};
		Section(TEXT("UI Behavior"), {0x07, 0x22, 0x29});
		Section(TEXT("UI Display"), {0x0E, 0x08, 0x14, 0x13, 0x15, 0x04, 0x30, 0x05, 0x16, 0x1A, 0x2D, 0x21, 0x2C, 0x2F, 0x32, 0x33});
		Section(TEXT("Grouping"), {0x01, 0x02, 0x18, 0x0F, 0x11, 0x12});
		Section(TEXT("Other Players"), {0x10, 0x09, 0x06, 0x03, 0x17, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x28, 0x27});
		Section(TEXT("Character Behavior"), {0x0A, 0x0C, 0x0D, 0x00, 0x19, 0x2A, 0x2B});
		Section(TEXT("Chat"), {0x0B, 0x1B, 0x23, 0x24, 0x25, 0x26, 0x2E, 0x34});
		return Out;
	}();
	return Rows;
}

const TArray<FChatGroup>& ChatGroups()
{
	static const TArray<FChatGroup> Groups = []
	{
		TArray<FChatGroup> Out;
		for (const ACERetailChat::FFilterGroup& G : ACERetailChat::FilterGroups)
		{
			Out.Add({TitleCase(G.Label), G.Mask});
		}
		return Out;
	}();
	return Groups;
}

bool HasGroup(uint64 WindowMask, int32 Group)
{
	return ChatGroups().IsValidIndex(Group) && (WindowMask & ChatGroups()[Group].Mask) == ChatGroups()[Group].Mask;
}

uint64 WithGroup(uint64 WindowMask, int32 Group, bool bOn)
{
	if (!ChatGroups().IsValidIndex(Group))
	{
		return WindowMask;
	}
	const uint64 M = ChatGroups()[Group].Mask;
	return bOn ? (WindowMask | M) : (WindowMask & ~M);
}

// --- Character options --------------------------------------------------------------------------------------------------------

bool IsOptionSet(int32 Option)
{
	const FACECharacterOptionDesc* D = ACECharacterOptions::Find(Option);
	return D && BitOf(*D, Live1(), Live2());
}

void SetOption(int32 Option, bool bOn, const TCHAR* Source)
{
	Log(FString::Printf(TEXT("option 0x%02X (%s): %s (SetSingleCharacterOption)"), Option, Source, bOn ? TEXT("on") : TEXT("off")));
	if (Env().SendOption)
	{
		Env().SendOption(Option, bOn);
	}
	if (Env().SyncRetailOption)
	{
		Env().SyncRetailOption(Option, bOn);
	}
}

bool SetCharacterOption(int32 Option, bool bOn, const TCHAR* Source)
{
	// Only what changes is sent (the check box shows the client's option, which follows what it sends).
	if (!ACECharacterOptions::Find(Option) || IsOptionSet(Option) == bOn)
	{
		return false;
	}
	PersonalUISettingsSave::FHold Hold(TEXT("Character"));
	SetOption(Option, bOn, Source);
	return true;
}

int32 DefaultsCharacter(const TCHAR* Source)
{
	// Only the page's options: the bits of options not on this page (mouse turning) stay.
	int32 Sent = 0;
	for (const FCharacterRow& R : CharacterRows())
	{
		if (const FACECharacterOptionDesc* D = R.Option == INDEX_NONE ? nullptr : ACECharacterOptions::Find(R.Option))
		{
			Sent += SetCharacterOption(R.Option, BitOf(*D, ACECharacterOptions::Options1Default, ACECharacterOptions::Options2Default), Source) ? 1 : 0;
		}
	}
	Log(FString::Printf(TEXT("Character Defaults (%s): %d option(s) sent"), Source, Sent));
	return Sent;
}

// --- Chat -------------------------------------------------------------------------------------------------------------------

uint64 ChatFilter(int32 Window)
{
	return Env().ChatFilter ? Env().ChatFilter(Window) : 0;
}

FVector2D ChatOpacity()
{
	return LiveOpacity();
}

void SetChatGroup(int32 Window, int32 Group, bool bOn, const TCHAR* Source)
{
	// The main window always shows Gameplay (retail has no box for it).
	TArray<uint64> Masks = LiveChat();
	if (!Masks.IsValidIndex(Window) || (Window == 0 && Group == 0))
	{
		return;
	}
	const uint64 Before = Masks[Window];
	Masks[Window] = WithGroup(Masks[Window], Group, bOn);
	if (Masks[Window] == Before)
	{
		return;
	}
	PersonalUISettingsSave::FHold Hold(TEXT("Chat"));
	if (Env().SetChatFilters)
	{
		Env().SetChatFilters(Masks);
	}
	Log(FString::Printf(TEXT("Chat window %d group %d %s (%s)"), Window, Group, bOn ? TEXT("on") : TEXT("off"), Source));
}

void SetChatOpacity(bool bActive, float Value)
{
	FVector2D O = LiveOpacity();
	const float V = FMath::Clamp(Value, 0.f, 1.f);
	if (bActive)
	{
		O.Y = V;
		O.X = FMath::Min(O.X, O.Y);
	}
	else
	{
		O.X = V;
		O.Y = FMath::Max(O.Y, O.X);
	}
	if (O.Equals(LiveOpacity(), 1e-4f))
	{
		return;
	}
	PersonalUISettingsSave::FHold Hold(TEXT("Chat opacity"));
	if (Env().SetChatOpacity)
	{
		Env().SetChatOpacity(O.X, O.Y);
	}
}

namespace
{
	/** gvbz's chat (2026-12-16): the main window's and the four chat windows' masks, and the opacity (inactive, active). */
	TArray<uint64> GvbzChatMasks()
	{
		return {0x2000083F2E3E3ull, 0xC0C18ull, 0ull, 0ull, 0x6200C0ull};
	}
	const FVector2D GvbzChatOpacity(.5f, .5f);
	const TCHAR* const ChatDefaultsKey = TEXT("ChatDefaults");
}

void ApplyChatDefaultsOnce()
{
	bool bDone = false;
	if (!GConfig || !PersonalUIDefaultLayout::IsEnabled() || (GConfig->GetBool(TEXT("Personal.UI"), ChatDefaultsKey, bDone, GGameUserSettingsIni) && bDone) || !Binder())
	{
		return;
	}
	// Only where the player has nothing of their own: retail's masks and opacity as they start.
	TArray<uint64> Retail = {ACERetailChat::MainWindowDefault};
	for (const uint64 M : ACERetailChat::FloatyDefaults)
	{
		Retail.Add(M);
	}
	if (LiveChat() == Retail && LiveOpacity().Equals(FVector2D(.5f, 1.f), 1e-4f))
	{
		PersonalUISettingsSave::FHold Hold(TEXT("Chat first start"));
		if (Env().SetChatFilters)
		{
			Env().SetChatFilters(GvbzChatMasks());
		}
		if (Env().SetChatOpacity)
		{
			Env().SetChatOpacity(GvbzChatOpacity.X, GvbzChatOpacity.Y);
		}
		Log(TEXT("chat: the default layout's masks and opacity (nothing of the player's)"));
	}
	GConfig->SetBool(TEXT("Personal.UI"), ChatDefaultsKey, true, GGameUserSettingsIni);
}

void DefaultsChat(const TCHAR* Source)
{
	// gvbz's chat (2026-12-16) in place of retail's defaults.
	TArray<uint64> Masks = GvbzChatMasks();
	FVector2D Opacity = GvbzChatOpacity;
	if (!PersonalUIDefaultLayout::IsEnabled())
	{
		Masks = {ACERetailChat::MainWindowDefault};
		for (const uint64 M : ACERetailChat::FloatyDefaults)
		{
			Masks.Add(M);
		}
		Opacity = FVector2D(.5f, 1.f);
	}
	PersonalUISettingsSave::FHold Hold(TEXT("Chat Defaults"));
	if (Masks != LiveChat() && Env().SetChatFilters)
	{
		Env().SetChatFilters(Masks);
	}
	if (!LiveOpacity().Equals(Opacity, 1e-4f) && Env().SetChatOpacity)
	{
		Env().SetChatOpacity(Opacity.X, Opacity.Y);
	}
	// Every chat filter box ticked again.
	PersonalUIChatFilters::Defaults(Source);
	// The chat font of the layout in use: Arial and its size (2026-12-16).
	PersonalUIDefaultLayout::ChatFontDefaults();
	Log(FString::Printf(TEXT("Chat Defaults (%s)"), Source));
}

// --- Defaults (UI fixes) ----------------------------------------------------------------------------------------------------

void Defaults(EPersonalUISettingsPage Page, const TCHAR* Source)
{
	switch (Page)
	{
	case EPersonalUISettingsPage::Character: DefaultsCharacter(Source); break;
	case EPersonalUISettingsPage::Chat: DefaultsChat(Source); break;
	case EPersonalUISettingsPage::Config: PersonalUISettingsConfig::Defaults(Source); break;
	case EPersonalUISettingsPage::Keybinds: PersonalUIKeybinds::Defaults(Source); break;
	default: break;
	}
}

void AskDefaults(EPersonalUISettingsPage Page, const TCHAR* Source)
{
	const FString Name = PageName(Page);
	Log(FString::Printf(TEXT("%s Defaults (%s): asked"), *Name, Source));
	const FString How = Source;
	auto Answer = [Page, Name, How](const FString& Button)
	{
		Log(FString::Printf(TEXT("%s Defaults: %s"), *Name, *Button));
		if (Button == TEXT("Defaults"))
		{
			Defaults(Page, *How);
		}
	};
	if (Env().Ask)
	{
		Env().Ask(DefaultsQuestion, {TEXT("Defaults"), TEXT("Cancel")}, Answer);
		return;
	}
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("SettingsDefaults");
	Form.Text = DefaultsQuestion;
	// Standards 3.9: the accepting button at the left, Cancel at the right; Escape answers Cancel.
	Form.Buttons = {TEXT("Defaults"), TEXT("Cancel")};
	Form.Cancel = TEXT("Cancel");
	APlayerController* PC = PlayerController();
	if (!PersonalUIQuestion::Ask(PC ? PC->GetWorld() : nullptr, Form, Answer))
	{
		Log(TEXT("the Defaults question was not shown (no new interface layer)"));
	}
}

// --- Game Play --------------------------------------------------------------------------------------------------------------

TConstArrayView<const TCHAR*> GamePlayButtons()
{
	static const TCHAR* Labels[] = {TEXT("Leave World"), TEXT("Quit"), TEXT("Help"), TEXT("Keybinds"), TEXT("Plugin Manager"), TEXT("Reset Graphics")};
	return Labels;
}

FString RetailButtonName(const FString& Label)
{
	static const TMap<FString, FString> Names = {
		{TEXT("Leave World"), TEXT("GameplayOptions_LeaveWorld_Button")},
		{TEXT("Quit"), TEXT("GameplayOptions_Quit_Button")},
		{TEXT("Help"), TEXT("GameplayOptions_Help_Button")},
		{TEXT("Plugin Manager"), TEXT("GameplayOptions_Plugins_Button")},
		{TEXT("Reset Graphics"), TEXT("GameplayOptions_ResetGraphics_Button")},
	};
	for (const TPair<FString, FString>& P : Names)
	{
		if (P.Key.Equals(Label, ESearchCase::IgnoreCase))
		{
			return P.Value;
		}
	}
	return FString();
}

bool OpenKeybinds(const TCHAR* Source)
{
	const int32 Section = SettingsSection();
	if (Section == INDEX_NONE)
	{
		return false;
	}
	Log(FString::Printf(TEXT("Keybinds opened (%s): retail's keyboard window stays closed"), Source));
	PersonalUIMenu::SectionKey(Section, int32(EPersonalUISettingsPage::Keybinds), Source);
	return true;
}

bool ClickGamePlay(const FString& Label, const TCHAR* Source)
{
	// Keybinds (gvbz, 2026-12-22): the own page; it has no retail button.
	if (Label.Equals(TEXT("Keybinds"), ESearchCase::IgnoreCase))
	{
		return OpenKeybinds(Source);
	}
	const FString Name = RetailButtonName(Label);
	const bool bDone = !Name.IsEmpty() && Env().ClickRetail && Env().ClickRetail(Name);
	Log(FString::Printf(TEXT("Game Play '%s' (%s): retail's %s %s"), *Label, Source, *Name, bDone ? TEXT("done") : TEXT("not done")));
	return bDone;
}


// --- The takeover -------------------------------------------------------------------------------------------------------------

void RegisterTakeover()
{
	UnregisterTakeover();
	// Retail's options panel, every tab: Escape, the toolbar's button and the gem (no tab), the O and F11 keys (no tab), and the
	// Config action (ConfigPage) open the Settings pages.
	FPersonalNewInterface::FPageTakeover Panel;
	Panel.Page = TEXT("OptionsPanel_Field");
	Panel.Open = [](const FString& Tab)
	{
		const int32 Section = SettingsSection();
		// Escape and the gem (ShowPanelPage): Game Play. The keys (ToggleGameplayPanel with no tab): the page shown last.
		const EPersonalUISettingsPage Page = Tab == TEXT("ConfigPage") ? EPersonalUISettingsPage::Config
			: Tab == TEXT("CharacterSettingsPage") ? EPersonalUISettingsPage::Character
			: Tab == TEXT("ChatPage") ? EPersonalUISettingsPage::Chat
			: Tab == TEXT("GameplayOptionsPage") || FPersonalNewInterface::IsOpeningFromShowPanelPage() ? EPersonalUISettingsPage::GamePlay
			: State().Last;
		const FString Showing = PersonalUIMenu::FindShowing(Section, int32(Page));
		if (!Showing.IsEmpty())
		{
			PersonalUIWindows::Raise(Showing);
		}
		else if (FPersonalNewInterface::IsOpeningFromShowPanelPage())
		{
			// 2026-11-30 (gvbz): Escape with nothing left to close opens Settings, Game Play; it never switches an open main menu
			// window to it: its own window opens.
			PersonalUIMenu::OpenNew(Section, int32(Page), FString(), TEXT("retail options panel"));
		}
		else
		{
			PersonalUIMenu::SectionKey(Section, int32(Page), TEXT("retail options panel"));
		}
		Log(FString::Printf(TEXT("retail options panel (tab '%s'%s): %s shows in '%s'"), *Tab, FPersonalNewInterface::IsOpeningFromShowPanelPage() ? TEXT(", Escape or a button") : TEXT(""),
			*PageName(Page), *PersonalUIMenu::FrontWindow()));
	};
	Panel.IsOpen = [](const FString& Tab)
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		return !Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == SettingsSection();
	};
	Panel.Close = []
	{
		const FString Front = PersonalUIMenu::FrontWindow();
		if (!Front.IsEmpty() && PersonalUIMenu::SectionOf(Front) == SettingsSection())
		{
			PersonalUIMenu::Close(Front, TEXT("retail options panel"));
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
	const FState& S = State();
	using PersonalUIInterfaceLook::EOpacity;
	const TArray<uint64> Chat = LiveChat();
	const FVector2D Opacity = LiveOpacity();
	return FString::Printf(TEXT("last page %s; character options 0x%08X 0x%08X; chat main 0x%llX%s, opacity %.2f %.2f; save %s; ")
		TEXT("background %s, opacity main %d%% pack %d%% target %d%%, snap %d"),
		*PageName(S.Last), Live1(), Live2(), Chat.Num() ? Chat[0] : 0ull, Chat.Num() > 1 ? *FString::Printf(TEXT(" w1 0x%llX"), Chat[1]) : TEXT(""),
		Opacity.X, Opacity.Y, PersonalUISettingsSave::IsPending() ? TEXT("waiting") : TEXT("done"),
		PersonalUIInterfaceLook::BackgroundNames()[PersonalUIInterfaceLook::GetBackground()], PersonalUIInterfaceLook::GetOpacity(EOpacity::MainWindow),
		PersonalUIInterfaceLook::GetOpacity(EOpacity::PackWindow), PersonalUIInterfaceLook::GetOpacity(EOpacity::TargetBar), PersonalUIWindowSettings::IsSnapSaved() ? 1 : 0);
}

void SetEnvForTests(const FEnv* InEnv)
{
	State().TestEnv = InEnv;
	ResetForTests();
	State().TestEnv = InEnv;
}

void ResetForTests()
{
	FState& S = State();
	S.Last = EPersonalUISettingsPage::GamePlay;
}
}
