// New interface, stage G (2026-11-30): the loot window (PersonalUILoot.h). Numbers in comments are css px at 100%, in the window's
// inside (the references' body at 52,52 of their canvas).
#include "Personal/UI/PersonalUILoot.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SPanel.h"

namespace PersonalUILootData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The pack places that fit between the container's slot and Close (68 to 862, 42 apart). */
	constexpr int32 VisiblePackPlaces = 18;

	/** The item row's box (list_box), drawn behind the row and its bar. */
	class SPersonalUILootBox : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUILootBox)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			PersonalUIControlsData::PaintBox(Out, Layer, G, TEXT("list_box"), 0, 0, Size.X, Size.Y);
			return Layer + 1;
		}
	};

	/** The item row seen through its box: the row moved left by the scroll offset, clipped to the box. */
	class SPersonalUILootClip : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUILootClip) {}
			SLATE_ATTRIBUTE(float, OffsetPx)
			SLATE_DEFAULT_SLOT(FArguments, Content)
		SLATE_END_ARGS()
		SPersonalUILootClip() : Children(this) {}
		void Construct(const FArguments& InArgs)
		{
			OffsetPx = InArgs._OffsetPx;
			Children.Add(InArgs._Content.Widget);
			SetClipping(EWidgetClipping::ClipToBounds);
		}
		virtual void OnArrangeChildren(const FGeometry& G, FArrangedChildren& Arranged) const override
		{
			if (Children.Num() == 0)
			{
				return;
			}
			const TSharedRef<SWidget>& Child = Children[0];
			const FVector2D Desired = Child->GetDesiredSize();
			Arranged.AddWidget(G.MakeChild(Child, FVector2D(-PersonalUIScale::Units(FMath::RoundToInt(OffsetPx.Get(0.f))), 0.f),
				FVector2D(FMath::Max(Desired.X, double(G.GetLocalSize().X)), G.GetLocalSize().Y)));
		}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual FChildren* GetChildren() override { return &Children; }
	private:
		TSlotlessChildren<SWidget> Children;
		TAttribute<float> OffsetPx;
	};
}

namespace PersonalUILoot
{
using namespace PersonalUILootData;

namespace
{
	struct FState
	{
		TOptional<FSource> TestSource;
		PersonalUIBackpack::FSelection Selection;
		/** The container the window shows (0: closed). */
		int32 Open = 0;
		int32 DropId = INDEX_NONE;
		bool bClosingOwn = false;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: loot %s"), *Text);
	}

	UACEClientSubsystem* Client()
	{
		return PersonalUIServerWindows::Client();
	}

	FSource GameSource()
	{
		FSource Src;
		Src.Container = [] { return FPersonalNewInterface::RetailLootContainer(PersonalUIServerWindows::Binder()); };
		Src.Shown = [] { return FPersonalNewInterface::RetailLootPack(PersonalUIServerWindows::Binder()); };
		Src.ShowPack = [](int32 Pack) { FPersonalNewInterface::ShowRetailLootPack(PersonalUIServerWindows::Binder(), Pack); };
		Src.CloseRetail = [] { FPersonalNewInterface::CloseRetailLoot(PersonalUIServerWindows::Binder()); };
		Src.Object = [](int32 Guid, FACEWorldObject& Out)
		{
			const UACEClientSubsystem* C = Client();
			return C && Guid != 0 && C->GetWorldObject(Guid, Out);
		};
		Src.Packs = [](int32 Container)
		{
			TArray<int32> Out;
			const UACEClientSubsystem* C = Client();
			if (const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr)
			{
				Session->GetContainerPackGuids(Container, Out);
			}
			return Out;
		};
		Src.Items = [](int32 Pack)
		{
			TArray<int32> Out;
			const UACEClientSubsystem* C = Client();
			if (!C)
			{
				return Out;
			}
			// Retail's row leaves the container's side packs out (they are in the top row).
			TArray<int32> Packs;
			if (const TSharedPtr<FACESession> Session = C->GetSession())
			{
				Session->GetContainerPackGuids(Pack, Packs);
			}
			for (const FACEWorldObject& Obj : C->GetPackItems(Pack))
			{
				if (!Packs.Contains(Obj.Guid))
				{
					Out.Add(Obj.Guid);
				}
			}
			return Out;
		};
		Src.Pickup = [](int32 Item, int32& OutContainer, int32& OutMerge)
		{
			const UACEClientSubsystem* C = Client();
			const FACEInventoryPickup P = C ? C->PlanInventoryPickup(Item, 0) : FACEInventoryPickup();
			OutContainer = P.Container;
			OutMerge = P.MergeTarget;
		};
		Src.Select = [](int32 Guid) { if (UACEClientSubsystem* C = Client()) C->SelectObject(Guid); };
		Src.Examine = [](int32 Guid)
		{
			if (UACEClientSubsystem* C = Client())
			{
				C->SelectObject(Guid);
				C->SendIdentifyObject(Guid);
			}
		};
		return Src;
	}

	const FSource& Src()
	{
		static FSource Game;
		if (S().TestSource.IsSet())
		{
			return S().TestSource.GetValue();
		}
		if (!Game.Container)
		{
			Game = GameSource();
		}
		return Game;
	}

