#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIDesktopSpace.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUISplitWindow.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIConfirm.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SPanel.h"

namespace PersonalUIBackpack
{
namespace
{
	struct FActionState
	{
		FPersonalUIBackpackEnv GameEnv;
		TOptional<FPersonalUIBackpackEnv> TestEnv;
		FSelection Selection;
		FQueue Queue;
		/** The item pressed whose selection the press already made (its release changes nothing more). */
		int32 PressSelected = 0;
		bool bDragging = false;
		TArray<int32> DragItems;
		FVector2D DragAt = FVector2D::ZeroVector;
		FDropTarget Target;
		int32 TargetPlayer = 0;
		FString TargetName;
		bool bBusyCursor = false;
		/** Stage D5 1c: frames left to ask for the cursor again after the hourglass came or went, and how often it was asked. */
		int32 BusyQueriesPending = 0;
		int32 BusyQueriesAsked = 0;
		bool bAsking = false;
		int32 EscapeId = INDEX_NONE;
		// Stage D3 1b.
		/** The page target retail's drag is over (the drop outline). */
		FDropTarget RetailTarget;
		/** A series of several: when it started, and until when its last text and the hourglass stay. */
		double SeriesStart = 0.0;
		double HoldUntil = 0.0;
		FString HoldText;
		/** Automation build 3: another feature's progress text (SetOtherProgress). */
		TFunction<FString()> OtherProgress;
		// Stage D4.
		/** The side pack dragged from the packs column (DragItems holds it). */
		int32 DragPack = 0;
		/** Retail's drag is over the new interface: its item (the icon at the pointer). */
		int32 RetailShown = 0;
		// Stage D5.
		/** The drag carries part of its stack (the split box's quantity); 0: the whole stack. */
		int32 DragAmount = 0;
		// Stage G.
		/** The drag carries items that are not the character's (from the loot window): they go as retail's drag from there would. */
		bool bForeign = false;
		/** Server windows run 2: a drag out of a new window's list: its window decides what the release does. */
		TFunction<void(const FDropTarget& Where)> OutDrop;
		// Fix round B.
		/** The item whose click was a pending use's target: the fast second press on it (a double click) uses nothing. */
		int32 UseTargetClicked = 0;
		/** The own piece the pointer came onto last (NoteHover). */
		TFunction<bool(int32& OutItem)> HoverProbe;
	};

	FActionState& A()
	{
		static FActionState S;
		return S;
	}

	/** Tests and test commands: the pointer in place of Slate's cursor (defined with the floating pieces below). */
	TOptional<FVector2D>& PointerForTests();

	double NowSeconds()
	{
		const FPersonalUIBackpackEnv& E = Env();
		return E.Now ? E.Now() : FPlatformTime::Seconds();
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack %s"), *Text);
	}

	void RedrawPages()
	{
		for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
		{
			Page->Invalidate(EInvalidateWidgetReason::Paint);
		}
		// Stage D4: the pack windows draw the same outlines.
		PersonalUIPackWindows::RedrawAll();
	}

	/** A page or a pack window is open: the selection means something. */
	bool AnyItemsShown()
	{
		return Pages().Num() > 0 || PersonalUIPackWindows::Windows().Num() > 0;
	}

	void SaveProtection()
	{
		OpenPacks().Save(SavePath());
		RedrawPages();
	}

