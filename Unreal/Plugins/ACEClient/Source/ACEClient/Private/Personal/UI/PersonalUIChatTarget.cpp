// New interface, own chat windows: the Chat box's two lists (PersonalUIChatTarget.h).
#include "Personal/UI/PersonalUIChatTarget.h"
#include "Personal/UI/PersonalUIChat.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEOlthoi.h"
#include "ACEOpcodes.h"
#include "ACETypes.h"
#include "Widgets/Layout/SBox.h"

namespace PersonalUIChatTargetData
{
	// His order and captions (ACEUIGameplayBinder_Chat.cpp: ChatMenuChannels and ChatMenuLabels; gmMainChatUI::InitTalkFocusMenu). -1 is
	// the squelch row.
	constexpr int32 Channels[PersonalUIChatTarget::NumRows] = {-1, 5, 12, 4, 0, 3, 1, 2, 7, 8, 9, 10, 11, 13};
	const TCHAR* const Captions[PersonalUIChatTarget::NumRows] = {TEXT("Squelch (ignore) Selected"), TEXT("Tell to Monarch"), TEXT("Tell to Selected"),
		TEXT("Tell to Patron"), TEXT("Chat to All"), TEXT("Tell to Vassals"), TEXT("Tell to Fellows"), TEXT("Tell to Allegiance"),
		TEXT("Tell to General Chat"), TEXT("Tell to Trade Chat"), TEXT("Tell to LFG Chat"), TEXT("Tell to Roleplay Chat"),
		TEXT("Tell to Society Chat"), TEXT("Tell to Olthoi Chat")};

	struct FState
	{
		TWeakPtr<SPersonalUIChatTargetList> List;
		bool bPressClosed = false;
		FString LastPick;
		// Build 2: the chat windows' list (a right click).
		TWeakPtr<SPersonalUIChatWindowsList> WindowsList;
		bool bPressClosedWindows = false;
	};

	FState& State()
	{
		static FState S;
		return S;
	}

	UACEUIGameplayBinder* Binder()
	{
		const PersonalUIChat::FSource& S = PersonalUIChat::Source();
		return S.Binder ? S.Binder() : nullptr;
	}

	/** The selected creature that can be talked to (his rule: a creature other than the player), and whether it is squelched. */
	bool Talkable(UACEClientSubsystem* Client, FACEWorldObject& OutSelected, bool& bOutSquelched)
	{
		bOutSquelched = false;
		if (!Client)
		{
			return false;
		}
		const FACESelectedObject Selection = Client->GetSelectedObject();
		if (!Selection.bValid || !Client->GetWorldObject(Selection.Guid, OutSelected) || OutSelected.ItemType != ACEItemType::Creature
			|| OutSelected.Guid == Client->GetPlayerGuid())
		{
			return false;
		}
		for (const FACESquelchEntry& Entry : Client->GetSquelches())
		{
			if (Entry.Guid == OutSelected.Guid && Entry.Blocks(1))
			{
				bOutSquelched = true;
			}
		}
		return true;
	}

	TSharedPtr<SPersonalUIPopupAnchor> Anchor()
	{
		return PersonalUIChat::Anchor(0);
	}

