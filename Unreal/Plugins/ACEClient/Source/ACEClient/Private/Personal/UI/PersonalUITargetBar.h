#pragma once

#include "CoreMinimal.h"
#include "Personal/UI/PersonalUIBackpackModel.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SConstraintCanvas;
class SPersonalUITargetBar;
class SPersonalUITargetToolbar;
class SEditableText;
class SPersonalUISlider;
class UACEClientSubsystem;

/**
 * New interface, stage D5: the target bar (decided by gvbz on the D5 decision sheet, 2026-11-26; the palette's TargetBar card,
 * the texture README's section "Stage D5", target_rects.json).
 * - 2026-11-28: the bar is drawn in the retail toolbar's layout (SPersonalUITargetToolbar, PersonalUITargetToolbar.h) and is always
 *   on screen while the new interface is on. This file keeps the selection as the bar shows it (the client's selected object,
 *   FACESession::SelectedObject: its name, an own stack with its count first as its tooltip, the health and the item mana the
 *   server sent), the bar's place and moving, and the split window's widget (SPersonalUITargetBar with bSplitWindow).
 * - It starts at the top center of the screen, 12 css px under the top edge, moves by the windows' rule (Quick-show held, or a
 *   plain drag while the UI is unlocked), keeps its place in the windows' file and stays on screen as the windows do. No Pin,
 *   no Close, no resizing, no snapping; Escape does not close it. It is drawn under the new windows, over the world, and a press
 *   on it does not bring them in front.
 * - The split box's rules (stage D5): the quantity starts at half the stack, from 1 to one less than the stack; Split (or Enter
 *   in the field) splits that many off into a new stack (the first empty slot after the original in its pack, else the main
 *   backpack's), through the actions' queue. Stage D5 1b: the box is its own window (PersonalUISplitWindow.h), the same widget
 *   built as the split window; the bar never becomes it and shows a stack's name with its count like any other name.
 */

/** The selected object as the bar shows it. */
struct FPersonalUITargetSelection
{
	bool bValid = false;
	int32 Guid = 0;
	FString Name;
	/** The server sent the target's health (a creature or a player); Health is its share. */
	bool bShowHealth = false;
	float Health = 1.f;
	/** The server sent an owned item's mana (the item mana reply); Mana is its share. */
	bool bShowMana = false;
	float Mana = 0.f;
};

namespace PersonalUITargetBar
{
	enum class EForm : uint8
	{
		Hidden,
		/** 2026-11-28: the bar in the retail toolbar's layout (348 by 72 css px with its frame), always shown. */
		Bar,
		/** The split window (294 by 63 css px; stage D5 1b: never the bar's form). */
		Split,
	};
	const TCHAR* FormName(EForm Form);

	// --- Rules (no Slate) ------------------------------------------------------------------------------------------------------
	/** Half the stack, rounded down, at least 1. */
	int32 StartQuantity(int32 Stack);
	/** 1 to one less than the stack. */
	int32 ClampQuantity(int32 Quantity, int32 Stack);
	/** A typed number: outside the range the nearest end; not a number: Last. */
	int32 ParseQuantity(const FString& Text, int32 Stack, int32 Last);
	/** Where a split goes: the first empty slot after the original in its pack, else the main backpack's (Pack 0: nowhere). */
	struct FSplitPlace
	{
		int32 Pack = 0;
		int32 Placement = 0;
		bool IsValid() const { return Pack != 0; }
	};
	FSplitPlace SplitPlace(const FPersonalUIBackpackSnapshot& Snapshot, int32 Stack);
	/** The bar's size in pixels at a step (the frame included). */
	FIntPoint SizePx(EForm Form, int32 Step);

	// --- State ---------------------------------------------------------------------------------------------------------------
	/** Where the selected object comes from: the game's client (null) or a test's. */
	void SetClientSource(TFunction<UACEClientSubsystem*()> Source);
	/** The client (null outside the game and in tests). */
	UACEClientSubsystem* Client();
	void SetSelectionForTests(TOptional<FPersonalUITargetSelection> Selection);
	/** The selected object now, with its name as the bar shows it. */
	FPersonalUITargetSelection Selection();
	/** The bar's form: always the bar (2026-11-28: shown with or without a selection; never Split). */
	EForm Form();

