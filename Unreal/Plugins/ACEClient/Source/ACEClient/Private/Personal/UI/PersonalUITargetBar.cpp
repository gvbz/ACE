#include "Personal/UI/PersonalUITargetBar.h"
#include "Personal/UI/PersonalUIDefaultLayout.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackActions.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISplitWindow.h"
#include "Personal/UI/PersonalUITargetToolbar.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIBackpackSlots.h"
#include "ACEClientSubsystem.h"
#include "ACEPlayerController.h"
#include "Engine/World.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACERetailObjectNames.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Layout/ArrangedChildren.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SPanel.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUISizes::ESize;
using PersonalUISizes::EText;
using PersonalUIScale::Units;

namespace PersonalUITargetBarData
{
	int32 TbCss(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The name: bold 13/17. */
	PersonalUIFonts::FSpec TbNameSpec()
	{
		return {true, 13.f, 17.f, 0.f};
	}

	/** The number field: 13 px. */
	PersonalUIFonts::FSpec TbNumberSpec()
	{
		return {false, 13.f, 17.f, 0.f};
	}

	/** The Split button's label: 12/16 in the button's font. */
	FSlateFontInfo TbLabelFont()
	{
		FSlateFontInfo Font = FPersonalUIStyle::Get().Font(EText::Button);
		Font.Size = 12.f * 0.75f;
		return Font;
	}

	/** The places of the pieces, pixels from the bar's top left. */
	struct FTbLayoutPx
	{
		FIntPoint Size = FIntPoint::ZeroValue;
		FIntRect Name;
		/** The name's line box (the text's capitals are centered in it). */
		FIntRect NameLine;
		FIntRect Split;
		FIntRect Close;
		FIntRect Slider;
		FIntRect Number;
	};

	int32 TbLabelWidthPx(int32 Step)
	{
		float Text = 26.f * Step / 100.f;
		if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
		{
			Text = float(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(FText::FromString(TEXT("Split")), TbLabelFont(), Step / 100.f).X);
		}
		return FMath::CeilToInt(Text - 0.01f);
	}

	FTbLayoutPx TbLayoutFor(PersonalUITargetBar::EForm Form, int32 Step)
	{
		using PersonalUITargetBar::EForm;
		FTbLayoutPx L;
		L.Size = PersonalUITargetBar::SizePx(Form, Step);
		const int32 F = TbCss(2.f, Step);
		const int32 Pad = TbCss(1.5f, Step);
		if (Form == EForm::Split)
		{
			// Two rows of 28 css px. Top: the name from 8 css px, Split and the close box at the right, 4 apart and 4 from the edge.
			const int32 Row0 = F + Pad, Row1 = Row0 + TbCss(28.f, Step);
			const int32 Box = TbCss(20.f, Step);
			const int32 Right = L.Size.X - F - TbCss(4.f, Step);
			L.Close = FIntRect(Right - Box, Row0 + TbCss(4.f, Step), Right, Row0 + TbCss(4.f, Step) + Box);
			// The label, 10 css px of padding and the button's 3 css px border at each side.
			const int32 SplitW = TbLabelWidthPx(Step) + 2 * TbCss(10.f, Step) + 2 * TbCss(3.f, Step);
			L.Split = FIntRect(L.Close.Min.X - TbCss(4.f, Step) - SplitW, L.Close.Min.Y, L.Close.Min.X - TbCss(4.f, Step), L.Close.Max.Y);
			const int32 Line = TbCss(17.f, Step);
			const int32 NameTop = Row0 + (TbCss(28.f, Step) - Line) / 2;
			L.Name = FIntRect(F + TbCss(8.f, Step), NameTop, L.Split.Min.X - TbCss(4.f, Step), NameTop + Line);
			L.NameLine = L.Name;
			// Bottom: the slider, 8 css px, the number field (54 by 22) 8 from the right.
			const int32 FieldTop = Row1 + (TbCss(28.f, Step) - TbCss(22.f, Step)) / 2;
			const int32 NumberRight = L.Size.X - F - TbCss(8.f, Step);
			L.Number = FIntRect(NumberRight - TbCss(54.f, Step), FieldTop, NumberRight, FieldTop + TbCss(22.f, Step));
			L.Slider = FIntRect(F + TbCss(8.f, Step), FieldTop, L.Number.Min.X - TbCss(8.f, Step), FieldTop + TbCss(22.f, Step));
			return L;
		}
		// 2026-11-28: the bar itself is SPersonalUITargetToolbar; this widget is only the split window.
		return L;
	}
}

// The helpers above are used inside each function (a file-wide using would reach the files a unity build puts after this one).

// ---------------------------------------------------------------------------------------------------------------------------
// The Split button and the close box

void SPersonalUISplitButton::Construct(const FArguments& InArgs)
{
	using namespace PersonalUITargetBarData;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
	const int32 Step = PersonalUIScale::Step();
	const int32 H = TbCss(20.f, Step);
	const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(H), TbLabelFont(), Step, 1.f);
	const int32 Shift = TbCss(1.f, Step);
	ChildSlot
	[
		SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, Units(Top), 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Split")))
			.Font(TbLabelFont())
			.ColorAndOpacity_Lambda([this] { return FSlateColor(CanAct() ? FLinearColor(FColor(0xF9, 0xF9, 0xF3)) : PersonalUIText::InkDisabled()); })
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor::Black)
			.RenderTransform_Lambda([this, Shift]
			{
				return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2f(0.f, GetLook() == EPersonalUIPressLook::Held ? float(Shift) : 0.f)));
			})
		]
	];
}

