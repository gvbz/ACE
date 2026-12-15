#pragma once

#include "CoreMinimal.h"
#include "Framework/SlateDelegates.h"
#include "Layout/Children.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUIPress.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SPanel.h"

class SEditableText;
class SMultiLineEditableText;
class STextBlock;
class SVerticalBox;
class SWindow;

DECLARE_DELEGATE_OneParam(FOnPersonalUIBool, bool);
DECLARE_DELEGATE_OneParam(FOnPersonalUIIndex, int32);
DECLARE_DELEGATE_OneParam(FOnPersonalUIValue, float);

/** New interface, stage B2: the shared input controls (gem buttons, check boxes, radios, toggles, dropdowns, text inputs, sliders). */
namespace PersonalUIText
{
	/** A text's width as the palette (CSS) lays it out: the glyphs' fractional advances and the letter spacing after every character, rounded up. */
	int32 CssWidthPx(const FString& Text, PersonalUISizes::EText Style, int32 Step);
	/** The same for any font of the theme (its size in Slate units, css * 0.75; its letter spacing in thousandths of an em). */
	int32 CssWidthPx(const FString& Text, const FSlateFontInfo& Font, int32 Step);
	/** The same, not rounded (stage D1: a row of tabs places each tab at the rounded sum of these, as CSS does). */
	float CssWidth(const FString& Text, const FSlateFontInfo& Font, int32 Step);
	/**
	 * Stage D3 1b: the width Slate lays the text out at when it draws it at a step (shaped at the drawn scale, as STextBlock
	 * does), in whole pixels. It can be wider than CssWidthPx by a few pixels; a text box narrower than this clips the text's end.
	 */
	int32 DrawnWidthPx(const FString& Text, const FSlateFontInfo& Font, int32 Step);
	/** Stage D3 1b: where the drawn text's ink is, in pixels from the text's origin (Left can be below 0, Right past Advance). */
	struct FInk
	{
		int32 Advance = 0;
		int32 Left = 0;
		int32 Right = 0;
	};
	FInk DrawnInk(const FString& Text, const FSlateFontInfo& Font, int32 Step);
	/**
	 * Plan 48 fixes: the same, from the first column of the first glyph that shows to the last one of the last (DrawnInk's box has the
	 * glyphs' faint border columns too, one or two on either side by the letter and the step). Read from the font's own pixels, once per
	 * glyph and size; DrawnInk where they cannot be read.
	 */
	FInk VisibleInk(const FString& Text, const FSlateFontInfo& Font, int32 Step);
	/** The palette's colors for text. */
	FLinearColor Ink();
	FLinearColor InkDisabled();
	FLinearColor InkMuted();
	FLinearColor Gold100();
	/** The focus color (light blue). */
	FLinearColor Focus();
}

namespace PersonalUIControls
{
	/**
	 * A left, right or middle press at a point in desktop pixels (from an input processor, before the widgets get it): it closes
	 * every open dropdown it is not on and ends the editing of a text input it is not on. The press then goes on as usual.
	 */
	void HandlePressAt(FVector2D Absolute);
	/** Tests: paint open dropdown lists in place, since the offscreen renderer does not paint deferred elements. */
	void SetListInPlaceForTests(bool bInPlace);
	bool IsListInPlaceForTests();
	/** Every press (as HandlePressAt) also goes to OnPress while Owner lives: pop-ups that a press outside closes. */
	void AddPressListener(const TWeakPtr<SWidget>& Owner, TFunction<void(FVector2D)> OnPress);
	/**
	 * Plan 56 (holding Shift): every key press and release also goes to OnKey, from the same input processor as the presses (bDown:
	 * pressed). One listener a name; a second with that name replaces the first. The key goes on as usual.
	 */
	void SetKeyListener(FName Name, TFunction<void(const FKey& Key, bool bDown)> OnKey);
}

