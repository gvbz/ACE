#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUICharacter.h"
#include "Personal/UI/PersonalUICommunity.h"
#include "Personal/UI/PersonalUIQuests.h"
#include "Personal/UI/PersonalUISettings.h"
#include "Personal/UI/PersonalUIWorld.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Dom/JsonObject.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"

using PersonalUISizes::ESize;

namespace PersonalUIMenu
{
namespace
{
	struct FWindowState
	{
		int32 Section = 0;
		/** The page last shown in each section. */
		TArray<int32> Pages;
		TWeakPtr<SPersonalUIMenuWindow> Widget;
	};

	struct FState
	{
		TMap<FString, FWindowState> Windows;
		/** 2026-11-29: the page any window last showed in each section (the status bar's Character Information button opens it). */
		TMap<int32, int32> LastPages;
		TArray<int32> KeyIds;
		TOptional<bool> TestShift;
		FString TestLabel;
		/** Long check fixes (plan 46): the window the keys act on, and the window each gem opened (by section). */
		FString KeysWindow;
		TMap<int32, FString> GemWindows;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	FString Simple(const FString& Name)
	{
		return Name.Replace(TEXT(" "), TEXT("")).ToLower();
	}

	FWindowState* Find(const FString& Id)
	{
		return IsOpen(Id) ? State().Windows.Find(Id) : nullptr;
	}

	void Refresh(const FString& Id)
	{
		if (const FWindowState* W = State().Windows.Find(Id))
		{
			if (const TSharedPtr<SPersonalUIMenuWindow> Widget = W->Widget.Pin())
			{
				Widget->Refresh();
			}
		}
	}

	void Log(const FString& Id, const TCHAR* What, const TCHAR* Source)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: menu %s %s (%s)"), *Describe(Id), What, Source);
	}

	/** After the frame window closed it (Close, Escape, the layer gone): the log line, then the window's state is forgotten. */
	void OnWindowClosed(const FString& Id, const FString& Source)
	{
		FState& S = State();
		if (const FWindowState* W = S.Windows.Find(Id))
		{
			const FString Page = PageName(W->Section, W->Pages.IsValidIndex(W->Section) ? W->Pages[W->Section] : INDEX_NONE);
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: menu '%s' %s%s%s closed (%s)"), *Id, *SectionName(W->Section), Page.IsEmpty() ? TEXT("") : TEXT(", "), *Page, *Source);
			S.Windows.Remove(Id);
		}
	}

	FString FirstFreeId()
	{
		for (int32 N = 1;; ++N)
		{
			const FString Id = FString::Printf(TEXT("%s%d"), IdPrefix, N);
			if (!PersonalUIWindows::IsOpen(Id))
			{
				return Id;
			}
		}
	}