	bool Modifiers(bool& bCtrl, bool& bShift)
	{
		bCtrl = bShift = false;
		if (!FSlateApplication::IsInitialized())
		{
			return false;
		}
		const FModifierKeysState Keys = FSlateApplication::Get().GetModifierKeys();
		bCtrl = Keys.IsControlDown();
		bShift = Keys.IsShiftDown();
		return true;
	}

	TSharedPtr<SPersonalUILoot> Content()
	{
		const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId);
		return Frame ? SPersonalUILoot::FindIn(Frame->GetContent()) : nullptr;
	}

	void OpenWindow()
	{
		PersonalUIWindows::Open(MakeSpec(), SNew(SPersonalUILoot));
	}

	bool RunPlan(PersonalUIBackpack::FDropPlan Plan, const TCHAR* What)
	{
		Plan.bStopOnRefusal = true;
		Log(FString::Printf(TEXT("%s: %d steps"), What, Plan.Steps.Num()));
		return Plan.Steps.Num() > 0 && PersonalUIBackpack::RunPlan(Plan);
	}
}

const TCHAR* RowText(ERow Row)
{
	switch (Row)
	{
	case ERow::Examine: return TEXT("Examine");
	case ERow::LootSelected: return TEXT("Loot Selected");
	case ERow::LootAll: return TEXT("Loot All");
	case ERow::MoveToPack: return TEXT("Move to Pack");
	}
	return TEXT("");
}

void SetSourceForTests(const FSource* Source)
{
	S().TestSource = Source ? TOptional<FSource>(*Source) : TOptional<FSource>();
	S().Selection.Clear();
	S().Open = 0;
}

// --- What the rows and drags do ----------------------------------------------------------------------------------------------

PersonalUIBackpack::FDropPlan PlanLoot(TConstArrayView<int32> Items)
{
	using namespace PersonalUIBackpack;
	FDropPlan Plan;
	Plan.Series = ESeries::Move;
	TMap<int32, int32> Added;
	for (const int32 Guid : Items)
	{
		int32 Into = 0, Merge = 0;
		if (Src().Pickup)
		{
			Src().Pickup(Guid, Into, Merge);
		}
		FStep Step;
		Step.Item = Guid;
		if (Merge != 0)
		{
			Step.Kind = EStepKind::Merge;
			Step.Target = Merge;
		}
		else if (Into != 0)
		{
			// At the pack's end (its items now and those this series put there before it).
			const FPersonalUIBackpackPack* Pack = Current().FindPack(Into);
			int32& N = Added.FindOrAdd(Into);
			Step.Kind = EStepKind::Move;
			Step.Target = Into;
			Step.Placement = (Pack ? Pack->Items.Num() : 0) + N++;
		}
		else
		{
			continue;
		}
		Plan.Steps.Add(Step);
	}
	return Plan;
}

PersonalUIBackpack::FDropPlan PlanMoveToPack(TConstArrayView<int32> Items, int32 PackGuid)
{
	using namespace PersonalUIBackpack;
	FDropPlan Plan;
	const FPersonalUIBackpackPack* Pack = Current().FindPack(PackGuid);
	if (!Pack || Pack->bFocus)
	{
		return Plan;
	}
	int32 N = Pack->Items.Num();
	for (const int32 Guid : Items)
	{
		FStep Step;
		Step.Kind = EStepKind::Move;
		Step.Item = Guid;
		Step.Target = PackGuid;
		Step.Placement = N++;
		Plan.Steps.Add(Step);
	}
	return Plan;
}

TArray<TPair<int32, FString>> MoveTargets()
{
	TArray<TPair<int32, FString>> Out;
	for (const FPersonalUIBackpackPack& Pack : PersonalUIBackpack::Current().Packs)
	{
		if (Pack.bFocus)
		{
			continue;
		}
		Out.Add({Pack.Guid, Pack.bMain ? FString(TEXT("Main pack")) : Pack.Name});
	}
	return Out;
}

PersonalUIBackpack::FSelection& Selection()
{
	return S().Selection;
}

TArray<int32> RowItems()
{
	const int32 Shown = Src().Shown ? Src().Shown() : 0;
	return Shown && Src().Items ? Src().Items(Shown) : TArray<int32>();
}

namespace
{
	/** The selection in the row's order. */
	TArray<int32> SelectedInOrder()
	{
		TArray<int32> Out;
		for (const int32 Guid : RowItems())
		{
			if (S().Selection.IsSelected(Guid))
			{
				Out.Add(Guid);
			}
		}
		return Out;
	}

