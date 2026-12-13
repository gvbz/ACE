// New interface, stage G (2026-11-30): the examine window (PersonalUIExamine.h). Numbers in comments are css px at 100%, in the
// window's inside (the references' body at 52,92 of their canvas).
#include "Personal/UI/PersonalUIExamine.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIBackpackRig.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUISelfRatings.h"
#include "Personal/UI/PersonalUIAuto.h"
#include "Personal/UI/PersonalUIServerWindows.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowFrame.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACEInputBindings.h"
#include "ACESession.h"
#include "ACETypes.h"
#include "UI/ACEAppraisalFormatting.h"
#include "UI/ACEUIResourceResolver.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIExamineData
{
	int32 Css(float Value, int32 Step)
	{
		return PersonalUISizes::CssPx(Value, Step);
	}

	/** Plan 46: the text's left and right edges in pixels of the inside, every kind. */
	int32 EdgeLeftPx(int32 Step)
	{
		return Css(PersonalUIExamine::MarginCss, Step);
	}
	int32 EdgeRightPx(int32 InsideW, int32 Step)
	{
		return InsideW - PersonalUISizes::Px(PersonalUISizes::ESize::ScrollbarWidth, Step) - Css(PersonalUIExamine::MarginCss, Step);
	}


	float Units(int32 Px)
	{
		return PersonalUIScale::Units(Px);
	}

	FText Txt(const FString& S)
	{
		return FText::FromString(S);
	}

	FLinearColor Srgb(uint32 Hex)
	{
		return FLinearColor::FromSRGBColor(FColor(uint8(Hex >> 16), uint8(Hex >> 8), uint8(Hex), 255));
	}

	/** The palette's value color (#79d279), as the Character pages draw values. */
	FLinearColor ValueColor()
	{
		return Srgb(0x79D279);
	}

	PersonalUIFonts::FSpec Spec(bool bBold, float CssSize, float LineCss)
	{
		PersonalUIFonts::FSpec S;
		S.bBold = bBold;
		S.Css = CssSize;
		S.LineCss = LineCss;
		return S;
	}

	PersonalUIFonts::FSpec BoldText()
	{
		return Spec(true, float(PersonalUISizes::TextCss), float(PersonalUISizes::TextLineCss));
	}

	/** Retail's text colors in the theme: white is the ink; its green, red and yellow stay. */
	FLinearColor Themed(const FLinearColor& Retail)
	{
		return Retail.Equals(FLinearColor::White, 0.01f) ? PersonalUIText::Ink() : Retail;
	}

	/** The same for a value: white is the value color. */
	FLinearColor ThemedValue(const FLinearColor& Retail)
	{
		return Retail.Equals(FLinearColor::White, 0.01f) ? ValueColor() : Retail;
	}

	TSharedRef<SBox> CenteredLine(const TAttribute<FText>& Text, const FSlateFontInfo& Font, const FLinearColor& Color, int32 BoxH, int32 Step, EHorizontalAlignment Align)
	{
		const int32 Top = PersonalUITextCenter::TextTopPx(0.f, float(BoxH), Font, Step);
		return SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(Align).VAlign(VAlign_Top).Padding(0.f, Units(Top), 0.f, 0.f)
			[
				SNew(STextBlock).Text(Text).Font(Font).ColorAndOpacity(FSlateColor(Color))
			];
	}

	/** Words broken into lines no wider than WidthPx as CSS breaks them; a line break in the text starts a new line. */
	TArray<FString> Wrap(const FString& Text, const PersonalUIFonts::FSpec& S, int32 WidthPx, int32 Step)
	{
		TArray<FString> Out;
		TArray<FString> Paragraphs;
		Text.ParseIntoArray(Paragraphs, TEXT("\n"), false);
		for (const FString& Paragraph : Paragraphs)
		{
			TArray<FString> Words;
			Paragraph.ParseIntoArrayWS(Words);
			FString Line;
			for (const FString& W : Words)
			{
				const FString Try = Line.IsEmpty() ? W : Line + TEXT(" ") + W;
				if (!Line.IsEmpty() && PersonalUIFonts::WidthPx(Try, S, Step) > WidthPx)
				{
					Out.Add(Line);
					Line = W;
				}
				else
				{
					Line = Try;
				}
			}
			Out.Add(Line);
		}
		return Out;
	}

	/** A box with a 1 css px thin-line ring (the level box). */
	class SPersonalUIExamineBox : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIExamineBox)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			const float L = float(FMath::Max(1, Css(1.f, PersonalUIScale::Step())));
			const FLinearColor C = PersonalUIPaint::ThinLine();
			const FSlateBrush* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 0.f, 0.f, float(Size.X), L), White, ESlateDrawEffect::None, C);
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 0.f, float(Size.Y) - L, float(Size.X), L), White, ESlateDrawEffect::None, C);
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, 0.f, 0.f, L, float(Size.Y)), White, ESlateDrawEffect::None, C);
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(Size.X) - L, 0.f, L, float(Size.Y)), White, ESlateDrawEffect::None, C);
			return Layer + 1;
		}
	};

	/**
	 * 2026-11-30 (gvbz, audit): the line under a spell's or a player's header block: the same line as under the window's title (the title
	 * bar piece's last two rows: its bright row and its shadow row), across the inside.
	 */
	class SPersonalUIExamineLine : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIExamineLine)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
		SLATE_END_ARGS()
		void Construct(const FArguments&) {}
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			const int32 Bar = PersonalUISizes::Px(PersonalUISizes::ESize::TitleBarHeight, PersonalUIScale::Step());
			// The title bar piece with its foot on this widget's foot, cut to the widget: only its line shows.
			Out.PushClip(FSlateClippingZone(G));
			PersonalUIControlsData::PaintBox(Out, Layer, G, TEXT("titlebar"), 0, Size.Y - Bar, Size.X, Bar);
			Out.PopClip();
			return Layer + 1;
		}
	};

	/** Server windows run 2: how much of the model's colors is drawn (1 = as captured). */
	constexpr float ModelFade = 0.65f;

	/** The 3D model's picture (a scene capture: premultiplied, the opacity inverted, as the Backpack's model). */
	class SPersonalUIExamineModel : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPersonalUIExamineModel)
			{
				_Visibility = EVisibility::HitTestInvisible;
			}
			SLATE_ATTRIBUTE(const FSlateBrush*, Brush)
		SLATE_END_ARGS()
		void Construct(const FArguments& InArgs) { Brush = InArgs._Brush; }
		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
		{
			const FSlateBrush* B = Brush.Get(nullptr);
			if (!B)
			{
				return Layer;
			}
			const FIntPoint Size = PersonalUIPaint::SizePx(G);
			// Audit fixes 2 (gvbz, 2026-11-30; Examine_Creature_retail.png): the whole picture fits inside the box in its own shape (as tall
			// as the box, or as wide when that is less), centered across, from the box's top: never cut at the sides or the bottom.
			const float Aspect = float(PersonalUIBackpackRig::TargetW) / float(PersonalUIBackpackRig::TargetH);
			const float H = FMath::Min(float(Size.Y), float(Size.X) / Aspect), W = H * Aspect;
			Out.PushClip(FSlateClippingZone(G));
			ON_SCOPE_EXIT { Out.PopClip(); };
			// Behind the rows. Server windows run 2 (gvbz): slightly faded. The capture is premultiplied, so the tint scales its colors
			// (the model darker on the dark ground) without touching its outline.
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, (float(Size.X) - W) * 0.5f, 0.f, W, H), B,
				ESlateDrawEffect::InvertAlpha | ESlateDrawEffect::PreMultipliedAlpha, FLinearColor(ModelFade, ModelFade, ModelFade, 1.f));
			return Layer + 1;
		}
	private:
		TAttribute<const FSlateBrush*> Brush;
	};

	/** Gvbz's texts (the references): retail's "(100 %)" reads "(100%)"; "Radiant Blood ~ Master" reads "Radiant Blood, Master". */
	FString HealthText(const FString& Retail)
	{
		FString Out = Retail;
		Out.ReplaceInline(TEXT(" %)"), TEXT("%)"));
		return Out;
	}

	FString NoColon(const FString& Label)
	{
		FString Out = Label;
		Out.RemoveFromEnd(TEXT(":"));
		return Out;
	}
}