/** Drawing the baked pieces, in physical pixels from a widget's top left. */
namespace PersonalUIControlsData
{
	/** An image piece at 1:1, its baked pad outside the box at X, Y; a missing texture fills the box with its plain color. */
	void PaintImage(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 W, int32 H, FLinearColor Tint = FLinearColor::White);
	/**
	 * 2026-11-27: an image piece (a meter baked at one width) drawn W pixels wide: CapPx at each end 1:1, the middle stretched, so
	 * its border stays sharp and its graduation lines stay at their share of the bar. Its height and room as baked.
	 */
	void PaintImageStretched(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 W, int32 H, int32 CapPx);
	/** A nine-slice piece over a box, grown by its pad. */
	void PaintBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 W, int32 H);
	/**
	 * Package check (2026-12-12): PaintBox for art with no margins above and under it (the double rule, the slider's track), which a box a
	 * pixel higher or lower would draw stretched, one row in two colors: at the art's own height at every step, on the middle of H
	 * (ArtSpanPx: its top and its height).
	 */
	void PaintBoxArtHigh(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 W, int32 H);
	FIntPoint ArtSpanPx(const FPersonalUIStyle::FDrawn& D, int32 H);
	/** A flat color over a box (a row's line). */
	void PaintLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, int32 X, int32 Y, int32 W, int32 H, FLinearColor Color);
	/** CSS brightness(k): the sRGB value times k, as a tint. */
	FLinearColor Shade(float K);
}

/**
 * A gem button, regular (38 css px) or small (28): the gem body (gem_*) with its symbol (sym_<name>_off / _on, by name) on top,
 * centered. A one-action gem shows the green held body while held and acts on release; a toggle gem stays on while on, and
 * while held when on shows on_held with the on symbol at 78% color. The symbol moves 1 css px down while held.
 */
class SPersonalUIGem : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIGem)
		: _bSmall(false)
		, _bToggle(false)
		, _bOn(false)
		, _bNoSymbol(false)
		{}
		/** The symbol's name: a button's label in lower case with _, for example sort_by_item_type. */
		SLATE_ARGUMENT(FString, Symbol)
		SLATE_ARGUMENT(bool, bSmall)
		SLATE_ARGUMENT(bool, bToggle)
		/** A toggle gem's state. Unbound: the gem keeps it and flips it on release. */
		SLATE_ATTRIBUTE(bool, bOn)
		/** Pictures: draw this look whatever the mouse does. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** Tests: the body alone. */
		SLATE_ARGUMENT(bool, bNoSymbol)
		SLATE_EVENT(FSimpleDelegate, OnClicked)
		/** A toggle gem: the new state after a release over it. */
		SLATE_EVENT(FOnPersonalUIBool, OnToggled)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	bool IsOn() const;
	bool IsSmall() const { return bSmall; }
	/** The gem body's texture for a size, state and look; disabled has a body of its own. */
	static FName BodyName(bool bSmall, bool bOn, EPersonalUIPressLook Look, bool bEnabled);
	/** sym_<name>_off / _on, sym_<name>_sm_off / _sm_on. */
	static FName SymbolName(const FString& Symbol, bool bSmall, bool bOnSymbol);
	/** The wiki window: sym_<name>[_sm]_<look> for a sign with a picture per look: off, off_hover, held, on, on_hover, on_held. */
	static FName LookSymbolName(const FString& Symbol, bool bSmall, bool bOn, EPersonalUIPressLook Look);
	bool HasLookSymbols() const { return bLookSymbols; }
	FName GetBodyName() const;
	FName GetSymbolName() const;
	/** The symbol moves down while held. */
	bool IsSymbolLowered() const;
	/** The symbol's color factor: 0.78 while a toggle gem that is on is held, 0.5 disabled, else 1. */
	float GetSymbolShade() const;

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Act();

	FString Symbol;
	/** Frame cost (2026-12-03): SymbolName for off and on, made in Construct. */
	FName SymbolNames[2];
	/**
	 * The wiki window (2026-12-05): a sign that fills the gem's face (the wiki gem) has a picture for each look, since it covers the
	 * body's own: sym_<name>[_sm]_off, _off_hover, _held, _on, _on_hover, _on_held. Used when the theme has _off_hover; such a sign
	 * is not lowered while held and not shaded (its pictures carry the looks).
	 */
	FName LookSymbols[6];
	bool bLookSymbols = false;
	bool bSmall = false;
	bool bToggle = false;
	bool bNoSymbol = false;
	TAttribute<bool> bOnAttribute;
	bool bOwnOn = false;
	FSimpleDelegate OnClicked;
	FOnPersonalUIBool OnToggled;
};

