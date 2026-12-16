// New interface, the Shortcut Bars' widgets (PersonalUIShortcutBarsWidgets.h).
#include "Personal/UI/PersonalUIShortcutBarsWidgets.h"
#include "Personal/UI/PersonalUIDesktopSpace.h"
#include "Personal/UI/PersonalUISummon.h"
#include "Personal/UI/PersonalUIThinBorder.h"
#include "Personal/UI/PersonalUITipPlace.h"
#include "Personal/UI/PersonalUIHoverCardLive.h"
#include "ACEClientSubsystem.h"
#include "ACEDatSubsystem.h"
#include "ACESession.h"
#include "Engine/GameInstance.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Mods/ACEPluginSubsystem.h"
#include "Personal/UI/PersonalUIBackpack.h"
#include "Personal/UI/PersonalUIBackpackControl.h"
#include "Personal/UI/PersonalUIBackpackPage.h"
#include "Personal/UI/PersonalUIPackWindow.h"
#include "Personal/UI/PersonalUIShortcutElements.h"
#include "Personal/UI/PersonalUIShortcutMacro.h"
#include "Personal/UI/PersonalUIItemList.h"
#include "Personal/UI/PersonalUIRecoveryWidgets.h"
#include "Personal/UI/PersonalUIBuffSequence.h"
#include "Personal/UI/PersonalUISpellsPage.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SWindow.h"
#include "Personal/UI/PersonalUIControls.h"
#include "Personal/UI/PersonalUIKeybinds.h"
#include "Personal/UI/PersonalUILists.h"
#include "Personal/UI/PersonalUIMenus.h"
#include "Personal/UI/PersonalUIMenu.h"
#include "Personal/UI/PersonalUIMenuWindow.h"
#include "Personal/UI/PersonalUIScale.h"
#include "Personal/UI/PersonalUIShortcutBars.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Personal/UI/PersonalUISlotGrid.h"
#include "Personal/UI/PersonalUIStoneGround.h"
#include "Personal/UI/PersonalUISpells.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUITextCenter.h"
#include "Personal/UI/PersonalUIWidgets.h"
#include "Personal/UI/PersonalUIWindowLayer.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "UObject/StrongObjectPtr.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Personal/UI/PersonalUICharacterModel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace PersonalUIShortcutBarsWidgetsData
{
	using PersonalUIShortcuts::FSlot;
	using PersonalUIShortcuts::EKind;

	/** The menu's own sizes at its effective percent: a half up, as before the Interface Scale build (PersonalUISizes::CssPxHalfUp). */
	int32 Css(float V, int32 Step)
	{
		return PersonalUISizes::CssPxHalfUp(V, Step);
	}

	const FSlateBrush* White()
	{
		return FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
	}

	void Fill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& R, const FLinearColor& Color)
	{
		if (R.Width() > 0 && R.Height() > 0)
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(R.Min.X), float(R.Min.Y), float(R.Width()), float(R.Height())), White(), ESlateDrawEffect::None, Color);
		}
	}

	void Ring(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& R, int32 T, const FLinearColor& Color)
	{
		Fill(Out, Layer, G, FIntRect(R.Min.X, R.Min.Y, R.Max.X, R.Min.Y + T), Color);
		Fill(Out, Layer, G, FIntRect(R.Min.X, R.Max.Y - T, R.Max.X, R.Max.Y), Color);
		Fill(Out, Layer, G, FIntRect(R.Min.X, R.Min.Y + T, R.Min.X + T, R.Max.Y - T), Color);
		Fill(Out, Layer, G, FIntRect(R.Max.X - T, R.Min.Y + T, R.Max.X, R.Max.Y - T), Color);
	}

	PersonalUIFonts::FSpec Spec(bool bBold, float CssSize, float LineCss, float Spacing = 0.f)
	{
		PersonalUIFonts::FSpec S;
		S.bBold = bBold;
		S.Css = CssSize;
		S.LineCss = LineCss;
		S.SpacingEm = Spacing;
		return S;
	}

	/** A font for drawing at one pixel per unit at a step. */
	FSlateFontInfo PxFont(const PersonalUIFonts::FSpec& S, int32 Step)
	{
		FSlateFontInfo F = PersonalUIFonts::Font(S);
		F.Size = F.Size * float(Step) / 100.f;
		return F;
	}

	FVector2D Measure(const FString& Text, const FSlateFontInfo& Font)
	{
		if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
		{
			return FVector2D(Text.Len() * Font.Size * .6f, Font.Size * 1.3f);
		}
		// The labels and counts are a few short texts drawn every frame: measured once per text and size.
		static TMap<FString, FVector2D> Cache;
		const FString Key = FString::Printf(TEXT("%.3f|%d|%s"), Font.Size, Font.TypefaceFontName.GetComparisonIndex().ToUnstableInt(), *Text);
		if (const FVector2D* Found = Cache.Find(Key))
		{
			return *Found;
		}
		if (Cache.Num() > 1024)
		{
			Cache.Reset();
		}
		const FVector2D M = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font, 1.f);
		Cache.Add(Key, M);
		return M;
	}

	void Text(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FString& S, const FSlateFontInfo& Font, int32 X, int32 Y, const FLinearColor& Color,
		ESlateDrawEffect Effect = ESlateDrawEffect::None)
	{
		const FVector2D M = Measure(S, Font);
		FSlateDrawElement::MakeText(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), float(FMath::CeilToInt(M.X)), float(FMath::CeilToInt(M.Y))), S, Font, Effect, Color);
	}

	/** The key label's text: bold 10/12, gold-300 (#e0c77e). */
	FLinearColor Gold300()
	{
		return FLinearColor::FromSRGBColor(FColor(224, 199, 126));
	}

	/**
	 * The step whose textures a percent draws with: the nearest baked set of 80, 100, 120, 140 and 160 (the Shortcut Menu's own scale
	 * is between them). The Interface Scale build keeps this rule as it was (gvbz, 2026-12-11): its pieces are stretched from that set, never resampled.
	 */
	int32 TextureStep(int32 Percent)
	{
		return PersonalUIScale::NearestTextureSet(float(Percent));
	}

	/** A piece's content (its texture less the baked pad) at a percent: the nearest step's, scaled to the percent. */
	FIntPoint PieceContent(FName Piece, int32 Percent, FIntPoint Fallback)
	{
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		const int32 N = TextureStep(Percent);
		const FIntPoint Size = Style.SizePxAt(Piece, N);
		if (Size.X <= 0 || Style.IsFallbackAt(Piece, N))
		{
			return Fallback;
		}
		const int32 Pad = Style.PadPxAt(Piece, N);
		const FIntPoint Content = Size - FIntPoint(2 * Pad, 2 * Pad);
		if (Percent == N)
		{
			return Content;
		}
		return FIntPoint(FMath::RoundToInt(Content.X * float(Percent) / N), FMath::RoundToInt(Content.Y * float(Percent) / N));
	}

	/**
	 * A piece drawn on a box at a percent. At the active step it is PaintImage (the texture 1:1, its pad outside the box); at another
	 * percent the nearest step's texture, its content stretched onto the box and its pad scaled the same.
	 */
	void PaintPiece(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FName Piece, const FIntRect& Box, int32 Percent,
		const FLinearColor& Tint = FLinearColor::White)
	{
		// Only at a made step, where the active brush is the baked set's own texture (between them it is resampled).
		if (Percent == PersonalUIScale::Step() && Percent == TextureStep(Percent))
		{
			PersonalUIControlsData::PaintImage(Out, Layer, G, Piece, Box.Min.X, Box.Min.Y, Box.Width(), Box.Height(), Tint);
			return;
		}
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		const int32 N = TextureStep(Percent);
		const FSlateBrush* Brush = Style.GetBrushAt(Piece, N);
		const FIntPoint Size = Style.SizePxAt(Piece, N);
		const int32 Pad = Style.PadPxAt(Piece, N);
		if (Size.X <= 2 * Pad || Size.Y <= 2 * Pad || Style.IsFallbackAt(Piece, N))
		{
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(Box.Min.X), float(Box.Min.Y), float(Box.Width()), float(Box.Height())), Brush, ESlateDrawEffect::None, Tint);
			return;
		}
		const float Kx = float(Box.Width()) / float(Size.X - 2 * Pad), Ky = float(Box.Height()) / float(Size.Y - 2 * Pad);
		FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, Box.Min.X - Pad * Kx, Box.Min.Y - Pad * Ky, Size.X * Kx, Size.Y * Ky), Brush, ESlateDrawEffect::None, Tint);
	}

	/**
	 * Where a text's ink is, in pixels from the point it is drawn at (Text below): the glyphs' bitmaps as the font cache shapes them at
	 * the percent, under the baseline Slate draws them on. Without a renderer: the measured box.
	 */
	FIntRect GlyphInkPx(const FString& S, const PersonalUIFonts::FSpec& InSpec, int32 Percent)
	{
		// Measured with the font as Text draws it: the size at the percent, at a scale of 1.
		const FSlateFontInfo Base = PxFont(InSpec, Percent);
		if (S.IsEmpty() || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
		{
			const FVector2D M = Measure(S, Base);
			return FIntRect(0, 0, FMath::CeilToInt(M.X), FMath::CeilToInt(M.Y));
		}
		const int32 Baseline = PersonalUITextCenter::AscentPx(Base, 100);
		const TSharedRef<FSlateFontCache> Cache = FSlateApplication::Get().GetRenderer()->GetFontCache();
		const FShapedGlyphSequenceRef Shaped = Cache->ShapeBidirectionalText(S, Base, 1.f, TextBiDi::ETextDirection::LeftToRight, GetDefaultTextShapingMethod());
		int32 Pen = 0;
		FIntRect R(MAX_int32, MAX_int32, MIN_int32, MIN_int32);
		for (const FShapedGlyphEntry& Glyph : Shaped->GetGlyphsToRender())
		{
			const FShapedGlyphFontAtlasData Data = Cache->GetShapedGlyphFontAtlasData(Glyph, Base.OutlineSettings);
			if (Data.Valid && Data.USize > 0 && Data.VSize > 0)
			{
				const int32 Left = Pen + Glyph.XOffset + Data.HorizontalOffset;
				const int32 Top = Baseline - Data.VerticalOffset + Glyph.YOffset;
				R.Min.X = FMath::Min(R.Min.X, Left);
				R.Max.X = FMath::Max(R.Max.X, Left + Data.USize);
				R.Min.Y = FMath::Min(R.Min.Y, Top);
				R.Max.Y = FMath::Max(R.Max.Y, Top + Data.VSize);
			}
			Pen += Glyph.XAdvance;
		}
		return R.Min.X <= R.Max.X ? R : FIntRect(0, 0, Pen, Baseline);
	}

	/** A text block's font at a percent inside a piece's scaler (which applies the active step). */
	FSlateFontInfo ScaledFont(const PersonalUIFonts::FSpec& S, int32 Percent)
	{
		FSlateFontInfo F = PersonalUIFonts::Font(S);
		F.Size = F.Size * float(Percent) / float(PersonalUIScale::Step());
		return F;
	}

	/** The widest page number (1 to 8) in the number's font (bold 14), so one row's column keeps its width on every page. */
	int32 NumberWidthPx(int32 Step)
	{
		const FSlateFontInfo F = PxFont(Spec(true, 14.f, 16.f), Step);
		int32 Widest = 0;
		for (int32 N = 1; N <= PersonalUIShortcuts::Pages; ++N)
		{
			Widest = FMath::Max(Widest, FMath::CeilToInt(Measure(FString::FromInt(N), F).X));
		}
		return Widest;
	}

	struct FDrag
	{
		bool bActive = false;
		bool bAux = false;
		int32 From = INDEX_NONE;
		FSlot Slot;
		int32 AuxItem = 0;
		FVector2D Pointer = FVector2D::ZeroVector;
		/** The percent the slot was drawn at (the Shortcut Menu's own scale). */
		int32 Percent = 100;
	};

	FDrag& Drag()
	{
		static FDrag D;
		return D;
	}

	TFunction<PersonalUIShortcutBarsWidgets::FIcons(const FSlot&, int32)>& TestIcons()
	{
		static TFunction<PersonalUIShortcutBarsWidgets::FIcons(const FSlot&, int32)> F;
		return F;
	}

	/**
	 * Automation build 2 (2026-12-05): an attack slot: the target window's stance picture (the axe for melee, the bow for missile,
	 * without retail's frame pieces) centered in the slot, and the height's letter at the slot's left over it: H at the top, M in the
	 * middle, L at the bottom, bold 12 in the key labels' gold with a 1 px dark edge. Not available: the picture as an item's icon is
	 * drawn then (the disabled effect and the grey tint), the letter with the tint.
	 */
	void PaintAttack(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& R, const FSlot& S, int32 Step, const FLinearColor& Tint,
		ESlateDrawEffect Effect = ESlateDrawEffect::None, int32 LetterLayer = INDEX_NONE)
	{
		const FName Piece = PersonalUIShortcutBarsWidgets::AttackPiece(S);
		FPersonalUIStyle& Style = FPersonalUIStyle::Get();
		const int32 N = TextureStep(Step);
		if (const FSlateBrush* Brush = Style.GetBrushAt(Piece, N); Brush && !Style.IsFallbackAt(Piece, N))
		{
			const FIntRect Box = PersonalUIShortcutBarsWidgets::AttackPictureRect(R, Piece, Step);
			FSlateDrawElement::MakeBox(Out, Layer, PersonalUIPaint::Px(G, float(Box.Min.X), float(Box.Min.Y), float(Box.Width()), float(Box.Height())), Brush, Effect, Tint);
		}
		const FString Letter = PersonalUIShortcutBarsWidgets::AttackLetter(S.Height);
		const FSlateFontInfo Font = PxFont(Spec(true, 12.f, 13.f), Step);
		const FVector2D M = Measure(Letter, Font);
		const float W = float(FMath::CeilToInt(M.X)), H = float(FMath::CeilToInt(M.Y));
		const int32 X = R.Min.X + Css(PersonalUIShortcutBarsWidgets::AttackLetterLeftCss, Step);
		const int32 Y = R.Min.Y + Css(PersonalUIShortcutBarsWidgets::AttackLetterTopCss(S.Height), Step);
		// The dark edge: the letter in black one edge width off in the eight directions, then the letter. The range shading build: in a slot, on a layer of
		// its own above the range shade.
		Layer = LetterLayer == INDEX_NONE ? Layer : LetterLayer;
		const int32 Edge = FMath::Max(1, Css(1.f, Step));
		const FLinearColor Dark(0.f, 0.f, 0.f, Tint.A);
		for (int32 Dy = -1; Dy <= 1; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 1; ++Dx)
			{
				if (Dx != 0 || Dy != 0)
				{
					FSlateDrawElement::MakeText(Out, Layer, PersonalUIPaint::Px(G, float(X + Dx * Edge), float(Y + Dy * Edge), W, H), Letter, Font, ESlateDrawEffect::None, Dark);
				}
			}
		}
		FSlateDrawElement::MakeText(Out, Layer, PersonalUIPaint::Px(G, float(X), float(Y), W, H), Letter, Font, ESlateDrawEffect::None, Gold300() * Tint);
	}
	/**
	 * After-merge build 4a: a wand slot that never had a spell: a plain wand in the palette's gold (gold-300, as the key labels): a staff
	 * from the bottom left to the top right with a four-pointed spark at its tip.
	 */
	void PaintWand(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, const FIntRect& R, const FLinearColor& Tint)
	{
		const float U = float(R.Width()) / 40.f;
		const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
		const FLinearColor Gold = Gold300() * Tint;
		auto Line = [&](const TArray<FVector2D>& Points, float Width)
		{
			TArray<FVector2D> Local;
			for (const FVector2D& P : Points)
			{
				Local.Add((FVector2D(R.Min) + P * U) / Scale);
			}
			FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Local, ESlateDrawEffect::None, Gold, true, FMath::Max(1.f, Width * U));
		};
		Line({{10.f, 30.f}, {25.f, 15.f}}, 3.f);
		Line({{27.f, 6.f}, {27.f, 20.f}}, 1.5f);
		Line({{20.f, 13.f}, {34.f, 13.f}}, 1.5f);
	}

	/** After-merge build 4b: a piece's size at a percent (its nearest step's texture, scaled to the percent). */
	FIntPoint PieceSizeAt(FName Piece, int32 Percent)
	{
		const int32 N = TextureStep(Percent);
		const FIntPoint Size = FPersonalUIStyle::Get().SizePxAt(Piece, N);
		return N > 0 ? FIntPoint(FMath::RoundToInt(float(Size.X) * Percent / N), FMath::RoundToInt(float(Size.Y) * Percent / N)) : Size;
	}

	FIntRect Inset(const FIntRect& R, int32 By)
	{
		return FIntRect(R.Min.X + By, R.Min.Y + By, R.Max.X - By, R.Max.Y - By);
	}

	/** After-merge build 3: a slot line's mask, kept by its size, width and radius. */
	struct FLineMask
	{
		TStrongObjectPtr<UTexture2D> Texture;
		FSlateBrush Brush;
	};

	TMap<FIntVector, TUniquePtr<FLineMask>>& LineMasks()
	{
		static TMap<FIntVector, TUniquePtr<FLineMask>> Masks;
		return Masks;
	}

	int32 GLineMasksMade = 0;

	/** The pixel's middle inside the square from Min to Max (pixels) with corners rounded by Radius. */
	bool InsideRounded(float X, float Y, float Min, float Max, float Radius)
	{
		if (X < Min || X > Max || Y < Min || Y > Max)
		{
			return false;
		}
		const float Cx = FMath::Clamp(X, Min + Radius, Max - Radius), Cy = FMath::Clamp(Y, Min + Radius, Max - Radius);
		return FMath::Square(X - Cx) + FMath::Square(Y - Cy) <= FMath::Square(Radius);
	}
}

