// New interface, own chat windows: the five windows' state (PersonalUIChat.h).
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIChatScroll.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Mods/ACEWaypoint.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEPlayerController.h"
#include "ACERuntimeOptions.h"
#include "Dat/ACEDatFileTypes.h"
#include "Dat/ACEDatTextLayout.h"
#include "Engine/GameInstance.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "UI/ACERetailTextBlock.h"
#include "UI/ACEUIGameplayBinder.h"
#include "UI/ACEUIResourceResolver.h"
#include "UObject/Package.h"

namespace PersonalUIChatData
{
	using PersonalUIChat::NumWindows;

	/** What a window's places were last worked out for. */
	struct FLaidFor
	{
		FIntPoint Size = FIntPoint::ZeroValue;
		int32 Step = 0;
		uint32 FontId = 0;
		int32 TargetW = 0;
		int32 RowsGeneration = -1;
		bool bInput = true;
		bool operator==(const FLaidFor& O) const
		{
			return Size == O.Size && Step == O.Step && FontId == O.FontId && TargetW == O.TargetW && RowsGeneration == O.RowsGeneration && bInput == O.bInput;
		}
	};

	/** One chat window: its lines, rows, scroll, places and the rows' wrap. */
	struct FWin
	{
		PersonalUIChatFeed::FFeed Feed;
		bool bPlaced = false;
		TArray<PersonalUIChat::FRow> Rows;
		FPersonalUIChatScroll Scroll;
		TWeakPtr<SPersonalUIChatBody> Body;
		FLaidFor LaidFor;
		PersonalUIChatWidgets::FLayoutPx L;
		bool bBar = false;
		int32 RowsGeneration = 0;
		int32 WrapPx = 0;
		uint32 RowFontId = 0;
		int32 RowStep = 0;
		FACEDatFont Font;
		bool bFontOk = false;
		// Fixes A: the row and the character under the last left press on the log (his row's click asks for them).
		uint64 PressSerial = 0;
		int32 PressChar = INDEX_NONE;
	};

	struct FHub
	{
		const PersonalUIChat::FSource* TestSource = nullptr;
		bool bWasActive = false;
		TWeakObjectPtr<UACEUIGameplayBinder> LastBinder;
		FWin Win[NumWindows];
		// The Chat box's caption and the buttons' widths.
		int32 Channel = -1;
		FText Caption;
		int32 TargetW = 0;
		int32 TargetStep = 0;
		int32 SendW = 0;
		int32 SendStep = 0;
		TOptional<bool> ForcedActive;
		// The expand button's state: on, and what a second press restores.
		bool bExpandLoaded = false;
		bool bExpanded = false;
		float RestoreHeightCss = 0.f;
		float RestoreTopShare = 0.f;
		// Build 2: chat windows 1 to 4 open (bit n - 1) and minimized, per character (PersonalUIHud's file); the state's serial read last.
		int32 OpenMask = 0;
		bool bMinimized = false;
		bool bLit = false;
		int32 StateSerial = -1;
		/** Where the minimized frame was put last (it follows the main window's saved place). */
		TOptional<FIntPoint> MinimizedAt;
		// Build 2: Hide Chat Window Inputs, per computer.
		bool bHideLoaded = false;
		bool bHideInputs = false;
		// Counts for tests.
		int32 RowsMade = 0;
		int32 Reflows = 0;
		int32 Layouts = 0;
	};

	FHub& Hub()
	{
		static FHub H;
		return H;
	}

	bool IsWindow(int32 Window)
	{
		return Window >= 0 && Window < NumWindows;
	}

	FWin& Win(int32 Window)
	{
		return Hub().Win[IsWindow(Window) ? Window : 0];
	}

	UGameInstance* GameInstance()
	{
		UACEClientSubsystem* C = PersonalUIHud::Client();
		return C ? C->GetGameInstance() : nullptr;
	}

	PersonalUIChat::FSource MakeLive()
	{
		PersonalUIChat::FSource S;
		S.Player = []() -> APlayerController*
		{
			UGameInstance* GI = GameInstance();
			return GI ? GI->GetFirstLocalPlayerController() : nullptr;
		};
		S.Binder = []() -> UACEUIGameplayBinder*
		{
			UGameInstance* GI = GameInstance();
			AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
			return PC ? PC->GetActionDeckBinder() : nullptr;
		};
		S.Resources = []() -> UACEUIResourceResolver*
		{
			UGameInstance* GI = GameInstance();
			UACEDatSubsystem* Dat = GI ? GI->GetSubsystem<UACEDatSubsystem>() : nullptr;
			return Dat ? Dat->GetUiResources() : nullptr;
		};
		S.HisRect = [](int32 Window, FIntRect& Out)
		{
			// His window's box on screen (shown or not), in the desk's pixels: the desk's top left is the viewport's.
			FSlateRect Abs;
			const PersonalUIChat::FSource& Src = PersonalUIChat::Source();
			if (!FPersonalNewInterface::RetailElementRect(Src.Binder ? Src.Binder() : nullptr, PersonalUIChat::HisWindowOf(Window), Abs))
			{
				return false;
			}
			const FGeometry& G = PersonalUIWindows::DeskWidget()->GetTickSpaceGeometry();
			if (G.GetLocalSize().X <= 0.f)
			{
				return false;
			}
			const FVector2D O = FVector2D(G.GetAbsolutePosition());
			Out = FIntRect(FMath::RoundToInt(Abs.Left - O.X), FMath::RoundToInt(Abs.Top - O.Y), FMath::RoundToInt(Abs.Right - O.X), FMath::RoundToInt(Abs.Bottom - O.Y));
			return Out.Width() > 0 && Out.Height() > 0;
		};
		return S;
	}

	const PersonalUIChat::FSource& Live()
	{
		static const PersonalUIChat::FSource S = MakeLive();
		return S;
	}

	UACEUIGameplayBinder* Binder()
	{
		const PersonalUIChat::FSource& S = PersonalUIChat::Source();
		return S.Binder ? S.Binder() : nullptr;
	}