	// --- Place -----------------------------------------------------------------------------------------------------------------
	/** The bar's rectangle on the screen of the windows' desk, in pixels, for a form (kept on screen). */
	FIntRect RectPx(EForm Form);
	FIntRect RectPx();
	/** It moves now: Quick-show held, or the UI unlocked. */
	bool CanMoveNow();
	/**
	 * Moves its top left to a point. bSave: kept in the windows' state and the file at once (the test command);
	 * else only drawn there until EndMove (stage D5 1b: a drag writes the file once, when it ends, as the windows do).
	 */
	void MoveTo(FIntPoint TopLeft, bool bSave = true);
	/** A drag moved its top left to TopLeft: snapped by the windows' rule (bShift: not), drawn there until EndMove. */
	void DragTo(FIntPoint TopLeft, bool bShift);
	/** The drag ended: the place it was moved to (the snapped one) is kept and saved; the guides go. */
	void EndMove();
	/** The windows snap to the bar while it is on screen (the new interface's layer). */
	bool IsSnapTarget();
	/** Hooks the bar into the desk's snap targets (done when it goes on the layer). */
	void InstallSnapTarget();
	void SetSnapTargetForTests(bool bOn);
	/** Tests: how often the windows' file was written for the bar since the start. */
	int32 NumSavesForTests();
	/** Back to its first place (tests and the test command). */
	void ResetPlace();

	// --- Slate -----------------------------------------------------------------------------------------------------------------
	/** On the new interface's window layer, under the windows (null: taken off). */
	void SetLayer(const TSharedPtr<SConstraintCanvas>& Layer);
	/** The bar's piece over the whole screen (made on first use; tests draw it themselves). */
	TSharedRef<SWidget> Host();
	TSharedPtr<SPersonalUITargetToolbar> Bar();
	/** Once a frame: the log line when the form or the selection changes. */
	void Tick();
	/** Logs out, tests: the bar's state forgotten. */
	void Reset();
	FString Describe();
}

/** The small Split button (targetbar_split and its hover, pressed and disabled faces); not available with nowhere to split to. */
class SPersonalUISplitButton : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISplitButton) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	FName GetPieceName() const;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer,
		const FWidgetStyle& Style, bool bParentEnabled) const override;

protected:
	virtual bool CanActNow() const override;
};

/** The close box (targetbar_close and its hover and held images). */
class SPersonalUICloseBox : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICloseBox) {}
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	FName GetPieceName() const;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& G, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer,
		const FWidgetStyle& Style, bool bParentEnabled) const override;
};

/** The split window's look (stage D5 1b); it builds itself again when the stack or the step changes. */
class SPersonalUITargetBar : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUITargetBar) : _bSplitWindow(false) {}
		/** Pictures: the Split button and the close box in this look. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** Stage D5 1b: the split window (PersonalUISplitWindow), not the bar: the Split form while it is open; it never moves. */
		SLATE_ARGUMENT(bool, bSplitWindow)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	PersonalUITargetBar::EForm GetForm() const { return Form; }
	TSharedPtr<SWidget> GetNameBox() const { return NameBox; }
	TSharedPtr<SPersonalUISplitButton> GetSplitButton() const { return SplitButton; }
	TSharedPtr<SPersonalUICloseBox> GetCloseBox() const { return CloseBox; }
	TSharedPtr<SPersonalUISlider> GetSlider() const { return Slider; }
	TSharedPtr<SWidget> GetNumberBox() const { return NumberBox; }
	TSharedPtr<SEditableText> GetNumber() const { return Number; }
	/** Tests: build again now for the state. */
	void Refresh();
	/** Tests: how often it was built (stage D5 1b: a drag or a quantity change builds nothing). */
	int32 GetBuilds() const { return Builds; }
	/** Builds again when the state changed (form, name, step, stack) and follows the quantity; the split window calls it every frame. */
	void Sync();

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;

private:
	void Build();

	/** The form it should have now (the bar's, or the split window's). */
	PersonalUITargetBar::EForm WantedForm() const;

	TOptional<EPersonalUIPressLook> ForceLook;
	bool bSplitWindow = false;
	int32 Builds = 0;
	PersonalUITargetBar::EForm Form = PersonalUITargetBar::EForm::Hidden;
	FString ShownName;
	int32 ShownStep = 0;
	int32 ShownStack = 0;
	int32 ShownCount = 0;
	TSharedPtr<SWidget> NameBox;
	TSharedPtr<SPersonalUISplitButton> SplitButton;
	TSharedPtr<SPersonalUICloseBox> CloseBox;
	TSharedPtr<SPersonalUISlider> Slider;
	TSharedPtr<SWidget> NumberBox;
	TSharedPtr<SEditableText> Number;
};