// ---------------------------------------------------------------------------------------------------------------------------
// Layout and icons

namespace PersonalUIShortcutBarsWidgets
{
	FName AttackPiece(const PersonalUIShortcuts::FSlot& Slot)
	{
		static const FName Melee(TEXT("attack_melee")), Missile(TEXT("attack_missile"));
		return Slot.Kind == PersonalUIShortcuts::EKind::Missile ? Missile : Melee;
	}

	const TCHAR* AttackLetter(int32 Height)
	{
		return Height == PersonalUIShortcuts::HeightHigh ? TEXT("H") : Height == PersonalUIShortcuts::HeightLow ? TEXT("L") : TEXT("M");
	}

	float AttackLetterTopCss(int32 Height)
	{
		return Height == PersonalUIShortcuts::HeightHigh ? 3.f : Height == PersonalUIShortcuts::HeightLow ? 25.f : 14.f;
	}

	FIntRect AttackPictureRect(const FIntRect& Slot, FName Piece, int32 Percent)
	{
		using namespace PersonalUIShortcutBarsWidgetsData;
		// The picture's own size at the percent (37 by 34 at 100%), centered on whole pixels.
		const FIntPoint Size = PieceContent(Piece, Percent, FIntPoint(FMath::RoundToInt(37.f * Percent / 100.f), FMath::RoundToInt(34.f * Percent / 100.f)));
		const FIntPoint Min(Slot.Min.X + (Slot.Width() - Size.X) / 2, Slot.Min.Y + (Slot.Height() - Size.Y) / 2);
		return FIntRect(Min, Min + Size);
	}

	namespace
	{
		/** An attack slot's picture and letter on a slot-sized box of another window (the macro window's icon box). */
		class SAttackPicture : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SAttackPicture) { _Visibility = EVisibility::HitTestInvisible; }
			SLATE_END_ARGS()
			void Construct(const FArguments&, const PersonalUIShortcuts::FSlot& InSlot, int32 InPercent)
			{
				Slot = InSlot;
				Percent = InPercent;
			}
			virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
			virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
			{
				const FIntPoint Size = PersonalUIPaint::SizePx(G);
				PersonalUIShortcutBarsWidgetsData::PaintAttack(Out, Layer + 1, G, FIntRect(0, 0, Size.X, Size.Y), Slot, Percent, FLinearColor::White);
				return Layer + 2;
			}

		private:
			PersonalUIShortcuts::FSlot Slot;
			int32 Percent = 100;
		};
	}

	TSharedRef<SWidget> MakeAttackPicture(const PersonalUIShortcuts::FSlot& Slot, int32 Percent)
	{
		return SNew(SAttackPicture, Slot, Percent);
	}

	// --- Automation build B: the function selector's icons ----------------------------------------------------------------------------

	namespace
	{
		/** The four element icons on a slot-sized box of another window (the Element Changer cell). */
		class SFunctionPicture : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SFunctionPicture) { _Visibility = EVisibility::HitTestInvisible; }
			SLATE_END_ARGS()
			void Construct(const FArguments&)
			{
			}
			virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
			virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
			{
				const FIntPoint Size = PersonalUIPaint::SizePx(G);
				// Fire, frost, acid and lightning (the changers' first four), two by two inside the slot's 2 css px border, 2 apart.
				const int32 Step = FMath::Max(1, FMath::RoundToInt(float(Size.X) * 100.f / 40.f));
				const int32 Border = PersonalUISizes::CssPxHalfUp(2.f, Step), Gap = PersonalUISizes::CssPxHalfUp(2.f, Step);
				const int32 Cell = (Size.X - 2 * Border - Gap) / 2;
				const int32 Left = (Size.X - (2 * Cell + Gap)) / 2, Top = (Size.Y - (2 * Cell + Gap)) / 2;
				for (int32 I = 0; I < 4; ++I)
				{
					const FIcons Icons = IconsForGameIcon(int32(PersonalUIShortcutElements::Table().Icons[I]));
					const float X = float(Left + (I % 2) * (Cell + Gap)), Y = float(Top + (I / 2) * (Cell + Gap));
					for (const FSlateBrush* Brush : {Icons.Under, Icons.Icon})
					{
						if (Brush)
						{
							FSlateDrawElement::MakeBox(Out, Layer + 1, PersonalUIPaint::Px(G, X, Y, float(Cell), float(Cell)), Brush);
						}
					}
				}
				return Layer + 2;
			}
		};

		struct FSelfIcon
		{
			int32 Test = 0;
			int32 Icon = 0;
			double NextLook = 0.0;
		};

		FSelfIcon& SelfIcon()
		{
			static FSelfIcon S;
			return S;
		}
	}

	TSharedRef<SWidget> MakeElementsPicture()
	{
		return SNew(SFunctionPicture);
	}

	int32 SelfIconId()
	{
		FSelfIcon& S = SelfIcon();
		if (S.Test)
		{
			return S.Test;
		}
		// As the Buff Sequence's icon: asked again at most once a second while the game's data is not there (a slot asks with every paint).
		if (const double Now = FPlatformTime::Seconds(); !S.Icon && Now >= S.NextLook)
		{
			S.NextLook = Now + 1.0;
			UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
			UACEDatSubsystem* Dat = C && C->GetGameInstance() ? C->GetGameInstance()->GetSubsystem<UACEDatSubsystem>() : nullptr;
			FString SkillName;
			uint32 Icon = 0;
			if (Dat && Dat->TryGetSkillInfo(uint32(SelfIconSkill), SkillName, Icon))
			{
				S.Icon = int32(Icon);
			}
		}
		return S.Icon;
	}

	void SetSelfIconForTests(int32 Icon)
	{
		SelfIcon().Test = Icon;
	}

	int32 RecoveryIconId(PersonalUIRecovery::EVital Vital)
	{
		// Automation build C: the Character section's vital icons (health 1, stamina 3, mana 5).
		return PersonalUICharacterModel::VitalIcon(Vital == PersonalUIRecovery::EVital::Stamina ? 3 : Vital == PersonalUIRecovery::EVital::Mana ? 5 : 1);
	}

	FIcons IconsForGameIcon(int32 IconId)
	{
		FIcons Out;
		const FPersonalUIBackpackArt Art = PersonalUIBackpack::ArtNow();
		if (!Art.Item || !IconId)
		{
			return Out;
		}
		FPersonalUIBackpackItem Item;
		Item.Guid = 1;
		Item.IconId = IconId;
		const FPersonalUIBackpackIcons I = Art.Item(Item);
		Out.Under = I.Under;
		Out.Icon = I.Icon;
		return Out;
	}
int32 FramePx(int32 Step)
{
	// The thin line and the dark edge outside it: 1 css px each.
	return 2 * FMath::Max(1, PersonalUISizes::CssPxHalfUp(1.f, Step));
}

FVector2D MainSizeCss(int32 Rows)
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	using namespace PersonalUISlotGrid;
	const float SlotsW = 12.f * SlotCss + 11.f * GapCss;
	const float Head = PadTopCss + 24.f + HeadGapCss;
	const int32 R = PersonalUIShortcuts::ClampRows(Rows);
	if (R == 1)
	{
		// One row: the arrows side by side with the number between them, 3 apart.
		const FIntPoint Left = PieceContent(TEXT("page_arrow_left"), 100, FIntPoint(10, 14));
		const FIntPoint Right = PieceContent(TEXT("page_arrow_right"), 100, FIntPoint(10, 14));
		const float Column = float(Left.X + 3 + NumberWidthPx(100) + 3 + Right.X);
		return FVector2D(PadSideCss + Column + 4.f + SlotsW + PadSideCss, Head + SlotCss + PadBottomCss);
	}
	return FVector2D(PadSideCss + 20.f + 4.f + SlotsW + PadSideCss, Head + R * SlotCss + (R - 1) * GapCss + PadBottomCss);
}

FVector2D AuxSizeCss()
{
	using namespace PersonalUISlotGrid;
	const int32 C = PersonalUIShortcuts::AuxColumns;
	return FVector2D(PadSideCss + C * SlotCss + (C - 1) * GapCss + PadSideCss, PadSideCss + 2.f * SlotCss + GapCss + PadSideCss);
}

FLayoutPx Layout(int32 Step, bool bAux, int32 InRows)
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	// Step is the percent the menu is drawn at: an Interface Scale step, or for the Shortcut Menu the step times its own scale.
	FLayoutPx L;
	const int32 Rows = bAux ? 2 : PersonalUIShortcuts::ClampRows(InRows);
	const int32 Cols = bAux ? PersonalUIShortcuts::AuxColumns : PersonalUIShortcuts::Columns;
	// The pack windows' grid (PersonalUISlotGrid.h): slots 40, 2 apart both ways, 6 above the head, 8 at the sides and the bottom.
	// The Shortcut Menu rounds a half up at its effective percent, as before the Interface Scale build; the Auxiliary Menu follows Interface Scale, as the
	// pack windows its edges line up with.
	const bool bUp = !bAux;
	const int32 Slot = PersonalUISlotGrid::SlotPx(Step, bUp);
	const int32 Pitch = PersonalUISlotGrid::PitchPx(Step, bUp);
	const int32 Button = PersonalUISlotGrid::HeadPx(Step, bUp);
	const int32 F = FramePx(Step);
	const int32 Side = PersonalUISlotGrid::PadSidePx(Step, bUp), Top = PersonalUISlotGrid::PadTopPx(Step, bUp);
	const int32 PadL = PersonalUISlotGrid::PadLeftPx(Step, bUp), PadR = PersonalUISlotGrid::PadRightPx(Step, bUp);
	// The thin line and the dark edge lie outside the box, as a pack window's: the box starts F in.
	const int32 SlotTop = F + (bAux ? Side : PersonalUISlotGrid::SlotsTopPx(Step, bUp));
	int32 SlotLeft = F + PadL;
	if (!bAux)
	{
		const FName A = Rows == 1 ? FName(TEXT("page_arrow_left")) : FName(TEXT("page_arrow_up"));
		const FName B = Rows == 1 ? FName(TEXT("page_arrow_right")) : FName(TEXT("page_arrow_down"));
		const FIntPoint CA = PieceContent(A, Step, FIntPoint(Css(11.f, Step), Css(14.f, Step)));
		const FIntPoint CB = PieceContent(B, Step, FIntPoint(Css(11.f, Step), Css(14.f, Step)));
		const int32 NumberH = Css(16.f, Step);
		if (Rows == 1)
		{
			const int32 NumberW = NumberWidthPx(Step), Gap = Css(3.f, Step);
			const int32 Mid = SlotTop + Slot / 2;
			L.Column = FIntRect(SlotLeft, SlotTop, SlotLeft + CA.X + Gap + NumberW + Gap + CB.X, SlotTop + Slot);
			L.ArrowA = FIntRect(SlotLeft, Mid - CA.Y / 2, SlotLeft + CA.X, Mid - CA.Y / 2 + CA.Y);
			L.Number = FIntRect(L.ArrowA.Max.X + Gap, Mid - NumberH / 2, L.ArrowA.Max.X + Gap + NumberW, Mid - NumberH / 2 + NumberH);
			L.ArrowB = FIntRect(L.Number.Max.X + Gap, Mid - CB.Y / 2, L.Number.Max.X + Gap + CB.X, Mid - CB.Y / 2 + CB.Y);
		}
		else
		{
			const int32 W = Css(20.f, Step);
			L.Column = FIntRect(SlotLeft, SlotTop, SlotLeft + W, SlotTop + PersonalUISlotGrid::RunPx(Rows, Step, bUp));
			const int32 Mid = (L.Column.Min.X + L.Column.Max.X) / 2;
			L.ArrowA = FIntRect(Mid - CA.X / 2, L.Column.Min.Y, Mid - CA.X / 2 + CA.X, L.Column.Min.Y + CA.Y);
			L.ArrowB = FIntRect(Mid - CB.X / 2, L.Column.Max.Y - CB.Y, Mid - CB.X / 2 + CB.X, L.Column.Max.Y);
			const int32 MidY = (L.Column.Min.Y + L.Column.Max.Y) / 2;
			L.Number = FIntRect(L.Column.Min.X, MidY - NumberH / 2, L.Column.Max.X, MidY - NumberH / 2 + NumberH);
		}
		SlotLeft = L.Column.Max.X + Css(4.f, Step);
	}
	L.SlotArea = FIntRect(SlotLeft, SlotTop, SlotLeft + PersonalUISlotGrid::RunPx(Cols, Step, bUp), SlotTop + PersonalUISlotGrid::RunPx(Rows, Step, bUp));
	for (int32 D = 0; D < Rows; ++D)
	{
		const int32 Row = bAux ? D : PersonalUIShortcuts::RowAtDisplay(D, Rows);
		for (int32 C = 0; C < Cols; ++C)
		{
			L.Slots.Add(FIntRect(SlotLeft + C * Pitch, SlotTop + D * Pitch, SlotLeft + C * Pitch + Slot, SlotTop + D * Pitch + Slot));
			L.Places.Add(bAux ? D * Cols + C : PersonalUIShortcuts::PlaceOf(Row, C));
		}
	}
	const int32 Bottom = L.SlotArea.Max.Y;
	// The window is laid out from its pieces: 8 css px right of the slots and under the last row, then the frame.
	L.Size = FIntPoint(L.SlotArea.Max.X + PadR + F, Bottom + PersonalUISlotGrid::PadBottomPx(Step, bUp) + F);
	L.Box = FIntRect(F, F, L.Size.X - F, L.Size.Y - F);
	if (!bAux)
	{
		// The head (2026-11-29: no name): -, + and Pin at the right, each 24, 4 apart; the empty part left of them moves the window.
		// After-merge build 3: Close at the right end, the others 28 css px left.
		const int32 Space = Css(4.f, Step);
		L.Head = FIntRect(F + PadL, F + Top, L.Size.X - F - PadR, F + Top + Button);
		L.Close = FIntRect(L.Head.Max.X - Button, L.Head.Min.Y, L.Head.Max.X, L.Head.Max.Y);
		L.Pin = FIntRect(L.Close.Min.X - Space - Button, L.Head.Min.Y, L.Close.Min.X - Space, L.Head.Max.Y);
		L.Larger = FIntRect(L.Pin.Min.X - Space - Button, L.Head.Min.Y, L.Pin.Min.X - Space, L.Head.Max.Y);
		L.Smaller = FIntRect(L.Larger.Min.X - Space - Button, L.Head.Min.Y, L.Larger.Min.X - Space, L.Head.Max.Y);
		// Clear Page, a fifth window button left of -, 4 apart as the others.
		L.ClearPage = FIntRect(L.Smaller.Min.X - Space - Button, L.Head.Min.Y, L.Smaller.Min.X - Space, L.Head.Max.Y);
		L.HeadSpace = FIntRect(L.Head.Min.X, L.Head.Min.Y, L.ClearPage.Min.X - Space, L.Head.Max.Y);
		// Pinned: the same width, no head and no line; the ground 8 around the slots (and the column), the slots in place.
		L.Pinned = FIntRect(L.Box.Min.X, SlotTop - Side, L.Box.Max.X, L.Box.Max.Y);
	}
	else
	{
		// No head and no pinned state: the box is the ground.
		L.Pinned = L.Box;
	}
	return L;
}