	void Redraw()
	{
		if (const TSharedPtr<SPersonalUILoot> C = Content())
		{
			C->Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
}

TArray<FPersonalUIMenuItem> MenuFor(int32 Guid)
{
	FState& St = S();
	if (Guid != 0 && !St.Selection.IsSelected(Guid))
	{
		St.Selection.Click(Guid, false, false, RowItems());
		if (Src().Select)
		{
			Src().Select(Guid);
		}
	}
	TArray<FPersonalUIMenuItem> Items;
	auto Add = [&Items](ERow Row, int32 Pack, int32 Clicked) -> FPersonalUIMenuItem&
	{
		FPersonalUIMenuItem Item;
		Item.Text = RowText(Row);
		Item.OnPicked = FSimpleDelegate::CreateLambda([Row, Pack, Clicked] { PickRow(Row, Pack, Clicked); });
		Items.Add(MoveTemp(Item));
		return Items.Last();
	};
	Add(ERow::Examine, 0, Guid);
	Add(ERow::LootSelected, 0, Guid).bEnabled = !St.Selection.IsEmpty();
	Add(ERow::LootAll, 0, Guid).bEnabled = RowItems().Num() > 0;
	FPersonalUIMenuItem& Move = Add(ERow::MoveToPack, 0, Guid);
	Move.OnPicked.Unbind();
	for (const TPair<int32, FString>& Target : MoveTargets())
	{
		FPersonalUIMenuItem Sub;
		Sub.Text = Target.Value;
		const int32 Pack = Target.Key;
		Sub.OnPicked = FSimpleDelegate::CreateLambda([Pack, Guid] { PickRow(ERow::MoveToPack, Pack, Guid); });
		Move.Sub.Add(MoveTemp(Sub));
	}
	Move.bEnabled = !St.Selection.IsEmpty() && Move.Sub.Num() > 0;
	return Items;
}

void PickRow(ERow Row, int32 Pack, int32 RightClicked)
{
	const TArray<int32> Selected = SelectedInOrder();
	switch (Row)
	{
	case ERow::Examine:
	{
		const int32 Guid = RightClicked != 0 ? RightClicked : (Selected.Num() ? Selected[0] : 0);
		if (Guid && Src().Examine)
		{
			Log(FString::Printf(TEXT("examine 0x%08X"), uint32(Guid)));
			Src().Examine(Guid);
		}
		break;
	}
	case ERow::LootSelected:
		RunPlan(PlanLoot(Selected), TEXT("Loot Selected"));
		break;
	case ERow::LootAll:
		RunPlan(PlanLoot(RowItems()), TEXT("Loot All"));
		break;
	case ERow::MoveToPack:
		RunPlan(PlanMoveToPack(Selected, Pack), *FString::Printf(TEXT("Move to Pack 0x%08X"), uint32(Pack)));
		break;
	}
}

void ItemPressed(int32 Guid, bool bCtrl, bool bShift)
{
	FState& St = S();
	// As the Backpack: an item not selected is selected at once (a plain press), so a drag that follows carries it.
	if (!bCtrl && !bShift && !St.Selection.IsSelected(Guid))
	{
		St.Selection.Click(Guid, false, false, RowItems());
		if (Src().Select)
		{
			Src().Select(Guid);
		}
		Redraw();
	}
}

void ItemClicked(int32 Guid, bool bCtrl, bool bShift)
{
	FState& St = S();
	if (!bCtrl && !bShift && St.Selection.Num() == 1 && St.Selection.IsSelected(Guid))
	{
		return;
	}
	St.Selection.Click(Guid, bCtrl, bShift, RowItems());
	if (!bCtrl && !bShift && Src().Select)
	{
		Src().Select(Guid);
	}
	Redraw();
}

void ItemDoubleClicked(int32 Guid)
{
	// Retail's double click on a loot item: it is picked up (onto a stack it joins, else into a pack with room).
	RunPlan(PlanLoot({Guid}), TEXT("double click"));
}

void PackClicked(int32 Pack)
{
	if (Pack == 0 || !Src().ShowPack)
	{
		return;
	}
	Src().ShowPack(Pack);
	S().Selection.Clear();
	Log(FString::Printf(TEXT("pack 0x%08X shown"), uint32(Pack)));
	Redraw();
}

bool BeginDrag(int32 Guid, FVector2D Absolute)
{
	FState& St = S();
	if (!St.Selection.IsSelected(Guid))
	{
		bool bCtrl = false, bShift = false;
		Modifiers(bCtrl, bShift);
		St.Selection.Click(Guid, bCtrl, false, RowItems());
	}
	return PersonalUIBackpack::BeginForeignDrag(SelectedInOrder(), Absolute);
}

bool IsOpen()
{
	return S().Open != 0;
}

void CloseByPlayer(const TCHAR* Source)
{
	FState& St = S();
	if (St.Open == 0)
	{
		return;
	}
	const int32 Was = St.Open;
	St.Open = 0;
	St.Selection.Clear();
	PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
	// Retail's own close: NoLongerViewingContents, the client's copy of the contents cleared.
	if (Src().CloseRetail)
	{
		Src().CloseRetail();
	}
	St.bClosingOwn = true;
	if (PersonalUIWindows::IsOpen(WindowId))
	{
		PersonalUIWindows::Close(WindowId, Source);
	}
	St.bClosingOwn = false;
	Log(FString::Printf(TEXT("closed 0x%08X (%s): the server told"), uint32(Was), Source));
}

FPersonalUIWindowSpec MakeSpec()
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = WindowId;
	// No title bar: the top row holds the container and its packs; Close at its right is the window's own.
	Spec.Title = FString();
	Spec.bClose = false;
	Spec.bPin = false;
	Spec.bSnaps = true;
	// 2026-11-30 (gvbz, audit): it opens 18 pack places wide (900); the width can be dragged wider by whole slots (42), never narrower
	// than the default.
	Spec.Resize = EPersonalUIResize::LeftRight;
	Spec.DefaultInsideCss = FVector2D(DefaultWidthCss, 138.0);
	Spec.MinInsideCss = Spec.DefaultInsideCss;
	Spec.SnapInsidePx = [](int32 Step, int32 Axis, int32 WantedPx)
	{
		if (Axis != 0)
		{
			return WantedPx;
		}
		const int32 Base = PersonalUISizes::CssPx(DefaultWidthCss, Step), Pitch = FMath::Max(1, PersonalUISizes::CssPx(42.f, Step));
		return Base + FMath::Max(0, FMath::RoundToInt(float(WantedPx - Base) / float(Pitch))) * Pitch;
	};
	// Retail's loot window: at the middle of the screen, low.
	Spec.DefaultPlace = FVector2D(0.5, 0.72);
	Spec.OnClosed = [](const FString& Source)
	{
		if (!S().bClosingOwn)
		{
			CloseByPlayer(*Source);
		}
	};
	return Spec;
}

void Register()
{
	if (S().DropId == INDEX_NONE)
	{
		S().DropId = PersonalUIServerWindows::RegisterDropTarget(WindowId, [](FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out)
		{
			const TSharedPtr<SPersonalUILoot> C = Content();
			return C && C->TargetAt(Absolute, Out);
		});
	}
}

void Unregister()
{
	if (S().DropId != INDEX_NONE)
	{
		PersonalUIServerWindows::UnregisterDropTarget(S().DropId);
		S().DropId = INDEX_NONE;
	}
}

void Reset()
{
	FState& St = S();
	if (St.Open != 0)
	{
		PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
	}
	St.Open = 0;
	St.Selection.Clear();
	if (PersonalUIWindows::IsOpen(WindowId))
	{
		St.bClosingOwn = true;
		PersonalUIWindows::Close(WindowId, TEXT("reset"));
		St.bClosingOwn = false;
	}
}

void Tick(float DeltaTime)
{
	FState& St = S();
	const int32 Container = FPersonalNewInterface::IsActive() || St.TestSource.IsSet() ? (Src().Container ? Src().Container() : 0) : 0;
	if (Container != St.Open)
	{
		if (St.Open != 0 && Container == 0)
		{
			// Retail closed it (the server, walking away, a vendor or trade opening: the groundwork tells the server then).
			St.Open = 0;
			St.Selection.Clear();
			PersonalUIServerWindows::OnCursorWindowClosed(WindowId);
			St.bClosingOwn = true;
			PersonalUIWindows::Close(WindowId, TEXT("retail"));
			St.bClosingOwn = false;
			Log(TEXT("closed (retail's state)"));
			return;
		}
		const bool bWasOpen = St.Open != 0;
		St.Open = Container;
		St.Selection.Clear();
		if (PersonalUIWindows::HasLayer() || St.TestSource.IsSet())
		{
			OpenWindow();
		}
		if (!bWasOpen)
		{
			PersonalUIServerWindows::OnCursorWindowOpened(WindowId);
		}
		Log(FString::Printf(TEXT("opened 0x%08X"), uint32(Container)));
	}
	if (St.Open != 0)
	{
		// Items gone (picked up, the pack switched) leave the selection.
		TSet<int32> Here(RowItems());
		if (St.Selection.Retain(Here))
		{
			Redraw();
		}
	}
}

FString Describe()
{
	const FState& St = S();
	if (St.Open == 0)
	{
		return TEXT("loot closed");
	}
	const int32 Shown = Src().Shown ? Src().Shown() : 0;
	TArray<FString> Sel;
	for (const int32 Guid : St.Selection.Get())
	{
		Sel.Add(FString::Printf(TEXT("0x%08X"), uint32(Guid)));
	}
	return FString::Printf(TEXT("loot open: 0x%08X showing 0x%08X, %d items, %d packs, selected [%s]"), uint32(St.Open), uint32(Shown), RowItems().Num(),
		Src().Packs ? Src().Packs(St.Open).Num() : 0, *FString::Join(Sel, TEXT(", ")));
}

namespace
{
	int32 Arg(const TArray<FString>& Args, int32 I)
	{
		return Args.IsValidIndex(I) ? FCString::Strtoi(*Args[I], nullptr, 0) : 0;
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Loot"),
		TEXT("New interface, stage G: the loot window. log; select <n> [ctrl] [shift] (a click on the nth item, 1 the first); double <n>; "
			"menu <n> (a right click); row <Examine|LootSelected|LootAll|MoveToPack> [pack n] (the menu's row; Move to Pack: the nth of its packs, "
			"1 the Main pack); pack <n> (a click on the top row's nth place: 0 the container); close (its Close); where <item n|pack n|close|box> "
			"(the piece's middle on the screen, desktop pixels, for a real click or drag)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString(TEXT("log"));
			const TArray<int32> Row = RowItems();
			auto ItemAt = [&Row](int32 N) { return Row.IsValidIndex(N - 1) ? Row[N - 1] : 0; };
			if (Verb == TEXT("select"))
			{
				const bool bCtrl = Args.Contains(TEXT("ctrl")), bShift = Args.Contains(TEXT("shift"));
				const int32 Guid = ItemAt(Arg(Args, 1));
				ItemPressed(Guid, bCtrl, bShift);
				ItemClicked(Guid, bCtrl, bShift);
			}
			else if (Verb == TEXT("double"))
			{
				ItemDoubleClicked(ItemAt(Arg(Args, 1)));
			}
			else if (Verb == TEXT("menu"))
			{
				const int32 Guid = ItemAt(Arg(Args, 1));
				if (const TSharedPtr<SPersonalUILoot> C = Content())
				{
					const TSharedPtr<SPersonalUIItemSlot> Slot = C->FindItemSlot(Guid);
					const FVector2D At = Slot ? FVector2D(Slot->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f))) : FVector2D::ZeroVector;
					C->OpenMenu(Guid, At);
				}
			}
			else if (Verb == TEXT("row") && Args.Num() > 1)
			{
				const FString Name = Args[1].ToLower();
				const ERow R = Name == TEXT("examine") ? ERow::Examine : Name == TEXT("lootselected") ? ERow::LootSelected : Name == TEXT("lootall") ? ERow::LootAll : ERow::MoveToPack;
				const TArray<TPair<int32, FString>> Targets = MoveTargets();
				const int32 N = Arg(Args, 2);
				PickRow(R, Targets.IsValidIndex(N - 1) ? Targets[N - 1].Key : 0);
			}
			else if (Verb == TEXT("pack"))
			{
				const int32 N = Arg(Args, 1);
				const int32 Open = S().Open;
				const TArray<int32> Packs = Src().Packs ? Src().Packs(Open) : TArray<int32>();
				PackClicked(N == 0 ? Open : (Packs.IsValidIndex(N - 1) ? Packs[N - 1] : 0));
			}
			else if (Verb == TEXT("close"))
			{
				CloseByPlayer(TEXT("console"));
			}
			else if (Verb == TEXT("where"))
			{
				const TSharedPtr<SPersonalUILoot> C = Content();
				const FString What = Args.IsValidIndex(1) ? Args[1].ToLower() : FString();
				const int32 N = Arg(Args, 2);
				TSharedPtr<SWidget> Piece;
				if (C)
				{
					Piece = What == TEXT("item") ? StaticCastSharedPtr<SWidget>(C->GetItemSlot(N - 1)) : What == TEXT("pack") ? StaticCastSharedPtr<SWidget>(N == 0 ? C->GetContainerSlot() : C->GetPackSlot(N - 1))
						: What == TEXT("close") ? StaticCastSharedPtr<SWidget>(C->GetCloseButton()) : C->GetItemBox();
				}
				if (Piece)
				{
					const FVector2D At = FVector2D(Piece->GetPaintSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2f(0.5f, 0.5f)));
					Log(FString::Printf(TEXT("(console): where %s %d: %.0f %.0f"), *What, N, At.X, At.Y));
				}
				else
				{
					Log(FString::Printf(TEXT("(console): where %s %d: not shown"), *What, N));
				}
			}
			Log(TEXT("(console): ") + Describe());
		}));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