	/** Brings the open window that shows a section and page (not Except) to the front; false when none does. */
	bool BringShowing(int32 Section, int32 Page, const FString& Except, const TCHAR* Source)
	{
		const FString Other = FindShowing(Section, Page, Except);
		if (Other.IsEmpty())
		{
			return false;
		}
		PersonalUIWindows::Raise(Other);
		Log(Other, TEXT("to the front"), Source);
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Menu"),
		TEXT("New interface, the main menu window (needs the new interface on in the world). <Section> [Page] [new]: as the section's key ")
		TEXT("(opens, switches, brings to the front or closes; without a page, the section's key page), or with new as Shift and click ")
		TEXT("(another window). Sections: Backpack, Community, Spells, Character, Quests, World, Settings; pages by name (spaces may be ")
		TEXT("left out). close: closes the front one. closeall: closes every main menu window. pin [id] [0|1]: pins or unpins one (the ")
		TEXT("front one without an id; toggles without 0 or 1). move <id> <x> <y>: puts its top left there, in css px (kept on screen)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& InArgs, UWorld*)
		{
			if (!FPersonalNewInterface::IsActive())
			{
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: the main menu window needs the new interface on in the world (personal.NewInterface 1)"));
				return;
			}
			TArray<FString> Args = InArgs;
			if (Args.Num() == 1 && Args[0].Equals(TEXT("close"), ESearchCase::IgnoreCase))
			{
				const FString Front = FrontWindow();
				if (!Front.IsEmpty())
				{
					Close(Front, TEXT("console"));
				}
				return;
			}
			if (Args.Num() == 1 && Args[0].Equals(TEXT("closeall"), ESearchCase::IgnoreCase))
			{
				CloseAll(TEXT("console"));
				return;
			}
			if (Args.Num() >= 1 && Args[0].Equals(TEXT("pin"), ESearchCase::IgnoreCase))
			{
				// pin [id] [0|1]: the front one without an id; toggles without 0 or 1.
				const FString Id = Args.Num() > 1 && Args[1] != TEXT("0") && Args[1] != TEXT("1") ? Args[1] : FrontWindow();
				const FString& On = Args.Last();
				if (!IsOpen(Id))
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Menu pin: no open main menu window '%s'"), *Id);
					return;
				}
				SetPinned(Id, On == TEXT("0") ? false : On == TEXT("1") ? true : !IsPinned(Id));
				return;
			}
			if (Args.Num() >= 1 && Args[0].Equals(TEXT("move"), ESearchCase::IgnoreCase))
			{
				// move <id> <x> <y>: the window's top left in css px, kept on screen as a drag is (pinned or not).
				if (Args.Num() != 4 || !IsOpen(Args[1]) || !Args[2].IsNumeric() || !Args[3].IsNumeric())
				{
					UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Menu move <id> <x> <y>: an open main menu window and two numbers (css px)"));
					return;
				}
				FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
				Desk.MoveTo(Args[1], FIntPoint(PersonalUISizes::CssPx(FCString::Atof(*Args[2]), Desk.GetStep()), PersonalUISizes::CssPx(FCString::Atof(*Args[3]), Desk.GetStep())));
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: window %s moved (console)"), *PersonalUIWindows::Describe(Args[1]));
				return;
			}
			const bool bNew = Args.Num() > 1 && Args.Last().Equals(TEXT("new"), ESearchCase::IgnoreCase);
			if (bNew)
			{
				Args.Pop();
			}
			const int32 Section = Args.Num() ? FindSection(Args[0]) : INDEX_NONE;
			FString PageText;
			for (int32 I = 1; I < Args.Num(); ++I)
			{
				PageText += (I > 1 ? TEXT(" ") : TEXT("")) + Args[I];
			}
			const int32 Page = PageText.IsEmpty() ? INDEX_NONE : FindPage(Section, PageText);
			if (Section == INDEX_NONE || (!PageText.IsEmpty() && Page == INDEX_NONE))
			{
				UE_LOG(LogTemp, Warning, TEXT("PersonalUI: personal.UI.Menu %s: no such section or page"), *FString::Join(InArgs, TEXT(" ")));
				return;
			}
			if (bNew)
			{
				OpenNew(Section, Page, FrontWindow(), TEXT("console"));
			}
			else
			{
				SectionKey(Section, Page, TEXT("console"));
			}
		}));
}

TConstArrayView<FSection> Sections()
{
	// The last name is the page the section's key opens (gvbz, 2026-11-26).
	static const FSection List[] = {
		{TEXT("Backpack"), {}, nullptr},
		{TEXT("Community"), {TEXT("Allegiance"), TEXT("Fellowship"), TEXT("Friends"), TEXT("Squelch")}, TEXT("Fellowship")},
		{TEXT("Spells"), {TEXT("Spellbook"), TEXT("Components")}, TEXT("Spellbook")},
		// Plan 43 (2026-12-09): Cantrips and Luminance after Information.
		{TEXT("Character"), {TEXT("Attributes"), TEXT("Skills"), TEXT("Titles"), TEXT("Information"), TEXT("Cantrips"), TEXT("Luminance")}, TEXT("Skills")},
		{TEXT("Quests"), {TEXT("Contracts"), TEXT("Journal"), TEXT("Books")}, TEXT("Contracts")},
		{TEXT("World"), {TEXT("Map"), TEXT("Atlas"), TEXT("House")}, TEXT("Map")},
		{TEXT("Settings"), {TEXT("Game Play"), TEXT("Character"), TEXT("Chat"), TEXT("Config"), TEXT("Keybinds")}, TEXT("Game Play")},
	};
	return List;
}