FIcons IconsForItem(int32 Guid)
{
	FIcons Out;
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	FACEWorldObject Obj;
	if (!C || !Guid || !C->GetWorldObject(Guid, Obj))
	{
		return Out;
	}
	FPersonalUIBackpackItem Item;
	Item.Guid = Guid;
	Item.IconId = Obj.IconId;
	Item.OverlayId = Obj.IconOverlayId;
	Item.UnderlayId = Obj.IconUnderlayId;
	Item.Effects = Obj.UiEffects;
	Item.ItemType = Obj.ItemType;
	Item.Structure = Obj.Structure;
	Item.MaxStructure = Obj.MaxStructure;
	const FPersonalUIBackpackArt Art = PersonalUIBackpack::ArtNow();
	if (Art.Item)
	{
		const FPersonalUIBackpackIcons I = Art.Item(Item);
		Out.Under = I.Under;
		Out.Icon = I.Icon;
	}
	return Out;
}

FIcons IconsFor(const PersonalUIShortcuts::FSlot& S)
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	if (TestIcons())
	{
		return TestIcons()(S, 0);
	}
	FIcons Out;
	const FPersonalUIBackpackArt Art = PersonalUIBackpack::ArtNow();
	switch (S.Kind)
	{
	case PersonalUIShortcuts::EKind::Spell:
		Out.Icon = PersonalUISpells::SpellIcon(S.Spell);
		Out.bSpell = true;
		break;
	case PersonalUIShortcuts::EKind::Changer:
		if (Art.Item)
		{
			// After-merge build 4a: the element's own symbol from the DAT (the icon of its level 1 bolt), on the plain ground.
			FPersonalUIBackpackItem Item;
			Item.Guid = 1;
			Item.IconId = int32(PersonalUIShortcutElements::Table().Icons[FMath::Clamp(S.Element, 0, PersonalUIShortcutElements::Count - 1)]);
			if (Item.IconId)
			{
				const FPersonalUIBackpackIcons I = Art.Item(Item);
				Out.Under = I.Under;
				Out.Icon = I.Icon;
			}
		}
		break;
	case PersonalUIShortcuts::EKind::Buffs:
		if (Art.Item)
		{
			// Automation build 3: the game's Creature Enchantment skill icon, drawn as a game icon is in a slot.
			FPersonalUIBackpackItem Item;
			Item.Guid = 1;
			Item.IconId = PersonalUIBuffSequence::IconId();
			if (Item.IconId)
			{
				const FPersonalUIBackpackIcons I = Art.Item(Item);
				Out.Under = I.Under;
				Out.Icon = I.Icon;
			}
		}
		break;
	case PersonalUIShortcuts::EKind::HealthRecovery:
	case PersonalUIShortcuts::EKind::StaminaRecovery:
	case PersonalUIShortcuts::EKind::ManaRecovery:
		// Automation build C: the vital's icon as the Character section draws it.
		Out = IconsForGameIcon(RecoveryIconId(PersonalUIShortcuts::VitalOf(S.Kind).GetValue()));
		break;
	case PersonalUIShortcuts::EKind::Wand:
		// After-merge build 4a: the held caster's spell, or the last one it had; nothing drawn over it. None yet: the plain wand (PaintWand).
		Out.Icon = S.Spell ? PersonalUISpells::SpellIcon(S.Spell) : nullptr;
		Out.bSpell = true;
		break;
	case PersonalUIShortcuts::EKind::Self:
		// Automation build B (gvbz, 2026-12-06): the Assess Person skill's icon in place of the main pack's.
		Out = IconsForGameIcon(SelfIconId());
		break;
	case PersonalUIShortcuts::EKind::Summon:
		// The default essence's symbol without its level number; with no essence, the essences' ground (the function's cell).
		Out = S.Essences.IsEmpty() ? IconsForGameIcon(PersonalUISummon::GroundIcon) : IconsWithoutOverlay(PersonalUISummon::ItemSlotOf(S));
		break;
	case PersonalUIShortcuts::EKind::Item:
	case PersonalUIShortcuts::EKind::Macro:
		if (Art.Item)
		{
			// The item's own look (the Action Deck copies it from the match); a macro's chosen icon on its type's ground.
			FPersonalUIBackpackItem Item;
			Item.Guid = S.Guid ? S.Guid : 1;
			Item.IconId = S.Icon;
			Item.OverlayId = S.Overlay;
			Item.UnderlayId = S.Underlay;
			Item.Effects = S.Effects;
			Item.ItemType = S.ItemType;
			const FPersonalUIBackpackIcons I = Art.Item(Item);
			Out.Under = I.Under;
			Out.Icon = I.Icon;
		}
		break;
	default:
		break;
	}
	return Out;
}

FIcons IconsWithoutOverlay(const PersonalUIShortcuts::FSlot& S)
{
	PersonalUIShortcuts::FSlot Plain = S;
	Plain.Overlay = 0;
	return IconsFor(Plain);
}

void SetIconsForTests(TFunction<FIcons(const PersonalUIShortcuts::FSlot&, int32)> Icons)
{
	PersonalUIShortcutBarsWidgetsData::TestIcons() = MoveTemp(Icons);
}

bool IsDragging()
{
	return PersonalUIShortcutBarsWidgetsData::Drag().bActive;
}

int32 SlotLineWidthPx(int32 Percent)
{
	return FMath::Max(1, PersonalUISizes::CssPxHalfUp(1.f, Percent));
}

int32 AutocastInkLeftPx(int32 Percent)
{
	const int32 N = PersonalUIShortcutBarsWidgetsData::TextureStep(Percent);
	const int32 Clear = N >= 140 ? 2 : 1;
	return N > 0 ? FMath::RoundToInt(float(Clear) * Percent / N) : Clear;
}

FIntPoint AutocastMarkAtPx(int32 Percent)
{
	const int32 Edge = PersonalUISizes::CssPxHalfUp(2.f, Percent);
	return FIntPoint(Edge, Edge);
}

FIntPoint IdleMarkAtPx(FIntPoint Size, FIntPoint FigureSize, int32 LineW, int32 Percent)
{
	return FIntPoint(AutocastMarkAtPx(Percent).X + AutocastInkLeftPx(Percent), Size.Y - LineW - PersonalUISizes::CssPxHalfUp(3.f, Percent) - FigureSize.Y);
}

int32 SlotLineRadiusPx(int32 Percent)
{
	return PersonalUISizes::CssPxHalfUp(2.f, Percent);
}

bool IsSlotLinePixel(int32 Size, int32 Width, int32 Radius, int32 X, int32 Y)
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	const float Px = float(X) + .5f, Py = float(Y) + .5f;
	return InsideRounded(Px, Py, 0.f, float(Size), float(Radius))
		&& !InsideRounded(Px, Py, float(Width), float(Size - Width), float(FMath::Max(0, Radius - Width)));
}

const FSlateBrush* SlotLineBrush(int32 Size, int32 Percent)
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	if (Size <= 0)
	{
		return nullptr;
	}
	const int32 Width = SlotLineWidthPx(Percent), Radius = SlotLineRadiusPx(Percent);
	TUniquePtr<FLineMask>& Slot = LineMasks().FindOrAdd(FIntVector(Size, Width, Radius));
	if (Slot)
	{
		return Slot->Texture ? &Slot->Brush : nullptr;
	}
	// Made once for this size, width and radius (the first paint after the scale changed), then kept: white, the line opaque.
	Slot = MakeUnique<FLineMask>();
	++GLineMasksMade;
	UTexture2D* Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
	if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0)
	{
		return nullptr;
	}
	uint8* Data = static_cast<uint8*>(Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			uint8* P = Data + (Y * Size + X) * 4;
			P[0] = P[1] = P[2] = 255;
			P[3] = IsSlotLinePixel(Size, Width, Radius, X, Y) ? 255 : 0;
		}
	}
	Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
	Texture->SRGB = true;
	Texture->Filter = TF_Nearest;
	Texture->LODGroup = TEXTUREGROUP_UI;
	Texture->NeverStream = true;
	Texture->UpdateResource();
	Slot->Texture.Reset(Texture);
	Slot->Brush.SetResourceObject(Texture);
	Slot->Brush.ImageSize = FVector2D(Size, Size);
	Slot->Brush.DrawAs = ESlateBrushDrawType::Image;
	Slot->Brush.Tiling = ESlateBrushTileType::NoTile;
	return &Slot->Brush;
}

int32 SlotLineMasksMadeForTests()
{
	return PersonalUIShortcutBarsWidgetsData::GLineMasksMade;
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The dragged slot

namespace PersonalUIShortcutBarsWidgetsData
{
	class SShortcutDragFloat : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SShortcutDragFloat) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&)
		{
			SetVisibility(EVisibility::HitTestInvisible);
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
			FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override
		{
			const FDrag& D = Drag();
			if (!D.bActive)
			{
				return LayerId;
			}
			const int32 Step = D.Percent;
			const int32 Size = PersonalUISlotGrid::SlotPx(Step, !D.bAux);
			// The pointer is on the desktop; painting is in the window's space.
			const FVector2D Local = AllottedGeometry.AbsoluteToLocal(PersonalUIDesktopSpace::ToPaint(Args, D.Pointer)) * (AllottedGeometry.Scale > KINDA_SMALL_NUMBER ? AllottedGeometry.Scale : 1.f);
			const FIntRect R(FMath::RoundToInt(Local.X) - Size / 2, FMath::RoundToInt(Local.Y) - Size / 2, FMath::RoundToInt(Local.X) - Size / 2 + Size,
				FMath::RoundToInt(Local.Y) - Size / 2 + Size);
			PaintPiece(OutDrawElements, LayerId, AllottedGeometry, SPersonalUIItemSlot::PieceName(EPersonalUISlotKind::Filled, EPersonalUIPressLook::Ready), R, Step);
			const PersonalUIShortcutBarsWidgets::FIcons I = D.bAux ? PersonalUIShortcutBarsWidgets::IconsForItem(D.AuxItem) : PersonalUIShortcutBarsWidgets::IconsFor(D.Slot);
			const FIntRect In = Inset(R, Css(I.bSpell ? 3.f : 2.f, Step));
			for (const FSlateBrush* B : {I.Under, I.Icon})
			{
				if (B)
				{
					FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, PersonalUIPaint::Px(AllottedGeometry, float(In.Min.X), float(In.Min.Y), float(In.Width()), float(In.Height())), B);
				}
			}
			if (!D.bAux && (D.Slot.Kind == EKind::Melee || D.Slot.Kind == EKind::Missile))
			{
				PaintAttack(OutDrawElements, LayerId + 1, AllottedGeometry, R, D.Slot, Step, FLinearColor::White);
			}
			else if (!D.bAux && D.Slot.Kind == EKind::Wand && !I.Icon)
			{
				PaintWand(OutDrawElements, LayerId + 1, AllottedGeometry, R, FLinearColor::White);
			}
			return LayerId + 2;
		}
	};
}

namespace PersonalUIShortcutBarsWidgets
{
TSharedRef<SWidget> MakeDragFloat()
{
	return SNew(PersonalUIShortcutBarsWidgetsData::SShortcutDragFloat);
}
}

// ---------------------------------------------------------------------------------------------------------------------------
// The page arrow

void SPersonalUIShortcutArrow::Construct(const FArguments& InArgs)
{
	Direction = InArgs._Direction;
	Percent = InArgs._Percent;
	ForceLook = InArgs._ForceLook;
	const int32 Delta = GetDelta();
	OnAct = FSimpleDelegate::CreateLambda([Delta] { PersonalUIShortcutBars::TurnPage(Delta, TEXT("click")); });
}

FName SPersonalUIShortcutArrow::GetPiece() const
{
	static const TCHAR* Names[4] = {TEXT("up"), TEXT("down"), TEXT("left"), TEXT("right")};
	return FName(FString::Printf(TEXT("page_arrow_%s%s"), Names[FMath::Clamp(Direction, 0, 3)], GetLook() == EPersonalUIPressLook::Ready ? TEXT("") : TEXT("_hover")));
}

int32 SPersonalUIShortcutArrow::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	// Page lock: not available while the macro window is open (the rest look, as GetLook gives it, at half brightness as a gem's symbol).
	PaintPiece(OutDrawElements, LayerId, AllottedGeometry, GetPiece(), FIntRect(0, 0, Size.X, Size.Y), Percent,
		CanActNow() ? FLinearColor::White : PersonalUIControlsData::Shade(.5f));
	return LayerId + 1;
}

bool SPersonalUIShortcutArrow::CanActNow() const
{
	return !PersonalUIShortcutBars::IsPageLocked();
}

// ---------------------------------------------------------------------------------------------------------------------------
// The head's buttons: -, + and Pin

void SPersonalUIShortcutHeadButton::Construct(const FArguments& InArgs)
{
	Kind = InArgs._Kind;
	Percent = InArgs._Percent;
	Bar = InArgs._Bar;
	ForceLook = InArgs._ForceLook;
	OnAct = InArgs._OnClicked;
}

