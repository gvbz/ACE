#pragma once

#include "CoreMinimal.h"

/**
 * New interface: the sizes of the theme per Interface Scale step, in physical pixels. Interface Scale is any whole percent from 80
 * to 120 (2026-12-11). Each size is round(css px * step / 100), a half rounded to the even number, so lines stay on whole
 * pixels. This is the one place the client keeps them.
 */
namespace PersonalUISizes
{
	/** The Interface Scale range, in percent, by 1. */
	inline constexpr int32 MinStep = 80;
	inline constexpr int32 MaxStep = 120;
	/** The made steps: Interface Scale's baked textures (Data/Personal/UI/Textures/<step>/). */
	inline constexpr int32 NumMadeSteps = 3;
	inline constexpr int32 MadeSteps[NumMadeSteps] = {80, 100, 120};
	/**
	 * Every baked texture set on disk: the made steps, and 140 and 160, which only the Shortcut Menu's own scale draws with
	 * (loaded the first time it needs them).
	 */
	inline constexpr int32 NumTextureSets = 5;
	inline constexpr int32 TextureSets[NumTextureSets] = {80, 100, 120, 140, 160};

	/** A whole percent from 80 to 120. */
	bool IsStep(int32 Step);
	/** 80, 100 or 120. */
	bool IsMadeStep(int32 Step);
	/** 80, 100, 120, 140 or 160: a folder of baked textures. */
	bool IsTextureSet(int32 Step);
	/**
	 * The made step whose band and corner sizes are a step's own: 80 for 80 to 87%, 100 for 88 to 112%, 120 for 113 to 120%. The
	 * nine-slices, tiles and flat lines are drawn 1:1 from it.
	 */
	int32 MatchingMadeStep(int32 Step);
	/** The made step a step's art is resampled from: the step itself when made, else the next larger (100 for 81 to 99%, 120 above). */
	int32 ResampleSourceStep(int32 Step);
	/** round(Value), a half to the even number, as the size table. */
	int32 RoundPx(double Value);

	enum class ESize : uint8
	{
		FrameFull,
		FrameThin,
		Outline,
		TitleBarHeight,
		TitleBarPadding,
		WindowButton,
		WindowButtonSpace,
		TitleLine,
		ButtonHeight,
		ButtonMinWidth,
		ButtonPadding,
		ButtonFrame,
		ButtonFrameLow,
		ConfirmWidthThin,
		ConfirmWidthFull,
		ConfirmPaddingY,
		ConfirmPaddingX,
		GapTextButtons,
		GapButtons,
		Space1,
		Space2,
		Space3,
		Space4,
		Space5,
		Space6,
		ItemSlot,
		RowHeight,
		TabHeight,
		ScrollbarWidth,
		// Stage B2: the shared controls.
		Gem,
		GemSmall,
		GemBand,
		GemSymbol,
		CheckBox,
		ToggleWidth,
		ToggleHeight,
		ControlHeight,
		InputLowHeight,
		MenuRowHeight,
		ListRowHeight,
		TabHeightB2,
		TabChamfer,
		TabLine,
		ScrollArrow,
		SliderTrack,
		SliderHandle,
		SliderHandleHeight,
		TooltipWidth,
		Count
	};

	struct FSizeRow
	{
		ESize Size;
		/** The row's name in the theme's README. */
		const TCHAR* Name;
		/** Not always whole: the gem band is 4.5. */
		float Css;
	};

	/** Every row, in the README's order. */
	TConstArrayView<FSizeRow> Table();

	/** The size in physical pixels at a percent: round(css * percent / 100), a half to even (the 100% value for 0 or less). */
	int32 Px(ESize Size, int32 Step);

	/** A CSS px value at a percent, rounded to whole pixels as the table is (a half to even). For sizes that are not in the table. */
	int32 CssPx(float Css, int32 Step);

	/**
	 * The Shortcut Menu's own rule at its effective percent (Interface Scale times its own scale), as before the Interface Scale build (gvbz, 2026-12-11):
	 * a half rounds up. Every size the menu works out for itself goes through it.
	 */
	int32 CssPxHalfUp(float Css, int32 Percent);

	/**
	 * The regular text size, in css px, and its line: body text, list rows, table cells, value rows, check box, radio and field
	 * labels, input text, drop-down text, button text, menu rows, names in text. 15/21 since 2026-11-29 (gvbz: list rows at 16 read
	 * as large as their 18 px headings; it was 16/21 from 2026-11-27, 15/20 before). Every such text takes its size from here.
	 */
	inline constexpr int32 TextCss = 15;
	inline constexpr int32 TextLineCss = 21;
	/**
	 * The names that stay larger than the regular text (2026-11-29): the pack window's name, the Shortcut Menu's name and the tooltip
	 * title, bold 16/21.
	 */
	inline constexpr int32 NameCss = 16;
	inline constexpr int32 NameLineCss = 21;
	/** A value row (`stat row`: a label left, a value right), in css px: 28 since 2026-11-27 (was 26). */
	inline constexpr int32 ValueRowCss = 28;

	enum class EText : uint8
	{
		Title,
		Body,
		Button,
		Caption,
		Name,
		Count
	};

	struct FTextRow
	{
		EText Text;
		const TCHAR* Name;
		bool bBold;
		int32 Css;
		int32 LineHeightCss;
		/** Slate's letter spacing: thousandths of an em. */
		int32 LetterSpacing;
		FColor Color;
		bool bShadow;
	};

	TConstArrayView<FTextRow> Texts();
	const FTextRow& Text(EText Text);

	/** Slate font size inside a piece's scaler (which applies the step): css px * 0.75. */
	float FontSize(EText Text);
	/** Line height in physical pixels at a step. */
	int32 LineHeightPx(EText Text, int32 Step);
}
