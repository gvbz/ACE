#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Personal/UI/PersonalUISizes.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateTypes.h"
#include "UObject/StrongObjectPtr.h"

class FSlateStyleSet;
class ISlateStyle;
class UTexture2D;
struct FSlateBrush;

/**
 * New interface: the theme's style set. It loads the textures baked from the palette (Data/Personal/UI/Textures/<set>/*.png, with
 * manifest.json for the nine-slice margins), makes the brushes, and loads the Quattrocento font (Data/Personal/UI/Font). The brushes
 * are swapped in place when the step changes, so pieces look them up by name each time they paint. A missing or unreadable file
 * gives one error line and a plain colored brush, never a crash.
 *
 * Plan 48 (2026-12-11): Interface Scale is any whole percent from 80 to 120, with baked sets at the made steps 80, 100 and 120.
 * - At a made step every piece is that set's own texture.
 * - Between them: nine-slices, tiles and the flat line heading_line are drawn 1:1 from the matching made step
 *   (PersonalUISizes::MatchingMadeStep: 80 for 80 to 87%, 100 for 88 to 112%, 120 for 113 to 120%). The other pictures (art,
 *   control pictures, slots) are resampled once, at the change of step, from the next larger made step, then drawn 1:1. A picture's
 *   own box (its 100% size without the pad) is made round(size * step / 100), the size it has in the layout, and lands on whole
 *   pixels; its pad is the step's. The resampled set of the step before is let go a few frames later.
 * - The made sets a session has used stay loaded; 140 and 160 load only when the Shortcut Menu's own scale asks for them (GetBrushAt).
 */
class FPersonalUIStyle
{
public:
	enum class EKind : uint8
	{
		NineSlice,
		Tile,
		Image,
	};

	struct FStepInfo
	{
		FIntPoint Size = FIntPoint::ZeroValue;
		/** Left, top, right, bottom in pixels, the pad included. */
		FMargin MarginsPx;
	};

	struct FPiece
	{
		FName Name;
		EKind Kind = EKind::Image;
		float PadCss = 0.f;
		FMargin MarginsCss;
		TMap<int32, FStepInfo> Steps;
	};

	static FPersonalUIStyle& Get();

	/** Tests: read the files from another folder (empty: the plugin's). Forgets everything loaded. */
	static void SetDataDirForTests(const FString& Dir);
	/** Data/Personal/UI in the plugin, or the test folder. */
	static FString DataDir();

	/**
	 * The 42 pieces of stage B1, by name: loaded with every step. The other pieces in manifest.json (stage B2 on) load the
	 * first time a piece asks for them, and from then on with every step.
	 */
	static TConstArrayView<const TCHAR*> BakedPieces();
	/** The gem symbols in manifest.json (sym_<name>_off, or sym_<name>_sm_off for the small gems), by name, sorted. */
	TArray<FString> SymbolNames(bool bSmall);
	/** The manifest lists the piece. */
	bool HasPiece(FName Piece) { return FindPiece(Piece) != nullptr; }
	/** Plan 48 tests: every piece the manifest lists. */
	TArray<FName> PieceNames();

	/** Loads the active step's textures if they are not the ones in the brushes (PersonalUIScale::Step). */
	void SyncStep();
	int32 LoadedStep() const { return Loaded; }

	/** Plan 48: a piece's pictures are resampled between the made steps (its kind is image, and it is not the flat line heading_line). */
	static bool IsResampledKind(const FPiece& Piece);
	/**
	 * Plan 48: the baked set a piece is drawn from at a step: the step itself at a baked set (80 to 160), 0 for a resampled piece
	 * between the made steps, else the matching made step.
	 */
	int32 SetAt(FName Piece, int32 Step);
	/**
	 * Plan 48: the size a piece's texture has at a step, from the manifest: the baked set's own, or for a resampled piece its own box
	 * and its pad at the step (BoxAt). Zero when the manifest does not list it.
	 */
	FIntPoint ManifestSizeAt(FName Piece, int32 Step);
	/**
	 * Plan 48: a picture's own box (its 100% size without the pad) in its texture at a step: from the pad, round(pad * step / 100), each
	 * side round(px * step / 100), a half to even, at least 1. It is the size the piece has in the layout, so the layout's size wins over
	 * the whole picture's size times step / 100 where the two differ by a pixel.
	 */
	static FIntRect BoxAt(FIntPoint Size100, float PadCss, int32 Step);
	/**
	 * Plan 48 (tests and measuring): the BGRA pixels a piece is drawn with at a step: its set's file, or the resample from the next larger
	 * made step, made as the step change makes it. False when the manifest does not list it or the file cannot be read.
	 */
	bool DrawnPixels(FName Piece, int32 Step, TArray<uint8>& OutBgra, FIntPoint& OutSize);