void SPersonalUIShortcutHeadButton::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPersonalUIPressable::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// -, + and Clear Page: their label as a tooltip after half a second over them (none on Pin and Close).
	if ((Kind == EKind::Smaller || Kind == EKind::Larger || Kind == EKind::ClearPage) && HoverSince >= 0.0 && !GetPress().IsHeld() && InCurrentTime - HoverSince > .5)
	{
		HoverSince = -1.0;
		ShowTipForTests();
	}
}

void SPersonalUIShortcutHeadButton::ShowTipForTests()
{
	if (const TSharedPtr<SPersonalUIShortcutBar> B = Bar.Pin(); B && !B->GetMenu())
	{
		B->ShowTitleTip(GetLabel(), LastCursor);
	}
}

void SPersonalUIShortcutHeadButton::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SPersonalUIPressable::OnMouseEnter(MyGeometry, MouseEvent);
	HoverSince = FPlatformTime::Seconds();
	LastCursor = MouseEvent.GetScreenSpacePosition();
}

void SPersonalUIShortcutHeadButton::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SPersonalUIPressable::OnMouseLeave(MouseEvent);
	HoverSince = -1.0;
	if (const TSharedPtr<SPersonalUIShortcutBar> B = Bar.Pin())
	{
		B->CloseTip();
	}
}

FReply SPersonalUIShortcutHeadButton::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	HoverSince = -1.0;
	if (const TSharedPtr<SPersonalUIShortcutBar> B = Bar.Pin())
	{
		B->CloseTip();
	}
	return SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
}

bool SPersonalUIShortcutHeadButton::IsAtLimit() const
{
	return (Kind == EKind::Smaller && PersonalUIShortcutBars::MenuScale() <= PersonalUIShortcutBars::MinScale)
		|| (Kind == EKind::Larger && PersonalUIShortcutBars::MenuScale() >= PersonalUIShortcutBars::MaxScale);
}

bool SPersonalUIShortcutHeadButton::CanActNow() const
{
	// Clear Page is not available on an empty page.
	return !IsAtLimit() && !(Kind == EKind::ClearPage && PersonalUIShortcutBars::IsPageEmpty());
}

FString SPersonalUIShortcutHeadButton::GetLabel() const
{
	return Kind == EKind::Smaller ? TEXT("Smaller") : Kind == EKind::Larger ? TEXT("Larger") : Kind == EKind::Close ? TEXT("Close") : Kind == EKind::ClearPage ? TEXT("Clear Page") : TEXT("Pin");
}

FString SPersonalUIShortcutHeadButton::GetGlyph() const
{
	// U+2212 minus, as the reference writes it.
	return Kind == EKind::Smaller ? FString(TEXT("\x2212")) : Kind == EKind::Larger ? FString(TEXT("+")) : FString();
}

FName SPersonalUIShortcutHeadButton::GetPiece() const
{
	if (Kind == EKind::Pin)
	{
		return SPersonalUIWindowButton::BrushName(EPersonalUIWindowButton::Pin, GetLook(), PersonalUIWindows::Desk().IsPinned(PersonalUIShortcutBars::MainId));
	}
	if (Kind == EKind::Close)
	{
		return SPersonalUIWindowButton::BrushName(EPersonalUIWindowButton::Close, GetLook());
	}
	if (Kind == EKind::ClearPage)
	{
		// The bin baked into the window button's faces as Pin's and Close's signs are; the disabled ink's face on an empty page.
		if (!CanActNow())
		{
			return FName(TEXT("winbtn_clear_disabled"));
		}
		const EPersonalUIPressLook Look = GetLook();
		return Look == EPersonalUIPressLook::Hover ? FName(TEXT("winbtn_clear_hover")) : Look == EPersonalUIPressLook::Held ? FName(TEXT("winbtn_clear_held")) : FName(TEXT("winbtn_clear"));
	}
	// The empty window button; at its limit the rest look (a disabled button shows no hover and never acts).
	const EPersonalUIPressLook Look = IsAtLimit() ? EPersonalUIPressLook::Ready : GetLook();
	return Look == EPersonalUIPressLook::Hover ? FName(TEXT("winbtn_hover")) : Look == EPersonalUIPressLook::Held ? FName(TEXT("winbtn_held")) : FName(TEXT("winbtn"));
}

FLinearColor SPersonalUIShortcutHeadButton::GlyphColor() const
{
	// gold-300 (#e0c77e); at its limit the disabled ink.
	return IsAtLimit() ? PersonalUIText::InkDisabled() : PersonalUIShortcutBarsWidgetsData::Gold300();
}

int32 SPersonalUIShortcutHeadButton::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	PaintPiece(OutDrawElements, LayerId, AllottedGeometry, GetPiece(), FIntRect(0, 0, Size.X, Size.Y), Percent);
	const FString Glyph = GetGlyph();
	if (!Glyph.IsEmpty())
	{
		// Bold 15/15, centered on the button by its ink; 2 css px lower while held, as every button's mark.
		const FSlateFontInfo F = PxFont(Spec(true, 15.f, 15.f), Percent);
		const FIntRect Ink = GlyphInkPx(Glyph, Spec(true, 15.f, 15.f), Percent);
		const int32 Down = !IsAtLimit() && GetLook() == EPersonalUIPressLook::Held ? Css(2.f, Percent) : 0;
		const int32 X = (Size.X - Ink.Width()) / 2 - Ink.Min.X;
		const int32 Y = (Size.Y - Ink.Height()) / 2 - Ink.Min.Y + Down;
		Text(OutDrawElements, LayerId + 1, AllottedGeometry, Glyph, F, X, Y, GlyphColor());
	}
	return LayerId + 2;
}

// ---------------------------------------------------------------------------------------------------------------------------
// A slot

void SPersonalUIShortcutSlot::Construct(const FArguments& InArgs)
{
	Place = InArgs._Place;
	bAux = InArgs._bAux;
	Bar = InArgs._Bar;
	ForceLook = InArgs._ForceLook;
	const int32 P = Place;
	const bool bA = bAux;
	OnAct = FSimpleDelegate::CreateLambda([P, bA]
	{
		if (bA)
		{
			PersonalUIShortcutBars::AuxUse(P, TEXT("click"));
		}
		else
		{
			PersonalUIShortcutBars::Use(P, TEXT("click"));
		}
	});
}

PersonalUIShortcuts::FSlot SPersonalUIShortcutSlot::GetSlot() const
{
	using PersonalUIShortcuts::FSlot;
	if (!bAux)
	{
		return PersonalUIShortcutBars::Book().Shown(Place);
	}
	FSlot S;
	const int32 Guid = PersonalUIShortcutBars::AuxItem(Place);
	if (Guid)
	{
		S.Kind = PersonalUIShortcuts::EKind::Item;
		S.Guid = Guid;
		FACEWorldObject Obj;
		if (UACEClientSubsystem* C = PersonalUIShortcutBars::Client(); C && C->GetWorldObject(Guid, Obj))
		{
			S.Name = Obj.Name;
		}
	}
	return S;
}

bool SPersonalUIShortcutSlot::IsFilled() const
{
	return bAux ? PersonalUIShortcutBars::AuxItem(Place) != 0 : !PersonalUIShortcutBars::Book().Shown(Place).IsEmpty();
}

bool SPersonalUIShortcutSlot::IsHiddenBlank() const
{
	if (bAux || !PersonalUIShortcutBars::HideBlankSlots())
	{
		return false;
	}
	const FPersonalUIDesk& Desk = PersonalUIWindows::Desk();
	if (!Desk.IsOpen(PersonalUIShortcutBars::MainId) || Desk.IsChromeShown(PersonalUIShortcutBars::MainId))
	{
		return false;
	}
	if (PersonalUIShortcutBarsWidgets::IsDragging() || PersonalUIBackpack::IsDragging() || PersonalUISpells::IsDragging())
	{
		return false;
	}
	return !IsFilled();
}

bool SPersonalUIShortcutSlot::IsItemMarked(int32 Guid)
{
	if (Guid == 0)
	{
		return false;
	}
	FACEWorldObject Obj;
	UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	const bool bKnown = C && C->GetWorldObject(Guid, Obj);
	return PersonalUIBackpack::IsItemShownProtectedAt(Guid, bKnown ? Obj.ContainerId : 0, bKnown && Obj.WielderId != 0);
}

namespace
{
	int32 GMarkUpdates = 0;
}

bool SPersonalUIShortcutSlot::IsItemMarkedCached(FMarkCache& Cache, int32 Guid)
{
	// Before: every paint read the world object and searched the Backpack's snapshot for the item. Now a few numbers are compared: the
	// client's inventory revision grows when an item of the player's moves, is worn or changes; the snapshot and the protection have theirs.
	const UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
	const TSharedPtr<FACESession> Session = C ? C->GetSession() : nullptr;
	const uint64 Inventory = Session ? Session->GetInventoryDataRevision() : 0;
	const uint64 Snapshot = PersonalUIBackpack::SnapshotRevision();
	const uint64 Protection = PersonalUIBackpack::OpenPacks().GetProtectionRevision();
	if (Cache.Guid != Guid || Cache.Inventory != Inventory || Cache.Snapshot != Snapshot || Cache.Protection != Protection)
	{
		Cache.Guid = Guid;
		Cache.Inventory = Inventory;
		Cache.Snapshot = Snapshot;
		Cache.Protection = Protection;
		Cache.bMarked = IsItemMarked(Guid);
		++GMarkUpdates;
	}
	return Cache.bMarked;
}

int32 SPersonalUIShortcutSlot::MarkUpdatesForTests()
{
	return GMarkUpdates;
}

FName SPersonalUIShortcutSlot::GetPieceName() const
{
	return SPersonalUIItemSlot::PieceName(IsFilled() ? EPersonalUISlotKind::Filled : EPersonalUISlotKind::Empty, GetLook());
}

FString SPersonalUIShortcutSlot::GetKeyLabel() const
{
	if (!PersonalUIShortcutBars::ShowKeyLabels())
	{
		return FString();
	}
	return PersonalUIShortcutBars::KeyLabelFor(bAux ? PersonalUIShortcutBars::AuxCommand(Place) : PersonalUIShortcutBars::SlotCommand(Place));
}

FIntRect SPersonalUIShortcutSlot::KeyBoxPx() const
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	const FString Label = GetKeyLabel();
	if (Label.IsEmpty())
	{
		return FIntRect();
	}
	const int32 Step = GetPercent();
	const FIntPoint Size = PersonalUIPaint::SizePx(GetCachedGeometry());
	const int32 W = FMath::CeilToInt(Measure(Label, PxFont(Spec(true, 10.f, 12.f), Step)).X) + 2 * Css(PersonalUIShortcutBarsWidgets::KeyPadCss, Step);
	const int32 In = Css(PersonalUIShortcutBarsWidgets::KeyInsetCss, Step);
	const int32 H = Css(PersonalUIShortcutBarsWidgets::KeyBoxHeightCss, Step);
	const int32 Right = (Size.X > 0 ? Size.X : PersonalUISlotGrid::SlotPx(Step, !bAux)) - In;
	return FIntRect(Right - W, In, Right, In + H);
}

FString SPersonalUIShortcutSlot::GetCountText() const
{
	using PersonalUIShortcuts::EKind;
	if (bAux)
	{
		FACEWorldObject Obj;
		UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
		const int32 Guid = PersonalUIShortcutBars::AuxItem(Place);
		if (const int32 TestStack = PersonalUIShortcutBars::AuxStackForTests(Guid); TestStack >= 0)
		{
			return TestStack > 1 ? FString::FromInt(TestStack) : FString();
		}
		return Guid && C && C->GetWorldObject(Guid, Obj) && Obj.StackSize > 1 ? FString::FromInt(Obj.StackSize) : FString();
	}
	if (const int32 Uses = GetUsesLeft(); Uses >= 0)
	{
		return FString::FromInt(Uses);
	}
	const PersonalUIShortcuts::FSlot S = GetSlot();
	// Package check (gvbz, 2026-12-12): a count only for an item that stacks; a caster or a weapon has none, carried or not.
	if (S.Kind != EKind::Item || !S.Stacks())
	{
		return FString();
	}
	return FString::Printf(TEXT("%lld"), PersonalUIShortcutBars::Ready(S).Count);
}

int32 SPersonalUIShortcutSlot::GetUsesLeft() const
{
	// Fixes after build 4b: an item with a count of uses shows its uses left (read in the 0.15 s pass), or the test uses on its place.
	return bAux ? -1 : PersonalUIShortcutBars::UsesShownAt(Place);
}

bool SPersonalUIShortcutSlot::IsReadyLook() const
{
	if (bAux)
	{
		return true;
	}
	const PersonalUIShortcuts::FSlot S = GetSlot();
	return S.IsEmpty() || PersonalUIShortcutBars::Ready(S).bReady;
}

namespace
{
	int32 GCoverTexts = 0;
}

int32 SPersonalUIShortcutSlot::CooldownSeconds() const
{
	if (bAux)
	{
		return 0;
	}
	const double End = PersonalUIShortcutBars::CooldownEndAt(Place);
	return End > 0.0 ? PersonalUIShortcutBars::CooldownSecondsLeft(End, PersonalUIShortcutBars::ClockNow()) : 0;
}

int32 SPersonalUIShortcutSlot::CoverTextsMadeForTests()
{
	return GCoverTexts;
}

bool SPersonalUIShortcutSlot::IsChangerMarked() const
{
	if (bAux)
	{
		return false;
	}
	const PersonalUIShortcuts::FSlot& S = PersonalUIShortcutBars::Book().Shown(Place);
	return S.Kind == PersonalUIShortcuts::EKind::Changer && S.Element == PersonalUIShortcutBars::PageElement();
}

bool SPersonalUIShortcutSlot::MacroShade(FLinearColor& Out) const
{
	if (bAux)
	{
		return false;
	}
	const FLinearColor Red = FLinearColor::FromSRGBColor(FColor(0xD7, 0x32, 0x28)).CopyWithNewOpacity(.45f);
	// An attack slot out of range of the selected enemy: the same red, steady (the flag from the 0.15 s pass).
	if (PersonalUIShortcutBars::IsRangeOutAt(Place))
	{
		Out = Red;
		return true;
	}
	if (PersonalUIShortcutBars::StopFlashPlace() == Place || (bStoppedOnPress && !bDragging && GetPress().IsHeld()))
	{
		Out = Red;
		return true;
	}
	// No macro running: one test, nothing more.
	if (!PersonalUIShortcutBars::IsSlotRunning() || PersonalUIShortcutBars::RunningSlotPlace() != Place)
	{
		return false;
	}
	if (!bDragging && GetLook() == EPersonalUIPressLook::Held)
	{
		// Pressed: red while the button is held on it; the release on it stops the macro.
		Out = Red;
		return true;
	}
	Out = FLinearColor::FromSRGBColor(FColor(0x3C, 0xC8, 0x50));
	Out.A = PersonalUIShortcutBars::MacroShadeAlpha(FPlatformTime::Seconds());
	return true;
}

FString SPersonalUIShortcutSlot::TipTitle() const
{
	const PersonalUIShortcuts::FSlot S = GetSlot();
	return S.Title();
}