namespace PersonalUIExamine
{
using namespace PersonalUIExamineData;

// ---------------------------------------------------------------------------------------------------------------------------
// The model

FModel ItemModel(const FACEAppraisalInfo& Info, UACEDatSubsystem* Dat, const FACEPlayerVitals* Viewer)
{
	FModel M;
	M.Kind = EKind::Item;
	M.Guid = Info.ObjectGuid;
	M.Title = ACEAppraisalFormatting::ExaminationName(Info);
	// Value and Burden as retail writes them, as rows (the drawing): the value at the right.
	M.TopRows.Add({TEXT("Value"), Info.bHasValue ? FText::AsNumber(Info.Value).ToString() : FString(TEXT("???")), ValueColor()});
	M.TopRows.Add({TEXT("Burden"), Info.bHasBurden ? FText::AsNumber(Info.Burden).ToString() : FString(TEXT("Unknown")), ValueColor()});
	// Every other line of retail's item text (ItemExaminationText without Value and Burden), its colors as retail's (ItemTextColors).
	const FString Text = ACEAppraisalFormatting::ItemExaminationText(Info, Dat, false, false, Viewer);
	const TArray<FLinearColor> Colors = ACEAppraisalFormatting::ItemTextColors(Info, Text);
	TArray<FString> Raw;
	Text.ParseIntoArray(Raw, TEXT("\n"), false);
	int32 At = 0;
	bool bWorkmanshipTaken = false;
	for (const FString& Line : Raw)
	{
		const FLinearColor Color = Colors.IsValidIndex(At) ? Colors[At] : FLinearColor::White;
		At += Line.Len() + 1;
		// Workmanship as a row (the drawing), once: the first line that starts with it.
		if (!bWorkmanshipTaken && Line.StartsWith(TEXT("Workmanship: ")))
		{
			bWorkmanshipTaken = true;
			M.TopRows.Add({TEXT("Workmanship"), Line.RightChop(13), ValueColor()});
			continue;
		}
		M.Lines.Add({Line, Themed(Color)});
	}
	// A paragraph left empty by the row taken out (its lines were the paragraph): no double gap, none at the start or the end.
	TArray<FLine> Lines;
	for (const FLine& L : M.Lines)
	{
		if (L.Text.TrimStartAndEnd().IsEmpty())
		{
			if (Lines.Num() && !Lines.Last().Text.IsEmpty())
			{
				Lines.Add({FString(), FLinearColor::White});
			}
			continue;
		}
		Lines.Add(L);
	}
	while (Lines.Num() && Lines.Last().Text.IsEmpty())
	{
		Lines.Pop();
	}
	M.Lines = MoveTemp(Lines);
	// The inscription: shown when the item can be inscribed or has one (retail's rule); the edit rule is the game's (ModelFor).
	M.Inscription = Info.Inscription;
	M.Scribe = Info.StringProperties.FindRef(8);
	M.bInscription = Info.BoolProperties.FindRef(22) || (Info.ObjectDescriptionFlags & 0x2) != 0 || !Info.Inscription.IsEmpty();
	return M;
}

FModel CharacterModel(const FACEAppraisalInfo& Info, TConstArrayView<FString> HeadLines, const FString& AllegianceName, bool bPlayer)
{
	FModel M;
	const bool bCharacter = ACEAppraisalFormatting::UsesCharacterExamination(Info);
	M.Kind = bCharacter ? EKind::Player : EKind::Creature;
	M.Guid = Info.ObjectGuid;
	M.Title = ACEAppraisalFormatting::ExaminationName(Info);
	M.HeadLines = TArray<FString>(HeadLines);
	M.Level = Info.Level > 0 ? FString::FromInt(Info.Level) : FString(TEXT("???"));
	for (const ACEAppraisalFormatting::FCreatureDetailLine& L : ACEAppraisalFormatting::CreatureStatLines(Info))
	{
		const bool bHealth = L.Label == TEXT("Health") && Info.bSuccess;
		M.Stats.Add({L.Label, bHealth ? HealthText(L.Value) : L.Value, ThemedValue(L.Color)});
	}
	// The rows after the stats, in the drawing's groups: the allegiance (Society, Monarch, Patron), Armor Level, Ratings, then
	// Arrived in Dereth, Time in Dereth, Enlightenment and the other rows retail shows, in retail's order and wording.
	TArray<FRow> Allegiance, Armor, Ratings, Dates, Other;
	for (const ACEAppraisalFormatting::FCreatureDetailLine& L : ACEAppraisalFormatting::CreatureDetailLines(Info))
	{
		if (L.Label.IsEmpty() && L.Value.IsEmpty())
		{
			continue;
		}
		if (L.Label == TEXT("* = Unenchantable"))
		{
			M.Legend = L.Label;
			continue;
		}
		const FString Label = NoColon(L.Label);
		FRow Row{Label, L.Value, ThemedValue(L.Color)};
		if (Label == TEXT("Society"))
		{
			Row.Value.ReplaceInline(TEXT(" ~ "), TEXT(", "));
			Allegiance.Add(Row);
		}
		else if (Label == TEXT("Monarch") || Label == TEXT("Patron") || Label == TEXT("Monarch/Patron") || Label == TEXT("Alleg. Monarch"))
		{
			Row.bName = Label != TEXT("Alleg. Monarch");
			Allegiance.Add(Row);
		}
		else if (Label.StartsWith(TEXT("Head/")) || Label.StartsWith(TEXT("Bicep/")) || Label.StartsWith(TEXT("Thigh/")))
		{
			Armor.Add(Row);
		}
		else if (Label == TEXT("Dmg/CritDmg") || Label == TEXT("DoT/Life"))
		{
			Ratings.Add(Row);
		}
		else if (Label == TEXT("Arrived in Dereth") || Label == TEXT("Time in Dereth"))
		{
			Row.bName = true;
			Dates.Add(Row);
		}
		else
		{
			Row.bName = Label == TEXT("Fellowship");
			Other.Add(Row);
		}
	}
	// Enlightenment (gvbz, 2026-11-30): the server's value (int 390), shown on a player's examine.
	if (bPlayer || Info.IntProperties.Contains(390))
	{
		Dates.Add({TEXT("Enlightenment"), FString::FromInt(Info.IntProperties.FindRef(390)), ValueColor()});
	}
	auto AddGroup = [&M](const FString& Heading, const TArray<FRow>& Rows)
	{
		if (Rows.Num() == 0)
		{
			return;
		}
		FRow Head;
		Head.bHeading = true;
		Head.Label = Heading;
		M.Extras.Add(Head);
		M.Extras.Append(Rows);
	};
	if (Allegiance.Num())
	{
		AddGroup(AllegianceName.IsEmpty() ? FString(TEXT("Allegiance")) : AllegianceName, Allegiance);
	}
	AddGroup(TEXT("Armor Level"), Armor);
	AddGroup(TEXT("Ratings"), Ratings);
	TArray<FRow> Last = Dates;
	Last.Append(Other);
	if (Last.Num())
	{
		// A group with no heading: an empty heading marks where it starts.
		FRow Start;
		Start.bHeading = true;
		M.Extras.Add(Start);
		M.Extras.Append(Last);
	}
	return M;
}

FModel SpellModel(int32 SpellId, const FString& Name, uint32 Icon, const FString& Details)
{
	FModel M;
	M.Kind = EKind::Spell;
	M.SpellId = SpellId;
	M.Title = Name;
	M.SpellIcon = Icon;
	// TryGetSpellExamination: the school, then "Label: value" lines, a blank line, the description, then "Ingredients: ...".
	TArray<FString> Parts;
	Details.ParseIntoArray(Parts, TEXT("\n\n"), false);
	TArray<FString> Head;
	if (Parts.Num())
	{
		Parts[0].ParseIntoArray(Head, TEXT("\n"), true);
	}
	if (Head.Num())
	{
		M.School = Head[0];
	}
	for (int32 I = 1; I < Head.Num(); ++I)
	{
		FString Label, Value;
		if (!Head[I].Split(TEXT(": "), &Label, &Value))
		{
			continue;
		}
		// The drawing's labels: Base Mana, Base Duration (retail: Base mana, Base duration).
		if (Label == TEXT("Base mana"))
		{
			Label = TEXT("Base Mana");
		}
		else if (Label == TEXT("Base duration"))
		{
			Label = TEXT("Base Duration");
		}
		M.SpellRows.Add({Label, Value, ValueColor()});
	}
	for (int32 I = 1; I < Parts.Num(); ++I)
	{
		if (Parts[I].StartsWith(TEXT("Ingredients: ")))
		{
			M.Ingredients = Parts[I];
		}
		else if (M.Description.IsEmpty())
		{
			M.Description = Parts[I];
		}
		else
		{
			M.Description += TEXT("\n\n") + Parts[I];
		}
	}
	return M;
}

FModel WaitingModel(int32 Guid, const FString& Name)
{
	// Retail (UACEUIGameplayBinder::HandleSelectionChanged): the item layout with its unknown value and burden and the waiting line.
	FModel M;
	M.Kind = EKind::Item;
	M.Guid = Guid;
	M.Title = Name;
	M.bWaiting = true;
	M.TopRows.Add({TEXT("Value"), TEXT("???"), ValueColor()});
	M.TopRows.Add({TEXT("Burden"), TEXT("Unknown"), ValueColor()});
	M.Lines.Add({TEXT("Waiting for the server's appraisal..."), PersonalUIText::Ink()});
	return M;
}

FVector2D InsideCss(const FModel& Model)
{
	// 2026-11-30 (gvbz, audit): one height for all kinds. Audit fixes 2: one width for all kinds too (360; an item was 380, a spell 330).
	return FVector2D(double(InsideWidthCss), double(DefaultHeightCss));
}

float InscriptionBlockCss(const FModel& Model)
{
	if (!Model.bInscription)
	{
		return 0.f;
	}
	// Long check fixes (plan 46): the line, then the area (the old box and its 18 under it), and with a signature its line (3 under the
	// area, 16 high) and 17 under it.
	const bool bSigned = !Model.Inscription.IsEmpty() && !Model.Scribe.IsEmpty();
	return InscriptionLineCss + InscriptionBoxCss + 18.f + (bSigned ? 18.f : 0.f);
}

FVector2D ContentCss(const FModel& Model)
{
	switch (Model.Kind)
	{
	case EKind::Spell:
	{
		// The content's own height: 16 under the last line.
		const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
		const int32 Step = 100;
		const int32 TextW = int32(TextWidthCss);
		const int32 Desc = Wrap(Model.Description, Body, TextW, Step).Num();
		const int32 Ingr = Model.Ingredients.IsEmpty() ? 0 : Wrap(Model.Ingredients, Body, TextW, Step).Num();
		const float Bottom = 74.f + 28.f * Model.SpellRows.Num() + 10.f + 21.f * Desc + (Ingr ? 10.f + 21.f * Ingr : 0.f) + 16.f;
		return FVector2D(double(InsideWidthCss), double(Bottom));
	}
	case EKind::Player:
	case EKind::Creature:
	{
		// 16 under the last row.
		const float HeadH = FMath::Max(59.f, 21.f * Model.HeadLines.Num() + 6.f);
		float Y = 16.f + HeadH + 6.f + 6.f + 8.f + 28.f * Model.Stats.Num();
		for (int32 I = 0; I < Model.Extras.Num(); ++I)
		{
			const FRow& R = Model.Extras[I];
			if (R.bHeading)
			{
				Y += R.Label.IsEmpty() ? 8.f : 12.f + 21.f + 8.f;
			}
			else
			{
				Y += 28.f;
			}
		}
		if (!Model.Legend.IsEmpty())
		{
			Y += 8.f + 21.f;
		}
		Y += 16.f;
		return FVector2D(360.0, double(Y));
	}
	default:
	{
		// An item: the rows from 16, 8, the text (from 28 to 16 inside the right edge), then the inscription block 12 under it, or 16 under
		// the text. (The block itself stays at the window's bottom; this is the height at which nothing needs to scroll.)
		const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
		float Y = 16.f + 28.f * Model.TopRows.Num() + 8.f;
		for (const FLine& L : Model.Lines)
		{
			Y += L.Text.IsEmpty() ? 8.f : 21.f * Wrap(L.Text, Body, int32(TextWidthCss), 100).Num();
		}
		Y += Model.bInscription ? 12.f + InscriptionBlockCss(Model) : 16.f;
		return FVector2D(double(InsideWidthCss), double(Y));
	}
	}
}

FBox2D ModelRectCss(const FModel& Model, float InsideHeightCss)
{
	// Retail (the DAT layout 0x21000005, BasicCreatureExamineUI): Exam_PaperDoll is behind the stat rows, from just under the head band's
	// divider. Audit fixes 2 (gvbz, 2026-11-30; Examine_Creature_retail.png): the area under the header block of the window as it opens
	// (DefaultHeightCss), the inside's whole width; the whole model fits in it. It keeps that size in a taller window; in a shorter one
	// the area ends at the inside's bottom, so the model is not cut there.
	const float HeadH = FMath::Max(59.f, 21.f * Model.HeadLines.Num() + 6.f);
	const float Top = 16.f + HeadH + 6.f + 6.f;
	const float Bottom = FMath::Clamp(InsideHeightCss, Top, DefaultHeightCss);
	return FBox2D(FVector2D(0.0, Top), FVector2D(InsideCss(Model).X, double(Bottom)));
}

FPersonalUIWindowSpec MakeSpec(const FModel& Model)
{
	FPersonalUIWindowSpec Spec;
	Spec.Id = WindowId;
	// The title bar holds the name; a name always shows (an object with none: retail's "Object 0x...").
	Spec.Title = Model.Title.IsEmpty() ? FString(TEXT(" ")) : Model.Title;
	Spec.bClose = true;
	Spec.bPin = false;
	Spec.bSnaps = true;
	// 2026-11-30 (gvbz, audit): it opens at one size; the bottom edge sizes it, and the height set is kept for every kind (the desk saves
	// one size under the window's id; the width is the kind's and is not sized).
	Spec.Resize = EPersonalUIResize::Bottom;
	Spec.DefaultInsideCss = InsideCss(Model);
	Spec.MinInsideCss = FVector2D(Spec.DefaultInsideCss.X, double(MinHeightCss));
	// Retail's examine window opens at the right of the screen.
	Spec.DefaultPlace = FVector2D(0.85, 0.35);
	Spec.OnClosed = [](const FString& Source)
	{
		Close(*Source);
	};
	return Spec;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The game

namespace
{
	struct FState
	{
		bool bOpen = false;
		FModel Model;
		/** The last appraisal shown (an inscription commit reads it back). */
		TSharedPtr<FACEAppraisalInfo> Appraisal;
		/** Replies are not shown up to this request (the player closed the window, retail's DismissedIdentifySerial). */
		uint64 DismissSerial = 0;
		bool bDismissed = false;
		bool bEditing = false;
		FString EditOriginal;
		FString LastSent;
		TOptional<FTestEnv> TestEnv;
		/** The session the delegates are bound to. */
		TWeakPtr<FACESession> BoundSession;
		FDelegateHandle AppraisalHandle;
		FDelegateHandle SelectionHandle;
		PersonalUIBackpackRig::FRig Rig;
		FSlateBrush ModelBrush;
		bool bHasModel = false;
		int32 ModelGuid = 0;
		uint32 ModelHash = 0;
		double NextCapture = 0.0;
		double RecaptureUntil = 0.0;
	};

	FState& S()
	{
		static FState State;
		return State;
	}

	void Log(const FString& Text)
	{
		UE_LOG(LogTemp, Display, TEXT("PersonalUI: examine %s"), *Text);
	}

	UACEClientSubsystem* Client()
	{
		return PersonalUIServerWindows::Client();
	}

	void Identify(int32 Guid)
	{
		if (S().TestEnv.IsSet())
		{
			if (S().TestEnv->Identify)
			{
				S().TestEnv->Identify(Guid);
			}
			return;
		}
		if (UACEClientSubsystem* C = Client())
		{
			C->SendIdentifyObject(Guid);
		}
	}

	uint64 RequestSerial()
	{
		if (S().TestEnv.IsSet())
		{
			return S().TestEnv->RequestSerial ? S().TestEnv->RequestSerial() : 0;
		}
		const UACEClientSubsystem* C = Client();
		return C ? C->GetIdentifyRequestSerial() : 0;
	}

	int32 RequestGuid()
	{
		if (S().TestEnv.IsSet())
		{
			return S().TestEnv->RequestGuid ? S().TestEnv->RequestGuid() : 0;
		}
		const UACEClientSubsystem* C = Client();
		return C ? C->GetIdentifyRequestGuid() : 0;
	}

	int32 SelectedObject()
	{
		if (S().TestEnv.IsSet())
		{
			return S().TestEnv->SelectedObject ? S().TestEnv->SelectedObject() : 0;
		}
		const UACEClientSubsystem* C = Client();
		const FACESelectedObject Sel = C ? C->GetSelectedObject() : FACESelectedObject();
		return Sel.bValid ? Sel.Guid : 0;
	}

	/** Retail's rule for writing an inscription (UACEUIGameplayBinder::CanEditInscription), from public data. */
	bool CanEdit(const FACEAppraisalInfo& Info)
	{
		if (!Info.bSuccess || Info.bIsCreature)
		{
			return false;
		}
		const FTestEnv* T = S().TestEnv.IsSet() ? &S().TestEnv.GetValue() : nullptr;
		FACEWorldObject Item;
		const UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		const bool bKnown = T ? true : (C && C->GetWorldObject(Info.ObjectGuid, Item));
		if (!bKnown)
		{
			return false;
		}
		const bool bFlag = T ? (Info.ObjectDescriptionFlags & 2) != 0 : (Item.ObjectDescriptionFlags & 2) != 0;
		if (!Info.BoolProperties.FindRef(22) && !bFlag)
		{
			return false;
		}
		const FString Scribe = Info.StringProperties.FindRef(8);
		const FString Account = Info.StringProperties.FindRef(23);
		const FString PlayerName = T ? (T->PlayerName ? T->PlayerName() : FString()) : (Session ? Session->GetPlayerName() : FString());
		const FString AccountName = T ? (T->AccountName ? T->AccountName() : FString()) : (Session ? Session->GetAccountName() : FString());
		if (!Scribe.IsEmpty() && !Scribe.Equals(PlayerName, ESearchCase::IgnoreCase) && (Account.IsEmpty() || !Account.Equals(AccountName, ESearchCase::IgnoreCase)))
		{
			return false;
		}
		if (T)
		{
			return T->IsMine && T->IsMine(Info.ObjectGuid);
		}
		// Packs may be nested; an item offered by another player is not written (retail's walk up the containers).
		TSet<int32> Seen;
		const int32 Self = C->GetPlayerGuid();
		while (!Seen.Contains(Item.Guid))
		{
			Seen.Add(Item.Guid);
			if (Item.ContainerId == Self || Item.WielderId == Self)
			{
				return true;
			}
			if (!Item.ContainerId || !C->GetWorldObject(Item.ContainerId, Item))
			{
				break;
			}
		}
		return false;
	}

	void OpenWindow(const FModel& Model)
	{
		if (!PersonalUIWindows::HasLayer() && !S().TestEnv.IsSet())
		{
			return;
		}
		// 2026-11-30 (gvbz, audit): one size for all kinds: the height set by the bottom edge stays when another kind is shown.
		// A new content (the title and size are the window's): the frame is built again in place.
		PersonalUIWindows::Open(MakeSpec(Model), SNew(SPersonalUIExamine).Model(Model));
	}

	void BindSession()
	{
		FState& St = S();
		const UACEClientSubsystem* C = Client();
		const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
		if (Session == St.BoundSession.Pin())
		{
			return;
		}
		if (const TSharedPtr<FACESession> Old = St.BoundSession.Pin())
		{
			Old->OnAppraisal.Remove(St.AppraisalHandle);
			Old->OnSelectionChanged.Remove(St.SelectionHandle);
		}
		St.BoundSession = Session;
		St.AppraisalHandle.Reset();
		St.SelectionHandle.Reset();
		if (Session)
		{
			St.AppraisalHandle = Session->OnAppraisal.AddLambda([](const FACEAppraisalInfo& Info) { HandleAppraisal(Info); });
			St.SelectionHandle = Session->OnSelectionChanged.AddLambda([](const FACESelectedObject& Sel) { HandleSelection(Sel.Guid, Sel.Name, Sel.bValid); });
		}
	}

	void UpdateModel()
	{
		FState& St = S();
		const bool bWants = St.bOpen && (St.Model.Kind == EKind::Player || St.Model.Kind == EKind::Creature) && !St.TestEnv.IsSet();
		UACEClientSubsystem* C = Client();
		FACEWorldObject Obj;
		if (!bWants || !C || !C->GetWorldObject(St.Model.Guid, Obj) || Obj.SetupId == 0)
		{
			if (!bWants && St.bHasModel)
			{
				St.Rig.Release();
				St.bHasModel = false;
				St.ModelGuid = 0;
			}
			return;
		}
		const uint32 Hash = HashCombine(GetTypeHash(Obj.SetupId), GetTypeHash(Obj.Appearance.GetContentHash()));
		const UGameInstance* GI = C->GetGameInstance();
		if (St.ModelGuid != Obj.Guid || St.ModelHash != Hash || !St.Rig.IsIn(GI ? GI->GetWorld() : nullptr))
		{
			UACEUIResourceResolver* R = C->GetUIResourceResolver();
			const TSharedPtr<FACESession> Session = C->GetSession();
			if (!GI || !St.Rig.Ensure(GI->GetWorld()))
			{
				return;
			}
			// A player in the inventory's pose for its heritage (as the Backpack's model); a creature in its own default pose.
			const int32 Heritage = St.Appraisal ? St.Appraisal->IntProperties.FindRef(188) : 0;
			const uint32 Pose = Obj.bIsPlayer && R && Heritage > 0 ? R->ResolvePaperDollAnimation(Heritage) : 0;
			if (!St.Rig.Apply(Obj, Pose))
			{
				return;
			}
			St.ModelBrush = FSlateBrush();
			St.ModelBrush.SetResourceObject(St.Rig.GetTarget());
			St.ModelBrush.DrawAs = ESlateBrushDrawType::Image;
			St.ModelBrush.ImageSize = FVector2D(float(PersonalUIBackpackRig::TargetW), float(PersonalUIBackpackRig::TargetH));
			St.bHasModel = true;
			St.ModelGuid = Obj.Guid;
			St.ModelHash = Hash;
			const double Now = FPlatformTime::Seconds();
			St.RecaptureUntil = Now + 2.0;
			St.NextCapture = Now + 0.25;
			Log(FString::Printf(TEXT("model drawn for 0x%08X"), uint32(Obj.Guid)));
			return;
		}
		const double Now = FPlatformTime::Seconds();
		if (Now < St.RecaptureUntil && Now >= St.NextCapture)
		{
			St.NextCapture = Now + 0.25;
			St.Rig.CaptureAgain();
		}
	}
}

const FSlateBrush* GameModelBrush()
{
	return S().bHasModel && S().Rig.GetTarget() ? &S().ModelBrush : nullptr;
}

FModel ModelFor(const FACEAppraisalInfo& Info)
{
	UACEClientSubsystem* C = Client();
	UACEUIResourceResolver* R = C ? C->GetUIResourceResolver() : nullptr;
	UACEDatSubsystem* Dat = R ? R->GetDatSubsystem() : nullptr;
	if (!Info.bIsCreature)
	{
		const FACEPlayerVitals Viewer = C ? C->GetPlayerVitals() : FACEPlayerVitals();
		FModel M = ItemModel(Info, Dat, C ? &Viewer : nullptr);
		M.bCanEdit = M.bInscription && CanEdit(Info);
		return M;
	}
	FACEWorldObject Subject;
	const bool bSubject = C && C->GetWorldObject(Info.ObjectGuid, Subject);
	const ACEAppraisalFormatting::FCreatureHeadings H = ACEAppraisalFormatting::CreatureHeadings(Info, R, bSubject ? &Subject : nullptr);
	TArray<FString> Head;
	if (ACEAppraisalFormatting::UsesCharacterExamination(Info))
	{
		for (const FString& Line : {H.Heritage, H.Profession, H.PlayerKiller})
		{
			if (!Line.IsEmpty())
			{
				Head.Add(Line);
			}
		}
	}
	else if (!H.Type.IsEmpty())
	{
		Head.Add(H.Type);
	}
	return CharacterModel(Info, Head, H.Allegiance, bSubject && Subject.bIsPlayer);
}

void Register()
{
	FPersonalNewInterface::FEscapeWindow Escape;
	Escape.Group = FPersonalNewInterface::EEscapeGroup::SmallPopup;
	// An inscription being written: Escape cancels it first (retail's), before the window.
	Escape.IsOpen = [] { return S().bEditing; };
	Escape.Close = [] { CancelInscription(); };
	Escape.ZOrder = [] { return 3000; };
	static int32 EscapeId = INDEX_NONE;
	if (EscapeId == INDEX_NONE)
	{
		EscapeId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape));
	}
}

