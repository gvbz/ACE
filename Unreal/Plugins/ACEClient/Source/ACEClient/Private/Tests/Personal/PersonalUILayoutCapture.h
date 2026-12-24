#pragma once

#include "CoreMinimal.h"
#include "Debugging/SlateDebugging.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontCache.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/Clipping.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Rendering/SlateResourceHandle.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"
#include "Textures/SlateShaderResource.h"
#include "Widgets/SWidget.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Text/SRichTextBlock.h"
#include "Widgets/Text/SMultiLineEditableText.h"
#include "Widgets/Input/SEditableText.h"
#include "Personal/UI/PersonalUIStyle.h"
#include "Personal/UI/PersonalUIFadePieces.h"
#include "Dat/ACEDatTextLayout.h"
#include "UI/ACERetailTextBlock.h"
#include "UObject/UObjectIterator.h"

/**
 * Layout dump (tests only): what the client draws for one window, read from Slate's draw list while the window paints. Every element the
 * window's widgets add is kept with the widget that added it; after the window's own paint ends, the elements are read in drawing order
 * (layer, then the order they were added) and written as the layout file's elements: interface pieces (found by their texture), text
 * (glyphs read back through a table of each font's glyphs), plain fills, lines, gradients and anything else as drawn or game art.
 */
namespace PersonalUILayoutCapture
{
	/** One drawn element as it was added. */
	struct FAdded
	{
		int32 Seq = 0;
		EElementType Type = EElementType::ET_Count;
		int32 Index = 0;
		const SWidget* Widget = nullptr;
		FName WidgetType;
		/** The painting widget's box (absolute) and the text widget's font, when the widget is a text block. */
		FSlateRect WidgetBox;
		/** The painting widget's scale: desktop pixels for one of its own units. */
		float WidgetScale = 1.f;
		TOptional<FSlateFontInfo> Font;
		FString WidgetText;
		/** The boxes of the widgets around the painting one, nearest first (up to eight). */
		TArray<FSlateRect, TInlineAllocator<8>> Ancestors;
		/** Inside the window's own widget. */
		bool bInside = false;
	};

	/** A piece found by its texture: its name and the set (80 to 160) the texture is from. */
	struct FPieceRef
	{
		FName Name;
		int32 Set = 0;
		/** A picture the client makes from the piece: "frame", "face" or "face_mask" (a tab), "sign_whole" (a drop-down's face). */
		FString Part;
	};

	inline FString Hex(const FLinearColor& Linear)
	{
		const FColor C = Linear.ToFColorSRGB();
		return C.A == 255 ? FString::Printf(TEXT("#%02X%02X%02X"), C.R, C.G, C.B) : FString::Printf(TEXT("#%02X%02X%02X%02X"), C.R, C.G, C.B, C.A);
	}

	inline bool IsWhite(const FLinearColor& C)
	{
		const FColor F = C.ToFColorSRGB();
		return F.R == 255 && F.G == 255 && F.B == 255 && F.A == 255;
	}

	/** A number with at most two decimals. */
	inline TSharedRef<FJsonValue> Num(double V)
	{
		const double R = FMath::RoundToDouble(V * 100.0) / 100.0;
		return MakeShared<FJsonValueNumber>(FMath::IsNearlyZero(R) ? 0.0 : R);
	}

	inline TArray<TSharedPtr<FJsonValue>> RectArray(const FSlateRect& R)
	{
		return {Num(R.Left), Num(R.Top), Num(R.Right - R.Left), Num(R.Bottom - R.Top)};
	}

	/** Literal strings of the client's source: a text equal to one of them is a fixed label. */
	struct FLiterals
	{
		TSet<FString> Strings;
		bool bRead = false;

		void Read(const FString& SourceDir)
		{
			if (bRead)
			{
				return;
			}
			bRead = true;
			TArray<FString> Files;
			IFileManager::Get().FindFilesRecursive(Files, *SourceDir, TEXT("*.cpp"), true, false);
			TArray<FString> Headers;
			IFileManager::Get().FindFilesRecursive(Headers, *SourceDir, TEXT("*.h"), true, false);
			Files.Append(Headers);
			for (const FString& File : Files)
			{
				if (File.Contains(TEXT("/Tests/")) || File.Contains(TEXT("\\Tests\\")))
				{
					continue;
				}
				FString Text;
				if (!FFileHelper::LoadFileToString(Text, *File))
				{
					continue;
				}
				// Every "..." literal (the label inside TEXT(), LOCTEXT() or a plain string).
				const TCHAR* P = *Text;
				while (*P)
				{
					if (*P == TEXT('/') && P[1] == TEXT('/'))
					{
						while (*P && *P != TEXT('\n'))
						{
							++P;
						}
						continue;
					}
					if (*P == TEXT('/') && P[1] == TEXT('*'))
					{
						P += 2;
						while (*P && !(*P == TEXT('*') && P[1] == TEXT('/')))
						{
							++P;
						}
						P += *P ? 2 : 0;
						continue;
					}
					if (*P == TEXT('\'') && P[1] && P[2] == TEXT('\''))
					{
						P += 3;
						continue;
					}
					if (*P != TEXT('"'))
					{
						++P;
						continue;
					}
					++P;
					FString S;
					while (*P && *P != TEXT('"') && *P != TEXT('\n'))
					{
						if (*P == TEXT('\\') && P[1])
						{
							++P;
							switch (*P)
							{
							case TEXT('n'): S.AppendChar(TEXT('\n')); break;
							case TEXT('t'): S.AppendChar(TEXT('\t')); break;
							case TEXT('x'):
							{
								FString HexDigits;
								while (FChar::IsHexDigit(P[1]))
								{
									HexDigits.AppendChar(*++P);
								}
								S.AppendChar(TCHAR(FParse::HexNumber(*HexDigits)));
								break;
							}
							default: S.AppendChar(*P); break;
							}
							++P;
							continue;
						}
						S.AppendChar(*P++);
					}
					if (*P == TEXT('"'))
					{
						++P;
					}
					if (!S.IsEmpty())
					{
						Strings.Add(S);
					}
				}
			}
		}

		bool IsLabel(const FString& Text) const
		{
			return Strings.Contains(Text) || Strings.Contains(Text.TrimStartAndEnd());
		}
	};

	/** Glyph index to text, per font (family and typeface), from shaping every character the scenes show. */
	struct FGlyphTable
	{
		struct FFontTable
		{
			FSlateFontInfo Font;
			TMap<uint32, FString> Glyphs;
			TSet<TCHAR> Shaped;
		};
		TMap<FString, FFontTable> Fonts;

		static FString KeyOf(const FSlateFontInfo& Font)
		{
			return FString::Printf(TEXT("%p|%s|%p"), Font.CompositeFont.Get(), *Font.TypefaceFontName.ToString(), Font.FontObject.Get());
		}

		static FString Base()
		{
			FString S;
			for (TCHAR C = 32; C < 127; ++C)
			{
				S.AppendChar(C);
			}
			for (TCHAR C = 0xA0; C < 0x180; ++C)
			{
				S.AppendChar(C);
			}
			S += TEXT("–—‘’“”•…←↑→↓▲▼◀▶★✓✕×");
			return S;
		}

		void Add(const FSlateFontInfo& Font, const FString& Chars)
		{
			FFontTable& T = Fonts.FindOrAdd(KeyOf(Font));
			T.Font = Font;
			const TSharedRef<FSlateFontCache> Cache = FSlateApplication::Get().GetRenderer()->GetFontCache();
			for (const TCHAR C : Chars)
			{
				if (T.Shaped.Contains(C) || C == TEXT('\n') || C == TEXT('\r'))
				{
					continue;
				}
				T.Shaped.Add(C);
				const FShapedGlyphSequenceRef Seq = Cache->ShapeBidirectionalText(FString(1, &C), Font, 1.f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto);
				if (Seq->GetGlyphsToRender().Num() == 1)
				{
					T.Glyphs.FindOrAdd(Seq->GetGlyphsToRender()[0].GlyphIndex, FString(1, &C));
				}
			}
			// The ligatures a shaper may make.
			for (const TCHAR* Pair : {TEXT("fi"), TEXT("fl"), TEXT("ff"), TEXT("ffi"), TEXT("ffl"), TEXT("Th")})
			{
				const FShapedGlyphSequenceRef Seq = Cache->ShapeBidirectionalText(Pair, Font, 1.f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto);
				if (Seq->GetGlyphsToRender().Num() == 1)
				{
					T.Glyphs.FindOrAdd(Seq->GetGlyphsToRender()[0].GlyphIndex, Pair);
				}
			}
		}