FName SPersonalUISplitButton::GetPieceName() const
{
	using namespace PersonalUITargetBarData;
	if (!CanAct())
	{
		using namespace PersonalUITargetBarData;
		return TEXT("targetbar_split_disabled");
	}
	const EPersonalUIPressLook Look = GetLook();
	return Look == EPersonalUIPressLook::Hover ? TEXT("targetbar_split_hover") : Look == EPersonalUIPressLook::Held ? TEXT("targetbar_split_pressed") : TEXT("targetbar_split");
}

int32 SPersonalUISplitButton::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	using namespace PersonalUITargetBarData;
	const FIntPoint Size = PersonalUIPaint::SizePx(G);
	PersonalUIControlsData::PaintBox(Out, Layer, G, GetPieceName(), 0, 0, Size.X, Size.Y);
	return SCompoundWidget::OnPaint(Args, G, Culling, Out, Layer + 1, Style, bParentEnabled);
}

bool SPersonalUISplitButton::CanActNow() const
{
	using namespace PersonalUITargetBarData;
	return PersonalUISplitWindow::CanSplit();
}

void SPersonalUICloseBox::Construct(const FArguments& InArgs)
{
	using namespace PersonalUITargetBarData;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
}

FName SPersonalUICloseBox::GetPieceName() const
{
	using namespace PersonalUITargetBarData;
	const EPersonalUIPressLook Look = GetLook();
	return Look == EPersonalUIPressLook::Hover ? TEXT("targetbar_close_hover") : Look == EPersonalUIPressLook::Held ? TEXT("targetbar_close_held") : TEXT("targetbar_close");
}