	int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPx(V, Step);
	}

	/** A check box row's width for a caption: the box, space-3, the label. */
	int32 CheckWidthPx(const FString& Caption, int32 Step)
	{
		return PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step) + PersonalUISizes::Px(PersonalUISizes::ESize::Space3, Step)
			+ PersonalUIText::CssWidthPx(Caption, PersonalUISizes::EText::Body, Step);
	}

	struct FListLayout
	{
		FIntPoint Size = FIntPoint::ZeroValue;
		TArray<FIntRect> Rows;
	};

	/** Two columns of seven: 8 css px inside the menu's 2 css px frame, rows 22 apart, 20 between the columns. */
	FListLayout Layout(const TArray<PersonalUIChatTarget::FRow>& Rows, int32 Step)
	{
		FListLayout L;
		const int32 Edge = Css(2.f, Step) + Css(8.f, Step);
		const int32 Pitch = Css(22.f, Step);
		const int32 RowH = FMath::Max(PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step), PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, Step));
		const int32 Between = Css(20.f, Step);
		int32 ColumnW[PersonalUIChatTarget::NumColumns] = {0, 0};
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			int32& W = ColumnW[I % PersonalUIChatTarget::NumColumns];
			W = FMath::Max(W, CheckWidthPx(Rows[I].Caption, Step));
		}
		const int32 PerColumn = FMath::DivideAndRoundUp(Rows.Num(), PersonalUIChatTarget::NumColumns);
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			const int32 Column = I % PersonalUIChatTarget::NumColumns, Row = I / PersonalUIChatTarget::NumColumns;
			const int32 X = Edge + (Column == 0 ? 0 : ColumnW[0] + Between);
			const int32 Y = Edge + Row * Pitch;
			L.Rows.Add(FIntRect(X, Y, X + CheckWidthPx(Rows[I].Caption, Step), Y + RowH));
		}
		L.Size = FIntPoint(2 * Edge + ColumnW[0] + Between + ColumnW[1], 2 * Edge + FMath::Max(0, PerColumn - 1) * Pitch + RowH);
		return L;
	}
}