		/** The text of a glyph sequence in a font; Unknown counts glyphs the table lacks. */
		FString Read(const FSlateFontInfo& Font, const FShapedGlyphSequence& Seq, int32& Unknown)
		{
			FFontTable* T = Fonts.Find(KeyOf(Font));
			FString Out;
			for (const FShapedGlyphEntry& G : Seq.GetGlyphsToRender())
			{
				if (G.NumCharactersInGlyph == 0)
				{
					continue;
				}
				const FString* S = T ? T->Glyphs.Find(G.GlyphIndex) : nullptr;
				if (S)
				{
					Out += *S;
				}
				else if (!G.bIsVisible)
				{
					Out += TEXT(" ");
				}
				else
				{
					Out += TEXT("�");
					++Unknown;
				}
			}
			return Out;
		}
	};

	/** Captures one window while it paints. */
	class FCapture
	{
	public:
		/** The window's own widget: only what it and the widgets inside it draw is kept. */
		const SWidget* Root = nullptr;
		/** Pop-ups of the window painted after it (a drop-down's open list): kept too, after the window's own elements. */
		TArray<const SWidget*> ExtraRoots;
		/** Pieces by their texture, filled before the paint (MapPieces). */
		TMap<const FSlateShaderResourceProxy*, FPieceRef> PieceOf;
		/** Textures that draw plain color (the engine's white box). */
		TSet<const FSlateShaderResourceProxy*> PlainOf;
		/** Finds a picture the client made from a piece for this paint (a drop-down's face), when the texture is not a piece's own. */
		TFunction<bool(const FSlateShaderResourceProxy*, const FAdded&, FPieceRef&)> Resolve;
		/** A picture the client paints itself (a slot's rounded line): fills the element (kind drawn) and returns true. */
		TFunction<bool(const FSlateShaderResourceProxy*, const FAdded&, const FSlateRect&, FJsonObject&)> DrawnOf;
		/** Textures that stand in for game art in the test scenes, and what each stands for. */
		TMap<const FSlateShaderResourceProxy*, FString> ArtProxies;
		/** Plain colors that stand in for game art in the test scenes (sRGB), and what each stands for. */
		TMap<FColor, FString> ArtTints;
		FGlyphTable* GlyphTable = nullptr;
		const FLiterals* Literals = nullptr;
		/** The scale of the file (Interface Scale, percent). */
		int32 Scale = 100;

		/** The result. */
		FSlateRect WindowRect;
		bool bDone = false;
		TArray<TSharedPtr<FJsonValue>> Written;
		/** What could not be resolved: widget types of unknown textures, unread glyphs and so on (for the log). */
		TArray<FString> Problems;
		/** The bounds of everything drawn, absolute. */
		FSlateRect DrawnBounds = FSlateRect(1e9f, 1e9f, -1e9f, -1e9f);
		/** Game art seen, by its size (for the log). */
		TMap<FString, int32> UnknownArt;

		~FCapture() { Stop(); }

		/** Maps every piece's texture at every set to its name. */
		void MapPieces()
		{
			FPersonalUIStyle& Style = FPersonalUIStyle::Get();
			for (const FName Piece : Style.PieceNames())
			{
				for (const int32 Set : {80, 100, 120, 140, 160})
				{
					const FSlateBrush* Brush = Style.GetBrushAt(Piece, Set);
					if (Brush && !Style.IsFallbackAt(Piece, Set))
					{
						if (const FSlateShaderResourceProxy* Proxy = Brush->GetRenderingResource().GetResourceProxy())
						{
							PieceOf.FindOrAdd(Proxy, FPieceRef{Piece, Set});
						}
					}
				}
				// The active step's brush (the same textures at a made step).
				if (const FSlateBrush* Brush = Style.GetBrush(Piece))
				{
					if (const FSlateShaderResourceProxy* Proxy = Brush->GetRenderingResource().GetResourceProxy())
					{
						PieceOf.FindOrAdd(Proxy, FPieceRef{Piece, Style.LoadedStep()});
					}
				}
			}
			// Tabs: the face and the frame the client splits a tab's picture into (Main Window Opacity fades the face only).
			for (const FName Piece : Style.PieceNames())
			{
				if (!Piece.ToString().StartsWith(TEXT("tab_")))
				{
					continue;
				}
				const TPair<const FSlateBrush*, const TCHAR*> Parts[] = {{PersonalUIFadePieces::Face(Piece), TEXT("face")},
					{PersonalUIFadePieces::Frame(Piece), TEXT("frame")}, {PersonalUIFadePieces::FaceMask(Piece), TEXT("face_mask")}};
				for (const TPair<const FSlateBrush*, const TCHAR*>& P : Parts)
				{
					if (P.Key)
					{
						if (const FSlateShaderResourceProxy* Proxy = P.Key->GetRenderingResource().GetResourceProxy())
						{
							PieceOf.FindOrAdd(Proxy, FPieceRef{Piece, Style.LoadedStep(), P.Value});
						}
					}
				}
			}
			for (const FName White : {FName(TEXT("GenericWhiteBox")), FName(TEXT("WhiteBrush"))})
			{
				const FSlateBrush* Brush = FCoreStyle::Get().GetOptionalBrush(White, nullptr, nullptr);
				if (Brush)
				{
					if (const FSlateShaderResourceProxy* Proxy = Brush->GetRenderingResource().GetResourceProxy())
					{
						PlainOf.Add(Proxy);
					}
				}
			}
		}

		void Start()
		{
			Stop();
			bDone = false;
			Written.Reset();
			Added.Reset();
			Stack.Reset();
			RetailDone.Reset();
			Inside = 0;
			NextSeq = 0;
			RootsDone = 0;
			List = nullptr;
			BeginHandle = FSlateDebugging::BeginWidgetPaint.AddRaw(this, &FCapture::OnBegin);
			EndHandle = FSlateDebugging::EndWidgetPaint.AddRaw(this, &FCapture::OnEnd);
			AddedHandle = FSlateDebugging::ElementTypeAdded.AddRaw(this, &FCapture::OnAdded);
		}

		void Stop()
		{
			if (BeginHandle.IsValid())
			{
				FSlateDebugging::BeginWidgetPaint.Remove(BeginHandle);
				FSlateDebugging::EndWidgetPaint.Remove(EndHandle);
				FSlateDebugging::ElementTypeAdded.Remove(AddedHandle);
				BeginHandle.Reset();
				EndHandle.Reset();
				AddedHandle.Reset();
			}
		}

	private:
		struct FFrame
		{
			const SWidget* Widget = nullptr;
			FSlateRect Box;
			float Scale = 1.f;
		};
		TArray<FFrame> Stack;
		TArray<FAdded> Added;
		int32 Inside = 0;
		int32 NextSeq = 0;
		int32 RootsDone = 0;
		const FSlateWindowElementList* List = nullptr;
		FDelegateHandle BeginHandle, EndHandle, AddedHandle;

		void OnBegin(const SWidget* Widget, const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, const FSlateWindowElementList& Elements, int32)
		{
			if (bDone)
			{
				return;
			}
			const FVector2f P = Geometry.GetAbsolutePosition(), S = Geometry.GetAbsoluteSize();
			Stack.Add(FFrame{Widget, FSlateRect(P.X, P.Y, P.X + S.X, P.Y + S.Y), Geometry.Scale});
			if (Widget == Root || ExtraRoots.Contains(Widget))
			{
				if (++Inside == 1 && Widget == Root)
				{
					WindowRect = Stack.Last().Box;
				}
				List = &Elements;
			}
		}