int32 KeyPage(int32 Section)
{
	if (!Sections().IsValidIndex(Section) || !Sections()[Section].KeyPage)
	{
		return INDEX_NONE;
	}
	return Sections()[Section].Pages.IndexOfByPredicate([Section](const TCHAR* Page) { return FCString::Strcmp(Page, Sections()[Section].KeyPage) == 0; });
}

int32 FindSection(const FString& Name)
{
	const TConstArrayView<FSection> All = Sections();
	for (int32 I = 0; I < All.Num(); ++I)
	{
		if (Simple(All[I].Name) == Simple(Name))
		{
			return I;
		}
	}
	return INDEX_NONE;
}

int32 FindPage(int32 Section, const FString& Name)
{
	if (!Sections().IsValidIndex(Section))
	{
		return INDEX_NONE;
	}
	const TArray<const TCHAR*>& Pages = Sections()[Section].Pages;
	for (int32 I = 0; I < Pages.Num(); ++I)
	{
		if (Simple(Pages[I]) == Simple(Name))
		{
			return I;
		}
	}
	return INDEX_NONE;
}

FString SectionName(int32 Section)
{
	return Sections().IsValidIndex(Section) ? FString(Sections()[Section].Name) : FString();
}

FString PageName(int32 Section, int32 Page)
{
	return Sections().IsValidIndex(Section) && Sections()[Section].Pages.IsValidIndex(Page) ? FString(Sections()[Section].Pages[Page]) : FString();
}

int32 NumPages(int32 Section)
{
	return Sections().IsValidIndex(Section) ? Sections()[Section].Pages.Num() : 0;
}

int32 SectionRowPx(int32 Step)
{
	return PersonalUISizes::CssPx(8.f, Step) + PersonalUISizes::Px(ESize::TabHeightB2, Step);
}

FIntRect ClosePx(int32 InsideWidthPx, int32 Step)
{
	const int32 B = PersonalUISizes::Px(ESize::WindowButton, Step);
	const int32 Top = (SectionRowPx(Step) - PersonalUISizes::CssPx(4.f, Step) - B) / 2;
	const int32 Right = InsideWidthPx - PersonalUISizes::CssPx(CloseRightCss, Step);
	return FIntRect(Right - B, Top, Right, Top + B);
}

int32 PageRowPx(int32 Step)
{
	return PersonalUISizes::CssPx(2.f, Step) + PersonalUISizes::Px(ESize::TabHeightB2, Step);
}

int32 RowsPx(int32 Section, int32 Step)
{
	return SectionRowPx(Step) + (NumPages(Section) > 0 ? PageRowPx(Step) : 0);
}

bool IsConfigShown(const FString& Id)
{
	const int32 Settings = FindSection(TEXT("Settings"));
	return SectionOf(Id) == Settings && PageOf(Id) == FindPage(Settings, TEXT("Config"));
}

bool IsMapShown(const FString& Id)
{
	const int32 World = FindSection(TEXT("World"));
	return SectionOf(Id) == World && PageOf(Id) == FindPage(World, TEXT("Map"));
}

const TCHAR* SizedPageId(const FString& Id)
{
	if (SectionOf(Id) == FindSection(TEXT("Backpack")))
	{
		return BackpackPageId;
	}
	if (IsMapShown(Id))
	{
		return MapPageId;
	}
	return IsConfigShown(Id) ? ConfigPageId : nullptr;
}

FVector2D KeptSizeCss(const TCHAR* PageId)
{
	const FPersonalUIWindowSaved* Kept = PageId ? PersonalUIWindows::Desk().FindSaved(PageId) : nullptr;
	return Kept && Kept->bHasSize ? Kept->InsideCss : FVector2D::ZeroVector;
}

float KeptHeightCss(const TCHAR* PageId)
{
	const FPersonalUIWindowSaved* Kept = PageId ? PersonalUIWindows::Desk().FindSaved(PageId) : nullptr;
	return Kept && Kept->bHasSize ? float(Kept->InsideCss.Y) : 0.f;
}

