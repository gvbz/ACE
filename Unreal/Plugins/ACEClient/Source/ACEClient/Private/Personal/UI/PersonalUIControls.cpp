#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIPieceNames.h"
#include "Personal/UI/PersonalNewInterface.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIFrame.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWheel.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIDesktopSpace.h"
#include "Brushes/SlateColorBrush.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/CoreDelegates.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/SMultiLineEditableText.h"
#include "Widgets/Text/STextBlock.h"

using PersonalUISizes::ESize;
using PersonalUISizes::EText;
using PersonalUIScale::Units;

namespace PersonalUIText
{
int32 CssWidthPx(const FString& Text, EText Style, int32 Step)
{
	return CssWidthPx(Text, FPersonalUIStyle::Get().Font(Style), Step);
}

int32 CssWidthPx(const FString& Text, const FSlateFontInfo& InFont, int32 Step)
{
	return FMath::CeilToInt(CssWidth(Text, InFont, Step) - 0.01f);
}

float CssWidth(const FString& Text, const FSlateFontInfo& InFont, int32 Step)
{
	const float Css = InFont.Size / 0.75f;
	float Width = Text.Len() * Css * 0.53f * Step / 100.f; // Estimate when no renderer can measure.
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		// Shaped as the text is drawn (HarfBuzz, with the font's kerning: "Te", "Fa"); the font measure service leaves the
		// kerning out and comes out 2 to 3 px wider for Far Terrain. At 8 times the size (the font is not hinted, so advances
		// scale) and divided back, the whole-pixel advances are within 1/8 px of the browser's fractional ones.
		constexpr float Fine = 8.f;
		FSlateFontInfo Font = InFont;
		Font.LetterSpacing = 0;
		const FShapedGlyphSequenceRef Shaped = FSlateApplication::Get().GetRenderer()->GetFontCache()->ShapeBidirectionalText(
			Text, Font, Step / 100.f * Fine, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::FullShaping);
		Width = float(Shaped->GetMeasuredWidth()) / Fine;
	}
	// The palette's letter spacing, after every character (Slate draws none under a whole pixel).
	Width += Text.Len() * InFont.LetterSpacing / 1000.f * Css * Step / 100.f;
	return Width;
}

int32 DrawnWidthPx(const FString& Text, const FSlateFontInfo& InFont, int32 Step)
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return CssWidthPx(Text, InFont, Step);
	}
	// Shaped as the text block's layout shapes it, at the scale it is drawn at (whole-pixel glyph advances there).
	const FShapedGlyphSequenceRef Shaped = FSlateApplication::Get().GetRenderer()->GetFontCache()->ShapeBidirectionalText(
		Text, InFont, Step / 100.f, TextBiDi::ETextDirection::LeftToRight, GetDefaultTextShapingMethod());
	return Shaped->GetMeasuredWidth();
}

FInk DrawnInk(const FString& Text, const FSlateFontInfo& InFont, int32 Step)
{
	FInk Out;
	Out.Advance = DrawnWidthPx(Text, InFont, Step);
	Out.Right = Out.Advance;
	if (Text.IsEmpty() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return Out;
	}
	// Each glyph's bitmap as the renderer draws it (its left bearing and its width), at its pen position.
	const TSharedRef<FSlateFontCache> Cache = FSlateApplication::Get().GetRenderer()->GetFontCache();
	const FShapedGlyphSequenceRef Shaped = Cache->ShapeBidirectionalText(Text, InFont, Step / 100.f, TextBiDi::ETextDirection::LeftToRight, GetDefaultTextShapingMethod());
	int32 Pen = 0, Min = MAX_int32, Max = MIN_int32;
	for (const FShapedGlyphEntry& Glyph : Shaped->GetGlyphsToRender())
	{
		const FShapedGlyphFontAtlasData Data = Cache->GetShapedGlyphFontAtlasData(Glyph, InFont.OutlineSettings);
		if (Data.Valid && Data.USize > 0)
		{
			const int32 Left = Pen + Glyph.XOffset + Data.HorizontalOffset;
			Min = FMath::Min(Min, Left);
			Max = FMath::Max(Max, Left + Data.USize);
		}
		Pen += Glyph.XAdvance;
	}
	if (Min <= Max)
	{
		Out.Left = Min;
		Out.Right = Max;
	}
	return Out;
}

FInk VisibleInk(const FString& Text, const FSlateFontInfo& InFont, int32 Step)
{
	FInk Out = DrawnInk(Text, InFont, Step);
	if (Text.IsEmpty() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return Out;
	}
	// A column shows from this coverage (of 255): fainter ones are lost on the tooltip's stone (measured: ACE.Personal.UI.TooltipWidth).
	constexpr uint8 Shows = 70;
	// The faint columns at a glyph's left and right, by its font, size, glyph and bitmap.
	static TMap<FString, FIntPoint> Faint;
	const TSharedRef<FSlateFontCache> Cache = FSlateApplication::Get().GetRenderer()->GetFontCache();
	const FShapedGlyphSequenceRef Shaped = Cache->ShapeBidirectionalText(Text, InFont, Step / 100.f, TextBiDi::ETextDirection::LeftToRight, GetDefaultTextShapingMethod());
	TMap<int32, TArray<uint8>> Atlases;
	int32 Pen = 0, Min = MAX_int32, Max = MIN_int32;
	for (const FShapedGlyphEntry& Glyph : Shaped->GetGlyphsToRender())
	{
		const FShapedGlyphFontAtlasData Data = Cache->GetShapedGlyphFontAtlasData(Glyph, InFont.OutlineSettings);
		if (Data.Valid && Data.USize > 0 && Data.VSize > 0)
		{
			const FString Key = FString::Printf(TEXT("%s|%.3f|%u|%dx%d|%d"), *InFont.TypefaceFontName.ToString(), InFont.Size * Step / 100.f, Glyph.GlyphIndex, Data.USize, Data.VSize,
				Data.HorizontalOffset);
			FIntPoint Columns = FIntPoint::ZeroValue;
			if (const FIntPoint* Found = Faint.Find(Key))
			{
				Columns = *Found;
			}
			else if (ISlateFontTexture* Texture = Cache->GetFontTexture(Data.TextureIndex); Texture && Texture->GetContentType() == ESlateFontAtlasContentType::Alpha && Texture->GetSlateTexture())
			{
				TArray<uint8>* Pixels = Atlases.Find(Data.TextureIndex);
				if (!Pixels)
				{
					Pixels = &Atlases.Add(Data.TextureIndex);
					Texture->GetAtlasDataCopy(*Pixels);
				}
				const int32 Width = int32(Texture->GetSlateTexture()->GetWidth());
				auto ColumnShows = [&](int32 X)
				{
					for (int32 Y = 0; Y < Data.VSize; ++Y)
					{
						const int32 At = (Data.StartV + Y) * Width + Data.StartU + X;
						if (Pixels->IsValidIndex(At) && (*Pixels)[At] >= Shows)
						{
							return true;
						}
					}
					return false;
				};
				int32 First = 0, Last = Data.USize - 1;
				while (First < Data.USize && !ColumnShows(First))
				{
					++First;
				}
				// No column shows: not drawn into the atlas yet (or nothing to see); the whole bitmap, asked again next time.
				if (First < Data.USize)
				{
					while (!ColumnShows(Last))
					{
						--Last;
					}
					Columns = FIntPoint(First, Data.USize - 1 - Last);
					if (Faint.Num() > 2048)
					{
						Faint.Reset();
					}
					Faint.Add(Key, Columns);
				}
			}
			const int32 Left = Pen + Glyph.XOffset + Data.HorizontalOffset;
			Min = FMath::Min(Min, Left + Columns.X);
			Max = FMath::Max(Max, Left + Data.USize - Columns.Y);
		}
		Pen += Glyph.XAdvance;
	}
	if (Min < Max)
	{
		Out.Left = Min;
		Out.Right = Max;
	}
	return Out;
}

FLinearColor Ink() { return FLinearColor(FColor(0xF9, 0xF9, 0xF3)); }
FLinearColor InkDisabled() { return FLinearColor(FColor(0x7D, 0x7A, 0x73)); }
FLinearColor InkMuted() { return FLinearColor(FColor(0xA8, 0xA4, 0x9A)); }
FLinearColor Gold100() { return FLinearColor(FColor(0xF6, 0xEA, 0xB3)); }
FLinearColor Focus() { return FLinearColor(FColor(0x6D, 0xD1, 0xFF)); }
}