		void OnEnd(const SWidget* Widget, const FSlateWindowElementList& Elements, int32)
		{
			if (bDone)
			{
				return;
			}
			if (Stack.Num() && Stack.Last().Widget == Widget)
			{
				Stack.Pop(EAllowShrinking::No);
			}
			if ((Widget == Root || ExtraRoots.Contains(Widget)) && --Inside == 0)
			{
				Read(Elements);
				Added.Reset();
				RetailDone.Reset();
				if (++RootsDone >= 1 + ExtraRoots.Num())
				{
					bDone = true;
				}
			}
		}

		void OnAdded(const FSlateDebuggingElementTypeAddedEventArgs& Args)
		{
			if (bDone || Inside <= 0 || &Args.ElementList != List)
			{
				return;
			}
			FAdded A;
			A.Seq = NextSeq++;
			A.Type = Args.ElementType;
			A.Index = Args.ElementIndex;
			A.bInside = true;
			if (Stack.Num())
			{
				A.Widget = Stack.Last().Widget;
				A.WidgetBox = Stack.Last().Box;
				A.WidgetScale = Stack.Last().Scale;
				A.WidgetType = A.Widget->GetType();
				for (int32 K = Stack.Num() - 2; K >= 0 && A.Ancestors.Num() < 8; --K)
				{
					A.Ancestors.Add(Stack[K].Box);
				}
				if (A.WidgetType == FName(TEXT("STextBlock")) || A.WidgetType == FName(TEXT("SACERetailTextBlock")))
				{
					const STextBlock* Text = static_cast<const STextBlock*>(A.Widget);
					A.Font = Text->GetFont();
					A.WidgetText = Text->GetText().ToString();
				}
				else if (A.WidgetType == FName(TEXT("SRichTextBlock")))
				{
					// Its source with the markup's tags taken out.
					const FString Source = static_cast<const SRichTextBlock*>(A.Widget)->GetText().ToString();
					bool bTag = false;
					for (const TCHAR C : Source)
					{
						bTag = C == TEXT('<') ? true : bTag;
						if (!bTag)
						{
							A.WidgetText.AppendChar(C);
						}
						bTag = C == TEXT('>') ? false : bTag;
					}
				}
				else if (A.WidgetType == FName(TEXT("SEditableText")))
				{
					const SEditableText* Text = static_cast<const SEditableText*>(A.Widget);
					A.Font = Text->GetFont();
					A.WidgetText = Text->GetText().ToString() + Text->GetHintText().ToString();
				}
				else if (A.WidgetType == FName(TEXT("SMultiLineEditableText")))
				{
					const SMultiLineEditableText* Text = static_cast<const SMultiLineEditableText*>(A.Widget);
					A.Font = Text->GetFont();
					A.WidgetText = Text->GetText().ToString() + Text->GetHintText().ToString();
				}
			}
			Added.Add(MoveTemp(A));
		}

		/** Where the element lands (its local box through its render transform, the bounds of the four corners). */
		static FSlateRect RectOf(const FSlateDrawElement& E)
		{
			const FSlateRenderTransform& T = E.GetRenderTransform();
			const FVector2f S = FVector2f(E.GetLocalSize());
			const FVector2f C[4] = {T.TransformPoint(FVector2f(0.f, 0.f)), T.TransformPoint(FVector2f(S.X, 0.f)), T.TransformPoint(FVector2f(0.f, S.Y)), T.TransformPoint(S)};
			FSlateRect R(C[0].X, C[0].Y, C[0].X, C[0].Y);
			for (const FVector2f& P : C)
			{
				R = FSlateRect(FMath::Min(R.Left, P.X), FMath::Min(R.Top, P.Y), FMath::Max(R.Right, P.X), FMath::Max(R.Bottom, P.Y));
			}
			return R;
		}

		/** A turned element's own box (before the turn), centered where it lands. */
		static FSlateRect UnturnedOf(const FSlateDrawElement& E)
		{
			const FSlateRect B = RectOf(E);
			float M00 = 1.f, M01 = 0.f, M10 = 0.f, M11 = 1.f;
			E.GetRenderTransform().GetMatrix().GetMatrix(M00, M01, M10, M11);
			const float Sx = FMath::Sqrt(M00 * M00 + M01 * M01), Sy = FMath::Sqrt(M10 * M10 + M11 * M11);
			const FVector2f Size = FVector2f(E.GetLocalSize()) * FVector2f(Sx, Sy);
			const FVector2f C((B.Left + B.Right) / 2.f, (B.Top + B.Bottom) / 2.f);
			return FSlateRect(C.X - Size.X / 2.f, C.Y - Size.Y / 2.f, C.X + Size.X / 2.f, C.Y + Size.Y / 2.f);
		}

		/** The element's turn in degrees, clockwise on screen (0 for none). */
		static float DegreesOf(const FSlateDrawElement& E)
		{
			float M00 = 1.f, M01 = 0.f, M10 = 0.f, M11 = 1.f;
			E.GetRenderTransform().GetMatrix().GetMatrix(M00, M01, M10, M11);
			const float D = FMath::RadiansToDegrees(FMath::Atan2(M01, M00));
			return FMath::Abs(D) < 0.5f ? 0.f : D;
		}

		FSlateRect Local(const FSlateRect& R) const
		{
			return FSlateRect(R.Left - WindowRect.Left, R.Top - WindowRect.Top, R.Right - WindowRect.Left, R.Bottom - WindowRect.Top);
		}

		/** The element's clip (absolute), when it cuts the given rectangle. */
		TOptional<FSlateRect> ClipOf(const FSlateWindowElementList& Elements, const FSlateDrawElement& E, const FSlateRect& R) const
		{
			const int32 Index = E.GetPrecachedClippingIndex();
			const TArray<FSlateClippingState>& States = Elements.GetClippingManager().GetClippingStates();
			if (!States.IsValidIndex(Index))
			{
				return {};
			}
			const FSlateClippingState& State = States[Index];
			FSlateRect Clip;
			if (State.ScissorRect.IsSet())
			{
				Clip = State.ScissorRect->GetBoundingBox();
			}
			else if (State.StencilQuads.Num())
			{
				Clip = State.StencilQuads[0].GetBoundingBox();
				for (const FSlateClippingZone& Z : State.StencilQuads)
				{
					Clip = Clip.IntersectionWith(Z.GetBoundingBox());
				}
			}
			else
			{
				return {};
			}
			if (Clip.Left <= R.Left + 0.01f && Clip.Top <= R.Top + 0.01f && Clip.Right >= R.Right - 0.01f && Clip.Bottom >= R.Bottom - 0.01f)
			{
				return {};
			}
			return Clip;
		}

		void Grow(const FSlateRect& R)
		{
			DrawnBounds = FSlateRect(FMath::Min(DrawnBounds.Left, R.Left), FMath::Min(DrawnBounds.Top, R.Top), FMath::Max(DrawnBounds.Right, R.Right), FMath::Max(DrawnBounds.Bottom, R.Bottom));
		}

		void SetRect(FJsonObject& O, const TCHAR* Field, const FSlateRect& Absolute)
		{
			O.SetArrayField(Field, RectArray(Local(Absolute)));
		}

		FString GameArtWhat(const FAdded& A, const FSlateBoxElement& Box, const FSlateRect& R)
		{
			const FString Type = A.WidgetType.ToString();
			const FString Key = FString::Printf(TEXT("%s %.0fx%.0f"), *Type, R.GetSize().X, R.GetSize().Y);
			UnknownArt.FindOrAdd(Key)++;
			return WhatOf(Type, R);
		}

	public:
		/** What a piece of game art is, from the widget that draws it. Set by the dump (its own table); "game art" when unknown. */
		TFunction<FString(const FString& WidgetType, const FSlateRect& Rect)> WhatOf = [](const FString&, const FSlateRect&) { return FString(TEXT("game art")); };