	UACEUIResourceResolver* Resources()
	{
		const PersonalUIChat::FSource& S = PersonalUIChat::Source();
		return S.Resources ? S.Resources() : nullptr;
	}

	/** A row's bitmap scale: one font pixel is one screen pixel whatever the Interface Scale step is. */
	FVector2D RowScale(int32 Step)
	{
		const double K = 100.0 / double(FMath::Max(1, Step));
		return FVector2D(K, K);
	}

	/** A line's height in pixels at a window's rows' width and font, as his row lays it out (ACEDatText::Layout, the font's line height). */
	int32 HeightFor(const FWin& W, const FString& Text)
	{
		if (!W.bFontOk || W.WrapPx <= 0)
		{
			return 0;
		}
		return ACEDatText::Layout(W.Font, Text, FMath::Max(1, W.WrapPx), false).Num() * int32(W.Font.MaxCharHeight);
	}

	void ApplyToRow(const FWin& W, const PersonalUIChat::FRow& Row)
	{
		if (UACERetailTextBlock* Block = Row.Block.Get())
		{
			Block->SetFontOverride(W.RowFontId);
			Block->SetRetailElement(Resources(), nullptr, RowScale(W.RowStep), float(W.WrapPx), false);
		}
	}

	/** A window's rows wrapped again when their width, the chat font or the step changed. */
	void Reflow(FWin& W, int32 WrapPx, uint32 FontId, int32 Step)
	{
		FHub& H = Hub();
		if (WrapPx == W.WrapPx && FontId == W.RowFontId && Step == W.RowStep && W.bFontOk)
		{
			return;
		}
		if (FontId != W.RowFontId || !W.bFontOk)
		{
			W.Font = FACEDatFont();
			UACEUIResourceResolver* R = Resources();
			W.bFontOk = R && R->ResolveFont(FontId, W.Font);
		}
		W.WrapPx = WrapPx;
		W.RowFontId = FontId;
		W.RowStep = Step;
		++H.Reflows;
		TArray<int32> Heights;
		Heights.Reserve(W.Rows.Num());
		for (int32 I = 0; I < W.Rows.Num(); ++I)
		{
			ApplyToRow(W, W.Rows[I]);
			Heights.Add(HeightFor(W, W.Feed.Lines.IsValidIndex(I) ? W.Feed.Lines[I].Text : FString()));
		}
		W.Scroll.SetHeights(Heights);
		// The inputs' text is as high as the chat text.
		if (W.bFontOk)
		{
			PersonalUIChat::SetInputLineHeight(int32(W.Font.MaxCharHeight), Step);
		}
	}

	void ReleaseRow(PersonalUIChat::FRow& Row)
	{
		if (UACERetailTextBlock* Block = Row.Block.Get())
		{
			Block->ReleaseSlateResources(true);
		}
		Row.Slate.Reset();
		Row.Block.Reset();
	}