namespace PersonalUIControlsData
{
	void PaintImage(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 W, int32 H, FLinearColor Tint)
	{
		// Frame cost (2026-12-03): the brush, size, pad and fallback in one lookup.
		const FPersonalUIStyle::FDrawn D = FPersonalUIStyle::Get().DrawnTo(Piece, FIntPoint(W, H));
		if (D.Size.X > 0 && !D.bFallback)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X - D.Pad), float(Y - D.Pad), float(D.Size.X), float(D.Size.Y)), D.Brush, ESlateDrawEffect::None, Tint);
		}
		else
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), float(W), float(H)), D.Brush, ESlateDrawEffect::None, Tint);
		}
	}

	void PaintImageStretched(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 W, int32 H, int32 CapPx)
	{
		const FPersonalUIStyle::FDrawn D = FPersonalUIStyle::Get().Drawn(Piece);
		const FSlateBrush* Brush = D.Brush;
		const FIntPoint Size = D.Size;
		if (!Brush || Size.X <= 0 || D.bFallback)
		{
			PaintImage(Out, Layer, G, Piece, X, Y, W, H);
			return;
		}
		const int32 Pad = D.Pad;
		const float Cap = float(FMath::Clamp(Pad + CapPx, 0, Size.X / 2 - 1));
		FSlateBrush Stretched = *Brush;
		Stretched.DrawAs = ESlateBrushDrawType::Box;
		Stretched.Tiling = ESlateBrushTileType::NoTile;
		Stretched.Margin = FMargin(Cap / float(Size.X), 0.f, Cap / float(Size.X), 0.f);
		FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X - Pad), float(Y - Pad), float(W + 2 * Pad), float(Size.Y)), &Stretched);
	}

	void PaintBox(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 W, int32 H)
	{
		const FPersonalUIStyle::FDrawn D = FPersonalUIStyle::Get().Drawn(Piece);
		const float Pad = float(D.Pad);
		FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, X - Pad, Y - Pad, W + 2.f * Pad, H + 2.f * Pad), D.Brush);
	}

	FIntPoint ArtSpanPx(const FPersonalUIStyle::FDrawn& D, int32 H)
	{
		const int32 Art = D.Size.Y - 2 * D.Pad;
		return D.bFallback || Art <= 0 ? FIntPoint(0, H) : FIntPoint((H - Art) / 2, Art);
	}

	void PaintBoxArtHigh(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, int32 X, int32 Y, int32 W, int32 H)
	{
		const FPersonalUIStyle::FDrawn D = FPersonalUIStyle::Get().Drawn(Piece);
		const FIntPoint Span = ArtSpanPx(D, H);
		const float Pad = float(D.Pad);
		FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, X - Pad, Y + Span.X - Pad, W + 2.f * Pad, Span.Y + 2.f * Pad), D.Brush);
	}

	void PaintLine(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, int32 X, int32 Y, int32 W, int32 H, FLinearColor Color)
	{
		static const FSlateColorBrush White(FLinearColor::White);
		FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), float(W), float(H)), &White, ESlateDrawEffect::None, Color);
	}

	FLinearColor Shade(float K)
	{
		const uint8 V = uint8(FMath::Clamp(FMath::RoundToInt(K * 255.f), 0, 255));
		return FLinearColor::FromSRGBColor(FColor(V, V, V, 255));
	}

	/** Where a text's line box goes in a box of BoxH pixels, glyphs moved down as CSS places them (half-leading). */
	int32 LineTopPx(int32 BoxH, int32 Step)
	{
		return (BoxH - PersonalUISizes::LineHeightPx(EText::Body, Step)) / 2 + FPersonalUIStyle::Get().HalfLeadingPx(EText::Body, Step);
	}

	const FSlateBrush* CaretBrush()
	{
		static FSlateColorBrush Brush(PersonalUIText::Ink());
		Brush.ImageSize = FVector2D(1.0, 1.0);
		return &Brush;
	}

	const FSlateBrush* SelectionBrush()
	{
		static const FSlateColorBrush Brush(PersonalUIText::Focus().CopyWithNewOpacity(0.35f));
		return &Brush;
	}

	/** Paints the open lists in place (tests: the offscreen renderer does not paint deferred elements). */
	bool bListInPlace = false;

	/**
	 * A press outside an open dropdown closes it; a press outside a text input that is being edited ends the editing. The press
	 * goes on as usual.
	 */
	class FInput final : public IInputProcessor
	{
	public:
		virtual void Tick(float, FSlateApplication&, TSharedRef<ICursor>) override {}
		virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event) override;
		virtual bool HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event) override;
		virtual bool HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& Event) override;
		virtual const TCHAR* GetDebugName() const override { return TEXT("PersonalUIControls"); }
	};

	TMap<FName, TFunction<void(const FKey&, bool)>> KeyListeners;

	TArray<TWeakPtr<SPersonalUISelect>> OpenSelects;
	TArray<TWeakPtr<SPersonalUITextInput>> Inputs;
	TArray<TPair<TWeakPtr<SWidget>, TFunction<void(FVector2D)>>> PressListeners;
	TSharedPtr<FInput> Processor;

	void EnsureInput()
	{
		if (Processor || !FSlateApplication::IsInitialized())
		{
			return;
		}
		Processor = MakeShared<FInput>();
		FSlateApplication::Get().RegisterInputPreProcessor(Processor);
		FCoreDelegates::OnPreExit.AddLambda([]
		{
			if (Processor && FSlateApplication::IsInitialized())
			{
				FSlateApplication::Get().UnregisterInputPreProcessor(Processor);
			}
			Processor.Reset();
		});
	}

	bool FInput::HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent& Event)
	{
		PersonalUIControls::HandlePressAt(Event.GetScreenSpacePosition());
		return false;
	}

	void TellKey(const FKey& Key, bool bDown)
	{
		// A copy: a listener may set another.
		for (const TPair<FName, TFunction<void(const FKey&, bool)>>& Listener : TMap<FName, TFunction<void(const FKey&, bool)>>(KeyListeners))
		{
			if (Listener.Value)
			{
				Listener.Value(Key, bDown);
			}
		}
	}

	bool FInput::HandleKeyDownEvent(FSlateApplication&, const FKeyEvent& Event)
	{
		if (!KeyListeners.IsEmpty() && !Event.IsRepeat())
		{
			TellKey(Event.GetKey(), true);
		}
		return false;
	}

	bool FInput::HandleKeyUpEvent(FSlateApplication&, const FKeyEvent& Event)
	{
		if (!KeyListeners.IsEmpty())
		{
			TellKey(Event.GetKey(), false);
		}
		return false;
	}
}

