// New interface, the plugin bar (PersonalUIPluginBar.h).
#include "Personal/UI/PersonalUIPluginBar.h"
#include "Personal/UI/PersonalUIPluginBarWidgets.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalNewInterfaceSubsystem.h"
#include "Personal/UI/PersonalUIHud.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEInputBindings.h"
#include "ACEPlayerController.h"
#include "Engine/GameInstance.h"
#include "Mods/ACEPluginOrder.h"
#include "Mods/ACEPluginPresentation.h"
#include "Mods/ACEPluginSubsystem.h"

namespace PersonalUIPluginBarData
{
	struct FHub
	{
		const PersonalUIPluginBar::FSource* TestSource = nullptr;
		TArray<FString> Entries;
		FString Signature;
		bool bHorizontal = false;
		bool bMinimized = false;
		int32 Generation = 0;
		double NextRead = 0.0;
		bool bWasActive = false;
		int32 Builds = 0;
	};

	FHub& Hub()
	{
		static FHub H;
		return H;
	}

	/** His plugin subsystem in the world (null outside a game). */
	UACEPluginSubsystem* Host()
	{
		UACEClientSubsystem* C = PersonalUIHud::Client();
		UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UACEPluginSubsystem>() : nullptr;
	}

	TSharedPtr<FACEClientPlugin> FindPlugin(UACEPluginSubsystem* H, const FString& Id)
	{
		for (const TSharedPtr<FACEClientPlugin>& P : H->Plugins)
		{
			if (P && P->Id == Id)
			{
				return P;
			}
		}
		return nullptr;
	}