	PersonalUIChat::FRow MakeRow(int32 Window, const PersonalUIChatFeed::FLine& Line)
	{
		FHub& H = Hub();
		PersonalUIChat::FRow Row;
		Row.Serial = Line.Serial;
		// Set up as his rows (UACEUIGameplayBinder::AppendChatLineToLog), over the own rows of that window.
		UACERetailTextBlock* Block = NewObject<UACERetailTextBlock>(GetTransientPackage());
		Row.Block.Reset(Block);
		Block->SetSelectable(true);
		Block->SetVisibility(ESlateVisibility::Visible);
		Block->GetSelectionPeers = [Window]
		{
			TArray<UACERetailTextBlock*> Out;
			for (const PersonalUIChat::FRow& Each : Win(Window).Rows)
			{
				if (UACERetailTextBlock* B = Each.Block.Get())
				{
					Out.Add(B);
				}
			}
			return Out;
		};
		Block->GetCopyAllText = [Window]
		{
			FString Text;
			for (const PersonalUIChatFeed::FLine& Each : Win(Window).Feed.Lines)
			{
				if (!Text.IsEmpty())
				{
					Text += TEXT("\r\n");
				}
				Text += Each.Text;
			}
			return Text;
		};
		if (!Line.Sender.IsEmpty())
		{
			// Fixes A: his click has no place; the own log kept where the press was (LogPressed), and only the sender's name starts a tell.
			const uint64 Serial = Line.Serial;
			Block->OnTextClicked.BindLambda([Serial, Window] { PersonalUIChat::RowClicked(Serial, Window); });
		}
		{
			// Map build 2: coordinates in a line are links, whether Waypoint is enabled or not (his rows' links need it enabled and set
			// his own target). The row draws them itself, in his link blue with its line under them, and shows the hand over them. A click
			// sets the own destination and centers the Map page's view on it; the Map page is not opened.
			const TArray<ACEWaypoint::FLink> Links = ACEWaypoint::FindCoordinates(Line.Text);
			for (const ACEWaypoint::FLink& Link : Links)
			{
				Block->TextLinks.Add(FIntPoint(Link.Begin, Link.End));
			}
			if (Links.Num() > 0)
			{
				Block->AreLinksEnabled = [] { return FPersonalNewInterface::IsActive(); };
				Block->OnLinkClicked = [Links](int32 Index)
				{
					for (const ACEWaypoint::FLink& Link : Links)
					{
						if (Index >= Link.Begin && Index < Link.End)
						{
							PersonalUIWorld::GoTo(Link.Coordinates, FString(), 0, TEXT("chat link"));
							return true;
						}
					}
					return false;
				};
			}
		}
		Block->SetText(FText::FromString(Line.Text));
		Block->SetAutoWrapText(true);
		Block->SetColorAndOpacity(FSlateColor(Line.Color));
		Block->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 9));
		Row.Slate = Block->TakeWidget();
		ApplyToRow(Win(Window), Row);
		++H.RowsMade;
		return Row;
	}

	/** A window's own log follows what a read changed. */
	void ApplyChange(int32 Window, const PersonalUIChatFeed::FChange& Change)
	{
		if (!Change.Any())
		{
			return;
		}
		FWin& W = Win(Window);
		const TSharedPtr<SPersonalUIChatBody> Body = W.Body.Pin();
		const TSharedPtr<SPersonalUIChatLog> LogWidget = Body ? Body->GetLog() : nullptr;
		const int32 Drop = FMath::Min(Change.Dropped, W.Rows.Num());
		if (Drop > 0)
		{
			for (int32 I = 0; I < Drop; ++I)
			{
				ReleaseRow(W.Rows[I]);
			}
			W.Rows.RemoveAt(0, Drop, EAllowShrinking::No);
			if (LogWidget)
			{
				LogWidget->RemoveFirst(Drop);
			}
			if (Change.bCleared)
			{
				// A cleared log starts at the bottom again, as his.
				W.Scroll.Clear();
			}
			else
			{
				W.Scroll.DropFirst(Drop);
			}
		}
		for (int32 I = W.Feed.Lines.Num() - Change.Added; I < W.Feed.Lines.Num(); ++I)
		{
			if (!W.Feed.Lines.IsValidIndex(I))
			{
				continue;
			}
			PersonalUIChat::FRow Row = MakeRow(Window, W.Feed.Lines[I]);
			W.Scroll.Add(HeightFor(W, W.Feed.Lines[I].Text));
			if (LogWidget && Row.Slate)
			{
				LogWidget->AddRow(Row.Slate.ToSharedRef());
			}
			W.Rows.Add(MoveTemp(Row));
		}
		++W.RowsGeneration;
	}

	/** A window's own log forgotten: it fills from his store at its next read. */
	void DropAll(int32 Window)
	{
		FWin& W = Win(Window);
		if (W.Rows.Num() == 0 && !W.Feed.bRead && W.Feed.Lines.Num() == 0)
		{
			return;
		}
		for (PersonalUIChat::FRow& Row : W.Rows)
		{
			ReleaseRow(Row);
		}
		W.Rows.Reset();
		W.Scroll.Clear();
		W.Feed.Reset();
		if (const TSharedPtr<SPersonalUIChatBody> Body = W.Body.Pin(); Body && Body->GetLog())
		{
			Body->GetLog()->ClearRows();
		}
		++W.RowsGeneration;
	}

	void DropAllWindows()
	{
		for (int32 W = 0; W < NumWindows; ++W)
		{
			DropAll(W);
		}
	}

	const TCHAR* const SettingsSection = TEXT("Personal.UI");
	const TCHAR* const ExpandKey = TEXT("ChatExpandRestore");
	const TCHAR* const HideInputsKey = TEXT("HideChatWindowInputs");

	void LoadExpand()
	{
		FHub& H = Hub();
		if (H.bExpandLoaded)
		{
			return;
		}
		H.bExpandLoaded = true;
		FString Value;
		TArray<FString> Parts;
		if (GConfig && GConfig->GetString(SettingsSection, ExpandKey, Value, GGameUserSettingsIni) && Value.ParseIntoArray(Parts, TEXT("|"), true) == 2)
		{
			H.bExpanded = true;
			H.RestoreHeightCss = FCString::Atof(*Parts[0]);
			H.RestoreTopShare = FCString::Atof(*Parts[1]);
		}
	}

	void SaveExpand()
	{
		const FHub& H = Hub();
		if (!GConfig)
		{
			return;
		}
		if (H.bExpanded)
		{
			GConfig->SetString(SettingsSection, ExpandKey, *FString::Printf(TEXT("%.2f|%.5f"), H.RestoreHeightCss, H.RestoreTopShare), GGameUserSettingsIni);
		}
		else
		{
			GConfig->RemoveKey(SettingsSection, ExpandKey, GGameUserSettingsIni);
		}
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	/** A window's smallest size inside the frame at a step (pixels). */
	FIntPoint MinInsidePx(int32 Window, int32 Step)
	{
		return FIntPoint(PersonalUISizes::CssPx(PersonalUIChatWidgets::MinInsideWCss, Step), PersonalUISizes::CssPx(PersonalUIChatWidgets::MinInsideHCssOf(Window), Step));
	}

	/** A window at a rectangle (pixels): its size saved in css px, then its place. */
	void SetWindowRect(int32 Window, const FIntRect& R)
	{
		const TCHAR* Id = PersonalUIChat::WindowIdOf(Window);
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		const int32 Step = FMath::Max(1, Desk.GetStep());
		const int32 F2 = 2 * PersonalUIChatWidgets::FramePx(Step);
		const FPersonalUIWindowSaved* Before = Desk.FindState(Id);
		FPersonalUIWindowSaved S = Before ? *Before : FPersonalUIWindowSaved();
		S.bHasSize = true;
		S.InsideCss = FVector2D((R.Width() - F2) * 100.0 / Step, (R.Height() - F2) * 100.0 / Step);
		Desk.SetSaved(Id, &S);
		Desk.MoveTo(Id, R.Min);
		PersonalUIWindows::Save();
	}

	/** The chat windows' state of the current character, read again when the character changed (PersonalUIHud keeps it in UIHud.json). */
	void LoadState()
	{
		FHub& H = Hub();
		const int32 Serial = PersonalUIHud::ChatStateSerial();
		if (Serial == H.StateSerial)
		{
			return;
		}
		H.StateSerial = Serial;
		const PersonalUIHud::FChatState State = PersonalUIHud::ChatState();
		H.OpenMask = State.OpenMask & 0xF;
		H.bMinimized = State.bMinimized;
		H.bLit = false;
	}

	void SaveState()
	{
		const FHub& H = Hub();
		PersonalUIHud::FChatState State;
		State.OpenMask = H.OpenMask;
		State.bMinimized = H.bMinimized;
		PersonalUIHud::SetChatState(State);
	}

	bool IsOpenBit(int32 Window)
	{
		return Window == 0 || (Window > 0 && Window < NumWindows && (Hub().OpenMask & (1 << (Window - 1))) != 0);
	}

	/** A window on the desk or off it, by its state; with nothing saved it gets its first place from his window. */
	void EnsureWindow(int32 Window, bool bWanted)
	{
		FWin& W = Win(Window);
		const TCHAR* Id = PersonalUIChat::WindowIdOf(Window);
		const bool bOpen = PersonalUIWindows::IsOpen(Id);
		if (!bWanted)
		{
			if (bOpen)
			{
				PersonalUIChat::LeaveInput(TEXT("the window closed"), Window);
				// A list or menu of the window goes with it.
				if (const TSharedPtr<SPersonalUIPopupAnchor> A = PersonalUIChat::Anchor(Window))
				{
					A->Close();
				}
				PersonalUIWindows::Close(Id, TEXT("chat"));
			}
			return;
		}
		if (!bOpen)
		{
			const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Id);
			const TSharedRef<SWidget> Content = Frame && Frame->GetContent() ? Frame->GetContent().ToSharedRef() : StaticCastSharedRef<SWidget>(SNew(SPersonalUIChatWindow).Window(Window));
			PersonalUIWindows::Open(PersonalUIChat::Spec(Window), Content);
			W.bPlaced = false;
			PersonalUIChat::Log(FString::Printf(TEXT("window %d shown (%s)"), Window, *PersonalUIWindows::Describe(Id)));
		}
		if (!W.bPlaced)
		{
			// The first place: his window's rectangle, as soon as it is known; never again once the window has a place.
			const FPersonalUIWindowSaved* Saved = PersonalUIWindows::Desk().FindState(Id);
			W.bPlaced = (Saved && Saved->bHasPlace) || PersonalUIChat::PlaceFromHisOnce(Window);
		}
	}

	/** The minimized frame on the desk while minimized, at the bottom left corner of the main window's rectangle. */
	void EnsureMinimized(bool bWanted)
	{
		FHub& H = Hub();
		const TCHAR* Id = PersonalUIChat::MinimizedId;
		const bool bOpen = PersonalUIWindows::IsOpen(Id);
		if (!bWanted)
		{
			if (bOpen)
			{
				PersonalUIWindows::Close(Id, TEXT("chat"));
			}
			H.MinimizedAt.Reset();
			return;
		}
		if (!bOpen)
		{
			const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Id);
			const TSharedRef<SWidget> Content = Frame && Frame->GetContent() ? Frame->GetContent().ToSharedRef() : StaticCastSharedRef<SWidget>(SNew(SPersonalUIChatMinimized));
			PersonalUIWindows::Open(PersonalUIChat::MinimizedSpec(), Content);
			H.MinimizedAt.Reset();
		}
		// It follows the main window's saved place (a screen or step change, a place loaded for another character).
		const FIntPoint At = PersonalUIChat::MinimizedPlace();
		if (!H.MinimizedAt.IsSet() || H.MinimizedAt.GetValue() != At)
		{
			H.MinimizedAt = At;
			PersonalUIWindows::Desk().MoveTo(Id, At);
		}
	}

	/** Every window on the desk or off it by the state now (open, minimized). */
	void ApplyWindows()
	{
		const FHub& H = Hub();
		for (int32 W = 0; W < NumWindows; ++W)
		{
			EnsureWindow(W, !H.bMinimized && IsOpenBit(W));
		}
		EnsureMinimized(H.bMinimized);
	}
}

