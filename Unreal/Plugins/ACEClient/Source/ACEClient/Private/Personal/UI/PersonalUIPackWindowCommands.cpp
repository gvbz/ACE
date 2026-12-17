#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "Personal/UI/PersonalUIBackpackSort.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"

/**
 * New interface, stage D4: the test commands of the unattended runs. They do on the main pack's window, the packs column and
 * the names what the mouse does there (console personal.UI.Pack; see its help). The final testing fixes: no side pack windows; show and rows.
 */
namespace PersonalUIPackWindowCommands
{
namespace
{
	using PersonalUISizes::ESize;

	int32 PackOfIndex(const FString& Word)
	{
		const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
		const int32 N = FCString::Atoi(*Word) - 1;
		return Snap.Packs.IsValidIndex(N) ? Snap.Packs[N].Guid : 0;
	}

	TSharedPtr<SPersonalUIBackpackPage> FirstPage()
	{
		const TArray<TSharedRef<SPersonalUIBackpackPage>> Live = PersonalUIBackpack::Pages();
		return Live.Num() ? TSharedPtr<SPersonalUIBackpackPage>(Live[0]) : nullptr;
	}

	TOptional<FVector2D> Center(const TSharedPtr<SWidget>& Widget)
	{
		if (!Widget)
		{
			return TOptional<FVector2D>();
		}
		return FVector2D(Widget->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
	}

	/**
	 * A piece from the words at Args[At]: page <n> <slot> (a slot of the nth pack's block on the page), window <n> <slot> (a slot of the
	 * main pack's window while it shows the nth pack), column <n> (the nth pack of the packs column). Its item (the pack for the column)
	 * and its center.
	 */
	TOptional<FVector2D> Piece(const TArray<FString>& Args, int32& At, int32& OutItem, FString& Said)
	{
		OutItem = 0;
		if (!Args.IsValidIndex(At + 1))
		{
			return TOptional<FVector2D>();
		}
		const FString Word = Args[At++].ToLower();
		const int32 Pack = PackOfIndex(Args[At++]);
		const FPersonalUIBackpackPack* P = PersonalUIBackpack::Current().FindPack(Pack);
		const FString Name = P ? P->Name : FString(TEXT("?"));
		if (Word == TEXT("column"))
		{
			Said = FString::Printf(TEXT("pack '%s' in the column"), *Name);
			OutItem = Pack;
			const TSharedPtr<SPersonalUIBackpackPage> Page = FirstPage();
			return Page ? Center(Page->GetPackSlot(PersonalUIBackpack::Current().PackIndex(Pack))) : TOptional<FVector2D>();
		}
		if (!Args.IsValidIndex(At))
		{
			return TOptional<FVector2D>();
		}
		const int32 Slot = FCString::Atoi(*Args[At++]) - 1;
		OutItem = P && P->Items.IsValidIndex(Slot) ? P->Items[Slot].Guid : 0;
		if (Word == TEXT("window"))
		{
			Said = FString::Printf(TEXT("slot %d of '%s' in the main pack's window"), Slot + 1, *Name);
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::FindMain();
			return W && W->GetShownPack() == Pack ? Center(W->GetSlot(Slot)) : TOptional<FVector2D>();
		}
		Said = FString::Printf(TEXT("slot %d of '%s' on the page"), Slot + 1, *Name);
		const TSharedPtr<SPersonalUIBackpackPage> Page = FirstPage();
		return Page ? Center(Page->GetBlockSlot(Pack, Slot)) : TOptional<FVector2D>();
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: pack command %s"), *Text);
	}

	void Run(const TArray<FString>& Args)
	{
		const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
		FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
		// Show <n>: a click on the nth pack of the column (2 is the first side pack) in the main pack's window's packs row.
		if (Verb == TEXT("show") && Args.Num() >= 2)
		{
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::FindMain();
			if (!W)
			{
				Log(TEXT("show: the main pack's window is not open"));
				return;
			}
			W->ClickRowPack(PackOfIndex(Args[1]));
			Log(FString::Printf(TEXT("show: %s"), *PersonalUIPackWindows::Describe()));
			return;
		}
		if (Verb == TEXT("main") && Args.Num() >= 2)
		{
			// Fixes after build 3 (the check screening): the main pack's window shown (1) or hidden (0).
			const int32 Pack = PersonalUIBackpack::Current().PlayerGuid ? PersonalUIBackpack::Current().PlayerGuid : PackOfIndex(TEXT("1"));
			if (!Pack)
			{
				Log(TEXT("main: no main pack yet"));
			}
			else if (Args[1] != TEXT("0"))
			{
				PersonalUIPackWindows::Open(Pack);
			}
			else
			{
				// A player's close (the source counts as one): the kept state is updated, so the window does not come back the next frame.
				PersonalUIPackWindows::Close(Pack, TEXT("command"));
			}
			Log(FString::Printf(TEXT("main pack's window %s"), Pack && PersonalUIPackWindows::IsOpen(Pack) ? TEXT("shown") : TEXT("hidden")));
			return;
		}
		// Rows <r>: the main pack's window sized to r rows by a drag of its top edge with Quick-show held.
		if (Verb == TEXT("rows") && Args.Num() >= 2)
		{
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::FindMain();
			if (!W)
			{
				Log(TEXT("rows: the main pack's window is not open"));
				return;
			}
			const FString Id = W->GetWindowId();
			const bool bQuick = Desk.Options.bQuickShow;
			Desk.Options.bQuickShow = true;
			const FIntPoint Want = PersonalUIPackWindows::MainInsidePx(Desk.GetStep(), FCString::Atoi(*Args[1]));
			if (Desk.BeginDrag(Id, EPersonalUIZone::Top))
			{
				Desk.DragTo(FIntPoint(0, Desk.InsidePx(Id).Y - Want.Y), false);
				Desk.EndDrag();
			}
			Desk.Options.bQuickShow = bQuick;
			Log(FString::Printf(TEXT("rows: %s"), *PersonalUIPackWindows::Describe()));
			return;
		}
		if (Verb == TEXT("place") && Args.Num() >= 4)
		{
			const FString Id = PersonalUIPackWindows::IdFor(PackOfIndex(Args[1]));
			// Desktop pixels to the desk's.
			FIntPoint To(FCString::Atoi(*Args[2]), FCString::Atoi(*Args[3]));
			const FGeometry& G = PersonalUIWindows::DeskWidget()->GetTickSpaceGeometry();
			if (G.GetLocalSize().X > 0)
			{
				const FVector2D Local = FVector2D(G.AbsoluteToLocal(FVector2D(To))) * G.Scale;
				To = FIntPoint(FMath::RoundToInt(Local.X), FMath::RoundToInt(Local.Y));
			}
			Desk.MoveTo(Id, To);
			Log(FString::Printf(TEXT("place: %s"), *PersonalUIWindows::Describe(Id)));
			return;
		}
		// Stage D5 1d: move <n> <x> <y>: a drag of the window to that top left (desktop pixels) with Quick-show held, so it snaps as
		// the mouse's drag does (to a screen edge or another window within the snap distance).
		if (Verb == TEXT("move") && Args.Num() >= 4)
		{
			const FString Id = PersonalUIPackWindows::IdFor(PackOfIndex(Args[1]));
			FIntPoint To(FCString::Atoi(*Args[2]), FCString::Atoi(*Args[3]));
			const FGeometry& G = PersonalUIWindows::DeskWidget()->GetTickSpaceGeometry();
			if (G.GetLocalSize().X > 0)
			{
				const FVector2D Local = FVector2D(G.AbsoluteToLocal(FVector2D(To))) * G.Scale;
				To = FIntPoint(FMath::RoundToInt(Local.X), FMath::RoundToInt(Local.Y));
			}
			const bool bQuick = Desk.Options.bQuickShow;
			Desk.Options.bQuickShow = true;
			if (Desk.BeginDrag(Id, EPersonalUIZone::Move))
			{
				Desk.DragTo(To - Desk.Rect(Id).Min, false);
				Desk.EndDrag();
			}
			Desk.Options.bQuickShow = bQuick;
			Log(FString::Printf(TEXT("move: %s"), *PersonalUIWindows::Describe(Id)));
			return;
		}
		// Stage D5 1d: wheel <n> <notches>: wheel notches over the window's first slot showing, routed by Slate as the mouse's are
		// (positive scrolls down).
		if (Verb == TEXT("wheel") && Args.Num() >= 3)
		{
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::FindMain();
			const TSharedPtr<SPersonalUIScrollBox> Box = W ? W->GetScrollBox() : nullptr;
			if (!Box || !FSlateApplication::IsInitialized())
			{
				Log(TEXT("wheel: no such window"));
				return;
			}
			// A point inside the slots' view (its top left quarter).
			const FVector2D At = FVector2D(Box->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.25f, 0.25f)));
			const int32 Notches = FCString::Atoi(*Args[2]);
			for (int32 I = 0; I < FMath::Abs(Notches); ++I)
			{
				const FPointerEvent Wheel(FSlateApplication::CursorPointerIndex, At, At, TSet<FKey>(), EKeys::MouseWheelAxis, Notches > 0 ? -1.f : 1.f, FModifierKeysState());
				FSlateApplication::Get().ProcessMouseWheelOrGestureEvent(Wheel, nullptr);
			}
			Log(FString::Printf(TEXT("wheel: %d notches at %.0f,%.0f; offset %.0f of %.0f px; scrollbar %s"), Notches, At.X, At.Y, Box->GetOffsetPx(), Box->MaxOffsetPx(),
				Box->GetBar()->GetVisibility().IsVisible() ? TEXT("shown") : TEXT("hidden")));
			return;
		}
		if (Verb == TEXT("quickshow"))
		{
			const bool bHeld = Args.Num() < 2 || Args[1] != TEXT("0");
			PersonalUIWindows::SetQuickShowForTests(bHeld);
			Log(FString::Printf(TEXT("Quick-show %s"), bHeld ? TEXT("held") : TEXT("let go")));
			return;
		}
		if (Verb == TEXT("drag"))
		{
			int32 At = 1, Item = 0, Unused = 0;
			FString From, To;
			const bool bColumn = Args.IsValidIndex(1) && Args[1].Equals(TEXT("column"), ESearchCase::IgnoreCase);
			const TOptional<FVector2D> Start = Piece(Args, At, Item, From);
			const TOptional<FVector2D> End = Piece(Args, At, Unused, To);
			if (!Start.IsSet() || !End.IsSet() || Item == 0)
			{
				Log(TEXT("drag <from> <to>: no item or no place there"));
				return;
			}
			Log(FString::Printf(TEXT("drag from %s to %s"), *From, *To));
			const bool bBegun = bColumn ? PersonalUIBackpack::BeginPackDrag(Item, *Start) : PersonalUIBackpack::BeginDrag(Item, *Start);
			if (bBegun)
			{
				PersonalUIBackpack::DragTo(*End);
				PersonalUIBackpack::DropAt(*End);
			}
			return;
		}
		// Stage D4 1b: the pack's menu from its name: heading <n> (on the page) or head <n> (its window).
		if (Verb == TEXT("menu") && Args.Num() >= 3 && (Args[1].Equals(TEXT("heading"), ESearchCase::IgnoreCase) || Args[1].Equals(TEXT("head"), ESearchCase::IgnoreCase)))
		{
			const int32 Pack = PackOfIndex(Args[2]);
			TSharedPtr<SPersonalUIRightClickBox> Click;
			if (Args[1].Equals(TEXT("head"), ESearchCase::IgnoreCase))
			{
				const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::Find(Pack);
				Click = W ? W->GetNameClick() : nullptr;
			}
			else if (const TSharedPtr<SPersonalUIBackpackPage> Page = FirstPage())
			{
				const TSharedPtr<SPersonalUIHeading> Heading = Page->GetBlockHeading(Pack);
				Click = Heading ? StaticCastSharedPtr<SPersonalUIRightClickBox>(Heading->GetName()) : nullptr;
				if (Heading && Heading->GetName() && Heading->GetName()->GetType() != FName(TEXT("SPersonalUIRightClickBox")))
				{
					Click.Reset();
				}
			}
			if (!Click)
			{
				Log(TEXT("menu: no name there (the block closed, or no window)"));
				return;
			}
			Click->RightClickForTests();
			return;
		}
		if (Verb == TEXT("menu") && Args.Num() >= 3)
		{
			int32 At = 1, Item = 0;
			FString Said;
			const bool bColumn = Args[1].Equals(TEXT("column"), ESearchCase::IgnoreCase);
			const TOptional<FVector2D> Point = Piece(Args, At, Item, Said);
			if (!Point.IsSet())
			{
				Log(TEXT("menu: no place there"));
				return;
			}
			if (bColumn)
			{
				// Stage D4 1b: the packs column opens no menu.
				Log(TEXT("menu: the packs column has no menu"));
				return;
			}
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::FindMain();
			if (W && Item && W->GetHost()->OpenMenuFor(Item, *Point) && Args.IsValidIndex(At) && Args[At].Equals(TEXT("sub"), ESearchCase::IgnoreCase))
			{
				if (const TSharedPtr<SPersonalUIMenu> Menu = W->GetHost()->GetMenu())
				{
					// Sort Pack (2026-12-17): sub <row text> opens that row's list (Move to Pack's without one).
					const FString Named = Args.IsValidIndex(At + 1) ? FString::Join(TArrayView<const FString>(Args).RightChop(At + 1), TEXT(" ")) : FString();
					const int32 Move = Menu->GetItems().IndexOfByPredicate([&Named](const FPersonalUIMenuItem& Row) { return Row.Sub.Num() > 0 && (Named.IsEmpty() || Row.Text.Equals(Named, ESearchCase::IgnoreCase)); });
					if (Move != INDEX_NONE)
					{
						Menu->OpenSub(Move);
					}
				}
			}
			return;
		}
		if (Verb == TEXT("menuclose"))
		{
			if (const TSharedPtr<SPersonalUIBackpackPage> Page = FirstPage())
			{
				Page->CloseTip();
			}
			PersonalUIPackWindows::CloseTips();
			return;
		}
		// Sort Pack (2026-12-17): menupick <row> [> <list row>]: a row of the main pack's window's open menu, or a row of that row's list.
		if (Verb == TEXT("menupick") && Args.Num() >= 2)
		{
			const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::FindMain();
			const TSharedPtr<SPersonalUIMenu> Menu = W ? W->GetHost()->GetMenu() : nullptr;
			if (!Menu)
			{
				Log(TEXT("menupick: no menu open in the main pack's window"));
				return;
			}
			const FString Joined = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
			FString Row = Joined, ListRow;
			Joined.Split(TEXT(" > "), &Row, &ListRow);
			const int32 I = Menu->GetItems().IndexOfByPredicate([&Row](const FPersonalUIMenuItem& R) { return R.Text.Equals(Row, ESearchCase::IgnoreCase); });
			if (I == INDEX_NONE || !Menu->GetItems()[I].bEnabled)
			{
				Log(FString::Printf(TEXT("menupick: '%s' %s"), *Row, I == INDEX_NONE ? TEXT("not in the menu") : TEXT("not available: nothing")));
				return;
			}
			Menu->Pick(I);
			if (ListRow.IsEmpty())
			{
				Log(FString::Printf(TEXT("menupick: '%s'"), *Row));
				return;
			}
			const TSharedPtr<SPersonalUIMenu> Sub = Menu->GetSub();
			const int32 J = Sub ? Sub->GetItems().IndexOfByPredicate([&ListRow](const FPersonalUIMenuItem& R) { return R.Text.Equals(ListRow, ESearchCase::IgnoreCase); }) : INDEX_NONE;
			if (J == INDEX_NONE)
			{
				Log(FString::Printf(TEXT("menupick: no '%s' in the list of '%s'"), *ListRow, *Row));
				return;
			}
			Log(FString::Printf(TEXT("menupick: '%s' > '%s'"), *Row, *ListRow));
			Sub->Pick(J);
			return;
		}
		// rename heading|head <n> [name|-]: the field in the heading on the page or in the window's head; with a name, Enter.
		if (Verb == TEXT("rename") && Args.Num() >= 3)
		{
			const bool bWindow = Args[1].Equals(TEXT("head"), ESearchCase::IgnoreCase);
			const int32 Pack = PackOfIndex(Args[2]);
			if (Args.Num() == 3)
			{
				PersonalUIPackNames::BeginRename(Pack, bWindow);
				return;
			}
			const FString Name = Args[3] == TEXT("-") ? FString() : FString::Join(TArrayView<const FString>(Args).Slice(3, Args.Num() - 3), TEXT(" "));
			if (!PersonalUIPackNames::IsRenamingIn(Pack, bWindow))
			{
				PersonalUIPackNames::BeginRename(Pack, bWindow);
			}
			PersonalUIPackNames::Commit(Name);
			return;
		}
		if (Verb == TEXT("renamecancel"))
		{
			PersonalUIPackNames::Cancel(TEXT("console"));
			return;
		}
		if (Verb == TEXT("tip") && Args.Num() >= 3)
		{
			const TSharedPtr<SPersonalUIBackpackPage> Page = FirstPage();
			const int32 Index = PersonalUIBackpack::Current().PackIndex(PackOfIndex(Args[2]));
			if (Page)
			{
				Log(FString::Printf(TEXT("tooltip '%s'"), Page->ShowTipFor(Page->GetPackSlot(Index)) ? *Page->GetOpenTipText() : TEXT("none")));
			}
			return;
		}
		// Inventory sort (2026-12-05). For these two a pack is counted from 0: 0 is the main pack, then the side packs in the column's order.
		// Sort Pack (2026-12-17): the type is given (item, weight, value; Item Type without one).
		if ((Verb == TEXT("sort") || Verb == TEXT("sortplan")) && Args.Num() >= 2)
		{
			PersonalUISort::EType Type = PersonalUISort::EType::ItemType;
			if (Args.Num() >= 3 && !PersonalUISort::ParseType(Args[2], Type))
			{
				Log(FString::Printf(TEXT("%s: no sort type '%s' (item, weight, value)"), *Verb, *Args[2]));
				return;
			}
			// The inventory is read first, so the command works with no page open.
			PersonalUIBackpack::ReadIfPossible();
			const FPersonalUIBackpackSnapshot& Snap = PersonalUIBackpack::Current();
			const int32 N = FCString::Atoi(*Args[1]);
			const int32 Pack = Snap.Packs.IsValidIndex(N) ? Snap.Packs[N].Guid : 0;
			if (Verb == TEXT("sortplan"))
			{
				for (const FString& Line : PersonalUIBackpack::DescribeSortPlan(Pack, Type))
				{
					Log(Line);
				}
				return;
			}
			const bool bStarted = PersonalUIBackpack::SortPack(Pack, Type);
			Log(FString::Printf(TEXT("sort: pack %d by %s %s"), N, PersonalUISort::TypeName(Type), bStarted ? TEXT("started") : TEXT("not started (not available, or already sorted)")));
			return;
		}
		if (Verb == TEXT("scroll") && Args.Num() >= 3)
		{
			if (const TSharedPtr<SPersonalUIPackWindow> W = PersonalUIPackWindows::FindMain())
			{
				const int32 Step = PersonalUIScale::Step();
				W->GetScrollBox()->SetOffsetPx(float(FCString::Atoi(*Args[2]) * PersonalUISlotGrid::PitchPx(Step)));
			}
			return;
		}
		Log(FString::Printf(TEXT("log: windows %s; renaming %s"), *PersonalUIPackWindows::Describe(), PersonalUIPackNames::IsRenaming() ? TEXT("yes") : TEXT("no")));
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Pack"),
		TEXT("New interface: the main pack's window, the packs column and the names, as the mouse does them. main 0|1 (the main pack's window ")
		TEXT("hidden or shown); show <n> (a click on the nth pack of the column in its packs row: that pack shown, or the main pack again; 2 is the ")
		TEXT("first side pack); rows <r> (sized to r rows, 3 to 13, by its top edge, Quick-show held); place 1 <x> <y> (its top left, desktop pixels); ")
		TEXT("move 1 <x> <y> (a drag there with Quick-show held: it snaps); wheel 1 <notches> (over its slots); quickshow [0|1] (held for screenshots); ")
		TEXT("drag <from> <to> (from and to: page <n> <slot>, window <n> <slot> (the main pack's window while it shows the nth pack), column <n>: a ")
		TEXT("column's pack moves its contents); menu heading <n> or menu head 1 (a right click on the pack's name on the page or in the window: ")
		TEXT("Rename Pack), or menu window <n> <slot> [sub [row]] (the item's menu; sub: Move to Pack's list open, or that row's); menupick <row> [> <list row>] (a row of the window's open menu); menuclose; rename heading|head <n> ")
		TEXT("(the field there) [name|-] (Enter with the name; - clears it); renamecancel; tip column <n>; scroll 1 <rows>; ")
		TEXT("sort <pack> [item|weight|value] (sorts a pack as Sort Pack does; here 0 is the main pack, then the side ")
		TEXT("packs in the column's order); sortplan <pack> [type] (logs, with no move, each item's slot, name, class, rank and key values, the planned order and ")
		TEXT("the number of moves); log."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*) { Run(Args); }));
}
}