TArray<FString> SPersonalUIShortcutSlot::TipLines() const
{
	TArray<FString> Lines;
	const FKey Command = bAux ? PersonalUIShortcutBars::AuxCommand(Place) : PersonalUIShortcutBars::SlotCommand(Place);
	FString Key;
	for (const int32 Slot : {0, 1, 2})
	{
		const FInputChord Chord = ACEInputBindings::Get(Command, Slot);
		if (Chord.Key.IsValid())
		{
			Key = PersonalUIKeybinds::KeyText(Chord, ACEInputBindings::GetControllerModifiers(Command, Slot));
			break;
		}
	}
	Lines.Add(Key.IsEmpty() ? TEXT("No key") : TEXT("Key: ") + Key);
	if (!IsFilled())
	{
		Lines.Add(bAux ? TEXT("Drag an item here.") : TEXT("Drag an item or a spell here."));
		return Lines;
	}
	if (!bAux)
	{
		const PersonalUIShortcuts::FSlot S = GetSlot();
		const PersonalUIShortcutBars::FReady R = PersonalUIShortcutBars::Ready(S);
		if (!R.bReady && !R.Reason.IsEmpty())
		{
			Lines.Add(R.Reason);
		}
		if (S.Kind == PersonalUIShortcuts::EKind::Macro)
		{
			TArray<FString> MacroLines;
			S.MacroText.ParseIntoArrayLines(MacroLines, true);
			Lines.Add(FString::Printf(TEXT("Macro: %d %s"), MacroLines.Num(), MacroLines.Num() == 1 ? TEXT("line") : TEXT("lines")));
		}
	}
	return Lines;
}

void SPersonalUIShortcutSlot::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SPersonalUIPressable::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// The tooltip after half a second over the slot (none while dragging or with a menu, none on a hidden blank slot).
	if (HoverSince >= 0.0 && !bDragging && !IsHiddenBlank() && !GetPress().IsHeld() && InCurrentTime - HoverSince > .5)
	{
		HoverSince = -1.0;
		if (const TSharedPtr<SPersonalUIShortcutBar> B = Bar.Pin(); B && !B->GetMenu() && !PersonalUIShortcutBarsWidgets::IsDragging())
		{
			B->ShowTip(*this, LastCursor);
		}
	}
}

void SPersonalUIShortcutSlot::OnMouseEnter(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	SPersonalUIPressable::OnMouseEnter(MyGeometry, MouseEvent);
	HoverSince = FPlatformTime::Seconds();
	LastCursor = MouseEvent.GetScreenSpacePosition();
	// Fix round B: a pending use's cursor shows whether the slot's item fits (the item a use of the slot takes).
	const TWeakPtr<SPersonalUIShortcutSlot> Weak = SharedThis(this);
	PersonalUIBackpack::NoteHover([Weak](int32& OutItem)
	{
		const TSharedPtr<SPersonalUIShortcutSlot> Slot = Weak.Pin();
		if (!Slot || !Slot->IsHovered())
		{
			return false;
		}
		const PersonalUIShortcuts::FSlot S = Slot->GetSlot();
		OutItem = S.Kind == PersonalUIShortcuts::EKind::Item ? PersonalUIShortcutBars::Ready(S).Guid : 0;
		return OutItem != 0;
	});
}

void SPersonalUIShortcutSlot::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SPersonalUIPressable::OnMouseLeave(MouseEvent);
	HoverSince = -1.0;
	// A card held with Shift stays when the pointer leaves its slot.
	if (const TSharedPtr<SPersonalUIShortcutBar> B = Bar.Pin(); B && !PersonalUIHoverCard::KeepOnLeave(B->GetAnchor(), AsShared()))
	{
		B->CloseTip();
	}
}

int32 SPersonalUIShortcutSlot::GetPercent() const
{
	const TSharedPtr<SPersonalUIShortcutBar> B = Bar.Pin();
	return B ? B->GetPercent() : PersonalUIScale::Step();
}

FReply SPersonalUIShortcutSlot::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// The Auxiliary Menu with Quick-show held: it moves from anywhere, its slots included, as the vitals.
	if (bAux && PersonalUIWindows::Desk().Options.bQuickShow)
	{
		return FReply::Unhandled();
	}
	HoverSince = -1.0;
	if (const TSharedPtr<SPersonalUIShortcutBar> B = Bar.Pin())
	{
		B->CloseTip();
	}
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		bRightDown = true;
		return FReply::Handled();
	}
	bDragging = false;
	PressAbs = MouseEvent.GetScreenSpacePosition();
	// After-merge build 4a (gvbz, 2026-12-02): a press on the running macro's slot stops it at once, whether or not the press becomes a drag.
	bStoppedOnPress = false;
	// Automation build 3: a running Buff Sequence's slot the same way (one test while nothing runs).
	if (!bAux && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && PersonalUIShortcutBars::IsSlotRunning() && PersonalUIShortcutBars::RunningSlotPlace() == Place)
	{
		PersonalUIShortcutBars::StopRunningSlot(TEXT("its slot, press"));
		bStoppedOnPress = true;
	}
	return SPersonalUIPressable::OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUIShortcutSlot::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SPersonalUIShortcutSlot::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	LastCursor = MouseEvent.GetScreenSpacePosition();
	if (bDragging)
	{
		Drag().Pointer = MouseEvent.GetScreenSpacePosition();
		return FReply::Handled();
	}
	FReply Reply = SPersonalUIPressable::OnMouseMove(MyGeometry, MouseEvent);
	// After-merge build 3: Disable Dragging: no drag starts from a Shortcut Menu slot (the press stays a press). After-merge build 4a: a
	// press that stopped the running macro drags on as from any slot; with Disable Dragging nothing else happens.
	const bool bNoDrag = !bAux && PersonalUIShortcutBars::DisableDragging();
	if (!bNoDrag && GetPress().IsHeld() && IsFilled() && FVector2D::Distance(MouseEvent.GetScreenSpacePosition(), PressAbs) > SPersonalUIItemSlot::DragThresholdPx())
	{
		// The press becomes a drag (it does not act on release); the slot keeps the mouse until the release.
		bDragging = true;
		FDrag& D = Drag();
		D.bActive = true;
		D.bAux = bAux;
		D.From = Place;
		D.Slot = GetSlot();
		D.AuxItem = bAux ? PersonalUIShortcutBars::AuxItem(Place) : 0;
		D.Pointer = MouseEvent.GetScreenSpacePosition();
		D.Percent = GetPercent();
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("drag from %s %d '%s'"), bAux ? TEXT("auxiliary slot") : TEXT("place"), Place + 1, *D.Slot.Title()));
		return FReply::Handled();
	}
	return Reply;
}

void SPersonalUIShortcutSlot::EndDrag(FVector2D Absolute)
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	bDragging = false;
	CancelPress();
	FDrag D = Drag();
	Drag() = FDrag();
	if (!D.bActive)
	{
		return;
	}
	int32 To = INDEX_NONE;
	const FString Over = PersonalUIShortcutBars::BarAt(Absolute, To);
	const FString Mine = bAux ? PersonalUIShortcutBars::AuxId : PersonalUIShortcutBars::MainId;
	if (Over == Mine)
	{
		// On its own bar: a slot swaps (keys stay with their places); the bar's ground does nothing.
		if (To != INDEX_NONE && To != D.From)
		{
			if (bAux)
			{
				PersonalUIShortcutBars::AuxAdd(To, D.AuxItem, D.From, TEXT("drag"));
			}
			else
			{
				PersonalUIShortcutBars::SwapPlaces(D.From, To, TEXT("drag"));
			}
		}
		return;
	}
	if (!Over.IsEmpty())
	{
		// On the other bar: nothing (the main bar's slots are its own; the auxiliary bar takes items from the Backpack).
		PersonalUIShortcutBars::Log(TEXT("drag let go on the other bar: nothing"));
		return;
	}
	// Out of the bar: cleared.
	if (bAux)
	{
		PersonalUIShortcutBars::AuxRemove(D.From, TEXT("drag out"));
	}
	else
	{
		PersonalUIShortcutBars::Clear(D.From, TEXT("drag out"));
	}
}

FReply SPersonalUIShortcutSlot::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		const bool bWasDown = bRightDown;
		bRightDown = false;
		if (bWasDown && MyGeometry.IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
		{
			if (const TSharedPtr<SPersonalUIShortcutBar> B = Bar.Pin())
			{
				B->OpenMenu(Place, MouseEvent.GetScreenSpacePosition());
			}
		}
		return FReply::Handled();
	}
	if (bStoppedOnPress && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		// After-merge build 4a: the press stopped the macro; its release does not start it again (a drag still ends below).
		bStoppedOnPress = false;
		if (!bDragging)
		{
			CancelPress();
		}
	}
	if (bDragging && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		EndDrag(MouseEvent.GetScreenSpacePosition());
		FReply Reply = FReply::Handled();
		if (HasMouseCapture())
		{
			Reply.ReleaseMouseCapture();
		}
		return Reply;
	}
	return SPersonalUIPressable::OnMouseButtonUp(MyGeometry, MouseEvent);
}

void SPersonalUIShortcutSlot::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	bStoppedOnPress = false;
	if (bDragging)
	{
		// The capture went elsewhere before the release: the drag ends with no change.
		bDragging = false;
		PersonalUIShortcutBarsWidgetsData::Drag() = PersonalUIShortcutBarsWidgetsData::FDrag();
	}
	SPersonalUIPressable::OnMouseCaptureLost(CaptureLostEvent);
}