namespace PersonalUIControls
{
void HandlePressAt(FVector2D Absolute)
{
	using namespace PersonalUIControlsData;
	// Copies: closing changes the lists.
	for (const TWeakPtr<SPersonalUISelect>& Weak : TArray<TWeakPtr<SPersonalUISelect>>(OpenSelects))
	{
		if (const TSharedPtr<SPersonalUISelect> Select = Weak.Pin(); Select && Select->IsOpen() && !Select->IsOverSelf(Absolute))
		{
			Select->Close();
		}
	}
	for (const TWeakPtr<SPersonalUITextInput>& Weak : TArray<TWeakPtr<SPersonalUITextInput>>(Inputs))
	{
		if (const TSharedPtr<SPersonalUITextInput> Input = Weak.Pin(); Input && Input->IsEditing() && !Input->GetTickSpaceGeometry().IsUnderLocation(Absolute))
		{
			Input->EndEditing();
		}
	}
	PressListeners.RemoveAll([](const TPair<TWeakPtr<SWidget>, TFunction<void(FVector2D)>>& L) { return !L.Key.IsValid(); });
	for (const TPair<TWeakPtr<SWidget>, TFunction<void(FVector2D)>>& Listener : TArray<TPair<TWeakPtr<SWidget>, TFunction<void(FVector2D)>>>(PressListeners))
	{
		if (Listener.Key.IsValid())
		{
			Listener.Value(Absolute);
		}
	}
}

void SetListInPlaceForTests(bool bInPlace)
{
	PersonalUIControlsData::bListInPlace = bInPlace;
}

bool IsListInPlaceForTests()
{
	return PersonalUIControlsData::bListInPlace;
}

void AddPressListener(const TWeakPtr<SWidget>& Owner, TFunction<void(FVector2D)> OnPress)
{
	PersonalUIControlsData::PressListeners.Emplace(Owner, MoveTemp(OnPress));
	PersonalUIControlsData::EnsureInput();
}

void SetKeyListener(FName Name, TFunction<void(const FKey& Key, bool bDown)> OnKey)
{
	PersonalUIControlsData::KeyListeners.Add(Name, MoveTemp(OnKey));
	PersonalUIControlsData::EnsureInput();
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Gem

void SPersonalUIGem::Construct(const FArguments& InArgs)
{
	Symbol = InArgs._Symbol;
	bSmall = InArgs._bSmall;
	bToggle = InArgs._bToggle;
	bNoSymbol = InArgs._bNoSymbol;
	bOnAttribute = InArgs._bOn;
	bOwnOn = InArgs._bOn.Get(false);
	ForceLook = InArgs._ForceLook;
	OnClicked = InArgs._OnClicked;
	OnToggled = InArgs._OnToggled;
	OnAct = FSimpleDelegate::CreateSP(this, &SPersonalUIGem::Act);
	// Frame cost (2026-12-03): the symbol's two names made once (asked on every paint).
	SymbolNames[0] = SymbolName(Symbol, bSmall, false);
	SymbolNames[1] = SymbolName(Symbol, bSmall, true);
	// The wiki window: a sign with a picture per look (it covers the gem's face).
	bLookSymbols = !Symbol.IsEmpty() && FPersonalUIStyle::Get().HasPiece(LookSymbolName(Symbol, bSmall, false, EPersonalUIPressLook::Hover));
	if (bLookSymbols)
	{
		const EPersonalUIPressLook Looks[3] = {EPersonalUIPressLook::Ready, EPersonalUIPressLook::Hover, EPersonalUIPressLook::Held};
		for (int32 I = 0; I < 6; ++I)
		{
			LookSymbols[I] = LookSymbolName(Symbol, bSmall, I >= 3, Looks[I % 3]);
		}
	}
	if (!Symbol.IsEmpty() && !FPersonalUIStyle::Get().HasPiece(SymbolNames[0]))
	{
		UE_LOG(LogTemp, Warning, TEXT("PersonalUI: no gem symbol '%s' for a %s gem"), *Symbol, bSmall ? TEXT("small") : TEXT("regular"));
	}
	const float Size = Units(bSmall ? ESize::GemSmall : ESize::Gem);
	ChildSlot[SNew(SBox).WidthOverride(Size).HeightOverride(Size)];
}

bool SPersonalUIGem::IsOn() const
{
	return bToggle && (bOnAttribute.IsBound() ? bOnAttribute.Get() : bOwnOn);
}

void SPersonalUIGem::Act()
{
	if (bToggle)
	{
		const bool bNew = !IsOn();
		if (!bOnAttribute.IsBound())
		{
			bOwnOn = bNew;
		}
		OnToggled.ExecuteIfBound(bNew);
	}
	OnClicked.ExecuteIfBound();
}

FName SPersonalUIGem::BodyName(bool bInSmall, bool bOn, EPersonalUIPressLook Look, bool bEnabled)
{
	const TCHAR* Prefix = bInSmall ? TEXT("gem_sm_") : TEXT("gem_");
	const TCHAR* Name = !bEnabled ? TEXT("disabled")
		: Look == EPersonalUIPressLook::Held ? (bOn ? TEXT("on_held") : TEXT("held"))
		: Look == EPersonalUIPressLook::Hover ? (bOn ? TEXT("on_hover") : TEXT("off_hover"))
		: (bOn ? TEXT("on") : TEXT("off"));
	return PersonalUIPieceNames::Join(Prefix, Name);
}

FName SPersonalUIGem::SymbolName(const FString& InSymbol, bool bInSmall, bool bOnSymbol)
{
	return FName(FString::Printf(TEXT("sym_%s%s_%s"), *InSymbol, bInSmall ? TEXT("_sm") : TEXT(""), bOnSymbol ? TEXT("on") : TEXT("off")));
}

FName SPersonalUIGem::LookSymbolName(const FString& InSymbol, bool bInSmall, bool bOn, EPersonalUIPressLook Look)
{
	const TCHAR* Name = Look == EPersonalUIPressLook::Held ? (bOn ? TEXT("on_held") : TEXT("held"))
		: Look == EPersonalUIPressLook::Hover ? (bOn ? TEXT("on_hover") : TEXT("off_hover"))
		: (bOn ? TEXT("on") : TEXT("off"));
	return FName(FString::Printf(TEXT("sym_%s%s_%s"), *InSymbol, bInSmall ? TEXT("_sm") : TEXT(""), Name));
}

FName SPersonalUIGem::GetBodyName() const
{
	return BodyName(bSmall, IsOn(), GetLook(), IsEnabled());
}

bool SPersonalUIGem::IsSymbolLowered() const
{
	return IsEnabled() && !bLookSymbols && GetLook() == EPersonalUIPressLook::Held;
}

FName SPersonalUIGem::GetSymbolName() const
{
	if (bLookSymbols && IsEnabled())
	{
		const EPersonalUIPressLook Look = GetLook();
		return LookSymbols[(IsOn() ? 3 : 0) + (Look == EPersonalUIPressLook::Held ? 2 : Look == EPersonalUIPressLook::Hover ? 1 : 0)];
	}
	// Off: dark on gold; on, and while held: green.
	return SymbolNames[IsOn() || IsSymbolLowered() ? 1 : 0];
}

float SPersonalUIGem::GetSymbolShade() const
{
	if (!IsEnabled())
	{
		return 0.5f;
	}
	return !bLookSymbols && IsOn() && GetLook() == EPersonalUIPressLook::Held ? 0.78f : 1.f;
}

int32 SPersonalUIGem::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIControlsData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PaintImage(OutDrawElements, LayerId, AllottedGeometry, GetBodyName(), 0, 0, Size.X, Size.Y);
	if (!bNoSymbol && !Symbol.IsEmpty())
	{
		const FName Piece = GetSymbolName();
		if (!FPersonalUIStyle::Get().IsFallback(Piece))
		{
			const int32 Lower = IsSymbolLowered() ? PersonalUISizes::CssPx(1.f, PersonalUIScale::Step()) : 0;
			PaintImage(OutDrawElements, LayerId + 1, AllottedGeometry, Piece, 0, Lower, Size.X, Size.Y, Shade(GetSymbolShade()));
		}
	}
	return LayerId + 1;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Check box, radio, toggle

void SPersonalUICheck::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	DisabledOpacity = InArgs._DisabledOpacity;
	bCheckedAttribute = InArgs._bChecked;
	bOwnChecked = InArgs._bChecked.Get(false);
	ForceLook = InArgs._ForceLook;
	OnChanged = InArgs._OnChanged;
	OnAct = FSimpleDelegate::CreateSP(this, &SPersonalUICheck::Act);
	const int32 Step = PersonalUIScale::Step();
	ControlPx = Kind == EPersonalUICheckKind::Toggle ? FIntPoint(PersonalUISizes::Px(ESize::ToggleWidth, Step), PersonalUISizes::Px(ESize::ToggleHeight, Step))
		: FIntPoint(PersonalUISizes::Px(ESize::CheckBox, Step), PersonalUISizes::Px(ESize::CheckBox, Step));
	const int32 Line = PersonalUISizes::LineHeightPx(EText::Body, Step);
	HeightPx = FMath::Max(ControlPx.Y, Line);
	// The label row as the palette lays it out: the control, space-3, the label. Stage E2: the label's capitals centered on the row
	// (stage B's text rule; the palette's line box put them 0.9 px high).
	const int32 Gap = PersonalUISizes::Px(ESize::Space3, Step);
	const int32 Width = ControlPx.X + Gap + PersonalUIText::CssWidthPx(InArgs._Text.ToString(), EText::Body, Step);
	const int32 LabelTop = PersonalUITextCenter::TextTopPx(0.f, float(HeightPx), FPersonalUIStyle::Get().TextStyle(EText::Body), Step);
	LabelLines.Reset();
	if (InArgs._WrapWidthCss > 0)
	{
		// Stage E4: the label wraps at spaces in the room after the control, each line in its own 20 css px line box with the
		// capitals centered as on one line; the control centered on the lines (as the cards draw a two-line label).
		const int32 Room = PersonalUISizes::CssPx(float(InArgs._WrapWidthCss), Step) - ControlPx.X - Gap;
		TArray<FString> Words, Lines;
		InArgs._Text.ToString().ParseIntoArray(Words, TEXT(" "), true);
		FString LineText;
		for (const FString& Word : Words)
		{
			const FString Candidate = LineText.IsEmpty() ? Word : LineText + TEXT(" ") + Word;
			if (!LineText.IsEmpty() && PersonalUIText::CssWidthPx(Candidate, EText::Body, Step) > Room)
			{
				Lines.Add(LineText);
				LineText = Word;
			}
			else
			{
				LineText = Candidate;
			}
		}
		Lines.Add(LineText);
		HeightPx = FMath::Max(ControlPx.Y, Line * Lines.Num());
		const int32 LineTop = PersonalUITextCenter::TextTopPx(0.f, float(Line), FPersonalUIStyle::Get().TextStyle(EText::Body), Step);
		TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
		for (const FString& Each : Lines)
		{
			TSharedPtr<STextBlock> Text;
			Box->AddSlot().AutoHeight()
			[
				SNew(SBox).HeightOverride(Units(Line)).VAlign(VAlign_Top).Padding(0.f, Units(LineTop), 0.f, 0.f)
				[
					SAssignNew(Text, STextBlock)
					.Text(FText::FromString(Each))
					.TextStyle(&FPersonalUIStyle::Get().TextStyle(EText::Body))
					.ColorAndOpacity_Lambda([this, Ink = InArgs._LabelInk] { return FSlateColor(IsEnabled() ? Ink.Get(PersonalUIText::Ink()) : PersonalUIText::InkDisabled()); })
				]
			];
			LabelLines.Add(Text);
		}
		Label = LabelLines[0];
		ChildSlot
		[
			// Long check fixes: the row takes the hit, so a click on the box acts as one on the text whatever visibility the
			// owner gives the check (SelfHitTestInvisible left only the text hit-testable).
			SNew(SBox)
			.Visibility(EVisibility::Visible)
			.WidthOverride(Units(PersonalUISizes::CssPx(float(InArgs._WrapWidthCss), Step)))
			.HeightOverride(Units(HeightPx))
			.HAlign(HAlign_Left)
			.VAlign(VAlign_Top)
			.Padding(Units(ControlPx.X + Gap), 0.f, 0.f, 0.f)
			[
				Box
			]
		];
		return;
	}
	ChildSlot
	[
		// Long check fixes: the row takes the hit (the box as the text), whatever visibility the owner gives the check.
		SNew(SBox)
		.Visibility(EVisibility::Visible)
		.WidthOverride(Units(Width))
		.HeightOverride(Units(HeightPx))
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(Units(ControlPx.X + Gap), Units(LabelTop), 0.f, 0.f)
		[
			SAssignNew(Label, STextBlock)
			.Text(InArgs._Text)
			.TextStyle(&FPersonalUIStyle::Get().TextStyle(EText::Body))
			.ColorAndOpacity_Lambda([this, Ink = InArgs._LabelInk] { return FSlateColor(IsEnabled() ? Ink.Get(PersonalUIText::Ink()) : PersonalUIText::InkDisabled()); })
		]
	];
	LabelLines.Add(Label);
}

bool SPersonalUICheck::IsChecked() const
{
	return bCheckedAttribute.IsBound() ? bCheckedAttribute.Get() : bOwnChecked;
}

void SPersonalUICheck::Act()
{
	const bool bNow = IsChecked();
	// A radio only turns on.
	if (Kind == EPersonalUICheckKind::Radio && bNow)
	{
		return;
	}
	if (!bCheckedAttribute.IsBound())
	{
		bOwnChecked = !bNow;
	}
	OnChanged.ExecuteIfBound(!bNow);
}

FName SPersonalUICheck::PieceName(EPersonalUICheckKind InKind, bool bChecked, EPersonalUIPressLook Look, bool bEnabled)
{
	const TCHAR* Prefix = InKind == EPersonalUICheckKind::Radio ? TEXT("radio") : InKind == EPersonalUICheckKind::Toggle ? TEXT("toggle") : TEXT("check");
	if (!bEnabled)
	{
		return PersonalUIPieceNames::Join(Prefix, TEXT("_disabled_"), bChecked ? TEXT("on") : TEXT("off"));
	}
	const TCHAR* Suffix = Look == EPersonalUIPressLook::Held ? TEXT("_held") : Look == EPersonalUIPressLook::Hover ? TEXT("_hover") : TEXT("");
	return PersonalUIPieceNames::Join(Prefix, TEXT("_"), bChecked ? TEXT("on") : TEXT("off"), Suffix);
}

FName SPersonalUICheck::GetPieceName() const
{
	return PieceName(Kind, IsChecked(), GetLook(), IsEnabled());
}

int32 SPersonalUICheck::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintImage(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), 0, (Size.Y - ControlPx.Y) / 2, ControlPx.X, ControlPx.Y,
		FLinearColor(1.f, 1.f, 1.f, IsEnabled() ? 1.f : DisabledOpacity));
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// Dropdown

