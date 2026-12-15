// New interface, Hover Descriptions: the card laid out at a step (PersonalUIHoverCard.h). The places and spacing are those of the
// approved 304 px design (Personal/UI_Theme/Mockups/Tools/Mockups_2026-12-12_item_summary_2.py), each scaled by 351/304 to a whole
// css px (gvbz, 2026-12-14: the whole card scaled by 15/13; Mockups_2026-12-14_hover_scaled_standard.py), with the text sizes of EFont.
#include "Personal/UI/PersonalUIHoverCard.h"
#include "Personal/UI/PersonalUISizes.h"

// Inside the card's namespace: its names are seen with no using directive, which a unity build would carry into the next file.
namespace PersonalUIHoverCard::LayoutData
{

	/** A size or distance of the 304 design at the card's size. */
	float U(float DesignCss)
	{
		return Scaled(DesignCss);
	}

	const float W = float(WidthCss);
	const float Side = U(12.f);

	struct FPen
	{
		FLayout& Out;
		int32 Step;
		FMeasure Measure;
		/** The running top, css px. */
		float Y = 0.f;

		int32 P(float Css) const { return PersonalUISizes::CssPx(Css, Step); }
		int32 Wide(const FString& Text, EFont Font) const { return Text.IsEmpty() ? 0 : Measure(Text, Font); }

		/** A text with its left (or, bRight, its right) edge at X css px, its top at YCss; its width in pixels. */
		int32 Text(float X, float YCss, const FString& InText, EFont Font, FColor Color, bool bRight = false, int32 ShiftPx = 0)
		{
			if (InText.IsEmpty())
			{
				return 0;
			}
			const int32 Width = Wide(InText, Font);
			FOp& Op = Out.Ops.AddDefaulted_GetRef();
			Op.Kind = EOp::Text;
			Op.Text = InText;
			Op.Font = Font;
			Op.Color = Color;
			const int32 Left = (bRight ? P(X) - Width : P(X)) + ShiftPx;
			const int32 Top = P(YCss);
			Op.Rect = FIntRect(Left, Top, Left + Width, Top + P(float(FontCss(Font)) * 1.3f));
			return Width;
		}

		FOp& Box(EOp Kind, float X0, float Y0, float X1, float Y1)
		{
			FOp& Op = Out.Ops.AddDefaulted_GetRef();
			Op.Kind = Kind;
			Op.Rect = FIntRect(P(X0), P(Y0), P(X1), P(Y1));
			return Op;
		}

		void Rule(bool bFade)
		{
			FOp& Op = Box(bFade ? EOp::FadeRule : EOp::Fill, Side, Y + U(6.f), W - Side, Y + U(6.f));
			Op.Rect.Max.Y = Op.Rect.Min.Y + FMath::Max(1, P(1.f));
			Op.Color = bFade ? LineColor() : DimLineColor();
			Y += U(14.f);
		}

		void Bar(float Share, FColor Color)
		{
			FOp& Ground = Box(EOp::Plate, Side, Y + U(21.f), W - Side, Y + U(25.f));
			Ground.Color = Ground.Edge = FColor(34, 30, 26);
			Ground.Radius = P(1.f);
			if (Share > 0.f)
			{
				FOp& Fill = Box(EOp::Plate, Side, Y + U(21.f), Side + (W - 2.f * Side) * FMath::Clamp(Share, 0.f, 1.f), Y + U(25.f));
				Fill.Rect.Max.X = FMath::Max(Fill.Rect.Max.X, Fill.Rect.Min.X + 1);
				Fill.Color = Fill.Edge = Color;
				Fill.Radius = P(1.f);
			}
		}

		/** A row's light band while it is hovered with the card held: 4 design px inside the card's sides, the row's height. */
		void Hot(int32 Spell)
		{
			FHot& H = Out.Hots.AddDefaulted_GetRef();
			H.Rect = FIntRect(P(U(4.f)), P(Y - U(1.f)), P(W - U(4.f)), P(Y - U(1.f)) + P(U(20.f)));
			H.Spell = Spell;
		}
	};