namespace PersonalUIChat
{
const TCHAR* const WindowId = TEXT("Chat");
const TCHAR* const MinimizedId = TEXT("ChatMin");

const TCHAR* WindowIdOf(int32 Window)
{
	static const TCHAR* const Ids[NumWindows] = {WindowId, TEXT("Chat1"), TEXT("Chat2"), TEXT("Chat3"), TEXT("Chat4")};
	return Ids[PersonalUIChatData::IsWindow(Window) ? Window : 0];
}

const TCHAR* HisWindowOf(int32 Window)
{
	static const TCHAR* const Names[NumWindows] = {HisWindow, TEXT("RootGameplay_FloatyChat1_Field"), TEXT("RootGameplay_FloatyChat2_Field"),
		TEXT("RootGameplay_FloatyChat3_Field"), TEXT("RootGameplay_FloatyChat4_Field")};
	return Names[PersonalUIChatData::IsWindow(Window) ? Window : 0];
}

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: chat %s"), *Text);
}

void SetSourceForTests(const FSource* InSource)
{
	PersonalUIChatData::Hub().TestSource = InSource;
}

const FSource& Source()
{
	using namespace PersonalUIChatData;
	return Hub().TestSource ? *Hub().TestSource : Live();
}

const PersonalUIChatFeed::FFeed& Feed(int32 Window)
{
	return PersonalUIChatData::Win(Window).Feed;
}

bool IsShown()
{
	return FPersonalNewInterface::IsActive() && (PersonalUIWindows::IsOpen(WindowId) || PersonalUIChatData::Hub().bMinimized);
}

bool IsWindowShown(int32 Window)
{
	return PersonalUIChatData::IsWindow(Window) && FPersonalNewInterface::IsActive() && PersonalUIWindows::IsOpen(WindowIdOf(Window));
}

const TArray<FRow>& Rows(int32 Window)
{
	return PersonalUIChatData::Win(Window).Rows;
}

FPersonalUIChatScroll& Scroll(int32 Window)
{
	return PersonalUIChatData::Win(Window).Scroll;
}

FIntPoint SenderExtent(const FString& Text, const FString& Sender)
{
	const int32 At = Sender.IsEmpty() ? INDEX_NONE : Text.Find(Sender, ESearchCase::CaseSensitive);
	return At == INDEX_NONE ? FIntPoint(0, 0) : FIntPoint(At, At + Sender.Len());
}