namespace PersonalUIControlsData
{
	/** The row's text: body text with a 0/1 black shadow; green text with a thin dark outline for the palette's glow. */
	const FTextBlockStyle& RowTextStyle(bool bGreen)
	{
		static TMap<int32, FTextBlockStyle> Styles;
		static int32 Step = 0;
		if (Step != PersonalUIScale::Step() || !FPersonalUIStyle::Get().IsFontLoaded())
		{
			Styles.Reset();
			Step = PersonalUIScale::Step();
		}
		FTextBlockStyle& Style = Styles.FindOrAdd(bGreen ? 1 : 0);
		Style = FPersonalUIStyle::Get().TextStyle(EText::Body);
		if (bGreen)
		{
			FSlateFontInfo Font = Style.Font;
			Font.OutlineSettings.OutlineSize = 1;
			Font.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.25f);
			Style.SetFont(Font);
			Style.SetShadowOffset(FVector2D(0.f, 1.f));
			Style.SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.6f));
		}
		else
		{
			Style.SetShadowOffset(FVector2D(0.f, 1.f));
			Style.SetShadowColorAndOpacity(FLinearColor::Black);
		}
		return Style;
	}

	const FTextBlockStyle& FaceTextStyle(bool bGreen)
	{
		static FTextBlockStyle Stone, Green;
		Stone = FPersonalUIStyle::Get().TextStyle(EText::Body);
		if (!bGreen)
		{
			return Stone;
		}
		Green = RowTextStyle(true);
		return Green;
	}
}

void SPersonalUISelectFace::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	ForceLook = InArgs._ForceLook;
	OnAct = FSimpleDelegate::CreateLambda([Weak = Owner]
	{
		if (const TSharedPtr<SPersonalUISelect> Select = Weak.Pin())
		{
			Select->IsOpen() ? Select->Close() : Select->Open();
		}
	});
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	const bool bGreen = Select && Select->IsGreen();
	const int32 Step = PersonalUIScale::Step();
	const int32 W = Select ? Select->GetWidthPx() : PersonalUISizes::CssPx(190.f, Step);
	const int32 H = PersonalUISizes::Px(ESize::ControlHeight, Step);
	// Stone: the text from the left (2 css px frame, space-3); green: centered, 32 css px kept clear on each side for the arrow.
	const int32 Left = PersonalUISizes::CssPx(bGreen ? 32.f : 10.f, Step);
	const int32 Right = PersonalUISizes::CssPx(bGreen ? 32.f : 30.f, Step);
	const int32 Shift = PersonalUISizes::CssPx(1.f, Step);
	// The capitals centered inside the 2 css px frame as the bake draws it.
	const PersonalUIFrame::FSpan Inside = InsidePx(bGreen, Step);
	const int32 Top = PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), PersonalUIControlsData::FaceTextStyle(bGreen), Step);
	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(Units(W))
		.HeightOverride(Units(H))
		.HAlign(bGreen ? HAlign_Center : HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(Units(Left), Units(Top), Units(Right), 0.f)
		[
			SAssignNew(Text, STextBlock)
			.Text_Lambda([Weak = Owner] { const TSharedPtr<SPersonalUISelect> S = Weak.Pin(); return FText::FromString(S ? S->GetSelectedText() : FString()); })
			.TextStyle(&PersonalUIControlsData::FaceTextStyle(bGreen))
			.ColorAndOpacity_Lambda([this] { return FSlateColor(CanAct() ? PersonalUIText::Ink() : PersonalUIText::InkDisabled()); })
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.RenderTransform_Lambda([this, Shift]
			{
				// The text moves down while held.
				return FSlateRenderTransform(FVector2f(0.f, GetLook() == EPersonalUIPressLook::Held ? Units(Shift) : 0.f));
			})
		]
	];
}

PersonalUIFrame::FSpan SPersonalUISelectFace::InsidePx(bool bGreen, int32 Step)
{
	return PersonalUIFrame::FramedInside(PieceName(bGreen, false, EPersonalUIPressLook::Ready), Step, PersonalUISizes::Px(ESize::ControlHeight, Step), 32.f, 2.f);
}

PersonalUIFrame::FSpan SPersonalUISelectRow::InsidePx(bool bGreen, int32 ListRow, int32 ListRows, int32 Step)
{
	const int32 H = PersonalUISizes::Px(ESize::MenuRowHeight, Step);
	return bGreen ? PersonalUIFrame::DrawnExtent(PieceName(true, false, EPersonalUIPressLook::Ready), Step, H)
		: PersonalUIFrame::StoneRowInside(TEXT("drop_list"), Step, PersonalUISizes::CssPx(2.f, Step), H, FMath::Max(1, ListRows), ListRow);
}

FName SPersonalUISelectFace::PieceName(bool bGreen, bool bOpen, EPersonalUIPressLook Look)
{
	const TCHAR* Prefix = bGreen ? TEXT("drop_green_") : TEXT("drop_");
	const TCHAR* Name = bOpen ? TEXT("open") : Look == EPersonalUIPressLook::Held ? TEXT("held") : Look == EPersonalUIPressLook::Hover ? TEXT("hover") : TEXT("ready");
	return PersonalUIPieceNames::Join(Prefix, Name);
}

bool SPersonalUISelectFace::CanActNow() const
{
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	return Select && Select->IsEnabled();
}

bool SPersonalUISelectRow::CanActNow() const
{
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	return Select && Select->IsEnabled();
}

FName SPersonalUISelectFace::GetPieceName() const
{
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	return PieceName(Select && Select->IsGreen(), Select && Select->IsOpen(), GetLook());
}

int32 SPersonalUISelectFace::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// Package check (2026-12-12): the arrow is in the art's stretched middle: the picture with the arrow's rows kept as they are.
	const FPersonalUIStyle::FDrawn D = FPersonalUIStyle::Get().DrawnWhole(GetPieceName(), Size.Y);
	const float Pad = float(D.Pad);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId, PersonalUIPaint::Px(AllottedGeometry, -Pad, -Pad, Size.X + 2.f * Pad, Size.Y + 2.f * Pad), D.Brush);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

void SPersonalUISelectRow::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	Index = InArgs._Index;
	OnAct = FSimpleDelegate::CreateLambda([Weak = Owner, I = Index]
	{
		if (const TSharedPtr<SPersonalUISelect> Select = Weak.Pin())
		{
			Select->Pick(I);
		}
	});
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	const bool bGreen = Select && Select->IsGreen();
	const int32 Step = PersonalUIScale::Step();
	const int32 H = PersonalUISizes::Px(ESize::MenuRowHeight, Step);
	bLine = !bGreen && InArgs._ListRow > 0;
	// The capitals centered on the row as drawn: stone rows below their black line (rows after the first) and inside the
	// list's frame lines (the first and last rows); green rows on the row their piece covers. Held moves them down 1 css px.
	const PersonalUIFrame::FSpan Inside = InsidePx(bGreen, InArgs._ListRow, InArgs._ListRows, Step);
	const int32 Top = PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), PersonalUIControlsData::RowTextStyle(bGreen), Step);
	const int32 Shift = PersonalUISizes::CssPx(1.f, Step);
	const FString Label = Select && Select->GetOptions().IsValidIndex(Index) ? Select->GetOptions()[Index] : FString();
	ChildSlot
	[
		SNew(SBox)
		.HeightOverride(Units(H))
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(Units(PersonalUISizes::Px(ESize::Space3, Step)), Units(Top), Units(PersonalUISizes::Px(ESize::Space3, Step)), 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Label))
			.TextStyle(&PersonalUIControlsData::RowTextStyle(bGreen))
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.ColorAndOpacity_Lambda([this, bGreen]
			{
				// Stone rows light their text gold when chosen, under the cursor or held.
				const bool bGold = !bGreen && (IsSelectedRow() || GetLook() != EPersonalUIPressLook::Ready);
				return FSlateColor(bGold ? PersonalUIText::Gold100() : PersonalUIText::Ink());
			})
			.RenderTransform_Lambda([this, Shift]
			{
				return FSlateRenderTransform(FVector2f(0.f, GetLook() == EPersonalUIPressLook::Held ? Units(Shift) : 0.f));
			})
		]
	];
}

bool SPersonalUISelectRow::IsSelectedRow() const
{
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	return Select && Select->GetSelected() == Index;
}