bool TakeOverBackpackHeight()
{
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (KeptHeightCss(BackpackPageId) > 0.f)
	{
		return false;
	}
	// The window ids with a saved size (Menu1, Menu2, ...), by number: the Backpack's height was kept per window before.
	TArray<TPair<int32, FString>> Ids;
	const TSharedRef<FJsonObject> All = Desk.ToJson();
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : All->Values)
	{
		const FString Rest = Pair.Key.StartsWith(IdPrefix) ? Pair.Key.RightChop(FCString::Strlen(IdPrefix)) : FString();
		const FPersonalUIWindowSaved* S = Desk.FindSaved(Pair.Key);
		if (!Rest.IsEmpty() && Rest.IsNumeric() && S && S->bHasSize)
		{
			Ids.Add({FCString::Atoi(*Rest), Pair.Key});
		}
	}
	Ids.Sort([](const TPair<int32, FString>& A, const TPair<int32, FString>& B) { return A.Key < B.Key; });
	float Height = 0.f;
	for (const TPair<int32, FString>& Each : Ids)
	{
		FPersonalUIWindowSaved S = *Desk.FindSaved(Each.Value);
		// A size saved with the full frame (inside 868 css px across, 2026-11-28) keeps its outer height with the thin frame: the
		// frames' difference is added (the slot rows' rounding did this before).
		const double FullFrameInsideW = InsideWidthCss - 2.0 * (PersonalUISizes::Px(ESize::FrameFull, 100) - PersonalUISizes::Px(ESize::FrameThin, 100));
		const double Inside = S.InsideCss.Y + (FMath::IsNearlyEqual(S.InsideCss.X, FullFrameInsideW, 0.5) ? InsideWidthCss - FullFrameInsideW : 0.0);
		if (Height <= 0.f && Inside > InsideHeightCss + 0.5)
		{
			Height = float(Inside);
		}
		// The window ids keep no height from now on (their place, pin and scale stay).
		S.bHasSize = false;
		Desk.SetSaved(Each.Value, &S);
	}
	if (Height <= 0.f)
	{
		return false;
	}
	FPersonalUIWindowSaved Kept;
	Kept.InsideCss = FVector2D(InsideWidthCss, Height);
	Kept.bHasSize = true;
	Desk.SetSaved(BackpackPageId, &Kept);
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: menu: the Backpack's height %.0f taken over from '%s'"), Height, Ids.Num() ? *Ids[0].Value : TEXT(""));
	if (Desk.OnSavedChanged)
	{
		Desk.OnSavedChanged();
	}
	return true;
}