	/** Plan 48: what the last change of step cost and what it kept (logged as PersonalUIStyle: textures at <step>%). */
	struct FStepChange
	{
		int32 Step = 0;
		/** The resampled pictures made, and the made step they came from (0: none, at a made step). */
		int32 Resampled = 0;
		int32 Source = 0;
		/** Reading and resampling (on the task threads, the game thread waiting), making the textures, and the whole change. */
		double ResampleMs = 0.0;
		double UploadMs = 0.0;
		double TotalMs = 0.0;
	};
	const FStepChange& LastStepChange() const { return LastChange; }
	/** Plan 48: the BGRA bytes kept per baked set loaded (key 80 to 160), and the resampled set's (key 0). */
	TMap<int32, int64> TextureBytes() const;

	/** The brush of a piece at the active step; a plain color when its file is missing. Never null. */
	const FSlateBrush* GetBrush(FName Piece);
	bool IsFallback(FName Piece);
	/** The manifest's entry, or null when the manifest does not list it. */
	const FPiece* FindPiece(FName Piece);
	/** The pad baked around a piece on every side at the active step: the manifest's pad_css, rounded to whole pixels. */
	int32 PadPx(FName Piece);
	/** The texture's size at the active step (0 when missing). */
	FIntPoint SizePx(FName Piece);
	/** Frame cost (2026-12-03): GetBrush, SizePx, PadPx and IsFallback of a piece in one lookup (a piece's paint asks for all four). */
	struct FDrawn
	{
		const FSlateBrush* Brush = nullptr;
		FIntPoint Size = FIntPoint::ZeroValue;
		int32 Pad = 0;
		bool bFallback = true;
	};
	FDrawn Drawn(FName Piece);
	/**
	 * Plan 48 fixes: Drawn for a picture drawn to a layout size (its own box, without the pad). Between the made steps, where that size is
	 * a pixel from the picture's (a box laid out by its rounded edges), the picture resampled to exactly that size, made once and let go
	 * with the resampled set. Otherwise Drawn.
	 */
	FDrawn DrawnTo(FName Piece, FIntPoint Layout);
	/**
	 * Package check (2026-12-12): Drawn for a framed piece BoxH pixels high with a sign at the right in its art's stretched middle (the
	 * drop-down's arrow). Where the art is not that high, a picture made from it once (kept with DrawnTo's) whose sign is whole: the rows
	 * just above and under the sign are repeated or left out instead (WholeRows).
	 */
	FDrawn DrawnWhole(FName Piece, int32 BoxH);
	/**
	 * The art's row for each row of a picture DestH high: every row once but the plain ones beside the sign, half of the difference above it.
	 * Empty when the art has no sign there or the plain rows are too few.
	 */
	static TArray<int32> WholeRows(const TArray<uint8>& Bgra, FIntPoint Size, const FMargin& MarginsPx, int32 PadPx, int32 DestH);
	/** Tests: how many times a piece's look was asked for (GetBrush, IsFallback, PadPx, SizePx and Drawn each count one). */
	static int32 LookupsForTests();
	/**
	 * 2026-11-29: a piece at another step's texture (the Shortcut Menu's own scale draws with the nearest step's textures). At the
	 * active step, or a value that is not a step, these are GetBrush, IsFallback, PadPx and SizePx. Never null.
	 */
	const FSlateBrush* GetBrushAt(FName Piece, int32 Step);
	bool IsFallbackAt(FName Piece, int32 Step);
	int32 PadPxAt(FName Piece, int32 Step);
	FIntPoint SizePxAt(FName Piece, int32 Step);

	/** The theme's fonts: Quattrocento Regular and Bold. Size in Slate units inside a piece's scaler (css px * 0.75). */
	FSlateFontInfo Font(PersonalUISizes::EText Text);
	const FTextBlockStyle& TextStyle(PersonalUISizes::EText Text);
	/** Text styles by name for rich text: Title, Body, Button, Caption, Name. */
	const ISlateStyle& StyleSet();
	bool IsFontLoaded();
	/**
	 * The line height percentage that gives the text's line height (css, scaled by the step) in whole pixels, measured with
	 * the font at the step's scale. 1 when no renderer can measure.
	 */
	float LineHeightPercentage(PersonalUISizes::EText Text, int32 Step);
	/**
	 * Slate puts a line's extra height under the glyphs; CSS splits it above and below. The pixels to move the glyphs down so
	 * they sit where the palette draws them: half the line height left over by the font's height.
	 */
	int32 HalfLeadingPx(PersonalUISizes::EText Text, int32 Step);
	/** The font's height at a step in pixels (0 when no renderer can measure). */
	int32 NaturalHeightPx(PersonalUISizes::EText Text, int32 Step);
	/**
	 * Breaks rich text into lines as the palette (CSS) does: Slate drops letter spacing under a whole pixel, which makes lines
	 * narrower than the browser's, so the breaks are chosen here with the spacing counted and written as line breaks.
	 */
	FString WrapLikePalette(const FString& Markup, PersonalUISizes::EText Text, int32 WidthPx, int32 Step);