int32 SPersonalUICloseBox::OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer,
	const FWidgetStyle& Style, bool bParentEnabled) const
{
	using namespace PersonalUITargetBarData;
	const FIntPoint Size = PersonalUIPaint::SizePx(G);
	PersonalUIControlsData::PaintImage(Out, Layer, G, GetPieceName(), 0, 0, Size.X, Size.Y);
	return Layer + 1;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Rules

namespace PersonalUITargetBar
{
const TCHAR* FormName(EForm Form)
{
	using namespace PersonalUITargetBarData;
	switch (Form)
	{
		using namespace PersonalUITargetBarData;
	case EForm::Bar: return TEXT("bar");
	case EForm::Split: return TEXT("split box");
	default: return TEXT("hidden");
	}
}

int32 StartQuantity(int32 Stack)
{
	using namespace PersonalUITargetBarData;
	return ClampQuantity(Stack / 2, Stack);
}

int32 ClampQuantity(int32 Quantity, int32 Stack)
{
	using namespace PersonalUITargetBarData;
	return FMath::Clamp(Quantity, 1, FMath::Max(1, Stack - 1));
}

int32 ParseQuantity(const FString& Text, int32 Stack, int32 Last)
{
	using namespace PersonalUITargetBarData;
	const FString Trimmed = Text.TrimStartAndEnd().Replace(TEXT(","), TEXT(""));
	if (Trimmed.IsEmpty() || !Trimmed.IsNumeric() || Trimmed.Contains(TEXT(".")))
	{
		using namespace PersonalUITargetBarData;
		return ClampQuantity(Last, Stack);
	}
	const int64 Value = FCString::Atoi64(*Trimmed);
	return ClampQuantity(int32(FMath::Clamp<int64>(Value, MIN_int32 / 2, MAX_int32 / 2)), Stack);
}

FSplitPlace SplitPlace(const FPersonalUIBackpackSnapshot& Snapshot, int32 Stack)
{
	using namespace PersonalUITargetBarData;
	FSplitPlace Out;
	const PersonalUIBackpack::FItemPlace Place = PersonalUIBackpack::FindItem(Snapshot, Stack);
	if (!Place.IsValid() || Place.IsWorn())
	{
		using namespace PersonalUITargetBarData;
		return Out;
	}
	// A pack's items have no gaps: its first empty slot after the original is its end.
	if (const FPersonalUIBackpackPack* Pack = Snapshot.FindPack(Place.Pack); Pack && Pack->Items.Num() < Pack->Slots)
	{
		using namespace PersonalUITargetBarData;
		Out.Pack = Pack->Guid;
		Out.Placement = Pack->Items.Num();
		return Out;
	}
	for (const FPersonalUIBackpackPack& Pack : Snapshot.Packs)
	{
		using namespace PersonalUITargetBarData;
		if (Pack.bMain && Pack.Items.Num() < Pack.Slots)
		{
			using namespace PersonalUITargetBarData;
			Out.Pack = Pack.Guid;
			Out.Placement = Pack.Items.Num();
		}
	}
	return Out;
}

FIntPoint SizePx(EForm Form, int32 Step)
{
	using namespace PersonalUITargetBarData;
	switch (Form)
	{
		using namespace PersonalUITargetBarData;
	case EForm::Split:
		return FIntPoint(TbCss(294.f, Step), TbCss(63.f, Step));
	case EForm::Bar:
		return PersonalUITargetToolbar::SizePx(Step);
	default:
		return FIntPoint::ZeroValue;
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// State

namespace
{
	const TCHAR* const SaveId = TEXT("TargetBar");

	struct FState
	{
		TFunction<UACEClientSubsystem*()> ClientSource;
		TOptional<FPersonalUITargetSelection> TestSelection;
		TSharedPtr<SPersonalUITargetToolbar> BarWidget;
		/** Stage D5 1b: the place while it is dragged (its share of the room left), saved when the drag ends. */
		TOptional<FVector2D> LivePlace;
		int32 Saves = 0;
		TSharedPtr<SWidget> HostRoot;
		TWeakPtr<SConstraintCanvas> Layer;
		EForm LastForm = EForm::Hidden;
		int32 LastGuid = 0;
		/** Tests: the bar is a place the windows snap to without being on the layer. */
		bool bSnapTargetForTests = false;
	};

	FState& State()
	{
		using namespace PersonalUITargetBarData;
		static FState S;
		return S;
	}

	void Log(const FString& Text)
	{
		using namespace PersonalUITargetBarData;
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: target bar %s"), *Text);
	}

	void RefreshBar()
	{
		using namespace PersonalUITargetBarData;
		if (State().BarWidget)
		{
			using namespace PersonalUITargetBarData;
			State().BarWidget->Refresh();
		}
	}

	/** The bar's piece over the whole screen: the bar at its place (desk pixels), nothing else takes a press. */
	class STargetBarHost : public SPanel
	{
	public:
		SLATE_BEGIN_ARGS(STargetBarHost) {}
		SLATE_END_ARGS()

		STargetBarHost() : Children(this) {}
		void Construct(const FArguments&, const TSharedRef<SPersonalUITargetToolbar>& InBar)
		{
			using namespace PersonalUITargetBarData;
			SetVisibility(EVisibility::SelfHitTestInvisible);
			Bar = InBar;
			Children.Add(InBar);
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			using namespace PersonalUITargetBarData;
			SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
			// A hidden bar is not painted, so it does not tick: the host keeps it up to date.
			if (Bar)
			{
				Bar->Sync();
			}
		}

		virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override
		{
			using namespace PersonalUITargetBarData;
			if (!Bar || Form() == EForm::Hidden || !ArrangedChildren.Accepts(Bar->GetVisibility()))
			{
				return;
			}
			const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
			const FIntRect R = RectPx(Form());
			ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Bar.ToSharedRef(), FVector2D(R.Min) / Scale, FVector2D(R.Size()) / Scale));
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual FChildren* GetChildren() override { return &Children; }

	private:
		TSlotlessChildren<SWidget> Children;
		TSharedPtr<SPersonalUITargetToolbar> Bar;
	};
}

void SetClientSource(TFunction<UACEClientSubsystem*()> Source)
{
	using namespace PersonalUITargetBarData;
	State().ClientSource = MoveTemp(Source);
	if (!State().ClientSource)
	{
		using namespace PersonalUITargetBarData;
		Reset();
	}
}

UACEClientSubsystem* Client()
{
	using namespace PersonalUITargetBarData;
	return State().ClientSource ? State().ClientSource() : nullptr;
}

void SetSelectionForTests(TOptional<FPersonalUITargetSelection> Selection)
{
	using namespace PersonalUITargetBarData;
	State().TestSelection = MoveTemp(Selection);
	RefreshBar();
}

FPersonalUITargetSelection Selection()
{
	using namespace PersonalUITargetBarData;
	FState& S = State();
	FPersonalUITargetSelection Out;
	if (S.TestSelection.IsSet())
	{
		using namespace PersonalUITargetBarData;
		Out = S.TestSelection.GetValue();
	}
	else if (UACEClientSubsystem* C = S.ClientSource ? S.ClientSource() : nullptr)
	{
		using namespace PersonalUITargetBarData;
		const FACESelectedObject Sel = C->GetSelectedObject();
		Out.bValid = Sel.bValid && Sel.Guid != 0;
		Out.Guid = Sel.Guid;
		Out.Name = Sel.Name;
		Out.bShowHealth = Sel.bShowHealth;
		Out.Health = Sel.HealthFraction;
		// 2026-11-28: an owned item's mana after the item mana reply, as retail's selection field shows it.
		Out.bShowMana = Sel.bShowMana;
		Out.Mana = Sel.ManaFraction;
		// The name as retail's selection bar writes it (ACERetailObjectNames, as the binder's RefreshSelectionOverlay).
		FACEWorldObject Obj;
		if (Out.bValid && C->GetWorldObject(Sel.Guid, Obj))
		{
			using namespace PersonalUITargetBarData;
			Out.Name = ACERetailObjectNames::Name(Obj);
		}
	}
	// An own item: as its tooltip (a stack with its count first).
	const PersonalUIBackpack::FItemPlace Place = PersonalUIBackpack::FindItem(PersonalUIBackpack::Current(), Out.Guid);
	if (Out.bValid && Place.IsValid() && !Place.Item->Tip.IsEmpty())
	{
		using namespace PersonalUITargetBarData;
		Out.Name = Place.Item->Tip;
	}
	Out.Health = FMath::Clamp(Out.Health, 0.f, 1.f);
	Out.Mana = FMath::Clamp(Out.Mana, 0.f, 1.f);
	return Out;
}

EForm Form()
{
	using namespace PersonalUITargetBarData;
	// 2026-11-28: always on screen while the new interface is on, with or without a selection.
	return EForm::Bar;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Place

namespace
{
	FPersonalUIDesk& Desk()
	{
		using namespace PersonalUITargetBarData;
		return PersonalUIWindows::Desk();
	}

	/**
	 * 2026-11-29: the bar's size before the target window lost its gold frame (344 by 68 inside a 2 css px frame). A place saved then
	 * (no size in its state) was a share of the room left by that size: read with it, the window keeps its top-left corner.
	 */
	FIntPoint OldBarSizePx(int32 Step)
	{
		using namespace PersonalUITargetBarData;
		return FIntPoint(TbCss(344.f, Step) + 2 * TbCss(2.f, Step), TbCss(68.f, Step) + 2 * TbCss(2.f, Step));
	}

	/** The bar's top left (its place is kept as its share of the room left on the screen). */
	FIntPoint BarTopLeft()
	{
		using namespace PersonalUITargetBarData;
		const FPersonalUIDesk& D = Desk();
		const FIntPoint Screen = D.GetScreen();
		FIntPoint V = SizePx(EForm::Bar, D.GetStep());
		const FPersonalUIWindowSaved* Saved = D.FindSaved(SaveId);
		if (!State().LivePlace.IsSet() && Saved && Saved->bHasPlace && !Saved->bHasSize)
		{
			using namespace PersonalUITargetBarData;
			V = OldBarSizePx(D.GetStep());
		}
		if (State().LivePlace.IsSet())
		{
			using namespace PersonalUITargetBarData;
			const FVector2D Live = State().LivePlace.GetValue();
			return FIntPoint(FMath::RoundToInt(Live.X * (Screen.X - V.X)), FMath::RoundToInt(Live.Y * (Screen.Y - V.Y)));
		}
		if (Saved && Saved->bHasPlace)
		{
			using namespace PersonalUITargetBarData;
			return FIntPoint(FMath::RoundToInt(Saved->Place.X * (Screen.X - V.X)), FMath::RoundToInt(Saved->Place.Y * (Screen.Y - V.Y)));
		}
		// The first time: the default layout's place (gvbz, 2026-12-16), from the right and bottom edges; without it (automation
		// tests) the top center, 12 css px under the top edge.
		if (PersonalUIDefaultLayout::IsEnabled())
		{
			return PersonalUIDefaultLayout::TargetBarAt(Screen, V, D.GetStep());
		}
		return FIntPoint((Screen.X - V.X) / 2, TbCss(12.f, D.GetStep()));
	}
}

FIntRect RectPx(EForm InForm)
{
	using namespace PersonalUITargetBarData;
	const FPersonalUIDesk& D = Desk();
	const FIntPoint Screen = D.GetScreen();
	const FIntPoint V = SizePx(EForm::Bar, D.GetStep());
	const FIntPoint Size = SizePx(InForm == EForm::Hidden ? EForm::Bar : InForm, D.GetStep());
	const FIntPoint At = BarTopLeft();
	FIntPoint Min(At.X + V.X / 2 - Size.X / 2, At.Y);
	// Kept on screen as the windows are: whole with Keep UI windows on screen, else at least a part of it.
	if (D.Options.bKeepOnScreen)
	{
		using namespace PersonalUITargetBarData;
		Min.X = FMath::Clamp(Min.X, 0, FMath::Max(0, Screen.X - Size.X));
		Min.Y = FMath::Clamp(Min.Y, 0, FMath::Max(0, Screen.Y - Size.Y));
	}
	else
	{
		const int32 Reach = FMath::Min(Size.X, TbCss(48.f, D.GetStep()));
		Min.X = FMath::Clamp(Min.X, Reach - Size.X, FMath::Max(Reach - Size.X, Screen.X - Reach));
		Min.Y = FMath::Clamp(Min.Y, 0, FMath::Max(0, Screen.Y - Size.Y));
	}
	return FIntRect(Min, Min + Size);
}

FIntRect RectPx()
{
	using namespace PersonalUITargetBarData;
	return RectPx(Form());
}

bool CanMoveNow()
{
	using namespace PersonalUITargetBarData;
	const FPersonalUIDeskOptions& O = Desk().Options;
	return O.bQuickShow || !O.bUiLocked;
}

void MoveTo(FIntPoint TopLeft, bool bSave)
{
	using namespace PersonalUITargetBarData;
	FPersonalUIDesk& D = Desk();
	const FIntPoint Screen = D.GetScreen();
	const FIntPoint V = SizePx(EForm::Bar, D.GetStep());
	const FIntPoint Size = SizePx(Form() == EForm::Hidden ? EForm::Bar : Form(), D.GetStep());
	// The bar's top left for this form's top left (they share the middle and the top).
	FIntPoint At(TopLeft.X + Size.X / 2 - V.X / 2, TopLeft.Y);
	At.X = FMath::Clamp(At.X, 0, FMath::Max(0, Screen.X - V.X));
	At.Y = FMath::Clamp(At.Y, 0, FMath::Max(0, Screen.Y - V.Y));
	const FIntPoint Room = Screen - V;
	const FVector2D Place(Room.X > 0 ? double(At.X) / Room.X : 0.0, Room.Y > 0 ? double(At.Y) / Room.Y : 0.0);
	// Stage D5 1b: while dragged only drawn there; the windows' state and its file are written once, when the drag ends (writing
	// them at every mouse move, with the pack windows' state on the same save, made the game choppy).
	State().LivePlace = Place;
	if (State().HostRoot)
	{
		using namespace PersonalUITargetBarData;
		State().HostRoot->Invalidate(EInvalidateWidgetReason::Layout);
	}
	if (bSave)
	{
		using namespace PersonalUITargetBarData;
		EndMove();
	}
}

void DragTo(FIntPoint TopLeft, bool bShift)
{
	using namespace PersonalUITargetBarData;
	// 2026-11-28 (gvbz): it snaps to the screen's edges and the windows by the windows' rule; the snapped place is the one kept.
	FPersonalUIDesk& D = Desk();
	const FIntPoint Size = SizePx(Form() == EForm::Hidden ? EForm::Bar : Form(), D.GetStep());
	const FIntRect Snapped = D.SnapMove(SaveId, FIntRect(TopLeft, TopLeft + Size), bShift);
	MoveTo(Snapped.Min, false);
	PersonalUIWindows::Repaint();
}

bool IsSnapTarget()
{
	using namespace PersonalUITargetBarData;
	return State().Layer.IsValid() || State().bSnapTargetForTests;
}

void InstallSnapTarget()
{
	using namespace PersonalUITargetBarData;
	Desk().ExtraSnapTargets = [](const FString& Except, TArray<FIntRect>& Rects, TArray<FString>& Ids)
	{
		using namespace PersonalUITargetBarData;
		if (Except != SaveId && IsSnapTarget())
		{
			Rects.Add(RectPx());
			Ids.Add(SaveId);
		}
	};
}

void SetSnapTargetForTests(bool bOn)
{
	using namespace PersonalUITargetBarData;
	State().bSnapTargetForTests = bOn;
	InstallSnapTarget();
}

void EndMove()
{
	using namespace PersonalUITargetBarData;
	FState& S = State();
	if (Desk().Guides().Num() > 0)
	{
		using namespace PersonalUITargetBarData;
		Desk().ClearGuides();
		PersonalUIWindows::Repaint();
	}
	if (!S.LivePlace.IsSet())
	{
		using namespace PersonalUITargetBarData;
		return;
	}
	FPersonalUIWindowSaved Saved;
	Saved.bHasPlace = true;
	Saved.Place = S.LivePlace.GetValue();
	// The box's size marks a place saved for the target window without its gold frame (OldBarSizePx).
	Saved.bHasSize = true;
	Saved.InsideCss = FVector2D(350.0, 69.0);
	S.LivePlace.Reset();
	Desk().SetSaved(SaveId, &Saved);
	PersonalUIWindows::Save();
	++S.Saves;
}

int32 NumSavesForTests()
{
	using namespace PersonalUITargetBarData;
	return State().Saves;
}

void ResetPlace()
{
	using namespace PersonalUITargetBarData;
	State().LivePlace.Reset();
	Desk().SetSaved(SaveId, nullptr);
	// A reset: the default layout chosen again for the screen of this moment (layouts per screen size, 2026-12-16).
	PersonalUIDefaultLayout::ChooseAgain(TEXT("target window reset"));
	PersonalUIWindows::Save();
	++State().Saves;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Slate

TSharedPtr<SPersonalUITargetToolbar> Bar()
{
	using namespace PersonalUITargetBarData;
	return State().BarWidget;
}

TSharedRef<SWidget> Host()
{
	using namespace PersonalUITargetBarData;
	FState& S = State();
	if (!S.HostRoot)
	{
		using namespace PersonalUITargetBarData;
		SAssignNew(S.BarWidget, SPersonalUITargetToolbar);
		S.HostRoot = SNew(SPersonalUIScaler)[SNew(STargetBarHost, S.BarWidget.ToSharedRef())];
	}
	return S.HostRoot.ToSharedRef();
}

void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer)
{
	using namespace PersonalUITargetBarData;
	FState& S = State();
	if (const TSharedPtr<SConstraintCanvas> Old = S.Layer.Pin(); Old && S.HostRoot && Old != Layer)
	{
		using namespace PersonalUITargetBarData;
		Old->RemoveSlot(S.HostRoot.ToSharedRef());
	}
	if (!Layer)
	{
		using namespace PersonalUITargetBarData;
		S.Layer.Reset();
		return;
	}
	if (S.Layer.Pin() == Layer)
	{
		using namespace PersonalUITargetBarData;
		return;
	}
	// The windows snap to it while it is on the layer.
	InstallSnapTarget();
	// Under the windows (the desk is at order 0), over the world.
	Layer->AddSlot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f)).ZOrder(-1)[Host()];
	S.Layer = Layer;
}

void Tick()
{
	using namespace PersonalUITargetBarData;
	FState& S = State();
	const EForm Now = Form();
	const FPersonalUITargetSelection Sel = Selection();
	if (Now != S.LastForm || Sel.Guid != S.LastGuid)
	{
		using namespace PersonalUITargetBarData;
		S.LastForm = Now;
		S.LastGuid = Sel.Guid;
		Log(Sel.bValid ? FString::Printf(TEXT("%s: '%s'"), FormName(Now), *Sel.Name) : FString::Printf(TEXT("%s: nothing selected"), FormName(Now)));
	}
	// The retail spell bar kept hidden while the new interface is on (and shown again after).
	PersonalUITargetToolbar::Tick();
}

void Reset()
{
	using namespace PersonalUITargetBarData;
	FState& S = State();
	S.LivePlace.Reset();
	S.LastForm = EForm::Hidden;
	S.LastGuid = 0;
	RefreshBar();
}

FString Describe()
{
	using namespace PersonalUITargetBarData;
	const FPersonalUITargetSelection Sel = Selection();
	const FIntRect R = RectPx();
	const EForm F = Form();
	FString Text = FString::Printf(TEXT("%s; '%s'%s%s at %d,%d, %dx%d px"), FormName(F), *Sel.Name,
		Sel.bShowHealth ? *FString::Printf(TEXT(" (health %.0f%%)"), Sel.Health * 100.f) : TEXT(""),
		Sel.bShowMana ? *FString::Printf(TEXT(" (mana %.0f%%)"), Sel.Mana * 100.f) : TEXT(""), R.Min.X, R.Min.Y, R.Width(), R.Height());
	// Stage D5 1b: the split window.
	Text += TEXT("; split window ") + PersonalUISplitWindow::Describe();
	return Text;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The bar

void SPersonalUITargetBar::Construct(const FArguments& InArgs)
{
	using namespace PersonalUITargetBarData;
	ForceLook = InArgs._ForceLook;
	bSplitWindow = InArgs._bSplitWindow;
	SetVisibility(EVisibility::Visible);
	Build();
}

void SPersonalUITargetBar::Refresh()
{
	using namespace PersonalUITargetBarData;
	Build();
	Invalidate(EInvalidateWidgetReason::Layout);
}

PersonalUITargetBar::EForm SPersonalUITargetBar::WantedForm() const
{
	using namespace PersonalUITargetBarData;
	using PersonalUITargetBar::EForm;
	// 2026-11-28: only the split window; the bar is SPersonalUITargetToolbar.
	return bSplitWindow && PersonalUISplitWindow::IsOpen() ? EForm::Split : EForm::Hidden;
}

void SPersonalUITargetBar::Build()
{
	using namespace PersonalUITargetBarData;
	using namespace PersonalUITargetBar;
	const int32 Step = PersonalUIScale::Step();
	const FPersonalUITargetSelection Sel = Selection();
	Form = WantedForm();
	++Builds;
	ShownStep = Step;
	ShownStack = bSplitWindow ? PersonalUISplitWindow::Stack() : 0;
	ShownCount = 0;
	NameBox.Reset();
	SplitButton.Reset();
	CloseBox.Reset();
	Slider.Reset();
	NumberBox.Reset();
	Number.Reset();
	const TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	if (Form == EForm::Hidden)
	{
		using namespace PersonalUITargetBarData;
		ShownName.Reset();
		ChildSlot[Canvas];
		return;
	}
	const FTbLayoutPx L = TbLayoutFor(Form, Step);
	Canvas->SetSizePx(L.Size);
	FString Name = Sel.Name;
	if (Form == EForm::Split)
	{
		using namespace PersonalUITargetBarData;
		const PersonalUIBackpack::FItemPlace Place = PersonalUIBackpack::FindItem(PersonalUIBackpack::Current(), ShownStack);
		Name = Place.IsValid() ? Place.Item->Tip : FString();
		ShownCount = Place.IsValid() ? Place.Item->Count : 0;
	}
	ShownName = Name;
	// The name: bold 13/17 in ink, its capitals centered on its line, a 1 px black shadow; centered, or left in the split box.
	const FSlateFontInfo Font = PersonalUIFonts::Font(TbNameSpec());
	const int32 Top = PersonalUITextCenter::TextTopPx(float(L.NameLine.Min.Y - L.Name.Min.Y), float(L.NameLine.Height()), Font, Step, 1.f);
	TSharedRef<SBox> NameWidget = SNew(SBox)
		.HAlign(Form == EForm::Split ? HAlign_Fill : HAlign_Center)
		.VAlign(VAlign_Top)
		.Padding(Units(L.NameLine.Min.X - L.Name.Min.X), Units(FMath::Max(0, Top)), Units(L.Name.Max.X - L.NameLine.Max.X), 0.f)
		.Visibility(EVisibility::HitTestInvisible)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Name))
			.Font(Font)
			.ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))
			.ShadowOffset(FVector2D(0.f, 1.f))
			.ShadowColorAndOpacity(FLinearColor::Black)
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		];
	NameBox = NameWidget;
	Canvas->Add(NameWidget, L.Name);
	if (Form == EForm::Split)
	{
		using namespace PersonalUITargetBarData;
		SAssignNew(SplitButton, SPersonalUISplitButton).ForceLook(ForceLook).OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUISplitWindow::DoSplit(); }));
		Canvas->Add(SplitButton.ToSharedRef(), L.Split);
		SAssignNew(CloseBox, SPersonalUICloseBox).ForceLook(ForceLook).OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUISplitWindow::Close(TEXT("close box")); }));
		Canvas->Add(CloseBox.ToSharedRef(), L.Close);
		// The slider (stage B's) and the number field show the same quantity.
		const int32 Stack = FMath::Max(2, ShownCount);
		SAssignNew(Slider, SPersonalUISlider)
			.WidthCss(FMath::RoundToInt(L.Slider.Width() * 100.f / Step))
			.MinValue(1.f)
			.MaxValue(float(Stack - 1))
			.StepSize(1.f)
			.Value(float(PersonalUISplitWindow::Quantity()))
			.ForceLook(ForceLook)
			.OnValueChanged(FOnPersonalUIValue::CreateLambda([](float Value) { PersonalUISplitWindow::SetQuantity(FMath::RoundToInt(Value)); }));
		Canvas->Add(Slider.ToSharedRef(), L.Slider);
		// The number field: right-justified, 13 px, in the low-profile input.
		static FEditableTextStyle Style;
		Style = FCoreStyle::Get().GetWidgetStyle<FEditableTextStyle>("NormalEditableText");
		const FSlateFontInfo NumberFont = PersonalUIFonts::Font(TbNumberSpec());
		Style.SetFont(NumberFont);
		Style.SetColorAndOpacity(FSlateColor(PersonalUIText::Ink()));
		const int32 NumberTop = PersonalUITextCenter::TextTopPx(0.f, float(L.Number.Height()), NumberFont, Step);
		int32 Natural = TbCss(17.f, Step);
		if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
		{
			using namespace PersonalUITargetBarData;
			Natural = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->GetMaxCharacterHeight(NumberFont, Step / 100.f);
		}
		SAssignNew(Number, SEditableText)
			.Text(FText::AsNumber(PersonalUISplitWindow::Quantity(), &FNumberFormattingOptions::DefaultNoGrouping()))
			.Style(&Style)
			.Justification(ETextJustify::Right)
			.SelectAllTextWhenFocused(true)
			.ClearKeyboardFocusOnCommit(false)
			.OnTextCommitted_Lambda([](const FText& Value, ETextCommit::Type Type)
			{
				PersonalUISplitWindow::SetQuantityText(Value.ToString());
				if (Type == ETextCommit::OnEnter)
				{
					// Enter does Split.
					PersonalUISplitWindow::DoSplit();
				}
			});
		NumberBox = SNew(SBox)
			.Padding(Units(TbCss(6.f, Step)), Units(FMath::Max(0, NumberTop)), Units(TbCss(6.f, Step)), 0.f)
			.VAlign(VAlign_Top)
			[
				SNew(SBox).HeightOverride(Units(Natural))[Number.ToSharedRef()]
			];
		Canvas->Add(NumberBox.ToSharedRef(), L.Number);
	}
	ChildSlot
	[
		PersonalUIHit::Blocker(Canvas)
	];
}