FPersonalUIWindowSpec MakeSpec(const FString& Id)
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = Id;
	// 2026-11-28: the thin frame (4 css px), as every other window. The window keeps its outer size (InsideWidthCss).
	Spec.bFullFrame = false;
	Spec.bPin = true;
	Spec.bClose = true;
	// The bottom edge makes the window taller on the Backpack section and on Settings, Config, down to the bottom of the screen.
	// After-merge build 1 (gvbz, 2026-12-01): both by the pixel (the Backpack was one slot row at a time), never below the normal
	// size; each page keeps its own height (SizedPageId), saved under its own id; every other page has the normal size.
	// Map build 2 (gvbz, 2026-12-04): the Map page sizes by the right edge too, by the pixel, up to the screen, never narrower
	// than the normal width; it keeps its own width and height (Page.Map). The other sized pages keep the bottom edge only.
	Spec.Resize = EPersonalUIResize::RightBottom;
	Spec.ResizeAllowed = [Id] { return SizedPageId(Id) != nullptr; };
	Spec.ResizeXAllowed = [Id] { return IsMapShown(Id); };
	Spec.MinInsideCss = FVector2D(InsideWidthCss, InsideHeightCss);
	Spec.RowStepPx = [](int32) { return 1; };
	Spec.HeldSize = [Id](FVector2D& InsideCss)
	{
		const TCHAR* Page = SizedPageId(Id);
		if (!Page)
		{
			return false;
		}
		const bool bWide = FCString::Strcmp(Page, MapPageId) == 0;
		InsideCss = FVector2D(bWide ? FMath::Max(double(InsideWidthCss), KeptSizeCss(Page).X) : double(InsideWidthCss), FMath::Max(InsideHeightCss, KeptHeightCss(Page)));
		return true;
	};
	Spec.HoldSize = [Id](FVector2D InsideCss)
	{
		// Called at a drag's end (FPersonalUIDesk::Store); the page's entry, not the window's, takes the height.
		const TCHAR* Page = SizedPageId(Id);
		if (!Page)
		{
			return false;
		}
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		const FPersonalUIWindowSaved* Before = Desk.FindSaved(Page);
		FPersonalUIWindowSaved Kept = Before ? *Before : FPersonalUIWindowSaved();
		const bool bWide = FCString::Strcmp(Page, MapPageId) == 0;
		Kept.InsideCss = FVector2D(bWide ? FMath::Max(double(InsideWidthCss), InsideCss.X) : double(InsideWidthCss), FMath::Max(double(InsideHeightCss), InsideCss.Y));
		Kept.bHasSize = true;
		Desk.SetSaved(Page, &Kept);
		return true;
	};
	Spec.DefaultInsideCss = FVector2D(InsideWidthCss, InsideHeightCss);
	Spec.DefaultPlace = FVector2D(0.5, 0.5);
	// 2026-11-28 (gvbz): it snaps like the thin-frame windows, to the screen's edges, to them and to the target bar.
	Spec.bSnaps = true;
	Spec.bMainMenu = true;
	Spec.MoveBandPx = [](int32 Step) { return SectionRowPx(Step); };
	Spec.BodyTopPx = [Id](int32 Step) { return RowsPx(SectionOf(Id), Step); };
	Spec.BandLinesPx = [Id](int32 Step)
	{
		const int32 Line = PersonalUISizes::Px(ESize::TabLine, Step);
		TArray<int32> Lines = {SectionRowPx(Step) - Line};
		if (NumPages(SectionOf(Id)) > 0)
		{
			Lines.Add(SectionRowPx(Step) + PageRowPx(Step) - Line);
		}
		return Lines;
	};
	Spec.OnClosed = [Id](const FString& Source) { OnWindowClosed(Id, Source); };
	return Spec;
}

TArray<FString> OpenWindows()
{
	TArray<FString> Out;
	for (const FString& Id : PersonalUIWindows::Desk().Order())
	{
		if (State().Windows.Contains(Id))
		{
			Out.Add(Id);
		}
	}
	return Out;
}

FString FrontWindow()
{
	const TArray<FString> Open = OpenWindows();
	return Open.Num() ? Open.Last() : FString();
}

bool IsOpen(const FString& Id)
{
	return State().Windows.Contains(Id) && PersonalUIWindows::IsOpen(Id);
}

int32 SectionOf(const FString& Id)
{
	const FWindowState* W = Find(Id);
	return W ? W->Section : INDEX_NONE;
}

int32 PageOf(const FString& Id)
{
	const FWindowState* W = Find(Id);
	return W && NumPages(W->Section) > 0 && W->Pages.IsValidIndex(W->Section) ? W->Pages[W->Section] : INDEX_NONE;
}

TSharedPtr<SPersonalUIMenuWindow> FindWidget(const FString& Id)
{
	const FWindowState* W = Find(Id);
	return W ? W->Widget.Pin() : nullptr;
}

FString Describe(const FString& Id)
{
	const FString Page = PageName(SectionOf(Id), PageOf(Id));
	return FString::Printf(TEXT("'%s' %s%s%s"), *Id, *SectionName(SectionOf(Id)), Page.IsEmpty() ? TEXT("") : TEXT(", "), *Page);
}

FString FindShowing(int32 Section, int32 Page, const FString& Except)
{
	const TArray<FString> Open = OpenWindows();
	for (int32 I = Open.Num() - 1; I >= 0; --I)
	{
		if (Open[I] != Except && SectionOf(Open[I]) == Section && PageOf(Open[I]) == Page)
		{
			return Open[I];
		}
	}
	return FString();
}