void Unregister()
{
	FState& St = S();
	if (const TSharedPtr<FACESession> Old = St.BoundSession.Pin())
	{
		Old->OnAppraisal.Remove(St.AppraisalHandle);
		Old->OnSelectionChanged.Remove(St.SelectionHandle);
	}
	St.BoundSession.Reset();
	St.Rig.Release();
	St.bHasModel = false;
}

void Tick(float DeltaTime)
{
	BindSession();
	FState& St = S();
	if (St.bOpen && !PersonalUIWindows::IsOpen(WindowId) && !St.TestEnv.IsSet())
	{
		// Closed by the desk (the layer went away).
		St.bOpen = false;
		St.bEditing = false;
	}
	UpdateModel();
}

bool IsOpen()
{
	return S().bOpen;
}

const FModel& Shown()
{
	return S().Model;
}

void Show(const FModel& Model, const TCHAR* Source)
{
	FState& St = S();
	if (St.bEditing && (Model.Guid != St.Model.Guid || Model.Kind != St.Model.Kind))
	{
		// Retail commits an open edit on a new appraisal or a selection change.
		if (const TSharedPtr<SWidget> Content = PersonalUIWindows::Find(WindowId) ? PersonalUIWindows::Find(WindowId)->GetContent() : nullptr)
		{
			if (const TSharedPtr<SPersonalUIExamine> E = SPersonalUIExamine::FindIn(Content); E && E->GetInscriptionBox())
			{
				CommitInscription(E->GetInscriptionBox()->GetText().ToString(), TEXT("another examination"));
			}
		}
	}
	St.bEditing = false;
	St.Model = Model;
	St.bOpen = true;
	St.bDismissed = false;
	OpenWindow(Model);
	static const TCHAR* Kinds[] = {TEXT("none"), TEXT("item"), TEXT("spell"), TEXT("player"), TEXT("creature")};
	Log(FString::Printf(TEXT("shown (%s): %s '%s'%s, 0x%08X"), Source, Kinds[uint8(Model.Kind)], *Model.Title, Model.bWaiting ? TEXT(" (waiting)") : TEXT(""), uint32(Model.Guid)));
}