enum class EPersonalUICheckKind : uint8
{
	Checkbox,
	Radio,
	Toggle,
};

/**
 * A check box, radio or toggle with its label: the control piece (check_*, radio_*, toggle_*) and the label as text, the whole
 * row the click area. The value changes on release over it (a radio only turns on). Disabled: the disabled pieces, the label in
 * ink-disabled, no hover, no change.
 */
class SPersonalUICheck : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUICheck)
		: _Kind(EPersonalUICheckKind::Checkbox)
		, _WrapWidthCss(0)
		, _bChecked(false)
		, _DisabledOpacity(1.f)
		{}
		SLATE_ARGUMENT(EPersonalUICheckKind, Kind)
		/** Stage E5: the control piece's opacity while disabled (the Settings pages' disabled rows: .45, as the palette draws them). */
		SLATE_ARGUMENT(float, DisabledOpacity)
		SLATE_ARGUMENT(FText, Text)
		/**
		 * Stage E4: the row's width in css px; a label longer than the room after the control wraps at spaces onto more lines (the
		 * body's 20 css px each), the control centered on the lines. 0: one line.
		 */
		SLATE_ARGUMENT(int32, WrapWidthCss)
		/** Long check fixes (plan 46): the label's ink while enabled (unset: ink; Global Inventory's Doubles and Worn: orange). */
		SLATE_ARGUMENT(TOptional<FLinearColor>, LabelInk)
		/** The value. Unbound: the control keeps it. */
		SLATE_ATTRIBUTE(bool, bChecked)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/** The new value after a release over it. */
		SLATE_EVENT(FOnPersonalUIBool, OnChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	bool IsChecked() const;
	/** Fixes after build 1: sets the value an unbound control keeps (a page that sets it on a change of its source, not per frame). */
	void SetChecked(bool bOn) { bOwnChecked = bOn; }
	EPersonalUICheckKind GetKind() const { return Kind; }
	/** The piece for a kind, value and look; disabled has pieces of its own. */
	static FName PieceName(EPersonalUICheckKind Kind, bool bChecked, EPersonalUIPressLook Look, bool bEnabled);
	FName GetPieceName() const;
	TSharedPtr<STextBlock> GetLabel() const { return Label; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void Act();

	EPersonalUICheckKind Kind = EPersonalUICheckKind::Checkbox;
	float DisabledOpacity = 1.f;
	TAttribute<bool> bCheckedAttribute;
	bool bOwnChecked = false;
	FOnPersonalUIBool OnChanged;
	TSharedPtr<STextBlock> Label;
	FIntPoint ControlPx = FIntPoint::ZeroValue;
	int32 HeightPx = 0;
	/** Stage E4: the label's lines (one unless it wraps). */
	TArray<TSharedPtr<STextBlock>> LabelLines;

public:
	/** Stage E4: the label's lines' text boxes (one unless it wraps). */
	const TArray<TSharedPtr<STextBlock>>& GetLabelLines() const { return LabelLines; }
};

class SPersonalUISelect;

/** A dropdown's closed face (drop_*, drop_green_*): the chosen option's text, left on stone and centered on green. */
class SPersonalUISelectFace : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISelectFace) {}
		SLATE_ARGUMENT(TWeakPtr<SPersonalUISelect>, Owner)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	static FName PieceName(bool bGreen, bool bOpen, EPersonalUIPressLook Look);
	/** The inside its text is centered in: inside the 2 css px frame as the bake draws it, from the face's top. */
	static PersonalUIFrame::FSpan InsidePx(bool bGreen, int32 Step);
	FName GetPieceName() const;
	TSharedPtr<STextBlock> GetText() const { return Text; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	/** Only while the dropdown itself is enabled. */
	virtual bool CanActNow() const override;

private:
	TWeakPtr<SPersonalUISelect> Owner;
	TSharedPtr<STextBlock> Text;
};

