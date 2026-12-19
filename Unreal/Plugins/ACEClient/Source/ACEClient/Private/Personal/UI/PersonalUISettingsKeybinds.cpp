// New interface, stage E5 run 2 (2026-11-29): the Settings section's Keybinds page (README "Ground, tabs and target bar fade;
// Keybinds", settings_rects.json Settings_Keybinds). Numbers are css px from the page's body, as on the other Settings pages.
#include "Personal/UI/PersonalUISettingsPage.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIKeybindsPageData
{
	int32 KbCss(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** The key cells' text: Regular 14 px (README). */
	PersonalUIFonts::FSpec KbCellText()
	{
		PersonalUIFonts::FSpec S = PersonalUIFonts::Body();
		S.Css = 14.f;
		S.LineCss = 18.f;
		S.SpacingEm = 0.f;
		return S;
	}

	/** A 1 css px line (the table head's thin line). */
	class SKbLine : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SKbLine) { _Visibility = EVisibility::HitTestInvisible; }
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, Size.Y, PersonalUIPaint::ThinLine());
			return Layer + 1;
		}
	};

	/**
	 * HUD sizes side item (2026-11-29): the group list's box, as the scroll boxes draw theirs (list_box: the black ground, the thin line
	 * and the dark edge outside it, Settings_Keybinds.png). The list has no scroll box (seven rows fit), so the box is drawn on its own.
	 */
	class SKbListBox : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SKbListBox) { _Visibility = EVisibility::HitTestInvisible; }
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
}

// --- A row's ground (stage F side item 4) -----------------------------------------------------------------------------------------

void SKbRowGround::Construct(const FArguments& InArgs)
{
	Command = InArgs._Command;
	SetVisibility(EVisibility::Visible);
}

bool SKbRowGround::IsSelected() const
{
	return !Command.GetFName().IsNone() && PersonalUIKeybinds::SelectedCommand() == Command;
}

FReply SKbRowGround::OnMouseButtonDown(const FGeometry&, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton)
	{
		return FReply::Unhandled();
	}
	PersonalUIKeybinds::SelectCommand(Command);
	return FReply::Handled();
}

int32 SKbRowGround::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	if (IsSelected())
	{
		// The selected ground (stone-800, #1f1f22), as the Map's and the Atlas's lists draw it.
		const FIntPoint Size = PersonalUIPaint::SizePx(G);
		PersonalUIControlsData::PaintLine(Out, Layer, G, 0, 0, Size.X, Size.Y, FLinearColor::FromSRGBColor(FColor(0x1F, 0x1F, 0x22)));
	}
	return Layer + 1;
}

// --- A key cell ------------------------------------------------------------------------------------------------------------------

void SPersonalUIKeyCell::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIKeybindsPageData;
	Command = InArgs._Command;
	Slot = InArgs._Slot;
	ForceLook = InArgs._ForceLook;
	OnAct = FSimpleDelegate::CreateLambda([this]
	{
		// A click waits for the next key (a click on the cell that waits ends nothing: the wait takes that click as a mouse key). Its
		// row is the selected row from now on (stage F side item 4).
		PersonalUIKeybinds::BeginCapture(Command, Slot);
	});
	const FSlateFontInfo Font = PersonalUIFonts::Font(KbCellText());
	// Stage F side item 1 (gvbz, 2026-11-29): the name centered in its red button both ways at every step. It sat low: its top was
	// taken from a 32 css px button's inside, and the cell is 24 high. Now from the cell's own height (its last layout), on its
	// capitals, and across by its ink (not its advance).
	ChildSlot
	[
		SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Left).VAlign(VAlign_Top)
		.Padding_Lambda([this]
		{
			Measure();
			return FMargin(PersonalUIScale::Units(CachedOffset.X), PersonalUIScale::Units(CachedOffset.Y), 0.f, 0.f);
		})
		[
			SAssignNew(Label, STextBlock).Font(Font).ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))
			.Text_Lambda([this] { Measure(); return CachedText; })
		]
	];
}

void SPersonalUIKeyCell::Measure() const
{
	const FString Name = GetCellText();
	const FIntPoint Size = PersonalUIPaint::SizePx(GetCachedGeometry());
	const int32 Step = PersonalUIScale::Step();
	if (Name == CachedName && Size == CachedSize && Step == CachedStep && !(CachedText.IsEmpty() && !CachedShown.IsEmpty()))
	{
		return;
	}
	CachedName = Name;
	CachedSize = Size;
	CachedStep = Step;
	CachedShown = GetShownText();
	CachedText = FText::FromString(CachedShown);
	CachedOffset = LabelOffsetPx();
}