void Close(const TCHAR* Source)
{
	FState& St = S();
	if (!St.bOpen)
	{
		return;
	}
	if (St.bEditing)
	{
		if (const TSharedPtr<SPersonalUIFrameWindow> Frame = PersonalUIWindows::Find(WindowId))
		{
			if (const TSharedPtr<SPersonalUIExamine> E = SPersonalUIExamine::FindIn(Frame->GetContent()); E && E->GetInscriptionBox())
			{
				CommitInscription(E->GetInscriptionBox()->GetText().ToString(), TEXT("the window closed"));
			}
		}
	}
	St.bOpen = false;
	St.bEditing = false;
	// Retail's dismissal: a reply to a request made before the close is not shown.
	St.bDismissed = true;
	St.DismissSerial = RequestSerial();
	if (PersonalUIWindows::IsOpen(WindowId))
	{
		PersonalUIWindows::Close(WindowId, Source);
	}
	Log(FString::Printf(TEXT("closed (%s)"), Source));
}

bool OpenSpell(int32 SpellId, const TCHAR* Source)
{
	UACEClientSubsystem* C = Client();
	UACEUIResourceResolver* R = C ? C->GetUIResourceResolver() : nullptr;
	UACEDatSubsystem* Dat = R ? R->GetDatSubsystem() : nullptr;
	FString Name, Details;
	uint32 Icon = 0;
	if (!Dat || !Dat->TryGetSpellInfo(SpellId, Name, Icon))
	{
		return false;
	}
	Dat->TryGetSpellExamination(SpellId, Details);
	// Retail's ExamineSpell ends the outstanding object appraisal cursor wait.
	if (const TSharedPtr<FACESession> Session = C->GetSession())
	{
		Session->CancelCursorAppraisal();
	}
	Show(SpellModel(SpellId, Name, Icon, Details), Source);
	return true;
}

bool IsShowingSelection()
{
	const FState& St = S();
	const int32 Selected = SelectedObject();
	return St.bOpen && St.Model.Kind != EKind::Spell && Selected != 0 && St.Model.Guid == Selected;
}