void SPersonalUITargetBar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	using namespace PersonalUITargetBarData;
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	Sync();
}

void SPersonalUITargetBar::Sync()
{
	using namespace PersonalUITargetBarData;
	using namespace PersonalUITargetBar;
	const FPersonalUITargetSelection Sel = Selection();
	const EForm Now = WantedForm();
	FString Name = Sel.Name;
	int32 Count = 0;
	const int32 Stack = bSplitWindow ? PersonalUISplitWindow::Stack() : 0;
	if (Now == EForm::Split)
	{
		using namespace PersonalUITargetBarData;
		const PersonalUIBackpack::FItemPlace Place = PersonalUIBackpack::FindItem(PersonalUIBackpack::Current(), Stack);
		Name = Place.IsValid() ? Place.Item->Tip : FString();
		Count = Place.IsValid() ? Place.Item->Count : 0;
	}
	if (Now != Form || (Now != EForm::Hidden && Name != ShownName) || PersonalUIScale::Step() != ShownStep || Stack != ShownStack || Count != ShownCount)
	{
		using namespace PersonalUITargetBarData;
		Build();
	}
	// The slider and the field follow the quantity (the field not while it is typed in); stage D5 1b: nothing is built again for it.
	const int32 Quantity = PersonalUISplitWindow::Quantity();
	if (Slider && FMath::RoundToInt(Slider->GetValue()) != Quantity)
	{
		using namespace PersonalUITargetBarData;
		Slider->SetValue(float(Quantity));
	}
	if (Number && !Number->HasKeyboardFocus() && Number->GetText().ToString() != FString::FromInt(Quantity))
	{
		using namespace PersonalUITargetBarData;
		Number->SetText(FText::AsNumber(Quantity, &FNumberFormattingOptions::DefaultNoGrouping()));
	}
}

