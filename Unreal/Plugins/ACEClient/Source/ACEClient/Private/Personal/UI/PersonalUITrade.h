#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIControls.h"

class SPersonalUIPxCanvas;
class SPersonalUIServerRow;
class SPersonalUIPopupAnchor;
class SPersonalUIButton;
class SPersonalUIWindowButton;
class SPersonalUITradeArrow;
struct FPersonalUIWindowSpec;
struct FACEWorldObject;
namespace PersonalUIBackpack { struct FDropTarget; }

/**
 * New interface, server windows run 2 (2026-11-30): the trade window (references Trade_Open, Trade_YouAccepted, Trade_OtherAccepted).
 * Retail's trade state is its model; Trade, Clear All and the close are retail's own steps (FPersonalNewInterface::RetailTradeAct).
 * - The other player's side at the left, You at the right, Total Items under each name; the two Trade arrows (green when that side
 *   has accepted; only yours is a button: accept, or take the accept back; nothing when both sides are empty, as retail); Clear All
 *   (ResetTrade: the server resets both sides).
 * - Items are added by a drop from the Backpack, the pack windows or the main pack's window (retail's rules, splits and messages);
 *   offered items show the offered mark and cannot be moved (retail's message). A right click opens Examine.
 */
namespace PersonalUITrade
{
	inline const TCHAR* WindowId = TEXT("Trade");

	struct FSource
	{
		TFunction<bool(FPersonalNewInterface::FRetailTrade&)> Read;
		TFunction<void(FPersonalNewInterface::ETradeAct, int32)> Act;
		TFunction<bool(int32, FACEWorldObject&)> Object;
		TFunction<void(int32)> Examine;
	};
	void SetSourceForTests(const FSource* Source);

	void PressTrade();
	void PressClearAll();
	void ItemClicked(int32 Guid);
	void CloseByPlayer(const TCHAR* Source);
	bool IsOpen();
	void Register();
	void Unregister();
	void Tick(float DeltaTime);
	void Reset();
	FString Describe();
	FPersonalUIWindowSpec MakeSpec();
	/** Audit fixes 2 (2026-11-30): the whole slots each slot area holds, and the window's inside in pixels at a step for them. */
	inline constexpr int32 SlotsPerSide = 11;
	FIntPoint InsidePx(int32 Step);
}

/** A Trade arrow: grey, or green when its side has accepted; the self arrow points left and is a button. */
class SPersonalUITradeArrow : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUITradeArrow) : _bLeft(false), _bButton(false) {}
		SLATE_ARGUMENT(bool, bLeft)
		SLATE_ARGUMENT(bool, bButton)
		SLATE_ATTRIBUTE(bool, bAccepted)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	bool IsAccepted() const { return bAccepted.Get(false); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	virtual bool CanActNow() const override { return bButton; }

private:
	bool bLeft = false;
	bool bButton = false;
	TAttribute<bool> bAccepted;
};

class SPersonalUITrade : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUITrade) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_ARGUMENT(TOptional<FVector2D>, ForceThumbCss)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	void Refresh(bool bForce = false);
	static TSharedPtr<SPersonalUITrade> FindIn(const TSharedPtr<SWidget>& Content);
	TSharedPtr<SPersonalUIServerRow> GetRow(bool bSelf) const { return bSelf ? SelfRow : OtherRow; }
	TSharedPtr<SPersonalUITradeArrow> GetArrow(bool bSelf) const { return bSelf ? SelfArrow : OtherArrow; }
	TSharedPtr<SPersonalUIButton> GetClearAll() const { return ClearAll; }
	TSharedPtr<SPersonalUIWindowButton> GetCloseButton() const { return CloseButton; }
	TSharedPtr<SWidget> GetText(const FString& Name) const;
	TSharedPtr<SPersonalUIPopupAnchor> GetAnchor() const { return Anchor; }
	void OpenMenu(int32 Guid, FVector2D AbsoluteAt);
	bool TargetAt(FVector2D Absolute, PersonalUIBackpack::FDropTarget& Out) const;

private:
	void Build();
public:
	/** 2026-11-30: tells the window's frame that the two arrows are not part of the move band. */
	void GiveArrowsToFrame();
private:
	FString ShapeNow() const;
	TOptional<EPersonalUIPressLook> ForceLook;
	TOptional<FVector2D> ForceThumbCss;
	int32 BuiltStep = 0;
	FString BuiltShape;
	TSharedPtr<SPersonalUIPopupAnchor> Anchor;
	TSharedPtr<SPersonalUIPxCanvas> Canvas;
	TSharedPtr<SPersonalUIServerRow> SelfRow;
	TSharedPtr<SPersonalUIServerRow> OtherRow;
	TSharedPtr<SPersonalUITradeArrow> SelfArrow;
	TSharedPtr<SPersonalUITradeArrow> OtherArrow;
	TSharedPtr<SPersonalUIButton> ClearAll;
	TSharedPtr<SPersonalUIWindowButton> CloseButton;
	TMap<FString, TSharedPtr<SWidget>> Texts;
};