void OnExamineCommand(bool bWasShowingSelection, const TCHAR* Source)
{
	// Retail toggles an already displayed examination of the selection (ExamineSelectedObject); its own request for it (sent because
	// its hidden window reads as closed) is not shown.
	if (bWasShowingSelection && S().bOpen)
	{
		Close(Source);
	}
}

void PollKeys(APlayerController* PC)
{
	if (!PC || !FPersonalNewInterface::IsActive())
	{
		return;
	}
	// Retail's poll handled the key just before (UACEUIGameplayBinder::PollKeyboardActions): the window as it was then.
	static bool bWasShowing = false;
	const bool bShowingNow = IsShowingSelection();
	if (ACEInputBindings::Pressed(PC, ACEInputBindings::Action(TEXT("Examine"))))
	{
		OnExamineCommand(bWasShowing, TEXT("the Examine key"));
	}
	bWasShowing = bShowingNow;
}

void HandleAppraisal(const FACEAppraisalInfo& Info)
{
	FState& St = S();
	// After-merge build 1, fixes: the reply to the Ratings rows' quiet appraisal of oneself opens nothing. Taken first, whatever the
	// filters below say, so an examine of oneself the player asks for while it is out opens the window once, on its own reply.
	if (PersonalUISelfRatings::TakeQuietReply(Info.ObjectGuid))
	{
		return;
	}
	// Automation build 2: the same for Recharge Equipment's quiet appraisals of worn items and mana stones.
	if (PersonalUIAuto::TakeQuietReply(Info.ObjectGuid, FPlatformTime::Seconds()))
	{
		return;
	}
	if (!FPersonalNewInterface::IsActive() && !St.TestEnv.IsSet())
	{
		return;
	}
	// Retail's filters (UACEUIGameplayBinder::HandleAppraisal and the client's OnAppraisal): the reply to the last request only, and
	// none asked before the player closed the window.
	if (St.bDismissed && RequestSerial() <= St.DismissSerial)
	{
		return;
	}
	const int32 Wanted = RequestGuid();
	if (Wanted != 0 && Wanted != Info.ObjectGuid)
	{
		return;
	}
	St.Appraisal = MakeShared<FACEAppraisalInfo>(Info);
	Show(St.TestEnv.IsSet() ? (Info.bIsCreature ? CharacterModel(Info, {}, FString(), false) : ItemModel(Info, nullptr, nullptr)) : ModelFor(Info), TEXT("appraisal"));
	if (St.TestEnv.IsSet() && !Info.bIsCreature)
	{
		St.Model.bCanEdit = St.Model.bInscription && CanEdit(Info);
		OpenWindow(St.Model);
	}
}

void HandleSelection(int32 Guid, const FString& Name, bool bValid)
{
	FState& St = S();
	if (!St.bOpen)
	{
		return;
	}
	if (bValid && Guid != 0)
	{
		// Follows the selection (retail: a new object, not the same stack again): the waiting state and a request for it.
		if (Guid == St.Model.Guid && St.Model.Kind != EKind::Spell)
		{
			return;
		}
		Show(WaitingModel(Guid, Name), TEXT("the selection"));
		Identify(Guid);
		return;
	}
	// Retail closes object examination when the selection is cleared. 2026-11-30 (gvbz, audit): the window stays open (a click elsewhere
	// in the world clears the selection); it keeps showing what it showed.
	Log(TEXT("the selection cleared: the window stays open"));
}

bool BeginInscriptionEdit()
{
	FState& St = S();
	if (!St.bOpen || St.Model.Kind != EKind::Item || !St.Model.bCanEdit)
	{
		return false;
	}
	St.bEditing = true;
	St.EditOriginal = St.Model.Inscription;
	return true;
}

void CommitInscription(const FString& Text, const TCHAR* Source)
{
	FState& St = S();
	if (!St.bEditing)
	{
		return;
	}
	St.bEditing = false;
	if (Text == St.EditOriginal || !St.Model.bCanEdit)
	{
		Log(FString::Printf(TEXT("inscription unchanged (%s)"), Source));
		return;
	}
	// Retail's commit (HandleInscriptionCommitted): SetInscription, the shown text and scribe at once, and the item read back.
	const int32 Guid = St.Model.Guid;
	if (St.TestEnv.IsSet())
	{
		if (St.TestEnv->SetInscription)
		{
			St.TestEnv->SetInscription(Guid, Text);
		}
	}
	else if (UACEClientSubsystem* C = Client())
	{
		C->SendSetInscription(Guid, Text);
	}
	St.LastSent = Text;
	St.Model.Inscription = Text;
	const FString PlayerName = St.TestEnv.IsSet() ? (St.TestEnv->PlayerName ? St.TestEnv->PlayerName() : FString())
		: (Client() && Client()->GetSession() ? Client()->GetSession()->GetPlayerName() : FString());
	St.Model.Scribe = Text.IsEmpty() ? FString() : PlayerName;
	Log(FString::Printf(TEXT("inscription sent (%s): '%s'"), Source, *Text));
	Identify(Guid);
}

void CancelInscription()
{
	FState& St = S();
	if (!St.bEditing)
	{
		return;
	}
	St.bEditing = false;
	Log(TEXT("inscription edit cancelled (Escape)"));
	OpenWindow(St.Model);
}

bool IsEditingInscription()
{
	return S().bEditing;
}

FString LastInscriptionSentForTests()
{
	return S().LastSent;
}

void SetEnvForTests(const FTestEnv* Env)
{
	FState& St = S();
	St.TestEnv = Env ? TOptional<FTestEnv>(*Env) : TOptional<FTestEnv>();
	St.bOpen = false;
	St.bEditing = false;
	St.bDismissed = false;
	St.DismissSerial = 0;
	St.LastSent.Reset();
	St.Model = FModel();
}

FString Describe()
{
	const FState& St = S();
	if (!St.bOpen)
	{
		return TEXT("examine closed");
	}
	static const TCHAR* Kinds[] = {TEXT("none"), TEXT("item"), TEXT("spell"), TEXT("player"), TEXT("creature")};
	return FString::Printf(TEXT("examine open: %s '%s' 0x%08X%s, %d rows, %d lines, %d extras%s"), Kinds[uint8(St.Model.Kind)], *St.Model.Title, uint32(St.Model.Guid),
		St.Model.bWaiting ? TEXT(" (waiting)") : TEXT(""), St.Model.TopRows.Num() + St.Model.Stats.Num() + St.Model.SpellRows.Num(), St.Model.Lines.Num(), St.Model.Extras.Num(),
		St.bEditing ? TEXT(", writing the inscription") : TEXT(""));
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("personal.UI.Examine"),
		TEXT("New interface, stage G: the examine window. log; spell <id> (the Spellbook's Examine); close; inscribe <text> (the inscription "
			"box clicked, the text typed and committed with Ctrl and Enter); key (as the Examine key: toggles the selection's examination)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
		{
			const FString Verb = Args.Num() ? Args[0].ToLower() : FString(TEXT("log"));
			if (Verb == TEXT("spell") && Args.Num() > 1)
			{
				Log(FString::Printf(TEXT("(console): spell %s: %s"), *Args[1], OpenSpell(FCString::Atoi(*Args[1]), TEXT("console")) ? TEXT("shown") : TEXT("not known")));
			}
			else if (Verb == TEXT("close"))
			{
				Close(TEXT("console"));
			}
			else if (Verb == TEXT("inscribe"))
			{
				const FString Text = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
				if (BeginInscriptionEdit())
				{
					CommitInscription(Text, TEXT("console"));
				}
				else
				{
					Log(TEXT("(console): the inscription cannot be written now"));
				}
			}
			else if (Verb == TEXT("key"))
			{
				// As the glass and the key: retail's ExamineSelectedObject, then the toggle.
				if (UACEUIGameplayBinder* B = PersonalUIServerWindows::Binder())
				{
					FPersonalNewInterface::ExamineSelected(B);
				}
			}
			Log(TEXT("(console): ") + Describe());
		}));
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The window's content

void SPersonalUIExamine::Construct(const FArguments& InArgs)
{
	Model = InArgs._Model;
	ForceThumbCss = InArgs._ForceThumbCss;
	FixedModelBrush = InArgs._ModelBrush;
	bFixedModel = InArgs._ModelBrush != nullptr;
	Build();
}

TSharedPtr<SPersonalUIExamine> SPersonalUIExamine::FindIn(const TSharedPtr<SWidget>& Content)
{
	if (!Content)
	{
		return nullptr;
	}
	if (Content->GetType() == FName(TEXT("SPersonalUIExamine")))
	{
		return StaticCastSharedPtr<SPersonalUIExamine>(Content);
	}
	FChildren* Children = Content->GetChildren();
	for (int32 I = 0; Children && I < Children->Num(); ++I)
	{
		if (const TSharedPtr<SPersonalUIExamine> Found = FindIn(Children->GetChildAt(I)))
		{
			return Found;
		}
	}
	return nullptr;
}

TSharedPtr<SWidget> SPersonalUIExamine::GetPiece(const FString& Name) const
{
	const TSharedPtr<SWidget>* P = Pieces.Find(Name);
	return P ? *P : nullptr;
}

TArray<FString> SPersonalUIExamine::GetPieceNames() const
{
	return PieceOrder;
}

void SPersonalUIExamine::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (PersonalUIScale::Step() != BuiltStep)
	{
		Build();
	}
	// Audit fixes 2 (gvbz, 2026-11-30): a new height (the bottom edge dragged) builds nothing again. It did, every frame of the drag,
	// and the new pieces were painted before their first layout pass (the text moved and was drawn outside the window). The pieces that
	// depend on the height are moved in place: the text keeps its place from the top and is cut at the window's inside.
	SetViewHeightPx(PersonalUIPaint::SizePx(AllottedGeometry).Y);
}