/** A row of a dropdown's open list (drop_row_*, drop_green_row_*); the chosen row is selected. It picks on release. */
class SPersonalUISelectRow : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISelectRow) : _Index(0), _ListRow(0), _ListRows(1) {}
		SLATE_ARGUMENT(TWeakPtr<SPersonalUISelect>, Owner)
		SLATE_ARGUMENT(int32, Index)
		/** Its place among the rows shown, and how many are shown: stone rows after the first have a black line at their top. */
		SLATE_ARGUMENT(int32, ListRow)
		SLATE_ARGUMENT(int32, ListRows)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	static FName PieceName(bool bGreen, bool bSelected, EPersonalUIPressLook Look);
	/**
	 * The inside its text is centered in, from the row's top: stone rows below their black line (rows after the first) and
	 * inside the list frame's lines as drawn (the first and last rows); green rows where their piece covers.
	 */
	static PersonalUIFrame::FSpan InsidePx(bool bGreen, int32 ListRow, int32 ListRows, int32 Step);
	FName GetPieceName() const;
	int32 GetIndex() const { return Index; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

protected:
	virtual bool CanActNow() const override;

private:
	bool IsSelectedRow() const;

	TWeakPtr<SPersonalUISelect> Owner;
	int32 Index = 0;
	bool bLine = false;
};

/** A dropdown's open list: the frame (drop_list) and the rows; scrolls with the wheel when it has more rows than it shows. */
class SPersonalUISelectList : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISelectList) {}
		SLATE_ARGUMENT(TWeakPtr<SPersonalUISelect>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	const TArray<TSharedPtr<SPersonalUISelectRow>>& GetRows() const { return Rows; }
	int32 GetFirstRow() const { return FirstRow; }
	/** Scrolls by whole rows within range; false when it cannot move. */
	bool ScrollRows(int32 Delta);
	bool Scrolls() const;

	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override { return FReply::Handled(); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	void BuildRows();

	TWeakPtr<SPersonalUISelect> Owner;
	TSharedPtr<SVerticalBox> Box;
	TArray<TSharedPtr<SPersonalUISelectRow>> Rows;
	int32 FirstRow = 0;
};

/**
 * A dropdown, stone or green. A release on the face opens the list (drop_list with its rows, the chosen row selected) below the
 * face, kept on screen (above it when there is no room below); a release on a row picks it and closes the list; Escape or a press
 * outside closes it without a change. The open list is painted over everything else in the window.
 */
class SPersonalUISelect : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISelect)
		: _bGreen(false)
		, _WidthCss(190)
		, _Selected(0)
		, _MaxRows(8)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
		SLATE_ARGUMENT(bool, bGreen)
		SLATE_ARGUMENT(int32, WidthCss)
		SLATE_ARGUMENT(TArray<FString>, Options)
		SLATE_ARGUMENT(int32, Selected)
		/** Rows shown at once; more scroll with the wheel. */
		SLATE_ARGUMENT(int32, MaxRows)
		/** Pictures: the face in this look. */
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		SLATE_EVENT(FOnPersonalUIIndex, OnSelectionChanged)
	SLATE_END_ARGS()

	SPersonalUISelect();
	virtual ~SPersonalUISelect() override;
	void Construct(const FArguments& InArgs);

	bool IsGreen() const { return bGreen; }
	bool IsOpen() const { return List.IsValid(); }
	int32 GetSelected() const { return Selected; }
	const TArray<FString>& GetOptions() const { return Options; }
	FString GetSelectedText() const { return Options.IsValidIndex(Selected) ? Options[Selected] : FString(); }
	int32 GetMaxRows() const { return MaxRows; }
	int32 GetWidthPx() const { return WidthPx; }
	TSharedPtr<SPersonalUISelectFace> GetFace() const { return Face; }
	TSharedPtr<SPersonalUISelectList> GetList() const { return List; }

	void Open();
	/** Closes the list without a change. */
	void Close();
	/** A row picked: chooses it, closes the list and reports a change. */
	void Pick(int32 Index);
	/**
	 * UI fixes (2026-12-08): the choices, the one chosen and the width (css px; 0 keeps it) set in place, with no change reported (a
	 * Settings page showing what is in effect). A new width makes the face again; nothing else is made.
	 */
	void SetChoices(const TArray<FString>& InOptions, int32 InSelected, int32 WidthCss = 0);

	/** Where the list goes, in desktop pixels: below the face (Gap under it), or above it when there is no room below and there is above; moved inside Bounds. */
	static FVector2D PlaceList(const FSlateRect& FaceRect, FVector2D ListSize, float Gap, const FSlateRect& Bounds);
	/** The point (desktop pixels) is on the face or on the open list, as last painted. */
	bool IsOverSelf(FVector2D Absolute) const;

	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual bool ComputeVolatility() const override { return SPanel::ComputeVolatility() || IsOpen(); }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