void SPersonalUILoot::Construct(const FArguments& InArgs)
{
	ForceLook = InArgs._ForceLook;
	ForceThumbCss = InArgs._ForceThumbCss;
	Build();
}

TSharedPtr<SPersonalUILoot> SPersonalUILoot::FindIn(const TSharedPtr<SWidget>& Content)
{
	if (!Content)
	{
		return nullptr;
	}
	if (Content->GetType() == FName(TEXT("SPersonalUILoot")))
	{
		return StaticCastSharedPtr<SPersonalUILoot>(Content);
	}
	FChildren* Children = Content->GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (const TSharedPtr<SPersonalUILoot> Found = FindIn(Children->GetChildAt(I)))
		{
			return Found;
		}
	}
	return nullptr;
}

TSharedPtr<SPersonalUIItemSlot> SPersonalUILoot::FindItemSlot(int32 Guid) const
{
	const int32 I = ItemGuids.IndexOfByKey(Guid);
	return I != INDEX_NONE && ItemSlots.IsValidIndex(I) ? ItemSlots[I] : nullptr;
}

FString SPersonalUILoot::ShapeNow() const
{
	using namespace PersonalUILoot;
	const FSource& Source = Src();
	const int32 Container = Source.Container ? Source.Container() : 0;
	const int32 Shown = Source.Shown ? Source.Shown() : 0;
	FString Shape = FString::Printf(TEXT("%d|%d|%d|%d"), Container, Shown, PersonalUIScale::Step(), PackOffset);
	auto AddObj = [&Shape, &Source](int32 Guid)
	{
		FACEWorldObject Obj;
		if (Source.Object && Source.Object(Guid, Obj))
		{
			const FPersonalUIBackpackItem I = PersonalUIBackpack::ItemFromObject(Obj);
			Shape += FString::Printf(TEXT("|%d:%d:%d:%d:%d"), Guid, I.IconId, I.Count, I.OverlayId, I.Effects);
		}
		else
		{
			Shape += FString::Printf(TEXT("|%d"), Guid);
		}
	};
	if (Source.Packs)
	{
		for (const int32 P : Source.Packs(Container))
		{
			AddObj(P);
		}
	}
	Shape += TEXT("|items");
	for (const int32 I : RowItems())
	{
		AddObj(I);
	}
	return Shape;
}

