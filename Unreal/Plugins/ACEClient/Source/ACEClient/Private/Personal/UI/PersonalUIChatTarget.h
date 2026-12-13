#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SPersonalUICheck;
class SPersonalUIPxCanvas;

/**
 * New interface, own chat windows: the Chat box's list (gvbz, 2026-12-03; mock-up Chat_OwnWindows_2.png, A2). A left click on the Chat
 * box opens it above the box, in the own menu look: Thwargle's 14 destinations as check boxes in two columns of seven, in his order
 * (his list fills row by row over two columns). The destination in use is checked; a row that is not available by his rules is gray and
 * does nothing. A click on a row calls his SetChatSendChannel, or his squelch call for the first row, and closes the list; a press
 * outside or Escape closes it.
 * His captions and order are his file's own data (ACEUIGameplayBinder_Chat.cpp, not reachable from here): the copy is below. With a
 * creature selected his first row reads Squelch (ignore) <name> and his Tell to Selected row Tell to <name>; so do these.
 */
namespace PersonalUIChatTarget
{
	inline constexpr int32 NumRows = 14;
	inline constexpr int32 NumColumns = 2;
	/** The squelch row's channel. */
	inline constexpr int32 SquelchChannel = -1;
	/** Tell to Selected. */
	inline constexpr int32 SelectedChannel = 12;

	struct FRow
	{
		int32 Channel = 0;
		FString Caption;
		bool bEnabled = true;
		bool bChecked = false;
	};
	/** His channel and caption for a row, in his order (rows 0, 2, 4, ... are the left column from the top). */
	int32 ChannelOf(int32 Index);
	const TCHAR* CaptionOf(int32 Index);
	/** The 14 rows as they are now: his captions (with the selected creature's name), his rules for available and checked. */
	TArray<FRow> Rows();

	bool IsOpen();
	/** A left click on the Chat box: opens the list, or leaves it closed when the same click's press just closed it. */
	void Clicked();
	void Open();
	void Close();
	/** A click on a row: nothing for a row that is not available; else his step for it, and the list closes. True when it acted. */
	bool Pick(int32 Index, const TCHAR* Why);
	/** A press at a point (desktop pixels), before the widgets get it: on the Chat box while one of its two lists is open, it only closes the list. */
	void NotePress(FVector2D Absolute);
	/** Tests: what a pick did last: channel <n>, or squelch. */
	FString LastPickForTests();
}

/**
 * Build 2 (mock-up Chat_OwnWindows_2.png, A3): the list a right click on the Chat box opens, in the same place and look as the left-click
 * list: four check boxes Chat Window 1 to Chat Window 4, a divider line (the hairline), then a check box Hide Chat Window Inputs.
 * A window's row is checked while that window is open; a click opens or closes it at once and the check follows. The last row is the
 * setting (PersonalUIChat::HideInputs). The list stays open after a click on a row; a press outside or Escape closes it.
 */
namespace PersonalUIChatList
{
	/** Rows 0 to 3: chat windows 1 to 4; row 4: Hide Chat Window Inputs. */
	inline constexpr int32 NumRows = 5;
	inline constexpr int32 HideRow = 4;
	const TCHAR* CaptionOf(int32 Row);
	bool IsChecked(int32 Row);
	/** A click on a row: the window opened or closed, or the setting switched; the list stays open. */
	void Pick(int32 Row, const TCHAR* Why);
	bool IsOpen();
	/** A right click on the Chat box: opens the list, or leaves it closed when the same click's press just closed it. */
	void Clicked();
	void Open();
	void Close();
}

/** The chat windows' list: the menu's frame around the five check boxes and the divider. */
class SPersonalUIChatWindowsList : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChatWindowsList) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The list's size in pixels at a step. */
	static FIntPoint SizePx(int32 Step);
	/** The rows' and the divider's places in the list at a step (pixels). */
	static TArray<FIntRect> RowsPx(int32 Step);
	static FIntRect DividerPx(int32 Step);
	TSharedPtr<SPersonalUICheck> GetCheck(int32 Row) const { return Checks.IsValidIndex(Row) ? Checks[Row] : nullptr; }
	FIntPoint GetSizePx() const { return Size; }

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TArray<TSharedPtr<SPersonalUICheck>> Checks;
	FIntPoint Size = FIntPoint::ZeroValue;
};

/** The destinations' list: the menu's frame around the 14 check boxes, two columns of seven. */
class SPersonalUIChatTargetList : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIChatTargetList) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	/** The list's size in pixels at a step for its rows' captions. */
	static FIntPoint SizePx(const TArray<PersonalUIChatTarget::FRow>& Rows, int32 Step);
	/** The row's check box (null for a bad index). */
	TSharedPtr<SPersonalUICheck> GetCheck(int32 Index) const { return Checks.IsValidIndex(Index) ? Checks[Index] : nullptr; }
	const TArray<PersonalUIChatTarget::FRow>& GetRows() const { return Rows; }
	FIntPoint GetSizePx() const { return Size; }

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TArray<PersonalUIChatTarget::FRow> Rows;
	TArray<TSharedPtr<SPersonalUICheck>> Checks;
	FIntPoint Size = FIntPoint::ZeroValue;
};