	private:
		void Read(const FSlateWindowElementList& Elements)
		{
			Added.StableSort([&Elements](const FAdded& A, const FAdded& B)
			{
				const int32 LA = LayerOf(Elements, A), LB = LayerOf(Elements, B);
				return LA != LB ? LA < LB : A.Seq < B.Seq;
			});
			const FSlateDrawElementMap& Map = Elements.GetUncachedDrawElements();
			// Text: shadow and text are two runs of the same glyphs; the first drawn is the shadow.
			TMap<const FShapedGlyphSequence*, int32> FirstRun;
			for (int32 I = 0; I < Added.Num(); ++I)
			{
				const FAdded& A = Added[I];
				switch (A.Type)
				{
				case EElementType::ET_Box:
				case EElementType::ET_Border:
				case EElementType::ET_RoundedBox:
				{
					const FSlateBoxElement& Box = A.Type == EElementType::ET_RoundedBox
						? static_cast<const FSlateBoxElement&>(Map.Get<(uint8)EElementType::ET_RoundedBox>()[A.Index])
						: (A.Type == EElementType::ET_Box ? Map.Get<(uint8)EElementType::ET_Box>()[A.Index] : Map.Get<(uint8)EElementType::ET_Border>()[A.Index]);
					if (A.WidgetType == FName(TEXT("SACERetailTextBlock")))
					{
						// The game's own font, drawn glyph by glyph from its picture: one text element for the whole line widget.
						if (!RetailDone.Contains(A.Widget))
						{
							RetailDone.Add(A.Widget);
							ReadRetailText(Elements, A);
						}
						break;
					}
					ReadBox(Elements, A, Box);
					break;
				}
				case EElementType::ET_ShapedText:
				{
					const FSlateShapedTextElement& T = Map.Get<(uint8)EElementType::ET_ShapedText>()[A.Index];
					const FShapedGlyphSequence* Glyphs = T.GetShapedGlyphSequence().Get();
					// A later run of the same glyphs (the text over its shadow).
					if (const int32* First = FirstRun.Find(Glyphs))
					{
						if (Elements.GetUncachedDrawElements().Get<(uint8)EElementType::ET_ShapedText>().IsValidIndex(*First))
						{
							ReadShapedText(Elements, A, T, &Map.Get<(uint8)EElementType::ET_ShapedText>()[*First]);
						}
						break;
					}
					// Is there a later run of the same glyphs? Then this is its shadow: written with it.
					bool bShadow = false;
					for (int32 J = I + 1; J < Added.Num(); ++J)
					{
						if (Added[J].Type == EElementType::ET_ShapedText && Added[J].Widget == A.Widget
							&& Map.Get<(uint8)EElementType::ET_ShapedText>()[Added[J].Index].GetShapedGlyphSequence().Get() == Glyphs)
						{
							bShadow = true;
							break;
						}
					}
					if (bShadow)
					{
						FirstRun.Add(Glyphs, A.Index);
						break;
					}
					ReadShapedText(Elements, A, T, nullptr);
					break;
				}
				case EElementType::ET_Text:
				{
					const FSlateTextElement& T = Map.Get<(uint8)EElementType::ET_Text>()[A.Index];
					ReadText(Elements, A, T);
					break;
				}
				case EElementType::ET_Line:
				{
					const FSlateLineElement& L = Map.Get<(uint8)EElementType::ET_Line>()[A.Index];
					ReadLine(Elements, A, L);
					break;
				}
				case EElementType::ET_Gradient:
				{
					const FSlateGradientElement& G = Map.Get<(uint8)EElementType::ET_Gradient>()[A.Index];
					ReadGradient(Elements, A, G);
					break;
				}
				case EElementType::ET_CustomVerts:
				{
					const FSlateCustomVertsElement& V = Map.Get<(uint8)EElementType::ET_CustomVerts>()[A.Index];
					ReadVerts(Elements, A, V);
					break;
				}
				case EElementType::ET_Viewport:
				{
					const FSlateDrawElement& V = Map.Get<(uint8)EElementType::ET_Viewport>()[A.Index];
					const FSlateRect R = RectOf(V);
					TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
					O->SetStringField(TEXT("kind"), TEXT("game_art"));
					O->SetStringField(TEXT("what"), WhatOf(A.WidgetType.ToString() + TEXT(" viewport"), R));
					SetRect(*O, TEXT("rect"), R);
					Grow(R);
					Elements_Add(O);
					break;
				}
				default:
				{
					Problems.Add(FString::Printf(TEXT("element type %d from %s not read"), int32(A.Type), *A.WidgetType.ToString()));
					break;
				}
				}
			}
		}

		TSet<const SWidget*> RetailDone;

		/** The chat's text block of a line widget: its font and wrap width are the block's. */
		static const UACERetailTextBlock* RetailBlockOf(const SWidget* Widget)
		{
			for (TObjectIterator<UACERetailTextBlock> It; It; ++It)
			{
				if (It->GetSelectionWidget().Get() == Widget)
				{
					return *It;
				}
			}
			return nullptr;
		}

		/**
		 * A message of the chat, drawn glyph by glyph in the game's font: one text element for each line it wraps to (broken as the widget
		 * breaks it), each with its text, its own box, the box its glyphs cover, their colors and the outline's (the glyphs drawn under them).
		 */
		void ReadRetailText(const FSlateWindowElementList& Elements, const FAdded& First)
		{
			const FSlateDrawElementMap& Map = Elements.GetUncachedDrawElements();
			if (First.WidgetText.TrimStartAndEnd().IsEmpty())
			{
				return;
			}
			struct FLine
			{
				FString Text;
				FSlateRect Box;
				FSlateRect Ink = FSlateRect(1e9f, 1e9f, -1e9f, -1e9f);
				TArray<FString> Colors;
				FString Outline;
				TOptional<FSlateRect> Clip;
			};
			TArray<FLine> Lines;
			const FSlateRect W = First.WidgetBox;
			const UACERetailTextBlock* Block = RetailBlockOf(First.Widget);
			const FACEDatFont* Font = Block ? Block->GetBitmapFont() : nullptr;
			if (Font && Font->MaxCharHeight > 0)
			{
				// As the widget lays its text out (SACERetailTextBlock::UpdateLines): the block's own width, else the widget's.
				const FVector2D GlyphScale = Block->GetBitmapScale();
				const FMargin Margin = static_cast<const STextBlock*>(First.Widget)->GetMargin();
				const float Own = First.WidgetScale > 0.f ? W.GetSize().X / First.WidgetScale : W.GetSize().X;
				const int32 Width = FMath::Max(1, FMath::FloorToInt32((Block->GetNativeWidth() > 0.f ? Block->GetNativeWidth() : Own / GlyphScale.X) - (Margin.Left + Margin.Right) / GlyphScale.X));
				const TSharedPtr<FACEUIElement> Element = Block->GetRetailElement();
				const float High = float(Font->MaxCharHeight * GlyphScale.Y) * First.WidgetScale;
				float Y = W.Top + Margin.Top * First.WidgetScale;
				for (const FACEBitmapTextLine& L : ACEDatText::Layout(*Font, First.WidgetText, Width, Element ? Element->bTextOneLine : !Block->GetAutoWrapText()))
				{
					FLine& Line = Lines.AddDefaulted_GetRef();
					Line.Text = First.WidgetText.Mid(L.Begin, L.End - L.Begin).TrimEnd();
					Line.Box = FSlateRect(W.Left, Y, W.Right, Y + High);
					Y += High;
				}
			}
			if (Lines.Num() == 0)
			{
				Problems.Add(FString::Printf(TEXT("text \"%s\" (%s): its lines not found, written as one"), *First.WidgetText, *First.WidgetType.ToString()));
				FLine& Line = Lines.AddDefaulted_GetRef();
				Line.Text = First.WidgetText;
				Line.Box = W;
			}
			int32 Top = MIN_int32;
			for (const FAdded& B : Added)
			{
				if (B.Widget == First.Widget && B.Type == EElementType::ET_Box)
				{
					Top = FMath::Max(Top, Map.Get<(uint8)EElementType::ET_Box>()[B.Index].GetLayer());
				}
			}
			for (const FAdded& B : Added)
			{
				if (B.Widget != First.Widget || B.Type != EElementType::ET_Box)
				{
					continue;
				}
				const FSlateBoxElement& Box = Map.Get<(uint8)EElementType::ET_Box>()[B.Index];
				const FSlateRect R = RectOf(Box);
				// The line whose box the glyph's middle is in.
				const float Middle = (R.Top + R.Bottom) / 2.f;
				FLine* Line = &Lines[0];
				for (FLine& Each : Lines)
				{
					Line = Middle >= Each.Box.Top ? &Each : Line;
				}
				Line->Clip = ClipOf(Elements, Box, Line->Box);
				if (Box.GetLayer() == Top)
				{
					Line->Ink = FSlateRect(FMath::Min(Line->Ink.Left, R.Left), FMath::Min(Line->Ink.Top, R.Top), FMath::Max(Line->Ink.Right, R.Right), FMath::Max(Line->Ink.Bottom, R.Bottom));
					Line->Colors.AddUnique(Hex(Box.GetTint()));
				}
				else if (Line->Outline.IsEmpty())
				{
					Line->Outline = Hex(Box.GetTint());
				}
			}
			for (const FLine& Line : Lines)
			{
				const FSlateRect Seen = Line.Clip.IsSet() ? Line.Ink.IntersectionWith(Line.Clip.GetValue()) : Line.Ink;
				if (Line.Colors.Num() == 0 || Line.Text.TrimStartAndEnd().IsEmpty() || Seen.GetSize().X <= 0.f || Seen.GetSize().Y <= 0.f)
				{
					continue;
				}
				TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
				O->SetStringField(TEXT("kind"), TEXT("text"));
				O->SetStringField(TEXT("text"), Line.Text);
				O->SetStringField(TEXT("font"), TEXT("chat"));
				O->SetField(TEXT("size"), Num(Line.Box.GetSize().Y));
				O->SetStringField(TEXT("size_from"), TEXT("line height"));
				O->SetStringField(TEXT("color"), Line.Colors[0]);
				if (Line.Colors.Num() > 1)
				{
					TArray<TSharedPtr<FJsonValue>> All;
					for (const FString& C : Line.Colors)
					{
						All.Add(MakeShared<FJsonValueString>(C));
					}
					O->SetArrayField(TEXT("colors"), All);
				}
				if (!Line.Outline.IsEmpty())
				{
					O->SetStringField(TEXT("outline"), Line.Outline);
				}
				SetRect(*O, TEXT("rect"), Line.Box);
				SetRect(*O, TEXT("ink"), Line.Ink);
				O->SetStringField(TEXT("align"), TEXT("left"));
				O->SetBoolField(TEXT("sample"), !(Literals && Literals->IsLabel(First.WidgetText)));
				if (Line.Clip.IsSet())
				{
					SetRect(*O, TEXT("clip"), Line.Clip.GetValue());
				}
				Grow(Seen);
				Elements_Add(O);
			}
		}