void SPersonalUIExamine::SetViewHeightPx(int32 Height)
{
	if (Height > 0 && Height != AllottedPx)
	{
		AllottedPx = Height;
		LayOutHeight();
	}
}

void SPersonalUIExamine::LayOutHeight()
{
	using namespace PersonalUIExamineData;
	if (!OuterCanvas || !ScrollBox || !BackCanvas)
	{
		return;
	}
	const int32 Step = BuiltStep;
	const int32 InsideW = Css(float(PersonalUIExamine::InsideCss(Model).X), Step);
	const int32 ViewH = ViewPx(Step);
	BuiltViewPx = ViewH;
	OuterCanvas->SetSizePx(FIntPoint(InsideW, ViewH));
	BackCanvas->SetSizePx(FIntPoint(InsideW, ViewH));
	if (const TSharedPtr<SWidget> Picture = GetPiece(TEXT("model")))
	{
		const FBox2D M = PersonalUIExamine::ModelRectCss(Model, float(ViewH) * 100.f / float(Step));
		BackCanvas->SetRect(Picture.ToSharedRef(), FIntRect(Css(float(M.Min.X), Step), Css(float(M.Min.Y), Step), Css(float(M.Max.X), Step),
			FMath::Min(ViewH, Css(float(M.Max.Y), Step))));
	}
	// An item's inscription block stays at the window's bottom; only what is above it scrolls.
	int32 ScrollH = ViewH;
	if (InscriptionBox)
	{
		// Plan 46: the line from frame to frame, the inscription's area under it down to the bottom (with a signature, its line under the
		// area at the text's right edge); the main scrollbar reaches down to the line.
		const bool bSigned = GetPiece(TEXT("signature")).IsValid();
		const int32 Right = PersonalUIExamineData::EdgeRightPx(InsideW, Step);
		const int32 LineH = Css(PersonalUIExamine::InscriptionLineCss, Step);
		const int32 AreaH = Css(PersonalUIExamine::InscriptionBoxCss + (bSigned ? 0.f : 18.f), Step);
		const int32 Below = bSigned ? Css(36.f, Step) : 0;
		const FIntRect AreaRect(0, ViewH - Below - AreaH, InsideW, ViewH - Below);
		const int32 LineTop = AreaRect.Min.Y - LineH;
		OuterCanvas->SetRect(GetPiece(TEXT("inscription line")).ToSharedRef(), FIntRect(0, LineTop, InsideW, AreaRect.Min.Y));
		OuterCanvas->SetRect(InscriptionBox.ToSharedRef(), AreaRect);
		if (bSigned)
		{
			const int32 SignTop = AreaRect.Max.Y + Css(3.f, Step);
			OuterCanvas->SetRect(GetPiece(TEXT("signature")).ToSharedRef(), FIntRect(PersonalUIExamineData::EdgeLeftPx(Step), SignTop, Right, SignTop + Css(16.f, Step)));
		}
		ScrollH = FMath::Max(0, LineTop);
	}
	ScrollBox->SetViewHeightPx(ScrollH);
	OuterCanvas->SetRect(ScrollBox.ToSharedRef(), FIntRect(0, 0, InsideW, ScrollH));
	++HeightLayouts;
}

FReply SPersonalUIExamine::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	// Retail's inscription keys (UACERetailTextEntry, multi-line): Ctrl and Enter or Tab write it, Escape leaves it unchanged; Enter alone
	// is a new line.
	if (InscriptionBox && InscriptionBox->IsEditing())
	{
		const FKey Key = InKeyEvent.GetKey();
		if ((Key == EKeys::Enter && InKeyEvent.IsControlDown()) || Key == EKeys::Tab)
		{
			PersonalUIExamine::CommitInscription(InscriptionBox->GetText().ToString(), Key == EKeys::Tab ? TEXT("Tab") : TEXT("Ctrl and Enter"));
			InscriptionBox->EndEditing();
			return FReply::Handled();
		}
		if (Key == EKeys::Escape)
		{
			InscriptionBox->SetText(FText::FromString(Model.Inscription));
			PersonalUIExamine::CancelInscription();
			return FReply::Handled();
		}
	}
	return FReply::Unhandled();
}

void SPersonalUIExamine::Build()
{
	using namespace PersonalUIExamineData;
	const int32 Step = PersonalUIScale::Step();
	BuiltStep = Step;
	Pieces.Reset();
	PieceOrder.Reset();
	ScrollBox.Reset();
	InscriptionBox.Reset();
	const FVector2D Inside = PersonalUIExamine::InsideCss(Model);
	const int32 InsideW = Css(float(Inside.X), Step);
	const int32 ViewH = ViewPx(Step);
	BuiltViewPx = ViewH;
	TSharedRef<SPersonalUIPxCanvas> Canvas = SNew(SPersonalUIPxCanvas);
	// The 3D model's own layer, under the content: it does not scroll.
	BackCanvas = SNew(SPersonalUIPxCanvas);
	// Audit fixes 2: what does not scroll over the model: the scroll box, and an item's inscription block at the window's bottom.
	OuterCanvas = SNew(SPersonalUIPxCanvas);
	// Every kind: the content at its own height, always in the scroll box (its bar, the chain one, shows only while the content is taller
	// than the room it has), so a new height moves pieces and builds none.
	int32 ContentH = 0;
	if (Model.Kind == PersonalUIExamine::EKind::Spell)
	{
		ContentH = Css(float(PersonalUIExamine::ContentCss(Model).Y), Step);
		BuildSpell(*Canvas, Step);
	}
	else if (Model.Kind == PersonalUIExamine::EKind::Player || Model.Kind == PersonalUIExamine::EKind::Creature)
	{
		ContentH = Css(float(PersonalUIExamine::ContentCss(Model).Y), Step);
		BuildCharacter(*Canvas, Step);
	}
	else
	{
		ContentH = BuildItem(*Canvas, Step);
	}
	Canvas->SetSizePx(FIntPoint(InsideW, ContentH));
	SAssignNew(ScrollBox, SPersonalUIScrollBox).WidthCss(int32(Inside.X)).HeightCss(FMath::RoundToInt(ViewH * 100.f / float(Step))).StepCss(21).bBare(true).bChain(true)
		.ForceThumbCss(ForceThumbCss)[Canvas];
	Pieces.Add(TEXT("scroll"), ScrollBox);
	PieceOrder.Add(TEXT("scroll"));
	OuterCanvas->Add(ScrollBox.ToSharedRef(), FIntRect(0, 0, InsideW, ViewH));
	++BuildCount;
	LayOutHeight();
	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)[BackCanvas.ToSharedRef()]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top)[OuterCanvas.ToSharedRef()]
	];
}

int32 SPersonalUIExamine::ViewPx(int32 Step) const
{
	// 2026-11-30: the inside's height as the window gives it (it can be shorter than the default now); the default before the first layout.
	return AllottedPx > 0 ? AllottedPx : PersonalUIExamineData::Css(float(PersonalUIExamine::InsideCss(Model).Y), Step);
}

namespace PersonalUIExamineData
{
	/** A value row (28 css px): the label at the rectangle's left, the value at its right (plan 46: on the text's edges). */
	void AddRow(SPersonalUIPxCanvas& Canvas, const PersonalUIExamine::FRow& Row, const FIntRect& R, int32 Step,
		TMap<FString, TSharedPtr<SWidget>>& Pieces, TArray<FString>& Order)
	{
		const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
		const FSlateFontInfo LabelFont = PersonalUIFonts::Font(Body);
		const FSlateFontInfo ValueFont = PersonalUIFonts::Font(BoldText());
		const int32 In = 0;
		const FIntRect Text(R.Min.X + In, R.Min.Y, R.Max.X - In, R.Max.Y);
		TSharedRef<SBox> Label = CenteredLine(Txt(Row.Label), LabelFont, PersonalUIText::Ink(), R.Height(), Step, HAlign_Left);
		TSharedRef<SBox> Value = CenteredLine(Txt(Row.Value), ValueFont, Row.bName ? PersonalUIText::Ink() : Row.Color, R.Height(), Step, HAlign_Right);
		Canvas.Add(Label, Text);
		Canvas.Add(Value, Text);
		FString Key = TEXT("row ") + Row.Label;
		for (int32 N = 2; Pieces.Contains(Key); ++N)
		{
			Key = FString::Printf(TEXT("row %s %d"), *Row.Label, N);
		}
		const FString ValueKey = TEXT("value") + Key.RightChop(3);
		Pieces.Add(Key, Label);
		Pieces.Add(ValueKey, Value);
		Order.Add(Key);
		Order.Add(ValueKey);
	}

	void AddHeading(SPersonalUIPxCanvas& Canvas, const FString& Text, const FIntRect& R, int32 Step, TMap<FString, TSharedPtr<SWidget>>& Pieces, TArray<FString>& Order)
	{
		TSharedRef<SBox> H = CenteredLine(Txt(Text), PersonalUIFonts::Font(BoldText()), PersonalUIText::Gold100(), R.Height(), Step, HAlign_Center);
		Canvas.Add(H, R);
		const FString Key = TEXT("heading ") + Text;
		Pieces.Add(Key, H);
		Order.Add(Key);
	}