namespace PersonalUIChatTarget
{
int32 ChannelOf(int32 Index)
{
	return Index >= 0 && Index < NumRows ? PersonalUIChatTargetData::Channels[Index] : 0;
}

const TCHAR* CaptionOf(int32 Index)
{
	return Index >= 0 && Index < NumRows ? PersonalUIChatTargetData::Captions[Index] : TEXT("");
}

TArray<FRow> Rows()
{
	using namespace PersonalUIChatTargetData;
	TArray<FRow> Out;
	UACEUIGameplayBinder* B = Binder();
	UACEClientSubsystem* Client = FPersonalNewInterface::ChatClient(B);
	FACEWorldObject Selected;
	bool bSquelched = false;
	const bool bTalkable = Talkable(Client, Selected, bSquelched);
	const int32 InUse = FPersonalNewInterface::ChatChannel(B);
	for (int32 I = 0; I < NumRows; ++I)
	{
		FRow& Row = Out.AddDefaulted_GetRef();
		Row.Channel = Channels[I];
		Row.Caption = Captions[I];
		// His captions with a creature selected (RefreshChatTargetPopup).
		if (bTalkable && Row.Channel == SquelchChannel)
		{
			Row.Caption = FString::Printf(TEXT("Squelch (ignore) %s"), *Selected.Name);
		}
		if (bTalkable && Row.Channel == SelectedChannel)
		{
			Row.Caption = FString::Printf(TEXT("Tell to %s"), *Selected.Name);
		}
		// His rules: the squelch row and Tell to Selected need another creature selected; a destination his Olthoi rule refuses is not available.
		Row.bEnabled = ((Row.Channel != SquelchChannel && Row.Channel != SelectedChannel) || bTalkable)
			&& (Row.Channel == SquelchChannel || !Client || ACEOlthoi::CanUseChatDestination(Client->GetPlayerVitals().HeritageGroup, Row.Channel));
		Row.bChecked = Row.Channel == InUse || (Row.Channel == SquelchChannel && bSquelched);
	}
	return Out;
}

bool IsOpen()
{
	using namespace PersonalUIChatTargetData;
	const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor();
	const TSharedPtr<SPersonalUIChatTargetList> L = State().List.Pin();
	return A && L && A->IsMenuOpen() && A->GetPopup() == L;
}

void Close()
{
	using namespace PersonalUIChatTargetData;
	if (IsOpen())
	{
		Anchor()->Close();
	}
	State().List.Reset();
}

void Open()
{
	using namespace PersonalUIChatTargetData;
	const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor();
	const TSharedPtr<SPersonalUIChatBody> Body = PersonalUIChat::Body();
	const TSharedPtr<SPersonalUIChatTarget> Target = Body ? Body->GetTarget() : nullptr;
	if (!A || !Target)
	{
		return;
	}
	TSharedRef<SPersonalUIChatTargetList> List = SNew(SPersonalUIChatTargetList);
	State().List = List;
	// Above the Chat box, 2 css px over it, its left edge on the box's; moved in only as far as the screen asks.
	const int32 Step = PersonalUIScale::Step();
	const FVector2D TargetAt = FVector2D(Target->GetTickSpaceGeometry().GetAbsolutePosition());
	const FVector2D At(TargetAt.X, TargetAt.Y - double(List->GetSizePx().Y + Css(2.f, Step)));
	A->Open(List, At, true, false);
	PersonalUIChat::Log(FString::Printf(TEXT("destination list opened (in use %d)"), PersonalUIChat::Channel()));
}

void NotePress(FVector2D Absolute)
{
	using namespace PersonalUIChatTargetData;
	const TSharedPtr<SPersonalUIChatBody> Body = PersonalUIChat::Body();
	const TSharedPtr<SPersonalUIChatTarget> Target = Body ? Body->GetTarget() : nullptr;
	// The press outside closes the open list (the anchor's rule); on the Chat box that is all the click of that list's button does.
	const bool bOnBox = Target && Target->GetPaintSpaceGeometry().IsUnderLocation(Absolute);
	State().bPressClosed = bOnBox && IsOpen();
	State().bPressClosedWindows = bOnBox && PersonalUIChatList::IsOpen();
}

void Clicked()
{
	using namespace PersonalUIChatTargetData;
	if (State().bPressClosed)
	{
		State().bPressClosed = false;
		return;
	}
	if (IsOpen())
	{
		Close();
	}
	else
	{
		Open();
	}
}

bool Pick(int32 Index, const TCHAR* Why)
{
	using namespace PersonalUIChatTargetData;
	const TArray<FRow> Now = Rows();
	if (!Now.IsValidIndex(Index) || !Now[Index].bEnabled)
	{
		return false;
	}
	UACEUIGameplayBinder* B = Binder();
	const FRow& Row = Now[Index];
	if (Row.Channel == SquelchChannel)
	{
		// His squelch call for the first row (TryHandleChatTargetPopupClick): the selected creature squelched, or let through again.
		UACEClientSubsystem* Client = FPersonalNewInterface::ChatClient(B);
		FACEWorldObject Selected;
		bool bSquelched = false;
		if (Talkable(Client, Selected, bSquelched))
		{
			Client->SendModifyCharacterSquelch(!bSquelched, Selected.Guid, Selected.Name, ACEChatMessageType::AllChannels);
			State().LastPick = FString::Printf(TEXT("squelch %d %s"), bSquelched ? 0 : 1, *Selected.Name);
		}
	}
	else
	{
		FPersonalNewInterface::SetChatChannel(B, Row.Channel);
		State().LastPick = FString::Printf(TEXT("channel %d"), Row.Channel);
	}
	PersonalUIChat::Log(FString::Printf(TEXT("destination '%s' picked (%s): %s"), *Row.Caption, Why, *State().LastPick));
	Close();
	return true;
}

FString LastPickForTests()
{
	return PersonalUIChatTargetData::State().LastPick;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The chat windows' list (build 2)

namespace PersonalUIChatTargetData
{
	/** The five rows 22 css px apart with one row's place left free for the divider, as wide as the widest caption. */
	FListLayout WindowsLayout(int32 Step, FIntRect* OutDivider = nullptr)
	{
		FListLayout L;
		const int32 Edge = Css(2.f, Step) + Css(8.f, Step);
		const int32 Pitch = Css(22.f, Step);
		const int32 RowH = FMath::Max(PersonalUISizes::Px(PersonalUISizes::ESize::CheckBox, Step), PersonalUISizes::LineHeightPx(PersonalUISizes::EText::Body, Step));
		int32 Wide = 0;
		for (int32 I = 0; I < PersonalUIChatList::NumRows; ++I)
		{
			Wide = FMath::Max(Wide, CheckWidthPx(PersonalUIChatList::CaptionOf(I), Step));
		}
		for (int32 I = 0; I < PersonalUIChatList::NumRows; ++I)
		{
			// The last row sits one row's place lower: the divider is in the middle of the room between it and the row above.
			const int32 Y = Edge + (I == PersonalUIChatList::HideRow ? I + 1 : I) * Pitch;
			L.Rows.Add(FIntRect(Edge, Y, Edge + CheckWidthPx(PersonalUIChatList::CaptionOf(I), Step), Y + RowH));
		}
		L.Size = FIntPoint(2 * Edge + Wide, L.Rows.Last().Max.Y + Edge);
		if (OutDivider)
		{
			const int32 LineH = Css(2.f, Step);
			const int32 Above = L.Rows[PersonalUIChatList::HideRow - 1].Max.Y, Below = L.Rows[PersonalUIChatList::HideRow].Min.Y;
			const int32 Y = Above + (Below - Above - LineH) / 2;
			*OutDivider = FIntRect(Edge, Y, L.Size.X - Edge, Y + LineH);
		}
		return L;
	}
}

namespace PersonalUIChatList
{
const TCHAR* CaptionOf(int32 Row)
{
	static const TCHAR* const Captions[NumRows] = {TEXT("Chat Window 1"), TEXT("Chat Window 2"), TEXT("Chat Window 3"), TEXT("Chat Window 4"), TEXT("Hide Chat Window Inputs")};
	return Row >= 0 && Row < NumRows ? Captions[Row] : TEXT("");
}

bool IsChecked(int32 Row)
{
	return Row == HideRow ? PersonalUIChat::HideInputs() : Row >= 0 && Row < HideRow && PersonalUIChat::IsWindowOpen(Row + 1);
}

void Pick(int32 Row, const TCHAR* Why)
{
	if (Row == HideRow)
	{
		PersonalUIChat::SetHideInputs(!PersonalUIChat::HideInputs(), Why);
	}
	else if (Row >= 0 && Row < HideRow)
	{
		PersonalUIChat::ToggleWindow(Row + 1, Why);
	}
}

bool IsOpen()
{
	using namespace PersonalUIChatTargetData;
	const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor();
	const TSharedPtr<SPersonalUIChatWindowsList> L = State().WindowsList.Pin();
	return A && L && A->IsMenuOpen() && A->GetPopup() == L;
}

void Close()
{
	using namespace PersonalUIChatTargetData;
	if (IsOpen())
	{
		Anchor()->Close();
	}
	State().WindowsList.Reset();
}

void Open()
{
	using namespace PersonalUIChatTargetData;
	const TSharedPtr<SPersonalUIPopupAnchor> A = Anchor();
	const TSharedPtr<SPersonalUIChatBody> Body = PersonalUIChat::Body();
	const TSharedPtr<SPersonalUIChatTarget> Target = Body ? Body->GetTarget() : nullptr;
	if (!A || !Target)
	{
		return;
	}
	TSharedRef<SPersonalUIChatWindowsList> List = SNew(SPersonalUIChatWindowsList);
	State().WindowsList = List;
	// Where the left-click list opens: above the Chat box, 2 css px over it, its left edge on the box's.
	const int32 Step = PersonalUIScale::Step();
	const FVector2D TargetAt = FVector2D(Target->GetTickSpaceGeometry().GetAbsolutePosition());
	const FVector2D At(TargetAt.X, TargetAt.Y - double(List->GetSizePx().Y + Css(2.f, Step)));
	A->Open(List, At, true, false);
	PersonalUIChat::Log(TEXT("chat windows' list opened"));
}

void Clicked()
{
	using namespace PersonalUIChatTargetData;
	if (State().bPressClosedWindows)
	{
		State().bPressClosedWindows = false;
		return;
	}
	if (IsOpen())
	{
		Close();
	}
	else
	{
		Open();
	}
}
}

namespace PersonalUIChat
{
void TargetClicked()
{
	PersonalUIChatTarget::Clicked();
}

void TargetRightClicked()
{
	PersonalUIChatList::Clicked();
}
}

FIntPoint SPersonalUIChatWindowsList::SizePx(int32 Step)
{
	return PersonalUIChatTargetData::WindowsLayout(Step).Size;
}

TArray<FIntRect> SPersonalUIChatWindowsList::RowsPx(int32 Step)
{
	return PersonalUIChatTargetData::WindowsLayout(Step).Rows;
}

FIntRect SPersonalUIChatWindowsList::DividerPx(int32 Step)
{
	FIntRect Divider;
	PersonalUIChatTargetData::WindowsLayout(Step, &Divider);
	return Divider;
}

void SPersonalUIChatWindowsList::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIChatTargetData;
	FIntRect Divider;
	const FListLayout L = WindowsLayout(PersonalUIScale::Step(), &Divider);
	Size = L.Size;
	TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	Canvas->SetSizePx(Size);
	Checks.Reset();
	for (int32 I = 0; I < PersonalUIChatList::NumRows; ++I)
	{
		// The check follows the window (or the setting) as it is, whatever opened or closed it; the list stays open after a click.
		TSharedRef<SPersonalUICheck> Check = SNew(SPersonalUICheck)
			.Text(FText::FromString(PersonalUIChatList::CaptionOf(I)))
			.bChecked_Lambda([I] { return PersonalUIChatList::IsChecked(I); })
			.OnChanged(FOnPersonalUIBool::CreateLambda([I](bool) { PersonalUIChatList::Pick(I, TEXT("list")); }));
		Checks.Add(Check);
		Canvas->Add(Check, L.Rows[I]);
	}
	Canvas->Add(SNew(SPersonalUIHairline), Divider);
	SetVisibility(EVisibility::Visible);
	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(PersonalUIScale::Units(Size.X))
		.HeightOverride(PersonalUIScale::Units(Size.Y))
		[
			Canvas
		]
	];
}

