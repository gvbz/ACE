#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/SWidget.h"
#include "Widgets/Text/SMultiLineEditableText.h"
#include "Widgets/Text/STextBlock.h"

/**
 * New interface, 2026-11-29 (gvbz): all regular text is 15 css px. A walk over every text of a widget tree at 100% (text blocks and the
 * inputs' editable texts), each by its font: regular text must be 15; bold text 15 (values), 16 only for the names that stay larger (the
 * pack window's and the Shortcut Menu's name, the tooltip title), 17 (window titles and the character's name), 18 (headings and both tab
 * rows); the small sizes (10 to 14: tooltip lines, key labels, counts, the target window's name, captions) and the large numbers (46)
 * are on purpose other sizes. The book's text (16/26) is in an input that names itself (AllowedRegular16).
 */
namespace PersonalUITextSizeCheck
{
	struct FText
	{
		FString Text;
		float Css = 0.f;
		bool bBold = false;
		FString Type;
	};

	inline void Collect(const TSharedRef<SWidget>& Widget, TArray<FText>& Out)
	{
		auto Add = [&Out](const FSlateFontInfo& Font, const FString& Text, const FString& Type)
		{
			FText T;
			T.Text = Text;
			T.Css = FMath::RoundToFloat(Font.Size / 0.75f * 100.f) / 100.f;
			T.bBold = Font.TypefaceFontName == FName(TEXT("Bold"));
			T.Type = Type;
			Out.Add(T);
		};
		const FName Type = Widget->GetType();
		if (Type == FName(TEXT("STextBlock")))
		{
			const TSharedRef<STextBlock> B = StaticCastSharedRef<STextBlock>(Widget);
			Add(B->GetFont(), B->GetText().ToString(), TEXT("text"));
		}
		else if (Type == FName(TEXT("SEditableText")))
		{
			const TSharedRef<SEditableText> E = StaticCastSharedRef<SEditableText>(Widget);
			Add(E->GetFont(), E->GetText().ToString(), TEXT("input"));
		}
		else if (Type == FName(TEXT("SMultiLineEditableText")))
		{
			const TSharedRef<SMultiLineEditableText> E = StaticCastSharedRef<SMultiLineEditableText>(Widget);
			Add(E->GetFont(), E->GetText().ToString().Left(30), TEXT("area"));
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I)
		{
			Collect(Children->GetChildAt(I), Out);
		}
	}

	/** The rule: an empty string when the text's size is allowed, else why not. Names: the texts that may be bold 16. */
	inline FString Judge(const FText& T, const TSet<FString>& Names, bool bAllowRegular16)
	{
		const float Css = T.Css;
		auto Is = [Css](float V) { return FMath::IsNearlyEqual(Css, V, 0.05f); };
		if (Css <= 14.05f || Is(46.f))
		{
			return FString();
		}
		if (!T.bBold)
		{
			if (Is(float(PersonalUISizes::TextCss)))
			{
				return FString();
			}
			if (Is(16.f) && bAllowRegular16)
			{
				return FString();
			}
			return FString::Printf(TEXT("regular text at %.2f css px, not %d"), Css, PersonalUISizes::TextCss);
		}
		if (Is(float(PersonalUISizes::TextCss)) || Is(17.f) || Is(18.f))
		{
			return FString();
		}
		if (Is(float(PersonalUISizes::NameCss)))
		{
			return Names.Contains(T.Text) ? FString() : FString::Printf(TEXT("bold %.2f css px and not a name that stays 16"), Css);
		}
		return FString::Printf(TEXT("bold text at %.2f css px: no such size"), Css);
	}

	/**
	 * Walks a tree, judges every text, and reports to the test: one failure per text that breaks the rule. Required: texts that must be
	 * found at a size (a heading's 18, a title's 17, a name's 16). Returns how many texts were walked.
	 */
	inline int32 Check(FAutomationTestBase& Test, const TSharedRef<SWidget>& Root, const FString& Where, const TSet<FString>& Names,
		const TMap<FString, float>& Required = TMap<FString, float>(), bool bAllowRegular16 = false, TArray<FString>* Lines = nullptr)
	{
		TArray<FText> All;
		Collect(Root, All);
		TMultiMap<FString, float> Found;
		for (const FText& T : All)
		{
			const FString Why = Judge(T, Names, bAllowRegular16);
			Test.TestTrue(FString::Printf(TEXT("%s: '%s' (%s %s %.2f css px)%s%s"), *Where, *T.Text.Left(40), *T.Type, T.bBold ? TEXT("bold") : TEXT("regular"), T.Css,
				Why.IsEmpty() ? TEXT("") : TEXT(": "), *Why), Why.IsEmpty());
			if (!T.Text.IsEmpty())
			{
				Found.Add(T.Text, T.Css);
			}
			if (Lines)
			{
				Lines->Add(FString::Printf(TEXT("%s | %s | %s | %s | %.2f"), *Where, *T.Text.Left(40).Replace(TEXT("\n"), TEXT(" ")), *T.Type, T.bBold ? TEXT("bold") : TEXT("regular"), T.Css));
			}
		}
		for (const TPair<FString, float>& R : Required)
		{
			// The same words may also be another text (Settings is a tab and a Keybinds command): one of them at the size.
			TArray<float> Sizes;
			Found.MultiFind(R.Key, Sizes);
			const bool bAt = Sizes.ContainsByPredicate([&R](float Css) { return FMath::IsNearlyEqual(Css, R.Value, 0.05f); });
			FString Seen;
			for (const float Css : Sizes)
			{
				Seen += FString::Printf(TEXT("%s%.2f"), Seen.IsEmpty() ? TEXT("") : TEXT(", "), Css);
			}
			Test.TestTrue(FString::Printf(TEXT("%s: '%s' at %.0f css px (%s)"), *Where, *R.Key, R.Value, Seen.IsEmpty() ? TEXT("not found") : *Seen), bAt);
		}
		return All.Num();
	}
}
#endif