	/** Lines of a paragraph (21 css px each) from At down, WidthPx wide; returns the bottom. */
	int32 AddLines(SPersonalUIPxCanvas& Canvas, const TArray<FString>& Lines, const FLinearColor& Color, FIntPoint At, int32 WidthPx, int32 Step,
		const FString& KeyPrefix, int32& Counter, TMap<FString, TSharedPtr<SWidget>>& Pieces, TArray<FString>& Order)
	{
		const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
		const int32 LineH = PersonalUIFonts::LineHeightPx(Body, Step);
		const FSlateFontInfo Font = PersonalUIFonts::Font(Body);
		for (const FString& L : Lines)
		{
			TSharedRef<SBox> Box = CenteredLine(Txt(L), Font, Color, LineH, Step, HAlign_Left);
			Canvas.Add(Box, FIntRect(At.X, At.Y, At.X + WidthPx, At.Y + LineH));
			const FString Key = FString::Printf(TEXT("%s %d"), *KeyPrefix, Counter++);
			Pieces.Add(Key, Box);
			Order.Add(Key);
			At.Y += LineH;
		}
		return At.Y;
	}
}

int32 SPersonalUIExamine::BuildItem(SPersonalUIPxCanvas& Canvas, int32 Step)
{
	using namespace PersonalUIExamineData;
	// 2026-11-30 (gvbz, audit; Mock_Examine_Item, Mock_Examine_Item_Inscribed): no inner box and no scrollbar of its own. On the window's
	// ground with the spell window's margins: the rows 28 high from 16, 16 in at both sides; the text 12 further in, 8 under the rows;
	// the inscription box (348 by 104: four lines) at the bottom, 18 above the inside's foot, or with a signature 36 above it and the
	// signature under the box at its right edge. No Inscription caption.
	// Audit fixes 2: 360 wide as every kind; the inscription block is not part of the scrolling content: it stays at the window's bottom
	// (LayOutHeight), and only the rows and the text above it scroll.
	// Long check fixes (plan 46, Examine_Margins_Line_Planned): the labels, the text and the values 12 from the frame at the left and 12
	// before the scrollbar at the right; no inscription box: the title's line from frame to frame, and the inscription under it.
	const int32 InsideW = Css(PersonalUIExamine::InsideWidthCss, Step);
	const int32 Left = EdgeLeftPx(Step), Right = EdgeRightPx(InsideW, Step);
	int32 Y = Css(16.f, Step);
	for (const PersonalUIExamine::FRow& Row : Model.TopRows)
	{
		AddRow(Canvas, Row, FIntRect(Left, Y, Right, Y + Css(28.f, Step)), Step, Pieces, PieceOrder);
		Y += Css(28.f, Step);
	}
	Y += Css(8.f, Step);
	const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
	const int32 TextX = Left;
	const int32 TextW = Right - TextX;
	int32 Counter = 0;
	for (const PersonalUIExamine::FLine& L : Model.Lines)
	{
		if (L.Text.IsEmpty())
		{
			// The gap between paragraphs.
			Y += Css(8.f, Step);
			continue;
		}
		Y = AddLines(Canvas, Wrap(L.Text, Body, TextW, Step), L.Color, FIntPoint(TextX, Y), TextW, Step, TEXT("line"), Counter, Pieces, PieceOrder);
	}
	if (!Model.bInscription)
	{
		return Y + Css(16.f, Step);
	}
	// The inscription block, on the outer canvas: LayOutHeight puts it at the window's bottom.
	const bool bSigned = !Model.Inscription.IsEmpty() && !Model.Scribe.IsEmpty();
	const int32 BoxH = Css(PersonalUIExamine::InscriptionBoxCss, Step);
	const FIntRect BoxRect(0, 0, InsideW, BoxH);
	TSharedRef<SWidget> Line = SNew(PersonalUIExamineData::SPersonalUIExamineLine);
	OuterCanvas->Add(Line, FIntRect(0, 0, InsideW, Css(PersonalUIExamine::InscriptionLineCss, Step)));
	Pieces.Add(TEXT("inscription line"), Line);
	PieceOrder.Add(TEXT("inscription line"));
	if (bSigned)
	{
		// Retail's signature (--<Scribe>): the DAT's ItemInscriptionSignatureText, right-justified under the inscription box. Here the
		// line under the box (3 under it, 16 high), small and muted, at the box's right edge.
		const PersonalUIFonts::FSpec SignSpec = PersonalUIFonts::Small();
		const int32 SignTop = BoxRect.Max.Y + Css(3.f, Step), SignBottom = SignTop + Css(16.f, Step);
		TSharedRef<SBox> Sign = CenteredLine(Txt(TEXT("--") + Model.Scribe), PersonalUIFonts::Font(SignSpec), PersonalUIText::InkMuted(), SignBottom - SignTop, Step, HAlign_Right);
		OuterCanvas->Add(Sign, FIntRect(Left, SignTop, Right, SignBottom));
		Pieces.Add(TEXT("signature"), Sign);
		PieceOrder.Add(TEXT("signature"));
	}
	const TWeakPtr<SPersonalUIExamine> Weak = SharedThis(this);
	// Plan 46: no box; the area from frame to frame under the line, the text at the text's left edge (the 2 css px of the unpainted frame
	// and 10 of padding), its first line 16 css px under the line as the mock-up places it; retail's limit of 300 characters; its own scrollbar at the right, always
	// shown (the handle fills it while nothing scrolls).
	SAssignNew(InscriptionBox, SPersonalUITextInput).Kind(EPersonalUIInputKind::Area).WidthCss(int32(PersonalUIExamine::InsideWidthCss))
		.HeightCss(int32(PersonalUIExamine::InscriptionBoxCss + (bSigned ? 0.f : 18.f)))
		.AreaFontCss(Body.Css).AreaLineCss(Body.LineCss).AreaPaddingCss(FMargin(PersonalUIExamine::MarginCss - 2.f, 12.f, PersonalUIExamine::MarginCss - 2.f, 4.f))
		.bAreaScroll(true).bAreaScrollChain(true).bAreaBare(true).bAreaBarAlways(true)
		.MaxLength(PersonalUIExamine::InscriptionMaxLength)
		.Text(Txt(Model.Inscription))
		.HintText(Model.bCanEdit ? Txt(TEXT("<Inscribe Here>")) : FText::GetEmpty())
		.bReadOnly(!Model.bCanEdit)
		.OnTextChanged(FOnTextChanged::CreateLambda([](const FText&)
		{
			// Typing starts the edit (a click in the box gives it the keyboard).
			if (!PersonalUIExamine::IsEditingInscription())
			{
				PersonalUIExamine::BeginInscriptionEdit();
			}
		}))
		.OnTextCommitted(FOnTextCommitted::CreateLambda([Weak](const FText& Text, ETextCommit::Type Type)
		{
			// A press elsewhere ends the edit: retail writes it (focus loss); Escape was handled before (it cancels).
			if (PersonalUIExamine::IsEditingInscription() && Type != ETextCommit::OnCleared)
			{
				PersonalUIExamine::CommitInscription(Text.ToString(), TEXT("a press elsewhere"));
			}
		}));
	OuterCanvas->Add(InscriptionBox.ToSharedRef(), BoxRect);
	Pieces.Add(TEXT("inscription"), InscriptionBox);
	PieceOrder.Add(TEXT("inscription"));
	// The scrolling content ends at the text's foot; the block's own 12 above the box is kept clear by LayOutHeight.
	return Y;
}

void SPersonalUIExamine::BuildSpell(SPersonalUIPxCanvas& Canvas, int32 Step)
{
	using namespace PersonalUIExamineData;
	// Examine_Spell: the school (gold) and the icon (32) side by side, 12 apart, centered across at 21; the header line at 60;
	// the rows from 74; the description 12 in, 10 under the rows; the ingredients muted, 10 under it.
	// Audit fixes 2: 360 wide as every kind (it was 330): the same margins, the rows and the text that much wider.
	const int32 InsideW = Css(PersonalUIExamine::InsideWidthCss, Step);
	const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
	const int32 LineH = PersonalUIFonts::LineHeightPx(Body, Step);
	const FSlateFontInfo SchoolFont = PersonalUIFonts::Font(Body);
	const int32 SchoolW = PersonalUIFonts::WidthPx(Model.School, Body, Step);
	const int32 IconPx = Css(32.f, Step), Gap = Css(12.f, Step);
	const int32 GroupW = SchoolW + Gap + IconPx;
	const int32 Left = (InsideW - GroupW) / 2;
	TSharedRef<SBox> School = CenteredLine(Txt(Model.School), SchoolFont, PersonalUIText::Gold100(), LineH, Step, HAlign_Left);
	Canvas.Add(School, FIntRect(Left, Css(21.5f, Step), Left + SchoolW + Css(2.f, Step), Css(21.5f, Step) + LineH));
	Pieces.Add(TEXT("school"), School);
	PieceOrder.Add(TEXT("school"));
	const int32 SpellId = Model.SpellId;
	TSharedRef<SWidget> Icon = SNew(SBox).Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SImage).Image_Lambda([SpellId] { return PersonalUISpells::SpellIcon(SpellId); })
		];
	const int32 IconTop = Css(21.5f, Step) + LineH / 2 - IconPx / 2;
	Canvas.Add(Icon, FIntRect(Left + SchoolW + Gap, IconTop, Left + SchoolW + Gap + IconPx, IconTop + IconPx));
	Pieces.Add(TEXT("icon"), Icon);
	PieceOrder.Add(TEXT("icon"));
	// 2026-11-30 (gvbz, audit; Mock_Examine_Spell): the title bar's line across the inside, 60 down (in the old band's middle).
	TSharedRef<SWidget> Rule = SNew(PersonalUIExamineData::SPersonalUIExamineLine);
	Canvas.Add(Rule, FIntRect(0, Css(60.f, Step), InsideW, Css(60.f, Step) + Css(2.f, Step)));
	Pieces.Add(TEXT("header line"), Rule);
	PieceOrder.Add(TEXT("header line"));
	int32 Y = Css(74.f, Step);
	for (const PersonalUIExamine::FRow& Row : Model.SpellRows)
	{
		AddRow(Canvas, Row, FIntRect(EdgeLeftPx(Step), Y, EdgeRightPx(InsideW, Step), Y + Css(28.f, Step)), Step, Pieces, PieceOrder);
		Y += Css(28.f, Step);
	}
	// Plan 46: the item's margins (12 from the frame, 12 before the scrollbar's place).
	const int32 TextX = EdgeLeftPx(Step), TextW = EdgeRightPx(InsideW, Step) - TextX;
	int32 Counter = 0;
	if (!Model.Description.IsEmpty())
	{
		Y = AddLines(Canvas, Wrap(Model.Description, Body, TextW, Step), PersonalUIText::Ink(), FIntPoint(TextX, Y + Css(10.f, Step)), TextW, Step, TEXT("line"), Counter, Pieces, PieceOrder);
	}
	if (!Model.Ingredients.IsEmpty())
	{
		int32 IngredientCounter = 0;
		AddLines(Canvas, Wrap(Model.Ingredients, Body, TextW, Step), PersonalUIText::InkMuted(), FIntPoint(TextX, Y + Css(10.f, Step)), TextW, Step, TEXT("ingredients"), IngredientCounter, Pieces, PieceOrder);
	}
}