FName SPersonalUISelectRow::PieceName(bool bGreen, bool bSelected, EPersonalUIPressLook Look)
{
	const TCHAR* Prefix = bGreen ? TEXT("drop_green_row_") : TEXT("drop_row_");
	const TCHAR* Name = Look == EPersonalUIPressLook::Held ? TEXT("held") : bSelected ? TEXT("selected") : Look == EPersonalUIPressLook::Hover ? TEXT("hover") : TEXT("ready");
	return PersonalUIPieceNames::Join(Prefix, Name);
}

FName SPersonalUISelectRow::GetPieceName() const
{
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	return PieceName(Select && Select->IsGreen(), IsSelectedRow(), GetLook());
}

int32 SPersonalUISelectRow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// The palette's border-top: the row piece (baked alone, as a first row) below a 1 css px black line.
	const int32 Line = bLine ? PersonalUIFrame::RowLinePx(PersonalUIScale::Step()) : 0;
	if (Line > 0)
	{
		PersonalUIControlsData::PaintLine(OutDrawElements, LayerId, AllottedGeometry, 0, 0, Size.X, Line, FLinearColor::Black);
	}
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), 0, Line, Size.X, Size.Y - Line);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

void SPersonalUISelectList::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	const bool bGreen = Select && Select->IsGreen();
	const int32 Step = PersonalUIScale::Step();
	// The frame (2 css px); green rows sit 2 css px in, 2 css px apart.
	const float Border = Units(PersonalUISizes::CssPx(bGreen ? 4.f : 2.f, Step));
	if (Select && Select->GetOptions().Num() > Select->GetMaxRows())
	{
		// Open with the chosen row in view.
		FirstRow = FMath::Clamp(Select->GetSelected(), 0, Select->GetOptions().Num() - Select->GetMaxRows());
	}
	ChildSlot
	[
		SNew(SBox)
		.Padding(Border)
		[
			SAssignNew(Box, SVerticalBox)
		]
	];
	BuildRows();
	if (Scrolls())
	{
		PersonalUIWheel::MarkUsesWheel(SharedThis(this));
	}
}

bool SPersonalUISelectList::Scrolls() const
{
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	return Select && Select->GetOptions().Num() > Select->GetMaxRows();
}

void SPersonalUISelectList::BuildRows()
{
	Box->ClearChildren();
	Rows.Reset();
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	if (!Select)
	{
		return;
	}
	const int32 Shown = FMath::Min(Select->GetOptions().Num(), Select->GetMaxRows());
	const float Gap = Select->IsGreen() ? Units(PersonalUISizes::CssPx(2.f, PersonalUIScale::Step())) : 0.f;
	for (int32 I = 0; I < Shown; ++I)
	{
		TSharedPtr<SPersonalUISelectRow> Row;
		Box->AddSlot().AutoHeight().Padding(0.f, I ? Gap : 0.f, 0.f, 0.f)
		[
			SAssignNew(Row, SPersonalUISelectRow).Owner(Owner).Index(FirstRow + I).ListRow(I).ListRows(Shown)
		];
		Rows.Add(Row);
	}
}

bool SPersonalUISelectList::ScrollRows(int32 Delta)
{
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	if (!Select || !Scrolls())
	{
		return false;
	}
	const int32 Next = FMath::Clamp(FirstRow + Delta, 0, Select->GetOptions().Num() - Select->GetMaxRows());
	if (Next == FirstRow)
	{
		return false;
	}
	FirstRow = Next;
	BuildRows();
	return true;
}

FReply SPersonalUISelectList::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!Scrolls())
	{
		return FReply::Unhandled();
	}
	ScrollRows(MouseEvent.GetWheelDelta() > 0.f ? -1 : 1);
	return FReply::Handled();
}

int32 SPersonalUISelectList::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const TSharedPtr<SPersonalUISelect> Select = Owner.Pin();
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, Select && Select->IsGreen() ? TEXT("drop_green_list") : TEXT("drop_list"), 0, 0, Size.X, Size.Y);
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

SPersonalUISelect::SPersonalUISelect()
	: Children(this)
{
}

SPersonalUISelect::~SPersonalUISelect()
{
	if (EscapeId != INDEX_NONE)
	{
		FPersonalNewInterface::Unregister(EscapeId);
	}
}

void SPersonalUISelect::Construct(const FArguments& InArgs)
{
	bGreen = InArgs._bGreen;
	Options = InArgs._Options;
	Selected = InArgs._Selected;
	MaxRows = FMath::Max(1, InArgs._MaxRows);
	OnSelectionChanged = InArgs._OnSelectionChanged;
	WidthPx = PersonalUISizes::CssPx(float(InArgs._WidthCss), PersonalUIScale::Step());
	SetVisibility(InArgs._Visibility);
	Face = SNew(SPersonalUISelectFace).Owner(SharedThis(this)).ForceLook(InArgs._ForceLook);
	Children.Add(Face.ToSharedRef());
}

FVector2D SPersonalUISelect::ListSizeUnits() const
{
	const int32 Step = PersonalUIScale::Step();
	const int32 Shown = FMath::Min(Options.Num(), MaxRows);
	const int32 Row = PersonalUISizes::Px(ESize::MenuRowHeight, Step);
	const int32 Border = PersonalUISizes::CssPx(2.f, Step);
	const int32 Inner = bGreen ? 2 * PersonalUISizes::CssPx(2.f, Step) + FMath::Max(0, Shown - 1) * PersonalUISizes::CssPx(2.f, Step) : 0;
	return FVector2D(Units(WidthPx), Units(2 * Border + Inner + Shown * Row));
}

void SPersonalUISelect::Open()
{
	if (IsOpen() || !IsEnabled() || Options.Num() == 0)
	{
		return;
	}
	List = SNew(SPersonalUISelectList).Owner(SharedThis(this));
	Children.Add(List.ToSharedRef());
	// Below the face until the first tick places it on screen.
	LocalListPos = FVector2D(0.0, Units(PersonalUISizes::Px(ESize::ControlHeight, PersonalUIScale::Step()) + PersonalUISizes::CssPx(3.f, PersonalUIScale::Step())));
	ListAbsolute = FSlateRect();
	PersonalUIControlsData::OpenSelects.Add(SharedThis(this));
	PersonalUIControlsData::EnsureInput();
	// Escape closes the list before the window it is in.
	FPersonalNewInterface::FEscapeWindow Escape;
	Escape.Group = FPersonalNewInterface::EEscapeGroup::SmallPopup;
	Escape.IsOpen = [Weak = TWeakPtr<SPersonalUISelect>(SharedThis(this))] { const TSharedPtr<SPersonalUISelect> S = Weak.Pin(); return S && S->IsOpen(); };
	Escape.Close = [Weak = TWeakPtr<SPersonalUISelect>(SharedThis(this))] { if (const TSharedPtr<SPersonalUISelect> S = Weak.Pin()) S->Close(); };
	Escape.ZOrder = [] { return 2000; };
	EscapeId = FPersonalNewInterface::RegisterEscapeWindow(MoveTemp(Escape));
	Invalidate(EInvalidateWidgetReason::ChildOrder);
}

void SPersonalUISelect::Close()
{
	if (!List)
	{
		return;
	}
	Children.Remove(List.ToSharedRef());
	List.Reset();
	ListWindow.Reset();
	PersonalUIControlsData::OpenSelects.RemoveAll([this](const TWeakPtr<SPersonalUISelect>& W) { return !W.IsValid() || W.Pin().Get() == this; });
	if (EscapeId != INDEX_NONE)
	{
		FPersonalNewInterface::Unregister(EscapeId);
		EscapeId = INDEX_NONE;
	}
	Invalidate(EInvalidateWidgetReason::ChildOrder);
}

void SPersonalUISelect::SetChoices(const TArray<FString>& InOptions, int32 InSelected, int32 WidthCss)
{
	if (IsOpen())
	{
		Close();
	}
	Options = InOptions;
	Selected = FMath::Clamp(InSelected, 0, FMath::Max(0, Options.Num() - 1));
	const int32 NewWidth = WidthCss > 0 ? PersonalUISizes::CssPx(float(WidthCss), PersonalUIScale::Step()) : WidthPx;
	if (NewWidth != WidthPx)
	{
		WidthPx = NewWidth;
		Children.Empty();
		Face = SNew(SPersonalUISelectFace).Owner(SharedThis(this));
		Children.Add(Face.ToSharedRef());
	}
	Invalidate(EInvalidateWidgetReason::Layout);
}

void SPersonalUISelect::Pick(int32 Index)
{
	if (!Options.IsValidIndex(Index))
	{
		return;
	}
	const bool bChanged = Index != Selected;
	Selected = Index;
	Close();
	if (bChanged)
	{
		OnSelectionChanged.ExecuteIfBound(Index);
	}
}