FString OpenNew(int32 Section, int32 InPage, const FString& From, const TCHAR* Source)
{
	if (!Sections().IsValidIndex(Section))
	{
		return FString();
	}
	// The section's key page unless a page is named; none for a section with no pages.
	const int32 Page = NumPages(Section) == 0 ? INDEX_NONE : InPage >= 0 && InPage < NumPages(Section) ? InPage : KeyPage(Section);
	// No two main menu windows show the same section and page: the one that shows it comes to the front instead.
	if (BringShowing(Section, Page, FString(), Source))
	{
		return FindShowing(Section, Page);
	}
	const FString Id = FirstFreeId();
	// Plan 46: an id is used again after its window closed; the new window is neither the keys' nor a gem's until it is made so.
	for (auto It = State().GemWindows.CreateIterator(); It; ++It)
	{
		if (It.Value() == Id)
		{
			It.RemoveCurrent();
		}
	}
	if (State().KeysWindow == Id)
	{
		State().KeysWindow.Reset();
	}
	// After-merge build 1: a Backpack height kept under a window id before is the page's from now on (once).
	TakeOverBackpackHeight();
	FWindowState& W = State().Windows.Add(Id);
	W.Section = Section;
	// Each section starts on its key page.
	for (int32 S = 0; S < Sections().Num(); ++S)
	{
		W.Pages.Add(FMath::Max(0, KeyPage(S)));
	}
	if (Page != INDEX_NONE)
	{
		W.Pages[Section] = Page;
		State().LastPages.Add(Section, Page);
	}
	const TSharedRef<SPersonalUIMenuWindow> Widget = SNew(SPersonalUIMenuWindow).Id(Id).TestLabel(State().TestLabel);
	W.Widget = Widget;
	PersonalUIWindows::Open(MakeSpec(Id), Widget);
	// Built before the window was open: it follows its section and page now.
	Widget->Refresh();
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (!From.IsEmpty() && Desk.IsOpen(From))
	{
		// Shift and click: 24 css px right and down from the window it came from, kept on screen.
		const int32 Offset = PersonalUISizes::CssPx(NewWindowOffsetCss, Desk.GetStep());
		Desk.MoveTo(Id, Desk.Rect(From).Min + FIntPoint(Offset, Offset));
	}
	Log(Id, From.IsEmpty() ? TEXT("open") : *FString::Printf(TEXT("open from '%s'"), *From), Source);
	return Id;
}

bool Show(const FString& Id, int32 Section, int32 InPage, const TCHAR* Source)
{
	FWindowState* W = Find(Id);
	if (!W || !Sections().IsValidIndex(Section))
	{
		return false;
	}
	// The page named, or the one this window last showed in that section (its key page the first time).
	const int32 Page = NumPages(Section) == 0 ? INDEX_NONE : InPage >= 0 && InPage < NumPages(Section) ? InPage : W->Pages[Section];
	if (W->Section == Section && PageOf(Id) == Page)
	{
		return true;
	}
	// Another window shows it already: that one comes to the front, and this one stays as it was.
	if (BringShowing(Section, Page, Id, Source))
	{
		return false;
	}
	W->Section = Section;
	if (Page != INDEX_NONE)
	{
		W->Pages[Section] = Page;
		State().LastPages.Add(Section, Page);
	}
	Refresh(Id);
	Log(Id, TEXT("shown"), Source);
	return true;
}

void Close(const FString& Id, const TCHAR* Source)
{
	if (IsOpen(Id))
	{
		PersonalUIWindows::Close(Id, Source);
	}
}

void CloseAll(const TCHAR* Source)
{
	for (const FString& Id : OpenWindows())
	{
		Close(Id, Source);
	}
}

bool IsPinned(const FString& Id)
{
	return PersonalUIWindows::Desk().IsPinned(Id);
}

void SetPinned(const FString& Id, bool bPinned)
{
	if (!IsOpen(Id) || IsPinned(Id) == bPinned)
	{
		return;
	}
	PersonalUIWindows::SetPinned(Id, bPinned);
	Refresh(Id);
	Log(Id, bPinned ? TEXT("pinned") : TEXT("unpinned"), TEXT("pin"));
}

int32 LastShownPage(int32 Section)
{
	const int32* Page = State().LastPages.Find(Section);
	return Page ? *Page : INDEX_NONE;
}

void SetLastShownPageForTests(int32 Section, int32 Page)
{
	if (Page == INDEX_NONE)
	{
		State().LastPages.Remove(Section);
	}
	else
	{
		State().LastPages.Add(Section, Page);
	}
}