int32 GlyphAt(const FACEDatFont& Font, const FString& Text, int32 WrapPx, FIntPoint Px)
{
	if (WrapPx <= 0 || Font.MaxCharHeight == 0 || Px.X < 0 || Px.Y < 0)
	{
		return INDEX_NONE;
	}
	// As his row finds a place (SACERetailTextBlock::CharacterAt), but the character under the point, not the nearest caret place.
	const TArray<FACEBitmapTextLine> Lines = ACEDatText::Layout(Font, Text, FMath::Max(1, WrapPx), false);
	const int32 L = Px.Y / int32(Font.MaxCharHeight);
	if (!Lines.IsValidIndex(L))
	{
		return INDEX_NONE;
	}
	int32 X = 0;
	for (int32 I = Lines[L].Begin; I < Lines[L].End && I < Text.Len(); ++I)
	{
		X += ACEDatText::Advance(Font, Text[I]);
		if (Px.X < X)
		{
			return I;
		}
	}
	return INDEX_NONE;
}

int32 RowAt(int32 Window, FIntPoint LogPx, FIntPoint* OutInRow)
{
	using namespace PersonalUIChatData;
	const FWin& W = Win(Window);
	// The rows' places as the log arranges them (SPersonalUIChatLog::OnArrangeChildren).
	int32 Y = -FMath::RoundToInt(W.Scroll.OffsetPx);
	for (int32 I = 0; I < W.Rows.Num() && W.Scroll.Heights.IsValidIndex(I); ++I)
	{
		const int32 RowH = W.Scroll.Heights[I];
		if (LogPx.Y >= Y && LogPx.Y < Y + RowH)
		{
			if (OutInRow)
			{
				*OutInRow = FIntPoint(LogPx.X, LogPx.Y - Y);
			}
			return I;
		}
		Y += RowH;
	}
	return INDEX_NONE;
}

void LogPressed(FIntPoint LogPx, int32 Window)
{
	using namespace PersonalUIChatData;
	FWin& W = Win(Window);
	W.PressSerial = 0;
	W.PressChar = INDEX_NONE;
	FIntPoint In;
	const int32 I = RowAt(Window, LogPx, &In);
	if (I != INDEX_NONE)
	{
		// A left press on a row: from here on the window's rows may hold a selection (the copy menu asks for it).
		NoteSelectionPress(Window);
		W.PressSerial = W.Rows[I].Serial;
		W.PressChar = W.bFontOk && W.Feed.Lines.IsValidIndex(I) ? GlyphAt(W.Font, W.Feed.Lines[I].Text, W.WrapPx, In) : INDEX_NONE;
	}
}

int32 PressCharForTests(int32 Window)
{
	return PersonalUIChatData::Win(Window).PressChar;
}

void RowClicked(uint64 Serial, int32 Window)
{
	using namespace PersonalUIChatData;
	FWin& W = Win(Window);
	const uint64 PressSerial = W.PressSerial;
	const int32 PressChar = W.PressChar;
	W.PressSerial = 0;
	W.PressChar = INDEX_NONE;
	const int32 I = W.Rows.IndexOfByPredicate([Serial](const FRow& Row) { return Row.Serial == Serial; });
	if (I == INDEX_NONE || !W.Feed.Lines.IsValidIndex(I) || PressSerial != Serial)
	{
		return;
	}
	const PersonalUIChatFeed::FLine& Line = W.Feed.Lines[I];
	const FIntPoint Name = SenderExtent(Line.Text, Line.Sender);
	if (PressChar >= Name.X && PressChar < Name.Y)
	{
		SenderClicked(Line.Sender, Window);
	}
}

const PersonalUIChatWidgets::FLayoutPx& LastLayout(int32 Window)
{
	return PersonalUIChatData::Win(Window).L;
}

const PersonalUIChatWidgets::FLayoutPx& LayOut(FIntPoint SizePx, int32 Window)
{
	using namespace PersonalUIChatData;
	FHub& H = Hub();
	FWin& W = Win(Window);
	const int32 Step = PersonalUIScale::Step();
	if (H.TargetStep != Step || H.TargetW <= 0)
	{
		H.TargetStep = Step;
		H.TargetW = SPersonalUIChatTarget::WidthPx(H.Caption.ToString(), Step);
	}
	if (H.SendStep != Step || H.SendW <= 0)
	{
		H.SendStep = Step;
		H.SendW = SPersonalUIButton::WidthPx(FText::FromString(TEXT("Send")), false);
	}
	FLaidFor For;
	For.Size = SizePx;
	For.Step = Step;
	For.FontId = ACERuntimeOptions::ChatFontId();
	For.TargetW = Window == 0 ? H.TargetW : 0;
	For.RowsGeneration = W.RowsGeneration;
	For.bInput = HasInput(Window);
	if (For == W.LaidFor)
	{
		return W.L;
	}
	W.LaidFor = For;
	++H.Layouts;
	// With the scrollbar the rows are narrower: decided here, at most twice over (a bar that is on stays on while the narrow rows need it).
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		W.L = PersonalUIChatWidgets::Layout(Step, SizePx, For.TargetW, H.SendW, W.bBar, Window, For.bInput);
		Reflow(W, W.L.Text.Width(), For.FontId, Step);
		W.Scroll.SetView(W.L.Text.Height());
		if (W.Scroll.IsNeeded() == W.bBar)
		{
			break;
		}
		W.bBar = W.Scroll.IsNeeded();
	}
	return W.L;
}

void RegisterBody(const TSharedRef<SPersonalUIChatBody>& InBody)
{
	using namespace PersonalUIChatData;
	FWin& W = Win(InBody->GetWindow());
	W.Body = InBody;
	if (const TSharedPtr<SPersonalUIChatLog> LogWidget = InBody->GetLog())
	{
		for (const FRow& Row : W.Rows)
		{
			if (Row.Slate)
			{
				LogWidget->AddRow(Row.Slate.ToSharedRef());
			}
		}
	}
	AttachInput(InBody);
}

TSharedPtr<SPersonalUIChatBody> Body(int32 Window)
{
	return PersonalUIChatData::Win(Window).Body.Pin();
}

TSharedPtr<SPersonalUIPopupAnchor> Anchor(int32 Window)
{
	const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(WindowIdOf(Window));
	const TSharedPtr<SPersonalUIChatWindow> Content = W ? SPersonalUIChatWindow::FindIn(W->GetContent()) : nullptr;
	return Content ? Content->GetAnchor() : nullptr;
}