FReply SPersonalUISelect::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (IsOpen() && InKeyEvent.GetKey() == EKeys::Escape)
	{
		Close();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

FVector2D SPersonalUISelect::PlaceList(const FSlateRect& FaceRect, FVector2D ListSize, float Gap, const FSlateRect& Bounds)
{
	FVector2D Pos(FaceRect.Left, FaceRect.Bottom + Gap);
	if (Pos.Y + ListSize.Y > Bounds.Bottom && FaceRect.Top - Gap - ListSize.Y >= Bounds.Top)
	{
		Pos.Y = FaceRect.Top - Gap - ListSize.Y;
	}
	Pos.Y = FMath::Max(Bounds.Top, FMath::Min(Pos.Y, Bounds.Bottom - ListSize.Y));
	Pos.X = FMath::Max(Bounds.Left, FMath::Min(Pos.X, Bounds.Right - ListSize.X));
	return Pos;
}

bool SPersonalUISelect::IsOverSelf(FVector2D Absolute) const
{
	return FaceAbsolute.ContainsPoint(Absolute) || (IsOpen() && ListAbsolute.ContainsPoint(Absolute));
}

void SPersonalUISelect::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPanel::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (!IsOpen() || !FSlateApplication::IsInitialized())
	{
		return;
	}
	// Desktop space here (as SMenuAnchor): the window's client area is the screen the list must stay on.
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	const FVector2D Size = ListSizeUnits() * Scale;
	const FVector2D Origin = FVector2D(AllottedGeometry.GetAbsolutePosition());
	const FSlateRect FaceRect(Origin, Origin + Face->GetDesiredSize() * Scale);
	FSlateRect Bounds(-1e7f, -1e7f, 1e7f, 1e7f);
	if (!ListWindow.IsValid())
	{
		ListWindow = FSlateApplication::Get().FindWidgetWindow(AsShared());
	}
	if (const TSharedPtr<SWindow> Window = ListWindow.Pin(); Window && !Window->IsVirtualWindow())
	{
		Bounds = Window->GetClientRectInScreen();
	}
	const FVector2D Pos = PlaceList(FaceRect, Size, float(PersonalUISizes::CssPx(3.f, PersonalUIScale::Step())), Bounds);
	// Whole pixels from the face.
	const FVector2D Offset(FMath::RoundToDouble(Pos.X - Origin.X), FMath::RoundToDouble(Pos.Y - Origin.Y));
	LocalListPos = Offset / Scale;
}

void SPersonalUISelect::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	if (ArrangedChildren.Accepts(Face->GetVisibility()))
	{
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Face.ToSharedRef(), FVector2D::ZeroVector, Face->GetDesiredSize()));
	}
	if (List && ArrangedChildren.Accepts(List->GetVisibility()))
	{
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(List.ToSharedRef(), LocalListPos, ListSizeUnits()));
	}
}

FVector2D SPersonalUISelect::ComputeDesiredSize(float) const
{
	return Face->GetDesiredSize();
}

int32 SPersonalUISelect::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	FArrangedChildren Arranged(EVisibility::Visible);
	ArrangeChildren(AllottedGeometry, Arranged);
	int32 Max = LayerId;
	for (int32 I = 0; I < Arranged.Num(); ++I)
	{
		const FArrangedWidget& Child = Arranged[I];
		// Kept in desktop space, as the presses they are compared with (painting is in the window's space).
		if (Child.Widget == Face)
		{
			FaceAbsolute = PersonalUIDesktopSpace::Rect(Args, Child.Geometry);
			Max = FMath::Max(Max, Child.Widget->Paint(Args.WithNewParent(this), Child.Geometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
		}
		else
		{
			ListAbsolute = PersonalUIDesktopSpace::Rect(Args, Child.Geometry);
			if (PersonalUIControlsData::bListInPlace)
			{
				Max = FMath::Max(Max, Child.Widget->Paint(Args.WithNewParent(this), Child.Geometry, FSlateRect(-1e7f, -1e7f, 1e7f, 1e7f), OutDrawElements, Max + 100, InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
			}
			else
			{
				// Over everything else in the window, as a menu.
				OutDrawElements.QueueDeferredPainting(FSlateWindowElementList::FDeferredPaint(Child.Widget, Args, Child.Geometry, InWidgetStyle, ShouldBeEnabled(bParentEnabled)));
			}
		}
	}
	return Max;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Text input

SPersonalUITextInput::~SPersonalUITextInput()
{
	PersonalUIControlsData::Inputs.RemoveAll([](const TWeakPtr<SPersonalUITextInput>& W) { return !W.IsValid(); });
}

void SPersonalUITextInput::Construct(const FArguments& InArgs)
{
	bBare = InArgs._bAreaBare && InArgs._Kind == EPersonalUIInputKind::Area;
	Kind = InArgs._Kind;
	MaxLength = InArgs._MaxLength;
	bReadOnly = InArgs._bReadOnly;
	OnChanged = InArgs._OnTextChanged;
	const int32 Step = PersonalUIScale::Step();
	FPersonalUIStyle& Style = FPersonalUIStyle::Get();
	SizePx.X = PersonalUISizes::CssPx(float(InArgs._WidthCss), Step);
	SizePx.Y = Kind == EPersonalUIInputKind::Single ? PersonalUISizes::Px(ESize::ControlHeight, Step)
		: Kind == EPersonalUIInputKind::Low ? PersonalUISizes::Px(ESize::InputLowHeight, Step) : PersonalUISizes::CssPx(float(InArgs._HeightCss), Step);
	if (Kind == EPersonalUIInputKind::Single && InArgs._FieldHeightCss > 0)
	{
		SizePx.Y = PersonalUISizes::CssPx(float(InArgs._FieldHeightCss), Step);
		FieldHeightCss = float(InArgs._FieldHeightCss);
	}
	// SEditableText keeps pointers into its style (the caret brush): one style that lives on.
	static FEditableTextStyle Text;
	Text.SetFont(Style.Font(EText::Body));
	Text.SetColorAndOpacity(FSlateColor(PersonalUIText::Ink()));
	Text.SetCaretImage(*PersonalUIControlsData::CaretBrush());
	Text.SetBackgroundImageSelected(*PersonalUIControlsData::SelectionBrush());
	Text.SetBackgroundImageComposing(*PersonalUIControlsData::SelectionBrush());
	FTextBlockStyle Block = Style.TextStyle(EText::Body);
	Block.SetSelectedBackgroundColor(FSlateColor(PersonalUIText::Focus().CopyWithNewOpacity(0.35f)));
	// The frame is 2 css px; the text starts space-3 inside it (a text area: 8 css px in from the frame, 5 from its top).
	const int32 Left = PersonalUISizes::CssPx(10.f, Step);
	const float Natural = float(Style.NaturalHeightPx(EText::Body, Step));
	const int32 Line = PersonalUISizes::LineHeightPx(EText::Body, Step);
	TSharedRef<SWidget> Editable = SNullWidget::NullWidget;
	if (Kind == EPersonalUIInputKind::Area)
	{
		FSlateFontInfo AreaFont = Style.Font(EText::Body);
		float LinePercent = Style.LineHeightPercentage(EText::Body, Step);
		FMargin Padding(Units(Left), Units(AreaFirstLineTopPx(Step)), Units(Left), Units(PersonalUISizes::CssPx(7.f, Step)));
		if (InArgs._AreaFontCss > 0.f || InArgs._AreaPaddingCss.IsSet())
		{
			// Stage E3: another font and padding (the Journal's notes, a book's page): the first line's glyphs where CSS puts them.
			PersonalUIFonts::FSpec Spec = PersonalUIFonts::Body();
			if (InArgs._AreaFontCss > 0.f)
			{
				Spec.Css = InArgs._AreaFontCss;
				Spec.LineCss = InArgs._AreaLineCss > 0.f ? InArgs._AreaLineCss : Spec.LineCss;
			}
			AreaFont = PersonalUIFonts::Font(Spec);
			const int32 LinePx = PersonalUIFonts::LineHeightPx(Spec, Step);
			int32 AreaNatural = 0;
			if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
			{
				AreaNatural = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->GetMaxCharacterHeight(AreaFont, Step / 100.f);
			}
			LinePercent = AreaNatural > 0 ? float(LinePx) / float(AreaNatural) : 1.f;
			const FMargin PadCss = InArgs._AreaPaddingCss.Get(FMargin(8.f, 6.f, 8.f, 5.f));
			const FIntPoint Origin = AreaTextOriginPx(Spec.Css, Spec.LineCss, PadCss, Step);
			Padding = FMargin(Units(Origin.X), Units(Origin.Y), Units(PersonalUISizes::CssPx(2.f + PadCss.Right, Step)), Units(PersonalUISizes::CssPx(2.f + PadCss.Bottom, Step)));
		}
		SAssignNew(Area, SMultiLineEditableText)
			.Text(InArgs._Text)
			.HintText(InArgs._HintText)
			.TextStyle(&Block)
			.Font(AreaFont)
			.AutoWrapText(true)
			.LineHeightPercentage(LinePercent)
			.ApplyLineHeightToBottomLine(true)
			.ClearKeyboardFocusOnCommit(false)
			.IsReadOnly(bReadOnly)
			.OnIsTypedCharValid(this, &SPersonalUITextInput::IsTypedCharOk)
			.OnTextChanged(this, &SPersonalUITextInput::HandleChanged)
			.OnTextCommitted(InArgs._OnTextCommitted)
			.OnKeyDownHandler(this, &SPersonalUITextInput::HandleKeyDown);
		if (InArgs._bAreaScroll)
		{
			// The text at its own height in a bare scroll box inside the 2 css px frame; the padding moves in with it.
			const int32 FramePx = PersonalUISizes::CssPx(2.f, Step);
			const float F = Units(FramePx);
			const FMargin In(FMath::Max(0.f, Padding.Left - F), FMath::Max(0.f, Padding.Top - F), FMath::Max(0.f, Padding.Right - F), FMath::Max(0.f, Padding.Bottom - F));
			SAssignNew(AreaScroll, SPersonalUIScrollBox)
				.WidthCss(FMath::RoundToInt((SizePx.X - 2 * FramePx) * 100.f / float(Step)))
				.HeightCss(FMath::RoundToInt((SizePx.Y - 2 * FramePx) * 100.f / float(Step)))
				.StepCss(FMath::RoundToInt(Line * 100.f / float(Step)))
				.bBare(true)
				.bChain(InArgs._bAreaScrollChain)
				.bAlwaysBar(InArgs._bAreaBarAlways)
				[
					SNew(SBox).Padding(In)[Area.ToSharedRef()]
				];
			AreaScroll->SetViewHeightPx(SizePx.Y - 2 * FramePx);
			Editable = SNew(SBox).Padding(F)[AreaScroll.ToSharedRef()];
		}
		else
		{
			Editable = SNew(SBox).Padding(Padding)[Area.ToSharedRef()];
		}
	}
	else
	{
		SAssignNew(Single, SEditableText)
			.Text(InArgs._Text)
			.HintText(InArgs._HintText)
			.Style(&Text)
			.Justification(InArgs._Justification)
			.ClearKeyboardFocusOnCommit(false)
			.IsReadOnly(bReadOnly)
			.OnIsTypedCharValid(this, &SPersonalUITextInput::IsTypedCharOk)
			.OnTextChanged(this, &SPersonalUITextInput::HandleChanged)
			.OnTextCommitted_Lambda([this, Commit = InArgs._OnTextCommitted](const FText& Value, ETextCommit::Type Type)
			{
				Commit.ExecuteIfBound(Value, Type);
				if (Type == ETextCommit::OnEnter)
				{
					EndEditing();
				}
			})
			.OnKeyDownHandler(this, &SPersonalUITextInput::HandleKeyDown);
		// The capitals centered inside the 2 css px frame; the caret and the selection follow the text.
		const int32 Top = FieldHeightCss > 0.f ? FieldTextTopPx(SizePx.Y, FieldHeightCss, Step) : TextTopPx(Kind, SizePx.Y, Step);
		Editable = SNew(SBox).Padding(Units(Left), Units(Top), Units(Left), 0.f).VAlign(VAlign_Top)
			[
				SNew(SBox).HeightOverride(Natural > 0.f ? Units(int32(Natural)) : Units(Line))[Single.ToSharedRef()]
			];
	}
	ChildSlot
	[
		SNew(SBox)
		.WidthOverride(Units(SizePx.X))
		.HeightOverride(Units(SizePx.Y))
		[
			Editable
		]
	];
	PersonalUIControlsData::Inputs.Add(SharedThis(this));
	PersonalUIControlsData::EnsureInput();
}

int32 SPersonalUITextInput::TextTopPx(EPersonalUIInputKind InKind, int32 HeightPx, int32 Step)
{
	if (InKind == EPersonalUIInputKind::Area)
	{
		return AreaFirstLineTopPx(Step);
	}
	const PersonalUIFrame::FSpan Inside = InsidePx(InKind, HeightPx, Step);
	return PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), FPersonalUIStyle::Get().Font(EText::Body), Step);
}

PersonalUIFrame::FSpan SPersonalUITextInput::InsidePx(EPersonalUIInputKind InKind, int32 HeightPx, int32 Step)
{
	if (InKind == EPersonalUIInputKind::Area)
	{
		// The first line's capitals in a band of their height with 6 css px above and below, inside the 2 css px frame as the bake
		// draws it (the palette's text area: its capitals start 8 css px down). The frame's top is drawn 1:1, so the area's
		// height does not matter here.
		const float Frame = PersonalUIFrame::FramedInside(TEXT("input"), Step, FMath::Max(HeightPx, PersonalUISizes::CssPx(64.f, Step)), 64.f, 2.f).Top;
		const float Top = Frame + 6.f * Step / 100.f;
		return PersonalUIFrame::FSpan{Top, Top + PersonalUITextCenter::CapHeightPx(FPersonalUIStyle::Get().Font(EText::Body), Step)};
	}
	// Inside the 2 css px frame as the bake draws it.
	const bool bLowKind = InKind == EPersonalUIInputKind::Low;
	return PersonalUIFrame::FramedInside(bLowKind ? TEXT("input_low") : TEXT("input"), Step, HeightPx, bLowKind ? 24.f : 32.f, 2.f);
}

PersonalUIFrame::FSpan SPersonalUITextInput::FieldInsidePx(int32 HeightPx, float HeightCss, int32 Step)
{
	// Stage E2: the input piece drawn to another height; inside its 2 css px frame as drawn.
	return PersonalUIFrame::FramedInside(TEXT("input"), Step, HeightPx, HeightCss, 2.f);
}

int32 SPersonalUITextInput::FieldTextTopPx(int32 HeightPx, float HeightCss, int32 Step)
{
	const PersonalUIFrame::FSpan Inside = FieldInsidePx(HeightPx, HeightCss, Step);
	return PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), FPersonalUIStyle::Get().Font(EText::Body), Step);
}