void SPersonalUILoot::Refresh(bool bForce)
{
	const FString Shape = ShapeNow();
	if (bForce || Shape != BuiltShape || PersonalUIScale::Step() != BuiltStep)
	{
		Build();
	}
}

void SPersonalUILoot::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// 2026-11-30: the window dragged wider gives more whole slots: built again at that width.
	const int32 Step = PersonalUIScale::Step();
	const int32 Width = PersonalUIPaint::SizePx(AllottedGeometry).X;
	const int32 Pitch = FMath::Max(1, PersonalUILootData::Css(42.f, Step));
	const int32 Extra = Width > 0 ? FMath::Max(0, (Width - PersonalUILootData::Css(PersonalUILoot::DefaultWidthCss, Step) + Pitch / 2) / Pitch) : ExtraSlots;
	if (Extra != ExtraSlots)
	{
		ExtraSlots = Extra;
		Refresh(true);
		return;
	}
	Refresh();
}

int32 SPersonalUILoot::VisiblePackPlaces() const
{
	return PersonalUILootData::VisiblePackPlaces + ExtraSlots;
}

void SPersonalUILoot::SetOffsetPx(float Px)
{
	OffsetPx = FMath::Clamp(Px, 0.f, float(FMath::Max(0, ContentPx - ViewPx)));
}