	/** His bar's source (SACEPluginDesktop::Refresh), read through his public calls. */
	PersonalUIPluginBar::FSource MakeLive()
	{
		PersonalUIPluginBar::FSource S;
		S.Entries = []
		{
			TArray<FString> Out;
			UACEPluginSubsystem* H = Host();
			if (!H)
			{
				return Out;
			}
			TSet<FString> Enabled;
			for (const TSharedPtr<FACEClientPlugin>& P : H->Plugins)
			{
				if (P && P->Enabled)
				{
					Enabled.Add(P->Id);
				}
			}
			// His filter: the Plugin Manager, an enabled plugin, the UCM log with UCM on, the Waypoint map with Waypoint on.
			for (const FString& Id : H->PluginDisplayOrder())
			{
				const TSharedPtr<FACEClientPlugin> P = FindPlugin(H, Id);
				const bool bManager = Id == PersonalUIPluginBar::ManagerId;
				if (!bManager && !(P && P->Enabled) && !(Id == TEXT("ucm.log") && Enabled.Contains(TEXT("ucm")))
					&& !(Id == TEXT("waypoint.map") && Enabled.Contains(TEXT("waypoint"))))
				{
					continue;
				}
				Out.Add(Id);
			}
			return Out;
		};
		S.Signature = []
		{
			UACEPluginSubsystem* H = Host();
			if (!H)
			{
				return FString();
			}
			FString Next = (H->IsPluginBarHorizontal() ? FString(TEXT("horizontal|")) : FString(TEXT("vertical|"))) + FString::FromInt(H->GetPluginOrderRevision()) + TEXT("|");
			for (const TSharedPtr<FACEClientPlugin>& P : H->Plugins)
			{
				if (P && P->Enabled)
				{
					Next += P->Id + TEXT("|");
				}
			}
			return Next;
		};
		S.IsOpen = [](const FString& Id)
		{
			UACEPluginSubsystem* H = Host();
			if (!H)
			{
				return false;
			}
			// The Plugin Manager's own desktop is private to him; its saved visibility follows its open and close.
			return Id == PersonalUIPluginBar::ManagerId ? H->WasPluginWindowOpen(Id) : H->IsPluginWindowOpen(Id);
		};
		S.Visible = [] { UACEPluginSubsystem* H = Host(); return H && H->IsPluginBarVisible(); };
		S.Horizontal = [] { UACEPluginSubsystem* H = Host(); return H && H->IsPluginBarHorizontal(); };
		S.Minimized = [] { UACEPluginSubsystem* H = Host(); return H && H->IsPluginBarMinimized(); };
		S.Texture = [](const FString& Id) -> UTexture2D*
		{
			UACEPluginSubsystem* H = Host();
			const TSharedPtr<FACEClientPlugin> P = H ? FindPlugin(H, Id) : nullptr;
			if (!P)
			{
				return nullptr;
			}
			// As his badge (SACEPluginBadge): the plugin's presentation icon from its images folder, through its bounded cache.
			if (!P->Images)
			{
				P->Images = MakeShared<FACEPluginImageCache>();
			}
			return P->Images->Load(P->Directory, P->DisplayIcon());
		};
		// His bar's click (SACEPluginDesktop::Refresh): the Plugin Manager's panel, or the plugin's window through his public toggle.
		S.Toggle = [](const FString& Id)
		{
			if (UACEPluginSubsystem* H = Host())
			{
				if (Id == PersonalUIPluginBar::ManagerId)
				{
					H->TogglePanel();
				}
				else
				{
					H->TogglePluginWindow(Id);
				}
			}
		};
		S.SetMinimized = [](bool bMinimized) { if (UACEPluginSubsystem* H = Host()) H->SetPluginBarMinimized(bMinimized); };
		// The tooltip's name, as his bar's tooltip heads it. Fixes A (gvbz, 2026-12-03): the name only, no status and no hints.
		S.Title = [](const FString& Id)
		{
			UACEPluginSubsystem* H = Host();
			const TSharedPtr<FACEClientPlugin> P = H ? FindPlugin(H, Id) : nullptr;
			return Id == PersonalUIPluginBar::ManagerId ? FString(TEXT("Plugin Manager")) : P ? P->DisplayTitle()
				: Id == TEXT("ucm.log") ? FString(TEXT("UCM activity and problem log")) : FString(TEXT("Waypoint world / dungeon map"));
		};
		// Fixes A: the switch turns the new interface on at its next tick: wanted, and nothing holds it back (a window that blocks the
		// switch, a key being bound). His bar is not drawn in those frames either.
		S.ComingOn = []
		{
			const UACEClientSubsystem* C = PersonalUIHud::Client();
			if (!C || !UPersonalNewInterfaceSubsystem::IsWanted() || ACEInputBindings::IsEditing())
			{
				return false;
			}
			const UGameInstance* GI = C->GetGameInstance();
			const AACEPlayerController* PC = GI ? Cast<AACEPlayerController>(GI->GetFirstLocalPlayerController()) : nullptr;
			return FPersonalNewInterface::BlockingWindow(PC ? PC->GetActionDeckBinder() : nullptr).IsEmpty();
		};
		S.BeginReorder = [](const FString& Id) { return ACEPluginOrder::BeginDrag(Host(), Id, PersonalUIPluginBar::HisBarId); };
		S.SendNewWindowsBack = [] { PersonalUILayerOrder::SendNewWindowsBack(); };
		S.HisPlace = []
		{
			UACEPluginSubsystem* H = Host();
			return H ? H->GetPluginWindowPosition(PersonalUIPluginBar::HisBarId, FVector2D(8, 80)) : FVector2D(8, 80);
		};
		S.SlateScale = []
		{
			// The desk sits in a scaler on the new windows' layer; the scaler's own geometry carries Slate's scale over the viewport's
			// layers, the same scale his desktop (a viewport widget too) is laid out at.
			const TSharedPtr<SWidget> Scaler = PersonalUIWindows::DeskWidget()->GetParentWidget();
			if (!Scaler)
			{
				return 0.f;
			}
			const FGeometry& G = Scaler->GetPaintSpaceGeometry();
			return G.GetLocalSize().X > 0.f ? G.Scale : 0.f;
		};
		return S;
	}