int32 SPersonalUITextInput::AreaFirstLineTopPx(int32 Step)
{
	// Slate puts a line's extra height under its glyphs, so the first baseline is the text's top plus the ascent.
	const PersonalUIFrame::FSpan Inside = InsidePx(EPersonalUIInputKind::Area, 0, Step);
	return PersonalUITextCenter::TextTopPx(Inside.Top, Inside.Height(), FPersonalUIStyle::Get().Font(EText::Body), Step);
}

FText SPersonalUITextInput::GetText() const
{
	return Single ? Single->GetText() : Area ? Area->GetText() : FText::GetEmpty();
}

void SPersonalUITextInput::SetText(const FText& InText)
{
	if (Single)
	{
		Single->SetText(InText);
	}
	if (Area)
	{
		Area->SetText(InText);
	}
}

TSharedPtr<SWidget> SPersonalUITextInput::GetEditable() const
{
	if (Single)
	{
		return Single;
	}
	return Area;
}

bool SPersonalUITextInput::IsEditing() const
{
	const TSharedPtr<SWidget> Editable = GetEditable();
	return Editable && Editable->HasKeyboardFocus();
}

void SPersonalUITextInput::BeginEditing()
{
	if (FSlateApplication::IsInitialized() && GetEditable())
	{
		FSlateApplication::Get().SetKeyboardFocus(GetEditable(), EFocusCause::SetDirectly);
	}
}

void SPersonalUITextInput::EndEditing()
{
	if (!FSlateApplication::IsInitialized() || !IsEditing())
	{
		return;
	}
	// As the client's own text entries do: the keyboard goes back to the game's viewport.
	FSlateApplication& Slate = FSlateApplication::Get();
	Slate.ClearKeyboardFocus(EFocusCause::Cleared);
	Slate.SetAllUserFocusToGameViewport();
}

FString SPersonalUITextInput::CutToLength(const FString& Text, int32 Max)
{
	if (Max <= 0)
	{
		return Text;
	}
	FString Out;
	int32 Count = 0;
	for (int32 I = 0; I < Text.Len(); ++I)
	{
		const TCHAR C = Text[I];
		if (C != TEXT('\r'))
		{
			if (Count >= Max)
			{
				break;
			}
			++Count;
		}
		Out.AppendChar(C);
	}
	if (Out.EndsWith(TEXT("\r")))
	{
		Out.LeftChopInline(1);
	}
	return Out;
}

FIntPoint SPersonalUITextInput::AreaTextOriginPx(float FontCss, float LineCss, const FMargin& PaddingCss, int32 Step)
{
	PersonalUIFonts::FSpec Spec = PersonalUIFonts::Body();
	Spec.Css = FontCss;
	Spec.LineCss = LineCss;
	const int32 LinePx = PersonalUIFonts::LineHeightPx(Spec, Step);
	// CSS: the first line's line box inside the 2 css px frame and the padding, its glyphs half-leaded in it. Slate (5.8) puts a
	// line's extra height (the line less the font's own height) above its glyphs, so the text starts that much higher (measured
	// against the cards: 4 px at 15/20, 7 px at 16/26, at 100%).
	int32 Extra = 0;
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		const int32 Natural = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->GetMaxCharacterHeight(PersonalUIFonts::Font(Spec), Step / 100.f);
		Extra = Natural > 0 ? FMath::Max(0, LinePx - Natural) : 0;
	}
	const int32 Top = PersonalUISizes::CssPx(2.f + PaddingCss.Top, Step) + PersonalUIFonts::LineTopPx(LinePx, Spec, Step) - Extra;
	return FIntPoint(PersonalUISizes::CssPx(2.f + PaddingCss.Left, Step), FMath::Max(0, Top));
}

bool SPersonalUITextInput::IsTypedCharOk(const TCHAR Char) const
{
	const int32 Max = MaxLength.Get(0);
	if (Max <= 0 || Char == TEXT('\r') || Char == TEXT('\b') || Char == 127)
	{
		return true;
	}
	const bool bSelected = Single ? Single->AnyTextSelected() : Area ? Area->AnyTextSelected() : false;
	int32 Count = 0;
	for (const TCHAR C : GetText().ToString())
	{
		Count += C == TEXT('\r') ? 0 : 1;
	}
	return bSelected || Count < Max;
}

void SPersonalUITextInput::HandleChanged(const FText& Text)
{
	if (bCutting)
	{
		return;
	}
	const int32 Max = MaxLength.Get(0);
	const FString Now = Text.ToString();
	const FString Cut = CutToLength(Now, Max);
	if (Cut.Len() != Now.Len())
	{
		// A paste past the limit: the text is cut there, as typing stops there.
		TGuardValue<bool> Guard(bCutting, true);
		SetText(FText::FromString(Cut));
		if (Area)
		{
			Area->GoTo(ETextLocation::EndOfDocument);
		}
		else if (Single)
		{
			Single->GoTo(ETextLocation::EndOfDocument);
		}
		OnChanged.ExecuteIfBound(FText::FromString(Cut));
		return;
	}
	if (AreaScroll && Area && IsEditing())
	{
		// Typing at the text's end keeps the end in view (the box's own scrollbar): to the end now and, once the new line is measured, at
		// the next tick's clamp.
		const FString All = Text.ToString();
		TArray<FString> Lines;
		All.ParseIntoArrayLines(Lines, false);
		const FTextLocation Cursor = Area->GetCursorLocation();
		if (Lines.Num() == 0 || (Cursor.GetLineIndex() >= Lines.Num() - 1 && Cursor.GetOffset() >= Lines.Last().Len()))
		{
			AreaScroll->SetOffsetPx(float(MAX_int32 / 4));
		}
	}
	OnChanged.ExecuteIfBound(Text);
}