		void Elements_Add(const TSharedRef<FJsonObject>& O)
		{
			Written.Add(MakeShared<FJsonValueObject>(O));
		}

		static int32 LayerOf(const FSlateWindowElementList& Elements, const FAdded& A)
		{
			const FSlateDrawElementMap& Map = Elements.GetUncachedDrawElements();
			switch (A.Type)
			{
			case EElementType::ET_Box: return Map.Get<(uint8)EElementType::ET_Box>()[A.Index].GetLayer();
			case EElementType::ET_DebugQuad: return Map.Get<(uint8)EElementType::ET_DebugQuad>()[A.Index].GetLayer();
			case EElementType::ET_Text: return Map.Get<(uint8)EElementType::ET_Text>()[A.Index].GetLayer();
			case EElementType::ET_ShapedText: return Map.Get<(uint8)EElementType::ET_ShapedText>()[A.Index].GetLayer();
			case EElementType::ET_Spline: return Map.Get<(uint8)EElementType::ET_Spline>()[A.Index].GetLayer();
			case EElementType::ET_Line: return Map.Get<(uint8)EElementType::ET_Line>()[A.Index].GetLayer();
			case EElementType::ET_Gradient: return Map.Get<(uint8)EElementType::ET_Gradient>()[A.Index].GetLayer();
			case EElementType::ET_Viewport: return Map.Get<(uint8)EElementType::ET_Viewport>()[A.Index].GetLayer();
			case EElementType::ET_Border: return Map.Get<(uint8)EElementType::ET_Border>()[A.Index].GetLayer();
			case EElementType::ET_Custom: return Map.Get<(uint8)EElementType::ET_Custom>()[A.Index].GetLayer();
			case EElementType::ET_CustomVerts: return Map.Get<(uint8)EElementType::ET_CustomVerts>()[A.Index].GetLayer();
			case EElementType::ET_PostProcessPass: return Map.Get<(uint8)EElementType::ET_PostProcessPass>()[A.Index].GetLayer();
			case EElementType::ET_RoundedBox: return Map.Get<(uint8)EElementType::ET_RoundedBox>()[A.Index].GetLayer();
			default: return 0;
			}
		}