	const PersonalUIPluginBar::FSource& Live()
	{
		static const PersonalUIPluginBar::FSource S = MakeLive();
		return S;
	}
}

namespace PersonalUIPluginBar
{
const TCHAR* const WindowId = TEXT("PluginBar");

void Log(const FString& Text)
{
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: plugin bar %s"), *Text);
}

void SetSourceForTests(const FSource* InSource)
{
	PersonalUIPluginBarData::Hub().TestSource = InSource;
	PersonalUIPluginBarData::Hub().NextRead = 0.0;
}

const FSource& Source()
{
	using namespace PersonalUIPluginBarData;
	return Hub().TestSource ? *Hub().TestSource : Live();
}

bool IsShown()
{
	return FPersonalNewInterface::IsActive() && PersonalUIWindows::IsOpen(WindowId);
}

const TArray<FString>& Entries()
{
	return PersonalUIPluginBarData::Hub().Entries;
}

bool IsHorizontal()
{
	return PersonalUIPluginBarData::Hub().bHorizontal;
}

bool IsMinimized()
{
	return PersonalUIPluginBarData::Hub().bMinimized;
}

int32 Generation()
{
	return PersonalUIPluginBarData::Hub().Generation;
}

FString EmblemFor(const FString& Id)
{
	// His bar: the Plugin Manager's entry shows the plugin.options gear; every other entry its own id's emblem.
	return Id == ManagerId ? FString(TEXT("plugin.options")) : Id;
}

UACEPluginSubsystem* PluginHost()
{
	using namespace PersonalUIPluginBarData;
	return Hub().TestSource ? nullptr : Host();
}

bool Click(const FString& Id, const TCHAR* Why)
{
	const FSource& S = Source();
	const bool bWasOpen = S.IsOpen && S.IsOpen(Id);
	if (S.Toggle)
	{
		S.Toggle(Id);
	}
	const bool bOpen = S.IsOpen && S.IsOpen(Id);
	if (bOpen && !bWasOpen && S.SendNewWindowsBack)
	{
		// The plugin windows (1500) and the Plugin Manager (1600) are not covered by the new windows' layer, which the press on the bar
		// brought in front.
		S.SendNewWindowsBack();
	}
	Log(FString::Printf(TEXT("'%s' %s (%s)"), *Id, bOpen == bWasOpen ? TEXT("clicked, no change") : bOpen ? TEXT("opened") : TEXT("closed"), Why));
	return bOpen;
}

FPersonalUIWindowSpec Spec()
{
	using namespace PersonalUIPluginBarData;
	const FHub& H = Hub();
	const int32 N = H.Entries.Num();
	const bool bH = H.bHorizontal, bM = H.bMinimized;
	FPersonalUIWindowSpec S;
	S.Id = WindowId;
	S.bOwnLook = true;
	// An on-screen piece: behind the other windows, not in the Escape order.
	S.bHud = true;
	S.bPin = true;
	S.bClose = false;
	S.bSnaps = true;
	S.Resize = EPersonalUIResize::None;
	S.FramePxAt = [](int32 Step) { return PersonalUIPluginBarWidgets::FramePx(Step); };
	// No head: it moves by its free parts (the frame band and the gaps); the slots keep their presses.
	S.MoveBandPx = [N, bH, bM](int32 Step) { return PersonalUIPluginBarWidgets::Layout(Step, N, bH, bM).Size.Y; };
	S.InsidePxAt = [N, bH, bM](int32 Step)
	{
		return PersonalUIPluginBarWidgets::Layout(Step, N, bH, bM).Size - FIntPoint(2, 2) * PersonalUIPluginBarWidgets::FramePx(Step);
	};
	const FIntPoint Inside100 = PersonalUIPluginBarWidgets::Layout(100, N, bH, bM).Size - FIntPoint(2, 2) * PersonalUIPluginBarWidgets::FramePx(100);
	S.DefaultInsideCss = FVector2D(Inside100);
	S.MinInsideCss = S.DefaultInsideCss;
	S.MaxInsideCss = S.DefaultInsideCss;
	// His bar's default place (8, 80) is near the top left.
	S.DefaultPlace = FVector2D(0.0, 0.08);
	return S;
}

namespace
{
	/** Reads his options and signature; true when what the bar is built from changed. */
	bool ReadSource()
	{
		using namespace PersonalUIPluginBarData;
		FHub& H = Hub();
		const FSource& S = Source();
		const bool bHorizontal = S.Horizontal && S.Horizontal();
		const bool bMinimized = S.Minimized && S.Minimized();
		const FString Signature = (S.Signature ? S.Signature() : FString()) + (bMinimized ? TEXT("min") : TEXT("full"));
		if (Signature == H.Signature && bHorizontal == H.bHorizontal && bMinimized == H.bMinimized && H.Generation > 0)
		{
			return false;
		}
		H.Signature = Signature;
		H.bHorizontal = bHorizontal;
		H.bMinimized = bMinimized;
		H.Entries = S.Entries ? S.Entries() : TArray<FString>();
		++H.Generation;
		return true;
	}