float GroundAlpha(bool bPointerOver, int32 Window)
{
	using namespace PersonalUIChatData;
	const FHub& H = Hub();
	UACEUIGameplayBinder* B = Binder();
	// His defaults when there is no binder.
	const FVector2D Opacity = B ? FPersonalNewInterface::RetailChatOpacity(B) : FVector2D(.5, 1.);
	const bool bActive = H.ForcedActive.IsSet() ? H.ForcedActive.GetValue() : bPointerOver || IsInputFocused(Window);
	return FMath::Clamp(float(bActive ? Opacity.Y : Opacity.X), 0.f, 1.f);
}

void SetActiveForTests(TOptional<bool> bActive)
{
	PersonalUIChatData::Hub().ForcedActive = bActive;
}

FText TargetCaption()
{
	return PersonalUIChatData::Hub().Caption;
}

int32 Channel()
{
	return PersonalUIChatData::Hub().Channel;
}

FIntPoint ExpandedPlace(int32 TopPx, int32 HeightPx, int32 ScreenHeightPx, int32 MinHeightPx)
{
	// His rule (UACEUIGameplayBinder::ToggleMainChatExpanded, gmMainChatUI::HandleMaximizeButton): half the screen's height more; a window
	// in the screen's top half that ends above the screen's foot grows down, any other grows up; kept on screen.
	const int32 Half = ScreenHeightPx / 2;
	int32 Y = TopPx < Half && TopPx + HeightPx < ScreenHeightPx ? TopPx : TopPx - Half;
	Y = FMath::Clamp(Y, 0, FMath::Max(0, ScreenHeightPx - MinHeightPx));
	const int32 Height = FMath::Min(FMath::Max(HeightPx + Half, MinHeightPx), ScreenHeightPx - Y);
	return FIntPoint(Y, Height);
}

bool IsExpanded()
{
	PersonalUIChatData::LoadExpand();
	return PersonalUIChatData::Hub().bExpanded;
}

void ToggleExpanded(const TCHAR* Why)
{
	using namespace PersonalUIChatData;
	FHub& H = Hub();
	LoadExpand();
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (!Desk.IsOpen(WindowId))
	{
		return;
	}
	const int32 Step = FMath::Max(1, Desk.GetStep());
	const int32 F2 = 2 * PersonalUIChatWidgets::FramePx(Step);
	const int32 MinH = MinInsidePx(0, Step).Y + F2;
	const FIntRect R = Desk.Rect(WindowId);
	const int32 Screen = Desk.GetScreen().Y;
	int32 Y = R.Min.Y, Height = R.Height();
	if (H.bExpanded)
	{
		// The height and place from before; the width (and the place across) as they are now.
		Height = FMath::Clamp(PersonalUISizes::CssPx(H.RestoreHeightCss, Step) + F2, MinH, FMath::Max(MinH, Screen));
		Y = FMath::Clamp(FMath::RoundToInt(H.RestoreTopShare * Screen), 0, FMath::Max(0, Screen - Height));
		H.bExpanded = false;
	}
	else
	{
		H.RestoreHeightCss = float((R.Height() - F2) * 100.0 / Step);
		H.RestoreTopShare = Screen > 0 ? float(R.Min.Y) / float(Screen) : 0.f;
		const FIntPoint Place = ExpandedPlace(R.Min.Y, R.Height(), Screen, MinH);
		Y = Place.X;
		Height = Place.Y;
		H.bExpanded = true;
	}
	SetWindowRect(0, FIntRect(R.Min.X, Y, R.Max.X, Y + Height));
	SaveExpand();
	Log(FString::Printf(TEXT("%s (%s): %s"), H.bExpanded ? TEXT("expanded") : TEXT("restored"), Why, *PersonalUIWindows::Describe(WindowId)));
}

// --- Chat windows 1 to 4 ------------------------------------------------------------------------------------------------------

bool IsWindowOpen(int32 Window)
{
	return PersonalUIChatData::IsWindow(Window) && PersonalUIChatData::IsOpenBit(Window);
}

void SetWindowOpen(int32 Window, bool bOpen, const TCHAR* Why)
{
	using namespace PersonalUIChatData;
	FHub& H = Hub();
	LoadState();
	if (Window <= 0 || Window >= NumWindows || IsOpenBit(Window) == bOpen)
	{
		return;
	}
	H.OpenMask = bOpen ? H.OpenMask | (1 << (Window - 1)) : H.OpenMask & ~(1 << (Window - 1));
	SaveState();
	if (!bOpen)
	{
		// A closed window keeps receiving in his store; the own log is let go and fills itself from the store when the window opens.
		EnsureWindow(Window, false);
		DropAll(Window);
	}
	else if (FPersonalNewInterface::IsActive() && !H.bMinimized)
	{
		EnsureWindow(Window, true);
		ApplyChange(Window, PersonalUIChatFeed::Read(Win(Window).Feed, Binder(), Window));
	}
	Log(FString::Printf(TEXT("window %d %s (%s)"), Window, bOpen ? TEXT("opened") : TEXT("closed"), Why));
}

void ToggleWindow(int32 Window, const TCHAR* Why)
{
	SetWindowOpen(Window, !IsWindowOpen(Window), Why);
}

bool HideInputs()
{
	using namespace PersonalUIChatData;
	FHub& H = Hub();
	if (!H.bHideLoaded)
	{
		H.bHideLoaded = true;
		// On: gvbz's default (2026-12-16).
		H.bHideInputs = PersonalUIDefaultLayout::IsEnabled();
		if (GConfig)
		{
			GConfig->GetBool(SettingsSection, HideInputsKey, H.bHideInputs, GGameUserSettingsIni);
		}
	}
	return H.bHideInputs;
}