int32 SPersonalUIKeyCell::TextRoomPx(int32 CellWidthPx, int32 Step)
{
	using namespace PersonalUIKeybindsPageData;
	const int32 Frame = PersonalUISizes::Px(PersonalUISizes::ESize::ButtonFrameLow, Step);
	const int32 Room = CellWidthPx - 2 * (Frame + KbCss(4.f, Step));
	if (PersonalUISizes::IsMadeStep(Step))
	{
		return Room;
	}
	// Interface Scale fixes: Slate draws text at whole pixel sizes, so between the made steps the names can be drawn up to half a pixel larger than
	// the step's size (14 css px at 90% is 12.6, drawn at 13) while the cell is not: Middle Mouse was a pixel too long at 90% and shown as
	// M Mouse. The room grows by the same share, into the 4 css px at the sides, so a name that fits at 100% fits at every step.
	const float Grown = PersonalUITextCenter::FontPx(PersonalUIFonts::Font(KbCellText()), Step) / (KbCellText().Css * Step / 100.f);
	return FMath::Min(FMath::FloorToInt(Room * FMath::Max(1.f, Grown)), CellWidthPx - 2 * (Frame + 1));
}

FString SPersonalUIKeyCell::GetShownText() const
{
	using namespace PersonalUIKeybindsPageData;
	const FString Text = GetCellText();
	const int32 Step = PersonalUIScale::Step();
	const int32 CellW = PersonalUIPaint::SizePx(GetCachedGeometry()).X;
	if (Text.IsEmpty() || CellW <= 0)
	{
		return Text;
	}
	const FSlateFontInfo Font = PersonalUIFonts::Font(KbCellText());
	const int32 Room = TextRoomPx(CellW, Step);
	const TArray<FString> Forms = PersonalUIKeybinds::ShortForms(Text);
	for (const FString& Form : Forms)
	{
		if (PersonalUIText::DrawnWidthPx(Form, Font, Step) <= Room)
		{
			return Form;
		}
	}
	// Still too long: the shortest form, cut with an ellipsis.
	const FString Ellipsis(TEXT("\x2026"));
	FString Cut = Forms.Last();
	while (Cut.Len() > 1 && PersonalUIText::DrawnWidthPx(Cut + Ellipsis, Font, Step) > Room)
	{
		Cut.LeftChopInline(1);
	}
	return Cut + Ellipsis;
}

FIntPoint SPersonalUIKeyCell::LabelOffsetPx() const
{
	using namespace PersonalUIKeybindsPageData;
	const int32 Step = PersonalUIScale::Step();
	const FIntPoint Size = PersonalUIPaint::SizePx(GetCachedGeometry());
	const int32 CellH = Size.Y > 0 ? Size.Y : KbCss(24.f, Step);
	const FSlateFontInfo Font = PersonalUIFonts::Font(KbCellText());
	const PersonalUIFrame::FSpan Inside = PersonalUIFrame::FramedInside(SPersonalUIButton::BrushName(EPersonalUIButtonColor::Red, true, EPersonalUIButtonState::Ready),
		Step, CellH, 24.f, 2.f);
	const int32 Top = PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), Font, Step);
	const FString Text = GetShownText();
	int32 Left = 0;
	if (!Text.IsEmpty() && Size.X > 0)
	{
		// The text layout draws the glyphs a pixel right of their bitmaps' box (measured at every step: ACE.Personal.UI.Keybinds.Cells).
		const PersonalUIText::FInk Ink = PersonalUIText::DrawnInk(Text, Font, Step);
		Left = FMath::RoundToInt(float(Size.X) / 2.f - float(Ink.Left + Ink.Right) / 2.f) - 1;
	}
	return FIntPoint(Left, Top);
}

FString SPersonalUIKeyCell::GetCellText() const
{
	if (PersonalUIKeybinds::IsCapturing(Command, Slot))
	{
		return TEXT("Press a Key");
	}
	return PersonalUIKeybinds::KeyText(PersonalUIKeybinds::DraftChord(Command, Slot), PersonalUIKeybinds::DraftModifiers(Command, Slot));
}

int32 SPersonalUIKeyCell::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// Waiting: the held look, as retail's selector shows its capture.
	const EPersonalUIPressLook Look = PersonalUIKeybinds::IsCapturing(Command, Slot) ? EPersonalUIPressLook::Held : GetLook();
	const EPersonalUIButtonState State = Look == EPersonalUIPressLook::Held ? EPersonalUIButtonState::Pressed
		: Look == EPersonalUIPressLook::Hover ? EPersonalUIButtonState::Hover : EPersonalUIButtonState::Ready;
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, SPersonalUIButton::BrushName(EPersonalUIButtonColor::Red, true, State), 0, 0, Size.X, Size.Y);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// --- The page --------------------------------------------------------------------------------------------------------------------