int32 SPersonalUITargetBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUITargetBarData;
	using namespace PersonalUITargetBar;
	if (Form == EForm::Hidden)
	{
		using namespace PersonalUITargetBarData;
		return LayerId;
	}
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// The vitals bar's frame, black inside.
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("targetbar_frame"), 0, 0, Size.X, Size.Y);
	const int32 Step = PersonalUIScale::Step();
	const FTbLayoutPx L = TbLayoutFor(Form, Step);
	if (Form == EForm::Split)
	{
		using namespace PersonalUITargetBarData;
		PersonalUIControlsData::PaintBox(OutDrawElements, LayerId + 1, AllottedGeometry, TEXT("input_low"), L.Number.Min.X, L.Number.Min.Y, L.Number.Width(), L.Number.Height());
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 2, InWidgetStyle, bParentEnabled);
}

FReply SPersonalUITargetBar::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUITargetBarData;
	// The split window never moves; a press on it does not reach the world.
	return FReply::Handled();
}

// ---------------------------------------------------------------------------------------------------------------------------
// Test commands

namespace PersonalUITargetBar
{
namespace
{
	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Target"),
		TEXT("New interface, stage D5: the target bar. log; select <hex id>|none (the client's selected object); creature (the first creature or NPC the client knows); move <x> <y> (its top left, ")
		TEXT("desk pixels); reset (its first place). Stage D5 1b, the split window: split <hex id> [window] (Split Stack on an own stack: the window under its slot; window: a pack window's); qty <n> ")
		TEXT("(the slider); text <words> (typed in the number field and Enter); dosplit (the Split button); close (the close box); press <x> <y> (a press there, desktop pixels); ")
		TEXT("slide press|move|release <share> (the slider as the mouse drives it). Stage D5 1c: use (the selected object used, as the use key)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			using namespace PersonalUITargetBarData;
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString();
			auto Hex = [](const FString& Word) { return int32(uint32(FCString::Strtoui64(*Word, nullptr, 16))); };
			UACEClientSubsystem* Client = State().ClientSource ? State().ClientSource() : nullptr;
			if (Verb == TEXT("select") && Args.Num() >= 2 && Client)
			{
				const int32 Guid = Args[1].Equals(TEXT("none"), ESearchCase::IgnoreCase) ? 0 : Hex(Args[1]);
				if (PersonalUIBackpack::FindItem(PersonalUIBackpack::Current(), Guid).IsValid())
				{
					Client->SelectInventoryObject(Guid);
				}
				else
				{
					Client->SelectObject(Guid);
				}
			}
			else if (Verb == TEXT("creature") && Client && Client->GetSession())
			{
				// The first creature or NPC the client knows, other than the character (the run's "if one is near").
				const TSharedPtr<FACESession> Session = Client->GetSession();
				int32 Found = 0;
				for (const TPair<int32, FACEWorldObject>& Pair : Session->GetWorldObjects())
				{
					if (Pair.Key != Session->GetPlayerGuid() && (Pair.Value.ItemType & ACEItemType::Creature) != 0 && !Pair.Value.bIsPlayer && Pair.Value.ContainerId == 0)
					{
						Found = Pair.Key;
						break;
					}
				}
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: target bar (console): creature %s"), Found ? *FString::Printf(TEXT("0x%08X"), uint32(Found)) : TEXT("none known"));
				if (Found)
				{
					Client->SelectObject(Found);
				}
			}
			else if (Verb == TEXT("use"))
			{
				// Stage D5 1c (test runs): the client's selected object used, as the use key does for an object in the world (the
				// controller's InteractWithObject, which the binder's use calls), to open a chest.
				AACEPlayerController* PC = World ? Cast<AACEPlayerController>(World->GetFirstPlayerController()) : nullptr;
				const FACESelectedObject Selected = Client ? Client->GetSelectedObject() : FACESelectedObject();
				UE_LOG(LogTemp, Display, TEXT("PersonalUI: target bar (console): use 0x%08X%s"), uint32(Selected.Guid), PC && Selected.bValid ? TEXT("") : TEXT(": nothing selected"));
				if (PC && Selected.bValid && Selected.Guid != 0)
				{
					PC->InteractWithObject(Selected.Guid);
				}
			}
			else if (Verb == TEXT("move") && Args.Num() >= 3)
			{
				MoveTo(FIntPoint(FCString::Atoi(*Args[1]), FCString::Atoi(*Args[2])));
			}
			else if (Verb == TEXT("reset"))
			{
				ResetPlace();
			}
			else if (Verb == TEXT("split") && Args.Num() >= 2)
			{
				const int32 Guid = Hex(Args[1]);
				if (Client)
				{
					Client->SelectInventoryObject(Guid);
				}
				PersonalUIBackpack::Selection().Set({Guid});
				// Stage D5 1b: the split window under the stack's slot (the page's, else a pack window's; with "window" a pack
				// window's first, as Split Stack from its menu).
				const void* MenuHost = nullptr;
				if (Args.Num() >= 3 && Args[2].Equals(TEXT("window"), ESearchCase::IgnoreCase))
				{
					for (const TSharedRef<SPersonalUIPackWindow>& Window : PersonalUIPackWindows::Windows())
					{
						MenuHost = Window->FindItemSlot(Guid) ? Window->GetHost().Get() : MenuHost;
					}
				}
				PersonalUISplitWindow::NoteMenuHost(MenuHost);
				PersonalUISplitWindow::Open(Guid);
			}
			else if (Verb == TEXT("qty") && Args.Num() >= 2)
			{
				PersonalUISplitWindow::SetQuantity(FCString::Atoi(*Args[1]));
			}
			else if (Verb == TEXT("text") && Args.Num() >= 2)
			{
				PersonalUISplitWindow::SetQuantityText(FString::Join(TArrayView<const FString>(Args).Slice(1, Args.Num() - 1), TEXT(" ")));
				PersonalUISplitWindow::DoSplit();
			}
			else if (Verb == TEXT("dosplit"))
			{
				PersonalUISplitWindow::DoSplit();
			}
			else if (Verb == TEXT("close"))
			{
				PersonalUISplitWindow::Close(TEXT("close box"));
			}
			else if (Verb == TEXT("slide") && Args.Num() >= 2)
			{
				// Stage D5 1b: the split slider as the mouse drives it: press <share>, move <share>, release (share of the track, 0 to 1).
				const TSharedPtr<SPersonalUITargetBar> Box = PersonalUISplitWindow::Widget();
				const TSharedPtr<SPersonalUISlider> Slider = Box ? Box->GetSlider() : nullptr;
				if (Slider)
				{
					const FGeometry& G = Slider->GetTickSpaceGeometry();
					const float Share = Args.Num() >= 3 ? FCString::Atof(*Args[2]) : 0.5f;
					const FVector2D At = FVector2D(G.GetAbsolutePositionAtCoordinates(FVector2f(Share, 0.5f)));
					const FPointerEvent Event(0, At, At, TSet<FKey>({EKeys::LeftMouseButton}), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
					const FString Sub = Args[1].ToLower();
					if (Sub == TEXT("press"))
					{
						Slider->OnMouseEnter(G, Event);
						Slider->OnMouseButtonDown(G, Event);
					}
					else if (Sub == TEXT("move"))
					{
						Slider->OnMouseMove(G, Event);
					}
					else
					{
						Slider->OnMouseButtonUp(G, Event);
						Slider->OnMouseLeave(Event);
					}
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: split slider %s at %.2f: quantity %d, the thumb %s, the same slider as at the press: %s"), *Sub, Share,
						PersonalUISplitWindow::Quantity(), Slider->GetSliderLook() == EPersonalUIPressLook::Held ? TEXT("held") : TEXT("not held"),
						Box->GetSlider() == Slider ? TEXT("yes") : TEXT("no (built again)"));
				}
				else
				{
					UE_LOG(LogTemp, Display, TEXT("PersonalUI: split slider: no split window"));
				}
			}
			else if (Verb == TEXT("press") && Args.Num() >= 3)
			{
				// Stage D5 1b: a press at a point (desktop pixels), as the mouse gives it: outside the split window it closes it.
				PersonalUIControls::HandlePressAt(FVector2D(FCString::Atof(*Args[1]), FCString::Atof(*Args[2])));
			}
			UE_LOG(LogTemp, Display, TEXT("PersonalUI: target bar (console): %s"), *Describe());
		}));
}
}