bool IsGemWindow(const FString& Id)
{
	for (const TPair<int32, FString>& Pair : State().GemWindows)
	{
		if (Pair.Value == Id && IsOpen(Id))
		{
			return true;
		}
	}
	return false;
}

FString KeysWindow()
{
	FState& S = State();
	if (IsOpen(S.KeysWindow) && !IsGemWindow(S.KeysWindow))
	{
		return S.KeysWindow;
	}
	// None open: the front window that no gem opened (a window kept from before, or opened by Shift and click) is the keys' now.
	const TArray<FString> Open = OpenWindows();
	for (int32 I = Open.Num() - 1; I >= 0; --I)
	{
		if (!IsGemWindow(Open[I]))
		{
			S.KeysWindow = Open[I];
			return Open[I];
		}
	}
	S.KeysWindow.Reset();
	return FString();
}

void SectionKey(int32 Section, int32 InPage, const TCHAR* Source)
{
	if (!Sections().IsValidIndex(Section))
	{
		return;
	}
	// The key opens the section's key page (the console may name another page).
	const int32 Page = NumPages(Section) == 0 ? INDEX_NONE : InPage >= 0 && InPage < NumPages(Section) ? InPage : KeyPage(Section);
	// Long check fixes (plan 46): the keys act on one window, the one the keys opened; a gem's window is never changed by them.
	const FString Keys = KeysWindow();
	// Shown in the keys' window: in front, the key closes it, as retail's keys close their page; behind, it comes to the front.
	if (!Keys.IsEmpty() && SectionOf(Keys) == Section && PageOf(Keys) == Page)
	{
		if (FrontWindow() == Keys)
		{
			Close(Keys, Source);
		}
		else
		{
			PersonalUIWindows::Raise(Keys);
			Log(Keys, TEXT("to the front"), Source);
		}
		return;
	}
	// Shown in another window (a gem's, or one opened by Shift and click): that one comes to the front and nothing else changes.
	const FString Other = FindShowing(Section, Page, Keys);
	if (!Other.IsEmpty())
	{
		PersonalUIWindows::Raise(Other);
		Log(Other, TEXT("to the front"), Source);
		return;
	}
	// No keys' window: one opens at its saved place, and is the keys' window.
	if (Keys.IsEmpty())
	{
		State().KeysWindow = OpenNew(Section, Page, FString(), Source);
		return;
	}
	// Otherwise the keys' window changes to it (also from another page of the section) and comes to the front.
	Show(Keys, Section, Page, Source);
	PersonalUIWindows::Raise(Keys);
}

FString GemWindow(int32 Section)
{
	const FString* Kept = State().GemWindows.Find(Section);
	if (Kept && IsOpen(*Kept) && SectionOf(*Kept) == Section)
	{
		return *Kept;
	}
	// The front window that shows the section, if the gem's own does not.
	const TArray<FString> Open = OpenWindows();
	for (int32 I = Open.Num() - 1; I >= 0; --I)
	{
		if (SectionOf(Open[I]) == Section)
		{
			return Open[I];
		}
	}
	return FString();
}

FString GemPress(int32 Section, const TCHAR* Source)
{
	if (!Sections().IsValidIndex(Section))
	{
		return FString();
	}
	FState& S = State();
	// Lit (a window shows the section): the window that shows it closes, the gem's own first.
	const FString Showing = GemWindow(Section);
	if (!Showing.IsEmpty())
	{
		Close(Showing, Source);
		S.GemWindows.Remove(Section);
		return FString();
	}
	// Not lit: a new window on the section, on the page it last showed (its key page before any did), near the front window; the
	// windows already open stay as they are.
	const int32 Last = LastShownPage(Section);
	const FString Id = OpenNew(Section, Last, FrontWindow(), Source);
	if (!Id.IsEmpty())
	{
		S.GemWindows.Add(Section, Id);
	}
	return Id;
}

void OnSectionTab(const FString& Id, int32 Section, bool bShift)
{
	// The selected tab does nothing, with or without Shift.
	if (!IsOpen(Id) || Section == SectionOf(Id))
	{
		return;
	}
	if (bShift)
	{
		// Another window on the section's key page.
		OpenNew(Section, INDEX_NONE, Id, TEXT("shift and click"));
	}
	else
	{
		Show(Id, Section, INDEX_NONE, TEXT("tab"));
	}
}