void SPersonalUISettingsPage::BuildKeybinds()
{
	using namespace PersonalUIKeybindsPageData;
	KeyCells.Reset();
	KeyRows.Reset();
	KeyFileText.Reset();
	GroupRows.Reset();
	const TConstArrayView<const TCHAR*> Groups = PersonalUIKeybinds::Groups();
	// The Shortcut Bars' Set Key...: the command's group, its row selected and scrolled into view, its Key 1 cell waiting for a key.
	FKey Focus;
	const bool bFocus = PersonalUIKeybinds::TakeFocus(Focus);
	if (bFocus)
	{
		if (const PersonalUIKeybinds::FCommand* C = PersonalUIKeybinds::FindCommand(Focus))
		{
			KeyGroup = C->Group;
		}
		PersonalUIKeybinds::BeginCapture(Focus, PersonalUIKeybinds::SlotKey1);
	}
	KeybindsRevision = PersonalUIKeybinds::Revision();
	KeyGroup = FMath::Clamp(KeyGroup, 0, Groups.Num() - 1);
	// Left: the group list, 190 wide, rows of 32, in its list box (drawn first, under the rows).
	GroupListBox = SNew(SKbListBox);
	Place(TEXT("group list box"), GroupListBox.ToSharedRef(), RectCss(Area.Left(), Area.Top(), 190.f, 32.f * Groups.Num()));
	for (int32 G = 0; G < Groups.Num(); ++G)
	{
		const TWeakPtr<SPersonalUISettingsPage> Weak = SharedThis(this);
		TSharedRef<SPersonalUIListRow> Row = SNew(SPersonalUIListRow).Text(FText::FromString(Groups[G])).WidthCss(190)
			.bSelected_Lambda([Weak, G] { const TSharedPtr<SPersonalUISettingsPage> P = Weak.Pin(); return P && P->KeyGroup == G; })
			.OnClicked(FSimpleDelegate::CreateLambda([Weak, G]
			{
				if (const TSharedPtr<SPersonalUISettingsPage> P = Weak.Pin(); P && P->KeyGroup != G)
				{
					P->ShowKeyGroup(G);
				}
			}));
		GroupRows.Add(Row);
		Place(FString::Printf(TEXT("group %s"), Groups[G]), Row, RectCss(Area.Left(), Area.Top() + 32.f * G, 190.f, 32.f));
	}
	// Right: one scroll box (the table, its head in it), then Load File..., the file's name and Save As..., then the footer.
	const float BoxX = Area.Left() + 190.f + 24.f, BoxW = Area.Right() - BoxX;
	const float BoxH = Area.FillTo(Area.Top()) - 2.f * (32.f + 12.f);
	const float Head = 29.f, Row = 30.f;
	const float ColW[4] = {260.8f, 117.06f, 117.06f, 117.08f};
	const float ColX[4] = {0.f, ColW[0], ColW[0] + ColW[1], ColW[0] + ColW[1] + ColW[2]};
	const float ContentW = BoxW - 14.f;
	const TArray<PersonalUIKeybinds::FCommand> Commands = PersonalUIKeybinds::CommandsOf(KeyGroup);
	TSharedRef<SPersonalUIPxCanvas> Table = SNew(SPersonalUIPxCanvas);
	ContentCss = Head + Row * Commands.Num();
	Table->SetSizePx(FIntPoint(KbCss(ContentW, Step), KbCss(ContentCss, Step)));
	const FLinearColor HeadColor = FLinearColor::FromSRGBColor(FColor(0xCA, 0xB0, 0x6D));
	const TCHAR* Heads[4] = {TEXT("Command"), TEXT("Key 1"), TEXT("Key 2"), TEXT("Gamepad")};
	for (int32 C = 0; C < 4; ++C)
	{
		AddText(FString::Printf(TEXT("head %s"), Heads[C]), Heads[C], RectCss(ColX[C] + 8.f, 0.f, ColW[C] - 8.f, Head), true, HeadColor, HAlign_Left, &Table.Get());
	}
	Place(TEXT("head line"), SNew(SKbLine), FIntRect(KbCss(0.f, Step), KbCss(Head, Step) - 1, KbCss(ContentW, Step), KbCss(Head, Step)), &Table.Get());
	for (int32 I = 0; I < Commands.Num(); ++I)
	{
		const PersonalUIKeybinds::FCommand& Cmd = Commands[I];
		const float Y = Head + Row * I;
		// Stage F side item 4: the row's ground (the tables' selected ground, stone-800, behind the command and its three cells when
		// its row is the selected one); a click on the row selects it.
		TSharedRef<SKbRowGround> RowGround = SNew(SKbRowGround).Command(Cmd.Key);
		KeyRows.Add(Cmd.Key.ToString(), RowGround);
		// UI fixes (2026-12-08): painted under every other child of the table for sure (it was on the same layer as the key buttons,
		// and drawn over them in some frames).
		const FIntRect GroundRect(0, KbCss(Y, Step), KbCss(ContentW, Step), KbCss(Y + Row, Step));
		Table->AddUnder(RowGround, GroundRect);
		Placed.Add(FString::Printf(TEXT("content:row ground %d"), I), GroundRect);
		AddText(FString::Printf(TEXT("row %d"), I), Cmd.Label, RectCss(8.f, Y, ColW[0] - 8.f, Row), false, PersonalUIText::Ink(), HAlign_Left, &Table.Get());
		for (int32 C = 0; C < 3; ++C)
		{
			const int32 Slot = PersonalUIKeybinds::ShownSlots[C];
			TSharedRef<SPersonalUIKeyCell> Cell = SNew(SPersonalUIKeyCell).Command(Cmd.Key).Slot(Slot);
			KeyCells.Add(FString::Printf(TEXT("%s:%d"), *Cmd.Key.ToString(), Slot), Cell);
			Place(FString::Printf(TEXT("cell %s %d"), *Cmd.Label, Slot), Cell, RectCss(ColX[C + 1] + 4.f, Y + 3.f, ColW[C + 1] - 8.f, 24.f), &Table.Get());
		}
	}
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(int32(BoxW)).HeightCss(int32(BoxH)).StepCss(30)[Table];
	Place(TEXT("table box"), ScrollBox.ToSharedRef(), RectCss(BoxX, Area.Top(), BoxW, BoxH));
	if (bFocus)
	{
		const int32 Index = Commands.IndexOfByPredicate([&Focus](const PersonalUIKeybinds::FCommand& C) { return C.Key == Focus; });
		if (Index != INDEX_NONE)
		{
			// Its row two rows below the top, or the end of the table.
			ScrollBox->SetViewHeightPx(KbCss(BoxH, Step));
			ScrollBox->SetOffsetPx(float(KbCss(FMath::Max(0.f, Head + Row * (Index - 2)), Step)));
		}
	}
	const float FileY = Area.Top() + BoxH + 12.f;
	// As wide as their labels (settings_rects.json at 15 px text).
	const float LoadW = 108.98f, SaveW = 98.83f;
	AddButton(TEXT("Load File..."), RectCss(BoxX, FileY, LoadW, 32.f), false, FSimpleDelegate::CreateLambda([] { PersonalUIKeybinds::AskLoad(); }));
	AddButton(TEXT("Save As..."), RectCss(Area.Right() - SaveW, FileY, SaveW, 32.f), false, FSimpleDelegate::CreateLambda([] { PersonalUIKeybinds::AskSave(); }));
	KeyFileText = AddText(TEXT("file name"), PersonalUIKeybinds::FileName(), RectCss(BoxX + LoadW, FileY, BoxW - LoadW - SaveW, 32.f), false, PersonalUIText::InkMuted(), HAlign_Center);
	// UI fixes (2026-12-08): the file name line and the two file buttons stay; the footer keeps only Defaults, at the right.
	AddFooter(Area.Right());
}

void SPersonalUISettingsPage::ShowKeyGroup(int32 Group)
{
	KeyGroup = Group;
	UE_LOG(LogTemp, Display, TEXT("PersonalUI: Keybinds group %s"), PersonalUIKeybinds::Groups().IsValidIndex(Group) ? PersonalUIKeybinds::Groups()[Group] : TEXT("?"));
	// Built at the next tick (a click's own row goes with it), from the top.
	bRebuild = true;
	bKeyScrollTop = true;
}

FString SPersonalUISettingsPage::GetKeyFileText() const
{
	return KeyFileText ? KeyFileText->GetText().ToString() : FString();
}

TSharedPtr<SPersonalUIKeyCell> SPersonalUISettingsPage::GetKeyCell(FKey Command, int32 Slot) const
{
	const TSharedPtr<SPersonalUIKeyCell>* C = KeyCells.Find(FString::Printf(TEXT("%s:%d"), *Command.ToString(), Slot));
	return C ? *C : nullptr;
}