int32 SPersonalUIShortcutSlot::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	// After-merge build 3: Hide Blank Slots: a hidden blank slot draws nothing (no ground, line, key label or hover look).
	if (IsHiddenBlank())
	{
		return LayerId;
	}
	const int32 Step = GetPercent();
	const FIntPoint Size = PersonalUIPaint::SizePx(AllottedGeometry);
	const FIntRect Whole(0, 0, Size.X, Size.Y);
	// After-merge build 3: a Shortcut Menu slot is drawn inside its line (the ground, its looks and what it holds), the line over it.
	const bool bLine = !bAux;
	const int32 LineW = bLine ? PersonalUIShortcutBarsWidgets::SlotLineWidthPx(Step) : 0;
	if (bLine)
	{
		const FIntRect In = Inset(Whole, LineW);
		OutDrawElements.PushClip(FSlateClippingZone(PersonalUIPaint::Px(AllottedGeometry, float(In.Min.X), float(In.Min.Y), float(In.Width()), float(In.Height()))));
	}
	PaintPiece(OutDrawElements, LayerId, AllottedGeometry, GetPieceName(), Whole, Step);
	// After-merge build 4a: the changer of the page's element has the orange square: slot_protected's orange (#FF9A2E), 2 css px, just
	// inside the slot line (the piece's own ring lies on the slot's outer pixels, which the line covers).
	if (IsChangerMarked())
	{
		Ring(OutDrawElements, LayerId, AllottedGeometry, Inset(Whole, LineW), FMath::Max(1, Css(2.f, Step)), FLinearColor::FromSRGBColor(FColor(255, 154, 46)));
	}
	const PersonalUIShortcuts::FSlot S = GetSlot();
	if (S.IsEmpty())
	{
		// An empty slot shows its key only.
	}
	else
	{
		const bool bReady = IsReadyLook();
		const ESlateDrawEffect Effect = bReady ? ESlateDrawEffect::None : ESlateDrawEffect::DisabledEffect;
		const FLinearColor Tint = bReady ? FLinearColor::White : FLinearColor(.36f, .36f, .36f, 1.f);
		const int32 Down = GetLook() == EPersonalUIPressLook::Held ? Css(1.f, Step) : 0;
		if (S.Kind == PersonalUIShortcuts::EKind::Melee || S.Kind == PersonalUIShortcuts::EKind::Missile)
		{
			// The letter over the range shade (LayerId + 2), under the key label.
			PaintAttack(OutDrawElements, LayerId + 1, AllottedGeometry, FIntRect(0, Down, Size.X, Size.Y + Down), S, Step, Tint, Effect, LayerId + 3);
		}
		else
		{
			// Fixes after build 4b: an essence's symbol without its level (the item's overlay), in the Shortcut Menu only.
			const PersonalUIShortcutBarsWidgets::FIcons I = bAux ? PersonalUIShortcutBarsWidgets::IconsForItem(S.Guid)
				: S.Kind == PersonalUIShortcuts::EKind::Item && PersonalUIShortcutBars::IsEssenceShownAt(Place) ? PersonalUIShortcutBarsWidgets::IconsWithoutOverlay(S)
				: PersonalUIShortcutBarsWidgets::IconsFor(S);
			const FIntRect In = Inset(Whole, Css(I.bSpell ? 3.f : 2.f, Step));
			for (const FSlateBrush* B : {I.Under, I.Icon})
			{
				if (B)
				{
					FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, PersonalUIPaint::Px(AllottedGeometry, float(In.Min.X), float(In.Min.Y + Down), float(In.Width()), float(In.Height())),
						B, Effect, B->GetTint(InWidgetStyle) * Tint);
				}
			}
			if (S.Kind == PersonalUIShortcuts::EKind::Wand && !I.Icon)
			{
				PaintWand(OutDrawElements, LayerId + 1, AllottedGeometry, FIntRect(0, Down, Size.X, Size.Y + Down), Tint);
			}
			// After-merge build 1 (gvbz, 2026-12-01): a protected item shows the protection mark at the icon's bottom left, under the count.
			if (S.Kind == PersonalUIShortcuts::EKind::Item && IsItemMarkedCached(Mark, S.Guid))
			{
				const FIntRect M = SPersonalUIItemSlot::MarkRectPx(Size, Step, Down);
				PaintPiece(OutDrawElements, LayerId + 2, AllottedGeometry, TEXT("mark_protected"), M, Step);
			}
		}
		// After-merge build 4b: an essence's marks over the icon, under the key label: the turning arrow at the icon's top left (red in peace
		// mode), the spirit at its bottom left. Fixes after build 4b: no blocked symbol at 0 uses; the red 0 at the bottom right says it.
		if (!bAux)
		{
			const PersonalUIShortcutBars::FEssenceMarks EM = PersonalUIShortcutBars::EssenceMarksAt(Place);
			if (EM.Any())
			{
				const int32 Edge = Css(2.f, Step);
				if (EM.bCast || EM.bPaused)
				{
					const FName Piece = EM.bPaused ? FName(TEXT("mark_autocast_paused")) : FName(TEXT("mark_autocast"));
					const FIntPoint P = PieceSizeAt(Piece, Step);
					const FIntPoint At(Edge, Edge + Down);
					PaintPiece(OutDrawElements, LayerId + 2, AllottedGeometry, Piece, FIntRect(At, At + P), Step);
				}
				if (EM.bFill)
				{
					const FIntPoint P = PieceSizeAt(TEXT("mark_spirit"), Step);
					const FIntPoint At(Edge, Size.Y - Edge - P.Y + Down);
					PaintPiece(OutDrawElements, LayerId + 2, AllottedGeometry, TEXT("mark_spirit"), FIntRect(At, At + P), Step);
				}
				if (EM.bIdle)
				{
					// Automation build 3 changes: Buff While Idle's standing figure, 3 css px above the slot's bottom line, over the icon;
					// always green (no tint with a slot that is not available). Second changes: its left edge on the Autocast arrow's
					// left edge as drawn (IdleMarkAtPx).
					const FIntPoint P = PieceSizeAt(TEXT("mark_buff_idle"), Step);
					const FIntPoint At = PersonalUIShortcutBarsWidgets::IdleMarkAtPx(Size, P, LineW, Step) + FIntPoint(0, Down);
					PaintPiece(OutDrawElements, LayerId + 2, AllottedGeometry, TEXT("mark_buff_idle"), FIntRect(At, At + P), Step);
				}
			}
		}
		// Fixes after build 3: the running macro's shade over the whole slot inside its line (the clip), above the icon, under the key.
		if (FLinearColor Shade; MacroShade(Shade))
		{
			Fill(OutDrawElements, LayerId + 2, AllottedGeometry, Whole, Shade);
		}
		// After-merge build 4a, Cooldown Timers: a grey cover over the symbol inside the line, the whole seconds left centered on it (by
		// their ink, in the meter text's face), under the key label. Per frame one subtraction and the drawing; the text is made again
		// only when the whole seconds change.
		if (const int32 Secs = CooldownSeconds(); Secs > 0)
		{
			Fill(OutDrawElements, LayerId + 3, AllottedGeometry, Whole, FLinearColor::FromSRGBColor(FColor(40, 40, 40)).CopyWithNewOpacity(.72f));
			if (Cover.Seconds != Secs || Cover.Percent != Step)
			{
				Cover.Seconds = Secs;
				Cover.Percent = Step;
				Cover.Text = FString::FromInt(Secs);
				Cover.Ink = GlyphInkPx(Cover.Text, PersonalUIFonts::Count(), Step);
				++GCoverTexts;
			}
			const FSlateFontInfo F = PxFont(PersonalUIFonts::Count(), Step);
			const int32 X = (Size.X - Cover.Ink.Width()) / 2 - Cover.Ink.Min.X, Y = (Size.Y - Cover.Ink.Height()) / 2 - Cover.Ink.Min.Y;
			Text(OutDrawElements, LayerId + 3, AllottedGeometry, Cover.Text, F, X + 1, Y + 1, FLinearColor::Black);
			Text(OutDrawElements, LayerId + 4, AllottedGeometry, Cover.Text, F, X, Y, PersonalUIText::Ink());
		}
		// The target's effect timer on a spell (Show Target Effect Timers): a blue shade draining from the top, and the seconds.
		if (!bAux && S.Kind == PersonalUIShortcuts::EKind::Spell && PersonalUIShortcutBars::ShowTargetTimers())
		{
			UACEClientSubsystem* C = PersonalUIShortcutBars::Client();
			const UGameInstance* GI = C ? C->GetGameInstance() : nullptr;
			const UACEPluginSubsystem* Plugins = GI ? GI->GetSubsystem<UACEPluginSubsystem>() : nullptr;
			double Remaining = 0.0, Duration = 0.0;
			if (Plugins && Plugins->GetTargetEffectTimer(C->GetSelectedObject().Guid, S.Spell, Remaining, Duration) && Remaining > 0.0 && Duration > 0.0)
			{
				const float Share = float(FMath::Clamp(Remaining / Duration, 0.0, 1.0));
				const int32 H = FMath::RoundToInt(Size.Y * Share);
				Fill(OutDrawElements, LayerId + 2, AllottedGeometry, FIntRect(0, Size.Y - H, Size.X, Size.Y), FLinearColor(.12f, .2f, .3f, .55f));
				const int32 Secs = FMath::CeilToInt(Remaining);
				const FString Label = Secs >= 60 ? FString::Printf(TEXT("%d:%02d"), Secs / 60, Secs % 60) : FString::FromInt(Secs);
				const FSlateFontInfo F = PxFont(Spec(true, 12.f, 13.f), Step);
				const FVector2D M = Measure(Label, F);
				const int32 X = (Size.X - FMath::CeilToInt(M.X)) / 2, Y = FMath::Max(Css(13.f, Step), (Size.Y - FMath::CeilToInt(M.Y)) / 2);
				Text(OutDrawElements, LayerId + 3, AllottedGeometry, Label, F, X + 1, Y + 1, FLinearColor::Black);
				Text(OutDrawElements, LayerId + 4, AllottedGeometry, Label, F, X, Y, FLinearColor::White);
			}
		}
		// The count at the bottom right, as the pack slots show a stack (white; grey when none is carried). Fixes after build 4b: the uses
		// left in its place for an item with a count of uses, white from 5, the burden bar's yellow at 2 to 4 and its red at 1 and 0.
		const int32 Uses = GetUsesLeft();
		const FString Count = GetCountText();
		if (!Count.IsEmpty())
		{
			const FSlateFontInfo F = PxFont(PersonalUIFonts::Count(), Step);
			const FVector2D M = Measure(Count, F);
			const int32 X = Size.X - Css(4.f, Step) - FMath::CeilToInt(M.X);
			const int32 Y = Size.Y - Css(2.f, Step) - Css(13.f, Step);
			const FLinearColor Ink = Uses >= 0 ? PersonalUIShortcutBars::UsesInk(Uses) : Count == TEXT("0") ? PersonalUIText::InkMuted() : PersonalUIText::Ink();
			Text(OutDrawElements, LayerId + 5, AllottedGeometry, Count, F, X + 1, Y + Down + 1, FLinearColor::Black);
			Text(OutDrawElements, LayerId + 6, AllottedGeometry, Count, F, X, Y + Down, Ink);
		}
	}
	// The key at the top right: bold 10/12 gold-300 on black at 80%, 12 css px high, 3 in from the slot's edge.
	const FString Label = GetKeyLabel();
	if (!Label.IsEmpty())
	{
		const FSlateFontInfo F = PxFont(Spec(true, 10.f, 12.f), Step);
		const FVector2D M = Measure(Label, F);
		const int32 Pad = Css(PersonalUIShortcutBarsWidgets::KeyPadCss, Step);
		const int32 In = Css(PersonalUIShortcutBarsWidgets::KeyInsetCss, Step);
		const int32 H = Css(PersonalUIShortcutBarsWidgets::KeyBoxHeightCss, Step);
		const int32 W = FMath::CeilToInt(M.X) + 2 * Pad;
		const FIntRect Box(Size.X - In - W, In, Size.X - In, In + H);
		Fill(OutDrawElements, LayerId + 7, AllottedGeometry, Box, FLinearColor(0.f, 0.f, 0.f, .8f));
		Text(OutDrawElements, LayerId + 8, AllottedGeometry, Label, F, Box.Min.X + Pad, Box.Min.Y + (H - FMath::RoundToInt(M.Y)) / 2, Gold300());
	}
	if (bLine)
	{
		OutDrawElements.PopClip();
		if (const FSlateBrush* Line = PersonalUIShortcutBarsWidgets::SlotLineBrush(Size.X, Step); Line && Size.X == Size.Y)
		{
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 9, PersonalUIPaint::Px(AllottedGeometry, 0.f, 0.f, float(Size.X), float(Size.Y)), Line, ESlateDrawEffect::None,
				PersonalUIPaint::ThinLine());
		}
		return LayerId + 10;
	}
	return LayerId + 9;
}

// ---------------------------------------------------------------------------------------------------------------------------
// The bar

SPersonalUIShortcutBar::~SPersonalUIShortcutBar()
{
}

void SPersonalUIShortcutBar::Construct(const FArguments& InArgs)
{
	bAux = InArgs._bAux;
	WindowId = bAux ? PersonalUIShortcutBars::AuxId : PersonalUIShortcutBars::MainId;
	ForceButtonLook = InArgs._ForceButtonLook;
	SetVisibility(InArgs._Visibility);
	Build();
}

TSharedPtr<SPersonalUIShortcutBar> SPersonalUIShortcutBar::FindIn(const TSharedPtr<SWidget>& Content)
{
	static const FName Type(TEXT("SPersonalUIShortcutBar"));
	return Content && Content->GetType() == Type ? StaticCastSharedPtr<SPersonalUIShortcutBar>(Content) : nullptr;
}

bool SPersonalUIShortcutBar::IsChromeShown() const
{
	// The Auxiliary Menu has no pinned state: always its line and ground.
	return bAux || !PersonalUIWindows::Desk().IsOpen(WindowId) || PersonalUIWindows::Desk().IsChromeShown(WindowId);
}

int32 SPersonalUIShortcutBar::PercentNow() const
{
	// The Shortcut Menu at its own scale; the Auxiliary Menu at Interface Scale.
	return bAux ? PersonalUIScale::Step() : PersonalUIShortcutBars::MenuPercent();
}

void SPersonalUIShortcutBar::Build()
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	const int32 Step = PercentNow();
	const int32 Rows = PersonalUIShortcutBars::Rows();
	BuiltStep = PersonalUIScale::Step();
	BuiltPercent = Step;
	BuiltRows = Rows;
	L = PersonalUIShortcutBarsWidgets::Layout(Step, bAux, Rows);
	const TWeakPtr<SPersonalUIShortcutBar> Weak = SharedThis(this);
	auto Chrome = [Weak](EVisibility Shown) -> TAttribute<EVisibility>
	{
		return TAttribute<EVisibility>::CreateLambda([Weak, Shown]
		{
			const TSharedPtr<SPersonalUIShortcutBar> B = Weak.Pin();
			return B && B->IsChromeShown() ? Shown : EVisibility::Collapsed;
		});
	};
	SAssignNew(Canvas, SPersonalUIPxCanvas);
	Canvas->SetSizePx(L.Size);
	HeadSpaceBox.Reset();
	PinButton.Reset();
	CloseButton.Reset();
	SmallerButton.Reset();
	LargerButton.Reset();
	ClearPageButton.Reset();
	if (!bAux)
	{
		// HUD sizes (2026-11-29, ShortcutMenu_title.png): no name in the head. Its empty part is an empty box that takes no press, so a press
		// there is the frame's (the move band: the windows' rule); the run finds the part by it (where head).
		HeadSpaceBox = SNew(SBox).Visibility(Chrome(EVisibility::HitTestInvisible));
		Canvas->Add(HeadSpaceBox.ToSharedRef(), L.HeadSpace);
		// -, + and Pin: the Shortcut Menu's own scale (80% to 200%, 10 a click) and its pinned state.
		const FString Id = WindowId;
		using EHead = SPersonalUIShortcutHeadButton::EKind;
		// Clear Page asks first, then clears the page shown.
		SAssignNew(ClearPageButton, SPersonalUIShortcutHeadButton).Kind(EHead::ClearPage).Percent(Step).Bar(Weak).ForceLook(ForceButtonLook)
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIShortcutBars::AskClearPage(TEXT("Clear Page")); }));
		SAssignNew(SmallerButton, SPersonalUIShortcutHeadButton).Kind(EHead::Smaller).Percent(Step).Bar(Weak).ForceLook(ForceButtonLook)
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIShortcutBars::StepMenuScale(-1, TEXT("click")); }));
		SAssignNew(LargerButton, SPersonalUIShortcutHeadButton).Kind(EHead::Larger).Percent(Step).Bar(Weak).ForceLook(ForceButtonLook)
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIShortcutBars::StepMenuScale(1, TEXT("click")); }));
		SAssignNew(PinButton, SPersonalUIShortcutHeadButton).Kind(EHead::Pin).Percent(Step).Bar(Weak).ForceLook(ForceButtonLook)
			.OnClicked(FSimpleDelegate::CreateLambda([Id] { PersonalUIWindows::SetPinned(Id, !PersonalUIWindows::Desk().IsPinned(Id)); }));
		// After-merge build 3: Close hides the menu (its state kept per character); it shows again by the gem or Toggle Shortcut Menu.
		SAssignNew(CloseButton, SPersonalUIShortcutHeadButton).Kind(EHead::Close).Percent(Step).Bar(Weak).ForceLook(ForceButtonLook)
			.OnClicked(FSimpleDelegate::CreateLambda([] { PersonalUIShortcutBars::SetMenuShown(false, TEXT("Close")); }));
		for (const TSharedPtr<SPersonalUIShortcutHeadButton>& B : {ClearPageButton, SmallerButton, LargerButton, PinButton, CloseButton})
		{
			B->SetVisibility(Chrome(EVisibility::Visible));
		}
		Canvas->Add(ClearPageButton.ToSharedRef(), L.ClearPage);
		Canvas->Add(SmallerButton.ToSharedRef(), L.Smaller);
		Canvas->Add(LargerButton.ToSharedRef(), L.Larger);
		Canvas->Add(PinButton.ToSharedRef(), L.Pin);
		Canvas->Add(CloseButton.ToSharedRef(), L.Close);
	}
	// With the chrome the whole window takes presses (Blocker below). After-merge build 3: pinned, only the page column and the slot area
	// (each slot with the gap to its right and below it; since the fixes after build 3 the gap between the column and the slots too) take
	// them; a press in the unseen band around them goes to the world.
	// Package check (gvbz, 2026-12-12): the main menu's slots and page arrows are in their blocker, not over it. The world asks for a blocker
	// on the path of widgets under the pointer (IsMouseOverBlockingUI), and a slot over a blocker has none on its path: pinned, what is
	// behind a slot showed its tooltip. A cell has its own canvas, so the slot keeps its pixels.
	ColumnBlocker.Reset();
	CellBlockers.Reset();
	TSharedPtr<SPersonalUIPxCanvas> ColumnCanvas;
	FIntPoint ColumnMin = FIntPoint::ZeroValue;
	TArray<TSharedRef<SPersonalUIPxCanvas>> CellCanvases;
	if (!bAux)
	{
		// Fixes after build 3: the column with the 4 css px between it and the slots (pinned, a press there stays with the menu).
		const FIntRect ColumnRect(L.Column.Min.X, FMath::Min(L.Column.Min.Y, L.SlotArea.Min.Y), L.SlotArea.Min.X, FMath::Max(L.Column.Max.Y, L.SlotArea.Max.Y));
		SAssignNew(ColumnCanvas, SPersonalUIPxCanvas);
		ColumnCanvas->SetSizePx(ColumnRect.Size());
		ColumnMin = ColumnRect.Min;
		ColumnBlocker = PersonalUIHit::Blocker(ColumnCanvas.ToSharedRef());
		Canvas->Add(ColumnBlocker.ToSharedRef(), ColumnRect);
	}
	for (int32 I = 0; I < L.Slots.Num(); ++I)
	{
		const FIntRect& S = L.Slots[I];
		const int32 Gap = PersonalUISlotGrid::GapPx(Step, !bAux);
		const FIntRect Cell(S.Min, FIntPoint(FMath::Min(S.Max.X + Gap, L.SlotArea.Max.X), FMath::Min(S.Max.Y + Gap, L.SlotArea.Max.Y)));
		TSharedRef<SPersonalUIPxCanvas> CellCanvas = SNew(SPersonalUIPxCanvas);
		CellCanvas->SetSizePx(Cell.Size());
		CellCanvases.Add(CellCanvas);
		TSharedRef<SWidget> CellBlocker = PersonalUIHit::Blocker(CellCanvas);
		CellBlockers.Add(CellBlocker);
		Canvas->Add(CellBlocker, Cell);
	}
	// (The slots are added below; a hidden blank slot and its cell take no press: it goes to the world.)
	Arrows.Reset();
	NumberBox.Reset();
	if (!bAux)
	{
		const bool bOneRow = Rows == 1;
		for (int32 I = 0; I < 2; ++I)
		{
			const int32 Direction = bOneRow ? (I == 0 ? 2 : 3) : (I == 0 ? 0 : 1);
			TSharedRef<SPersonalUIShortcutArrow> A = SNew(SPersonalUIShortcutArrow).Direction(Direction).Percent(Step).ForceLook(ForceButtonLook);
			Arrows.Add(A);
			const FIntRect& At = I == 0 ? L.ArrowA : L.ArrowB;
			ColumnCanvas->Add(A, FIntRect(At.Min - ColumnMin, At.Max - ColumnMin));
		}
		const FSlateFontInfo NumberFont = PersonalUIFonts::Font(Spec(true, 14.f, 16.f));
		const int32 NumberTop = PersonalUITextCenter::TextTopPx(0.f, float(L.Number.Height()), NumberFont, Step);
		NumberBox = SNew(SBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, PersonalUIScale::Units(NumberTop), 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text_Lambda([] { return FText::AsNumber(PersonalUIShortcutBars::Book().Page + 1); })
				.Font(ScaledFont(Spec(true, 14.f, 16.f), Step))
				.ColorAndOpacity(FSlateColor(PersonalUIText::Ink()))
			];
		Canvas->Add(NumberBox.ToSharedRef(), L.Number);
	}
	Slots.Reset();
	for (int32 I = 0; I < L.Slots.Num(); ++I)
	{
		TSharedRef<SPersonalUIShortcutSlot> S = SNew(SPersonalUIShortcutSlot).Place(L.Places[I]).bAux(bAux).Bar(Weak);
		Slots.Add(S);
		if (bAux)
		{
			Canvas->Add(S, L.Slots[I]);
		}
		else
		{
			CellCanvases[I]->Add(S, FIntRect(FIntPoint::ZeroValue, L.Slots[I].Size()));
			// After-merge build 3: Hide Blank Slots.
			const TWeakPtr<SPersonalUIShortcutSlot> WeakSlot = S;
			S->SetVisibility(TAttribute<EVisibility>::CreateLambda([WeakSlot]
			{
				const TSharedPtr<SPersonalUIShortcutSlot> P = WeakSlot.Pin();
				return P && P->IsHiddenBlank() ? EVisibility::HitTestInvisible : EVisibility::Visible;
			}));
			if (CellBlockers.IsValidIndex(I))
			{
				CellBlockers[I]->SetVisibility(TAttribute<EVisibility>::CreateLambda([WeakSlot]
				{
					const TSharedPtr<SPersonalUIShortcutSlot> P = WeakSlot.Pin();
					return P && P->IsHiddenBlank() ? EVisibility::HitTestInvisible : EVisibility::Visible;
				}));
			}
		}
	}
	Blocker = PersonalUIHit::Blocker(Canvas.ToSharedRef());
	Blocker->SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak]
	{
		const TSharedPtr<SPersonalUIShortcutBar> B = Weak.Pin();
		return B && B->IsChromeShown() ? EVisibility::Visible : EVisibility::SelfHitTestInvisible;
	}));
	ChildSlot
	[
		SAssignNew(Anchor, SPersonalUIPopupAnchor)
		[
			SNew(SOverlay) + SOverlay::Slot()[Blocker.ToSharedRef()]
		]
	];
	Invalidate(EInvalidateWidgetReason::Layout);
}