void OnPageTab(const FString& Id, int32 Page, bool bShift)
{
	if (!IsOpen(Id) || Page == PageOf(Id))
	{
		return;
	}
	if (bShift)
	{
		OpenNew(SectionOf(Id), Page, Id, TEXT("shift and click"));
	}
	else
	{
		Show(Id, SectionOf(Id), Page, TEXT("tab"));
	}
}

bool IsShiftDown()
{
	if (State().TestShift.IsSet())
	{
		return State().TestShift.GetValue();
	}
	return FSlateApplication::IsInitialized() && FSlateApplication::Get().GetModifierKeys().IsShiftDown();
}

void SetShiftForTests(TOptional<bool> bShift)
{
	State().TestShift = bShift;
}

void SetTestLabelForTests(const FString& Label)
{
	State().TestLabel = Label;
}

void RegisterKeys()
{
	UnregisterKeys();
	TArray<int32>& Ids = State().KeyIds;
	for (int32 I = 0; I < Sections().Num(); ++I)
	{
		// Each key opens its section's key page. There is no Books key (gvbz, 2026-11-26).
		Ids.Add(FPersonalNewInterface::RegisterSectionKey(Sections()[I].Name, [I] { SectionKey(I, INDEX_NONE, TEXT("key")); }));
	}
	// Stage D5: the retail inventory page is hidden; whatever opens it (its key, the toolbar's backpack button, using the main
	// backpack or a pack) opens the new Backpack. The key closes it again, as it closes the retail page.
	FPersonalNewInterface::FPageTakeover Inventory;
	Inventory.Page = TEXT("InventoryPanel_Field");
	Inventory.Open = [](const FString&)
	{
		// Stage D5 1b: a side pack that was used: its block opens and is scrolled into view.
		const int32 Used = FPersonalNewInterface::TakeUsedPack();
		const int32 Backpack = FindSection(TEXT("Backpack"));
		const FString Showing = FindShowing(Backpack, INDEX_NONE);
		if (Showing.IsEmpty())
		{
			SectionKey(Backpack, INDEX_NONE, TEXT("retail inventory"));
		}
		else
		{
			PersonalUIWindows::Raise(Showing);
		}
		if (Used != 0)
		{
			PersonalUIBackpack::OpenUsedPack(Used);
		}
	};
	Inventory.IsOpen = [](const FString&) { return !FindShowing(FindSection(TEXT("Backpack")), INDEX_NONE).IsEmpty(); };
	Inventory.Close = [] { Close(FindShowing(FindSection(TEXT("Backpack")), INDEX_NONE), TEXT("retail inventory")); };
	Ids.Add(FPersonalNewInterface::RegisterPage(MoveTemp(Inventory)));
	// Stage E1: retail's Attributes, Skills and Titles pages open the Character section's pages.
	PersonalUICharacter::RegisterTakeover();
	// Stage E2: retail's Spellbook and Components pages open the Spells section's pages.
	PersonalUISpells::RegisterTakeover();
	// Stage E3: retail's Quests panel (Contracts, Journal, Page List) and its book window open the Quests section's pages.
	PersonalUIQuests::RegisterTakeover();
	// Stage E4: retail's social panel (Allegiance, Fellowship, Friends, Squelch) opens the Community section's pages.
	PersonalUICommunity::RegisterTakeover();
	// Stage E5: retail's options panel (Escape, the O and F11 keys, the toolbar's button) opens the Settings section's pages.
	PersonalUISettings::RegisterTakeover();
	// Map build 2: the World section (retail's World key, Toggle House Panel, the toolbar's World button, the target window's gem).
	PersonalUIWorld::RegisterTakeover();
}

void UnregisterKeys()
{
	for (const int32 Id : State().KeyIds)
	{
		FPersonalNewInterface::Unregister(Id);
	}
	State().KeyIds.Reset();
	PersonalUICharacter::UnregisterTakeover();
	PersonalUISpells::UnregisterTakeover();
	PersonalUIQuests::UnregisterTakeover();
	PersonalUICommunity::UnregisterTakeover();
	PersonalUISettings::UnregisterTakeover();
	PersonalUIWorld::UnregisterTakeover();
}
}