	void LayRows(FPen& Pen, const FSection& S, bool bHot)
	{
		const int32 Inner = Pen.P(W - 2.f * Side);
		for (int32 Index = 0; Index < S.Rows.Num(); ++Index)
		{
			const FRow& R = S.Rows[Index];
			float& Y = Pen.Y;
			switch (R.Kind)
			{
			case ERow::Big:
			{
				const int32 Value = Pen.Text(W - Side, Y, R.Value, EFont::Bold21, InkColor(R.ValueInk), true);
				Pen.Text(Side, Y + U(4.f), Fit(R.Label, EFont::Regular15, Inner - Value - Pen.P(U(10.f)), Pen.Measure), EFont::Regular15, InkColor(R.LabelInk));
				Y += U(26.f);
				break;
			}
			case ERow::Row:
			{
				// The value keeps its place; the label is cut to what is left. A value wider than half the row is cut first.
				const FString Value = Fit(R.Value, EFont::Bold15, R.Label.IsEmpty() ? Inner : Inner - Pen.P(U(60.f)), Pen.Measure);
				const int32 ValueW = Pen.Text(W - Side, Y, Value, EFont::Bold15, InkColor(R.ValueInk), true);
				Pen.Text(Side, Y, Fit(R.Label, EFont::Regular15, Inner - (ValueW ? ValueW + Pen.P(U(10.f)) : 0), Pen.Measure), EFont::Regular15, InkColor(R.LabelInk));
				Y += U(20.f);
				break;
			}
			case ERow::Title:
			{
				const int32 Right = Pen.Text(W - Side, Y, R.Value, EFont::Regular14, InkColor(EInk::Muted), true);
				Pen.Text(Side, Y, Fit(R.Label, EFont::Bold14, Inner - (Right ? Right + Pen.P(U(10.f)) : 0), Pen.Measure), EFont::Bold14, InkColor(R.LabelInk));
				Y += U(20.f);
				break;
			}
			case ERow::Protection:
			{
				// Two columns; the run of protection rows is laid out here in one go.
				const float Half = FMath::FloorToFloat((W - 2.f * Side) / 2.f);
				int32 Cell = 0;
				for (; Index < S.Rows.Num() && S.Rows[Index].Kind == ERow::Protection; ++Index, ++Cell)
				{
					const FRow& Each = S.Rows[Index];
					const float X = Cell % 2 == 0 ? Side : Side + U(6.f) + Half;
					FOp& Icon = Pen.Box(EOp::ProtectionIcon, X, Y, X + U(16.f), Y + U(16.f));
					Icon.Rect.Max = Icon.Rect.Min + FIntPoint(Pen.P(U(16.f)), Pen.P(U(16.f)));
					Icon.Id = Each.Icon;
					const int32 NumberW = Pen.Text(X + Half - U(6.f), Y, Each.Value, EFont::Bold15, InkColor(Each.ValueInk), true);
					Pen.Text(X + U(22.f), Y, Fit(Each.Label, EFont::Regular14, Pen.P(Half - U(36.f)) - NumberW, Pen.Measure), EFont::Regular14, InkColor(Each.LabelInk));
					if (Cell % 2 == 1)
					{
						Y += U(21.f);
					}
				}
				if (Cell % 2 == 1)
				{
					Y += U(21.f);
				}
				--Index;
				break;
			}
			case ERow::Chips:
			{
				// Each plate as wide as its text with 7 design px at the sides, 6 apart; a plate that does not fit starts a new row.
				int32 X = Pen.P(Side);
				const int32 Right = Pen.P(W - Side), Pad = Pen.P(U(7.f)), Gap = Pen.P(U(6.f));
				for (const FString& Tag : R.Items)
				{
					const FString Text = Fit(Tag, EFont::Bold14, Inner - 2 * Pad, Pen.Measure);
					const int32 Wide = Pen.Wide(Text, EFont::Bold14) + 2 * Pad;
					if (X + Wide > Right && X > Pen.P(Side))
					{
						X = Pen.P(Side);
						Y += U(24.f);
					}
					FOp& Plate = Pen.Out.Ops.AddDefaulted_GetRef();
					Plate.Kind = EOp::Plate;
					Plate.Rect = FIntRect(X, Pen.P(Y), X + Wide, Pen.P(Y) + Pen.P(U(20.f)));
					Plate.Color = FColor(40, 33, 24);
					Plate.Edge = DimLineColor();
					Plate.Radius = Pen.P(3.f);
					Pen.Text(0.f, Y + U(3.f), Text, EFont::Bold14, InkColor(EInk::Gold), false, X + Pad);
					X += Wide + Gap;
				}
				Y += U(26.f);
				break;
			}
			case ERow::Cells:
			{
				// A cell is as wide as one of Across in the row, however few there are (a Ratings cell is a quarter of the row).
				const int32 Num = R.Items.Num();
				const int32 Across = R.Across > 0 ? FMath::Max(R.Across, Num) : Num;
				const float CellW = Across > 0 ? (W - 2.f * Side) / Across : 0.f;
				for (int32 I = 0; I < Num; ++I)
				{
					const float X = Side + I * CellW;
					FOp& Plate = Pen.Box(EOp::Plate, X + U(2.f), Y, X + CellW - U(2.f), Y + U(36.f));
					Plate.Color = FColor(30, 25, 19);
					Plate.Edge = FColor(60, 50, 36);
					Plate.Radius = Pen.P(2.f);
					const int32 Room = Plate.Rect.Width() - Pen.P(U(4.f));
					const int32 Middle = (Plate.Rect.Min.X + Plate.Rect.Max.X) / 2;
					const FString Value = Fit(R.Items[I], EFont::Bold17, Room, Pen.Measure);
					Pen.Text(0.f, Y + U(2.f), Value, EFont::Bold17, InkColor(R.ItemInks.IsValidIndex(I) ? R.ItemInks[I] : EInk::White), false, Middle - Pen.Wide(Value, EFont::Bold17) / 2);
					const FString Label = Fit(R.Items2.IsValidIndex(I) ? R.Items2[I] : FString(), EFont::Regular12, Room, Pen.Measure);
					Pen.Text(0.f, Y + U(20.f), Label, EFont::Regular12, InkColor(EInk::Muted), false, Middle - Pen.Wide(Label, EFont::Regular12) / 2);
				}
				Y += U(42.f);
				break;
			}
			case ERow::Spell:
			{
				if (bHot && R.Icon != 0)
				{
					Pen.Hot(R.Icon);
				}
				FOp& Icon = Pen.Box(EOp::SpellIcon, Side, Y, Side + U(16.f), Y + U(16.f));
				Icon.Rect.Max = Icon.Rect.Min + FIntPoint(Pen.P(U(16.f)), Pen.P(U(16.f)));
				Icon.Id = R.Icon;
				const int32 Note = Pen.Text(W - Side, Y + U(1.f), R.Value, EFont::Regular13, InkColor(EInk::Muted), true);
				Pen.Text(U(34.f), Y, Fit(R.Label, EFont::Regular15, Pen.P(W - U(46.f)) - (Note ? Note + Pen.P(U(8.f)) : 0), Pen.Measure), EFont::Regular15, InkColor(R.LabelInk));
				Y += U(20.f);
				break;
			}
			case ERow::Bar:
			{
				Pen.Text(Side, Y, R.Label, EFont::Regular15, InkColor(EInk::Muted));
				Pen.Text(W - Side, Y, R.Value, EFont::Bold15, InkColor(EInk::White), true);
				Pen.Bar(R.Share, R.bBlue ? ManaColor() : InkColor(EInk::Gold));
				if (!R.Note.IsEmpty())
				{
					Pen.Text(Side, Y + U(29.f), Fit(R.Note, EFont::Regular13, Inner, Pen.Measure), EFont::Regular13, InkColor(EInk::Muted));
					Y += U(46.f);
				}
				else
				{
					Y += U(32.f);
				}
				break;
			}
			case ERow::Note:
				if (bHot && S.Id == ESection::Enchantments)
				{
					Pen.Hot(0);
				}
				Pen.Text(Side, Y, Fit(R.Label, EFont::Regular14, Inner, Pen.Measure), EFont::Regular14, InkColor(R.LabelInk));
				Y += U(20.f);
				break;
			case ERow::Para:
			{
				const EFont Font = R.bSmall ? EFont::Regular14 : EFont::Regular15;
				TArray<FString> Lines = Wrap(R.Label, Font, Inner, Pen.Measure);
				if (Lines.Num() > R.MaxLines)
				{
					// The last line that shows ends with ...; it loses letters only when the dots do not fit.
					Lines.SetNum(FMath::Max(1, R.MaxLines));
					FString& Last = Lines.Last();
					Last = Pen.Wide(Last + TEXT("..."), Font) <= Inner ? Last + TEXT("...") : Fit(Last + TEXT(" more words"), Font, Inner, Pen.Measure);
				}
				for (const FString& Line : Lines)
				{
					Pen.Text(Side, Y, Line, Font, InkColor(R.LabelInk));
					Y += U(18.f);
				}
				Y += U(2.f);
				break;
			}
			case ERow::Foot:
			{
				const int32 Word = Pen.Text(Side, Y, TEXT("Value"), EFont::Regular15, InkColor(EInk::Muted));
				const int32 Space = Pen.P(U(5.f));
				const int32 Burden = Pen.Text(W - Side, Y, R.Value, EFont::Bold15, InkColor(EInk::White), true);
				const int32 BurdenWord = Pen.Wide(TEXT("Burden"), EFont::Regular15);
				// The value is cut before it reaches the word Burden.
				const int32 Room = Inner - Word - Space - Burden - Space - BurdenWord - Pen.P(U(10.f));
				Pen.Text(Side, Y, Fit(R.Label, EFont::Bold15, Room, Pen.Measure), EFont::Bold15, InkColor(EInk::White), false, Word + Space);
				Pen.Text(W - Side, Y, TEXT("Burden"), EFont::Regular15, InkColor(EInk::Muted), true, -(Burden + Space));
				Y += U(22.f);
				break;
			}
			}
		}
	}
}