private:
	FVector2D ListSizeUnits() const;

	TSlotlessChildren<SWidget> Children;
	bool bGreen = false;
	TArray<FString> Options;
	int32 Selected = 0;
	int32 MaxRows = 8;
	int32 WidthPx = 0;
	FOnPersonalUIIndex OnSelectionChanged;
	TSharedPtr<SPersonalUISelectFace> Face;
	TSharedPtr<SPersonalUISelectList> List;
	/** The list's top left in the select's local units (from Tick, where the geometry is in desktop space). */
	FVector2D LocalListPos = FVector2D::ZeroVector;
	mutable FSlateRect FaceAbsolute;
	mutable FSlateRect ListAbsolute;
	/** The window the open list stays inside. */
	TWeakPtr<SWindow> ListWindow;
	int32 EscapeId = INDEX_NONE;
};

enum class EPersonalUIInputKind : uint8
{
	/** 32 css px high. */
	Single,
	/** Low-profile, 24 css px high. */
	Low,
	/** Several lines (text area), its own height. */
	Area,
};

/**
 * A text input (input, 32 css px), a low-profile one (input_low, 24) or a text area. While it has keyboard focus the typed keys
 * go to it and not to the game (the game's own check, ACEInputBindings::IsTextEntryFocused, sees Slate's editable text). Enter
 * (single line) and Escape end editing, and so does a press outside it; the keyboard goes back to the game.
 */