void SetHideInputs(bool bHide, const TCHAR* Why)
{
	using namespace PersonalUIChatData;
	FHub& H = Hub();
	if (HideInputs() == bHide)
	{
		return;
	}
	H.bHideInputs = bHide;
	if (GConfig)
	{
		GConfig->SetBool(SettingsSection, HideInputsKey, bHide, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	if (bHide)
	{
		// A hidden input cannot keep the keyboard.
		for (int32 W = 1; W < NumWindows; ++W)
		{
			LeaveInput(TEXT("inputs hidden"), W);
		}
	}
	Log(FString::Printf(TEXT("Hide Chat Window Inputs %s (%s)"), bHide ? TEXT("on") : TEXT("off"), Why));
}

bool HasInput(int32 Window)
{
	return Window == 0 || !HideInputs();
}

// --- Minimize -----------------------------------------------------------------------------------------------------------------

bool IsMinimized()
{
	return PersonalUIChatData::Hub().bMinimized;
}

bool IsMinimizedLit()
{
	const PersonalUIChatData::FHub& H = PersonalUIChatData::Hub();
	return H.bMinimized && H.bLit;
}

void SetMinimized(bool bMinimized, const TCHAR* Why)
{
	using namespace PersonalUIChatData;
	FHub& H = Hub();
	LoadState();
	if (H.bMinimized == bMinimized)
	{
		return;
	}
	H.bMinimized = bMinimized;
	H.bLit = false;
	SaveState();
	if (FPersonalNewInterface::IsActive())
	{
		// Every chat window off the desk and the small frame on it, or back: at once.
		ApplyWindows();
	}
	Log(FString::Printf(TEXT("%s (%s)"), bMinimized ? TEXT("minimized") : TEXT("back from minimized"), Why));
}

int32 MinimizedSidePx(int32 Step)
{
	// The 24 css px window button with 4 css px around it: 32 css px.
	return PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step) + 2 * PersonalUISizes::CssPx(4.f, Step);
}

FIntPoint MinimizedPlace()
{
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (!Desk.FindSpec(WindowId))
	{
		// The main window was not shown yet (minimized from the start): the desk learns its spec, so its rectangle is its saved place.
		Desk.Open(Spec(0));
		Desk.Close(WindowId);
	}
	const FIntRect Main = Desk.Rect(WindowId);
	return FIntPoint(Main.Min.X, Main.Max.Y - MinimizedSidePx(FMath::Max(1, Desk.GetStep())));
}

FPersonalUIWindowSpec MinimizedSpec()
{
	FPersonalUIWindowSpec S;
	S.Id = MinimizedId;
	S.bOwnLook = true;
	S.bHud = true;
	S.bNoEscape = true;
	S.bPin = false;
	S.bClose = false;
	S.bSnaps = false;
	S.Resize = EPersonalUIResize::None;
	// It does not move or size by itself and is not saved: it follows the main window's saved place.
	S.bFixed = true;
	S.bOwnSave = true;
	S.FramePxAt = [](int32 Step) { return PersonalUIChatWidgets::FramePx(Step); };
	S.InsidePxAt = [](int32 Step)
	{
		const int32 Side = MinimizedSidePx(Step) - 2 * PersonalUIChatWidgets::FramePx(Step);
		return FIntPoint(Side, Side);
	};
	S.DefaultInsideCss = FVector2D(28.0, 28.0);
	S.DefaultPlace = FVector2D(0.0, 1.0);
	return S;
}

// --- The replaced windows, the specs, the tick ----------------------------------------------------------------------------------

namespace
{
	int32 ReplacedIds[NumWindows] = {INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE};
}

void RegisterReplaced()
{
	for (int32 W = 0; W < NumWindows; ++W)
	{
		if (ReplacedIds[W] == INDEX_NONE)
		{
			ReplacedIds[W] = FPersonalNewInterface::RegisterReplacedWindow(HisWindowOf(W));
		}
	}
}

void UnregisterReplaced()
{
	for (int32 W = 0; W < NumWindows; ++W)
	{
		if (ReplacedIds[W] != INDEX_NONE)
		{
			FPersonalNewInterface::Unregister(ReplacedIds[W]);
			ReplacedIds[W] = INDEX_NONE;
		}
	}
}

bool IsReplacedRegistered()
{
	return ReplacedIds[0] != INDEX_NONE;
}

FPersonalUIWindowSpec Spec(int32 Window)
{
	FPersonalUIWindowSpec S;
	S.Id = WindowIdOf(Window);
	S.bOwnLook = true;
	// An on-screen piece: behind the other windows, never in the Escape order.
	S.bHud = true;
	S.bNoEscape = true;
	S.bPin = false;
	S.bClose = false;
	S.bSnaps = true;
	S.Resize = EPersonalUIResize::All;
	S.FramePxAt = [](int32 Step) { return PersonalUIChatWidgets::FramePx(Step); };
	// Fixes A (gvbz, 2026-12-03): moved and sized only while Quick-show is held, the UI locked or not: 16 css px on each edge size it, the
	// rest of the window moves it (a chat window's title bar included), and the text, the scrollbar, the buttons and the input take no
	// mouse then. Without the key every press is chat's.
	S.bKeyOnly = true;
	S.DefaultInsideCss = Window == 0 ? FVector2D(520.0, 190.0) : FVector2D(360.0, 190.0);
	S.MinInsideCss = FVector2D(PersonalUIChatWidgets::MinInsideWCss, PersonalUIChatWidgets::MinInsideHCssOf(Window));
	// Without his rectangle: the bottom left; a chat window a little in from the top left.
	S.DefaultPlace = Window == 0 ? FVector2D(0.0, 1.0) : FVector2D(0.05 * Window, 0.1 + 0.05 * Window);
	return S;
}

bool PlaceFromHisOnce(int32 Window)
{
	using namespace PersonalUIChatData;
	const TCHAR* Id = WindowIdOf(Window);
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (!Desk.IsOpen(Id))
	{
		return false;
	}
	// The default layout (2026-12-16): a window of gvbz's layout starts at its default place, not at his window's.
	if (const FPersonalUIWindowSpec* LayoutSpec = Desk.FindSpec(Id); LayoutSpec && LayoutSpec->bDefaultFromEdges)
	{
		return true;
	}
	const FPersonalUIWindowSaved* Saved = Desk.FindState(Id);
	if (Saved && Saved->bHasPlace)
	{
		return false;
	}
	const FSource& S = Source();
	FIntRect His;
	if (!S.HisRect || !S.HisRect(Window, His))
	{
		// Not laid out yet: the next tick tries again.
		return false;
	}
	const int32 Step = FMath::Max(1, Desk.GetStep());
	const int32 F2 = 2 * PersonalUIChatWidgets::FramePx(Step);
	const FIntPoint Min = MinInsidePx(Window, Step) + FIntPoint(F2, F2);
	const FIntPoint Size(FMath::Max(His.Width(), Min.X), FMath::Max(His.Height(), Min.Y));
	SetWindowRect(Window, FIntRect(His.Min, His.Min + Size));
	Log(FString::Printf(TEXT("window %d: first place from his chat window: %d,%d, %d x %d px (%s)"), Window, His.Min.X, His.Min.Y, His.Width(), His.Height(), *PersonalUIWindows::Describe(Id)));
	return true;
}

void Tick(float DeltaTime)
{
	using namespace PersonalUIChatData;
	FHub& H = Hub();
	if (!FPersonalNewInterface::IsActive())
	{
		if (H.bWasActive)
		{
			// Off: the own logs are forgotten; they fill from his store when the new interface comes on again.
			H.bWasActive = false;
			DropAllWindows();
		}
		return;
	}
	H.bWasActive = true;
	if (!PersonalUIWindows::HasLayer())
	{
		return;
	}
	SyncForTests();
}

void SyncForTests()
{
	using namespace PersonalUIChatData;
	FHub& H = Hub();
	H.bWasActive = true;
	const int32 MaskBefore = H.OpenMask;
	LoadState();
	// Another character's state: the logs of the windows it has closed are let go.
	for (int32 W = 1; W < NumWindows && MaskBefore != H.OpenMask; ++W)
	{
		if (!IsOpenBit(W))
		{
			DropAll(W);
		}
	}
	ApplyWindows();
	UACEUIGameplayBinder* B = Binder();
	if (H.LastBinder.Get() != B)
	{
		// Another binder (the world entered again): its store has its own serials, so the own logs start over from it.
		DropAllWindows();
		H.LastBinder = B;
	}
	// The destination: one number compared; the caption is read again only when it changed.
	const int32 Now = FPersonalNewInterface::ChatChannel(B);
	if (Now != H.Channel)
	{
		H.Channel = Now;
		H.Caption = FText::FromString(FPersonalNewInterface::ChatChannelCaption(Now));
		H.TargetW = 0;
	}
	// The open windows' lines (minimized ones too: nothing is lost, and their scroll places stay). A closed window is not read.
	for (int32 W = 0; W < NumWindows; ++W)
	{
		if (!IsOpenBit(W))
		{
			continue;
		}
		FWin& Each = Win(W);
		const bool bReadBefore = Each.Feed.bRead;
		const PersonalUIChatFeed::FChange Change = PersonalUIChatFeed::Read(Each.Feed, B, W);
		if (H.bMinimized && bReadBefore && Change.Added > 0)
		{
			// New text for a window that was showing: the small frame's sign lights up until the windows are back.
			H.bLit = true;
		}
		ApplyChange(W, Change);
	}
}

void Shutdown()
{
	using namespace PersonalUIChatData;
	// The rows and the inputs are objects held here: let go with the subsystem, not at the program's end.
	DropAllWindows();
	Hub().LastBinder.Reset();
	Hub().bWasActive = false;
	ResetInputForTests();
}

int32 RowsMadeForTests()
{
	return PersonalUIChatData::Hub().RowsMade;
}

int32 ReflowsForTests()
{
	return PersonalUIChatData::Hub().Reflows;
}

int32 LayoutsForTests()
{
	return PersonalUIChatData::Hub().Layouts;
}

void ResetForTests()
{
	using namespace PersonalUIChatData;
	DropAllWindows();
	for (int32 W = 0; W < NumWindows; ++W)
	{
		if (PersonalUIWindows::IsOpen(WindowIdOf(W)))
		{
			PersonalUIWindows::Close(WindowIdOf(W), TEXT("test"));
		}
	}
	if (PersonalUIWindows::IsOpen(MinimizedId))
	{
		PersonalUIWindows::Close(MinimizedId, TEXT("test"));
	}
	const FSource* Test = Hub().TestSource;
	Hub() = FHub();
	Hub().TestSource = Test;
	ResetInputForTests();
}

FString Describe()
{
	using namespace PersonalUIChatData;
	const FHub& H = Hub();
	const FWin& W = Win(0);
	FString Open;
	for (int32 N = 1; N < NumWindows; ++N)
	{
		if (IsOpenBit(N))
		{
			Open += FString::Printf(TEXT(" %d (%d lines)"), N, Win(N).Feed.Lines.Num());
		}
	}
	return FString::Printf(TEXT("%s; %d lines, %d rows; offset %.0f of %d (view %d), %s%s%s; destination %d '%s'; %s; chat windows open:%s; inputs %s%s"), IsShown() ? TEXT("shown") : TEXT("not shown"),
		W.Feed.Lines.Num(), W.Rows.Num(), W.Scroll.OffsetPx, W.Scroll.ContentPx, W.Scroll.ViewPx, W.Scroll.bStick ? TEXT("at the bottom") : TEXT("scrolled up"),
		W.Scroll.bUnread ? TEXT(", unread") : TEXT(""), H.bExpanded ? TEXT(", expanded") : TEXT(""), H.Channel, *H.Caption.ToString(),
		PersonalUIWindows::IsOpen(WindowId) ? *PersonalUIWindows::Describe(WindowId) : TEXT("closed"), Open.IsEmpty() ? TEXT(" none") : *Open,
		HideInputs() ? TEXT("hidden") : TEXT("shown"), H.bMinimized ? (H.bLit ? TEXT("; minimized, lit") : TEXT("; minimized")) : TEXT(""));
}
}