namespace PersonalUIHoverCard
{
float Scaled(float DesignCss)
{
	return FMath::RoundToFloat(DesignCss * float(WidthCss) / float(DesignWidthCss));
}

int32 FontCss(EFont Font)
{
	switch (Font)
	{
	case EFont::Regular12: return 12;
	case EFont::Regular13: return 13;
	case EFont::Regular14: case EFont::Bold14: return 14;
	case EFont::Bold17: return 17;
	case EFont::Bold21: return 21;
	default: return 15;
	}
}

bool FontBold(EFont Font)
{
	return Font == EFont::Bold14 || Font == EFont::Bold15 || Font == EFont::Bold17 || Font == EFont::Bold21;
}

FColor InkColor(EInk Ink)
{
	switch (Ink)
	{
	// The tooltip's text colors (PersonalUIText::InkMuted, Gold100, Ink).
	case EInk::Muted: return FColor(0xA8, 0xA4, 0x9A);
	case EInk::Gold: return FColor(0xF6, 0xEA, 0xB3);
	// The card's own (Personal/UI_Theme/Palette_Additions.md).
	case EInk::Green: return FColor(118, 204, 112);
	case EInk::Red: return FColor(226, 96, 84);
	case EInk::Spell: return FColor(130, 176, 255);
	default: return FColor(0xF9, 0xF9, 0xF3);
	}
}

FColor LineColor()
{
	// The palette's thin line (PersonalUIPaint::ThinLine).
	return FColor(0x90, 0x78, 0x54);
}

FColor DimLineColor()
{
	return FColor(84, 72, 54);
}

FColor ManaColor()
{
	return FColor(86, 150, 236);
}

FColor BandColor()
{
	// The Shift mock-up's band: a warm white at 13% over the card's ground.
	return FColor(255, 236, 180, 34);
}

FString Fit(const FString& Text, EFont Font, int32 WidthPx, FMeasure Measure)
{
	if (Text.IsEmpty() || Measure(Text, Font) <= WidthPx)
	{
		return Text;
	}
	FString Cut = Text;
	while (!Cut.IsEmpty() && Measure(Cut + TEXT("..."), Font) > WidthPx)
	{
		Cut.LeftChopInline(1);
	}
	return Cut.TrimEnd() + TEXT("...");
}

TArray<FString> Wrap(const FString& Text, EFont Font, int32 WidthPx, FMeasure Measure)
{
	TArray<FString> Words, Out;
	Text.ParseIntoArray(Words, TEXT(" "), true);
	FString Line;
	for (const FString& Word : Words)
	{
		const FString Longer = Line.IsEmpty() ? Word : Line + TEXT(" ") + Word;
		if (Line.IsEmpty() || Measure(Longer, Font) <= WidthPx)
		{
			Line = Longer;
		}
		else
		{
			Out.Add(Line);
			Line = Word;
		}
	}
	if (!Line.IsEmpty())
	{
		Out.Add(Line);
	}
	return Out;
}

FLayout Lay(const FCard& Card, int32 Step, FMeasure Measure)
{
	// Inside the function, so the names do not reach the next file of a unity file.
	using namespace LayoutData;
	FLayout Out;
	Out.Step = Step;
	FPen Pen{Out, Step, Measure};
	// The head: the icon with its thin line, the name on one or two lines, the muted line under it.
	FOp& Edge = Pen.Box(EOp::Plate, U(11.f), U(11.f), U(45.f), U(45.f));
	Edge.Color = FColor(0, 0, 0, 0);
	Edge.Edge = LineColor();
	FOp& Icon = Pen.Box(EOp::HeadIcon, U(12.f), U(12.f), U(44.f), U(44.f));
	Icon.Rect.Max = Icon.Rect.Min + FIntPoint(Pen.P(U(32.f)), Pen.P(U(32.f)));
	Out.Ops[0].Rect = FIntRect(Icon.Rect.Min - FIntPoint(Pen.P(1.f), Pen.P(1.f)), Icon.Rect.Max + FIntPoint(Pen.P(1.f), Pen.P(1.f)));
	const int32 NameRoom = Pen.P(W - U(66.f));
	TArray<FString> Name = Wrap(Card.Name, EFont::Bold17, NameRoom, Measure);
	if (Name.Num() > 2)
	{
		// A name too long for two lines: the second ends with ...
		FString Rest = Name[1];
		for (int32 I = 2; I < Name.Num(); ++I)
		{
			Rest += TEXT(" ") + Name[I];
		}
		Name.SetNum(2);
		Name[1] = Rest;
	}
	float Y = U(10.f);
	for (const FString& Line : Name)
	{
		Pen.Text(U(54.f), Y, Fit(Line, EFont::Bold17, NameRoom, Measure), EFont::Bold17, InkColor(EInk::Gold));
		Y += U(19.f);
	}
	if (Name.IsEmpty())
	{
		Y += U(19.f);
	}
	Pen.Text(U(54.f), Y + U(1.f), Fit(Card.Sub, EFont::Regular14, NameRoom, Measure), EFont::Regular14, InkColor(EInk::Muted));
	Pen.Y = FMath::Max(U(48.f), Y + U(18.f));
	// A rule before every section: the fading one under the head, a plain one between sections and over the foot.
	// Only an item's card has parts that open a second window (a spell's card has nothing to open).
	const bool bHot = Card.Icon.Spell == 0;
	bool bFirst = true;
	bool bFootLast = false;
	for (const FSection& S : Card.Sections)
	{
		Pen.Rule(bFirst && S.Id != ESection::Foot);
		bFirst = false;
		LayRows(Pen, S, bHot);
		bFootLast = S.Id == ESection::Foot;
	}
	Pen.Y += bFootLast ? U(6.f) : Card.Sections.IsEmpty() ? U(8.f) : U(4.f);
	Out.Size = FIntPoint(Pen.P(W), Pen.P(Pen.Y));
	return Out;
}

FLayout LayEnchantments(const TArray<FEnchantLine>& Lines, int32 Step, FMeasure Measure)
{
	// As the Shift mock-up's window (Mockups_2026-12-12_item_summary_2.py, enchants()), at the card's sizes.
	using namespace LayoutData;
	FLayout Out;
	Out.Step = Step;
	FPen Pen{Out, Step, Measure};
	const int32 Inner = Pen.P(W - 2.f * Side);
	const int32 Right = Pen.Text(W - Side, U(13.f), FString::Printf(TEXT("%d active"), Lines.Num()), EFont::Regular14, InkColor(EInk::Muted), true);
	Pen.Text(Side, U(10.f), Fit(TEXT("Enchantments"), EFont::Bold17, Inner - Right - Pen.P(U(10.f)), Measure), EFont::Bold17, InkColor(EInk::Gold));
	Pen.Y = U(30.f);
	Pen.Rule(true);
	for (const FEnchantLine& Line : Lines)
	{
		Pen.Text(Side, Pen.Y, Fit(Line.Name, EFont::Regular15, Inner, Measure), EFont::Regular15, InkColor(EInk::Spell));
		Pen.Y += U(18.f);
		if (Line.bSentence)
		{
			// The game's sentence: at most two lines, the second cut with ...
			TArray<FString> Wrapped = Wrap(Line.Effect, EFont::Regular14, Inner, Measure);
			if (Wrapped.Num() > 2)
			{
				Wrapped.SetNum(2);
				FString& Last = Wrapped.Last();
				Last = Pen.Wide(Last + TEXT("..."), EFont::Regular14) <= Inner ? Last + TEXT("...") : Fit(Last + TEXT(" more words"), EFont::Regular14, Inner, Measure);
			}
			for (int32 I = 0; I < Wrapped.Num(); ++I)
			{
				Pen.Text(Side, Pen.Y, Wrapped[I], EFont::Regular14, InkColor(EInk::Muted));
				Pen.Y += I + 1 < Wrapped.Num() ? U(16.f) : 0.f;
			}
		}
		else
		{
			Pen.Text(Side, Pen.Y, Fit(Line.Effect, EFont::Regular14, Inner, Measure), EFont::Regular14, InkColor(EInk::Muted));
		}
		Pen.Y += U(21.f);
	}
	Pen.Y += U(3.f);
	Out.Size = FIntPoint(Pen.P(W), Pen.P(Pen.Y));
	return Out;
}

int32 FLayout::HotAt(FIntPoint Px) const
{
	for (int32 I = 0; I < Hots.Num(); ++I)
	{
		if (Hots[I].Rect.Contains(Px))
		{
			return I;
		}
	}
	return INDEX_NONE;
}

TArray<FString> FLayout::Texts() const
{
	TArray<const FOp*> Sorted;
	for (const FOp& Op : Ops)
	{
		if (Op.Kind == EOp::Text)
		{
			Sorted.Add(&Op);
		}
	}
	Sorted.StableSort([](const FOp& A, const FOp& B) { return A.Rect.Min.Y != B.Rect.Min.Y ? A.Rect.Min.Y < B.Rect.Min.Y : A.Rect.Min.X < B.Rect.Min.X; });
	TArray<FString> Out;
	for (const FOp* Op : Sorted)
	{
		Out.Add(Op->Text);
	}
	return Out;
}

const FOp* FLayout::FindText(const FString& Text) const
{
	return Ops.FindByPredicate([&Text](const FOp& Op) { return Op.Kind == EOp::Text && Op.Text == Text; });
}
}