class SPersonalUITextInput : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPersonalUITextInput)
		: _Kind(EPersonalUIInputKind::Single)
		, _WidthCss(220)
		, _HeightCss(64)
		, _FieldHeightCss(0)
		, _Justification(ETextJustify::Left)
		, _MaxLength(0)
		, _bReadOnly(false)
		, _AreaFontCss(0.f)
		, _AreaLineCss(0.f)
		, _bAreaScroll(false)
		, _bAreaScrollChain(false)
		, _bAreaBare(false)
		, _bAreaBarAlways(false)
		{}
		SLATE_ARGUMENT(EPersonalUIInputKind, Kind)
		SLATE_ARGUMENT(FText, Text)
		SLATE_ARGUMENT(FText, HintText)
		SLATE_ARGUMENT(int32, WidthCss)
		/** A text area's height. */
		SLATE_ARGUMENT(int32, HeightCss)
		/** Stage E2: a single-line input of another height, the input piece drawn to it (the Components page's number fields, 26 css px); 0: the kind's. */
		SLATE_ARGUMENT(int32, FieldHeightCss)
		/** Stage E2: the single line's alignment (the number fields: right). */
		SLATE_ARGUMENT(ETextJustify::Type, Justification)
		/** Stage E3: typing stops at this many characters (a line break counts one; a pasted text is cut there); 0: no limit. */
		SLATE_ATTRIBUTE(int32, MaxLength)
		/** Stage E3: the text can be read, selected and copied, not changed. */
		SLATE_ATTRIBUTE(bool, bReadOnly)
		/** Stage E3: a text area's font size and line height in css px (0: the body text size, PersonalUISizes::TextCss). */
		SLATE_ARGUMENT(float, AreaFontCss)
		SLATE_ARGUMENT(float, AreaLineCss)
		/**
		 * Stage E3: a text area's padding inside its 2 css px frame (left, top, right, bottom; css px). Its first line's line box
		 * starts there, the glyphs half-leaded in it as CSS places them. Unset: the stage B2 text area.
		 */
		SLATE_ARGUMENT(TOptional<FMargin>, AreaPaddingCss)
		/**
		 * 2026-11-30 (the examine window's inscription box): a text area whose text can be longer than the box shows gets the palette's
		 * scrollbar inside its frame while it does not fit; the wheel scrolls it, and typing at the text's end keeps the end in view.
		 */
		SLATE_ARGUMENT(bool, bAreaScroll)
		/** Audit fixes 2 (2026-11-30): that scrollbar is the chain one (the examine window's inscription box). */
		SLATE_ARGUMENT(bool, bAreaScrollChain)
		/** Long check fixes (plan 46; the examine window's inscription): no input frame drawn (its 2 css px stay as space), and the
		 * area's scrollbar always drawn, its handle filling the track while nothing scrolls. */
		SLATE_ARGUMENT(bool, bAreaBare)
		SLATE_ARGUMENT(bool, bAreaBarAlways)
		SLATE_EVENT(FOnTextChanged, OnTextChanged)
		SLATE_EVENT(FOnTextCommitted, OnTextCommitted)
	SLATE_END_ARGS()

	virtual ~SPersonalUITextInput() override;
	void Construct(const FArguments& InArgs);

	FText GetText() const;
	void SetText(const FText& InText);
	/** The editable text inside (SEditableText or SMultiLineEditableText). */
	TSharedPtr<SWidget> GetEditable() const;
	bool IsEditing() const;
	/** Gives it the keyboard. */
	void BeginEditing();
	/** Gives the keyboard back to the game. */
	void EndEditing();
	/** Stage E3: the limit now (0: none) and whether the text can be changed now. */
	int32 GetMaxLength() const { return MaxLength.Get(0); }
	bool IsReadOnly() const { return bReadOnly.Get(false); }
	/** Stage E3: the text as typing would leave it at a limit: cut to Max characters, a line break counting one. */
	static FString CutToLength(const FString& Text, int32 Max);
	/** Stage E3: where a text area's text starts (pixels from the input's top left) so its first line's glyphs land where CSS draws them. */
	static FIntPoint AreaTextOriginPx(float FontCss, float LineCss, const FMargin& PaddingCss, int32 Step);

	/**
	 * The text's top in pixels from the input's top: single and low-profile center the capitals inside the 2 css px frame;
	 * a text area places its first line (AreaFirstLineTopPx).
	 */
	static int32 TextTopPx(EPersonalUIInputKind Kind, int32 HeightPx, int32 Step);
	/** The inside the text is centered in, from the input's top: inside the frame as the bake draws it (a text area: its first line's band). */
	static PersonalUIFrame::FSpan InsidePx(EPersonalUIInputKind Kind, int32 HeightPx, int32 Step);
	/** A text area's first line: its capitals 8 css px down (the frame and 6 css px), 6 css px clear above and below them. */
	static int32 AreaFirstLineTopPx(int32 Step);
	/** Stage E2: a single-line input of another height (FieldHeightCss): the inside of its frame and its text's top. */
	static PersonalUIFrame::FSpan FieldInsidePx(int32 HeightPx, float HeightCss, int32 Step);
	static int32 FieldTextTopPx(int32 HeightPx, float HeightCss, int32 Step);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	FReply HandleKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent);
	/** Stage E3: a typed character is taken below the limit (or over a selection); a change past it is cut. */
	bool IsTypedCharOk(const TCHAR Char) const;
	void HandleChanged(const FText& Text);

	EPersonalUIInputKind Kind = EPersonalUIInputKind::Single;
	/** Plan 46: no frame drawn. */
	bool bBare = false;
	float FieldHeightCss = 0.f;
	TAttribute<int32> MaxLength;
	TAttribute<bool> bReadOnly;
	FOnTextChanged OnChanged;
	bool bCutting = false;
	TSharedPtr<SEditableText> Single;
	TSharedPtr<SMultiLineEditableText> Area;
	/** bAreaScroll: the scroll box around the text area's text. */
	TSharedPtr<class SPersonalUIScrollBox> AreaScroll;
	FIntPoint SizePx = FIntPoint::ZeroValue;