	void Sync(bool bForce)
	{
		using namespace PersonalUIPluginBarData;
		FHub& H = Hub();
		const FSource& S = Source();
		if (!(S.Visible && S.Visible()))
		{
			// His Show plugin bar off: the own bar is not shown either (and his stays collapsed by his own option).
			if (PersonalUIWindows::IsOpen(WindowId))
			{
				PersonalUIWindows::Close(WindowId, TEXT("Show plugin bar off"));
				Log(TEXT("hidden (Show plugin bar off)"));
			}
			return;
		}
		const bool bChanged = ReadSource();
		if (!bChanged && !bForce && PersonalUIWindows::IsOpen(WindowId))
		{
			return;
		}
		const bool bWasOpen = PersonalUIWindows::IsOpen(WindowId);
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		const FIntRect Old = bWasOpen ? Desk.Rect(WindowId) : FIntRect();
		// The same widget on a new size.
		const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(WindowId);
		const TSharedRef<SWidget> Content = W && W->GetContent() ? W->GetContent().ToSharedRef() : StaticCastSharedRef<SWidget>(SNew(SPersonalUIPluginBarWidget));
		PersonalUIWindows::Open(Spec(), Content);
		// A new size (minimized, an entry more or less, the orientation) keeps the top left corner where it was, as his bar does; a place
		// snapped to another window is left to the snap.
		const FPersonalUIWindowSaved* Saved = Desk.FindState(WindowId);
		const bool bAttached = Saved && (Saved->Attach[0] != EPersonalUIAttach::None || Saved->Attach[1] != EPersonalUIAttach::None);
		if (bWasOpen && !bAttached && Desk.Rect(WindowId).Size() != Old.Size() && Desk.Rect(WindowId).Min != Old.Min)
		{
			Desk.MoveTo(WindowId, Old.Min);
			PersonalUIWindows::Save();
		}
		Log(FString::Printf(TEXT("%s: %d entries, %s%s (%s)"), bWasOpen ? TEXT("built again") : TEXT("shown"), H.Entries.Num(),
			H.bHorizontal ? TEXT("horizontal") : TEXT("vertical"), H.bMinimized ? TEXT(", minimized") : TEXT(""), *PersonalUIWindows::Describe(WindowId)));
	}
}

void ToggleMinimized(const TCHAR* Why)
{
	const FSource& S = Source();
	const bool bNow = !(S.Minimized && S.Minimized());
	if (S.SetMinimized)
	{
		S.SetMinimized(bNow);
	}
	Log(FString::Printf(TEXT("%s (%s)"), bNow ? TEXT("minimized") : TEXT("shown whole"), Why));
	// Built again at once, not at the next read.
	PersonalUIPluginBarData::Hub().NextRead = 0.0;
	Sync(false);
}

void SyncForTests()
{
	PersonalUIPluginBarData::Hub().NextRead = 0.0;
	Sync(false);
}

void Tick(float DeltaTime)
{
	using namespace PersonalUIPluginBarData;
	FHub& H = Hub();
	if (!FPersonalNewInterface::IsActive())
	{
		if (H.bWasActive)
		{
			H.bWasActive = false;
			H.Signature.Reset();
			H.Generation = 0;
		}
		return;
	}
	H.bWasActive = true;
	if (!PersonalUIWindows::HasLayer())
	{
		return;
	}
	// His bar reads his state every half second; the own bar a few times a second (nothing is built unless it changed).
	const double Now = FPlatformTime::Seconds();
	if (Now < H.NextRead && PersonalUIWindows::IsOpen(WindowId))
	{
		return;
	}
	H.NextRead = Now + .2;
	Sync(false);
	PlaceFromHisOnce();
}

bool PlaceFromHisOnce()
{
	FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (!Desk.IsOpen(WindowId))
	{
		return false;
	}
	// The default layout (2026-12-16): a window of gvbz's layout starts at its default place, not at his window's.
	if (const FPersonalUIWindowSpec* LayoutSpec = Desk.FindSpec(WindowId); LayoutSpec && LayoutSpec->bDefaultFromEdges)
	{
		return true;
	}
	const FPersonalUIWindowSaved* Saved = Desk.FindState(WindowId);
	if (Saved && Saved->bHasPlace)
	{
		return false;
	}
	const FSource& S = Source();
	const float Scale = S.SlateScale ? S.SlateScale() : 0.f;
	if (!(Scale > KINDA_SMALL_NUMBER) || !S.HisPlace)
	{
		// Not laid out yet: the next tick tries again.
		return false;
	}
	const FVector2D His = S.HisPlace();
	const FIntPoint At(FMath::RoundToInt(His.X * Scale), FMath::RoundToInt(His.Y * Scale));
	Desk.MoveTo(WindowId, At);
	PersonalUIWindows::Save();
	Log(FString::Printf(TEXT("first place from his bar: %.0f,%.0f Slate units x %.3f = %d,%d px (%s)"), His.X, His.Y, Scale, At.X, At.Y, *PersonalUIWindows::Describe(WindowId)));
	return true;
}

int32 BuildsForTests()
{
	return PersonalUIPluginBarData::Hub().Builds;
}

void CountBuild()
{
	++PersonalUIPluginBarData::Hub().Builds;
}

void ResetForTests()
{
	using namespace PersonalUIPluginBarData;
	if (PersonalUIWindows::IsOpen(WindowId))
	{
		PersonalUIWindows::Close(WindowId, TEXT("test"));
	}
	const FSource* Test = Hub().TestSource;
	Hub() = FHub();
	Hub().TestSource = Test;
}

FString Describe()
{
	using namespace PersonalUIPluginBarData;
	const FHub& H = Hub();
	return FString::Printf(TEXT("%s; %d entries (%s); %s%s; %s"), IsShown() ? TEXT("shown") : TEXT("not shown"), H.Entries.Num(), *FString::Join(H.Entries, TEXT(", ")),
		H.bHorizontal ? TEXT("horizontal") : TEXT("vertical"), H.bMinimized ? TEXT(", minimized") : TEXT(""),
		PersonalUIWindows::IsOpen(WindowId) ? *PersonalUIWindows::Describe(WindowId) : TEXT("closed"));
}
}

bool PersonalPluginBarReplaced()
{
	if (FPersonalNewInterface::IsActive())
	{
		return true;
	}
	const PersonalUIPluginBar::FSource& S = PersonalUIPluginBar::Source();
	return S.ComingOn && S.ComingOn();
}