void SPersonalUIExamine::BuildCharacter(SPersonalUIPxCanvas& Canvas, int32 Step)
{
	using namespace PersonalUIExamineData;
	// Examine_Player and Examine_Creature: the head lines centered in 16..222, the level box 114 wide at 230 (59 high, or the head
	// lines' height and 6), its caption muted and the level gold; the rule 328 by 6 six under it; the stat rows from 14 under the
	// rule; a heading 12 under the rows before it, its rows 8 under it; a group with no heading 8 under the rows; the legend.
	const PersonalUIFonts::FSpec Body = PersonalUIFonts::Body();
	const int32 LineH = PersonalUIFonts::LineHeightPx(Body, Step);
	const float HeadH = FMath::Max(59.f, 21.f * Model.HeadLines.Num() + 6.f);
	const int32 HeadTop = Css(16.f, Step), HeadBottom = Css(16.f + HeadH, Step);
	const float RuleTopCss = 16.f + HeadH + 6.f;
	const float StatsTopCss = RuleTopCss + 6.f + 8.f;
	// The 3D model behind the rows (ModelRectCss), slightly faded (SPersonalUIExamineModel).
	const bool bFixed = bFixedModel;
	const FSlateBrush* Fixed = FixedModelBrush;
	TSharedRef<SWidget> ModelPicture = SNew(PersonalUIExamineData::SPersonalUIExamineModel).Brush_Lambda([bFixed, Fixed]() -> const FSlateBrush*
	{
		return bFixed ? Fixed : PersonalUIExamine::GameModelBrush();
	});
	// Audit fixes 2: in the area under the header block (ModelRectCss; LayOutHeight sets its foot), whole; it does not scroll.
	const FBox2D ModelCss = PersonalUIExamine::ModelRectCss(Model, PersonalUIExamine::DefaultHeightCss);
	BackCanvas->Add(ModelPicture, FIntRect(Css(float(ModelCss.Min.X), Step), Css(float(ModelCss.Min.Y), Step), Css(float(ModelCss.Max.X), Step),
		Css(float(ModelCss.Max.Y), Step)));
	Pieces.Add(TEXT("model"), ModelPicture);
	PieceOrder.Add(TEXT("model"));
	// The head lines, centered across 16..222 and down the head's band.
	const int32 LinesH = LineH * Model.HeadLines.Num();
	int32 Y = HeadTop + (HeadBottom - HeadTop - LinesH) / 2;
	for (int32 I = 0; I < Model.HeadLines.Num(); ++I)
	{
		TSharedRef<SBox> L = CenteredLine(Txt(Model.HeadLines[I]), PersonalUIFonts::Font(Body), PersonalUIText::Ink(), LineH, Step, HAlign_Center);
		Canvas.Add(L, FIntRect(EdgeLeftPx(Step), Y, Css(222.f, Step), Y + LineH));
		const FString Key = FString::Printf(TEXT("head %d"), I);
		Pieces.Add(Key, L);
		PieceOrder.Add(Key);
		Y += LineH;
	}
	// The level box: a thin-line ring; the caption (small, muted) 17 above its middle, the level (bold 28/32, gold) 7.5 below it.
	const int32 BoxRight = EdgeRightPx(Css(PersonalUIExamine::InsideWidthCss, Step), Step);
	const FIntRect Box(BoxRight - Css(114.f, Step), HeadTop, BoxRight, HeadBottom);
	TSharedRef<SWidget> Ring = SNew(PersonalUIExamineData::SPersonalUIExamineBox);
	Canvas.Add(Ring, Box);
	Pieces.Add(TEXT("level box"), Ring);
	PieceOrder.Add(TEXT("level box"));
	const float BoxMidCss = 16.f + HeadH * 0.5f;
	const PersonalUIFonts::FSpec Caption = PersonalUIFonts::Small();
	const int32 CaptionH = PersonalUIFonts::LineHeightPx(Caption, Step);
	const int32 CaptionMid = Css(BoxMidCss - 17.f, Step);
	TSharedRef<SBox> Cap = CenteredLine(Txt(TEXT("Character Level")), PersonalUIFonts::Font(Caption), PersonalUIText::InkMuted(), CaptionH, Step, HAlign_Center);
	Canvas.Add(Cap, FIntRect(Box.Min.X, CaptionMid - CaptionH / 2, Box.Max.X, CaptionMid - CaptionH / 2 + CaptionH));
	Pieces.Add(TEXT("level caption"), Cap);
	PieceOrder.Add(TEXT("level caption"));
	const PersonalUIFonts::FSpec LevelSpec = Spec(true, 28.f, 32.f);
	const int32 LevelH = Css(32.f, Step);
	const int32 LevelMid = Css(BoxMidCss + 7.5f, Step);
	TSharedRef<SBox> Level = CenteredLine(Txt(Model.Level), PersonalUIFonts::Font(LevelSpec), PersonalUIText::Gold100(), LevelH, Step, HAlign_Center);
	Canvas.Add(Level, FIntRect(Box.Min.X, LevelMid - LevelH / 2, Box.Max.X, LevelMid - LevelH / 2 + LevelH));
	Pieces.Add(TEXT("level"), Level);
	PieceOrder.Add(TEXT("level"));
	{
		// 2026-11-30 (gvbz, audit; Mock_Examine_Player): the title bar's line across the inside, in the old band's middle. Audit fixes 2:
		// a creature has the same line (it kept the thick band).
		TSharedRef<SWidget> Line = SNew(PersonalUIExamineData::SPersonalUIExamineLine);
		Canvas.Add(Line, FIntRect(0, Css(RuleTopCss + 2.f, Step), Css(360.f, Step), Css(RuleTopCss + 2.f, Step) + Css(2.f, Step)));
		Pieces.Add(TEXT("header line"), Line);
		PieceOrder.Add(TEXT("header line"));
	}
	float RowCss = StatsTopCss;
	for (const PersonalUIExamine::FRow& Row : Model.Stats)
	{
		AddRow(Canvas, Row, FIntRect(EdgeLeftPx(Step), Css(RowCss, Step), EdgeRightPx(Css(PersonalUIExamine::InsideWidthCss, Step), Step), Css(RowCss + 28.f, Step)), Step, Pieces, PieceOrder);
		RowCss += 28.f;
	}
	for (const PersonalUIExamine::FRow& Row : Model.Extras)
	{
		if (Row.bHeading)
		{
			if (Row.Label.IsEmpty())
			{
				RowCss += 8.f;
				continue;
			}
			RowCss += 12.f;
			AddHeading(Canvas, Row.Label, FIntRect(EdgeLeftPx(Step), Css(RowCss, Step), EdgeRightPx(Css(PersonalUIExamine::InsideWidthCss, Step), Step), Css(RowCss + 21.f, Step)), Step, Pieces, PieceOrder);
			RowCss += 21.f + 8.f;
			continue;
		}
		AddRow(Canvas, Row, FIntRect(EdgeLeftPx(Step), Css(RowCss, Step), EdgeRightPx(Css(PersonalUIExamine::InsideWidthCss, Step), Step), Css(RowCss + 28.f, Step)), Step, Pieces, PieceOrder);
		RowCss += 28.f;
	}
	if (!Model.Legend.IsEmpty())
	{
		RowCss += 8.f;
		TSharedRef<SBox> Legend = CenteredLine(Txt(Model.Legend), PersonalUIFonts::Font(Body), PersonalUIText::InkMuted(), LineH, Step, HAlign_Left);
		Canvas.Add(Legend, FIntRect(EdgeLeftPx(Step), Css(RowCss, Step), EdgeRightPx(Css(PersonalUIExamine::InsideWidthCss, Step), Step), Css(RowCss, Step) + LineH));
		Pieces.Add(TEXT("legend"), Legend);
		PieceOrder.Add(TEXT("legend"));
	}
}