public:
	TSharedPtr<class SPersonalUIScrollBox> GetAreaScroll() const { return AreaScroll; }
};

/**
 * A slider: the track (slider_track, its middle stretched so the six marks stay at sixths) and the handle in its three looks.
 * A press on the handle drags it; a press on the track moves the handle there and drags it. Held is while dragging, also with the
 * cursor off the slider. The value goes from MinValue to MaxValue, in steps of StepSize (0: any value).
 */
class SPersonalUISlider : public SPersonalUIPressable
{
public:
	SLATE_BEGIN_ARGS(SPersonalUISlider)
		: _Value(0.f)
		, _MinValue(0.f)
		, _MaxValue(1.f)
		, _StepSize(0.f)
		, _WidthCss(170)
		, _Keys(false)
		{}
		SLATE_ARGUMENT(float, Value)
		SLATE_ARGUMENT(float, MinValue)
		SLATE_ARGUMENT(float, MaxValue)
		SLATE_ARGUMENT(float, StepSize)
		SLATE_ARGUMENT(int32, WidthCss)
		SLATE_ARGUMENT(TOptional<EPersonalUIPressLook>, ForceLook)
		/**
		 * Plan 48 (Interface Scale): the slider takes the keyboard focus when pressed, and while it has it the arrow keys move it one
		 * step (Left and Down less, Right and Up more), each move changed and committed at once. Off by default.
		 */
		SLATE_ARGUMENT(bool, Keys)
		SLATE_EVENT(FOnPersonalUIValue, OnValueChanged)
		/** Settings fixes: the press ends (a drag's end, or a click on the track): the value to keep. */
		SLATE_EVENT(FOnPersonalUIValue, OnValueCommitted)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	float GetValue() const { return Value; }
	void SetValue(float InValue);
	/** Held while dragging, also off the slider; hover over it; ready while it cannot act. */
	EPersonalUIPressLook GetSliderLook() const;
	static FName HandleName(EPersonalUIPressLook Look);
	/** The handle's left edge (its border) in pixels from the slider's left for a value, on whole pixels. */
	int32 HandleLeftPx(float InValue) const;
	int32 GetWidthPx() const { return SizePx.X; }

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return bKeys; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	/** Plan 48: one key's move (-1 less, +1 more): the value one step on, changed and committed. False when it is at its end. */
	bool StepBy(int32 Direction);

private:
	void DragTo(const FGeometry& MyGeometry, FVector2D Absolute);

	FOnPersonalUIValue OnValueCommitted;
	bool bKeys = false;
	float Value = 0.f;
	float MinValue = 0.f;
	float MaxValue = 1.f;
	float StepSize = 0.f;
	FIntPoint SizePx = FIntPoint::ZeroValue;
	int32 HandlePx = 0;
	/** Where in the handle it was taken, in pixels from its middle. */
	float GrabPx = 0.f;
	FOnPersonalUIValue OnValueChanged;
};

/** One child per cell, centered on a point in physical pixels and placed on whole pixels: the test board's layout. */
class SPersonalUIPixelCanvas : public SPanel
{
public:
	SLATE_BEGIN_ARGS(SPersonalUIPixelCanvas)
		{
			_Visibility = EVisibility::SelfHitTestInvisible;
		}
	SLATE_END_ARGS()

	SPersonalUIPixelCanvas();
	void Construct(const FArguments& InArgs, FIntPoint InSizePx);
	/** A child whose middle sits at CenterPx (physical pixels from the top left). */
	void Add(const TSharedRef<SWidget>& Widget, FVector2D CenterPx);

	virtual void OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const override;
	virtual FVector2D ComputeDesiredSize(float) const override;
	virtual FChildren* GetChildren() override { return &Children; }

private:
	TSlotlessChildren<SWidget> Children;
	TArray<FVector2D> Centers;
	FIntPoint SizePx = FIntPoint::ZeroValue;
};