bool SPersonalUIShortcutBar::IsOver(FVector2D Absolute) const
{
	if (!Canvas)
	{
		return false;
	}
	const FGeometry& G = Canvas->GetTickSpaceGeometry();
	if (G.GetLocalSize().X <= 0.f || !G.IsUnderLocation(Absolute))
	{
		return false;
	}
	if (IsChromeShown())
	{
		return true;
	}
	const FVector2D Px = G.AbsoluteToLocal(Absolute) * (G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f);
	return L.Pinned.Contains(FIntPoint(FMath::FloorToInt(Px.X), FMath::FloorToInt(Px.Y)));
}

int32 SPersonalUIShortcutBar::SlotAt(FVector2D Absolute) const
{
	if (!Canvas)
	{
		return INDEX_NONE;
	}
	const FGeometry& G = Canvas->GetTickSpaceGeometry();
	const FVector2D Px = G.AbsoluteToLocal(Absolute) * (G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f);
	const FIntPoint P(FMath::FloorToInt(Px.X), FMath::FloorToInt(Px.Y));
	for (int32 I = 0; I < L.Slots.Num(); ++I)
	{
		if (L.Slots[I].Contains(P))
		{
			return L.Places[I];
		}
	}
	return INDEX_NONE;
}

void SPersonalUIShortcutBar::Refresh()
{
	Invalidate(EInvalidateWidgetReason::Paint);
	for (const TSharedPtr<SPersonalUIShortcutSlot>& S : Slots)
	{
		if (S)
		{
			S->Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
	// Page lock: the arrows follow the macro window's open state.
	for (const TSharedPtr<SPersonalUIShortcutArrow>& A : Arrows)
	{
		if (A)
		{
			A->Invalidate(EInvalidateWidgetReason::Paint);
		}
	}
}

TSharedPtr<SPersonalUIShortcutSlot> SPersonalUIShortcutBar::GetSlot(int32 Place) const
{
	for (const TSharedPtr<SPersonalUIShortcutSlot>& S : Slots)
	{
		if (S && S->GetPlace() == Place)
		{
			return S;
		}
	}
	return nullptr;
}

bool SPersonalUIShortcutBar::OpenMenu(int32 Place, FVector2D Absolute)
{
	if (!Anchor)
	{
		return false;
	}
	CloseTip();
	TArray<FPersonalUIMenuItem> Items;
	const bool bA = bAux;
	for (const FString& Text : PersonalUIShortcutBars::MenuItems(bAux, Place))
	{
		FPersonalUIMenuItem& Item = Items.AddDefaulted_GetRef();
		Item.Text = Text;
		Item.OnPicked = FSimpleDelegate::CreateLambda([bA, Place, Text] { PersonalUIShortcutBars::PickMenu(bA, Place, Text, TEXT("menu")); });
		// Clear Slot: only a filled slot.
		if (Text == TEXT("Clear Slot"))
		{
			Item.bEnabled = bAux ? PersonalUIShortcutBars::AuxItem(Place) != 0 : !PersonalUIShortcutBars::Book().Shown(Place).IsEmpty();
		}
		// After-merge build 4b: an essence's Autocast and Autofill Spirit show a check mark while on.
		bool bOn = false;
		if (!bAux && PersonalUIShortcutBars::MenuRowSwitch(Place, Text, bOn))
		{
			Item.bCheckable = true;
			Item.bChecked = bOn;
			// Automation build 3 changes: Buff While Idle is not available while Autocast is off.
			Item.bEnabled = PersonalUIShortcutBars::MenuRowEnabled(Place, Text);
		}
	}
	const TWeakPtr<SPersonalUIPopupAnchor> WeakAnchor = Anchor;
	TSharedRef<SPersonalUIMenu> NewMenu = SNew(SPersonalUIMenu).Items(Items).MinWidthCss(150)
		.OnClose(FSimpleDelegate::CreateLambda([WeakAnchor] { if (const TSharedPtr<SPersonalUIPopupAnchor> A = WeakAnchor.Pin()) A->Close(); }));
	Anchor->Open(NewMenu, Absolute, true);
	Menu = NewMenu;
	PersonalUIShortcutBars::Log(FString::Printf(TEXT("%s menu of %s %d open"), bAux ? TEXT("auxiliary menu") : TEXT("shortcut menu"), bAux ? TEXT("slot") : TEXT("place"), Place + 1));
	return true;
}

TSharedPtr<SWidget> SPersonalUIShortcutBar::GetMenu() const
{
	const TSharedPtr<SWidget> M = Menu.Pin();
	return M && Anchor && Anchor->IsMenuOpen() && Anchor->GetPopup() == M ? M : nullptr;
}

PersonalUIShortcutBarsWidgets::FCardOf PersonalUIShortcutBarsWidgets::CardOf(const PersonalUIShortcuts::FSlot& Slot, int32 Carried)
{
	FCardOf Out;
	if (Slot.Kind == PersonalUIShortcuts::EKind::Item)
	{
		Out.Item = Carried;
	}
	else if (Slot.Kind == PersonalUIShortcuts::EKind::Spell)
	{
		Out.Spell = Slot.Spell;
	}
	return Out;
}

void SPersonalUIShortcutBar::ShowTip(const SPersonalUIShortcutSlot& Slot, FVector2D Absolute)
{
	// No other tooltip while a card is held with Shift on this bar.
	if (!Anchor || Anchor->IsMenuOpen() || PersonalUIHoverCard::IsHeldOn(Anchor))
	{
		return;
	}
	// Hover Descriptions on, an item slot shows its item's card (the item a use of the slot takes) and a spell slot its
	// spell's; a macro's or a function's slot, and an item that is not carried, keep the tooltip.
	{
		const PersonalUIShortcuts::FSlot S = Slot.GetSlot();
		const PersonalUIShortcutBarsWidgets::FCardOf Of = PersonalUIShortcutBarsWidgets::CardOf(S,
			S.Kind == PersonalUIShortcuts::EKind::Item && PersonalUIHoverCard::IsInEffect() ? PersonalUIShortcutBars::Ready(S).Guid : 0);
		if ((Of.Item != 0 && PersonalUIHoverCard::OpenItem(Anchor, Of.Item, Absolute, Slot.AsShared())) || (Of.Spell != 0 && PersonalUIHoverCard::OpenSpell(Anchor, Of.Spell, Absolute)))
		{
			OpenTip = Slot.TipTitle();
			return;
		}
	}
	TArray<FPersonalUITipLine> Lines;
	for (const FString& Line : Slot.TipLines())
	{
		FPersonalUITipLine& T = Lines.AddDefaulted_GetRef();
		T.Label = Line;
	}
	OpenTip = Slot.TipTitle();
	Anchor->Open(SNew(SPersonalUITooltip).Title(FText::FromString(OpenTip)).Lines(Lines), Absolute + PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()), false, false);
}

void SPersonalUIShortcutBar::ShowTitleTip(const FString& Title, FVector2D Absolute)
{
	if (!Anchor || Anchor->IsMenuOpen())
	{
		return;
	}
	OpenTip = Title;
	Anchor->Open(SNew(SPersonalUITooltip).Title(FText::FromString(Title)).Lines(TArray<FPersonalUITipLine>()), Absolute + PersonalUITipPlace::OffsetPx(PersonalUIScale::Step()), false, false);
}

void SPersonalUIShortcutBar::CloseTip()
{
	if (Anchor && Anchor->IsOpen() && !Anchor->IsMenuOpen())
	{
		Anchor->Close();
	}
	OpenTip.Empty();
}

void SPersonalUIShortcutBar::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (BuiltStep != PersonalUIScale::Step() || BuiltPercent != PercentNow() || (!bAux && BuiltRows != PersonalUIShortcutBars::Rows()))
	{
		Build();
	}
}

int32 SPersonalUIShortcutBar::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	using namespace PersonalUIShortcutBarsWidgetsData;
	// As a pack window: 1 css px of black at 85% outside, the thin line, and inside it the box with the stone ground (2026-11-29) at
	// Shortcut Menu Opacity. 2026-11-30 (gvbz: the ground does not move while pinned): the stone is tiled from the whole window's box
	// (inside the line, its top left), so Quick-show showing the whole window does not shift it.
	// After-merge build 3 (gvbz, 2026-12-02): pinned, slots only: no dark edge, no line and no ground (Shortcut Menu Opacity has nothing to
	// fade).
	const int32 One = PersonalUIShortcutBarsWidgets::FramePx(BuiltPercent) / 2;
	FIntRect Box;
	if (IsChromeShown())
	{
		Box = FIntRect(2 * One, 2 * One, L.Size.X - 2 * One, L.Size.Y - 2 * One);
	}
	int32 Next = LayerId;
	if (Box.Area() > 0)
	{
		// The shared thin border with rounded corners (square while the Shortcut Menu's own scale makes it wider than 1 px).
		PersonalUIThinBorder::Paint(OutDrawElements, LayerId, AllottedGeometry, FIntRect(Box.Min - FIntPoint(2 * One), Box.Max + FIntPoint(2 * One)), One, true);
		Next = PersonalUIStoneGround::Paint(OutDrawElements, LayerId, AllottedGeometry, Box, FIntPoint(2 * One, 2 * One), PersonalUIShortcutBars::GroundAlpha());
	}
	return SCompoundWidget::OnPaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, Next, InWidgetStyle, bParentEnabled);
}

// ---------------------------------------------------------------------------------------------------------------------------
// The console's points