	/** Escape, before the window: a drag ends, then a series stops, then the selection is cleared. */
	void EnsureEscape()
	{
		FActionState& S = A();
		if (S.EscapeId != INDEX_NONE)
		{
			return;
		}
		FPersonalNewInterface::FEscapeWindow Escape;
		Escape.Group = FPersonalNewInterface::EEscapeGroup::SmallPopup;
		Escape.IsOpen = []
		{
			const FActionState& S = A();
			return S.bDragging || (S.Queue.IsRunning() && !S.Queue.IsStopping()) || PersonalUISplitWindow::IsOpen() || (!S.Selection.IsEmpty() && AnyItemsShown());
		};
		Escape.Close = []
		{
			FActionState& S = A();
			if (S.bDragging)
			{
				CancelDrag();
			}
			else if (S.Queue.IsRunning())
			{
				S.Queue.Stop();
				Log(TEXT("series stopped (Escape)"));
			}
			else if (PersonalUISplitWindow::IsOpen())
			{
				// Stage D5: the split window, after a drag and a series, before the selection.
				PersonalUISplitWindow::Close(TEXT("escape"));
			}
			else
			{
				ClearSelection(TEXT("Escape"));
			}
		};
		// Under the right-click menu (2000), over the windows.
		Escape.ZOrder = [] { return 1000; };
		S.EscapeId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape));
	}

	bool Ask(const FPersonalUIConfirmForm& Form, TFunction<void(const FString&)> OnAnswer)
	{
		const FPersonalUIBackpackEnv& E = Env();
		if (!E.Ask)
		{
			return false;
		}
		A().bAsking = true;
		const bool bShown = E.Ask(Form, [OnAnswer](const FString& Button)
		{
			A().bAsking = false;
			OnAnswer(Button);
		});
		if (!bShown)
		{
			A().bAsking = false;
		}
		return bShown;
	}

	bool StartQueue(const FDropPlan& Plan)
	{
		FActionState& S = A();
		// The queue's lines (each step sent, answered, skipped; the end) go to the log when the series ends.
		S.Queue.OnFinished = []
		{
			FActionState& St = A();
			for (const FString& Line : St.Queue.GetLog())
			{
				Log(TEXT("queue: ") + Line);
			}
			// A series of several keeps its last text (n of n) and the hourglass until MinProgressSeconds after its start.
			if (St.Queue.NumSteps() > 1)
			{
				St.HoldUntil = St.SeriesStart + MinProgressSeconds;
				const int32 Reached = FMath::Clamp(St.Queue.NumDone() + St.Queue.NumSkipped(), 1, St.Queue.NumSteps());
				St.HoldText = PersonalUIBackpack::ProgressText(St.Queue.GetSeries(), Reached, St.Queue.NumSteps());
			}
		};
		S.SeriesStart = NowSeconds();
		S.HoldUntil = 0.0;
		if (!S.Queue.Start(Plan.Series, Plan.Steps, Env().Sink, NowSeconds(), Plan.bStopOnRefusal))
		{
			return false;
		}
		Log(FString::Printf(TEXT("series: %s, %d items"), SeriesVerb(Plan.Series), Plan.Steps.Num()));
		return true;
	}

	bool CanAct()
	{
		const FActionState& S = A();
		return !S.Queue.IsRunning() && !S.bAsking && Current().bValid;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The game or a test

void SetEnv(const FPersonalUIBackpackEnv& InEnv)
{
	A().GameEnv = InEnv;
}

void SetEnvForTests(const FPersonalUIBackpackEnv* InEnv)
{
	FActionState& S = A();
	S.TestEnv = InEnv ? TOptional<FPersonalUIBackpackEnv>(*InEnv) : TOptional<FPersonalUIBackpackEnv>();
	ResetActions();
}

const FPersonalUIBackpackEnv& Env()
{
	const FActionState& S = A();
	return S.TestEnv.IsSet() ? S.TestEnv.GetValue() : S.GameEnv;
}

void ResetActions()
{
	FActionState& S = A();
	if (S.Queue.IsRunning())
	{
		S.Queue.Stop();
	}
	S.Queue = FQueue();
	S.Selection.Clear();
	S.PressSelected = 0;
	S.bDragging = false;
	S.DragItems.Reset();
	S.Target = FDropTarget();
	S.TargetPlayer = 0;
	S.TargetName.Reset();
	S.bAsking = false;
	S.RetailTarget = FDropTarget();
	S.HoldUntil = 0.0;
	S.HoldText.Reset();
	S.DragPack = 0;
	S.bForeign = false;
	S.OutDrop = nullptr;
	S.UseTargetClicked = 0;
	S.HoverProbe = nullptr;
	S.RetailShown = 0;
	if (S.bBusyCursor && Env().SetBusyCursor)
	{
		Env().SetBusyCursor(false);
	}
	S.bBusyCursor = false;
	S.BusyQueriesPending = 0;
}

void TickActions()
{
	FActionState& S = A();
	EnsureEscape();
	S.Queue.Tick(NowSeconds());
	// The hourglass everywhere on screen while a series of more than one item runs (at least MinProgressSeconds), or one item
	// waits long for its answer.
	const bool bBusy = IsBusyCursorShown();
	if (bBusy != S.bBusyCursor)
	{
		S.bBusyCursor = bBusy;
		if (Env().SetBusyCursor)
		{
			Env().SetBusyCursor(bBusy);
		}
		// Stage D5 1c: Slate asks for the cursor only when the pointer moves, so with the pointer still the hourglass came (or went)
		// only at the next move. Ask now and at the next frame (the hit-test grid Slate queries is the frame painted last).
		S.BusyQueriesPending = 2;
	}
	if (S.BusyQueriesPending > 0)
	{
		--S.BusyQueriesPending;
		++S.BusyQueriesAsked;
		if (Env().RequestCursorQuery)
		{
			Env().RequestCursorQuery();
		}
	}
	if (S.bDragging && FSlateApplication::IsInitialized() && !S.TestEnv.IsSet())
	{
		DragTo(FSlateApplication::Get().GetCursorPos());
	}
	// Retail's drag over a page: the drop outline where the page would take it.
	if (FSlateApplication::IsInitialized() && !S.TestEnv.IsSet())
	{
		RetailDragTo(PointerForTests().IsSet() ? PointerForTests().GetValue() : FSlateApplication::Get().GetCursorPos());
	}
	// Fix round B: with a use pending, the cursor over an own item shows whether it fits. This tick runs after his hover pass of
	// the frame (the controller's tick), which sets the plain target cursor over the new windows.
	if (S.HoverProbe && Env().UseCursor && IsUsePending())
	{
		int32 Item = 0;
		if (S.HoverProbe(Item))
		{
			Env().UseCursor(Item, Item == 0);
		}
		else
		{
			S.HoverProbe = nullptr;
		}
	}
}

void OnPagesChanged()
{
	if (!AnyItemsShown())
	{
		CancelDrag();
		A().Selection.Clear();
	}
}

void OnSnapshotChanged()
{
	FActionState& S = A();
	if (S.Selection.Retain(AllIds(Current())))
	{
		RedrawPages();
	}
	// Stage G: a foreign drag's items are not in the snapshot (the loot window ends it when they go).
	if (!S.bForeign)
	{
		S.DragItems.RemoveAll([](int32 Guid) { return !FindItem(Current(), Guid).IsValid(); });
	}
	if (S.bDragging && S.DragItems.Num() == 0)
	{
		CancelDrag();
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Selection

FSelection& Selection()
{
	return A().Selection;
}

TArray<int32> CurrentListOrder()
{
	// Stage D4: the list the click is in (a pack window's slots), else the page's open blocks.
	if (const TArray<int32>* List = ClickList())
	{
		return *List;
	}
	return ListOrder(Current(), OpenPacks().Blocks(Current()));
}

bool IsUsePending()
{
	const FPersonalUIBackpackEnv& E = Env();
	return E.PendingUse && E.PendingUse(0, EUseAsk::Pending);
}

namespace
{
	/** Fix round B: the one check of the item functions below. True when a use was pending: the event was that use's. */
	bool PendingUseTakes(int32 Guid, EUseAsk Ask)
	{
		const FPersonalUIBackpackEnv& E = Env();
		return E.PendingUse && E.PendingUse(Guid, Ask);
	}
}

bool TakeUseOnCharacter()
{
	if (!PendingUseTakes(0, EUseAsk::CompleteOnCharacter))
	{
		return false;
	}
	A().UseTargetClicked = 0;
	Log(TEXT("use on a target: the character (a click on the model where nothing is picked)"));
	return true;
}

void NoteHover(TFunction<bool(int32& OutItem)> Probe)
{
	A().HoverProbe = MoveTemp(Probe);
}

void ItemPressed(int32 Guid, bool bCtrl, bool bShift)
{
	FActionState& S = A();
	S.PressSelected = 0;
	// Fix round B: a full press (not the fast second one, which arrives as a double click) ends the double-click guard.
	S.UseTargetClicked = 0;
	if (!CanAct() || Guid == 0)
	{
		return;
	}
	// Fix round B: while a use is pending the press selects nothing; the release is the target.
	if (PendingUseTakes(Guid, EUseAsk::Pending))
	{
		return;
	}
	// An item not selected is selected at once (a plain press), so a drag that follows carries it.
	if (!bCtrl && !bShift && !S.Selection.IsSelected(Guid))
	{
		S.Selection.Click(Guid, false, false, CurrentListOrder());
		S.PressSelected = Guid;
		if (Env().SelectObject)
		{
			Env().SelectObject(Guid);
		}
		RedrawPages();
	}
}

void ItemClicked(int32 Guid, bool bCtrl, bool bShift)
{
	FActionState& S = A();
	if (!CanAct() || Guid == 0)
	{
		return;
	}
	// Fix round B: the click is the pending use's target, never a selection. It arms no double click (ItemDoubleClicked).
	if (PendingUseTakes(Guid, EUseAsk::Complete))
	{
		S.PressSelected = 0;
		S.UseTargetClicked = Guid;
		Log(FString::Printf(TEXT("use on a target: 0x%08X (a click)"), uint32(Guid)));
		return;
	}
	// Stage D5 1b: a click on the split window's own stack (no drag) is a click outside the window: it closes.
	if (PersonalUISplitWindow::Stack() == Guid)
	{
		PersonalUISplitWindow::Close(TEXT("a click outside it"));
	}
	if (S.PressSelected == Guid)
	{
		S.PressSelected = 0;
		return;
	}
	S.Selection.Click(Guid, bCtrl, bShift, CurrentListOrder());
	if (!bCtrl && !bShift && Env().SelectObject)
	{
		Env().SelectObject(Guid);
	}
	// Stage D5 1b: Ctrl and click may have taken the client's selected object out of the selection.
	SyncClientSelection();
	RedrawPages();
}

void ItemDoubleClicked(int32 Guid)
{
	if (!CanAct() || Guid == 0)
	{
		return;
	}
	// Fix round B: the fast second press after the click that was a use's target uses nothing (whether that use went out or stays pending).
	FActionState& S = A();
	if (S.UseTargetClicked == Guid)
	{
		S.UseTargetClicked = 0;
		Log(FString::Printf(TEXT("use on a target: the second press on 0x%08X uses nothing"), uint32(Guid)));
		return;
	}
	S.UseTargetClicked = 0;
	// A second press that comes as a double click with a use pending (its first press came before the use): the target, as a click.
	if (PendingUseTakes(Guid, EUseAsk::Complete))
	{
		Log(FString::Printf(TEXT("use on a target: 0x%08X (a second press)"), uint32(Guid)));
		return;
	}
	Log(FString::Printf(TEXT("use 0x%08X (double click)"), uint32(Guid)));
	if (Env().Use)
	{
		Env().Use(Guid);
	}
}

void EmptyClicked()
{
	ClearSelection(TEXT("a click on an empty slot"));
}

void ClearSelection(const TCHAR* Why)
{
	FActionState& S = A();
	const bool bHad = !S.Selection.IsEmpty();
	S.Selection.Clear();
	SyncClientSelection();
	if (bHad)
	{
		RedrawPages();
		Log(FString::Printf(TEXT("selection cleared (%s)"), Why));
	}
}

void SyncClientSelection()
{
	const FPersonalUIBackpackEnv& E = Env();
	if (!E.SelectedObject || !E.SelectObject)
	{
		return;
	}
	const int32 Selected = E.SelectedObject();
	const FActionState& S = A();
	// Only the character's own things (an item, a worn item, a pack): a creature selected in the world stays selected.
	if (Selected == 0 || S.Selection.IsSelected(Selected) || !AllIds(Current()).Contains(Selected))
	{
		return;
	}
	const int32 Next = S.Selection.IsEmpty() ? 0 : S.Selection.Get().Last();
	E.SelectObject(Next);
	Log(Next ? FString::Printf(TEXT("the client's selected object follows the selection: 0x%08X"), uint32(Next)) : FString(TEXT("the client's selected object cleared (nothing selected)")));
}

bool SelectCarried(int32 Guid, const TCHAR* Why)
{
	FActionState& S = A();
	if (Guid == 0 || !FindItem(Current(), Guid).IsValid())
	{
		return false;
	}
	S.Selection.Set(MakeArrayView(&Guid, 1));
	RedrawPages();
	Log(FString::Printf(TEXT("0x%08X selected from %s"), uint32(Guid), Why));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The right-click menu

TArray<FMenuRowSpec> RightClicked(int32 Guid)
{
	FActionState& S = A();
	if (!CanAct() || Guid == 0)
	{
		return {};
	}
	// Fix round B (gvbz, 2026-12-03): a right click cancels a pending use, then does what a right click does.
	S.UseTargetClicked = 0;
	if (PendingUseTakes(Guid, EUseAsk::Cancel))
	{
		Log(FString::Printf(TEXT("use on a target: canceled by a right click on 0x%08X"), uint32(Guid)));
	}
	// An item not selected is selected alone first; a selected one keeps the selection.
	if (!S.Selection.IsSelected(Guid))
	{
		S.Selection.Click(Guid, false, false, CurrentListOrder());
		if (Env().SelectObject)
		{
			Env().SelectObject(Guid);
		}
		RedrawPages();
	}
	return MenuRows(Current(), OpenPacks(), S.Selection.Get(), Guid, IsBusy());
}

void PickRow(EMenuRow Row, int32 Pack)
{
	FActionState& S = A();
	if (!CanAct())
	{
		return;
	}
	const TArray<int32> Items = InInventoryOrder(Current(), S.Selection.Get());
	if (Items.Num() == 0)
	{
		return;
	}
	switch (Row)
	{
	case EMenuRow::Examine:
		if (Items.Num() == 1 && Env().Examine)
		{
			Env().Examine(Items[0]);
		}
		break;
	case EMenuRow::SelectAll:
	{
		// After-merge build 4b (gvbz, 2026-12-02): Select All picks many items in one click, so it leaves protected items unselected; a
		// protected item is selected only by a click on it (the items already selected by hand stay). Since the Hide UI fixes
		// (2026-12-08) the menu of a protected item has no Select All row (MenuRows).
		TArray<int32> All;
		for (const int32 Guid : SameKind(Current(), Items[0]))
		{
			if (Items.Contains(Guid) || !IsProtected(Current(), OpenPacks(), Guid))
			{
				All.Add(Guid);
			}
		}
		S.Selection.Set(All);
		Log(FString::Printf(TEXT("select all: %d items"), S.Selection.Num()));
		RedrawPages();
		break;
	}
	case EMenuRow::SplitStack:
		// Stage D5 1b: the split window, just under the item's slot where the menu was opened.
		if (Items.Num() == 1)
		{
			PersonalUISplitWindow::Open(Items[0]);
		}
		break;
	case EMenuRow::MoveToPack:
		RunPlan(PlanMoveToPack(Current(), Items, Pack, Env().Facts));
		break;
	case EMenuRow::SortPack:
		// Sort Pack acts from its list's rows (SortPack with a type).
		break;
	case EMenuRow::Protect:
	case EMenuRow::Unprotect:
	{
		int32 Changed = 0;
		for (int32 Guid : Items)
		{
			if (!FindItem(Current(), Guid).IsWorn())
			{
				Changed += OpenPacks().SetItemProtected(Guid, Row == EMenuRow::Protect) ? 1 : 0;
			}
		}
		Log(FString::Printf(TEXT("%s: %d items"), Row == EMenuRow::Protect ? TEXT("protect") : TEXT("unprotect"), Changed));
		SaveProtection();
		break;
	}
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Dragging

bool BeginDrag(int32 Guid, FVector2D Absolute)
{
	FActionState& S = A();
	if (!CanAct() || Guid == 0 || !FindItem(Current(), Guid).IsValid())
	{
		return false;
	}
	// Fix round B: no drag starts while a use is pending (the slot keeps the press, so its release is the click).
	if (PendingUseTakes(Guid, EUseAsk::Pending))
	{
		return false;
	}
	// A drag on a selected item moves the selection; on another item, that item (selected alone, or added with Ctrl).
	if (!S.Selection.IsSelected(Guid))
	{
		const bool bCtrl = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetModifierKeys().IsControlDown();
		S.Selection.Click(Guid, bCtrl, false, CurrentListOrder());
	}
	S.PressSelected = 0;
	S.DragItems = InInventoryOrder(Current(), S.Selection.Get());
	if (S.DragItems.Num() == 0)
	{
		return false;
	}
	// Stage D5: the stack of the open split box, dragged alone, carries the box's quantity.
	S.DragAmount = S.DragItems.Num() == 1 ? PersonalUISplitWindow::AmountFor(S.DragItems[0]) : 0;
	S.bDragging = true;
	S.DragPack = 0;
	S.DragAt = Absolute;
	S.Target = FDropTarget();
	// No tooltip while an item is dragged.
	for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
	{
		Page->CloseTip();
	}
	PersonalUIPackWindows::CloseTips();
	Log(FString::Printf(TEXT("drag: %d items, first 0x%08X"), S.DragItems.Num(), uint32(S.DragItems[0])));
	DragTo(Absolute);
	RedrawPages();
	return true;
}

bool BeginPackDrag(int32 Pack, FVector2D Absolute)
{
	FActionState& S = A();
	const FPersonalUIBackpackPack* P = Current().FindPack(Pack);
	if (!CanAct() || !P || P->bMain)
	{
		return false;
	}
	S.PressSelected = 0;
	S.bDragging = true;
	S.DragPack = Pack;
	S.DragItems = {Pack};
	S.DragAt = Absolute;
	S.Target = FDropTarget();
	for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
	{
		Page->CloseTip();
	}
	PersonalUIPackWindows::CloseTips();
	Log(FString::Printf(TEXT("drag: pack '%s' (%d items)"), *P->Name, P->Items.Num()));
	DragTo(Absolute);
	RedrawPages();
	return true;
}

int32 DraggedPack()
{
	return A().bDragging ? A().DragPack : 0;
}

bool BeginForeignDrag(TConstArrayView<int32> Items, FVector2D Absolute)
{
	FActionState& S = A();
	if (!CanAct() || Items.Num() == 0 || S.bDragging)
	{
		return false;
	}
	S.PressSelected = 0;
	S.DragItems = TArray<int32>(Items);
	S.DragAmount = 0;
	S.DragPack = 0;
	S.bForeign = true;
	S.bDragging = true;
	S.DragAt = Absolute;
	S.Target = FDropTarget();
	for (const TSharedRef<SPersonalUIBackpackPage>& Page : Pages())
	{
		Page->CloseTip();
	}
	PersonalUIPackWindows::CloseTips();
	Log(FString::Printf(TEXT("drag from the loot window: %d items, first 0x%08X"), S.DragItems.Num(), uint32(S.DragItems[0])));
	DragTo(Absolute);
	RedrawPages();
	return true;
}

bool IsForeignDrag()
{
	return A().bDragging && A().bForeign;
}

bool BeginOutDrag(TConstArrayView<int32> Items, FVector2D Absolute, TFunction<void(const FDropTarget& Where)> OnDrop)
{
	if (!BeginForeignDrag(Items, Absolute))
	{
		return false;
	}
	A().OutDrop = MoveTemp(OnDrop);
	return true;
}

FDropPlan PlanForeignDrop(TConstArrayView<int32> Items, const FDropTarget& Target)
{
	// Each item as retail's own drag from the loot window would go to that page piece (PlanFromRetail), one after another; back
	// onto the loot window (its own container) nothing.
	FDropPlan Plan;
	if (Target.bOwnWindow)
	{
		return Plan;
	}
	int32 Offset = 0;
	for (const int32 Guid : Items)
	{
		FDropTarget At = Target;
		// Into a slot: the next one after the item before it.
		if (At.Kind == EDropKind::PackSlot)
		{
			At.Slot = Target.Slot + Offset;
		}
		FDropPlan One = PlanFromRetail(Current(), Guid, 0, At, Env().Facts);
		if (One.Steps.Num())
		{
			// The pack grows by one with each move before it: the next item's place is one further (the plan sees the pack as it is now).
			if (Target.Kind == EDropKind::PackSlot && One.Steps.Num() == 1 && One.Steps[0].Kind == EStepKind::Move && Plan.Steps.Num())
			{
				One.Steps[0].Placement = Plan.Steps.Last().Placement + 1;
			}
			Plan.Steps.Append(One.Steps);
			++Offset;
		}
	}
	return Plan;
}

void DragTo(FVector2D Absolute)
{
	FActionState& S = A();
	if (!S.bDragging)
	{
		return;
	}
	S.DragAt = Absolute;
	const FDropTarget Under = TargetAt(Absolute);
	// The outline only on a page's piece where the drop would do something. 2026-11-28: the target bar's bag shows retail's drag-over
	// picture for any item dragged over it, as retail's toolbar bag does (gmToolbarUI::HandleInventoryButtonDragOver), not for a pack.
	// Stage G: a new window that takes drops (the loot window) draws the outline too.
	const FDropTarget Shown = (Under.bToolbar && S.DragPack == 0) || ((Under.IsOnPage() || Under.bOwnWindow) && WouldTake(Under)) ? Under : FDropTarget();
	if (!(Shown == S.Target))
	{
		S.Target = Shown;
		RedrawPages();
	}
}

void DropAt(FVector2D Absolute)
{
	FActionState& S = A();
	if (!S.bDragging)
	{
		return;
	}
	const TArray<int32> Items = S.DragItems;
	const int32 DragPack = S.DragPack;
	const int32 DragAmount = S.DragAmount;
	const bool bForeign = S.bForeign;
	const TFunction<void(const FDropTarget&)> OutDrop = MoveTemp(S.OutDrop);
	const FDropTarget Where = TargetAt(Absolute);
	CancelDrag();
	// Server windows run 2: out of a new window's list: the window decides.
	if (OutDrop)
	{
		Log(FString::Printf(TEXT("drop out of a window's list: %d items"), Items.Num()));
		OutDrop(Where);
		return;
	}
	// Stage G: items from the loot window (not the character's): into the pack slot, pack or place let go on, by own steps.
	if (bForeign)
	{
		const FDropPlan Plan = PlanForeignDrop(Items, Where);
		Log(FString::Printf(TEXT("drop from the loot window: %d items: %d steps"), Items.Num(), Plan.Steps.Num()));
		RunPlan(Plan);
		return;
	}
	// Stage D5 1b: one item (or a pack of the column) on a plugin window's slot (the Action Deck), as retail's drag: retail asks
	// the deck first (ACEUIGameplayBinder.cpp TryFinishInventoryDrag).
	if (Items.Num() == 1 && Env().DropOnPluginSlot && Env().DropOnPluginSlot(Absolute, Items[0]))
	{
		Log(FString::Printf(TEXT("drop: 0x%08X on the Shortcut Menu"), uint32(Items[0])));
		if (DragAmount > 0)
		{
			PersonalUISplitWindow::Close(TEXT("drag"));
		}
		return;
	}
	// 2026-11-28: one item on the target bar's bag: retail's drop on its toolbar bag (into the main pack at its first place). Several
	// go on by the Backpack's own rules for the main backpack's place.
	if (DragPack == 0 && Where.bToolbar && Items.Num() == 1)
	{
		const PersonalUIBackpack::FItemPlace Place = FindItem(Current(), Items[0]);
		const int32 Amount = DragAmount > 0 ? DragAmount : Place.IsValid() ? FMath::Max(1, Place.Item->Count) : 1;
		Log(FString::Printf(TEXT("drop: 0x%08X (%d) on the target bar's bag"), uint32(Items[0]), Amount));
		if (DragAmount > 0)
		{
			PersonalUISplitWindow::Close(TEXT("drag"));
		}
		if (PersonalUITargetToolbar::Env().PutInMainPack)
		{
			PersonalUITargetToolbar::Env().PutInMainPack(Items[0], Amount);
		}
		return;
	}
	if (DragPack != 0)
	{
		// Stage D4: a pack from the column: its contents (or the empty pack itself), no question.
		const FPackDropPlan PackPlan = PlanPackDrop(Current(), OpenPacks(), DragPack, Where, Env().Facts);
		static const TCHAR* PackKinds[] = {TEXT("nothing"), TEXT("its contents"), TEXT("the empty pack"), TEXT("nothing (the container takes no pack)"), TEXT("its place in the column"),
			TEXT("the pack itself onto the ground")};
		Log(FString::Printf(TEXT("drop: pack 0x%08X: %s, %d steps"), uint32(DragPack), PackKinds[uint8(PackPlan.Kind)], PackPlan.Plan.Steps.Num()));
		// Second changes: onto the ground: a pack that holds anything (or whose contents are not known) asks first; No leaves it.
		if (PackPlan.Kind == EPackDrop::Ground && PackPlan.bAsk)
		{
			const FPersonalUIBackpackPack* P = Current().FindPack(DragPack);
			const FDropPlan Plan = PackPlan.Plan;
			Ask(PackDropForm(P ? P->Name : FString()), [Plan, DragPack](const FString& Button)
			{
				Log(FString::Printf(TEXT("drop: pack 0x%08X onto the ground: the question answered %s"), uint32(DragPack), *Button));
				if (Button == TEXT("Yes"))
				{
					StartQueue(Plan);
				}
			});
			return;
		}
		if (PackPlan.Kind == EPackDrop::NoRoomForPack && Env().Sink.Chat)
		{
			// Retail's line (ACEUIGameplayBinder_Stacks.cpp MoveInventoryAmount).
			Env().Sink.Chat(TEXT("That container cannot accept this pack."));
		}
		RunPlan(PackPlan.Plan);
		return;
	}
	const FDropPlan Plan = PlanDrop(Current(), Items, Where, Env().Facts, DragAmount);
	if (DragAmount > 0)
	{
		// Stage D5: that many went (or nothing did); the split box closes.
		Log(FString::Printf(TEXT("drop: %d of the stack (the split window)"), DragAmount));
		PersonalUISplitWindow::Close(TEXT("drag"));
	}
	static const TCHAR* Kinds[] = {TEXT("nothing"), TEXT("a pack slot"), TEXT("a pack"), TEXT("equipment"), TEXT("the ground"), TEXT("a creature"),
		TEXT("another object"), TEXT("a retail window")};
	Log(FString::Printf(TEXT("drop: %d items on %s: %d steps"), Items.Num(), Kinds[uint8(Where.Kind)], Plan.Steps.Num()));
	// Dragging on the model (2026-12-03): a mana stone or an item used on a target, used on the character; else an item the model
	// cannot take.
	if (Plan.UseOnCharacter != 0)
	{
		Log(FString::Printf(TEXT("drop on the model: 0x%08X used on the character"), uint32(Plan.UseOnCharacter)));
		if (Env().UseOnCharacter)
		{
			Env().UseOnCharacter(Plan.UseOnCharacter);
		}
	}
	if (Plan.bCannotEquip)
	{
		Log(FString::Printf(TEXT("drop on the model: notice '%s'"), CannotEquipText()));
		if (Env().Notice)
		{
			Env().Notice(CannotEquipText());
		}
	}
	RunPlan(Plan);
}

void CancelDrag()
{
	FActionState& S = A();
	if (S.bDragging)
	{
		S.bDragging = false;
		S.DragItems.Reset();
		S.DragPack = 0;
		S.DragAmount = 0;
		S.bForeign = false;
		S.OutDrop = nullptr;
		S.Target = FDropTarget();
		RedrawPages();
	}
}

bool IsDragging()
{
	return A().bDragging;
}

int32 DragLead()
{
	const FActionState& S = A();
	return S.bDragging && S.DragItems.Num() ? S.DragItems[0] : 0;
}

int32 DragCount()
{
	return A().bDragging ? A().DragItems.Num() : 0;
}

int32 DragAmount()
{
	return A().bDragging ? A().DragAmount : 0;
}

FVector2D DragPoint()
{
	return A().DragAt;
}

FDropTarget DragTarget()
{
	// The page's drag, else retail's drag over the page.
	return A().bDragging ? A().Target : A().RetailTarget;
}

bool ToolbarPackTarget(FVector2D Absolute, FDropTarget& Out)
{
	if (!PersonalUITargetToolbar::IsOverPack(Absolute))
	{
		return false;
	}
	// The main backpack's place, as the target bar's bag.
	Out = FDropTarget();
	Out.Kind = EDropKind::Pack;
	Out.Slot = 0;
	Out.bToolbar = true;
	Out.Point = Absolute;
	for (const FPersonalUIBackpackPack& Pack : Current().Packs)
	{
		if (Pack.bMain)
		{
			Out.Pack = Pack.Guid;
		}
	}
	return Out.Pack != 0;
}

bool NewWindowTargetAt(FVector2D Absolute, FDropTarget& Out, bool bBlockGround)
{
	Out = FDropTarget();
	// Front to back as the desk draws its windows: a pack window, a window holding a page, or another window that covers both.
	const FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	const TArray<TSharedRef<SPersonalUIBackpackPage>> Live = Pages();
	TSet<const SPersonalUIBackpackPage*> Placed;
	const TArray<FString>& Order = Desk.Order();
	for (int32 I = Order.Num() - 1; I >= 0; --I)
	{
		const FString& Id = Order[I];
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(Id);
		if (!Frame)
		{
			continue;
		}
		const FGeometry& G = Frame->GetTickSpaceGeometry();
		// Stage G: a window that takes drops (the loot window): its own target there (on its frame or a part that takes nothing: none).
		if (PersonalUIServerWindows::HasDropTarget(Id))
		{
			if (PersonalUIServerWindows::DropTargetAt(Id, Absolute, Out))
			{
				return true;
			}
			continue;
		}
		if (const int32 Pack = PersonalUIPackWindows::PackOf(Id))
		{
			const TSharedPtr<SPersonalUIPackWindow> Window = PersonalUIPackWindows::Find(Pack);
			if (Window && Window->TargetAt(Absolute, Out, bBlockGround))
			{
				return true;
			}
			continue;
		}
		// The page this window holds (its place inside the window).
		const FSlateRect Box = G.GetLayoutBoundingRect();
		const TSharedRef<SPersonalUIBackpackPage>* Page = Live.FindByPredicate([&Box](const TSharedRef<SPersonalUIBackpackPage>& Each)
		{
			const FVector2D Center = FVector2D(Each->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
			return Box.ContainsPoint(Center);
		});
		if (Page)
		{
			Placed.Add(&Page->Get());
			if ((*Page)->TargetAt(Absolute, Out, bBlockGround))
			{
				return true;
			}
		}
		// Another window over the point (its chrome showing): nothing behind it takes the drop.
		if (!Page && G.IsUnderLocation(Absolute) && Desk.IsChromeShown(Id))
		{
			return true;
		}
	}
	// Pages that are in no window of the desk (tests).
	for (const TSharedRef<SPersonalUIBackpackPage>& Page : Live)
	{
		if (!Placed.Contains(&Page.Get()) && Page->TargetAt(Absolute, Out, bBlockGround))
		{
			return true;
		}
	}
	return false;
}

FDropTarget TargetAt(FVector2D Absolute)
{
	const FPersonalUIBackpackEnv& E = Env();
	// The new windows (and plugin windows) are drawn over retail's canvas (it is in the player's layer, under the viewport's own
	// widgets): a page, a pack window or another window first, then a retail window, then the world. Retail's own hit test does
	// not see them.
	{
		FDropTarget Out;
		if (NewWindowTargetAt(Absolute, Out, false))
		{
			return Out;
		}
	}
	// 2026-11-28: the target bar's bag, under the windows and over the retail interface.
	{
		FDropTarget Out;
		if (ToolbarPackTarget(Absolute, Out))
		{
			return Out;
		}
	}
	if (E.IsOverOtherWindow && E.IsOverOtherWindow(Absolute))
	{
		return FDropTarget();
	}
	if (E.RetailAt)
	{
		FDropTarget Retail = E.RetailAt(Absolute);
		if (Retail.Kind == EDropKind::Retail)
		{
			Retail.Point = Absolute;
			return Retail;
		}
	}
	if (E.IsOverRetailWindow && E.IsOverRetailWindow(Absolute))
	{
		return FDropTarget();
	}
	FDropTarget World = E.PickWorld ? E.PickWorld(Absolute) : FDropTarget();
	World.Point = Absolute;
	return World;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Retail's drags

namespace
{
	/** The page piece under a point for retail's drag (a block's ground is its pack); false when no page is there. */
	bool PageTargetForRetail(FVector2D Absolute, FDropTarget& Out)
	{
		// The page and the pack windows are drawn over any retail window under them.
		return NewWindowTargetAt(Absolute, Out, true);
	}

	/** What the page does with retail's drag on a target: true when the drop does something there. */
	bool RetailWouldTake(const FPersonalUIBackpackRetailDrag& Drag, const FDropTarget& Target)
	{
		if (!Target.IsOnPage() || Drag.bOtherList)
		{
			return false;
		}
		// Out of the sell list or off the shortcut bar: anywhere on the page.
		if (Drag.bFromSellList || Drag.ShortcutSlot != INDEX_NONE)
		{
			return true;
		}
		return PlanFromRetail(Current(), Drag.Item, Drag.Amount, Target, Env().Facts).Steps.Num() > 0;
	}
}

void RetailDragTo(FVector2D Absolute)
{
	FActionState& S = A();
	const FPersonalUIBackpackEnv& E = Env();
	FPersonalUIBackpackRetailDrag Drag;
	FDropTarget Shown;
	int32 Ghost = 0;
	if (!S.bDragging && E.GetRetailDrag && E.GetRetailDrag(Drag) && Drag.Item != 0)
	{
		FDropTarget Under;
		const bool bOnPage = PageTargetForRetail(Absolute, Under);
		if (bOnPage && RetailWouldTake(Drag, Under))
		{
			Shown = Under;
		}
		// 2026-11-28: the target bar's bag takes it as retail's toolbar bag did (not from the sell list or a shortcut).
		FDropTarget Bag;
		if (!bOnPage && !Drag.bOtherList && !Drag.bFromSellList && Drag.ShortcutSlot == INDEX_NONE && ToolbarPackTarget(Absolute, Bag))
		{
			Shown = Bag;
		}
		// Stage D4: retail's own icon is hidden under the new windows; the dragged item is drawn at the pointer there.
		if (bOnPage || (E.IsOverNewWindow && E.IsOverNewWindow(Absolute)))
		{
			Ghost = Drag.Item;
		}
	}
	S.RetailShown = Ghost;
	if (!(Shown == S.RetailTarget))
	{
		S.RetailTarget = Shown;
		RedrawPages();
	}
}

FDropTarget RetailDragTarget()
{
	return A().RetailTarget;
}

int32 RetailDragShown()
{
	return A().bDragging ? 0 : A().RetailShown;
}

bool HandleRetailRelease(FVector2D Absolute)
{
	FActionState& S = A();
	const FPersonalUIBackpackEnv& E = Env();
	FPersonalUIBackpackRetailDrag Drag;
	if (!E.GetRetailDrag || !E.GetRetailDrag(Drag) || Drag.Item == 0)
	{
		return false;
	}
	// Over a page or another new window (drawn over any retail window there) the release is the new interface's; elsewhere
	// retail's own.
	FDropTarget Target;
	const bool bOnPage = PageTargetForRetail(Absolute, Target);
	// 2026-11-28: on the target bar's bag: retail's drop on its toolbar bag (into the main pack), as its own drag ended there.
	FDropTarget Bag;
	if (!bOnPage && ToolbarPackTarget(Absolute, Bag))
	{
		if (E.CancelRetailDrag)
		{
			E.CancelRetailDrag();
		}
		S.RetailTarget = FDropTarget();
		S.RetailShown = 0;
		RedrawPages();
		const bool bTakes = !Drag.bOtherList && !Drag.bFromSellList && Drag.ShortcutSlot == INDEX_NONE;
		Log(FString::Printf(TEXT("retail drag of 0x%08X let go on the target bar's bag: %s"), uint32(Drag.Item), bTakes ? TEXT("into the main pack") : TEXT("nothing")));
		if (bTakes && PersonalUITargetToolbar::Env().PutInMainPack)
		{
			PersonalUITargetToolbar::Env().PutInMainPack(Drag.Item, FMath::Max(1, Drag.Amount));
		}
		return true;
	}
	if (!bOnPage && !(E.IsOverNewWindow && E.IsOverNewWindow(Absolute)))
	{
		return false;
	}
	// The release is the new interface's: retail's drag ends with nothing done by retail, never a drop on the ground.
	if (E.CancelRetailDrag)
	{
		E.CancelRetailDrag();
	}
	S.RetailTarget = FDropTarget();
	S.RetailShown = 0;
	RedrawPages();
	if (!bOnPage || !RetailWouldTake(Drag, Target) || !CanAct())
	{
		Log(FString::Printf(TEXT("retail drag of 0x%08X let go over the new interface: nothing"), uint32(Drag.Item)));
		return true;
	}
	if (Drag.bFromSellList)
	{
		Log(FString::Printf(TEXT("retail drag: 0x%08X out of the sell list"), uint32(Drag.Item)));
		if (E.RemoveFromSellList)
		{
			E.RemoveFromSellList(Drag.Item);
		}
		return true;
	}
	if (Drag.ShortcutSlot != INDEX_NONE)
	{
		Log(FString::Printf(TEXT("retail drag: shortcut %d removed"), Drag.ShortcutSlot + 1));
		if (E.RemoveShortcut)
		{
			E.RemoveShortcut(Drag.ShortcutSlot);
		}
		return true;
	}
	const FDropPlan Plan = PlanFromRetail(Current(), Drag.Item, Drag.Amount, Target, E.Facts);
	Log(FString::Printf(TEXT("retail drag: 0x%08X onto the page: %d steps"), uint32(Drag.Item), Plan.Steps.Num()));
	RunPlan(Plan);
	return true;
}

bool WouldTake(const FDropTarget& Target)
{
	const FActionState& S = A();
	if (S.bDragging && S.DragPack != 0)
	{
		return PlanPackDrop(Current(), OpenPacks(), S.DragPack, Target, Env().Facts).Kind != EPackDrop::None;
	}
	if (S.bDragging && S.bForeign)
	{
		// Server windows run 2: a drag out of a window's list moves nothing by itself (no outline).
		return !S.OutDrop && PlanForeignDrop(S.DragItems, Target).Steps.Num() > 0;
	}
	if (!S.bDragging)
	{
		return false;
	}
	// Fixes A (gvbz, 2026-12-03): a drop the model uses on the character (a mana stone, an item used on a target) acts too, with no
	// step for the queue: the model is its target while it is held over it, as for an item that would be equipped.
	const FDropPlan Plan = PlanDrop(Current(), S.DragItems, Target, Env().Facts, S.DragAmount);
	return Plan.Steps.Num() > 0 || Plan.UseOnCharacter != 0;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Protection

namespace
{
	/** After-merge build 1: the items that show the protection mark, worked out once per new snapshot or protection change. */
	struct FShownProtected
	{
		uint64 Snapshot = MAX_uint64;
		uint64 Protection = MAX_uint64;
		TSet<int32> Items;
		int32 Updates = 0;
	};

	FShownProtected& ShownProtected()
	{
		static FShownProtected Cache;
		return Cache;
	}
}

bool IsItemShownProtected(int32 Guid)
{
	// Every item slot asks this on every frame. Before: two searches of the whole inventory per slot per frame (ShowsProtected and
	// IsProtected each find the item), the same answer until the inventory or the protection changed. Now the set is made on a change.
	const FOpenPacks& Open = OpenPacks();
	FShownProtected& C = ShownProtected();
	if (C.Snapshot != SnapshotRevision() || C.Protection != Open.GetProtectionRevision())
	{
		C.Snapshot = SnapshotRevision();
		C.Protection = Open.GetProtectionRevision();
		C.Items.Reset();
		++C.Updates;
		// ShowsProtected's rule: Show Protected Items on, in a pack (not worn), marked itself or in a protected pack.
		if (Open.IsShowProtected())
		{
			for (const FPersonalUIBackpackPack& Pack : Current().Packs)
			{
				const bool bPack = Open.IsPackProtected(Pack.Guid);
				for (const FPersonalUIBackpackItem& Item : Pack.Items)
				{
					if (Item.Guid != 0 && (bPack || Open.IsItemProtected(Item.Guid)))
					{
						C.Items.Add(Item.Guid);
					}
				}
			}
		}
	}
	return Guid != 0 && C.Items.Contains(Guid);
}

int32 ShownProtectedUpdatesForTests()
{
	return ShownProtected().Updates;
}

bool IsPackProtected(int32 Pack)
{
	return OpenPacks().IsPackProtected(Pack);
}

bool IsPackShownProtected(int32 Pack)
{
	return Pack != 0 && OpenPacks().IsShowProtected() && OpenPacks().IsPackProtected(Pack);
}

bool IsItemShownProtectedAt(int32 Guid, int32 Container, bool bWorn)
{
	if (Guid == 0)
	{
		return false;
	}
	if (FindItem(Current(), Guid).IsValid())
	{
		return IsItemShownProtected(Guid);
	}
	// Not in the Backpack's snapshot (read only while a page or a pack window is open): the same rule from where the client says it is.
	const FOpenPacks& State = OpenPacks();
	return State.IsShowProtected() && !bWorn && (State.IsItemProtected(Guid) || (Container != 0 && State.IsPackProtected(Container)));
}

FString PackProtectRow(int32 Pack)
{
	const FPersonalUIBackpackPack* P = Current().FindPack(Pack);
	if (!P || P->bFocus || IsBusy())
	{
		return FString();
	}
	return IsPackProtected(Pack) ? TEXT("Unprotect Pack") : TEXT("Protect Pack");
}

TArray<FString> PackMenuRows(int32 Pack)
{
	TArray<FString> Rows;
	const FPersonalUIBackpackPack* P = Current().FindPack(Pack);
	if (!P)
	{
		return Rows;
	}
	if (!P->bMain)
	{
		Rows.Add(PackExamineRow);
	}
	if (const FString Protect = PackProtectRow(Pack); !Protect.IsEmpty())
	{
		Rows.Add(Protect);
	}
	return Rows;
}

void PickPackMenuRow(int32 Pack, const FString& Row)
{
	if (Row == PackExamineRow)
	{
		Log(FString::Printf(TEXT("pack menu: Examine 0x%08X"), uint32(Pack)));
		if (Env().Examine)
		{
			Env().Examine(Pack);
		}
	}
	else if (Row == TEXT("Protect Pack") || Row == TEXT("Unprotect Pack"))
	{
		SetPackProtected(Pack, Row == TEXT("Protect Pack"));
	}
}

void SetPackProtected(int32 Pack, bool bProtected)
{
	if (OpenPacks().SetPackProtected(Pack, bProtected))
	{
		const FPersonalUIBackpackPack* P = Current().FindPack(Pack);
		Log(FString::Printf(TEXT("pack '%s' %s"), P ? *P->Name : TEXT("?"), bProtected ? TEXT("protected") : TEXT("not protected")));
		SaveProtection();
	}
}

bool IsShowProtected()
{
	return OpenPacks().IsShowProtected();
}

void SetShowProtected(bool bShow)
{
	if (OpenPacks().SetShowProtected(bShow))
	{
		Log(FString::Printf(TEXT("Show Protected Items %s"), bShow ? TEXT("on") : TEXT("off")));
		SaveProtection();
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Target player and the large gems

namespace
{
	/**
	 * Fixes after build 1: whether the selection holds an item in a pack, worked out once per change of the selection or the snapshot.
	 * Each large gem asks Gems() on every frame; before, each walked the selection and searched the inventory for every item.
	 */
	struct FPackedSelection
	{
		uint32 Selection = MAX_uint32;
		uint64 Snapshot = MAX_uint64;
		bool bPacked = false;
		int32 Updates = 0;
	};

	FPackedSelection& PackedSelection()
	{
		static FPackedSelection Cache;
		return Cache;
	}
}

FGemState Gems()
{
	const FPersonalUIBackpackEnv& E = Env();
	const FActionState& S = A();
	// Give Selected needs a selected item in a pack (worn items are not given, stage D3 1b).
	FPackedSelection& C = PackedSelection();
	if (C.Selection != S.Selection.Version() || C.Snapshot != SnapshotRevision())
	{
		C.Selection = S.Selection.Version();
		C.Snapshot = SnapshotRevision();
		C.bPacked = S.Selection.Get().ContainsByPredicate([](int32 Guid) { const FItemPlace P = FindItem(Current(), Guid); return P.IsValid() && !P.IsWorn(); });
		++C.Updates;
	}
	return GemState(E.SelectedPlayer && E.SelectedPlayer() != 0, S.TargetPlayer != 0, C.bPacked);
}

int32 GemSelectionUpdatesForTests()
{
	return PackedSelection().Updates;
}

FString TargetText()
{
	return A().TargetPlayer != 0 && !A().TargetName.IsEmpty() ? A().TargetName : FString(TEXT("Target Player"));
}

int32 TargetGuid()
{
	return A().TargetPlayer;
}

void SelectTarget()
{
	FActionState& S = A();
	const FPersonalUIBackpackEnv& E = Env();
	const int32 Player = E.SelectedPlayer ? E.SelectedPlayer() : 0;
	if (Player == 0)
	{
		return;
	}
	S.TargetPlayer = Player;
	S.TargetName = E.NameOf ? E.NameOf(Player) : FString();
	Log(FString::Printf(TEXT("target player '%s'"), *S.TargetName));
	RedrawPages();
}

void GiveSelected()
{
	FActionState& S = A();
	if (!CanAct() || !Gems().bGiveSelected)
	{
		return;
	}
	// The selected items in packs, protected ones included (picked by hand), to the target player; no question. Worn items are
	// left out (stage D3 1b).
	FDropPlan Plan;
	Plan.Series = ESeries::Give;
	for (int32 Guid : InInventoryOrder(Current(), S.Selection.Get()))
	{
		if (FindItem(Current(), Guid).IsWorn())
		{
			continue;
		}
		FStep Step;
		Step.Kind = EStepKind::Give;
		Step.Item = Guid;
		Step.Target = S.TargetPlayer;
		Plan.Steps.Add(Step);
	}
	RunPlan(Plan);
}

FPersonalUIConfirmForm GiveAllForm(int32 Items, const FString& Name)
{
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("BackpackGiveAll");
	Form.Title = TEXT("Give All");
	Form.Text = GiveAllQuestion(Items, Name);
	Form.Buttons = {TEXT("Cancel"), TEXT("Give")};
	Form.Cancel = TEXT("Cancel");
	return Form;
}

FPersonalUIConfirmForm PackDropForm(const FString& PackName)
{
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("BackpackDropPack");
	Form.Text = PackDropQuestion(PackName);
	Form.Buttons = {TEXT("Yes"), TEXT("No")};
	Form.Cancel = TEXT("No");
	return Form;
}

FPersonalUIConfirmForm DropQuestion()
{
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("BackpackDropMultiple");
	Form.Title = TEXT("Drop Items");
	Form.Text = TEXT("Drop Multiple Items?");
	Form.Buttons = {TEXT("Cancel"), TEXT("Drop")};
	Form.Cancel = TEXT("Cancel");
	return Form;
}

void GiveAll()
{
	FActionState& S = A();
	if (!CanAct() || !Gems().bGiveAll)
	{
		return;
	}
	// Every unprotected item to the target player, after the question.
	FDropPlan Plan;
	Plan.Series = ESeries::Give;
	for (int32 Guid : UnprotectedItems(Current(), OpenPacks()))
	{
		FStep Step;
		Step.Kind = EStepKind::Give;
		Step.Item = Guid;
		Step.Target = S.TargetPlayer;
		Plan.Steps.Add(Step);
	}
	if (Plan.Steps.Num() == 0)
	{
		return;
	}
	const int32 Target = S.TargetPlayer;
	Ask(GiveAllForm(Plan.Steps.Num(), S.TargetName), [Plan, Target](const FString& Button)
	{
		if (Button == TEXT("Give") && A().TargetPlayer == Target)
		{
			StartQueue(Plan);
		}
	});
}

// ---------------------------------------------------------------------------------------------------------------------------
// The series

FQueue& Queue()
{
	return A().Queue;
}

bool IsBusy()
{
	return A().Queue.IsRunning();
}

FString ProgressText()
{
	const FActionState& S = A();
	if (S.Queue.ShowsProgress())
	{
		return S.Queue.GetProgressText();
	}
	// A series of several that ended sooner: its last text until MinProgressSeconds after its start.
	if (NowSeconds() < S.HoldUntil)
	{
		return S.HoldText;
	}
	// Automation build 3: another feature's progress text at the same place (Buffing: 3 of 12).
	return S.OtherProgress ? S.OtherProgress() : FString();
}

void SetOtherProgress(TFunction<FString()> Text)
{
	A().OtherProgress = MoveTemp(Text);
}

void ShowProgressFor(int32 Done, int32 Total, double Seconds)
{
	FActionState& S = A();
	S.HoldText = PersonalUIBackpack::ProgressText(ESeries::Move, Done, Total);
	S.HoldUntil = NowSeconds() + Seconds;
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Backpack progress shown for %.0f s: %s"), Seconds, *S.HoldText);
}

bool IsBusyCursorShown()
{
	const FQueue& Q = A().Queue;
	if (Q.ShowsProgress() || NowSeconds() < A().HoldUntil)
	{
		return true;
	}
	// Automation build 2: Recharge Equipment's use, when its answer takes more than a second.
	if (PersonalUIAuto::ShowsHourglass(NowSeconds()))
	{
		return true;
	}
	// Stage D5 1c: one item still waiting for the server after SlowStepSeconds (a chest answers in about 1 s); a fast answer shows
	// nothing. No progress tooltip for one item.
	return Q.IsRunning() && Q.NumSteps() == 1 && Q.IsAwaitingAnswer() && NowSeconds() - Q.GetSentAt() >= SlowStepSeconds;
}

const TCHAR* BuyComponentsQuestion()
{
	return TEXT("Buy Spell Components?");
}

FPersonalUIConfirmForm BuyComponentsForm()
{
	FPersonalUIConfirmForm Form;
	Form.Name = TEXT("BuySpellComponents");
	Form.Text = BuyComponentsQuestion();
	Form.Buttons = {TEXT("Yes"), TEXT("No")};
	Form.Cancel = TEXT("No");
	return Form;
}

bool AskBuyComponents(TFunction<TArray<FStep>()> MakeSteps, TFunction<void(bool bYes)> OnAnswer)
{
	if (!CanAct() || !MakeSteps)
	{
		return false;
	}
	return Ask(BuyComponentsForm(), [MakeSteps, OnAnswer](const FString& Button)
	{
		const bool bYes = Button == TEXT("Yes");
		Log(FString::Printf(TEXT("Buy Spell Components? answered %s"), *Button));
		if (bYes)
		{
			// The shortfalls as they are now, bought one after the other.
			FDropPlan Plan;
			Plan.Series = ESeries::Buy;
			Plan.Steps = MakeSteps();
			if (Plan.Steps.Num() > 0)
			{
				StartQueue(Plan);
			}
		}
		if (OnAnswer)
		{
			OnAnswer(bYes);
		}
	});
}

int32 NumBusyCursorQueries()
{
	return A().BusyQueriesAsked;
}

bool RunPlan(const FDropPlan& Plan)
{
	if (Plan.Steps.Num() == 0 || !CanAct())
	{
		return false;
	}
	if (Plan.bAskFirst)
	{
		return Ask(DropQuestion(), [Plan](const FString& Button)
		{
			if (Button == TEXT("Drop"))
			{
				StartQueue(Plan);
			}
		});
	}
	return StartQueue(Plan);
}

FString DescribeActions()
{
	const FActionState& S = A();
	TArray<FString> Selected;
	for (int32 Guid : InInventoryOrder(Current(), S.Selection.Get()))
	{
		const FItemPlace Place = FindItem(Current(), Guid);
		Selected.Add(Place.IsValid() ? FString::Printf(TEXT("'%s'"), *Place.Item->Tip) : FString::Printf(TEXT("0x%08X"), uint32(Guid)));
	}
	const FGemState G = Gems();
	return FString::Printf(TEXT("selected %d (%s); target '%s'; gems: select target %d, give selected %d, give all %d; protected items %d, show protected %s; series %s"),
		S.Selection.Num(), *FString::Join(Selected, TEXT(", ")), *TargetText(), G.bSelectTarget, G.bGiveSelected, G.bGiveAll,
		OpenPacks().NumProtectedItems(), IsShowProtected() ? TEXT("on") : TEXT("off"),
		S.Queue.IsRunning() ? *S.Queue.GetProgressText() : TEXT("none"));
}

// ---------------------------------------------------------------------------------------------------------------------------
// The pieces at the pointer

namespace
{
	TOptional<FVector2D>& PointerForTests()
	{
		static TOptional<FVector2D> Pointer;
		return Pointer;
	}

	/**
	 * The dragged item (its slot, icon and the number of items dragged) and the progress tooltip, at the pointer, over everything
	 * on the new interface's modal layer. Takes no press. Built again when what it shows changes.
	 */
	class SPersonalUICursorFloat : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUICursorFloat)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
		SLATE_END_ARGS()

		SPersonalUICursorFloat() : Children(this) {}
		virtual ~SPersonalUICursorFloat() override
		{
			if (TipWidget)
			{
				PersonalUITooltips::SetHoverHidden(false);
			}
		}
		void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
			const int32 Retail = RetailDragShown();
			const int32 Lead = DragLead() != 0 ? DragLead() : Retail;
			const int32 Count = DragLead() != 0 ? DragCount() : (Retail != 0 ? 1 : 0);
			const FString Tip = ProgressText();
			const int32 Step = PersonalUIScale::Step();
			if (Lead != ShownLead || Count != ShownCount || Step != ShownStep)
			{
				ShownLead = Lead;
				ShownCount = Count;
				ShownStep = Step;
				Ghost.Reset();
				if (Lead != 0)
				{
					// The item (a pack dragged from the column: its own icon; stage D4: retail's item from the client).
					const FItemPlace Place = FindItem(Current(), Lead);
					FPersonalUIBackpackItem Item;
					bool bKnown = Place.IsValid();
					if (bKnown)
					{
						Item = *Place.Item;
					}
					else if (const FPersonalUIBackpackPack* Pack = Current().FindPack(Lead))
					{
						Item = Pack->Icon;
						Item.Count = 0;
						bKnown = !Pack->bMain;
					}
					else if (Env().ItemOf)
					{
						bKnown = Env().ItemOf(Lead, Item);
					}
					const FPersonalUIBackpackArt Art = ArtNow();
					const FPersonalUIBackpackIcons Icons = bKnown && Art.Item ? Art.Item(Item) : FPersonalUIBackpackIcons();
					// The number of items dragged on it (one item: its stack size, as on its slot).
					const int32 Shown = Count > 1 ? Count : (bKnown ? Item.Count : 0);
					Ghost = SNew(SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).Icon(Icons.Icon).IconUnder(Icons.Under).Count(Shown).Visibility(EVisibility::HitTestInvisible);
				}
				Rebuild();
			}
			if (Tip != ShownTip || Step != ShownTipStep)
			{
				ShownTip = Tip;
				ShownTipStep = Step;
				TipWidget.Reset();
				if (!Tip.IsEmpty())
				{
					TipWidget = SNew(SPersonalUITooltip).bOneLine(true).bAtPointer(true).Title(FText::FromString(Tip));
				}
				// After-merge build 1: while it shows, no hover tooltip shows.
				PersonalUITooltips::SetHoverHidden(TipWidget.IsValid());
				Rebuild();
			}
			if (Ghost || TipWidget)
			{
				Invalidate(EInvalidateWidgetReason::Layout);
			}
		}

		virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override
		{
			const TOptional<FVector2D>& ForTests = PointerForTests();
			const FVector2D Pointer = DragLead() != 0 ? DragPoint() : ForTests.IsSet() ? ForTests.GetValue()
				: (FSlateApplication::IsInitialized() ? FSlateApplication::Get().GetCursorPos() : FVector2D::ZeroVector);
			// The pointer is on the desktop; arranging runs in the window's space while painting.
			const FVector2D Local = PersonalUIDesktopSpace::ToLocal(*this, AllottedGeometry, Pointer);
			const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
			if (Ghost)
			{
				// The item's slot centered on the pointer, as retail's dragged icon.
				const FVector2D Size = Ghost->GetDesiredSize();
				ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Ghost.ToSharedRef(), FVector2D(FMath::RoundToFloat(Local.X - Size.X / 2.f), FMath::RoundToFloat(Local.Y - Size.Y / 2.f)), Size));
			}
			if (TipWidget)
			{
				// After-merge build 1: at the tooltips' place (PersonalUITipPlace), moved in on an axis near the screen's edge as they are.
				const FVector2D Size = TipWidget->GetDesiredSize();
				const FVector2D At = ProgressPlace(Local, Size, FVector2D(AllottedGeometry.GetLocalSize()), PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()) / Scale);
				ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(TipWidget.ToSharedRef(), FVector2D(FMath::RoundToFloat(At.X), FMath::RoundToFloat(At.Y)), Size));
			}
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual FChildren* GetChildren() override { return &Children; }

		TSharedPtr<SWidget> GetGhost() const { return Ghost; }
		TSharedPtr<SWidget> GetTip() const { return TipWidget; }

	private:
		void Rebuild()
		{
			Children.Empty();
			if (Ghost)
			{
				Children.Add(Ghost.ToSharedRef());
			}
			if (TipWidget)
			{
				Children.Add(TipWidget.ToSharedRef());
			}
			Invalidate(EInvalidateWidgetReason::ChildOrder);
		}

		TSlotlessChildren<SWidget> Children;
		TSharedPtr<SWidget> Ghost;
		TSharedPtr<SWidget> TipWidget;
		int32 ShownLead = 0;
		int32 ShownCount = 0;
		int32 ShownStep = 0;
		FString ShownTip;
		int32 ShownTipStep = 0;
	};
}

FVector2D ProgressPlace(FVector2D Pointer, FVector2D Size, FVector2D Room, FVector2D Offset)
{
	const FVector2D At = SPersonalUIPopupAnchor::Place(Pointer + Offset, Size, FSlateRect(FVector2D::ZeroVector, Room), false);
	return FVector2D(FMath::RoundToFloat(At.X), FMath::RoundToFloat(At.Y));
}

TSharedRef<SWidget> MakeCursorFloat()
{
	return SNew(SPersonalUIScaler)[SNew(SPersonalUICursorFloat)];
}

void SetPointerForTests(TOptional<FVector2D> Absolute)
{
	PointerForTests() = Absolute;
}

TOptional<FVector2D> PointerForTestsNow()
{
	return PointerForTests();
}
}