int32 SPersonalUIChatWindowsList::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// The own menu look, as the destinations' list: the right-click menu's frame and ground.
	const FIntPoint Px = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("menu_frame"), 0, 0, Px.X, Px.Y);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The list

FIntPoint SPersonalUIChatTargetList::SizePx(const TArray<PersonalUIChatTarget::FRow>& InRows, int32 Step)
{
	return PersonalUIChatTargetData::Layout(InRows, Step).Size;
}

void SPersonalUIChatTargetList::Construct(const FArguments& InArgs)
{
	using namespace PersonalUIChatTargetData;
	Rows = PersonalUIChatTarget::Rows();
	const FListLayout L = Layout(Rows, PersonalUIScale::Step());
	Size = L.Size;
	TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	Canvas->SetSizePx(Size);
	Checks.Reset();
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const bool bChecked = Rows[I].bChecked;
		TSharedRef<SPersonalUICheck> Check = SNew(SPersonalUICheck)
			.Text(FText::FromString(Rows[I].Caption))
			.bChecked_Lambda([bChecked] { return bChecked; })
			.OnChanged(FOnPersonalUIBool::CreateLambda([I](bool) { PersonalUIChatTarget::Pick(I, TEXT("click")); }));
		// Not available: gray, in place, and it does nothing.
		Check->SetEnabled(Rows[I].bEnabled);
		Checks.Add(Check);
		Canvas->Add(Check, L.Rows[I]);
	}
	SetVisibility(EVisibility::Visible);
	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(PersonalUIScale::Units(Size.X))
		.HeightOverride(PersonalUIScale::Units(Size.Y))
		[
			Canvas
		]
	];
}

int32 SPersonalUIChatTargetList::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	// The own menu look: the right-click menu's frame and ground.
	const FIntPoint Px = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, TEXT("menu_frame"), 0, 0, Px.X, Px.Y);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}