		void ReadBox(const FSlateWindowElementList& Elements, const FAdded& A, const FSlateBoxElement& Box)
		{
			if (Box.GetBrushDrawType() == ESlateBrushDrawType::NoDrawType)
			{
				return;
			}
			const FLinearColor Tint = Box.GetTint();
			const bool bOutline = A.Type == EElementType::ET_RoundedBox && static_cast<const FSlateRoundedBoxElement&>(Box).GetOutlineWeight() > 0.f
				&& static_cast<const FSlateRoundedBoxElement&>(Box).GetOutlineColor().A > 0.f;
			if (Tint.A <= 0.f && !bOutline)
			{
				return;
			}
			const FSlateRect Drawn = RectOf(Box);
			const FSlateShaderResourceProxy* Proxy = Box.GetResourceProxy();
			const TOptional<FSlateRect> Clip = ClipOf(Elements, Box, Drawn);
			const FSlateRect Seen = Clip.IsSet() ? Drawn.IntersectionWith(Clip.GetValue()) : Drawn;
			if (Seen.GetSize().X <= 0.f || Seen.GetSize().Y <= 0.f)
			{
				return;
			}
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			if (!Proxy && ArtTints.Contains(Tint.ToFColorSRGB()))
			{
				// A test's stand-in for game art (a plain color the scene gave its icons).
				O->SetStringField(TEXT("kind"), TEXT("game_art"));
				O->SetStringField(TEXT("what"), ArtTints[Tint.ToFColorSRGB()]);
				SetRect(*O, TEXT("rect"), Drawn);
				if (Clip.IsSet())
				{
					SetRect(*O, TEXT("clip"), Clip.GetValue());
				}
				Grow(Seen);
				Elements_Add(O);
				return;
			}
			if (!Proxy || PlainOf.Contains(Proxy))
			{
				if (Box.GetBrushDrawType() == ESlateBrushDrawType::Border)
				{
					// A border of plain color: its four sides as one line around the inside of the box.
					const FMargin M = Box.GetBrushMargin();
					O->SetStringField(TEXT("kind"), TEXT("line"));
					O->SetStringField(TEXT("color"), Hex(Tint));
					O->SetField(TEXT("width"), Num(M.Left));
					const FSlateRect L = Local(Drawn);
					const float H = M.Left / 2.f;
					TArray<TSharedPtr<FJsonValue>> Points;
					for (const FVector2f P : {FVector2f(L.Left + H, L.Top + H), FVector2f(L.Right - H, L.Top + H), FVector2f(L.Right - H, L.Bottom - H), FVector2f(L.Left + H, L.Bottom - H), FVector2f(L.Left + H, L.Top + H)})
					{
						Points.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{Num(P.X), Num(P.Y)}));
					}
					O->SetArrayField(TEXT("points"), Points);
				}
				else
				{
					O->SetStringField(TEXT("kind"), TEXT("fill"));
					O->SetStringField(TEXT("color"), Hex(Tint));
					SetRect(*O, TEXT("rect"), Drawn);
					if (A.Type == EElementType::ET_RoundedBox)
					{
						// Corner radii (top left, top right, bottom right, bottom left) and the outline drawn inside the box's edge.
						const FSlateRoundedBoxElement& Round = static_cast<const FSlateRoundedBoxElement&>(Box);
						const FVector4f R = Round.GetRadius();
						const float S = Box.GetScale();
						O->SetArrayField(TEXT("radius"), {Num(R.X * S), Num(R.Y * S), Num(R.Z * S), Num(R.W * S)});
						if (Round.GetOutlineWeight() > 0.f && Round.GetOutlineColor().A > 0.f)
						{
							TSharedRef<FJsonObject> Outline = MakeShared<FJsonObject>();
							Outline->SetStringField(TEXT("color"), Hex(Round.GetOutlineColor()));
							Outline->SetField(TEXT("width"), Num(Round.GetOutlineWeight() * S));
							O->SetObjectField(TEXT("outline"), Outline);
						}
					}
				}
				if (Clip.IsSet())
				{
					SetRect(*O, TEXT("clip"), Clip.GetValue());
				}
				Grow(Seen);
				Elements_Add(O);
				return;
			}
			if (const FString* What = ArtProxies.Find(Proxy))
			{
				O->SetStringField(TEXT("kind"), TEXT("game_art"));
				O->SetStringField(TEXT("what"), *What);
				SetRect(*O, TEXT("rect"), Drawn);
				if (EnumHasAnyFlags(Box.GetDrawEffects(), ESlateDrawEffect::DisabledEffect))
				{
					// Drawn as not available: the client darkens and greys it.
					O->SetStringField(TEXT("effect"), TEXT("disabled"));
				}
				if (!IsWhite(Tint))
				{
					O->SetStringField(TEXT("tint"), Hex(Tint));
				}
				if (Clip.IsSet())
				{
					SetRect(*O, TEXT("clip"), Clip.GetValue());
				}
				Grow(Seen);
				Elements_Add(O);
				return;
			}
			if (!PieceOf.Contains(Proxy) && Resolve)
			{
				FPieceRef Found;
				if (Resolve(Proxy, A, Found))
				{
					PieceOf.Add(Proxy, Found);
				}
			}
			if (const FPieceRef* Piece = PieceOf.Find(Proxy))
			{
				FPersonalUIStyle& Style = FPersonalUIStyle::Get();
				const FPersonalUIStyle::FPiece* Info = Style.FindPiece(Piece->Name);
				// A picture drawn in part (a meter's fill): the whole picture's place, the part as the clip.
				FSlateRect Whole = DegreesOf(Box) != 0.f ? UnturnedOf(Box) : Drawn;
				TOptional<FSlateRect> Cut = Clip;
				const FBox2f UV = Box.GetBrushUVRegion();
				const bool bPartUV = UV.bIsValid && (UV.Min.X > 0.001f || UV.Min.Y > 0.001f || UV.Max.X < 0.999f || UV.Max.Y < 0.999f);
				TOptional<FSlateRect> Source;
				if (bPartUV && DegreesOf(Box) != 0.f)
				{
					// Turned and drawn in part: the part of the picture (its pixels) drawn in the element's own box, then turned.
					const FIntPoint TexSize = FPersonalUIStyle::Get().SizePxAt(Piece->Name, Piece->Set);
					Source = FSlateRect(UV.Min.X * TexSize.X, UV.Min.Y * TexSize.Y, UV.Max.X * TexSize.X, UV.Max.Y * TexSize.Y);
				}
				else if (bPartUV && Box.GetBrushDrawType() == ESlateBrushDrawType::Image && Box.GetBrushTiling() == ESlateBrushTileType::NoTile)
				{
					const FVector2f Size = Drawn.GetSize(), UVSize = UV.GetSize();
					const FVector2f WholeSize(Size.X / FMath::Max(UVSize.X, 0.0001f), Size.Y / FMath::Max(UVSize.Y, 0.0001f));
					const FVector2f WholeMin(Drawn.Left - UV.Min.X * WholeSize.X, Drawn.Top - UV.Min.Y * WholeSize.Y);
					Whole = FSlateRect(WholeMin.X, WholeMin.Y, WholeMin.X + WholeSize.X, WholeMin.Y + WholeSize.Y);
					Cut = Clip.IsSet() ? Drawn.IntersectionWith(Clip.GetValue()) : Drawn;
				}
				else if (bPartUV)
				{
					Problems.Add(FString::Printf(TEXT("%s drawn with a part of its picture (%s)"), *Piece->Name.ToString(), *A.WidgetType.ToString()));
				}
				const bool bTile = Box.GetBrushTiling() != ESlateBrushTileType::NoTile;
				const bool bNine = Box.GetBrushDrawType() == ESlateBrushDrawType::Box || Box.GetBrushDrawType() == ESlateBrushDrawType::Border;
				O->SetStringField(TEXT("kind"), TEXT("piece"));
				O->SetStringField(TEXT("piece"), Piece->Name.ToString());
				O->SetStringField(TEXT("draw"), bTile ? TEXT("tile") : bNine ? TEXT("nine-slice") : TEXT("whole"));
				O->SetNumberField(TEXT("set"), Piece->Set);
				if (!Piece->Part.IsEmpty())
				{
					O->SetStringField(TEXT("part"), Piece->Part);
				}
				if (DegreesOf(Box) != 0.f)
				{
					O->SetField(TEXT("rotate"), Num(DegreesOf(Box)));
				}
				SetRect(*O, TEXT("rect"), Whole);
				// The box: the rect less the piece's pad at its set, in pixels of the drawing.
				const float PadSet = Info ? float(Style.PadPxAt(Piece->Name, Piece->Set)) : 0.f;
				const FIntPoint Tex = Style.SizePxAt(Piece->Name, Piece->Set);
				const float DrawScale = (!bTile && !bNine && Tex.X > 0) ? Whole.GetSize().X / float(Tex.X) : 1.f;
				const float Pad = PadSet * DrawScale;
				SetRect(*O, TEXT("box"), FSlateRect(Whole.Left + Pad, Whole.Top + Pad, Whole.Right - Pad, Whole.Bottom - Pad));
				if (Source.IsSet())
				{
					O->SetArrayField(TEXT("source"), RectArray(Source.GetValue()));
					O->RemoveField(TEXT("box"));
				}
				if (bNine)
				{
					const FMargin M = Box.GetBrushMargin();
					// Slate keeps the margins as shares of the texture; in pixels of the picture as drawn (the pad included).
					const float S = Box.GetScale() > 0.f ? 1.f : 1.f;
					O->SetArrayField(TEXT("margins"), {Num(M.Left * Tex.X * S), Num(M.Top * Tex.Y * S), Num(M.Right * Tex.X * S), Num(M.Bottom * Tex.Y * S)});
					if (Box.GetBrushDrawType() == ESlateBrushDrawType::Border)
					{
						O->SetBoolField(TEXT("border_only"), true);
					}
				}
				if (!IsWhite(Tint))
				{
					O->SetStringField(TEXT("tint"), Hex(Tint));
				}
				if (Cut.IsSet())
				{
					SetRect(*O, TEXT("clip"), Cut.GetValue());
				}
				Grow(Seen);
				Elements_Add(O);
				return;
			}
			if (DrawnOf && DrawnOf(Proxy, A, Drawn, *O))
			{
				SetRect(*O, TEXT("rect"), Drawn);
				O->SetArrayField(TEXT("colors"), {MakeShared<FJsonValueString>(Hex(Tint))});
				if (Clip.IsSet())
				{
					SetRect(*O, TEXT("clip"), Clip.GetValue());
				}
				Grow(Seen);
				Elements_Add(O);
				return;
			}
			O->SetStringField(TEXT("kind"), TEXT("game_art"));
			O->SetStringField(TEXT("what"), GameArtWhat(A, Box, Drawn));
			SetRect(*O, TEXT("rect"), Drawn);
			if (Clip.IsSet())
			{
				SetRect(*O, TEXT("clip"), Clip.GetValue());
			}
			if (!IsWhite(Tint))
			{
				O->SetStringField(TEXT("tint"), Hex(Tint));
			}
			Grow(Seen);
			Elements_Add(O);
		}

		static FString FontName(const FSlateFontInfo& Font)
		{
			const FSlateFontInfo Ours = FPersonalUIStyle::Get().Font(PersonalUISizes::EText::Body);
			if (Font.CompositeFont.IsValid() && Font.CompositeFont == Ours.CompositeFont)
			{
				return Font.TypefaceFontName == FName(TEXT("Bold")) ? TEXT("Quattrocento-Bold") : TEXT("Quattrocento-Regular");
			}
			return TEXT("chat");
		}

		void TextCommon(FJsonObject& O, const FString& Text, const FSlateFontInfo* Font, float FontScale, const FLinearColor& Color, const FAdded& A,
			const FSlateRect& Run, float InkWidth, const FSlateRect* ShadowRun, const FLinearColor* ShadowColor, const FSlateWindowElementList& Elements, const FSlateDrawElement& E)
		{
			// Text on a control that is not available: Slate draws it with its disabled effect, 45% of its cover (SlateElementPixelShader.usf).
			auto AsDrawn = [&E](FLinearColor C)
			{
				C.A *= EnumHasAnyFlags(E.GetDrawEffects(), ESlateDrawEffect::DisabledEffect) ? .45f : 1.f;
				return C;
			};
			const float Degrees = DegreesOf(E);
			const bool bRotated = Degrees != 0.f;
			const bool bEllipsis = O.HasField(TEXT("ellipsis"));
			O.SetStringField(TEXT("kind"), TEXT("text"));
			O.SetStringField(TEXT("text"), Text);
			if (Font)
			{
				O.SetStringField(TEXT("font"), FontName(*Font));
				// Slate font sizes are points at 96 dpi: pixels are 4/3 of them.
				O.SetField(TEXT("size"), Num(Font->Size * FontScale * 4.0 / 3.0));
			}
			O.SetStringField(TEXT("color"), Hex(AsDrawn(Color)));
			if (ShadowRun && ShadowColor)
			{
				TSharedRef<FJsonObject> S = MakeShared<FJsonObject>();
				S->SetStringField(TEXT("color"), Hex(AsDrawn(*ShadowColor)));
				S->SetArrayField(TEXT("offset"), {Num(ShadowRun->Left - Run.Left), Num(ShadowRun->Top - Run.Top)});
				O.SetObjectField(TEXT("shadow"), S);
			}
			// The line's box and the alignment: the run in its text widget; a text widget only as wide as its text, in the first wider box
			// around it, when it sits centered or at the right there (a text left in a wider box keeps its own place).
			FSlateRect Line = Run;
			FString Align = TEXT("left");
			if (A.Widget && A.WidgetBox.GetSize().X > 0.f && A.WidgetType == FName(TEXT("STextBlock")) && !bRotated)
			{
				const FSlateRect W = A.WidgetBox;
				const float RunW = Run.GetSize().X;
				const float BoxW = W.GetSize().X;
				auto Place = [&](const FSlateRect& Box)
				{
					const float L = Run.Left - Box.Left, R = Box.Right - Run.Right;
					if (FMath::Abs(L - R) <= 1.f)
					{
						Align = TEXT("center");
						Line = FSlateRect(Box.Left, Run.Top, Box.Right, Run.Bottom);
						return true;
					}
					if (R <= 1.f && L > 1.f)
					{
						Align = TEXT("right");
						Line = FSlateRect(Box.Left, Run.Top, Box.Right, Run.Bottom);
						return true;
					}
					return false;
				};
				if (BoxW > RunW + 1.f)
				{
					if (!Place(W))
					{
						Line = FSlateRect(W.Left, Run.Top, W.Right, Run.Bottom);
					}
				}
				else if (RunW > BoxW + 1.f)
				{
					// Wider than its box: cut (an ellipsis) to the box.
					Line = FSlateRect(W.Left, Run.Top, W.Right, Run.Bottom);
				}
				else
				{
					for (const FSlateRect& Around : A.Ancestors)
					{
						if (Around.GetSize().X > BoxW + 1.f)
						{
							Place(Around);
							break;
						}
					}
				}
			}
			SetRect(O, TEXT("rect"), Line);
			O.SetStringField(TEXT("align"), Align);
			if (bRotated)
			{
				O.SetField(TEXT("rotate"), Num(Degrees));
			}
			// A fixed label: the line, or its text widget's whole text, is a string of the client's source, and it has a letter in it.
			bool bLetter = false;
			for (const TCHAR C : Text)
			{
				bLetter |= FChar::IsAlpha(C);
			}
			const bool bLabel = bLetter && Literals && (Literals->IsLabel(Text) || (!A.WidgetText.IsEmpty() && Literals->IsLabel(A.WidgetText)));
			O.SetBoolField(TEXT("sample"), !bLabel);
			// The clip that cuts the line's box or its glyphs, which may be wider than the box (a long name in a list's cell). A text cut with
			// an ellipsis keeps its box: its glyphs do not run out of it.
			FSlateRect Drawn = Line;
			if (!bRotated && !bEllipsis)
			{
				Drawn.Left = FMath::Min(Drawn.Left, Run.Left);
				Drawn.Right = FMath::Max(Drawn.Right, Run.Left + InkWidth);
			}
			const TOptional<FSlateRect> Clip = ClipOf(Elements, E, Drawn);
			if (Clip.IsSet())
			{
				SetRect(O, TEXT("clip"), Clip.GetValue());
			}
			Grow(Clip.IsSet() ? Line.IntersectionWith(Clip.GetValue()) : Line);
		}

		/** The interface's font that shapes a text to the same glyphs, advances and height as a drawn run; unset when none does. */
		static TOptional<FSlateFontInfo> FontOfRun(const FString& Text, const FShapedGlyphSequence& Seq, float FontScale)
		{
			const TSharedRef<FSlateFontCache> Cache = FSlateApplication::Get().GetRenderer()->GetFontCache();
			for (const PersonalUISizes::FTextRow& Row : PersonalUISizes::Texts())
			{
				const FSlateFontInfo Font = FPersonalUIStyle::Get().Font(Row.Text);
				const FShapedGlyphSequenceRef Own = Cache->ShapeBidirectionalText(Text, Font, FontScale, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto);
				const TArray<FShapedGlyphEntry>& A = Own->GetGlyphsToRender();
				const TArray<FShapedGlyphEntry>& B = Seq.GetGlyphsToRender();
				bool bSame = A.Num() > 0 && A.Num() == B.Num() && Own->GetMaxTextHeight() == Seq.GetMaxTextHeight();
				for (int32 I = 0; I < A.Num() && bSame; ++I)
				{
					bSame = A[I].GlyphIndex == B[I].GlyphIndex && A[I].XAdvance == B[I].XAdvance;
				}
				if (bSame)
				{
					return Font;
				}
			}
			return {};
		}

		void ReadShapedText(const FSlateWindowElementList& Elements, const FAdded& A, const FSlateShapedTextElement& T, const FSlateShapedTextElement* Shadow)
		{
			const FShapedGlyphSequencePtr& Seq = T.GetShapedGlyphSequence();
			if (!Seq.IsValid() || T.GetTint().A <= 0.f)
			{
				return;
			}
			FSlateRect Run = DegreesOf(T) != 0.f ? UnturnedOf(T) : RectOf(T);
			// The run's own width (the element is as wide as its block).
			FString Text;
			int32 Unknown = 0;
			if (A.Font.IsSet() && GlyphTable)
			{
				GlyphTable->Add(A.Font.GetValue(), A.WidgetText);
				Text = GlyphTable->Read(A.Font.GetValue(), *Seq, Unknown);
			}
			else if (GlyphTable)
			{
				// No text widget: try each font met so far, the one that reads every glyph.
				int32 Best = MAX_int32;
				for (TPair<FString, FGlyphTable::FFontTable>& F : GlyphTable->Fonts)
				{
					int32 U = 0;
					const FString S = GlyphTable->Read(F.Value.Font, *Seq, U);
					if (U < Best)
					{
						Best = U;
						Text = S;
					}
				}
				Unknown = Best == MAX_int32 ? 1 : Best;
				// A glyph no font table reads: the widget's own text where every other letter matches (a rich text's source).
				if (Unknown > 0 && !A.WidgetText.IsEmpty() && Text.Len() <= A.WidgetText.Len())
				{
					for (int32 At = 0; At + Text.Len() <= A.WidgetText.Len(); ++At)
					{
						bool bSame = true;
						for (int32 C = 0; C < Text.Len() && bSame; ++C)
						{
							bSame = Text[C] == TEXT('\uFFFD') || Text[C] == A.WidgetText[At + C];
						}
						if (bSame)
						{
							Text = A.WidgetText.Mid(At, Text.Len());
							Unknown = 0;
							break;
						}
					}
				}
			}
			if (Unknown > 0)
			{
				Problems.Add(FString::Printf(TEXT("text \"%s\" (%s): %d glyphs not read"), *Text, *A.WidgetType.ToString(), Unknown));
			}
			if (Text.TrimStartAndEnd().IsEmpty())
			{
				return;
			}
			// The font: the text block's own; another widget's (the question window's rich text) is the one that shapes the same glyphs.
			const TOptional<FSlateFontInfo> Font = A.Font.IsSet() ? A.Font : FontOfRun(Text, *Seq, T.GetScale());
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			const FLinearColor ShadowTint = Shadow ? Shadow->GetTint() : FLinearColor::Transparent;
			const FSlateRect ShadowRun = Shadow ? RectOf(*Shadow) : FSlateRect();
			if (T.OverflowArgs.OverflowPolicy == ETextOverflowPolicy::Ellipsis)
			{
				O->SetBoolField(TEXT("ellipsis"), true);
			}
			// The font's scale in this paint: the element's scale (the Interface Scale and any scaler above).
			TextCommon(*O, Text, Font.IsSet() ? &Font.GetValue() : nullptr, T.GetScale(), T.GetTint(), A, Run, float(Seq->GetMeasuredWidth()), Shadow ? &ShadowRun : nullptr,
				Shadow ? &ShadowTint : nullptr, Elements, T);
			if (!Font.IsSet())
			{
				Problems.Add(FString::Printf(TEXT("text \"%s\" (%s): its font not found, the line height as its size"), *Text, *A.WidgetType.ToString()));
				O->SetField(TEXT("size"), Num(Seq->GetMaxTextHeight() * T.GetScale()));
				O->SetStringField(TEXT("size_from"), TEXT("line height"));
			}
			Elements_Add(O);
		}

		void ReadText(const FSlateWindowElementList& Elements, const FAdded& A, const FSlateTextElement& T)
		{
			if (T.GetTint().A <= 0.f || T.GetTextLength() == 0 || !FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
			{
				return;
			}
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			FSlateRect Run = RectOf(T);
			// Text painted at a point (a box of a pixel or two: a table's cells, the map's labels): Slate draws the line down from the
			// point, so the line's own box is the text's width and the font's line height from there.
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			const FVector2f Size = FVector2f(Measure->Measure(FString(T.GetText()), T.GetFontInfo(), T.GetScale()));
			if (Run.GetSize().Y < 2.5f)
			{
				const float Height = float(Measure->GetMaxCharacterHeight(T.GetFontInfo(), T.GetScale()));
				Run = FSlateRect(Run.Left, Run.Top, Run.Left + FMath::Max(Run.GetSize().X, Size.X), Run.Top + FMath::Max(Run.GetSize().Y, Height));
			}
			TextCommon(*O, FString(T.GetText()), &T.GetFontInfo(), T.GetScale(), T.GetTint(), A, Run, Size.X, nullptr, nullptr, Elements, T);
			Elements_Add(O);
		}

		void ReadLine(const FSlateWindowElementList& Elements, const FAdded& A, const FSlateLineElement& L)
		{
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("kind"), TEXT("line"));
			O->SetStringField(TEXT("color"), Hex(L.GetTint()));
			O->SetField(TEXT("width"), Num(FMath::Max(1.f, L.GetThickness()) * L.GetScale()));
			const FSlateRenderTransform& RT = L.GetRenderTransform();
			TArray<TSharedPtr<FJsonValue>> Points;
			for (const FVector2f& P : L.GetPoints())
			{
				const FVector2f Abs = RT.TransformPoint(P);
				Points.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{Num(Abs.X - WindowRect.Left), Num(Abs.Y - WindowRect.Top)}));
				Grow(FSlateRect(Abs.X, Abs.Y, Abs.X + 1.f, Abs.Y + 1.f));
			}
			O->SetArrayField(TEXT("points"), Points);
			if (L.GetPointColors().Num())
			{
				Problems.Add(FString::Printf(TEXT("line with point colors from %s"), *A.WidgetType.ToString()));
			}
			Elements_Add(O);
		}

		void ReadGradient(const FSlateWindowElementList& Elements, const FAdded& A, const FSlateGradientElement& G)
		{
			const FSlateRect R = RectOf(G);
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("kind"), TEXT("drawn"));
			// Slate names the orientation by its stops' line: horizontal stops change down the box.
			O->SetStringField(TEXT("what"), G.GradientType == Orient_Horizontal ? TEXT("vertical gradient") : TEXT("horizontal gradient"));
			SetRect(*O, TEXT("rect"), R);
			TArray<TSharedPtr<FJsonValue>> Colors, Stops;
			for (const FSlateGradientStop& S : G.GradientStops)
			{
				Colors.Add(MakeShared<FJsonValueString>(Hex(S.Color)));
				const float At = G.GradientType == Orient_Horizontal ? S.Position.Y : S.Position.X;
				Stops.Add(MakeShared<FJsonValueArray>(TArray<TSharedPtr<FJsonValue>>{Num(At * G.GetScale()), MakeShared<FJsonValueString>(Hex(S.Color))}));
			}
			O->SetArrayField(TEXT("colors"), Colors);
			O->SetArrayField(TEXT("stops"), Stops);
			const TOptional<FSlateRect> Clip = ClipOf(Elements, G, R);
			if (Clip.IsSet())
			{
				SetRect(*O, TEXT("clip"), Clip.GetValue());
			}
			Grow(R);
			Elements_Add(O);
		}

		void ReadVerts(const FSlateWindowElementList& Elements, const FAdded& A, const FSlateCustomVertsElement& V)
		{
			if (V.Vertices.Num() == 0)
			{
				return;
			}
			FSlateRect R(1e9f, 1e9f, -1e9f, -1e9f);
			TArray<FString> Colors;
			const FSlateRenderTransform& VT = V.GetRenderTransform();
			for (const FSlateVertex& Vert : V.Vertices)
			{
				// The vertices in the element's own space, through its render transform (identity when they are already absolute).
				const FVector2f P = VT.TransformPoint(FVector2f(Vert.Position[0], Vert.Position[1]));
				R = FSlateRect(FMath::Min(R.Left, P.X), FMath::Min(R.Top, P.Y), FMath::Max(R.Right, P.X), FMath::Max(R.Bottom, P.Y));
				const FString C = Hex(FLinearColor(Vert.Color));
				if (Colors.Num() < 16)
				{
					Colors.AddUnique(C);
				}
			}
			TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			const FSlateShaderResourceProxy* Proxy = V.ResourceProxy;
			const FPieceRef* Piece = Proxy ? PieceOf.Find(Proxy) : nullptr;
			O->SetStringField(TEXT("kind"), TEXT("drawn"));
			const bool bArt = Proxy && !Piece && !PlainOf.Contains(Proxy);
			O->SetStringField(TEXT("what"), bArt ? WhatOf(A.WidgetType.ToString() + TEXT(" shape"), R) : FString(TEXT("shape")));
			SetRect(*O, TEXT("rect"), R);
			TArray<TSharedPtr<FJsonValue>> ColorValues;
			for (const FString& C : Colors)
			{
				ColorValues.Add(MakeShared<FJsonValueString>(C));
			}
			O->SetArrayField(TEXT("colors"), ColorValues);
			if (Piece)
			{
				O->SetStringField(TEXT("piece"), Piece->Name.ToString());
			}
			else if (Proxy && !PlainOf.Contains(Proxy))
			{
				O->SetBoolField(TEXT("textured"), true);
			}
			const TOptional<FSlateRect> Clip = ClipOf(Elements, V, R);
			if (Clip.IsSet())
			{
				SetRect(*O, TEXT("clip"), Clip.GetValue());
			}
			Grow(R);
			Elements_Add(O);
		}
	};
}