FReply SPersonalUITextInput::HandleKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	if (KeyEvent.GetKey() == EKeys::Escape)
	{
		EndEditing();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

int32 SPersonalUITextInput::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	if (!bBare)
	{
		PersonalUIControlsData::PaintBox(OutDrawElements, LayerId, AllottedGeometry, Kind == EPersonalUIInputKind::Low ? TEXT("input_low") : TEXT("input"), 0, 0, Size.X, Size.Y);
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// Slider

void SPersonalUISlider::Construct(const FArguments& InArgs)
{
	MinValue = InArgs._MinValue;
	MaxValue = FMath::Max(InArgs._MaxValue, InArgs._MinValue);
	StepSize = FMath::Max(0.f, InArgs._StepSize);
	ForceLook = InArgs._ForceLook;
	OnValueChanged = InArgs._OnValueChanged;
	OnValueCommitted = InArgs._OnValueCommitted;
	bKeys = InArgs._Keys;
	const int32 Step = PersonalUIScale::Step();
	SizePx = FIntPoint(PersonalUISizes::CssPx(float(InArgs._WidthCss), Step), PersonalUISizes::CssPx(22.f, Step));
	// The handle as the browser lays it out: 14 css px with a 1 css px border on each side, so it travels W - 16 css px.
	HandlePx = PersonalUISizes::Px(ESize::SliderHandle, Step) + 2 * PersonalUISizes::CssPx(1.f, Step);
	Value = MinValue;
	SetValue(InArgs._Value);
	ChildSlot[SNew(SBox).WidthOverride(Units(SizePx.X)).HeightOverride(Units(SizePx.Y))];
	if (bKeys)
	{
		// A press anywhere else takes the arrow keys from it, also on a piece that takes no focus itself.
		PersonalUIControls::AddPressListener(SharedThis(this), [Weak = TWeakPtr<SPersonalUISlider>(SharedThis(this))](FVector2D Absolute)
		{
			const TSharedPtr<SPersonalUISlider> S = Weak.Pin();
			if (S && S->HasAnyUserFocus() && !S->GetTickSpaceGeometry().IsUnderLocation(Absolute))
			{
				FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::Cleared);
				FSlateApplication::Get().SetAllUserFocusToGameViewport();
			}
		});
	}
}

void SPersonalUISlider::SetValue(float InValue)
{
	float V = FMath::Clamp(InValue, MinValue, MaxValue);
	if (StepSize > 0.f)
	{
		V = FMath::Clamp(MinValue + FMath::RoundToFloat((V - MinValue) / StepSize) * StepSize, MinValue, MaxValue);
	}
	Value = V;
}

EPersonalUIPressLook SPersonalUISlider::GetSliderLook() const
{
	if (ForceLook.IsSet())
	{
		return ForceLook.GetValue();
	}
	if (!CanAct())
	{
		return EPersonalUIPressLook::Ready;
	}
	return GetPress().IsHeld() ? EPersonalUIPressLook::Held : GetPress().IsOver() ? EPersonalUIPressLook::Hover : EPersonalUIPressLook::Ready;
}

FName SPersonalUISlider::HandleName(EPersonalUIPressLook Look)
{
	return Look == EPersonalUIPressLook::Held ? TEXT("slider_handle_held") : Look == EPersonalUIPressLook::Hover ? TEXT("slider_handle_hover") : TEXT("slider_handle_ready");
}

int32 SPersonalUISlider::HandleLeftPx(float InValue) const
{
	const float Range = MaxValue - MinValue;
	const float Fraction = Range > 0.f ? (FMath::Clamp(InValue, MinValue, MaxValue) - MinValue) / Range : 0.f;
	return FMath::RoundToInt((SizePx.X - HandlePx) * Fraction);
}

void SPersonalUISlider::DragTo(const FGeometry& MyGeometry, FVector2D Absolute)
{
	const float Scale = MyGeometry.Scale > KINDA_SMALL_NUMBER ? MyGeometry.Scale : 1.f;
	const float X = float(MyGeometry.AbsoluteToLocal(Absolute).X) * Scale;
	const float Travel = float(SizePx.X - HandlePx);
	const float Fraction = Travel > 0.f ? FMath::Clamp((X - GrabPx - HandlePx / 2.f) / Travel, 0.f, 1.f) : 0.f;
	const float Before = Value;
	SetValue(MinValue + Fraction * (MaxValue - MinValue));
	if (Value != Before)
	{
		OnValueChanged.ExecuteIfBound(Value);
	}
}

FReply SPersonalUISlider::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	FReply Reply = SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
	if (bKeys && GetPress().IsHeld())
	{
		// The arrow keys move it from now on, until the focus goes elsewhere.
		Reply.SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	}
	if (GetPress().IsHeld())
	{
		// Taken by the handle: it keeps where it was taken; on the track the handle's middle jumps to the cursor.
		const float Scale = MyGeometry.Scale > KINDA_SMALL_NUMBER ? MyGeometry.Scale : 1.f;
		const float X = float(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()).X) * Scale;
		const int32 Left = HandleLeftPx(Value);
		GrabPx = X >= Left && X < Left + HandlePx ? X - (Left + HandlePx / 2.f) : 0.f;
		DragTo(MyGeometry, MouseEvent.GetScreenSpacePosition());
	}
	return Reply;
}

FReply SPersonalUISlider::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FReply Reply = SPersonalUIPressable::OnMouseMove(MyGeometry, MouseEvent);
	if (GetPress().IsHeld())
	{
		DragTo(MyGeometry, MouseEvent.GetScreenSpacePosition());
	}
	return Reply;
}

FReply SPersonalUISlider::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// The press ends (a drag's end, or a click on the track): the value is kept now, once.
	const bool bWasHeld = GetPress().IsHeld();
	const FReply Reply = SPersonalUIPressable::OnMouseButtonUp(MyGeometry, MouseEvent);
	if (bWasHeld && !GetPress().IsHeld())
	{
		OnValueCommitted.ExecuteIfBound(Value);
	}
	return Reply;
}

bool SPersonalUISlider::StepBy(int32 Direction)
{
	const float Before = Value;
	SetValue(Value + float(Direction) * (StepSize > 0.f ? StepSize : (MaxValue - MinValue) / 100.f));
	if (Value == Before)
	{
		return false;
	}
	OnValueChanged.ExecuteIfBound(Value);
	OnValueCommitted.ExecuteIfBound(Value);
	return true;
}

FReply SPersonalUISlider::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	const int32 Direction = Key == EKeys::Left || Key == EKeys::Down ? -1 : Key == EKeys::Right || Key == EKeys::Up ? 1 : 0;
	if (!bKeys || Direction == 0 || GetPress().IsHeld() || !CanAct())
	{
		return SPersonalUIPressable::OnKeyDown(MyGeometry, InKeyEvent);
	}
	StepBy(Direction);
	return FReply::Handled();
}

void SPersonalUISlider::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	const bool bWasHeld = GetPress().IsHeld();
	SPersonalUIPressable::OnMouseCaptureLost(CaptureLostEvent);
	if (bWasHeld && !GetPress().IsHeld())
	{
		OnValueCommitted.ExecuteIfBound(Value);
	}
}

int32 SPersonalUISlider::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIControlsData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PaintBoxArtHigh(OutDrawElements, LayerId, AllottedGeometry, TEXT("slider_track"), 0, 0, Size.X, Size.Y);
	// The baked handle's box (slider_handle_*, 14 css px and its pad) starts 1 css px left of the border.
	const int32 Border = PersonalUISizes::CssPx(1.f, PersonalUIScale::Step());
	PaintImage(OutDrawElements, LayerId + 1, AllottedGeometry, HandleName(GetSliderLook()), HandleLeftPx(Value) - Border, 0, HandlePx - 2 * Border, Size.Y);
	return LayerId + 1;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Pixel canvas

SPersonalUIPixelCanvas::SPersonalUIPixelCanvas()
	: Children(this)
{
}

void SPersonalUIPixelCanvas::Construct(const FArguments& InArgs, FIntPoint InSizePx)
{
	SizePx = InSizePx;
	SetVisibility(InArgs._Visibility);
}

void SPersonalUIPixelCanvas::Add(const TSharedRef<SWidget>& Widget, FVector2D CenterPx)
{
	Children.Add(Widget);
	Centers.Add(CenterPx);
}

void SPersonalUIPixelCanvas::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	const float Scale = AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f;
	for (int32 I = 0; I < Children.Num(); ++I)
	{
		const TSharedRef<SWidget>& Child = Children[I];
		if (!ArrangedChildren.Accepts(Child->GetVisibility()))
		{
			continue;
		}
		const FVector2D Desired = Child->GetDesiredSize();
		const FVector2D Px(FMath::RoundToDouble(Centers[I].X - Desired.X * Scale / 2.0), FMath::RoundToDouble(Centers[I].Y - Desired.Y * Scale / 2.0));
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(Child, Px / Scale, Desired));
	}
}

FVector2D SPersonalUIPixelCanvas::ComputeDesiredSize(float) const
{
	return FVector2D(Units(SizePx.X), Units(SizePx.Y));
}