void SPersonalUILoot::SetPackOffset(int32 Offset)
{
	const int32 Clamped = FMath::Clamp(Offset, 0, FMath::Max(0, PackPlaces - VisiblePackPlaces()));
	if (Clamped != PackOffset)
	{
		PackOffset = Clamped;
		Refresh(true);
	}
}

FReply SPersonalUILoot::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const int32 Step = PersonalUIScale::Step();
	// Server windows run 2: over the packs' row (above the item box), one place a notch, as retail's arrows.
	const FVector2D Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()) * MyGeometry.Scale;
	if (Local.Y < double(PersonalUILootData::Css(62.f, Step)) && PackPlaces > VisiblePackPlaces())
	{
		SetPackOffset(PackOffset - FMath::RoundToInt(FMath::Sign(MouseEvent.GetWheelDelta())));
		return FReply::Handled();
	}
	// Retail's wheel over the loot window: three slots a notch.
	if (ContentPx > ViewPx)
	{
		SetOffsetPx(OffsetPx - MouseEvent.GetWheelDelta() * float(3 * PersonalUILootData::Css(42.f, Step)));
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SPersonalUILoot::OpenMenu(int32 Guid, FVector2D AbsoluteAt)
{
	if (!Anchor || Guid == 0)
	{
		return;
	}
	const TArray<FPersonalUIMenuItem> Items = PersonalUILoot::MenuFor(Guid);
	const TWeakPtr<SPersonalUIPopupAnchor> WeakAnchor = Anchor;
	Anchor->Open(SNew(SPersonalUIMenu).Items(Items).OnClose(FSimpleDelegate::CreateLambda([WeakAnchor]
	{
		if (const TSharedPtr<SPersonalUIPopupAnchor> A = WeakAnchor.Pin())
		{
			A->Close();
		}
	})), AbsoluteAt, true);
	Invalidate(EInvalidateWidgetReason::Paint);
}

bool SPersonalUILoot::TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const
{
	using namespace PersonalUIBackpack;
	Out = FDropTarget();
	if (!GetPaintSpaceGeometry().IsUnderLocation(Absolute))
	{
		return false;
	}
	const int32 Shown = PersonalUILoot::Src().Shown ? PersonalUILoot::Src().Shown() : 0;
	auto Mark = [&Out, Absolute](int32 Container)
	{
		Out.Kind = EDropKind::Retail;
		Out.RetailKind = ERetailKind::Container;
		Out.Container = Container;
		Out.Point = Absolute;
		Out.bOwnWindow = true;
	};
	// A side pack's slot: into that pack; the container's slot or the item box: into the pack shown.
	for (int32 I = 0; I < PackSlots.Num(); ++I)
	{
		if (PackGuids.IsValidIndex(I) && PackGuids[I] != 0 && PackSlots[I] && PackSlots[I]->GetPaintSpaceGeometry().IsUnderLocation(Absolute))
		{
			Mark(PackGuids[I]);
			return true;
		}
	}
	if ((ContainerSlot && ContainerSlot->GetPaintSpaceGeometry().IsUnderLocation(Absolute)) || (ItemBox && ItemBox->GetPaintSpaceGeometry().IsUnderLocation(Absolute)))
	{
		if (Shown != 0)
		{
			Mark(ContainerSlot && ContainerSlot->GetPaintSpaceGeometry().IsUnderLocation(Absolute) ? PersonalUILoot::Src().Container() : Shown);
		}
	}
	return true;
}

void SPersonalUILoot::Build()
{
	using namespace PersonalUILoot;
	using namespace PersonalUIBackpack;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	BuiltShape = ShapeNow();
	const FSource& Source = Src();
	const int32 Container = Source.Container ? Source.Container() : 0;
	const int32 Shown = Source.Shown ? Source.Shown() : 0;
	const FPersonalUIBackpackArt Art = ArtNow();
	const int32 SlotPx = PersonalUISizes::Px(PersonalUISizes::ESize::ItemSlot, Step);
	const int32 Pitch = Css(42.f, Step);
	ContainerSlot.Reset();
	PackSlots.Reset();
	PackGuids.Reset();
	ItemSlots.Reset();
	ItemGuids.Reset();
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	// 2026-11-30: the whole slots the window was dragged wider by move Close and the item box's right edge, and show more pack places.
	const int32 ExtraPx = ExtraSlots * Pitch;
	Canvas->SetSizePx(FIntPoint(Css(DefaultWidthCss, Step) + ExtraPx, Css(138.f, Step)));
	const TWeakPtr<SPersonalUILoot> Weak = SharedThis(this);

	auto IconsOf = [&Art, &Source](int32 Guid, FPersonalUIBackpackItem& OutItem) -> FPersonalUIBackpackIcons
	{
		FACEWorldObject Obj;
		if (!Source.Object || !Source.Object(Guid, Obj))
		{
			return FPersonalUIBackpackIcons();
		}
		OutItem = ItemFromObject(Obj);
		return Art.Item ? Art.Item(OutItem) : FPersonalUIBackpackIcons();
	};

	// The container's slot at 14,12; a click shows the container itself (its marker while it shows).
	{
		FPersonalUIBackpackItem Item;
		const FPersonalUIBackpackIcons Icons = IconsOf(Container, Item);
		// Audit fixes 2 (gvbz, 2026-11-30): no tooltip on the container's picture.
		SAssignNew(ContainerSlot, SPersonalUIItemSlot).Kind(EPersonalUISlotKind::Filled).Icon(Icons.Icon).IconUnder(Icons.Under).ForceLook(ForceLook)
			.bSelected_Lambda([Container] { return Src().Shown && Src().Shown() == Container; })
			.OnClicked(FSimpleDelegate::CreateLambda([Container] { PackClicked(Container); }));
		Canvas->Add(ContainerSlot.ToSharedRef(), FIntRect(Css(14.f, Step), Css(12.f, Step), Css(14.f, Step) + SlotPx, Css(12.f, Step) + SlotPx));
	}
	// The side packs from 68 (42 apart). Server windows run 2, as retail (UACEUIGameplayBinder::RefreshExternalContainerOverlays): the
	// container's places are max(its packs, its ContainersCapacity), its packs and one more when the capacity is negative; packs first,
	// the rest empty; nothing past them. Retail shows 15 at a time with arrows; here the 18 that fit, the wheel over the row scrolls.
	{
		FACEWorldObject ContObj;
		const bool bObj = Source.Object && Source.Object(Container, ContObj);
		const TArray<int32> Packs = Source.Packs ? Source.Packs(Container) : TArray<int32>();
		const int32 Capacity = bObj ? (ContObj.ContainersCapacity < 0 ? Packs.Num() + 1 : ContObj.ContainersCapacity) : 0;
		PackPlaces = FMath::Max(Packs.Num(), Capacity);
		PackOffset = FMath::Clamp(PackOffset, 0, FMath::Max(0, PackPlaces - VisiblePackPlaces()));
		const int32 Places = FMath::Min(VisiblePackPlaces(), PackPlaces - PackOffset);
		for (int32 I = 0; I < Places; ++I)
		{
			const int32 Pack = Packs.IsValidIndex(I + PackOffset) ? Packs[I + PackOffset] : 0;
			FPersonalUIBackpackItem Item;
			const FPersonalUIBackpackIcons Icons = Pack ? IconsOf(Pack, Item) : FPersonalUIBackpackIcons();
			TSharedRef<SPersonalUIItemSlot> Slot = SNew(SPersonalUIItemSlot).Kind(Pack ? EPersonalUISlotKind::Filled : EPersonalUISlotKind::Empty)
				.Icon(Pack ? Icons.Icon : (Art.EmptyPack ? Art.EmptyPack() : nullptr)).IconUnder(Icons.Under).ForceLook(ForceLook)
				// Audit fixes 2: no tooltip on an empty pack place (a pack keeps its own).
				.TooltipTitle(Pack ? FText::FromString(Item.Tip) : FText::GetEmpty())
				.bSelected_Lambda([Pack] { return Pack != 0 && Src().Shown && Src().Shown() == Pack; })
				.bDropTarget_Lambda([Pack]
				{
					const FDropTarget T = PersonalUIBackpack::DragTarget();
					return Pack != 0 && T.bOwnWindow && T.Container == Pack;
				})
				.OnClicked(FSimpleDelegate::CreateLambda([Pack] { PackClicked(Pack); }));
			const int32 X = Css(68.f, Step) + Pitch * I;
			Canvas->Add(Slot, FIntRect(X, Css(12.f, Step), X + SlotPx, Css(12.f, Step) + SlotPx));
			PackSlots.Add(Slot);
			PackGuids.Add(Pack);
		}
	}
	// Close (24) at 862,12.
	{
		SAssignNew(CloseButton, SPersonalUIWindowButton).Kind(EPersonalUIWindowButton::Close).ForceLook(ForceLook)
			.OnClicked(FSimpleDelegate::CreateLambda([] { CloseByPlayer(TEXT("close")); }));
		const int32 B = PersonalUISizes::Px(PersonalUISizes::ESize::WindowButton, Step);
		Canvas->Add(CloseButton.ToSharedRef(), FIntRect(Css(862.f, Step) + ExtraPx, Css(12.f, Step), Css(862.f, Step) + ExtraPx + B, Css(12.f, Step) + B));
	}
	// The item box at 14,62, 872 by 62: the slots at 4,4 in it (42 apart), the bar along its foot (14).
	{
		const FIntRect BoxRect(Css(14.f, Step), Css(62.f, Step), Css(886.f, Step) + ExtraPx, Css(124.f, Step));
		TSharedRef<SWidget> Box = SNew(PersonalUILootData::SPersonalUILootBox);
		Canvas->Add(Box, BoxRect);
		ItemBox = Box;
		const TArray<int32> Items = RowItems();
		FACEWorldObject ShownObj;
		const int32 Capacity = Source.Object && Source.Object(Shown, ShownObj) ? FMath::Clamp(ShownObj.ItemsCapacity, 1, 120) : 1;
		const int32 Count = FMath::Max(Capacity, Items.Num());
		SAssignNew(RowCanvas, SPersonalUIPxCanvas);
		ContentPx = Pitch * Count - Css(2.f, Step);
		RowCanvas->SetSizePx(FIntPoint(ContentPx, SlotPx));
		for (int32 I = 0; I < Count; ++I)
		{
			const int32 Guid = Items.IsValidIndex(I) ? Items[I] : 0;
			FPersonalUIBackpackItem Item;
			const FPersonalUIBackpackIcons Icons = Guid ? IconsOf(Guid, Item) : FPersonalUIBackpackIcons();
			SPersonalUIItemSlot::FArguments Args;
			Args.Kind(Guid ? EPersonalUISlotKind::Filled : EPersonalUISlotKind::Empty).Icon(Icons.Icon).IconUnder(Icons.Under).ForceLook(ForceLook)
				.Count(Item.Count > 1 ? Item.Count : 0);
			if (Guid)
			{
				Args.TooltipTitle(FText::FromString(Item.Tip))
					.HoverItem(Guid)
					.bSelected_Lambda([Guid] { return PersonalUILoot::Selection().IsSelected(Guid); })
					.OnPressed(FOnPersonalUIPoint::CreateLambda([Guid](FVector2D)
					{
						bool bCtrl = false, bShift = false;
						Modifiers(bCtrl, bShift);
						PersonalUILoot::ItemPressed(Guid, bCtrl, bShift);
					}))
					.OnClicked(FSimpleDelegate::CreateLambda([Guid]
					{
						bool bCtrl = false, bShift = false;
						Modifiers(bCtrl, bShift);
						PersonalUILoot::ItemClicked(Guid, bCtrl, bShift);
					}))
					.OnDoubleClicked(FSimpleDelegate::CreateLambda([Guid] { PersonalUILoot::ItemDoubleClicked(Guid); }))
					.OnRightClicked(FOnPersonalUIPoint::CreateLambda([Weak, Guid](FVector2D At)
					{
						if (const TSharedPtr<SPersonalUILoot> L = Weak.Pin())
						{
							L->OpenMenu(Guid, At);
						}
					}))
					.OnDragBegun(FOnPersonalUIPoint::CreateLambda([Guid](FVector2D At) { PersonalUILoot::BeginDrag(Guid, At); }));
			}
			TSharedRef<SPersonalUIItemSlot> Slot = SArgumentNew(Args, SPersonalUIItemSlot);
			RowCanvas->Add(Slot, FIntRect(Pitch * I, 0, Pitch * I + SlotPx, SlotPx));
			ItemSlots.Add(Slot);
			ItemGuids.Add(Guid);
		}
		const FIntRect View(BoxRect.Min.X + Css(4.f, Step), BoxRect.Min.Y + Css(4.f, Step), BoxRect.Max.X - Css(4.f, Step), BoxRect.Min.Y + Css(4.f, Step) + SlotPx);
		ViewPx = View.Width();
		SetOffsetPx(OffsetPx);
		TSharedRef<SWidget> Clip = SNew(PersonalUILootData::SPersonalUILootClip).OffsetPx_Lambda([Weak]
		{
			const TSharedPtr<SPersonalUILoot> L = Weak.Pin();
			return L ? L->GetOffsetPx() : 0.f;
		})[RowCanvas.ToSharedRef()];
		RowClip = Clip;
		Canvas->Add(Clip, View);
		const int32 BarH = SPersonalUIScrollbar::ThicknessPx();
		// Audit fixes 2: the chain bar.
		SAssignNew(Bar, SPersonalUIScrollbar).bChain(true).bHorizontal(true).StepSize(float(Pitch)).ForceLook(ForceLook).ForceThumbCss(ForceThumbCss)
			.Offset_Lambda([Weak] { const TSharedPtr<SPersonalUILoot> L = Weak.Pin(); return L ? L->GetOffsetPx() : 0.f; })
			.ViewSize_Lambda([Weak] { const TSharedPtr<SPersonalUILoot> L = Weak.Pin(); return L ? float(L->ViewPx) : 1.f; })
			.ContentSize_Lambda([Weak] { const TSharedPtr<SPersonalUILoot> L = Weak.Pin(); return L ? float(FMath::Max(L->ContentPx, L->ViewPx)) : 1.f; })
			.OnScrolled(FOnPersonalUIValue::CreateLambda([Weak](float Value)
			{
				if (const TSharedPtr<SPersonalUILoot> L = Weak.Pin())
				{
					L->SetOffsetPx(Value);
				}
			}));
		Canvas->Add(Bar.ToSharedRef(), FIntRect(BoxRect.Min.X, BoxRect.Max.Y - BarH, BoxRect.Max.X, BoxRect.Max.Y));
	}
	SAssignNew(Anchor, SPersonalUIPopupAnchor)[Canvas.ToSharedRef()];
	ChildSlot[Anchor.ToSharedRef()];
}