namespace PersonalUIShortcutBarsWidgets
{
void SetMacroField(const FString& Field, const FString& Text)
{
	const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(PersonalUIShortcutBars::MacroWindow());
	if (!W)
	{
		PersonalUIShortcutBars::Log(TEXT("macrofield: no macro window"));
		return;
	}
	const FString F = Field.ToLower();
	const TSharedPtr<SPersonalUITextInput> Input = F == TEXT("name") ? W->GetNameInput() : F == TEXT("commands") ? W->GetCommandsInput()
		: F == TEXT("delay") ? W->GetDelayInput() : W->GetSearchInput();
	if (Input)
	{
		Input->SetText(FText::FromString(Text));
		if (F == TEXT("search"))
		{
			W->SetSearch(Text);
		}
		PersonalUIShortcutBars::Log(FString::Printf(TEXT("macro window: %s set to '%s' (console)"), *F, *Text.Replace(TEXT("\n"), TEXT(" | "))));
	}
}

bool WherePoint(const TArray<FString>& Args, FVector2D& Out)
{
	const FString P = Args.IsValidIndex(1) ? Args[1].ToLower() : FString();
	auto Middle = [&Out](const TSharedPtr<SWidget>& W)
	{
		if (!W || W->GetTickSpaceGeometry().GetLocalSize().X <= 0.f)
		{
			return false;
		}
		const FGeometry& G = W->GetTickSpaceGeometry();
		Out = FVector2D(G.LocalToAbsolute(FVector2D(G.GetLocalSize()) * .5f));
		return true;
	};
	auto BarOf = [](const TCHAR* Id)
	{
		const TSharedPtr<SPersonalUIFrameWindow> W = PersonalUIWindows::Find(Id);
		return W ? SPersonalUIShortcutBar::FindIn(W->GetContent()) : nullptr;
	};
	const TSharedPtr<SPersonalUIShortcutBar> Main = BarOf(PersonalUIShortcutBars::MainId);
	const TSharedPtr<SPersonalUIShortcutBar> Aux = BarOf(PersonalUIShortcutBars::AuxId);
	if (P == TEXT("slot") && Main && Args.IsValidIndex(2))
	{
		return Middle(Main->GetSlot(FCString::Atoi(*Args[2]) - 1));
	}
	if (P == TEXT("aux") && Aux && Args.IsValidIndex(2))
	{
		return Middle(Aux->GetSlot(FCString::Atoi(*Args[2]) - 1));
	}
	if (P == TEXT("arrow") && Main && Args.IsValidIndex(2))
	{
		const FString D = Args[2].ToLower();
		for (int32 I = 0; I < 2; ++I)
		{
			const TSharedPtr<SPersonalUIShortcutArrow> A = Main->GetArrow(I);
			static const TCHAR* Names[4] = {TEXT("up"), TEXT("down"), TEXT("left"), TEXT("right")};
			if (A && D == Names[FMath::Clamp(A->GetDirection(), 0, 3)])
			{
				return Middle(A);
			}
		}
		return false;
	}
	if (P == TEXT("pin") && Main)
	{
		return Middle(Main->GetPinButton());
	}
	if (P == TEXT("close") && Main)
	{
		return Middle(Main->GetCloseButton());
	}
	if (P == TEXT("smaller") && Main)
	{
		return Middle(Main->GetSmallerButton());
	}
	if (P == TEXT("clearpage") && Main)
	{
		// The head's Clear Page.
		return Middle(Main->GetClearPageButton());
	}
	if (P == TEXT("larger") && Main)
	{
		return Middle(Main->GetLargerButton());
	}
	if (P == TEXT("head") && Args.IsValidIndex(2))
	{
		// The Shortcut Menu's head, its empty part; the Auxiliary Menu has no head: the middle of its top padding (a move with Quick-show or unlocked).
		if (Args[2].ToLower() == TEXT("aux"))
		{
			if (!Aux || !Aux->GetCanvas())
			{
				return false;
			}
			const FGeometry& G = Aux->GetCanvas()->GetTickSpaceGeometry();
			const PersonalUIShortcutBarsWidgets::FLayoutPx& AL = Aux->GetLayout();
			const float S = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
			Out = FVector2D(G.LocalToAbsolute(FVector2D((AL.Box.Min.X + AL.Box.Max.X) / 2.f, (AL.Box.Min.Y + AL.SlotArea.Min.Y) / 2.f) / S));
			return true;
		}
		return Main && Middle(Main->GetHeadSpace());
	}
	if (P == TEXT("number") && Main)
	{
		return Middle(Main->GetNumberBox());
	}
	if (P == TEXT("menu") && Args.IsValidIndex(2))
	{
		// The open menu's row n (1 the first), on either bar.
		for (const TSharedPtr<SPersonalUIShortcutBar>& B : {Main, Aux})
		{
			const TSharedPtr<SPersonalUIMenu> Menu = B ? StaticCastSharedPtr<SPersonalUIMenu>(B->GetMenu()) : nullptr;
			const int32 N = FCString::Atoi(*Args[2]) - 1;
			if (Menu && Menu->GetRows().IsValidIndex(N))
			{
				return Middle(Menu->GetRows()[N]);
			}
		}
		return false;
	}
	if (P == TEXT("macro") && Args.IsValidIndex(2))
	{
		// The macro window's pieces: button <label>, field name|search|commands|delay, radio all|yours, grid <n>, function <n|name>, icon.
		const TSharedPtr<SPersonalUIShortcutMacroWindow> W = StaticCastSharedPtr<SPersonalUIShortcutMacroWindow>(PersonalUIShortcutBars::MacroWindow());
		if (!W)
		{
			return false;
		}
		const FString What = Args[2].ToLower();
		FString Rest;
		for (int32 I = 3; I < Args.Num(); ++I)
		{
			Rest += (I > 3 ? TEXT(" ") : TEXT("")) + Args[I];
		}
		if (What == TEXT("button"))
		{
			return Middle(W->GetButton(Rest));
		}
		if (What == TEXT("field"))
		{
			const FString F = Rest.ToLower();
			return Middle(F == TEXT("name") ? StaticCastSharedPtr<SWidget>(W->GetNameInput()) : F == TEXT("search") ? StaticCastSharedPtr<SWidget>(W->GetSearchInput())
				: F == TEXT("commands") ? StaticCastSharedPtr<SWidget>(W->GetCommandsInput()) : StaticCastSharedPtr<SWidget>(W->GetDelayInput()));
		}
		if (What == TEXT("radio"))
		{
			return Middle(Rest.ToLower() == TEXT("all") ? W->GetAllRadio() : W->GetYoursRadio());
		}
		if (What == TEXT("grid"))
		{
			const int32 N = FCString::Atoi(*Rest) - 1;
			return W->GetGridSlots().IsValidIndex(N) && Middle(W->GetGridSlots()[N]);
		}
		if (What == TEXT("function"))
		{
			// Automation build B: a cell of the function selector, by its number (1 to 10) or its name.
			int32 N = FCString::Atoi(*Rest) - 1;
			for (int32 I = 0; N < 0 && I < PersonalUIShortcutMacro::NumFunctions; ++I)
			{
				N = Rest.Equals(PersonalUIShortcutMacro::FunctionName(PersonalUIShortcutMacro::EFunction(I)), ESearchCase::IgnoreCase) ? I : N;
			}
			return W->GetFunctionCells().IsValidIndex(N) && Middle(W->GetFunctionCells()[N]);
		}
		if (What == TEXT("recovery") && W->GetRecoveryOptions())
		{
			// Automation build C, for a test run: a recovery function's options: slider <label> <percent> (the point of the track for that
			// value), radio normal|emergency, row <n> (Recovery Priority), button <label>, items row <n>, items button <label>.
			const TSharedPtr<SPersonalUIRecoveryOptions> O = W->GetRecoveryOptions();
			TArray<FString> R;
			for (int32 I = 3; I < Args.Num(); ++I)
			{
				R.Add(Args[I]);
			}
			const FString Kind = R.Num() ? R[0].ToLower() : FString();
			if (Kind == TEXT("slider") && R.Num() > 2)
			{
				const FString Label = FString::Join(TArrayView<const FString>(R).Slice(1, R.Num() - 2), TEXT(" "));
				const TSharedPtr<SPersonalUISlider> S = O->GetSlider(Label);
				if (!S || S->GetTickSpaceGeometry().GetLocalSize().X <= 0.f)
				{
					return false;
				}
				const FGeometry& G = S->GetTickSpaceGeometry();
				const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
				const float HalfHandle = float(PersonalUISizes::Px(PersonalUISizes::ESize::SliderHandle, PersonalUIScale::Step())) * .5f;
				Out = FVector2D(G.LocalToAbsolute(FVector2D((float(S->HandleLeftPx(FCString::Atof(*R.Last()))) + HalfHandle) / Scale, G.GetLocalSize().Y * .5f)));
				return true;
			}
			if (Kind == TEXT("radio") && R.Num() > 1)
			{
				return Middle(O->GetRadio(R[1].ToLower() == TEXT("emergency") ? PersonalUIRecovery::EList::Emergency : PersonalUIRecovery::EList::Normal));
			}
			if (Kind == TEXT("row") && R.Num() > 1)
			{
				const int32 N = FCString::Atoi(*R[1]) - 1;
				return O->GetRows().IsValidIndex(N) && Middle(O->GetRows()[N]);
			}
			if (Kind == TEXT("button") && R.Num() > 1)
			{
				return Middle(O->GetButton(FString::Join(TArrayView<const FString>(R).Slice(1, R.Num() - 1), TEXT(" "))));
			}
			if (Kind == TEXT("items") && R.Num() > 2 && O->GetItemList())
			{
				if (R[1].ToLower() == TEXT("row"))
				{
					const int32 N = FCString::Atoi(*R[2]) - 1;
					return O->GetItemList()->GetRows().IsValidIndex(N) && Middle(O->GetItemList()->GetRows()[N]);
				}
				return Middle(O->GetItemList()->GetButton(FString::Join(TArrayView<const FString>(R).Slice(2, R.Num() - 2), TEXT(" "))));
			}
			return false;
		}
		if (What == TEXT("list") && Args.IsValidIndex(5))
		{
			// For a test run: list casting|added|essences row <n>|button <label> (Casting Items, Additional Spells and Items, Essences).
			const FString Which = Args[3].ToLower();
			const TSharedPtr<SPersonalUIItemList> L = Which == TEXT("added") ? W->GetAddedList() : Which == TEXT("essences") ? W->GetEssenceList() : W->GetCastingList();
			if (!L)
			{
				return false;
			}
			if (Args[4].Equals(TEXT("row"), ESearchCase::IgnoreCase))
			{
				const int32 N = FCString::Atoi(*Args[5]) - 1;
				return L->GetRows().IsValidIndex(N) && Middle(L->GetRows()[N]);
			}
			return Middle(L->GetButton(FString::Join(TArrayView<const FString>(Args).Slice(5, Args.Num() - 5), TEXT(" "))));
		}
		if (What == TEXT("autofill"))
		{
			// Summon's Autofill Spirit check box.
			return Middle(W->GetAutofillCheck());
		}
		if (What == TEXT("fillbelow") && Args.IsValidIndex(3) && W->GetFillBelowSlider())
		{
			// The point of Autofill Spirit Below's track for a value.
			const TSharedPtr<SPersonalUISlider> S = W->GetFillBelowSlider();
			if (S->GetTickSpaceGeometry().GetLocalSize().X <= 0.f)
			{
				return false;
			}
			const FGeometry& G = S->GetTickSpaceGeometry();
			const float Scale = G.Scale > KINDA_SMALL_NUMBER ? G.Scale : 1.f;
			const float HalfHandle = float(PersonalUISizes::Px(PersonalUISizes::ESize::SliderHandle, PersonalUIScale::Step())) * .5f;
			Out = FVector2D(G.LocalToAbsolute(FVector2D((float(S->HandleLeftPx(FCString::Atof(*Args[3]))) + HalfHandle) / Scale, G.GetLocalSize().Y * .5f)));
			return true;
		}
		if (What == TEXT("close"))
		{
			// Automation build B tabs: the window's Close at the right of the tab row.
			return Middle(W->GetCloseButton());
		}
		if (What == TEXT("tab") && W->GetTabRow())
		{
			// Automation build B tabs: tab macro or function.
			const int32 N = Rest.Equals(TEXT("function"), ESearchCase::IgnoreCase) ? 1 : 0;
			return W->GetTabRow()->GetTabs().IsValidIndex(N) && Middle(W->GetTabRow()->GetTabs()[N]);
		}
		if (What == TEXT("head") && W->GetTabRow() && W->GetCloseButton())
		{
			// Automation build B tabs: the tab row's empty part, between the last tab and Close (the window's head, for a move).
			const TArray<TSharedPtr<SPersonalUITab>>& Tabs = W->GetTabRow()->GetTabs();
			if (Tabs.IsEmpty() || !Tabs.Last())
			{
				return false;
			}
			const FGeometry& Last = Tabs.Last()->GetTickSpaceGeometry();
			const FGeometry& Close = W->GetCloseButton()->GetTickSpaceGeometry();
			const FVector2D Right = FVector2D(Last.LocalToAbsolute(FVector2D(Last.GetLocalSize().X, Last.GetLocalSize().Y * .5f)));
			const FVector2D Left = FVector2D(Close.LocalToAbsolute(FVector2D(0.f, Close.GetLocalSize().Y * .5f)));
			Out = FVector2D((Right.X + Left.X) * .5, Right.Y);
			return true;
		}
		return false;
	}
	if (P == TEXT("mainmenu") && Args.IsValidIndex(2))
	{
		// Automation build B tabs, for a test run: the front main menu window's section tab by name, or its head (the section row's empty
		// part right of the last section tab).
		const TSharedPtr<SPersonalUIMenuWindow> Menu = PersonalUIMenu::FindWidget(PersonalUIMenu::FrontWindow());
		const TSharedPtr<SPersonalUITabs> Row = Menu ? Menu->GetSectionTabs() : nullptr;
		if (!Row || Row->GetTabs().IsEmpty())
		{
			return false;
		}
		if (Args[2].ToLower() == TEXT("tab") && Args.IsValidIndex(3))
		{
			const int32 N = PersonalUIMenu::FindSection(Args[3]);
			return Row->GetTabs().IsValidIndex(N) && Middle(Row->GetTabs()[N]);
		}
		if (Args[2].ToLower() == TEXT("head") && Row->GetTabs().Last())
		{
			const FGeometry& Last = Row->GetTabs().Last()->GetTickSpaceGeometry();
			const float Unit = float(PersonalUIScale::Step()) / 100.f / (Last.Scale > KINDA_SMALL_NUMBER ? Last.Scale : 1.f);
			Out = FVector2D(Last.LocalToAbsolute(FVector2D(Last.GetLocalSize().X + 24.f * Unit, Last.GetLocalSize().Y * .5f)));
			return true;
		}
		return false;
	}
	if (P == TEXT("item") && Args.IsValidIndex(2))
	{
		// An item's slot on the Backpack page or in a pack window (for a real drag from it).
		const int32 Guid = int32(FParse::HexNumber(*Args[2]));
		for (const TSharedRef<SPersonalUIPackWindow>& W : PersonalUIPackWindows::Windows())
		{
			if (const TSharedPtr<SPersonalUIItemSlot> S = W->FindItemSlot(Guid); S && Middle(S))
			{
				return true;
			}
		}
		for (const TSharedRef<SPersonalUIBackpackPage>& Page : PersonalUIBackpack::Pages())
		{
			if (const TSharedPtr<SPersonalUIItemSlot> S = Page->FindItemSlot(Guid); S && Middle(S))
			{
				return true;
			}
		}
		return false;
	}
	if (P == TEXT("spell") && Args.IsValidIndex(2))
	{
		// A spell's row on the Spellbook page (for a real drag or a double click).
		for (const TSharedRef<SPersonalUISpellsPage>& Page : PersonalUISpells::Pages())
		{
			if (Middle(Page->GetSpellRow(FCString::Atoi(*Args[2]))))
			{
				return true;
			}
		}
		return false;
	}
	if (P == TEXT("pluginswitch") && Args.IsValidIndex(2) && FSlateApplication::IsInitialized())
	{
		// A plugin's Enabled switch in the Plugin Manager (its tag, PluginEnabled.<id>).
		const FName Tag(*(TEXT("PluginEnabled.") + Args[2]));
		TFunction<TSharedPtr<SWidget>(const TSharedRef<SWidget>&, int32)> Find = [&Find, &Tag](const TSharedRef<SWidget>& W, int32 Depth) -> TSharedPtr<SWidget>
		{
			if (W->GetTag() == Tag)
			{
				return W;
			}
			FChildren* Children = W->GetChildren();
			for (int32 I = 0; Depth < 60 && Children && I < Children->Num(); ++I)
			{
				if (const TSharedPtr<SWidget> Found = Find(Children->GetChildAt(I), Depth + 1))
				{
					return Found;
				}
			}
			return nullptr;
		};
		for (const TSharedRef<SWindow>& Window : FSlateApplication::Get().GetInteractiveTopLevelWindows())
		{
			const TSharedPtr<SWidget> Switch = Find(Window, 0);
			if (!Switch)
			{
				continue;
			}
			TSharedPtr<SScrollBox> Box;
			for (TSharedPtr<SWidget> Up = Switch->GetParentWidget(); Up; Up = Up->GetParentWidget())
			{
				if (Up->GetType() == FName(TEXT("SScrollBox")))
				{
					Box = StaticCastSharedPtr<SScrollBox>(Up);
					break;
				}
			}
			// A row outside the list's view is painted clipped: its place is only good when it lies inside the list.
			const bool bPlaced = Middle(Switch);
			const FGeometry* BoxGeo = Box ? &Box->GetTickSpaceGeometry() : nullptr;
			const bool bInView = bPlaced && (!BoxGeo || BoxGeo->IsUnderLocation(FVector2f(Out)));
			if (bInView)
			{
				return true;
			}
			if (Box)
			{
				// Scrolled to it; asked again after a frame, it is found.
				Box->ScrollDescendantIntoView(Switch, false, EDescendantScrollDestination::Center);
				PersonalUIShortcutBars::Log(FString::Printf(TEXT("pluginswitch %s: scrolled into view"), *Args[2]));
			}
			return false;
		}
		return false;
	}
	return false;
}
}