	/** Errors written since the last reset (tests). */
	const TArray<FString>& Errors() const { return ErrorLines; }
	void ResetErrors() { ErrorLines.Reset(); }

private:
	FPersonalUIStyle();
	void EnsureManifest();
	void EnsureFonts();
	void LoadStep(int32 Step);
	/** Reads one piece's texture at a step into Textures (or marks it a fallback with one error line). */
	void LoadOne(FName Name, int32 Step);
	/** Plan 48: as LoadOne; with bPreread, from pixels the task threads read (Raw null: the file could not be read). */
	void LoadOneFrom(FName Name, int32 Step, bool bPreread, const TArray64<uint8>* Raw, FIntPoint RawSize);
	/** Points a piece's brush at its texture at the loaded step, or at its fallback. */
	void Apply(FName Name);
	/** Plan 48: the texture a piece is drawn with at the loaded step (its set's, or the resampled one), or null. */
	UTexture2D* ActiveTexture(FName Name);
	/** Plan 48: the pad baked around a piece as drawn at the loaded step (the set's pad, or the step's for a resampled piece). */
	int32 ActivePad(const FPiece& Piece);
	/** Plan 48: loads a piece for the loaded step: its set's texture, or its resampled picture. */
	void LoadActive(FName Name);
	/** Plan 48: resamples pieces for the loaded step (the task threads read and resample, then the textures are made here). */
	void Resample(const TArray<FName>& Names);
	/** Plan 48: the resampled set of the step before goes to RetiredResampled; it is let go a few frames later. */
	void RetireResampled();
	/** A piece outside BakedPieces: loaded at the active step the first time it is asked for. */
	void EnsurePiece(FName Piece);
	UTexture2D* LoadTexture(const FString& Path);
	void Error(const FString& Line);
	FSlateBrush* BrushFor(FName Piece);
	void Reset();

	TSharedPtr<FSlateStyleSet> Style;
	TMap<FName, FPiece> Pieces;
	bool bManifestRead = false;
	bool bManifestOk = false;
	TMap<FName, FSlateBrush*> Brushes;
	/** Brushes at steps other than the active one (GetBrushAt), by step and piece. */
	TMap<int32, TMap<FName, TSharedPtr<FSlateBrush>>> StepBrushes;
	TArray<TSharedPtr<FSlateBrush>> RetiredBrushes;
	TSet<FName> Fallbacks;
	/** Textures of every step loaded so far: a brush swapped mid-frame never points at a freed texture. */
	TMap<int32, TMap<FName, TStrongObjectPtr<UTexture2D>>> Textures;
	/** Textures from before a folder change (tests), kept for the same reason. */
	TArray<TStrongObjectPtr<UTexture2D>> Retired;
	TMap<int32, TSet<FName>> StepFallbacks;
	/** Plan 48: the active step's resampled pictures (between the made steps), and those that could not be made. */
	TMap<FName, TStrongObjectPtr<UTexture2D>> Resampled;
	TSet<FName> ResampleFailed;
	/** Plan 48 fixes: the pictures resampled to a layout's own size (DrawnTo), by piece and size (null: could not be made). */
	struct FExact
	{
		TStrongObjectPtr<UTexture2D> Texture;
		FSlateBrush Brush;
	};
	TMap<TPair<FName, FIntPoint>, TSharedPtr<FExact>> Exact;
	TArray<TSharedPtr<FExact>> RetiredExact;
	/** Plan 48: the step before's resampled pictures, kept until RetiredFrame + 3 so no frame in flight draws a freed texture. */
	TArray<TStrongObjectPtr<UTexture2D>> RetiredResampled;
	uint64 RetiredFrame = 0;
	FStepChange LastChange;
	/** Pieces outside BakedPieces that were asked for: loaded with every step from then on. */
	TSet<FName> Extra;
	int32 Loaded = 0;
	TSharedPtr<const struct FCompositeFont> CompositeFont;
	bool bFontsTried = false;
	bool bFontOk = false;
	TMap<int32, FTextBlockStyle> TextStyles;
	TArray<FString> ErrorLines;
};
